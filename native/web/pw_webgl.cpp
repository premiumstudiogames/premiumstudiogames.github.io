// WebGL 2 on OpenGL 3.3 core. Every WebGL canvas is a virtual context in the page's one GL context (like browsers' GPU
// process): its own state (kept here and put back whenever it draws again) and its own framebuffer ("the drawing buffer",
// multisampled when antialias), so many canvases and renderers work like in a browser and the page painter shows each
// one's picture, without switching GL contexts (each switch on Windows flushes and waits: frames came late). The JavaScript side (runtime/webgl.js) keeps WebGL's
// objects, checks and enums; these are the GL calls, plus what GL 3.3 core does differently: GLSL ES 3.00 shaders become
// GLSL 3.30, ALPHA / LUMINANCE textures become swizzled RED / RG, UNPACK_FLIP_Y and PREMULTIPLY_ALPHA are done here.
#include "pw.h"
#include <SDL.h>
#include <unordered_map>
#include <regex>
#include <algorithm>
#include <cmath>

namespace pw {
// a virtual context's GL state (WebGL's defaults)
static const GLenum CAPS[] = {GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_DITHER, GL_POLYGON_OFFSET_FILL, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_RASTERIZER_DISCARD};
static const int NCAPS = 10, NUNITS = 32, NUBO = 24;
static const GLenum TEXT[] = {GL_TEXTURE_2D, GL_TEXTURE_CUBE_MAP, GL_TEXTURE_3D, GL_TEXTURE_2D_ARRAY};
static const GLenum BUFT[] = {GL_ARRAY_BUFFER, GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER, GL_PIXEL_PACK_BUFFER, GL_PIXEL_UNPACK_BUFFER, GL_UNIFORM_BUFFER, GL_TRANSFORM_FEEDBACK_BUFFER};
static int capIdx(GLenum c) { for (int i = 0; i < NCAPS; i++) if (CAPS[i] == c) return i; return -1; }
static int texIdx(GLenum t) { for (int i = 0; i < 4; i++) if (TEXT[i] == t) return i; return -1; }
static int bufIdx(GLenum t) { for (int i = 0; i < 7; i++) if (BUFT[i] == t) return i; return -1; }
struct VState {
  bool cap[NCAPS] = {false, false, false, true, false, false, false, false, false, false};
  float blendColor[4] = {0, 0, 0, 0}, clearColor[4] = {0, 0, 0, 0}; GLenum eqRGB = GL_FUNC_ADD, eqA = GL_FUNC_ADD, sRGB = GL_ONE, dRGB = GL_ZERO, sA = GL_ONE, dA = GL_ZERO;
  bool mask[4] = {true, true, true, true}, depthMask = true; double clearDepth = 1, dNear = 0, dFar = 1; int clearStencil = 0;
  GLenum cull = GL_BACK, front = GL_CCW, depthFunc = GL_LESS; float lineW = 1, poFactor = 0, poUnits = 0, scVal = 1; bool scInv = false;
  int scissor[4] = {0, 0, 300, 150}, viewport[4] = {0, 0, 300, 150};
  GLenum stFunc[2] = {GL_ALWAYS, GL_ALWAYS}; int stRef[2] = {0, 0}; GLuint stMask[2] = {~0u, ~0u}, stWrite[2] = {~0u, ~0u}; GLenum stFail[2] = {GL_KEEP, GL_KEEP}, stZFail[2] = {GL_KEEP, GL_KEEP}, stZPass[2] = {GL_KEEP, GL_KEEP};
  GLenum hintMip = GL_DONT_CARE, hintDeriv = GL_DONT_CARE;
  GLuint prog = 0, vao = 0, buf[7] = {0}, drawFb = 0, readFb = 0, rb = 0; GLenum unit = GL_TEXTURE0; int maxUnit = 1;
  GLuint tex[NUNITS][4] = {{0}}, samp[NUNITS] = {0}, ubo[NUBO] = {0}; int maxUbo = 0;
  int packAlign = 4, unpackAlign = 4, unpackRow = 0, unpackImgH = 0, unpackSkipPx = 0, unpackSkipRows = 0, unpackSkipImg = 0, packRow = 0, packSkipPx = 0, packSkipRows = 0;
  bool attrSet = false; float attr[16][4];
};
struct Ctx {
  SDL_GLContext c = nullptr; VState st; int w = 300, h = 150; bool alpha = true, depth = true, stencil = false, aa = false, preserve = false, premult = true;
  GLuint fbo = 0, color = 0, depthRb = 0, msFbo = 0, msColor = 0, msDepth = 0; int samples = 0;
  bool flipY = false, premulA = false; int unpackAlign = 4, packAlign = 4, unpackRowLength = 0, unpackImageHeight = 0, unpackSkipPixels = 0, unpackSkipRows = 0, unpackSkipImages = 0;
  bool drawn = false;
  GLuint def() const { return aa ? msFbo : fbo; }
};
static std::unordered_map<int, Ctx> g_ctx; static int g_next = 1, g_curId = 0;
static long g_tex = 0, g_buf = 0;
std::string statsGL() { return "gl " + std::to_string(g_ctx.size()) + " tex " + std::to_string(g_tex) + " buf " + std::to_string(g_buf); }
static Ctx* cur() { auto it = g_ctx.find(g_curId); return it == g_ctx.end() ? nullptr : &it->second; }

static void buildBuffer(Ctx& x) {
  if (x.fbo) { glDeleteFramebuffers(1, &x.fbo); glDeleteTextures(1, &x.color); if (x.depthRb) glDeleteRenderbuffers(1, &x.depthRb); x.fbo = x.color = x.depthRb = 0; }
  if (x.msFbo) { glDeleteFramebuffers(1, &x.msFbo); glDeleteRenderbuffers(1, &x.msColor); if (x.msDepth) glDeleteRenderbuffers(1, &x.msDepth); x.msFbo = x.msColor = x.msDepth = 0; }
  int w = std::max(1, x.w), h = std::max(1, x.h); GLint prevTex = 0; glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex); GLint prevRb = 0; glGetIntegerv(GL_RENDERBUFFER_BINDING, &prevRb);
  GLenum dfmt = x.stencil ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24, datt = x.stencil ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
  glGenTextures(1, &x.color); glBindTexture(GL_TEXTURE_2D, x.color); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &x.fbo); glBindFramebuffer(GL_FRAMEBUFFER, x.fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, x.color, 0);
  if ((x.depth || x.stencil) && !x.aa) { glGenRenderbuffers(1, &x.depthRb); glBindRenderbuffer(GL_RENDERBUFFER, x.depthRb); glRenderbufferStorage(GL_RENDERBUFFER, dfmt, w, h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, datt, GL_RENDERBUFFER, x.depthRb); }
  if (x.aa) { GLint mx = 4; glGetIntegerv(GL_MAX_SAMPLES, &mx); x.samples = std::min(4, (int)mx);
    glGenFramebuffers(1, &x.msFbo); glBindFramebuffer(GL_FRAMEBUFFER, x.msFbo);
    glGenRenderbuffers(1, &x.msColor); glBindRenderbuffer(GL_RENDERBUFFER, x.msColor); glRenderbufferStorageMultisample(GL_RENDERBUFFER, x.samples, GL_RGBA8, w, h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, x.msColor);
    if (x.depth || x.stencil) { glGenRenderbuffers(1, &x.msDepth); glBindRenderbuffer(GL_RENDERBUFFER, x.msDepth); glRenderbufferStorageMultisample(GL_RENDERBUFFER, x.samples, dfmt, w, h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, datt, GL_RENDERBUFFER, x.msDepth); } }
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) logLine("WebGL: the drawing buffer is not complete");
  glClearColor(0, 0, 0, 0); glClearDepth(1); glClearStencil(0); glDisable(GL_SCISSOR_TEST); glColorMask(1, 1, 1, 1); glDepthMask(1); glStencilMask(0xffffffff);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT); if (x.aa) { glBindFramebuffer(GL_FRAMEBUFFER, x.fbo); glClear(GL_COLOR_BUFFER_BIT); }
  glBindFramebuffer(GL_FRAMEBUFFER, x.def()); glBindTexture(GL_TEXTURE_2D, prevTex); glBindRenderbuffer(GL_RENDERBUFFER, prevRb);
}
// whose state the GL context holds: a canvas (its id), the page painter (0), or nobody's for sure (-1)
static int g_owner = -1;
static void apply(Ctx& x) { const VState& v = x.st;
  for (int i = 0; i < NCAPS; i++) (v.cap[i] ? glEnable : glDisable)(CAPS[i]);
  glBlendColor(v.blendColor[0], v.blendColor[1], v.blendColor[2], v.blendColor[3]); glBlendEquationSeparate(v.eqRGB, v.eqA); glBlendFuncSeparate(v.sRGB, v.dRGB, v.sA, v.dA);
  glColorMask(v.mask[0], v.mask[1], v.mask[2], v.mask[3]); glDepthMask(v.depthMask); glClearColor(v.clearColor[0], v.clearColor[1], v.clearColor[2], v.clearColor[3]); glClearDepth(v.clearDepth); glClearStencil(v.clearStencil);
  glCullFace(v.cull); glFrontFace(v.front); glDepthFunc(v.depthFunc); glDepthRange(v.dNear, v.dFar); glLineWidth(v.lineW); glPolygonOffset(v.poFactor, v.poUnits); glSampleCoverage(v.scVal, v.scInv);
  glScissor(v.scissor[0], v.scissor[1], v.scissor[2], v.scissor[3]); glViewport(v.viewport[0], v.viewport[1], v.viewport[2], v.viewport[3]);
  for (int f = 0; f < 2; f++) { GLenum face = f ? GL_BACK : GL_FRONT; glStencilFuncSeparate(face, v.stFunc[f], v.stRef[f], v.stMask[f]); glStencilMaskSeparate(face, v.stWrite[f]); glStencilOpSeparate(face, v.stFail[f], v.stZFail[f], v.stZPass[f]); }
  glHint(GL_FRAGMENT_SHADER_DERIVATIVE_HINT, v.hintDeriv);   // (GENERATE_MIPMAP_HINT: not in GL core)
  glUseProgram(v.prog); glBindVertexArray(v.vao); for (int i = 0; i < 7; i++) glBindBuffer(BUFT[i], v.buf[i]);
  for (int i = 0; i < v.maxUbo; i++) glBindBufferBase(GL_UNIFORM_BUFFER, i, v.ubo[i]); glBindBuffer(GL_UNIFORM_BUFFER, v.buf[5]);
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, v.drawFb ? v.drawFb : x.def()); glBindFramebuffer(GL_READ_FRAMEBUFFER, v.readFb ? v.readFb : x.def()); glBindRenderbuffer(GL_RENDERBUFFER, v.rb);
  for (int u = 0; u < std::max(v.maxUnit, 4); u++) { glActiveTexture(GL_TEXTURE0 + u); for (int t = 0; t < 4; t++) glBindTexture(TEXT[t], v.tex[u][t]); glBindSampler(u, v.samp[u]); }
  glActiveTexture(v.unit);
  glPixelStorei(GL_PACK_ALIGNMENT, v.packAlign); glPixelStorei(GL_UNPACK_ALIGNMENT, v.unpackAlign); glPixelStorei(GL_UNPACK_ROW_LENGTH, v.unpackRow); glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, v.unpackImgH);
  glPixelStorei(GL_UNPACK_SKIP_PIXELS, v.unpackSkipPx); glPixelStorei(GL_UNPACK_SKIP_ROWS, v.unpackSkipRows); glPixelStorei(GL_UNPACK_SKIP_IMAGES, v.unpackSkipImg);
  glPixelStorei(GL_PACK_ROW_LENGTH, v.packRow); glPixelStorei(GL_PACK_SKIP_PIXELS, v.packSkipPx); glPixelStorei(GL_PACK_SKIP_ROWS, v.packSkipRows);
  if (v.attrSet) for (int i = 0; i < 16; i++) glVertexAttrib4fv(i, v.attr[i]); }
