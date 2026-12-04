const cvGone = new FinalizationRegistry(id => { try { G.__pw.cvFree(id); } catch (e) {} });   // a canvas no longer used: its pixels go
// The DOM: nodes, elements, events, the HTML parser and serializer, selectors. Styles, layout and painting are in css.js,
// layout.js and paint.js; they hang their data on nodes (node._cs computed style, node._box layout box).
(() => {
const G = globalThis;
// ---------------------------------------------------------------- events
class Event {
  constructor(type, init) { init = init || {}; this.type = String(type); this.bubbles = !!init.bubbles; this.cancelable = !!init.cancelable; this.composed = !!init.composed;
    this.defaultPrevented = false; this.target = null; this.currentTarget = null; this.eventPhase = 0; this.timeStamp = performance.now(); this.isTrusted = false; this._stop = false; this._stopNow = false; }
  preventDefault() { if (this.cancelable && !this._passive) this.defaultPrevented = true; }
  stopPropagation() { this._stop = true; } stopImmediatePropagation() { this._stop = this._stopNow = true; }
  get returnValue() { return !this.defaultPrevented; } set returnValue(v) { if (!v) this.preventDefault(); }
  get srcElement() { return this.target; } get cancelBubble() { return this._stop; } set cancelBubble(v) { if (v) this._stop = true; }
  composedPath() { const p = []; for (let n = this.target; n; n = n.parentNode || (n === G.document ? G.window : null)) p.push(n); return p; }
  initEvent(t, b, c) { this.type = t; this.bubbles = !!b; this.cancelable = !!c; }
}
Event.NONE = 0; Event.CAPTURING_PHASE = 1; Event.AT_TARGET = 2; Event.BUBBLING_PHASE = 3;
class UIEvent extends Event { constructor(t, i) { super(t, i); i = i || {}; this.detail = i.detail || 0; this.view = i.view || G.window; } }
class MouseEvent extends UIEvent { constructor(t, i) { super(t, i); i = i || {};
    for (const k of ['screenX', 'screenY', 'clientX', 'clientY', 'movementX', 'movementY', 'button', 'buttons', 'offsetX', 'offsetY']) this[k] = i[k] || 0;
    for (const k of ['ctrlKey', 'shiftKey', 'altKey', 'metaKey']) this[k] = !!i[k]; this.relatedTarget = i.relatedTarget || null; }
  get pageX() { return this.clientX; } get pageY() { return this.clientY; } get x() { return this.clientX; } get y() { return this.clientY; }
  getModifierState(k) { return k === 'Shift' ? this.shiftKey : k === 'Control' ? this.ctrlKey : k === 'Alt' ? this.altKey : k === 'Meta' ? this.metaKey : false; } }
class PointerEvent extends MouseEvent { constructor(t, i) { super(t, i); i = i || {}; this.pointerId = i.pointerId || 1; this.pointerType = i.pointerType || 'mouse'; this.isPrimary = i.isPrimary !== false; this.width = 1; this.height = 1; this.pressure = i.pressure || 0; }
  getCoalescedEvents() { return [this]; } getPredictedEvents() { return []; } }
class WheelEvent extends MouseEvent { constructor(t, i) { super(t, i); i = i || {}; this.deltaX = i.deltaX || 0; this.deltaY = i.deltaY || 0; this.deltaZ = 0; this.deltaMode = 0; } }
WheelEvent.DOM_DELTA_PIXEL = 0; WheelEvent.DOM_DELTA_LINE = 1; WheelEvent.DOM_DELTA_PAGE = 2;
class KeyboardEvent extends UIEvent { constructor(t, i) { super(t, i); i = i || {}; this.key = i.key || ''; this.code = i.code || ''; this.repeat = !!i.repeat; this.location = 0; this.isComposing = false;
    for (const k of ['ctrlKey', 'shiftKey', 'altKey', 'metaKey']) this[k] = !!i[k]; }
  get keyCode() { return keyCodeOf(this); } get which() { return keyCodeOf(this); } get charCode() { return this.key.length === 1 ? this.key.charCodeAt(0) : 0; }
  getModifierState(k) { return k === 'Shift' ? this.shiftKey : k === 'Control' ? this.ctrlKey : k === 'Alt' ? this.altKey : k === 'Meta' ? this.metaKey : false; } }
function keyCodeOf(e) { const c = e.code; if (/^Key[A-Z]$/.test(c)) return c.charCodeAt(3); if (/^Digit\d$/.test(c)) return 48 + +c[5]; if (/^F\d+$/.test(c)) return 111 + +c.slice(1);
  return { Enter: 13, Escape: 27, Space: 32, Backspace: 8, Tab: 9, ShiftLeft: 16, ShiftRight: 16, ControlLeft: 17, ControlRight: 17, AltLeft: 18, AltRight: 18, ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40, Delete: 46, Home: 36, End: 35, PageUp: 33, PageDown: 34, Minus: 189, Equal: 187, Comma: 188, Period: 190, Slash: 191, Semicolon: 186, Quote: 222, BracketLeft: 219, BracketRight: 221, Backslash: 220, Backquote: 192 }[c] || 0; }
class FocusEvent extends UIEvent { constructor(t, i) { super(t, i); this.relatedTarget = (i && i.relatedTarget) || null; } }
class InputEvent extends UIEvent { constructor(t, i) { super(t, i); i = i || {}; this.data = i.data || null; this.inputType = i.inputType || ''; this.isComposing = false; } }
class CustomEvent extends Event { constructor(t, i) { super(t, i); this.detail = i && i.detail !== undefined ? i.detail : null; } initCustomEvent(t, b, c, d) { this.initEvent(t, b, c); this.detail = d; } }
class TouchEvent extends UIEvent { constructor(t, i) { super(t, i); i = i || {}; this.touches = i.touches || []; this.targetTouches = i.targetTouches || []; this.changedTouches = i.changedTouches || []; } }
class TransitionEvent extends Event { constructor(t, i) { super(t, i); this.propertyName = (i && i.propertyName) || ''; this.elapsedTime = (i && i.elapsedTime) || 0; } }
class AnimationEvent extends Event { constructor(t, i) { super(t, i); this.animationName = (i && i.animationName) || ''; this.elapsedTime = (i && i.elapsedTime) || 0; } }
class ErrorEvent extends Event { constructor(t, i) { super(t, i); i = i || {}; this.message = i.message || ''; this.error = i.error || null; this.filename = i.filename || ''; this.lineno = i.lineno || 0; } }
class MessageEvent extends Event { constructor(t, i) { super(t, i); i = i || {}; this.data = i.data; this.origin = i.origin || ''; this.source = i.source || null; this.ports = i.ports || []; } }
class PromiseRejectionEvent extends Event { constructor(t, i) { super(t, i); this.promise = i && i.promise; this.reason = i && i.reason; } }
class StorageEvent extends Event {} class ProgressEvent extends Event { constructor(t, i) { super(t, i); i = i || {}; this.loaded = i.loaded || 0; this.total = i.total || 0; this.lengthComputable = !!i.lengthComputable; } }
class GamepadEvent extends Event { constructor(t, i) { super(t, i); this.gamepad = i && i.gamepad; } }
class ClipboardEvent extends Event { constructor(t, i) { super(t, i); this.clipboardData = (i && i.clipboardData) || null; } }
class DragEvent extends MouseEvent { constructor(t, i) { super(t, i); this.dataTransfer = (i && i.dataTransfer) || null; } }

class EventTarget {
  addEventListener(type, fn, opts) { if (this == null) return G.window.addEventListener(type, fn, opts); if (!fn) return; const cap = typeof opts === 'boolean' ? opts : !!(opts && opts.capture); const L = this._ls || (this._ls = new Map());
    let a = L.get(type); if (!a) L.set(type, a = []); if (a.some(x => x.fn === fn && x.cap === cap)) return;
    const rec = { fn, cap, once: !!(opts && opts.once), passive: !!(opts && opts.passive) }; a.push(rec);
    if (opts && opts.signal) opts.signal.addEventListener('abort', () => this.removeEventListener(type, fn, opts)); }
  removeEventListener(type, fn, opts) { if (this == null) return G.window.removeEventListener(type, fn, opts); const L = this._ls; if (!L) return; const a = L.get(type); if (!a) return; const cap = typeof opts === 'boolean' ? opts : !!(opts && opts.capture);
    const i = a.findIndex(x => x.fn === fn && x.cap === cap); if (i >= 0) a.splice(i, 1); }
  _fire(e, phase) { const L = this._ls; const a = L && L.get(e.type); const h = this['on' + e.type];
    if (a && a.length) for (const r of a.slice()) { if (phase === 1 && !r.cap) continue; if (phase === 3 && r.cap) continue; if (r.once) this.removeEventListener(e.type, r.fn, r.cap);
      e.currentTarget = this; e._passive = r.passive; try { if (typeof r.fn === 'function') r.fn.call(this, e); else if (r.fn && r.fn.handleEvent) r.fn.handleEvent(e); } catch (err) { reportError(err); } e._passive = false; if (e._stopNow) return; }
    if (phase !== 1 && typeof h === 'function' && this._onOwn && this._onOwn.has(e.type)) { e.currentTarget = this; try { const r = h.call(this, e); if (r === false) e.preventDefault(); } catch (err) { reportError(err); } } }
  dispatchEvent(e) { if (this == null) return G.window.dispatchEvent(e); e.target = this; const path = []; for (let n = this.parentNode || (this === G.document ? G.window : null); n; n = n.parentNode || (n === G.document ? G.window : null)) path.push(n);
    e.eventPhase = 1; for (let i = path.length - 1; i >= 0 && !e._stop; i--) path[i]._fire(e, 1);
    if (!e._stop) { e.eventPhase = 2; this._fire(e, 2); }
    if (e.bubbles) { e.eventPhase = 3; for (let i = 0; i < path.length && !e._stop; i++) path[i]._fire(e, 3); }
    e.eventPhase = 0; e.currentTarget = null; return !e.defaultPrevented; }
}
// on<event> = handler properties
const ON = ['click', 'dblclick', 'mousedown', 'mouseup', 'mousemove', 'mouseover', 'mouseout', 'mouseenter', 'mouseleave', 'contextmenu', 'wheel', 'keydown', 'keyup', 'keypress', 'input', 'change', 'submit', 'focus', 'blur',
  'load', 'error', 'resize', 'scroll', 'pointerdown', 'pointerup', 'pointermove', 'pointercancel', 'pointerover', 'pointerout', 'pointerenter', 'pointerleave', 'touchstart', 'touchend', 'touchmove', 'touchcancel',
  'animationend', 'animationstart', 'animationiteration', 'transitionend', 'beforeunload', 'unload', 'pagehide', 'visibilitychange', 'message', 'abort', 'close', 'open', 'select', 'toggle', 'dragstart', 'drop', 'dragover', 'ended', 'play', 'pause', 'canplay', 'canplaythrough', 'loadeddata', 'loadedmetadata', 'popstate', 'hashchange', 'online', 'offline', 'gamepadconnected', 'gamepaddisconnected', 'pointerlockchange', 'pointerlockerror', 'fullscreenchange', 'unhandledrejection', 'storage', 'copy', 'paste', 'cut', 'focusin', 'focusout', 'invalid', 'reset', 'search', 'progress', 'timeupdate', 'volumechange', 'readystatechange', 'orientationchange', 'devicemotion', 'deviceorientation', 'beforeinput', 'compositionstart', 'compositionend', 'selectstart', 'selectionchange', 'lostpointercapture', 'gotpointercapture', 'auxclick'];
for (const t of ON) Object.defineProperty(EventTarget.prototype, 'on' + t, { configurable: true, get() { return this._on && this._on[t] || null; },
  set(f) { (this._on || (this._on = {}))[t] = f; (this._onOwn || (this._onOwn = new Set())).add(t); } });
function reportError(err) { try { G.console.error(err && err.stack ? err.stack : String(err)); } catch (e) {} try { if (G.window && G.window._ls && G.window._ls.get('error')) G.window.dispatchEvent(new ErrorEvent('error', { message: String(err && err.message || err), error: err })); } catch (e) {} }

// ---------------------------------------------------------------- nodes
const ELEMENT_NODE = 1, TEXT_NODE = 3, COMMENT_NODE = 8, DOCUMENT_NODE = 9, DOCUMENT_TYPE_NODE = 10, DOCUMENT_FRAGMENT_NODE = 11;
let MUT = 0;   // bumps on every change in the tree (styles and layout look at it)
const dirty = (n, what) => { MUT++; if (G.__pwDirty) G.__pwDirty(n, what); };
class NodeList extends Array { item(i) { return this[i] || null; } static get [Symbol.species]() { return Array; } }
class Node extends EventTarget {
  constructor() { super(); this.parentNode = null; this.childNodes = new NodeList(); this.ownerDocument = G.document || null; }
  get firstChild() { return this.childNodes[0] || null; } get lastChild() { return this.childNodes[this.childNodes.length - 1] || null; }
  get nextSibling() { const p = this.parentNode; if (!p) return null; const i = p.childNodes.indexOf(this); return p.childNodes[i + 1] || null; }
  get previousSibling() { const p = this.parentNode; if (!p) return null; const i = p.childNodes.indexOf(this); return i > 0 ? p.childNodes[i - 1] : null; }
  get parentElement() { const p = this.parentNode; return p && p.nodeType === ELEMENT_NODE ? p : null; }
  get isConnected() { let n = this; while (n.parentNode) n = n.parentNode; return n.nodeType === DOCUMENT_NODE; }
  getRootNode() { let n = this; while (n.parentNode) n = n.parentNode; return n; }
  hasChildNodes() { return this.childNodes.length > 0; }
  contains(o) { for (let n = o; n; n = n.parentNode) if (n === this) return true; return false; }
  get textContent() { if (this.nodeType === TEXT_NODE || this.nodeType === COMMENT_NODE) return this.data; let s = ''; for (const c of this.childNodes) if (c.nodeType !== COMMENT_NODE) s += c.textContent; return s; }
  set textContent(v) { v = v == null ? '' : String(v); if (this.nodeType === TEXT_NODE || this.nodeType === COMMENT_NODE) { this.data = v; return; }
    if (this.childNodes.length === 1 && this.childNodes[0].nodeType === TEXT_NODE) { this.childNodes[0].data = v; return; }
    this._removeAll(); if (v) this.appendChild(new Text(v)); }
  get nodeValue() { return this.nodeType === TEXT_NODE || this.nodeType === COMMENT_NODE ? this.data : null; } set nodeValue(v) { if (this.nodeType === TEXT_NODE || this.nodeType === COMMENT_NODE) this.data = v; }
  _removeAll() { for (const c of this.childNodes) { c.parentNode = null; c._detached(); } this.childNodes.length = 0; dirty(this, 'tree'); }
  _adopt(c) { if (c.nodeType === DOCUMENT_FRAGMENT_NODE) return [...c.childNodes].map(x => { c.childNodes.splice(c.childNodes.indexOf(x), 1); x.parentNode = null; return x; }); if (c.parentNode) c.parentNode.removeChild(c); return [c]; }
  appendChild(c) { if (!c) throw new TypeError('appendChild: not a node'); for (const x of this._adopt(c)) { x.parentNode = this; this.childNodes.push(x); x._attached(); } dirty(this, 'tree'); return c; }
  insertBefore(c, ref) { if (!ref) return this.appendChild(c); const list = this._adopt(c); let i = this.childNodes.indexOf(ref); if (i < 0) throw new Error('insertBefore: the reference is not a child');
    for (const x of list) { x.parentNode = this; this.childNodes.splice(i++, 0, x); x._attached(); } dirty(this, 'tree'); return c; }
  removeChild(c) { const i = this.childNodes.indexOf(c); if (i < 0) throw new Error('removeChild: not a child'); this.childNodes.splice(i, 1); c.parentNode = null; c._detached(); dirty(this, 'tree'); return c; }
  replaceChild(n, o) { this.insertBefore(n, o); this.removeChild(o); return o; }
  _attached() { if (this.isConnected) { if (this._onConnect) this._onConnect(); for (const c of this.childNodes) c._attached(); } }
  _detached() { if (G.document && G.document._focus && this.contains(G.document._focus)) G.document._focus = null; if (this._onDisconnect) this._onDisconnect(); for (const c of this.childNodes) c._detached(); }
  cloneNode(deep) { const c = this._clone(); if (deep) for (const k of this.childNodes) c.appendChild(k.cloneNode(true)); return c; }
  normalize() {}
  isSameNode(o) { return o === this; } isEqualNode(o) { return o && o.outerHTML === this.outerHTML; }
  compareDocumentPosition(o) { if (o === this) return 0; if (this.contains(o)) return 20; if (o.contains(this)) return 10; const a = docOrder(this), b = docOrder(o); return a < b ? 4 : 2; }
  get baseURI() { return G.location ? G.location.href : ''; }
}
function docOrder(n) { let i = 0, found = -1; const walk = x => { if (found >= 0) return; if (x === n) { found = i; return; } i++; for (const c of x.childNodes) walk(c); }; walk(G.document); return found; }
Object.assign(Node, { ELEMENT_NODE, TEXT_NODE, COMMENT_NODE, DOCUMENT_NODE, DOCUMENT_TYPE_NODE, DOCUMENT_FRAGMENT_NODE, DOCUMENT_POSITION_PRECEDING: 2, DOCUMENT_POSITION_FOLLOWING: 4, DOCUMENT_POSITION_CONTAINS: 8, DOCUMENT_POSITION_CONTAINED_BY: 16 });
class CharacterData extends Node { constructor(d) { super(); this._d = String(d); } get data() { return this._d; } set data(v) { v = String(v); if (v === this._d) return; this._d = v; dirty(this, 'text'); }
  get length() { return this._d.length; } get nodeName() { return this.nodeType === TEXT_NODE ? '#text' : '#comment'; }
  remove() { if (this.parentNode) this.parentNode.removeChild(this); } appendData(s) { this.data = this._d + s; }
  before(...n) { const p = this.parentNode; if (p) for (const x of n) p.insertBefore(typeof x === 'string' ? new Text(x) : x, this); }
  after(...n) { const p = this.parentNode; if (!p) return; let ref = this.nextSibling; for (const x of n) p.insertBefore(typeof x === 'string' ? new Text(x) : x, ref); }
  replaceWith(...n) { const p = this.parentNode; if (!p) return; this.after(...n); this.remove(); }
  get nextElementSibling() { let n = this.nextSibling; while (n && n.nodeType !== 1) n = n.nextSibling; return n; } get previousElementSibling() { let n = this.previousSibling; while (n && n.nodeType !== 1) n = n.previousSibling; return n; } }
class Text extends CharacterData { get nodeType() { return TEXT_NODE; } _clone() { return new Text(this._d); } get wholeText() { return this._d; } splitText(i) { const t = new Text(this._d.slice(i)); this.data = this._d.slice(0, i); this.after(t); return t; } }
class Comment extends CharacterData { get nodeType() { return COMMENT_NODE; } _clone() { return new Comment(this._d); } }
class DocumentType extends Node { constructor(n) { super(); this.name = n; } get nodeType() { return DOCUMENT_TYPE_NODE; } get nodeName() { return this.name; } _clone() { return new DocumentType(this.name); } }

// ---- class lists, data-*, attributes
class DOMTokenList { constructor(el, attr) { this._el = el; this._attr = attr; }
  _get() { const v = this._el.getAttribute(this._attr); return v ? v.split(/\s+/).filter(Boolean) : []; } _set(a) { this._el.setAttribute(this._attr, a.join(' ')); }
  get length() { return this._get().length; } item(i) { return this._get()[i] || null; } contains(c) { return this._get().includes(c); }
  add(...c) { const a = this._get(); let ch = false; for (const x of c) if (!a.includes(x)) { a.push(x); ch = true; } if (ch || !this._el.hasAttribute(this._attr)) this._set(a); }
  remove(...c) { const a = this._get(); const b = a.filter(x => !c.includes(x)); if (b.length !== a.length) this._set(b); }
  toggle(c, force) { const has = this.contains(c); const want = force === undefined ? !has : !!force; if (want && !has) this.add(c); else if (!want && has) this.remove(c); return want; }
  replace(a, b) { const l = this._get(); const i = l.indexOf(a); if (i < 0) return false; l[i] = b; this._set(l); return true; }
  get value() { return this._el.getAttribute(this._attr) || ''; } set value(v) { this._el.setAttribute(this._attr, v); }
  forEach(f, t) { this._get().forEach(f, t); } [Symbol.iterator]() { return this._get()[Symbol.iterator](); } toString() { return this.value; } supports() { return true; } keys() { return this._get().keys(); } values() { return this._get().values(); } entries() { return this._get().entries(); } }
const camel = s => s.replace(/-([a-z])/g, (m, c) => c.toUpperCase()); const kebab = s => s.replace(/[A-Z]/g, c => '-' + c.toLowerCase());
function datasetOf(el) { return new Proxy({}, {
  get(t, k) { if (typeof k !== 'string') return undefined; const v = el.getAttribute('data-' + kebab(k)); return v === null ? undefined : v; },
  set(t, k, v) { el.setAttribute('data-' + kebab(String(k)), String(v)); return true; },
  deleteProperty(t, k) { el.removeAttribute('data-' + kebab(String(k))); return true; },
  has(t, k) { return el.hasAttribute('data-' + kebab(String(k))); },
  ownKeys() { return [...el._attrs.keys()].filter(a => a.startsWith('data-')).map(a => camel(a.slice(5))); },
  getOwnPropertyDescriptor(t, k) { const v = el.getAttribute('data-' + kebab(String(k))); return v === null ? undefined : { value: v, enumerable: true, configurable: true, writable: true }; } }); }
class Attr { constructor(el, n) { this._el = el; this.name = n; } get value() { return this._el.getAttribute(this.name); } set value(v) { this._el.setAttribute(this.name, v); } get nodeName() { return this.name; } get localName() { return this.name; } get specified() { return true; } }
class NamedNodeMap { constructor(el) { this._el = el; } get length() { return this._el._attrs.size; } item(i) { const k = [...this._el._attrs.keys()][i]; return k ? new Attr(this._el, k) : null; }
  getNamedItem(n) { return this._el.hasAttribute(n) ? new Attr(this._el, n.toLowerCase()) : null; } [Symbol.iterator]() { return [...this._el._attrs.keys()].map(k => new Attr(this._el, k))[Symbol.iterator](); } }

// ---- inline style (CSSStyleDeclaration): kept as an ordered map of kebab names
class CSSStyleDeclaration {
  constructor(el) { this._el = el; this._m = new Map(); this._imp = new Set(); }
  _changed() { if (this._el) { this._el._styleAttrDirty = true; dirty(this._el, 'style'); } }
  setProperty(n, v, pri) { n = String(n).trim(); if (!n.startsWith('--')) n = n.toLowerCase(); if (v === null || v === undefined || v === '') { this.removeProperty(n); return; } v = String(v).trim();
    const ex = G.__cssExpand ? G.__cssExpand(n, v) : [[n, v]]; for (const [k, val] of ex) { if (this._m.get(k) === val && !!pri === this._imp.has(k)) continue; this._m.delete(k); this._m.set(k, val); if (pri === 'important') this._imp.add(k); else this._imp.delete(k); }
    this._changed(); }
  getPropertyValue(n) { n = String(n).trim(); if (!n.startsWith('--')) n = n.toLowerCase(); const v = this._m.get(n); if (v !== undefined) return v; return G.__cssShorthandGet ? G.__cssShorthandGet(this._m, n) : ''; }
  getPropertyPriority(n) { return this._imp.has(n) ? 'important' : ''; }
  removeProperty(n) { n = String(n).trim(); const ex = G.__cssExpand ? G.__cssExpand(n, 'initial').map(x => x[0]) : [n]; let old = this.getPropertyValue(n), ch = false; for (const k of ex.concat([n])) { if (this._m.delete(k)) ch = true; this._imp.delete(k); } if (ch) this._changed(); return old; }
  get cssText() { let s = ''; for (const [k, v] of this._m) s += k + ': ' + v + (this._imp.has(k) ? ' !important' : '') + '; '; return s.trim(); }
  set cssText(t) { this._m.clear(); this._imp.clear(); for (const [k, v, imp] of (G.__cssParseDecls ? G.__cssParseDecls(String(t)) : [])) { for (const [kk, vv] of (G.__cssExpand ? G.__cssExpand(k, v) : [[k, v]])) { this._m.set(kk, vv); if (imp) this._imp.add(kk); } } this._changed(); }
  get length() { return this._m.size; } item(i) { return [...this._m.keys()][i] || ''; } [Symbol.iterator]() { return this._m.keys(); }
}
const styleProxy = decl => new Proxy(decl, {
  get(t, k) { if (k in t || typeof k !== 'string') { const v = t[k]; return typeof v === 'function' ? v.bind(t) : v; } if (/^\d+$/.test(k)) return t.item(+k); if (k === 'cssFloat') return t.getPropertyValue('float'); return t.getPropertyValue(k.startsWith('--') ? k : kebab(k).replace(/^(webkit|moz|ms)-/, '-$1-')); },
  set(t, k, v) { if (k in t) { t[k] = v; return true; } t.setProperty(k.startsWith('--') ? k : k === 'cssFloat' ? 'float' : kebab(k).replace(/^(webkit|moz|ms)-/, '-$1-'), v === null || v === undefined ? '' : String(v)); return true; } });

// ---------------------------------------------------------------- elements
const VOID = new Set(['area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta', 'param', 'source', 'track', 'wbr']);
const RAW = new Set(['script', 'style', 'textarea', 'title']);
class Element extends Node {
  constructor(tag, ns) { super(); this.localName = String(tag).toLowerCase(); this.namespaceURI = ns || 'http://www.w3.org/1999/xhtml'; this._attrs = new Map(); this._st = null; this._cl = null; this._ds = null; this._styleAttrDirty = false; }
  get nodeType() { return ELEMENT_NODE; }
  get tagName() { return this.namespaceURI === 'http://www.w3.org/1999/xhtml' ? this.localName.toUpperCase() : this.localName; } get nodeName() { return this.tagName; }
  _clone() { const c = G.document.createElementNS(this.namespaceURI, this.localName); for (const [k, v] of this._attrs) c.setAttribute(k, v); if (this._st) c.style.cssText = this._st.cssText; if (this._value !== undefined) c._value = this._value; if (this._checked !== undefined) c._checked = this._checked; return c; }
  // attributes
  getAttribute(n) { n = String(n).toLowerCase(); if (n === 'style' && this._st && this._styleAttrDirty) return this._st.cssText; const v = this._attrs.get(n); return v === undefined ? null : v; }
  setAttribute(n, v) { n = String(n).toLowerCase(); v = String(v); if (n === 'style') { this.style.cssText = v; this._attrs.set('style', v); this._styleAttrDirty = false; return; }
    const old = this._attrs.get(n); if (old === v) return; this._attrs.set(n, v); if (n === 'id' && this.isConnected) G.document._ids = null; this._attrChanged(n, old, v); dirty(this, 'attr:' + n); this._mutObs(n, old); }
  removeAttribute(n) { n = String(n).toLowerCase(); if (!this._attrs.has(n)) return; const old = this._attrs.get(n); this._attrs.delete(n); if (n === 'style' && this._st) { this._st._m.clear(); this._st._imp.clear(); } if (n === 'id') G.document._ids = null; this._attrChanged(n, old, null); dirty(this, 'attr:' + n); this._mutObs(n, old); }
  hasAttribute(n) { return this._attrs.has(String(n).toLowerCase()); } hasAttributes() { return this._attrs.size > 0; }
  toggleAttribute(n, f) { const h = this.hasAttribute(n); const want = f === undefined ? !h : !!f; if (want && !h) this.setAttribute(n, ''); else if (!want && h) this.removeAttribute(n); return want; }
  getAttributeNames() { return [...this._attrs.keys()]; } getAttributeNS(ns, n) { return this.getAttribute(n); } setAttributeNS(ns, n, v) { this.setAttribute(n.replace(/^\w+:/, ''), v); } removeAttributeNS(ns, n) { this.removeAttribute(n); }
  get attributes() { return new NamedNodeMap(this); }
  _attrChanged() {}
  _mutObs(n, old) { if (G.__mutObs && G.__mutObs.length) G.__mutObsNote({ type: 'attributes', target: this, attributeName: n, oldValue: old }); }
  get id() { return this.getAttribute('id') || ''; } set id(v) { this.setAttribute('id', v); }
  get className() { return this.getAttribute('class') || ''; } set className(v) { this.setAttribute('class', v); }
  get classList() { return this._cl || (this._cl = new DOMTokenList(this, 'class')); } set classList(v) { this.className = v; }
  get dataset() { return this._ds || (this._ds = datasetOf(this)); }
  get style() { if (!this._st) { this._st = new CSSStyleDeclaration(this); this._stp = styleProxy(this._st); const a = this._attrs.get('style'); if (a) { this._st.cssText = a; this._styleAttrDirty = false; } } return this._stp; }
  set style(v) { this.style.cssText = v; }
  get hidden() { return this.hasAttribute('hidden'); } set hidden(v) { this.toggleAttribute('hidden', !!v); }
  get title() { return this.getAttribute('title') || ''; } set title(v) { this.setAttribute('title', v); }
  get dir() { return this.getAttribute('dir') || ''; } set dir(v) { this.setAttribute('dir', v); }
  get lang() { return this.getAttribute('lang') || ''; } set lang(v) { this.setAttribute('lang', v); }
  get tabIndex() { const v = this.getAttribute('tabindex'); return v === null ? (/^(a|button|input|select|textarea)$/.test(this.localName) ? 0 : -1) : +v; } set tabIndex(v) { this.setAttribute('tabindex', v); }
  get slot() { return ''; } get part() { return new DOMTokenList(this, 'part'); }
  // tree
  get children() { const c = this.childNodes.filter(n => n.nodeType === ELEMENT_NODE); c.item = i => c[i] || null; c.namedItem = n => c.find(x => x.id === n) || null; return c; }
  get childElementCount() { let n = 0; for (const c of this.childNodes) if (c.nodeType === ELEMENT_NODE) n++; return n; }
  get firstElementChild() { for (const c of this.childNodes) if (c.nodeType === ELEMENT_NODE) return c; return null; }
  get lastElementChild() { for (let i = this.childNodes.length - 1; i >= 0; i--) if (this.childNodes[i].nodeType === ELEMENT_NODE) return this.childNodes[i]; return null; }
  get nextElementSibling() { let n = this.nextSibling; while (n && n.nodeType !== ELEMENT_NODE) n = n.nextSibling; return n; }
  get previousElementSibling() { let n = this.previousSibling; while (n && n.nodeType !== ELEMENT_NODE) n = n.previousSibling; return n; }
  append(...n) { for (const x of n) this.appendChild(typeof x === 'string' ? new Text(x) : x); }
  prepend(...n) { const f = this.firstChild; for (const x of n) this.insertBefore(typeof x === 'string' ? new Text(x) : x, f); }
  before(...n) { const p = this.parentNode; if (p) for (const x of n) p.insertBefore(typeof x === 'string' ? new Text(x) : x, this); }
  after(...n) { const p = this.parentNode; if (!p) return; const ref = this.nextSibling; for (const x of n) p.insertBefore(typeof x === 'string' ? new Text(x) : x, ref); }
  remove() { if (this.parentNode) this.parentNode.removeChild(this); }
  replaceWith(...n) { const p = this.parentNode; if (!p) return; const ref = this.nextSibling; p.removeChild(this); for (const x of n) p.insertBefore(typeof x === 'string' ? new Text(x) : x, ref); }
  replaceChildren(...n) { this._removeAll(); this.append(...n); }
  // html
  get innerHTML() { return serializeChildren(this); }
  set innerHTML(h) { this._removeAll(); if (RAW.has(this.localName)) { if (h) this.appendChild(new Text(String(h))); return; } const f = parseFragment(String(h == null ? '' : h), this); this.appendChild(f); }
  get outerHTML() { return serialize(this); } set outerHTML(h) { const p = this.parentNode; if (!p) return; const f = parseFragment(String(h), p); p.insertBefore(f, this); this.remove(); }
  insertAdjacentHTML(where, h) { const f = parseFragment(String(h), this); this.insertAdjacentElement(where, f); }
  insertAdjacentElement(where, el) { where = String(where).toLowerCase();
    if (where === 'beforebegin') { if (this.parentNode) this.parentNode.insertBefore(el, this); } else if (where === 'afterbegin') this.insertBefore(el, this.firstChild);
    else if (where === 'beforeend') this.appendChild(el); else if (where === 'afterend') { if (this.parentNode) this.parentNode.insertBefore(el, this.nextSibling); } return el; }
  insertAdjacentText(where, t) { this.insertAdjacentElement(where, new Text(t)); }
  get innerText() { return this.textContent; } set innerText(v) { this.textContent = v; } get outerText() { return this.textContent; }
  // selectors
  querySelector(s) { return G.__qs(this, s, true); } querySelectorAll(s) { return G.__qs(this, s, false); }
  matches(s) { return G.__matches(this, s); } webkitMatchesSelector(s) { return this.matches(s); }
  closest(s) { for (let n = this; n && n.nodeType === ELEMENT_NODE; n = n.parentNode) if (n.matches(s)) return n; return null; }
  getElementsByClassName(c) { const cs = String(c).split(/\s+/).filter(Boolean); const out = []; walkEl(this, e => { if (e !== this && cs.every(x => e.classList.contains(x))) out.push(e); }); return out; }
  getElementsByTagName(t) { t = String(t).toLowerCase(); const out = []; walkEl(this, e => { if (e !== this && (t === '*' || e.localName === t)) out.push(e); }); return out; }
  // geometry (layout.js fills _box: border box in page coordinates)
  getBoundingClientRect() { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._rect ? this._rect() : null; return b ? new DOMRect(b.x, b.y, b.w, b.h) : new DOMRect(0, 0, 0, 0); }
  getClientRects() { const r = this.getBoundingClientRect(); return r.width || r.height ? [r] : []; }
  get offsetWidth() { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; return b && b.on ? Math.round(b.w) : 0; }
  get offsetHeight() { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; return b && b.on ? Math.round(b.h) : 0; }
  get offsetLeft() { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; if (!b || !b.on) return 0; const p = this.offsetParent; const pb = p && p._box; return Math.round(b.px - (pb ? pb.px + pb.bl : 0)); }
  get offsetTop() { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; if (!b || !b.on) return 0; const p = this.offsetParent; const pb = p && p._box; return Math.round(b.py - (pb ? pb.py + pb.bt : 0)); }
  get offsetParent() { for (let n = this.parentNode; n && n.nodeType === ELEMENT_NODE; n = n.parentNode) { const cs = n._cs; if (!cs || cs.position !== 'static' || n.localName === 'body') return n; } return null; }
  get clientWidth() { G.__pwLayoutNow && G.__pwLayoutNow(); if (this === G.document.documentElement) return G.innerWidth; const b = this._box; return b && b.on ? Math.round(b.w - b.bl - b.br - (b.sbw || 0)) : 0; }
  get clientHeight() { G.__pwLayoutNow && G.__pwLayoutNow(); if (this === G.document.documentElement) return G.innerHeight; const b = this._box; return b && b.on ? Math.round(b.h - b.bt - b.bb - (b.sbh || 0)) : 0; }
  get clientLeft() { const b = this._box; return b ? b.bl : 0; } get clientTop() { const b = this._box; return b ? b.bt : 0; }
  get scrollWidth() { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; return b && b.on ? Math.round(Math.max(b.w - b.bl - b.br, b.cw || 0)) : 0; }
  get scrollHeight() { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; return b && b.on ? Math.round(Math.max(b.h - b.bt - b.bb, b.ch || 0)) : 0; }
  get scrollTop() { return this._sy || 0; } set scrollTop(v) { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; const max = b ? Math.max(0, (b.ch || 0) - (b.h - b.bt - b.bb)) : 0; const nv = Math.max(0, Math.min(max, +v || 0)); if (nv !== (this._sy || 0)) { this._sy = nv; dirty(this, 'scroll'); this._scrolled(); } }
  get scrollLeft() { return this._sx || 0; } set scrollLeft(v) { G.__pwLayoutNow && G.__pwLayoutNow(); const b = this._box; const max = b ? Math.max(0, (b.cw || 0) - (b.w - b.bl - b.br)) : 0; const nv = Math.max(-max, Math.min(max, +v || 0)); if (nv !== (this._sx || 0)) { this._sx = nv; dirty(this, 'scroll'); this._scrolled(); } }
  _scrolled() { const t = this; queueMicrotask(() => t.dispatchEvent(new Event('scroll'))); }
  scrollTo(x, y) { if (x && typeof x === 'object') { if (x.top !== undefined) this.scrollTop = x.top; if (x.left !== undefined) this.scrollLeft = x.left; } else { this.scrollLeft = x; this.scrollTop = y; } }
  scrollBy(x, y) { if (x && typeof x === 'object') { this.scrollTop += x.top || 0; this.scrollLeft += x.left || 0; } else { this.scrollLeft += x || 0; this.scrollTop += y || 0; } }
  scrollIntoView(opt) { G.__pwScrollIntoView && G.__pwScrollIntoView(this, opt); }
  // focus
  focus(o) { G.document._setFocus(this); } blur() { if (G.document._focus === this) G.document._setFocus(null); }
  click() { if (this.disabled) return; const e = new MouseEvent('click', { bubbles: true, cancelable: true, view: G.window }); const ok = this.dispatchEvent(e); if (ok) G.__pwActivate && G.__pwActivate(this, e); }
  requestPointerLock() { return G.__pwPointerLock ? G.__pwPointerLock(this) : Promise.resolve(); }
  requestFullscreen() { if (G.__pw) G.__pw.fullscreen(true); G.document._fsEl = this; queueMicrotask(() => G.document.dispatchEvent(new Event('fullscreenchange', { bubbles: true }))); return Promise.resolve(); }
  setPointerCapture(id) { G.__pwCapture = this; } releasePointerCapture() { if (G.__pwCapture === this) G.__pwCapture = null; } hasPointerCapture() { return G.__pwCapture === this; }
  animate(kf, opts) { return G.__pwAnimate ? G.__pwAnimate(this, kf, opts) : { finished: Promise.resolve(), cancel() {}, play() {}, pause() {}, finish() {}, onfinish: null }; }
  getAnimations() { return G.__pwGetAnimations ? G.__pwGetAnimations(this) : []; }
  attachShadow() { return this; }
  get shadowRoot() { return null; } get assignedSlot() { return null; }
  get isContentEditable() { return false; } get contentEditable() { return 'inherit'; } set contentEditable(v) {}
  get draggable() { return this.getAttribute('draggable') === 'true'; } set draggable(v) { this.setAttribute('draggable', v ? 'true' : 'false'); }
  get spellcheck() { return false; } set spellcheck(v) {}
  get autofocus() { return this.hasAttribute('autofocus'); } set autofocus(v) { this.toggleAttribute('autofocus', !!v); }
  get inert() { return this.hasAttribute('inert'); } set inert(v) { this.toggleAttribute('inert', !!v); }
}
class DOMRect { constructor(x, y, w, h) { this.x = x; this.y = y; this.width = w; this.height = h; } get left() { return Math.min(this.x, this.x + this.width); } get top() { return Math.min(this.y, this.y + this.height); }
  get right() { return Math.max(this.x, this.x + this.width); } get bottom() { return Math.max(this.y, this.y + this.height); } toJSON() { return { x: this.x, y: this.y, width: this.width, height: this.height, left: this.left, top: this.top, right: this.right, bottom: this.bottom }; }
  static fromRect(r) { r = r || {}; return new DOMRect(r.x || 0, r.y || 0, r.width || 0, r.height || 0); } }
function walkEl(root, f) { for (const c of root.childNodes) if (c.nodeType === ELEMENT_NODE) { f(c); walkEl(c, f); } }
class HTMLElement extends Element {}
// form controls
const reflect = (cls, props) => { for (const [p, a, kind] of props) Object.defineProperty(cls.prototype, p, { configurable: true,
  get() { const v = this.getAttribute(a); return kind === 'bool' ? v !== null : kind === 'num' ? (v === null ? (p === 'maxLength' ? -1 : 0) : +v) : v === null ? '' : v; },
  set(v) { if (kind === 'bool') this.toggleAttribute(a, !!v); else this.setAttribute(a, v); } }); };
class HTMLInputElement extends HTMLElement {
  constructor() { super('input'); this._value = undefined; this._checked = undefined; this.selectionStart = 0; this.selectionEnd = 0; this.files = []; this._dirty = false; }
  get type() { const t = (this.getAttribute('type') || 'text').toLowerCase(); return t; } set type(v) { this.setAttribute('type', v); }
  get value() { if (this._value !== undefined) return this._value; const v = this.getAttribute('value'); if (this.type === 'range') return String(this._clampRange(v === null ? null : +v)); if (this.type === 'color') return v || '#000000'; return v === null ? (this.type === 'checkbox' || this.type === 'radio' ? 'on' : '') : v; }
  set value(v) { v = v == null ? '' : String(v); if (this.type === 'range') v = String(this._clampRange(+v)); else if (this.type === 'number' && v !== '' && !isFinite(+v)) v = ''; if (this._value === v) return; this._value = v; this.selectionStart = this.selectionEnd = v.length; dirty(this, 'value'); }
  _clampRange(n) { const mn = this.hasAttribute('min') ? +this.getAttribute('min') : 0, mx = this.hasAttribute('max') ? +this.getAttribute('max') : 100, st = this.getAttribute('step'); if (n === null || !isFinite(n)) n = mx < mn ? mn : mn + (mx - mn) / 2;
    n = Math.max(mn, Math.min(mx, n)); if (st !== 'any') { const s = +(st || 1) || 1; n = mn + Math.round((n - mn) / s) * s; n = +n.toFixed(10); if (n > mx) n -= s; } return n; }
  get valueAsNumber() { const v = this.value; return v === '' ? NaN : +v; } set valueAsNumber(v) { this.value = String(v); }
  get checked() { return this._checked !== undefined ? this._checked : this.hasAttribute('checked'); }
  set checked(v) { v = !!v; if (this._checked === v) return; this._checked = v; if (v && this.type === 'radio' && this.name) { const f = this.form || G.document; for (const r of f.querySelectorAll('input[type=radio]')) if (r !== this && r.name === this.name) r._checked = false; } dirty(this, 'checked'); }
  get defaultValue() { return this.getAttribute('value') || ''; } set defaultValue(v) { this.setAttribute('value', v); }
  get defaultChecked() { return this.hasAttribute('checked'); } set defaultChecked(v) { this.toggleAttribute('checked', !!v); }
  get form() { return this.closest('form'); } get labels() { return []; }
  get indeterminate() { return !!this._ind; } set indeterminate(v) { this._ind = !!v; }
  select() { this.selectionStart = 0; this.selectionEnd = this.value.length; G.document._setFocus(this); }
  setSelectionRange(a, b) { this.selectionStart = a; this.selectionEnd = b; }
  setRangeText() {} checkValidity() { return true; } reportValidity() { return true; } setCustomValidity() {} get validity() { return { valid: true }; } get willValidate() { return true; }
  stepUp(n) { this.value = String(+this.value + (n || 1) * (+this.step || 1)); } stepDown(n) { this.value = String(+this.value - (n || 1) * (+this.step || 1)); }
  showPicker() {}
}
reflect(HTMLInputElement, [['name', 'name'], ['min', 'min'], ['max', 'max'], ['step', 'step'], ['placeholder', 'placeholder'], ['disabled', 'disabled', 'bool'], ['readOnly', 'readonly', 'bool'], ['required', 'required', 'bool'],
  ['maxLength', 'maxlength', 'num'], ['accept', 'accept'], ['multiple', 'multiple', 'bool'], ['autocomplete', 'autocomplete'], ['inputMode', 'inputmode'], ['pattern', 'pattern'], ['size', 'size', 'num'], ['list', 'list']]);
class HTMLTextAreaElement extends HTMLElement { constructor() { super('textarea'); this._value = undefined; this.selectionStart = 0; this.selectionEnd = 0; }
  get value() { return this._value !== undefined ? this._value : this.textContent; } set value(v) { v = v == null ? '' : String(v); if (v === this._value) return; this._value = v; this.selectionStart = this.selectionEnd = v.length; dirty(this, 'value'); }
  get defaultValue() { return this.textContent; } set defaultValue(v) { this.textContent = v; } get type() { return 'textarea'; }
  select() { this.selectionStart = 0; this.selectionEnd = this.value.length; G.document._setFocus(this); } setSelectionRange(a, b) { this.selectionStart = a; this.selectionEnd = b; } get form() { return this.closest('form'); } }
reflect(HTMLTextAreaElement, [['name', 'name'], ['placeholder', 'placeholder'], ['disabled', 'disabled', 'bool'], ['readOnly', 'readonly', 'bool'], ['maxLength', 'maxlength', 'num'], ['rows', 'rows', 'num'], ['cols', 'cols', 'num']]);
class HTMLSelectElement extends HTMLElement { constructor() { super('select'); this._sel = -1; }
  get options() { const o = []; walkEl(this, e => { if (e.localName === 'option') o.push(e); }); o.item = i => o[i] || null; o.namedItem = () => null; Object.defineProperty(o, 'selectedIndex', { get: () => this.selectedIndex, set: v => { this.selectedIndex = v; } }); return o; }
  get selectedIndex() { const o = this.options; if (this._sel >= 0 && this._sel < o.length) return this._sel; const i = o.findIndex(x => x.hasAttribute('selected')); return i >= 0 ? i : o.length ? 0 : -1; }
  set selectedIndex(i) { i = +i; if (i === this._sel) return; this._sel = i; dirty(this, 'value'); }
  get value() { const o = this.options[this.selectedIndex]; return o ? o.value : ''; } set value(v) { const i = this.options.findIndex(o => o.value === String(v)); this.selectedIndex = i; }
  get selectedOptions() { const o = this.options[this.selectedIndex]; return o ? [o] : []; } get length() { return this.options.length; } get type() { return this.multiple ? 'select-multiple' : 'select-one'; }
  add(o, before) { this.insertBefore(o, typeof before === 'number' ? this.options[before] : before || null); } item(i) { return this.options[i] || null; } get form() { return this.closest('form'); } showPicker() {} }
reflect(HTMLSelectElement, [['name', 'name'], ['disabled', 'disabled', 'bool'], ['multiple', 'multiple', 'bool'], ['size', 'size', 'num'], ['required', 'required', 'bool']]);
class HTMLOptionElement extends HTMLElement { constructor(text, value, defSel, sel) { super('option'); if (text !== undefined) this.textContent = text; if (value !== undefined) this.setAttribute('value', value); if (defSel) this.setAttribute('selected', ''); }
  get value() { const v = this.getAttribute('value'); return v === null ? this.textContent.trim() : v; } set value(v) { this.setAttribute('value', v); }
  get text() { return this.textContent; } set text(v) { this.textContent = v; } get label() { return this.getAttribute('label') || this.text; }
  get index() { const s = this.closest('select'); return s ? s.options.indexOf(this) : 0; }
  get selected() { const s = this.closest('select'); return s ? s.options[s.selectedIndex] === this : this.hasAttribute('selected'); } set selected(v) { const s = this.closest('select'); if (s && v) s.selectedIndex = this.index; }
  get defaultSelected() { return this.hasAttribute('selected'); } set defaultSelected(v) { this.toggleAttribute('selected', !!v); } }
reflect(HTMLOptionElement, [['disabled', 'disabled', 'bool']]);
class HTMLButtonElement extends HTMLElement { constructor() { super('button'); } get type() { return this.getAttribute('type') || 'submit'; } set type(v) { this.setAttribute('type', v); } get form() { return this.closest('form'); } get value() { return this.getAttribute('value') || ''; } set value(v) { this.setAttribute('value', v); } }
reflect(HTMLButtonElement, [['disabled', 'disabled', 'bool'], ['name', 'name']]);
class HTMLFormElement extends HTMLElement { constructor() { super('form'); } submit() {} requestSubmit() { this.dispatchEvent(new Event('submit', { bubbles: true, cancelable: true })); } reset() {} get elements() { return this.querySelectorAll('input,select,textarea,button'); } checkValidity() { return true; } reportValidity() { return true; } }
class HTMLLabelElement extends HTMLElement { constructor() { super('label'); } get htmlFor() { return this.getAttribute('for') || ''; } set htmlFor(v) { this.setAttribute('for', v); }
  get control() { const f = this.htmlFor; return f ? G.document.getElementById(f) : this.querySelector('input,select,textarea,button'); } }
class HTMLAnchorElement extends HTMLElement { constructor() { super('a'); } get href() { return this.getAttribute('href') || ''; } set href(v) { this.setAttribute('href', v); } get download() { return this.getAttribute('download') || ''; } set download(v) { this.setAttribute('download', v); } get target() { return this.getAttribute('target') || ''; } set target(v) { this.setAttribute('target', v); } }
class HTMLImageElement extends HTMLElement {
  constructor(w, h) { super('img'); this._img = 0; this._nw = 0; this._nh = 0; this.complete = true; if (w) this.width = w; if (h) this.height = h; this.crossOrigin = null; this.decoding = 'auto'; this.loading = 'eager'; }
  get src() { return this.getAttribute('src') || ''; } set src(v) { this.setAttribute('src', v); }
  _attrChanged(n, o, v) { if (n === 'src') this._load(v); }
  _load(url) { this.complete = false; this._img = 0; this._nw = this._nh = 0; const me = this; if (!url) { this.complete = true; return; }
    G.__pwLoadImage(url, r => { if (me.getAttribute('src') !== url) return; me.complete = true; if (r) { me._img = r[0]; me._nw = r[1]; me._nh = r[2]; dirty(me, 'image'); me.dispatchEvent(new Event('load')); } else me.dispatchEvent(new Event('error')); }); }
  get naturalWidth() { return this._nw; } get naturalHeight() { return this._nh; }
  get width() { const a = this.getAttribute('width'); if (a !== null) return +a; const b = this._box; return b && b.on ? Math.round(b.w) : this._nw; } set width(v) { this.setAttribute('width', v | 0); }
  get height() { const a = this.getAttribute('height'); if (a !== null) return +a; const b = this._box; return b && b.on ? Math.round(b.h) : this._nh; } set height(v) { this.setAttribute('height', v | 0); }
  get alt() { return this.getAttribute('alt') || ''; } set alt(v) { this.setAttribute('alt', v); }
  decode() { return this.complete ? (this._img ? Promise.resolve() : Promise.reject(new Error('decode'))) : new Promise((res, rej) => { this.addEventListener('load', () => res(), { once: true }); this.addEventListener('error', () => rej(new Error('decode')), { once: true }); }); }
  _pwSource() { return this._img ? { kind: 2, id: this._img } : null; }
}
class HTMLCanvasElement extends HTMLElement {
  constructor() { super('canvas'); this._ctx = null; this._kind = ''; this._cv = 0; }
  get width() { const a = this.getAttribute('width'); return a === null ? 300 : Math.max(0, +a | 0); } set width(v) { this.setAttribute('width', Math.max(0, v | 0)); }
  get height() { const a = this.getAttribute('height'); return a === null ? 150 : Math.max(0, +a | 0); } set height(v) { this.setAttribute('height', Math.max(0, v | 0)); }
  _attrChanged(n) { if (n === 'width' || n === 'height') { if (this._kind === '2d') { G.__pw.cvResize(this._cv, Math.max(1, this.width), Math.max(1, this.height)); this._ctx._reset(); } else if (this._kind === 'webgl') this._ctx._resize(this.width, this.height); } }
  getContext(kind, attrs) { kind = String(kind);
    if (kind === '2d') { if (this._kind && this._kind !== '2d') return null; if (!this._ctx) { this._kind = '2d'; this._cv = G.__pw.cvNew(Math.max(1, this.width), Math.max(1, this.height)); cvGone.register(this, this._cv); this._ctx = new G.CanvasRenderingContext2D(this, attrs); } return this._ctx; }
    if (kind === 'webgl2' || kind === 'webgl' || kind === 'experimental-webgl') { if (this._kind && this._kind !== 'webgl') return null; if (!this._ctx) { this._kind = 'webgl'; try { this._ctx = new G.WebGL2RenderingContext(this, attrs); } catch (e) { this._kind = ''; G.console.warn(String(e)); return null; } } return this._ctx; }
    if (kind === 'bitmaprenderer') { if (!this._ctx) { this._kind = 'bitmap'; const me = this; this._ctx = { canvas: this, transferFromImageBitmap(b) { me._bitmap = b; dirty(me, 'image'); } }; } return this._ctx; }
    return null; }
  _pwSource() { if (this._kind === '2d') return { kind: 1, id: this._cv }; if (this._kind === 'webgl') return { kind: 3, id: this._ctx._ctx }; if (this._kind === 'bitmap' && this._bitmap) return this._bitmap._pwSource(); return null; }
  _pixels() { const s = this._pwSource(); if (!s) return new Uint8ClampedArray(Math.max(1, this.width) * Math.max(1, this.height) * 4); const b = G.__pw.srcPixels(s.kind, s.id); return b ? new Uint8ClampedArray(b) : null; }
  toDataURL(type, q) { const w = Math.max(1, this.width), h = Math.max(1, this.height); const px = this._pixels(); if (!px) return 'data:,'; const jpeg = /jpe?g/.test(type || '');
    const buf = G.__pw.encode(px, w, h, jpeg, Math.round((q === undefined ? .92 : q) * 100)); return 'data:image/' + (jpeg ? 'jpeg' : 'png') + ';base64,' + G.__b64(new Uint8Array(buf)); }
  toBlob(cb, type, q) { const w = Math.max(1, this.width), h = Math.max(1, this.height); const px = this._pixels(); const jpeg = /jpe?g/.test(type || '');
    const blob = px ? new G.Blob([new Uint8Array(G.__pw.encode(px, w, h, jpeg, Math.round((q === undefined ? .92 : q) * 100)))], { type: jpeg ? 'image/jpeg' : 'image/png' }) : null;
    if (blob) blob._rgba = { px, w, h };   // a picture made from it needs no decoding
    setTimeout(() => cb && cb(blob), 0); }
  transferControlToOffscreen() { return this; }
  captureStream() { return { getTracks: () => [], getVideoTracks: () => [] }; }
  _onDisconnect() {}
}
class HTMLMediaElement extends HTMLElement { constructor(t) { super(t); this.paused = true; this.currentTime = 0; this.duration = NaN; this.volume = 1; this.muted = false; this.loop = false; this.readyState = 0; this.playbackRate = 1; }
  play() { this.paused = false; return Promise.resolve(); } pause() { this.paused = true; } load() {} canPlayType() { return ''; } get src() { return this.getAttribute('src') || ''; } set src(v) { this.setAttribute('src', v); } }
class HTMLAudioElement extends HTMLMediaElement { constructor(src) { super('audio'); if (src) this.src = src; } }
class HTMLVideoElement extends HTMLMediaElement { constructor() { super('video'); this.videoWidth = 0; this.videoHeight = 0; } }
class HTMLScriptElement extends HTMLElement { constructor() { super('script'); } get src() { return this.getAttribute('src') || ''; } set src(v) { this.setAttribute('src', v); } get text() { return this.textContent; } set text(v) { this.textContent = v; }
  get type() { return this.getAttribute('type') || ''; } set type(v) { this.setAttribute('type', v); }
  _onConnect() { if (this._ran || !G.document._live) return; this._ran = true; G.__pwRunScript && G.__pwRunScript(this); } }
class HTMLStyleElement extends HTMLElement { constructor() { super('style'); } _onConnect() { G.__pwStylesChanged && G.__pwStylesChanged(); } _onDisconnect() { G.__pwStylesChanged && G.__pwStylesChanged(); }
  get sheet() { return { cssRules: [], insertRule: (r) => { this.textContent += '\n' + r; G.__pwStylesChanged && G.__pwStylesChanged(); return 0; }, deleteRule() {} }; } }
class HTMLLinkElement extends HTMLElement { constructor() { super('link'); } get href() { return this.getAttribute('href') || ''; } set href(v) { this.setAttribute('href', v); } get rel() { return this.getAttribute('rel') || ''; } set rel(v) { this.setAttribute('rel', v); } }
class HTMLDialogElement extends HTMLElement { constructor() { super('dialog'); } get open() { return this.hasAttribute('open'); } set open(v) { this.toggleAttribute('open', !!v); } show() { this.open = true; } showModal() { this.open = true; } close(v) { this.open = false; this.returnValue = v || ''; this.dispatchEvent(new Event('close')); } }
class HTMLDetailsElement extends HTMLElement { constructor() { super('details'); } get open() { return this.hasAttribute('open'); } set open(v) { this.toggleAttribute('open', !!v); this.dispatchEvent(new Event('toggle')); } }
class HTMLProgressElement extends HTMLElement { constructor() { super('progress'); } get value() { return +(this.getAttribute('value') || 0); } set value(v) { this.setAttribute('value', v); } get max() { return +(this.getAttribute('max') || 1); } set max(v) { this.setAttribute('max', v); } }
class HTMLTemplateElement extends HTMLElement { constructor() { super('template'); this.content = new DocumentFragment(); } }
class SVGElement extends Element { constructor(t) { super(t, 'http://www.w3.org/2000/svg'); } get className() { return { baseVal: this.getAttribute('class') || '', animVal: this.getAttribute('class') || '' }; } set className(v) { this.setAttribute('class', v); } getBBox() { const r = this.getBoundingClientRect(); return { x: 0, y: 0, width: r.width, height: r.height }; } }
const TAGS = { input: HTMLInputElement, textarea: HTMLTextAreaElement, select: HTMLSelectElement, option: HTMLOptionElement, button: HTMLButtonElement, form: HTMLFormElement, label: HTMLLabelElement, a: HTMLAnchorElement,
  img: HTMLImageElement, canvas: HTMLCanvasElement, audio: HTMLAudioElement, video: HTMLVideoElement, script: HTMLScriptElement, style: HTMLStyleElement, link: HTMLLinkElement, dialog: HTMLDialogElement, details: HTMLDetailsElement, progress: HTMLProgressElement, template: HTMLTemplateElement };
const GENERIC = ['div', 'span', 'p', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'ul', 'ol', 'li', 'b', 'i', 'u', 'small', 'strong', 'em', 'br', 'hr', 'table', 'tr', 'td', 'th', 'tbody', 'thead', 'section', 'header', 'footer', 'nav', 'main', 'article', 'aside', 'summary', 'pre', 'code', 'kbd', 'sub', 'sup', 'mark', 'figure', 'figcaption', 'fieldset', 'legend', 'body', 'head', 'html', 'title', 'meta'];
function createElement(tag, ns) { tag = String(tag); if (ns && ns !== 'http://www.w3.org/1999/xhtml') return ns === 'http://www.w3.org/2000/svg' ? new SVGElement(tag) : new Element(tag, ns);
  const t = tag.toLowerCase(); const C = TAGS[t]; if (C) { const e = new C(); return e; } return new HTMLElement(t); }
class DocumentFragment extends Node { get nodeType() { return DOCUMENT_FRAGMENT_NODE; } get nodeName() { return '#document-fragment'; } _clone() { return new DocumentFragment(); }
  querySelector(s) { return G.__qs(this, s, true); } querySelectorAll(s) { return G.__qs(this, s, false); } getElementById(id) { let r = null; walkEl(this, e => { if (!r && e.id === id) r = e; }); return r; }
  get children() { return this.childNodes.filter(n => n.nodeType === ELEMENT_NODE); } append(...n) { for (const x of n) this.appendChild(typeof x === 'string' ? new Text(x) : x); }
  get firstElementChild() { return this.children[0] || null; } get childElementCount() { return this.children.length; } }

// ---------------------------------------------------------------- the document
class Document extends Node {
  constructor() { super(); this._ids = null; this._focus = null; this._live = false; this.readyState = 'loading'; this._plEl = null; this._fsEl = null; this.cookie = ''; this.referrer = ''; this.characterSet = 'UTF-8'; this.compatMode = 'CSS1Compat'; this.designMode = 'off'; }
  get nodeType() { return DOCUMENT_NODE; } get nodeName() { return '#document'; } _clone() { return new Document(); }
  get documentElement() { return this.childNodes.find(n => n.nodeType === ELEMENT_NODE) || null; }
  get head() { const h = this.documentElement; return h && h.childNodes.find(n => n.localName === 'head') || null; } get body() { const h = this.documentElement; return h && h.childNodes.find(n => n.localName === 'body') || null; }
  get scrollingElement() { return this.documentElement; } get defaultView() { return G.window; } get location() { return G.location; } set location(v) { G.location.href = v; }
  get title() { const t = this.querySelector('title'); return t ? t.textContent : ''; } set title(v) { let t = this.querySelector('title'); if (!t && this.head) { t = this.createElement('title'); this.head.appendChild(t); } if (t) t.textContent = v; if (G.__pw) G.__pw.title(String(v)); }
  get activeElement() { return this._focus || this.body; } get hidden() { return !!G.__pwHidden; } get visibilityState() { return G.__pwHidden ? 'hidden' : 'visible'; }
  hasFocus() { return !G.__pwHidden; }
  get pointerLockElement() { return this._plEl; } exitPointerLock() { if (G.__pwPointerUnlock) G.__pwPointerUnlock(); }
  get fullscreenElement() { return this._fsEl; } get webkitFullscreenElement() { return this._fsEl; } get fullscreenEnabled() { return true; }
  exitFullscreen() { if (G.__pw) G.__pw.fullscreen(false); this._fsEl = null; queueMicrotask(() => this.dispatchEvent(new Event('fullscreenchange', { bubbles: true }))); return Promise.resolve(); }
  createElement(t) { return createElement(t); } createElementNS(ns, t) { return createElement(String(t).replace(/^\w+:/, ''), ns); }
  createTextNode(t) { return new Text(t); } createComment(t) { return new Comment(t); } createDocumentFragment() { return new DocumentFragment(); }
  createEvent(t) { const C = { MouseEvents: MouseEvent, MouseEvent, KeyboardEvent, CustomEvent, UIEvent }[t] || Event; return new C(''); }
  createTreeWalker(root, what, filter) { return new TreeWalker(root, what === undefined ? 0xFFFFFFFF : what, filter); } createNodeIterator(root, what, filter) { return new TreeWalker(root, what === undefined ? 0xFFFFFFFF : what, filter); }
  createRange() { return { selectNodeContents() {}, setStart() {}, setEnd() {}, collapse() {}, getBoundingClientRect: () => new DOMRect(0, 0, 0, 0), getClientRects: () => [], createContextualFragment: h => parseFragment(h, this.body) }; }
  getElementById(id) { id = String(id); if (!this._ids) { this._ids = new Map(); walkEl(this, e => { const i = e._attrs.get('id'); if (i && !this._ids.has(i)) this._ids.set(i, e); }); } const e = this._ids.get(id); if (e && e.isConnected && e.id === id) return e; this._ids = null; let r = null; walkEl(this, x => { if (!r && x.id === id) r = x; }); return r; }
  getElementsByClassName(c) { return Element.prototype.getElementsByClassName.call(this, c); } getElementsByTagName(t) { return Element.prototype.getElementsByTagName.call(this, t); }
  getElementsByName(n) { const o = []; walkEl(this, e => { if (e.getAttribute('name') === n) o.push(e); }); return o; }
  querySelector(s) { return G.__qs(this, s, true); } querySelectorAll(s) { return G.__qs(this, s, false); }
  elementFromPoint(x, y) { return G.__pwHit ? G.__pwHit(x, y) : null; } elementsFromPoint(x, y) { return G.__pwHitAll ? G.__pwHitAll(x, y) : []; }
  _setFocus(el) { const old = this._focus; if (old === el) return; if (el && (el.disabled || !el.isConnected)) return; this._focus = el;
    if (old) { old.dispatchEvent(new FocusEvent('blur', { relatedTarget: el })); old.dispatchEvent(new FocusEvent('focusout', { bubbles: true, relatedTarget: el })); dirty(old, 'focus'); }
    if (el) { el.dispatchEvent(new FocusEvent('focus', { relatedTarget: old })); el.dispatchEvent(new FocusEvent('focusin', { bubbles: true, relatedTarget: old })); dirty(el, 'focus'); } }
  getSelection() { return G.getSelection(); }
  execCommand() { return false; } queryCommandSupported() { return false; }
  get styleSheets() { return []; } get forms() { return this.querySelectorAll('form'); } get images() { return this.querySelectorAll('img'); } get links() { return this.querySelectorAll('a[href]'); } get scripts() { return this.querySelectorAll('script'); }
  get fonts() { return G.__pwFonts; } get timeline() { return { currentTime: performance.now() }; }
  write(h) { if (this.body) this.body.insertAdjacentHTML('beforeend', h); } open() {} close() {}
  get children() { return this.childNodes.filter(n => n.nodeType === ELEMENT_NODE); } get firstElementChild() { return this.documentElement; } get childElementCount() { return this.children.length; }
  append(...n) { for (const x of n) this.appendChild(x); } adoptNode(n) { return n; } importNode(n, deep) { return n.cloneNode(deep); }
  get implementation() { return { createHTMLDocument: () => { const d = new Document(); const h = createElement('html'); h.appendChild(createElement('head')); h.appendChild(createElement('body')); d.appendChild(h); return d; }, hasFeature: () => true }; }
  startViewTransition(f) { const r = f && f(); return { finished: Promise.resolve(r), ready: Promise.resolve(), updateCallbackDone: Promise.resolve(r) }; }
}
class TreeWalker { constructor(root, what, filter) { this.root = root; this.whatToShow = what; this.filter = filter; this.currentNode = root; this._list = null; }
  _ok(n) { const bit = 1 << (n.nodeType - 1); if (!(this.whatToShow & bit)) return false; if (this.filter) { const f = typeof this.filter === 'function' ? this.filter : this.filter.acceptNode.bind(this.filter); return f(n) === 1; } return true; }
  _all() { if (!this._list) { this._list = []; const walk = n => { for (const c of n.childNodes) { if (this._ok(c)) this._list.push(c); walk(c); } }; walk(this.root); } return this._list; }
  nextNode() { const l = this._all(); const i = this.currentNode === this.root ? -1 : l.indexOf(this.currentNode); const n = l[i + 1] || null; if (n) this.currentNode = n; return n; }
  previousNode() { const l = this._all(); const i = l.indexOf(this.currentNode); const n = i > 0 ? l[i - 1] : null; if (n) this.currentNode = n; return n; }
  firstChild() { const n = this.currentNode.childNodes.find(c => this._ok(c)) || null; if (n) this.currentNode = n; return n; } parentNode() { const p = this.currentNode.parentNode; if (p && p !== this.root.parentNode) { this.currentNode = p; return p; } return null; }
  nextSibling() { let n = this.currentNode.nextSibling; while (n && !this._ok(n)) n = n.nextSibling; if (n) this.currentNode = n; return n; } }
const NodeFilter = { FILTER_ACCEPT: 1, FILTER_REJECT: 2, FILTER_SKIP: 3, SHOW_ALL: 0xFFFFFFFF, SHOW_ELEMENT: 1, SHOW_ATTRIBUTE: 2, SHOW_TEXT: 4, SHOW_COMMENT: 128, SHOW_DOCUMENT: 256, SHOW_DOCUMENT_FRAGMENT: 1024 };

// ---------------------------------------------------------------- HTML parser
const ENT = { amp: '&', lt: '<', gt: '>', quot: '"', apos: "'", nbsp: ' ', copy: '©', reg: '®', times: '×', divide: '÷', hellip: '…', mdash: '—', ndash: '–', laquo: '«', raquo: '»', middot: '·', bull: '•', larr: '←', rarr: '→', uarr: '↑', darr: '↓', harr: '↔', deg: '°', plusmn: '±', trade: '™', hearts: '♥', star: '☆', check: '✓', zwj: '‍', zwnj: '‌', lrm: '‎', rlm: '‏', thinsp: ' ', ensp: ' ', emsp: ' ', minus: '−', infin: '∞', le: '≤', ge: '≥', ne: '≠', sup2: '²', frac12: '½', para: '¶', sect: '§', euro: '€', pound: '£', yen: '¥', cent: '¢' };
const decode = s => s.indexOf('&') < 0 ? s : s.replace(/&(#x[0-9a-f]+|#\d+|[a-z][a-z0-9]*);?/gi, (m, e) => { if (e[0] === '#') { const c = e[1] === 'x' || e[1] === 'X' ? parseInt(e.slice(2), 16) : parseInt(e.slice(1), 10); return isFinite(c) ? String.fromCodePoint(c) : m; } const v = ENT[e.toLowerCase()] || ENT[e]; return v !== undefined ? v : m; });
// auto-closing: a new tag closes these open ones
const CLOSES = { p: new Set(['p']), li: new Set(['li']), option: new Set(['option']), tr: new Set(['tr', 'td', 'th']), td: new Set(['td', 'th']), th: new Set(['td', 'th']), dt: new Set(['dt', 'dd']), dd: new Set(['dt', 'dd']) };
const BLOCKS_CLOSE_P = new Set(['div', 'p', 'ul', 'ol', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'section', 'header', 'footer', 'nav', 'table', 'form', 'pre', 'blockquote', 'hr', 'details', 'dialog', 'main', 'article', 'aside', 'figure', 'fieldset']);
function parseInto(html, parent, doc) {
  let i = 0; const n = html.length; const stack = [parent]; const top = () => stack[stack.length - 1];
  let svgDepth = 0;
  const text = s => { if (!s) return; const t = top(); const last = t.childNodes[t.childNodes.length - 1]; const d = decode(s); if (last && last.nodeType === TEXT_NODE) last._d += d; else { const tn = new Text(d); tn.parentNode = t; t.childNodes.push(tn); } };
  const push = el => { const t = top(); el.parentNode = t; t.childNodes.push(el); };
  while (i < n) {
    const lt = html.indexOf('<', i); if (lt < 0) { text(html.slice(i)); break; } if (lt > i) text(html.slice(i, lt)); i = lt;
    if (html.startsWith('<!--', i)) { const e = html.indexOf('-->', i + 4); const c = new Comment(html.slice(i + 4, e < 0 ? n : e)); c.parentNode = top(); top().childNodes.push(c); i = e < 0 ? n : e + 3; continue; }
    if (html[i + 1] === '!' || html[i + 1] === '?') { const e = html.indexOf('>', i); const m = /^<!doctype\s+(\w+)/i.exec(html.slice(i, e + 1)); if (m && doc) { const dt = new DocumentType(m[1]); dt.parentNode = doc; doc.childNodes.push(dt); } i = e < 0 ? n : e + 1; continue; }
    if (html[i + 1] === '/') { const e = html.indexOf('>', i); const tag = html.slice(i + 2, e < 0 ? n : e).trim().toLowerCase(); i = e < 0 ? n : e + 1;
      for (let k = stack.length - 1; k > 0; k--) if (stack[k].localName === tag) { if (tag === 'svg') svgDepth--; stack.length = k; break; } continue; }
    // a start tag
    const m = /^<([a-zA-Z][a-zA-Z0-9:-]*)/.exec(html.slice(i, i + 64)); if (!m) { text('<'); i++; continue; }
    const tag = m[1]; const lower = tag.toLowerCase(); i += m[0].length;
    const attrs = []; let selfClose = false;
    while (i < n) { while (i < n && /\s/.test(html[i])) i++; if (html[i] === '>') { i++; break; } if (html[i] === '/' && html[i + 1] === '>') { selfClose = true; i += 2; break; } if (html[i] === '/') { i++; continue; }
      let j = i; while (j < n && !/[\s=>\/]/.test(html[j])) j++; const name = html.slice(i, j); i = j; while (i < n && /\s/.test(html[i])) i++;
      let val = ''; if (html[i] === '=') { i++; while (i < n && /\s/.test(html[i])) i++; const q = html[i]; if (q === '"' || q === "'") { const e = html.indexOf(q, i + 1); val = html.slice(i + 1, e < 0 ? n : e); i = e < 0 ? n : e + 1; } else { let k = i; while (k < n && !/[\s>]/.test(html[k])) k++; val = html.slice(i, k); i = k; } }
      if (name) attrs.push([name, decode(val)]); }
    if (!svgDepth) { const cl = CLOSES[lower]; if (cl) { for (let k = stack.length - 1; k > 0; k--) { const t = stack[k].localName; if (cl.has(t)) { stack.length = k; break; } if (/^(ul|ol|table|select|div|body|tbody|dl)$/.test(t)) break; } }
      if (BLOCKS_CLOSE_P.has(lower)) for (let k = stack.length - 1; k > 0; k--) { if (stack[k].localName === 'p') { stack.length = k; break; } if (!/^(b|i|u|span|small|strong|em|a|label|code)$/.test(stack[k].localName)) break; } }
    const inSvg = svgDepth > 0 || lower === 'svg';
    const el = inSvg ? createElement(tag, 'http://www.w3.org/2000/svg') : createElement(lower);
    for (const [k, v] of attrs) { const kk = inSvg ? k : k.toLowerCase(); el._attrs.set(kk.toLowerCase(), v); }
    push(el);
    if (RAW.has(lower) && !inSvg) { const re = new RegExp('</' + lower + '\\s*>', 'i'); re.lastIndex = 0; const rest = html.slice(i); const mm = re.exec(rest); const body = mm ? rest.slice(0, mm.index) : rest;
      if (body) { const tn = new Text(lower === 'textarea' || lower === 'title' ? decode(body) : body); tn.parentNode = el; el.childNodes.push(tn); } i += mm ? mm.index + mm[0].length : rest.length; continue; }
    if (selfClose || (!inSvg && VOID.has(lower))) continue;
    if (lower === 'svg') svgDepth++;
    stack.push(el);
  }
}
function parseFragment(html, ctx) { const f = new DocumentFragment(); parseInto(html, f, null); return f; }
function parseDocument(html, doc) { parseInto(html, doc, doc);
  // the html / head / body every page has
  let root = doc.childNodes.find(c => c.localName === 'html'); if (!root) { root = createElement('html'); for (const c of [...doc.childNodes]) if (c.nodeType !== DOCUMENT_TYPE_NODE) { doc.childNodes.splice(doc.childNodes.indexOf(c), 1); c.parentNode = root; root.childNodes.push(c); } root.parentNode = doc; doc.childNodes.push(root); }
  let head = root.childNodes.find(c => c.localName === 'head'), body = root.childNodes.find(c => c.localName === 'body');
  if (!head) { head = createElement('head'); head.parentNode = root; root.childNodes.unshift(head); }
  if (!body) { body = createElement('body'); body.parentNode = root; for (const c of [...root.childNodes]) if (c !== head && c !== body) { root.childNodes.splice(root.childNodes.indexOf(c), 1); if (c.nodeType === ELEMENT_NODE && /^(meta|title|link|style)$/.test(c.localName) && !body.childNodes.length) { c.parentNode = head; head.childNodes.push(c); } else { c.parentNode = body; body.childNodes.push(c); } } root.childNodes.push(body); }
  else { // things after </body>, before <body>: into body / head
    for (const c of [...root.childNodes]) if (c !== head && c !== body) { root.childNodes.splice(root.childNodes.indexOf(c), 1); if (c.nodeType === TEXT_NODE && !c._d.trim()) continue; c.parentNode = body; body.childNodes.push(c); } }
  return doc; }
// serializing
const escText = s => s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/ /g, '&nbsp;');
const escAttr = s => s.replace(/&/g, '&amp;').replace(/"/g, '&quot;').replace(/ /g, '&nbsp;');
function serialize(n) { if (n.nodeType === TEXT_NODE) return n.parentNode && RAW.has(n.parentNode.localName) ? n._d : escText(n._d); if (n.nodeType === COMMENT_NODE) return '<!--' + n._d + '-->';
  if (n.nodeType !== ELEMENT_NODE) return serializeChildren(n);
  let s = '<' + n.localName; for (const k of n._attrs.keys()) s += ' ' + k + '="' + escAttr(n.getAttribute(k) || '') + '"'; s += '>';
  if (VOID.has(n.localName) && n.namespaceURI === 'http://www.w3.org/1999/xhtml') return s; return s + serializeChildren(n) + '</' + n.localName + '>'; }
function serializeChildren(n) { let s = ''; for (const c of n.childNodes) s += serialize(c); return s; }

Object.assign(G, { Event, UIEvent, MouseEvent, PointerEvent, WheelEvent, KeyboardEvent, FocusEvent, InputEvent, CustomEvent, TouchEvent, TransitionEvent, AnimationEvent, ErrorEvent, MessageEvent, PromiseRejectionEvent, StorageEvent, ProgressEvent, GamepadEvent, ClipboardEvent, DragEvent,
  EventTarget, Node, NodeList, CharacterData, Text, Comment, DocumentType, Element, HTMLElement, HTMLInputElement, HTMLTextAreaElement, HTMLSelectElement, HTMLOptionElement, HTMLButtonElement, HTMLFormElement, HTMLLabelElement, HTMLAnchorElement,
  HTMLImageElement, HTMLCanvasElement, HTMLMediaElement, HTMLAudioElement, HTMLVideoElement, HTMLScriptElement, HTMLStyleElement, HTMLLinkElement, HTMLDialogElement, HTMLDetailsElement, HTMLProgressElement, HTMLTemplateElement, SVGElement, SVGSVGElement: SVGElement,
  HTMLDivElement: HTMLElement, HTMLSpanElement: HTMLElement, HTMLParagraphElement: HTMLElement, HTMLBodyElement: HTMLElement, HTMLHeadElement: HTMLElement, HTMLHtmlElement: HTMLElement, HTMLUListElement: HTMLElement, HTMLLIElement: HTMLElement, HTMLTableElement: HTMLElement,
  DocumentFragment, Document, HTMLDocument: Document, TreeWalker, NodeFilter, DOMTokenList, CSSStyleDeclaration, DOMRect, DOMRectReadOnly: DOMRect, Attr, NamedNodeMap,
  Option: HTMLOptionElement, Image: HTMLImageElement, Audio: HTMLAudioElement });
G.__dom = { parseDocument, parseFragment, serialize, decode, walkEl, dirty, createElement, reportError, get MUT() { return MUT; } };
})();
