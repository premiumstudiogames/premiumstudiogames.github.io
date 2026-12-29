// BLOCK I (C++): the far view (see lod.h).
#include "lod.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include "mats_data.h"
#include "renderer.h"

namespace blocki {
static inline int64_t ck(int cx, int cz) { return ((int64_t)cx << 32) ^ (uint32_t)cz; }
static double toLinD(double c) { return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); }
static double toSrgbD(double c) { c = std::clamp(c, 0.0, 1.0); return c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1 / 2.4) - 0.055; }
static bool tintedTile(int t) { return t == 0 || t == 1 || t == 13 || t == 14; }   // grass and leaves: coloured by their biome (as the mesher does)

struct CacheHead { char magic[8]; int32_t seed, genv, biov; double wsz, gox, goz, bscale; };
static CacheHead headOf(const WorldCfg& c) { CacheHead h{}; std::memcpy(h.magic, "BLOD0003", 8); h.seed = c.seed; h.genv = c.genv; h.biov = c.biov; h.wsz = c.wsz; h.gox = c.gox; h.goz = c.goz; h.bscale = c.bscale; return h; }

FarLand::FarLand(const WorldCfg& cfg, const std::vector<uint8_t>& atlas, int aw, int ah, const std::string& cacheFile, std::vector<uint8_t> cutoutTiles) : cfg_(cfg), cacheFile_(cacheFile), cutout_(std::move(cutoutTiles)) {
  // each tile's pixels and mean light
  const int T = 30; tw_ = aw / T; tileLin_.assign(T * T, glm::dvec3(0.5)); tilePx_.resize(T * T);
  if (!atlas.empty() && tw_ > 0 && ah / T == tw_)
    for (int t = 0; t < T * T; t++) { auto& px = tilePx_[t]; px.resize((size_t)tw_ * tw_ * 4); const int x0 = (t % T) * tw_, y0 = (t / T) * tw_; glm::dvec3 s(0); int n = 0;
      for (int y = 0; y < tw_; y++) { std::memcpy(&px[(size_t)y * tw_ * 4], &atlas[((size_t)(y0 + y) * aw + x0) * 4], (size_t)tw_ * 4);
        for (int x = 0; x < tw_; x++) { const uint8_t* p = &px[((size_t)y * tw_ + x) * 4]; if (p[3] < 128) continue; s += glm::dvec3(toLinD(p[0] / 255.0), toLinD(p[1] / 255.0), toLinD(p[2] / 255.0)); n++; } }
      if (n) tileLin_[t] = s / (double)n; }
  // the columns kept from earlier games
  if (!cacheFile_.empty()) if (FILE* f = std::fopen(cacheFile_.c_str(), "rb")) {   // past 768 MB it starts again (the far view is remade as you go)
    std::fseek(f, 0, SEEK_END); const long sz = std::ftell(f); std::fseek(f, 0, SEEK_SET); if (sz > 768L * 1024 * 1024) { std::fclose(f); std::remove(cacheFile_.c_str()); f = nullptr; }
    if (f) {
    CacheHead h{}, want = headOf(cfg_);
    if (std::fread(&h, sizeof h, 1, f) == 1 && !std::memcmp(&h, &want, sizeof h)) {
      int32_t xz[2]; ChunkCols c;
      while (std::fread(xz, sizeof xz, 1, f) == 1 && std::fread(c.data(), sizeof(Col), 256, f) == 256) cols_[ck(xz[0], xz[1])] = std::make_shared<ChunkCols>(c);
      nCols_ = (int)cols_.size(); }
    std::fclose(f); } }
  const int n = std::max(1, (int)std::thread::hardware_concurrency() / 2 - 1);
  for (int i = 0; i < n; i++) th_.emplace_back([this, i] { work(i); });
}
FarLand::~FarLand() { quit_ = true; qC_.notify_all(); for (auto& t : th_) if (t.joinable()) t.join(); for (auto& [k, r] : regions_) { r.land.free(); r.sea.free(); } }

