// Premium Cloud → Premium Games: games published from Premium Engine whose build Premium Games' review approved are copied
// into this repo's GitHub releases (tag pg-<game>-<version>), and docs/catalog.json (+ docs/catalog/<game>/version.json,
// versions.json) is written for the store and the app. Reads Firestore and Storage without an account (published data is public).
const fs = require('fs'), path = require('path'), crypto = require('crypto'), { execFileSync } = require('child_process');
const KEY = 'AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0', P = 'premium-studio-f9bc9', BUCKET = 'premium-studio-f9bc9.firebasestorage.app';
const FS = `https://firestore.googleapis.com/v1/projects/${P}/databases/(default)/documents`;
const REPO = process.env.GITHUB_REPOSITORY, SITE = 'https://premiumstudiogames.github.io/';
const val = v => !v ? null : 'stringValue' in v ? v.stringValue : 'integerValue' in v ? +v.integerValue : 'doubleValue' in v ? v.doubleValue : 'booleanValue' in v ? v.booleanValue
  : 'timestampValue' in v ? v.timestampValue : 'arrayValue' in v ? (v.arrayValue.values || []).map(val) : 'mapValue' in v ? Object.fromEntries(Object.entries(v.mapValue.fields || {}).map(([k, x]) => [k, val(x)])) : null;
const fields = d => Object.fromEntries(Object.entries(d.fields || {}).map(([k, x]) => [k, val(x)]));
async function j(url, body) { const r = await fetch(url + (url.includes('?') ? '&' : '?') + 'key=' + KEY, body ? { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) } : {}); if (!r.ok) throw new Error(url + ' ' + r.status + ' ' + (await r.text()).slice(0, 300)); return r.json(); }
const gh = (...a) => execFileSync('gh', a, { encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] });
const readJ = (f, d) => { try { return JSON.parse(fs.readFileSync(f, 'utf8')); } catch (e) { return d; } };
(async () => {
  const docs = path.join(process.cwd(), 'docs'), cat = readJ(path.join(docs, 'catalog.json'), { games: [] }); const byId = Object.fromEntries((cat.games || []).map(g => [g.id, g]));
  const res = await j(`${FS}:runQuery`, { structuredQuery: { from: [{ collectionId: 'pc_games' }], where: { fieldFilter: { field: { fieldPath: 'status' }, op: 'EQUAL', value: { stringValue: 'published' } } }, limit: 500 } });
  let changed = false; const seen = new Set();
  for (const r of res) {
    if (!r.document) continue; const id = r.document.name.split('/').pop(), g = fields(r.document); seen.add(id);
    if (!/^[a-z0-9][a-z0-9-]{2,39}$/.test(id) || !g.latest) continue;
    const old = byId[id], dir = path.join(docs, 'catalog', id); let entry = old ? { ...old } : null;
    if (!old || old.latest !== g.latest) {
      const v = fields(await j(`${FS}/pc_games/${id}/versions/${g.latest}`));
      if (!v.review || v.review.state !== 'approved') { console.log(id, g.latest, 'not approved yet'); continue; }
      const tag = `pg-${id}-${g.latest}`, file = String(v.file || 'game.zip').replace(/[^\w.\-]/g, '_'), tmp = path.join(require('os').tmpdir(), file);
      console.log('mirroring', id, g.latest);
      const resp = await fetch(`https://firebasestorage.googleapis.com/v0/b/${BUCKET}/o/${encodeURIComponent(v.object)}?alt=media`); if (!resp.ok) { console.log('build not readable', resp.status); continue; }
      const w = fs.createWriteStream(tmp); const h = crypto.createHash('sha256'); const rd = resp.body.getReader(); let size = 0;
      for (;;) { const { done, value } = await rd.read(); if (done) break; h.update(value); size += value.length; if (!w.write(value)) await new Promise(res => w.once('drain', res)); }
      await new Promise(res => w.end(res)); const sha = h.digest('hex');
      if (sha !== v.sha256) { console.log('sha256 differs, skipped', id); continue; }
      try { gh('release', 'view', tag, '-R', REPO); } catch (e) { gh('release', 'create', tag, '-R', REPO, '--title', `${g.titleEn || id} ${g.latest}`, '--notes', String(v.notes || g.latest).slice(0, 4000), '--latest=false'); }
      gh('release', 'upload', tag, tmp, '-R', REPO, '--clobber'); fs.unlinkSync(tmp);
      const url = `https://github.com/${REPO}/releases/download/${tag}/${encodeURIComponent(file)}`;
      const cur = { name: g.titleEn || g.title, version: g.latest, file, url, zipRoot: v.zipRoot, exe: v.exe, sha256: sha, size };
      fs.mkdirSync(dir, { recursive: true }); fs.writeFileSync(path.join(dir, 'version.json'), JSON.stringify(cur, null, 2) + '\n');
      const L = readJ(path.join(dir, 'versions.json'), { versions: [] }); L.versions = [Object.assign({}, cur, { date: new Date().toISOString().slice(0, 10), notes: String(v.notes || '').split('\n').filter(Boolean) })].concat(L.versions.filter(x => x.version !== g.latest));
      fs.writeFileSync(path.join(dir, 'versions.json'), JSON.stringify(L, null, 1) + '\n');
      entry = Object.assign(entry || {}, { latest: g.latest, size }); changed = true;
    }
    if (!entry) continue;
    // the store page (changes without a new build too)
    const page = { id, title: g.title, titleEn: g.titleEn, sub: g.sub, about: g.about, features: g.features, tags: g.tags, genre: g.genre, lang: g.lang, cover: g.cover, shots: g.shots || [], editions: g.editions || [], req: g.req || {}, credits: g.credits || [], free: !!g.free, dist: `${SITE}catalog/${id}/`, owner: g.ownerName || '' };
    const next = Object.assign({}, entry, page); if (JSON.stringify(next) !== JSON.stringify(old || {})) { byId[id] = next; changed = true; }
  }
  for (const id of Object.keys(byId)) if (!seen.has(id)) { delete byId[id]; changed = true; }   // hidden or removed
  if (!changed) { console.log('nothing new'); return; }
  fs.writeFileSync(path.join(docs, 'catalog.json'), JSON.stringify({ updated: new Date().toISOString(), games: Object.values(byId) }, null, 1) + '\n');
  console.log('catalog:', Object.keys(byId).length, 'games');
})().catch(e => { console.error(e); process.exit(1); });
