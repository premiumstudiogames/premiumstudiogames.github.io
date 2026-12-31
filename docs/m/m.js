/* Premium Games mobile (00.00.01) — the phone app of the PC store, on the same accounts and the same database:
   the store and buying, your library and installing / starting games on your PC from the phone (Realtime Database
   devices/<uid>/<pc>, kept by the PC app's watcher), friends and messages (the PC's Firestore paths, social.js), and signing
   the PC in by scanning its QR code (shell.js qrSignIn). It lives at premiumstudiogames.github.io/m/ (same site as the store,
   so a sign-in in either one counts in both) and runs as an installed app: the Android app wraps it, the iPhone adds it to
   the Home Screen. */
import { initializeApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth, onAuthStateChanged, signInWithEmailAndPassword, signOut, sendPasswordResetEmail, setPersistence, browserLocalPersistence } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getFirestore, doc, getDoc, getDocs, setDoc, addDoc, updateDoc, collection, onSnapshot, query, where, orderBy, limit, writeBatch, serverTimestamp, arrayUnion, arrayRemove } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";
import { getDatabase, ref, onValue, push, set, serverTimestamp as rtNow } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-database.js";
import { GAMES as GAMES_DATA, PICS, REQ } from "../games-data.js?v=2";
import { watchOfficial, applyOfficial, pageToGame } from "../store-live.js?v=2";
import { SOON } from "../soon.js?v=2";
import { makeRTC } from "../rtc.js?v=4";
import { startAvatars, onAvatar, pickPicture, setAvatar, myAvatar } from "../avatar.js?v=1";
import { startLicenses, onLicenses, licensesSection } from "../licenses.js?v=1";

const VERSION = "00.00.23";   // m/version.json says the newest one: a different one there and the app updates itself
const FB = { apiKey: "AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0", authDomain: "premium-studio-f9bc9.firebaseapp.com", projectId: "premium-studio-f9bc9",
  storageBucket: "premium-studio-f9bc9.firebasestorage.app", messagingSenderId: "113306830657", appId: "1:113306830657:web:ac19723291cb10e7ca83c0",
  databaseURL: "https://premium-studio-f9bc9-default-rtdb.firebaseio.com" };
const fb = initializeApp(FB), auth = getAuth(fb), fs = getFirestore(fb), db = getDatabase(fb);
const persisted = setPersistence(auth, browserLocalPersistence).catch(() => {});   // the same place the PC store keeps it
const AUTH_KEY = `firebase:authUser:${FB.apiKey}:[DEFAULT]`;
if ('serviceWorker' in navigator && !window.Capacitor) navigator.serviceWorker.register('sw.js').catch(() => {});

/* ---------------- helpers ---------------- */
const $ = (s, r = document) => r.querySelector(s), $$ = (s, r = document) => [...r.querySelectorAll(s)];
const esc = s => String(s == null ? "" : s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const LS = { get(k, d) { try { const v = localStorage.getItem(k); return v == null ? d : JSON.parse(v); } catch (e) { return d; } }, set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} } };
let LANG = LS.get('pg-lang', 'en');   // the PC app's setting (same site): its terminal labels in English or Arabic
const T = (en, ar) => LANG === 'ar' ? ar : en;
const money = p => p === 0 ? T('FREE', 'مجاني') : "$" + Number(p).toLocaleString("en-US", { minimumFractionDigits: 2, maximumFractionDigits: 2 });
const finalPrice = (base, pct) => base * (100 - pct) / 100;   // the same arithmetic as the security rules
const tsMs = t => !t ? 0 : typeof t === "number" ? t : t.toMillis ? t.toMillis() : 0;
const hm = ms => { try { return new Date(ms).toLocaleTimeString("en-GB", { hour: "2-digit", minute: "2-digit" }); } catch (e) { return ""; } };
const dayOf = ms => { const d = new Date(ms), n = new Date(); const y = new Date(n); y.setDate(n.getDate() - 1);
  if (d.toDateString() === n.toDateString()) return T('TODAY', 'اليوم'); if (d.toDateString() === y.toDateString()) return T('YESTERDAY', 'أمس');
  return d.toLocaleDateString("en-GB", { day: "2-digit", month: "short", year: "numeric" }); };
const ago = ms => { const s = Math.max(0, (Date.now() - ms) / 1000); if (s < 60) return T('NOW', 'الآن'); if (s < 3600) return Math.floor(s / 60) + T('m', 'د'); if (s < 86400) return Math.floor(s / 3600) + T('h', 'س'); return dayOf(ms); };
const gb = b => b >= 1073741824 ? (b / 1073741824).toFixed(1) + " GB" : (b / 1048576).toFixed(b > 10485760 ? 0 : 1) + " MB";
function toast(t) { const e = $('#toast'); e.textContent = t; e.classList.add('on'); clearTimeout(toast.t); toast.t = setTimeout(() => e.classList.remove('on'), 2800); }
const IC = {
  store: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"><path d="M3 9l1.5-5h15L21 9"/><path d="M3 9h18v2a3 3 0 0 1-6 0 3 3 0 0 1-6 0 3 3 0 0 1-6 0z"/><path d="M5 13v7h14v-7M10 20v-5h4v5"/></svg>',
  lib: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"><path d="M4 4h4v16H4zM10 4h4v16h-4z"/><path d="M16.2 5.1l3.8-1 3 15.5-3.8 1z" transform="translate(-2 0)"/></svg>',
  qr: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"><path d="M4 4h6v6H4zM14 4h6v6h-6zM4 14h6v6H4z"/><path d="M14 14h2v2h-2zM18 14h2v2M14 18h2v2h4v-4"/></svg>',
  com: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"><path d="M4 5h11v8H8l-4 3z"/><path d="M15 9h5v8l-3-2h-6v-2"/></svg>',
  set: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"><circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.7 1.7 0 0 0 .3 1.8l.1.1a2 2 0 1 1-2.8 2.8l-.1-.1a1.7 1.7 0 0 0-1.8-.3 1.7 1.7 0 0 0-1 1.5V21a2 2 0 1 1-4 0v-.1a1.7 1.7 0 0 0-1.1-1.5 1.7 1.7 0 0 0-1.8.3l-.1.1a2 2 0 1 1-2.8-2.8l.1-.1a1.7 1.7 0 0 0 .3-1.8 1.7 1.7 0 0 0-1.5-1H3a2 2 0 1 1 0-4h.1a1.7 1.7 0 0 0 1.5-1.1 1.7 1.7 0 0 0-.3-1.8l-.1-.1a2 2 0 1 1 2.8-2.8l.1.1a1.7 1.7 0 0 0 1.8.3H9a1.7 1.7 0 0 0 1-1.5V3a2 2 0 1 1 4 0v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.8-.3l.1-.1a2 2 0 1 1 2.8 2.8l-.1.1a1.7 1.7 0 0 0-.3 1.8V9a1.7 1.7 0 0 0 1.5 1H21a2 2 0 1 1 0 4h-.1a1.7 1.7 0 0 0-1.5 1z"/></svg>',
  bell: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 2a6 6 0 0 0-6 6v5l-2 3h16l-2-3V8a6 6 0 0 0-6-6zm0 20a2.5 2.5 0 0 0 2.4-2h-4.8A2.5 2.5 0 0 0 12 22z"/></svg>',
  search: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="11" cy="11" r="7"/><path d="M20 20l-4-4"/></svg>',
  grid: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="4" y="4" width="7" height="7" rx="1"/><rect x="13" y="4" width="7" height="7" rx="1"/><rect x="4" y="13" width="7" height="7" rx="1"/><rect x="13" y="13" width="7" height="7" rx="1"/></svg>',
  rows: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="4" y="4" width="16" height="7" rx="1"/><rect x="4" y="13" width="16" height="7" rx="1"/></svg>',
  mix: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="4" y="4" width="16" height="7" rx="1"/><rect x="4" y="13" width="7" height="7" rx="1"/><rect x="13" y="13" width="7" height="7" rx="1"/></svg>',
  phone: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M6.6 10.8a15.1 15.1 0 0 0 6.6 6.6l2.2-2.2a1 1 0 0 1 1-.25 11.4 11.4 0 0 0 3.6.57 1 1 0 0 1 1 1V20a1 1 0 0 1-1 1A17 17 0 0 1 3 4a1 1 0 0 1 1-1h3.5a1 1 0 0 1 1 1c0 1.25.2 2.45.57 3.57a1 1 0 0 1-.25 1z"/></svg>',
  hang: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M12 9c-1.6 0-3.15.25-4.6.72v3.1c0 .4-.23.74-.56.9-.98.49-1.87 1.12-2.66 1.85-.18.18-.43.28-.7.28-.28 0-.53-.11-.71-.29L.29 13.08a.996.996 0 0 1 0-1.41C3.34 8.78 7.46 7 12 7s8.66 1.78 11.71 4.67c.18.18.29.43.29.71 0 .28-.11.53-.29.71l-2.48 2.48c-.18.18-.43.29-.71.29-.27 0-.52-.11-.7-.28a11.27 11.27 0 0 0-2.67-1.85.996.996 0 0 1-.56-.9v-3.1C15.15 9.25 13.6 9 12 9z"/></svg>',
  mic: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3"/></svg>',
  micoff: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="9" y="3" width="6" height="11" rx="3"/><path d="M5 11a7 7 0 0 0 14 0M12 18v3M3 3l18 18"/></svg>',
  spk: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M4 9h4l5-4v14l-5-4H4z"/><path d="M16 9a4 4 0 0 1 0 6M18.5 6.5a8 8 0 0 1 0 11"/></svg>',
  spkoff: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M4 9h4l5-4v14l-5-4H4z"/><path d="M16 9l5 6M21 9l-5 6"/></svg>',
  screen: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><rect x="3" y="4" width="18" height="12" rx="1.5"/><path d="M8 20h8M12 16v4M12 13V7M9 10l3-3 3 3"/></svg>',
  back: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M15 5l-7 7 7 7"/></svg>',
  pc: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6"><rect x="3" y="4" width="18" height="12" rx="1.5"/><path d="M8 20h8M12 16v4"/></svg>',
  dl: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><path d="M12 4v11M7 10l5 5 5-5M5 20h14"/></svg>',
  play: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M7 4l13 8-13 8z"/></svg>',
  power: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="M12 3v9"/><path d="M6.4 6.6a8 8 0 1 0 11.2 0"/></svg>',
  stop: '<svg viewBox="0 0 24 24" fill="currentColor"><rect x="6" y="6" width="12" height="12" rx="1"/></svg>',
  eye: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8"><path d="M2 12s3.6-7 10-7 10 7 10 7-3.6 7-10 7S2 12 2 12z"/><circle cx="12" cy="12" r="3"/></svg>',
  send: '<svg viewBox="0 0 24 24" fill="currentColor"><path d="M3 20l18-8L3 4v6l12 2-12 2z"/></svg>',
  info: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><circle cx="12" cy="12" r="9"/><path d="M12 8h.01M11 12h1v5h1"/></svg>',
  cam: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.6"><path d="M4 7h3l2-3h6l2 3h3v13H4z"/><circle cx="12" cy="13" r="4"/></svg>',
  user: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"><circle cx="12" cy="8" r="4"/><path d="M4 21a8 8 0 0 1 16 0"/></svg>',
  ok: '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4"><path d="M5 12l5 5 9-10"/></svg>',
};

/* ---------------- the games: ours, Premium Engine games (catalog.json) and the coming ones ---------------- */
const GAMES = GAMES_DATA.filter(g => !g.hidden).map(g => ({ ...g }));
const ALLG = [...GAMES_DATA];
const PG_PICS = {};
const SOON_BY = Object.fromEntries(SOON.map(s => [s.id, s]));
const byId = id => ALLG.find(g => g.id === id);
const RANK = { demo: 0, std: 1, gold: 2, dev: 3 };
const GENRE = { ACTION: /أكشن|اكشن|قتال|حرب|إطلاق|action|shoot/i, HORROR: /رعب|horror/i, SANDBOX: /بناء|ساندبوكس|عالم مفتوح|بلوك|sandbox|craft|build/i, STRATEGY: /استراتيج|strategy/i, SIMULATION: /محاكاة|simulat|سباق|racing/i };
const CHIPS = ['ALL', 'ACTION', 'HORROR', 'SANDBOX', 'STRATEGY', 'SIMULATION', 'UPCOMING'];
const CHIP_AR = { ALL: 'الكل', ACTION: 'أكشن', HORROR: 'رعب', SANDBOX: 'ساندبوكس', STRATEGY: 'استراتيجية', SIMULATION: 'محاكاة', UPCOMING: 'قريبًا' };
const picsOf = id => (PICS[id] || (PG_PICS[id] ? [PG_PICS[id].cover, ...(PG_PICS[id].shots || [])].filter(Boolean) : null) ||
  (SOON_BY[id] ? (SOON_BY[id].plain ? [] : [`img/soon/${id}.jpg`, ...[1, 2, 3].map(k => `img/soon/g/${id}-${k}.jpg`)]) : [])).map(u => /^https?:/.test(u) ? u : '../' + u);
const coverOf = id => picsOf(id)[0] || '';
const pic = (src, cls = '') => `<i class="ph"></i>${src ? `<img class="${cls}" src="${esc(src)}" alt="" loading="lazy" decoding="async" onerror="this.remove()">` : ''}`;
const titleOf = g => g.en || g.title;
let SALES = {};
const saleOf = gid => { const s = SALES[gid]; return s && s.pct > 0 && tsMs(s.ends) > Date.now() ? s : null; };
const priceNow = (gid, p) => { const s = saleOf(gid); return s && p > 0 ? finalPrice(p, s.pct) : p; };
async function loadCatalog() {
  try { const c = await fetch('../catalog.json', { cache: 'no-store' }).then(r => r.ok ? r.json() : null); if (!c || !Array.isArray(c.games)) return;
    for (const x of c.games) { if (!x || !/^[a-z0-9][a-z0-9-]{2,39}$/.test(x.id || '') || byId(x.id) || !x.dist) continue;
      const lines = t => String(t || '').split(/\n+/).map(s => s.trim()).filter(Boolean);
      const g = { id: x.id, title: x.title || x.titleEn, en: String(x.titleEn || x.title || '').toUpperCase(), sub: x.sub || '', tagline: x.sub || '', about: lines(x.about), feat: lines(x.features),
        tags: String(x.tags || '').split(/[,،]/).map(s => s.trim()).filter(Boolean), pcOnly: true, engineGame: true,
        editions: (x.editions || []).map(e => ({ id: String(e.id), name: String(e.name || e.id), price: Math.max(0, +e.price || 0), d: String(e.d || '') })) };
      if (!g.editions.length) continue; GAMES.push(g); ALLG.push(g); PG_PICS[x.id] = { cover: x.cover || '', shots: x.shots || [] };
      const R = x.req || {}, row = o => [["النظام", o.os], ["المعالج", o.cpu], ["الذاكرة", o.ram], ["كرت الشاشة", o.gpu], ["المساحة", o.disk]].filter(r => r[1]);
      if (R.min || R.rec) REQ[x.id] = { min: row(R.min || {}), rec: row(R.rec || {}) }; }
    draw();
  } catch (e) {}
}