static void use(int id) { auto it = g_ctx.find(id); if (it == g_ctx.end()) return; makeCurrent(mainContext()); g_curId = id; if (g_owner != id) { apply(it->second); g_owner = id; } }
// the painter takes the GL context: what a canvas left set that would change its drawing goes back to GL's defaults
void painterTakes() { if (g_owner == 0) return; g_owner = 0;
  for (GLenum c : {GL_RASTERIZER_DISCARD, GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_COVERAGE, GL_POLYGON_OFFSET_FILL, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_CULL_FACE, GL_SCISSOR_TEST}) glDisable(c);
  glColorMask(1, 1, 1, 1); glBlendEquation(GL_FUNC_ADD); for (int i = 0; i < 7; i++) glBindBuffer(BUFT[i], 0);
  for (int u = 0; u < 4; u++) glBindSampler(u, 0);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0); glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, 0); glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0); glPixelStorei(GL_UNPACK_SKIP_ROWS, 0); glPixelStorei(GL_UNPACK_SKIP_IMAGES, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 4); glPixelStorei(GL_PACK_ROW_LENGTH, 0); glPixelStorei(GL_PACK_SKIP_PIXELS, 0); glPixelStorei(GL_PACK_SKIP_ROWS, 0);
  glBindFramebuffer(GL_FRAMEBUFFER, 0); }
// objects deleted: no canvas keeps them bound
static void forgetTex(GLuint t) { for (auto& kv : g_ctx) for (auto& u : kv.second.st.tex) for (auto& b : u) if (b == t) b = 0; }
static void forgetBuf(GLuint b) { for (auto& kv : g_ctx) { for (auto& x : kv.second.st.buf) if (x == b) x = 0; for (auto& x : kv.second.st.ubo) if (x == b) x = 0; } }
// the drawing buffer's picture into its texture (multisampled: resolved). In its own context; bindings put back.
static void resolve(Ctx& x) { if (!x.aa) return; ProfScope ps(PK_RESOLVE);
  GLint rd = 0, dr = 0; glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rd); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &dr); GLboolean sc = glIsEnabled(GL_SCISSOR_TEST); if (sc) glDisable(GL_SCISSOR_TEST);
  GLboolean cm[4]; glGetBooleanv(GL_COLOR_WRITEMASK, cm); glColorMask(1, 1, 1, 1); GLboolean rdisc = glIsEnabled(GL_RASTERIZER_DISCARD); if (rdisc) glDisable(GL_RASTERIZER_DISCARD);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, x.msFbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, x.fbo); glBlitFramebuffer(0, 0, x.w, x.h, 0, 0, x.w, x.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, rd); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dr); if (sc) glEnable(GL_SCISSOR_TEST); glColorMask(cm[0], cm[1], cm[2], cm[3]); if (rdisc) glEnable(GL_RASTERIZER_DISCARD); }
unsigned webglTexture(int id, int* w, int* h) { auto it = g_ctx.find(id); if (it == g_ctx.end()) return 0; Ctx& x = it->second;
  if (x.drawn) { resolve(x); x.drawn = false; } if (w) *w = x.w; if (h) *h = x.h; return x.color; }
bool webglPixels(int id, std::vector<uint8_t>& out, int* w, int* h) { auto it = g_ctx.find(id); if (it == g_ctx.end()) return false; Ctx& x = it->second;
  resolve(x); GLint rd = 0; glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rd); glBindFramebuffer(GL_READ_FRAMEBUFFER, x.fbo); GLint pa, pr, psp, psr; glGetIntegerv(GL_PACK_ALIGNMENT, &pa); glGetIntegerv(GL_PACK_ROW_LENGTH, &pr); glGetIntegerv(GL_PACK_SKIP_PIXELS, &psp); glGetIntegerv(GL_PACK_SKIP_ROWS, &psr);
  glPixelStorei(GL_PACK_ALIGNMENT, 1); glPixelStorei(GL_PACK_ROW_LENGTH, 0); glPixelStorei(GL_PACK_SKIP_PIXELS, 0); glPixelStorei(GL_PACK_SKIP_ROWS, 0); GLint pb = 0; glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &pb); if (pb) glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  std::vector<uint8_t> px((size_t)x.w * x.h * 4); glReadPixels(0, 0, x.w, x.h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  glPixelStorei(GL_PACK_ALIGNMENT, pa); glPixelStorei(GL_PACK_ROW_LENGTH, pr); glPixelStorei(GL_PACK_SKIP_PIXELS, psp); glPixelStorei(GL_PACK_SKIP_ROWS, psr); if (pb) glBindBuffer(GL_PIXEL_PACK_BUFFER, pb); glBindFramebuffer(GL_READ_FRAMEBUFFER, rd);
  out.resize(px.size()); size_t row = (size_t)x.w * 4; for (int y = 0; y < x.h; y++) std::memcpy(&out[(size_t)y * row], &px[(size_t)(x.h - 1 - y) * row], row);
  if (!x.alpha) for (size_t i = 3; i < out.size(); i += 4) out[i] = 255;
  else if (x.premult) for (size_t i = 0; i < out.size(); i += 4) { unsigned A = out[i + 3]; if (A && A < 255) for (int k = 0; k < 3; k++) out[i + k] = (uint8_t)std::min(255u, out[i + k] * 255u / A); }
  *w = x.w; *h = x.h; return true; }

// ---- GLSL ES 3.00 → GLSL 3.30 core
static std::string convertShader(const std::string& src) {
  std::string s = src; size_t p = s.find("#version 300 es");
  if (p != std::string::npos) s.replace(p, 15, "#version 330 core");
  else { size_t v = s.find("#version 100"); if (v != std::string::npos) s.erase(v, 12); s = "#version 330 core\n#define PW_GLSL1 1\n" + s; }
  // precision statements: desktop GLSL has none for some sampler types; everything is high precision here anyway
  std::string out; out.reserve(s.size()); size_t i = 0;
  while (i < s.size()) { size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size(); std::string line = s.substr(i, e - i); size_t f = line.find_first_not_of(" \t");
    (void)f; size_t q = 0;   // each "precision ...;" statement goes (other statements on the same line stay)
    while ((q = line.find("precision ", q)) != std::string::npos) { size_t b = q; while (b > 0 && (line[b - 1] == ' ' || line[b - 1] == '\t')) b--;
      if (b > 0 && line[b - 1] != ';' && line[b - 1] != '}' && line[b - 1] != '{') { q += 10; continue; }
      size_t sc = line.find(';', q); if (sc == std::string::npos) break; line.erase(q, sc + 1 - q); }
    out += line; out += '\n'; i = e + 1; }
  return out; }

