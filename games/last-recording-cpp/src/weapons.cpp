#include <map>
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
#include <glm/gtc/quaternion.hpp>
#include "mesh.h"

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

constexpr int Weapons::MAG[Weapons::N];
namespace {
// what each gun does: magazine, damage, time between shots, spread at the hip, kick back / up, the camera's kick, flash size, sound volume and pitch
struct Spec { float dmg, cool, spread, kickZ, kickRot, cam, flash, vol, pitch, slideTravel; };
const Spec SPEC[Weapons::N] = {{}, {34, .12f, .028f, 1.5f, 17, .016f, .12f, .9f, 1, .034f}, {15, .9f, .055f, 2.6f, 30, .045f, .22f, 1, 1, 0},
                               {95, .42f, .034f, 2.9f, 38, .055f, .17f, 1, .7f, .045f}, {48, .34f, .03f, 2.f, 25, .032f, .14f, .95f, .86f, 0}};
bool magFed(int w) { return w == 1 || w == 3; }
}

void Weapons::init() {
  std::map<const void*, std::pair<glm::vec3, glm::vec3>> bnd;   // each thing's box (not the hands), to put it in the middle of a picture
  const glm::vec3 glove(.03f, .03f, .032f), sleeve(.05f, .06f, .09f);
  auto part = [&](std::vector<Part>& to, glm::vec3 col, float metal, float rough, int move, const std::function<void(MB&)>& fn, glm::vec3 em = glm::vec3(0)) { MB b; fn(b); Part p;
    if (col != glove && col != sleeve) { auto it = bnd.find(&to); if (it == bnd.end()) it = bnd.insert({&to, {glm::vec3(1e9f), glm::vec3(-1e9f)}}).first; for (auto& v : b.m.v) { it->second.first = glm::min(it->second.first, v.p); it->second.second = glm::max(it->second.second, v.p); } } p.mesh = pge::upload(b.m, false, false); p.color = col; p.metal = metal; p.rough = rough; p.move = move; p.emissive = em; to.push_back(std::move(p)); };
  const glm::vec3 black(.035f, .035f, .038f), poly(.058f, .058f, .06f), steel(.16f, .16f, .17f), skin(.5f, .36f, .3f); (void)steel; (void)skin;
  // ---- the pistol (a 9 mm duty pistol, polymer frame, steel slide): bore along −z, origin at the slide's back on the bore
  const glm::vec3 slideC(.06f, .06f, .064f), brightSteel(.42f, .4f, .37f), darkSteel(.1f, .1f, .105f);
  part(pistol_, slideC, .55f, .33f, 1, [](MB& b) { b.extrudeZ({{-.0125f, -.0085f}, {.0125f, -.0085f}, {.0125f, .0145f}, {.0092f, .0212f}, {-.0092f, .0212f}, {-.0125f, .0145f}}, -.19f, 0.f);   // the slide, its top edges cut
      for (int i = 0; i < 7; i++) for (float s : {-1.f, 1.f}) b.box({s * .0128f, .0065f, -.011f - i * .0042f}, {.0013f, .021f, .0019f});   // rear serrations
      for (int i = 0; i < 5; i++) for (float s : {-1.f, 1.f}) b.box({s * .0128f, .0075f, -.15f - i * .0042f}, {.0013f, .018f, .0019f});  // front serrations
      b.box({0, .006f, .0009f}, {.019f, .021f, .0018f});                                                                                    // the back plate
      b.box({.0127f, .0125f, -.045f}, {.0016f, .004f, .016f}); });                                                                          // extractor
  part(pistol_, glm::vec3(.006f), .2f, .8f, 1, [](MB& b) { b.box({.0072f, .0168f, -.066f}, {.0118f, .0094f, .036f}); });                   // ejection port
  part(pistol_, brightSteel, .95f, .22f, 1, [](MB& b) { b.box({.0042f, .0204f, -.064f}, {.0086f, .0022f, .031f}); b.box({.0042f, .0196f, -.0465f}, {.0086f, .003f, .004f}); });   // the barrel's hood in the port
  part(pistol_, brightSteel, .9f, .25f, 0, [](MB& b) { b.cyl({0, .004f, -.192f}, .0068f, .01f, 20); b.cyl({0, -.0045f, -.1835f}, .0034f, .007f, 14); });   // the barrel's muzzle, the guide rod
  part(pistol_, glm::vec3(.002f), 0, 1, 0, [](MB& b) { b.cyl({0, .004f, -.1975f}, .0046f, .002f, 16); });                                 // its hole
  part(pistol_, darkSteel, .8f, .35f, 1, [](MB& b) { b.box({0, .0275f, -.181f}, {.0035f, .006f, .006f}); b.box({-.0052f, .0285f, -.009f}, {.0045f, .008f, .007f}); b.box({.0052f, .0285f, -.009f}, {.0045f, .008f, .007f}); b.box({0, .0255f, -.009f}, {.015f, .004f, .007f}); });
  part(pistol_, glm::vec3(.05f, .2f, .06f), 0, .5f, 1, [](MB& b) { b.cyl({0, .028f, -.1845f}, .0013f, .001f, 8); b.cyl({-.0052f, .029f, -.0127f}, .0013f, .001f, 8); b.cyl({.0052f, .029f, -.0127f}, .0013f, .001f, 8); }, glm::vec3(.25f, 1.6f, .35f));   // tritium dots
  part(pistol_, poly, .05f, .7f, 0, [](MB& b) {   // the frame and grip as one moulded piece: its side outline (finger grooves, beavertail), bevelled edges
      std::vector<glm::vec2> P = {{.004f, -.0085f}, {-.178f, -.0085f}, {-.181f, -.013f}, {-.181f, -.03f}, {-.112f, -.032f}, {-.106f, -.028f}, {-.05f, -.028f}};
      const glm::vec2 g0(-.046f, -.036f), g1(-.022f, -.128f); const float gt[] = {0, .18f, .26f, .34f, .46f, .54f, .62f, .74f, .82f, .9f, 1}; const float gi[] = {0, 0, .004f, 0, 0, .004f, 0, 0, .004f, 0, 0};
      for (int i = 0; i < 11; i++) { const glm::vec2 q = glm::mix(g0, g1, gt[i]); P.push_back({q.x + gi[i], q.y}); }
      P.insert(P.end(), {{-.02f, -.134f}, {.028f, -.134f}, {.03f, -.128f}, {.013f, -.04f}, {.015f, -.027f}, {.023f, -.02f}, {.017f, -.011f}});
      b.extrudeX(P, -.0118f, .0118f, .0018f);
      b.extrudeX({{-.048f, -.03f}, {-.05f, -.061f}, {-.072f, -.066f}, {-.098f, -.064f}, {-.104f, -.058f}, {-.11f, -.045f}, {-.11f, -.031f}, {-.105f, -.031f}, {-.105f, -.044f}, {-.099f, -.058f}, {-.072f, -.061f}, {-.055f, -.057f}, {-.053f, -.03f}}, -.0045f, .0045f, .001f);   // trigger guard
      for (int i = 0; i < 3; i++) b.box({0, -.0335f, -.13f - i * .014f}, {.021f, .003f, .005f});                                                            // the rail's slots
      for (int i = 0; i < 7; i++) for (float sd : {-1.f, 1.f}) b.box({sd * .0122f, -.048f - i * .0105f, -.012f - i * .0025f}, {.0012f, .0055f, .03f}, -.26f);   // grip texture
      for (float sd : {-1.f, 1.f}) b.box({sd * .0121f, -.019f, -.098f}, {.0008f, .006f, .05f}); });                                          // the frame's moulded line
  part(pistol_, darkSteel, .7f, .4f, 0, [](MB& b) { b.cyl({0, -.021f, -.076f}, .0019f, .0244f, 10, -1, 0); b.cyl({0, -.016f, -.038f}, .0019f, .0244f, 10, -1, 0); b.cyl({0, -.06f, -.02f}, .0017f, .0244f, 10, -1, 0); });   // the frame's pins
  part(pistol_, black, .6f, .45f, 4, [](MB& b) { b.box({0, -.0395f, -.068f}, {.006f, .021f, .0065f}, .28f); b.box({0, -.04f, -.0712f}, {.0022f, .012f, .0025f}, .28f); });   // trigger, its safety blade
  part(pistol_, poly, .3f, .5f, 2, [](MB& b) { b.extrudeX({{-.021f, -.133f}, {.029f, -.133f}, {.031f, -.141f}, {-.023f, -.141f}}, -.0142f, .0142f, .0015f); b.box({0, -.09f, .003f}, {.021f, .07f, .034f}, -.26f); });   // magazine
  part(pistol_, darkSteel, .8f, .35f, 0, [](MB& b) { b.box({-.0128f, -.008f, -.06f}, {.002f, .006f, .014f}); b.box({-.0128f, -.006f, -.03f}, {.002f, .004f, .016f}); b.box({-.0124f, -.035f, -.044f}, {.0016f, .006f, .007f}); });   // slide stop, takedown, magazine button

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
  // ---- the shotgun (pump action, 12 gauge): a steel receiver, walnut pump and stock, a shell carrier on its left side
  const glm::vec3 walnut(.085f, .042f, .02f), redShell(.42f, .03f, .025f), brass(.75f, .55f, .25f);
  part(shotgun_, glm::vec3(.05f, .05f, .054f), .55f, .34f, 0, [](MB& b) {   // the receiver (its side outline), barrel and its ventilated rib, the magazine tube and its cap
      b.extrudeX({{.07f, -.034f}, {.07f, .012f}, {.06f, .026f}, {-.115f, .026f}, {-.12f, .02f}, {-.12f, -.03f}, {-.11f, -.036f}, {.04f, -.036f}}, -.017f, .017f, .003f);
      b.cyl({0, .012f, -.42f}, .0105f, .6f, 24); b.cyl({0, .012f, -.125f}, .0125f, .02f, 24);   // barrel, its root
      for (int i = 0; i < 12; i++) b.box({0, .0255f, -.15f - i * .05f}, {.0045f, .004f, .008f}); b.box({0, .0285f, -.43f}, {.0068f, .0018f, .59f});   // rib posts, the rib
      b.cyl({0, -.016f, -.38f}, .0115f, .52f, 20); b.cyl({0, -.016f, -.648f}, .0128f, .026f, 20); b.cyl({0, -.016f, -.662f}, .0095f, .004f, 20);   // magazine tube and its cap
      b.box({0, -.002f, -.615f}, {.022f, .032f, .016f});                                                                                          // the barrel clamp
      b.extrudeX({{.03f, -.036f}, {.075f, -.036f}, {.075f, -.062f}, {.06f, -.066f}, {.035f, -.06f}, {.04f, -.042f}, {.068f, -.042f}, {.068f, -.056f}, {.044f, -.056f}, {.036f, -.044f}}, -.005f, .005f, .001f); });   // trigger guard
  part(shotgun_, glm::vec3(.06f, .06f, .065f), .6f, .55f, 0, [](MB& b) { for (float s : {-1.f, 1.f}) b.box({s * .0172f, -.004f, -.03f}, {.0008f, .024f, .13f}); });   // milled side panels
  part(shotgun_, glm::vec3(.004f), .2f, .9f, 0, [](MB& b) { b.box({.0171f, .0035f, -.02f}, {.0012f, .016f, .062f}); b.extrudeX({{-.06f, -.028f}, {.03f, -.028f}, {.03f, -.0365f}, {-.06f, -.0365f}}, -.0125f, .0125f, .0008f); });   // ejection port, loading port
  part(shotgun_, brightSteel, .95f, .22f, 1, [](MB& b) { b.box({.016f, .0035f, -.018f}, {.0016f, .012f, .05f}); });                          // the bolt in the port (rides with the pump)
  part(shotgun_, brightSteel, .9f, .3f, 0, [](MB& b) { b.cyl({0, -.033f, .062f}, .003f, .042f, 10, -1, 0); b.cyl({0, -.022f, .05f}, .0022f, .0352f, 10, -1, 0); b.cyl({0, -.022f, -.085f}, .0022f, .0352f, 10, -1, 0);   // safety, pins
      b.cyl({.012f, -.002f, -.615f}, .0028f, .004f, 10, -1, 0); });
  part(shotgun_, glm::vec3(.6f, .55f, .45f), .9f, .25f, 0, [](MB& b) { b.cyl({0, .0315f, -.715f}, .0022f, .004f, 10); });                     // bead sight
  part(shotgun_, glm::vec3(.002f), 0, 1, 0, [](MB& b) { b.cyl({0, .012f, -.7215f}, .0088f, .002f, 16); });
  part(shotgun_, walnut, 0, .42f, 0, [](MB& b) { b.extrudeX({{.07f, -.012f}, {.07f, -.036f}, {.105f, -.12f}, {.14f, -.142f}, {.175f, -.132f}, {.16f, -.085f}, {.2f, -.068f}, {.465f, -.084f}, {.47f, -.178f}, {.44f, -.19f}, {.2f, -.158f}, {.165f, -.168f}, {.125f, -.152f}, {.085f, -.07f}, {.08f, -.026f}}, -.018f, .018f, .005f);
      for (int i = 0; i < 6; i++) for (float sd : {-1.f, 1.f}) b.box({sd * .0182f, -.075f - i * .009f, .118f + i * .003f}, {.0012f, .004f, .03f}, -.35f); });   // the stock and its pistol grip, chequering
  part(shotgun_, glm::vec3(.025f), 0, .85f, 0, [](MB& b) { b.extrudeX({{.468f, -.083f}, {.49f, -.085f}, {.494f, -.18f}, {.472f, -.181f}}, -.0185f, .0185f, .003f); b.extrudeX({{.14f, -.142f}, {.176f, -.133f}, {.178f, -.139f}, {.142f, -.149f}}, -.015f, .015f, .002f); });   // recoil pad, grip cap
  part(shotgun_, brightSteel, .9f, .3f, 0, [](MB& b) { b.box({0, -.181f, .41f}, {.004f, .006f, .02f}); b.box({0, -.03f, -.6f}, {.004f, .008f, .014f}); });   // sling swivels
  part(shotgun_, walnut, 0, .4f, 1, [](MB& b) { b.extrudeZ({{-.016f, -.044f}, {.016f, -.044f}, {.022f, -.04f}, {.026f, -.03f}, {.027f, -.017f}, {.024f, -.006f}, {.016f, .002f}, {-.016f, .002f}, {-.024f, -.006f}, {-.027f, -.017f}, {-.026f, -.03f}, {-.022f, -.04f}}, -.4f, -.2f); });   // the pump
  part(shotgun_, glm::vec3(.03f, .014f, .007f), 0, .7f, 1, [](MB& b) { for (int i = 0; i < 9; i++) { const float z = -.225f - i * .019f; for (float sd : {-1.f, 1.f}) b.box({sd * .0268f, -.018f, z}, {.0016f, .022f, .006f}); b.box({0, -.0442f, z}, {.026f, .0016f, .006f}); } });   // its grooves
  part(shotgun_, black, .6f, .45f, 4, [](MB& b) { b.box({0, -.03f, .04f}, {.006f, .02f, .007f}, .2f); });
  part(shotgun_, glm::vec3(.03f), .5f, .5f, 0, [](MB& b) { b.box({-.0182f, -.004f, -.03f}, {.002f, .034f, .11f}); });                       // the shell carrier
  part(shotgun_, redShell, .1f, .45f, 0, [](MB& b) { for (int i = 0; i < 4; i++) b.tube({-.0232f, -.004f, -.068f + i * .025f}, {-.0232f, -.016f, -.068f + i * .025f}, .0105f, .0105f, 14); });
  part(shotgun_, brass, 1, .3f, 0, [](MB& b) { for (int i = 0; i < 4; i++) b.tube({-.0232f, -.019f, -.068f + i * .025f}, {-.0232f, -.025f, -.068f + i * .025f}, .0112f, .0112f, 14); });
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
  // ---- the things you carry, each on its own (the case shows them turning; they lie about the mall)
  { std::vector<Part>& I = items_[3];   // a box of 9 mm: printed card, its lid, a few rounds beside it
    part(I, glm::vec3(.42f, .3f, .14f), 0, .8f, 0, [](MB& b) { b.box({0, 0, 0}, {.1f, .05f, .068f}); });
    part(I, glm::vec3(.75f, .7f, .58f), 0, .7f, 0, [](MB& b) { b.box({0, .0005f, .0342f}, {.07f, .03f, .001f}); b.box({0, .0251f, 0}, {.06f, .001f, .03f}); });
    part(I, glm::vec3(.55f, .08f, .05f), 0, .6f, 0, [](MB& b) { b.box({0, .009f, .0345f}, {.072f, .008f, .001f}); });
    part(I, brass, 1, .28f, 0, [](MB& b) { for (int i = 0; i < 3; i++) b.cyl({.064f + i * .011f, -.02f, -.01f + i * .006f}, .0048f, .019f, 14); });
    part(I, glm::vec3(.6f, .35f, .2f), 1, .3f, 0, [](MB& b) { for (int i = 0; i < 3; i++) b.tube({.064f + i * .011f, -.02f, -.0195f + i * .006f}, {.064f + i * .011f, -.02f, -.024f + i * .006f}, .0045f, .002f, 12); }); }
  { std::vector<Part>& I = items_[4];   // shells: an open card box, red hulls standing in it, two lying in front
    part(I, glm::vec3(.5f, .05f, .04f), 0, .75f, 0, [](MB& b) { b.box({0, -.01f, 0}, {.09f, .04f, .07f}); });
    part(I, glm::vec3(.8f, .78f, .72f), 0, .7f, 0, [](MB& b) { b.box({0, -.008f, .0352f}, {.07f, .016f, .001f}); });
    part(I, redShell, .1f, .45f, 0, [](MB& b) { for (int i = 0; i < 3; i++) for (int j = 0; j < 2; j++) b.tube({-.028f + i * .028f, .0f, -.016f + j * .03f}, {-.028f + i * .028f, .03f, -.016f + j * .03f}, .0105f, .0105f, 14);
      for (int i = 0; i < 2; i++) b.tube({-.03f + i * .05f, -.02f, .06f + i * .02f}, {.02f + i * .05f, -.02f, .066f + i * .02f}, .0105f, .0105f, 14); });
    part(I, brass, 1, .3f, 0, [](MB& b) { for (int i = 0; i < 2; i++) b.tube({-.04f + i * .05f, -.02f, .0588f + i * .02f}, {-.032f + i * .05f, -.02f, .0597f + i * .02f}, .0112f, .0112f, 14); }); }
  { std::vector<Part>& I = items_[5];   // first aid: a white case, the red cross, its handle and clasps
    part(I, glm::vec3(.8f, .8f, .78f), 0, .45f, 0, [](MB& b) { b.box({0, 0, 0}, {.2f, .12f, .065f}); b.box({0, 0, 0}, {.204f, .006f, .068f}); });
    part(I, glm::vec3(.6f, .03f, .03f), 0, .5f, 0, [](MB& b) { b.box({0, 0, .033f}, {.022f, .07f, .002f}); b.box({0, 0, .033f}, {.07f, .022f, .002f}); });
    part(I, glm::vec3(.08f), .2f, .6f, 0, [](MB& b) { b.tube({-.04f, .072f, 0}, {.04f, .072f, 0}, .006f, .006f, 10); b.box({-.045f, .064f, 0}, {.008f, .012f, .01f}); b.box({.045f, .064f, 0}, {.008f, .012f, .01f}); });
    part(I, brightSteel, .9f, .3f, 0, [](MB& b) { for (float sx : {-1.f, 1.f}) b.box({sx * .07f, .03f, .033f}, {.016f, .01f, .004f}); }); }
  { std::vector<Part>& I = items_[6];   // a battery (D cell)
    part(I, glm::vec3(.05f, .25f, .1f), .3f, .4f, 0, [](MB& b) { b.cyl({0, 0, 0}, .0165f, .056f, 24, -1, 0); });
    part(I, glm::vec3(.6f, .6f, .58f), .9f, .3f, 0, [](MB& b) { b.cyl({.029f, 0, 0}, .016f, .003f, 24, -1, 0); b.cyl({.032f, 0, 0}, .005f, .004f, 14, -1, 0); b.cyl({-.029f, 0, 0}, .016f, .003f, 24, -1, 0); });
    part(I, glm::vec3(.85f, .8f, .2f), 0, .5f, 0, [](MB& b) { b.cyl({.016f, 0, 0}, .0167f, .006f, 24, -1, 0); }); }
  { std::vector<Part>& I = items_[7];   // a surveillance tape
    part(I, glm::vec3(.025f), .1f, .5f, 0, [](MB& b) { b.box({0, 0, 0}, {.188f, .104f, .025f}); });
    part(I, glm::vec3(.85f, .82f, .7f), 0, .8f, 0, [](MB& b) { b.box({0, .028f, .0127f}, {.14f, .03f, .001f}); });
    part(I, glm::vec3(.12f, .11f, .1f), .2f, .2f, 0, [](MB& b) { b.box({0, -.012f, .0127f}, {.11f, .036f, .001f}); });
    part(I, glm::vec3(.7f), .2f, .5f, 0, [](MB& b) { for (float sx : {-1.f, 1.f}) b.cyl({sx * .032f, -.012f, .0127f}, .011f, .0015f, 16); }); }
  { std::vector<Part>& I = items_[8];   // the torch: its body, the head, the lens
    part(I, glm::vec3(.12f, .12f, .13f), .6f, .35f, 0, [](MB& b) { b.cyl({0, 0, .03f}, .014f, .14f, 20); b.cyl({0, 0, -.06f}, .022f, .04f, 24, .014f); for (int i = 0; i < 8; i++) b.cyl({0, 0, .03f + i * .012f}, .0148f, .004f, 20); });
    part(I, glm::vec3(.9f, .88f, .8f), 0, .1f, 0, [](MB& b) { b.cyl({0, 0, -.0805f}, .02f, .001f, 24); }, glm::vec3(4.f, 3.7f, 3.f)); }
  items_[1] = pistol_; items_[2].clear(); for (const Part& p : shotgun_) if (p.color != glove && p.color != sleeve) items_[2].push_back(p);
  for (int k = 1; k <= 8; k++) { auto it = bnd.find(k == 1 ? (const void*)&pistol_ : k == 2 ? (const void*)&shotgun_ : (const void*)&items_[k]); if (it == bnd.end()) continue; itemC_[k] = (it->second.first + it->second.second) * .5f; itemSize_[k] = glm::length(it->second.second - it->second.first); itemHalf_[k] = (it->second.second - it->second.first) * .5f; }
  for (int k : {11, 12}) { itemC_[k] = itemC_[3]; itemHalf_[k] = itemHalf_[3]; itemSize_[k] = itemSize_[3]; }   // the .50 and .38 boxes: as the 9 mm one
  for (int k : {9, 10}) { itemC_[k] = itemC_[1]; itemHalf_[k] = itemHalf_[1]; itemSize_[k] = itemSize_[1]; }
  for (std::vector<Part>* v : {&pistol_, &shotgun_, &hands_}) for (Part& p : *v) { if (p.color == glove) p.mat = M_RUBBER; else if (p.color == sleeve) p.mat = M_FABRIC; }
  holeTex_ = makeTex(0); bloodTex_ = makeTex(1); poolTex_ = makeTex(2); flashTex_ = makeTex(3);
  reset(); }

