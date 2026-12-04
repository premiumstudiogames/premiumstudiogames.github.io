// Fonts by CSS family, weight and style; text measured and cut into runs per font; Arabic joined, right to left.
#define STB_TRUETYPE_IMPLEMENTATION
#include "pw.h"
#include "pw_text.h"
#include "arabic.h"
#include <hb.h>
#include <hb-ot.h>
#include <map>
#include <unordered_map>
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <cmath>

namespace pw {
struct Reg { std::map<std::string, std::vector<std::tuple<int, bool, std::shared_ptr<FontFace>>>> fam; std::vector<std::shared_ptr<FontFace>> fallback; };
static Reg& R() { static Reg r; return r; }
static std::shared_ptr<FontFace> load(const std::string& bytes, const std::string& name) {
  auto f = std::make_shared<FontFace>(); f->bytes = bytes; f->name = name; const unsigned char* p = (const unsigned char*)f->bytes.data();
  int off = stbtt_GetFontOffsetForIndex(p, 0); f->ok = off >= 0 && stbtt_InitFont(&f->info, p, off) != 0;
  if (f->ok) { stbtt_GetFontVMetrics(&f->info, &f->ascent, &f->descent, &f->lineGap);
    { hb_blob_t* blob = hb_blob_create(f->bytes.data(), (unsigned)f->bytes.size(), HB_MEMORY_MODE_READONLY, nullptr, nullptr); hb_face_t* face = hb_face_create(blob, 0); f->hb = hb_font_create(face);
      if (hb_ot_color_has_layers(face)) { f->colr = true; unsigned n = hb_ot_color_palette_get_colors(face, 0, 0, nullptr, nullptr); f->palette.resize(n); if (n) hb_ot_color_palette_get_colors(face, 0, 0, &n, f->palette.data()); }
      hb_face_destroy(face); hb_blob_destroy(blob); } int x0, y0, x1, y1; stbtt_GetFontBoundingBox(&f->info, &x0, &y0, &x1, &y1);
    f->upem = 1.f / stbtt_ScaleForMappingEmToPixels(&f->info, 1.f);
    // the OS/2 typo metrics when the font says to use them (like browsers on Windows use win metrics: keep hhea)
  } else logLine("font: can't read " + name);
  return f; }
static std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }
void fontAddBytes(const std::string& family, int weight, bool italic, const std::string& bytes) { auto f = load(bytes, family); if (!f->ok) return;
  if (family.empty()) { R().fallback.push_back(f); return; } R().fam[lower(family)].push_back({weight, italic, f}); }
