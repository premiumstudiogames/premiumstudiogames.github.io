// Web Audio on the engine: the graph a page builds (oscillators, buffer sources, gains, filters, delays, compressors,
// convolution reverb, panners, wave shapers, analysers, constant sources, merger / splitter) is mixed here, sample-exact,
// in blocks of 128 frames on the sound device's thread. The JavaScript side (runtime/audio.js) is the browser's API and
// sends what it does as commands; times are the context's (seconds since it started).
#include "pw.h"
#include <miniaudio.h>
#include <mutex>
#include <atomic>
#include <unordered_map>
#include <memory>
#include <cmath>
#include <complex>
#include <algorithm>
#include <deque>
#include <thread>
#include <chrono>
#include <functional>

namespace pw {
static const int Q = 128;
using Buf = std::vector<float>;
struct ABuffer { std::vector<Buf> ch; float rate = 48000; size_t len() const { return ch.empty() ? 0 : ch[0].size(); } };
struct Node;
// ---- AudioParam: a value over time (events) plus what other nodes put into it
struct Ev { int type; double t, v, tc, dur; std::shared_ptr<Buf> curve; };   // 0 set 1 linear 2 exp 3 target 4 curve
struct Param {
  // the value over time. Events are consumed as the sound reaches them, so working out a sample costs the same however long
  // the game has been automating this value (it used to go through every event ever set, every sample: a value the game moves
  // each frame — a volume, an engine's pitch — slowed the whole mix down more and more until the sound broke up and lagged)
  double value = 0, def = 0, mn = -3.4e38, mx = 3.4e38; bool krate = false;
  double baseT = 0;   // value holds from baseT (a ramp to the next event starts here)
  std::vector<Ev> ev; size_t h = 0;   // the events not reached yet (from h)
  int act = -1; Ev on{}; double onV0 = 0;   // an ongoing setTarget (3) or value curve (4), started by an event already passed
  std::vector<std::pair<int, int>> in;   // node id, output
  float out[Q]; float cur = 0;
  double held(double t) const {   // the value from the events already passed
    if (act == 3) return on.v + (onV0 - on.v) * std::exp(-(t - on.t) / std::max(1e-9, on.tc));
    if (act == 4 && on.curve && !on.curve->empty()) { const Buf& c = *on.curve; double rel = (t - on.t) / std::max(1e-9, on.dur); if (rel >= 1) return c.back(); if (rel <= 0) return c.front();
      double k = rel * (c.size() - 1); size_t a = (size_t)k; double f = k - a; return c[a] + (c[std::min(a + 1, c.size() - 1)] - c[a]) * f; }
    return value; }
  double at(double t) {
    while (h < ev.size() && ev[h].t <= t) { const Ev& e = ev[h];
      if (e.type == 3) { onV0 = held(e.t); value = onV0; baseT = e.t; on = e; act = 3; }
      else if (e.type == 4) { value = held(e.t); baseT = e.t; on = e; act = 4; }
      else { value = e.v; baseT = e.t; act = -1; }
      h++; }
    if (act == 4 && t >= on.t + on.dur) { value = held(t); baseT = on.t + on.dur; act = -1; }
    if (h < ev.size() && (ev[h].type == 1 || ev[h].type == 2)) { const Ev& e = ev[h]; double t0 = baseT, v0 = act >= 0 ? held(baseT) : value;
      double f = e.t > t0 ? std::clamp((t - t0) / (e.t - t0), 0.0, 1.0) : 1.0;
      if (e.type == 1) return v0 + (e.v - v0) * f; if (v0 * e.v > 0) return v0 * std::pow(e.v / v0, f); return f >= 1 ? e.v : v0; }
    return held(t); }
  void compact() { if (h) { ev.erase(ev.begin(), ev.begin() + h); h = 0; } }
  bool still() const { return ev.empty() && act < 0; }
  // the value now becomes the start of what comes next (setting .value, or a ramp put on a value that was standing still)
  void settle(double now) { if (act >= 0) { value = held(now); act = -1; } baseT = now; }
};
struct Node {
  int id = 0, type = 0, chans = 2; bool ended = false, started = false, stopped = false, endSent = false; double start = 1e30, stop = 1e30, offset = 0, duration = -1;
  std::vector<std::pair<int, int>> in[8];   // per input: (node, output)
  std::vector<Buf> out[2]; long long stamp = -1;   // per output: channels x Q
  std::vector<Buf> scr[8];   // scratch inputs, kept between blocks (no allocation on the sound thread)
  bool quiet = false; long long quietFrames = 0;   // this block's output is silence (nothing upstream sounds, tails rung out)
  std::unordered_map<int, Param> p;   // params by index
  // kind specifics
  int wave = 0; std::vector<float> table; double phase = 0;   // oscillator (custom: table)
  std::shared_ptr<ABuffer> buf; double pos = 0; bool loop = false; double loopStart = 0, loopEnd = 0;   // buffer source
  int ftype = 0; double z[2][4] = {{0}};   // biquad state per channel
  std::vector<Buf> dline; size_t dpos = 0;   // delay
  double env = 0; float reduction = 0;   // compressor
  std::vector<float> curve; int oversample = 0;   // wave shaper
  // convolver
  std::shared_ptr<ABuffer> ir; bool normalize = true; struct Conv { int parts = 0; std::vector<std::vector<std::complex<float>>> H, X; std::vector<float> inBlock, outBlock, overlap; int fill = 0; size_t xpos = 0; }; std::vector<Conv> conv; std::vector<Buf> convOut;
  // panner
  int model = 0, distModel = 1; double refD = 1, maxD = 10000, roll = 1, coneIn = 360, coneOut = 360, coneGain = 0;
  // analyser
  std::vector<float> ring; size_t ringPos = 0; int fftSize = 2048;
  int outputs = 1, inputs = 1;
};
struct Engine {
  ma_device dev{}; bool ok = false; double rate = 48000; std::atomic<long long> frames{0}; std::mutex mx; std::vector<std::function<void()>> cmds;
  std::unordered_map<int, std::unique_ptr<Node>> nodes; std::unordered_map<int, std::shared_ptr<ABuffer>> bufs; int nextBuf = 1;
  std::vector<int> endedOut; std::mutex endMx; bool running = true;
  double lx = 0, ly = 0, lz = 0, fx = 0, fy = 0, fz = -1, ux = 0, uy = 1, uz = 0;   // listener
  float mix[Q * 2]; int mixLeft = 0; long long quantum = 0;
  std::vector<std::function<void()>> run;   // the commands being applied (capacity kept)
  std::vector<int> freeIds, freeRun;   // nodes the page let go of: removed together, once per block
  std::vector<std::unique_ptr<Node>> trash; std::mutex trashMx;   // deleted on the page's thread, never on the sound thread
};
static Engine* E = nullptr;
enum { DEST = 1, GAIN, OSC, BUFSRC, BIQUAD, DELAY, COMP, CONVOLVER, STEREOPAN, PANNER, SHAPER, ANALYSER, CONSTSRC, MERGER, SPLITTER, MEDIA };

static void evalParam(Param& P, double t0) ;
static const std::vector<Buf>& pull(int id, int output);
// mix a node's input into chans channels (up / down mixing like the speakers rules)
static void zeroOut(std::vector<Buf>& v, int ch) { if ((int)v.size() != ch) v.resize(ch); for (auto& b : v) { if (b.size() != (size_t)Q) b.assign(Q, 0.f); else std::fill(b.begin(), b.end(), 0.f); } }
// is everything feeding this input silent this block? (pulls them, so they are up to date)
static bool inSilent(Node& n, int input) { for (auto [src, o] : n.in[input]) { auto it = E->nodes.find(src); if (it == E->nodes.end()) continue; pull(src, o); if (!it->second->quiet) return false; } return true; }
static void mixInput(Node& n, int input, std::vector<Buf>& dst, int chans) {
  zeroOut(dst, chans);
  for (auto [src, o] : n.in[input]) { auto it = E->nodes.find(src); if (it == E->nodes.end()) continue; const auto& s = pull(src, o); int sc = (int)s.size(); if (!sc || it->second->quiet) continue;
    for (int c = 0; c < chans; c++) { float* d = dst[c].data();
      if (sc == chans) { const float* x = s[c].data(); for (int i = 0; i < Q; i++) d[i] += x[i]; }
      else if (sc == 1) { const float* x = s[0].data(); for (int i = 0; i < Q; i++) d[i] += x[i]; }
      else if (chans == 1) { for (int k = 0; k < sc; k++) { const float* x = s[k].data(); for (int i = 0; i < Q; i++) d[i] += x[i] * (sc == 2 ? .5f : 1.f / sc); } }
      else { const float* x = s[std::min(c, sc - 1)].data(); for (int i = 0; i < Q; i++) d[i] += x[i]; } } } }
static int inputChannels(Node& n, int input) { int m = 1; for (auto [src, o] : n.in[input]) { auto it = E->nodes.find(src); if (it == E->nodes.end()) continue; const auto& s = pull(src, o); m = std::max(m, (int)s.size()); } return m; }
static void evalParam(Param& P, double t0) {
  double dt = 1.0 / E->rate;
  if (P.still()) { float v = (float)std::clamp(P.value, P.mn, P.mx); for (int i = 0; i < Q; i++) P.out[i] = v; }
  else if (P.krate) { float v = (float)std::clamp(P.at(t0), P.mn, P.mx); for (int i = 0; i < Q; i++) P.out[i] = v; }
  else for (int i = 0; i < Q; i++) P.out[i] = (float)std::clamp(P.at(t0 + i * dt), P.mn, P.mx);
  for (auto [src, o] : P.in) { if (!E->nodes.count(src)) continue; const auto& s = pull(src, o); if (s.empty()) continue; for (int i = 0; i < Q; i++) { float v = 0; for (auto& c : s) v += c[i]; P.out[i] += v / s.size(); } }
  P.cur = P.out[Q - 1];
  P.compact(); }
// ---- FFT (radix 2) for the convolver and analysers
static void fft(std::vector<std::complex<float>>& a, bool inv) { size_t n = a.size();
  for (size_t i = 1, j = 0; i < n; i++) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap(a[i], a[j]); }
  for (size_t len = 2; len <= n; len <<= 1) { double ang = 2 * M_PI / len * (inv ? 1 : -1); std::complex<float> wl((float)std::cos(ang), (float)std::sin(ang));
    for (size_t i = 0; i < n; i += len) { std::complex<float> w(1); for (size_t j = 0; j < len / 2; j++) { auto u = a[i + j], v = a[i + j + len / 2] * w; a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl; } } }
  if (inv) for (auto& x : a) x /= (float)n; }