void Weapons::reset() { cur = 1; have[0] = false; have[1] = true; have[2] = false; have[3] = true; have[4] = true; mag[1] = 15; reserve[1] = 15; mag[2] = 0; reserve[2] = 0; mag[3] = MAG[3]; reserve[3] = 14; mag[4] = MAG[4]; reserve[4] = 10; cylAng_ = cylTarget_ = 0; reloadT = 0; cool = 0; slide = 0; decals_.clear(); sparks_.clear(); shells_.clear(); aimK = 0; pendingSwitch = 0; switchT = 0; }

void Weapons::addDecal(const glm::vec3& p, const glm::vec3& n, int kind, float size) { decals_.push_back({p, n, 0, size, kind}); if (decals_.size() > 90) decals_.erase(decals_.begin()); }

void Weapons::fire(const glm::mat4& C, Mall& mall, Enemies& en, Sound& snd) {
  const glm::vec3 eye(C[3]), fwd = -glm::normalize(glm::vec3(C[2])), up = glm::normalize(glm::vec3(C[1])), rt = glm::normalize(glm::vec3(C[0]));
  const bool sg = cur == 2; const Spec& sp = SPEC[cur]; mag[cur]--; snd.play(sg ? "shotgun" : "pistol", sp.vol, nullptr, sp.pitch * rnd(.96f, 1.04f)); if (cur == 3) snd.play("shotgun", .35f, nullptr, 1.35f); noise = 1;
  const int pellets = sg ? 9 : 1; const float spread = sg ? sp.spread : glm::mix(sp.spread, .004f, aimK);
  for (int k = 0; k < pellets; k++) {
    const float a = rnd(0, 2 * PI), r = std::sqrt(rnd(0, 1)) * spread; const glm::vec3 d = glm::normalize(fwd + rt * std::cos(a) * r + up * std::sin(a) * r);
    float tw = 120; glm::vec3 n(0, 1, 0); const bool hw = mall.rayHit(eye, d, 120, tw, &n); float te = 1e9f; int idx = -1; bool head = false; const bool he = en.rayHit(eye, d, std::min(tw, 120.f), te, idx, head);
    if (std::getenv("TLR_DBGHIT")) std::fprintf(stderr, "fire eye %.2f %.2f %.2f d %.3f %.3f %.3f tw %.2f he %d te %.2f idx %d head %d\n", eye.x, eye.y, eye.z, d.x, d.y, d.z, tw, (int)he, te, idx, (int)head);
    if (he && te < tw) { const glm::vec3 p = eye + d * te; en.damage(idx, sp.dmg * (head ? 3.f : 1.f) * (sg ? std::clamp(1.4f - te / 14, .35f, 1.f) : 1.f), head, d, snd);
      for (int i = 0; i < 14; i++) sparks_.push_back({p, d * rnd(.5f, 2.5f) + glm::vec3(rnd(-1.4f, 1.4f), rnd(-.3f, 1.6f), rnd(-1.4f, 1.4f)), 0, rnd(.35f, .8f), 2});
      float tb; glm::vec3 nb; if (mall.rayHit(p, d, 3.f, tb, &nb)) addDecal(p + d * tb + nb * .004f, nb, 1, rnd(.35f, .7f));   // the wall behind gets the blood
      snd.play("flesh", .8f, &p); }
    else if (hw) { const glm::vec3 p = eye + d * tw; addDecal(p + n * .003f, n, 0, sg ? rnd(.045f, .065f) : rnd(.065f, .085f));
      const glm::vec3 refl = glm::reflect(d, n);
      for (int i = 0; i < (sg ? 4 : 9); i++) sparks_.push_back({p + n * .01f, (refl * rnd(1.5f, 5) + glm::vec3(rnd(-1.5f, 1.5f), rnd(-.5f, 2), rnd(-1.5f, 1.5f))), 0, rnd(.12f, .35f), 0});
      for (int i = 0; i < (sg ? 2 : 6); i++) sparks_.push_back({p + n * .02f, n * rnd(.3f, .9f) + glm::vec3(rnd(-.3f, .3f), rnd(0, .4f), rnd(-.3f, .3f)), 0, rnd(.7f, 1.4f), 1});
      if (k == 0) snd.play("clink", .25f, &p, rnd(.7f, 1.3f)); } }
  // the gun kicks: back into the hands, the muzzle up; the camera with it a little; the slide flies back, brass out to the right
  kickV_ += glm::vec3(rnd(-.15f, .15f), .25f, sp.kickZ) * (1 - aimK * .35f); rotV_ += glm::vec3(sp.kickRot, rnd(-3, 3), rnd(-5, 5)) * (1 - aimK * .4f);
  recoilCam += glm::vec2(sp.cam, rnd(-.006f, .006f)) * (1 - aimK * .3f);
  { const glm::vec3 mz = glm::vec3(gunW_ * glm::vec4(0, boreY_[cur], muzzleZ_[cur], 1)); for (int i = 0; i < (sg ? 7 : 4); i++) sparks_.push_back({mz, fwd * rnd(.2f, .8f) + glm::vec3(rnd(-.1f, .1f), rnd(.1f, .35f), rnd(-.1f, .1f)), 0, rnd(.9f, 1.8f), 3}); }   // smoke from the muzzle
  slide = 1; flashT = .055f; flashRot_ = rnd(0, 2 * PI); triggerT = .08f;
  if (magFed(cur)) { const glm::vec3 port = glm::vec3(gunW_ * glm::vec4(.014f, boreY_[cur] + .013f, muzzleZ_[cur] * .3f, 1)); const glm::mat3 G(gunW_);   // the brass out of the port, to the right
    shells_.push_back({port, G * glm::vec3(rnd(1.8f, 2.6f), rnd(1.6f, 2.4f), rnd(.2f, .6f)), glm::normalize(G * glm::vec3(rnd(-1, 1), 1, rnd(-1, 1))), 0, rnd(15, 30), 0, 0, false}); }
  if (sg) pumpT = .55f; if (cur == 4) cylTarget_ += 2 * PI / 5;   // the revolver: the cylinder turns to the next chamber
  cool = sp.cool; if (mag[cur] <= 0 && magFed(cur)) slide = .85f; }

