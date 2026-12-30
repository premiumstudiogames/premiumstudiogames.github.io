#include "mall.h"
#include "tex.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <cstdio>

namespace tlr {
const char* INTRO =
    "٣ نوفمبر ١٩٩٩ — ٣:٣٣ الفجر.\n"
    "ميغا مول مقفّل من سبع سنين. ليلة الافتتاح الثاني انطفت الكهرباء ثلاث دقايق… ولما رجعت، ما كان فيه أحد. ٢١٤ شخص اختفوا.\n"
    "أنا كنت حارس الأمن الوحيد اللي طلع.\n"
    "الليلة اتصل عليّ رقم المول القديم. ما فيه صوت، بس موسيقى المصاعد.\n\n"
    "معي كاميرا الجسم، وكشّافي، ومسدسي القديم.\n"
    "فيه خمس أشرطة مراقبة مخفية جوّا. ألقاها وأطلع من البوابة الجنوبية.\n"
    "وإذا سمعت الصفّارة… المول ما عاد هو المول.";
const Tape TAPES[5] = {
  {2, -16, -20, "TAPE 01 · CAM 04 · LEVEL 2", "الشريط الأول — الكاميرا ٠٤",
   "٢٢:٠٤ — الزحمة طبيعية، ليلة الافتتاح الثاني.\n٢٢:٠٧ — الأنوار تطفي كلها.\n٢٢:١٠ — الأنوار ترجع.\nالناس واقفين بنفس أماكنهم… كلهم يطالعون فوق، نحو السقف.\nولا واحد منهم يتحرك."},
  {4, 16, 70, "TAPE 02 · CAM 11 · ECHO BOOKS", "الشريط الثاني — مكتبة الصدى",
   "صوت موظفة تهمس قريب من الكاميرا:\n\"هم ما راحوا. هم صاروا جزء من المبنى.\nكل ما طفّت لمبة… واحد منهم يقرّب خطوة.\nلا تعطيهم ظهرك.\""},
  {1, 15, -66, "TAPE 03 · SECURITY ROOM", "الشريط الثالث — غرفة الأمن",
   "صوتي أنا. ما أتذكر إني سجّلت هذا أبداً:\n\"إذا سمعت الصفّارة… المول يتغيّر.\nالجدران تنزف، والظلال تركض.\nالمسدس في الدرج الأول. لا تضيّع ولا طلقة.\""},
  {3, -14, 40, "TAPE 04 · ESCALATOR B", "الشريط الرابع — السلالم الكهربائية",
   "السلالم تشتغل لحالها.\nالكاميرا تلحق شخص يطلع وينزل نفس السلم أربعين دقيقة.\nلما قرّب من العدسة، شفت وجهه…\nكان وجهي أنا."},
  {0, 5, -48, "TAPE 05 · SOUTH GATE", "الشريط الخامس — البوابة الجنوبية",
   "٠٣:٣٣ — نفس توقيت الليلة.\nالكاميرا تصوّر البوابة الجنوبية من برّا. شخص يطلع منها ماسك كاميرا.\nهو أنا.\nبس وراي… مئتين وأربعطعش ظل.\n\nالبوابة الجنوبية انفتحت. اطلع الحين."},
};
namespace {
struct Rng { uint32_t s; explicit Rng(uint32_t v) : s(v * 2654435761u + 7) {} float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xffffff) / 16777216.f; } };
struct Store { const char* n; uint32_t c; int k; };   // k: 0 market · 1 clothes · 2 tech · 3 books · 4 cafe/food · 5 dark (shutter)
const Store STORES[13] = {{"MEGA MART", 0xe8b81a, 0}, {"GLOBAL FASHION", 0xc23a8a, 1}, {"TECH CITY", 0x1f7fd1, 2}, {"GLOBAL BOOKS", 0x2f5fb0, 3}, {"URBAN WEAR", 0xd0d0d0, 1},
  {"CAFE UNIVERSE", 0xc98a4a, 4}, {"FOOD COURT", 0xd0601a, 4}, {"BURGER HOUSE", 0xc42026, 4}, {"TOY PLANET", 0xe0457a, 0}, {"مكتبة الصدى", 0xc08a40, 3}, {"عطور الليل", 0x9a5ac0, 1},
  {"SHOE ZONE", 0x1f8a56, 0}, {"", 0x2b2f3a, 5}};
glm::vec3 rgb(uint32_t c) { return glm::vec3((c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f); }
const float BRIDGES[2] = {30, 66};
struct Esc { int f, dir; float z; };
std::vector<Esc> escList() { std::vector<Esc> e; const float zs[2][2] = {{-6, 6}, {-56, -44}};
  for (auto& z : zs) for (int i = 0; i < FL - 1; i++) { e.push_back({i, 1, z[i % 2]}); e.push_back({i, -1, z[1 - i % 2]}); } return e; }
}  // namespace

int Mall::look(const Look& l) { looks_.push_back(l); return (int)looks_.size() - 1; }
pge::MeshData& Mall::md(int lk, const glm::vec3& at) {
  const int fl = glm::clamp((int)std::floor((at.y + .5f) / FH), 0, 7), zs = glm::clamp((int)((at.z + ZM) / 24.f), 0, 7), key = lk * 64 + fl * 8 + zs;
  if ((int)batchOf_.size() <= key) batchOf_.resize(key + 1, -1);
  if (batchOf_[key] < 0) { batchOf_[key] = (int)batches_.size(); batches_.push_back(Batch{lk, {}, {}}); }
  return batches_[batchOf_[key]].md; }