static const int CB = 256;   // convolution block (frames)
static void convSetup(Node& n) {
  n.conv.clear(); if (!n.ir || !n.ir->len()) return; int irc = (int)n.ir->ch.size(); size_t L = n.ir->len();
  float scale = 1; if (n.normalize) { double pw = 0; for (auto& c : n.ir->ch) for (float v : c) pw += (double)v * v; pw = std::sqrt(pw / (irc * (double)L)); if (pw < 0.000125) pw = 0.000125; scale = (float)(0.00125 / pw); if (irc == 2) scale *= 1.0f; }   // like browsers (GainCalibration)
  for (int c = 0; c < std::max(2, irc); c++) { Node::Conv cv; const Buf& h = n.ir->ch[std::min(c, irc - 1)]; cv.parts = (int)((L + CB - 1) / CB);
    for (int p = 0; p < cv.parts; p++) { std::vector<std::complex<float>> H(2 * CB); for (int i = 0; i < CB; i++) { size_t k = (size_t)p * CB + i; H[i] = k < L ? h[k] * scale : 0.f; } fft(H, false); cv.H.push_back(std::move(H)); }
    cv.X.assign(cv.parts, std::vector<std::complex<float>>(2 * CB)); cv.inBlock.assign(CB, 0); cv.outBlock.assign(CB, 0); cv.overlap.assign(CB, 0); cv.fill = 0; n.conv.push_back(std::move(cv)); } }
