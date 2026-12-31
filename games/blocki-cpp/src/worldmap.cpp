// The world map (the original's JourneyMap-style map, ported): tiles of 256 x 256 pixels on levels (1 m a pixel, 2 m, 4 m …),
// drawn on threads from the generator; explored chunks drawn from their real blocks over them.
#include "worldmap.h"
#include <SDL.h>
#include "arabic.h"
#include "mats_data.h"
#include "menu.h"
#include <stb_image.h>
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#include <algorithm>
#include <cmath>
#include <ctime>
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
  if (saveTh_.joinable()) saveTh_.join(); { std::lock_guard<std::mutex> l(saveM_); saved_.clear(); }
  cfg_ = cfg; quit_ = false; open = false; tiles_.clear(); exp_.clear(); built_.clear(); seenR_.clear(); wps.clear(); for (auto& q : claims) if (q.tex) freeTex_.push_back(0); claims.clear(); paint_.reset(); inClaim_ = -1; inClaimInit_ = false; follow_ = true; panel_ = 0; ctx_ = false; v3d_ = false; cmpC_ = -1; cmpTool_ = cmpHeld_ = false; countriesPlaced_ = false;
  if (cfg.earthN == 2) { wx_ = eqe::width(); wz_ = eqe::height(); } else if (cfg.earthN) { wx_ = cfg.wsz; wz_ = EARTH_H * EM_Y; } else { wx_ = cfg.wsz; wz_ = cfg.wsz; }
  lmax_ = 0; while ((double)(TS << lmax_) * 4 < std::max(wx_, wz_) && lmax_ < 28) lmax_++;
  jmFile_ = savePath.empty() ? std::string() : savePath + ".jm";
  // what was explored before
  if (!jmFile_.empty()) { std::ifstream f(jmFile_, std::ios::binary); std::string head;
    if (f && std::getline(f, head) && head == "BJM2") { std::string line;
      while (std::getline(f, line)) { long long rx, rz; size_t n; if (std::sscanf(line.c_str(), "%lld %lld %zu", &rx, &rz, &n) != 3) break; std::string png(n, '\0'); f.read(&png[0], (std::streamsize)n); if (!f) break;
        Explored& e = exp_[rkey(rx, rz)]; e.png = std::make_shared<const std::string>(std::move(png)); seenR_.insert(rkey(rx, rz)); } } }   // decoded when the map needs it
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
static std::string b36(int v) { std::string s; do { const int d = v % 36; s.insert(s.begin(), (char)(d < 10 ? '0' + d : 'a' + d - 10)); v /= 36; } while (v); return s; }
static std::string claimRLE(const std::vector<uint8_t>& m, int w, int h) { std::string out; for (int z = 0; z < h; z++) { if (z) out += ';'; bool first = true; int x = 0; const uint8_t* r = &m[(size_t)z * w];
    while (x < w) { if (!r[x]) { x++; continue; } const int s = x; while (x < w && r[x]) x++; if (!first) out += ','; first = false; out += b36(s) + "." + b36(x - s); } } return out; }
static void claimUnRLE(const std::string& s, int w, int h, std::vector<uint8_t>& m) { m.assign((size_t)w * h, 0); int z = 0; size_t i = 0;
  while (i <= s.size() && z < h) { const size_t e = std::min(s.find(';', i), s.size()); const std::string row = s.substr(i, e - i); size_t j = 0;
    while (j < row.size()) { const size_t k = std::min(row.find(',', j), row.size()); const std::string run = row.substr(j, k - j); const size_t d = run.find('.');
      if (d != std::string::npos) { const int a = (int)std::strtol(run.substr(0, d).c_str(), nullptr, 36), l = (int)std::strtol(run.substr(d + 1).c_str(), nullptr, 36); for (int x = std::max(0, a); x < std::min(w, a + l); x++) m[(size_t)z * w + x] = 1; }
      j = k + 1; } z++; i = e + 1; } }
void WorldMap::saveTo(std::string& o) const {
  for (auto& c : claims) { char b2[160]; std::snprintf(b2, sizeof b2, "cl %d %u %d %d %d %d ", c.kind, c.col, c.x0, c.z0, c.w, c.h); std::string n = c.name; std::replace(n.begin(), n.end(), '\n', ' '); o += b2 + claimRLE(c.m, c.w, c.h) + " " + n + "\n"; }
  char b[160]; for (auto& w : wps) { std::string n = w.name; std::replace(n.begin(), n.end(), '\n', ' '); std::snprintf(b, sizeof b, "wp %.2f %.2f %.2f %u %d ", w.x, w.z, w.y, w.col, w.on ? 1 : 0); o += b; o += n + "\n"; }
}
bool WorldMap::loadLine(const std::string& line) {
  if (line.rfind("cl ", 0) == 0) { Claim q; unsigned col = 0; int n = 0; if (std::sscanf(line.c_str() + 3, "%d %u %d %d %d %d %n", &q.kind, &col, &q.x0, &q.z0, &q.w, &q.h, &n) >= 6 && q.w > 0 && q.h > 0 && q.w <= 4000 && q.h <= 4000) {
      q.col = col; const std::string rest = line.substr(3 + n); const size_t sp = rest.find(' '); claimUnRLE(rest.substr(0, sp), q.w, q.h, q.m); q.name = sp == std::string::npos ? "بدون اسم" : rest.substr(sp + 1); q.kind = std::clamp(q.kind, 0, 3); claimPrep(q); claims.push_back(std::move(q)); }
    return true; }
  if (line.rfind("wp ", 0) != 0) return false;
  Waypoint w; unsigned col = 0; int on = 1, n = 0; if (std::sscanf(line.c_str() + 3, "%lf %lf %lf %u %d %n", &w.x, &w.z, &w.y, &col, &on, &n) >= 5) { w.col = col; w.on = on != 0; w.name = line.substr(3 + n); wps.push_back(w); }
  return true;
}
WorldMap::Explored* WorldMap::expGet(int64_t k, bool create) const {
  auto it = exp_.find(k); if (it == exp_.end()) { if (!create) return nullptr; it = exp_.emplace(k, Explored()).first; }
  Explored& e = it->second; e.used = frame_;
  if (e.day.empty()) { e.day.assign((size_t)TS * TS * 4, 0); e.topo.assign((size_t)TS * TS * 4, 0); e.mask.assign((size_t)TS * TS, 0);
    if (e.png) { int w = 0, h = 0, ch = 0; unsigned char* px = stbi_load_from_memory((const unsigned char*)e.png->data(), (int)e.png->size(), &w, &h, &ch, 4);
      if (px && w == TS && h == TS * 2) { std::memcpy(e.day.data(), px, (size_t)TS * TS * 4); std::memcpy(e.topo.data(), px + TS * TS * 4, (size_t)TS * TS * 4);
        for (int i = 0; i < TS * TS; i++) { e.mask[i] = e.day[i * 4 + 3] > 127; e.day[i * 4 + 3] = 255; e.topo[i * 4 + 3] = 255; } }
      if (px) stbi_image_free(px); } }
  return &e; }