void fontAdd(const std::string& family, int weight, bool italic, const std::string& path) {
  std::ifstream in(std::filesystem::u8path(path), std::ios::binary); if (!in) { logLine("font: missing " + path); return; }
  std::string b((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); fontAddBytes(family, weight, italic, b); }
// a family list: each family's closest weight (CSS: below 400 lighter first, above 500 heavier first), then the fallbacks
std::vector<FontFace*> fontsFor(const std::string& families, int weight, bool italic) {
  std::vector<FontFace*> out; size_t i = 0;
  while (i <= families.size()) { size_t j = families.find(',', i); if (j == std::string::npos) j = families.size(); std::string f = families.substr(i, j - i); i = j + 1;
    while (!f.empty() && (f[0] == ' ' || f[0] == '\'' || f[0] == '"')) f.erase(0, 1); while (!f.empty() && (f.back() == ' ' || f.back() == '\'' || f.back() == '"')) f.pop_back();
    f = lower(f); if (f == "-apple-system" || f == "blinkmacsystemfont") f = "system-ui";
    auto it = R().fam.find(f);
    // the generic families: the system's own when it has them (Windows: Segoe UI, Arial, Times New Roman, Consolas), else sans-serif
    if ((it == R().fam.end() || it->second.empty()) && (f == "system-ui" || f == "serif" || f == "monospace" || f == "cursive" || f == "fantasy" || f == "ui-monospace" || f == "ui-sans-serif")) it = R().fam.find(f == "ui-monospace" ? "monospace" : "sans-serif");
    if (it == R().fam.end() || it->second.empty()) continue;
    FontFace* best = nullptr; int bd = 1 << 30;
    for (auto& [w, it_, ff] : it->second) { int d = std::abs(w - weight) * 2 + (it_ != italic ? 1 : 0); if (weight > 500 && w < weight) d += 1000; if (weight < 400 && w > weight) d += 1000; if (d < bd) { bd = d; best = ff.get(); } }
    if (best && std::find(out.begin(), out.end(), best) == out.end()) out.push_back(best); }
  for (auto& f : R().fallback) if (std::find(out.begin(), out.end(), f.get()) == out.end()) out.push_back(f.get());
  if (out.empty()) for (auto& [k, list] : R().fam) for (auto& t : list) { (void)k; out.push_back(std::get<2>(t).get()); break; }
  return out; }
bool colorLayers(FontFace* f, int glyph, std::vector<ColorLayer>& out) {
  out.clear(); if (!f || !f->colr || !f->hb) return false; hb_face_t* face = hb_font_get_face(f->hb); hb_ot_color_layer_t L[64]; unsigned n = 64;
  unsigned total = hb_ot_color_glyph_get_layers(face, (hb_codepoint_t)glyph, 0, &n, L); if (!total || !n) return false;
  for (unsigned i = 0; i < n; i++) { ColorLayer c{(int)L[i].glyph, 0, 0, 0, 1, L[i].color_index == 0xFFFF};
    if (!c.fg && L[i].color_index < f->palette.size()) { hb_color_t k = f->palette[L[i].color_index]; c.r = hb_color_get_red(k) / 255.f; c.g = hb_color_get_green(k) / 255.f; c.b = hb_color_get_blue(k) / 255.f; c.a = hb_color_get_alpha(k) / 255.f; }
    out.push_back(c); }
  return true; }
std::string fontPathOrEmpty(const std::string&, int) { return ""; }
std::vector<GlyphRun> shapeRuns(const std::string& logical, const std::vector<FontFace*>& fonts, bool rtlBase) {
  std::vector<GlyphRun> runs; if (fonts.empty() || logical.empty()) return runs;
  std::u32string u; if (pge::hasRtl(logical) || rtlBase) { auto lines = pge::visualLines(pge::toU32(logical)); for (size_t i = 0; i < lines.size(); i++) { if (i) u += U' '; u += lines[i]; } } else u = pge::toU32(logical);
  for (char32_t ch : u) { FontFace* pick = fonts[0]; if (ch > 32) for (auto* f : fonts) if (stbtt_FindGlyphIndex(&f->info, (int)ch)) { pick = f; break; }
    if (runs.empty() || runs.back().f != pick) runs.push_back({pick, std::u32string(1, ch)}); else runs.back().s += ch; }
  return runs; }
float runWidth(const GlyphRun& r, float size, float ls) { float sc = stbtt_ScaleForMappingEmToPixels(&r.f->info, size); float w = 0; int prev = 0;
  for (char32_t ch : r.s) { int g = stbtt_FindGlyphIndex(&r.f->info, (int)ch); int adv, lsb; stbtt_GetGlyphHMetrics(&r.f->info, g, &adv, &lsb); if (prev) w += stbtt_GetGlyphKernAdvance(&r.f->info, prev, g) * sc; w += adv * sc + ls; prev = g; }
  return w; }
// ---- bidi (paragraph level: right-to-left text with left-to-right words and numbers inside, and the other way round)
static int dirOf(char32_t c) {   // 1 strong right-to-left, 2 strong left-to-right, 3 number, 0 neutral
  if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF)) { if ((c >= 0x0660 && c <= 0x0669) || (c >= 0x06F0 && c <= 0x06F9)) return 3; if ((c >= 0x064B && c <= 0x065F) || c == 0x0670) return -1; return 1; }
  if (c >= '0' && c <= '9') return 3; if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c <= 0x24F) || (c >= 0x370 && c <= 0x52F) || (c >= 0x3040 && c <= 0x9FFF) || (c >= 0xAC00 && c <= 0xD7AF)) return 2; return 0; }