static void convRun(Node::Conv& cv, const float* x, float* y) {   // CB-latency partitioned convolution
  for (int i = 0; i < Q; i++) { y[i] = cv.outBlock[cv.fill + i]; cv.inBlock[cv.fill + i] = x[i]; }
  cv.fill += Q; if (cv.fill < CB) return; cv.fill = 0;
  // the new block's spectrum, newest first
  cv.xpos = (cv.xpos + cv.parts - 1) % cv.parts; auto& X = cv.X[cv.xpos]; std::fill(X.begin(), X.end(), 0.f); for (int i = 0; i < CB; i++) X[i] = cv.inBlock[i]; fft(X, false);
  std::vector<std::complex<float>> acc(2 * CB, 0.f); for (int p = 0; p < cv.parts; p++) { const auto& Xp = cv.X[(cv.xpos + p) % cv.parts]; const auto& H = cv.H[p]; for (int k = 0; k < 2 * CB; k++) acc[k] += Xp[k] * H[k]; }
  fft(acc, true); for (int i = 0; i < CB; i++) { cv.outBlock[i] = acc[i].real() + cv.overlap[i]; cv.overlap[i] = acc[CB + i].real(); } }
// ---- biquads (Audio EQ cookbook, like browsers)
static void biquadCoefs(int type, double f, double Q_, double gain, double rate, double* b, double* a) {
  double nyq = rate / 2; f = std::clamp(f, 0.0, nyq); double w = 2 * M_PI * f / rate; double A = std::pow(10, gain / 40); double cw = std::cos(w), sw = std::sin(w);
  double alpha; double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
  switch (type) {
    case 0: { double qd = std::pow(10, Q_ / 20); alpha = sw / (2 * qd); b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break; }   // lowpass (Q in dB)
    case 1: { double qd = std::pow(10, Q_ / 20); alpha = sw / (2 * qd); b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break; }   // highpass
    case 2: alpha = sw / (2 * std::max(Q_, 1e-4)); b0 = alpha; b1 = 0; b2 = -alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;   // bandpass
    case 3: { alpha = sw / 2 * std::sqrt(2.0); double s = 2 * std::sqrt(A) * alpha; b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s); a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s; break; }   // lowshelf
    case 4: { alpha = sw / 2 * std::sqrt(2.0); double s = 2 * std::sqrt(A) * alpha; b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s); a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s; break; }   // highshelf
    case 5: alpha = sw / (2 * std::max(Q_, 1e-4)); b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; break;   // peaking
    case 6: alpha = sw / (2 * std::max(Q_, 1e-4)); b0 = 1; b1 = -2 * cw; b2 = 1; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break;   // notch
    case 7: alpha = sw / (2 * std::max(Q_, 1e-4)); b0 = 1 - alpha; b1 = -2 * cw; b2 = 1 + alpha; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; break; }   // allpass
  b[0] = b0 / a0; b[1] = b1 / a0; b[2] = b2 / a0; a[1] = a1 / a0; a[2] = a2 / a0; }
static float oscSample(int wave, double ph, double dph, const std::vector<float>& table) {
  auto blep = [](double t, double dt) -> double { if (t < dt) { t /= dt; return t + t - t * t - 1; } if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; } return 0; };
  switch (wave) {
    case 0: return (float)std::sin(2 * M_PI * ph);
    case 1: { double v = ph < .5 ? 1 : -1; v += blep(ph, dph); v -= blep(std::fmod(ph + .5, 1.0), dph); return (float)v; }   // square
    case 2: { double v = 2 * ph - 1; v -= blep(ph, dph); return (float)v; }   // sawtooth
    case 3: return (float)(ph < .25 ? 4 * ph : ph < .75 ? 2 - 4 * ph : 4 * ph - 4);   // triangle
    default: { if (table.empty()) return 0; double k = ph * table.size(); size_t a = (size_t)k % table.size(); double f = k - std::floor(k); return (float)(table[a] + (table[(a + 1) % table.size()] - table[a]) * f); } } }