void Weapons::tick(float dt, const WeaponInput& in, const glm::mat4& C, Mall& mall, Enemies& en, Sound& snd) {
  camW_ = C; noise = std::max(0.f, noise - dt * 2); recoilCam = glm::vec2(0); bloodFlash = std::max(0.f, bloodFlash - dt);
  const glm::vec3 eye(C[3]), fwd = -glm::normalize(glm::vec3(C[2]));
  // switching: 1 pistol, 2 shotgun (the gun goes down, the other comes up)
  if (in.select && in.select != cur && owns(in.select) && !reloadT && !pendingSwitch) { pendingSwitch = in.select; switchT = .3f; snd.play("magout", .3f); }
  if (pendingSwitch) { switchT -= dt; if (switchT <= 0) { if (cur != pendingSwitch) { cur = pendingSwitch; switchT = .3f; snd.play("slide", .35f); } else pendingSwitch = 0; } }
  const float switchK = pendingSwitch ? (cur != pendingSwitch ? 1 - std::max(0.f, switchT) / .3f : std::max(0.f, switchT) / .3f) : 0;
  // tucked against a wall: the gun pulls back and up (and won't fire into it)
  { float tw; const float reach = cur == 2 ? .95f : cur == 3 ? .66f : .62f; const float target = mall.rayHit(eye, fwd, reach, tw) ? glm::clamp(1 - (tw - .25f) / (reach - .25f), 0.f, 1.f) : 0.f; tuck_ += (target - tuck_) * std::min(1.f, dt * 10); }
  const bool canAim = !in.sprint && !reloadT && tuck_ < .5f && !pendingSwitch && !in.busy;
  aimK += ((in.aim && canAim ? 1.f : 0.f) - aimK) * std::min(1.f, dt * (in.aim ? 11.f : 9.f));
  lowered_ += (((in.sprint && !in.aim) || in.busy ? 1.f : 0.f) - lowered_) * std::min(1.f, dt * 7);
  // fire, reload
  cool = std::max(0.f, cool - dt); triggerT = std::max(0.f, triggerT - dt); flashT = std::max(0.f, flashT - dt);
  if (slide > 0 && !(mag[cur] <= 0 && magFed(cur))) slide = std::max(0.f, slide - dt / .07f);
  cylAng_ += (cylTarget_ - cylAng_) * std::min(1.f, dt * 30);
  if (pumpT > 0) { const float before = pumpT; pumpT = std::max(0.f, pumpT - dt); if (before > .38f && pumpT <= .38f) { snd.play("pump", .7f);
      const glm::vec3 port = glm::vec3(gunW_ * glm::vec4(.02f, 0, -.03f, 1)); const glm::mat3 G(gunW_); shells_.push_back({port, G * glm::vec3(rnd(1.4f, 2), rnd(1.2f, 1.8f), rnd(0, .4f)), glm::normalize(G * glm::vec3(rnd(-1, 1), 1, rnd(-1, 1))), 0, rnd(10, 20), 0, 0, true}); } }
  const bool ready = !reloadT && !pendingSwitch && cool <= 0 && pumpT <= 0 && tuck_ < .6f && lowered_ < .3f && !in.busy && have[cur];
  if (in.fire && ready) { if (mag[cur] > 0) fire(C, mall, en, snd); else { snd.play("dry", .6f); cool = .25f; triggerT = .06f; } }
  if (in.fire && reloadT > 0 && cur == 2 && mag[2] > 0) { reloadT = 0; }   // the shotgun: firing stops loading shells
  const bool wantReload = (in.reload || (in.fire && ready && mag[cur] <= 0 && reserve[cur] > 0)) && !reloadT && mag[cur] < MAG[cur] && reserve[cur] > 0 && !pendingSwitch && !in.busy;
  if (wantReload) { emptyReload = mag[cur] <= 0; reloadLen = cur == 1 ? (emptyReload ? 2.05f : 1.65f) : cur == 3 ? (emptyReload ? 2.25f : 1.85f) : cur == 4 ? 2.8f : .62f; reloadT = reloadLen; if (magFed(cur)) snd.play("magout", .6f); }
  if (reloadT > 0) { const float before = reloadT; reloadT = std::max(0.f, reloadT - dt); const float p0 = (reloadLen - before) / reloadLen, p1 = (reloadLen - reloadT) / reloadLen;
    if (magFed(cur)) { if (p0 < .55f && p1 >= .55f) snd.play("magin", .7f); if (emptyReload && p0 < .82f && p1 >= .82f) { snd.play("slide", .7f); slide = 1; }
      if (reloadT <= 0) { const int need = MAG[cur] - mag[cur], take = std::min(need, reserve[cur]); mag[cur] += take; reserve[cur] -= take; slide = 0; } }
    else if (cur == 4) {   // the revolver: the cylinder swings out, the empties fall, a speed loader drops five in, it swings shut
      if (p0 < .06f && p1 >= .06f) snd.play("magout", .5f, nullptr, 1.3f);
      if (p0 < .27f && p1 >= .27f) { const int spent = MAG[4] - mag[4]; const glm::mat4 Cy = gunW_ * gunA_[4] * glm::translate(glm::mat4(1), craneP_) * glm::rotate(glm::mat4(1), -swingA_, {1, 0, 0}) * glm::translate(glm::mat4(1), cylC_ - craneP_);
        for (int i = 0; i < spent; i++) { const float a = i * 2 * PI / 5; const glm::vec3 pp = glm::vec3(Cy * glm::vec4(-.04f, std::cos(a) * .0155f, std::sin(a) * .0155f, 1));
          shells_.push_back({pp, glm::vec3(rnd(-.3f, .3f), rnd(-1.2f, -.4f), rnd(-.3f, .3f)), glm::normalize(glm::vec3(rnd(-1, 1), 1, rnd(-1, 1))), 0, rnd(6, 14), 0, 0, false}); }
        snd.play("clink", .3f); }
      if (p0 < .64f && p1 >= .64f) snd.play("shellin", .7f);
      if (p0 < .84f && p1 >= .84f) snd.play("slide", .5f, nullptr, 1.4f);
      if (reloadT <= 0) { const int take = std::min(MAG[4] - mag[4], reserve[4]); mag[4] += take; reserve[4] -= take; } }
    else { if (p0 < .6f && p1 >= .6f) { snd.play("shellin", .6f); mag[2]++; reserve[2]--; }
      if (reloadT <= 0 && mag[2] < MAG[2] && reserve[2] > 0 && !in.fire) { reloadT = reloadLen; }   // the next shell
      else if (reloadT <= 0 && emptyReload) { pumpT = .45f; emptyReload = false; } } }
  // where the gun sits: at the hip low and to the right, at the sights in the middle; the springs (recoil, sway, steps)
  const bool sg = cur == 2; const float lift = gunM_[cur] && !sg ? boreY_[cur] - .004f : 0;   // a gun whose bore sits lower than the built pistol's comes up to the eye by that much
  const glm::vec3 hip = sg ? glm::vec3(.085f, -.15f, -.48f) : (arms_ ? glm::vec3(.06f, -.125f, cur == 3 ? -.41f : -.39f) : glm::vec3(.065f, -.135f, -.47f)), ads = sg ? glm::vec3(0, -.05f, -.42f) : (arms_ ? glm::vec3(0, -.05f - lift, cur == 3 ? -.39f : -.37f) : glm::vec3(0, -.055f, -.46f));
  glm::vec3 tp = glm::mix(hip, ads, aimK), tr = glm::mix(sg ? glm::vec3(.0f, .02f, -.02f) : glm::vec3(.02f, .05f, -.03f), glm::vec3(.004f, 0, 0), aimK);   // at the sights the barrel tips up a hair: it meets the middle of the picture ~12 m out
  tp += glm::vec3(.03f, -.09f, .06f) * lowered_; tr += glm::vec3(-.55f, .55f, .25f) * lowered_;
  tp += glm::vec3(-.01f, .03f, .14f) * tuck_; tr += glm::vec3(.7f, -.35f, .1f) * tuck_;
  tp += glm::vec3(0, -.22f, .05f) * switchK; tr += glm::vec3(-.9f, 0, 0) * switchK;
  if (reloadT > 0) { const float p = 1 - reloadT / reloadLen, k = std::sin(std::min(1.f, p * 1.15f) * PI); if (magFed(cur)) { tr += glm::vec3(.25f, -.25f, .55f) * k; tp += glm::vec3(-.03f, .01f, .02f) * k; } else if (cur == 4) { const float q = std::sin(std::clamp(p * 1.12f, 0.f, 1.f) * PI); tr += glm::vec3(.62f, -.15f, .75f) * q; tp += glm::vec3(-.05f, .03f, .05f) * q; } else { tr += glm::vec3(.1f, -.2f, -.45f) * std::min(1.f, p * 6) ; tp += glm::vec3(-.02f, -.02f, 0); } }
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
  const std::vector<Part>& G = cur == 2 ? shotgun_ : pistol_;
  const float sl = magFed(cur) ? slide * SPEC[cur].slideTravel : 0, pump = pumpOffset(), magOff = magOffset();
  auto put = [&](const Part& p) { pge::DrawItem d; d.mesh = &p.mesh; glm::mat4 M = gunW_;
    if (p.move == 1) M = M * glm::translate(glm::mat4(1), glm::vec3(0, 0, cur == 2 ? pump : sl)); else if (p.move == 2) M = M * glm::translate(glm::mat4(1), glm::vec3(0, magOff, magOff * -.28f)); else if (p.move == 4 && triggerT > 0) M = M * glm::translate(glm::mat4(1), glm::vec3(0, 0, .004f));
    d.model = M; d.color = p.color; d.metal = p.metal; d.rough = p.rough; d.emissive = p.emissive; d.castShadow = false;
    if (p.mat >= 0) { const Mat& mt = mat(p.mat); if (mt.ok()) { d.tex[0] = mt.base; d.tex[1] = d.tex[2] = d.tex[4] = mt.orm; d.tex[3] = mt.normal; d.tiling = glm::vec2(1.f / std::max(.05f, mt.meters * 4.f)); d.color = p.mat == M_FABRIC ? glm::vec3(.35f, .4f, .6f) : glm::vec3(.09f); d.rough = 1; d.metal = 1; } }
    f.draws.push_back(d); };
  if (gunM_[cur]) { putModel(f, cur, gunW_, true, false);   // the real gun, its parts moving (slide, magazine, trigger, hammer, pump, cylinder)
    if (cur == 4 && reloadT > 0) { const float p = 1 - reloadT / reloadLen; if (p > .55f && p < .7f) {   // the speed loader: five rounds held together, going into the open cylinder
        const float k = std::clamp((p - .55f) / .09f, 0.f, 1.f); const glm::mat4 Cy = gunW_ * gunA_[4] * glm::translate(glm::mat4(1), craneP_) * glm::rotate(glm::mat4(1), -swingA_, {1, 0, 0}) * glm::translate(glm::mat4(1), cylC_ - craneP_);
        for (int i = 0; i < 5; i++) { const float a = i * 2 * PI / 5 + cylAng_; pge::DrawItem d; d.mesh = &pge::primitive("Cylinder"); d.model = Cy * glm::translate(glm::mat4(1), glm::vec3(-.06f + .03f * k, std::cos(a) * .0155f, std::sin(a) * .0155f)) * glm::rotate(glm::mat4(1), PI / 2, {0, 0, 1}) * glm::scale(glm::mat4(1), glm::vec3(.011f, .032f, .011f));
          d.color = glm::vec3(.85f, .62f, .28f); d.metal = 1; d.rough = .3f; d.castShadow = false; f.draws.push_back(d); }
        pge::DrawItem h; h.mesh = &pge::primitive("Cylinder"); h.model = Cy * glm::translate(glm::mat4(1), glm::vec3(-.082f + .03f * k, 0, 0)) * glm::rotate(glm::mat4(1), PI / 2, {0, 0, 1}) * glm::scale(glm::mat4(1), glm::vec3(.036f, .01f, .036f)); h.color = glm::vec3(.03f); h.metal = .2f; h.rough = .6f; h.castShadow = false; f.draws.push_back(h); } }
    if (arms_) drawArms(f); else { for (const Part& p : G) if (p.mat == M_RUBBER || p.mat == M_FABRIC) put(p); if (cur != 2) for (const Part& p : hands_) put(p); } }
  else { for (const Part& p : G) put(p); if (cur != 2) for (const Part& p : hands_) put(p); }
  if (flashT > 0) {   // the muzzle flash: a star of fire at the muzzle, turned at random each shot
    const glm::vec3 mz(0, boreY_[cur], muzzleZ_[cur] + .004f); const float k = flashT / .055f;
    for (int i = 0; i < 2; i++) { pge::DrawItem d; d.mesh = &pge::primitive("Plane"); glm::mat4 M = gunW_ * glm::translate(glm::mat4(1), mz + glm::vec3(0, 0, -.03f * i)) * glm::rotate(glm::mat4(1), PI / 2, {1, 0, 0}) * glm::rotate(glm::mat4(1), flashRot_ + i, {0, 1, 0});
      const float s = SPEC[cur].flash * (1.2f - i * .4f); d.model = glm::scale(M, glm::vec3(s, 1, s)); d.tex[0] = flashTex_; d.tex[5] = flashTex_; d.emissive = glm::vec3(9) * k; d.color = glm::vec3(0); d.unlit = true; d.additive = true; d.castShadow = false; d.blend = true; f.draws.push_back(d); }
    for (int i = 0; i < 2; i++) { pge::DrawItem d; d.mesh = &pge::primitive("Plane"); glm::mat4 M = gunW_ * glm::translate(glm::mat4(1), mz + glm::vec3(0, 0, -(cur == 2 ? .09f : .05f))) * glm::rotate(glm::mat4(1), i * PI / 2, {0, 0, 1});
      d.model = glm::scale(M, glm::vec3(cur == 2 ? .07f : .04f, 1, cur == 2 ? .2f : .11f)); d.tex[0] = flashTex_; d.tex[5] = flashTex_; d.emissive = glm::vec3(7) * k; d.color = glm::vec3(0); d.unlit = true; d.additive = true; d.castShadow = false; d.blend = true; f.draws.push_back(d); } }
}
float Weapons::pumpOffset() const { if (cur != 2 || pumpT <= 0) return 0; const float p = 1 - pumpT / .55f; return std::sin(std::min(1.f, p * 1.2f) * PI) * .085f; }
float Weapons::magOffset() const { if (!magFed(cur) || reloadT <= 0) return 0; const float p = 1 - reloadT / reloadLen; return p < .2f ? p / .2f * -.25f : p < .35f ? -.25f : p < .55f ? -.25f + (p - .35f) / .2f * .25f : 0; }
float Weapons::swingK() const { if (cur != 4 || reloadT <= 0) return 0; const float p = 1 - reloadT / reloadLen; const auto ss = [](float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); };
  return p < .13f ? ss(p / .13f) : p < .78f ? 1.f : 1 - ss((p - .78f) / .08f); }
