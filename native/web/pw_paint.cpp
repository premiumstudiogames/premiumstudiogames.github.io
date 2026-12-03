// The page painter: the page's layout (runtime/paint.js) hands a list of boxes, borders, shadows, gradients, pictures
// (pictures, 2D and WebGL canvases) and text runs, each with its 2D transform and clip; they are drawn on the GPU in order
// with one shader (rounded boxes by distance, blurred shadows, glyphs from an atlas, gradients from a strip texture).
#include "pw.h"
#include "pw_text.h"
#include <SDL.h>
#include <unordered_map>
#include <map>
#include <algorithm>
#include <cmath>

namespace pw {
static const char* VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aLocal; layout(location=2) in vec4 aRect; layout(location=3) in vec4 aRad; layout(location=4) in vec4 aFill;
layout(location=5) in vec4 aBorder; layout(location=6) in vec4 aParam; layout(location=7) in vec2 aUV; layout(location=8) in vec4 aClip; layout(location=9) in vec4 aGrad; layout(location=10) in float aClipR;
uniform vec2 uView;
out vec2 vLocal; out vec4 vRect; out vec4 vRad; out vec4 vFill; out vec4 vBorder; out vec4 vParam; out vec2 vUV; out vec4 vClip; out vec4 vGrad; out float vClipR; out vec2 vScreen;
void main() { vLocal = aLocal; vRect = aRect; vRad = aRad; vFill = aFill; vBorder = aBorder; vParam = aParam; vUV = aUV; vClip = aClip; vGrad = aGrad; vClipR = aClipR; vScreen = aPos.xy / aPos.z;
  // 3D (CSS perspective): x y are before the divide by w, so everything across the quad follows the perspective
  gl_Position = vec4(aPos.x / uView.x * 2.0 - aPos.z, aPos.z - aPos.y / uView.y * 2.0, 0.0, aPos.z); })";
static const char* FS = R"(#version 330 core
in vec2 vLocal; in vec4 vRect; in vec4 vRad; in vec4 vFill; in vec4 vBorder; in vec4 vParam; in vec2 vUV; in vec4 vClip; in vec4 vGrad; in float vClipR; in vec2 vScreen;
uniform vec2 uViewF; uniform sampler2D uTex; uniform sampler2D uGlyphs; uniform sampler2D uGrads; uniform float uGradRows;
out vec4 frag;
float sdRR(vec2 p, vec2 b, vec4 r) { float rr = p.x > 0.0 ? (p.y > 0.0 ? r.z : r.y) : (p.y > 0.0 ? r.w : r.x); rr = min(rr, min(b.x, b.y)); vec2 q = abs(p) - b + rr; return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rr; }
vec2 erf2(vec2 x) { vec2 s = sign(x), a = abs(x); x = 1.0 + (0.278393 + (0.230389 + 0.078108 * (a * a)) * a) * a; x *= x; return s - s / (x * x); }
float gauss(float x, float s) { return exp(-(x * x) / (2.0 * s * s)) / (2.5066282746 * s); }
float rbsX(float x, float y, float s, float c, vec2 h) { float d = min(h.y - c - abs(y), 0.0); float cv = h.x - c + sqrt(max(0.0, c * c - d * d)); vec2 i = 0.5 + 0.5 * erf2((x + vec2(-cv, cv)) * (0.70710678 / s)); return i.y - i.x; }
float shadow(vec2 p, vec2 h, float s, float c) { float lo = p.y - h.y, hi = p.y + h.y; float st = clamp(-3.0 * s, lo, hi), en = clamp(3.0 * s, lo, hi); float stp = (en - st) / 4.0; float y = st + stp * 0.5, v = 0.0;
  for (int i = 0; i < 4; i++) { v += rbsX(p.x, p.y - y, s, c, h) * gauss(y, s) * stp; y += stp; } return v; }
