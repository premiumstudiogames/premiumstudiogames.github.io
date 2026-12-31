// BLOCK I (C++): the blocks with their own model, built like the original's (game.js: tableBaked, furnaceBaked, ovenBaked,
// chestParts): boxes, cylinders and a dome in metres around the block's bottom centre, turned by its facing (r x 90°).
#include "models.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "mats_data.h"

namespace blocki {

namespace {
int g_part = 0; float g_ang = 0, g_pose = 0, g_unit = 0;   /* g_pose: a model's pose (see buildModelAtPose); g_unit: the block's width in metres */   // 0 the whole model · 1 without its turning part · 2 only its turning part (turned by g_ang): wind turbines, water wheels, propellers
bool drawFixed() { return g_part != 2; } bool drawRotor() { return g_part != 1; }
struct Mat { int tile = 65535; float ru = 1, rv = 1; glm::vec3 col{1}; int glow = 0; };
Mat tileMat(int m, float rx = 1, float ry = 1, int face = 1) { Mat t; const MatInfo& M = MATS[m]; t.tile = (M.has & 2) ? (face == 0 ? M.t0 : face == 2 ? M.t2 : M.t1) : M.ic; t.ru = rx; t.rv = ry; return t; }
Mat PHM(uint32_t c) { Mat t; t.col = glm::vec3(((c >> 16) & 255) / 255.f, ((c >> 8) & 255) / 255.f, (c & 255) / 255.f); return t; }
Mat BASIC(uint32_t c) { Mat t = PHM(c); t.glow = 12; return t; }

struct B {
  CpuPart& out; glm::mat4 M;
  void vert(glm::vec3 p, glm::vec3 n, float u, float v, const Mat& m) {
    const glm::vec3 w = glm::vec3(M * glm::vec4(p, 1)), wn = glm::normalize(glm::vec3(M * glm::vec4(n, 0)));
    VVert q{}; q.x = w.x; q.y = w.y; q.z = w.z; q.u = u; q.v = v;
    const glm::vec3 c = m.tile == 65535 ? m.col * 0.5f : glm::vec3(0.5f); q.r = (uint8_t)std::lround(glm::clamp(c.r, 0.f, 1.f) * 255); q.g = (uint8_t)std::lround(glm::clamp(c.g, 0.f, 1.f) * 255); q.b = (uint8_t)std::lround(glm::clamp(c.b, 0.f, 1.f) * 255);
    q.ao = 255; q.nx = (int8_t)std::lround(wn.x * 127); q.ny = (int8_t)std::lround(wn.y * 127); q.nz = (int8_t)std::lround(wn.z * 127); q.tile = (uint16_t)m.tile; q.flags = (uint8_t)m.glow;
    out.v.push_back(q); out.mn = glm::min(out.mn, w); out.mx = glm::max(out.mx, w);
  }
  void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 n, const Mat& m, float ru, float rv) {
    const uint32_t i0 = (uint32_t)out.v.size(); vert(a, n, 0, 0, m); vert(b, n, ru, 0, m); vert(c, n, ru, rv, m); vert(d, n, 0, rv, m);
    for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) out.i.push_back(i0 + k);
  }
  glm::mat4 at(float x, float y, float z, float rx, float ry, float rz) const {   // three.js: position, then rotation in X, Y, Z order
    glm::mat4 T = glm::translate(glm::mat4(1), glm::vec3(x, y, z));
    return T * glm::rotate(glm::mat4(1), rx, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), ry, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), rz, glm::vec3(0, 0, 1)); }
  void bx(float w, float h, float d, const Mat& m, float x, float y, float z, float rx = 0, float ry = 0, float rz = 0) {
    const glm::mat4 keep = M; M = M * at(x, y, z, rx, ry, rz); const float a = w / 2, b = h / 2, c = d / 2; const float ru = m.ru, rv = m.rv;
    quad({a, -b, c}, {a, -b, -c}, {a, b, -c}, {a, b, c}, {1, 0, 0}, m, ru, rv);
    quad({-a, -b, -c}, {-a, -b, c}, {-a, b, c}, {-a, b, -c}, {-1, 0, 0}, m, ru, rv);
    quad({-a, b, c}, {a, b, c}, {a, b, -c}, {-a, b, -c}, {0, 1, 0}, m, ru, rv);
    quad({-a, -b, -c}, {a, -b, -c}, {a, -b, c}, {-a, -b, c}, {0, -1, 0}, m, ru, rv);
    quad({-a, -b, c}, {a, -b, c}, {a, b, c}, {-a, b, c}, {0, 0, 1}, m, ru, rv);
    quad({a, -b, -c}, {-a, -b, -c}, {-a, b, -c}, {a, b, -c}, {0, 0, -1}, m, ru, rv);
    M = keep;
  }
  // a cylinder along y (three.js CylinderGeometry), optionally only part of the way round
  void cy(float r, float h, const Mat& m, float x, float y, float z, float rx = 0, float ry = 0, float rz = 0, int s = 20, float t0 = 0, float tl = 6.2831853f) {
    const glm::mat4 keep = M; M = M * at(x, y, z, rx, ry, rz); const float hh = h / 2;
    for (int i = 0; i < s; i++) { const float a0 = t0 + tl * i / s, a1 = t0 + tl * (i + 1) / s; const glm::vec3 p0(std::sin(a0) * r, 0, std::cos(a0) * r), p1(std::sin(a1) * r, 0, std::cos(a1) * r);
      const glm::vec3 n = glm::normalize(glm::vec3(std::sin((a0 + a1) / 2), 0, std::cos((a0 + a1) / 2)));
      quad(p0 + glm::vec3(0, -hh, 0), p1 + glm::vec3(0, -hh, 0), p1 + glm::vec3(0, hh, 0), p0 + glm::vec3(0, hh, 0), n, m, m.ru / s, m.rv);
      const uint32_t i0 = (uint32_t)out.v.size(); vert({0, hh, 0}, {0, 1, 0}, .5f, .5f, m); vert(p1 + glm::vec3(0, hh, 0), {0, 1, 0}, .5f + std::sin(a1) * .5f, .5f + std::cos(a1) * .5f, m); vert(p0 + glm::vec3(0, hh, 0), {0, 1, 0}, .5f + std::sin(a0) * .5f, .5f + std::cos(a0) * .5f, m);
      for (uint32_t k : {0u, 1u, 2u}) out.i.push_back(i0 + k);
      const uint32_t i1 = (uint32_t)out.v.size(); vert({0, -hh, 0}, {0, -1, 0}, .5f, .5f, m); vert(p0 + glm::vec3(0, -hh, 0), {0, -1, 0}, .5f, .5f, m); vert(p1 + glm::vec3(0, -hh, 0), {0, -1, 0}, .5f, .5f, m);
      for (uint32_t k : {0u, 1u, 2u}) out.i.push_back(i1 + k); }
    M = keep;
  }
  // the top half of a sphere (the oven's dome), scaled
  void dome(float r, const Mat& m, glm::vec3 pos, glm::vec3 sc, int ws = 14, int hs = 8) {
    const glm::mat4 keep = M; M = M * glm::translate(glm::mat4(1), pos) * glm::scale(glm::mat4(1), sc);
    for (int j = 0; j < hs; j++) for (int i = 0; i < ws; i++) {
      auto P = [&](int ii, int jj) { const float ph = 6.2831853f * ii / ws, th = 1.5707963f * jj / hs; return glm::vec3(-std::cos(ph) * std::sin(th) * r, std::cos(th) * r, std::sin(ph) * std::sin(th) * r); };
      const glm::vec3 a = P(i, j), b = P(i + 1, j), c = P(i + 1, j + 1), d = P(i, j + 1); const glm::vec3 n = glm::normalize(a + b + c + d);
      quad(d, c, b, a, n, m, 1, 1); }
    M = keep;
  }
};

