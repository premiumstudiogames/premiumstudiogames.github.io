// The browser around the page: window, timers, frames, input events, pointer lock, storage, pictures, fonts, workers,
// blobs, fetch, dialogs. Runs in the page's own JavaScript world; __host is the runtime's (Node) side, __pw the native module.
(() => {
const G = globalThis, H = G.__host, N = G.__pw;
class Window extends EventTarget {} G.Window = Window; try { Object.setPrototypeOf(G, Window.prototype); } catch (e) { for (const k of ['addEventListener', 'removeEventListener', 'dispatchEvent', '_fire']) G[k] = EventTarget.prototype[k]; }
G.window = G; G.self = G; G.top = G; G.parent = G; G.frames = G; G.opener = null; G.frameElement = null; G.closed = false; G.name = '';
G.queueMicrotask = G.queueMicrotask || (f => Promise.resolve().then(f));
G.console = H.console;
G.performance = G.performance || { now: () => N.now() - H.t0, timeOrigin: Date.now() - (N.now() - H.t0), mark() {}, measure() {}, getEntriesByName: () => [], getEntriesByType: () => [], clearMarks() {}, clearMeasures() {}, memory: { usedJSHeapSize: 0, jsHeapSizeLimit: 4e9, totalJSHeapSize: 0 } };
if (!G.performance.now) G.performance.now = () => N.now() - H.t0;
// ---- timers (numbers like a browser)
const timers = new Map(); let tid = 0;
G.setTimeout = (f, ms, ...a) => { const id = ++tid; const h = H.setTimeout(() => { timers.delete(id); if (typeof f === 'function') { try { f(...a); } catch (e) { G.__dom.reportError(e); } } else try { (0, eval)(String(f)); } catch (e) { G.__dom.reportError(e); } }, Math.max(0, +ms || 0)); timers.set(id, h); return id; };
G.setInterval = (f, ms, ...a) => { const id = ++tid; const h = H.setInterval(() => { try { f(...a); } catch (e) { G.__dom.reportError(e); } }, Math.max(1, +ms || 0)); timers.set(id, h); return id; };
G.clearTimeout = G.clearInterval = id => { const h = timers.get(id); if (h) { H.clearTimeout(h); timers.delete(id); } };
let rafs = new Map(), rafId = 0;
G.requestAnimationFrame = f => { const id = ++rafId; rafs.set(id, f); return id; };
G.cancelAnimationFrame = id => { rafs.delete(id); };
G.requestIdleCallback = f => G.setTimeout(() => f({ didTimeout: false, timeRemaining: () => 8 }), 1); G.cancelIdleCallback = id => G.clearTimeout(id);
// ---- small web APIs from the runtime
for (const k of ['TextEncoder', 'TextDecoder', 'URL', 'URLSearchParams', 'AbortController', 'AbortSignal', 'Headers', 'Request', 'Response', 'FormData', 'BroadcastChannel', 'MessageChannel', 'MessagePort', 'File', 'WebSocket', 'DOMException', 'structuredClone', 'CompressionStream', 'DecompressionStream', 'ReadableStream', 'WritableStream', 'TransformStream', 'Intl'])
  if (H.web[k] && !G[k]) G[k] = H.web[k];
G.atob = s => H.atob(String(s)); G.btoa = s => H.btoa(String(s));
G.__b64 = u8 => H.b64(u8);
G.crypto = { getRandomValues: a => H.randomFill(a), randomUUID: () => H.uuid(), subtle: H.web.crypto && H.web.crypto.subtle };
// typed arrays from another world (workers, the runtime) into this page's own
function adopt(v) { if (v === null || typeof v !== 'object') return v;
  if (ArrayBuffer.isView(v)) { if (v instanceof G[v.constructor.name]) return v; const C = G[v.constructor.name] || Uint8Array; return v.constructor.name === 'DataView' ? new DataView(v.buffer, v.byteOffset, v.byteLength) : new C(v.buffer, v.byteOffset, v.length); }
  if (Object.prototype.toString.call(v) === '[object ArrayBuffer]') return v;
  if (Array.isArray(v)) { const a = new Array(v.length); for (let i = 0; i < v.length; i++) a[i] = adopt(v[i]); return a; }
  if (v instanceof G.Object) { for (const k in v) v[k] = adopt(v[k]); return v; }
  if (Object.prototype.toString.call(v) === '[object Map]') { const m = new Map(); for (const [k, x] of v) m.set(adopt(k), adopt(x)); return m; }
  if (Object.prototype.toString.call(v) === '[object Set]') { const s = new Set(); for (const x of v) s.add(adopt(x)); return s; }
  if (Object.prototype.toString.call(v) === '[object Date]') return new Date(v.getTime());
  const o = {}; for (const k of Object.keys(v)) o[k] = adopt(v[k]); return o; }
G.__adopt = adopt;
// ---- blobs (text kept, so workers and pictures can be made from them right away)
const HostBlob = H.web.Blob;
class Blob extends HostBlob { constructor(parts, opts) { parts = parts || []; super(parts.map(p => p && p._pwBytes ? p._pwBytes : p), opts); this._parts = parts; }
  get _pwBytes() { return this._bytesSync(); }
  _bytesSync() { const chunks = []; for (const p of this._parts) { if (typeof p === 'string') chunks.push(H.utf8(p)); else if (p instanceof ArrayBuffer || Object.prototype.toString.call(p) === '[object ArrayBuffer]') chunks.push(new Uint8Array(p)); else if (ArrayBuffer.isView(p)) chunks.push(new Uint8Array(p.buffer, p.byteOffset, p.byteLength)); else if (p && p._bytesSync) chunks.push(p._bytesSync()); else chunks.push(H.utf8(String(p))); }
    let n = 0; for (const c of chunks) n += c.length; const out = new Uint8Array(n); let o = 0; for (const c of chunks) { out.set(c, o); o += c.length; } return out; }
  _textSync() { return this._parts.every(p => typeof p === 'string') ? this._parts.join('') : H.utf8decode(this._bytesSync()); }
  text() { return Promise.resolve(this._textSync()); } arrayBuffer() { const b = this._bytesSync(); return Promise.resolve(b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength)); }
  slice(a, b, t) { const by = this._bytesSync().slice(a, b); return new Blob([by], { type: t || this.type }); } }
G.Blob = Blob;
class File extends Blob { constructor(parts, name, opts) { super(parts, opts); this._name = String(name); this._lm = opts && opts.lastModified != null ? +opts.lastModified : Date.now(); } get name() { return this._name; } get lastModified() { return this._lm; } get webkitRelativePath() { return ''; } }
G.File = File;
const blobs = new Map(); let blobN = 0;
G.URL = class URL_ extends (H.web.URL) { static createObjectURL(b) { const u = 'blob:app://game/' + (++blobN); blobs.set(u, b); return u; } static revokeObjectURL(u) { blobs.delete(u); } };
G.__blobs = blobs;
class FileReader extends EventTarget { constructor() { super(); this.result = null; this.readyState = 0; this.error = null; }
  _done(v) { this.result = v; this.readyState = 2; setTimeout(() => { const e = new Event('load'); this.dispatchEvent(e); this.dispatchEvent(new Event('loadend')); }, 0); }
  readAsText(b) { b.text ? b.text().then(t => this._done(t)) : this._done(String(b)); }
  readAsArrayBuffer(b) { b.arrayBuffer().then(a => this._done(a)); }
  readAsDataURL(b) { b.arrayBuffer().then(a => this._done('data:' + (b.type || 'application/octet-stream') + ';base64,' + H.b64(new Uint8Array(a)))); }
  readAsBinaryString(b) { b.arrayBuffer().then(a => { let s = ''; const u = new Uint8Array(a); for (let i = 0; i < u.length; i++) s += String.fromCharCode(u[i]); this._done(s); }); }
  abort() {} }
for (const t of ['load', 'loadend', 'error', 'progress', 'abort', 'loadstart']) Object.defineProperty(FileReader.prototype, 'on' + t, { get() { return this['_on' + t] || null; }, set(f) { if (this['_on' + t]) this.removeEventListener(t, this['_on' + t]); this['_on' + t] = f; if (f) this.addEventListener(t, f); } });
G.FileReader = FileReader;
// ---- files of the game: URLs -> bytes (the page lives at app://game/play/)
G.__pwRead = url => H.readUrl(String(url));
G.fetch = (url, opts) => { url = typeof url === 'object' && url.url ? url.url : String(url);
  if (blobs.has(url)) { const b = blobs.get(url); return Promise.resolve(new H.web.Response(b._bytesSync(), { status: 200, headers: { 'content-type': b.type || '' } })); }
  if (/^data:/.test(url)) { const d = H.dataUrl(url); return Promise.resolve(new H.web.Response(d.bytes, { status: 200, headers: { 'content-type': d.type } })); }
  const local = H.localPath(url); if (local) { const bytes = H.readFile(local); return Promise.resolve(bytes ? new H.web.Response(bytes, { status: 200 }) : new H.web.Response('', { status: 404 })); }
  return H.fetch(url, opts); };
G.XMLHttpRequest = class XMLHttpRequest extends EventTarget { constructor() { super(); this.readyState = 0; this.status = 0; this.responseText = ''; this.response = null; this.responseType = ''; this._h = {}; }
  open(m, u) { this._m = m; this._u = u; this.readyState = 1; } setRequestHeader(k, v) { this._h[k] = v; } getResponseHeader() { return null; } getAllResponseHeaders() { return ''; } abort() {}
  send(body) { G.fetch(this._u, { method: this._m, headers: this._h, body }).then(async r => { this.status = r.status; if (this.responseType === 'arraybuffer') this.response = await r.arrayBuffer(); else if (this.responseType === 'json') { this.responseText = await r.text(); try { this.response = JSON.parse(this.responseText); } catch (e) { this.response = null; } } else { this.responseText = await r.text(); this.response = this.responseText; }
      this.readyState = 4; if (this.onreadystatechange) this.onreadystatechange(); this.dispatchEvent(new Event('load')); if (this.onload) this.onload(); }, e => { this.readyState = 4; if (this.onerror) this.onerror(e); this.dispatchEvent(new Event('error')); }); } };
// ---- pictures: url -> [id, w, h] (decoded natively, kept by URL)
const picCache = new Map();
G.__pwLoadImage = (url, cb) => { const k = url; const c = picCache.get(k); if (c) { if (c.r !== undefined) setTimeout(() => cb(c.r), 0); else c.wait.push(cb); return; }
  const e = { wait: [cb] }; picCache.set(k, e); const done = r => { e.r = r; for (const f of e.wait) setTimeout(() => f(r), 0); e.wait = []; };
  try {
    if (blobs.has(url)) { const b = blobs.get(url); if (b._rgba) { const id = N.imgFromRGBA(b._rgba.px, b._rgba.w, b._rgba.h); return done(id ? [id, b._rgba.w, b._rgba.h] : null); } return done(N.imgDecode(b._bytesSync())); }
    if (/^data:/.test(url)) { const d = H.dataUrl(url); if (/svg/.test(d.type)) return done(G.__pwSvgImage ? G.__pwSvgImage(H.utf8decode(d.bytes)) : null); return done(N.imgDecode(d.bytes)); }
    const local = H.localPath(url); if (local) { const by = H.readFile(local); if (!by) return done(null); if (/\.svg$/i.test(local)) return done(G.__pwSvgImage ? G.__pwSvgImage(H.utf8decode(by)) : null); return done(N.imgDecode(by)); }
    H.fetch(url).then(r => r.ok ? r.arrayBuffer() : null).then(ab => done(ab ? N.imgDecode(new Uint8Array(ab)) : null), () => done(null));
  } catch (err) { done(null); } };
G.createImageBitmap = (src, ...rest) => new Promise((res, rej) => {
  const make = (kind, id, w, h) => { const px = N.srcPixels(kind, id); if (!px) return rej(new Error('createImageBitmap')); const nid = N.imgFromRGBA(new Uint8Array(px), w, h); res({ width: w, height: h, _pwSource: () => ({ kind: 2, id: nid }), close() { N.imgFree(nid); } }); };
  if (src instanceof Blob || (src && src.arrayBuffer)) { (src._bytesSync ? Promise.resolve(src._bytesSync()) : src.arrayBuffer().then(a => new Uint8Array(a))).then(b => { const r = N.imgDecode(b); if (!r) return rej(new Error('decode')); res({ width: r[1], height: r[2], _pwSource: () => ({ kind: 2, id: r[0] }), close() {} }); }); return; }
  if (src && src.data && src.width) { const id = N.imgFromRGBA(src.data, src.width, src.height); return res({ width: src.width, height: src.height, _pwSource: () => ({ kind: 2, id }), close() {} }); }
  const s = src && src._pwSource ? src._pwSource() : null; if (!s) return rej(new Error('createImageBitmap: source')); make(s.kind, s.id, src.naturalWidth || src.width, src.naturalHeight || src.height); });
G.ImageBitmap = function ImageBitmap() {};
// ---- storage (saved in the player's folder)
class Storage { constructor(name, persist) { Object.defineProperty(this, '_m', { value: new Map(), enumerable: false }); Object.defineProperty(this, '_name', { value: name }); Object.defineProperty(this, '_p', { value: persist });
    if (persist) { const d = H.storageLoad(name); if (d) for (const k of Object.keys(d)) this._m.set(k, String(d[k])); } }
  _save() { if (this._p) H.storageSave(this._name, this._m); }
  getItem(k) { k = String(k); return this._m.has(k) ? this._m.get(k) : null; } setItem(k, v) { this._m.set(String(k), String(v)); this._save(); } removeItem(k) { if (this._m.delete(String(k))) this._save(); }
  clear() { this._m.clear(); this._save(); } key(i) { return [...this._m.keys()][i] ?? null; } get length() { return this._m.size; } }
const storageProxy = s => new Proxy(s, { get(t, k) { if (k in t || typeof k === 'symbol') { const v = t[k]; return typeof v === 'function' ? v.bind(t) : v; } return t.getItem(k) ?? undefined; },
  set(t, k, v) { if (k in t) return false; t.setItem(k, v); return true; }, deleteProperty(t, k) { t.removeItem(k); return true; }, ownKeys(t) { return [...t._m.keys()]; }, has(t, k) { return k in t || t._m.has(String(k)); },
  getOwnPropertyDescriptor(t, k) { return t._m.has(String(k)) ? { value: t._m.get(String(k)), enumerable: true, configurable: true, writable: true } : undefined; } });
G.Storage = Storage; G.localStorage = storageProxy(new Storage('localStorage', true)); G.sessionStorage = storageProxy(new Storage('sessionStorage', false));
// ---- navigator, screen, location
let padsCache = null, padsFrame = -1;
G.navigator = { userAgent: 'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36 PremiumEngine/' + H.version, appVersion: '5.0', platform: 'Win32', vendor: 'Premium Engine',
  // there for WebRTC libraries (PeerJS / webrtc-adapter) to see a Chromium they support; there is no camera or microphone
  webkitGetUserMedia(c, ok, err) { setTimeout(() => { if (err) err({ name: 'NotSupportedError', message: 'no media devices' }); }, 0); },
  language: 'ar', languages: ['ar', 'en'], hardwareConcurrency: H.cpus, deviceMemory: 8, maxTouchPoints: 0, onLine: true, cookieEnabled: true, doNotTrack: null, pdfViewerEnabled: false, webdriver: false,
  getGamepads() { if (padsFrame !== frameNo) { padsFrame = frameNo; const list = JSON.parse(N.pads()); padsCache = [null, null, null, null]; list.forEach((p, i) => { if (i < 4) padsCache[i] = { id: p.id, index: i, connected: true, mapping: 'standard', timestamp: performance.now(), axes: p.axes, buttons: p.buttons.map(v => ({ pressed: v > .5, touched: v > 0, value: v })), vibrationActuator: { playEffect: (t, o) => { N.rumble(p.index, o.weakMagnitude || 0, o.strongMagnitude || 0, o.duration || 200); return Promise.resolve('complete'); }, reset() {} } }; }); } return padsCache; },
  clipboard: { writeText: t => { N.clipboard(String(t)); return Promise.resolve(); }, readText: () => Promise.resolve(N.clipboard(null)), write: () => Promise.resolve(), read: () => Promise.resolve([]) },
  vibrate: () => true, share: undefined, canShare: () => false, sendBeacon: () => true, getBattery: () => Promise.resolve({ charging: true, level: 1, addEventListener() {} }),
  permissions: { query: () => Promise.resolve({ state: 'granted', addEventListener() {} }) }, storage: { persist: () => Promise.resolve(true), estimate: () => Promise.resolve({ quota: 1e10, usage: 0 }) },
  wakeLock: { request: () => Promise.resolve({ release: () => Promise.resolve(), addEventListener() {} }) }, mediaDevices: { getUserMedia: () => Promise.reject(new DOMException('No microphone', 'NotAllowedError')), enumerateDevices: () => Promise.resolve([]), addEventListener() {} },
  userActivation: { isActive: true, hasBeenActive: true }, connection: { effectiveType: '4g', saveData: false, addEventListener() {} }, serviceWorker: undefined, keyboard: { lock: () => Promise.resolve(), unlock() {}, getLayoutMap: () => Promise.resolve(new Map()) },
  locks: { request: (n, o, f) => Promise.resolve((f || o)()) }, scheduling: { isInputPending: () => false }, mediaSession: { setActionHandler() {}, metadata: null }, audioSession: { type: 'auto' }, xr: undefined };
G.screen = { get width() { return H.screenSize()[0]; }, get height() { return H.screenSize()[1]; }, get availWidth() { return H.screenSize()[0]; }, get availHeight() { return H.screenSize()[1]; }, colorDepth: 24, pixelDepth: 24,
  orientation: { type: 'landscape-primary', angle: 0, lock: () => Promise.resolve(), unlock() {}, addEventListener() {} } };
const loc = new H.web.URL(H.pageUrl);
G.location = { get href() { return loc.href; }, set href(v) { H.navigate(String(v)); }, get protocol() { return 'https:'; }, get host() { return loc.host; }, get hostname() { return loc.hostname; }, get port() { return ''; }, get pathname() { return loc.pathname; }, get search() { return loc.search; }, get hash() { return loc.hash; }, set hash(v) { loc.hash = v; },
  get origin() { return 'https://' + loc.host; }, reload() { H.reload(); }, assign(v) { H.navigate(String(v)); }, replace(v) { H.navigate(String(v)); }, toString() { return loc.href; }, ancestorOrigins: [] };
G.history = { length: 1, state: null, pushState(s) { this.state = s; }, replaceState(s) { this.state = s; }, back() {}, forward() {}, go() {}, scrollRestoration: 'auto' };
G.origin = 'https://' + loc.host; G.isSecureContext = true; G.crossOriginIsolated = false;
G.devicePixelRatio = 1; G.innerWidth = 1280; G.innerHeight = 720; G.outerWidth = 1280; G.outerHeight = 720; G.scrollX = 0; G.scrollY = 0; G.pageXOffset = 0; G.pageYOffset = 0; G.screenX = 0; G.screenY = 0; G.screenLeft = 0; G.screenTop = 0;
G.scrollTo = G.scroll = G.scrollBy = () => {}; G.focus = () => {}; G.blur = () => {}; G.print = () => {}; G.stop = () => {}; G.moveTo = G.resizeTo = () => {}; G.close = () => H.quit();
G.open = (u) => { if (u && /^https?:/.test(u)) N.openUrl(String(u)); return null; };
G.visualViewport = { get width() { return G.innerWidth; }, get height() { return G.innerHeight; }, scale: 1, offsetTop: 0, offsetLeft: 0, pageTop: 0, pageLeft: 0, addEventListener() {}, removeEventListener() {} };
G.getSelection = () => ({ toString: () => '', removeAllRanges() {}, addRange() {}, rangeCount: 0, getRangeAt() { return null; }, collapse() {}, selectAllChildren() {}, empty() {} });
G.alert = m => H.dialog('alert', String(m ?? '')); G.confirm = m => H.dialog('confirm', String(m ?? '')) === true; G.prompt = (m, d) => H.dialog('prompt', String(m ?? ''), d === undefined ? '' : String(d));
G.reportError = e => G.__dom.reportError(e);
// matchMedia: a query list that follows the window
const mqls = new Set();
G.matchMedia = q => { const m = { media: String(q), get matches() { return G.__css.mediaOk(String(q).replace(/^\s*\(|\)\s*$/g, s => s).trim()); }, onchange: null, _last: null,
  addEventListener(t, f) { (this._f || (this._f = [])).push(f); mqls.add(this); this._last = this.matches; }, removeEventListener(t, f) { if (this._f) this._f = this._f.filter(x => x !== f); }, addListener(f) { this.addEventListener('change', f); }, removeListener(f) { this.removeEventListener('change', f); }, dispatchEvent() { return true; } }; return m; };
function mediaChanged() { for (const m of mqls) { const now = m.matches; if (now !== m._last) { m._last = now; const e = { type: 'change', matches: now, media: m.media }; for (const f of m._f || []) try { f(e); } catch (er) { G.__dom.reportError(er); } if (m.onchange) m.onchange(e); } } }
// observers
const mutObs = []; G.__mutObs = mutObs; G.__mutObsNote = rec => { for (const o of mutObs) { if (o._t && (o._t === rec.target || (o._o.subtree && o._t.contains(rec.target)))) { if (rec.type === 'attributes' && !o._o.attributes && !o._o.attributeFilter) continue; if (o._o.attributeFilter && !o._o.attributeFilter.includes(rec.attributeName)) continue; o._q.push(rec); if (!o._sched) { o._sched = true; queueMicrotask(() => { o._sched = false; const q = o._q; o._q = []; if (q.length) o._f(q, o); }); } } } };
G.MutationObserver = class MutationObserver { constructor(f) { this._f = f; this._q = []; } observe(t, o) { this._t = t; this._o = o || {}; if (!mutObs.includes(this)) mutObs.push(this); } disconnect() { const i = mutObs.indexOf(this); if (i >= 0) mutObs.splice(i, 1); } takeRecords() { const q = this._q; this._q = []; return q; } };
const resizeObs = new Set();
G.ResizeObserver = class ResizeObserver { constructor(f) { this._f = f; this._els = new Map(); } observe(el) { this._els.set(el, null); resizeObs.add(this); } unobserve(el) { this._els.delete(el); } disconnect() { this._els.clear(); resizeObs.delete(this); } };
function checkResizeObservers() { for (const o of resizeObs) { const ents = []; for (const [el, last] of o._els) { const b = el._box; const w = b && b.on ? b.w - b.hx : 0, h = b && b.on ? b.h - b.hy : 0; const k = w + 'x' + h; if (k !== last) { o._els.set(el, k); ents.push({ target: el, contentRect: new DOMRect(0, 0, w, h), borderBoxSize: [{ inlineSize: b ? b.w : 0, blockSize: b ? b.h : 0 }], contentBoxSize: [{ inlineSize: w, blockSize: h }] }); } } if (ents.length) try { o._f(ents, o); } catch (e) { G.__dom.reportError(e); } } }
G.IntersectionObserver = class IntersectionObserver { constructor(f) { this._f = f; } observe(el) { setTimeout(() => this._f([{ target: el, isIntersecting: true, intersectionRatio: 1, boundingClientRect: el.getBoundingClientRect() }], this), 0); } unobserve() {} disconnect() {} };
G.PerformanceObserver = class { observe() {} disconnect() {} }; G.CSS = { supports: () => true, escape: s => String(s).replace(/[^\w-]/g, c => '\\' + c), px: v => v + 'px' };
G.customElements = { define() {}, get() { return undefined; }, whenDefined: () => Promise.resolve() };
G.speechSynthesis = { speak() {}, cancel() {}, getVoices: () => [], speaking: false, addEventListener() {} }; G.SpeechSynthesisUtterance = function () {};
G.Notification = class { static requestPermission() { return Promise.resolve('denied'); } }; G.Notification.permission = 'denied';
// ---- fonts
class FontFace { constructor(family, src, desc) { this.family = String(family).replace(/["']/g, ''); this._src = src; this.weight = (desc && desc.weight) || '400'; this.style = (desc && desc.style) || 'normal'; this.status = 'unloaded'; this.loaded = Promise.resolve(this); }
  load() { try { const s = this._src; if (typeof s === 'string') { const m = /url\(\s*['"]?([^'")]+)/.exec(s); if (m) { const b = H.readUrl(m[1]); if (b) N.fontLoad(this.family, parseInt(this.weight) || 400, this.style === 'italic', b); } } else if (s) N.fontLoad(this.family, parseInt(this.weight) || 400, this.style === 'italic', new Uint8Array(s.buffer || s)); this.status = 'loaded'; } catch (e) { this.status = 'error'; } G.__layout && G.__layout.clearMeasure(); return Promise.resolve(this); } }
G.FontFace = FontFace;
G.__pwFonts = { ready: Promise.resolve(), status: 'loaded', add(f) { f.load(); return this; }, delete() {}, clear() {}, load: (spec) => Promise.resolve([]), check: () => true, forEach() {}, addEventListener() {}, removeEventListener() {}, onloadingdone: null, [Symbol.iterator]: function* () {} };
G.__pwFonts.ready = Promise.resolve(G.__pwFonts);

// ---------------------------------------------------------------- workers
class Worker extends EventTarget {
  constructor(url, opts) { super(); url = String(url); let src;
    if (blobs.has(url)) src = blobs.get(url)._textSync(); else if (/^data:/.test(url)) src = H.utf8decode(H.dataUrl(url).bytes); else { const b = H.readUrl(url); src = b ? H.utf8decode(b) : ''; }
    this._w = H.worker(src, d => { const e = new MessageEvent('message', { data: adopt(d) }); this.dispatchEvent(e); }, err => { const e = new ErrorEvent('error', { message: String(err && err.message || err), error: err }); this.dispatchEvent(e); }); }
  postMessage(d, tr) { this._w.post(d, tr && !Array.isArray(tr) ? tr.transfer : tr); } terminate() { this._w.terminate(); } }
for (const t of ['message', 'error', 'messageerror']) Object.defineProperty(Worker.prototype, 'on' + t, { get() { return this['_on' + t] || null; }, set(f) { if (this['_on' + t]) this.removeEventListener(t, this['_on' + t]); this['_on' + t] = f; if (f) this.addEventListener(t, f); } });
G.Worker = Worker; G.SharedWorker = undefined;
// ---- IndexedDB: object stores kept in files (the game's map tiles)
G.indexedDB = H.indexedDB(adopt);
G.IDBKeyRange = { only: v => ({ only: v }), bound: (a, b) => ({ lower: a, upper: b }), lowerBound: a => ({ lower: a }), upperBound: b => ({ upper: b }) };

// ---------------------------------------------------------------- input: browser events from the window's
let frameNo = 0; const doc = () => G.document; const sel = () => G.__sel.st;
let mouseX = -1, mouseY = -1, buttons = 0, downTarget = [null, null, null], lastClick = { t: 0, el: null, n: 0 }, hoverEl = null, dragRange = null;
const plock = { want: null };
G.__pwPointerLock = el => { const r = N.pointerLock(true); if (r) { doc()._plEl = el; plock.locked = true; setTimeout(() => doc().dispatchEvent(new Event('pointerlockchange', { bubbles: true })), 0); return Promise.resolve(); }
  setTimeout(() => doc().dispatchEvent(new Event('pointerlockerror', { bubbles: true })), 0); return Promise.reject(new DOMException('pointer lock', 'NotSupportedError')); };
G.__pwPointerUnlock = () => { if (!doc()._plEl) return; N.pointerLock(false); doc()._plEl = null; plock.locked = false; setTimeout(() => doc().dispatchEvent(new Event('pointerlockchange', { bubbles: true })), 0); };
const mods = e => ({ shiftKey: !!e.shift, ctrlKey: !!e.ctrl, altKey: !!e.alt, metaKey: !!e.meta });
function isEditable(el) { return el && ((el.localName === 'input' && !/^(checkbox|radio|range|button|submit|reset|color|file|hidden|image)$/.test(el.type)) || el.localName === 'textarea') && !el.disabled && !el.readOnly; }
function focusable(el) { for (let n = el; n && n.nodeType === 1; n = n.parentNode) { if (/^(input|select|textarea|button|a)$/.test(n.localName) && !n.disabled) return n; if (n.hasAttribute('tabindex') && +n.getAttribute('tabindex') >= 0) return n; if (n.hasAttribute('tabindex')) return n; } return null; }
function setHover(el) { if (el === hoverEl) return; const old = hoverEl; hoverEl = el;
  const chain = n => { const a = []; for (let x = n; x && x.nodeType === 1; x = x.parentNode) a.push(x); return a; }; const oa = chain(old), na = chain(el); const common = oa.find(x => na.includes(x));
  const opts = (rel) => Object.assign({ bubbles: true, cancelable: true, clientX: mouseX, clientY: mouseY, view: G, relatedTarget: rel, buttons }, {});
  if (old && old.isConnected) { old.dispatchEvent(new PointerEvent('pointerout', opts(el))); old.dispatchEvent(new MouseEvent('mouseout', opts(el))); for (const x of oa) { if (x === common) break; x.dispatchEvent(new PointerEvent('pointerleave', Object.assign(opts(el), { bubbles: false }))); x.dispatchEvent(new MouseEvent('mouseleave', Object.assign(opts(el), { bubbles: false }))); } }
  if (el) { el.dispatchEvent(new PointerEvent('pointerover', opts(old))); el.dispatchEvent(new MouseEvent('mouseover', opts(old))); const enter = []; for (const x of na) { if (x === common) break; enter.push(x); } for (const x of enter.reverse()) { x.dispatchEvent(new PointerEvent('pointerenter', Object.assign(opts(old), { bubbles: false }))); x.dispatchEvent(new MouseEvent('mouseenter', Object.assign(opts(old), { bubbles: false }))); } }
  sel().hover = el; G.__css.markDirty(common || doc().documentElement, 'hover'); if (old) G.__css.markDirty(old, 'hover'); if (el) G.__css.markDirty(el, 'hover');
  N.cursor(cursorOf(el)); }
function cursorOf(el) { for (let n = el; n && n.nodeType === 1; n = n.parentNode) { const c = n._cs && n._cs.cursor; if (c && c !== 'auto') { const k = String(c).split(',').pop().trim(); return k; } if (n.localName === 'a' && n.hasAttribute('href')) return 'pointer'; if (isEditable(n)) return 'text'; } return 'default'; }
function mouseInit(e, extra) { return Object.assign({ bubbles: true, cancelable: true, composed: true, view: G, clientX: mouseX, clientY: mouseY, screenX: mouseX, screenY: mouseY, button: 0, buttons, detail: 0 }, mods(e), extra || {}); }
function hitAt(x, y) { G.__pwLayoutNow(); if (G.__pwOverlayHit && G.__pwOverlayHit(x, y)) return null; return G.__pwHit(x, y); }
function handle(ev) {
  const d = doc(); switch (ev.t) {
    case 'keydown': case 'keyup': {
      if (ev.code === 'F11') { if (ev.t === 'keydown' && !ev.repeat) N.fullscreen(!N.fullscreen()); return; }   // like the game's Windows app: F11 full screen (the page doesn't see it)
      if (ev.t === 'keydown' && ev.code === 'Escape' && d._plEl) { G.__pwPointerUnlock(); return; }   // like a browser: Escape frees the mouse
      if (G.__pwOverlayKey && G.__pwOverlayKey(ev)) return;
      const target = d._focus && d._focus.isConnected ? d._focus : d.body || d.documentElement;
      const k = new KeyboardEvent(ev.t, Object.assign({ bubbles: true, cancelable: true, key: ev.key, code: ev.code, repeat: ev.repeat }, mods(ev))); k.isTrusted = true;
      const ok = target.dispatchEvent(k);
      if (ev.t === 'keydown' && ok) keyDefault(target, ev);
      if (ev.t === 'keyup' && ok && (ev.code === 'Space') && target.localName === 'button') target.click();
      return; }
    case 'text': { const t = d._focus; if (isEditable(t)) { if (t.localName === 'input' && t.type === 'number' && !/^[-\d.eE]+$/.test(ev.s)) return; insertText(t, ev.s); } return; }
    case 'mousemove': {
      if (d._plEl) { const m = new MouseEvent('mousemove', mouseInit(ev, { movementX: ev.dx, movementY: ev.dy })); m.isTrusted = true; d._plEl.dispatchEvent(m); const p = new PointerEvent('pointermove', mouseInit(ev, { movementX: ev.dx, movementY: ev.dy, pointerType: 'mouse' })); d._plEl.dispatchEvent(p); return; }
      mouseX = ev.x; mouseY = ev.y; if (G.__pwOverlayMove && G.__pwOverlayMove(ev.x, ev.y)) return;
      if (dragRange) { rangeSet(dragRange, ev.x); }
      const t = G.__pwCapture && G.__pwCapture.isConnected ? G.__pwCapture : hitAt(ev.x, ev.y); setHover(G.__pwCapture ? hitAt(ev.x, ev.y) : t); if (!t) return;
      const p = new PointerEvent('pointermove', mouseInit(ev, { movementX: ev.dx, movementY: ev.dy, pointerType: 'mouse' })); p.isTrusted = true; const ok = t.dispatchEvent(p);
      if (ok) { const m = new MouseEvent('mousemove', mouseInit(ev, { movementX: ev.dx, movementY: ev.dy })); m.isTrusted = true; t.dispatchEvent(m); } return; }
    case 'mousedown': case 'mouseup': {
      const down = ev.t === 'mousedown'; const bbit = ev.b === 0 ? 1 : ev.b === 2 ? 2 : ev.b === 1 ? 4 : 8; if (down) buttons |= bbit; else buttons &= ~bbit;
      if (!d._plEl) { mouseX = ev.x; mouseY = ev.y; }
      if (!d._plEl && G.__pwOverlayClick && G.__pwOverlayClick(ev, down)) return;
      let t = d._plEl ? d._plEl : (G.__pwCapture && G.__pwCapture.isConnected ? G.__pwCapture : hitAt(mouseX, mouseY)); if (!t) return;
      const pe = new PointerEvent(down ? 'pointerdown' : 'pointerup', mouseInit(ev, { button: ev.b, pointerType: 'mouse', pointerId: 1, isPrimary: true })); pe.isTrusted = true; const pok = t.dispatchEvent(pe);
      if (!down && G.__pwCapture) { const c = G.__pwCapture; G.__pwCapture = null; c.dispatchEvent(new PointerEvent('lostpointercapture', { pointerId: 1 })); t = d._plEl || hitAt(mouseX, mouseY) || t; }
      let mok = true; if (pok) { const me = new MouseEvent(down ? 'mousedown' : 'mouseup', mouseInit(ev, { button: ev.b, detail: ev.clicks })); me.isTrusted = true; mok = t.dispatchEvent(me); }
      if (down) { downTarget[ev.b] = t; if (ev.b === 0 && !d._plEl) { sel().active = t; G.__css.markDirty(t, 'active');
          if (mok && pok) { const f = focusable(t); if (f !== d._focus) d._setFocus(f); if (f && f.localName === 'input' && f.type === 'range') { dragRange = f; rangeSet(f, mouseX); } if (f && f.localName === 'select' && G.__pwOpenSelect) G.__pwOpenSelect(f); if (f && f.localName === 'input' && f.type === 'color' && G.__pwOpenColor) G.__pwOpenColor(f); if (isEditable(f)) caretAt(f, mouseX); } }
        if (ev.b === 2) { const cm = new MouseEvent('contextmenu', mouseInit(ev, { button: 2 })); cm.isTrusted = true; t.dispatchEvent(cm); } return; }
      // up: click on the common element of down and up
      if (ev.b === 0) { if (sel().active) G.__css.markDirty(sel().active, 'active'); sel().active = null; if (dragRange) { const r = dragRange; dragRange = null; r.dispatchEvent(new Event('change', { bubbles: true })); } }
      const dt = downTarget[ev.b]; downTarget[ev.b] = null; if (!dt) return; let c = t; while (c && !c.contains(dt)) c = c.parentNode; if (!c || c.nodeType !== 1) return;
      if (ev.b === 0) { const now = performance.now(); const n = lastClick.el === c && now - lastClick.t < 500 ? lastClick.n + 1 : 1; lastClick = { t: now, el: c, n };
        const ce = new PointerEvent('click', mouseInit(ev, { button: 0, detail: n, pointerType: 'mouse' })); ce.isTrusted = true; const ok = c.dispatchEvent(ce); if (ok) activate(c, ce);
        if (n === 2) { const db = new MouseEvent('dblclick', mouseInit(ev, { button: 0, detail: 2 })); db.isTrusted = true; c.dispatchEvent(db); } }
      else { const ae = new PointerEvent('auxclick', mouseInit(ev, { button: ev.b })); ae.isTrusted = true; c.dispatchEvent(ae); }
      return; }
    case 'wheel': {
      if (G.__pwOverlayWheel && G.__pwOverlayWheel(ev)) return;
      const t = d._plEl || hitAt(mouseX >= 0 ? mouseX : ev.x, mouseY >= 0 ? mouseY : ev.y); if (!t) return;
      const we = new WheelEvent('wheel', mouseInit(ev, { deltaX: ev.dx, deltaY: ev.dy, deltaMode: 0 })); we.isTrusted = true; const ok = t.dispatchEvent(we);
      if (ok && !d._plEl) { for (let n = t; n && n.nodeType === 1; n = n.parentNode) { const cs = n._cs, b = n._box; if (!cs || !b) continue; if ((cs.overflowY === 'auto' || cs.overflowY === 'scroll') && (b.ch || 0) > b.h - b.bt - b.bb + 1 && ev.dy) { const before = n.scrollTop; n.scrollTop = before + ev.dy; if (n.scrollTop !== before) break; }
          if ((cs.overflowX === 'auto' || cs.overflowX === 'scroll') && (b.cw || 0) > b.w - b.bl - b.br + 1 && (ev.dx || ev.shift && ev.dy)) { const before = n.scrollLeft; n.scrollLeft = before + (ev.dx || ev.dy) * (cs.direction === 'rtl' ? -1 : 1); if (n.scrollLeft !== before) break; } } }
      return; }
    case 'resize': resize(); return;
    case 'blur': G.__pwHidden = false; G.dispatchEvent(new FocusEvent('blur')); if (d._plEl) { N.pointerLock(false); d._plEl = null; d.dispatchEvent(new Event('pointerlockchange', { bubbles: true })); } buttons = 0; return;
    case 'focus': G.dispatchEvent(new FocusEvent('focus')); return;
    case 'mouseleave': setHover(null); return;
    case 'padconnect': case 'paddisconnect': { padsFrame = -1; const pads = G.navigator.getGamepads(); const e = new GamepadEvent(ev.t === 'padconnect' ? 'gamepadconnected' : 'gamepaddisconnected', { gamepad: pads.find(Boolean) || null }); G.dispatchEvent(e); return; }
    case 'quit': H.quitPage(); return;
  } }
function activate(el, e) {
  if (G.__pwActivate) G.__pwActivate(el, e); }
G.__pwActivate = (el, e) => {
  for (let n = el; n && n.nodeType === 1; n = n.parentNode) {
    if (n.localName === 'input' && !n.disabled) { if (n.type === 'checkbox') { n.checked = !n.checked; n.dispatchEvent(new Event('input', { bubbles: true })); n.dispatchEvent(new Event('change', { bubbles: true })); } else if (n.type === 'radio' && !n.checked) { n.checked = true; n.dispatchEvent(new Event('input', { bubbles: true })); n.dispatchEvent(new Event('change', { bubbles: true })); } else if (n.type === 'file' && G.__pwOpenFile) G.__pwOpenFile(n); return; }
    if (n.localName === 'label') { const c = n.control; if (c && c !== el && !c.contains(el)) { c.click(); if (isEditable(c)) doc()._setFocus(c); } return; }
    if (n.localName === 'summary' && n.parentNode && n.parentNode.localName === 'details') { n.parentNode.open = !n.parentNode.open; return; }
    if (n.localName === 'a' && n.hasAttribute('href')) { const href = n.getAttribute('href'); if (n.hasAttribute('download')) { H.download(href, n.getAttribute('download')); return; } if (/^https?:/.test(href)) N.openUrl(href); return; }
    if (n.localName === 'button' && n.type === 'submit' && n.form) { n.form.dispatchEvent(new Event('submit', { bubbles: true, cancelable: true })); return; } } };
// text editing in inputs
function insertText(t, s) { if (t.localName === 'input' && t.maxLength > 0 && t.value.length >= t.maxLength) return; const v = t.value; const a = Math.min(t.selectionStart ?? v.length, v.length), b = Math.min(t.selectionEnd ?? v.length, v.length);
  const be = new InputEvent('beforeinput', { bubbles: true, cancelable: true, data: s, inputType: 'insertText' }); if (!t.dispatchEvent(be)) return;
  const nv = v.slice(0, a) + s + v.slice(b); t._value = nv; t.selectionStart = t.selectionEnd = a + s.length; G.__css.markDirty(t, 'value'); t._edited = true;
  t.dispatchEvent(new InputEvent('input', { bubbles: true, data: s, inputType: 'insertText' })); }
function keyDefault(t, ev) {
  if (isEditable(t)) { const v = t.value; let a = t.selectionStart ?? v.length, b = t.selectionEnd ?? v.length; const set = (nv, c) => { t._value = nv; t.selectionStart = t.selectionEnd = c; G.__css.markDirty(t, 'value'); t._edited = true; t.dispatchEvent(new InputEvent('input', { bubbles: true, inputType: 'deleteContentBackward' })); };
    switch (ev.code) { case 'Backspace': if (a !== b) set(v.slice(0, a) + v.slice(b), a); else if (a > 0) { const n = ev.ctrl ? a - (/\S*\s*$/.exec(v.slice(0, a))[0].length || 1) : a - 1; set(v.slice(0, n) + v.slice(a), n); } return;
      case 'Delete': if (a !== b) set(v.slice(0, a) + v.slice(b), a); else if (a < v.length) set(v.slice(0, a) + v.slice(a + 1), a); return;
      case 'ArrowLeft': case 'ArrowRight': { const rtl = (t._cs && t._cs.direction === 'rtl') || G.__layout.RTL_RE.test(v); const back = (ev.code === 'ArrowLeft') !== rtl; const c = back ? Math.max(0, a - 1) : Math.min(v.length, b + 1); t.selectionStart = t.selectionEnd = c; G.__pwPaintDirty = true; return; }
      case 'Home': t.selectionStart = t.selectionEnd = 0; return; case 'End': t.selectionStart = t.selectionEnd = v.length; return;
      case 'KeyA': if (ev.ctrl) { t.selectionStart = 0; t.selectionEnd = v.length; } return;
      case 'KeyV': if (ev.ctrl) { const c = N.clipboard(null); if (c) insertText(t, t.localName === 'input' ? c.replace(/[\r\n]+/g, ' ') : c); } return;
      case 'KeyC': case 'KeyX': if (ev.ctrl && a !== b) { N.clipboard(v.slice(a, b)); if (ev.code === 'KeyX') set(v.slice(0, a) + v.slice(b), a); } return;
      case 'Enter': case 'NumpadEnter': if (t.localName === 'textarea') insertText(t, '\n'); else { if (t._edited) { t._edited = false; t.dispatchEvent(new Event('change', { bubbles: true })); } if (t.form) t.form.dispatchEvent(new Event('submit', { bubbles: true, cancelable: true })); } return;
      case 'ArrowUp': case 'ArrowDown': if (t.type === 'number') { const st = +t.step || 1; t.value = String((+t.value || 0) + (ev.code === 'ArrowUp' ? st : -st)); t.dispatchEvent(new Event('input', { bubbles: true })); t.dispatchEvent(new Event('change', { bubbles: true })); } return; } }
  if (t.localName === 'input' && t.type === 'range' && /^Arrow/.test(ev.code)) { const st = t.step === 'any' ? 1 : +t.step || 1; t.value = String(+t.value + (/Right|Up/.test(ev.code) ? st : -st)); t.dispatchEvent(new Event('input', { bubbles: true })); t.dispatchEvent(new Event('change', { bubbles: true })); return; }
  if ((ev.code === 'Enter' || ev.code === 'NumpadEnter') && (t.localName === 'button' || (t.localName === 'a' && t.hasAttribute('href')))) { t.click(); return; }
  if (ev.code === 'Tab') { const all = doc().querySelectorAll('input,select,textarea,button,a[href],[tabindex]').filter(e => !e.disabled && e.tabIndex >= 0 && e._box && e._box.on && e._cs && e._cs.visibility !== 'hidden'); if (!all.length) return; let i = all.indexOf(doc()._focus); i = ev.shift ? (i <= 0 ? all.length - 1 : i - 1) : (i + 1) % all.length; sel().focusVisible = true; doc()._setFocus(all[i]); } }
function caretAt(t, x) { const b = t._box; if (!b) return; const v = t.value; const cs = t._cs; const x0 = b.px + b.bl + b.pl; let best = v.length, bd = 1e9; for (let i = 0; i <= v.length; i++) { const w = G.__layout.measure(cs, v.slice(0, i), false); const d = Math.abs(x0 + w - x); if (d < bd) { bd = d; best = i; } } t.selectionStart = t.selectionEnd = best; }
function rangeSet(r, x) { const b = r._box; if (!b) return; const th = Math.min(16, b.h - b.hy); const x0 = b.px + b.bl + b.pl + th / 2, x1 = b.px + b.w - b.br - b.pr - th / 2; let f = (x - x0) / Math.max(1, x1 - x0); f = Math.max(0, Math.min(1, f)); if (r._cs && r._cs.direction === 'rtl') f = 1 - f;
  const mn = r.hasAttribute('min') ? +r.min : 0, mx = r.hasAttribute('max') ? +r.max : 100; const old = r.value; r.value = String(mn + (mx - mn) * f); if (r.value !== old) r.dispatchEvent(new Event('input', { bubbles: true })); }
// the window's size
function resize() { const s = N.size(); const w = s[0] || 1280, h = s[1] || 720; const dpr = s[2] && s[0] ? s[2] / s[0] : 1; if (w === G.innerWidth && h === G.innerHeight && dpr === G.devicePixelRatio) return; G.devicePixelRatio = dpr; G.innerWidth = G.outerWidth = w; G.innerHeight = G.outerHeight = h;
  G.__css.setAllDirty(); G.__pwLayoutDirty = true; mediaChanged(); G.dispatchEvent(new UIEvent('resize')); }
G.__pwResize = resize;

// ---------------------------------------------------------------- the frame
// layout to redo: the whole page (__pwLayoutDirty = true), or only where elements changed (__pwLayoutAt(el))
let layFull = true, layAny = true; const layEls = new Set();
Object.defineProperty(G, '__pwLayoutDirty', { configurable: true, get() { return layAny; }, set(v) { if (v) { layFull = true; layAny = true; } else { layFull = layAny = false; layEls.clear(); } } });
G.__pwLayoutAt = el => { if (!el) { layFull = true; layAny = true; return; } layEls.add(el); layAny = true; };
G.__pwPaintDirty = true;
// the game's frame rate (Premium Engine): 30, 60, 120, 360 … or 0 = as many as the computer makes. Up to the screen's own
// rate frames wait for the screen (no tearing); above it they don't
G.premiumEngine = Object.assign(G.premiumEngine || {}, {
  setFrameRate(n) { n = +n || 0; const hz = N.refreshRate ? N.refreshRate() : 60; N.vsync(n > 0 && n <= hz); G.__pwFrameMs = n > 0 ? 1000 / n : 0; if (N.waitFrame) N.waitFrame(0); return n; },
  refreshRate() { return N.refreshRate ? N.refreshRate() : 60; },
  // the microphone for voice chat: open(rate) -> true when it started; read() -> Int16Array of what came in since the last read
  mic: N.micOpen ? { open(rate) { return !!N.micOpen(+rate || 16000); }, read() { const b = N.micRead(); return b ? new G.Int16Array(b) : null; }, close() { N.micClose(); } } : null });
let styling = false;
G.__pwStyleNow = () => { if (styling) return; styling = true; try { G.__css.styleAll(performance.now()); } finally { styling = false; } };
G.__pwLayoutNow = () => { G.__pwStyleNow(); if (layAny) { const full = layFull || !G.__layout.relayout(layEls); G.__pwLayoutDirty = false; if (full) G.__layout.layoutPage(); G.__pwPaintDirty = false; G.__pwMatrixDirty = false; } else if (G.__pwPaintDirty || G.__pwMatrixDirty) { G.__pwPaintDirty = false; G.__pwMatrixDirty = false; const r = G.__layout.root; if (r) G.__layout.matrices(r, null, null); } };
let lastTitle = '';
G.__pwDirty = (n, what) => G.__css.markDirty(n, what);
let lastT = 0, caretT = 0;
G.__pwFrame = () => {
  frameNo++;
  let evs; try { evs = JSON.parse(N.poll()); } catch (e) { evs = []; }
  for (const e of evs) { try { handle(e); } catch (err) { G.__dom.reportError(err); } }
  if (G.__pwAudioTick) try { G.__pwAudioTick(); } catch (err) { G.__dom.reportError(err); }
  const now = performance.now(); G.__pwFrameT = now; const T = G.__pwProf; const t0 = now;
  // animation frames
  if (rafs.size) { const list = rafs; rafs = new Map(); for (const f of list.values()) { try { f(now); } catch (err) { G.__dom.reportError(err); } } }
  const t1 = performance.now();
  // CSS animations move every frame; the caret blinks
  if (G.__css.animating()) G.__css.setAllDirty && 0;
  caretT = Math.floor(now / 530) % 2; G.__pwCaretOn = caretT === 0;
  { const t = G.document.title; if (t && t !== lastTitle) { lastTitle = t; N.title(t); } }   // the window's title follows the page's
  try { G.__pwStyleNow(); } catch (err) { G.__dom.reportError(err); } const t2 = performance.now();
  try { G.__pwLayoutNow(); checkResizeObservers(); } catch (err) { G.__dom.reportError(err); } const t3 = performance.now();
  try { G.__paint.paintPage(); } catch (err) { G.__dom.reportError(err); } const t4 = performance.now();
  N.present(); const t5 = performance.now();
  if (T) { T.n++; T.raf += t1 - t0; T.style += t2 - t1; T.layout += t3 - t2; T.paint += t4 - t3; T.present += t5 - t4; if (T.n % 60 === 0) { G.console.log('[prof] ' + ['raf', 'style', 'layout', 'paint', 'present'].map(k => k + ' ' + (T[k] / 60).toFixed(1)).join(' | ')); G.console.log('[prof] native paint ' + ((G.__pwPaintNative || 0) / 60).toFixed(1) + ' | us/60f ' + (N.profTake ? N.profTake() : '')); G.__pwPaintNative = 0; for (const k of ['raf', 'style', 'layout', 'paint', 'present']) T[k] = 0; } }
};
G.__pwHandle = handle; G.__pwProf = H.prof ? { n: 0, raf: 0, style: 0, layout: 0, paint: 0, present: 0 } : null;
})();
