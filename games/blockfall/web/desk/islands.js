'use strict';
// جزر المبدعين أونلاين: islands players publish to everyone on Premium Games, and everyone can play.
// They live in the Premium Games workshop (game 'blockfall-isl'): the card (title, description, mode, author, plays)
// and the island itself in parts (gzip, base64): its settings, its menus and its map.
const zlib = require('zlib');
const PROJECT = 'premium-studio-f9bc9';
const FSURL = (process.env.BF_TEST_FS || 'https://firestore.googleapis.com/v1') + `/projects/${PROJECT}/databases/(default)/documents`;
const DOC = p => `projects/${PROJECT}/databases/(default)/documents/${p}`;
const CHUNK = 700000, MAXPARTS = 12;

// kind: 'blockfall-isl' (islands) or 'blockfall-mod' (players' mods), the same way
module.exports = function ({ SRV, kind }) {
  const KIND = kind || 'blockfall-isl';
  async function api(method, p, body) {
    let t; try { t = await SRV.token(); } catch (e) { t = null; }
    if (!t) throw new Error('signin');
    const r = await fetch(p.startsWith('http') ? p : `${FSURL}/${p}`, { method, headers: { authorization: 'Bearer ' + t, 'content-type': 'application/json' }, body: body ? JSON.stringify(body) : undefined });
    if (r.status === 404) return null;
    const j = await r.json().catch(() => ({}));
    if (!r.ok) throw new Error((j.error && j.error.message) || String(r.status));
    return j;
  }
  const S = f => f && (f.stringValue ?? (f.integerValue !== undefined ? +f.integerValue : f.timestampValue));
  const card = d => { const f = d.fields || {}; return { id: d.name.split('/').pop(), title: S(f.title) || '', desc: S(f.desc) || '', mode: S(f.mode) || 'c', author: S(f.author) || '', authorName: S(f.authorName) || '', plays: +S(f.subs) || 0, size: +S(f.size) || 0, at: Date.parse(S(f.at) || '') || 0 }; };
  const me = () => { let a = {}; try { a = SRV.account() || {}; } catch (e) {} return { uid: (SRV.uid && SRV.uid()) || a.uid || '', name: a.username || '' }; };

  // every published island (most played first)
  async function list() {
    const j = await api('POST', `${FSURL}:runQuery`, { structuredQuery: { from: [{ collectionId: 'workshop' }], where: { fieldFilter: { field: { fieldPath: 'game' }, op: 'EQUAL', value: { stringValue: KIND } } }, limit: 300 } });
    const out = (j || []).filter(r => r.document).map(r => card(r.document));
    out.sort((a, b) => b.plays - a.plays || b.at - a.at); return out; }
  // the island itself (and one more play on its card)
  async function get(id) {
    const d = await api('GET', `workshop/${id}`); if (!d) throw new Error('gone'); const c = card(d), n = +S(d.fields.parts) || 0; let b64 = '';
    for (let i = 0; i < n; i++) { const p = await api('GET', `workshop/${id}/parts/${i}`); if (!p) throw new Error('incomplete'); b64 += S(p.fields.d); }
    const data = JSON.parse(zlib.gunzipSync(Buffer.from(b64, 'base64')).toString('utf8'));
    api('POST', `${FSURL}:commit`, { writes: [{ transform: { document: DOC(`workshop/${id}`), fieldTransforms: [{ fieldPath: 'subs', increment: { integerValue: '1' } }] } }] }).catch(() => {});
    return { card: c, data }; }
  async function remove(id) {
    const d = await api('GET', `workshop/${id}`); if (!d) return true; const n = +S(d.fields.parts) || 0;
    const writes = []; for (let i = 0; i < n; i++) writes.push({ delete: DOC(`workshop/${id}/parts/${i}`) });
    if (writes.length) await api('POST', `${FSURL}:commit`, { writes });
    await api('POST', `${FSURL}:commit`, { writes: [{ delete: DOC(`workshop/${id}`) }] }); return true; }
  // publish (or publish again: the old copy goes, the new one takes its place)
  async function publish(meta, json, old) {
    const m = me(); if (!m.uid) throw new Error('signin');
    const b64 = zlib.gzipSync(Buffer.from(json, 'utf8'), { level: 9 }).toString('base64');
    const parts = []; for (let i = 0; i < b64.length; i += CHUNK) parts.push(b64.slice(i, i + CHUNK));
    if (parts.length > MAXPARTS) throw new Error('big');
    const id = KIND.slice(10, 13) + Date.now().toString(36) + Math.random().toString(36).slice(2, 7);
    const writes = [{ update: { name: DOC(`workshop/${id}`), fields: { game: { stringValue: KIND }, author: { stringValue: m.uid }, authorName: { stringValue: String(m.name || 'لاعب').slice(0, 20) },
      title: { stringValue: String(meta.title || '').slice(0, 60) }, desc: { stringValue: String(meta.desc || '').slice(0, 600) }, mode: { stringValue: meta.mode === 's' ? 's' : 'c' },
      parts: { integerValue: String(parts.length) }, size: { integerValue: String(json.length) }, subs: { integerValue: '0' } } }, currentDocument: { exists: false },
      updateTransforms: [{ fieldPath: 'at', setToServerValue: 'REQUEST_TIME' }] }];
    parts.forEach((d, i) => writes.push({ update: { name: DOC(`workshop/${id}/parts/${i}`), fields: { d: { stringValue: d } } } }));
    await api('POST', `${FSURL}:commit`, { writes });
    if (old) await remove(old).catch(() => {});
    return id; }
  const wrap = f => (...a) => f(...a).then(r => JSON.stringify({ ok: true, r }), e => JSON.stringify({ ok: false, err: String(e && e.message || e) }));
  return { list: wrap(list), get: wrap(get), remove: wrap(remove), publish: wrap((meta, json, old) => publish(JSON.parse(meta), json, old)), me: () => JSON.stringify(me()) };
};