void Weapons::loadModels(const std::string& dir) {
  // the guns (glTF): each turned so its bore runs along −z, scaled to its real size, and moved so the top of its grip's back sits where the
  // built pistol's does (the hands are made for that grip); its bore height and muzzle then follow from the model
  struct Def { const char* file; float rotY, scale; glm::vec3 gripTop; float bore; };
  const Def D[N] = {{}, {"/Weapons/Beretta92.glb", 0, 1, {0, -.02f, .10f}, -.0026f}, {"/Weapons/Mossberg500.glb", 0, 1, {}, 0},
                    {"/Weapons/DesertEagle.glb", PI, .00058f, {0, -.02f, .124f}, 0}, {"/Weapons/Bodyguard38.glb", PI / 2, .78f, {-.002f, .0429f, .0156f}, .0733f}};
  const glm::vec3 refGrip(0, -.026f, -.018f);
  for (int w = 1; w < N; w++) { pge::ModelRef m = pge::model(dir + D[w].file); if (!m || !m->ok()) { std::fprintf(stderr, "weapons: no model %s\n", D[w].file); continue; }
    gunM_[w] = m; const glm::mat4 RS = glm::rotate(glm::mat4(1), D[w].rotY, {0, 1, 0}) * glm::scale(glm::mat4(1), glm::vec3(D[w].scale));
    if (w == 2) { gunA_[w] = glm::translate(glm::mat4(1), glm::vec3(0, .012f - .101f, .013f)); boreY_[w] = .012f; }
    else { const glm::vec3 T = refGrip - D[w].gripTop; gunA_[w] = glm::translate(glm::mat4(1), T) * RS; boreY_[w] = D[w].bore + T.y; }
    // each part's job, from its node's name (or its parents', or its material's)
    roles_[w].assign(m->prims.size(), 0);
    for (int i = 0; i < (int)m->prims.size(); i++) { std::string names; for (int n = m->prims[i].node; n >= 0; n = m->nodes[n].parent) names += "|" + m->nodes[n].name + "|";
      const int mi = m->prims[i].material; const std::string mat = mi >= 0 && mi < (int)m->mats.size() ? m->mats[mi].name : "";
      auto has = [&](const char* k) { return names.find(k) != std::string::npos; }; int r = 0;
      if (w == 1) r = has("|charge|") ? 1 : has("|magazine|") ? 2 : has("Parts Trigger_") ? 4 : 0;
      else if (w == 2) r = mat == "Forend" ? 5 : 0;
      else if (w == 3) r = (has("|Slide|") || has("|Bolt|") || has("|Ironsights_Back|") || has("|Safety|") || has("|Safety_Screw|")) ? 1 : (has("|Magazine|") || has("|Bullets|")) ? 2 : has("|Trigger|") ? 4 : 0;
      else r = (has("|REV_Cylinder|") || has("|LOW_CHamberLock|")) ? 6 : has("|LOW_CHamberRotate|") ? 7 : has("|Hammer|") ? 3 : has("|REV_Trigger|") ? 4 : 0;
      roles_[w][i] = r; }
    glm::vec3 mn(1e9f), mx(-1e9f); for (auto& v : m->shape.v) { const glm::vec3 p = glm::vec3(gunA_[w] * glm::vec4(v.p, 1)); mn = glm::min(mn, p); mx = glm::max(mx, p); }
    if (mn.x < mx.x) { const int k = itemOf(w); itemC_[k] = (mn + mx) * .5f; itemSize_[k] = glm::length(mx - mn); itemHalf_[k] = (mx - mn) * .5f; muzzleZ_[w] = mn.z; } }
  // the revolver's cylinder: its axis, the crane's hinge (it swings out to the left), the hammer's pin
  cylC_ = glm::vec3(.098f, .0784f, -.0025f); craneP_ = glm::vec3(.098f, .0415f, -.002f); swingA_ = 1.3833f; hamP_ = glm::vec3(.052f, .074f, 0);
  arms_ = std::getenv("TLR_NOARMS") ? nullptr : pge::model(dir + "/Weapons/Arms.glb"); if (arms_ && !arms_->ok()) arms_ = nullptr;
  if (arms_) { auto find = [&](const std::string& n) { for (int i = 0; i < (int)arms_->nodes.size(); i++) if (arms_->nodes[i].name == n) return i; return -1; };
    static const char* FN[5] = {"Thumb", "Index", "Middle", "Ring", "Pinky"};
    for (int s2 = 0; s2 < 2; s2++) { const std::string sd = s2 == 0 ? ".R" : ".L"; U_[s2] = find("UpperArm" + sd); L_[s2] = find("LowerArm" + sd); H_[s2] = find("Wrist" + sd);
      for (int f2 = 0; f2 < 5; f2++) for (int j = 0; j < 3; j++) F_[s2][f2][j] = find(std::string(FN[f2]) + std::to_string(j + 1) + sd); }
    if (U_[0] < 0 || L_[0] < 0 || H_[0] < 0 || U_[1] < 0 || H_[1] < 0) arms_ = nullptr; } }
