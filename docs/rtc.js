/* Voice calls, voice parties, group voice rooms and Remote Play Together, peer to peer (WebRTC). Firestore only carries the
   handshake.
   calls/<id> = {host, members[], names{}, kind:'voice'|'party'|'remote'|'group', group, game, in[], status, at}
   calls/<id>/sig/<auto> = {from, to, type:'offer'|'answer'|'ice', data, at}
   Voice made to be clear and smooth: Opus at 64 kb/s with in-band error correction (a lost packet is rebuilt) and no
   silence cut-outs, the browser's echo / noise / level processing, a relay (TURN) when two players can't reach each other
   directly, the connection mended by itself (ICE restart) when the network hiccups; who is talking, mute, deafen, each
   person's volume (0–200%), the microphone and speakers to use. */
export function makeRTC(H){
  const {fs, F, me, toast, esc, PS} = H;   // F = firestore functions
  const ICE = {iceServers:[
    {urls:["stun:stun.l.google.com:19302", "stun:stun1.l.google.com:19302", "stun:stun2.l.google.com:19302"]},
    {urls:["turn:openrelay.metered.ca:80", "turn:openrelay.metered.ca:443", "turn:openrelay.metered.ca:443?transport=tcp"], username:"openrelayproject", credential:"openrelayproject"}
  ], iceCandidatePoolSize:4, bundlePolicy:"max-bundle"};
  let cur = null;        // {id, data, peers:{uid:{pc, dc, el, src, gain, an}}, local, unsubs:[], muted, deaf, remoteVideo}
  const incoming = {};   // ringing calls for me
  const groupLive = {};  // group voice rooms going on: {groupId: {id, data}}
  const listeners = new Set(); let onChange = () => {};
  const changed = () => { try { onChange(); } catch(e) {} for (const f of listeners) { try { f(); } catch(e) {} } };
  const prefs = (() => { try { return Object.assign({input:"", output:"", noise:true, vol:{}}, JSON.parse(localStorage.getItem("ps.voice") || "{}")); } catch(e) { return {input:"", output:"", noise:true, vol:{}}; } })();
  const savePrefs = () => { try { localStorage.setItem("ps.voice", JSON.stringify(prefs)); } catch(e) {} };
  let AC = null; const ac = () => { if (!AC) { AC = new (window.AudioContext || window.webkitAudioContext)({latencyHint:"interactive", sampleRate:48000}); if (prefs.output && AC.setSinkId) AC.setSinkId(prefs.output).catch(() => {}); } if (AC.state === "suspended") AC.resume().catch(() => {}); return AC; };
  const levels = {}, quality = {};
  let ringUnsub = null;
  function watchIncoming(){
    if (ringUnsub) ringUnsub();
    const u = me(); if (!u) return;
    ringUnsub = F.onSnapshot(F.query(F.collection(fs, "calls"), F.where("members", "array-contains", u.uid)), s => {
      for (const k of Object.keys(incoming)) delete incoming[k];
      for (const k of Object.keys(groupLive)) delete groupLive[k];
      s.forEach(d => { const c = d.data(), at = (c.at && c.at.toMillis && c.at.toMillis()) || Date.now();
        if (c.status === "ended") return;
        if (c.kind === "group" || c.kind === "server") { if ((c.in || []).length && c.group) groupLive[c.group] = {id:d.id, data:c}; return; }   // a group's room: shown, not rung
        if (c.host !== u.uid && !(c.in || []).includes(u.uid) && Date.now() - at < 10 * 60000) incoming[d.id] = c; });
      changed();
    }, () => {});
  }
  async function mic(){
    const c = {echoCancellation:prefs.noise !== false, noiseSuppression:prefs.noise !== false, autoGainControl:true, channelCount:1, sampleRate:48000, sampleSize:16};
    if (prefs.input) c.deviceId = {ideal:prefs.input};
    try { return await navigator.mediaDevices.getUserMedia({audio:c, video:false}); }
    catch(e) { try { return await navigator.mediaDevices.getUserMedia({audio:true, video:false}); } catch(e2) { toast("ما قدرت أستخدم المايك: اسمح له من إعدادات الويندوز"); throw e2; } } }
  async function start(kind, members, names, extra){
    const u = me(); if (!u) return; if (cur) await leave();
    const ref = F.doc(F.collection(fs, "calls"));
    const d = {host:u.uid, members:[u.uid, ...members], names:{...names, [u.uid]:H.myName()}, kind, game:(extra && extra.game) || "", in:[u.uid], status:"live", at:F.serverTimestamp()};
    if (extra && extra.group) d.group = extra.group;
    try { await F.setDoc(ref, d); } catch(e) { toast("ما قدرنا نبدأ المكالمة"); return; }
    await join(ref.id, true, extra);
  }
  async function join(id, isHost, extra){
    const u = me(); if (!u) return; if (cur && cur.id !== id) await leave();
    const ref = F.doc(fs, "calls", id), snap = await F.getDoc(ref); if (!snap.exists()) return toast("المكالمة انتهت");
    const data = snap.data();
    let local = null;
    if (data.kind === "remote") { if (isHost) { local = await H.gameStream(extra && extra.key); if (!local) { await F.updateDoc(ref, {status:"ended"}); return; } } }
    else { try { local = await mic(); } catch(e) { return; } }
    cur = {id, data, peers:{}, local, unsubs:[], muted:false, deaf:false, isHost, key:extra && extra.key, screens:{}, screen:null};
    if (local && local.getAudioTracks().length) meter(u.uid, local);
    // everyone already inside gets an offer from me; the ones who come later send me theirs
    cur.unsubs.push(F.onSnapshot(F.query(F.collection(fs, "calls", id, "sig"), F.where("to", "==", u.uid)), s => {
      s.docChanges().forEach(ch => { if (ch.type === "added") onSig(ch.doc.data()); });
    }, () => {}));
    cur.unsubs.push(F.onSnapshot(ref, s => { if (!cur) return; const d = s.data(); if (!d || d.status === "ended") { toast("انتهت المكالمة"); leave(true); return; } cur.data = d;
      for (const p of Object.keys(cur.peers)) if (!(d.in || []).includes(p)) drop(p);
      // everyone in the room is linked with everyone: of each two, the one with the smaller id calls the other
      // (two people joining at the same moment still find each other, and never call each other twice)
      for (const p of d.in || []) if (p !== u.uid && !cur.peers[p] && u.uid < p) offerTo(p).catch(() => {});
      changed(); }, () => {}));
    await F.updateDoc(ref, {in:F.arrayUnion(u.uid)});
    cur.statsT = setInterval(stats, 2000);
    changed();
  }
  // Opus as clear as a call can be: in-band error correction, no silence cut-outs, 64 kb/s, mono, 20 ms packets
  const opus = sdp => sdp.replace(/a=fmtp:(\d+) (.*useinbandfec=1.*)/g, (l, pt, p) => {
    const kv = Object.fromEntries(p.split(";").map(x => x.trim().split("=")).filter(x => x[0]));
    Object.assign(kv, {useinbandfec:"1", usedtx:"0", maxaveragebitrate:"64000", stereo:"0", "sprop-stereo":"0", maxplaybackrate:"48000", minptime:"10", ptime:"20"});
    return `a=fmtp:${pt} ` + Object.entries(kv).map(([k, v]) => k + "=" + v).join(";"); });
  function tuneSender(pc){ for (const s of pc.getSenders()) if (s.track && s.track.kind === "audio") { try { const p = s.getParameters(); p.encodings = (p.encodings && p.encodings.length ? p.encodings : [{}]).map(e => Object.assign(e, {maxBitrate:64000, priority:"high", networkPriority:"high"})); s.setParameters(p).catch(() => {}); } catch(e) {} } }
  function peer(p){
    if (cur.peers[p]) return cur.peers[p];
    const pc = new RTCPeerConnection(ICE), o = {pc, dc:null, el:null, src:null, gain:null, fails:0};
    if (cur.local) cur.local.getTracks().forEach(t => pc.addTrack(t, cur.local));
    if (cur.data.kind === "remote" && !cur.isHost) pc.addTransceiver("video", {direction:"recvonly"});
    pc.onicecandidate = e => { if (e.candidate) send(p, "ice", JSON.stringify(e.candidate)); };
    pc.ontrack = e => { const st = e.streams[0];
      if (e.track.kind === "video") { if (cur.data.kind === "remote") { cur.remoteVideo = st; changed(); return; }
        // a shared screen: shown while its track carries pictures
        const vs = st || new MediaStream([e.track]); const on = () => { if (!cur) return; cur.screens[p] = vs; changed(); }, offv = () => { if (!cur) return; delete cur.screens[p]; changed(); };
        e.track.onunmute = on; e.track.onmute = offv; e.track.onended = offv; if (!e.track.muted) on(); return; }
      try { e.receiver.playoutDelayHint = 0.04; e.receiver.jitterBufferTarget = 40; } catch(er) {}
      // Chrome needs the remote stream on an element too; the sound itself goes through a gain (each person's volume)
      if (!o.el) { o.el = new Audio(); o.el.muted = true; o.el.autoplay = true; }
      o.el.srcObject = st; o.el.play().catch(() => {});
      try { const a = ac(); if (o.src) o.src.disconnect(); o.src = a.createMediaStreamSource(st); o.gain = o.gain || a.createGain(); o.gain.gain.value = cur.deaf ? 0 : (prefs.vol[p] ?? 1);
        o.src.connect(o.gain); o.gain.connect(a.destination); meter(p, st, o.src); }
      catch(er) { o.el.muted = false; }   // no Web Audio: the element plays it
    };
    pc.ondatachannel = e => { o.dc = e.channel; wireDC(p, o.dc); };
    pc.onconnectionstatechange = () => {
      const s = pc.connectionState;
      if (s === "connected") { o.fails = 0; tuneSender(pc); }
      if (s === "disconnected") setTimeout(() => { if (cur && cur.peers[p] === o && pc.connectionState === "disconnected") restart(p); }, 2500);
      if (s === "failed") restart(p);
      changed(); };
    cur.peers[p] = o; return o;
  }
  // the network hiccuped: try again over a fresh route (ICE restart) a few times before giving up on that person
  async function restart(p){ const o = cur && cur.peers[p]; if (!o) return; if (++o.fails > 4) { drop(p); changed(); return; }
    try { const off = await o.pc.createOffer({iceRestart:true}); off.sdp = opus(off.sdp); await o.pc.setLocalDescription(off); send(p, "offer", JSON.stringify(off)); } catch(e) {} }
  function wireDC(p, dc){ dc.onmessage = e => { if (cur && cur.isHost && cur.data.kind === "remote" && PS && PS.remoteInput) { try { PS.remoteInput(cur.key, JSON.parse(e.data)); } catch(er) {} } }; }
  async function offerTo(p){ const o = peer(p); if (cur.data.kind === "remote") { o.dc = o.pc.createDataChannel("input"); wireDC(p, o.dc); }
    else if (!o.vtx) { o.vtx = o.pc.addTransceiver("video", {direction:"sendrecv"}); if (cur.screen) o.vtx.sender.replaceTrack(cur.screen.getVideoTracks()[0]).catch(() => {}); }
    const off = await o.pc.createOffer(); off.sdp = opus(off.sdp); await o.pc.setLocalDescription(off); send(p, "offer", JSON.stringify(off)); }
  async function onSig(m){
    if (!cur) return; const o = peer(m.from), d = JSON.parse(m.data);
    try {
      if (m.type === "offer") { await o.pc.setRemoteDescription(d);
        if (cur.data.kind !== "remote" && !o.vtx) { const t = o.pc.getTransceivers().find(x => x.receiver && x.receiver.track && x.receiver.track.kind === "video"); if (t) { try { t.direction = "sendrecv"; } catch(er) {} o.vtx = t; if (cur.screen) t.sender.replaceTrack(cur.screen.getVideoTracks()[0]).catch(() => {}); } }
        const ans = await o.pc.createAnswer(); ans.sdp = opus(ans.sdp); await o.pc.setLocalDescription(ans); send(m.from, "answer", JSON.stringify(ans)); }
      else if (m.type === "answer") await o.pc.setRemoteDescription(d);
      else if (m.type === "ice") await o.pc.addIceCandidate(d);
    } catch(e) {}
  }
  function send(to, type, data){ const u = me(); if (!cur || !u) return; F.addDoc(F.collection(fs, "calls", cur.id, "sig"), {from:u.uid, to, type, data, at:F.serverTimestamp()}).catch(() => {}); }
  // how loud each person is right now (who is talking)
  const meters = {};
  function meter(id, stream, node){ try { const a = ac(), an = a.createAnalyser(); an.fftSize = 512; (node || a.createMediaStreamSource(stream)).connect(an); const buf = new Float32Array(an.fftSize);
    if (meters[id]) clearInterval(meters[id].t);
    meters[id] = {an, t:setInterval(() => { an.getFloatTimeDomainData(buf); let s = 0; for (const v of buf) s += v * v; const r = Math.sqrt(s / buf.length); levels[id] = Math.max(r * 3, (levels[id] || 0) * 0.7); }, 60)}; } catch(e) {} }
  function unmeter(id){ if (meters[id]) { clearInterval(meters[id].t); delete meters[id]; } delete levels[id]; }
  // each connection's health: lost packets / delay → "bad"
  async function stats(){ if (!cur) return; for (const [p, o] of Object.entries(cur.peers)) { try { const r = await o.pc.getStats(); let lost = 0, got = 0, rtt = 0;
    r.forEach(x => { if (x.type === "inbound-rtp" && x.kind === "audio") { lost += x.packetsLost || 0; got += x.packetsReceived || 0; } if (x.type === "candidate-pair" && x.nominated && x.currentRoundTripTime) rtt = x.currentRoundTripTime; });
    const prev = o.st || {lost:0, got:0}, dl = lost - prev.lost, dg = got - prev.got; o.st = {lost, got};
    quality[p] = (dg + dl > 0 && dl / (dg + dl) > 0.05) || rtt > 0.4 ? "bad" : "ok"; } catch(e) {} } }
  function drop(p){ const o = cur && cur.peers[p]; if (!o) return; try { o.pc.close(); } catch(e) {} if (o.el) o.el.srcObject = null; try { o.src && o.src.disconnect(); o.gain && o.gain.disconnect(); } catch(e) {} unmeter(p); delete cur.peers[p]; delete quality[p]; }
  async function leave(silent){
    if (!cur) return; const c = cur; cur = null; clearInterval(c.statsT);
    c.unsubs.forEach(f => f()); for (const p of Object.keys(c.peers)) { const o = c.peers[p]; try { o.pc.close(); } catch(e) {} if (o.el) o.el.srcObject = null; try { o.src && o.src.disconnect(); o.gain && o.gain.disconnect(); } catch(e) {} unmeter(p); }
    if (c.local) c.local.getTracks().forEach(t => t.stop()); if (c.screen) c.screen.getTracks().forEach(t => t.stop());
    const u = me(); if (u) unmeter(u.uid);
    if (!silent && u) { const left = (c.data.in || []).filter(x => x !== u.uid);
      try { await F.updateDoc(F.doc(fs, "calls", c.id), left.length && (c.data.kind === "party" || c.data.kind === "group" || c.data.kind === "server") ? {in:F.arrayRemove(u.uid)} : {status:"ended", in:F.arrayRemove(u.uid)}); } catch(e) {} }
    changed();
  }
  // share my screen (or a window) with everyone in the call, like Discord: the picture goes out on each link's video lane
  async function share(){ if (!cur || cur.data.kind === "remote") return false;
    let st = null; try { st = await navigator.mediaDevices.getDisplayMedia({video:{frameRate:30, width:{ideal:1920}, height:{ideal:1080}}, audio:false}); } catch(e) { return false; }
    const t = st.getVideoTracks()[0]; if (!t) return false; try { t.contentHint = "detail"; } catch(e) {}
    if (cur.screen) cur.screen.getTracks().forEach(x => x.stop()); cur.screen = st; t.onended = () => stopShare();
    for (const o of Object.values(cur.peers)) if (o.vtx) { await o.vtx.sender.replaceTrack(t).catch(() => {}); try { const pr = o.vtx.sender.getParameters(); pr.encodings = (pr.encodings && pr.encodings.length ? pr.encodings : [{}]).map(e => Object.assign(e, {maxBitrate:2500000, maxFramerate:30})); o.vtx.sender.setParameters(pr).catch(() => {}); } catch(e) {} }
    changed(); return true; }
  async function stopShare(){ if (!cur || !cur.screen) return; const st = cur.screen; cur.screen = null; st.getTracks().forEach(x => x.stop());
    for (const o of Object.values(cur.peers)) if (o.vtx) await o.vtx.sender.replaceTrack(null).catch(() => {}); changed(); }
  function decline(id){ delete incoming[id]; F.updateDoc(F.doc(fs, "calls", id), {status:"ended"}).catch(() => {}); changed(); }
  function mute(){ if (!cur || !cur.local) return; cur.muted = !cur.muted; cur.local.getAudioTracks().forEach(t => t.enabled = !cur.muted); changed(); }
  function deafen(){ if (!cur) return; cur.deaf = !cur.deaf; for (const [p, o] of Object.entries(cur.peers)) { if (o.gain) o.gain.gain.value = cur.deaf ? 0 : (prefs.vol[p] ?? 1); else if (o.el) o.el.muted = cur.deaf; }
    if (cur.deaf && !cur.muted) { mute(); cur.mutedByDeaf = true; } else if (!cur.deaf && cur.muted && cur.mutedByDeaf) { cur.mutedByDeaf = false; mute(); } changed(); }
  function setVolume(p, v){ prefs.vol[p] = Math.max(0, Math.min(2, +v || 0)); savePrefs(); const o = cur && cur.peers[p]; if (o && o.gain && !cur.deaf) o.gain.gain.value = prefs.vol[p]; }
  async function setDevices(d){
    if ("noise" in d) prefs.noise = !!d.noise;
    if (d.output !== undefined) { prefs.output = d.output; if (AC && AC.setSinkId) await AC.setSinkId(d.output).catch(() => {}); }
    if (d.input !== undefined) prefs.input = d.input;
    savePrefs();
    if (cur && cur.local && cur.data.kind !== "remote") {   // the new microphone, on every connection, without hanging up
      const ns = await mic(), t = ns.getAudioTracks()[0]; if (!t) return; t.enabled = !cur.muted;
      for (const o of Object.values(cur.peers)) for (const s of o.pc.getSenders()) if (s.track && s.track.kind === "audio") await s.replaceTrack(t).catch(() => {});
      cur.local.getTracks().forEach(x => x.stop()); cur.local = ns; const u = me(); if (u) meter(u.uid, ns);
    }
  }
  // viewer of Remote Play: send keys and mouse to the host
  function input(ev){ if (!cur) return; for (const o of Object.values(cur.peers)) if (o.dc && o.dc.readyState === "open") o.dc.send(JSON.stringify(ev)); }
  const api = {start, join, leave, decline, mute, deafen, input, watchIncoming, setVolume, setDevices, share, stopShare,
    volume:p => prefs.vol[p] ?? 1, devices:() => ({input:prefs.input, output:prefs.output, noise:prefs.noise}),
    levels:() => levels, quality:() => quality, groupCalls:() => groupLive,
    connState:() => { if (!cur) return ""; const s = Object.values(cur.peers).map(o => o.pc.connectionState); return s.some(x => x === "connecting" || x === "new") ? "يتصل…" : s.some(x => x === "disconnected" || x === "failed") ? "يعيد الاتصال…" : ""; },
    addListener:f => listeners.add(f),
    get cur(){ return cur; }, incoming, set onChange(f){ onChange = f || (() => {}); }, get onChange(){ return onChange; }};
  // Premium Games' game mode keeps the page open while a call or Remote Play runs in it
  window.__psKeepAwake = () => !!cur;
  window.__rtc = api;   // the app's look (shell.js) shows a big call card and the call window
  // friends, messages, groups and voice rooms (Friends 2.0)
  import("./social.js?v=3").then(m => m.mountSocial(H, api)).catch(e => console.warn("social", e));
  return api;
}
