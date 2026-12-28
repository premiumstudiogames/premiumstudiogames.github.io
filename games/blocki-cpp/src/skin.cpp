// BLOCK I (C++): the skin over the 1 m cells outside the 20 m band (ported from the original's 00.01.19 mountain skin, and the same
// for the caves under the band). Above the band a mountain is stored as 1 m cells; its outside gets the band's own look: a 20 cm
// surface made of mixed pieces (20 cm to 1 m) following the real terrain height, over 1 m blocks inside. Under the band the caves'
// walls get the same: their cells are worked out again at 20 cm from the cave noise and filled with mixed pieces.
// It is made from the seed every time the chunk is made; only what the player changes is saved.
#include <algorithm>
#include <cmath>
#include <array>
#include <map>
#include <set>
#include "noise.h"
#include "world.h"

namespace blocki {
namespace {
inline int cIdx(int X, int Y, int Z) { return X + CBW * (Z + CBW * Y); }
}

void makeSkin(World& w, GenChunk& g) {
  if (g.gc.empty() || g.ctop.empty()) return;
  const WorldCfg& cf = w.cfg(); const int x0 = g.x0, z0 = g.z0; const int32_t sd = cf.seed;
  const double bandTop = HC * C; std::vector<uint8_t> cleared(CCELLS, 0);
  auto putPiece = [&](int x, int y, int z, int s, int m) { g.skin.insert(g.skin.end(), {x0 + x, y, z0 + z, s, m}); };

  // ---------------------------------------------------------------- the mountains above the band
  if (w.deepOn() && !w.isEvent()) {
    bool any = false; for (float t : g.ctop) if (t > bandTop - 1.2) { any = true; break; }
    if (any) {
      Mulberry R((int32_t)((uint32_t)imul(g.cx + 5, 40503) ^ (uint32_t)imul(g.cz + 9, 24593) ^ (uint32_t)sd ^ 0x5a17u));
      const bool B2 = cf.biov >= 2 && cf.genv == 5;
      std::vector<int16_t> hf(CS * CS, 0); std::vector<int> base(CBW * CBW, -1);
      struct Info { double s = 0, steep = 0; int bio = -1; std::set<int> cave; std::map<int, int> cm; };
      std::vector<Info> info(CBW * CBW); int ylo = 1 << 30, yhi = -(1 << 30);
      for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) {
        const double s = g.ctop[X + CBW * Z]; if (s <= bandTop - 1.2) continue; int mn = 1 << 30, mx = -(1 << 30);
        for (int z = Z * 5; z < Z * 5 + 5; z++) for (int x = X * 5; x < X * 5 + 5; x++) {
          const int h = (int)std::min((double)(CY_MAX - 5), jsround(w.terrainH(x0 + x, z0 + z) / C)); hf[x + z * CS] = (int16_t)h; mn = std::min(mn, h); mx = std::max(mx, h); }
        if (mx <= HC) continue;
        const int b = std::max(HC, (int)std::floor((mn - 1) / 5.0) * 5); base[X + CBW * Z] = b; ylo = std::min(ylo, b); yhi = std::max(yhi, mx);
        double steep = 0; const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        for (auto& dd : D) { const int X2 = X + dd[0], Z2 = Z + dd[1]; const double t2 = (X2 >= 0 && Z2 >= 0 && X2 < CBW && Z2 < CBW) ? (double)g.ctop[X2 + CBW * Z2] : w.terrainH(x0 + X2 * 5 + 2, z0 + Z2 * 5 + 2); steep = std::max(steep, std::fabs(t2 - s)); }
        Info& I = info[X + CBW * Z]; I.s = s; I.steep = steep; I.bio = B2 ? w.biomeAt((x0 + X * 5 + 2.5) * C, (z0 + Z * 5 + 2.5) * C) : -1; }
      if (yhi > ylo) {
        // the 1 m cells of the outside layer are opened up
        for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) { const int b = base[X + CBW * Z]; if (b < 0) continue; Info& I = info[X + CBW * Z];
          for (int yc = b; yc < yhi + 5 && yc < CY_MAX; yc += 5) { const int Y = (yc - CY_MIN) / 5, ci = cIdx(X, Y, Z); const int m = g.gc[ci];
            if (m) I.cm[yc] = m; else if (yc * C + .5 < I.s) I.cave.insert(yc); g.skinClr.push_back(ci); cleared[ci] = 1; } }
        const int ny = yhi - ylo; std::vector<uint8_t> occ((size_t)CS * CS * ny, 0); auto oi = [&](int x, int y, int z) { return ((size_t)(y - ylo) * CS + z) * CS + x; };
        auto need = [&](int x, int y, int z) { const int X = x / 5, Z = z / 5, b = base[X + CBW * Z]; if (b < 0 || y < b || y >= hf[x + z * CS]) return false;
          const Info& I = info[X + CBW * Z]; const int yc = b + (int)std::floor((y - b) / 5.0) * 5; return !I.cave.count(yc); };
        auto fits = [&](int x, int y, int z, int s) { if (x + s > CS || z + s > CS || y + s > yhi) return false;
          for (int yy = y; yy < y + s; yy++) for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) if (!need(xx, yy, zz) || occ[oi(xx, yy, zz)]) return false; return true; };
        auto mat = [&](int x, int y, int z, int s, bool isTop) -> int {   // what the mountain is made of there (the same rules as its 1 m cells)
          const int X = x / 5, Z = z / 5; const Info& I = info[X + CBW * Z]; const int h = hf[x + z * CS]; const double my = (y + s / 2.0) * C, d = isTop ? 0 : std::max(1.0, (h - (y + s)) * C + .2), steep = I.steep;
          const double q2 = h3(x0 + x, y, z0 + z, sd + 79);
          if (!isTop) { const int yc = base[X + CBW * Z] + (int)std::floor((y - base[X + CBW * Z]) / 5.0) * 5; auto it = I.cm.find(yc); if (it != I.cm.end() && it->second != 1 && it->second != SNOWB && it->second != BM::snow) return it->second; }
          if (B2) { const int b = I.bio;
            if (b == B_jagged_peaks || b == B_frozen_peaks || b == B_snowy_slopes || b == B_grove)
              return d < 1 ? ((b == B_frozen_peaks && q2 < .35) ? BM::pice : (steep > 3.2 && b != B_grove) ? 3 : BM::snow) : d < 3 ? (b == B_frozen_peaks ? BM::pice : steep > 2.2 ? 3 : BM::snow) : 3;
            if (b == B_stony_peaks || b == B_stony_shore) return (d < 1 && q2 < .25) ? BM::gravel : 3;
            if (b == B_badlands) return d < 1 ? BM::rsand : BM::tcs[toI32(std::floor(my * 1.3 + fbm(x0 * C * .02, z0 * C * .02, sd + 81) * 4)) & 7];
            return d < 1 ? 1 : d < 4 ? 2 : 3; }
          return steep > 2.2 ? 3 : d < 1 ? (my > bandTop + 50 ? SNOWB : 1) : d < 4 ? 2 : 3; };
        for (int y = ylo; y < yhi; y++) for (int z = 0; z < CS; z++) for (int x = 0; x < CS; x++) {
          if (occ[oi(x, y, z)] || !need(x, y, z)) continue;
          int smax = 1; for (int s = 2; s <= 5; s++) { if (fits(x, y, z, s)) smax = s; else break; }
          auto topOf = [&](int s) { for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) if (hf[xx + zz * CS] <= y + s) return true; return false; };
          int s = smax; bool isTop = topOf(s);   // inside: the biggest piece that fits; on the outside: the band's mix of sizes
          if (isTop) { const int sm = std::min(4, smax); s = sm; if (sm > 1) { const double r = R(); s = r < 0.4 ? sm : r < 0.75 ? sm - 1 : 1 + (int)(R() * sm); } isTop = topOf(s); }
          putPiece(x, y, z, s, mat(x, y, z, s, isTop));
          for (int yy = y; yy < y + s; yy++) for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) occ[oi(xx, yy, zz)] = 1; }
      }
    }
  }

  // ---------------------------------------------------------------- the sea floor under the band (the game's seas): no 1 m stone steps;
  // the floor follows the real height at 20 cm in mixed pieces, mostly dirt with sand, gravel and clay in patches, stone further down,
  // and the sea's plants on it (sea grass in meadows, moss, corals in the warm seas)
  if (w.deepOn() && cf.seaV && !w.isEvent()) {
    Mulberry R((int32_t)((uint32_t)imul(g.cx + 23, 12011) ^ (uint32_t)imul(g.cz + 41, 27109) ^ (uint32_t)sd ^ 0x5eafu));
    std::vector<int16_t> hf(CS * CS, 0); std::vector<int> base(CBW * CBW, -1), bio(CBW * CBW, 0); std::vector<std::map<int, int>> cm(CBW * CBW); int ylo = 1 << 30, yhi = -(1 << 30);
    for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) {
      const double s = g.ctop[X + CBW * Z]; if (s >= -.1 || s < (CY_MIN + 10) * C) continue; int mn = 1 << 30, mx = -(1 << 30);
      for (int z = Z * 5; z < Z * 5 + 5; z++) for (int x = X * 5; x < X * 5 + 5; x++) { const int h = std::min(0, std::max(CY_MIN + 10, (int)jsround(w.terrainH(x0 + x, z0 + z) / C))); hf[x + z * CS] = (int16_t)h; mn = std::min(mn, h); mx = std::max(mx, h); }
      if (mn >= 0) continue; const int b = (int)std::floor((mn - 6) / 5.0) * 5; base[X + CBW * Z] = b; ylo = std::min(ylo, b); yhi = std::max(yhi, std::min(0, mx));
      bio[X + CBW * Z] = w.biomeAt((x0 + X * 5 + 2.5) * C, (z0 + Z * 5 + 2.5) * C);
      for (int yc = b; yc < 0; yc += 5) { const int Y = (yc - CY_MIN) / 5; if (Y < 0) continue; const int ci = cIdx(X, Y, Z); if (cleared[ci]) continue; const int m = g.gc[ci]; if (m == BEDROCK) continue;
        if (m) cm[X + CBW * Z][yc] = m; g.skinClr.push_back(ci); cleared[ci] = 1; } }
    if (yhi > ylo) {
      const int ny = yhi - ylo; std::vector<uint8_t> occ((size_t)CS * CS * ny, 0); auto oi = [&](int x, int y, int z) { return ((size_t)(y - ylo) * CS + z) * CS + x; };
      auto need = [&](int x, int y, int z) { const int b = base[(x / 5) + CBW * (z / 5)]; return b != -1 && y >= b && y < hf[x + z * CS]; };
      auto fits = [&](int x, int y, int z, int s) { if (x + s > CS || z + s > CS || y + s > yhi) return false; if ((x / 5) != ((x + s - 1) / 5) || (z / 5) != ((z + s - 1) / 5)) return false;
        for (int yy = y; yy < y + s; yy++) for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) if (!need(xx, yy, zz) || occ[oi(xx, yy, zz)]) return false; return true; };
      auto mat = [&](int x, int y, int z, int s) -> int {
        const int X = x / 5, Z = z / 5, h = hf[x + z * CS]; const double d = (h - (y + s)) * C; const int b = bio[X + CBW * Z];
        const double p = fbm((x0 + x) * C * .05, (z0 + z) * C * .05, sd + 524) * .82 + fbm((x0 + x) * C * .22, (z0 + z) * C * .22, sd + 77) * .18;   // in patches, not salt and pepper
        if (d < 1.0) { if (b == B_warm_ocean) return p < .5 ? 4 : p < .85 ? 2 : BM::clay; if (b == B_deep_ocean) return p < .5 ? 2 : p < .72 ? BM::gravel : p < .88 ? BM::clay : 4;
          if (b == B_frozen_ocean || b == B_frozen_river) return p < .5 ? 2 : p < .8 ? BM::gravel : BM::clay; return p < .56 ? 2 : p < .76 ? 4 : p < .88 ? BM::gravel : BM::clay; }
        if (d < 3.0) return p < .6 ? 2 : p < .8 ? BM::clay : 4;
        const int yc = base[X + CBW * Z] + (int)std::floor((y - base[X + CBW * Z]) / 5.0) * 5; auto it = cm[X + CBW * Z].find(yc); return it != cm[X + CBW * Z].end() && it->second != 1 && it->second != 2 ? it->second : 3; };
      for (int y = ylo; y < yhi; y++) for (int z = 0; z < CS; z++) for (int x = 0; x < CS; x++) {
        if (occ[oi(x, y, z)] || !need(x, y, z)) continue;
        int smax = 1; for (int s = 2; s <= 5; s++) { if (fits(x, y, z, s)) smax = s; else break; }
        auto topOf = [&](int s) { for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) if (hf[xx + zz * CS] <= y + s) return true; return false; };
        int s = smax; if (topOf(s)) { const int sm = std::min(3, smax); s = sm; if (sm > 1) { const double r = R(); s = r < .4 ? sm : r < .75 ? sm - 1 : 1; } }
        putPiece(x, y, z, s, mat(x, y, z, s));
        for (int yy = y; yy < y + s; yy++) for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) occ[oi(xx, yy, zz)] = 1; }
      for (int n = 0; n < 220; n++) { const int x = (int)(R() * CS), z = (int)(R() * CS); const int X = x / 5, Z = z / 5; if (base[X + CBW * Z] == -1) continue; const int h = hf[x + z * CS]; if (h >= 0) continue;
        const double meadow = fbm((x0 + x) * C * .04, (z0 + z) * C * .04, sd + 525); if (meadow < .45 && R() < .7) continue; const int b = bio[X + CBW * Z];
        if (b == B_frozen_ocean && R() < .6) continue;
        const int m = b == B_warm_ocean && R() < .3 ? 347 + (int)(R() * 5) : R() < .12 ? BM::moss : 18; putPiece(x, h, z, 1, m);
        if (m == 18 && meadow > .62 && R() < .5) { const int t = 1 + (int)(R() * 4); for (int k = 1; k <= t && h + k < 0; k++) putPiece(x, h + k, z, 1, 18); } }   // tall sea grass, like kelp
    }
  }

  // ---------------------------------------------------------------- the caves under the band: their walls at 20 cm, in mixed pieces
  {
    Mulberry R((int32_t)((uint32_t)imul(g.cx + 11, 19417) ^ (uint32_t)imul(g.cz + 3, 31337) ^ (uint32_t)sd ^ 0x3c6eu));
    auto colS = [&](int X, int Z) -> double {   // the ground's height over a 1 m column (next door too)
      if (X >= 0 && Z >= 0 && X < CBW && Z < CBW) return g.ctop[X + CBW * Z]; return w.deepOn() ? w.terrainH(x0 + X * 5 + 2, z0 + Z * 5 + 2) : w.terrainCells(x0 + X * 5 + 2, z0 + Z * 5 + 2) * C; };
    auto airC = [&](int X, int Y, int Z) -> bool {   // a 1 m cell under the band is a cave (in this chunk: what the generator made; next door: the same test)
      if (Y < 0) return false; const int yc = CY_MIN + Y * 5; if (yc >= 0) return false;
      if (X >= 0 && Z >= 0 && X < CBW && Z < CBW) return g.gc[cIdx(X, Y, Z)] == 0 && !cleared[cIdx(X, Y, Z)];
      return w.caveAir((x0 + X * 5 + 2.5) * C, yc * C + .5, (z0 + Z * 5 + 2.5) * C, colS(X, Z)); };
    std::vector<std::array<int, 3>> cells; const int Ylim = (0 - CY_MIN) / 5;   // the 1 m layers under the band
    for (int Y = 3; Y < Ylim; Y++) for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) {
      const int ci = cIdx(X, Y, Z); const bool air = g.gc[ci] == 0; if (g.gc[ci] == BEDROCK || cleared[ci]) continue;
      bool edge = false; const int D[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
      for (auto& d : D) { const int Y2 = Y + d[1]; if (Y2 >= Ylim) { if (air) edge = true; continue; } if (airC(X + d[0], Y2, Z + d[2]) != air) { edge = true; break; } }
      if (edge) cells.push_back({X, Y, Z}); }
    if (cells.size() > 3000) cells.resize(3000);   // a chunk full of caves: the rest stay 1 m
    if (!cells.empty()) {
      // each wall cell at 20 cm: solid where the cave noise says rock (its material: its own, or a solid neighbour's)
      std::map<int, std::array<uint8_t, 125>> fine; std::map<int, int> matOf;
      for (auto& c : cells) { const int X = c[0], Y = c[1], Z = c[2], ci = cIdx(X, Y, Z); const double s = colS(X, Z); auto& f = fine[ci];
        int m = g.gc[ci]; if (!m) { const int D[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, 1, 0}};
          for (auto& d : D) { const int X2 = X + d[0], Y2 = Y + d[1], Z2 = Z + d[2]; if (X2 < 0 || Z2 < 0 || X2 >= CBW || Z2 >= CBW || Y2 < 0 || Y2 >= Ylim) continue; const int m2 = g.gc[cIdx(X2, Y2, Z2)]; if (m2 && m2 != BEDROCK) { m = m2; break; } }
          if (!m) m = 3; }
        matOf[ci] = m; int nsol = 0;
        for (int j = 0; j < 5; j++) for (int k = 0; k < 5; k++) for (int i = 0; i < 5; i++) {
          const double mx = (x0 + X * 5 + i + .5) * C, my = (CY_MIN + Y * 5 + j + .5) * C, mz = (z0 + Z * 5 + k + .5) * C;
          const bool sol = !w.caveAir(mx, my, mz, s); f[i + 5 * (k + 5 * j)] = sol; nsol += sol; }
        g.skinClr.push_back(ci); cleared[ci] = 1; (void)nsol; }
      // filled with mixed pieces (20, 40, 60 cm and whole 1 m where it fits), each inside its own 1 m cell
      for (auto& [ci, f] : fine) { const int X = ci % CBW, Z = (ci / CBW) % CBW, Y = ci / (CBW * CBW); std::array<uint8_t, 125> used{}; const int m = matOf[ci];
        auto ok = [&](int i, int j, int k, int s) { if (i + s > 5 || j + s > 5 || k + s > 5) return false; for (int y = j; y < j + s; y++) for (int z = k; z < k + s; z++) for (int x = i; x < i + s; x++) { const int q = x + 5 * (z + 5 * y); if (!f[q] || used[q]) return false; } return true; };
        if (ok(0, 0, 0, 5)) { putPiece(X * 5, CY_MIN + Y * 5, Z * 5, 5, m); continue; }
        for (int j = 0; j < 5; j++) for (int k = 0; k < 5; k++) for (int i = 0; i < 5; i++) { const int q = i + 5 * (k + 5 * j); if (!f[q] || used[q]) continue;
          int smax = 1; for (int s = 2; s <= 3; s++) { if (ok(i, j, k, s)) smax = s; else break; }
          const double r = R(); int s = smax == 1 ? 1 : (r < 0.45 ? smax : r < 0.8 ? std::max(1, smax - 1) : 1);
          putPiece(X * 5 + i, CY_MIN + Y * 5 + j, Z * 5 + k, s, m);
          for (int y = j; y < j + s; y++) for (int z = k; z < k + s; z++) for (int x = i; x < i + s; x++) used[x + 5 * (z + 5 * y)] = 1; } }
    }
  }
  for (int ci : g.skinClr) g.gc[ci] = 0;
}
}  // namespace blocki
