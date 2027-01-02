#include "store.h"
#include "tex.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

namespace tlr {
namespace { glm::vec3 rgb(uint32_t c) { return glm::vec3((c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f); } }

pge::MeshData& Store::md(int lk) {
  if ((int)batchOf_.size() <= lk) batchOf_.resize(lk + 1, -1);
  if (batchOf_[lk] < 0) { batchOf_[lk] = (int)batches_.size(); batches_.push_back(Batch{lk, {}, {}}); }
  return batches_[batchOf_[lk]].md; }
// a box: texture coordinates in metres (the material's picture repeats by its own size)
void Store::box(int lk, glm::vec3 c, glm::vec3 s, float ry) {
  pge::MeshData& m = md(lk); glm::mat4 M = glm::translate(glm::mat4(1), c); if (ry) M = glm::rotate(M, ry, {0, 1, 0});
  const glm::mat3 N = glm::mat3(M); const glm::vec3 h = s * .5f;
  static const int F[6][4] = {{1, 5, 7, 3}, {4, 0, 2, 6}, {2, 3, 7, 6}, {4, 5, 1, 0}, {5, 4, 6, 7}, {0, 1, 3, 2}};
  static const glm::vec3 NN[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  auto corner = [&](int i) { return glm::vec3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z); };
  for (int f = 0; f < 6; f++) { const unsigned b = (unsigned)m.v.size(); const glm::vec3 n = glm::normalize(N * NN[f]);
    for (int k = 0; k < 4; k++) { const glm::vec3 lp = corner(F[f][k]); glm::vec2 uv;
      if (f < 2) uv = {lp.z * (f == 0 ? -1 : 1), lp.y}; else if (f < 4) uv = {lp.x, lp.z}; else uv = {lp.x * (f == 4 ? 1 : -1), lp.y};
      m.v.push_back({glm::vec3(M * glm::vec4(lp, 1)), n, uv + glm::vec2(c.x + c.z, c.y) * .37f}); }
    for (unsigned i : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(b + i); } }
// a flat panel w × h facing +z before turning (ry about y, then rx about x); its picture fills it once
void Store::quad(int lk, glm::vec3 c, float w, float h, float ry, float rx) {
  pge::MeshData& m = md(lk); glm::mat4 M = glm::rotate(glm::translate(glm::mat4(1), c), ry, {0, 1, 0}); if (rx) M = glm::rotate(M, rx, {1, 0, 0});
  const glm::vec3 n = glm::normalize(glm::mat3(M) * glm::vec3(0, 0, 1)); const unsigned b = (unsigned)m.v.size();
  const glm::vec2 P[4] = {{-w / 2, -h / 2}, {w / 2, -h / 2}, {w / 2, h / 2}, {-w / 2, h / 2}};
  for (int k = 0; k < 4; k++) m.v.push_back({glm::vec3(M * glm::vec4(P[k].x, P[k].y, 0, 1)), n, glm::vec2(k == 1 || k == 2 ? 1 : 0, k >= 2 ? 0 : 1)});
  for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) m.i.push_back(b + i); }
void Store::cyl(int lk, glm::vec3 c, float r, float h, int seg) {
  pge::MeshData& m = md(lk); const unsigned b = (unsigned)m.v.size();
  for (int i = 0; i <= seg; i++) { const float a = i * 6.2831853f / seg, ca = std::cos(a), sa = std::sin(a); const glm::vec3 n(ca, 0, sa);
    m.v.push_back({c + glm::vec3(ca * r, -h / 2, sa * r), n, {a * r, 0}}); m.v.push_back({c + glm::vec3(ca * r, h / 2, sa * r), n, {a * r, h}}); }
  for (int i = 0; i < seg; i++) { const unsigned a = b + i * 2; for (unsigned k : {a, a + 1, a + 3, a, a + 3, a + 2}) m.i.push_back(k); }
  const unsigned cb = (unsigned)m.v.size(); m.v.push_back({c + glm::vec3(0, h / 2, 0), {0, 1, 0}, {0, 0}});
  for (int i = 0; i <= seg; i++) { const float a = i * 6.2831853f / seg; m.v.push_back({c + glm::vec3(std::cos(a) * r, h / 2, std::sin(a) * r), {0, 1, 0}, {std::cos(a) * r, std::sin(a) * r}}); }
  for (int i = 0; i < seg; i++) { m.i.push_back(cb); m.i.push_back(cb + 2 + i); m.i.push_back(cb + 1 + i); } }
void Store::wall(int lk, float x0, float z0, float x1, float z1, float y0, float y1) {
  const bool alongX = std::fabs(x1 - x0) > std::fabs(z1 - z0);
  const glm::vec3 c((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), s = alongX ? glm::vec3(std::fabs(x1 - x0), y1 - y0, .2f) : glm::vec3(.2f, y1 - y0, std::fabs(z1 - z0));
  box(lk, c, s); col(c.x - s.x / 2, c.x + s.x / 2, y0, y1, c.z - s.z / 2, c.z + s.z / 2); }
int Store::door(glm::vec3 hinge, float w, float h, int axis, const std::string& name, int kind) {
  Door d; d.hinge = hinge; d.width = w; d.height = h; d.axis = axis; d.name = name; d.kind = kind; d.glass = kind == 3;
  if (axis == 0) col(hinge.x - .04f, hinge.x + .04f, hinge.y, hinge.y + h, std::min(hinge.z, hinge.z + w), std::max(hinge.z, hinge.z + w)); else col(std::min(hinge.x, hinge.x + w), std::max(hinge.x, hinge.x + w), hinge.y, hinge.y + h, hinge.z - .04f, hinge.z + .04f);
  cols_.back().door = (int)doors.size(); d.col = (int)cols_.size() - 1; doors.push_back(d); return (int)doors.size() - 1; }
bool Store::groupOn(int g) const { if (g == 0 || g == 2 || g == 5) return power; if (g == 1) return power && front; if (g == 3) return !power; return true; }

void Store::build() {
  looks_.clear(); batches_.clear(); batchOf_.clear(); cols_.clear(); lamps_.clear(); doors.clear(); spots.clear();
  auto T = [&](int m, glm::vec3 col = glm::vec3(1)) { Look l; l.mat = m; l.color = col; return look(l); };
  auto C = [&](glm::vec3 col, float rough, float metal = 0) { Look l; l.color = col; l.rough = rough; l.metal = metal; return look(l); };
  auto E = [&](glm::vec3 col, float k, int g) { Look l; l.color = glm::vec3(.03f); l.emissive = col; l.emK = k; l.rough = .4f; l.group = g; return look(l); };
  auto S = [&](unsigned tex, float k, int g) { Look l; l.color = glm::vec3(.03f); l.emissive = glm::vec3(1); l.emK = k; l.tex = tex; l.group = g; return look(l); };
  L_tile = T(M_TILE_SHOP, glm::vec3(.95f, .95f, .92f)); L_conc = T(M_CONCRETE, glm::vec3(.75f)); L_asph = T(M_CONCRETE, glm::vec3(.16f, .16f, .17f)); L_wall = T(M_PLASTER, glm::vec3(.92f, .9f, .84f)); L_wallDark = T(M_PLASTER, glm::vec3(.45f, .45f, .43f));
  L_ceil = T(M_CEIL); L_steel = T(M_STEEL); L_alu = T(M_ALU); L_wood = T(M_WOOD, glm::vec3(.75f, .62f, .5f)); L_paper = T(M_PAPER); L_box = T(M_PAPER, glm::vec3(.62f, .45f, .28f)); L_sand = T(M_SOIL, glm::vec3(.5f, .42f, .32f));
  { Look l; l.color = glm::vec3(.62f, .72f, .70f); l.opacity = .14f; l.blend = true; l.rough = .08f; l.cast = false; L_glass = look(l); }
  { Look l; l.color = glm::vec3(.5f, .52f, .5f); l.metal = .85f; l.rough = .14f; L_mirror = look(l); }
  { Look l; l.color = glm::vec3(.05f, .06f, .07f); l.opacity = .55f; l.blend = true; l.rough = .05f; l.cast = false; L_carGlass = look(l); }
  L_dark = C(glm::vec3(.03f), .5f); L_white = C(glm::vec3(.85f), .35f); L_red = C(glm::vec3(.55f, .05f, .04f), .45f); L_line = C(glm::vec3(.8f, .78f, .7f), .7f); L_car = C(glm::vec3(.35f, .36f, .4f), .25f, .6f);
  L_canopy = C(glm::vec3(.82f, .82f, .8f), .4f, .2f); L_green = C(glm::vec3(.08f, .35f, .2f), .5f);
  L_panel0 = E(glm::vec3(1, .97f, .92f), 3.5f, 0); L_panel2 = E(glm::vec3(1, .95f, .85f), 2.5f, 2); L_fridgeIn = E(glm::vec3(.78f, .9f, 1), 1.6f, 5); L_canopyLit = E(glm::vec3(1, .98f, .94f), 3.f, 1);
  L_emerg = E(glm::vec3(1, .15f, .1f), 4, 3); L_screen = E(glm::vec3(.35f, .6f, .45f), 1.2f, 0);
  L_sign = S(texSign("بقالة الواحة 24", 0xffffff, 0x0c6b3a, 1024, 160), 2.2f, 1);
  for (int i = 0; i < 5; i++) L_fnum[i] = S(texSign(std::to_string(i + 1), i == 3 ? 0xff5040 : 0xffffff, 0x101418, 128, 128), 1.6f, 5);
  for (int k = 0; k < 3; k++) { Look l; l.tex = texProducts(1, 11 + k * 37); l.rough = .65f; L_prod[k] = look(l); }
  { Look l; l.tex = texSign("قواعد الوردية", 0x101010, 0xf2efe6, 512, 96); l.rough = .8f; L_rules = look(l); }

  // ---------------------------------------------------------------- floors and ceilings
  box(L_tile, {0, -.05f, 0}, {16, .1f, 12}); box(L_conc, {0, -.05f, -9}, {16, .1f, 6});
  box(L_conc, {0, -.06f, 7.5f}, {20, .1f, 3}); box(L_asph, {0, -.08f, 16}, {48, .1f, 14}); box(L_asph, {0, -.09f, 26}, {60, .1f, 6}); box(L_sand, {0, -.12f, 10}, {80, .1f, 60});
  for (int i = -3; i <= 3; i++) box(L_line, {i * 3.2f, -.02f, 14}, {.12f, .01f, 4.5f});   // the car park's lines
  for (int i = -6; i <= 6; i++) box(L_line, {i * 6.f, -.03f, 26}, {2.5f, .01f, .15f});    // the road's middle line
  box(L_ceil, {0, SH + .05f, 0}, {16, .1f, 12}); box(L_ceil, {0, SH + .05f, -9}, {16, .1f, 6});
  box(L_wallDark, {0, SH + .4f, 6.05f}, {16.4f, .8f, .3f}); box(L_wallDark, {0, SH + .6f, 0}, {16.4f, .1f, 12.4f});   // the roof's edge
  // ---------------------------------------------------------------- the outer walls, the glass front
  wall(L_wall, -8, -12, -8, 6); wall(L_wall, 8, -6, 8, 6);
  wall(L_wall, 8, -12, 8, -7.55f); wall(L_wall, 8, -6.45f, 8, -6); box(L_wall, {8, 2.6f, -7}, {.2f, 1.2f, 1.1f});   // the back door's opening
  wall(L_wall, -8, -12, 8, -12);
  for (float x0 : {-8.f, 1.25f}) { const float x1 = x0 < 0 ? -1.25f : 8; box(L_conc, {(x0 + x1) / 2, .25f, 6}, {x1 - x0, .5f, .25f}); box(L_glass, {(x0 + x1) / 2, 1.75f, 6}, {x1 - x0, 2.5f, .04f}); col(x0, x1, 0, SH, 5.9f, 6.1f);
    for (float x = x0; x <= x1 + .01f; x += (x1 - x0) / 3) box(L_alu, {x, 1.6f, 6}, {.08f, 3.2f, .12f}); }
  box(L_wallDark, {0, 3.0f, 6}, {16, .4f, .25f});
  // the back wall (the staff door in it) and the corridor's wall (the storage, the electrical room, the toilet)
  wall(L_wall, -8, -6, 5.2f, -6); wall(L_wall, 6.2f, -6, 8, -6); box(L_wall, {5.7f, 2.7f, -6}, {1, 1, .2f});
  wall(L_wall, -8, -7.8f, -4, -7.8f); wall(L_wall, -3, -7.8f, -.6f, -7.8f); wall(L_wall, .4f, -7.8f, 2.5f, -7.8f); wall(L_wall, 3.5f, -7.8f, 8, -7.8f);
  for (float x : {-3.5f, -.1f, 3.f}) box(L_wall, {x, 2.7f, -7.8f}, {1, 1, .2f});
  wall(L_wall, -2, -12, -2, -7.8f); wall(L_wall, 1.5f, -12, 1.5f, -7.8f);
  dStaff = door({5.2f, 0, -6}, 1.f, 2.2f, 1, "باب الموظفين", 4);
  dStorage = door({-4, 0, -7.8f}, 1.f, 2.2f, 1, "المخزن", 1);
  door({-.6f, 0, -7.8f}, 1.f, 2.2f, 1, "غرفة الكهرباء", 0); door({2.5f, 0, -7.8f}, 1.f, 2.2f, 1, "الحمّام", 0);
  dBack = door({8, 0, -7.5f}, 1.f, 2.2f, 0, "الباب الخلفي", 2); doors[dBack].locked = true;
  // ---------------------------------------------------------------- the counter, the register, the phone, the monitor, the rules
  box(L_wood, {3.8f, .5f, 2}, {.8f, 1, 6}); box(L_steel, {3.75f, 1.03f, 2}, {.95f, .06f, 6.05f}); col(3.35f, 4.25f, 0, 1.1f, -1, 5);
  box(L_green, {3.38f, .55f, 2}, {.04f, .7f, 5.6f});
  box(L_dark, {3.85f, 1.15f, .8f}, {.42f, .18f, .44f}); box(L_dark, {3.98f, 1.36f, .8f}, {.06f, .22f, .3f}); quad(L_screen, {4.02f, 1.36f, .8f}, .26f, .18f, 1.5707963f);   // the register
  box(L_white, {3.9f, 1.1f, 3.2f}, {.26f, .08f, .2f}); box(L_white, {3.9f, 1.17f, 3.2f}, {.08f, .06f, .24f});   // the phone
  box(L_dark, {3.92f, 1.32f, -.35f}, {.14f, .4f, .56f}); quad(L_screen, {4.0f, 1.34f, -.35f}, .48f, .32f, 1.5707963f);   // the cameras' monitor
  box(L_wood, {7.75f, 1.1f, 4}, {.5f, 2.2f, 3}); col(7.5f, 8, 0, 2.2f, 2.5f, 5.5f); for (int r = 0; r < 4; r++) for (int k = 0; k < 3; k++) quad(L_prod[(r + k) % 3], {7.49f, .45f + r * .48f, 2.5f + k + .5f}, .98f, .42f, -1.5707963f);   // the wall behind: cigarettes, cards
  quad(L_paper, {7.88f, 1.55f, 1.1f}, .62f, .86f, -1.5707963f); quad(L_rules, {7.87f, 1.9f, 1.1f}, .56f, .1f, -1.5707963f);
  for (int i = 0; i < 13; i++) box(L_dark, {7.87f, 1.8f - i * .05f, 1.1f + .02f * (i % 3)}, {.005f, .012f, .44f - (i % 4) * .05f});   // its lines (read it close, with E)
  box(L_white, {7.87f, 1.3f, -.35f}, {.03f, .16f, .1f}); box(L_red, {7.85f, 1.32f, -.35f}, {.03f, .05f, .03f});   // the storefront's switch
  spots.push_back({{3.9f, 1.2f, .8f}, "الكاشير"}); spots.push_back({{3.9f, 1.15f, 3.2f}, "التلفون"}); spots.push_back({{3.95f, 1.34f, -.35f}, "شاشة الكاميرات"});
  spots.push_back({{7.85f, 1.55f, 1.1f}, "ورقة القواعد"}); spots.push_back({{7.85f, 1.3f, -.35f}, "نور الواجهة"}); spots.push_back({{0, 1.4f, -11.85f}, "قاطع الكهرباء"});
  // ---------------------------------------------------------------- the shelves: three aisles, products on both sides
  for (float x : {-5.2f, -2.6f, 0.f}) { box(L_alu, {x, .85f, -.5f}, {.9f, 1.7f, 6}); col(x - .45f, x + .45f, 0, 1.7f, -3.5f, 2.5f);
    for (int r = 0; r < 4; r++) for (int k = 0; k < 5; k++) { const float z = -3.5f + 1.18f * (k + .5f); quad(L_prod[(r + k) % 3], {x + .462f, .3f + r * .4f, z}, 1.17f, .36f, 1.5707963f); quad(L_prod[(r + k + 1) % 3], {x - .462f, .3f + r * .4f, z}, 1.17f, .36f, -1.5707963f); }
    for (int r = 0; r < 4; r++) { quad(L_prod[r % 3], {x, .3f + r * .4f, 2.505f}, .85f, .36f, 0); quad(L_prod[(r + 2) % 3], {x, .3f + r * .4f, -3.505f}, .85f, .36f, 3.1415926f); } }
  box(L_alu, {-5.5f, .5f, 5.2f}, {3, 1, .6f}); col(-7, -4, 0, 1, 4.9f, 5.5f); for (int k = 0; k < 3; k++) quad(L_prod[k], {-4.5f - k, .6f, 4.895f}, .98f, .7f, 3.1415926f);   // the magazines and the snacks by the window
  // ---------------------------------------------------------------- the fridges: five glass doors along the left wall, lit inside
  for (int i = 0; i < 5; i++) { const float z = -4.6f + i * 1.6f;
    box(L_steel, {-7.95f, 1.1f, z}, {.1f, 2.2f, 1.55f}); box(L_fridgeIn, {-7.89f, 1.15f, z}, {.02f, 1.9f, 1.4f});
    for (float sz : {-.765f, .765f}) box(L_steel, {-7.55f, 1.1f, z + sz}, {.9f, 2.2f, .03f});
    box(L_steel, {-7.55f, .06f, z}, {.9f, .12f, 1.55f}); box(L_steel, {-7.55f, 2.14f, z}, {.9f, .12f, 1.55f});
    for (int r = 0; r < 4 && i != 3; r++) { box(L_alu, {-7.55f, .2f + r * .46f, z}, {.7f, .02f, 1.5f}); quad(L_prod[(i + r) % 3], {-7.45f, .4f + r * .46f, z}, 1.44f, .38f, 1.5707963f); }
    box(L_dark, {-7.5f, 2.35f, z}, {1, .3f, 1.55f}); quad(L_fnum[i], {-6.99f, 2.35f, z}, .26f, .26f, 1.5707963f);
    col(-8, -7.15f, 0, 2.5f, z - .78f, z + .78f); dFridge[i] = door({-7.08f, .1f, z - .72f}, 1.44f, 2.0f, 0, "الثلاجة " + std::to_string(i + 1), 3); }
  box(L_dark, {-7.5f, 2.6f, -1.4f}, {1, .2f, 8.1f});
  // ---------------------------------------------------------------- the back rooms
  for (int k = 0; k < 3; k++) { box(L_steel, {-7.5f, 1.1f, -10 + k * 1.3f}, {.8f, 2.2f, 1.1f}); for (int j = 0; j < 3; j++) box(L_box, {-7.5f, .35f + j * .7f, -10 + k * 1.3f}, {.6f, .5f, .8f}); }
  col(-7.95f, -7.05f, 0, 2.2f, -10.6f, -7.75f);
  box(L_box, {-4.5f, .3f, -11.2f}, {.8f, .6f, .6f}); box(L_box, {-3.6f, .25f, -11.3f}, {.6f, .5f, .5f}); box(L_box, {-4.2f, .85f, -11.2f}, {.5f, .5f, .5f}); col(-5, -3.2f, 0, 1.1f, -11.6f, -10.8f);
  box(L_paper, {-3.f, .9f, -11.85f}, {.4f, .3f, .02f});   // an envelope pinned on the wall (don't)
  box(L_steel, {0, 1.4f, -11.88f}, {.9f, 1.1f, .12f}); box(L_dark, {0, 1.4f, -11.8f}, {.7f, .8f, .04f});   // the breaker
  box(L_white, {3.5f, .4f, -11.5f}, {.45f, .8f, .6f}); box(L_white, {6.5f, .85f, -11.75f}, {.6f, .15f, .4f}); box(L_mirror, {6.5f, 1.6f, -11.88f}, {.5f, .7f, .02f});   // the toilet
  box(L_steel, {5.7f, 1.55f, -7.69f}, {.8f, 1.05f, .02f}); box(L_mirror, {5.7f, 1.55f, -7.675f}, {.72f, .96f, .01f});   // the corridor's mirror, facing the staff door
  // ---------------------------------------------------------------- outside: the canopy, a lamp post, a car, the pumps that no longer work
  box(L_canopy, {0, 4.1f, 10}, {14, .35f, 7}); for (float x : {-6.5f, 6.5f}) { box(L_steel, {x, 2.0f, 12.8f}, {.3f, 4, .3f}); col(x - .15f, x + .15f, 0, 4, 12.65f, 12.95f); }
  for (int i = -1; i <= 1; i++) box(L_canopyLit, {i * 4.f, 3.91f, 10}, {1.6f, .04f, .5f});
  box(L_sign, {0, 3.7f, 6.2f}, {6, .9f, .1f});
  for (float x : {-2.5f, 2.5f}) { box(L_red, {x, .8f, 11}, {.7f, 1.6f, .5f}); box(L_dark, {x, 1.2f, 11.26f}, {.4f, .3f, .02f}); col(x - .35f, x + .35f, 0, 1.6f, 10.75f, 11.25f); }
  box(L_steel, {-11, 3.5f, 15}, {.18f, 7, .18f}); box(L_steel, {-10.4f, 6.9f, 15}, {1.3f, .12f, .3f}); box(L_canopyLit, {-9.9f, 6.82f, 15}, {.5f, .04f, .25f});
  box(L_car, {9, .6f, 14.5f}, {1.8f, .7f, 4.3f}); box(L_carGlass, {9, 1.2f, 14.3f}, {1.6f, .55f, 2.2f}); col(8.1f, 9.9f, 0, 1.5f, 12.35f, 16.65f);
  for (float x : {8.2f, 9.8f}) for (float z : {13.1f, 15.9f}) { box(L_dark, {x, .32f, z}, {.25f, .64f, .64f}); }
  // ---------------------------------------------------------------- the lamps
  auto L = [&](glm::vec3 p, int g, float k, float rng, glm::vec3 c = glm::vec3(1, .97f, .92f), bool sh = false) { Lamp l; l.pos = p; l.group = g; l.intensity = k; l.range = rng; l.color = c; l.shadows = sh; return lamp(l); };
  for (float x : {-5.f, -1.3f, 2.4f}) for (float z : {-3.f, 2.5f}) { box(L_panel0, {x, SH - .02f, z}, {1.2f, .04f, .3f}); L({x, SH - .25f, z}, 0, 5.f, 10, glm::vec3(1, .97f, .92f), x > 0 && z > 0); }
  box(L_panel0, {6, SH - .02f, 2}, {1.2f, .04f, .3f}); L({6, SH - .25f, 2}, 0, 4.f, 8);
  L({-7.3f, 1.6f, -1.4f}, 5, 1.6f, 4, glm::vec3(.75f, .88f, 1));
  for (float x : {-4.f, 4.f}) { box(L_panel2, {x, SH - .02f, -6.9f}, {1, .04f, .25f}); L({x, SH - .25f, -6.9f}, 2, 2.6f, 7); }
  for (glm::vec3 p : {glm::vec3(-5, SH - .2f, -10), glm::vec3(0, SH - .2f, -10), glm::vec3(4.5f, SH - .2f, -10)}) { box(L_panel2, p + glm::vec3(0, .18f, 0), {.8f, .04f, .25f}); L(p, 2, 2.2f, 6); }
  for (glm::vec3 p : {glm::vec3(0, 2.9f, 5.8f), glm::vec3(5.7f, 2.45f, -6.15f), glm::vec3(0, 2.9f, -7.2f), glm::vec3(-3.5f, 2.9f, -10.f)}) { box(L_emerg, p, {.3f, .08f, .08f}); L(p - glm::vec3(0, .1f, 0), 3, 3.5f, 9, glm::vec3(1, .12f, .08f)); }
  for (int i = -1; i <= 1; i++) L({i * 4.f, 3.7f, 10}, 1, 4.f, 10, glm::vec3(1, .98f, .94f), i == 0);
  L({-9.9f, 6.6f, 15}, 4, 9.f, 16, glm::vec3(1, .78f, .5f), true); L({0, 3.3f, 6.5f}, 1, 1.5f, 4, glm::vec3(.5f, 1, .7f));
  for (Batch& b : batches_) { if (b.md.v.empty()) continue; glm::vec3 mn(1e9f), mx(-1e9f); for (auto& v : b.md.v) { mn = glm::min(mn, v.p); mx = glm::max(mx, v.p); }
    b.md.bmin = mn; b.md.bmax = mx; b.gpu = pge::upload(b.md, false, false); b.md = pge::MeshData(); }
  reset(); }

void Store::reset() {
  power = true; front = true; slide = 0; flickerAll = 0; rule14 = false;
  for (Door& d : doors) { d.target = d.open = 0; if (d.kind == 1) d.locked = false; }
  doors[dStorage].target = doors[dStorage].open = .35f; doors[dStorage].sign = 1;   // the storage room: left ajar by whoever was here before you
}

void Store::tick(float t, float dt, bool someoneAtFront) {
  t_ = t; flickerAll = std::max(0.f, flickerAll - dt);
  slide += ((someoneAtFront ? 1.f : 0.f) - slide) * std::min(1.f, dt * 4);
  for (Door& d : doors) { d.open += (d.target - d.open) * std::min(1.f, dt * 4); if (d.col >= 0) cols_[d.col].door = d.open > .25f ? -2 : (int)(&d - doors.data()); }
  for (Lamp& l : lamps_) { float k = groupOn(l.group) ? 1.f : 0.f;
    if (k > 0 && flickerAll > 0 && l.group != 4) k *= (std::fmod(t * 23 + l.pos.x * 3.1f + l.pos.z, 1.f) < .4f + .5f * (1 - flickerAll)) ? 1.f : .03f;
    l.now += (k - l.now) * std::min(1.f, dt * (k > l.now ? 6.f : 14.f)); }
}

void Store::draw(pge::Frame& f, const glm::vec3& eye) const {
  const float fl = flickerAll > 0 ? ((std::fmod(t_ * 23, 1.f) < .4f + .5f * (1 - flickerAll)) ? 1.f : .05f) : 1.f;
  for (const Batch& b : batches_) { if (!b.gpu.count) continue; const Look& L = looks_[b.look];
    pge::DrawItem d; d.mesh = &b.gpu; d.color = L.color; d.rough = L.rough; d.metal = L.metal; d.opacity = L.opacity; d.blend = L.blend; d.castShadow = L.cast;
    if (L.mat >= 0) { const Mat& m = mat(L.mat); if (m.ok()) { d.tex[0] = m.base; d.tex[1] = m.orm; d.tex[2] = m.orm; d.tex[3] = m.normal; d.tex[4] = m.orm; d.tiling = glm::vec2(1.f / m.meters); d.rough = 1; d.metal = 1; d.normalScale = .8f; } }
    const bool on = L.group < 0 || groupOn(L.group); const float k = L.group == 4 ? 1.f : fl;
    if (L.tex) { d.tex[0] = L.tex; if (L.emK > 0) { if (on) { d.tex[5] = L.tex; d.emissive = glm::vec3(L.emK * k); } d.color = glm::vec3(on ? .05f : .25f); } }
    else if (L.emK > 0 && on) d.emissive = L.emissive * L.emK * k;
    f.draws.push_back(d); }
  // the doors: leaves turning on their hinges (the fridges' glass in steel frames)
  for (const Door& d : doors) { if (glm::distance(d.hinge, eye) > 50) continue;
    const float ang = d.open * (d.kind == 3 ? 1.75f : 1.5707963f) * d.sign; glm::mat4 M = glm::translate(glm::mat4(1), d.hinge) * glm::rotate(glm::mat4(1), d.axis == 0 ? -ang : ang, {0, 1, 0});
    const glm::vec3 c = d.axis == 0 ? glm::vec3(0, d.height / 2, d.width / 2) : glm::vec3(d.width / 2, d.height / 2, 0), sz = d.axis == 0 ? glm::vec3(.045f, d.height, std::fabs(d.width) - .02f) : glm::vec3(std::fabs(d.width) - .02f, d.height, .045f);
    pge::DrawItem it; it.mesh = &pge::primitive("Cube"); it.model = glm::scale(glm::translate(M, c), sz);
    if (d.glass) { const Look& G = looks_[L_glass]; it.color = G.color; it.opacity = .2f; it.blend = true; it.rough = .05f; it.castShadow = false; f.draws.push_back(it);
      for (float e : {.03f, d.width - .03f}) { pge::DrawItem fr; fr.mesh = &pge::primitive("Cube"); fr.model = glm::scale(glm::translate(M, glm::vec3(0, d.height / 2, e)), glm::vec3(.06f, d.height, .05f)); fr.color = glm::vec3(.6f); fr.metal = .9f; fr.rough = .3f; f.draws.push_back(fr); } }
    else { const Mat& m = mat(d.kind == 2 ? M_STEEL : M_WOOD); it.tex[0] = m.base; it.tex[1] = it.tex[2] = it.tex[4] = m.orm; it.tex[3] = m.normal; it.color = d.kind == 2 ? glm::vec3(.5f) : glm::vec3(.6f, .5f, .4f); it.rough = 1; it.metal = 1; it.tiling = glm::vec2(1); f.draws.push_back(it); }
    pge::DrawItem h; h.mesh = &pge::primitive("Cube"); const float hw = d.width - .1f; const glm::vec3 hc = d.axis == 0 ? glm::vec3(d.glass ? .06f : 0, 1.0f, hw) : glm::vec3(hw, 1.0f, 0);
    h.model = glm::scale(glm::translate(M, hc), d.glass ? glm::vec3(.05f, .6f, .04f) : glm::vec3(.12f, .04f, .12f)); h.color = glm::vec3(.8f); h.metal = 1; h.rough = .25f; f.draws.push_back(h); }
  // the front doors: two glass leaves sliding apart
  for (int i = 0; i < 2; i++) { const float s = i ? 1.f : -1.f, x = s * (.6f + slide * 1.1f); const Look& G = looks_[L_glass];
    pge::DrawItem g; g.mesh = &pge::primitive("Cube"); g.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(x, 1.4f, 6.08f)), glm::vec3(1.2f, 2.8f, .03f)); g.color = G.color; g.opacity = .16f; g.blend = true; g.rough = .06f; g.castShadow = false; f.draws.push_back(g);
    for (float e : {-.58f, .58f}) { pge::DrawItem st; st.mesh = &pge::primitive("Cube"); st.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(x + e, 1.4f, 6.08f)), glm::vec3(.05f, 2.8f, .06f)); st.color = glm::vec3(.6f); st.metal = .9f; st.rough = .3f; f.draws.push_back(st); }
    pge::DrawItem h; h.mesh = &pge::primitive("Cube"); h.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(x, 1.5f, 6.1f)), glm::vec3(.5f, .05f, .05f)); h.color = glm::vec3(.75f); h.metal = 1; h.rough = .25f; f.draws.push_back(h); }
  // the breaker's lamp, the register's receipt light
  { pge::DrawItem d; d.mesh = &pge::primitive("Sphere"); d.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(.25f, 1.75f, -11.77f)), glm::vec3(.05f)); d.color = glm::vec3(0); d.emissive = power ? glm::vec3(0, 3, .6f) : glm::vec3(4, .2f, .1f); d.unlit = true; d.castShadow = false; f.draws.push_back(d); }
  { pge::DrawItem d; d.mesh = &pge::primitive("Cube"); d.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(0, 1.75f, -11.78f)), glm::vec3(.08f, .16f, .06f)) * glm::rotate(glm::mat4(1), power ? .5f : -.5f, {1, 0, 0}); d.color = glm::vec3(.6f, .05f, .04f); d.rough = .4f; f.draws.push_back(d); }
  { pge::DrawItem d; d.mesh = &pge::primitive("Cube"); d.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(7.86f, front ? 1.34f : 1.26f, -.35f)), glm::vec3(.03f, .05f, .04f)); d.color = glm::vec3(.9f); d.rough = .4f; f.draws.push_back(d); }
}