// the explored map on disk: only the regions that changed are made into PNG again, and that and the writing happen off the
// main thread (it used to re-encode every region every minute on the main thread: the longer you played, the longer the freeze)
void WorldMap::saveExplored(bool wait) {
  { std::lock_guard<std::mutex> l(saveM_); for (auto& [k, p] : saved_) { auto it = exp_.find(k); if (it != exp_.end()) { it->second.png = p; it->second.pend = false; } } saved_.clear(); }
  if (jmFile_.empty() || !expChanged_) { if (wait && saveTh_.joinable()) saveTh_.join(); return; }
  if (saveTh_.joinable()) { if (!wait) return; saveTh_.join(); { std::lock_guard<std::mutex> l(saveM_); for (auto& [k, p] : saved_) { auto it = exp_.find(k); if (it != exp_.end()) { it->second.png = p; it->second.pend = false; } } saved_.clear(); } }
  expChanged_ = false;
  struct Job { int64_t k; std::vector<uint8_t> img; std::shared_ptr<const std::string> png; };
  auto jobs = std::make_shared<std::vector<Job>>(); jobs->reserve(exp_.size());
  for (auto& [k, e] : exp_) { Job j; j.k = k;
    if (e.dirty && !e.day.empty()) { j.img.resize((size_t)TS * TS * 8); std::memcpy(j.img.data(), e.day.data(), (size_t)TS * TS * 4); std::memcpy(j.img.data() + TS * TS * 4, e.topo.data(), (size_t)TS * TS * 4);
      for (int i = 0; i < TS * TS; i++) j.img[i * 4 + 3] = e.mask[i] ? 255 : 0; e.dirty = false; e.pend = true; }
    else if (e.png) j.png = e.png; else continue;
    jobs->push_back(std::move(j)); }
  const std::string file = jmFile_;
  auto work = [this, jobs, file]() {
    std::string out = "BJM2\n"; std::vector<std::pair<int64_t, std::shared_ptr<const std::string>>> made;
    for (auto& j : *jobs) { if (!j.png) { int len = 0; unsigned char* png = stbi_write_png_to_mem(j.img.data(), TS * 4, TS, TS * 2, 4, &len); if (!png) continue; j.png = std::make_shared<const std::string>((const char*)png, (size_t)len); STBIW_FREE(png); made.push_back({j.k, j.png}); }
      char h[80]; std::snprintf(h, sizeof h, "%lld %lld %d\n", (long long)(j.k >> 32), (long long)(int32_t)(j.k & 0xffffffff), (int)j.png->size()); out += h; out += *j.png; }
    const std::string tmp = file + ".tmp"; { std::ofstream f(tmp, std::ios::binary); f << out; } std::remove(file.c_str()); std::rename(tmp.c_str(), file.c_str());
    std::lock_guard<std::mutex> l(saveM_); for (auto& m : made) saved_.push_back(m); };
  if (wait) work(); else saveTh_ = std::thread(work);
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
  Explored& e = *expGet(rk, true); e.dirty = true;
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
  // explored regions nobody looked at for a while keep only their PNG
  if (frame_ % 600 == 0) for (auto& [k, e] : exp_) if (!e.day.empty() && !e.dirty && !e.pend && e.png && frame_ - e.used > 3600) { std::vector<uint8_t>().swap(e.day); std::vector<uint8_t>().swap(e.topo); std::vector<uint8_t>().swap(e.mask); }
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
    const Explored* e = expGet(rkey(t.tx, t.tz), false);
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
bool WorldMap::ensureTex(Tile& t, int tm) {   // its picture on the GPU (a few a frame); a stale one is still drawn meanwhile
  if (budgetFrame_ != frame_) { budgetFrame_ = frame_; budget_ = 6; }
  const bool has = t.ready || (t.level == 0 && exp_.count(rkey(t.tx, t.tz)));
  if (!has) return false;
  if (t.tex && t.texVer == t.ver && t.texMode == tm) return true;
  if (budget_ <= 0) return t.tex != 0;
  budget_--; static std::vector<uint8_t> buf; compose(t, tm, buf);
  if (!t.tex) { t.tex = takeTex(); if (!t.tex) { budget_++; return false; } }   // from the pool
  up_(t.tex, buf.data(), TS, TS);
  t.texVer = t.ver; t.texMode = tm; return true;
}
void WorldMap::drawTiles(ImDrawList* dl, const std::vector<ImVec2>& clip, ImVec2 ctr, double cx, double cz, double ppm, int mode, float alpha) {
  float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f; for (auto& v : clip) { bx0 = std::min(bx0, v.x); by0 = std::min(by0, v.y); bx1 = std::max(bx1, v.x); by1 = std::max(by1, v.y); }
  const double gx0 = cx + (bx0 - ctr.x) / ppm, gx1 = cx + (bx1 - ctr.x) / ppm, gz0 = cz + (by0 - ctr.y) / ppm, gz1 = cz + (by1 - ctr.y) / ppm;
  const int L = levelFor(ppm); const int tm = mode == 3 ? 3 : mode == 4 ? 4 : 1; auto ensure = [&](Tile& t) { return ensureTex(t, tm); };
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
        imageClipped(dl, smoothTex(p.tex), a, b, uv0, uv1, clip, IM_COL32(255, 255, 255, (int)(255 * alpha))); break;
      }
    }
    if (ok) { if (t.shownFrame != frame_) { t.shownFrame = frame_; t.shown = std::min(1.f, t.shown + std::max(.06f, ImGui::GetIO().DeltaTime * 5)); }
      const uint64_t tx2 = (L == 0 && spp >= 1.5) ? t.tex : smoothTex(t.tex);   // whole blocks sharp when zoomed in, smooth otherwise
      imageClipped(dl, tx2, a, b, {0, 0}, {1, 1}, clip, IM_COL32(255, 255, 255, (int)(255 * t.shown * alpha))); }
  }
}

void WorldMap::drawMarks(ImDrawList* dl, ImVec2 c0, ImVec2 c1, ImVec2 ctr, double cx, double cz, double ppm, const Me& me, bool mini, bool round) {
  const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); ImFont* bf = bodyFont();
  const float w = c1.x - c0.x, h = c1.y - c0.y;
  drawClaims(dl, c0, c1, ctr, cx, cz, ppm, mini);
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