void main() {
  // the clip (screen pixels, rounded corners)
  float clipA = 1.0; if (vClip.z > vClip.x) { vec2 sp = gl_FragCoord.xy; sp.y = uViewF.y - sp.y; vec2 cc = (vClip.xy + vClip.zw) * 0.5, ch = (vClip.zw - vClip.xy) * 0.5; float cd = sdRR(sp - cc, ch, vec4(vClipR)); clipA = clamp(0.5 - cd, 0.0, 1.0); if (clipA <= 0.0) discard; }
  int mode = int(vParam.z + 0.5); vec2 p = vLocal - vRect.xy; vec2 h = vRect.zw; float aa = max(length(vec2(dFdx(vLocal.x), dFdy(vLocal.x))), length(vec2(dFdx(vLocal.y), dFdy(vLocal.y)))); aa = max(aa, 1e-4);
  vec4 col;
  if (mode == 0 || mode == 4) {   // a box: fill (or gradient) and border
    float d = sdRR(p, h, vRad); float outer = clamp(0.5 - d / aa, 0.0, 1.0); if (outer <= 0.0) discard;
    vec4 fill = vFill;
    if (mode == 4) { float t; if (vParam.w < 0.5) { vec2 dir = vGrad.zw; t = dot(vLocal - vGrad.xy, dir) / max(dot(dir, dir), 1e-6); } else { t = length((vLocal - vGrad.xy) / max(vGrad.zw, vec2(1e-4))); }
      fill = texture(uGrads, vec2(clamp(t, 0.0, 1.0) * (254.0 / 256.0) + 1.0 / 256.0, (vUV.x + 0.5) / uGradRows)); fill.rgb *= fill.a; fill *= vFill.a; }
    else fill.rgb *= fill.a;
    float bw = vParam.x; vec4 c = fill;
    if (bw > 0.0) { float di = sdRR(p, h - vec2(bw), max(vRad - vec4(bw), vec4(0.0))); float inner = clamp(0.5 - di / aa, 0.0, 1.0); vec4 b = vec4(vBorder.rgb * vBorder.a, vBorder.a); c = mix(b, fill, inner); }
    col = c * outer;
  } else if (mode == 1) {   // a blurred shadow (outside)
    float s = max(vParam.y, 0.01); float a = shadow(p, h, s, min(vRad.x, min(h.x, h.y))); col = vec4(vFill.rgb * vFill.a, vFill.a) * a;
    if (vBorder.z > 0.0) { float d = sdRR(vLocal - vBorder.xy, vec2(vBorder.z, vBorder.w), vRad); if (d < 0.0) discard; }   // not under the box itself
  } else if (mode == 5) {   // an inset shadow: inside the box, darker towards its edges
    vec2 bc = vBorder.xy, bh = vBorder.zw; float d = sdRR(vLocal - bc, bh, vRad); float outer = clamp(0.5 - d / aa, 0.0, 1.0); if (outer <= 0.0) discard;
    float s = max(vParam.y, 0.01); float a = 1.0 - shadow(p, h, s, min(vRad.x, min(h.x, h.y))); col = vec4(vFill.rgb * vFill.a, vFill.a) * a * outer;
  } else if (mode == 2) {   // a picture (premultiplied), cut to the box's rounded corners
    float d = sdRR(p, h, vRad); float outer = clamp(0.5 - d / aa, 0.0, 1.0); if (outer <= 0.0) discard;
    vec4 t = texture(uTex, vUV); if (vParam.x > 0.5) t.a = 1.0; if (vParam.y < 0.5) t.rgb *= t.a;   // opaque canvas / straight alpha
    col = t * vFill * outer;
  } else {   // a glyph
    float a = texture(uGlyphs, vUV).r; col = vec4(vFill.rgb * vFill.a, vFill.a) * a;
  }
  frag = col * clipA;
})";
static GLuint g_prog = 0, g_vao = 0, g_vbo = 0, g_ebo = 0, g_glyphTex = 0, g_gradTex = 0; static GLint g_uView = -1, g_uGradRows = -1, g_uViewF = -1;
struct V { float pos[3], local[2], rect[4], rad[4], fill[4], border[4], param[4], uv[2], clip[4], grad[4], clipR; };
static std::vector<V> g_v; static std::vector<uint32_t> g_i; static GLuint g_curTex = 0; static float g_dpr = 1, g_vw = 1, g_vh = 1;
// ---- glyph atlas
static const int AT = 2048; static std::vector<uint8_t> g_atlas; static bool g_atlasDirty = false; static int g_sx = 1, g_sy = 1, g_rowH = 0;
struct GKey { const void* f; int g; int px; bool operator<(const GKey& o) const { return f != o.f ? f < o.f : g != o.g ? g < o.g : px < o.px; } };
struct GInfo { int x, y, w, h; float ox, oy; };
static std::map<GKey, GInfo> g_glyphs;
static void flush();
static bool atlasPut(int w, int h, int* x, int* y) { if (w > AT - 2 || h > AT - 2) return false; if (g_sx + w + 1 > AT) { g_sx = 1; g_sy += g_rowH + 1; g_rowH = 0; } if (g_sy + h + 1 > AT) return false; *x = g_sx; *y = g_sy; g_sx += w + 1; g_rowH = std::max(g_rowH, h); return true; }
static void atlasReset() { flush(); g_glyphs.clear(); std::fill(g_atlas.begin(), g_atlas.end(), 0); g_sx = g_sy = 1; g_rowH = 0; g_atlasDirty = true; }
static const GInfo* glyph(FontFace* f, int g, float pxSize) {
  int q = std::max(1, (int)std::lround(pxSize * 2)); GKey k{f, g, q}; auto it = g_glyphs.find(k); if (it != g_glyphs.end()) return &it->second;
  float sc = stbtt_ScaleForMappingEmToPixels(&f->info, q / 2.f); int x0, y0, x1, y1; stbtt_GetGlyphBitmapBox(&f->info, g, sc, sc, &x0, &y0, &x1, &y1); int w = x1 - x0, h = y1 - y0;
  GInfo gi{0, 0, w, h, (float)x0, (float)y0};
  if (w > 0 && h > 0) { int ax, ay; if (!atlasPut(w, h, &ax, &ay)) { atlasReset(); if (!atlasPut(w, h, &ax, &ay)) return nullptr; }
    stbtt_MakeGlyphBitmap(&f->info, &g_atlas[(size_t)ay * AT + ax], w, h, AT, sc, sc, g); gi.x = ax; gi.y = ay; g_atlasDirty = true; }
  return &(g_glyphs[k] = gi); }