// ---- the arms: shoulders under the camera, each wrist where the gun wants it (gun space), the elbow down and out
void Weapons::drawArms(pge::Frame& f) const {
  const pge::Model& m = *arms_; f.keep.push_back(arms_);
  const bool sg = cur == 2; const float PIh = PI / 2;
  // the hand on the gun: wrist place, finger direction, palm direction (gun space), how much each finger curls
  struct Hand { glm::vec3 w, fd, pd; float curl[5]; };
  const float pump = pumpOffset();
  const float rp = reloadT > 0 ? 1 - reloadT / reloadLen : -1;
  Hand R, Lh;
  if (!sg) { R = {{.016f, -.098f, .04f}, {-.06f, .22f, -1}, {-1, .05f, .1f}, {.55f, triggerT > 0 ? 1.05f : .7f, 1.45f, 1.5f, 1.55f}};
             Lh = {{-.036f, -.128f, .024f}, {.34f, .2f, -1}, {1, .45f, .15f}, {.4f, 1.3f, 1.4f, 1.45f, 1.5f}};
    if (rp >= 0 && magFed(cur)) {   // the left hand goes to the belt for a magazine, pushes it in, (empty) racks the slide
      const glm::vec3 belt(-.12f, -.32f, .14f), magIn(0, -.17f, -.03f), slideB(-.005f, .025f, .02f);
      const float a = rp < .22f ? rp / .22f : rp < .38f ? 1 : rp < .55f ? 1 - (rp - .38f) / .17f : 0;   // away to the belt and back with the new magazine
      glm::vec3 w = glm::mix(Lh.w, belt, std::sin(a * PIh)); if (rp > .38f && rp < .6f) w = glm::mix(w, magIn + glm::vec3(-.02f, -.02f, .04f), std::sin(std::clamp((rp - .38f) / .1f, 0.f, 1.f) * PI) * .6f);
      if (emptyReload && rp > .62f && rp < .9f) { const float k = std::sin((rp - .62f) / .28f * PI); w = glm::mix(w, slideB + glm::vec3(-.03f, .02f, .05f), k); Lh.pd = glm::mix(Lh.pd, glm::vec3(1, -.6f, 0), k); }
      Lh.w = w; }
    else if (rp >= 0 && cur == 4) {   // the revolver: the left thumb pushes the cylinder out and the rod, the hand fetches the speed loader, then shuts it
      const glm::vec3 cyl(-.06f, boreY_[4] - .07f, -.035f), belt(-.12f, -.32f, .14f); const auto ss = [](float x) { x = std::clamp(x, 0.f, 1.f); return x * x * (3 - 2 * x); };
      glm::vec3 w = glm::mix(Lh.w, cyl, ss(rp / .12f)); if (rp > .2f && rp < .34f) w += glm::vec3(0, 0, -.02f) * std::sin((rp - .2f) / .14f * PI);
      if (rp > .36f) w = glm::mix(cyl, belt, std::sin(std::clamp((rp - .36f) / .2f, 0.f, 1.f) * PI));
      if (rp > .78f) w = glm::mix(cyl, Lh.w, ss((rp - .8f) / .14f)); Lh.w = w; Lh.pd = glm::mix(Lh.pd, glm::vec3(1, .2f, -.3f), std::sin(std::min(1.f, rp * 1.1f) * PI)); } }
  else { R = {{.018f, -.06f, .2f}, {-.03f, -.35f, -1}, {-1, .1f, 0}, {.5f, triggerT > 0 ? .95f : .6f, 1.45f, 1.5f, 1.55f}};
         Lh = {{-.045f, -.062f, -.25f + pump}, {.45f, .35f, -1}, {.55f, 1, .1f}, {.5f, 1.2f, 1.3f, 1.35f, 1.4f}};
    if (rp >= 0) { const float k = std::sin(std::min(1.f, rp / .6f) * PI); Lh.w = glm::mix(Lh.w, glm::vec3(-.02f, -.08f, -.02f), k); Lh.pd = glm::mix(Lh.pd, glm::vec3(.2f, 1, 0), k); Lh.fd = glm::mix(Lh.fd, glm::vec3(.6f, .5f, -1), k); } }
  // where the shoulders are (camera space): the left comes forward for the shotgun's pump
  const glm::mat4 root = camW_ * glm::translate(glm::mat4(1), sg ? glm::vec3(.03f, -.24f, -.02f) : glm::vec3(0, -.25f, .02f)) * glm::rotate(glm::mat4(1), PI, {0, 1, 0}) * glm::scale(glm::mat4(1), glm::vec3(sg ? 1.04f : .97f));
  const glm::mat4 toModel = glm::inverse(root) * gunW_;
  std::vector<glm::mat4> loc(m.nodes.size()), mw(m.nodes.size());
  for (size_t i = 0; i < m.nodes.size(); i++) { const pge::ModelNode& n = m.nodes[i]; loc[i] = glm::translate(glm::mat4(1), n.t) * glm::mat4_cast(n.r) * glm::scale(glm::mat4(1), n.s); }
  auto worldOf = [&](int i) { glm::mat4 W(1); std::vector<int> ch; for (int k = i; k >= 0; k = m.nodes[k].parent) ch.push_back(k); for (int k = (int)ch.size() - 1; k >= 0; k--) W = W * loc[ch[k]]; return W; };
  auto setWorldRot = [&](int i, const glm::mat3& Rw) { const glm::mat4 P = m.nodes[i].parent >= 0 ? worldOf(m.nodes[i].parent) : glm::mat4(1); const glm::mat3 Pr = glm::mat3(P);
    glm::mat3 Pn(glm::normalize(Pr[0]), glm::normalize(Pr[1]), glm::normalize(Pr[2])); const glm::mat3 lr = glm::transpose(Pn) * Rw;
    loc[i] = glm::translate(glm::mat4(1), m.nodes[i].t) * glm::mat4(lr) * glm::scale(glm::mat4(1), m.nodes[i].s); };
  auto basis = [](glm::vec3 x, glm::vec3 yHint) { x = glm::normalize(x); glm::vec3 y = yHint - x * glm::dot(yHint, x); if (glm::length(y) < 1e-5f) y = std::fabs(x.y) < .9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0); y = glm::normalize(y - x * glm::dot(y, x)); return glm::mat3(x, y, glm::cross(x, y)); };
  for (int s = 0; s < 2; s++) { const Hand& h = s == 0 ? R : Lh; if (U_[s] < 0 || L_[s] < 0 || H_[s] < 0) continue;
    const glm::vec3 T = glm::vec3(toModel * glm::vec4(h.w, 1)); const glm::mat3 G3 = glm::mat3(toModel);
    const glm::vec3 fd = glm::normalize(G3 * glm::normalize(h.fd)), pd = glm::normalize(G3 * glm::normalize(h.pd));
    const glm::vec3 S = glm::vec3(worldOf(U_[s])[3]); const float a = glm::length(m.nodes[L_[s]].t), b = glm::length(m.nodes[H_[s]].t);
    // the elbow: down and out (model space: the arms face +z, the right arm is −x)
    const glm::vec3 pole = glm::normalize(glm::vec3(s == 0 ? -.6f : .6f, -1, -.2f)); glm::vec3 dv = T - S; float d = glm::length(dv); const glm::vec3 dir = dv / std::max(d, 1e-4f);
    d = std::clamp(d, std::fabs(a - b) + .01f, a + b - .002f); const float ca = std::clamp((a * a + d * d - b * b) / (2 * a * d), -1.f, 1.f), sa = std::sqrt(1 - ca * ca);
    glm::vec3 perp = pole - dir * glm::dot(pole, dir); perp = glm::length(perp) > 1e-4f ? glm::normalize(perp) : glm::vec3(0, -1, 0);
    const glm::vec3 E = S + dir * (a * ca) + perp * (a * sa), Tr = S + dir * d;
    const glm::mat3 Ru = basis(E - S, -(Tr - E)); setWorldRot(U_[s], Ru);
    const glm::vec3 hy = glm::cross(fd, glm::cross(pd, fd)); const glm::mat3 Rh = basis(fd, pd);
    const glm::mat3 Rl = basis(Tr - E, glm::normalize(Ru[1] * .5f + Rh[1] * .5f)); setWorldRot(L_[s], Rl); (void)hy;
    setWorldRot(H_[s], Rh);
    for (int fi = 0; fi < 5; fi++) for (int j = 0; j < 3; j++) { const int n = F_[s][fi][j]; if (n < 0) continue; const float c = h.curl[fi] * (j == 0 ? (fi == 0 ? .3f : .75f) : j == 1 ? 1.f : .7f);
      loc[n] = glm::translate(glm::mat4(1), m.nodes[n].t) * glm::mat4_cast(m.nodes[n].r * glm::angleAxis(c, glm::vec3(0, 0, 1))) * glm::scale(glm::mat4(1), m.nodes[n].s); } }
  for (size_t i = 0; i < m.nodes.size(); i++) mw[i] = m.nodes[i].parent >= 0 ? mw[m.nodes[i].parent] * loc[i] : loc[i];   // parents come first in the file
  auto pose = std::make_shared<std::vector<glm::mat4>>(); f.bones.push_back(pose);
  for (const pge::ModelPrim& pr : m.prims) { if (pr.node < 0) continue; pge::DrawItem d; d.mesh = &pr.gpu; d.castShadow = false; d.linear = true;
    if (pr.skin >= 0 && pr.skin < (int)m.skins.size()) { const pge::ModelSkin& sk = m.skins[pr.skin]; const size_t at = pose->size(); for (size_t k = 0; k < sk.joints.size(); k++) pose->push_back(mw[sk.joints[k]] * sk.inverseBind[k]);
      d.model = root; d.bones = pose->data() + at; d.boneCount = (int)sk.joints.size(); } else d.model = root * mw[pr.node];
    if (pr.material >= 0 && pr.material < (int)m.mats.size()) { const pge::ModelMaterial& mm = m.mats[pr.material]; auto tid = [](const pge::Texture* t) { return t && t->ok ? t->id : 0u; };
      d.color = glm::vec3(mm.base) * .6f; d.metal = mm.metal; d.rough = mm.rough; d.normalScale = mm.normalScale; d.tex[0] = tid(mm.baseTex); d.tex[1] = d.tex[2] = tid(mm.mrTex); d.tex[3] = tid(mm.normalTex); d.tex[4] = tid(mm.occTex); }
    f.draws.push_back(d); }
}
void Weapons::putModel(pge::Frame& f, int w, const glm::mat4& W, bool anim, bool shadows) const {
  const pge::Model& m = *gunM_[w]; f.keep.push_back(gunM_[w]); pge::ModelPose mp; pge::poseModel(m, nullptr, mp);
  const bool live = anim && w == cur; const float sl = live && magFed(w) ? slide * SPEC[w].slideTravel : 0, mo = live ? magOffset() : 0, pu = live ? pumpOffset() : 0, sw = live ? swingK() * swingA_ : 0;
  const float trig = live && triggerT > 0 ? .004f : 0, ham = live && w == 4 && triggerT > 0 ? std::sin((1 - triggerT / .08f) * PI) * .45f : 0, spin = w == 4 ? cylAng_ : 0;
  const glm::mat4 swing = glm::translate(glm::mat4(1), craneP_) * glm::rotate(glm::mat4(1), -sw, {1, 0, 0}) * glm::translate(glm::mat4(1), -craneP_);
  for (int i = 0; i < (int)m.prims.size(); i++) { const pge::ModelPrim& pr = m.prims[i]; if (pr.node < 0) continue; pge::DrawItem d; d.mesh = &pr.gpu;
    const int r = i < (int)roles_[w].size() ? roles_[w][i] : 0; glm::mat4 G(1), L(1);   // G: in the gun's space (slides, magazines) · L: in the model's (the cylinder, the hammer)
    if (r == 1) G = glm::translate(glm::mat4(1), glm::vec3(0, 0, sl)); else if (r == 2) G = glm::translate(glm::mat4(1), glm::vec3(0, mo, mo * -.28f));
    else if (r == 4) G = glm::translate(glm::mat4(1), glm::vec3(0, 0, trig)); else if (r == 5) G = glm::translate(glm::mat4(1), glm::vec3(0, 0, pu));
    else if (r == 6) L = swing * glm::translate(glm::mat4(1), cylC_) * glm::rotate(glm::mat4(1), spin, {1, 0, 0}) * glm::translate(glm::mat4(1), -cylC_);
    else if (r == 7) L = swing; else if (r == 3 && ham != 0) L = glm::translate(glm::mat4(1), hamP_) * glm::rotate(glm::mat4(1), ham, {0, 0, 1}) * glm::translate(glm::mat4(1), -hamP_);
    d.model = W * G * gunA_[w] * L * mp.world[pr.node];
    if (pr.material >= 0 && pr.material < (int)m.mats.size()) { const pge::ModelMaterial& mm = m.mats[pr.material]; auto tid = [](const pge::Texture* t) { return t && t->ok ? t->id : 0u; };
      d.color = glm::vec3(mm.base); d.metal = mm.metal; d.rough = mm.rough; d.emissive = mm.emissive; d.normalScale = mm.normalScale; d.aoStrength = mm.occlusion;
      d.tex[0] = tid(mm.baseTex); d.tex[1] = d.tex[2] = tid(mm.mrTex); d.tex[3] = tid(mm.normalTex); d.tex[4] = tid(mm.occTex); d.tex[5] = tid(mm.emissiveTex); }
    d.linear = true; d.castShadow = shadows; f.draws.push_back(d); } }
