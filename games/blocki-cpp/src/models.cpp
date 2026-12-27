// BLOCK I (C++): the blocks with their own model, built like the original's (game.js: tableBaked, furnaceBaked, ovenBaked,
// chestParts): boxes, cylinders and a dome in metres around the block's bottom centre, turned by its facing (r x 90°).
#include "models.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include "mats_data.h"

namespace blocki {

namespace {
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
}  // namespace

bool hasModel(int m) { return m == ids::CRAFT || m == ids::FURN || m == ids::OVEN || m == ids::CHEST || m == ids::CHESTB; }

void buildModel(CpuPart& out, const Block& b, float lidA) {
  const float e = b.s * (float)C;
  glm::mat4 M = glm::translate(glm::mat4(1), relA(glm::dvec3(b.x * C + e / 2.0, b.y * C, b.z * C + e / 2.0)));   // relative to the render anchor
  M = glm::rotate(M, (b.r & 3) * 1.5707963f, glm::vec3(0, 1, 0)); M = glm::scale(M, glm::vec3(e));
  B g{out, M};
  if (b.m == ids::CRAFT) table(g); else if (b.m == ids::FURN) furnace(g); else if (b.m == ids::OVEN) oven(g);
  else if (b.m == ids::CHEST || b.m == ids::CHESTB) chest(g, b.m == ids::CHESTB, lidA);
}
}  // namespace blocki