// ---- one node's block
static const std::vector<Buf>& pull(int id, int output) {
  static const std::vector<Buf> none; auto it = E->nodes.find(id); if (it == E->nodes.end()) return none; Node& n = *it->second; output = std::clamp(output, 0, 1);
  if (n.stamp == E->quantum) return n.out[output]; n.stamp = E->quantum;
  double t0 = E->quantum * (double)Q / E->rate, dt = 1.0 / E->rate; auto& out = n.out[0];
  auto silent = [&](int ch) { zeroOut(out, ch); };
  auto P = [&](int k) -> Param& { Param& p = n.p[k]; evalParam(p, t0); return p; };
  // a node with nothing sounding into it gives silence at no cost (in a browser, finished sounds stop being processed too);
  // filters, delays and reverbs first let their tails ring out
  const bool wasQuiet = n.quiet; n.quiet = false;
  auto hush = [&](int ch) { if (!(wasQuiet && (int)out.size() == ch)) zeroOut(out, ch); n.quiet = true; };
  if (n.type != DEST && n.type != OSC && n.type != CONSTSRC && n.type != BUFSRC) {
    bool s0 = true; int ins = n.type == MERGER ? std::min(n.inputs, 8) : 1; for (int k = 0; k < ins && s0; k++) s0 = inSilent(n, k);
    if (s0) { n.quietFrames += Q; bool tailDone = true;
      if (n.type == BIQUAD) { for (auto& z : n.z) for (double v : z) if (std::fabs(v) > 1e-9) tailDone = false; if (tailDone) for (auto& z : n.z) for (double& v : z) v = 0; }
      else if (n.type == DELAY) tailDone = n.dline.empty() || n.quietFrames > (long long)n.dline[0].size() + Q;
      else if (n.type == CONVOLVER) tailDone = !n.ir || n.quietFrames > (long long)n.ir->len() + 4 * 256 + Q;
      if (tailDone) { int ch = n.type == STEREOPAN || n.type == PANNER || n.type == CONVOLVER ? 2 : std::max(1, (int)out.size()); hush(n.type == MERGER ? n.inputs : ch); if (n.type == SPLITTER) zeroOut(n.out[1], 1); return n.out[output]; } }
    else n.quietFrames = 0; }
  switch (n.type) {
    case DEST: case GAIN: { int ch = n.type == DEST ? 2 : inputChannels(n, 0); mixInput(n, 0, out, ch); if (n.type == GAIN) { Param& g = P(0); for (auto& c : out) for (int i = 0; i < Q; i++) c[i] *= g.out[i]; } break; }
    case OSC: case CONSTSRC: { if (n.ended || t0 + Q * dt <= n.start) { if (!n.ended && t0 >= n.stop) n.ended = true; hush(1); break; }
      Param& f = P(0); Param& d = P(1); silent(1); float* o = out[0].data();
      for (int i = 0; i < Q; i++) { double t = t0 + i * dt; if (t < n.start || t >= n.stop) { if (t >= n.stop && !n.ended) n.ended = true; continue; } n.started = true;
        if (n.type == CONSTSRC) { o[i] = f.out[i]; continue; }
        double fr = f.out[i] * std::pow(2.0, d.out[i] / 1200.0); double dph = fr / E->rate; o[i] = oscSample(n.wave, n.phase, std::fabs(dph), n.table); n.phase += dph; n.phase -= std::floor(n.phase); }
      break; }
    case BUFSRC: { int ch = n.buf ? std::max(1, (int)n.buf->ch.size()) : 1; if (n.ended || t0 + Q * dt <= n.start) { if (!n.ended && t0 >= n.stop) n.ended = true; hush(ch); break; }
      Param& r = P(0); Param& d = P(1); silent(ch); if (!n.buf || !n.buf->len()) { for (int i = 0; i < Q; i++) if (t0 + i * dt >= n.stop) n.ended = true; break; }
      const ABuffer& B = *n.buf; double len = (double)B.len(); double ls = n.loopStart * B.rate, le = n.loopEnd > 0 ? std::min(len, n.loopEnd * B.rate) : len; if (le <= ls) { ls = 0; le = len; }
      double stopAt = n.stop; if (n.duration >= 0 && !n.loop) stopAt = std::min(stopAt, n.start + n.duration);
      for (int i = 0; i < Q; i++) { double t = t0 + i * dt; if (t < n.start) continue; if (t >= stopAt || n.ended) { n.ended = true; continue; }
        if (!n.started) { n.started = true; n.pos = n.offset * B.rate; if (n.loop && n.pos >= le) n.pos = ls + std::fmod(n.pos - ls, le - ls); }
        if (n.loop) { if (n.pos >= le) n.pos = ls + std::fmod(n.pos - ls, std::max(1.0, le - ls)); } else if (n.pos >= len || n.pos < 0) { n.ended = true; continue; }
        size_t a = (size_t)n.pos; double f = n.pos - a; size_t b = a + 1; if (b >= (size_t)len) b = n.loop ? (size_t)ls : a;
        for (int c = 0; c < ch; c++) { const Buf& s = B.ch[c]; out[c][i] = (float)(s[a] + (s[b] - s[a]) * f); }
        n.pos += r.out[i] * std::pow(2.0, d.out[i] / 1200.0) * B.rate / E->rate; }
      break; }
    case BIQUAD: { int ch = inputChannels(n, 0); mixInput(n, 0, out, ch); Param& f = P(0); Param& q = P(1); Param& g = P(2); Param& dt_ = P(3);
      double b[3], a[3]; for (int i = 0; i < Q; i += 16) { biquadCoefs(n.ftype, f.out[i] * std::pow(2.0, dt_.out[i] / 1200.0), q.out[i], g.out[i], E->rate, b, a);
        for (int c = 0; c < ch && c < 2; c++) { double* z = n.z[c]; for (int k = i; k < std::min(Q, i + 16); k++) { double x = out[c][k]; double y = b[0] * x + b[1] * z[0] + b[2] * z[1] - a[1] * z[2] - a[2] * z[3]; if (!std::isfinite(y)) { y = 0; z[0] = z[1] = z[2] = z[3] = 0; x = 0; }   // a filter that blew up starts again from silence (one bad value must never silence the game)
            z[1] = z[0]; z[0] = x; z[3] = z[2]; z[2] = y; if (std::fabs(y) < 1e-30) y = 0; out[c][k] = (float)y; } } }
      break; }
    case DELAY: { int ch = std::max(1, inputChannels(n, 0)); auto& in = n.scr[0]; mixInput(n, 0, in, ch); Param& d = P(0); if ((int)n.dline.size() != ch) n.dline.assign(ch, Buf(n.dline.empty() ? (size_t)(E->rate * 3) : n.dline[0].size(), 0.f));
      silent(ch); size_t L = n.dline[0].size();
      for (int i = 0; i < Q; i++) { double ds = std::clamp((double)d.out[i] * E->rate, 0.0, (double)L - 2); for (int c = 0; c < ch; c++) { Buf& dl = n.dline[c]; dl[n.dpos] = in[c][i]; double rp = (double)n.dpos - ds; while (rp < 0) rp += L; size_t a = (size_t)rp; double f = rp - a; out[c][i] = (float)(dl[a] + (dl[(a + 1) % L] - dl[a]) * f); } n.dpos = (n.dpos + 1) % L; }
      break; }
    case COMP: { int ch = std::max(1, inputChannels(n, 0)); mixInput(n, 0, out, ch); Param& th = P(0); Param& kn = P(1); Param& ra = P(2); Param& at = P(3); Param& re = P(4);
      double att = std::exp(-1.0 / (std::max(1e-4, (double)at.out[0]) * E->rate)), rel = std::exp(-1.0 / (std::max(1e-4, (double)re.out[0]) * E->rate)); double T = th.out[0], K = kn.out[0], R = std::max(1.0, (double)ra.out[0]);
      double makeup = 0; { double full = 0 - T; double c = full > K / 2 ? T + K / 2 + (full - K / 2) / R - 0 : 0; (void)c; makeup = std::pow(10, -((T - T / R) * 0.6) / 20 * 0); }
      for (int i = 0; i < Q; i++) { double pk = 0; for (int c = 0; c < ch; c++) pk = std::max(pk, (double)std::fabs(out[c][i])); double db = pk > 1e-6 ? 20 * std::log10(pk) : -120;
        double over = db - T, gr; if (over <= -K / 2) gr = 0; else if (over >= K / 2) gr = over - over / R; else { double x = over + K / 2; gr = (1 - 1 / R) * x * x / (2 * std::max(K, 1e-6)); }
        n.env = gr > n.env ? att * n.env + (1 - att) * gr : rel * n.env + (1 - rel) * gr; double g = std::pow(10, -n.env / 20) * makeup; for (int c = 0; c < ch; c++) out[c][i] = (float)(out[c][i] * g); }
      n.reduction = (float)-n.env; break; }
    case CONVOLVER: { auto& in = n.scr[0]; mixInput(n, 0, in, 2); silent(2); if (n.conv.empty()) break; for (int c = 0; c < 2 && c < (int)n.conv.size(); c++) convRun(n.conv[c], in[c].data(), out[c].data()); break; }
    case STEREOPAN: { int ich = inputChannels(n, 0); auto& in = n.scr[0]; mixInput(n, 0, in, std::min(2, ich)); Param& p = P(0); silent(2);
      for (int i = 0; i < Q; i++) { double pan = std::clamp((double)p.out[i], -1.0, 1.0);
        if (ich == 1) { double x = (pan + 1) / 2; out[0][i] = (float)(in[0][i] * std::cos(x * M_PI / 2)); out[1][i] = (float)(in[0][i] * std::sin(x * M_PI / 2)); }
        else { double x = pan <= 0 ? pan + 1 : pan; double gl = std::cos(x * M_PI / 2), gr = std::sin(x * M_PI / 2);
          if (pan <= 0) { out[0][i] = (float)(in[0][i] + in[1][i] * gl); out[1][i] = (float)(in[1][i] * gr); } else { out[0][i] = (float)(in[0][i] * gl); out[1][i] = (float)(in[1][i] + in[0][i] * gr); } } }
      break; }
    case PANNER: { auto& in = n.scr[0]; mixInput(n, 0, in, 1); silent(2); Param& px = P(0); Param& py = P(1); Param& pz = P(2);
      double dx = px.out[0] - E->lx, dy = py.out[0] - E->ly, dz = pz.out[0] - E->lz; double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
      // azimuth in the listener's frame
      double rx = E->fy * E->uz - E->fz * E->uy, ry = E->fz * E->ux - E->fx * E->uz, rz = E->fx * E->uy - E->fy * E->ux; double rl = std::sqrt(rx * rx + ry * ry + rz * rz) + 1e-9; rx /= rl; ry /= rl; rz /= rl;
      double az = dist > 1e-6 ? std::asin(std::clamp((dx * rx + dy * ry + dz * rz) / dist, -1.0, 1.0)) : 0; double pan = (az / (M_PI / 2) + 1) / 2;
      double D = std::max(dist, 0.0), g = 1; if (n.distModel == 0) g = 1 - n.roll * (std::clamp(D, n.refD, n.maxD) - n.refD) / std::max(1e-9, n.maxD - n.refD); else if (n.distModel == 1) g = n.refD / (n.refD + n.roll * (std::max(D, n.refD) - n.refD)); else g = std::pow(std::max(D, n.refD) / n.refD, -n.roll);
      double gl = std::cos(pan * M_PI / 2) * g, gr = std::sin(pan * M_PI / 2) * g; for (int i = 0; i < Q; i++) { out[0][i] = (float)(in[0][i] * gl); out[1][i] = (float)(in[0][i] * gr); }
      break; }
    case SHAPER: { int ch = std::max(1, inputChannels(n, 0)); mixInput(n, 0, out, ch); if (n.curve.size() < 2) break; size_t L = n.curve.size();
      for (auto& c : out) for (int i = 0; i < Q; i++) { double v = (std::clamp((double)c[i], -1.0, 1.0) + 1) / 2 * (L - 1); size_t a = (size_t)v; double f = v - a; c[i] = (float)(n.curve[a] + (n.curve[std::min(a + 1, L - 1)] - n.curve[a]) * f); }
      break; }
    case ANALYSER: { int ch = std::max(1, inputChannels(n, 0)); mixInput(n, 0, out, ch); if (n.ring.size() != 32768) n.ring.assign(32768, 0.f); for (int i = 0; i < Q; i++) { float v = 0; for (auto& c : out) v += c[i]; n.ring[n.ringPos] = v / ch; n.ringPos = (n.ringPos + 1) % n.ring.size(); } break; }
    case MERGER: { silent(n.inputs); for (int k = 0; k < n.inputs && k < 8; k++) { auto& in = n.scr[k]; mixInput(n, k, in, 1); std::copy(in[0].begin(), in[0].end(), out[k].begin()); } break; }
    case SPLITTER: { auto& in = n.scr[0]; int ch = std::max(1, inputChannels(n, 0)); mixInput(n, 0, in, ch); zeroOut(out, 1); zeroOut(n.out[1], 1); std::copy(in[0].begin(), in[0].end(), out[0].begin()); if (ch > 1) std::copy(in[1].begin(), in[1].end(), n.out[1][0].begin()); break; }
    default: silent(1);
  }
  if ((n.type == OSC || n.type == CONSTSRC || n.type == BUFSRC) && n.ended && !n.endSent) { n.endSent = true; std::lock_guard<std::mutex> l(E->endMx); E->endedOut.push_back(n.id); }
  return n.out[output]; }