// a box: its faces get texture coordinates in metres (the material's picture repeats by its own size)
void Mall::box(int lk, glm::vec3 c, glm::vec3 s, float ry, float rz) {
  pge::MeshData& m = md(lk, c); glm::mat4 M = glm::translate(glm::mat4(1), c); if (ry) M = glm::rotate(M, ry, {0, 1, 0}); if (rz) M = glm::rotate(M, rz, {0, 0, 1});
  const glm::mat3 N = glm::mat3(M); const glm::vec3 h = s * .5f;
  static const int F[6][4] = {{1, 5, 7, 3}, {4, 0, 2, 6}, {2, 3, 7, 6}, {4, 5, 1, 0}, {5, 4, 6, 7}, {0, 1, 3, 2}};   // +x −x +y −y +z −z
  static const glm::vec3 NN[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  auto corner = [&](int i) { return glm::vec3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z); };
  for (int f = 0; f < 6; f++) { const unsigned b = (unsigned)m.v.size(); const glm::vec3 n = glm::normalize(N * NN[f]);
    for (int k = 0; k < 4; k++) { const glm::vec3 lp = corner(F[f][k]); glm::vec2 uv;
      if (f < 2) uv = {lp.z * (f == 0 ? -1 : 1), lp.y}; else if (f < 4) uv = {lp.x, lp.z}; else uv = {lp.x * (f == 4 ? 1 : -1), lp.y};
      m.v.push_back({glm::vec3(M * glm::vec4(lp, 1)), n, uv + glm::vec2(c.x + c.z, c.y) * 0.37f}); }
    for (unsigned i : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(b + i); } }
// a flat panel w × h facing +z before turning (ry about y, then rx about x)
void Mall::quad(int lk, glm::vec3 c, float w, float h, float ry, float rx, bool uv01) {
  pge::MeshData& m = md(lk, c); glm::mat4 M = glm::rotate(glm::translate(glm::mat4(1), c), ry, {0, 1, 0}); if (rx) M = glm::rotate(M, rx, {1, 0, 0});
  const glm::vec3 n = glm::normalize(glm::mat3(M) * glm::vec3(0, 0, 1)); const unsigned b = (unsigned)m.v.size();
  const glm::vec2 P[4] = {{-w / 2, -h / 2}, {w / 2, -h / 2}, {w / 2, h / 2}, {-w / 2, h / 2}};
  for (int k = 0; k < 4; k++) m.v.push_back({glm::vec3(M * glm::vec4(P[k].x, P[k].y, 0, 1)), n, uv01 ? glm::vec2(k == 1 || k == 2 ? 1 : 0, k >= 2 ? 0 : 1) : P[k]});
  for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) m.i.push_back(b + i); }
void Mall::cyl(int lk, glm::vec3 c, float r, float h, int seg, float r2, bool caps) {
  if (r2 < 0) r2 = r; pge::MeshData& m = md(lk, c); const unsigned b = (unsigned)m.v.size(); const float slope = (r - r2) / h;
  for (int i = 0; i <= seg; i++) { const float a = i * 6.2831853f / seg, ca = std::cos(a), sa = std::sin(a); const glm::vec3 n = glm::normalize(glm::vec3(ca, slope, sa));
    m.v.push_back({c + glm::vec3(ca * r, -h / 2, sa * r), n, {a * r, 0}}); m.v.push_back({c + glm::vec3(ca * r2, h / 2, sa * r2), n, {a * r, h}}); }
  for (int i = 0; i < seg; i++) { const unsigned a = b + i * 2; for (unsigned k : {a, a + 1, a + 3, a, a + 3, a + 2}) m.i.push_back(k); }
  if (caps) for (int top = 0; top < 2; top++) { const unsigned cb = (unsigned)m.v.size(); const float y = top ? h / 2 : -h / 2, rr = top ? r2 : r; const glm::vec3 n(0, top ? 1 : -1, 0);
    m.v.push_back({c + glm::vec3(0, y, 0), n, {0, 0}}); for (int i = 0; i <= seg; i++) { const float a = i * 6.2831853f / seg; m.v.push_back({c + glm::vec3(std::cos(a) * rr, y, std::sin(a) * rr), n, {std::cos(a) * rr, std::sin(a) * rr}}); }
    for (int i = 0; i < seg; i++) { if (top) { m.i.push_back(cb); m.i.push_back(cb + 2 + i); m.i.push_back(cb + 1 + i); } else { m.i.push_back(cb); m.i.push_back(cb + 1 + i); m.i.push_back(cb + 2 + i); } } } }
void Mall::slant(int lk, glm::vec3 a, glm::vec3 b, float z, float w, float h, float dz, float yoff) {
  const glm::vec2 d(b.x - a.x, b.y - a.y); const float L = glm::length(d), ang = std::atan2(d.y, d.x);
  box(lk, glm::vec3((a.x + b.x) / 2, (a.y + b.y) / 2 + yoff, z + dz), {L, h, w}, 0, ang); }

void Mall::build(int quality) {
  looks_.clear(); batches_.clear(); batchOf_.clear(); cols_.clear(); surfs_.clear(); lamps_.clear(); pickups.clear(); lampLook_.clear();
  auto T = [&](int m, glm::vec3 col = glm::vec3(1)) { Look l; l.mat = m; l.color = col; return look(l); };
  auto C = [&](glm::vec3 col, float rough, float metal = 0) { Look l; l.color = col; l.rough = rough; l.metal = metal; return look(l); };
  auto E = [&](glm::vec3 col, float k) { Look l; l.color = glm::vec3(.02f); l.emissive = col; l.emK = k; l.rough = .4f; return look(l); };
  L_marble = T(M_MARBLE); L_marbleDark = T(M_MARBLE_DARK); L_ceil = T(M_CEIL); L_slab = T(M_CONCRETE, glm::vec3(.8f)); L_wall = T(M_PLASTER); L_wallDark = T(M_PLASTER, glm::vec3(.25f));
  { Look l; l.color = glm::vec3(.62f, .72f, .70f); l.opacity = .16f; l.blend = true; l.rough = .12f; l.cast = false; L_glass = look(l); }
  L_steel = T(M_STEEL); L_alu = T(M_ALU); L_dark = C(glm::vec3(.035f), .5f); L_rubber = T(M_RUBBER); L_step = T(M_STEP); L_shop = T(M_TILE_SHOP); L_wood = T(M_WOOD); L_shutter = T(M_SHUTTER);
  L_fascia = C(glm::vec3(.08f, .085f, .09f), .35f, .8f); L_plant = C(glm::vec3(.05f, .14f, .05f), .7f); L_plant2 = C(glm::vec3(.07f, .17f, .06f), .65f); L_soil = T(M_SOIL);
  { Look l; l.color = glm::vec3(.02f, .03f, .035f); l.rough = .02f; L_water = look(l); }
  L_lampOn = E(glm::vec3(1, .93f, .82f), 5); L_lampOff = C(glm::vec3(.22f), .3f, .6f); L_panel = E(glm::vec3(1, .96f, .88f), 2.5f); L_screen = E(glm::vec3(.55f, .78f, 1), 2.5f); L_screenOff = C(glm::vec3(.015f), .1f);
  L_white = C(glm::vec3(.85f), .3f); L_carpet = T(M_CARPET); L_fabric = T(M_FABRIC); L_mannequin = C(glm::vec3(.78f, .75f, .72f), .35f);
  L_exit = E(glm::vec3(1, .08f, .1f), 6); L_exitOn = E(glm::vec3(.1f, 1, .3f), 6); L_emerg = E(glm::vec3(1, .2f, .15f), 4);
  L_tape = C(glm::vec3(.03f), .35f); L_tapeLabel = E(glm::vec3(1, .25f, .2f), .6f); L_batt = C(glm::vec3(.1f, .35f, .2f), .3f, .5f); L_ammo = C(glm::vec3(.36f, .3f, .15f), .6f); L_ammoLabel = C(glm::vec3(.8f, .6f, .2f), .4f);
  L_med = C(glm::vec3(.85f), .4f); L_medCross = C(glm::vec3(.7f, .04f, .05f), .5f);
  { Look l; l.color = glm::vec3(.04f, .05f, .07f); l.opacity = .35f; l.blend = true; l.rough = .03f; l.cast = false; L_sky = look(l); }
  for (int i = 0; i < 12; i++) L_led[i] = E(rgb(STORES[i].c), 3);
  for (int i = 0; i < 13; i++) { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = STORES[i].k == 5 ? 0 : 2.2f; l.tex = STORES[i].k == 5 ? 0 : texSign(STORES[i].n, STORES[i].c, 0x121316, 512, 96); signLook_[i] = look(l); }
  for (int k = 0; k < 3; k++) { Look l; l.tex = texProducts(k, 17 + k * 31); l.rough = .7f; shelfLook_[k] = look(l); }
  (void)quality;
  floors(); stores(); escalators(); ground0(); details(); place();
  for (Batch& b : batches_) { if (b.md.v.empty()) continue; glm::vec3 mn(1e9f), mx(-1e9f); for (auto& v : b.md.v) { mn = glm::min(mn, v.p); mx = glm::max(mx, v.p); }
    b.md.bmin = mn; b.md.bmax = mx; b.mn = mn; b.mx = mx; b.gpu = pge::upload(b.md, false, false); b.md = pge::MeshData(); }
}