// ---- pixel uploads: flip / premultiply / unpacked row length; ALPHA and LUMINANCE formats
static int compsOf(GLenum fmt) { switch (fmt) { case GL_RED: case GL_RED_INTEGER: case GL_DEPTH_COMPONENT: case 0x1906: case 0x1909: return 1; case GL_RG: case GL_RG_INTEGER: case 0x190A: case GL_DEPTH_STENCIL: return 2; case GL_RGB: case GL_RGB_INTEGER: return 3; default: return 4; } }
static int typeBytes(GLenum t, int comps) { switch (t) { case GL_UNSIGNED_BYTE: case GL_BYTE: return comps; case GL_UNSIGNED_SHORT: case GL_SHORT: case GL_HALF_FLOAT: case 0x8D61: return comps * 2;
  case GL_UNSIGNED_SHORT_5_6_5: case GL_UNSIGNED_SHORT_4_4_4_4: case GL_UNSIGNED_SHORT_5_5_5_1: return 2; case GL_UNSIGNED_INT_2_10_10_10_REV: case GL_UNSIGNED_INT_24_8: case GL_UNSIGNED_INT_10F_11F_11F_REV: case GL_UNSIGNED_INT_5_9_9_9_REV: return 4;
  case GL_FLOAT_32_UNSIGNED_INT_24_8_REV: return 8; default: return comps * 4; } }
// formats GL 3.3 core doesn't have: [internal, format] to use, and the swizzle
static void legacy(GLenum& ifmt, GLenum& fmt, GLint swz[4], bool& sw) { sw = false;
  if (fmt == 0x1906) { fmt = GL_RED; if (ifmt == 0x1906) ifmt = GL_R8; GLint s[4] = {GL_ZERO, GL_ZERO, GL_ZERO, GL_RED}; std::memcpy(swz, s, sizeof s); sw = true; }   // ALPHA
  else if (fmt == 0x1909) { fmt = GL_RED; if (ifmt == 0x1909) ifmt = GL_R8; GLint s[4] = {GL_RED, GL_RED, GL_RED, GL_ONE}; std::memcpy(swz, s, sizeof s); sw = true; }   // LUMINANCE
  else if (fmt == 0x190A) { fmt = GL_RG; if (ifmt == 0x190A) ifmt = GL_RG8; GLint s[4] = {GL_RED, GL_RED, GL_RED, GL_GREEN}; std::memcpy(swz, s, sizeof s); sw = true; } }   // LUMINANCE_ALPHA
// an RGBA8 picture (rows from the top) into the format asked for (UNSIGNED_BYTE kinds only; else RGBA8)
static std::vector<uint8_t> fromRGBA(const std::vector<uint8_t>& src, int w, int h, GLenum fmt, GLenum type, bool flip, bool premul) {
  int comps = compsOf(fmt); std::vector<uint8_t> out; bool ub = type == GL_UNSIGNED_BYTE;
  if (!ub) { comps = 4; }
  out.resize((size_t)w * h * (ub ? comps : 4 * (type == GL_FLOAT ? 4 : type == GL_HALF_FLOAT || type == 0x8D61 ? 2 : 1)));
  for (int y = 0; y < h; y++) { int sy = flip ? h - 1 - y : y; const uint8_t* s = &src[(size_t)sy * w * 4];
    for (int x = 0; x < w; x++) { uint8_t r = s[x * 4], g = s[x * 4 + 1], b = s[x * 4 + 2], A = s[x * 4 + 3];
      if (premul && A < 255) { r = (uint8_t)(r * A / 255); g = (uint8_t)(g * A / 255); b = (uint8_t)(b * A / 255); }
      if (ub) { uint8_t* d = &out[((size_t)y * w + x) * comps];
        switch (fmt) { case 0x1906: d[0] = A; break; case 0x1909: case GL_RED: d[0] = r; break; case 0x190A: d[0] = r; d[1] = A; break; case GL_RG: d[0] = r; d[1] = g; break; case GL_RGB: d[0] = r; d[1] = g; d[2] = b; break; default: d[0] = r; d[1] = g; d[2] = b; d[3] = A; } }
      else if (type == GL_FLOAT) { float* d = (float*)&out[((size_t)y * w + x) * 16]; d[0] = r / 255.f; d[1] = g / 255.f; d[2] = b / 255.f; d[3] = A / 255.f; }
      else { uint16_t* d = (uint16_t*)&out[((size_t)y * w + x) * 8]; auto hf = [](float f) -> uint16_t { if (f <= 0) return 0; int e; float m = std::frexp(f, &e); return (uint16_t)(((e + 14) << 10) | ((int)((m * 2 - 1) * 1024) & 1023)); };
        d[0] = hf(r / 255.f); d[1] = hf(g / 255.f); d[2] = hf(b / 255.f); d[3] = hf(A / 255.f); } } }
  return out; }
// typed-array pixels: flip rows / premultiply (8-bit RGBA) when asked
static const uint8_t* prepTyped(Ctx& x, const uint8_t* p, size_t len, int w, int h, int depth, GLenum fmt, GLenum type, std::vector<uint8_t>& tmp) {
  if (!p || (!x.flipY && !(x.premulA && type == GL_UNSIGNED_BYTE && compsOf(fmt) == 4))) return p;
  int bpp = typeBytes(type, compsOf(fmt)); size_t row = (size_t)(x.unpackRowLength > 0 ? x.unpackRowLength : w) * bpp; size_t al = (size_t)x.unpackAlign; row = (row + al - 1) / al * al;
  size_t need = row * h * std::max(1, depth); if (len < need) return p; tmp.assign(p, p + need);
  if (x.flipY) for (int z = 0; z < std::max(1, depth); z++) { uint8_t* base = tmp.data() + row * h * z; for (int y = 0; y < h / 2; y++) std::swap_ranges(base + row * y, base + row * y + row, base + row * (h - 1 - y)); }
  if (x.premulA && type == GL_UNSIGNED_BYTE && compsOf(fmt) == 4) for (size_t i = 0; i + 3 < tmp.size(); i += 4) { unsigned A = tmp[i + 3]; for (int k = 0; k < 3; k++) tmp[i + k] = (uint8_t)(tmp[i + k] * A / 255); }
  return tmp.data(); }

#define X0 Ctx* x = cur(); if (!x) return undef(env);
// contexts
PW_FN(glCreate) { PW_ARGS(7) Ctx x; x.w = std::max(1, I(env, a[0])); x.h = std::max(1, I(env, a[1])); x.alpha = B(env, a[2]); x.depth = B(env, a[3]); x.stencil = B(env, a[4]); x.aa = B(env, a[5]); x.preserve = B(env, a[6]);
  if (!sdlWindow()) return inum(env, 0);
  glMain(); x.c = (SDL_GLContext)mainContext(); static bool once = false; if (!once) { glEnable(GL_PROGRAM_POINT_SIZE); once = true; }
  x.st.scissor[2] = x.st.viewport[2] = x.w; x.st.scissor[3] = x.st.viewport[3] = x.h;
  int id = g_next++; g_ctx[id] = x; buildBuffer(g_ctx[id]); g_owner = -1; use(id); if (glGetError) glGetError();
  return inum(env, id); }
PW_FN(glUse) { PW_ARGS(1) use(I(env, a[0])); return undef(env); }
// a new size: a new drawing buffer (the canvas's framebuffer 0)
PW_FN(glResize) { PW_ARGS(3) auto it = g_ctx.find(I(env, a[0])); if (it == g_ctx.end()) return undef(env); Ctx& x = it->second; int w = std::max(1, I(env, a[1])), h = std::max(1, I(env, a[2])); if (w == x.w && h == x.h) return undef(env);
  use(it->first); x.w = w; x.h = h; buildBuffer(x); g_owner = -1; use(it->first); return undef(env); }
PW_FN(glDestroy) { PW_ARGS(1) auto it = g_ctx.find(I(env, a[0])); if (it == g_ctx.end()) return undef(env); Ctx& x = it->second;
  if (x.fbo) { glDeleteFramebuffers(1, &x.fbo); glDeleteTextures(1, &x.color); if (x.depthRb) glDeleteRenderbuffers(1, &x.depthRb); }
  if (x.msFbo) { glDeleteFramebuffers(1, &x.msFbo); glDeleteRenderbuffers(1, &x.msColor); if (x.msDepth) glDeleteRenderbuffers(1, &x.msDepth); }
  g_ctx.erase(it); if (g_curId == I(env, a[0])) g_curId = 0; if (g_owner == I(env, a[0])) g_owner = -1; return undef(env); }
