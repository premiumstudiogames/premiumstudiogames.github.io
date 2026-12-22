// PMS (PREMIUM Modular System), at build time: the parts a game declares in its game.json ("pms": [{ id, name, desc, files:
// ["path", "dir/*.js"], default, required }]) are taken out of the game into parts of their own, each with its files at their
// own places. The game keeps pms.lock.json (every part's files and their sha256): Falcon signs it with the game, and the
// runtime uses a part's file only when it matches.
//   node pms-split.js <game dir> <out dir> <version>
// → <out dir>/<id>/... (the part, with pms.json), <out dir>/modules.json (what each part is)
const fs = require('fs'), path = require('path'), crypto = require('crypto');
const [GAME, OUT, VER] = process.argv.slice(2);
if (!GAME || !OUT) { console.error('usage: node pms-split.js <game dir> <out dir> <version>'); process.exit(2); }
const meta = JSON.parse(fs.readFileSync(path.join(GAME, 'game.json'), 'utf8'));
const parts = Array.isArray(meta.pms) ? meta.pms : [];
const walk = d => fs.readdirSync(d, { withFileTypes: true }).flatMap(e => e.isDirectory() ? walk(path.join(d, e.name)) : [path.join(d, e.name)]);
const all = walk(GAME).map(f => path.relative(GAME, f).split(path.sep).join('/'));
const rx = pat => new RegExp('^' + pat.split('*').map(s => s.replace(/[.+?^${}()|[\]\\]/g, '\\$&')).join('[^/]*') + '$');
const lock = {}, mods = [], taken = new Set();
fs.rmSync(OUT, { recursive: true, force: true }); fs.mkdirSync(OUT, { recursive: true });
for (const p of parts) {
  if (!p || !/^[a-z0-9-]{1,32}$/.test(p.id || '')) throw new Error('a PMS part needs an id (a-z, 0-9, -)');
  const files = all.filter(f => !taken.has(f) && (p.files || []).some(pat => rx(pat).test(f)));
  if (!files.length) throw new Error('PMS part ' + p.id + ': no files match ' + JSON.stringify(p.files));
  lock[p.id] = {}; let size = 0;
  for (const f of files) {
    const src = path.join(GAME, ...f.split('/')), dst = path.join(OUT, p.id, ...f.split('/'));
    const b = fs.readFileSync(src); lock[p.id][f] = crypto.createHash('sha256').update(b).digest('hex'); size += b.length;
    fs.mkdirSync(path.dirname(dst), { recursive: true }); fs.renameSync(src, dst); taken.add(f);
  }
  const info = { id: p.id, name: String(p.name || p.id), desc: String(p.desc || ''), default: p.default !== false, required: !!p.required, version: VER || '', files: files.length, unpacked: size };
  fs.writeFileSync(path.join(OUT, p.id, 'pms.json'), JSON.stringify(info, null, 1));
  mods.push(info);
  console.log('PMS part ' + p.id + ': ' + files.length + ' files, ' + (size / 1e6).toFixed(1) + ' MB');
}
fs.writeFileSync(path.join(GAME, 'pms.lock.json'), JSON.stringify(lock));
fs.writeFileSync(path.join(OUT, 'modules.json'), JSON.stringify(mods, null, 1));