bool WorldMap::drawFull(ImDrawList* dl, ImVec2 disp, const Me& me, float dt, Settings& set, const std::function<void(double, double, int)>& teleport) {
  (void)dt; if (!open) return false;
  ImGuiIO& io = ImGui::GetIO(); const float u = std::max(.7f, disp.y / 900.f); ImFont* bf = bodyFont(); ImFont* df = displayFont(); bool changed = false;
  const float barH = 52 * u, infoH = 32 * u; const ImVec2 a0(0, barH), a1(disp.x, disp.y - infoH), ctr((a0.x + a1.x) / 2, (a0.y + a1.y) / 2);
  const float aw = a1.x - a0.x, ah = a1.y - a0.y;
  const double minPpm = std::min(aw / wx_, ah / wz_) * .9;
  const float panW = 340 * u; const ImVec2 pa(a1.x - panW - 10 * u, a0.y + 10 * u), pb(a1.x - 10 * u, a1.y - 10 * u);
  // the selected block: its panel sits beside it on screen (it moves with the map)
  { const ImVec2 bp((float)(ctr.x + (ctxX_ - cx_) * ppm_), (float)(ctr.y + (ctxZ_ - cz_) * ppm_)); ctxAt_ = {std::clamp(bp.x + 16 * u, a0.x + 8 * u, a1.x - 250 * u), std::clamp(bp.y - 20 * u, a0.y + 8 * u, a1.y - 160 * u)}; }
  const ImVec2 ca(ctxAt_), cb(ctxAt_.x + 240 * u, ctxAt_.y + (teleport && me.creative ? 146 : 80) * u);
  const ImVec2 tba(ctr.x - 380 * u, a1.y - 64 * u), tbb(ctr.x + 380 * u, a1.y - 12 * u);   // the painting bar
  const bool overUi = io.MousePos.y < a0.y || io.MousePos.y > a1.y || (panel_ && hover(pa, pb)) || (ctx_ && hover(ca, cb)) || (paint_ && hover(tba, tbb));
  auto at = [&](ImVec2 s) { return std::pair<double, double>(cx_ + (s.x - ctr.x) / ppm_, cz_ + (s.y - ctr.y) / ppm_); };
  const bool earth = cfg_.earthN == 2 && !countries_.empty(); if (earth && !countriesPlaced_) placeCountries();
  const bool globeOn = earth && set.mapGlobe;   // like Apple's map: a globe from far, flat close up (option: always flat)
  const double minP = globeOn ? ah * .28 / eqe::R : minPpm, minSpace = globeOn ? minP / 400 : minP; if (tppm_ < minSpace) tppm_ = minSpace;   // the Earth: further out still, the solar system
  const double tanH = std::tan(std::clamp(fov_, 30.0, 120.0) * eqe::PI / 360);
  auto ppmOfDist = [&](double d) { return (disp.y / 2) / (d * tanH); };   // the 3D view's ground scale at the middle (from straight above)
  auto distOfPpm = [&](double p) { return (disp.y / 2) / (p * tanH); };
  const double p3 = ppmOfDist(max3_);   // closer than this: the 3D view, at the same scale (the change can't be seen)
  const double G0 = .02, G1 = .08;      // the globe turns into the flat map between these scales
  const float kk = 1 - std::exp(-std::min(dt, .1f) * 11.f);
  if (!overUi && io.MouseWheel != 0) {
    if (want3_) { tdist3_ *= std::pow(.8, io.MouseWheel);   // 3D: nearer / further; further than full quality: back to the map
      if (tdist3_ > max3_) { want3_ = false; tppm_ = p3 / 1.5; zoomAnchor_ = false; } tdist3_ = std::clamp(tdist3_, 6.0, max3_); }
    else {
      const double n = std::clamp(tppm_ * std::pow(1.5, io.MouseWheel), minSpace, 1e9);
      if (n >= p3 && io.MouseWheel > 0) { want3_ = true; dist3_ = distOfPpm(ppm_); tdist3_ = std::min(max3_ * .85, distOfPpm(n)); tppm_ = p3;
        const auto [gx, gz] = at(io.MousePos); if (!follow_ || std::hypot(io.MousePos.x - ctr.x, io.MousePos.y - ctr.y) > 2) { follow_ = false; tcx_ = gx; tcz_ = gz; } zoomAnchor_ = false; }
      else {   // the point under the mouse stays under it while the view glides
        if (std::hypot(io.MousePos.x - ctr.x, io.MousePos.y - ctr.y) > 2) { follow_ = false; zoomAnchor_ = true; anS_ = io.MousePos; const auto [gx, gz] = at(io.MousePos); anX_ = gx; anZ_ = gz;
          anGlobe_ = globeOn && ppm_ < (G0 + G1) / 2; if (anGlobe_) { const double gr = ppm_ * eqe::R; screenLL(io.MousePos, ctr, gr, anLon_, anLat_); } }
        tppm_ = std::min(n, p3 * .999); }
    }
  }
  // drag: moves the map (the globe turns), the 3D view walks; a right click without moving opens the menu
  const bool painting = paint_ && paint_->tool != 2 && !want3_;   // painting a territory: the left button paints (the others still move the map)
  if (painting) { Paint& P_ = *paint_; const auto [gx, gz] = at(io.MousePos);
    if (!overUi && ImGui::IsMouseClicked(0)) { P_.down = true; P_.lx = gx; P_.lz = gz; if (P_.tool == 1) { P_.rect = true; P_.rx0 = P_.rx1 = gx; P_.rz0 = P_.rz1 = gz; } else paintBrush(gx, gz); }
    if (P_.down && io.MouseDown[0]) { if (P_.tool == 1) { P_.rx1 = gx; P_.rz1 = gz; } else { const double d = std::max(std::fabs(gx - P_.lx), std::fabs(gz - P_.lz)); const int n = std::max(1, (int)std::ceil(d)); for (int i = 1; i <= n; i++) paintBrush(P_.lx + (gx - P_.lx) * i / n, P_.lz + (gz - P_.lz) * i / n); P_.lx = gx; P_.lz = gz; } }
    if (P_.down && !io.MouseDown[0]) { P_.down = false;
      if (P_.rect) { P_.rect = false; const int x0 = (int)std::floor(std::min(P_.rx0, P_.rx1)), x1 = (int)std::floor(std::max(P_.rx0, P_.rx1)), z0 = (int)std::floor(std::min(P_.rz0, P_.rz1)), z1 = (int)std::floor(std::max(P_.rz0, P_.rz1));
        if ((double)(x1 - x0 + 1) * (z1 - z0 + 1) > 4e6) { if (say) say("المستطيل كبير مرة"); } else for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) paintPx(x, z, P_.erase ? 0 : 1); } } }
  for (int bnum = 0; bnum < 3; bnum++) if (!overUi && !(painting && bnum == 0) && ImGui::IsMouseClicked(bnum)) { drag_ = true; dragAt_ = io.MousePos; dcx_ = cx_; dcz_ = cz_; moved_ = 0; zoomAnchor_ = false; lonLat(cx_, cz_, dlon_, dlat_); }
  if (drag_) { const float d = std::hypot(io.MousePos.x - dragAt_.x, io.MousePos.y - dragAt_.y); moved_ = std::max(moved_, d);
    if (moved_ > 4) { follow_ = false; const float dx = io.MousePos.x - dragAt_.x, dy = io.MousePos.y - dragAt_.y;
      if (want3_) { const double k = 1 / ppmOfDist(dist3_); cx_ = dcx_ - dx * k; cz_ = dcz_ - dy * k; }
      else if (globeOn && ppm_ < (G0 + G1) / 2) { const double gr = std::max(ppm_, minP) * eqe::R; double la = std::clamp(dlat_ + dy / gr * 180 / eqe::PI, -89.5, 89.5), lo = dlon_ - dx / (gr * std::max(.05, std::cos(la * eqe::PI / 180))) * 180 / eqe::PI;
        lo = std::fmod(lo + 540.0, 360.0) - 180; eqe::fwd(lo, la, cx_, cz_); }
      else { cx_ = dcx_ - dx / ppm_; cz_ = dcz_ - dy / ppm_; }
      tcx_ = cx_; tcz_ = cz_; }
    if (!io.MouseDown[0] && !io.MouseDown[1] && !io.MouseDown[2]) { drag_ = false; if (!paint_ && moved_ < 6 && (ImGui::IsMouseReleased(0) || ImGui::IsMouseReleased(1)) && !want3_ && !(globeOn && ppm_ < G1)) {   // a click picks the block under it (again: let it go)
        const auto [gx, gz] = at(io.MousePos); const double bx = std::floor(gx) + .5, bz = std::floor(gz) + .5; if (ctx_ && bx == ctxX_ && bz == ctxZ_) ctx_ = false; else { ctx_ = true; ctxX_ = bx; ctxZ_ = bz; } } else if (moved_ < 6) ctx_ = false; } }
  if (follow_) { tcx_ = me.x; tcz_ = me.z; }
  // gliding: the scale on a log curve, the middle so the anchored point stays put (on the globe: its longitude / latitude)
  ppm_ = std::exp(std::log(ppm_) + (std::log(tppm_) - std::log(ppm_)) * kk); if (std::fabs(tppm_ - ppm_) < tppm_ * 1e-4) ppm_ = tppm_;
  if (!drag_) {
    if (zoomAnchor_ && !want3_) {
      if (anGlobe_) { const double gr = ppm_ * eqe::R; double la = std::clamp(anLat_ + (anS_.y - ctr.y) / gr * 180 / eqe::PI, -89.5, 89.5), lo = anLon_ - (anS_.x - ctr.x) / (gr * std::max(.05, std::cos(la * eqe::PI / 180))) * 180 / eqe::PI;
        lo = std::fmod(lo + 540.0, 360.0) - 180; eqe::fwd(lo, la, cx_, cz_); }
      else { cx_ = anX_ - (anS_.x - ctr.x) / ppm_; cz_ = anZ_ - (anS_.y - ctr.y) / ppm_; }
      tcx_ = cx_; tcz_ = cz_; if (ppm_ == tppm_) zoomAnchor_ = false; }
    else { cx_ += (tcx_ - cx_) * kk; cz_ += (tcz_ - cz_) * kk; } }
  dist3_ += (tdist3_ - dist3_) * kk;
  // the 2D map and the 3D view cross-fade (the 3D waits until its blocks are there)
  { const float target = want3_ ? (ready3_ ? 1.f : 0.f) : 0.f, sp = std::min(dt, .1f) / .35f; blend3_ = target > blend3_ ? std::min(target, blend3_ + sp) : std::max(target, blend3_ - sp); }
  v3d_ = blend3_ > .001f || want3_;
  { const double t = std::clamp((dist3_ - 6) / std::max(1.0, max3_ - 6), 0.0, 1.0); pitch3_ = 1.0 + (1.5533 - 1.0) * t; yaw3_ = 0; }   // straight down when far (like the map), tilting as you come near; north always up
  cx_ = std::clamp(cx_, 0.0, wx_); cz_ = std::clamp(cz_, 0.0, wz_);
  const int mode = mode_ == 0 ? 1 : mode_;
  int hoverC = -1;
  const double wg = globeOn ? 1 - std::clamp((ppm_ - G0) / (G1 - G0), 0.0, 1.0) : 0.0; globe_ = wg > .5;   // how much of the globe shows
  const float a2 = 1 - blend3_;   // how much of the map shows (the 3D under it)
  if (a2 > .001f) {
    // the map
    const ImU32 bg = mode == 4 ? IM_COL32(150, 128, 92, 255) : cfg_.earthN ? IM_COL32(30, 72, 170, 255) : IM_COL32(8, 9, 11, 255);
    if (wg > 0) { dl->AddRectFilled(a0, a1, IM_COL32(6, 8, 14, (int)(255 * a2))); dl->PushClipRect(a0, a1, true);
      ImVec2 ec = ctr; if (ppm_ < minP) ec = spaceView(dl, ctr, a0, a1, minP, minSpace);   // past the whole globe: the planets around the Sun, the Earth among them
      drawGlobe(dl, ec, a0, a1, mode, me, a2); dl->PopClipRect(); }
    if (wg < 1) {
      if (wg <= 0) dl->AddRectFilled(a0, a1, (bg & 0x00ffffff) | ((ImU32)(255 * a2) << 24));
      const float af = (float)(a2 * (1 - wg));
      drawTiles(dl, rectPoly(a0, a1), ctr, cx_, cz_, ppm_, mode, af);
      dl->PushClipRect(a0, a1, true);
      if (mode == 2) dl->AddRectFilled(a0, a1, IM_COL32(3, 6, 26, (int)(163 * af)));
      if (grid_ && af > .5f) { const double gx0 = cx_ - aw / 2 / ppm_, gx1 = cx_ + aw / 2 / ppm_, gz0 = cz_ - ah / 2 / ppm_, gz1 = cz_ + ah / 2 / ppm_;
        if (16 * ppm_ >= 14) { for (double g = std::ceil(gx0 / 16) * 16; g <= gx1; g += 16) { const float p = std::round((float)(ctr.x + (g - cx_) * ppm_)) + .5f; dl->AddLine({p, a0.y}, {p, a1.y}, IM_COL32(255, 255, 255, 23)); }
          for (double g = std::ceil(gz0 / 16) * 16; g <= gz1; g += 16) { const float p = std::round((float)(ctr.y + (g - cz_) * ppm_)) + .5f; dl->AddLine({a0.x, p}, {a1.x, p}, IM_COL32(255, 255, 255, 23)); } }
        if (ppm_ >= 10) { for (double g = std::ceil(gx0); g <= gx1; g += 1) { const float p = std::round((float)(ctr.x + (g - cx_) * ppm_)) + .5f; dl->AddLine({p, a0.y}, {p, a1.y}, IM_COL32(0, 0, 0, 36)); }
          for (double g = std::ceil(gz0); g <= gz1; g += 1) { const float p = std::round((float)(ctr.y + (g - cz_) * ppm_)) + .5f; dl->AddLine({a0.x, p}, {a1.x, p}, IM_COL32(0, 0, 0, 36)); } } }
      if (af > .5f) {
        if (earth && !overUi && hover(a0, a1)) { const auto [hx, hz] = at(io.MousePos); hoverC = countryAt(hx, hz); }
        if (earth && (borders_ || mode == 4)) drawCountries(dl, a0, a1, ctr, mode == 4, hoverC);
        drawMarks(dl, a0, a1, ctr, cx_, cz_, ppm_, me, false, false); }
      dl->PopClipRect();
    }
  }
  if (blend3_ > .5f) {
    // 3D: only the marks over the world the renderer drew
    dl->PushClipRect(a0, a1, true);
    if (proj_) { ImVec2 q;
      for (auto& p : wps) if (p.on && proj_(p.x, p.y + 1.5, p.z, q)) { const float s2 = 7 * u; const ImVec2 d[4] = {{q.x, q.y - s2}, {q.x + s2, q.y}, {q.x, q.y + s2}, {q.x - s2, q.y}}; dl->AddQuadFilled(d[0], d[1], d[2], d[3], p.col); dl->AddQuad(d[0], d[1], d[2], d[3], IM_COL32(0, 0, 0, 255), 1.5f * u); txt(dl, bf, 13 * u, {q.x, q.y - 28 * u}, IM_COL32(255, 255, 255, 255), p.name, .5f); }
      if (proj_(me.x, me.y + 2.2, me.z, q)) { dl->AddCircleFilled(q, 7 * u, IM_COL32(232, 66, 63, 255)); dl->AddCircle(q, 7 * u, IM_COL32(255, 255, 255, 255), 0, 2 * u); txt(dl, bf, 12 * u, {q.x, q.y - 26 * u}, IM_COL32(255, 255, 255, 255), "أنت", .5f); } }
    dl->PopClipRect();
  }
  auto disp2 = [&](double gx, double gz) { return where(gx, gz); };
  // the distortion here (the Earth world is laid out on an equal-area projection: areas are real; the angles bend a little away from the middle)
  if (earth && !want3_ && !globe_) { double ar = 0, an = 0; distortion(cx_, cz_, ar, an); char b[128]; std::snprintf(b, sizeof b, "التشويه هنا: المساحة %.1f%% · الزوايا %.1f°", ar, an);
    const float w = txtW(bf, 13 * u, b) + 20 * u, x1 = a1.x - 14 * u - (panel_ ? panW + 10 * u : 0); dl->AddRectFilled({x1 - w, a1.y - 40 * u}, {x1, a1.y - 14 * u}, IM_COL32(0, 0, 0, 150), 4 * u);
    txt(dl, bf, 13 * u, {x1 - 10 * u, a1.y - 37 * u}, IM_COL32(255, 255, 255, 255), b, 1, false); }
  if (want3_) txt(dl, bf, 14 * u, {a0.x + 16 * u, a1.y - 34 * u}, IM_COL32(255, 255, 255, 255), want3_ && !ready3_ ? "3D · يتحمّل…" : "3D · اسحب للتحريك · العجلة قرّب وبعّد", 0);
  // the scale
  if (!want3_ && !globe_) { const double target = aw * .16 / ppm_; const double nice[] = {1, 2, 5, 10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000, 1000000, 2000000, 5000000, 10000000};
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
    if (B("3D", want3_)) { if (!want3_) { want3_ = true; dist3_ = distOfPpm(std::max(ppm_, p3 * .5)); tdist3_ = max3_ * .6; tppm_ = p3; } else { want3_ = false; tppm_ = p3 / 1.5; } }
    if (earth) { x -= 12 * u; if (B("الحدود", borders_)) borders_ = !borders_; if (B(set.mapGlobe ? "كروية" : "مسطحة", set.mapGlobe)) { set.mapGlobe = !set.mapGlobe; changed = true; } }
    x -= 12 * u; if (B("الحدود والدول", panel_ == 3)) panel_ = panel_ == 3 ? 0 : 3; if (B("نقاط الطريق", panel_ == 2)) panel_ = panel_ == 2 ? 0 : 2; if (B("الإعدادات", panel_ == 1)) panel_ = panel_ == 1 ? 0 : 1;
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
    } else if (panel_ == 3) {
      txt(dl, df, 20 * u, {x1, y}, IM_COL32(255, 222, 40, 255), "الحدود والدول", 1); y += 34 * u;
      if (btn(dl, {x0, y}, {x1, y + 34 * u}, "+ حدد منطقة جديدة", false, u)) { paintStart(-1); panel_ = 0; return changed; } y += 44 * u;
      txt(dl, bf, 12 * u, {x1, y}, IM_COL32(180, 180, 180, 255), "تحدد بالبكسلات: كل بكسل بلوكة. تنحفظ مع العالم", 1, false); y += 24 * u;
      std::vector<int> ord(claims.size()); for (size_t i = 0; i < ord.size(); i++) ord[i] = (int)i; std::sort(ord.begin(), ord.end(), [&](int a, int b) { return claims[a].n > claims[b].n; });
      static const char* KN[4] = {"منطقة", "مدينة", "دولة", "مملكة"}; int del = -1;
      for (int i : ord) { if (y > pb.y - 50 * u) break; Claim& q = claims[i];
        const ImVec2 r0(x0, y), r1(x1, y + 44 * u); dl->AddRectFilled(r0, r1, IM_COL32(30, 32, 38, 255), 6 * u);
        dl->AddRectFilled({x1 - 30 * u, y + 9 * u}, {x1 - 4 * u, y + 35 * u}, q.col, 4 * u);
        char ab[64]; if (q.n >= 1000000) std::snprintf(ab, sizeof ab, "%.2f كم²", q.n / 1e6); else std::snprintf(ab, sizeof ab, "%d م²", q.n);
        txt(dl, bf, 14 * u, {x1 - 38 * u, y + 4 * u}, IM_COL32(255, 255, 255, 255), q.name, 1, false); txt(dl, bf, 11 * u, {x1 - 38 * u, y + 24 * u}, IM_COL32(180, 180, 180, 255), std::string(KN[q.kind]) + " · " + ab, 1, false);
        float bx = x0; auto sb = [&](const std::string& s, bool on) { const float w = txtW(bf, 13 * u, s) + 14 * u; const bool cl = btn(dl, {bx, y + 8 * u}, {bx + w, y + 36 * u}, s, on, u); bx += w + 4 * u; return cl; };
        if (sb(delAsk_ == i ? "متأكد؟" : "حذف", delAsk_ == i)) { if (delAsk_ == i) { del = i; delAsk_ = -1; } else delAsk_ = i; }
        if (sb("تعديل", false)) { follow_ = false; tcx_ = q.cx; tcz_ = q.cz; paintStart(i); panel_ = 0; return changed; }
        if (sb("ورّني", false)) { follow_ = false; tcx_ = q.cx; tcz_ = q.cz; }
        y += 50 * u; }
      if (del >= 0) { if (claims[del].tex) freeTex_.push_back(claims[del].tex); claims.erase(claims.begin() + del); inClaim_ = -1; changed = true; }
      if (claims.empty()) txt(dl, bf, 13 * u, {x1, y}, IM_COL32(180, 180, 180, 255), "ما فيه حدود في هذا العالم للحين", 1, false);
    } else if (panel_ == 4) {
      txt(dl, df, 20 * u, {x1, y}, IM_COL32(255, 222, 40, 255), form_.edit >= 0 ? "تعديل الحدود" : "حدود جديدة", 1); y += 34 * u;
      label("الاسم"); { const ImVec2 f0(x0, y), f1(x1, y + 34 * u); dl->AddRectFilled(f0, f1, IM_COL32(8, 9, 11, 255), 5 * u); dl->AddRect(f0, f1, IM_COL32(255, 222, 40, 255), 5 * u, 0, 1.5f * u);
        const bool blink = std::fmod(ImGui::GetTime(), 1.0) < .5; txt(dl, bf, 15 * u, {x1 - 10 * u, y + 7 * u}, form_.name.empty() ? IM_COL32(120, 120, 120, 255) : IM_COL32(255, 255, 255, 255), form_.name.empty() ? std::string("مثلًا: مملكة الصحراء") : form_.name + (blink ? "|" : ""), 1, false); y += 46 * u; }
      label("النوع"); form_.kind = 3 - chips({"مملكة", "دولة", "مدينة", "منطقة"}, 3 - form_.kind);
      label("اللون"); { const float sw = (x1 - x0 - 9 * 5 * u) / 10; for (int i = 0; i < 10; i++) { const float xa = x1 - (i + 1) * sw - i * 5 * u; const ImVec2 s0(xa, y), s1(xa + sw, y + sw);
          dl->AddRectFilled(s0, s1, WPCOL[i], 4 * u); dl->AddRect(s0, s1, form_.col == WPCOL[i] ? IM_COL32(255, 222, 40, 255) : IM_COL32(0, 0, 0, 255), 4 * u, 0, (form_.col == WPCOL[i] ? 3 : 1.5f) * u);
          if (hover(s0, s1) && ImGui::IsMouseClicked(0)) form_.col = WPCOL[i]; } y += sw + 14 * u; }
      { char ab[96]; if (form_.n >= 1000000) std::snprintf(ab, sizeof ab, "المساحة %.2f كم² (كل بكسل بلوكة)", form_.n / 1e6); else std::snprintf(ab, sizeof ab, "المساحة %d م² (كل بكسل بلوكة)", form_.n); txt(dl, bf, 12 * u, {x1, y}, IM_COL32(190, 190, 190, 255), ab, 1, false); y += 30 * u; }
      const float hw = (x1 - x0 - 8 * u) / 2;
      if (btn(dl, {x1 - hw, y}, {x1, y + 36 * u}, "حفظ", true, u)) { std::string nm = form_.name; while (!nm.empty() && nm.back() == ' ') nm.pop_back();
        if (nm.empty()) { if (say) say("اكتب اسم للحدود"); }
        else if (claimRLE(form_.m, form_.w, form_.h).size() > 400000) { if (say) say("المنطقة كبيرة ومعقدة مرة، صغّرها شوي"); }
        else { Claim q; q.name = nm; q.kind = form_.kind; q.col = form_.col; q.x0 = form_.x0; q.z0 = form_.z0; q.w = form_.w; q.h = form_.h; q.m = form_.m; claimPrep(q);
          if (form_.edit >= 0 && form_.edit < (int)claims.size()) { if (claims[form_.edit].tex) freeTex_.push_back(claims[form_.edit].tex); claims[form_.edit] = std::move(q); } else claims.push_back(std::move(q));
          inClaim_ = -1; inClaimInit_ = false; if (say) say("انحفظت «" + nm + "» مع العالم"); panel_ = 3; changed = true; SDL_StopTextInput(); } }
      if (btn(dl, {x0, y}, {x0 + hw, y + 36 * u}, "إلغاء", false, u)) { panel_ = 3; SDL_StopTextInput(); }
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
        if (teleport && me.creative && sb("انتقل", false)) { teleport(p.x, p.z, 0); closeMap(); return changed; }
        y += 50 * u; }
      if (del >= 0) wps.erase(wps.begin() + del);
      if (wps.empty()) txt(dl, bf, 13 * u, {x1, y}, IM_COL32(180, 180, 180, 255), "ما فيه نقاط. اضغط B في اللعب أو كلك يمين على الخريطة", 1, false);
    }
  }
  // painting a territory: the bar of tools
  if (paint_) { Paint& P_ = *paint_; dl->AddRectFilled(tba, tbb, IM_COL32(16, 18, 22, 240), 8 * u); dl->AddRect(tba, tbb, IM_COL32(0, 0, 0, 255), 8 * u, 0, 2 * u);
    float x = tbb.x - 10 * u; const float y0 = tba.y + 10 * u, y1 = tbb.y - 10 * u;
    { char ab[64]; if (!P_.count) std::snprintf(ab, sizeof ab, "لوّن على الخريطة"); else if (P_.count >= 1000000) std::snprintf(ab, sizeof ab, "%.2f كم²", P_.count / 1e6); else std::snprintf(ab, sizeof ab, "%d م²", P_.count);
      txt(dl, bf, 14 * u, {x, y0 + 5 * u}, IM_COL32(255, 255, 255, 255), ab, 1, false); x -= std::max(110 * u, txtW(bf, 14 * u, ab)) + 10 * u; }
    auto B2 = [&](const std::string& s, bool on) { const float w = txtW(bf, 13 * u, s) + 18 * u; const bool cl = btn(dl, {x - w, y0}, {x, y1}, s, on, u); x -= w + 5 * u; return cl; };
    if (B2("فرشاة", P_.tool == 0 && !P_.erase)) { P_.tool = 0; P_.erase = false; }
    if (B2("مستطيل", P_.tool == 1 && !P_.erase)) { P_.tool = 1; P_.erase = false; }
    if (B2("ممحاة", P_.erase)) { P_.erase = !P_.erase; if (P_.tool == 2) P_.tool = 0; }
    if (B2("تحريك", P_.tool == 2)) P_.tool = 2;
    x -= 6 * u; static const int SZ[6] = {1, 3, 5, 9, 17, 33}; for (int s : SZ) if (B2(std::to_string(s), P_.size == s)) P_.size = s;
    x -= 6 * u; if (B2("إلغاء", false)) { paintEnd(false); return changed; }
    if (B2("التالي", P_.count > 0) && P_.count > 0) { paintEnd(true); return changed; } }
  // the right-click menu
  if (ctx_ && !want3_ && !globe_) {
    // the picked block: outlined (at least a few pixels), and what you can do there
    const ImVec2 bp((float)(ctr.x + (ctxX_ - .5 - cx_) * ppm_), (float)(ctr.y + (ctxZ_ - .5 - cz_) * ppm_)); const float bs = std::max(6.f * u, (float)ppm_), off = ((float)ppm_ - bs) / 2;
    dl->PushClipRect(a0, a1, true); dl->AddRect({bp.x + off - 1, bp.y + off - 1}, {bp.x + off + bs + 1, bp.y + off + bs + 1}, IM_COL32(0, 0, 0, 255), 0, 0, 3 * u); dl->AddRect({bp.x + off, bp.y + off}, {bp.x + off + bs, bp.y + off + bs}, IM_COL32(255, 222, 40, 255), 0, 0, 2 * u); dl->PopClipRect();
    dl->AddRectFilled(ca, cb, IM_COL32(20, 22, 26, 250), 6 * u); dl->AddRect(ca, cb, IM_COL32(0, 0, 0, 255), 6 * u, 0, 2 * u);
    float y = ca.y + 8 * u; txt(dl, bf, 12 * u, {cb.x - 10 * u, y}, IM_COL32(190, 190, 190, 255), disp2(ctxX_, ctxZ_), 1, false); y += 22 * u;
    if (btn(dl, {ca.x + 8 * u, y}, {cb.x - 8 * u, y + 28 * u}, "نقطة طريق هنا", false, u)) { addWaypoint(ctxX_, ctxZ_, me.y); ctx_ = false; panel_ = 2; } y += 32 * u;
    if (teleport && me.creative) {   // creative: fast travel, and the start point
      if (btn(dl, {ca.x + 8 * u, y}, {cb.x - 8 * u, y + 28 * u}, "انتقال سريع لهنا", false, u)) { ctx_ = false; teleport(ctxX_, ctxZ_, 0); closeMap(); return changed; } y += 32 * u;
      if (btn(dl, {ca.x + 8 * u, y}, {cb.x - 8 * u, y + 28 * u}, "نقطة البداية هنا", false, u)) { ctx_ = false; teleport(ctxX_, ctxZ_, 1); } }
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


// the Earth from far: a globe, drawn on the GPU from the map's own tiles (each tile a small mesh placed on the sphere): every continent
// keeps its real shape and size, the poles included; close up it turns into the flat map
bool WorldMap::screenLL(ImVec2 p, ImVec2 ctr, double gr, double& lon, double& lat) const {
  double lon0, lat0; if (!lonLat(cx_, cz_, lon0, lat0)) return false; const double d2r = eqe::PI / 180, s0 = std::sin(lat0 * d2r), c0 = std::cos(lat0 * d2r);
  const double x = (p.x - ctr.x) / gr, y = -(p.y - ctr.y) / gr, r = std::sqrt(x * x + y * y); if (r >= 1) return false;
  const double c = std::asin(r), sc = std::sin(c), cc = std::cos(c);
  lat = r < 1e-12 ? lat0 : std::asin(std::clamp(cc * s0 + y * sc * c0 / r, -1.0, 1.0)) / d2r; lon = lon0 + std::atan2(x * sc, r * c0 * cc - y * s0 * sc) / d2r; lon = std::fmod(lon + 540.0, 360.0) - 180; return true;
}
void WorldMap::drawGlobe(ImDrawList* dl, ImVec2 ctr, ImVec2 a0, ImVec2 a1, int mode, const Me& me, float alpha) {
  const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); const double gr = ppm_ * eqe::R; double lon0 = 0, lat0 = 0; lonLat(cx_, cz_, lon0, lat0);
  const double d2r = eqe::PI / 180, s0 = std::sin(lat0 * d2r), c0 = std::cos(lat0 * d2r); const int A = (int)(255 * alpha);
  auto P = [&](double lo, double la, ImVec2& q, double& cz) { const double l = (lo - lon0) * d2r, f = la * d2r, cf = std::cos(f), sf = std::sin(f), cl = std::cos(l);
    cz = s0 * sf + c0 * cf * cl; q = {(float)(ctr.x + cf * std::sin(l) * gr), (float)(ctr.y - (c0 * sf - s0 * cf * cl) * gr)}; return cz > 0; };
  // the air around it, the sea under the tiles
  if (gr < 4 * (a1.y - a0.y)) { dl->AddCircleFilled(ctr, (float)gr * 1.035f, IM_COL32(90, 150, 255, (int)(40 * alpha)), 128); dl->AddCircleFilled(ctr, (float)gr * 1.015f, IM_COL32(120, 180, 255, (int)(70 * alpha)), 128);
    dl->AddCircleFilled(ctr, (float)gr, IM_COL32(26, 62, 150, A), 128); }
  else dl->AddRectFilled(a0, a1, IM_COL32(26, 62, 150, A));
  // which tiles are in view: from a grid of points over the screen
  const int L = std::min(lmax_, levelFor(ppm_) + 1); const double tmL = (double)TS * (1 << L); const int tm = mode == 3 ? 3 : mode == 4 ? 4 : 1;   // one level coarser than flat: smoother on the curve
  std::set<std::pair<int64_t, int64_t>> vis; const int NX = 48, NY = 28;
  for (int j = 0; j <= NY; j++) for (int i = 0; i <= NX; i++) { double lo, la; const ImVec2 sp(a0.x + (a1.x - a0.x) * i / NX, a0.y + (a1.y - a0.y) * j / NY); if (!screenLL(sp, ctr, gr, lo, la)) continue;
    double X, Z; eqe::fwd(lo, la, X, Z); const int64_t tx = (int64_t)std::floor(X / tmL), tz = (int64_t)std::floor(Z / tmL);
    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { const int64_t x2 = tx + dx, z2 = tz + dz; if (x2 >= 0 && z2 >= 0 && x2 * tmL < wx_ && z2 * tmL < wz_) vis.insert({x2, z2}); } }
  if (vis.size() > 400) return;
  for (auto& [tx, tz] : vis) want(tile(L, tx, tz));
  const int N = 16; const double X0w = 0;
  for (auto& [tx, tz] : vis) {
    Tile& t = tile(L, tx, tz); uint64_t tex = 0; double ux0 = 0, uz0 = 0, us = 1;   // the tile, or the coarser one over it
    if (ensureTex(t, tm)) tex = t.tex;
    else for (int L2 = L + 1; L2 <= lmax_ && !tex; L2++) { const double tm2 = (double)TS * (1 << L2); const int64_t px = (int64_t)std::floor(tx * tmL / tm2), pz = (int64_t)std::floor(tz * tmL / tm2);
      auto f = tiles_.find(tkey(L2, px, pz)); if (f == tiles_.end()) { want(tile(L2, px, pz)); continue; } f->second.used = frame_; if (!ensureTex(f->second, tm)) continue;
      tex = f->second.tex; ux0 = (tx * tmL - px * tm2) / tm2; uz0 = (tz * tmL - pz * tm2) / tm2; us = tmL / tm2; }
    if (!tex) continue;
    // the mesh: each grid point taken back to longitude / latitude (points past the Earth's edge held on it) and put on the sphere
    ImVec2 q[N + 1][N + 1], uv[N + 1][N + 1]; float cz[N + 1][N + 1];
    const double xm = eqe::xMax() * eqe::R, ym = eqe::yMax() * eqe::R, tin = 1.5 * (1 << L);
    auto onEdge = [&](double X, double Z, double inset, double& lo, double& la, double& Xu) {   // a point, held on the Earth (past the edge: the same latitude at ±180°)
      Xu = X; if (eqe::inv(X, Z, lo, la)) return;
      const double y = ym - Z, t0 = y / eqe::R; double th = t0 / eqe::A1; for (int k = 0; k < 8; k++) th -= (eqe::yOf(th) - t0) / eqe::dyOf(th);
      la = std::asin(std::clamp(2 * std::sin(th) / eqe::S3, -1.0, 1.0)) / d2r; lo = X < xm ? -180 : 180; double X2, Z2; eqe::fwd(lo * .99999, la, X2, Z2); Xu = X2 + (X < xm ? inset : -inset); };
    for (int j = 0; j <= N; j++) for (int i = 0; i <= N; i++) {
      const double X = X0w + (tx + (double)i / N) * tmL, Z = (tz + (double)j / N) * tmL; double lo, la, Xu, lo2, la2, Xu2;
      onEdge(X, std::clamp(Z, 1.0, 2 * ym - 1), 0, lo, la, Xu);                          // where it sits on the sphere (right to the poles)
      const double Zu = std::clamp(Z, tin, 2 * ym - tin); onEdge(X, Zu, tin, lo2, la2, Xu2);   // the colour from a pixel and a half inside the edge, not the sea past it
      double c; P(lo, la, q[j][i], c); cz[j][i] = (float)c;
      uv[j][i] = {(float)(ux0 + (Xu2 / tmL - tx) * us), (float)(uz0 + (Zu / tmL - tz) * us)}; (void)Xu; (void)lo2; (void)la2; }
    const uint64_t st = smoothTex(tex); dl->PushTextureID((ImTextureID)(intptr_t)st);
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
      if (cz[j][i] <= 0 || cz[j][i + 1] <= 0 || cz[j + 1][i] <= 0 || cz[j + 1][i + 1] <= 0) continue;
      dl->PrimReserve(6, 4); const ImDrawIdx b = (ImDrawIdx)dl->_VtxCurrentIdx;
      auto V = [&](int jj, int ii) { const float sh = .72f + .28f * cz[jj][ii]; const int c = (int)(255 * sh); dl->PrimWriteVtx(q[jj][ii], uv[jj][ii], IM_COL32(c, c, c, A)); };
      V(j, i); V(j, i + 1); V(j + 1, i + 1); V(j + 1, i);
      dl->PrimWriteIdx(b); dl->PrimWriteIdx((ImDrawIdx)(b + 1)); dl->PrimWriteIdx((ImDrawIdx)(b + 2)); dl->PrimWriteIdx(b); dl->PrimWriteIdx((ImDrawIdx)(b + 2)); dl->PrimWriteIdx((ImDrawIdx)(b + 3)); }
    dl->PopTextureID();
  }
  if (mode == 2 && gr < 4 * (a1.y - a0.y)) dl->AddCircleFilled(ctr, (float)gr, IM_COL32(3, 6, 26, (int)(150 * alpha)), 128);
  if (alpha < .5f) return;
  // borders and names on the side facing you
  ImFont* bf = bodyFont(); std::vector<ImVec2> pts; const ImU32 bc = mode == 4 ? IM_COL32(92, 60, 30, 200) : IM_COL32(255, 255, 255, 120);
  if (borders_ || mode == 4) for (const Country& c : countries_) {
    for (auto& ring : c.ll) { pts.clear(); const size_t stp = gr > 3000 ? 1 : 2; for (size_t k = 0; k < ring.size(); k += stp) { ImVec2 qq; double cc; if (P(ring[k][0], ring[k][1], qq, cc)) pts.push_back(qq); else { if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), bc, 0, 1.f * u); pts.clear(); } }
      if (pts.size() > 1) dl->AddPolyline(pts.data(), (int)pts.size(), bc, 0, 1.f * u); }
    ImVec2 qq; double cc; const double side = std::sqrt(c.area) * 1000 / eqe::R * gr; if (side > 50 * u && P(c.lon0, c.lat0, qq, cc)) { const float fs = (float)std::clamp(side / 7, 11.0 * u, 22.0 * u); txt(dl, bf, fs, {qq.x, qq.y - fs * .6f}, mode == 4 ? IM_COL32(70, 40, 18, 255) : IM_COL32(255, 255, 255, 230), c.name, .5f, mode != 4); } }
  ImVec2 qq; double cc, plo, pla; if (lonLat(me.x, me.z, plo, pla) && P(plo, pla, qq, cc)) { dl->AddCircleFilled(qq, 6 * u, IM_COL32(232, 66, 63, 255)); dl->AddCircle(qq, 6 * u, IM_COL32(255, 255, 255, 255), 0, 2 * u); }
  for (auto& w : wps) if (w.on && lonLat(w.x, w.z, plo, pla) && P(plo, pla, qq, cc)) { const float s2 = 5 * u; dl->AddQuadFilled({qq.x, qq.y - s2}, {qq.x + s2, qq.y}, {qq.x, qq.y + s2}, {qq.x - s2, qq.y}, w.col); }
}


