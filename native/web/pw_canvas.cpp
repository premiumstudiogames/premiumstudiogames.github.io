// 2D canvases: canvas_ity draws (paths, arcs, gradients, patterns, shadows, transforms, clipping, text, pictures); the
// JavaScript side (runtime/canvas.js) is the browser's CanvasRenderingContext2D. Pictures drawn in can be any source:
// another canvas, a picture, a WebGL canvas.
#define CANVAS_ITY_IMPLEMENTATION
#include "canvas_ity.hpp"
#include "pw.h"
#include "pw_text.h"
#include "arabic.h"
#include <unordered_map>
#include <memory>
#include <algorithm>
#include <cmath>

namespace pw {
struct Cv { int w = 1, h = 1; std::unique_ptr<canvas_ity::canvas> c; bool smooth = true; unsigned tex = 0; int texW = 0, texH = 0; bool dirty = true; std::vector<uint8_t> px; bool pxValid = false; bool nearest = false; };
static std::unordered_map<int, Cv> g_cv; static int g_next = 1;
std::string statsCanvas() { size_t px = 0; for (auto& kv : g_cv) px += (size_t)kv.second.w * kv.second.h; return "cv " + std::to_string(g_cv.size()) + " (" + std::to_string(px * 4 >> 20) + "MB)"; }
static Cv* get(int id) { auto it = g_cv.find(id); return it == g_cv.end() ? nullptr : &it->second; }
static void touch(Cv& v) { v.dirty = true; v.pxValid = false; }
const std::vector<uint8_t>& canvasPixels(int id, int* w, int* h) { static std::vector<uint8_t> none; Cv* v = get(id); if (!v) { *w = *h = 0; return none; }
  if (!v->pxValid) { v->px.resize((size_t)v->w * v->h * 4); v->c->get_image_data(v->px.data(), v->w, v->h, v->w * 4, 0, 0); v->pxValid = true; } *w = v->w; *h = v->h; return v->px; }
unsigned canvasTexture(int id) { Cv* v = get(id); if (!v) return 0; glMain();
  if (!v->tex) { glGenTextures(1, &v->tex); v->dirty = true; }
  if (v->dirty) { ProfScope ps(PK_CANVAS); int w, h; const auto& p = canvasPixels(id, &w, &h); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, v->tex);   // unit 0: the painter's picture unit (1 and 2 hold its glyphs and gradients)
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    if (w == v->texW && h == v->texH) glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p.data()); else { glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, p.data()); v->texW = w; v->texH = h; } glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); v->dirty = false; }
  return v->tex; }
static int newCanvas(int w, int h) { int id = g_next++; Cv& v = g_cv[id]; v.w = std::clamp(w, 1, 16384); v.h = std::clamp(h, 1, 16384); v.c = std::make_unique<canvas_ity::canvas>(v.w, v.h); return id; }
#define CV(i) Cv* v = get(I(env, a[i])); if (!v) return undef(env); canvas_ity::canvas& K = *v->c;
PW_FN(cvNew) { PW_ARGS(2) return inum(env, newCanvas(I(env, a[0]), I(env, a[1]))); }
PW_FN(cvFree) { PW_ARGS(1) auto it = g_cv.find(I(env, a[0])); if (it == g_cv.end()) return undef(env); if (it->second.tex) { glDeleteTextures(1, &it->second.tex); } g_cv.erase(it); return undef(env); }
PW_FN(cvResize) { PW_ARGS(3) Cv* v = get(I(env, a[0])); if (!v) return undef(env); v->w = std::clamp(I(env, a[1]), 1, 16384); v->h = std::clamp(I(env, a[2]), 1, 16384); v->c = std::make_unique<canvas_ity::canvas>(v->w, v->h); touch(*v); return undef(env); }
PW_FN(cvXform) { PW_ARGS(8) CV(0) float m[6]; for (int i = 0; i < 6; i++) m[i] = F(env, a[1 + i]); if (I(env, a[7])) K.set_transform(m[0], m[1], m[2], m[3], m[4], m[5]); else K.transform(m[0], m[1], m[2], m[3], m[4], m[5]); return undef(env); }
PW_FN(cvSave) { PW_ARGS(1) CV(0) K.save(); return undef(env); }
PW_FN(cvRestore) { PW_ARGS(1) CV(0) K.restore(); return undef(env); }
PW_FN(cvState) { PW_ARGS(16) CV(0) K.set_global_alpha(F(env, a[1])); K.global_composite_operation = (canvas_ity::composite_operation)I(env, a[2]);
  K.set_line_width(F(env, a[3])); K.line_cap = (canvas_ity::cap_style)I(env, a[4]); K.line_join = (canvas_ity::join_style)I(env, a[5]); K.set_miter_limit(F(env, a[6]));
  K.set_shadow_color(F(env, a[7]), F(env, a[8]), F(env, a[9]), F(env, a[10])); K.set_shadow_blur(F(env, a[11])); K.shadow_offset_x = F(env, a[12]); K.shadow_offset_y = F(env, a[13]);
  K.line_dash_offset = F(env, a[14]); v->smooth = I(env, a[15]) != 0; return undef(env); }
