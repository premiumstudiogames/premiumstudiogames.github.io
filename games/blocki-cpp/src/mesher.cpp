// BLOCK I (C++): the original's mesher (reference/world-worker.js: buildGeoArrays, shapeTris, buildCoarseArrays), line by line.
#include <type_traits>
#include "mesher.h"

#define _USE_MATH_DEFINES
#include <cmath>
#include <cstring>
#include <map>

#include "mats_data.h"
#include "world.h"

namespace blocki {

double jshypot3(double a, double b, double c) {
  a = std::fabs(a); b = std::fabs(b); c = std::fabs(c);
  if (std::isinf(a) || std::isinf(b) || std::isinf(c)) return INFINITY;
  if (std::isnan(a) || std::isnan(b) || std::isnan(c)) return NAN;
  double mx = std::max(a, std::max(b, c)); if (mx == 0) return 0;
  double sum = 0, comp = 0;
  for (double v : {a, b, c}) { double n = v / mx, summand = n * n - comp, pre = sum + summand; comp = (pre - sum) - summand; sum = pre; }
  return std::sqrt(sum) * mx;
}

using V3 = std::array<double, 3>;
using Tri = std::array<V3, 3>;

const std::vector<Tri>& shapeTris(int sh) {
  static std::map<int, std::vector<Tri>> cache;
  auto it = cache.find(sh); if (it != cache.end()) return it->second;
  std::vector<Tri> T;
  using P2 = std::array<double, 2>;
  auto prismY = [&](const std::vector<P2>& poly, double y0, double y1) {
    const size_t n = poly.size();
    for (size_t i = 0; i < n; i++) { const P2 a = poly[i], b = poly[(i + 1) % n];
      T.push_back({V3{a[0], y0, a[1]}, V3{b[0], y0, b[1]}, V3{b[0], y1, b[1]}}); T.push_back({V3{a[0], y0, a[1]}, V3{b[0], y1, b[1]}, V3{a[0], y1, a[1]}}); }
    for (size_t i = 1; i + 1 < n; i++) {
      T.push_back({V3{poly[0][0], y0, poly[0][1]}, V3{poly[i][0], y0, poly[i][1]}, V3{poly[i + 1][0], y0, poly[i + 1][1]}});
      T.push_back({V3{poly[0][0], y1, poly[0][1]}, V3{poly[i][0], y1, poly[i][1]}, V3{poly[i + 1][0], y1, poly[i + 1][1]}});
    }
  };
  auto prismX = [&](const std::vector<P2>& poly) {
    const size_t n = poly.size();
    for (size_t i = 0; i < n; i++) { const P2 a = poly[i], b = poly[(i + 1) % n];
      T.push_back({V3{0, a[0], a[1]}, V3{1, a[0], a[1]}, V3{1, b[0], b[1]}}); T.push_back({V3{0, a[0], a[1]}, V3{1, b[0], b[1]}, V3{0, b[0], b[1]}}); }
    for (size_t i = 1; i + 1 < n; i++) {
      T.push_back({V3{0, poly[0][0], poly[0][1]}, V3{0, poly[i][0], poly[i][1]}, V3{0, poly[i + 1][0], poly[i + 1][1]}});
      T.push_back({V3{1, poly[0][0], poly[0][1]}, V3{1, poly[i][0], poly[i][1]}, V3{1, poly[i + 1][0], poly[i + 1][1]}});
    }
  };
  auto ring = [](int k, double r = .5) { std::vector<P2> p; for (int i = 0; i < k; i++) { const double a = (double)i / k * 3.141592653589793 * 2 + (k == 6 ? 0 : 3.141592653589793 / k); p.push_back({.5 + std::cos(a) * r, .5 + std::sin(a) * r}); } return p; };
  if (sh == 2) prismY({{0, 0}, {1, 0}, {1, 1}, {0, 1}}, 0, .5);
  else if (sh == 3) prismY(ring(6), 0, 1);
  else if (sh == 6) prismY(ring(14), 0, 1);
  else if (sh == 4) { std::vector<P2> p; for (int i = 0; i <= 10; i++) { const double a = (double)i / 10 * 3.141592653589793; p.push_back({std::sin(a) * .5, .5 + std::cos(a) * .5}); } prismX(p); }
  else if (sh == 5) prismX({{0, 0}, {.5, 0}, {0, 1}});
  else if (sh == 8) prismX({{0, 0}, {1, .5}, {0, 1}});
  else if (sh == 20 || sh == 21) {
    const double r2 = 0.70710678118654757; const double sft[3] = {0, sh == 20 ? 1.0 : 0.0, sh == 20 ? 0.0 : 1.0};
    auto V = [&](double i, double j, double k) { const double kk = .002 + k; return V3{i - sft[0], .5 - r2 * (j - .5) + r2 * kk - sft[1], .5 + r2 * (j - .5) + r2 * kk - sft[2]}; };
    const double F[6][4][3] = {{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}, {{0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}}, {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}},
                               {{0, 1, 0}, {1, 1, 0}, {1, 1, 1}, {0, 1, 1}}, {{0, 0, 0}, {0, 1, 0}, {0, 1, 1}, {0, 0, 1}}, {{1, 0, 0}, {1, 1, 0}, {1, 1, 1}, {1, 0, 1}}};
    for (auto& f : F) { V3 q[4]; for (int i = 0; i < 4; i++) q[i] = V(f[i][0], f[i][1], f[i][2]); T.push_back({q[0], q[1], q[2]}); T.push_back({q[0], q[2], q[3]}); }
  } else if (sh == 7) {
    const V3 A{.5, 1, .5}; const V3 q[4] = {{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}};
    for (int i = 0; i < 4; i++) T.push_back({q[i], q[(i + 1) % 4], A});
    T.push_back({q[0], q[1], q[2]}); T.push_back({q[0], q[2], q[3]});
  } else prismY({{0, 0}, {1, 0}, {1, 1}, {0, 1}}, 0, 1);
  return cache.emplace(sh, std::move(T)).first->second;
}

