// Real Premium Generation (RPG): see rpg.h.
#include "rpg.h"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "gl.h"
#include "log.h"
#include "rpg_net.h"

namespace pge {

const char* rpgModeName(int m) {
  static const char* N[6] = {"دقة أصلية + تنعيم", "جودة فائقة", "جودة", "متوازن", "أداء", "أداء فائق"};
  return N[std::clamp(m, 0, 5)];
}
float rpgModeScale(int m) { static const float S[6] = {1.f, 0.77f, 0.667f, 0.58f, 0.5f, 0.333f}; return S[std::clamp(m, 0, 5)]; }
bool Rpg::neuralTrained() const { return RPG_NET_TRAINED != 0; }

namespace {
const char* VS = R"(#version 330 core
out vec2 vUv; void main(){ vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); vUv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); })";

// temporal super resolution: this frame's samples (offset by the jitter) laid on the full-size history that follows the motion
const char* TAAU_FS = R"(#version 330 core
in vec2 vUv; layout(location=0) out vec4 frag;
uniform sampler2D uCur, uVel, uDepth, uHist; uniform vec2 uIn, uOut, uJit; uniform int uHistOk; uniform mat4 uInvVP, uPrevVP; uniform float uMaxW;
vec3 toY(vec3 c){ return vec3(0.25*c.r + 0.5*c.g + 0.25*c.b, 0.5*c.r - 0.5*c.b, -0.25*c.r + 0.5*c.g - 0.25*c.b); }
vec3 fromY(vec3 y){ return vec3(y.x + y.y - y.z, y.x + y.z, y.x - y.y - y.z); }
vec2 reproj(vec2 uv, float d){ vec4 w = uInvVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); w /= w.w; vec4 p = uPrevVP * w; return p.xy / p.w * 0.5 + 0.5; }
vec4 hist(vec2 uv){   // Catmull-Rom from 5 bilinear taps: the history stays sharp
  vec2 sz = uOut, tx = 1.0 / uOut, sp = uv * sz, tp = floor(sp - 0.5) + 0.5, f = sp - tp;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
  vec2 w12 = w1 + w2, t0 = (tp - 1.0) * tx, t3 = (tp + 2.0) * tx, t12 = (tp + w2 / w12) * tx;
  vec4 r = texture(uHist, vec2(t12.x, t0.y)) * w12.x * w0.y + texture(uHist, vec2(t0.x, t12.y)) * w0.x * w12.y + texture(uHist, t12) * w12.x * w12.y
         + texture(uHist, vec2(t3.x, t12.y)) * w3.x * w12.y + texture(uHist, vec2(t12.x, t3.y)) * w12.x * w3.y;
  float ws = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y; vec4 c = r / ws; c.a = texture(uHist, uv).a; return max(c, vec4(0.0)); }