/* ---------------- state ---------------- */
let user = null, PROFILE = {}, LIB = {}, DEVS = {}, FR = {}, GROUPS = {}, LAST = {}, subs = {};
const OWNED_OK = ['free', 'paid', 'granted', 'plus'];
const off = k => { if (subs[k]) { try { subs[k](); } catch (e) {} delete subs[k]; } };
const keep = (k, f) => { off(k); subs[k] = f; };
const libGame = (gid, v) => gid === 'blockfall' && v.edition === 'dev' ? 'blockfall-dev' : gid;
function ownedEds(gid) { return Object.values(LIB).filter(v => libGame(v.game, v) === gid && OWNED_OK.includes(v.status)).map(v => v.edition); }
function pendingEds(gid) { return Object.values(LIB).filter(v => libGame(v.game, v) === gid && v.status === 'pending').map(v => v.edition); }
const owns = gid => ownedEds(gid).length > 0;
const bestEd = gid => ownedEds(gid).sort((a, b) => (RANK[b] ?? 1) - (RANK[a] ?? 1))[0] || '';
const covered = (gid, ed) => ownedEds(gid).some(o => o === ed || ((RANK[o] ?? 1) >= (RANK[ed] ?? 1) && ed !== 'demo' && o !== 'demo') || (ed === 'demo' && o !== 'demo'));
const onlineDevs = () => Object.entries(DEVS).filter(([, d]) => d && d.online);
const readMap = () => LS.get('pgm-read', {}), setRead = (k, t) => { const m = readMap(); m[k] = Math.max(m[k] || 0, t); LS.set('pgm-read', m); };

/* ---------------- frame ---------------- */
const app = $('#app');
const TABS = [['store', IC.store, 'STORE', 'المتجر'], ['library', IC.lib, 'LIBRARY', 'المكتبة'], ['qr', IC.qr, 'QR CODE', 'QR'], ['community', IC.com, 'COMMUNITY', 'المجتمع'], ['settings', IC.set, 'SETTINGS', 'الإعدادات']];
let tab = 'store', route = { tab: 'store' }, store = { chip: 'ALL', q: '', soonN: 16 }, comTab = 'chats';
function frame() {
  app.innerHTML = `<header class="top"><div class="in">
      <a class="brand" href="#store"><img class="bi" src="../img/brand/gems-icon.png" alt=""><img class="bt" src="../img/brand/gems-text.png" alt="PREMIUM GAMES"></a>
      <span class="hub"><span>MOBILE</span><span>COMPANION</span></span>
      <div class="tr"><button class="ibtn" id="bell" type="button" aria-label="${T('Notifications', 'الإشعارات')}">${IC.bell}<span class="nb" hidden></span></button><a class="av" id="meAv" href="#settings"></a></div></div></header>
    <div class="views">${TABS.map(([id]) => `<section class="view" data-v="${id}" hidden></section>`).join('')}<section class="view push" id="push" hidden></section></div>
    <nav class="dock">${TABS.map(([id, ic, en, ar]) => `<button type="button" data-tab="${id}">${ic}<span>${T(en, ar)}</span><span class="nb" hidden></span></button>`).join('')}</nav>`;
  $('#bell').onclick = () => { comTab = 'requests'; go('#community'); };
  requestAnimationFrame(() => { const tp = $('.top'); if (tp) document.documentElement.style.setProperty('--topH', tp.offsetHeight + 'px'); themeApply(); });
  $$('.dock button').forEach(b => b.onclick = () => { if (b.dataset.tab === tab && !route.push) { const v = $(`.view[data-v="${tab}"]`); v.scrollTo({ top: 0, behavior: 'smooth' }); } go('#' + b.dataset.tab); });
}
// a page comes in like on the PC store (pgIn): restart the animation each time
function enter(el) { if (!el) return; el.classList.remove('in'); void el.offsetWidth; el.classList.add('in'); }
function go(h) { if (location.hash === h) onRoute(); else location.hash = h; }
function parse() { const h = decodeURIComponent(location.hash.slice(1)) || 'store'; const [a, ...r] = h.split('/'); const id = r.join('/');
  if (a === 'game' && id) return { tab: tab || 'store', push: 'game', id };
  if (a === 'chat' && id) return { tab: 'community', push: 'chat', id };
  return { tab: TABS.some(t => t[0] === a) ? a : 'store' }; }
function onRoute() {
  if (!user) return;
  const r = parse(), was = route; route = r;
  if (r.tab !== tab || !$(`.view[data-v="${r.tab}"]`).innerHTML) setTab(r.tab);
  const p = $('#push');
  if (r.push) { const fresh = !was.push || was.id !== r.id; p.hidden = false; drawPush(); if (fresh) { p.scrollTop = 0; enter(p); } }
  else if (!p.hidden) { p.hidden = true; p.innerHTML = ''; p.style.padding = ''; chatOff(); enter($(`.view[data-v="${tab}"]`)); }
}
function setTab(t) {
  if (tab === 'qr' && t !== 'qr') qrStop();
  tab = t; $$('.view[data-v]').forEach(v => { v.hidden = v.dataset.v !== t; }); enter($(`.view[data-v="${t}"]`));
  $$('.dock button').forEach(b => b.classList.toggle('on', b.dataset.tab === t));
  drawTab(t); if (t === 'community') comStart(); if (t === 'qr') qrStart();
}
function draw() { if (!user) return; if (tab !== 'qr') drawTab(tab); if (route.push === 'game') drawPush(); drawBadges(); }   // a chat or the camera is never redrawn under you
function drawTab(t) { const v = $(`.view[data-v="${t}"]`); if (!v) return;
  if (t === 'store') drawStore(v); else if (t === 'library') drawLibrary(v); else if (t === 'qr') drawQr(v); else if (t === 'community') drawCommunity(v); else if (t === 'settings') drawSettings(v); }
function drawPush() { const p = $('#push'); if (route.push === 'game') drawGame(p, route.id); else if (route.push === 'chat') drawChat(p, route.id); }
function drawBadges() {
  const req = Object.values(FR).filter(f => f.status === 'in').length, rm = readMap();
  const unread = Object.entries(LAST).filter(([k, m]) => m && m.from !== (user && user.uid) && tsMs(m.at) > (rm[k] || 0)).length;
  const bn = $('#bell .nb'); if (bn) { bn.hidden = !req; bn.textContent = req; }
  const cb = $('.dock [data-tab="community"] .nb'); if (cb) { cb.hidden = !(req + unread); cb.textContent = req + unread; }
  const av = $('#meAv'); if (av) { const img = myAvatar(); av.textContent = img ? '' : ((PROFILE.username || PROFILE.name || (user && user.email) || '?')[0] || '?').toUpperCase(); av.style.background = img ? `url("${img}") center/cover no-repeat` : ''; }
}
window.addEventListener('hashchange', onRoute);
startLicenses(); onLicenses(() => { if (tab === 'settings' && !route.push && user) drawTab('settings'); });
startAvatars(); onAvatar(() => { drawBadges(); if (tab === 'settings' && !route.push && user) drawTab('settings'); });

/* ---------------- sign in ---------------- */
function drawLogin(msg) {
  app.innerHTML = `<div class="login">
    <img class="li" src="../img/brand/gems-icon.png" alt=""><img class="lt" src="../img/brand/gems-text.png" alt="PREMIUM GAMES">
    <div class="ls">MOBILE COMPANION // ACCESS TERMINAL</div>
    <form class="cred" id="lf" novalidate><span class="cn a"></span><span class="cn b"></span><span class="cn c"></span><span class="cn d"></span>
      <div class="credh">${T('CREDENTIALS VERIFICATION // SIGN IN', 'التحقق من الهوية // تسجيل الدخول')}</div>
      <div class="credb">
        <label class="fl" for="le">الإيميل</label><div class="fi"><input id="le" type="email" inputmode="email" autocomplete="username" placeholder="name@example.com" dir="ltr"></div>
        <label class="fl" for="lp">كلمة السر</label><div class="fi"><input id="lp" type="password" autocomplete="current-password" placeholder="••••••••" dir="ltr"><button class="eye" type="button" id="leye" aria-label="إظهار كلمة السر">${IC.eye}</button></div>
        <div class="err" id="lerr">${esc(msg || '')}</div>
        <button class="btn w full" id="lgo" type="submit">${T('SIGN IN', 'تسجيل الدخول')}</button>
        <div class="lrow" style="margin:14px 0 0;justify-content:center"><button class="link" type="button" id="lfg">نسيت كلمة السر؟</button></div>
      </div></form>
    <div class="lfoot">ما عندك حساب؟ <a href="../" id="lnew">أنشئ حسابك في المتجر</a></div>
    <div class="lterm">TERMINAL: SECURE // MOBILE COMPANION ${VERSION}</div></div>`;
  const e = $('#le'), p = $('#lp'), err = $('#lerr'), b = $('#lgo');
  e.value = LS.get('pgm-email', '');
  $('#leye').onclick = () => { p.type = p.type === 'password' ? 'text' : 'password'; };
  $('#lf').onsubmit = async ev => { ev.preventDefault(); err.textContent = '';
    const em = e.value.trim(), pw = p.value; if (!/^\S+@\S+\.\S+$/.test(em)) { err.textContent = 'اكتب الإيميل صح'; e.focus(); return; } if (!pw) { err.textContent = 'اكتب كلمة السر'; p.focus(); return; }
    b.disabled = true; b.innerHTML = '<i class="sp"></i>';
    try { await persisted; await signInWithEmailAndPassword(auth, em, pw); LS.set('pgm-email', em); }
    catch (x) { const c = x && x.code || ''; err.textContent = /invalid-credential|wrong-password|user-not-found|invalid-email/.test(c) ? 'الإيميل أو كلمة السر غلط' : /too-many/.test(c) ? 'محاولات كثيرة، جرّب بعد شوي' : /network/.test(c) ? 'تأكد من اتصال الإنترنت' : 'حدثت مشكلة غير معروفة، يرجى المحاولة مرة أخرى.';
      b.disabled = false; b.textContent = T('SIGN IN', 'تسجيل الدخول'); } };
  $('#lfg').onclick = async () => { const em = e.value.trim(); if (!/^\S+@\S+\.\S+$/.test(em)) { err.textContent = 'اكتب إيميلك فوق، وبعدين اضغط نسيت كلمة السر'; e.focus(); return; }
    try { await sendPasswordResetEmail(auth, em); err.style.color = 'var(--gr)'; err.textContent = 'أرسلنا لك رابط تغيير كلمة السر على الإيميل'; } catch (x) { err.style.color = ''; err.textContent = 'ما قدرنا نرسل الرابط، تأكد من الإيميل'; } };
}

/* ---------------- store ---------------- */
function gameBadge(g) {
  if (g.soon) return `<span class="badge soon"><i></i>${T('SOON', 'قريبًا')}</span>`;
  if (owns(g.id)) return `<span class="badge own">${T('OWNED', 'مملوكة')}</span>`;
  if (pendingEds(g.id).length) return `<span class="badge pend">${T('PENDING', 'بانتظار الدفع')}</span>`;
  return `<span class="badge ok"><i></i>${T('AVAILABLE', 'متاحة')}</span>`;
}
function priceTag(g) { if (g.soon) return `<span class="soon">${T('SOON', 'قريبًا')}</span>`;
  const ps = g.editions.filter(e => typeof e.price === 'number'); if (!ps.length) return '';
  const paid = ps.filter(e => e.price > 0); if (!paid.length) return `<span class="free">${T('FREE', 'مجاني')}</span>`;
  const std = paid.find(e => e.id === 'std') || paid[0]; return `<span class="num">${money(Math.round(priceNow(g.id, std.price) * 100) / 100)}</span>`; }
const soonGame = s => ({ id: s.id, title: s.title, en: s.title.toUpperCase(), soon: true, sub: s.genreAr || '', tagline: s.tagline || '', tags: [s.genreAr || ''], when: s.when || '', editions: [], genre: s.genre });
function matches(g) {
  const q = store.q.trim().toLowerCase(); if (q && !(`${g.title} ${g.en || ''} ${g.sub || ''} ${(g.tags || []).join(' ')}`.toLowerCase().includes(q))) return false;
  if (store.chip === 'ALL') return true; if (store.chip === 'UPCOMING') return !!g.soon;
  return GENRE[store.chip].test(`${(g.tags || []).join(' ')} ${g.sub || ''} ${g.genre || ''}`);
}
/* ads in the games list: one after every 16 games, in four shapes (rows x columns of game squares) taking turns: 2x2, 2x1, 1x2
   and 4x2 (the whole screen). They show our own games (ours first, then the coming ones), each opening its page. */