PW_FN(cvDash) { PW_ARGS(2) CV(0) size_t l = 0; float* d = (float*)bytes(env, a[1], &l); K.set_line_dash(d, d ? (int)(l / 4) : 0); return undef(env); }
PW_FN(cvColor) { PW_ARGS(6) CV(0) K.set_color((canvas_ity::brush_type)I(env, a[1]), F(env, a[2]), F(env, a[3]), F(env, a[4]), F(env, a[5])); return undef(env); }
PW_FN(cvGrad) { PW_ARGS(10) CV(0) auto t = (canvas_ity::brush_type)I(env, a[1]);
  if (I(env, a[2]) == 0) K.set_linear_gradient(t, F(env, a[3]), F(env, a[4]), F(env, a[5]), F(env, a[6]));
  else K.set_radial_gradient(t, F(env, a[3]), F(env, a[4]), F(env, a[5]), F(env, a[6]), F(env, a[7]), F(env, a[8]));
  size_t l = 0; float* s = (float*)bytes(env, a[9], &l); for (size_t i = 0; s && (i + 5) * 4 <= l; i += 5) K.add_color_stop(t, s[i], s[i + 1], s[i + 2], s[i + 3], s[i + 4]); return undef(env); }
// pattern(id, brush, srcKind, srcId, repeat)
PW_FN(cvPattern) { PW_ARGS(5) CV(0) std::vector<uint8_t> px; int w, h; if (!sourcePixels(I(env, a[2]), I(env, a[3]), px, &w, &h)) return undef(env);
  K.set_pattern((canvas_ity::brush_type)I(env, a[1]), px.data(), w, h, w * 4, (canvas_ity::repetition_style)I(env, a[4])); return undef(env); }
PW_FN(cvPath) { PW_ARGS(2) CV(0) size_t l = 0; float* p = (float*)bytes(env, a[1], &l); size_t N = l / 4, i = 0;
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
        const float TAU = 6.28318530718f; float sweep = a1 - a0;
        if (!ccw) { if (sweep >= TAU) sweep = TAU; else { sweep = std::fmod(sweep, TAU); if (sweep < 0) sweep += TAU; } }
        else { if (-sweep >= TAU) sweep = -TAU; else { sweep = std::fmod(sweep, TAU); if (sweep > 0) sweep -= TAU; } }
        int segs = std::max(8, (int)std::ceil(std::abs(sweep) / TAU * 96)); float cr = std::cos(rot), sr = std::sin(rot);
        for (int k = 0; k <= segs; k++) { float t = a0 + sweep * k / segs, ex = rx * std::cos(t), ey = ry * std::sin(t); K.line_to(x + ex * cr - ey * sr, y + ex * sr + ey * cr); }
        break; }
      default: i = N; } }
  return undef(env); }
PW_FN(cvFill) { PW_ARGS(1) CV(0) K.fill(); touch(*v); return undef(env); }
PW_FN(cvStroke) { PW_ARGS(1) CV(0) K.stroke(); touch(*v); return undef(env); }
PW_FN(cvClip) { PW_ARGS(1) CV(0) K.clip(); return undef(env); }
PW_FN(cvInPath) { PW_ARGS(3) Cv* v = get(I(env, a[0])); if (!v) return boolean(env, false); return boolean(env, v->c->is_point_in_path(F(env, a[1]), F(env, a[2]))); }
PW_FN(cvRect) { PW_ARGS(6) CV(0) int op = I(env, a[1]); float x = F(env, a[2]), y = F(env, a[3]), w = F(env, a[4]), h = F(env, a[5]);
  if (op == 0) K.fill_rectangle(x, y, w, h); else if (op == 1) K.stroke_rectangle(x, y, w, h); else K.clear_rectangle(x, y, w, h); touch(*v); return undef(env); }