void main(){
  // this frame: the internal pixels around this spot, each weighed by how close its jittered sample fell (a Lanczos-like bell);
  // the projection offset moves the picture the other way, so pixel p saw the scene at p + 0.5 + jitter
  vec2 q = vUv * uIn - uJit; ivec2 c0 = ivec2(floor(q)); vec3 sum = vec3(0.0); float W = 0.0; vec3 m1 = vec3(0.0), m2 = vec3(0.0); float dmin = 1.0; ivec2 best = c0;
  float kscale = clamp(uOut.x / uIn.x, 1.0, 3.0);
  for(int y = -1; y <= 1; y++) for(int x = -1; x <= 1; x++){ ivec2 p = clamp(c0 + ivec2(x, y), ivec2(0), ivec2(uIn) - 1);
    vec3 s = texelFetch(uCur, p, 0).rgb; vec2 d = q - (vec2(p) + 0.5); float w = exp(-2.29 * dot(d, d) * kscale * kscale);   // the bell measured in output pixels
    sum += s * w; W += w; vec3 y_ = toY(s); m1 += y_; m2 += y_ * y_;
    float z = texelFetch(uDepth, p, 0).r; if(z < dmin){ dmin = z; best = p; } }
  vec3 cur = sum / max(W, 1e-5);
  float conf = clamp(W, 0.0, 1.0);
  vec2 vel = dmin < 1.0 ? texelFetch(uVel, best, 0).xy : vUv - reproj(vUv, 1.0); vec2 prev = vUv - vel;
  if(uHistOk == 0 || prev.x < 0.0 || prev.y < 0.0 || prev.x > 1.0 || prev.y > 1.0){ frag = vec4(cur, conf); return; }
  vec4 h4 = hist(prev); vec3 h = toY(h4.rgb); float hw = h4.a;
  float px = length(vel * uOut); vec3 mean = m1 / 9.0, sig = sqrt(max(m2 / 9.0 - mean * mean, vec3(0.0))); float g = mix(2.2, 1.0, clamp(px / 3.0, 0.0, 1.0));   // still: a wide box keeps the detail the samples built up; moving: tight
  vec3 lo = mean - g * sig, hi = mean + g * sig;
  vec3 pc = 0.5 * (hi + lo), e = 0.5 * (hi - lo) + 1e-4, v = h - pc, a = abs(v / e); float ma = max(a.x, max(a.y, a.z));
  if(ma > 1.0){ h = pc + v / ma; if(ma > 1.6) hw *= clamp(2.2 - 0.75 * ma, 0.1, 1.0); }   // the history was off (something new there): it counts for less
  hw = min(hw * mix(0.97, 0.75, clamp(px / 24.0, 0.0, 1.0)), uMaxW);         // fast motion: the history fades sooner
  float k = conf / max(conf + hw, 1e-4);
  vec3 r = fromY(mix(h, toY(cur), k));
  frag = vec4(max(r, vec3(0.0)), min(hw + conf, uMaxW)); })";

// the AI network: one 3 x 3 convolution layer (up to 8 channels in and out, kept as two RGBA textures)
const char* CONV_FS = R"(#version 330 core
in vec2 vUv; layout(location=0) out vec4 o0; layout(location=1) out vec4 o1;
uniform sampler2D uIn0, uIn1, uSrc; uniform int uGin, uGout, uLast, uFirst; uniform mat4 uW[36]; uniform vec4 uB[2]; uniform vec2 uTexel; uniform float uStrength;
void main(){
  vec4 a0 = uB[0], a1 = uB[1]; int k = 0;
  for(int ty = -1; ty <= 1; ty++) for(int tx = -1; tx <= 1; tx++){ vec2 uv = vUv + vec2(tx, ty) * uTexel;
    vec4 i0 = texture(uIn0, uv); if(uFirst == 1) i0.a = 0.0; vec4 i1 = uGin > 1 ? texture(uIn1, uv) : vec4(0.0);
    int base = k * uGout * uGin; a0 += uW[base] * i0; if(uGin > 1) a0 += uW[base + 1] * i1;
    if(uGout > 1){ a1 += uW[base + uGin] * i0; if(uGin > 1) a1 += uW[base + uGin + 1] * i1; }
    k++; }
  if(uLast == 1){ vec3 s = texture(uSrc, vUv).rgb; o0 = vec4(clamp(s + a0.rgb * uStrength, 0.0, 1.0), 1.0); o1 = vec4(0.0); return; }
  o0 = max(a0, vec4(0.0)); o1 = max(a1, vec4(0.0)); })";

// contrast adaptive sharpening (like FSR's RCAS): sharpens edges without halos, strongest where there is little contrast
const char* RCAS_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc; uniform float uSharp; uniform vec2 uTexel;
void main(){
  vec3 b = texture(uSrc, vUv + vec2(0, uTexel.y)).rgb, d = texture(uSrc, vUv - vec2(uTexel.x, 0)).rgb, e = texture(uSrc, vUv).rgb,
       f = texture(uSrc, vUv + vec2(uTexel.x, 0)).rgb, h = texture(uSrc, vUv - vec2(0, uTexel.y)).rgb;
  vec3 mn = min(min(min(b, d), min(f, h)), e), mx = max(max(max(b, d), max(f, h)), e);
  vec3 hitMin = mn / (4.0 * mx + 1e-5), hitMax = (1.0 - mx) / (4.0 * mn - 4.0 - 1e-5);
  vec3 l3 = max(-hitMin, hitMax); float lobe = max(-0.1875, min(max(l3.r, max(l3.g, l3.b)), 0.0)) * uSharp;
  vec3 c = (lobe * (b + d + f + h) + e) / (4.0 * lobe + 1.0);
  frag = vec4(clamp(c, 0.0, 1.0), 1.0); })";

