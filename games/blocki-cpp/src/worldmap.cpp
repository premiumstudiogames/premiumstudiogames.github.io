// The world map (the original's JourneyMap-style map, ported): tiles of 256 x 256 pixels on levels (1 m a pixel, 2 m, 4 m …),
// drawn on threads from the generator; explored chunks drawn from their real blocks over them.
#include "worldmap.h"
#include "arabic.h"
#include "mats_data.h"
#include "menu.h"
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <sstream>

namespace blocki {
namespace {
const int WLc = (int)std::lround(WATER / C);
constexpr int NONE = -32768;
const double JM_Z[] = {.25, .5, 1, 2, 3, 4, 6, 8, 12, 16, 24, 32};
// TOPO (the original's): height above the sea (m) -> colour
const double TOPO[7][4] = {{-1, 86, 160, 80}, {6, 128, 184, 88}, {16, 196, 204, 120}, {32, 200, 168, 104}, {55, 160, 126, 96}, {80, 200, 196, 190}, {95, 250, 250, 252}};
std::array<float, 3> topoCol(double h) {
  if (h < TOPO[0][0]) return {(float)TOPO[0][1], (float)TOPO[0][2], (float)TOPO[0][3]};
  for (int i = 0; i < 6; i++) if (h >= TOPO[i][0] && h < TOPO[i + 1][0]) { const double t = (h - TOPO[i][0]) / (TOPO[i + 1][0] - TOPO[i][0]);
    return {(float)(TOPO[i][1] + (TOPO[i + 1][1] - TOPO[i][1]) * t), (float)(TOPO[i][2] + (TOPO[i + 1][2] - TOPO[i][2]) * t), (float)(TOPO[i][3] + (TOPO[i + 1][3] - TOPO[i][3]) * t)}; }
  return {(float)TOPO[6][1], (float)TOPO[6][2], (float)TOPO[6][3]};
}
inline uint32_t hash2(int64_t x, int64_t z, uint32_t s) { uint64_t h = (uint64_t)x * 0x9E3779B97F4A7C15ull ^ ((uint64_t)z + 0x632BE59BD9B4E019ull + s) * 0xC2B2AE3D27D4EB4Full; h ^= h >> 29; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 32; return (uint32_t)h; }
inline void put(std::vector<uint8_t>& v, size_t i, float r, float g, float b) { v[i * 4] = (uint8_t)std::clamp(r, 0.f, 255.f); v[i * 4 + 1] = (uint8_t)std::clamp(g, 0.f, 255.f); v[i * 4 + 2] = (uint8_t)std::clamp(b, 0.f, 255.f); v[i * 4 + 3] = 255; }
// leaves are counted as the top (the map shows trees), plants (k 1) are not
inline bool isLeaf(int m) { return m == 6 || m == 27 || m == 5 || m == 26; }
// how many trees a biome has (the generator's trees aren't run for the map: a stable sprinkle instead)
double treeDensity(int b) {
  switch (b) { case B_forest: case B_flower_forest: case B_birch_forest: return .32; case B_dark_forest: return .62; case B_taiga: case B_snowy_taiga: return .3; case B_jungle: return .55; case B_sparse_jungle: return .2;
    case B_swamp: return .16; case B_cherry_grove: return .22; case B_grove: return .18; case B_savanna: return .04; case B_plains: case B_meadow: return .02; default: return 0; }
}
// text: Arabic shaped for drawing; align 0 left, .5 centre, 1 right
void txt(ImDrawList* dl, ImFont* f, float sz, ImVec2 p, ImU32 col, const std::string& s, float align = 0, bool shadow = true) {
  const std::string v = pge::visualText(s); const float w = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()).x; p.x -= w * align;
  if (shadow) for (int d = 0; d < 4; d++) dl->AddText(f, sz, {p.x + (d & 1 ? 1.2f : -1.2f), p.y + (d & 2 ? 1.2f : -1.2f)}, IM_COL32(0, 0, 0, 200), v.c_str());
  dl->AddText(f, sz, p, col, v.c_str());
}
float txtW(ImFont* f, float sz, const std::string& s) { const std::string v = pge::visualText(s); return f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()).x; }
bool hover(ImVec2 a, ImVec2 b) { const ImVec2 m = ImGui::GetIO().MousePos; return m.x >= a.x && m.x <= b.x && m.y >= a.y && m.y <= b.y; }
bool btn(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& label, bool on, float u) {
  const bool h = hover(a, b);
  dl->AddRectFilled(a, b, on ? IM_COL32(255, 207, 74, 255) : h ? IM_COL32(62, 66, 74, 255) : IM_COL32(36, 38, 44, 255), 6 * u);
  dl->AddRect(a, b, IM_COL32(0, 0, 0, 255), 6 * u, 0, 1.5f * u);
  ImFont* f = bodyFont(); const float sz = 14 * u; txt(dl, f, sz, {(a.x + b.x) / 2, (a.y + b.y) / 2 - sz * .62f}, on ? IM_COL32(20, 20, 20, 255) : IM_COL32(240, 240, 240, 255), label, .5f, false);
  return h && ImGui::IsMouseClicked(0);
}
// a convex polygon clipped by another convex polygon (Sutherland-Hodgman)
std::vector<ImVec2> clipPoly(std::vector<ImVec2> p, const std::vector<ImVec2>& c) {
  if (c.size() < 3) return p;
  ImVec2 ctr(0, 0); for (auto& v : c) { ctr.x += v.x; ctr.y += v.y; } ctr.x /= c.size(); ctr.y /= c.size();
  for (size_t i = 0; i < c.size() && !p.empty(); i++) {
    const ImVec2 a = c[i], b = c[(i + 1) % c.size()]; auto side = [&](ImVec2 q) { return (b.x - a.x) * (q.y - a.y) - (b.y - a.y) * (q.x - a.x); };
    const float sc = side(ctr); std::vector<ImVec2> o;
    for (size_t j = 0; j < p.size(); j++) { const ImVec2 P = p[j], Q = p[(j + 1) % p.size()]; const float sp = side(P) * sc, sq = side(Q) * sc;
      if (sp >= 0) o.push_back(P);
      if ((sp >= 0) != (sq >= 0)) { const float t = sp / (sp - sq); o.push_back({P.x + (Q.x - P.x) * t, P.y + (Q.y - P.y) * t}); } }
    p.swap(o);
  }
  return p;
}
void imageClipped(ImDrawList* dl, uint64_t tex, ImVec2 a, ImVec2 b, ImVec2 uv0, ImVec2 uv1, const std::vector<ImVec2>& clip, ImU32 col = IM_COL32_WHITE) {
  const std::vector<ImVec2> q = clipPoly({a, {b.x, a.y}, b, {a.x, b.y}}, clip); if (q.size() < 3) return;
  dl->PushTextureID((ImTextureID)(intptr_t)tex); dl->PrimReserve((int)(q.size() - 2) * 3, (int)q.size());
  const ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
  for (auto& v : q) { const ImVec2 uv(uv0.x + (v.x - a.x) / (b.x - a.x) * (uv1.x - uv0.x), uv0.y + (v.y - a.y) / (b.y - a.y) * (uv1.y - uv0.y)); dl->PrimWriteVtx(v, uv, col); }
  for (size_t i = 1; i + 1 < q.size(); i++) { dl->PrimWriteIdx(base); dl->PrimWriteIdx((ImDrawIdx)(base + i)); dl->PrimWriteIdx((ImDrawIdx)(base + i + 1)); }
  dl->PopTextureID();
}
std::vector<ImVec2> rectPoly(ImVec2 a, ImVec2 b) { return {a, {b.x, a.y}, b, {a.x, b.y}}; }
std::vector<ImVec2> circlePoly(ImVec2 c, float r, int n = 64) { std::vector<ImVec2> p; for (int i = 0; i < n; i++) { const float t = i * 6.2831853f / n; p.push_back({c.x + std::cos(t) * r, c.y + std::sin(t) * r}); } return p; }
const uint32_t WPCOL[] = {0xff3f42e8, 0xff248af0, 0xff30c2f2, 0xff3abf5c, 0xffa8b522, 0xffe07f2f, 0xffe04f7a, 0xffb04fd6, 0xffffffff, 0xff2a2a2a};
}  // namespace

std::string WorldMap::bioAr(int b) {
  switch (b) {
    case B_plains: return "سهول"; case B_desert: return "صحراء"; case B_savanna: return "سافانا"; case B_jungle: case B_sparse_jungle: return "أدغال";
    case B_forest: case B_flower_forest: case B_birch_forest: case B_dark_forest: return "غابة"; case B_ocean: case B_deep_ocean: case B_warm_ocean: return "محيط";
    case B_frozen_ocean: return "محيط متجمد"; case B_beach: case B_snowy_beach: return "شاطئ"; case B_taiga: return "تايغا"; case B_snowy_taiga: return "تايغا ثلجية";
    case B_swamp: return "مستنقع"; case B_cherry_grove: return "غابة الكرز"; case B_badlands: return "أرض جافة"; case B_river: case B_frozen_river: return "نهر";
    case B_snowy_plains: case B_ice_spikes: case B_snow: return "ثلوج"; case B_meadow: return "مرج"; case B_grove: return "بستان ثلجي";
    case B_snowy_slopes: case B_jagged_peaks: case B_frozen_peaks: case B_stony_peaks: case B_windswept_hills: return "جبال"; case B_stony_shore: return "ساحل صخري";
    case B_mushroom: return "جزيرة الفطر"; default: return bioName(b);
  }
}

