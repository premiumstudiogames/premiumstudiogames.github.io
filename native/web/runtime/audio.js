// Web Audio for the page: the browser's API over the native mixer (pw_audio.cpp). Nodes are freed when the page lets go
// of them (and sources when they ended).
(() => {
const G = globalThis, N = G.__pw;
let nextId = 2; let ctxSingleton = null;
const T = { DEST: 1, GAIN: 2, OSC: 3, BUFSRC: 4, BIQUAD: 5, DELAY: 6, COMP: 7, CONVOLVER: 8, STEREOPAN: 9, PANNER: 10, SHAPER: 11, ANALYSER: 12, CONST: 13, MERGER: 14, SPLITTER: 15 };
const live = new Map();   // id -> node (sources while they play: kept so onended can fire)
const reg = new FinalizationRegistry(id => N.auFree(id));
class AudioParam {
  constructor(node, k, def, mn, mx, krate) { this._n = node; this._k = k; this._v = def; this.defaultValue = def; this.minValue = mn; this.maxValue = mx; this.automationRate = krate ? 'k-rate' : 'a-rate'; this._auto = false; N.auParam(node._id, k, def, mn, mx, !!krate); }
  get value() { return this._auto ? N.auParamNow(this._n._id, this._k) || this._v : this._v; }
  set value(v) { v = +v; if (!isFinite(v)) return; this._v = v; this._auto = false; N.auValue(this._n._id, this._k, v); }
  _ev(type, t, v, x, curve) { if (!isFinite(t)) throw new RangeError('time'); this._auto = true; this._v = isFinite(v) ? v : this._v; N.auEvent(this._n._id, this._k, type, Math.max(0, t), v, x || 0, curve || null); return this; }
  setValueAtTime(v, t) { return this._ev(0, t, +v); } linearRampToValueAtTime(v, t) { return this._ev(1, t, +v); }
  exponentialRampToValueAtTime(v, t) { if (!(+v) ) throw new RangeError('exponentialRamp to 0'); return this._ev(2, t, +v); }
  setTargetAtTime(v, t, tc) { return this._ev(3, t, +v, +tc); } setValueCurveAtTime(c, t, d) { const f = new Float32Array(c); this._v = f[f.length - 1]; return this._ev(4, t, f[f.length - 1], +d, f); }
  cancelScheduledValues(t) { N.auCancel(this._n._id, this._k, +t, false); return this; } cancelAndHoldAtTime(t) { N.auCancel(this._n._id, this._k, +t, true); return this; }
}
class AudioNode extends EventTarget {
  constructor(ctx, type, extra, ins, outs) { super(); this.context = ctx; this._id = nextId++; this._type = type; N.auNode(this._id, type, extra || 0); this.numberOfInputs = ins ?? 1; this.numberOfOutputs = outs ?? 1; this.channelCount = 2; this.channelCountMode = 'max'; this.channelInterpretation = 'speakers'; this._outs = new Set(); reg.register(this, this._id); }
  connect(d, out, inp) { out = out || 0; if (d instanceof AudioParam) { N.auConnect(this._id, out, d._n._id, -1 - d._k); this._outs.add(d._n); return; } if (!d || d._id === undefined) throw new TypeError('connect: not an AudioNode');
    const target = d._input || d; N.auConnect(this._id, out, target._id, inp || 0); this._outs.add(target); return d; }   // (no link back from the target: a shared output — the game's master volume — would keep every finished sound alive and mixing forever)
  disconnect(d, out) { if (d === undefined || typeof d === 'number') { N.auDisconnect(this._id, -1, typeof d === 'number' ? d : -1); this._outs.clear(); return; }
    if (d instanceof AudioParam) { N.auDisconnect(this._id, d._n._id, out ?? -1); return; } const target = d._input || d; N.auDisconnect(this._id, target._id, out ?? -1); this._outs.delete(target); }
}
class AudioDestinationNode extends AudioNode { constructor(ctx) { super(ctx, 0); } }
class GainNode extends AudioNode { constructor(ctx, o) { super(ctx, T.GAIN); this.gain = new AudioParam(this, 0, 1, -3.4e38, 3.4e38); if (o && o.gain !== undefined) this.gain.value = o.gain; } }
class AudioScheduledSourceNode extends AudioNode {
  constructor(ctx, type) { super(ctx, type, 0, 0, 1); this._started = false; this.onended = null; }
  start(when, offset, duration) { if (this._started) throw new DOMException('start twice', 'InvalidStateError'); this._started = true; live.set(this._id, this); this._upload && this._upload(); N.auStart(this._id, +when || 0, +offset || 0, duration === undefined ? null : +duration); }
  stop(when) { if (!this._started) throw new DOMException('stop before start', 'InvalidStateError'); N.auStop(this._id, +when || 0); }
  _ended() { live.delete(this._id); const e = new Event('ended'); try { if (typeof this.onended === 'function') this.onended(e); } catch (er) { G.__dom.reportError(er); } this.dispatchEvent(e); }
}
const WAVES = { sine: 0, square: 1, sawtooth: 2, triangle: 3, custom: 4 };
class OscillatorNode extends AudioScheduledSourceNode { constructor(ctx, o) { super(ctx, T.OSC); this.frequency = new AudioParam(this, 0, 440, -24000, 24000); this.detune = new AudioParam(this, 1, 0, -153600, 153600); this._t = 'sine'; if (o) { if (o.type) this.type = o.type; if (o.frequency !== undefined) this.frequency.value = o.frequency; if (o.detune !== undefined) this.detune.value = o.detune; if (o.periodicWave) this.setPeriodicWave(o.periodicWave); } }
  get type() { return this._t; } set type(v) { if (WAVES[v] === undefined || v === 'custom') return; this._t = v; N.auSet(this._id, 'wave', WAVES[v]); }
  setPeriodicWave(w) { this._t = 'custom'; N.auWaveTable(this._id, w._re, w._im); } }
class ConstantSourceNode extends AudioScheduledSourceNode { constructor(ctx, o) { super(ctx, T.CONST); this.offset = new AudioParam(this, 0, o && o.offset !== undefined ? o.offset : 1, -3.4e38, 3.4e38); } }
class AudioBufferSourceNode extends AudioScheduledSourceNode {
  constructor(ctx, o) { super(ctx, T.BUFSRC); this.playbackRate = new AudioParam(this, 0, 1, -3.4e38, 3.4e38, true); this.detune = new AudioParam(this, 1, 0, -3.4e38, 3.4e38, true); this._buf = null; this._loop = false; this._ls = 0; this._le = 0;
    if (o) { if (o.buffer) this.buffer = o.buffer; if (o.loop) this.loop = true; if (o.playbackRate !== undefined) this.playbackRate.value = o.playbackRate; } }
  get buffer() { return this._buf; } set buffer(b) { this._buf = b; if (b) N.auUse(this._id, b._native()); }
  _upload() { if (this._buf) N.auUse(this._id, this._buf._native()); }
  get loop() { return this._loop; } set loop(v) { this._loop = !!v; N.auSet(this._id, 'loop', v ? 1 : 0); }
  get loopStart() { return this._ls; } set loopStart(v) { this._ls = +v; N.auSet(this._id, 'loopStart', +v); } get loopEnd() { return this._le; } set loopEnd(v) { this._le = +v; N.auSet(this._id, 'loopEnd', +v); } }
const FTYPES = { lowpass: 0, highpass: 1, bandpass: 2, lowshelf: 3, highshelf: 4, peaking: 5, notch: 6, allpass: 7 };
class BiquadFilterNode extends AudioNode { constructor(ctx, o) { super(ctx, T.BIQUAD); this.frequency = new AudioParam(this, 0, 350, 0, 24000); this.Q = new AudioParam(this, 1, 1, -3.4e38, 3.4e38); this.gain = new AudioParam(this, 2, 0, -3.4e38, 1541); this.detune = new AudioParam(this, 3, 0, -153600, 153600); this._t = 'lowpass';
    if (o) { if (o.type) this.type = o.type; for (const k of ['frequency', 'Q', 'gain', 'detune']) if (o[k] !== undefined) this[k].value = o[k]; } }
  get type() { return this._t; } set type(v) { if (FTYPES[v] === undefined) return; this._t = v; N.auSet(this._id, 'ftype', FTYPES[v]); }
  getFrequencyResponse(f, mag, ph) { for (let i = 0; i < f.length; i++) { mag[i] = 1; ph[i] = 0; } } }
class DelayNode extends AudioNode { constructor(ctx, o) { const max = o && o.maxDelayTime ? o.maxDelayTime : typeof o === 'number' ? o : 1; super(ctx, T.DELAY, Math.ceil(max * 1000) + 10); this.delayTime = new AudioParam(this, 0, o && o.delayTime || 0, 0, max); } }
class DynamicsCompressorNode extends AudioNode { constructor(ctx) { super(ctx, T.COMP); this.threshold = new AudioParam(this, 0, -24, -100, 0, true); this.knee = new AudioParam(this, 1, 30, 0, 40, true); this.ratio = new AudioParam(this, 2, 12, 1, 20, true); this.attack = new AudioParam(this, 3, .003, 0, 1, true); this.release = new AudioParam(this, 4, .25, 0, 1, true); }
  get reduction() { return N.auReduction(this._id); } }
class ConvolverNode extends AudioNode { constructor(ctx, o) { super(ctx, T.CONVOLVER); this._buf = null; this._norm = true; if (o) { if (o.disableNormalization) this.normalize = false; if (o.buffer) this.buffer = o.buffer; } }
  get buffer() { return this._buf; } set buffer(b) { this._buf = b; N.auUse(this._id, b ? b._native() : 0); }
  get normalize() { return this._norm; } set normalize(v) { this._norm = !!v; N.auSet(this._id, 'normalize', v ? 1 : 0); } }
class StereoPannerNode extends AudioNode { constructor(ctx, o) { super(ctx, T.STEREOPAN); this.pan = new AudioParam(this, 0, o && o.pan || 0, -1, 1); } }
const DMODEL = { linear: 0, inverse: 1, exponential: 2 };
class PannerNode extends AudioNode { constructor(ctx) { super(ctx, T.PANNER); this.positionX = new AudioParam(this, 0, 0, -3.4e38, 3.4e38, true); this.positionY = new AudioParam(this, 1, 0, -3.4e38, 3.4e38, true); this.positionZ = new AudioParam(this, 2, 0, -3.4e38, 3.4e38, true);
    this.orientationX = new AudioParam(this, 3, 1, -3.4e38, 3.4e38, true); this.orientationY = new AudioParam(this, 4, 0, -3.4e38, 3.4e38, true); this.orientationZ = new AudioParam(this, 5, 0, -3.4e38, 3.4e38, true);
    this.panningModel = 'equalpower'; this._dm = 'inverse'; this._ref = 1; this._max = 10000; this._roll = 1; this.coneInnerAngle = 360; this.coneOuterAngle = 360; this.coneOuterGain = 0; }
  setPosition(x, y, z) { this.positionX.value = x; this.positionY.value = y; this.positionZ.value = z; } setOrientation(x, y, z) { this.orientationX.value = x; this.orientationY.value = y; this.orientationZ.value = z; }
  get distanceModel() { return this._dm; } set distanceModel(v) { this._dm = v; N.auSet(this._id, 'distModel', DMODEL[v] ?? 1); }
  get refDistance() { return this._ref; } set refDistance(v) { this._ref = +v; N.auSet(this._id, 'refD', +v); } get maxDistance() { return this._max; } set maxDistance(v) { this._max = +v; N.auSet(this._id, 'maxD', +v); }
  get rolloffFactor() { return this._roll; } set rolloffFactor(v) { this._roll = +v; N.auSet(this._id, 'roll', +v); } }
class WaveShaperNode extends AudioNode { constructor(ctx, o) { super(ctx, T.SHAPER); this._c = null; this.oversample = 'none'; if (o && o.curve) this.curve = o.curve; } get curve() { return this._c; } set curve(c) { this._c = c; N.auCurve(this._id, c ? new Float32Array(c) : null); } }
class AnalyserNode extends AudioNode { constructor(ctx) { super(ctx, T.ANALYSER); this._fft = 2048; this.minDecibels = -100; this.maxDecibels = -30; this.smoothingTimeConstant = .8; this._prev = null; }
  get fftSize() { return this._fft; } set fftSize(v) { this._fft = v | 0; } get frequencyBinCount() { return this._fft / 2; }
  _time() { return new Float32Array(N.auSamples(this._id, this._fft)); }
  getFloatTimeDomainData(a) { const s = this._time(); a.set(s.subarray(0, a.length)); } getByteTimeDomainData(a) { const s = this._time(); for (let i = 0; i < a.length && i < s.length; i++) a[i] = Math.max(0, Math.min(255, 128 + s[i] * 128)); }
  _spec() { const n = this._fft, s = this._time(); const re = new Float64Array(n), im = new Float64Array(n); for (let i = 0; i < n; i++) re[i] = s[i] * (.5 - .5 * Math.cos(2 * Math.PI * i / n)); fft(re, im);
    const out = new Float32Array(n / 2); if (!this._prev || this._prev.length !== n / 2) this._prev = new Float32Array(n / 2); const k = this.smoothingTimeConstant;
    for (let i = 0; i < n / 2; i++) { const m = Math.hypot(re[i], im[i]) / n; this._prev[i] = k * this._prev[i] + (1 - k) * m; out[i] = 20 * Math.log10(this._prev[i] + 1e-12); } return out; }
  getFloatFrequencyData(a) { a.set(this._spec().subarray(0, a.length)); } getByteFrequencyData(a) { const s = this._spec(); for (let i = 0; i < a.length && i < s.length; i++) a[i] = Math.max(0, Math.min(255, 255 * (s[i] - this.minDecibels) / (this.maxDecibels - this.minDecibels))); } }
function fft(re, im) { const n = re.length; for (let i = 1, j = 0; i < n; i++) { let b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) { [re[i], re[j]] = [re[j], re[i]]; [im[i], im[j]] = [im[j], im[i]]; } }
  for (let len = 2; len <= n; len <<= 1) { const a = -2 * Math.PI / len, wr = Math.cos(a), wi = Math.sin(a); for (let i = 0; i < n; i += len) { let cr = 1, ci = 0; for (let j = 0; j < len / 2; j++) { const ur = re[i + j], ui = im[i + j], vr = re[i + j + len / 2] * cr - im[i + j + len / 2] * ci, vi = re[i + j + len / 2] * ci + im[i + j + len / 2] * cr; re[i + j] = ur + vr; im[i + j] = ui + vi; re[i + j + len / 2] = ur - vr; im[i + j + len / 2] = ui - vi; const t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t; } } } }
class ChannelMergerNode extends AudioNode { constructor(ctx, n) { const k = typeof n === 'number' ? n : n && n.numberOfInputs || 6; super(ctx, T.MERGER, k, k, 1); } }
class ChannelSplitterNode extends AudioNode { constructor(ctx, n) { const k = typeof n === 'number' ? n : n && n.numberOfOutputs || 6; super(ctx, T.SPLITTER, k, 1, k); } }
class PeriodicWave { constructor(ctx, o) { o = o || {}; this._re = new Float32Array(o.real || [0, 0]); this._im = new Float32Array(o.imag || [0, 1]); } }
// an AudioBuffer: channels as Float32Arrays; the mixer gets a copy when a source or convolver uses it (again if it changed)
class AudioBuffer {
  constructor(o) { this.numberOfChannels = Math.max(1, o.numberOfChannels | 0 || 1); this.length = Math.max(1, o.length | 0); this.sampleRate = +o.sampleRate || 48000; this._ch = []; for (let i = 0; i < this.numberOfChannels; i++) this._ch.push(o._data ? o._data[i] : new Float32Array(this.length)); this._id = 0; this._dirty = true; }
  get duration() { return this.length / this.sampleRate; }
  getChannelData(i) { this._dirty = true; return this._ch[i]; }
  copyFromChannel(dst, c, off) { dst.set(this._ch[c].subarray(off || 0, (off || 0) + dst.length)); } copyToChannel(src, c, off) { this._ch[c].set(src, off || 0); this._dirty = true; }
  _native() { if (this._dirty || !this._id) { if (this._id) N.auBufferFree(this._id); this._id = N.auBuffer(this._ch, this.sampleRate); this._dirty = false; } return this._id; }
}
class AudioListener { constructor(ctx) { this._c = ctx; const self = this; const mk = (v) => ({ _v: v, get value() { return this._v; }, set value(x) { this._v = +x; self._send(); }, setValueAtTime(x) { this.value = x; }, linearRampToValueAtTime(x) { this.value = x; }, setTargetAtTime(x) { this.value = x; }, cancelScheduledValues() {} });
    this.positionX = mk(0); this.positionY = mk(0); this.positionZ = mk(0); this.forwardX = mk(0); this.forwardY = mk(0); this.forwardZ = mk(-1); this.upX = mk(0); this.upY = mk(1); this.upZ = mk(0); }
  _send() { N.auListener(this.positionX._v, this.positionY._v, this.positionZ._v, this.forwardX._v, this.forwardY._v, this.forwardZ._v, this.upX._v, this.upY._v, this.upZ._v); }
  setPosition(x, y, z) { this.positionX._v = x; this.positionY._v = y; this.positionZ._v = z; this._send(); } setOrientation(fx, fy, fz, ux, uy, uz) { Object.assign(this.forwardX, { _v: fx }); this.forwardY._v = fy; this.forwardZ._v = fz; this.upX._v = ux; this.upY._v = uy; this.upZ._v = uz; this._send(); } }
class BaseAudioContext extends EventTarget {
  constructor() { super(); this.sampleRate = N.auOpen(); this._state = 'running'; this.destination = new AudioDestinationNode(this); this.destination._id = 1; this.destination.maxChannelCount = 2; this.listener = new AudioListener(this); this.audioWorklet = { addModule: () => Promise.reject(new DOMException('AudioWorklet', 'NotSupportedError')) }; this.onstatechange = null; }
  get currentTime() { return N.auTime(); } get state() { return this._state; } get baseLatency() { return 512 / this.sampleRate; } get outputLatency() { return 0.02; }
  getOutputTimestamp() { return { contextTime: this.currentTime, performanceTime: performance.now() }; }
  _setState(s) { if (s === this._state) return; this._state = s; N.auRunning(s === 'running'); const e = new Event('statechange'); if (this.onstatechange) this.onstatechange(e); this.dispatchEvent(e); }
  resume() { this._setState('running'); return Promise.resolve(); } suspend() { this._setState('suspended'); return Promise.resolve(); } close() { this._setState('closed'); return Promise.resolve(); }
  createGain() { return new GainNode(this); } createOscillator() { return new OscillatorNode(this); } createBufferSource() { return new AudioBufferSourceNode(this); } createConstantSource() { return new ConstantSourceNode(this); }
  createBiquadFilter() { return new BiquadFilterNode(this); } createDelay(m) { return new DelayNode(this, { maxDelayTime: m || 1 }); } createDynamicsCompressor() { return new DynamicsCompressorNode(this); } createConvolver() { return new ConvolverNode(this); }
  createStereoPanner() { return new StereoPannerNode(this); } createPanner() { return new PannerNode(this); } createWaveShaper() { return new WaveShaperNode(this); } createAnalyser() { return new AnalyserNode(this); }
  createChannelMerger(n) { return new ChannelMergerNode(this, n || 6); } createChannelSplitter(n) { return new ChannelSplitterNode(this, n || 6); }
  createPeriodicWave(re, im) { return new PeriodicWave(this, { real: re, imag: im }); }
  createBuffer(ch, len, rate) { return new AudioBuffer({ numberOfChannels: ch, length: len, sampleRate: rate }); }
  createMediaElementSource(el) { const n = new GainNode(this); n.mediaElement = el; return n; } createMediaStreamSource() { return new GainNode(this); } createMediaStreamDestination() { const n = new GainNode(this); n.stream = { getTracks: () => [], getAudioTracks: () => [] }; return n; }
  createScriptProcessor() { const n = new GainNode(this); n.onaudioprocess = null; return n; } createIIRFilter() { return new BiquadFilterNode(this); }
  decodeAudioData(data, ok, fail) { return new Promise((res, rej) => { const u8 = data instanceof ArrayBuffer || Object.prototype.toString.call(data) === '[object ArrayBuffer]' ? new Uint8Array(data) : new Uint8Array(data.buffer || data);
      setTimeout(() => { const chans = N.auDecode(u8, this.sampleRate); if (!chans || !chans.length) { const e = new DOMException('Unable to decode audio data', 'EncodingError'); if (fail) fail(e); return rej(e); }
        const arrs = chans.map(b => new Float32Array(b)); const buf = new AudioBuffer({ numberOfChannels: arrs.length, length: arrs[0].length, sampleRate: this.sampleRate, _data: arrs }); if (ok) ok(buf); res(buf); }, 0); }); }
}
class AudioContext extends BaseAudioContext { constructor(o) { super(); } }
class OfflineAudioContext extends BaseAudioContext { constructor(ch, len, rate) { super(); this.length = typeof ch === 'object' ? ch.length : len; } startRendering() { return Promise.resolve(this.createBuffer(2, this.length || 1, this.sampleRate)); } }
// each frame: the sources that ended get onended
G.__pwAudioTick = () => { if (!N.auEnded) return; for (const id of N.auEnded()) { const n = live.get(id); if (n) n._ended(); } };
Object.assign(G, { AudioContext, webkitAudioContext: AudioContext, OfflineAudioContext, BaseAudioContext, AudioNode, AudioParam, AudioBuffer, GainNode, OscillatorNode, AudioBufferSourceNode, BiquadFilterNode, DelayNode, DynamicsCompressorNode, ConvolverNode, StereoPannerNode, PannerNode, WaveShaperNode, AnalyserNode, ConstantSourceNode, ChannelMergerNode, ChannelSplitterNode, PeriodicWave, AudioScheduledSourceNode, AudioDestinationNode, AudioListener });
})();
