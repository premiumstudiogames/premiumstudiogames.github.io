// BLOCK I C++: the original's 10 dungeons (DGN_DEF, built-in designs) and the Stargate (PBP0) to data/dungeons.json
// usage: node tools/gen_dungeons.js <original game.js> <src/mat_names.h> <out dungeons.json>
const fs = require('fs'); const js = fs.readFileSync(process.argv[2], 'utf8').split('\n');
const names = [...fs.readFileSync(process.argv[3], 'utf8').split('{').slice(1).join('{').matchAll(/"((?:[^"\\]|\\.)*)"/g)].map(m => m[1]);
const MCI = n => { const i = names.indexOf(n); return i > 0 ? i : 0; };
const MATS = names.map(n => ({n}));
const at = (p, from = 0) => { const i = js.findIndex((l, k) => k >= from && l.startsWith(p)); if (i < 0) throw new Error('missing ' + p); return i; };
const blockOf = (start, open = '[', close = ']') => { const i0 = at(start); let s = js.slice(i0).join('\n'); const a = s.indexOf(open); let d = 0; for (let j = a; j < s.length; j++) { if (s[j] === open) d++; else if (s[j] === close) { d--; if (!d) return s.slice(0, j + 1); } } };
const CHEST = MCI('صندوق'), INGOT = 67, COAL = MCI('فحم'), DIAM = MCI('ألماس'), HELM = MCI('دفة قارب'), CRYS = MCI('بلورة البوابة'), OBSID = MCI('أوبسيديان'), NESTH = MCI('قلب عش الزومبي');
const SOCK = MCI('قاعدة بلورة'), CRYOB = MCI('أوبسيديان باكي');
const src = [js.slice(at('const DGM_C='), at('const DGN_DEF=')).join('\n'), blockOf('const DGN_DEF='), 'const DG_LOOT_=' + blockOf('const DG_LOOT=', '{', '}').replace(/^const DG_LOOT=/, '') + ';', blockOf('const PBP0=')].join('\n');
let out;
eval(src + `\nout={DGN_DEF, DG_LOOT:DG_LOOT_, PBP0};`);
const hashf = (x, y, z) => { let h = (x * 374761393 + y * 668265263 + z * 2147483647) | 0; h = Math.imul(h ^ (h >>> 13), 1274126177); return ((h ^ (h >>> 16)) >>> 0) / 4294967296; };
const res = {dungeons: [], loot: {}, stargate: null};
for (const d of out.DGN_DEF) { const g = d.build(); const cells = []; for (const [k, m] of g.a) { const [x, y, z] = k.split(',').map(Number); cells.push([x, y, z, m]); }
  res.dungeons.push({id: d.id, n: d.n, d: d.d, guards: d.guards, boss: d.boss, loot: d.loot, cells}); }
const L = out.DG_LOOT(); for (const [k, v] of Object.entries(L)) res.loot[k] = v.filter(e => e[0]).map(e => [e[0], e[1], e[2], e[3]]);
const sg = []; for (let l = 0; l < out.PBP0.length; l++) for (let j = 0; j < 17; j++) for (let i = 0; i < 17; i++) { const c = out.PBP0[l][j][i]; if (c === 'o') sg.push([i, l, j, hashf(i, l * 7 + 3, j) < .3 ? CRYOB : OBSID]); else if (c === '*') sg.push([i, l, j, SOCK]); else if (c === 'G') sg.push([i, l, j, MCI('زجاج')]); }
res.stargate = sg;
fs.writeFileSync(process.argv[4], JSON.stringify(res));
console.log(res.dungeons.map(d => d.id + ':' + d.cells.length).join(' '), '· stargate', sg.length, '· loot', Object.keys(res.loot).join(','));
const miss = new Set(); for (const d of res.dungeons) for (const c of d.cells) if (c[3] === 3) miss.add(d.id); if (miss.size) console.log('fallback blocks in', [...miss].join(','));