// ---------------------------------------------------------------- the world starts / stops
void WorldMap::start(const WorldCfg& cfg, const std::string& savePath) {
  stop();
  for (auto& [k, t] : tiles_) dropTile(t);   // the textures stay for the new world's tiles
  cfg_ = cfg; quit_ = false; open = false; tiles_.clear(); exp_.clear(); built_.clear(); seenR_.clear(); wps.clear(); follow_ = true; panel_ = 0; ctx_ = false; v3d_ = false; cmpC_ = -1; cmpTool_ = cmpHeld_ = false; countriesPlaced_ = false;
  if (cfg.earthN == 2) { wx_ = eqe::width(); wz_ = eqe::height(); } else if (cfg.earthN) { wx_ = cfg.wsz; wz_ = EARTH_H * EM_Y; } else { wx_ = cfg.wsz; wz_ = cfg.wsz; }
  lmax_ = 0; while ((double)(TS << lmax_) * 4 < std::max(wx_, wz_) && lmax_ < 28) lmax_++;
  jmFile_ = savePath.empty() ? std::string() : savePath + ".jm";
  // what was explored before
  if (!jmFile_.empty()) { std::ifstream f(jmFile_, std::ios::binary); std::string head;
    if (f && std::getline(f, head) && head == "BJM2") { std::string line;
      while (std::getline(f, line)) { long long rx, rz; size_t n; if (std::sscanf(line.c_str(), "%lld %lld %zu", &rx, &rz, &n) != 3) break; std::string png(n, '\0'); f.read(&png[0], (std::streamsize)n); if (!f) break;
        int w = 0, h = 0, ch = 0; unsigned char* px = stbi_load_from_memory((const unsigned char*)png.data(), (int)n, &w, &h, &ch, 4); if (!px) continue;
        if (w == TS && h == TS * 2) { Explored& e = exp_[rkey(rx, rz)]; e.day.assign(px, px + TS * TS * 4); e.topo.assign(px + TS * TS * 4, px + TS * TS * 8); e.mask.assign(TS * TS, 0);
          for (int i = 0; i < TS * TS; i++) { e.mask[i] = e.day[i * 4 + 3] > 127; e.day[i * 4 + 3] = 255; e.topo[i * 4 + 3] = 255; } seenR_.insert(rkey(rx, rz)); }
        stbi_image_free(px); } } }
  const int nT = std::max(1, (int)std::thread::hardware_concurrency() / 2);
  for (int i = 0; i < nT; i++) th_.emplace_back([this, i] { worker(i); });
  // the whole world at once
  const double tm = (double)(TS << lmax_);
  for (int64_t tz = 0; tz * tm < wz_; tz++) for (int64_t tx = 0; tx * tm < wx_; tx++) want(tile(lmax_, tx, tz));
}
void WorldMap::stop() {
  { std::lock_guard<std::mutex> l(m_); quit_ = true; queue_.clear(); } cv_.notify_all();
  for (auto& t : th_) if (t.joinable()) t.join();
  th_.clear(); std::lock_guard<std::mutex> l(m_); done_.clear();
}
void WorldMap::saveTo(std::string& o) const {
  char b[160]; for (auto& w : wps) { std::string n = w.name; std::replace(n.begin(), n.end(), '\n', ' '); std::snprintf(b, sizeof b, "wp %.2f %.2f %.2f %u %d ", w.x, w.z, w.y, w.col, w.on ? 1 : 0); o += b; o += n + "\n"; }
}
bool WorldMap::loadLine(const std::string& line) {
  if (line.rfind("wp ", 0) != 0) return false;
  Waypoint w; unsigned col = 0; int on = 1, n = 0; if (std::sscanf(line.c_str() + 3, "%lf %lf %lf %u %d %n", &w.x, &w.z, &w.y, &col, &on, &n) >= 5) { w.col = col; w.on = on != 0; w.name = line.substr(3 + n); wps.push_back(w); }
  return true;
}
void WorldMap::saveExplored() {
  if (jmFile_.empty() || !expChanged_) return; expChanged_ = false;
  std::string out = "BJM2\n"; std::vector<uint8_t> img((size_t)TS * TS * 8);
  for (auto& [k, e] : exp_) {
    std::memcpy(img.data(), e.day.data(), (size_t)TS * TS * 4); std::memcpy(img.data() + TS * TS * 4, e.topo.data(), (size_t)TS * TS * 4);
    for (int i = 0; i < TS * TS; i++) img[i * 4 + 3] = e.mask[i] ? 255 : 0;
    int len = 0; unsigned char* png = stbi_write_png_to_mem(img.data(), TS * 4, TS, TS * 2, 4, &len); if (!png) continue;
    char h[80]; std::snprintf(h, sizeof h, "%lld %lld %d\n", (long long)(k >> 32), (long long)(int32_t)(k & 0xffffffff), len); out += h; out.append((const char*)png, (size_t)len); STBIW_FREE(png);
  }
  const std::string tmp = jmFile_ + ".tmp"; { std::ofstream f(tmp, std::ios::binary); f << out; } std::remove(jmFile_.c_str()); std::rename(tmp.c_str(), jmFile_.c_str());
}
Waypoint& WorldMap::addWaypoint(double x, double z, double y, const std::string& name) {
  Waypoint w; w.x = std::floor(x) + .5; w.z = std::floor(z) + .5; w.y = y; w.col = WPCOL[wps.size() % 8]; w.name = name.empty() ? "نقطة " + std::to_string(wps.size() + 1) : name; wps.push_back(w); return wps.back();
}

// ---------------------------------------------------------------- tiles
WorldMap::Tile& WorldMap::tile(int L, int64_t tx, int64_t tz) {
  const uint64_t k = tkey(L, tx, tz); auto it = tiles_.find(k);
  if (it == tiles_.end()) { Tile t; t.level = L; t.tx = tx; t.tz = tz; it = tiles_.emplace(k, std::move(t)).first; }
  it->second.used = frame_; return it->second;
}
void WorldMap::want(Tile& t) {
  if (t.ready || t.asked) return; t.asked = true;
  { std::lock_guard<std::mutex> l(m_); queue_.push_back(tkey(t.level, t.tx, t.tz)); } cv_.notify_one();
}
int WorldMap::levelFor(double ppm) const { int L = 0; while (L < lmax_ && (double)(1 << L) * 2 <= 1 / ppm) L++; return L; }

void WorldMap::worker(int) {
  World w(cfg_);
  for (;;) {
    uint64_t k;
    { std::unique_lock<std::mutex> l(m_); cv_.wait(l, [&] { return quit_ || !queue_.empty(); }); if (quit_) return; k = queue_.back(); queue_.pop_back(); }
    const int L = (int)(k >> 58); const int64_t tx = (int64_t)((k >> 29) & 0x1fffffff), tz = (int64_t)(k & 0x1fffffff);
    Done d; d.k = k; renderGen(w, L, tx, tz, d.day, d.topo); w.trimCaches(200000);
    if (quit_) return;
    std::lock_guard<std::mutex> l(m_); done_.push_back(std::move(d));
  }
}

// one tile from the generator: the ground's top block (grass by its biome, sand, snow, stone), trees sprinkled, water, relief lit from the north-west
void WorldMap::renderGen(World& w, int L, int64_t tx, int64_t tz, std::vector<uint8_t>& day, std::vector<uint8_t>& topo) {
  const double p = (double)(1 << L), X0 = tx * TS * p, Z0 = tz * TS * p; const int N = TS + 2;
  day.assign((size_t)TS * TS * 4, 0); topo.assign((size_t)TS * TS * 4, 0);
  std::vector<double> H((size_t)N * N);
  const int st = L >= 2 ? 2 : 1;   // coarse levels: the height every 2 pixels, the ones between in between (4 times quicker; their pixels cover far more than that detail)
  auto Hs = [&](int i, int j) { const double mx = X0 + (i - 1 + .5) * p, mz = Z0 + (j - 1 + .5) * p; if (mx < 0 || mz < 0 || mx >= wx_ || mz >= wz_) return (double)NONE;
    const int fx = (int)std::floor(mx / C), fz = (int)std::floor(mz / C); return cfg_.genv == 5 ? w.terrainH(fx, fz) : w.terrainCells(fx, fz) * C; };
  for (int j = 0; j < N; j += st) for (int i = 0; i < N; i += st) H[i + (size_t)N * j] = Hs(i, j);
  if (st == 2) { for (int j = 0; j < N; j += 2) { for (int i = 1; i < N; i += 2) { const double a = H[i - 1 + (size_t)N * j], b = i + 1 < N ? H[i + 1 + (size_t)N * j] : a; H[i + (size_t)N * j] = (a == NONE || b == NONE) ? Hs(i, j) : (a + b) / 2; } }
    for (int j = 1; j < N; j += 2) for (int i = 0; i < N; i++) { const double a = H[i + (size_t)N * (j - 1)], b = j + 1 < N ? H[i + (size_t)N * (j + 1)] : a; H[i + (size_t)N * j] = (a == NONE || b == NONE) ? Hs(i, j) : (a + b) / 2; } }
  const float k0 = (float)(1 / std::sqrt(p)), iv = (float)(2 * std::max(1.0, p / 2));
  for (int j = 0; j < TS; j++) for (int i = 0; i < TS; i++) {
    const size_t o = (size_t)j * TS + i; const double h = H[(i + 1) + (size_t)N * (j + 1)];
    if (h == NONE) { if (cfg_.earthN) { put(day, o, 30, 72, 170); put(topo, o, 30, 56, 142); } else { put(day, o, 8, 9, 11); put(topo, o, 8, 9, 11); } continue; }   // past the Earth: open sea
    const double mx = X0 + (i + .5) * p, mz = Z0 + (j + .5) * p; const int b = w.biomeAt(mx, mz);
    int m = 1;
    if (h < WATER) m = h > WATER - 2.5 ? 4 : 2;
    else if (b == B_snowy_plains || b == B_ice_spikes || b == B_snowy_taiga || b == B_snowy_slopes || b == B_snow || b == B_frozen_peaks || b == B_jagged_peaks || b == B_grove || b == B_snowy_beach || h > 95) m = SNOWB;
    else if (b == B_desert || b == B_beach || h < WATER + .6) m = 4;
    else if (b == B_badlands) m = CLAYB;
    else if (b == B_stony_peaks || b == B_stony_shore || b == B_windswept_hills || h > 70) m = 3;
    auto col = [&](int mm) { const int t0 = MATS[mm].t0; std::array<float, 3> c = t0 >= 0 && t0 < (int)tileCol_.size() ? tileCol_[t0] : std::array<float, 3>{128, 128, 128};
      if (t0 == 0 || t0 == 13) { const double* tt = w.biomeTint((int)std::floor(mx / C), (int)std::floor(mz / C)); c = {(float)(c[0] * tt[0]), (float)(c[1] * tt[1]), (float)(c[2] * tt[2])}; } return c; };
    std::array<float, 3> c = col(m);
    if (h >= WATER + .6) { const double td = treeDensity(b); if (td > 0) { const int lm = (b == B_taiga || b == B_snowy_taiga || b == B_grove) ? 27 : 6; const std::array<float, 3> lc = col(lm);
        if (L <= 1) { if ((hash2((int64_t)std::floor(mx / 3), (int64_t)std::floor(mz / 3), 7) & 1023) < td * 1024 * .9) c = lc; }
        else { const float k = (float)std::min(.85, td * 1.1); c = {c[0] + (lc[0] - c[0]) * k, c[1] + (lc[1] - c[1]) * k, c[2] + (lc[2] - c[2]) * k}; } } }
    const double y = h / C, yW = H[i + (size_t)N * (j + 1)], yN = H[(i + 1) + (size_t)N * j];
    const double yw = yW == NONE ? y : yW / C, yn = yN == NONE ? y : yN / C;
    if (h >= WATER) { const float f = 1 + std::clamp((float)((y - yw) + (y - yn)) * .028f * k0, -.3f, .22f); c = {c[0] * f, c[1] * f, c[2] * f}; }
    else { const float dep = (float)(WATER - h), k = std::min(.9f, .45f + dep * .07f); c = {c[0] * (1 - k) + 34 * k, c[1] * (1 - k) + 82 * k, c[2] * (1 - k) + 186 * k}; }
    put(day, o, c[0], c[1], c[2]);
    // topo: height colours with contour lines (every 2 m, darker every 10)
    std::array<float, 3> T; const double hm = h - WATER;
    if (h < WATER) { const float k = (float)std::min(1.0, (WATER - h) / 10); T = {120 - 90 * k, 176 - 120 * k, 232 - 90 * k}; }
    else { T = topoCol(hm); const int bnd = (int)std::floor(hm / iv), bW = (int)std::floor((yw * C - WATER) / iv), bN = (int)std::floor((yn * C - WATER) / iv);
      if (bnd != bW || bnd != bN) { const float k = (bnd % 5 == 0 || bW % 5 == 0 || bN % 5 == 0) ? .45f : .68f; T = {T[0] * k, T[1] * k, T[2] * k}; } }
    put(topo, o, T[0], T[1], T[2]);
  }
  for (int pass = 0, passes = p >= 256 ? 3 : p >= 16 ? 2 : p >= 2 ? 1 : 0; pass < passes; pass++) {   // a pixel covers much more than the ground's small detail: soften it (no speckles)
    std::vector<uint8_t> s = day;
    for (int j = 0; j < TS; j++) for (int i = 0; i < TS; i++) { int a[3] = {0, 0, 0}, n = 0;
      for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { const int x = i + dx, z = j + dz; if (x < 0 || z < 0 || x >= TS || z >= TS) continue; const uint8_t* q = &s[((size_t)z * TS + x) * 4]; a[0] += q[0]; a[1] += q[1]; a[2] += q[2]; n++; }
      uint8_t* q = &day[((size_t)j * TS + i) * 4]; q[0] = (uint8_t)(a[0] / n); q[1] = (uint8_t)(a[1] / n); q[2] = (uint8_t)(a[2] / n); }
  }
}

