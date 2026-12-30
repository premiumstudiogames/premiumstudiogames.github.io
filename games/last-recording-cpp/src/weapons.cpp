#include "weapons.h"
#include "enemies.h"
#include "mall.h"
#include "sound.h"
#include "tex.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <random>
#include <cstdio>
#include <cstdlib>
#include <functional>

namespace tlr {
namespace {
std::mt19937 g_rng(99);
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }
constexpr float PI = 3.14159265f;
// building a part: boxes (optionally turned about x / y), cylinders along z, bevelled a touch by an inset top
struct MB {
  pge::MeshData m;
  void box(glm::vec3 c, glm::vec3 s, float rx = 0, float ry = 0, float rz = 0) {
    glm::mat4 M = glm::translate(glm::mat4(1), c); if (ry) M = glm::rotate(M, ry, {0, 1, 0}); if (rx) M = glm::rotate(M, rx, {1, 0, 0}); if (rz) M = glm::rotate(M, rz, {0, 0, 1});
    const glm::mat3 N(M); const glm::vec3 h = s * .5f;
    static const int F[6][4] = {{1, 5, 7, 3}, {4, 0, 2, 6}, {2, 3, 7, 6}, {4, 5, 1, 0}, {5, 4, 6, 7}, {0, 1, 3, 2}};
    static const glm::vec3 NN[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int f = 0; f < 6; f++) { const unsigned b = (unsigned)m.v.size(); const glm::vec3 n = glm::normalize(N * NN[f]);
      for (int k = 0; k < 4; k++) { const int i = F[f][k]; const glm::vec3 lp(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z);
        glm::vec2 uv = f < 2 ? glm::vec2(lp.z, lp.y) : f < 4 ? glm::vec2(lp.x, lp.z) : glm::vec2(lp.x, lp.y); m.v.push_back({glm::vec3(M * glm::vec4(lp, 1)), n, uv * 8.f}); }
      for (unsigned i : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(b + i); } }
  // a box between two points (an arm), w × h across
  void beam(glm::vec3 a, glm::vec3 b, float w, float h) { const glm::vec3 d = b - a; const float L = glm::length(d); const glm::vec3 z = d / L;
    glm::vec3 x = glm::normalize(glm::cross(glm::vec3(0, 1, 0), z)); if (!std::isfinite(x.x)) x = glm::vec3(1, 0, 0); const glm::vec3 y = glm::cross(z, x);
    const glm::mat3 R(x, y, z); const glm::vec3 c = (a + b) * .5f; const glm::vec3 hs(w / 2, h / 2, L / 2);
    static const int F[6][4] = {{1, 5, 7, 3}, {4, 0, 2, 6}, {2, 3, 7, 6}, {4, 5, 1, 0}, {5, 4, 6, 7}, {0, 1, 3, 2}};
    static const glm::vec3 NN[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int f = 0; f < 6; f++) { const unsigned bb = (unsigned)m.v.size();
      for (int k = 0; k < 4; k++) { const int i = F[f][k]; const glm::vec3 lp(i & 1 ? hs.x : -hs.x, i & 2 ? hs.y : -hs.y, i & 4 ? hs.z : -hs.z); m.v.push_back({c + R * lp, R * NN[f], glm::vec2(lp.x + lp.z, lp.y) * 8.f}); }
      for (unsigned i : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(bb + i); } }
  // a tube between two points (fingers, forearms), rounded ends
  void tube(glm::vec3 a, glm::vec3 b, float r0, float r1, int seg = 12) {
    const glm::vec3 d = b - a; const float L = glm::length(d); if (L < 1e-6f) return; const glm::vec3 z = d / L; glm::vec3 x = glm::cross(std::fabs(z.y) > .95f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), z); x = glm::normalize(x); const glm::vec3 y = glm::cross(z, x);
    const int rings = 7; const unsigned base = (unsigned)m.v.size();
    // rings: a hemisphere at a, the body, a hemisphere at b
    std::vector<std::pair<float, float>> R;   // (along, radius scale) with the normal's z part
    for (int i = 0; i <= rings; i++) { const float t = (float)i / rings; R.push_back({t, 0}); }
    auto ring = [&](glm::vec3 c, float r, float nz) { const float vv = glm::dot(c - a, z) * 12.f; for (int i = 0; i <= seg; i++) { const float an = 2 * PI * i / seg; const glm::vec3 rd = x * std::cos(an) + y * std::sin(an); const float nr = std::sqrt(std::max(0.f, 1 - nz * nz));
        m.v.push_back({c + rd * r * nr, glm::normalize(rd * nr + z * nz), {i / (float)seg * (r * 2 * PI * 12.f), vv}}); } };
    const int cap = 3; int count = 0;
    for (int i = cap; i >= 1; i--) { const float k = (float)i / cap * 1.5707963f; ring(a - z * r0 * std::sin(k) * .6f, r0, -std::sin(k) * .999f); count++; }
    ring(a, r0, 0); count++; ring(b, r1, 0); count++;
    for (int i = 1; i <= cap; i++) { const float k = (float)i / cap * 1.5707963f; ring(b + z * r1 * std::sin(k) * .6f, r1, std::sin(k) * .999f); count++; }
    for (int rI = 0; rI < count - 1; rI++) for (int i = 0; i < seg; i++) { const unsigned p0 = base + rI * (seg + 1) + i, p1 = p0 + seg + 1; for (unsigned k : {p0, p0 + 1, p1, p1, p0 + 1, p1 + 1}) m.i.push_back(k); } }
  // a side outline (z, y) pushed across x from x0 to x1, its edges bevelled by bev (the gun's frame, grip, receiver, stock)
  void extrudeX(const std::vector<glm::vec2>& P0, float x0, float x1, float bev = .0015f) {
    std::vector<glm::vec2> P = P0; float area = 0; for (size_t i = 0; i < P.size(); i++) { const glm::vec2 &p = P[i], &q = P[(i + 1) % P.size()]; area += p.x * q.y - q.x * p.y; } if (area < 0) std::reverse(P.begin(), P.end());
    const int n = (int)P.size(); std::vector<glm::vec2> In(n);   // the outline moved in by bev (for the bevel)
    for (int i = 0; i < n; i++) { const glm::vec2 a = P[(i + n - 1) % n], b = P[i], c = P[(i + 1) % n]; glm::vec2 e0 = glm::normalize(b - a), e1 = glm::normalize(c - b); glm::vec2 n0(-e0.y, e0.x), n1(-e1.y, e1.x); glm::vec2 nn = n0 + n1; float l = glm::length(nn); nn = l > 1e-5f ? nn / l : n0; const float cs = std::max(.35f, glm::dot(nn, n0)); In[i] = b + nn * (bev / cs); }
    auto V3 = [](float x, glm::vec2 p) { return glm::vec3(x, p.y, p.x); };
    // the two flat sides (ear clipping)
    std::vector<int> idx(n); for (int i = 0; i < n; i++) idx[i] = i; std::vector<int> tris;
    auto cross2 = [](glm::vec2 a, glm::vec2 b) { return a.x * b.y - a.y * b.x; };
    int guard = 0; while (idx.size() > 3 && guard++ < 4000) { bool cut = false; for (size_t k = 0; k < idx.size(); k++) { const int ia = idx[(k + idx.size() - 1) % idx.size()], ib = idx[k], ic = idx[(k + 1) % idx.size()]; const glm::vec2 a = In[ia], b = In[ib], c = In[ic];
        if (cross2(b - a, c - b) <= 1e-12f) continue; bool inside = false; for (int j : idx) { if (j == ia || j == ib || j == ic) continue; const glm::vec2 p = In[j]; if (cross2(b - a, p - a) >= 0 && cross2(c - b, p - b) >= 0 && cross2(a - c, p - c) >= 0) { inside = true; break; } }
        if (inside) continue; tris.insert(tris.end(), {ia, ib, ic}); idx.erase(idx.begin() + k); cut = true; break; } if (!cut) break; }
    if (idx.size() == 3) tris.insert(tris.end(), {idx[0], idx[1], idx[2]});
    for (int side = 0; side < 2; side++) { const unsigned b0 = (unsigned)m.v.size(); const float x = side ? x1 : x0; const glm::vec3 nrm(side ? 1.f : -1.f, 0, 0);
      for (int i = 0; i < n; i++) m.v.push_back({V3(x, In[i]), nrm, In[i] * 30.f}); for (size_t t = 0; t < tris.size(); t += 3) { if (side) { m.i.push_back(b0 + tris[t]); m.i.push_back(b0 + tris[t + 2]); m.i.push_back(b0 + tris[t + 1]); } else { m.i.push_back(b0 + tris[t]); m.i.push_back(b0 + tris[t + 1]); m.i.push_back(b0 + tris[t + 2]); } } }
    // the band round the outline: bevel, wall, bevel (smooth where the outline bends gently, sharp at corners)
    const float xs[4] = {x0, x0 + bev, x1 - bev, x1};
    for (int i = 0; i < n; i++) { const int j = (i + 1) % n; const glm::vec2 e = glm::normalize(P[j] - P[i]); const glm::vec2 on(e.y, -e.x);   // outward (the outline goes round anticlockwise in (z, y))
      const glm::vec3 nOut(0, on.y, on.x);
      const glm::vec3 pts[4][2] = {{V3(xs[0], In[i]), V3(xs[0], In[j])}, {V3(xs[1], P[i]), V3(xs[1], P[j])}, {V3(xs[2], P[i]), V3(xs[2], P[j])}, {V3(xs[3], In[i]), V3(xs[3], In[j])}};
      const glm::vec3 nrm[3] = {glm::normalize(nOut + glm::vec3(-1, 0, 0)), nOut, glm::normalize(nOut + glm::vec3(1, 0, 0))};
      for (int s = 0; s < 3; s++) { const unsigned b0 = (unsigned)m.v.size(); m.v.push_back({pts[s][0], nrm[s], {0, 0}}); m.v.push_back({pts[s][1], nrm[s], {1, 0}}); m.v.push_back({pts[s + 1][1], nrm[s], {1, 1}}); m.v.push_back({pts[s + 1][0], nrm[s], {0, 1}});
        for (unsigned k : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(b0 + k); } }
    // the windings above assume an anticlockwise outline seen from +x; check one face and flip all if it points in
    (void)0; }
  // a cross-section (x, y) pushed along z from z0 to z1 (the slide, the receiver's top), its front and back closed
  void extrudeZ(const std::vector<glm::vec2>& S, float z0, float z1) { std::vector<glm::vec2> P; for (auto& q : S) P.push_back({-q.x, q.y});   // reuse the side extrusion: (z, y) := (−x, y), across := z
    pge::MeshData keep; std::swap(keep, m); extrudeX(P, z0, z1, .001f); for (auto& v : m.v) { v.p = glm::vec3(-v.p.z, v.p.y, v.p.x); v.n = glm::vec3(-v.n.z, v.n.y, v.n.x); }
    const unsigned off = (unsigned)keep.v.size(); for (auto& v : m.v) keep.v.push_back(v); for (unsigned i : m.i) keep.i.push_back(i + off); std::swap(keep, m); }
  void cyl(glm::vec3 c, float r, float len, int seg = 16, float r2 = -1, int axis = 2) {   // along z (axis 2) or x (0)
    if (r2 < 0) r2 = r; const unsigned b = (unsigned)m.v.size();
    auto P = [&](float a, float rr, float z) { const glm::vec2 q(std::cos(a) * rr, std::sin(a) * rr); return axis == 2 ? c + glm::vec3(q.x, q.y, z) : c + glm::vec3(z, q.y, q.x); };
    auto Nn = [&](float a) { const glm::vec2 q(std::cos(a), std::sin(a)); return axis == 2 ? glm::vec3(q.x, q.y, 0) : glm::vec3(0, q.y, q.x); };
    for (int i = 0; i <= seg; i++) { const float a = 2 * PI * i / seg; m.v.push_back({P(a, r, -len / 2), Nn(a), {i / (float)seg, 0}}); m.v.push_back({P(a, r2, len / 2), Nn(a), {i / (float)seg, 1}}); }
    for (int i = 0; i < seg; i++) { const unsigned a = b + i * 2; if (axis == 2) { for (unsigned k : {a, a + 2, a + 1, a + 1, a + 2, a + 3}) m.i.push_back(k); } else { for (unsigned k : {a, a + 1, a + 2, a + 1, a + 3, a + 2}) m.i.push_back(k); } }
    for (int e = 0; e < 2; e++) { const unsigned cb = (unsigned)m.v.size(); const float z = e ? len / 2 : -len / 2, rr = e ? r2 : r; const glm::vec3 n = axis == 2 ? glm::vec3(0, 0, e ? 1 : -1) : glm::vec3(e ? 1 : -1, 0, 0);
      m.v.push_back({axis == 2 ? c + glm::vec3(0, 0, z) : c + glm::vec3(z, 0, 0), n, {.5f, .5f}});
      for (int i = 0; i <= seg; i++) { const float a = 2 * PI * i / seg; m.v.push_back({P(a, rr, z), n, {.5f + std::cos(a) * .5f, .5f + std::sin(a) * .5f}}); }
      for (int i = 0; i < seg; i++) { const bool flip = (e == 1) == (axis == 2); if (flip) { m.i.push_back(cb); m.i.push_back(cb + 1 + i); m.i.push_back(cb + 2 + i); } else { m.i.push_back(cb); m.i.push_back(cb + 2 + i); m.i.push_back(cb + 1 + i); } } } }
};
glm::mat4 euler(const glm::vec3& r) { glm::mat4 M(1); M = glm::rotate(M, r.y, {0, 1, 0}); M = glm::rotate(M, r.x, {1, 0, 0}); M = glm::rotate(M, r.z, {0, 0, 1}); return M; }
unsigned makeTex(int kind) {   // 0 bullet hole · 1 blood splash · 2 blood pool · 3 muzzle flash
  const int N = 128; std::vector<uint8_t> px(N * N * 4); std::mt19937 r(kind * 77 + 3); auto R = [&]() { return std::uniform_real_distribution<float>(0, 1)(r); };
  std::vector<float> blobs; for (int i = 0; i < (kind == 1 ? 26 : kind == 2 ? 12 : 0); i++) { const float a = R() * 2 * PI, d = kind == 1 ? std::pow(R(), 1.6f) * .85f : R() * .4f; blobs.insert(blobs.end(), {.5f + std::cos(a) * d * .5f, .5f + std::sin(a) * d * .5f, (kind == 1 ? .02f + R() * .07f * (1 - d) : .12f + R() * .14f)}); }
  for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) { const float u = (x + .5f) / N - .5f, v = (y + .5f) / N - .5f, d = std::sqrt(u * u + v * v) * 2; uint8_t* p = &px[(y * N + x) * 4]; float a = 0; glm::vec3 c(0);
    if (kind == 0) { const float ang = std::atan2(v, u); const float crack = std::pow(std::fabs(std::sin(ang * 5 + std::sin(ang * 3) * 2)), 40.f) * (d < .9f ? 1 : 0) * (1 - d);
      const float hole = d < .16f ? 1 : 0, ring = std::exp(-std::pow((d - .2f) / .09f, 2.f)), soot = std::exp(-d * d * 4) * .55f;
      c = glm::mix(glm::vec3(.42f, .40f, .37f), glm::vec3(.015f), std::max(hole, std::max(crack * .8f, soot * .7f))); a = std::clamp(hole + ring * .9f + crack + soot, 0.f, 1.f); }
    else if (kind == 3) { const float ang = std::atan2(v, u); const float star = std::pow(std::fabs(std::cos(ang * 3)), 6.f) * std::exp(-d * 2.2f) + std::exp(-d * d * 18);
      c = glm::vec3(1, .75f, .4f) * std::min(1.f, star * 1.4f) + glm::vec3(1, 1, .9f) * std::exp(-d * d * 60); a = std::clamp(star, 0.f, 1.f); }
    else { float f = 0; for (size_t i = 0; i < blobs.size(); i += 3) { const float du = (x + .5f) / N - blobs[i], dv = (y + .5f) / N - blobs[i + 1]; f += blobs[i + 2] * blobs[i + 2] / (du * du + dv * dv + 1e-5f); }
      if (kind == 1) f += .05f / (d * d + .02f); const float m = std::clamp((f - 1) * 3, 0.f, 1.f) * (d < 1 ? 1 : 0); c = glm::vec3(.16f, .005f, .004f) * (.7f + .3f * R()); a = m * (kind == 2 ? .92f : .95f); }
    p[0] = (uint8_t)(std::clamp(c.r, 0.f, 1.f) * 255); p[1] = (uint8_t)(std::clamp(c.g, 0.f, 1.f) * 255); p[2] = (uint8_t)(std::clamp(c.b, 0.f, 1.f) * 255); p[3] = (uint8_t)(a * 255); }
  return texFromRGBA(px.data(), N, N, true); }
}  // namespace

constexpr int Weapons::MAG[3];

void Weapons::init() {
  auto part = [](std::vector<Part>& to, glm::vec3 col, float metal, float rough, int move, const std::function<void(MB&)>& fn, glm::vec3 em = glm::vec3(0)) { MB b; fn(b); Part p; p.mesh = pge::upload(b.m, false, false); p.color = col; p.metal = metal; p.rough = rough; p.move = move; p.emissive = em; to.push_back(std::move(p)); };
  const glm::vec3 black(.035f, .035f, .038f), poly(.05f, .05f, .052f), steel(.16f, .16f, .17f), glove(.03f, .03f, .032f), sleeve(.05f, .06f, .09f), skin(.5f, .36f, .3f);
  // ---- the pistol (a 9 mm duty pistol): bore along −z, origin at the slide's back on the bore
  part(pistol_, black, .75f, .32f, 1, [](MB& b) { b.extrudeZ({{-.0125f, -.0085f}, {.0125f, -.0085f}, {.0125f, .0145f}, {.0092f, .0212f}, {-.0092f, .0212f}, {-.0125f, .0145f}}, -.19f, 0.f);   // the slide, its top edges cut
      for (int i = 0; i < 6; i++) for (float s : {-1.f, 1.f}) b.box({s * .0128f, .006f, -.012f - i * .0045f}, {.0012f, .022f, .002f}); });                 // rear serrations
  part(pistol_, glm::vec3(.01f), .2f, .8f, 1, [](MB& b) { b.box({.0127f, .012f, -.065f}, {.0012f, .011f, .035f}); });                                    // ejection port
  part(pistol_, steel, .9f, .25f, 0, [](MB& b) { b.cyl({0, .004f, -.192f}, .0068f, .01f, 18); });                                                         // the barrel's muzzle
  part(pistol_, glm::vec3(.002f), 0, 1, 0, [](MB& b) { b.cyl({0, .004f, -.1975f}, .0046f, .002f, 14); });                                                 // its hole
  part(pistol_, black, .7f, .4f, 1, [](MB& b) { b.box({0, .0275f, -.181f}, {.0035f, .006f, .006f}); b.box({-.0052f, .0285f, -.009f}, {.0045f, .008f, .007f}); b.box({.0052f, .0285f, -.009f}, {.0045f, .008f, .007f}); b.box({0, .0255f, -.009f}, {.015f, .004f, .007f}); });
  part(pistol_, glm::vec3(.05f, .2f, .06f), 0, .5f, 1, [](MB& b) { b.cyl({0, .028f, -.1845f}, .0013f, .001f, 8); b.cyl({-.0052f, .029f, -.0127f}, .0013f, .001f, 8); b.cyl({.0052f, .029f, -.0127f}, .0013f, .001f, 8); }, glm::vec3(.25f, 1.6f, .35f));   // tritium dots
  part(pistol_, poly, .05f, .72f, 0, [](MB& b) {   // the frame and grip as one moulded piece: its side outline (finger grooves, beavertail), bevelled edges
      std::vector<glm::vec2> P = {{.004f, -.0085f}, {-.178f, -.0085f}, {-.181f, -.013f}, {-.181f, -.03f}, {-.112f, -.032f}, {-.106f, -.028f}, {-.05f, -.028f}};
      const glm::vec2 g0(-.046f, -.036f), g1(-.022f, -.128f); const float gt[] = {0, .18f, .26f, .34f, .46f, .54f, .62f, .74f, .82f, .9f, 1}; const float gi[] = {0, 0, .004f, 0, 0, .004f, 0, 0, .004f, 0, 0};
      for (int i = 0; i < 11; i++) { const glm::vec2 q = glm::mix(g0, g1, gt[i]); P.push_back({q.x + gi[i], q.y}); }
      P.insert(P.end(), {{-.02f, -.134f}, {.028f, -.134f}, {.03f, -.128f}, {.013f, -.04f}, {.015f, -.027f}, {.023f, -.02f}, {.017f, -.011f}});
      b.extrudeX(P, -.0118f, .0118f, .0018f);
      b.extrudeX({{-.048f, -.03f}, {-.05f, -.061f}, {-.072f, -.066f}, {-.098f, -.062f}, {-.11f, -.045f}, {-.11f, -.031f}, {-.105f, -.031f}, {-.105f, -.044f}, {-.096f, -.057f}, {-.072f, -.061f}, {-.055f, -.057f}, {-.053f, -.03f}}, -.0045f, .0045f, .001f);   // trigger guard
      for (int i = 0; i < 3; i++) b.box({0, -.0335f, -.13f - i * .014f}, {.021f, .003f, .005f});                                                            // the rail's slots
      for (int i = 0; i < 6; i++) for (float sd : {-1.f, 1.f}) b.box({sd * .0122f, -.05f - i * .012f, -.01f - i * .0028f}, {.0012f, .007f, .03f}, -.26f); });   // grip texture
  part(pistol_, black, .6f, .45f, 4, [](MB& b) { b.box({0, -.04f, -.068f}, {.006f, .022f, .007f}, .25f); });                                              // trigger
  part(pistol_, poly, .3f, .5f, 2, [](MB& b) { b.extrudeX({{-.021f, -.133f}, {.029f, -.133f}, {.031f, -.141f}, {-.023f, -.141f}}, -.0142f, .0142f, .0015f); b.box({0, -.09f, .003f}, {.021f, .07f, .034f}, -.26f); });   // magazine
  part(pistol_, steel, .8f, .35f, 0, [](MB& b) { b.box({-.0128f, -.008f, -.06f}, {.002f, .006f, .012f}); b.box({-.0128f, -.006f, -.03f}, {.002f, .004f, .016f}); });   // slide stop, takedown
  // the hands on it: the right round the grip, the left wrapped over it (thumbs forward), the sleeves going back out of view
  part(hands_, glove, 0, .78f, 0, [](MB& b) {   // (gloves: leather-like rubber; sleeves: the uniform's fabric)
      auto frontZ = [](float y) { return -.046f + (-.036f - y) / .092f * .024f; };
      // the right hand: palm round the back strap, three fingers round the front under the guard, the index finger straight along the frame
      b.tube({.004f, -.05f, .03f}, {.006f, -.122f, .046f}, .021f, .023f, 14); b.tube({.017f, -.055f, .008f}, {.019f, -.12f, .026f}, .017f, .018f, 12);
      for (int i = 0; i < 3; i++) { const float y = -.074f - i * .019f, zf = frontZ(y); const float r = i == 2 ? .0078f : .0088f;
        b.tube({.017f, y, zf + .016f}, {.015f, y, zf - .006f}, r, r); b.tube({.015f, y, zf - .006f}, {-.004f, y - .002f, zf - .012f}, r, r * .95f); }
      b.tube({.016f, -.026f, -.03f}, {.0155f, -.024f, -.082f}, .0085f, .0078f);
      // the left hand wrapped over the right: its fingers over the right's, the palm on the grip's left side, the thumb forward along the frame
      for (int i = 0; i < 4; i++) { const float y = -.07f - i * .017f, zf = frontZ(y) - .012f; const float r = i == 3 ? .0075f : .0086f;
        b.tube({-.026f, y, zf + .018f}, {-.014f, y, zf - .006f}, r, r); b.tube({-.014f, y, zf - .006f}, {.02f, y + .001f, zf - .008f}, r, r * .95f); }
      b.tube({-.026f, -.06f, .004f}, {-.027f, -.118f, .018f}, .02f, .021f, 14); b.tube({-.017f, -.03f, -.035f}, {-.0165f, -.025f, -.098f}, .0092f, .0082f);
      b.tube({-.008f, -.02f, -.006f}, {-.011f, -.018f, -.062f}, .0092f, .0082f);                                                    // the right thumb over the left
      b.tube({.007f, -.105f, .043f}, {.014f, -.118f, .065f}, .024f, .025f, 14); b.tube({-.028f, -.1f, .028f}, {-.036f, -.112f, .05f}, .024f, .025f, 14); });   // the glove cuffs
  part(hands_, sleeve, 0, .9f, 0, [](MB& b) { b.tube({.014f, -.118f, .065f}, {.04f, -.16f, .14f}, .03f, .036f, 14); b.tube({-.036f, -.112f, .05f}, {-.078f, -.16f, .13f}, .03f, .036f, 14); b.tube({.04f, -.16f, .14f}, {.1f, -.27f, .44f}, .041f, .045f, 16); b.tube({-.078f, -.16f, .13f}, {-.18f, -.28f, .42f}, .041f, .045f, 16);
      b.tube({.038f, -.157f, .133f}, {.042f, -.163f, .15f}, .046f, .046f, 16); b.tube({-.076f, -.157f, .123f}, {-.08f, -.163f, .14f}, .046f, .046f, 16); });   // the cuffs
  // ---- the shotgun (pump action, 12 gauge)
  part(shotgun_, black, .7f, .38f, 0, [](MB& b) {   // the receiver (its side outline, the loading port under it), barrel and its rib, the magazine tube
      b.extrudeX({{.07f, -.034f}, {.07f, .012f}, {.06f, .026f}, {-.115f, .026f}, {-.12f, .02f}, {-.12f, -.03f}, {-.11f, -.036f}, {.04f, -.036f}}, -.017f, .017f, .003f);
      b.extrudeX({{-.06f, -.028f}, {.03f, -.028f}, {.03f, -.0365f}, {-.06f, -.0365f}}, -.0172f, .0172f, .0008f);   // the ejection / loading port's dark edge
      b.cyl({0, .012f, -.42f}, .0105f, .6f, 20); b.box({0, .0235f, -.42f}, {.006f, .003f, .6f}); for (int i = 0; i < 12; i++) b.box({0, .0255f, -.15f - i * .05f}, {.0062f, .0012f, .01f});
      b.cyl({0, -.016f, -.38f}, .0115f, .52f, 18); b.cyl({0, -.016f, -.645f}, .0128f, .022f, 18);
      b.box({0, -.003f, -.71f}, {.009f, .032f, .014f}); b.extrudeX({{.03f, -.036f}, {.075f, -.036f}, {.075f, -.062f}, {.06f, -.066f}, {.035f, -.06f}, {.04f, -.042f}, {.068f, -.042f}, {.068f, -.056f}, {.044f, -.056f}, {.036f, -.044f}}, -.005f, .005f, .001f); });
  part(shotgun_, glm::vec3(.6f, .55f, .45f), .9f, .25f, 0, [](MB& b) { b.cyl({0, .028f, -.715f}, .0022f, .004f, 10); });                              // bead sight
  part(shotgun_, glm::vec3(.002f), 0, 1, 0, [](MB& b) { b.cyl({0, .012f, -.7215f}, .0088f, .002f, 16); });
  part(shotgun_, glm::vec3(.06f, .055f, .05f), .05f, .6f, 0, [](MB& b) { b.extrudeX({{.07f, -.012f}, {.07f, -.036f}, {.11f, -.13f}, {.15f, -.145f}, {.18f, -.12f}, {.15f, -.06f}, {.48f, -.08f}, {.5f, -.17f}, {.46f, -.19f}, {.2f, -.16f}, {.16f, -.17f}, {.12f, -.155f}, {.08f, -.07f}}, -.017f, .017f, .004f); });   // pistol grip and stock
  part(shotgun_, glm::vec3(.06f, .055f, .05f), .05f, .55f, 1, [](MB& b) { b.extrudeZ({{-.019f, -.042f}, {.019f, -.042f}, {.024f, -.03f}, {.024f, -.008f}, {.016f, .002f}, {-.016f, .002f}, {-.024f, -.008f}, {-.024f, -.03f}}, -.4f, -.2f); for (int i = 0; i < 9; i++) for (float sd : {-1.f, 1.f}) b.box({sd * .0243f, -.019f, -.225f - i * .019f}, {.002f, .03f, .007f}); });   // the pump, its grooves
  part(shotgun_, black, .6f, .45f, 4, [](MB& b) { b.box({0, -.03f, .04f}, {.006f, .02f, .007f}, .2f); });
  part(shotgun_, glove, 0, .78f, 0, [](MB& b) {   // the right hand round the pistol grip, the index finger along the receiver
      b.tube({.004f, -.06f, .135f}, {.006f, -.125f, .16f}, .022f, .024f, 14); b.tube({.018f, -.06f, .12f}, {.02f, -.12f, .14f}, .017f, .018f, 12);
      for (int i = 0; i < 3; i++) { const float y = -.07f - i * .019f, zf = .085f + (-.07f - y) * .35f; b.tube({.019f, y, zf + .018f}, {.016f, y, zf - .004f}, .0088f, .0088f); b.tube({.016f, y, zf - .004f}, {-.016f, y - .002f, zf - .006f}, .0088f, .0084f); }
      b.tube({.019f, -.03f, .06f}, {.0185f, -.024f, .01f}, .0085f, .0078f); b.tube({-.016f, -.03f, .11f}, {-.018f, -.012f, .07f}, .0092f, .0085f);
      b.tube({.008f, -.122f, .168f}, {.016f, -.132f, .185f}, .025f, .026f, 14); });
  part(shotgun_, sleeve, 0, .9f, 0, [](MB& b) { b.tube({.016f, -.132f, .185f}, {.045f, -.16f, .24f}, .031f, .037f, 14); b.tube({.045f, -.16f, .24f}, {.11f, -.26f, .5f}, .041f, .045f, 16); b.tube({.043f, -.157f, .233f}, {.047f, -.163f, .25f}, .046f, .046f, 16); });
  part(shotgun_, glove, 0, .78f, 1, [](MB& b) {   // the left hand under the pump, fingers curled up its right side, thumb on the left
      b.tube({-.012f, -.05f, -.27f}, {.012f, -.05f, -.33f}, .022f, .022f, 14);
      for (int i = 0; i < 4; i++) { const float z = -.27f - i * .018f; b.tube({.014f, -.05f, z}, {.03f, -.03f, z}, .0085f, .0085f); b.tube({.03f, -.03f, z}, {.03f, -.005f, z - .002f}, .0085f, .008f); }
      b.tube({-.026f, -.04f, -.27f}, {-.03f, -.012f, -.33f}, .0095f, .0088f);
      b.tube({-.006f, -.068f, -.255f}, {-.016f, -.083f, -.235f}, .025f, .026f, 14); });
  part(shotgun_, sleeve, 0, .9f, 1, [](MB& b) { b.tube({-.016f, -.083f, -.235f}, {-.06f, -.14f, -.16f}, .031f, .037f, 14); b.tube({-.06f, -.14f, -.16f}, {-.2f, -.28f, .15f}, .041f, .045f, 16); b.tube({-.058f, -.137f, -.165f}, {-.062f, -.143f, -.15f}, .046f, .046f, 16); });
  for (std::vector<Part>* v : {&pistol_, &shotgun_, &hands_}) for (Part& p : *v) { if (p.color == glove) p.mat = M_RUBBER; else if (p.color == sleeve) p.mat = M_FABRIC; }
  holeTex_ = makeTex(0); bloodTex_ = makeTex(1); poolTex_ = makeTex(2); flashTex_ = makeTex(3);
  reset(); }

void Weapons::reset() { cur = 1; have[0] = false; have[1] = true; have[2] = false; mag[1] = 15; reserve[1] = 15; mag[2] = 0; reserve[2] = 0; reloadT = 0; cool = 0; slide = 0; decals_.clear(); sparks_.clear(); shells_.clear(); aimK = 0; pendingSwitch = 0; switchT = 0; }

void Weapons::addDecal(const glm::vec3& p, const glm::vec3& n, int kind, float size) { decals_.push_back({p, n, 0, size, kind}); if (decals_.size() > 90) decals_.erase(decals_.begin()); }

void Weapons::fire(const glm::mat4& C, Mall& mall, Enemies& en, Sound& snd) {
  const glm::vec3 eye(C[3]), fwd = -glm::normalize(glm::vec3(C[2])), up = glm::normalize(glm::vec3(C[1])), rt = glm::normalize(glm::vec3(C[0]));
  const bool sg = cur == 2; mag[cur]--; snd.play(sg ? "shotgun" : "pistol", sg ? 1.f : .9f, nullptr, rnd(.96f, 1.04f)); noise = 1;
  const int pellets = sg ? 9 : 1; const float spread = sg ? .055f : glm::mix(.028f, .004f, aimK);
  for (int k = 0; k < pellets; k++) {
    const float a = rnd(0, 2 * PI), r = std::sqrt(rnd(0, 1)) * spread; const glm::vec3 d = glm::normalize(fwd + rt * std::cos(a) * r + up * std::sin(a) * r);
    float tw = 120; glm::vec3 n(0, 1, 0); const bool hw = mall.rayHit(eye, d, 120, tw, &n); float te = 1e9f; int idx = -1; bool head = false; const bool he = en.rayHit(eye, d, std::min(tw, 120.f), te, idx, head);
    if (std::getenv("TLR_DBGHIT")) std::fprintf(stderr, "fire eye %.2f %.2f %.2f d %.3f %.3f %.3f tw %.2f he %d te %.2f idx %d head %d\n", eye.x, eye.y, eye.z, d.x, d.y, d.z, tw, (int)he, te, idx, (int)head);
    if (he && te < tw) { const glm::vec3 p = eye + d * te; en.damage(idx, (sg ? 15.f : 34.f) * (head ? 3.f : 1.f) * (sg ? std::clamp(1.4f - te / 14, .35f, 1.f) : 1.f), head, d, snd);
      for (int i = 0; i < 14; i++) sparks_.push_back({p, d * rnd(.5f, 2.5f) + glm::vec3(rnd(-1.4f, 1.4f), rnd(-.3f, 1.6f), rnd(-1.4f, 1.4f)), 0, rnd(.35f, .8f), 2});
      float tb; glm::vec3 nb; if (mall.rayHit(p, d, 3.f, tb, &nb)) addDecal(p + d * tb + nb * .004f, nb, 1, rnd(.35f, .7f));   // the wall behind gets the blood
      snd.play("flesh", .8f, &p); }
    else if (hw) { const glm::vec3 p = eye + d * tw; addDecal(p + n * .003f, n, 0, sg ? rnd(.045f, .065f) : rnd(.065f, .085f));
      const glm::vec3 refl = glm::reflect(d, n);
      for (int i = 0; i < (sg ? 4 : 9); i++) sparks_.push_back({p + n * .01f, (refl * rnd(1.5f, 5) + glm::vec3(rnd(-1.5f, 1.5f), rnd(-.5f, 2), rnd(-1.5f, 1.5f))), 0, rnd(.12f, .35f), 0});
      for (int i = 0; i < (sg ? 2 : 6); i++) sparks_.push_back({p + n * .02f, n * rnd(.3f, .9f) + glm::vec3(rnd(-.3f, .3f), rnd(0, .4f), rnd(-.3f, .3f)), 0, rnd(.7f, 1.4f), 1});
      if (k == 0) snd.play("clink", .25f, &p, rnd(.7f, 1.3f)); } }
  // the gun kicks: back into the hands, the muzzle up; the camera with it a little; the slide flies back, brass out to the right
  kickV_ += glm::vec3(rnd(-.15f, .15f), .25f, sg ? 2.6f : 1.5f) * (1 - aimK * .35f); rotV_ += glm::vec3(sg ? 30.f : 17.f, rnd(-3, 3), rnd(-5, 5)) * (1 - aimK * .4f);
  recoilCam += glm::vec2(sg ? .045f : .016f, rnd(-.006f, .006f)) * (1 - aimK * .3f);
  { const glm::vec3 mz = glm::vec3(gunW_ * glm::vec4(0, .006f, sg ? -.74f : -.21f, 1)); for (int i = 0; i < (sg ? 7 : 4); i++) sparks_.push_back({mz, fwd * rnd(.2f, .8f) + glm::vec3(rnd(-.1f, .1f), rnd(.1f, .35f), rnd(-.1f, .1f)), 0, rnd(.9f, 1.8f), 3}); }   // smoke from the muzzle
  slide = 1; flashT = .055f; flashRot_ = rnd(0, 2 * PI); triggerT = .08f;
  if (!sg) { const glm::vec3 port = glm::vec3(gunW_ * glm::vec4(.015f, .012f, -.065f, 1)); const glm::mat3 G(gunW_);
    shells_.push_back({port, G * glm::vec3(rnd(1.8f, 2.6f), rnd(1.6f, 2.4f), rnd(.2f, .6f)), glm::normalize(G * glm::vec3(rnd(-1, 1), 1, rnd(-1, 1))), 0, rnd(15, 30), 0, 0, false}); }
  else pumpT = .55f; cool = sg ? .9f : .12f; if (mag[cur] <= 0 && !sg) slide = .85f; }

void Weapons::tick(float dt, const WeaponInput& in, const glm::mat4& C, Mall& mall, Enemies& en, Sound& snd) {
  noise = std::max(0.f, noise - dt * 2); recoilCam = glm::vec2(0); bloodFlash = std::max(0.f, bloodFlash - dt);
  const glm::vec3 eye(C[3]), fwd = -glm::normalize(glm::vec3(C[2]));
  // switching: 1 pistol, 2 shotgun (the gun goes down, the other comes up)
  if (in.select && in.select != cur && owns(in.select) && !reloadT && !pendingSwitch) { pendingSwitch = in.select; switchT = .3f; snd.play("magout", .3f); }
  if (pendingSwitch) { switchT -= dt; if (switchT <= 0) { if (cur != pendingSwitch) { cur = pendingSwitch; switchT = .3f; snd.play("slide", .35f); } else pendingSwitch = 0; } }
  const float switchK = pendingSwitch ? (cur != pendingSwitch ? 1 - std::max(0.f, switchT) / .3f : std::max(0.f, switchT) / .3f) : 0;
  // tucked against a wall: the gun pulls back and up (and won't fire into it)
  { float tw; const float reach = cur == 2 ? .95f : .62f; const float target = mall.rayHit(eye, fwd, reach, tw) ? glm::clamp(1 - (tw - .25f) / (reach - .25f), 0.f, 1.f) : 0.f; tuck_ += (target - tuck_) * std::min(1.f, dt * 10); }
  const bool canAim = !in.sprint && !reloadT && tuck_ < .5f && !pendingSwitch && !in.busy;
  aimK += ((in.aim && canAim ? 1.f : 0.f) - aimK) * std::min(1.f, dt * (in.aim ? 11.f : 9.f));
  lowered_ += (((in.sprint && !in.aim) || in.busy ? 1.f : 0.f) - lowered_) * std::min(1.f, dt * 7);
  // fire, reload
  cool = std::max(0.f, cool - dt); triggerT = std::max(0.f, triggerT - dt); flashT = std::max(0.f, flashT - dt);
  if (slide > 0 && !(mag[cur] <= 0 && cur == 1)) slide = std::max(0.f, slide - dt / .07f);
  if (pumpT > 0) { const float before = pumpT; pumpT = std::max(0.f, pumpT - dt); if (before > .38f && pumpT <= .38f) { snd.play("pump", .7f);
      const glm::vec3 port = glm::vec3(gunW_ * glm::vec4(.02f, 0, -.03f, 1)); const glm::mat3 G(gunW_); shells_.push_back({port, G * glm::vec3(rnd(1.4f, 2), rnd(1.2f, 1.8f), rnd(0, .4f)), glm::normalize(G * glm::vec3(rnd(-1, 1), 1, rnd(-1, 1))), 0, rnd(10, 20), 0, 0, true}); } }
  const bool ready = !reloadT && !pendingSwitch && cool <= 0 && pumpT <= 0 && tuck_ < .6f && lowered_ < .3f && !in.busy && have[cur];
  if (in.fire && ready) { if (mag[cur] > 0) fire(C, mall, en, snd); else { snd.play("dry", .6f); cool = .25f; triggerT = .06f; } }
  if (in.fire && reloadT > 0 && cur == 2 && mag[2] > 0) { reloadT = 0; }   // the shotgun: firing stops loading shells
  const bool wantReload = (in.reload || (in.fire && ready && mag[cur] <= 0 && reserve[cur] > 0)) && !reloadT && mag[cur] < MAG[cur] && reserve[cur] > 0 && !pendingSwitch && !in.busy;
  if (wantReload) { emptyReload = mag[cur] <= 0; reloadLen = cur == 1 ? (emptyReload ? 2.05f : 1.65f) : .62f; reloadT = reloadLen; if (cur == 1) snd.play("magout", .6f); }
  if (reloadT > 0) { const float before = reloadT; reloadT = std::max(0.f, reloadT - dt); const float p0 = (reloadLen - before) / reloadLen, p1 = (reloadLen - reloadT) / reloadLen;
    if (cur == 1) { if (p0 < .55f && p1 >= .55f) snd.play("magin", .7f); if (emptyReload && p0 < .82f && p1 >= .82f) { snd.play("slide", .7f); slide = 1; }
      if (reloadT <= 0) { const int need = MAG[1] - mag[1], take = std::min(need, reserve[1]); mag[1] += take; reserve[1] -= take; slide = 0; } }
    else { if (p0 < .6f && p1 >= .6f) { snd.play("shellin", .6f); mag[2]++; reserve[2]--; }
      if (reloadT <= 0 && mag[2] < MAG[2] && reserve[2] > 0 && !in.fire) { reloadT = reloadLen; }   // the next shell
      else if (reloadT <= 0 && emptyReload) { pumpT = .45f; emptyReload = false; } } }
  // where the gun sits: at the hip low and to the right, at the sights in the middle; the springs (recoil, sway, steps)
  const bool sg = cur == 2;
  const glm::vec3 hip = sg ? glm::vec3(.085f, -.15f, -.5f) : glm::vec3(.065f, -.135f, -.47f), ads = sg ? glm::vec3(0, -.05f, -.42f) : glm::vec3(0, -.055f, -.46f);
  glm::vec3 tp = glm::mix(hip, ads, aimK), tr = glm::mix(sg ? glm::vec3(.0f, .02f, -.02f) : glm::vec3(.02f, .05f, -.03f), glm::vec3(.004f, 0, 0), aimK);   // at the sights the barrel tips up a hair: it meets the middle of the picture ~12 m out
  tp += glm::vec3(.03f, -.09f, .06f) * lowered_; tr += glm::vec3(-.55f, .55f, .25f) * lowered_;
  tp += glm::vec3(-.01f, .03f, .14f) * tuck_; tr += glm::vec3(.7f, -.35f, .1f) * tuck_;
  tp += glm::vec3(0, -.22f, .05f) * switchK; tr += glm::vec3(-.9f, 0, 0) * switchK;
  if (reloadT > 0) { const float p = 1 - reloadT / reloadLen, k = std::sin(std::min(1.f, p * 1.15f) * PI); if (cur == 1) { tr += glm::vec3(.25f, -.25f, .55f) * k; tp += glm::vec3(-.03f, .01f, .02f) * k; } else { tr += glm::vec3(.1f, -.2f, -.45f) * std::min(1.f, p * 6) ; tp += glm::vec3(-.02f, -.02f, 0); } }
  // walking: the gun rides the steps, and lags the turns of the body
  bobT += dt * (in.speed > .2f ? 1.2f + in.speed * .9f : 0); const float amp = std::min(1.f, in.speed / 4.5f) * (1 - aimK * .75f);
  tp += glm::vec3(std::sin(bobT * 2.6f) * .008f, -std::fabs(std::cos(bobT * 2.6f)) * .009f, 0) * amp; tr.z += std::sin(bobT * 2.6f) * .02f * amp;
  swayX += (std::clamp(-in.look.x * .0016f, -.08f, .08f) - swayX) * std::min(1.f, dt * 9); swayY += (std::clamp(-in.look.y * .0016f, -.08f, .08f) - swayY) * std::min(1.f, dt * 9);
  tr.y += swayX * (1 - aimK * .6f); tr.x += swayY * (1 - aimK * .6f); tp.x -= swayX * .05f;
  // breathing: a slow drift, smaller when aiming
  { static float bt = 0; bt += dt; const float k = 1 - aimK * .7f; tr.x += std::sin(bt * 1.3f) * .006f * k; tr.y += std::sin(bt * .7f + 1) * .005f * k; tp.y += std::sin(bt * 1.3f) * .0015f * k; }
  const float sp = 220, dmp = 26; posV_ += ((tp - pos_) * sp - posV_ * dmp) * dt; pos_ += posV_ * dt; rotV_ += ((tr - rot_) * sp - rotV_ * dmp) * dt; rot_ += rotV_ * dt;
  kickV_ += (-kick_ * 520.f - kickV_ * 32.f) * dt; kick_ += kickV_ * dt;
  gunW_ = C * glm::translate(glm::mat4(1), pos_ + glm::vec3(0, 0, kick_.z * .045f) + glm::vec3(kick_.x * .01f, kick_.y * .01f, 0)) * euler(rot_);
  // brass and sparks
  for (Shell& s : shells_) { s.life += dt; if (s.bounces > 3) continue; s.v.y -= 9.8f * dt; s.p += s.v * dt; s.ang += s.angV * dt;
    float gh; if (mall.ground(s.p.x, s.p.y + .3f, s.p.z, gh, .3f) && s.p.y < gh + .005f) { s.p.y = gh + .005f; if (s.v.y < -.6f) { s.v.y *= -.35f; s.v.x *= .5f; s.v.z *= .5f; s.angV *= .6f; s.bounces++; snd.play("clink", std::min(.4f, -s.v.y * .6f + .1f), &s.p, s.shotgun ? .55f : rnd(.9f, 1.2f)); } else { s.v = glm::vec3(0); s.angV = 0; s.bounces = 9; } } }
  if (shells_.size() > 40) shells_.erase(shells_.begin());
  for (Spark& s : sparks_) { s.life += dt; s.v.y -= (s.kind == 1 ? .4f : s.kind == 3 ? -.15f : 9.8f) * dt; s.v *= (s.kind == 1 || s.kind == 3 ? std::pow(.15f, dt) : 1.f); s.p += s.v * dt; }
  sparks_.erase(std::remove_if(sparks_.begin(), sparks_.end(), [](const Spark& s) { return s.life > s.max; }), sparks_.end());
  for (Decal& d : decals_) d.t += dt;
}

void Weapons::draw(pge::Frame& f, bool hands) const {
  // the holes, the blood (decals on the surfaces)
  for (const Decal& d : decals_) { pge::DrawItem it; it.mesh = &pge::primitive("Plane"); glm::vec3 n = glm::normalize(d.n); glm::vec3 t = std::fabs(n.y) > .9f ? glm::vec3(1, 0, 0) : glm::normalize(glm::cross(glm::vec3(0, 1, 0), n)); const glm::vec3 b = glm::cross(n, t);
    const float grow = d.kind == 2 ? std::min(1.f, .2f + d.t * .25f) : 1; const float sz = d.size * grow; const float rot = (d.p.x * 13.1f + d.p.z * 7.3f);
    const glm::vec3 t2 = t * std::cos(rot) + b * std::sin(rot), b2 = glm::cross(n, t2);
    it.model = glm::mat4(glm::vec4(t2 * sz, 0), glm::vec4(n, 0), glm::vec4(b2 * sz, 0), glm::vec4(d.p, 1)); it.tex[0] = d.kind == 0 ? holeTex_ : d.kind == 1 ? bloodTex_ : poolTex_; it.blend = true; it.castShadow = false; it.decal = true;
    it.color = glm::vec3(1); it.rough = d.kind == 0 ? .9f : .18f; it.metal = 0; f.draws.push_back(it); }
  for (const Shell& s : shells_) { pge::DrawItem it; it.mesh = &pge::primitive("Cylinder"); glm::mat4 M = glm::translate(glm::mat4(1), s.p) * glm::rotate(glm::mat4(1), s.ang, s.axis);
    it.model = glm::scale(M, s.shotgun ? glm::vec3(.021f, .06f, .021f) : glm::vec3(.0095f, .019f, .0095f)); it.color = s.shotgun ? glm::vec3(.5f, .05f, .04f) : glm::vec3(.85f, .62f, .28f); it.metal = s.shotgun ? .1f : 1; it.rough = s.shotgun ? .5f : .28f; it.castShadow = false; f.draws.push_back(it); }
  for (const Spark& s : sparks_) { pge::DrawItem it; it.mesh = &pge::primitive(s.kind == 1 || s.kind == 3 ? "Sphere" : "Cube"); const float k = 1 - s.life / s.max; const glm::vec3 v = s.v + glm::vec3(1e-4f);
    const glm::vec3 z = glm::normalize(v), x = glm::normalize(glm::cross(std::fabs(z.y) > .9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0), z)), y = glm::cross(z, x);
    const float len = s.kind == 0 ? std::min(.12f, glm::length(v) * .018f) : s.kind == 1 ? .05f + s.life * .1f : s.kind == 3 ? .012f + s.life * .05f : .025f, w = s.kind == 0 ? .004f : s.kind == 1 ? .04f + s.life * .08f : s.kind == 3 ? .01f + s.life * .045f : .02f;
    it.model = glm::mat4(glm::vec4(x * w, 0), glm::vec4(y * w, 0), glm::vec4(z * len, 0), glm::vec4(s.p, 1)); it.castShadow = false;
    if (s.kind == 0) { it.color = glm::vec3(0); it.emissive = glm::vec3(6, 3.2f, 1.2f) * k; it.unlit = true; it.additive = true; }
    else if (s.kind == 1 || s.kind == 3) { it.color = glm::vec3(.5f, .48f, .45f); it.opacity = (s.kind == 3 ? .07f : .14f) * k; it.blend = true; it.rough = 1; }
    else { it.color = glm::vec3(.14f, .005f, .004f); it.rough = .3f; }
    f.draws.push_back(it); }
  if (!hands || !have[cur]) return;
  // the gun and the hands (no shadows: the light is the chest's)
  const std::vector<Part>& G = cur == 1 ? pistol_ : shotgun_;
  const float sl = cur == 1 ? slide * .03f : 0; float pump = 0; if (cur == 2 && pumpT > 0) { const float p = 1 - pumpT / .55f; pump = std::sin(std::min(1.f, p * 1.2f) * PI) * .085f; }
  float magOff = 0; if (cur == 1 && reloadT > 0) { const float p = 1 - reloadT / reloadLen; magOff = p < .2f ? p / .2f * -.25f : p < .35f ? -.25f : p < .55f ? -.25f + (p - .35f) / .2f * .25f : 0; }
  auto put = [&](const Part& p) { pge::DrawItem d; d.mesh = &p.mesh; glm::mat4 M = gunW_;
    if (p.move == 1) M = M * glm::translate(glm::mat4(1), glm::vec3(0, 0, cur == 1 ? sl : pump)); else if (p.move == 2) M = M * glm::translate(glm::mat4(1), glm::vec3(0, magOff, magOff * -.28f)); else if (p.move == 4 && triggerT > 0) M = M * glm::translate(glm::mat4(1), glm::vec3(0, 0, .004f));
    d.model = M; d.color = p.color; d.metal = p.metal; d.rough = p.rough; d.emissive = p.emissive; d.castShadow = false;
    if (p.mat >= 0) { const Mat& mt = mat(p.mat); if (mt.ok()) { d.tex[0] = mt.base; d.tex[1] = d.tex[2] = d.tex[4] = mt.orm; d.tex[3] = mt.normal; d.tiling = glm::vec2(1.f / std::max(.05f, mt.meters * 4.f)); d.color = p.mat == M_FABRIC ? glm::vec3(.35f, .4f, .6f) : glm::vec3(.09f); d.rough = 1; d.metal = 1; } }
    f.draws.push_back(d); };
  for (const Part& p : G) put(p); if (cur == 1) for (const Part& p : hands_) put(p);
  if (flashT > 0) {   // the muzzle flash: a star of fire at the muzzle, turned at random each shot
    const glm::vec3 mz = cur == 1 ? glm::vec3(0, .004f, -.205f) : glm::vec3(0, .012f, -.735f); const float k = flashT / .055f;
    for (int i = 0; i < 2; i++) { pge::DrawItem d; d.mesh = &pge::primitive("Plane"); glm::mat4 M = gunW_ * glm::translate(glm::mat4(1), mz + glm::vec3(0, 0, -.03f * i)) * glm::rotate(glm::mat4(1), PI / 2, {1, 0, 0}) * glm::rotate(glm::mat4(1), flashRot_ + i, {0, 1, 0});
      const float s = (cur == 2 ? .22f : .12f) * (1.2f - i * .4f); d.model = glm::scale(M, glm::vec3(s, 1, s)); d.tex[0] = flashTex_; d.tex[5] = flashTex_; d.emissive = glm::vec3(9) * k; d.color = glm::vec3(0); d.unlit = true; d.additive = true; d.castShadow = false; d.blend = true; f.draws.push_back(d); }
    for (int i = 0; i < 2; i++) { pge::DrawItem d; d.mesh = &pge::primitive("Plane"); glm::mat4 M = gunW_ * glm::translate(glm::mat4(1), mz + glm::vec3(0, 0, -(cur == 2 ? .09f : .05f))) * glm::rotate(glm::mat4(1), i * PI / 2, {0, 0, 1});
      d.model = glm::scale(M, glm::vec3(cur == 2 ? .07f : .04f, 1, cur == 2 ? .2f : .11f)); d.tex[0] = flashTex_; d.tex[5] = flashTex_; d.emissive = glm::vec3(7) * k; d.color = glm::vec3(0); d.unlit = true; d.additive = true; d.castShadow = false; d.blend = true; f.draws.push_back(d); } }
}
void Weapons::lights(pge::Frame& f) const {
  if (flashT <= 0 || !have[cur]) return; pge::LightItem l; l.type = 1; l.pos = glm::vec3(gunW_ * glm::vec4(0, .01f, cur == 2 ? -.78f : -.25f, 1)); l.color = glm::vec3(1, .68f, .35f); l.intensity = (cur == 2 ? 70 : 40) * flashT / .055f; l.range = 14; l.radius = .05f; f.lights.push_back(l); }
}  // namespace tlr