// ---------------------------------------------------------------- floors, ceilings, columns, railings, the roof
void Mall::floors() {
  // where railings have gaps: escalator landings and bridges (floor f, side s, z0..z1)
  std::vector<glm::vec4> gaps; for (const Esc& e : escList()) { const int s0 = -e.dir, s1 = e.dir; if (e.f > 0) gaps.push_back({(float)e.f, (float)s0, e.z - 1.5f, e.z + 1.5f}); gaps.push_back({(float)e.f + 1, (float)s1, e.z - 1.5f, e.z + 1.5f}); }
  for (int f = 1; f < FL; f++) for (float z : BRIDGES) for (int s : {-1, 1}) gaps.push_back({(float)f, (float)s, z - 2.1f, z + 2.1f});
  for (int f = 0; f < FL; f++) {
    const float y = f * FH;
    // the floor: polished marble (on the levels above, only the walkways round the void and the bridges); concrete slab under it
    if (f == 0) { for (int zs = 0; zs < 7; zs++) box(L_marble, {0, -.05f, -ZM + 12 + zs * 24}, {2 * SD, .1f, 24}); surfs_.push_back({-SD, SD, -ZM, ZM, 0, 0}); }
    else { for (int s : {-1, 1}) for (int zs = 0; zs < 7; zs++) { box(L_marble, {s * (VX + SD) / 2, y - .05f, -ZM + 12 + zs * 24}, {SD - VX, .1f, 24}); box(L_slab, {s * (VX + SD) / 2, y - .5f, -ZM + 12 + zs * 24}, {SD - VX, .8f, 24}); }
      for (int s : {-1, 1}) surfs_.push_back({s > 0 ? VX : -SD, s > 0 ? SD : -VX, -ZM, ZM, y, y});
      for (float z : BRIDGES) { box(L_marble, {0, y - .05f, z}, {2 * VX, .1f, 4}); box(L_slab, {0, y - .5f, z}, {2 * VX, .8f, 4}); surfs_.push_back({-VX, VX, z - 2, z + 2, y, y}); }
      // the slab's edge round the void: dark steel band
      for (int s : {-1, 1}) box(L_fascia, {s * (VX + .02f), y - .45f, 0}, {.06f, .9f, 2 * ZM}); }
    // the walkway ceilings (acoustic tiles under the next floor), the top floor under the roof
    const float cy = f == FL - 1 ? FL * FH - .05f : (f + 1) * FH - .9f;
    for (int s : {-1, 1}) for (int zs = 0; zs < 7; zs++) box(L_ceil, {s * (VX + WX) / 2, cy, -ZM + 12 + zs * 24}, {WX - VX, .06f, 24});
    if (f < FL - 1) for (float z : BRIDGES) box(L_ceil, {0, cy, z}, {2 * VX, .06f, 4});
    // the glass railings round the void, with gaps
    if (f > 0) for (int s : {-1, 1}) {
      std::vector<glm::vec2> g; for (auto& q : gaps) if ((int)q.x == f && (int)q.y == s) g.push_back({q.z, q.w}); std::sort(g.begin(), g.end(), [](auto a, auto b) { return a.x < b.x; });
      float z0 = -ZM; std::vector<glm::vec2> segs; for (auto& q : g) { if (q.x > z0) segs.push_back({z0, q.x}); z0 = std::max(z0, q.y); } segs.push_back({z0, ZM});
      for (auto& sg : segs) { const float L = sg.y - sg.x, zc = (sg.x + sg.y) / 2; if (L < .05f) continue;
        for (float zz = sg.x; zz < sg.y - .01f; zz += 1.6f) { const float l2 = std::min(1.6f, sg.y - zz); box(L_glass, {s * VX, y + .56f, zz + l2 / 2}, {.02f, 1.0f, l2 - .03f}); box(L_steel, {s * VX, y + .56f, zz + l2 - .01f}, {.05f, 1.06f, .04f}); }
        box(L_steel, {s * VX, y + 1.08f, zc}, {.06f, .05f, L}); box(L_steel, {s * VX, y + 1.08f, zc}, {.05f, .06f, L});   // the handrail
        box(L_steel, {s * VX, y + .03f, zc}, {.06f, .06f, L}); col(s * VX - .12f, s * VX + .12f, y - .2f, y + 1.3f, sg.x, sg.y); } }
  }
  // round marble columns at the edge of the void, the full height
  for (float z = -72; z <= 72; z += 24) for (int s : {-1, 1}) { cyl(L_marble, {s * 10.7f, FL * FH / 2, z}, .55f, FL * FH, 32); col(s * 10.7f - .55f, s * 10.7f + .55f, -1, 99, z - .55f, z + .55f); }
  // the roof: a glass skylight over the atrium on a steel grid, solid roof over the shops; the end walls
  quad(L_sky, {0, FL * FH + .02f, 0}, 2 * VX, 2 * ZM, 0, -1.5707963f, false);
  box(L_dark, {0, FL * FH + .6f, 0}, {.1f, .1f, .1f});
  for (float z = -80; z <= 80; z += 8) box(L_steel, {0, FL * FH - .15f, z}, {2 * VX, .3f, .16f});
  for (float x : {-5.f, 0.f, 5.f}) box(L_steel, {x, FL * FH - .15f, 0}, {.16f, .3f, 2 * ZM});
  for (int s : {-1, 1}) box(L_slab, {s * (VX + SD + 2) / 2, FL * FH + .5f, 0}, {SD - VX + 2, 1, 2 * ZM + 2});
  for (int s : {-1, 1}) { for (int f = 0; f < FL; f++) box(L_wall, {0, f * FH + FH / 2, s * (ZM + .5f)}, {2 * SD + 4, FH, 1}); col(-SD - 2, SD + 2, -1, 99, s > 0 ? ZM : -ZM - 2, s > 0 ? ZM + 2 : -ZM); }
  for (int s : {-1, 1}) col(s > 0 ? SD : -SD - 2, s > 0 ? SD + 2 : -SD, -1, 99, -ZM, ZM);
  // ceiling lights of the walkways: most of them dead tonight; the ones that work are dim, a few dying
  Rng r(9090);
  for (int f = 0; f < FL; f++) { const float y = f == FL - 1 ? FL * FH - .1f : (f + 1) * FH - .95f;
    for (int s : {-1, 1}) for (float x : {12.4f, 17.4f}) for (float z = -82; z <= 82; z += 4) {
      const float roll = r(); const bool on = roll < .16f, flick = on && r() < .3f;
      if (!on) { cyl(L_lampOff, {s * x, y, z}, .14f, .03f, 14); continue; }
      int lk = L_lampOn; if (flick) { Look l = looks_[L_lampOn]; lk = look(l); cyl(lk, {s * x, y, z}, .14f, .03f, 14); } else cyl(lk, {s * x, y, z}, .14f, .03f, 14);
      Lamp L; L.pos = {s * x, y - .12f, z}; L.type = 2; L.dir = {0, -1, 0}; L.cosOuter = std::cos(1.05f); L.color = glm::vec3(1, .86f, .68f); L.intensity = 9; L.range = 11; L.flicker = flick ? .6f + r() * .4f : 0; L.phase = r() * 50;
      L.fixture = flick ? lk : -1; lamp(L); } }
  // emergency lights: red boxes over the store fronts every 24 m, each with a faint red glow (the battery kind that came on when the power went)
  for (int f = 0; f < FL; f++) for (int s : {-1, 1}) for (float z = -72; z <= 72; z += 24) { const float y = f * FH + 5.4f;
    box(L_emerg, {s * (WX - .1f), y, z + 6}, {.12f, .12f, .4f}); Lamp L; L.pos = {s * (WX - .4f), y, z + 6}; L.color = glm::vec3(1, .12f, .08f); L.intensity = 1.2f; L.range = 7; lamp(L); }
}

