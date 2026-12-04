// Painting: the laid-out page as a list for the native painter (pw_paint.cpp), in CSS stacking order: shadows, backgrounds
// (colours, gradients, pictures), borders, text, pictures and canvases, form controls, outlines; transforms, opacity, clips.
// Also the order hit testing walks, and element.getBoundingClientRect.
(() => {
const G = globalThis, C = () => G.__css, Lay = () => G.__layout, N = () => G.__pw;
const len = (v, b) => G.__css.len(v, b);
let cmds = [], strs = [], strIdx = new Map(), fams = new Map();
const S = s => { let i = strIdx.get(s); if (i === undefined) { i = strs.length; strs.push(s); strIdx.set(s, i); } return i; };
const I6 = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
const NOCLIP = [0, 0, 0, 0, 0];
function pushM(m) { m = m || I6; for (let i = 0; i < 16; i++) cmds.push(m[i]); }
function pushClip(c) { c = c || NOCLIP; cmds.push(c[0], c[1], c[2], c[3], c[4] || 0); }
// ---- primitives
function rect(m, x, y, w, h, r, fill, bw, bc, clip) { if (w <= 0 || h <= 0) return; cmds.push(1); pushM(m); cmds.push(x, y, w, h, r[0], r[1], r[2], r[3], fill[0], fill[1], fill[2], fill[3], bw || 0, bc ? bc[0] : 0, bc ? bc[1] : 0, bc ? bc[2] : 0, bc ? bc[3] : 0); pushClip(clip); }
function shadow(m, x, y, w, h, r, col, blur, inset, box, clip) { cmds.push(2); pushM(m); cmds.push(x, y, w, h, r[0], r[1], r[2], r[3], col[0], col[1], col[2], col[3], blur, inset ? 1 : 0, box[0], box[1], box[2], box[3]); pushClip(clip); }
function image(m, x, y, w, h, r, kind, id, sx, sy, sw, sh, tint, opaque, premul, nearest, repeat, clip) { if (!id || w <= 0 || h <= 0) return; cmds.push(3); pushM(m); cmds.push(x, y, w, h, r[0], r[1], r[2], r[3], kind, id, sx, sy, sw, sh, tint[0], tint[1], tint[2], tint[3], opaque ? 1 : 0, premul ? 1 : 0, nearest ? 1 : 0, repeat ? 1 : 0); pushClip(clip); }
function text(m, x, y, cs, s, col, rtl, blur, clip) { if (!s || col[3] <= 0) return; cmds.push(4); pushM(m); cmds.push(x, y, cs.fontSize, col[0], col[1], col[2], col[3], S(s), S(cs.fontFamily), cs.fontWeightN, cs.fontStyle === 'italic' || cs.fontStyle === 'oblique' ? 1 : 0, cs.letterSpacingN, rtl ? 1 : 0, blur || 0); pushClip(clip); }
function gradient(m, x, y, w, h, r, kind, g, opacity, stops, clip) { if (w <= 0 || h <= 0 || !stops.length) return; cmds.push(5); pushM(m); cmds.push(x, y, w, h, r[0], r[1], r[2], r[3], kind, g[0], g[1], g[2], g[3], opacity, stops.length / 5); for (const v of stops) cmds.push(v); pushClip(clip); }

// ---- filter / backdrop-filter: a list for the painter (type, count, values): 1 colour matrix (4x5), 2 blur (sigma),
// 3 drop-shadow (dx dy sigma r g b a), 4 the pixel filter (an SVG <filter> like the game's #pix)
const fCache = new Map();
function filterList(s, cs) {
  if (!s || s === 'none') return null; const key = s + '|' + (cs.color || []).join(','); let r = fCache.get(key); if (r !== undefined) return r; r = [];
  const ctx = cs._ctx || { em: cs.fontSize, rem: 16, vw: G.innerWidth, vh: G.innerHeight }; const L = v => len(C().lengthOf(v, ctx), 0);
  const amt = (v, d) => { if (v === undefined || v === '') return d; v = String(v).trim(); return /%$/.test(v) ? parseFloat(v) / 100 : parseFloat(v); };
  let mat = null; const I = () => [1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0];
  const mul = (B, A) => { const o = new Array(20); for (let r2 = 0; r2 < 4; r2++) { for (let c = 0; c < 5; c++) { let v = 0; for (let k = 0; k < 4; k++) v += B[r2 * 5 + k] * A[k * 5 + c]; if (c === 4) v += B[r2 * 5 + 4]; o[r2 * 5 + c] = v; } } return o; };
  const push = M => { mat = mat ? mul(M, mat) : M; };
  const flush = () => { if (mat) { r.push(1, 20, ...mat); mat = null; } };
  const re = /([a-z-]+)\(((?:[^()]|\([^()]*\))*)\)/g; let m;
  while ((m = re.exec(s))) { const f = m[1], a = m[2].trim();
    if (f === 'brightness') { const b = amt(a, 1); push([b, 0, 0, 0, 0, 0, b, 0, 0, 0, 0, 0, b, 0, 0, 0, 0, 0, 1, 0]); }
    else if (f === 'contrast') { const c = amt(a, 1), o = .5 - .5 * c; push([c, 0, 0, 0, o, 0, c, 0, 0, o, 0, 0, c, 0, o, 0, 0, 0, 1, 0]); }
    else if (f === 'opacity') { const o = Math.min(1, amt(a, 1)); push([1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, o, 0]); }
    else if (f === 'invert') { const v = Math.min(1, amt(a, 1)), k = 1 - 2 * v; push([k, 0, 0, 0, v, 0, k, 0, 0, v, 0, 0, k, 0, v, 0, 0, 0, 1, 0]); }
    else if (f === 'grayscale') { const g = 1 - Math.min(1, amt(a, 1)); push([.2126 + .7874 * g, .7152 - .7152 * g, .0722 - .0722 * g, 0, 0, .2126 - .2126 * g, .7152 + .2848 * g, .0722 - .0722 * g, 0, 0, .2126 - .2126 * g, .7152 - .7152 * g, .0722 + .9278 * g, 0, 0, 0, 0, 0, 1, 0]); }
    else if (f === 'sepia') { const g = 1 - Math.min(1, amt(a, 1)); push([.393 + .607 * g, .769 - .769 * g, .189 - .189 * g, 0, 0, .349 - .349 * g, .686 + .314 * g, .168 - .168 * g, 0, 0, .272 - .272 * g, .534 - .534 * g, .131 + .869 * g, 0, 0, 0, 0, 0, 1, 0]); }
    else if (f === 'saturate') { const v = amt(a, 1); push([.213 + .787 * v, .715 - .715 * v, .072 - .072 * v, 0, 0, .213 - .213 * v, .715 + .285 * v, .072 - .072 * v, 0, 0, .213 - .213 * v, .715 - .715 * v, .072 + .928 * v, 0, 0, 0, 0, 0, 1, 0]); }
    else if (f === 'hue-rotate') { let d = parseFloat(a) || 0; if (/turn$/.test(a)) d *= 360; else if (/rad$/.test(a)) d *= 180 / Math.PI; else if (/grad$/.test(a)) d *= .9; const t = d * Math.PI / 180, c = Math.cos(t), n = Math.sin(t);
      push([.213 + c * .787 - n * .213, .715 - c * .715 - n * .715, .072 - c * .072 + n * .928, 0, 0, .213 - c * .213 + n * .143, .715 + c * .285 + n * .140, .072 - c * .072 - n * .283, 0, 0, .213 - c * .213 - n * .787, .715 - c * .715 + n * .715, .072 + c * .928 + n * .072, 0, 0, 0, 0, 0, 1, 0]); }
    else if (f === 'blur') { flush(); const b = a ? L(a) : 0; if (b > 0) r.push(2, 1, b); }
    else if (f === 'drop-shadow') { flush(); const toks = C().splitSpaces(a); const nums = [], cols = []; for (const t of toks) (/^[-+]?(\d|\.\d)/.test(t) || /^(calc|min|max)\(/.test(t) ? nums : cols).push(t);
      const col = cols.length ? C().color(cols.join(' '), cs.color) : cs.color; r.push(3, 7, L(nums[0] || '0'), L(nums[1] || '0'), L(nums[2] || '0') / 2, col[0], col[1], col[2], col[3]); }
    else if (f === 'url') { flush(); const id = a.replace(/^['"]?#?|['"]?$/g, ''); const fe = G.document.getElementById(id); if (fe && fe.querySelector && fe.querySelector('femorphology,feMorphology') && fe.querySelector('fetile,feTile')) r.push(4, 0); } }
  flush(); if (!r.length) r = null; if (fCache.size > 2000) fCache.clear(); fCache.set(key, r); return r; }
function filterReach(f) { let e = 0; for (let k = 0; k < f.length;) { const t = f[k], n = f[k + 1]; if (t === 2) e += f[k + 2] * 3; else if (t === 3) e += f[k + 4] * 3 + Math.abs(f[k + 2]) + Math.abs(f[k + 3]); else if (t === 4) e += 2; k += 2 + n; } return e; }
// the part of the screen a box and what's inside it covers (CSS px); the whole screen when it can't be told
function screenBounds(b0) { let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9, n = 0; const st = [b0];
  while (st.length) { const b = st.pop(); if (++n > 600) return null; if (!b.cs || b.cs.display === 'none') continue;
    if (b.w > 0 || b.h > 0) { const m = b._m; let pts = [[b.px, b.py], [b.px + b.w, b.py], [b.px + b.w, b.py + b.h], [b.px, b.py + b.h]];
      if (b.inlineBox && b.frags) pts = b.frags.flatMap(f => [[b.px + f.x, b.py + f.y], [b.px + f.x + f.w, b.py + f.y + f.h]]);
      for (const [x, y] of pts) { let X = x, Y = y; if (m) { const p = Lay().project(m, x, y); if (!(p[2] > 1e-6)) return null; X = p[0]; Y = p[1]; } if (X < x0) x0 = X; if (Y < y0) y0 = Y; if (X > x1) x1 = X; if (Y > y1) y1 = Y; } }
    if (b.lines) for (const L of b.lines) for (const it of L.items) if (it.cs) { const m = b._m, fs = it.cs.fontSize || 16; for (const [x, y] of [[b.px + it.x, b.py + it.y - fs], [b.px + it.x + (it.w || 0), b.py + it.y + fs * .5]]) { let X = x, Y = y; if (m) { const p = Lay().project(m, x, y); if (!(p[2] > 1e-6)) return null; X = p[0]; Y = p[1]; } if (X < x0) x0 = X; if (Y < y0) y0 = Y; if (X > x1) x1 = X; if (Y > y1) y1 = Y; } }
    for (const k of b.kids || []) if (k.kind !== 'text' && k.kind !== 'br') st.push(k); }
  return x0 <= x1 ? [x0, y0, x1, y1] : null; }
function layerBegin(b, f) { const e = filterReach(f) + 12; const sb = screenBounds(b); const W = G.innerWidth, H = G.innerHeight;
  const r = sb ? [Math.max(0, sb[0] - e), Math.max(0, sb[1] - e), Math.min(W, sb[2] + e), Math.min(H, sb[3] + e)] : [0, 0, W, H]; cmds.push(6, r[0], r[1], r[2], r[3]); }
function layerEnd(f) { cmds.push(7, 1, countF(f)); for (const v of f) cmds.push(v); }
function countF(f) { let n = 0; for (let k = 0; k < f.length; k += 2 + f[k + 1]) n++; return n; }
function backdrop(b, cs, M, clip, f) { cmds.push(8, countF(f)); for (const v of f) cmds.push(v); pushM(M); const r = radii(b, cs); cmds.push(b.px, b.py, b.w, b.h, r[0], r[1], r[2], r[3]); pushClip(clip); }
// ---- radii (fitted to the box like browsers do)
function radii(b, cs) { const w = b.w, h = b.h; let tl = len(cs.rTopLeft[0], w), tr = len(cs.rTopRight[0], w), br = len(cs.rBottomRight[0], w), bl = len(cs.rBottomLeft[0], w);
  const f = Math.min(1, w / Math.max(1e-6, tl + tr), w / Math.max(1e-6, bl + br), h / Math.max(1e-6, tl + bl), h / Math.max(1e-6, tr + br)); return [tl * f, tr * f, br * f, bl * f]; }
const shrinkR = (r, d) => r.map(v => Math.max(0, v - d));
const mulA = (c, a) => a >= 1 ? c : [c[0], c[1], c[2], c[3] * a];
// ---- CSS values for painting (cached per string)
const shCache = new Map();
function shadows(s, cs, isText) { if (!s || s === 'none') return []; const k = s + '|' + (isText ? 1 : 0); let r = shCache.get(k); if (r) return r; r = [];
  for (const part of C().splitTop(s, ',')) { const toks = C().splitSpaces(part.trim()); const nums = []; let col = null, inset = false; for (const t of toks) { if (t === 'inset') inset = true; else if (/^[-+]?(\d|\.\d)/.test(t) || /^(calc|min|max)\(/.test(t)) nums.push(t); else col = t; }
    const ctx = cs._ctx || { em: cs.fontSize, rem: 16, vw: G.innerWidth, vh: G.innerHeight }; const L = v => len(C().lengthOf(v, ctx), 0);
    r.push({ x: L(nums[0] || '0'), y: L(nums[1] || '0'), blur: L(nums[2] || '0'), spread: isText ? 0 : L(nums[3] || '0'), color: col, inset }); }
  if (shCache.size > 4000) shCache.clear(); shCache.set(k, r); return r; }
function colorOf(v, cs) { return v ? C().color(v, cs.color) : cs.color; }
// gradients: linear-gradient(...) / radial-gradient(...) -> {kind, stops, ...}
const grCache = new Map();
function parseGradient(s, cs) { let g = grCache.get(s); if (g !== undefined) return g; g = null;
  const m = /^(repeating-)?(linear|radial|conic)-gradient\((.*)\)$/s.exec(s.trim()); if (m) { const args = C().splitTop(m[3], ',').map(x => x.trim()); g = { kind: m[2], repeat: !!m[1], args }; }
  if (grCache.size > 2000) grCache.clear(); grCache.set(s, g); return g; }
function gradStops(list, total, cs) { const stops = []; for (const a of list) { const toks = C().splitSpaces(a); let col = null; const pos = []; for (const t of toks) { if (/^[-+]?(\d|\.\d)/.test(t) || /^calc\(/.test(t)) pos.push(t); else col = col ? col + ' ' + t : t; }
    const c = C().color(col || 'transparent', cs.color); if (!pos.length) stops.push([null, c]); else for (const p of pos) stops.push([len(C().lengthOf(p, cs._ctx || {}), total) / (total || 1), c]); }
  if (!stops.length) return []; if (stops[0][0] === null) stops[0][0] = 0; if (stops[stops.length - 1][0] === null) stops[stops.length - 1][0] = 1;
  for (let i = 1; i < stops.length; i++) if (stops[i][0] !== null && stops[i][0] < stops[i - 1][0]) stops[i][0] = stops[i - 1][0];
  for (let i = 1; i < stops.length; i++) if (stops[i][0] === null) { let j = i; while (stops[j][0] === null) j++; const a = stops[i - 1][0], b = stops[j][0]; for (let k = i; k < j; k++) stops[k][0] = a + (b - a) * (k - i + 1) / (j - i + 1); i = j; }
  const out = []; for (const [o, c] of stops) out.push(o, c[0], c[1], c[2], c[3]); return out; }
function paintGradient(m, x, y, w, h, r, g, cs, op, clip) {
  if (g.kind === 'linear') { let angle = Math.PI; let a0 = g.args[0]; let rest = g.args;
    if (/^to\s/.test(a0)) { rest = g.args.slice(1); const t = a0.slice(3).trim(); const dx = /right/.test(t) ? 1 : /left/.test(t) ? -1 : 0, dy = /bottom/.test(t) ? 1 : /top/.test(t) ? -1 : 0;
      if (dx && dy) angle = Math.atan2(dx * h, -dy * w) ; else angle = Math.atan2(dx, -dy); if (dx && dy) { angle = Math.atan2(dx / w, -dy / h); angle = Math.atan2(dx * w, -dy * h); angle = Math.atan2(dx, -dy * (w / h)); } }
    else if (/^-?[\d.]+(deg|rad|turn|grad)$/.test(a0)) { rest = g.args.slice(1); const n = parseFloat(a0); angle = /rad$/.test(a0) ? n : /turn$/.test(a0) ? n * 2 * Math.PI : /grad$/.test(a0) ? n * Math.PI / 200 : n * Math.PI / 180; }
    const sx = Math.sin(angle), sy = -Math.cos(angle); const L = Math.abs(w * sx) + Math.abs(h * sy); const cx = x + w / 2, cy = y + h / 2;
    const stops = gradStops(rest, L, cs); const x0 = cx - sx * L / 2, y0 = cy - sy * L / 2;
    gradient(m, x, y, w, h, r, 0, [x0, y0, sx * L, sy * L], op, stops, clip); return; }
  if (g.kind === 'radial') { let rest = g.args, shape = 'ellipse', size = 'farthest-corner', px = .5, py = .5, pxL = null, pyL = null, rx = null, ry = null;
    const first = g.args[0]; if (/(circle|ellipse|closest|farthest|at\s|^\d|^[\d.]+(px|%))/.test(first) && !C().color(first.split(' ')[0], cs.color)[3] && !/^(#|rgb|hsl)/.test(first) || /^(circle|ellipse)/.test(first) || /\bat\b/.test(first)) {
      rest = g.args.slice(1); const [sh, at] = first.split(/\s*\bat\b\s*/); for (const t of C().splitSpaces(sh || '')) { if (t === 'circle' || t === 'ellipse') shape = t; else if (/side|corner/.test(t)) size = t; else if (/^[\d.]/.test(t)) { if (rx === null) rx = t; else ry = t; } }
      if (at) { const p = C().splitSpaces(at); const ax = p[0] || 'center', ay = p[1] || 'center'; const kw = { left: 0, center: .5, right: 1, top: 0, bottom: 1 };
        if (kw[ax] !== undefined && (ax !== 'top' && ax !== 'bottom')) px = kw[ax]; else if (ax === 'top' || ax === 'bottom') { py = kw[ax]; } else pxL = ax; if (kw[ay] !== undefined) py = kw[ay]; else pyL = ay; } }
    const cx = x + (pxL !== null ? len(C().lengthOf(pxL, cs._ctx || {}), w) : px * w), cy = y + (pyL !== null ? len(C().lengthOf(pyL, cs._ctx || {}), h) : py * h);
    let RX, RY; const dl = cx - x, dr = x + w - cx, dt = cy - y, db = y + h - cy;
    if (rx !== null) { RX = len(C().lengthOf(rx, cs._ctx || {}), w); RY = ry !== null ? len(C().lengthOf(ry, cs._ctx || {}), h) : RX; }
    else if (/closest-side/.test(size)) { RX = Math.min(dl, dr); RY = Math.min(dt, db); if (shape === 'circle') RX = RY = Math.min(RX, RY); }
    else if (/farthest-side/.test(size)) { RX = Math.max(dl, dr); RY = Math.max(dt, db); if (shape === 'circle') RX = RY = Math.max(RX, RY); }
    else if (/closest-corner/.test(size)) { const fx = Math.min(dl, dr), fy = Math.min(dt, db); if (shape === 'circle') RX = RY = Math.hypot(fx, fy); else { RX = fx * Math.SQRT2; RY = fy * Math.SQRT2; } }
    else { const fx = Math.max(dl, dr), fy = Math.max(dt, db); if (shape === 'circle') RX = RY = Math.hypot(fx, fy); else { RX = fx * Math.SQRT2; RY = fy * Math.SQRT2; } }
    const stops = gradStops(rest, RX, cs); gradient(m, x, y, w, h, r, 1, [cx, cy, Math.max(RX, .01), Math.max(RY, .01)], op, stops, clip); return; }
  if (g.kind === 'conic') { const stops = gradStops(g.args.filter(a => !/^from|^at/.test(a)), 1, cs); gradient(m, x, y, w, h, r, 1, [x + w / 2, y + h / 2, w, h], op, stops, clip); } }
// pictures by URL (img src, url() in CSS): loaded once
const imgCache = new Map();
function urlImage(u) { let e = imgCache.get(u); if (e) return e; e = { id: 0, w: 0, h: 0, loading: true }; imgCache.set(u, e); G.__pwLoadImage(u, r => { e.loading = false; if (r) { e.id = r[0]; e.w = r[1]; e.h = r[2]; } G.__pwPaintDirty = true; }); return e; }
function bgLayers(cs) { const imgs = C().splitTop(String(cs.backgroundImage), ',').map(s => s.trim()); if (imgs.length === 1 && imgs[0] === 'none') return null;
  const pos = C().splitTop(String(cs.backgroundPosition), ',').map(s => s.trim()), size = C().splitTop(String(cs.backgroundSize), ',').map(s => s.trim()), rep = C().splitTop(String(cs.backgroundRepeat), ',').map(s => s.trim()), clip = C().splitTop(String(cs.backgroundClip), ',').map(s => s.trim()), org = C().splitTop(String(cs.backgroundOrigin), ',').map(s => s.trim());
  return imgs.map((im, i) => ({ im, pos: pos[i % pos.length], size: size[i % size.length], rep: rep[i % rep.length], clip: clip[i % clip.length], org: org[i % org.length] })); }
function paintBackground(b, cs, m, r, op, clip) {
  const layers = bgLayers(cs); const bcl = String(cs.backgroundClip).split(',').pop().trim();
  const bx = bcl === 'padding-box' || bcl === 'content-box' ? b.px + b.bl : b.px, by = bcl === 'padding-box' || bcl === 'content-box' ? b.py + b.bt : b.py, bw = bcl === 'padding-box' || bcl === 'content-box' ? b.w - b.bl - b.br : b.w, bh = bcl === 'padding-box' || bcl === 'content-box' ? b.h - b.bt - b.bb : b.h;
  const rr = bcl === 'border-box' ? r : shrinkR(r, Math.max(b.bl, b.bt));
  if (cs.bgColor[3] > 0) rect(m, bx, by, bw, bh, rr, mulA(cs.bgColor, op), 0, null, clip);
  if (!layers) return;
  for (let i = layers.length - 1; i >= 0; i--) { const L = layers[i]; let im = L.im; if (im === 'none') continue;
    // the area the picture is placed in (origin) and drawn in (clip)
    const og = L.org === 'border-box' ? [b.px, b.py, b.w, b.h] : L.org === 'content-box' ? [b.px + b.bl + b.pl, b.py + b.bt + b.pt, b.w - b.hx, b.h - b.hy] : [b.px + b.bl, b.py + b.bt, b.w - b.bl - b.br, b.h - b.bt - b.bb];
    const ca = L.clip === 'padding-box' ? [b.px + b.bl, b.py + b.bt, b.w - b.bl - b.br, b.h - b.bt - b.bb, shrinkR(r, b.bl)] : L.clip === 'content-box' ? [b.px + b.bl + b.pl, b.py + b.bt + b.pt, b.w - b.hx, b.h - b.hy, [0, 0, 0, 0]] : [b.px, b.py, b.w, b.h, r];
    const g = parseGradient(im, cs);
    if (g) { const [w, h] = bgSize(L.size, og[2], og[3], og[2], og[3], cs); const [px, py] = bgPos(L.pos, og[2] - w, og[3] - h, cs);
      if (w >= og[2] - .5 && h >= og[3] - .5 || /no-repeat/.test(L.rep)) paintGradient(m, og[0] + px, og[1] + py, w, h, w >= og[2] - .5 && h >= og[3] - .5 ? ca[4] : [0, 0, 0, 0], g, cs, op, clip);
      else tile(m, og, ca, w, h, px, py, L.rep, (x, y) => paintGradient(m, x, y, w, h, [0, 0, 0, 0], g, cs, op, clipIntersect(clip, ca, m)));
      continue; }
    const u = /^url\(\s*(['"]?)(.*?)\1\s*\)$/s.exec(im); if (!u) continue; const e = urlImage(u[2]); if (!e.id) continue;
    const [w, h] = bgSize(L.size, og[2], og[3], e.w, e.h, cs); const [px, py] = bgPos(L.pos, og[2] - w, og[3] - h, cs); const nearest = cs.imageRendering === 'pixelated' || cs.imageRendering === 'crisp-edges' || cs.imageRendering === '-moz-crisp-edges';
    const rep = L.rep; if (/no-repeat/.test(rep) || (w >= og[2] - .5 && h >= og[3] - .5 && px <= 0 && py <= 0)) { drawClipped(m, og[0] + px, og[1] + py, w, h, ca, 2, e.id, e.w, e.h, op, nearest, clip); }
    else tile(m, og, ca, w, h, px, py, rep, (x, y) => drawClipped(m, x, y, w, h, ca, 2, e.id, e.w, e.h, op, nearest, clip)); } }
// a picture placed at x y w h, cut to the area ca [x y w h radii]
function drawClipped(m, x, y, w, h, ca, kind, id, iw, ih, op, nearest, clip) {
  const x0 = Math.max(x, ca[0]), y0 = Math.max(y, ca[1]), x1 = Math.min(x + w, ca[0] + ca[2]), y1 = Math.min(y + h, ca[1] + ca[3]); if (x1 <= x0 || y1 <= y0) return;
  const sx = (x0 - x) / w * iw, sy = (y0 - y) / h * ih, sw = (x1 - x0) / w * iw, sh = (y1 - y0) / h * ih;
  const full = x0 === ca[0] && y0 === ca[1] && x1 === ca[0] + ca[2] && y1 === ca[1] + ca[3];
  image(m, x0, y0, x1 - x0, y1 - y0, full ? ca[4] : [0, 0, 0, 0], kind, id, sx, sy, sw, sh, [op, op, op, op], false, false, nearest, false, clip); }
function tile(m, og, ca, w, h, px, py, rep, f) { if (w < 1 || h < 1) return; const rx = !/repeat-y|no-repeat/.test(rep) || /^repeat-x/.test(rep), ry = !/repeat-x|no-repeat/.test(rep) || /^repeat-y/.test(rep);
  let x0 = og[0] + px, y0 = og[1] + py; if (rx) while (x0 > ca[0]) x0 -= w; if (ry) while (y0 > ca[1]) y0 -= h; let n = 0;
  for (let y = y0; y < ca[1] + ca[3] && n < 4000; y += h) { for (let x = x0; x < ca[0] + ca[2] && n < 4000; x += w) { f(x, y); n++; if (!rx) break; } if (!ry) break; } }
function clipIntersect(clip, ca, m) { return clip; }
function bgSize(s, W, H, iw, ih, cs) { s = String(s || 'auto').trim(); if (s === 'cover' || s === 'contain') { if (!iw || !ih) return [W, H]; const k = s === 'cover' ? Math.max(W / iw, H / ih) : Math.min(W / iw, H / ih); return [iw * k, ih * k]; }
  const p = C().splitSpaces(s); const ctx = cs._ctx || {}; let w = p[0] === 'auto' || !p[0] ? null : len(C().lengthOf(p[0], ctx), W), h = !p[1] || p[1] === 'auto' ? null : len(C().lengthOf(p[1], ctx), H);
  if (w === null && h === null) return [iw || W, ih || H]; if (w === null) w = ih ? h * iw / ih : W; if (h === null) h = iw ? w * ih / iw : H; return [w, h]; }
function bgPos(s, fx, fy, cs) { const p = C().splitSpaces(String(s || '0% 0%')); const ctx = cs._ctx || {}; let x = 0, y = 0; const kw = { left: 0, center: 50, right: 100, top: 0, bottom: 100 };
  let ax = p[0] || '0%', ay = p[1] || 'center'; if (ax === 'top' || ax === 'bottom') { const t = ax; ax = ay === 'center' ? 'center' : ay; ay = t; }
  const v = (t, free) => kw[t] !== undefined ? free * kw[t] / 100 : len(C().lengthOf(t, ctx), free);
  if (p.length === 4) { x = v(p[1], fx); if (p[0] === 'right') x = fx - x; y = v(p[3], fy); if (p[2] === 'bottom') y = fy - y; return [x, y]; }
  return [v(ax, fx), v(ay, fy)]; }
// ---- borders
function paintBorder(b, cs, m, r, op, clip) {
  const t = b.bt, rt = b.br, bo = b.bb, l = b.bl; if (!t && !rt && !bo && !l) return;
  const ct = cs.borderTopC, cr = cs.borderRightC, cb = cs.borderBottomC, cl = cs.borderLeftC;
  const same = t === rt && t === bo && t === l && eq(ct, cr) && eq(ct, cb) && eq(ct, cl) && cs.borderTopStyle === cs.borderLeftStyle;
  if (same) { if (ct[3] > 0) rect(m, b.px, b.py, b.w, b.h, r, [0, 0, 0, 0], t, styleColor(ct, cs.borderTopStyle, op), clip); return; }
  // sides of their own: each one a box ring clipped to its side (rounded corners kept for the uniform part)
  const sides = [[t, ct, cs.borderTopStyle, [b.px, b.py, b.w, t]], [rt, cr, cs.borderRightStyle, [b.px + b.w - rt, b.py, rt, b.h]], [bo, cb, cs.borderBottomStyle, [b.px, b.py + b.h - bo, b.w, bo]], [l, cl, cs.borderLeftStyle, [b.px, b.py, l, b.h]]];
  const anyR = r.some(x => x > 0);
  for (const [w, c, st, box] of sides) { if (!w || c[3] <= 0) continue; const col = styleColor(c, st, op);
    if (anyR) { const cc = [box[0], box[1], box[0] + box[2], box[1] + box[3], 0]; const mc = m ? null : cc; rect(m, b.px, b.py, b.w, b.h, r, [0, 0, 0, 0], w, col, m ? clip : intersect(clip, mc)); }
    else rect(m, box[0], box[1], box[2], box[3], [0, 0, 0, 0], col, 0, null, clip); } }
const eq = (a, c) => a[0] === c[0] && a[1] === c[1] && a[2] === c[2] && a[3] === c[3];
function styleColor(c, st, op) { let k = c; if (st === 'inset' || st === 'groove') k = [c[0] * .7, c[1] * .7, c[2] * .7, c[3]]; return mulA(k, op); }
function intersect(a, b) { if (!a || !(a[2] > a[0])) return b; if (!b) return a; return [Math.max(a[0], b[0]), Math.max(a[1], b[1]), Math.min(a[2], b[2]), Math.min(a[3], b[3]), Math.max(a[4] || 0, b[4] || 0)]; }

// ---------------------------------------------------------------- stacking order
function createsContext(b) { const cs = b.cs; if (!cs) return false; return (cs.position !== 'static' && cs.zIndexN !== null) || cs.position === 'fixed' || cs.position === 'sticky' || cs.opacity < 1 || cs.transform !== 'none' || (cs.filter && cs.filter !== 'none') || cs.mixBlendMode !== 'normal' || cs.isolation === 'isolate' || (cs.zIndexN !== null && b.parentBox && b.parentBox.cs && /flex|grid/.test(b.parentBox.cs.display)) || (cs.backdropFilter && cs.backdropFilter !== 'none') || cs.translate !== 'none' && cs.translate || cs.rotate !== 'none' && cs.rotate || cs.scale !== 'none' && cs.scale || /transform|opacity/.test(cs.willChange || ''); }
const isPositioned = b => b.cs && b.cs.position !== 'static';
// walk in paint order: visit(box, matrix, clip) for every box (used for painting and hit testing)
function paintOrder(root, visit) { ctxWalk(root, null, null, 1, visit); }
function ctxWalk(sc, m, clip, op, visit) {
  const cs = sc.cs; if (!cs || cs.display === 'none') return;
  const M = sc._m || null;
  const myOp = op * cs.opacity; if (myOp <= 0.001 && cs.opacity < 1) return;
  // layers inside this stacking context
  const layers = []; collectLayers(sc, layers, true);
  const fl = filterList(cs.filter, cs), bd = cs.backdropFilter && cs.backdropFilter !== 'none' ? filterList(cs.backdropFilter, cs) : null;
  if (bd) visit(sc, M, clip, myOp, 'backdrop', bd);
  if (fl) visit(sc, M, clip, myOp, 'begin', fl);
  visit(sc, M, clip, myOp, 'self');
  const own = childClip(sc, M, clip);
  const neg = layers.filter(l => l.z < 0).sort((a, b) => a.z - b.z), zero = layers.filter(l => l.z === 0 && l.ctx !== 'auto' || l.z === 0 && l.ctx === 'auto'), pos = layers.filter(l => l.z > 0).sort((a, b) => a.z - b.z);
  for (const l of neg) ctxWalk(l.b, l.m(M), l.clip(own, clip), myOp, visit);
  flowWalk(sc, M, own, myOp, visit, true);
  for (const l of zero.filter(l => l.z === 0)) ctxWalk(l.b, l.m(M), l.clip(own, clip), myOp, visit);
  for (const l of pos) ctxWalk(l.b, l.m(M), l.clip(own, clip), myOp, visit);
  if (fl) visit(sc, M, clip, myOp, 'end', fl);
}
// boxes that are positioned or make their own stacking context, below sc (not inside other contexts)
function collectLayers(b, out, top) { for (const k of b.kids || []) { if (!k.cs || k.kind === 'text' || k.kind === 'br' || !k.on && !k.inlineBox && k.w === undefined) continue; if (k.cs.visibility === 'collapse') continue;
    const ctx = createsContext(k); if (ctx || isPositioned(k)) { const z = k.cs.zIndexN === null ? 0 : k.cs.zIndexN; const path = pathFrom(k, out._sc || b);
      out.push({ b: k, z, ctx: ctx ? 'ctx' : 'auto', m: M => M, clip: (own, outer) => k.cs.position === 'fixed' ? null : clipFor(k, own) }); continue; }
    collectLayers(k, out, false); } }
function pathFrom() { return null; }
function clipFor(k, own) { // the clips of the boxes between k and its stacking context (overflow: hidden ancestors)
  let c = null; for (let p = k.parentBox; p; p = p.parentBox) { if (p._clip !== undefined) { c = p._clipOut; break; } } return c !== null ? c : own; }
function childClip(b, M, clip) { const cs = b.cs; let c = clip; if (cs.overflowX !== 'visible' || cs.overflowY !== 'visible' || cs.contain === 'paint' || cs.clipPath && /^inset/.test(cs.clipPath)) {
    let x0 = b.px + b.bl, y0 = b.py + b.bt, x1 = b.px + b.w - b.br, y1 = b.py + b.h - b.bt * 0 - b.bb;
    if (cs.overflowX === 'visible' && cs.overflowY !== 'visible') { x0 = -1e5; x1 = 1e5; } if (cs.overflowY === 'visible' && cs.overflowX !== 'visible') { y0 = -1e5; y1 = 1e5; }
    if (cs.clipPath && /^inset\(/.test(cs.clipPath)) { const p = C().splitSpaces(cs.clipPath.slice(6, -1).split(/\s+round\s+/)[0]); const f = p.map(v => len(C().lengthOf(v, cs._ctx || {}), b.w)); const t = f[0] || 0, r = f[1] ?? t, bo = f[2] ?? t, l = f[3] ?? r; x0 = b.px + l; y0 = b.py + t; x1 = b.px + b.w - r; y1 = b.py + b.h - bo; }
    let cc = [x0, y0, x1, y1, Math.max(0, radii(b, cs)[0] - b.bl)];
    if (M) { const big = 1e5; const pts = [[Math.max(x0, -big), Math.max(y0, -big)], [Math.min(x1, big), Math.max(y0, -big)], [Math.min(x1, big), Math.min(y1, big)], [Math.max(x0, -big), Math.min(y1, big)]].map(([x, y]) => Lay().project(M, x, y));
      cc = pts.some(p => !(p[2] > 1e-6)) ? null : [Math.min(...pts.map(p => p[0])), Math.min(...pts.map(p => p[1])), Math.max(...pts.map(p => p[0])), Math.max(...pts.map(p => p[1])), 0]; }
    c = cc ? intersect(clip, cc) : clip; }
  b._clip = true; b._clipOut = c; return c; }
// normal flow boxes inside a stacking context: blocks, then their inline content
function flowWalk(b, M, clip, op, visit, isRoot) {
  for (const k of b.kids || []) { if (!k.cs || k.kind === 'text' || k.kind === 'br') continue; if (createsContext(k) || isPositioned(k)) continue;
    if (k.cs.display === 'none') continue; const kc = childClip(k, M, clip);
    visit(k, k._m || null, clip, op, 'self'); flowWalk(k, k._m || null, kc, op, visit, false); }
  visit(b, M, b._clipOut !== undefined ? b._clipOut : clip, op, 'content'); }

// ---------------------------------------------------------------- painting one box
function paintBox(b, M, clip, op, what, f) {
  const cs = b.cs; if (!cs) return; const el = b.el;
  if (what === 'begin') { layerBegin(b, f); return; } if (what === 'end') { layerEnd(f); return; } if (what === 'backdrop') { if (b.on && cs.visibility !== 'hidden') backdrop(b, cs, M, clip, f); return; }
  if (what === 'self') { if (cs.visibility === 'hidden' || !b.on && !b.inlineBox) return;
    if (b.inlineBox) { for (const f of b.frags || []) paintDecor({ px: b.px + f.x, py: b.py + f.y, w: f.w, h: f.h, bt: b.bt, bb: b.bb, bl: b.bl, br: b.br, hx: b.hx, hy: b.hy, pl: b.pl, pt: b.pt }, cs, M, clip, op); return; }
    paintDecor(b, cs, M, clip, op); return; }
  // content: text lines, replaced content, then the outline
  if (cs.visibility === 'hidden' && !b.lines) return;
  if (b.lines && b.lines.length) paintText(b, M, clip, op);
  if (b.replaced && el && cs.visibility !== 'hidden') paintReplaced(b, cs, M, clip, op);
  if (cs.outlineW > 0 && cs.outlineStyle !== 'none' && cs.visibility !== 'hidden') { const o = len(cs.outlineOffset, 0) + cs.outlineW; const r = radii(b, cs).map(v => v > 0 ? v + o : 0); rect(M, b.px - o, b.py - o, b.w + 2 * o, b.h + 2 * o, r, [0, 0, 0, 0], cs.outlineW, mulA(cs.outlineC, op), clip); }
  if (el && G.__pwScrollbars && (cs.overflowY === 'auto' || cs.overflowY === 'scroll')) G.__pwScrollbars(b, M, clip, op, rect);
}
function paintDecor(b, cs, M, clip, op) {
  const r = radii(b, cs); const sh = shadows(cs.boxShadow, cs, false);
  for (let i = sh.length - 1; i >= 0; i--) { const s = sh[i]; if (s.inset) continue; const c = mulA(colorOf(s.color, cs), op); if (c[3] <= 0) continue;
    const x = b.px + s.x - s.spread, y = b.py + s.y - s.spread, w = b.w + 2 * s.spread, h = b.h + 2 * s.spread; const rr = r.map(v => v > 0 ? Math.max(0, v + s.spread) : 0);
    if (s.blur <= 0.01) { const cl = clip; rect(M, x, y, w, h, rr, c, 0, null, cl); } else shadow(M, x, y, w, h, rr, c, s.blur, false, [b.px, b.py, b.w, b.h], clip); }
  paintBackground(b, cs, M, r, op, clip);
  paintBorder(b, cs, M, r, op, clip);
  for (let i = sh.length - 1; i >= 0; i--) { const s = sh[i]; if (!s.inset) continue; const c = mulA(colorOf(s.color, cs), op); if (c[3] <= 0) continue;
    const ix = b.px + b.bl, iy = b.py + b.bt, iw = b.w - b.bl - b.br, ih = b.h - b.bt - b.bb; const ir = shrinkR(r, b.bl);
    shadow(M, ix + s.x + s.spread, iy + s.y + s.spread, iw - 2 * s.spread, ih - 2 * s.spread, ir.map(v => Math.max(0, v - s.spread)), c, Math.max(s.blur, .5), true, [ix, iy, iw, ih], clip); } }
function paintText(b, M, clip, op) {
  const owner = b.cs; const ell = owner.textOverflow === 'ellipsis' && owner.overflowX !== 'visible'; const right = b.px + b.w - b.br - b.pr, left = b.px + b.bl + b.pl;
  for (const L of b.lines) for (const it of L.items) { if (it.t !== 'w') continue; const cs = it.cs; if (cs.visibility === 'hidden') continue;
    let s = it.s; let x = b.px + it.x, y = b.py + it.y; const rtl = Lay().RTL_RE.test(s); let w = it.w;
    if (ell && x + w > right + .5 && owner.direction !== 'rtl') { if (x >= right) continue; const avail = right - x - Lay().measure(cs, '…', false); let cut = ''; for (const ch of s) { if (Lay().measure(cs, cut + ch, false) > avail) break; cut += ch; } s = cut + '…'; }
    if (ell && x < left - .5 && owner.direction === 'rtl') { if (x + w <= left) continue; s = '…' + s; }
    const col = mulA(cs.color, op); const sh = shadows(cs.textShadow, cs, true);
    for (let i = sh.length - 1; i >= 0; i--) { const t = sh[i]; const c = mulA(colorOf(t.color, cs), op);
      if (t.blur > 0.3) { const sg = t.blur / 2, e = sg * 3 + 2, fs = cs.fontSize; let r = [x + t.x - e, y + t.y - fs * 1.2 - e, x + t.x + w + e, y + t.y + fs * .5 + e];   // a blurred shadow: the run alone in a layer, blurred
        if (M) { const pts = [[r[0], r[1]], [r[2], r[1]], [r[2], r[3]], [r[0], r[3]]].map(([px, py]) => Lay().project(M, px, py)); r = pts.some(p => !(p[2] > 1e-6)) ? [0, 0, G.innerWidth, G.innerHeight] : [Math.min(...pts.map(p => p[0])), Math.min(...pts.map(p => p[1])), Math.max(...pts.map(p => p[0])), Math.max(...pts.map(p => p[1]))]; }
        cmds.push(6, Math.max(0, r[0]), Math.max(0, r[1]), Math.min(G.innerWidth, r[2]), Math.min(G.innerHeight, r[3])); text(M, x + t.x, y + t.y, cs, s, c, rtl, 0, clip); cmds.push(7, 1, 1, 2, 1, sg); }
      else text(M, x + t.x, y + t.y, cs, s, c, rtl, 0, clip); }
    if (cs.textStrokeN > 0) { const sc = mulA(cs.textStrokeC, op); const d = cs.textStrokeN * .5; for (const [dx, dy] of [[-d, 0], [d, 0], [0, -d], [0, d]]) text(M, x + dx, y + dy, cs, s, sc, rtl, 0, clip); }
    text(M, x, y, cs, s, col, rtl, 0, clip);
    if (cs.textDecorationLine === 'underline' || it.ul) rect(M, x, y + cs.fontSize * .12, w, Math.max(1, cs.fontSize / 14), [0, 0, 0, 0], col, 0, null, clip); } }
// ---- replaced content: pictures, canvases, form controls, SVG
const ACCENT = [0, .459, 1, 1];
function paintReplaced(b, cs, M, clip, op) {
  const el = b.el, x = b.px + b.bl + b.pl, y = b.py + b.bt + b.pt, w = b.w - b.hx, h = b.h - b.hy; const r = radii(b, cs); const nearest = cs.imageRendering === 'pixelated' || cs.imageRendering === 'crisp-edges';
  const fitted = (iw, ih) => { const of = cs.objectFit; if (of === 'contain' || of === 'cover' || of === 'scale-down') { let k = of === 'cover' ? Math.max(w / iw, h / ih) : Math.min(w / iw, h / ih); if (of === 'scale-down') k = Math.min(1, k); const fw = iw * k, fh = ih * k; return [x + (w - fw) / 2, y + (h - fh) / 2, fw, fh]; } if (of === 'none') return [x + (w - iw) / 2, y + (h - ih) / 2, iw, ih]; return [x, y, w, h]; };
  const ir = shrinkR(r, b.bl + b.pl);
  switch (el.localName) {
    case 'img': { if (!el._img) return; const [fx, fy, fw, fh] = fitted(el._nw, el._nh); drawClipped(M, fx, fy, fw, fh, [x, y, w, h, ir], 2, el._img, el._nw, el._nh, op, nearest, clip); return; }
    case 'canvas': { const s = el._pwSource(); if (!s) return; const iw = el.width, ih = el.height; const [fx, fy, fw, fh] = fitted(iw, ih); const gl = s.kind === 3;
      image(M, fx, fy, fw, fh, ir, s.kind, s.id, 0, 0, iw, ih, [op, op, op, op], gl && el._ctx && !el._ctx._attrs.alpha, gl && el._ctx && el._ctx._attrs.premultipliedAlpha, nearest, false, clip); return; }
    case 'svg': { const id = G.__pwSvg ? G.__pwSvg(el, w, h, cs) : 0; if (id) image(M, x, y, w, h, [0, 0, 0, 0], 1, id, 0, 0, Math.max(1, Math.round(w * (G.devicePixelRatio || 1))), Math.max(1, Math.round(h * (G.devicePixelRatio || 1))), [op, op, op, op], false, false, false, false, clip); return; }
    case 'input': return paintInput(b, cs, M, clip, op, x, y, w, h);
    case 'select': { const o = el.options[el.selectedIndex]; const t = o ? o.textContent.trim() : ''; const rtl = cs.direction === 'rtl'; const lh = Lay().lineHeightOf(cs); const m = Lay().metrics(cs); const base = y + (h - lh) / 2 + (lh - (m[0] + m[1]) * cs.fontSize) / 2 + m[0] * cs.fontSize;
      const tw = Lay().measure(cs, t, Lay().RTL_RE.test(t)); text(M, rtl ? x + w - tw - 2 : x + 2, base, cs, t, mulA(cs.color, op), Lay().RTL_RE.test(t), 0, clip); chevron(M, rtl ? x + 8 : x + w - 8, y + h / 2, Math.max(7, cs.fontSize * .55), mulA(cs.color, op), clip); return; }
    case 'textarea': { const v = el.value || ''; const lh = Lay().lineHeightOf(cs); const m = Lay().metrics(cs); let yy = y + (lh - (m[0] + m[1]) * cs.fontSize) / 2 + m[0] * cs.fontSize; const sy = el._sy || 0;
      for (const line of (v || el.placeholder || '').split('\n')) { const c = v ? cs.color : [cs.color[0], cs.color[1], cs.color[2], cs.color[3] * .5]; text(M, x, yy - sy, cs, line, mulA(c, op), Lay().RTL_RE.test(line), 0, intersect(clip, [x, y, x + w, y + h, 0])); yy += lh; }
      if (G.document._focus === el && G.__pwCaretOn) { const lines = v.split('\n'); const last = lines[lines.length - 1]; rect(M, x + Lay().measure(cs, last, false), yy - lh - m[0] * cs.fontSize - sy, 1, cs.fontSize * 1.1, [0, 0, 0, 0], mulA(cs.color, op), 0, null, clip); } return; }
    case 'progress': { const v = Math.max(0, Math.min(1, el.value / (el.max || 1))); rect(M, x, y, w, h, [h / 2, h / 2, h / 2, h / 2], mulA([.9, .9, .9, 1], op), 0, null, clip); rect(M, x, y, w * v, h, [h / 2, h / 2, h / 2, h / 2], mulA(accent(cs), op), 0, null, clip); return; } } }
function accent(cs) { return cs.accentColor && cs.accentColor !== 'auto' ? C().color(cs.accentColor, cs.color) : ACCENT; }
function paintInput(b, cs, M, clip, op, x, y, w, h) {
  const el = b.el, t = el.type, A = accent(cs);
  if (t === 'range') { const mn = el.hasAttribute('min') ? +el.min : 0, mx = el.hasAttribute('max') ? +el.max : 100; const v = +el.value; const f = mx > mn ? (v - mn) / (mx - mn) : 0; const rtl = cs.direction === 'rtl';
    const th = Math.min(16, h), tr = 4, cy = y + h / 2; const tx0 = x + th / 2, tx1 = x + w - th / 2; const px = rtl ? tx1 - (tx1 - tx0) * f : tx0 + (tx1 - tx0) * f;
    rect(M, x, cy - tr / 2, w, tr, [2, 2, 2, 2], mulA([.82, .82, .82, 1], op), 0, null, clip);
    if (rtl) rect(M, px, cy - tr / 2, x + w - px, tr, [2, 2, 2, 2], mulA(A, op), 0, null, clip); else rect(M, x, cy - tr / 2, px - x, tr, [2, 2, 2, 2], mulA(A, op), 0, null, clip);
    rect(M, px - th / 2, cy - th / 2, th, th, [th / 2, th / 2, th / 2, th / 2], mulA(A, op), 0, null, clip); return; }
  if (t === 'checkbox') { const on = el.checked; const s = Math.min(w, h); rect(M, x, y, s, s, [2, 2, 2, 2], mulA(on ? A : [1, 1, 1, 1], op), on ? 0 : 1, mulA([.46, .46, .46, 1], op), clip);
    if (on) text(M, x + s * .12, y + s * .88, { fontSize: s * .95, fontFamily: 'sans-serif', fontWeightN: 700, fontStyle: 'normal', letterSpacingN: 0 }, '✓', mulA([1, 1, 1, 1], op), false, 0, clip); return; }
  if (t === 'radio') { const on = el.checked; const s = Math.min(w, h); rect(M, x, y, s, s, [s / 2, s / 2, s / 2, s / 2], mulA([1, 1, 1, 1], op), 1, mulA(on ? A : [.46, .46, .46, 1], op), clip); if (on) rect(M, x + s * .25, y + s * .25, s * .5, s * .5, [s / 4, s / 4, s / 4, s / 4], mulA(A, op), 0, null, clip); return; }
  if (t === 'color') { const c = C().color(el.value || '#000000'); rect(M, x + 2, y + 2, w - 4, h - 4, [1, 1, 1, 1], mulA(c, op), 0, null, clip); return; }
  if (t === 'hidden' || t === 'file') return;
  // text-like: the value (or placeholder) and the caret
  let v = el.value; const ph = !v; if (t === 'password') v = '•'.repeat(v.length); const s = v || el.placeholder || ''; const rtl = cs.direction === 'rtl' || Lay().RTL_RE.test(s);
  const lh = Lay().lineHeightOf(cs); const m = Lay().metrics(cs); const base = y + (h - (m[0] + m[1]) * cs.fontSize) / 2 + m[0] * cs.fontSize; const tw = Lay().measure(cs, s, Lay().RTL_RE.test(s));
  const al = cs.textAlign; const tx = al === 'center' ? x + (w - tw) / 2 : (al === 'right' || al === 'end' && cs.direction !== 'rtl' || (al === 'start' || al === 'left' && false) && cs.direction === 'rtl' || cs.direction === 'rtl' && al === 'start') ? x + w - tw : x;
  const c = ph ? [cs.color[0], cs.color[1], cs.color[2], cs.color[3] * .45] : cs.color; const cc = intersect(clip, M ? null : [x - 1, y, x + w + 1, y + h, 0]);
  text(M, tx, base, cs, s, mulA(c, op), Lay().RTL_RE.test(s), 0, cc);
  if (G.document._focus === el && G.__pwCaretOn) { const before = (t === 'password' ? '•'.repeat(el.selectionStart || 0) : (el.value || '').slice(0, el.selectionStart ?? (el.value || '').length)); let cx = Lay().RTL_RE.test(s) ? tx + tw - Lay().measure(cs, before, true) : tx + Lay().measure(cs, before, false); if (ph) cx = cs.direction === 'rtl' || al === 'right' ? tx + tw : al === 'center' ? x + w / 2 : x;
    rect(M, cx, base - m[0] * cs.fontSize, 1, (m[0] + m[1]) * cs.fontSize, [0, 0, 0, 0], mulA(cs.caretColor && cs.caretColor !== 'auto' ? C().color(cs.caretColor, cs.color) : cs.color, op), 0, null, clip); } }

// the drop-down arrow of a <select>: two short bars (a "v")
function mat4mul(A, B) { const o = new Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) { let v = 0; for (let k = 0; k < 4; k++) v += A[k * 4 + r] * B[c * 4 + k]; o[c * 4 + r] = v; } return o; }
function chevron(M, cx, cy, size, col, clip, up) { const L = size * .62, t = Math.max(1.2, size * .16), q = up ? -1 : 1;
  for (const [dx, ang] of [[-size * .22, q * Math.PI / 4], [size * .22, -q * Math.PI / 4]]) { const c = Math.cos(ang), s2 = Math.sin(ang); const R = [c, s2, 0, 0, -s2, c, 0, 0, 0, 0, 1, 0, cx + dx, cy, 0, 1];
    rect(M ? mat4mul(M, R) : R, -L / 2, -t / 2, L, t, [t / 2, t / 2, t / 2, t / 2], col, 0, null, clip); } }
// ---------------------------------------------------------------- the page
function paintPage() {
  cmds = []; strs = []; strIdx.clear();
  const root = Lay().root; if (!root) return;
  paintOrder(root, (b, M, clip, op, what, f) => paintBox(b, M, clip, op, what, f));
  if (G.__pwOverlays) G.__pwOverlays({ rect, text, image });   // the select drop-down, the colour picker ...
  const bg = pageBackground();
  const tj = performance.now(); N().paint(new Float32Array(cmds), strs, bg[0], bg[1], bg[2], 1); G.__pwPaintNative = (G.__pwPaintNative || 0) + performance.now() - tj;
  if (G.__webglUnbind) G.__webglUnbind();
}
function pageBackground() { const d = G.document; const h = d.documentElement, b = d.body; const hc = h && h._cs && h._cs.bgColor; if (hc && hc[3] > 0) return hc; const bc = b && b._cs && b._cs.bgColor; if (bc && bc[3] > 0) return bc; return [1, 1, 1, 1]; }
// element.getBoundingClientRect: the border box after transforms
Element.prototype._rect = function () { const b = this._box; if (!b || !b.on) return null; let m = null;
  m = b._m || null;
  let x = b.px, y = b.py, w = b.w, h = b.h; if (b.inlineBox && b.frags && b.frags.length) { let x0 = 1e9, y0 = 1e9, x1 = -1e9, y1 = -1e9; for (const f of b.frags) { x0 = Math.min(x0, b.px + f.x); y0 = Math.min(y0, b.py + f.y); x1 = Math.max(x1, b.px + f.x + f.w); y1 = Math.max(y1, b.py + f.y + f.h); } x = x0; y = y0; w = x1 - x0; h = y1 - y0; }
  if (!m) return { x, y, w, h }; const pts = [[x, y], [x + w, y], [x + w, y + h], [x, y + h]].map(([px, py]) => Lay().project(m, px, py));
  const xs = pts.map(p => p[0]), ys = pts.map(p => p[1]); return { x: Math.min(...xs), y: Math.min(...ys), w: Math.max(...xs) - Math.min(...xs), h: Math.max(...ys) - Math.min(...ys) }; };
G.__pwPaintOrder = (root, f) => paintOrder(root, (b, M, clip, op, what) => { if (what === 'self') f(b, M, clip ? [clip[0], clip[1], clip[2], clip[3]] : null); });
G.__paint = { paintPage, rect, text, image, radii, urlImage, imgCache, chevron };
})();
