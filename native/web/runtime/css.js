// CSS: style sheets (rules, @media, @keyframes, @supports), shorthands, the cascade, custom properties, computed values,
// transitions and animations. An element's computed style is el._cs (plain object, camelCase names, values parsed).
(() => {
const G = globalThis;
const camel = s => s.replace(/-([a-z])/g, (m, c) => c.toUpperCase());
// ---------------------------------------------------------------- parsing
function stripComments(s) { return s.replace(/\/\*[\s\S]*?\*\//g, ''); }
// split at top-level separators (not inside () or quotes)
function splitTop(s, sep) { const out = []; let d = 0, q = null, start = 0;
  for (let i = 0; i < s.length; i++) { const c = s[i]; if (q) { if (c === '\\') i++; else if (c === q) q = null; continue; } if (c === '"' || c === "'") q = c; else if (c === '(') d++; else if (c === ')') d--; else if (d === 0 && c === sep) { out.push(s.slice(start, i)); start = i + 1; } }
  out.push(s.slice(start)); return out; }
function splitSpaces(s) { const out = []; let d = 0, q = null, cur = '';
  for (let i = 0; i < s.length; i++) { const c = s[i]; if (q) { cur += c; if (c === q) q = null; continue; } if (c === '"' || c === "'") { q = c; cur += c; continue; } if (c === '(') d++; if (c === ')') d--;
    if (d === 0 && /\s/.test(c)) { if (cur) out.push(cur); cur = ''; } else if (d === 0 && c === '/' ) { if (cur) out.push(cur); out.push('/'); cur = ''; } else cur += c; }
  if (cur) out.push(cur); return out; }
// env(): the safe-area insets and the like are 0 on a computer screen; the fallback (or 0px) is used. It used to read as 0 for the
// whole calc() round it, so calc(env(safe-area-inset-bottom, 0px) + 66px) came out as 0 (things meant above the hotbar sat on it)
function envSub(v) { if (v.indexOf('env(') < 0) return v; let out = '', i = 0;
  for (;;) { const j = v.indexOf('env(', i); if (j < 0) { out += v.slice(i); break; } if (j > 0 && /[\w-]/.test(v[j - 1])) { out += v.slice(i, j + 4); i = j + 4; continue; }
    out += v.slice(i, j); let d = 1, k = j + 4; for (; k < v.length && d; k++) { if (v[k] === '(') d++; else if (v[k] === ')') d--; }
    const inner = v.slice(j + 4, k - 1), c = inner.indexOf(','); out += c < 0 ? '0px' : envSub(inner.slice(c + 1).trim()); i = k; }
  return out; }
function parseDecls(text) { const out = [];
  for (let part of splitTop(text, ';')) { const c = part.indexOf(':'); if (c < 0) continue; const name = part.slice(0, c).trim(); let v = envSub(part.slice(c + 1).trim()); if (!name) continue;
    let imp = false; const m = /!\s*important\s*$/i.exec(v); if (m) { imp = true; v = v.slice(0, m.index).trim(); } out.push([name.startsWith('--') ? name : name.toLowerCase(), v, imp]); }
  return out; }
// a style sheet -> { rules: [{sel, decls, media, order}], keyframes: {name: [...]}, }
let ORDER = 0;
function parseSheet(text, media0) { text = stripComments(text); const sheet = { rules: [], keyframes: {}, fontFaces: [] }; parseBlock(text, sheet, media0 || null); return sheet; }
function parseBlock(text, sheet, media) {
  let i = 0; const n = text.length;
  while (i < n) {
    while (i < n && /\s/.test(text[i])) i++; if (i >= n) break;
    if (text[i] === '@') {
      const m = /^@([\w-]+)\s*([^{;]*)/.exec(text.slice(i)); if (!m) { i++; continue; }
      const kw = m[1].toLowerCase(), pre = m[2].trim(); let j = i + m[0].length;
      if (text[j] === ';') { i = j + 1; continue; }
      const end = matchBrace(text, j); const inner = text.slice(j + 1, end); i = end + 1;
      if (kw === 'media') parseBlock(inner, sheet, media ? media + ' and ' + pre : pre);
      else if (kw === 'supports') { if (supports(pre)) parseBlock(inner, sheet, media); }
      else if (kw === 'keyframes' || kw === '-webkit-keyframes') sheet.keyframes[pre.replace(/["']/g, '')] = parseKeyframes(inner);
      else if (kw === 'font-face') sheet.fontFaces.push(Object.fromEntries(parseDecls(inner).map(d => [d[0], d[1]])));
      else if (kw === 'layer' || kw === 'container' || kw === 'document') parseBlock(inner, sheet, media);
      continue; }
    const b = text.indexOf('{', i); if (b < 0) break; const sel = text.slice(i, b).trim(); const end = matchBrace(text, b); const body = text.slice(b + 1, end); i = end + 1;
    // nested rules (CSS nesting) are rare: only declarations here
    const decls = []; for (const [k, v, imp] of parseDecls(body)) for (const [kk, vv] of expand(k, v)) decls.push([kk, vv, imp]);
    let list; try { list = G.__sel.parse(sel); } catch (e) { continue; }
    for (const s of list) sheet.rules.push({ sel: s, decls, media, order: ORDER++ });
  } }
function matchBrace(t, i) { let d = 0, q = null; for (let k = i; k < t.length; k++) { const c = t[k]; if (q) { if (c === '\\') k++; else if (c === q) q = null; continue; } if (c === '"' || c === "'") q = c; else if (c === '{') d++; else if (c === '}') { d--; if (d === 0) return k; } } return t.length; }
function parseKeyframes(inner) { const frames = []; let i = 0;
  while (i < inner.length) { const b = inner.indexOf('{', i); if (b < 0) break; const sel = inner.slice(i, b).trim(); const e = matchBrace(inner, b); const body = inner.slice(b + 1, e); i = e + 1;
    const decls = new Map(); let ease = null; for (const [k, v] of parseDecls(body)) { if (k === 'animation-timing-function') { ease = v; continue; } for (const [kk, vv] of expand(k, v)) decls.set(kk, vv); }
    for (const s of sel.split(',')) { const t = s.trim().toLowerCase(); const off = t === 'from' ? 0 : t === 'to' ? 1 : parseFloat(t) / 100; if (isFinite(off)) frames.push({ off, decls, ease }); } }
  frames.sort((a, b) => a.off - b.off); return frames; }
function supports(cond) { cond = cond.trim(); if (/^not\s/i.test(cond)) return !supports(cond.slice(3).replace(/^\s*\(|\)\s*$/g, ''));
  const m = /^\(?\s*([\w-]+)\s*:\s*([^)]*)\)?$/.exec(cond); if (m) return !/^(-webkit-|-moz-)/.test(m[1]) || /^-webkit-(backdrop-filter|mask|text-stroke)/.test(m[1]); return true; }

// ---------------------------------------------------------------- shorthands
const SIDES = ['top', 'right', 'bottom', 'left'];
const four = v => { const p = splitSpaces(v); return [p[0], p[1] ?? p[0], p[2] ?? p[0], p[3] ?? p[1] ?? p[0]]; };
const BSTYLES = new Set(['none', 'hidden', 'solid', 'dashed', 'dotted', 'double', 'groove', 'ridge', 'inset', 'outset']);
const isColorTok = t => /^(#|rgb|hsl|hwb|lab|lch|oklab|oklch|color\(|color-mix|var\()/.test(t) || NAMED.has(t.toLowerCase()) || t === 'currentColor' || t === 'currentcolor' || t === 'transparent';
const isLenTok = t => /^[-+]?(\d|\.\d)/.test(t) || /^(calc|min|max|clamp|var|env)\(/.test(t) || /^(thin|medium|thick)$/.test(t);
function borderParts(v) { let w = 'medium', s = 'none', c = 'currentcolor'; if (v === 'none' || v === '0') return ['0px', 'none', 'currentcolor'];
  for (const t of splitSpaces(v)) { if (BSTYLES.has(t)) s = t; else if (t.startsWith('var(')) { if (/width|w\b/.test(t)) w = t; else c = t; } else if (isLenTok(t)) w = t; else c = t; } return [w, s, c]; }
const PREFIX = { '-webkit-backdrop-filter': 'backdrop-filter', '-webkit-mask': 'mask', '-webkit-mask-image': 'mask-image', '-webkit-user-select': 'user-select', '-webkit-appearance': 'appearance', '-moz-appearance': 'appearance', '-webkit-box-sizing': 'box-sizing', '-webkit-transform': 'transform', '-webkit-transition': 'transition', '-webkit-animation': 'animation', '-webkit-font-smoothing': 'font-smoothing', '-webkit-line-clamp': 'line-clamp', '-webkit-text-stroke': 'text-stroke' };
function expand(n, v) {
  if (PREFIX[n]) n = PREFIX[n];
  if (n.startsWith('--')) return [[n, v]];
  if (/^(inherit|initial|unset|revert|revert-layer)$/.test(v) && LONG[n]) return LONG[n].map(k => [k, v]);
  if (v.includes('var(') && LONG[n]) return [[n, v]];   // a shorthand with var(): expanded when the variable is known
  switch (n) {
    case 'margin': case 'padding': { const f = four(v); return SIDES.map((s, i) => [n + '-' + s, f[i]]); }
    case 'inset': { const f = four(v); return SIDES.map((s, i) => [s, f[i]]); }
    case 'margin-inline': case 'padding-inline': case 'inset-inline': { const p = splitSpaces(v); const b = n === 'inset-inline' ? '' : n.split('-')[0] + '-'; return [[b + 'inline-start', p[0]], [b + 'inline-end', p[1] ?? p[0]]].map(([k, x]) => [n === 'inset-inline' ? 'inset-' + k : k, x]); }
    case 'margin-block': case 'padding-block': { const p = splitSpaces(v); const b = n.split('-')[0]; return [[b + '-top', p[0]], [b + '-bottom', p[1] ?? p[0]]]; }
    case 'margin-block-start': return [['margin-top', v]]; case 'margin-block-end': return [['margin-bottom', v]]; case 'padding-block-start': return [['padding-top', v]]; case 'padding-block-end': return [['padding-bottom', v]];
    case 'border': { const [w, s, c] = borderParts(v); const o = []; for (const sd of SIDES) o.push(['border-' + sd + '-width', w], ['border-' + sd + '-style', s], ['border-' + sd + '-color', c]); return o; }
    case 'border-top': case 'border-right': case 'border-bottom': case 'border-left': { const [w, s, c] = borderParts(v); return [[n + '-width', w], [n + '-style', s], [n + '-color', c]]; }
    case 'border-inline-start': case 'border-inline-end': { const [w, s, c] = borderParts(v); return [[n + '-width', w], [n + '-style', s], [n + '-color', c]]; }
    case 'border-width': case 'border-style': case 'border-color': { const f = four(v); const k = n.split('-')[1]; return SIDES.map((s, i) => ['border-' + s + '-' + k, f[i]]); }
    case 'border-radius': { const [a, b] = v.split('/'); const fa = four(a.trim()), fb = b ? four(b.trim()) : null; return ['top-left', 'top-right', 'bottom-right', 'bottom-left'].map((c, i) => ['border-' + c + '-radius', fb ? fa[i] + ' ' + fb[i] : fa[i]]); }
    case 'outline': { const [w, s, c] = borderParts(v); return [['outline-width', w], ['outline-style', s], ['outline-color', c]]; }
    case 'overflow': { const p = splitSpaces(v); return [['overflow-x', p[0]], ['overflow-y', p[1] ?? p[0]]]; }
    case 'gap': case 'grid-gap': { const p = splitSpaces(v); return [['row-gap', p[0]], ['column-gap', p[1] ?? p[0]]]; }
    case 'grid-row-gap': return [['row-gap', v]]; case 'grid-column-gap': return [['column-gap', v]];
    case 'flex': { const p = splitSpaces(v); if (v === 'none') return [['flex-grow', '0'], ['flex-shrink', '0'], ['flex-basis', 'auto']]; if (v === 'auto') return [['flex-grow', '1'], ['flex-shrink', '1'], ['flex-basis', 'auto']];
      if (v === 'initial') return [['flex-grow', '0'], ['flex-shrink', '1'], ['flex-basis', 'auto']];
      let g = '1', s = '1', b = '0%'; const nums = p.filter(t => /^[\d.]+$/.test(t)), other = p.filter(t => !/^[\d.]+$/.test(t)); if (nums[0] !== undefined) g = nums[0]; if (nums[1] !== undefined) s = nums[1]; if (other[0]) b = other[0];
      if (p.length === 1 && other.length === 1) { g = '1'; s = '1'; b = other[0]; } return [['flex-grow', g], ['flex-shrink', s], ['flex-basis', b]]; }
    case 'flex-flow': { const o = []; for (const t of splitSpaces(v)) { if (/wrap/.test(t)) o.push(['flex-wrap', t]); else o.push(['flex-direction', t]); } return o; }
    case 'place-items': { const p = splitSpaces(v); return [['align-items', p[0]], ['justify-items', p[1] ?? p[0]]]; }
    case 'place-content': { const p = splitSpaces(v); return [['align-content', p[0]], ['justify-content', p[1] ?? p[0]]]; }
    case 'place-self': { const p = splitSpaces(v); return [['align-self', p[0]], ['justify-self', p[1] ?? p[0]]]; }
    case 'grid-column': case 'grid-row': { const p = v.split('/').map(x => x.trim()); return [[n + '-start', p[0]], [n + '-end', p[1] ?? (p[0].startsWith('span') || /^\d/.test(p[0]) ? 'auto' : p[0])]]; }
    case 'grid-area': { const p = v.split('/').map(x => x.trim()); if (p.length === 1 && /^[a-z_-][\w-]*$/i.test(p[0]) && p[0] !== 'auto') return [['grid-area-name', p[0]]]; return [['grid-row-start', p[0]], ['grid-column-start', p[1] ?? 'auto'], ['grid-row-end', p[2] ?? 'auto'], ['grid-column-end', p[3] ?? 'auto']]; }
    case 'grid-template': { const p = v.split('/'); return [['grid-template-rows', p[0].trim()], ['grid-template-columns', (p[1] || 'none').trim()]]; }
    case 'grid': { const p = v.split('/'); return [['grid-template-rows', p[0].trim()], ['grid-template-columns', (p[1] || 'none').trim()]]; }
    case 'background': return expandBackground(v);
    case 'font': return expandFont(v);
    case 'transition': return expandList(v, ['transition-property', 'transition-duration', 'transition-timing-function', 'transition-delay'], tokTransition);
    case 'animation': return expandList(v, ['animation-name', 'animation-duration', 'animation-timing-function', 'animation-delay', 'animation-iteration-count', 'animation-direction', 'animation-fill-mode', 'animation-play-state'], tokAnimation);
    case 'text-decoration': return [['text-decoration-line', splitSpaces(v).find(t => /underline|overline|line-through|none/.test(t)) || 'none']];
    case 'list-style': return [['list-style-type', splitSpaces(v).find(t => !/inside|outside|url/.test(t)) || 'disc']];
    case 'columns': return [];
    case 'mask': case 'mask-image': return [['mask-image', v]];
    case 'text-stroke': { const p = splitSpaces(v); return [['text-stroke-width', p[0] || '0'], ['text-stroke-color', p[1] || 'currentcolor']]; }
    case 'word-wrap': return [['overflow-wrap', v]];
    case 'inset-inline-start': case 'inset-inline-end': case 'margin-inline-start': case 'margin-inline-end': case 'padding-inline-start': case 'padding-inline-end': return [[n, v]];
    default: return [[n, v]]; } }
const LONG = { margin: SIDES.map(s => 'margin-' + s), padding: SIDES.map(s => 'padding-' + s), inset: SIDES.slice(), border: [].concat(...SIDES.map(s => ['border-' + s + '-width', 'border-' + s + '-style', 'border-' + s + '-color'])),
  'border-radius': ['border-top-left-radius', 'border-top-right-radius', 'border-bottom-right-radius', 'border-bottom-left-radius'], 'border-width': SIDES.map(s => 'border-' + s + '-width'), 'border-color': SIDES.map(s => 'border-' + s + '-color'), 'border-style': SIDES.map(s => 'border-' + s + '-style'),
  background: ['background-color', 'background-image', 'background-position', 'background-size', 'background-repeat', 'background-clip', 'background-origin', 'background-attachment'], font: ['font-style', 'font-weight', 'font-size', 'line-height', 'font-family', 'font-variant'],
  flex: ['flex-grow', 'flex-shrink', 'flex-basis'], gap: ['row-gap', 'column-gap'], overflow: ['overflow-x', 'overflow-y'], transition: ['transition-property', 'transition-duration', 'transition-timing-function', 'transition-delay'],
  animation: ['animation-name', 'animation-duration', 'animation-timing-function', 'animation-delay', 'animation-iteration-count', 'animation-direction', 'animation-fill-mode', 'animation-play-state'], outline: ['outline-width', 'outline-style', 'outline-color'],
  'border-top': ['border-top-width', 'border-top-style', 'border-top-color'], 'border-right': ['border-right-width', 'border-right-style', 'border-right-color'], 'border-bottom': ['border-bottom-width', 'border-bottom-style', 'border-bottom-color'], 'border-left': ['border-left-width', 'border-left-style', 'border-left-color'],
  'grid-column': ['grid-column-start', 'grid-column-end'], 'grid-row': ['grid-row-start', 'grid-row-end'], 'grid-area': ['grid-row-start', 'grid-column-start', 'grid-row-end', 'grid-column-end'], 'place-items': ['align-items', 'justify-items'], 'flex-flow': ['flex-direction', 'flex-wrap'] };
function expandBackground(v) {
  if (v === 'none') return [['background-color', 'transparent'], ['background-image', 'none'], ['background-position', '0% 0%'], ['background-size', 'auto'], ['background-repeat', 'repeat']];
  const layers = splitTop(v, ','); const img = [], pos = [], size = [], rep = [], clip = [], origin = []; let color = 'transparent';
  layers.forEach((L, li) => { let im = 'none', ps = [], sz = 'auto', rp = 'repeat', cl = 'border-box', og = 'padding-box'; let afterSlash = false; const toks = splitSpaces(L.trim());
    for (let k = 0; k < toks.length; k++) { const t = toks[k];
      if (t === '/') { afterSlash = true; const s = []; while (k + 1 < toks.length && (isLenTok(toks[k + 1]) || /^(auto|cover|contain)$/.test(toks[k + 1]))) s.push(toks[++k]); sz = s.join(' ') || 'auto'; continue; }
      if (/^(url|linear-gradient|radial-gradient|repeating-linear-gradient|repeating-radial-gradient|conic-gradient|image-set|-webkit-)/.test(t) || (t.startsWith('var(') && /atlas|img|bg|tex|ico|pic/.test(t))) { im = t; continue; }
      if (/^(repeat|repeat-x|repeat-y|no-repeat|space|round)$/.test(t)) { rp = rp === 'repeat' || rp === t ? t : rp + ' ' + t; continue; }
      if (/^(border-box|padding-box|content-box|text)$/.test(t)) { if (cl === 'border-box' && og === 'padding-box') { og = t; cl = t; } else cl = t; continue; }
      if (/^(fixed|scroll|local)$/.test(t)) continue;
      if (/^(left|right|top|bottom|center)$/.test(t) || isLenTok(t) && !t.startsWith('var(')) { ps.push(t); continue; }
      if (li === layers.length - 1) color = t; }
    img.push(im); pos.push(ps.length ? ps.join(' ') : '0% 0%'); size.push(sz); rep.push(rp); clip.push(cl); origin.push(og); });
  return [['background-color', color], ['background-image', img.join(', ')], ['background-position', pos.join(', ')], ['background-size', size.join(', ')], ['background-repeat', rep.join(', ')], ['background-clip', clip.join(', ')], ['background-origin', origin.join(', ')]]; }
function expandFont(v) {
  const sys = /^(caption|icon|menu|message-box|small-caption|status-bar)$/.test(v); if (sys) return [['font-family', 'sans-serif']];
  const toks = splitSpaces(v); let style = 'normal', weight = 'normal', variant = 'normal', size = 'medium', lh = 'normal', fam = 'sans-serif'; let k = 0;
  for (; k < toks.length; k++) { const t = toks[k]; if (/^(italic|oblique)$/.test(t)) style = t; else if (/^(bold|bolder|lighter|\d{3})$/.test(t)) weight = t; else if (t === 'small-caps') variant = t; else if (t === 'normal') continue; else break; }
  if (k < toks.length) { size = toks[k++]; if (toks[k] === '/') { lh = toks[k + 1]; k += 2; } }
  if (k < toks.length) { const i = v.indexOf(toks[k], v.indexOf(size) + size.length); fam = i >= 0 ? v.slice(i).trim() : toks.slice(k).join(' '); }
  return [['font-style', style], ['font-variant', variant], ['font-weight', weight], ['font-size', size], ['line-height', lh], ['font-family', fam]]; }
function expandList(v, names, tok) { const cols = names.map(() => []); for (const item of splitTop(v, ',')) { const r = tok(splitSpaces(item.trim())); names.forEach((n, i) => cols[i].push(r[i])); } return names.map((n, i) => [n, cols[i].join(', ')]); }
const isTime = t => /^[-+]?[\d.]+m?s$/.test(t);
const isEase = t => /^(ease|ease-in|ease-out|ease-in-out|linear|step-start|step-end|cubic-bezier\(|steps\(|linear\()/.test(t);
function tokTransition(t) { let prop = 'all', dur = '0s', ease = 'ease', delay = '0s', times = 0; for (const x of t) { if (isTime(x)) { if (times++ === 0) dur = x; else delay = x; } else if (isEase(x)) ease = x; else prop = x; } return [prop, dur, ease, delay]; }
function tokAnimation(t) { let name = 'none', dur = '0s', ease = 'ease', delay = '0s', count = '1', dir = 'normal', fill = 'none', play = 'running', times = 0;
  for (const x of t) { if (isTime(x)) { if (times++ === 0) dur = x; else delay = x; } else if (isEase(x)) ease = x; else if (/^(infinite|[\d.]+)$/.test(x)) count = x; else if (/^(normal|reverse|alternate|alternate-reverse)$/.test(x)) dir = x;
    else if (/^(none|forwards|backwards|both)$/.test(x) && name !== 'none' || /^(forwards|backwards|both)$/.test(x)) fill = x; else if (/^(running|paused)$/.test(x)) play = x; else name = x; }
  return [name, dur, ease, delay, count, dir, fill, play]; }
// reading a shorthand back from longhands (style.getPropertyValue('margin'))
function shorthandGet(m, n) { const L = LONG[n]; if (!L) return ''; const vals = L.map(k => m.get(k)); if (vals.some(x => x === undefined)) return ''; if (n === 'margin' || n === 'padding' || n === 'inset' || n === 'border-radius') { const [a, b, c, d] = vals; if (a === b && b === c && c === d) return a; if (a === c && b === d) return a + ' ' + b; return vals.join(' '); } return vals.join(' '); }

// ---------------------------------------------------------------- properties
// [name, inherited, initial]
const PROPS = [
 ['display', 0, 'inline'], ['position', 0, 'static'], ['top', 0, 'auto'], ['right', 0, 'auto'], ['bottom', 0, 'auto'], ['left', 0, 'auto'], ['inset-inline-start', 0, ''], ['inset-inline-end', 0, ''], ['z-index', 0, 'auto'], ['float', 0, 'none'], ['clear', 0, 'none'],
 ['width', 0, 'auto'], ['height', 0, 'auto'], ['min-width', 0, 'auto'], ['min-height', 0, 'auto'], ['max-width', 0, 'none'], ['max-height', 0, 'none'], ['box-sizing', 0, 'content-box'], ['aspect-ratio', 0, 'auto'],
 ['margin-top', 0, '0'], ['margin-right', 0, '0'], ['margin-bottom', 0, '0'], ['margin-left', 0, '0'], ['margin-inline-start', 0, ''], ['margin-inline-end', 0, ''],
 ['padding-top', 0, '0'], ['padding-right', 0, '0'], ['padding-bottom', 0, '0'], ['padding-left', 0, '0'], ['padding-inline-start', 0, ''], ['padding-inline-end', 0, ''],
 ['border-top-width', 0, 'medium'], ['border-right-width', 0, 'medium'], ['border-bottom-width', 0, 'medium'], ['border-left-width', 0, 'medium'],
 ['border-top-style', 0, 'none'], ['border-right-style', 0, 'none'], ['border-bottom-style', 0, 'none'], ['border-left-style', 0, 'none'],
 ['border-top-color', 0, 'currentcolor'], ['border-right-color', 0, 'currentcolor'], ['border-bottom-color', 0, 'currentcolor'], ['border-left-color', 0, 'currentcolor'],
 ['border-inline-start-width', 0, ''], ['border-inline-start-style', 0, ''], ['border-inline-start-color', 0, ''], ['border-inline-end-width', 0, ''], ['border-inline-end-style', 0, ''], ['border-inline-end-color', 0, ''],
 ['border-top-left-radius', 0, '0'], ['border-top-right-radius', 0, '0'], ['border-bottom-right-radius', 0, '0'], ['border-bottom-left-radius', 0, '0'],
 ['outline-width', 0, 'medium'], ['outline-style', 0, 'none'], ['outline-color', 0, 'currentcolor'], ['outline-offset', 0, '0'],
 ['overflow-x', 0, 'visible'], ['overflow-y', 0, 'visible'], ['text-overflow', 0, 'clip'], ['line-clamp', 0, 'none'], ['scrollbar-width', 0, 'auto'], ['scrollbar-color', 1, 'auto'], ['scrollbar-gutter', 0, 'auto'],
 ['flex-direction', 0, 'row'], ['flex-wrap', 0, 'nowrap'], ['flex-grow', 0, '0'], ['flex-shrink', 0, '1'], ['flex-basis', 0, 'auto'], ['order', 0, '0'],
 ['justify-content', 0, 'normal'], ['align-items', 0, 'normal'], ['align-self', 0, 'auto'], ['align-content', 0, 'normal'], ['justify-items', 0, 'legacy'], ['justify-self', 0, 'auto'], ['row-gap', 0, 'normal'], ['column-gap', 0, 'normal'],
 ['grid-template-columns', 0, 'none'], ['grid-template-rows', 0, 'none'], ['grid-template-areas', 0, 'none'], ['grid-auto-flow', 0, 'row'], ['grid-auto-rows', 0, 'auto'], ['grid-auto-columns', 0, 'auto'],
 ['grid-column-start', 0, 'auto'], ['grid-column-end', 0, 'auto'], ['grid-row-start', 0, 'auto'], ['grid-row-end', 0, 'auto'], ['grid-area-name', 0, ''],
 ['background-color', 0, 'transparent'], ['background-image', 0, 'none'], ['background-position', 0, '0% 0%'], ['background-size', 0, 'auto'], ['background-repeat', 0, 'repeat'], ['background-clip', 0, 'border-box'], ['background-origin', 0, 'padding-box'], ['background-attachment', 0, 'scroll'],
 ['box-shadow', 0, 'none'], ['opacity', 0, '1'], ['transform', 0, 'none'], ['transform-origin', 0, '50% 50%'], ['transform-style', 0, 'flat'], ['perspective', 0, 'none'], ['perspective-origin', 0, '50% 50%'], ['backface-visibility', 0, 'visible'], ['translate', 0, 'none'], ['scale', 0, 'none'], ['rotate', 0, 'none'],
 ['filter', 0, 'none'], ['backdrop-filter', 0, 'none'], ['mix-blend-mode', 0, 'normal'], ['clip-path', 0, 'none'], ['mask-image', 0, 'none'], ['isolation', 0, 'auto'], ['contain', 0, 'none'], ['will-change', 0, 'auto'],
 ['transition-property', 0, 'all'], ['transition-duration', 0, '0s'], ['transition-timing-function', 0, 'ease'], ['transition-delay', 0, '0s'],
 ['animation-name', 0, 'none'], ['animation-duration', 0, '0s'], ['animation-timing-function', 0, 'ease'], ['animation-delay', 0, '0s'], ['animation-iteration-count', 0, '1'], ['animation-direction', 0, 'normal'], ['animation-fill-mode', 0, 'none'], ['animation-play-state', 0, 'running'],
 ['content', 0, 'normal'], ['object-fit', 0, 'fill'], ['object-position', 0, '50% 50%'], ['vertical-align', 0, 'baseline'], ['table-layout', 0, 'auto'], ['zoom', 0, '1'], ['appearance', 0, 'auto'], ['resize', 0, 'none'], ['text-decoration-line', 0, 'none'],
 ['touch-action', 0, 'auto'], ['user-select', 0, 'auto'], ['overscroll-behavior', 0, 'auto'], ['writing-mode', 1, 'horizontal-tb'],
 // inherited
 ['color', 1, 'canvastext'], ['font-family', 1, 'sans-serif'], ['font-size', 1, 'medium'], ['font-weight', 1, 'normal'], ['font-style', 1, 'normal'], ['font-variant', 1, 'normal'], ['line-height', 1, 'normal'], ['letter-spacing', 1, 'normal'], ['word-spacing', 1, 'normal'],
 ['text-align', 1, 'start'], ['text-transform', 1, 'none'], ['text-shadow', 1, 'none'], ['text-indent', 1, '0'], ['white-space', 1, 'normal'], ['word-break', 1, 'normal'], ['overflow-wrap', 1, 'normal'], ['direction', 1, 'ltr'], ['visibility', 1, 'visible'],
 ['cursor', 1, 'auto'], ['pointer-events', 1, 'auto'], ['list-style-type', 1, 'disc'], ['image-rendering', 1, 'auto'], ['font-variant-numeric', 1, 'normal'], ['accent-color', 1, 'auto'], ['caret-color', 1, 'auto'], ['text-wrap', 1, 'wrap'],
 ['text-stroke-width', 1, '0'], ['text-stroke-color', 1, 'currentcolor'], ['tab-size', 1, '8'], ['font-smoothing', 1, 'auto'], ['color-scheme', 1, 'normal'], ['hyphens', 1, 'manual'], ['quotes', 1, 'auto'] ];
const META = new Map(PROPS.map(([n, inh, ini]) => [n, { n, c: camel(n), inh: !!inh, ini }]));
const INHERITED = PROPS.filter(p => p[1]).map(p => p[0]);

// ---------------------------------------------------------------- values
const NAMED = new Set(['black', 'white', 'red', 'green', 'lime', 'blue', 'yellow', 'cyan', 'aqua', 'magenta', 'fuchsia', 'gray', 'grey', 'silver', 'maroon', 'olive', 'navy', 'purple', 'teal', 'orange', 'gold', 'pink', 'brown', 'transparent', 'darkgray', 'darkgrey', 'lightgray', 'lightgrey', 'dimgray',
  'darkred', 'darkgreen', 'darkblue', 'skyblue', 'crimson', 'coral', 'tomato', 'khaki', 'beige', 'tan', 'chocolate', 'sienna', 'saddlebrown', 'firebrick', 'indigo', 'violet', 'orchid', 'salmon', 'turquoise', 'ivory', 'wheat', 'lavender', 'steelblue', 'royalblue', 'forestgreen', 'seagreen', 'slategray', 'lightblue',
  'lightgreen', 'yellowgreen', 'orangered', 'deepskyblue', 'dodgerblue', 'hotpink', 'darkorange', 'goldenrod', 'peru', 'limegreen', 'midnightblue', 'darkslategray', 'whitesmoke', 'gainsboro', 'currentcolor', 'canvastext', 'canvas', 'rebeccapurple', 'mintcream', 'honeydew', 'aliceblue', 'linen', 'snow', 'seashell']);
const colorCache = new Map();
function color(v, cur) { if (v === 'currentcolor' || v === 'currentColor') return cur || [0, 0, 0, 1]; if (v === 'canvastext') return [0, 0, 0, 1]; if (v === 'canvas') return [1, 1, 1, 1];
  let c = colorCache.get(v); if (c) return c;
  if (/^color-mix\(/i.test(v)) { c = colorMix(v, cur); } else c = G.parseCssColor ? G.parseCssColor(v) : null;
  if (!c) c = [0, 0, 0, 0]; if (colorCache.size > 8000) colorCache.clear(); colorCache.set(v, c); return c; }
function colorMix(v, cur) { const inner = v.slice(v.indexOf('(') + 1, v.lastIndexOf(')')); const parts = splitTop(inner, ',').map(s => s.trim()); const take = s => { const m = /^(.*?)\s+([\d.]+)%$/.exec(s); return m ? [color(m[1], cur), +m[2] / 100] : [color(s, cur), null]; };
  const [a, pa] = take(parts[1] || 'black'), [b, pb] = take(parts[2] || 'white'); let wa = pa ?? (pb != null ? 1 - pb : .5); const wb = 1 - wa; return [a[0] * wa + b[0] * wb, a[1] * wa + b[1] * wb, a[2] * wa + b[2] * wb, a[3] * wa + b[3] * wb]; }
// lengths: a number (px), or {pct, px} (pct of the basis + px), or {fn: basis => px}; 'auto' / 'none' stay strings
const UNITS = { px: 1, pt: 4 / 3, pc: 16, in: 96, cm: 96 / 2.54, mm: 96 / 25.4, q: 96 / 101.6 };
function lengthOf(v, ctx) {   // ctx: {em, rem, vw, vh}
  if (typeof v === 'number') return v; v = String(v).trim();
  if (v === '0' || v === '') return 0;
  const m = /^([-+]?(?:\d*\.\d+|\d+)(?:e[-+]?\d+)?)([a-z%]*)$/i.exec(v);
  if (m) { const x = +m[1], u = m[2].toLowerCase(); if (!u) return x; if (u === '%') return { pct: x, px: 0 }; return x * unit(u, ctx); }
  if (/^(calc|min|max|clamp|-webkit-calc)\(/i.test(v)) return calcOf(v, ctx);
  if (v === 'thin') return 1; if (v === 'medium') return 3; if (v === 'thick') return 5;
  if (/^env\(/.test(v)) { const f = splitTop(v.slice(4, -1), ',')[1]; return f ? lengthOf(f.trim(), ctx) : 0; }
  return v; }
function unit(u, c) { switch (u) { case 'em': return c.em; case 'rem': return c.rem; case 'ex': return c.em * .5; case 'ch': return c.em * .55; case 'vw': case 'svw': case 'lvw': case 'dvw': return c.vw / 100; case 'vh': case 'svh': case 'lvh': case 'dvh': return c.vh / 100;
  case 'vmin': return Math.min(c.vw, c.vh) / 100; case 'vmax': return Math.max(c.vw, c.vh) / 100; case 'cqw': case 'cqi': return c.vw / 100; case 'cqh': case 'cqb': return c.vh / 100; case 'lh': return c.em * 1.2; case 'deg': return 1; case 's': return 1; case 'ms': return 1; default: return UNITS[u] || 1; } }
// calc(): a small expression tree, evaluated with the basis
function calcOf(v, ctx) { let i = 0; const s = v; const ws = () => { while (/\s/.test(s[i])) i++; };
  const expr = () => { let a = term(); for (;;) { ws(); const c = s[i]; if (c === '+' || c === '-') { i++; const b = term(); const A = a, B = b; a = c === '+' ? (x => A(x) + B(x)) : (x => A(x) - B(x)); } else return a; } };
  const term = () => { let a = factor(); for (;;) { ws(); const c = s[i]; if (c === '*' || c === '/') { i++; const b = factor(); const A = a, B = b; a = c === '*' ? (x => A(x) * B(x)) : (x => A(x) / B(x)); } else return a; } };
  const factor = () => { ws(); if (s[i] === '(') { i++; const e = expr(); ws(); i++; return e; }
    const f = /^(calc|min|max|clamp|-webkit-calc)\(/i.exec(s.slice(i)); if (f) { i += f[0].length; const args = []; for (;;) { args.push(expr()); ws(); if (s[i] === ',') { i++; continue; } i++; break; }
      const k = f[1].toLowerCase(); if (k === 'calc' || k === '-webkit-calc') return args[0]; if (k === 'min') return x => Math.min(...args.map(a => a(x))); if (k === 'max') return x => Math.max(...args.map(a => a(x))); return x => Math.min(Math.max(args[0](x), args[1](x)), args[2](x)); }
    const m = /^([-+]?(?:\d*\.\d+|\d+)(?:e[-+]?\d+)?)([a-z%]*)/i.exec(s.slice(i)); if (m) { i += m[0].length; const n = +m[1], u = m[2].toLowerCase(); if (u === '%') return x => n * x / 100; if (!u) return () => n; const k = n * unit(u, ctx); return () => k; }
    const w = /^[a-z-]+/i.exec(s.slice(i)); if (w) { i += w[0].length; const k = w[0].toLowerCase(); const c = k === 'pi' ? Math.PI : k === 'e' ? Math.E : k === 'infinity' ? 1e9 : 0; return () => c; }
    i++; return () => 0; };
  let fn; try { fn = expr(); } catch (e) { return 0; }
  const a = fn(0), b = fn(100); if (Math.abs(a - b) < 1e-9 && Math.abs(fn(37) - a) < 1e-9) return a;   // no percentage in it
  const lin = Math.abs((fn(200) - b) - (b - a)) < 1e-6; if (lin) return { pct: b - a, px: a };   // linear: pct of the basis + px
  return { fn, src: v }; }
function len(v, basis) { if (typeof v === 'number') return v; if (!v || typeof v === 'string') return 0; if (v.fn) return v.fn(basis || 0); return (v.pct * (basis || 0)) / 100 + (v.px || 0); }
const isAuto = v => v === 'auto' || v === undefined || v === null || v === '';
const hasPct = v => v && typeof v === 'object';
function timeOf(t) { t = String(t).trim(); const m = /^([-+]?[\d.]+)(m?s)$/.exec(t); return m ? +m[1] * (m[2] === 'ms' ? 1 : 1000) : 0; }
// var(): substituted before parsing; vars is the element's custom property map
function subVars(v, vars, depth) { if (v.indexOf('var(') < 0) return v; depth = depth || 0; if (depth > 16) return '';
  let out = '', i = 0; for (;;) { const j = v.indexOf('var(', i); if (j < 0) { out += v.slice(i); break; } out += v.slice(i, j); let d = 1, k = j + 4; for (; k < v.length && d; k++) { if (v[k] === '(') d++; else if (v[k] === ')') d--; }
    const inner = v.slice(j + 4, k - 1); const c = inner.indexOf(','); const name = (c < 0 ? inner : inner.slice(0, c)).trim(); const fb = c < 0 ? null : inner.slice(c + 1).trim();
    let val = vars ? vars.get(name) : undefined; if (val === undefined || val === 'initial') { if (fb === null) return null; val = fb; }
    const r = subVars(val, vars, depth + 1); if (r === null) return null; out += r; i = k; }
  return out; }

// ---------------------------------------------------------------- the style sheets of the page
const sheets = []; let RULES = null, KEYFRAMES = {}, mediaCache = new Map(), sheetsVer = 0;
const index = { id: new Map(), cls: new Map(), tag: new Map(), any: [] };
// the page's sheets: every <style> and <link rel=stylesheet> in document order (parsed once per text)
function collectSheets() { const out = sheets.filter(s => s.ua); const d = G.document; if (!d) return out;
  for (const el of d.querySelectorAll('style, link')) { if (el.localName === 'link') { if (!/(^|\s)stylesheet(\s|$)/i.test(el.getAttribute('rel') || '') || el.disabled) continue;
      const href = el.getAttribute('href') || ''; if (el._sheetHref !== href) { el._sheetHref = href; el._sheet = null; try { const b = G.__pwRead(new URL(href, G.location.href).href); if (b) el._sheet = parseSheet(G.__host.utf8decode(b), el.getAttribute('media')); } catch (e) {} } if (el._sheet) out.push(el._sheet); continue; }
    if (el.disabled) continue; const t = el.textContent; if (el._sheetText !== t || el._sheetMedia !== el.getAttribute('media')) { el._sheetText = t; el._sheetMedia = el.getAttribute('media'); el._sheet = parseSheet(t, el.getAttribute('media')); } out.push(el._sheet); }
  return out; }
function rebuild() { RULES = []; KEYFRAMES = {}; for (const s of collectSheets()) { RULES.push(...s.rules); Object.assign(KEYFRAMES, s.keyframes); } reindex(); sheetsVer++; }
function reindex() { index.id.clear(); index.cls.clear(); index.tag.clear(); index.any = []; mediaCache.clear();
  for (const r of RULES) { if (r.media && !mediaOk(r.media)) continue; const k = r.sel.key; let map, key;
    if (k[0] === '#') { map = index.id; key = k.slice(1); } else if (k[0] === '.') { map = index.cls; key = k.slice(1); } else if (k !== '*') { map = index.tag; key = k; } else { index.any.push(r); continue; }
    let a = map.get(key); if (!a) map.set(key, a = []); a.push(r); } }
function mediaOk(q) { let r = mediaCache.get(q); if (r !== undefined) return r; r = evalMedia(q); mediaCache.set(q, r); return r; }
function evalMedia(q) { q = q.trim().toLowerCase(); if (!q || q === 'all' || q === 'screen') return true; if (q === 'print') return false;
  return splitTop(q, ',').some(part => { part = part.trim(); let neg = false; if (part.startsWith('not ')) { neg = true; part = part.slice(4); } if (part.startsWith('only ')) part = part.slice(5);
    const conds = part.split(/\s+and\s+/); const ok = conds.every(c => { c = c.trim(); if (c === 'screen' || c === 'all') return true; if (c === 'print') return false; const m = /^\(\s*([\w-]+)\s*(?::\s*(.+?))?\s*\)$/.exec(c); if (!m) return true; return feature(m[1], m[2]); }); return neg ? !ok : ok; }); }
function feature(f, v) { const W = G.innerWidth, H = G.innerHeight, ctx = { em: 16, rem: 16, vw: W, vh: H }; const L = x => len(lengthOf(x, ctx), 0);
  switch (f) { case 'max-width': return W <= L(v); case 'min-width': return W >= L(v); case 'max-height': return H <= L(v); case 'min-height': return H >= L(v); case 'width': return W === L(v); case 'height': return H === L(v);
    case 'orientation': return v === 'landscape' ? W >= H : W < H; case 'hover': return v !== 'none'; case 'any-hover': return v !== 'none'; case 'pointer': return v === 'fine'; case 'any-pointer': return v !== 'none';
    case 'prefers-reduced-motion': return v === 'no-preference'; case 'prefers-color-scheme': return v === 'light'; case 'display-mode': return v === 'fullscreen' ? !!G.document._fsEl : v === 'browser';
    case 'min-aspect-ratio': { const [a, b] = v.split('/').map(Number); return W / H >= a / (b || 1); } case 'max-aspect-ratio': { const [a, b] = v.split('/').map(Number); return W / H <= a / (b || 1); }
    case 'min-resolution': return true; case 'max-resolution': return true; case '-webkit-min-device-pixel-ratio': return (G.devicePixelRatio || 1) >= +v; case 'forced-colors': return v === 'none'; case 'prefers-contrast': return v === 'no-preference';
    default: return true; } }

// ---------------------------------------------------------------- the cascade
const UA = `html,body,div,p,ul,ol,li,h1,h2,h3,h4,h5,h6,section,header,footer,nav,main,article,aside,figure,figcaption,form,fieldset,details,summary,dialog,pre,blockquote,hr,table,address,legend,dl,dt,dd,menu,canvas[hidden],template{display:block}
head,script,style,title,meta,link,template,[hidden]{display:none}
html{font-size:16px;line-height:normal;color:black;font-family:sans-serif}
body{margin:8px} p{margin:1em 0} h1{font-size:2em;margin:.67em 0;font-weight:bold} h2{font-size:1.5em;margin:.83em 0;font-weight:bold} h3{font-size:1.17em;margin:1em 0;font-weight:bold} h4{margin:1.33em 0;font-weight:bold} h5{font-size:.83em;margin:1.67em 0;font-weight:bold} h6{font-size:.67em;margin:2.33em 0;font-weight:bold}
ul,ol,menu{margin:1em 0;padding-inline-start:40px} li{display:list-item} ol{list-style-type:decimal} b,strong{font-weight:bold} i,em{font-style:italic} small{font-size:smaller} u{text-decoration:underline} sub,sup{font-size:smaller}
hr{border:1px inset gray;margin:.5em auto} pre,code,kbd{font-family:monospace} pre{white-space:pre;margin:1em 0}
table{display:table;border-collapse:separate} tr{display:table-row} td,th{display:table-cell;padding:1px} thead,tbody{display:table-row-group} th{font-weight:bold}
button,input,select,textarea{display:inline-block;font:13.333px sans-serif;color:black;letter-spacing:normal;text-align:start;box-sizing:border-box}
button{padding:1px 6px;border:2px outset buttonborder;background-color:#efefef;text-align:center;cursor:default}
input,select{padding:1px 2px;border:2px inset #767676;background-color:white} textarea{padding:2px;border:1px solid #767676;background-color:white;white-space:pre-wrap}
select{border:1px solid #767676;border-radius:2px;padding:0 2px}
input[type=range]{width:129px;height:16px;border:none;padding:0;background:transparent;margin:2px}
input[type=checkbox],input[type=radio]{width:13px;height:13px;border:none;padding:0;margin:3px 3px 3px 4px;background:transparent}
input[type=color]{width:50px;height:27px;padding:1px 2px;border:1px solid #767676}
input[type=hidden]{display:none} option{display:block} img{display:inline} a{color:#0000ee;cursor:pointer} label{cursor:default}
fieldset{margin:0 2px;padding:.35em .75em .625em;border:2px groove #c0c0c0} legend{padding:0 2px} summary{display:list-item;cursor:pointer} dialog:not([open]){display:none}
dialog{position:absolute;left:0;right:0;margin:auto;border:solid;padding:1em;background:white;color:black;width:fit-content;height:fit-content}
progress{display:inline-block;width:10em;height:1em} audio,video{display:none} br{display:inline} svg{display:inline}`;
let uaSheet = null;
function collect(el) {   // matching rules, in cascade order (later wins)
  const out = []; const add = list => { if (!list) return; for (const r of list) if (!r.sel.pe && G.__sel.matchSel(el, r.sel)) out.push(r); };
  const pe = []; const addPE = list => { if (!list) return; for (const r of list) if (r.sel.pe && matchPE(el, r.sel)) pe.push(r); };
  const id = el._attrs.get('id'); if (id) { add(index.id.get(id)); addPE(index.id.get(id)); }
  const cls = el._attrs.get('class'); if (cls) { const seen = new Set(); for (const c of cls.split(/\s+/)) { if (!c || seen.has(c)) continue; seen.add(c); const l = index.cls.get(c); add(l); addPE(l); } }
  const tl = index.tag.get(el.localName); add(tl); addPE(tl); add(index.any); addPE(index.any);
  out.sort(cmp); pe.sort(cmp); return [out, pe]; }
const cmp = (a, b) => (a.ua ? 0 : 1) - (b.ua ? 0 : 1) || a.sel.specN - b.sel.specN || a.order - b.order;
function matchPE(el, sel) { // a pseudo-element rule: its compound (without the ::) must match el
  const parts = sel.parts; const last = parts[parts.length - 1]; const c = last.c; const saved = c.pe; c.pe = null; const ok = G.__sel.matchSel(el, sel); c.pe = saved; return ok; }

// ---------------------------------------------------------------- computing an element's style
let VW = 1280, VH = 720; let FRAME_T = 0;
const ROOT_CS = { fontSize: 16, color: [0, 0, 0, 1], vars: new Map() };
const declCache = new WeakMap();
function compute(el, parentCs, pseudoDecl) {
  const P = parentCs || null;
  // declared values: rules, then the style attribute
  let decl, peRules = null;
  if (pseudoDecl) decl = pseudoDecl;
  else { const [rules, pe] = collect(el); peRules = pe; decl = new Map(); const imp = new Map();
    for (const r of rules) for (const [k, v, i] of r.decls) { if (i) imp.set(k, v); else decl.set(k, v); }
    if (el._st && el._st._m.size) for (const [k, v] of el._st._m) { if (el._st._imp.has(k)) imp.set(k, v); else decl.set(k, v); }
    else { const sa = el._attrs.get('style'); if (sa && !el._st) for (const [k, v, i] of parseDecls(sa)) for (const [kk, vv] of expand(k, v)) { if (i) imp.set(kk, vv); else decl.set(kk, vv); } }
    for (const [k, v] of imp) decl.set(k, v);
    // presentational attributes
    if (el.localName === 'img' || el.localName === 'canvas' || el.localName === 'svg' || el.localName === 'video') { const w = el._attrs.get('width'), h = el._attrs.get('height'); if (w && !decl.has('width') && el.localName === 'svg') decl.set('width', /^\d+$/.test(w) ? w + 'px' : w); if (h && !decl.has('height') && el.localName === 'svg') decl.set('height', /^\d+$/.test(h) ? h + 'px' : h); }
    const dir = el._attrs.get('dir'); if (dir && !decl.has('direction')) decl.set('direction', dir === 'rtl' ? 'rtl' : 'ltr');
    if (el._attrs.has('hidden') && !imp.has('display')) decl.set('display', 'none'); }
  // custom properties: inherited, then own (they may use each other)
  const pvars = P ? P.vars : ROOT_CS.vars; let vars = pvars; let own = null;
  for (const [k, v] of decl) if (k.charCodeAt(0) === 45 && k.charCodeAt(1) === 45) { if (!own) own = []; own.push([k, v]); }
  if (own) { vars = new Map(pvars); for (const [k, v] of own) vars.set(k, v === 'initial' ? undefined : v); for (const [k] of own) { const v = vars.get(k); if (v && v.includes('var(')) { const r = subVars(v, vars); vars.set(k, r === null ? undefined : r); } } }
  const cs = { vars, el, _decl: decl, peRules };
  // font size first (em units need it)
  const pfs = P ? P.fontSize : 16; const ctx = { em: pfs, rem: G.__rootFontSize || 16, vw: VW, vh: VH };
  const get = n => { let v = decl.get(n); if (v === undefined) return undefined; if (v.indexOf('var(') >= 0) { v = subVars(v, vars); if (v === null) return 'unset'; } return v; };
  // shorthands that held var(): expanded now
  for (const [k, v] of decl) if (LONG[k] && v.includes('var(')) { const r = subVars(v, vars); if (r !== null) for (const [kk, vv] of expand(k, r)) if (!decl.has(kk) || decl.get(kk) === v) decl.set(kk, vv); }
  let fsv = get('font-size'); let fs;
  if (fsv === undefined || fsv === 'inherit' || fsv === 'unset') fs = pfs; else if (fsv === 'initial' || fsv === 'medium') fs = 16;
  else { const K = { 'xx-small': 9, 'x-small': 10, small: 13, large: 18, 'x-large': 24, 'xx-large': 32, 'xxx-large': 48, smaller: pfs / 1.2, larger: pfs * 1.2 }; if (K[fsv]) fs = K[fsv]; else { const L = lengthOf(fsv, ctx); fs = typeof L === 'number' ? L : len(L, pfs); } }
  cs.fontSize = fs; ctx.em = fs; if (el.localName === 'html') { G.__rootFontSize = fs; ctx.rem = fs; }
  cs._ctx = ctx;
  for (const m of META.values()) { if (m.n === 'font-size') continue; let v = get(m.n);
    if (v === undefined || v === 'unset' || v === 'revert' || v === 'revert-layer') v = m.inh ? (P ? '\u0001' : undefined) : undefined;
    if (v === 'inherit') v = P ? '\u0001' : undefined; if (v === 'initial') v = undefined;
    if (v === '\u0001') { cs[m.c] = P[m.c]; continue; }
    if (v === undefined) v = m.ini;
    cs[m.c] = v; }
  finishValues(cs, P, ctx, el);
  return cs; }
// turn strings into what layout and painting use
const BLOCKIFY = { inline: 'block', 'inline-block': 'block', 'inline-flex': 'flex', 'inline-grid': 'grid', 'inline-table': 'table', contents: 'contents', 'list-item': 'list-item' };
function finishValues(cs, P, ctx, el) {
  if (cs.display !== 'none' && (cs.position === 'absolute' || cs.position === 'fixed' || (cs.float && cs.float !== 'none') || (P && (P.display === 'flex' || P.display === 'inline-flex' || P.display === 'grid' || P.display === 'inline-grid') && !cs._pseudoOf) || !P)) { const b = BLOCKIFY[cs.display]; if (b && b !== 'contents') cs.display = b; }
  cs.color = typeof cs.color === 'string' ? color(cs.color, P ? P.color : [0, 0, 0, 1]) : cs.color;
  if (typeof cs.color === 'string') cs.color = [0, 0, 0, 1];
  const L = v => typeof v === 'string' ? lengthOf(v, ctx) : v;
  for (const k of ['top', 'right', 'bottom', 'left', 'width', 'height', 'minWidth', 'minHeight', 'maxWidth', 'maxHeight', 'marginTop', 'marginRight', 'marginBottom', 'marginLeft', 'paddingTop', 'paddingRight', 'paddingBottom', 'paddingLeft', 'flexBasis', 'textIndent', 'outlineOffset'])
    if (typeof cs[k] === 'string') { const s = cs[k]; cs[k] = /^(auto|none|content|fit-content|max-content|min-content|stretch|-webkit-fill-available)$/.test(s) ? (s === 'none' ? 'none' : s === 'auto' ? 'auto' : s) : lengthOf(s, ctx); }
  // logical properties (inline start / end follow direction)
  const rtl = cs.direction === 'rtl';
  const logi = (s, e, l, r) => { if (cs[s] !== '' && cs[s] !== undefined && typeof cs[s] === 'string' && cs[s] !== '') cs[rtl ? r : l] = lengthOf(cs[s], ctx); if (cs[e] !== '' && cs[e] !== undefined && typeof cs[e] === 'string' && cs[e] !== '') cs[rtl ? l : r] = lengthOf(cs[e], ctx); };
  logi('marginInlineStart', 'marginInlineEnd', 'marginLeft', 'marginRight'); logi('paddingInlineStart', 'paddingInlineEnd', 'paddingLeft', 'paddingRight'); logi('insetInlineStart', 'insetInlineEnd', 'left', 'right');
  if (cs.borderInlineStartWidth) { const s = rtl ? 'Right' : 'Left'; cs['border' + s + 'Width'] = cs.borderInlineStartWidth; cs['border' + s + 'Style'] = cs.borderInlineStartStyle; cs['border' + s + 'Color'] = cs.borderInlineStartColor; }
  if (cs.borderInlineEndWidth) { const s = rtl ? 'Left' : 'Right'; cs['border' + s + 'Width'] = cs.borderInlineEndWidth; cs['border' + s + 'Style'] = cs.borderInlineEndStyle; cs['border' + s + 'Color'] = cs.borderInlineEndColor; }
  for (const s of ['Top', 'Right', 'Bottom', 'Left']) { const st = cs['border' + s + 'Style']; let w = st === 'none' || st === 'hidden' ? 0 : L(cs['border' + s + 'Width']); cs['border' + s + 'W'] = typeof w === 'number' ? (w > 0 && w < 1 ? 1 : w) : 0;
    cs['border' + s + 'C'] = color(cs['border' + s + 'Color'], cs.color); }
  for (const c of ['TopLeft', 'TopRight', 'BottomRight', 'BottomLeft']) { const v = String(cs['border' + c + 'Radius']); const p = v.split(/\s+/); cs['r' + c] = [L(p[0]), L(p[1] ?? p[0])]; }
  cs.outlineW = cs.outlineStyle === 'none' ? 0 : len(L(cs.outlineWidth), 0); cs.outlineC = color(cs.outlineColor, cs.color);
  cs.opacity = clamp01(parseFloat(cs.opacity)); if (!isFinite(cs.opacity)) cs.opacity = 1;
  cs.bgColor = color(cs.backgroundColor, cs.color);
  cs.zIndexN = cs.zIndex === 'auto' ? null : parseInt(cs.zIndex) || 0;
  cs.flexGrowN = parseFloat(cs.flexGrow) || 0; cs.flexShrinkN = isFinite(parseFloat(cs.flexShrink)) ? parseFloat(cs.flexShrink) : 1; cs.orderN = parseInt(cs.order) || 0;
  cs.rowGapN = cs.rowGap === 'normal' ? 0 : L(cs.rowGap); cs.columnGapN = cs.columnGap === 'normal' ? 0 : L(cs.columnGap);
  const lh = cs.lineHeight; if (P && lh === P.lineHeight && P.lineHeightIsFactor) { cs.lineHeightN = P.lineHeightN; cs.lineHeightIsFactor = true; }
  if (lh === 'normal') { cs.lineHeightN = null; cs.lineHeightIsFactor = false; } else if (/^[\d.]+$/.test(lh)) { cs.lineHeightN = +lh; cs.lineHeightIsFactor = true; } else if (!cs.lineHeightIsFactor || P && lh !== P.lineHeight) { if (P && lh === P.lineHeight && !P.lineHeightIsFactor) { cs.lineHeightPx = P.lineHeightPx; } else { const v = lengthOf(lh, ctx); cs.lineHeightPx = typeof v === 'number' ? v : len(v, cs.fontSize); } cs.lineHeightIsFactor = false; cs.lineHeightN = -1; }
  const fw = cs.fontWeight; cs.fontWeightN = fw === 'normal' ? 400 : fw === 'bold' ? 700 : fw === 'bolder' ? Math.min(900, (P ? P.fontWeightN : 400) + 300) : fw === 'lighter' ? Math.max(100, (P ? P.fontWeightN : 400) - 300) : parseInt(fw) || 400;
  cs.letterSpacingN = cs.letterSpacing === 'normal' ? 0 : len(L(cs.letterSpacing), cs.fontSize); cs.wordSpacingN = cs.wordSpacing === 'normal' ? 0 : len(L(cs.wordSpacing), cs.fontSize);
  cs.textStrokeN = len(L(cs.textStrokeWidth), 0); cs.textStrokeC = color(cs.textStrokeColor, cs.color);
  cs.fontFamily = String(cs.fontFamily);
  cs.zoomN = cs.zoom === 'normal' ? 1 : /%$/.test(cs.zoom) ? parseFloat(cs.zoom) / 100 : parseFloat(cs.zoom) || 1;
  const ar = String(cs.aspectRatio); if (ar !== 'auto') { const m = /([\d.]+)\s*(?:\/\s*([\d.]+))?/.exec(ar); cs.aspectN = m ? +m[1] / (m[2] ? +m[2] : 1) : null; } else cs.aspectN = null;
  cs._L = L;
}
const clamp01 = x => Math.max(0, Math.min(1, x));

// ---------------------------------------------------------------- animations and transitions
const EASE = { linear: [0, 0, 1, 1], ease: [.25, .1, .25, 1], 'ease-in': [.42, 0, 1, 1], 'ease-out': [0, 0, .58, 1], 'ease-in-out': [.42, 0, .58, 1] };
function easeFn(s) { s = String(s || 'ease').trim(); if (EASE[s]) return bez(...EASE[s]); let m = /^cubic-bezier\(([^)]*)\)$/.exec(s); if (m) { const p = m[1].split(',').map(Number); return bez(p[0], p[1], p[2], p[3]); }
  m = /^steps\(\s*(\d+)\s*(?:,\s*([\w-]+))?\)$/.exec(s); if (m) { const n = +m[1], pos = m[2] || 'end'; return t => { const k = pos === 'start' || pos === 'jump-start' ? Math.ceil(t * n) : Math.floor(t * n); return Math.min(1, k / n); }; }
  if (s === 'step-start') return t => t > 0 ? 1 : 0; if (s === 'step-end') return t => t >= 1 ? 1 : 0; return bez(.25, .1, .25, 1); }
const bezCache = new Map();
function bez(x1, y1, x2, y2) { const k = x1 + ',' + y1 + ',' + x2 + ',' + y2; let f = bezCache.get(k); if (f) return f;
  const cx = 3 * x1, bx = 3 * (x2 - x1) - cx, ax = 1 - cx - bx, cy = 3 * y1, by = 3 * (y2 - y1) - cy, ay = 1 - cy - by;
  const X = t => ((ax * t + bx) * t + cx) * t, Y = t => ((ay * t + by) * t + cy) * t, dX = t => (3 * ax * t + 2 * bx) * t + cx;
  f = x => { if (x <= 0) return 0; if (x >= 1) return 1; let t = x; for (let i = 0; i < 8; i++) { const e = X(t) - x; if (Math.abs(e) < 1e-6) break; const d = dX(t); if (Math.abs(d) < 1e-6) break; t -= e / d; }
    if (t < 0 || t > 1) { let a = 0, b = 1; t = x; for (let i = 0; i < 30; i++) { const v = X(t); if (Math.abs(v - x) < 1e-6) break; if (x > v) a = t; else b = t; t = (a + b) / 2; } } return Y(t); };
  bezCache.set(k, f); return f; }
const listOf = v => splitTop(String(v), ',').map(s => s.trim());
// interpolating two values of the same property (strings of CSS); numbers in them are mixed one by one when the shapes match
function interp(a, b, t, prop) {
  if (a === b) return a; if (t <= 0) return a; if (t >= 1) return b;
  if (/color$/.test(prop) || prop === 'color' || prop === 'background-color' || prop === 'fill' || prop === 'stroke') { const A = color(a), B = color(b); return 'rgba(' + [0, 1, 2].map(i => Math.round((A[i] + (B[i] - A[i]) * t) * 255)).join(',') + ',' + (A[3] + (B[3] - A[3]) * t).toFixed(4) + ')'; }
  if (prop === 'transform') return interpTransform(a, b, t);
  if (prop === 'visibility') return t > 0 ? (a === 'visible' ? a : b) : a;
  const na = numbers(a), nb = numbers(b);
  if (na.shape === nb.shape && na.nums.length === nb.nums.length) { let i = 0; return na.shape.replace(/\u0002/g, () => { const v = na.nums[i] + (nb.nums[i] - na.nums[i]) * t; i++; return fmt(v); }); }
  // colours inside (shadows, gradients): mix them too when the rest matches
  return t < .5 ? a : b; }
const fmt = v => Math.abs(v) < 1e-6 ? '0' : (+v.toFixed(4)).toString();
const numCache = new Map();
function numbers(s) { let r = numCache.get(s); if (r) return r; const nums = []; const norm = String(s).replace(/#[0-9a-f]{3,8}\b|rgba?\([^)]*\)|hsla?\([^)]*\)/gi, m => { const c = color(m); return 'rgba(' + Math.round(c[0] * 255) + ',' + Math.round(c[1] * 255) + ',' + Math.round(c[2] * 255) + ',' + c[3] + ')'; });
  const shape = norm.replace(/[-+]?(?:\d*\.\d+|\d+)(?:e[-+]?\d+)?/gi, m => { nums.push(+m); return '\u0002'; }); r = { shape, nums }; if (numCache.size > 20000) numCache.clear(); numCache.set(s, r); return r; }
function interpTransform(a, b, t) { if (a === 'none') a = identityLike(b); if (b === 'none') b = identityLike(a); const na = numbers(a), nb = numbers(b);
  if (na.shape === nb.shape) { let i = 0; return na.shape.replace(/\u0002/g, () => { const v = na.nums[i] + (nb.nums[i] - na.nums[i]) * t; i++; return fmt(v); }); }
  return 'interp(' + a + '|' + b + '|' + t + ')'; }   // layout decomposes both to matrices
function identityLike(s) { return String(s).replace(/(\w+)\(([^)]*)\)/g, (m, f, args) => { const id = /^scale/.test(f) ? 1 : 0; return f + '(' + args.split(',').map(x => { const u = /[a-z%]+$/i.exec(x.trim()); return id + (u ? u[0] : ''); }).join(',') + ')'; }); }
// per element: running animations {name, start, ...}, transitions {prop: {from, to, start, dur, delay, ease}}
const ANIMATED = new Set();
function applyAnimations(el, cs, now) {
  const names = listOf(cs.animationName); const A = el._anims || (el._anims = new Map()); let active = false;
  // stop the ones gone
  for (const [k, a] of A) if (!names.includes(k)) { A.delete(k); }
  if (!(names.length === 1 && names[0] === 'none')) {
    const durs = listOf(cs.animationDuration), eases = listOf(cs.animationTimingFunction), delays = listOf(cs.animationDelay), counts = listOf(cs.animationIterationCount), dirs = listOf(cs.animationDirection), fills = listOf(cs.animationFillMode), plays = listOf(cs.animationPlayState);
    names.forEach((name, i) => { if (name === 'none') return; const kf = KEYFRAMES[name]; if (!kf || !kf.length) return;
      const pick = (l) => l[i % l.length]; let a = A.get(name); const dur = timeOf(pick(durs)), delay = timeOf(pick(delays)); const cnt = pick(counts) === 'infinite' ? Infinity : parseFloat(pick(counts)) || 1;
      if (!a) { a = { start: now, ended: false, iter: 0, paused: 0 }; A.set(name, a); if (!el._animStarted) el._animStarted = []; el._animStarted.push(['animationstart', name]); }
      if (pick(plays) === 'paused') { if (!a.pausedAt) a.pausedAt = now; } else if (a.pausedAt) { a.start += now - a.pausedAt; a.pausedAt = 0; }
      const t0 = (a.pausedAt || now) - a.start - delay; const fill = pick(fills), dir = pick(dirs);
      let prog; if (t0 < 0) { active = true; if (fill !== 'backwards' && fill !== 'both') return; prog = 0; }
      else if (dur <= 0) { prog = 1; if (!a.ended) { a.ended = true; (el._animStarted || (el._animStarted = [])).push(['animationend', name]); } if (fill !== 'forwards' && fill !== 'both') return; }
      else { const it = t0 / dur; if (it >= cnt) { if (!a.ended) { a.ended = true; (el._animStarted || (el._animStarted = [])).push(['animationend', name]); } if (fill !== 'forwards' && fill !== 'both') return; prog = cnt % 1 || 1; const k = Math.ceil(cnt) - 1; prog = applyDir(prog, k, dir); }
        else { const k = Math.floor(it); if (k !== a.iter) { a.iter = k; (el._animStarted || (el._animStarted = [])).push(['animationiteration', name]); } prog = applyDir(it - k, k, dir); active = true; } }
      sampleKeyframes(kf, prog, easeFn(pick(eases)), cs, el); });
  }
  return active; }
function applyDir(p, k, dir) { if (dir === 'reverse') return 1 - p; if (dir === 'alternate') return k % 2 ? 1 - p : p; if (dir === 'alternate-reverse') return k % 2 ? p : 1 - p; return p; }
function sampleKeyframes(kf, p, ease, cs, el) {
  // every property any frame sets
  const props = new Set(); for (const f of kf) for (const k of f.decls.keys()) props.add(k);
  for (const prop of props) {
    let a = null, b = null; for (const f of kf) { if (!f.decls.has(prop)) continue; if (f.off <= p) a = f; if (f.off >= p && !b) b = f; }
    const base = cssValueOf(cs, prop); const fa = a || { off: 0, decls: new Map([[prop, base]]), ease: null }, fb = b || { off: 1, decls: new Map([[prop, base]]) };
    let va = fa.decls.get(prop), vb = fb.decls.get(prop); if (va.includes('var(')) va = subVars(va, cs.vars) ?? base; if (vb.includes('var(')) vb = subVars(vb, cs.vars) ?? base;
    const span = fb.off - fa.off; let t = span > 0 ? (p - fa.off) / span : 1; t = (fa.ease ? easeFn(fa.ease) : ease)(t);
    setAnimated(cs, prop, interp(va, vb, t, prop)); } }
function cssValueOf(cs, prop) { const m = META.get(prop); if (!m) return ''; const v = cs._raw ? cs._raw[prop] : undefined; if (v !== undefined) return v; const d = cs._decl.get(prop); if (d !== undefined) return d.includes('var(') ? (subVars(d, cs.vars) ?? m.ini) : d; return m.ini; }
function setAnimated(cs, prop, v) { const m = META.get(prop); if (!m) return; (cs._raw || (cs._raw = {}))[prop] = v; cs[m.c] = v; cs._animDirty = true; }
// transitions: compare the new value with the one before; start one when it changed and the property transitions
function applyTransitions(el, cs, prev, now) {
  const T = el._trans; let active = false;
  if (prev) { const props = listOf(cs.transitionProperty); if (!(props.length === 1 && props[0] === 'none')) {
      const durs = listOf(cs.transitionDuration), eases = listOf(cs.transitionTimingFunction), delays = listOf(cs.transitionDelay);
      const check = (prop, i) => { const m = META.get(prop); if (!m) return; const nv = rawOf(cs, prop), ov = prev._rawFinal ? prev._rawFinal[prop] : undefined; if (ov === undefined || nv === ov) return;
        const dur = timeOf(durs[i % durs.length]); const delay = timeOf(delays[i % delays.length]); if (dur <= 0 && delay <= 0) return;
        const tr = (el._trans || (el._trans = new Map())); const cur = tr.get(prop); const from = cur ? curTransValue(cur, now, prop) : ov;
        tr.set(prop, { from, to: nv, start: now + delay, dur: Math.max(1, dur), ease: easeFn(eases[i % eases.length]) }); };
      props.forEach((p, i) => { if (p === 'all') { for (const k of TRANSITIONABLE) check(k, i); } else for (const k of (LONG[p] || [p])) check(k, i); }); } }
  if (el._trans) for (const [prop, tr] of el._trans) { const nv = rawOf(cs, prop); if (nv !== tr.to) { el._trans.delete(prop); continue; }
    const t = (now - tr.start) / tr.dur; if (t >= 1) { el._trans.delete(prop); (el._animStarted || (el._animStarted = [])).push(['transitionend', prop]); continue; }
    active = true; setAnimated(cs, prop, t <= 0 ? tr.from : interp(tr.from, tr.to, tr.ease(t), prop)); }
  return active; }
function curTransValue(tr, now, prop) { const t = (now - tr.start) / tr.dur; return t <= 0 ? tr.from : t >= 1 ? tr.to : interp(tr.from, tr.to, tr.ease(t), prop); }
const TRANSITIONABLE = ['opacity', 'transform', 'color', 'background-color', 'width', 'height', 'top', 'left', 'right', 'bottom', 'box-shadow', 'filter', 'border-top-color', 'border-right-color', 'border-bottom-color', 'border-left-color', 'max-height', 'max-width', 'min-height',
  'margin-top', 'margin-bottom', 'margin-left', 'margin-right', 'padding-top', 'padding-bottom', 'padding-left', 'padding-right', 'letter-spacing', 'font-size', 'background-position', 'background-size', 'border-top-left-radius', 'border-top-right-radius', 'border-bottom-left-radius', 'border-bottom-right-radius',
  'outline-color', 'text-shadow', 'visibility', 'backdrop-filter', 'gap', 'row-gap', 'column-gap', 'flex-grow', 'flex-basis', 'clip-path', 'translate', 'scale', 'rotate', 'background-image'];
function rawOf(cs, prop) { const d = cs._decl.get(prop); if (d !== undefined) { const r = d.includes('var(') ? subVars(d, cs.vars) : d; if (r !== null && r !== 'inherit') return r; } const m = META.get(prop); if (m && m.inh && cs._parent) return rawOf(cs._parent, prop); return m ? m.ini : ''; }

// ---------------------------------------------------------------- styling the tree
let STYLE_VER = 0; const dirtyEls = new Set(), dirtySelf = new Set(); let allDirty = true, lastAnimT = -1, EPOCH = 0;
G.__pwStylesChanged = () => { RULES = null; allDirty = true; G.__pwLayoutDirty = true; };
// what a change restyles (like browsers): an inline style or a text change only that element (its children follow when
// what they inherit changed); classes, attributes, states and the tree: the element and what is under it (selectors)
const layoutAt = el => G.__pwLayoutAt(el);
function markDirty(n, what) { if (what === 'scroll') { G.__pwPaintDirty = true; G.__pwMatrixDirty = true; return; }
  if (what === 'value' || what === 'image') { G.__pwPaintDirty = true; layoutAt(n); if (n.localName !== 'select' && what === 'value') return; }
  if (what === 'tree' || what === 'text') layoutAt(n.nodeType === 1 ? n : n.parentNode);   // other changes: the restyle tells whether the layout changed
  if ((what === 'text' || what === 'tree') && n.parentNode && n.parentNode.localName === 'style' || what === 'tree' && n.localName === 'style') G.__pwStylesChanged();
  if (what === 'text') { if (n.parentNode) dirtySelf.add(n.parentNode); return; }
  if (what === 'style') { dirtySelf.add(n); return; }
  dirtyEls.add(n.nodeType === 1 ? n : n.parentNode || n);
  if (what === 'tree' && n.parentNode) dirtyEls.add(n.parentNode); }
// equal computed values (numbers, strings, colours, lists, custom property maps)
function same(a, b, d) { if (a === b) return true; if (!a || !b || typeof a !== 'object' || typeof b !== 'object') return a !== a && b !== b; d = d || 0; if (d > 4) return false;
  if (Array.isArray(a)) { if (!Array.isArray(b) || a.length !== b.length) return false; for (let i = 0; i < a.length; i++) if (!same(a[i], b[i], d + 1)) return false; return true; }
  if (a instanceof Map) { if (!(b instanceof Map) || a.size !== b.size) return false; for (const [k, v] of a) if (!same(v, b.get(k), d + 1)) return false; return true; }
  const ka = Object.keys(a); if (ka.length !== Object.keys(b).length) return false; for (const k of ka) if (!same(a[k], b[k], d + 1)) return false; return true; }
function styleAll(now) {
  const doc = G.document; if (!doc || !doc.documentElement) return;
  // animations move with the frame's time (one step a frame, however often scripts read styles)
  if (G.__pwFrameT !== undefined) now = G.__pwFrameT;
  if (G.innerWidth !== VW || G.innerHeight !== VH) { VW = G.innerWidth; VH = G.innerHeight; if (RULES) reindex(); allDirty = true; }
  if (!RULES || sheetsVer === -1) rebuild();
  // nothing changed since last time: nothing to do
  if (!allDirty && !dirtyEls.size && !dirtySelf.size && (!ANIMATED.size || now === lastAnimT)) return;
  lastAnimT = now;
  const full = allDirty; allDirty = false;
  const tree = full ? null : new Set(dirtyEls), self = full ? null : new Set(dirtySelf); dirtyEls.clear(); dirtySelf.clear();
  // only the way down to what changed is walked
  const ep = ++EPOCH; if (!full) { const up = el => { for (let n = el; n && n._sv !== ep; n = n.parentNode) n._sv = ep; }; for (const e of tree) up(e); for (const e of self) up(e); for (const e of ANIMATED) up(e); }
  const anim = [];
  const visit = (el, P, force, inTree) => {
    const under = full || inTree || tree.has(el); let mine = force || under || self.has(el);
    if (mine || el._animActive) {
      const prev = el._cs; let cs;
      if (mine || !prev) { cs = compute(el, P, null); cs._parent = P; }
      else { cs = Object.assign({}, prev._base || prev); cs._parent = P; cs._raw = null; }   // only the animated values change
      cs._base = Object.assign({}, cs);
      const a1 = applyAnimations(el, cs, now); const a2 = applyTransitions(el, cs, prev, now);
      if (cs._animDirty) { const base = cs._base; for (const m of META.values()) if (cs._raw && cs._raw[m.n] !== undefined) { const v = cs._raw[m.n]; if (m.n === 'font-size') { const L = lengthOf(v, cs._ctx); cs.fontSize = typeof L === 'number' ? L : len(L, P ? P.fontSize : 16); } } finishValues(cs, P, cs._ctx, el); cs._base = base; }
      cs._rawFinal = {}; for (const k of TRANSITIONABLE) cs._rawFinal[k] = cs._raw && cs._raw[k] !== undefined ? (cs._trTo && cs._trTo[k]) || rawOf(cs, k) : rawOf(cs, k);
      el._animActive = a1 || a2 || (el._trans && el._trans.size > 0); if (el._animActive) anim.push(el);
      // inherited values changed: the children must restyle
      const inhChanged = !prev || INH_KEYS.some(k => !same(prev[k], cs[k]));
      if (!prev || layoutChanged(prev, cs)) layoutAt(el); else G.__pwPaintDirty = true;
      el._cs = cs; el._csVer = STYLE_VER; if (el._box) { if (prev && el._box.cs === prev) G.__layout.restyleBox(el._box, prev, cs); else el._box.cs = cs; }
      if (el._animStarted) { const evs = el._animStarted; el._animStarted = null; for (const [t, n] of evs) queueMicrotask(() => el.dispatchEvent(t.startsWith('transition') ? new G.TransitionEvent(t, { bubbles: true, propertyName: n }) : new G.AnimationEvent(t, { bubbles: true, animationName: n }))); }
      // pseudo elements
      el._before = el._after = null;
      if (cs.peRules && cs.peRules.length && cs.display !== 'none') for (const which of ['before', 'after']) { const d = new Map(); for (const r of cs.peRules) if (r.sel.pe === which) for (const [k, v] of r.decls) d.set(k, v);
        if (d.size && d.has('content') && !/^(none|normal)$/.test(d.get('content'))) { const pcs = compute(el, cs, d); pcs._parent = cs; el['_' + which] = pcs; const pb = el['_' + which + 'Box']; if (pb) { if (layoutChanged(pb.cs, pcs)) layoutAt(el); G.__layout.restyleBox(pb, pb.cs, pcs); } } }
      if (cs.display === 'none' && !el._animActive) { for (const c of el.childNodes) if (c.nodeType === 1) dropStyle(c); return; }
      const fc = mine && inhChanged, wasNone = prev && prev.display === 'none';
      for (const c of el.childNodes) if (c.nodeType === 1) { if (fc || under || wasNone || !c._cs || c._sv === ep) visit(c, cs, fc || wasNone || !c._cs, under); else c._cs._parent = cs; }
    } else { if (el._cs && el._cs.display === 'none') return; for (const c of el.childNodes) if (c.nodeType === 1 && c._sv === ep) visit(c, el._cs, false, false); }
  };
  visit(doc.documentElement, null, full, full);
  STYLE_VER++;
  for (const el of ANIMATED) if (!el._animActive || !el.isConnected) ANIMATED.delete(el); for (const el of anim) ANIMATED.add(el);
}
// values that move boxes: when none of them changed, only painting (and the transforms) is redone
const LAYOUT_KEYS = ['display', 'position', 'top', 'right', 'bottom', 'left', 'width', 'height', 'minWidth', 'minHeight', 'maxWidth', 'maxHeight', 'marginTop', 'marginRight', 'marginBottom', 'marginLeft',
  'paddingTop', 'paddingRight', 'paddingBottom', 'paddingLeft', 'borderTopW', 'borderRightW', 'borderBottomW', 'borderLeftW', 'boxSizing', 'flexDirection', 'flexWrap', 'flexGrowN', 'flexShrinkN', 'flexBasis', 'orderN',
  'justifyContent', 'alignItems', 'alignSelf', 'alignContent', 'justifyItems', 'justifySelf', 'rowGapN', 'columnGapN', 'gridTemplateColumns', 'gridTemplateRows', 'gridTemplateAreas', 'gridAutoFlow', 'gridAutoRows', 'gridAutoColumns',
  'gridColumnStart', 'gridColumnEnd', 'gridRowStart', 'gridRowEnd', 'gridAreaName', 'fontSize', 'fontFamily', 'fontWeightN', 'fontStyle', 'lineHeightN', 'lineHeightPx', 'letterSpacingN', 'wordSpacingN', 'textTransform', 'whiteSpace',
  'wordBreak', 'overflowWrap', 'direction', 'textAlign', 'textIndent', 'overflowX', 'overflowY', 'aspectN', 'content', 'verticalAlign', 'float', 'textOverflow', 'insetInlineStart', 'insetInlineEnd', 'objectFit', 'appearance'];
const lkey = v => v && typeof v === 'object' ? (v.fn ? 'f' + v.src : v.pct + ',' + v.px) : v;
function layoutChanged(a, b) { for (const k of LAYOUT_KEYS) { const x = a[k], y = b[k]; if (x !== y && lkey(x) !== lkey(y)) return true; } if (!!a.peRules !== !!b.peRules) return true; return false; }
function dropStyle(el) { if (!el._cs) return; el._cs = null; for (const c of el.childNodes) if (c.nodeType === 1) dropStyle(c); }
const INH_KEYS = INHERITED.map(camel).concat(['fontSize', 'vars', 'lineHeightN', 'lineHeightPx', 'fontWeightN', 'letterSpacingN']);
// animations need a restyle every frame
function animating() { return ANIMATED.size > 0; }
function tickAnimations() { for (const el of ANIMATED) if (el.isConnected) dirtyAnim.add(el); }
const dirtyAnim = new Set();

// getComputedStyle: values as strings (what scripts read)
function computedFor(el, pseudo) { G.__pwStyleNow && G.__pwStyleNow(); const cs = pseudo ? (/before/.test(pseudo) ? el._before : el._after) : el._cs;
  const get = n => { n = String(n); const k = n.startsWith('--') ? n : n.replace(/[A-Z]/g, c => '-' + c.toLowerCase()); if (!cs) return k === 'display' ? 'none' : '';
    if (k.startsWith('--')) { const v = cs.vars.get(k); return v === undefined ? '' : v; }
    const b = el._box;
    switch (k) { case 'display': return cs.display; case 'width': return b && b.on ? (b.w - (cs.boxSizing === 'border-box' ? 0 : b.pl + b.pr + b.bl + b.br)) + 'px' : 'auto';
      case 'height': return b && b.on ? (b.h - (cs.boxSizing === 'border-box' ? 0 : b.pt + b.pb + b.bt + b.bb)) + 'px' : 'auto';
      case 'padding-left': return (b ? b.pl : len(cs.paddingLeft, 0)) + 'px'; case 'padding-right': return (b ? b.pr : len(cs.paddingRight, 0)) + 'px'; case 'padding-top': return (b ? b.pt : len(cs.paddingTop, 0)) + 'px'; case 'padding-bottom': return (b ? b.pb : len(cs.paddingBottom, 0)) + 'px';
      case 'margin-left': return (b ? b.ml : len(cs.marginLeft, 0)) + 'px'; case 'margin-right': return (b ? b.mr : len(cs.marginRight, 0)) + 'px'; case 'margin-top': return (b ? b.mt : len(cs.marginTop, 0)) + 'px'; case 'margin-bottom': return (b ? b.mb : len(cs.marginBottom, 0)) + 'px';
      case 'font-size': return cs.fontSize + 'px'; case 'color': return rgbStr(cs.color); case 'background-color': return rgbStr(cs.bgColor); case 'opacity': return String(cs.opacity);
      case 'line-height': return cs.lineHeightN ? (cs.lineHeightIsFactor ? cs.lineHeightN * cs.fontSize : cs.lineHeightPx) + 'px' : 'normal';
      case 'grid-column-start': return String(cs.gridColumnStart); case 'z-index': return String(cs.zIndex); case 'font-weight': return String(cs.fontWeightN);
      default: { const m = META.get(k); if (!m) return ''; const v = cs[m.c]; if (typeof v === 'number') return v + 'px'; if (Array.isArray(v)) return rgbStr(v); if (v && typeof v === 'object') return ''; return v == null ? '' : String(v); } } };
  return new Proxy({}, { get(t, k) { if (k === 'getPropertyValue') return get; if (k === 'getPropertyPriority') return () => ''; if (k === 'length') return PROPS.length; if (k === 'item') return i => PROPS[i] ? PROPS[i][0] : ''; if (typeof k !== 'string') return undefined; if (k === 'cssText') return ''; return get(k); } }); }
const rgbStr = c => c[3] >= 1 ? `rgb(${Math.round(c[0] * 255)}, ${Math.round(c[1] * 255)}, ${Math.round(c[2] * 255)})` : `rgba(${Math.round(c[0] * 255)}, ${Math.round(c[1] * 255)}, ${Math.round(c[2] * 255)}, ${+c[3].toFixed(3)})`;

G.__css = { parseSheet, parseDecls, expand, splitTop, splitSpaces, lengthOf, len, color, subVars, timeOf, easeFn, sheets, rebuild: () => { RULES = null; allDirty = true; }, styleAll, markDirty, computedFor, animating, mediaOk, META, isAuto, hasPct,
  addSheet(text, media) { const s = parseSheet(text, media); sheets.push(s); RULES = null; allDirty = true; return s; }, uaSheet() { const s = parseSheet(UA); s.ua = true; for (const r of s.rules) r.ua = true; sheets.unshift(s); RULES = null; },
  get keyframes() { return KEYFRAMES; }, get styleVer() { return STYLE_VER; }, setAllDirty() { allDirty = true; } };
G.__cssExpand = expand; G.__cssParseDecls = parseDecls; G.__cssShorthandGet = shorthandGet;
G.getComputedStyle = (el, pseudo) => computedFor(el, pseudo);
})();