// ---------------------------------------------------------------- the shops: 14 a side a floor, walk-in, some lit by their LEDs
void Mall::stores() {
  Rng sr(33);
  for (int f = 0; f < FL; f++) for (int s : {-1, 1}) {
    const float base = f * FH, fh = f == FL - 1 ? 1.3f : FH - 5.9f;
    box(L_fascia, {s * (WX + .15f), base + 5 + fh / 2, 0}, {.3f, fh, 2 * ZM});
    for (int k = 0; k <= 14; k++) { const float zd = -84 + k * 12; box(L_wall, {s * (WX + SD) / 2, base + 2.5f, zd}, {SD - WX, 5, .3f}); col(s > 0 ? WX : -SD, s > 0 ? SD : -WX, base - .5f, base + 5.2f, zd - .2f, zd + .2f); }
    for (int k = 0; k < 14; k++) {
      const float z = -78 + k * 12; int t = sr() < .22f ? 12 : (int)(sr() * 12); if (f == 0 && s == -1 && k == 1) t = 6;
      const Store& st = STORES[t]; const bool dark = st.k == 5; const float ry = s > 0 ? -1.5707963f : 1.5707963f;
      quad(signLook_[t], {s * (WX - .02f), base + 5.62f, z}, 9.2f, 1.05f, ry);
      if (dark) { quad(L_shutter, {s * (WX + .05f), base + 2.5f, z}, 11.6f, 5, ry, 0, false); box(L_alu, {s * (WX + .05f), base + 5.05f, z}, {.25f, .25f, 11.8f});
        col(s > 0 ? WX - .1f : -WX - .2f, s > 0 ? WX + .2f : -WX + .1f, base - .5f, base + 5.2f, z - 6, z + 6);
        box(L_wallDark, {s * (WX + SD) / 2, base + 5, z}, {SD - WX, .06f, 11.6f}); continue; }
      const bool lit = sr() < .45f;   // still powered tonight (its LEDs, the panels)
      // the shell: back wall, ceramic floor, ceiling with light panels
      box(L_wall, {s * (SD - .05f), base + 2.5f, z}, {.1f, 5, 11.6f});
      box(L_shop, {s * (WX + SD) / 2, base + .005f, z}, {SD - WX, .01f, 11.6f});
      box(L_ceil, {s * (WX + SD) / 2, base + 5, z}, {SD - WX, .06f, 11.6f});
      for (float xx : {23.5f, 27.2f}) for (float dz : {-3.4f, 0.f, 3.4f}) box(lit ? L_panel : L_lampOff, {s * xx, base + 4.96f, z + dz}, {1.2f, .02f, .6f});
      if (lit) { box(L_led[t], {s * (WX + .25f), base + 4.9f, z}, {.05f, .05f, 11.4f}); box(L_led[t], {s * (SD - .15f), base + 4.9f, z}, {.05f, .05f, 11.4f});
        Lamp L; L.pos = {s * 25.3f, base + 4.4f, z}; L.color = glm::mix(glm::vec3(1, .95f, .85f), rgb(st.c), .45f); L.intensity = 5; L.range = 10; L.flicker = sr() < .15f ? .5f : 0; L.phase = sr() * 40; lamp(L); }
      // the shop front: aluminium frame, two big glass panes, the doorway in the middle
      for (int sz : {-1, 1}) { box(L_glass, {s * WX, base + 2.5f, z + sz * 3.9f}, {.02f, 5, 3.5f}); col(s * WX - .12f, s * WX + .12f, base - .5f, base + 5.2f, z + sz * 2.15f - (sz < 0 ? 3.5f : 0), z + sz * 2.15f + (sz > 0 ? 3.5f : 0));
        for (float zz : {2.15f, 5.65f}) box(L_alu, {s * WX, base + 2.5f, z + sz * zz}, {.12f, 5, .08f}); }
      box(L_alu, {s * WX, base + 4.95f, z}, {.14f, .12f, 11.6f});
      auto sideRow = [&](int kind) { for (int sz : {-1, 1}) { const float zw = z + sz * 5.55f;
          box(L_dark, {s * (WX + SD + 1.2f) / 2, base + 1.15f, zw - sz * .25f}, {SD - WX - 1.2f, 2.3f, .5f});
          quad(shelfLook_[kind], {s * (WX + SD + 1.2f) / 2, base + 1.15f, zw - sz * .51f}, SD - WX - 1.3f, 2.1f, sz > 0 ? 3.14159f : 0);
          col(s * (WX + .6f), s * SD, base - .5f, base + 2.4f, std::min(zw, zw - sz * .55f), std::max(zw, zw - sz * .55f)); }
        quad(shelfLook_[kind], {s * (SD - .11f), base + 1.15f, z}, 10.8f, 2.2f, ry); };
      auto counter = [&]() { box(L_wood, {s * 28.6f, base + .52f, z + 2.6f}, {1, 1.05f, 3}); box(L_marbleDark, {s * 28.6f, base + 1.07f, z + 2.6f}, {1.05f, .05f, 3.05f}); col(s * 28.1f, s * 29.1f, base - .5f, base + 1.2f, z + 1.1f, z + 4.1f); };
      if (st.k == 0 || st.k == 3) { const int kind = st.k == 3 ? 0 : 1; sideRow(kind);
        for (float dx : {23.6f, 26.6f}) { box(L_dark, {s * dx, base + .75f, z - .8f}, {1, 1.5f, 5.5f}); for (int side : {-1, 1}) quad(shelfLook_[kind], {s * dx + side * .51f, base + .75f, z - .8f}, 5.4f, 1.4f, side * 1.5707963f);
          col(s * (dx - .55f), s * (dx + .55f), base - .5f, base + 1.6f, z - 3.55f, z + 1.95f); }
        counter(); }
      else if (st.k == 1) { sideRow(2);
        for (float dx : {23.4f, 26.4f}) { box(L_steel, {s * dx, base + 1.5f, z - .6f}, {.04f, .04f, 3.2f}); for (float zz : {-2.2f, 1.f}) box(L_steel, {s * dx, base + .75f, z + zz}, {.04f, 1.5f, .04f});
          for (int q = 0; q < 10; q++) { Look l; l.mat = M_FABRIC; static const uint32_t P[8] = {0xb9442f, 0x2f62b2, 0xe2bd45, 0x3b8f5c, 0xefefe8, 0x2a2a2e, 0xc7779f, 0x8a6b4a}; (void)l;
            box(L_fabric, {s * dx, base + 1.1f, z - 2 + q * .3f}, {.36f, .8f, .05f}); }
          col(s * (dx - .3f), s * (dx + .3f), base - .5f, base + 1.6f, z - 2.3f, z + 1.1f); }
        for (int q = 0; q < 3; q++) { const glm::vec3 p(s * (21.3f + q * .12f), base, z - 1.2f + q * 1.2f);   // mannequins at the window
          box(L_mannequin, p + glm::vec3(0, .45f, 0), {.22f, .9f, .32f}); box(L_mannequin, p + glm::vec3(0, 1.2f, 0), {.24f, .62f, .42f}); cyl(L_mannequin, p + glm::vec3(0, 1.66f, 0), .1f, .24f, 12);
          box(L_steel, p + glm::vec3(0, .02f, 0), {.3f, .04f, .3f}); }
        counter(); }
      else if (st.k == 2) { for (int sz : {-1, 1}) for (int q = 0; q < 3; q++) { box(L_dark, {s * (22.5f + q * 2.3f), base + 2.6f, z + sz * 5.6f}, {1.6f, .95f, .05f}); quad(lit ? L_screen : L_screenOff, {s * (22.5f + q * 2.3f), base + 2.6f, z + sz * 5.57f}, 1.5f, .85f, sz > 0 ? 3.14159f : 0); }
        for (float dx : {23.5f, 26.5f}) { box(L_wood, {s * dx, base + .45f, z - .4f}, {1.4f, .9f, 3.6f}); for (int q = 0; q < 4; q++) { box(L_dark, {s * dx, base + .91f, z - 1.8f + q * .9f}, {.5f, .02f, .35f}); }
          col(s * (dx - .7f), s * (dx + .7f), base - .5f, base + 1, z - 2.2f, z + 1.4f); }
        counter(); }
      else {   // café / food: a long counter, round tables and chairs
        box(L_wood, {s * 28.9f, base + .55f, z}, {1.1f, 1.1f, 8}); box(L_marbleDark, {s * 28.9f, base + 1.12f, z}, {1.15f, .06f, 8.05f}); quad(shelfLook_[1], {s * (SD - .11f), base + 2.6f, z}, 8, 1.2f, ry); col(s * 28.3f, s * SD, base - .5f, base + 1.2f, z - 4, z + 4);
        for (float dx : {22.6f, 25.4f}) for (float dz : {-3.f, 0.f, 3.f}) { cyl(L_wood, {s * dx, base + .75f, z + dz}, .42f, .05f, 20); cyl(L_steel, {s * dx, base + .37f, z + dz}, .04f, .74f, 8);
          for (float cz : {-.7f, .7f}) { box(L_dark, {s * dx, base + .45f, z + dz + cz}, {.42f, .05f, .42f}); box(L_steel, {s * dx, base + .22f, z + dz + cz}, {.04f, .44f, .04f}); box(L_dark, {s * dx, base + .7f, z + dz + cz * 1.28f}, {.42f, .5f, .04f}); }
          col(s * (dx - .45f), s * (dx + .45f), base - .5f, base + .9f, z + dz - .45f, z + dz + .45f); } }
    } }
}