// many sounds at once never crack into harsh clipping: above 0.9 the peak is rounded off smoothly (never past 1)
static inline float soft(float x) { float a = std::fabs(x); if (!(a > 0.9f)) return std::isfinite(x) ? x : 0.f; return std::copysign(0.9f + 0.1f * std::tanh((a - 0.9f) / 0.1f), x); }
static void render(float* o, ma_uint32 frames) {
  ma_uint32 done = 0;
  while (done < frames) {
    if (E->mixLeft == 0) {
      { { std::lock_guard<std::mutex> l(E->mx); E->run.swap(E->cmds); E->freeRun.swap(E->freeIds); } for (auto& f : E->run) f(); E->run.clear();
        // the nodes the page let go of: out of the graph together (one pass, however many), deleted later off this thread
        if (!E->freeRun.empty()) { auto& F = E->freeRun; std::sort(F.begin(), F.end()); auto gone = [&](int id) { return std::binary_search(F.begin(), F.end(), id); };
          { std::lock_guard<std::mutex> l(E->trashMx); for (int id : F) { auto it = E->nodes.find(id); if (it == E->nodes.end()) continue; E->trash.push_back(std::move(it->second)); E->nodes.erase(it); } }
          for (auto& [k, n] : E->nodes) { for (auto& v : n->in) if (!v.empty()) v.erase(std::remove_if(v.begin(), v.end(), [&](auto& p) { return gone(p.first); }), v.end());
            for (auto& [pk, P] : n->p) if (!P.in.empty()) P.in.erase(std::remove_if(P.in.begin(), P.in.end(), [&](auto& p) { return gone(p.first); }), P.in.end()); }
          F.clear(); } }
      auto& d = pull(1, 0); for (int i = 0; i < Q; i++) { float l = d.size() > 0 ? d[0][i] : 0, r = d.size() > 1 ? d[1][i] : l; E->mix[i * 2] = soft(l); E->mix[i * 2 + 1] = soft(r); }
      E->quantum++; E->mixLeft = Q; }
    ma_uint32 take = std::min<ma_uint32>(frames - done, (ma_uint32)E->mixLeft); int off = Q - E->mixLeft;
    std::memcpy(o + done * 2, E->mix + off * 2, take * 2 * sizeof(float)); done += take; E->mixLeft -= take; }
  { static FILE* dump = nullptr; static bool tried = false; if (!tried) { tried = true; const char* f = std::getenv("PW_AUDIO_DUMP"); if (f && *f) dump = std::fopen(f, "wb"); }
    if (dump) std::fwrite(o, sizeof(float), frames * 2, dump); }   // tests: what is heard, written out (raw 32-bit float stereo)
  E->frames += frames; }