glm::vec3 FarLand::tileColor(int tile, const double* t) {
  if (tile < 0 || tile >= (int)tileLin_.size()) return glm::vec3(0.5f);
  if (!t || !tintedTile(tile)) { const glm::dvec3 l = tileLin_[tile]; return glm::vec3((float)toSrgbD(l.r), (float)toSrgbD(l.g), (float)toSrgbD(l.b)); }
  const int64_t key = (int64_t)tile | ((int64_t)std::lround(t[0] * 255) << 12) | ((int64_t)std::lround(t[1] * 255) << 20) | ((int64_t)std::lround(t[2] * 255) << 28);
  { std::lock_guard<std::mutex> l(colorM_); auto it = tinted_.find(key); if (it != tinted_.end()) return it->second; }
  // each pixel tinted as the G-buffer does (the green ones x tint x 2.5), then their mean light
  const auto& px = tilePx_[tile]; glm::dvec3 s(0); int n = 0;
  for (size_t i = 0; i + 3 < px.size(); i += 4) { if (px[i + 3] < 128) continue; glm::dvec3 p(px[i] / 255.0, px[i + 1] / 255.0, px[i + 2] / 255.0);
    const double g = std::clamp((p.g - std::max(p.r, p.b) - 0.02) / 0.08, 0.0, 1.0), sm = g * g * (3 - 2 * g);
    p = p + (glm::clamp(p * glm::dvec3(t[0], t[1], t[2]) * 2.5, 0.0, 1.0) - p) * sm; s += glm::dvec3(toLinD(p.r), toLinD(p.g), toLinD(p.b)); n++; }
  const glm::dvec3 l = n ? s / (double)n : glm::dvec3(0.1, 0.3, 0.05); const glm::vec3 c((float)toSrgbD(l.r), (float)toSrgbD(l.g), (float)toSrgbD(l.b));
  std::lock_guard<std::mutex> lk(colorM_); tinted_[key] = c; return c;
}