// ---------------------------------------------------------------- escalators across the void (they still run)
void Mall::escalators() {
  for (const Esc& e : escList()) {
    const float x0 = -e.dir * VX, x1 = e.dir * VX, y0 = e.f * FH, y1 = y0 + FH, z = e.z, hw = 1.15f;
    // the steps: a ramp of grooved aluminium (they move, see tick), the truss under it, glass balustrades, rubber handrails
    { pge::MeshData& m = md(L_step, {0, y0 + 3, z}); const unsigned b = (unsigned)m.v.size(); const glm::vec3 n = glm::normalize(glm::vec3(-(y1 - y0) * e.dir, std::fabs(x1 - x0), 0));
      const float L = std::hypot(x1 - x0, y1 - y0);
      m.v.push_back({{x0, y0 + .02f, z - hw}, n, {0, 0}}); m.v.push_back({{x1, y1 + .02f, z - hw}, n, {L, 0}}); m.v.push_back({{x1, y1 + .02f, z + hw}, n, {L, 2 * hw}}); m.v.push_back({{x0, y0 + .02f, z + hw}, n, {0, 2 * hw}});
      if (e.dir > 0) for (unsigned i : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(b + i); else for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) m.i.push_back(b + i); }
    Surf sf; sf.x0 = std::min(x0, x1); sf.x1 = std::max(x0, x1); sf.z0 = z - hw; sf.z1 = z + hw; sf.ramp = true; sf.y0 = e.dir > 0 ? y0 : y1; sf.y1 = e.dir > 0 ? y1 : y0; sf.carry = e.dir * .7f; surfs_.push_back(sf);
    slant(L_fascia, {x0, y0, 0}, {x1, y1, 0}, z, 2.8f, 1.1f, 0, -.62f);
    for (int sz : {-1, 1}) { slant(L_glass, {x0, y0 + .55f, 0}, {x1, y1 + .55f, 0}, z, .02f, 1, sz * 1.3f); slant(L_rubber, {x0, y0 + 1.08f, 0}, {x1, y1 + 1.08f, 0}, z, .08f, .12f, sz * 1.3f);
      slant(L_steel, {x0, y0 + .04f, 0}, {x1, y1 + .04f, 0}, z, .1f, .16f, sz * 1.3f); }
    box(L_steel, {x0 - e.dir * .6f, y0 + .015f, z}, {1.2f, .03f, 2.5f}); box(L_steel, {x1 + e.dir * .6f, y1 + .015f, z}, {1.2f, .03f, 2.5f});
    if (e.f == 0) { const float xs = x0 + e.dir * 1.6f, xe = x0 + e.dir * 8.5f; col(std::min(xs, xe), std::max(xs, xe), -1, 3.2f, z - 1.4f, z + 1.4f, true); }
  }
}

