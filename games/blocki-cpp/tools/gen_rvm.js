// BLOCK I C++: the original's 1 cm voxel weapon models (RVM, 00.01.16) baked to data/rvm.bin
// usage: node tools/gen_rvm.js <original game.js> <out rvm.bin>
// per model: name, anchors (cm: grip, lh, muzzle, rail, under, sight, sr, eyeX, tip), voxels (x y z int16, rgb, flags: 1 metal, 2 magazine, 4 string)
const fs = require('fs'); const js = fs.readFileSync(process.argv[2], 'utf8').split('\n');
const at = (p, from = 0) => { const i = js.findIndex((l, k) => k >= from && l.startsWith(p)); if (i < 0) throw new Error('missing ' + p); return i; };
const rk = at('const RK='), mesh = at('function rvMesh'), att = at('// ---------------- attachments, drawn onto'), wc = at('Object.assign(WCLS,', att);
const rl0 = at("const R5="), rl1 = js.findIndex((l, k) => k > rl0 && l.startsWith('];')), bu = at('function rvBuild'), side = at('function rvSideCells');
const src = [js.slice(rk, mesh), js.slice(att, wc), js.slice(rl0, rl1 + 1), js.slice(bu, side)].map(x => x.join('\n')).join('\n');
const THREE = {}; const OFFICIAL = {keys: {}}; const RVEDIT = {};
const out = []; let rv;
eval(src.replace(/^let RVEDIT=\{\};?/m, '') + '\nrv = {RLIST, rvBuild, RVM};');
const parts = [];
for (const w of rv.RLIST) {
  const look = w[4], L = Object.assign({}, look); const fac = look;
  L.opt = (fac.opt === 'carry' || fac.opt === 'ghost') ? fac.opt : null; L.sup = L.brake = L.fh = L.bipod = L.vgrip = L.agrip = L.laser = L.light = L.xmag = false;
  L.noGrip = (fac.hg === 'fgrip' || fac.hg === 'fgripw'); if (L.mag === 'drum') delete L.mag;
  let r; try { r = rv.rvBuild(look, L, null); } catch (e) { console.error('model', w[0], e.message); continue; }
  if (!r) { console.error('no model', w[0]); continue; }
  const A = r.A, vox = [...r.B.C.values()];
  const g = (v, i, d = 0) => (Array.isArray(v) && v[i] != null ? +v[i] : d);
  const anc = [g(A.grip, 0), g(A.grip, 1), g(A.lh, 0), g(A.lh, 1), g(A.muzzle, 0), g(A.muzzle, 1), A.rail ? g(A.rail, 0) : -999, A.rail ? g(A.rail, 1) : 0, A.rail ? g(A.rail, 2) : 0,
    A.under ? g(A.under, 0) : -999, A.under ? g(A.under, 1) : 0, +A.sight || 0, +A.sr || 0, +A.eyeX || -40, A.tip ? g(A.tip, 0) : -999, A.tip ? g(A.tip, 1) : 0];
  const nb = Buffer.from(w[0], 'utf8'); const h = Buffer.alloc(2 + nb.length + anc.length * 4 + 4); let o = 0;
  h.writeUInt16LE(nb.length, o); o += 2; nb.copy(h, o); o += nb.length; for (const f of anc) { h.writeFloatLE(f, o); o += 4; } h.writeUInt32LE(vox.length, o);
  const vb = Buffer.alloc(vox.length * 10); vox.forEach((v, i) => { const q = i * 10; vb.writeInt16LE(v.x, q); vb.writeInt16LE(v.y, q + 2); vb.writeInt16LE(v.z, q + 4); vb[q + 6] = (v.c >> 16) & 255; vb[q + 7] = (v.c >> 8) & 255; vb[q + 8] = v.c & 255; vb[q + 9] = (v.m ? 1 : 0) | (v.p === 'mag' ? 2 : 0) | (v.p === 'str' ? 4 : 0); });
  parts.push(h, vb); out.push(w[0] + ' ' + vox.length);
}
const hdr = Buffer.alloc(8); hdr.write('RVM1', 0); hdr.writeUInt32LE(out.length, 4);
fs.writeFileSync(process.argv[3], Buffer.concat([hdr, ...parts])); console.log(out.length, 'models', fs.statSync(process.argv[3]).size, 'bytes');