// one loaded chunk -> 16 x 16 pixels of its region (the original's jmBuild): the top block of each 1 m column, its biome colour, relief, water
void WorldMap::buildChunk(Chunks& W, const Chunk& c) {
  const int N = CBW; std::vector<int> hs(N * N, NONE), ms(N * N, 0), ws(N * N, -1);
  auto cIdx = [](int X, int Y, int Z) { return X + CBW * (Z + CBW * Y); };
  std::unordered_map<int, int> cnt;
  for (int Z = 0; Z < N; Z++) for (int X = 0; X < N; X++) {
    int y = NONE, m = 0;
    for (int Y = NCY - 1; Y >= 0; Y--) { const int yc = CY_MIN + Y * 5; if (yc < HC) break; const int q = c.gc[cIdx(X, Y, Z)]; if (q) { y = yc + 4; m = q; break; } }   // 1 m cells over the band
    if (!c.lz.empty()) for (int sz = 0; sz < 5; sz++) for (int sx = 0; sx < 5; sx++) for (const Chunk::LzRun& r : c.lz[(X * 5 + sx) + CS * (Z * 5 + sz)]) {   // loose pieces (mountain skins)
      if (r.id >= c.b.size()) continue; const Block& b = c.b[r.id]; if (!b.m || b.k == 1 || b.hid) continue; if (r.y1 - 1 > y) { y = r.y1 - 1; m = b.m; } }
    if (y < HC) {   // the 20 cm band: the highest cells of this metre, the material most of them have
      int by = NONE, bm = 0;
      for (int yy = HC - 1; yy >= 0 && by == NONE; yy--) { cnt.clear(); int hit = 0;
        for (int sz = 0; sz < 5; sz++) for (int sx = 0; sx < 5; sx++) { const int v = c.g[(X * 5 + sx) + CS * ((Z * 5 + sz) + CS * yy)]; if (!v || v >= (int)c.b.size()) continue; const Block& b = c.b[v]; if (!b.m || b.k == 1 || b.hid) continue; hit++; cnt[b.m]++; }
        if (hit) { int bc = 0; for (auto& [k, n] : cnt) if (n > bc) { bc = n; bm = k; } by = yy; } }
      if (by != NONE && by > y) { y = by; m = bm; }
    }
    if (y == NONE) for (int Y = (0 - CY_MIN) / 5 - 1; Y >= 0; Y--) { const int q = c.gc[cIdx(X, Y, Z)]; if (q) { y = CY_MIN + Y * 5 + 4; m = q; break; } }   // under the band
    const int i = X + N * Z; hs[i] = y; ms[i] = m;
    if (y != NONE && y < WLc - 1 && !c.w.empty()) for (int yy = WLc - 1; yy > std::max(y, -1); yy--) if (c.w[(X * 5 + 2) + CS * ((Z * 5 + 2) + CS * yy)]) { ws[i] = yy; break; }
  }
  const int64_t rx = (int64_t)std::floor(c.cx / 16.0), rz = (int64_t)std::floor(c.cz / 16.0); const int64_t rk = rkey(rx, rz);
  Explored& e = exp_[rk]; if (e.day.empty()) { e.day.assign((size_t)TS * TS * 4, 0); e.topo.assign((size_t)TS * TS * 4, 0); e.mask.assign((size_t)TS * TS, 0); }
  const int px0 = (int)(c.cx - rx * 16) * 16, pz0 = (int)(c.cz - rz * 16) * 16; World& w = W.world();
  for (int Z = 0; Z < N; Z++) for (int X = 0; X < N; X++) {
    const int i = X + N * Z, y = hs[i], m = ms[i], wv = ws[i]; const size_t o = (size_t)(pz0 + Z) * TS + (px0 + X);
    if (y == NONE) { put(e.day, o, 8, 9, 11); put(e.topo, o, 8, 9, 11); e.mask[o] = 1; continue; }
    const int t0 = m > 0 && m < NMATS ? MATS[m].t0 : -1; std::array<float, 3> col = t0 >= 0 && t0 < (int)tileCol_.size() ? tileCol_[t0] : std::array<float, 3>{128, 128, 128};
    if (t0 == 0 || t0 == 13) { const double* tt = w.biomeTint(c.x0 + X * 5 + 2, c.z0 + Z * 5 + 2); col = {(float)(col[0] * tt[0]), (float)(col[1] * tt[1]), (float)(col[2] * tt[2])}; }
    const int yW = X > 0 ? hs[i - 1] : y, yN = Z > 0 ? hs[i - N] : y; const float f = 1 + std::clamp((float)(((y - (yW == NONE ? y : yW)) + (y - (yN == NONE ? y : yN)))) * .028f, -.3f, .22f);
    col = {col[0] * f, col[1] * f, col[2] * f};
    if (wv >= 0) { const float dep = (wv - y) * (float)C, k = std::min(.9f, .45f + dep * .07f); col = {col[0] * (1 - k) + 34 * k, col[1] * (1 - k) + 82 * k, col[2] * (1 - k) + 186 * k}; }
    put(e.day, o, col[0], col[1], col[2]);
    const double gsy = wv >= 0 ? wv : y, hm = gsy * C - WATER; std::array<float, 3> T;
    if (wv >= 0) { const float k = (float)std::min(1.0, (wv - y) * C / 10); T = {120 - 90 * k, 176 - 120 * k, 232 - 90 * k}; }
    else { T = topoCol(hm); const int gW = X > 0 ? (ws[i - 1] >= 0 ? ws[i - 1] : hs[i - 1]) : (int)gsy, gN = Z > 0 ? (ws[i - N] >= 0 ? ws[i - N] : hs[i - N]) : (int)gsy;
      const int bnd = (int)std::floor(hm / 2), bW = (int)std::floor((gW * C - WATER) / 2), bN = (int)std::floor((gN * C - WATER) / 2);
      if (bnd != bW || bnd != bN) { const float k = (bnd % 5 == 0 || bW % 5 == 0 || bN % 5 == 0) ? .45f : .68f; T = {T[0] * k, T[1] * k, T[2] * k}; } }
    put(e.topo, o, T[0], T[1], T[2]); e.mask[o] = 1;
  }
  expChanged_ = true;
  if (seenR_.insert(rk).second) { seenVer_++; if (!all_) for (auto& [k, t] : tiles_) if (t.level > 0) t.ver++; }
  auto it = tiles_.find(tkey(0, rx, rz)); if (it != tiles_.end()) it->second.ver++;
}

void WorldMap::tick(Chunks& W, float dt, bool all) {
  (void)dt;
  if (all != all_) { all_ = all; for (auto& [k, t] : tiles_) t.ver++; }
  int budget = 4;
  for (const Chunk* c : W.loaded()) { if (!c->gen || c->g.empty()) continue; const int64_t k = rkey(c->cx, c->cz); auto it = built_.find(k);
    if (it != built_.end() && it->second == c->meshV) continue; if (budget-- <= 0) break; built_[k] = c->meshV; buildChunk(W, *c); }
}

void WorldMap::uploads() {
  frame_++;
  std::vector<Done> got; { std::lock_guard<std::mutex> l(m_); got.swap(done_);
    // drop asks nobody looks at any more (the top level always stays)
    queue_.erase(std::remove_if(queue_.begin(), queue_.end(), [&](uint64_t k) { auto it = tiles_.find(k); if (it == tiles_.end()) return true;
      if (it->second.level != lmax_ && frame_ - it->second.used > 90) { it->second.asked = false; return true; } return false; }), queue_.end()); }
  for (auto& d : got) { auto it = tiles_.find(d.k); if (it == tiles_.end()) continue; Tile& t = it->second; t.day = std::move(d.day); t.topo = std::move(d.topo); t.ready = true; t.asked = false; t.ver++; }
  // memory stays bounded: old tiles nobody looks at go (their texture is kept for others)
  if (tiles_.size() > 700) { std::vector<uint64_t> drop; for (auto& [k, t] : tiles_) if (t.level != lmax_ && frame_ - t.used > 600 && !t.asked) drop.push_back(k);
    std::sort(drop.begin(), drop.end(), [&](uint64_t a, uint64_t b) { return tiles_[a].used < tiles_[b].used; });
    for (size_t i = 0; i < drop.size() && tiles_.size() > 500; i++) { dropTile(tiles_[drop[i]]); tiles_.erase(drop[i]); } }
}

// what a tile shows: the generator's ground, the explored blocks over it (level 0), dark where you haven't been (option)
void WorldMap::compose(const Tile& t, int mode, std::vector<uint8_t>& out) const {
  out.assign((size_t)TS * TS * 4, 0); const bool topo = mode == 3;
  struct Lore { int m; std::vector<uint8_t>& o; ~Lore() { if (m != 4) return;   // the old map: ink on parchment
      for (size_t i = 0; i < o.size() / 4; i++) { uint8_t* p = &o[i * 4]; const float l = (p[0] * .3f + p[1] * .59f + p[2] * .11f) / 255, sea = p[2] > p[0] + 25 && p[2] > p[1] ? 1.f : 0.f;
        const float r = sea ? 150 + 40 * l : 236 * (.62f + .38f * l), g = sea ? 128 + 34 * l : 214 * (.62f + .38f * l), b = sea ? 92 + 22 * l : 168 * (.62f + .38f * l); p[0] = (uint8_t)std::min(255.f, r); p[1] = (uint8_t)std::min(255.f, g); p[2] = (uint8_t)std::min(255.f, b); } } } lore{mode, out};
  const std::vector<uint8_t>* g = t.ready ? (topo ? &t.topo : &t.day) : nullptr;
  auto dark = [&](size_t i) { out[i * 4] = 26; out[i * 4 + 1] = 28; out[i * 4 + 2] = 34; out[i * 4 + 3] = 255; };
  if (t.level == 0) {
    auto it = exp_.find(rkey(t.tx, t.tz)); const Explored* e = it != exp_.end() ? &it->second : nullptr;
    for (size_t i = 0; i < (size_t)TS * TS; i++) {
      if (e && e->mask[i]) { const uint8_t* s = &(topo ? e->topo : e->day)[i * 4]; std::memcpy(&out[i * 4], s, 4); }
      else if (all_ && g) std::memcpy(&out[i * 4], &(*g)[i * 4], 4); else dark(i);
    }
    return;
  }
  if (all_) { if (g) out = *g; else for (size_t i = 0; i < (size_t)TS * TS; i++) dark(i); return; }
  for (size_t i = 0; i < (size_t)TS * TS; i++) dark(i);
  if (!g) return;
  const double p = (double)(1 << t.level), X0 = t.tx * TS * p, Z0 = t.tz * TS * p;
  for (int64_t k : seenR_) { const double rx = (double)(k >> 32) * TS, rz = (double)(int32_t)(k & 0xffffffff) * TS;
    const int i0 = std::max(0, (int)std::floor((rx - X0) / p)), i1 = std::min(TS - 1, (int)std::floor((rx + TS - 1 - X0) / p)), j0 = std::max(0, (int)std::floor((rz - Z0) / p)), j1 = std::min(TS - 1, (int)std::floor((rz + TS - 1 - Z0) / p));
    for (int j = j0; j <= j1; j++) for (int i = i0; i <= i1; i++) { const size_t o = (size_t)j * TS + i; std::memcpy(&out[o * 4], &(*g)[o * 4], 4); } }
}