// ---------------------------------------------------------------- the ground floor: fountain, planters, benches, food court, kiosk, south gate
void Mall::ground0() {
  cyl(L_marbleDark, {0, .3f, 16}, 3.8f, .6f, 48, 3.6f); cyl(L_water, {0, .28f, 16}, 3.5f, .02f, 48); cyl(L_marbleDark, {0, 1.2f, 16}, .6f, 2.4f, 20, .35f); col(-3.8f, 3.8f, -1, 1, 12.2f, 19.8f);
  Rng r(5);
  const float PL[8][2] = {{-6, -22}, {6, -22}, {-6, 36}, {6, 36}, {-6, -70}, {6, -70}, {-6, 52}, {6, 52}};
  for (auto& p : PL) { const float x = p[0], z = p[1]; box(L_marbleDark, {x, .42f, z}, {2.4f, .85f, 5}); box(L_soil, {x, .86f, z}, {2.2f, .02f, 4.8f});
    for (int i = 0; i < 16; i++) { const float sx = x + (r() - .5f) * 1.8f, sz = z + (r() - .5f) * 4.2f, h = .4f + r() * 1.1f; box(r() < .5f ? L_plant : L_plant2, {sx, .86f + h / 2, sz}, {.25f + r() * .3f, h, .25f + r() * .3f}, r() * 3); }
    cyl(L_wood, {x, 1.9f, z}, .08f, 2.6f, 8, .05f); for (int i = 0; i < 9; i++) box(L_plant2, {x + (r() - .5f) * 1.6f, 3.1f + r() * .9f, z + (r() - .5f) * 1.6f}, {.9f, .5f, .9f}, r() * 3);
    col(x - 1.2f, x + 1.2f, -1, 2, z - 2.5f, z + 2.5f); }
  const float BN[6][2] = {{-7.5f, 0}, {7.5f, 0}, {-7.5f, 44}, {7.5f, 44}, {-7.5f, -34}, {7.5f, -34}};
  for (auto& b : BN) { box(L_wood, {b[0], .45f, b[1]}, {.6f, .06f, 2.4f}); box(L_wood, {b[0] + (b[0] > 0 ? .28f : -.28f), .75f, b[1]}, {.05f, .55f, 2.4f}); for (float dz : {-1.f, 1.f}) box(L_steel, {b[0], .22f, b[1] + dz}, {.5f, .44f, .06f}); col(b[0] - .35f, b[0] + .35f, -1, .6f, b[1] - 1.2f, b[1] + 1.2f); }
  for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) { const float x = -7.5f + i * 5, z = 62 + j * 6; cyl(L_white, {x, .76f, z}, .9f, .04f, 28); cyl(L_steel, {x, .38f, z}, .06f, .76f, 10);
    for (int c = 0; c < 4; c++) { const float a = c * 1.5707963f + .4f + r() * .3f; box(L_wood, {x + std::cos(a) * 1.25f, .46f, z + std::sin(a) * 1.25f}, {.45f, .05f, .45f}, a); for (float q : {-.18f, .18f}) for (float w : {-.18f, .18f}) box(L_steel, {x + std::cos(a) * 1.25f + q, .22f, z + std::sin(a) * 1.25f + w}, {.03f, .44f, .03f}); }
    col(x - 1, x + 1, -1, 1, z - 1, z + 1); }
  // a fallen chair, an overturned table: the night it happened
  box(L_wood, {-3.4f, .25f, 67.6f}, {.45f, .05f, .45f}, .7f, 1.3f);
  box(L_marbleDark, {0, .55f, -30}, {3, 1.1f, 3}); box(L_wood, {0, 1.13f, -30}, {3.1f, .06f, 3.1f}); cyl(L_steel, {0, 2.2f, -30}, .06f, 2.2f, 8); box(L_dark, {0, 3.2f, -30}, {1.6f, .8f, .08f}); col(-1.5f, 1.5f, -1, 1.4f, -31.5f, -28.5f);
  // the south gate: a dark frame, four glass doors, EXIT over it (red: locked · green: open)
  box(L_dark, {0, 4.9f, -83.8f}, {12, .6f, .3f}); for (int s : {-1, 1}) box(L_dark, {s * 6.2f, 2.3f, -83.8f}, {.4f, 4.6f, .3f});
  for (int i = 0; i < 4; i++) { box(L_glass, {-4.5f + i * 3, 2.1f, -83.6f}, {2.6f, 4, .03f}); box(L_steel, {-6 + i * 3, 2.1f, -83.6f}, {.08f, 4, .1f}); box(L_steel, {-4.5f + i * 3, 1.1f, -83.55f}, {.6f, .04f, .04f}); }
  { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 2.5f; l.tex = texSign("EXIT  مخرج", 0xff2a3a, 0x1a0505, 512, 128); L_exit = look(l); }
  { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 2.5f; l.tex = texSign("EXIT  مخرج", 0x2aff6a, 0x051a0a, 512, 128); L_exitOn = look(l); }
  quad(L_exit, {0, 5.1f, -83.45f}, 3, .75f, 0); quad(L_exitOn, {0, 5.1f, -83.46f}, 3, .75f, 0);
  { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = .6f; l.tex = texSign("MEGA MALL", 0xf4e9d0, 0x1b1c1f, 1024, 192); const int lk = look(l); quad(lk, {0, 22, 83.95f}, 18, 3.4f, 3.14159f); }
  { Lamp L; L.pos = {0, 4.5f, -82.8f}; L.color = glm::vec3(1, .1f, .1f); L.intensity = 4; L.range = 8; L.fixture = -2; lamp(L); }   // the EXIT sign's light (its colour follows the gate)
}
void Mall::setExitOpen(bool on) { exitOpen = on; }