// the solar system (a first version): zoomed out past the whole Earth, the Sun and its planets come into view; you can point at them
ImVec2 WorldMap::spaceView(ImDrawList* dl, ImVec2 ctr, ImVec2 a0, ImVec2 a1, double minP, double minSpace) {
  const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); const float ah = a1.y - a0.y; ImGuiIO& io = ImGui::GetIO();
  double sp = std::clamp(std::log(minP / ppm_) / std::log(minP / minSpace), 0.0, 1.0); sp = sp * sp * (3 - 2 * sp);
  const double gr = ppm_ * eqe::R, D = std::exp(std::log(ah * 40.0) + (std::log(ah * .2) - std::log(ah * 40.0)) * sp);   // the Earth–Sun distance on screen
  struct Pl { const char* n; double au, r; ImU32 c; double ang; };
  // where they are today (mean longitudes, near enough for a picture)
  const double days = (double)std::time(nullptr) / 86400.0 - 10957.5;
  static const struct { const char* n; double au, r, L0, per; ImU32 c; } B[8] = {{"عطارد", .387, .38, 252.25, 87.97, IM_COL32(170, 160, 150, 255)}, {"الزهرة", .723, .95, 181.98, 224.7, IM_COL32(230, 200, 140, 255)},
    {"الأرض", 1, 1, 100.46, 365.256, IM_COL32(80, 140, 230, 255)}, {"المريخ", 1.524, .53, 355.45, 686.98, IM_COL32(210, 110, 70, 255)}, {"المشتري", 5.203, 11.2, 34.4, 4332.6, IM_COL32(215, 180, 140, 255)},
    {"زحل", 9.537, 9.45, 49.94, 10759.2, IM_COL32(225, 205, 150, 255)}, {"أورانوس", 19.19, 4.0, 313.23, 30688.5, IM_COL32(160, 220, 230, 255)}, {"نبتون", 30.07, 3.88, 304.88, 60182, IM_COL32(90, 120, 230, 255)}};
  auto orbit = [&](double au) { return D * std::sqrt(au); };   // squeezed so the outer planets fit
  const double eAng = (B[2].L0 + 360 * days / B[2].per) * eqe::PI / 180; const ImVec2 eRel((float)(std::cos(eAng) * orbit(1)), (float)(-std::sin(eAng) * orbit(1)));
  // the view slides from the Earth to the Sun
  const ImVec2 sun(ctr.x - eRel.x * (float)(1 - sp), ctr.y - eRel.y * (float)(1 - sp));
  for (int k = 0; k < 140; k++) { const uint32_t h = hash2(k, 7, 99); const float x = a0.x + (h & 0xffff) / 65535.f * (a1.x - a0.x), y = a0.y + ((h >> 16) & 0xffff) / 65535.f * ah;
    dl->AddCircleFilled({x, y}, (k % 7 == 0 ? 1.4f : .8f) * u, IM_COL32(255, 255, 255, (int)(60 + 120 * sp))); }   // stars
  const float sunR = (float)std::clamp(gr * 109, 6.0 * u, D * .35);
  dl->AddCircleFilled(sun, sunR * 1.6f, IM_COL32(255, 200, 80, 40), 64); dl->AddCircleFilled(sun, sunR, IM_COL32(255, 214, 90, 255), 64);
  ImFont* bf = bodyFont(); int hov = -1; float hovR = 0; ImVec2 hovP; ImVec2 earth;
  for (int k = 0; k < 8; k++) { const double a = (B[k].L0 + 360 * days / B[k].per) * eqe::PI / 180, r = orbit(B[k].au); const ImVec2 p((float)(sun.x + std::cos(a) * r), (float)(sun.y - std::sin(a) * r));
    dl->AddCircle(sun, (float)r, IM_COL32(255, 255, 255, (int)(40 * sp + 10)), 128, 1.f * u);
    if (k == 2) { earth = p; continue; }
    const float pr = (float)std::max(3.0 * u, gr * B[k].r); dl->AddCircleFilled(p, pr, B[k].c, 48);
    if (k == 5) dl->AddEllipse(p, {pr * 2.2f, pr * .7f}, IM_COL32(230, 210, 160, 200), 0, 48, 1.5f * u);
    if (std::hypot(io.MousePos.x - p.x, io.MousePos.y - p.y) < std::max(pr, 10 * u)) { hov = k; hovR = pr; hovP = p; }
    if (sp > .35) txt(dl, bf, 12 * u, {p.x, p.y + pr + 3 * u}, IM_COL32(230, 230, 230, (int)(255 * std::min(1.0, (sp - .35) * 3))), B[k].n, .5f); }
  if (sp > .35) txt(dl, bf, 12 * u, {earth.x, earth.y + (float)std::max(3.0 * u, gr) + 3 * u}, IM_COL32(230, 230, 230, (int)(255 * std::min(1.0, (sp - .35) * 3))), "الأرض", .5f);
  if (std::hypot(io.MousePos.x - sun.x, io.MousePos.y - sun.y) < sunR) { hov = 8; hovP = sun; hovR = sunR; }
  if (hov >= 0) { const std::string n = hov == 8 ? "الشمس" : B[hov].n; dl->AddCircle(hovP, hovR + 4 * u, IM_COL32(255, 222, 40, 255), 48, 2 * u);
    const std::string t = n + " · ما تقدر تدخله حالياً"; const float w = txtW(bf, 14 * u, t) + 20 * u; dl->AddRectFilled({hovP.x - w / 2, hovP.y - hovR - 40 * u}, {hovP.x + w / 2, hovP.y - hovR - 12 * u}, IM_COL32(0, 0, 0, 190), 6 * u);
    txt(dl, bf, 14 * u, {hovP.x, hovP.y - hovR - 36 * u}, IM_COL32(255, 255, 255, 255), t, .5f, false); }
  return earth;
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


