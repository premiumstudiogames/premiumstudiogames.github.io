// CSS selectors: parsed once (cached), matched right to left. Used by querySelector / matches / closest and by the cascade.
(() => {
const G = globalThis;
const cache = new Map();
// a selector list -> [complex], complex = [{c: compound, comb: ' ' | '>' | '+' | '~' (to the one before)}...] (left to right), with specificity and pseudo-element
function parse(text) {
  let r = cache.get(text); if (r) return r; r = parseList(String(text)); if (cache.size > 20000) cache.clear(); cache.set(text, r); return r; }
function parseList(s) {
  const out = []; let i = 0; const n = s.length;
  const ws = () => { while (i < n && /\s/.test(s[i])) i++; };
  const ident = () => { let j = i; while (j < n && (/[\w-]/.test(s[j]) || s.charCodeAt(j) > 127 || s[j] === '\\')) { if (s[j] === '\\') j++; j++; } const r = s.slice(i, j).replace(/\\(.)/g, '$1'); i = j; return r; };
  const until = close => { let d = 1, j = i; for (; j < n; j++) { if (s[j] === '(') d++; else if (s[j] === ')') { if (--d === 0) break; } else if (s[j] === '"' || s[j] === "'") { const q = s[j]; j++; while (j < n && s[j] !== q) j++; } } const r = s.slice(i, j); i = j + 1; return r; };
  let complex = [], comp = newComp(), comb = null;
  const flush = () => { if (comp.any) { complex.push({ c: comp, comb }); } comp = newComp(); comb = null; };
  while (i < n) {
    const ch = s[i];
    if (/\s/.test(ch)) { ws(); if (i < n && !/[>+~,]/.test(s[i]) && comp.any) { flush(); comb = ' '; } continue; }
    if (ch === ',') { flush(); if (complex.length) out.push(finish(complex)); complex = []; i++; ws(); continue; }
    if (ch === '>' || ch === '+' || ch === '~') { if (comp.any) flush(); comb = ch; i++; ws(); continue; }
    if (ch === '*') { comp.any = true; i++; continue; }
    if (ch === '#') { i++; comp.id = ident(); comp.any = true; continue; }
    if (ch === '.') { i++; comp.cls.push(ident()); comp.any = true; continue; }
    if (ch === '[') { i++; ws(); const name = ident().toLowerCase(); ws(); let op = null, val = null, ci = false;
      if (s[i] !== ']') { const m = /^([~|^$*]?=)/.exec(s.slice(i, i + 2)); if (m) { op = m[1]; i += op.length; ws(); if (s[i] === '"' || s[i] === "'") { const q = s[i]; const e = s.indexOf(q, i + 1); val = s.slice(i + 1, e); i = e + 1; } else val = ident(); ws(); if (/[iI]/.test(s[i]) && s[i + 1] !== '=') { ci = true; i++; ws(); } } }
      while (i < n && s[i] !== ']') i++; i++; comp.attr.push({ name, op, val, ci }); comp.any = true; continue; }
    if (ch === ':') { let el = false; i++; if (s[i] === ':') { el = true; i++; } const name = ident().toLowerCase(); let arg = null; if (s[i] === '(') { i++; arg = until(); }
      if (el || name === 'before' || name === 'after' || name === 'first-line' || name === 'first-letter' || name === 'placeholder' || name === 'selection' || name === 'marker' || name.startsWith('-webkit-') || name.startsWith('-moz-') || name === 'backdrop' || name === 'file-selector-button') comp.pe = name;
      else comp.ps.push(pseudo(name, arg)); comp.any = true; continue; }
    if (/[\w-]/.test(ch) || s.charCodeAt(i) > 127) { comp.tag = ident().toLowerCase(); comp.any = true; continue; }
    i++;   // unknown: skip
  }
  flush(); if (complex.length) out.push(finish(complex));
  return out; }
function newComp() { return { tag: null, id: null, cls: [], attr: [], ps: [], pe: null, any: false }; }
function pseudo(name, arg) {
  const p = { name, arg };
  if (name === 'not' || name === 'is' || name === 'where' || name === 'matches' || name === 'has' || name === '-webkit-any') p.list = parseList(arg || '');
  else if (/^nth-(child|of-type|last-child|last-of-type)$/.test(name)) p.ab = nth(arg || '');
  return p; }
function nth(a) { a = a.trim().toLowerCase(); let of = null; const m0 = /\s+of\s+(.*)$/.exec(a); if (m0) { of = parseList(m0[1]); a = a.slice(0, m0.index); }
  if (a === 'odd') return [2, 1, of]; if (a === 'even') return [2, 0, of]; const m = /^([+-]?\d*)?n\s*([+-]\s*\d+)?$/.exec(a.replace(/\s+/g, ' '));
  if (m) { const A = m[1] === undefined || m[1] === '' || m[1] === '+' ? 1 : m[1] === '-' ? -1 : +m[1]; const B = m[2] ? +m[2].replace(/\s/g, '') : 0; return [A, B, of]; } return [0, +a || 0, of]; }
function finish(list) { // specificity [ids, classes, tags]
  let a = 0, b = 0, c = 0; let pe = null;
  const spec = comp => { if (comp.id) a++; b += comp.cls.length + comp.attr.length; for (const p of comp.ps) { if (p.name === 'where') continue; if (p.list) { let best = [0, 0, 0]; for (const x of p.list) { const s = x.spec; if (s[0] > best[0] || (s[0] === best[0] && (s[1] > best[1] || (s[1] === best[1] && s[2] > best[2])))) best = s; } a += best[0]; b += best[1]; c += best[2]; } else b++; } if (comp.tag) c++; if (comp.pe) c++; };
  for (const x of list) { spec(x.c); if (x.c.pe) pe = x.c.pe; }
  return { parts: list, spec: [a, b, c], specN: a * 1e6 + b * 1e3 + c, pe, key: keyOf(list[list.length - 1].c) }; }
// the rightmost compound's best key, for rule buckets: '#id', '.class', 'tag' or '*'
function keyOf(c) { if (c.id) return '#' + c.id; if (c.cls.length) return '.' + c.cls[0]; if (c.tag) return c.tag; return '*'; }

// ---- matching
const st = { hover: null, active: null, focus: null, focusVisible: false };
function hasClass(el, c) { const v = el._attrs.get('class'); if (!v) return false; if (v === c) return true; const i = v.indexOf(c); if (i < 0) return false;
  const l = c.length; let k = i; while (k >= 0) { if ((k === 0 || /\s/.test(v[k - 1])) && (k + l === v.length || /\s/.test(v[k + l]))) return true; k = v.indexOf(c, k + 1); } return false; }
function matchCompound(el, c) {
  if (c.tag && c.tag !== '*' && el.localName !== c.tag) return false;
  if (c.id && el._attrs.get('id') !== c.id) return false;
  for (const k of c.cls) if (!hasClass(el, k)) return false;
  for (const a of c.attr) { const v = el.getAttribute(a.name); if (v === null) return false; if (!a.op) continue; let x = v, y = a.val; if (a.ci) { x = x.toLowerCase(); y = y.toLowerCase(); }
    switch (a.op) { case '=': if (x !== y) return false; break; case '~=': if (!x.split(/\s+/).includes(y)) return false; break; case '|=': if (x !== y && !x.startsWith(y + '-')) return false; break;
      case '^=': if (!y || !x.startsWith(y)) return false; break; case '$=': if (!y || !x.endsWith(y)) return false; break; case '*=': if (!y || !x.includes(y)) return false; break; } }
  for (const p of c.ps) if (!matchPseudo(el, p)) return false;
  return true; }
function elIndex(el, ofType, last, of) { const p = el.parentNode; if (!p) return 1; const sib = p.childNodes; let k = 0;
  if (!last) { for (const s of sib) { if (s.nodeType !== 1) continue; if (ofType && s.localName !== el.localName) continue; if (of && !matchList(s, of)) continue; k++; if (s === el) return k; } }
  else { for (let i = sib.length - 1; i >= 0; i--) { const s = sib[i]; if (s.nodeType !== 1) continue; if (ofType && s.localName !== el.localName) continue; if (of && !matchList(s, of)) continue; k++; if (s === el) return k; } }
  return k; }
const nthOk = (i, [A, B]) => A === 0 ? i === B : (i - B) / A >= 0 && (i - B) % A === 0;
function matchPseudo(el, p) {
  switch (p.name) {
    case 'not': return !matchList(el, p.list); case 'is': case 'where': case 'matches': case '-webkit-any': return matchList(el, p.list);
    case 'has': return p.list.some(sel => { const rel = sel.parts[0].comb; let found = false; if (rel === '>' || !rel) { const walk = n => { for (const c of n.childNodes) { if (found) return; if (c.nodeType === 1) { if (matchSel(c, sel)) found = true; else if (rel !== '>') walk(c); } } }; walk(el); } return found; });
    case 'first-child': return elIndex(el, false, false) === 1; case 'last-child': return elIndex(el, false, true) === 1; case 'only-child': return elIndex(el, false, false) === 1 && elIndex(el, false, true) === 1;
    case 'first-of-type': return elIndex(el, true, false) === 1; case 'last-of-type': return elIndex(el, true, true) === 1; case 'only-of-type': return elIndex(el, true, false) === 1 && elIndex(el, true, true) === 1;
    case 'nth-child': return nthOk(elIndex(el, false, false, p.ab[2]), p.ab); case 'nth-last-child': return nthOk(elIndex(el, false, true, p.ab[2]), p.ab);
    case 'nth-of-type': return nthOk(elIndex(el, true, false), p.ab); case 'nth-last-of-type': return nthOk(elIndex(el, true, true), p.ab);
    case 'empty': return !el.childNodes.some(c => c.nodeType === 1 || (c.nodeType === 3 && c._d.length));
    case 'root': return el.parentNode && el.parentNode.nodeType === 9; case 'scope': return true;
    case 'hover': for (let n = st.hover; n; n = n.parentNode) if (n === el) return true; return false;
    case 'active': for (let n = st.active; n; n = n.parentNode) if (n === el) return true; return false;
    case 'focus': return G.document && G.document._focus === el; case 'focus-visible': return G.document && G.document._focus === el && st.focusVisible;
    case 'focus-within': { const f = G.document && G.document._focus; return !!f && el.contains(f); }
    case 'checked': return (el.localName === 'input' && el.checked) || (el.localName === 'option' && el.selected);
    case 'disabled': return /^(button|input|select|textarea|option|fieldset)$/.test(el.localName) && el.hasAttribute('disabled'); case 'enabled': return /^(button|input|select|textarea|option)$/.test(el.localName) && !el.hasAttribute('disabled');
    case 'placeholder-shown': return (el.localName === 'input' || el.localName === 'textarea') && el.hasAttribute('placeholder') && !el.value;
    case 'link': case 'any-link': return el.localName === 'a' && el.hasAttribute('href'); case 'visited': return false; case 'target': return false;
    case 'defined': return true; case 'required': return el.hasAttribute('required'); case 'optional': return !el.hasAttribute('required'); case 'valid': return true; case 'invalid': return false; case 'read-only': return el.hasAttribute('readonly'); case 'read-write': return !el.hasAttribute('readonly');
    case 'indeterminate': return !!el._ind; case 'open': return el.hasAttribute('open'); case 'modal': return false; case 'fullscreen': return G.document && G.document._fsEl === el;
    case 'lang': return (el.closest('[lang]') || { lang: '' }).lang.startsWith(p.arg || ''); case 'dir': return false;
    default: return false; } }
// a complex selector, right to left
function matchSel(el, sel) { const parts = sel.parts; return matchFrom(el, parts, parts.length - 1); }
function matchFrom(el, parts, k) {
  if (!matchCompound(el, parts[k].c)) return false; if (k === 0) return true;
  const comb = parts[k].comb;
  if (comb === '>') { const p = el.parentNode; return !!p && p.nodeType === 1 && matchFrom(p, parts, k - 1); }
  if (comb === ' ') { for (let p = el.parentNode; p && p.nodeType === 1; p = p.parentNode) if (matchFrom(p, parts, k - 1)) return true; return false; }
  if (comb === '+') { const p = el.previousElementSibling; return !!p && matchFrom(p, parts, k - 1); }
  if (comb === '~') { for (let p = el.previousElementSibling; p; p = p.previousElementSibling) if (matchFrom(p, parts, k - 1)) return true; return false; }
  return false; }
function matchList(el, list) { for (const s of list) if (!s.pe && matchSel(el, s)) return true; return false; }
function matches(el, text) { if (!el || el.nodeType !== 1) return false; return matchList(el, parse(text)); }
function qs(root, text, first) { const list = parse(text); const out = [];
  // fast path: #id
  if (list.length === 1 && list[0].parts.length === 1) { const c = list[0].parts[0].c; if (c.id && !c.tag && !c.cls.length && !c.attr.length && !c.ps.length && root.getElementById && root.nodeType === 9) { const e = root.getElementById(c.id); return first ? e : e ? [e] : []; } }
  const walk = n => { for (const c of n.childNodes) { if (c.nodeType !== 1) continue; if (matchList(c, list)) { out.push(c); if (first) return true; } if (walk(c)) return true; } return false; };
  walk(root); return first ? out[0] || null : out; }
G.__sel = { parse, matchSel, matchList, matchCompound, st, hasClass };
G.__qs = qs; G.__matches = matches;
})();