void table(B& g) {
  const Mat top = tileMat(7, 4, 2), leg = tileMat(26, 1, 2), dk = PHM(0x4a3220), steel = PHM(0xb9c2c9), iron = PHM(0x3a3d42), red = PHM(0xb3302c);
  g.bx(1.96f, .08f, .96f, top, .5f, .88f, 0); g.bx(2, .03f, 1, dk, .5f, .835f, 0);
  for (auto [x, z] : {std::pair{-.42f, -.4f}, {1.42f, -.4f}, {-.42f, .4f}, {1.42f, .4f}}) g.bx(.1f, .82f, .1f, leg, x, .41f, z);
  g.bx(1.9f, .05f, .85f, tileMat(7, 3, 1), .5f, .22f, 0); for (float z : {-.4f, .4f}) g.bx(1.84f, .07f, .05f, leg, .5f, .6f, z);
  g.bx(.18f, .1f, .16f, iron, -.32f, .97f, -.3f); g.bx(.06f, .12f, .16f, iron, -.22f, .98f, -.3f); g.cy(.012f, .3f, steel, -.32f, .98f, -.42f, 0, 0, 1.5707963f);
  g.bx(.5f, .006f, .12f, steel, .2f, .925f, .12f, 0, .3f, 0); g.bx(.12f, .04f, .05f, red, -.06f, .93f, .04f, 0, .3f, 0);
  g.cy(.014f, .28f, leg, .85f, .94f, -.2f, 0, 0, 1.5707963f); g.bx(.06f, .05f, .1f, iron, .99f, .94f, -.2f);
  g.bx(.3f, .006f, .04f, steel, 1.1f, .925f, .25f); g.bx(.04f, .006f, .2f, steel, 1.23f, .925f, .17f);
  g.bx(.7f, .04f, .2f, tileMat(7, 2, 1), .55f, .95f, -.18f, 0, .08f, 0); g.bx(.6f, .04f, .18f, tileMat(7, 2, 1), .6f, .99f, -.17f, 0, -.05f, 0);
  g.bx(1.9f, .7f, .04f, tileMat(26, 4, 2), .5f, 1.4f, .47f); for (float x : {-.2f, .2f, .6f, 1.0f, 1.3f}) g.cy(.01f, .06f, steel, x, 1.55f, .43f, 1.5707963f);
  g.bx(.04f, .3f, .03f, leg, -.2f, 1.42f, .42f); g.bx(.12f, .05f, .04f, iron, -.2f, 1.58f, .42f); g.bx(.3f, .05f, .01f, steel, .2f, 1.4f, .44f); g.cy(.06f, .02f, steel, .6f, 1.42f, .43f, 1.5707963f); g.bx(.03f, .25f, .03f, red, 1.0f, 1.4f, .42f);
}
void furnace(B& g) {
  const Mat st = tileMat(19, 2, 2), sb = tileMat(20, 1, 1), iron = PHM(0x2e3135), fire = BASIC(0xff8a2a), glow = BASIC(0xffd060), steel = PHM(0xb9c2c9);
  g.bx(.96f, .08f, .96f, sb, 0, .04f, 0); g.bx(.9f, .7f, .9f, st, 0, .43f, 0); g.bx(.96f, .08f, .96f, sb, 0, .82f, 0);
  g.bx(.7f, .12f, .7f, st, 0, .92f, 0); g.cy(.12f, .55f, iron, .18f, 1.2f, .18f); g.cy(.14f, .05f, iron, .18f, 1.48f, .18f);
  g.bx(.46f, .3f, .04f, iron, 0, .36f, -.45f); g.bx(.4f, .24f, .03f, PHM(0x1a1a1c), 0, .36f, -.46f); g.bx(.34f, .1f, .02f, fire, 0, .29f, -.47f); g.bx(.22f, .05f, .02f, glow, 0, .27f, -.475f);
  g.bx(.36f, .16f, .04f, iron, 0, .66f, -.45f); for (int i = 0; i < 4; i++) g.bx(.03f, .12f, .02f, PHM(0x111111), -.12f + i * .08f, .66f, -.475f);
  g.cy(.02f, .12f, steel, .27f, .36f, -.5f, 0, 0, 1.5707963f); g.bx(.5f, .04f, .12f, iron, 0, .12f, -.52f);
  for (float x : {-.2f, .2f}) g.bx(.06f, .06f, .06f, steel, x, .92f, -.36f);
}
void oven(B& g) {
  const Mat br = tileMat(8, 2, 2), br2 = tileMat(8, 1, 1), dk = PHM(0x1c1715), fire = BASIC(0xff7a1a), glow = BASIC(0xffcf5a), wood = tileMat(5, 1, 1, 1);
  g.bx(.96f, .3f, .96f, tileMat(19, 2, 1), 0, .15f, 0); g.bx(.9f, .36f, .86f, br, 0, .48f, .02f);
  g.dome(.45f, br2, {0, .66f, .02f}, {1, .7f, .95f});
  g.cy(.07f, .4f, br2, .2f, 1.05f, .22f); g.cy(.09f, .04f, dk, .2f, 1.26f, .22f);
  g.cy(.17f, .06f, dk, 0, .58f, -.43f, 1.5707963f, 0, 1.5707963f, 16, 0, 3.1415927f);
  g.bx(.34f, .2f, .06f, dk, 0, .48f, -.43f); g.bx(.26f, .06f, .02f, fire, 0, .42f, -.462f); g.bx(.14f, .04f, .02f, glow, 0, .4f, -.465f);
  for (auto [x, z, a] : {std::tuple{-.25f, -.48f, .2f}, {-.1f, -.5f, -.15f}}) g.cy(.04f, .36f, wood, x, .34f, z, 0, a, 1.5707963f);
  g.bx(.5f, .03f, .18f, tileMat(7, 2, 1), 0, .33f, -.53f);
}
void chest(B& g, bool big, float lidA) {
  const float W = big ? 1.92f : .88f, cx = big ? .5f : 0, D = .88f, H = .6f, LH = .2f, zf = D / 2;
  const Mat wood = tileMat(7, big ? 4.f : 2.f, 1), woodL = tileMat(7, big ? 4.f : 2.f, 2), dk = PHM(0x4b2f17), inner = PHM(0x22160b), iron = PHM(0xa9adb3), ironD = PHM(0x3b3f45);
  g.bx(W, H, D, wood, cx, H / 2, 0); g.bx(W - .08f, .01f, D - .08f, inner, cx, H + .004f, 0);
  for (auto [x, z] : {std::pair{cx - W / 2 + .035f, -zf + .035f}, {cx + W / 2 - .035f, -zf + .035f}, {cx - W / 2 + .035f, zf - .035f}, {cx + W / 2 - .035f, zf - .035f}}) g.bx(.075f, H + .004f, .075f, dk, x, H / 2, z);
  g.bx(W + .006f, .07f, D + .006f, dk, cx, .035f, 0); g.bx(W + .006f, .05f, D + .006f, dk, cx, H - .025f, 0);
  if (big) g.bx(.05f, H, .02f, dk, cx, H / 2, zf + .006f);
  g.bx(.14f, .08f, .03f, iron, cx, H - .06f, zf + .015f);
  // the lid: hinged at the back, opens while the chest is open
  const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(cx, H, -zf)) * glm::rotate(glm::mat4(1), -lidA * 1.2f, glm::vec3(1, 0, 0));
  g.bx(W, LH, D, woodL, 0, LH / 2, zf); g.bx(W + .006f, .05f, D + .006f, dk, 0, LH - .025f, zf); g.bx(W + .006f, .045f, D + .006f, dk, 0, .0225f, zf);
  for (float x : {-W / 2 + .035f, W / 2 - .035f}) for (float z : {.035f, D - .035f}) g.bx(.075f, LH + .004f, .075f, dk, x, LH / 2, z);
  g.bx(.12f, .17f, .04f, iron, 0, .01f, D + .02f); g.bx(.035f, .06f, .01f, ironD, 0, -.01f, D + .042f);
  g.M = keep;
}