static inline const double* tavg(int tile) { static const double one[3] = {1, 1, 1}; return (tile >= 0 && tile < NTILES) ? TAVG[tile] : one; }

GeoArrays buildGeoArrays(const std::vector<MeshBlock>& list, const std::function<int(int, int, int)>& get, World& w) {
  GeoArrays A; auto& pos = A.pos; auto& nor = A.nor; auto& col = A.col; auto& bu = A.bu; auto& tl = A.tl; auto& ao = A.ao;
  std::vector<uint32_t> IG[7]; int vc = 0, cur = 6; int q[3] = {0, 0, 0}, q2[3] = {0, 0, 0};
  auto open = [](int id) { return id == 0; };  // the worker's kindOf is ()=>1: open = empty cell
  auto solid = [&](int x, int y, int z) { return get(x, y, z) < 0 ? 1 : 0; };
  auto push3 = [](auto& v, double a, double b, double c) { using T = typename std::decay_t<decltype(v)>::value_type; v.push_back((T)a); v.push_back((T)b); v.push_back((T)c); };
  for (const MeshBlock& b : list) {
    if (b.k == 2 || b.k == 8) continue;
    const bool hasM = b.m >= 0 && b.m < NMATS && (MATS[b.m].has & 1);
    if (b.sh) {
      const double sz = b.s * C, ox = b.x * C, oy = b.y * C, oz = b.z * C; const int rr0 = b.r; const int tlt = rr0 >> 2;
      auto tr = [&](double x, double y, double z) -> V3 {
        double X = x - .5, Y = y - .5, Z = z - .5;
        if (tlt == 1) { Y = -Y; X = -X; } else if (tlt == 2) { const double t = Y; Y = -Z; Z = t; }
        y = Y + .5; for (int i = 0; i < (rr0 & 3); i++) { const double t = X; X = Z; Z = -t; }
        return V3{ox + (X + .5) * sz, oy + y * sz, oz + (Z + .5) * sz};
      };
      V3 cen = tr(.5, .33, .33);
      auto tri = [&](const V3& a, const V3& b2, const V3& c, int tile) {
        V3 Av = tr(a[0], a[1], a[2]), Bv = tr(b2[0], b2[1], b2[2]), Cv = tr(c[0], c[1], c[2]);
        const V3 u{Bv[0] - Av[0], Bv[1] - Av[1], Bv[2] - Av[2]}, wv{Cv[0] - Av[0], Cv[1] - Av[1], Cv[2] - Av[2]};
        V3 n{u[1] * wv[2] - u[2] * wv[1], u[2] * wv[0] - u[0] * wv[2], u[0] * wv[1] - u[1] * wv[0]};
        double l = jshypot3(n[0], n[1], n[2]); if (l == 0 || std::isnan(l)) l = 1;
        n = {n[0] / l, n[1] / l, n[2] / l};
        if (n[0] * (Av[0] - cen[0]) + n[1] * (Av[1] - cen[1]) + n[2] * (Av[2] - cen[2]) < 0) { std::swap(Bv, Cv); n = {-n[0], -n[1], -n[2]}; }
        const double an[3] = {std::fabs(n[0]), std::fabs(n[1]), std::fabs(n[2])};
        int fu0, fu1; if (an[0] >= an[1] && an[0] >= an[2]) { fu0 = 2; fu1 = 1; } else if (an[1] >= an[2]) { fu0 = 0; fu1 = 2; } else { fu0 = 0; fu1 = 1; }
        const double O[3] = {ox, oy, oz}; const double* tc = tavg(tile);
        for (const V3* Q : {&Av, &Bv, &Cv}) {
          push3(pos, (*Q)[0], (*Q)[1], (*Q)[2]); push3(nor, n[0], n[1], n[2]); push3(col, tc[0], tc[1], tc[2]);
          push3(bu, ((*Q)[fu0] - O[fu0]) / sz, ((*Q)[fu1] - O[fu1]) / sz, b.s); tl.push_back((float)tile); ao.push_back(3);
        }
        IG[6].push_back(vc); IG[6].push_back(vc + 1); IG[6].push_back(vc + 2); vc += 3;
      };
      auto quad = [&](const V3& a, const V3& b2, const V3& c, const V3& d, int tile) { tri(a, b2, c, tile); tri(a, c, d, tile); };
      const bool hasT = hasM && (MATS[b.m].has & 2);
      const int T0 = hasT ? MATS[b.m].t0 : 0, T1 = hasT ? MATS[b.m].t1 : 0, T2 = hasT ? MATS[b.m].t2 : 0;
      if (b.sh == 1) {
        quad({0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}, T2); quad({0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, T1); quad({0, 1, 0}, {1, 1, 0}, {1, 0, 1}, {0, 0, 1}, T0);
        tri({0, 0, 0}, {0, 0, 1}, {0, 1, 0}, T1); tri({1, 0, 0}, {1, 0, 1}, {1, 1, 0}, T1); continue;
      }
      const auto& sf = shapeTris(b.sh); double cx0 = 0, cy0 = 0, cz0 = 0;
      for (const auto& t : sf) for (const auto& p : t) { cx0 += p[0]; cy0 += p[1]; cz0 += p[2]; }
      const double nn = sf.size() ? (double)(sf.size() * 3) : 1.0;
      const V3 cc = tr(cx0 / nn, cy0 / nn, cz0 / nn); cen = cc;
      for (const auto& t : sf) {
        const V3 Ap = tr(t[0][0], t[0][1], t[0][2]), Bp = tr(t[1][0], t[1][1], t[1][2]), Cp = tr(t[2][0], t[2][1], t[2][2]);
        const V3 u{Bp[0] - Ap[0], Bp[1] - Ap[1], Bp[2] - Ap[2]}, wv{Cp[0] - Ap[0], Cp[1] - Ap[1], Cp[2] - Ap[2]};
        double hl = jshypot3(u[1] * wv[2] - u[2] * wv[1], u[2] * wv[0] - u[0] * wv[2], u[0] * wv[1] - u[1] * wv[0]); if (hl == 0 || std::isnan(hl)) hl = 1;
        const double ny = (u[2] * wv[0] - u[0] * wv[2]) / hl;
        const int sgn = ((u[1] * wv[2] - u[2] * wv[1]) * (Ap[0] - cen[0]) + (u[2] * wv[0] - u[0] * wv[2]) * (Ap[1] - cen[1]) + (u[0] * wv[1] - u[1] * wv[0]) * (Ap[2] - cen[2])) < 0 ? -1 : 1;
        const double yy = ny * sgn;
        tri(t[0], t[1], t[2], yy > 0.6 ? T0 : yy < -0.6 ? T2 : T1);
      }
      continue;
    }
    if (!hasM) continue;
    const MatInfo& M = MATS[b.m];
    if (b.k == 1) {
      const double e = b.s * C, x0 = b.x * C, y0 = b.y * C, z0 = b.z * C, n = e * 0.08; const int tile = M.t1; const double* tc = tavg(tile);
      const double D[2][4] = {{x0 + n, z0 + n, x0 + e - n, z0 + e - n}, {x0 + n, z0 + e - n, x0 + e - n, z0 + n}};
      for (auto& d : D) {
        const double cs[4][5] = {{d[0], y0, d[1], 0, 0}, {d[2], y0, d[3], 1, 0}, {d[2], y0 + e, d[3], 1, 1}, {d[0], y0 + e, d[1], 0, 1}};
        for (auto& c : cs) { push3(pos, c[0], c[1], c[2]); push3(nor, 0, 1, 0); push3(col, tc[0], tc[1], tc[2]); push3(bu, c[3], c[4], -1); tl.push_back((float)tile); ao.push_back(c[4] ? 3 : 2); }
        const int v = vc; for (int k : {v, v + 1, v + 2, v, v + 2, v + 3, v, v + 2, v + 1, v, v + 3, v + 2}) IG[6].push_back(k);
        vc += 4;
      }
      continue;
    }
    const int s = b.s; const int o[3] = {b.x, b.y, b.z};
    for (int a = 0; a < 3; a++) {
      const int u = (a + 1) % 3, v = (a + 2) % 3;
      for (int sg = 1; sg >= -1; sg -= 2) {
        cur = a * 2 + (sg > 0 ? 0 : 1); const int Lr = sg > 0 ? o[a] + s : o[a] - 1; q[a] = Lr; int ex = 0;
        for (int i = 0; i < s; i++) { q[u] = o[u] + i; for (int j = 0; j < s; j++) { q[v] = o[v] + j; if (open(get(q[0], q[1], q[2]))) ex++; } }
        if (!ex) continue;
        const int p = sg > 0 ? o[a] + s : o[a];
        const int tile = a == 1 ? (sg > 0 ? M.t0 : M.t2) : M.t1;
        double n[3] = {0, 0, 0}; n[a] = sg;
        auto g2 = [&](int uu, int vv) { q2[a] = Lr; q2[u] = uu; q2[v] = vv; return solid(q2[0], q2[1], q2[2]); };
        auto emit = [&](int u0, int u1, int v0, int v1) {
          int cs[4][2]; if (sg > 0) { int t[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}}; std::memcpy(cs, t, sizeof cs); } else { int t[4][2] = {{u0, v0}, {u0, v1}, {u1, v1}, {u1, v0}}; std::memcpy(cs, t, sizeof cs); }
          int av[4];
          for (int ci = 0; ci < 4; ci++) {
            const int* c = cs[ci]; int wv[3] = {0, 0, 0}; wv[a] = p; wv[u] = c[0]; wv[v] = c[1];
            push3(pos, wv[0] * C, wv[1] * C, wv[2] * C); push3(nor, n[0], n[1], n[2]);
            const double* tc = (tile == 0 || tile == 1 || tile == 13 || tile == 14) ? w.biomeTint(o[0], o[2]) : tavg(tile); push3(col, tc[0], tc[1], tc[2]); tl.push_back((float)tile);
            const double bz = M.own ? -1 : s;
            if (a == 0) push3(bu, (double)(wv[2] - o[2]) / s, (double)(wv[1] - o[1]) / s, bz); else if (a == 2) push3(bu, (double)(wv[0] - o[0]) / s, (double)(wv[1] - o[1]) / s, bz);
            else { double bu0 = (double)(wv[0] - o[0]) / s, bu1 = (double)(wv[2] - o[2]) / s;
              if (M.own && (tile == 175 || tile == 177 || tile == 179 || tile == 181 || tile == 29 || tile == 30)) for (int k = 0; k < (b.r & 3); k++) { const double t0 = bu0; bu0 = 1 - bu1; bu1 = t0; }   // road markings turn with the block
              push3(bu, bu0, bu1, bz); }
            const int iu = c[0] == u0 ? u0 : u1 - 1, ou = c[0] == u0 ? u0 - 1 : u1, iv = c[1] == v0 ? v0 : v1 - 1, ov = c[1] == v0 ? v0 - 1 : v1;
            const int s1 = g2(ou, iv), s2 = g2(iu, ov), cc = g2(ou, ov); const int val = (s1 && s2) ? 0 : 3 - (s1 + s2 + cc); av[ci] = val; ao.push_back((float)val);
          }
          const int V = vc; if (av[0] + av[2] < av[1] + av[3]) { for (int k : {V + 1, V + 2, V + 3, V + 1, V + 3, V}) IG[cur].push_back(k); } else { for (int k : {V, V + 1, V + 2, V, V + 2, V + 3}) IG[cur].push_back(k); }
          vc += 4;
        };
        if (ex == s * s) emit(o[u], o[u] + s, o[v], o[v] + s);
        else for (int i = 0; i < s; i++) { q[u] = o[u] + i; for (int j = 0; j < s; j++) { q[v] = o[v] + j; q[a] = Lr; if (open(get(q[0], q[1], q[2]))) emit(o[u] + i, o[u] + i + 1, o[v] + j, o[v] + j + 1); } }
      }
    }
  }
  for (int d = 0; d < 7; d++) { A.ranges[d] = {(int)A.ind.size(), (int)IG[d].size()}; A.ind.insert(A.ind.end(), IG[d].begin(), IG[d].end()); }
  A.vc = vc; return A;
}