static void cb(ma_device* d, void* out, const void*, ma_uint32 frames) { (void)d; if (!E->running) { std::memset(out, 0, frames * 2 * sizeof(float)); return; } render((float*)out, frames); }
static void cmd(std::function<void()> f) { if (!E) return; std::lock_guard<std::mutex> l(E->mx); E->cmds.push_back(std::move(f)); }
// when the device can't run (no sound card), blocks still advance on a timer so the page's timing holds
static std::thread* g_fallback = nullptr;

// ---------------------------------------------------------------- JavaScript
PW_FN(auOpen) { if (E) return num(env, E->rate); E = new Engine(); E->cmds.reserve(4096); E->run.reserve(4096); E->freeIds.reserve(4096); E->freeRun.reserve(4096); E->trash.reserve(8192); ma_device_config c = ma_device_config_init(ma_device_type_playback); c.playback.format = ma_format_f32; c.playback.channels = 2; c.sampleRate = 48000; c.dataCallback = cb; c.periodSizeInFrames = 480; c.periods = 3;   // 10 ms blocks, three of them: quick, with room for a busy moment (no crackle)
  if (ma_device_init(nullptr, &c, &E->dev) == MA_SUCCESS) { E->rate = E->dev.sampleRate; E->ok = ma_device_start(&E->dev) == MA_SUCCESS; }
  if (!E->ok) { logLine("audio: no sound device; sound runs silent"); g_fallback = new std::thread([] { std::vector<float> buf(1024 * 2); auto t = std::chrono::steady_clock::now();
      for (;;) { t += std::chrono::microseconds((long long)(1024 * 1e6 / E->rate)); std::this_thread::sleep_until(t); render(buf.data(), 1024); } }); g_fallback->detach(); }
  auto dest = std::make_unique<Node>(); dest->id = 1; dest->type = DEST; E->nodes[1] = std::move(dest); return num(env, E->rate); }
PW_FN(auTime) { return num(env, E ? (double)E->frames.load() / E->rate : 0); }
PW_FN(auRunning) { PW_ARGS(1) if (E) E->running = B(env, a[0]); return undef(env); }
// node(id, type, opts...) — params get their defaults from JS (param(id, k, value, min, max, krate))
PW_FN(auNode) { PW_ARGS(3) int id = I(env, a[0]), type = I(env, a[1]), extra = I(env, a[2]); if (!E) return undef(env);
  // made here, on the page's thread (the sound thread only links it in)
  auto n = std::make_shared<std::unique_ptr<Node>>(std::make_unique<Node>()); Node& N_ = **n; N_.id = id; N_.type = type; N_.inputs = type == MERGER ? std::max(1, extra) : 1; N_.outputs = type == SPLITTER ? std::max(1, extra) : 1;
  if (type == DELAY) N_.dline.assign(1, Buf((size_t)(E->rate * std::max(0.01, extra / 1000.0)) + 4, 0.f));
  cmd([id, n] { E->nodes[id] = std::move(*n); }); return undef(env); }
PW_FN(auFree) { PW_ARGS(1) int id = I(env, a[0]); if (!E) return undef(env); { std::lock_guard<std::mutex> l(E->mx); E->freeIds.push_back(id); } return undef(env); }
// connect(src, output, dst, input) / connect to a param: (src, output, dst, -1-param)
PW_FN(auConnect) { PW_ARGS(4) int s = I(env, a[0]), o = I(env, a[1]), d = I(env, a[2]), i = I(env, a[3]); cmd([=] { auto it = E->nodes.find(d); if (it == E->nodes.end()) return; if (i >= 0) { auto& v = it->second->in[std::min(i, 7)]; if (std::find(v.begin(), v.end(), std::make_pair(s, o)) == v.end()) v.push_back({s, o}); }
    else { auto& P = it->second->p[-1 - i]; if (std::find(P.in.begin(), P.in.end(), std::make_pair(s, o)) == P.in.end()) P.in.push_back({s, o}); } }); return undef(env); }
// disconnect(src, dst or -1 for all, output or -1)
PW_FN(auDisconnect) { PW_ARGS(3) int s = I(env, a[0]), d = I(env, a[1]), o = I(env, a[2]); cmd([=] { for (auto& [k, n] : E->nodes) { if (d >= 0 && k != d) continue; auto pred = [&](auto& p) { return p.first == s && (o < 0 || p.second == o); };
      for (auto& v : n->in) v.erase(std::remove_if(v.begin(), v.end(), pred), v.end()); for (auto& [pk, P] : n->p) P.in.erase(std::remove_if(P.in.begin(), P.in.end(), pred), P.in.end()); } }); return undef(env); }