struct Run { size_t a, b; bool rtl; };
static std::vector<Run> bidiRuns(const std::u32string& u, bool rtlBase) {
  size_t n = u.size(); std::vector<int> d(n); for (size_t i = 0; i < n; i++) d[i] = dirOf(u[i]);
  // marks take the letter before; numbers are left to right; neutrals between the same direction take it, else the paragraph's
  for (size_t i = 0; i < n; i++) if (d[i] == -1) d[i] = i ? d[i - 1] : (rtlBase ? 1 : 2);
  std::vector<int> r(n); for (size_t i = 0; i < n; i++) r[i] = d[i] == 3 ? 2 : d[i];
  // number separators (1,000  12.5  10:30  -5) inside numbers stay with them
  for (size_t i = 1; i + 1 < n; i++) if (r[i] == 0 && d[i - 1] == 3 && d[i + 1] == 3 && (u[i] == '.' || u[i] == ',' || u[i] == ':' || u[i] == '/' || u[i] == 0x066B || u[i] == 0x066C)) r[i] = 2;
  for (size_t i = 0; i < n;) { if (r[i] != 0) { i++; continue; } size_t j = i; while (j < n && r[j] == 0) j++; int before = i ? r[i - 1] : (rtlBase ? 1 : 2), after = j < n ? r[j] : (rtlBase ? 1 : 2);
    int v = before == after ? before : (rtlBase ? 1 : 2); for (size_t k = i; k < j; k++) r[k] = v; i = j; }
  std::vector<Run> runs; for (size_t i = 0; i < n;) { size_t j = i; while (j < n && r[j] == r[i]) j++; runs.push_back({i, j, r[i] == 1}); i = j; }
  if (rtlBase) std::reverse(runs.begin(), runs.end());
  return runs; }
static std::vector<Glyph> shapeRaw(const std::string& logical, const std::vector<FontFace*>& fonts, float size, float ls, bool rtlBase, float* width);
// shaped text is kept (the same words are drawn every frame): text, fonts, size, spacing, direction -> glyphs and width
struct Shaped { std::vector<Glyph> g; float w; };
static std::unordered_map<std::string, Shaped> g_shapeCache;
std::vector<Glyph> shapeText(const std::string& logical, const std::vector<FontFace*>& fonts, float size, float ls, bool rtlBase, float* width) {
  ProfScope ps(PK_SHAPE);
  std::string k; k.reserve(logical.size() + 16 + fonts.size() * sizeof(void*)); k.append((const char*)&size, sizeof size); k.append((const char*)&ls, sizeof ls); k.push_back(rtlBase ? 1 : 0);
  for (FontFace* f : fonts) k.append((const char*)&f, sizeof f); k.push_back(0); k += logical;
  auto it = g_shapeCache.find(k); if (it != g_shapeCache.end()) { if (width) *width = it->second.w; return it->second.g; }
  float w = 0; std::vector<Glyph> g = shapeRaw(logical, fonts, size, ls, rtlBase, &w); if (width) *width = w;
  if (g_shapeCache.size() > 20000) g_shapeCache.clear(); g_shapeCache.emplace(std::move(k), Shaped{g, w}); return g; }
static std::vector<Glyph> shapeRaw(const std::string& logical, const std::vector<FontFace*>& fonts, float size, float ls, bool rtlBase, float* width) { std::vector<Glyph> out; float x = 0; if (width) *width = 0; if (fonts.empty() || logical.empty()) return out;
  std::u32string u = pge::toU32(logical); if (!rtlBase && pge::hasRtl(logical)) { /* a left-to-right paragraph with right-to-left words: fine */ }
  for (const Run& R : bidiRuns(u, rtlBase)) {
    // cut by font: each letter from the first font that has it (marks stay with their letter)
    std::vector<std::pair<size_t, FontFace*>> parts; FontFace* cur = nullptr;
    for (size_t i = R.a; i < R.b; i++) { char32_t ch = u[i]; FontFace* pick = nullptr; bool mark = (ch >= 0x064B && ch <= 0x065F) || ch == 0x0670 || (ch >= 0x0300 && ch <= 0x036F) || ch == 0x200C || ch == 0x200D;
      if (mark && cur) pick = cur; else { for (auto* f : fonts) if (stbtt_FindGlyphIndex(&f->info, (int)ch)) { pick = f; break; } if (!pick) pick = cur ? cur : fonts[0]; if (ch == ' ' && cur) pick = cur; }
      if (pick != cur) { parts.push_back({i, pick}); cur = pick; } }
    std::vector<std::vector<Glyph>> shaped;
    for (size_t p = 0; p < parts.size(); p++) { size_t a = parts[p].first, b = p + 1 < parts.size() ? parts[p + 1].first : R.b; FontFace* f = parts[p].second; std::vector<Glyph> gl;
      hb_buffer_t* buf = hb_buffer_create(); hb_buffer_add_utf32(buf, (const uint32_t*)u.data() + a, (int)(b - a), 0, (int)(b - a));
      // the letters before / after this part (joining across font changes)
      hb_buffer_set_direction(buf, R.rtl ? HB_DIRECTION_RTL : HB_DIRECTION_LTR); hb_buffer_guess_segment_properties(buf);
      hb_shape(f->hb, buf, nullptr, 0); unsigned cnt = 0; hb_glyph_info_t* info = hb_buffer_get_glyph_infos(buf, &cnt); hb_glyph_position_t* pos = hb_buffer_get_glyph_positions(buf, &cnt);
      float sc = size / f->upem; float gx = 0; unsigned lastCluster = ~0u;
      for (unsigned i = 0; i < cnt; i++) { float adv = pos[i].x_advance * sc; bool newCluster = info[i].cluster != lastCluster; lastCluster = info[i].cluster; if (newCluster && ls != 0 && adv > 0) adv += ls;
        gl.push_back({f, (int)info[i].codepoint, gx + pos[i].x_offset * sc, -pos[i].y_offset * sc, adv}); gx += adv; }
      hb_buffer_destroy(buf); shaped.push_back(std::move(gl)); }
    // font parts inside a right-to-left run go right to left
    if (R.rtl) std::reverse(shaped.begin(), shaped.end());
    for (auto& gl : shaped) { float w = 0; for (auto& g : gl) { g.x += x; out.push_back(g); w += g.adv; } x += w; } }
  if (width) *width = x; return out; }
