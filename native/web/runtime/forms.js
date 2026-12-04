// Form controls' pop-ups, like the browser's: the <select> list, the <input type=color> picker, the file picker
// (the system's) for <input type=file>. The lists are page elements on top of everything (fixed, the topmost layer).
'use strict';
(() => {
  const G = globalThis; let open = null;   // { el, root, close(commit) }
  const doc = () => G.document;
  let lastClosed = null, lastAt = 0;
  function closePopup(commit) { const o = open; if (!o) return; open = null; lastClosed = o.el; lastAt = performance.now(); try { o.close(commit); } catch (e) {} if (o.root && o.root.parentNode) o.root.remove(); G.removeEventListener('keydown', onKey, true); G.removeEventListener('mousedown', onDown, true); G.removeEventListener('wheel', onWheel, true); G.removeEventListener('resize', onResize); G.removeEventListener('blur', onResize); }
  function onKey(e) { if (!open) return; if (open.key && open.key(e) === false) return; if (e.key === 'Escape') { closePopup(false); } else if (e.key === 'Tab') { closePopup(true); return; } else return; e.preventDefault(); e.stopImmediatePropagation(); }
  function onDown(e) { if (!open) return; if (open.root.contains(e.target)) return; if (e.target === open.el || open.el.contains(e.target)) { e.stopImmediatePropagation(); e.preventDefault(); closePopup(true); return; } closePopup(true); }
  function onWheel(e) { if (open && !open.root.contains(e.target)) closePopup(true); }
  function onResize() { closePopup(true); }
  function show(el, root, api) { closePopup(true); open = Object.assign({ el, root }, api);
    root.setAttribute('data-pw-popup', ''); doc().body.appendChild(root); G.addEventListener('keydown', onKey, true); G.addEventListener('mousedown', onDown, true); G.addEventListener('wheel', onWheel, true); G.addEventListener('resize', onResize); G.addEventListener('blur', onResize); }
  // where the pop-up goes: under the control, or over it when there's no room below
  function place(root, r, w, h) { const vw = G.innerWidth, vh = G.innerHeight; let x = Math.max(0, Math.min(r.left, vw - w)), y = r.bottom; if (y + h > vh && r.top - h >= 0) y = r.top - h; else if (y + h > vh) y = Math.max(0, vh - h);
    root.style.left = x + 'px'; root.style.top = y + 'px'; }
  const fire = (el, t) => el.dispatchEvent(new G.Event(t, { bubbles: true }));
  const cssOf = (el, k) => { try { return G.getComputedStyle(el).getPropertyValue(k); } catch (e) { return ''; } };

  // ---- <select>: the list of options, the chosen one marked; arrows, Home / End, Enter, typing a letter, the mouse
  G.__pwOpenSelect = sel => {
    if (lastClosed === sel && performance.now() - lastAt < 60) return;   // the click that closed it
    if (sel.disabled || (open && open.el === sel)) { if (open && open.el === sel) closePopup(true); return; }
    const opts = sel.options; if (!opts.length) return; const r = sel.getBoundingClientRect(); const font = [cssOf(sel, 'font-style'), cssOf(sel, 'font-weight'), cssOf(sel, 'font-size') || '13px', cssOf(sel, 'font-family') || 'sans-serif'].filter(x => x && x !== 'normal').join(' '), dir = cssOf(sel, 'direction') || 'ltr';
    const root = doc().createElement('div'); const rowH = Math.max(18, Math.round((parseFloat(cssOf(sel, 'font-size')) || 13) * 1.35));
    const maxRows = 20, n = opts.length, h = Math.min(n, maxRows) * rowH + 2, w = Math.max(r.width, 60);
    root.style.cssText = `position:fixed;z-index:2147483647;box-sizing:border-box;width:${w}px;max-height:${h}px;overflow-y:auto;background:#fff;color:#000;border:1px solid #767676;font:${font};direction:${dir};text-align:start;box-shadow:0 2px 6px rgba(0,0,0,.25);cursor:default;user-select:none;padding:0;margin:0;letter-spacing:normal;text-transform:none;text-shadow:none`;
    let cur = sel.selectedIndex; const rows = [];
    for (let i = 0; i < n; i++) { const o = opts[i], d = doc().createElement('div'); d.textContent = o.label || o.textContent; const dis = o.disabled || (o.parentNode && o.parentNode.localName === 'optgroup' && o.parentNode.disabled);
      d.style.cssText = `height:${rowH}px;line-height:${rowH}px;padding:0 6px;white-space:pre;overflow:hidden;text-overflow:ellipsis;${dis ? 'color:#6d6d6d;' : ''}`; d._i = i; d._dis = dis;
      d.addEventListener('mousemove', () => { if (!dis) mark(i); }); d.addEventListener('mouseup', e => { if (dis || e.button !== 0) return; cur = i; closePopup(true); }); root.appendChild(d); rows.push(d); }
    function mark(i) { cur = i; rows.forEach((d, k) => { d.style.background = k === i ? '#1967d2' : ''; d.style.color = k === i ? '#fff' : d._dis ? '#6d6d6d' : ''; }); const d = rows[i]; if (d) { const top = i * rowH; if (top < root.scrollTop) root.scrollTop = top; else if (top + rowH > root.scrollTop + root.clientHeight) root.scrollTop = top + rowH - root.clientHeight; } }
    const step = (i, dlt) => { for (let k = i + dlt; k >= 0 && k < n; k += dlt) if (!rows[k]._dis) return k; return i; };
    let typed = '', typedAt = 0;
    show(sel, root, {
      key(e) { const k = e.key;
        if (k === 'ArrowDown' || k === 'ArrowUp') mark(step(cur, k === 'ArrowDown' ? 1 : -1));
        else if (k === 'PageDown' || k === 'PageUp') { let i = cur; for (let s = 0; s < maxRows - 1; s++) i = step(i, k === 'PageDown' ? 1 : -1); mark(i); }
        else if (k === 'Home') mark(step(-1, 1)); else if (k === 'End') mark(step(n, -1));
        else if (k === 'Enter' || k === ' ') { closePopup(true); }
        else if (k.length === 1) { const t = performance.now(); typed = (t - typedAt < 1000 ? typed : '') + k.toLowerCase(); typedAt = t; for (let s = 1; s <= n; s++) { const i = (cur + (typed.length > 1 ? 0 : s)) % n; if (!rows[i]._dis && rows[i].textContent.trim().toLowerCase().startsWith(typed)) { mark(i); break; } } }
        else return; e.preventDefault(); e.stopImmediatePropagation(); return false; },
      close(commit) { if (commit && cur >= 0 && cur !== sel.selectedIndex) { sel.selectedIndex = cur; fire(sel, 'input'); fire(sel, 'change'); } if (doc().activeElement !== sel) sel.focus && sel.focus(); } });
    place(root, r, w, h); mark(cur >= 0 ? cur : step(-1, 1)); };

  // ---- <input type=color>: the shade square (saturation / brightness), the hue bar, the colour as hex, the swatch
  const hex2 = v => { v = String(v || '').trim().toLowerCase(); const m = /^#?([0-9a-f]{6})$/.exec(v) || /^#?([0-9a-f]{3})$/.exec(v); if (!m) return null; let h = m[1]; if (h.length === 3) h = h.split('').map(c => c + c).join(''); return '#' + h; };
  function rgb2hsv(r, g, b) { r /= 255; g /= 255; b /= 255; const mx = Math.max(r, g, b), mn = Math.min(r, g, b), d = mx - mn; let h = 0; if (d) { h = mx === r ? ((g - b) / d) % 6 : mx === g ? (b - r) / d + 2 : (r - g) / d + 4; h *= 60; if (h < 0) h += 360; } return [h, mx ? d / mx : 0, mx]; }
  function hsv2hex(h, s, v) { const f = n => { const k = (n + h / 60) % 6; return v - v * s * Math.max(0, Math.min(k, 4 - k, 1)); }; return '#' + [f(5), f(3), f(1)].map(x => Math.round(x * 255).toString(16).padStart(2, '0')).join(''); }
  G.__pwOpenColor = inp => {
    if (lastClosed === inp && performance.now() - lastAt < 60) return;
    if (inp.disabled || (open && open.el === inp)) { if (open && open.el === inp) closePopup(true); return; }
    const r = inp.getBoundingClientRect(), start = hex2(inp.value) || '#000000'; let [H, S, V] = rgb2hsv(parseInt(start.slice(1, 3), 16), parseInt(start.slice(3, 5), 16), parseInt(start.slice(5, 7), 16));
    const W = 232, SQ = 216, HB = 12; const root = doc().createElement('div');
    root.style.cssText = `position:fixed;z-index:2147483647;box-sizing:border-box;width:${W}px;padding:8px;background:#fff;color:#202124;border:1px solid #767676;border-radius:2px;box-shadow:0 2px 8px rgba(0,0,0,.3);font:12px 'Roboto',sans-serif;direction:ltr;user-select:none;letter-spacing:normal;text-transform:none;text-shadow:none`;
    const sq = doc().createElement('canvas'); sq.width = SQ; sq.height = 130; sq.style.cssText = `display:block;width:${SQ}px;height:130px;cursor:crosshair;border-radius:2px`;
    const hb = doc().createElement('canvas'); hb.width = SQ - 34; hb.height = HB; hb.style.cssText = `display:block;width:${SQ - 34}px;height:${HB}px;border-radius:6px;cursor:pointer`;
    const sw = doc().createElement('div'); sw.style.cssText = 'width:24px;height:24px;border-radius:50%;border:1px solid rgba(0,0,0,.2);flex:none';
    const row = doc().createElement('div'); row.style.cssText = 'display:flex;align-items:center;gap:10px;margin-top:10px'; row.appendChild(sw); row.appendChild(hb);
    const hexIn = doc().createElement('input'); hexIn.type = 'text'; hexIn.maxLength = 7; hexIn.style.cssText = 'box-sizing:border-box;width:100%;margin-top:10px;padding:3px 6px;border:1px solid #bdc1c6;border-radius:2px;font:12px monospace;text-align:center;color:#202124;background:#fff';
    const lab = doc().createElement('div'); lab.textContent = 'HEX'; lab.style.cssText = 'text-align:center;color:#5f6368;font-size:11px;margin-top:2px';
    root.appendChild(sq); root.appendChild(row); root.appendChild(hexIn); root.appendChild(lab);
    let val = start, last = inp.value;
    function drawAll() { const c = sq.getContext('2d'); c.clearRect(0, 0, SQ, 130); c.fillStyle = hsv2hex(H, 1, 1); c.fillRect(0, 0, SQ, 130);
      let g = c.createLinearGradient(0, 0, SQ, 0); g.addColorStop(0, 'rgba(255,255,255,1)'); g.addColorStop(1, 'rgba(255,255,255,0)'); c.fillStyle = g; c.fillRect(0, 0, SQ, 130);
      g = c.createLinearGradient(0, 0, 0, 130); g.addColorStop(0, 'rgba(0,0,0,0)'); g.addColorStop(1, 'rgba(0,0,0,1)'); c.fillStyle = g; c.fillRect(0, 0, SQ, 130);
      const x = S * SQ, y = (1 - V) * 130; c.lineWidth = 2; c.strokeStyle = '#fff'; c.beginPath(); c.arc(x, y, 6, 0, Math.PI * 2); c.stroke(); c.lineWidth = 1; c.strokeStyle = 'rgba(0,0,0,.4)'; c.beginPath(); c.arc(x, y, 7.5, 0, Math.PI * 2); c.stroke();
      const h = hb.getContext('2d'); h.clearRect(0, 0, hb.width, HB); const hg = h.createLinearGradient(0, 0, hb.width, 0); for (let i = 0; i <= 6; i++) hg.addColorStop(i / 6, hsv2hex(i * 60 % 360 + (i === 6 ? 359.9 - 0 : 0), 1, 1)); h.fillStyle = hg; h.fillRect(0, 0, hb.width, HB);
      const hx = H / 360 * hb.width; h.lineWidth = 2; h.strokeStyle = '#fff'; h.beginPath(); h.arc(Math.max(6, Math.min(hb.width - 6, hx)), HB / 2, 5, 0, Math.PI * 2); h.stroke();
      sw.style.background = val; if (doc().activeElement !== hexIn) hexIn.value = val; }
    function set(commitInput) { val = hsv2hex(H, S, V); drawAll(); if (commitInput && val !== inp.value) { inp.value = val; fire(inp, 'input'); } }
    let drag = null; const at = (cv, e) => { const b = cv.getBoundingClientRect(); return [Math.max(0, Math.min(1, (e.clientX - b.left) / b.width)), Math.max(0, Math.min(1, (e.clientY - b.top) / b.height))]; };
    const mv = e => { if (!drag || !(e.buttons & 1)) { drag = null; return; } const [u, v] = at(drag, e); if (drag === sq) { S = u; V = 1 - v; } else H = Math.min(359.9, u * 360); set(true); };
    sq.addEventListener('mousedown', e => { drag = sq; mv(Object.assign({}, e, { buttons: 1, clientX: e.clientX, clientY: e.clientY })); e.preventDefault(); });
    hb.addEventListener('mousedown', e => { drag = hb; mv(Object.assign({}, e, { buttons: 1, clientX: e.clientX, clientY: e.clientY })); e.preventDefault(); });
    G.addEventListener('mousemove', mv, true); const up = () => { drag = null; }; G.addEventListener('mouseup', up, true);
    hexIn.addEventListener('input', () => { const v = hex2(hexIn.value); if (!v) return; [H, S, V] = rgb2hsv(parseInt(v.slice(1, 3), 16), parseInt(v.slice(3, 5), 16), parseInt(v.slice(5, 7), 16)); set(true); });
    show(inp, root, { key(e) { if (e.key === 'Enter') { closePopup(true); e.preventDefault(); e.stopImmediatePropagation(); return false; } },
      close(commit) { G.removeEventListener('mousemove', mv, true); G.removeEventListener('mouseup', up, true); for (const c of [sq, hb]) c.width = c.height = 0;
        if (!commit && inp.value !== last) { inp.value = last; fire(inp, 'input'); } else if (inp.value !== last) fire(inp, 'change'); } });
    place(root, r, W, 220); drawAll(); };

  // ---- <input type=file>: the system's file picker; what's chosen becomes File objects (read like any Blob)
  G.__pwOpenFile = inp => {
    if (inp.disabled) return; const acc = String(inp.accept || '').split(',').map(s => s.trim()).filter(Boolean);
    const pats = acc.map(a => a.startsWith('.') ? '*' + a : a === 'image/*' ? '*.png;*.jpg;*.jpeg;*.gif;*.webp;*.bmp' : a === 'audio/*' ? '*.mp3;*.ogg;*.wav;*.m4a' : a === 'application/json' ? '*.json' : a === 'text/plain' ? '*.txt' : '').filter(Boolean).join(';');
    // the picker waits (like the browser's); the page goes on after it closes
    setTimeout(() => { const paths = G.__host.openFiles(acc.join(', '), pats, inp.multiple); if (!paths || !paths.length) { fire(inp, 'cancel'); return; }
      const files = []; for (const p of paths) { const by = G.__host.readFile(p); if (!by) continue; const name = String(p).split(/[\\/]/).pop(); files.push(new G.File([by], name, { type: mime(name) })); }
      const list = Object.assign(files.slice(), { item: i => files[i] || null }); Object.defineProperty(inp, 'files', { configurable: true, writable: true, value: list });
      inp._value = files.length ? 'C:\\fakepath\\' + files[0].name : ''; fire(inp, 'input'); fire(inp, 'change'); }, 0); };
  const mime = n => ({ json: 'application/json', png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', gif: 'image/gif', webp: 'image/webp', txt: 'text/plain', mp3: 'audio/mpeg', ogg: 'audio/ogg', wav: 'audio/wav', svg: 'image/svg+xml', zip: 'application/zip' })[String(n).split('.').pop().toLowerCase()] || '';
  // showPicker() opens the same pop-ups
  const IP = G.HTMLInputElement && G.HTMLInputElement.prototype; if (IP) IP.showPicker = function () { if (this.type === 'color') G.__pwOpenColor(this); else if (this.type === 'file') G.__pwOpenFile(this); };
  const SP = G.HTMLSelectElement && G.HTMLSelectElement.prototype; if (SP) SP.showPicker = function () { G.__pwOpenSelect(this); };

  // ---- scrollbars (classic, like Chrome on Windows): the track, the arrow buttons, the thumb; dragged, clicked, its buttons held
  const sbEls = new Set(); let sbDrag = null;
  G.__pwScrollbars = (b, M, clip, op, rect) => {
    const el = b.el, sw = b.sbw; if (!sw || !el) return; const cs = b.cs, P = G.__paint, Cc = G.__css; const rtl = cs.direction === 'rtl';
    const x = rtl ? b.px + b.bl : b.px + b.w - b.br - sw, y = b.py + b.bt, h = b.h - b.bt - b.bb; if (h <= 0) return;
    let thumbC = [.757, .757, .757, 1], trackC = [.945, .945, .945, 1]; const sc = cs.scrollbarColor;
    if (sc && sc !== 'auto') { const p = Cc.splitSpaces(sc); if (p.length >= 2) { thumbC = Cc.color(p[0], cs.color) || thumbC; trackC = Cc.color(p[1], cs.color) || trackC; } }
    const thin = cs.scrollbarWidth === 'thin', btn = thin ? 0 : Math.min(sw, h / 3); const mul = (c, k) => [c[0] * k, c[1] * k, c[2] * k, c[3] * op];
    rect(M, x, y, sw, h, [0, 0, 0, 0], mul(trackC, 1), 0, null, clip);
    const content = (b.ch || 0) + b.pt + b.pb, view = h, maxS = Math.max(0, content - view); const ty = y + btn, th = Math.max(0, h - 2 * btn);
    const thumbH = Math.min(th, Math.max(Math.min(18, th), th * view / Math.max(view, content))), thumbY = ty + (maxS > 0 ? (el._sy || 0) / maxS * (th - thumbH) : 0);
    const hot = sbDrag && sbDrag.el === el ? .78 : el._sbHover === 'thumb' ? .88 : 1; const ins = thin ? 2 : 2;
    if (maxS > 0 || cs.overflowY === 'scroll') rect(M, x + ins, thumbY, sw - 2 * ins, thumbH, [0, 0, 0, 0], mul(thumbC, hot), 0, null, clip);
    if (btn > 0 && P.chevron) { const ac = maxS > 0 ? [.31, .31, .31, op] : [.64, .64, .64, op]; P.chevron(M, x + sw / 2, y + btn / 2, sw * .5, ac, clip, true); P.chevron(M, x + sw / 2, y + h - btn / 2, sw * .5, ac, clip, false); }
    el._sbGeom = M ? null : { x, y, w: sw, h, btn, ty, th, thumbY, thumbH, maxS, view }; sbEls.add(el); };
  const sbAt = (cx, cy) => { for (const el of sbEls) { const g = el._sbGeom; if (!el.isConnected || !g || !el._box || !el._box.sbw) { sbEls.delete(el); continue; } if (cx >= g.x && cx < g.x + g.w && cy >= g.y && cy < g.y + g.h) return el; } return null; };
  let sbRepeat = null;
  Promise.resolve().then(() => {   // window's events exist once env.js has run
  G.addEventListener('mousedown', e => { if (e.button !== 0) return; const el = sbAt(e.clientX, e.clientY); if (!el) return; const g = el._sbGeom; e.preventDefault(); e.stopImmediatePropagation();
    const by = amount => { el.scrollTop = (el.scrollTop || 0) + amount; el.dispatchEvent(new G.Event('scroll')); };
    const hold = amount => { by(amount); clearTimeout(sbRepeat); const again = () => { by(amount); sbRepeat = setTimeout(again, 50); }; sbRepeat = setTimeout(again, 400); };
    if (e.clientY < g.ty) hold(-40); else if (e.clientY >= g.ty + g.th) hold(40);
    else if (e.clientY < g.thumbY) hold(-g.view * .875); else if (e.clientY >= g.thumbY + g.thumbH) hold(g.view * .875);
    else sbDrag = { el, y0: e.clientY, s0: el.scrollTop || 0, k: g.maxS / Math.max(1, g.th - g.thumbH) }; }, true);
  G.addEventListener('mousemove', e => { if (sbDrag) { if (!(e.buttons & 1)) { sbDrag = null; return; } sbDrag.el.scrollTop = sbDrag.s0 + (e.clientY - sbDrag.y0) * sbDrag.k; sbDrag.el.dispatchEvent(new G.Event('scroll')); e.stopImmediatePropagation(); return; }
    for (const el of sbEls) { const g = el._sbGeom; const on = g && e.clientX >= g.x && e.clientX < g.x + g.w && e.clientY >= g.thumbY && e.clientY < g.thumbY + g.thumbH ? 'thumb' : null; if (el._sbHover !== on) { el._sbHover = on; if (G.__pwInvalidate) G.__pwInvalidate(); } } }, true);
  G.addEventListener('mouseup', e => { clearTimeout(sbRepeat); if (sbDrag) { sbDrag = null; e.stopImmediatePropagation(); } }, true); });
  G.__pwClosePopup = closePopup;
})();