// ---------------------------------------------------------------- drawing
void WorldMap::drawTiles(ImDrawList* dl, const std::vector<ImVec2>& clip, ImVec2 ctr, double cx, double cz, double ppm, int mode) {
  float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f; for (auto& v : clip) { bx0 = std::min(bx0, v.x); by0 = std::min(by0, v.y); bx1 = std::max(bx1, v.x); by1 = std::max(by1, v.y); }
  const double gx0 = cx + (bx0 - ctr.x) / ppm, gx1 = cx + (bx1 - ctr.x) / ppm, gz0 = cz + (by0 - ctr.y) / ppm, gz1 = cz + (by1 - ctr.y) / ppm;
  const int L = levelFor(ppm); const int tm = mode == 3 ? 3 : mode == 4 ? 4 : 1; static int budgetFrame = -1; static int budget = 0; if ((int)frame_ != budgetFrame) { budgetFrame = (int)frame_; budget = 6; }
  static std::vector<uint8_t> buf;
  auto ensure = [&](Tile& t) -> bool {   // its picture on the GPU (a few a frame); a stale one is still drawn meanwhile
    const bool has = t.ready || (t.level == 0 && exp_.count(rkey(t.tx, t.tz)));
    if (!has) return false;
    if (t.tex && t.texVer == t.ver && t.texMode == tm) return true;
    if (budget <= 0) return t.tex != 0;
    budget--; compose(t, tm, buf);
    if (!t.tex) { t.tex = takeTex(); if (!t.tex) { budget++; return false; } }   // from the pool
    up_(t.tex, buf.data(), TS, TS);
    t.texVer = t.ver; t.texMode = tm; return true;
  };
  const double tmL = (double)TS * (1 << L);
  const int64_t tx0 = std::max<int64_t>(0, (int64_t)std::floor(gx0 / tmL)), tx1 = std::min<int64_t>((int64_t)std::ceil(wx_ / tmL) - 1, (int64_t)std::floor(gx1 / tmL));
  const int64_t tz0 = std::max<int64_t>(0, (int64_t)std::floor(gz0 / tmL)), tz1 = std::min<int64_t>((int64_t)std::ceil(wz_ / tmL) - 1, (int64_t)std::floor(gz1 / tmL));
  if (tx1 - tx0 > 40 || tz1 - tz0 > 40) return;
  // nearest first, so what is around the middle comes first
  std::vector<std::pair<double, std::pair<int64_t, int64_t>>> list;
  for (int64_t tz = tz0; tz <= tz1; tz++) for (int64_t tx = tx0; tx <= tx1; tx++) { const double dx = (tx + .5) * tmL - cx, dz = (tz + .5) * tmL - cz; list.push_back({dx * dx + dz * dz, {tx, tz}}); }
  std::sort(list.begin(), list.end(), [](auto& a, auto& b) { return a.first < b.first; });
  // asks: the farthest first, so the middle (asked last) is drawn first; each tile's coarser parents before it
  for (auto it = list.rbegin(); it != list.rend(); ++it) want(tile(L, it->second.first, it->second.second));
  for (auto it = list.rbegin(); it != list.rend(); ++it) for (int L2 = L + 1; L2 <= std::min(lmax_, L + 3); L2++) { const double tm2 = (double)TS * (1 << L2);
    want(tile(L2, (int64_t)std::floor(it->second.first * tmL / tm2), (int64_t)std::floor(it->second.second * tmL / tm2))); }
  const double spp = tmL * ppm / TS;   // screen pixels per tile pixel at this level
  for (auto& [d, q] : list) {
    const int64_t tx = q.first, tz = q.second; Tile& t = tile(L, tx, tz);
    const double X0 = tx * tmL, Z0 = tz * tmL;
    const ImVec2 a((float)(ctr.x + (X0 - cx) * ppm), (float)(ctr.y + (Z0 - cz) * ppm)), b((float)(ctr.x + (X0 + tmL - cx) * ppm), (float)(ctr.y + (Z0 + tmL - cz) * ppm));
    const bool ok = ensure(t);
    if (!ok || t.shown < 1) {   // until it is ready (and while it fades in): the coarser tile under it, smooth, never blocks
      for (int L2 = L + 1; L2 <= lmax_; L2++) {
        const double tm2 = (double)TS * (1 << L2); const int64_t px = (int64_t)std::floor(X0 / tm2), pz = (int64_t)std::floor(Z0 / tm2);
        auto f = tiles_.find(tkey(L2, px, pz)); if (f == tiles_.end()) continue;
        Tile& p = f->second; p.used = frame_; if (!ensure(p)) continue;
        const ImVec2 uv0((float)((X0 - px * tm2) / tm2), (float)((Z0 - pz * tm2) / tm2)), uv1((float)((X0 + tmL - px * tm2) / tm2), (float)((Z0 + tmL - pz * tm2) / tm2));
        imageClipped(dl, smoothTex(p.tex), a, b, uv0, uv1, clip); break;
      }
    }
    if (ok) { if (t.shownFrame != frame_) { t.shownFrame = frame_; t.shown = std::min(1.f, t.shown + std::max(.06f, ImGui::GetIO().DeltaTime * 5)); }
      const uint64_t tx2 = (L == 0 && spp >= 1.5) ? t.tex : smoothTex(t.tex);   // whole blocks sharp when zoomed in, smooth otherwise
      imageClipped(dl, tx2, a, b, {0, 0}, {1, 1}, clip, IM_COL32(255, 255, 255, (int)(255 * t.shown))); }
  }
}

void WorldMap::drawMarks(ImDrawList* dl, ImVec2 c0, ImVec2 c1, ImVec2 ctr, double cx, double cz, double ppm, const Me& me, bool mini, bool round) {
  const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); ImFont* bf = bodyFont();
  const float w = c1.x - c0.x, h = c1.y - c0.y;
  for (auto& p : wps) { if (!p.on) continue; float px = (float)(ctr.x + (p.x - cx) * ppm), pz = (float)(ctr.y + (p.z - cz) * ppm); bool out = false; const float m = (mini ? 7 : 9) * u;
    if (px < c0.x + m || pz < c0.y + m || px > c1.x - m || pz > c1.y - m) {
      if (!mini) { if (px < c0.x - 30 || pz < c0.y - 30 || px > c1.x + 30 || pz > c1.y + 30) continue; }
      else { out = true; const float dx = px - ctr.x, dz = pz - ctr.y;
        if (round) { const float Ln = std::max(1e-3f, std::hypot(dx, dz)); px = ctr.x + dx / Ln * (w / 2 - m); pz = ctr.y + dz / Ln * (h / 2 - m); }
        else { const float k = std::min((w / 2 - m) / std::max(1e-6f, std::fabs(dx)), (h / 2 - m) / std::max(1e-6f, std::fabs(dz))); px = ctr.x + dx * k; pz = ctr.y + dz * k; } } }
    const float s = (out ? 4.5f : 6.f) * u; const ImVec2 q[4] = {{px, pz - s * 1.41f}, {px + s * 1.41f, pz}, {px, pz + s * 1.41f}, {px - s * 1.41f, pz}};
    dl->AddQuadFilled(q[0], q[1], q[2], q[3], p.col); dl->AddQuad(q[0], q[1], q[2], q[3], IM_COL32(0, 0, 0, 255), 1.6f * u);
    if (!mini) txt(dl, bf, 12 * u, {px, pz - 12 * u - 14 * u}, IM_COL32(255, 255, 255, 255), p.name, .5f);
  }
  // you: the original's white arrow with the red inside
  const ImVec2 me2((float)(ctr.x + (me.x - cx) * ppm), (float)(ctr.y + (me.z - cz) * ppm)); const float k = (mini ? .85f : 1.1f) * u, fx = (float)-std::sin(me.yaw), fz = (float)-std::cos(me.yaw);
  auto Rp = [&](float x, float y) {   // local x right, y down; the arrow points to -y (forward)
     return ImVec2(me2.x + (x * -fz + (-y) * fx) * k, me2.y + (x * fx + (-y) * fz) * k); };
  const ImVec2 A[4] = {Rp(0, -10), Rp(7, 8), Rp(0, 4), Rp(-7, 8)};
  dl->AddTriangleFilled(A[0], A[1], A[2], IM_COL32(255, 255, 255, 255)); dl->AddTriangleFilled(A[0], A[2], A[3], IM_COL32(255, 255, 255, 255));
  dl->AddPolyline(A, 4, IM_COL32(0, 0, 0, 255), ImDrawFlags_Closed, 2 * u);
  const ImVec2 B[3] = {Rp(0, -7), Rp(4.5f, 5.5f), Rp(0, 2.6f)}; dl->AddTriangleFilled(B[0], B[1], B[2], IM_COL32(232, 66, 63, 255));
}

void WorldMap::openMap(const Me& me) { open = true; follow_ = true; cx_ = tcx_ = me.x; cz_ = tcz_ = me.z; tppm_ = ppm_; ctx_ = false; panel_ = 0; drag_ = false; }

