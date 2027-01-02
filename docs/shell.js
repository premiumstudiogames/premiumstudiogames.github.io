// Premium Gems · the app's look (0.0.68), from the design: a dark operations hub. A top bar (the Premium Gems mark, "Operational
// Hub", the Premium Gems / Premium Engine tabs, Online, notifications, the window's buttons), the sections on the left, and the
// pages: the store (the games as cards: art, state, name, price; filters and search), the library (your games on the left, the
// one you pick big on the right with Play), settings (categories on the left, their settings on the right), tools, your operator
// profile, and the engine (your projects, and installing the engine). The sign-in screen: pick an account, or sign in.
// Real data only: the games, prices, states, sizes, play time, projects and settings are the store's, this computer's and yours.
import { SOON } from './soon.js?v=2';
import { GAMES as GDATA } from './games-data.js?v=5';
import { startAvatars, onAvatar, pickPicture, setAvatar, avatarOf, myAvatar } from './avatar.js?v=1';
import { startLicenses, onLicenses, hasLicense, licensesSection, licenseCard, myLicenses } from './licenses.js?v=1';
// a game's name: its engine goes in its details, not its name (a Premium Engine copy is told apart with "PE")
const noEngine = t => String(t || '').split(/\s*[·•]\s*/).filter(x => x && !/Premium Engine/i.test(x)).join(' · ').trim();   // a details line without the part that names the engine
const pubName = n => String(n || '').replace(/\s*[·\-–]\s*Premium Engine(\s*\d+)?\s*$/i, ' PE').trim();
// our games' covers (drawn from their store art, sharp at any screen scale)
const COVER = { 'blockfall': 1, 'blockfall-pge': 1, 'blocki-cpp': 1, 'last-recording-cpp': 1, 'shift13-cpp': 1 };
// upcoming games without art yet: a clean white frame with a camera in the middle
const PH = '<i class="pg-ph" aria-hidden="true"></i>';
const PIC = (src, cls, lazy) => PH + (src ? `<img class="${cls}" src="${src}" alt=""${lazy ? ' loading="lazy"' : ''} decoding="async" onerror="this.remove()">` : '');
const soonArt = (sid, cls) => PIC(SOON_BY[sid] && SOON_BY[sid].plain ? '' : `img/soon/${sid}.jpg`, cls, true);
// a game's pictures (its page shows them big, with the gallery under): the coming games' art, our games' covers and screenshots
const SHOTS = { 'blockfall': ['img/covers/blockfall.jpg', 'img/shots/blockfall-1.jpg', 'img/shots/blockfall-2.jpg', 'img/shots/blockfall-3.jpg'],
  'blockfall-pge': ['img/covers/blockfall-pge.jpg', 'img/shots/blockfall-1.jpg', 'img/shots/blockfall-2.jpg', 'img/shots/blockfall-3.jpg'],
  'blocki-cpp': ['img/covers/blocki-cpp.jpg', 'img/shots/blocki-cpp-1.jpg', 'img/shots/blocki-cpp-2.jpg', 'img/shots/blocki-cpp-3.jpg', 'img/shots/blocki-cpp-4.jpg', 'img/shots/blocki-cpp-5.jpg'],
  'last-recording-cpp': ['img/covers/last-recording.jpg', 'img/shots/last-recording-cpp-1.jpg?v=2', 'img/shots/last-recording-cpp-2.jpg?v=2', 'img/shots/last-recording-cpp-3.jpg?v=2'],
  'shift13-cpp': ['img/covers/shift13-cpp.jpg', 'img/shots/shift13-cpp-1.jpg', 'img/shots/shift13-cpp-2.jpg', 'img/shots/shift13-cpp-3.jpg'] };
const picsOf = id => (window.PG_LIVE_PICS && window.PG_LIVE_PICS[id] ? [window.PG_LIVE_PICS[id].cover, ...window.PG_LIVE_PICS[id].shots].filter(Boolean) : null) || SHOTS[id] || (window.PG_PICS && window.PG_PICS[id] ? [window.PG_PICS[id].cover, ...(window.PG_PICS[id].shots || [])].filter(Boolean) : null) || (SOON_BY[id] ? (SOON_BY[id].plain ? [] : [`img/soon/${id}.jpg`, ...[1, 2, 3].map(k => `img/soon/g/${id}-${k}.jpg`)]) : []);
const coverOf = id => window.PG_LIVE_PICS && window.PG_LIVE_PICS[id] && window.PG_LIVE_PICS[id].cover ? window.PG_LIVE_PICS[id].cover : COVER[id] ? `img/covers/${id}.jpg` : (window.PG_PICS && window.PG_PICS[id] && window.PG_PICS[id].cover) || '';   // engine games: their own cover (Premium Cloud)
const SOON_BY = Object.fromEntries(SOON.map(g => [g.id, g]));
const SOON_ID = Object.fromEntries(SOON.map(g => [g.title.toUpperCase(), g.id]));
const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const P = window.premiumStudio || null, isApp = !!P;
const esc = s => String(s == null ? '' : s).replace(/[&<>"]/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
const LS = { get(k, d) { try { const v = localStorage.getItem(k); return v == null ? d : JSON.parse(v); } catch (e) { return d; } }, set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} } };
const IC = {
  cart: '<path d="M3 4h2.2l2.3 10.6a1.4 1.4 0 0 0 1.4 1.1h8.6a1.4 1.4 0 0 0 1.4-1.1L20.5 8H6.1"/><circle cx="9.5" cy="19.6" r="1.4"/><circle cx="17" cy="19.6" r="1.4"/><path d="M12 10.5h5"/>', plusbox: '<rect x="3.5" y="3.5" width="17" height="17" rx="3.5"/><path d="M12 8v8M8 12h8"/>', x: '<path d="M6 6l12 12M18 6 6 18"/>',
  store: '<path d="M3 5h2l2.2 10.2a1 1 0 0 0 1 .8h8.9a1 1 0 0 0 1-.8L20 8H6.2"/><circle cx="9" cy="19.5" r="1.3"/><circle cx="17" cy="19.5" r="1.3"/>',
  library: '<path d="M7 9h10a4 4 0 0 1 3.9 4.9l-.8 3.4a2 2 0 0 1-3.4.9L15 16H9l-1.7 2.2a2 2 0 0 1-3.4-.9l-.8-3.4A4 4 0 0 1 7 9Z"/><path d="M8 12v2.5M6.8 13.2h2.5"/><circle cx="15.5" cy="12.5" r=".8"/><circle cx="17.3" cy="14.2" r=".8"/>',
  settings: '<circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1Z"/>',
  tools: '<path d="M14.7 6.3a4 4 0 0 0-5.4 5.2L3.6 17.2a1.6 1.6 0 0 0 2.3 2.3l5.6-5.7a4 4 0 0 0 5.2-5.4l-2.3 2.3-2.1-.5-.5-2.1 2.9-1.8Z"/>',
  user: '<circle cx="12" cy="8" r="4"/><path d="M4 21c.8-4 4-6 8-6s7.2 2 8 6"/>',
  logout: '<path d="M14 4h4a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-4"/><path d="M10 16l-4-4 4-4M6 12h10"/>',
  music: '<path d="M4 9.5h3.5L12 5.5v13l-4.5-4H4z"/><path d="M15.5 9a4 4 0 0 1 0 6"/><path d="M18 6.5a7.5 7.5 0 0 1 0 11"/>',
  mute: '<path d="M4 9.5h3.5L12 5.5v13l-4.5-4H4z"/><path d="m16 9.5 5 5M21 9.5l-5 5"/>',
  bell: '<path d="M6 16V11a6 6 0 1 1 12 0v5l1.5 2h-15Z"/><path d="M10 20a2 2 0 0 0 4 0"/>',
  search: '<circle cx="11" cy="11" r="6.5"/><path d="m20 20-4.2-4.2"/>',
  sq: '<rect x="4" y="4" width="7" height="7" rx="1"/><rect x="13" y="4" width="7" height="7" rx="1"/><rect x="4" y="13" width="7" height="7" rx="1"/><rect x="13" y="13" width="7" height="7" rx="1"/>',
  rows: '<rect x="4" y="4.5" width="16" height="6" rx="1"/><rect x="4" y="13.5" width="16" height="6" rx="1"/>',
  mix: '<rect x="4" y="4" width="16" height="7" rx="1"/><rect x="4" y="13" width="7" height="7" rx="1"/><rect x="13" y="13" width="7" height="7" rx="1"/>',
  cube: '<path d="M12 3 4 7.5v9L12 21l8-4.5v-9Z"/><path d="M4 7.5 12 12l8-4.5M12 12v9"/>',
  folder: '<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2Z"/>',
  doc: '<path d="M7 3h7l5 5v13H7Z"/><path d="M14 3v5h5M10 13h6M10 17h6"/>',
  play: '<path d="M8 5v14l11-7Z" fill="currentColor"/>', plus: '<path d="M12 5v14M5 12h14"/>',
  dl: '<path d="M12 4v11M7 10l5 5 5-5M5 20h14"/>', check: '<path d="m5 12 4.5 4.5L19 7"/>', star: '<path d="m12 4 2.4 4.9 5.4.8-3.9 3.8.9 5.4L12 16.4l-4.8 2.5.9-5.4-3.9-3.8 5.4-.8Z"/>',
  monitor: '<rect x="3" y="4" width="18" height="12" rx="1.5"/><path d="M8 20h8M12 16v4"/>', audio: '<path d="M4 9h4l5-4v14l-5-4H4Z"/><path d="M16 9a4 4 0 0 1 0 6M18.5 6.5a7.5 7.5 0 0 1 0 11"/>',
  globe: '<circle cx="12" cy="12" r="9"/><path d="M3 12h18M12 3a14 14 0 0 1 0 18M12 3a14 14 0 0 0 0 18"/>', shield: '<path d="M12 3 5 6v6c0 4.5 3 7.5 7 9 4-1.5 7-4.5 7-9V6Z"/>',
  hourglass: '<path d="M7 3h10M7 21h10M8 3c0 5 8 5 8 9s-8 4-8 9M16 3c0 5-8 5-8 9s8 4 8 9"/>', expand: '<path d="M4 9V4h5M15 4h5v5M20 15v5h-5M9 20H4v-5"/>',
  community: '<circle cx="9" cy="9" r="3"/><path d="M3 19c0-3.3 2.7-6 6-6s6 2.7 6 6"/><path d="M16 6.5a2.5 2.5 0 1 1 0 5M18 19c0-2.4-1-4.4-2.6-5.5"/>', market: '<path d="M4 9h16l-1.2-4H5.2Z"/><path d="M5 9v10h14V9M10 19v-5h4v5"/>',
  shot: '<rect x="3" y="6" width="18" height="13" rx="2"/><circle cx="12" cy="12.5" r="3.5"/><path d="M8 6l1.5-2h5L16 6"/>', coin: '<circle cx="12" cy="12" r="8"/><path d="M12 7v10M9.5 9.5h4a1.5 1.5 0 0 1 0 3h-3a1.5 1.5 0 0 0 0 3h4"/>',
  chart: '<path d="M4 20V10M10 20V4M16 20v-7M22 20H2"/>',
  mail: '<rect x="3" y="5" width="18" height="14" rx="2"/><path d="m3 7 9 6 9-6"/>', mic: '<rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3"/>',
  micoff: '<path d="M15 9V6a3 3 0 0 0-5.6-1.5M9 9v2a3 3 0 0 0 4.6 2.5M5 11a7 7 0 0 0 11 5.7M19 11a7 7 0 0 1-.5 2.5M12 18v3M3 3l18 18"/>',
  compass: '<circle cx="12" cy="12" r="9"/><path d="m15.5 8.5-2 5-5 2 2-5z"/>', screen: '<rect x="3" y="4" width="18" height="12" rx="1.5"/><path d="M8 20h8M12 16v4"/>',
  phone: '<path d="M5 4h3l2 5-2.5 1.5a11 11 0 0 0 6 6L15 14l5 2v3a2 2 0 0 1-2 2A16 16 0 0 1 3 6a2 2 0 0 1 2-2"/>', hangup: '<path d="M3 15c5-5 13-5 18 0l-2.5 2.5-3.5-2v-2.5a12 12 0 0 0-6 0v2.5l-3.5 2z"/>',
  chat: '<path d="M4 5h16v11H9l-5 4z"/>', hash: '<path d="M5 9h15M4 15h15M10 3 8 21M16 3l-2 18"/>', speaker: '<path d="M4 9h4l5-4v14l-5-4H4Z"/><path d="M16 9a4 4 0 0 1 0 6"/>',
  crown: '<path d="m3 8 4 4 5-7 5 7 4-4-2 11H5Z"/>', link: '<path d="M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1"/>', trash: '<path d="M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13"/>'
};
const svg = (k, cls = '') => `<svg class="ic ${cls}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${IC[k] || ''}</svg>`;

/* ---- store music: an original theme (audio/store-theme), quiet, looping, smooth fades. Starts with the first click or key (browsers
   don't let sound start by itself), stops softly when the window is hidden or loses focus (a game is being played), and remembers
   the player's choice (top-bar button, SETTINGS > AUDIO). ---- */
const MUS = { el: null, want: LS.get('pg-music', true) !== false, vol: Math.min(.6, Math.max(0, +LS.get('pg-music-vol', .16) || 0)), on: false, raf: 0 };
function musEl() {
  if (MUS.el) return MUS.el; const a = new Audio();
  a.src = a.canPlayType('audio/ogg; codecs="opus"') ? 'audio/store-theme.ogg?v=1' : 'audio/store-theme.m4a?v=1';
  a.loop = true; a.preload = 'auto'; a.volume = 0; MUS.el = a; return a;
}
function musFade(to, ms = 1400, done) {
  const a = musEl(), from = a.volume, t0 = performance.now(); cancelAnimationFrame(MUS.raf);
  const step = t => { const k = Math.min(1, (t - t0) / ms), e = k * k * (3 - 2 * k); a.volume = Math.max(0, Math.min(1, from + (to - from) * e));
    if (k < 1) MUS.raf = requestAnimationFrame(step); else if (done) done(); };
  MUS.raf = requestAnimationFrame(step);
}
function musCan() { return MUS.want && !document.hidden && document.hasFocus(); }
function musGo() {
  if (!musCan()) return; const a = musEl();
  if (MUS.on && !a.paused) { musFade(MUS.vol); return; }
  a.play().then(() => { MUS.on = true; musFade(MUS.vol); }).catch(() => {});
}
function musHalt() { if (!MUS.el || MUS.el.paused) return; musFade(0, 700, () => { if (!musCan()) MUS.el.pause(); }); }
function musSet(on) { MUS.want = on; LS.set('pg-music', on); musButton(); if (on) musGo(); else musHalt(); }
function musButton() {
  const b = document.getElementById('pgMus'); if (!b) return;
  b.innerHTML = svg(MUS.want ? 'music' : 'mute'); b.classList.toggle('off', !MUS.want);
  b.title = MUS.want ? (LANG === 'ar' ? 'كتم الموسيقى' : 'Mute music') : (LANG === 'ar' ? 'تشغيل الموسيقى' : 'Play music');
  b.setAttribute('aria-label', b.title); b.onclick = e => { e.stopPropagation(); musSet(!MUS.want); };
}
['pointerdown', 'keydown', 'touchstart'].forEach(ev => addEventListener(ev, () => { if (!MUS.on) musGo(); }, { capture: true, passive: true }));
document.addEventListener('visibilitychange', () => document.hidden ? musHalt() : musGo());
addEventListener('blur', () => setTimeout(() => { if (!document.hasFocus()) musHalt(); }, 250));
addEventListener('focus', () => musGo());
const gb = b => (b / 1073741824).toFixed(1) + ' GB', mbOrGb = b => !b ? '—' : b >= 1073741824 ? gb(b) : Math.max(1, Math.round(b / 1048576)) + ' MB';
const ago = t => { if (!t) return 'NEVER'; const d = (Date.now() - t) / 864e5; return d < 1 ? 'TODAY' : d < 2 ? 'YESTERDAY' : d < 7 ? Math.floor(d) + ' DAYS AGO' : d < 14 ? 'LAST WEEK' : d < 31 ? Math.floor(d / 7) + ' WEEKS AGO' : new Date(t).toLocaleDateString('en-GB', { day: '2-digit', month: 'short', year: 'numeric' }).toUpperCase(); };
const hrs = ms => ms ? (ms / 3600000).toFixed(1) + ' HRS' : '0.0 HRS';

/* ------------------------------------------------------------------ the frame ------------------------------------------------------------------ */
let MODE = LS.get('pg-mode', 'gems');   // gems | engine
const CUSTOM = { cart: 1, library: 1, settings: 1, tools: 1, profile: 1, projects: 1, enghub: 1, comm: 1, servers: 1, voice: 1, discover: 1, commset: 1 };
const ENG_V = ['projects', 'enghub'], COMM_V = ['comm', 'servers', 'voice', 'discover', 'commset', 'friends'];
const modeOfView = v => ENG_V.includes(v) ? 'engine' : COMM_V.includes(v) ? 'comm' : 'gems';
const isCustom = v => !!CUSTOM[v] || /^soon-\d+$/.test(v);
const viewOf = () => { const h = location.hash.replace(/^#/, '').split('?')[0]; return h.startsWith('pg-') ? h.slice(3) : (h || 'store'); };

function build() {
  if (document.body.classList.contains('pg-shell')) return;
  if (!$('header.top') || !$('#main')) return;
  document.body.classList.add('pg-shell'); if (isApp) document.body.classList.add('pg-app');
  const top = document.createElement('header'); top.id = 'pgTop';
  top.innerHTML = `<a class="pg-brand" href="#store" aria-label="Premium Gems"><img class="pg-bi" src="img/brand/gems-icon.png" alt=""><img class="pg-bt" src="img/brand/gems-text.png" alt="PREMIUM GEMS"></a>
    <div class="pg-hub"><span>OPERATIONAL</span><span>HUB</span></div>
    <nav class="pg-tabs"><button type="button" data-mode="gems"><img src="img/brand/gems-icon.png" alt=""><b>PREMIUM<br>GEMS</b></button><button type="button" data-mode="engine"><img src="img/brand/engine-icon.png" alt=""><b>PREMIUM<br>ENGINE<sup class="pg-e1">1</sup></b></button><button type="button" data-mode="comm"><svg class="pg-cic" viewBox="0 0 40 34"><path d="M6 4h20a4 4 0 0 1 4 4v11a4 4 0 0 1-4 4H14l-7 6v-6H6a4 4 0 0 1-4-4V8a4 4 0 0 1 4-4z" fill="#fff"/><circle cx="11" cy="13.5" r="2" fill="#0b0e12"/><circle cx="16" cy="13.5" r="2" fill="#0b0e12"/><circle cx="21" cy="13.5" r="2" fill="#0b0e12"/><path d="M33 12h1a4 4 0 0 1 4 4v8a4 4 0 0 1-4 4h-1v5l-6-5h-8a4 4 0 0 1-3-1.5" fill="none" stroke="#c9d1d9" stroke-width="2.2"/></svg><b>PREMIUM<br>COMMUNITY</b></button></nav>
    <div class="pg-tr"><button type="button" class="pg-mus" id="pgMus"></button><span class="pg-online" id="pgOnline"><i></i><span>ONLINE</span></span><span class="pg-bellslot"></span><span class="pg-sep"></span></div>`;
  document.body.prepend(top);
  const bell = $('#bell'); if (bell) top.querySelector('.pg-bellslot').appendChild(bell);
  musButton();
  top.querySelectorAll('[data-mode]').forEach(b => b.onclick = () => setMode(b.dataset.mode, true));
  const side = document.createElement('aside'); side.id = 'pgSide'; document.body.insertBefore(side, $('#main'));
  const view = document.createElement('section'); view.id = 'pgView'; $('#main').appendChild(view);
  // the store's own page: a header, the filters and search over its cards
  const store = $('section[data-view="store"]');
  if (store) { const h = document.createElement('div'); h.className = 'pg-head pg-storehead';
    h.innerHTML = `<h1><span class="tri">▼</span> ACTIVE OPERATIONS <i>// STOREFRONT</i></h1>`;
    const bar = document.createElement('div'); bar.className = 'pg-bar pg-storebar';
    bar.innerHTML = `<div class="pg-chips">${['ALL', 'ACTION', 'HORROR', 'SANDBOX', 'STRATEGY', 'SIMULATION', 'UPCOMING'].map((c, i) => `<button type="button" class="pg-chip${i ? '' : ' on'}" data-f="${c}">${c}</button>`).join('')}</div>
      <label class="pg-search">${svg('search')}<input id="pgQ" type="search" placeholder="SEARCH STORE..." autocomplete="off"></label><a class="pg-cartb" href="#pg-cart" title="CART">${svg('cart')}<span>CART</span><b class="pg-cartn" hidden>0</b></a>`;
    store.prepend(bar); store.prepend(h);
    setTimeout(cartBadge, 0);
    const pc = document.createElement('div'); pc.id = 'pgCards'; store.appendChild(pc);
    pc.insertAdjacentHTML('beforeend', '<section id="pgHero"></section><div id="pgFeatH" class="pg-head pg-feath"><h1>DEPLOYMENT OPERATIONS <i>// FEATURED GAMES</i></h1></div>');
    for (const x of [$('#grid'), $('#soonSec')]) if (x) pc.appendChild(x); setTimeout(heroStart, 400);
    bar.querySelectorAll('.pg-chip').forEach(b => b.onclick = () => { bar.querySelectorAll('.pg-chip').forEach(x => x.classList.toggle('on', x === b)); FILTER = b.dataset.f; LIMIT = 100; const pc = $('#pgCards'); if (pc) pc.scrollTop = 0; storeFilter(); });
    bar.querySelector('#pgQ').oninput = e => { QUERY = e.target.value; const pc = $('#pgCards'); if (pc) pc.scrollTop = 0; storeFilter(); }; }
  addEventListener('hashchange', route); route(); setMode(MODE, false);
  loadHundred(); wheelRows(); callsStart(); cmWire(); themeApply(); setInterval(() => { if (THEME === 'auto') themeApply(); }, 3600000);
  gateBuild(); setInterval(tick, 1200); tick();
  if (isApp) { loadInstalled(); setInterval(loadInstalled, 30000); try { P.onInstalledChanged(loadInstalled); } catch (e) {} try { P.engine.onChanged(() => { if (viewOf() === 'projects' || viewOf() === 'enghub') render(); }); } catch (e) {} }
  let moT = 0; const mo = new MutationObserver(() => { if (moT) return; moT = setTimeout(() => { moT = 0; decorateCards(); storeFilter(); if (LANG === 'ar') langApply(); }, 150); });
  setTimeout(() => { const m = $('section[data-view="store"]'); if (m) mo.observe(m, { childList: true, subtree: true }); decorateCards(); }, 300);
  let goT = 0; const go2 = new MutationObserver(() => { decorateGame(); langApply(); });
  setTimeout(() => { const g = $('#gameView'); if (g) { go2.observe(g, { childList: true, attributes: true, attributeFilter: ['hidden'] }); decorateGame(); } }, 300);
}
function modeSet(m) { MODE = ['engine', 'comm'].includes(m) ? m : 'gems'; LS.set('pg-mode', MODE); document.body.classList.toggle('pg-eng', MODE === 'engine'); document.body.classList.toggle('pg-comm', MODE === 'comm');
  $$('#pgTop [data-mode]').forEach(b => b.classList.toggle('on', b.dataset.mode === MODE)); }
function setMode(m, go) { modeSet(m); drawSide();
  if (go) location.hash = MODE === 'engine' ? 'pg-projects' : MODE === 'comm' ? 'pg-comm' : 'store'; }
function drawSide() {
  const s = $('#pgSide'); if (!s) return; const v = viewOf();
  const item = (href, ic, label, on) => `<a class="pg-ni${on ? ' on' : ''}" href="#${href}">${svg(ic)}<span>${label}</span></a>`;
  const gems = MODE === 'gems';
  if (MODE === 'comm') { s.innerHTML = `<div class="pg-sh">NAVIGATION</div>${item('pg-comm', 'community', 'FRIENDS', v === 'comm')}${item('pg-servers', 'globe', 'SERVERS', v === 'servers')}${item('friends', 'mail', 'DIRECT MESSAGES', v === 'friends')}${item('pg-voice', 'mic', 'VOICE & CALLS', v === 'voice')}
    <div class="pg-sl"></div><div class="pg-sh">SUB CATEGORIES</div>${item('pg-commset', 'settings', 'SETTINGS', v === 'commset')}${item('pg-discover', 'compass', 'DISCOVER', v === 'discover')}` + sideFoot(v); sideWire(s); return; }
  s.innerHTML = `<div class="pg-sh">NAVIGATION</div>${gems ? item('store', 'store', 'STORE', v === 'store' || v === 'game') + item('library', 'library', 'LIBRARY', v === 'library') + item('plus', 'plusbox', 'PREMIUM PLUS', v === 'plus')
      : item('pg-enghub', 'cube', 'ENGINE HUB', v === 'enghub') + item('pg-projects', 'folder', 'PROJECTS', v === 'projects')}
    <div class="pg-sl"></div><div class="pg-sh">${gems ? 'SUB CATEGORIES' : 'DEVELOPMENT TOOLS'}</div>
    ${gems ? item('pg-settings', 'settings', 'SETTINGS', v === 'settings') + item('pg-tools', 'tools', 'TOOLS', v === 'tools')
      : `<a class="pg-ni" href="#" data-act="editor">${svg('tools')}<span>VOXEL EDITOR</span></a><a class="pg-ni" href="#" data-act="assets">${svg('cube')}<span>ASSET MANAGER</span></a><a class="pg-ni" href="engine/" data-act="docs">${svg('doc')}<span>DOCUMENTATION</span></a>`}
` + sideFoot(v);
  sideWire(s); }
function sideFoot(v) { return `    <div class="pg-sfoot"><div class="pg-opw"><button type="button" class="pg-op${v === 'profile' ? ' on' : ''}" id="pgOp"><span class="pg-opi">${svg('user')}</span><span>PROFILE: <b id="pgOpName">GUEST</b></span><i class="pg-opc">▴</i></button>
      <div class="pg-opm" id="pgOpm" hidden><a href="#pg-profile">${svg('user')}<span>VIEW PROFILE</span></a><button type="button" data-op="switch">${svg('community')}<span>CHANGE ACCOUNT</span></button>
        <a href="#account">${svg('settings')}<span>ACCOUNT SETTINGS</span></a><a href="#pg-settings" data-op="privacy">${svg('shield')}<span>PRIVACY & SECURITY</span></a><a href="#downloads">${svg('dl')}<span>DOWNLOADS</span></a></div></div><div class="pg-sl"></div>
      <div class="pg-stor" id="pgStor">STORAGE: —</div>
      <div class="pg-pc">${isApp ? `<button type="button" class="on" data-pc="pc">PC</button><button type="button" data-pc="console">CONSOLE</button>` : `<button type="button" class="on">WEB</button><a href="#download">GET THE APP</a>`}</div>
      <button type="button" class="pg-out" id="pgOut">${svg('logout')}<span>LOGOUT</span></button></div>`; }
function sideWire(s) {
  s.querySelector('#pgOut').onclick = logout;
  const opb = s.querySelector('#pgOp'), opm = s.querySelector('#pgOpm');
  opb.onclick = e => { e.stopPropagation(); opm.hidden = !opm.hidden; if (!opm.hidden) setTimeout(() => document.addEventListener('click', () => { opm.hidden = true; }, { once: true }), 0); };
  opm.querySelectorAll('a').forEach(a => a.addEventListener('click', () => { if (a.dataset.op === 'privacy') SETC = 'privacy'; opm.hidden = true; }));
  opm.querySelector('[data-op="switch"]').onclick = () => { opm.hidden = true; if (signedIn()) changeAccount(); else { const b = $('#signIn'); if (b) b.click(); } };
  s.querySelectorAll('[data-pc="console"]').forEach(b => b.onclick = () => { const bp = $('a.bpbtn'); if (bp) bp.click(); else location.hash = 'bigpicture'; });
  s.querySelectorAll('[data-act]').forEach(a => a.onclick = e => { const k = a.dataset.act; if (k === 'docs') return; e.preventDefault(); engineAct(k); });
  tick(); langApply();
}
function route() {
  // the store's old pages have new ones: never show the old list
  if (viewOf() === 'pg-library' || location.hash === '#pg-library') { location.replace('#library'); return; }
  if (viewOf() === 'soon') { FILTER = 'UPCOMING'; $$('.pg-chip[data-f]').forEach(x => x.classList.toggle('on', x.dataset.f === 'UPCOMING')); location.replace('#store'); return; }
  const v = viewOf(), custom = isCustom(v);
  const want = modeOfView(v); if (want !== MODE && !(want === 'gems' && ['settings', 'tools', 'profile'].includes(v) && MODE !== 'gems' && false)) modeSet(want);
  document.body.classList.toggle('pg-custom', custom); document.body.dataset.pgv = v;
  drawSide(); if (custom) render(); else { const pv = $('#pgView'); if (pv) pv.innerHTML = ''; }
  if (v !== 'profile') profBack();
  if (v === 'store') setTimeout(() => { storeFilter(); fitStore(); }, 0);
  langApply();
}

/* ------------------------------------------------------------------ live bits ------------------------------------------------------------------ */
let INST = {}, LATEST = {}, FREE = 0, ENG = null;
async function loadInstalled() { if (!isApp) return; try { OWNED = P.getOwned ? await P.getOwned() : null; } catch (e) {} try { INST = (await P.getInstalled()) || {}; } catch (e) {} try { LATEST = (await P.getLatest()) || {}; } catch (e) {} try { const d = await P.disk(); FREE = d && d.free || 0; } catch (e) {}
  decorateCards(true); if (viewOf() === 'library') render(); tick(); }
function signedIn() { const me = $('#me'); return !!(me && !me.hidden && ($('#meName') || {}).textContent); }
function tick() {
  const nm = ($('#meName') || {}).textContent || '', on = signedIn();
  const o = $('#pgOpName'); if (o) { const v = on ? nm.toUpperCase() : tr('GUEST'); if (o.textContent !== v) o.textContent = v; }
  if (on && (!tick.acc || Date.now() - tick.acc > 15000)) { tick.acc = Date.now(); accRemember(); }
  const st = $('#pgStor'); if (st) { const v = tr(FREE ? `STORAGE: ${gb(FREE)} AVAILABLE` : isApp ? 'STORAGE: —' : 'STORAGE: IN THE APP'); if (st.textContent !== v) st.textContent = v; }
  const ol = $('#pgOnline'); if (ol) { const up = navigator.onLine !== false; ol.classList.toggle('off', !up); const ov = tr(up ? 'ONLINE' : 'OFFLINE'); if (ol.querySelector('span').textContent !== ov) ol.querySelector('span').textContent = ov; }
  const out = $('#pgOut'); if (out) out.hidden = !on;
}

/* ------------------------------------------------------------------ the store ------------------------------------------------------------------ */
let FILTER = 'ALL', QUERY = '';
const GENRE = { ACTION: /أكشن|اكشن|قتال|حرب|إطلاق|action|shoot/i, HORROR: /رعب|horror/i, SANDBOX: /بناء|ساندبوكس|عالم مفتوح|بلوك|sandbox|craft|build/i, STRATEGY: /استراتيج|strategy/i, SIMULATION: /محاكاة|simulat|سباق|racing/i };
const vnum = v => String(v || '').split('.').map(n => n.padStart(4, '0')).join('.');
const idOf = a => (a.getAttribute && a.getAttribute('href') || '').replace(/^#/, '').split('?')[0];
const instOf = id => { if (!id) return null; if (INST[id]) return INST[id]; const k = Object.keys(INST).find(k => k === id || k.split('--')[0] === id); return k ? INST[k] : null; };
const stateOf = id => { const i = instOf(id); if (!i) return 'avail'; const l = LATEST[id] || LATEST[String(id).split('--')[0]]; if (l && l.version && i.version && vnum(l.version) > vnum(i.version)) return 'update'; return 'inst'; };
function priceText(card) { const p = card.querySelector('.price'); const t = p ? p.textContent.trim() : '';
  if (!t || /مجان|free|^\$?0(\.0+)?$/i.test(t)) return 'FREE'; return t; }
function decorateCards(force) {
  const cards = $$('#grid .card'), soon = $$('.soongrid .card');
  cards.forEach((c, i) => { const tEl = c.querySelector('.t'); if (tEl && /Premium Engine/i.test(tEl.textContent)) tEl.textContent = pubName(tEl.textContent);
    const id = idOf(c), st = isApp ? stateOf(id) : 'avail', sig = 'g' + st + i + priceText(c);
    if (c.dataset.pg === sig && !force && c.querySelector('.pg-cbar')) return; c.dataset.pg = sig;
    c.querySelectorAll('.pg-badge,.pg-cbar').forEach(x => x.remove()); const art = c.querySelector('.art'); if (!art) return;
    if (coverOf(id) && !art.querySelector('.pg-sart')) art.insertAdjacentHTML('afterbegin', PIC(coverOf(id), 'pg-sart'));
    const b = document.createElement('span'); b.className = 'pg-badge ' + (i === 0 ? 'studio' : st);
    b.innerHTML = i === 0 ? `<img src="img/brand/studio-icon.png" alt="">PREMIUM STUDIO` : st === 'inst' ? '<i></i>INSTALLED' : st === 'update' ? '<i></i>UPDATE' : '<i></i>AVAILABLE'; art.appendChild(b);
    const bar = document.createElement('div'); bar.className = 'pg-cbar'; bar.innerHTML = `<b>${esc(((c.querySelector('.t') || {}).textContent || '').toUpperCase())}</b><span>${esc(priceText(c))}</span>`; c.appendChild(bar); });
  soon.forEach(c => { if (c.querySelector('.pg-cbar')) return; const art = c.querySelector('.art'); if (!art) return;
    const sid = SOON_ID[((c.querySelector('.t') || {}).textContent || '').trim().toUpperCase()];
    if (sid) { art.insertAdjacentHTML('afterbegin', soonArt(sid, 'pg-sart')); c.dataset.sid = sid; c.classList.add('pg-soonc'); c.onclick = () => { location.hash = 'pg-' + sid; }; }
    // outside: just «soon» where the price goes (the date is on the game's page)
    const bar = document.createElement('div'); bar.className = 'pg-cbar';
    bar.innerHTML = `<b>${esc(((c.querySelector('.t') || {}).textContent || '').toUpperCase())}</b><span class="pg-soont">SOON</span>`; c.appendChild(bar); });
}
const qtr = t => { const m = t.match(/الربع\s*(الأول|الاول|الثاني|الثالث|الرابع)\s*(\d{4})/); return m ? 'Q' + ({ 'الأول': 1, 'الاول': 1, 'الثاني': 2, 'الثالث': 3, 'الرابع': 4 }[m[1]]) + ' ' + m[2] : t.replace(/قريب[ًا]*/, 'SOON'); };
// the store shows exactly four whole rows of games; the wheel moves it one row at a time (never half a row)
// where the store's rows begin (each a stop for the wheel): the ad and its heading together are one stop, two rows tall
function storeSnaps(pc) { const base = pc.getBoundingClientRect().top - pc.scrollTop, set = new Set([0]);
  for (const c of pc.querySelectorAll('.card:not([hidden])')) set.add(Math.round(c.getBoundingClientRect().top - base));
  return [...set].sort((a, b) => a - b); }
function fitStore() { const pc = $('#pgCards'); if (!pc || viewOf() !== 'store' || document.body.classList.contains('pg-custom')) return;
  // anything the app keeps along the bottom of the window (the downloads strip): «show more» sits above it, the rows above both
  let foot = 0; const cx = 220 + (innerWidth - 220) / 2; for (const x0 of document.elementsFromPoint(cx, innerHeight - 3)) { let x = x0; while (x && x !== document.body && getComputedStyle(x).position !== 'fixed') x = x.parentElement; if (!x || x === document.body || ['pgMore', 'pgSide', 'pgDeco', 'pgTop'].includes(x.id) || x.closest('#pgMore')) continue; const r = x.getBoundingClientRect(); if (r.height > 0 && r.height < 90) foot = Math.max(foot, innerHeight - r.top); }
  const mb = $('#pgMore'); if (mb) mb.style.bottom = (foot + 10) + 'px';
  const bottom = (mb && !mb.hidden ? 52 : 30) + foot, gap = 22, top = pc.getBoundingClientRect().top + scrollY;
  let rows = 4, row = 0; for (rows = 4; rows >= 2; rows--) { row = Math.floor((innerHeight - top - bottom - (rows - 1) * gap) / rows); if (row >= 120) break; } rows = Math.max(2, rows); row = Math.max(110, row);   // a short window: fewer rows, always whole
  pc.style.setProperty('--pg-row', row + 'px'); pc.style.height = (row * rows + gap * (rows - 1)) + 'px'; pc.__row = row + gap;
  const hero = $('#pgHero'), hh = $('#pgFeatH'); if (hero) { const show = FILTER === 'ALL' && !QUERY.trim(); hero.hidden = !show; if (hh) hh.hidden = !show; if (show) { const hr = rows >= 4 ? 2 : 1; hero.style.height = Math.max(110, row * hr + gap * (hr - 1) - ((hh && hh.offsetHeight) || 40) - gap) + 'px'; } } }
addEventListener('resize', () => fitStore());
function storeFilter() {
  const q = QUERY.trim().toLowerCase(), f = FILTER;
  const ok = (c, soon) => { const tx = c.textContent.toLowerCase(); if (q && !tx.includes(q)) return false; if (f === 'ALL') return true; if (f === 'UPCOMING') return soon; return GENRE[f] ? GENRE[f].test(c.textContent) : true; };
  let shown = 0, over = 0;
  const put = (c, soon) => { let h = !ok(c, soon); if (!h) { if (shown >= LIMIT) { h = true; over++; } else shown++; } if (c.hidden !== h) c.hidden = h; };
  $$('#grid .card').forEach(c => put(c, false)); $$('.soongrid .card').forEach(c => put(c, true));
  const mb = $('#pgMore'); if (mb) { mb.hidden = false; mb.dataset.more = over ? '1' : ''; } moreLabel();
  fitStore();
}

/* ------------------------------------------------------------------ my pages ------------------------------------------------------------------ */
const head = (a, b, right = '') => `<div class="pg-head"><h1><span class="tri">▼</span> ${a} <i>// ${b}</i></h1>${right}</div>`;
const corner = '<span class="pg-corner">' + svg('expand') + '</span>';
let OWNED = null;
function games() { return $$('#grid .card').map(c => ({ id: idOf(c), name: pubName(((c.querySelector('.t') || {}).textContent || '').trim()), sub: noEngine(((c.querySelector('.body > .muted') || {}).textContent || '').trim()), card: c })).filter(g => g.id); }
const ARTC = new Map();
function artOf(card) { const cid = card && idOf(card); if (coverOf(cid)) return PIC(coverOf(cid), 'pg-art'); const a = card && card.querySelector('.art'); if (!a) return PH;
  const cv = a.querySelector('canvas'); if (cv) { try { const k = idOf(card); let u = ARTC.get(k); if (!u) { u = cv.toDataURL('image/png'); ARTC.set(k, u); } return `<img class="pg-art" src="${u}" alt="">`; } catch (e) {} }
  const im = a.querySelector('img:not([src*="brand/"])'); if (im) return `<img class="pg-art" src="${esc(im.src)}" alt="">`;
  const sv = a.querySelector('svg:not(.ic)'); if (sv) { const c = sv.cloneNode(true); c.setAttribute('class', 'pg-art'); c.setAttribute('preserveAspectRatio', 'xMidYMid slice'); return c.outerHTML; }
  return '<div class="pg-noart"></div>'; }
let LIBF = 'all', LIBSEL = LS.get('pg-libsel', ''), LIBQ = '';
function render() { try { renderInner(); } catch (e) { console.warn('shell page', e); const el = $('#pgView'); if (el) el.innerHTML = head('PREMIUM GEMS', 'ERROR') + `<div class="pg-note big">${esc(e && e.message || e)}</div>`; } setTimeout(langApply, 0); }
function renderInner() {
  const v = viewOf(), el = $('#pgView'); if (!el) return;
  if (/^soon-\d+$/.test(v)) return renderSoon(el, v);
  if (v === 'comm') return renderComm(el); if (v === 'servers') return renderServers(el); if (v === 'voice') return renderVoice(el); if (v === 'discover') return renderDiscover(el); if (v === 'commset') return renderCommSet(el);
  if (v === 'cart') return renderCart(el); if (v === 'library') return renderLibrary(el); if (v === 'settings') return renderSettings(el); if (v === 'tools') return renderTools(el);
  if (v === 'profile') return renderProfile(el); if (v === 'projects') return renderProjects(el); if (v === 'enghub') return renderEngHub(el);
}
// ---- the library: your games on the left (100 places you arrange yourself, like the phone app), the one you pick on the right
let LIBV = LS.get('pg-libview', 'wide');   // 'wide': long rows · 'sq': squares · 'mix': the big picture on top, every place in small squares under it
const LIBNEXT = { wide: 'sq', sq: 'mix', mix: 'wide' }, LIBNAME = { wide: 'ROWS', sq: 'SQUARES', mix: 'BIG PICTURE + SQUARES' };
if (!LIBNEXT[LIBV]) LIBV = 'wide';
const LIB_MIN = 100;
const libKey = () => 'pg-libslots-' + ((() => { try { const S = SOC(); return S && S.api.uid() || 'guest'; } catch (e) { return 'guest'; } })());
function libSlots(ids) {   // each game's place (kept on this computer, per account); a new game takes the first empty place
  const m = LS.get(libKey(), {}), used = new Set(), out = {};
  for (const id of ids) { const k = m[id]; if (Number.isInteger(k) && k >= 0 && !used.has(k)) { out[id] = k; used.add(k); } }
  let free = 0; for (const id of ids) if (!(id in out)) { while (used.has(free)) free++; out[id] = free; used.add(free); }
  LS.set(libKey(), Object.assign({}, m, out)); return out;
}
function renderLibrary(el) {
  // the library: the games this account owns (and anything installed here), like Steam
  const all = games().filter(g => !isApp || !OWNED || (OWNED[g.id] || []).length || instOf(g.id)), favs = LS.get('pg-favs', []);
  const list = all.filter(g => LIBF === 'all' || (LIBF === 'inst' ? !!instOf(g.id) : LIBF === 'recent' ? !!(instOf(g.id) || {}).lastPlayed : favs.includes(g.id)))
    .filter(g => !LIBQ || g.name.toLowerCase().includes(LIBQ.toLowerCase()));
  if (LIBF === 'recent') list.sort((a, b) => ((instOf(b.id) || {}).lastPlayed || 0) - ((instOf(a.id) || {}).lastPlayed || 0));
  const nInst = all.filter(g => instOf(g.id)).length;
  if (!list.find(g => g.id === LIBSEL)) LIBSEL = (list[0] || {}).id || '';
  const sel = all.find(g => g.id === LIBSEL);
  const pill = g => { const st = isApp ? stateOf(g.id) : 'web'; return st === 'inst' ? '<span class="pg-pill g"><i></i>INSTALLED</span>' : st === 'update' ? '<span class="pg-pill a"><i></i>UPDATE AVAILABLE</span>' : isApp ? `<span class="pg-pill n">${svg('dl')}READY TO DOWNLOAD</span>` : '<span class="pg-pill n">AVAILABLE</span>'; };
  const meta = g => { const i = instOf(g.id); return i ? `${hrs(i.playMs)} · ${ago(i.lastPlayed)}` : `SIZE: ${mbOrGb((LATEST[g.id] || {}).size)}`; };
  // all games, no search: the 100 places (drag a game onto any place: onto an empty one it moves, onto a game they swap)
  const arrange = LIBF === 'all' && !LIBQ;
  const item = (g, slot) => LIBV === 'mix'
    ? `<button type="button" class="pg-li pg-lsq pg-lmx${g.id === LIBSEL ? ' on' : ''}" data-g="${esc(g.id)}"${slot != null ? ` data-slot="${slot}" draggable="true"` : ''}><span class="pg-th">${artOf(g.card)}</span><span class="pg-lt"><b>${esc(g.name.toUpperCase())}</b><small>${esc(meta(g))}</small></span></button>`
    : LIBV === 'sq'
    ? `<button type="button" class="pg-li pg-lsq${g.id === LIBSEL ? ' on' : ''}" data-g="${esc(g.id)}"${slot != null ? ` data-slot="${slot}" draggable="true"` : ''}><span class="pg-th">${artOf(g.card)}</span><span class="pg-lt"><b>${esc(g.name.toUpperCase())}</b>${pill(g)}</span></button>`
    : `<button type="button" class="pg-li${g.id === LIBSEL ? ' on' : ''}" data-g="${esc(g.id)}"${slot != null ? ` data-slot="${slot}" draggable="true"` : ''}><span class="pg-th">${artOf(g.card)}</span><span class="pg-lt"><b>${esc(g.name.toUpperCase())}</b>${pill(g)}<small>${esc(meta(g))}</small></span></button>`;
  let cells = '', count = list.length;
  if (arrange) { const slots = libSlots(all.map(g => g.id)), at = {}; for (const [id, k] of Object.entries(slots)) at[k] = all.find(g => g.id === id);
    const max = Math.max(-1, ...Object.values(slots)), total = Math.max(LIB_MIN, max + 1); count = total;
    for (let k = 0; k < total; k++) cells += at[k] ? item(at[k], k) : LIBV === 'mix' ? `<div class="pg-li pg-lempty pg-lsq pg-lmx" data-slot="${k}"><span class="pg-lplus">+</span></div>` : `<div class="pg-li pg-lempty${LIBV === 'sq' ? ' pg-lsq' : ''}" data-slot="${k}"><span>EMPTY</span></div>`; }
  else cells = list.map(g => item(g, null)).join('') || '<p class="pg-empty">NO GAMES HERE YET.</p>';
  el.innerHTML = head('MY LIBRARY', 'MY GAMES & SOFTWARE', corner) + `<div class="pg-bar"><div class="pg-chips">
      <button type="button" class="pg-chip${LIBF === 'all' ? ' on' : ''}" data-l="all">ALL GAMES (${all.length})</button><button type="button" class="pg-chip${LIBF === 'inst' ? ' on' : ''}" data-l="inst">INSTALLED (${nInst})</button>
      <button type="button" class="pg-chip${LIBF === 'recent' ? ' on' : ''}" data-l="recent">RECENT</button><button type="button" class="pg-chip${LIBF === 'fav' ? ' on' : ''}" data-l="fav">FAVORITES</button></div>
      <span class="pg-lbar"><button type="button" class="pg-lv" id="pgLv" title="${LIBNAME[LIBNEXT[LIBV]]}">${svg(LIBNEXT[LIBV] === 'wide' ? 'rows' : LIBNEXT[LIBV])}</button><label class="pg-search">${svg('search')}<input id="pgLq" type="search" placeholder="SEARCH LIBRARY..." value="${esc(LIBQ)}" autocomplete="off"></label></span></div>
    ${LIBV === 'mix' ? libMix(all, list, arrange, item, cells, count, sel) : `<div class="pg-lib"><div class="pg-liblist"><div class="pg-sub">DEPLOYMENT ROSTER <i>// ${arrange ? `${all.length} / ${count}` : list.length} OPERATIONS</i>${arrange ? '<i class="pg-lhint">DRAG A GAME TO ANY PLACE</i>' : ''}</div><div class="pg-libitems${LIBV === 'sq' ? ' sq' : ''}">${cells}</div></div>
      <div class="pg-libdet">${sel ? libDetail(sel) : '<p class="pg-empty" style="padding:24px">PICK A GAME.</p>'}</div></div>`}`;
  const keep = LIBSCROLL; const box = el.querySelector('.pg-libitems'); if (box) { box.scrollTop = keep; box.onscroll = () => { LIBSCROLL = box.scrollTop; }; }
  el.querySelectorAll('[data-l]').forEach(b => b.onclick = () => { LIBF = b.dataset.l; render(); });
  el.querySelector('#pgLv').onclick = () => { LIBV = LIBNEXT[LIBV]; LIBSCROLL = 0; LS.set('pg-libview', LIBV); render(); };
  const q = el.querySelector('#pgLq'); q.oninput = () => { LIBQ = q.value; const p = q.selectionStart; render(); const n = $('#pgLq'); if (n) { n.focus(); n.setSelectionRange(p, p); } };
  el.querySelectorAll('[data-g]').forEach(b => b.onclick = () => { LIBSEL = b.dataset.g; LS.set('pg-libsel', LIBSEL); render(); });
  if (arrange) {   // drag and drop between the places
    let from = null;
    el.querySelectorAll('.pg-libitems [data-slot]').forEach(c => {
      c.addEventListener('dragstart', e => { from = { id: c.dataset.g, slot: +c.dataset.slot }; c.classList.add('lifting'); try { e.dataTransfer.effectAllowed = 'move'; e.dataTransfer.setData('text/plain', c.dataset.g); } catch (x) {} });
      c.addEventListener('dragend', () => { c.classList.remove('lifting'); el.querySelectorAll('.over').forEach(x => x.classList.remove('over')); });
      c.addEventListener('dragover', e => { if (!from) return; e.preventDefault(); el.querySelectorAll('.over').forEach(x => { if (x !== c) x.classList.remove('over'); }); c.classList.add('over'); });
      c.addEventListener('dragleave', () => c.classList.remove('over'));
      c.addEventListener('drop', e => { e.preventDefault(); if (!from) return; const to = +c.dataset.slot; if (to !== from.slot) { const m = LS.get(libKey(), {}); const other = Object.keys(m).find(k => m[k] === to); if (other) m[other] = from.slot; m[from.id] = to; LS.set(libKey(), m); }
        from = null; render(); }); });
  }
  const play = el.querySelector('#pgPlay'); if (play) play.onclick = () => libPlay(sel);
  const man = el.querySelector('#pgManage'); if (man) man.onclick = () => { location.hash = sel.id; };
  const fav = el.querySelector('#pgFav'); if (fav) fav.onclick = () => { const f = LS.get('pg-favs', []); const i = f.indexOf(sel.id); if (i >= 0) f.splice(i, 1); else f.push(sel.id); LS.set('pg-favs', f); render(); };
}
let LIBSCROLL = 0;
// the third shape: your first games as rows on the left, the picked one as a big picture filling the middle, and every place in small squares under them
function libMix(all, list, arrange, item, cells, count, sel) {
  const order = arrange ? (() => { const sl = libSlots(all.map(g => g.id)); return all.slice().sort((a, b) => sl[a.id] - sl[b.id]); })() : list;
  const top = order.slice(0, 4).map(g => { const v = LIBV; LIBV = 'wide'; const h = item(g, null); LIBV = v; return h; }).join('') || '<p class="pg-empty">NO GAMES HERE YET.</p>';
  return `<div class="pg-lib pg-lmix"><div class="pg-liblist"><div class="pg-sub">DEPLOYMENT ROSTER <i>// ${order.length} OPERATIONS</i></div><div class="pg-libtop">${top}</div></div>
    <div class="pg-lhero">${sel ? libHero(sel) : '<p class="pg-empty" style="padding:24px">PICK A GAME.</p>'}</div></div>
    <div class="pg-sub pg-lallh">FULL LIBRARY <i>// ${arrange ? `${all.length} / ${count}` : list.length} PLACES</i>${arrange ? '<i class="pg-lhint">DRAG A GAME TO ANY PLACE</i>' : ''}</div>
    <div class="pg-libitems mx">${cells}</div>`;
}
function libHero(g) {
  const i = instOf(g.id), st = isApp ? stateOf(g.id) : 'web', fav = LS.get('pg-favs', []).includes(g.id);
  const status = st === 'inst' ? '<span class="pg-pill g"><i></i>INSTALLED // READY TO PLAY</span>' : st === 'update' ? '<span class="pg-pill a"><i></i>UPDATE AVAILABLE</span>' : isApp ? '<span class="pg-pill n">NOT INSTALLED</span>' : '<span class="pg-pill n">PLAY IN THE APP</span>';
  const ver = i && i.version || (LATEST[g.id] || {}).version || '—';
  return `<div class="pg-lhpic">${artOf(g.card)}</div><div class="pg-lhfade"></div><div class="pg-lhtop">${status}</div>
    <div class="pg-lhbody"><div class="pg-dev"><img src="img/brand/studio-icon.png" alt=""><span>DEVELOPER:<b>PREMIUM STUDIO // OP_01</b></span></div>
      <h2>${esc(g.name.toUpperCase())}</h2><p class="pg-lsub">${esc(g.sub)}</p>
      <div class="pg-stats"><div><small>PLAY TIME:</small><b>${i ? hrs(i.playMs) : '—'}</b></div><div><small>LAST PLAYED:</small><b>${i ? ago(i.lastPlayed) : '—'}</b></div><div><small>SIZE:</small><b>${mbOrGb(i ? i.size : (LATEST[g.id] || {}).size)}</b></div><div><small>VERSION:</small><b>${esc(ver)}</b></div></div>
      <div class="pg-acts"><button type="button" class="pg-btnw" id="pgPlay">${svg(st === 'inst' || st === 'update' || !isApp ? 'play' : 'dl')}${st === 'inst' ? 'PLAY GAME' : st === 'update' ? 'UPDATE & PLAY' : isApp ? 'INSTALL' : 'GAME PAGE'}</button>
        <button type="button" class="pg-btnd" id="pgManage">${svg('settings')}MANAGE</button><button type="button" class="pg-btnd pg-fav${fav ? ' on' : ''}" id="pgFav" title="Favorite">${svg('star')}</button></div></div>`;
}
function libDetail(g) {
  const i = instOf(g.id), st = isApp ? stateOf(g.id) : 'web', fav = LS.get('pg-favs', []).includes(g.id);
  const status = st === 'inst' ? '<span class="pg-pill g big"><i></i>INSTALLED // READY TO PLAY</span>' : st === 'update' ? '<span class="pg-pill a big"><i></i>UPDATE AVAILABLE</span>' : isApp ? '<span class="pg-pill n big">NOT INSTALLED</span>' : '<span class="pg-pill n big">PLAY IN THE APP</span>';
  const ver = i && i.version || (LATEST[g.id] || {}).version || '—';
  const d = GDATA.find(x => x.id === g.id) || {};
  const about = (d.about || []).map(p => `<p>${esc(p)}</p>`).join(''), feat = (d.feat || []).map(f => `<li>${esc(f)}</li>`).join(''), tags = (d.tags || []).map(t => `<span>${esc(t)}</span>`).join('');
  return `<div class="pg-ldet"><div class="pg-lpic">${artOf(g.card)}${status}</div>
    <div class="pg-lhead"><div class="pg-dev"><img src="img/brand/studio-icon.png" alt=""><span>DEVELOPER:<b>PREMIUM STUDIO // OP_01</b></span></div><h2>${esc(g.name.toUpperCase())}</h2><p class="pg-lsub">${esc(g.sub)}</p></div>
    <div class="pg-stats"><div><small>PLAY TIME:</small><b>${i ? hrs(i.playMs) : '—'}</b></div><div><small>LAST PLAYED:</small><b>${i ? ago(i.lastPlayed) : '—'}</b></div><div><small>SIZE:</small><b>${mbOrGb(i ? i.size : (LATEST[g.id] || {}).size)}</b></div><div><small>VERSION:</small><b>${esc(ver)}${st === 'inst' ? ' // STABLE' : ''}</b></div></div>
    <div class="pg-acts"><button type="button" class="pg-btnw" id="pgPlay">${svg(st === 'inst' || st === 'update' || !isApp ? 'play' : 'dl')}${st === 'inst' ? 'PLAY GAME' : st === 'update' ? 'UPDATE & PLAY' : isApp ? 'INSTALL' : 'GAME PAGE'}</button>
      <button type="button" class="pg-btnd" id="pgManage">${svg('settings')}MANAGE</button><button type="button" class="pg-btnd pg-fav${fav ? ' on' : ''}" id="pgFav" title="Favorite">${svg('star')}</button></div>
    <div class="pg-ltext" dir="rtl">${d.tagline ? `<p class="pg-ltag">${esc(d.tagline)}</p>` : ''}${about}${feat ? `<ul>${feat}</ul>` : ''}${tags ? `<div class="pg-ltags">${tags}</div>` : ''}</div></div>`;
}
async function libPlay(g) { if (!g) return; if (!isApp) { location.hash = g.id; return; } const st = stateOf(g.id);
  try { if (st === 'avail') await P.install(g.id); else await P.launch(g.id); } catch (e) { location.hash = g.id; } setTimeout(loadInstalled, 1500); }
// ---- settings: categories on the left, their settings on the right (the app's own, saved on this computer)
let SETC = 'general', SETV = null;
async function renderSettings(el) {
  if (isApp && !SETV) { try { SETV = await P.getSettings(); } catch (e) { SETV = {}; } if (viewOf() !== 'settings') return; }
  const S = SETV || {}, cats = [['general', 'settings', 'GENERAL', 'Basic client settings, startup, language'], ['video', 'monitor', 'VIDEO & DISPLAY', 'Resolution, window mode, graphics'], ['audio', 'audio', 'AUDIO & VOICE', 'Output, volume, squad comms'],
    ['input', 'library', 'GAMEPLAY & INPUT', 'Controller, keybinds, overlays'], ['net', 'globe', 'NETWORK & DOWNLOADS', 'Bandwidth limits, install paths'], ['privacy', 'shield', 'PRIVACY & SECURITY', 'Account, parental controls, data']];
  const tg = (k, on, dis) => `<button type="button" class="pg-tg${on ? ' on' : ''}" data-k="${k}"${dis ? ' disabled' : ''}><i></i>${on ? 'ON' : 'OFF'}</button>`;
  const row = (l, ctl, sub = '') => `<div class="pg-row"><div><span>${l}</span>${sub ? `<small>${sub}</small>` : ''}</div><div>${ctl}</div></div>`;
  const grp = t => `<div class="pg-grp">${t}</div>`, na = !isApp;
  let body = '';
  if (SETC === 'general') body = grp('APPLICATION STARTUP & BEHAVIOR') + row('RUN PREMIUM GEMS ON SYSTEM STARTUP', tg('startup', S.startup !== false, na)) + row('START IN CONSOLE MODE', tg('consoleBoot', !!S.consoleBoot, na), 'The PC boots straight into the console screen')
    + row('LANGUAGE', `<div class="pg-dd"><button type="button" class="pg-sel pg-ddb" id="pgLang">${LANG === 'ar' ? 'العربية' : 'English'} <span class="pg-car">▾</span></button><div class="pg-ddm" hidden><button type="button" data-lang="ar"${LANG === 'ar' ? ' class="on"' : ''}>العربية</button><button type="button" data-lang="en"${LANG !== 'ar' ? ' class="on"' : ''}>English</button></div></div>`) + row('APPEARANCE', ['dark', 'light'].map(m => `<button type="button" class="pg-seg${(LS.get('pg-look', 'dark')) === m ? ' on' : ''}" data-look="${m}">${m.toUpperCase()}</button>`).join(''), 'Dark or light app') + row('THEME', `<div class="pg-dd"><button type="button" class="pg-sel pg-ddb" id="pgTheme">${{ auto: 'AUTO', none: 'DEFAULT', eid: 'EID', xmas: 'CHRISTMAS', color: 'COLOR PARTY' }[THEME] || 'AUTO'} <span class="pg-car">▾</span></button><div class="pg-ddm" hidden>${[['auto', 'AUTO'], ['none', 'DEFAULT'], ['eid', 'EID'], ['xmas', 'CHRISTMAS'], ['color', 'COLOR PARTY']].map(([k, l]) => `<button type="button" data-theme="${k}"${THEME === k ? ' class="on"' : ''}>${l}</button>`).join('')}</div></div>`, 'AUTO: Eid on its days, Christmas in late December') + grp('NOTIFICATIONS & OVERLAY') + row('INTERFACE SOUNDS', tg('sounds', S.sounds !== false, na)) + row('GAME UPDATE ALERTS', '<span class="pg-sel">' + svg('bell') + 'IN THE BELL</span>');
  if (SETC === 'video') body = grp('WINDOW') + row('FULL SCREEN', `<button type="button" class="pg-btnd" data-a="fs"${na ? ' disabled' : ''}>${svg('expand')}TOGGLE</button>`, 'F11 also switches it') + grp('GRAPHICS') + row('GAME GRAPHICS', '<span class="pg-sel">IN EACH GAME\'S OWN SETTINGS</span>');
  if (SETC === 'audio') body = grp('OUTPUT') + row('INTERFACE SOUNDS', tg('sounds', S.sounds !== false, na))
    + grp('STORE MUSIC') + row('BACKGROUND MUSIC', `<button type="button" class="pg-tg${MUS.want ? ' on' : ''}" data-mus="on"><i></i>${MUS.want ? 'ON' : 'OFF'}</button>`, 'Original Premium Gems theme, quiet in the background')
    + row('MUSIC VOLUME', `<input type="range" class="pg-musvol" data-mus="vol" min="0" max="60" step="1" value="${Math.round(MUS.vol * 100)}" aria-label="Music volume"><b class="pg-musv">${Math.round(MUS.vol * 100)}%</b>`);
  if (SETC === 'input') body = grp('CONTROLLER') + row('USE THE CONTROLLER IN THE APP', tg('consolePad', S.consolePad !== false, na)) + row('BUTTON GLYPHS', ['auto', 'xbox', 'ps'].map(g => `<button type="button" class="pg-seg${(S.glyphs || 'auto') === g ? ' on' : ''}" data-gl="${g}"${na ? ' disabled' : ''}>${g.toUpperCase()}</button>`).join(''));
  if (SETC === 'net') body = grp('DOWNLOADS & STORAGE MANAGEMENT') + row('LIMIT DOWNLOAD BANDWIDTH', `${tg('limitOn', (S.limit || 0) > 0, na)}<span class="pg-lim">${S.limit ? Math.round(S.limit / 1048576) + ' MB/S' : 'UNLIMITED'}</span><input type="range" min="1" max="100" value="${S.limit ? Math.round(S.limit / 1048576) : 100}" id="pgLim"${na || !S.limit ? ' disabled' : ''}>`)
    + row('GAMES FOLDER', `<span class="pg-path">C:\\Program Files\\Premium Games\\GAMES</span>`) + row('STORAGE AVAILABLE', `<span class="pg-sel">${FREE ? gb(FREE) : '—'}</span>`);
  if (SETC === 'privacy') body = grp('ACCOUNT & PROFILE STATUS') + row(`CONNECTED PROFILE: ${esc((($('#meName') || {}).textContent || 'GUEST').toUpperCase())}${signedIn() ? ' (VERIFIED)' : ''}`, '<a class="pg-btnd" href="#pg-profile">' + svg('shield') + 'MANAGE PROFILE</a>') + row('PARENTAL CONTROLS & ACCOUNT PAGE', '<a class="pg-btnd" href="#account">OPEN</a>');
  el.innerHTML = head('LAUNCHER SETTINGS', 'SYSTEM CONFIGURATION & PREFERENCES', `<span class="pg-hr">CONFIGURATION: LOCAL • CLIENT v${esc(isApp && P.version || 'WEB')}</span>${corner}`) + `<div class="pg-two">
    <div class="pg-panel pg-cats"><h3>SETTINGS CATEGORIES</h3>${cats.map(c => `<button type="button" class="pg-cat${SETC === c[0] ? ' on' : ''}" data-c="${c[0]}">${svg(c[1])}<span><b>${c[2]}</b><small>${c[3]}</small></span></button>`).join('')}<div class="pg-pfoot">SYSTEM INTEGRITY: 100% // ALL SYSTEMS NOMINAL</div></div>
    <div class="pg-panel pg-setb"><h3>${cats.find(c => c[0] === SETC)[2]} <i>// SYSTEM & CLIENT PREFERENCES</i>${corner}</h3>${na ? '<div class="pg-note">THESE SETTINGS ARE IN THE PREMIUM GEMS APP. <a href="#download">GET THE APP</a></div>' : ''}${body}
      <div class="pg-pfoot"><span>ALL CHANGES ARE SAVED AUTOMATICALLY</span><span><button type="button" class="pg-btnd" id="pgReset">↺ RESET TO DEFAULT</button><button type="button" class="pg-btnw" id="pgApply">${svg('check')}APPLY & SAVE</button></span></div></div></div>`;
  el.querySelectorAll('[data-c]').forEach(b => b.onclick = () => { SETC = b.dataset.c; render(); });
  el.querySelectorAll('[data-look]').forEach(b => b.onclick = () => { LS.set('pg-look', b.dataset.look); document.documentElement.classList.toggle('pg-light', b.dataset.look === 'light'); barSync(); render(); });
  const thb = el.querySelector('#pgTheme'); if (thb) { const m = thb.nextElementSibling; thb.onclick = e => { e.stopPropagation(); m.hidden = !m.hidden; }; document.addEventListener('click', () => { m.hidden = true; }, { once: true });
    m.querySelectorAll('[data-theme]').forEach(b => b.onclick = () => { THEME = b.dataset.theme; LS.set('pg-theme', THEME); themeApply(); render(); }); }
  const lb = el.querySelector('#pgLang'); if (lb) { const m = lb.nextElementSibling; lb.onclick = e => { e.stopPropagation(); m.hidden = !m.hidden; }; document.addEventListener('click', () => { m.hidden = true; }, { once: true });
    m.querySelectorAll('[data-lang]').forEach(b => b.onclick = () => { LANG = b.dataset.lang; LS.set('pg-lang', LANG); drawSide(); render(); decorateCards(true); langApply(); }); }
  const save = async o => { if (!isApp) return; try { SETV = await P.setSettings(o); } catch (e) {} render(); };
  el.querySelectorAll('.pg-tg[data-k]').forEach(b => b.onclick = () => { const k = b.dataset.k, on = !b.classList.contains('on'); if (k === 'limitOn') save({ limit: on ? 20 * 1048576 : 0 }); else save({ [k]: on }); });
  el.querySelectorAll('[data-gl]').forEach(b => b.onclick = () => save({ glyphs: b.dataset.gl }));
  el.querySelectorAll('[data-mus=on]').forEach(b => b.onclick = () => { musSet(!MUS.want); render(); });
  el.querySelectorAll('[data-mus=vol]').forEach(r => r.oninput = () => { MUS.vol = +r.value / 100; LS.set('pg-music-vol', MUS.vol); const v = r.parentElement.querySelector('.pg-musv'); if (v) v.textContent = r.value + '%'; if (MUS.el && MUS.on) musFade(MUS.vol, 120); });
  const lim = el.querySelector('#pgLim'); if (lim) lim.onchange = () => save({ limit: +lim.value * 1048576 });
  const fs = el.querySelector('[data-a="fs"]'); if (fs) fs.onclick = () => { try { P.fullscreen(!document.fullscreenElement); } catch (e) {} };
  el.querySelector('#pgReset').onclick = () => save({ startup: true, consoleBoot: false, sounds: true, consolePad: true, glyphs: 'auto', limit: 0 });
  el.querySelector('#pgApply').onclick = async () => { if (isApp) { try { SETV = await P.setSettings(SETV || {}); } catch (e) {} } const b = el.querySelector('#pgApply'); if (b) { b.innerHTML = svg('check') + 'SAVED'; setTimeout(() => { if (viewOf() === 'settings') render(); }, 1200); } };
}
// ---- tools: the store's other places
function renderTools(el) {
  const t = [['market', 'market', 'MARKET', 'Buy and sell items'], ['workshop', 'tools', 'WORKSHOP', 'Worlds and mods made by players'],
    ['downloads', 'dl', 'DOWNLOADS', 'What is downloading and installing'], ['plus', 'star', 'PREMIUM PLUS', 'The subscription'], ['coins', 'coin', 'PG COINS', 'Your coins and orders'],
    isApp ? ['@shots', 'shot', 'SCREENSHOTS', 'The pictures you took in games'] : ['download', 'dl', 'GET THE APP', 'Premium Gems for Windows'], ['partner', 'chart', 'PARTNER PORTAL', 'Manage your games and the store']];
  el.innerHTML = head('FIELD TOOLS', 'UTILITIES & SERVICES', corner) + `<div class="pg-tools">${t.map(x => `<a class="pg-tool" href="${x[0] === 'partner' ? 'partner/' : x[0][0] === '@' ? '#pg-tools' : '#' + x[0]}" data-t="${x[0]}">${svg(x[1])}<b>${x[2]}</b><small>${x[3]}</small></a>`).join('')}</div>`;
  const sh = el.querySelector('[data-t="@shots"]'); if (sh) sh.onclick = e => { e.preventDefault(); try { P.openShots(); } catch (er) {} };
}
// ---- the operator profile: your card on the left, your account on the right (the store's own account parts inside it)
const ACCT = ['prof', 'statusBox', 'acct'];
function profBack() { const sec = $('section[data-view="account"]'); if (!sec) return; for (const id of ACCT) { const n = document.getElementById(id); if (n && !sec.contains(n)) sec.appendChild(n); } }
function renderProfile(el) {
  const nm = ($('#meName') || {}).textContent || 'GUEST', pid = ($('#mePid') || {}).textContent || '', av = ($('#meAv') || {}).outerHTML || '', on = signedIn();
  el.innerHTML = head('MY PROFILE', 'ACCOUNT & SECURITY PROTOCOLS', `<span class="pg-hr">ACCOUNT STATUS: ${on ? 'VERIFIED' : 'GUEST'} // SECURE_LINK_01</span>${corner}`) + `<div class="pg-two pg-prof">
    <div class="pg-panel pg-pcard"><div class="pg-avb">${on && myAvatar() ? `<img class="pg-aimg" src="${esc(myAvatar())}" alt="">` : on && av ? av : svg('user')}<i class="${on ? 'on' : ''}"></i></div>
      ${on ? `<div class="pg-avacts"><button type="button" class="pg-btnd" id="pgAvSet">${svg('user')}CHANGE PICTURE</button>${myAvatar() ? '<button type="button" class="pg-btnd" id="pgAvRm">REMOVE</button>' : ''}</div><p class="pg-avmsg" id="pgAvMsg"></p>` : ''}<h2>PROFILE: ${esc(nm.toUpperCase())}</h2><p>${on ? 'ACTIVE // ONLINE' : 'GUEST ACCESS'}</p>
      <div class="pg-kv"><div><span>PROFILE ID:</span><b>${esc(pid || '—')}</b></div><div><span>STATUS:</span><b>${on ? 'ACTIVE // ONLINE' : 'GUEST'}</b></div><div><span>GAMES INSTALLED:</span><b>${isApp ? Object.keys(INST).length : '—'}</b></div><div><span>TOTAL PLAY TIME:</span><b>${isApp ? hrs(Object.values(INST).reduce((a, x) => a + (x.playMs || 0), 0)) : '—'}</b></div></div>
      ${on ? '' : '<button type="button" class="pg-btnw" id="pgSignIn">ENTER LAUNCHER • SIGN IN</button>'}</div>
    <div class="pg-panel pg-acctp"><h3>ACCOUNT DETAILS & SECURITY OVERVIEW${corner}</h3><div id="pgAcctSlot"></div></div></div>
    ${on ? `<div class="pg-panel pg-licp"><h3>LICENSES <i>// الرخص</i>${corner}</h3>${licensesSection()}</div>` : ''}`;
  const slot = el.querySelector('#pgAcctSlot'); if (slot && !on) slot.innerHTML = '<p class="pg-empty" style="direction:ltr;text-align:left">SIGN IN TO SEE YOUR ACCOUNT DETAILS, SECURITY AND PARENTAL CONTROLS.</p>'; else if (slot) for (const id of ACCT) { const n = document.getElementById(id); if (n) slot.appendChild(n); }
  const si = el.querySelector('#pgSignIn'); if (si) si.onclick = () => { const b = $('#signIn'); if (b) b.click(); };
  // the account's picture: pick one on this computer (cut to a square), saved to the account (the phone shows it too)
  const msg = t => { const m = el.querySelector('#pgAvMsg'); if (m) m.textContent = t; };
  const set = el.querySelector('#pgAvSet'); if (set) set.onclick = async () => { const img = await pickPicture(); if (!img) return; msg(LANG === 'ar' ? 'جارٍ الحفظ…' : 'SAVING…');
    try { await setAvatar(img); msg(''); render(); } catch (e) { msg(LANG === 'ar' ? 'ما انحفظت الصورة، جرّب مرة ثانية' : 'COULD NOT SAVE THE PICTURE'); } };
  const rm = el.querySelector('#pgAvRm'); if (rm) rm.onclick = async () => { try { await setAvatar(''); render(); } catch (e) { msg(LANG === 'ar' ? 'ما انشالت الصورة' : 'COULD NOT REMOVE IT'); } };
}
// the picture on the account's own places (the top bar's letter, the side's profile button): drawn over them
function avCss(img) { let st = document.getElementById('pgAvCss'); if (!st) { st = document.createElement('style'); st.id = 'pgAvCss'; document.head.appendChild(st); }
  st.textContent = img ? `#meAv,.pg-avb .av{background:url("${img}") center/cover no-repeat!important;color:transparent!important;font-size:0!important}#meAv *,.pg-avb .av *{visibility:hidden}.pg-opi{background:url("${img}") center/cover no-repeat;border-radius:50%}.pg-opi>.ic{opacity:0}` : ''; }
// ---- the engine: your projects, and installing it
// Premium Engine needs the programmer license (رخصة مبرمج): without it the engine's pages show the locked card instead
const engLocked = () => isApp && !hasLicense('programmer');
const engLockHtml = (t, s) => head(t, s) + `<div class="pglock">${licenseCard('programmer', { big: true })}<h3>تحتاج رخصة مبرمج</h3><p>Premium Engine يشتغل بس للحسابات اللي عندها رخصة مبرمج معتمدة من مجموعة بريميوم جيمز. ${signedIn() ? 'حسابك ما عنده الرخصة للحين.' : 'سجّل دخولك بحساب عنده الرخصة.'}</p></div>`;
async function engineData() { if (!isApp) return null; try { ENG = await P.engine.status(); } catch (e) { ENG = null; } return ENG; }
async function engineAct(k) { if (!isApp) { location.href = 'engine/'; return; } if (engLocked()) { location.hash = 'pg-projects'; return; } const e = ENG || await engineData(); const ver = e && e.installed && e.installed[0] && e.installed[0].version;
  try { if (k === 'editor') { if (ver) await P.engine.launch(ver); else location.hash = 'pg-projects'; } if (k === 'assets') await P.engine.showFolder('projects'); } catch (er) { alert(er && er.message || er); } }
async function renderProjects(el) {
  if (!isApp) { el.innerHTML = head('PROJECTS MANAGER', 'ENGINE INSTALLATION & BUILD MANAGER') + `<div class="pg-note big">PREMIUM ENGINE RUNS ON YOUR COMPUTER: <a href="#download">GET THE APP</a> OR <a href="engine/">SEE THE ENGINE</a>.</div>`; return; }
  if (engLocked()) { el.innerHTML = engLockHtml('PROJECTS MANAGER', 'ENGINE INSTALLATION & BUILD MANAGER'); return; }
  if (!el.innerHTML) el.innerHTML = head('PROJECTS MANAGER', 'ENGINE INSTALLATION & BUILD MANAGER') + '<p class="pg-empty">LOADING…</p>';
  const e = await engineData() || { installed: [], projects: [], available: [] }; if (viewOf() !== 'projects') return;
  const cur = e.latest || ((e.available || [])[0] || {}).version || '', inst = e.installed || [], have = inst.find(x => x.version === cur), ver = (inst[0] || {}).version, av = (e.available || []).find(x => x.version === cur) || {};
  const qv = LS.get('pg-projq', '') || '', q = qv.toLowerCase(), pr = (e.projects || []).filter(p => !q || p.name.toLowerCase().includes(q));
  const T = { ThirdPerson: 'THIRD PERSON', FirstPerson: 'FIRST PERSON', Blank: 'BLANK' };
  el.innerHTML = head('PROJECTS MANAGER', 'ENGINE INSTALLATION & BUILD MANAGER', `<span class="pg-hr">[ ENGINE BUILD: v${esc(cur || '—')} • ${have ? 'INSTALLED' : 'VERIFIED'} ]</span>${corner}`) + `<div class="pg-two pg-eng2">
    <div class="pg-panel pg-projs"><h3>CURRENT OPERATIONS <i>// MY PROJECTS (${(e.projects || []).length} TOTAL)</i></h3>
      <div class="pg-bar"><label class="pg-search wide">${svg('search')}<input id="pgPq" type="search" placeholder="SEARCH PROJECTS..." value="${esc(qv)}"></label><button type="button" class="pg-btnd" id="pgNew"${ver ? '' : ' disabled'}>${svg('plus')}CREATE NEW PROJECT</button></div>
      <div class="pg-plist">${pr.map((p, i) => `<div class="pg-proj${i === 0 ? ' on' : ''}"><span class="pg-pth">${p.thumb ? `<img src="${p.thumb}" alt="">` : `<img class="ph" src="img/brand/engine-icon.png" alt="">`}</span>
        <div class="pg-pi"><h4>${esc(p.name.toUpperCase())}</h4><p>TYPE: <b>${T[p.template] || esc((p.template || 'PROJECT').toUpperCase())}</b> • ENGINE: <b>${esc(p.engine || '—')}</b> • LEVELS: <b>${p.levels || 0}</b> • MODIFIED: <b>${esc(ago(p.modified))}</b></p>
          <div class="pg-pb">${p.engine && cur && p.engine !== cur && !inst.find(x => x.version === p.engine) ? '<span class="pg-pill a">' + svg('hourglass') + 'PENDING ENGINE UPDATE</span>' : '<span class="pg-pill g"><i></i>READY FOR EDITOR</span>'}
            <span><button type="button" class="pg-btnd" data-open="${esc(p.file)}"${ver ? '' : ' disabled'}>${svg('play')}OPEN</button><button type="button" class="pg-btnd" data-fold="${esc(p.file)}">${svg('settings')}SETTINGS</button></span></div></div></div>`).join('') || '<p class="pg-empty">NO PROJECTS YET. CREATE ONE.</p>'}</div></div>
    <div class="pg-panel pg-einst"><h3>${svg('cube')} ENGINE INSTALLATION & BUILD SETUP</h3>
      <div class="pg-box"><h4>CURRENT BUILD: v${esc(cur || '—')}</h4><p>STATUS: ${have ? '<span class="pg-pill g"><i></i>INSTALLED // READY</span>' : '<span class="pg-pill a">NOT INSTALLED // READY TO INSTALL</span>'}</p><p class="m">DOWNLOAD SIZE: ${mbOrGb(av.size)} // INSTALLED BUILDS: ${inst.length}</p></div>
      <div class="pg-box"><h4>INSTALLATION</h4><p class="m">1. INSTALLATION PATH</p><div class="pg-pathrow"><span class="pg-path">${esc(have ? have.dir : 'Premium Games \\ ENGINE \\ ' + (cur || ''))}</span><button type="button" class="pg-btnd" id="pgBrowse"${ver ? '' : ' disabled'}>${svg('folder')}BROWSE</button></div>
        <p class="m">2. PROJECTS FOLDER</p><div class="pg-pathrow"><span class="pg-path">${esc(e.projectsDir || '')}</span><button type="button" class="pg-btnd" id="pgPf">${svg('folder')}BROWSE</button></div></div>
      <button type="button" class="pg-btnw big" id="pgEI"${cur || have ? '' : ' disabled'}>${have ? svg('play') + 'LAUNCH PREMIUM ENGINE' : svg('dl') + 'INSTALL PREMIUM ENGINE'}</button>
      <div class="pg-box"><h4>SYSTEM REQUIREMENTS CHECKLIST:</h4><ul class="pg-req"><li>${svg('check')}OS: WINDOWS 10/11 64-BIT</li><li>${svg('check')}GRAPHICS: OPENGL 3.3 OR NEWER</li><li>${svg('check')}AVAILABLE DISK SPACE: ${FREE ? gb(FREE) : '—'} AVAILABLE</li></ul></div>
      <div class="pg-lic">LICENSE: PREMIUM GEMS DEVELOPER AGREEMENT // SECURE INSTALLATION</div></div></div>`;
  fitPanels();
  const pq = el.querySelector('#pgPq'); pq.onchange = () => { LS.set('pg-projq', pq.value); render(); };
  el.querySelector('#pgNew').onclick = async () => { const name = prompt('PROJECT NAME'); if (!name) return; const t = (prompt('TEMPLATE: ThirdPerson / FirstPerson / Blank', 'ThirdPerson') || 'ThirdPerson').trim(); try { await P.engine.newProject(ver, ['ThirdPerson', 'FirstPerson', 'Blank'].includes(t) ? t : 'ThirdPerson', name); } catch (er) { alert(er && er.message || er); } setTimeout(render, 2500); };
  el.querySelectorAll('[data-open]').forEach(b => b.onclick = async () => { try { await P.engine.launch(ver, b.dataset.open); } catch (er) { alert(er && er.message || er); } });
  el.querySelectorAll('[data-fold]').forEach(b => b.onclick = async () => { try { await P.engine.showFolder(b.dataset.fold); } catch (er) {} });
  el.querySelector('#pgBrowse').onclick = () => { try { P.engine.showFolder(ver); } catch (er) {} };
  el.querySelector('#pgPf').onclick = () => { try { P.engine.showFolder('projects'); } catch (er) {} };
  el.querySelector('#pgEI').onclick = async () => { const b = el.querySelector('#pgEI'); try { if (have) await P.engine.launch(have.version); else { b.disabled = true; b.textContent = 'INSTALLING…'; await P.engine.install(cur); } } catch (er) { alert(er && er.message || er); } render(); };
}
// the projects' two big boxes reach down to the bottom of the window, leaving the same gap there as at the side
function fitPanels() { const ps = $$('.pg-eng2>.pg-panel'); if (!ps.length) return; const gap = parseFloat(getComputedStyle($('#main')).paddingRight) || 34;
  ps.forEach(p => { p.style.height = ''; }); const want = innerHeight - ps[0].getBoundingClientRect().top - gap, nat = Math.max(...ps.map(p => p.scrollHeight));
  const h = Math.max(want, 420); ps.forEach(p => { p.style.height = h + 'px'; }); }
addEventListener('resize', () => { if (viewOf() === 'projects') fitPanels(); });
async function renderEngHub(el) {
  if (!isApp) { el.innerHTML = head('ENGINE HUB', 'INSTALLED BUILDS & STATUS') + `<div class="pg-note big">PREMIUM ENGINE RUNS ON YOUR COMPUTER: <a href="#download">GET THE APP</a> OR <a href="engine/">SEE THE ENGINE</a>.</div>`; return; }
  if (engLocked()) { el.innerHTML = engLockHtml('ENGINE HUB', 'INSTALLED BUILDS & STATUS'); return; }
  const e = await engineData() || { installed: [], available: [], running: [] }; if (viewOf() !== 'enghub') return;
  el.innerHTML = head('ENGINE HUB', 'INSTALLED BUILDS & STATUS', corner) + `<div class="pg-panel"><h3>INSTALLED BUILDS</h3>${(e.installed || []).map(x => `<div class="pg-row"><div><span>PREMIUM ENGINE v${esc(x.version)}</span><small>${esc(x.dir)}</small></div>
      <div><button type="button" class="pg-btnw" data-l="${esc(x.version)}">${svg('play')}LAUNCH</button><button type="button" class="pg-btnd" data-f="${esc(x.version)}">${svg('folder')}FOLDER</button><button type="button" class="pg-btnd" data-u="${esc(x.version)}">UNINSTALL</button></div></div>`).join('') || '<p class="pg-empty">NO BUILD INSTALLED. <a href="#pg-projects">INSTALL ONE</a>.</p>'}
    <h3 style="margin-top:26px">AVAILABLE BUILDS</h3>${(e.available || []).slice(0, 6).map(x => `<div class="pg-row"><div><span>v${esc(x.version)}${x.version === e.latest ? ' • LATEST' : ''}</span><small>${mbOrGb(x.size)}</small></div><div>${(e.installed || []).find(i => i.version === x.version) ? '<span class="pg-pill g"><i></i>INSTALLED</span>' : `<button type="button" class="pg-btnd" data-i="${esc(x.version)}">${svg('dl')}INSTALL</button>`}</div></div>`).join('')}</div>`;
  const act = (sel, k, f) => el.querySelectorAll(sel).forEach(b => b.onclick = async () => { try { await f(b.dataset[k]); } catch (er) { alert(er && er.message || er); } render(); });
  act('[data-l]', 'l', v => P.engine.launch(v)); act('[data-f]', 'f', v => P.engine.showFolder(v)); act('[data-u]', 'u', v => confirm('UNINSTALL v' + v + '?') && P.engine.uninstall(v)); act('[data-i]', 'i', v => P.engine.install(v));
}

/* ------------------------------------------------------------------ Premium Community ------------------------------------------------------------------ */
// Friends, servers (text and voice channels, like Discord), direct messages and groups, voice calls with screen share, Discover.
// Reached only from its tab on the top bar. Friends, messages and calls come from social.js / rtc.js (the same data, the same
// Firestore); the servers are servers/<sid> (+ /ch/<channel>/msgs) and invites/<code>.
const SOC = () => window.__social && window.__social.api ? window.__social : null;
const CM = { servers: {}, pub: [], pubAt: 0, sid: LS.get('pg-sid', ''), cid: '', msgs: [], un: {}, uid: '', q: '', lim: 60 };
const online = id => { const S = SOC(); if (!S) return false; const t = S.api.tsOf((S.pres[id] || {}).at); return t && Date.now() - t < 3 * 60000; };
const fname = (id, f) => { const S = SOC(); const p = S && S.prof[id] || {}; return p.name || (f && f.username) || 'player'; };
function cmOff(k) { if (CM.un[k]) { try { CM.un[k](); } catch (e) {} delete CM.un[k]; } }
function cmStart() {   // my servers (live), for whoever is signed in
  const S = SOC(); if (!S) return; const u = S.api.uid(); if (u === CM.uid) return; Object.keys(CM.un).forEach(cmOff); CM.uid = u; CM.servers = {};
  if (!u) return; const { F, fs } = S.api;
  CM.un.sv = F.onSnapshot(F.query(F.collection(fs, 'servers'), F.where('members', 'array-contains', u)), sn => { const nx = {}; sn.forEach(d => nx[d.id] = d.data()); CM.servers = nx; cmRedraw(); }, e => console.warn('servers', e));
}
async function cmPublic(force) { const S = SOC(); if (!S || (!force && Date.now() - CM.pubAt < 60000)) return; const { F, fs } = S.api; CM.pubAt = Date.now();
  try { const sn = await F.getDocs(F.query(F.collection(fs, 'servers'), F.where('public', '==', true), F.limit(60))); CM.pub = []; sn.forEach(d => CM.pub.push({ id: d.id, ...d.data() })); } catch (e) { console.warn('discover', e); }
  cmRedraw(); }
let cmT = 0; function cmRedraw() { if (cmT) return; cmT = setTimeout(() => { cmT = 0; const v = viewOf(); if (!['comm', 'servers', 'voice', 'discover'].includes(v)) return; const ae = document.activeElement, typing = ae && /^(INPUT|TEXTAREA)$/.test(ae.tagName) && ae.closest('#pgView'); if (v === 'servers') { if (typing || (CM.sidDrawn === CM.sid && CM.idsDrawn === Object.keys(CM.servers).join())) { drawServerParts(); return; } } else if (typing || $('#pgRcpt')) return; render(); }, 80); }
function cmWire() { let n = 0; const t = setInterval(() => { const S = SOC(); if (!S && ++n < 240) return; clearInterval(t); if (!S) return;
  S.subs.add(() => { cmStart(); cmRedraw(); }); S.api.RTC.addListener(() => cmRedraw()); cmStart(); cmRedraw(); setInterval(cmStart, 2000);
  setInterval(() => { const lv = $$('[data-lv]'); if (!lv.length || !S.api.RTC.cur) return; const L = S.api.RTC.levels ? S.api.RTC.levels() : {}; for (const el of lv) { const id = el.dataset.lv; el.classList.toggle('talk', (L[id] || 0) > .06); }
    const w = $('#cmWave'); if (w) { const me = L[S.api.uid()] || 0; w.querySelectorAll('i').forEach((b, i) => { b.style.height = Math.max(8, Math.min(100, (me * 260) * (.4 + Math.abs(Math.sin(Date.now() / 140 + i)) * .8))) + '%'; }); } }, 110); }, 250); }
const cmHead = (a, b, right = '') => `<div class="pg-head"><h1>${svg('compass')} ${a} <i>// ${b}</i></h1>${right}${corner}</div>`;
function cmChips(on) { const S = SOC(), n = S ? Object.values(S.friends).filter(f => f.status === 'ok').length : 0;
  return `<div class="pg-bar"><div class="pg-chips">${[['comm', `FRIENDS (${n})`], ['servers', 'SERVERS'], ['friends', 'CHATS'], ['voice', 'CALLS'], ['groups', 'GROUPS']].map(([k, l]) => `<a class="pg-chip${on === k ? ' on' : ''}" href="#${k === 'friends' || k === 'groups' ? 'friends' : 'pg-' + k}" data-cg="${k}">${l}</a>`).join('')}</div>
    <label class="pg-search">${svg('search')}<input id="cmQ" type="search" placeholder="SEARCH COMMUNITY..." value="${esc(CM.q)}" autocomplete="off"></label></div>`; }
function cmChipWire(el) { const q = el.querySelector('#cmQ'); if (q) q.oninput = () => { CM.q = q.value; const p = q.selectionStart; render(); const n = $('#cmQ'); if (n) { n.focus(); n.setSelectionRange(p, p); } };
  el.querySelectorAll('[data-cg="groups"]').forEach(a => a.addEventListener('click', () => setTimeout(() => { const b = document.querySelector('#social .sc-tabs [data-t="chats"]'); if (b) b.click(); }, 50))); }
// the call panel (friends page and Voice & Calls): who is in it, who is talking, my microphone, mute / share / leave, the shared screen
function callPanel(big) {
  const S = SOC(), R = S && S.api.RTC, cur = R && R.cur; if (!S) return '<div class="pg-panel cm-call"><p class="pg-empty">LOADING…</p></div>';
  const live = R.groupCalls ? Object.entries(R.groupCalls()) : [];
  if (!cur || !cur.data) return `<div class="pg-panel cm-call"><h2 class="cm-ct">COMMUNITY HUB <i>// PREMIUM COMMUNITY</i></h2><p class="cm-cs">NO ACTIVE CALL</p>
    <p class="pg-empty">CALL A FRIEND, OR JOIN A VOICE ROOM OF A GROUP OR A SERVER.</p>${live.length ? `<div class="cm-rooms">${live.map(([g, c]) => `<button type="button" class="pg-btnd" data-join="${esc(c.id)}">${svg('speaker')}${esc(roomName(c.data))} · ${(c.data.in || []).length}</button>`).join('')}</div>` : ''}</div>`;
  const d = cur.data, names = d.names || {}, me = S.api.uid(), sc = cur.screens || {}, scr = Object.keys(sc);
  const ppl = (d.in || []).map(id => `<div class="cm-pp" data-lv="${esc(id)}">${S.api.av(names[id] || (id === me ? S.api.myName() : '?'))}<i class="cm-on"></i><span>${esc(id === me ? (S.api.myName() || 'YOU') : names[id] || '')}</span></div>`).join('');
  const shareOn = !!cur.screen;
  return `<div class="pg-panel cm-call${big ? ' big' : ''}"><h2 class="cm-ct">${esc(roomName(d))}</h2><p class="cm-cs">ACTIVE CALL // ${(d.in || []).length} PARTICIPANT${(d.in || []).length === 1 ? '' : 'S'}${R.connState && R.connState() ? ' // ' + esc(R.connState()) : ''}</p>
    <div class="cm-cbody"><div class="cm-cl"><div class="cm-pps">${ppl}</div><div class="cm-mic"><button type="button" class="cm-micb${cur.muted ? ' off' : ''}" data-ca="mute">${svg(cur.muted ? 'micoff' : 'mic')}</button><div class="cm-wave" id="cmWave">${'<i></i>'.repeat(28)}</div></div></div>
      <div class="cm-scr">${scr.length ? `<video id="cmVid" autoplay playsinline muted></video><span class="cm-live">● LIVE</span><b>${esc(names[scr[0]] || '')}</b>` : shareOn ? `<div class="cm-self"></div><span class="cm-live">● LIVE</span><b>YOUR SCREEN</b>` : `<div class="cm-noscr">${svg('screen')}<span>NO SCREEN SHARED</span></div>`}</div></div>
    <div class="cm-cb"><button type="button" class="pg-btnw" data-ca="mute">${svg(cur.muted ? 'mic' : 'micoff')}${cur.muted ? 'UNMUTE' : 'MUTE'}</button><button type="button" class="pg-btnd" data-ca="share">${svg('screen')}${shareOn ? 'STOP SHARING' : 'SHARE SCREEN'}</button><button type="button" class="pg-btnd" data-ca="deaf">${svg('speaker')}${cur.deaf ? 'UNDEAFEN' : 'DEAFEN'}</button><button type="button" class="pg-btnd cm-red" data-ca="leave">${svg('hangup')}DISCONNECT</button></div></div>`;
}
function roomName(d) { const S = SOC(); if (!d) return ''; if (d.kind === 'server') { const [sid, cid] = String(d.group || '').split('/'), sv = CM.servers[sid] || {}; const ch = (sv.channels || []).find(c => c.id === cid); return (sv.name || 'SERVER').toUpperCase() + ' // ' + ((ch && ch.name) || 'VOICE').toUpperCase(); }
  if (d.kind === 'group') return ((S && S.groups[d.group] || {}).name || 'GROUP').toUpperCase() + ' // VOICE ROOM'; if (d.kind === 'remote') return 'REMOTE PLAY'; return 'VOICE CALL'; }
function callWire(el) { const S = SOC(); if (!S) return; const R = S.api.RTC, cur = R.cur;
  el.querySelectorAll('[data-join]').forEach(b => b.onclick = () => R.join(b.dataset.join));
  el.querySelectorAll('[data-ca]').forEach(b => b.onclick = async () => { const a = b.dataset.ca; if (a === 'mute') R.mute(); else if (a === 'deaf') R.deafen(); else if (a === 'leave') R.leave(); else if (a === 'share') { if (R.cur && R.cur.screen) R.stopShare(); else await shareScreen(); } render(); });
  const v = el.querySelector('#cmVid'); if (v && cur) { const sc = cur.screens || {}, k = Object.keys(sc)[0]; const st = k ? sc[k] : null; if (st && v.srcObject !== st) { v.srcObject = st; v.play().catch(() => {}); } v.onclick = () => { try { v.requestFullscreen(); } catch (e) {} }; } }
// pick what to share (in the app: screens and windows, like Discord), then share it
async function shareScreen() { const S = SOC(); if (!S) return;
  if (isApp && P.screenSources) { let l = []; try { l = await P.screenSources(); } catch (e) {} if (!l.length) return S.api.RTC.share();
    const id = await new Promise(res => { const w = document.createElement('div'); w.id = 'pgRcpt';
      w.innerHTML = `<div class="pg-rc cm-pick"><div class="pg-rch">${svg('screen')}<span><b>SHARE YOUR SCREEN</b><small>اختر الشاشة أو النافذة</small></span></div><div class="cm-srcs">${l.map(x => `<button type="button" data-src="${esc(x.id)}">${x.thumb ? `<img src="${x.thumb}" alt="">` : '<i></i>'}<span>${x.screen ? '🖥 ' : ''}${esc(x.name)}</span></button>`).join('')}</div><div class="pg-rcb"><button type="button" class="pg-btnd" data-x>CANCEL</button></div></div>`;
      document.body.appendChild(w); w.querySelector('[data-x]').onclick = () => { w.remove(); res(null); }; w.querySelectorAll('[data-src]').forEach(b => b.onclick = () => { w.remove(); res(b.dataset.src); }); });
    if (!id) return; await P.shareSource(id); }
  await S.api.RTC.share(); }
// ---- friends (the community's home)
function renderComm(el) {
  const S = SOC(); if (!S) { el.innerHTML = cmHead('OPERATIONAL HUB', 'PREMIUM COMMUNITY') + '<p class="pg-empty">LOADING…</p>'; return; }
  if (!signedIn()) { el.innerHTML = cmHead('OPERATIONAL HUB', 'PREMIUM COMMUNITY') + `<div class="pg-note big">SIGN IN TO USE PREMIUM COMMUNITY. <a href="#" id="cmSi">SIGN IN</a></div>`; el.querySelector('#cmSi').onclick = e => { e.preventDefault(); const b = $('#signIn'); if (b) b.click(); }; return; }
  const q = CM.q.trim().toLowerCase(), all = Object.entries(S.friends);
  const ok = all.filter(([id, f]) => f.status === 'ok' && (!q || (f.username || '').includes(q) || fname(id, f).toLowerCase().includes(q))).sort((a, b) => (online(b[0]) - online(a[0])) || (a[1].username || '').localeCompare(b[1].username || ''));
  const inc = all.filter(([, f]) => f.status === 'in'), out = all.filter(([, f]) => f.status === 'out');
  const act = id => { const p = S.pres[id] || {}, R = S.api.RTC, inCall = R.cur && (R.cur.data.in || []).includes(id); if (!online(id)) return ['OFFLINE', '', '']; if (inCall) return ['ONLINE', 'IN YOUR CALL', `<span class="cm-tag b">${svg('mic')}VOICE ACTIVE</span>`];
    if (p.game) return ['ONLINE', 'PLAYING ' + String(p.game).toUpperCase(), `<span class="cm-tag g">${svg('library')}IN-GAME</span>`]; return ['ONLINE', '', '']; };
  const card = ([id, f]) => { const [st, what, tag] = act(id); return `<div class="cm-fr"><div class="cm-av">${S.api.av(f.username)}<i class="${st === 'ONLINE' ? 'on' : ''}"></i></div><div class="cm-ft"><b>${esc(fname(id, f))}</b><small>@${esc(f.username || '')}</small><span class="cm-st ${st === 'ONLINE' ? 'on' : ''}"><i></i>${st}${what ? ' // ' + esc(what) : ''}</span>${tag}</div>
    <div class="cm-fb"><button type="button" class="pg-btnd" data-fa="chat" data-id="${esc(id)}">${svg('chat')}CHAT</button><button type="button" class="pg-btnd" data-fa="call" data-id="${esc(id)}">${svg('phone')}CALL</button><button type="button" class="pg-btnd cm-more" data-fa="more" data-id="${esc(id)}">⋯</button></div></div>`; };
  const svs = Object.entries(CM.servers).concat(CM.pub.filter(p => !CM.servers[p.id]).map(p => [p.id, p])).slice(0, 6);
  el.innerHTML = cmHead('OPERATIONAL HUB', 'PREMIUM COMMUNITY') + cmChips('comm') + `<div class="cm-grid">
    <div class="cm-left"><div class="pg-sub">ROSTER <i>// FRIENDS</i></div>
      <div class="cm-add"><input id="cmAdd" placeholder="ADD A FRIEND BY USERNAME" autocomplete="off"><button type="button" class="pg-btnw" id="cmAddB">${svg('plus')}ADD FRIEND</button></div>
      ${inc.length ? `<div class="cm-req"><small>FRIEND REQUESTS</small>${inc.map(([id, f]) => `<div class="cm-rq">${S.api.av(f.username)}<b>@${esc(f.username)}</b><button type="button" class="pg-btnw" data-fa="accept" data-id="${esc(id)}">ACCEPT</button><button type="button" class="pg-btnd" data-fa="remove" data-id="${esc(id)}">DECLINE</button></div>`).join('')}</div>` : ''}
      <div class="cm-list">${ok.map(card).join('') || '<p class="pg-empty">NO FRIENDS YET. ADD ONE BY THEIR USERNAME.</p>'}</div>
      ${out.length ? `<div class="cm-req"><small>PENDING</small>${out.map(([id, f]) => `<div class="cm-rq">${S.api.av(f.username)}<b>@${esc(f.username)}</b><button type="button" class="pg-btnd" data-fa="remove" data-id="${esc(id)}">CANCEL</button></div>`).join('')}</div>` : ''}</div>
    <div class="cm-right"><div class="pg-sub">ACTIVE COMMUNICATIONS</div>${callPanel()}
      <div class="pg-sub">FEATURED SERVERS</div><div class="cm-svs">${svs.map(([id, sv]) => `<a class="cm-sv" href="#pg-servers" data-sv="${esc(id)}">${svIcon(sv)}<span><b>${esc(sv.name)}</b><small>${esc(sv.desc || ((sv.members || []).length + ' MEMBERS'))}</small></span></a>`).join('') || '<p class="pg-empty">NO SERVERS YET. <a href="#pg-servers">CREATE ONE</a> OR <a href="#pg-discover">DISCOVER</a>.</p>'}</div></div></div>`;
  cmChipWire(el); callWire(el);
  const add = el.querySelector('#cmAdd'); el.querySelector('#cmAddB').onclick = () => S.api.addFriend(add.value).then(() => { add.value = ''; }); add.onkeydown = e => { if (e.key === 'Enter') el.querySelector('#cmAddB').click(); };
  el.querySelectorAll('[data-fa]').forEach(b => b.onclick = () => { const a = b.dataset.fa; if (a === 'chat') { location.hash = 'friends'; setTimeout(() => S.api.friendAct(b.dataset.id, 'chat'), 60); } else S.api.friendAct(b.dataset.id, a, b); });
  el.querySelectorAll('[data-sv]').forEach(a => a.addEventListener('click', () => { CM.sid = a.dataset.sv; LS.set('pg-sid', CM.sid); CM.cid = ''; }));
  cmPublic();
}
const svIcon = sv => `<span class="cm-sicon" style="--c:${esc((sv && sv.color) || '#3fd46a')}">${esc(String((sv && sv.name) || '?').trim().split(/\s+/).map(w => w[0]).join('').slice(0, 2).toUpperCase())}</span>`;
// ---- servers: the rail of my servers, the channels, the channel (messages, or the voice room), the members
function renderServers(el) {
  const S = SOC(); if (!S || !signedIn()) { el.innerHTML = cmHead('SERVERS', 'PREMIUM COMMUNITY') + `<p class="pg-empty">${S ? 'SIGN IN TO USE SERVERS.' : 'LOADING…'}</p>`; return; }
  const ids = Object.keys(CM.servers); if (!CM.servers[CM.sid]) { CM.sid = ids[0] || ''; CM.cid = ''; }
  const sv = CM.servers[CM.sid];
  el.innerHTML = cmHead('SERVERS', sv ? esc(sv.name.toUpperCase()) : 'PREMIUM COMMUNITY') + `<div class="cm-srv">
    <div class="cm-rail">${ids.map(id => `<button type="button" class="cm-ri${id === CM.sid ? ' on' : ''}" data-s="${esc(id)}" title="${esc(CM.servers[id].name)}">${svIcon(CM.servers[id])}</button>`).join('')}
      <button type="button" class="cm-ri cm-new" data-new title="CREATE A SERVER">${svg('plus')}</button><button type="button" class="cm-ri cm-new" data-joinc title="JOIN WITH AN INVITE">${svg('link')}</button><a class="cm-ri cm-new" href="#pg-discover" title="DISCOVER">${svg('compass')}</a></div>
    ${sv ? `<div class="cm-chs" id="cmChs"></div><div class="cm-main" id="cmMain"></div><div class="cm-mem" id="cmMem"></div>` : `<div class="cm-empty"><h2>NO SERVERS YET</h2><p class="pg-empty">CREATE YOUR OWN SERVER WITH TEXT AND VOICE CHANNELS, OR JOIN ONE.</p><div class="cm-eb"><button type="button" class="pg-btnw" data-new>${svg('plus')}CREATE A SERVER</button><button type="button" class="pg-btnd" data-joinc>${svg('link')}JOIN WITH AN INVITE</button><a class="pg-btnd" href="#pg-discover">${svg('compass')}DISCOVER</a></div></div>`}</div>`;
  el.querySelectorAll('[data-s]').forEach(b => b.onclick = () => { CM.sid = b.dataset.s; LS.set('pg-sid', CM.sid); CM.cid = ''; render(); });
  el.querySelectorAll('[data-new]').forEach(b => b.onclick = () => serverDialog());
  el.querySelectorAll('[data-joinc]').forEach(b => b.onclick = () => joinDialog());
  CM.sidDrawn = sv ? CM.sid : ''; CM.idsDrawn = ids.join(); if (sv) drawServerParts(true);
}
function drawServerParts(full) {
  const S = SOC(), sv = CM.servers[CM.sid]; if (!S || !sv) return; const me = S.api.uid(), owner = sv.owner === me, R = S.api.RTC;
  const chs = sv.channels || []; if (!chs.find(c => c.id === CM.cid && c.kind === 'text') && !chs.find(c => c.id === CM.cid)) CM.cid = (chs.find(c => c.kind === 'text') || chs[0] || {}).id || '';
  const live = R.groupCalls ? R.groupCalls() : {};
  const C = $('#cmChs'); if (C) C.innerHTML = `<div class="cm-sh"><b>${esc(sv.name)}</b>${owner ? `<button type="button" class="cm-ib" data-sset title="SERVER SETTINGS">${svg('settings')}</button>` : ''}</div>
    <button type="button" class="pg-btnd cm-inv" data-inv>${svg('link')}INVITE PEOPLE</button>
    <div class="cm-cg">TEXT CHANNELS</div>${chs.filter(c => c.kind === 'text').map(c => `<button type="button" class="cm-ch${c.id === CM.cid ? ' on' : ''}" data-c="${esc(c.id)}">${svg('hash')}<span>${esc(c.name)}</span></button>`).join('')}
    <div class="cm-cg">VOICE CHANNELS</div>${chs.filter(c => c.kind === 'voice').map(c => { const lv = live[CM.sid + '/' + c.id], inn = lv ? (lv.data.in || []) : [];
      return `<button type="button" class="cm-ch${c.id === CM.cid ? ' on' : ''}" data-c="${esc(c.id)}">${svg('speaker')}<span>${esc(c.name)}</span>${inn.length ? `<i class="cm-n">${inn.length}</i>` : ''}</button>${inn.map(u => `<div class="cm-vin" data-lv="${esc(u)}">${S.api.av((lv.data.names || {})[u] || '?')}<span>${esc((lv.data.names || {})[u] || '')}</span></div>`).join('')}`; }).join('')}
    ${owner ? '' : `<button type="button" class="cm-leave" data-lsv>${svg('logout')}LEAVE SERVER</button>`}`;
  const M = $('#cmMem'); if (M) { const ms = sv.members || [], nm = sv.names || {}; M.innerHTML = `<div class="cm-cg">MEMBERS — ${ms.length}</div>${ms.map(u => `<div class="cm-mm">${S.api.av(nm[u] || '?')}<span>${esc(nm[u] || 'player')}</span>${u === sv.owner ? `<i title="OWNER">${svg('crown')}</i>` : ''}</div>`).join('')}`; }
  const ch = chs.find(c => c.id === CM.cid), main = $('#cmMain');
  if (main && ch && (full || main.dataset.c !== CM.sid + '/' + CM.cid)) { main.dataset.c = CM.sid + '/' + CM.cid;
    if (ch.kind === 'voice') { const lv = live[CM.sid + '/' + ch.id], inThis = R.cur && R.cur.data && R.cur.data.group === CM.sid + '/' + ch.id;
      main.innerHTML = `<div class="cm-mh">${svg('speaker')}<b>${esc(ch.name)}</b></div><div class="cm-vroom">${inThis ? callPanel(true) : `<div class="cm-vjoin"><h2>${esc(ch.name.toUpperCase())}</h2><p class="pg-empty">${lv ? (lv.data.in || []).length + ' IN THE ROOM' : 'NOBODY IS HERE YET'}</p><button type="button" class="pg-btnw big" data-vj>${svg('mic')}JOIN VOICE</button></div>`}</div>`;
      const vj = main.querySelector('[data-vj]'); if (vj) vj.onclick = () => voiceJoin(ch); callWire(main); unwatchMsgs(); }
    else { main.innerHTML = `<div class="cm-mh">${svg('hash')}<b>${esc(ch.name)}</b></div><div class="cm-msgs" id="cmMsgs"><p class="pg-empty">LOADING…</p></div><div class="cm-rep" id="cmRep" hidden></div>
      <div class="cm-comp"><textarea id="cmText" rows="1" maxlength="1000" placeholder="MESSAGE #${esc(ch.name.toUpperCase())}"></textarea><button type="button" class="cm-ib" data-emo title="EMOJI">😀</button><button type="button" class="pg-btnw" data-send>SEND</button></div>`;
      const ta = main.querySelector('#cmText'); ta.onkeydown = e => { if (e.key === 'Enter' && !e.shiftKey && !e.isComposing) { e.preventDefault(); sendMsg(); } else if (e.key === 'Escape') { CM.reply = null; CM.edit = null; drawRep(); ta.value = ''; } };
      ta.oninput = () => { ta.style.height = 'auto'; ta.style.height = Math.min(160, ta.scrollHeight) + 'px'; };
      main.querySelector('[data-send]').onclick = sendMsg; main.querySelector('[data-emo]').onclick = e => emojiPick(e.currentTarget, x => { ta.value += x; ta.focus(); });
      watchMsgs(); } }
  else if (main && ch && ch.kind === 'voice') { const vr = main.querySelector('.cm-vroom'); const inThis = R.cur && R.cur.data && R.cur.data.group === CM.sid + '/' + ch.id; if (vr && (inThis !== !!vr.querySelector('.cm-call'))) { main.dataset.c = ''; drawServerParts(); return; } if (vr && inThis) { vr.innerHTML = callPanel(true); callWire(vr); } }
  const root = $('#pgView');
  root.querySelectorAll('[data-c]').forEach(b => b.onclick = () => { CM.cid = b.dataset.c; drawServerParts(); });
  const ss = root.querySelector('[data-sset]'); if (ss) ss.onclick = () => serverDialog(CM.sid);
  const inv = root.querySelector('[data-inv]'); if (inv) inv.onclick = () => inviteDialog(CM.sid);
  const ls = root.querySelector('[data-lsv]'); if (ls) ls.onclick = async () => { if (!confirm('LEAVE ' + sv.name + '?')) return; const { F, fs } = S.api; try { await F.updateDoc(F.doc(fs, 'servers', CM.sid), { members: sv.members.filter(x => x !== me) }); } catch (e) { S.api.toast('ما قدرنا'); } };
  setTimeout(langApply, 0);
}
async function voiceJoin(ch) { const S = SOC(), R = S.api.RTC, sv = CM.servers[CM.sid], g = CM.sid + '/' + ch.id; const live = (R.groupCalls ? R.groupCalls() : {})[g];
  if (R.cur && R.cur.data && R.cur.data.group === g) return; if (live) await R.join(live.id); else await R.start('server', sv.members.filter(m => m !== S.api.uid()), sv.names || {}, { group: g }); drawServerParts(true); }
function unwatchMsgs() { cmOff('m'); }
function watchMsgs() { const S = SOC(); const { F, fs } = S.api, key = CM.sid + '/' + CM.cid; if (CM.mkey === key && CM.un.m) { drawMsgs(); return; } CM.mkey = key; CM.msgs = []; CM.lim = 60;
  cmOff('m'); CM.un.m = F.onSnapshot(F.query(F.collection(fs, 'servers', CM.sid, 'ch', CM.cid, 'msgs'), F.orderBy('at', 'desc'), F.limit(CM.lim)), sn => { const a = []; sn.forEach(d => a.push({ id: d.id, pend: d.metadata.hasPendingWrites, ...d.data() })); a.reverse(); if (CM.mkey === key) { CM.msgs = a; drawMsgs(); } }, e => { const b = $('#cmMsgs'); if (b) b.innerHTML = '<p class="pg-empty">COULD NOT LOAD THE MESSAGES.</p>'; console.warn(e); }); }
function drawMsgs() { const S = SOC(), box = $('#cmMsgs'); if (!box || !S) return; const me = S.api.uid(), sv = CM.servers[CM.sid] || {}, atEnd = box.scrollHeight - box.scrollTop - box.clientHeight < 80;
  let prev = null; box.innerHTML = CM.msgs.map(m => { const t = S.api.tsOf(m.at) || Date.now(), same = prev && prev.from === m.from && t - (S.api.tsOf(prev.at) || t) < 5 * 60000; prev = m;
    const rx = m.rx || {}, rxs = Object.entries(rx).filter(([, u]) => u && u.length);
    const txt = esc(m.text || '').replace(/(https?:\/\/[^\s<]+)/g, '<a href="$1" target="_blank" rel="noopener">$1</a>').replace(/@([a-z0-9_.]{3,20})/gi, '<span class="cm-at">@$1</span>');
    return `<div class="cm-m${same ? ' same' : ''}${m.pend ? ' pend' : ''}" data-m="${esc(m.id)}">${same ? '<span class="cm-mav"></span>' : `<span class="cm-mav">${S.api.av(m.name || '?')}</span>`}<div class="cm-mb">${same ? '' : `<div class="cm-mh2"><b>${esc(m.name || 'player')}</b>${m.from === sv.owner ? `<i>${svg('crown')}</i>` : ''}<small>${new Date(t).toLocaleString('en-GB', { hour: '2-digit', minute: '2-digit', day: '2-digit', month: 'short' })}</small></div>`}
      ${m.reply ? `<div class="cm-q"><b>@${esc(m.reply.name || '')}</b> ${esc(String(m.reply.text || '').slice(0, 120))}</div>` : ''}<div class="cm-tx">${txt}${m.edited ? ' <small>(edited)</small>' : ''}</div>
      ${rxs.length ? `<div class="cm-rx">${rxs.map(([e, u]) => `<button type="button" class="${u.includes(me) ? 'on' : ''}" data-rx="${esc(e)}">${esc(e)} ${u.length}</button>`).join('')}</div>` : ''}</div>
      <div class="cm-ma"><button type="button" data-ma="react" title="REACT">😀</button><button type="button" data-ma="reply" title="REPLY">↩</button>${m.from === me ? '<button type="button" data-ma="edit" title="EDIT">✎</button>' : ''}${m.from === me || sv.owner === me ? '<button type="button" data-ma="del" title="DELETE">🗑</button>' : ''}</div></div>`; }).join('') || `<div class="cm-welcome"><h2>WELCOME TO #${esc(((sv.channels || []).find(c => c.id === CM.cid) || {}).name || '')}</h2><p class="pg-empty">THIS IS THE START OF THE CHANNEL.</p></div>`;
  if (atEnd || !CM.drawn) box.scrollTop = box.scrollHeight; CM.drawn = true;
  box.querySelectorAll('[data-m]').forEach(row => { const m = CM.msgs.find(x => x.id === row.dataset.m); if (!m) return;
    row.querySelectorAll('[data-rx]').forEach(b => b.onclick = () => react(m, b.dataset.rx));
    row.querySelectorAll('[data-ma]').forEach(b => b.onclick = () => { const a = b.dataset.ma; if (a === 'react') emojiPick(b, e => react(m, e)); else if (a === 'reply') { CM.reply = m; CM.edit = null; drawRep(); $('#cmText').focus(); }
      else if (a === 'edit') { CM.edit = m; CM.reply = null; const ta = $('#cmText'); ta.value = m.text; ta.focus(); drawRep(); } else if (a === 'del') delMsg(m); }); }); }
function drawRep() { const el = $('#cmRep'); if (!el) return; const r = CM.edit || CM.reply; el.hidden = !r; if (!r) return; el.innerHTML = `<span>${CM.edit ? '✎ EDITING YOUR MESSAGE' : '↩ REPLYING TO @' + esc(r.name || '')}</span><button type="button">✕</button>`; el.querySelector('button').onclick = () => { if (CM.edit) $('#cmText').value = ''; CM.edit = null; CM.reply = null; drawRep(); }; }
async function sendMsg() { const S = SOC(), ta = $('#cmText'); if (!S || !ta) return; const text = ta.value.trim().slice(0, 1000); if (!text) return; const { F, fs } = S.api; const col = F.collection(fs, 'servers', CM.sid, 'ch', CM.cid, 'msgs'); ta.value = ''; ta.oninput && ta.oninput();
  try { if (CM.edit) { const m = CM.edit; CM.edit = null; drawRep(); if (text !== m.text) await F.updateDoc(F.doc(col, m.id), { text, edited: true }); return; }
    const d = { from: S.api.uid(), name: String(S.api.myName() || '').slice(0, 32), text, kind: 'text', at: F.serverTimestamp() };
    if (CM.reply) { d.reply = { id: CM.reply.id, from: CM.reply.from, name: String(CM.reply.name || '').slice(0, 32), text: String(CM.reply.text || '').slice(0, 140) }; CM.reply = null; drawRep(); }
    await F.addDoc(col, d); } catch (e) { S.api.toast('ما انرسلت الرسالة'); ta.value = text; console.warn(e); } }
async function react(m, e) { const S = SOC(), { F, fs } = S.api, me = S.api.uid(), rx = JSON.parse(JSON.stringify(m.rx || {})); const l = rx[e] || []; rx[e] = l.includes(me) ? l.filter(x => x !== me) : l.concat([me]); if (!rx[e].length) delete rx[e];
  try { await F.updateDoc(F.doc(fs, 'servers', CM.sid, 'ch', CM.cid, 'msgs', m.id), { rx }); } catch (er) { S.api.toast('ما قدرنا'); } }
async function delMsg(m) { const S = SOC(), { F, fs } = S.api; if (!confirm('DELETE THIS MESSAGE?')) return; try { await F.deleteDoc(F.doc(fs, 'servers', CM.sid, 'ch', CM.cid, 'msgs', m.id)); } catch (e) { S.api.toast('ما قدرنا'); } }
function emojiPick(el, cb) { $$('.cm-emo').forEach(x => x.remove()); const E = ['👍', '❤️', '😂', '🔥', '😮', '😢', '🎉', '👏', '💯', '🎮', '🏆', '✅', '😎', '🤔', '🙏', '👋'];
  const m = document.createElement('div'); m.className = 'cm-emo'; m.innerHTML = E.map(x => `<button type="button">${x}</button>`).join(''); document.body.appendChild(m);
  const r = el.getBoundingClientRect(); m.style.left = Math.min(innerWidth - 230, r.left) + 'px'; m.style.top = Math.max(8, r.top - m.offsetHeight - 6) + 'px';
  m.querySelectorAll('button').forEach(b => b.onclick = () => { m.remove(); cb(b.textContent); }); setTimeout(() => addEventListener('pointerdown', function h(ev) { if (!m.contains(ev.target)) { m.remove(); removeEventListener('pointerdown', h); } }), 0); }
function cmModal(html) { const w = document.createElement('div'); w.id = 'pgRcpt'; w.innerHTML = `<div class="pg-rc cm-modal">${html}</div>`; document.body.appendChild(w); w.onclick = e => { if (e.target === w) w.remove(); }; return w; }
function serverDialog(sid) { const S = SOC(); if (!S) return; const sv = sid ? CM.servers[sid] : null, { F, fs } = S.api, me = S.api.uid();
  const chs = sv ? JSON.parse(JSON.stringify(sv.channels || [])) : [{ id: 'general', name: 'general', kind: 'text' }, { id: 'voice', name: 'Voice', kind: 'voice' }];
  const cols = ['#3fd46a', '#f2b33d', '#18a8ff', '#e0443a', '#a64dff', '#ff2d95', '#e9edf1'];
  const w = cmModal(`<div class="pg-rch">${svg('globe')}<span><b>${sv ? 'SERVER SETTINGS' : 'CREATE A SERVER'}</b><small>${sv ? 'إعدادات السيرفر' : 'سيرفر جديد بقنوات نصية وصوتية'}</small></span></div>
    <label class="cm-lab">SERVER NAME<input id="svN" maxlength="40" value="${esc(sv ? sv.name : '')}" placeholder="MY SERVER"></label><label class="cm-lab">DESCRIPTION<input id="svD" maxlength="200" value="${esc(sv ? sv.desc || '' : '')}"></label>
    <div class="cm-lab">COLOR<div class="cm-cols">${cols.map(c => `<button type="button" data-col="${c}" style="--c:${c}" class="${(sv ? sv.color : cols[0]) === c ? 'on' : ''}"></button>`).join('')}</div></div>
    <label class="cm-chk"><input type="checkbox" id="svP" ${sv && sv.public ? 'checked' : ''}> PUBLIC: SHOWN IN DISCOVER, ANYONE CAN JOIN</label>
    <div class="cm-lab">CHANNELS<div id="svCh"></div><div class="cm-addch"><input id="svCn" maxlength="20" placeholder="NEW CHANNEL"><button type="button" class="pg-btnd" data-addc="text">${svg('hash')}TEXT</button><button type="button" class="pg-btnd" data-addc="voice">${svg('speaker')}VOICE</button></div></div>
    <div class="pg-rcb">${sv ? `<button type="button" class="pg-btnd cm-red" data-del>${svg('trash')}DELETE SERVER</button><span style="flex:1"></span>` : ''}<button type="button" class="pg-btnd" data-x>CANCEL</button><button type="button" class="pg-btnw" data-ok>${sv ? 'SAVE' : 'CREATE'}</button></div>`);
  let color = sv ? sv.color : cols[0];
  const drawCh = () => { w.querySelector('#svCh').innerHTML = chs.map((c, i) => `<div class="cm-chr">${svg(c.kind === 'voice' ? 'speaker' : 'hash')}<span>${esc(c.name)}</span><button type="button" data-rmc="${i}">✕</button></div>`).join(''); w.querySelectorAll('[data-rmc]').forEach(b => b.onclick = () => { if (chs.length > 1) { chs.splice(+b.dataset.rmc, 1); drawCh(); } }); };
  drawCh(); w.querySelectorAll('[data-col]').forEach(b => b.onclick = () => { color = b.dataset.col; w.querySelectorAll('[data-col]').forEach(x => x.classList.toggle('on', x === b)); });
  w.querySelectorAll('[data-addc]').forEach(b => b.onclick = () => { const n = w.querySelector('#svCn').value.trim().slice(0, 20); if (!n || chs.length >= 50) return; let id = n.toLowerCase().replace(/[^a-z0-9\u0600-\u06ff]+/g, '-').replace(/^-|-$/g, '').slice(0, 16) || 'ch'; while (chs.find(c => c.id === id)) id += Math.floor(Math.random() * 10); chs.push({ id, name: n, kind: b.dataset.addc }); w.querySelector('#svCn').value = ''; drawCh(); });
  w.querySelector('[data-x]').onclick = () => w.remove();
  const del = w.querySelector('[data-del]'); if (del) del.onclick = async () => { if (!confirm('DELETE ' + sv.name + ' FOR EVERYONE?')) return; try { await F.deleteDoc(F.doc(fs, 'servers', sid)); w.remove(); CM.sid = ''; render(); } catch (e) { S.api.toast('ما قدرنا'); } };
  w.querySelector('[data-ok]').onclick = async () => { const name = w.querySelector('#svN').value.trim(); if (name.length < 2) return S.api.toast('اكتب اسم السيرفر'); const desc = w.querySelector('#svD').value.trim(), pub = w.querySelector('#svP').checked;
    try { if (sv) await F.updateDoc(F.doc(fs, 'servers', sid), { name, desc, color, public: pub, channels: chs });
      else { const ref = F.doc(F.collection(fs, 'servers')); await F.setDoc(ref, { name, desc, owner: me, members: [me], names: { [me]: String(S.api.myName() || '').slice(0, 32) }, color, public: pub, channels: chs, at: F.serverTimestamp() }); CM.sid = ref.id; LS.set('pg-sid', CM.sid); CM.cid = ''; }
      w.remove(); if (viewOf() !== 'servers') location.hash = 'pg-servers'; else render(); } catch (e) { S.api.toast('ما قدرنا نحفظ السيرفر'); console.warn(e); } };
}
async function inviteDialog(sid) { const S = SOC(), { F, fs } = S.api; const code = Array.from(crypto.getRandomValues(new Uint8Array(8)), b => 'abcdefghjkmnpqrstuvwxyz23456789'[b % 31]).join('');
  try { await F.setDoc(F.doc(fs, 'invites', code), { sid, by: S.api.uid(), at: F.serverTimestamp() }); } catch (e) { S.api.toast('ما قدرنا نسوي دعوة'); return; }
  const w = cmModal(`<div class="pg-rch">${svg('link')}<span><b>INVITE PEOPLE</b><small>أرسل الكود لأصحابك: يدخلون فيه من «JOIN WITH AN INVITE»</small></span></div><div class="cm-code"><b>${code.toUpperCase()}</b><button type="button" class="pg-btnw" data-cp>COPY</button></div><div class="pg-rcb"><button type="button" class="pg-btnd" data-x>DONE</button></div>`);
  w.querySelector('[data-cp]').onclick = e => { try { navigator.clipboard.writeText(code.toUpperCase()); e.currentTarget.textContent = 'COPIED'; } catch (er) {} }; w.querySelector('[data-x]').onclick = () => w.remove(); }
function joinDialog(pre) { const S = SOC(); const w = cmModal(`<div class="pg-rch">${svg('link')}<span><b>JOIN A SERVER</b><small>اكتب كود الدعوة</small></span></div><label class="cm-lab">INVITE CODE<input id="jc" maxlength="12" value="${esc(pre || '')}" placeholder="ABCD2345"></label><div class="pg-rcb"><button type="button" class="pg-btnd" data-x>CANCEL</button><button type="button" class="pg-btnw" data-ok>JOIN</button></div>`);
  w.querySelector('[data-x]').onclick = () => w.remove(); w.querySelector('[data-ok]').onclick = async () => { const code = w.querySelector('#jc').value.trim().toLowerCase(); if (code.length < 6) return; const { F, fs } = S.api;
    try { const iv = await F.getDoc(F.doc(fs, 'invites', code)); if (!iv.exists()) return S.api.toast('الكود غلط أو انتهى'); const sid = iv.data().sid; await joinServer(sid, code); w.remove(); } catch (e) { S.api.toast('ما قدرنا ندخل'); console.warn(e); } }; }
async function joinServer(sid, via) { const S = SOC(), { F, fs } = S.api, me = S.api.uid(); const d = await F.getDoc(F.doc(fs, 'servers', sid)); if (!d.exists()) return S.api.toast('السيرفر انحذف'); const sv = d.data();
  if (!(sv.members || []).includes(me)) { const up = { members: (sv.members || []).concat([me]), names: { ...(sv.names || {}), [me]: String(S.api.myName() || '').slice(0, 32) } }; if (via) up.via = via; await F.updateDoc(F.doc(fs, 'servers', sid), up); }
  CM.sid = sid; LS.set('pg-sid', sid); CM.cid = ''; location.hash = 'pg-servers'; render(); }
// ---- voice & calls
function renderVoice(el) { const S = SOC(); if (!S || !signedIn()) { el.innerHTML = cmHead('VOICE & CALLS', 'PREMIUM COMMUNITY') + `<p class="pg-empty">${S ? 'SIGN IN TO CALL.' : 'LOADING…'}</p>`; return; }
  const R = S.api.RTC, inc = Object.entries(R.incoming || {}), live = R.groupCalls ? Object.entries(R.groupCalls()) : [], fr = Object.entries(S.friends).filter(([, f]) => f.status === 'ok');
  el.innerHTML = cmHead('VOICE & CALLS', 'PREMIUM COMMUNITY') + cmChips('voice') + `<div class="cm-grid v"><div class="cm-left">${callPanel(true)}</div><div class="cm-right">
    ${inc.length ? `<div class="pg-sub">INCOMING</div>${inc.map(([id, c]) => `<div class="cm-rq">${S.api.av((c.names || {})[c.host] || '?')}<b>${esc((c.names || {})[c.host] || '')}</b><button type="button" class="pg-btnw" data-ans="${esc(id)}">${svg('phone')}ANSWER</button><button type="button" class="pg-btnd cm-red" data-dec="${esc(id)}">DECLINE</button></div>`).join('')}` : ''}
    <div class="pg-sub">LIVE ROOMS</div>${live.map(([g, c]) => `<div class="cm-rq">${svg('speaker')}<b>${esc(roomName(c.data))}</b><small>${(c.data.in || []).length} IN</small><button type="button" class="pg-btnd" data-join="${esc(c.id)}">JOIN</button></div>`).join('') || '<p class="pg-empty">NO LIVE ROOMS.</p>'}
    <div class="pg-sub">CALL A FRIEND</div><div class="cm-quick">${fr.map(([id, f]) => `<button type="button" class="cm-qf" data-call="${esc(id)}">${S.api.av(f.username)}<span>${esc(fname(id, f))}</span><i class="${online(id) ? 'on' : ''}"></i></button>`).join('') || '<p class="pg-empty">NO FRIENDS YET.</p>'}</div>
    <div class="pg-sub">DEVICES</div><button type="button" class="pg-btnd" data-dev>${svg('mic')}MICROPHONE & SPEAKERS</button></div></div>`;
  cmChipWire(el); callWire(el);
  el.querySelectorAll('[data-ans]').forEach(b => b.onclick = () => R.join(b.dataset.ans)); el.querySelectorAll('[data-dec]').forEach(b => b.onclick = () => R.decline(b.dataset.dec));
  el.querySelectorAll('[data-call]').forEach(b => b.onclick = () => S.api.friendAct(b.dataset.call, 'call')); el.querySelector('[data-dev]').onclick = () => S.api.voiceAct('dev'); }
// ---- discover
function renderDiscover(el) { const S = SOC(); if (!S || !signedIn()) { el.innerHTML = cmHead('DISCOVER', 'PUBLIC SERVERS') + `<p class="pg-empty">${S ? 'SIGN IN TO DISCOVER SERVERS.' : 'LOADING…'}</p>`; return; }
  const q = CM.q.trim().toLowerCase(), l = CM.pub.filter(s => !q || (s.name || '').toLowerCase().includes(q) || (s.desc || '').toLowerCase().includes(q));
  el.innerHTML = cmHead('DISCOVER', 'PUBLIC SERVERS') + cmChips('servers') + `<div class="cm-disc">${l.map(s => `<div class="cm-dc" style="--c:${esc(s.color || '#3fd46a')}"><div class="cm-dct">${svIcon(s)}<span><b>${esc(s.name)}</b><small>${(s.members || []).length} MEMBERS</small></span></div><p>${esc(s.desc || '')}</p>${CM.servers[s.id] ? `<button type="button" class="pg-btnd" data-open="${esc(s.id)}">OPEN</button>` : `<button type="button" class="pg-btnw" data-jn="${esc(s.id)}">${svg('plus')}JOIN SERVER</button>`}</div>`).join('') || '<p class="pg-empty">NO PUBLIC SERVERS YET. MAKE YOURS PUBLIC FROM ITS SETTINGS.</p>'}</div>`;
  cmChipWire(el); el.querySelectorAll('[data-jn]').forEach(b => b.onclick = () => joinServer(b.dataset.jn).catch(e => { S.api.toast('ما قدرنا ندخل'); console.warn(e); }));
  el.querySelectorAll('[data-open]').forEach(b => b.onclick = () => { CM.sid = b.dataset.open; LS.set('pg-sid', CM.sid); CM.cid = ''; location.hash = 'pg-servers'; }); cmPublic(); }
// ---- community settings
function renderCommSet(el) { const S = SOC(), ring = LS.get('pg-ring', true), dn = 'Notification' in window ? Notification.permission : 'denied';
  const row = (l, ctl, sub = '') => `<div class="pg-row"><div><span>${l}</span>${sub ? `<small>${sub}</small>` : ''}</div><div>${ctl}</div></div>`;
  el.innerHTML = cmHead('COMMUNITY SETTINGS', 'VOICE, CALLS & NOTIFICATIONS') + `<div class="pg-panel cm-set">
    <div class="pg-grp">VOICE</div>${row('MICROPHONE & SPEAKERS', `<button type="button" class="pg-btnd" data-dev>${svg('mic')}CHOOSE DEVICES</button>`, 'Noise suppression and the input level are in there too')}${row('MUTE SHORTCUT', '<span class="pg-sel">CTRL + SHIFT + M</span>')}
    <div class="pg-grp">CALLS</div>${row('RINGTONE', `<button type="button" class="pg-tg${ring ? ' on' : ''}" data-ring><i></i>${ring ? 'ON' : 'OFF'}</button>`, 'The sound when a friend calls')}
    <div class="pg-grp">NOTIFICATIONS</div>${row('DESKTOP NOTIFICATIONS', dn === 'granted' ? '<span class="pg-pill g"><i></i>ON</span>' : `<button type="button" class="pg-btnd" data-notif>TURN ON</button>`, 'Messages and calls while the app is in the background')}</div>`;
  const dv = el.querySelector('[data-dev]'); if (dv) dv.onclick = () => S && S.api.voiceAct('dev');
  el.querySelector('[data-ring]').onclick = () => { LS.set('pg-ring', !ring); render(); };
  const nb = el.querySelector('[data-notif]'); if (nb) nb.onclick = () => Notification.requestPermission().then(() => render()); }

/* ------------------------------------------------------------------ the store's ad ------------------------------------------------------------------ */
// the first thing in the store: our games, one after another (by itself, or with the arrows and dots), two rows tall
let HI = 0, heroT = 0;
function heroGames() { return games().filter(g => g.id); }
function heroDraw() {
  const el = $('#pgHero'); if (!el) return; const gs = heroGames(); if (!gs.length) return; HI = (HI + gs.length) % gs.length; const g = gs[HI];
  const st = isApp ? stateOf(g.id) : 'web', price = priceText(g.card), free = price === 'FREE';
  const img = coverOf(g.id) || ''; const art = img ? PIC(img, 'pg-hart') : artOf(g.card).replace('class="pg-art"', 'class="pg-hart"');
  el.innerHTML = `${art}<div class="pg-hshade"></div>
    <div class="pg-hdev"><img src="img/brand/studio-icon.png" alt=""><span><b>DEVELOPER: PREMIUM STUDIO</b> // OPERATIONAL FEATURE</span></div>
    <span class="pg-pill ${st === 'update' ? 'a' : 'g'} big pg-hstate"><i></i>${st === 'inst' ? 'INSTALLED • READY TO PLAY' : st === 'update' ? 'UPDATE AVAILABLE' : free ? 'FREE • DEPLOY NOW' : 'AVAILABLE NOW'}</span>
    <div class="pg-hbody"><h2>${esc(g.name.toUpperCase())}</h2><p class="pg-hsub">${esc(g.sub)} // ${free ? 'FREE TO PLAY' : esc(price)}</p>
      <div class="pg-hacts"><button type="button" class="pg-btnw" data-h="go">${svg('play')}${st === 'inst' || st === 'update' ? 'PLAY GAME' : free ? 'PLAY FOR FREE' : 'BUY NOW'}</button><a class="pg-btnd" href="#${esc(g.id)}">${svg('settings')}VIEW DETAILS</a></div></div>
    <div class="pg-hnav">${gs.map((x, i) => `<button type="button" class="pg-hdot${i === HI ? ' on' : ''}" data-i="${i}" aria-label="${esc(x.name)}"></button>`).join('')}<button type="button" class="pg-harr" data-d="-1">◀</button><button type="button" class="pg-harr" data-d="1">▶</button></div>`;
  el.querySelector('[data-h="go"]').onclick = () => { if (isApp && (st === 'inst' || st === 'update')) libPlay({ id: g.id }); else location.hash = g.id; };
  el.querySelectorAll('[data-i]').forEach(b => b.onclick = () => { HI = +b.dataset.i; heroDraw(); heroTimer(); });
  el.querySelectorAll('[data-d]').forEach(b => b.onclick = () => { HI += +b.dataset.d; heroDraw(); heroTimer(); });
  el.classList.remove('pg-hin'); void el.offsetWidth; el.classList.add('pg-hin'); setTimeout(langApply, 0);
}
function heroTimer() { clearInterval(heroT); heroT = setInterval(() => { if (viewOf() === 'store' && !document.hidden && !$('#pgHero:hover')) { HI++; heroDraw(); } }, 8000); }
function heroStart() { let n = 0; const t = setInterval(() => { if (heroGames().length || ++n > 40) { clearInterval(t); heroDraw(); heroTimer(); fitStore(); } }, 250); }

/* ------------------------------------------------------------------ a game's page ------------------------------------------------------------------ */
// the store's game page in the design: back to the store and where you are, the banner with the studio and its state, about the
// game, its features as tags, the requirements in two columns; on the right the editions (price, get / play), the wishlist, its specs
function decorateGame() {
  const gv = $('#gameView'); if (!gv || gv.hidden || !gv.querySelector('.banner') || gv.querySelector('.pg-crumb')) return;
  const id = viewOf(), rawName = ((gv.querySelector('.gtitle') || {}).textContent || '').trim(), pe = /Premium Engine/i.test(rawName), name = pubName(rawName), st = isApp ? stateOf(id) : 'web', inst = instOf(id), lat = LATEST[id] || {};
  // the engine is said in the game's details only: not in its name, not in its description
  if (pe) { const gt = gv.querySelector('.gtitle'); if (gt) gt.textContent = name;
    gv.querySelectorAll('.ed .n').forEach(n => { if (/Premium Engine/i.test(n.textContent)) n.textContent = pubName(n.textContent); });
    gv.querySelectorAll('.banner .muted, .about p').forEach(p => { p.textContent = p.textContent.replace(/\s*مبني من جديد على محركنا\s*Premium Engine(\s*\d+)?/g, ' بنسخة جديدة كليًا').replace(/[،,]?\s*شغّال على محرك\s*Premium Engine(\s*\d+)?/g, '').replace(/\s*(على|في)?\s*محرك(نا)?\s*Premium Engine(\s*\d+)?/g, '').replace(/Premium Engine(\s*\d+)?/g, '').replace(/\s+([.،])/g, '$1'); });
    gv.querySelectorAll('ul.feat li').forEach(li => { if (/Premium Engine/i.test(li.textContent)) li.remove(); });
    gv.querySelectorAll('dl.specs dd').forEach(dd => { if (/Premium Engine/i.test(dd.textContent)) dd.textContent = dd.textContent.split('·').map(x => x.trim()).filter(x => x && !/Premium Engine/i.test(x)).join(' · '); }); }
  const crumb = document.createElement('div'); crumb.className = 'pg-crumb';
  crumb.innerHTML = `<a class="pg-btnd" href="#store">← BACK TO STORE</a><span class="pg-cpath">STORE <i>//</i> GAMES <i>//</i> <b>${esc(name.toUpperCase())}</b></span><span class="pg-cid">GAME ID: #${esc(id.toUpperCase())}</span>`;
  gv.prepend(crumb);
  const ban = gv.querySelector('.banner');
  { const pics = picsOf(id), tag = ((ban.querySelector('.muted') || {}).textContent || '').trim(), G = galHTML(pics, name, tag); ban.insertAdjacentHTML('afterend', G.main + G.cap + G.strip); gv.classList.add('pg-gpage'); galWire(gv, pics); }
  const free = [...gv.querySelectorAll('.eds .ed .price')].some(p => /مجان|free/i.test(p.textContent));
  gv.querySelectorAll('.eds .ed .price').forEach(p => { if (/مجان/.test(p.textContent)) p.textContent = 'FREE'; });
  const stTxt = st === 'inst' ? 'INSTALLED • READY TO PLAY' : st === 'update' ? 'UPDATE AVAILABLE' : free ? 'PLAY READY • FREE TO PLAY' : 'AVAILABLE';
  ban.insertAdjacentHTML('beforeend', `<div class="pg-gstudio"><img src="img/brand/studio-icon.png" alt=""><span><b>PREMIUM STUDIO</b><small>DEVELOPER: PREMIUM STUDIO // OP_01</small></span></div><span class="pg-pill ${st === 'update' ? 'a' : 'g'} big pg-gstate"><i></i>${stTxt}</span>`);
  const about = gv.querySelector('.about'), aside = gv.querySelector('.eds');
  const EN = { 'النظام': 'OS', 'المعالج': 'CPU', 'الذاكرة': 'MEMORY', 'كرت الشاشة': 'GPU', 'المساحة': 'STORAGE', 'الحد الأدنى': 'MINIMUM SPECIFICATIONS', 'المستحسن': 'RECOMMENDED SPECIFICATIONS',
    'المطوّر': 'DEVELOPER', 'المطور': 'DEVELOPER', 'المنصة': 'PLATFORM', 'النوع': 'GENRE', 'آخر إصدار': 'LATEST VERSION', 'الناشر': 'PUBLISHER', 'تاريخ الإصدار': 'RELEASE DATE', 'التصنيف': 'RATING' };
  gv.querySelectorAll('dl.specs dt').forEach(dt => { const k = dt.textContent.trim(); if (EN[k]) dt.textContent = EN[k]; });
  if (about) { const d = about.firstElementChild; if (d && !d.querySelector('.sec-h')) d.insertAdjacentHTML('afterbegin', '<div class="sec-h pg-gh"><small>ABOUT THE GAME</small></div>'); }
  if (aside) { aside.insertAdjacentHTML('afterbegin', '<div class="pg-deph">PURCHASE & PLAY</div>');
    const sp = about && about.querySelector(':scope > dl.specs:not(.req)');
    const panel = document.createElement('div'); panel.className = 'pg-gspecs'; panel.innerHTML = '<h3>GAME INFORMATION</h3>';
    if (sp) panel.appendChild(sp);
    const extra = document.createElement('dl'); extra.className = 'specs pg-xspecs';
    const add = (k, v) => { if (v) extra.insertAdjacentHTML('beforeend', `<dt>${k}</dt><dd>${esc(v)}</dd>`); };
    add('PUBLISHER', 'PREMIUM GEMS'); if (pe) add('ENGINE', 'PREMIUM ENGINE 1'); if (isApp) { add('FILE SIZE', mbOrGb(inst ? inst.size : lat.size)); add('CURRENT VERSION', (inst && inst.version || lat.version || '') + (st === 'inst' ? ' // STABLE' : '')); if (inst) add('PLAY TIME', hrs(inst.playMs)); }
    panel.appendChild(extra); const right = document.createElement('div'); right.className = 'pg-gright'; aside.before(right); right.append(aside, panel);
    buyButtons(gv, id, name); cartButtons(gv, id, name);
    if (isApp && inst) { const b = document.createElement('button'); b.type = 'button'; b.className = 'pg-btnw big pg-gplay'; b.innerHTML = svg('play') + (st === 'update' ? 'UPDATE & PLAY' : 'PLAY GAME'); b.onclick = () => libPlay({ id }); aside.querySelector('.pg-deph').after(b); }
  }
}

// Buying: a free game is bought too (for 0), like the paid ones — "Buy", then a thank-you with the game and the 0 it cost.
// A guest is asked to sign in first. The store itself records the purchase; this shows it.
const ADD_RX = /أضف|للمكتبة|احصل|get|add to library/i;
function buyButtons(gv, id, name) {
  gv.querySelectorAll('.eds .ed').forEach(ed => {
    const btn = ed.querySelector('.btn[data-ed]'), price = ((ed.querySelector('.price') || {}).textContent || '').trim(); if (!btn || btn.dataset.pgb) return;
    const free = /^(FREE|مجاني)$/i.test(price) || /^\$?0(\.0+)?$/.test(price);
    if (free && ADD_RX.test(btn.textContent)) { btn.dataset.orig = btn.textContent; btn.textContent = 'شراء'; btn.classList.add('buy'); }
    btn.dataset.pgb = '1';
    btn.addEventListener('click', e => {
      if (!signedIn()) { e.preventDefault(); e.stopImmediatePropagation(); const si = $('#signIn'); if (si) si.click(); return; }
      // the receipt comes from the store itself once the purchase is really saved (the pg-bought event below), never by guessing from the page
    }, true);
  });
}
function bannerArt(gv) { if (coverOf(viewOf())) return coverOf(viewOf()); const cv = gv.querySelector('.banner canvas'); if (cv) { try { return cv.toDataURL('image/jpeg', .9); } catch (e) {} } const im = gv.querySelector('.banner img:not([src*="brand/"])'); return im ? im.src : ''; }
// a purchase the store saved (app.js): its receipt, with what it really cost and whether it waits for the payment
addEventListener('pg-bought', ev => { const d = ev.detail || {}; if (d.quiet) return; const gv = $('#gameView');
  const name = ((gv && gv.querySelector('.banner h1, h1')) || {}).textContent || (typeof gameName === 'function' ? gameName(d.game) : d.game);
  receipt({ id: d.game, name: String(name || d.game).trim(), edName: d.edName || d.edition, art: gv ? bannerArt(gv) : coverOf(d.game), price: +d.price || 0, pending: d.status === 'pending' }); });
function receipt(o) {
  const old = $('#pgRcpt'); if (old) old.remove();
  const d = new Date(), w = document.createElement('div'); w.id = 'pgRcpt';
  w.innerHTML = `<div class="pg-rc"><div class="pg-rch">${svg('check')}<span><b>${o.pending ? 'ORDER RECEIVED' : 'THANK YOU FOR YOUR PURCHASE'}</b><small>${o.pending ? 'وصل طلبك' : 'شكراً على الشراء'}</small></span></div>
    <div class="pg-rcart">${o.art ? `<img src="${o.art}" alt="">` : ''}<b>${esc(o.name.toUpperCase())}</b></div>
    <div class="pg-rcl"><span>${esc(o.edName)}</span><b>$${(o.price || 0).toFixed(2)}</b></div><div class="pg-rcl t"><span>TOTAL / المبلغ</span><b>$${(o.price || 0).toFixed(2)}</b></div>
    <div class="pg-rcm">${d.toLocaleDateString('en-GB', { day: '2-digit', month: 'short', year: 'numeric' }).toUpperCase()} • ${esc(($('#meName') || {}).textContent || '')} • ${o.pending ? 'بانتظار تأكيد الدفع: تقدر تلعب أول ما يتأكد' : 'ADDED TO YOUR LIBRARY'}</div>
    <div class="pg-rcb"><button type="button" class="pg-btnd" data-x>CLOSE</button><button type="button" class="pg-btnw" data-lib>${svg('library')}GO TO LIBRARY</button></div></div>`;
  document.body.appendChild(w); setTimeout(langApply, 0);
  const close = () => w.remove(); w.querySelector('[data-x]').onclick = close; w.onclick = e => { if (e.target === w) close(); };
  w.querySelector('[data-lib]').onclick = () => { close(); LIBSEL = o.id; LS.set('pg-libsel', o.id); location.hash = 'library'; setTimeout(loadInstalled, 800); };
}

/* ------------------------------------------------------------------ the cart ------------------------------------------------------------------ */
// like Steam: put games (an edition each) in the cart from their page, see them all in the cart with the total, then check out —
// each one goes through the store's own purchase, one after another, and leaves the cart once it's yours
const BUY_RX = /شراء|اشتر|buy|احصل|أضف|get|add to library/i;
const cartGet = () => { const l = LS.get('pg-cart', []); return Array.isArray(l) ? l.filter(x => x && x.id && x.ed) : []; };
const cartSet = l => { LS.set('pg-cart', l); cartBadge(); };
const inCart = (id, ed) => cartGet().some(x => x.id === id && x.ed === ed);
const priceNum = t => { const m = String(t || '').replace(/,/g, '').match(/(\d+(?:\.\d+)?)/); return /free|مجان/i.test(t || '') || !m ? 0 : +m[1]; };
const money = n => '$' + n.toFixed(2);
function cartBadge() { const n = cartGet().length; $$('.pg-cartn').forEach(b => { b.hidden = !n; b.textContent = n; }); }
function cartPrune() { if (!OWNED) return; const l = cartGet(), k = l.filter(x => !(OWNED[x.id] || []).includes(x.ed)); if (k.length !== l.length) cartSet(k); }
function cartButtons(gv, id, name) {
  gv.querySelectorAll('.eds .ed').forEach(ed => {
    const btn = ed.querySelector('.btn[data-ed]'); if (!btn || ed.querySelector('.pg-addcart')) return;
    const txt = btn.dataset.orig || btn.textContent; if (btn.disabled || !BUY_RX.test(txt) && btn.textContent.trim() !== 'شراء') return;
    const edn = btn.dataset.ed, b = document.createElement('button'); b.type = 'button'; b.className = 'pg-btnd pg-addcart';
    const draw = () => { const on = inCart(id, edn); b.classList.toggle('on', on); b.innerHTML = svg(on ? 'check' : 'cart') + (on ? 'IN CART' : 'ADD TO CART'); langApply(); };
    b.onclick = () => { const l = cartGet(); const i = l.findIndex(x => x.id === id && x.ed === edn);
      if (i >= 0) { location.hash = 'pg-cart'; return; }
      const price = ((ed.querySelector('.price') || {}).textContent || '').trim();
      l.push({ id, ed: edn, name, edName: ((ed.querySelector('.n') || {}).textContent || '').trim(), price: /مجان/.test(price) ? 'FREE' : price, at: Date.now() }); cartSet(l); draw(); };
    btn.after(b); draw(); });
}
let CHECKOUT = null;   // the purchases still to go through
function checkoutNext() {
  const q = CHECKOUT; if (!q) return; const it = q.shift();
  if (!it) { CHECKOUT = null; location.hash = 'pg-cart'; return; }
  if (viewOf() !== it.id) location.hash = it.id;
  const t0 = Date.now(); let clicked = false;
  const tick = setInterval(() => {
    if (CHECKOUT !== q) { clearInterval(tick); return; }
    const btn = $(`#gameView .ed .btn[data-ed="${it.ed}"]`);
    if (!clicked) { if (btn && viewOf() === it.id) { clicked = true; btn.click(); } else if (Date.now() - t0 > 15000) { clearInterval(tick); checkoutNext(); } return; }
    const txt = btn ? (btn.dataset.orig || btn.textContent) : '', bought = !btn || btn.disabled || (!BUY_RX.test(txt) && txt.trim() !== 'شراء');
    if (bought) { clearInterval(tick); cartSet(cartGet().filter(x => !(x.id === it.id && x.ed === it.ed))); setTimeout(() => { const r = $('#pgRcpt'); if (!r) return checkoutNext(); const w = setInterval(() => { if (!$('#pgRcpt')) { clearInterval(w); checkoutNext(); } }, 300); }, 900); return; }
    if (viewOf() !== it.id || Date.now() - t0 > 300000) { clearInterval(tick); CHECKOUT = null; }   // left the purchase: the rest wait in the cart
  }, 400); }
function renderCart(el) {
  cartPrune(); const l = cartGet(), cards = Object.fromEntries(games().map(g => [g.id, g]));
  const total = l.reduce((a, x) => a + priceNum(x.price), 0);
  el.innerHTML = head('MY CART', 'GAMES READY FOR PURCHASE', `<a class="pg-btnd" href="#store">← CONTINUE SHOPPING</a>`) + `<div class="pg-cart">
    <div class="pg-panel pg-cartl"><h3>CART ITEMS <i>// ${l.length} ${l.length === 1 ? 'ITEM' : 'ITEMS'}</i></h3>${l.length ? l.map((x, i) => `<div class="pg-ci">
      <a class="pg-cith" href="#${esc(x.id)}">${cards[x.id] ? artOf(cards[x.id].card) : PH}</a><span class="pg-cit"><b>${esc((x.name || x.id).toUpperCase())}</b><small>${esc(x.edName || '')}</small></span>
      <span class="pg-cip">${priceNum(x.price) ? esc(x.price) : 'FREE'}</span><button type="button" class="pg-cirm" data-rm="${i}" title="REMOVE">${svg('x')}</button></div>`).join('')
      : `<div class="pg-cempty">${svg('cart')}<b>YOUR CART IS EMPTY</b><small>ADD GAMES FROM THEIR STORE PAGE.</small><a class="pg-btnw" href="#store">${svg('store')}BROWSE THE STORE</a></div>`}</div>
    <div class="pg-panel pg-cartsum"><h3>ORDER SUMMARY</h3><dl><dt>ITEMS</dt><dd>${l.length}</dd><dt>SUBTOTAL</dt><dd>${money(total)}</dd></dl><div class="pg-ctot"><span>TOTAL</span><b>${money(total)}</b></div>
      <button type="button" class="pg-btnw big" id="pgCo"${l.length ? '' : ' disabled'}>${svg('check')}CHECKOUT</button>${l.length ? '<button type="button" class="pg-btnd" id="pgClr">CLEAR CART</button>' : ''}<small class="pg-cnote">EACH GAME GOES THROUGH THE STORE'S PURCHASE, ONE AFTER ANOTHER. DISCOUNT CODES ARE ENTERED THERE.</small></div></div>`;
  el.querySelectorAll('[data-rm]').forEach(b => b.onclick = () => { const k = cartGet(); k.splice(+b.dataset.rm, 1); cartSet(k); render(); });
  const clr = el.querySelector('#pgClr'); if (clr) clr.onclick = () => { cartSet([]); render(); };
  el.querySelector('#pgCo').onclick = () => { if (!signedIn()) { const si = $('#signIn'); if (si) si.click(); return; } CHECKOUT = cartGet().slice(); checkoutNext(); };
}

/* ------------------------------------------------------------------ a coming game's page ------------------------------------------------------------------ */
// a game's pictures, like Steam: the big picture, and the gallery under it (click one, or the arrows); every picture sits on
// the camera frame, so a picture that's late (or missing) shows the frame, never a hole
const GEN_EN = { action: 'ACTION', horror: 'HORROR', racing: 'RACING', rpg: 'RPG', strategy: 'STRATEGY', sim: 'SIMULATION', puzzle: 'PUZZLE', scifi: 'SCI-FI', sports: 'SPORTS', survival: 'SURVIVAL' };
const GEN_ABOUT = { action: 'مهمات سريعة ومعارك مكثفة في عالم مفتوح، مع أسلحة وقدرات تتطور معك.', horror: 'رعب نفسي في أماكن مهجورة، كل صوت له معنى وكل زاوية فيها سر.',
  racing: 'سباقات سريعة على حلبات وطرق مفتوحة، وتعديل كامل لسيارتك.', rpg: 'رحلة طويلة بقصة وشخصيات، واختيارات تغيّر العالم من حولك.',
  strategy: 'خطّط، ابنِ، وقُد جيشك؛ كل قرار له ثمن.', sim: 'ابنِ وأدِر عالمك بالتفاصيل، بإيقاعك أنت.', puzzle: 'ألغاز ذكية تتصاعد صعوبتها، وكل حل يفتح سرًّا جديدًا.',
  scifi: 'مستقبل بعيد بين الكواكب، تقنيات غريبة وحضارات منسية.', sports: 'مباريات حماسية وبطولات أونلاين أسبوعية مع أصحابك.', survival: 'اجمع، ابنِ، وعِش يومًا آخر في عالم ما يرحم.' };
function galHTML(pics, title, tag) {
  const thumbs = (pics.length ? pics : [0, 0, 0, 0]).map((src, i) => `<button type="button" class="pg-gth${i === 0 ? ' on' : ''}" data-i="${i}">${PIC(src || '', 'pg-gthi', true)}</button>`).join('');
  return { main: `<div class="pg-gmain">${PIC(pics[0] || '', 'pg-gmi')}</div>`,
    cap: `<div class="pg-gcap">${PIC(pics[0] || '', 'pg-gci')}<div class="pg-gcsh"></div><div class="pg-gct"><b>${esc(title.toUpperCase())}</b>${tag ? `<small>${esc(tag)}</small>` : ''}</div></div>`,
    strip: `<div class="pg-gal"><div class="pg-ssec">FIELD RECON // MEDIA GALLERY</div><div class="pg-gstrip"><button type="button" class="pg-garr" data-d="-1"${pics.length > 1 ? '' : ' disabled'}><svg viewBox="0 0 24 24" width="18" height="18" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"><path d="M15 5l-7 7 7 7"/></svg></button><div class="pg-gview"><div class="pg-grow">${thumbs}</div></div><button type="button" class="pg-garr r" data-d="1"${pics.length > 1 ? '' : ' disabled'}><svg viewBox="0 0 24 24" width="18" height="18" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"><path d="M15 5l-7 7 7 7"/></svg></button></div></div>` }; }
function galWire(root, pics) {
  const main = root.querySelector('.pg-gmain'), row = root.querySelector('.pg-grow'), view = root.querySelector('.pg-gview'); if (!main || !row || !pics.length) return; let cur = 0;
  const show = i => { i = (i + pics.length) % pics.length; if (i === cur) return; cur = i;
    row.querySelectorAll('.pg-gth').forEach(t => t.classList.toggle('on', +t.dataset.i === i));
    const im = document.createElement('img'); im.className = 'pg-gmi pg-gfade'; im.alt = ''; im.decoding = 'async'; im.onerror = () => im.remove();
    im.onload = () => { requestAnimationFrame(() => im.classList.add('in')); setTimeout(() => main.querySelectorAll('.pg-gmi').forEach(x => { if (x !== im) x.remove(); }), 520); }; im.src = pics[i]; main.appendChild(im);
    const th = row.children[i]; if (th && view) { const vw = view.clientWidth, x = th.offsetLeft, w = th.offsetWidth, cx = -parseFloat(row.dataset.x || 0);
      let nx = cx; if (x < cx) nx = x; else if (x + w > cx + vw) nx = x + w - vw; nx = Math.max(0, Math.min(row.scrollWidth - vw, nx)); row.dataset.x = -nx; row.style.transform = `translateX(${-nx}px)`; } };
  row.querySelectorAll('.pg-gth').forEach(t => t.onclick = () => show(+t.dataset.i));
  root.querySelectorAll('.pg-garr').forEach(b => b.onclick = () => show(cur + +b.dataset.d)); }

/* ------------------------------------------------------------------ a coming game's page ------------------------------------------------------------------ */
function renderSoon(el, sid) {
  const g = SOON_BY[sid]; if (!g) { location.hash = 'store'; return; }
  const wl = LS.get('pg-wish-soon', []), on = wl.includes(sid), when = qtr(g.when || ''), pics = picsOf(sid), G = galHTML(pics, g.title, g.tagline);
  el.innerHTML = `<div class="pg-sg pg-gpage"><div class="pg-crumb"><a class="pg-btnd" href="#store">← BACK TO STORE</a><span class="pg-cpath">STORE <i>//</i> GAMES <i>//</i> <b>${esc(g.title.toUpperCase())}</b></span><span class="pg-cid">GAME ID: #${esc(sid.toUpperCase())}</span></div>
    ${G.main}${G.cap}<div class="pg-gleft">${G.strip}
    <div class="pg-sabout"><div class="pg-ssec">ABOUT THE GAME</div><p>${esc(g.tagline || '')}. ${esc(when)}.</p><p>${esc(GEN_ABOUT[g.genre] || '')}</p><div class="pg-stags"><span>${esc(GEN_EN[g.genre] || (g.genre || '').toUpperCase())}</span><span>${esc(g.genreAr || '')}</span><span>PC WINDOWS</span></div></div></div>
    <div class="pg-sright"><div class="pg-sdep"><div class="pg-deph">PURCHASE & PLAY</div><div class="pg-ssoon">COMING SOON</div><small>RELEASE: ${esc(when)}</small>
      <button type="button" class="pg-btnw big pg-soonb" disabled>COMING SOON</button><button type="button" class="pg-btnd" id="pgSw">${svg('star')}${on ? 'ON YOUR WISHLIST' : 'ADD TO WISHLIST'}</button></div>
      <div class="pg-gspecs"><h3>GAME INFORMATION</h3><dl class="specs pg-ginfo"><dt>GENRE</dt><dd>${esc(GEN_EN[g.genre] || g.genre || '')}</dd><dt>DEVELOPER</dt><dd>PREMIUM STUDIO // OP_01</dd><dt>PLATFORM</dt><dd>PC (WINDOWS 64-BIT)</dd><dt>RELEASE DATE</dt><dd>${esc(when)}</dd><dt>STATUS</dt><dd>UPCOMING</dd></dl></div></div></div>`;
  galWire(el, pics);
  el.querySelector('#pgSw').onclick = () => { const l = LS.get('pg-wish-soon', []), i = l.indexOf(sid); if (i >= 0) l.splice(i, 1); else l.push(sid); LS.set('pg-wish-soon', l); render(); };
}

/* ------------------------------------------------------------------ feel ------------------------------------------------------------------ */
// the store opens with 100 games; the rest come with «show more» (a button that stays at the bottom, in the middle)
let LIMIT = 100;
function loadHundred() { let n = 0; const t = setInterval(() => { const more = $('#soonMore');   // the store hands its games over in pages: take them all, show 100
  if (!more || more.hidden || !more.getClientRects().length) { if (++n > 20) clearInterval(t); return; } n = 0; more.click(); }, 120);
  const b = document.createElement('button'); b.type = 'button'; b.id = 'pgMore'; b.textContent = 'SHOW MORE'; b.hidden = true; b.onclick = () => { const pc = $('#pgCards'); if (!pc) return;
    const end = pc.scrollTop + pc.clientHeight >= pc.scrollHeight - 4;
    if (b.dataset.more) { const at = pc.scrollTop; LIMIT += 100; storeFilter(); pc.scrollTop = at; smoothTo(pc, at + (pc.__row || 226) * 2); }
    else if (end) smoothTo(pc, 0);   // all of them are shown and you are at the end: back to the top
    else smoothTo(pc, pc.scrollTop + (pc.__row || 226) * 2); moreLabel(); };
  document.body.appendChild(b); }
// the mouse wheel moves a list one row at a time (the store's rows of games, the library's games, the projects), smoothly
// «show more»: at the end of everything it says «back to the top» (it always does something)
function moreLabel() { const mb = $('#pgMore'), pc = $('#pgCards'); if (!mb) return; const end = pc && !mb.dataset.more && pc.scrollTop + pc.clientHeight >= pc.scrollHeight - 4;
  mb.textContent = end ? (LANG === 'ar' ? 'رجوع للأعلى' : 'BACK TO TOP') : (LANG === 'ar' ? 'عرض المزيد' : 'SHOW MORE');
  if (pc && !pc.__moreBound) { pc.__moreBound = true; pc.addEventListener('scroll', () => moreLabel(), { passive: true }); } }
function smoothTo(el, top) { const win = el === window, now = win ? scrollY : el.scrollTop, max = win ? document.documentElement.scrollHeight - innerHeight : el.scrollHeight - el.clientHeight;
  el.__pgTarget = Math.max(0, Math.min(max, top));
  if (el.__pgAnim && performance.now() - el.__pgAnim.t < 250) return;   // one running: it takes the new target (a stuck one starts again)
  const A = el.__pgAnim = { y: now, v: 0, set: now, t: performance.now() }, W = 15;
  const step = t => { if (el.__pgAnim !== A) return; const cur = win ? scrollY : el.scrollTop;
    if (Math.abs(cur - A.set) > 3) { el.__pgAnim = null; el.__pgTarget = null; return; }   // something else moved it: let go
    let dt = Math.min(.05, (t - A.t) / 1000); A.t = t; const T = el.__pgTarget; for (let i = 0; i < 4; i++) { const h = dt / 4; A.v += (W * W * (T - A.y) - 2 * W * A.v) * h; A.y += A.v * h; }
    if (Math.abs(T - A.y) < .5 && Math.abs(A.v) < 8) A.y = T; if (win) scrollTo(0, A.y); else el.scrollTop = A.y; A.set = win ? scrollY : el.scrollTop;
    if (A.y === T) { el.__pgAnim = null; el.__pgTarget = null; } else requestAnimationFrame(step); };
  requestAnimationFrame(step); }
function wheelRows() {
  addEventListener('wheel', e => {
    if (e.ctrlKey || Math.abs(e.deltaY) < 1) return;
    const small = e.deltaMode === 0 && Math.abs(e.deltaY) < 40;
    const list = e.target.closest && e.target.closest('.pg-libitems, .pg-plist');
    let el = null, row = 0;
    if (list && list.scrollHeight > list.clientHeight + 2) { el = list; const it = list.firstElementChild; row = it ? it.offsetHeight + parseFloat(getComputedStyle(list).rowGap || 12) : 100; }
    else if (viewOf() === 'store' && !document.body.classList.contains('pg-custom') && !(e.target.closest && e.target.closest('#gate, .bell, .belllist, input, textarea, #pgRcpt, #pgCall'))) { el = $('#pgCards'); row = el && el.__row || 226; if (!el) return; }
    if (!el) return;
    e.preventDefault();
    if (small) { const n = performance.now(); if (n - (el.__pgAccT || 0) > 250) el.__pgAcc = 0; el.__pgAccT = n; el.__pgAcc = (el.__pgAcc || 0) + e.deltaY; if (Math.abs(el.__pgAcc) < 50) return; el.__pgAcc = 0; }
    const cur = el.__pgTarget != null ? el.__pgTarget : (el === window ? scrollY : el.scrollTop);
    if (el.id === 'pgCards') { const pts = storeSnaps(el), dir = Math.sign(e.deltaY); let nx = dir > 0 ? pts.find(p => p > cur + 2) : [...pts].reverse().find(p => p < cur - 2); if (nx == null) nx = dir > 0 ? el.scrollHeight : 0; smoothTo(el, nx); return; }
    smoothTo(el, Math.round(cur / row) * row + Math.sign(e.deltaY) * row);
  }, { passive: false });
}

/* ------------------------------------------------------------------ calls ------------------------------------------------------------------ */
// a friend calls: a big call card (like Discord's) with the friend, a ringtone, Answer and Decline; in the app the call window
// also pops up over everything when the store isn't in front (over a game too)
let CALLS = new Set(), ringT = 0, ringCtx = null;
function ringtone(on) { clearInterval(ringT); ringT = 0; if (!on) return;
  const ring = () => { if ((!document.hasFocus() && isApp) || LS.get('pg-ring', true) === false) return; try { ringCtx = ringCtx || new AudioContext(); const A = ringCtx, t = A.currentTime;
    [[659, 0], [523, .18], [659, .5], [523, .68]].forEach(([f, d]) => { const o = A.createOscillator(), g = A.createGain(); o.type = 'sine'; o.frequency.value = f; g.gain.setValueAtTime(0, t + d); g.gain.linearRampToValueAtTime(.2, t + d + .02); g.gain.exponentialRampToValueAtTime(.001, t + d + .17); o.connect(g).connect(A.destination); o.start(t + d); o.stop(t + d + .2); }); } catch (e) {} };
  ring(); ringT = setInterval(ring, 2200); }
function callJoin(id) { const R = window.__rtc; if (!R) return; ringtone(false); const c = $('#pgCall'); if (c) c.remove(); Promise.resolve(R.join(id)).catch(() => {}); location.hash = 'pg-voice'; }
function callDecline(id) { const R = window.__rtc; if (R) R.decline(id); }
function callsDraw() {
  const R = window.__rtc; if (!R) return; const inc = R.incoming || {}, ids = Object.keys(inc);
  for (const id of ids) if (!CALLS.has(id)) { const c = inc[id]; if (isApp && P.callRing) P.callRing({ id, name: (c.names || {})[c.host] || '', kind: c.kind || 'voice' }).catch(() => {}); }
  for (const id of CALLS) if (!inc[id] && isApp && P.callStop) P.callStop(id).catch(() => {});
  CALLS = new Set(ids);
  let box = $('#pgCall'); const id = ids[0];
  if (!id) { if (box) box.remove(); ringtone(false); return; }
  const c = inc[id], name = (c.names || {})[c.host] || 'FRIEND', kind = c.kind || 'voice';
  if (box && box.dataset.id === id) return;
  if (!box) { box = document.createElement('div'); box.id = 'pgCall'; document.body.appendChild(box); }
  box.dataset.id = id;
  const h = [...String(name)].reduce((a, ch) => (a * 31 + ch.charCodeAt(0)) % 360, 0);
  box.innerHTML = `<div class="pg-cav" style="--h:${h}">${esc(String(name).replace(/^[@\s]+/, '').charAt(0).toUpperCase())}</div><div class="pg-ct"><small>${kind === 'party' ? 'INCOMING PARTY CALL' : kind === 'remote' ? 'REMOTE PLAY INVITE' : 'INCOMING VOICE CALL'}</small><b>${esc(name)}</b><span>${kind === 'remote' ? 'يدعوك للعب معه' : 'يتصل عليك…'}</span></div>
    <button type="button" class="pg-cno" title="رفض"><svg viewBox="0 0 24 24"><path d="M12 9c-1.6 0-3.2.25-4.7.73v3.1c0 .4-.23.74-.56.9-.98.49-1.87 1.12-2.66 1.85-.18.18-.43.28-.7.28-.28 0-.53-.11-.71-.29L.29 13.08a1 1 0 0 1 0-1.41C3.34 8.78 7.46 7 12 7s8.66 1.78 11.71 4.67a1 1 0 0 1 0 1.42l-2.48 2.48a1 1 0 0 1-1.41-.01 11.3 11.3 0 0 0-2.67-1.85 1 1 0 0 1-.56-.9v-3.1C15.15 9.25 13.6 9 12 9z"/></svg></button>
    <button type="button" class="pg-cok" title="رد"><svg viewBox="0 0 24 24"><path d="M6.6 10.8c1.4 2.8 3.8 5.1 6.6 6.6l2.2-2.2c.3-.3.7-.4 1-.2 1.1.4 2.3.6 3.6.6.6 0 1 .4 1 1V20c0 .6-.4 1-1 1-9.4 0-17-7.6-17-17 0-.6.4-1 1-1h3.5c.6 0 1 .4 1 1 0 1.3.2 2.5.6 3.6.1.3 0 .7-.2 1L6.6 10.8z"/></svg></button>`;
  box.querySelector('.pg-cok').onclick = () => callJoin(id); box.querySelector('.pg-cno').onclick = () => callDecline(id);
  ringtone(true);
}
function callsStart() {
  let n = 0; const t = setInterval(() => { const R = window.__rtc; if (!R && ++n < 120) return; clearInterval(t); if (!R) return;
    R.addListener(callsDraw); callsDraw();
    if (isApp && P.onCallAction) P.onCallAction(a => { if (a.act === 'accept') callJoin(a.id); else if (a.act === 'decline') callDecline(a.id); });
    if (isApp && P.callPending) P.callPending().then(p => { if (!p) return; let k = 0; const w = setInterval(() => { if (signedIn() || ++k > 60) { clearInterval(w); if (signedIn()) setTimeout(() => callJoin(p.id), 1200); } }, 500); }).catch(() => {});
  }, 500);
}

/* ------------------------------------------------------------------ language ------------------------------------------------------------------ */
// the app's language (English or Arabic): the words of the app's own look change; picked in settings
let LANG = LS.get('pg-lang', 'en');
const AR = {
  'PARTNER PORTAL': 'بوابة الإدارة', 'STORE MUSIC': 'موسيقى المتجر', 'BACKGROUND MUSIC': 'موسيقى الخلفية', 'MUSIC VOLUME': 'صوت الموسيقى', 'Original Premium Gems theme, quiet in the background': 'موسيقى بريميوم جيمز الأصلية بصوت خافت', 'Manage your games and the store': 'أدر ألعابك والمتجر',
  'NAVIGATION': 'التنقل', 'STORE': 'المتجر', 'LIBRARY': 'المكتبة', 'SUB CATEGORIES': 'أقسام فرعية', 'SETTINGS': 'الإعدادات', 'TOOLS': 'الأدوات', 'LOGOUT': 'تسجيل الخروج', 'PC': 'كمبيوتر', 'CONSOLE': 'كونسول', 'WEB': 'الويب', 'GET THE APP': 'حمّل التطبيق',
  'ENGINE HUB': 'مركز المحرك', 'PROJECTS': 'المشاريع', 'DEVELOPMENT TOOLS': 'أدوات التطوير', 'VOXEL EDITOR': 'محرر البلوكات', 'ASSET MANAGER': 'مدير الملفات', 'DOCUMENTATION': 'الشرح', 'ONLINE': 'متصل', 'OFFLINE': 'غير متصل', 'GUEST': 'ضيف',
  'ALL': 'الكل', 'ACTION': 'أكشن', 'HORROR': 'رعب', 'SANDBOX': 'ساندبوكس', 'STRATEGY': 'استراتيجية', 'SIMULATION': 'محاكاة', 'UPCOMING': 'قريبًا', 'AVAILABLE': 'متاحة', 'INSTALLED': 'مثبتة', 'UPDATE': 'تحديث', 'FREE': 'مجاني', 'SOON': 'قريبًا', 'SHOW MORE': 'عرض المزيد',
  'ACTIVE OPERATIONS': 'العمليات النشطة', '// STOREFRONT': '// واجهة المتجر', 'MY LIBRARY': 'مكتبتي', '// MY GAMES & SOFTWARE': '// ألعابي وبرامجي', 'LAUNCHER SETTINGS': 'إعدادات التطبيق',
  '// SYSTEM CONFIGURATION & PREFERENCES': '// إعدادات النظام والتفضيلات', 'FIELD TOOLS': 'الأدوات', '// UTILITIES & SERVICES': '// الخدمات', 'MY PROFILE': 'ملفي', '// ACCOUNT & SECURITY PROTOCOLS': '// الحساب والأمان',
  'PROJECTS MANAGER': 'مدير المشاريع', '// ENGINE INSTALLATION & BUILD MANAGER': '// تثبيت المحرك والمشاريع', '// INSTALLED BUILDS & STATUS': '// النسخ المثبتة وحالتها',
  'PLAY GAME': 'العب', 'UPDATE & PLAY': 'حدّث والعب', 'MANAGE': 'إدارة', 'INSTALL': 'تثبيت', 'GAME PAGE': 'صفحة اللعبة', 'RECENT': 'الأخيرة', 'FAVORITES': 'المفضلة', 'READY TO DOWNLOAD': 'جاهزة للتحميل', 'UPDATE AVAILABLE': 'فيه تحديث',
  'NOT INSTALLED': 'غير مثبتة', 'PLAY IN THE APP': 'العبها في التطبيق', 'INSTALLED // READY TO PLAY': 'مثبتة // جاهزة للعب', 'PLAY TIME:': 'وقت اللعب:', 'LAST PLAYED:': 'آخر لعب:', 'SIZE:': 'الحجم:', 'VERSION:': 'الإصدار:', 'DEVELOPER:': 'المطوّر:',
  'NO GAMES HERE YET.': 'ما فيه ألعاب هنا للحين.', 'PICK A GAME.': 'اختر لعبة.', 'TODAY': 'اليوم', 'YESTERDAY': 'أمس', 'LAST WEEK': 'الأسبوع الماضي', 'NEVER': 'أبدًا',
  'SETTINGS CATEGORIES': 'أقسام الإعدادات', 'GENERAL': 'عام', 'VIDEO & DISPLAY': 'الصورة والعرض', 'AUDIO & VOICE': 'الصوت', 'GAMEPLAY & INPUT': 'اللعب والتحكم', 'NETWORK & DOWNLOADS': 'الشبكة والتحميلات', 'PRIVACY & SECURITY': 'الخصوصية والأمان',
  'Basic client settings, startup, language': 'إعدادات التطبيق الأساسية، التشغيل، اللغة', 'Resolution, window mode, graphics': 'النافذة والعرض والجرافيكس', 'Output, volume, squad comms': 'السماعات والصوت والمكالمات',
  'Controller, keybinds, overlays': 'اليد والأزرار', 'Bandwidth limits, install paths': 'سرعة التحميل ومكان التثبيت', 'Account, parental controls, data': 'الحساب والرقابة الأبوية والبيانات',
  '// SYSTEM & CLIENT PREFERENCES': '// تفضيلات النظام والتطبيق', 'APPLICATION STARTUP & BEHAVIOR': 'تشغيل التطبيق وسلوكه', 'RUN PREMIUM GEMS ON SYSTEM STARTUP': 'شغّل Premium Gems مع تشغيل الجهاز', 'START IN CONSOLE MODE': 'ابدأ بوضع الكونسول',
  'The PC boots straight into the console screen': 'الجهاز يفتح على شاشة الكونسول مباشرة', 'LANGUAGE': 'اللغة', 'THEME': 'الثيم', 'APPEARANCE': 'المظهر', 'DARK': 'داكن', 'LIGHT': 'فاتح', 'Dark or light app': 'التطبيق داكن أو فاتح', 'AUTO': 'تلقائي', 'DEFAULT': 'الافتراضي', 'EID': 'العيد', 'CHRISTMAS': 'الكريسمس', 'COLOR PARTY': 'حفلة الألوان', 'AUTO: Eid on its days, Christmas in late December': 'تلقائي: العيد في أيامه، والكريسمس آخر ديسمبر', '// EID MUBARAK FESTIVAL': '// مهرجان العيد', '// CHRISTMAS HOLIDAYS': '// أعياد الكريسمس', '// COLOR PARTY FESTIVAL': '// مهرجان الألوان', 'DEPLOYMENT OPERATIONS': 'الألعاب', 'FRIENDS': 'الأصدقاء', 'SERVERS': 'السيرفرات', 'DIRECT MESSAGES': 'الرسائل', 'VOICE & CALLS': 'الصوت والمكالمات', 'DISCOVER': 'استكشف', 'CHATS': 'المحادثات', 'CALLS': 'المكالمات', 'GROUPS': 'المجموعات', 'CHAT': 'رسالة', 'CALL': 'اتصال', 'ADD FRIEND': 'أضف صديق', 'ACCEPT': 'قبول', 'DECLINE': 'رفض', 'CANCEL': 'إلغاء', 'MUTE': 'كتم', 'UNMUTE': 'إلغاء الكتم', 'SHARE SCREEN': 'مشاركة الشاشة', 'STOP SHARING': 'إيقاف المشاركة', 'DEAFEN': 'كتم السماعة', 'UNDEAFEN': 'تشغيل السماعة', 'DISCONNECT': 'قطع', 'ACTIVE COMMUNICATIONS': 'الاتصالات النشطة', 'FEATURED SERVERS': 'سيرفرات مميزة', 'NO ACTIVE CALL': 'ما فيه مكالمة', 'INVITE PEOPLE': 'ادعُ أشخاص', 'TEXT CHANNELS': 'القنوات النصية', 'VOICE CHANNELS': 'القنوات الصوتية', 'JOIN VOICE': 'ادخل الصوت', 'SEND': 'إرسال', 'LEAVE SERVER': 'اطلع من السيرفر', 'CREATE A SERVER': 'سوِّ سيرفر', 'JOIN WITH AN INVITE': 'ادخل بدعوة', 'JOIN SERVER': 'ادخل السيرفر', 'JOIN': 'دخول', 'OPEN': 'فتح', 'INCOMING': 'مكالمات واردة', 'LIVE ROOMS': 'غرف شغالة', 'CALL A FRIEND': 'اتصل بصديق', 'DEVICES': 'الأجهزة', 'MICROPHONE & SPEAKERS': 'المايك والسماعة', 'ANSWER': 'رد', 'FRIEND REQUESTS': 'طلبات الصداقة', 'PENDING': 'بانتظار الرد', 'ROSTER': 'القائمة', 'OPERATIONAL HUB': 'المركز', 'PREMIUM COMMUNITY': 'مجتمع بريميوم', 'COMMUNITY HUB': 'مركز المجتمع', 'ONLINE': 'متصل', 'OFFLINE': 'غير متصل', 'IN-GAME': 'في لعبة', 'VOICE ACTIVE': 'في الصوت', 'COMMUNITY SETTINGS': 'إعدادات المجتمع', 'RINGTONE': 'نغمة الرنين', 'DESKTOP NOTIFICATIONS': 'تنبيهات الجهاز', 'TURN ON': 'شغّل', 'PUBLIC SERVERS': 'سيرفرات عامة', 'SERVER SETTINGS': 'إعدادات السيرفر', 'SAVE': 'حفظ', 'CREATE': 'إنشاء', 'DONE': 'تم', 'COPY': 'نسخ', 'SHARE YOUR SCREEN': 'شارك شاشتك', '// FEATURED GAMES': '// ألعاب مميزة', '// OPERATIONAL FEATURE': '// إعلان', 'PLAY FOR FREE': 'العب مجانًا', 'BUY NOW': 'اشترِ الآن', 'VIEW DETAILS': 'التفاصيل', 'FREE • DEPLOY NOW': 'مجانية • العب الآن', 'AVAILABLE NOW': 'متاحة الآن', 'NOTIFICATIONS & OVERLAY': 'التنبيهات', 'INTERFACE SOUNDS': 'أصوات الواجهة', 'GAME UPDATE ALERTS': 'تنبيهات تحديث الألعاب', 'IN THE BELL': 'في الجرس',
  'WINDOW': 'النافذة', 'FULL SCREEN': 'ملء الشاشة', 'F11 also switches it': 'أو اضغط F11', 'TOGGLE': 'تبديل', 'GRAPHICS': 'الجرافيكس', 'GAME GRAPHICS': 'جرافيكس الألعاب', "IN EACH GAME'S OWN SETTINGS": 'من إعدادات كل لعبة',
  'OUTPUT': 'الصوت', 'SQUAD COMMS': 'المكالمات', 'VOICE ROOMS & FRIENDS': 'الغرف الصوتية والأصدقاء', 'OPEN COMMUNITY': 'افتح المجتمع', 'CONTROLLER': 'اليد', 'USE THE CONTROLLER IN THE APP': 'استخدم اليد في التطبيق', 'BUTTON GLYPHS': 'شكل الأزرار',
  'AUTO': 'تلقائي', 'XBOX': 'إكس بوكس', 'PS': 'بلايستيشن', 'DOWNLOADS & STORAGE MANAGEMENT': 'التحميلات والتخزين', 'LIMIT DOWNLOAD BANDWIDTH': 'حدّد سرعة التحميل', 'UNLIMITED': 'بدون حد', 'GAMES FOLDER': 'مجلد الألعاب', 'STORAGE AVAILABLE': 'المساحة المتوفرة',
  'ACCOUNT & PROFILE STATUS': 'الحساب والبروفايل', 'MANAGE PROFILE': 'إدارة البروفايل', 'VIEW PROFILE': 'عرض البروفايل', 'CHANGE ACCOUNT': 'تغيير الحساب', 'ACCOUNT SETTINGS': 'إعدادات الحساب', 'FRIENDS': 'الأصدقاء', 'PARENTAL CONTROLS & ACCOUNT PAGE': 'الرقابة الأبوية وصفحة الحساب', 'ON': 'تشغيل', 'OFF': 'إيقاف', 'SAVED': 'انحفظ',
  'ALL CHANGES ARE SAVED AUTOMATICALLY': 'كل التغييرات تنحفظ تلقائيًا', 'RESET TO DEFAULT': 'استرجاع الافتراضي', '↺ RESET TO DEFAULT': '↺ استرجاع الافتراضي', 'APPLY & SAVE': 'تطبيق وحفظ', 'SYSTEM INTEGRITY: 100% // ALL SYSTEMS NOMINAL': 'النظام سليم 100%',
  'THESE SETTINGS ARE IN THE PREMIUM GEMS APP.': 'هذه الإعدادات موجودة في تطبيق Premium Gems.',
  'COMMUNITY': 'المجتمع', 'Friends, messages, groups and voice rooms': 'الأصدقاء والرسائل والمجموعات والغرف الصوتية', 'MARKET': 'السوق', 'Buy and sell items': 'بيع وشراء الأغراض', 'WORKSHOP': 'الورشة', 'Worlds and mods made by players': 'عوالم وإضافات من اللاعبين',
  'DOWNLOADS': 'التحميلات', 'What is downloading and installing': 'اللي يتحمّل ويتثبّت', 'PREMIUM PLUS': 'بريميوم بلس', 'The subscription': 'الاشتراك', 'PG COINS': 'عملات PG', 'Your coins and orders': 'عملاتك وطلباتك',
  'SCREENSHOTS': 'لقطات الشاشة', 'The pictures you took in games': 'الصور اللي صوّرتها في الألعاب', 'Premium Gems for Windows': 'Premium Gems للويندوز', 'STUDIO DASHBOARD': 'لوحة الاستوديو', 'For the studio': 'للاستوديو',
  'ACCOUNT DETAILS & SECURITY OVERVIEW': 'تفاصيل الحساب والأمان', 'PROFILE ID:': 'رقم البروفايل:', 'PROFILE:': 'البروفايل:', 'STATUS:': 'الحالة:', 'GAMES INSTALLED:': 'الألعاب المثبتة:', 'TOTAL PLAY TIME:': 'إجمالي وقت اللعب:', 'GUEST ACCESS': 'دخول كضيف', 'SELECT PROFILE': 'اختر البروفايل', 'CHOOSE A PROFILE TO DEPLOY OR SIGN IN': 'اختر بروفايل أو سجّل الدخول', '+ ADD ACCOUNT': '+ أضف حساب', 'SIGN IN': 'تسجيل الدخول', 'ANOTHER ACCOUNT': 'حساب ثاني', 'TEMPORARY PROFILE': 'بروفايل مؤقت', '[ GUEST ACCESS ]': '[ ضيف ]', 'SAVED ON THIS DEVICE': 'محفوظ على هذا الجهاز', 'REMOVE': 'حذف',
  'ACTIVE // ONLINE': 'نشط // متصل', 'ENTER LAUNCHER • SIGN IN': 'تسجيل الدخول', 'SIGN IN TO SEE YOUR ACCOUNT DETAILS, SECURITY AND PARENTAL CONTROLS.': 'سجّل دخولك عشان تشوف تفاصيل حسابك والأمان والرقابة الأبوية.',
  'CURRENT OPERATIONS': 'المشاريع الحالية', 'CREATE NEW PROJECT': 'مشروع جديد', 'TYPE:': 'النوع:', '• ENGINE:': '• المحرك:', '• LEVELS:': '• المراحل:', '• MODIFIED:': '• آخر تعديل:', 'READY FOR EDITOR': 'جاهز للمحرر', 'PENDING ENGINE UPDATE': 'يحتاج تحديث المحرك',
  'OPEN': 'فتح', 'THIRD PERSON': 'منظور ثالث', 'FIRST PERSON': 'منظور أول', 'BLANK': 'فارغ', 'NO PROJECTS YET. CREATE ONE.': 'ما فيه مشاريع للحين. سوِّ واحد.', 'ENGINE INSTALLATION & BUILD SETUP': 'تثبيت المحرك', 'INSTALLATION': 'التثبيت',
  '1. INSTALLATION PATH': '1. مكان التثبيت', '2. PROJECTS FOLDER': '2. مجلد المشاريع', 'BROWSE': 'استعراض', 'LAUNCH PREMIUM ENGINE': 'شغّل Premium Engine', 'INSTALL PREMIUM ENGINE': 'ثبّت Premium Engine', 'INSTALLING…': 'يثبّت…',
  'INSTALLED // READY': 'مثبت // جاهز', 'NOT INSTALLED // READY TO INSTALL': 'غير مثبت // جاهز للتثبيت', 'SYSTEM REQUIREMENTS CHECKLIST:': 'متطلبات التشغيل:', 'OS: WINDOWS 10/11 64-BIT': 'النظام: ويندوز 10/11 64-بت', 'GRAPHICS: OPENGL 3.3 OR NEWER': 'كرت الشاشة: OpenGL 3.3 أو أحدث',
  'LICENSE: PREMIUM GEMS DEVELOPER AGREEMENT // SECURE INSTALLATION': 'الترخيص: اتفاقية مطوري Premium Gems', 'INSTALLED BUILDS': 'النسخ المثبتة', 'AVAILABLE BUILDS': 'النسخ المتوفرة', 'LAUNCH': 'تشغيل', 'FOLDER': 'المجلد', 'UNINSTALL': 'إلغاء التثبيت',
  'BACK TO STORE': 'رجوع للمتجر', '← BACK TO STORE': '← رجوع للمتجر', 'GAMES': 'الألعاب', 'OPERATION DEPLOYMENT': 'شراء وتشغيل', 'OPERATION SPECS': 'معلومات اللعبة', 'ABOUT THE OPERATION': 'عن اللعبة', 'ABOUT THE GAME': 'عن اللعبة', 'CART': 'السلة', 'ADD TO CART': 'أضف للسلة', 'IN CART': 'في السلة', 'MY CART': 'سلتي', '// GAMES READY FOR PURCHASE': '// ألعاب جاهزة للشراء', '← CONTINUE SHOPPING': '← كمّل التسوق', 'CART ITEMS': 'محتويات السلة', 'ORDER SUMMARY': 'ملخص الطلب', 'ITEMS': 'العدد', 'SUBTOTAL': 'المجموع الفرعي', 'TOTAL': 'الإجمالي', 'CHECKOUT': 'إتمام الشراء', 'CLEAR CART': 'تفريغ السلة', 'YOUR CART IS EMPTY': 'سلتك فاضية', 'ADD GAMES FROM THEIR STORE PAGE.': 'أضف الألعاب من صفحتها في المتجر.', 'BROWSE THE STORE': 'تصفّح المتجر', "EACH GAME GOES THROUGH THE STORE'S PURCHASE, ONE AFTER ANOTHER. DISCOUNT CODES ARE ENTERED THERE.": 'كل لعبة تمر على صفحة الشراء وحدة بعد الثانية، وأكواد الخصم تنكتب هناك.', 'REMOVE': 'إزالة', 'PURCHASE & PLAY': 'شراء وتشغيل', 'GAME INFORMATION': 'معلومات اللعبة', 'FIELD RECON // MEDIA GALLERY': 'صور اللعبة', 'PC WINDOWS': 'ويندوز', 'UPCOMING': 'قريبًا', 'PREMIUM STUDIO // OP_01': 'بريميوم ستوديو', 'FEATURES': 'المميزات', 'SYSTEM REQUIREMENTS': 'متطلبات التشغيل',
  'TROPHIES': 'التروفيات', 'REVIEWS': 'التقييمات', 'MINIMUM SPECIFICATIONS': 'الحد الأدنى', 'RECOMMENDED SPECIFICATIONS': 'المستحسن', 'OS': 'النظام', 'CPU': 'المعالج', 'MEMORY': 'الذاكرة', 'GPU': 'كرت الشاشة', 'STORAGE': 'المساحة',
  'DEVELOPER': 'المطوّر', 'PLATFORM': 'المنصة', 'GENRE': 'النوع', 'LATEST VERSION': 'آخر إصدار', 'PUBLISHER': 'الناشر', 'FILE SIZE': 'الحجم', 'CURRENT VERSION': 'الإصدار الحالي', 'PLAY TIME': 'وقت اللعب', 'PREMIUM STUDIO': 'بريميوم ستوديو',
  'PLAY READY • FREE TO PLAY': 'جاهزة • مجانية', 'INSTALLED • READY TO PLAY': 'مثبتة • جاهزة للعب', 'INCOMING VOICE CALL': 'مكالمة صوتية', 'THANK YOU FOR YOUR PURCHASE': 'شكراً على الشراء', 'CLOSE': 'إغلاق', 'GO TO LIBRARY': 'افتح المكتبة', 'TOTAL / المبلغ': 'المبلغ', 'COMING SOON': 'قريبًا', 'ADD TO WISHLIST': 'أضف لقائمة الأمنيات', 'ON YOUR WISHLIST': 'في قائمة أمنياتك', 'RELEASE DATE': 'تاريخ الإصدار', 'ENGINE': 'المحرك', 'PREMIUM ENGINE 1': 'Premium Engine 1', 'PC (WINDOWS 64-BIT)': 'كمبيوتر (ويندوز 64-بت)', 'INCOMING PARTY CALL': 'مكالمة جماعية', 'REMOTE PLAY INVITE': 'دعوة لعب' };
// texts with a number or a name in them
const AR_RX = [[/^ALL GAMES \((\d+)\)$/, 'كل الألعاب ($1)'], [/^INSTALLED \((\d+)\)$/, 'المثبتة ($1)'], [/^PROFILE: (.+)$/, 'البروفايل: $1'], [/^STORAGE: (.+) AVAILABLE$/, 'المساحة: $1 متوفرة'], [/^STORAGE: IN THE APP$/, 'المساحة: في التطبيق'],
  [/^\/\/ (\d+) OPERATIONS$/, '// $1 لعبة'], [/^\/\/ MY PROJECTS \((\d+) TOTAL\)$/, '// مشاريعي ($1)'], [/^CURRENT BUILD: (.+)$/, 'النسخة الحالية: $1'], [/^DOWNLOAD SIZE: (.+) \/\/ INSTALLED BUILDS: (\d+)$/, 'حجم التحميل: $1 // النسخ المثبتة: $2'],
  [/^AVAILABLE DISK SPACE: (.+) AVAILABLE$/, 'المساحة المتوفرة: $1'], [/^\[ ENGINE BUILD: (.+) • INSTALLED \]$/, '[ المحرك: $1 • مثبت ]'], [/^\[ ENGINE BUILD: (.+) • VERIFIED \]$/, '[ المحرك: $1 ]'], [/^STORE ID: (.+)$/, 'رقم اللعبة: $1'], [/^GAME ID: (.+)$/, 'رقم اللعبة: $1'], [/^RELEASE: (.+)$/, 'موعد النزول: $1'],
  [/^CONFIGURATION: LOCAL • CLIENT (.+)$/, 'الإعدادات: هذا الجهاز • التطبيق $1'], [/^ACCOUNT STATUS: (.+) \/\/ SECURE_LINK_01$/, 'حالة الحساب: $1'], [/^CONNECTED PROFILE: (.+)$/, 'البروفايل: $1'], [/^(\d+(?:\.\d+)?) HRS$/, '$1 ساعة'],
  [/^(\d+) DAYS AGO$/, 'قبل $1 أيام'], [/^(\d+) WEEKS AGO$/, 'قبل $1 أسابيع'], [/^SIZE: (.+)$/, 'الحجم: $1'], [/^DEVELOPER: PREMIUM STUDIO \/\/ OP_01$/, 'المطوّر: بريميوم ستوديو'], [/^(.+) • LATEST$/, '$1 • الأحدث'], [/^PREMIUM ENGINE (v.+)$/, 'Premium Engine $1'],
  [/^(\d+(?:\.\d+)?) MB\/S$/, '$1 ميجا/ث'], [/^Q([1-4]) (\d{4})$/, 'ر$1 $2'], [/^UPCOMING • (.+)$/, 'قريبًا • $1'], [/^(\d+) \/ (\d+) ACCOUNTS ON THIS DEVICE$/, '$1 / $2 حسابات على هذا الجهاز'], [/^MAXIMUM (\d+) ACCOUNTS$/, 'الحد الأقصى $1 حسابات'], [/^(.+) • ADDED TO YOUR LIBRARY$/, '$1 • انضافت لمكتبتك'], [/^(.+) \/\/ STABLE$/, '$1 // مستقرة'], [/^ID: (.+)$/, 'الرقم: $1'], [/^CORE_SYSTEM: ONLINE \/\/ DIRECTIVE_01$/, 'النظام: متصل'], [/^CORE_SYSTEM: OFFLINE \/\/ DIRECTIVE_01$/, 'النظام: غير متصل']];
function tr(t) { if (LANG !== 'ar') return t; if (AR[t]) return AR[t]; for (const [rx, to] of AR_RX) if (rx.test(t)) return t.replace(rx, to); return t; }
function langApply() {
  const ar = LANG === 'ar'; document.documentElement.classList.toggle('pg-ar', ar);
  for (const root of [$('#pgTop .pg-tr'), $('#pgSide'), $('#pgView'), $('section[data-view="store"]'), $('#gameView .pg-crumb'), $('#gameView .pg-gright'), $('#gameView .banner'), $('#gameView .about'), $('#pgMore'), $('#pgCall'), $('#pgRcpt'), $('#gate .pg-pick')]) {
    if (!root) continue; const w = document.createTreeWalker(root, NodeFilter.SHOW_TEXT); let n;
    while ((n = w.nextNode())) { const el = n.parentElement; if (!el || el.closest('#pgAcctSlot, .troph, .gx, .feat, .gtitle, .pg-lt b, .pg-hb h2, .pg-pi h4, .pg-cbar b, .pg-path, .about p, .ed .n, .ed .d, input')) continue;
      const raw = n.nodeValue, t = raw.trim(); if (!t) continue;
      if (n.__pgEn == null) n.__pgEn = t;   // the English it was written in
      if (n.__pgEn !== t && n.__pgAr !== t) n.__pgEn = t;   // redrawn since
      let out = n.__pgEn;
      if (ar) { if (AR[out]) out = AR[out]; else for (const [rx, to] of AR_RX) if (rx.test(out)) { out = out.replace(rx, to); break; } }
      if (out !== t) { n.__pgAr = ar ? out : null; n.nodeValue = raw.replace(t, out); }
    }
  }
}

/* ------------------------------------------------------------------ themes ------------------------------------------------------------------ */
// Seasonal looks for the whole app: Eid (gold lanterns, crescents, confetti), Christmas (lights, holly, snow) and Color Party
// (neon paint). AUTO picks Eid on the days of Eid al-Fitr / al-Adha (Umm al-Qura calendar) and Christmas from 15 Dec to 5 Jan.
let THEME = LS.get('pg-theme', 'auto');
function themeNow() {
  if (THEME !== 'auto') return THEME === 'none' ? '' : THEME;
  const d = new Date(), m = d.getMonth() + 1, day = d.getDate();
  try { const p = new Intl.DateTimeFormat('en-u-ca-islamic-umalqura', { month: 'numeric', day: 'numeric' }).formatToParts(d), hm = +p.find(x => x.type === 'month').value, hd = +p.find(x => x.type === 'day').value;
    if ((hm === 10 && hd <= 3) || (hm === 12 && hd >= 9 && hd <= 13)) return 'eid'; } catch (e) {}
  if ((m === 12 && day >= 15) || (m === 1 && day <= 5)) return 'xmas';
  return '';
}
const TH = {
  eid: { hub: 'EID CELEBRATION', sub: '// EID MUBARAK FESTIVAL', ban: '<span class="pg-tb-t">EID MUBARAK CELEBRATION //</span><span class="pg-tb-a">عيد مبارك سعيد</span>' },
  xmas: { hub: 'CHRISTMAS EDITION', sub: '// CHRISTMAS HOLIDAYS', ban: '<span class="pg-tb-t">MERRY CHRISTMAS &amp; WINTER FESTIVAL //</span><span class="pg-tb-a">أعياد الشتاء</span>' },
  color: { hub: 'COLOR PARTY THEME', sub: '// COLOR PARTY FESTIVAL', ban: '<span class="pg-tb-t">COLOR PARTY SPECIAL EVENT //</span><span class="pg-tb-a">حفلة الألوان</span>' } };
const rnd = (a, b, R) => a + (b - a) * R();
function seeded(n) { let x = n || 7; return () => (x = (x * 16807) % 2147483647) / 2147483647; }
const SV = {
  lantern: (w = 40) => `<svg class="pg-lan" viewBox="0 0 40 120" width="${w}" height="${w * 3}"><line x1="20" y1="0" x2="20" y2="34" stroke="#c9a04a" stroke-width="1.6"/><path d="M12 34h16l-3 8H15z" fill="#d8b25a"/>
    <defs><radialGradient id="lg${w}"><stop offset="0" stop-color="#fff3c4"/><stop offset=".55" stop-color="#f6c75a"/><stop offset="1" stop-color="#9a6a1c"/></radialGradient></defs>
    <path d="M14 42h12l7 14v24l-7 12H14l-7-12V56z" fill="url(#lg${w})" stroke="#d8b25a" stroke-width="2"/><path d="M14 42v50M26 42v50M7 56h26M7 80h26" stroke="#8a5f1a" stroke-width="1.4" opacity=".7"/>
    <path d="M14 92h12l-2 6h-8z" fill="#d8b25a"/><path d="M20 98v10" stroke="#d8b25a" stroke-width="2"/><circle cx="20" cy="110" r="3" fill="#d8b25a"/></svg>`,
  crescent: (s = 26, c = '#e9c46a') => `<svg viewBox="0 0 40 40" width="${s}" height="${s}"><path d="M26 4a16 16 0 1 0 10 28A13 13 0 1 1 26 4z" fill="${c}"/></svg>`,
  star: (s = 14, c = '#e9c46a') => `<svg viewBox="0 0 20 20" width="${s}" height="${s}"><path d="M10 0l2.2 7.8L20 10l-7.8 2.2L10 20l-2.2-7.8L0 10l7.8-2.2z" fill="${c}"/></svg>`,
  firework: (s = 120, c = '#e9c46a') => { let l = ''; for (let i = 0; i < 24; i++) { const a = i / 24 * 6.283, r0 = 10 + (i % 3) * 4, r1 = 44 + (i % 2) * 10; l += `<line x1="${60 + Math.cos(a) * r0}" y1="${60 + Math.sin(a) * r0}" x2="${60 + Math.cos(a) * r1}" y2="${60 + Math.sin(a) * r1}"/><circle cx="${60 + Math.cos(a) * (r1 + 4)}" cy="${60 + Math.sin(a) * (r1 + 4)}" r="1.6" fill="${c}"/>`; }
    return `<svg class="pg-fw" viewBox="0 0 120 120" width="${s}" height="${s}"><g stroke="${c}" stroke-width="1.4" stroke-linecap="round" opacity=".85">${l}</g></svg>`; },
  holly: (s = 70) => `<svg viewBox="0 0 70 50" width="${s}" height="${s * 50 / 70}"><path d="M35 26C24 10 8 12 2 18c8 0 10 6 6 10 6-2 12 4 8 8 8-4 16-2 19-10z" fill="#1f6b33" stroke="#0f3f1d" stroke-width="1.2"/><path d="M35 26c11-16 27-14 33-8-8 0-10 6-6 10-6-2-12 4-8 8-8-4-16-2-19-10z" fill="#24803c" stroke="#0f3f1d" stroke-width="1.2"/><circle cx="31" cy="27" r="5" fill="#d42a2a"/><circle cx="39" cy="28" r="5" fill="#e33b3b"/><circle cx="35" cy="21" r="5" fill="#c72222"/><circle cx="33" cy="19" r="1.4" fill="#fff" opacity=".7"/></svg>`,
  lights: (w, n, seed) => { const R = seeded(seed); let b = '', path = `M0 6`; const cols = ['#ff3b3b', '#3bd16f', '#ffd23b', '#3b9bff', '#ff8a3b'];
    for (let i = 0; i < n; i++) { const x0 = i * w / n, x1 = (i + 1) * w / n; path += ` Q${(x0 + x1) / 2} 22 ${x1} 6`; const bx = (x0 + x1) / 2, by = 14 + R() * 2, c = cols[i % cols.length];
      b += `<g transform="translate(${bx} ${by})"><rect x="-2.5" y="-3" width="5" height="4" fill="#2a3a2a"/><ellipse cx="0" cy="6" rx="4" ry="6" fill="${c}"/><ellipse cx="0" cy="6" rx="9" ry="11" fill="${c}" opacity=".25"/></g>`; }
    return `<svg class="pg-lights" viewBox="0 0 ${w} 34" width="${w}" height="34" preserveAspectRatio="none"><path d="${path}" fill="none" stroke="#2b3b2b" stroke-width="2"/>${b}</svg>`; },
  splash: (s, seed, cols) => { const R = seeded(seed), c = cols[Math.floor(R() * cols.length)]; let d = ''; const n = 14;
    for (let i = 0; i <= n; i++) { const a = i / n * 6.283, r = 30 + R() * 16 + (i % 3 === 0 ? 12 : 0); d += (i ? 'L' : 'M') + (50 + Math.cos(a) * r).toFixed(1) + ' ' + (50 + Math.sin(a) * r).toFixed(1); }
    let dots = ''; for (let i = 0; i < 9; i++) { const a = R() * 6.283, r = 50 + R() * 28; dots += `<circle cx="${(50 + Math.cos(a) * r).toFixed(1)}" cy="${(50 + Math.sin(a) * r).toFixed(1)}" r="${(1.5 + R() * 4).toFixed(1)}" fill="${c}"/>`; }
    const drip = `<path d="M${46 + R() * 8} 80 q2 ${16 + R() * 20} 4 0z" fill="${c}"/>`;
    return `<svg class="pg-spl" viewBox="-30 -30 160 160" width="${s}" height="${s}"><path d="${d}Z" fill="${c}" opacity=".92"/>${dots}${drip}</svg>`; } };
// the window's own buttons (minimise / maximise / close) take the colour of the top bar under them: light mode and themes too
function barSync() { if (!isApp || !P.titleBar) return; requestAnimationFrame(() => { const top = $('#pgTop'); if (!top) return; const cs = getComputedStyle(top);
  const gi = (cs.backgroundImage || '').match(/rgba?\([^)]+\)/g) || [], m = gi.length ? gi[gi.length - 1] : (/,\s*0\)$/.test(cs.backgroundColor) ? 'rgb(10,13,17)' : cs.backgroundColor);
  let c = m.match(/[\d.]+/g).slice(0, 3).map(Number), sy = [201, 209, 217];
  if (document.documentElement.classList.contains('pg-light')) { const f = ([r, g, b]) => { r = 255 - r; g = 255 - g; b = 255 - b; return [-.574 * r + 1.43 * g + .144 * b, .426 * r + .43 * g + .144 * b, .426 * r + 1.43 * g - .856 * b].map(v => Math.max(0, Math.min(255, Math.round(v)))); }; c = f(c); sy = f(sy); }
  const hx = a => '#' + a.map(v => Math.round(v).toString(16).padStart(2, '0')).join(''); try { P.titleBar(hx(c), hx(sy)); } catch (e) {} }); }
function themeApply() {
  const t = themeNow(), b = document.body; for (const k of Object.keys(TH)) b.classList.toggle('pg-th-' + k, k === t);
  barSync();
  const hub = $('#pgTop .pg-hub'); if (hub) hub.innerHTML = t ? `<span>OPERATIONAL HUB</span><span>${TH[t].hub}</span>` : '<span>OPERATIONAL</span><span>HUB</span>';
  const sh = $('.pg-storehead h1 i'); if (sh) sh.textContent = t ? TH[t].sub : '// STOREFRONT';
  let ban = $('#pgTban'); if (!t) { if (ban) ban.remove(); } else { if (!ban) { ban = document.createElement('div'); ban.id = 'pgTban'; const tr = $('#pgTop .pg-tr'); if (tr) tr.before(ban); } ban.className = 'pg-tban-' + t; ban.innerHTML = themeBanner(t); }
  let dc = $('#pgDeco'); if (!t) { if (dc) dc.remove(); return; } if (!dc) { dc = document.createElement('div'); dc.id = 'pgDeco'; document.body.appendChild(dc); }
  dc.className = 'pg-deco-' + t; dc.innerHTML = themeDeco(t);
}
function themeBanner(t) {
  if (t === 'eid') return `<i class="pg-tl l1">${SV.lantern(30)}</i><i class="pg-tc">${SV.crescent(30)}</i><span class="pg-tbx">${SV.star(18)}<b>${TH.eid.ban}</b></span><i class="pg-tc">${SV.crescent(30)}</i><i class="pg-tl l2">${SV.lantern(30)}</i>`;
  if (t === 'xmas') return `<i class="pg-th1">${SV.holly(54)}</i><span class="pg-tbx">${TH.xmas.ban}</span><i class="pg-th2">${SV.holly(54)}</i>`;
  return `<i class="pg-ts1">${SV.splash(120, 3, ['#ff2d95', '#18d6ff', '#ffe600', '#7cff3a', '#a64dff'])}</i><span class="pg-tbx">${TH.color.ban}</span><i class="pg-ts2">${SV.splash(120, 9, ['#ff2d95', '#18d6ff', '#ffe600', '#7cff3a', '#a64dff'])}</i>`;
}
function themeDeco(t) {
  const R = seeded(t.length * 31), W = innerWidth, H = innerHeight;
  if (t === 'eid') { let h = `<i class="pg-d" style="left:178px;top:76px">${SV.lantern(26)}</i><i class="pg-d" style="left:150px;top:68px;transform:scale(.8)">${SV.lantern(26)}</i>`;
    h += `<i class="pg-d" style="right:120px;top:80px">${SV.firework(150)}</i><i class="pg-d" style="right:520px;top:60px;opacity:.6">${SV.firework(90)}</i><i class="pg-d" style="left:236px;top:${H * .38}px;opacity:.55">${SV.firework(110)}</i>`;
    for (let i = 0; i < 46; i++) { const x = rnd(230, W - 20, R), y = rnd(70, H - 20, R), c = R() < .5 ? '#e9c46a' : '#2fb36a'; h += `<i class="pg-cf" style="left:${x}px;top:${y}px;background:${c};transform:rotate(${rnd(0, 180, R)}deg);animation-delay:${rnd(0, 6, R).toFixed(1)}s"></i>`; }
    for (let i = 0; i < 14; i++) h += `<i class="pg-d pg-tw" style="left:${rnd(230, W, R)}px;top:${rnd(70, H * .4, R)}px;animation-delay:${rnd(0, 3, R).toFixed(1)}s">${SV.star(rnd(8, 14, R))}</i>`;
    return h; }
  if (t === 'xmas') { let h = `<i class="pg-d pg-lt1">${SV.lights(220, 9, 4)}</i><i class="pg-d pg-lt2" style="width:${W - 220}px">${SV.lights(Math.max(400, W - 220), Math.round((W - 220) / 64), 8)}</i>`;
    h += `<i class="pg-d" style="left:-8px;top:118px">${SV.holly(64)}</i><i class="pg-d" style="right:-6px;top:118px;transform:scaleX(-1)">${SV.holly(64)}</i>`;
    for (let i = 0; i < 60; i++) h += `<i class="pg-sn" style="left:${rnd(0, W, R)}px;animation-duration:${rnd(9, 20, R).toFixed(1)}s;animation-delay:-${rnd(0, 20, R).toFixed(1)}s;width:${rnd(2, 5, R).toFixed(1)}px;height:${rnd(2, 5, R).toFixed(1)}px;opacity:${rnd(.3, .8, R).toFixed(2)}"></i>`;
    return h; }
  const cols = ['#ff2d95', '#18d6ff', '#ffe600', '#7cff3a', '#a64dff', '#ff7a18']; let h = '';
  for (const [x, y, sz, sd] of [[W - 160, 120, 220, 2], [178, 170, 120, 5], [W * .52, 150, 70, 7], [W - 60, H - 120, 200, 11], [230, H - 140, 170, 13], [W * .45, H - 40, 120, 17]]) h += `<i class="pg-d" style="left:${x - sz / 2}px;top:${y - sz / 2}px">${SV.splash(sz, sd, cols)}</i>`;
  return h;
}
addEventListener('resize', () => { if (themeNow()) { const dc = $('#pgDeco'); if (dc) dc.innerHTML = themeDeco(themeNow()); } });

/* ------------------------------------------------------------------ signing in ------------------------------------------------------------------ */
// the store's sign-in box, in the design: pick an account (the ones signed in here before), a guest, or a new account; then sign in
// Accounts on this device, like Steam: up to 10 remembered; pick one to go straight in (no password), or sign in to another.
// The sign-in Firebase keeps for the signed-in account is copied (in the app: encrypted by Windows) and put back to switch.
const ACC_MAX = 10;
const ACC = isApp && P.accounts ? P.accounts : {
  list: async () => LS.get('pg-accts', []).map(x => ({ uid: x.uid, name: x.name, pid: x.pid, av: x.av, at: x.at })),
  save: async r => { const a = LS.get('pg-accts', []), i = a.findIndex(x => x.uid === r.uid); if (i < 0 && a.length >= ACC_MAX) return { ok: false, full: true, max: ACC_MAX }; if (i >= 0) a.splice(i, 1); a.unshift({ ...r, at: Date.now() }); LS.set('pg-accts', a); return { ok: true }; },
  auth: async uid => (LS.get('pg-accts', []).find(x => x.uid === uid) || {}).auth || null,
  remove: async uid => { LS.set('pg-accts', LS.get('pg-accts', []).filter(x => x.uid !== uid)); return true; } };
function idb(mode, fn) { return new Promise(res => { try { const rq = indexedDB.open('firebaseLocalStorageDb', 1);
  rq.onupgradeneeded = () => { if (!rq.result.objectStoreNames.contains('firebaseLocalStorage')) rq.result.createObjectStore('firebaseLocalStorage', { keyPath: 'fbase_key' }); };
  rq.onsuccess = () => { const db = rq.result; if (!db.objectStoreNames.contains('firebaseLocalStorage')) { db.close(); return res(null); } const tx = db.transaction('firebaseLocalStorage', mode); let out = null;
    fn(tx.objectStore('firebaseLocalStorage'), v => { out = v; }); tx.oncomplete = () => { db.close(); res(out); }; tx.onerror = tx.onabort = () => { db.close(); res(null); }; };
  rq.onerror = () => res(null); } catch (e) { res(null); } }); }
async function authRecord() {   // the signed-in account's session, as Firebase keeps it
  try { for (let i = 0; i < localStorage.length; i++) { const k = localStorage.key(i); if (k && k.startsWith('firebase:authUser:')) return { store: 'ls', key: k, value: localStorage.getItem(k) }; } } catch (e) {}
  return idb('readonly', (st, set) => { const g = st.getAll(); g.onsuccess = () => { const r = (g.result || []).find(x => String(x.fbase_key).startsWith('firebase:authUser:')); if (r) set({ store: 'idb', key: r.fbase_key, value: JSON.stringify(r.value) }); }; }); }
async function authRestore(rec) {
  if (rec.store === 'ls') { try { localStorage.setItem(rec.key, rec.value); return true; } catch (e) { return false; } }
  const ok = await idb('readwrite', (st, set) => { const k = st.getAllKeys(); k.onsuccess = () => { for (const x of k.result) if (String(x).startsWith('firebase:authUser:')) st.delete(x); st.put({ fbase_key: rec.key, value: JSON.parse(rec.value) }); set(true); }; });
  return !!ok; }
let accLast = '', accFullFor = '';
async function accRemember() {   // keeps the signed-in account (and its latest sign-in) on the list
  if (!signedIn()) return; const rec = await authRecord(); if (!rec) return; let uid = ''; try { uid = JSON.parse(rec.value).uid; } catch (e) {} if (!uid) return;
  const meta = { uid, name: ($('#meName') || {}).textContent || '', pid: ($('#mePid') || {}).textContent || '', av: ($('#meAv') || {}).outerHTML || '', auth: JSON.stringify(rec) };
  const sig = JSON.stringify(meta); if (sig === accLast) return; accLast = sig;
  const r = await ACC.save(meta).catch(() => null);
  if (r && r.full && accFullFor !== uid) { accFullFor = uid; accFull(); }
}
async function accFull() {   // 10 accounts already: one has to go for this one to be remembered
  const list = await ACC.list(), w = document.createElement('div'); w.id = 'pgRcpt';
  w.innerHTML = `<div class="pg-rc"><div class="pg-rch">${svg('community')}<span><b>MAXIMUM ${ACC_MAX} ACCOUNTS</b><small>وصلت للحد الأقصى ${ACC_MAX} حسابات على هذا الجهاز. احذف حساب عشان ينحفظ هذا الحساب.</small></span></div>
    ${list.map(a => `<div class="pg-rcl"><span>${esc(a.name || a.uid)}</span><button type="button" class="pg-btnd" data-rm="${esc(a.uid)}">REMOVE</button></div>`).join('')}<div class="pg-rcb"><button type="button" class="pg-btnd" data-x>CLOSE</button></div></div>`;
  document.body.appendChild(w); w.querySelector('[data-x]').onclick = () => w.remove();
  w.querySelectorAll('[data-rm]').forEach(b => b.onclick = async () => { await ACC.remove(b.dataset.rm); w.remove(); accLast = ''; accFullFor = ''; accRemember(); });
}
// Log out: this account is forgotten on this device. Change account: it stays on the list, back to the account picker.
async function signOutApp() { location.hash = 'account'; let n = 0; await new Promise(res => { const t = setInterval(() => { const b = [...document.querySelectorAll('#acct button, #prof button, section[data-view="account"] button')].find(x => /تسجيل الخروج|خروج/.test(x.textContent)); if (b || ++n > 40) { clearInterval(t); if (b) b.click(); res(); } }, 150); }); }
async function logout() { const rec = await authRecord(); let uid = ''; try { uid = JSON.parse(rec.value).uid; } catch (e) {} if (uid) await ACC.remove(uid); accLast = ''; await signOutApp(); }
async function changeAccount() { accLast = ''; await accRemember(); await signOutApp(); }
async function accSwitch(uid) {
  const raw = await ACC.auth(uid); let rec = null; try { rec = JSON.parse(raw); } catch (e) {}
  if (!rec || !(await authRestore(rec))) return false;
  location.hash = 'store'; location.reload(); return true; }
async function gateCards() {
  const g = $('#gate'), wrap = g && g.querySelector('.pg-accs'); if (!wrap) return; const box = $('#gbox');
  const list = (await ACC.list().catch(() => [])).slice(0, ACC_MAX);
  wrap.innerHTML = list.map((o, i) => `<button type="button" class="pg-acc" data-uid="${esc(o.uid)}"><span class="pg-arm" data-rm="${esc(o.uid)}" title="Remove from this device">✕</span><span class="pg-aav">${avatarOf(o.uid) ? `<img class="pg-aimg" src="${esc(avatarOf(o.uid))}" alt="">` : (o.av || svg('user'))}<i class="${i ? 'r' : 'g'}"></i></span><b>${esc((o.name || 'PROFILE').toUpperCase())}</b><em>[ ● ${i ? 'READY' : 'LAST SESSION'} ]</em><small>${esc(o.pid ? 'ID ' + o.pid : 'SAVED ON THIS DEVICE')}</small></button>`).join('')
    + `<button type="button" class="pg-acc" data-guest="1"><span class="pg-aav guest">${svg('user')}</span><b>GUEST</b><em>[ GUEST ACCESS ]</em><small>TEMPORARY PROFILE</small></button>`
    + (list.length < ACC_MAX ? `<button type="button" class="pg-acc" data-add="1"><span class="pg-aav add">${svg('plus')}</span><b>+ ADD ACCOUNT</b><em>SIGN IN</em><small>ANOTHER ACCOUNT</small></button>` : '');
  const lim = g.querySelector('.pg-acclim'); if (lim) lim.textContent = `${list.length} / ${ACC_MAX} ACCOUNTS ON THIS DEVICE`;
  const mode = m => { const b = box && box.querySelector(`.seg [data-m="${m}"]`); if (b) b.click(); };
  wrap.querySelectorAll('[data-uid]').forEach(b => b.onclick = async e => {
    if (e.target.closest('[data-rm]')) { e.stopPropagation(); await ACC.remove(e.target.closest('[data-rm]').dataset.rm); gateCards(); return; }
    b.classList.add('busy'); if (!(await accSwitch(b.dataset.uid))) { b.classList.remove('busy'); mode('login'); const f = box && box.querySelector('input[type="email"], #aE'); if (f) f.focus(); } });
  const gb = wrap.querySelector('[data-guest]'); if (gb) gb.onclick = () => { const b = [...g.querySelectorAll('button')].find(x => /ضيف/.test(x.textContent) && !x.closest('.pg-accs')); if (b) b.click(); };
  const ad = wrap.querySelector('[data-add]'); if (ad) ad.onclick = () => { mode('login'); const f = box && box.querySelector('input[type="email"], #aE'); if (f) f.focus(); };
  setTimeout(langApply, 0);
}
/* Sign in with the phone: the PC shows a QR code (a one-time id + a secret key). Premium Games on the phone scans it and, once you
   say yes there, puts its session in the Realtime Database at qr/<id>, encrypted with that key (AES-GCM): the database only
   ever holds what nobody without the code on this screen can read. The PC takes it, signs in with it, and deletes it. */
const QR_IC = '<svg class="ic" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"><path d="M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4z"/><path d="M14 14h2v2h-2zM18 14h2v2M14 18h2v2h4v-4"/></svg>';
const RTDB = 'https://premium-studio-f9bc9-default-rtdb.firebaseio.com';
const FB_KEY = 'AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0';
const b64u = a => btoa(String.fromCharCode(...a)).replace(/\+/g, '-').replace(/\//g, '_').replace(/=+$/, '');
const unb64 = t => Uint8Array.from(atob(String(t).replace(/-/g, '+').replace(/_/g, '/')), c => c.charCodeAt(0));
let qrLib = null;
function qrLoad() { return qrLib || (qrLib = new Promise((res, rej) => { if (window.qrcode) return res(window.qrcode); const sc = document.createElement('script');
  sc.src = 'https://cdn.jsdelivr.net/npm/qrcode-generator@1.4.4/qrcode.js'; sc.onload = () => window.qrcode ? res(window.qrcode) : rej(new Error('qr')); sc.onerror = () => { qrLib = null; rej(new Error('qr')); }; document.head.appendChild(sc); })); }
function qrDraw(cv, text) { const q = window.qrcode(0, 'M'); q.addData(text); q.make(); const n = q.getModuleCount(), m = 4, S = 300, u = Math.floor(S / (n + m * 2)), w = u * (n + m * 2);
  cv.width = cv.height = w; const g = cv.getContext('2d'); g.fillStyle = '#fff'; g.fillRect(0, 0, w, w); g.fillStyle = '#07090c';
  for (let r = 0; r < n; r++) for (let c = 0; c < n; c++) if (q.isDark(r, c)) g.fillRect((c + m) * u, (r + m) * u, u, u); }
async function qrSignIn() {
  const old = $('#pgQr'); if (old) old.remove();
  const w = document.createElement('div'); w.id = 'pgQr';
  w.innerHTML = `<div class="pg-qrc"><span class="pg-qcn a"></span><span class="pg-qcn b"></span><span class="pg-qcn c"></span><span class="pg-qcn d"></span>
    <div class="pg-qrh">${QR_IC}<b>SIGN IN WITH PHONE</b></div><div class="pg-qrbox"><canvas></canvas><i class="pg-qrsp"></i></div>
    <ol class="pg-qrs"><li>افتح تطبيق Premium Games على جوالك</li><li>اضغط <b>QR</b> تحت وامسح هذا الكود</li><li>وافق على تسجيل الدخول من الجوال</li></ol>
    <div class="pg-qrst">ينتهي الكود بعد <b class="num">3:00</b></div><button type="button" class="pg-btnd" data-x>CANCEL</button></div>`;
  document.body.appendChild(w);
  let es = null, done = false, t = null, sid = '';
  const close = () => { done = true; clearInterval(t); try { es && es.close(); } catch (e) {} if (sid) fetch(`${RTDB}/qr/${sid}.json`, { method: 'DELETE' }).catch(() => {}); w.remove(); };
  w.querySelector('[data-x]').onclick = close; w.onclick = e => { if (e.target === w) close(); };
  const st = w.querySelector('.pg-qrst'), cv = w.querySelector('canvas');
  const start = async () => {
    if (done) return; try { es && es.close(); } catch (e) {} if (sid) fetch(`${RTDB}/qr/${sid}.json`, { method: 'DELETE' }).catch(() => {});
    sid = b64u(crypto.getRandomValues(new Uint8Array(18))); const raw = crypto.getRandomValues(new Uint8Array(32));
    try { await qrLoad(); qrDraw(cv, `pgqr:1:${sid}:${b64u(raw)}`); w.querySelector('.pg-qrbox').classList.add('on'); }
    catch (e) { st.textContent = 'ما قدرنا نجهّز الكود: تأكد من اتصال الإنترنت'; return; }
    const key = await crypto.subtle.importKey('raw', raw, 'AES-GCM', false, ['decrypt']), until = Date.now() + 180000, mySid = sid;
    clearInterval(t); t = setInterval(() => { const left = until - Date.now(); if (left <= 0) { start(); return; } st.innerHTML = `ينتهي الكود بعد <b class="num">${Math.floor(left / 60000)}:${String(Math.floor(left / 1000) % 60).padStart(2, '0')}</b>`; }, 500);
    es = new EventSource(`${RTDB}/qr/${sid}.json`);
    es.addEventListener('put', async ev => {
      let d = null; try { d = JSON.parse(ev.data).data; } catch (e) {} if (!d || !d.c || !d.iv || done || mySid !== sid) return;
      try {
        const plain = new TextDecoder().decode(await crypto.subtle.decrypt({ name: 'AES-GCM', iv: unb64(d.iv) }, key, unb64(d.c)));
        const rec = JSON.parse(plain), u = JSON.parse(rec.value);
        if (!u || !u.uid || u.uid !== d.by || u.apiKey !== FB_KEY || !u.stsTokenManager || !u.stsTokenManager.refreshToken) throw new Error('bad');
        st.innerHTML = '<b style="color:var(--gr)">تم ✓ جاري تسجيل الدخول…</b>'; done = true; clearInterval(t); try { es.close(); } catch (e) {}
        await fetch(`${RTDB}/qr/${sid}.json`, { method: 'DELETE' }).catch(() => {});
        try { for (let i = localStorage.length - 1; i >= 0; i--) { const k = localStorage.key(i); if (k && k.startsWith('firebase:authUser:') && k.endsWith(':[DEFAULT]')) localStorage.removeItem(k); } } catch (e) {}
        if (!(await authRestore({ store: 'ls', key: `firebase:authUser:${FB_KEY}:[DEFAULT]`, value: JSON.stringify(u) }))) throw new Error('save');
        await authRestore({ store: 'idb', key: `firebase:authUser:${FB_KEY}:[DEFAULT]`, value: JSON.stringify(u) }).catch(() => {});   // whichever place Firebase looks first
        setTimeout(() => { location.hash = 'store'; location.reload(); }, 400);
      } catch (e) { if (!done) st.textContent = 'ما قدرنا نكمّل تسجيل الدخول، امسح الكود مرة ثانية'; }
    });
  };
  start();
}
function gateBuild() {
  const g = $('#gate'), box = $('#gbox'); if (!g || !box || g.querySelector('.pg-gtop')) return;
  const topb = document.createElement('div'); topb.className = 'pg-gtop';
  topb.innerHTML = `<span class="pg-gbrand"><img src="img/brand/gems-icon.png" alt=""><img src="img/brand/gems-text.png" alt="PREMIUM GEMS"></span><span class="pg-hub"><span>OPERATIONAL</span><span>COMMAND</span><span>TERMINAL</span></span>
    <span class="pg-gst"><i></i>SYSTEM ONLINE // SECURE CONNECTION</span>`;
  const pick = document.createElement('div'); pick.className = 'pg-pick';
  pick.innerHTML = `<div class="pg-ptitle"><h1>SELECT PROFILE</h1><p>CHOOSE A PROFILE TO DEPLOY OR SIGN IN</p></div><div class="pg-acclim"></div><div class="pg-accs"></div>
    <div class="pg-cred"><div class="pg-credh">CREDENTIALS VERIFICATION // SIGN IN</div></div>`;
  g.prepend(topb); box.before(pick); pick.querySelector('.pg-cred').appendChild(box);
  const qb = document.createElement('button'); qb.type = 'button'; qb.className = 'pg-qrbtn'; qb.innerHTML = `${QR_IC}<span><b>SIGN IN WITH PHONE // QR</b><small>امسح الكود من تطبيق Premium Games على جوالك</small></span>`;
  qb.onclick = qrSignIn; pick.querySelector('.pg-cred').after(qb);
  const foot = document.createElement('div'); foot.className = 'pg-gfoot'; foot.textContent = `TERMINAL: SECURE // CLIENT VER. ${isApp && P.version || 'WEB'} // LAUNCHER SUBSYSTEM ACTIVE`; g.appendChild(foot);
  const mode = m => { const b = box.querySelector(`.seg [data-m="${m}"]`); if (b) b.click(); };
  mode('login'); setTimeout(() => mode('login'), 1200);
  gateCards(); new MutationObserver(() => { if (!g.hidden) gateCards(); }).observe(g, { attributes: true, attributeFilter: ['hidden'] });
}

const CSS = `
.pg-qrbtn{width:420px;max-width:100%;margin-top:14px;display:flex;align-items:center;gap:14px;padding:12px 16px;border:1.5px solid #3a434d;border-radius:8px;background:#11161c;color:#e9edf1;font-family:inherit;cursor:pointer;text-align:left;position:relative;transition:border-color .15s,background .15s}
.pg-qrbtn:hover{border-color:#c9d1d9;background:#151b22}.pg-qrbtn::after{content:'';position:absolute;right:-1.5px;bottom:-1.5px;width:9px;height:9px;background:linear-gradient(135deg,transparent 50%,var(--am,#f2b33d) 50%)}
.pg-qrbtn .ic{width:30px;height:30px}.pg-qrbtn span{display:flex;flex-direction:column;gap:3px}.pg-qrbtn b{font-size:15px;letter-spacing:.04em}.pg-qrbtn small{font:400 12.5px 'Readex Pro',system-ui,sans-serif;color:#8d98a3;direction:rtl;text-align:left}
#pgQr{position:fixed;inset:0;z-index:9999;background:rgba(3,5,8,.78);display:grid;place-items:center;direction:ltr;animation:pgIn .2s ease-out}
.pg-qrc{position:relative;width:min(420px,92vw);background:linear-gradient(#141a21,#0d1116);border:1.5px solid #3a434d;border-radius:12px;padding:24px;display:flex;flex-direction:column;align-items:center;gap:16px;box-shadow:0 20px 70px rgba(0,0,0,.7)}
.pg-qcn{position:absolute;width:18px;height:18px;border-color:#9aa6b2;border-style:solid;border-width:0}.pg-qcn.a{top:10px;left:10px;border-top-width:2px;border-left-width:2px}.pg-qcn.b{top:10px;right:10px;border-top-width:2px;border-right-width:2px}.pg-qcn.c{bottom:10px;left:10px;border-bottom-width:2px;border-left-width:2px}.pg-qcn.d{bottom:10px;right:10px;border-bottom-width:2px;border-right-width:2px}
.pg-qrh{display:flex;align-items:center;gap:10px;font-size:19px;letter-spacing:.04em}.pg-qrh .ic{width:26px;height:26px}
.pg-qrbox{width:260px;height:260px;border-radius:10px;background:#fff;display:grid;place-items:center;position:relative;overflow:hidden}.pg-qrbox canvas{width:252px;height:252px;opacity:0;transition:opacity .25s;image-rendering:pixelated}.pg-qrbox.on canvas{opacity:1}
.pg-qrsp{position:absolute;width:34px;height:34px;border:3px solid #cfd6dd;border-top-color:#07090c;border-radius:50%;animation:pgSpin .8s linear infinite}.pg-qrbox.on .pg-qrsp{display:none}@keyframes pgSpin{to{transform:rotate(360deg)}}
.pg-qrs{margin:0;padding:0 22px 0 0;direction:rtl;font:400 14px/1.9 'Readex Pro',system-ui,sans-serif;color:#c9d1d9;align-self:stretch}.pg-qrs b{color:#fff}
.pg-qrst{font:400 13.5px 'Readex Pro',system-ui,sans-serif;color:#8d98a3;direction:rtl}.pg-qrst b{color:#e9edf1}
body.pg-shell{--gr:#3fd46a;--am:#f2b33d;--rd:#e0443a;background:#07090c!important;color:#e9edf1;font-family:'Saira Stencil One','Readex Pro',system-ui,sans-serif}
body.pg-shell header.top,body.pg-shell footer.foot,body.pg-shell #hero,body.pg-shell #pgDock{display:none!important}
.pg-shell .ic{width:22px;height:22px;flex:0 0 auto}
#pgTop,#pgSide,#pgView,.pg-gtop,.pg-pick,.pg-gfoot{direction:ltr}
#pgTop{position:fixed;top:0;left:0;right:0;height:68px;z-index:70;display:flex;align-items:center;background:linear-gradient(#0b0e12,#090c10);border-bottom:1px solid #1d242c;padding-left:18px;-webkit-app-region:drag}
#pgTop a,#pgTop button,#pgTop .bell{-webkit-app-region:no-drag}
.pg-brand{display:flex;align-items:center;gap:10px;text-decoration:none}.pg-brand .pg-bi{height:44px}.pg-brand .pg-bt{height:30px}
.pg-hub{display:flex;flex-direction:column;justify-content:center;margin-left:22px;padding:0 10px;border-left:1.5px solid #4a535d;border-right:1.5px solid #4a535d;font-size:11px;line-height:1.25;font-weight:500;color:#8b96a1;letter-spacing:.04em;height:30px}
.pg-tabs{display:flex;height:100%;margin-left:30px}.pg-tabs button{display:flex;align-items:center;gap:10px;padding:0 22px;background:none;border:0;border-left:1px solid transparent;border-right:1px solid transparent;color:#e8edf2;cursor:pointer;height:100%;position:relative;font-family:inherit}
.pg-tabs button img{height:30px}.pg-tabs button b{font-size:15px;line-height:1.08;font-weight:700;text-align:left;letter-spacing:.02em}
.pg-tabs button.on{background:linear-gradient(#1a2028,#141920);border-color:#2b333c}.pg-tabs button.on::after{content:'';position:absolute;left:0;right:0;bottom:0;height:2px;background:#9aa6b2}
body.pg-eng .pg-tabs button.on{background:linear-gradient(#2a2416,#191710)}
.pg-tr{margin-left:auto;display:flex;align-items:center;gap:18px;height:100%}body.pg-app .pg-tr{padding-right:150px}body:not(.pg-app) .pg-tr{padding-right:24px}
.pg-online{display:flex;align-items:center;gap:6px;border:1.5px solid var(--gr);color:var(--gr);border-radius:5px;padding:3px 9px;font-size:12.5px;font-weight:700;letter-spacing:.04em;background:rgba(63,212,106,.07)}.pg-online i{width:8px;height:8px;border-radius:50%;background:var(--gr)}
.pg-online.off{color:#9aa3ad;border-color:#4a535d}.pg-mus{display:grid;place-items:center;width:34px;height:30px;margin-right:10px;border:1.5px solid #3a434d;border-radius:5px;background:transparent;color:#d9dee3;cursor:pointer;transition:border-color .2s,color .2s}.pg-mus:hover{border-color:#cfd5db}.pg-mus.off{color:#7d8792}.pg-mus .ic{width:18px;height:18px}.pg-musvol{width:170px;accent-color:#e3a73a;vertical-align:middle}.pg-musv{display:inline-block;width:44px;text-align:right;margin-left:8px;font-variant-numeric:tabular-nums}.pg-online.off i{background:#6b7480}
.pg-bellslot .bell{display:block!important;position:relative}.pg-bellslot .bellbtn{border:0;font-size:0;width:30px;height:30px;cursor:pointer;background:center/23px no-repeat url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='%23d8dee4'%3E%3Cpath d='M12 2a6 6 0 0 0-6 6v5l-2 3h16l-2-3V8a6 6 0 0 0-6-6Zm-2 17a2 2 0 0 0 4 0Z'/%3E%3C/svg%3E")}
.pg-bellslot .bellbtn .nb{font-size:10px}.pg-bellslot .belllist{right:0;left:auto;direction:rtl}.pg-sep{width:1px;height:28px;background:#2e3740}
#pgSide{position:fixed;top:68px;left:0;bottom:0;width:220px;z-index:50;background:#0c1015;border-right:1px solid #1d242c;padding:26px 20px 18px;display:flex;flex-direction:column;overflow:auto}
.pg-sh{font-size:12.5px;font-weight:500;color:#8d98a3;letter-spacing:.06em;margin:0 0 10px}.pg-sl{height:1px;background:#252d36;margin:16px 0 18px}
.pg-ni{display:flex;align-items:center;gap:14px;padding:11px 12px;color:#e6eaee;text-decoration:none;border:1.5px solid transparent;border-radius:6px;font-size:15.5px;font-weight:600;letter-spacing:.03em;position:relative;margin-bottom:4px}
.pg-ni span{white-space:nowrap}.pg-ni:hover{background:#151b22}.pg-ni.on{border-color:#c9d1d9;background:#10151b}.pg-ni.on::after,.pg-op::after{content:'';position:absolute;right:-1.5px;bottom:-1.5px;width:9px;height:9px;background:linear-gradient(135deg,transparent 50%,var(--am) 50%)}
.pg-sfoot{margin-top:auto;display:flex;flex-direction:column;gap:12px}
.pg-op{display:flex;align-items:center;gap:12px;padding:11px 12px;border:1.5px solid #c9d1d9;border-radius:6px;color:#fff;text-decoration:none;font-size:14.5px;font-weight:600;letter-spacing:.03em;position:relative}.pg-op b{font-weight:600}.pg-op>span{white-space:nowrap;overflow:hidden;text-overflow:ellipsis;min-width:0}
.pg-stor{font-size:12px;font-weight:500;color:#97a2ad;letter-spacing:.04em}
.pg-pc{display:flex;border:1.5px solid #3b4550;border-radius:6px;overflow:hidden;height:32px}.pg-pc>*{flex:1;display:grid;place-items:center;background:none;border:0;color:#dfe5ea;font-family:inherit;font-size:12.5px;font-weight:600;letter-spacing:.05em;cursor:pointer;text-decoration:none}
.pg-pc>.on{background:linear-gradient(100deg,#2a333d 84%,transparent 84%);color:#fff}
.pg-out{display:flex;align-items:center;justify-content:center;gap:8px;height:34px;border:1.5px solid var(--rd);border-radius:6px;background:linear-gradient(#3a1512,#26100e);color:#ff6a5e;font-family:inherit;font-size:13.5px;font-weight:700;letter-spacing:.05em;cursor:pointer}.pg-out[hidden]{display:none}.pg-out .ic{width:18px;height:18px}
body.pg-shell #main{max-width:none!important;margin:68px 0 0 220px!important;padding:26px 34px 40px!important;width:auto!important;position:relative;min-height:calc(100vh - 68px)}
body.pg-shell .updbar{margin:68px 0 0 220px;background:#17140b!important;color:#f2c46a!important;border-bottom:1px solid #4a3a1a;font-family:'Readex Pro',system-ui,sans-serif}body.pg-shell .updbar a{color:#fff!important}body.pg-shell:has(.updbar) #main{margin-top:0!important}
body.pg-shell.pg-custom #main>section.view{display:none!important}#pgView{display:none;padding:0!important;margin:0!important;border:0!important;background:none!important}body.pg-custom #pgView{display:block}
.pg-head{display:flex;align-items:center;justify-content:space-between;border-bottom:1px solid #2a333d;padding:2px 0 14px;margin-bottom:22px;direction:ltr}
.pg-head h1{margin:0;font-size:21px;font-weight:600;letter-spacing:.02em;color:#fff;display:flex;align-items:center;gap:10px;font-family:inherit}.pg-head h1 i{font-style:normal;font-weight:500;color:#a7b1bb}.pg-head h1 .tri{font-size:13px;color:#d5dbe0}
.pg-hr{margin-left:auto;margin-right:16px;font-size:13px;font-weight:500;color:#a2acb6;letter-spacing:.03em}.pg-corner{color:#9aa4ae;display:flex}.pg-corner .ic{width:24px;height:24px}
.pg-bar{display:flex;align-items:center;gap:14px;margin:0 0 22px;direction:ltr}.pg-chips{display:flex;gap:10px;flex-wrap:wrap}
.pg-chip{height:34px;padding:0 13px;border:1.5px solid #3a4550;border-radius:5px;background:#12171d;color:#dde3e8;font-family:inherit;font-size:14px;font-weight:600;letter-spacing:.04em;cursor:pointer}.pg-chip.on{border-color:var(--am);color:#fff;background:rgba(242,179,61,.1)}
.pg-search{margin-left:auto;display:flex;align-items:center;gap:10px;width:min(390px,32%);height:38px;border:1.5px solid #3a4550;border-radius:6px;background:#0d1116;padding:0 12px;color:#9aa4ae}.pg-search.wide{width:auto;flex:1;margin-left:0}
.pg-search input{flex:1;min-width:0;background:none;border:0;outline:0;color:#eef2f5;font-family:inherit;font-size:14px;font-weight:500;letter-spacing:.04em;padding:0}
/* the store's cards */
body.pg-shell section[data-view="store"]>*:not(.pg-head):not(.pg-storebar):not(#pgCards){display:none!important}
body.pg-shell #soonSec>.sec-h,body.pg-shell #soonSec .soonchips{display:none!important}
body.pg-shell section[data-view="store"]:not([hidden]){display:block!important;padding-bottom:0!important}
#pgCards{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:22px;direction:ltr;align-content:start;overflow-y:auto;overscroll-behavior:contain;--pg-row:200px}
#pgCards .card{height:var(--pg-row)}body.pg-shell #pgCards .card .art{aspect-ratio:auto!important;height:calc(var(--pg-row) - 52px)!important;flex:none;overflow:hidden}
body.pg-shell #pgCards .card .art>canvas{position:absolute!important;inset:0!important;width:100%!important;height:100%!important;object-fit:cover}
/* the game art is drawn for the screen's sharpness (bigger than its box on a scaled screen): it always fills its box, never just a corner of it */
body.pg-shell #gameView .banner>canvas{position:absolute!important;inset:0!important;width:100%!important;height:100%!important;object-fit:cover;display:block}.pg-soonc{cursor:pointer}.pg-soont{color:#f2b33d!important}
body.pg-shell section[data-view="store"]>.pg-storebar{margin-bottom:22px}
body.pg-shell #grid,body.pg-shell #soonSec,body.pg-shell .soongrid{display:contents!important}
body.pg-shell .soongrid .art svg text{display:none}.pg-sart{position:absolute;inset:0;width:100%!important;height:100%!important;object-fit:cover;z-index:1}.pg-hg{display:inline-block;width:14px;height:15px;background:center/contain no-repeat url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24' fill='none' stroke='%23f2b33d' stroke-width='2' stroke-linecap='round'%3E%3Cpath d='M7 3h10M7 21h10M8 3c0 5 8 5 8 9s-8 4-8 9M16 3c0 5-8 5-8 9s8 4 8 9'/%3E%3C/svg%3E")}

body.pg-shell #grid .card,body.pg-shell .soongrid .card{display:flex!important;flex-direction:column;border:1.5px solid #333d48!important;border-radius:7px!important;background:#121820!important;overflow:hidden;box-shadow:none!important;transform:none!important;text-decoration:none;color:#fff;padding:0!important}
body.pg-shell #grid .card[hidden],body.pg-shell .soongrid .card[hidden]{display:none!important}
body.pg-shell #grid .card:hover,body.pg-shell .soongrid .card:hover{border-color:#6a7783!important}
body.pg-shell #grid .card .art,body.pg-shell .soongrid .card .art{position:relative;aspect-ratio:2.65/1;height:auto!important;border-radius:0!important;margin:0!important}
body.pg-shell #grid .card .art>:is(canvas,img,svg):not(.ic),body.pg-shell .soongrid .card .art>svg:not(.ic){width:100%!important;height:100%!important;object-fit:cover;display:block}
body.pg-shell #grid .card .body,body.pg-shell .soongrid .card .body,body.pg-shell .soongrid .soonbadge{display:none!important}
.pg-cbar{display:flex;align-items:center;justify-content:space-between;gap:10px;padding:0 18px;height:52px;border-top:1px solid #2a333d;background:linear-gradient(#141b23,#10161c)}
.pg-cbar b{font-size:19px;font-weight:600;letter-spacing:.02em;color:#fff;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.pg-cbar span{font-size:18px;font-weight:600;color:#fff;white-space:nowrap}
.pg-badge{position:absolute!important;top:12px!important;left:12px!important;right:auto!important;bottom:auto!important;width:auto!important;height:auto!important;min-height:0!important;max-height:none!important;line-height:1.3!important;margin:0!important;transform:none!important;display:flex;align-items:center;gap:7px;padding:4px 10px;border-radius:5px;font-size:14px;font-weight:600;letter-spacing:.03em;background:rgba(9,13,17,.82);z-index:2}
.pg-badge i{width:9px;height:9px;border-radius:50%;background:currentColor}.pg-badge.avail,.pg-badge.inst{color:var(--gr);border:1.5px solid var(--gr)}.pg-badge.update{color:var(--am);border:1.5px solid var(--am)}
.pg-badge.soon{color:var(--am);border:1.5px solid var(--am)}.pg-badge.soon .ic{width:15px;height:15px}.pg-badge.studio{color:#fff;border:1.5px solid #59636e}.pg-badge.studio img{height:17px}
body.pg-shell #soonMore{display:block;margin:0 auto;justify-self:center;border:1.5px solid #3a4550;background:#12171d;color:#dfe5ea;border-radius:6px;font-family:inherit;font-weight:600;letter-spacing:.05em}
/* panels, rows, buttons */
.pg-two{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.75fr);gap:42px}
.pg-panel{border:1.5px solid #2d363f;border-radius:10px;background:linear-gradient(#10151a,#0c1014);padding:22px 26px;position:relative}
.pg-panel h3{margin:0 0 20px;font-size:21px;font-weight:600;letter-spacing:.02em;display:flex;align-items:center;gap:10px;border-bottom:1px solid #262f38;padding-bottom:16px}.pg-panel h3 i{font-style:normal;font-weight:500;color:#a7b1bb}.pg-panel h3 .pg-corner{margin-left:auto}
.pg-cat{display:flex;align-items:center;gap:16px;width:100%;text-align:left;padding:13px 18px;margin-bottom:14px;border:1.5px solid #333d47;border-radius:6px;background:#141a21;color:#fff;cursor:pointer;position:relative;font-family:inherit}
.pg-cat.on{background:#1b222b;border-color:#3d4752}.pg-cat.on::before{content:'';position:absolute;left:-1.5px;top:-1.5px;bottom:-1.5px;width:5px;border-radius:5px 0 0 5px;background:var(--am)}
.pg-cat .ic{width:32px;height:32px;color:#d8dee3}.pg-cat b{display:block;font-size:19px;font-weight:600;letter-spacing:.02em}.pg-cat small{display:block;font-size:15px;color:#a8b2bc;margin-top:2px}
.pg-pfoot{display:flex;align-items:center;justify-content:space-between;gap:10px;border-top:1px solid #262f38;margin-top:22px;padding-top:16px;font-size:13.5px;font-weight:500;color:#9aa5af;letter-spacing:.03em}.pg-pfoot>span:last-child{display:flex;gap:14px}
.pg-grp{display:flex;align-items:center;gap:14px;font-size:16px;font-weight:500;color:#c3cbd2;letter-spacing:.03em;margin:20px 0 10px}.pg-grp::after{content:'';flex:1;height:1px;background:#2a333c}
.pg-row{display:flex;align-items:center;justify-content:space-between;gap:16px;padding:9px 0}.pg-row>div:first-child span{font-size:16px;font-weight:500;letter-spacing:.02em;color:#e8ecef}.pg-row small{display:block;color:#9aa5af;font-size:14px;margin-top:2px}
.pg-row>div:last-child{display:flex;align-items:center;gap:10px;flex-wrap:wrap;justify-content:flex-end}
.pg-tg{display:flex;align-items:center;gap:6px;height:30px;padding:0 10px 0 6px;border:1.5px solid #3b4550;border-radius:16px;background:#141a20;color:#8d98a3;font-family:inherit;font-size:13px;font-weight:700;cursor:pointer}
.pg-tg i{width:18px;height:18px;border-radius:50%;background:#59636e}.pg-tg.on{border-color:var(--gr);color:var(--gr);background:rgba(63,212,106,.08);flex-direction:row-reverse;padding:0 6px 0 10px}.pg-tg.on i{background:var(--gr)}.pg-tg:disabled{opacity:.5}
.pg-sel,.pg-path{display:inline-flex;align-items:center;gap:8px;height:36px;padding:0 14px;border:1.5px solid #3b4550;border-radius:6px;background:#0f1419;color:#e5e9ed;font-size:14.5px;font-weight:500;letter-spacing:.02em}.pg-sel .ic{width:16px;height:16px}
.pg-path{overflow:hidden;text-overflow:ellipsis;white-space:nowrap;max-width:420px;flex:1;min-width:0}
.pg-seg{height:32px;padding:0 12px;border:1.5px solid #3b4550;background:#12171d;color:#cfd6dc;font-family:inherit;font-size:13px;font-weight:600;border-radius:5px;cursor:pointer}.pg-seg.on{border-color:var(--gr);color:var(--gr)}
.pg-lim{font-size:14.5px;font-weight:600;color:#e4e9ed}input#pgLim{width:220px;accent-color:#e9edf1}
.pg-btnd,.pg-btnw{display:inline-flex;align-items:center;justify-content:center;gap:9px;height:40px;padding:0 18px;border-radius:6px;font-family:inherit;font-size:15.5px;font-weight:600;letter-spacing:.03em;cursor:pointer;text-decoration:none;white-space:nowrap}
.pg-btnd{border:1.5px solid #3e4853;background:#161c23;color:#f1f4f6}.pg-btnd:hover{border-color:#6b7783}.pg-btnd:disabled,.pg-btnw:disabled{opacity:.45;cursor:default}.pg-btnd .ic,.pg-btnw .ic{width:19px;height:19px}
.pg-btnw{border:1.5px solid #fff;background:#f3f5f7;color:#0c1015;position:relative}.pg-btnw::after{content:'';position:absolute;right:-1.5px;bottom:-1.5px;width:9px;height:9px;background:linear-gradient(135deg,transparent 50%,var(--am) 50%)}.pg-btnw.big{width:100%;height:58px;font-size:21px;margin:14px 0}
.pg-note{border:1.5px solid #4a3a1a;background:rgba(242,179,61,.07);color:#f2c46a;padding:10px 14px;border-radius:6px;font-size:13.5px;font-weight:600;letter-spacing:.03em;margin-bottom:10px}.pg-note a{color:#fff}.pg-note.big{font-size:17px;padding:20px}
.pg-pill{display:inline-flex;align-items:center;gap:7px;height:26px;padding:0 10px;border-radius:5px;font-size:13.5px;font-weight:600;letter-spacing:.03em;white-space:nowrap}.pg-pill i{width:9px;height:9px;border-radius:50%;background:currentColor}.pg-pill .ic{width:15px;height:15px}
.pg-pill.g{color:var(--gr);border:1.5px solid var(--gr);background:rgba(63,212,106,.07)}.pg-pill.a{color:var(--am);border:1.5px solid var(--am);background:rgba(242,179,61,.07)}.pg-pill.n{color:#d5dbe0;border:1.5px solid #4a5560;background:rgba(10,14,18,.6)}.pg-pill.big{height:34px;font-size:15.5px;padding:0 13px}
.pg-empty{color:#9aa5af;font-size:14.5px;font-weight:500;letter-spacing:.04em}.pg-empty a{color:#fff}
/* library */
.pg-lib{display:grid;grid-template-columns:minmax(440px,1.3fr) minmax(0,1.7fr);gap:26px;border-top:1px solid #262f38;padding-top:26px}
.pg-sub{font-size:18px;font-weight:600;letter-spacing:.02em;border-bottom:1px solid #262f38;padding-bottom:10px;margin-bottom:14px}.pg-sub i{font-style:normal;font-weight:500;color:#a7b1bb}
.pg-libitems{display:flex;flex-direction:column;gap:14px;max-height:calc(100vh - 330px);overflow:auto;padding-right:6px}
.pg-libitems.sq{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:14px;align-content:start}
.pg-li{display:flex;gap:20px;align-items:center;width:100%;box-sizing:border-box;padding:14px 18px;border:1.5px solid #2f3842;border-radius:8px;background:#121820;color:#fff;cursor:pointer;text-align:left;position:relative;font-family:inherit;flex:0 0 auto;transition:transform .18s ease,opacity .18s ease,border-color .15s}
.pg-li.on{border-color:#3d4852;background:#171e26}.pg-li.on::before{content:'';position:absolute;left:-1.5px;top:-1.5px;bottom:-1.5px;width:5px;border-radius:8px 0 0 8px;background:var(--am)}
.pg-th{width:200px;height:112px;border-radius:6px;overflow:hidden;flex:0 0 auto;border:1px solid #2c353e;background:#0d1116;position:relative}.pg-th>*{width:100%;height:100%;object-fit:cover;display:block}.pg-th>.pg-ph{position:absolute;inset:0}
.pg-lt{display:flex;flex-direction:column;gap:8px;min-width:0}.pg-lt b{font-size:24px;font-weight:600;letter-spacing:.02em;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.pg-lt small{color:#a6b0ba;font-size:15px;font-weight:500;letter-spacing:.03em}.pg-lt .pg-pill{align-self:flex-start}
.pg-lempty{min-height:142px;justify-content:center;border:1.5px dashed #2c343d;background:repeating-linear-gradient(45deg,#0c1015 0 10px,#0e1318 10px 20px);cursor:default}.pg-lempty span{color:#59636d;font-size:14px;font-weight:600;letter-spacing:.12em}
.pg-lsq{flex-direction:column;align-items:stretch;gap:12px;padding:12px}.pg-lsq .pg-th{width:100%;height:auto;aspect-ratio:16/9}.pg-lsq .pg-lt b{font-size:18px}.pg-lempty.pg-lsq{min-height:0;aspect-ratio:16/12}
.pg-li.over{border-color:var(--am)!important;border-style:solid!important;transform:scale(.98)}.pg-li.lifting{opacity:.3}
.pg-lbar{display:flex;gap:12px;align-items:center;margin-left:auto;flex:0 1 460px;justify-content:flex-end}.pg-lbar .pg-search{margin-left:0;width:auto;flex:1 1 auto;max-width:390px}.pg-lv{width:44px;height:44px;border:1.5px solid #2f3842;border-radius:7px;background:#121820;color:#dfe5ea;cursor:pointer;display:grid;place-items:center}.pg-lv:hover{border-color:#6a7783}.pg-lv .ic{width:22px;height:22px}
.pg-licp{margin-top:26px}.pg-licp h3 i{font-style:normal;color:#a7b1bb;font-family:'Readex Pro',sans-serif}
.pg-lmix{grid-template-columns:minmax(380px,1fr) minmax(0,2fr)}.pg-libtop{display:flex;flex-direction:column;gap:10px}.pg-libtop .pg-li{padding:10px 14px;gap:16px}.pg-libtop .pg-th{width:150px;height:84px}.pg-libtop .pg-lt b{font-size:20px}.pg-libtop .pg-lt small{font-size:13.5px}
.pg-lhero{position:relative;border:1.5px solid #2d363f;border-radius:10px;overflow:hidden;background:#0c1014;min-height:420px}.pg-lhpic{position:absolute;inset:0}.pg-lhpic>*{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-lhfade{position:absolute;inset:0;background:linear-gradient(90deg,rgba(8,11,14,.92) 0%,rgba(8,11,14,.6) 45%,rgba(8,11,14,0) 75%),linear-gradient(0deg,rgba(8,11,14,.85),rgba(8,11,14,0) 55%)}
.pg-lhtop{position:absolute;top:16px;right:16px}.pg-lhbody{position:absolute;left:26px;right:26px;bottom:24px;display:flex;flex-direction:column;gap:14px}.pg-lhbody h2{margin:0;font-size:clamp(34px,3.6vw,60px);line-height:1;font-weight:800;text-shadow:0 2px 14px rgba(0,0,0,.6)}.pg-lhbody .pg-lsub{margin:0}
.pg-lallh{margin-top:24px}.pg-libitems.mx{display:grid;grid-template-columns:repeat(auto-fill,minmax(150px,1fr));gap:12px;align-content:start;max-height:max(300px,calc(100vh - 720px))}
.pg-lmx{padding:8px;gap:8px;aspect-ratio:1/1;justify-content:flex-start}.pg-lmx .pg-th{aspect-ratio:16/11}.pg-lmx .pg-lt{gap:3px}.pg-lmx .pg-lt b{font-size:14.5px}.pg-lmx .pg-lt small{font-size:11.5px}.pg-lempty.pg-lmx{aspect-ratio:1/1;align-items:center;justify-content:center;border-style:solid;background:#10151b}.pg-lplus{color:#7d8893!important;font-size:46px!important;font-weight:300!important;letter-spacing:0!important;line-height:1}
.pg-lhint{display:block;font-style:normal;color:#6f7a85;font-size:13px;margin-top:4px}
.pg-libdet{border:1.5px solid #2d363f;border-radius:10px;min-height:560px;position:relative;background:#0c1014;max-height:calc(100vh - 290px);overflow:auto}
.pg-ldet{display:flex;flex-direction:column;gap:18px;padding:24px 26px 30px}
.pg-lpic{position:relative;width:88%;margin-left:auto;aspect-ratio:16/9;border-radius:8px;overflow:hidden;border:1px solid #2c353e;background:#0d1116}.pg-lpic>.pg-art,.pg-lpic>svg,.pg-lpic>.pg-noart{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-lpic>.pg-ph{position:absolute;inset:0}.pg-lpic>.pg-pill{position:absolute;top:14px;right:14px}
.pg-lhead h2{margin:10px 0 0;font-size:clamp(34px,3.4vw,54px);line-height:1;font-weight:800;letter-spacing:.01em}.pg-lsub{margin:8px 0 0;font-size:18px;font-weight:500;color:#cfd6dc;direction:rtl;text-align:left}
.pg-dev{display:flex;align-items:center;gap:14px;font-size:14.5px;font-weight:500;color:#d6dce1;letter-spacing:.03em}.pg-dev img{height:40px}.pg-dev b{display:block;color:#fff;font-weight:600}
.pg-stats{display:flex;flex-wrap:wrap;row-gap:10px}.pg-stats>div{padding:0 26px;border-left:1px solid #4a545e}.pg-stats>div:first-child{padding-left:0;border-left:0}.pg-stats small{display:block;color:#b9c2ca;font-size:14.5px;font-weight:500}.pg-stats b{font-size:20px;font-weight:600}
.pg-acts{display:flex;gap:14px}.pg-acts .pg-btnw,.pg-acts .pg-btnd{height:52px;font-size:20px;padding:0 24px}.pg-fav.on{color:var(--am);border-color:var(--am)}
.pg-ltext{border-top:1px solid #262f38;padding-top:18px;color:#fff;font-family:'Readex Pro',system-ui,sans-serif;font-size:17px;line-height:1.85;text-align:right}
.pg-ltext p{margin:0 0 12px;color:#fff}.pg-ltext .pg-ltag{font-size:20px;font-weight:600}.pg-ltext ul{margin:6px 0 14px;padding:0 22px 0 0}.pg-ltext li{margin:4px 0;color:#fff}
.pg-ltags{display:flex;gap:8px;flex-wrap:wrap;justify-content:flex-end}.pg-ltags span{border:1px solid #4a545e;border-radius:999px;padding:3px 12px;font-size:14px;color:#fff}
/* tools */
.pg-tools{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:20px}.pg-tool{display:flex;flex-direction:column;gap:8px;padding:22px;border:1.5px solid #2f3842;border-radius:8px;background:#121820;color:#fff;text-decoration:none}
.pg-tool:hover{border-color:#6a7783}.pg-tool .ic{width:34px;height:34px;color:#d9dfe4}.pg-tool b{font-size:19px;font-weight:600;letter-spacing:.03em}.pg-tool small{color:#a3adb7;font-size:15px}
/* profile */
.pg-pcard{text-align:center}.pg-avb{width:190px;height:190px;margin:10px auto 22px;border-radius:50%;border:4px solid #4b5560;position:relative;display:grid;place-items:center;background:#1a2129}
.pg-avb .av{width:100%!important;height:100%!important;border-radius:50%!important;font-size:64px!important;display:grid!important;place-items:center;overflow:hidden}.pg-avb>.ic{width:90px;height:90px}
.pg-aimg{width:100%;height:100%;border-radius:50%;object-fit:cover;display:block}.pg-avacts{display:flex;gap:10px;justify-content:center;margin:-8px 0 8px}.pg-avacts .pg-btnd{height:38px;font-size:14px;padding:0 14px}.pg-avmsg{min-height:18px;margin:0 0 6px;color:#c9d1d9;font-size:13px}.pg-opi{display:inline-grid;place-items:center;width:26px;height:26px;flex:0 0 auto}.pg-opi>.ic{width:22px;height:22px}
.pg-avb>i{position:absolute;right:8px;bottom:8px;width:34px;height:34px;border-radius:50%;background:#6b7480;border:4px solid #0f1418}.pg-avb>i.on{background:var(--gr)}
.pg-pcard h2{margin:0;font-size:36px;font-weight:800;letter-spacing:.01em}.pg-pcard>p{margin:4px 0 22px;color:#aab4bd;font-size:17px;font-weight:500;letter-spacing:.03em}
.pg-kv{border-top:1px solid #2a333c;padding-top:18px;text-align:left}.pg-kv>div{display:flex;justify-content:space-between;padding:7px 0;font-size:16px;font-weight:500}.pg-kv span{color:#a6b0ba}.pg-kv b{font-weight:600}
.pg-pcard .pg-btnw{margin-top:18px;width:100%}
.pg-acctp #pgAcctSlot{display:flex;flex-direction:column;gap:14px;direction:rtl;text-align:right;font-family:'Readex Pro',system-ui,sans-serif}
/* engine */
.pg-eng2{grid-template-columns:minmax(0,1.45fr) minmax(0,1fr)}
.pg-plist{display:flex;flex-direction:column;gap:14px;max-height:calc(100vh - 330px);overflow:auto;padding-right:4px}
.pg-proj{display:flex;border:1.5px solid #333d47;border-radius:8px;background:#131920;overflow:hidden}.pg-proj.on{border-color:#e9edf1}
.pg-pth{width:290px;min-height:170px;flex:0 0 auto;background:#0e1318;display:grid;place-items:center;border-right:1px solid #2a333c}.pg-pth img{width:100%;height:100%;object-fit:cover}.pg-pth img.ph{width:90px;height:auto;opacity:.35;object-fit:contain}
.pg-pi{flex:1;padding:18px 22px;display:flex;flex-direction:column;gap:10px;min-width:0}.pg-pi h4{margin:0;font-size:26px;font-weight:700;letter-spacing:.02em}.pg-pi p{margin:0;color:#a7b1bb;font-size:15.5px;font-weight:500;letter-spacing:.02em}.pg-pi p b{color:#e6eaee;font-weight:500}
.pg-pb{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-top:auto;flex-wrap:wrap}.pg-pb>span:last-child{display:flex;gap:10px}
.pg-box{border:1.5px solid #2d363f;border-radius:8px;background:#121820;padding:16px 20px;margin-bottom:14px}.pg-box h4{margin:0 0 10px;font-size:19px;font-weight:600;letter-spacing:.02em}.pg-box p{margin:6px 0;font-size:15.5px;font-weight:500;color:#c4ccd3}.pg-box p.m{color:#a7b1bb}
.pg-pathrow{display:flex;gap:10px;margin-bottom:10px}.pg-req{list-style:none;margin:0;padding:0;display:flex;flex-direction:column;gap:6px;font-size:15px;font-weight:500;color:#dfe5ea}.pg-req li{display:flex;align-items:center;gap:10px}.pg-req .ic{color:var(--gr);width:18px;height:18px}
.pg-lic{font-size:13px;font-weight:500;color:#97a2ad;letter-spacing:.03em}
/* a game's page */
body.pg-shell #gameView{direction:ltr;display:grid!important;grid-template-columns:minmax(0,1fr) minmax(340px,420px);gap:24px 34px;align-items:start}body.pg-shell #gameView[hidden]{display:none!important}
body.pg-shell #gameView p,body.pg-shell #gameView li,body.pg-shell #gameView dd,body.pg-shell #gameView .muted,body.pg-shell #gameView .gtitle{unicode-bidi:plaintext}
.pg-crumb{grid-column:1/-1;display:flex;align-items:center;gap:22px;border-bottom:1px solid #2a333d;padding-bottom:16px}.pg-crumb .pg-btnd{height:38px;font-size:15px}
.pg-cpath{font-size:21px;font-weight:500;color:#aab4bd;letter-spacing:.02em}.pg-cpath i{font-style:normal;margin:0 6px}.pg-cpath b{color:#fff;font-weight:600}
.pg-cid{border:1.5px solid #3a4550;border-radius:5px;padding:3px 10px;font-size:13.5px;font-weight:500;color:#b7c0c8;letter-spacing:.03em}
body.pg-shell #gameView>.banner{grid-column:1;grid-row:2;height:clamp(260px,27vw,400px);border:1.5px solid #333d48;border-radius:10px;margin:0}
body.pg-shell #gameView>.banner .shade{background:linear-gradient(90deg,rgba(6,9,12,.85),rgba(6,9,12,.2) 55%,rgba(6,9,12,0))!important}
body.pg-shell #gameView>.banner .cap{left:34px!important;right:auto!important;bottom:28px!important;text-align:left!important;direction:ltr}
body.pg-shell #gameView .banner .eyebrow{display:none}body.pg-shell #gameView .gtitle{font-family:'Saira Stencil One',sans-serif!important;font-weight:800!important;font-size:clamp(40px,4.4vw,66px)!important;letter-spacing:.01em;color:#fff;margin:0}
body.pg-shell #gameView .gtitle.ar{font-family:'Readex Pro','Reem Kufi',sans-serif!important}body.pg-shell #gameView .banner .muted{font-size:19px;color:#d9dfe4;margin-top:4px}
.pg-gstudio{position:absolute;top:22px;left:22px;display:flex;align-items:center;gap:14px;padding:10px 16px;border:1.5px solid #59636e;border-radius:7px;background:rgba(9,13,17,.78);z-index:2}.pg-gstudio img{height:38px}
.pg-gstudio b{display:block;font-size:20px;font-weight:600;color:#fff;letter-spacing:.02em}.pg-gstudio small{display:block;font-size:13.5px;color:#c4ccd3;letter-spacing:.03em}
.pg-gstate{position:absolute;top:26px;right:22px;z-index:2;background:rgba(9,13,17,.78)!important}
body.pg-shell #gameView>.gp{display:contents!important}
body.pg-shell #gameView .about{grid-column:1;grid-row:3;display:flex;flex-direction:column;gap:26px;direction:ltr}
body.pg-shell #gameView .about p{max-width:none!important;font-size:16.5px;line-height:1.65;color:#d7dde2;margin:0 0 6px;font-family:'Readex Pro',system-ui,sans-serif}
body.pg-shell #gameView .sec-h{display:flex;align-items:center;gap:10px;margin:0 0 12px!important;border:0}body.pg-shell #gameView .sec-h h2{display:none}
body.pg-shell #gameView .sec-h small{font-size:21px;font-weight:600;color:#fff;letter-spacing:.02em;opacity:1;font-family:'Saira Stencil One',sans-serif}
body.pg-shell #gameView .sec-h small::before{content:'';display:inline-block;width:18px;height:18px;margin-right:10px;vertical-align:-3px;border:1.5px solid #b9c2ca;border-radius:50%;box-shadow:inset 0 0 0 4px #07090c,inset 0 0 0 8px #b9c2ca}
body.pg-shell #gameView ul.feat{display:flex;flex-direction:row!important;flex-wrap:wrap;gap:12px;list-style:none;padding:0;margin:0}
body.pg-shell #gameView ul.feat li{width:auto!important;flex:0 0 auto;display:block!important;border:1.5px solid #3a4550;border-radius:5px;padding:5px 12px;background:#12171d;font-size:15px;color:#dfe5ea;font-family:'Readex Pro',system-ui,sans-serif}body.pg-shell #gameView ul.feat li::before{display:none}
body.pg-shell #gameView .reqs{display:grid;grid-template-columns:1fr 1fr;gap:0}body.pg-shell #gameView .reqs>dl{padding:0 30px!important;margin:0;border-left:1px solid #2f3842!important;direction:ltr!important;gap:6px 0!important}body.pg-shell #gameView .reqs>dl:first-child{padding-left:0!important;border-left:0!important}body.pg-shell #gameView .reqs dt:not(.rh)::after{content:':';margin-right:8px}body.pg-shell #gameView .reqs dt:not(.rh){color:#d7dde2!important}body.pg-shell #gameView .reqs dd{text-align:left}body.pg-shell #gameView dl.req dt.rh{margin-bottom:4px}
body.pg-shell #gameView dl.specs{display:grid;grid-template-columns:auto 1fr;gap:8px 16px;margin:0;font-size:15px;background:none;border:0;padding:0}
body.pg-shell #gameView dl.specs dt{color:#9aa5af;font-family:'Readex Pro',system-ui,sans-serif}body.pg-shell #gameView dl.specs dd{margin:0;color:#e8ecef}
body.pg-shell #gameView dl.req dd.rh{display:none}body.pg-shell #gameView dl.req dt.rh{font-size:16px;font-weight:600;color:#c6ced5;grid-column:1/-1}
.pg-gright{grid-column:2;grid-row:2/span 3;align-self:start;display:flex;flex-direction:column;gap:22px}
body.pg-shell #gameView .eds{gap:14px;border:1.5px solid #333d47;border-radius:10px;background:linear-gradient(#141a21,#0f1419);padding:22px;position:relative}
body.pg-shell #gameView .eds::before{content:'';position:absolute;left:-1.5px;top:-1.5px;width:26px;height:26px;border-left:3px solid #6b7682;border-top:3px solid #6b7682;border-radius:10px 0 0 0}
.pg-deph{text-align:center;font-size:21px;font-weight:500;color:#c3cbd2;letter-spacing:.03em}
body.pg-shell #gameView .ed{background:#10151b;border:1.5px solid #2d363f;border-radius:8px;padding:16px;gap:10px;direction:ltr;text-align:center}
body.pg-shell #gameView .ed .h{display:flex;flex-direction:column;align-items:center;gap:2px}body.pg-shell #gameView .ed .n{font-size:17px;font-weight:600;color:#cfd6dc;unicode-bidi:plaintext}
body.pg-shell #gameView .ed .price{font-size:44px!important;font-weight:800;color:#fff;font-family:'Saira Stencil One',sans-serif;line-height:1.05}body.pg-shell #gameView .ed .d{color:#9fa9b3;font-size:14px;unicode-bidi:plaintext}
body.pg-shell #gameView .ed.gold{border-color:#6a5420}
body.pg-shell #gameView .ed .btn{height:50px;border-radius:6px!important;background:#f3f5f7!important;color:#0c1015!important;border:1.5px solid #fff!important;font-weight:700;font-size:16px}
body.pg-shell #gameView .ed .btn:not(.buy){background:#161c23!important;color:#f1f4f6!important;border-color:#3e4853!important}
body.pg-shell #gameView .btn.wish{height:48px;border-radius:6px!important;background:#161c23!important;color:#f1f4f6!important;border:1.5px solid #3e4853!important;font-size:16px}
.pg-gplay{margin:0!important;height:54px!important;font-size:20px!important}
.pg-gspecs{border:1.5px solid #333d47;border-radius:10px;background:#0f1419;padding:22px}.pg-gspecs h3{margin:0 0 14px;font-size:21px;font-weight:600;letter-spacing:.02em}
.pg-gspecs dl.specs{grid-template-columns:auto 1fr!important;direction:ltr}.pg-gspecs dl.specs dd{text-align:right}.pg-gspecs dl.pg-xspecs{margin-top:8px!important}
body.pg-shell #gameView>section.gx,body.pg-shell #gameView>.gx{grid-column:1;direction:ltr}
body.pg-shell #gameView .troph,body.pg-shell #gameView .gx{font-family:'Readex Pro',system-ui,sans-serif}
@media (max-width:1100px){body.pg-shell #gameView{grid-template-columns:1fr}body.pg-shell #gameView>*,body.pg-shell #gameView .about,.pg-gright{grid-column:1!important;grid-row:auto!important}}
/* feel: no scroll bars (the mouse does it), nothing gets selected by clicking around, pages come in softly */
html,body,body *{scrollbar-width:none}html::-webkit-scrollbar,body::-webkit-scrollbar,body *::-webkit-scrollbar{width:0!important;height:0!important;display:none}
body.pg-shell{-webkit-user-select:none;user-select:none}body.pg-shell :is(input,textarea,[contenteditable],[contenteditable] *,.sc-tx,.sc-tx *){-webkit-user-select:text;user-select:text}
body.pg-shell img{-webkit-user-drag:none}
body.pg-shell #main>section.view:not([hidden]),#pgView{animation:pgIn .2s ease-out}@keyframes pgIn{from{opacity:0;transform:translateY(6px)}}
body.pg-shell #grid .card,body.pg-shell .soongrid .card{content-visibility:auto;contain-intrinsic-size:auto 200px}
body.pg-shell #soonMore{position:fixed!important;left:-9999px!important;opacity:0!important;pointer-events:none}
#pgMore[hidden]{display:none!important}body.pg-shell[data-pgv="store"] #pgMore:not([hidden]){display:block}#pgMore{display:none;position:fixed;font-family:inherit;font-size:10.5px;font-weight:600;letter-spacing:.06em;border-radius:5px;cursor:pointer;bottom:18px;left:calc(220px + (100vw - 220px) / 2);transform:translateX(-50%);z-index:45;margin:0!important;height:25px;padding:0 12px;box-shadow:0 8px 28px rgba(0,0,0,.6);background:#161c23!important;border:1.5px solid #c9d1d9!important;color:#fff!important}

.pg-dd{position:relative}.pg-ddb{cursor:pointer;min-width:150px;justify-content:space-between;font-family:inherit}.pg-car{color:#9aa5af}
.pg-ddm{position:absolute;right:0;top:calc(100% + 6px);min-width:150px;background:#11161c;border:1.5px solid #3b4550;border-radius:6px;overflow:hidden;z-index:20;box-shadow:0 10px 30px rgba(0,0,0,.5)}
.pg-ddm button{display:block;width:100%;text-align:left;padding:10px 14px;background:none;border:0;color:#e5e9ed;font-family:inherit;font-size:15px;cursor:pointer}.pg-ddm button:hover{background:#1b222b}.pg-ddm button.on{color:var(--gr)}
html.pg-ar #pgTop,html.pg-ar #pgSide,html.pg-ar .pg-head,html.pg-ar .pg-bar,html.pg-ar .pg-cbar{font-family:'Saira Stencil One','Readex Pro',sans-serif}
.pg-eng2>.pg-panel{display:flex;flex-direction:column;overflow:auto}.pg-eng2>.pg-einst>*{flex:none}.pg-eng2 .pg-plist{flex:1;min-height:0;max-height:none}
/* a friend's call */
#pgCall{position:fixed;top:84px;left:50%;transform:translateX(-50%);z-index:9999;width:min(520px,92vw);display:flex;align-items:center;gap:18px;padding:18px 20px;border-radius:14px;background:linear-gradient(#141a21,#0b0f13);border:1.5px solid #3fd46a;box-shadow:0 18px 60px rgba(0,0,0,.7),0 0 0 5px rgba(63,212,106,.12);color:#e9edf1;direction:ltr;animation:pgCallIn .35s ease-out}
@keyframes pgCallIn{from{opacity:0;transform:translate(-50%,-14px)}}
.pg-cav{position:relative;width:76px;height:76px;flex:none;border-radius:50%;background:hsl(var(--h),45%,38%);display:grid;place-items:center;font-size:32px;font-weight:700}
.pg-cav::before,.pg-cav::after{content:'';position:absolute;inset:-6px;border-radius:50%;border:2px solid #3fd46a;animation:pgPulse 1.6s ease-out infinite}.pg-cav::after{animation-delay:.8s}@keyframes pgPulse{from{transform:scale(.9);opacity:.9}to{transform:scale(1.4);opacity:0}}
.pg-ct{flex:1;min-width:0}.pg-ct small{display:block;color:#3fd46a;font-size:12.5px;font-weight:700;letter-spacing:.08em}.pg-ct b{display:block;font-size:24px;font-weight:700;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.pg-ct span{color:#9aa5af;font-size:14px;font-family:'Readex Pro',sans-serif}
#pgCall button{width:58px;height:58px;border-radius:50%;border:0;display:grid;place-items:center;cursor:pointer;transition:transform .15s}#pgCall button:hover{transform:scale(1.08)}#pgCall svg{width:28px;height:28px;fill:#fff}
.pg-cok{background:#2fb456;animation:pgShake 1.2s ease-in-out infinite}.pg-cno{background:#e0443a}@keyframes pgShake{0%,100%{rotate:0deg}10%,30%{rotate:-12deg}20%,40%{rotate:12deg}50%{rotate:0deg}}
.pg-opw{position:relative}.pg-op{width:100%;background:none;font-family:inherit;cursor:pointer;text-align:left}.pg-opc{margin-left:auto;font-style:normal;color:#9aa5af;font-size:12px}
.pg-opm{position:absolute;left:0;width:260px;bottom:calc(100% + 8px);background:#11161c;border:1.5px solid #3b4550;border-radius:8px;padding:6px;z-index:60;box-shadow:0 14px 40px rgba(0,0,0,.6);animation:pgIn .15s ease-out}
.pg-opm>*{display:flex;align-items:center;gap:12px;width:100%;white-space:nowrap;padding:10px 10px;border:0;background:none;border-radius:5px;color:#e6eaee;text-decoration:none;font-family:inherit;font-size:14px;font-weight:600;letter-spacing:.03em;cursor:pointer;text-align:left}
.pg-opm>*:hover{background:#1b222b}.pg-opm .ic{width:18px;height:18px;color:#b9c2ca}.pg-opm [data-op="switch"]{color:#fff}
.pg-e1{font-size:1em;vertical-align:baseline;margin-left:5px;color:#fff;font-weight:inherit}
#pgRcpt{position:fixed;inset:0;z-index:9998;background:rgba(3,5,8,.72);display:grid;place-items:center;direction:ltr;animation:pgIn .2s ease-out}
.pg-rc{width:min(520px,92vw);background:linear-gradient(#141a21,#0d1116);border:1.5px solid #3fd46a;border-radius:12px;padding:22px 24px;box-shadow:0 20px 70px rgba(0,0,0,.7)}
.pg-rch{display:flex;align-items:center;gap:14px;margin-bottom:16px}.pg-rch>.ic{width:42px;height:42px;padding:8px;border-radius:50%;background:#2fb456;color:#fff}.pg-rch b{display:block;font-size:22px;font-weight:700;letter-spacing:.02em}.pg-rch small{color:#9aa5af;font-size:14px;font-family:'Readex Pro',sans-serif}
.pg-rcart{position:relative;height:170px;border-radius:8px;overflow:hidden;border:1.5px solid #333d47;background:#0c1014;margin-bottom:14px}.pg-rcart img{width:100%;height:100%;object-fit:cover}.pg-rcart b{position:absolute;left:14px;bottom:10px;font-size:26px;font-weight:800;text-shadow:0 2px 10px #000}
.pg-rcl{display:flex;justify-content:space-between;padding:9px 0;border-bottom:1px solid #262f38;font-size:16px;color:#d7dde2}.pg-rcl span{unicode-bidi:plaintext}.pg-rcl.t{font-weight:700;color:#fff;font-size:19px;border-bottom:0}
.pg-rcm{font-size:12.5px;color:#8f9aa5;letter-spacing:.04em;margin:6px 0 16px}.pg-rcb{display:flex;justify-content:flex-end;gap:12px}
.pg-sg{display:grid;grid-template-columns:minmax(0,1fr) minmax(340px,420px);gap:24px 34px;align-items:start;direction:ltr}.pg-sg>.pg-crumb{grid-column:1/-1}
.pg-sban{grid-column:1;grid-row:2;position:relative;height:clamp(260px,27vw,400px);border:1.5px solid #333d48;border-radius:10px;overflow:hidden}.pg-sban>img{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}
.pg-sshade{position:absolute;inset:0;background:linear-gradient(90deg,rgba(6,9,12,.85),rgba(6,9,12,.15) 60%,rgba(6,9,12,0))}.pg-scap{position:absolute;left:34px;bottom:28px}.pg-scap h1{margin:0;font-size:clamp(40px,4.4vw,66px);font-weight:800;color:#fff}.pg-scap p{margin:4px 0 0;font-size:19px;color:#d9dfe4;font-family:'Readex Pro',sans-serif;unicode-bidi:plaintext}
.pg-sban .pg-gstate{position:absolute;top:22px;right:22px;gap:8px}
.pg-sabout{grid-column:1;grid-row:3}.pg-ssec{font-size:21px;font-weight:600;margin-bottom:12px}.pg-sabout p{font-size:16.5px;line-height:1.65;color:#d7dde2;font-family:'Readex Pro',sans-serif;unicode-bidi:plaintext;margin:0 0 14px}
.pg-stags{display:flex;gap:12px;flex-wrap:wrap}.pg-stags span{border:1.5px solid #3a4550;border-radius:5px;padding:5px 12px;background:#12171d;font-size:15px;color:#dfe5ea}
.pg-sright{grid-column:2;grid-row:2/span 2;display:flex;flex-direction:column;gap:22px}.pg-sdep{border:1.5px solid #333d47;border-radius:10px;background:linear-gradient(#141a21,#0f1419);padding:22px;display:flex;flex-direction:column;gap:12px;text-align:center}
.pg-ssoon{font-size:48px;font-weight:800;color:#f2b33d;font-family:'Readex Pro',sans-serif}.pg-sdep small{color:#9fa9b3;font-size:15px;font-family:'Readex Pro',sans-serif}.pg-sdep .pg-btnw{margin:6px 0 0}
.pg-accs .pg-acc{position:relative}.pg-acc .pg-arm{position:absolute;top:6px;right:6px;width:24px;height:24px;border-radius:50%;border:0;background:#2a323b;color:#cfd6dc;font-size:13px;cursor:pointer;display:none;line-height:24px}.pg-acc:hover .pg-arm{display:block}.pg-acc .pg-arm:hover{background:#e0443a;color:#fff}
.pg-acc.busy{opacity:.6;pointer-events:none}.pg-acclim{font-size:13px;color:#9aa5af;margin:-18px 0 22px;letter-spacing:.04em}
/* letters */
body.pg-shell :is(#pgTop,#pgSide,#pgView,#gameView,section[data-view="store"],#gate .pg-pick,#gate .pg-gtop,#pgCall,#pgRcpt,#pgMore,.pg-gfoot) *{font-synthesis:none}
body.pg-shell :is(.pg-cat small,.pg-tool small,.pg-row small,.pg-pi p,.pg-box p,.pg-kv,.pg-lt small,.pg-stats small,.pg-req,.pg-lic,.pg-rcm,.pg-ddm button,.pg-sub i,.pg-search input,.pg-acc small,.pg-gfoot,.pg-cid,.pg-hr,.pg-dev span,.pg-gstudio small,.pg-coords,.pg-empty,.pg-pfoot,.pg-ct span){font-family:'Saira','Readex Pro',sans-serif!important}
#pgHero{grid-column:1/-1;position:relative;container-type:size;border:1.5px solid #333d48;border-radius:10px;overflow:hidden;background:#0c1014}#pgHero[hidden],#pgFeatH[hidden]{display:none!important}
.pg-hart{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-hshade{position:absolute;inset:0;background:linear-gradient(90deg,rgba(6,9,12,.94),rgba(6,9,12,.7) 38%,rgba(6,9,12,.05) 70%)}
#pgHero.pg-hin .pg-hart{animation:pgHz 8.5s ease-out both}#pgHero.pg-hin .pg-hbody,#pgHero.pg-hin .pg-hdev{animation:pgHt .7s cubic-bezier(.2,.8,.2,1) both}@keyframes pgHz{from{transform:scale(1.06)}}@keyframes pgHt{from{opacity:0;transform:translateX(-18px)}}
.pg-hdev{position:absolute;left:26px;top:22px;display:flex;align-items:center;gap:10px;padding:7px 14px;border:1.5px solid #3e4853;border-radius:6px;background:rgba(10,14,18,.72);font-size:14px;color:#aab4bd;letter-spacing:.03em}.pg-hdev img{height:22px}.pg-hdev b{color:#fff;font-weight:400}
.pg-hstate{position:absolute;right:24px;top:22px;background:rgba(9,13,17,.78)!important}
.pg-hbody{position:absolute;left:28px;bottom:24px;right:40%}.pg-hbody h2{margin:0;font-size:min(4.2vw,72px,21cqh);line-height:1;font-weight:400;color:#fff;text-shadow:0 4px 24px rgba(0,0,0,.5)}
.pg-hsub{text-align:left;margin:min(8px,2cqh) 0 min(18px,5cqh);font-size:min(1.3vw,20px,7cqh);color:#c8d0d7;letter-spacing:.02em;unicode-bidi:plaintext}
.pg-hacts{display:flex;gap:14px}.pg-hacts .pg-btnw,.pg-hacts .pg-btnd{height:min(50px,17cqh);font-size:min(18px,7cqh);padding:0 24px}
@container (max-height:250px){.pg-hdev{display:none}.pg-hbody{bottom:18px}}
.pg-hnav{position:absolute;right:24px;bottom:22px;display:flex;align-items:center;gap:8px}.pg-hdot{width:12px;height:12px;border-radius:50%;border:1.5px solid #c9d1d9;background:none;cursor:pointer;padding:0}.pg-hdot.on{background:#fff}
.pg-harr{width:40px;height:36px;border:1.5px solid #3e4853;border-radius:6px;background:rgba(14,18,23,.85);color:#e6eaee;cursor:pointer;margin-left:6px;font-size:13px}.pg-harr:hover{border-color:#8a949e}
.pg-feath{grid-column:1/-1;margin:0!important;padding:4px 0 10px!important}.pg-feath h1{font-size:19px!important}
body.pg-shell #pgCards #grid .card .art,body.pg-shell #pgCards .soongrid .card .art{aspect-ratio:auto!important;height:calc(var(--pg-row) - 52px)!important;flex:none;overflow:hidden}
/* light: the whole app turned light; pictures, art and video stay as they are */
html.pg-light{filter:invert(1) hue-rotate(180deg);background:#fff}
html.pg-light :is(img:not([src*="brand/"]):not([src*="logo"]),video,canvas,iframe,.cm-self,.pg-ph,.pg-sart,.pg-hart,.pg-art,#pgDeco,.pg-aav .av,.pg-avb .av,.pg-cav,#pgTban .pg-tl,#pgTban .pg-th1,#pgTban .pg-th2,#pgTban .pg-ts1,#pgTban .pg-ts2){filter:invert(1) hue-rotate(180deg)}
html.pg-light :is(#pgDeco,.av,.pg-cav) img{filter:none}
/* Premium Community */
a.pg-chip{display:inline-flex;align-items:center;text-decoration:none}
.pg-tabs .pg-cic{width:36px;height:31px}body.pg-comm .pg-tabs button.on{background:linear-gradient(#2a2416,#191710);box-shadow:inset 0 -3px 0 #f2b33d}body.pg-comm .pg-tabs button.on::after{background:#f2b33d}
.pg-feath,.cm-x{}
.cm-grid{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);gap:40px;align-items:start}.cm-grid.v{grid-template-columns:minmax(0,1.4fr) minmax(0,1fr)}
.cm-left,.cm-right{display:flex;flex-direction:column;gap:16px;min-width:0}
.cm-add{display:flex;gap:10px}.cm-add input{flex:1;height:40px;background:#0d1116;border:1.5px solid #3a4550;border-radius:6px;color:#eef2f5;padding:0 12px;font-family:'Saira',sans-serif;font-size:14px;letter-spacing:.04em;outline:0}
.cm-list{display:flex;flex-direction:column;gap:14px}
.cm-fr{display:flex;align-items:center;gap:18px;padding:18px 22px;border:1.5px solid #2f3842;border-radius:10px;background:linear-gradient(#131920,#10151b)}
.cm-av{position:relative;flex:none}.cm-av .sc-av,.cm-rq .sc-av,.cm-pp .sc-av,.cm-mm .sc-av,.cm-vin .sc-av,.cm-qf .sc-av,.cm-mav .sc-av{display:grid!important;place-items:center;border-radius:50%;background:hsl(var(--h),40%,34%);color:#fff;font-weight:700}
.cm-av .sc-av{width:66px;height:66px;font-size:26px;border:2.5px solid #3e4853}.cm-av i{position:absolute;right:0;bottom:2px;width:16px;height:16px;border-radius:50%;background:#59636e;border:3px solid #10151b}.cm-av i.on{background:#3fd46a}
.cm-ft{flex:1;min-width:0;display:flex;flex-direction:column;gap:3px}.cm-ft b{font-size:21px;font-weight:400;color:#fff}.cm-ft small{color:#8f9aa5;font-family:'Saira',sans-serif;font-size:13px}
.cm-st{font-size:14px;color:#9aa5af;letter-spacing:.03em;display:flex;align-items:center;gap:7px}.cm-st i{width:9px;height:9px;border-radius:50%;background:#59636e}.cm-st.on{color:#c8d0d7}.cm-st.on i{background:#3fd46a}.cm-st.on::first-letter{color:#3fd46a}
.cm-tag{align-self:flex-start;display:inline-flex;align-items:center;gap:6px;height:26px;padding:0 10px;border-radius:5px;font-size:13px;margin-top:4px}.cm-tag .ic{width:15px;height:15px}.cm-tag.g{color:#3fd46a;border:1.5px solid #2c6a3c;background:rgba(63,212,106,.08)}.cm-tag.b{color:#5aa9ff;border:1.5px solid #284d7a;background:rgba(90,169,255,.08)}
.cm-fb{display:flex;gap:10px}.cm-fb .pg-btnd{height:40px;font-size:15px;padding:0 16px}.cm-more{width:40px;padding:0!important}
.cm-req{display:flex;flex-direction:column;gap:8px}.cm-req small{color:#8f9aa5;font-size:13px;letter-spacing:.06em}
.cm-rq{display:flex;align-items:center;gap:12px;padding:10px 14px;border:1.5px solid #2f3842;border-radius:8px;background:#121820}.cm-rq .sc-av{width:34px;height:34px;font-size:15px}.cm-rq .sc-av{flex:none}.cm-rq b{flex:1;font-weight:400;font-size:16px}.cm-rq small{color:#9aa5af}.cm-rq .pg-btnw,.cm-rq .pg-btnd{height:32px;font-size:13px;padding:0 12px}
.cm-call{display:flex;flex-direction:column;gap:14px}.cm-ct{margin:0;font-size:26px;font-weight:400;color:#fff;letter-spacing:.02em}.cm-ct i{font-style:normal;color:#c8d0d7}.cm-cs{margin:-8px 0 0;color:#aab4bd;font-size:15px;letter-spacing:.03em}
.cm-cbody{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1.1fr);gap:20px;align-items:center}.cm-call.big .cm-cbody{grid-template-columns:minmax(0,1fr) minmax(0,1.6fr)}
.cm-pps{display:flex;flex-wrap:wrap;gap:16px;padding-bottom:14px;border-bottom:1px solid #262f38}.cm-pp{position:relative;display:flex;flex-direction:column;align-items:center;gap:6px;width:70px}
.cm-pp .sc-av{width:58px;height:58px;font-size:22px;border:2.5px solid #3e4853;transition:box-shadow .15s}.cm-pp.talk .sc-av,.cm-vin.talk .sc-av{box-shadow:0 0 0 3px #3fd46a,0 0 16px rgba(63,212,106,.6)}.cm-pp .cm-on{position:absolute;right:8px;top:44px;width:13px;height:13px;border-radius:50%;background:#3fd46a;border:2.5px solid #10151b}
.cm-pp span{font-size:14px;color:#dfe5ea;max-width:70px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap;font-family:'Saira',sans-serif}
.cm-mic{display:flex;align-items:center;gap:14px;padding-top:14px}.cm-micb{width:58px;height:58px;border-radius:50%;border:2px solid #3fd46a;background:rgba(63,212,106,.12);color:#3fd46a;display:grid;place-items:center;cursor:pointer;flex:none}.cm-micb .ic{width:26px;height:26px}.cm-micb.off{border-color:#e0443a;color:#e0443a;background:rgba(224,68,58,.12)}
.cm-wave{flex:1;height:40px;display:flex;align-items:center;gap:3px}.cm-wave i{flex:1;height:10%;min-height:3px;background:#3fd46a;border-radius:2px;transition:height .1s;opacity:.85}
.pg-cartb{display:flex;align-items:center;gap:8px;height:38px;padding:0 14px;border:1.5px solid #3a4550;border-radius:6px;background:#0d1116;color:#e6ebef;font-size:13px;font-weight:600;letter-spacing:.06em;text-decoration:none;position:relative;margin-left:12px;flex:0 0 auto}.pg-cartb:hover{border-color:#8a96a3}.pg-cartn{position:absolute;top:-8px;right:-8px;min-width:20px;height:20px;border-radius:10px;background:#f2b33d;color:#0b0e12;font-size:11.5px;display:flex;align-items:center;justify-content:center;padding:0 5px}.pg-cartn[hidden]{display:none}.pg-addcart{width:100%;height:44px;margin-top:8px;font-size:14.5px;justify-content:center}.pg-addcart.on{border-color:#f2b33d!important;color:#f2b33d!important}.pg-cart{display:grid;grid-template-columns:minmax(0,1fr) 380px;gap:26px;align-items:start;direction:ltr}.pg-cart h3{margin:0 0 16px;font-size:19px;font-weight:600}.pg-cart h3 i{font-style:normal;color:#8d98a3;font-size:14px}.pg-ci{display:flex;align-items:center;gap:18px;padding:14px 0;border-top:1px solid #222a33}.pg-ci:first-of-type{border-top:0}.pg-cith{position:relative;width:170px;height:90px;flex:0 0 auto;border-radius:6px;overflow:hidden;border:1px solid #2c353e}.pg-cith>.pg-art,.pg-cith>img,.pg-cith>svg{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-cit{flex:1;min-width:0;display:flex;flex-direction:column;gap:4px}.pg-cit b{font-size:18px;font-weight:600;color:#fff}.pg-cit small{color:#9aa5af;font-size:14px;font-family:'Readex Pro',sans-serif;unicode-bidi:plaintext}.pg-cip{font-size:20px;font-weight:700;color:#fff;min-width:90px;text-align:right}.pg-cirm{width:36px;height:36px;border:1.5px solid #3a4550;border-radius:6px;background:#121820;color:#c9d1d9;cursor:pointer;display:flex;align-items:center;justify-content:center}.pg-cirm:hover{border-color:#e0443a;color:#e0443a}.pg-cartsum dl{display:grid;grid-template-columns:1fr auto;gap:10px;margin:0 0 14px;font-size:15px}.pg-cartsum dt{color:#9aa5af}.pg-cartsum dd{margin:0;color:#e8ecef}.pg-ctot{display:flex;justify-content:space-between;align-items:baseline;border-top:1px solid #2a333d;padding-top:14px;margin-bottom:18px}.pg-ctot span{font-size:16px;color:#c3cbd2}.pg-ctot b{font-size:30px;color:#fff}.pg-cartsum{display:flex;flex-direction:column;gap:10px}.pg-cartsum .pg-btnw.big{height:50px;justify-content:center}.pg-cartsum .pg-btnd{justify-content:center}.pg-cnote{color:#7f8a95;font-size:12px;line-height:1.5;letter-spacing:.03em}.pg-cempty{display:flex;flex-direction:column;align-items:center;gap:10px;padding:46px 0;color:#9aa5af}.pg-cempty>svg{width:46px;height:46px}.pg-cempty b{color:#fff;font-size:18px}.pg-cempty .pg-btnw{margin-top:8px}@media (max-width:1100px){.pg-cart{grid-template-columns:1fr}}.pg-ph{position:absolute;inset:0;background:#0a0e14 url(img/ph.jpg) center/cover no-repeat;pointer-events:none}#pgCards .card .art>.pg-ph{z-index:1}#pgCards .card .art>.pg-sart{z-index:2}.pg-th{position:relative}.pg-th>.pg-art{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-gpage{grid-template-columns:minmax(0,1fr) minmax(340px,420px)!important;gap:26px 34px!important}.pg-gpage>.banner,.pg-gpage>.pg-sban{display:none!important}.pg-gmain{grid-column:1;grid-row:2;position:relative;aspect-ratio:1060/400;border:1.5px solid #333d48;border-radius:10px;overflow:hidden;background:#11161c}.pg-gmain>img{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-gfade{opacity:0;transition:opacity .45s ease}.pg-gfade.in{opacity:1}.pg-gcap{grid-column:2;grid-row:2;align-self:stretch;position:relative;border:1.5px solid #333d48;border-radius:10px;overflow:hidden;min-height:200px}.pg-gcap>img{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-gcsh{position:absolute;inset:0;background:linear-gradient(rgba(6,9,12,0) 40%,rgba(6,9,12,.55) 68%,rgba(6,9,12,.92))}.pg-gct{position:absolute;left:14px;right:14px;bottom:18px;text-align:center;display:flex;flex-direction:column;gap:4px}.pg-gct b{font-family:'Saira Stencil One',sans-serif;font-weight:400;font-size:clamp(26px,2.6vw,44px);line-height:1;color:#fff;letter-spacing:.01em;text-shadow:0 2px 12px rgba(0,0,0,.6);overflow-wrap:anywhere}.pg-gct small{font-size:15px;color:#c9d1d9;letter-spacing:.04em;font-family:'Readex Pro',system-ui,sans-serif;unicode-bidi:plaintext}.pg-gal{grid-column:1;min-width:0}.pg-gal .pg-ssec{font-size:21px;font-weight:600;margin-bottom:16px;color:#fff;letter-spacing:.02em}.pg-gstrip{display:flex;align-items:center;gap:16px}.pg-garr{flex:0 0 auto;width:40px;height:40px;display:flex;align-items:center;justify-content:center;border:1.5px solid #3a4550;border-radius:6px;background:#121820;color:#dfe5ea;cursor:pointer}.pg-garr.r svg{transform:scaleX(-1)}.pg-garr:hover:not(:disabled){border-color:#8a96a3}.pg-garr:disabled{opacity:.35;cursor:default}.pg-gview{flex:1;min-width:0;overflow:hidden;padding:4px}.pg-grow{display:flex;gap:26px;transition:transform .5s cubic-bezier(.25,.8,.25,1)}.pg-gth{flex:0 0 calc((100% - 78px) / 4);aspect-ratio:16/9;position:relative;border:1.5px solid #333d48;border-radius:7px;overflow:hidden;padding:0;background:#11161c;cursor:pointer;transition:border-color .25s,box-shadow .25s}.pg-gth>img{position:absolute;inset:0;width:100%;height:100%;object-fit:cover}.pg-gth.on{border:2px solid #f2b33d;box-shadow:0 0 0 1px rgba(242,179,61,.35),0 0 16px rgba(242,179,61,.35)}.pg-gth:not(.on):hover{border-color:#6b7682}.pg-gpage .pg-gleft{grid-column:1;display:flex;flex-direction:column;gap:30px;min-width:0}.pg-gpage .pg-sright{grid-column:2;grid-row:3/span 3;align-self:start}#gameView.pg-gpage>.pg-gal{grid-row:3}#gameView.pg-gpage .about{grid-row:4!important}#gameView.pg-gpage>section.gx{grid-row:5}#gameView.pg-gpage .pg-gright{grid-row:3/span 4!important}.pg-sabout p{margin:0 0 4px}.pg-ssoon{font-family:'Saira Stencil One',sans-serif!important;font-weight:400!important;font-size:46px!important;line-height:1.1}.pg-soonb{background:#a9b9cf!important;color:#2a3a52!important;border-color:#a9b9cf!important;opacity:1!important}.pg-ginfo{border:1.5px solid #2d363f;border-radius:7px;padding:14px 16px;background:#0c1015}@media (max-width:1100px){.pg-gpage>*{grid-column:1!important;grid-row:auto!important}}.cm-self{position:absolute;inset:0;background:#000}.cm-scr{position:relative;aspect-ratio:16/9;border:1.5px solid #333d48;border-radius:8px;overflow:hidden;background:#0a0d11}.cm-scr video{width:100%;height:100%;object-fit:contain;background:#000;cursor:zoom-in}.cm-live{position:absolute;right:10px;top:10px;background:#e0443a;color:#fff;font-size:13px;padding:3px 9px;border-radius:4px}.cm-scr b{position:absolute;left:12px;bottom:10px;font-weight:400;font-size:16px;text-shadow:0 2px 8px #000}
.cm-noscr{position:absolute;inset:0;display:grid;place-items:center;align-content:center;gap:8px;color:#6f7a85;font-size:13px;letter-spacing:.05em}.cm-noscr .ic{width:40px;height:40px}
.cm-cb{display:flex;gap:12px;flex-wrap:wrap}.cm-cb>*{flex:1;height:48px!important;font-size:16px!important;min-width:140px}.cm-red{color:#ff7a70!important;border-color:#6a2a26!important}.cm-red:hover{border-color:#e0443a!important}
.cm-rooms{display:flex;flex-wrap:wrap;gap:10px}
.cm-svs{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:14px}.cm-sv{display:flex;align-items:center;gap:12px;padding:14px;border:1.5px solid #2f3842;border-radius:8px;background:#121820;color:#fff;text-decoration:none;min-width:0}.cm-sv:hover{border-color:#6a7783}
.cm-sv b{display:block;font-weight:400;font-size:16px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.cm-sv small{display:block;color:#8f9aa5;font-size:12.5px;font-family:'Saira',sans-serif;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}.cm-sv>span:last-child{min-width:0}
.cm-sicon{flex:none;width:44px;height:44px;border-radius:12px;display:grid;place-items:center;background:color-mix(in srgb,var(--c) 22%,#11161c);border:1.5px solid var(--c);color:#fff;font-size:16px;letter-spacing:.02em}
/* servers */
.cm-srv{display:grid;grid-template-columns:72px 250px minmax(0,1fr) 220px;height:calc(100vh - 210px);min-height:440px;border:1.5px solid #2d363f;border-radius:10px;overflow:hidden;background:#0c1014}
.cm-rail{background:#090c10;border-right:1px solid #1f262e;display:flex;flex-direction:column;align-items:center;gap:10px;padding:12px 0;overflow:auto}
.cm-ri{width:50px;height:50px;border:0;background:none;padding:0;cursor:pointer;position:relative;display:grid;place-items:center;color:#9aa5af;text-decoration:none}.cm-ri .cm-sicon{width:48px;height:48px;border-radius:50%;transition:border-radius .15s}.cm-ri:hover .cm-sicon,.cm-ri.on .cm-sicon{border-radius:14px}
.cm-ri.on::before{content:'';position:absolute;left:-11px;top:8px;bottom:8px;width:4px;border-radius:0 4px 4px 0;background:#fff}.cm-new{border:1.5px dashed #3a4550;border-radius:50%}.cm-new:hover{color:#3fd46a;border-color:#3fd46a}
.cm-chs{background:#0f1318;border-right:1px solid #1f262e;display:flex;flex-direction:column;overflow:auto;padding-bottom:10px}
.cm-sh{display:flex;align-items:center;justify-content:space-between;padding:14px 14px;border-bottom:1px solid #1f262e}.cm-sh b{font-weight:400;font-size:17px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.cm-ib{width:32px;height:32px;border:1.5px solid #333d47;border-radius:6px;background:#141a21;color:#d7dde2;cursor:pointer;display:grid;place-items:center;flex:none}.cm-ib .ic{width:17px;height:17px}
.cm-inv{margin:12px 12px 4px;height:34px!important;font-size:13px!important}
.cm-cg{padding:14px 14px 6px;color:#7f8a95;font-size:12px;letter-spacing:.08em}
.cm-ch{display:flex;align-items:center;gap:8px;margin:1px 8px;padding:7px 8px;border:0;border-radius:5px;background:none;color:#aab4bd;cursor:pointer;text-align:left;font-family:'Saira',sans-serif;font-size:15px}.cm-ch .ic{width:17px;height:17px;flex:none}.cm-ch span{flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.cm-ch:hover{background:#171d24;color:#e6eaee}.cm-ch.on{background:#1f262f;color:#fff}.cm-n{font-style:normal;font-size:12px;background:#2fb456;color:#fff;border-radius:8px;padding:0 6px}
.cm-vin{display:flex;align-items:center;gap:8px;margin:2px 8px 2px 34px;font-size:13.5px;color:#c8d0d7;font-family:'Saira',sans-serif}.cm-vin .sc-av{width:22px;height:22px;font-size:11px}
.cm-leave{margin:auto 12px 0;display:flex;align-items:center;gap:8px;justify-content:center;height:34px;border:1.5px solid #4a2a28;border-radius:6px;background:none;color:#ff7a70;cursor:pointer;font-family:inherit;font-size:13px}.cm-leave .ic{width:16px;height:16px}
.cm-main{display:flex;flex-direction:column;min-width:0;min-height:0}.cm-mh{display:flex;align-items:center;gap:8px;padding:14px 18px;border-bottom:1px solid #1f262e;font-size:17px}.cm-mh .ic{width:19px;height:19px;color:#8f9aa5}.cm-mh b{font-weight:400}
.cm-msgs{flex:1;overflow:auto;padding:14px 6px 8px;display:flex;flex-direction:column}.cm-m{position:relative;display:flex;gap:14px;padding:6px 16px;border-radius:4px}.cm-m:hover{background:#121820}.cm-m.same{padding-top:1px}.cm-m.pend{opacity:.6}
.cm-mav{width:42px;flex:none}.cm-mav .sc-av{width:42px;height:42px;font-size:17px}.cm-mb{min-width:0;flex:1}.cm-mh2{display:flex;align-items:baseline;gap:8px}.cm-mh2 b{font-weight:400;font-size:16px;color:#fff}.cm-mh2 i .ic{width:14px;height:14px;color:#f2b33d}.cm-mh2 small{color:#6f7a85;font-size:12px;font-family:'Saira',sans-serif}
.cm-tx{font-family:'Saira','Readex Pro',sans-serif;font-size:15.5px;line-height:1.5;color:#dfe5ea;white-space:pre-wrap;word-break:break-word;unicode-bidi:plaintext;-webkit-user-select:text;user-select:text}.cm-tx a{color:#5aa9ff}.cm-tx small{color:#6f7a85}.cm-at{background:rgba(90,169,255,.18);color:#9ccaff;border-radius:3px;padding:0 3px}
.cm-q{font-family:'Saira',sans-serif;font-size:13px;color:#9aa5af;border-left:3px solid #3e4853;padding-left:8px;margin:2px 0 4px;unicode-bidi:plaintext}.cm-q b{font-weight:600;color:#c8d0d7}
.cm-rx{display:flex;flex-wrap:wrap;gap:6px;margin-top:5px}.cm-rx button{height:26px;padding:0 8px;border:1.5px solid #333d47;border-radius:12px;background:#141a21;color:#dfe5ea;cursor:pointer;font-size:13px}.cm-rx button.on{border-color:#5aa9ff;background:rgba(90,169,255,.14)}
.cm-ma{position:absolute;right:14px;top:-12px;display:none;gap:2px;background:#161c23;border:1.5px solid #333d47;border-radius:6px;padding:2px}.cm-m:hover .cm-ma{display:flex}.cm-ma button{width:30px;height:28px;border:0;background:none;color:#d7dde2;cursor:pointer;border-radius:4px;font-size:14px}.cm-ma button:hover{background:#232b34}
.cm-welcome{margin:auto 16px 10px}.cm-welcome h2{font-weight:400;font-size:26px;margin:0 0 6px}
.cm-rep{display:flex;align-items:center;justify-content:space-between;margin:0 14px;padding:6px 12px;background:#141a21;border:1.5px solid #333d47;border-bottom:0;border-radius:6px 6px 0 0;font-size:13px;color:#aab4bd}.cm-rep button{border:0;background:none;color:#aab4bd;cursor:pointer}
.cm-comp{display:flex;align-items:flex-end;gap:8px;margin:0 14px 14px;padding:8px;border:1.5px solid #333d47;border-radius:8px;background:#11161c}.cm-comp textarea{flex:1;resize:none;background:none;border:0;outline:0;color:#eef2f5;font-family:'Saira','Readex Pro',sans-serif;font-size:15.5px;line-height:1.4;max-height:160px;padding:6px;unicode-bidi:plaintext}
.cm-comp .pg-btnw{height:36px;font-size:14px;padding:0 16px}
.cm-mem{background:#0f1318;border-left:1px solid #1f262e;overflow:auto}.cm-mm{display:flex;align-items:center;gap:10px;padding:6px 14px;font-family:'Saira',sans-serif;font-size:14.5px;color:#c8d0d7}.cm-mm .sc-av{width:30px;height:30px;font-size:13px}.cm-mm>span:not(.sc-av){flex:1;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.cm-mm i .ic{width:15px;height:15px;color:#f2b33d}
.cm-vroom{flex:1;overflow:auto;padding:18px}.cm-vjoin{height:100%;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:10px;text-align:center}.cm-vjoin h2{font-weight:400;font-size:30px;margin:0}.cm-vjoin .pg-btnw{width:auto;padding:0 40px}
.cm-empty{grid-column:2/-1;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:12px;text-align:center}.cm-empty h2{font-weight:400;font-size:32px;margin:0}.cm-eb{display:flex;gap:12px;flex-wrap:wrap;justify-content:center}
.cm-emo{position:fixed;z-index:9999;width:220px;display:grid;grid-template-columns:repeat(8,1fr);gap:2px;padding:6px;background:#161c23;border:1.5px solid #3b4550;border-radius:8px;box-shadow:0 10px 30px rgba(0,0,0,.5)}.cm-emo button{height:26px;border:0;background:none;cursor:pointer;font-size:17px;border-radius:4px}.cm-emo button:hover{background:#232b34}
.cm-modal{width:min(560px,94vw)}.cm-lab{display:flex;flex-direction:column;gap:6px;margin:0 0 14px;font-size:13px;color:#9aa5af;letter-spacing:.05em}.cm-lab input{height:40px;background:#0c1014;border:1.5px solid #3a4550;border-radius:6px;color:#eef2f5;padding:0 12px;font-family:'Saira','Readex Pro',sans-serif;font-size:15px;outline:0}
.cm-chk{display:flex;align-items:center;gap:10px;margin:0 0 14px;font-size:14px;color:#dfe5ea}.cm-cols{display:flex;gap:8px}.cm-cols button{width:28px;height:28px;border-radius:50%;border:2px solid #0c1014;background:var(--c);cursor:pointer}.cm-cols button.on{outline:2px solid #fff}
.cm-chr{display:flex;align-items:center;gap:8px;padding:6px 10px;border:1.5px solid #2d363f;border-radius:6px;margin-bottom:6px;color:#dfe5ea;font-family:'Saira',sans-serif}.cm-chr .ic{width:16px;height:16px}.cm-chr span{flex:1}.cm-chr button{border:0;background:none;color:#ff7a70;cursor:pointer}
.cm-addch{display:flex;gap:8px}.cm-addch input{flex:1;height:36px;background:#0c1014;border:1.5px solid #3a4550;border-radius:6px;color:#eef2f5;padding:0 10px;outline:0}.cm-addch .pg-btnd{height:36px;font-size:13px;padding:0 10px}
.cm-code{display:flex;align-items:center;gap:12px;margin:6px 0 16px}.cm-code b{flex:1;font-size:30px;font-weight:400;letter-spacing:.2em;padding:10px 16px;border:1.5px dashed #3fd46a;border-radius:8px;color:#3fd46a;text-align:center;-webkit-user-select:all;user-select:all}
.cm-pick{width:min(860px,94vw)}.cm-srcs{display:grid;grid-template-columns:repeat(3,1fr);gap:12px;max-height:60vh;overflow:auto;margin-bottom:14px}.cm-srcs button{border:1.5px solid #333d47;border-radius:8px;background:#121820;padding:8px;cursor:pointer;color:#dfe5ea;display:flex;flex-direction:column;gap:6px;text-align:left}.cm-srcs button:hover{border-color:#3fd46a}.cm-srcs img,.cm-srcs i{width:100%;aspect-ratio:16/9;object-fit:cover;background:#0a0d11;border-radius:4px}.cm-srcs span{font-size:13px;font-family:'Saira',sans-serif;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.cm-quick{display:grid;grid-template-columns:repeat(auto-fill,minmax(110px,1fr));gap:10px}.cm-qf{position:relative;display:flex;flex-direction:column;align-items:center;gap:6px;padding:12px 8px;border:1.5px solid #2f3842;border-radius:8px;background:#121820;color:#dfe5ea;cursor:pointer}.cm-qf:hover{border-color:#3fd46a}.cm-qf .sc-av{width:46px;height:46px;font-size:18px}.cm-qf span{font-size:13px;font-family:'Saira',sans-serif;max-width:100%;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.cm-qf i{position:absolute;right:30%;top:44px;width:12px;height:12px;border-radius:50%;background:#59636e;border:2px solid #121820}.cm-qf i.on{background:#3fd46a}
.cm-disc{display:grid;grid-template-columns:repeat(auto-fill,minmax(300px,1fr));gap:18px}.cm-dc{display:flex;flex-direction:column;gap:12px;padding:18px;border:1.5px solid #2f3842;border-top:3px solid var(--c);border-radius:10px;background:#121820}.cm-dct{display:flex;align-items:center;gap:12px}.cm-dct b{display:block;font-weight:400;font-size:19px}.cm-dct small{color:#8f9aa5;font-size:13px}.cm-dc p{margin:0;color:#c8d0d7;font-family:'Saira','Readex Pro',sans-serif;font-size:14.5px;min-height:20px;unicode-bidi:plaintext}.cm-dc .pg-btnw,.cm-dc .pg-btnd{align-self:flex-start}
.cm-set{max-width:900px}
/* direct messages: the chat pages in the community's look */
body.pg-comm section[data-view="friends"] #social{border:1.5px solid #2d363f!important;border-radius:10px!important;background:#0c1014!important;height:calc(100vh - 150px)!important;min-height:480px}
body.pg-comm section[data-view="friends"] .sc-side{background:#0f1318!important;border-color:#1f262e!important}body.pg-comm section[data-view="friends"] .sc-main{background:#0c1014!important}
body.pg-comm section[data-view="friends"] .sc-tabs button.on{border-color:#f2b33d!important;color:#fff!important}
body.pg-comm #scBar{display:none!important}
@media (max-width:1250px){.cm-grid,.cm-grid.v{grid-template-columns:1fr}.cm-srv{grid-template-columns:64px 200px minmax(0,1fr)}.cm-mem{display:none}.cm-svs{grid-template-columns:repeat(2,minmax(0,1fr))}}
/* themes */
#pgDeco{position:fixed;inset:0;pointer-events:none;z-index:46;overflow:hidden}#pgDeco .pg-d{position:absolute;display:block}
#pgTban{position:relative;flex:1;height:100%;display:flex;align-items:center;justify-content:center;gap:14px;min-width:0;-webkit-app-region:drag;overflow:hidden;margin:0 12px}
#pgTban i{display:block;font-style:normal;line-height:0}.pg-tbx{display:flex;align-items:center;gap:12px;white-space:nowrap}.pg-tbx b{display:flex;flex-direction:column;align-items:center;line-height:1.05;font-weight:400}
.pg-tb-t{font-size:22px;letter-spacing:.02em}.pg-tb-a{font-family:'Readex Pro',sans-serif;font-size:19px;font-weight:600}
.pg-cf{position:absolute;width:6px;height:12px;border-radius:1px;opacity:.85;animation:pgCf 6s ease-in-out infinite}@keyframes pgCf{50%{transform:translateY(8px) rotate(200deg)}}
.pg-tw{animation:pgTw 2.4s ease-in-out infinite}@keyframes pgTw{50%{opacity:.25;transform:scale(.7)}}
.pg-fw{animation:pgFw 4s ease-out infinite}@keyframes pgFw{0%{opacity:0;transform:scale(.4)}20%{opacity:1}70%{opacity:.7;transform:scale(1)}100%{opacity:0;transform:scale(1.05)}}
/* eid: gold and teal, lanterns and crescents */
body.pg-th-eid{background:radial-gradient(1200px 500px at 70% 0,#0f2a2a,transparent),#07100f!important}
body.pg-th-eid #pgTop{background:linear-gradient(90deg,#0a1414,#0d2322 55%,#0a1414);border-bottom:1.5px solid #8a6a2a}
body.pg-th-eid #pgSide{background:linear-gradient(#0f2422,#0b1716 40%,#0a1212);border-right:1.5px solid #5a4a22}
body.pg-th-eid .pg-tabs button.on{background:linear-gradient(#2c2614,#191508);border:1.5px solid #c9a04a;box-shadow:inset 0 0 24px rgba(233,196,106,.25)}body.pg-th-eid .pg-tabs button.on::after{background:#e9c46a}
body.pg-th-eid .pg-ni.on,body.pg-th-eid .pg-op{border-color:#e9c46a;background:linear-gradient(90deg,rgba(233,196,106,.18),rgba(233,196,106,.04));box-shadow:0 0 18px rgba(233,196,106,.18)}
body.pg-th-eid #pgCards .card,body.pg-th-eid .pg-panel,body.pg-th-eid .pg-li,body.pg-th-eid .pg-proj{border-color:#6a5a2c!important}body.pg-th-eid #pgCards .card:hover{border-color:#e9c46a!important}
body.pg-th-eid .pg-chip.on{border-color:#e9c46a;background:rgba(233,196,106,.14)}
#pgTban.pg-tban-eid{color:#e9c46a;text-shadow:0 0 14px rgba(233,196,106,.35);background:radial-gradient(closest-side,rgba(233,196,106,.12),transparent)}
#pgTban.pg-tban-eid .pg-tl{align-self:flex-start;filter:drop-shadow(0 0 10px rgba(255,210,110,.7));animation:pgSw 3.5s ease-in-out infinite;transform-origin:top center}#pgTban.pg-tban-eid .l2{animation-delay:-1.7s}
@keyframes pgSw{50%{transform:rotate(4deg)}}body.pg-th-eid #pgDeco .pg-lan{filter:drop-shadow(0 0 8px rgba(255,210,110,.6));animation:pgSw 3.8s ease-in-out infinite;transform-origin:top center}
body.pg-th-eid .pg-brand{position:relative}body.pg-th-eid .pg-brand::after{content:'';position:absolute;left:30px;top:-2px;width:22px;height:22px;background:center/contain no-repeat url("data:image/svg+xml,%3Csvg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 40 40'%3E%3Cpath d='M26 4a16 16 0 1 0 10 28A13 13 0 1 1 26 4z' fill='%23e9c46a'/%3E%3C/svg%3E")}
/* christmas: red, lights, holly, snow */
body.pg-th-xmas{background:radial-gradient(1000px 420px at 60% 0,#1a1d26,transparent),#080a0e!important}
body.pg-th-xmas #pgTop{border-bottom:1.5px solid #3a2a2a}
body.pg-th-xmas .pg-tabs button.on{background:linear-gradient(#7a1a1a,#4a0e0e);border:1.5px solid #e6e9ee;box-shadow:inset 0 0 14px rgba(255,255,255,.25)}body.pg-th-xmas .pg-tabs button.on::after{background:#fff}
body.pg-th-xmas .pg-ni.on{border-color:#f2f4f7;background:linear-gradient(90deg,#8c1d1d,#5a1010);box-shadow:inset 0 0 12px rgba(255,255,255,.3),0 0 14px rgba(200,30,30,.35)}
body.pg-th-xmas .pg-chip.on{border-color:#e33b3b;background:rgba(227,59,59,.14)}
#pgTban.pg-tban-xmas .pg-tbx{background:linear-gradient(#c42a2a,#8e1616);color:#fff;padding:8px 30px;border-radius:4px;box-shadow:0 4px 16px rgba(0,0,0,.4),inset 0 1px 0 rgba(255,255,255,.25);position:relative}
#pgTban.pg-tban-xmas .pg-tbx b{flex-direction:row;gap:10px;align-items:baseline}#pgTban.pg-tban-xmas .pg-tb-t{font-size:19px}#pgTban.pg-tban-xmas .pg-tb-a{font-size:17px}
#pgTban.pg-tban-xmas .pg-th1{margin-right:-26px;z-index:1}#pgTban.pg-tban-xmas .pg-th2{margin-left:-26px;z-index:1;transform:scaleX(-1)}
.pg-lt1{left:0;top:62px}.pg-lt2{left:220px;top:62px}.pg-lights ellipse{animation:pgBl 1.8s ease-in-out infinite}.pg-lights g:nth-child(2n) ellipse{animation-delay:-.9s}@keyframes pgBl{50%{opacity:.45}}
.pg-sn{position:absolute;top:-10px;border-radius:50%;background:#fff;animation:pgSn linear infinite}@keyframes pgSn{to{transform:translate(30px,105vh)}}
/* color party: neon paint */
body.pg-th-color #pgCards .card{border:2px solid transparent!important;background:linear-gradient(#121820,#121820) padding-box,linear-gradient(135deg,#ff2d95,#ffe600,#18d6ff,#a64dff,#7cff3a) border-box!important}
body.pg-th-color .pg-tabs button.on{border:2px solid transparent;background:linear-gradient(#141a21,#141a21) padding-box,linear-gradient(135deg,#7cff3a,#18d6ff,#a64dff,#ff2d95,#ffe600) border-box;box-shadow:0 0 18px rgba(166,77,255,.35)}
body.pg-th-color .pg-ni.on{border:2px solid transparent;background:linear-gradient(#10151b,#10151b) padding-box,linear-gradient(90deg,#ffe600,#ff2d95,#a64dff,#18d6ff) border-box;box-shadow:0 0 16px rgba(255,45,149,.3)}
body.pg-th-color .pg-chip.on{border-color:#ffe600}
#pgTban.pg-tban-color .pg-tbx{background:#161a2a;border:1.5px solid #ff2d95;border-radius:10px;padding:8px 22px;box-shadow:0 0 20px rgba(255,45,149,.45),0 0 40px rgba(24,214,255,.25)}
#pgTban.pg-tban-color .pg-tbx b{flex-direction:row;gap:10px;align-items:baseline}#pgTban.pg-tban-color .pg-tb-t{font-size:19px}#pgTban.pg-tban-color .pg-tb-a{font-size:17px}
#pgTban.pg-tban-color .pg-ts1{margin-right:-70px;opacity:.9}#pgTban.pg-tban-color .pg-ts2{margin-left:-70px;opacity:.9;transform:rotate(140deg)}
body.pg-th-color #pgDeco .pg-spl{opacity:.75;filter:saturate(1.2)}
@media (max-width:1600px){#pgTban .pg-tb-a{display:none}#pgTban .pg-tb-t{font-size:16px}#pgTban i{display:none}}@media (max-width:1450px){#pgTban{display:none}}
@media (max-width:1500px){.pg-storebar .pg-chips{flex-wrap:nowrap;gap:6px}.pg-storebar .pg-chip{padding:0 9px;font-size:12.5px;height:32px}.pg-storebar .pg-search{width:240px}}
/* sign in */
body.pg-shell:has(#gate:not([hidden])) :is(#pgTop,#pgSide){display:none!important}
body.pg-shell #gate{padding:0!important;background:radial-gradient(circle at 50% 40%,#151a20,#07090c 75%)!important;overflow:auto}body.pg-shell #gate:not([hidden]){display:block!important}
.pg-gtop{position:sticky;top:0;height:68px;display:flex;align-items:center;gap:18px;padding:0 20px;border-bottom:1px solid #1d242c;-webkit-app-region:drag;background:rgba(9,12,16,.9);z-index:2}
.pg-gbrand{display:flex;align-items:center;gap:10px}.pg-gbrand img:first-child{height:42px}.pg-gbrand img:last-child{height:28px}.pg-gtop .pg-hub{height:40px;margin-left:8px}
.pg-gst{margin-left:auto;display:flex;align-items:center;gap:8px;font-size:13px;font-weight:500;color:#c9d1d8;letter-spacing:.04em}body.pg-app .pg-gst{margin-right:150px}.pg-gst i{width:8px;height:8px;border-radius:50%;background:var(--gr)}
.pg-pick{max-width:1000px;margin:60px auto 70px;padding:0 20px;display:flex;flex-direction:column;align-items:center}
.pg-ptitle{text-align:center;padding:14px 40px;position:relative;margin-bottom:34px}.pg-ptitle::before,.pg-ptitle::after{content:'';position:absolute;width:16px;height:16px;border:1.5px solid #8a949e}
.pg-ptitle::before{left:0;top:0;border-right:0;border-bottom:0}.pg-ptitle::after{right:0;bottom:0;border-left:0;border-top:0}.pg-ptitle h1{margin:0;font-size:36px;font-weight:800;letter-spacing:.02em;color:#fff;font-family:inherit}.pg-ptitle p{margin:4px 0 0;color:#b4bdc5;font-size:15.5px;font-weight:500;letter-spacing:.05em}
.pg-accs{display:flex;gap:22px;justify-content:center;flex-wrap:wrap;margin-bottom:34px}
.pg-acc{width:200px;padding:20px 14px 16px;border:1.5px solid #3a434d;border-radius:8px;background:linear-gradient(#1a2028,#12171d);color:#fff;cursor:pointer;display:flex;flex-direction:column;align-items:center;gap:6px;font-family:inherit}.pg-acc:hover{border-color:#8a949e}
.pg-aav{width:106px;height:106px;border-radius:50%;border:3px solid #59636e;display:grid;place-items:center;position:relative;margin-bottom:10px;background:#1c232b}
.pg-aav .av{width:100%!important;height:100%!important;border-radius:50%;display:grid!important;place-items:center;font-size:40px;overflow:hidden}.pg-aav .ic{width:48px;height:48px;color:#cfd6dc}.pg-aav>i{position:absolute;right:2px;bottom:4px;width:20px;height:20px;border-radius:50%;border:3px solid #12171d}.pg-aav>i.g{background:var(--gr)}.pg-aav>i.r{background:var(--am)}
.pg-aav.add{clip-path:polygon(25% 3%,75% 3%,100% 50%,75% 97%,25% 97%,0 50%);border-radius:0;border:0;background:#2a323b}
.pg-acc b{font-size:19px;font-weight:800;letter-spacing:.02em}.pg-acc em{font-style:normal;font-size:12.5px;font-weight:600;color:#d2d9df;border:1px solid #4a545e;padding:2px 8px;border-radius:3px}.pg-acc[data-op="0"] em{color:var(--gr);border-color:#2c6a3c}.pg-acc small{font-size:12.5px;font-weight:500;color:#9da8b2;letter-spacing:.03em}
.pg-cred{width:420px;max-width:100%;border:1.5px solid #3a434d;border-radius:8px;background:#11161c;position:relative}.pg-credh{text-align:center;font-size:16.5px;font-weight:700;letter-spacing:.03em;padding:12px;border-bottom:1.5px solid #3a434d;background:#161c23;border-radius:8px 8px 0 0}
body.pg-shell .pg-cred #gbox{position:static!important;transform:none!important;width:auto!important;max-width:none!important;margin:0!important;border:0!important;background:none!important;box-shadow:none!important;padding:16px 18px!important}
body.pg-shell .pg-cred #gbox>.brand,body.pg-shell .pg-cred #gbox>h1,body.pg-shell .pg-cred #gbox>p{display:none}
body.pg-shell .pg-cred #gbox input:not([type="checkbox"]){background:#0c1014!important;border:1.5px solid #3a434d!important;border-radius:4px!important;color:#e9edf1!important}
body.pg-shell .pg-cred #gbox .btn.buy{background:#f3f5f7!important;color:#0c1015!important;border:1.5px solid #fff!important;border-radius:4px!important;font-family:'Saira Stencil One',sans-serif!important;font-weight:400!important;font-size:17px!important;letter-spacing:.03em}
.pg-gfoot{position:fixed;left:20px;bottom:10px;font-size:12.5px;font-weight:500;color:#8f9aa5;letter-spacing:.04em}
@media (max-width:1100px){.pg-two,.pg-lib,.pg-eng2{grid-template-columns:1fr}.pg-tools{grid-template-columns:repeat(2,1fr)}}
@media (max-width:820px){#pgSide{width:64px;padding:16px 8px}.pg-ni span,.pg-sh,.pg-sfoot{display:none}body.pg-shell #main{margin-left:64px!important}.pg-hub,.pg-tabs b{display:none}#pgCards{grid-template-columns:repeat(2,1fr)}}
`;
// the app's letters: Saira Stencil One (the letters of the logos) for titles and labels, Saira for small reading text
const FONTS = `@font-face{font-family:'Saira Stencil One';src:url(fonts/saira-stencil-one.woff2) format('woff2');font-display:swap}
@font-face{font-family:'Saira';src:url(fonts/saira-400.woff2) format('woff2');font-weight:400;font-display:swap}@font-face{font-family:'Saira';src:url(fonts/saira-500.woff2) format('woff2');font-weight:500;font-display:swap}
@font-face{font-family:'Saira';src:url(fonts/saira-600.woff2) format('woff2');font-weight:600;font-display:swap}@font-face{font-family:'Saira';src:url(fonts/saira-700.woff2) format('woff2');font-weight:700;font-display:swap}`;
const st = document.createElement('style'); st.textContent = FONTS + CSS; document.head.appendChild(st);
const go = () => { try { build(); } catch (e) { console.warn('shell', e); } document.documentElement.classList.remove('pg-pre'); const ld = document.getElementById('pgLoad'); if (ld) { ld.classList.add('out'); setTimeout(() => ld.remove(), 500); } };
if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', go); else go();
startLicenses(); onLicenses(lic => { try { if (isApp && P.setLicenses) P.setLicenses(Object.keys(lic || {})); } catch (e) {} if (['profile', 'projects', 'enghub'].includes(viewOf())) render(); });
startAvatars(); onAvatar(img => { avCss(img); if (viewOf() === 'profile') render(); });
window.__pgShell = { tick, render, decorateCards, route, receipt, fitStore };
