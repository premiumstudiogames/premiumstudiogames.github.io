#include "tex.h"
#include "gl.h"
#include "arabic.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <functional>
#include <vector>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

namespace tlr {
std::string dataDir();
namespace {
Mat g_mats[M_COUNT];
// ---------------------------------------------------------------- tileable noise
uint32_t hash3(int x, int y, int s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
float rnd(int x, int y, int s) { return (hash3(x, y, s) & 0xffffff) / 16777215.f; }
float vnoise(float x, float y, int period, int seed) {   // value noise that wraps every `period` cells
  const int xi = (int)std::floor(x), yi = (int)std::floor(y); const float fx = x - xi, fy = y - yi;
  auto w = [&](int a) { return ((a % period) + period) % period; };
  const float a = rnd(w(xi), w(yi), seed), b = rnd(w(xi + 1), w(yi), seed), c = rnd(w(xi), w(yi + 1), seed), d = rnd(w(xi + 1), w(yi + 1), seed);
  const float ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
  return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy; }
float fbm(float u, float v, int base, int oct, int seed) {   // u, v in 0..1 (the whole picture); base: cells across
  float s = 0, amp = .5f, norm = 0; int p = base;
  for (int o = 0; o < oct; o++) { s += vnoise(u * p, v * p, p, seed + o * 17) * amp; norm += amp; amp *= .5f; p *= 2; }
  return s / norm; }
float worley(float u, float v, int cells, int seed) {   // distance to the nearest point (tileable)
  const float x = u * cells, y = v * cells; const int xi = (int)std::floor(x), yi = (int)std::floor(y); float best = 9;
  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { const int cx = xi + i, cy = yi + j, wx = ((cx % cells) + cells) % cells, wy = ((cy % cells) + cells) % cells;
    const float px = cx + rnd(wx, wy, seed), py = cy + rnd(wx, wy, seed + 9); best = std::min(best, std::hypot(px - x, py - y)); }
  return best; }
float sat(float v) { return std::clamp(v, 0.f, 1.f); }
float mixf(float a, float b, float t) { return a + (b - a) * t; }

struct Img {
  int n; std::vector<float> r, g, b, h, rough, metal, ao;
  explicit Img(int s) : n(s), r(s * s), g(s * s), b(s * s), h(s * s, .5f), rough(s * s, .6f), metal(s * s, 0), ao(s * s, 1) {}
  void col(int i, float R, float G, float B) { r[i] = R; g[i] = G; b[i] = B; }
};
// the pictures from the layers: base colour sRGB, ORM, and the normal from the height (Sobel, wrapping)
Mat finish(Img& im, float meters, float bump) {
  const int n = im.n; std::vector<uint8_t> base(n * n * 4), orm(n * n * 4), nrm(n * n * 4);
  auto H = [&](int x, int y) { x = (x + n) % n; y = (y + n) % n; return im.h[y * n + x]; };
  for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const int i = y * n + x;
    auto to8 = [](float v) { return (uint8_t)std::lround(sat(v) * 255); };
    auto srgb = [&](float v) { v = sat(v); return to8(v <= .0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - .055f); };
    base[i * 4] = srgb(im.r[i]); base[i * 4 + 1] = srgb(im.g[i]); base[i * 4 + 2] = srgb(im.b[i]); base[i * 4 + 3] = 255;
    orm[i * 4] = to8(im.ao[i]); orm[i * 4 + 1] = to8(im.rough[i]); orm[i * 4 + 2] = to8(im.metal[i]); orm[i * 4 + 3] = 255;
    const float dx = (H(x + 1, y - 1) + 2 * H(x + 1, y) + H(x + 1, y + 1) - H(x - 1, y - 1) - 2 * H(x - 1, y) - H(x - 1, y + 1)) * bump * n / 256.f;
    const float dy = (H(x - 1, y + 1) + 2 * H(x, y + 1) + H(x + 1, y + 1) - H(x - 1, y - 1) - 2 * H(x, y - 1) - H(x + 1, y - 1)) * bump * n / 256.f;
    { float nx = -dx, ny = -dy, nz = 1; const float l = std::sqrt(nx * nx + ny * ny + nz * nz); nx /= l; ny /= l; nz /= l;
      nrm[i * 4] = to8(nx * .5f + .5f); nrm[i * 4 + 1] = to8(ny * .5f + .5f); nrm[i * 4 + 2] = to8(nz * .5f + .5f); nrm[i * 4 + 3] = 255; } }
  Mat m; m.base = texFromRGBA(base.data(), n, n, true); m.orm = texFromRGBA(orm.data(), n, n, false); m.normal = texFromRGBA(nrm.data(), n, n, false); m.meters = meters; return m; }

void each(Img& im, const std::function<void(int, float, float)>& f) { const int n = im.n; for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) f(y * n + x, (x + .5f) / n, (y + .5f) / n); }
// grout lines: 1 at the joint between tiles (tiles across), 0 inside
float grout(float u, float v, int tiles, float width) { const float fu = std::fmod(u * tiles, 1.f), fv = std::fmod(v * tiles, 1.f);
  const float e = std::min(std::min(fu, 1 - fu), std::min(fv, 1 - fv)); return 1 - sat(e / width); }

void makeAll(int S) {
  // polished marble: cream with grey veins, 2 × 2 tiles of 1.2 m, glossy with smudges and scuffs (the night cleaner never came)
  { Img im(S); each(im, [&](int i, float u, float v) {
      // Carrara-like: a soft grey cloudiness, and a few thin veins that wander (isolines of warped noise), each tile cut from a different part of the block
      const int tx = (int)(u * 2), ty = (int)(v * 2); const float ou = rnd(tx, ty, 13) * 7, ov = rnd(tx, ty, 14) * 7;
      const float wu = fbm(u + ou, v + ov, 2, 4, 15) * .9f, wv = fbm(u + ov, v + ou, 2, 4, 16) * .9f;
      const float n1 = fbm(u + wu * .6f, v + wv * .6f, 3, 5, 11), n2 = fbm(u * 1.7f + wv, v * 1.7f + wu, 4, 5, 12);
      const float vein1 = 1 - sat(std::fabs(n1 - .5f) / .006f), vein2 = 1 - sat(std::fabs(n2 - .47f) / .0035f), cloud = fbm(u + ou, v + ov, 4, 5, 17), fine = fbm(u, v, 32, 3, 5);
      const float t = .86f - cloud * .1f - fine * .03f - vein1 * .30f - vein2 * .18f; const float gr = grout(u, v, 2, .003f);
      im.col(i, mixf(t * .985f, .30f, gr), mixf(t * .975f, .29f, gr), mixf(t * .955f, .28f, gr));
      const float smudge = fbm(u, v, 6, 4, 77), scuff = std::pow(fbm(u * 3, v * .4f, 10, 3, 31), 5.f) * 4;
      im.rough[i] = mixf(sat(.07f + smudge * smudge * .28f + scuff * .2f), .85f, gr); im.h[i] = .5f - gr * .4f + fine * .02f; im.ao[i] = 1 - gr * .35f; });
    g_mats[M_MARBLE] = finish(im, 2.4f, 2.f); }
  { Img im(S); each(im, [&](int i, float u, float v) {   // dark marble (the borders, the fountain)
      const float w = fbm(u, v, 3, 5, 21), vein = std::pow(sat(1 - std::fabs(std::sin((u + v * .6f) * 6.2832f * 3 + w * 10.f)) * 1.1f), 9.f), fine = fbm(u, v, 20, 3, 8);
      const float t = .055f + fine * .03f + vein * .32f; im.col(i, t, t * .98f, t * .95f); im.rough[i] = .07f + fbm(u, v, 8, 3, 3) * .12f; im.h[i] = .5f + fine * .02f; });
    g_mats[M_MARBLE_DARK] = finish(im, 2.f, 1.f); }
  // ceiling: 60 cm acoustic tiles in a white metal T-grid, stained here and there (old leaks)
  { Img im(S); each(im, [&](int i, float u, float v) {
      const float gr = grout(u, v, 2, .012f), pores = worley(u, v, 90, 4), stain = std::pow(sat(fbm(u, v, 4, 4, 41) * 1.6f - .62f), 1.5f);
      const float t = .72f - (pores < .12f ? .08f : 0) - stain * .35f + fbm(u, v, 30, 2, 2) * .05f;
      im.col(i, mixf(t, .85f, gr), mixf(t * .98f, .85f, gr), mixf(t * .93f - stain * .1f, .84f, gr)); im.rough[i] = mixf(.95f, .55f, gr); im.metal[i] = gr * .3f; im.h[i] = .5f + gr * .3f - (pores < .12f ? .15f : 0); });
    g_mats[M_CEIL] = finish(im, 1.2f, 1.5f); }
  // painted plaster walls: off-white, a little uneven, grime near the bottom
  { Img im(S); each(im, [&](int i, float u, float v) { const float n1 = fbm(u, v, 8, 5, 51), grime = fbm(u, v, 3, 4, 52);
      const float t = .66f + n1 * .08f - grime * .08f; im.col(i, t, t * .97f, t * .92f); im.rough[i] = .78f + n1 * .15f; im.h[i] = n1; });
    g_mats[M_PLASTER] = finish(im, 2.f, .6f); }
  { Img im(S); each(im, [&](int i, float u, float v) { const float n1 = fbm(u, v, 6, 6, 61), pore = worley(u, v, 60, 62);
      const float t = .34f + n1 * .16f - (pore < .08f ? .1f : 0); im.col(i, t, t * .99f, t * .96f); im.rough[i] = .88f; im.h[i] = n1 - (pore < .08f ? .3f : 0); });
    g_mats[M_CONCRETE] = finish(im, 2.f, 1.2f); }
  // brushed stainless steel: fine streaks along u
  { Img im(S); each(im, [&](int i, float u, float v) { const float st = fbm(u * .02f, v, 1, 1, 1) * .0f + vnoise(u * 4, v * 512, 512, 71) * .6f + vnoise(u * 2, v * 128, 128, 72) * .4f;
      const float t = .62f + st * .12f; im.col(i, t, t, t * 1.01f); im.metal[i] = 1; im.rough[i] = .28f + st * .14f + fbm(u, v, 4, 3, 73) * .1f; im.h[i] = st * .2f; });
    g_mats[M_STEEL] = finish(im, 1.f, .3f); }
  { Img im(S); each(im, [&](int i, float u, float v) { const float n1 = fbm(u, v, 10, 3, 81); const float t = .78f + n1 * .05f; im.col(i, t, t, t);
      im.metal[i] = 1; im.rough[i] = .22f + n1 * .1f; });
    g_mats[M_ALU] = finish(im, 1.f, .2f); }
  // wood: planks with grain (benches, counters, kiosk)
  { Img im(S); each(im, [&](int i, float u, float v) { const int plank = (int)(v * 6); const float off = rnd(plank, 0, 91) * 3, fv = std::fmod(v * 6, 1.f), gr = (fv < .015f || fv > .985f) ? 1.f : 0.f;
      const float ring = std::sin((u * 18 + off + fbm(u, v, 4, 4, 92 + plank) * 3) * 6.2832f) * .5f + .5f, t = .30f + ring * .08f + rnd(plank, 1, 93) * .06f;
      im.col(i, t * 1.25f, t * .82f, t * .52f); im.rough[i] = .55f + ring * .1f + gr * .3f; im.h[i] = ring * .2f - gr * .5f; im.ao[i] = 1 - gr * .4f; });
    g_mats[M_WOOD] = finish(im, 1.2f, .8f); }
  // a roller shutter: steel slats 8 cm high, dents and rust streaks
  { Img im(S); each(im, [&](int i, float u, float v) { const float s = std::fmod(v * 12.5f, 1.f), prof = std::sin(s * 3.14159f), rust = std::pow(sat(fbm(u * .3f, v, 6, 4, 101) * 1.7f - .75f), 1.3f);
      const float t = .42f + prof * .12f; im.col(i, mixf(t, .32f, rust), mixf(t, .18f, rust), mixf(t * 1.02f, .1f, rust)); im.metal[i] = 1 - rust; im.rough[i] = .45f + rust * .5f; im.h[i] = prof; im.ao[i] = .65f + prof * .35f; });
    g_mats[M_SHUTTER] = finish(im, 1.f, 2.5f); }
  // shop floor: 30 cm ceramic tiles, glossy
  { Img im(S); each(im, [&](int i, float u, float v) { const float gr = grout(u, v, 4, .01f), n1 = fbm(u, v, 16, 3, 111); const int tx = (int)(u * 4), ty = (int)(v * 4);
      const float t = .55f + rnd(tx, ty, 112) * .08f + n1 * .04f; im.col(i, mixf(t, .22f, gr), mixf(t * .97f, .21f, gr), mixf(t * .93f, .2f, gr));
      im.rough[i] = mixf(.12f + n1 * .15f, .9f, gr); im.h[i] = .5f - gr * .5f; im.ao[i] = 1 - gr * .3f; });
    g_mats[M_TILE_SHOP] = finish(im, 1.2f, 2.f); }
  { Img im(S); each(im, [&](int i, float u, float v) { const float n1 = vnoise(u * 256, v * 256, 256, 121) * .5f + fbm(u, v, 8, 3, 122) * .5f; const float t = .10f + n1 * .05f;
      im.col(i, t * 1.4f, t * .9f, t * .8f); im.rough[i] = .98f; im.h[i] = n1; });
    g_mats[M_CARPET] = finish(im, 1.f, .8f); }
  { Img im(S); each(im, [&](int i, float u, float v) { const float n1 = fbm(u, v, 20, 3, 131); im.col(i, .03f, .03f, .032f); im.rough[i] = .62f + n1 * .2f; im.h[i] = n1 * .2f; });
    g_mats[M_RUBBER] = finish(im, .5f, .3f); }
  // an escalator step: aluminium with deep grooves, yellow edge
  { Img im(S); each(im, [&](int i, float u, float v) { const float gv = std::fmod(v * 40, 1.f), groove = gv < .35f ? 1.f : 0.f, edge = u > .92f ? 1.f : 0.f;
      const float t = .55f - groove * .3f; im.col(i, mixf(t, .85f, edge), mixf(t, .65f, edge), mixf(t, .05f, edge)); im.metal[i] = 1 - edge; im.rough[i] = .35f + groove * .3f + edge * .3f; im.h[i] = 1 - groove; im.ao[i] = 1 - groove * .5f; });
    g_mats[M_STEP] = finish(im, .42f, 3.f); }
  { Img im(S); each(im, [&](int i, float u, float v) { const float wv = (std::sin(u * S * .9f) * std::sin(v * S * .9f)) * .5f + .5f, n1 = fbm(u, v, 8, 3, 141); const float t = .2f + n1 * .08f;
      im.col(i, t, t, t * 1.05f); im.rough[i] = .9f; im.h[i] = wv * .5f; });
    g_mats[M_FABRIC] = finish(im, .5f, .5f); }
  { Img im(S); each(im, [&](int i, float u, float v) { const float n1 = fbm(u, v, 12, 4, 151), c = worley(u, v, 40, 152); const float t = .12f + n1 * .07f - (c < .1f ? .04f : 0);
      im.col(i, t * 1.2f, t * .95f, t * .7f); im.rough[i] = .95f; im.h[i] = n1 + (c < .15f ? .3f : 0); });
    g_mats[M_SOIL] = finish(im, 1.f, 1.5f); }
  { Img im(S); each(im, [&](int i, float u, float v) { const float n1 = fbm(u, v, 30, 3, 161); const float t = .80f + n1 * .08f; im.col(i, t, t * .97f, t * .9f); im.rough[i] = .9f; im.h[i] = n1 * .3f; });
    g_mats[M_PAPER] = finish(im, .3f, .3f); }
}

// ---------------------------------------------------------------- text for signs (stb_truetype)
struct Font { std::vector<unsigned char> data; stbtt_fontinfo info; bool ok = false; };
Font& font(int which) {
  static Font f[2]; static bool loaded[2] = {false, false};
  if (!loaded[which]) { loaded[which] = true; const std::string p = dataDir() + (which == 0 ? "/fonts/Lalezar-latin.ttf" : "/fonts/Lalezar-ar.ttf");
    std::ifstream in(p, std::ios::binary); f[which].data.assign(std::istreambuf_iterator<char>(in), {});
    if (!f[which].data.empty() && stbtt_InitFont(&f[which].info, f[which].data.data(), stbtt_GetFontOffsetForIndex(f[which].data.data(), 0))) f[which].ok = true; }
  return f[which]; }
std::u32string u32(const std::string& s) { std::u32string o; for (size_t i = 0; i < s.size();) { unsigned char c = s[i]; char32_t cp; int n;
    if (c < 0x80) { cp = c; n = 1; } else if ((c >> 5) == 6) { cp = c & 31; n = 2; } else if ((c >> 4) == 14) { cp = c & 15; n = 3; } else { cp = c & 7; n = 4; }
    for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | (s[i + k] & 63); o += cp; i += n; } return o; }
}  // namespace