bool WorldMap::drawFull(ImDrawList* dl, ImVec2 disp, const Me& me, float dt, Settings& set, const std::function<void(double, double)>& teleport) {
  (void)dt; if (!open) return false;
  ImGuiIO& io = ImGui::GetIO(); const float u = std::max(.7f, disp.y / 900.f); ImFont* bf = bodyFont(); ImFont* df = displayFont(); bool changed = false;
  const float barH = 52 * u, infoH = 32 * u; const ImVec2 a0(0, barH), a1(disp.x, disp.y - infoH), ctr((a0.x + a1.x) / 2, (a0.y + a1.y) / 2);
  const float aw = a1.x - a0.x, ah = a1.y - a0.y;
  const double minPpm = std::min(aw / wx_, ah / wz_) * .9;
  const float panW = 340 * u; const ImVec2 pa(a1.x - panW - 10 * u, a0.y + 10 * u), pb(a1.x - 10 * u, a1.y - 10 * u);
  const ImVec2 ca(ctxAt_), cb(ctxAt_.x + 230 * u, ctxAt_.y + (teleport && me.creative ? 112 : 80) * u);
  const bool overUi = io.MousePos.y < a0.y || io.MousePos.y > a1.y || (panel_ && hover(pa, pb)) || (ctx_ && hover(ca, cb));
  auto at = [&](ImVec2 s) { return std::pair<double, double>(cx_ + (s.x - ctr.x) / ppm_, cz_ + (s.y - ctr.y) / ppm_); };
  const bool earth = cfg_.earthN == 2 && !countries_.empty(); if (earth && !countriesPlaced_) placeCountries();
  if (v3d_) {
    // the 3D view: the renderer draws the world from the map's camera; drag moves, right drag turns, the wheel goes nearer / further
    if (!overUi && io.MouseWheel != 0) { dist3_ *= std::pow(.85, io.MouseWheel); if (dist3_ > max3_) { v3d_ = false; ppm_ = tppm_ = 32; tcx_ = cx_; tcz_ = cz_; } dist3_ = std::clamp(dist3_, 6.0, max3_); }   // further than the blocks' full quality: back to the map
    if (!overUi && ImGui::IsMouseClicked(0)) { drag_ = true; dragAt_ = io.MousePos; dcx_ = cx_; dcz_ = cz_; moved_ = 0; ctx_ = false; }
    if (!overUi && (ImGui::IsMouseClicked(1) || ImGui::IsMouseClicked(2))) { rot_ = true; rotAt_ = io.MousePos; ryaw_ = yaw3_; rpitch_ = pitch3_; }
    if (drag_) { const float dx = io.MousePos.x - dragAt_.x, dy = io.MousePos.y - dragAt_.y; moved_ = std::max(moved_, std::hypot(dx, dy));
      if (moved_ > 3) { follow_ = false; const double k = dist3_ / ah * 1.4, sy = std::sin(yaw3_), cy = std::cos(yaw3_);
        cx_ = tcx_ = dcx_ - (dx * cy + dy * sy) * k; cz_ = tcz_ = dcz_ - (-dx * sy + dy * cy) * k; }
      if (!io.MouseDown[0]) drag_ = false; }
    if (rot_) { yaw3_ = ryaw_ - (io.MousePos.x - rotAt_.x) * .006; pitch3_ = std::clamp(rpitch_ + (io.MousePos.y - rotAt_.y) * .005, .2, 1.5); if (!io.MouseDown[1] && !io.MouseDown[2]) rot_ = false; }
  } else {
  // zoom: the original's steps (whole pixels per block), further out down to the whole world (the Earth: a globe), right in the 3D view.
  // The view glides to where the wheel asked (smooth, never a jump).
  const bool globeOn = earth && set.mapGlobe;   // like Apple's map: a globe from far, flat close up (option: always flat)
  const double minP = globeOn ? ah * .28 / eqe::R : minPpm; if (tppm_ < minP) tppm_ = minP;
  if (!overUi && io.MouseWheel != 0) {
    const int dir = io.MouseWheel > 0 ? 1 : -1; double n = tppm_;
    if (dir > 0 && tppm_ >= 32 - 1e-9) { v3d_ = true; dist3_ = std::clamp(ah / ppm_ * 1.1, 10.0, max3_ * .8); yaw3_ = 0; pitch3_ = 1.2; const auto [gx, gz] = at(io.MousePos); if (!follow_ || std::hypot(io.MousePos.x - ctr.x, io.MousePos.y - ctr.y) > 2) { cx_ = tcx_ = gx; cz_ = tcz_ = gz; follow_ = false; } }
    else {
      if (dir > 0) { if (tppm_ < .25 - 1e-9) n = std::min(.25, tppm_ * 2); else { for (double z : JM_Z) if (z > tppm_ + 1e-9) { n = z; break; } } }
      else { if (tppm_ <= .25 + 1e-9) n = std::max(minP, tppm_ / 2); else { for (int k2 = 11; k2 >= 0; k2--) if (JM_Z[k2] < tppm_ - 1e-9) { n = JM_Z[k2]; break; } } }
      if (!globe_) { const auto [gx, gz] = at(io.MousePos); if (std::fabs(io.MousePos.x - ctr.x) > 2 || std::fabs(io.MousePos.y - ctr.y) > 2) follow_ = false;   // the point under the mouse stays under it
        if (!follow_) { tcx_ = gx - (io.MousePos.x - ctr.x) / n; tcz_ = gz - (io.MousePos.y - ctr.y) / n; } }
      tppm_ = n; }
  }
  // drag to move (on the globe: turn it); a right click without moving opens the menu
  for (int bnum = 0; bnum < 3; bnum++) if (!overUi && ImGui::IsMouseClicked(bnum)) { drag_ = true; dragAt_ = io.MousePos; dcx_ = cx_; dcz_ = cz_; moved_ = 0; if (bnum == 0) ctx_ = false;
    if (globe_) lonLat(cx_, cz_, dlon_, dlat_); }
  if (drag_) { const float d = std::hypot(io.MousePos.x - dragAt_.x, io.MousePos.y - dragAt_.y); moved_ = std::max(moved_, d);
    if (moved_ > 4) { follow_ = false;
      if (globe_) { const double gr = ppm_ * eqe::R; double lo = dlon_ - (io.MousePos.x - dragAt_.x) / gr * 180 / eqe::PI, la = std::clamp(dlat_ + (io.MousePos.y - dragAt_.y) / gr * 180 / eqe::PI, -85.0, 85.0);
        lo = std::fmod(lo + 540.0, 360.0) - 180; eqe::fwd(lo, la, cx_, cz_); }
      else { cx_ = dcx_ - (io.MousePos.x - dragAt_.x) / ppm_; cz_ = dcz_ - (io.MousePos.y - dragAt_.y) / ppm_; }
      tcx_ = cx_; tcz_ = cz_; }
    if (!io.MouseDown[0] && !io.MouseDown[1] && !io.MouseDown[2]) { drag_ = false; if (moved_ < 6 && ImGui::IsMouseReleased(1) && !globe_) { ctx_ = true; ctxAt_ = io.MousePos; const auto [gx, gz] = at(io.MousePos); ctxX_ = gx; ctxZ_ = gz; } } }
  if (follow_) { tcx_ = me.x; tcz_ = me.z; }
  { const double kk = 1 - std::exp(-std::min(dt, .1f) * 12.0); ppm_ = std::exp(std::log(ppm_) + (std::log(tppm_) - std::log(ppm_)) * kk);
    if (!drag_) { cx_ += (tcx_ - cx_) * kk; cz_ += (tcz_ - cz_) * kk; if (std::fabs(tppm_ - ppm_) < tppm_ * 1e-4) ppm_ = tppm_; } }
  globe_ = globeOn && ppm_ * eqe::R < ah * .8;
  }
  cx_ = std::clamp(cx_, 0.0, wx_); cz_ = std::clamp(cz_, 0.0, wz_);
  const int mode = mode_ == 0 ? 1 : mode_;
  int hoverC = -1;
  if (!v3d_) {
  // the map
  if (globe_) { dl->AddRectFilled({0, 0}, disp, IM_COL32(6, 8, 14, 255)); dl->PushClipRect(a0, a1, true); drawGlobe(dl, ctr, mode, me); dl->PopClipRect(); }
  else {
  dl->AddRectFilled({0, 0}, disp, mode == 4 ? IM_COL32(150, 128, 92, 255) : cfg_.earthN ? IM_COL32(30, 72, 170, 255) : IM_COL32(8, 9, 11, 255));
  drawTiles(dl, rectPoly(a0, a1), ctr, cx_, cz_, ppm_, mode);
  dl->PushClipRect(a0, a1, true);
  if (mode == 2) dl->AddRectFilled(a0, a1, IM_COL32(3, 6, 26, 163));
  if (grid_) { const double gx0 = cx_ - aw / 2 / ppm_, gx1 = cx_ + aw / 2 / ppm_, gz0 = cz_ - ah / 2 / ppm_, gz1 = cz_ + ah / 2 / ppm_;
    if (16 * ppm_ >= 14) { for (double g = std::ceil(gx0 / 16) * 16; g <= gx1; g += 16) { const float p = std::round((float)(ctr.x + (g - cx_) * ppm_)) + .5f; dl->AddLine({p, a0.y}, {p, a1.y}, IM_COL32(255, 255, 255, 23)); }
      for (double g = std::ceil(gz0 / 16) * 16; g <= gz1; g += 16) { const float p = std::round((float)(ctr.y + (g - cz_) * ppm_)) + .5f; dl->AddLine({a0.x, p}, {a1.x, p}, IM_COL32(255, 255, 255, 23)); } }
    if (ppm_ >= 10) { for (double g = std::ceil(gx0); g <= gx1; g += 1) { const float p = std::round((float)(ctr.x + (g - cx_) * ppm_)) + .5f; dl->AddLine({p, a0.y}, {p, a1.y}, IM_COL32(0, 0, 0, 36)); }
      for (double g = std::ceil(gz0); g <= gz1; g += 1) { const float p = std::round((float)(ctr.y + (g - cz_) * ppm_)) + .5f; dl->AddLine({a0.x, p}, {a1.x, p}, IM_COL32(0, 0, 0, 36)); } } }
  if (earth && !overUi && hover(a0, a1)) { const auto [hx, hz] = at(io.MousePos); hoverC = countryAt(hx, hz); }
  if (earth && (borders_ || mode == 4)) drawCountries(dl, a0, a1, ctr, mode == 4, hoverC);
  drawMarks(dl, a0, a1, ctr, cx_, cz_, ppm_, me, false, false);
  dl->PopClipRect();
  }
  } else {
    // 3D: only the marks over the world the renderer drew
    dl->PushClipRect(a0, a1, true);
    if (proj_) { ImVec2 q;
      for (auto& p : wps) if (p.on && proj_(p.x, p.y + 1.5, p.z, q)) { const float s2 = 7 * u; const ImVec2 d[4] = {{q.x, q.y - s2}, {q.x + s2, q.y}, {q.x, q.y + s2}, {q.x - s2, q.y}}; dl->AddQuadFilled(d[0], d[1], d[2], d[3], p.col); dl->AddQuad(d[0], d[1], d[2], d[3], IM_COL32(0, 0, 0, 255), 1.5f * u); txt(dl, bf, 13 * u, {q.x, q.y - 28 * u}, IM_COL32(255, 255, 255, 255), p.name, .5f); }
      if (proj_(me.x, me.y + 2.2, me.z, q)) { dl->AddCircleFilled(q, 7 * u, IM_COL32(232, 66, 63, 255)); dl->AddCircle(q, 7 * u, IM_COL32(255, 255, 255, 255), 0, 2 * u); txt(dl, bf, 12 * u, {q.x, q.y - 26 * u}, IM_COL32(255, 255, 255, 255), "أنت", .5f); } }
    dl->PopClipRect();
  }
  auto disp2 = [&](double gx, double gz) { return where(gx, gz); };
  // the distortion here (the Earth world is laid out on an equal-area projection: areas are real; the angles bend a little away from the middle)
  if (earth && !v3d_ && !globe_) { double ar = 0, an = 0; distortion(cx_, cz_, ar, an); char b[128]; std::snprintf(b, sizeof b, "التشويه هنا: المساحة %.1f%% · الزوايا %.1f°", ar, an);
    const float w = txtW(bf, 13 * u, b) + 20 * u, x1 = a1.x - 14 * u - (panel_ ? panW + 10 * u : 0); dl->AddRectFilled({x1 - w, a1.y - 40 * u}, {x1, a1.y - 14 * u}, IM_COL32(0, 0, 0, 150), 4 * u);
    txt(dl, bf, 13 * u, {x1 - 10 * u, a1.y - 37 * u}, IM_COL32(255, 255, 255, 255), b, 1, false); }
  if (v3d_) txt(dl, bf, 14 * u, {a0.x + 16 * u, a1.y - 34 * u}, IM_COL32(255, 255, 255, 255), "3D · اسحب للتحريك · كلك يمين واسحب للف · العجلة قرّب وبعّد", 0);
  // the scale
  if (!v3d_ && !globe_) { const double target = aw * .16 / ppm_; const double nice[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000, 2000000, 5000000, 10000000};
    double nv = 10000000; for (double v : nice) if (v >= target) { nv = v; break; } const float bl = (float)(nv * ppm_); const float x0 = a0.x + 14 * u, y0 = a1.y - 46 * u;
    dl->AddRectFilled({x0, y0}, {x0 + bl + 16 * u, y0 + 26 * u}, IM_COL32(0, 0, 0, 140)); dl->AddRectFilled({x0 + 8 * u, y0 + 18 * u}, {x0 + 8 * u + bl, y0 + 21 * u}, IM_COL32(255, 255, 255, 255));
    dl->AddRectFilled({x0 + 8 * u, y0 + 12 * u}, {x0 + 10 * u, y0 + 21 * u}, IM_COL32(255, 255, 255, 255)); dl->AddRectFilled({x0 + 6 * u + bl, y0 + 12 * u}, {x0 + 8 * u + bl, y0 + 21 * u}, IM_COL32(255, 255, 255, 255));
    char b[32]; if (nv >= 1000) std::snprintf(b, sizeof b, "%g كم", nv / 1000); else std::snprintf(b, sizeof b, "%g م", nv); txt(dl, bf, 11 * u, {x0 + 8 * u + bl / 2, y0 + 1 * u}, IM_COL32(255, 255, 255, 255), b, .5f, false); }
  // the top bar
  dl->AddRectFilled({0, 0}, {disp.x, barH}, IM_COL32(20, 22, 26, 255)); dl->AddLine({0, barH}, {disp.x, barH}, IM_COL32(0, 0, 0, 255), 2 * u);
  txt(dl, df, 24 * u, {disp.x - 18 * u, 12 * u}, IM_COL32(255, 222, 40, 255), "الخريطة", 1);
  { float x = disp.x - 18 * u - txtW(df, 24 * u, "الخريطة") - 24 * u; const float y0 = 10 * u, y1 = barH - 10 * u;
    auto B = [&](const std::string& s, bool on) { const float w = txtW(bf, 14 * u, s) + 24 * u; const bool c = btn(dl, {x - w, y0}, {x, y1}, s, on, u); x -= w + 6 * u; return c; };
    static const char* MN[5] = {"تلقائي", "نهار", "ليل", "تضاريس", "قديمة"}; for (int i = 0; i < 5; i++) if (B(MN[i], mode_ == i)) mode_ = i;
    x -= 12 * u; if (B("تتبعني", follow_)) follow_ = !follow_; if (B("الشبكة", grid_)) grid_ = !grid_;
    if (B("3D", v3d_)) { v3d_ = !v3d_; if (v3d_) { dist3_ = std::clamp(ah / ppm_ * 1.1, 10.0, max3_ * .8); pitch3_ = 1.2; yaw3_ = 0; } else { ppm_ = tppm_ = std::max(ppm_, 8.0); tcx_ = cx_; tcz_ = cz_; } }
    if (earth) { x -= 12 * u; if (B("الحدود", borders_)) borders_ = !borders_; if (B(set.mapGlobe ? "كروية" : "مسطحة", set.mapGlobe)) { set.mapGlobe = !set.mapGlobe; changed = true; } }
    x -= 12 * u; if (B("نقاط الطريق", panel_ == 2)) panel_ = panel_ == 2 ? 0 : 2; if (B("الإعدادات", panel_ == 1)) panel_ = panel_ == 1 ? 0 : 1;
    if (btn(dl, {12 * u, y0}, {12 * u + 110 * u, y1}, "إغلاق (M)", false, u)) closeMap(); }
  // the info line
  dl->AddRectFilled({0, a1.y}, disp, IM_COL32(20, 22, 26, 255));
  { char zb[64]; if (ppm_ >= 1) std::snprintf(zb, sizeof zb, "%s بكسل لكل بلوكة", (ppm_ < 10 ? std::to_string((int)std::lround(ppm_ * 10) / 10.0).substr(0, 3) : std::to_string((int)ppm_)).c_str()); else std::snprintf(zb, sizeof zb, "بلوكة كل %.3g بكسل", 1 / ppm_);
    char yb[32]; std::snprintf(yb, sizeof yb, "%d", (int)std::lround(me.y - WATER));
    std::string s = "أنت: " + disp2(me.x, me.z) + " · Y " + yb + "   ·   " + zb;
    if (!overUi && !v3d_ && hover(a0, a1)) { const auto [hx, hz] = at(io.MousePos); char cb2[64]; std::snprintf(cb2, sizeof cb2, "%lld, %lld", (long long)std::floor(hx / 16), (long long)std::floor(hz / 16));
      s += "   |   " + disp2(hx, hz) + " · شنك " + cb2;
      if (hoverC >= 0) { char ab[64]; std::snprintf(ab, sizeof ab, "%.0f", countries_[hoverC].area); std::string a = ab; for (int k = (int)a.size() - 3; k > 0; k -= 3) a.insert((size_t)k, ","); s += " · " + countries_[hoverC].name + " (" + a + " كم²)"; } }
    txt(dl, bf, 14 * u, {disp.x / 2, a1.y + 7 * u}, IM_COL32(230, 230, 230, 255), s, .5f, false); }
  // the side panel: options / waypoints
  if (panel_) {
    dl->AddRectFilled(pa, pb, IM_COL32(16, 18, 22, 240), 8 * u); dl->AddRect(pa, pb, IM_COL32(0, 0, 0, 255), 8 * u, 0, 2 * u);
    float y = pa.y + 14 * u; const float x1 = pb.x - 14 * u, x0 = pa.x + 14 * u;
    auto label = [&](const std::string& s) { txt(dl, bf, 14 * u, {x1, y}, IM_COL32(220, 220, 220, 255), s, 1, false); y += 22 * u; };
    auto chips = [&](const std::vector<std::string>& o, int cur) { int r = cur; const float w = (x1 - x0 - 6 * u * (o.size() - 1)) / o.size(); float x = x1;
      for (size_t i = 0; i < o.size(); i++) { if (btn(dl, {x - w, y}, {x, y + 30 * u}, o[i], (int)i == cur, u)) r = (int)i; x -= w + 6 * u; } y += 40 * u; if (r != cur) changed = true; return r; };
    if (panel_ == 1) {
      txt(dl, df, 20 * u, {x1, y}, IM_COL32(255, 222, 40, 255), "إعدادات الخريطة", 1); y += 34 * u;
      label("الخريطة تكشف"); set.mapAll = chips({"العالم كامل", "الأماكن اللي رحتها"}, set.mapAll ? 0 : 1) == 0;
      if (earth) { label("شكل خريطة الأرض"); set.mapGlobe = chips({"كروية من بعيد", "مسطحة دايم"}, set.mapGlobe ? 0 : 1) == 0; }
      label("الخريطة الصغيرة"); set.mapMini = chips({"ظاهرة", "مخفية"}, set.mapMini ? 0 : 1) == 0;
      label("الشكل"); set.mapRound = chips({"مربع", "دائري"}, set.mapRound ? 1 : 0) == 1;
      label("الحجم"); set.mapSize = chips({"صغير", "وسط", "كبير"}, std::clamp(set.mapSize, 1, 3) - 1) + 1;
      label("تقريب الصغيرة (بكسل لكل بلوكة)"); { static const int Z[6] = {1, 2, 3, 4, 6, 8}; int cur = 3; for (int i = 0; i < 6; i++) if (Z[i] == set.mapZoom) cur = i; set.mapZoom = Z[chips({"1", "2", "3", "4", "6", "8"}, cur)]; }
      label("أشعة نقاط الطريق في العالم"); set.mapBeams = chips({"تشتغل", "طافية"}, set.mapBeams ? 0 : 1) == 0;
      txt(dl, bf, 12 * u, {x1, y}, IM_COL32(190, 190, 190, 255), "الاختصارات: M أو J الخريطة · \\ إظهار الصغيرة", 1, false); y += 18 * u;
      txt(dl, bf, 12 * u, {x1, y}, IM_COL32(190, 190, 190, 255), "[ و ] تقريبها · B نقطة طريق · اسحب للتحريك", 1, false);
    } else {
      txt(dl, df, 20 * u, {x1, y}, IM_COL32(255, 222, 40, 255), "نقاط الطريق", 1); y += 34 * u;
      if (btn(dl, {x0, y}, {x1, y + 34 * u}, "+ نقطة في مكاني", false, u)) addWaypoint(me.x, me.z, me.y); y += 46 * u;
      int del = -1;
      for (size_t i = 0; i < wps.size() && y < pb.y - 40 * u; i++) { Waypoint& p = wps[i];
        const ImVec2 r0(x0, y), r1(x1, y + 44 * u); dl->AddRectFilled(r0, r1, IM_COL32(30, 32, 38, 255), 6 * u);
        const ImVec2 s0(x1 - 30 * u, y + 9 * u), s1(x1 - 4 * u, y + 35 * u); dl->AddRectFilled(s0, s1, p.col, 4 * u); dl->AddRect(s0, s1, IM_COL32(0, 0, 0, 255), 4 * u, 0, 1.5f * u);
        if (hover(s0, s1) && ImGui::IsMouseClicked(0)) { size_t k = 0; while (k < 10 && WPCOL[k] != p.col) k++; p.col = WPCOL[(k + 1) % 10]; }
        char db[48]; const double dd = std::hypot(p.x - me.x, p.z - me.z); if (dd >= 1000) std::snprintf(db, sizeof db, "%.1f كم", dd / 1000); else std::snprintf(db, sizeof db, "%.0f م", dd);
        txt(dl, bf, 14 * u, {x1 - 38 * u, y + 4 * u}, IM_COL32(255, 255, 255, 255), p.name, 1, false); txt(dl, bf, 11 * u, {x1 - 38 * u, y + 24 * u}, IM_COL32(180, 180, 180, 255), disp2(p.x, p.z) + " · " + db, 1, false);
        float bx = x0; auto sb = [&](const std::string& s, bool on) { const float w = txtW(bf, 14 * u, s) + 16 * u; const bool c = btn(dl, {bx, y + 8 * u}, {bx + w, y + 36 * u}, s, on, u); bx += w + 4 * u; return c; };
        if (sb("حذف", false)) del = (int)i;
        if (sb(p.on ? "ظاهرة" : "مخفية", p.on)) p.on = !p.on;
        if (sb("ورّني", false)) { follow_ = false; tcx_ = p.x; tcz_ = p.z; tppm_ = std::max(tppm_, 1.0); }
        if (teleport && me.creative && sb("انتقل", false)) { teleport(p.x, p.z); closeMap(); return changed; }
        y += 50 * u; }
      if (del >= 0) wps.erase(wps.begin() + del);
      if (wps.empty()) txt(dl, bf, 13 * u, {x1, y}, IM_COL32(180, 180, 180, 255), "ما فيه نقاط. اضغط B في اللعب أو كلك يمين على الخريطة", 1, false);
    }
  }
  // the right-click menu
  if (ctx_) {
    dl->AddRectFilled(ca, cb, IM_COL32(20, 22, 26, 250), 6 * u); dl->AddRect(ca, cb, IM_COL32(0, 0, 0, 255), 6 * u, 0, 2 * u);
    float y = ca.y + 8 * u; txt(dl, bf, 12 * u, {cb.x - 10 * u, y}, IM_COL32(190, 190, 190, 255), disp2(ctxX_, ctxZ_), 1, false); y += 22 * u;
    if (btn(dl, {ca.x + 8 * u, y}, {cb.x - 8 * u, y + 28 * u}, "⚑ نقطة طريق هنا", false, u)) { addWaypoint(ctxX_, ctxZ_, me.y); ctx_ = false; panel_ = 2; } y += 32 * u;
    if (teleport && me.creative && btn(dl, {ca.x + 8 * u, y}, {cb.x - 8 * u, y + 28 * u}, "➜ انتقال هنا", false, u)) { ctx_ = false; teleport(ctxX_, ctxZ_); closeMap(); }
  }
  return changed;
}