PW_FN(glDrawn) { X0 x->drawn = true; return undef(env); }   // something was drawn: the painter shows the new picture
// framebuffers: 0 means the canvas's drawing buffer
PW_FN(bindFramebuffer) { PW_ARGS(2) X0 GLenum t = U(env, a[0]); GLuint f = U(env, a[1]); glBindFramebuffer(t, f ? f : x->def()); if (t != GL_READ_FRAMEBUFFER) x->st.drawFb = f; if (t != GL_DRAW_FRAMEBUFFER) x->st.readFb = f; return undef(env); }
PW_FN(drawBuffers) { PW_ARGS(1) X0 size_t n, b; uint8_t* p = bytes(env, a[0], &n, &b); if (!p) return undef(env); std::vector<GLenum> v(n / 4); std::memcpy(v.data(), p, v.size() * 4);
  GLint f = 0; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &f); if ((GLuint)f == x->def()) for (auto& e : v) if (e == GL_BACK) e = GL_COLOR_ATTACHMENT0;
  glDrawBuffers((GLsizei)v.size(), v.data()); return undef(env); }
PW_FN(readBuffer) { PW_ARGS(1) X0 GLenum m = U(env, a[0]); GLint f = 0; glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &f); if ((GLuint)f == x->def() && m == GL_BACK) m = GL_COLOR_ATTACHMENT0; glReadBuffer(m); return undef(env); }
PW_FN(readPixels) { PW_ARGS(8) X0 int X = I(env, a[0]), Y = I(env, a[1]), w = I(env, a[2]), h = I(env, a[3]); GLenum fmt = U(env, a[4]), type = U(env, a[5]); size_t n; uint8_t* p = bytes(env, a[6], &n); size_t off = (size_t)D(env, a[7]);
  if (!p) return undef(env); GLint rd = 0; glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &rd); bool def = (GLuint)rd == x->def();
  if (def && x->aa) { resolve(*x); makeCurrent(x->c); glBindFramebuffer(GL_READ_FRAMEBUFFER, x->fbo); }
  glReadPixels(X, Y, w, h, fmt, type, p + off); if (def && x->aa) glBindFramebuffer(GL_READ_FRAMEBUFFER, rd); return undef(env); }
// shaders and programs
PW_FN(createShader) { PW_ARGS(1) return inum(env, (int)glCreateShader(U(env, a[0]))); }
PW_FN(shaderSource) { PW_ARGS(2) std::string s = convertShader(S(env, a[1])); const char* p = s.c_str(); GLint l = (GLint)s.size(); glShaderSource(U(env, a[0]), 1, &p, &l); return undef(env); }
PW_FN(compileShader) { PW_ARGS(1) glCompileShader(U(env, a[0])); return undef(env); }
PW_FN(getShaderParameter) { PW_ARGS(2) GLint v = 0; glGetShaderiv(U(env, a[0]), U(env, a[1]), &v); return inum(env, v); }
PW_FN(getShaderInfoLog) { PW_ARGS(1) GLint l = 0; glGetShaderiv(U(env, a[0]), GL_INFO_LOG_LENGTH, &l); std::string s(std::max(1, l), '\0'); glGetShaderInfoLog(U(env, a[0]), l, nullptr, s.data()); s.resize(std::strlen(s.c_str())); return str(env, s); }
PW_FN(createProgram) { return inum(env, (int)glCreateProgram()); }
PW_FN(getProgramParameter) { PW_ARGS(2) GLint v = 0; glGetProgramiv(U(env, a[0]), U(env, a[1]), &v); return inum(env, v); }
PW_FN(getProgramInfoLog) { PW_ARGS(1) GLint l = 0; glGetProgramiv(U(env, a[0]), GL_INFO_LOG_LENGTH, &l); std::string s(std::max(1, l), '\0'); glGetProgramInfoLog(U(env, a[0]), l, nullptr, s.data()); s.resize(std::strlen(s.c_str())); return str(env, s); }
static napi_value activeInfo(napi_env env, GLint size, GLenum type, const char* name) { napi_value o; napi_create_object(env, &o); napi_set_named_property(env, o, "size", inum(env, size)); napi_set_named_property(env, o, "type", inum(env, (int)type)); napi_set_named_property(env, o, "name", str(env, name)); return o; }
PW_FN(getActiveUniform) { PW_ARGS(2) char nm[256]; GLint sz = 0; GLenum t = 0; GLsizei l = 0; glGetActiveUniform(U(env, a[0]), U(env, a[1]), 255, &l, &sz, &t, nm); nm[l] = 0; if (!l) return null_(env); return activeInfo(env, sz, t, nm); }
PW_FN(getActiveAttrib) { PW_ARGS(2) char nm[256]; GLint sz = 0; GLenum t = 0; GLsizei l = 0; glGetActiveAttrib(U(env, a[0]), U(env, a[1]), 255, &l, &sz, &t, nm); nm[l] = 0; if (!l) return null_(env); return activeInfo(env, sz, t, nm); }
PW_FN(getUniformLocation) { PW_ARGS(2) return inum(env, glGetUniformLocation(U(env, a[0]), S(env, a[1]).c_str())); }
PW_FN(getAttribLocation) { PW_ARGS(2) return inum(env, glGetAttribLocation(U(env, a[0]), S(env, a[1]).c_str())); }
PW_FN(bindAttribLocation) { PW_ARGS(3) glBindAttribLocation(U(env, a[0]), U(env, a[1]), S(env, a[2]).c_str()); return undef(env); }
PW_FN(getUniformBlockIndex) { PW_ARGS(2) return inum(env, (int)glGetUniformBlockIndex(U(env, a[0]), S(env, a[1]).c_str())); }
// buffers: bufferData(target, size | data, usage); bufferSubData(target, offset, data); offsets in bytes
PW_FN(bufferData) { PW_ARGS(5) GLenum t = U(env, a[0]); napi_valuetype vt; napi_typeof(env, a[1], &vt);
  if (vt == napi_number) { glBufferData(t, (GLsizeiptr)D(env, a[1]), nullptr, U(env, a[2])); return undef(env); }
  size_t n, b; uint8_t* p = bytes(env, a[1], &n, &b); size_t off = (size_t)D(env, a[3]) * b, len = isNull(env, a[4]) || D(env, a[4]) == 0 ? (n > off ? n - off : 0) : (size_t)D(env, a[4]) * b;
  glBufferData(t, (GLsizeiptr)len, p ? p + off : nullptr, U(env, a[2])); return undef(env); }
PW_FN(bufferSubData) { PW_ARGS(5) size_t n, b; uint8_t* p = bytes(env, a[2], &n, &b); if (!p) return undef(env); size_t off = (size_t)D(env, a[3]) * b, len = isNull(env, a[4]) || D(env, a[4]) == 0 ? (n > off ? n - off : 0) : (size_t)D(env, a[4]) * b;
  glBufferSubData(U(env, a[0]), (GLintptr)D(env, a[1]), (GLsizeiptr)len, p + off); return undef(env); }
PW_FN(getBufferSubData) { PW_ARGS(5) size_t n, b; uint8_t* p = bytes(env, a[2], &n, &b); if (!p) return undef(env); size_t off = (size_t)D(env, a[3]) * b, len = isNull(env, a[4]) || D(env, a[4]) == 0 ? n - off : (size_t)D(env, a[4]) * b;
  glGetBufferSubData(U(env, a[0]), (GLintptr)D(env, a[1]), (GLsizeiptr)len, p + off); return undef(env); }
// textures: pixels from a typed array (with offset in elements), or from a picture source (kind, id: canvas / picture / WebGL canvas)
PW_FN(pixelStorei) { PW_ARGS(2) X0 GLenum p = U(env, a[0]); int v = I(env, a[1]);
  switch (p) { case 0x9240: x->flipY = v != 0; break; case 0x9241: x->premulA = v != 0; break; case 0x9243: break;   // UNPACK_FLIP_Y, PREMULTIPLY_ALPHA, COLORSPACE_CONVERSION
    case GL_UNPACK_ALIGNMENT: x->unpackAlign = x->st.unpackAlign = v; glPixelStorei(p, v); break; case GL_PACK_ALIGNMENT: x->packAlign = x->st.packAlign = v; glPixelStorei(p, v); break;
    case GL_UNPACK_ROW_LENGTH: x->unpackRowLength = x->st.unpackRow = v; glPixelStorei(p, v); break; case GL_UNPACK_IMAGE_HEIGHT: x->unpackImageHeight = x->st.unpackImgH = v; glPixelStorei(p, v); break;
    case GL_UNPACK_SKIP_PIXELS: x->unpackSkipPixels = x->st.unpackSkipPx = v; glPixelStorei(p, v); break; case GL_UNPACK_SKIP_ROWS: x->unpackSkipRows = x->st.unpackSkipRows = v; glPixelStorei(p, v); break; case GL_UNPACK_SKIP_IMAGES: x->unpackSkipImages = x->st.unpackSkipImg = v; glPixelStorei(p, v); break;
    case GL_PACK_ROW_LENGTH: x->st.packRow = v; glPixelStorei(p, v); break; case GL_PACK_SKIP_PIXELS: x->st.packSkipPx = v; glPixelStorei(p, v); break; case GL_PACK_SKIP_ROWS: x->st.packSkipRows = v; glPixelStorei(p, v); break;
    default: glPixelStorei(p, v); }
  return undef(env); }
