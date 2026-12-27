// BLOCK I (C++): the far view (see lod.h).
#include "lod.h"
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include "mats_data.h"
#include "renderer.h"

namespace blocki {
FarLand::FarLand(const WorldCfg& cfg, std::vector<uint8_t> grassTile, int tw) : cfg_(cfg), grass_(std::move(grassTile)), gtw_(tw) { th_ = std::thread([this] { work(); }); }
static double toLinD(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
static double toSrgbD(double c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055; }
// the near grass's look from far away: the mean light of its pixels, each tinted as the G-buffer does (green pixels x tint x 2.5)
glm::vec3 FarLand::grassColor(const double* t) {
  const int64_t key = (int64_t)std::lround(t[0] * 255) | ((int64_t)std::lround(t[1] * 255) << 8) | ((int64_t)std::lround(t[2] * 255) << 16);
  auto it = grassCache_.find(key); if (it != grassCache_.end()) return it->second;
  glm::dvec3 sum(0); int n = 0;
  for (int i = 0; i + 3 < (int)grass_.size(); i += 4) { if (grass_[i + 3] < 128) continue; glm::dvec3 p(grass_[i] / 255.0, grass_[i + 1] / 255.0, grass_[i + 2] / 255.0);
    const double gm = std::clamp((p.g - std::max(p.r, p.b) - 0.02) / 0.08, 0.0, 1.0); const double sm = gm * gm * (3 - 2 * gm);
    const glm::dvec3 tinted = glm::clamp(p * glm::dvec3(t[0], t[1], t[2]) * 2.5, 0.0, 1.0); p = p + (tinted - p) * sm;
    sum += glm::dvec3(toLinD(p.r), toLinD(p.g), toLinD(p.b)); n++; }
  glm::vec3 c = n ? glm::vec3((float)toSrgbD(sum.r / n), (float)toSrgbD(sum.g / n), (float)toSrgbD(sum.b / n)) : glm::vec3(0.3f, 0.6f, 0.2f);
  grassCache_[key] = c; return c; }
FarLand::~FarLand() { quit_ = true; cv_.notify_all(); if (th_.joinable()) th_.join(); for (auto& [k, t] : tiles_) { t.land.free(); t.sea.free(); } }

static int stepFor(double d) { return d < 520 ? 2 : d < 1040 ? 4 : 8; }

void FarLand::update(const glm::vec3& focus, int detailR, int viewR, const Chunks& near) {
  // finished tiles go to the graphics card
  { std::deque<Out> d; { std::lock_guard<std::mutex> l(m_); d.swap(done_); }
    for (auto& o : d) { auto it = tiles_.find({o.tx, o.tz}); if (it == tiles_.end()) continue; Tile& t = it->second; t.busy = false; t.step = o.step;
      uploadPart(t.land, *o.land); if (o.sea->i.empty()) t.sea.free(); else uploadPart(t.sea, *o.sea); } }
  const double R = viewR * 16.0; const int CPT = TILE / 16;   // chunks per tile
  const int pcx = (int)std::floor(focus.x / 16.0), pcz = (int)std::floor(focus.z / 16.0);
  const int ftx = (int)std::floor(focus.x / TILE), ftz = (int)std::floor(focus.z / TILE), TR = (int)std::ceil(R / TILE) + 1;
  for (auto& [k, t] : tiles_) t.want = false;
  std::vector<std::pair<double, Job>> ask;
  for (int dz = -TR; dz <= TR; dz++) for (int dx = -TR; dx <= TR; dx++) {
    const int tx = ftx + dx, tz = ftz + dz; const double cx = (tx + 0.5) * TILE - focus.x, cz = (tz + 0.5) * TILE - focus.z;
    const double d = std::max(0.0, std::sqrt(cx * cx + cz * cz) - TILE * 0.71); if (d > R) continue;
    // inside the loaded chunks (all of its chunks drawn block by block): not needed
    bool inside = true; for (int z = 0; z < CPT && inside; z++) for (int x = 0; x < CPT && inside; x++) { const int ccx = tx * CPT + x, ccz = tz * CPT + z;
      if (std::max(std::abs(ccx - pcx), std::abs(ccz - pcz)) > detailR || !near.meshed(ccx, ccz)) inside = false; }
    if (inside) continue;
    Tile& t = tiles_[{tx, tz}]; t.tx = tx; t.tz = tz; t.want = true; const int st = stepFor(d);
    if (!t.busy && t.step != st) { t.busy = true; ask.push_back({d, Job{tx, tz, st}}); } }
  for (auto it = tiles_.begin(); it != tiles_.end();) { if (!it->second.want && !it->second.busy) { it->second.land.free(); it->second.sea.free(); it = tiles_.erase(it); } else ++it; }
  if (!ask.empty()) { std::sort(ask.begin(), ask.end(), [](auto& a, auto& b) { return a.first < b.first; });
    { std::lock_guard<std::mutex> l(m_); for (auto& [d, j] : ask) jobs_.push_back(j); std::sort(jobs_.begin(), jobs_.end(), [&](const Job& a, const Job& b) {
        auto dd = [&](const Job& j) { const double x = (j.tx + .5) * TILE - focus.x, z = (j.tz + .5) * TILE - focus.z; return x * x + z * z; }; return dd(a) < dd(b); }); }
    cv_.notify_all(); }
}

void FarLand::work() {
  World w(cfg_);   // its own generator (the generator keeps caches: one per thread)
  for (;;) {
    Job j; { std::unique_lock<std::mutex> l(m_); cv_.wait(l, [&] { return quit_ || !jobs_.empty(); }); if (quit_) return; j = jobs_.front(); jobs_.pop_front(); }
    Out o; build(w, j, o); w.trimCaches(200000); std::lock_guard<std::mutex> l(m_); done_.push_back(std::move(o)); }
}

// the ground's height and top colour at a point, as the generator makes them (the same columns as the loaded chunks' 1 m tops)
void FarLand::build(World& w, const Job& j, Out& o) {
  o.tx = j.tx; o.tz = j.tz; o.step = j.step; o.land = std::make_shared<CpuPart>(); o.sea = std::make_shared<CpuPart>();
  const int N = TILE / j.step + 1, NE = N + 2;   // with a border of one sample on each side (normals)
  const double x0 = j.tx * TILE, z0 = j.tz * TILE;
  std::vector<float> H(NE * NE); std::vector<glm::vec3> col(NE * NE);
  auto lin = [](double c) { return c; };
  for (int zi = 0; zi < NE; zi++) for (int xi = 0; xi < NE; xi++) {
    const double mx = x0 + (xi - 1) * j.step, mz = z0 + (zi - 1) * j.step; const int xc = (int)std::floor(mx / C), zc = (int)std::floor(mz / C);
    const double h = w.deepOn() ? w.terrainH(xc, zc) : w.terrainCells(xc, zc) * C; H[xi + NE * zi] = (float)h;
    const int b = w.biomeAt(mx, mz); glm::vec3 c;
    const double* tint = w.biomeTint(xc, zc);
    if (h < WATER - 0.05) c = glm::vec3(TAVG[4][0], TAVG[4][1], TAVG[4][2]) * 0.8f;                                  // the sea floor: sand
    else if (h < WATER + 0.45 || b == B_desert || b == B_beach) c = glm::vec3(TAVG[4][0], TAVG[4][1], TAVG[4][2]);     // beaches and deserts
    else if (b == B_snow || b == B_snowy_plains || b == B_snowy_slopes) c = glm::vec3(0.93f, 0.95f, 0.98f);
    else c = grassColor(tint);   // grass, coloured by its biome like the near blocks
    col[xi + NE * zi] = c; (void)lin; }
  auto vert = [&](CpuPart& p, glm::vec3 pos, glm::vec3 n, glm::vec3 c) {
    VVert v{}; v.x = pos.x; v.y = pos.y; v.z = pos.z; v.u = 0; v.v = 0; v.r = (uint8_t)std::min(255.f, c.r * 127.5f); v.g = (uint8_t)std::min(255.f, c.g * 127.5f); v.b = (uint8_t)std::min(255.f, c.b * 127.5f); v.ao = 255;
    v.nx = (int8_t)std::lround(n.x * 127); v.ny = (int8_t)std::lround(n.y * 127); v.nz = (int8_t)std::lround(n.z * 127); v.tile = 65535; v.flags = 0;
    p.v.push_back(v); p.mn = glm::min(p.mn, pos); p.mx = glm::max(p.mx, pos); return (uint32_t)p.v.size() - 1; };
  const float DROP = 0.5f;   // a little under the real ground: where both show, the blocks win
  CpuPart& L = *o.land; std::vector<uint32_t> id(N * N);
  for (int zi = 0; zi < N; zi++) for (int xi = 0; xi < N; xi++) {
    const int k = (xi + 1) + NE * (zi + 1); const float hx = H[k + 1] - H[k - 1], hz = H[k + NE] - H[k - NE];
    const glm::vec3 n = glm::normalize(glm::vec3(-hx, 2.f * j.step, -hz));
    id[xi + N * zi] = vert(L, glm::vec3((float)(x0 + xi * j.step), H[k] - DROP, (float)(z0 + zi * j.step)), n, col[k]); }
  for (int zi = 0; zi + 1 < N; zi++) for (int xi = 0; xi + 1 < N; xi++) { const uint32_t a = id[xi + N * zi], b = id[xi + 1 + N * zi], c = id[xi + N * (zi + 1)], d = id[xi + 1 + N * (zi + 1)];
    L.i.insert(L.i.end(), {a, c, b, b, c, d}); }
  // skirts: a strip hanging down around the tile, so tiles of different detail never show a crack between them
  auto skirt = [&](int xi, int zi) { const int k = (xi + 1) + NE * (zi + 1); const uint32_t top = id[xi + N * zi]; const VVert& tv = L.v[top];
    return std::make_pair(top, vert(L, glm::vec3(tv.x, tv.y - 6.f, tv.z), glm::vec3(tv.nx, tv.ny, tv.nz) / 127.f, col[k])); };
  auto edge = [&](int ax, int az, int bx, int bz) { auto A = skirt(ax, az), B = skirt(bx, bz); L.i.insert(L.i.end(), {A.first, A.second, B.first, B.first, A.second, B.second}); };
  for (int i = 0; i + 1 < N; i++) { edge(i, 0, i + 1, 0); edge(i + 1, N - 1, i, N - 1); edge(0, i + 1, 0, i); edge(N - 1, i, N - 1, i + 1); }
  // the sea over the low parts (only the cells that dip under it, at the same small drop as the land)
  CpuPart& S = *o.sea; const glm::vec3 up(0, 1, 0), wc(0.2f, 0.45f, 0.6f); const float wy = (float)WATER - DROP;
  for (int zi = 0; zi + 1 < N; zi++) for (int xi = 0; xi + 1 < N; xi++) {
    auto hh = [&](int x, int z) { return H[(x + 1) + NE * (z + 1)]; };
    if (std::min(std::min(hh(xi, zi), hh(xi + 1, zi)), std::min(hh(xi, zi + 1), hh(xi + 1, zi + 1))) >= (float)WATER) continue;
    const float ax = (float)(x0 + xi * j.step), az = (float)(z0 + zi * j.step), bx = ax + j.step, bz = az + j.step;
    const uint32_t a0 = vert(S, glm::vec3(ax, wy, az), up, wc), b0 = vert(S, glm::vec3(bx, wy, az), up, wc), c0 = vert(S, glm::vec3(ax, wy, bz), up, wc), d0 = vert(S, glm::vec3(bx, wy, bz), up, wc);
    S.i.insert(S.i.end(), {a0, c0, b0, b0, c0, d0}); }
}

void FarLand::draw(pge::Frame& f, const pge::Camera& cam) const {
  const glm::mat4 vp = cam.proj * cam.view;
  auto outside = [&](glm::vec3 mn, glm::vec3 mx) {
    for (int pl = 0; pl < 6; pl++) { int ax = pl / 2; float sg = pl % 2 ? -1.f : 1.f; bool in = false;
      for (int i = 0; i < 8 && !in; i++) { glm::vec4 q = vp * glm::vec4((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z, 1); if (sg * q[ax] <= q.w) in = true; }
      if (!in) return true; }
    return false; };
  for (auto& [k, t] : tiles_) {
    if (!t.want) continue;
    if (t.land.vao && t.land.count) { pge::VoxelDraw v; v.vao = t.land.vao; v.count = t.land.count; v.mn = t.land.mn; v.mx = t.land.mx; v.visible = !outside(t.land.mn, t.land.mx); f.voxels.push_back(v); }
    if (t.sea.vao && t.sea.count && !outside(t.sea.mn - glm::vec3(0, 0.1f, 0), t.sea.mx + glm::vec3(0, 0.1f, 0))) { pge::VoxelDraw v; v.vao = t.sea.vao; v.count = t.sea.count; v.mn = t.sea.mn; v.mx = t.sea.mx; f.voxelWater.push_back(v); } }
}
}  // namespace blocki