// ---------------------------------------------------------------- textures, places, countries, distortion, the 3D camera
uint64_t WorldMap::smoothTex(uint64_t t) {
  if (!al_) return t; auto it = smooth_.find(t); if (it != smooth_.end()) return it->second; const uint64_t s2 = al_(t); smooth_[t] = s2 ? s2 : t; return smooth_[t];
}
uint64_t WorldMap::takeTex() {
  if (!freeTex_.empty()) { const uint64_t t = freeTex_.back(); freeTex_.pop_back(); return t; }
  if (texCount_ < MAXTEX) { std::vector<uint8_t> z((size_t)TS * TS * 4, 0); texCount_++; return mk_(z.data(), TS, TS); }
  Tile* old = nullptr; for (auto& [k, o] : tiles_) if (o.tex && frame_ - o.used > 1 && (!old || o.used < old->used)) old = &o;   // the one nobody looked at for longest
  if (!old) return 0; const uint64_t t = old->tex; old->tex = 0; old->texVer = -1; old->shown = 0; return t;
}
bool WorldMap::lonLat(double x, double z, double& lon, double& lat) const {
  if (cfg_.earthN == 2) return eqe::inv(x, z, lon, lat);
  if (cfg_.earthN == 1) { lon = x / 111319.49 - 180; lat = 90 - z / 111132.95; return true; }
  return false;
}
std::string WorldMap::where(double x, double z) const {
  char b[96]; double lon, lat;
  if (cfg_.earthN) { if (!lonLat(x, z, lon, lat)) return "خارج الأرض"; std::snprintf(b, sizeof b, "%.4f°%s %.4f°%s", std::fabs(lat), lat >= 0 ? "N" : "S", std::fabs(lon), lon >= 0 ? "E" : "W"); }
  else std::snprintf(b, sizeof b, "%.0f, %.0f", std::floor(x - cfg_.spx), std::floor(z - cfg_.spz));
  return b;
}
void WorldMap::loadCountries(const std::string& file) {
  std::ifstream f(file, std::ios::binary); if (!f) return; std::string d((std::istreambuf_iterator<char>(f)), {}); if (d.size() < 8 || d.compare(0, 4, "BCTY")) return;
  size_t p = 4; auto rd = [&](void* o, size_t n) { if (p + n > d.size()) return false; std::memcpy(o, d.data() + p, n); p += n; return true; };
  uint32_t n = 0; rd(&n, 4); countries_.clear();
  for (uint32_t i = 0; i < n; i++) { Country c; uint16_t nl = 0; if (!rd(&nl, 2) || p + nl > d.size()) break; c.name.assign(d.data() + p, nl); p += nl; float a = 0; uint32_t nr = 0; rd(&a, 4); rd(&nr, 4); c.area = a;
    double sx = 0, sy = 0, sz = 0;
    for (uint32_t r = 0; r < nr; r++) { uint8_t outer = 0; uint32_t np = 0; rd(&outer, 1); rd(&np, 4); std::vector<std::array<float, 2>> ring(np); if (!rd(ring.data(), (size_t)np * 8)) return;
      if (outer) for (auto& q : ring) { const double lo = q[0] * eqe::PI / 180, la = q[1] * eqe::PI / 180; sx += std::cos(la) * std::cos(lo); sy += std::cos(la) * std::sin(lo); sz += std::sin(la); }
      c.ll.push_back(std::move(ring)); }
    c.lon0 = std::atan2(sy, sx) * 180 / eqe::PI; c.lat0 = std::atan2(sz, std::hypot(sx, sy)) * 180 / eqe::PI;
    countries_.push_back(std::move(c)); }
  countriesPlaced_ = false;
}
void WorldMap::placeCountries() {
  countriesPlaced_ = true; const double W = eqe::width();
  for (Country& c : countries_) { c.w.clear(); c.bx0 = c.bz0 = 1e18; c.bx1 = c.bz1 = -1e18; double best = -1;
    for (auto& ring : c.ll) { std::vector<std::array<double, 2>> w(ring.size()); double A = 0, gx = 0, gz = 0;
      for (size_t i = 0; i < ring.size(); i++) { eqe::fwd(ring[i][0], ring[i][1], w[i][0], w[i][1]); c.bx0 = std::min(c.bx0, w[i][0]); c.bx1 = std::max(c.bx1, w[i][0]); c.bz0 = std::min(c.bz0, w[i][1]); c.bz1 = std::max(c.bz1, w[i][1]); }
      bool wraps = false; for (size_t i = 0; i + 1 < w.size(); i++) if (std::fabs(w[i + 1][0] - w[i][0]) > W / 2) wraps = true;
      if (!wraps) for (size_t i = 0; i + 1 < w.size(); i++) { const double cr = w[i][0] * w[i + 1][1] - w[i + 1][0] * w[i][1]; A += cr; gx += (w[i][0] + w[i + 1][0]) * cr; gz += (w[i][1] + w[i + 1][1]) * cr; }
      if (std::fabs(A) > best && A != 0) { best = std::fabs(A); c.lx = gx / (3 * A); c.lz = gz / (3 * A); }
      c.w.push_back(std::move(w)); }
    if (best < 0) { c.lx = (c.bx0 + c.bx1) / 2; c.lz = (c.bz0 + c.bz1) / 2; } }
}
int WorldMap::countryAt(double x, double z) const {
  for (size_t i = 0; i < countries_.size(); i++) { const Country& c = countries_[i]; if (x < c.bx0 || x > c.bx1 || z < c.bz0 || z > c.bz1) continue; bool in = false;
    for (auto& w : c.w) for (size_t a = 0, b = w.size() - 1; a < w.size(); b = a++) if (((w[a][1] > z) != (w[b][1] > z)) && x < (w[b][0] - w[a][0]) * (z - w[a][1]) / (w[b][1] - w[a][1]) + w[a][0]) in = !in;
    if (in) return (int)i; }
  return -1;
}
void WorldMap::drawCountries(ImDrawList* dl, ImVec2 a0, ImVec2 a1, ImVec2 ctr, bool lore, int hov) {
  const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); const double W = eqe::width();
  const double vx0 = cx_ - (ctr.x - a0.x) / ppm_, vx1 = cx_ + (a1.x - ctr.x) / ppm_, vz0 = cz_ - (ctr.y - a0.y) / ppm_, vz1 = cz_ + (a1.y - ctr.y) / ppm_;
  std::vector<ImVec2> pts; ImFont* bf = bodyFont(); const double amax = std::log(17.1e6), amin = std::log(1e3);
  for (size_t ci = 0; ci < countries_.size(); ci++) { const Country& c = countries_[ci]; if (c.bx1 < vx0 || c.bx0 > vx1 || c.bz1 < vz0 || c.bz0 > vz1) continue;
    const bool hv = (int)ci == hov; const float t = (float)std::clamp((std::log(std::max(1.0, c.area)) - amin) / (amax - amin), 0.0, 1.0);
    const ImU32 fill = IM_COL32((int)(60 + 190 * t), (int)(170 - 120 * t), (int)(220 - 170 * t), 110);
    const ImU32 line = lore ? IM_COL32(92, 60, 30, 230) : hv ? IM_COL32(255, 222, 40, 255) : IM_COL32(255, 255, 255, 150);
    for (auto& w : c.w) { pts.clear(); ImVec2 last(-1e9f, -1e9f); bool wraps = false;
      for (size_t i = 0; i < w.size(); i++) { if (i && std::fabs(w[i][0] - w[i - 1][0]) > W / 2) { wraps = true;   // across the date line: the line breaks there
          if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), line, 0, (hv ? 2.4f : 1.2f) * u); pts.clear(); last = {-1e9f, -1e9f}; }
        const ImVec2 q((float)(ctr.x + (w[i][0] - cx_) * ppm_), (float)(ctr.y + (w[i][1] - cz_) * ppm_)); if (std::fabs(q.x - last.x) + std::fabs(q.y - last.y) < 1.5f && i + 1 < w.size()) continue; pts.push_back(q); last = q; }
      if (stats_ && !wraps && pts.size() > 2) dl->AddConcavePolyFilled(pts.data(), (int)pts.size(), fill);
      if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), line, 0, (hv ? 2.4f : 1.2f) * u); }
    const float sw = (float)((c.bx1 - c.bx0) * ppm_); if (sw > 60 * u || hv) {   // the name, as big as the country allows
      const float fs = std::clamp(sw / 9, 11 * u, 26 * u); const ImVec2 lp((float)(ctr.x + (c.lx - cx_) * ppm_), (float)(ctr.y + (c.lz - cz_) * ppm_));
      txt(dl, bf, fs, {lp.x, lp.y - fs * .6f}, lore ? IM_COL32(70, 40, 18, 255) : IM_COL32(255, 255, 255, 235), c.name, .5f, !lore); } }
}
void WorldMap::drawCompare(ImDrawList* dl, ImVec2 a0, ImVec2 a1, ImVec2 ctr) {
  const Country& c = countries_[cmpC_]; const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); ImGuiIO& io = ImGui::GetIO();
  double tl = cmpLon_, tb = cmpLat_; if (cmpHeld_) { if (!lonLat(cx_ + (io.MousePos.x - ctr.x) / ppm_, cz_ + (io.MousePos.y - ctr.y) / ppm_, tl, tb)) return; }
  // turn the country on the globe so its middle sits at the target: its real size and shape there
  auto vec = [](double lo, double la) { lo *= eqe::PI / 180; la *= eqe::PI / 180; return std::array<double, 3>{std::cos(la) * std::cos(lo), std::cos(la) * std::sin(lo), std::sin(la)}; };
  const auto A = vec(c.lon0, c.lat0), B = vec(tl, tb); std::array<double, 3> k = {A[1] * B[2] - A[2] * B[1], A[2] * B[0] - A[0] * B[2], A[0] * B[1] - A[1] * B[0]};
  const double sn = std::sqrt(k[0] * k[0] + k[1] * k[1] + k[2] * k[2]), cs = A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; if (sn > 1e-12) for (auto& v : k) v /= sn;
  const double W = eqe::width(); std::vector<ImVec2> pts; ImFont* bf = bodyFont(); (void)a0; (void)a1;
  for (auto& ring : c.ll) { pts.clear(); double lastX = -1e18; bool wraps = false; std::vector<ImVec2> seg;
    for (auto& q : ring) { auto v = vec(q[0], q[1]); if (sn > 1e-12) { const double kv = k[0] * v[0] + k[1] * v[1] + k[2] * v[2]; const std::array<double, 3> kxv = {k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0]};
        for (int i = 0; i < 3; i++) v[i] = v[i] * cs + kxv[i] * sn + k[i] * kv * (1 - cs); }
      const double lo = std::atan2(v[1], v[0]) * 180 / eqe::PI, la = std::asin(std::clamp(v[2], -1.0, 1.0)) * 180 / eqe::PI; double X, Z; eqe::fwd(lo, la, X, Z);
      if (lastX > -1e17 && std::fabs(X - lastX) > W / 2) { wraps = true; if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(255, 222, 40, 255), 0, 2.2f * u); pts.clear(); }
      lastX = X; pts.push_back({(float)(ctr.x + (X - cx_) * ppm_), (float)(ctr.y + (Z - cz_) * ppm_)}); }
    if (!wraps && pts.size() > 2) dl->AddConcavePolyFilled(pts.data(), (int)pts.size(), IM_COL32(255, 200, 40, 90));
    if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(255, 222, 40, 255), 0, 2.2f * u); }
  double X, Z; eqe::fwd(tl, tb, X, Z); const ImVec2 lp((float)(ctr.x + (X - cx_) * ppm_), (float)(ctr.y + (Z - cz_) * ppm_));
  char ab[64]; std::snprintf(ab, sizeof ab, "%.0f", c.area); std::string a = ab; for (int i = (int)a.size() - 3; i > 0; i -= 3) a.insert((size_t)i, ",");
  txt(dl, bf, 16 * u, {lp.x, lp.y - 30 * u}, IM_COL32(255, 240, 160, 255), c.name + " · " + a + " كم² (حجمها الحقيقي هنا)", .5f);
}
void WorldMap::distortion(double x, double z, double& area, double& ang) const {
  area = 0; ang = 0; double lon, lat; if (!eqe::inv(x, z, lon, lat)) return; lat = std::clamp(lat, -89.0, 89.0);
  const double d = .01, dr = d * eqe::PI / 180; double X0, Z0, X1, Z1, X2, Z2; eqe::fwd(lon, lat, X0, Z0); eqe::fwd(lon + d, lat, X1, Z1); eqe::fwd(lon, lat + d, X2, Z2);
  const double ax = (X1 - X0) / dr, az = (Z1 - Z0) / dr, bx = (X2 - X0) / dr, bz = (Z2 - Z0) / dr, R = eqe::R, cl = std::cos(lat * eqe::PI / 180);
  const double k = std::hypot(ax, az) / (R * cl), h = std::hypot(bx, bz) / R, st = std::fabs(ax * bz - az * bx) / (std::hypot(ax, az) * std::hypot(bx, bz));
  area = (h * k * st - 1) * 100; const double s1 = std::sqrt(h * h + k * k + 2 * h * k * st), s2 = std::sqrt(std::max(0.0, h * h + k * k - 2 * h * k * st)); ang = 2 * std::asin(std::clamp(s2 / s1, 0.0, 1.0)) * 180 / eqe::PI;
}
void WorldMap::camera3D(double groundY, double& ex, double& ey, double& ez, double& tx, double& ty, double& tz) const {
  tx = cx_; ty = groundY; tz = cz_; const double cp = std::cos(pitch3_);
  ex = tx + std::sin(yaw3_) * cp * dist3_; ey = ty + std::sin(pitch3_) * dist3_; ez = tz + std::cos(yaw3_) * cp * dist3_;
}


