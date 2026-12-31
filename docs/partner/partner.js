/* Premium Gems · Partner Portal (PORTAL.md).
   One place to run the store, like Steamworks / Epic's Developer Portal: the games' store pages, editions and prices; builds and
   their review; payments, refunds, gifts, coins and subscriptions; players and licenses; sales, codes and Premium Plus; reports;
   the team and what each member may do; and a log of everything done here.
   Who sees what comes from the database's rules (firestore.rules: can(...)): the owner account sees everything; a team member
   (staff/<uid> {perms}) sees what his permissions allow; a developer sees the games his team publishes from Premium Engine. */
import { initializeApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth, onAuthStateChanged, signInWithEmailAndPassword, signOut, setPersistence, browserLocalPersistence, sendPasswordResetEmail, sendEmailVerification } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getFirestore, doc, getDoc, getDocs, setDoc, updateDoc, deleteDoc, addDoc, collection, collectionGroup, query, where, orderBy, limit, onSnapshot,
  serverTimestamp, writeBatch, increment, Timestamp, deleteField } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";
import { GAMES as BUILTIN, REQ as BREQ, PICS as BPICS } from "../games-data.js?v=4";
import { gameToPage } from "../store-live.js?v=2";

const PORTAL_VERSION = "00.00.03";
const fb = initializeApp({ apiKey: "AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0", authDomain: "premium-studio-f9bc9.firebaseapp.com", projectId: "premium-studio-f9bc9",
  storageBucket: "premium-studio-f9bc9.firebasestorage.app", messagingSenderId: "113306830657", appId: "1:113306830657:web:ac19723291cb10e7ca83c0" });
const auth = getAuth(fb), fs = getFirestore(fb);
setPersistence(auth, browserLocalPersistence).catch(() => {});