PW_FN(auParam) { PW_ARGS(6) int id = I(env, a[0]), k = I(env, a[1]); double v = D(env, a[2]), mn = D(env, a[3]), mx = D(env, a[4]); bool kr = B(env, a[5]); cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Param& P = it->second->p[k]; P.value = P.def = v; P.mn = mn; P.mx = mx; P.krate = kr; P.baseT = 0; P.act = -1; }); return undef(env); }
// value(id, k, v): the value now (also clears events, like setting .value in a browser)
PW_FN(auValue) { PW_ARGS(3) int id = I(env, a[0]), k = I(env, a[1]); double v = D(env, a[2]); cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Param& P = it->second->p[k]; double now = E->quantum * (double)Q / E->rate; P.compact(); P.ev.erase(std::remove_if(P.ev.begin(), P.ev.end(), [&](const Ev& e) { return e.t <= now; }), P.ev.end()); P.act = -1; P.value = v; P.baseT = now; }); return undef(env); }
// event(id, k, type, t, v, tc | dur, curve)
PW_FN(auEvent) { PW_ARGS(7) int id = I(env, a[0]), k = I(env, a[1]), type = I(env, a[2]); double t = D(env, a[3]), v = D(env, a[4]), x = D(env, a[5]); std::shared_ptr<Buf> curve;
  if (type == 4) { size_t n; float* p = (float*)bytes(env, a[6], &n); curve = std::make_shared<Buf>(p, p + n / 4); }
  cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Param& P = it->second->p[k]; double now = E->quantum * (double)Q / E->rate;
    P.compact(); if (P.ev.empty()) P.settle(now);
    Ev e{type, std::max(t, 0.0), v, type == 3 ? x : 0, type == 4 ? x : 0, curve}; auto pos = std::upper_bound(P.ev.begin(), P.ev.end(), e.t, [](double tt, const Ev& q) { return tt < q.t; }); P.ev.insert(pos, e); }); return undef(env); }
// cancel(id, k, t, hold)
PW_FN(auCancel) { PW_ARGS(4) int id = I(env, a[0]), k = I(env, a[1]); double t = D(env, a[2]); bool hold = B(env, a[3]); cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Param& P = it->second->p[k]; P.compact(); double hv = Param(P).at(t);
    P.ev.erase(std::remove_if(P.ev.begin(), P.ev.end(), [&](const Ev& e) { return e.t >= t; }), P.ev.end()); if (hold) P.ev.push_back({0, t, hv, 0, 0, nullptr}); }); return undef(env); }
PW_FN(auParamNow) { PW_ARGS(2) if (!E) return num(env, 0); int id = I(env, a[0]), k = I(env, a[1]); std::lock_guard<std::mutex> l(E->mx); auto it = E->nodes.find(id); if (it == E->nodes.end()) return num(env, 0); auto pi = it->second->p.find(k); return num(env, pi == it->second->p.end() ? 0 : pi->second.cur); }
// start(id, when, offset, duration) / stop(id, when)
PW_FN(auStart) { PW_ARGS(4) int id = I(env, a[0]); double w = D(env, a[1]), off = D(env, a[2]), dur = isNull(env, a[3]) ? -1 : D(env, a[3]); cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Node& n = *it->second; double now = E->quantum * (double)Q / E->rate; n.start = std::max(w, now); n.offset = off; n.duration = dur; n.started = false; n.ended = false; }); return undef(env); }
PW_FN(auStop) { PW_ARGS(2) int id = I(env, a[0]); double w = D(env, a[1]); cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Node& n = *it->second; double now = E->quantum * (double)Q / E->rate; n.stop = std::max(w, now); if (n.start > 1e29) { n.ended = true; } }); return undef(env); }
// settings of a node: set(id, what, number) — wave, filter type, loop, loopStart, loopEnd, normalize, distance model ...
PW_FN(auSet) { PW_ARGS(3) int id = I(env, a[0]); std::string w = S(env, a[1]); double v = D(env, a[2]); cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Node& n = *it->second;
    if (w == "wave") n.wave = (int)v; else if (w == "ftype") n.ftype = (int)v; else if (w == "loop") n.loop = v != 0; else if (w == "loopStart") n.loopStart = v; else if (w == "loopEnd") n.loopEnd = v; else if (w == "normalize") n.normalize = v != 0;
    else if (w == "distModel") n.distModel = (int)v; else if (w == "refD") n.refD = v; else if (w == "maxD") n.maxD = v; else if (w == "roll") n.roll = v; else if (w == "fft") n.fftSize = (int)v; }); return undef(env); }
// buffers: bufNew([Float32Array...], rate) -> id ; the source / convolver uses it
PW_FN(auBuffer) { PW_ARGS(2) auto B = std::make_shared<ABuffer>(); B->rate = F(env, a[1]); uint32_t n = 0; napi_get_array_length(env, a[0], &n);
  for (uint32_t i = 0; i < n; i++) { napi_value v; napi_get_element(env, a[0], i, &v); size_t len; float* p = (float*)bytes(env, v, &len); B->ch.emplace_back(p, p + len / 4); }
  int id = 0; cmd([] {}); { std::lock_guard<std::mutex> l(E->mx); id = E->nextBuf++; } cmd([id, B] { E->bufs[id] = B; }); return inum(env, id); }
PW_FN(auBufferFree) { PW_ARGS(1) int id = I(env, a[0]); cmd([id] { E->bufs.erase(id); }); return undef(env); }
PW_FN(auUse) { PW_ARGS(2) int id = I(env, a[0]), b = I(env, a[1]); cmd([=] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; Node& n = *it->second; auto bi = E->bufs.find(b); auto B = bi == E->bufs.end() ? nullptr : bi->second;
    if (n.type == CONVOLVER) { n.ir = B; convSetup(n); } else n.buf = B; }); return undef(env); }
PW_FN(auWaveTable) { PW_ARGS(3) int id = I(env, a[0]); size_t nr, ni; float* re = (float*)bytes(env, a[1], &nr); float* im = (float*)bytes(env, a[2], &ni); bool norm = true; std::vector<float> t(4096, 0.f); size_t H = std::min(nr, ni) / 4;
  for (size_t i = 0; i < t.size(); i++) { double ph = 2 * M_PI * i / t.size(); double v = 0; for (size_t h = 1; h < H; h++) v += re[h] * std::cos(h * ph) + im[h] * std::sin(h * ph); t[i] = (float)v; }
  if (norm) { float m = 0; for (float v : t) m = std::max(m, std::fabs(v)); if (m > 0) for (auto& v : t) v /= m; }
  cmd([id, t] { auto it = E->nodes.find(id); if (it == E->nodes.end()) return; it->second->table = t; it->second->wave = 4; }); return undef(env); }