// ---- the vehicle parts, doors, the bed, the gun bench (the original's seatBaked, tireBaked, propellers, engineBaked / elecBaked,
//      suspModel, doorModel, bedBaked, gunBenchBaked, hubModel, twheelBaked, buildLift's base)
constexpr float HP = 1.5707963f, PI_ = 3.14159265f;
void seat(B& g) {
  const Mat steel = PHM(0xaeb4ba), dark = PHM(0x26282c), lea = PHM(0x6b3a22), leaD = PHM(0x4e2a18), st = PHM(0xd8c7a8), chrome = PHM(0xd6dbe0);
  for (int s : {-1, 1}) { g.bx(.06f, .04f, .8f, steel, s * .26f, .02f, 0); g.bx(.04f, .1f, .06f, dark, s * .26f, .08f, -.3f); g.bx(.04f, .1f, .06f, dark, s * .26f, .08f, .3f); }
  g.bx(.66f, .05f, .7f, dark, 0, .14f, 0); g.bx(.46f, .1f, .62f, lea, 0, .21f, -.02f);
  for (float x : {-.08f, .08f}) g.bx(.012f, .005f, .6f, st, x, .262f, -.02f);
  for (int s : {-1, 1}) { g.bx(.15f, .16f, .66f, leaD, s * .3f, .24f, -.02f, 0, 0, -s * .18f); g.bx(.006f, .006f, .64f, st, s * .24f, .305f, -.02f); }
  g.bx(.36f, .1f, .1f, leaD, 0, .26f, -.32f, -.3f, 0, 0);
  const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(0, .26f, .3f)) * glm::rotate(glm::mat4(1), .16f, glm::vec3(1, 0, 0));
  g.bx(.44f, .56f, .1f, lea, 0, .3f, 0); for (float x : {-.08f, .08f}) g.bx(.012f, .54f, .005f, st, x, .3f, -.052f);
  for (int s : {-1, 1}) { g.bx(.14f, .58f, .17f, leaD, s * .3f, .29f, -.02f, 0, s * .32f, 0); g.bx(.08f, .12f, .2f, leaD, s * .27f, .62f, -.02f, 0, s * .4f, 0); }
  g.bx(.46f, .06f, .12f, leaD, 0, .6f, 0); g.bx(.47f, .58f, .03f, dark, 0, .29f, .066f);
  for (float x : {-.1f, .1f}) g.cy(.012f, .12f, chrome, x, .66f, 0); g.bx(.3f, .15f, .11f, leaD, 0, .78f, -.005f); g.bx(.26f, .11f, .005f, lea, 0, .78f, -.063f);
  g.M = keep;
}
// a car's tyre on its rim, its axle along x through the block's middle: road (0), off-road small (1), off-road 37" (2)
// the off-road tyres (the small one and the 37 inch), like a real all-terrain tyre on a beadlock wheel: deep staggered tread lugs
// across the crown, shoulder blocks that wrap onto the sidewall, a bulged sidewall with a raised band; a bronze multi-spoke wheel
// in a black beadlock ring with its bolts, a black centre cap and six lug nuts, and the brake disc and a red calliper behind the spokes
static void offroadTire(B& g, bool big) {
  const float R = big ? .47f : .45f, H = big ? .16f : .14f, cyY = .5f;            // outer radius, half the width (12.5 inch)
  const float rr = big ? .215f : .2f;                                              // the wheel (17 inch)
  const Mat rub = PHM(0x242528), rubS = PHM(0x2d2e32), rubL = PHM(0x393b40), bronze = PHM(0x8a5a32), bronzeD = PHM(0x6a4426), blackW = PHM(0x141517),
            bolt = PHM(0x26282b), disc = PHM(0x5d6166), red = PHM(0xb5161b), dark = PHM(0x0d0d0e), capM = PHM(0x1a1b1d);
  // the carcass: a slightly narrower core with rounded shoulders (stacked bands), so the tyre bulges at the sidewall
  g.cy(R - .035f, H * 2 * .86f, rub, 0, cyY, 0, 0, 0, HP, 40);
  g.cy(R - .055f, H * 2 * .97f, rubS, 0, cyY, 0, 0, 0, HP, 40);
  g.cy(R - .09f, H * 2 * 1.02f, rubS, 0, cyY, 0, 0, 0, HP, 40);
  // the tread: per pitch, two shoulder blocks (offset half a pitch, one each side) and two centre blocks set at an angle (the chevron);
  // the blocks fill most of the pitch (narrow grooves between), so the tyre's outline stays round with the lugs standing out a little
  const int N = big ? 34 : 30; const float pa = 6.2831853f / N, dep = big ? .024f : .02f;
  auto lug = [&](float a, float x, float w, float len, float rz, float d, const Mat& m) {   // a block on the crown at angle a, x across, w wide, len along, turned by rz
    const float r = R - .036f + d / 2; g.bx(w, d, len, m, x, cyY + std::cos(a) * r, std::sin(a) * r, a, rz, 0); };
  for (int i = 0; i < N; i++) { const float a = i * pa;
    for (int sd : {-1, 1}) { const float off = sd > 0 ? 0 : pa * .5f;
      lug(a + off, sd * H * .7f, H * .58f, pa * R * .78f, sd * .1f, dep, rub);                   // the shoulder block
      lug(a + off + pa * .5f, sd * H * .86f, H * .26f, pa * R * .32f, 0, dep * .6f, rubL);        // the step between them
      lug(a + off + pa * .25f, sd * H * .2f, H * .44f, pa * R * .62f, sd * .5f, dep * .95f, rub); // the centre block, angled
    }
    // the shoulder blocks wrapping down the sidewall (the biters), alternating long and short
    for (int sd : {-1, 1}) { const float aa = a + (sd > 0 ? 0 : pa * .5f), len = (i % 2) ? .045f : .07f, rr2 = R - .04f - len / 2;
      g.bx(.016f, len, pa * R * .62f, rubL, sd * (H * .93f + .008f), cyY + std::cos(aa) * rr2, std::sin(aa) * rr2, aa, 0, 0); } }
  // the sidewall: a raised band round it (where the lettering would be) and the bead's lip
  for (int sd : {-1, 1}) { g.cy(R - .1f, .012f, rubL, sd * (H * 1.02f + .004f), cyY, 0, 0, 0, HP, 40); g.cy(R - .125f, .014f, rubS, sd * (H * 1.02f + .005f), cyY, 0, 0, 0, HP, 40);
    g.cy(rr + .03f, .016f, rubS, sd * (H * 1.02f + .006f), cyY, 0, 0, 0, HP, 32); }
  // the wheel, on both faces: the black beadlock ring and its bolts, the bronze rim, the dark inside with the brake disc and the red calliper, the spokes, the hub
  for (int sd : {-1, 1}) { const float f = sd * (H * 1.02f);
    g.cy(rr + .03f, .022f, blackW, f + sd * .006f, cyY, 0, 0, 0, HP, 40);                  // the beadlock ring
    for (int k = 0; k < 28; k++) { const float a = k * 6.2831853f / 28, rb = rr + .016f; g.cy(.0075f, .012f, PHM(0x3a3d42), f + sd * .02f, cyY + std::cos(a) * rb, std::sin(a) * rb, 0, 0, HP, 6); }
    g.cy(rr, .024f, bronze, f + sd * .009f, cyY, 0, 0, 0, HP, 36);                         // the rim's face
    g.cy(rr * .88f, .026f, dark, f + sd * .01f, cyY, 0, 0, 0, HP, 32);                     // the inside, behind the spokes
    g.cy(rr * .74f, .026f, disc, f + sd * .012f, cyY, 0, 0, 0, HP, 28); g.cy(rr * .4f, .028f, bolt, f + sd * .013f, cyY, 0, 0, 0, HP, 20);   // the brake disc
    g.bx(.024f, .11f, .075f, red, f + sd * .026f, cyY - rr * .5f, -rr * .42f, .7f, 0, 0);   // the calliper
    // the bronze spokes: ten, in five Y pairs, from the hub to the rim
    for (int k = 0; k < 10; k++) { const float a = k * .6283185f + (k % 2 ? .12f : -.12f), ca = std::cos(a), sa = std::sin(a), rm = (rr * .3f + rr * .9f) / 2;
      g.bx(.02f, rr * .64f, .038f, bronze, f + sd * .03f, cyY + ca * rm, sa * rm, a, 0, 0);
      g.bx(.008f, rr * .5f, .012f, bronzeD, f + sd * .041f, cyY + ca * rm, sa * rm, a, 0, 0); }
    g.cy(rr * .34f, .036f, bronze, f + sd * .03f, cyY, 0, 0, 0, HP, 24);                   // the hub
    // the centre cap and six lug nuts
    g.cy(rr * .2f, .026f, capM, f + sd * .04f, cyY, 0, 0, 0, HP, 20); g.cy(rr * .14f, .02f, bolt, f + sd * .05f, cyY, 0, 0, 0, HP, 18);
    for (int k = 0; k < 6; k++) { const float a = k * 1.0471976f; g.cy(.011f, .026f, capM, f + sd * .038f, cyY + std::cos(a) * rr * .26f, std::sin(a) * rr * .26f, 0, 0, HP, 6); } }
}
void tire(B& g, int type) {
  if (type > 0) { offroadTire(g, type == 2); return; }
  const float R = type == 2 ? .469f : .49f, H = type == 2 ? .156f : .25f, rr = type == 0 ? .32f : type == 1 ? .29f : .25f;
  const Mat rub = PHM(0x1b1c1e), rubS = PHM(0x2a2b2e), rim = PHM(type == 0 ? 0xc9ced3 : 0x3b3e43), rimD = PHM(0x6a6f75), nut = PHM(0xe2e5e8), cap = PHM(0x2a2c30);
  const float cyY = .5f;
  g.cy(R - .015f, H * 2 - .02f, rub, 0, cyY, 0, 0, 0, HP, 36); g.cy(R - .045f, H * 2, rubS, 0, cyY, 0, 0, 0, HP, 36);   // the carcass, its sidewalls
  const int N = type == 0 ? 30 : 22;   // the tread: blocks round it (bigger for off-road)
  for (int i = 0; i < N; i++) { const float a = i * 6.2831853f / N, ca = std::cos(a), sa = std::sin(a);
    const float d = type == 0 ? .012f : .03f, w = type == 0 ? H * 1.7f : H * .75f;
    if (type == 0) g.bx(w, d, .055f, rub, 0, cyY + ca * (R - .01f), sa * (R - .01f), a, 0, 0);
    else for (int s : {-1, 1}) g.bx(w, d, .075f, rub, s * H * .45f, cyY + std::cos(a + s * .12f) * (R - .005f), std::sin(a + s * .12f) * (R - .005f), a + s * .12f, 0, 0); }
  g.cy(rr, H * 2 + .012f, rim, 0, cyY, 0, 0, 0, HP, 28); g.cy(rr * .82f, H * 2 + .02f, rimD, 0, cyY, 0, 0, 0, HP, 24);
  const int spokes = type == 0 ? 5 : 6;   // the spokes on both faces
  for (int f : {-1, 1}) { for (int i = 0; i < spokes; i++) { const float a = i * 6.2831853f / spokes; g.bx(.03f, rr * 1.5f, type == 0 ? .07f : .09f, rim, f * (H + .01f), cyY, 0, a, 0, 0); }
    g.cy(.07f, .03f, cap, f * (H + .016f), cyY, 0, 0, 0, HP, 16);
    for (int i = 0; i < 5; i++) { const float a = i * 6.2831853f / 5; g.cy(.012f, .025f, nut, f * (H + .02f), cyY + std::cos(a) * .045f, std::sin(a) * .045f, 0, 0, HP, 6); } }
}
void propeller(B& g, int size) {   // 0 small, 1 medium, 2 large (the original's PROP / PROP_M / PROP_L)
  const bool big = size == 2, med = size == 1; const Mat dark = PHM(0x26282c), yel = PHM(0xe8b21e), yelD = PHM(0xa87a10), steel = PHM(0xaeb4ba), blade = PHM(0xd9dde2), chrome = PHM(0xd6dbe0);
  const float sy = big ? .74f : .78f; const int nb = big ? 4 : med ? 3 : 2; const float len = big ? .44f : med ? .47f : .48f, wid = big ? .17f : med ? .14f : .11f;
  if (drawFixed()) { g.cy(big ? .3f : .26f, .3f, dark, 0, .15f, 0); g.cy(big ? .26f : .22f, .2f, yel, 0, .38f, 0);
    for (int i = 0; i < 8; i++) { const float a = i / 8.f * 6.2831853f; g.bx(.03f, .18f, .03f, yelD, std::cos(a) * (big ? .26f : .22f), .38f, std::sin(a) * (big ? .26f : .22f)); }
    g.cy(.06f, .2f, steel, 0, .58f, 0); }
  if (drawRotor()) { for (int i = 0; i < nb; i++) { const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(0, sy, 0)) * glm::rotate(glm::mat4(1), i / (float)nb * 6.2831853f + g_ang, glm::vec3(0, 1, 0));
      g.bx(len, .025f, wid, blade, len / 2 + .05f, 0, 0, .28f, 0, 0); g.bx(.05f, .027f, wid * .9f, yel, len + .02f, 0, 0); g.M = keep; }
    g.cy(.09f, .07f, dark, 0, sy, 0); g.cy(.05f, .05f, chrome, 0, sy + .05f, 0); }
  if (big && drawFixed()) for (int i = 0; i < 16; i++) { const float a = i / 16.f * 6.2831853f; g.bx(.11f, .05f, .05f, dark, std::cos(a) * .49f, .74f, std::sin(a) * .49f, 0, -a, 0); }   // the duct
}
// petrol engines: a block with its banks of cylinders (inline for V3 / V4), valve covers in the engine's colour, headers, pulleys and an intake
void engine(B& g, int m) {
  const int cyl = m == 33 ? 3 : m == 34 ? 4 : m == 35 ? 6 : m == 36 ? 8 : m == 37 ? 12 : 20; const bool vee = cyl >= 6; const int per = vee ? cyl / 2 : cyl;
  const uint32_t cc = m == 33 ? 0x5b6f86 : m == 34 ? 0x2f62b8 : m == 35 ? 0x2f8a4a : m == 36 ? 0xb3302c : m == 37 ? 0xc9a227 : 0x1d1d20;
  const Mat cast = PHM(0x5c6066), castD = PHM(0x3d4045), cover = PHM(cc), coverH = PHM(0xd6dbe0), dark = PHM(0x1d1e21), hot = PHM(0x7a5a48), belt = PHM(0x18181a), alu = PHM(0xc9ced3);
  const float L = std::min(.9f, .22f + per * .1f), z0 = -L / 2;
  g.bx(.5f, .3f, L, cast, 0, .3f, 0); g.bx(.44f, .1f, L - .04f, castD, 0, .1f, 0);   // the block and the oil pan
  for (int bank = 0; bank < (vee ? 2 : 1); bank++) { const float side = vee ? (bank ? 1.f : -1.f) : 0.f, tilt = vee ? side * .55f : 0;
    const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(side * .13f, .45f, 0)) * glm::rotate(glm::mat4(1), -tilt, glm::vec3(0, 0, 1));
    g.bx(.22f, .12f, L - .02f, castD, 0, .04f, 0); g.bx(.2f, .07f, L - .06f, cover, 0, .13f, 0);
    for (int i = 0; i < per; i++) g.cy(.018f, .03f, coverH, 0, .175f, z0 + .08f + i * (L - .16f) / std::max(1, per - 1));   // bolts down the cover
    // the exhaust header: a pipe from each cylinder down the outside
    for (int i = 0; i < per; i++) { const float z = z0 + .08f + i * (L - .16f) / std::max(1, per - 1); g.cy(.025f, .14f, hot, (vee ? side : 1.f) * .13f, -.02f, z, 0, 0, HP * .8f * (vee ? side : 1.f), 8); }
    g.M = keep; }
  if (!vee) for (int i = 0; i < per; i++) { const float z = z0 + .08f + i * (L - .16f) / std::max(1, per - 1); g.cy(.025f, .16f, hot, .3f, .4f, z, 0, 0, HP, 8); }
  g.bx(vee ? .2f : .12f, .1f, L * .7f, alu, vee ? 0 : -.2f, vee ? .62f : .5f, 0);   // the intake
  g.cy(.07f, .16f, dark, vee ? 0 : -.2f, vee ? .72f : .58f, -L * .2f);                 // the throttle body
  for (auto [y, r] : {std::pair{.22f, .09f}, {.42f, .06f}, {.32f, .05f}}) g.cy(r, .04f, alu, 0, y, z0 - .03f, HP, 0, 0, 18);   // the pulleys at the front, the belt
  g.bx(.04f, .3f, .012f, belt, 0, .32f, z0 - .055f); g.bx(.5f, .06f, .5f, dark, 0, .03f, 0);
}
// electric motors (the original's elecBaked): a ribbed cylinder lying along z, the controller box on top in the motor's colour
void emotor(B& g, int m) {
  const uint32_t cc = m == 99 ? 0x3aa0d0 : m == 100 ? 0x2bb36a : m == 101 ? 0xe0a020 : m == 102 ? 0xd04a2a : m == 103 ? 0x9a3ad0 : 0x20d0c8;
  const Mat cast = PHM(0x5c6066), alu = PHM(0xc9ced3), dark = PHM(0x1d1e21), chrome = PHM(0xd6dbe0), col = PHM(cc), rub = PHM(0x1b1c1e);
  g.cy(.3f, .74f, cast, 0, .38f, 0, HP, 0, 0, 28); for (int i = 0; i < 11; i++) g.cy(.325f, .025f, cast, 0, .38f, -.33f + i * .066f, HP, 0, 0, 28);
  g.cy(.31f, .06f, alu, 0, .38f, .39f, HP, 0, 0, 28); g.cy(.31f, .06f, alu, 0, .38f, -.39f, HP, 0, 0, 28);
  g.cy(.06f, .2f, chrome, 0, .38f, .5f, HP); g.cy(.2f, .05f, dark, 0, .38f, -.44f, HP, 0, 0, 24);
  g.bx(.5f, .06f, .6f, dark, 0, .03f, 0); for (int sx : {-1, 1}) g.bx(.08f, .14f, .5f, dark, sx * .2f, .12f, 0);
  g.bx(.22f, .12f, .26f, col, 0, .74f, .05f); g.bx(.24f, .02f, .28f, dark, 0, .81f, .05f);
  for (float sx : {-.06f, 0.f, .06f}) g.cy(.022f, .12f, rub, sx, .72f, -.13f, HP);
}
// the suspensions, as the player knows them from building games:
//  46 straight suspension (1 x 1 x 2 cells): a short damper standing straight, its coil inside a slotted tube, eyes top and bottom;
//  47 suspension spring (1 wide, 2 high, 3 long): a base with a hinge, a metal arm sloping from it, and the yellow-orange coil over a damper between them.
//  (48, the old off-road one, draws as 47.)
// a coil along y from y0 to y1 (in the current frame)
static void coilY(B& g, const Mat& m, float r, float y0, float y1, int turns, float wire) {
  const int per = 16; const float len = 6.2831853f * r / per * 1.18f, pitch = std::atan2((y1 - y0) / turns, 6.2831853f * r);
  for (int i = 0; i < turns * per; i++) { const float t = (i + .5f) / (turns * per), a = t * turns * 6.2831853f, y = y0 + t * (y1 - y0);
    g.bx(wire, wire, len, m, std::cos(a) * r, y, std::sin(a) * r, 0, -a, pitch); }
}
// a frame at p whose y points along d (d in the y-z plane)
static glm::mat4 alongYZ(const glm::mat4& M, glm::vec3 p, glm::vec3 d) { return M * glm::translate(glm::mat4(1), p) * glm::rotate(glm::mat4(1), std::atan2(d.z, d.y), glm::vec3(1, 0, 0)); }
// the parts' colours as in the reference renders: dark gunmetal plates and brackets, satin silver links and dampers, a yellow coil
static Mat gunM() { return PHM(0x2e3238); } static Mat gunD() { return PHM(0x23262b); } static Mat silv() { return PHM(0xb9bfc5); } static Mat silvL() { return PHM(0xdfe3e7); }
static Mat ylw() { return PHM(0xf2b632); } static Mat cyanL() { return BASIC(0x9ff3ff); }
// a box with its edges rounded off a little (a box and three thinner ones, crossed), so plates read as cast parts
static void rbx(B& g, float w, float h, float d, const Mat& m, float x, float y, float z, float r) {
  g.bx(w - 2 * r, h, d - 2 * r, m, x, y, z); g.bx(w, h - 2 * r, d - 2 * r, m, x, y, z); g.bx(w - 2 * r, h - 2 * r, d, m, x, y, z); }
