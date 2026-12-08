// Layout: block and inline flow (text wrapping, right-to-left lines), inline-block, flexbox, grid, absolute / fixed / relative
// positioning, overflow and scrolling, transforms; and hit testing. Each element gets el._box (border box: x, y relative to
// its parent box, px, py on the page before transforms, w, h, paddings / borders / margins, lines of text).
(() => {
const G = globalThis, C = () => G.__css, N = () => G.__pw;
const len = (v, b) => C().len(v, b);
const isAuto = v => v === 'auto' || v === undefined || v === null || v === '' || typeof v === 'string';
// ---------------------------------------------------------------- text measuring (cached)
const mcache = new Map(); let mcN = 0;
function fontKey(cs) { return cs.fontFamily + '|' + cs.fontWeightN + '|' + (cs.fontStyle === 'italic' || cs.fontStyle === 'oblique' ? 1 : 0) + '|' + cs.fontSize + '|' + cs.letterSpacingN; }
function measure(cs, s, rtl) { const k = fontKey(cs) + '|' + (rtl ? 1 : 0) + '|' + s; let w = mcache.get(k); if (w !== undefined) return w;
  w = N().measure(s, cs.fontFamily, cs.fontWeightN, cs.fontStyle === 'italic', cs.fontSize, cs.letterSpacingN, !!rtl); if (++mcN > 60000) { mcache.clear(); mcN = 0; } mcache.set(k, w); return w; }
const metCache = new Map();
function metrics(cs) { const k = cs.fontFamily + '|' + cs.fontWeightN; let m = metCache.get(k); if (!m) { m = N().fontMetrics(cs.fontFamily, cs.fontWeightN, cs.fontStyle === 'italic'); metCache.set(k, m); } return m; }
function lineHeightOf(cs) { if (cs.lineHeightN == null) { const m = metrics(cs); return cs.fontSize * (m[0] + m[1] + m[2]); } if (cs.lineHeightIsFactor) return cs.lineHeightN * cs.fontSize; return cs.lineHeightPx; }
const RTL_RE = /[֐-ࣿיִ-﷿ﹰ-ﻼ]/, LTR_RE = /[A-Za-zÀ-ɏͰ-ϿЀ-ӿ]/;
const strongDir = s => RTL_RE.test(s) ? 1 : LTR_RE.test(s) ? 2 : 0;
function transformText(s, cs) { const t = cs.textTransform; if (t === 'uppercase') return s.toUpperCase(); if (t === 'lowercase') return s.toLowerCase(); if (t === 'capitalize') return s.replace(/(^|\s)(\S)/g, (m, a, b) => a + b.toUpperCase()); return s; }

// ---------------------------------------------------------------- the box tree
// a box: { el, cs, kind, kids: [boxes], text (for text items), ... }  kinds: block, inline, atomic (inline-block / replaced), text, br, flex, grid
const ATOMIC = new Set(['img', 'canvas', 'input', 'select', 'textarea', 'button', 'svg', 'video', 'progress', 'iframe']);
function outerDisplay(cs) { const d = cs.display; return d === 'inline' || d === 'inline-block' || d === 'inline-flex' || d === 'inline-grid' || d === 'inline-table' ? 'inline' : 'block'; }
function innerKind(el, cs) { const d = cs.display; if (d === 'flex' || d === 'inline-flex') return 'flex'; if (d === 'grid' || d === 'inline-grid') return 'grid'; return 'flow'; }
function build(el, cs) {
  const b = { el, cs, kids: [], abs: [] };
  b.inner = innerKind(el, cs); b.replaced = ATOMIC.has(el.localName) && el.localName !== 'button';
  if (b.replaced) return b;
  const addPseudo = (pcs, which) => { if (!pcs || pcs.display === 'none') return; const t = contentText(pcs, el); const pb = { el: null, pseudo: which, owner: el, cs: pcs, kids: [], abs: [], inner: innerKind(null, pcs) };
    if (t) pb.kids.push({ text: t, cs: pcs, kind: 'text' }); pushChild(b, pb, pcs); if (which === 'before') el._beforeBox = pb; else el._afterBox = pb; };
  el._beforeBox = el._afterBox = null;
  addPseudo(el._before, 'before');
  for (const c of el.childNodes) {
    if (c.nodeType === 3) { if (c._d) b.kids.push({ text: c._d, cs, kind: 'text', node: c }); continue; }
    if (c.nodeType !== 1) continue; const ccs = c._cs; if (!ccs || ccs.display === 'none') { if (c._box) c._box.on = false; continue; }
    if (ccs.display === 'contents') { const sub = build(c, ccs); for (const k of sub.kids) pushChild(b, k, k.cs); b.abs.push(...sub.abs); if (c._box) c._box.on = false; continue; }
    if (c.localName === 'br') { b.kids.push({ kind: 'br', cs: ccs, el: c }); continue; }
    pushChild(b, build(c, ccs), ccs); }
  addPseudo(el._after, 'after');
  return b; }
function pushChild(b, kb, kcs) { if (kcs.position === 'absolute' || kcs.position === 'fixed') { kb.absolute = true; b.kids.push(kb); return; } b.kids.push(kb); }
function contentText(pcs, el) { const c = String(pcs.content || ''); if (c === 'none' || c === 'normal') return ''; let out = '';
  for (const t of C().splitSpaces(c)) { const m = /^(["'])(.*)\1$/.exec(t); if (m) out += m[2].replace(/\\([0-9a-f]{1,6})\s?/gi, (x, h) => String.fromCodePoint(parseInt(h, 16))).replace(/\\(.)/g, '$1'); else { const a = /^attr\(\s*([\w-]+)\s*\)$/.exec(t); if (a && el) out += el.getAttribute(a[1]) || ''; else if (t === 'open-quote') out += '"'; else if (t === 'close-quote') out += '"'; } }
  return out; }
const isBlockLevel = k => k.kind !== 'text' && k.kind !== 'br' && !k.absolute && k.cs && outerDisplay(k.cs) === 'block' && !(k.cs.float && k.cs.float !== 'none' && false);

// ---------------------------------------------------------------- sizes of a box's edges
function edges(b, cbw) { const cs = b.cs; const L = v => typeof v === 'number' ? v : len(v, cbw);
  b.mt = isAuto(cs.marginTop) ? 0 : L(cs.marginTop); b.mb = isAuto(cs.marginBottom) ? 0 : L(cs.marginBottom); b.ml = isAuto(cs.marginLeft) ? 0 : L(cs.marginLeft); b.mr = isAuto(cs.marginRight) ? 0 : L(cs.marginRight);
  b.pt = L(cs.paddingTop) || 0; b.pb = L(cs.paddingBottom) || 0; b.pl = L(cs.paddingLeft) || 0; b.pr = L(cs.paddingRight) || 0;
  b.bt = cs.borderTopW; b.bb = cs.borderBottomW; b.bl = cs.borderLeftW; b.br = cs.borderRightW;
  if (b.replaced && b.el && (b.el.localName === 'input' || b.el.localName === 'select' || b.el.localName === 'textarea' || b.el.localName === 'button') && cs.appearance !== 'none') {}
  b.hx = b.pl + b.pr + b.bl + b.br; b.hy = b.pt + b.pb + b.bt + b.bb; }
// a specified width -> border-box width (null: auto)
function specW(b, cbw) { const v = b.cs.width; if (v === 'auto' || v === undefined || (typeof v === 'string' && !/content|stretch|fill/.test(v))) return null;
  if (v === 'max-content' || v === 'fit-content') return 'fit'; if (v === 'min-content') return 'min'; if (typeof v === 'string') return null; if (v && typeof v === 'object' && cbw == null) return null;
  const w = len(v, cbw); return b.cs.boxSizing === 'border-box' ? Math.max(w, b.hx) : w + b.hx; }
function specH(b, cbh) { const v = b.cs.height; if (v === 'auto' || v === undefined || typeof v === 'string') return null; if (v && typeof v === 'object' && cbh == null) return null; const h = len(v, cbh); return b.cs.boxSizing === 'border-box' ? Math.max(h, b.hy) : h + b.hy; }
function clampW(b, w, cbw) { const cs = b.cs; const bs = cs.boxSizing === 'border-box' ? 0 : b.hx;
  if (cs.maxWidth !== 'none' && typeof cs.maxWidth !== 'string' && !(typeof cs.maxWidth === 'object' && cbw == null)) w = Math.min(w, len(cs.maxWidth, cbw) + bs);
  if (cs.minWidth !== 'auto' && typeof cs.minWidth !== 'string' && !(typeof cs.minWidth === 'object' && cbw == null)) w = Math.max(w, len(cs.minWidth, cbw) + bs);
  return Math.max(w, b.hx); }
function clampH(b, h, cbh) { const cs = b.cs; const bs = cs.boxSizing === 'border-box' ? 0 : b.hy;
  if (cs.maxHeight !== 'none' && typeof cs.maxHeight !== 'string' && !(typeof cs.maxHeight === 'object' && cbh == null)) h = Math.min(h, len(cs.maxHeight, cbh) + bs);
  if (cs.minHeight !== 'auto' && typeof cs.minHeight !== 'string' && !(typeof cs.minHeight === 'object' && cbh == null)) h = Math.max(h, len(cs.minHeight, cbh) + bs);
  return Math.max(h, b.hy); }

// ---------------------------------------------------------------- intrinsic widths (min-content, max-content), border box
function intrinsic(b) {
  if (b._intr) return b._intr; edges(b, 0); let mn = 0, mx = 0;
  const sw = specW(b, null);
  if (b.replaced) { const r = replacedSize(b, null, null); mn = mx = r[0] + b.hx; }
  else if (sw !== null && typeof sw === 'number') { mn = mx = sw; }
  else if (b.inner === 'flex' && !/column/.test(b.cs.flexDirection)) { const gap = len(b.cs.columnGapN, 0) || 0; let n = 0; for (const k of b.kids) { if (k.absolute || k.kind === 'text' && !k.text.trim()) continue; const ki = k.kind === 'text' ? textIntr(k) : withMargins(k); mx += ki[1]; mn = b.cs.flexWrap === 'nowrap' ? mn + ki[0] : Math.max(mn, ki[0]); n++; } if (n > 1) { mx += gap * (n - 1); if (b.cs.flexWrap === 'nowrap') mn += gap * (n - 1); } mn += b.hx; mx += b.hx; }
  else if (b.inner === 'grid') { const cols = gridColumnsIntr(b); mn = cols[0] + b.hx; mx = cols[1] + b.hx; }
  else { // flow: inline content on lines, blocks stacked
    let lineMax = 0, lineMin = 0, inl = false;
    const flushLine = () => { mx = Math.max(mx, lineMax); lineMax = 0; };
    for (const k of b.kids) { if (k.absolute) continue;
      if (k.kind === 'text') { const t = textIntr(k); lineMax += t[1]; mn = Math.max(mn, t[0]); inl = true; if (k.cs.whiteSpace === 'pre' || k.cs.whiteSpace === 'pre-wrap' || k.cs.whiteSpace === 'pre-line') { const lines = k.text.split('\n'); if (lines.length > 1) { lineMax = Math.max(...lines.map(l => measure(k.cs, l, RTL_RE.test(l)))); flushLine(); } } continue; }
      if (k.kind === 'br') { flushLine(); continue; }
      if (outerDisplay(k.cs) === 'inline') { const t = k.inner === 'flow' && !k.replaced && k.cs.display === 'inline' ? intrinsicInline(k) : withMargins(k); lineMax += t[1]; mn = Math.max(mn, t[0]); continue; }
      flushLine(); const t = withMargins(k); mx = Math.max(mx, t[1]); mn = Math.max(mn, t[0]); }
    flushLine(); mn += b.hx; mx += b.hx; }
  mn = clampWIntr(b, mn); mx = clampWIntr(b, mx);
  return b._intr = [Math.min(mn, mx), mx]; }
function clampWIntr(b, w) { const cs = b.cs; const bs = cs.boxSizing === 'border-box' ? 0 : b.hx; if (typeof cs.maxWidth === 'number') w = Math.min(w, cs.maxWidth + bs); if (typeof cs.minWidth === 'number') w = Math.max(w, cs.minWidth + bs); return w; }
function withMargins(k) { const t = intrinsic(k); const m = (typeof k.cs.marginLeft === 'number' ? k.cs.marginLeft : 0) + (typeof k.cs.marginRight === 'number' ? k.cs.marginRight : 0); return [t[0] + m, t[1] + m]; }
function intrinsicInline(k) { edges(k, 0); let mx = 0, mn = 0; for (const c of k.kids) { if (c.absolute) continue; const t = c.kind === 'text' ? textIntr(c) : c.kind === 'br' ? [0, 0] : outerDisplay(c.cs) === 'inline' && c.cs.display === 'inline' && !c.replaced ? intrinsicInline(c) : withMargins(c); mx += t[1]; mn = Math.max(mn, t[0]); } return [mn + k.hx, mx + k.hx + k.ml + k.mr]; }
function textIntr(k) { if (k._intr) return k._intr; const ws = k.cs.whiteSpace; const t = normText(k.text, ws, k.cs); const words = splitWords(t, ws); let mx = 0, mn = 0; const space = measure(k.cs, ' ', false) + k.cs.wordSpacingN;
  for (const w of words) { if (w === ' ') { mx += space; continue; } const ww = measure(k.cs, w, RTL_RE.test(w)); mx += ww; mn = Math.max(mn, ws === 'nowrap' || ws === 'pre' ? 0 : ww); }
  if (ws === 'nowrap' || ws === 'pre') mn = mx; return k._intr = [mn, mx]; }
function normText(t, ws, cs) { t = transformText(t, cs); if (ws === 'pre' || ws === 'pre-wrap' || ws === 'break-spaces') return t; if (ws === 'pre-line') return t.replace(/[ \t]+/g, ' '); return t.replace(/[\s\n\r\t]+/g, ' '); }
function splitWords(t, ws) { const out = []; if (ws === 'pre' || ws === 'pre-wrap') { for (const p of t.split(/( )/)) if (p) out.push(p); return out; } for (const p of t.split(' ')) { if (out.length) out.push(' '); if (p) out.push(p); } return out; }

// ---------------------------------------------------------------- replaced elements (img, canvas, inputs ...)
function replacedSize(b, cbw, cbh) { const el = b.el, cs = b.cs; let iw = 0, ih = 0, ratio = null;
  switch (el.localName) {
    case 'img': iw = el._nw || 0; ih = el._nh || 0; if (iw && ih) ratio = iw / ih; break;
    case 'canvas': iw = el.width; ih = el.height; ratio = ih ? iw / ih : null; break;
    case 'svg': { // like browsers: the width / height attributes; else with a viewBox, as wide as there is room (its shape kept); else 300 x 150
      const vb = (el.getAttribute('viewbox') || '').split(/[\s,]+/).map(Number), hasVb = vb.length === 4 && vb[2] > 0 && vb[3] > 0; const aw = el.getAttribute('width'), ah = el.getAttribute('height');
      const num = v => v !== null && /^\s*[\d.]+(px)?\s*$/.test(v) ? parseFloat(v) : null; const nw = num(aw), nh = num(ah); ratio = hasVb ? vb[2] / vb[3] : null;
      if (nw !== null && nh !== null) { iw = nw; ih = nh; if (!ratio) ratio = nh ? nw / nh : null; }
      else if (nw !== null) { iw = nw; ih = ratio ? nw / ratio : 150; } else if (nh !== null) { ih = nh; iw = ratio ? nh * ratio : 300; }
      else if (ratio) { iw = cbw > 0 && isFinite(cbw) ? cbw : 300; ih = iw / ratio; } else { iw = 300; ih = 150; } break; }
    case 'input': { const t = el.type; if (t === 'checkbox' || t === 'radio') { iw = ih = 13; } else if (t === 'range') { iw = 129; ih = 16; } else if (t === 'color') { iw = 50; ih = 27; } else { iw = (el.size || 20) * cs.fontSize * .5 + 4; ih = lineHeightOf(cs); } break; }
    case 'select': { let mw = 0; for (const o of el.options) mw = Math.max(mw, measure(cs, o.textContent.trim(), RTL_RE.test(o.textContent))); iw = mw + 24; ih = lineHeightOf(cs) + 2; break; }
    case 'textarea': iw = (+el.getAttribute('cols') || 20) * cs.fontSize * .55; ih = (+el.getAttribute('rows') || 2) * lineHeightOf(cs); break;
    case 'progress': iw = 160; ih = 16; break; default: iw = 300; ih = 150; }
  const isInput = /^(input|select|textarea|progress)$/.test(el.localName) && !/checkbox|radio|range/.test(el.type || '');
  let w = specW(b, cbw), h = specH(b, cbh); const bs = cs.boxSizing === 'border-box';
  const cw = w !== null && typeof w === 'number' ? w - b.hx : null, ch = h !== null ? h - b.hy : null; let W, H;
  const ar = cs.aspectN || ratio;
  if (cw !== null && ch !== null) { W = cw; H = ch; } else if (cw !== null) { W = cw; H = ar && !isInput ? cw / ar : (isInput ? ih : ih); } else if (ch !== null) { H = ch; W = ar && !isInput ? ch * ar : iw; } else { W = iw; H = ih; }
  if (isInput && cw === null && bs) W = Math.max(0, W); if (isInput && ch === null) H = ih;
  return [W, H]; }

// ---------------------------------------------------------------- block layout
// the width a scrollbar takes: scrollbar-width (none / thin / auto)
function scrollbarW(cs) { const v = cs.scrollbarWidth; return v === 'none' ? 0 : v === 'thin' ? 11 : 15; }
// lay out b with its border-box width decided by the parent (or by its own width); x/y set by the parent
function layoutBox(b, cbw, cbh, opts) {   // returns nothing; sets b.w, b.h (border box) and the children
  opts = opts || {}; edges(b, cbw); const cs = b.cs;
  // width
  let w;
  if (opts.w != null) w = opts.w;   // given (flex / grid / stretch)
  else { const sw = specW(b, cbw);
    if (sw === 'fit' || sw === 'min') { const t = intrinsic(b); w = sw === 'min' ? t[0] : Math.min(t[1], Math.max(t[0], (cbw || 0) - b.ml - b.mr)); }
    else if (sw !== null) w = sw;
    else if (b.replaced) w = replacedSize(b, cbw, cbh)[0] + b.hx;
    else if (opts.shrink || (cs.float && cs.float !== 'none')) { const t = intrinsic(b); w = Math.min(t[1], Math.max(t[0], (cbw || 0) - b.ml - b.mr)); }
    else { w = Math.max(0, (cbw || 0) - b.ml - b.mr); if (cs.aspectN && specH(b, cbh) !== null) w = (specH(b, cbh) - b.hy) * cs.aspectN + b.hx; } }
  w = clampW(b, w, cbw);
  // auto margins centre a block that has a width
  if (opts.inFlow && cbw != null && !opts.w) { const free = cbw - w - b.ml - b.mr; const al = cs.marginLeft === 'auto', ar = cs.marginRight === 'auto';
    if (free > 0 && (al || ar)) { if (al && ar) { b.ml += free / 2; b.mr += free / 2; } else if (al) b.ml += free; else b.mr += free; } }
  b.w = w; const cw = w - b.hx;
  let sh = opts.h != null ? opts.h : specH(b, cbh);
  if (sh === null && cs.aspectN && !b.replaced) sh = (cw) / cs.aspectN + b.hy;
  const innerH = sh !== null ? sh - b.hy : null;
  // content
  let ch = 0;
  if (b.replaced) { ch = sh !== null ? sh - b.hy : replacedSize(b, cbw, cbh)[1]; if (opts.h == null && sh === null && cs.aspectN) ch = cw / cs.aspectN; }
  else if (b.inner === 'flex') { // a column whose height comes from its content, held by max-height: its items shrink to fit (like browsers)
    let o = opts; if (innerH == null && /^column/.test(cs.flexDirection)) { const mx = clampH(b, 1e9, cbh); if (mx < 1e8) o = Object.assign({}, opts, { maxMain: Math.max(0, mx - b.hy) }); }
    ch = layoutFlex(b, cw, innerH, o); }
  else if (b.inner === 'grid') ch = layoutGrid(b, cw, innerH);
  else ch = layoutFlow(b, cw, innerH);
  b.contentH = ch;
  let h = sh !== null ? sh : ch + b.hy; h = clampH(b, h, cbh); b.h = h;
  // a vertical scrollbar takes room from the content (classic scrollbars, like Chrome on Windows) when the content overflows
  b.sbw = 0; const oy = cs.overflowY;
  if ((oy === 'auto' || oy === 'scroll') && !b.replaced && b.el) { const sw = scrollbarW(cs);
    if (sw > 0 && (oy === 'scroll' || ch + b.pt + b.pb > h - b.bt - b.bb + 0.5)) { b.sbw = sw; const cw2 = Math.max(0, cw - sw); b.cw = 0; b.ch = 0;
      ch = b.inner === 'flex' ? layoutFlex(b, cw2, innerH, opts) : b.inner === 'grid' ? layoutGrid(b, cw2, innerH) : layoutFlow(b, cw2, innerH); b.contentH = ch;
      h = sh !== null ? sh : ch + b.hy; h = clampH(b, h, cbh); b.h = h; b.cw = b.cw || cw2; b.ch = Math.max(ch, b.ch || 0); return; } }
  // absolutely positioned children: containing block = this box if positioned
  b.cw = b.cw || cw; b.ch = Math.max(ch, b.ch || 0);
}
// children in normal flow: blocks stacked, inline content in lines
function layoutFlow(b, cw, innerH) {
  const kids = b.kids; let y = b.bt + b.pt; let prevMb = null; let maxW = 0;
  const hasBlock = kids.some(k => k.kind !== 'text' && k.kind !== 'br' && !k.absolute && outerDisplay(k.cs) === 'block');
  if (!hasBlock) { const r = layoutInline(b, kids, cw, b.bl + b.pl, y, innerH); b.lines = r.lines; b.cw = Math.max(cw, r.maxW); return r.h; }
  // mixed: runs of inline content become anonymous lines boxes
  let run = []; b.lines = [];
  const flushRun = () => { if (!run.length) return; if (run.every(k => (k.kind === 'text' && !k.text.trim()) || k.absolute)) { for (const k of run) if (k.absolute) placeStatic(k, b.bl + b.pl, y); run = []; return; }
    const r = layoutInline(b, run, cw, b.bl + b.pl, y + (prevMb || 0), innerH); b.lines.push(...r.lines); y += (prevMb || 0) + r.h; prevMb = 0; maxW = Math.max(maxW, r.maxW); run = []; };
  for (const k of kids) {
    if (k.absolute) { if (run.length) run.push(k); else placeStatic(k, b.bl + b.pl, y + (prevMb || 0)); continue; }
    if (k.kind === 'text' || k.kind === 'br' || outerDisplay(k.cs) === 'inline') { run.push(k); continue; }
    flushRun();
    layoutBox(k, cw, innerH, { inFlow: true });
    // margins collapse between siblings (and the first child's top with nothing above)
    const mt = k.mt; let gap = prevMb === null ? mt : Math.max(prevMb, mt) + (prevMb < 0 || mt < 0 ? Math.min(prevMb, mt, 0) + Math.min(0, Math.max(prevMb, mt)) : 0);
    if (prevMb !== null && prevMb >= 0 && mt >= 0) gap = Math.max(prevMb, mt); else if (prevMb !== null) gap = prevMb + mt;
    y += gap; k.x = b.bl + b.pl + k.ml; k.y = y; relOffset(k, cw, innerH);
    if (k.cs.direction === 'rtl' && false) {}
    y += k.h; prevMb = k.mb; maxW = Math.max(maxW, k.ml + k.w + k.mr); }
  flushRun(); y += prevMb || 0;
  b.cw = Math.max(cw, maxW); return y - (b.bt + b.pt); }
function placeStatic(k, x, y) { k.sx = x; k.sy = y; }
function relOffset(k, cbw, cbh) { const cs = k.cs; if (cs.position !== 'relative' && cs.position !== 'sticky') return; let dx = 0, dy = 0;
  if (!isAuto(cs.left)) dx = len(cs.left, cbw); else if (!isAuto(cs.right)) dx = -len(cs.right, cbw); if (!isAuto(cs.top)) dy = len(cs.top, cbh || 0); else if (!isAuto(cs.bottom)) dy = -len(cs.bottom, cbh || 0); k.x += dx; k.y += dy; }

// ---------------------------------------------------------------- inline formatting: words, inline boxes, atomic boxes on lines
function layoutInline(owner, items, cw, x0, y0, innerH) {
  const pcs = owner.cs; const rtl = pcs.direction === 'rtl'; const lines = []; let maxW = 0;
  // flatten: inline elements become start / end markers around their content
  const flat = []; const absOnes = [];
  const flatten = (list, parents) => { for (const k of list) {
    if (k.absolute) { absOnes.push(k); flat.push({ t: 'abs', k }); continue; }
    if (k.kind === 'text') { const ws = k.cs.whiteSpace; const text = normText(k.text, ws, k.cs);
      if (ws === 'pre' || ws === 'pre-wrap' || ws === 'pre-line' || ws === 'break-spaces') { const ls = text.split('\n'); ls.forEach((l, i) => { if (i) flat.push({ t: 'br', cs: k.cs, parents }); for (const w of splitWords(l, ws)) flat.push({ t: w === ' ' ? 'sp' : 'w', s: w, cs: k.cs, parents, node: k.node }); }); }
      else for (const w of splitWords(text, ws)) flat.push({ t: w === ' ' ? 'sp' : 'w', s: w, cs: k.cs, parents, node: k.node });
      continue; }
    if (k.kind === 'br') { flat.push({ t: 'br', cs: k.cs, parents }); continue; }
    if (k.cs.display === 'inline' && !k.replaced && k.inner === 'flow') { edges(k, cw); const P = parents.concat([k]); flat.push({ t: 'open', k, parents }); flatten(k.kids, P); flat.push({ t: 'close', k, parents }); k.frags = []; continue; }
    // atomic (inline-block, inline-flex, replaced)
    layoutBox(k, cw, innerH, { shrink: !k.replaced && specW(k, cw) === null }); flat.push({ t: 'box', k, parents }); } };
  flatten(items, []);
  // collapse spaces: none at line starts, none doubled
  // line breaking
  const space = cs => measure(cs, ' ', false) + cs.wordSpacingN;
  let line = { items: [], w: 0 }; const allLines = [line];
  const nowrapOf = it => { const ws = (it.cs || it.k.cs).whiteSpace; return ws === 'nowrap' || ws === 'pre'; };
  const width = it => { if (it.t === 'w') return it.w !== undefined ? it.w : (it.w = measure(it.cs, it.s, RTL_RE.test(it.s))); if (it.t === 'sp') return it.w !== undefined ? it.w : (it.w = space(it.cs)); if (it.t === 'box') return it.k.ml + it.k.w + it.k.mr; if (it.t === 'open') return it.k.ml + it.k.bl + it.k.pl; if (it.t === 'close') return it.k.pr + it.k.br + it.k.mr; return 0; };
  for (let i = 0; i < flat.length; i++) { const it = flat[i];
    if (it.t === 'br') { line.items.push(it); line = { items: [], w: 0 }; allLines.push(line); continue; }
    if (it.t === 'abs') { line.items.push(it); continue; }
    if (it.t === 'sp' && (!line.items.some(x => x.t !== 'open' && x.t !== 'abs') || (line.items.length && line.items[line.items.length - 1].t === 'sp'))) { if ((it.cs.whiteSpace || '') !== 'pre' && it.cs.whiteSpace !== 'pre-wrap') continue; }
    const wi = width(it);
    if ((it.t === 'w' || it.t === 'box') && line.w + wi > cw + 0.01 && line.items.some(x => x.t === 'w' || x.t === 'box') && !nowrapOf(it)) {
      // break: trailing spaces go
      while (line.items.length && line.items[line.items.length - 1].t === 'sp') { line.w -= line.items.pop().w; }
      // a word too long for any line: break it by letters (overflow-wrap / word-break)
      line = { items: [], w: 0 }; allLines.push(line);
      // reopen inline boxes still open
      for (const p of it.parents) { line.items.push({ t: 'cont', k: p }); } }
    if (it.t === 'w' && wi > cw && (it.cs.wordBreak === 'break-all' || it.cs.overflowWrap === 'anywhere' || it.cs.overflowWrap === 'break-word' || it.cs.wordBreak === 'break-word') && it.s.length > 1) {
      const chars = [...it.s]; let cur = ''; for (const ch of chars) { const nw = measure(it.cs, cur + ch, false); if (line.w + nw > cw && cur) { line.items.push(Object.assign({}, it, { s: cur, w: measure(it.cs, cur, false) })); line.w += measure(it.cs, cur, false); line = { items: [], w: 0 }; allLines.push(line); cur = ch; } else cur += ch; }
      if (cur) { const ww = measure(it.cs, cur, false); line.items.push(Object.assign({}, it, { s: cur, w: ww })); line.w += ww; } continue; }
    line.items.push(it); line.w += wi; }
  // place lines
  let y = y0; const align = pcs.textAlign; const lastIdx = allLines.length - 1;
  allLines.forEach((L, li) => {
    while (L.items.length && L.items[L.items.length - 1].t === 'sp' && pcs.whiteSpace !== 'pre' && pcs.whiteSpace !== 'pre-wrap') L.w -= L.items.pop().w;
    if (!L.items.length && li === lastIdx && li > 0) return;
    // heights: the strut (the block's own font) and each item
    const lh0 = lineHeightOf(pcs); const m0 = metrics(pcs); let asc = (lh0 - (m0[0] + m0[1]) * pcs.fontSize) / 2 + m0[0] * pcs.fontSize, desc = lh0 - asc;
    const hasContent = L.items.some(x => x.t === 'w' || x.t === 'box' || x.t === 'sp' && pcs.whiteSpace === 'pre');
    if (!hasContent && !L.items.some(x => x.t === 'br' || x.t === 'open')) { for (const it of L.items) if (it.t === 'abs') placeStatic(it.k, x0, y); return; }
    for (const it of L.items) { if (it.t === 'w' || it.t === 'sp') { const cs = it.cs; const lh = lineHeightOf(cs), m = metrics(cs); const a = (lh - (m[0] + m[1]) * cs.fontSize) / 2 + m[0] * cs.fontSize; it.asc = m[0] * cs.fontSize; asc = Math.max(asc, a); desc = Math.max(desc, lh - a); }
      else if (it.t === 'box') { const k = it.k; const va = k.cs.verticalAlign; const hh = k.mt + k.h + k.mb;
        if (va === 'middle') { const mid = m0[0] * pcs.fontSize * .35; asc = Math.max(asc, hh / 2 + mid); desc = Math.max(desc, hh / 2 - mid); }
        else if (va === 'top' || va === 'text-top') { desc = Math.max(desc, hh - asc); } else if (va === 'bottom' || va === 'text-bottom') { asc = Math.max(asc, hh - desc); }
        else { const bl = baselineOf(k); asc = Math.max(asc, k.mt + bl); desc = Math.max(desc, hh - k.mt - bl); } } }
    const lineH = asc + desc; const baseline = y + asc;
    // horizontal: alignment, then items in visual order
    const free = cw - L.w; let start;
    const al = align === 'start' ? (rtl ? 'right' : 'left') : align === 'end' ? (rtl ? 'left' : 'right') : align === 'justify' ? (li === lastIdx || L.items.some(x => x.t === 'br') ? (rtl ? 'right' : 'left') : 'justify') : align === '-webkit-center' ? 'center' : align;
    let extra = 0; const spaces = L.items.filter(x => x.t === 'sp').length;
    if (al === 'center') start = free / 2; else if (al === 'right') start = free; else if (al === 'justify' && spaces > 0 && free > 0) { start = 0; extra = free / spaces; } else start = 0;
    // visual order: in a right-to-left paragraph, runs of left-to-right words keep their order
    const order = visualOrder(L.items, rtl);
    let x = x0 + (rtl ? Math.max(0, start) : start); if (!rtl && free < 0 && al === 'center') x = x0 + start;
    if (rtl && free < 0) x = x0 + free;
    const frags = new Map();
    for (const it of order) { const wi = it.w !== undefined ? it.w : width(it);
      if (it.t === 'w') { it.x = x; it.y = baseline; it.line = lines.length; x += wi; }
      else if (it.t === 'sp') { it.x = x; it.y = baseline; x += wi + extra; }
      else if (it.t === 'box') { const k = it.k; k.x = x + k.ml; const va = k.cs.verticalAlign; const hh = k.mt + k.h + k.mb;
        k.y = va === 'middle' ? baseline - m0[0] * pcs.fontSize * .35 - hh / 2 + k.mt : va === 'top' ? y + k.mt : va === 'bottom' ? y + lineH - hh + k.mt : baseline - baselineOf(k);
        relOffset(k, cw, innerH); x += k.ml + k.w + k.mr; }
      else if (it.t === 'abs') placeStatic(it.k, x, y);
      else if (it.t === 'open' || it.t === 'close' || it.t === 'cont') { x += it.t === 'cont' ? 0 : wi; }
      // inline boxes: their fragment on this line spans the items inside
      if (it.parents) for (const p of it.parents) { let f = frags.get(p); if (!f) { f = { x0: 1e9, x1: -1e9 }; frags.set(p, f); } const ix0 = it.t === 'box' ? it.k.x - it.k.ml : it.x, ix1 = it.t === 'box' ? it.k.x + it.k.w + it.k.mr : it.x + (wi || 0); if (ix0 !== undefined && isFinite(ix0)) { f.x0 = Math.min(f.x0, ix0); f.x1 = Math.max(f.x1, ix1); } }
      if (it.t === 'open' || it.t === 'close') { let f = frags.get(it.k); if (!f) { f = { x0: 1e9, x1: -1e9 }; frags.set(it.k, f); } }
    }
    for (const [k, f] of frags) { if (f.x0 > f.x1) continue; const m = metrics(k.cs); const a = m[0] * k.cs.fontSize, d = m[1] * k.cs.fontSize;
      (k.frags || (k.frags = [])).push({ x: f.x0 - k.pl - k.bl, y: baseline - a - k.pt - k.bt, w: f.x1 - f.x0 + k.pl + k.pr + k.bl + k.br, h: a + d + k.pt + k.pb + k.bt + k.bb, line: lines.length }); }
    lines.push({ y, h: lineH, baseline, items: order.filter(x => x.t === 'w' || x.t === 'sp'), w: L.w });
    maxW = Math.max(maxW, L.w); y += lineH; });
  // inline elements: their box = the union of their fragments
  for (const it of flat) if (it.t === 'open' && it.k.frags && it.k.frags.length) { const k = it.k; let x0_ = 1e9, y0_ = 1e9, x1 = -1e9, y1 = -1e9; for (const f of k.frags) { x0_ = Math.min(x0_, f.x); y0_ = Math.min(y0_, f.y); x1 = Math.max(x1, f.x + f.w); y1 = Math.max(y1, f.y + f.h); }
    k.x = x0_; k.y = y0_; k.w = x1 - x0_; k.h = y1 - y0_; k.inlineBox = true; for (const f of k.frags) { f.x -= x0_; f.y -= y0_; } relOffset(k, cw, innerH); }
  else if (it.t === 'open') { const k = it.k; k.x = x0; k.y = y0; k.w = 0; k.h = 0; k.frags = []; k.inlineBox = true; }
  // text items stay on their owner (painted from the owner's lines) and inside the inline boxes they belong to
  return { lines, h: y - y0, maxW }; }
function baselineOf(k) { // distance from the top of the margin box... (border box top) to its baseline
  if (k.replaced) return k.h; if (k.cs.display === 'inline-block' && k.cs.overflowY !== 'visible') return k.h;
  const find = b => { if (b.lines && b.lines.length) return b.lines[b.lines.length - 1].baseline; for (let i = (b.kids || []).length - 1; i >= 0; i--) { const c = b.kids[i]; if (c.kind === 'text' || c.absolute || !c.cs) continue; const r = find(c); if (r !== null) return (c.y || 0) + r; } return null; };
  const r = find(k); return r === null ? k.h : r; }
function visualOrder(items, rtl) { if (!rtl) return ltrOrder(items);
  // right-to-left: reverse the line, but keep each run of left-to-right words (and the neutrals between them) in order
  const out = []; const rev = items.slice().reverse(); let i = 0;
  const dirOf = it => it.t === 'w' ? strongDir(it.s) || (/^[\d.,:%+\-×x/]+$/.test(it.s) ? 2 : 0) : it.t === 'box' ? 0 : -1;
  while (i < rev.length) { const it = rev[i]; if (dirOf(it) === 2) { let j = i; const run = []; while (j < rev.length && (dirOf(rev[j]) === 2 || (rev[j].t === 'sp' && j + 1 < rev.length && dirOf(rev[j + 1]) === 2))) { run.push(rev[j]); j++; } out.push(...run.reverse()); i = j; } else { out.push(it); i++; } }
  return out; }

// left-to-right line: a run of right-to-left words (with the spaces and neutral marks between them) reads right to left as one piece
function ltrOrder(items) { const dir = it => it.t === 'w' ? strongDir(it.s) : it.t === 'sp' ? 0 : -1;
  if (!items.some(it => dir(it) === 1)) return items;
  const out = []; let i = 0;
  while (i < items.length) { if (dir(items[i]) !== 1) { out.push(items[i]); i++; continue; }
    let j = i + 1, end = i; while (j < items.length) { const d = dir(items[j]); if (d === 1) { end = j; j++; } else if (d === 0) j++; else break; }
    out.push(...items.slice(i, end + 1).reverse()); i = end + 1; }
  return out; }

// ---------------------------------------------------------------- flexbox
function layoutFlex(b, cw, innerH, opts) {
  const cs = b.cs; const dir = cs.flexDirection; const col = dir === 'column' || dir === 'column-reverse'; const rtl = cs.direction === 'rtl';
  let reverse = dir === 'row-reverse' || dir === 'column-reverse'; if (!col && rtl) reverse = !reverse;
  const wrap = cs.flexWrap !== 'nowrap'; const wrapRev = cs.flexWrap === 'wrap-reverse';
  const gapMain = col ? len(cs.rowGapN, innerH || 0) : len(cs.columnGapN, cw), gapCross = col ? len(cs.columnGapN, cw) : len(cs.rowGapN, innerH || 0);
  anonKids(b); const items = b.kids.filter(k => !k.absolute && k.kind !== 'br');
  for (const k of b.kids) if (k.absolute) placeStatic(k, b.bl + b.pl, b.bt + b.pt);
  items.sort((p, q) => (p.cs.orderN || 0) - (q.cs.orderN || 0));
  const mainSize = col ? innerH : cw; const crossSize = col ? cw : innerH;
  // hypothetical main sizes
  for (const k of items) { edges(k, cw); const kcs = k.cs; const mm = col ? k.mt + k.mb : k.ml + k.mr; k._mm = mm;
    let basis = kcs.flexBasis; let base;
    const mainSpec = col ? specH(k, innerH) : specW(k, cw);
    if (basis === 'auto' || basis === 'content' || isAuto(basis)) base = typeof mainSpec === 'number' ? mainSpec : null; else { const v = len(basis, mainSize || 0); if (typeof basis === 'object' && mainSize == null) base = null; else base = kcs.boxSizing === 'border-box' ? Math.max(v, col ? k.hy : k.hx) : v + (col ? k.hy : k.hx); }
    if (base === null) { if (col) { layoutBox(k, cw, innerH, { w: crossW(k, cw) }); base = k.h; } else { const t = intrinsic(k); base = t[1]; } }
    k._base = base; k._minMain = col ? minMainCol(k, innerH) : minMainRow(k, cw); k._maxMain = col ? maxMainCol(k, innerH) : maxMainRow(k, cw); k._hyp = Math.max(k._minMain, Math.min(k._maxMain, base)); }
  // lines
  const flexLines = []; { let cur = [], used = 0; for (const k of items) { const s = k._hyp + k._mm; if (wrap && cur.length && mainSize != null && used + s + gapMain * cur.length > mainSize + .01) { flexLines.push(cur); cur = []; used = 0; } cur.push(k); used += s; } if (cur.length) flexLines.push(cur); }
  // main sizes: grow / shrink
  let maxLineMain = 0;
  for (const L of flexLines) { let avail = mainSize != null ? mainSize : null; const sumHyp = L.reduce((a, k) => a + k._hyp + k._mm, 0) + gapMain * (L.length - 1);
    if (avail == null && col && opts && opts.maxMain != null && sumHyp > opts.maxMain && flexLines.length === 1) avail = opts.maxMain;
    let free = avail != null ? avail - sumHyp : 0; const growing = free > 0;
    const frozen = new Set(); for (const k of L) { k._main = k._hyp; if (growing ? k.cs.flexGrowN === 0 : k.cs.flexShrinkN === 0) frozen.add(k); }
    for (let iter = 0; iter < 8 && avail != null; iter++) {
      const active = L.filter(k => !frozen.has(k)); if (!active.length) break;
      const used = L.reduce((a, k) => a + (frozen.has(k) ? k._main : k._base) + k._mm, 0) + gapMain * (L.length - 1); let rem = avail - used;
      if (growing) { const g = active.reduce((a, k) => a + k.cs.flexGrowN, 0); const share = g < 1 ? rem * g : rem; for (const k of active) k._main = k._base + (g > 0 ? share * k.cs.flexGrowN / g : 0); }
      else { const sw = active.reduce((a, k) => a + k.cs.flexShrinkN * k._base, 0); for (const k of active) k._main = k._base + (sw > 0 ? rem * k.cs.flexShrinkN * k._base / sw : 0); }
      let viol = 0; for (const k of active) { const c = Math.max(k._minMain, Math.min(k._maxMain, k._main)); viol += c - k._main; k._clamped = c; }
      if (Math.abs(viol) < .01) break; for (const k of active) if ((viol > 0 && k._clamped > k._main) || (viol < 0 && k._clamped < k._main)) { k._main = k._clamped; frozen.add(k); } }
    for (const k of L) k._main = Math.max(k._minMain, Math.min(k._maxMain, k._main));
    // lay each item out at its main size to get its cross size
    let lineCross = 0;
    for (const k of L) { if (col) { layoutBox(k, cw, innerH, { w: crossW(k, cw, true), h: k._main }); } else { layoutBox(k, cw, innerH, { w: k._main }); }
      const cross = col ? k.ml + k.w + k.mr : k.mt + k.h + k.mb; lineCross = Math.max(lineCross, cross); }
    L.cross = lineCross; L.main = L.reduce((a, k) => a + k._main + k._mm, 0) + gapMain * (L.length - 1); maxLineMain = Math.max(maxLineMain, L.main); }
  // the container's cross size
  const totalCross = flexLines.reduce((a, L) => a + L.cross, 0) + gapCross * Math.max(0, flexLines.length - 1);
  const containerCross = crossSize != null ? crossSize : totalCross;
  if (!wrap && flexLines.length === 1 && crossSize != null) flexLines[0].cross = crossSize;
  // align-content (wrapping lines)
  let crossPos = 0, lineGapExtra = 0; if (wrap && crossSize != null) { const freeC = crossSize - totalCross; const ac = cs.alignContent;
    if (ac === 'center') crossPos = freeC / 2; else if (ac === 'flex-end' || ac === 'end') crossPos = freeC; else if (ac === 'space-between' && flexLines.length > 1) lineGapExtra = freeC / (flexLines.length - 1);
    else if (ac === 'space-around') { lineGapExtra = freeC / flexLines.length; crossPos = lineGapExtra / 2; } else if ((ac === 'normal' || ac === 'stretch') && freeC > 0) { const add = freeC / flexLines.length; for (const L of flexLines) L.cross += add; } }
  const lineOrder = wrapRev ? flexLines.slice().reverse() : flexLines;
  const mainTotal = mainSize != null ? mainSize : maxLineMain;
  for (const L of lineOrder) {
    // justify-content
    const freeM = mainTotal - L.main; const jc = cs.justifyContent; let pos = 0, between = 0; const n = L.length;
    const jstart = jc === 'flex-start' || jc === 'start' || jc === 'normal' || jc === 'stretch' || (jc === 'left' && !(rtl && !col)) || (jc === 'right' && rtl && !col);
    if (jc === 'center') pos = freeM / 2; else if (jc === 'flex-end' || jc === 'end' || (jc === 'right' && !rtl) || (jc === 'left' && rtl)) pos = freeM;
    else if (jc === 'space-between') { between = n > 1 ? Math.max(0, freeM) / (n - 1) : 0; if (n === 1 && false) pos = 0; } else if (jc === 'space-around') { between = Math.max(0, freeM) / n; pos = between / 2; } else if (jc === 'space-evenly') { between = Math.max(0, freeM) / (n + 1); pos = between; }
    // auto margins on the main axis take the free space
    const autoM = L.reduce((a, k) => a + (col ? (k.cs.marginTop === 'auto') + (k.cs.marginBottom === 'auto') : (k.cs.marginLeft === 'auto') + (k.cs.marginRight === 'auto')), 0);
    const autoEach = autoM && freeM > 0 ? freeM / autoM : 0; if (autoM && freeM > 0) { pos = 0; between = 0; }
    const seq = reverse ? L.slice().reverse() : L;
    for (const k of seq) {
      const a1 = col ? (k.cs.marginTop === 'auto' ? autoEach : 0) : (k.cs.marginLeft === 'auto' ? autoEach : 0), a2 = col ? (k.cs.marginBottom === 'auto' ? autoEach : 0) : (k.cs.marginRight === 'auto' ? autoEach : 0);
      // cross axis
      let as = k.cs.alignSelf; if (as === 'auto' || as === 'normal') as = cs.alignItems; if (as === 'normal') as = 'stretch';
      const kCross = col ? k.w : k.h; const mStart = col ? k.ml : k.mt, mEnd = col ? k.mr : k.mb; let cpos;
      const crossAuto1 = col ? k.cs.marginLeft === 'auto' : k.cs.marginTop === 'auto', crossAuto2 = col ? k.cs.marginRight === 'auto' : k.cs.marginBottom === 'auto';
      if (as === 'stretch' && (col ? specW(k, cw) === null : specH(k, innerH) === null) && !crossAuto1 && !crossAuto2) { const target = Math.max(0, L.cross - mStart - mEnd);
        if (Math.abs(target - kCross) > .01) { if (col) layoutBox(k, cw, innerH, { w: clampW(k, target, cw), h: k._main }); else layoutBox(k, cw, innerH, { w: k._main, h: clampH(k, target, innerH) }); } cpos = mStart; }
      else { const free = L.cross - (col ? k.w : k.h) - mStart - mEnd;
        if (crossAuto1 && crossAuto2) cpos = mStart + free / 2; else if (crossAuto1) cpos = mStart + free; else if (crossAuto2) cpos = mStart;
        else if (as === 'center') cpos = mStart + free / 2; else if (as === 'flex-end' || as === 'end' || as === 'self-end') cpos = mStart + free; else cpos = mStart;
        if (col && rtl && (as === 'flex-start' || as === 'start' || as === 'stretch' || as === 'baseline' || as === 'normal') && !crossAuto1 && !crossAuto2) cpos = L.cross - k.w - k.mr; else if (col && rtl && (as === 'flex-end' || as === 'end') && !crossAuto1) cpos = k.ml; }
      if (wrapRev && !col) {}
      const mainStartM = col ? k.mt : (reverse ? k.mr : k.ml), mainEndM = col ? k.mb : (reverse ? k.ml : k.mr);
      pos += a1 + (reverse && !col ? 0 : 0);
      const mpos = pos + (col ? k.mt : k.ml);
      if (col) { k.x = b.bl + b.pl + crossPos + cpos; k.y = b.bt + b.pt + (reverse ? mainTotal - (mpos - k.mt) - k._main - k.mt : mpos); if (reverse) k.y = b.bt + b.pt + mainTotal - pos - k._main - k.mb; }
      else { k.x = b.bl + b.pl + mpos; k.y = b.bt + b.pt + crossPos + cpos; }
      relOffset(k, cw, innerH);
      pos += (col ? k._main : k._main) + k._mm + gapMain + between + a2; }
    crossPos += L.cross + gapCross + lineGapExtra; }
  b.cw = col ? cw : Math.max(cw, maxLineMain);
  return col ? (mainSize != null ? Math.max(mainSize, 0) : maxLineMain) : (crossSize != null ? crossSize : totalCross); }
function crossW(k, cw, sizedLater) { const sw = specW(k, cw); if (typeof sw === 'number') return sw; const t = intrinsic(k); return Math.min(Math.max(0, cw - k.ml - k.mr), t[1]); }
function minMainRow(k, cw) { const v = k.cs.minWidth; if (typeof v === 'number' || (v && typeof v === 'object')) return k.cs.boxSizing === 'border-box' ? len(v, cw) : len(v, cw) + k.hx;
  if (v === 'auto' && (k.cs.overflowX === 'visible') && !k.replaced) { const sw = specW(k, cw); const t = intrinsic(k); return typeof sw === 'number' ? Math.min(sw, t[0]) : t[0]; } return k.hx; }
function maxMainRow(k, cw) { const v = k.cs.maxWidth; if (v === 'none' || typeof v === 'string') return 1e9; return k.cs.boxSizing === 'border-box' ? len(v, cw) : len(v, cw) + k.hx; }
function minMainCol(k, ch) { const v = k.cs.minHeight; if (typeof v === 'number' || (v && typeof v === 'object' && ch != null)) return k.cs.boxSizing === 'border-box' ? len(v, ch) : len(v, ch) + k.hy; return k.hy; }
function maxMainCol(k, ch) { const v = k.cs.maxHeight; if (v === 'none' || typeof v === 'string' || (typeof v === 'object' && ch == null)) return 1e9; return k.cs.boxSizing === 'border-box' ? len(v, ch) : len(v, ch) + k.hy; }
function anonBlock(b, k) { return { el: null, cs: anonCs(b.cs), kids: [k], abs: [], inner: 'flow', anon: true }; }
const anonCache = new WeakMap();
function anonCs(p) { let a = anonCache.get(p); if (a) return a; a = Object.assign({}, p, { display: 'block', position: 'static', width: 'auto', height: 'auto', minWidth: 'auto', minHeight: 'auto', maxWidth: 'none', maxHeight: 'none', marginTop: 0, marginRight: 0, marginBottom: 0, marginLeft: 0, paddingTop: 0, paddingRight: 0, paddingBottom: 0, paddingLeft: 0,
  borderTopW: 0, borderRightW: 0, borderBottomW: 0, borderLeftW: 0, flexGrowN: 0, flexShrinkN: 1, flexBasis: 'auto', orderN: 0, alignSelf: 'auto', bgColor: [0, 0, 0, 0], backgroundImage: 'none', boxShadow: 'none', opacity: 1, transform: 'none', overflowX: 'visible', overflowY: 'visible', boxSizing: 'content-box', aspectN: null, zIndexN: null, outlineW: 0, filter: 'none', backdropFilter: 'none',
  rTopLeft: [0, 0], rTopRight: [0, 0], rBottomRight: [0, 0], rBottomLeft: [0, 0], gridColumnStart: 'auto', gridColumnEnd: 'auto', gridRowStart: 'auto', gridRowEnd: 'auto', clipPath: 'none', maskImage: 'none' }); anonCache.set(p, a); return a; }

// ---------------------------------------------------------------- grid
function parseTracks(s, size, gap, cs, autoCount) {   // -> [{min, max}] each {px} | {fr} | 'auto' | 'min' | 'max'
  s = String(s || 'none').trim(); if (s === 'none' || !s) return null; const out = []; const ctx = cs._ctx || { em: 16, rem: 16, vw: G.innerWidth, vh: G.innerHeight };
  const one = t => { t = t.trim(); if (/^[\d.]+fr$/.test(t)) return { fr: parseFloat(t) }; if (t === 'auto') return 'auto'; if (t === 'min-content') return 'min'; if (t === 'max-content') return 'max';
    if (/^fit-content\(/.test(t)) return { fit: C().lengthOf(t.slice(12, -1), ctx) }; const L = C().lengthOf(t, ctx); if (typeof L === 'string') return 'auto'; return { len: L }; };
  const track = t => { const m = /^minmax\((.*)\)$/.exec(t); if (m) { const [a, b] = C().splitTop(m[1], ','); return { min: one(a), max: one(b) }; } const v = one(t); return { min: v.fr ? 'auto' : v, max: v }; };
  const toks = C().splitSpaces(s.replace(/\[[^\]]*\]/g, ' '));
  for (const t of toks) { const m = /^repeat\((.*)\)$/.exec(t); if (m) { const [cnt, ...rest] = C().splitTop(m[1], ','); const inner = C().splitSpaces(rest.join(',').trim()).map(track);
      let n; if (/auto-(fill|fit)/.test(cnt)) { const per = inner.reduce((a, tr) => a + (tr.min.len !== undefined ? len(tr.min.len, size || 0) : tr.max.len !== undefined ? len(tr.max.len, size || 0) : 0), 0) || 1; n = size != null ? Math.max(1, Math.floor((size + gap) / (per + gap))) : 1; if (/auto-fit/.test(cnt) && autoCount) n = Math.min(n, Math.max(1, autoCount)); }
      else n = parseInt(cnt) || 1; for (let i = 0; i < n; i++) out.push(...inner.map(x => Object.assign({}, x))); } else out.push(track(t)); }
  return out; }
// flex and grid containers: each run of text becomes an anonymous block item (spaces alone vanish)
function anonKids(b) { if (b._anonDone) return; b._anonDone = true; const out = []; for (const k of b.kids) { if (k.kind === 'text') { if (!k.text.trim()) continue; const last = out[out.length - 1]; if (last && last.anon) last.kids.push(k); else out.push(anonBlock(b, k)); } else out.push(k); } b.kids = out; }
function gridItems(b) { anonKids(b); return b.kids.filter(k => !k.absolute && k.kind !== 'br').sort((p, q) => (p.cs.orderN || 0) - (q.cs.orderN || 0)); }
function placeGrid(b, items, ncols0, areas) {   // -> each item gets _r, _c, _rs, _cs (0-based start, spans)
  const occ = new Set(); let ncols = ncols0; const key = (r, c) => r * 10000 + c; let maxR = 0;
  const lineOf = (v, n) => { const x = parseInt(v); if (!isFinite(x)) return null; return x < 0 ? n + 1 + x : x - 1; };
  const spanOf = v => { const m = /^span\s+(\d+)/.exec(String(v)); return m ? +m[1] : null; };
  // explicit first
  const auto = [];
  for (const k of items) { const cs = k.cs; let cs0 = cs.gridColumnStart, ce = cs.gridColumnEnd, rs0 = cs.gridRowStart, re = cs.gridRowEnd;
    if (cs.gridAreaName && areas && areas[cs.gridAreaName]) { const a = areas[cs.gridAreaName]; k._r = a.r; k._c = a.c; k._rs = a.rs; k._cs = a.cs; continue; }
    let c = lineOf(cs0, ncols), cspan = spanOf(cs0) || 1; const cend = lineOf(ce, ncols); if (c !== null && cend !== null) cspan = Math.max(1, cend - c); else if (c === null && cend !== null) { cspan = spanOf(cs0) || 1; c = cend - cspan; } else if (spanOf(ce)) cspan = spanOf(ce);
    let r = lineOf(rs0, 1e4), rspan = spanOf(rs0) || 1; const rend = lineOf(re, 1e4); if (r !== null && rend !== null) rspan = Math.max(1, rend - r); else if (spanOf(re)) rspan = spanOf(re);
    k._cs = cspan; k._rs = rspan; k._c = c; k._r = r; if (c !== null && c + cspan > ncols) ncols = c + cspan;
    if (c === null || r === null) auto.push(k); }
  const mark = k => { for (let r = k._r; r < k._r + k._rs; r++) for (let c = k._c; c < k._c + k._cs; c++) occ.add(key(r, c)); maxR = Math.max(maxR, k._r + k._rs); };
  for (const k of items) if (k._c !== null && k._r !== null && k._c !== undefined) mark(k);
  const free = (r, c, k) => { if (c + k._cs > ncols) return false; for (let rr = r; rr < r + k._rs; rr++) for (let cc = c; cc < c + k._cs; cc++) if (occ.has(key(rr, cc))) return false; return true; };
  const dense = /dense/.test(b.cs.gridAutoFlow); const colFlow = /column/.test(b.cs.gridAutoFlow); let cr = 0, cc = 0;
  for (const k of auto) {
    if (k._r !== null && k._c === null) { let c = 0; while (!free(k._r, c, k) && c < ncols) c++; k._c = Math.min(c, Math.max(0, ncols - k._cs)); mark(k); continue; }
    if (k._c !== null && k._r === null) { let r = 0; while (!free(r, k._c, k)) r++; k._r = r; mark(k); continue; }
    if (dense) { cr = 0; cc = 0; } if (k._cs > ncols) k._cs = ncols;
    if (colFlow) { for (;;) { if (cr + k._rs <= Math.max(1, b._rowsExplicit || 1e9) && free(cr, cc, k)) break; cr++; if (cr > (b._rowsExplicit || 3) - 1) { cr = 0; cc++; if (cc >= ncols) ncols = cc + 1; } } }
    else for (;;) { if (free(cr, cc, k)) break; cc++; if (cc + k._cs > ncols) { cc = 0; cr++; } }
    k._r = cr; k._c = cc; mark(k); cc += k._cs; if (cc >= ncols && !colFlow) { cc = 0; cr++; } }
  return { ncols, nrows: maxR }; }
function areasOf(s) { s = String(s || 'none'); if (s === 'none') return null; const rows = (s.match(/"[^"]*"|'[^']*'/g) || []).map(r => r.slice(1, -1).trim().split(/\s+/)); const out = {};
  rows.forEach((row, r) => row.forEach((n, c) => { if (n === '.') return; const a = out[n]; if (!a) out[n] = { r, c, rs: 1, cs: 1 }; else { a.rs = Math.max(a.rs, r - a.r + 1); a.cs = Math.max(a.cs, c - a.c + 1); } })); out._rows = rows.length; out._cols = rows[0] ? rows[0].length : 0; return out; }
function sizeTracks(tracks, items, avail, gap, getSpan, getIntr, stretchAuto) {
  const n = tracks.length; const size = new Array(n).fill(0); const fixed = new Array(n).fill(false);
  const base = (t, which) => { const v = t[which]; if (v && v.len !== undefined) return len(v.len, avail || 0); return null; };
  for (let i = 0; i < n; i++) { const t = tracks[i]; const mn = base(t, 'min'), mx = base(t, 'max'); if (mx !== null && (t.max.len !== undefined) && (mn !== null || t.min === t.max)) { size[i] = Math.max(mn || 0, mx); fixed[i] = true; } else if (mn !== null) size[i] = mn; }
  // content-sized tracks: items spanning one track
  const content = new Array(n).fill(0); const contentMin = new Array(n).fill(0);
  for (const k of items) { const [s, span] = getSpan(k); if (span !== 1 || s >= n) continue; const [mn, mx] = getIntr(k, s); content[s] = Math.max(content[s], mx); contentMin[s] = Math.max(contentMin[s], mn); }
  for (let i = 0; i < n; i++) { const t = tracks[i]; if (fixed[i]) continue; const isFr = t.max && t.max.fr; if (isFr) { if (t.min === 'auto' || t.min === 'min') size[i] = Math.max(size[i], t.min === 'auto' ? contentMin[i] : contentMin[i]); continue; }
    if (t.max === 'auto' || t.max === 'max' || t.max === 'min' || (t.max && t.max.fit !== undefined)) { let c = t.max === 'min' ? contentMin[i] : content[i]; if (t.max && t.max.fit !== undefined) c = Math.min(c, len(t.max.fit, avail || 0)); size[i] = Math.max(size[i], c); } }
  // spanning items grow the auto tracks they cross
  for (const k of items) { const [s, span] = getSpan(k); if (span <= 1) continue; const [, mx] = getIntr(k, s); const have = size.slice(s, s + span).reduce((a, x) => a + x, 0) + gap * (span - 1); if (mx > have) { const autos = []; for (let i = s; i < Math.min(n, s + span); i++) if (!fixed[i] && !(tracks[i].max && tracks[i].max.fr)) autos.push(i); for (const i of autos) size[i] += (mx - have) / autos.length; } }
  // fr: share what is left
  const frs = tracks.map(t => t.max && t.max.fr ? t.max.fr : 0); const frSum = frs.reduce((a, x) => a + x, 0);
  if (frSum > 0) { const used = size.reduce((a, x, i) => a + (frs[i] ? 0 : x), 0) + gap * (n - 1);
    if (avail != null) { let rem = Math.max(0, avail - used); let unit = rem / Math.max(frSum, 1);
      for (let iter = 0; iter < 4; iter++) { let fixedFr = 0, fixedSize = 0; for (let i = 0; i < n; i++) if (frs[i] && unit * frs[i] < size[i]) { fixedFr += frs[i]; fixedSize += size[i]; } const u2 = (rem - fixedSize) / Math.max(frSum - fixedFr, 1e-9); if (Math.abs(u2 - unit) < .01) break; unit = Math.max(0, u2); }
      for (let i = 0; i < n; i++) if (frs[i]) size[i] = Math.max(size[i], unit * frs[i]); }
    else { let unit = 0; for (let i = 0; i < n; i++) if (frs[i]) unit = Math.max(unit, content[i] / frs[i]); for (let i = 0; i < n; i++) if (frs[i]) size[i] = Math.max(size[i], unit * frs[i]); } }
  else if (stretchAuto && avail != null) { const used = size.reduce((a, x) => a + x, 0) + gap * (n - 1); const autos = tracks.map((t, i) => !fixed[i] && t.max === 'auto' ? i : -1).filter(i => i >= 0); if (used < avail && autos.length) for (const i of autos) size[i] += (avail - used) / autos.length; }
  return size; }
function gridColumnsIntr(b) { const items = gridItems(b); const cs = b.cs; const gap = len(cs.columnGapN, 0) || 0; let tracks = parseTracks(cs.gridTemplateColumns, null, gap, cs, items.length);
  if (!tracks) { let mn = 0, mx = 0; for (const k of items) { const t = intrinsic(k); mn = Math.max(mn, t[0]); mx = Math.max(mx, t[1]); } return [mn, mx]; }
  const pl = placeGrid(b, items, tracks.length, areasOf(cs.gridTemplateAreas)); while (tracks.length < pl.ncols) tracks.push({ min: 'auto', max: 'auto' });
  const sz = sizeTracks(tracks, items, null, gap, k => [k._c, k._cs], k => { const t = intrinsic(k); return [t[0] + k.ml + k.mr, t[1] + k.ml + k.mr]; }); const w = sz.reduce((a, x) => a + x, 0) + gap * (sz.length - 1); return [w, w]; }
function layoutGrid(b, cw, innerH) {
  const cs = b.cs; const items = gridItems(b); for (const k of b.kids) if (k.absolute) placeStatic(k, b.bl + b.pl, b.bt + b.pt);
  for (const k of items) edges(k, cw);
  const cgap = len(cs.columnGapN, cw) || 0, rgap = len(cs.rowGapN, innerH || 0) || 0; const areas = areasOf(cs.gridTemplateAreas);
  let cols = parseTracks(cs.gridTemplateColumns, cw, cgap, cs, items.length) || (areas ? new Array(areas._cols).fill(0).map(() => ({ min: 'auto', max: 'auto' })) : [{ min: 'auto', max: { fr: 1 } }]);
  const rowsT = parseTracks(cs.gridTemplateRows, innerH, rgap, cs) || []; b._rowsExplicit = rowsT.length || (areas ? areas._rows : 0);
  const pl = placeGrid(b, items, cols.length, areas); while (cols.length < pl.ncols) cols.push(parseTracks(cs.gridAutoColumns, cw, cgap, cs)[0] || { min: 'auto', max: 'auto' });
  const csz = sizeTracks(cols, items, cw, cgap, k => [k._c, k._cs], k => { const t = intrinsic(k); return [t[0] + k.ml + k.mr, t[1] + k.ml + k.mr]; }, cs.justifyContent === 'normal' || cs.justifyContent === 'stretch');
  const colX = []; { let x = 0; for (let i = 0; i < csz.length; i++) { colX.push(x); x += csz[i] + cgap; } colX.push(x - cgap); }
  // rows: lay items out in their column width to get heights
  const nrows = Math.max(pl.nrows, rowsT.length); const rows = rowsT.slice(); const autoRow = parseTracks(cs.gridAutoRows, innerH, rgap, cs) || [{ min: 'auto', max: 'auto' }]; while (rows.length < nrows) rows.push(autoRow[(rows.length - rowsT.length) % autoRow.length]);
  const cellW = k => colX[Math.min(k._c + k._cs, csz.length)] - colX[k._c] - (k._c + k._cs >= csz.length ? 0 : cgap) - k.ml - k.mr;
  for (const k of items) { let js = k.cs.justifySelf; if (js === 'auto' || js === 'normal') js = cs.justifyItems === 'legacy' || cs.justifyItems === 'normal' ? 'stretch' : cs.justifyItems; const avail = Math.max(0, cellW(k));
    const sw = specW(k, avail + k.ml + k.mr); if (js === 'stretch' && sw === null && !k.replaced) layoutBox(k, avail + k.ml + k.mr, null, { w: clampW(k, avail, avail) }); else layoutBox(k, avail + k.ml + k.mr, null, { shrink: sw === null }); k._jself = js; }
  const rsz = sizeTracks(rows, items, innerH, rgap, k => [k._r, k._rs], k => [k.mt + k.h + k.mb, k.mt + k.h + k.mb], cs.alignContent === 'normal' || cs.alignContent === 'stretch');
  const rowY = []; { let y = 0; for (let i = 0; i < rsz.length; i++) { rowY.push(y); y += rsz[i] + rgap; } rowY.push(y - rgap); }
  // justify-content / align-content of the whole grid
  const gw = colX[colX.length - 1], gh = rowY[rowY.length - 1]; let ox = 0, oy = 0; const rtl = cs.direction === 'rtl';
  const jc = cs.justifyContent; if (gw < cw) { if (jc === 'center') ox = (cw - gw) / 2; else if (jc === 'end' || jc === 'flex-end') ox = cw - gw; }
  const ac = cs.alignContent; if (innerH != null && gh < innerH) { if (ac === 'center') oy = (innerH - gh) / 2; else if (ac === 'end' || ac === 'flex-end') oy = innerH - gh; }
  for (const k of items) { const cellH = rowY[Math.min(k._r + k._rs, rsz.length)] - rowY[k._r] - (k._r + k._rs >= rsz.length ? 0 : rgap); const cwid = cellW(k) + k.ml + k.mr;
    let as = k.cs.alignSelf; if (as === 'auto' || as === 'normal') as = cs.alignItems === 'normal' ? 'stretch' : cs.alignItems;
    if (as === 'stretch' && specH(k, cellH) === null && !k.replaced && Math.abs(k.mt + k.h + k.mb - cellH) > .01) layoutBox(k, cwid, cellH, { w: k.w, h: clampH(k, Math.max(0, cellH - k.mt - k.mb), cellH) });
    let x = colX[k._c] + k.ml; const js = k._jself; const freeX = cwid - k.ml - k.w - k.mr; if (js === 'center') x += freeX / 2; else if (js === 'end' || js === 'flex-end' || js === 'right') x += freeX;
    let y = rowY[k._r] + k.mt; const freeY = cellH - k.mt - k.h - k.mb; if (as === 'center') y += freeY / 2; else if (as === 'end' || as === 'flex-end') y += freeY;
    if (rtl) x = cw - (x - 0) - k.w;   // columns run right to left
    k.x = b.bl + b.pl + ox + x; k.y = b.bt + b.pt + oy + y; relOffset(k, cw, innerH); }
  b.cw = Math.max(cw, gw); return Math.max(gh, 0) + oy; }

// ---------------------------------------------------------------- positioned boxes, page coordinates, transforms
function finishAbs(b, cb) {   // place b's absolute children; cb: the containing block for them (positioned) or inherited
  const cs = b.cs; const positioned = cs && (cs.position !== 'static' || cs.transform !== 'none' || cs.filter !== 'none' && cs.filter) ;
  const myCb = positioned || !cb ? { box: b, x: b.bl, y: b.bt, w: b.w - b.bl - b.br, h: b.h - b.bt - b.bb } : cb;
  const walk = (p, cbx) => { for (const k of p.kids || []) { if (k.kind === 'text' || k.kind === 'br') continue;
      if (k.absolute) layoutAbs(k, p, cbx); else if (k.cs) { finishAbs(k, cbx === myCb && !(k.cs.position !== 'static' || k.cs.transform !== 'none') ? cbx : null); } } };
  // absolute children found in this box's flow (also inside non-positioned descendants) use the nearest positioned box
  for (const k of b.kids || []) { if (k.kind === 'text' || k.kind === 'br') continue; if (k.absolute) layoutAbs(k, b, myCb); else if (k.cs) finishAbs(k, (k.cs.position !== 'static' || k.cs.transform !== 'none') ? null : myCb); } }
function layoutAbs(k, parent, cb) {
  k._cb = cb; const cs = k.cs; const fixed = cs.position === 'fixed';
  // the containing block's rectangle, in the parent's coordinates
  let cbx, cby, cbw, cbh;
  if (fixed) { const o = offsetTo(parent, null); cbx = -o[0]; cby = -o[1]; cbw = G.innerWidth; cbh = G.innerHeight; }
  else { const o = offsetTo(parent, cb.box); cbx = cb.x - o[0]; cby = cb.y - o[1]; cbw = cb.w; cbh = cb.h; }
  // zoom (like Chrome): laid out in a containing block z times smaller, then all of it z times bigger from the block's corner
  const z = cs.zoomN || 1; k._zo = null; if (z !== 1) { cbw /= z; cbh /= z; k._zo = [cbx, cby]; }
  edges(k, cbw);
  const L = (v, b) => len(v, b);
  const hasL = !isAuto(cs.left), hasR = !isAuto(cs.right), hasT = !isAuto(cs.top), hasB = !isAuto(cs.bottom);
  let w = specW(k, cbw); let opts = {};
  if (w === null && hasL && hasR && !k.replaced) { w = cbw - L(cs.left, cbw) - L(cs.right, cbw) - k.ml - k.mr; opts.w = clampW(k, Math.max(w, 0), cbw); }
  else if (w === null || w === 'fit') opts.shrink = true;
  let h = specH(k, cbh); if (h === null && hasT && hasB && !k.replaced) opts.h = clampH(k, Math.max(0, cbh - L(cs.top, cbh) - L(cs.bottom, cbh) - k.mt - k.mb), cbh);
  layoutBox(k, cbw, cbh, opts);
  // auto margins centre between the insets
  if (hasL && hasR && cs.marginLeft === 'auto' && cs.marginRight === 'auto') { const free = cbw - L(cs.left, cbw) - L(cs.right, cbw) - k.w; if (free > 0) { k.ml = free / 2; k.mr = free / 2; } }
  if (hasT && hasB && cs.marginTop === 'auto' && cs.marginBottom === 'auto') { const free = cbh - L(cs.top, cbh) - L(cs.bottom, cbh) - k.h; if (free > 0) { k.mt = free / 2; k.mb = free / 2; } }
  const rtl = parent.cs && parent.cs.direction === 'rtl';
  if (hasL) k.x = cbx + L(cs.left, cbw) + k.ml; else if (hasR) k.x = cbx + cbw - L(cs.right, cbw) - k.w - k.mr; else k.x = (k.sx !== undefined ? k.sx : (rtl ? cbx + cbw - k.w : cbx)) + k.ml - (rtl && k.sx !== undefined ? k.w + k.ml + k.mr : 0);
  if (hasT) k.y = cby + L(cs.top, cbh) + k.mt; else if (hasB) k.y = cby + cbh - L(cs.bottom, cbh) - k.h - k.mb; else k.y = (k.sy !== undefined ? k.sy : cby) + k.mt;
  finishAbs(k, null); }
function offsetTo(b, anc) { let x = 0, y = 0; for (let n = b; n && n !== anc; n = n.parentBox) { x += n.x || 0; y += n.y || 0; } return [x, y]; }
function linkParents(b) { for (const k of b.kids || []) { if (k.kind === 'text' || k.kind === 'br') continue; k.parentBox = b; linkParents(k); } }
// page coordinates (before transforms), and the elements' _box
function finalize(b, px, py, scrollX, scrollY) {
  b.px = px + (b.x || 0) - scrollX; b.py = py + (b.y || 0) - scrollY; b.on = true;
  const el = b.el; if (el) { el._box = b; }
  else if (b.pseudo && b.owner) {}
  const sx = el ? el._sx || 0 : 0, sy = el ? el._sy || 0 : 0;
  const scrolls = b.cs && (b.cs.overflowX !== 'visible' || b.cs.overflowY !== 'visible');
  if (scrolls && el) { const maxY = Math.max(0, (b.ch || 0) + b.pt + b.pb - (b.h - b.bt - b.bb)); const maxX = Math.max(0, (b.cw || 0) - (b.w - b.bl - b.br)); if ((el._sy || 0) > maxY) el._sy = maxY; if ((el._sx || 0) > maxX) el._sx = maxX; }
  const sbShift = b.sbw && b.cs.direction === 'rtl' ? b.sbw : 0;   // right-to-left: the scrollbar is on the left, the content after it
  for (const k of b.kids || []) { if (k.kind === 'text' || k.kind === 'br') continue; finalize(k, b.px, b.py, (scrolls ? (el._sx || 0) : 0) - sbShift, scrolls ? (el._sy || 0) : 0); }
  // the scrolled size of the content
  if (scrolls) { let mx = 0, my = 0; for (const k of b.kids || []) { if (k.kind === 'text' || k.kind === 'br' || !k.w && !k.h) continue; mx = Math.max(mx, (k.x || 0) + k.w + (k.mr || 0) - b.bl); my = Math.max(my, (k.y || 0) + k.h + (k.mb || 0) - b.bt); } if (b.lines) for (const l of b.lines) my = Math.max(my, l.y + l.h - b.bt); b.cw = Math.max(b.w - b.bl - b.br, mx + b.pr); b.ch = Math.max(b.contentH || 0, my - b.pt); } }
// transforms: 4x4 matrices (column major, like matrix3d), page space; perspective from the parent; flattening at flat parents
const I4 = () => [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
function mul(a, b) { const o = new Array(16); for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++) o[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3]; return o; }
const T4 = (x, y, z) => [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z || 0, 1];
function flatten(m) { const o = m.slice(); o[2] = 0; o[6] = 0; o[10] = 1; o[14] = 0; o[8] = 0; o[9] = 0; o[11] = 0; return o; }
function parseTransform(s, w, h, ctx) { if (!s || s === 'none') return null; let m = I4(); const L = (v, basis) => len(C().lengthOf(v, ctx), basis);
  if (s.startsWith('interp(')) { const [a, bb, t] = s.slice(7, -1).split('|'); const A = parseTransform(a, w, h, ctx) || I4(), B = parseTransform(bb, w, h, ctx) || I4(); return A.map((x, i) => x + (B[i] - x) * +t); }
  const re = /([\w-]+)\(([^)]*)\)/g; let mm; while ((mm = re.exec(s))) { const f = mm[1].toLowerCase(); const a = mm[2].split(/\s*,\s*|\s+/).filter(Boolean); let t = null;
    const ang = v => { v = String(v || '0'); const n = parseFloat(v); if (/turn$/.test(v)) return n * Math.PI * 2; if (/grad$/.test(v)) return n * Math.PI / 200; if (/rad$/.test(v)) return n; return n * Math.PI / 180; };
    const num = v => parseFloat(v) * (/%$/.test(v) ? .01 : 1);
    switch (f) { case 'translate': t = T4(L(a[0], w), L(a[1] || '0', h), 0); break; case 'translatex': t = T4(L(a[0], w), 0, 0); break; case 'translatey': t = T4(0, L(a[0], h), 0); break;
      case 'translatez': t = T4(0, 0, L(a[0], 0)); break; case 'translate3d': t = T4(L(a[0], w), L(a[1] || '0', h), L(a[2] || '0', 0)); break;
      case 'scale': { const x = num(a[0]), y = a[1] !== undefined ? num(a[1]) : x; t = [x, 0, 0, 0, 0, y, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; break; }
      case 'scalex': t = [num(a[0]), 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; break; case 'scaley': t = [1, 0, 0, 0, 0, num(a[0]), 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; break; case 'scalez': t = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, num(a[0]), 0, 0, 0, 0, 1]; break;
      case 'scale3d': t = [num(a[0]), 0, 0, 0, 0, num(a[1]), 0, 0, 0, 0, num(a[2]), 0, 0, 0, 0, 1]; break;
      case 'rotate': case 'rotatez': { const r = ang(a[0]), c = Math.cos(r), sn = Math.sin(r); t = [c, sn, 0, 0, -sn, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; break; }
      case 'rotatex': { const r = ang(a[0]), c = Math.cos(r), sn = Math.sin(r); t = [1, 0, 0, 0, 0, c, sn, 0, 0, -sn, c, 0, 0, 0, 0, 1]; break; }
      case 'rotatey': { const r = ang(a[0]), c = Math.cos(r), sn = Math.sin(r); t = [c, 0, -sn, 0, 0, 1, 0, 0, sn, 0, c, 0, 0, 0, 0, 1]; break; }
      case 'rotate3d': { let x = +a[0], y = +a[1], z = +a[2]; const n = Math.hypot(x, y, z) || 1; x /= n; y /= n; z /= n; const r = ang(a[3]); const sc = Math.sin(r / 2) * Math.cos(r / 2), sq = Math.sin(r / 2) ** 2;
        t = [1 - 2 * (y * y + z * z) * sq, 2 * (x * y * sq + z * sc), 2 * (x * z * sq - y * sc), 0, 2 * (x * y * sq - z * sc), 1 - 2 * (x * x + z * z) * sq, 2 * (y * z * sq + x * sc), 0, 2 * (x * z * sq + y * sc), 2 * (y * z * sq - x * sc), 1 - 2 * (x * x + y * y) * sq, 0, 0, 0, 0, 1]; break; }
      case 'skew': { const x = Math.tan(ang(a[0])), y = Math.tan(ang(a[1] || '0')); t = [1, y, 0, 0, x, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; break; }
      case 'skewx': t = [1, 0, 0, 0, Math.tan(ang(a[0])), 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; break; case 'skewy': t = [1, Math.tan(ang(a[0])), 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]; break;
      case 'matrix': { const v = a.map(Number); t = [v[0], v[1], 0, 0, v[2], v[3], 0, 0, 0, 0, 1, 0, v[4], v[5], 0, 1]; break; }
      case 'matrix3d': t = a.map(Number); break;
      case 'perspective': { const d = L(a[0], 0); t = I4(); if (d > 0) t[11] = -1 / d; break; } }
    if (t) m = mul(m, t); }
  return m; }
// the box's own transform about its origin (page coordinates), or null
function boxMatrix(b) { const cs = b.cs; if (!cs) return null; let tf = cs.transform; const extra = [];
  if (cs.translate && cs.translate !== 'none') { const p = C().splitSpaces(cs.translate); extra.push('translate3d(' + (p[0] || '0') + ',' + (p[1] || '0') + ',' + (p[2] || '0') + ')'); }
  if (cs.rotate && cs.rotate !== 'none') { const p = C().splitSpaces(cs.rotate); extra.push(p.length === 1 ? 'rotate(' + p[0] + ')' : p.length === 2 ? 'rotate' + p[0].toUpperCase() + '(' + p[1] + ')' : 'rotate3d(' + p.join(',') + ')'); }
  if (cs.scale && cs.scale !== 'none') { const p = C().splitSpaces(cs.scale); extra.push('scale3d(' + p[0] + ',' + (p[1] || p[0]) + ',' + (p[2] || 1) + ')'); }
  const z = cs.zoomN || 1, hasT = !((!tf || tf === 'none') && !extra.length);
  if (!hasT && z === 1) return null;
  let M = null;
  if (hasT) { const t = parseTransform((extra.join(' ') + ' ' + (tf === 'none' ? '' : tf)).trim(), b.w, b.h, cs._ctx || {}) || I4();
    const o = C().splitSpaces(String(cs.transformOrigin || '50% 50%')); let ox = originOf(o[0] || 'center', b.w, 'x', cs), oy = originOf(o[1] || 'center', b.h, 'y', cs); const oz = o[2] ? len(C().lengthOf(o[2], cs._ctx || {}), 0) : 0;
    if (o.length === 1 && (o[0] === 'top' || o[0] === 'bottom')) { ox = b.w / 2; oy = originOf(o[0], b.h, 'y', cs); }
    M = mul(mul(T4(b.px + ox, b.py + oy, oz), t), T4(-(b.px + ox), -(b.py + oy), -oz)); }
  if (z !== 1) { // zoom: bigger from the containing block's corner (absolute/fixed boxes), else from the box's own corner
    const zx = b._zo ? b.px - (b.x - b._zo[0]) : b.px, zy = b._zo ? b.py - (b.y - b._zo[1]) : b.py;
    const Z = mul(mul(T4(zx, zy, 0), [z, 0, 0, 0, 0, z, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]), T4(-zx, -zy, 0)); M = M ? mul(Z, M) : Z; }
  return M; }
// what a parent's perspective does to its children
function perspectiveOf(b) { const cs = b.cs; if (!cs || !cs.perspective || cs.perspective === 'none') return null; const d = len(C().lengthOf(cs.perspective, cs._ctx || {}), 0); if (!(d > 0)) return null;
  const o = C().splitSpaces(String(cs.perspectiveOrigin || '50% 50%')); const ox = b.px + originOf(o[0] || 'center', b.w, 'x', cs), oy = b.py + originOf(o[1] || 'center', b.h, 'y', cs);
  const p = I4(); p[11] = -1 / d; return mul(mul(T4(ox, oy, 0), p), T4(-ox, -oy, 0)); }
// every box's matrix to the screen: _m (null: none), with 3D contexts kept (preserve-3d) and flattened elsewhere
function matrices(b, root, local) {
  const own = boxMatrix(b); let L = local; if (own) L = L ? mul(L, own) : own;
  b._m = root && L ? mul(root, L) : root || L || null; b._local = L; b._root = root;
  const pres = b.cs && b.cs.transformStyle === 'preserve-3d'; const P = perspectiveOf(b);
  let cRoot, cLocal; if (pres) { cRoot = root; cLocal = L; } else { cRoot = b._m ? (L ? (root ? mul(root, flatten(L)) : flatten(L)) : root) : null; cLocal = null; }
  if (P) cLocal = cLocal ? mul(cLocal, P) : P;
  for (const k of b.kids || []) { if (k.kind === 'text' || k.kind === 'br' || !k.cs) continue; matrices(k, cRoot, cLocal); } }
function project(m, x, y) { if (!m) return [x, y, 1]; const W = m[3] * x + m[7] * y + m[15]; return [(m[0] * x + m[4] * y + m[12]) / W, (m[1] * x + m[5] * y + m[13]) / W, W]; }
function unproject(m, x, y) { if (!m) return [x, y]; // the plane z = 0: a homography
  const a = m[0], b = m[4], c = m[12], d = m[1], e = m[5], f = m[13], g = m[3], h = m[7], i = m[15];
  const A = e * i - f * h, B = -(b * i - c * h), Cc = b * f - c * e, D = -(d * i - f * g), E = a * i - c * g, F = -(a * f - c * d), Gg = d * h - e * g, Hh = -(a * h - b * g), II = a * e - b * d;
  const w = Gg * x + Hh * y + II; if (Math.abs(w) < 1e-12) return null; return [(A * x + B * y + Cc) / w, (D * x + E * y + F) / w]; }
function originOf(v, size, axis, cs) { if (v === 'left' || v === 'top') return 0; if (v === 'right' || v === 'bottom') return size; if (v === 'center') return size / 2; return len(C().lengthOf(v, cs._ctx || {}), size); }

// ---------------------------------------------------------------- the whole page
let ROOT = null, VERSION = 0;
function layoutPage() {
  const doc = G.document; const html = doc.documentElement; if (!html || !html._cs) return;
  // reset the boxes (elements that are no longer shown)
  const prevOn = []; const resetWalk = el => { if (el._box) { el._box.on = false; } for (const c of el.childNodes) if (c.nodeType === 1) resetWalk(c); }; resetWalk(html);
  const root = build(html, html._cs); const W = G.innerWidth, H = G.innerHeight;
  root.x = 0; root.y = 0; layoutBox(root, W, H, { inFlow: true }); root.x = root.ml; root.y = root.mt;
  linkParents(root); finishAbs(root, { box: root, x: 0, y: 0, w: W, h: H });
  finalize(root, 0, 0, 0, 0); matrices(root, null, null);
  ROOT = root; VERSION++; }
// a change inside an absolutely positioned box (or fixed) moves nothing outside it: only that box is laid out again (like
// browsers); false: the whole page must be laid out
function relayout(els) {
  if (!ROOT) return false; const roots = new Set();
  for (const el of els) {
    if (!el || el.nodeType !== 1) return false;
    let hiddenAbove = false; for (let n = el.parentNode; n && n.nodeType === 1; n = n.parentNode) if (!n._cs || n._cs.display === 'none') { hiddenAbove = true; break; }
    if (hiddenAbove || !el.isConnected) continue;   // in a hidden part of the page: nothing shows it
    if (!el._cs) continue;
    let A = null; for (let n = el; n && n.nodeType === 1; n = n.parentNode) { const b = n._box; if (b && b.on && b.absolute && b.el === n) { A = n; break; } }
    if (!A) { if (el._cs.display === 'none' && !(el._box && el._box.on)) continue; return false; }
    const pos = A._cs.position; if (A._cs.display !== 'none' && pos !== 'absolute' && pos !== 'fixed') return false;
    if (A._cs.display === 'contents' || A._cs.float && A._cs.float !== 'none') return false;
    roots.add(A); }
  // the outermost ones; their boxes' parents must be steady (no scrolling container around them: its scrolled size would change)
  const list = [...roots].filter(A => { for (let n = A.parentNode; n && n.nodeType === 1; n = n.parentNode) if (roots.has(n)) return false; return true; });
  for (const A of list) { const old = A._box, par = old.parentBox; if (!par || par.kids.indexOf(old) < 0) return false;
    for (let p = par; p; p = p.parentBox) { const c = p.cs; if (c && (/auto|scroll/.test(c.overflowX) || /auto|scroll/.test(c.overflowY))) return false; } }
  const off = b => { if (b.el && b.el._box === b) b.el._box.on = false; else b.on = false; for (const k of b.kids || []) if (k.kind !== 'text' && k.kind !== 'br') off(k); };
  for (const A of list) { const old = A._box, par = old.parentBox, i = par.kids.indexOf(old);
    off(old);
    if (A._cs.display === 'none') { par.kids.splice(i, 1); continue; }
    const nb = build(A, A._cs); nb.absolute = true; nb.sx = old.sx; nb.sy = old.sy; par.kids[i] = nb; nb.parentBox = par;
    layoutAbs(nb, par, old._cb); linkParents(nb);
    const scrolls = par.cs && (par.cs.overflowX !== 'visible' || par.cs.overflowY !== 'visible') && par.el; const sbShift = par.sbw && par.cs.direction === 'rtl' ? par.sbw : 0;
    finalize(nb, par.px, par.py, (scrolls ? (par.el._sx || 0) : 0) - sbShift, scrolls ? (par.el._sy || 0) : 0); }
  matrices(ROOT, null, null); VERSION++; return true; }
// an element's style changed without a new layout: its text and anonymous boxes take the new style
function restyleBox(b, prev, cs) { b.cs = cs; const fix = (x, ap, ac) => {
    if (x.lines) for (const L of x.lines) for (const it of L.items) if (it.cs === prev) it.cs = cs;
    for (const k of x.kids || []) { if (k.kind === 'text' || k.kind === 'br') { if (k.cs === prev) k.cs = cs; continue; } if (k.anon && !k.el) { if (k.cs === ap) k.cs = ac; fix(k, null, ac); } } };
  fix(b, anonCache.get(prev), anonCs(cs)); }
// hit testing: the topmost element under a point (CSS px), in paint order
function hit(x, y, all) { if (!ROOT) return all ? [] : null; const out = []; G.__pwPaintOrder ? G.__pwPaintOrder(ROOT, (b, m, clip) => { if (!b.el && !b.owner) return; const cs = b.cs; if (cs.pointerEvents === 'none' || cs.visibility === 'hidden') return;
    if (clip && (x < clip[0] || y < clip[1] || x > clip[2] || y > clip[3])) return;
    let px = x, py = y; if (m) { const u = unproject(m, x, y); if (!u) return; px = u[0]; py = u[1]; }
    let inside = false; if (b.inlineBox && b.frags && b.frags.length) inside = b.frags.some(f => px >= b.px + f.x && py >= b.py + f.y && px < b.px + f.x + f.w && py < b.py + f.y + f.h); else inside = px >= b.px && py >= b.py && px < b.px + b.w && py < b.py + b.h;
    if (inside) out.push(b.el || b.owner); }) : null;
  out.reverse(); const seen = new Set(), uniq = out.filter(e => !seen.has(e) && seen.add(e)); return all ? uniq : uniq[0] || G.document.documentElement; }
G.__layout = { layoutPage, relayout, restyleBox, hit, boxMatrix, parseTransform, mul, matrices, project, unproject, flatten, lineHeightOf, metrics, measure, fontKey, RTL_RE, get root() { return ROOT; }, get version() { return VERSION; }, clearMeasure() { mcache.clear(); metCache.clear(); } };
G.__pwHit = (x, y) => hit(x, y, false); G.__pwHitAll = (x, y) => hit(x, y, true);
})();