// text: (id, stroke, text, x, y, maxWidth, align 0 left 1 right 2 center 3 start 4 end, baseline, families, weight, size, italic, letterSpacing, rtl)
PW_FN(cvText) { PW_ARGS(14) CV(0) std::string t = S(env, a[2]); if (t.empty()) return undef(env);
  auto fonts = fontsFor(S(env, a[8]), I(env, a[9]), B(env, a[11])); float size = F(env, a[10]); if (fonts.empty() || size <= 0) return undef(env); float ls = F(env, a[12]); bool rtl = B(env, a[13]) || pge::hasRtl(t);
  float total = 0; auto glyphs = shapeText(t, fonts, size, ls, rtl, &total);
  float x = F(env, a[3]), y = F(env, a[4]), maxw = F(env, a[5]); int align = I(env, a[6]); if (align == 3) align = rtl ? 1 : 0; if (align == 4) align = rtl ? 0 : 1;
  float sx = 1; if (maxw > 0 && total > maxw) sx = maxw / total;
  float at = align == 1 ? x - total * sx : align == 2 ? x - total * sx / 2 : x;
  // the baseline: like browsers, from the first font's ascent / descent
  FontFace* f0 = fonts[0]; float asc = f0->ascent * size / f0->upem, desc = -f0->descent * size / f0->upem; int bl = I(env, a[7]);   // 0 alphabetic 1 top 2 middle 3 bottom 4 hanging 5 ideographic
  float by = y + (bl == 1 ? asc : bl == 2 ? (asc - desc) / 2 : bl == 3 ? -desc : bl == 4 ? asc * .8f : bl == 5 ? -desc : 0);
  bool stroke = I(env, a[1]) != 0;
  auto outline = [&](FontFace* f, int gid, float ox, float oy) { stbtt_vertex* vs = nullptr; int nv = stbtt_GetGlyphShape(&f->info, gid, &vs); float sc = size / f->upem;
    auto X = [&](float v) { return ox + v * sc * sx; }; auto Y = [&](float v) { return oy - v * sc; };
    for (int i = 0; i < nv; i++) { const stbtt_vertex& p = vs[i];
      if (p.type == STBTT_vmove) { K.close_path(); K.move_to(X(p.x), Y(p.y)); } else if (p.type == STBTT_vline) K.line_to(X(p.x), Y(p.y));
      else if (p.type == STBTT_vcurve) K.quadratic_curve_to(X(p.cx), Y(p.cy), X(p.x), Y(p.y)); else if (p.type == STBTT_vcubic) K.bezier_curve_to(X(p.cx), Y(p.cy), X(p.cx1), Y(p.cy1), X(p.x), Y(p.y)); }
    K.close_path(); stbtt_FreeShape(&f->info, vs); };
  K.begin_path(); std::vector<ColorLayer> layers; std::vector<std::pair<const Glyph*, std::vector<ColorLayer>>> colour;
  for (const Glyph& g : glyphs) { if (!stroke && g.f->colr && colorLayers(g.f, g.id, layers)) { colour.push_back({&g, layers}); continue; } outline(g.f, g.id, at + g.x * sx, by + g.y); }
  if (stroke) K.stroke(); else K.fill();
  // emoji: each colour layer filled with its own colour (the text's colour where the font says so)
  for (auto& [g, ls2] : colour) for (const ColorLayer& L : ls2) { K.begin_path(); outline(g->f, L.glyph, at + g->x * sx, by + g->y);
    if (L.fg) K.fill(); else { K.save(); K.set_color(canvas_ity::fill_style, L.r, L.g, L.b, L.a); K.fill(); K.restore(); } }
  touch(*v); return undef(env); }