// a flat plate in the y-z plane following a closed outline (convex pieces), thickness t across x: a fan of thin boxes would be heavy,
// so the outline is built from quads between consecutive points and the centre
static void plateYZ(B& g, const std::vector<glm::vec2>& pts, float t, const Mat& m, float x) {
  glm::vec2 c(0); for (auto& p : pts) c += p; c /= (float)pts.size();
  for (size_t i = 0; i < pts.size(); i++) { const glm::vec2 a = pts[i], b = pts[(i + 1) % pts.size()];
    for (int sd : {-1, 1}) { const float xx = x + sd * t / 2; const glm::vec3 n(sd, 0, 0);
      const glm::vec3 P0(xx, c.x, c.y), P1(xx, a.x, a.y), P2(xx, b.x, b.y);
      if (sd > 0) g.quad(P0, P1, P2, P2, n, m, 1, 1); else g.quad(P0, P2, P1, P1, n, m, 1, 1); }
    // the rim between the faces
    const glm::vec2 d = glm::normalize(b - a); const glm::vec3 n(0, -d.y, d.x);
    g.quad({x - t / 2, a.x, a.y}, {x + t / 2, a.x, a.y}, {x + t / 2, b.x, b.y}, {x - t / 2, b.x, b.y}, n, m, 1, 1); }
}
void suspension(B& g, int m) {
  if (m == 46) {   // ---- straight suspension, 1 x 1 x 2 cells: two L brackets (the top plate with a side going down, the base with a side going up), the coil-over between them
    const float c = g_pose / (g_unit > 0 ? g_unit : .2f);   // pressed by the body: the top comes down (model units: a cell)
    rbx(g, 1, .16f, 1, gunM(), 0, .08f, 0, .03f); rbx(g, .16f, .86f, .7f, gunM(), .42f, .59f, 0, .03f);
    for (float y : {.35f, .8f}) g.bx(.03f, .06f, .06f, cyanL(), .51f, y, .22f);
    const float top = 1.92f - std::clamp(c, -.15f, .3f);
    rbx(g, 1, .16f, 1, gunM(), 0, top, 0, .03f); rbx(g, .16f, .86f, .7f, gunM(), -.42f, top - .51f, 0, .03f);
    g.cy(.26f, .08f, gunD(), 0, .2f, 0, 0, 0, 0, 24); g.cy(.2f, .4f, silv(), 0, .42f, 0, 0, 0, 0, 22);
    g.cy(.27f, .05f, silvL(), 0, .64f, 0, 0, 0, 0, 24);
    g.cy(.08f, top - .9f, silvL(), 0, (top + .64f) / 2, 0, 0, 0, 0, 12);
    coilY(g, ylw(), .25f, .67f, top - .34f, 5, .1f);
    g.cy(.27f, .05f, silvL(), 0, top - .3f, 0, 0, 0, 0, 24); g.cy(.23f, .2f, silv(), 0, top - .18f, 0, 0, 0, 0, 22);
    return; }
  // ---- suspension spring, 20 wide x 60 long x 48 high cm in the game (a 1 x 3 cell footprint, 3 cells high): drawn from the reference's
  // centimetres (50 long): the parts keep its proportions (0.8 cm a reference cm), the length is stretched to 60 cm (1.2 cm a reference cm).
  // The unit is a cell (20 cm); z: 0 at the chassis plate's outer face .. 50 at the wheel plate's outer face; y: 0 at the wheel plate's foot; x: the centre
  const float K = .8f / 20.f, KZ = 1.2f / 20.f; auto P = [&](float zc, float yc) { return glm::vec3(0, yc * K, zc * KZ - 1.5f); };
  const glm::vec3 P1 = P(20.8f, 57.0f), P0 = P(9.6f, 30.4f), P3rest = P(41.5f, 12.0f);
  // the pose: the wheel's end goes up by pose metres (the body comes down): the arm turns round P0
  const float armL = glm::length(P3rest - P0), a0 = std::atan2(P3rest.y - P0.y, P3rest.z - P0.z);
  const float lift = std::clamp(g_pose / (g_unit > 0 ? g_unit : .2f), -.25f, .6f), a1 = std::asin(std::clamp(std::sin(a0) + lift / armL, -.95f, .95f));
  const glm::vec3 P3 = P0 + glm::vec3(0, std::sin(a1), std::cos(a1)) * armL, dW = P3 - P3rest;
  // the chassis plate: 25 x 25 x 4, a cell up; the bracket: a C from the plate's top round to the damper's top pin, down to the arm's pin
  rbx(g, 25 * K, 25 * K, 4 * K, gunM(), 0, 37.5f * K, 2 * K - 1.5f, .6f * K);
  for (int sd : {-1, 1}) { auto Q = [&](float yc, float zc) { return glm::vec2(yc * K, zc * KZ - 1.5f); };
    plateYZ(g, {Q(49.6f, 4), Q(57.4f, 7.1f), Q(60.4f, 20.8f), Q(57.f, 24.2f), Q(53.6f, 22.f), Q(50.4f, 12.f)}, 1.9f * K, gunM(), sd * 6.6f * K);   // the top of the C
    plateYZ(g, {Q(49.6f, 4), Q(50.4f, 12.f), Q(45.8f, 10.9f), Q(33.f, 14.8f), Q(26.4f, 11.f), Q(26.f, 4)}, 1.9f * K, gunM(), sd * 6.6f * K); }   // its leg down to the arm's pin
  g.bx(11 * K, 3 * K, 6 * K, gunD(), 0, 47 * K, 7 * KZ - 1.5f);   // a web across the bracket's back
  for (int sd : {-1, 1}) { g.cy(3.4f * K, 2.2f * K, gunM(), sd * 6.6f * K, P1.y, P1.z, 0, 0, HP, 18); g.cy(3.7f * K, 2.2f * K, gunM(), sd * 6.6f * K, P0.y, P0.z, 0, 0, HP, 18); }
  g.cy(1.6f * K, 16 * K, silvL(), 0, P1.y, P1.z, 0, 0, HP, 12);   // the top pin
  g.cy(1.8f * K, 22 * K, silvL(), 0, P0.y, P0.z, 0, 0, HP, 12);   // the arm's pin
  // the wheel plate: 25 x 25 x 4, at the far end, a cell lower, moving with the wheel; its boss round the lower pin
  rbx(g, 25 * K, 25 * K, 4 * K, gunM(), 0, 12.5f * K + dW.y, 1.5f - 2 * K + dW.z, .6f * K);
  g.bx(10 * K, 6.8f * K, 4.6f * K, gunM(), 0, P3.y, P3.z + 2.4f * K); g.cy(3.6f * K, 10 * K, gunM(), 0, P3.y, P3.z, 0, 0, HP, 18);
  g.cy(1.8f * K, 22 * K, silvL(), 0, P3.y, P3.z, 0, 0, HP, 12);
  // the arms: two bars, 4.6 high, 2 thick, from P0 to P3, with eyes
  { const glm::vec3 d = P3 - P0; const float L = glm::length(d); const glm::mat4 keep = g.M; g.M = alongYZ(keep, P0, d / L);
    for (int sd : {-1, 1}) { g.bx(2 * K, L, 4.6f * K, silv(), sd * 9.6f * K, L / 2, 0); g.cy(3.4f * K, 2 * K, silv(), sd * 9.6f * K, 0, 0, 0, 0, HP, 16); g.cy(3.4f * K, 2 * K, silv(), sd * 9.6f * K, L, 0, 0, 0, HP, 16); }
    g.M = keep; }
  // the coil-over from P1 to P3: the body (11 wide, 11 long), the shaft, the spring (11.8 outer, wire 1.8, 5 turns), its lower seat
  { const glm::vec3 d = P3 - P1; const float L = glm::length(d); const glm::mat4 keep = g.M; g.M = alongYZ(keep, P1, d / L);
    g.cy(3.2f * K, 4.4f * K, silvL(), 0, 0, 0, 0, 0, HP, 14);                       // the top eye on the pin
    g.cy(3.1f * K, 6 * K, silvL(), 0, 4 * K, 0, 0, 0, 0, 14);                        // the neck
    g.cy(5.6f * K, 11 * K, silvL(), 0, 12 * K, 0, 0, 0, 0, 22);                      // the body
    g.cy(4.2f * K, L - 17.5f * K, silv(), 0, 17.5f * K + (L - 17.5f * K) / 2 - 2 * K, 0, 0, 0, 0, 18);   // the shaft down to the plate
    const float s0 = 17.5f * K, s1 = L - 10.5f * K;
    coilY(g, ylw(), 5.0f * K, s0, s1, 5, 1.8f * K);
    g.cy(6.2f * K, 1.4f * K, silvL(), 0, s1 + 1.2f * K, 0, 0, 0, 0, 22);           // the lower seat
    g.cy(3.6f * K, 4 * K, gunM(), 0, L, 0, 0, 0, HP, 14);                            // the lower eye
    g.M = keep; }
}
// the steering hinge, 25 x 25 x 25 cm (a cell): a base plate (25 x 25 x 4), a knuckle with two ears round a vertical axis 9.5 from the base,
// and the turning part (the barrel between the ears, a shaft, and the wheel's plate, 10.5 x 10.5 x 3.5); pose: the steering angle
void steeringHinge(B& g) {
  const float K = 1.f / 25.f; auto Z = [&](float zc) { return zc * K - .5f; }; const float yc = 12.5f * K;
  rbx(g, 25 * K, 25 * K, 4 * K, gunD(), 0, yc, Z(2), .7f * K);
  g.bx(10.5f * K, 15.5f * K, 4.5f * K, gunM(), 0, yc, Z(6.2f));                         // the knuckle's back
  for (int sd : {-1, 1}) { g.cy(5.5f * K, 5 * K, gunM(), 0, yc + sd * 5.25f * K, Z(9.5f), 0, 0, 0, 24);   // the ears, round the axis
    g.bx(6.5f * K, 5 * K, 5.5f * K, gunM(), 0, yc + sd * 5.25f * K, Z(6.9f));
    g.cy(2.6f * K, 1.2f * K, silv(), 0, yc + sd * 8.2f * K, Z(9.5f), 0, 0, 0, 16);         // the pin's ends
    for (int sx : {-1, 1}) g.bx(.3f * K, 1.2f * K, 1.2f * K, cyanL(), sx * 5.6f * K, yc + sd * 5.25f * K, Z(9.f)); }   // the little lights on the ears' sides
  const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(0, yc, Z(9.5f))) * glm::rotate(glm::mat4(1), g_pose, glm::vec3(0, 1, 0));
  g.cy(4.4f * K, 5.4f * K, silv(), 0, 0, 0, 0, 0, 0, 22);                                // the barrel between the ears
  g.cy(2.5f * K, 11 * K, silvL(), 0, 0, 7 * K, HP, 0, 0, 16);                            // the shaft out to the wheel's plate
  rbx(g, 10.5f * K, 10.5f * K, 3.5f * K, gunD(), 0, 0, 13.75f * K, .6f * K);              // the wheel's plate
  g.M = keep;
}
// a door, shut (an open one is drawn swung by life.cpp): its frame, the leaf in the door's own look, the handle
void door(B& g, int m, float openA) {
  const uint32_t lc = m == 51 ? 0x8a5a32 : m == 52 ? 0xe8e8ea : m == 53 ? 0x7c8288 : 0x4a4f55, fc = m == 51 ? 0x5a3a20 : m == 52 ? 0xcfd2d6 : 0x3b3e43;
  const Mat leaf = PHM(lc), frame = PHM(fc), trim = PHM(m == 51 ? 0x6e4628 : m == 52 ? 0xbfc3c8 : 0x5a6066), glass = BASIC(0x9fd4ff), knob = PHM(0xd6c27a);
  const float th = m == 54 ? .12f : m == 53 ? .08f : .06f, H = 1.96f;
  g.bx(.07f, 2, .2f, frame, -.465f, 1, 0); g.bx(.07f, 2, .2f, frame, .465f, 1, 0); g.bx(1, .06f, .2f, frame, 0, 1.97f, 0); g.bx(1, .02f, .22f, trim, 0, .01f, 0);
  const float x0 = -.43f, x1 = .43f, w = x1 - x0, cx = (x0 + x1) / 2;
  const glm::mat4 keepM = g.M; if (openA > 0) g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(x0, 0, 0)) * glm::rotate(glm::mat4(1), openA * 1.5707963f, glm::vec3(0, 1, 0)) * glm::translate(glm::mat4(1), glm::vec3(-x0, 0, 0));   // swung open about its hinge
  g.bx(w - .01f, H - .04f, th, leaf, cx, (H - .04f) / 2 + .02f, 0);
  if (m == 51) for (float y : {.55f, 1.4f}) for (int s : {-1, 1}) g.bx(w * .7f, .6f, .02f, trim, cx, y, s * (th / 2 + .008f));
  if (m == 52) { for (int s : {-1, 1}) g.bx(w * .55f, .55f, .012f, glass, cx, 1.45f, s * (th / 2 + .004f)); for (int s : {-1, 1}) g.bx(w * .7f, .02f, .012f, trim, cx, .9f, s * (th / 2 + .004f)); }
  if (m == 53) for (int i = 0; i < 6; i++) for (int s : {-1, 1}) g.bx(w - .08f, .035f, .015f, trim, cx, .25f + i * .3f, s * (th / 2 + .006f));
  if (m == 54) { for (int i = 0; i < 5; i++) for (int j = 0; j < 3; j++) for (int s : {-1, 1}) g.cy(.022f, .02f, knob, x0 + .12f + j * (w - .24f) / 2, .25f + i * .37f, s * (th / 2 + .01f), HP, 0, 0, 8);
    for (int s : {-1, 1}) { g.bx(w - .1f, .08f, .02f, trim, cx, .98f, s * (th / 2 + .01f)); g.bx(.08f, H - .2f, .02f, trim, x1 - .08f, H / 2, s * (th / 2 + .01f)); } }
  for (int s : {-1, 1}) { g.bx(.03f, .03f, .05f, knob, x1 - .09f, 1, s * (th / 2 + .025f)); g.bx(.12f, .025f, .025f, knob, x1 - .13f, 1, s * (th / 2 + .05f)); }
  g.M = keepM;
}
void bed(B& g) {
  const Mat wood = PHM(0x7a5230), woodDk = PHM(0x5a3a20), sheet = PHM(0xf2efe6), mat = PHM(0xe4e0d4), bl = PHM(0xb3302c), blDk = PHM(0x812220), pil = PHM(0xfbfaf6);
  for (auto [x, z] : {std::pair{-.44f, -.44f}, {-.44f, .44f}, {1.44f, -.44f}, {1.44f, .44f}}) g.bx(.08f, .2f, .08f, woodDk, x, .1f, z);
  g.bx(1.96f, .1f, .06f, wood, .5f, .25f, -.47f); g.bx(1.96f, .1f, .06f, wood, .5f, .25f, .47f); g.bx(.06f, .1f, .9f, wood, 1.47f, .25f, 0);
  for (int i = 0; i < 8; i++) g.bx(.06f, .03f, .88f, woodDk, -.35f + i * .25f, .215f, 0);
  g.bx(.08f, .72f, 1, wood, -.46f, .46f, 0); g.bx(.1f, .06f, 1.04f, woodDk, -.46f, .84f, 0); for (float z : {-.25f, 0.f, .25f}) g.bx(.085f, .4f, .12f, woodDk, -.46f, .5f, z);
  g.bx(.06f, .42f, 1, wood, 1.47f, .31f, 0); g.bx(.08f, .04f, 1.02f, woodDk, 1.47f, .53f, 0);
  g.bx(1.86f, .16f, .9f, mat, .5f, .38f, 0); g.bx(1.87f, .02f, .91f, sheet, .5f, .465f, 0);
  g.bx(.36f, .1f, .66f, pil, -.2f, .52f, 0); g.bx(.3f, .02f, .6f, PHM(0xe9e6de), -.2f, .575f, 0);
  g.bx(1.2f, .05f, .94f, bl, .84f, .49f, 0); g.bx(1.2f, .14f, .03f, bl, .84f, .43f, -.47f); g.bx(1.2f, .14f, .03f, bl, .84f, .43f, .47f); g.bx(.03f, .14f, .94f, bl, 1.44f, .43f, 0);
  g.bx(.22f, .06f, .95f, blDk, .26f, .505f, 0); g.bx(.04f, .012f, .94f, PHM(0xf6f3ea), .18f, .535f, 0);
}
// the gun bench (طاولة الأسلحة): a steel bench with a vice, a rack of tools and a rifle on it
void gunBench(B& g) {
  const Mat top = PHM(0x3b3e43), leg = PHM(0x26282c), steel = PHM(0xaeb4ba), red = PHM(0xb3302c), wood = PHM(0x6e4628), board = PHM(0x5a6066), dark = PHM(0x151618);
  g.bx(1.96f, .06f, .9f, top, .5f, .9f, 0); g.bx(1.9f, .04f, .84f, wood, .5f, .94f, 0);
  for (auto [x, z] : {std::pair{-.42f, -.38f}, {1.42f, -.38f}, {-.42f, .38f}, {1.42f, .38f}}) g.bx(.08f, .87f, .08f, leg, x, .435f, z);
  g.bx(1.9f, .04f, .8f, top, .5f, .25f, 0); for (int i = 0; i < 3; i++) g.bx(.5f, .18f, .7f, red, -.1f + i * .6f, .36f, -.04f);   // drawers
  for (int i = 0; i < 3; i++) g.bx(.2f, .02f, .02f, steel, -.1f + i * .6f, .4f, -.4f);
  g.bx(1.9f, .9f, .04f, board, .5f, 1.42f, .44f); for (int i = 0; i < 6; i++) g.cy(.008f, .06f, steel, -.25f + i * .3f, 1.65f, .41f, HP);   // the pegboard and its hooks
  g.bx(.04f, .3f, .02f, steel, -.25f, 1.48f, .4f); g.bx(.12f, .05f, .03f, red, -.25f, 1.62f, .4f); g.bx(.26f, .04f, .02f, steel, .35f, 1.5f, .4f, 0, 0, .5f);
  g.bx(.16f, .12f, .14f, steel, -.3f, 1.0f, -.25f); g.bx(.05f, .16f, .14f, steel, -.2f, 1.02f, -.25f); g.cy(.012f, .28f, steel, -.3f, 1.02f, -.38f, 0, 0, HP);   // the vice
  // a rifle lying on it: stock, receiver, barrel, magazine, scope
  g.bx(.3f, .07f, .05f, wood, .45f, .99f, .05f); g.bx(.36f, .06f, .045f, dark, .78f, 1.0f, .05f); g.cy(.014f, .5f, dark, 1.2f, 1.0f, .05f, 0, 0, HP, 10);
  g.bx(.06f, .14f, .035f, dark, .82f, .93f, .05f); g.cy(.025f, .26f, dark, .8f, 1.06f, .05f, 0, 0, HP, 12);
}
void hub(B& g) { const Mat st = PHM(0x3b3e43), chrome = PHM(0xd6dbe0), red = PHM(0xb3302c);   // a wheel's hub and axle stub
  g.cy(.12f, .5f, st, 0, .5f, 0, 0, 0, HP, 16); g.cy(.2f, .06f, chrome, .22f, .5f, 0, 0, 0, HP, 20); g.cy(.2f, .06f, chrome, -.22f, .5f, 0, 0, 0, HP, 20);
  g.bx(.5f, .1f, .1f, red, 0, .3f, 0); g.bx(.1f, .3f, .1f, st, 0, .15f, 0); g.bx(.4f, .05f, .4f, st, 0, .025f, 0); }