const AD_SHAPES = [[2, 2], [2, 1], [1, 2], [4, 2]];
function adGames() { return [...GAMES.filter(g => coverOf(g.id)), ...SOON.filter(x => !x.plain).map(soonGame)]; }
function adOne(g, r, c) {
  const more = r >= 4 ? (g.about && g.about[0]) || g.tagline || g.sub || '' : g.tagline || g.sub || '';
  return `<div class="ad ad${r}x${c}" data-game="${esc(g.id)}" style="grid-row:span ${r};grid-column:span ${c}"><div class="ad-pic">${pic(coverOf(g.id))}<span class="badge ad-tag">${T('AD', 'إعلان')}</span></div>
    <div class="ad-tx"><b>${esc(titleOf(g))}</b><small>${esc(more)}</small><span class="btn sm w">${g.soon ? T('COMING SOON', 'قريبًا') : owns(g.id) ? T('PLAY', 'العب') : T('VIEW', 'شاهد')}</span></div></div>`;
}
function adTile(n) {   // the picture on top, the bottom half for the writing; a 2x1 always comes as a pair side by side
  const [r, c] = AD_SHAPES[n % AD_SHAPES.length], pool = adGames(); if (!pool.length) return '';
  const g = pool[(n * 7 + 3) % pool.length];
  return c === 1 ? adOne(g, r, 1) + adOne(pool[(n * 7 + 4) % pool.length], r, 1) : adOne(g, r, c);
}
function withAds(list) { let out = '', n = 0; list.forEach((g, i) => { out += card(g); if ((i + 1) % 16 === 0) out += adTile(n++); }); return out; }
const card = g => `<div class="card" data-game="${esc(g.id)}"><div class="pic">${pic(coverOf(g.id))}${gameBadge(g)}</div><div class="cb"><b>${esc(titleOf(g))}</b>${priceTag(g)}</div></div>`;
function drawStore(v) {
  rowScroll(v);
  const keepY = v.scrollTop, hero = GAMES.filter(g => coverOf(g.id));
  // one list like the PC store: our games first, the coming ones after them, more with SHOW MORE
  const list = GAMES.filter(matches), soon = SOON.map(soonGame).filter(matches), all = [...list, ...soon], shown = all.slice(0, list.length + store.soonN);
  v.innerHTML = `<label class="search">${IC.search}<input id="sq" type="search" placeholder="${T('SEARCH STORE...', 'ابحث في المتجر...')}" value="${esc(store.q)}" enterkeyhint="search"></label>
    <div class="chips">${CHIPS.map(c => `<button type="button" class="chip${store.chip === c ? ' on' : ''}" data-chip="${c}">${T(c, CHIP_AR[c])}</button>`).join('')}</div>
    ${!store.q && store.chip === 'ALL' ? `<div class="h">${T('ACTIVE OPERATIONS', 'العمليات النشطة')} <em>// ${T('FEATURED', 'مميزة')}</em></div>
      <div class="hero" id="hero"></div><div class="dots">${hero.map(() => '<i></i>').join('')}</div>` : ''}
    ${all.length ? `<div class="h">${T('DEPLOYMENT OPERATIONS', 'الألعاب')} <em>// ${T('FEATURED GAMES', 'الألعاب المميزة')}</em><small>${all.length}</small></div><div class="grid">${withAds(shown)}</div>
      <div class="tail">${all.length > shown.length ? `<button class="btn sm" type="button" id="smore">${T('SHOW MORE', 'عرض المزيد')}</button>` : ''}<div class="foot">TERMINAL: SECURE // MOBILE COMPANION ${VERSION}</div></div>` : ''}
    ${!list.length && !soon.length ? `<div class="empty">${IC.search}ما لقينا لعبة بهالاسم</div><div class="foot">TERMINAL: SECURE // MOBILE COMPANION ${VERSION}</div>` : ''}`;
  v.scrollTop = keepY;
  const sq = $('#sq', v); sq.oninput = () => { store.q = sq.value; clearTimeout(drawStore.t); drawStore.t = setTimeout(() => { const pos = sq.selectionStart; drawStore(v); const n = $('#sq', v); n.focus(); try { n.setSelectionRange(pos, pos); } catch (e) {} }, 250); };
  $$('[data-chip]', v).forEach(b => b.onclick = () => { store.chip = b.dataset.chip; store.soonN = 16; drawStore(v); });
  const sm = $('#smore', v); if (sm) sm.onclick = () => { store.soonN += 16; drawStore(v); };
  heroDraw(false); fitRows(v); heroTimer(); snowOnSearch();
  const h = $('#hero', v); if (h) { let x0 = null, y0 = 0;   // a swipe changes the feature, like the PC's arrows
    h.ontouchstart = e => { x0 = e.touches[0].clientX; y0 = e.touches[0].clientY; };
    h.ontouchend = e => { if (x0 === null) return; const dx = e.changedTouches[0].clientX - x0, dy = e.changedTouches[0].clientY - y0; x0 = null;
      if (Math.abs(dx) > 40 && Math.abs(dx) > Math.abs(dy)) { heroI += dx < 0 ? 1 : -1; heroDraw(true); heroTimer(); heroSwiped = Date.now(); } };
    $$('.dots i', v).forEach((d, k) => d.onclick = () => { heroI = k; heroDraw(true); heroTimer(); }); }
}
/* scrolling like the PC store, with the phone's full speed: a flick runs as fast and as far as the phone throws it, and when it
   comes to rest it glides (the PC's spring, smoothTo) onto the nearest stop: the top, a whole row of games, or the end */
function smoothTo(el, top) { const max = el.scrollHeight - el.clientHeight; el.__t = Math.max(0, Math.min(max, top)); if (el.__a) return;
  const A = el.__a = { y: el.scrollTop, v: 0, set: el.scrollTop, t: performance.now() }, W = 11;
  const step = t => { if (el.__a !== A) return; if (Math.abs(el.scrollTop - A.set) > 3) { el.__a = null; return; }
    const dt = Math.min(.05, (t - A.t) / 1000); A.t = t; const T = el.__t; for (let i = 0; i < 4; i++) { const h = dt / 4; A.v += (W * W * (T - A.y) - 2 * W * A.v) * h; A.y += A.v * h; }
    if (Math.abs(T - A.y) < .5 && Math.abs(A.v) < 8) A.y = T; el.scrollTop = A.y; A.set = el.scrollTop; if (A.y === T) el.__a = null; else requestAnimationFrame(step); };
  requestAnimationFrame(step); }
function stopsOf(v) { const vt = v.getBoundingClientRect().top - v.scrollTop, gap = parseFloat(getComputedStyle(v).getPropertyValue('--rgap')) || 10, set = new Set([0]);
  { const g = $('.grid', v); if (g) { const top = g.getBoundingClientRect().top - vt, step = (parseFloat(getComputedStyle(v).getPropertyValue('--row')) || 0) + gap;
      if (step > gap) for (let y = 0; y <= g.offsetHeight + 1; y += step) set.add(Math.round(top + y - gap)); } }
  set.add(v.scrollHeight - v.clientHeight); return [...set].filter(x => x >= 0).sort((a, b) => a - b); }
function rowScroll(v) {
  // the finger moves the list 1:1; letting go throws it as far as the flick's speed carries it, and one smooth spring (the PC's)
  // takes it there and lands it on the nearest whole row — one motion, no second jump
  if (v.__rows) return; v.__rows = true; v.style.touchAction = 'pan-x';
  let y0 = 0, x0 = 0, s0 = 0, axis = '', pts = [];
  v.addEventListener('touchstart', e => { const t = e.touches[0]; y0 = t.clientY; x0 = t.clientX; s0 = v.scrollTop; axis = ''; pts = [[t.clientY, e.timeStamp]]; v.__a = null; }, { passive: true });
  v.addEventListener('touchmove', e => { if (v.__drag) return; const t = e.touches[0], dy = t.clientY - y0, dx = t.clientX - x0;
    if (!axis) { if (Math.abs(dx) < 6 && Math.abs(dy) < 6) return; axis = Math.abs(dy) > Math.abs(dx) ? 'y' : 'x'; }
    if (axis !== 'y') return; e.preventDefault();
    const max = v.scrollHeight - v.clientHeight; let y = s0 - dy; if (y < 0) y = y / 3; if (y > max) y = max + (y - max) / 3; v.scrollTop = y;   // a soft edge
    pts.push([t.clientY, e.timeStamp]); if (pts.length > 6) pts.shift(); }, { passive: false });
  v.addEventListener('touchend', e => { if (axis !== 'y' || v.__drag) return; const a = pts[0], b = pts[pts.length - 1], dt = Math.max(1, b[1] - a[1]);
    let vel = (a[0] - b[0]) / dt; if (e.timeStamp - b[1] > 80) vel = 0;   // held still before letting go: no throw
    const aim = v.scrollTop + vel * 380, st = stopsOf(v); let best = st[0]; for (const p of st) if (Math.abs(p - aim) < Math.abs(best - aim)) best = p;
    smoothTo(v, best); }, { passive: true });
}
// 4 whole rows of games fill the store's screen (2 across), like the PC store's whole rows
function fitRows(v) { v = v || $(`.view[data-v="${tab}"]`); if (!v || v.hidden || !['store', 'library'].includes(v.dataset.v)) return; const gap = 10, H = v.clientHeight;
  const ROWS = 4, row = Math.max(96, (H - gap * (ROWS + 1)) / ROWS);   // exact: the next row starts right at the bottom edge
  v.style.setProperty('--row', row + 'px'); v.style.setProperty('--rgap', gap + 'px');
  // the top (search, filters, the featured game) ends on a row line too, so at the top no game shows cut either: the featured
  // picture grows by what's left to the next whole row
  const grid = $('.grid', v), step = row + gap; if (!grid) return;
  const sp = $('.lsp', v); if (sp) {   // the library: the room left to the next whole row is shared out among the PC squares (a little taller each), no empty gap
    const ds = $$('.ltop .dev', v); ds.forEach(d => { d.style.minHeight = ''; }); const extra = (step - ((grid.offsetTop - gap) % step)) % step;
    if (ds.length) { const h0 = ds.map(d => d.offsetHeight); ds.forEach((d, k) => { d.style.minHeight = (h0[k] + extra / ds.length) + 'px'; }); sp.style.height = '0px'; } else sp.style.height = extra + 'px'; return; }
  const hero = $('#hero', v); if (!hero) return; hero.style.height = '';
  const top = grid.offsetTop - gap, extra = (step - (top % step)) % step; hero.style.height = (hero.offsetHeight + extra) + 'px'; }
addEventListener('resize', () => fitRows());
// the feature at the top, like the PC store: one at a time, the next every 8 s
let heroI = 0, heroT = 0, heroSwiped = 0;
function heroDraw(anim) {
  const h = $('#hero'); if (!h) return; const list = GAMES.filter(g => coverOf(g.id)); if (!list.length) return;
  heroI = (heroI % list.length + list.length) % list.length; const g = list[heroI];
  h.innerHTML = `<div class="slide${anim ? ' hin' : ''}" data-game="${esc(g.id)}">${pic(coverOf(g.id))}<div class="sh"></div>${owns(g.id) ? `<span class="badge own">${T('OWNED', 'مملوكة')}</span>` : `<span class="badge ok"><i></i>${T('AVAILABLE NOW', 'متاحة الآن')}</span>`}
    <div class="tx"><b>${esc(titleOf(g))}</b><small>${esc(g.sub || '')}</small><div class="pr">${priceTag(g)}</div></div></div>`;
  $$('.dots i').forEach((d, k) => d.classList.toggle('on', k === heroI));
}
function heroTimer() { clearInterval(heroT); heroT = setInterval(() => { if (tab === 'store' && !route.push && !document.hidden && $('#hero')) { heroI++; heroDraw(true); } }, 8000); }
app.addEventListener('click', e => { if (Date.now() - heroSwiped < 400 && e.target.closest('#hero')) return; if (Date.now() - dragEnd < 450) return; const c = e.target.closest('[data-game]'); if (c && !e.target.closest('button')) go('#game/' + c.dataset.game); });

/* ---------------- game page ---------------- */
function drawGame(p, id) {
  p.style.padding = '';
  const s = SOON_BY[id], g = s ? soonGame(s) : byId(id);
  if (!g) { p.innerHTML = `<div class="empty">${IC.info}اللعبة مو موجودة</div>`; return; }
  const shots = picsOf(id), R = REQ[id], sale = saleOf(id);
  const edRow = e => {
    const own = ownedEds(id).includes(e.id), cov = !own && covered(id, e.id), pend = pendingEds(id).includes(e.id), price = typeof e.price === 'number' ? e.price : null;
    let act = '';
    if (own || cov) act = `<button class="btn g" type="button" disabled>${IC.ok}${own ? T('OWNED', 'مملوكة') : T('INCLUDED', 'مشمولة')}</button>`;
    else if (pend) act = `<button class="btn" type="button" disabled>${T('AWAITING PAYMENT', 'بانتظار تأكيد الدفع')}</button>`;
    else if (price === null) act = `<button class="btn" type="button" disabled>${T('GIVEN BY THE STUDIO', 'يعطيها الاستوديو')}</button>`;
    else act = `<button class="btn w" type="button" data-buy="${esc(e.id)}">${price === 0 ? T('GET FREE', 'احصل عليها مجانًا') : T('BUY', 'شراء')}</button>`;
    const pr = price === null ? '' : price > 0 && sale ? `<span class="off">-${sale.pct}%</span><s>${money(price)}</s>${money(Math.round(finalPrice(price, sale.pct) * 100) / 100)}` : money(price);
    return `<div class="ed"><div class="en"><b>${esc(e.name)}</b><span class="pr num">${pr}</span></div><p>${esc(e.d || '')}</p><div class="acts">${act}</div></div>`; };
  const devs = onlineDevs(), ownNow = owns(id);
  p.innerHTML = `<div class="crumb"><button class="back" type="button" data-back>${IC.back}${T('BACK', 'رجوع')}</button><span>${T('STORE // GAMES //', 'المتجر // الألعاب //')}</span><b>${esc(titleOf(g))}</b></div>
    ${shots.length ? `<div class="gal">${shots.map(u => `<div class="s">${pic(u)}</div>`).join('')}</div>` : `<div class="gal"><div class="s"><i class="ph"></i></div></div>`}
    <h1 class="gt">${esc(g.title)}</h1><div class="gsub">${esc(g.tagline || g.sub || '')}</div>
    ${g.tags && g.tags.filter(Boolean).length ? `<div class="tags">${g.tags.filter(Boolean).map(t => `<span>${esc(t)}</span>`).join('')}</div>` : ''}
    ${g.soon ? `<div class="h">${T('STATUS', 'الحالة')} <em>// ${T('COMING SOON', 'قريبًا')}</em></div><div class="note">${IC.info}<span>اللعبة جاية قريبًا${g.when ? ' — ' + esc(g.when) : ''}. بننبهك في المتجر أول ما تنزل.</span></div>`
      : `<div class="h">${T('PURCHASE & PLAY', 'الشراء واللعب')}</div><div class="box notch">${g.editions.map(edRow).join('')}</div>
      ${ownNow ? `<div class="h">${T('YOUR PC', 'جهازك')} <em>// ${T('REMOTE INSTALL', 'تحميل عن بعد')}</em></div>${remoteBox(id)}` : ''}
      ${g.pcOnly !== false ? `<div class="note" style="margin-top:12px">${IC.pc}<span>هذه اللعبة للكمبيوتر. ${ownNow ? 'حمّلها على جهازك من هنا، وتلقاها جاهزة في تطبيق Premium Games.' : 'بعد ما تملكها تقدر تحمّلها على جهازك من الجوال.'}</span></div>` : ''}`}
    ${g.about && g.about.length ? `<div class="h">${T('ABOUT THE GAME', 'عن اللعبة')}</div><div class="txt">${g.about.map(t => `<p>${esc(t)}</p>`).join('')}</div>` : ''}
    ${g.feat && g.feat.length ? `<div class="h">${T('FEATURES', 'المميزات')}</div><div class="feat">${g.feat.map(t => `<span>${esc(t)}</span>`).join('')}</div>` : ''}
    ${R ? `<div class="h">${T('SYSTEM REQUIREMENTS', 'متطلبات التشغيل')}</div><div class="seg" id="rseg"><button type="button" class="on" data-r="min">${T('MINIMUM', 'الأدنى')}</button><button type="button" data-r="rec">${T('RECOMMENDED', 'المستحسن')}</button></div>
      <div class="box" style="margin-top:10px"><table class="req" id="rtab">${reqRows(R.min)}</table></div>` : ''}
    <div class="foot">GAME ID: #${esc(id.toUpperCase())}</div>`;
  $$('[data-back]', p).forEach(b => b.onclick = () => history.length > 1 ? history.back() : go('#' + tab));
  $$('[data-buy]', p).forEach(b => b.onclick = () => buy(g, g.editions.find(e => e.id === b.dataset.buy)));
  $$('#rseg button', p).forEach(b => b.onclick = () => { $$('#rseg button', p).forEach(x => x.classList.toggle('on', x === b)); $('#rtab', p).innerHTML = reqRows(R[b.dataset.r]); });
  bindRemote(p);
}
const reqRows = rows => (rows || []).map(([k, v]) => `<tr><td>${esc(k)}</td><td>${esc(v)}</td></tr>`).join('');
async function buy(g, e) {
  if (!e || !user) return; const id = `${g.id}__${e.id}`, sale = saleOf(g.id);
  if (e.price === 0) {
    try { await setDoc(doc(fs, 'users', user.uid, 'library', id), { game: g.id, edition: e.id, price: 0, status: 'free', at: serverTimestamp() }); toast('صارت في مكتبتك ✓'); }
    catch (x) { toast('ما قدرنا نضيفها، تأكد من الإنترنت'); } return; }
  const price = sale ? finalPrice(e.price, sale.pct) : e.price;
  const ok = await sheet(`<h3>${esc(e.name)}</h3><p>السعر <b class="num">${money(Math.round(price * 100) / 100)}</b>. يوصل طلب الشراء للاستوديو، وتتفعّل اللعبة في مكتبتك أول ما يتأكد الدفع.</p>`,
    [[T('CONFIRM PURCHASE', 'تأكيد الشراء'), 'w', true], [T('CANCEL', 'إلغاء'), '', false]]);
  if (!ok) return;
  const d = { game: g.id, edition: e.id, price, status: 'pending', at: serverTimestamp() }; if (sale) d.sale = true;
  try { await setDoc(doc(fs, 'users', user.uid, 'library', id), d); toast('انرسل طلب الشراء ✓ بانتظار تأكيد الدفع'); }
  catch (x) { toast('ما قدرنا نرسل الطلب، جرّب مرة ثانية'); }
}

/* ---------------- your PC from the phone ---------------- */
function remoteBox(gid) {
  const all = Object.entries(DEVS); if (!all.length) return `<div class="note">${IC.pc}<span>افتح تطبيق Premium Games على الكمبيوتر وسجّل بنفس حسابك، ويطلع جهازك هنا.</span></div>`;
  return all.map(([dev, d]) => { const k = Object.keys(d.games || {}).find(x => (d.games[x] || {}).g === gid), pr = Object.entries(d.prog || {}).find(([x]) => x === gid || x.startsWith(gid + '--'));
    const running = k && (d.run || []).includes(k);
    let act = '';
    if (!d.online) act = `<span class="online off"><i></i>OFFLINE</span>`;
    else if (pr) { const [, q] = pr, pc = q.t ? Math.min(100, Math.round(q.r / q.t * 100)) : 0; act = `<div style="flex:1"><small class="num" style="font-size:11px;color:#c9d1d9">${q.p === 'extract' ? T('INSTALLING', 'جاري التثبيت') : T('DOWNLOADING', 'جاري التحميل')} ${pc}%${q.t ? ' · ' + gb(q.r) + ' / ' + gb(q.t) : ''}</small><div class="prog"><i style="width:${pc}%"></i></div></div>`; }
    else if (running) act = `<button class="btn sm r" type="button" data-rstop="${esc(dev)}|${esc(k)}">${IC.stop}${T('STOP', 'إيقاف')}</button>`;
    else if (k) act = `<button class="btn sm w" type="button" data-rplay="${esc(dev)}|${esc(k)}|${esc(d.games[k].e || '')}">${IC.play}${T('PLAY', 'تشغيل')}</button>`;
    else act = `<button class="btn sm w" type="button" data-rinst="${esc(dev)}|${esc(gid)}">${IC.dl}${T('INSTALL', 'تحميل')}</button>`;
    return `<div class="dev">${IC.pc}<div class="dn"><b>${esc(d.name || 'PC')}</b><small>${k ? 'مثبتة' + (d.games[k].v ? ' · ' + esc(d.games[k].v) : '') : d.online ? 'متصل الآن' : 'غير متصل · آخر ظهور ' + esc(ago(tsMs(d.at)))}</small></div>${act}</div>`; }).join('');
}
// the PC's power from the phone: sleep, restart, shut down (Premium Games on it does it); turning it on: Wake-on-LAN, sent by
// another of your PCs that is on (a phone's browser can't send it), to the network card this PC told us about
function bindPower(root) { $$('[data-pw]', root).forEach(b => b.onclick = e => { e.stopPropagation(); powerMenu(b.dataset.pw); }); }
async function powerMenu(dev) {
  const d = DEVS[dev]; if (!d) return; const nm = esc(d.name || 'PC');
  if (d.online) {
    const v = await pick(nm, [['sleep', 'SLEEP', 'سكون', 'ينام الجهاز ويبقى شغلك مثل ما هو'], ['restart', 'RESTART', 'إعادة تشغيل', 'يطفي ويشتغل من جديد'], ['shutdown', 'SHUT DOWN', 'إيقاف التشغيل', 'يطفي الجهاز']]);
    if (!v) return;
    if (v !== 'sleep') { const ok = await sheet(`<h3>${v === 'shutdown' ? T('SHUT DOWN?', 'تطفي الجهاز؟') : T('RESTART?', 'تعيد تشغيل الجهاز؟')}</h3><p class="sub">${T('UNSAVED WORK ON IT MAY BE LOST.', 'الشغل اللي ما انحفظ في الجهاز ممكن يروح. الجهاز يطفي بعد 15 ثانية.')}</p>`, [[T('YES', 'إيه'), 'r', true], [T('CANCEL', 'إلغاء'), '', false]]); if (!ok) return; }
    cmd(dev, { t: 'power', key: v }, v === 'sleep' ? 'الجهاز بينام الحين' : v === 'restart' ? 'الجهاز بيعيد التشغيل' : 'الجهاز بيطفي بعد 15 ثانية');
    return; }
  const wol = Array.isArray(d.wol) ? d.wol.filter(w => w && /^([0-9a-f]{2}:){5}[0-9a-f]{2}$/i.test(w.mac || '')) : [];
  const other = Object.entries(DEVS).find(([k, x]) => k !== dev && x.online);
  const ok = await sheet(`<h3>${T('TURN ON', 'تشغيل')} ${nm}</h3><p class="sub">${!wol.length ? 'افتح Premium Games على هذا الجهاز مرة وحدة وهو شغّال، عشان نعرف بطاقة الشبكة حقته.' : !other ? 'التشغيل عن بعد (Wake-on-LAN) يرسله جهاز ثاني شغّال فيه Premium Games على نفس الشبكة. الجوال ما يقدر يرسله من المتصفح.' : 'بنرسل أمر التشغيل من ' + esc(other[1].name || 'PC') + '. لازم يكون Wake-on-LAN مفعّل في الجهاز وموصول بالشبكة.'}</p>`,
    wol.length && other ? [[T('TURN ON', 'شغّله'), 'w', true], [T('CANCEL', 'إلغاء'), '', false]] : [[T('OK', 'تمام'), '', false]]);
  if (ok) cmd(other[0], { t: 'wake', key: wol.map(w => w.mac + '@' + (w.bc || '255.255.255.255')).join(',') }, 'أرسلنا أمر التشغيل للجهاز');
}
function bindRemote(root) {
  bindPower(root);
  $$('[data-rinst]', root).forEach(b => b.onclick = () => { const [dev, gid] = b.dataset.rinst.split('|'); cmd(dev, { t: 'install', game: gid, edition: bestEd(gid) }, 'وصل الطلب لجهازك، بيبدأ التحميل الحين'); });
  $$('[data-rplay]', root).forEach(b => b.onclick = () => { const [dev, key, ed] = b.dataset.rplay.split('|'); cmd(dev, { t: 'launch', key, edition: ed }, 'بتشتغل اللعبة على جهازك'); });
  $$('[data-rstop]', root).forEach(b => b.onclick = () => { const [dev, key] = b.dataset.rstop.split('|'); cmd(dev, { t: 'stop', key }, 'بتنقفل اللعبة على جهازك'); });
}
async function cmd(dev, c, msg) { try { await push(ref(db, `devices/${user.uid}/${dev}/cmds`), { ...c, at: rtNow() }); toast(msg); } catch (e) { toast('ما قدرنا نوصل لجهازك، تأكد من الإنترنت'); } }

/* ---------------- library ---------------- */
/* the library: 100 squares (more when you own more), like the store's 2 x 4 whole rows. Your games sit in the squares you put
   them in (kept on this phone, per account); a new game takes the first empty square. Hold a game a moment, then drag it to
   any square: onto an empty one it moves, onto a game they swap. Tapping a game opens its page (install / play on your PC). */
const SLOTS_MIN = 100;
let LV = LS.get('pgm-libview', 'sq');   // the library's shape: 'sq' (2 across), 'wide' (one square tall, two wide) or 'mix' (a big picture on top, the squares under it)
const LVNEXT = { sq: 'wide', wide: 'mix', mix: 'sq' }; if (!LVNEXT[LV]) LV = 'sq';
const lvIcon = m => m === 'sq' ? IC.grid : m === 'wide' ? IC.rows : IC.mix, lvName = m => m === 'sq' ? T('SQUARES', 'مربعات') : m === 'wide' ? T('WIDE', 'عريضة') : T('BIG PICTURE', 'صورة كبيرة ومربعات');
let dragEnd = 0;
const slotKey = () => 'pgm-libslots-' + (user && user.uid);
function libSlots() {
  const ids = [...new Set(Object.values(LIB).map(x => libGame(x.game, x)))].filter(id => byId(id) && (owns(id) || pendingEds(id).length));
  const m = LS.get(slotKey(), {}), used = new Set(), out = {};
  for (const id of ids) { const k = m[id]; if (Number.isInteger(k) && k >= 0 && !used.has(k)) { out[id] = k; used.add(k); } }
  let free = 0; for (const id of ids) if (!(id in out)) { while (used.has(free)) free++; out[id] = free; used.add(free); }
  LS.set(slotKey(), out); return out;
}
function devBadge(id) {
  for (const d of Object.values(DEVS)) { if (!d.online) continue;
    const pr = Object.entries(d.prog || {}).find(([x]) => x === id || x.startsWith(id + '--')); if (pr) { const q = pr[1]; return { prog: q.t ? Math.min(100, Math.round(q.r / q.t * 100)) : 0, name: d.name || 'PC' }; }
    const k = Object.keys(d.games || {}).find(x => (d.games[x] || {}).g === id); if (k) return { inst: true, run: (d.run || []).includes(k), name: d.name || 'PC' }; }
  return null;
}
function drawLibrary(v) {
  rowScroll(v); libDrag(v);
  const keepY = v.scrollTop, slots = libSlots(), at = {}; for (const [id, k] of Object.entries(slots)) at[k] = id;
  const max = Math.max(-1, ...Object.values(slots)), total = Math.max(SLOTS_MIN, (max + 1) + ((max + 1) % 2)), owned = Object.keys(slots).length, devs = Object.entries(DEVS);
  let cells = ''; for (let i = 0; i < total; i++) { const id = at[i];
    if (!id) { cells += `<div class="slot empty" data-slot="${i}"><span>${T('EMPTY', 'فارغ')}</span></div>`; continue; }
    const g = byId(id), pend = !owns(id), b = !pend && devBadge(id);
    const badge = pend ? `<span class="badge pend">${T('PENDING', 'بانتظار الدفع')}</span>` : b && b.run ? `<span class="badge ok"><i></i>${T('PLAYING', 'شغّالة')}</span>` : b && b.inst ? `<span class="badge ok"><i></i>${T('INSTALLED', 'مثبتة')}</span>` : '';
    if (LV === 'wide') { cells += wideCard(i, id, g, pend, b); continue; }
    cells += `<div class="slot card" data-slot="${i}" data-game="${esc(id)}"><div class="pic">${pic(coverOf(id))}${badge}${b && 'prog' in b ? `<div class="prog lp"><i style="width:${b.prog}%"></i></div>` : ''}</div><div class="cb"><b>${esc(titleOf(g))}</b>${b && 'prog' in b ? `<span class="num">${b.prog}%</span>` : ''}</div></div>`; }
  v.innerHTML = `<div class="ltop"><div class="h">${T('MY DEVICES', 'أجهزتي')} <em>// PC</em><small>${onlineDevs().length} ${T('ONLINE', 'متصل')}</small></div>
    ${devs.map(([k, d]) => `<div class="dev">${IC.pc}<div class="dn"><b>${esc(d.name || 'PC')}</b><small>${d.online ? 'Premium Games ' + esc(d.app || '') : 'آخر ظهور ' + esc(ago(tsMs(d.at)))}</small></div><button type="button" class="pwb" data-pw="${esc(k)}" aria-label="${T('POWER', 'التشغيل والإيقاف')}">${IC.power}</button><span class="online${d.online ? '' : ' off'}"><i></i>${d.online ? 'ONLINE' : 'OFFLINE'}</span></div>`).join('')}
    ${Array.from({ length: Math.max(0, 3 - devs.length) }, () => `<div class="dev empty"><span>${T('EMPTY', 'فارغ')}</span><small>${T('SIGN IN ON A PC TO ADD IT', 'سجّل دخولك في تطبيق الكمبيوتر ويطلع هنا')}</small></div>`).join('')}
    <i class="lsp"></i><div class="h"><button type="button" class="lvbtn" id="lvb" aria-label="${lvName(LVNEXT[LV])}">${lvIcon(LVNEXT[LV])}</button>${T('LIBRARY', 'المكتبة')} <em>// ${T('MY GAMES', 'ألعابي')}</em><small>${owned} / ${total}</small></div></div>
    <div class="grid lgrid${LV === 'wide' ? ' wide' : ''}">${LV === 'mix' ? mixHero(slots) : ''}${cells}</div><div class="tail"><div class="foot">${T('HOLD A GAME, THEN DRAG IT TO ANY SQUARE', 'اضغط مطولًا على لعبة واسحبها لأي خانة')}</div></div>`;
  fitRows(v); v.scrollTop = keepY;
  $('#lvb', v).onclick = () => { LV = LVNEXT[LV]; LS.set('pgm-libview', LV); drawLibrary(v); };
  bindRemote(v);
}
// the third shape: your first game as a big picture across the whole width (two rows tall), with its state and button
function mixHero(slots) {
  const id = Object.keys(slots).sort((a, b) => slots[a] - slots[b])[0]; if (!id) return '';
  const g = byId(id), pend = !owns(id), b = !pend && devBadge(id), h = wideCard(-1, id, g, pend, b);
  const info = h.slice(h.indexOf('<div class="winfo">'), h.lastIndexOf('</div>'));
  return `<div class="card mhero" data-game="${esc(id)}"><div class="pic">${pic(coverOf(id))}</div><div class="msh"></div>${info}</div>`;
}
function wideCard(i, id, g, pend, b) {
  const ed = pend ? pendingEds(id)[0] : bestEd(id), edn = (g.editions.find(e => e.id === ed) || { name: ed }).name;
  let st = '', act = '';
  if (pend) st = `<span class="badge pend">${T('AWAITING PAYMENT', 'بانتظار الدفع')}</span>`;
  else if (b && 'prog' in b) st = `<small class="num">${T('DOWNLOADING', 'جاري التحميل')} ${b.prog}% · ${esc(b.name)}</small><div class="prog"><i style="width:${b.prog}%"></i></div>`;
  else if (b && b.inst) st = `<span class="badge ok"><i></i>${b.run ? T('PLAYING', 'شغّالة') : T('INSTALLED', 'مثبتة')} · ${esc(b.name)}</span>`;
  else st = `<span class="badge own">${T('OWNED', 'مملوكة')}</span>`;
  if (!pend) { const on = onlineDevs(), inst = on.find(([, d]) => Object.values(d.games || {}).some(x => x.g === id));
    if (inst) { const [dev, d] = inst, k = Object.keys(d.games).find(x => d.games[x].g === id), run = (d.run || []).includes(k);
      act = run ? `<button class="btn sm r" type="button" data-rstop="${esc(dev)}|${esc(k)}">${IC.stop}${T('STOP', 'إيقاف')}</button>` : `<button class="btn sm w" type="button" data-rplay="${esc(dev)}|${esc(k)}|${esc(d.games[k].e || '')}">${IC.play}${T('PLAY', 'تشغيل')}</button>`; }
    else if (on.length && !(b && 'prog' in b)) act = `<button class="btn sm" type="button" data-rinst="${esc(on[0][0])}|${esc(id)}">${IC.dl}${T('INSTALL ON PC', 'حمّلها على جهازي')}</button>`; }
  return `<div class="slot card wcard" data-slot="${i}" data-game="${esc(id)}"><div class="pic">${pic(coverOf(id))}</div>
    <div class="winfo"><b>${esc(titleOf(g))}</b><small>${esc(edn)}</small>${st}<div class="wact">${act}</div></div></div>`;
}
function libDrag(v) {
  if (v.__dragOn) return; v.__dragOn = true; let timer = 0, D = null, sx = 0, sy = 0, auto = 0, lastY = 0;
  const end = () => { clearTimeout(timer); cancelAnimationFrame(auto); auto = 0; if (!D) return; const d = D; D = null; v.__drag = false; dragEnd = Date.now();
    d.ghost.remove(); d.el.classList.remove('lifting'); $$('.slot.over', v).forEach(x => x.classList.remove('over'));
    if (d.over != null && d.over !== d.from) { const m = LS.get(slotKey(), {}), other = Object.keys(m).find(k => m[k] === d.over); if (other) m[other] = d.from; m[d.id] = d.over; LS.set(slotKey(), m); }
    drawLibrary(v); };
  const hover = (x, y) => { const el = document.elementFromPoint(x, y), s = el && el.closest && el.closest('.slot'); $$('.slot.over', v).forEach(z => { if (z !== s) z.classList.remove('over'); });
    if (s && v.contains(s)) { s.classList.add('over'); D.over = +s.dataset.slot; } else D.over = null; };
  const tick = () => { if (!D) return; const r = v.getBoundingClientRect(), edge = 70; let dv = 0;
    if (lastY < r.top + edge) dv = -Math.ceil((r.top + edge - lastY) / 6); else if (lastY > r.bottom - edge) dv = Math.ceil((lastY - (r.bottom - edge)) / 6);
    if (dv) { v.scrollTop += dv; hover(sx, lastY); } auto = requestAnimationFrame(tick); };
  v.addEventListener('touchstart', e => { const el = e.target.closest('.slot[data-game]'); if (!el || e.touches.length > 1) return; const t = e.touches[0]; sx = t.clientX; sy = t.clientY; lastY = sy;
    clearTimeout(timer); timer = setTimeout(() => { if (v.__a) return; const r = el.getBoundingClientRect(), ghost = el.cloneNode(true); ghost.classList.add('ghost');
      Object.assign(ghost.style, { left: r.left + 'px', top: r.top + 'px', width: r.width + 'px', height: r.height + 'px' }); document.body.appendChild(ghost);
      el.classList.add('lifting'); v.__drag = true; D = { el, ghost, id: el.dataset.game, from: +el.dataset.slot, ox: sx - r.left, oy: sy - r.top, over: null };
      try { navigator.vibrate && navigator.vibrate(25); } catch (x) {} auto = requestAnimationFrame(tick); }, 380); }, { passive: true });
  v.addEventListener('touchmove', e => { const t = e.touches[0];
    if (!D) { if (Math.abs(t.clientX - sx) > 8 || Math.abs(t.clientY - sy) > 8) clearTimeout(timer); return; }
    e.preventDefault(); sx = t.clientX; lastY = t.clientY; D.ghost.style.left = (t.clientX - D.ox) + 'px'; D.ghost.style.top = (t.clientY - D.oy) + 'px'; hover(t.clientX, t.clientY); }, { passive: false });
  v.addEventListener('touchend', end, { passive: true }); v.addEventListener('touchcancel', end, { passive: true });
  v.addEventListener('contextmenu', e => e.preventDefault());
}

/* ---------------- QR: sign the PC in ---------------- */
let qr = { stream: null, timer: 0, busy: false, det: null };
function drawQr(v) {
  v.style.padding = '0';
  v.innerHTML = `<div class="qrv"><video playsinline muted></video><div class="qrf"><span class="cn a"></span><span class="cn b"></span><span class="cn c"></span><span class="cn d"></span><i class="ln"></i></div>
    <div class="qrtop"><div class="h">${T('SIGN IN ON PC', 'تسجيل الدخول على الكمبيوتر')} <em>// QR</em></div></div>
    <div class="qrt"><b>${T('SCAN THE CODE ON YOUR PC', 'امسح الكود اللي على الكمبيوتر')}</b><small>في تطبيق Premium Games على الكمبيوتر اضغط<br><b style="display:inline;font-size:13px">SIGN IN WITH PHONE // QR</b></small></div>
    <div class="qroff" hidden>${IC.cam}<p id="qrmsg">نحتاج الكاميرا عشان نمسح الكود</p><button class="btn w" type="button" id="qrgo">${T('ALLOW CAMERA', 'السماح بالكاميرا')}</button></div></div>`;
  $('#qrgo', v).onclick = () => qrStart(true);
}
async function qrStart(again) {
  const v = $('.view[data-v="qr"]'); if (!v || tab !== 'qr' || qr.stream) return;
  const video = $('video', v), offEl = $('.qroff', v);
  try {
    qr.stream = await navigator.mediaDevices.getUserMedia({ video: { facingMode: { ideal: 'environment' }, width: { ideal: 1280 }, height: { ideal: 720 } }, audio: false });
    if (tab !== 'qr') { qrStop(); return; }
    video.srcObject = qr.stream; await video.play().catch(() => {}); offEl.hidden = true;
    if (!qr.det && 'BarcodeDetector' in window) { try { const f = await BarcodeDetector.getSupportedFormats(); if (f.includes('qr_code')) qr.det = new BarcodeDetector({ formats: ['qr_code'] }); } catch (e) {} }
    if (!qr.det && !window.jsQR) await new Promise(res => { const s = document.createElement('script'); s.src = 'https://cdn.jsdelivr.net/npm/jsqr@1.4.0/dist/jsQR.js'; s.onload = res; s.onerror = res; document.head.appendChild(s); });
    const cv = document.createElement('canvas'), g = cv.getContext('2d', { willReadFrequently: true });
    const tick = async () => {
      if (!qr.stream || qr.busy) return; if (video.readyState < 2) return;
      let text = '';
      try { if (qr.det) { const r = await qr.det.detect(video); text = r && r[0] ? r[0].rawValue : ''; }
        else if (window.jsQR) { const w = 480, h = Math.round(w * video.videoHeight / video.videoWidth) || 270; cv.width = w; cv.height = h; g.drawImage(video, 0, 0, w, h); const r = window.jsQR(g.getImageData(0, 0, w, h).data, w, h, { inversionAttempts: 'dontInvert' }); text = r ? r.data : ''; } } catch (e) {}
      if (text) qrFound(text);
    };
    clearInterval(qr.timer); qr.timer = setInterval(tick, 180);
  } catch (e) { offEl.hidden = false; $('#qrmsg', v).textContent = e && e.name === 'NotAllowedError' ? 'الكاميرا مقفلة. اسمح للتطبيق يستخدم الكاميرا من إعدادات الجوال، وبعدين اضغط تحت.' : 'نحتاج الكاميرا عشان نمسح الكود'; qr.stream = null; }
}
function qrStop() { clearInterval(qr.timer); qr.timer = 0; if (qr.stream) { qr.stream.getTracks().forEach(t => t.stop()); qr.stream = null; } }
const unb64 = t => Uint8Array.from(atob(String(t).replace(/-/g, '+').replace(/_/g, '/')), c => c.charCodeAt(0));
const b64 = a => btoa(String.fromCharCode(...a));
async function qrFound(text) {
  const m = /^pgqr:1:([A-Za-z0-9_-]{22,64}):([A-Za-z0-9_-]{43})$/.exec(text.trim());
  if (!m) { if (!qrFound.warned || Date.now() - qrFound.warned > 4000) { qrFound.warned = Date.now(); toast('هذا مو كود تسجيل الدخول حق Premium Games'); } return; }
  qr.busy = true; try { navigator.vibrate && navigator.vibrate(40); } catch (e) {}
  const who = PROFILE.username ? '@' + PROFILE.username : (PROFILE.name || user.email);
  const ok = await sheet(`<h3>${T('SIGN IN ON THIS PC?', 'تسجيل الدخول على الكمبيوتر؟')}</h3><p>بيدخل الكمبيوتر بحسابك <b dir="ltr">${esc(who)}</b>. وافق بس إذا الكود على جهازك أنت.</p>`, [[T('YES, SIGN IN', 'نعم، سجّل الدخول'), 'w', true], [T('CANCEL', 'إلغاء'), '', false]]);
  if (!ok) { qr.busy = false; return; }
  try {
    await persisted; await user.getIdToken(true);   // a fresh session for the PC
    const value = localStorage.getItem(AUTH_KEY); if (!value) throw new Error('no session');
    const key = await crypto.subtle.importKey('raw', unb64(m[2]), 'AES-GCM', false, ['encrypt']), iv = crypto.getRandomValues(new Uint8Array(12));
    const c = new Uint8Array(await crypto.subtle.encrypt({ name: 'AES-GCM', iv }, key, new TextEncoder().encode(JSON.stringify({ store: 'ls', key: AUTH_KEY, value }))));
    await set(ref(db, `qr/${m[1]}`), { c: b64(c), iv: b64(iv), by: user.uid, at: rtNow() });
    await sheet(`<div style="display:grid;place-items:center;margin:6px 0 10px;color:var(--gr)">${IC.ok.replace('<svg', '<svg width="56" height="56"')}</div><h3>${T('DONE', 'تم')}</h3><p>سجّل الكمبيوتر الدخول بحسابك.</p>`, [[T('OK', 'حسناً'), 'w', true]]);
  } catch (e) { toast(/PERMISSION/i.test(String(e && (e.code || e.message))) ? 'الكود انتهى، حدّثه على الكمبيوتر وامسحه مرة ثانية' : 'ما قدرنا نسجّل الدخول، تأكد من الإنترنت'); }
  setTimeout(() => { qr.busy = false; }, 1500);
}

/* ---------------- sheets ---------------- */
function sheet(html, buttons, picks) {
  return new Promise(res => {
    const veil = document.createElement('div'), sh = document.createElement('div'); veil.className = 'veil'; sh.className = 'sheet';
    sh.innerHTML = `<div class="grab"></div>${html}<div class="acts">${buttons.map(([t, c], i) => `<button class="btn full ${c}" type="button" data-i="${i}">${t}</button>`).join('')}</div>`;
    document.body.append(veil, sh); requestAnimationFrame(() => { veil.classList.add('on'); sh.classList.add('on'); });
    const done = val => { veil.classList.remove('on'); sh.classList.remove('on'); setTimeout(() => { veil.remove(); sh.remove(); }, 280); res(val); };
    veil.onclick = () => done(buttons.length > 1 ? buttons[buttons.length - 1][2] : buttons[0][2]);
    $$('[data-i]', sh).forEach(b => b.onclick = () => done(buttons[+b.dataset.i][2]));
    if (picks) $$('.pickb', sh).forEach(b => b.onclick = () => done(b.dataset.v));
  });
}

/* ---------------- community: friends, chats, groups (the PC's social.js data) ---------------- */
const convKey = id => id;   // 'd:<uid>' a friend, 'g:<id>' a group
const msgCol = k => k.startsWith('g:') ? collection(fs, 'groups', k.slice(2), 'msgs') : collection(fs, 'chats', [user.uid, k.slice(2)].sort().join('_'), 'msgs');
const stateDoc = k => k.startsWith('g:') ? doc(fs, 'groups', k.slice(2), 'state', user.uid) : doc(fs, 'chats', [user.uid, k.slice(2)].sort().join('_'), 'state', user.uid);
function comStart() {
  if (subs.groups || !user) return;
  keep('groups', onSnapshot(query(collection(fs, 'groups'), where('members', 'array-contains', user.uid)), s => {
    GROUPS = {}; s.forEach(d => { GROUPS[d.id] = { id: d.id, ...d.data() }; }); lastSubs(); if (tab === 'community') drawTab('community');
  }, () => {}));
  lastSubs();
}
function lastSubs() {
  if (!subs.groups) return;
  const want = new Set([...Object.entries(FR).filter(([, f]) => f.status === 'ok').map(([id]) => 'd:' + id), ...Object.keys(GROUPS).map(id => 'g:' + id)]);
  for (const k of want) if (!subs['l' + k]) keep('l' + k, onSnapshot(query(msgCol(k), orderBy('at', 'desc'), limit(1)), s => { const d = s.docs[0], was = LAST[k]; LAST[k] = d ? { id: d.id, ...d.data() } : null; if (k in seenConv) msgNotify(k, was, LAST[k]); seenConv[k] = 1; drawBadges(); if (tab === 'community' && !route.push) drawTab('community'); }, () => {}));
  for (const k of Object.keys(subs)) if (k.startsWith('l') && (k.startsWith('ld:') || k.startsWith('lg:')) && !want.has(k.slice(1))) { off(k); delete LAST[k.slice(1)]; }
}
function convList() {
  const out = [];
  for (const [id, f] of Object.entries(FR)) if (f.status === 'ok') out.push({ k: 'd:' + id, name: '@' + (f.username || ''), last: LAST['d:' + id] });
  for (const g of Object.values(GROUPS)) out.push({ k: 'g:' + g.id, name: g.name || 'مجموعة', last: LAST['g:' + g.id], group: true, n: (g.members || []).length });
  return out.sort((a, b) => tsMs(b.last && b.last.at) - tsMs(a.last && a.last.at));
}
const lastText = m => !m ? 'ما فيه رسائل' : m.kind === 'invite' ? '🎮 دعوة للعب' : (m.from === user.uid ? 'أنت: ' : (m.name ? m.name + ': ' : '')) + String(m.text || '');
function drawCommunity(v) {
  const req = Object.entries(FR).filter(([, f]) => f.status === 'in'), out = Object.entries(FR).filter(([, f]) => f.status === 'out'), rm = readMap();
  const tb = (id, en, ar, n) => `<button type="button" class="chip${comTab === id ? ' on' : ''}" data-ct="${id}">${T(en, ar)}${n ? `<span class="nb">${n}</span>` : ''}</button>`;
  const unread = convList().filter(c => c.last && c.last.from !== user.uid && tsMs(c.last.at) > (rm[c.k] || 0)).length;
  let body = '';
  if (comTab === 'chats') { const l = convList();
    body = l.length ? l.map(c => { const un = c.last && c.last.from !== user.uid && tsMs(c.last.at) > (rm[c.k] || 0);
      return `<div class="conv" data-conv="${esc(c.k)}"><span class="av">${esc((c.name.replace('@', '')[0] || '?').toUpperCase())}</span><div class="cm"><b>${esc(c.name)}${c.group ? ` <span style="color:#8d98a3;font-size:11px">· ${c.n}</span>` : ''}</b><small>${esc(lastText(c.last))}</small></div>
        <div class="ct"><span>${c.last ? esc(ago(tsMs(c.last.at))) : ''}</span>${un ? '<span class="ub"></span>' : ''}</div></div>`; }).join('') : `<div class="empty">${IC.com}ما عندك محادثات. أضف أصدقاءك من تبويب الأصدقاء.</div>`; }
  else if (comTab === 'friends') { const ok = Object.entries(FR).filter(([, f]) => f.status === 'ok');
    body = `<form class="addf" id="addf"><input id="addu" placeholder="@username" autocapitalize="off" autocorrect="off" spellcheck="false" dir="ltr"><button class="btn w" type="submit">${T('ADD', 'إضافة')}</button></form>
      ${ok.length ? ok.map(([id, f]) => `<div class="conv" data-conv="d:${esc(id)}"><span class="av">${esc(((f.username || '?')[0]).toUpperCase())}</span><div class="cm"><b>@${esc(f.username || '')}</b><small>صديق</small></div><div class="acts"><button class="btn sm" type="button" data-chatw="${esc(id)}">${IC.com}</button></div></div>`).join('') : `<div class="empty">${IC.user}ما عندك أصدقاء للحين. اكتب اسم المستخدم حق صديقك فوق.</div>`}
      ${out.length ? `<div class="h">${T('SENT REQUESTS', 'طلبات أرسلتها')}</div>${out.map(([id, f]) => `<div class="conv"><span class="av">${esc(((f.username || '?')[0]).toUpperCase())}</span><div class="cm"><b>@${esc(f.username || '')}</b><small>بانتظار موافقته</small></div><div class="acts"><button class="btn sm" type="button" data-fx="${esc(id)}">${T('CANCEL', 'إلغاء')}</button></div></div>`).join('')}` : ''}`; }
  else { body = req.length ? req.map(([id, f]) => `<div class="conv"><span class="av">${esc(((f.username || '?')[0]).toUpperCase())}</span><div class="cm"><b>@${esc(f.username || '')}</b><small>يبغى يضيفك صديق</small></div>
      <div class="acts"><button class="btn sm w" type="button" data-fa="${esc(id)}">${T('ACCEPT', 'قبول')}</button><button class="btn sm" type="button" data-fx="${esc(id)}">${T('DECLINE', 'رفض')}</button></div></div>`).join('') : `<div class="empty">${IC.bell}ما فيه طلبات صداقة جديدة.</div>`; }
  v.innerHTML = `<div class="h">${T('PREMIUM COMMUNITY', 'مجتمع بريميوم')}</div><div class="tabs3">${tb('chats', 'CHATS', 'المحادثات', unread)}${tb('friends', 'FRIENDS', 'الأصدقاء', 0)}${tb('requests', 'REQUESTS', 'الطلبات', req.length)}</div>${body}`;
  $$('[data-ct]', v).forEach(b => b.onclick = () => { comTab = b.dataset.ct; drawCommunity(v); });
  $$('[data-conv]', v).forEach(b => b.onclick = e => { if (e.target.closest('button')) return; go('#chat/' + b.dataset.conv); });
  $$('[data-chatw]', v).forEach(b => b.onclick = () => go('#chat/d:' + b.dataset.chatw));
  $$('[data-fa]', v).forEach(b => b.onclick = () => friendAct(b.dataset.fa, 'accept', b));
  $$('[data-fx]', v).forEach(b => b.onclick = () => friendAct(b.dataset.fx, 'remove', b));
  const af = $('#addf', v); if (af) af.onsubmit = e => { e.preventDefault(); addFriend($('#addu', v).value); };
}
async function addFriend(raw) {
  const un = String(raw || '').trim().toLowerCase().replace(/^@/, ''); if (!/^[a-z0-9_.]{3,20}$/.test(un)) return toast('اكتب اسم المستخدم صح (حروف إنجليزية وأرقام)');
  try {
    const d = await getDoc(doc(fs, 'usernames', un)); if (!d.exists()) return toast('ما فيه لاعب بهالاسم');
    const them = d.data().uid; if (them === user.uid) return toast('هذا أنت 🙂'); if (FR[them]) return toast(FR[them].status === 'ok' ? 'هو صديقك من قبل' : 'فيه طلب بينكم من قبل');
    if (!PROFILE.username) return toast('اختر اسم مستخدم لحسابك أول من المتجر');
    const b = writeBatch(fs);
    b.set(doc(fs, 'users', user.uid, 'friends', them), { username: un, status: 'out', at: serverTimestamp() });
    b.set(doc(fs, 'users', them, 'friends', user.uid), { username: PROFILE.username, status: 'in', at: serverTimestamp() });
    await b.commit(); toast('انرسل طلب الصداقة إلى @' + un);
  } catch (e) { toast('ما قدرنا نرسل الطلب'); }
}
async function friendAct(id, a, el) {
  if (el) el.disabled = true; const f = FR[id] || {};
  try { const b = writeBatch(fs);
    if (a === 'accept') { b.update(doc(fs, 'users', user.uid, 'friends', id), { status: 'ok' }); b.update(doc(fs, 'users', id, 'friends', user.uid), { status: 'ok' }); await b.commit(); toast('صرتوا أصدقاء مع @' + (f.username || '')); }
    else { b.delete(doc(fs, 'users', user.uid, 'friends', id)); b.delete(doc(fs, 'users', id, 'friends', user.uid)); await b.commit(); }
  } catch (e) { toast('ما قدرنا'); if (el) el.disabled = false; }
}
let chat = { k: '', msgs: [] };
function chatOff() { off('chat'); chat = { k: '', msgs: [] }; }
function drawChat(p, k) {
  const isG = k.startsWith('g:'), id = k.slice(2), f = FR[id], g = GROUPS[id];
  const name = isG ? (g ? g.name : 'مجموعة') : '@' + ((f && f.username) || '');
  if (chat.k !== k) { chatOff(); chat.k = k;
    keep('chat', onSnapshot(query(msgCol(k), orderBy('at', 'desc'), limit(80)), s => { chat.msgs = s.docs.map(d => ({ id: d.id, ...d.data() })).reverse(); drawMsgs(); markRead(); }, () => toast('ما قدرنا نفتح المحادثة'))); }
  p.style.padding = '0';
  p.innerHTML = `<div class="chat"><div class="ch"><button class="back" type="button" data-back>${IC.back}</button><span class="av">${esc((name.replace('@', '')[0] || '?').toUpperCase())}</span><b>${esc(name)}</b>${callBtn(k)}</div>
    <div class="msgs" id="msgs"></div><form class="cin" id="cin"><textarea id="ct" rows="1" placeholder="اكتب رسالة…" maxlength="1000"></textarea><button class="btn w" type="submit" aria-label="إرسال">${IC.send}</button></form></div>`;
  $('[data-back]', p).onclick = () => history.length > 1 ? history.back() : go('#community');
  const cb = $('[data-call]', p); if (cb) cb.onclick = () => callStart(k);
  const ta = $('#ct', p); ta.oninput = () => { ta.style.height = 'auto'; ta.style.height = Math.min(120, ta.scrollHeight) + 'px'; };
  $('#cin', p).onsubmit = async e => { e.preventDefault(); const text = ta.value.trim(); if (!text) return; ta.value = ''; ta.style.height = 'auto';
    const d = { from: user.uid, text: text.slice(0, 1000), kind: 'text', at: serverTimestamp() }; if (isG) d.name = PROFILE.username || PROFILE.name || '';
    try { await addDoc(msgCol(k), d); } catch (x) { ta.value = text; toast('ما انرسلت: تأكد من الإنترنت'); } };
  drawMsgs();
}
function drawMsgs() {
  const box = $('#msgs'); if (!box || !chat.k) return; const atEnd = box.scrollHeight - box.scrollTop - box.clientHeight < 80;
  let lastDay = '', html = '';
  for (const m of chat.msgs) { const ms = tsMs(m.at) || Date.now(), d = dayOf(ms); if (d !== lastDay) { html += `<div class="day">${esc(d)}</div>`; lastDay = d; }
    const me = m.from === user.uid, inv = m.kind === 'invite', gm = inv && byId(m.game);
    html += `<div class="bub ${me ? 'me' : 'them'}${inv ? ' inv' : ''}">${!me && chat.k.startsWith('g:') && m.name ? `<span class="who">@${esc(m.name)}</span>` : ''}${m.reply ? `<span class="rp">${esc(m.reply.text || '')}</span>` : ''}${inv ? `🎮 يدعوك تلعب ${esc(gm ? titleOf(gm) : (m.game || ''))}` : esc(m.text || '')}<time>${esc(hm(ms))}${m.edited ? ' · edited' : ''}</time></div>`; }
  box.innerHTML = html || `<div class="empty">قول هلا 👋</div>`;
  if (atEnd || !drawMsgs.k || drawMsgs.k !== chat.k) box.scrollTop = box.scrollHeight; drawMsgs.k = chat.k;
}
function markRead() { if (!chat.k || !chat.msgs.length) return; const t = Math.max(...chat.msgs.map(m => tsMs(m.at) || 0)); const before = readMap()[chat.k] || 0; setRead(chat.k, t || Date.now()); drawBadges();
  if (t > before) setDoc(stateDoc(chat.k), { read: serverTimestamp() }, { merge: true }).catch(() => {}); }

/* ---------------- themes: the PC store's seasonal looks (same setting, pg-theme) ----------------
   AUTO picks Eid on the days of Eid al-Fitr / al-Adha (Umm al-Qura) and Winter from 15 Dec to 5 Jan, like the PC. Winter: lights
   under the top bar, snow falling, red for what's chosen, and snow lying on the search box with flakes settling on it. */
let THEME = LS.get('pg-theme', 'auto');
const THEMES = [['auto', 'AUTO', 'تلقائي', 'حسب المناسبة'], ['none', 'NONE', 'بدون', 'الشكل العادي'], ['xmas', 'WINTER', 'الشتاء', 'ثلج وأضواء'], ['eid', 'EID', 'العيد', 'فوانيس وهلال'], ['color', 'COLOR PARTY', 'حفلة الألوان', 'ألوان نيون']];
function themeNow() {
  if (THEME !== 'auto') return THEME === 'none' ? '' : THEME;
  const d = new Date(), m = d.getMonth() + 1, day = d.getDate();
  try { const p = new Intl.DateTimeFormat('en-u-ca-islamic-umalqura', { month: 'numeric', day: 'numeric' }).formatToParts(d), hm = +p.find(x => x.type === 'month').value, hd = +p.find(x => x.type === 'day').value;
    if ((hm === 10 && hd <= 3) || (hm === 12 && hd >= 9 && hd <= 13)) return 'eid'; } catch (e) {}
  if ((m === 12 && day >= 15) || (m === 1 && day <= 5)) return 'xmas';
  return '';
}
const seeded = n => { let x = n || 7; return () => (x = (x * 16807) % 2147483647) / 2147483647; };
const rnd = (a, b, R) => a + (b - a) * R();
const SV = {
  lantern: (w = 22) => `<svg class="lan" viewBox="0 0 40 120" width="${w}" height="${w * 3}"><line x1="20" y1="0" x2="20" y2="34" stroke="#c9a04a" stroke-width="1.6"/><path d="M12 34h16l-3 8H15z" fill="#d8b25a"/><defs><radialGradient id="mlg${w}"><stop offset="0" stop-color="#fff3c4"/><stop offset=".55" stop-color="#f6c75a"/><stop offset="1" stop-color="#9a6a1c"/></radialGradient></defs><path d="M14 42h12l7 14v24l-7 12H14l-7-12V56z" fill="url(#mlg${w})" stroke="#d8b25a" stroke-width="2"/><path d="M14 42v50M26 42v50M7 56h26M7 80h26" stroke="#8a5f1a" stroke-width="1.4" opacity=".7"/><path d="M14 92h12l-2 6h-8z" fill="#d8b25a"/><path d="M20 98v10" stroke="#d8b25a" stroke-width="2"/><circle cx="20" cy="110" r="3" fill="#d8b25a"/></svg>`,
  crescent: (sz = 22, c = '#e9c46a') => `<svg viewBox="0 0 40 40" width="${sz}" height="${sz}"><path d="M26 4a16 16 0 1 0 10 28A13 13 0 1 1 26 4z" fill="${c}"/></svg>`,
  star: (sz = 12, c = '#e9c46a') => `<svg viewBox="0 0 20 20" width="${sz}" height="${sz}"><path d="M10 0l2.2 7.8L20 10l-7.8 2.2L10 20l-2.2-7.8L0 10l7.8-2.2z" fill="${c}"/></svg>`,
  holly: (sz = 44) => `<svg viewBox="0 0 70 50" width="${sz}" height="${sz * 50 / 70}"><path d="M35 26C24 10 8 12 2 18c8 0 10 6 6 10 6-2 12 4 8 8 8-4 16-2 19-10z" fill="#1f6b33" stroke="#0f3f1d" stroke-width="1.2"/><path d="M35 26c11-16 27-14 33-8-8 0-10 6-6 10-6-2-12 4-8 8-8-4-16-2-19-10z" fill="#24803c" stroke="#0f3f1d" stroke-width="1.2"/><circle cx="31" cy="27" r="5" fill="#d42a2a"/><circle cx="39" cy="28" r="5" fill="#e23434"/><circle cx="35" cy="21" r="5" fill="#c92323"/></svg>`,
  lights: (w, n, seed) => { const R = seeded(seed); let b = '', path = 'M0 6'; const cols = ['#ff3b3b', '#3bd16f', '#ffd23b', '#3b9bff', '#ff8a3b'];
    for (let i = 0; i < n; i++) { const x0 = i * w / n, x1 = (i + 1) * w / n; path += ` Q${(x0 + x1) / 2} 22 ${x1} 6`; const bx = (x0 + x1) / 2, by = 14 + R() * 2, c = cols[i % cols.length];
      b += `<g transform="translate(${bx} ${by})"><rect x="-2.5" y="-3" width="5" height="4" fill="#2a3a2a"/><ellipse class="bulb" style="animation-delay:${(i % 5) * .35}s" cx="0" cy="6" rx="4" ry="6" fill="${c}"/><ellipse cx="0" cy="6" rx="9" ry="11" fill="${c}" opacity=".22"/></g>`; }
    return `<svg class="lights" viewBox="0 0 ${w} 34" width="100%" height="30" preserveAspectRatio="none"><path d="${path}" fill="none" stroke="#2b3b2b" stroke-width="2"/>${b}</svg>`; },
  splash: (sz, seed, cols) => { const R = seeded(seed), c = cols[Math.floor(R() * cols.length)]; let d = ''; const n = 14;
    for (let i = 0; i <= n; i++) { const a = i / n * 6.283, r = 30 + R() * 16 + (i % 3 === 0 ? 12 : 0); d += (i ? 'L' : 'M') + (50 + Math.cos(a) * r).toFixed(1) + ' ' + (50 + Math.sin(a) * r).toFixed(1); }
    let dots = ''; for (let i = 0; i < 9; i++) { const a = R() * 6.283, r = 50 + R() * 28; dots += `<circle cx="${(50 + Math.cos(a) * r).toFixed(1)}" cy="${(50 + Math.sin(a) * r).toFixed(1)}" r="${(1.5 + R() * 4).toFixed(1)}" fill="${c}"/>`; }
    return `<svg viewBox="-30 -30 160 160" width="${sz}" height="${sz}"><path d="${d}Z" fill="${c}" opacity=".9"/>${dots}</svg>`; },
  // snow lying on the search box: a soft white lip along its top with a few lumps, glinting now and then
  snowcap: () => { const R = seeded(41); let d = 'M0 14 '; for (let x = 0; x <= 100; x += 5) d += `L${x} ${(6 + R() * 5 + (x % 25 === 0 ? -3 : 0)).toFixed(1)} `; d += 'L100 14 Z';
    return `<svg class="snowcap" viewBox="0 0 100 16" preserveAspectRatio="none"><defs><linearGradient id="scg" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#ffffff"/><stop offset="1" stop-color="#cfe3f5"/></linearGradient></defs><path d="${d}" fill="url(#scg)"/></svg>`; } };
function themeApply() {
  const t = themeNow(), h = document.documentElement; for (const k of ['xmas', 'eid', 'color']) h.classList.toggle('th-' + k, k === t);
  const hub = $('.top .hub'); if (hub) hub.innerHTML = t ? `<span>${t === 'xmas' ? 'WINTER' : t === 'eid' ? 'EID' : 'COLOR PARTY'}</span><span>EDITION</span>` : '<span>MOBILE</span><span>COMPANION</span>';
  let dc = $('#deco'); if (!t) { if (dc) dc.remove(); } else { if (!dc) { dc = document.createElement('div'); dc.id = 'deco'; document.body.appendChild(dc); } dc.className = 'deco-' + t; dc.innerHTML = themeDeco(t); }
  snowOnSearch();
}
function themeDeco(t) {
  const R = seeded(t.length * 31), W = innerWidth, H = innerHeight;
  if (t === 'xmas') { let h = `<div class="lightsbar">${SV.lights(Math.max(360, W), Math.round(W / 46), 8)}</div>`;
    for (let i = 0; i < 46; i++) h += `<i class="sn" style="left:${rnd(0, W, R).toFixed(0)}px;animation-duration:${rnd(9, 20, R).toFixed(1)}s;animation-delay:-${rnd(0, 20, R).toFixed(1)}s;width:${rnd(2, 4.5, R).toFixed(1)}px;height:${rnd(2, 4.5, R).toFixed(1)}px;opacity:${rnd(.3, .8, R).toFixed(2)}"></i>`;
    return h; }
  if (t === 'eid') { let h = `<i class="d" style="left:12px;top:calc(var(--topH,60px) - 4px)">${SV.lantern(18)}</i><i class="d" style="right:14px;top:calc(var(--topH,60px) - 4px)">${SV.lantern(16)}</i>`;
    for (let i = 0; i < 18; i++) h += `<i class="cf" style="left:${rnd(10, W - 10, R).toFixed(0)}px;top:${rnd(H * .15, H - 90, R).toFixed(0)}px;background:${R() < .5 ? '#e9c46a' : '#2fb36a'};transform:rotate(${rnd(0, 180, R).toFixed(0)}deg);animation-delay:${rnd(0, 6, R).toFixed(1)}s"></i>`;
    for (let i = 0; i < 8; i++) h += `<i class="d tw" style="left:${rnd(10, W - 10, R).toFixed(0)}px;top:${rnd(80, H * .45, R).toFixed(0)}px;animation-delay:${rnd(0, 3, R).toFixed(1)}s">${SV.star(rnd(7, 12, R))}</i>`;
    return h; }
  const cols = ['#ff2d95', '#18d6ff', '#ffe600', '#7cff3a', '#a64dff', '#ff7a18']; let h = '';
  for (const [x, y, sz, sd] of [[W - 30, 120, 140, 2], [20, H * .42, 90, 5], [W - 10, H * .7, 120, 11], [30, H - 110, 110, 13]]) h += `<i class="d spl" style="left:${(x - sz / 2).toFixed(0)}px;top:${(y - sz / 2).toFixed(0)}px">${SV.splash(sz, sd, cols)}</i>`;
  return h;
}
// winter: snow lying on the search box, with a few flakes coming down and settling on it
function snowOnSearch() { const s = $('.view[data-v="store"] > .search'); if (!s) return; const on = themeNow() === 'xmas'; let cap = s.querySelector('.snowbox');
  if (!on) { if (cap) cap.remove(); return; } if (cap) return; cap = document.createElement('span'); cap.className = 'snowbox'; const R = seeded(77);
  cap.innerHTML = SV.snowcap() + Array.from({ length: 9 }, () => `<i class="land" style="left:${rnd(4, 96, R).toFixed(0)}%;animation-delay:-${rnd(0, 7, R).toFixed(1)}s;animation-duration:${rnd(5, 8, R).toFixed(1)}s"></i>`).join('') + '<i class="glint"></i>';
  s.appendChild(cap); }
addEventListener('resize', () => { const t = themeNow(); const dc = $('#deco'); if (t && dc) dc.innerHTML = themeDeco(t); });
setInterval(() => { if (THEME === 'auto') themeApply(); }, 3600000);
function pick(title, items, cur) {   // a list to choose from (language, theme), on a sheet
  return sheet(`<h3>${title}</h3><div class="picks">${items.map(([v, en, ar, sub]) => `<button type="button" class="opt pickb${v === cur ? ' on' : ''}" data-v="${v}"><span><b>${T(en, ar)}</b>${sub ? `<small>${esc(sub)}</small>` : ''}</span>${v === cur ? IC.ok : ''}</button>`).join('')}</div>`, [[T('CLOSE', 'إغلاق'), '', null]], true);
}

/* ---------------- calls: voice with friends and groups, screens shared in them (the PC's rtc.js, the same calls) ----------------
   A call comes in: a full-screen ring with Answer / Decline (and a notification when the app isn't in front). In a call: who's
   in it and who's talking, mute, speaker off, hang up, and a friend's shared screen big (tap it for full screen, turn the phone
   for landscape). Phones can watch a shared screen; sharing the phone's own screen isn't something phone browsers allow. */
let RTC = null, ringing = '', callMin = false, callT0 = 0, ringAud = null;
const seenConv = {};
function rtcStart() {
  if (RTC) { RTC.watchIncoming(); return; }
  const F = { onSnapshot, query, collection, where, doc, setDoc, getDoc, updateDoc, addDoc, serverTimestamp, arrayUnion, arrayRemove };
  RTC = makeRTC({ fs, F, me: () => user, toast, esc, PS: null, myName: () => PROFILE.username || PROFILE.name || (user && user.email || '').split('@')[0], gameStream: async () => null });
  RTC.addListener(callUi); RTC.watchIncoming(); setInterval(() => { if (RTC && RTC.cur) callLive(); }, 250);
}
function callBtn(k) { const g = k.startsWith('g:') && RTC && RTC.groupCalls()[k.slice(2)];
  return `<button class="btn sm ${g ? 'g' : ''}" type="button" data-call aria-label="${T('CALL', 'اتصال')}">${IC.phone}${g ? T('JOIN', 'انضم') : ''}</button>`; }
async function callStart(k) {
  if (!RTC) return; const id = k.slice(2);
  if (k.startsWith('g:')) { const g = GROUPS[id]; if (!g) return; const live = RTC.groupCalls()[id]; if (live) return RTC.join(live.id);
    const others = (g.members || []).filter(m => m !== user.uid); return RTC.start('group', others, g.names || {}, { group: id }); }
  const f = FR[id]; if (!f) return; RTC.start('voice', [id], { [id]: f.username || '' });
}
const nameIn = (c, uid) => { const n = (c.names || {})[uid]; return n ? (n[0] === '@' ? n : '@' + n) : uid === (user && user.uid) ? T('YOU', 'أنت') : '…'; };
function callUi() {
  let box = $('#call'); const c = RTC && RTC.cur, inc = RTC ? Object.entries(RTC.incoming).filter(([, d]) => d.kind !== 'remote') : [];
  // a call ringing for me
  const ring = !c && inc.length ? inc[inc.length - 1] : null;
  if (ring && ringing !== ring[0]) { ringing = ring[0]; ringStart(); notify(T('INCOMING CALL', 'مكالمة واردة'), nameIn(ring[1], ring[1].host) + (ring[1].kind === 'party' ? ' · ' + T('VOICE PARTY', 'حفلة صوتية') : ''), '#community', 'call'); }
  if (!ring && ringing) { ringing = ''; ringStop(); }
  if (!c && !ring) { if (box) box.remove(); callMin = false; callT0 = 0; drawCallBar(); return; }
  if (!box) { box = document.createElement('div'); box.id = 'call'; document.body.appendChild(box); }
  if (ring) { const [id, d] = ring;
    box.className = 'ringing'; box.innerHTML = `<div class="cring"><span class="av lg pulse">${esc((nameIn(d, d.host).replace('@', '')[0] || '?').toUpperCase())}</span>
      <b>${esc(nameIn(d, d.host))}</b><small>${T('INCOMING VOICE CALL', 'مكالمة صوتية واردة')}</small>
      <div class="cacts"><button class="cbtn red" type="button" data-dec>${IC.hang}<span>${T('DECLINE', 'رفض')}</span></button><button class="cbtn green" type="button" data-acc>${IC.phone}<span>${T('ANSWER', 'رد')}</span></button></div></div>`;
    $('[data-acc]', box).onclick = () => { ringStop(); RTC.join(id); }; $('[data-dec]', box).onclick = () => { ringStop(); RTC.decline(id); }; return; }
  if (!callT0) callT0 = Date.now();
  box.className = callMin ? 'min' : 'incall'; if (callMin) { box.innerHTML = ''; drawCallBar(); return; }
  const d = c.data, others = (d.in || []).filter(x => x !== user.uid), sc = Object.entries(c.screens || {})[0];
  const title = d.kind === 'group' ? ((GROUPS[d.group] || {}).name || T('GROUP CALL', 'مكالمة جماعية')) : others.length ? others.map(o => nameIn(d, o)).join('، ') : nameIn(d, (d.members || []).find(x => x !== user.uid));
  box.innerHTML = `<div class="ctop"><button class="back" type="button" data-min>${IC.back}${T('BACK', 'رجوع')}</button><div class="ct1"><b>${esc(title)}</b><small id="cstate"></small></div></div>
    ${sc ? `<div class="cscreen" data-full hidden><video playsinline autoplay muted></video><span class="badge ok"><i></i>${esc(nameIn(d, sc[0]))} ${T('IS SHARING', 'يشارك الشاشة')}</span></div>` : ''}
    <div class="cpeople${sc ? ' small' : ''}">${[user.uid, ...others].map(u => `<div class="cp" data-lv="${esc(u)}"><span class="av${u === user.uid && c.muted ? ' muted' : ''}">${esc((nameIn(d, u).replace('@', '')[0] || '?').toUpperCase())}</span><small>${esc(u === user.uid ? T('YOU', 'أنت') : nameIn(d, u))}</small></div>`).join('')}
      ${!others.length ? `<div class="cwait">${T('CALLING…', 'جاري الاتصال…')}</div>` : ''}</div>
    <div class="cacts"><button class="cbtn${c.muted ? ' on' : ''}" type="button" data-mute>${c.muted ? IC.micoff : IC.mic}<span>${c.muted ? T('UNMUTE', 'إلغاء الكتم') : T('MUTE', 'كتم')}</span></button>
      <button class="cbtn${c.deaf ? ' on' : ''}" type="button" data-deaf>${c.deaf ? IC.spkoff : IC.spk}<span>${c.deaf ? T('SOUND ON', 'تشغيل الصوت') : T('SOUND OFF', 'إيقاف الصوت')}</span></button>
      ${navigator.mediaDevices && navigator.mediaDevices.getDisplayMedia ? `<button class="cbtn${c.screen ? ' on' : ''}" type="button" data-share>${IC.screen}<span>${c.screen ? T('STOP SHARING', 'إيقاف المشاركة') : T('SHARE SCREEN', 'مشاركة الشاشة')}</span></button>` : ''}
      <button class="cbtn red" type="button" data-hang>${IC.hang}<span>${T('LEAVE', 'إنهاء')}</span></button></div>`;
  const vid = $('video', box); if (vid && sc) { vid.srcObject = sc[1]; vid.play().catch(() => {});   // shown once pictures really arrive
    const show = () => { if (vid.videoWidth > 0) vid.parentElement.hidden = false; }; vid.onresize = show; vid.onloadeddata = show; vid.onplaying = show; show(); }
  $('[data-min]', box).onclick = () => { callMin = true; callUi(); };
  $('[data-mute]', box).onclick = () => RTC.mute(); $('[data-deaf]', box).onclick = () => RTC.deafen(); $('[data-hang]', box).onclick = () => RTC.leave();
  const sh = $('[data-share]', box); if (sh) sh.onclick = () => c.screen ? RTC.stopShare() : RTC.share().then(ok => { if (!ok) toast('ما قدرنا نشارك الشاشة'); });
  const fv = $('[data-full]', box); if (fv) fv.onclick = () => { const v = $('video', fv); try { (v.requestFullscreen || v.webkitEnterFullscreen || v.webkitRequestFullscreen).call(v); } catch (e) {} };
  callLive(); drawCallBar();
}
function callLive() {   // who's talking, the call's time and its line
  const c = RTC && RTC.cur; if (!c) return; const lv = RTC.levels(); $$('#call [data-lv]').forEach(el => el.classList.toggle('talk', (lv[el.dataset.lv] || 0) > 0.06));
  const s = Math.floor((Date.now() - callT0) / 1000), st = RTC.connState(), el = $('#cstate'); if (el) el.textContent = st || `${String(Math.floor(s / 60)).padStart(2, '0')}:${String(s % 60).padStart(2, '0')}`;
  const bt = $('#callbar small'); if (bt) bt.textContent = st || `${String(Math.floor(s / 60)).padStart(2, '0')}:${String(s % 60).padStart(2, '0')}`;
}
function drawCallBar() {   // back in the app during a call: a green bar on top, tap to go back to the call
  let b = $('#callbar'); const on = RTC && RTC.cur && callMin;
  if (!on) { if (b) b.remove(); return; } if (!b) { b = document.createElement('button'); b.type = 'button'; b.id = 'callbar'; document.body.appendChild(b); b.onclick = () => { callMin = false; callUi(); }; }
  b.innerHTML = `${IC.phone}<b>${T('IN A CALL — TAP TO RETURN', 'في مكالمة — اضغط للرجوع')}</b><small></small>`; callLive();
}
function ringStart() {
  ringStop(); try { navigator.vibrate && navigator.vibrate([400, 250, 400, 250, 400]); } catch (e) {}
  try { const A = new (window.AudioContext || window.webkitAudioContext)(); ringAud = { A, t: 0 };
    const ring = () => { const t = A.currentTime; [[659, 0], [523, .18], [659, .5], [523, .68]].forEach(([f, d]) => { const o = A.createOscillator(), g = A.createGain(); o.type = 'sine'; o.frequency.value = f; g.gain.setValueAtTime(0, t + d); g.gain.linearRampToValueAtTime(.2, t + d + .02); g.gain.exponentialRampToValueAtTime(.001, t + d + .17); o.connect(g); g.connect(A.destination); o.start(t + d); o.stop(t + d + .2); }); };
    ring(); ringAud.t = setInterval(ring, 2200); } catch (e) {}
}
function ringStop() { if (ringAud) { clearInterval(ringAud.t); try { ringAud.A.close(); } catch (e) {} ringAud = null; } try { navigator.vibrate && navigator.vibrate(0); } catch (e) {} }

/* ---------------- notifications: new messages, friend requests and calls ----------------
   In the app: a banner at the top. Not in front (another app, the screen locked while the app still runs): a phone notification,
   once you allow them in Settings; tapping it opens the chat. */
const notifOn = () => LS.get('pgm-notify', false) && 'Notification' in window && Notification.permission === 'granted';
async function notify(title, body, hash, tag) {
  if (document.visibilityState === 'visible') { if (tag !== 'call') banner(title, body, hash); return; }   // a call shows its own ring screen
  if (!notifOn()) return;
  try { const reg = navigator.serviceWorker && await navigator.serviceWorker.getRegistration(); const o = { body, tag: tag || hash, renotify: true, icon: 'icons/icon-192.png', badge: 'icons/icon-192.png', data: { hash } };
    if (reg) reg.showNotification(title, o); else new Notification(title, o); } catch (e) {}
}
function banner(title, body, hash) {
  if (route.push === 'chat' && hash === '#chat/' + route.id) return;   // you're reading it already
  const b = document.createElement('button'); b.type = 'button'; b.className = 'nbanner'; b.innerHTML = `<b>${esc(title)}</b><small>${esc(body)}</small>`;
  b.onclick = () => { b.remove(); if (hash) go(hash); }; document.body.appendChild(b); requestAnimationFrame(() => b.classList.add('on'));
  setTimeout(() => { b.classList.remove('on'); setTimeout(() => b.remove(), 300); }, 4200);
}
function msgNotify(k, was, m) {
  if (!m || !user || m.from === user.uid || (was && was.id === m.id)) return;
  if (tsMs(m.at) && tsMs(m.at) <= (readMap()[k] || 0)) return;
  const title = k.startsWith('g:') ? ((GROUPS[k.slice(2)] || {}).name || 'مجموعة') + (m.name ? ' · @' + m.name : '') : '@' + ((FR[k.slice(2)] || {}).username || '');
  notify(title, m.kind === 'invite' ? '🎮 يدعوك تلعب' : String(m.text || '').slice(0, 140), '#chat/' + k, k);
}
let reqSeen = false;
function reqNotify(old) { if (!reqSeen) { reqSeen = true; return; }
  for (const [id, f] of Object.entries(FR)) if (f.status === 'in' && !(old[id] && old[id].status === 'in')) { comTab = 'requests'; notify(T('FRIEND REQUEST', 'طلب صداقة'), '@' + (f.username || '') + ' يبغى يضيفك صديق', '#community', 'req-' + id); } }
navigator.serviceWorker && navigator.serviceWorker.addEventListener && navigator.serviceWorker.addEventListener('message', e => { if (e.data && e.data.hash) go(e.data.hash); });

/* ---------------- settings ---------------- */
let installEvt = null; window.addEventListener('beforeinstallprompt', e => { e.preventDefault(); installEvt = e; if (tab === 'settings') drawTab('settings'); });
const standalone = () => window.Capacitor || matchMedia('(display-mode: standalone)').matches || navigator.standalone;
const isIOS = /iPhone|iPad|iPod/i.test(navigator.userAgent) || (navigator.platform === 'MacIntel' && navigator.maxTouchPoints > 1);
function drawSettings(v) {
  const who = PROFILE.username ? '@' + PROFILE.username : '';
  v.innerHTML = `<div class="h">${T('ACCOUNT DETAILS', 'تفاصيل الحساب')}</div>
    <div class="me notch"><span class="av lg"${myAvatar() ? ` style="background:url('${esc(myAvatar())}') center/cover no-repeat"` : ''}>${myAvatar() ? '' : esc(((PROFILE.username || PROFILE.name || user.email || '?')[0]).toUpperCase())}</span><div class="mi"><b>${esc(PROFILE.name || PROFILE.username || user.email.split('@')[0])}</b><small>${esc(who)}${PROFILE.pid ? ' · PID ' + esc(PROFILE.pid) : ''}</small></div></div>
    <div style="display:flex;gap:9px;margin:2px 0 10px"><button class="btn full" type="button" id="avSet">${T('CHANGE PICTURE', 'تغيير الصورة')}</button>${myAvatar() ? `<button class="btn full" type="button" id="avRm">${T('REMOVE', 'شيل الصورة')}</button>` : ''}</div>
    <div class="row"><span>الإيميل</span><b>${esc(user.email || '')}</b></div>
    <div class="h">${T('LICENSES', 'الرخص')}</div><div class="mlics">${licensesSection({ base: '../' })}</div>
    <div class="h">${T('APPEARANCE', 'المظهر')}</div>
    <button type="button" class="opt setb" id="sLang">${IC.info}<span><b>${T('LANGUAGE', 'اللغة')}</b><small>${LANG === 'ar' ? 'العربية' : 'English'}</small></span><i class="car">▾</i></button>
    <button type="button" class="opt setb" id="sTheme">${IC.set}<span><b>${T('THEME', 'الثيم')}</b><small>${(() => { const x = THEMES.find(t => t[0] === THEME) || THEMES[0]; return T(x[1], x[2]) + (THEME === 'auto' && themeNow() ? ' · ' + T((THEMES.find(t => t[0] === themeNow()) || [])[1] || '', (THEMES.find(t => t[0] === themeNow()) || [])[2] || '') : ''); })()}</small></span><i class="car">▾</i></button>
    <div class="h">${T('NOTIFICATIONS', 'التنبيهات')}</div>
    <button type="button" class="opt setb" id="sNotif">${IC.bell}<span><b>${T('MESSAGES, REQUESTS & CALLS', 'الرسائل والطلبات والمكالمات')}</b><small>${!('Notification' in window) ? (isIOS && !standalone() ? 'أضف التطبيق للشاشة الرئيسية أول' : 'الجهاز ما يدعمها') : Notification.permission === 'denied' ? 'مقفلة من إعدادات الجوال' : notifOn() ? T('ON', 'شغّالة') : T('OFF', 'مطفأة')}</small></span><i class="tg${notifOn() ? ' on' : ''}"><i></i></i></button>
    <div class="h">${T('MY DEVICES', 'أجهزتي')}</div>
    ${Object.values(DEVS).length ? Object.entries(DEVS).map(([k, d]) => `<div class="dev">${IC.pc}<div class="dn"><b>${esc(d.name || 'PC')}</b><small>${d.online ? 'متصل الآن' : 'آخر ظهور ' + esc(ago(tsMs(d.at)))}</small></div><button type="button" class="pwb" data-pw="${esc(k)}" aria-label="${T('POWER', 'التشغيل والإيقاف')}">${IC.power}</button><span class="online${d.online ? '' : ' off'}"><i></i>${d.online ? 'ONLINE' : 'OFFLINE'}</span></div>`).join('') : `<div class="note">${IC.pc}<span>ما فيه أجهزة. حمّل تطبيق Premium Games على الكمبيوتر وسجّل بنفس الحساب.</span></div>`}
    ${!standalone() ? `<div class="h">${T('INSTALL THE APP', 'ثبّت التطبيق')}</div>
      ${isIOS ? `<div class="note">${IC.info}<span>على الآيفون: اضغط زر المشاركة في Safari، وبعدين <b>إضافة إلى الشاشة الرئيسية</b>. يصير التطبيق على شاشتك مثل أي تطبيق.</span></div>`
        : `<div style="display:flex;flex-direction:column;gap:9px">${installEvt ? `<button class="btn w full" type="button" id="inst">${IC.dl}${T('INSTALL APP', 'ثبّت التطبيق')}</button>` : ''}<a class="btn full" href="../downloads/PremiumGames.apk" download>${IC.dl}${T('DOWNLOAD FOR ANDROID (APK)', 'تحميل للأندرويد (APK)')}</a></div>`}` : ''}
    <div class="h">${T('ABOUT', 'عن التطبيق')}</div>
    <div class="row"><span>الإصدار</span><b class="num">${VERSION}</b></div>
    <div class="row"><span>المتجر على الكمبيوتر</span><b><a href="../" style="color:#fff">premiumstudiogames.github.io</a></b></div>
    <div style="margin-top:22px"><button class="btn r full" type="button" id="out">${T('SIGN OUT', 'تسجيل الخروج')}</button></div>
    <div class="foot">TERMINAL: SECURE // MOBILE COMPANION ${VERSION}</div>`;
  bindPower(v);
  $('#avSet', v).onclick = async () => { const img = await pickPicture(); if (!img) return; toast(T('SAVING…', 'جارٍ الحفظ…'));   // the account's picture (the computer shows it too)
    try { await setAvatar(img); toast(T('PICTURE CHANGED', 'تغيّرت الصورة ✓')); } catch (e) { toast(T('COULD NOT SAVE IT', 'ما انحفظت الصورة، جرّب مرة ثانية')); } drawSettings(v); };
  const avr = $('#avRm', v); if (avr) avr.onclick = async () => { try { await setAvatar(''); } catch (e) { toast(T('COULD NOT REMOVE IT', 'ما انشالت الصورة')); } drawSettings(v); };
  $('#sNotif', v).onclick = async () => { if (!('Notification' in window)) return toast(isIOS ? 'أضف التطبيق للشاشة الرئيسية من Safari وبعدين فعّلها' : 'الجهاز ما يدعم التنبيهات');
    if (notifOn()) { LS.set('pgm-notify', false); return drawSettings(v); }
    const p = await Notification.requestPermission().catch(() => 'denied'); if (p === 'granted') { LS.set('pgm-notify', true); notify('Premium Games', 'التنبيهات شغّالة ✓'); } else toast('التنبيهات مقفلة: افتحها من إعدادات الجوال'); drawSettings(v); };
  $('#sLang', v).onclick = async () => { const l = await pick(T('LANGUAGE', 'اللغة'), [['en', 'ENGLISH', 'English', 'English'], ['ar', 'العربية', 'العربية', 'Arabic']], LANG);
    if (!l || l === LANG) return; LANG = l; LS.set('pg-lang', LANG); frame(); themeApply(); const t = tab; tab = ''; setTab(t); drawBadges(); };
  $('#sTheme', v).onclick = async () => { const th = await pick(T('THEME', 'الثيم'), THEMES, THEME); if (!th || th === THEME) return; THEME = th; LS.set('pg-theme', THEME); themeApply(); drawSettings(v); };
  const ib = $('#inst', v); if (ib) ib.onclick = async () => { try { installEvt.prompt(); await installEvt.userChoice; } catch (e) {} installEvt = null; drawSettings(v); };
  $('#out', v).onclick = async () => { if (await sheet(`<h3>${T('SIGN OUT?', 'تسجيل الخروج؟')}</h3><p>بتطلع من حسابك على هذا الجوال.</p>`, [[T('SIGN OUT', 'تسجيل الخروج'), 'r', true], [T('CANCEL', 'إلغاء'), '', false]])) signOut(auth); };
}

/* ---------------- start ---------------- */
function bootDone() { const b = $('#boot'); if (b && !b.classList.contains('out')) { b.classList.add('out'); setTimeout(() => b.remove(), 400); } }
function startData(u) {
  getDoc(doc(fs, 'users', u.uid)).then(d => { if (user !== u) return; const x = d.exists() ? d.data() : {}; PROFILE = { name: x.name || x.displayName || u.displayName || '', username: x.username || '', pid: x.pid || '' }; draw(); }).catch(() => {});
  keep('lib', onSnapshot(collection(fs, 'users', u.uid, 'library'), s => { LIB = {}; s.forEach(d => { LIB[d.id] = d.data(); }); draw(); }, () => {}));
  keep('friends', onSnapshot(collection(fs, 'users', u.uid, 'friends'), s => { const old = FR; FR = {}; s.forEach(d => { FR[d.id] = d.data(); }); reqNotify(old); lastSubs(); drawBadges(); if (tab === 'community' && !route.push) drawTab('community'); }, () => {}));
  keep('devs', onValue(ref(db, `devices/${u.uid}`), s => { const v = s.val() || {}; DEVS = {}; for (const [k, d] of Object.entries(v)) if (d && typeof d === 'object' && d.name) DEVS[k] = d;
    if (tab === 'library' || route.push === 'game') { if (tab === 'library') drawTab('library'); if (route.push === 'game') drawPush(); } }, () => {}));
  getDocs(collection(fs, 'sales')).then(s => { SALES = {}; s.forEach(d => { SALES[d.id] = d.data(); }); draw(); }).catch(() => {});
}
onAuthStateChanged(auth, u => {
  Object.keys(subs).forEach(off); if (RTC && RTC.cur) RTC.leave(); callUi(); user = u || null; PROFILE = {}; LIB = {}; DEVS = {}; FR = {}; GROUPS = {}; LAST = {}; qrStop();
  if (!u) { drawLogin(); bootDone(); return; }
  frame(); startData(u); rtcStart(); comStart(); tab = ''; route = {}; onRoute(); bootDone();
});
// Android (the app window): the back button closes a sheet, goes back a page, or leaves the app from a main tab
const CapApp = window.Capacitor && window.Capacitor.Plugins && window.Capacitor.Plugins.App;
if (CapApp) CapApp.addListener('backButton', () => { const v = $('.veil.on'); if (v) { v.click(); return; }
  if (user && (route.push || tab !== 'store')) { if (route.push) history.back(); else go('#store'); } else CapApp.exitApp(); });
/* updates by themselves: the app asks m/version.json (never from a cache) when it opens, when you come back to it and every
   5 minutes; a newer version reloads it — at once when you come back to it, otherwise as soon as you're on a main page with
   nothing open (no chat, no dialog), so nothing you're doing is lost. No removing and adding it again. */
let updWant = false;
async function updCheck(resume) {
  try { const j = await fetch('version.json?t=' + Date.now(), { cache: 'no-store' }).then(r => r.ok ? r.json() : null); if (!j || !j.version || j.version === VERSION) return;
    const k = 'pgm-upd-' + j.version, last = +sessionStorage.getItem(k) || 0; if (Date.now() - last < 60000) return;   // never a reload loop
    updWant = j.version; if (resume || updIdle()) updGo(); } catch (e) {}
}
const updIdle = () => !route.push && !$('.veil') && !(document.activeElement && /INPUT|TEXTAREA/.test(document.activeElement.tagName));
function updGo() { try { sessionStorage.setItem('pgm-upd-' + updWant, Date.now()); } catch (e) {}
  const go = () => location.reload(); if (navigator.serviceWorker && navigator.serviceWorker.getRegistration) navigator.serviceWorker.getRegistration().then(r => r ? r.update().catch(() => {}).then(go) : go()).catch(go); else go(); }
document.addEventListener('visibilitychange', () => { if (document.visibilityState === 'visible') updCheck(true); });
addEventListener('pageshow', e => { if (e.persisted) updCheck(true); });
setInterval(() => { if (updWant && updIdle()) updGo(); else updCheck(false); }, 5 * 60000);
setInterval(() => { if (updWant && updIdle() && document.visibilityState === 'visible') updGo(); }, 5000);
updCheck(true);
loadCatalog();
// the studio's games' pages from the database (edited in the partner portal): over games-data.js, here and in the store alike
watchOfficial(fs, pages => { applyOfficial(ALLG, pages, { req: REQ, pics: PICS });
  for (const x of pages) { const i = GAMES.findIndex(g => g.id === x.id), src = ALLG.find(g => g.id === x.id); if (!src) continue;
    if (src.hidden) { if (i >= 0) GAMES.splice(i, 1); } else if (i >= 0) GAMES[i] = { ...src }; else GAMES.splice(GAMES.filter(g => !g.engineGame).length, 0, { ...src }); }
  draw(); });
setTimeout(bootDone, 6000);