// ---------------------------------------------------------------- territories
void WorldMap::claimPrep(Claim& c) {
  long long n = 0; double sx = 0, sz = 0; for (int z = 0; z < c.h; z++) for (int x = 0; x < c.w; x++) if (c.m[(size_t)z * c.w + x]) { n++; sx += x; sz += z; }
  c.n = (int)n; c.cx = c.x0 + (n ? sx / n : c.w / 2.0) + .5; c.cz = c.z0 + (n ? sz / n : c.h / 2.0) + .5; c.tex = 0; }
bool WorldMap::claimHas(const Claim& c, int x, int z) const { const int X = x - c.x0, Z = z - c.z0; return X >= 0 && Z >= 0 && X < c.w && Z < c.h && c.m[(size_t)Z * c.w + X]; }
// its picture: the inside faint, the edge strong (big ones at a coarser scale: at most 1024 pixels a side)
void WorldMap::claimTex(Claim& c) {
  const int f = std::max(1, (int)std::ceil(std::max(c.w, c.h) / 1024.0)), W = (c.w + f - 1) / f, H = (c.h + f - 1) / f; c.tf = f;
  std::vector<uint8_t> s((size_t)W * H, 0); for (int z = 0; z < c.h; z++) for (int x = 0; x < c.w; x++) if (c.m[(size_t)z * c.w + x]) s[(size_t)(z / f) * W + x / f] = 1;
  std::vector<uint8_t> px((size_t)W * H * 4, 0); const uint8_t r = c.col & 255, g = (c.col >> 8) & 255, b = (c.col >> 16) & 255;
  for (int z = 0; z < H; z++) for (int x = 0; x < W; x++) { const size_t i = (size_t)z * W + x; if (!s[i]) continue; const bool edge = x == 0 || z == 0 || x == W - 1 || z == H - 1 || !s[i - 1] || !s[i + 1] || !s[i - W] || !s[i + W];
    px[i * 4] = r; px[i * 4 + 1] = g; px[i * 4 + 2] = b; px[i * 4 + 3] = edge ? 235 : 62; }
  c.tex = mk_(px.data(), W, H); }