// drawImage(id, srcKind, srcId, sx sy sw sh, dx dy dw dh)
PW_FN(cvDraw) { PW_ARGS(11) CV(0) std::vector<uint8_t> src; int sw0, sh0; if (!sourcePixels(I(env, a[1]), I(env, a[2]), src, &sw0, &sh0) || !sw0) return undef(env);
  float sx = F(env, a[3]), sy = F(env, a[4]), sw = F(env, a[5]), sh = F(env, a[6]), dx = F(env, a[7]), dy = F(env, a[8]), dw = F(env, a[9]), dh = F(env, a[10]);
  if (sw < 0) { sx += sw; sw = -sw; } if (sh < 0) { sy += sh; sh = -sh; } if (sw <= 0 || sh <= 0 || dw == 0 || dh == 0) return undef(env);
  int x0 = std::max(0, (int)std::floor(sx)), y0 = std::max(0, (int)std::floor(sy)), x1 = std::min(sw0, (int)std::ceil(sx + sw)), y1 = std::min(sh0, (int)std::ceil(sy + sh)); if (x1 <= x0 || y1 <= y0) return undef(env);
  float fdx = dx + (x0 - sx) * dw / sw, fdy = dy + (y0 - sy) * dh / sh, fdw = (x1 - x0) * dw / sw, fdh = (y1 - y0) * dh / sh;
  int pw_ = x1 - x0, ph = y1 - y0; std::vector<uint8_t> part((size_t)pw_ * ph * 4);
  for (int y = 0; y < ph; y++) std::memcpy(&part[(size_t)y * pw_ * 4], &src[((size_t)(y0 + y) * sw0 + x0) * 4], (size_t)pw_ * 4);
  if (!v->smooth) { int nw = std::max(1, (int)std::lround(std::abs(fdw))), nh = std::max(1, (int)std::lround(std::abs(fdh)));
    if (nw <= 8192 && nh <= 8192 && (nw != pw_ || nh != ph)) { std::vector<uint8_t> up((size_t)nw * nh * 4);
      for (int y = 0; y < nh; y++) { int syy = std::min(ph - 1, y * ph / nh); for (int x = 0; x < nw; x++) { int sxx = std::min(pw_ - 1, x * pw_ / nw); std::memcpy(&up[((size_t)y * nw + x) * 4], &part[((size_t)syy * pw_ + sxx) * 4], 4); } }
      part.swap(up); pw_ = nw; ph = nh; } }
  K.draw_image(part.data(), pw_, ph, pw_ * 4, fdx, fdy, fdw, fdh); touch(*v); return undef(env); }
PW_FN(cvGet) { PW_ARGS(5) Cv* v = get(I(env, a[0])); int x = I(env, a[1]), y = I(env, a[2]), w = std::max(1, I(env, a[3])), h = std::max(1, I(env, a[4])); std::vector<uint8_t> out((size_t)w * h * 4, 0);
  // only the asked part (a whole big canvas each time made reading tiles of an atlas take minutes)
  if (v) { if (v->pxValid) { const auto& p = v->px; int cw = v->w, ch = v->h;
      for (int yy = 0; yy < h; yy++) { int sy = y + yy; if (sy < 0 || sy >= ch) continue; for (int xx = 0; xx < w; xx++) { int sx = x + xx; if (sx < 0 || sx >= cw) continue; std::memcpy(&out[((size_t)yy * w + xx) * 4], &p[((size_t)sy * cw + sx) * 4], 4); } } }
    else v->c->get_image_data(out.data(), w, h, w * 4, x, y); }
  return arraybuffer(env, out.data(), out.size()); }
PW_FN(cvPut) { PW_ARGS(6) CV(0) size_t l = 0; uint8_t* p = bytes(env, a[1], &l); int w = I(env, a[2]), h = I(env, a[3]); if (!p || w <= 0 || h <= 0 || l < (size_t)w * h * 4) return undef(env);
  K.put_image_data(p, w, h, w * 4, I(env, a[4]), I(env, a[5])); touch(*v); return undef(env); }
// a picture's pixels into a new canvas-like source are not needed: pictures are their own kind
void bindCanvas(Exports& x) {
#define R(n) x.fn(#n, n);
  R(cvNew) R(cvFree) R(cvResize) R(cvXform) R(cvSave) R(cvRestore) R(cvState) R(cvDash) R(cvColor) R(cvGrad) R(cvPattern) R(cvPath) R(cvFill) R(cvStroke) R(cvClip) R(cvInPath) R(cvRect) R(cvText) R(cvDraw) R(cvGet) R(cvPut)
#undef R
}
// PNG / JPEG (toDataURL, toBlob)
}
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include <stb_image_write.h>
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>
namespace pw {
void encodeImage(const uint8_t* rgba, int w, int h, bool jpeg, int quality, std::vector<uint8_t>& out) {
  auto wr = [](void* ctx, void* data, int size) { auto* o = (std::vector<uint8_t>*)ctx; o->insert(o->end(), (uint8_t*)data, (uint8_t*)data + size); };
  if (jpeg) stbi_write_jpg_to_func(wr, &out, w, h, 4, rgba, std::clamp(quality, 1, 100)); else stbi_write_png_to_func(wr, &out, w, h, 4, rgba, w * 4); }
}