void trainWheel(B& g) { const Mat st = PHM(0x3a3d42), br = PHM(0xaeb4ba), red = PHM(0xb3302c);   // the original's twheelBaked
  g.cy(.42f, .7f, st, 0, .5f, 0, 0, 0, HP); g.cy(.5f, .18f, br, -.36f, .5f, 0, 0, 0, HP); g.cy(.3f, .74f, red, 0, .5f, 0, 0, 0, HP);
  for (int i = 0; i < 6; i++) { const float a = i / 6.f * 6.2831853f; g.bx(.76f, .06f, .06f, st, 0, .5f + std::sin(a) * .2f, std::cos(a) * .2f); } g.cy(.1f, .8f, br, 0, .5f, 0, 0, 0, HP); }
// the hydraulic lift (رافعة): the yellow plinth, its steel frame round the dark well, the folded walls as feet, the bolts
// the hydraulic lift (the original's buildLift + liftPose): a yellow plinth with a steel frame round the well, four walls that fold flat
// into feet with two bolts each, a telescopic octagonal column, and the deck with a clamp on each edge. hm: the deck's height (metres,
// the block's sy x 20 cm); u: the unfolding when it is put down (0 a closed box .. 1 open, bolts in)
float g_liftH = 1.f, g_liftU = 1.f;
static float liftEo(float k) { return 1 - std::pow(1 - k, 3.f); }
static float liftEb(float k) { const float c1 = 1.4f, c3 = c1 + 1; return 1 + c3 * std::pow(k - 1, 3.f) + c1 * std::pow(k - 1, 2.f); }
static float liftPh(float u, float a, float b) { return std::clamp((u - a) / (b - a), 0.f, 1.f); }
void lift(B& g) {
  const float hm = g_liftH, u = g_liftU, D = .84f, Wl = .2f, Lf = .3f, post = .5f, drive = .3f;
  const Mat Y = PHM(0xf3c516), YD = PHM(0xd1aa13), G = PHM(0x959da6), LT = PHM(0x9ea6b0), DK = PHM(0x2b2e34), WELL = PHM(0x1a1b1d), COL = PHM(0x34373d), BOLT = PHM(0x484b50), BLUE = BASIC(0x34c3ff), BLUED = BASIC(0x1a6280);
  auto ch = [&](float w, float d, float c, float h, const Mat& m, float x, float y, float z) { rbx(g, w, h, d, m, x, y + h / 2, z, std::min(c * .5f, std::min(w, d) * .2f)); };
  auto hexB = [&](float x, float y, float z, float r, float h, const Mat& m) { g.cy(r, h, m, x, y, z, 0, 0, 0, 6); };
  auto push = [&](float x, float y, float z, float rx, float ry) { const glm::mat4 k = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(x, y, z)) * glm::rotate(glm::mat4(1), ry, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), rx, glm::vec3(1, 0, 0)); return k; };
  // --- base: the yellow plinth, the steel frame round the dark well, four hex bolts
  ch(.74f, .74f, .07f, .07f, Y, 0, 0, 0);
  for (auto [w, d, x, z] : {std::tuple{.66f, .12f, 0.f, -.27f}, {.66f, .12f, 0.f, .27f}, {.12f, .42f, -.27f, 0.f}, {.12f, .42f, .27f, 0.f}}) ch(w, d, .025f, .15f, G, x, .07f, z);
  g.bx(.42f, .01f, .42f, WELL, 0, .2f, 0);
  for (auto [x, z] : {std::pair{-.27f, -.27f}, {.27f, -.27f}, {-.27f, .27f}, {.27f, .27f}}) hexB(x, .235f, z, .026f, .035f, BOLT);
  // --- the four walls, each about its bottom hinge: flat = a foot on the ground, up = a side of the box
  for (int i = 0; i < 4; i++) { const float a = (i & 1) ? .42f : .36f, k = liftEb(liftPh(u, a, a + .24f));
    const glm::mat4 k0 = push(0, 0, 0, 0, i * HP); const glm::mat4 k1 = push(0, .02f, .37f, -HP * (1 - k), 0); const float W = .68f, h = .12f;
    ch(W, Lf, .05f, h, Y, 0, 0, Lf / 2);
    for (float x : {-W / 2 + .06f, W / 2 - .06f}) ch(.12f, Lf + .02f, .03f, h + .02f, G, x, -.005f, Lf / 2);
    ch(.24f, .12f, .03f, .03f, G, 0, h, Lf * .42f); g.bx(.18f, .01f, .03f, DK, 0, h + .03f, Lf * .42f);
    g.bx(.3f, .025f, .012f, BLUE, 0, h * .55f, Lf + .006f); g.bx(.16f, .035f, .07f, G, 0, .04f, Lf + .03f);
    for (float x : {-.19f, .19f}) hexB(x, -.005f, Lf * .42f, .03f, .012f, G);
    for (int j = 0; j < 2; j++) { const float x = j ? .19f : -.19f; ch(.085f, .085f, .02f, .035f, G, x, h, Lf * .72f);
      const float pa = .72f + (i * 2 + j) * .028f, pk = liftPh(u, pa, pa + .08f), py = h + .035f + drive * (1 - pk * pk);   // the bolt goes down into the nut
      g.cy(.033f, post, DK, x, py + .03f - post / 2, Lf * .72f, 0, 0, 0, 6); ch(.075f, .075f, .018f, .04f, BOLT, x, py, Lf * .72f); }
    g.M = k1; g.M = k0; }
  // --- the deck's height now, and the telescopic column under it
  const float cy0 = .04f + Lf + .28f, hy = cy0 + (hm - cy0) * liftEo(liftPh(u, 0, .2f));
  { const float yA = .21f, yB = hy - .25f, Lc = std::max(.05f, yB - yA), seg = Lc / 4;
    for (int i = 0; i < 4; i++) { const float r = .17f - i * .022f, b0 = yA + i * seg - (i ? .03f : 0), t = yA + (i + 1) * seg + (i < 3 ? .03f : .02f);
      g.cy(r, std::max(.01f, t - b0), COL, 0, (b0 + t) / 2, 0, 0, 0, 0, 8, 3.14159265f / 8);
      if (i < 3) g.cy(r + .008f, .03f, DK, 0, yA + (i + 1) * seg + .01f, 0, 0, 0, 0, 8, 3.14159265f / 8); } }
  // --- the deck: its top surface at hy, the same on all four sides; a clamp on each edge swings from hanging down to straight out
  { const glm::mat4 kd = push(0, hy, 0, 0, 0);
    ch(D * .82f, D * .82f, .06f, .07f, DK, 0, -.26f, 0); ch(D, D, .09f, .07f, Y, 0, -.19f, 0); ch(D + .12f, D + .12f, .11f, .12f, G, 0, -.12f, 0);
    const float sq = D * .69f; g.bx(sq, .004f, sq, BLUED, 0, .001f, 0);
    for (auto [w, d, x, z] : {std::tuple{sq, .035f, 0.f, -sq / 2 + .018f}, {sq, .035f, 0.f, sq / 2 - .018f}, {.035f, sq, -sq / 2 + .018f, 0.f}, {.035f, sq, sq / 2 - .018f, 0.f}}) g.bx(w, .006f, d, BLUE, x, .003f, z);
    g.bx(sq * .83f, .006f, sq * .83f, LT, 0, .004f, 0);
    for (int i = 0; i < 4; i++) { const glm::mat4 kt = push(0, 0, 0, 0, i * HP);
      for (float x : {-.1f, .1f}) g.bx(.04f, .065f, .025f, Y, x, -.155f, D / 2 + .065f);
      g.bx(.4f, .03f, .012f, BLUE, 0, -.07f, D / 2 + .065f);
      const float k = liftEb(liftPh(u, .12f + (i & 1) * .05f, .36f + (i & 1) * .05f)); const glm::mat4 kh = push(0, -.08f, D / 2 + .05f, HP * (1 - k), 0);
      g.cy(.025f, .5f, DK, 0, 0, .02f, 0, 0, HP, 10);
      ch(.5f, Wl * .75f, .05f, .1f, Y, 0, -.06f, Wl * .5f); for (float x : {-.21f, .21f}) ch(.12f, Wl * .85f, .04f, .11f, G, x, -.065f, Wl * .55f);
      g.bx(.2f, .012f, Wl * .55f, YD, 0, .045f, Wl * .5f); g.bx(.16f, .025f, .015f, BLUE, 0, -.005f, Wl * .88f); for (float x : {-.12f, .12f}) hexB(x, .045f, Wl * .5f, .018f, .03f, BOLT);
      g.M = kh; g.M = kt; }
    g.M = kd; }
}
// electricity (the original's elModel): generator, solar panels, wind turbine, water wheel, batteries, pressure pad, lamps, siren
void elec(B& g, int m) {
  const Mat frame = PHM(0x3a3d42), red = PHM(0xc4561c), rub = PHM(0x1b1c1e), steel = PHM(0xaeb4ba), white = PHM(0xe8eaee), blue = PHM(0x1a2a5a), glassW = BASIC(0xfff2c8), glassR = BASIC(0xff3020), wood = PHM(0x7a5530), led = BASIC(0x3cff5a), yel = PHM(0xe8b21e);
  switch (m) {
    case 636: { const float h = .75f;   // generator: open frame, fuel tank, finned engine, muffler, wheels, panel
      for (auto [x, z] : {std::pair{-.44f, -.34f}, {.44f, -.34f}, {-.44f, .34f}, {.44f, .34f}}) g.bx(.05f, h * .9f, .05f, frame, x, h * .45f, z);
      for (float z : {-.34f, .34f}) g.bx(.93f, .05f, .05f, frame, 0, h * .9f, z); for (float x : {-.44f, .44f}) g.bx(.05f, .05f, .73f, frame, x, h * .9f, 0); g.bx(.93f, .05f, .73f, frame, 0, .06f, 0);
      g.bx(.62f, .2f, .42f, red, .05f, h * .78f, 0); g.cy(.05f, .05f, rub, .24f, h * .78f + .12f, 0); g.bx(.42f, .26f, .34f, PHM(0x55595f), -.08f, .28f, 0);
      for (int i = 0; i < 5; i++) g.bx(.44f, .015f, .36f, PHM(0x6c7076), -.08f, .18f + i * .05f, 0);
      g.cy(.12f, .32f, PHM(0x2a2c30), .28f, .3f, .02f, 1.5707963f); for (float x : {-.36f, .36f}) g.cy(.09f, .06f, rub, x, .09f, .38f, 0, 0, 1.5707963f);
      g.bx(.36f, .3f, .14f, frame, .18f, .33f, -.43f); g.bx(.04f, .04f, .02f, led, .05f, .28f, -.505f); break; }
    case 637: case 638: { const float h = m == 638 ? .3f : .45f; for (float x : {-.4f, .4f}) { g.bx(.04f, h * .7f, .04f, frame, x, h * .35f, .25f); g.bx(.04f, h * .35f, .04f, frame, x, h * .17f, -.25f); }
      const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(0, h * .62f, 0)) * glm::rotate(glm::mat4(1), -.5f, glm::vec3(1, 0, 0));
      g.bx(.98f, .03f, .98f, blue, 0, 0, 0); g.bx(1, .025f, 1, frame, 0, -.012f, 0); const int n = m == 638 ? 8 : 5;
      for (int i = 1; i < n; i++) { g.bx(.006f, .032f, .98f, PHM(0xcfd6e0), -.49f + i * .98f / n, 0, 0); g.bx(.98f, .032f, .006f, PHM(0xcfd6e0), 0, 0, -.49f + i * .98f / n); } g.M = keep;
      g.bx(.26f, .16f, .1f, frame, 0, .09f, -.45f); break; }
    case 639: { const float h = 3; if (drawFixed()) { g.cy(.06f, h - .3f, white, 0, (h - .3f) / 2, 0, 0, 0, 0, 10); g.bx(.5f, .1f, .5f, frame, 0, .05f, 0); g.bx(.3f, .4f, .5f, frame, 0, .2f, -.25f);
      g.bx(.16f, .16f, .42f, white, 0, h - .25f, 0); g.bx(.02f, .22f, .26f, white, 0, h - .19f, .32f); }
      if (drawRotor()) for (int i = 0; i < 3; i++) { const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(0, h - .25f, -.24f)) * glm::rotate(glm::mat4(1), i * 2.0943951f + .3f + g_ang, glm::vec3(0, 0, 1));
        g.bx(.07f, 1.1f, .015f, white, 0, .58f, 0); g.bx(.07f, .08f, .017f, PHM(0xc0262b), 0, 1.1f, 0); g.M = keep; } break; }
    case 640: { if (drawRotor()) for (int i = 0; i < 10; i++) { const float a = i / 10.f * 6.2831853f + g_ang; g.bx(.2f, .03f, .14f, wood, 0, .5f + std::cos(a) * .45f, std::sin(a) * .45f, -a, 0, 0); g.bx(.02f, .84f, .02f, wood, 0, .5f, 0, a, 0, 0); }
      if (drawFixed()) { for (float x : {-.2f, .2f}) g.bx(.05f, .55f, .05f, frame, x, .27f, 0); g.cy(.03f, .5f, steel, 0, .5f, 0, 0, 0, 1.5707963f, 8); g.bx(.26f, .22f, .2f, frame, .34f, .11f, -.4f); } break; }
    case 642: case 643: case 644: { const Mat c = PHM(m == 642 ? 0x2c6e3a : m == 643 ? 0x2c5a8a : 0x8a2c2c); g.bx(.9f, .78f, .98f, c, 0, .39f, 0); g.bx(.94f, .08f, .99f, frame, 0, .82f, 0); g.bx(.94f, .06f, .99f, frame, 0, .03f, 0);
      g.cy(.09f, .1f, PHM(0xc0262b), -.25f, .9f, 0); g.cy(.09f, .1f, rub, .25f, .9f, 0); g.bx(.1f, .02f, .03f, white, -.25f, .96f, 0); g.bx(.03f, .02f, .1f, white, -.25f, .96f, 0); g.bx(.1f, .02f, .03f, white, .25f, .96f, 0);
      g.bx(.7f, .42f, .01f, PHM(0x1a1c20), 0, .42f, -.495f); g.bx(.5f, .06f, .012f, led, 0, .5f, -.5f); break; }
    case 658: { const float h = .06f; g.bx(.98f, h, .98f, yel, 0, h / 2, 0); g.bx(.86f, h * .4f, .86f, PHM(0x8a8f96), 0, h + .001f, 0);
      for (int i = -4; i <= 4; i++) { g.bx(.06f, h * .2f, .05f, PHM(0x222222), i * .11f, h * 1.01f, -.47f); g.bx(.06f, h * .2f, .05f, PHM(0x222222), i * .11f, h * 1.01f, .47f); } break; }
    case 665: { const float h = .3f; g.bx(.7f, .05f, .7f, white, 0, h - .025f, 0); g.bx(.2f, .06f, .98f, frame, 0, h - .06f, 0); g.dome(.32f, glassW, {0, h - .05f, 0}, {1, -.6f, 1}); break; }
    case 666: { g.bx(.5f, .7f, .1f, frame, 0, .5f, .44f); g.cy(.06f, .2f, frame, 0, .5f, .32f, 1.5707963f, 0, 0, 10); g.dome(.16f, glassW, {0, .5f, .18f}, {1, 1, 1}); g.dome(.16f, glassW, {0, .5f, .18f}, {1, -1, 1}); break; }
    case 667: { g.cy(.3f, .18f, frame, 0, .09f, 0, 0, 0, 0, 16); g.bx(.2f, .36f, .16f, frame, 0, .18f, .42f); const Mat amb = BASIC(0xff8a20); g.cy(.25f, .36f, amb, 0, .36f, 0, 0, 0, 0, 16); g.dome(.24f, amb, {0, .54f, 0}, {1, 1, 1}); break; }
    case 668: { g.cy(.3f, .12f, frame, 0, .06f, 0, 0, 0, 0, 16); g.bx(.2f, .26f, .2f, frame, 0, .13f, .4f); g.bx(.06f, .55f, .06f, frame, -.33f, .4f, 0); g.bx(.06f, .55f, .06f, frame, .33f, .4f, 0);
      const glm::mat4 keep = g.M; g.M = g.M * glm::translate(glm::mat4(1), glm::vec3(0, .7f, 0)) * glm::rotate(glm::mat4(1), -.25f, glm::vec3(1, 0, 0));
      g.cy(.28f, .46f, frame, 0, 0, 0, 1.5707963f, 0, 0, 18); g.cy(.3f, .04f, steel, 0, 0, -.23f, 1.5707963f, 0, 0, 18); g.cy(.26f, .01f, BASIC(0xf4f8ff), 0, 0, -.25f, 1.5707963f, 0, 0, 18); g.bx(.4f, .04f, .04f, steel, 0, .3f, .05f); g.M = keep; break; }
    case 669: { g.bx(.7f, .16f, .7f, frame, 0, .08f, 0); g.bx(.2f, .36f, .16f, frame, 0, .18f, .42f); g.dome(.22f, glassR, {0, .16f, .12f}, {1, 1, 1}); g.cy(.12f, .36f, PHM(0xd8d8d8), 0, .4f, -.12f, -1.2f, 0, 0, 16); break; }
  }
}
bool elecModel(int m) { return m == 636 || m == 637 || m == 638 || m == 639 || m == 640 || m == 642 || m == 643 || m == 644 || m == 658 || (m >= 665 && m <= 669); }
// devices with their own pictures (electricity, the boat's helm, the jet engine ...): a block of their pictures, a little inset
void textured(B& g, int m) { Mat t0 = tileMat(m, 1, 1, 0), t1 = tileMat(m, 1, 1, 1);   // the sides and the top
  g.bx(.98f, .98f, .98f, t1, 0, .49f, 0); g.bx(.985f, .01f, .985f, t0, 0, .985f, 0); }
}  // namespace