// frame generation: the last real frame seen from the camera's new place (its depth tells where each pixel was)
const char* WARP_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uDepth; uniform mat4 uOldVP, uOldInv, uNewVP;
vec2 toNew(vec2 uv, float d){ vec4 w = uOldInv * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); w /= w.w; vec4 p = uNewVP * w; return p.xy / p.w * 0.5 + 0.5; }
void main(){
  vec2 p = vUv;   // which old pixel lands here: a few steps of guessing
  for(int i = 0; i < 4; i++){ float d = texture(uDepth, p).r; vec2 n = toNew(p, d); p += vUv - n; p = clamp(p, vec2(0.0), vec2(1.0)); }
  frag = vec4(texture(uSrc, p).rgb, 1.0); })";

unsigned compileP(const char* vs, const char* fs, const char* name) {
  auto sh = [&](GLenum t, const char* src) { unsigned s = glCreateShader(t); glShaderSource(s, 1, &src, nullptr); glCompileShader(s); int ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char b[2048]; glGetShaderInfoLog(s, 2048, nullptr, b); logMsg(std::string("error: RPG shader ") + name + ": " + b, LogKind::Error); } return s; };
  unsigned p = glCreateProgram(), a = sh(GL_VERTEX_SHADER, vs), b = sh(GL_FRAGMENT_SHADER, fs); glAttachShader(p, a); glAttachShader(p, b); glLinkProgram(p);
  int ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char buf[2048]; glGetProgramInfoLog(p, 2048, nullptr, buf); logMsg(std::string("error: RPG program ") + name + ": " + buf, LogKind::Error); }
  glDeleteShader(a); glDeleteShader(b); return p;
}
void tex2d(unsigned& t, GLint fmt, GLenum f2, GLenum type, int w, int h, GLint filter) {
  glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, f2, type, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
void bindT(unsigned p, const char* n, int unit, unsigned t) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t); glUniform1i(glGetUniformLocation(p, n), unit); }
// the network's weights as the shader wants them: for each tap, output group, input group a 4 x 4 matrix (column-major)
void layerMats(const float* w, int nout, int nin, int gout, int gin, std::vector<float>& m) {
  m.assign((size_t)9 * gout * gin * 16, 0.f);
  for (int t = 0; t < 9; t++) for (int go = 0; go < gout; go++) for (int gi = 0; gi < gin; gi++) { float* M = &m[((size_t)(t * gout + go) * gin + gi) * 16];
    for (int row = 0; row < 4; row++) for (int col = 0; col < 4; col++) { const int o = go * 4 + row, i = gi * 4 + col; if (o >= nout || i >= nin) continue;
      M[col * 4 + row] = w[((size_t)o * nin + i) * 9 + t]; } }
}
}  // namespace

void Rpg::init() {
  inited_ = true; taau_ = compileP(VS, TAAU_FS, "taau"); for (auto& c : conv_) c = compileP(VS, CONV_FS, "conv"); rcas_ = compileP(VS, RCAS_FS, "rcas"); warp_ = compileP(VS, WARP_FS, "warp");
  glGenVertexArrays(1, &vao_); glGenQueries(2, q_);
  // the trained network's weights go in once
  std::vector<float> m;
  const struct { const float* w; const float* b; int nout, nin; } L[3] = {{RPG_W1, RPG_B1, 8, 3}, {RPG_W2, RPG_B2, 8, 8}, {RPG_W3, RPG_B3, 3, 8}};
  for (int l = 0; l < 3; l++) { const int gout = (L[l].nout + 3) / 4, gin = (L[l].nin + 3) / 4; layerMats(L[l].w, L[l].nout, L[l].nin, gout, gin, m);
    glUseProgram(conv_[l]); glUniformMatrix4fv(glGetUniformLocation(conv_[l], "uW"), 9 * gout * gin, GL_FALSE, m.data());
    float b[8] = {0}; for (int i = 0; i < L[l].nout; i++) b[i] = L[l].b[i]; glUniform4fv(glGetUniformLocation(conv_[l], "uB"), 2, b);
    glUniform1i(glGetUniformLocation(conv_[l], "uGin"), gin); glUniform1i(glGetUniformLocation(conv_[l], "uGout"), gout);
    glUniform1i(glGetUniformLocation(conv_[l], "uFirst"), l == 0); glUniform1i(glGetUniformLocation(conv_[l], "uLast"), l == 2); }
  glUseProgram(0);
}

