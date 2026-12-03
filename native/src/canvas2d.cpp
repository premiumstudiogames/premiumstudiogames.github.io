// HTML5 canvas 2D for game scripts (document.createElement('canvas').getContext('2d'), new Image()): drawing done by
// canvas_ity (paths, arcs, gradients, patterns, shadows, transforms, clipping, text, images), wrapped so the same code a
// web game uses runs here. A canvas can be shown in the UI (image 'canvas:ID') and used as a texture by gfx (3D meshes).
// Text: fonts by CSS family and weight (registered by the game), each letter from the first font that has it, Arabic joined
// and in right-to-left order.
#define CANVAS_ITY_IMPLEMENTATION
#include "canvas_ity.hpp"
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#include "canvas2d.h"
#include "arabic.h"
#include "gl.h"
#include "log.h"
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <unordered_map>
#include <map>
#include <memory>
#include <fstream>
#include <filesystem>
#include <cmath>
#include <cstring>
#include <algorithm>

namespace pge {
struct Cv {
  int w = 1, h = 1; std::unique_ptr<canvas_ity::canvas> c; bool smooth = true;
  unsigned tex = 0; bool dirty = true; bool nearest = false; bool repeat = false; int texW = 0, texH = 0;
  std::vector<uint8_t> px; bool pxValid = false;   // a copy of the pixels (textures, drawing it into another canvas)
};
struct FontFile { std::string bytes; stbtt_fontinfo info; bool ok = false; };
struct Canvas2D {
  std::unordered_map<int, Cv> cv; int next = 1;
  std::map<std::string, std::shared_ptr<FontFile>> files;                   // path -> font
  std::map<std::string, std::vector<std::pair<int, std::string>>> families;  // family (lower case) -> (weight, path)
  std::vector<std::string> fallback;   // font files for letters no asked-for family has (the engine's: Roboto, Noto Sans Arabic)
};
static Canvas2D& G() { static Canvas2D g; return g; }
static Cv* get(int id) { auto it = G().cv.find(id); return it == G().cv.end() ? nullptr : &it->second; }

int canvasNew(int w, int h) { Canvas2D& g = G(); int id = g.next++; Cv& v = g.cv[id]; v.w = std::clamp(w, 1, 8192); v.h = std::clamp(h, 1, 8192); v.c = std::make_unique<canvas_ity::canvas>(v.w, v.h); return id; }
void canvasFree(int id) { auto it = G().cv.find(id); if (it == G().cv.end()) return; if (it->second.tex && glDeleteTextures) glDeleteTextures(1, &it->second.tex); G().cv.erase(it); }
void canvasClearAll() { for (auto& [id, v] : G().cv) if (v.tex && glDeleteTextures) glDeleteTextures(1, &v.tex); G().cv.clear(); }
static void touch(Cv& v) { v.dirty = true; v.pxValid = false; }
const std::vector<uint8_t>& canvasPixels(int id, int* w, int* h) {
  static std::vector<uint8_t> none; Cv* v = get(id); if (!v) { if (w) *w = 0; if (h) *h = 0; return none; }
  if (!v->pxValid) { v->px.resize((size_t)v->w * v->h * 4); v->c->get_image_data(v->px.data(), v->w, v->h, v->w * 4, 0, 0); v->pxValid = true; }
  if (w) *w = v->w; if (h) *h = v->h; return v->px;
}
unsigned canvasTexture(int id) {
  Cv* v = get(id); if (!v || !glGenTextures) return 0;
  if (!v->tex) { glGenTextures(1, &v->tex); v->dirty = true; }
  if (v->dirty) { int w, h; const auto& p = canvasPixels(id, &w, &h); glBindTexture(GL_TEXTURE_2D, v->tex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
    bool mip = !v->nearest; if (mip) glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, v->nearest ? GL_NEAREST : GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, v->nearest ? GL_NEAREST : GL_LINEAR);
    GLint wr = v->repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE; glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wr); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wr);
    glBindTexture(GL_TEXTURE_2D, 0); v->dirty = false; v->texW = w; v->texH = h; }
  return v->tex;
}
void canvasTextureMode(int id, bool nearest, bool repeat) { if (Cv* v = get(id)) { if (v->nearest != nearest || v->repeat != repeat) { v->nearest = nearest; v->repeat = repeat; v->dirty = true; } } }
glm::ivec2 canvasSize(int id) { Cv* v = get(id); return v ? glm::ivec2(v->w, v->h) : glm::ivec2(0); }
bool canvasDirtySince(int id) { Cv* v = get(id); return v && v->dirty; }