void buildModelAtPose(CpuPart& out, int m, const glm::mat4& M, float e, float pose) { g_pose = pose; buildModelAt(out, m, M, e, 0); g_pose = 0; }
void buildLiftAt(CpuPart& out, const glm::mat4& M, float height, float u) { g_liftH = height; g_liftU = u; buildModelAt(out, ids::LIFT, M, 1.f, 0); g_liftU = 1; }
bool hasRotor(int m) { return m == 14 || m == 31 || m == 32 || m == 639 || m == 640; }
void buildModelPart(CpuPart& out, const Block& b, int part, float ang) { g_part = part; g_ang = ang; buildModel(out, b, 0); g_part = 0; g_ang = 0; }
// every block of the original's model kind (k 2) has its own model; rails are the trains' tracks (train.inc), a bed's / big chest's other half draws nothing
// how big a model block is placed (the original's FIXED_SIZE, in 20 cm cells): the electricity's devices have their own sizes, the rest a metre
int modelSize(int m, int* sy) {
  int s = 5, h = 0;
  switch (m) { case 636: case 643: case 662: case 668: case 672: s = 3; break; case 641: case 642: case 665: s = 2; break; case 638: s = 10; break; case 639: s = 5; h = 15; break; case 658: s = 5; h = 1; break; case 46: s = 1; h = 2; break; case 47: s = 1; h = 3; break; case 48: s = 1; h = 1; break;
    default: if ((m >= 645 && m <= 657) || (m >= 659 && m <= 661) || m == 663 || m == 664 || m == 666 || m == 667 || m == 669 || m == 671) s = 1; }
  if (sy) *sy = h ? h : s; return s;
}
bool hasModel(int m) { if (m <= 0 || m >= NMATS) return false; if (m == 89 || m == 90 || m == 712 || m == ids::CHESTBX) return false; return MATS[m].k == 2 && (MATS[m].has & 1); }