// one chunk from the real generator, boiled down to 16 x 16 columns: the highest thing in each 1 m column (ground, tree, mountain), its colour, the sea
void FarLand::makeCols(World& w, int cx, int cz, ChunkCols& out) {
  GenChunk g = w.gen(cx, cz); const int x0 = g.x0, z0 = g.z0;
  auto matOfId = [&](int id) { const size_t i = (size_t)(id - 1) * 8 + 4; return (id > 0 && i < g.rec.size()) ? g.rec[i] : 0; };
  // a 1 m column as fine (20 cm) layers from the top down: what is solid (plants are see-through) and its material
  auto layer = [&](int X, int Z, int fy) -> int {
    if (fy >= HC || fy < 0) { if (g.gc.empty() || fy < CY_MIN || fy >= CY_MAX) return 0; return g.gc[X + CBW * (Z + CBW * ((fy - CY_MIN) / 5))]; }
    for (int j = 0; j < 5; j++) for (int i = 0; i < 5; i++) { const int id = g.g[(X * 5 + i) + CS * ((Z * 5 + j) + CS * fy)]; if (!id) continue;
      const int m = matOfId(id); if (m <= 0 || m >= NMATS || ((MATS[m].has & 1) && MATS[m].k == 1)) continue; return m; }
    return 0; };
  auto tintOf = [&](int X, int Z) { return w.biomeTint(x0 + X * 5 + 2, z0 + Z * 5 + 2); };
  int topFy = CY_MAX - 1; { bool any = false; for (int Y = NCY - 1; Y >= 0; Y--) { for (int i = 0; i < 256 && !any; i++) any = g.gc.size() > (size_t)(i + 256 * Y) && g.gc[i + 256 * Y]; if (any) { topFy = std::max(HC - 1, Y * 5 + CY_MIN + 4); break; } } if (!any) topFy = HC - 1; }
  auto dm = [](double m) { return (int16_t)std::clamp((long)std::lround(m * 10), -32000L, 32000L); };
  for (int Z = 0; Z < 16; Z++) for (int X = 0; X < 16; X++) {
    Col& c = out[X + 16 * Z]; c = Col();
    int fy = topFy, m1 = 0; while (fy >= CY_MIN && !(m1 = layer(X, Z, fy))) fy -= (fy >= HC || fy < 0) ? 5 : 1;
    if (!m1) continue;
    const int top = fy + ((fy >= HC || fy < 0) ? 5 - ((fy - CY_MIN) % 5) : 1);   // the first empty fine layer above it
    int b = fy; while (b > CY_MIN && layer(X, Z, b - 1)) b -= 1;   // the solid run's bottom
    int gfy = b - 1, m2 = 0; const int gapMax = 60;   // something under a gap (at most 12 m down): the ground
    while (gfy >= CY_MIN && b - gfy < gapMax && !(m2 = layer(X, Z, gfy))) gfy--;
    const bool hang = m2 && b - gfy >= 2; const int gm = hang ? m2 : m1; int gTop = hang ? gfy + 1 : top;
    // in the band, the ground's height is the middle of its 25 fine columns (the near blocks' 20 cm steps meet it closely)
    if (gTop > 0 && gTop <= HC) { int hs[25], n = 0;
      for (int j = 0; j < 5; j++) for (int i = 0; i < 5; i++) { int y = std::min(HC - 1, gTop + 2), f = -1;
        for (; y >= std::max(0, gTop - 12); y--) { const int id = g.g[(X * 5 + i) + CS * ((Z * 5 + j) + CS * y)]; if (!id) continue; const int m = matOfId(id);
          if (m <= 0 || m >= NMATS || ((MATS[m].has & 1) && MATS[m].k == 1)) continue; f = y + 1; break; }
        if (f >= 0) hs[n++] = f; }
      if (n) { std::nth_element(hs, hs + n / 2, hs + n); gTop = hs[n / 2]; } }
    c.gh = dm(gTop * C); c.water = gTop * C < WATER - 0.05;
    c.tile = (uint16_t)MATS[gm].t0; c.side = (uint16_t)(tintedTile(MATS[gm].t1) ? MATS[gm].t2 : MATS[gm].t1);
    bool tinted = tintedTile(c.tile); if (tinted) c.fl |= 1;
    if (hang) { c.hb = dm(b * C); c.h = dm(top * C); c.ttile = (uint16_t)MATS[m1].t0; if (tintedTile(c.ttile)) { c.fl |= 2; tinted = true; } if (c.ttile < cutout_.size() && cutout_[c.ttile]) c.fl |= 4; }
    if (tinted) { const double* t = tintOf(X, Z); c.tr = (uint8_t)std::lround(std::min(1.0, t[0] / 2.5) * 255); c.tg = (uint8_t)std::lround(std::min(1.0, t[1] / 2.5) * 255); c.tb = (uint8_t)std::lround(std::min(1.0, t[2] / 2.5) * 255); } }
}

std::shared_ptr<const FarLand::ChunkCols> FarLand::cols(int cx, int cz) { std::lock_guard<std::mutex> l(colsM_); auto it = cols_.find(ck(cx, cz)); return it == cols_.end() ? nullptr : it->second; }
void FarLand::saveCols(int cx, int cz, const ChunkCols& c) {
  if (cacheFile_.empty()) return; std::lock_guard<std::mutex> l(fileM_);
  FILE* f = std::fopen(cacheFile_.c_str(), "ab"); if (!f) return;
  if (std::ftell(f) == 0) { const CacheHead h = headOf(cfg_); std::fwrite(&h, sizeof h, 1, f); }
  const int32_t xz[2] = {cx, cz}; std::fwrite(xz, sizeof xz, 1, f); std::fwrite(c.data(), sizeof(Col), 256, f); std::fclose(f);
}