void WorldMap::drawClaims(ImDrawList* dl, ImVec2 c0, ImVec2 c1, ImVec2 ctr, double cx, double cz, double ppm, bool mini) {
  const float u = std::max(.7f, ImGui::GetIO().DisplaySize.y / 900.f); ImFont* bf = bodyFont();
  for (auto& c : claims) { const ImVec2 p0((float)(ctr.x + (c.x0 - cx) * ppm), (float)(ctr.y + (c.z0 - cz) * ppm)), p1((float)(ctr.x + (c.x0 + c.w - cx) * ppm), (float)(ctr.y + (c.z0 + c.h - cz) * ppm));
    if (p1.x < c0.x || p1.y < c0.y || p0.x > c1.x || p0.y > c1.y) continue;
    if (!c.tex) claimTex(c); if (!c.tex) continue;
    const int f = c.tf; const ImVec2 q1((float)(ctr.x + (c.x0 + ((c.w + f - 1) / f) * f - cx) * ppm), (float)(ctr.y + (c.z0 + ((c.h + f - 1) / f) * f - cz) * ppm));
    dl->AddImage((ImTextureID)(intptr_t)c.tex, p0, q1);
    if (!mini && (p1.x - p0.x) > 60 * u) { const ImVec2 lp((float)(ctr.x + (c.cx - cx) * ppm), (float)(ctr.y + (c.cz - cz) * ppm)); txt(dl, bf, 14 * u, {lp.x, lp.y - 9 * u}, IM_COL32(255, 255, 255, 255), c.name, .5f); } }
  // what is being painted
  if (!paint_ || mini) return; Paint& P_ = *paint_; const ImU32 pc = (P_.col & 0x00ffffff) | 0x8c000000;
  for (auto& [k, t] : P_.t) { const int tx = (int)(k >> 32), tz = (int)(int32_t)(k & 0xffffffff); const float bx = (float)(ctr.x + (tx * 64 - cx) * ppm), bz = (float)(ctr.y + (tz * 64 - cz) * ppm), e = (float)(64 * ppm);
    if (bx > c1.x || bz > c1.y || bx + e < c0.x || bz + e < c0.y) continue;
    for (int z = 0; z < 64; z++) { int x = 0; while (x < 64) { if (!t[z * 64 + x]) { x++; continue; } const int s = x; while (x < 64 && t[z * 64 + x]) x++;
        dl->AddRectFilled({bx + (float)(s * ppm), bz + (float)(z * ppm)}, {bx + (float)(x * ppm), bz + (float)((z + 1) * ppm)}, pc); } } }
  if (P_.rect) { const double x0 = std::floor(std::min(P_.rx0, P_.rx1)), x1 = std::floor(std::max(P_.rx0, P_.rx1)) + 1, z0 = std::floor(std::min(P_.rz0, P_.rz1)), z1 = std::floor(std::max(P_.rz0, P_.rz1)) + 1;
    const ImVec2 a((float)(ctr.x + (x0 - cx) * ppm), (float)(ctr.y + (z0 - cz) * ppm)), b((float)(ctr.x + (x1 - cx) * ppm), (float)(ctr.y + (z1 - cz) * ppm));
    dl->AddRectFilled(a, b, P_.erase ? IM_COL32(0, 0, 0, 90) : (P_.col & 0x00ffffff) | 0x5a000000); dl->AddRect(a, b, IM_COL32(255, 255, 255, 255), 0, 0, 1.5f * u);
    txt(dl, bf, 12 * u, {b.x + 6 * u, b.y + 4 * u}, IM_COL32(255, 255, 255, 255), std::to_string((int)(x1 - x0)) + " × " + std::to_string((int)(z1 - z0)), 0); }
}
void WorldMap::paintPx(int x, int z, int v) {
  Paint& P_ = *paint_; const int tx = (int)std::floor(x / 64.0), tz = (int)std::floor(z / 64.0); const int64_t k = ((int64_t)tx << 32) ^ (uint32_t)tz;
  auto it = P_.t.find(k); if (it == P_.t.end()) { if (!v) return; it = P_.t.emplace(k, std::vector<uint8_t>(64 * 64, 0)).first; }
  uint8_t& c = it->second[(z - tz * 64) * 64 + (x - tx * 64)]; if (c == v) return; c = (uint8_t)v; P_.count += v ? 1 : -1; }
