// Premium Games · the watcher: while the store page sleeps (in the tray, or a game in front), this small hidden page keeps
// real-time listeners on your calls and your friends' / groups' last messages, and tells the app (watch-preload.js).
// Listeners cost one read when they start and one per change: nothing while nothing happens (polling cost a read every few seconds).
import { initializeApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth, onAuthStateChanged, setPersistence, browserLocalPersistence } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getFirestore, collection, query, where, orderBy, limit, onSnapshot } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";
import { getDatabase, ref, onValue, onChildAdded, update, remove, onDisconnect, serverTimestamp as rtNow } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-database.js";
const fb = initializeApp({ apiKey: "AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0", authDomain: "premium-studio-f9bc9.firebaseapp.com", projectId: "premium-studio-f9bc9",
  storageBucket: "premium-studio-f9bc9.firebasestorage.app", messagingSenderId: "113306830657", appId: "1:113306830657:web:ac19723291cb10e7ca83c0",
  databaseURL: "https://premium-studio-f9bc9-default-rtdb.firebaseio.com" });
const auth = getAuth(fb), fs = getFirestore(fb), W = window.psWatch || { send() {} };
// where the store keeps the session (app.js): a sign-in, a switch or a sign-out there reaches this page at once
setPersistence(auth, browserLocalPersistence).catch(() => {});
const ms = t => !t ? 0 : typeof t === 'number' ? t : t.toMillis ? t.toMillis() : 0;
let subs = {}, me = '', calls = [];
const off = k => { if (subs[k]) { try { subs[k](); } catch (e) {} delete subs[k]; } };
const on = (k, f) => { off(k); subs[k] = f; };
// a call rings while it is fresh (90 s), not ended, not a group room, not mine and I'm not in it yet
function ringNow() {
  let ring = null;
  for (const c of calls) { if (c.status === 'ended' || c.kind === 'group' || c.host === me || (c.in || []).includes(me) || Date.now() - ms(c.at) > 90000) continue;
    ring = { id: c.id, kind: c.kind || 'voice', name: (c.names || {})[c.host] || 'صديق' }; }
  W.send('call', ring);
}
setInterval(ringNow, 5000);   // a call goes stale with time: checked here, no reads
const seen = {};
function lastIn(key, title, s) {
  const d = s.docs[0]; if (!d) return; const m = d.data(), prev = seen[key]; seen[key] = d.id;
  if (!prev || prev === d.id || m.from === me) return;   // the first snapshot only learns what is there
  W.send('msg', { key, title: key.startsWith('g:') ? ((m.name ? '@' + m.name + ' · ' : '') + title) : title, text: m.kind === 'invite' ? '🎮 يدعوك تلعب' : String(m.text || '').slice(0, 120) });
}
// the message and call listeners run only while the store sleeps (the app turns them on and off); the phone link always
const Q = new URLSearchParams(location.search), DEV = /^[a-z0-9]{12,40}$/.test(Q.get('dev') || '') ? Q.get('dev') : '';
let msgsOn = Q.get('msgs') === '1';
function msgsStart(uid) {
  on('calls', onSnapshot(query(collection(fs, 'calls'), where('members', 'array-contains', uid)), s => { calls = s.docs.map(d => ({ id: d.id, ...d.data() })); ringNow(); }, e => W.send('error', 'calls ' + e.code)));
  on('friends', onSnapshot(collection(fs, 'users', uid, 'friends'), s => {
    const ok = new Set();
    s.forEach(d => { const f = d.data(); if (f.status !== 'ok') return; ok.add(d.id); const key = 'd:' + d.id; if (subs[key]) return;
      on(key, onSnapshot(query(collection(fs, 'chats', [uid, d.id].sort().join('_'), 'msgs'), orderBy('at', 'desc'), limit(1)), x => lastIn(key, '@' + (f.username || ''), x), () => {})); });
    for (const k of Object.keys(subs)) if (k.startsWith('d:') && !ok.has(k.slice(2))) off(k);
  }, e => W.send('error', 'friends ' + e.code)));
  on('groups', onSnapshot(query(collection(fs, 'groups'), where('members', 'array-contains', uid)), s => {
    const ok = new Set();
    s.forEach(d => { ok.add(d.id); const key = 'g:' + d.id; if (subs[key]) return; const title = d.data().name || 'مجموعة';
      on(key, onSnapshot(query(collection(fs, 'groups', d.id, 'msgs'), orderBy('at', 'desc'), limit(1)), x => lastIn(key, title, x), () => {})); });
    for (const k of Object.keys(subs)) if (k.startsWith('g:') && !ok.has(k.slice(2))) off(k);
  }, e => W.send('error', 'groups ' + e.code)));
}
function msgsStop() { Object.keys(subs).forEach(off); calls = []; for (const k of Object.keys(seen)) delete seen[k]; W.send('call', null); }
window.pgWatch = { msgs(v) { v = !!v; if (v === msgsOn) return; msgsOn = v; if (!me) return; if (v) msgsStart(me); else msgsStop(); } };
// this PC on the phone: devices/<uid>/<dev> {name, app, online, at, games, prog, run, cmds}
const db = getDatabase(fb); let dev = null, devOff = [];
function devStop() { devOff.forEach(f => { try { f(); } catch (e) {} }); devOff = []; if (dev) { update(dev, { online: false, at: rtNow() }).catch(() => {}); dev = null; } }
function devStart(uid) {
  if (!DEV) return; dev = ref(db, `devices/${uid}/${DEV}`); const mine = dev;
  devOff.push(onValue(ref(db, '.info/connected'), s => { if (!s.val() || dev !== mine) return;
    onDisconnect(mine).update({ online: false, at: rtNow() }).then(() => update(mine, { name: Q.get('name') || 'PC', app: Q.get('app') || '', online: true, at: rtNow() })).catch(() => {}); }));
  devOff.push(onChildAdded(ref(db, `devices/${uid}/${DEV}/cmds`), s => { const c = s.val() || {}; remove(s.ref).catch(() => {});
    if (typeof c.at === 'number' && Date.now() - c.at > 10 * 60000) return;   // an old command (the PC was off): not now
    W.send('remote', { t: String(c.t || ''), game: String(c.game || ''), edition: String(c.edition || ''), key: String(c.key || '').slice(0, 400), at: typeof c.at === 'number' ? c.at : 0 }); }));
}
window.pgDev = { state(st) { if (!dev || !st) return; update(dev, { games: st.games || {}, prog: st.prog || {}, run: st.run || [], wol: Array.isArray(st.wol) ? st.wol.slice(0, 4) : [], at: rtNow() }).catch(() => {}); } };
onAuthStateChanged(auth, u => {
  const uid = u ? u.uid : ''; if (uid === me) return; msgsStop(); devStop(); me = uid; W.send('user', uid);
  if (!uid) return;
  if (msgsOn) msgsStart(uid);
  devStart(uid);
  W.send('ready', uid);
});