void FarLand::work(int) {
  World w(cfg_);   // its own generator (the generator keeps caches: one per thread)
  for (;;) {
    MeshJob mj{}; std::pair<int, int> gj; bool isMesh = false;
    { std::unique_lock<std::mutex> l(qM_); qC_.wait_for(l, std::chrono::milliseconds(50), [&] { return quit_ || !meshQ_.empty() || (!genQ_.empty() && !nearBusy_); }); if (quit_) return;
      if (!meshQ_.empty()) { mj = meshQ_.front(); meshQ_.pop_front(); isMesh = true; } else if (!genQ_.empty() && !nearBusy_) { gj = genQ_.front(); genQ_.pop_front(); } else continue; }
    if (isMesh) { MeshOut o; mesh(mj, o); std::lock_guard<std::mutex> l(doneM_); done_.push_back(std::move(o)); continue; }
    if (cols(gj.first, gj.second)) continue;
    auto c = std::make_shared<ChunkCols>(); makeCols(w, gj.first, gj.second, *c); w.trimCaches(200000);
    { std::lock_guard<std::mutex> l(colsM_); cols_[ck(gj.first, gj.second)] = c; } nCols_++; saveCols(gj.first, gj.second, *c);
  }
}

// a region's mesh at its level: blocky columns (tops merged along rows where they match, sides down to the lower neighbour), the sea at its level
void FarLand::mesh(const MeshJob& j, MeshOut& o) {
  o.rx = j.rx; o.rz = j.rz; o.sig = j.sig; o.land = std::make_shared<CpuPart>(); o.sea = std::make_shared<CpuPart>();
  const int s = 1 << j.level, n = REG / s, NE = n + 2; const int cx0 = j.rx * 4, cz0 = j.rz * 4;
  std::map<int64_t, std::shared_ptr<const ChunkCols>> cache;
  auto colAt = [&](int mx, int mz) -> const Col* {   // a 1 m column by world metres (nullptr: not made yet, or drawn as blocks)
    const int cx = (int)std::floor(mx / 16.0), cz = (int)std::floor(mz / 16.0);
    if (cx >= cx0 && cx < cx0 + 4 && cz >= cz0 && cz < cz0 + 4 && (j.skip >> ((cx - cx0) + 4 * (cz - cz0)) & 1)) return nullptr;
    auto it = cache.find(ck(cx, cz)); if (it == cache.end()) it = cache.emplace(ck(cx, cz), cols(cx, cz)).first; if (!it->second) return nullptr;
    return &(*it->second)[(mx - cx * 16) + 16 * (mz - cz * 16)]; };
  // a cell at this level: the ground (the middle height of its columns, the most common top picture) and the hanging part when most of it has one
  struct Cell { float h = -1e9f; bool water = false, ok = false, skip = false, top = false; float tb = 0, th = 0; uint16_t tile = 0, side = 0, ttile = 0; uint8_t fl = 0; glm::vec3 tint{0.5f}; };
  std::vector<Cell> G((size_t)NE * NE);
  const int mx0 = j.rx * REG, mz0 = j.rz * REG;
  auto skipped = [&](int mx, int mz) { const int cx = (int)std::floor(mx / 16.0), cz = (int)std::floor(mz / 16.0);
    return cx >= cx0 && cx < cx0 + 4 && cz >= cz0 && cz < cz0 + 4 && (j.skip >> ((cx - cx0) + 4 * (cz - cz0)) & 1); };
  for (int zi = 0; zi < NE; zi++) for (int xi = 0; xi < NE; xi++) {
    Cell& c = G[xi + NE * zi]; int nn = 0, nw = 0, nt = 0, hs[64]; int hmax = -32768, hbmin = 32767; std::map<uint16_t, int> tiles; const Col* rep = nullptr; const Col* trep = nullptr;
    for (int dz = 0; dz < s; dz++) for (int dx = 0; dx < s; dx++) { const int mx = mx0 + (xi - 1) * s + dx, mz = mz0 + (zi - 1) * s + dz;
      if (skipped(mx, mz)) { c.skip = true; continue; }
      const Col* p = colAt(mx, mz); if (!p || p->gh == -32768) continue;
      if (nn < 64) hs[nn] = p->gh; nn++; nw += p->water; if (++tiles[p->tile] >= 1 && !rep) rep = p;
      if (p->h != -32768) { nt++; hmax = std::max(hmax, (int)p->h); hbmin = std::min(hbmin, (int)p->hb); trep = p; } }
    if (!nn) continue;
    const int k = std::min(nn, 64); std::nth_element(hs, hs + k / 2, hs + k);
    c.ok = true; c.h = hs[k / 2] / 10.f; c.water = nw * 2 > nn;
    uint16_t best = rep->tile; int bn = 0; for (auto& [t, n2] : tiles) if (n2 > bn) { bn = n2; best = t; }
    for (int dz = 0; dz < s && rep->tile != best; dz++) for (int dx = 0; dx < s; dx++) { const Col* p = colAt(mx0 + (xi - 1) * s + dx, mz0 + (zi - 1) * s + dz); if (p && p->tile == best) { rep = p; break; } }
    c.tile = rep->tile; c.side = rep->side; c.fl = rep->fl & 1; c.tint = glm::vec3(rep->tr, rep->tg, rep->tb) / 255.f;
    if (trep && nt * 2 >= nn && hbmin / 10.f > c.h + 0.3f) { c.top = true; c.th = hmax / 10.f; c.tb = hbmin / 10.f; c.ttile = trep->ttile; c.fl |= trep->fl & 6; if (trep->fl & 2) c.tint = glm::vec3(trep->tr, trep->tg, trep->tb) / 255.f; } }
  CpuPart& L = *o.land; CpuPart& S = *o.sea;
  // vertices like the near blocks': the picture by world metres (the region's corner is a whole 64 m, so they line up), tinted grass and leaves, flag 64 = the far view
  auto vert = [&](CpuPart& p, glm::vec3 pos, glm::vec3 nr, uint16_t tile, uint8_t flags, glm::vec3 tint, bool tinted) {
    VVert v{}; v.x = pos.x; v.y = pos.y; v.z = pos.z;
    if (std::fabs(nr.x) > 0.5f) { v.u = pos.z; v.v = pos.y; } else if (std::fabs(nr.y) > 0.5f) { v.u = pos.x; v.v = pos.z; } else { v.u = pos.x; v.v = pos.y; }
    if (tinted) { v.r = (uint8_t)std::lround(tint.r * 255); v.g = (uint8_t)std::lround(tint.g * 255); v.b = (uint8_t)std::lround(tint.b * 255); } else v.r = v.g = v.b = 128;
    v.ao = 255; v.nx = (int8_t)std::lround(nr.x * 127); v.ny = (int8_t)std::lround(nr.y * 127); v.nz = (int8_t)std::lround(nr.z * 127); v.tile = tile; v.flags = (uint8_t)(flags | 64);
    p.v.push_back(v); p.mn = glm::min(p.mn, pos); p.mx = glm::max(p.mx, pos); return (uint32_t)p.v.size() - 1; };
  auto quad = [&](CpuPart& p, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 nr, uint16_t tile, uint8_t flags, glm::vec3 tint, bool tinted) {
    const uint32_t i0 = vert(p, a, nr, tile, flags, tint, tinted), i1 = vert(p, b, nr, tile, flags, tint, tinted), i2 = vert(p, c, nr, tile, flags, tint, tinted), i3 = vert(p, d, nr, tile, flags, tint, tinted);
    p.i.insert(p.i.end(), {i0, i1, i2, i0, i2, i3}); };
  auto side = [&](int xi, int zi, int ox, int oz, float y0, float y1, uint16_t tile, uint8_t flags, glm::vec3 tint, bool tinted) {
    if (y1 <= y0 + 0.01f) return; const float ax = (float)((xi - 1) * s), az = (float)((zi - 1) * s), bx = ax + s, bz = az + s;
    if (ox > 0) quad(L, {bx, y0, az}, {bx, y1, az}, {bx, y1, bz}, {bx, y0, bz}, {1, 0, 0}, tile, flags, tint, tinted);
    else if (ox < 0) quad(L, {ax, y0, bz}, {ax, y1, bz}, {ax, y1, az}, {ax, y0, az}, {-1, 0, 0}, tile, flags, tint, tinted);
    else if (oz > 0) quad(L, {bx, y0, bz}, {bx, y1, bz}, {ax, y1, bz}, {ax, y0, bz}, {0, 0, 1}, tile, flags, tint, tinted);
    else quad(L, {ax, y0, az}, {ax, y1, az}, {bx, y1, az}, {bx, y0, az}, {0, 0, -1}, tile, flags, tint, tinted); };
  for (int zi = 1; zi <= n; zi++) {
    for (int xi = 1; xi <= n;) {   // ground tops, merged along the row where height and picture match
      const Cell& c = G[xi + NE * zi]; if (!c.ok) { xi++; continue; }
      int e = xi + 1; while (e <= n) { const Cell& d = G[e + NE * zi]; if (!d.ok || d.h != c.h || d.tile != c.tile || glm::length(d.tint - c.tint) > 0.01f) break; e++; }
      const float ax = (float)((xi - 1) * s), bx = (float)((e - 1) * s), az = (float)((zi - 1) * s), bz = az + s; const bool tn = c.fl & 1;
      quad(L, {ax, c.h, az}, {ax, c.h, bz}, {bx, c.h, bz}, {bx, c.h, az}, {0, 1, 0}, c.tile, tn ? 32 : 0, c.tint, tn); xi = e; }
    for (int xi = 1; xi <= n; xi++) {
      const Cell& c = G[xi + NE * zi]; if (!c.ok) continue;
      const float ax = (float)((xi - 1) * s), az = (float)((zi - 1) * s), bx = ax + s, bz = az + s;
      const int DX[4] = {1, -1, 0, 0}, DZ[4] = {0, 0, 1, -1};
      for (int k = 0; k < 4; k++) { const Cell& d = G[(xi + DX[k]) + NE * (zi + DZ[k])];
        // the ground's step down; next to the near blocks: nothing (they show there); next to land not made yet: a short skirt
        if (!d.skip) side(xi, zi, DX[k], DZ[k], d.ok ? d.h : c.h - 1.f, c.h, c.side, 0, c.tint, false);
        if (c.top) { float lo = c.tb, hi = c.th;   // the hanging part's sides, where the neighbour's does not cover them
          if (d.ok && d.top) { if (d.th >= hi && d.tb <= lo) continue; if (d.tb <= lo) lo = std::max(lo, d.th); else if (d.th >= hi) hi = std::min(hi, d.tb); }
          const bool tn = c.fl & 2; side(xi, zi, DX[k], DZ[k], lo, hi, c.ttile, (uint8_t)((tn ? 32 : 0) | ((c.fl & 4) ? 16 : 0)), c.tint, tn); } }
      if (c.top) { const bool tn = c.fl & 2; const uint8_t f2 = (uint8_t)((tn ? 32 : 0) | ((c.fl & 4) ? 16 : 0));
        quad(L, {ax, c.th, az}, {ax, c.th, bz}, {bx, c.th, bz}, {bx, c.th, az}, {0, 1, 0}, c.ttile, f2, c.tint, tn); quad(L, {ax, c.tb, az}, {bx, c.tb, az}, {bx, c.tb, bz}, {ax, c.tb, bz}, {0, -1, 0}, c.ttile, f2, c.tint, tn); }
      if (c.water) { const float wy = (float)WATER; const uint32_t i0 = (uint32_t)S.v.size();
        for (glm::vec3 pp : {glm::vec3(ax, wy, az), glm::vec3(ax, wy, bz), glm::vec3(bx, wy, bz), glm::vec3(bx, wy, az)}) { VVert v{}; v.x = pp.x; v.y = pp.y; v.z = pp.z; v.r = 30; v.g = 92; v.b = 128; v.ao = 178; v.ny = 127; v.tile = 65535; v.flags = 64; S.v.push_back(v); S.mn = glm::min(S.mn, pp); S.mx = glm::max(S.mx, pp); }
        S.i.insert(S.i.end(), {i0, i0 + 1, i0 + 2, i0, i0 + 2, i0 + 3}); } }
  }
}