void buildModel(CpuPart& out, const Block& b, float lidA) {
  if (b.m == ids::LIFT) g_liftH = (b.sy ? b.sy : b.s) * (float)C;   // the deck at the top of its block
  const float e = b.s * (float)C; const int fx = footX(b), fz = footZ(b);   // its centre: the middle of its footprint (a long part's too)
  glm::mat4 M = glm::translate(glm::mat4(1), relA(glm::dvec3((b.x + fx / 2.0) * C, b.y * C, (b.z + fz / 2.0) * C)));   // relative to the render anchor
  M = glm::rotate(M, (b.r & 3) * 1.5707963f, glm::vec3(0, 1, 0));
  buildModelAt(out, b.m, M, e, lidA); g_liftH = 1.f;
}
void buildModelAt(CpuPart& out, int m, const glm::mat4& M0, float e, float lidA) {
  g_unit = e; const glm::mat4 M = glm::scale(M0, glm::vec3(e)); B g{out, M}; Block b{}; b.m = m;
  if (b.m == ids::CRAFT) table(g); else if (b.m == ids::FURN) furnace(g); else if (b.m == ids::OVEN) oven(g);
  else if (b.m == ids::CHEST || b.m == ids::CHESTB) chest(g, b.m == ids::CHESTB, lidA);
  else if (b.m == 12) seat(g); else if (b.m == 13) tire(g, 0); else if (b.m == 136) tire(g, 1); else if (b.m == 137) tire(g, 2);
  else if (b.m == 14 || b.m == 31 || b.m == 32) propeller(g, b.m == 14 ? 0 : b.m == 31 ? 1 : 2);
  else if ((b.m >= 33 && b.m <= 37) || b.m == 49) engine(g, b.m); else if (b.m >= 99 && b.m <= 104) emotor(g, b.m);
  else if (b.m == 46 || b.m == 47) suspension(g, b.m); else if (b.m == 48) steeringHinge(g); else if (b.m >= 51 && b.m <= 54) door(g, b.m, lidA);
  else if (b.m == ids::BED) bed(g); else if (b.m == 715) gunBench(g); else if (b.m == 718) hub(g); else if (b.m == 91) trainWheel(g); else if (b.m == ids::LIFT) lift(g);
  else if (elecModel(b.m)) elec(g, b.m);
  else if (MATS[b.m].has & 2) textured(g, b.m);
  else g.bx(.8f, .8f, .8f, PHM(0x7c8288), 0, .4f, 0);   // an engine part ...: a plain grey block
}
}  // namespace blocki