void WorldMap::paintBrush(double gx, double gz) {
  Paint& P_ = *paint_; if (P_.count > 3000000 && !P_.erase) { if (say) say("وصلت الحد الأقصى للمساحة"); return; }
  const int s = P_.size, x0 = (int)std::floor(gx) - (s - 1) / 2, z0 = (int)std::floor(gz) - (s - 1) / 2; for (int z = 0; z < s; z++) for (int x = 0; x < s; x++) paintPx(x0 + x, z0 + z, P_.erase ? 0 : 1); }
void WorldMap::paintStart(int edit) {
  paint_ = std::make_unique<Paint>(); paint_->edit = edit; paint_->col = edit >= 0 ? claims[edit].col : WPCOL[claims.size() % 8]; ctx_ = false;
  if (edit >= 0) { const Claim& c = claims[edit]; for (int z = 0; z < c.h; z++) for (int x = 0; x < c.w; x++) if (c.m[(size_t)z * c.w + x]) paintPx(c.x0 + x, c.z0 + z, 1); }
  if (say) say(edit >= 0 ? "عدّل البكسلات: لوّن أو امسح" : "لوّن البلوكات اللي تبيها تكون منطقتك"); }
void WorldMap::paintEnd(bool ok) {
  if (!paint_) return; std::unique_ptr<Paint> P_ = std::move(paint_); if (!ok || !P_->count) return;
  int x0 = INT32_MAX, z0 = INT32_MAX, x1 = INT32_MIN, z1 = INT32_MIN;
  for (auto& [k, t] : P_->t) { const int tx = (int)(k >> 32), tz = (int)(int32_t)(k & 0xffffffff); for (int i = 0; i < 64 * 64; i++) if (t[i]) { const int x = tx * 64 + i % 64, z = tz * 64 + i / 64; x0 = std::min(x0, x); x1 = std::max(x1, x); z0 = std::min(z0, z); z1 = std::max(z1, z); } }
  const int w = x1 - x0 + 1, h = z1 - z0 + 1; if (w > 4000 || h > 4000) { if (say) say("المنطقة أكبر من 4 كم، صغّرها"); paint_ = std::move(P_); return; }
  form_ = Form(); form_.x0 = x0; form_.z0 = z0; form_.w = w; form_.h = h; form_.m.assign((size_t)w * h, 0); form_.n = P_->count; form_.edit = P_->edit; form_.col = P_->col;
  for (auto& [k, t] : P_->t) { const int tx = (int)(k >> 32), tz = (int)(int32_t)(k & 0xffffffff); for (int i = 0; i < 64 * 64; i++) if (t[i]) form_.m[(size_t)(tz * 64 + i / 64 - z0) * w + (tx * 64 + i % 64 - x0)] = 1; }
  if (form_.edit >= 0 && form_.edit < (int)claims.size()) { form_.name = claims[form_.edit].name; form_.kind = claims[form_.edit].kind; }
  panel_ = 4; SDL_StartTextInput(); }
