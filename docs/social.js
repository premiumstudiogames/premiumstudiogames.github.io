/* Premium Games — friends, messages, groups and voice (Friends 2.0).
   Conversations on one side (friends and groups, newest first, unread counts), the chat on the other: bubbles grouped by
   sender, times and days, "seen", "typing…", replies, edit / delete your own, links, game invites; groups of friends (up to
   20) with their own chat and a voice room; voice with clear Opus audio (see rtc.js), who is talking, mute, deafen, each
   person's volume, the microphone and speakers to use. Firestore:
     users/<me>/friends/<them> {username, status: out|in|ok}      chats/<a_b>/msgs {from, text, at, kind, game, reply, edited}
     chats/<a_b>/state/<uid> {read, typing}                        groups/<id> {name, owner, members[], names{}, at, color}
     groups/<id>/msgs (same as chats)  groups/<id>/state/<uid>     calls (rtc.js; a group's voice room: kind "group") */
export async function mountSocial(H, RTC) {
  if (window.__social) return window.__social;
  const host = document.querySelector('section[data-view="friends"]'); if (!host) return;
  const { fs, me, toast, esc } = H;
  // the same Firestore the store loaded (same module, same instance)
  let F = window.__PS_FIRESTORE || null;   // (tests hand their own)
  for (let i = 0; i < 80 && !F; i++) {
    const e = performance.getEntriesByType('resource').map(r => r.name).find(n => /firebasejs\/[\d.]+\/firebase-firestore\.js/.test(n));
    if (e) { try { F = await import(e); } catch (er) {} }
    if (!F) await new Promise(r => setTimeout(r, 250));
  }
  if (!F) { console.warn('social: no Firestore'); return; }
  const S = window.__social = { subs: new Set(), conv: '', convs: new Map(), friends: {}, pres: {}, prof: {}, groups: {}, msgs: {}, lim: {}, typing: {}, reads: {}, unsub: {}, reply: null, edit: null };
  const uid = () => (me() || {}).uid || '';
  const myName = () => { try { return H.myName() || ''; } catch (e) { return ''; } };
  const tsOf = t => !t ? 0 : t.toMillis ? t.toMillis() : t.seconds ? t.seconds * 1000 : +t || 0;
  const cidOf = o => [uid(), o].sort().join('_');
  const hue = s => { let h = 0; for (const c of String(s || '')) h = (h * 31 + c.charCodeAt(0)) % 360; return h; };
  const av = (name, cls) => { const n = String(name || '?').replace(/^[\u200e@\s]+/, ''); return `<span class="sc-av ${cls || ''}" style="--h:${hue(n)}">${esc(n[0] || '?').toUpperCase()}</span>`; };
  const READ_K = () => 'soc.read.' + uid();
  const readMap = () => { try { return JSON.parse(localStorage.getItem(READ_K()) || '{}'); } catch (e) { return {}; } };
  const setRead = (id, t) => { try { const m = readMap(); if ((m[id] || 0) < t) { m[id] = t; localStorage.setItem(READ_K(), JSON.stringify(m)); } } catch (e) {} };
  const online = id => { const p = S.pres[id]; return !!p && p.state !== 'invisible' && Date.now() - tsOf(p.at) < 6 * 60000; };
  const playing = id => { const p = S.pres[id]; return online(id) && p.game ? p.game : ''; };
  const statusOf = id => playing(id) ? 'يلعب ' + playing(id) : online(id) ? (S.pres[id].state === 'away' ? 'بعيد' : 'متصل') : lastSeen(id);
  function lastSeen(id) { const t = tsOf((S.pres[id] || {}).at); if (!t) return 'غير متصل'; const m = Math.round((Date.now() - t) / 60000);
    return 'آخر ظهور ' + (m < 60 ? 'قبل ' + m + ' دقيقة' : m < 1440 ? 'قبل ' + Math.round(m / 60) + ' ساعة' : 'قبل ' + Math.round(m / 1440) + ' يوم'); }
  const clock = t => new Date(t).toLocaleTimeString('ar-SA-u-nu-latn', { hour: 'numeric', minute: '2-digit' });
  const dayName = t => { const d = new Date(t), n = new Date(); const a = new Date(d.getFullYear(), d.getMonth(), d.getDate()), b = new Date(n.getFullYear(), n.getMonth(), n.getDate());
    const k = Math.round((b - a) / 864e5); return k === 0 ? 'اليوم' : k === 1 ? 'أمس' : k < 7 ? d.toLocaleDateString('ar-SA-u-nu-latn', { weekday: 'long' }) : d.toLocaleDateString('ar-SA-u-nu-latn', { day: 'numeric', month: 'long', year: k > 300 ? 'numeric' : undefined }); };
  const short = t => { const d = Date.now() - t; return !t ? '' : d < 864e5 && new Date(t).getDate() === new Date().getDate() ? clock(t) : dayName(t); };
  const linkify = s => esc(s).replace(/(https?:\/\/[^\s<>"']+)/g, u => `<a href="${u}" target="_blank" rel="noopener">${u}</a>`).replace(/\n/g, '<br>');
  const emojiOnly = s => /^(\p{Extended_Pictographic}|\p{Emoji_Component}|\s){1,12}$/u.test(s) && /\p{Extended_Pictographic}/u.test(s);
  const KNOWN = { 'blockfall-pge': 'BLOCK I', 'blocki-cpp': 'BLOCK I C++', blockfall: 'BLOCK I', 'blockfall-dev': 'BLOCK I المطور', 'last-recording-cpp': 'التسجيل الأخير', 'shift13-cpp': 'الوردية 13' };
  const gameName = id => { try { const g = (H.games && H.games()[id]) || null; if (g && g.name) return g.name; } catch (e) {} return KNOWN[String(id).split('--')[0]] || id; };
  const beep = () => { try { const a = new AudioContext(), o = a.createOscillator(), g = a.createGain(); o.frequency.value = 880; g.gain.setValueAtTime(.0001, a.currentTime); g.gain.exponentialRampToValueAtTime(.08, a.currentTime + .01); g.gain.exponentialRampToValueAtTime(.0001, a.currentTime + .25); o.connect(g); g.connect(a.destination); o.start(); o.stop(a.currentTime + .3); setTimeout(() => a.close(), 500); } catch (e) {} };

  /* ---------------- the page ---------------- */
  const st = document.createElement('style'); st.textContent = CSS; document.head.appendChild(st);
  const root = document.createElement('div'); root.id = 'social'; root.innerHTML = `
    <div class="sc-side">
      <div class="sc-tabs"><button data-t="chats" class="on">المحادثات<i class="sc-n" id="scN1" hidden></i></button><button data-t="friends">الأصدقاء<i class="sc-n" id="scN2" hidden></i></button></div>
      <div class="sc-tools"><input id="scQ" placeholder="ابحث…" autocomplete="off"><button class="sc-btn y" id="scNewG" title="مجموعة جديدة">＋ مجموعة</button></div>
      <div class="sc-list" id="scList"></div>
      <div class="sc-voice" id="scVoice" hidden></div>
    </div>
    <div class="sc-main" id="scMain"></div>
    <div class="sc-old"><button class="sc-link" id="scOldT">خيارات أخرى: الهدايا، مشاركة العائلة، اللعب عن بعد ▾</button><div id="scOld" hidden></div></div>`;
  const old = document.getElementById('friends'); host.appendChild(root); document.body.classList.add('soc-on');
  if (old) root.querySelector('#scOld').appendChild(old);
  root.querySelector('#scOldT').onclick = () => { const o = root.querySelector('#scOld'); o.hidden = !o.hidden; };
  let tab = 'chats';
  root.querySelectorAll('.sc-tabs button').forEach(b => b.onclick = () => { tab = b.dataset.t; root.querySelectorAll('.sc-tabs button').forEach(x => x.classList.toggle('on', x === b)); drawList(); });
  root.querySelector('#scQ').oninput = () => drawList();
  root.querySelector('#scNewG').onclick = () => groupDialog();
  // a floating voice bar on the other pages, so the call is always at hand
  const bar = document.createElement('div'); bar.id = 'scBar'; bar.hidden = true; document.body.appendChild(bar);

  /* ---------------- data ---------------- */
  function off(k) { if (S.unsub[k]) { try { S.unsub[k](); } catch (e) {} delete S.unsub[k]; } }
  function on(k, f) { off(k); S.unsub[k] = f; }
  let started = '';
  function start() {
    const u = uid(); if (u === started) return; Object.keys(S.unsub).forEach(off); started = u;
    S.friends = {}; S.convs.clear(); S.groups = {}; S.msgs = {}; S.conv = '';
    if (!u) { drawAll(); return; }
    on('friends', F.onSnapshot(F.collection(fs, 'users', u, 'friends'), s => {
      const nx = {}; s.forEach(d => nx[d.id] = d.data()); S.friends = nx;
      for (const id of Object.keys(nx)) if (nx[id].status === 'ok') watchFriend(id);
      for (const k of Object.keys(S.unsub)) if (k.startsWith('f:') && !(nx[k.slice(2)] && nx[k.slice(2)].status === 'ok')) { off(k); off('p:' + k.slice(2)); off('s:' + k.slice(2)); S.convs.delete('d:' + k.slice(2)); }
      drawAll(); }, e => console.warn('friends', e)));
    on('groups', F.onSnapshot(F.query(F.collection(fs, 'groups'), F.where('members', 'array-contains', u)), s => {
      const nx = {}; s.forEach(d => nx[d.id] = d.data()); S.groups = nx;
      for (const id of Object.keys(nx)) watchGroup(id);
      for (const k of Object.keys(S.unsub)) if (k.startsWith('g:') && !nx[k.slice(2)]) { off(k); off('gs:' + k.slice(2)); S.convs.delete('g:' + k.slice(2)); if (S.conv === 'g:' + k.slice(2)) S.conv = ''; }
      drawAll(); }, e => { console.warn('groups', e); }));
  }
  function watchFriend(id) {
    if (S.unsub['f:' + id]) return;
    const cid = cidOf(id), key = 'd:' + id;
    S.convs.set(key, Object.assign(S.convs.get(key) || {}, { key, kind: 'dm', id, cid }));
    on('p:' + id, F.onSnapshot(F.doc(fs, 'presence', id), d => { S.pres[id] = d.exists() ? d.data() : {}; drawList(); if (S.conv === key) drawHead(); }, () => {}));
    on('f:' + id, F.onSnapshot(F.query(F.collection(fs, 'chats', cid, 'msgs'), F.orderBy('at', 'desc'), F.limit(1)), s => lastIn(key, s), () => {}));
    on('s:' + id, F.onSnapshot(F.collection(fs, 'chats', cid, 'state'), s => stateIn(key, s), () => {}));
    F.getDoc(F.doc(fs, 'profiles', id)).then(d => { if (d.exists()) { S.prof[id] = d.data(); drawList(); } }).catch(() => {});
  }
  function watchGroup(id) {
    const key = 'g:' + id; S.convs.set(key, Object.assign(S.convs.get(key) || {}, { key, kind: 'group', id }));
    if (S.unsub['g:' + id]) return;
    on('g:' + id, F.onSnapshot(F.query(F.collection(fs, 'groups', id, 'msgs'), F.orderBy('at', 'desc'), F.limit(1)), s => lastIn(key, s), () => {}));
    on('gs:' + id, F.onSnapshot(F.collection(fs, 'groups', id, 'state'), s => stateIn(key, s), () => {}));
  }
  const seenOnce = new Set();
  function lastIn(key, s) {
    const c = S.convs.get(key); if (!c) return; let m = null; s.forEach(d => m = Object.assign({ id: d.id }, d.data()));
    const prev = c.last; c.last = m; const t = m ? tsOf(m.at) || Date.now() : 0;
    if (m && prev && prev.id !== m.id && m.from !== uid() && !seenOnce.has(m.id)) { seenOnce.add(m.id); notifyMsg(c, m); }
    if (m && !prev) seenOnce.add(m.id);
    c.at = t; drawList(); drawBadges();
  }
  function stateIn(key, s) { const t = {}, r = {}; s.forEach(d => { const x = d.data(); if (d.id !== uid()) { t[d.id] = tsOf(x.typing); r[d.id] = tsOf(x.read); } }); S.typing[key] = t; S.reads[key] = r; if (S.conv === key) { drawTyping(); drawSeen(); } }
  const unread = c => { if (!c || !c.last || c.last.from === uid()) return 0; const r = readMap()[c.key] || 0; return (tsOf(c.last.at) || Date.now()) > r ? 1 : 0; };
  function notifyMsg(c, m) {
    if (S.conv === c.key && !document.hidden && isShown()) { markRead(); return; }
    const who = c.kind === 'dm' ? '\u200e@' + ((S.friends[c.id] || {}).username || '') : (m.name || '') + ' · ' + ((S.groups[c.id] || {}).name || 'مجموعة');
    const text = m.kind === 'invite' ? '🎮 دعوة للعب ' + gameName(m.game) : m.text;
    beep(); toast(who + ': ' + String(text).slice(0, 80));
    try { if (document.hidden && 'Notification' in window && Notification.permission === 'granted') { const n = new Notification(who, { body: String(text).slice(0, 140), silent: true, tag: c.key }); n.onclick = () => { window.focus(); location.hash = 'friends'; openConv(c.key); }; } } catch (e) {}
  }
  const isShown = () => !host.hidden && host.offsetParent !== null;

  /* ---------------- the list ---------------- */
  function convTitle(c) { return c.kind === 'dm' ? '\u200e@' + ((S.friends[c.id] || {}).username || '…') : ((S.groups[c.id] || {}).name || 'مجموعة'); }
  // the app's look (shell.js: Premium Community) draws its own pages from the same data; it hears every change here
  let notT = 0; const notify = () => { if (notT) return; notT = setTimeout(() => { notT = 0; for (const f of S.subs) { try { f(); } catch (e) {} } }, 60); };
  function drawList() {
    notify();
    const L = root.querySelector('#scList'), q = root.querySelector('#scQ').value.trim().toLowerCase();
    if (!uid()) { L.innerHTML = '<p class="sc-empty">سجّل دخولك عشان تشوف أصدقاءك ورسائلك.</p>'; return; }
    if (tab === 'chats') {
      const cs = [...S.convs.values()].filter(c => c.kind === 'group' || (S.friends[c.id] || {}).status === 'ok').filter(c => !q || convTitle(c).toLowerCase().includes(q))
        .sort((a, b) => (b.at || 0) - (a.at || 0) || convTitle(a).localeCompare(convTitle(b)));
      L.innerHTML = cs.map(c => { const u = unread(c), last = c.last, g = c.kind === 'group' ? S.groups[c.id] || {} : null;
        const pre = last ? (last.from === uid() ? 'أنت: ' : g ? (last.name || '') + ': ' : '') : '';
        const txt = last ? (last.kind === 'invite' ? '🎮 دعوة للعب ' + gameName(last.game) : last.text) : g ? (g.members || []).length + ' أعضاء' : statusOf(c.id);
        const live = liveCall(c);
        return `<button class="sc-item${S.conv === c.key ? ' on' : ''}${u ? ' unread' : ''}" data-c="${c.key}">${g ? `<span class="sc-av g" style="--h:${hue(c.id)}">${esc((g.name || '?')[0])}</span>` : av(convTitle(c), online(c.id) ? (playing(c.id) ? 'play' : 'onl') : '')}
          <span class="sc-t"><b>${esc(convTitle(c))}${live ? ' <i class="sc-live">🔊 ' + (live.data.in || []).length + '</i>' : ''}</b><small>${esc(pre)}${esc(String(txt || '').slice(0, 70))}</small></span>
          <span class="sc-r"><small>${last ? short(tsOf(last.at) || Date.now()) : ''}</small>${u ? '<i class="sc-dot"></i>' : ''}</span></button>`; }).join('')
        || '<p class="sc-empty">ما فيه محادثات للحين. ابدأ من تبويب الأصدقاء، أو سوّ مجموعة.</p>';
    } else {
      const all = Object.entries(S.friends), ins = all.filter(([, f]) => f.status === 'in'), outs = all.filter(([, f]) => f.status === 'out');
      const oks = all.filter(([, f]) => f.status === 'ok').filter(([, f]) => !q || (f.username || '').includes(q)).sort((a, b) => (online(b[0]) - online(a[0])) || (a[1].username || '').localeCompare(b[1].username || ''));
      const row = (id, f, acts) => `<div class="sc-item fr" data-f="${id}">${av(f.username, online(id) ? (playing(id) ? 'play' : 'onl') : '')}<span class="sc-t"><b>\u200e@${esc(f.username || '')}${S.prof[id] && S.prof[id].level ? ' <i class="sc-lv">' + S.prof[id].level + '</i>' : ''}</b><small>${esc(f.status === 'ok' ? statusOf(id) : f.status === 'in' ? 'يبغى يضيفك' : 'بانتظار موافقته')}</small></span><span class="sc-acts">${acts}</span></div>`;
      L.innerHTML = `<form class="sc-add" id="scAdd"><input id="scAddU" placeholder="أضف صديق باسم المستخدم" autocomplete="off" dir="ltr"><button class="sc-btn y">إضافة</button></form>`
        + (ins.length ? '<div class="sc-sec">طلبات صداقة</div>' + ins.map(([id, f]) => row(id, f, `<button class="sc-btn y" data-a="accept">قبول</button><button class="sc-btn" data-a="remove">رفض</button>`)).join('') : '')
        + `<div class="sc-sec">أصدقاؤك (${oks.length})${oks.length ? ' · متصل ' + oks.filter(([id]) => online(id)).length : ''}</div>`
        + (oks.map(([id, f]) => row(id, f, `<button class="sc-ic" data-a="chat" title="رسالة">💬</button><button class="sc-ic" data-a="call" title="مكالمة صوتية">📞</button><button class="sc-ic" data-a="more" title="المزيد">⋯</button>`)).join('') || '<p class="sc-empty">ما عندك أصدقاء للحين. أضفهم باسم المستخدم.</p>')
        + (outs.length ? '<div class="sc-sec">طلبات أرسلتها</div>' + outs.map(([id, f]) => row(id, f, `<button class="sc-btn" data-a="remove">إلغاء</button>`)).join('') : '');
      const form = L.querySelector('#scAdd'); form.onsubmit = e => { e.preventDefault(); addFriend(L.querySelector('#scAddU').value); };
    }
    L.querySelectorAll('[data-c]').forEach(b => b.onclick = () => openConv(b.dataset.c));
    L.querySelectorAll('.fr [data-a]').forEach(b => b.onclick = e => { e.stopPropagation(); const id = b.closest('[data-f]').dataset.f; friendAct(id, b.dataset.a, b); });
    L.querySelectorAll('.fr').forEach(r => r.ondblclick = () => { if ((S.friends[r.dataset.f] || {}).status === 'ok') openConv('d:' + r.dataset.f); });
  }
  function drawBadges() {
    const n = [...S.convs.values()].reduce((a, c) => a + unread(c), 0), req = Object.values(S.friends).filter(f => f.status === 'in').length;
    const n1 = root.querySelector('#scN1'), n2 = root.querySelector('#scN2'); n1.hidden = !n; n1.textContent = n; n2.hidden = !req; n2.textContent = req;
    const b = document.getElementById('frBadge'); if (b) { b.hidden = !(n + req); b.textContent = n + req; }
  }
  async function addFriend(raw) {
    const un = String(raw || '').trim().toLowerCase().replace(/^@/, ''); if (!/^[a-z0-9_.]{3,20}$/.test(un)) return toast('اكتب اسم المستخدم صح (حروف إنجليزية وأرقام)');
    try {
      const d = await F.getDoc(F.doc(fs, 'usernames', un)); if (!d.exists()) return toast('ما فيه لاعب بهالاسم');
      const them = d.data().uid; if (them === uid()) return toast('هذا أنت 🙂'); if (S.friends[them]) return toast(S.friends[them].status === 'ok' ? 'هو صديقك من قبل' : 'فيه طلب بينكم من قبل');
      const mine = await myUsername(); if (!mine) return toast('اختر اسم مستخدم لحسابك أول');
      const b = F.writeBatch(fs);
      b.set(F.doc(fs, 'users', uid(), 'friends', them), { username: un, status: 'out', at: F.serverTimestamp() });
      b.set(F.doc(fs, 'users', them, 'friends', uid()), { username: mine, status: 'in', at: F.serverTimestamp() });
      await b.commit(); toast('انرسل طلب الصداقة إلى @' + un); root.querySelector('#scAddU') && (root.querySelector('#scAddU').value = '');
    } catch (e) { toast('ما قدرنا نرسل الطلب'); console.warn(e); }
  }
  let myUn = '';
  async function myUsername() { if (myUn) return myUn; try { const d = await F.getDoc(F.doc(fs, 'users', uid())); myUn = (d.exists() && d.data().username) || ''; } catch (e) {} return myUn; }
  async function friendAct(id, a, el) {
    const f = S.friends[id] || {};
    if (a === 'chat') return openConv('d:' + id);
    if (a === 'call') return voiceStart('d:' + id);
    if (a === 'accept') { try { const b = F.writeBatch(fs); b.update(F.doc(fs, 'users', uid(), 'friends', id), { status: 'ok' }); b.update(F.doc(fs, 'users', id, 'friends', uid()), { status: 'ok' }); await b.commit(); toast('صرتوا أصدقاء مع @' + f.username); } catch (e) { toast('ما قدرنا نقبل الطلب'); } return; }
    if (a === 'remove') { if (f.status === 'ok' && !confirm('تحذف @' + f.username + ' من أصدقائك؟')) return;
      try { const b = F.writeBatch(fs); b.delete(F.doc(fs, 'users', uid(), 'friends', id)); b.delete(F.doc(fs, 'users', id, 'friends', uid())); await b.commit(); if (S.conv === 'd:' + id) { S.conv = ''; drawMain(); } } catch (e) { toast('ما قدرنا'); } return; }
    if (a === 'more') menu(el, [['💬 رسالة', () => openConv('d:' + id)], ['📞 مكالمة صوتية', () => voiceStart('d:' + id)], ['👥 مجموعة معه', () => groupDialog(null, [id])], ['🗑 حذف من الأصدقاء', () => friendAct(id, 'remove')]]);
  }

  /* ---------------- a conversation ---------------- */
  const msgCol = key => { const c = S.convs.get(key); return c.kind === 'dm' ? F.collection(fs, 'chats', c.cid, 'msgs') : F.collection(fs, 'groups', c.id, 'msgs'); };
  const stateDoc = key => { const c = S.convs.get(key); return c.kind === 'dm' ? F.doc(fs, 'chats', c.cid, 'state', uid()) : F.doc(fs, 'groups', c.id, 'state', uid()); };
  function openConv(key) {
    if (!S.convs.has(key)) return; S.conv = key; S.reply = null; S.edit = null;
    if (tab !== 'chats') { tab = 'chats'; root.querySelectorAll('.sc-tabs button').forEach(x => x.classList.toggle('on', x.dataset.t === 'chats')); }
    S.lim[key] = 40; listenMsgs(key); drawAll(); setTimeout(() => { const t = root.querySelector('#scText'); t && t.focus(); }, 30);
  }
  function listenMsgs(key) {
    on('m', F.onSnapshot(F.query(msgCol(key), F.orderBy('at', 'desc'), F.limit(S.lim[key])), s => {
      const arr = []; s.forEach(d => arr.push(Object.assign({ id: d.id, pend: d.metadata.hasPendingWrites }, d.data()))); arr.reverse();
      const box = root.querySelector('#scMsgs'); const atEnd = !box || box.scrollHeight - box.scrollTop - box.clientHeight < 80;
      S.msgs[key] = arr; S.more = s.size >= S.lim[key]; if (S.conv === key) { drawMsgs(atEnd); markRead(); } }, e => { console.warn('msgs', e); const b = root.querySelector('#scMsgs'); if (b) b.innerHTML = '<p class="sc-empty">ما قدرنا نجيب الرسائل.</p>'; }));
  }
  function markRead() { const key = S.conv, c = S.convs.get(key); if (!c || !isShown() || document.hidden) return;
    const t = c.last ? tsOf(c.last.at) || Date.now() : Date.now(); const before = readMap()[key] || 0; setRead(key, t); drawBadges(); if (t > before) { drawList(); F.setDoc(stateDoc(key), { read: F.serverTimestamp() }, { merge: true }).catch(() => {}); } }
  document.addEventListener('visibilitychange', () => { if (!document.hidden) markRead(); });
  new MutationObserver(() => { if (isShown()) markRead(); }).observe(host, { attributes: true, attributeFilter: ['hidden'] });
  function drawAll() { drawList(); drawMain(); drawBadges(); drawVoice(); drawDock(); }
  /* ---------------- friends & voice on the right of the store (shell.js makes #pgDockIn) ---------------- */
  let dockSig = '', dockKey = '';
  function drawDock() {
    const D = document.getElementById('pgDockIn'); if (!D) return;
    if (!D.dataset.sc) { D.dataset.sc = 1; D.innerHTML = `<button class="pd-new" id="pdNew" type="button">＋ إنشاء سيرفر</button><div id="pdV"></div><div class="pd-sec">الأصدقاء</div><div class="pd-fl" id="pdF"></div>
      <div class="pd-msg" id="pdM"></div><form class="pd-in" id="pdIn"><input id="pdT" maxlength="1000" autocomplete="off" placeholder="اكتب رسالة…"><button type="submit" title="إرسال">➤</button></form>`;
      D.querySelector('#pdNew').onclick = () => { if (!uid()) return toast('سجّل دخولك أول'); groupDialog(); };
      D.querySelector('#pdIn').onsubmit = async e => { e.preventDefault(); const t = D.querySelector('#pdT'), text = t.value.trim(), key = dockKey, c = S.convs.get(key); if (!text || !c) return;
        t.value = ''; try { const d = { from: uid(), text: text.slice(0, 1000), kind: 'text', at: F.serverTimestamp() }; if (c.kind === 'group') d.name = (await myUsername()) || myName(); await F.addDoc(msgCol(key), d); } catch (er) { t.value = text; toast('ما انرسلت: تأكد من الإنترنت'); } }; }
    const signed = !!uid(); D.classList.toggle('out', !signed);
    const oks = Object.entries(S.friends).filter(([, f]) => f.status === 'ok').sort((a, b) => (!!playing(b[0]) - !!playing(a[0])) || (online(b[0]) - online(a[0])) || (a[1].username || '').localeCompare(b[1].username || ''));
    const last = [...S.convs.values()].filter(c => c.last && (c.kind === 'group' || (S.friends[c.id] || {}).status === 'ok')).sort((a, b) => (b.at || 0) - (a.at || 0))[0];
    const cur = RTC.cur && RTC.cur.data ? RTC.cur : null, lv = RTC.levels ? RTC.levels() : {};
    const sig = JSON.stringify([signed, oks.map(([id, f]) => [id, f.username, statusOf(id)]), last && [last.key, last.last.id], cur && [cur.data.in, cur.muted, cur.deaf, cur.data.group], Object.keys(S.groups), Object.keys(lv).filter(k => lv[k] > .06)]);
    if (sig === dockSig) return; dockSig = sig;
    // the voice room: the call you're in, or your groups' rooms to join
    const V = D.querySelector('#pdV');
    if (!signed) V.innerHTML = '<p class="pg-empty">سجّل دخولك عشان تشوف أصدقاءك وتتكلم معهم.</p>';
    else if (cur) { const d = cur.data, names = d.names || {}, title = d.group ? ((S.groups[d.group] || {}).name || 'مجموعة') : 'مكالمة';
      V.innerHTML = `<div class="pd-vc"><div class="pd-vh"><b>🔊 ${esc(title)}</b><small>VOICE · ${(d.in || []).length}</small></div><div class="pd-vps">${(d.in || []).map(id => { const n = id === uid() ? 'أنت' : (names[id] || ''); const talk = (lv[id] || 0) > .06 && !(id === uid() && cur.muted);
        return `<span class="pd-vp${talk ? ' talk' : ''}">${av(n)}<i>${esc(n)}</i></span>`; }).join('')}</div>
        <div class="pd-vb"><button data-vb="mute" class="${cur.muted ? 'on' : ''}" title="المايك">${cur.muted ? '🔇' : '🎙'}</button><button data-vb="deaf" class="${cur.deaf ? 'on' : ''}" title="السماعة">${cur.deaf ? '🔕' : '🎧'}</button><button data-vb="dev" title="الإعدادات">⚙</button><button data-vb="leave" class="red" title="خروج">✆</button></div></div>`;
      V.querySelectorAll('[data-vb]').forEach(b => b.onclick = () => voiceAct(b.dataset.vb, b)); }
    else { const gs = Object.entries(S.groups); const live = RTC.groupCalls ? RTC.groupCalls() : {};
      V.innerHTML = gs.length ? `<div class="pd-vc"><div class="pd-vh"><b>غرف الصوت</b><small>VOICE ROOMS</small></div>${gs.map(([id, g]) => `<button class="pd-room" data-g="${esc(id)}"><span class="sc-av g" style="--h:${hue(id)}">${esc((g.name || '?')[0])}</span><b>${esc(g.name || 'مجموعة')}</b><small>${live[id] ? '🔊 ' + ((live[id].data || {}).in || []).length + ' داخل' : (g.members || []).length + ' أعضاء'}</small><i>دخول الصوت</i></button>`).join('')}</div>`
        : '<p class="pg-empty">ما عندك سيرفرات للحين. سوّ واحد وادعُ أصدقاءك.</p>';
      V.querySelectorAll('[data-g]').forEach(b => b.onclick = () => voiceStart('g:' + b.dataset.g)); }
    // friends: playing first, then online, then the rest
    const FL = D.querySelector('#pdF');
    FL.innerHTML = !signed ? '' : oks.length ? oks.map(([id, f]) => { const p = playing(id), o = online(id);
      return `<button class="pd-fr" data-f="${esc(id)}">${av(f.username, o ? (p ? 'play' : 'onl') : '')}<span><b>${esc(f.username || '')}</b><small class="${p ? 'p' : o ? 'o' : ''}">${esc(p ? 'يلعب ' + gameName(p) : o ? 'متصل' : 'غير متصل')}</small></span></button>`; }).join('')
      : '<p class="pg-empty">أضف أصدقاء من صفحة المجتمعات.</p>';
    FL.querySelectorAll('[data-f]').forEach(b => b.onclick = () => { location.hash = 'friends'; openConv('d:' + b.dataset.f); });
    // the latest message, and a box to answer it
    const M = D.querySelector('#pdM'), form = D.querySelector('#pdIn');
    dockKey = last ? last.key : ''; form.hidden = !last;
    M.innerHTML = last ? `<button class="pd-lm"><b>${esc(convTitle(last).replace('\u200e@', ''))}</b><span>${esc(last.last.from === uid() ? 'أنت: ' : last.kind === 'group' && last.last.name ? last.last.name + ': ' : '')}${esc(String(last.last.kind === 'invite' ? '🎮 دعوة للعب ' + gameName(last.last.game) : last.last.text || '').slice(0, 90))}</span><small>${short(tsOf(last.last.at) || Date.now())}</small></button>` : '';
    const lm = M.querySelector('.pd-lm'); if (lm) lm.onclick = () => { location.hash = 'friends'; openConv(last.key); };
    D.querySelector('#pdT').placeholder = last ? 'رد على ' + convTitle(last).replace('\u200e@', '') + '…' : 'اكتب رسالة…';
  }
  setInterval(drawDock, 1000);
  function drawMain() {
    const M = root.querySelector('#scMain'), c = S.convs.get(S.conv);
    if (!c) { M.innerHTML = `<div class="sc-hello"><div class="sc-big">💬</div><h3>رسائلك</h3><p>اختر محادثة من القائمة، أو سوّ مجموعة لأصحابك فيها دردشة وغرفة صوتية.</p><button class="sc-btn y" id="scHelloG">＋ مجموعة جديدة</button></div>`;
      M.querySelector('#scHelloG').onclick = () => groupDialog(); off('m'); return; }
    M.innerHTML = `<div class="sc-head" id="scHead"></div><div class="sc-msgs" id="scMsgs"><p class="sc-empty">…</p></div><button class="sc-down" id="scDown" hidden>⬇ رسائل جديدة</button>
      <div class="sc-typing" id="scTyping"></div>
      <div class="sc-comp"><div class="sc-rep" id="scRep" hidden></div><div class="sc-row"><button class="sc-ic" id="scEmo" title="إيموجي">🙂</button><textarea id="scText" rows="1" maxlength="1000" placeholder="اكتب رسالة… (Enter للإرسال، Shift+Enter لسطر جديد)"></textarea><button class="sc-send" id="scSend" title="إرسال">➤</button></div></div>`;
    drawHead(); drawMsgs(true);
    const ta = M.querySelector('#scText'), box = M.querySelector('#scMsgs');
    ta.oninput = () => { ta.style.height = 'auto'; ta.style.height = Math.min(160, ta.scrollHeight) + 'px'; typingPing(); };
    ta.onkeydown = e => { if (e.key === 'Enter' && !e.shiftKey && !e.isComposing) { e.preventDefault(); send(); } else if (e.key === 'Escape') { S.reply = null; S.edit = null; drawRep(); ta.value = ''; }
      else if (e.key === 'ArrowUp' && !ta.value) { const mine = (S.msgs[S.conv] || []).filter(m => m.from === uid() && m.kind !== 'invite').pop(); if (mine) { e.preventDefault(); startEdit(mine); } } };
    M.querySelector('#scSend').onclick = send;
    M.querySelector('#scEmo').onclick = e => emoji(e.currentTarget);
    box.onscroll = () => { M.querySelector('#scDown').hidden = box.scrollHeight - box.scrollTop - box.clientHeight < 120;
      if (box.scrollTop < 40 && S.more && !S.loading) { S.loading = true; S.keep = box.scrollHeight - box.scrollTop; S.lim[S.conv] += 40; listenMsgs(S.conv); setTimeout(() => S.loading = false, 600); } };
    M.querySelector('#scDown').onclick = () => { box.scrollTop = box.scrollHeight; };
  }
  function drawHead() {
    const h = root.querySelector('#scHead'), c = S.convs.get(S.conv); if (!h || !c) return;
    const live = liveCall(c), inCall = RTC.cur && live && RTC.cur.id === live.id;
    if (c.kind === 'dm') { const f = S.friends[c.id] || {};
      h.innerHTML = `${av(f.username, online(c.id) ? (playing(c.id) ? 'play' : 'onl') : '')}<span class="sc-t"><b>\u200e@${esc(f.username || '')}</b><small>${esc(statusOf(c.id))}</small></span>
        <button class="sc-ic" data-h="call" title="مكالمة صوتية">📞</button><button class="sc-ic" data-h="invite" title="ادعه يلعب معك">🎮</button><button class="sc-ic" data-h="more" title="المزيد">⋯</button>`;
    } else { const g = S.groups[c.id] || {}, names = g.names || {};
      h.innerHTML = `<span class="sc-av g" style="--h:${hue(c.id)}">${esc((g.name || '?')[0])}</span><span class="sc-t"><b>${esc(g.name || '')}</b><small>${(g.members || []).map(m => m === uid() ? 'أنت' : '\u200e@' + (names[m] || '')).join('، ')}</small></span>
        ${live ? `<span class="sc-livep">🔊 ${(live.data.in || []).map(m => esc(m === uid() ? 'أنت' : '\u200e@' + (names[m] || ''))).join('، ')}</span>` : ''}
        <button class="sc-btn ${inCall ? '' : 'y'}" data-h="call">${inCall ? 'في الغرفة الصوتية' : live ? '🔊 انضم للصوت' : '🔊 غرفة صوتية'}</button><button class="sc-ic" data-h="invite" title="ادعهم يلعبون معك">🎮</button><button class="sc-ic" data-h="more" title="إعدادات المجموعة">⚙</button>`; }
    h.querySelectorAll('[data-h]').forEach(b => b.onclick = () => { const a = b.dataset.h;
      if (a === 'call') voiceStart(S.conv);
      else if (a === 'invite') inviteDialog(b);
      else if (a === 'more') c.kind === 'dm' ? friendAct(c.id, 'more', b) : groupDialog(c.id); });
  }
  function drawMsgs(toEnd) {
    const box = root.querySelector('#scMsgs'), key = S.conv, c = S.convs.get(key); if (!box || !c) return;
    const L = S.msgs[key]; if (!L) return;
    const rm = readMap()[key + ':seenLine'] || 0; let html = S.more ? '<div class="sc-old-l">… اسحب لفوق عشان الرسائل الأقدم</div>' : '<div class="sc-start">بداية المحادثة' + (c.kind === 'group' ? ' في ' + esc((S.groups[c.id] || {}).name || '') : ' مع @' + esc((S.friends[c.id] || {}).username || '')) + '</div>';
    let prev = null, prevDay = '';
    const names = c.kind === 'group' ? (S.groups[c.id] || {}).names || {} : {};
    for (const m of L) {
      const t = tsOf(m.at) || Date.now(), day = dayName(t), mine = m.from === uid();
      if (day !== prevDay) { html += `<div class="sc-day"><span>${day}</span></div>`; prevDay = day; prev = null; }
      const cont = prev && prev.from === m.from && t - (tsOf(prev.at) || t) < 5 * 60000 && !m.reply;
      const who = mine ? 'أنت' : c.kind === 'dm' ? '\u200e@' + ((S.friends[c.id] || {}).username || '') : '\u200e@' + (m.name || names[m.from] || '');
      let body;
      if (m.kind === 'invite') body = `<div class="sc-inv"><b>🎮 ${esc(gameName(m.game))}</b><small>${mine ? 'دعوتهم يلعبون معك' : esc(who) + ' يدعوك تلعب معه'}</small>${mine ? '' : `<button class="sc-btn y" data-play="${esc(m.game)}">العب</button>`}</div>`;
      else body = `${m.reply ? `<div class="sc-q" data-j="${esc(m.reply.id)}"><b>${esc(m.reply.from === uid() ? 'أنت' : '\u200e@' + (m.reply.name || ''))}</b>${esc(String(m.reply.text || '').slice(0, 120))}</div>` : ''}<div class="sc-tx${emojiOnly(m.text || '') ? ' emo' : ''}">${linkify(m.text || '')}</div>`;
      html += `<div class="sc-m${mine ? ' me' : ''}${cont ? ' cont' : ''}${m.pend ? ' pend' : ''}" data-m="${m.id}">${!mine && !cont ? av(who) : '<span class="sc-avs"></span>'}<div class="sc-bub">${!mine && !cont && c.kind === 'group' ? `<span class="sc-who" style="--h:${hue(who)}">${esc(who)}</span>` : ''}${body}<span class="sc-meta">${m.edited ? 'معدّلة · ' : ''}${m.pend ? '…' : clock(t)}</span></div><span class="sc-acts2"><button data-x="reply" title="رد">↩</button>${mine && m.kind !== 'invite' ? '<button data-x="edit" title="تعديل">✎</button>' : ''}<button data-x="copy" title="نسخ">⧉</button>${mine ? '<button data-x="del" title="حذف">🗑</button>' : ''}</span></div>`;
      prev = m;
    }
    if (!L.length) html += '<p class="sc-empty">قل هلا 👋</p>';
    html += '<div class="sc-seen" id="scSeen"></div>';
    box.innerHTML = html; drawSeen();
    if (S.keep) { box.scrollTop = box.scrollHeight - S.keep; S.keep = 0; } else if (toEnd) box.scrollTop = box.scrollHeight;
    else root.querySelector('#scDown').hidden = false;
    box.querySelectorAll('[data-m] [data-x]').forEach(b => b.onclick = () => { const m = (S.msgs[key] || []).find(x => x.id === b.closest('[data-m]').dataset.m); if (m) msgAct(m, b.dataset.x); });
    box.querySelectorAll('[data-j]').forEach(q => q.onclick = () => { const el = box.querySelector(`[data-m="${CSS.escape(q.dataset.j)}"]`); if (el) { el.scrollIntoView({ block: 'center', behavior: 'smooth' }); el.classList.add('hl'); setTimeout(() => el.classList.remove('hl'), 1400); } });
    box.querySelectorAll('[data-play]').forEach(b => b.onclick = () => { location.hash = b.dataset.play; });
  }
  function drawSeen() { const el = root.querySelector('#scSeen'), key = S.conv, c = S.convs.get(key); if (!el || !c) return; const L = S.msgs[key] || [], lastMine = [...L].reverse().find(m => m.from === uid());
    if (!lastMine || L[L.length - 1] !== lastMine) { el.textContent = ''; return; }
    const t = tsOf(lastMine.at), r = S.reads[key] || {}; const who = Object.entries(r).filter(([, x]) => x >= t).map(([id]) => id);
    el.textContent = !t ? 'يرسل…' : c.kind === 'dm' ? (who.length ? '✓✓ شافها' : '✓ وصلت') : who.length ? '✓✓ شافها ' + who.map(id => '\u200e@' + (((S.groups[c.id] || {}).names || {})[id] || '')).join('، ') : '✓ وصلت'; }
  function drawTyping() { const el = root.querySelector('#scTyping'), key = S.conv, c = S.convs.get(key); if (!el || !c) return; const T = S.typing[key] || {}, now = Date.now();
    const who = Object.entries(T).filter(([id, t]) => id !== uid() && now - t < 6000).map(([id]) => c.kind === 'dm' ? '\u200e@' + ((S.friends[c.id] || {}).username || '') : '\u200e@' + (((S.groups[c.id] || {}).names || {})[id] || ''));
    el.innerHTML = who.length ? `<span class="sc-dots"><i></i><i></i><i></i></span> ${esc(who.join('، '))} ${who.length > 1 ? 'يكتبون' : 'يكتب'}…` : ''; }
  setInterval(drawTyping, 2000);
  let lastPing = 0; function typingPing() { const now = Date.now(); if (now - lastPing < 3000 || !S.conv) return; lastPing = now; F.setDoc(stateDoc(S.conv), { typing: F.serverTimestamp() }, { merge: true }).catch(() => {}); }
  function drawRep() { const el = root.querySelector('#scRep'); if (!el) return; const r = S.edit || S.reply;
    el.hidden = !r; if (!r) return; el.innerHTML = `<span>${S.edit ? '✎ تعديل رسالتك' : '↩ رد على ' + esc(r.from === uid() ? 'نفسك' : '\u200e@' + (r.name || ''))}: <i>${esc(String(r.text || '').slice(0, 90))}</i></span><button class="sc-ic" title="إلغاء">✕</button>`;
    el.querySelector('button').onclick = () => { if (S.edit) root.querySelector('#scText').value = ''; S.reply = null; S.edit = null; drawRep(); }; }
  function nameOf(m) { const c = S.convs.get(S.conv); return m.from === uid() ? myName() : c.kind === 'dm' ? (S.friends[c.id] || {}).username || '' : m.name || ((S.groups[c.id] || {}).names || {})[m.from] || ''; }
  function startEdit(m) { S.edit = m; S.reply = null; const ta = root.querySelector('#scText'); ta.value = m.text; ta.focus(); ta.oninput(); drawRep(); }
  async function msgAct(m, a) {
    if (a === 'reply') { S.reply = { id: m.id, from: m.from, name: nameOf(m), text: m.kind === 'invite' ? '🎮 ' + gameName(m.game) : m.text }; S.edit = null; drawRep(); root.querySelector('#scText').focus(); }
    else if (a === 'edit') startEdit(m);
    else if (a === 'copy') { try { await navigator.clipboard.writeText(m.text || ''); toast('انسخت'); } catch (e) {} }
    else if (a === 'del') { if (!confirm('تحذف الرسالة عند الكل؟')) return; try { await F.deleteDoc(F.doc(msgCol(S.conv), m.id)); } catch (e) { toast('ما قدرنا نحذفها'); } }
  }
  async function send() {
    const ta = root.querySelector('#scText'), text = ta.value.replace(/\s+$/, '').replace(/^\s+/, ''), key = S.conv, c = S.convs.get(key); if (!text || !c) return;
    if (text.length > 1000) return toast('الرسالة أطول من 1000 حرف');
    ta.value = ''; ta.style.height = 'auto';
    try {
      if (S.edit) { const m = S.edit; S.edit = null; drawRep(); if (text !== m.text) await F.updateDoc(F.doc(msgCol(key), m.id), { text, edited: true }); return; }
      const d = { from: uid(), text, kind: 'text', at: F.serverTimestamp() };
      if (S.reply) { d.reply = { id: S.reply.id, from: S.reply.from, name: String(S.reply.name || '').slice(0, 32), text: String(S.reply.text || '').slice(0, 140) }; S.reply = null; drawRep(); }
      if (c.kind === 'group') d.name = (await myUsername()) || myName();
      await F.addDoc(msgCol(key), d);
    } catch (e) { toast('ما انرسلت: تأكد من الإنترنت'); ta.value = text; console.warn(e); }
  }
  async function sendInvite(game) { const c = S.convs.get(S.conv); if (!c || !game) return; const d = { from: uid(), text: 'invite', kind: 'invite', game, at: F.serverTimestamp() };
    if (c.kind === 'group') d.name = (await myUsername()) || myName(); try { await F.addDoc(msgCol(S.conv), d); } catch (e) { toast('ما انرسلت الدعوة'); } }
  async function inviteDialog(el) {   // the game you're playing first, then your installed games
    const list = [], PSa = window.premiumStudio;
    try { const run = PSa && PSa.getRunning ? await PSa.getRunning() : {}; for (const r of Object.values(run || {})) if (r.game && !list.some(x => x[0] === r.game)) list.push([r.game, (r.name || gameName(r.game)) + ' (شغالة)']); } catch (e) {}
    try { const ins = PSa && PSa.getInstalled ? await PSa.getInstalled() : {}; for (const g of Object.values(ins || {})) { const id = g.game || ''; if (id && !list.some(x => x[0] === id)) list.push([id, g.name || gameName(id)]); } } catch (e) {}
    if (!list.length) for (const id of ['blockfall-pge', 'last-recording-cpp']) list.push([id, gameName(id)]);
    menu(el, list.slice(0, 12).map(([id, n]) => ['🎮 ' + n, () => sendInvite(id)]));
  }

  /* ---------------- groups ---------------- */
  function groupDialog(gid, pre) {
    const g = gid ? S.groups[gid] : null, isOwner = g && g.owner === uid();
    const fr = Object.entries(S.friends).filter(([, f]) => f.status === 'ok');
    const box = modal(`<h3>${g ? 'إعدادات المجموعة' : 'مجموعة جديدة'}</h3>
      <label class="sc-lab">اسم المجموعة<input id="gN" maxlength="40" value="${esc(g ? g.name : '')}" ${g && !isOwner ? 'disabled' : ''} placeholder="مثلاً: شلة BLOCK I"></label>
      ${g ? `<div class="sc-lab">الأعضاء (${g.members.length}/20)</div><div class="sc-mem">${g.members.map(m => `<div>${av(g.names[m] || '?')}<span>${m === uid() ? 'أنت' : '\u200e@' + esc(g.names[m] || '')}${m === g.owner ? ' <i class="sc-lv">المالك</i>' : ''}</span>${isOwner && m !== uid() ? `<button class="sc-btn" data-kick="${m}">إخراج</button>` : ''}</div>`).join('')}</div>` : ''}
      <div class="sc-lab">${g ? 'أضف أصدقاء' : 'اختر الأعضاء من أصدقائك'}</div>
      <div class="sc-pick">${fr.filter(([id]) => !g || !g.members.includes(id)).map(([id, f]) => `<label><input type="checkbox" value="${id}" ${(pre || []).includes(id) ? 'checked' : ''}>${av(f.username)}<span>\u200e@${esc(f.username)}</span></label>`).join('') || '<p class="sc-empty">كل أصدقائك فيها.</p>'}</div>
      <div class="sc-mbtns">${g ? (isOwner ? '<button class="sc-btn bad" id="gDel">حذف المجموعة</button>' : '<button class="sc-btn bad" id="gLeave">اطلع من المجموعة</button>') : ''}<span style="flex:1"></span><button class="sc-btn" id="gX">إلغاء</button><button class="sc-btn y" id="gOk">${g ? 'حفظ' : 'سوّ المجموعة'}</button></div>`);
    const picked = () => [...box.querySelectorAll('.sc-pick input:checked')].map(i => i.value);
    box.querySelector('#gX').onclick = () => box.close();
    box.querySelectorAll('[data-kick]').forEach(b => b.onclick = async () => { const m = b.dataset.kick; if (!confirm('تخرج @' + g.names[m] + ' من المجموعة؟')) return;
      try { await F.updateDoc(F.doc(fs, 'groups', gid), { members: g.members.filter(x => x !== m) }); box.close(); } catch (e) { toast('ما قدرنا'); } });
    const del = box.querySelector('#gDel'); if (del) del.onclick = async () => { if (!confirm('تحذف المجموعة ورسائلها عند الكل؟')) return; try { await F.deleteDoc(F.doc(fs, 'groups', gid)); box.close(); S.conv = ''; drawAll(); } catch (e) { toast('ما قدرنا'); } };
    const lv = box.querySelector('#gLeave'); if (lv) lv.onclick = async () => { if (!confirm('تطلع من المجموعة؟')) return; try { await F.updateDoc(F.doc(fs, 'groups', gid), { members: g.members.filter(x => x !== uid()) }); box.close(); S.conv = ''; drawAll(); } catch (e) { toast('ما قدرنا'); } };
    box.querySelector('#gOk').onclick = async () => {
      const name = box.querySelector('#gN').value.trim(), add = picked();
      try {
        if (!g) {
          if (!name) return toast('اكتب اسم المجموعة'); if (!add.length) return toast('اختر صديق واحد على الأقل'); if (add.length > 19) return toast('المجموعة 20 عضو بالكثير');
          const names = { [uid()]: (await myUsername()) || myName() }; for (const id of add.slice(0, 9)) names[id] = S.friends[id].username;
          // the database checks each friend: up to 9 at once, the rest join one by one right after
          const first = add.slice(0, 9), rest = add.slice(9); const ref = F.doc(F.collection(fs, 'groups'));
          await F.setDoc(ref, { name, owner: uid(), members: [uid(), ...first], names, color: hue(name), at: F.serverTimestamp() });
          let mem = [uid(), ...first]; for (const id of rest) { mem = [...mem, id]; await F.updateDoc(ref, { members: mem, [`names.${id}`]: S.friends[id].username, added: id }); }
          box.close(); watchGroup(ref.id); S.groups[ref.id] = { name, owner: uid(), members: mem, names }; openConv('g:' + ref.id); toast('صارت المجموعة «' + name + '» جاهزة');
        } else {
          if (isOwner && name && name !== g.name) await F.updateDoc(F.doc(fs, 'groups', gid), { name });
          if (g.members.length + add.length > 20) return toast('المجموعة 20 عضو بالكثير');
          for (const id of add) await F.updateDoc(F.doc(fs, 'groups', gid), { members: [...(S.groups[gid] || g).members, id], [`names.${id}`]: S.friends[id].username, added: id });
          box.close(); if (add.length) toast('انضافوا للمجموعة');
        }
      } catch (e) { console.warn(e); toast('ما قدرنا نحفظ المجموعة'); }
    };
  }

  /* ---------------- voice ---------------- */
  const liveCall = c => { const calls = RTC.groupCalls ? RTC.groupCalls() : {}; if (c.kind === 'group') return calls[c.id] || (RTC.cur && RTC.cur.data && RTC.cur.data.group === c.id ? RTC.cur : null);
    return RTC.cur && RTC.cur.data && RTC.cur.data.kind === 'voice' && (RTC.cur.data.members || []).includes(c.id) ? RTC.cur : null; };
  async function voiceStart(key) {
    const c = S.convs.get(key); if (!c) return;
    if (c.kind === 'dm') { const f = S.friends[c.id] || {}; if (RTC.cur && RTC.cur.data.kind === 'voice' && (RTC.cur.data.members || []).includes(c.id)) return; await RTC.start('voice', [c.id], { [c.id]: f.username }); return; }
    const g = S.groups[c.id]; if (!g) return; const live = (RTC.groupCalls ? RTC.groupCalls() : {})[c.id];
    if (RTC.cur && RTC.cur.data && RTC.cur.data.group === c.id) return;
    if (live) await RTC.join(live.id); else await RTC.start('group', g.members.filter(m => m !== uid()), g.names, { group: c.id });
  }
  let voiceSig = '';
  function drawVoice() {
    const V = root.querySelector('#scVoice'), cur = RTC.cur;
    const show = !!(cur && cur.data);
    V.hidden = !show; bar.hidden = !show || isShown();
    if (!show) { V.innerHTML = ''; bar.innerHTML = ''; voiceSig = ''; return; }
    const d = cur.data, names = d.names || {}, lv = RTC.levels ? RTC.levels() : {}, q = RTC.quality ? RTC.quality() : {};
    // who is talking changes many times a second: only those rings move (the buttons stay put under the mouse)
    const sig = JSON.stringify([d.in, d.members, d.group, cur.muted, cur.deaf, q, RTC.connState ? RTC.connState() : '', (S.groups[d.group] || {}).name]);
    if (sig === voiceSig) { V.querySelectorAll('[data-v]').forEach(el => { const id = el.dataset.v; el.classList.toggle('talk', (lv[id] || 0) > .06 && !(id === uid() && cur.muted)); }); return; }
    voiceSig = sig;
    const title = d.group ? '🔊 ' + ((S.groups[d.group] || {}).name || 'مجموعة') : d.kind === 'remote' ? '🖥 اللعب عن بعد' : '📞 مكالمة';
    const ppl = (d.in || []).map(id => { const n = id === uid() ? 'أنت' : '\u200e@' + (names[id] || ''), talk = (lv[id] || 0) > .06 && !(id === uid() && cur.muted);
      return `<div class="sc-vp${talk ? ' talk' : ''}" data-v="${id}">${av(names[id] || n)}<span>${esc(n)}${id === uid() && cur.muted ? ' 🔇' : ''}${q[id] === 'bad' ? ' <i title="الاتصال ضعيف">📶</i>' : ''}</span>${id !== uid() ? `<input type="range" min="0" max="200" value="${Math.round((RTC.volume ? RTC.volume(id) : 1) * 100)}" title="الصوت" data-vol="${id}">` : ''}</div>`; }).join('');
    const waiting = (d.members || []).length - (d.in || []).length;
    V.innerHTML = `<div class="sc-vh"><b>${esc(title)}</b><small>${(d.in || []).length} في الصوت${waiting > 0 && !d.group ? ' · يرن…' : ''}${RTC.connState ? ' · ' + esc(RTC.connState()) : ''}</small></div><div class="sc-vps">${ppl}</div>
      <div class="sc-vb"><button class="sc-ic${cur.muted ? ' on' : ''}" data-vb="mute" title="المايك (Ctrl+Shift+M)">${cur.muted ? '🔇' : '🎙'}</button><button class="sc-ic${cur.deaf ? ' on' : ''}" data-vb="deaf" title="السماعة">${cur.deaf ? '🔕' : '🎧'}</button><button class="sc-ic" data-vb="dev" title="المايك والسماعة">⚙</button><button class="sc-btn bad" data-vb="leave">طلوع</button></div>`;
    bar.innerHTML = `<button class="sc-bar-t" data-vb="open">${esc(title)} · ${(d.in || []).length}</button><button class="sc-ic${cur.muted ? ' on' : ''}" data-vb="mute">${cur.muted ? '🔇' : '🎙'}</button><button class="sc-ic${cur.deaf ? ' on' : ''}" data-vb="deaf">${cur.deaf ? '🔕' : '🎧'}</button><button class="sc-btn bad" data-vb="leave">طلوع</button>`;
    for (const el of [V, bar]) { el.querySelectorAll('[data-vb]').forEach(b => b.onclick = () => voiceAct(b.dataset.vb, b));
      el.querySelectorAll('[data-vol]').forEach(r => r.oninput = () => RTC.setVolume && RTC.setVolume(r.dataset.vol, r.value / 100)); }
  }
  async function voiceAct(a, el) {
    if (a === 'mute') RTC.mute(); else if (a === 'deaf') RTC.deafen && RTC.deafen(); else if (a === 'leave') RTC.leave();
    else if (a === 'open') { location.hash = 'friends'; const d = RTC.cur && RTC.cur.data; if (d && d.group) openConv('g:' + d.group); }
    else if (a === 'dev') { let ins = [], outs = []; try { const ds = await navigator.mediaDevices.enumerateDevices(); ins = ds.filter(x => x.kind === 'audioinput'); outs = ds.filter(x => x.kind === 'audiooutput'); } catch (e) {}
      const cur = RTC.devices ? RTC.devices() : {};
      const box = modal(`<h3>المايك والسماعة</h3><label class="sc-lab">المايك<select id="dIn">${ins.map(x => `<option value="${esc(x.deviceId)}" ${x.deviceId === cur.input ? 'selected' : ''}>${esc(x.label || 'مايك')}</option>`).join('')}</select></label>
        <label class="sc-lab">السماعة<select id="dOut">${outs.map(x => `<option value="${esc(x.deviceId)}" ${x.deviceId === cur.output ? 'selected' : ''}>${esc(x.label || 'سماعة')}</option>`).join('')}</select></label>
        <label class="sc-chk"><input type="checkbox" id="dNs" ${cur.noise !== false ? 'checked' : ''}> تنقية الصوت من الضجة والصدى</label>
        <div class="sc-meter"><i id="dLv"></i></div><small class="muted">تكلم: الشريط يتحرك مع صوتك.</small>
        <div class="sc-mbtns"><span style="flex:1"></span><button class="sc-btn y" id="dOk">تم</button></div>`);
      const t = setInterval(() => { const l = (RTC.levels ? RTC.levels() : {})[uid()] || 0; const i = box.querySelector('#dLv'); if (i) i.style.width = Math.min(100, l * 220) + '%'; }, 80);
      box.onclose = () => clearInterval(t);
      box.querySelector('#dOk').onclick = async () => { try { await RTC.setDevices({ input: box.querySelector('#dIn').value, output: box.querySelector('#dOut').value, noise: box.querySelector('#dNs').checked }); } catch (e) {} box.close(); }; }
    drawVoice();
  }
  setInterval(() => { if (RTC.cur) { drawVoice(); } }, 250);
  RTC.addListener(() => { drawVoice(); drawList(); if (S.conv) drawHead(); });
  addEventListener('keydown', e => { if (e.ctrlKey && e.shiftKey && (e.key === 'M' || e.key === 'm') && RTC.cur) { e.preventDefault(); RTC.mute(); drawVoice(); } });

  /* ---------------- small pieces ---------------- */
  function menu(el, items) {
    document.querySelectorAll('.sc-menu').forEach(m => m.remove());
    const m = document.createElement('div'); m.className = 'sc-menu'; m.innerHTML = items.map((x, i) => `<button data-i="${i}">${esc(x[0])}</button>`).join('');
    document.body.appendChild(m); const r = el.getBoundingClientRect(); m.style.top = Math.min(innerHeight - m.offsetHeight - 8, r.bottom + 4) + 'px'; m.style.left = Math.max(8, Math.min(innerWidth - m.offsetWidth - 8, r.left)) + 'px';
    m.querySelectorAll('button').forEach(b => b.onclick = () => { m.remove(); items[+b.dataset.i][1](); });
    setTimeout(() => addEventListener('pointerdown', function h(e) { if (!m.contains(e.target)) { m.remove(); removeEventListener('pointerdown', h); } }), 0);
  }
  function emoji(el) { const E = ['😀', '😂', '🤣', '😍', '😎', '🤔', '😅', '😭', '😡', '👍', '👎', '👏', '🙏', '🔥', '❤️', '💯', '🎮', '🏆', '⚔️', '🎉', '👋', '✅', '❌', '⭐'];
    document.querySelectorAll('.sc-menu').forEach(m => m.remove()); const m = document.createElement('div'); m.className = 'sc-menu emo'; m.innerHTML = E.map(x => `<button>${x}</button>`).join('');
    document.body.appendChild(m); const r = el.getBoundingClientRect(); m.style.top = (r.top - m.offsetHeight - 6) + 'px'; m.style.left = Math.max(8, r.left - 4) + 'px';
    m.querySelectorAll('button').forEach(b => b.onclick = () => { const ta = root.querySelector('#scText'); const p = ta.selectionStart || ta.value.length; ta.value = ta.value.slice(0, p) + b.textContent + ta.value.slice(p); ta.focus(); ta.selectionStart = ta.selectionEnd = p + b.textContent.length; m.remove(); });
    setTimeout(() => addEventListener('pointerdown', function h(e) { if (!m.contains(e.target)) { m.remove(); removeEventListener('pointerdown', h); } }), 0); }
  function modal(html) { const d = document.createElement('dialog'); d.className = 'sc-modal'; d.innerHTML = html; document.body.appendChild(d); d.addEventListener('close', () => { try { d.onclose && d.onclose(); } catch (e) {} d.remove(); }); d.showModal(); return d; }

  // who is signed in can change: start again for the new account
  setInterval(start, 1500); start();
  try { if ('Notification' in window && Notification.permission === 'default') setTimeout(() => Notification.requestPermission().catch(() => {}), 8000); } catch (e) {}
  S.api = { openConv, friendAct, addFriend, groupDialog, voiceStart, voiceAct, av, root, RTC, F, fs, uid, myName, myUsername, toast, esc, lastSeen, gameName, tsOf, convTitle };
  notify();
  return S;
}

const CSS = `
body.soc-on section[data-view="friends"] > .sec-h{margin-bottom:12px}
#social{display:grid;grid-template-columns:minmax(260px,340px) minmax(0,1fr);grid-template-rows:minmax(0,1fr) auto;height:calc(100vh - 190px);min-height:480px;border:1px solid var(--line);background:var(--deck)}
#social .sc-old{grid-column:1/-1;border-top:1px solid var(--line);padding:6px 12px}
#social .sc-old #scOld{padding:12px 0;max-height:50vh;overflow:auto}
.sc-link{background:none;border:0;color:var(--muted);font-size:13px;padding:4px 0}.sc-link:hover{color:var(--text)}
.sc-side{display:flex;flex-direction:column;min-height:0;border-left:1px solid var(--line);background:var(--ink)}
.sc-tabs{display:flex;border-bottom:1px solid var(--line)}
.sc-tabs button{flex:1;background:none;border:0;padding:12px;font-weight:600;color:var(--muted);border-bottom:2px solid transparent;position:relative}
.sc-tabs button.on{color:var(--text);border-bottom-color:var(--yellow)}
.sc-n{display:inline-grid;place-items:center;min-width:18px;height:18px;padding:0 5px;margin-inline-start:6px;border-radius:9px;background:var(--yellow);color:#000;font:700 11px/1 var(--body);font-style:normal}
.sc-tools{display:flex;gap:8px;padding:10px}
.sc-tools input,.sc-add input,.sc-lab input,.sc-lab select{flex:1;min-width:0;background:var(--deck2);border:1px solid var(--line);color:var(--text);padding:8px 10px;font:inherit}
.sc-btn{background:var(--deck2);border:1px solid var(--line);padding:7px 12px;font-size:13.5px;white-space:nowrap}
.sc-btn:hover{border-color:var(--yellow)}.sc-btn.y{background:var(--yellow);color:#000;border-color:var(--yellow);font-weight:700}.sc-btn.bad{color:#ffb4ad;border-color:#6b2a2a}
.sc-ic{background:none;border:1px solid transparent;width:34px;height:34px;display:inline-grid;place-items:center;font-size:16px;border-radius:6px;flex:none}
.sc-ic:hover{background:var(--deck2);border-color:var(--line)}.sc-ic.on{background:#5a1f1f;border-color:#8a3030}
.sc-list{flex:1;overflow:auto;padding:0 6px 8px}
.sc-sec{font-size:12px;color:var(--muted);padding:12px 8px 6px;letter-spacing:.02em}
.sc-item{display:flex;align-items:center;gap:10px;width:100%;text-align:start;background:none;border:1px solid transparent;padding:8px;border-radius:8px;color:inherit}
.sc-item:hover{background:var(--deck2)}.sc-item.on{background:var(--deck2);border-color:var(--line)}
.sc-item.unread b{color:#fff}.sc-item.unread small{color:var(--text)}
.sc-t{flex:1;min-width:0;display:flex;flex-direction:column}
.sc-t b{font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.sc-t b,.sc-t small,.sc-vp > span:not(.sc-av),.sc-who,.sc-seen,.sc-livep{unicode-bidi:plaintext;text-align:right}
.sc-t small{color:var(--muted);font-size:12.5px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.sc-r{display:flex;flex-direction:column;align-items:flex-end;gap:4px;font-size:11.5px;color:var(--muted)}
.sc-dot{width:10px;height:10px;border-radius:50%;background:var(--yellow)}
.sc-acts{display:flex;gap:4px}
.sc-av{width:38px;height:38px;flex:none;border-radius:50%;display:grid;place-items:center;font-weight:700;color:#fff;background:hsl(var(--h) 45% 32%);position:relative;font-size:15px}
.sc-av.g{border-radius:10px}
.sc-av.onl::after,.sc-av.play::after{content:"";position:absolute;bottom:-1px;inset-inline-end:-1px;width:11px;height:11px;border-radius:50%;background:#3ddc84;border:2px solid var(--ink)}
.sc-av.play::after{background:#6aa7ff}
.sc-lv{font-style:normal;font-size:11px;padding:1px 6px;border:1px solid var(--line);color:var(--yellow);border-radius:8px}
.sc-live{font-style:normal;font-size:11.5px;color:#3ddc84;font-weight:600}
.sc-add{display:flex;gap:8px;padding:8px 4px}
.sc-empty{color:var(--muted);text-align:center;padding:24px 12px;font-size:14px}
.sc-main{display:flex;flex-direction:column;min-height:0;position:relative}
.sc-hello{margin:auto;text-align:center;max-width:380px;display:flex;flex-direction:column;gap:10px;align-items:center;color:var(--muted)}
.sc-hello h3{color:var(--text)}.sc-big{font-size:46px}
.sc-head{display:flex;align-items:center;gap:10px;padding:10px 14px;border-bottom:1px solid var(--line);background:var(--ink)}
.sc-livep{font-size:12.5px;color:#3ddc84;max-width:30%;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.sc-msgs{flex:1;overflow:auto;padding:12px 16px 4px;display:flex;flex-direction:column;gap:2px;scroll-behavior:auto}
.sc-start,.sc-old-l{text-align:center;color:var(--muted);font-size:12.5px;padding:10px}
.sc-day{text-align:center;margin:12px 0 6px}.sc-day span{font-size:12px;color:var(--muted);background:var(--deck2);border:1px solid var(--line);padding:2px 12px;border-radius:12px}
.sc-m{display:flex;align-items:flex-end;gap:8px;margin-top:8px;position:relative}
.sc-m.cont{margin-top:2px}
.sc-m .sc-av{width:30px;height:30px;font-size:13px}.sc-avs{width:30px;flex:none}
.sc-m.me{flex-direction:row-reverse}.sc-m.me .sc-avs{display:none}
.sc-bub{max-width:min(560px,72%);background:var(--deck2);border:1px solid var(--line);padding:7px 11px 5px;border-radius:14px;border-end-start-radius:4px;display:flex;flex-direction:column;gap:2px;word-wrap:break-word;overflow-wrap:anywhere}
.sc-m.cont .sc-bub{border-end-start-radius:14px;border-start-start-radius:4px}
.sc-m.me .sc-bub{background:#3a2f12;border-color:#6b5520;border-radius:14px;border-end-end-radius:4px}
.sc-m.me.cont .sc-bub{border-end-end-radius:14px;border-start-end-radius:4px}
.sc-m.pend .sc-bub{opacity:.65}.sc-m.hl .sc-bub{box-shadow:0 0 0 2px var(--yellow)}
.sc-who{font-size:12.5px;font-weight:700;color:hsl(var(--h) 70% 70%)}
.sc-tx{font-size:15px;line-height:1.55}.sc-tx.emo{font-size:34px;line-height:1.2}
.sc-tx a{color:#7fb8ff}
.sc-meta{font-size:11px;color:var(--muted);align-self:flex-end;direction:rtl}
.sc-q{border-inline-start:3px solid var(--yellow);background:rgba(255,255,255,.05);padding:4px 8px;font-size:13px;color:var(--muted);cursor:pointer;border-radius:4px;margin-bottom:3px;display:flex;flex-direction:column;max-height:4.5em;overflow:hidden}
.sc-q b{color:var(--yellow);font-size:12px}
.sc-inv{display:flex;flex-direction:column;gap:4px;align-items:flex-start;padding:4px 2px}.sc-inv small{color:var(--muted)}
.sc-acts2{display:none;gap:2px;align-self:center}
.sc-m:hover .sc-acts2{display:flex}
.sc-acts2 button{background:var(--ink);border:1px solid var(--line);width:28px;height:28px;border-radius:6px;font-size:13px;color:var(--muted)}
.sc-acts2 button:hover{color:var(--text);border-color:var(--yellow)}
.sc-seen{text-align:end;font-size:11.5px;color:var(--muted);padding:2px 40px 4px;min-height:16px}
.sc-down{position:absolute;bottom:92px;left:50%;transform:translateX(-50%);background:var(--yellow);color:#000;border:0;padding:6px 14px;border-radius:16px;font-weight:700;font-size:13px;box-shadow:0 4px 14px rgba(0,0,0,.4)}
.sc-typing{min-height:22px;padding:0 18px;font-size:12.5px;color:var(--muted);display:flex;align-items:center;gap:6px}
.sc-dots{display:inline-flex;gap:3px}.sc-dots i{width:5px;height:5px;border-radius:50%;background:var(--muted);animation:scB 1s infinite}.sc-dots i:nth-child(2){animation-delay:.15s}.sc-dots i:nth-child(3){animation-delay:.3s}
@keyframes scB{0%,60%,100%{opacity:.3;transform:none}30%{opacity:1;transform:translateY(-3px)}}
.sc-comp{border-top:1px solid var(--line);padding:8px 12px 10px;background:var(--ink)}
.sc-rep{display:flex;align-items:center;gap:8px;font-size:13px;color:var(--muted);padding:2px 4px 8px}.sc-rep span{flex:1;min-width:0;overflow:hidden;white-space:nowrap;text-overflow:ellipsis}.sc-rep i{color:var(--text);font-style:normal}
.sc-row{display:flex;align-items:flex-end;gap:8px}
.sc-row textarea{flex:1;resize:none;background:var(--deck2);border:1px solid var(--line);color:var(--text);padding:9px 12px;font:15px/1.5 var(--body);border-radius:18px;max-height:160px;outline:none}
.sc-row textarea:focus{border-color:var(--yellow)}
.sc-send{width:40px;height:40px;border-radius:50%;background:var(--yellow);color:#000;border:0;font-size:17px;flex:none;transform:scaleX(-1)}
.sc-voice{border-top:1px solid var(--line);padding:10px;background:#0c1a12}
.sc-vh{display:flex;flex-direction:column}.sc-vh b{color:#3ddc84}.sc-vh small{color:var(--muted);font-size:12px}
.sc-vps{display:flex;flex-direction:column;gap:4px;margin:8px 0;max-height:220px;overflow:auto}
.sc-vp{display:flex;align-items:center;gap:8px;font-size:13.5px;padding:3px 4px;border-radius:6px}
.sc-vp .sc-av{width:28px;height:28px;font-size:12px;transition:box-shadow .08s}
.sc-vp.talk .sc-av{box-shadow:0 0 0 2px #3ddc84,0 0 10px #3ddc84}
.sc-vp > span:not(.sc-av){flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.sc-vp i{font-style:normal}
.sc-vp input[type=range]{width:70px;accent-color:var(--yellow)}
.sc-vb{display:flex;gap:6px;align-items:center}.sc-vb .sc-btn{margin-inline-start:auto}
#scBar{position:fixed;left:18px;bottom:18px;z-index:9998;display:flex;align-items:center;gap:6px;background:#0c1a12;border:1px solid #2f6b47;padding:6px 8px;border-radius:10px;box-shadow:0 8px 28px rgba(0,0,0,.5)}
.sc-bar-t{background:none;border:0;color:#3ddc84;font-weight:700;padding:4px 8px}
.sc-menu{position:fixed;z-index:10000;background:var(--deck);border:1px solid var(--line);display:flex;flex-direction:column;padding:4px;min-width:180px;box-shadow:0 10px 30px rgba(0,0,0,.5);border-radius:8px}
.sc-menu button{background:none;border:0;text-align:start;padding:8px 12px;border-radius:6px}.sc-menu button:hover{background:var(--deck2)}
.sc-menu.emo{display:grid;grid-template-columns:repeat(8,36px);min-width:0}.sc-menu.emo button{font-size:20px;padding:4px;text-align:center}
.sc-modal{background:var(--deck);color:var(--text);border:1px solid var(--line);padding:20px;width:min(460px,92vw);border-radius:10px}
.sc-modal::backdrop{background:rgba(0,0,0,.6)}
.sc-modal h3{margin-bottom:12px}
.sc-lab{display:flex;flex-direction:column;gap:6px;font-size:13px;color:var(--muted);margin:10px 0 4px}
.sc-chk{display:flex;gap:8px;align-items:center;margin:10px 0;font-size:14px}
.sc-pick,.sc-mem{display:flex;flex-direction:column;gap:4px;max-height:230px;overflow:auto;border:1px solid var(--line);padding:6px;background:var(--ink)}
.sc-pick label > span:not(.sc-av){flex:1}
.sc-pick label,.sc-mem div{display:flex;align-items:center;gap:8px;padding:4px;border-radius:6px;cursor:pointer}.sc-pick label:hover{background:var(--deck2)}
.sc-pick .sc-av,.sc-mem .sc-av{width:28px;height:28px;font-size:12px}.sc-mem span:not(.sc-av){flex:1}
.sc-mbtns{display:flex;gap:8px;margin-top:16px;align-items:center}
.sc-meter{height:8px;background:var(--ink);border:1px solid var(--line);margin:12px 0 4px;overflow:hidden}.sc-meter i{display:block;height:100%;width:0;background:#3ddc84;transition:width .08s}
@media (max-width:760px){#social{grid-template-columns:1fr;height:auto}.sc-side{max-height:46vh}.sc-main{min-height:60vh}}
#pgDockIn .pd-new{background:linear-gradient(180deg,#3fc272,#2a9653);border:1px solid #5fe393;color:#fff;font:700 17px 'Readex Pro';border-radius:10px;height:48px;cursor:pointer}
#pgDockIn.out .pd-new,#pgDockIn.out .pd-sec{display:none}
.pd-vc{background:#1b232b;border:1px solid #2e3944;border-radius:12px;padding:14px;display:flex;flex-direction:column;gap:12px}
.pd-vh b{display:block;font:700 17px 'Readex Pro';color:#fff;direction:rtl;text-align:left}.pd-vh small{color:#8d99a6;font-size:12px;letter-spacing:.05em}
.pd-vps{display:flex;flex-wrap:wrap;gap:12px}.pd-vp{display:flex;flex-direction:column;align-items:center;gap:4px;width:64px}.pd-vp .sc-av,.pd-fr .sc-av,.pd-room .sc-av{display:grid!important;place-items:center;flex:0 0 auto}.pd-vp .sc-av{width:52px;height:52px;font-size:20px;border-radius:50%;box-shadow:0 0 0 2px #2e3944}
.pd-vp.talk .sc-av{box-shadow:0 0 0 3px #35b866,0 0 12px #35b866}.pd-vp i{font-style:normal;font-size:12px;color:#cfd8e0;max-width:64px;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
.pd-vb{display:flex;gap:8px;justify-content:center}.pd-vb button{width:46px;height:46px;border-radius:50%;border:1px solid #3a4652;background:#232d37;color:#fff;font-size:18px;cursor:pointer}.pd-vb button.on{background:#5a2a2a;border-color:#a44}.pd-vb button.red{background:#c0392b;border-color:#e05a4b}
.pd-room{display:flex;align-items:center;gap:10px;background:none;border:0;color:#e6ecf1;padding:6px 4px;cursor:pointer;text-align:left;border-radius:8px}.pd-room:hover{background:#232d37}.pd-room b{flex:1;font:600 15px 'Readex Pro'}.pd-room small{color:#8d99a6;font-size:12px}.pd-room i{font-style:normal;font-size:12px;color:#4fd486}
.pd-sec{font:600 13px 'Readex Pro';color:#8d99a6;margin-top:4px}
.pd-fl{display:flex;flex-direction:column;gap:2px;flex:1;min-height:80px;overflow-y:auto}
.pd-fr{display:flex;align-items:center;gap:12px;background:none;border:0;color:#e6ecf1;padding:7px 6px;border-radius:9px;cursor:pointer;text-align:left}.pd-fr:hover{background:#1d2630}
.pd-fr .sc-av{width:44px;height:44px;border-radius:50%;font-size:18px}.pd-fr span{display:flex;flex-direction:column;min-width:0}.pd-fr b{font:600 15px 'Readex Pro';direction:ltr;text-align:left}
.pd-fr small{font-size:13px;color:#8d99a6;direction:rtl;text-align:left}.pd-fr small.p,.pd-fr small.o{color:#4fd486}
.pd-lm{width:100%;display:flex;flex-direction:column;gap:3px;background:#1b232b;border:1px solid #2e3944;border-radius:10px;padding:10px 12px;color:#e6ecf1;text-align:left;cursor:pointer}
.pd-lm b{font:600 14px 'Readex Pro';direction:ltr;text-align:left}.pd-lm span{font-size:14px;color:#cfd8e0;direction:rtl;text-align:left}.pd-lm small{font-size:11px;color:#8d99a6}
.pd-in{display:flex;gap:8px}.pd-in[hidden]{display:none}.pd-in input{flex:1;background:#11171d;border:1px solid #33404c;border-radius:10px;color:#e6ecf1;padding:0 12px;height:44px;font:400 14px 'Readex Pro';direction:rtl}
.pd-in button{width:44px;border-radius:10px;border:1px solid #33404c;background:#232d37;color:#cfd8e0;cursor:pointer}

`;
