// Falcon 🦅 ticket: in a sealed build, the editions a player may open come from Premium Games' database (their library,
// and their family's libraries), checked online when the game starts — not from premium_account.json, which anyone can
// edit. The answer is kept on this PC (encrypted with a key of this build, this PC and this account) for 14 days of
// playing offline. Unsealed builds (tests, the browser version) keep the old way.
'use strict';
const fs = require('fs'), path = require('path'), os = require('os'), crypto = require('crypto');
const { Worker } = require('worker_threads');
const DAYS = 14;
const API_KEY = 'AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0', PROJECT = 'premium-studio-f9bc9';
// the online check, in a thread: the game waits for it (up to 8 s) before it decides the edition
const CHECK = `
const { workerData: w } = require('worker_threads');
const out = s => { const b = Buffer.from(s); const u8 = new Uint8Array(w.buf, 8); u8.set(b.subarray(0, u8.length)); const i32 = new Int32Array(w.buf, 0, 2); i32[1] = Math.min(b.length, u8.length); Atomics.store(i32, 0, 1); Atomics.notify(i32, 0); };
(async () => { try {
  const FS = 'https://firestore.googleapis.com/v1/projects/' + w.project + '/databases/(default)/documents';
  let tok = w.idToken, uid = w.uid;
  if (!tok || !(w.exp > Date.now() + 60000)) {
    const r = await fetch('https://securetoken.googleapis.com/v1/token?key=' + w.key, { method: 'POST', headers: { 'Content-Type': 'application/x-www-form-urlencoded' }, body: new URLSearchParams({ grant_type: 'refresh_token', refresh_token: w.refresh }).toString() });
    const j = await r.json().catch(() => ({})); if (!r.ok) throw new Error('token ' + r.status + ' ' + JSON.stringify(j.error || '').slice(0, 120)); tok = j.id_token; uid = j.user_id; }
  const get = async u => { const r = await fetch(u, { headers: { Authorization: 'Bearer ' + tok } }); const j = await r.json().catch(() => ({})); if (r.status === 404) return null; if (!r.ok) throw new Error(r.status + ' ' + JSON.stringify(j.error || '').slice(0, 120)); return j; };
  const lib = async owner => { const docs = []; let pt = ''; do { const j = await get(FS + '/users/' + owner + '/library?pageSize=300' + (pt ? '&pageToken=' + encodeURIComponent(pt) : '')); docs.push(...((j && j.documents) || [])); pt = (j && j.nextPageToken) || ''; } while (pt); return docs; };
  const st = d => ((d.fields || {}).status || {}).stringValue || '';
  const plus = await get(FS + '/users/' + uid + '/meta/plus').catch(() => null);
  const plusOn = !!(plus && plus.fields && plus.fields.until && Date.parse(plus.fields.until.timestampValue) > Date.now());
  const owned = {}; const add = d => { const [g, ed] = d.name.split('/').pop().split('__'); if (!g || !ed) return; (owned[g] = owned[g] || []).includes(ed) || owned[g].push(ed); };
  for (const d of await lib(uid)) { const s = st(d); if (s === 'pending' || (s === 'plus' && !plusOn)) continue; add(d); }
  // family sharing: the libraries of every family that lists this player
  const q = await fetch(FS + ':runQuery', { method: 'POST', headers: { Authorization: 'Bearer ' + tok, 'Content-Type': 'application/json' }, body: JSON.stringify({ structuredQuery: { from: [{ collectionId: 'families' }], where: { fieldFilter: { field: { fieldPath: 'members' }, op: 'ARRAY_CONTAINS', value: { stringValue: uid } } } } }) });
  if (q.ok) for (const row of await q.json()) { if (!row.document) continue; const o = row.document.name.split('/').pop(); for (const d of await lib(o).catch(() => [])) { const s = st(d); if (s === 'pending' || s === 'plus') continue; add(d); } }
  out(JSON.stringify({ ok: true, uid, owned }));
} catch (e) { out(JSON.stringify({ ok: false, err: String(e && e.message || e) })); } })();`;

module.exports = function falconTicket({ falcon, DATA, log }) {
  if (!falcon) return null;
  const FILE = path.join(DATA, 'falcon.ticket');
  const keyOf = uid => crypto.createHash('sha256').update(falcon.secret).update(String(uid)).update(os.hostname()).update((() => { try { return os.userInfo().username; } catch (e) { return ''; } })()).digest();
  const save = (uid, owned) => { try { const iv = crypto.randomBytes(12), c = crypto.createCipheriv('aes-256-gcm', keyOf(uid), iv); const ct = Buffer.concat([c.update(JSON.stringify({ uid, owned, at: Date.now() })), c.final()]); fs.writeFileSync(FILE, Buffer.concat([iv, c.getAuthTag(), ct])); } catch (e) {} };
  const load = uid => { try { const b = fs.readFileSync(FILE), d = crypto.createDecipheriv('aes-256-gcm', keyOf(uid), b.subarray(0, 12)); d.setAuthTag(b.subarray(12, 28)); const j = JSON.parse(Buffer.concat([d.update(b.subarray(28)), d.final()]).toString());
    return j.uid === uid && Date.now() - j.at < DAYS * 864e5 ? j.owned : null; } catch (e) { return null; } };
  let cur = null;   // { uid, owned, how }
  // a: the account from premium_account.json (who: uid + refresh token); the editions come only from the check
  function check(a) {
    if (!a || !a.uid || !(a.refresh || a.idToken)) { cur = { uid: '', owned: {}, how: 'no account' }; return cur; }
    if (cur && cur.uid === a.uid) return cur;
    let res = null;
    try { const buf = new SharedArrayBuffer(8 + 262144), i32 = new Int32Array(buf, 0, 2);
      const w = new Worker(CHECK, { eval: true, workerData: { buf, key: API_KEY, project: PROJECT, uid: a.uid, refresh: a.refresh, idToken: a.idToken, exp: a.exp } });
      w.on('error', () => {}); Atomics.wait(i32, 0, 0, 8000);
      if (Atomics.load(i32, 0) === 1) res = JSON.parse(Buffer.from(new Uint8Array(buf, 8, i32[1])).toString()); w.terminate(); } catch (e) { res = { ok: false, err: String(e.message || e) }; }
    if (res && res.ok && res.uid === a.uid) { save(a.uid, res.owned); cur = { uid: a.uid, owned: res.owned, how: 'online' }; }
    else { const c = load(a.uid); cur = { uid: a.uid, owned: c || {}, how: c ? 'saved ticket' : 'not checked: ' + (res ? res.err : 'no answer') }; }
    log('[falcon] editions ' + cur.how + ': ' + JSON.stringify(cur.owned));
    return cur; }
  // the editions as premium_account.json has them for this game (the same shape the Premium Games app writes)
  function owned(a) { const o = check(a).owned || {};
    const eds = [...new Set([...(o.blockfall || []), ...(o['blockfall-pge'] || [])])].filter(e => e !== 'dev');
    const dev = ((o['blockfall-dev'] || []).length || (o.blockfall || []).includes('dev')) ? ['dev'] : [];
    return Object.assign({}, o, { blockfall: eds, 'blockfall-dev': dev }); }
  return { owned, state: () => cur };
};