// the Earth from far: a globe (no flat map can keep every continent's shape and size; the globe does), drawn into one picture
void WorldMap::drawGlobe(ImDrawList* dl, ImVec2 ctr, int mode, const Me& me) {
  const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); const double gr = ppm_ * eqe::R; double lon0 = 0, lat0 = 0; lonLat(cx_, cz_, lon0, lat0);
  const int G = 512; const double d2r = eqe::PI / 180, s0 = std::sin(lat0 * d2r), c0 = std::cos(lat0 * d2r);
  if (!globeTex_) { std::vector<uint8_t> z((size_t)G * G * 4, 0); globeTex_ = mk_(z.data(), G, G); }
  // drawn again when it turned, or now and then while sharper pictures come in
  if (std::fabs(lon0 - gLon_) > 1e-4 || std::fabs(lat0 - gLat_) > 1e-4 || frame_ - gFrame_ > 20) {
    gLon_ = lon0; gLat_ = lat0; gFrame_ = frame_; globePx_.assign((size_t)G * G * 4, 0);
    const int L = std::max(0, lmax_ - 2); const int tm = mode == 3 ? 3 : 1; std::unordered_map<uint64_t, const Tile*> cache;
    auto sample = [&](double X, double Z, uint8_t* o) {
      for (int L2 = L; L2 <= lmax_; L2++) { const double tmL = (double)TS * (1 << L2); const int64_t tx = (int64_t)std::floor(X / tmL), tz = (int64_t)std::floor(Z / tmL); const uint64_t k = tkey(L2, tx, tz);
        auto it = cache.find(k); const Tile* t; if (it != cache.end()) t = it->second; else { auto f = tiles_.find(k); t = f != tiles_.end() && f->second.ready ? &f->second : nullptr; if (!t && L2 == L) want(tile(L2, tx, tz)); cache[k] = t; }
        if (!t) continue; const int px = std::clamp((int)((X - tx * tmL) / tmL * TS), 0, TS - 1), pz = std::clamp((int)((Z - tz * tmL) / tmL * TS), 0, TS - 1);
        std::memcpy(o, &(tm == 3 ? t->topo : t->day)[((size_t)pz * TS + px) * 4], 3); return true; }
      o[0] = 30; o[1] = 72; o[2] = 170; return false; };
    for (int j = 0; j < G; j++) for (int i = 0; i < G; i++) {
      const double x = (i + .5) / G * 2 - 1, y = 1 - (j + .5) / G * 2, r = std::sqrt(x * x + y * y); if (r >= 1) continue;
      const double c = std::asin(r), sc = std::sin(c), cc = std::cos(c); double la = r < 1e-9 ? lat0 : std::asin(std::clamp(cc * s0 + y * sc * c0 / r, -1.0, 1.0)) / d2r, lo = lon0 + std::atan2(x * sc, r * c0 * cc - y * s0 * sc) / d2r;
      lo = std::fmod(lo + 540.0, 360.0) - 180; double X, Z; eqe::fwd(lo, la, X, Z); uint8_t* o = &globePx_[((size_t)j * G + i) * 4]; sample(X, Z, o);
      const float sh = (float)(.72 + .28 * cc); for (int q = 0; q < 3; q++) o[q] = (uint8_t)(o[q] * sh); o[3] = (uint8_t)std::clamp((1 - r) * G * .5 * 255, 0.0, 255.0); }
    up_(globeTex_, globePx_.data(), G, G);
  }
  dl->AddCircleFilled(ctr, (float)gr * 1.035f, IM_COL32(90, 150, 255, 40), 96); dl->AddCircleFilled(ctr, (float)gr * 1.015f, IM_COL32(120, 180, 255, 70), 96);   // the air around it
  dl->AddImage((ImTextureID)(intptr_t)smoothTex(globeTex_), {ctr.x - (float)gr, ctr.y - (float)gr}, {ctr.x + (float)gr, ctr.y + (float)gr});
  if (mode == 2) dl->AddCircleFilled(ctr, (float)gr, IM_COL32(3, 6, 26, 150), 96);
  // borders and names on the side facing you
  auto P = [&](double lo, double la, ImVec2& q) { const double l = (lo - lon0) * d2r, f = la * d2r; const double cz = s0 * std::sin(f) + c0 * std::cos(f) * std::cos(l); if (cz < 0) return false;
    q = {(float)(ctr.x + std::cos(f) * std::sin(l) * gr), (float)(ctr.y - (c0 * std::sin(f) - s0 * std::cos(f) * std::cos(l)) * gr)}; return true; };
  ImFont* bf = bodyFont(); std::vector<ImVec2> pts;
  if (borders_ || mode == 4) for (const Country& c : countries_) {
    for (auto& ring : c.ll) { pts.clear(); for (size_t k = 0; k < ring.size(); k += 2) { ImVec2 q; if (P(ring[k][0], ring[k][1], q)) pts.push_back(q); else { if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(255, 255, 255, 120), 0, 1.f * u); pts.clear(); } }
      if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), IM_COL32(255, 255, 255, 120), 0, 1.f * u); }
    ImVec2 q; const double side = std::sqrt(c.area) * 1000 / eqe::R * gr; if (side > 50 * u && P(c.lon0, c.lat0, q)) { const float fs = (float)std::clamp(side / 7, 11.0 * u, 22.0 * u); txt(dl, bf, fs, {q.x, q.y - fs * .6f}, IM_COL32(255, 255, 255, 230), c.name, .5f); } }
  ImVec2 q; double plo, pla; if (lonLat(me.x, me.z, plo, pla) && P(plo, pla, q)) { dl->AddCircleFilled(q, 6 * u, IM_COL32(232, 66, 63, 255)); dl->AddCircle(q, 6 * u, IM_COL32(255, 255, 255, 255), 0, 2 * u); }
  for (auto& w : wps) if (w.on && lonLat(w.x, w.z, plo, pla) && P(plo, pla, q)) { const float s2 = 5 * u; dl->AddQuadFilled({q.x, q.y - s2}, {q.x + s2, q.y}, {q.x, q.y + s2}, {q.x - s2, q.y}, w.col); }
}