// ---- gradients: one row each (256 colours), made again each frame
static std::vector<uint8_t> g_grad; static int g_gradN = 0; static const int GROWS = 256;
static int gradRow(const float* stops, int n) { if (g_gradN >= GROWS) return GROWS - 1; int row = g_gradN++; uint8_t* o = &g_grad[(size_t)row * 256 * 4];
  for (int i = 0; i < 256; i++) { float t = i / 255.f; int k = 0; while (k < n - 1 && stops[(k + 1) * 5] < t) k++;
    const float* a = &stops[k * 5]; const float* b = &stops[std::min(k + 1, n - 1) * 5]; float u = b[0] > a[0] ? std::clamp((t - a[0]) / (b[0] - a[0]), 0.f, 1.f) : (t >= b[0] ? 1.f : 0.f); if (n == 1) u = 0;
    // interpolate premultiplied (like browsers), store straight
    float A = a[4] + (b[4] - a[4]) * u; for (int c = 0; c < 3; c++) { float pa = a[1 + c] * a[4], pb = b[1 + c] * b[4]; float v = A > 0 ? (pa + (pb - pa) * u) / A : 0; o[i * 4 + c] = (uint8_t)std::lround(std::clamp(v, 0.f, 1.f) * 255); }
    o[i * 4 + 3] = (uint8_t)std::lround(std::clamp(A, 0.f, 1.f) * 255); }
  return row; }