void Rpg::freeBuffers() {
  auto del = [](unsigned& f, unsigned& t) { if (f) glDeleteFramebuffers(1, &f); if (t) glDeleteTextures(1, &t); f = t = 0; };
  for (int i = 0; i < 2; i++) del(histFbo_[i], histTex_[i]);
  for (int i = 0; i < 2; i++) { if (featFbo_[i]) glDeleteFramebuffers(1, &featFbo_[i]); featFbo_[i] = 0; for (auto& t : featTex_[i]) { if (t) glDeleteTextures(1, &t); t = 0; } }
  del(netFbo_, netTex_); del(finFbo_, finTex_); bw_ = bh_ = 0; histOk_ = false;
}
void Rpg::ensure(int w, int h) {
  if (bw_ == w && bh_ == h) return; freeBuffers(); bw_ = w; bh_ = h;
  auto fb = [&](unsigned& f, unsigned& t, GLint fmt, GLenum type) { tex2d(t, fmt, GL_RGBA, type, w, h, GL_LINEAR); glGenFramebuffers(1, &f); glBindFramebuffer(GL_FRAMEBUFFER, f); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); };
  for (int i = 0; i < 2; i++) fb(histFbo_[i], histTex_[i], GL_RGBA16F, GL_HALF_FLOAT);
  for (int i = 0; i < 2; i++) { glGenFramebuffers(1, &featFbo_[i]); glBindFramebuffer(GL_FRAMEBUFFER, featFbo_[i]);
    for (int k = 0; k < 2; k++) { tex2d(featTex_[i][k], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_NEAREST); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + k, GL_TEXTURE_2D, featTex_[i][k], 0); } }
  fb(netFbo_, netTex_, GL_RGBA8, GL_UNSIGNED_BYTE); fb(finFbo_, finTex_, GL_RGBA8, GL_UNSIGNED_BYTE);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Rpg::render(Renderer& R, const Frame& f, const Camera& cam, int w, int h) {
  w = std::max(w, 1); h = std::max(h, 1); outW = w; outH = h; lastGenerated = false;
  if (!inited_) init();
  // the GPU time of the frame before (dynamic resolution, the stats, the performance test)
  { const int o = qi_ ^ 1; if (qBusy_[o]) { GLuint ready = 0; glGetQueryObjectuiv(q_[o], GL_QUERY_RESULT_AVAILABLE, &ready); if (ready) { GLuint64 ns = 0; glGetQueryObjectui64v(q_[o], GL_QUERY_RESULT, &ns); gpuMs = gpuMs * 0.85f + (float)(ns / 1e6) * 0.15f; qBusy_[o] = false; } } }
  const bool timing = !qBusy_[qi_]; if (timing) glBeginQuery(GL_TIME_ELAPSED, q_[qi_]);
  if (!s.enabled) { R.render(f, cam, w, h, nullptr); internalW = w; internalH = h; histOk_ = false; if (timing) { glEndQuery(GL_TIME_ELAPSED); qBusy_[qi_] = true; qi_ ^= 1; } return; }
  ensure(w, h);
  // how big the scene is drawn
  float sc = rpgModeScale(s.mode);
  if (s.dynamicRes) { const double now = SDL_GetTicks() / 1000.0; const float target = 1000.f / std::max(20, s.targetFps);
    if (scaleNow_ <= 0) scaleNow_ = sc;
    if (now - lastResize_ > 0.4 && gpuMs > 0) { lastResize_ = now; if (gpuMs > target * 0.92f) scaleNow_ *= 0.92f; else if (gpuMs < target * 0.7f) scaleNow_ *= 1.04f; }
    scaleNow_ = std::clamp(scaleNow_, 0.333f, 1.f); sc = std::round(scaleNow_ * 20) / 20; } else scaleNow_ = 0;
  dynScale = sc;
  const int iw = std::max(1, (int)std::lround(w * sc)), ih = std::max(1, (int)std::lround(h * sc)); internalW = iw; internalH = ih;
  R.resizeTarget(rt_, iw, ih);
  // the sub-pixel offset: a Halton sequence long enough to cover each output pixel (more phases the smaller the scene is drawn)
  auto halton = [](int i, int b) { float fq = 1, r = 0; while (i > 0) { fq /= b; r += fq * (i % b); i /= b; } return r; };
  const int phases = std::max(8, (int)std::ceil(8.f / (sc * sc))); frame_++; const int k = (int)(frame_ % phases) + 1;
  const glm::vec2 jit(halton(k, 2) - 0.5f, halton(k, 3) - 0.5f);
  const int keepAA = R.quality.aa; R.quality.aa = Renderer::AA_OFF; R.extJitter = jit; R.forceVelocity = true; R.mipScale = sc;
  R.render(f, cam, iw, ih, &rt_);
  R.quality.aa = keepAA; R.extJitter = glm::vec2(0); R.forceVelocity = false; R.mipScale = 1;
  unsigned vel = 0, depth = 0; const bool bufs = R.viewBuffers(&rt_, vel, depth); genDepth_ = depth;
  const glm::mat4 vp = cam.proj * cam.view;
  glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glBindVertexArray(vao_);
  // 1) temporal super resolution
  const int hw = hist_ ^ 1; glBindFramebuffer(GL_FRAMEBUFFER, histFbo_[hw]); glViewport(0, 0, w, h); glUseProgram(taau_);
  bindT(taau_, "uCur", 0, rt_.color); bindT(taau_, "uVel", 1, vel); bindT(taau_, "uDepth", 2, depth); bindT(taau_, "uHist", 3, histTex_[hist_]);
  glUniform2f(glGetUniformLocation(taau_, "uIn"), (float)iw, (float)ih); glUniform2f(glGetUniformLocation(taau_, "uOut"), (float)w, (float)h);
  glUniform2f(glGetUniformLocation(taau_, "uJit"), jit.x, jit.y); glUniform1i(glGetUniformLocation(taau_, "uHistOk"), histOk_ && bufs && prevOk_ && !cam.cut);
  glUniformMatrix4fv(glGetUniformLocation(taau_, "uInvVP"), 1, GL_FALSE, &glm::inverse(vp)[0][0]); glUniformMatrix4fv(glGetUniformLocation(taau_, "uPrevVP"), 1, GL_FALSE, &(prevOk_ ? prevVP_ : vp)[0][0]);
  glUniform1f(glGetUniformLocation(taau_, "uMaxW"), std::clamp(4.f / (sc * sc), 6.f, 32.f));
  glDrawArrays(GL_TRIANGLES, 0, 3); hist_ = hw; histOk_ = true; prevVP_ = vp; prevOk_ = true;
  unsigned src = histTex_[hist_];
  // 2) the AI network: brings back fine detail
  if (s.neural && neuralTrained() && !bypassNeural && s.neuralStrength > 0.01f) {
    const glm::vec2 tx(1.f / w, 1.f / h); const GLenum two[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glBindFramebuffer(GL_FRAMEBUFFER, featFbo_[0]); glDrawBuffers(2, two); glUseProgram(conv_[0]); bindT(conv_[0], "uIn0", 0, src); bindT(conv_[0], "uIn1", 1, src);
    glUniform2f(glGetUniformLocation(conv_[0], "uTexel"), tx.x, tx.y); glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_FRAMEBUFFER, featFbo_[1]); glDrawBuffers(2, two); glUseProgram(conv_[1]); bindT(conv_[1], "uIn0", 0, featTex_[0][0]); bindT(conv_[1], "uIn1", 1, featTex_[0][1]);
    glUniform2f(glGetUniformLocation(conv_[1], "uTexel"), tx.x, tx.y); glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindFramebuffer(GL_FRAMEBUFFER, netFbo_); { const GLenum one = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &one); } glUseProgram(conv_[2]);
    bindT(conv_[2], "uIn0", 0, featTex_[1][0]); bindT(conv_[2], "uIn1", 1, featTex_[1][1]); bindT(conv_[2], "uSrc", 2, src);
    glUniform2f(glGetUniformLocation(conv_[2], "uTexel"), tx.x, tx.y); glUniform1f(glGetUniformLocation(conv_[2], "uStrength"), s.neuralStrength); glDrawArrays(GL_TRIANGLES, 0, 3);
    src = netTex_; }
  // 3) sharpening, into the final picture; then to the window
  glBindFramebuffer(GL_FRAMEBUFFER, finFbo_); glUseProgram(rcas_); bindT(rcas_, "uSrc", 0, src);
  glUniform1f(glGetUniformLocation(rcas_, "uSharp"), bypassSharpen ? 0.f : std::clamp(s.sharpness, 0.f, 1.f)); glUniform2f(glGetUniformLocation(rcas_, "uTexel"), 1.f / w, 1.f / h);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, finFbo_); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0); glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_FRAMEBUFFER, 0); glUseProgram(0); glBindVertexArray(0); glActiveTexture(GL_TEXTURE0);
  lastVP_ = vp; lastInvVP_ = glm::inverse(vp);
  if (timing) { glEndQuery(GL_TIME_ELAPSED); qBusy_[qi_] = true; qi_ ^= 1; }
}