static std::shared_ptr<FontFile> fontFile(const std::string& path) {
  auto& F = G().files; auto it = F.find(path); if (it != F.end()) return it->second;
  auto f = std::make_shared<FontFile>(); std::ifstream in(std::filesystem::u8path(path), std::ios::binary);
  if (in) { f->bytes.assign((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); f->ok = stbtt_InitFont(&f->info, (const unsigned char*)f->bytes.data(), stbtt_GetFontOffsetForIndex((const unsigned char*)f->bytes.data(), 0)) != 0; }
  if (!f->ok) logMsg("warning: canvas: can't read the font " + path);
  return F[path] = f;
}
void canvasAddFont(const std::string& family, int weight, const std::string& path) {
  std::string k = family; for (char& ch : k) ch = (char)std::tolower((unsigned char)ch); G().families[k].push_back({weight, path}); fontFile(path);
}
void canvasDefaultFont(const std::string& path) { auto& f = G().fallback; if (std::find(f.begin(), f.end(), path) == f.end()) { f.push_back(path); fontFile(path); } }
// the fonts for a CSS family list at a weight: each family's nearest weight, then the fallback
static std::vector<std::shared_ptr<FontFile>> fontsFor(const std::string& families, int weight) {
  std::vector<std::shared_ptr<FontFile>> out; size_t i = 0;
  while (i < families.size()) { size_t j = families.find(',', i); if (j == std::string::npos) j = families.size(); std::string f = families.substr(i, j - i); i = j + 1;
    while (!f.empty() && (f[0] == ' ' || f[0] == '\'' || f[0] == '"')) f.erase(0, 1); while (!f.empty() && (f.back() == ' ' || f.back() == '\'' || f.back() == '"')) f.pop_back();
    for (char& ch : f) ch = (char)std::tolower((unsigned char)ch);
    auto it = G().families.find(f); if (it == G().families.end() || it->second.empty()) continue;
    const std::pair<int, std::string>* best = nullptr; for (auto& p : it->second) if (!best || std::abs(p.first - weight) < std::abs(best->first - weight)) best = &p;
    auto ff = fontFile(best->second); if (ff->ok) out.push_back(ff); }
  for (auto& [k, list] : G().families) for (auto& p : list) { (void)k; auto ff = fontFile(p.second); if (ff->ok && std::find(out.begin(), out.end(), ff) == out.end() && families.empty()) out.push_back(ff); }
  for (auto& p : G().fallback) { auto ff = fontFile(p); if (ff->ok && std::find(out.begin(), out.end(), ff) == out.end()) out.push_back(ff); }
  return out;
}
struct Run { std::shared_ptr<FontFile> f; std::string s; float w = 0; };
// the text (already in drawing order) cut where the font that has its letters changes
static std::vector<Run> runsOf(canvas_ity::canvas& c, const std::string& visual, const std::vector<std::shared_ptr<FontFile>>& fonts, float size) {
  std::vector<Run> runs; if (fonts.empty()) return runs; std::u32string u = toU32(visual);
  for (char32_t ch : u) { std::shared_ptr<FontFile> pick = fonts[0]; if (ch > 32) for (auto& f : fonts) if (stbtt_FindGlyphIndex(&f->info, (int)ch)) { pick = f; break; }
    std::u32string one(1, ch); std::string s = toUtf8(one); if (runs.empty() || runs.back().f != pick) runs.push_back({pick, s}); else runs.back().s += s; }
  for (auto& r : runs) { c.set_font((const unsigned char*)r.f->bytes.data(), (int)r.f->bytes.size(), size); r.w = c.measure_text(r.s.c_str()); }
  return runs;
}

// ---- the script side
static int I(JSContext* c, JSValueConst v) { int32_t r = 0; JS_ToInt32(c, &r, v); return r; }
static float F(JSContext* c, JSValueConst v) { double r = 0; JS_ToFloat64(c, &r, v); return (float)r; }
static std::string Str(JSContext* c, JSValueConst v) { size_t n = 0; const char* s = JS_ToCStringLen(c, &n, v); if (!s) return {}; std::string r(s, n); JS_FreeCString(c, s); return r; }
static uint8_t* bytesOf(JSContext* c, JSValueConst v, size_t* len) {
  size_t off = 0, l = 0, bpe = 0; JSValue buf = JS_GetTypedArrayBuffer(c, v, &off, &l, &bpe); if (JS_IsException(buf)) { JS_FreeValue(c, JS_GetException(c)); size_t sz = 0; uint8_t* p = JS_GetArrayBuffer(c, &sz, v); if (len) *len = sz; return p; }
  size_t sz = 0; uint8_t* p = JS_GetArrayBuffer(c, &sz, buf); JS_FreeValue(c, buf); if (len) *len = l; return p ? p + off : nullptr;
}
typedef std::string (*AssetPathFn)(JSContext*, const std::string&);
static AssetPathFn g_asset = nullptr;

#define CV(id) Cv* v = get(I(c, a[id])); if (!v) return JS_UNDEFINED; canvas_ity::canvas& K = *v->c;
#define DEF(name, argc, ...) JS_SetPropertyStr(c, n, name, JS_NewCFunction(c, +[](JSContext* c, JSValueConst, int argn, JSValueConst* a) -> JSValue { (void)a; (void)argn; __VA_ARGS__ }, name, argc))

void canvasBind(JSContext* c, JSValue n, std::string (*asset)(JSContext*, const std::string&)) {
  g_asset = asset;
  DEF("cvNew", 2, return JS_NewInt32(c, canvasNew(I(c, a[0]), I(c, a[1]))););
  DEF("cvFree", 1, canvasFree(I(c, a[0])); return JS_UNDEFINED;);
  // a new size clears it (like a browser)
  DEF("cvResize", 3, { Cv* v = get(I(c, a[0])); if (!v) return JS_UNDEFINED; v->w = std::clamp(I(c, a[1]), 1, 8192); v->h = std::clamp(I(c, a[2]), 1, 8192); v->c = std::make_unique<canvas_ity::canvas>(v->w, v->h); touch(*v); return JS_UNDEFINED; });
  // image files (png, jpg ...) into a new canvas: [id, w, h] or null
  DEF("cvLoad", 1, { std::string p = Str(c, a[0]); if (p.empty() || p.find("..") != std::string::npos) return JS_NULL; std::string full = g_asset ? g_asset(c, p) : p;
    int w, h, ch; unsigned char* px = stbi_load(full.c_str(), &w, &h, &ch, 4); if (!px) return JS_NULL; int id = canvasNew(w, h); Cv& v = *get(id);
    v.c->put_image_data(px, w, h, w * 4, 0, 0); stbi_image_free(px); touch(v); JSValue r = JS_NewArray(c);
    JS_SetPropertyUint32(c, r, 0, JS_NewInt32(c, id)); JS_SetPropertyUint32(c, r, 1, JS_NewInt32(c, w)); JS_SetPropertyUint32(c, r, 2, JS_NewInt32(c, h)); return r; });
  DEF("cvFont", 3, canvasAddFont(Str(c, a[0]), I(c, a[1]), g_asset ? g_asset(c, Str(c, a[2])) : Str(c, a[2])); return JS_UNDEFINED;);
  DEF("cvXform", 8, { CV(0) float m[6]; for (int i = 0; i < 6; i++) m[i] = F(c, a[1 + i]); if (I(c, a[7])) K.set_transform(m[0], m[1], m[2], m[3], m[4], m[5]); else K.transform(m[0], m[1], m[2], m[3], m[4], m[5]); return JS_UNDEFINED; });
  DEF("cvSave", 1, { CV(0) K.save(); return JS_UNDEFINED; });
  DEF("cvRestore", 1, { CV(0) K.restore(); return JS_UNDEFINED; });
  // state: alpha, composite, line width / cap / join / miter, shadow (r g b a, blur, ox, oy), dash, smoothing
  DEF("cvState", 16, { CV(0) K.set_global_alpha(F(c, a[1])); K.global_composite_operation = (canvas_ity::composite_operation)I(c, a[2]);
    K.set_line_width(F(c, a[3])); K.line_cap = (canvas_ity::cap_style)I(c, a[4]); K.line_join = (canvas_ity::join_style)I(c, a[5]); K.set_miter_limit(F(c, a[6]));
    K.set_shadow_color(F(c, a[7]), F(c, a[8]), F(c, a[9]), F(c, a[10])); K.set_shadow_blur(F(c, a[11])); K.shadow_offset_x = F(c, a[12]); K.shadow_offset_y = F(c, a[13]);
    K.line_dash_offset = F(c, a[14]); v->smooth = I(c, a[15]) != 0; return JS_UNDEFINED; });
  DEF("cvDash", 2, { CV(0) size_t l = 0; float* d = (float*)bytesOf(c, a[1], &l); K.set_line_dash(d, d ? (int)(l / 4) : 0); return JS_UNDEFINED; });
  // brush (0 fill, 1 stroke): colour r g b a | linear x0 y0 x1 y1 stops | radial x0 y0 r0 x1 y1 r1 stops | pattern canvas repeat
  DEF("cvColor", 6, { CV(0) K.set_color((canvas_ity::brush_type)I(c, a[1]), F(c, a[2]), F(c, a[3]), F(c, a[4]), F(c, a[5])); return JS_UNDEFINED; });
  DEF("cvGrad", 10, { CV(0) auto t = (canvas_ity::brush_type)I(c, a[1]);
    if (I(c, a[2]) == 0) K.set_linear_gradient(t, F(c, a[3]), F(c, a[4]), F(c, a[5]), F(c, a[6]));
    else K.set_radial_gradient(t, F(c, a[3]), F(c, a[4]), F(c, a[5]), F(c, a[6]), F(c, a[7]), F(c, a[8]));
    size_t l = 0; float* s = (float*)bytesOf(c, a[9], &l); for (size_t i = 0; s && (i + 5) * 4 <= l; i += 5) K.add_color_stop(t, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4]); return JS_UNDEFINED; });
  DEF("cvPattern", 4, { CV(0) int w, h; const auto& p = canvasPixels(I(c, a[2]), &w, &h); if (!w) return JS_UNDEFINED;
    std::vector<uint8_t> copy = p; K.set_pattern((canvas_ity::brush_type)I(c, a[1]), copy.data(), w, h, w * 4, (canvas_ity::repetition_style)I(c, a[3])); return JS_UNDEFINED; });
  // a path: a Float32Array of commands (0 begin, 1 move x y, 2 line x y, 3 quad cx cy x y, 4 bezier c1x c1y c2x c2y x y, 5 arc x y r a0 a1 ccw,
  // 6 rect x y w h, 7 close, 8 arcTo x1 y1 x2 y2 r, 9 ellipse x y rx ry rot a0 a1 ccw)
  DEF("cvPath", 2, { CV(0) size_t l = 0; float* p = (float*)bytesOf(c, a[1], &l); size_t N = l / 4, i = 0;
    while (p && i < N) { int op = (int)p[i++];
      switch (op) {
        case 0: K.begin_path(); break;
        case 1: K.move_to(p[i], p[i + 1]); i += 2; break;
        case 2: K.line_to(p[i], p[i + 1]); i += 2; break;
        case 3: K.quadratic_curve_to(p[i], p[i + 1], p[i + 2], p[i + 3]); i += 4; break;
        case 4: K.bezier_curve_to(p[i], p[i + 1], p[i + 2], p[i + 3], p[i + 4], p[i + 5]); i += 6; break;
        case 5: K.arc(p[i], p[i + 1], std::max(0.f, p[i + 2]), p[i + 3], p[i + 4], p[i + 5] != 0); i += 6; break;
        case 6: K.rectangle(p[i], p[i + 1], p[i + 2], p[i + 3]); i += 4; break;
        case 7: K.close_path(); break;
        case 8: K.arc_to(p[i], p[i + 1], p[i + 2], p[i + 3], std::max(0.f, p[i + 4])); i += 5; break;
        case 9: { float x = p[i], y = p[i + 1], rx = std::max(0.f, p[i + 2]), ry = std::max(0.f, p[i + 3]), rot = p[i + 4], a0 = p[i + 5], a1 = p[i + 6]; bool ccw = p[i + 7] != 0; i += 8;
          // like arc(): the sweep, then points round it (the same as a browser to well under a pixel)
          const float TAU = 6.28318530718f; float sweep = a1 - a0;
          if (!ccw) { if (sweep >= TAU) sweep = TAU; else { sweep = std::fmod(sweep, TAU); if (sweep < 0) sweep += TAU; } }
          else { if (-sweep >= TAU) sweep = -TAU; else { sweep = std::fmod(sweep, TAU); if (sweep > 0) sweep -= TAU; } }
          int segs = std::max(8, (int)std::ceil(std::abs(sweep) / TAU * 96)); float cr = std::cos(rot), sr = std::sin(rot);
          for (int k = 0; k <= segs; k++) { float t = a0 + sweep * k / segs, ex = rx * std::cos(t), ey = ry * std::sin(t); float px = x + ex * cr - ey * sr, py = y + ex * sr + ey * cr;
            if (k == 0) K.line_to(px, py); else K.line_to(px, py); }
          break; }
        default: i = N; } }
    return JS_UNDEFINED; });
  DEF("cvFill", 1, { CV(0) K.fill(); touch(*v); return JS_UNDEFINED; });
  DEF("cvStroke", 1, { CV(0) K.stroke(); touch(*v); return JS_UNDEFINED; });
  DEF("cvClip", 1, { CV(0) K.clip(); return JS_UNDEFINED; });
  DEF("cvInPath", 3, { Cv* v = get(I(c, a[0])); if (!v) return JS_FALSE; return JS_NewBool(c, v->c->is_point_in_path(F(c, a[1]), F(c, a[2]))); });
  DEF("cvRect", 6, { CV(0) int op = I(c, a[1]); float x = F(c, a[2]), y = F(c, a[3]), w = F(c, a[4]), h = F(c, a[5]);
    if (op == 0) K.fill_rectangle(x, y, w, h); else if (op == 1) K.stroke_rectangle(x, y, w, h); else K.clear_rectangle(x, y, w, h); touch(*v); return JS_UNDEFINED; });
  // text: fill / stroke, the text (logical order), x, y, max width, align (0 left 1 right 2 center 3 start 4 end), baseline, font families, weight, size px
  DEF("cvText", 11, { CV(0) std::string t = Str(c, a[2]); if (t.empty()) return JS_UNDEFINED;
    auto fonts = fontsFor(Str(c, a[8]), I(c, a[9])); float size = F(c, a[10]); if (fonts.empty() || size <= 0) return JS_UNDEFINED;
    bool rtl = hasRtl(t); std::string vis = rtl ? visualText(t) : t; auto runs = runsOf(K, vis, fonts, size); float total = 0; for (auto& r : runs) total += r.w;
    float x = F(c, a[3]), y = F(c, a[4]), maxw = F(c, a[5]); int align = I(c, a[6]); if (align == 3) align = rtl ? 1 : 0; if (align == 4) align = rtl ? 0 : 1;
    float sx = 1; if (maxw > 0 && total > maxw) sx = maxw / total;
    float start = align == 1 ? x - total * sx : align == 2 ? x - total * sx / 2 : x;
    K.text_baseline = (canvas_ity::baseline_style)I(c, a[7]); K.text_align = canvas_ity::leftward;
    float at = start; for (auto& r : runs) { K.set_font((const unsigned char*)r.f->bytes.data(), (int)r.f->bytes.size(), size);
      if (I(c, a[1])) K.stroke_text(r.s.c_str(), at, y, r.w * sx); else K.fill_text(r.s.c_str(), at, y, r.w * sx); at += r.w * sx; }
    touch(*v); return JS_UNDEFINED; });
  DEF("cvMeasure", 4, { CV(0) std::string t = Str(c, a[1]); auto fonts = fontsFor(Str(c, a[2]), I(c, a[3])); float size = F(c, a[4]); if (fonts.empty() || t.empty()) return JS_NewFloat64(c, 0);
    auto runs = runsOf(K, hasRtl(t) ? visualText(t) : t, fonts, size); double w = 0; for (auto& r : runs) w += r.w; return JS_NewFloat64(c, w); });
  // drawImage(source canvas, sx sy sw sh, dx dy dw dh): without smoothing (pixel art) the part is scaled with the nearest pixel first
  DEF("cvDraw", 10, { CV(0) int sw0, sh0; const auto& src = canvasPixels(I(c, a[1]), &sw0, &sh0); if (!sw0) return JS_UNDEFINED;
    float sx = F(c, a[2]), sy = F(c, a[3]), sw = F(c, a[4]), sh = F(c, a[5]), dx = F(c, a[6]), dy = F(c, a[7]), dw = F(c, a[8]), dh = F(c, a[9]);
    if (sw <= 0 || sh <= 0 || dw == 0 || dh == 0) return JS_UNDEFINED;
    int x0 = std::max(0, (int)std::floor(sx)), y0 = std::max(0, (int)std::floor(sy)), x1 = std::min(sw0, (int)std::ceil(sx + sw)), y1 = std::min(sh0, (int)std::ceil(sy + sh)); if (x1 <= x0 || y1 <= y0) return JS_UNDEFINED;
    // the part asked for, clipped to the picture, and where that lands
    float fdx = dx + (x0 - sx) * dw / sw, fdy = dy + (y0 - sy) * dh / sh, fdw = (x1 - x0) * dw / sw, fdh = (y1 - y0) * dh / sh;
    int pw = x1 - x0, ph = y1 - y0; std::vector<uint8_t> part((size_t)pw * ph * 4);
    for (int y = 0; y < ph; y++) std::memcpy(&part[(size_t)y * pw * 4], &src[((size_t)(y0 + y) * sw0 + x0) * 4], (size_t)pw * 4);
    if (!v->smooth) { int nw = std::max(1, (int)std::lround(std::abs(fdw))), nh = std::max(1, (int)std::lround(std::abs(fdh)));
      if (nw <= 8192 && nh <= 8192 && (nw != pw || nh != ph)) { std::vector<uint8_t> up((size_t)nw * nh * 4);
        for (int y = 0; y < nh; y++) { int syy = std::min(ph - 1, y * ph / nh); for (int x = 0; x < nw; x++) { int sxx = std::min(pw - 1, x * pw / nw); std::memcpy(&up[((size_t)y * nw + x) * 4], &part[((size_t)syy * pw + sxx) * 4], 4); } }
        part.swap(up); pw = nw; ph = nh; } }
    K.draw_image(part.data(), pw, ph, pw * 4, fdx, fdy, fdw, fdh); touch(*v); return JS_UNDEFINED; });
  // getImageData: an ArrayBuffer of w*h*4 (outside the canvas: clear)
  DEF("cvGet", 5, { Cv* v = get(I(c, a[0])); int x = I(c, a[1]), y = I(c, a[2]), w = std::max(1, I(c, a[3])), h = std::max(1, I(c, a[4])); std::vector<uint8_t> out((size_t)w * h * 4, 0);
    if (v) { int cw, ch; const auto& p = canvasPixels(I(c, a[0]), &cw, &ch);
      for (int yy = 0; yy < h; yy++) { int sy = y + yy; if (sy < 0 || sy >= ch) continue; for (int xx = 0; xx < w; xx++) { int sx = x + xx; if (sx < 0 || sx >= cw) continue; std::memcpy(&out[((size_t)yy * w + xx) * 4], &p[((size_t)sy * cw + sx) * 4], 4); } } }
    return JS_NewArrayBufferCopy(c, out.data(), out.size()); });
  DEF("cvPut", 6, { CV(0) size_t l = 0; uint8_t* p = bytesOf(c, a[1], &l); int w = I(c, a[2]), h = I(c, a[3]); if (!p || w <= 0 || h <= 0 || l < (size_t)w * h * 4) return JS_UNDEFINED;
    K.put_image_data(p, w, h, w * 4, I(c, a[4]), I(c, a[5])); touch(*v); return JS_UNDEFINED; });
  DEF("cvSize", 1, { glm::ivec2 s = canvasSize(I(c, a[0])); JSValue r = JS_NewArray(c); JS_SetPropertyUint32(c, r, 0, JS_NewInt32(c, s.x)); JS_SetPropertyUint32(c, r, 1, JS_NewInt32(c, s.y)); return r; });
  DEF("cvTexMode", 3, canvasTextureMode(I(c, a[0]), I(c, a[1]) != 0, I(c, a[2]) != 0); return JS_UNDEFINED;);
  DEF("cvSaveFile", 2, { int w, h; const auto& p = canvasPixels(I(c, a[0]), &w, &h); if (!w) return JS_FALSE;   // tests
    return JS_NewBool(c, stbi_write_png(Str(c, a[1]).c_str(), w, h, 4, p.data(), w * 4) != 0); });
}
}