void Store::lights(pge::Frame& f, const glm::vec3& eye, int max) const {
  std::vector<std::pair<float, int>> c; for (int i = 0; i < (int)lamps_.size(); i++) { const Lamp& l = lamps_[i]; if (l.now < .02f) continue;
    float d = glm::distance(l.pos, eye) - l.range * .4f; const bool eyeIn = eye.z < 6.1f, lampIn = l.pos.z < 6.1f; if (eyeIn != lampIn) d += 6; if ((eye.z < -6) != (l.pos.z < -6)) d += 8; c.push_back({d, i}); }
  std::sort(c.begin(), c.end()); for (int k = 0; k < (int)c.size() && k < max; k++) { const Lamp& l = lamps_[c[k].second]; pge::LightItem li; li.type = l.type; li.pos = l.pos; li.dir = l.dir; li.color = l.color;
    li.intensity = l.intensity * l.now; li.range = l.range; li.cosOuter = l.cosOuter; li.radius = .1f; li.shadows = l.shadows && k < 3; f.lights.push_back(li); }
}

void Store::collide(glm::vec3& p, float r) const {
  const bool frontShut = slide < .7f;
  for (const Collider& c : cols_) { if (c.door == -2) continue;
    const float cx = glm::clamp(p.x, c.mn.x, c.mx.x), cz = glm::clamp(p.z, c.mn.z, c.mx.z); const float dx = p.x - cx, dz = p.z - cz, d2 = dx * dx + dz * dz;
    if (d2 < r * r) { if (d2 > 1e-8f) { const float d = std::sqrt(d2); p.x = cx + dx / d * r; p.z = cz + dz / d * r; }
      else { const float ex = std::min(p.x - c.mn.x, c.mx.x - p.x), ez = std::min(p.z - c.mn.z, c.mx.z - p.z);
        if (ex < ez) p.x = (p.x - c.mn.x < c.mx.x - p.x) ? c.mn.x - r : c.mx.x + r; else p.z = (p.z - c.mn.z < c.mx.z - p.z) ? c.mn.z - r : c.mx.z + r; } } }
  if (frontShut && p.x > -1.3f && p.x < 1.3f && std::fabs(p.z - 6.05f) < r) p.z = p.z < 6.05f ? 6.05f - r : 6.05f + r;
  p.x = glm::clamp(p.x, -30.f, 30.f); p.z = glm::clamp(p.z, -11.7f, 30.f); }