static void swizzleFor(GLenum target, bool sw, const GLint* swz) { if (sw) glTexParameteriv(target == GL_TEXTURE_CUBE_MAP_POSITIVE_X || (target >= GL_TEXTURE_CUBE_MAP_POSITIVE_X && target <= GL_TEXTURE_CUBE_MAP_NEGATIVE_Z) ? GL_TEXTURE_CUBE_MAP : target, GL_TEXTURE_SWIZZLE_RGBA, swz); }
// texImage2D(target, level, internalformat, w, h, border, format, type, data | null, srcOffset, srcKind, srcId)
PW_FN(texImage2D) { PW_ARGS(12) X0 GLenum t = U(env, a[0]), ifmt = U(env, a[2]), fmt = U(env, a[6]), type = U(env, a[7]); int lvl = I(env, a[1]), w = I(env, a[3]), h = I(env, a[4]); int kind = I(env, a[10]);
  GLint swz[4]; bool sw; legacy(ifmt, fmt, swz, sw);
  if (kind) { std::vector<uint8_t> px; int sw0, sh0; if (!sourcePixels(kind, I(env, a[11]), px, &sw0, &sh0)) return undef(env); use(g_curId);
    GLenum ofmt = U(env, a[6]); std::vector<uint8_t> d = fromRGBA(px, sw0, sh0, ofmt, type, x->flipY, x->premulA); GLint al; glGetIntegerv(GL_UNPACK_ALIGNMENT, &al); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLint rl; glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rl); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexImage2D(t, lvl, (GLint)ifmt, sw0, sh0, 0, fmt, type, d.data()); glPixelStorei(GL_UNPACK_ALIGNMENT, al); glPixelStorei(GL_UNPACK_ROW_LENGTH, rl); swizzleFor(t, sw, swz); return undef(env); }
  size_t n, b; uint8_t* p = isNull(env, a[8]) ? nullptr : bytes(env, a[8], &n, &b); if (p) { size_t off = (size_t)D(env, a[9]) * b; p += off; n -= std::min(n, off); }
  std::vector<uint8_t> tmp; const uint8_t* q = prepTyped(*x, p, n, w, h, 1, U(env, a[6]), type, tmp);
  glTexImage2D(t, lvl, (GLint)ifmt, w, h, 0, fmt, type, q); swizzleFor(t, sw, swz); return undef(env); }
// texSubImage2D(target, level, x, y, w, h, format, type, data | null, srcOffset, srcKind, srcId)
PW_FN(texSubImage2D) { PW_ARGS(12) X0 GLenum t = U(env, a[0]), fmt = U(env, a[6]), type = U(env, a[7]), ifmt = fmt; int lvl = I(env, a[1]), X = I(env, a[2]), Y = I(env, a[3]), w = I(env, a[4]), h = I(env, a[5]); int kind = I(env, a[10]);
  GLint swz[4]; bool sw; legacy(ifmt, fmt, swz, sw);
  if (kind) { std::vector<uint8_t> px; int sw0, sh0; if (!sourcePixels(kind, I(env, a[11]), px, &sw0, &sh0)) return undef(env); use(g_curId);
    std::vector<uint8_t> d = fromRGBA(px, sw0, sh0, U(env, a[6]), type, x->flipY, x->premulA); GLint al; glGetIntegerv(GL_UNPACK_ALIGNMENT, &al); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLint rl; glGetIntegerv(GL_UNPACK_ROW_LENGTH, &rl); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glTexSubImage2D(t, lvl, X, Y, sw0, sh0, fmt, type, d.data()); glPixelStorei(GL_UNPACK_ALIGNMENT, al); glPixelStorei(GL_UNPACK_ROW_LENGTH, rl); return undef(env); }
  size_t n, b; uint8_t* p = bytes(env, a[8], &n, &b); if (!p) return undef(env); size_t off = (size_t)D(env, a[9]) * b; p += off; n -= std::min(n, off);
  std::vector<uint8_t> tmp; const uint8_t* q = prepTyped(*x, p, n, w, h, 1, U(env, a[6]), type, tmp); glTexSubImage2D(t, lvl, X, Y, w, h, fmt, type, q); return undef(env); }
// texImage3D(target, level, internalformat, w, h, d, border, format, type, data | null, srcOffset)
PW_FN(texImage3D) { PW_ARGS(11) X0 GLenum ifmt = U(env, a[2]), fmt = U(env, a[7]), type = U(env, a[8]); int w = I(env, a[3]), h = I(env, a[4]), dp = I(env, a[5]); GLint swz[4]; bool sw; legacy(ifmt, fmt, swz, sw);
  size_t n = 0, b = 1; uint8_t* p = isNull(env, a[9]) ? nullptr : bytes(env, a[9], &n, &b); if (p) { size_t off = (size_t)D(env, a[10]) * b; p += off; n -= std::min(n, off); }
  std::vector<uint8_t> tmp; const uint8_t* q = prepTyped(*x, p, n, w, h, dp, U(env, a[7]), type, tmp);
  glTexImage3D(U(env, a[0]), I(env, a[1]), (GLint)ifmt, w, h, dp, 0, fmt, type, q); swizzleFor(U(env, a[0]), sw, swz); return undef(env); }
PW_FN(texSubImage3D) { PW_ARGS(12) X0 GLenum fmt = U(env, a[8]), type = U(env, a[9]), ifmt = fmt; GLint swz[4]; bool sw; legacy(ifmt, fmt, swz, sw); int w = I(env, a[5]), h = I(env, a[6]), dp = I(env, a[7]);
  size_t n, b; uint8_t* p = bytes(env, a[10], &n, &b); if (!p) return undef(env); size_t off = (size_t)D(env, a[11]) * b; p += off; n -= std::min(n, off);
  std::vector<uint8_t> tmp; const uint8_t* q = prepTyped(*x, p, n, w, h, dp, U(env, a[8]), type, tmp);
  glTexSubImage3D(U(env, a[0]), I(env, a[1]), I(env, a[2]), I(env, a[3]), I(env, a[4]), w, h, dp, fmt, type, q); return undef(env); }
PW_FN(texStorage2D) { PW_ARGS(5) glTexStorage2D(U(env, a[0]), I(env, a[1]), U(env, a[2]), I(env, a[3]), I(env, a[4])); return undef(env); }
PW_FN(texStorage3D) { PW_ARGS(6) glTexStorage3D(U(env, a[0]), I(env, a[1]), U(env, a[2]), I(env, a[3]), I(env, a[4]), I(env, a[5])); return undef(env); }
PW_FN(compressedTexImage2D) { PW_ARGS(7) size_t n; uint8_t* p = bytes(env, a[6], &n); glCompressedTexImage2D(U(env, a[0]), I(env, a[1]), U(env, a[2]), I(env, a[3]), I(env, a[4]), 0, (GLsizei)n, p); return undef(env); }
PW_FN(compressedTexSubImage2D) { PW_ARGS(8) size_t n; uint8_t* p = bytes(env, a[7], &n); glCompressedTexSubImage2D(U(env, a[0]), I(env, a[1]), I(env, a[2]), I(env, a[3]), I(env, a[4]), I(env, a[5]), U(env, a[6]), (GLsizei)n, p); return undef(env); }
// uniforms: (location, typed array, srcOffset, srcLength) / matrices (location, transpose, array, offset, length)
#define UV(name, gl, T, comps) PW_FN(name) { PW_ARGS(4) size_t n, b; uint8_t* p = bytes(env, a[1], &n, &b); if (!p) return undef(env); size_t off = (size_t)D(env, a[2]), cnt = n / sizeof(T) - std::min(n / sizeof(T), off); \
  if (!isNull(env, a[3]) && D(env, a[3]) > 0) cnt = std::min(cnt, (size_t)D(env, a[3])); gl(I(env, a[0]), (GLsizei)(cnt / comps), (const T*)p + off); return undef(env); }
UV(uniform1fv, glUniform1fv, GLfloat, 1) UV(uniform2fv, glUniform2fv, GLfloat, 2) UV(uniform3fv, glUniform3fv, GLfloat, 3) UV(uniform4fv, glUniform4fv, GLfloat, 4)
UV(uniform1iv, glUniform1iv, GLint, 1) UV(uniform2iv, glUniform2iv, GLint, 2) UV(uniform3iv, glUniform3iv, GLint, 3) UV(uniform4iv, glUniform4iv, GLint, 4)
UV(uniform1uiv, glUniform1uiv, GLuint, 1) UV(uniform2uiv, glUniform2uiv, GLuint, 2) UV(uniform3uiv, glUniform3uiv, GLuint, 3) UV(uniform4uiv, glUniform4uiv, GLuint, 4)
#define UM(name, gl, comps) PW_FN(name) { PW_ARGS(5) size_t n, b; uint8_t* p = bytes(env, a[2], &n, &b); if (!p) return undef(env); size_t off = (size_t)D(env, a[3]), cnt = n / 4 - std::min(n / 4, off); \
  if (!isNull(env, a[4]) && D(env, a[4]) > 0) cnt = std::min(cnt, (size_t)D(env, a[4])); gl(I(env, a[0]), (GLsizei)(cnt / comps), B(env, a[1]), (const GLfloat*)p + off); return undef(env); }