void WorldMap::drawMini(ImDrawList* dl, ImVec2 disp, const Me& me, Settings& set, World& w) {
  if (!set.mapMini || open) return;
  const float u = std::max(.7f, disp.y / 900.f); const float S = (set.mapSize <= 1 ? 140 : set.mapSize == 2 ? 190 : 250) * u;
  const ImVec2 b0(disp.x - S - 14 * u, 14 * u), b1(disp.x - 14 * u, 14 * u + S), ctr((b0.x + b1.x) / 2, (b0.y + b1.y) / 2);
  const std::vector<ImVec2> clip = set.mapRound ? circlePoly(ctr, S / 2) : rectPoly(b0, b1);
  dl->AddConvexPolyFilled(clip.data(), (int)clip.size(), IM_COL32(8, 9, 11, 255));
  drawTiles(dl, clip, ctr, me.x, me.z, (double)std::max(1, set.mapZoom), 1);
  // marks inside the shape
  dl->PushClipRect(b0, b1, true); drawMarks(dl, b0, b1, ctr, me.x, me.z, (double)std::max(1, set.mapZoom), me, true, set.mapRound); dl->PopClipRect();
  if (set.mapRound) dl->AddCircle(ctr, S / 2, IM_COL32(0, 0, 0, 255), 64, 3 * u); else dl->AddRect(b0, b1, IM_COL32(0, 0, 0, 255), 0, 0, 3 * u);
  ImFont* bf = bodyFont();
  const struct { const char* t; ImVec2 p; } NS[4] = {{"N", {ctr.x, b0.y + 9 * u}}, {"S", {ctr.x, b1.y - 9 * u}}, {"E", {b1.x - 9 * u, ctr.y}}, {"W", {b0.x + 9 * u, ctr.y}}};
  for (auto& n : NS) { dl->AddCircleFilled(n.p, 7.5f * u, IM_COL32(0, 0, 0, 153)); const ImVec2 ts = bf->CalcTextSizeA(11 * u, FLT_MAX, 0, n.t); dl->AddText(bf, 11 * u, {n.p.x - ts.x / 2, n.p.y - ts.y / 2}, n.t[0] == 'N' ? IM_COL32(255, 90, 79, 255) : IM_COL32(255, 255, 255, 255), n.t); }
  char l1[160]; std::snprintf(l1, sizeof l1, "%s  ·  Y %d", where(me.x, me.z).c_str(), (int)std::lround(me.y - WATER));
  txt(dl, bf, 12 * u, {ctr.x, b1.y + 5 * u}, IM_COL32(255, 255, 255, 255), l1, .5f);
  txt(dl, bf, 12 * u, {ctr.x, b1.y + 22 * u}, IM_COL32(220, 220, 220, 255), bioAr(w.biomeAt(me.x, me.z)), .5f);
}

}  // namespace blocki
