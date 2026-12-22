/* PMS (PREMIUM Modular System): pick the game's parts (install) or add / remove them later (manage), like Halo MCC's
   "manage installed content". Mouse, keyboard or controller (D-pad / stick, A / ✕ choose, B / ○ back), on the PC and the console. */
'use strict';
const $ = s => document.querySelector(s);
const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const mb = b => !b ? '—' : b >= 1e9 ? (b / 1e9).toFixed(2) + ' GB' : b >= 1e6 ? (b / 1e6).toFixed(b >= 1e8 ? 0 : 1) + ' MB' : Math.max(1, Math.round(b / 1e3)) + ' KB';
let D = null, sel = new Set(), busy = false, kind = 'xbox';
const G = b => kind === 'ps' ? `<kbd>${{ a: '✕', b: '○' }[b]}</kbd>` : `<kbd>${b.toUpperCase()}</kbd>`;
const partSize = m => +m.unpacked || +m.size || 0;
function changes() {
  const add = D.modules.filter(m => !m.installed && (m.required || sel.has(m.id))), del = D.modules.filter(m => m.installed && !m.required && !sel.has(m.id));
  return { add, del, dl: add.reduce((s, m) => s + (+m.size || 0), 0), disk: add.reduce((s, m) => s + partSize(m), 0) - del.reduce((s, m) => s + partSize(m), 0) };
}
function draw(keepFocus) {
  const ae = document.activeElement, fid = keepFocus && ae && ae.dataset ? ae.dataset.id || ae.id : '';
  $('#game').textContent = D.name + (D.version ? ' · ' + D.version : '');
  $('#sys').textContent = D.console ? 'CONSOLE' : 'PC';
  const inst = D.mode === 'install';
  $('#note').innerHTML = (inst ? 'اختر أجزاء اللعبة اللي تبغى تنزل. تقدر تضيف أو تحذف أي جزء بعدين بدون ما تعيد تثبيت اللعبة.'
    : 'أضف أو احذف أجزاء اللعبة. اللعبة الأساسية تبقى، والحفظ ما يتأثر.')
    + (D.running ? '<br><b>اللعبة شغّالة الحين:</b> تنقفل (بعد ما تحفظ)، تتطبق التغييرات، وترجع تفتح.' : '');
  const base = `<div class="row req on" tabindex="-1"><span class="box"></span><span class="tx"><b>اللعبة الأساسية</b><small>لازم تكون موجودة.</small></span><span class="st in">${inst ? 'أساسي' : 'مثبّت'}</span><span class="sz">${mb(D.base)}</span></div>`;
  $('#list').innerHTML = base + D.modules.map(m => {
    const on = m.required || sel.has(m.id);
    const st = m.required ? '<span class="st in">أساسي</span>' : inst ? '' : m.installed && !on ? '<span class="st del">ينحذف</span>' : !m.installed && on ? '<span class="st add">ينزل</span>' : m.installed ? '<span class="st in">مثبّت</span>' : '<span class="st">غير مثبّت</span>';
    return `<button class="row${on ? ' on' : ''}${m.required ? ' req' : ''}" data-id="${esc(m.id)}"><span class="box"></span><span class="tx"><b>${esc(m.name)}</b>${m.desc ? `<small>${esc(m.desc)}</small>` : ''}</span>${st}<span class="sz">${mb(partSize(m))}</span></button>`;
  }).join('') + (D.modules.length ? '' : '<p class="note">هذي النسخة ما فيها أجزاء إضافية.</p>');
  const c = changes();
  if (inst) {
    const dl = (+D.baseDl || 0) + D.modules.filter(m => m.required || sel.has(m.id)).reduce((s, m) => s + (+m.size || 0), 0);
    const disk = (+D.base || 0) + D.modules.filter(m => m.required || sel.has(m.id)).reduce((s, m) => s + partSize(m), 0);
    $('#sum').innerHTML = `التحميل: <b>${mb(dl)}</b> · على القرص: <b>${mb(disk)}</b>${D.free ? ` · المتاح: <b>${mb(D.free)}</b>` : ''}`;
    $('#go').textContent = 'ثبّت'; $('#go').disabled = busy || (D.free && disk > D.free);
  } else {
    $('#sum').innerHTML = !c.add.length && !c.del.length ? 'ما فيه تغيير.' : `${c.add.length ? `ينزل: <b>${mb(c.dl)}</b>` : ''}${c.add.length && c.del.length ? ' · ' : ''}${c.del.length ? `ينحذف: <b>${c.del.map(m => esc(m.name)).join('، ')}</b>` : ''} · المساحة: <b>${c.disk >= 0 ? '+' : '−'}${mb(Math.abs(c.disk))}</b>`;
    $('#go').textContent = D.running && (c.add.length || c.del.length) ? 'طبّق وأعد تشغيل اللعبة' : 'طبّق'; $('#go').disabled = busy || (!c.add.length && !c.del.length);
  }
  $('#cancel').textContent = inst ? 'إلغاء' : 'إغلاق';
  $('#help').innerHTML = `${G('a')} اختيار · ${G('b')} ${inst ? 'إلغاء' : 'إغلاق'} · الأسهم للتنقل`;
  document.querySelectorAll('.row[data-id]').forEach(b => { b.onclick = () => toggle(b.dataset.id); b.onmouseenter = () => { if (!document.body.classList.contains('nomouse')) b.focus(); }; });
  const f = (fid && (document.querySelector(`[data-id="${CSS.escape(fid)}"]`) || document.getElementById(fid))) || (D.focus && document.querySelector(`[data-id="${CSS.escape(D.focus)}"]`)) || document.querySelector('.row[data-id]') || $('#go');
  if (f && !keepFocus) f.focus(); else if (f && fid) f.focus();
}
function toggle(id) { if (busy) return; const m = D.modules.find(x => x.id === id); if (!m || m.required) return; sel.has(id) ? sel.delete(id) : sel.add(id); draw(true); }
async function go() {
  if (busy || $('#go').disabled) return;
  const ids = D.modules.filter(m => m.required || sel.has(m.id)).map(m => m.id);
  if (D.mode === 'install') return PMSW.act('choose', ids);
  busy = true; document.body.classList.add('busy'); $('#err').textContent = ''; draw(true);
  try { await PMSW.act('apply', ids); } catch (e) { busy = false; document.body.classList.remove('busy'); $('#err').textContent = String(e && e.message || e).replace(/^Error invoking remote method '[^']+': (Error: )?/, ''); draw(true); }
}
function cancel() { if (!busy) PMSW.act('cancel'); }
$('#go').onclick = go; $('#cancel').onclick = cancel; $('#x').onclick = cancel;
PMSW.onProg(p => { const i = $('#prog i'); if (p && p.total) i.style.width = Math.min(100, p.received / p.total * 100) + '%';
  if (p && p.text) $('#sum').innerHTML = esc(p.text); });
/* keyboard and controller */
function move(dy) {
  const items = [...document.querySelectorAll('.row[data-id], #cancel, #go')].filter(e => !e.disabled);
  const i = items.indexOf(document.activeElement);
  const n = i < 0 ? items[0] : items[Math.max(0, Math.min(items.length - 1, i + dy))];
  if (n) { n.focus(); n.scrollIntoView({ block: 'nearest' }); }
}
function choose() { const a = document.activeElement; if (!a) return; if (a.dataset && a.dataset.id) toggle(a.dataset.id); else if (a.id === 'go') go(); else if (a.id === 'cancel' || a.id === 'x') cancel(); }
addEventListener('keydown', e => {
  const k = e.key;
  if (k === 'ArrowDown' || (k === 'Tab' && !e.shiftKey)) { e.preventDefault(); move(1); }
  else if (k === 'ArrowUp' || (k === 'Tab' && e.shiftKey)) { e.preventDefault(); move(-1); }
  else if (k === 'ArrowLeft' || k === 'ArrowRight') { e.preventDefault(); const a = document.activeElement; if (a && (a.id === 'go' || a.id === 'cancel')) (a.id === 'go' ? $('#cancel') : $('#go')).focus(); }
  else if (k === 'Enter' || k === ' ') { e.preventDefault(); choose(); }
  else if (k === 'Escape' || k === 'Backspace') { e.preventDefault(); cancel(); }
});
addEventListener('mousemove', () => document.body.classList.remove('nomouse'));
const last = {}, held = {};
function poll() {
  const pads = navigator.getGamepads ? [...navigator.getGamepads()].filter(Boolean) : [], now = performance.now();
  for (const p of pads) {
    kind = /054c|playstation|dualsense|dualshock|wireless controller/i.test(p.id) ? 'ps' : 'xbox';
    const b = i => !!(p.buttons[i] && p.buttons[i].pressed), ax = p.axes || [];
    const st = { a: b(0), b: b(1), up: b(12) || ax[1] < -.55, down: b(13) || ax[1] > .55, left: b(14) || ax[0] < -.55, right: b(15) || ax[0] > .55 };
    for (const [k, v] of Object.entries(st)) {
      const id = p.index + k, prev = last[id]; last[id] = v; if (!v) continue;
      const rep = k === 'up' || k === 'down' || k === 'left' || k === 'right';
      if (prev && !(rep && now > held[id])) continue;
      held[id] = now + (prev ? 110 : 320); document.body.classList.add('nomouse');
      if (k === 'a') choose(); else if (k === 'b') cancel();
      else if (k === 'up') move(-1); else if (k === 'down') move(1);
      else { const a = document.activeElement; if (a && (a.id === 'go' || a.id === 'cancel')) (a.id === 'go' ? $('#cancel') : $('#go')).focus(); else $('#go').focus(); }
    }
  }
  requestAnimationFrame(poll);
}
(async () => {
  try { D = await PMSW.data(); } catch (e) {}
  if (!D) { $('#note').textContent = 'ما قدرنا نجيب أجزاء اللعبة. تأكد من الإنترنت وجرّب مرة ثانية.'; $('#go').disabled = true; return; }
  document.body.classList.toggle('con', !!D.console);
  sel = new Set(D.mode === 'install' ? D.modules.filter(m => m.required || m.default !== false).map(m => m.id) : D.modules.filter(m => m.installed).map(m => m.id));
  if (D.mode === 'manage' && D.focus) { const m = D.modules.find(x => x.id === D.focus); if (m && !m.installed) sel.add(m.id); }
  draw(false); requestAnimationFrame(poll);
})();