UM(uniformMatrix2fv, glUniformMatrix2fv, 4) UM(uniformMatrix3fv, glUniformMatrix3fv, 9) UM(uniformMatrix4fv, glUniformMatrix4fv, 16)
PW_FN(uniform1f) { PW_ARGS(2) glUniform1f(I(env, a[0]), F(env, a[1])); return undef(env); }
PW_FN(uniform2f) { PW_ARGS(3) glUniform2f(I(env, a[0]), F(env, a[1]), F(env, a[2])); return undef(env); }
PW_FN(uniform3f) { PW_ARGS(4) glUniform3f(I(env, a[0]), F(env, a[1]), F(env, a[2]), F(env, a[3])); return undef(env); }
PW_FN(uniform4f) { PW_ARGS(5) glUniform4f(I(env, a[0]), F(env, a[1]), F(env, a[2]), F(env, a[3]), F(env, a[4])); return undef(env); }
PW_FN(uniform1i) { PW_ARGS(2) glUniform1i(I(env, a[0]), I(env, a[1])); return undef(env); }
PW_FN(uniform2i) { PW_ARGS(3) glUniform2i(I(env, a[0]), I(env, a[1]), I(env, a[2])); return undef(env); }
PW_FN(uniform3i) { PW_ARGS(4) glUniform3i(I(env, a[0]), I(env, a[1]), I(env, a[2]), I(env, a[3])); return undef(env); }
PW_FN(uniform4i) { PW_ARGS(5) glUniform4i(I(env, a[0]), I(env, a[1]), I(env, a[2]), I(env, a[3]), I(env, a[4])); return undef(env); }
PW_FN(uniform1ui) { PW_ARGS(2) glUniform1ui(I(env, a[0]), U(env, a[1])); return undef(env); }
PW_FN(uniform2ui) { PW_ARGS(3) glUniform2ui(I(env, a[0]), U(env, a[1]), U(env, a[2])); return undef(env); }
PW_FN(uniform3ui) { PW_ARGS(4) glUniform3ui(I(env, a[0]), U(env, a[1]), U(env, a[2]), U(env, a[3])); return undef(env); }
PW_FN(uniform4ui) { PW_ARGS(5) glUniform4ui(I(env, a[0]), U(env, a[1]), U(env, a[2]), U(env, a[3]), U(env, a[4])); return undef(env); }
PW_FN(vertexAttribfv) { PW_ARGS(3) size_t n, b; float* p = (float*)bytes(env, a[2], &n, &b); if (!p) return undef(env); int k = I(env, a[1]); GLuint i = U(env, a[0]);
  if (Ctx* x = cur()) if (i < 16) { if (!x->st.attrSet) { for (auto& q : x->st.attr) { q[0] = q[1] = q[2] = 0; q[3] = 1; } x->st.attrSet = true; } for (int c = 0; c < 4; c++) x->st.attr[i][c] = c < k ? p[c] : (c == 3 ? 1.f : 0.f); }
  if (k == 1) glVertexAttrib1fv(i, p); else if (k == 2) glVertexAttrib2fv(i, p); else if (k == 3) glVertexAttrib3fv(i, p); else glVertexAttrib4fv(i, p); return undef(env); }
// getParameter's numbers: ints (count) / floats (count) / a string
PW_FN(getIntegerv) { PW_ARGS(2) GLint v[16] = {0}; int n = std::min(16, std::max(1, I(env, a[1]))); glGetIntegerv(U(env, a[0]), v); if (n == 1) return inum(env, v[0]);
  napi_value r; napi_create_array_with_length(env, n, &r); for (int i = 0; i < n; i++) napi_set_element(env, r, i, inum(env, v[i])); return r; }
PW_FN(getFloatv) { PW_ARGS(2) GLfloat v[16] = {0}; int n = std::min(16, std::max(1, I(env, a[1]))); glGetFloatv(U(env, a[0]), v); if (n == 1) return num(env, v[0]);
  napi_value r; napi_create_array_with_length(env, n, &r); for (int i = 0; i < n; i++) napi_set_element(env, r, i, num(env, v[i])); return r; }
PW_FN(getString) { PW_ARGS(1) const GLubyte* s = glGetString(U(env, a[0])); return str(env, s ? (const char*)s : ""); }
PW_FN(isEnabled) { PW_ARGS(1) return boolean(env, glIsEnabled(U(env, a[0]))); }
PW_FN(getError) { return inum(env, (int)glGetError()); }
// object names
#define GEN(name, gl) PW_FN(name) { GLuint i = 0; gl(1, &i); return inum(env, (int)i); }
#define DEL(name, gl, forget) PW_FN(name) { PW_ARGS(1) GLuint i = U(env, a[0]); if (i) { gl(1, &i); for (auto& kv : g_ctx) { VState& v = kv.second.st; (void)v; forget; } } return undef(env); }
PW_FN(createBuffer) { GLuint i = 0; glGenBuffers(1, &i); g_buf++; return inum(env, (int)i); } PW_FN(createTexture) { GLuint i = 0; glGenTextures(1, &i); g_tex++; return inum(env, (int)i); } GEN(createFramebuffer, glGenFramebuffers) GEN(createRenderbuffer, glGenRenderbuffers) GEN(createVertexArray, glGenVertexArrays) GEN(createQuery, glGenQueries) GEN(createSampler, glGenSamplers)
PW_FN(deleteBuffer) { PW_ARGS(1) GLuint i = U(env, a[0]); if (i) { glDeleteBuffers(1, &i); g_buf--; forgetBuf(i); } return undef(env); } PW_FN(deleteTexture) { PW_ARGS(1) GLuint i = U(env, a[0]); if (i) { glDeleteTextures(1, &i); g_tex--; forgetTex(i); } return undef(env); } DEL(deleteFramebuffer, glDeleteFramebuffers, { if (v.drawFb == i) v.drawFb = 0; if (v.readFb == i) v.readFb = 0; }) DEL(deleteRenderbuffer, glDeleteRenderbuffers, { if (v.rb == i) v.rb = 0; }) DEL(deleteVertexArray, glDeleteVertexArrays, { if (v.vao == i) v.vao = 0; }) DEL(deleteQuery, glDeleteQueries, {}) DEL(deleteSampler, glDeleteSamplers, { for (auto& q : v.samp) if (q == i) q = 0; })
PW_FN(deleteShader) { PW_ARGS(1) glDeleteShader(U(env, a[0])); return undef(env); }
PW_FN(deleteProgram) { PW_ARGS(1) glDeleteProgram(U(env, a[0])); return undef(env); }
// the rest: plain numbers in, nothing out
#define P1(name, gl, A) PW_FN(name) { PW_ARGS(1) gl(A(env, a[0])); return undef(env); }
#define P2(name, gl, A, B_) PW_FN(name) { PW_ARGS(2) gl(A(env, a[0]), B_(env, a[1])); return undef(env); }
#define P3(name, gl, A, B_, C) PW_FN(name) { PW_ARGS(3) gl(A(env, a[0]), B_(env, a[1]), C(env, a[2])); return undef(env); }
#define P4(name, gl, A, B_, C, Dd) PW_FN(name) { PW_ARGS(4) gl(A(env, a[0]), B_(env, a[1]), C(env, a[2]), Dd(env, a[3])); return undef(env); }
#define P5(name, gl, A, B_, C, Dd, E) PW_FN(name) { PW_ARGS(5) gl(A(env, a[0]), B_(env, a[1]), C(env, a[2]), Dd(env, a[3]), E(env, a[4])); return undef(env); }
static GLboolean BB(napi_env e, napi_value v) { return B(e, v) ? GL_TRUE : GL_FALSE; }
static GLintptr IP(napi_env e, napi_value v) { return (GLintptr)D(e, v); }
static const void* OFF(napi_env e, napi_value v) { return (const void*)(uintptr_t)D(e, v); }
P2(attachShader, glAttachShader, U, U) P2(detachShader, glDetachShader, U, U) P1(linkProgram, glLinkProgram, U) P1(validateProgram, glValidateProgram, U)

P3(samplerParameteri, glSamplerParameteri, U, U, I) P3(samplerParameterf, glSamplerParameterf, U, U, F)


