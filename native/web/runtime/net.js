// WebRTC data channels (multiplayer) through libdatachannel (node-datachannel), and what they hand back made this page's own
(() => {
const G = globalThis, H = G.__host; const R = H.rtc && H.rtc(); if (!R) return;
const own = d => { if (d && typeof d === 'object' && !(d instanceof G.ArrayBuffer)) { if (Object.prototype.toString.call(d) === '[object ArrayBuffer]') return d.slice(0); if (ArrayBuffer.isView(d)) { const c = new G.Uint8Array(d.byteLength); c.set(new G.Uint8Array(d.buffer, d.byteOffset, d.byteLength)); return c.buffer; } } return d; };
function wrapChannel(dc) { if (!dc || dc.__pw) return dc; dc.__pw = true;
  const add = dc.addEventListener.bind(dc); dc.addEventListener = (t, f, o) => add(t, t === 'message' ? (f.__pwm || (f.__pwm = e => f.call(dc, { data: own(e.data), type: 'message', target: dc, currentTarget: dc }))) : f, o);
  const rem = dc.removeEventListener.bind(dc); dc.removeEventListener = (t, f, o) => rem(t, t === 'message' && f.__pwm ? f.__pwm : f, o);
  let onm = null; Object.defineProperty(dc, 'onmessage', { configurable: true, get: () => onm, set: f => { if (onm) dc.removeEventListener('message', onm); onm = f; if (f) dc.addEventListener('message', f); } });
  return dc; }
class RTCPeerConnection extends R.RTCPeerConnection {
  constructor(cfg) { super(cfg); const add = this.addEventListener.bind(this);
    this.addEventListener = (t, f, o) => add(t, t === 'datachannel' ? (f.__pwd || (f.__pwd = e => { wrapChannel(e.channel); f.call(this, e); })) : f, o);
    let ond = null; Object.defineProperty(this, 'ondatachannel', { configurable: true, get: () => ond, set: f => { if (ond) this.removeEventListener('datachannel', ond.__pwd); ond = f; if (f) this.addEventListener('datachannel', f); } }); }
  createDataChannel(...a) { return wrapChannel(super.createDataChannel(...a)); } }
Object.assign(G, { RTCPeerConnection, webkitRTCPeerConnection: RTCPeerConnection, RTCSessionDescription: R.RTCSessionDescription, RTCIceCandidate: R.RTCIceCandidate, RTCDataChannel: R.RTCDataChannel, RTCPeerConnectionIceEvent: R.RTCPeerConnectionIceEvent, RTCDataChannelEvent: R.RTCDataChannelEvent });
})();