CoarseOut buildCoarseArrays(const std::function<int(int, int, int)>& S, World& w, int x0, int z0, const std::vector<uint16_t>& g, const std::vector<float>& top) {
  CoarseOut out; GeoArrays PU, PL; std::vector<uint32_t> IGU[7], IGL[7];
  auto cIdx = [](int X, int Y, int Z) { return X + CBW * (Z + CBW * Y); };
  std::vector<float> ctop(CBW * CBW, -1e9f);
  for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) for (int Y = NCY - 1; Y >= 0; Y--) { const int yc = CY_MIN + Y * 5; if (yc >= 0 && yc < HC) continue; if (g[cIdx(X, Y, Z)]) { ctop[X + CBW * Z] = (float)((yc + 5) * C); break; } }
  int o[3], q[3], r[3], wv[3], av[4];
  auto push3 = [](auto& v, double a, double b, double c) { using T = typename std::decay_t<decltype(v)>::value_type; v.push_back((T)a); v.push_back((T)b); v.push_back((T)c); };
  for (int Y = 0; Y < NCY; Y++) {
    const int yc = CY_MIN + Y * 5; if (yc >= 0 && yc < HC) continue; GeoArrays& P = yc < 0 ? PL : PU; auto* IG = yc < 0 ? IGL : IGU;
    for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) {
      const int m = g[cIdx(X, Y, Z)]; if (!m) continue; if (m >= NMATS || !(MATS[m].has & 1) || !(MATS[m].has & 2)) continue; const MatInfo& M = MATS[m];
      o[0] = X; o[1] = Y; o[2] = Z;
      for (int a = 0; a < 3; a++) {
        const int u = (a + 1) % 3, v = (a + 2) % 3;
        for (int sg = 1; sg >= -1; sg -= 2) {
          q[0] = X; q[1] = Y; q[2] = Z; q[a] += sg; if (S(q[0], q[1], q[2])) continue;
          const int tile = a == 1 ? (sg > 0 ? M.t0 : M.t2) : M.t1;
          const double* tc = (tile == 0 || tile == 1 || tile == 13 || tile == 14) ? w.biomeTint(x0 + X * 5, z0 + Z * 5) : tavg(tile);
          const int qx = std::max(0, std::min(CBW - 1, q[0])), qz = std::max(0, std::min(CBW - 1, q[2])); const double airM = (CY_MIN + q[1] * 5) * C + .5; const int ci = qx + CBW * qz;
          const double cmax = std::max((double)top[ci], (double)ctop[ci] > airM ? (double)ctop[ci] : -1e9); const double dark = std::max(0.0, std::min(.84, (cmax - airM - 1.2) / 9));
          const int p = sg > 0 ? o[a] + 1 : o[a], d = a * 2 + (sg > 0 ? 0 : 1), vc = P.vc;
          for (int k = 0; k < 4; k++) {
            const int cu = (sg > 0 ? (k == 1 || k == 2) : (k == 2 || k == 3)) ? o[u] + 1 : o[u], cv = (sg > 0 ? (k >= 2) : (k == 1 || k == 2)) ? o[v] + 1 : o[v];
            wv[a] = p; wv[u] = cu; wv[v] = cv;
            push3(P.pos, (x0 + wv[0] * 5) * C, (CY_MIN + wv[1] * 5) * C, (z0 + wv[2] * 5) * C); push3(P.nor, a == 0 ? sg : 0, a == 1 ? sg : 0, a == 2 ? sg : 0);
            push3(P.col, tc[0], tc[1], tc[2]); P.tl.push_back((float)tile); P.dk.push_back((float)dark);
            if (a == 0) push3(P.bu, wv[2] - o[2], wv[1] - o[1], 5); else if (a == 2) push3(P.bu, wv[0] - o[0], wv[1] - o[1], 5); else push3(P.bu, wv[0] - o[0], wv[2] - o[2], 5);
            const int ou = cu == o[u] ? o[u] - 1 : o[u] + 1, ov = cv == o[v] ? o[v] - 1 : o[v] + 1;
            r[a] = q[a]; r[u] = ou; r[v] = o[v]; const int s1 = S(r[0], r[1], r[2]); r[u] = o[u]; r[v] = ov; const int s2 = S(r[0], r[1], r[2]); r[u] = ou; const int cc = S(r[0], r[1], r[2]);
            const int val = (s1 && s2) ? 0 : 3 - (s1 + s2 + cc); av[k] = val; P.ao.push_back((float)val);
          }
          if (av[0] + av[2] < av[1] + av[3]) { for (int k : {vc + 1, vc + 2, vc + 3, vc + 1, vc + 3, vc}) IG[d].push_back(k); } else { for (int k : {vc, vc + 1, vc + 2, vc, vc + 2, vc + 3}) IG[d].push_back(k); }
          P.vc += 4;
        }
      }
    }
  }
  auto fin = [](GeoArrays& P, std::vector<uint32_t>* IG) { for (int d = 0; d < 7; d++) { P.ranges[d] = {(int)P.ind.size(), (int)IG[d].size()}; P.ind.insert(P.ind.end(), IG[d].begin(), IG[d].end()); } };
  if (PU.vc) { fin(PU, IGU); out.U = std::move(PU); out.hasU = true; }
  if (PL.vc) { fin(PL, IGL); out.L = std::move(PL); out.hasL = true; }
  return out;
}

}  // namespace blocki