void WorldMap::textIn(const char* s) { if (form_.name.size() < 120) form_.name += s; }
void WorldMap::keyIn(int sym) {
  if (sym == SDLK_BACKSPACE) { std::string& t = form_.name; while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back(); if (!t.empty()) t.pop_back(); }
  else if (sym == SDLK_ESCAPE) { panel_ = 3; SDL_StopTextInput(); } }
std::string WorldMap::claimCheck(double x, double z) {
  int hit = -1, best = INT32_MAX; const int bx = (int)std::floor(x), bz = (int)std::floor(z);
  for (size_t i = 0; i < claims.size(); i++) if (claims[i].n < best && claimHas(claims[i], bx, bz)) { best = claims[i].n; hit = (int)i; }
  if (!inClaimInit_) { inClaimInit_ = true; inClaim_ = hit; return std::string(); }
  if (hit == inClaim_) return std::string(); static const char* KN[4] = {"منطقة", "مدينة", "دولة", "مملكة"}; const int was = inClaim_; inClaim_ = hit;
  if (hit >= 0) return std::string("دخلت ") + KN[claims[hit].kind] + " «" + claims[hit].name + "»";
  if (was >= 0 && was < (int)claims.size()) return std::string("طلعت من ") + KN[claims[was].kind] + " «" + claims[was].name + "»";
  return std::string(); }
void WorldMap::paintTest(double x0, double z0, double x1, double z1, const std::string& name) {
  paintStart(-1); for (int z = (int)z0; z <= (int)z1; z++) for (int x = (int)x0; x <= (int)x1; x++) paintPx(x, z, 1); paintEnd(true); form_.name = name; form_.kind = 2;
  Claim q; q.name = name; q.kind = 2; q.col = form_.col; q.x0 = form_.x0; q.z0 = form_.z0; q.w = form_.w; q.h = form_.h; q.m = form_.m; claimPrep(q); claims.push_back(std::move(q)); panel_ = 3; SDL_StopTextInput(); }

}  // namespace blocki
