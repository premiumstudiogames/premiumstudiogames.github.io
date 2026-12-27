// compares the C++ mesher with the original's mesh jobs (tests/ref-mesh.js output)
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "../src/mesher.h"
#include "../src/world.h"
using namespace blocki;

static std::vector<char> buf; static size_t pos_ = 0;
static int32_t i32() { int32_t v; std::memcpy(&v, &buf[pos_], 4); pos_ += 4; return v; }
template <class T> static std::vector<T> arr() { uint32_t n = (uint32_t)i32(); std::vector<T> v(n); if (n) { std::memcpy(v.data(), &buf[pos_], n * sizeof(T)); pos_ += n * sizeof(T); } return v; }
static int bad = 0;
template <class T, class U> static void cmp(const char* what, const std::vector<T>& js, const std::vector<U>& c) {
  if (js.size() != c.size()) { std::printf("  %s: size js %zu c %zu\n", what, js.size(), c.size()); bad++; return; }
  for (size_t i = 0; i < js.size(); i++) if (!((double)js[i] == (double)c[i])) { std::printf("  %s @%zu: js %.9g c %.9g\n", what, i, (double)js[i], (double)c[i]); bad++; return; }
}
static void cmpGeo(const char* nm, const GeoArrays& A, bool dk) {
  auto pos = arr<float>(), nor = arr<float>(), col = arr<float>(), bu = arr<float>(), tl = arr<float>(), ao = arr<float>(); std::vector<float> dkv; if (dk) dkv = arr<float>();
  auto ind = arr<uint32_t>(); auto rg = arr<int32_t>();
  std::printf(" %s: %zu verts\n", nm, pos.size() / 3);
  std::vector<float> posF(A.pos.begin(), A.pos.end());   // the game keeps positions in double; the original in Float32Array
  cmp("pos", pos, posF); cmp("nor", nor, A.nor); cmp("col", col, A.col); cmp("bu", bu, A.bu); cmp("tl", tl, A.tl); cmp("ao", ao, A.ao); if (dk) cmp("dk", dkv, A.dk);
  cmp("ind", ind, A.ind); std::vector<int> r2; for (auto& r : A.ranges) { r2.push_back(r[0]); r2.push_back(r[1]); } cmp("ranges", rg, r2);
}
int main(int argc, char** argv) {
  { std::ifstream f(argv[1], std::ios::binary); buf.assign(std::istreambuf_iterator<char>(f), {}); }
  auto ores = std::vector<std::array<int, 8>>{{118, 0, 20, 17, -63, 129, 1, 0}, {62, 0, 12, 9, -87, 9, 1, 0}, {193, 194, 16, 10, -79, 49, 1, 0}, {191, 192, 4, 9, -127, -31, 1, 0},
                                             {197, 198, 4, 8, -127, -48, 0, 0}, {195, 196, 2, 7, -95, -31, 1, 0}, {87, 0, 7, 4, -143, -47, 1, 0}, {199, 200, 20, 3, -79, 417, 1, 1}};
  int nc = i32();
  for (int k = 0; k < nc; k++) {
    auto h = arr<int32_t>(); WorldCfg c; c.genv = h[0]; c.biov = h[1]; c.seed = h[2]; c.hasOres = true; c.ores = ores; World::refTint = true; World w(c);
    const int x0 = h[3] * CS, z0 = h[4] * CS; std::printf("case genv %d biov %d seed %d chunk %d,%d\n", h[0], h[1], h[2], h[3], h[4]);
    auto rec = arr<int32_t>(); auto own = arr<uint8_t>(); auto bord = arr<uint8_t>();
    std::vector<MeshBlock> list; for (size_t i = 0; i < rec.size(); i += 10) list.push_back({rec[i], rec[i + 1], rec[i + 2], rec[i + 3], rec[i + 4], rec[i + 5], rec[i + 6], rec[i + 7], rec[i + 8]});
    // the worker's padded solid grid
    const int W = CS + 6; std::vector<uint8_t> P(W * W * (HC + 2)); int kk = 0;
    for (int pz = 0; pz < W; pz++) for (int px = 0; px < W; px++) { if (px >= 1 && px <= CS && pz >= 1 && pz <= CS) continue; const int o = kk * HC; kk++; for (int y = 0; y < HC; y++) P[px + W * (pz + W * (y + 1))] = bord[o + y]; }
    for (int y = 0; y < HC; y++) for (int lz = 0; lz < CS; lz++) { const int si = CS * (lz + CS * y); std::memcpy(&P[1 + W * ((lz + 1) + W * (y + 1))], &own[si], CS); }
    const int pl = (W * W - CS * CS) * HC; std::memcpy(&P[0], &bord[pl], W * W); std::memcpy(&P[W * W * (HC + 1)], &bord[pl + W * W], W * W);
    auto get = [&](int x, int y, int z) { const int px = x - x0 + 1, pz = z - z0 + 1; if (px < 0 || pz < 0 || px >= W || pz >= W || y < -1 || y > HC) return -1; return P[px + W * (pz + W * (y + 1))] ? -1 : 0; };
    GeoArrays A = buildGeoArrays(list, get, w); cmpGeo("mesh", A, false);
    auto sol = arr<uint8_t>(); auto gc = arr<uint16_t>(); auto top = arr<float>();
    const int W2 = CBW + 2;
    auto S = [&](int X, int Y, int Z) -> int { if (Y < 0) return 1; if (Y >= NCY) return 0; if (X < -1 || Z < -1 || X > CBW || Z > CBW) return 1; return sol[(X + 1) + W2 * ((Z + 1) + W2 * Y)]; };
    CoarseOut co = buildCoarseArrays(S, w, x0, z0, gc, top);
    for (int p = 0; p < 2; p++) { const int has = i32(); const bool ch = p ? co.hasL : co.hasU; if (has != (int)ch) { std::printf("  coarse part %d presence differs\n", p); bad++; }
      if (has) cmpGeo(p ? "coarse L" : "coarse U", p ? co.L : co.U, true); }
  }
  std::printf(bad ? "MISMATCHES: %d\n" : "all identical\n", bad);
  return bad ? 1 : 0;
}