bool Store::rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t) const {
  float best = maxT; bool hit = false;
  auto slab = [&](const glm::vec3& mn, const glm::vec3& mx) { float t0 = 0, t1 = best;
    for (int a = 0; a < 3; a++) { if (std::fabs(d[a]) < 1e-7f) { if (o[a] < mn[a] || o[a] > mx[a]) return; continue; }
      float ta = (mn[a] - o[a]) / d[a], tb = (mx[a] - o[a]) / d[a]; if (ta > tb) std::swap(ta, tb); t0 = std::max(t0, ta); t1 = std::min(t1, tb); if (t0 > t1) return; }
    if (t0 < best && t0 > 0) { best = t0; hit = true; } };
  for (const Collider& c : cols_) if (c.door != -2 && !(c.door >= 0 && doors[c.door].glass)) { if (c.mx.z - c.mn.z < .25f && c.mn.z > 5.8f && c.mx.z < 6.2f && c.mx.y >= SH - .01f) continue; slab(c.mn, c.mx); }   // glass doesn't hide
  t = best; return hit; }

int Store::doorAhead(const glm::vec3& eye, const glm::vec3& fwd) const {
  int bi = -1; float bd = 2.2f;
  for (int i = 0; i < (int)doors.size(); i++) { const Door& d = doors[i]; const glm::vec3 c = d.hinge + (d.axis == 0 ? glm::vec3(0, 1.1f, d.width / 2) : glm::vec3(d.width / 2, 1.1f, 0));
    const glm::vec3 v = c - eye; const float dist = glm::length(v); if (dist < bd && glm::dot(v / dist, fwd) > .55f) { bd = dist; bi = i; } }
  return bi; }
int Store::spotAhead(const glm::vec3& eye, const glm::vec3& fwd, float reach) const {
  int bi = -1; float bd = reach;
  for (int i = 0; i < (int)spots.size(); i++) { const glm::vec3 v = spots[i].pos - eye; const float dist = glm::length(v); if (dist < bd && glm::dot(v / dist, fwd) > .8f) { bd = dist; bi = i; } }
  return bi; }
}  // namespace tlr