void FarLand::update(const glm::dvec3& focus, int detailR, int viewR, const Chunks& near) {
  { std::deque<MeshOut> d; { std::lock_guard<std::mutex> l(doneM_); d.swap(done_); }   // the far view's meshes go to the GPU a few ms a frame (moving fast made many at once: hitches)
    const auto t0 = std::chrono::steady_clock::now(); size_t n = 0;
    for (; n < d.size(); n++) { if (n > 0 && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() > 3.0) break; auto& o = d[n]; auto it = regions_.find({o.rx, o.rz}); if (it == regions_.end()) continue; Region& r = it->second; r.busy = false; r.built = o.sig;
      const glm::dvec3 at(o.rx * (double)REG, 0, o.rz * (double)REG);   // the region's vertices are local to its corner
      if (o.land->i.empty()) r.land.free(); else uploadPart(r.land, *o.land, false, at); if (o.sea->i.empty()) r.sea.free(); else uploadPart(r.sea, *o.sea, false, at); }
    if (n < d.size()) { std::lock_guard<std::mutex> l(doneM_); done_.insert(done_.begin(), std::make_move_iterator(d.begin() + (long)n), std::make_move_iterator(d.end())); } }
  const int pcx = (int)std::floor(focus.x / 16.0), pcz = (int)std::floor(focus.z / 16.0);
  // the chunks to make: out to the view's end, nearest first (those drawn as blocks near you are left out)
  if (pcx != lastPcx_ || pcz != lastPcz_ || viewR != lastViewR_) {
    lastPcx_ = pcx; lastPcz_ = pcz; lastViewR_ = viewR;
    std::vector<std::pair<int, std::pair<int, int>>> want;
    for (int dz = -viewR; dz <= viewR; dz++) for (int dx = -viewR; dx <= viewR; dx++) { const int d2 = dx * dx + dz * dz; if (d2 > viewR * viewR) continue;
      if (std::max(std::abs(dx), std::abs(dz)) <= detailR - 2) continue; want.push_back({d2, {pcx + dx, pcz + dz}}); }
    std::sort(want.begin(), want.end());
    std::lock_guard<std::mutex> l(qM_); genQ_.clear();
    { std::lock_guard<std::mutex> l2(colsM_); for (auto& [d, p] : want) if (!cols_.count(ck(p.first, p.second))) genQ_.push_back(p); }
    qC_.notify_all(); }
  nearBusy_ = near.pendingJobs() > 0; if (!nearBusy_) qC_.notify_all();
  auto r_new = [&](int rx, int rz) { return !regions_.count({rx, rz}); };
  // the regions: their level by distance, rebuilt when their chunks or the blocks near you change
  const double R = viewR * 16.0; const int frx = (int)std::floor(focus.x / REG), frz = (int)std::floor(focus.z / REG), TR = (int)std::ceil(R / REG) + 1;
  for (auto& [k, r] : regions_) r.want = false;
  std::vector<std::pair<double, MeshJob>> jobs;
  for (int dz = -TR; dz <= TR; dz++) for (int dx = -TR; dx <= TR; dx++) {
    const int rx = frx + dx, rz = frz + dz; const double ox = (rx + 0.5) * REG - focus.x, oz = (rz + 0.5) * REG - focus.z;
    const double d = std::max(0.0, std::sqrt(ox * ox + oz * oz) - REG * 0.71); if (d > R) continue;
    // its level: 1 m columns from the near blocks' edge, then 2, 4, 8 m further out (a 24 m margin before it changes back: no flicker)
    static const double TH[3] = {24 * 16.0, 44 * 16.0, 72 * 16.0};
    int& lv = level_[{rx, rz}]; if (lv < 0 || lv > 3) lv = 0; { int want = d < TH[0] ? 0 : d < TH[1] ? 1 : d < TH[2] ? 2 : 3;
      if (want > lv && d > TH[want - 1] + 24) lv = want; else if (want < lv && d < TH[lv - 1] - 24) lv = want; else if (want != lv && r_new(rx, rz)) lv = want; }
    const int level = lv;
    uint32_t present = 0, skip = 0;
    { std::lock_guard<std::mutex> l(colsM_);
      for (int i = 0; i < 16; i++) { const int ccx = rx * 4 + (i & 3), ccz = rz * 4 + (i >> 2); if (cols_.count(ck(ccx, ccz))) present |= 1u << i;
        if (std::max(std::abs(ccx - pcx), std::abs(ccz - pcz)) <= detailR - 2 && near.meshed(ccx, ccz)) skip |= 1u << i; } }   // the last two rings of near blocks overlap the far view (they trade places by a dither)
    if (!(present & ~skip)) { auto it = regions_.find({rx, rz}); if (it != regions_.end()) it->second.want = false; continue; }
    Region& r = regions_[{rx, rz}]; r.rx = rx; r.rz = rz; r.want = true;
    const uint64_t sig = (uint64_t)level | ((uint64_t)present << 4) | ((uint64_t)skip << 20);
    if (sig != r.built && !r.busy) { r.busy = true; r.sig = sig; jobs.push_back({d, MeshJob{rx, rz, level, skip, sig}}); } }
  for (auto it = regions_.begin(); it != regions_.end();) { if (!it->second.want && !it->second.busy) { it->second.land.free(); it->second.sea.free(); level_.erase(it->first); it = regions_.erase(it); } else ++it; }
  if (!jobs.empty()) { std::sort(jobs.begin(), jobs.end(), [](auto& a, auto& b) { return a.first < b.first; });
    std::lock_guard<std::mutex> l(qM_); for (auto& [d, j] : jobs) meshQ_.push_back(j); qC_.notify_all(); }
}

void FarLand::draw(pge::Frame& f, const pge::Camera& cam) const {
  const glm::mat4 vp = cam.proj * cam.view;
  auto outside = [&](glm::vec3 mn, glm::vec3 mx) {
    for (int pl = 0; pl < 6; pl++) { int ax = pl / 2; float sg = pl % 2 ? -1.f : 1.f; bool in = false;
      for (int i = 0; i < 8 && !in; i++) { glm::vec4 q = vp * glm::vec4((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z, 1); if (sg * q[ax] <= q.w) in = true; }
      if (!in) return true; }
    return false; };
  for (auto& [k, r] : regions_) {
    if (!r.want) continue;
    if (r.land.vao && r.land.count) { const glm::vec3 o(r.land.at - g_anchor); drawPart(f, r.land, !outside(r.land.mn + o, r.land.mx + o)); }
    if (r.sea.vao && r.sea.count) { const glm::vec3 o(r.sea.at - g_anchor); if (!outside(r.sea.mn + o - glm::vec3(0, 0.1f, 0), r.sea.mx + o + glm::vec3(0, 0.1f, 0))) drawPart(f, r.sea, true, true); } }
}
}  // namespace blocki