void Mall::details() {
  // a dark security-room door, rubbish, a wet floor sign, papers… (the place left as it was)
  Rng r(77);
  for (int i = 0; i < 70; i++) { const int f = (int)(r() * FL); const int s = r() < .5f ? -1 : 1; const float x = s * (11.5f + r() * 8), z = -80 + r() * 160;
    quad(L_white, {x, f * FH + .004f, z}, .21f, .29f, r() * 6.28f, -1.5707963f); }
  for (int f = 0; f < FL; f++) { const int s = (f % 2) ? 1 : -1; const float z = -40 + f * 17;   // yellow wet-floor signs
    Look l; l.color = glm::vec3(.85f, .7f, .05f); l.rough = .4f; const int lk = look(l); const glm::vec3 p(s * 14.2f, f * FH, z);
    box(lk, p + glm::vec3(0, .32f, .12f), {.32f, .64f, .02f}, 0, 0); box(lk, p + glm::vec3(0, .32f, -.12f), {.32f, .64f, .02f}); col(p.x - .25f, p.x + .25f, p.y - .5f, p.y + .7f, p.z - .2f, p.z + .2f); }
}

void Mall::place() {
  for (int i = 0; i < 5; i++) pickups.push_back({0, {TAPES[i].x, TAPES[i].f * FH, TAPES[i].z}, false, i});
  const float B[8][3] = {{0, -15, 2}, {1, -15, 20}, {2, 15, -40}, {3, 15, 10}, {4, -15, -30}, {1, 15, 50}, {2, -15, 60}, {3, -15, -75}};
  const float A[12][3] = {{0, 12, 60}, {0, -14, -20}, {1, -16, -40}, {1, 14, 24}, {2, 16, 0}, {2, -12, 40}, {3, 13, -30}, {3, -16, 70}, {4, 12, 30}, {4, -14, -70}, {0, -8, -60}, {2, 15, -78}};
  const float Md[6][3] = {{0, -12, 50}, {1, 16, -10}, {2, -15, -55}, {3, 15, 55}, {4, -16, 10}, {0, 10, -35}};
  for (auto& b : B) pickups.push_back({1, {b[1], b[0] * FH, b[2]}, false, 0});
  for (auto& a : A) pickups.push_back({2, {a[1], a[0] * FH, a[2]}, false, 0});
  for (auto& m : Md) pickups.push_back({3, {m[1], m[0] * FH, m[2]}, false, 0});
}