static GLuint compile(GLenum t, const char* s) { GLuint sh = glCreateShader(t); glShaderSource(sh, 1, &s, nullptr); glCompileShader(sh); GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[2048]; glGetShaderInfoLog(sh, 2048, nullptr, log); logLine(std::string("painter shader: ") + log); } return sh; }
static void setup() { if (g_prog) return;
  g_prog = glCreateProgram(); GLuint v = compile(GL_VERTEX_SHADER, VS), f = compile(GL_FRAGMENT_SHADER, FS); glAttachShader(g_prog, v); glAttachShader(g_prog, f); glLinkProgram(g_prog);
  GLint ok = 0; glGetProgramiv(g_prog, GL_LINK_STATUS, &ok); if (!ok) { char log[2048]; glGetProgramInfoLog(g_prog, 2048, nullptr, log); logLine(std::string("painter: ") + log); }
  g_uView = glGetUniformLocation(g_prog, "uView"); g_uGradRows = glGetUniformLocation(g_prog, "uGradRows"); g_uViewF = glGetUniformLocation(g_prog, "uViewF");
  glUseProgram(g_prog); glUniform1i(glGetUniformLocation(g_prog, "uTex"), 0); glUniform1i(glGetUniformLocation(g_prog, "uGlyphs"), 1); glUniform1i(glGetUniformLocation(g_prog, "uGrads"), 2);
  glGenVertexArrays(1, &g_vao); glGenBuffers(1, &g_vbo); glGenBuffers(1, &g_ebo); glBindVertexArray(g_vao); glBindBuffer(GL_ARRAY_BUFFER, g_vbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ebo);
  struct A { int n; size_t off; }; A at[11] = {{3, offsetof(V, pos)}, {2, offsetof(V, local)}, {4, offsetof(V, rect)}, {4, offsetof(V, rad)}, {4, offsetof(V, fill)}, {4, offsetof(V, border)}, {4, offsetof(V, param)}, {2, offsetof(V, uv)}, {4, offsetof(V, clip)}, {4, offsetof(V, grad)}, {1, offsetof(V, clipR)}};
  for (int i = 0; i < 11; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, at[i].n, GL_FLOAT, GL_FALSE, sizeof(V), (void*)at[i].off); }
  glBindVertexArray(0);
  g_atlas.assign((size_t)AT * AT, 0); glGenTextures(1, &g_glyphTex); glBindTexture(GL_TEXTURE_2D, g_glyphTex); glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, AT, AT, 0, GL_RED, GL_UNSIGNED_BYTE, g_atlas.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  g_grad.assign((size_t)GROWS * 256 * 4, 0); glGenTextures(1, &g_gradTex); glBindTexture(GL_TEXTURE_2D, g_gradTex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, GROWS, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_grad.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
static void flush() {
  if (g_i.empty()) return;
  if (g_atlasDirty) { glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_glyphTex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, AT, AT, GL_RED, GL_UNSIGNED_BYTE, g_atlas.data()); g_atlasDirty = false; }
  glBindBuffer(GL_ARRAY_BUFFER, g_vbo); glBufferData(GL_ARRAY_BUFFER, g_v.size() * sizeof(V), g_v.data(), GL_STREAM_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_ebo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, g_i.size() * 4, g_i.data(), GL_STREAM_DRAW);
  glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, g_curTex);
  glDrawElements(GL_TRIANGLES, (GLsizei)g_i.size(), GL_UNSIGNED_INT, nullptr); g_v.clear(); g_i.clear(); }
// one quad: corners in local space (x0,y0)-(x1,y1) mapped by m (CSS px) then device pixels
static void quad(const float* m, float x0, float y0, float x1, float y1, const V& base, float u0 = 0, float v0 = 0, float u1 = 0, float v1 = 0) {
  uint32_t b = (uint32_t)g_v.size(); float lx[4] = {x0, x1, x1, x0}, ly[4] = {y0, y0, y1, y1}, uu[4] = {u0, u1, u1, u0}, vv[4] = {v0, v0, v1, v1};
  for (int k = 0; k < 4; k++) { float W = m[3] * lx[k] + m[7] * ly[k] + m[15]; if (W <= 1e-5f) { g_v.resize(b); return; } }   // behind the eye
  for (int k = 0; k < 4; k++) { V v = base; v.local[0] = lx[k]; v.local[1] = ly[k]; v.pos[0] = (m[0] * lx[k] + m[4] * ly[k] + m[12]) * g_dpr; v.pos[1] = (m[1] * lx[k] + m[5] * ly[k] + m[13]) * g_dpr; v.pos[2] = m[3] * lx[k] + m[7] * ly[k] + m[15];
    if (u1 != 0 || v1 != 0) { v.uv[0] = uu[k]; v.uv[1] = vv[k]; } g_v.push_back(v); }
  uint32_t ix[6] = {b, b + 1, b + 2, b, b + 2, b + 3}; g_i.insert(g_i.end(), ix, ix + 6); }
static void useTex(GLuint t) { if (t != g_curTex) { flush(); g_curTex = t; } }
static void clipInto(V& v, const float* c) { for (int k = 0; k < 4; k++) v.clip[k] = c[k] * g_dpr; v.clipR = c[4] * g_dpr; }