/* ---------------- helpers ---------------- */
const $ = s => document.querySelector(s), $$ = s => [...document.querySelectorAll(s)];
const esc = s => String(s == null ? "" : s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const tsMs = t => !t ? 0 : typeof t === "number" ? t : t.toMillis ? t.toMillis() : t.seconds ? t.seconds * 1000 : t instanceof Date ? t.getTime() : 0;
const usd = p => "$" + (+p || 0).toLocaleString("en-US", { minimumFractionDigits: 2, maximumFractionDigits: 2 });
const money = p => p == null ? "—" : +p === 0 ? T("FREE", "مجاني") : "$" + (+p).toLocaleString("en-US", { minimumFractionDigits: 2, maximumFractionDigits: 2 });
const COIN_UNIT = 10000, coins = n => ((n || 0) / COIN_UNIT).toLocaleString("en-US", { maximumFractionDigits: 4 });
const fdate = t => { const ms = tsMs(t); if (!ms) return "—"; const d = new Date(ms); return `${d.getFullYear()}/${String(d.getMonth() + 1).padStart(2, "0")}/${String(d.getDate()).padStart(2, "0")}`; };
const ftime = t => { const ms = tsMs(t); if (!ms) return "—"; const d = new Date(ms); return fdate(ms) + " " + String(d.getHours()).padStart(2, "0") + ":" + String(d.getMinutes()).padStart(2, "0"); };
const clone = o => JSON.parse(JSON.stringify(o == null ? null : o));
const LS = { get(k, d) { try { const v = localStorage.getItem(k); return v == null ? d : JSON.parse(v); } catch (e) { return d; } }, set(k, v) { try { localStorage.setItem(k, JSON.stringify(v)); } catch (e) {} } };
let LANG = LS.get("pg-lang", "en");   // the same setting as the store's
const T = (en, ar) => LANG === "ar" ? ar : en;
const IC = {
  home: '<path d="M3 11 12 4l9 7"/><path d="M5 10v10h14V10"/><path d="M10 20v-6h4v6"/>', games: '<rect x="3" y="6" width="18" height="12" rx="3"/><path d="M7 12h4M9 10v4"/><circle cx="15.5" cy="11" r=".9"/><circle cx="17.5" cy="13.5" r=".9"/>',
  builds: '<path d="M12 3 3 7.5 12 12l9-4.5L12 3Z"/><path d="m3 12 9 4.5 9-4.5"/><path d="m3 16.5 9 4.5 9-4.5"/>', orders: '<path d="M4 4h16v16H4z"/><path d="M8 9h8M8 13h8M8 17h5"/>',
  players: '<circle cx="9" cy="8" r="3.5"/><path d="M2.5 20c.6-3.6 3.2-5.5 6.5-5.5s5.9 1.9 6.5 5.5"/><circle cx="17" cy="9" r="2.6"/><path d="M16.5 14.6c2.6.2 4.3 1.9 5 4.9"/>',
  price: '<path d="M20.6 13.4 13.4 20.6a2 2 0 0 1-2.8 0L3 13V3h10l7.6 7.6a2 2 0 0 1 0 2.8Z"/><circle cx="7.5" cy="7.5" r="1.5"/>', chart: '<path d="M4 20V4"/><path d="M4 20h16"/><path d="M8 16v-5M12 16V8M16 16v-3M20 16V6"/>',
  team: '<path d="M12 3 4 6v6c0 4.5 3.4 8 8 9 4.6-1 8-4.5 8-9V6l-8-3Z"/><path d="m9 12 2 2 4-4"/>', log: '<circle cx="12" cy="12" r="9"/><path d="M12 7v5l3 2"/>',
  out: '<path d="M15 4h4v16h-4"/><path d="M10 8 6 12l4 4M6 12h10"/>', search: '<circle cx="11" cy="11" r="6.5"/><path d="m20 20-4.2-4.2"/>', plus: '<path d="M12 5v14M5 12h14"/>',
  x: '<path d="M6 6l12 12M18 6 6 18"/>', ext: '<path d="M14 4h6v6"/><path d="M20 4 11 13"/><path d="M19 14v6H4V5h6"/>', dl: '<path d="M12 4v11"/><path d="m7 10 5 5 5-5"/><path d="M5 20h14"/>'
};
const svg = k => `<svg class="ic" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${IC[k] || ""}</svg>`;
function toast(t) { const e = $("#ppToast"); e.textContent = t; e.classList.add("on"); clearTimeout(toast.t); toast.t = setTimeout(() => e.classList.remove("on"), 3200); }
function modal(html, wire) { $("#ppMbox").innerHTML = html; $("#ppModal").hidden = false; if (wire) wire($("#ppMbox")); const f = $("#ppMbox input,#ppMbox select"); if (f) setTimeout(() => f.focus(), 30); }
const closeModal = () => { $("#ppModal").hidden = true; $("#ppMbox").innerHTML = ""; };
$("#ppModal").addEventListener("click", e => { if (e.target.id === "ppModal" || e.target.closest("[data-close]")) closeModal(); });
addEventListener("keydown", e => { if (e.key === "Escape" && !$("#ppModal").hidden) closeModal(); });
function confirmBox(title, text, ok, fn, danger = true) {
  modal(`<h2>${esc(title)}</h2><p class="ar">${esc(text)}</p><div class="acts"><button class="pp-btnd" data-close type="button">${T("CANCEL", "إلغاء")}</button><button class="${danger ? "pp-btnr" : "pp-btnw"}" id="cfOk" type="button">${esc(ok)}</button></div>`,
    m => m.querySelector("#cfOk").onclick = async () => { m.querySelector("#cfOk").disabled = true; try { await fn(); closeModal(); } catch (e) { m.querySelector("#cfOk").disabled = false; toast(errText(e)); } });
}
const errText = e => e && e.code === "permission-denied" ? T("Not allowed for your account", "حسابك ما عنده صلاحية لهذا") : (e && (e.message || e.code)) || String(e);
const head = (title, sub, right = "") => `<div class="pp-head"><h1><span class="tri">▼</span>${esc(title)}${sub ? ` <i>// ${esc(sub)}</i>` : ""}</h1>${right ? `<div class="r">${right}</div>` : ""}</div>`;
const pill = (cls, t) => `<span class="pp-pill ${cls}"><i></i>${esc(t)}</span>`;
const ST = { pending: ["a", "PENDING", "بانتظار الدفع"], paid: ["g", "PAID", "مدفوع"], granted: ["b", "GRANTED", "ممنوح"], free: ["n", "FREE", "مجاني"], plus: ["b", "PLUS", "بلس"],
  sent: ["g", "SENT", "انرسلت"], rejected: ["r", "REJECTED", "مرفوض"], done: ["g", "DONE", "تم"], active: ["g", "ACTIVE", "شغّال"], approved: ["g", "APPROVED", "مقبولة"],
  published: ["g", "LIVE", "منشورة"], draft: ["a", "DRAFT", "مسودة"], hidden: ["n", "HIDDEN", "مخفية"] };
const stPill = s => { const x = ST[s] || ["n", String(s || "—").toUpperCase(), s]; return pill(x[0], T(x[1], x[2])); };
const initials = n => esc(String(n || "?").trim().charAt(0).toUpperCase() || "?");

/* ---------------- state ---------------- */
const S = { user: null, me: null, perms: [], owner: false, ready: false, team: new Set(),
  pages: {}, users: {}, orders: [], coinOrders: [], plusOrders: [], gifts: [], refunds: [], codes: {}, sales: {}, plusCfg: { monthly: [], catalog: {}, discount: 0 },
  audit: [], staff: {}, manifest: { games: {} }, latest: {}, versions: {}, review: { auto: true }, loaded: {} };
let unsubs = [];
const can = p => S.owner || S.perms.includes("all") || S.perms.includes(p);
const isAdmin = () => S.owner || S.perms.includes("all");
const myName = () => (S.me && (S.me.username ? "@" + S.me.username : S.me.name)) || (S.user && S.user.email ? S.user.email.split("@")[0] : "");
const PERMS = [["all", "EVERYTHING", "كل شي"], ["store", "STORE PAGES", "صفحات المتجر"], ["builds", "BUILDS", "النسخ والمراجعة"], ["players", "PLAYERS", "اللاعبين"],
  ["orders", "PAYMENTS", "المدفوعات"], ["pricing", "PRICING", "الأسعار والعروض"], ["reports", "REPORTS", "التقارير"]];
const LICENSES = [{ id: "programmer", en: "PROGRAMMER LICENSE", ar: "رخصة مبرمج" }];

/* the log: what was done here, by whom (audit/<id>, read by the owner and full admins) */
async function log(action, target, detail) {
  try { await addDoc(collection(fs, "audit"), { by: S.user.uid, byName: myName().slice(0, 60), at: serverTimestamp(), action, target: String(target || "").slice(0, 120), ...(detail ? { detail: String(detail).slice(0, 3900) } : {}) }); } catch (e) {}
}

/* ---------------- the games: the studio's (games-data.js, and their pages in the database) and the engine games (pc_games) ---------------- */
const builtinOf = id => BUILTIN.find(g => g.id === id) || null;
const picUrl = u => !u ? "" : /^(https?:|data:)/.test(u) ? u : "../" + u.replace(/^\.?\//, "");
function gameList() {
  const ids = new Set([...BUILTIN.map(g => g.id), ...Object.keys(S.pages)]);
  return [...ids].map(id => {
    const page = S.pages[id] || null, b = builtinOf(id), official = !!(b || (page && page.official));
    const title = (page && (page.titleEn || page.title)) || (b && (b.en || b.title)) || id;
    const status = page ? page.status || "draft" : b && b.hidden ? "hidden" : "published";
    const cover = picUrl((page && page.cover) || (BPICS[id] || [])[0] || "");
    const eds = page && Array.isArray(page.editions) && page.editions.length ? page.editions.map(e => ({ ...e, price: page.prices && e.id in page.prices ? page.prices[e.id] : e.price })) : (b ? b.editions : []);
    const team = page && page.team ? page.team : {};
    return { id, page, b, official, title, status, cover, eds, team, mine: !!(S.user && team[S.user.uid] && ["owner", "admin"].includes(team[S.user.uid])) };
  }).filter(g => g.official ? (can("store") || can("builds") || can("pricing") || can("reports") || g.mine) : (can("store") || can("builds") || g.mine))
    .sort((a, c) => (c.official - a.official) || a.title.localeCompare(c.title));
}
const gameById = id => gameList().find(g => g.id === id) || null;
const gameTitle = id => { const g = gameList().find(x => x.id === id); return g ? g.title : id; };
const edName = (gid, eid) => { const g = gameList().find(x => x.id === gid); const e = g && (g.eds || []).find(x => x.id === eid); return e ? e.name : eid; };

/* ---------------- sign in ---------------- */
function drawGate(msg) {
  $("#ppSide").innerHTML = ""; $("#ppBar").hidden = true;
  $("#ppMain").innerHTML = `<div class="pp-gate"><i class="pp-cn a"></i><i class="pp-cn b"></i><i class="pp-cn c"></i><i class="pp-cn d"></i>
    <h2>${T("PARTNER PORTAL", "بوابة الإدارة")}</h2><p>${T("Sign in with your Premium Gems account", "سجّل دخولك بحساب بريميوم جيمز")}</p>
    <form id="gf" novalidate><label class="pp-fld"><span>EMAIL</span><input id="gE" type="email" class="ltr" autocomplete="email" required></label>
    <label class="pp-fld"><span>PASSWORD</span><input id="gP" type="password" class="ltr" autocomplete="current-password" required></label>
    <div class="pp-err" id="gErr">${esc(msg || "")}</div><button class="pp-btnw" type="submit">${T("SIGN IN", "دخول")}</button>
    <button class="pp-btnd sm" id="gForgot" type="button">${T("FORGOT PASSWORD", "نسيت كلمة السر")}</button></form></div>`;
  $("#gf").onsubmit = async ev => { ev.preventDefault(); const b = ev.target.querySelector("button[type=submit]"); b.disabled = true; $("#gErr").textContent = "";
    try { await signInWithEmailAndPassword(auth, $("#gE").value.trim().toLowerCase(), $("#gP").value); } catch (e) { b.disabled = false; $("#gErr").textContent = T("Wrong email or password", "الإيميل أو كلمة السر غلط"); } };
  $("#gForgot").onclick = async () => { const m = $("#gE").value.trim(); if (!m) { $("#gErr").textContent = T("Write your email first", "اكتب إيميلك أول"); return; }
    try { await sendPasswordResetEmail(auth, m); $("#gErr").textContent = T("If it is registered, a link is on its way", "إذا الإيميل مسجّل بيوصلك رابط"); } catch (e) { $("#gErr").textContent = errText(e); } };
}
onAuthStateChanged(auth, async u => {
  unsubs.forEach(f => { try { f(); } catch (e) {} }); unsubs = []; Object.assign(S, { user: u, me: null, perms: [], owner: false, ready: false, team: new Set(), loaded: {} });
  if (!u) { drawGate(); return; }
  try { if (u.email && !u.emailVerified) { await u.reload(); await u.getIdToken(true); } } catch (e) {}
  $("#ppMain").innerHTML = '<div class="pp-boot"><img src="../img/brand/gems-icon.png" alt=""><i></i></div>';
  try { const me = await getDoc(doc(fs, "users", u.uid)); S.me = me.exists() ? me.data() : null; } catch (e) {}
  try { const st = await getDoc(doc(fs, "staff", u.uid)); if (st.exists()) S.perms = Array.isArray(st.data().perms) ? st.data().perms : []; } catch (e) {}
  S.why = [];
  if (!S.perms.length) { try { await getDocs(query(collection(fs, "staff"), limit(1))); S.owner = true; } catch (e) { S.why.push("owner:" + (e.code || e.message || e)); } }   // only the owner account (or a full admin) can list the team
  try { const s = await getDocs(query(collection(fs, "pc_games"), where(`team.${u.uid}`, "in", ["owner", "admin"]))); s.forEach(d => S.team.add(d.id)); } catch (e) {}
  if (!S.owner && !S.perms.length && !S.team.size) { drawNoAccess(); return; }
  S.ready = true; start(); route();
});
function drawNoAccess() {
  const u = S.user || {}, who = (S.me && S.me.username ? "@" + S.me.username + " · " : "") + (u.email || u.phoneNumber || u.uid || "");
  const unverified = u.email && !u.emailVerified;
  $("#ppSide").innerHTML = "";
  $("#ppMain").innerHTML = `<div class="pp-gate"><i class="pp-cn a"></i><i class="pp-cn b"></i><i class="pp-cn c"></i><i class="pp-cn d"></i><h2>${T("NO ACCESS", "ما عندك صلاحية")}</h2>
    <p>${T("Signed in as", "داخل بحساب")}:<br><b class="mono" dir="ltr">${esc(who)}</b></p>
    ${unverified ? `<div class="pp-note r" style="text-align:start">${T("This account's email is not verified, and the database only trusts a verified email. Send the link, open it from your inbox, then come back and press REFRESH.", "إيميل هذا الحساب مو مؤكَّد، وقاعدة البيانات ما تعطي صلاحيات إلا لإيميل مؤكَّد. أرسل رابط التأكيد وافتحه من بريدك، وبعدها ارجع واضغط «تحديث».")}</div>
      <div style="display:flex;gap:10px;justify-content:center;margin:12px 0"><button class="pp-btnw" id="naVerify" type="button">${T("SEND VERIFICATION LINK", "أرسل رابط التأكيد")}</button><button class="pp-btnd" id="naReload" type="button">${T("REFRESH", "تحديث")}</button></div>`
      : `<p>${T("This account is not on the Premium Gems team and has no published games. If you have another account (the studio's owner account), sign in with it.", "هذا الحساب مو من فريق بريميوم جيمز وما عنده ألعاب منشورة. إذا عندك حساب ثاني (حساب المالك) ادخل فيه.")}</p>`}
    <div style="display:flex;gap:10px;justify-content:center"><a class="pp-btnd" href="../">${T("BACK TO STORE", "رجوع للمتجر")}</a><button class="pp-btnw" id="naOut" type="button">${T("SIGN IN WITH ANOTHER ACCOUNT", "ادخل بحساب ثاني")}</button></div>
    <div class="pp-err" id="naErr" style="margin-top:10px"></div>
    <p class="mono" dir="ltr" style="font-size:11px;color:#7d8792;margin-top:14px">uid ${esc(u.uid || "")} · verified ${u.emailVerified ? "yes" : "no"} · ${esc((S.why || []).join(" · "))} · v${PORTAL_VERSION}</p></div>`;
  $("#naOut").onclick = () => signOut(auth);
  const v = $("#naVerify"); if (v) v.onclick = async () => { v.disabled = true; try { await sendEmailVerification(auth.currentUser); $("#naErr").textContent = T("Sent — check your inbox (and spam)", "انرسل — شوف بريدك (والسبام)"); } catch (e) { v.disabled = false; $("#naErr").textContent = errText(e); } };
  const r = $("#naReload"); if (r) r.onclick = async () => { try { await auth.currentUser.reload(); await auth.currentUser.getIdToken(true); } catch (e) {} location.reload(); };
}

/* ---------------- live data ---------------- */
const later = (() => { let t = 0; return () => { clearTimeout(t); t = setTimeout(() => { if (!dirty()) render(); else drawSide(); }, 120); }; })();
function watch(key, q, fn) { unsubs.push(onSnapshot(q, s => { fn(s); S.loaded[key] = true; later(); }, e => { S.loaded[key] = "err:" + (e.code || e.message); later(); })); }
function start() {
  watch("pages", collection(fs, "pc_games"), s => { S.pages = {}; s.forEach(d => S.pages[d.id] = { id: d.id, ...d.data() }); if (!start.v && (can("builds") || S.team.size)) { start.v = true; loadVersions(); } });
  watch("sales", collection(fs, "sales"), s => { S.sales = {}; s.forEach(d => S.sales[d.id] = d.data()); });
  watch("plusCfg", doc(fs, "config", "plus"), s => { const d = s.exists() ? s.data() : {}; S.plusCfg = { monthly: Array.isArray(d.monthly) ? d.monthly : [], catalog: d.catalog || {}, discount: +d.discount || 0 }; });
  watch("review", doc(fs, "config", "pcReview"), s => { S.review = s.exists() ? s.data() : { auto: true }; });
  if (can("players") || can("orders") || can("reports")) {
    watch("users", collection(fs, "users"), s => { S.users = {}; s.forEach(d => S.users[d.id] = d.data()); });
    watch("orders", collectionGroup(fs, "library"), s => { S.orders = s.docs.map(d => ({ ref: d.ref, id: d.id, uid: d.ref.parent.parent.id, ...d.data() })); });
  }
  if (can("orders") || can("reports")) {
    watch("coinOrders", collectionGroup(fs, "coinOrders"), s => { S.coinOrders = s.docs.map(d => ({ ref: d.ref, uid: d.ref.parent.parent.id, ...d.data() })); });
    watch("plusOrders", collectionGroup(fs, "plusOrders"), s => { S.plusOrders = s.docs.map(d => ({ ref: d.ref, uid: d.ref.parent.parent.id, ...d.data() })); });
    watch("gifts", collectionGroup(fs, "gifts"), s => { S.gifts = s.docs.map(d => ({ ref: d.ref, from: d.ref.parent.parent.id, ...d.data() })); });
    watch("refunds", collectionGroup(fs, "refunds"), s => { S.refunds = s.docs.map(d => ({ ref: d.ref, uid: d.ref.parent.parent.id, id: d.id, ...d.data() })); });
  }
  if (can("pricing")) watch("codes", collection(fs, "codes"), s => { S.codes = {}; s.forEach(d => S.codes[d.id] = d.data()); });
  if (isAdmin()) {
    watch("audit", query(collection(fs, "audit"), orderBy("at", "desc"), limit(400)), s => { S.audit = s.docs.map(d => ({ id: d.id, ...d.data() })); });
    watch("staff", collection(fs, "staff"), s => { S.staff = {}; s.forEach(d => S.staff[d.id] = d.data()); });
  }
  fetch("../games.json", { cache: "no-store" }).then(r => r.json()).then(j => { S.manifest = j || { games: {} }; loadLatest(); }).catch(() => {});
}
const uname = uid => { const u = S.users[uid]; return u ? (u.username ? "@" + u.username : u.name || uid) : uid; };
const pendingCounts = () => ({
  pay: S.orders.filter(o => o.status === "pending").length, coins: S.coinOrders.filter(o => o.status === "pending").length,
  plus: S.plusOrders.filter(o => o.status === "pending").length, gifts: S.gifts.filter(o => o.status === "pending").length, refunds: S.refunds.filter(o => o.status === "pending").length });
const reviewCount = () => Object.values(S.versions).flat().filter(v => v.review && v.review.state === "pending").length;

/* ---------------- shell: side, routing, the unsaved bar ---------------- */
const NAV = [["overview", "home", "OVERVIEW", "نظرة عامة", () => true], ["games", "games", "GAMES", "الألعاب", () => gameList().length > 0], ["builds", "builds", "BUILDS", "النسخ", () => can("builds") || S.team.size > 0],
  ["orders", "orders", "PAYMENTS", "المدفوعات", () => can("orders")], ["players", "players", "PLAYERS", "اللاعبين", () => can("players")], ["pricing", "price", "PRICING", "الأسعار والعروض", () => can("pricing")],
  ["reports", "chart", "REPORTS", "التقارير", () => can("reports") || can("orders")], ["team", "team", "TEAM", "الفريق", () => isAdmin()], ["log", "log", "ACTIVITY LOG", "السجل", () => isAdmin()]];
let VIEW = "overview", ARG = "";
function drawSide() {
  if (!S.ready) return; const pc = pendingCounts(), badge = { orders: pc.pay + pc.coins + pc.plus + pc.gifts + pc.refunds, builds: reviewCount() };
  const role = S.owner ? T("OWNER", "المالك") : S.perms.includes("all") ? T("ADMIN", "مدير") : S.perms.length ? T("TEAM", "فريق") : T("DEVELOPER", "مطوّر");
  $("#ppSide").innerHTML = `<div class="pp-sh">${T("NAVIGATION", "التنقل")}</div>` + NAV.filter(n => n[4]()).map(n => `<a class="pp-ni${VIEW === n[0] || (n[0] === "games" && VIEW === "game") || (n[0] === "players" && VIEW === "player") ? " on" : ""}" href="#${n[0]}">${svg(n[1])}<span>${T(n[2], n[3])}</span>${badge[n[0]] ? `<em>${badge[n[0]]}</em>` : ""}</a>`).join("")
    + `<div class="pp-sfoot"><div class="pp-sl"></div><div class="pp-me"><span class="pp-av">${initials(myName().replace("@", ""))}</span><div><b class="ar">${esc(myName())}</b><small>${role} · v${PORTAL_VERSION}</small></div></div>
    <button class="pp-out" id="ppOut" type="button">${svg("out")}${T("SIGN OUT", "خروج")}</button></div>`;
  $("#ppOut").onclick = () => { if (dirty() && !confirm(T("Leave without saving?", "تطلع بدون حفظ؟"))) return; signOut(auth); };
}
function route() {
  if (!S.ready) return; const h = (location.hash || "#overview").slice(1).split("/"); let v = h[0] || "overview"; ARG = decodeURIComponent(h.slice(1).join("/") || "");
  if (!NAV.some(n => n[0] === v && n[4]()) && !["game", "player"].includes(v)) v = "overview";
  if (v !== VIEW || ARG !== EDIT.id) { if (v !== "game") EDIT.id = ""; }
  VIEW = v; render(); scrollTo(0, 0);
}
addEventListener("hashchange", () => { if (dirty() && !(VIEW === "game" && location.hash === "#game/" + encodeURIComponent(EDIT.id))) { if (!confirm(T("You have unsaved changes. Leave them?", "عندك تعديلات ما انحفظت. تتركها؟"))) { history.replaceState(null, "", "#game/" + encodeURIComponent(EDIT.id)); return; } EDIT.id = ""; EDIT.f = null; drawBar(); } route(); });
addEventListener("beforeunload", e => { if (dirty()) { e.preventDefault(); e.returnValue = ""; } });
function render() {
  if (!S.ready) return; drawSide(); const m = $("#ppMain"); document.documentElement.classList.toggle("pp-ar", LANG === "ar");
  const keep = document.activeElement && m.contains(document.activeElement) && document.activeElement.matches("input,textarea,select") ? document.activeElement : null;
  if (keep && VIEW === "game") return;   // never redraw a form while it is being typed into
  try { m.innerHTML = ({ overview: vOverview, games: vGames, game: vGame, builds: vBuilds, orders: vOrders, players: vPlayers, player: vPlayer, pricing: vPricing, reports: vReports, team: vTeam, log: vLog }[VIEW] || vOverview)(); }
  catch (e) { console.error(e); m.innerHTML = head(T("ERROR", "خطأ")) + `<div class="pp-note r">${esc(e.message)}</div>`; }
  wire(m);
}
const loading = k => S.loaded[k] === undefined ? `<div class="pp-empty">${T("LOADING…", "جاري التحميل…")}</div>` : String(S.loaded[k]).startsWith("err:") ? `<div class="pp-note r">${T("Could not read", "ما قدرت أقرأ")}: ${esc(S.loaded[k].slice(4))}</div>` : "";

/* ---------------- language ---------------- */
function langUI() { $$("#ppLang button").forEach(b => b.classList.toggle("on", b.dataset.l === LANG)); $$("[data-t]").forEach(e => { const [en, ar] = e.dataset.t.split("|"); e.textContent = T(en, ar); }); }
$$("#ppLang button").forEach(b => b.onclick = () => { LANG = b.dataset.l; LS.set("pg-lang", LANG); langUI(); if (S.ready) render(); else if (!S.user) drawGate(); });
langUI();
const net = () => { const n = $("#ppNet"); n.classList.toggle("off", !navigator.onLine); n.querySelector("b").textContent = navigator.onLine ? "ONLINE" : "OFFLINE"; };
addEventListener("online", net); addEventListener("offline", net); net();

/* ================= OVERVIEW ================= */
function vOverview() {
  const pc = pendingCounts(), gl = gameList();
  const paid = S.orders.filter(o => o.status === "paid").reduce((a, o) => a + (+o.price || 0), 0) + S.coinOrders.filter(o => o.status === "paid").reduce((a, o) => a + (+o.price || 0), 0) + S.plusOrders.filter(o => o.status === "active").reduce((a, o) => a + (+o.price || 0), 0);
  const k = (href, en, ar, v, sub, amber) => `<a class="pp-kpi${amber ? " a" : ""}" href="#${href}"><small>${T(en, ar)}</small><b>${v}</b>${sub ? `<span>${sub}</span>` : ""}</a>`;
  let kp = k("games", "GAMES", "الألعاب", gl.length, T(`${gl.filter(g => g.status === "published").length} live`, `${gl.filter(g => g.status === "published").length} منشورة`));
  if (can("players") || can("orders") || can("reports")) kp += k(can("players") ? "players" : "reports", "PLAYERS", "اللاعبين", Object.keys(S.users).length, T(`${Object.values(S.users).filter(u => tsMs(u.joined) > Date.now() - 7 * 864e5).length} this week`, `${Object.values(S.users).filter(u => tsMs(u.joined) > Date.now() - 7 * 864e5).length} هالأسبوع`));
  if (can("orders") || can("reports")) kp += k("reports", "CONFIRMED REVENUE", "الإيرادات المؤكدة", usd(paid)) + k("orders", "WAITING FOR YOU", "تنتظرك", pc.pay + pc.coins + pc.plus + pc.gifts + pc.refunds, T("payments, gifts, refunds", "دفع وهدايا واسترجاع"), pc.pay + pc.coins + pc.plus + pc.gifts + pc.refunds > 0);
  if (can("builds") || S.team.size) kp += k("builds", "BUILDS TO REVIEW", "نسخ تنتظر المراجعة", reviewCount(), "", reviewCount() > 0);
  const todo = [];
  if (can("orders")) { if (pc.pay) todo.push(["orders", T(`${pc.pay} game orders waiting for payment`, `${pc.pay} طلب لعبة بانتظار تأكيد الدفع`)]); if (pc.refunds) todo.push(["orders", T(`${pc.refunds} refund requests`, `${pc.refunds} طلب استرجاع`)]);
    if (pc.gifts) todo.push(["orders", T(`${pc.gifts} gifts to confirm`, `${pc.gifts} هدية تنتظر`)]); if (pc.coins) todo.push(["orders", T(`${pc.coins} coin orders`, `${pc.coins} طلب عملات`)]); if (pc.plus) todo.push(["orders", T(`${pc.plus} Premium Plus orders`, `${pc.plus} طلب اشتراك بلس`)]); }
  if (reviewCount()) todo.push(["builds", T(`${reviewCount()} builds waiting for review`, `${reviewCount()} نسخة تنتظر المراجعة`)]);
  const notMoved = gl.filter(g => g.b && !g.page); if (can("store") && notMoved.length) todo.push(["games", T(`${notMoved.length} games still use the built-in page (open and save to move them into the database)`, `${notMoved.length} لعبة لسا صفحتها من الكود (افتحها واحفظها عشان تنتقل لقاعدة البيانات)`)]);
  return head(T("OVERVIEW", "نظرة عامة"), T("PREMIUM GEMS PARTNER PORTAL", "بوابة إدارة بريميوم جيمز")) + `<div class="pp-kpis">${kp}</div>
    <div class="pp-grid pp-g21"><div class="pp-panel"><h3>${T("NEEDS ATTENTION", "يحتاج انتباهك")}</h3>${todo.length ? todo.map(t => `<div class="pp-row"><div><b>${esc(t[1])}</b></div><div class="acts"><a class="pp-btnd sm" href="#${t[0]}">${T("OPEN", "افتح")}</a></div></div>`).join("") : `<div class="pp-empty">${T("All clear ✓", "كل شي تمام ✓")}</div>`}</div>
    <div class="pp-panel"><h3>${T("RECENT ACTIVITY", "آخر النشاط")}${isAdmin() ? `<span class="r"><a class="pp-btnd sm" href="#log">${T("ALL", "الكل")}</a></span>` : ""}</h3>${isAdmin() ? (S.audit.length ? `<div class="pp-log">${S.audit.slice(0, 8).map(logRow).join("")}</div>` : "") || (`<div class="pp-empty">${T("Nothing yet", "ما فيه شي للحين")}</div>`) : `<div class="pp-empty">${T("Your games", "ألعابك")}: ${gl.map(g => esc(g.title)).join("، ")}</div>`}</div></div>`;
}

/* ================= GAMES ================= */
let GQ = "", GF = "";
function vGames() {
  const all = gameList(), list = all.filter(g => (!GF || g.status === GF || (GF === "official" && g.official) || (GF === "engine" && !g.official)) && (!GQ || (g.title + " " + g.id).toLowerCase().includes(GQ.toLowerCase())));
  const chips = [["", "ALL", "الكل"], ["published", "LIVE", "منشورة"], ["hidden", "HIDDEN", "مخفية"], ["draft", "DRAFTS", "مسودات"], ["official", "STUDIO", "ألعاب الاستوديو"], ["engine", "DEVELOPERS", "ألعاب المطورين"]];
  const card = g => { const low = g.eds.filter(e => e.price != null).map(e => +e.price); const p = low.length ? Math.min(...low) : null;
    return `<a class="pp-card" href="#game/${encodeURIComponent(g.id)}"><div class="pp-art${g.cover ? "" : " none"}" ${g.cover ? `style="background-image:url('${esc(g.cover)}')"` : ""}>${g.cover ? "" : `<b>${esc(g.title.slice(0, 2))}</b>`}${stPill(g.status)}<span class="tag2">${g.official ? pill("n", T("STUDIO", "الاستوديو")) : pill("b", T("DEVELOPER", "مطوّر"))}</span></div>
      <div class="pp-cbar"><b>${esc(g.title)}</b><span>${p == null ? "—" : p === 0 && low.some(x => x > 0) ? T("FROM ", "من ") + money(Math.min(...low.filter(x => x > 0))) : money(p)}</span></div>
      <div class="pp-cmeta"><span class="mono">${esc(g.id)}</span><span>·</span><span>${g.eds.length} ${T("editions", "نسخ")}</span><span>·</span><span>${g.page ? T("DATABASE", "قاعدة البيانات") : T("BUILT-IN PAGE", "صفحة من الكود")}</span></div></a>`; };
  return head(T("GAMES", "الألعاب"), T("STORE PAGES · EDITIONS · PRICES", "صفحات المتجر · النسخ · الأسعار"), can("store") ? `<button class="pp-btnw" type="button" data-act="newGame">${svg("plus")}${T("NEW GAME", "لعبة جديدة")}</button>` : "")
    + `<div class="pp-bar"><div class="pp-chips">${chips.map(c => `<button class="pp-chip${GF === c[0] ? " on" : ""}" type="button" data-gf="${c[0]}">${T(c[1], c[2])}</button>`).join("")}</div>
      <label class="pp-search">${svg("search")}<input id="gq" placeholder="${T("SEARCH GAMES…", "ابحث في الألعاب…")}" value="${esc(GQ)}"></label></div>`
    + (loading("pages") || "") + `<div class="pp-cards">${list.map(card).join("")}</div>` + (list.length ? "" : `<div class="pp-empty">${T("No games match", "ما فيه ألعاب تطابق")}</div>`);
}
function newGame() {
  modal(`<h2>${T("NEW STUDIO GAME", "لعبة جديدة للاستوديو")}</h2><p>${T("Its ID can't change later: lower-case letters, numbers and -.", "معرّفها ما يتغيّر بعدين: حروف إنجليزية صغيرة وأرقام و -.")}</p>
    <div class="pp-form"><label class="pp-fld"><span>ID</span><input id="ngId" class="ltr" maxlength="40" placeholder="my-new-game"></label><label class="pp-fld"><span>${T("NAME", "الاسم")}</span><input id="ngT" maxlength="60"></label></div>
    <div class="pp-err" id="ngErr"></div><div class="acts"><button class="pp-btnd" data-close type="button">${T("CANCEL", "إلغاء")}</button><button class="pp-btnw" id="ngOk" type="button">${T("CREATE DRAFT", "أنشئ مسودة")}</button></div>`,
    m => m.querySelector("#ngOk").onclick = async () => { const id = m.querySelector("#ngId").value.trim().toLowerCase(), t = m.querySelector("#ngT").value.trim(), er = m.querySelector("#ngErr");
      if (!/^[a-z0-9][a-z0-9-]{2,39}$/.test(id)) { er.textContent = T("3-40 characters: a-z, 0-9 and -", "من 3 إلى 40: a-z و 0-9 و -"); return; }
      if (S.pages[id] || builtinOf(id)) { er.textContent = T("This ID is taken", "هذا المعرّف مأخوذ"); return; } if (t.length < 2) { er.textContent = T("Write its name", "اكتب اسمها"); return; }
      try { await setDoc(doc(fs, "pc_games", id), { official: true, owner: S.user.uid, team: { [S.user.uid]: "owner" }, status: "draft", title: t, titleEn: t, sub: "", tagline: "", about: "", features: "", tags: "", lang: "ar",
          editions: [{ id: "std", name: t, price: 0, d: "" }], prices: { std: 0 }, req: { min: {}, rec: {} }, cover: "", shots: [], createdAt: serverTimestamp(), updatedAt: serverTimestamp(), updatedBy: S.user.uid });
        log("game.create", id, t); closeModal(); location.hash = "#game/" + id; } catch (e) { er.textContent = errText(e); } });
}

/* ---- the game editor: its page, editions and prices, requirements, pictures, visibility; a live preview of how the store shows it ---- */
const EDIT = { id: "", f: null, base: "", tab: "details" };
const dirty = () => !!(EDIT.f && JSON.stringify(EDIT.f) !== EDIT.base);
const REQK = [["os", "OS", "النظام"], ["cpu", "PROCESSOR", "المعالج"], ["ram", "MEMORY", "الذاكرة"], ["gpu", "GRAPHICS", "كرت الشاشة"], ["disk", "STORAGE", "المساحة"]];
function formOf(g) {
  const src = g.page ? clone(g.page) : gameToPage(g.b, BREQ[g.id], BPICS[g.id]);
  const f = { title: src.title || "", titleEn: src.titleEn || "", sub: src.sub || "", tagline: src.tagline || "", about: Array.isArray(src.about) ? src.about.join("\n") : src.about || "",
    features: Array.isArray(src.features) ? src.features.join("\n") : src.features || "", tags: Array.isArray(src.tags) ? src.tags.join("، ") : src.tags || "", genre: src.genre || "", lang: src.lang || "ar",
    editions: (src.editions || []).map(e => ({ id: String(e.id || ""), name: String(e.name || ""), price: src.prices && e.id in src.prices ? src.prices[e.id] : e.price == null ? null : +e.price, d: String(e.d || ""), gold: !!e.gold, studio: !!e.studio })),
    req: { min: Object.assign({ os: "", cpu: "", ram: "", gpu: "", disk: "" }, (src.req || {}).min || {}), rec: Object.assign({ os: "", cpu: "", ram: "", gpu: "", disk: "" }, (src.req || {}).rec || {}) },
    cover: src.cover || "", shots: Array.isArray(src.shots) ? src.shots.slice() : [], status: src.status || "draft" };
  return f;
}
function vGame() {
  const g = gameById(ARG); if (!g) return head(T("GAME", "لعبة")) + (loading("pages") || `<div class="pp-note r">${T("No such game, or not yours", "اللعبة مو موجودة أو مو لك")}</div>`);
  const editable = can("store") || g.mine;
  if (EDIT.id !== g.id || !EDIT.f) { EDIT.id = g.id; EDIT.f = formOf(g); EDIT.base = JSON.stringify(EDIT.f); EDIT.tab = EDIT.tab || "details"; EDIT.saved = !!g.page; }
  const f = EDIT.f, tabs = [["details", "DETAILS", "المعلومات"], ["editions", "EDITIONS & PRICES", "النسخ والأسعار"], ["req", "REQUIREMENTS", "المتطلبات"], ["media", "MEDIA", "الصور"], ["visibility", "VISIBILITY", "الظهور"]];
  const fld = (k, en, ar, opt = {}) => `<label class="pp-fld${opt.w ? " w" : ""}"><span>${en}<em>${ar}</em></span>${opt.area ? `<textarea data-k="${k}" ${editable ? "" : "disabled"} dir="${opt.ltr ? "ltr" : "auto"}" rows="${opt.rows || 5}">${esc(get(f, k))}</textarea>` : `<input data-k="${k}" value="${esc(get(f, k))}" ${editable ? "" : "disabled"} ${opt.ltr ? 'class="ltr"' : 'dir="auto"'} maxlength="${opt.max || 200}">`}</label>`;
  let body = "";
  if (EDIT.tab === "details") body = `<div class="pp-form">${fld("title", "NAME", "الاسم بالعربي")}${fld("titleEn", "NAME (ENGLISH)", "الاسم بالإنجليزي", { ltr: true })}${fld("sub", "SUBTITLE", "سطر تحت الاسم", { w: true })}${fld("tagline", "TAGLINE", "الجملة الدعائية", { w: true, max: 300 })}
      ${fld("about", "ABOUT", "عن اللعبة: كل فقرة في سطر", { w: true, area: true, rows: 7 })}${fld("features", "FEATURES", "المميزات: كل ميزة في سطر", { w: true, area: true, rows: 6 })}${fld("tags", "TAGS", "التصنيفات مفصولة بفاصلة")}
      <label class="pp-fld"><span>LANGUAGE<em>لغة اللعبة</em></span><select data-k="lang" ${editable ? "" : "disabled"}><option value="ar"${f.lang !== "en" ? " selected" : ""}>العربية</option><option value="en"${f.lang === "en" ? " selected" : ""}>English</option></select></label></div>`;
  else if (EDIT.tab === "editions") {
    const savedIds = new Set(((g.page && g.page.editions) || (g.b && g.b.editions) || []).map(e => e.id));
    body = `<div class="pp-note b">${T("A price empty = not sold (the studio gives it). Players who own an edition keep it; its ID can't change once saved.", "السعر فاضي = ما ينباع (الاستوديو يعطيها). اللي عندهم نسخة تبقى لهم، ومعرّف النسخة ما يتغيّر بعد ما تنحفظ.")}</div>
      <div class="pp-eds">${f.editions.map((e, i) => `<div class="pp-ed"><label class="pp-fld"><span>ID</span><input class="ltr" data-k="editions.${i}.id" value="${esc(e.id)}" maxlength="12" ${editable && !savedIds.has(e.id) ? "" : "disabled"}></label>
        <label class="pp-fld"><span>${T("NAME", "الاسم")}</span><input dir="auto" data-k="editions.${i}.name" value="${esc(e.name)}" maxlength="60" ${editable ? "" : "disabled"}></label>
        <label class="pp-fld"><span>${T("PRICE $", "السعر $")}</span><input class="ltr" type="number" min="0" step="0.01" data-k="editions.${i}.price" data-num value="${e.price == null ? "" : e.price}" ${editable ? "" : "disabled"}></label>
        <label class="pp-fld"><span>${T("DESCRIPTION", "الوصف")}</span><input dir="auto" data-k="editions.${i}.d" value="${esc(e.d)}" maxlength="120" ${editable ? "" : "disabled"}></label>
        <button class="pp-tg${e.gold ? " on" : ""}" type="button" data-tog="editions.${i}.gold" ${editable ? "" : "disabled"}><i></i>GOLD</button>
        <button class="pp-btnr sm" type="button" data-rmed="${i}" ${editable && f.editions.length > 1 ? "" : "disabled"} title="${T("Remove", "حذف")}">${svg("x")}</button></div>`).join("")}</div>
      ${editable && f.editions.length < 10 ? `<button class="pp-btnd" type="button" data-act="addEd" style="margin-top:12px">${svg("plus")}${T("ADD EDITION", "أضف نسخة")}</button>` : ""}`;
  }
  else if (EDIT.tab === "req") body = `<div class="pp-grid pp-g2">${["min", "rec"].map(w => `<div class="pp-panel"><h3>${w === "min" ? T("MINIMUM", "الأدنى") : T("RECOMMENDED", "المنصوح فيه")}</h3><div class="pp-form" style="grid-template-columns:1fr">${REQK.map(r => fld(`req.${w}.${r[0]}`, r[1], r[2], { max: 120 })).join("")}</div></div>`).join("")}</div>`;
  else if (EDIT.tab === "media") body = `<div class="pp-note b">${T("Links to pictures (https://… or a path in the store like img/covers/x.jpg). The cover shows on the store's card; the shots on the game's page.", "روابط الصور (https://… أو مسار داخل المتجر مثل img/covers/x.jpg). الغلاف يطلع على بطاقة المتجر، والصور في صفحة اللعبة.")}</div>
      <div class="pp-form">${fld("cover", "COVER", "الغلاف", { w: true, ltr: true, max: 400 })}</div><div class="pp-sub" style="margin:18px 0 10px;color:#a7b1bb;font-size:13px;letter-spacing:.07em">${T("SCREENSHOTS", "صور من اللعبة")} (${f.shots.length}/12)</div>
      <div class="pp-shots">${f.shots.map((u, i) => `<div class="pp-shot" style="background-image:url('${esc(picUrl(u))}')">${editable ? `<button class="pp-btnr sm" type="button" data-rmshot="${i}">${svg("x")}</button>` : ""}</div>`).join("")}</div>
      ${editable && f.shots.length < 12 ? `<div style="display:flex;gap:10px;margin-top:12px"><input class="pp-in ltr" id="shotU" placeholder="https://…/shot.jpg" maxlength="400"><button class="pp-btnd" type="button" data-act="addShot">${svg("plus")}${T("ADD", "أضف")}</button></div>` : ""}`;
  else if (EDIT.tab === "visibility") body = `<div class="pp-panel">${[["published", "LIVE", "منشورة: تطلع في المتجر وتنباع"], ["hidden", "HIDDEN", "مخفية: ما تطلع في المتجر، واللي عندهم إياها تبقى في مكتباتهم"], ["draft", "DRAFT", "مسودة: ما تطلع لأحد"]].map(s => `<div class="pp-row"><div><b>${T(s[1], s[2].split(":")[0])}</b><small>${esc(s[2])}</small></div><div class="acts"><button class="pp-tg${f.status === s[0] ? " on" : ""}" type="button" data-status="${s[0]}" ${editable ? "" : "disabled"}><i></i>${f.status === s[0] ? T("ON", "مختار") : T("OFF", "—")}</button></div></div>`).join("")}</div>
      ${g.official && !g.page ? `<div class="pp-note" style="margin-top:16px">${T("This game still shows from the built-in copy (games-data.js). Saving moves its page into the database; from then on what you save here shows in the store at once.", "هذي اللعبة لسا تطلع من النسخة اللي في الكود (games-data.js). الحفظ ينقل صفحتها لقاعدة البيانات، وبعدها أي شي تحفظه هنا يطلع في المتجر على طول.")}</div>` : ""}
      ${g.official && !S.manifest.games[g.id] ? `<div class="pp-note b" style="margin-top:10px">${T("No build source for this game yet: the app can't install it until its build workflow and games.json entry exist.", "ما لها مصدر نسخ للحين: التطبيق ما يقدر يثبّتها لين يصير لها بناء ومدخل في games.json.")}</div>` : ""}`;
  return `<div class="pp-crumb"><a href="#games">${T("GAMES", "الألعاب")}</a><span>/</span><span class="mono">${esc(g.id)}</span></div>`
    + head(g.title, g.official ? T("STUDIO GAME", "لعبة الاستوديو") : T("DEVELOPER GAME", "لعبة مطوّر"), `${stPill(f.status)}${g.page ? pill("g", T("DATABASE", "قاعدة البيانات")) : pill("a", T("BUILT-IN", "من الكود"))}<a class="pp-btnd sm" href="../#${encodeURIComponent(g.id)}" target="_blank" rel="noopener">${svg("ext")}${T("STORE PAGE", "صفحة المتجر")}</a>`)
    + (editable ? "" : `<div class="pp-note">${T("You can see this game but not change it.", "تقدر تشوف هذي اللعبة لكن ما تقدر تعدّلها.")}</div>`)
    + `<div class="pp-edit"><div><div class="pp-tabs">${tabs.map(t => `<button type="button" data-tab="${t[0]}" class="${EDIT.tab === t[0] ? "on" : ""}">${T(t[1], t[2])}</button>`).join("")}</div>${body}<div class="pp-err" id="edErr" style="margin-top:12px"></div></div>
      <div class="pp-prev" id="edPrev">${preview(g)}</div></div>`;
}
const get = (o, k) => k.split(".").reduce((a, p) => a == null ? a : a[p], o) ?? "";
const put = (o, k, v) => { const p = k.split("."); let a = o; for (let i = 0; i < p.length - 1; i++) a = a[p[i]]; a[p[p.length - 1]] = v; };
function preview(g) {
  const f = EDIT.f, lines = t => String(t || "").split(/\n+/).map(s => s.trim()).filter(Boolean), tags = String(f.tags || "").split(/[,،]/).map(s => s.trim()).filter(Boolean), cov = picUrl(f.cover || (BPICS[g.id] || [])[0]);
  const sold = f.editions.filter(e => e.price != null && e.price !== "").map(e => +e.price), paid = sold.filter(x => x > 0), low = paid.length ? Math.min(...paid) : sold.length ? 0 : null;
  return `<div class="pp-card"><div class="pp-art${cov ? "" : " none"}" ${cov ? `style="background-image:url('${esc(cov)}')"` : ""}>${cov ? "" : `<b>${esc((f.titleEn || f.title).slice(0, 2))}</b>`}${pill("g", "AVAILABLE")}</div><div class="pp-cbar"><b>${esc((f.titleEn || f.title || "").toUpperCase())}</b><span>${low == null ? "—" : (paid.length && sold.length > paid.length ? T("FROM ", "من ") : "") + money(low)}</span></div></div>
    <div class="pp-pv"><div class="pic" ${cov ? `style="background-image:url('${esc(cov)}')"` : ""}></div><div class="bd"><h2>${esc(f.titleEn || f.title)}</h2><div class="sub">${esc(f.sub)}</div>${f.tagline ? `<p><b>${esc(f.tagline)}</b></p>` : ""}
      ${lines(f.about).slice(0, 3).map(p => `<p>${esc(p)}</p>`).join("")}${lines(f.features).length ? `<ul>${lines(f.features).slice(0, 6).map(x => `<li>${esc(x)}</li>`).join("")}</ul>` : ""}
      ${tags.length ? `<div class="tags">${tags.map(t => `<span>${esc(t)}</span>`).join("")}</div>` : ""}
      <div class="eds">${f.editions.map(e => `<div class="ed${e.gold ? " gold" : ""}"><span>${esc(e.name || e.id)}</span><b>${e.price == null || e.price === "" ? T("STUDIO ONLY", "من الاستوديو") : money(+e.price)}</b></div>`).join("")}</div></div></div>`;
}
function edChanged() { const p = $("#edPrev"), g = gameById(EDIT.id); if (p && g) p.innerHTML = preview(g); drawBar(); }
function drawBar() {
  const b = $("#ppBar"); if (!dirty()) { b.hidden = true; b.innerHTML = ""; return; }
  b.hidden = false; b.innerHTML = `<span>${T("You have unsaved changes on", "عندك تعديلات ما انحفظت على")} <b>${esc(gameTitle(EDIT.id))}</b></span><div class="r"><button class="pp-btnd" type="button" id="barUndo">${T("DISCARD", "تراجع")}</button><button class="pp-btnw" type="button" id="barSave">${T("SAVE & PUBLISH", "احفظ وانشر")}</button></div>`;
  $("#barUndo").onclick = () => { EDIT.f = JSON.parse(EDIT.base); drawBar(); render(); };
  $("#barSave").onclick = () => saveGame();
}
function validate(f) {
  const ids = new Set();
  if (!f.title.trim() && !f.titleEn.trim()) return [T("Write the game's name", "اكتب اسم اللعبة"), "details"];
  if (!f.editions.length) return [T("A game needs at least one edition", "اللعبة تحتاج نسخة وحدة على الأقل"), "editions"];
  for (const e of f.editions) {
    if (!/^[a-z0-9]{2,12}$/.test(e.id)) return [T(`Edition ID "${e.id}": 2-12 of a-z and 0-9`, `معرّف النسخة "${e.id}": من 2 إلى 12 من a-z و 0-9`), "editions"];
    if (ids.has(e.id)) return [T(`Two editions are "${e.id}"`, `فيه نسختين بنفس المعرّف "${e.id}"`), "editions"]; ids.add(e.id);
    if (!e.name.trim()) return [T("Every edition needs a name", "كل نسخة تحتاج اسم"), "editions"];
    if (e.price !== null && e.price !== "" && !(+e.price >= 0 && +e.price <= 999999.99)) return [T("Prices from 0 to 999,999.99", "الأسعار من 0 إلى 999,999.99"), "editions"]; }
  for (const u of [f.cover, ...f.shots]) if (u && !/^(https:\/\/|img\/|\.\.\/img\/)/.test(u)) return [T("Picture links start with https:// or img/", "روابط الصور تبدأ بـ https:// أو img/"), "media"];
  return null;
}
async function saveGame() {
  const g = gameById(EDIT.id), f = EDIT.f; if (!g) return; const bad = validate(f), er = $("#edErr");
  if (bad) { EDIT.tab = bad[1]; render(); const e2 = $("#edErr"); if (e2) e2.textContent = bad[0]; toast(bad[0]); return; }
  const eds = f.editions.map(e => ({ id: e.id, name: e.name.trim(), price: e.price === null || e.price === "" ? null : Math.round(+e.price * 100) / 100, d: e.d.trim(), ...(e.gold ? { gold: true } : {}), ...(e.studio ? { studio: true } : {}) }));
  const data = { title: f.title.trim(), titleEn: f.titleEn.trim(), sub: f.sub.trim(), tagline: f.tagline.trim(), about: f.about.trim(), features: f.features.trim(), tags: f.tags.trim(), lang: f.lang,
    editions: eds, prices: Object.fromEntries(eds.filter(e => e.price != null).map(e => [e.id, e.price])), req: f.req, cover: f.cover.trim(), shots: f.shots, status: f.status, updatedAt: serverTimestamp(), updatedBy: S.user.uid };
  const before = g.page ? formOf(g) : null, changed = before ? Object.keys(data).filter(k => k in before && JSON.stringify(before[k]) !== JSON.stringify(f[k])) : ["moved into the database"];
  const btn = $("#barSave"); if (btn) btn.disabled = true;
  try {
    if (g.page) await setDoc(doc(fs, "pc_games", g.id), data, { merge: true });
    else await setDoc(doc(fs, "pc_games", g.id), { ...data, official: true, owner: S.user.uid, team: { [S.user.uid]: "owner" }, createdAt: serverTimestamp() });
    const pr = eds.map(e => `${e.id}=${e.price == null ? "—" : e.price}`).join(" ");
    log(g.page ? "game.save" : "game.move", g.id, changed.join(", ") + " · " + pr);
    EDIT.base = JSON.stringify(EDIT.f); drawBar(); toast(T("Saved — the store shows it now ✓", "انحفظ — يطلع في المتجر الحين ✓")); render();
  } catch (e) { if (btn) btn.disabled = false; if (er) er.textContent = errText(e); toast(errText(e)); }
}

/* ================= BUILDS ================= */
async function loadLatest() {
  for (const [id, m] of Object.entries(S.manifest.games || {})) {
    try { if (m.type === "pge" && m.dist) { const [v, l] = await Promise.all([fetch(m.dist + "version.json?t=" + Date.now()).then(r => r.json()), fetch(m.dist + "versions.json?t=" + Date.now()).then(r => r.ok ? r.json() : null).catch(() => null)]);
        S.latest[id] = { version: v.version, size: v.size, date: v.date, list: l && Array.isArray(l.versions) ? l.versions : [] }; }
      else if (m.type === "bf-launcher" && m.parts) { const p = await fetch(m.parts + "?t=" + Date.now()).then(r => r.json()); S.latest[id] = { version: p.version, size: p.size, list: [] }; } } catch (e) { S.latest[id] = { error: true, list: [] }; }
  }
  later();
}
async function loadVersions() {
  for (const g of gameList().filter(x => x.page && !x.official)) { try { const s = await getDocs(collection(fs, "pc_games", g.id, "versions")); S.versions[g.id] = s.docs.map(d => ({ id: d.id, ref: d.ref, ...d.data() })).sort((a, b) => b.id.localeCompare(a.id)); } catch (e) { S.versions[g.id] = []; } }
  S.loaded.versions = true; later();
}
function vBuilds() {
  if (!S.loaded.versions && !vBuilds.busy) { vBuilds.busy = true; loadVersions().finally(() => vBuilds.busy = false); }
  const gl = gameList().filter(g => g.official ? can("builds") || can("store") : true), pend = [];
  for (const g of gl) for (const v of S.versions[g.id] || []) if (v.review && v.review.state === "pending") pend.push([g, v]);
  const offi = gl.filter(g => g.official), eng = gl.filter(g => !g.official);
  const vrow = (g, v) => `<tr><td class="mono"><b>${esc(v.id)}</b></td><td class="mono">${v.size ? (v.size / 1048576).toFixed(1) + " MB" : "—"}</td><td class="mono">${fdate(v.at)}</td><td class="ar">${esc(String(v.notes || "").split("\n")[0].slice(0, 90))}</td>
    <td>${v.review ? stPill(v.review.state) : "—"}${g.page && g.page.latest === v.id ? " " + pill("g", T("LIVE", "الحالية")) : ""}</td><td><div class="acts">${can("builds") && v.review && v.review.state === "pending" ? `<button class="pp-btng sm" type="button" data-vok="${esc(g.id)}|${esc(v.id)}">${T("APPROVE", "اقبل")}</button><button class="pp-btnr sm" type="button" data-vno="${esc(g.id)}|${esc(v.id)}">${T("REJECT", "ارفض")}</button>` : ""}</div></td></tr>`;
  return head(T("BUILDS", "النسخ"), T("RELEASES · REVIEW", "الإصدارات · المراجعة"), can("builds") ? `<span class="mu" style="font-size:12.5px">${T("AUTOMATIC REVIEW", "المراجعة التلقائية")}</span><button class="pp-tg${S.review.auto !== false ? " on" : ""}" type="button" data-act="autoReview"><i></i>${S.review.auto !== false ? T("ON", "شغّالة") : T("OFF", "طافية")}</button>` : "")
    + (pend.length ? `<div class="pp-panel" style="margin-bottom:22px"><h3>${T("WAITING FOR REVIEW", "تنتظر المراجعة")} <i>// ${pend.length}</i></h3><div class="pp-tbl"><table><thead><tr><th>${T("GAME", "اللعبة")}</th><th>VERSION</th><th>SIZE</th><th>${T("NOTES", "الملاحظات")}</th><th></th></tr></thead><tbody>${pend.map(([g, v]) => `<tr><td class="ar"><b>${esc(g.title)}</b></td><td class="mono">${esc(v.id)}</td><td class="mono">${v.size ? (v.size / 1048576).toFixed(1) + " MB" : "—"}</td><td class="ar">${esc(String(v.notes || "").slice(0, 120))}</td><td><div class="acts">${can("builds") ? `<button class="pp-btng sm" type="button" data-vok="${esc(g.id)}|${esc(v.id)}">${T("APPROVE", "اقبل")}</button><button class="pp-btnr sm" type="button" data-vno="${esc(g.id)}|${esc(v.id)}">${T("REJECT", "ارفض")}</button>` : ""}</div></td></tr>`).join("")}</tbody></table></div></div>` : "")
    + (offi.length ? `<div class="pp-panel" style="margin-bottom:22px"><h3>${T("STUDIO GAMES", "ألعاب الاستوديو")} <i>// ${T("BUILT BY OUR WORKFLOWS", "تنبني من الـ workflows")}</i></h3>${offi.map(g => { const m = S.manifest.games[g.id], L = S.latest[g.id];
        return `<div class="pp-row"><div><b>${esc(g.title)}</b><small class="mono">${m ? esc(m.type) : T("no build source yet", "ما لها مصدر نسخ")}${L && L.size ? " · " + (L.size / 1048576).toFixed(1) + " MB" : ""}${L && L.date ? " · " + esc(L.date) : ""}</small>${L && L.list && L.list.length ? `<small class="mono">${T("Earlier", "قبلها")}: ${L.list.slice(1, 6).map(x => esc(x.version)).join(" · ")}</small>` : ""}</div>
          <div class="acts">${L && L.version ? pill("g", "LIVE " + L.version) : L && L.error ? pill("r", T("UNREACHABLE", "ما وصلته")) : m ? pill("n", "…") : pill("n", "—")}${m && m.dist ? `<a class="pp-btnd sm" href="${esc(m.dist)}versions.json" target="_blank" rel="noopener">${svg("ext")}${T("HISTORY", "السجل")}</a>` : ""}</div></div>`; }).join("")}</div>` : "")
    + (eng.length ? eng.map(g => `<div class="pp-panel" style="margin-bottom:18px"><h3>${esc(g.title)} <i>// ${T("FROM PREMIUM ENGINE", "من Premium Engine")}</i><span class="r">${g.page && g.page.latest ? pill("g", "LIVE " + g.page.latest) : ""}</span></h3>${S.versions[g.id] ? (S.versions[g.id].length ? `<div class="pp-tbl"><table><thead><tr><th>VERSION</th><th>SIZE</th><th>${T("DATE", "التاريخ")}</th><th>${T("NOTES", "الملاحظات")}</th><th>${T("REVIEW", "المراجعة")}</th><th></th></tr></thead><tbody>${S.versions[g.id].map(v => vrow(g, v)).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No builds yet", "ما فيه نسخ للحين")}</div>`) : `<div class="pp-empty">${T("LOADING…", "جاري التحميل…")}</div>`}</div>`).join("") : "")
    + `<div class="pp-note b">${T("Engine games: a build published from Premium Engine waits here (or is approved at once while automatic review is on); approved builds reach the store and the app within 15 minutes.", "ألعاب المحرك: النسخة اللي تنشر من Premium Engine تنتظر هنا (أو تنقبل على طول إذا المراجعة التلقائية شغّالة)، والمقبولة توصل المتجر والتطبيق خلال 15 دقيقة.")}</div>`;
}
async function review(gid, vid, ok) {
  const v = (S.versions[gid] || []).find(x => x.id === vid); if (!v) return;
  await updateDoc(v.ref, { review: { ...(v.review || {}), state: ok ? "approved" : "rejected", by: S.user.uid, at: serverTimestamp() } });
  if (ok) { const pg = S.pages[gid]; if (pg && (!pg.latest || pg.latest < vid)) { try { await updateDoc(doc(fs, "pc_games", gid), { latest: vid }); } catch (e) {} } }
  log(ok ? "build.approve" : "build.reject", gid + " " + vid); S.loaded.versions = false; toast(ok ? T("Approved ✓", "انقبلت ✓") : T("Rejected", "انرفضت"));
}

/* ================= PAYMENTS ================= */
let OF = "pending";
function vOrders() {
  const pc = pendingCounts(), items = [["pending", T("GAME ORDERS", "طلبات الألعاب"), pc.pay], ["refunds", T("REFUNDS", "الاسترجاع"), pc.refunds], ["gifts", T("GIFTS", "الهدايا"), pc.gifts], ["coins", "PG COINS", pc.coins], ["plus", "PREMIUM PLUS", pc.plus], ["all", T("ALL ORDERS", "كل الطلبات"), 0]];
  const who = uid => `<div class="pp-who"><span class="pp-av">${initials(uname(uid).replace("@", ""))}</span><div><b>${esc(uname(uid))}</b><small>${esc((S.users[uid] || {}).pid || "")}</small></div></div>`;
  let body = "";
  if (OF === "pending") { const l = S.orders.filter(o => o.status === "pending").sort((a, b) => tsMs(a.at) - tsMs(b.at));
    body = l.length ? `<div class="pp-tbl"><table><thead><tr><th>${T("PLAYER", "اللاعب")}</th><th>${T("GAME", "اللعبة")}</th><th>${T("PRICE", "السعر")}</th><th>${T("DATE", "التاريخ")}</th><th></th></tr></thead><tbody>${l.map((o, i) => `<tr><td>${who(o.uid)}</td><td class="ar">${esc(gameTitle(o.game))} · ${esc(edName(o.game, o.edition))}${o.code ? ` <span class="pp-pill n">${esc(o.code)}</span>` : o.sale ? ` ${pill("a", "SALE")}` : o.plus ? ` ${pill("b", "PLUS")}` : ""}</td><td class="mono">${money(o.price)}</td><td class="mono">${ftime(o.at)}</td>
      <td><div class="acts"><button class="pp-btng sm" type="button" data-opay="${i}">${T("CONFIRM PAYMENT", "تأكيد الدفع")}</button><button class="pp-btnd sm" type="button" data-ogrant="${i}">${T("GIVE FREE", "منح مجاني")}</button><button class="pp-btnr sm" type="button" data-orej="${i}">${T("REJECT", "رفض")}</button></div></td></tr>`).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No orders waiting ✓", "ما فيه طلبات تنتظر ✓")}</div>`;
    vOrders.l = l; }
  else if (OF === "refunds") { const l = S.refunds.filter(r => r.status === "pending"); vOrders.l = l;
    body = l.length ? `<div class="pp-tbl"><table><thead><tr><th>${T("PLAYER", "اللاعب")}</th><th>${T("GAME", "اللعبة")}</th><th>${T("PAID", "دفع")}</th><th>${T("PLAYED", "لعب")}</th><th></th></tr></thead><tbody>${l.map((r, i) => `<tr><td>${who(r.uid)}</td><td class="ar">${esc(gameTitle(r.game))} · ${esc(edName(r.game, r.edition))}</td><td class="mono">${money(r.price)}</td><td class="mono">${r.minutes || 0} min</td><td><div class="acts"><button class="pp-btng sm" type="button" data-rfok="${i}">${T("REFUND", "وافق وارجع")}</button><button class="pp-btnr sm" type="button" data-rfno="${i}">${T("DECLINE", "ارفض")}</button></div></td></tr>`).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No refund requests ✓", "ما فيه طلبات استرجاع ✓")}</div>`; }
  else if (OF === "gifts") { const l = S.gifts.filter(x => x.status === "pending"); vOrders.l = l;
    body = l.length ? `<div class="pp-tbl"><table><thead><tr><th>${T("FROM", "من")}</th><th>${T("TO", "إلى")}</th><th>${T("GAME", "اللعبة")}</th><th>${T("PRICE", "السعر")}</th><th></th></tr></thead><tbody>${l.map((x, i) => `<tr><td>${who(x.from)}</td><td class="ar">@${esc(x.toName)}</td><td class="ar">${esc(gameTitle(x.game))} · ${esc(edName(x.game, x.edition))}</td><td class="mono">${money(x.price)}</td><td><div class="acts"><button class="pp-btng sm" type="button" data-gfok="${i}">${T("CONFIRM & SEND", "تأكيد وإرسال")}</button><button class="pp-btnr sm" type="button" data-gfno="${i}">${T("REJECT", "رفض")}</button></div></td></tr>`).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No gifts waiting ✓", "ما فيه هدايا تنتظر ✓")}</div>`; }
  else if (OF === "coins") { const l = S.coinOrders.filter(x => x.status === "pending"); vOrders.l = l;
    body = (isAdmin() ? "" : `<div class="pp-note">${T("Adding coins to a balance needs a full admin.", "إضافة العملات للرصيد تحتاج مدير كامل الصلاحيات.")}</div>`) + (l.length ? `<div class="pp-tbl"><table><thead><tr><th>${T("PLAYER", "اللاعب")}</th><th>PG COIN</th><th>${T("PRICE", "السعر")}</th><th>${T("DATE", "التاريخ")}</th><th></th></tr></thead><tbody>${l.map((x, i) => `<tr><td>${who(x.uid)}</td><td class="mono">${coins(x.coins)}</td><td class="mono">${money(x.price)}</td><td class="mono">${ftime(x.at)}</td><td><div class="acts"><button class="pp-btng sm" type="button" data-cok="${i}" ${isAdmin() ? "" : "disabled"}>${T("CONFIRM & ADD", "تأكيد وإضافة")}</button><button class="pp-btnr sm" type="button" data-cno="${i}">${T("REJECT", "رفض")}</button></div></td></tr>`).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No coin orders ✓", "ما فيه طلبات عملات ✓")}</div>`); }
  else if (OF === "plus") { const l = S.plusOrders.filter(x => x.status === "pending"); vOrders.l = l;
    body = l.length ? `<div class="pp-tbl"><table><thead><tr><th>${T("PLAYER", "اللاعب")}</th><th>${T("PLAN", "الخطة")}</th><th>${T("MONTHS", "الشهور")}</th><th>${T("PRICE", "السعر")}</th><th></th></tr></thead><tbody>${l.map((x, i) => `<tr><td>${who(x.uid)}</td><td>${esc(String(x.tier).toUpperCase())}</td><td class="mono">${x.months}</td><td class="mono">${money(x.price)}</td><td><div class="acts"><button class="pp-btng sm" type="button" data-pok="${i}">${T("CONFIRM & TURN ON", "تأكيد وتفعيل")}</button><button class="pp-btnr sm" type="button" data-pno="${i}">${T("REJECT", "رفض")}</button></div></td></tr>`).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No subscription orders ✓", "ما فيه طلبات اشتراك ✓")}</div>`; }
  else { const l = S.orders.slice().sort((a, b) => tsMs(b.at) - tsMs(a.at)).slice(0, 300);
    body = `<div class="pp-tbl"><table><thead><tr><th>${T("PLAYER", "اللاعب")}</th><th>${T("GAME", "اللعبة")}</th><th>${T("PRICE", "السعر")}</th><th>${T("STATUS", "الحالة")}</th><th>${T("DATE", "التاريخ")}</th></tr></thead><tbody>${l.map(o => `<tr class="link" data-goplayer="${esc(o.uid)}"><td>${who(o.uid)}</td><td class="ar">${esc(gameTitle(o.game))} · ${esc(edName(o.game, o.edition))}</td><td class="mono">${money(o.price)}</td><td>${stPill(o.status)}</td><td class="mono">${ftime(o.at)}</td></tr>`).join("")}</tbody></table></div>`; }
  return head(T("PAYMENTS", "المدفوعات"), T("ORDERS · REFUNDS · GIFTS · COINS · SUBSCRIPTIONS", "الطلبات · الاسترجاع · الهدايا · العملات · الاشتراكات"))
    + `<div class="pp-note b">${T("Online payment isn't on yet: players order, then you confirm the payment here and the game (or coins, or subscription) is theirs at once.", "الدفع الإلكتروني ما تفعّل للحين: اللاعب يطلب، وأنت تأكد الدفع هنا وتصير له اللعبة (أو العملات أو الاشتراك) على طول.")}</div>`
    + `<div class="pp-bar"><div class="pp-chips">${items.map(x => `<button class="pp-chip${OF === x[0] ? " on" : ""}" type="button" data-of="${x[0]}">${esc(x[1])}${x[2] ? ` · ${x[2]}` : ""}</button>`).join("")}</div></div>` + (loading("orders") || body);
}

/* ================= PLAYERS ================= */
let PQ = "";
function vPlayers() {
  const q = PQ.trim().toLowerCase(), qd = q.replace(/[\s#]/g, ""), by = {}; S.orders.forEach(o => (by[o.uid] = by[o.uid] || []).push(o));
  const list = Object.entries(S.users).map(([id, u]) => ({ id, ...u, n: (by[id] || []).filter(o => o.status !== "pending").length })).filter(p => !q || ((p.name || "") + " " + (p.email || "") + " @" + (p.username || "")).toLowerCase().includes(q) || (qd && String(p.pid || "").includes(qd)))
    .sort((a, b) => tsMs(b.joined) - tsMs(a.joined));
  return head(T("PLAYERS", "اللاعبين"), `${Object.keys(S.users).length} ${T("ACCOUNTS", "حساب")}`) + `<div class="pp-bar"><label class="pp-search" style="margin-left:0;width:min(520px,100%)">${svg("search")}<input id="pq" placeholder="${T("NAME, @USERNAME, EMAIL OR PG ID…", "الاسم أو @اسم المستخدم أو الإيميل أو PG ID…")}" value="${esc(PQ)}"></label></div>`
    + (loading("users") || `<div class="pp-tbl"><table><thead><tr><th>${T("PLAYER", "اللاعب")}</th><th>PG ID</th><th>${T("EMAIL", "الإيميل")}</th><th>PG COIN</th><th>${T("GAMES", "الألعاب")}</th><th>${T("JOINED", "التسجيل")}</th></tr></thead><tbody>${list.slice(0, 500).map(p => `<tr class="link" data-goplayer="${esc(p.id)}"><td><div class="pp-who"><span class="pp-av">${initials(p.username || p.name)}</span><div><b>${esc(p.name || "—")}</b><small>${p.username ? "@" + esc(p.username) : ""}</small></div></div></td><td class="mono">${esc(p.pid || "—")}</td><td class="mono">${esc(p.email || "")}</td><td class="mono">${coins(p.coins)}</td><td class="mono">${p.n}</td><td class="mono">${fdate(p.joined)}</td></tr>`).join("")}</tbody></table></div>${list.length ? "" : `<div class="pp-empty">${T("No players match", "ما فيه لاعبين يطابقون")}</div>`}`);
}
const PL = { uid: "", lic: null, plus: null };
function vPlayer() {
  const uid = ARG, p = S.users[uid]; if (!p) return head(T("PLAYER", "لاعب")) + (loading("users") || `<div class="pp-note r">${T("No such player", "ما فيه لاعب بهذا")}</div>`);
  if (PL.uid !== uid) { PL.uid = uid; PL.lic = null; PL.plus = null;
    getDoc(doc(fs, "licenses", uid)).then(s => { PL.lic = s.exists() ? s.data() : {}; later(); }).catch(() => { PL.lic = {}; later(); });
    getDoc(doc(fs, "users", uid, "meta", "plus")).then(s => { PL.plus = s.exists() ? s.data() : false; later(); }).catch(() => { PL.plus = false; later(); }); }
  const lib = S.orders.filter(o => o.uid === uid).sort((a, b) => tsMs(b.at) - tsMs(a.at)), gl = gameList();
  const opts = gl.flatMap(g => g.eds.map(e => `<option value="${esc(g.id)}__${esc(e.id)}">${esc(g.title)} · ${esc(e.name)}</option>`)).join("");
  return `<div class="pp-crumb"><a href="#players">${T("PLAYERS", "اللاعبين")}</a><span>/</span><span>${esc(p.username ? "@" + p.username : p.name)}</span></div>` + head(p.name || "—", p.username ? "@" + p.username : "")
    + `<div class="pp-grid pp-g21"><div style="display:flex;flex-direction:column;gap:22px"><div class="pp-panel"><h3>${T("ACCOUNT", "الحساب")}</h3><div class="pp-det"><div><small>PG ID</small><b class="mono">${esc(p.pid || "—")}</b></div><div><small>${T("EMAIL", "الإيميل")}</small><b class="mono">${esc(p.email || "—")}</b></div>
      <div><small>${T("JOINED", "التسجيل")}</small><b class="mono">${fdate(p.joined)}</b></div><div><small>PG COIN</small><b class="mono">${coins(p.coins)}</b></div><div><small>PREMIUM PLUS</small><b>${PL.plus == null ? "…" : PL.plus && tsMs(PL.plus.until) > Date.now() ? esc(String(PL.plus.tier).toUpperCase()) + " · " + fdate(PL.plus.until) : "—"}</b></div></div>
      ${isAdmin() ? `<div style="margin-top:14px"><button class="pp-btnd sm" type="button" data-act="coinAdj">${T("ADJUST COINS", "تعديل العملات")}</button></div>` : ""}</div>
      <div class="pp-panel"><h3>${T("LIBRARY", "المكتبة")} <i>// ${lib.length}</i></h3>${lib.length ? `<div class="pp-tbl"><table><thead><tr><th>${T("GAME", "اللعبة")}</th><th>${T("PRICE", "السعر")}</th><th>${T("STATUS", "الحالة")}</th><th>${T("DATE", "التاريخ")}</th><th></th></tr></thead><tbody>${lib.map((o, i) => `<tr><td class="ar">${esc(gameTitle(o.game))} · ${esc(edName(o.game, o.edition))}${o.from ? ` <small class="mu">🎁 ${esc(o.from)}</small>` : ""}</td><td class="mono">${money(o.price)}</td><td>${stPill(o.status)}</td><td class="mono">${fdate(o.at)}</td>
        <td><div class="acts">${o.status === "pending" && can("orders") ? `<button class="pp-btng sm" type="button" data-lpay="${i}">${T("CONFIRM", "تأكيد")}</button>` : ""}${can("orders") ? `<button class="pp-btnr sm" type="button" data-lrm="${i}">${T("REMOVE", "شيل")}</button>` : ""}</div></td></tr>`).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No games", "ما عنده ألعاب")}</div>`}
        ${can("players") ? `<div style="display:flex;gap:10px;margin-top:14px"><select class="pp-in" id="grSel">${opts}</select><button class="pp-btnw" type="button" data-act="grant">${T("GIVE", "امنح")}</button></div>` : ""}</div></div>
      <div class="pp-panel"><h3>${T("LICENSES", "الرخص")}</h3>${PL.lic == null ? `<div class="pp-empty">…</div>` : LICENSES.map(L => { const g = PL.lic[L.id]; return `<div class="pp-row"><div><b>${T(L.en, L.ar)}</b><small>${g ? T("Granted", "ممنوحة") + " · " + fdate(g.at || g) : T("Not granted", "غير ممنوحة")}</small></div><div class="acts">${can("players") ? `<button class="pp-tg${g ? " on" : ""}" type="button" data-lic="${L.id}"><i></i>${g ? T("ON", "ممنوحة") : T("OFF", "—")}</button>` : ""}</div></div>`; }).join("")}</div></div>`;
}

/* ================= PRICING ================= */
function vPricing() {
  const shop = gameList().filter(g => g.status === "published" && g.eds.some(e => +e.price > 0));
  const sale = gid => { const s = S.sales[gid]; return s && s.pct > 0 && tsMs(s.ends) > Date.now() ? s : null; };
  const codes = Object.keys(S.codes).sort(), used = c => S.orders.filter(o => o.code === c).length;
  const paidEds = gameList().filter(g => g.status !== "draft").flatMap(g => g.eds.filter(e => +e.price > 0).map(e => ({ k: g.id + "__" + e.id, g, e })));
  return head(T("PRICING", "الأسعار والعروض"), T("SALES · CODES · PREMIUM PLUS", "التخفيضات · أكواد الخصم · بريميوم بلس"))
    + `<div class="pp-note b">${T("Prices themselves are in each game's page (GAMES → the game → EDITIONS & PRICES).", "الأسعار نفسها في صفحة كل لعبة (الألعاب ← اللعبة ← النسخ والأسعار).")}</div>`
    + `<div class="pp-panel" style="margin-bottom:22px"><h3>${T("SALES", "التخفيضات")}</h3>${shop.map(g => { const s = sale(g.id); return `<div class="pp-row"><div><b>${esc(g.title)}</b><small>${s ? T(`${s.pct}% off until `, `خصم ${s.pct}% لين `) + ftime(s.ends) + (s.title ? " · " + esc(s.title) : "") : T("No sale", "ما عليها تخفيض")}</small></div>
      <div class="acts"><input class="pp-in ltr" style="width:80px" type="number" min="1" max="90" value="${s ? s.pct : 20}" data-spct="${esc(g.id)}" title="%"><input class="pp-in ltr" style="width:80px" type="number" min="1" max="60" value="3" data-sdays="${esc(g.id)}" title="${T("days", "أيام")}"><input class="pp-in" style="width:150px" maxlength="30" value="${esc(s && s.title || "")}" data-stitle="${esc(g.id)}" placeholder="${T("Weekend sale", "عرض الويكند")}">
      <button class="pp-btnw sm" type="button" data-sgo="${esc(g.id)}">${s ? T("UPDATE", "حدّث") : T("START", "ابدأ")}</button>${s ? `<button class="pp-btnr sm" type="button" data-sstop="${esc(g.id)}">${T("STOP", "أوقف")}</button>` : ""}</div></div>`; }).join("") || `<div class="pp-empty">${T("No paid games on the store", "ما فيه ألعاب مدفوعة في المتجر")}</div>`}</div>`
    + `<div class="pp-panel" style="margin-bottom:22px"><h3>${T("DISCOUNT CODES", "أكواد الخصم")}</h3><div class="pp-form" style="grid-template-columns:1.2fr .7fr 1.4fr 1fr auto;align-items:end">
      <label class="pp-fld"><span>CODE</span><input id="cCode" class="ltr" maxlength="20" placeholder="EID2026"></label><label class="pp-fld"><span>%</span><input id="cPct" class="ltr" type="number" min="1" max="100" value="20"></label>
      <label class="pp-fld"><span>${T("GAME", "اللعبة")}</span><select id="cGame"><option value="">${T("All games", "كل الألعاب")}</option>${shop.map(g => `<option value="${esc(g.id)}">${esc(g.title)}</option>`).join("")}</select></label>
      <label class="pp-fld"><span>${T("ENDS", "ينتهي")}</span><input id="cExp" type="date" class="ltr"></label><button class="pp-btnw" type="button" data-act="addCode">${svg("plus")}${T("ADD", "أضف")}</button></div><div class="pp-err" id="cErr"></div>
      ${codes.length ? `<div class="pp-tbl" style="margin-top:12px"><table><thead><tr><th>CODE</th><th>%</th><th>${T("GAME", "اللعبة")}</th><th>${T("ENDS", "ينتهي")}</th><th>${T("USED", "الاستخدام")}</th><th>${T("STATUS", "الحالة")}</th><th></th></tr></thead><tbody>${codes.map(id => { const c = S.codes[id], ex = c.expires && tsMs(c.expires) < Date.now();
        return `<tr><td class="mono"><b>${esc(id)}</b></td><td class="mono">${c.pct}%</td><td class="ar">${c.game ? esc(gameTitle(c.game)) : T("All", "الكل")}</td><td class="mono">${c.expires ? fdate(c.expires) : "—"}</td><td class="mono">${used(id)}</td><td>${ex ? pill("n", T("EXPIRED", "منتهي")) : c.active ? pill("g", T("ACTIVE", "شغّال")) : pill("a", T("PAUSED", "موقوف"))}</td>
        <td><div class="acts"><button class="pp-btnd sm" type="button" data-ctog="${esc(id)}">${c.active ? T("PAUSE", "إيقاف") : T("RESUME", "تشغيل")}</button><button class="pp-btnr sm" type="button" data-cdel="${esc(id)}">${T("DELETE", "حذف")}</button></div></td></tr>`; }).join("")}</tbody></table></div>` : `<div class="pp-empty">${T("No codes yet", "ما فيه أكواد")}</div>`}</div>`
    + `<div class="pp-panel"><h3>PREMIUM PLUS</h3><div class="pp-tbl"><table><thead><tr><th>${T("EDITION", "النسخة")}</th><th>${T("MONTHLY GAME (ESSENTIAL)", "لعبة الشهر (أساسي)")}</th><th>${T("CATALOG", "الكتالوج")}</th></tr></thead><tbody>${paidEds.map(r => `<tr><td class="ar">${esc(r.g.title)} · ${esc(r.e.name)}</td><td><input type="checkbox" data-pmon="${esc(r.k)}"${S.plusCfg.monthly.includes(r.k) ? " checked" : ""}></td>
      <td><select class="pp-in" style="width:auto" data-pcat="${esc(r.k)}"><option value="">—</option><option value="extra"${S.plusCfg.catalog[r.k] === "extra" ? " selected" : ""}>EXTRA + PREMIUM</option><option value="premium"${S.plusCfg.catalog[r.k] === "premium" ? " selected" : ""}>PREMIUM</option></select></td></tr>`).join("")}</tbody></table></div>
      <div style="display:flex;gap:10px;align-items:end;margin-top:14px"><label class="pp-fld" style="width:200px"><span>${T("MEMBER DISCOUNT %", "خصم المشتركين %")}</span><input id="pDisc" class="ltr" type="number" min="0" max="90" value="${S.plusCfg.discount || 0}"></label><button class="pp-btnw" type="button" data-act="savePlus">${T("SAVE", "حفظ")}</button></div></div>`;
}

/* ================= REPORTS ================= */
function vReports() {
  const paidO = S.orders.filter(o => o.status === "paid"), pendO = S.orders.filter(o => o.status === "pending");
  const rev = paidO.reduce((a, o) => a + (+o.price || 0), 0), coinRev = S.coinOrders.filter(o => o.status === "paid").reduce((a, o) => a + (+o.price || 0), 0), plusRev = S.plusOrders.filter(o => o.status === "active").reduce((a, o) => a + (+o.price || 0), 0);
  const days = 30, day0 = new Date(); day0.setHours(0, 0, 0, 0); const start0 = day0.getTime() - (days - 1) * 864e5;
  const perDay = (arr, val) => { const b = new Array(days).fill(0); for (const x of arr) { const t = tsMs(x.t); if (t >= start0) b[Math.min(days - 1, Math.floor((t - start0) / 864e5))] += val(x); } return b; };
  const sales = perDay(S.orders.filter(o => o.status !== "pending").map(o => ({ t: o.paidAt || o.at, p: +o.price || 0, n: 1 })), x => x.n), signups = perDay(Object.values(S.users).map(u => ({ t: u.joined })), () => 1);
  const bars = (b, lab) => { const mx = Math.max(1, ...b); return `<div class="pp-bars">${b.map((v, i) => `<div class="${v ? "v" : ""}" style="height:${Math.max(2, v / mx * 100)}%" data-t="${fdate(start0 + i * 864e5)} · ${v} ${lab}"></div>`).join("")}</div><div class="pp-axis"><span>${fdate(start0)}</span><span>${fdate(Date.now())}</span></div>`; };
  const byGame = {}; for (const o of S.orders.filter(o => o.status !== "pending")) { const k = o.game; byGame[k] = byGame[k] || { n: 0, rev: 0 }; byGame[k].n++; if (o.status === "paid") byGame[k].rev += +o.price || 0; }
  const gs = Object.entries(byGame).sort((a, b) => b[1].n - a[1].n), mxn = Math.max(1, ...gs.map(x => x[1].n));
  const byEd = {}; for (const o of S.orders.filter(o => o.status !== "pending")) { const k = o.game + "__" + o.edition; byEd[k] = (byEd[k] || 0) + 1; }
  return head(T("REPORTS", "التقارير"), T("LAST 30 DAYS · ALL TIME", "آخر 30 يوم · من البداية"), `<button class="pp-btnd" type="button" data-act="csv">${svg("dl")}${T("EXPORT ORDERS (CSV)", "صدّر الطلبات (CSV)")}</button>`) + (loading("orders") || "")
    + `<div class="pp-kpis"><div class="pp-kpi"><small>${T("GAMES REVENUE", "إيرادات الألعاب")}</small><b>${usd(rev)}</b><span>${paidO.length} ${T("paid orders", "طلب مدفوع")}</span></div><div class="pp-kpi"><small>PG COIN</small><b>${usd(coinRev)}</b></div>
      <div class="pp-kpi"><small>PREMIUM PLUS</small><b>${usd(plusRev)}</b></div><div class="pp-kpi a"><small>${T("WAITING FOR PAYMENT", "بانتظار الدفع")}</small><b>${usd(pendO.reduce((a, o) => a + (+o.price || 0), 0))}</b><span>${pendO.length} ${T("orders", "طلب")}</span></div>
      <div class="pp-kpi"><small>${T("PLAYERS", "اللاعبين")}</small><b>${Object.keys(S.users).length}</b></div><div class="pp-kpi"><small>${T("IN LIBRARIES", "في المكتبات")}</small><b>${S.orders.filter(o => o.status !== "pending").length}</b><span>${T("paid, free, given, plus", "مدفوع ومجاني وممنوح وبلس")}</span></div></div>
    <div class="pp-grid pp-g2" style="margin-bottom:22px"><div class="pp-panel"><h3>${T("GAMES ADDED TO LIBRARIES", "ألعاب انضافت للمكتبات")} <i>// 30 ${T("DAYS", "يوم")}</i></h3>${bars(sales, T("games", "لعبة"))}</div><div class="pp-panel"><h3>${T("NEW PLAYERS", "لاعبين جدد")} <i>// 30 ${T("DAYS", "يوم")}</i></h3>${bars(signups, T("players", "لاعب"))}</div></div>
    <div class="pp-grid pp-g2"><div class="pp-panel"><h3>${T("BY GAME", "حسب اللعبة")}</h3>${gs.map(([g, v]) => `<div class="pp-hbar"><div><b>${esc(gameTitle(g))}</b><div style="margin-top:5px"><i style="width:${v.n / mxn * 100}%"></i></div></div><span>${v.n} · ${usd(v.rev)}</span></div>`).join("") || `<div class="pp-empty">—</div>`}</div>
      <div class="pp-panel"><h3>${T("BY EDITION", "حسب النسخة")}</h3><div class="pp-tbl"><table><tbody>${Object.entries(byEd).sort((a, b) => b[1] - a[1]).map(([k, n]) => { const [g, e] = k.split("__"); return `<tr><td class="ar">${esc(gameTitle(g))} · ${esc(edName(g, e))}</td><td class="mono" style="text-align:right">${n}</td></tr>`; }).join("")}</tbody></table></div></div></div>`;
}
function csv() {
  const rows = [["date", "player", "pg_id", "game", "edition", "price", "status", "code"]].concat(S.orders.slice().sort((a, b) => tsMs(a.at) - tsMs(b.at)).map(o => [new Date(tsMs(o.at)).toISOString(), uname(o.uid), (S.users[o.uid] || {}).pid || "", o.game, o.edition, o.price, o.status, o.code || ""]));
  const t = rows.map(r => r.map(v => `"${String(v == null ? "" : v).replace(/"/g, '""')}"`).join(",")).join("\n"), a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob(["\ufeff" + t], { type: "text/csv" })); a.download = `premium-gems-orders-${fdate(Date.now()).replace(/\//g, "-")}.csv`; a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 2000); log("report.export", "orders", rows.length - 1 + " rows");
}

/* ================= TEAM ================= */
function vTeam() {
  const ids = Object.keys(S.staff);
  return head(T("TEAM", "الفريق"), T("WHO MAY DO WHAT", "مين يقدر يسوي إيش"), S.owner ? `<button class="pp-btnw" type="button" data-act="addStaff">${svg("plus")}${T("ADD MEMBER", "أضف عضو")}</button>` : "")
    + `<div class="pp-note b">${T("The owner account can do everything. Each member gets only the parts he needs; the database itself enforces it.", "حساب المالك يقدر يسوي كل شي. كل عضو ياخذ بس الأجزاء اللي يحتاجها، وقاعدة البيانات نفسها تمنع الباقي.")}</div>`
    + `<div class="pp-panel"><div class="pp-row"><div><b>${T("OWNER ACCOUNT", "حساب المالك")}</b><small>${T("Everything, including the team", "كل شي، والفريق")}</small></div><div class="acts">${pill("g", T("EVERYTHING", "كل شي"))}</div></div>
      ${ids.map(id => { const m = S.staff[id], ps = m.perms || []; return `<div class="pp-row"><div><b>${esc(m.username ? "@" + m.username : m.name || id)}</b><small>${T("Added", "انضاف")} ${fdate(m.at)}</small></div><div class="acts"><div class="pp-perms">${PERMS.map(p => `<button class="pp-tg${ps.includes(p[0]) ? " on" : ""}" type="button" data-perm="${esc(id)}|${p[0]}" ${S.owner ? "" : "disabled"}><i></i>${T(p[1], p[2])}</button>`).join("")}</div>${S.owner ? `<button class="pp-btnr sm" type="button" data-unstaff="${esc(id)}">${T("REMOVE", "شيل")}</button>` : ""}</div></div>`; }).join("") || `<div class="pp-empty">${T("Only the owner for now", "بس المالك للحين")}</div>`}</div>`;
}
function addStaff() {
  modal(`<h2>${T("ADD A TEAM MEMBER", "أضف عضو للفريق")}</h2><p>${T("Their Premium Gems username. Then pick what they may do.", "اسم المستخدم حقه في بريميوم جيمز، وبعدها اختر إيش يقدر يسوي.")}</p><label class="pp-fld"><span>USERNAME</span><input id="sU" class="ltr" placeholder="name" maxlength="21"></label>
    <div class="pp-perms" style="margin-top:14px">${PERMS.map(p => `<button class="pp-tg" type="button" data-np="${p[0]}"><i></i>${T(p[1], p[2])}</button>`).join("")}</div><div class="pp-err" id="sErr" style="margin-top:10px"></div>
    <div class="acts"><button class="pp-btnd" data-close type="button">${T("CANCEL", "إلغاء")}</button><button class="pp-btnw" id="sOk" type="button">${T("ADD", "أضف")}</button></div>`,
    m => { m.querySelectorAll("[data-np]").forEach(b => b.onclick = () => b.classList.toggle("on"));
      m.querySelector("#sOk").onclick = async () => { const un = m.querySelector("#sU").value.trim().toLowerCase().replace(/^@/, ""), er = m.querySelector("#sErr"), perms = [...m.querySelectorAll("[data-np].on")].map(b => b.dataset.np);
        if (!/^[a-z0-9_.]{3,20}$/.test(un)) { er.textContent = T("Write a username", "اكتب اسم مستخدم"); return; } if (!perms.length) { er.textContent = T("Pick at least one", "اختر واحد على الأقل"); return; }
        try { const s = await getDoc(doc(fs, "usernames", un)); if (!s.exists()) { er.textContent = T("No account with this username", "ما فيه حساب بهذا الاسم"); return; }
          const uid = s.data().uid, u = S.users[uid] || {}; await setDoc(doc(fs, "staff", uid), { perms, name: (u.name || un).slice(0, 32), username: un, by: S.user.uid, at: serverTimestamp() });
          log("team.add", "@" + un, perms.join(",")); closeModal(); toast(T("Added ✓", "انضاف ✓")); } catch (e) { er.textContent = errText(e); } }; });
}

/* ================= LOG ================= */
let LQ = "";
const ACT = { "game.save": ["SAVED A GAME PAGE", "حفظ صفحة لعبة"], "game.move": ["MOVED A GAME INTO THE DATABASE", "نقل لعبة لقاعدة البيانات"], "game.create": ["CREATED A GAME", "أنشأ لعبة"], "build.approve": ["APPROVED A BUILD", "قبل نسخة"], "build.reject": ["REJECTED A BUILD", "رفض نسخة"],
  "order.paid": ["CONFIRMED A PAYMENT", "أكد دفع"], "order.grant": ["GAVE A GAME", "منح لعبة"], "order.reject": ["REJECTED AN ORDER", "رفض طلب"], "order.remove": ["REMOVED FROM A LIBRARY", "شال من مكتبة"], "refund.ok": ["REFUNDED", "رجّع مبلغ"], "refund.no": ["DECLINED A REFUND", "رفض استرجاع"],
  "gift.sent": ["SENT A GIFT", "أرسل هدية"], "gift.reject": ["REJECTED A GIFT", "رفض هدية"], "coins.paid": ["CONFIRMED COINS", "أكد عملات"], "coins.reject": ["REJECTED COINS", "رفض عملات"], "coins.adjust": ["ADJUSTED COINS", "عدّل عملات"],
  "plus.on": ["TURNED ON A SUBSCRIPTION", "فعّل اشتراك"], "plus.reject": ["REJECTED A SUBSCRIPTION", "رفض اشتراك"], "plus.config": ["CHANGED PREMIUM PLUS", "عدّل بريميوم بلس"], "sale.start": ["STARTED A SALE", "بدأ تخفيض"], "sale.stop": ["STOPPED A SALE", "أوقف تخفيض"],
  "code.add": ["ADDED A CODE", "أضاف كود"], "code.toggle": ["PAUSED/RESUMED A CODE", "أوقف/شغّل كود"], "code.delete": ["DELETED A CODE", "حذف كود"], "license.grant": ["GRANTED A LICENSE", "منح رخصة"], "license.revoke": ["REVOKED A LICENSE", "سحب رخصة"],
  "team.add": ["ADDED A MEMBER", "أضاف عضو"], "team.perms": ["CHANGED PERMISSIONS", "غيّر صلاحيات"], "team.remove": ["REMOVED A MEMBER", "شال عضو"], "review.auto": ["CHANGED AUTOMATIC REVIEW", "غيّر المراجعة التلقائية"], "report.export": ["EXPORTED ORDERS", "صدّر الطلبات"] };
const logRow = a => `<div><time>${ftime(a.at)}</time><div><b>${esc(T(...(ACT[a.action] || [a.action, a.action])))} · <span class="mono">${esc(a.target)}</span></b>${a.detail ? `<small>${esc(a.detail)}</small>` : ""}</div><span class="mu ar" style="font-size:12.5px">${esc(a.byName || a.by)}</span></div>`;
function vLog() {
  const q = LQ.toLowerCase(), l = S.audit.filter(a => !q || (a.action + " " + a.target + " " + (a.detail || "") + " " + (a.byName || "")).toLowerCase().includes(q));
  return head(T("ACTIVITY LOG", "السجل"), T("EVERYTHING DONE IN THE PORTAL", "كل شي انعمل في البوابة")) + `<div class="pp-bar"><label class="pp-search" style="margin-left:0">${svg("search")}<input id="lq" placeholder="${T("SEARCH…", "ابحث…")}" value="${esc(LQ)}"></label></div>`
    + (loading("audit") || `<div class="pp-panel"><div class="pp-log">${l.map(logRow).join("") || `<div class="pp-empty">${T("Nothing yet", "ما فيه شي")}</div>`}</div></div>`);
}

/* ---------------- events ---------------- */
function wire(m) {
  const on = (sel, ev, fn) => m.querySelectorAll(sel).forEach(e => e[ev] = fn);
  on("[data-gf]", "onclick", e => { GF = e.currentTarget.dataset.gf; render(); });
  const gq = m.querySelector("#gq"); if (gq) gq.oninput = () => { GQ = gq.value; const pos = gq.selectionStart; render(); const n = $("#gq"); n.focus(); n.setSelectionRange(pos, pos); };
  const pq = m.querySelector("#pq"); if (pq) pq.oninput = () => { PQ = pq.value; const pos = pq.selectionStart; render(); const n = $("#pq"); n.focus(); n.setSelectionRange(pos, pos); };
  const lq = m.querySelector("#lq"); if (lq) lq.oninput = () => { LQ = lq.value; const pos = lq.selectionStart; render(); const n = $("#lq"); n.focus(); n.setSelectionRange(pos, pos); };
  on("[data-act=newGame]", "onclick", newGame);
  on("[data-goplayer]", "onclick", e => { if (can("players")) location.hash = "#player/" + e.currentTarget.dataset.goplayer; });
  // the editor
  on("[data-tab]", "onclick", e => { EDIT.tab = e.currentTarget.dataset.tab; render(); });
  on("[data-k]", "oninput", e => { const el = e.currentTarget; put(EDIT.f, el.dataset.k, el.hasAttribute("data-num") ? (el.value === "" ? null : +el.value) : el.value); edChanged(); });
  on("select[data-k]", "onchange", e => { put(EDIT.f, e.currentTarget.dataset.k, e.currentTarget.value); edChanged(); });
  on("[data-tog]", "onclick", e => { const k = e.currentTarget.dataset.tog; put(EDIT.f, k, !get(EDIT.f, k)); render(); drawBar(); });
  on("[data-rmed]", "onclick", e => { const i = +e.currentTarget.dataset.rmed, ed = EDIT.f.editions[i], owners = S.orders.filter(o => o.game === EDIT.id && o.edition === ed.id).length;
    const go = () => { EDIT.f.editions.splice(i, 1); render(); drawBar(); };
    if (owners) confirmBox(T("Remove this edition?", "تشيل هذي النسخة؟"), T(`${owners} players have it. They keep it, but it won't be sold any more.`, `${owners} لاعب عندهم إياها. تبقى لهم، بس ما راح تنباع بعدها.`), T("REMOVE", "شيل"), async () => go()); else go(); });
  on("[data-act=addEd]", "onclick", () => { let n = EDIT.f.editions.length + 1, id = "ed" + n; while (EDIT.f.editions.some(e => e.id === id)) id = "ed" + ++n; EDIT.f.editions.push({ id, name: "", price: 0, d: "", gold: false, studio: false }); render(); drawBar(); });
  on("[data-rmshot]", "onclick", e => { EDIT.f.shots.splice(+e.currentTarget.dataset.rmshot, 1); render(); drawBar(); });
  on("[data-act=addShot]", "onclick", () => { const u = $("#shotU").value.trim(); if (!u) return; if (!/^(https:\/\/|img\/)/.test(u)) return toast(T("A link starting with https:// or img/", "رابط يبدأ بـ https:// أو img/")); EDIT.f.shots.push(u); render(); drawBar(); });
  on("[data-status]", "onclick", e => { EDIT.f.status = e.currentTarget.dataset.status; render(); drawBar(); });
  // builds
  on("[data-act=autoReview]", "onclick", async () => { const v = !(S.review.auto !== false); try { await setDoc(doc(fs, "config", "pcReview"), { auto: v, at: serverTimestamp() }); log("review.auto", v ? "on" : "off"); } catch (e) { toast(errText(e)); } });
  on("[data-vok]", "onclick", e => { const [g, v] = e.currentTarget.dataset.vok.split("|"); review(g, v, true).then(() => loadVersions()).catch(x => toast(errText(x))); });
  on("[data-vno]", "onclick", e => { const [g, v] = e.currentTarget.dataset.vno.split("|"); confirmBox(T("Reject this build?", "ترفض هذي النسخة؟"), T("It won't reach the store. The developer can publish a new one.", "ما راح توصل المتجر. المطوّر يقدر ينشر نسخة جديدة."), T("REJECT", "ارفض"), () => review(g, v, false).then(() => loadVersions())); });
  // payments
  on("[data-of]", "onclick", e => { OF = e.currentTarget.dataset.of; render(); });
  const L = () => vOrders.l || [];
  const act = async (b, fn, msg) => { b.disabled = true; try { await fn(); if (msg) toast(msg); } catch (x) { b.disabled = false; toast(errText(x)); } };
  on("[data-opay]", "onclick", e => { const o = L()[+e.currentTarget.dataset.opay]; act(e.currentTarget, async () => { await updateDoc(o.ref, { status: "paid", paidAt: serverTimestamp() }); log("order.paid", uname(o.uid), `${o.game} ${o.edition} ${o.price}`); }, T("Payment confirmed ✓", "تم تأكيد الدفع ✓")); });
  on("[data-ogrant]", "onclick", e => { const o = L()[+e.currentTarget.dataset.ogrant]; act(e.currentTarget, async () => { await updateDoc(o.ref, { status: "granted", paidAt: serverTimestamp() }); log("order.grant", uname(o.uid), `${o.game} ${o.edition}`); }, T("Given free ✓", "انمنحت مجانًا ✓")); });
  on("[data-orej]", "onclick", e => { const o = L()[+e.currentTarget.dataset.orej]; confirmBox(T("Reject the order?", "ترفض الطلب؟"), T("It is removed from the player's library.", "ينشال من مكتبة اللاعب."), T("REJECT", "رفض"), async () => { await deleteDoc(o.ref); log("order.reject", uname(o.uid), `${o.game} ${o.edition}`); }); });
  on("[data-rfok]", "onclick", e => { const r = L()[+e.currentTarget.dataset.rfok]; confirmBox(T("Refund?", "توافق على الاسترجاع؟"), T(`Return ${money(r.price)} to the player the way he paid; the edition leaves his library.`, `رجّع ${money(r.price)} للاعب بنفس طريقة الدفع، وتنشال النسخة من مكتبته.`), T("REFUND", "وافق"), async () => {
    const bt = writeBatch(fs); bt.delete(doc(fs, "users", r.uid, "library", r.id)); bt.update(r.ref, { status: "done", doneAt: serverTimestamp() }); await bt.commit(); log("refund.ok", uname(r.uid), `${r.game} ${r.edition} ${r.price}`); }, false); });
  on("[data-rfno]", "onclick", e => { const r = L()[+e.currentTarget.dataset.rfno]; act(e.currentTarget, async () => { await updateDoc(r.ref, { status: "rejected", doneAt: serverTimestamp() }); log("refund.no", uname(r.uid), `${r.game} ${r.edition}`); }, T("Declined", "انرفض")); });
  on("[data-gfok]", "onclick", e => { const g = L()[+e.currentTarget.dataset.gfok]; act(e.currentTarget, async () => { const bt = writeBatch(fs); bt.set(doc(fs, "users", g.to, "library", `${g.game}__${g.edition}`), { game: g.game, edition: g.edition, price: 0, status: "granted", at: serverTimestamp(), from: ((S.users[g.from] || {}).username || "friend").slice(0, 30) });
    bt.update(g.ref, { status: "sent", sentAt: serverTimestamp() }); await bt.commit(); log("gift.sent", uname(g.from) + " → @" + g.toName, `${g.game} ${g.edition}`); }, T("Gift sent ✓", "وصلت الهدية ✓")); });
  on("[data-gfno]", "onclick", e => { const g = L()[+e.currentTarget.dataset.gfno]; act(e.currentTarget, async () => { await updateDoc(g.ref, { status: "rejected", sentAt: serverTimestamp() }); log("gift.reject", uname(g.from), `${g.game} ${g.edition}`); }); });
  on("[data-cok]", "onclick", e => { const o = L()[+e.currentTarget.dataset.cok]; act(e.currentTarget, async () => { const bt = writeBatch(fs); bt.update(o.ref, { status: "paid", paidAt: serverTimestamp() }); bt.update(doc(fs, "users", o.uid), { coins: increment(o.coins) }); await bt.commit(); log("coins.paid", uname(o.uid), coins(o.coins)); }, T("Coins added ✓", "انضافت العملات ✓")); });
  on("[data-cno]", "onclick", e => { const o = L()[+e.currentTarget.dataset.cno]; confirmBox(T("Reject the coin order?", "ترفض طلب العملات؟"), T("The order is removed; no coins are added.", "ينحذف الطلب وما تنضاف عملات."), T("REJECT", "رفض"), async () => { await deleteDoc(o.ref); log("coins.reject", uname(o.uid), coins(o.coins)); }); });
  on("[data-pok]", "onclick", e => { const o = L()[+e.currentTarget.dataset.pok]; act(e.currentTarget, async () => { const cur = (await getDoc(doc(fs, "users", o.uid, "meta", "plus"))).data() || null, base = cur && tsMs(cur.until) > Date.now() ? tsMs(cur.until) : Date.now();
    const until = new Date(base); until.setMonth(until.getMonth() + o.months); const bt = writeBatch(fs); bt.update(o.ref, { status: "active", paidAt: serverTimestamp() });
    bt.set(doc(fs, "users", o.uid, "meta", "plus"), { tier: o.tier, until: Timestamp.fromDate(until), since: cur && cur.since && tsMs(cur.until) > Date.now() ? cur.since : serverTimestamp() }); await bt.commit(); log("plus.on", uname(o.uid), `${o.tier} ${o.months}m`); }, T("Subscription on ✓", "تفعّل الاشتراك ✓")); });
  on("[data-pno]", "onclick", e => { const o = L()[+e.currentTarget.dataset.pno]; act(e.currentTarget, async () => { await updateDoc(o.ref, { status: "rejected", paidAt: serverTimestamp() }); log("plus.reject", uname(o.uid), o.tier); }); });
  // a player
  const lib = () => S.orders.filter(o => o.uid === ARG).sort((a, b) => tsMs(b.at) - tsMs(a.at));
  on("[data-lpay]", "onclick", e => { const o = lib()[+e.currentTarget.dataset.lpay]; act(e.currentTarget, async () => { await updateDoc(o.ref, { status: "paid", paidAt: serverTimestamp() }); log("order.paid", uname(o.uid), `${o.game} ${o.edition}`); }, T("Confirmed ✓", "تم ✓")); });
  on("[data-lrm]", "onclick", e => { const o = lib()[+e.currentTarget.dataset.lrm]; confirmBox(T("Remove from his library?", "تشيلها من مكتبته؟"), `${gameTitle(o.game)} · ${edName(o.game, o.edition)}`, T("REMOVE", "شيل"), async () => { await deleteDoc(o.ref); log("order.remove", uname(o.uid), `${o.game} ${o.edition}`); }); });
  on("[data-act=grant]", "onclick", e => { const v = $("#grSel").value, [game, edition] = v.split("__"); act(e.currentTarget, async () => { await setDoc(doc(fs, "users", ARG, "library", v), { game, edition, price: 0, status: "granted", at: serverTimestamp() }); log("order.grant", uname(ARG), `${game} ${edition}`); }, T("Given ✓", "انمنحت ✓")); });
  on("[data-lic]", "onclick", e => { const id = e.currentTarget.dataset.lic, had = PL.lic && PL.lic[id]; act(e.currentTarget, async () => {
    if (had) await updateDoc(doc(fs, "licenses", ARG), { [id]: deleteField() }); else await setDoc(doc(fs, "licenses", ARG), { [id]: { at: serverTimestamp(), by: S.user.uid } }, { merge: true });
    log(had ? "license.revoke" : "license.grant", uname(ARG), id); PL.uid = ""; render(); }); });
  on("[data-act=coinAdj]", "onclick", () => { const p = S.users[ARG]; modal(`<h2>PG COIN · ${esc(p.name || "")}</h2><p>${T("Balance", "الرصيد")}: <b class="mono">${coins(p.coins)}</b></p><label class="pp-fld"><span>${T("ADD (NEGATIVE TO TAKE)", "كم تضيف (بالسالب للخصم)")}</span><input id="caN" class="ltr" type="number" step="0.0001" value="0.0001"></label><div class="pp-err" id="caErr"></div>
    <div class="acts"><button class="pp-btnd" data-close type="button">${T("CANCEL", "إلغاء")}</button><button class="pp-btnw" id="caOk" type="button">${T("APPLY", "تطبيق")}</button></div>`, mm => mm.querySelector("#caOk").onclick = async () => { const n = Math.round(+mm.querySelector("#caN").value * COIN_UNIT), er = mm.querySelector("#caErr");
      if (!n) { er.textContent = T("Not zero", "مو صفر"); return; } if ((p.coins || 0) + n < 0) { er.textContent = T("The balance can't go below zero", "الرصيد ما يصير أقل من صفر"); return; }
      try { await updateDoc(doc(fs, "users", ARG), { coins: increment(n) }); log("coins.adjust", uname(ARG), coins(n)); closeModal(); } catch (x) { er.textContent = errText(x); } }); });
  // pricing
  on("[data-sgo]", "onclick", e => { const gid = e.currentTarget.dataset.sgo, pct = Math.round(+m.querySelector(`[data-spct="${gid}"]`).value), days = +m.querySelector(`[data-sdays="${gid}"]`).value, title = m.querySelector(`[data-stitle="${gid}"]`).value.trim().slice(0, 30);
    if (!(pct >= 1 && pct <= 90) || !(days > 0 && days <= 60)) return toast(T("1-90% for 1-60 days", "الخصم 1-90% والمدة 1-60 يوم"));
    act(e.currentTarget, async () => { await setDoc(doc(fs, "sales", gid), { pct, ends: Timestamp.fromDate(new Date(Date.now() + days * 864e5)), title, at: serverTimestamp() }); log("sale.start", gid, `${pct}% ${days}d ${title}`); }, T("Sale on ✓", "بدأ التخفيض ✓")); });
  on("[data-sstop]", "onclick", e => { const gid = e.currentTarget.dataset.sstop; act(e.currentTarget, async () => { await deleteDoc(doc(fs, "sales", gid)); log("sale.stop", gid); }, T("Sale stopped", "انتهى التخفيض")); });
  on("[data-act=addCode]", "onclick", async e => { const code = String($("#cCode").value || "").trim().toUpperCase().replace(/[^A-Z0-9_-]/g, ""), pct = Math.round(+$("#cPct").value), game = $("#cGame").value, exp = $("#cExp").value, er = $("#cErr"); er.textContent = "";
    if (code.length < 3) { er.textContent = T("3+ letters and numbers", "3 أحرف أو أكثر"); return; } if (!(pct >= 1 && pct <= 100)) { er.textContent = "1-100%"; return; } if (S.codes[code]) { er.textContent = T("This code exists", "الكود موجود"); return; }
    act(e.currentTarget, async () => { await setDoc(doc(fs, "codes", code), { pct, game, active: true, created: serverTimestamp(), expires: exp ? Timestamp.fromDate(new Date(exp + "T23:59:59")) : null }); log("code.add", code, `${pct}% ${game || "all"}`); }, T("Code added ✓", "انضاف الكود ✓")); });
  on("[data-ctog]", "onclick", e => { const id = e.currentTarget.dataset.ctog; act(e.currentTarget, async () => { await updateDoc(doc(fs, "codes", id), { active: !S.codes[id].active }); log("code.toggle", id, S.codes[id].active ? "paused" : "resumed"); }); });
  on("[data-cdel]", "onclick", e => { const id = e.currentTarget.dataset.cdel; confirmBox(T(`Delete ${id}?`, `تحذف ${id}؟`), T("Nobody can use it after this. Old orders that used it stay.", "ما يقدر أحد يستخدمه بعدها، والطلبات القديمة تبقى."), T("DELETE", "حذف"), async () => { await deleteDoc(doc(fs, "codes", id)); log("code.delete", id); }); });
  on("[data-act=savePlus]", "onclick", e => { const monthly = [...m.querySelectorAll("[data-pmon]")].filter(x => x.checked).map(x => x.dataset.pmon), catalog = {}; m.querySelectorAll("[data-pcat]").forEach(x => { if (x.value) catalog[x.dataset.pcat] = x.value; });
    const discount = Math.round(+$("#pDisc").value || 0); if (!(discount >= 0 && discount <= 90)) return toast(T("0-90%", "من 0 إلى 90%"));
    act(e.currentTarget, async () => { await setDoc(doc(fs, "config", "plus"), { monthly, catalog, discount, at: serverTimestamp() }); log("plus.config", "config/plus", `${monthly.length} monthly, ${Object.keys(catalog).length} catalog, ${discount}%`); e.currentTarget.disabled = false; }, T("Saved ✓", "انحفظ ✓")); });
  // reports, team
  on("[data-act=csv]", "onclick", csv);
  on("[data-act=addStaff]", "onclick", addStaff);
  on("[data-perm]", "onclick", e => { const [id, p] = e.currentTarget.dataset.perm.split("|"), cur = S.staff[id], ps = new Set(cur.perms || []); ps.has(p) ? ps.delete(p) : ps.add(p); if (!ps.size) return toast(T("At least one, or remove the member", "واحدة على الأقل، أو شيل العضو"));
    act(e.currentTarget, async () => { await setDoc(doc(fs, "staff", id), { perms: [...ps], name: cur.name || "", username: cur.username || "", by: S.user.uid, at: serverTimestamp() }); log("team.perms", "@" + (cur.username || id), [...ps].join(",")); }); });
  on("[data-unstaff]", "onclick", e => { const id = e.currentTarget.dataset.unstaff, cur = S.staff[id]; confirmBox(T("Remove from the team?", "تشيله من الفريق؟"), "@" + (cur.username || id), T("REMOVE", "شيل"), async () => { await deleteDoc(doc(fs, "staff", id)); log("team.remove", "@" + (cur.username || id)); }); });
}
