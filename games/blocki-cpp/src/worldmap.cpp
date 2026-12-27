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
void imageClipped(ImDrawList* dl, uint64_t tex, ImVec2 a, ImVec2 b, ImVec2 uv0, ImVec2 uv1, const std::vector<ImVec2>& clip) {
  const std::vector<ImVec2> q = clipPoly({a, {b.x, a.y}, b, {a.x, b.y}}, clip); if (q.size() < 3) return;
  dl->PushTextureID((ImTextureID)(intptr_t)tex); dl->PrimReserve((int)(q.size() - 2) * 3, (int)q.size());
  const ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
  for (auto& v : q) { const ImVec2 uv(uv0.x + (v.x - a.x) / (b.x - a.x) * (uv1.x - uv0.x), uv0.y + (v.y - a.y) / (b.y - a.y) * (uv1.y - uv0.y)); dl->PrimWriteVtx(v, uv, IM_COL32_WHITE); }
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
  cfg_ = cfg; quit_ = false; open = false; tiles_.clear(); exp_.clear(); built_.clear(); seenR_.clear(); wps.clear(); globe_ = 0; follow_ = true; panel_ = 0; ctx_ = false;
  if (cfg.earthN) { wx_ = cfg.wsz; wz_ = EARTH_H * EM_Y; } else { wx_ = cfg.wsz; wz_ = cfg.wsz; }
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
  for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { const double mx = X0 + (i - 1 + .5) * p, mz = Z0 + (j - 1 + .5) * p;
    if (mx < 0 || mz < 0 || mx >= wx_ || mz >= wz_) { H[i + (size_t)N * j] = NONE; continue; }
    const int fx = (int)std::floor(mx / C), fz = (int)std::floor(mz / C); H[i + (size_t)N * j] = cfg_.genv == 5 ? w.terrainH(fx, fz) : w.terrainCells(fx, fz) * C; }
  const float k0 = (float)(1 / std::sqrt(p)), iv = (float)(2 * std::max(1.0, p / 2));
  for (int j = 0; j < TS; j++) for (int i = 0; i < TS; i++) {
    const size_t o = (size_t)j * TS + i; const double h = H[(i + 1) + (size_t)N * (j + 1)];
    if (h == NONE) { put(day, o, 8, 9, 11); put(topo, o, 8, 9, 11); continue; }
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
  for (int pass = 0, passes = p >= 4096 ? 3 : p >= 512 ? 2 : p >= 64 ? 1 : 0; pass < passes; pass++) {   // a pixel covers much more than the ground's small detail: soften it (no speckles)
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
    for (size_t i = 0; i < drop.size() && tiles_.size() > 500; i++) tiles_.erase(drop[i]); }
}

// what a tile shows: the generator's ground, the explored blocks over it (level 0), dark where you haven't been (option)
void WorldMap::compose(const Tile& t, int mode, std::vector<uint8_t>& out) const {
  out.assign((size_t)TS * TS * 4, 0); const bool topo = mode == 3;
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
  const int L = levelFor(ppm); const int tm = mode == 3 ? 3 : 1; static int budgetFrame = -1; static int budget = 0; if ((int)frame_ != budgetFrame) { budgetFrame = (int)frame_; budget = 6; }
  static std::vector<uint8_t> buf;
  auto ensure = [&](Tile& t) -> bool {   // its picture on the GPU (a few a frame); a stale one is still drawn meanwhile
    const bool has = t.ready || (t.level == 0 && exp_.count(rkey(t.tx, t.tz)));
    if (!has) return false;
    if (t.tex && t.texVer == t.ver && t.texMode == tm) return true;
    if (budget <= 0) return t.tex != 0;
    budget--; compose(t, tm, buf);
    if (!t.tex) {   // a texture: a new one, or one taken from a tile nobody looked at for a while
      uint64_t steal = 0; size_t n = 0; Tile* old = nullptr; for (auto& [k, o] : tiles_) if (o.tex) { n++; if (frame_ - o.used > 30 && (!old || o.used < old->used)) old = &o; }
      if (n >= 220 && old) { steal = old->tex; old->tex = 0; old->texVer = -1; }
      if (steal) { t.tex = steal; up_(t.tex, buf.data(), TS, TS); } else t.tex = mk_(buf.data(), TS, TS);
    } else up_(t.tex, buf.data(), TS, TS);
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
  for (auto& [d, q] : list) {
    const int64_t tx = q.first, tz = q.second; Tile& t = tile(L, tx, tz); want(t);
    const double X0 = tx * tmL, Z0 = tz * tmL;
    const ImVec2 a((float)(ctr.x + (X0 - cx) * ppm), (float)(ctr.y + (Z0 - cz) * ppm)), b((float)(ctr.x + (X0 + tmL - cx) * ppm), (float)(ctr.y + (Z0 + tmL - cz) * ppm));
    if (ensure(t)) { imageClipped(dl, t.tex, a, b, {0, 0}, {1, 1}, clip); continue; }
    for (int L2 = L + 1; L2 <= lmax_; L2++) {   // not ready: the part of a coarser tile that covers it
      const double tm2 = (double)TS * (1 << L2); const int64_t px = (int64_t)std::floor(X0 / tm2), pz = (int64_t)std::floor(Z0 / tm2);
      auto it = tiles_.find(tkey(L2, px, pz)); if (it == tiles_.end()) { if (L2 == L + 1) want(tile(L2, px, pz)); continue; }
      Tile& p = it->second; p.used = frame_; if (!ensure(p)) continue;
      const ImVec2 uv0((float)((X0 - px * tm2) / tm2), (float)((Z0 - pz * tm2) / tm2)), uv1((float)((X0 + tmL - px * tm2) / tm2), (float)((Z0 + tmL - pz * tm2) / tm2));
      imageClipped(dl, p.tex, a, b, uv0, uv1, clip); break;
    }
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

void WorldMap::openMap(const Me& me) { open = true; follow_ = true; cx_ = me.x; cz_ = me.z; ctx_ = false; panel_ = 0; drag_ = false; }

bool WorldMap::drawFull(ImDrawList* dl, ImVec2 disp, const Me& me, float dt, Settings& set, const std::function<void(double, double)>& teleport) {
  (void)dt; if (!open) return false;
  ImGuiIO& io = ImGui::GetIO(); const float u = std::max(.7f, disp.y / 900.f); ImFont* bf = bodyFont(); ImFont* df = displayFont(); bool changed = false;
  const float barH = 52 * u, infoH = 32 * u; const ImVec2 a0(0, barH), a1(disp.x, disp.y - infoH), ctr((a0.x + a1.x) / 2, (a0.y + a1.y) / 2);
  const float aw = a1.x - a0.x, ah = a1.y - a0.y;
  const double minPpm = std::min(aw / wx_, ah / wz_) * .9;
  if (follow_) { cx_ = me.x; cz_ = me.z; }
  const float panW = 340 * u; const ImVec2 pa(a1.x - panW - 10 * u, a0.y + 10 * u), pb(a1.x - 10 * u, a1.y - 10 * u);
  const ImVec2 ca(ctxAt_), cb(ctxAt_.x + 230 * u, ctxAt_.y + (teleport && me.creative ? 112 : 80) * u);
  const bool overUi = io.MousePos.y < a0.y || io.MousePos.y > a1.y || (panel_ && hover(pa, pb)) || (ctx_ && hover(ca, cb));
  auto at = [&](ImVec2 s) { return std::pair<double, double>(cx_ + (s.x - ctr.x) / ppm_, cz_ + (s.y - ctr.y) / ppm_); };
  // zoom: the original's steps (whole pixels per block), and further out down to the whole world
  if (!overUi && io.MouseWheel != 0) {
    const int dir = io.MouseWheel > 0 ? 1 : -1; double n = ppm_;
    if (dir > 0) { if (ppm_ < .25 - 1e-9) n = std::min(.25, ppm_ * 2); else { for (double z : JM_Z) if (z > ppm_ + 1e-9) { n = z; break; } } }
    else { if (ppm_ <= .25 + 1e-9) n = std::max(minPpm, ppm_ / 2); else { for (int i = 11; i >= 0; i--) if (JM_Z[i] < ppm_ - 1e-9) { n = JM_Z[i]; break; } } }
    const auto [gx, gz] = at(io.MousePos); if (std::fabs(io.MousePos.x - ctr.x) > 2 || std::fabs(io.MousePos.y - ctr.y) > 2) follow_ = false;
    if (!follow_) { cx_ = gx - (io.MousePos.x - ctr.x) / n; cz_ = gz - (io.MousePos.y - ctr.y) / n; } ppm_ = n;
  }
  // drag to move; a right click without moving opens the menu
  for (int bnum = 0; bnum < 3; bnum++) if (!overUi && ImGui::IsMouseClicked(bnum)) { drag_ = true; dragAt_ = io.MousePos; dcx_ = cx_; dcz_ = cz_; moved_ = 0; if (bnum == 0) ctx_ = false; }
  if (drag_) { const float d = std::hypot(io.MousePos.x - dragAt_.x, io.MousePos.y - dragAt_.y); moved_ = std::max(moved_, d);
    if (moved_ > 4) { follow_ = false; cx_ = dcx_ - (io.MousePos.x - dragAt_.x) / ppm_; cz_ = dcz_ - (io.MousePos.y - dragAt_.y) / ppm_; }
    if (!io.MouseDown[0] && !io.MouseDown[1] && !io.MouseDown[2]) { drag_ = false; if (moved_ < 6 && ImGui::IsMouseReleased(1)) { ctx_ = true; ctxAt_ = io.MousePos; const auto [gx, gz] = at(io.MousePos); ctxX_ = gx; ctxZ_ = gz; } } }
  cx_ = std::clamp(cx_, 0.0, wx_); cz_ = std::clamp(cz_, 0.0, wz_);
  // the map
  dl->AddRectFilled({0, 0}, disp, IM_COL32(8, 9, 11, 255));
  const int mode = mode_ == 0 ? 1 : mode_;
  drawTiles(dl, rectPoly(a0, a1), ctr, cx_, cz_, ppm_, mode);
  dl->PushClipRect(a0, a1, true);
  if (mode == 2) dl->AddRectFilled(a0, a1, IM_COL32(3, 6, 26, 163));
  if (grid_) { const double gx0 = cx_ - aw / 2 / ppm_, gx1 = cx_ + aw / 2 / ppm_, gz0 = cz_ - ah / 2 / ppm_, gz1 = cz_ + ah / 2 / ppm_;
    if (16 * ppm_ >= 14) { for (double g = std::ceil(gx0 / 16) * 16; g <= gx1; g += 16) { const float p = std::round((float)(ctr.x + (g - cx_) * ppm_)) + .5f; dl->AddLine({p, a0.y}, {p, a1.y}, IM_COL32(255, 255, 255, 23)); }
      for (double g = std::ceil(gz0 / 16) * 16; g <= gz1; g += 16) { const float p = std::round((float)(ctr.y + (g - cz_) * ppm_)) + .5f; dl->AddLine({a0.x, p}, {a1.x, p}, IM_COL32(255, 255, 255, 23)); } }
    if (ppm_ >= 10) { for (double g = std::ceil(gx0); g <= gx1; g += 1) { const float p = std::round((float)(ctr.x + (g - cx_) * ppm_)) + .5f; dl->AddLine({p, a0.y}, {p, a1.y}, IM_COL32(0, 0, 0, 36)); }
      for (double g = std::ceil(gz0); g <= gz1; g += 1) { const float p = std::round((float)(ctr.y + (g - cz_) * ppm_)) + .5f; dl->AddLine({a0.x, p}, {a1.x, p}, IM_COL32(0, 0, 0, 36)); } } }
  drawMarks(dl, a0, a1, ctr, cx_, cz_, ppm_, me, false, false);
  dl->PopClipRect();
  auto disp2 = [&](double gx, double gz) { char b[96];
    if (cfg_.earthN) { const double la = 90 - gz / 111132.95, lo = gx / 111319.49 - 180; std::snprintf(b, sizeof b, "%.4f°%s %.4f°%s", std::fabs(la), la >= 0 ? "N" : "S", std::fabs(lo), lo >= 0 ? "E" : "W"); }
    else std::snprintf(b, sizeof b, "%.0f, %.0f", std::floor(gx - cfg_.spx), std::floor(gz - cfg_.spz)); return std::string(b); };
  // the Earth: the whole planet with where you are
  if (cfg_.earthN && !cfg_.ebits.empty()) {
    if (!globe_) { const int gw = 512, gh = 256; std::vector<uint8_t> px((size_t)gw * gh * 4);
      for (int y = 0; y < gh; y++) for (int x = 0; x < gw; x++) { const int64_t kk = (int64_t)(y * 16 + 8) * EARTH_W + (x * 16 + 8); const bool l = (cfg_.ebits[(size_t)(kk >> 3)] >> (kk & 7)) & 1; const double la = 90 - (y + .5) * 180 / gh; const size_t o = ((size_t)y * gw + x) * 4;
        px[o] = l ? (std::fabs(la) > 62 ? 225 : 96) : 26; px[o + 1] = l ? (std::fabs(la) > 62 ? 232 : 150) : 70; px[o + 2] = l ? (std::fabs(la) > 62 ? 240 : 78) : 112; px[o + 3] = 255; }
      globe_ = mk_(px.data(), gw, gh); }
    const float gw = std::min(220 * u, aw * .26f), gh = gw / 2, gx0 = a1.x - gw - 14 * u - (panel_ ? panW + 10 * u : 0), gy0 = a1.y - gh - 16 * u;
    dl->AddImage((ImTextureID)(intptr_t)globe_, {gx0, gy0}, {gx0 + gw, gy0 + gh}); dl->AddRect({gx0, gy0}, {gx0 + gw, gy0 + gh}, IM_COL32(0, 0, 0, 255), 0, 0, 2 * u);
    const double lo = me.x / 111319.49 - 180, la = 90 - me.z / 111132.95; const ImVec2 q((float)(gx0 + (lo + 180) / 360 * gw), (float)(gy0 + (90 - la) / 180 * gh));
    dl->AddCircleFilled(q, 4 * u, IM_COL32(239, 62, 54, 255)); dl->AddCircle(q, 4 * u, IM_COL32(255, 255, 255, 255), 0, 1.5f * u);
  }
  // the scale
  { const double target = aw * .16 / ppm_; const double nice[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000, 2000000, 5000000, 10000000};
    double nv = 10000000; for (double v : nice) if (v >= target) { nv = v; break; } const float bl = (float)(nv * ppm_); const float x0 = a0.x + 14 * u, y0 = a1.y - 46 * u;
    dl->AddRectFilled({x0, y0}, {x0 + bl + 16 * u, y0 + 26 * u}, IM_COL32(0, 0, 0, 140)); dl->AddRectFilled({x0 + 8 * u, y0 + 18 * u}, {x0 + 8 * u + bl, y0 + 21 * u}, IM_COL32(255, 255, 255, 255));
    dl->AddRectFilled({x0 + 8 * u, y0 + 12 * u}, {x0 + 10 * u, y0 + 21 * u}, IM_COL32(255, 255, 255, 255)); dl->AddRectFilled({x0 + 6 * u + bl, y0 + 12 * u}, {x0 + 8 * u + bl, y0 + 21 * u}, IM_COL32(255, 255, 255, 255));
    char b[32]; if (nv >= 1000) std::snprintf(b, sizeof b, "%g كم", nv / 1000); else std::snprintf(b, sizeof b, "%g م", nv); txt(dl, bf, 11 * u, {x0 + 8 * u + bl / 2, y0 + 1 * u}, IM_COL32(255, 255, 255, 255), b, .5f, false); }
  // the top bar
  dl->AddRectFilled({0, 0}, {disp.x, barH}, IM_COL32(20, 22, 26, 255)); dl->AddLine({0, barH}, {disp.x, barH}, IM_COL32(0, 0, 0, 255), 2 * u);
  txt(dl, df, 24 * u, {disp.x - 18 * u, 12 * u}, IM_COL32(255, 222, 40, 255), "الخريطة", 1);
  { float x = disp.x - 18 * u - txtW(df, 24 * u, "الخريطة") - 24 * u; const float y0 = 10 * u, y1 = barH - 10 * u;
    auto B = [&](const std::string& s, bool on) { const float w = txtW(bf, 14 * u, s) + 24 * u; const bool c = btn(dl, {x - w, y0}, {x, y1}, s, on, u); x -= w + 6 * u; return c; };
    static const char* MN[4] = {"تلقائي", "نهار", "ليل", "تضاريس"}; for (int i = 0; i < 4; i++) if (B(MN[i], mode_ == i)) mode_ = i;
    x -= 12 * u; if (B("تتبعني", follow_)) follow_ = !follow_; if (B("الشبكة", grid_)) grid_ = !grid_;
    x -= 12 * u; if (B("نقاط الطريق", panel_ == 2)) panel_ = panel_ == 2 ? 0 : 2; if (B("الإعدادات", panel_ == 1)) panel_ = panel_ == 1 ? 0 : 1;
    if (btn(dl, {12 * u, y0}, {12 * u + 110 * u, y1}, "إغلاق (M)", false, u)) closeMap(); }
  // the info line
  dl->AddRectFilled({0, a1.y}, disp, IM_COL32(20, 22, 26, 255));
  { char zb[64]; if (ppm_ >= 1) std::snprintf(zb, sizeof zb, "%s بكسل لكل بلوكة", (ppm_ < 10 ? std::to_string((int)std::lround(ppm_ * 10) / 10.0).substr(0, 3) : std::to_string((int)ppm_)).c_str()); else std::snprintf(zb, sizeof zb, "بلوكة كل %.3g بكسل", 1 / ppm_);
    char yb[32]; std::snprintf(yb, sizeof yb, "%d", (int)std::lround(me.y - WATER));
    std::string s = "أنت: " + disp2(me.x, me.z) + " · Y " + yb + "   ·   " + zb;
    if (!overUi && hover(a0, a1)) { const auto [hx, hz] = at(io.MousePos); char cb2[64]; std::snprintf(cb2, sizeof cb2, "%lld, %lld", (long long)std::floor(hx / 16), (long long)std::floor(hz / 16));
      s += "   |   " + disp2(hx, hz) + " · شنك " + cb2; }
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
        if (sb("ورّني", false)) { follow_ = false; cx_ = p.x; cz_ = p.z; ppm_ = std::max(ppm_, 1.0); }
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
  char l1[96]; if (cfg_.earthN) { const double la = 90 - me.z / 111132.95, lo = me.x / 111319.49 - 180; std::snprintf(l1, sizeof l1, "%.4f°%s %.4f°%s  ·  Y %d", std::fabs(la), la >= 0 ? "N" : "S", std::fabs(lo), lo >= 0 ? "E" : "W", (int)std::lround(me.y - WATER)); }
  else std::snprintf(l1, sizeof l1, "%.0f, %.0f  ·  Y %d", std::floor(me.x - cfg_.spx), std::floor(me.z - cfg_.spz), (int)std::lround(me.y - WATER));
  txt(dl, bf, 12 * u, {ctr.x, b1.y + 5 * u}, IM_COL32(255, 255, 255, 255), l1, .5f);
  txt(dl, bf, 12 * u, {ctr.x, b1.y + 22 * u}, IM_COL32(220, 220, 220, 255), bioAr(w.biomeAt(me.x, me.z)), .5f);
}

}  // namespace blocki