// ---------------------------------------------------------------- every frame
void Mall::tick(float t, float dt, const glm::vec3& eye) {
  t_ = t; flickerAll = std::max(0.f, flickerAll - dt); (void)eye;
  for (Lamp& l : lamps_) {
    float k = 1;
    if (l.flicker > 0) { const float n = std::sin(t * 13.1f + l.phase) * std::sin(t * 7.7f + l.phase * 2.3f) + std::sin(t * 31.f + l.phase * .7f) * .4f;
      k = n > .55f - l.flicker * .5f ? .05f : 1; if (std::fmod(t + l.phase, 9.f) < .25f) k = (std::fmod(t * 40, 1.f) < .5f) ? 1 : 0; }
    if (flickerAll > 0) k *= (std::fmod(t * 23 + l.phase, 1.f) < .45f + .4f * (1 - flickerAll)) ? 1.f : .03f;
    if (l.fixture == -2) l.color = exitOpen ? glm::vec3(.1f, 1, .3f) : glm::vec3(1, .1f, .1f);
    l.now = k; if (l.fixture >= 0) looks_[l.fixture].emK = 5 * k; }
}
void Mall::draw(pge::Frame& f, const glm::vec3& eye, const glm::vec3& fwd) const {
  (void)fwd;
  for (const Batch& b : batches_) { if (!b.gpu.count) continue; const Look& L = looks_[b.look];
    // far floors' insides aren't drawn (you can't see three floors down through the slabs, only across the void)
    pge::DrawItem d; d.mesh = &b.gpu; d.color = L.color; d.rough = L.rough; d.metal = L.metal; d.opacity = L.opacity; d.blend = L.blend; d.castShadow = L.cast; d.unlit = L.unlit;
    if ((b.look == L_exit && exitOpen) || (b.look == L_exitOn && !exitOpen)) continue;
    if (L.blend && std::getenv("TLR_NOGLASS")) continue;
    if (const char* sk = std::getenv("TLR_SKIP")) { int a0 = 0, a1 = -1; std::sscanf(sk, "%d-%d", &a0, &a1); if (b.look >= a0 && b.look <= a1) continue; }
    if (L.mat >= 0) { const Mat& m = mat(L.mat); if (m.ok()) { d.tex[0] = m.base; d.tex[1] = m.orm; d.tex[2] = m.orm; d.tex[3] = m.normal; d.tex[4] = m.orm; d.tiling = glm::vec2(1.f / m.meters); d.color = L.color; d.rough = 1; d.metal = 1; } }
    if (L.tex) { d.tex[0] = L.tex; if (L.emK > 0) { d.tex[5] = L.tex; d.emissive = glm::vec3(L.emK); d.color = glm::vec3(.05f); } }
    else if (L.emK > 0) d.emissive = L.emissive * L.emK;
    f.draws.push_back(d); }
  // the pickups (not batched: they go when taken), a slow bob so the light catches them
  for (const Pickup& p : pickups) { if (p.taken) continue; const glm::vec3 c = p.pos + glm::vec3(0, .02f, 0); if (glm::distance(c, eye) > 60) continue;
    auto put = [&](const glm::vec3& at, const glm::vec3& sz, int lk, float ry) { const Look& L = looks_[lk]; pge::DrawItem d; d.mesh = &pge::primitive("Cube");
      d.model = glm::scale(glm::rotate(glm::translate(glm::mat4(1), at), ry, {0, 1, 0}), sz); d.color = L.color; d.rough = L.rough; d.metal = L.metal; d.emissive = L.emissive * L.emK; f.draws.push_back(d); };
    const float ry = p.idx * 1.3f + p.pos.x;
    if (p.type == 0) { put(c + glm::vec3(0, .045f, 0), {.19f, .025f, .105f}, L_tape, ry); put(c + glm::vec3(0, .059f, 0), {.12f, .002f, .05f}, L_tapeLabel, ry); }   // a VHS-C tape
    else if (p.type == 1) { pge::DrawItem d; d.mesh = &pge::primitive("Cylinder"); d.model = glm::scale(glm::rotate(glm::translate(glm::mat4(1), c + glm::vec3(0, .025f, 0)), 1.5707963f, {0, 0, 1}), {.05f, .025f, .05f});
      d.color = looks_[L_batt].color; d.metal = .6f; d.rough = .3f; f.draws.push_back(d); }
    else if (p.type == 2) { put(c + glm::vec3(0, .04f, 0), {.16f, .08f, .1f}, L_ammo, ry); put(c + glm::vec3(0, .081f, 0), {.161f, .01f, .101f}, L_ammoLabel, ry); }
    else { put(c + glm::vec3(0, .07f, 0), {.3f, .14f, .2f}, L_med, ry); put(c + glm::vec3(0, .141f, 0), {.16f, .003f, .05f}, L_medCross, ry); put(c + glm::vec3(0, .141f, 0), {.05f, .003f, .16f}, L_medCross, ry); } }
}
void Mall::lights(pge::Frame& f, const glm::vec3& eye, int max) const {
  std::vector<std::pair<float, int>> c; for (int i = 0; i < (int)lamps_.size(); i++) { const Lamp& l = lamps_[i]; if (l.now < .02f) continue;
    const float d = glm::distance(l.pos, eye) - l.range * .5f; if (d < 26) c.push_back({d, i}); }
  std::sort(c.begin(), c.end()); for (int k = 0; k < (int)c.size() && k < max; k++) { const Lamp& l = lamps_[c[k].second]; pge::LightItem li; li.type = l.type; li.pos = l.pos; li.dir = l.dir; li.color = l.color;
    // the last ones chosen fade in (no lights popping on as you walk)
    const float fade = k < max - 2 ? 1.f : .5f; li.intensity = l.intensity * l.now * fade; li.range = l.range; li.cosOuter = l.cosOuter; li.radius = .08f; f.lights.push_back(li); }
}

// ---------------------------------------------------------------- walking
const Surf* Mall::ground(float x, float y, float z, float& h, float up) const {
  const Surf* best = nullptr; float bh = -1e9f;
  for (const Surf& s : surfs_) { if (x < s.x0 - .05f || x > s.x1 + .05f || z < s.z0 || z > s.z1) continue;
    const float sy = s.ramp ? s.y0 + (s.y1 - s.y0) * glm::clamp((x - s.x0) / (s.x1 - s.x0), 0.f, 1.f) : s.y0;
    if (sy <= y + up && sy > bh) { bh = sy; best = &s; } }
  h = bh; return best; }
void Mall::collide(glm::vec3& p, float r, float hgt, bool onRamp) const {
  const float y0 = p.y + .1f, y1 = p.y + hgt;
  for (const Collider& c : cols_) { if (c.noRamp && onRamp) continue; if (y1 < c.mn.y || y0 > c.mx.y) continue;
    const float cx = glm::clamp(p.x, c.mn.x, c.mx.x), cz = glm::clamp(p.z, c.mn.z, c.mx.z); const float dx = p.x - cx, dz = p.z - cz, d2 = dx * dx + dz * dz;
    if (d2 < r * r) { if (d2 > 1e-8f) { const float d = std::sqrt(d2); p.x = cx + dx / d * r; p.z = cz + dz / d * r; }
      else { const float ex = std::min(p.x - c.mn.x, c.mx.x - p.x), ez = std::min(p.z - c.mn.z, c.mx.z - p.z);
        if (ex < ez) p.x = (p.x - c.mn.x < c.mx.x - p.x) ? c.mn.x - r : c.mx.x + r; else p.z = (p.z - c.mn.z < c.mx.z - p.z) ? c.mn.z - r : c.mx.z + r; } } }
  p.x = glm::clamp(p.x, -SD + .4f, SD - .4f); p.z = glm::clamp(p.z, -ZM + .6f, ZM - .6f); }
bool Mall::rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t) const {
  float best = maxT; bool hit = false;
  for (const Collider& c : cols_) { float t0 = 0, t1 = best; bool ok = true;
    for (int a = 0; a < 3 && ok; a++) { if (std::fabs(d[a]) < 1e-7f) { if (o[a] < c.mn[a] || o[a] > c.mx[a]) ok = false; continue; }
      float ta = (c.mn[a] - o[a]) / d[a], tb = (c.mx[a] - o[a]) / d[a]; if (ta > tb) std::swap(ta, tb); t0 = std::max(t0, ta); t1 = std::min(t1, tb); if (t0 > t1) ok = false; }
    if (ok && t0 < best) { best = t0; hit = true; } }
  t = best; return hit; }
}  // namespace tlr
