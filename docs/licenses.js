// Premium Games · licenses (الرخص). Each account's licenses are in Firestore licenses/{uid} ({ programmer: <when it was granted> }): only
// the Premium Games group grants them (the console / an admin), you can only see yours. When one is granted you're told once,
// in the middle of the screen ("تم قبول الرخصة"): that you saw it is kept in licseen/{uid} (yours to write) and on this device.
// The first license: the programmer license (رخصة مبرمج). Without it Premium Engine can't be used.
import { getApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth, onAuthStateChanged } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getFirestore, doc, onSnapshot, getDoc, setDoc } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";

export const LICENSES = [
  { id: 'programmer', ar: 'رخصة مبرمج', en: 'PROGRAMMER LICENSE', what: 'تسمح لك تستخدم Premium Engine: تسوي مشاريعك وتبني ألعابك وتنشرها.', whatEn: 'Lets you use Premium Engine: make projects, build your games and publish them.' },
];
const subs = new Set();
let cur = { uid: '', name: '', lic: {}, ready: false }, unsub = null;
const KEY = uid => 'pg-lic-' + uid, SEEN = uid => 'pg-licseen-' + uid;
const ls = (k, d) => { try { const v = localStorage.getItem(k); return v == null ? d : JSON.parse(v); } catch (e) { return d; } };
const lsSet = (k, v) => { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} };
export const myLicenses = () => cur.lic;
export const hasLicense = id => !!(cur.lic && cur.lic[id]);
export const licensesReady = () => cur.ready;
export function onLicenses(f) { subs.add(f); try { f(cur.lic, cur.uid); } catch (e) {} return () => subs.delete(f); }
const tell = () => subs.forEach(f => { try { f(cur.lic, cur.uid); } catch (e) {} });
const esc = s => String(s == null ? '' : s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const when = v => { const t = v && v.toMillis ? v.toMillis() : typeof v === 'number' ? v : v && v.seconds ? v.seconds * 1000 : 0; if (!t) return '—'; const d = new Date(t); return `${d.getFullYear()}/${String(d.getMonth() + 1).padStart(2, '0')}/${String(d.getDate()).padStart(2, '0')}`; };
// the license's number: from the account and the license, always the same (PG-PRG-XXXX-XXXX)
const numOf = (uid, id) => { let h = 2166136261; for (const c of uid + ':' + id) { h ^= c.charCodeAt(0); h = Math.imul(h, 16777619) >>> 0; } const s = h.toString(36).toUpperCase().padStart(8, '0').slice(-8); return `PG-${id.slice(0, 3).toUpperCase()}-${s.slice(0, 4)}-${s.slice(4)}`; };

/* the card: like an ID card. Granted: gold edge, the group's stamp "معتمد من مجموعة بريميوم جيمز". Not granted: grey, locked. */
export function licenseCard(id, opt = {}) {
  const L = LICENSES.find(x => x.id === id); if (!L) return ''; const g = cur.lic && cur.lic[id], base = opt.base || '';
  return `<div class="pglic${g ? ' on' : ' off'}${opt.big ? ' big' : ''}" dir="rtl">
    <div class="pglic-shine"></div>
    <div class="pglic-top"><img src="${base}img/brand/gems-icon.png" alt=""><div><b>PREMIUM GAMES</b><small>مجموعة بريميوم جيمز</small></div><span class="pglic-chip"></span></div>
    <div class="pglic-name"><b>${esc(L.ar)}</b><small>${esc(L.en)}</small></div>
    <div class="pglic-rows"><div><small>صاحب الرخصة</small><b>${esc(g ? (cur.name || 'PLAYER') : '—')}</b></div><div><small>تاريخ الإصدار</small><b class="n">${g ? when(g.at || g) : '—'}</b></div><div><small>رقم الرخصة</small><b class="n">${g ? numOf(cur.uid, id) : '—'}</b></div></div>
    <div class="pglic-foot">${g ? `<span class="pglic-ok"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.4"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg></span><b>معتمد من مجموعة بريميوم جيمز</b>` : `<span class="pglic-lock"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2"><rect x="5" y="11" width="14" height="9" rx="1.5"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/></svg></span><b>غير ممنوحة لحسابك</b>`}</div>
  </div>`;
}
export function licensesSection(opt = {}) {
  return `<div class="pglics">${LICENSES.map(L => `<div class="pglic-it">${licenseCard(L.id, opt)}<p dir="rtl">${esc(L.what)}</p></div>`).join('')}</div>`;
}
/* the notice in the middle of the screen: "تم قبول الرخصة" with the card, once per license */
function notice(ids) {
  if (document.getElementById('pglicN')) return;
  const L = LICENSES.find(x => x.id === ids[0]); if (!L) return;
  const base = /\/m\/(index\.html)?$/.test(location.pathname) ? '../' : '';
  const n = document.createElement('div'); n.id = 'pglicN';
  n.innerHTML = `<div class="pglicN-box" dir="rtl"><div class="pglicN-t"><span class="pglicN-ok"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.6"><path d="M5 12.5l4.5 4.5L19 7.5"/></svg></span><b>تم قبول الرخصة</b><small>${esc(L.ar)} صارت لحسابك. تلقاها في حسابك تحت «الرخص».</small></div>
    ${licenseCard(L.id, { base, big: true })}<button type="button" class="pglicN-b">تمام</button></div>`;
  document.body.appendChild(n); requestAnimationFrame(() => n.classList.add('in'));
  const close = () => { n.classList.remove('in'); setTimeout(() => n.remove(), 260); markSeen(ids); };
  n.querySelector('.pglicN-b').onclick = close; n.addEventListener('click', e => { if (e.target === n) close(); });
}
async function markSeen(ids) {
  const uid = cur.uid; if (!uid) return; const s = ls(SEEN(uid), {}); ids.forEach(i => s[i] = 1); lsSet(SEEN(uid), s);
  try { await setDoc(doc(getFirestore(getApp()), 'licseen', uid), Object.fromEntries(ids.map(i => [i, true])), { merge: true }); } catch (e) {}
}
async function checkNew() {
  const uid = cur.uid, have = Object.keys(cur.lic || {}).filter(k => LICENSES.find(L => L.id === k)); if (!uid || !have.length) return;
  let seen = ls(SEEN(uid), {}); const fresh0 = have.filter(k => !seen[k]); if (!fresh0.length) return;
  try { const d = await getDoc(doc(getFirestore(getApp()), 'licseen', uid)); if (d.exists()) { seen = Object.assign(seen, d.data()); lsSet(SEEN(uid), seen); } } catch (e) {}
  if (uid !== cur.uid) return; const fresh = have.filter(k => !seen[k]); if (fresh.length) notice(fresh);
}
function css() {
  if (document.getElementById('pglicCss')) return; const s = document.createElement('style'); s.id = 'pglicCss';
  s.textContent = `
.pglics{display:flex;flex-wrap:wrap;gap:22px}.pglic-it{display:flex;flex-direction:column;gap:10px;width:min(100%,430px)}.pglic-it>p{margin:0;color:#b8c1c9;font:400 14px/1.7 'Readex Pro',system-ui,sans-serif;text-align:right}
.pglic{position:relative;width:100%;aspect-ratio:1.586/1;border-radius:16px;overflow:hidden;padding:18px 20px;box-sizing:border-box;display:flex;flex-direction:column;justify-content:space-between;color:#fff;font-family:'Readex Pro',system-ui,sans-serif;
  background:radial-gradient(120% 90% at 0% 0%,#2a3442 0%,#141a22 46%,#0b0f14 100%);border:1.5px solid #3a4552;box-shadow:0 14px 40px rgba(0,0,0,.45),inset 0 1px 0 rgba(255,255,255,.06)}
.pglic.on{border-color:#c9a24a;background:radial-gradient(120% 90% at 0% 0%,#3a3222 0%,#17150f 44%,#0b0b0a 100%);box-shadow:0 14px 40px rgba(0,0,0,.5),0 0 0 1px rgba(242,190,80,.25),inset 0 1px 0 rgba(255,230,170,.12)}
.pglic.off{filter:saturate(.2);opacity:.78}
.pglic-shine{position:absolute;inset:0;pointer-events:none;background:linear-gradient(115deg,transparent 30%,rgba(255,255,255,.07) 45%,transparent 60%),repeating-linear-gradient(135deg,rgba(255,255,255,.018) 0 2px,transparent 2px 7px)}
.pglic-top{display:flex;align-items:center;gap:12px;position:relative}.pglic-top img{width:40px;height:40px;object-fit:contain;filter:drop-shadow(0 2px 6px rgba(0,0,0,.5))}.pglic-top b{display:block;font-family:'Saira Stencil One','Rajdhani',sans-serif;font-weight:400;font-size:17px;letter-spacing:.06em;direction:ltr;text-align:right}.pglic-top small{display:block;color:#c9b98f;font-size:11.5px}.pglic.off .pglic-top small{color:#9aa4ad}
.pglic-chip{margin-right:auto;width:42px;height:32px;border-radius:6px;background:linear-gradient(135deg,#e9cf86,#a98431 55%,#e5c873);box-shadow:inset 0 0 0 1px rgba(0,0,0,.25)}.pglic.off .pglic-chip{background:linear-gradient(135deg,#9aa3ab,#5d666e)}
.pglic-name{position:relative}.pglic-name b{display:block;font-size:30px;font-weight:700;line-height:1.15;color:#fff}.pglic.on .pglic-name b{color:#f6dc97;text-shadow:0 2px 14px rgba(242,190,80,.25)}.pglic-name small{display:block;direction:ltr;text-align:right;font-family:'Rajdhani',system-ui,sans-serif;font-size:13px;letter-spacing:.22em;color:#aab3bb;margin-top:2px}
.pglic-rows{display:flex;gap:18px;position:relative}.pglic-rows>div{min-width:0}.pglic-rows small{display:block;color:#8f99a3;font-size:10.5px}.pglic-rows b{display:block;font-size:13.5px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;max-width:150px}.pglic-rows b.n{direction:ltr;text-align:right;font-family:'Rajdhani',monospace;letter-spacing:.06em;font-size:14px}
.pglic-foot{display:flex;align-items:center;gap:9px;position:relative;border-top:1px solid rgba(255,255,255,.1);padding-top:10px}.pglic-foot b{font-size:14px;font-weight:600}.pglic.on .pglic-foot b{color:#f2cf78}
.pglic-ok,.pglic-lock{width:24px;height:24px;border-radius:50%;display:grid;place-items:center;flex:0 0 auto}.pglic-ok{background:#3fd46a;color:#07140b}.pglic-lock{border:1.5px solid #7d8790;color:#aab3bb}.pglic-ok svg,.pglic-lock svg{width:15px;height:15px}
.pglic.big{max-width:430px}
#pglicN{position:fixed;inset:0;z-index:99999;display:grid;place-items:center;background:rgba(4,6,9,.72);backdrop-filter:blur(6px);-webkit-backdrop-filter:blur(6px);opacity:0;transition:opacity .25s ease;padding:20px}
#pglicN.in{opacity:1}#pglicN .pglicN-box{width:min(470px,100%);display:flex;flex-direction:column;align-items:center;gap:18px;padding:26px 22px 22px;border:1.5px solid #3a4552;border-radius:14px;background:#0e1318;box-shadow:0 30px 80px rgba(0,0,0,.6);transform:translateY(10px) scale(.98);transition:transform .25s ease}
#pglicN.in .pglicN-box{transform:none}.pglicN-t{display:flex;flex-direction:column;align-items:center;gap:6px;text-align:center;font-family:'Readex Pro',system-ui,sans-serif}.pglicN-t b{font-size:24px;color:#fff}.pglicN-t small{color:#b8c1c9;font-size:14px;line-height:1.6}
.pglicN-ok{width:46px;height:46px;border-radius:50%;background:#3fd46a;color:#07140b;display:grid;place-items:center;box-shadow:0 0 0 6px rgba(63,212,106,.15)}.pglicN-ok svg{width:26px;height:26px}
.pglicN-b{width:100%;height:46px;border:1.5px solid #fff;border-radius:7px;background:#f3f5f7;color:#0c1015;font:600 16px 'Readex Pro',system-ui,sans-serif;cursor:pointer}
.pglock{display:flex;flex-direction:column;align-items:center;gap:16px;text-align:center;padding:40px 20px;border:1.5px solid #2d363f;border-radius:10px;background:#0c1014}.pglock h3{margin:0;font-size:24px;color:#fff}.pglock p{margin:0;color:#b8c1c9;font:400 15px/1.7 'Readex Pro',system-ui,sans-serif;max-width:520px}`;
  document.head.appendChild(s);
}
// follows who is signed in: their licenses from this device at once, then live from Firestore
export function startLicenses() {
  let app; try { app = getApp(); } catch (e) { setTimeout(startLicenses, 500); return; }
  css();
  onAuthStateChanged(getAuth(app), u => {
    if (unsub) { try { unsub(); } catch (e) {} unsub = null; }
    cur = { uid: u ? u.uid : '', name: u ? (u.displayName || (u.email || '').split('@')[0] || '') : '', lic: u ? ls(KEY(u.uid), {}) : {}, ready: false }; tell();
    if (!u) return;
    unsub = onSnapshot(doc(getFirestore(app), 'licenses', u.uid), d => {
      if (cur.uid !== u.uid) return; const lic = d.exists() ? (d.data() || {}) : {}; cur.lic = lic; cur.ready = true; lsSet(KEY(u.uid), lic); tell(); checkNew();
    }, () => { cur.ready = true; tell(); });
  });
}