void Weapons::drawItem(pge::Frame& f, int kind, const glm::mat4& M) const {
  if (kind < 1 || kind > 12) return; const glm::mat4 At = M * glm::translate(glm::mat4(1), -itemC_[kind]);
  const int gun = kind == 1 ? 1 : kind == 2 ? 2 : kind == 9 ? 3 : kind == 10 ? 4 : 0; if (gun && gunM_[gun]) { putModel(f, gun, At, false, true); return; }
  if (kind >= 9) { if (kind >= 11) { drawItem(f, 3, M); return; } drawItem(f, 1, M); return; }
  for (const Part& p : items_[kind]) { pge::DrawItem d; d.mesh = &p.mesh; d.model = At; d.color = p.color; d.metal = p.metal; d.rough = p.rough; d.emissive = p.emissive; f.draws.push_back(d); } }
void Weapons::lights(pge::Frame& f) const {
  if (flashT <= 0 || !have[cur]) return; pge::LightItem l; l.type = 1; l.pos = glm::vec3(gunW_ * glm::vec4(0, boreY_[cur] + .01f, muzzleZ_[cur] - .04f, 1)); l.color = glm::vec3(1, .68f, .35f); l.intensity = (cur == 2 ? 70 : cur == 3 ? 60 : 40) * flashT / .055f; l.range = 14; l.radius = .05f; f.lights.push_back(l); }
}  // namespace tlr
