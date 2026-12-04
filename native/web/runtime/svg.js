// SVG: inline <svg> elements and .svg pictures, drawn with the canvas 2D (paths, shapes, groups, transforms, viewBox,
// fill / stroke / opacity, currentColor, gradients, <use>, text); also new Path2D("M0 0 L...")
'use strict';
(() => {
  const G = globalThis, C = () => G.__css;
  // ---- path data -> canvas path calls (all commands, relative ones, smooth curves, arcs)
  function pathData(d, p) {
    const toks = String(d || '').match(/[MmLlHhVvCcSsQqTtAaZz]|[-+]?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?/g) || []; let i = 0, cmd = '', x = 0, y = 0, sx = 0, sy = 0, cx = 0, cy = 0, qx = 0, qy = 0, prev = '';
    const num = () => +toks[i++]; const isNum = () => i < toks.length && !/^[A-Za-z]$/.test(toks[i]);
    // the arc flags may be written together ("a2 2 0 110 4": large=1 sweep=1 x=0)
    const flag = () => { const t = toks[i]; if (t === '0' || t === '1') { i++; return +t; } if (/^[01]/.test(t)) { toks[i] = t.slice(1); return +t[0]; } i++; return +t ? 1 : 0; };
    while (i < toks.length) {
      if (/^[A-Za-z]$/.test(toks[i])) cmd = toks[i++]; else if (!cmd) { i++; continue; }
      const rel = cmd === cmd.toLowerCase() && cmd !== 'z' ? 1 : 0, C1 = cmd.toUpperCase(), ox = rel ? x : 0, oy = rel ? y : 0;
      switch (C1) {
        case 'M': x = num() + ox; y = num() + oy; sx = x; sy = y; p.moveTo(x, y); cmd = rel ? 'l' : 'L'; break;
        case 'L': x = num() + ox; y = num() + oy; p.lineTo(x, y); break;
        case 'H': x = num() + (rel ? x : 0); p.lineTo(x, y); break;
        case 'V': y = num() + (rel ? y : 0); p.lineTo(x, y); break;
        case 'C': { const a = num() + ox, b = num() + oy; cx = num() + ox; cy = num() + oy; x = num() + ox; y = num() + oy; p.bezierCurveTo(a, b, cx, cy, x, y); break; }
        case 'S': { const a = /[CS]/.test(prev) ? 2 * x - cx : x, b = /[CS]/.test(prev) ? 2 * y - cy : y; cx = num() + ox; cy = num() + oy; x = num() + ox; y = num() + oy; p.bezierCurveTo(a, b, cx, cy, x, y); break; }
        case 'Q': qx = num() + ox; qy = num() + oy; x = num() + ox; y = num() + oy; p.quadraticCurveTo(qx, qy, x, y); break;
        case 'T': qx = /[QT]/.test(prev) ? 2 * x - qx : x; qy = /[QT]/.test(prev) ? 2 * y - qy : y; x = num() + ox; y = num() + oy; p.quadraticCurveTo(qx, qy, x, y); break;
        case 'A': { const rx = Math.abs(num()), ry = Math.abs(num()), rot = num(), large = flag(), sweep = flag(); const x2 = num() + ox, y2 = num() + oy; arc(p, x, y, rx, ry, rot, large, sweep, x2, y2); x = x2; y = y2; break; }
        case 'Z': p.closePath(); x = sx; y = sy; break;
        default: i++; }
      prev = C1; if (C1 === 'Z') { if (isNum()) cmd = 'L'; else cmd = ''; }
      if (!isNum() && i < toks.length && !/^[A-Za-z]$/.test(toks[i])) i++; } }
  // endpoint arc -> center arc (SVG 1.1 F.6.5)
  function arc(p, x1, y1, rx, ry, phiDeg, fa, fs, x2, y2) {
    if (!rx || !ry) { p.lineTo(x2, y2); return; } if (x1 === x2 && y1 === y2) return;
    const phi = phiDeg * Math.PI / 180, c = Math.cos(phi), s = Math.sin(phi), dx = (x1 - x2) / 2, dy = (y1 - y2) / 2;
    const x1p = c * dx + s * dy, y1p = -s * dx + c * dy; const lam = x1p * x1p / (rx * rx) + y1p * y1p / (ry * ry); if (lam > 1) { const k = Math.sqrt(lam); rx *= k; ry *= k; }
    let num = rx * rx * ry * ry - rx * rx * y1p * y1p - ry * ry * x1p * x1p; num = Math.max(0, num); let co = Math.sqrt(num / (rx * rx * y1p * y1p + ry * ry * x1p * x1p)); if (fa === fs) co = -co;
    const cxp = co * rx * y1p / ry, cyp = -co * ry * x1p / rx; const cx = c * cxp - s * cyp + (x1 + x2) / 2, cy = s * cxp + c * cyp + (y1 + y2) / 2;
    const ang = (ux, uy, vx, vy) => Math.atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    const t1 = ang(1, 0, (x1p - cxp) / rx, (y1p - cyp) / ry); let dt = ang((x1p - cxp) / rx, (y1p - cyp) / ry, (-x1p - cxp) / rx, (-y1p - cyp) / ry);
    if (!fs && dt > 0) dt -= 2 * Math.PI; else if (fs && dt < 0) dt += 2 * Math.PI;
    p.ellipse(cx, cy, rx, ry, phi, t1, t1 + dt, !fs); }
  G.__pwSvgPath = pathData;
  // new Path2D("svg path data")
  const P2 = G.Path2D; if (P2 && !P2._svg) { G.Path2D = class Path2D extends P2 { constructor(p) { super(typeof p === 'string' ? null : p); if (typeof p === 'string') pathData(p, this); } }; G.Path2D._svg = true; }

  // ---- drawing a tree
  const SKIP = new Set(['defs', 'title', 'desc', 'filter', 'clippath', 'mask', 'lineargradient', 'radialgradient', 'symbol', 'style', 'metadata', 'pattern', 'marker', 'script', 'foreignobject']);
  const n0 = (v, d = 0) => { const n = parseFloat(v); return isFinite(n) ? n : d; };
  function styleOf(el) { const o = {}; const s = el.getAttribute('style'); if (s) for (const part of s.split(';')) { const k = part.indexOf(':'); if (k > 0) o[part.slice(0, k).trim().toLowerCase()] = part.slice(k + 1).trim(); } return o; }
  const PROPS = ['fill', 'stroke', 'stroke-width', 'opacity', 'fill-opacity', 'stroke-opacity', 'fill-rule', 'stroke-linecap', 'stroke-linejoin', 'stroke-miterlimit', 'stroke-dasharray', 'stroke-dashoffset', 'display', 'visibility', 'font-size', 'font-family', 'font-weight', 'text-anchor', 'color', 'stop-color', 'stop-opacity'];
  function propsOf(el, inh) {
    const st = styleOf(el), o = Object.assign({}, inh); o.opacity = 1;
    // a CSS-styled element (inline <svg> in the page): its computed fill / stroke / color
    for (const k of PROPS) { let v = st[k]; if (v === undefined) v = el.getAttribute(k); if (v !== null && v !== undefined && v !== '' && v !== 'inherit') o[k] = String(v).replace(/\s*!important$/, ''); }
    if (o.color && typeof o.color === 'string' && o.color !== inh.color) o._cur = C().color(o.color.toLowerCase(), inh._cur);
    return o; }
  function rgba(v, cur, alpha, root) {
    if (!v || v === 'none' || v === 'transparent') return null; v = v.trim();
    const m = /^url\(\s*['"]?#([^'")]+)['"]?\s*\)/.exec(v); if (m) return { ref: m[1], alpha };
    const c = C().color(v === 'currentColor' ? 'currentcolor' : v.toLowerCase(), cur); if (!c) return null;
    return 'rgba(' + Math.round(c[0] * 255) + ',' + Math.round(c[1] * 255) + ',' + Math.round(c[2] * 255) + ',' + (c[3] * alpha) + ')'; }
  function transform(ctx, s) {
    if (!s) return; const re = /(matrix|translate|scale|rotate|skewX|skewY)\s*\(([^)]*)\)/g; let m;
    while ((m = re.exec(s))) { const a = m[2].split(/[\s,]+/).filter(Boolean).map(Number);
      switch (m[1]) {
        case 'matrix': ctx.transform(a[0], a[1], a[2], a[3], a[4], a[5]); break;
        case 'translate': ctx.translate(a[0] || 0, a[1] || 0); break;
        case 'scale': ctx.scale(a[0], a.length > 1 ? a[1] : a[0]); break;
        case 'rotate': { const r = (a[0] || 0) * Math.PI / 180; if (a.length > 2) { ctx.translate(a[1], a[2]); ctx.rotate(r); ctx.translate(-a[1], -a[2]); } else ctx.rotate(r); break; }
        case 'skewX': ctx.transform(1, 0, Math.tan(a[0] * Math.PI / 180), 1, 0, 0); break;
        case 'skewY': ctx.transform(1, Math.tan(a[0] * Math.PI / 180), 0, 1, 0, 0); break; } } }
  function byId(root, id) { if (!id) return null; const all = root.querySelectorAll ? root.querySelectorAll('[id]') : []; for (const e of all) if (e.getAttribute('id') === id) return e; return G.document ? G.document.getElementById(id) : null; }
  function gradient(ctx, root, ref, alpha, box) {
    const g = byId(root, ref); if (!g) return null; const tag = g.localName.toLowerCase(); let stopsEl = g;
    const href = (g.getAttribute('href') || g.getAttribute('xlink:href') || '').replace(/^#/, ''); if (href && !g.querySelector('stop')) { const h = byId(root, href); if (h) stopsEl = h; }
    const obb = (g.getAttribute('gradientunits') || 'objectBoundingBox') !== 'userSpaceOnUse';
    const U = (v, d, size, off) => { if (v === null || v === undefined) v = d; const s = String(v); const n = parseFloat(s); const f = /%$/.test(s) ? n / 100 : n; return obb ? off + f * size : (/%$/.test(s) ? off + f * size : n); };
    let gr; if (tag === 'lineargradient') gr = ctx.createLinearGradient(U(g.getAttribute('x1'), '0%', box[2], box[0]), U(g.getAttribute('y1'), '0%', box[3], box[1]), U(g.getAttribute('x2'), '100%', box[2], box[0]), U(g.getAttribute('y2'), '0%', box[3], box[1]));
    else { const r = U(g.getAttribute('r'), '50%', Math.max(box[2], box[3]), 0), cx = U(g.getAttribute('cx'), '50%', box[2], box[0]), cy = U(g.getAttribute('cy'), '50%', box[3], box[1]); gr = ctx.createRadialGradient(U(g.getAttribute('fx'), null, box[2], box[0]) || cx, U(g.getAttribute('fy'), null, box[3], box[1]) || cy, 0, cx, cy, r); }
    for (const s of stopsEl.querySelectorAll('stop')) { const sp = propsOf(s, {}); const off = String(s.getAttribute('offset') || '0'); let o = parseFloat(off); if (/%$/.test(off)) o /= 100;
      const c = C().color(String(sp['stop-color'] || 'black').toLowerCase(), [0, 0, 0, 1]) || [0, 0, 0, 1]; const a = c[3] * n0(sp['stop-opacity'], 1) * alpha;
      try { gr.addColorStop(Math.max(0, Math.min(1, o)), 'rgba(' + Math.round(c[0] * 255) + ',' + Math.round(c[1] * 255) + ',' + Math.round(c[2] * 255) + ',' + a + ')'); } catch (e) {} }
    return gr; }
  function shape(el, tag, p) {
    const A = k => n0(el.getAttribute(k));
    switch (tag) {
      case 'path': pathData(el.getAttribute('d'), p); return [0, 0, 0, 0];
      case 'rect': { const x = A('x'), y = A('y'), w = A('width'), h = A('height'); let rx = el.getAttribute('rx'), ry = el.getAttribute('ry'); rx = rx === null ? (ry === null ? 0 : +ry) : +rx; ry = ry === null ? rx : +ry; rx = Math.min(rx, w / 2); ry = Math.min(ry, h / 2);
        if (!rx && !ry) p.rect(x, y, w, h); else { p.moveTo(x + rx, y); p.lineTo(x + w - rx, y); p.ellipse(x + w - rx, y + ry, rx, ry, 0, -Math.PI / 2, 0); p.lineTo(x + w, y + h - ry); p.ellipse(x + w - rx, y + h - ry, rx, ry, 0, 0, Math.PI / 2); p.lineTo(x + rx, y + h); p.ellipse(x + rx, y + h - ry, rx, ry, 0, Math.PI / 2, Math.PI); p.lineTo(x, y + ry); p.ellipse(x + rx, y + ry, rx, ry, 0, Math.PI, Math.PI * 1.5); p.closePath(); }
        return [x, y, w, h]; }
      case 'circle': { const r = A('r'); p.moveTo(A('cx') + r, A('cy')); p.arc(A('cx'), A('cy'), r, 0, Math.PI * 2); p.closePath(); return [A('cx') - r, A('cy') - r, 2 * r, 2 * r]; }
      case 'ellipse': { const rx = A('rx'), ry = A('ry'); p.moveTo(A('cx') + rx, A('cy')); p.ellipse(A('cx'), A('cy'), rx, ry, 0, 0, Math.PI * 2); p.closePath(); return [A('cx') - rx, A('cy') - ry, 2 * rx, 2 * ry]; }
      case 'line': p.moveTo(A('x1'), A('y1')); p.lineTo(A('x2'), A('y2')); return [Math.min(A('x1'), A('x2')), Math.min(A('y1'), A('y2')), Math.abs(A('x2') - A('x1')), Math.abs(A('y2') - A('y1'))];
      case 'polyline': case 'polygon': { const v = String(el.getAttribute('points') || '').split(/[\s,]+/).filter(Boolean).map(Number); for (let i = 0; i + 1 < v.length; i += 2) i ? p.lineTo(v[i], v[i + 1]) : p.moveTo(v[i], v[i + 1]); if (tag === 'polygon') p.closePath(); return [0, 0, 0, 0]; } }
    return null; }
  function pathBox(p) { let x0 = Infinity, y0 = Infinity, x1 = -Infinity, y1 = -Infinity; const a = p._p; for (let i = 0; i < a.length;) { const op = a[i++]; const n = { 1: 2, 2: 2, 3: 4, 4: 6, 5: 6, 6: 4, 7: 0, 9: 8 }[op] || 0; const pts = op === 5 ? [a[i] - a[i + 2], a[i + 1] - a[i + 2], a[i] + a[i + 2], a[i + 1] + a[i + 2]] : op === 9 ? [a[i] - a[i + 2], a[i + 1] - a[i + 3], a[i] + a[i + 2], a[i + 1] + a[i + 3]] : op === 6 ? [a[i], a[i + 1], a[i] + a[i + 2], a[i + 1] + a[i + 3]] : a.slice(i, i + n);
      for (let k = 0; k + 1 < pts.length; k += 2) { x0 = Math.min(x0, pts[k]); y0 = Math.min(y0, pts[k + 1]); x1 = Math.max(x1, pts[k]); y1 = Math.max(y1, pts[k + 1]); } i += n; }
    return isFinite(x0) ? [x0, y0, x1 - x0, y1 - y0] : [0, 0, 0, 0]; }
  function draw(ctx, el, inh, root, depth) {
    if (depth > 40 || el.nodeType !== 1) return; const tag = el.localName.toLowerCase(); if (SKIP.has(tag)) return;
    const pr = propsOf(el, inh); if (pr.display === 'none') return;
    ctx.save(); transform(ctx, el.getAttribute('transform')); const op = n0(pr.opacity, 1); ctx.globalAlpha *= op;
    if (tag === 'svg' && depth > 0) { const x = n0(el.getAttribute('x')), y = n0(el.getAttribute('y')); ctx.translate(x, y); const vb = viewBox(el), w = n0(el.getAttribute('width'), vb ? vb[2] : 0), h = n0(el.getAttribute('height'), vb ? vb[3] : 0); if (vb) fit(ctx, vb, w, h, el.getAttribute('preserveaspectratio')); }
    if (tag === 'svg' || tag === 'g' || tag === 'a' || tag === 'switch') { for (const k of el.children) draw(ctx, k, pr, root, depth + 1); ctx.restore(); return; }
    if (tag === 'use') { const ref = byId(root, (el.getAttribute('href') || el.getAttribute('xlink:href') || '').replace(/^#/, '')); if (ref) { ctx.translate(n0(el.getAttribute('x')), n0(el.getAttribute('y')));
        if (ref.localName.toLowerCase() === 'symbol') { const vb = viewBox(ref); const sp = propsOf(ref, pr); if (vb) fit(ctx, vb, n0(el.getAttribute('width'), vb[2]), n0(el.getAttribute('height'), vb[3]), ref.getAttribute('preserveaspectratio')); for (const k of ref.children) draw(ctx, k, sp, root, depth + 1); }
        else draw(ctx, ref, pr, root, depth + 1); } ctx.restore(); return; }
    if (pr.visibility === 'hidden') { ctx.restore(); return; }
    if (tag === 'text') { text(ctx, el, pr, root); ctx.restore(); return; }
    if (tag === 'image') { ctx.restore(); return; }
    const p = new G.Path2D(); let box = shape(el, tag, p); if (!box) { ctx.restore(); return; } if (!box[2] && !box[3]) box = pathBox(p);
    const fill = rgba(pr.fill === undefined ? 'black' : pr.fill, pr._cur || [0, 0, 0, 1], n0(pr['fill-opacity'], 1), root);
    if (fill && tag !== 'line') { ctx.fillStyle = fill.ref ? gradient(ctx, root, fill.ref, fill.alpha, box) || 'transparent' : fill; ctx.fill(p, pr['fill-rule'] === 'evenodd' ? 'evenodd' : 'nonzero'); }
    const stroke = rgba(pr.stroke, pr._cur || [0, 0, 0, 1], n0(pr['stroke-opacity'], 1), root);
    if (stroke) { ctx.strokeStyle = stroke.ref ? gradient(ctx, root, stroke.ref, stroke.alpha, box) || 'transparent' : stroke; ctx.lineWidth = n0(pr['stroke-width'], 1); ctx.lineCap = pr['stroke-linecap'] || 'butt'; ctx.lineJoin = pr['stroke-linejoin'] || 'miter'; ctx.miterLimit = n0(pr['stroke-miterlimit'], 4);
      const da = pr['stroke-dasharray'] && pr['stroke-dasharray'] !== 'none' ? String(pr['stroke-dasharray']).split(/[\s,]+/).map(Number).filter(isFinite) : []; ctx.setLineDash(da); ctx.lineDashOffset = n0(pr['stroke-dashoffset']); ctx.stroke(p); }
    ctx.restore(); }
  function text(ctx, el, pr, root) {
    const size = n0(pr['font-size'], 16), fam = pr['font-family'] || 'sans-serif', wt = pr['font-weight'] || 'normal'; ctx.font = wt + ' ' + size + 'px ' + fam;
    ctx.textAlign = pr['text-anchor'] === 'middle' ? 'center' : pr['text-anchor'] === 'end' ? 'right' : 'left'; ctx.textBaseline = 'alphabetic';
    const fill = rgba(pr.fill === undefined ? 'black' : pr.fill, pr._cur || [0, 0, 0, 1], n0(pr['fill-opacity'], 1), root); if (!fill || fill.ref) return; ctx.fillStyle = fill;
    ctx.fillText(el.textContent.replace(/\s+/g, ' ').trim(), n0(el.getAttribute('x')) + n0(el.getAttribute('dx')), n0(el.getAttribute('y')) + n0(el.getAttribute('dy'))); }
  function viewBox(el) { const v = el.getAttribute('viewbox'); if (!v) return null; const a = v.split(/[\s,]+/).map(Number); return a.length === 4 && a.every(isFinite) && a[2] > 0 && a[3] > 0 ? a : null; }
  function fit(ctx, vb, w, h, par) {
    par = String(par || 'xMidYMid meet'); if (/^none/.test(par)) { ctx.scale(w / vb[2], h / vb[3]); ctx.translate(-vb[0], -vb[1]); return; }
    const slice = /slice/.test(par), s = slice ? Math.max(w / vb[2], h / vb[3]) : Math.min(w / vb[2], h / vb[3]);
    const ax = /xMin/.test(par) ? 0 : /xMax/.test(par) ? 1 : 0.5, ay = /YMin/.test(par) ? 0 : /YMax/.test(par) ? 1 : 0.5;
    ctx.translate((w - vb[2] * s) * ax, (h - vb[3] * s) * ay); ctx.scale(s, s); ctx.translate(-vb[0], -vb[1]); }
  function render(svg, w, h, scale, cur, key) {
    const W = Math.max(1, Math.round(w * scale)), H = Math.max(1, Math.round(h * scale));
    const cv = G.document.createElement('canvas'); cv.width = W; cv.height = H; const ctx = cv.getContext('2d'); ctx.scale(scale, scale);
    const vb = viewBox(svg); if (vb) fit(ctx, vb, w, h, svg.getAttribute('preserveaspectratio'));
    draw(ctx, svg, { _cur: cur, color: null }, svg, 0); return cv; }
  // inline <svg> in the page (painter): a canvas kept while nothing changes
  const kept = new WeakMap();
  G.__pwSvg = (el, w, h, cs) => {
    if (w <= 0 || h <= 0) return 0; const scale = G.devicePixelRatio || 1; const cur = cs && cs.color || [0, 0, 0, 1];
    const key = Math.round(w * scale) + 'x' + Math.round(h * scale) + '|' + cur.join(',') + '|' + el.innerHTML + '|' + (el.getAttribute('viewbox') || '') + '|' + (el.getAttribute('style') || '');
    const k = kept.get(el); if (k && k.key === key) return k.id;
    if (k && k.cv) k.cv.width = k.cv.height = 0;
    const cv = render(el, w, h, scale, cur); const s = cv._pwSource(); kept.set(el, { key, id: s.id, cv }); return s.id; };
  // .svg pictures (img src, CSS backgrounds, data: URLs): [picture id, width, height]
  G.__pwSvgImage = textSrc => {
    try { const box = G.document.createElement('div'); box.innerHTML = String(textSrc).replace(/<\?xml[^>]*\?>/, '').replace(/<!DOCTYPE[^>]*>/i, ''); const svg = box.querySelector('svg'); if (!svg) return null;
      const vb = viewBox(svg); const ws = svg.getAttribute('width'), hs = svg.getAttribute('height');
      let w = ws && !/%$/.test(ws) ? n0(ws) : 0, h = hs && !/%$/.test(hs) ? n0(hs) : 0; if (!w && !h) { w = vb ? vb[2] : 300; h = vb ? vb[3] : 150; } else if (!w) w = vb ? h * vb[2] / vb[3] : h; else if (!h) h = vb ? w * vb[3] / vb[2] : w;
      w = Math.max(1, Math.round(w)); h = Math.max(1, Math.round(h));
      const cv = render(svg, w, h, 1, [0, 0, 0, 1]); const s = cv._pwSource(); const px = G.__pw.srcPixels(s.kind, s.id); if (!px) return null;
      cv.width = cv.height = 0; const id = G.__pw.imgFromRGBA(new Uint8Array(px), w, h); return id ? [id, w, h] : null; } catch (e) { G.__host && G.__host.log && G.__host.log('svg: ' + (e && e.stack || e)); return null; } };
})();
