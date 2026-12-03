// The browser side of canvas 2D for game scripts: HTMLCanvasElement, CanvasRenderingContext2D, Image, ImageData,
// CanvasGradient, CanvasPattern and document.createElement, on the engine's native canvas (canvas2d.cpp).
#include "canvas2d.h"
namespace pge {
const char* CANVAS_JS = R"JS(
(() => {
const N = globalThis.__n;
// ---- CSS colours -> [r, g, b, a] (0 .. 1)
const NAMED = { black: '#000', white: '#fff', red: '#f00', green: '#008000', lime: '#0f0', blue: '#00f', yellow: '#ff0', cyan: '#0ff', aqua: '#0ff', magenta: '#f0f', fuchsia: '#f0f',
  gray: '#808080', grey: '#808080', silver: '#c0c0c0', maroon: '#800000', olive: '#808000', navy: '#000080', purple: '#800080', teal: '#008080', orange: '#ffa500', gold: '#ffd700',
  pink: '#ffc0cb', brown: '#a52a2a', transparent: 'rgba(0,0,0,0)', darkgray: '#a9a9a9', darkgrey: '#a9a9a9', lightgray: '#d3d3d3', lightgrey: '#d3d3d3', dimgray: '#696969',
  darkred: '#8b0000', darkgreen: '#006400', darkblue: '#00008b', skyblue: '#87ceeb', crimson: '#dc143c', coral: '#ff7f50', tomato: '#ff6347', khaki: '#f0e68c', beige: '#f5f5dc',
  tan: '#d2b48c', chocolate: '#d2691e', sienna: '#a0522d', saddlebrown: '#8b4513', firebrick: '#b22222', indigo: '#4b0082', violet: '#ee82ee', orchid: '#da70d6', salmon: '#fa8072',
  turquoise: '#40e0d0', ivory: '#fffff0', wheat: '#f5deb3', lavender: '#e6e6fa', steelblue: '#4682b4', royalblue: '#4169e1', forestgreen: '#228b22', seagreen: '#2e8b57',
  slategray: '#708090', lightblue: '#add8e6', lightgreen: '#90ee90', yellowgreen: '#9acd32', orangered: '#ff4500', deepskyblue: '#00bfff', dodgerblue: '#1e90ff', hotpink: '#ff69b4',
  darkorange: '#ff8c00', goldenrod: '#daa520', peru: '#cd853f', limegreen: '#32cd32', midnightblue: '#191970', darkslategray: '#2f4f4f', whitesmoke: '#f5f5f5', gainsboro: '#dcdcdc' };
const colCache = new Map();
function hsl2rgb(h, s, l) { h = ((h % 360) + 360) % 360 / 360; const q = l < .5 ? l * (1 + s) : l + s - l * s, p = 2 * l - q;
  const f = t => { t = (t % 1 + 1) % 1; return t < 1 / 6 ? p + (q - p) * 6 * t : t < .5 ? q : t < 2 / 3 ? p + (q - p) * (2 / 3 - t) * 6 : p; }; return [f(h + 1 / 3), f(h), f(h - 1 / 3)]; }
function parseColor(s) {
  if (typeof s !== 'string') return null; let c = colCache.get(s); if (c) return c; let t = s.trim().toLowerCase(); if (NAMED[t]) t = NAMED[t];
  let r = null;
  if (t[0] === '#') { let h = t.slice(1); if (h.length === 3 || h.length === 4) h = [...h].map(x => x + x).join('');
    if (/^[0-9a-f]{6}([0-9a-f]{2})?$/.test(h)) r = [parseInt(h.slice(0, 2), 16) / 255, parseInt(h.slice(2, 4), 16) / 255, parseInt(h.slice(4, 6), 16) / 255, h.length === 8 ? parseInt(h.slice(6, 8), 16) / 255 : 1]; }
  else { const m = /^(rgba?|hsla?)\(([^)]*)\)$/.exec(t);
    if (m) { const parts = m[2].split(/[\s,\/]+/).filter(x => x); const num = (x, scale) => x.endsWith('%') ? parseFloat(x) / 100 * scale : parseFloat(x);
      if (m[1][0] === 'r') r = [num(parts[0], 255) / 255, num(parts[1], 255) / 255, num(parts[2], 255) / 255, parts[3] !== undefined ? num(parts[3], 1) : 1];
      else { const [R, G, B] = hsl2rgb(parseFloat(parts[0]), num(parts[1], 1), num(parts[2], 1)); r = [R, G, B, parts[3] !== undefined ? num(parts[3], 1) : 1]; } } }
  if (r) { r = r.map(v => isFinite(v) ? Math.min(1, Math.max(0, v)) : 0); if (colCache.size > 5000) colCache.clear(); colCache.set(s, r); }
  return r;
}
// ---- CSS fonts: "bold 14px 'Pixelify Sans', sans-serif"
const fontCache = new Map();
function parseFont(s) { let f = fontCache.get(s); if (f) return f; f = { weight: 400, size: 10, family: 'sans-serif' };
  const m = /^\s*((?:(?:italic|oblique|normal|small-caps|bold|bolder|lighter|\d{3})\s+)*)([\d.]+)(px|pt|em|rem)(?:\/[\d.]+\w*)?\s+(.+)$/i.exec(String(s));
  if (m) { for (const w of m[1].trim().split(/\s+/)) { if (w === 'bold' || w === 'bolder') f.weight = 700; else if (w === 'lighter') f.weight = 300; else if (/^\d{3}$/.test(w)) f.weight = +w; }
    f.size = parseFloat(m[2]) * (m[3] === 'pt' ? 4 / 3 : m[3] === 'em' || m[3] === 'rem' ? 16 : 1); f.family = m[4]; }
  fontCache.set(s, f); return f; }
const COMP = { 'source-over': 14, 'source-in': 1, 'copy': 2, 'source-out': 3, 'destination-in': 4, 'destination-atop': 7, 'lighter': 10, 'destination-over': 11, 'destination-out': 12, 'source-atop': 13, 'xor': 15 };
const CAP = { butt: 0, square: 1, round: 2 }, JOIN = { miter: 0, bevel: 1, round: 2 };
const ALIGN = { left: 0, right: 1, center: 2, start: 3, end: 4 }, BASE = { alphabetic: 0, top: 1, middle: 2, bottom: 3, hanging: 4, ideographic: 3 };
class CanvasGradient { constructor(kind, args) { this._k = kind; this._a = args; this._stops = []; } addColorStop(o, c) { const p = parseColor(c); if (p) this._stops.push(+o, ...p); } }
class CanvasPattern { constructor(src, rep) { this._src = src; this._rep = { 'repeat': 0, 'repeat-x': 1, 'repeat-y': 2, 'no-repeat': 3 }[rep || 'repeat'] || 0; } setTransform() {} }
class ImageData { constructor(a, b, c) { if (a instanceof Uint8ClampedArray) { this.data = a; this.width = b; this.height = c || (a.length / 4 / b); } else { this.width = a; this.height = b; this.data = new Uint8ClampedArray(a * b * 4); } } }
const srcId = s => s && (s._cv ? s._cv : s.canvas && s.canvas._cv ? s.canvas._cv : 0);
const defaults = () => ({ fillStyle: '#000000', strokeStyle: '#000000', globalAlpha: 1, globalCompositeOperation: 'source-over', lineWidth: 1, lineCap: 'butt', lineJoin: 'miter', miterLimit: 10,
  shadowColor: 'rgba(0,0,0,0)', shadowBlur: 0, shadowOffsetX: 0, shadowOffsetY: 0, lineDashOffset: 0, dash: [], font: '10px sans-serif', textAlign: 'start', textBaseline: 'alphabetic',
  imageSmoothingEnabled: true, filter: 'none', direction: 'inherit', letterSpacing: '0px', imageSmoothingQuality: 'low' });
class CanvasRenderingContext2D {
  constructor(canvas) { this.canvas = canvas; this._s = defaults(); this._stack = []; this._path = []; this._dirty = 7; }
  _id() { return this.canvas._cv; }
  _sync() { const s = this._s, id = this._id();
    if (this._dirty & 1) { const sc = parseColor(s.shadowColor) || [0, 0, 0, 0]; N.cvState(id, s.globalAlpha, COMP[s.globalCompositeOperation] || 14, s.lineWidth, CAP[s.lineCap] || 0, JOIN[s.lineJoin] || 0, s.miterLimit,
        sc[0], sc[1], sc[2], sc[3], s.shadowBlur, s.shadowOffsetX, s.shadowOffsetY, s.lineDashOffset, s.imageSmoothingEnabled ? 1 : 0); N.cvDash(id, new Float32Array(s.dash)); }
    if (this._dirty & 2) this._brush(0, s.fillStyle); if (this._dirty & 4) this._brush(1, s.strokeStyle); this._dirty = 0; }
  _brush(t, v) { const id = this._id();
    if (typeof v === 'string') { const c = parseColor(v) || [0, 0, 0, 1]; N.cvColor(id, t, c[0], c[1], c[2], c[3]); }
    else if (v instanceof CanvasGradient) { const a = v._a; N.cvGrad(id, t, v._k, a[0], a[1], a[2], a[3], a[4] || 0, a[5] || 0, new Float32Array(v._stops)); }
    else if (v instanceof CanvasPattern) { const sid = srcId(v._src); if (sid) N.cvPattern(id, t, sid, v._rep); } }
  _flush() { if (this._path.length) { N.cvPath(this._id(), new Float32Array(this._path)); this._path.length = 0; } }
  // state
  save() { this._flush(); this._stack.push(Object.assign({}, this._s, { dash: this._s.dash.slice() })); N.cvSave(this._id()); }
  restore() { this._flush(); if (!this._stack.length) return; this._s = this._stack.pop(); N.cvRestore(this._id()); this._dirty = 7; }
  // transforms (applied to path points as they are added, like a browser)
  _xf(a, b, c, d, e, f, set) { this._flush(); N.cvXform(this._id(), a, b, c, d, e, f, set ? 1 : 0); if (set) this._m = [a, b, c, d, e, f]; else { const m = this._m || [1, 0, 0, 1, 0, 0];
      this._m = [m[0] * a + m[2] * b, m[1] * a + m[3] * b, m[0] * c + m[2] * d, m[1] * c + m[3] * d, m[0] * e + m[2] * f + m[4], m[1] * e + m[3] * f + m[5]]; } }
  translate(x, y) { this._xf(1, 0, 0, 1, +x, +y); } scale(x, y) { this._xf(+x, 0, 0, +y, 0, 0); } rotate(a) { const c = Math.cos(a), s = Math.sin(a); this._xf(c, s, -s, c, 0, 0); }
  transform(a, b, c, d, e, f) { this._xf(+a, +b, +c, +d, +e, +f); } setTransform(a, b, c, d, e, f) { if (a && typeof a === 'object') ({ a, b, c, d, e, f } = a); if (a === undefined) [a, b, c, d, e, f] = [1, 0, 0, 1, 0, 0]; this._xf(+a, +b, +c, +d, +e, +f, true); }
  resetTransform() { this.setTransform(1, 0, 0, 1, 0, 0); }
  getTransform() { const m = this._m || [1, 0, 0, 1, 0, 0]; return { a: m[0], b: m[1], c: m[2], d: m[3], e: m[4], f: m[5] }; }
  // paths
  beginPath() { this._path.length = 0; this._path.push(0); } moveTo(x, y) { this._path.push(1, +x, +y); } lineTo(x, y) { this._path.push(2, +x, +y); }
  quadraticCurveTo(a, b, x, y) { this._path.push(3, +a, +b, +x, +y); } bezierCurveTo(a, b, c, d, x, y) { this._path.push(4, +a, +b, +c, +d, +x, +y); }
  arc(x, y, r, a0, a1, ccw) { this._path.push(5, +x, +y, +r, +a0, +a1, ccw ? 1 : 0); } arcTo(a, b, c, d, r) { this._path.push(8, +a, +b, +c, +d, +r); }
  ellipse(x, y, rx, ry, rot, a0, a1, ccw) { this._path.push(9, +x, +y, +rx, +ry, +rot, +a0, +a1, ccw ? 1 : 0); }
  rect(x, y, w, h) { this._path.push(6, +x, +y, +w, +h); } closePath() { this._path.push(7); }
  roundRect(x, y, w, h, r) { let rr = Array.isArray(r) ? r[0] : r || 0; rr = Math.min(Math.abs(rr), Math.abs(w) / 2, Math.abs(h) / 2); this.moveTo(x + rr, y); this.arcTo(x + w, y, x + w, y + h, rr); this.arcTo(x + w, y + h, x, y + h, rr); this.arcTo(x, y + h, x, y, rr); this.arcTo(x, y, x + w, y, rr); this.closePath(); }
  fill() { this._flush(); this._sync(); N.cvFill(this._id()); } stroke() { this._flush(); this._sync(); N.cvStroke(this._id()); } clip() { this._flush(); N.cvClip(this._id()); }
  isPointInPath(x, y) { this._flush(); return N.cvInPath(this._id(), +x, +y); }
  fillRect(x, y, w, h) { this._flush(); this._sync(); N.cvRect(this._id(), 0, +x, +y, +w, +h); } strokeRect(x, y, w, h) { this._flush(); this._sync(); N.cvRect(this._id(), 1, +x, +y, +w, +h); }
  clearRect(x, y, w, h) { this._flush(); this._sync(); N.cvRect(this._id(), 2, +x, +y, +w, +h); }
  // text
  _text(stroke, t, x, y, mw) { this._flush(); this._sync(); const f = parseFont(this._s.font); N.cvText(this._id(), stroke ? 1 : 0, String(t), +x, +y, mw === undefined ? 0 : +mw, ALIGN[this._s.textAlign] || 0, BASE[this._s.textBaseline] || 0, f.family, f.weight, f.size); }
  fillText(t, x, y, mw) { this._text(0, t, x, y, mw); } strokeText(t, x, y, mw) { this._text(1, t, x, y, mw); }
  measureText(t) { this._flush(); const f = parseFont(this._s.font); const w = N.cvMeasure(this._id(), String(t), f.family, f.weight, f.size); return { width: w, actualBoundingBoxAscent: f.size * .8, actualBoundingBoxDescent: f.size * .2, fontBoundingBoxAscent: f.size * .9, fontBoundingBoxDescent: f.size * .25 }; }
  // images: a canvas, an Image, an ImageBitmap-like {_cv}; (img, dx, dy) | (img, dx, dy, dw, dh) | (img, sx, sy, sw, sh, dx, dy, dw, dh)
  drawImage(img, a, b, c, d, e, f, g, h) { const sid = srcId(img); if (!sid) return; const W = img.width, H = img.height; this._flush(); this._sync();
    if (c === undefined) N.cvDraw(this._id(), sid, 0, 0, W, H, +a, +b, W, H); else if (e === undefined) N.cvDraw(this._id(), sid, 0, 0, W, H, +a, +b, +c, +d);
    else N.cvDraw(this._id(), sid, +a, +b, +c, +d, +e, +f, +g, +h); }
  createImageData(w, h) { if (w instanceof ImageData) return new ImageData(w.width, w.height); return new ImageData(Math.max(1, w | 0), Math.max(1, h | 0)); }
  getImageData(x, y, w, h) { this._flush(); w = Math.max(1, w | 0); h = Math.max(1, h | 0); return new ImageData(new Uint8ClampedArray(N.cvGet(this._id(), x | 0, y | 0, w, h)), w, h); }
  putImageData(d, x, y, dx, dy, dw, dh) { this._flush(); let data = d.data, w = d.width, h = d.height;
    if (dx !== undefined) { const x0 = Math.max(0, dx | 0), y0 = Math.max(0, dy | 0), x1 = Math.min(w, (dx + dw) | 0), y1 = Math.min(h, (dy + dh) | 0); if (x1 <= x0 || y1 <= y0) return;
      const nw = x1 - x0, nh = y1 - y0, part = new Uint8ClampedArray(nw * nh * 4); for (let r = 0; r < nh; r++) part.set(data.subarray(((y0 + r) * w + x0) * 4, ((y0 + r) * w + x1) * 4), r * nw * 4);
      data = part; x += x0; y += y0; w = nw; h = nh; }
    N.cvPut(this._id(), data, w, h, x | 0, y | 0); }
  createLinearGradient(x0, y0, x1, y1) { return new CanvasGradient(0, [x0, y0, x1, y1]); }
  createRadialGradient(x0, y0, r0, x1, y1, r1) { return new CanvasGradient(1, [x0, y0, r0, x1, y1, r1]); }
  createPattern(img, rep) { return new CanvasPattern(img, rep); }
  setLineDash(a) { this._s.dash = (a || []).map(Number); if (this._s.dash.length % 2) this._s.dash = this._s.dash.concat(this._s.dash); this._dirty |= 1; } getLineDash() { return this._s.dash.slice(); }
}
const P1 = ['globalAlpha', 'globalCompositeOperation', 'lineWidth', 'lineCap', 'lineJoin', 'miterLimit', 'shadowColor', 'shadowBlur', 'shadowOffsetX', 'shadowOffsetY', 'lineDashOffset', 'imageSmoothingEnabled'];
for (const k of P1) Object.defineProperty(CanvasRenderingContext2D.prototype, k, { get() { return this._s[k]; }, set(v) { if (k === 'imageSmoothingEnabled') v = !!v; else if (typeof this._s[k] === 'number') { v = +v; if (!isFinite(v)) return; } this._s[k] = v; this._dirty |= 1; } });
for (const [k, bit] of [['fillStyle', 2], ['strokeStyle', 4]]) Object.defineProperty(CanvasRenderingContext2D.prototype, k, { get() { return this._s[k]; }, set(v) { if (typeof v === 'string' && !parseColor(v)) return; this._s[k] = v; this._dirty |= bit; } });
for (const k of ['font', 'textAlign', 'textBaseline', 'filter', 'direction', 'letterSpacing', 'imageSmoothingQuality']) Object.defineProperty(CanvasRenderingContext2D.prototype, k, { get() { return this._s[k]; }, set(v) { this._s[k] = String(v); } });
// ---- the canvas element
const noop = () => {};
class HTMLCanvasElement {
  constructor(w, h) { this._w = w || 300; this._h = h || 150; this._cv = N.cvNew(this._w, this._h); this._ctx = null; this.style = {}; this.dataset = {}; this.classList = { add: noop, remove: noop, toggle: noop, contains: () => false }; }
  get width() { return this._w; } set width(v) { v = Math.max(1, v | 0); this._w = v; N.cvResize(this._cv, this._w, this._h); if (this._ctx) this._ctx._reset(); }
  get height() { return this._h; } set height(v) { v = Math.max(1, v | 0); this._h = v; N.cvResize(this._cv, this._w, this._h); if (this._ctx) this._ctx._reset(); }
  getContext(kind) { if (kind !== '2d') return null; if (!this._ctx) this._ctx = new CanvasRenderingContext2D(this); return this._ctx; }
  addEventListener() {} removeEventListener() {} getBoundingClientRect() { return { left: 0, top: 0, width: this._w, height: this._h, right: this._w, bottom: this._h, x: 0, y: 0 }; }
  toDataURL() { return 'canvas:' + this._cv; } toBlob(cb) { if (cb) cb(null); } remove() {} setAttribute() {} appendChild() {}
  dispose() { if (this._cv) N.cvFree(this._cv); this._cv = 0; }
  // the engine: show it in the UI (image: canvas.url) or use it as a 3D texture
  get url() { return 'canvas:' + this._cv; }
}
CanvasRenderingContext2D.prototype._reset = function () { this._s = defaults(); this._stack = []; this._path = []; this._dirty = 7; this._m = null; };
class Image {
  constructor(w, h) { this._cv = 0; this.width = w || 0; this.height = h || 0; this.naturalWidth = 0; this.naturalHeight = 0; this.complete = false; this.onload = null; this.onerror = null; this._src = ''; this.crossOrigin = ''; this.decoding = 'auto'; }
  get src() { return this._src; }
  set src(v) { this._src = String(v); let file = this._src; const m = /^canvas:(\d+)$/.exec(file);
    if (m) { this._cv = +m[1]; [this.width, this.height] = N.cvSize(this._cv); this.naturalWidth = this.width; this.naturalHeight = this.height; this.complete = true; Promise.resolve().then(() => this.onload && this.onload({ target: this })); return; }
    const r = N.cvLoad(file.replace(/^\.\//, '')); if (!r) { this.complete = true; Promise.resolve().then(() => this.onerror && this.onerror(new Error('can\'t load ' + file))); return; }
    if (this._cv) N.cvFree(this._cv); [this._cv, this.width, this.height] = r; this.naturalWidth = this.width; this.naturalHeight = this.height; this.complete = true;
    Promise.resolve().then(() => this.onload && this.onload({ target: this })); }
  decode() { return Promise.resolve(); } addEventListener(t, f) { if (t === 'load') this.onload = f; else if (t === 'error') this.onerror = f; } removeEventListener() {}
}
globalThis.HTMLCanvasElement = HTMLCanvasElement; globalThis.CanvasRenderingContext2D = CanvasRenderingContext2D; globalThis.Image = Image; globalThis.HTMLImageElement = Image;
globalThis.ImageData = ImageData; globalThis.CanvasGradient = CanvasGradient; globalThis.CanvasPattern = CanvasPattern;
globalThis.OffscreenCanvas = class OffscreenCanvas extends HTMLCanvasElement { constructor(w, h) { super(w, h); } };
globalThis.canvasFonts = { add(family, weight, file) { N.cvFont(String(family), weight | 0 || 400, String(file)); } };   // fonts for canvas text, by CSS family and weight
globalThis.parseCssColor = parseColor;
})();
)JS";
}