unsigned texFromRGBA(const uint8_t* px, int w, int h, bool srgb, bool mips) {
  unsigned t = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
  glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  if (mips) { glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameterf(GL_TEXTURE_2D, 0x84FE /* MAX_ANISOTROPY */, 8.f); }
  else glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  return t; }
unsigned texSolid(uint32_t c) { const uint8_t px[4] = {(uint8_t)(c >> 24), (uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c}; return texFromRGBA(px, 1, 1, true, false); }
void texInit(int size) { makeAll(size); }
const Mat& mat(int id) { return g_mats[std::clamp(id, 0, M_COUNT - 1)]; }

// a joined Arabic letter form the sign's fonts lack: its plain letter instead (never a box)
static char32_t baseForm(char32_t c) { static const std::pair<char32_t, char32_t> T[] = {{0xFE80,0x621},{0xFE81,0x622},{0xFE82,0x622},{0xFE83,0x623},{0xFE84,0x623},{0xFE85,0x624},{0xFE86,0x624},{0xFE87,0x625},{0xFE88,0x625},{0xFE89,0x626},{0xFE8A,0x626},{0xFE8B,0x626},{0xFE8C,0x626},{0xFE8D,0x627},{0xFE8E,0x627},{0xFE8F,0x628},{0xFE90,0x628},{0xFE91,0x628},{0xFE92,0x628},{0xFE93,0x629},{0xFE94,0x629},{0xFE95,0x62A},{0xFE96,0x62A},{0xFE97,0x62A},{0xFE98,0x62A},{0xFE99,0x62B},{0xFE9A,0x62B},{0xFE9B,0x62B},{0xFE9C,0x62B},{0xFE9D,0x62C},{0xFE9E,0x62C},{0xFE9F,0x62C},{0xFEA0,0x62C},{0xFEA1,0x62D},{0xFEA2,0x62D},{0xFEA3,0x62D},{0xFEA4,0x62D},{0xFEA5,0x62E},{0xFEA6,0x62E},{0xFEA7,0x62E},{0xFEA8,0x62E},{0xFEA9,0x62F},{0xFEAA,0x62F},{0xFEAB,0x630},{0xFEAC,0x630},{0xFEAD,0x631},{0xFEAE,0x631},{0xFEAF,0x632},{0xFEB0,0x632},{0xFEB1,0x633},{0xFEB2,0x633},{0xFEB3,0x633},{0xFEB4,0x633},{0xFEB5,0x634},{0xFEB6,0x634},{0xFEB7,0x634},{0xFEB8,0x634},{0xFEB9,0x635},{0xFEBA,0x635},{0xFEBB,0x635},{0xFEBC,0x635},{0xFEBD,0x636},{0xFEBE,0x636},{0xFEBF,0x636},{0xFEC0,0x636},{0xFEC1,0x637},{0xFEC2,0x637},{0xFEC3,0x637},{0xFEC4,0x637},{0xFEC5,0x638},{0xFEC6,0x638},{0xFEC7,0x638},{0xFEC8,0x638},{0xFEC9,0x639},{0xFECA,0x639},{0xFECB,0x639},{0xFECC,0x639},{0xFECD,0x63A},{0xFECE,0x63A},{0xFECF,0x63A},{0xFED0,0x63A},{0xFED1,0x641},{0xFED2,0x641},{0xFED3,0x641},{0xFED4,0x641},{0xFED5,0x642},{0xFED6,0x642},{0xFED7,0x642},{0xFED8,0x642},{0xFED9,0x643},{0xFEDA,0x643},{0xFEDB,0x643},{0xFEDC,0x643},{0xFEDD,0x644},{0xFEDE,0x644},{0xFEDF,0x644},{0xFEE0,0x644},{0xFEE1,0x645},{0xFEE2,0x645},{0xFEE3,0x645},{0xFEE4,0x645},{0xFEE5,0x646},{0xFEE6,0x646},{0xFEE7,0x646},{0xFEE8,0x646},{0xFEE9,0x647},{0xFEEA,0x647},{0xFEEB,0x647},{0xFEEC,0x647},{0xFEED,0x648},{0xFEEE,0x648},{0xFEEF,0x649},{0xFEF0,0x649},{0xFEF1,0x64A},{0xFEF2,0x64A},{0xFEF3,0x64A},{0xFEF4,0x64A}};
  for (auto& q : T) if (q.first == c) return q.second; return c; }
unsigned texSign(const std::string& text, uint32_t col, uint32_t bg, int W, int H) {
  std::vector<float> a(W * H, 0.f);   // the letters' coverage
  std::u32string vis0 = u32(pge::visualText(text)), vis; for (char32_t c : vis0) if (!((c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069) || c == 0xFEFF || c == 0x061C)) vis += c;   // direction marks are not letters (they drew as boxes)
  for (char32_t& c : vis) { if (c < 0xFE70 || c > 0xFEFC) continue; Font& A = font(0); Font& B = font(1); const bool has = (A.ok && stbtt_FindGlyphIndex(&A.info, c)) || (B.ok && stbtt_FindGlyphIndex(&B.info, c)); if (!has) c = baseForm(c); }
  bool ar = false; for (char32_t c : vis) if (c >= 0x600) ar = true;
  Font& F = font(ar ? 1 : 0); Font& F2 = font(ar ? 0 : 1);
  if (F.ok) {
    const float px = H * .62f; const float sc = stbtt_ScaleForPixelHeight(&F.info, px);
    // measure, then fit inside the board
    auto adv = [&](char32_t c, Font*& fu) { fu = stbtt_FindGlyphIndex(&F.info, c) ? &F : &F2; int a0, l; stbtt_GetCodepointHMetrics(&fu->info, c, &a0, &l); return a0 * stbtt_ScaleForPixelHeight(&fu->info, px); };
    float tw = 0; for (char32_t c : vis) { if (c == ' ') { tw += H * .22f; continue; } Font* fu; tw += adv(c, fu) + H * .03f; }
    const float fit = std::min(1.f, W * .9f / std::max(tw, 1.f)); const float px2 = px * fit; float x = (W - tw * fit) * .5f;
    int asc, desc, gap; stbtt_GetFontVMetrics(&F.info, &asc, &desc, &gap); const float base = H * .5f + (asc + desc) * .5f * sc * fit;
    for (char32_t c : vis) { if (c == ' ') { x += H * .22f * fit; continue; } Font* fu = stbtt_FindGlyphIndex(&F.info, c) ? &F : &F2; if (!fu->ok) continue; const float s2 = stbtt_ScaleForPixelHeight(&fu->info, px2);
      int gw, gh, xo, yo; unsigned char* bm = stbtt_GetCodepointBitmap(&fu->info, s2, s2, c, &gw, &gh, &xo, &yo);
      if (bm) { for (int yy = 0; yy < gh; yy++) for (int xx = 0; xx < gw; xx++) { const int X = (int)x + xo + xx, Y = (int)base + yo + yy; if (X >= 0 && X < W && Y >= 0 && Y < H) a[Y * W + X] = std::max(a[Y * W + X], bm[yy * gw + xx] / 255.f); }
        stbtt_FreeBitmap(bm, nullptr); }
      int a0, l; stbtt_GetCodepointHMetrics(&fu->info, c, &a0, &l); x += a0 * s2 + (c == ' ' ? 0 : H * .03f * fit); } }
  // a soft glow round the letters (the tubes behind the plastic), then colour on the board
  std::vector<float> glow(a); for (int pass = 0; pass < 3; pass++) { std::vector<float> t(glow); for (int y = 1; y < H - 1; y++) for (int x = 1; x < W - 1; x++) { float s = 0; for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) s += t[(y + j) * W + x + i]; glow[y * W + x] = s / 9; } }
  std::vector<uint8_t> px(W * H * 4);
  const float cr = (col >> 16 & 255) / 255.f, cg = (col >> 8 & 255) / 255.f, cb = (col & 255) / 255.f, br = (bg >> 16 & 255) / 255.f, bgc = (bg >> 8 & 255) / 255.f, bb = (bg & 255) / 255.f;
  for (int i = 0; i < W * H; i++) { const float k = sat(a[i] + glow[i] * .5f); px[i * 4] = (uint8_t)(255 * sat(br + (cr - br) * k)); px[i * 4 + 1] = (uint8_t)(255 * sat(bgc + (cg - bgc) * k)); px[i * 4 + 2] = (uint8_t)(255 * sat(bb + (cb - bb) * k)); px[i * 4 + 3] = 255; }
  return texFromRGBA(px.data(), W, H, true); }