PW_FN(auCurve) { PW_ARGS(2) int id = I(env, a[0]); size_t n; float* p = (float*)bytes(env, a[1], &n); std::vector<float> c; if (p) c.assign(p, p + n / 4); cmd([id, c] { auto it = E->nodes.find(id); if (it != E->nodes.end()) it->second->curve = c; }); return undef(env); }
PW_FN(auListener) { PW_ARGS(9) double v[9]; for (int i = 0; i < 9; i++) v[i] = D(env, a[i]); cmd([=] { E->lx = v[0]; E->ly = v[1]; E->lz = v[2]; E->fx = v[3]; E->fy = v[4]; E->fz = v[5]; E->ux = v[6]; E->uy = v[7]; E->uz = v[8]; }); return undef(env); }
// what ended since last time (sources): their ids
PW_FN(auEnded) { napi_value r; napi_create_array(env, &r); if (!E) return r; { std::vector<std::unique_ptr<Node>> t; { std::lock_guard<std::mutex> l(E->trashMx); t.swap(E->trash); } } std::vector<int> e; { std::lock_guard<std::mutex> l(E->endMx); e.swap(E->endedOut); } for (size_t i = 0; i < e.size(); i++) napi_set_element(env, r, (uint32_t)i, inum(env, e[i])); return r; }
// an analyser's last n samples (time domain, -1..1)
PW_FN(auSamples) { PW_ARGS(2) int id = I(env, a[0]); int n = std::max(32, I(env, a[1])); std::vector<float> s(n, 0.f); { std::lock_guard<std::mutex> l(E->mx); auto it = E->nodes.find(id); if (it != E->nodes.end() && !it->second->ring.empty()) { auto& R = it->second->ring; size_t p = it->second->ringPos; for (int i = 0; i < n; i++) s[i] = R[(p + R.size() - n + i) % R.size()]; } }
  return arraybuffer(env, s.data(), s.size() * 4); }
PW_FN(auReduction) { PW_ARGS(1) if (!E) return num(env, 0); std::lock_guard<std::mutex> l(E->mx); auto it = E->nodes.find(I(env, a[0])); return num(env, it == E->nodes.end() ? 0 : it->second->reduction); }
// decode(bytes, rate) -> [channels as ArrayBuffers] (wav, mp3, flac, ogg) at the context's rate
PW_FN(auDecode) { PW_ARGS(2) size_t n; uint8_t* p = bytes(env, a[0], &n); if (!p || !n) return null_(env); ma_uint32 rate = (ma_uint32)D(env, a[1]);
  ma_decoder_config c = ma_decoder_config_init(ma_format_f32, 0, rate); ma_decoder d; if (ma_decoder_init_memory(p, n, &c, &d) != MA_SUCCESS) return null_(env);
  int ch = (int)d.outputChannels; std::vector<float> all; float tmp[4096 * 8]; for (;;) { ma_uint64 got = 0; ma_decoder_read_pcm_frames(&d, tmp, 4096, &got); if (!got) break; all.insert(all.end(), tmp, tmp + got * ch); if (got < 4096) break; }
  ma_decoder_uninit(&d); size_t frames = all.size() / std::max(1, ch); napi_value r; napi_create_array_with_length(env, ch, &r);
  for (int c = 0; c < ch; c++) { std::vector<float> one(frames); for (size_t i = 0; i < frames; i++) one[i] = all[i * ch + c]; napi_set_element(env, r, c, arraybuffer(env, one.data(), one.size() * 4)); }
  return r; }
// ---------------------------------------------------------------- microphone (voice chat)
// micOpen(rate) -> 1 if a capture device started (mono, 16-bit); micRead() -> ArrayBuffer of the samples since the last read;
// micClose(). The device thread only appends to a queue (capped at 4 s); the page drains it every frame.
struct Mic { ma_device dev; bool ok = false; std::mutex mx; std::vector<int16_t> q; };
static Mic* g_mic = nullptr;
static void micCb(ma_device* d, void*, const void* in, ma_uint32 frames) { (void)d; Mic* m = g_mic; if (!m || !in) return; const int16_t* s = (const int16_t*)in;
  std::lock_guard<std::mutex> l(m->mx); if (m->q.size() > (size_t)m->dev.sampleRate * 4) m->q.clear(); m->q.insert(m->q.end(), s, s + frames); }
PW_FN(micOpen) { PW_ARGS(1) if (g_mic) return num(env, 1); int rate = (int)D(env, a[0]); if (rate < 8000 || rate > 48000) rate = 16000; Mic* m = new Mic();
  ma_device_config c = ma_device_config_init(ma_device_type_capture); c.capture.format = ma_format_s16; c.capture.channels = 1; c.sampleRate = (ma_uint32)rate; c.dataCallback = micCb; c.periodSizeInFrames = rate / 50;
  g_mic = m; if (ma_device_init(nullptr, &c, &m->dev) != MA_SUCCESS) { g_mic = nullptr; delete m; logLine("voice: no microphone"); return num(env, 0); }
  if (ma_device_start(&m->dev) != MA_SUCCESS) { g_mic = nullptr; ma_device_uninit(&m->dev); delete m; logLine("voice: the microphone would not start"); return num(env, 0); }
  m->ok = true; return num(env, 1); }
PW_FN(micRead) { Mic* m = g_mic; if (!m) return null_(env); std::vector<int16_t> v; { std::lock_guard<std::mutex> l(m->mx); v.swap(m->q); } return arraybuffer(env, v.data(), v.size() * 2); }
PW_FN(micClose) { Mic* m = g_mic; if (m) { g_mic = nullptr; ma_device_uninit(&m->dev); delete m; } return undef(env); }
void bindAudio(Exports& x) {
#define R(n) x.fn(#n, n);
  R(micOpen) R(micRead) R(micClose)
  R(auOpen) R(auTime) R(auRunning) R(auNode) R(auFree) R(auConnect) R(auDisconnect) R(auParam) R(auValue) R(auEvent) R(auCancel) R(auParamNow) R(auStart) R(auStop) R(auSet) R(auBuffer) R(auBufferFree) R(auUse) R(auWaveTable) R(auCurve) R(auListener) R(auEnded) R(auSamples) R(auReduction) R(auDecode)
#undef R
}
}
