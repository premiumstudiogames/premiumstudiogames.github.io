// Premium Games · the store's look (0.0.66), from the design: a top bar (brand, search, who's online, bell, settings, me),
// the sections on the left, the store in the middle (a big featured game, then the games as cards with their state),
// and friends & voice on the right (drawn by social.js into #pgDock). Real data only: names, counts and states come from
// the account, the friends, and the games installed on this PC.
const $ = s => document.querySelector(s);
const isApp = !!window.premiumStudio;
const esc = s => String(s == null ? '' : s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const IC = {
  store: '<path d="M6 8h12l-1 12H7L6 8Z"/><path d="M9 8a3 3 0 0 1 6 0"/>',
  library: '<rect x="3" y="8" width="18" height="10" rx="4"/><path d="M8 11v4M6 13h4"/><circle cx="16" cy="12" r="1"/><circle cx="18" cy="14" r="1"/>',
  friends: '<path d="M4 6h11v8H8l-4 3V6Z"/><path d="M15 9h5v8l-3-2h-6v-1"/>',
  engine: '<path d="M12 3 3 8l9 5 9-5-9-5Z"/><path d="M3 8v8l9 5 9-5V8"/><path d="M12 13v8"/>',
  console: '<rect x="3" y="8" width="18" height="10" rx="4"/><path d="M8 11v4M6 13h4"/><circle cx="16" cy="12" r="1"/><circle cx="18" cy="14" r="1"/>',
  plus: '<path d="M12 4l2.4 4.9 5.4.8-3.9 3.8.9 5.4L12 16.4 7.2 18.9l.9-5.4-3.9-3.8 5.4-.8L12 4Z"/>',
  market: '<path d="M4 9h16l-1-4H5L4 9Z"/><path d="M5 9v10h14V9"/><path d="M10 19v-5h4v5"/>',
  workshop: '<path d="M14 6l4 4-8 8H6v-4l8-8Z"/><path d="M12 8l4 4"/>',
  downloads: '<path d="M12 4v11M7 10l5 5 5-5M5 20h14"/>',
  download: '<path d="M12 4v11M7 10l5 5 5-5M5 20h14"/>',
  studio: '<path d="M4 20V10M10 20V4M16 20v-7M22 20H2"/>',
  logout: '<path d="M10 5H5v14h5"/><path d="M14 8l4 4-4 4M18 12H9"/>',
  gear: '<circle cx="12" cy="12" r="3"/><path d="M12 2v3M12 19v3M2 12h3M19 12h3M4.9 4.9 7 7M17 17l2.1 2.1M4.9 19.1 7 17M17 7l2.1-2.1"/>',
  search: '<circle cx="11" cy="11" r="6"/><path d="m20 20-4.5-4.5"/>',
  users: '<circle cx="9" cy="9" r="3"/><path d="M3 19c0-3.3 2.7-6 6-6s6 2.7 6 6"/><path d="M16 6.5a2.5 2.5 0 1 1 0 5M18 19c0-2.4-1-4.4-2.6-5.5"/>'
};
const svg = k => `<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${IC[k] || ''}</svg>`;
const NAV = { store: ['المتجر', 'STORE'], library: ['المكتبة', 'LIBRARY'], friends: ['المجتمعات', 'COMMUNITY'], engine: ['محرك التطوير', 'GAME ENGINE'], console: ['وضع الكونسل', 'CONSOLE MODE'],
  plus: ['بريميوم بلس', 'PREMIUM PLUS'], market: ['السوق', 'MARKET'], workshop: ['الورشة', 'WORKSHOP'], downloads: ['التحميلات', 'DOWNLOADS'], download: ['حمّل التطبيق', 'GET THE APP'], studio: ['لوحة الاستوديو', 'STUDIO'] };

function build() {
  if (document.body.classList.contains('pg-shell')) return;
  const top = $('header.top .in'), tabs = $('#tabs'); if (!top || !tabs) return;
  document.body.classList.add('pg-shell'); if (isApp) document.body.classList.add('pg-app');
  // ---- the top bar: brand, search, online, bell, settings, me
  const brand = top.querySelector('.brand');
  if (brand) brand.innerHTML = `<img class="pg-ico" src="img/icon.png" alt=""><span class="pg-bt"><b>PREMIUM GAMES</b><i>بريميوم جيمز</i></span>`;
  const sr = document.createElement('label'); sr.className = 'pg-search'; sr.innerHTML = `${svg('search')}<input id="pgQ" type="search" autocomplete="off" placeholder="ابحث عن ألعاب، مجتمعات، مشاريع… | Search games, communities, projects…">`;
  brand.after(sr);
  const onl = document.createElement('div'); onl.className = 'pg-onl'; onl.id = 'pgOnl'; onl.innerHTML = `<i class="dot"></i><span>Online</span><span class="sep">/</span>${svg('users')}<span id="pgOnN">0</span><span class="lbl">أصدقاء متصلين</span>`;
  const gear = document.createElement('a'); gear.className = 'pg-gear'; gear.href = '#account'; gear.title = 'الإعدادات والحساب'; gear.innerHTML = svg('gear');
  const bell = $('#bell'), me = $('#me');
  sr.after(onl); if (bell) onl.after(bell); (bell || onl).after(gear);
  if (me) gear.after(me);
  // ---- the sections, on the left
  const side = document.createElement('aside'); side.id = 'pgSide';
  const links = [...tabs.querySelectorAll('a')]; const bp = $('a.bpbtn');
  const keyOf = a => a.classList.contains('navengine') ? 'engine' : a.dataset.v || '';
  const main = ['store', 'library', 'friends', 'engine'];
  const mk = (a, k) => { const badge = a.querySelector('.nbadge'); const [ar, en] = NAV[k] || [a.textContent.trim(), ''];
    a.innerHTML = `<span class="pg-ni">${svg(k)}</span><span class="pg-nt"><b>${ar}</b><small>${en}</small></span>`; if (badge) a.appendChild(badge); a.classList.add('pg-nav'); a.dataset.k = k; return a; };
  const nav1 = document.createElement('nav'); nav1.className = 'pg-n1';
  for (const k of main) { const a = links.find(x => keyOf(x) === k); if (a) nav1.appendChild(mk(a, k)); }
  if (bp) { bp.textContent = ''; nav1.appendChild(mk(bp, 'console')); bp.classList.remove('bpbtn'); }
  const nav2 = document.createElement('nav'); nav2.className = 'pg-n2';
  for (const a of links) { const k = keyOf(a); if (!main.includes(k)) nav2.appendChild(mk(a, k)); }
  tabs.id = 'tabsOld'; tabs.hidden = true; nav1.id = 'tabs';   // the store marks the open section on the links: they're the same links
  const foot = document.createElement('div'); foot.className = 'pg-sfoot';
  foot.innerHTML = `<div class="pg-meav" id="pgMeAv"></div><div class="pg-dl" id="pgDl">${svg('downloads')}<span class="pg-dlt"><b id="pgDlT">—</b><i class="pg-bar"><u id="pgDlB"></u></i></span></div>
    <button class="pg-nav pg-out" id="pgOut" type="button"><span class="pg-ni">${svg('logout')}</span><span class="pg-nt"><b>تسجيل الخروج</b><small>LOGOUT</small></span></button>`;
  side.append(nav1, nav2, foot); document.body.insertBefore(side, $('#main'));
  // ---- friends & voice on the right (social.js draws it)
  const dock = document.createElement('aside'); dock.id = 'pgDock'; dock.innerHTML = `<div class="pg-dh"><b>الأصدقاء والمجتمعات</b><small>FRIENDS &amp; VOICE</small></div><div id="pgDockIn"><p class="pg-empty">سجّل دخولك عشان تشوف أصدقاءك وتتكلم معهم.</p></div>`;
  document.body.insertBefore(dock, $('#main').nextSibling);
  // search: the games on the store page, as you type; Enter opens the first one
  const q = $('#pgQ');
  q.addEventListener('input', () => { if (!/^#?(store)?$/.test(location.hash.replace('#', '')) && q.value) location.hash = 'store'; filter(q.value); });
  q.addEventListener('keydown', e => { if (e.key === 'Enter') { const c = [...document.querySelectorAll('#grid .card')].find(x => !x.hidden); if (c) location.hash = c.getAttribute('href') || ''; } });
  $('#pgOut').onclick = logout;
  setInterval(tick, 1500); tick();
  if (isApp) wireApp();
}
function filter(v) { const k = String(v || '').trim().toLowerCase(); for (const c of document.querySelectorAll('#grid .card, #soonSec .card, .soon .card')) c.hidden = !!k && !c.textContent.toLowerCase().includes(k); }
// sign out: the account page has the button; open it and press it
function logout() { location.hash = 'account'; let n = 0; const t = setInterval(() => { const b = [...document.querySelectorAll('#acct button, #prof button, section[data-view="account"] button')].find(x => /تسجيل الخروج|خروج/.test(x.textContent)); if (b || ++n > 40) { clearInterval(t); if (b) b.click(); } }, 150); }

// ---- what changes: who I am, friends online, downloads, the featured game, the cards' states
let INST = {}, LATEST = {}, PROG = null, FREE = 0;
function tick() {
  const me = $('#me'), signed = me && !me.hidden;
  document.body.classList.toggle('pg-guest', !signed);
  const av = $('#meAv'), mav = $('#pgMeAv'); if (mav && av) mav.innerHTML = av.innerHTML; if (mav) mav.style.cssText = av ? av.getAttribute('style') || '' : '';
  const S = window.__social; let n = 0; if (S && S.pres) { const now = Date.now(); for (const [id, p] of Object.entries(S.pres)) { const f = (S.friends || {})[id]; const t = p && p.at ? (p.at.toMillis ? p.at.toMillis() : p.at.seconds * 1000 || +p.at) : 0; if (f && f.status === 'ok' && p.state !== 'invisible' && now - t < 6 * 60000) n++; } }
  const nn = $('#pgOnN'); if (nn) nn.textContent = n.toLocaleString('en-US');
  const onl = $('#pgOnl'); if (onl) onl.classList.toggle('off', !signed);
  // downloads / free space in the sidebar
  const dt = $('#pgDlT'), db = $('#pgDlB');
  if (dt && db) { if (PROG && PROG.total && PROG.received < PROG.total) { dt.textContent = gb(PROG.received) + ' / ' + gb(PROG.total) + (PROG.speed ? ' · ' + mb(PROG.speed) + '/s' : ''); db.style.width = Math.min(100, PROG.received / PROG.total * 100) + '%'; }
    else { const chip = $('#dlChipT'); const busy = chip && !$('#dlChip').hidden && chip.textContent; dt.textContent = busy || (FREE ? gb(FREE) + ' متوفرة' : (isApp ? '—' : 'حمّل التطبيق للألعاب')); db.style.width = busy ? '50%' : '0'; } }
  hero(); cards();
}
const gb = b => (b / 1073741824).toFixed(1) + ' GB', mb = b => Math.round(b / 1048576) + ' MB';
function wireApp() {
  const P = window.premiumStudio;
  const load = async () => { try { INST = (await P.getInstalled()) || {}; } catch (e) {} try { LATEST = (await P.getLatest()) || {}; } catch (e) {} try { const d = await P.disk(); FREE = d && d.free || 0; } catch (e) {} cards(true); hero(true); };
  load(); setInterval(load, 60000); try { P.onInstalledChanged(load); } catch (e) {}
  let last = 0, lastB = 0; try { P.onProgress(p => { if (!p || p.phase === 'clear') { PROG = null; return; } const now = Date.now(); if (p.received != null) { if (last && now > last) { const sp = (p.received - lastB) / ((now - last) / 1000); if (sp >= 0) PROG = Object.assign({}, p, { speed: sp }); } else PROG = Object.assign({}, p); last = now; lastB = p.received; } }); } catch (e) {}
}
const vnum = v => String(v || '').split('.').map(n => n.padStart(4, '0')).join('.');
const idOf = a => (a.getAttribute('href') || '').replace(/^#/, '').split('?')[0];
const stateOf = id => { const i = INST[id]; if (!i) return 'avail'; const l = LATEST[id] || LATEST[String(id).split('--')[0]]; if (l && l.version && i.version && vnum(l.version) > vnum(i.version)) return 'update'; return 'inst'; };
const isPge = id => /pge/.test(id);
// the cards: their state on the picture (INSTALLED / UPDATE AVAILABLE / AVAILABLE), and a play button on an installed one
function cards(force) {
  for (const c of document.querySelectorAll('#grid .card')) { const id = idOf(c); if (!id) continue; const st = isApp ? stateOf(id) : 'avail'; const sig = st + (INST[id] || {}).version;
    if (c.dataset.pg === sig && !force) continue; c.dataset.pg = sig; c.querySelectorAll('.pg-badge,.pg-sub,.pg-play').forEach(x => x.remove());
    const art = c.querySelector('.art'), body = c.querySelector('.body'); if (!art || !body) continue;
    const b = document.createElement('span'); b.className = 'pg-badge ' + st; b.textContent = st === 'inst' ? 'INSTALLED' : st === 'update' ? '● UPDATE AVAILABLE' : isPge(id) && isApp ? 'Open in Engine' : '● AVAILABLE'; if (st === 'avail' && isPge(id) && isApp) b.className = 'pg-badge eng'; art.appendChild(b);
    const sub = document.createElement('div'); sub.className = 'pg-sub'; const v = (INST[id] || {}).version;
    sub.innerHTML = st === 'inst' ? `INSTALLED${v ? ' · ' + esc(v) : ''}` : st === 'update' ? 'UPDATE AVAILABLE <i class="pg-bar"><u style="width:62%"></u></i>' : 'AVAILABLE · متوفر الآن';
    body.appendChild(sub);
    if (st !== 'avail') { const p = document.createElement('button'); p.className = 'pg-play'; p.type = 'button'; p.title = st === 'update' ? 'حدّث والعب' : 'العب'; p.innerHTML = '<svg viewBox="0 0 24 24"><path d="M8 5v14l11-7z" fill="currentColor"/></svg>';
      p.onclick = e => { e.preventDefault(); e.stopPropagation(); try { window.premiumStudio.launch(id); } catch (er) { location.hash = id; } }; body.appendChild(p); } }
}
// the featured game: big picture, its name and line, «العب الآن», «صفحة المجتمع», «محرك اللعبة», and how many friends play it now
function hero(force) {
  const h = $('#hero'); if (!h) return; const side = h.querySelector('.side'); if (!side) return; const row = side.querySelector('.row'); if (!row) return;
  const page = row.querySelector('a.btn[href^="#"]'), id = page ? idOf(page) : ''; const sig = id + stateOf(id) + (force ? Math.random() : '');
  [...row.children].forEach(x => { if (!x.classList.contains('pg-hb')) x.classList.add('pg-hide'); });
  if (row.dataset.pg === sig && row.querySelector('.pg-hb')) { friendsOn(side, id); return; } row.dataset.pg = sig;
  row.querySelectorAll('.pg-hb').forEach(x => x.remove()); [...row.children].forEach(x => x.classList.add('pg-hide'));
  const st = isApp ? stateOf(id) : 'avail';
  const play = document.createElement(st === 'avail' ? 'a' : 'button'); play.className = 'btn pg-hb pg-go'; play.innerHTML = 'PLAY NOW • العب الآن';
  if (st === 'avail') play.href = '#' + id; else { play.type = 'button'; play.onclick = () => { try { window.premiumStudio.launch(id); } catch (e) { location.hash = id; } }; }
  const com = document.createElement('a'); com.className = 'btn pg-hb pg-2'; com.href = '#workshop'; com.innerHTML = '<b>صفحة المجتمع</b><small>COMMUNITY</small>';
  row.append(play, com);
  if (isPge(id)) { const eng = document.createElement('a'); eng.className = 'btn pg-hb pg-2'; eng.href = 'engine/'; eng.innerHTML = '<b>محرك اللعبة</b><small>OPEN IN ENGINE</small>'; row.appendChild(eng); }
  friendsOn(side, id);
}
function friendsOn(side, id) { let el = side.querySelector('.pg-live'); if (!el) { el = document.createElement('div'); el.className = 'pg-live'; side.querySelector('.row').after(el); }
  const S = window.__social; let n = 0; const base = String(id).split('--')[0].replace(/-pge$/, '');
  if (S && S.pres) for (const [fid, p] of Object.entries(S.pres)) { const f = (S.friends || {})[fid]; if (!f || f.status !== 'ok' || !p || !p.game) continue; const t = p.at ? (p.at.toMillis ? p.at.toMillis() : p.at.seconds * 1000) : 0; if (Date.now() - t < 6 * 60000 && String(p.game).includes(base)) n++; }
  const h = `${svg('users')}<span>${n.toLocaleString('en-US')} من أصدقائك يلعبونها الآن</span>`; if (el.dataset.h !== h) { el.dataset.h = h; el.innerHTML = h; } }

const CSS = `
body.pg-shell{--pg-bg:#11171d;--pg-pan:#161d24;--pg-card:#1b232b;--pg-line:#26313b;--pg-tx:#e6ecf1;--pg-mut:#8d99a6;--pg-g:#35b866;--pg-g2:#24894a;background:var(--pg-bg)!important}
body.pg-shell header.top{position:fixed!important;top:0;left:0;right:0;height:84px;z-index:60;background:var(--pg-pan)!important;backdrop-filter:none;border-bottom:1px solid var(--pg-line)}
body.pg-shell header.top .in{max-width:none!important;height:100%;padding:0 28px!important;gap:22px!important;direction:ltr}
body.pg-app header.top{-webkit-app-region:drag}body.pg-app header.top .in{padding-right:156px!important}
body.pg-app header.top :is(a,button,input,label,.bell,.me){-webkit-app-region:no-drag}
.pg-shell .brand{display:flex;align-items:center;gap:12px;text-decoration:none;flex:0 0 auto}.pg-shell .brand .pg-ico{width:52px;height:52px;border-radius:12px;box-shadow:0 0 0 1px #ffffff14}
.pg-shell .brand .pg-bt{display:flex;flex-direction:column;line-height:1.05}.pg-shell .brand .pg-bt b{font:700 21px 'Chakra Petch',sans-serif;color:#f0c64a;letter-spacing:.02em}.pg-shell .brand .pg-bt i{font:700 22px 'Reem Kufi',sans-serif;font-style:normal;color:#f0c64a;direction:rtl}
.pg-search{flex:0 1 640px;display:flex;align-items:center;gap:10px;background:#11171d;border:1px solid #33404c;border-radius:10px;padding:0 14px;height:46px;margin-inline-start:40px;color:var(--pg-mut)}
.pg-search svg{width:20px;height:20px;flex:0 0 auto}.pg-search input{flex:1;background:none;border:0;outline:0;color:var(--pg-tx);font:400 15px 'Readex Pro',sans-serif;direction:rtl}
.pg-onl{margin-inline-start:auto;display:flex;align-items:center;gap:7px;color:#cfd8e0;font:500 16px 'Readex Pro',sans-serif;white-space:nowrap}.pg-onl .dot{width:10px;height:10px;border-radius:50%;background:var(--pg-g);box-shadow:0 0 8px var(--pg-g)}
.pg-onl.off .dot{background:#6b7682;box-shadow:none}.pg-onl svg{width:20px;height:20px}.pg-onl .sep{opacity:.6}.pg-onl .lbl{font-size:13px;color:var(--pg-mut)}
.pg-gear{color:#cfd8e0;display:grid;place-items:center;width:40px;height:40px}.pg-gear svg{width:24px;height:24px}
.pg-shell .bell{order:0}.pg-shell .bellbtn{font-size:20px;background:none;border:0;color:#cfd8e0}
.pg-shell #me{gap:10px}.pg-shell #me .mewho small{display:none}.pg-shell #me .av{width:46px;height:46px;border-radius:50%}
.pg-shell .coinchip,.pg-shell .dlchip{display:none!important}
#pgSide{position:fixed;top:84px;left:0;bottom:0;width:268px;z-index:40;background:var(--pg-pan);border-right:1px solid var(--pg-line);display:flex;flex-direction:column;padding:26px 16px 18px;direction:ltr;overflow-y:auto}
#pgSide nav{display:flex;flex-direction:column;gap:6px}#pgSide .pg-n2{margin-top:14px;padding-top:12px;border-top:1px solid var(--pg-line);gap:2px}
.pg-nav{display:flex;align-items:center;gap:16px;padding:12px 16px;border-radius:10px;color:#cfd8e0;text-decoration:none;border:0;background:none;cursor:pointer;position:relative;text-align:left;font:inherit;border-bottom:0!important}
.pg-nav:hover{background:#1d2630}.pg-nav[aria-current="page"]{background:#1f3a2b;color:#fff}.pg-nav[aria-current="page"]::before{content:'';position:absolute;left:-16px;top:6px;bottom:6px;width:4px;border-radius:2px;background:var(--pg-g)}
.pg-nav[aria-current="page"] .pg-ni{color:var(--pg-g)}
.pg-ni svg{width:30px;height:30px}.pg-nt{display:flex;flex-direction:column;line-height:1.15}.pg-nt b{font:600 19px 'Readex Pro',sans-serif;direction:rtl;text-align:left}.pg-nt small{font:500 12.5px 'Readex Pro',sans-serif;color:var(--pg-mut);letter-spacing:.04em}
#pgSide .pg-n2 .pg-nav{padding:7px 16px}#pgSide .pg-n2 .pg-ni svg{width:22px;height:22px}#pgSide .pg-n2 .pg-nt b{font-size:15px}#pgSide .pg-n2 .pg-nt small{font-size:11px}
.pg-nav .nbadge{position:absolute;left:38px;top:8px}
.pg-sfoot{margin-top:auto;border-top:1px solid var(--pg-line);padding-top:16px;display:flex;flex-direction:column;gap:14px}
.pg-meav{width:46px;height:46px;border-radius:50%;margin-inline-start:16px;display:grid;place-items:center;overflow:hidden;font:700 18px 'Readex Pro'}
.pg-meav:empty{display:none}
.pg-dl{display:flex;align-items:center;gap:16px;padding:0 16px;color:#cfd8e0}.pg-dl svg{width:28px;height:28px;flex:0 0 auto}.pg-dlt{flex:1;display:flex;flex-direction:column;gap:7px}.pg-dlt b{font:500 16px 'Readex Pro';direction:ltr}
.pg-bar{display:block;height:6px;border-radius:3px;background:#2a343e;overflow:hidden}.pg-bar u{display:block;height:100%;width:0;background:var(--pg-g);border-radius:3px}
.pg-guest .pg-out,.pg-guest #pgDock .pg-dlist{display:none}
body.pg-shell #main{max-width:none!important;margin:84px 360px 0 268px!important;padding:30px 34px 60px!important;width:auto!important}
body.pg-shell footer.foot{margin:0 360px 0 268px}
#pgDock{position:fixed;top:84px;right:0;bottom:0;width:360px;z-index:40;background:var(--pg-pan);border-left:1px solid var(--pg-line);padding:24px 18px;display:flex;flex-direction:column;gap:14px;overflow-y:auto;direction:ltr}
.pg-dh b{display:block;font:700 22px 'Readex Pro';color:#fff;direction:rtl;text-align:left}.pg-dh small{font:500 13px 'Readex Pro';color:var(--pg-mut);letter-spacing:.05em}
#pgDockIn{display:flex;flex-direction:column;gap:14px;flex:1;min-height:0}.pg-empty{color:var(--pg-mut);font-size:14px}
@media (max-width:1280px){#pgDock{display:none}body.pg-shell #main,body.pg-shell footer.foot{margin-right:0!important}}
@media (max-width:900px){#pgSide{width:76px;padding-inline:8px}.pg-nt,.pg-dlt,.pg-meav{display:none}body.pg-shell #main,body.pg-shell footer.foot{margin-left:76px!important}.pg-search{margin:0}.pg-shell .brand .pg-bt{display:none}.pg-onl .lbl{display:none}}
/* the featured game */
body.pg-shell #hero{position:relative;display:block!important;height:clamp(380px,52vh,640px);border-radius:18px;overflow:hidden;border:1px solid var(--pg-line);background:#0d1216;padding:0!important;grid-template-columns:none!important}
body.pg-shell #hero .art{position:absolute!important;inset:0;width:100%!important;height:100%!important}body.pg-shell #hero .art :is(canvas,img,video){width:100%!important;height:100%!important;object-fit:cover;display:block}
body.pg-shell #hero .side{position:absolute!important;left:0;right:0;bottom:0;padding:120px 44px 34px!important;background:linear-gradient(180deg,transparent,rgba(8,11,14,.75) 45%,rgba(8,11,14,.92))!important;direction:ltr;text-align:left;display:flex;flex-direction:column;gap:12px;border:0!important}
body.pg-shell #hero :is(.eyebrow,.tags,.price){display:none!important}
body.pg-shell #hero .gtitle{font:700 clamp(36px,4vw,64px) 'Chakra Petch',sans-serif!important;color:#fff!important;margin:0;text-shadow:0 3px 18px rgba(0,0,0,.6);direction:ltr}
body.pg-shell #hero .side>.muted{font:400 clamp(16px,1.6vw,24px) 'Readex Pro'!important;color:#dfe6ec!important;direction:rtl;text-align:left}
body.pg-shell #hero .row{display:flex;gap:16px;flex-wrap:wrap;direction:ltr;margin-top:10px}body.pg-shell #hero .row .pg-hide{display:none!important}
.pg-hb{border-radius:10px!important;height:62px;padding:0 26px!important;display:inline-flex!important;flex-direction:column;justify-content:center;text-decoration:none}
.pg-go{background:linear-gradient(180deg,#3fc272,#2a9653)!important;color:#fff!important;border:1px solid #5fe393!important;font:700 21px 'Readex Pro'!important;box-shadow:0 0 22px rgba(60,200,110,.3)}
.pg-2{background:rgba(22,29,36,.85)!important;border:1px solid #3a4652!important;color:#fff!important;align-items:flex-start}.pg-2 b{font:600 19px 'Readex Pro';direction:rtl}.pg-2 small{font:500 13px 'Readex Pro';color:var(--pg-mut);letter-spacing:.04em}
.pg-live{display:flex;align-items:center;gap:8px;color:#4fd486;font:500 15px 'Readex Pro'}.pg-live svg{width:18px;height:18px}
body.pg-shell #hero .dots{position:absolute;right:34px;bottom:30px}
/* the game cards */
body.pg-shell #grid{direction:ltr;grid-template-columns:repeat(auto-fill,minmax(260px,1fr))!important;gap:26px!important}
body.pg-shell #grid .card{border-radius:14px!important;background:var(--pg-card)!important;border:1px solid #2e3944!important;overflow:hidden;position:relative;box-shadow:0 8px 24px rgba(0,0,0,.25)}
body.pg-shell #grid .card .art{position:relative}body.pg-shell #grid .card .body{position:relative;padding:14px 18px 16px!important;direction:ltr;text-align:left}
body.pg-shell #grid .card .t{font:700 19px 'Chakra Petch',sans-serif!important;color:#fff;text-transform:uppercase}body.pg-shell #grid .card .body>.muted,body.pg-shell #grid .card .ft{display:none!important}
.pg-badge{position:absolute;top:12px;left:12px;background:rgba(14,19,24,.86);border:1px solid #3a4652;color:#e6ecf1;font:600 13px 'Readex Pro';padding:3px 10px;border-radius:7px}
.pg-badge.update{background:#1e8a4c;border-color:#40c475}.pg-badge.avail{background:#1e8a4c;border-color:#40c475}.pg-badge.eng{left:auto;right:12px;background:#f0c64a;color:#1c1500;border-color:#f6d97a}
.pg-sub{font:500 14px 'Readex Pro';color:var(--pg-mut);margin-top:4px;display:flex;align-items:center;gap:10px}.pg-sub .pg-bar{flex:1;max-width:100px}
.pg-play{position:absolute;right:16px;top:50%;transform:translateY(-50%);width:50px;height:50px;border-radius:50%;border:2px solid #5fe393;background:#2a9653;color:#fff;display:grid;place-items:center;cursor:pointer}.pg-play svg{width:22px;height:22px}
`;
const st = document.createElement('style'); st.textContent = CSS; document.head.appendChild(st);
const go = () => { try { build(); } catch (e) { console.warn('shell', e); } };
if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', go); else go();
let moT = 0; const mo = new MutationObserver(() => { if (moT) return; moT = setTimeout(() => { moT = 0; try { cards(); hero(); } catch (e) {} }, 120); }); setTimeout(() => { const m = $('#main'); if (m) mo.observe(m, { childList: true, subtree: true }); }, 500);
window.__pgShell = { tick, cards, hero };