float textWidth(const std::string& logical, const std::vector<FontFace*>& fonts, float size, float ls, bool rtl) { float w = 0; shapeText(logical, fonts, size, ls, rtl, &w); return w; }

// ---- for the page's layout: measure text; a font's line metrics
// fontLoad(family, weight, italic, path | ArrayBuffer)
PW_FN(fontLoad) { PW_ARGS(4) std::string fam = S(env, a[0]); int w = I(env, a[1]); bool it = B(env, a[2]); size_t n; uint8_t* p = bytes(env, a[3], &n);
  if (p) fontAddBytes(fam, w ? w : 400, it, std::string((const char*)p, n)); else fontAdd(fam, w ? w : 400, it, S(env, a[3])); return undef(env); }
// measure(text, families, weight, italic, size, letterSpacing, rtl) -> width
PW_FN(measure) { PW_ARGS(7) auto f = fontsFor(S(env, a[1]), I(env, a[2]), B(env, a[3])); return num(env, textWidth(S(env, a[0]), f, F(env, a[4]), F(env, a[5]), B(env, a[6]))); }
// measureMany(texts[], families, weight, italic, size, letterSpacing, rtl) -> Float64Array of widths
PW_FN(measureMany) { PW_ARGS(7) auto f = fontsFor(S(env, a[1]), I(env, a[2]), B(env, a[3])); float sz = F(env, a[4]), ls = F(env, a[5]); bool rtl = B(env, a[6]);
  uint32_t n = 0; napi_get_array_length(env, a[0], &n); napi_value ab; void* d; napi_create_arraybuffer(env, n * 8, &d, &ab); double* o = (double*)d;
  for (uint32_t i = 0; i < n; i++) { napi_value v; napi_get_element(env, a[0], i, &v); o[i] = textWidth(S(env, v), f, sz, ls, rtl); }
  napi_value r; napi_create_typedarray(env, napi_float64_array, n, ab, 0, &r); return r; }
// metrics(families, weight, italic) -> [ascent, descent (positive), lineGap] per 1 px of font size (the first font)
PW_FN(fontMetrics) { PW_ARGS(3) auto f = fontsFor(S(env, a[0]), I(env, a[1]), B(env, a[2])); napi_value r; napi_create_array_with_length(env, 3, &r);
  float asc = .9f, desc = .25f, gap = 0; if (!f.empty()) { FontFace* x = f[0]; asc = x->ascent / x->upem; desc = -x->descent / x->upem; gap = x->lineGap / x->upem; }
  napi_set_element(env, r, 0, num(env, asc)); napi_set_element(env, r, 1, num(env, desc)); napi_set_element(env, r, 2, num(env, gap)); return r; }
// the families registered (lower case)
PW_FN(fontHas) { PW_ARGS(1) return boolean(env, R().fam.count(lower(S(env, a[0]))) > 0); }
void bindText(Exports& x) { x.fn("fontLoad", fontLoad); x.fn("measure", measure); x.fn("measureMany", measureMany); x.fn("fontMetrics", fontMetrics); x.fn("fontHas", fontHas); }
}