bool Rpg::generate(const Camera& cam, int w, int h) {
  if (!inited_ || !s.enabled || !histOk_ || !genDepth_ || w != bw_ || h != bh_) return false;
  glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glBindVertexArray(vao_); glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h); glUseProgram(warp_);
  bindT(warp_, "uSrc", 0, finTex_); bindT(warp_, "uDepth", 1, genDepth_);
  const glm::mat4 nvp = cam.proj * cam.view;
  glUniformMatrix4fv(glGetUniformLocation(warp_, "uOldVP"), 1, GL_FALSE, &lastVP_[0][0]); glUniformMatrix4fv(glGetUniformLocation(warp_, "uOldInv"), 1, GL_FALSE, &lastInvVP_[0][0]);
  glUniformMatrix4fv(glGetUniformLocation(warp_, "uNewVP"), 1, GL_FALSE, &nvp[0][0]);
  glDrawArrays(GL_TRIANGLES, 0, 3); glUseProgram(0); glBindVertexArray(0); glActiveTexture(GL_TEXTURE0); lastGenerated = true; return true;
}

bool Rpg::readBack(bool final, std::vector<uint8_t>& rgb, int& w, int& h) {
  if (!bw_) return false; w = bw_; h = bh_; rgb.resize((size_t)w * h * 3);
  if (readScene) { w = rt_.w; h = rt_.h; rgb.resize((size_t)w * h * 3); glBindFramebuffer(GL_READ_FRAMEBUFFER, rt_.fbo); glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data()); glBindFramebuffer(GL_READ_FRAMEBUFFER, 0); return true; }
  if (final) { glBindFramebuffer(GL_READ_FRAMEBUFFER, finFbo_); glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data()); }
  else { std::vector<uint16_t> hf; (void)hf; std::vector<float> tmp((size_t)w * h * 4); glBindFramebuffer(GL_READ_FRAMEBUFFER, histFbo_[hist_]); glReadPixels(0, 0, w, h, GL_RGBA, GL_FLOAT, tmp.data());
    for (size_t i = 0; i < (size_t)w * h; i++) for (int c = 0; c < 3; c++) rgb[i * 3 + c] = (uint8_t)std::lround(std::clamp(tmp[i * 4 + c], 0.f, 1.f) * 255); }
  glBindFramebuffer(GL_READ_FRAMEBUFFER, 0); return true;
}

void Rpg::shutdown() {
  if (!inited_) return; freeBuffers(); for (unsigned p : {taau_, conv_[0], conv_[1], conv_[2], rcas_, warp_}) if (p) glDeleteProgram(p);
  if (vao_) glDeleteVertexArrays(1, &vao_); glDeleteQueries(2, q_); inited_ = false;
}
}  // namespace pge