unsigned texProducts(int kind, uint32_t seed) {   // 512 × 256: rows of packs / book spines / folded clothes, with shelf lips
  const int W = 512, H = 256; std::vector<uint8_t> px(W * H * 4); static const uint32_t PROD[10] = {0xb9442f, 0x2f62b2, 0xe2bd45, 0x3b8f5c, 0xefefe8, 0x2a2a2e, 0xc7779f, 0x8a6b4a, 0x78a9c9, 0xd98a3a};
  auto put = [&](int x, int y, uint32_t c, float k) { if (x < 0 || y < 0 || x >= W || y >= H) return; uint8_t* p = &px[(y * W + x) * 4]; p[0] = (uint8_t)std::min(255.f, (c >> 16 & 255) * k); p[1] = (uint8_t)std::min(255.f, (c >> 8 & 255) * k); p[2] = (uint8_t)std::min(255.f, (c & 255) * k); p[3] = 255; };
  for (int i = 0; i < W * H; i++) { px[i * 4] = 34; px[i * 4 + 1] = 32; px[i * 4 + 2] = 30; px[i * 4 + 3] = 255; }
  const int rows = kind == 0 ? 6 : 5; uint32_t s = seed * 2654435761u + 1;
  auto r = [&]() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xffff) / 65535.f; };
  for (int row = 0; row < rows; row++) { const int y0 = row * H / rows, y1 = (row + 1) * H / rows - 6; int x = 4;
    while (x < W - 4) { const int w = kind == 0 ? 6 + (int)(r() * 10) : kind == 1 ? 18 + (int)(r() * 26) : 30 + (int)(r() * 20); const int hh = (int)((y1 - y0) * (kind == 0 ? .6f + r() * .38f : kind == 1 ? .5f + r() * .45f : .35f + r() * .2f));
      const uint32_t c = PROD[(int)(r() * 10) % 10]; const bool gapHere = r() < .07f;
      if (!gapHere) for (int yy = y1 - hh; yy < y1; yy++) for (int xx = x; xx < std::min(W - 4, x + w - 1); xx++) { float k = .55f + .45f * (1 - (float)(xx - x) / w) ;
          if (kind == 1 && (yy - (y1 - hh)) < hh / 4) k *= 1.25f; if (kind == 0 && (yy % 9) == 0) k *= .7f; put(xx, yy, c, k); }
      x += w + (gapHere ? 6 : 1); }
    for (int yy = y1; yy < y1 + 6; yy++) for (int xx = 0; xx < W; xx++) put(xx, yy, 0x8f8a80, yy == y1 ? 1.2f : .8f); }
  return texFromRGBA(px.data(), W, H, true); }
}  // namespace tlr