// state: into GL and into the canvas's own copy (put back when it draws after the painter or another canvas)
#define ST(name, n, ...) PW_FN(name) { PW_ARGS(n) X0 VState& v = x->st; (void)v; __VA_ARGS__; return undef(env); }
static int faces(GLenum f) { return f == GL_FRONT ? 1 : f == GL_BACK ? 2 : 3; }
ST(activeTexture, 1, { GLenum u = U(env, a[0]); glActiveTexture(u); int k = (int)u - GL_TEXTURE0; if (k >= 0 && k < NUNITS) { v.unit = u; v.maxUnit = std::max(v.maxUnit, k + 1); } })
ST(useProgram, 1, { v.prog = U(env, a[0]); glUseProgram(v.prog); })
ST(bindBuffer, 2, { GLenum t = U(env, a[0]); GLuint b = U(env, a[1]); glBindBuffer(t, b); int k = bufIdx(t); if (k >= 0) v.buf[k] = b; })
ST(bindBufferBase, 3, { GLenum t = U(env, a[0]); GLuint i = U(env, a[1]), b = U(env, a[2]); glBindBufferBase(t, i, b); if (t == GL_UNIFORM_BUFFER) { v.buf[5] = b; if (i < (GLuint)NUBO) { v.ubo[i] = b; v.maxUbo = std::max(v.maxUbo, (int)i + 1); } } else if (t == GL_TRANSFORM_FEEDBACK_BUFFER) v.buf[6] = b; })
ST(bindRenderbuffer, 2, { v.rb = U(env, a[1]); glBindRenderbuffer(U(env, a[0]), v.rb); })
ST(bindTexture, 2, { GLenum t = U(env, a[0]); GLuint tx = U(env, a[1]); glBindTexture(t, tx); int u = (int)v.unit - GL_TEXTURE0, k = texIdx(t); if (k >= 0 && u >= 0 && u < NUNITS) v.tex[u][k] = tx; })
ST(bindVertexArray, 1, { v.vao = U(env, a[0]); glBindVertexArray(v.vao); })
ST(bindSampler, 2, { GLuint u = U(env, a[0]), sm = U(env, a[1]); glBindSampler(u, sm); if (u < (GLuint)NUNITS) { v.samp[u] = sm; v.maxUnit = std::max(v.maxUnit, (int)u + 1); } })
ST(blendColor, 4, { for (int k = 0; k < 4; k++) v.blendColor[k] = F(env, a[k]); glBlendColor(v.blendColor[0], v.blendColor[1], v.blendColor[2], v.blendColor[3]); })
ST(blendEquation, 1, { v.eqRGB = v.eqA = U(env, a[0]); glBlendEquation(v.eqRGB); })
ST(blendEquationSeparate, 2, { v.eqRGB = U(env, a[0]); v.eqA = U(env, a[1]); glBlendEquationSeparate(v.eqRGB, v.eqA); })
ST(blendFunc, 2, { v.sRGB = v.sA = U(env, a[0]); v.dRGB = v.dA = U(env, a[1]); glBlendFunc(v.sRGB, v.dRGB); })
ST(blendFuncSeparate, 4, { v.sRGB = U(env, a[0]); v.dRGB = U(env, a[1]); v.sA = U(env, a[2]); v.dA = U(env, a[3]); glBlendFuncSeparate(v.sRGB, v.dRGB, v.sA, v.dA); })
ST(clearColor, 4, { for (int k = 0; k < 4; k++) v.clearColor[k] = F(env, a[k]); glClearColor(v.clearColor[0], v.clearColor[1], v.clearColor[2], v.clearColor[3]); })
ST(clearDepth, 1, { v.clearDepth = D(env, a[0]); glClearDepth(v.clearDepth); })
ST(clearStencil, 1, { v.clearStencil = I(env, a[0]); glClearStencil(v.clearStencil); })
ST(colorMask, 4, { for (int k = 0; k < 4; k++) v.mask[k] = B(env, a[k]); glColorMask(v.mask[0], v.mask[1], v.mask[2], v.mask[3]); })
ST(cullFace, 1, { v.cull = U(env, a[0]); glCullFace(v.cull); })
ST(depthFunc, 1, { v.depthFunc = U(env, a[0]); glDepthFunc(v.depthFunc); })
ST(depthMask, 1, { v.depthMask = B(env, a[0]); glDepthMask(v.depthMask); })
ST(depthRange, 2, { v.dNear = D(env, a[0]); v.dFar = D(env, a[1]); glDepthRange(v.dNear, v.dFar); })
ST(enable, 1, { GLenum c = U(env, a[0]); glEnable(c); int k = capIdx(c); if (k >= 0) v.cap[k] = true; })
ST(disable, 1, { GLenum c = U(env, a[0]); glDisable(c); int k = capIdx(c); if (k >= 0) v.cap[k] = false; })
ST(frontFace, 1, { v.front = U(env, a[0]); glFrontFace(v.front); })
ST(hint, 2, { GLenum t = U(env, a[0]), m = U(env, a[1]); if (t != 0x8192) glHint(t, m); if (t == 0x8192) v.hintMip = m; else if (t == GL_FRAGMENT_SHADER_DERIVATIVE_HINT) v.hintDeriv = m; })
ST(lineWidth, 1, { v.lineW = F(env, a[0]); glLineWidth(v.lineW); })
ST(polygonOffset, 2, { v.poFactor = F(env, a[0]); v.poUnits = F(env, a[1]); glPolygonOffset(v.poFactor, v.poUnits); })
ST(sampleCoverage, 2, { v.scVal = F(env, a[0]); v.scInv = B(env, a[1]); glSampleCoverage(v.scVal, v.scInv); })
ST(scissor, 4, { for (int k = 0; k < 4; k++) v.scissor[k] = I(env, a[k]); glScissor(v.scissor[0], v.scissor[1], v.scissor[2], v.scissor[3]); })
ST(viewport, 4, { for (int k = 0; k < 4; k++) v.viewport[k] = I(env, a[k]); glViewport(v.viewport[0], v.viewport[1], v.viewport[2], v.viewport[3]); })
ST(stencilFunc, 3, { GLenum f = U(env, a[0]); int r = I(env, a[1]); GLuint m = U(env, a[2]); glStencilFunc(f, r, m); for (int k = 0; k < 2; k++) { v.stFunc[k] = f; v.stRef[k] = r; v.stMask[k] = m; } })
ST(stencilFuncSeparate, 4, { int fc = faces(U(env, a[0])); GLenum f = U(env, a[1]); int r = I(env, a[2]); GLuint m = U(env, a[3]); glStencilFuncSeparate(U(env, a[0]), f, r, m); for (int k = 0; k < 2; k++) if (fc & (1 << k)) { v.stFunc[k] = f; v.stRef[k] = r; v.stMask[k] = m; } })
ST(stencilMask, 1, { GLuint m = U(env, a[0]); glStencilMask(m); v.stWrite[0] = v.stWrite[1] = m; })
ST(stencilMaskSeparate, 2, { int fc = faces(U(env, a[0])); GLuint m = U(env, a[1]); glStencilMaskSeparate(U(env, a[0]), m); for (int k = 0; k < 2; k++) if (fc & (1 << k)) v.stWrite[k] = m; })
ST(stencilOp, 3, { GLenum f = U(env, a[0]), zf = U(env, a[1]), zp = U(env, a[2]); glStencilOp(f, zf, zp); for (int k = 0; k < 2; k++) { v.stFail[k] = f; v.stZFail[k] = zf; v.stZPass[k] = zp; } })
ST(stencilOpSeparate, 4, { int fc = faces(U(env, a[0])); GLenum f = U(env, a[1]), zf = U(env, a[2]), zp = U(env, a[3]); glStencilOpSeparate(U(env, a[0]), f, zf, zp); for (int k = 0; k < 2; k++) if (fc & (1 << k)) { v.stFail[k] = f; v.stZFail[k] = zf; v.stZPass[k] = zp; } })
PW_FN(clear) { PW_ARGS(1) X0 glClear(U(env, a[0])); x->drawn = true; return undef(env); }


P1(disableVertexAttribArray, glDisableVertexAttribArray, U) P1(enableVertexAttribArray, glEnableVertexAttribArray, U) P1(generateMipmap, glGenerateMipmap, U)