// paint(commands Float32Array, strings[], bg r g b a): the whole page, into the window
PW_FN(paint) { PW_ARGS(6)
  glMain(); setup(); size_t n; float* c = (float*)bytes(env, a[0], &n); n /= 4;
  int w, h; SDL_GetWindowSize((SDL_Window*)sdlWindow(), &w, &h); int dw, dh; SDL_GL_GetDrawableSize((SDL_Window*)sdlWindow(), &dw, &dh); g_dpr = w > 0 ? (float)dw / w : 1; g_vw = (float)dw; g_vh = (float)dh;
  uint32_t ns = 0; napi_get_array_length(env, a[1], &ns); std::vector<std::string> strs(ns); for (uint32_t i = 0; i < ns; i++) { napi_value s; napi_get_element(env, a[1], i, &s); strs[i] = S(env, s); }
  glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, dw, dh); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDisable(GL_STENCIL_TEST); glColorMask(1, 1, 1, 1);
  glClearColor(F(env, a[2]), F(env, a[3]), F(env, a[4]), 1); glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD); glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  glUseProgram(g_prog); glUniform2f(g_uView, g_vw, g_vh); glUniform2f(g_uViewF, g_vw, g_vh); glBindVertexArray(g_vao); g_curTex = 0; g_gradN = 0;
  // the gradients first (all rows this frame), then the boxes
  std::vector<int> gradRows; { size_t i = 0; while (i < n) { int op = (int)c[i];
      if (op == 1) i += 39; else if (op == 2) i += 40; else if (op == 3) i += 44; else if (op == 4) i += 36; else if (op == 5) { int ns5 = (int)c[i + 31]; gradRows.push_back(gradRow(&c[i + 32], ns5)); i += 32 + ns5 * 5 + 5; } else break; } }
  glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, g_gradTex); if (g_gradN) { glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, g_gradN, GL_RGBA, GL_UNSIGNED_BYTE, g_grad.data()); }
  glUniform1f(g_uGradRows, (float)GROWS);
  glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, g_glyphTex);
  size_t i = 0; int gi = 0;
  while (i < n) { int op = (int)c[i]; const float* m = &c[i + 1];
    if (op == 1) {   // box: m6 x y w h r4 fill4 bw border4 clip5
      const float* q = &c[i + 17]; V v{}; float hw = q[2] / 2, hh = q[3] / 2; v.rect[0] = q[0] + hw; v.rect[1] = q[1] + hh; v.rect[2] = hw; v.rect[3] = hh;
      for (int k = 0; k < 4; k++) { v.rad[k] = q[4 + k]; v.fill[k] = q[8 + k]; v.border[k] = q[13 + k]; } v.param[0] = q[12]; v.param[2] = 0; clipInto(v, &q[17]);
      useTex(g_curTex); quad(m, q[0] - 1, q[1] - 1, q[0] + q[2] + 1, q[1] + q[3] + 1, v); i += 39; }
    else if (op == 2) {   // shadow: m6 x y w h r4 color4 blur inset box(x y w h) clip5   (x y w h: the shadow's shape, spread and offset included)
      const float* q = &c[i + 17]; V v{}; float hw = q[2] / 2, hh = q[3] / 2, s = std::max(0.01f, q[12] / 2); bool inset = q[13] > 0.5f;
      v.rect[0] = q[0] + hw; v.rect[1] = q[1] + hh; v.rect[2] = hw; v.rect[3] = hh; for (int k = 0; k < 4; k++) { v.rad[k] = q[4 + k]; v.fill[k] = q[8 + k]; } v.param[1] = s; v.param[2] = inset ? 5 : 1;
      const float* bx = &q[14]; if (inset) { v.border[0] = bx[0] + bx[2] / 2; v.border[1] = bx[1] + bx[3] / 2; v.border[2] = bx[2] / 2; v.border[3] = bx[3] / 2; }
      else { v.border[0] = bx[0] + bx[2] / 2; v.border[1] = bx[1] + bx[3] / 2; v.border[2] = std::max(0.001f, bx[2] / 2); v.border[3] = std::max(0.001f, bx[3] / 2); }   // not drawn under the box (like browsers)
      clipInto(v, &q[18]);
      float e = s * 3; if (inset) quad(m, bx[0], bx[1], bx[0] + bx[2], bx[1] + bx[3], v); else quad(m, q[0] - e, q[1] - e, q[0] + q[2] + e, q[1] + q[3] + e, v); i += 40; }
    else if (op == 3) {   // picture: m6 x y w h r4 kind id sx sy sw sh tint4 opaque premul nearest repeat... clip5
      const float* q = &c[i + 17]; int tw = 0, th = 0; GLuint t = textureOf((int)q[8], (int)q[9], &tw, &th); glMain(); glUseProgram(g_prog); glBindVertexArray(g_vao);
      if (t && tw > 0 && th > 0) { useTex(t); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, t); bool nearest = q[20] > 0.5f; glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, nearest ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, nearest ? GL_NEAREST : ((int)q[8] == 3 ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR));
        V v{}; float hw = q[2] / 2, hh = q[3] / 2; v.rect[0] = q[0] + hw; v.rect[1] = q[1] + hh; v.rect[2] = hw; v.rect[3] = hh; for (int k = 0; k < 4; k++) { v.rad[k] = q[4 + k]; v.fill[k] = q[14 + k]; }
        v.param[0] = q[18]; v.param[1] = q[19]; v.param[2] = 2; clipInto(v, &q[22]);
        // the picture's part (pixels) across the box; a WebGL canvas's rows start at the bottom
        float u0 = q[10] / tw, u1 = (q[10] + q[12]) / tw, v0 = q[11] / th, v1 = (q[11] + q[13]) / th; if ((int)q[8] == 3) { v0 = 1 - v0; v1 = 1 - v1; }
        float dx0 = q[0], dy0 = q[1], dx1 = q[0] + q[2], dy1 = q[1] + q[3];
        if (q[21] > 0.5f) { /* repeat: the shader samples with wrap; uv beyond 0..1 */ glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT); }
        else { glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); }
        quad(m, dx0, dy0, dx1, dy1, v, u0, v0, u1 == 0 ? 1e-9f : u1, v1); flush(); }
      i += 44; }
    else if (op == 4) {   // text: m6 x y size color4 str fonts weight italic letterSpacing rtl blur clip5 (x: the run's left, y: baseline)
      const float* q = &c[i + 17]; const std::string& t = strs[(size_t)q[7] < strs.size() ? (size_t)q[7] : 0]; const std::string& fam = strs[(size_t)q[8] < strs.size() ? (size_t)q[8] : 0];
      auto fonts = fontsFor(fam, (int)q[9], q[10] > 0.5f); float size = q[2]; float scale; { float x0 = q[0], y0 = q[1]; auto P = [&](float lx, float ly, float* o) { float W = m[3] * lx + m[7] * ly + m[15]; W = W > 1e-5f ? W : 1e-5f; o[0] = (m[0] * lx + m[4] * ly + m[12]) / W; o[1] = (m[1] * lx + m[5] * ly + m[13]) / W; };
        float a0[2], a1[2]; P(x0, y0, a0); P(x0 + q[2], y0, a1); scale = std::sqrt((a1[0] - a0[0]) * (a1[0] - a0[0]) + (a1[1] - a0[1]) * (a1[1] - a0[1])) / std::max(0.001f, q[2]); } float px = size * g_dpr * std::max(0.05f, scale);
      if (!fonts.empty() && size > 0 && !t.empty()) { useTex(g_curTex); float x = q[0], y = q[1], ls = q[11];
        V base{}; for (int k = 0; k < 4; k++) base.fill[k] = q[3 + k]; base.param[2] = 3; clipInto(base, &q[14]); base.rect[2] = base.rect[3] = 1e6f;
        if (q[13] > 0) { base.fill[3] *= 0.75f; }   // a blurred text shadow: softer
        for (const Glyph& g : shapeText(t, fonts, size, ls, q[12] > 0.5f, nullptr)) {
          const GInfo* G = glyph(g.f, g.id, px);
          if (G && G->w > 0) { float k = size / (std::lround(px * 2) / 2.f); float gx0 = x + g.x + G->ox * k, gy0 = y + g.y + G->oy * k, gx1 = gx0 + G->w * k, gy1 = gy0 + G->h * k;
            quad(m, gx0, gy0, gx1, gy1, base, (float)G->x / AT, (float)G->y / AT, (float)(G->x + G->w) / AT, (float)(G->y + G->h) / AT); } } }
      i += 36; }
    else if (op == 5) {   // gradient box: m6 x y w h r4 kind gx gy gdx gdy opacity nstops stops(5 each) clip5
      const float* q = &c[i + 17]; int ns5 = (int)c[i + 31]; V v{}; float hw = q[2] / 2, hh = q[3] / 2; v.rect[0] = q[0] + hw; v.rect[1] = q[1] + hh; v.rect[2] = hw; v.rect[3] = hh;
      for (int k = 0; k < 4; k++) v.rad[k] = q[4 + k]; v.param[2] = 4; v.param[3] = q[8]; v.grad[0] = q[9]; v.grad[1] = q[10]; v.grad[2] = q[11]; v.grad[3] = q[12]; v.fill[3] = q[13];
      v.uv[0] = (float)gradRows[gi++]; clipInto(v, &c[i + 32 + ns5 * 5]);
      // uv.x carries the row: quad() leaves uv alone when none is given
      quad(m, q[0] - 1, q[1] - 1, q[0] + q[2] + 1, q[1] + q[3] + 1, v); i += 32 + ns5 * 5 + 5; }
    else break; }
  flush(); glBindVertexArray(0); glDisable(GL_BLEND);
  return undef(env); }
void bindPaint(Exports& x) { x.fn("paint", paint); }
}