P3(texParameteri, glTexParameteri, U, U, I) P3(texParameterf, glTexParameterf, U, U, F)
P4(framebufferRenderbuffer, glFramebufferRenderbuffer, U, U, U, U) P5(framebufferTexture2D, glFramebufferTexture2D, U, U, U, U, I) P5(framebufferTextureLayer, glFramebufferTextureLayer, U, U, U, I, I)
// depth renderbuffers: 16-bit ones are made 24-bit, so a multisampled target (24-bit) and its resolve target match for blits (as in browsers)
static GLenum rbFormat(GLenum f) { return f == GL_DEPTH_COMPONENT16 ? GL_DEPTH_COMPONENT24 : f; }
PW_FN(renderbufferStorage) { PW_ARGS(4) X0 glRenderbufferStorage(U(env, a[0]), rbFormat(U(env, a[1])), I(env, a[2]), I(env, a[3])); return undef(env); }
PW_FN(renderbufferStorageMultisample) { PW_ARGS(5) X0 glRenderbufferStorageMultisample(U(env, a[0]), I(env, a[1]), rbFormat(U(env, a[2])), I(env, a[3]), I(env, a[4])); return undef(env); } P3(uniformBlockBinding, glUniformBlockBinding, U, U, U)
P2(vertexAttribDivisor, glVertexAttribDivisor, U, U) P2(beginQuery, glBeginQuery, U, U) P1(endQuery, glEndQuery, U)
P5(copyBufferSubData, glCopyBufferSubData, U, U, IP, IP, IP)
PW_FN(checkFramebufferStatus) { PW_ARGS(1) return inum(env, (int)glCheckFramebufferStatus(U(env, a[0]))); }
PW_FN(drawArrays) { PW_ARGS(3) X0 glDrawArrays(U(env, a[0]), I(env, a[1]), I(env, a[2])); x->drawn = true; return undef(env); }
PW_FN(drawElements) { PW_ARGS(4) X0 glDrawElements(U(env, a[0]), I(env, a[1]), U(env, a[2]), OFF(env, a[3])); x->drawn = true; return undef(env); }
PW_FN(drawArraysInstanced) { PW_ARGS(4) X0 glDrawArraysInstanced(U(env, a[0]), I(env, a[1]), I(env, a[2]), I(env, a[3])); x->drawn = true; return undef(env); }
PW_FN(drawElementsInstanced) { PW_ARGS(5) X0 glDrawElementsInstanced(U(env, a[0]), I(env, a[1]), U(env, a[2]), OFF(env, a[3]), I(env, a[4])); x->drawn = true; return undef(env); }
PW_FN(drawRangeElements) { PW_ARGS(6) X0 glDrawRangeElements(U(env, a[0]), U(env, a[1]), U(env, a[2]), I(env, a[3]), U(env, a[4]), OFF(env, a[5])); x->drawn = true; return undef(env); }
PW_FN(clearBufferfv) { PW_ARGS(3) X0 size_t n; float* p = (float*)bytes(env, a[2], &n); if (p) glClearBufferfv(U(env, a[0]), I(env, a[1]), p); x->drawn = true; return undef(env); }
PW_FN(clearBufferiv) { PW_ARGS(3) size_t n; GLint* p = (GLint*)bytes(env, a[2], &n); if (p) glClearBufferiv(U(env, a[0]), I(env, a[1]), p); return undef(env); }
PW_FN(clearBufferuiv) { PW_ARGS(3) size_t n; GLuint* p = (GLuint*)bytes(env, a[2], &n); if (p) glClearBufferuiv(U(env, a[0]), I(env, a[1]), p); return undef(env); }
PW_FN(clearBufferfi) { PW_ARGS(4) glClearBufferfi(U(env, a[0]), I(env, a[1]), F(env, a[2]), I(env, a[3])); return undef(env); }
PW_FN(vertexAttribPointer) { PW_ARGS(6) glVertexAttribPointer(U(env, a[0]), I(env, a[1]), U(env, a[2]), BB(env, a[3]), I(env, a[4]), OFF(env, a[5])); return undef(env); }
PW_FN(vertexAttribIPointer) { PW_ARGS(5) glVertexAttribIPointer(U(env, a[0]), I(env, a[1]), U(env, a[2]), I(env, a[3]), OFF(env, a[4])); return undef(env); }
PW_FN(blitFramebuffer) { PW_ARGS(10) X0 GLint v[8]; for (int k = 0; k < 8; k++) v[k] = I(env, a[k]); GLbitfield mask = U(env, a[8]); GLenum filt = U(env, a[9]);
  while (glGetError() != GL_NO_ERROR) {}
  glBlitFramebuffer(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], mask, filt);
  // depth / stencil that can't be copied (formats that differ): the colour still goes
  if ((mask & ~GL_COLOR_BUFFER_BIT) && glGetError() == GL_INVALID_OPERATION && (mask & GL_COLOR_BUFFER_BIT)) glBlitFramebuffer(v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], GL_COLOR_BUFFER_BIT, filt); x->drawn = true; return undef(env); }
PW_FN(copyTexSubImage2D) { PW_ARGS(8) glCopyTexSubImage2D(U(env, a[0]), I(env, a[1]), I(env, a[2]), I(env, a[3]), I(env, a[4]), I(env, a[5]), I(env, a[6]), I(env, a[7])); return undef(env); }
PW_FN(copyTexImage2D) { PW_ARGS(8) glCopyTexImage2D(U(env, a[0]), I(env, a[1]), U(env, a[2]), I(env, a[3]), I(env, a[4]), I(env, a[5]), I(env, a[6]), 0); return undef(env); }
PW_FN(getQueryParameter) { PW_ARGS(2) GLuint v = 0; glGetQueryObjectuiv(U(env, a[0]), U(env, a[1]), &v); return num(env, v); }
PW_FN(finish) { glFinish(); return undef(env); }
PW_FN(flush) { glFlush(); return undef(env); }
PW_FN(getActiveUniformBlockParameter) { PW_ARGS(3) GLint v = 0; glGetActiveUniformBlockiv(U(env, a[0]), U(env, a[1]), U(env, a[2]), &v); return inum(env, v); }
PW_FN(getActiveUniforms) { PW_ARGS(3) size_t n; GLuint* idx = (GLuint*)bytes(env, a[1], &n); if (!idx) return null_(env); std::vector<GLint> v(n / 4); glGetActiveUniformsiv(U(env, a[0]), (GLsizei)v.size(), idx, U(env, a[2]), v.data());
  napi_value r; napi_create_array_with_length(env, v.size(), &r); for (size_t i = 0; i < v.size(); i++) napi_set_element(env, r, (uint32_t)i, inum(env, v[i])); return r; }

void bindWebGL(Exports& x) {
#define R(n) x.fn(#n, n);
  R(glCreate) R(glUse) R(glResize) R(glDestroy) R(glDrawn) R(bindFramebuffer) R(drawBuffers) R(readBuffer) R(readPixels)
  R(createShader) R(shaderSource) R(compileShader) R(getShaderParameter) R(getShaderInfoLog) R(createProgram) R(getProgramParameter) R(getProgramInfoLog)
  R(getActiveUniform) R(getActiveAttrib) R(getUniformLocation) R(getAttribLocation) R(bindAttribLocation) R(getUniformBlockIndex)
  R(bufferData) R(bufferSubData) R(getBufferSubData) R(pixelStorei) R(texImage2D) R(texSubImage2D) R(texImage3D) R(texSubImage3D) R(texStorage2D) R(texStorage3D) R(compressedTexImage2D) R(compressedTexSubImage2D)
  R(uniform1fv) R(uniform2fv) R(uniform3fv) R(uniform4fv) R(uniform1iv) R(uniform2iv) R(uniform3iv) R(uniform4iv) R(uniform1uiv) R(uniform2uiv) R(uniform3uiv) R(uniform4uiv)
  R(uniformMatrix2fv) R(uniformMatrix3fv) R(uniformMatrix4fv) R(uniform1f) R(uniform2f) R(uniform3f) R(uniform4f) R(uniform1i) R(uniform2i) R(uniform3i) R(uniform4i) R(uniform1ui) R(uniform2ui) R(uniform3ui) R(uniform4ui)
  R(vertexAttribfv) R(getIntegerv) R(getFloatv) R(getString) R(isEnabled) R(getError)
  R(createBuffer) R(createTexture) R(createFramebuffer) R(createRenderbuffer) R(createVertexArray) R(createQuery) R(createSampler)
  R(deleteBuffer) R(deleteTexture) R(deleteFramebuffer) R(deleteRenderbuffer) R(deleteVertexArray) R(deleteQuery) R(deleteSampler) R(deleteShader) R(deleteProgram)
  R(activeTexture) R(attachShader) R(detachShader) R(linkProgram) R(useProgram) R(validateProgram) R(bindBuffer) R(bindBufferBase) R(bindRenderbuffer) R(bindTexture) R(bindVertexArray) R(bindSampler) R(samplerParameteri) R(samplerParameterf)
  R(blendColor) R(blendEquation) R(blendEquationSeparate) R(blendFunc) R(blendFuncSeparate) R(clear) R(clearColor) R(clearDepth) R(clearStencil) R(colorMask)
  R(cullFace) R(depthFunc) R(depthMask) R(depthRange) R(disable) R(enable) R(disableVertexAttribArray) R(enableVertexAttribArray) R(frontFace) R(generateMipmap)
  R(hint) R(lineWidth) R(polygonOffset) R(sampleCoverage) R(scissor) R(viewport) R(stencilFunc) R(stencilFuncSeparate) R(stencilMask) R(stencilMaskSeparate) R(stencilOp) R(stencilOpSeparate)
  R(texParameteri) R(texParameterf) R(framebufferRenderbuffer) R(framebufferTexture2D) R(framebufferTextureLayer) R(renderbufferStorage) R(renderbufferStorageMultisample) R(uniformBlockBinding)
  R(vertexAttribDivisor) R(beginQuery) R(endQuery) R(copyBufferSubData) R(checkFramebufferStatus) R(drawArrays) R(drawElements) R(drawArraysInstanced) R(drawElementsInstanced) R(drawRangeElements)
  R(clearBufferfv) R(clearBufferiv) R(clearBufferuiv) R(clearBufferfi) R(vertexAttribPointer) R(vertexAttribIPointer) R(blitFramebuffer) R(copyTexSubImage2D) R(copyTexImage2D) R(getQueryParameter) R(finish) R(flush)
  R(getActiveUniformBlockParameter) R(getActiveUniforms)
#undef R
}
}
