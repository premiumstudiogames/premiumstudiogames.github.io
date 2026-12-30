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
struct Store { const char* n; uint32_t c; int k; };   // k: 0 market · 1 clothes · 2 tech · 3 books · 4 café / restaurant · 5 closed (shutter)
const Store STORES[16] = {{"MEGA MART", 0xe8b81a, 0}, {"GLOBAL FASHION", 0xc23a8a, 1}, {"TECH CITY", 0x1f7fd1, 2}, {"GLOBAL BOOKS", 0x2f5fb0, 3}, {"URBAN WEAR", 0xd0d0d0, 1},
  {"CAFE UNIVERSE", 0xc98a4a, 4}, {"متجر محمد", 0x3aa86a, 0}, {"BURGER HOUSE", 0xc42026, 4}, {"TOY PLANET", 0xe0457a, 0}, {"مكتبة الصدى", 0xc08a40, 3}, {"عطور الليل", 0x9a5ac0, 1},
  {"SHOE ZONE", 0x1f8a56, 0}, {"", 0x2b2f3a, 5}, {"PHONE CENTER", 0x2a9ad0, 2}, {"قهوة المساء", 0xb07a3a, 4}, {"ساعات الذهب", 0xd8b040, 1}};
const Store FOOD[10] = {{"مطعم البيت الشامي", 0xd08a30, 4}, {"SUSHI GO", 0xe04050, 4}, {"PIZZA ROMA", 0xd03a2a, 4}, {"مندي الريف", 0xc8a050, 4}, {"STEAK HOUSE", 0xa05030, 4},
  {"NOODLE BAR", 0xe0a020, 4}, {"مطعم البحر", 0x2a8ad0, 4}, {"BURGER HOUSE", 0xc42026, 4}, {"حلويات الشرق", 0xd070a0, 4}, {"CAFE UNIVERSE", 0xc98a4a, 4}};
glm::vec3 rgb(uint32_t c) { return glm::vec3((c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f); }
const float BRIDGES[2] = {-27.5f, 27.5f};
const float CORR[2] = {-27.5f, 27.5f};   // the service corridors between the rows of shops
float shopZ(int i) { const int g = i / 5, k = i % 5; return -80 + g * 55 + 5 + k * 10; }   // 15 shops a side: 5 · corridor · 5 · corridor · 5
// the escalators: two banks; in each, the flight up beside the flight down (same span, opposite steps), and the next floor's pair
// right beside the landing (the way real malls stack them)
struct Esc { int f; float z; int dir; bool up; };
std::vector<Esc> escList() { std::vector<Esc> e; for (float z0 : {-8.f, -56.f}) for (int f = 0; f < FL - 1; f++) { const int dir = f % 2 ? -1 : 1; const float o = (f % 2) * 2.6f;
    e.push_back({f, z0 - 3.9f + o, dir, true}); e.push_back({f, z0 + 1.3f + o, dir, false}); } return e; }
// what's behind each corridor door (floor, side -1 west / +1 east, corridor 0 south / 1 north)
const char* roomName(int f, int s, int c) {
  static const char* W[5][2] = {{"غرفة الحارس", "دورات المياه"}, {"غرفة الكهرباء", "دورات المياه"}, {"غرفة المراقبة", "دورات المياه"}, {"غرفة التكييف", "دورات المياه"}, {"مخزن السينما", "دورات المياه"}};
  static const char* Ea[5][2] = {{"المستودع", "الجراج"}, {"غرفة الموظفين", "المستودع"}, {"مكتب الإدارة", "المستودع"}, {"غرفة الموظفين", "المستودع"}, {"مطبخ المطاعم", "مخزن الملاهي"}};
  return s < 0 ? W[f][c] : Ea[f][c]; }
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

void Mall::beginLooks() {
  looks_.clear(); batches_.clear(); batchOf_.clear(); cols_.clear(); surfs_.clear(); lamps_.clear(); pickups.clear(); regions.clear(); doors.clear(); lifts.clear(); enemySpots.clear(); stairs.clear();
  auto T = [&](int m, glm::vec3 col = glm::vec3(1)) { Look l; l.mat = m; l.color = col; return look(l); };
  auto C = [&](glm::vec3 col, float rough, float metal = 0) { Look l; l.color = col; l.rough = rough; l.metal = metal; return look(l); };
  auto E = [&](glm::vec3 col, float k) { Look l; l.color = glm::vec3(.02f); l.emissive = col; l.emK = k; l.rough = .4f; return look(l); };
  L_marble = T(M_MARBLE); L_marbleDark = T(M_MARBLE_DARK); L_ceil = T(M_CEIL); L_slab = T(M_CONCRETE, glm::vec3(.8f)); L_wall = T(M_PLASTER); L_wallDark = T(M_PLASTER, glm::vec3(.25f));
  { Look l; l.color = glm::vec3(.62f, .72f, .70f); l.opacity = .16f; l.blend = true; l.rough = .16f; l.cast = false; L_glass = look(l); }
  L_steel = T(M_STEEL); L_alu = T(M_ALU); L_dark = C(glm::vec3(.035f), .5f); L_rubber = T(M_RUBBER); L_step = T(M_STEP); L_shop = T(M_TILE_SHOP); L_wood = T(M_WOOD); L_shutter = T(M_SHUTTER);
  L_fascia = C(glm::vec3(.08f, .085f, .09f), .35f, .8f); L_plant = C(glm::vec3(.05f, .14f, .05f), .7f); L_plant2 = C(glm::vec3(.07f, .17f, .06f), .65f); L_soil = T(M_SOIL);
  { Look l; l.color = glm::vec3(.02f, .03f, .035f); l.rough = .05f; L_water = look(l); }
  L_lampOn = E(glm::vec3(1, .93f, .82f), 5); L_lampOff = C(glm::vec3(.22f), .3f, .6f); L_panel = E(glm::vec3(1, .96f, .88f), 2.5f); L_screen = E(glm::vec3(.55f, .78f, 1), 2.5f); L_screenOff = C(glm::vec3(.015f), .15f);
  L_white = C(glm::vec3(.85f), .3f); L_carpet = T(M_CARPET); L_fabric = T(M_FABRIC); L_mannequin = C(glm::vec3(.78f, .75f, .72f), .35f);
  L_emerg = E(glm::vec3(1, .2f, .15f), 4); L_tape = C(glm::vec3(.03f), .35f); L_tapeLabel = E(glm::vec3(1, .25f, .2f), .6f); L_batt = C(glm::vec3(.1f, .35f, .2f), .3f, .5f);
  L_ammo = C(glm::vec3(.36f, .3f, .15f), .6f); L_ammoLabel = C(glm::vec3(.8f, .6f, .2f), .4f); L_med = C(glm::vec3(.85f), .4f); L_medCross = C(glm::vec3(.7f, .04f, .05f), .5f);
  { Look l; l.color = glm::vec3(.04f, .05f, .07f); l.opacity = .35f; l.blend = true; l.rough = .06f; l.cast = false; L_sky = look(l); }
  L_concrete = T(M_CONCRETE); L_doorWood = T(M_WOOD, glm::vec3(.7f, .6f, .5f)); L_doorMetal = C(glm::vec3(.32f, .34f, .36f), .45f, .7f); L_red = C(glm::vec3(.35f, .02f, .02f), .5f);
  L_seat = C(glm::vec3(.30f, .03f, .05f), .85f); L_cinemaScreen = E(glm::vec3(.6f, .65f, .75f), .35f);
  for (int i = 0; i < 4; i++) { static const glm::vec3 A[4] = {{1, .2f, .6f}, {.2f, .8f, 1}, {1, .8f, .2f}, {.4f, 1, .4f}}; L_arcade[i] = E(A[i], 2.5f); }
  for (int i = 0; i < 12; i++) L_led[i] = E(rgb(STORES[i].c), 3);
  { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 2.5f; l.tex = texSign("EXIT  مخرج", 0xff2a3a, 0x1a0505, 512, 128); L_exit = look(l); }
  { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 2.5f; l.tex = texSign("EXIT  مخرج", 0x2aff6a, 0x051a0a, 512, 128); L_exitOn = look(l); }
  for (int k = 0; k < 3; k++) { Look l; l.tex = texProducts(k, 17 + k * 31); l.rough = .7f; shelfLook_[k] = look(l); }
}
void Mall::finish() {
  for (Batch& b : batches_) { if (b.md.v.empty()) continue; glm::vec3 mn(1e9f), mx(-1e9f); for (auto& v : b.md.v) { mn = glm::min(mn, v.p); mx = glm::max(mx, v.p); }
    b.md.bmin = mn; b.md.bmax = mx; b.mn = mn; b.mx = mx; b.gpu = pge::upload(b.md, false, false); b.md = pge::MeshData(); }
}
void Mall::build(int quality) {
  (void)quality; custom = false; floors = FL; tapeCount = 5; exitZone = {-5.8f, 5.8f, -84, -82.4f}; exitFloor = 0; bounds = {-RX, RX, -ZM, ZM}; spawn = {0, 0, 74}; spawnYaw = 0;
  beginLooks();
  for (int i = 0; i < 16; i++) { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = STORES[i].k == 5 ? 0 : 2.2f; l.tex = STORES[i].k == 5 ? 0 : texSign(STORES[i].n, STORES[i].c, 0x121316, 512, 96); signLook_[i] = look(l); }
  floorsAndRoof(); stores(); service(); topFloor(); escalators(); ground0(); details(); place();
  finish();
}

// ---------------------------------------------------------------- an escalator / stairs: the steps (walkable), the truss, balustrades, handrails
void Mall::ramp(int lk, float xa, float ya, float xb, float yb, float z, float hw, float carry, bool alongZ) {
  if (alongZ) {   // the developer's maps: along z (a rotated copy of the x case)
    pge::MeshData& m = md(lk, {z, (ya + yb) / 2, (xa + xb) / 2}); const unsigned b = (unsigned)m.v.size(); const float L = std::hypot(xb - xa, yb - ya);
    const glm::vec3 n = glm::normalize(glm::vec3(0, std::fabs(xb - xa), -(yb - ya) * (xb > xa ? 1 : -1)));
    m.v.push_back({{z - hw, ya + .02f, xa}, n, {0, 0}}); m.v.push_back({{z + hw, ya + .02f, xa}, n, {2 * hw, 0}}); m.v.push_back({{z + hw, yb + .02f, xb}, n, {2 * hw, L}}); m.v.push_back({{z - hw, yb + .02f, xb}, n, {0, L}});
    if (xb > xa) for (unsigned i : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(b + i); else for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) m.i.push_back(b + i);
    Surf s; s.axis = 1; s.x0 = z - hw; s.x1 = z + hw; s.z0 = std::min(xa, xb); s.z1 = std::max(xa, xb); s.ramp = true; s.y0 = xb > xa ? ya : yb; s.y1 = xb > xa ? yb : ya; s.carry = carry; surfs_.push_back(s);
    return; }
  pge::MeshData& m = md(lk, {0, (ya + yb) / 2, z}); const unsigned b = (unsigned)m.v.size(); const int dir = xb > xa ? 1 : -1; const glm::vec3 n = glm::normalize(glm::vec3(-(yb - ya) * dir, std::fabs(xb - xa), 0));
  const float L = std::hypot(xb - xa, yb - ya);
  m.v.push_back({{xa, ya + .02f, z - hw}, n, {0, 0}}); m.v.push_back({{xb, yb + .02f, z - hw}, n, {L, 0}}); m.v.push_back({{xb, yb + .02f, z + hw}, n, {L, 2 * hw}}); m.v.push_back({{xa, ya + .02f, z + hw}, n, {0, 2 * hw}});
  if (dir > 0) for (unsigned i : {0u, 2u, 1u, 0u, 3u, 2u}) m.i.push_back(b + i); else for (unsigned i : {0u, 1u, 2u, 0u, 2u, 3u}) m.i.push_back(b + i);
  Surf s; s.x0 = std::min(xa, xb); s.x1 = std::max(xa, xb); s.z0 = z - hw; s.z1 = z + hw; s.ramp = true; s.y0 = dir > 0 ? ya : yb; s.y1 = dir > 0 ? yb : ya; s.carry = carry; surfs_.push_back(s); }

void Mall::door(glm::vec3 hinge, float w, float h, int axis, float sign, const std::string& name, int lk, bool locked) {
  Door d; d.hinge = hinge; d.width = w; d.height = h; d.axis = axis; d.sign = sign; d.name = name; d.locked = locked; (void)lk;
  // the leaf's collider (closed): axis 0 = the leaf runs along z, 1 = along x
  if (axis == 0) col(hinge.x - .05f, hinge.x + .05f, hinge.y, hinge.y + h, std::min(hinge.z, hinge.z + w), std::max(hinge.z, hinge.z + w)); else col(std::min(hinge.x, hinge.x + w), std::max(hinge.x, hinge.x + w), hinge.y, hinge.y + h, hinge.z - .05f, hinge.z + .05f);
  cols_.back().door = (int)doors.size(); d.col = (int)cols_.size() - 1; doors.push_back(d); }

// ---------------------------------------------------------------- floors, ceilings, columns, railings, the roof
void Mall::floorsAndRoof() {
  // railings have gaps where escalators land and at the bridges
  std::vector<glm::vec4> gaps;
  for (const Esc& e : escList()) { const int sBot = -e.dir, sTop = e.dir; if (e.f > 0) gaps.push_back({(float)e.f, (float)sBot, e.z - 1.35f, e.z + 1.35f}); gaps.push_back({(float)e.f + 1, (float)sTop, e.z - 1.35f, e.z + 1.35f}); }
  for (int f = 1; f < FL; f++) for (float z : BRIDGES) for (int s : {-1, 1}) gaps.push_back({(float)f, (float)s, z - 2.1f, z + 2.1f});
  for (int f = 0; f < FL; f++) {
    const float y = f * FH;
    if (f == 0) { for (int zs = 0; zs < 7; zs++) box(L_marble, {0, -.05f, -ZM + 12 + zs * 24}, {2 * WX, .1f, 24}); surf({-WX, WX, -ZM, ZM, 0, 0}); }
    else { for (int s : {-1, 1}) for (int zs = 0; zs < 7; zs++) { box(L_marble, {s * (VX + WX) / 2, y - .05f, -ZM + 12 + zs * 24}, {WX - VX, .1f, 24}); box(L_slab, {s * (VX + SD) / 2, y - .5f, -ZM + 12 + zs * 24}, {SD - VX, .8f, 24}); }
      for (int s : {-1, 1}) surf({s > 0 ? VX : -WX, s > 0 ? WX : -VX, -ZM, ZM, y, y});
      for (float z : BRIDGES) { box(L_marble, {0, y - .05f, z}, {2 * VX, .1f, 4}); box(L_slab, {0, y - .5f, z}, {2 * VX, .8f, 4}); surf({-VX, VX, z - 2, z + 2, y, y}); regions.push_back({f, -VX, VX, z - 2, z + 2, "الجسر", 4}); }
      for (int s : {-1, 1}) box(L_fascia, {s * (VX + .02f), y - .45f, 0}, {.06f, .9f, 2 * ZM}); }
    // walkways and lobby on the map
    if (f == 0) regions.push_back({0, -WX, WX, -ZM, ZM, "اللوبي", 0}); else for (int s : {-1, 1}) regions.push_back({f, s > 0 ? VX : -WX, s > 0 ? WX : -VX, -ZM, ZM, "الممشى", 0});
    const float cy = f == FL - 1 ? FL * FH - .05f : (f + 1) * FH - .9f;
    for (int s : {-1, 1}) for (int zs = 0; zs < 7; zs++) box(L_ceil, {s * (VX + WX) / 2, cy, -ZM + 12 + zs * 24}, {WX - VX, .06f, 24});
    if (f < FL - 1) for (float z : BRIDGES) box(L_ceil, {0, cy, z}, {2 * VX, .06f, 4});
    if (f > 0) for (int s : {-1, 1}) {
      std::vector<glm::vec2> g; for (auto& q : gaps) if ((int)q.x == f && (int)q.y == s) g.push_back({q.z, q.w}); std::sort(g.begin(), g.end(), [](auto a, auto b) { return a.x < b.x; });
      float z0 = -ZM; std::vector<glm::vec2> segs; for (auto& q : g) { if (q.x > z0) segs.push_back({z0, q.x}); z0 = std::max(z0, q.y); } segs.push_back({z0, ZM});
      for (auto& sg : segs) { const float L = sg.y - sg.x, zc = (sg.x + sg.y) / 2; if (L < .05f) continue;
        for (float zz = sg.x; zz < sg.y - .01f; zz += 1.6f) { const float l2 = std::min(1.6f, sg.y - zz); box(L_glass, {s * VX, y + .56f, zz + l2 / 2}, {.02f, 1.0f, l2 - .03f}); box(L_steel, {s * VX, y + .56f, zz + l2 - .01f}, {.05f, 1.06f, .04f}); }
        box(L_steel, {s * VX, y + 1.08f, zc}, {.06f, .05f, L}); box(L_steel, {s * VX, y + 1.08f, zc}, {.05f, .06f, L}); box(L_steel, {s * VX, y + .03f, zc}, {.06f, .06f, L});
        col(s * VX - .12f, s * VX + .12f, y - .2f, y + 1.3f, sg.x, sg.y); } }
  }
  for (float z = -72; z <= 72; z += 24) for (int s : {-1, 1}) { cyl(L_marble, {s * 10.7f, FL * FH / 2, z}, .55f, FL * FH, 32); col(s * 10.7f - .55f, s * 10.7f + .55f, -1, 99, z - .55f, z + .55f); }
  quad(L_sky, {0, FL * FH + .02f, 0}, 2 * VX, 2 * ZM, 0, -1.5707963f, false);
  for (float z = -80; z <= 80; z += 8) box(L_steel, {0, FL * FH - .15f, z}, {2 * VX, .3f, .16f});
  for (float x : {-5.f, 0.f, 5.f}) box(L_steel, {x, FL * FH - .15f, 0}, {.16f, .3f, 2 * ZM});
  for (int s : {-1, 1}) box(L_slab, {s * (VX + RX + 1) / 2, FL * FH + .5f, 0}, {RX - VX + 1, 1, 2 * ZM + 2});
  for (int s : {-1, 1}) { for (int f = 0; f < FL; f++) box(L_wall, {0, f * FH + FH / 2, s * (ZM + .5f)}, {2 * RX + 2, FH, 1}); col(-RX - 2, RX + 2, -1, 99, s > 0 ? ZM : -ZM - 2, s > 0 ? ZM + 2 : -ZM); }
  for (int s : {-1, 1}) col(s > 0 ? RX : -RX - 2, s > 0 ? RX + 2 : -RX, -1, 99, -ZM, ZM);
  // the walkway lights: most dead tonight, the rest dim, a few dying; emergency lights over the store fronts
  Rng r(9090);
  for (int f = 0; f < FL; f++) { const float y = f == FL - 1 ? FL * FH - .1f : (f + 1) * FH - .95f;
    for (int s : {-1, 1}) for (float x : {12.4f, 17.4f}) for (float z = -82; z <= 82; z += 4) {
      const bool on = r() < .2f, flick = on && r() < .3f;
      if (!on) { cyl(L_lampOff, {s * x, y, z}, .14f, .03f, 14); continue; }
      int lk = L_lampOn; if (flick) { Look l = looks_[L_lampOn]; lk = look(l); } cyl(lk, {s * x, y, z}, .14f, .03f, 14);
      Lamp L; L.pos = {s * x, y - .12f, z}; L.type = 2; L.dir = {0, -1, 0}; L.cosOuter = std::cos(1.05f); L.color = glm::vec3(1, .88f, .72f); L.intensity = 9; L.range = 11; L.flicker = flick ? .6f + r() * .4f : 0; L.phase = r() * 50;
      L.fixture = flick ? lk : -1; lamp(L); } }
  for (int f = 0; f < FL; f++) for (int s : {-1, 1}) for (float z = -72; z <= 72; z += 24) { const float y = f * FH + 5.4f;
    box(L_emerg, {s * (WX - .1f), y, z + 6}, {.12f, .12f, .4f}); Lamp L; L.pos = {s * (WX - .4f), y, z + 6}; L.color = glm::vec3(1, .12f, .08f); L.intensity = 1.4f; L.range = 7; lamp(L); }
}

// ---------------------------------------------------------------- the shops: 15 a side a floor (5 · corridor · 5 · corridor · 5), walk-in
void Mall::stores() {
  Rng sr(33); openShops_.clear();
  for (int f = 0; f < FL; f++) for (int s : {-1, 1}) {
    const float base = f * FH, fh = f == FL - 1 ? 1.3f : FH - 5.9f;
    box(L_fascia, {s * (WX + .15f), base + 5 + fh / 2, 0}, {.3f, fh, 2 * ZM});
    for (int g = 0; g < 3; g++) for (int k = 0; k <= 5; k++) { if (f == FL - 1 && g == 0 && k > 0 && k < 5) continue; const float zd = -80 + g * 55 + k * 10; box(L_wall, {s * (WX + SD) / 2, base + 2.5f, zd}, {SD - WX, 5, .3f}); col(s > 0 ? WX : -SD, s > 0 ? SD : -WX, base - .5f, base + 5.2f, zd - .2f, zd + .2f); }
    for (float z0 : {-ZM, 80.f}) { box(L_wallDark, {s * (WX + SD) / 2, base + 2.5f, z0 + 2}, {SD - WX, 5, 4}); col(s > 0 ? WX : -SD, s > 0 ? SD : -WX, base - .5f, base + 5.2f, z0, z0 + 4); }
    for (int i = 0; i < 15; i++) {
      if (f == FL - 1 && i < 5) continue;   // the top floor's south rows: the cinema (west) and the amusement hall (east)
      const float z = shopZ(i); const float ry = s > 0 ? -1.5707963f : 1.5707963f;
      int t = sr() < .2f ? 12 : (int)(sr() * 16); if (t == 12 && f == 0 && i < 3) t = 0;
      Store st = STORES[t]; int signLk = signLook_[t];
      if (f == FL - 1) { const int fi = (i + (s > 0 ? 5 : 0)) % 10; st = FOOD[fi]; static int foodSign[10] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
        if (foodSign[fi] < 0) { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 2.2f; l.tex = texSign(FOOD[fi].n, FOOD[fi].c, 0x121316, 512, 96); foodSign[fi] = look(l); } signLk = foodSign[fi]; }
      const bool dark = st.k == 5;
      regions.push_back({f, s > 0 ? WX : -SD, s > 0 ? SD : -WX, z - 5, z + 5, dark ? "محل مقفل" : st.n, 1});
      quad(signLk, {s * (WX - .02f), base + 5.62f, z}, 7.8f, 1.0f, ry);
      if (dark) { quad(L_shutter, {s * (WX + .05f), base + 2.5f, z}, 9.6f, 5, ry, 0, false); box(L_alu, {s * (WX + .05f), base + 5.05f, z}, {.25f, .25f, 9.8f});
        col(s > 0 ? WX - .1f : -WX - .2f, s > 0 ? WX + .2f : -WX + .1f, base - .5f, base + 5.2f, z - 5, z + 5); box(L_wallDark, {s * (WX + SD) / 2, base + 5, z}, {SD - WX, .06f, 9.6f}); continue; }
      openShops_.push_back({(float)f, (float)s, z});
      const bool lit = sr() < .45f; const int ledI = t < 12 ? t : t % 12;
      box(L_wall, {s * (SD - .05f), base + 2.5f, z}, {.1f, 5, 9.6f});
      box(L_shop, {s * (WX + SD) / 2, base + .005f, z}, {SD - WX, .01f, 9.6f}); surf({s > 0 ? WX : -SD, s > 0 ? SD : -WX, z - 5, z + 5, base, base});
      box(L_ceil, {s * (WX + SD) / 2, base + 5, z}, {SD - WX, .06f, 9.6f});
      for (float xx : {23.5f, 27.2f}) for (float dz : {-2.8f, 0.f, 2.8f}) box(lit ? L_panel : L_lampOff, {s * xx, base + 4.96f, z + dz}, {1.2f, .02f, .6f});
      if (lit) { box(L_led[ledI], {s * (WX + .25f), base + 4.9f, z}, {.05f, .05f, 9.4f}); box(L_led[ledI], {s * (SD - .15f), base + 4.9f, z}, {.05f, .05f, 9.4f});
        Lamp L; L.pos = {s * 25.3f, base + 4.4f, z}; L.color = glm::mix(glm::vec3(1, .95f, .85f), rgb(st.c), .45f); L.intensity = 5; L.range = 10; L.flicker = sr() < .15f ? .5f : 0; L.phase = sr() * 40; lamp(L); }
      for (int sz : {-1, 1}) { box(L_glass, {s * WX, base + 2.5f, z + sz * 3.2f}, {.02f, 5, 3.4f}); col(s * WX - .12f, s * WX + .12f, base - .5f, base + 5.2f, z + sz * 1.5f - (sz < 0 ? 3.5f : 0), z + sz * 1.5f + (sz > 0 ? 3.5f : 0));
        for (float zz : {1.5f, 4.9f}) box(L_alu, {s * WX, base + 2.5f, z + sz * zz}, {.12f, 5, .08f}); }
      box(L_alu, {s * WX, base + 4.95f, z}, {.14f, .12f, 9.6f});
      auto sideRow = [&](int kind) { for (int sz : {-1, 1}) { const float zw = z + sz * 4.55f;
          box(L_dark, {s * (WX + SD + 1.2f) / 2, base + 1.15f, zw - sz * .25f}, {SD - WX - 1.2f, 2.3f, .5f});
          quad(shelfLook_[kind], {s * (WX + SD + 1.2f) / 2, base + 1.15f, zw - sz * .51f}, SD - WX - 1.3f, 2.1f, sz > 0 ? 3.14159f : 0);
          col(s * (WX + .6f), s * SD, base - .5f, base + 2.4f, std::min(zw, zw - sz * .55f), std::max(zw, zw - sz * .55f)); }
        quad(shelfLook_[kind], {s * (SD - .11f), base + 1.15f, z}, 8.8f, 2.2f, ry); };
      auto counter = [&]() { box(L_wood, {s * 28.6f, base + .52f, z + 2.2f}, {1, 1.05f, 2.6f}); box(L_marbleDark, {s * 28.6f, base + 1.07f, z + 2.2f}, {1.05f, .05f, 2.65f}); col(s * 28.1f, s * 29.1f, base - .5f, base + 1.2f, z + .9f, z + 3.5f); };
      if (st.k == 0 || st.k == 3) { const int kind = st.k == 3 ? 0 : 1; sideRow(kind);
        for (float dx : {23.6f, 26.6f}) { box(L_dark, {s * dx, base + .75f, z - .6f}, {1, 1.5f, 4.4f}); for (int side : {-1, 1}) quad(shelfLook_[kind], {s * dx + side * .51f, base + .75f, z - .6f}, 4.3f, 1.4f, side * 1.5707963f);
          col(s * (dx - .55f), s * (dx + .55f), base - .5f, base + 1.6f, z - 2.8f, z + 1.6f); }
        counter(); }
      else if (st.k == 1) { sideRow(2);
        for (float dx : {23.4f, 26.4f}) { box(L_steel, {s * dx, base + 1.5f, z - .6f}, {.04f, .04f, 2.8f}); for (float zz : {-2.f, .8f}) box(L_steel, {s * dx, base + .75f, z + zz}, {.04f, 1.5f, .04f});
          for (int q = 0; q < 8; q++) box(L_fabric, {s * dx, base + 1.1f, z - 1.8f + q * .3f}, {.36f, .8f, .05f});
          col(s * (dx - .3f), s * (dx + .3f), base - .5f, base + 1.6f, z - 2.1f, z + 1.f); }
        for (int q = 0; q < 3; q++) { const glm::vec3 p(s * (21.3f + q * .12f), base, z - 1.2f + q * 1.2f);
          box(L_mannequin, p + glm::vec3(0, .45f, 0), {.22f, .9f, .32f}); box(L_mannequin, p + glm::vec3(0, 1.2f, 0), {.24f, .62f, .42f}); cyl(L_mannequin, p + glm::vec3(0, 1.66f, 0), .1f, .24f, 12); box(L_steel, p + glm::vec3(0, .02f, 0), {.3f, .04f, .3f}); }
        counter(); }
      else if (st.k == 2) { for (int sz : {-1, 1}) for (int q = 0; q < 3; q++) { box(L_dark, {s * (22.5f + q * 2.3f), base + 2.6f, z + sz * 4.6f}, {1.6f, .95f, .05f}); quad(lit ? L_screen : L_screenOff, {s * (22.5f + q * 2.3f), base + 2.6f, z + sz * 4.57f}, 1.5f, .85f, sz > 0 ? 3.14159f : 0); }
        for (float dx : {23.5f, 26.5f}) { box(L_wood, {s * dx, base + .45f, z - .4f}, {1.4f, .9f, 3.2f}); for (int q = 0; q < 3; q++) box(L_dark, {s * dx, base + .91f, z - 1.4f + q * .9f}, {.5f, .02f, .35f});
          col(s * (dx - .7f), s * (dx + .7f), base - .5f, base + 1, z - 2, z + 1.2f); }
        counter(); }
      else { box(L_wood, {s * 28.9f, base + .55f, z}, {1.1f, 1.1f, 7}); box(L_marbleDark, {s * 28.9f, base + 1.12f, z}, {1.15f, .06f, 7.05f}); quad(shelfLook_[1], {s * (SD - .11f), base + 2.6f, z}, 7, 1.2f, ry); col(s * 28.3f, s * SD, base - .5f, base + 1.2f, z - 3.5f, z + 3.5f);
        for (float dx : {22.6f, 25.4f}) for (float dz : {-2.6f, 0.f, 2.6f}) { cyl(L_wood, {s * dx, base + .75f, z + dz}, .42f, .05f, 20); cyl(L_steel, {s * dx, base + .37f, z + dz}, .04f, .74f, 8);
          for (float cz : {-.7f, .7f}) { box(L_dark, {s * dx, base + .45f, z + dz + cz}, {.42f, .05f, .42f}); box(L_steel, {s * dx, base + .22f, z + dz + cz}, {.04f, .44f, .04f}); box(L_dark, {s * dx, base + .7f, z + dz + cz * 1.28f}, {.42f, .5f, .04f}); }
          col(s * (dx - .45f), s * (dx + .45f), base - .5f, base + .9f, z + dz - .45f, z + dz + .45f); } }
    } }
}

// ---------------------------------------------------------------- the service corridors and the rooms behind their doors
void Mall::service() {
  Rng r(707);
  for (int f = 0; f < FL; f++) for (int s : {-1, 1}) for (int c = 0; c < 2; c++) {
    const float base = f * FH, zc = CORR[c]; const std::string name = roomName(f, s, c); const bool garage = name == "الجراج";
    const float rz0 = garage ? zc - 8 : zc - 5.5f, rz1 = garage ? zc + 8 : zc + 5.5f;
    // the corridor: tiles, a low ceiling, a tube light; its sign over the walkway
    box(L_shop, {s * (WX + SD) / 2, base + .005f, zc}, {SD - WX, .01f, 4.6f}); surf({s > 0 ? WX : -SD, s > 0 ? SD : -WX, zc - 2.5f, zc + 2.5f, base, base});
    box(L_ceil, {s * (WX + SD) / 2, base + 3.5f, zc}, {SD - WX, .06f, 4.6f}); box(L_wall, {s * (WX + SD) / 2, base + 4.25f, zc}, {SD - WX, 1.5f, 4.6f});
    regions.push_back({f, s > 0 ? WX : -SD, s > 0 ? SD : -WX, zc - 2.5f, zc + 2.5f, "ممر " + name, 2});
    { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 1.8f; l.tex = texSign(name, 0xf0f0f0, 0x16324a, 512, 96); const int lk = look(l); quad(lk, {s * (WX - .02f), base + 3.9f, zc}, 4.2f, .8f, s > 0 ? -1.5707963f : 1.5707963f); }
    const bool corrLit = r() < .5f; box(corrLit ? L_panel : L_lampOff, {s * 25, base + 3.46f, zc}, {3.6f, .03f, .25f});
    if (corrLit) { Lamp L; L.pos = {s * 25, base + 3.2f, zc}; L.color = glm::vec3(.85f, .95f, 1); L.intensity = 3; L.range = 7; L.flicker = r() < .5f ? .7f : 0; L.phase = r() * 30; lamp(L); }
    // the end wall at SD with the door opening (1.2 m), the door itself (opens into the room)
    for (int sd : {-1, 1}) { const float a = zc + sd * .6f, b = zc + sd * 2.5f; box(L_wall, {s * SD, base + 1.75f, (a + b) / 2}, {.2f, 3.5f, std::fabs(b - a)}); col(s * SD - .12f, s * SD + .12f, base - .5f, base + 3.6f, std::min(a, b), std::max(a, b)); }
    box(L_wall, {s * SD, base + 2.85f, zc}, {.2f, 1.3f, 1.2f}); box(L_doorMetal, {s * SD, base + 2.17f, zc}, {.24f, .06f, 1.3f});
    for (int sd : {-1, 1}) box(L_doorMetal, {s * SD, base + 1.1f, zc + sd * .62f}, {.24f, 2.2f, .05f});
    door({s * SD, base, zc - .6f}, 1.2f, 2.15f, 0, (float)s, name, garage ? L_doorMetal : L_doorWood, false);
    // the room: walls, floor, ceiling, its things, a light (if it still works)
    const float x0 = s > 0 ? SD : -RX, x1 = s > 0 ? RX : -SD, xm = (x0 + x1) / 2, rh = garage ? 4.2f : 3.2f;
    box(garage ? L_concrete : L_shop, {xm, base + .005f, (rz0 + rz1) / 2}, {RX - SD, .01f, rz1 - rz0}); surf({x0, x1, rz0, rz1, base, base});
    box(garage ? L_slab : L_ceil, {xm, base + rh, (rz0 + rz1) / 2}, {RX - SD, .06f, rz1 - rz0});
    for (float zw : {rz0, rz1}) { box(L_wall, {xm, base + rh / 2, zw}, {RX - SD, rh, .2f}); col(x0, x1, base - .5f, base + rh, zw - .12f, zw + .12f); }
    box(L_wall, {s * RX, base + rh / 2, (rz0 + rz1) / 2}, {.2f, rh, rz1 - rz0});
    for (int sd : {-1, 1}) { const float a = sd < 0 ? rz0 : zc + .6f, b = sd < 0 ? zc - .6f : rz1; box(L_wall, {s * (SD + .12f), base + rh / 2, (a + b) / 2}, {.04f, rh, b - a}); }
    regions.push_back({f, x0, x1, rz0, rz1, name, 3});
    const bool lit = name == "غرفة الحارس" || name == "غرفة المراقبة" || r() < .35f;
    box(lit ? L_panel : L_lampOff, {xm, base + rh - .04f, (rz0 + rz1) / 2}, {1.2f, .03f, .6f});
    if (lit) { Lamp L; L.pos = {xm, base + rh - .3f, (rz0 + rz1) / 2}; L.color = garage ? glm::vec3(.8f, .95f, 1) : glm::vec3(1, .93f, .8f); L.intensity = garage ? 6 : 3.5f; L.range = 9; L.flicker = r() < .4f ? .5f : 0; L.phase = r() * 20; lamp(L); }
    const float sx = (float)s;
    auto deskMonitors = [&](int n) { box(L_wood, {s * 37.8f, base + .75f, zc}, {1.2f, .05f, 4}); box(L_dark, {s * 37.8f, base + .37f, zc}, {1.1f, .74f, 3.8f}); col(sx * 37.2f, sx * 38.4f, base - .5f, base + .9f, zc - 2, zc + 2);
      for (int i = 0; i < n; i++) { const float z = zc - 1.5f + i * 1.f; box(L_dark, {s * 38.6f, base + 1.25f, z}, {.35f, .6f, .85f}); quad(L_screen, {s * 38.42f, base + 1.25f, z}, .75f, .5f, s > 0 ? -1.5707963f : 1.5707963f); }
      box(L_dark, {s * 36.6f, base + .45f, zc}, {.5f, .9f, .5f}); };
    if (name == "غرفة الحارس" || name == "غرفة المراقبة") { deskMonitors(4); for (int i = 0; i < 4; i++) box(L_doorMetal, {s * 39.6f, base + .95f, rz0 + 1 + i * .6f}, {.5f, 1.9f, .55f}); }
    else if (name == "مكتب الإدارة") { deskMonitors(1); box(L_wood, {s * 33, base + .4f, rz1 - .8f}, {2, .8f, .6f}); }
    else if (name.find("المستودع") != std::string::npos || name.find("مخزن") != std::string::npos || name.find("مطبخ") != std::string::npos) {
      for (float z : {rz0 + 1.f, rz1 - 1.f}) { box(L_steel, {xm, base + 1.2f, z}, {8, 2.4f, .8f}); col(x0 + 1, x1 - 1, base - .5f, base + 2.5f, z - .45f, z + .45f);
        for (int i = 0; i < 9; i++) for (int j = 0; j < 3; j++) if (r() < .7f) box(L_wood, {xm - 3.6f + i * .9f, base + .3f + j * .8f, z}, {.7f, .5f, .6f}, r() * .2f); } }
    else if (name == "دورات المياه") { for (int i = 0; i < 4; i++) { const float z = rz0 + 1.6f + i * 2.f; box(L_doorMetal, {s * 37.5f, base + 1, z - 1}, {5, 2, .05f}); box(L_white, {s * 39.2f, base + .4f, z}, {.6f, .8f, .5f}); }
      box(L_white, {s * 32, base + .85f, (rz0 + rz1) / 2}, {.6f, .1f, 6}); }
    else if (name == "غرفة الكهرباء" || name == "غرفة التكييف") { for (int i = 0; i < 6; i++) box(L_doorMetal, {s * 39.5f, base + 1, rz0 + 1.5f + i * 1.4f}, {.6f, 2, 1.2f}); box(L_steel, {xm, base + 2.9f, (rz0 + rz1) / 2}, {8, .4f, .4f}); }
    else if (garage) { for (float z : {zc - 4.5f, zc + 4.5f}) { box(L_concrete, {s * 35, base + 2.1f, z}, {.5f, 4.2f, .5f}); col(sx * 34.75f, sx * 35.25f, base - .5f, base + 4.3f, z - .25f, z + .25f); }
      for (int i = 0; i < 2; i++) { const float z = zc - 3 + i * 6; const glm::vec3 cb(s * 36.5f, base, z); Look l; l.color = i ? glm::vec3(.5f, .05f, .05f) : glm::vec3(.12f, .14f, .16f); l.rough = .25f; l.metal = .6f; const int ck = look(l);
        box(ck, cb + glm::vec3(0, .65f, 0), {4.4f, .7f, 1.8f}); box(ck, cb + glm::vec3(-.2f, 1.25f, 0), {2.4f, .55f, 1.7f}); box(L_glass, cb + glm::vec3(-.2f, 1.25f, 0), {2.42f, .45f, 1.72f});
        for (float wx : {-1.4f, 1.4f}) for (float wz : {-.9f, .9f}) cyl(L_rubber, cb + glm::vec3(wx, .35f, wz), .35f, .25f, 14);
        col(cb.x - 2.2f, cb.x + 2.2f, base - .5f, base + 1.6f, z - .9f, z + .9f); } }
    else { box(L_wood, {xm, base + .75f, (rz0 + rz1) / 2}, {2.4f, .05f, 1.2f}); for (int i = 0; i < 4; i++) box(L_dark, {xm - .9f + (i % 2) * 1.8f, base + .45f, (rz0 + rz1) / 2 + (i < 2 ? -.9f : .9f)}, {.45f, .9f, .45f}); col(xm - 1.2f, xm + 1.2f, base - .5f, base + .9f, (rz0 + rz1) / 2 - .6f, (rz0 + rz1) / 2 + .6f); }
  }
}

// ---------------------------------------------------------------- the top floor: the cinema (west), the amusement hall (east), restaurants
void Mall::topFloor() {
  const int f = FL - 1; const float base = f * FH, z0 = -80, z1 = -30, zm = (z0 + z1) / 2;
  for (int s : {-1, 1}) {
    const float x0 = s > 0 ? WX : -SD, x1 = s > 0 ? SD : -WX, xm = (x0 + x1) / 2; const bool cinema = s < 0; const std::string name = cinema ? "السينما" : "الملاهي";
    regions.push_back({f, x0, x1, z0, z1, name, 4});
    { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 2.6f; l.tex = texSign(cinema ? "CINEMA  سينما" : "FUN ZONE  ملاهي", cinema ? 0xffd040 : 0x40e0ff, 0x101010, 1024, 160); const int lk = look(l);
      quad(lk, {s * (WX - .02f), base + 5.62f, zm}, 14, 1.3f, s > 0 ? -1.5707963f : 1.5707963f); }
    box(cinema ? L_carpet : L_shop, {xm, base + .005f, zm}, {SD - WX, .01f, z1 - z0}); surf({x0, x1, z0, z1, base, base});
    box(L_ceil, {xm, base + 5, zm}, {SD - WX, .06f, z1 - z0}); box(L_wall, {s * (SD - .05f), base + 2.5f, zm}, {.1f, 5, z1 - z0});
    // the front: glass with two openings
    for (float a : {-80.f, -62.f, -48.f}) { const float b = a == -80.f ? -66.f : a == -62.f ? -52.f : -30.f; box(L_glass, {s * WX, base + 2.5f, (a + b) / 2}, {.02f, 5, b - a}); col(s * WX - .12f, s * WX + .12f, base - .5f, base + 5.2f, a, b); }
    if (cinema) {   // the screen hall: rows of red seats stepping up, the big pale screen, the projector's light
      box(L_dark, {xm, base + 2.5f, z0 + .3f}, {SD - WX, 5, .4f}); quad(L_cinemaScreen, {xm, base + 2.7f, z0 + .55f}, 8.4f, 3.6f, 0);
      for (int row = 0; row < 8; row++) { const float z = z0 + 6 + row * 2.2f, y = base + row * .18f; if (row) { box(L_carpet, {xm, y - .09f, z}, {SD - WX - 1.5f, .18f, 2.2f}); }
        for (int i = 0; i < 10; i++) { const float x = x0 + 1.2f + i * .8f; box(L_seat, {x, y + .25f, z}, {.6f, .5f, .55f}); box(L_seat, {x, y + .6f, z + .3f}, {.6f, .7f, .12f}); }
        col(x0 + .8f, x1 - .8f, y - .5f, y + .8f, z - .3f, z + .4f); }
      box(L_wood, {xm, base + .55f, -36}, {6, 1.1f, .8f}); col(xm - 3, xm + 3, base - .5f, base + 1.2f, -36.4f, -35.6f);   // the ticket counter
      Lamp L; L.pos = {xm, base + 4.4f, -40}; L.type = 2; L.dir = glm::normalize(glm::vec3(0, -.3f, -1)); L.cosOuter = std::cos(.5f); L.color = glm::vec3(.75f, .8f, 1); L.intensity = 6; L.range = 45; L.flicker = .3f; lamp(L); }
    else {   // arcade machines glowing in rows, a bumper-car floor, claw machines
      for (int row = 0; row < 2; row++) for (int i = 0; i < 7; i++) { const float z = z0 + 3 + i * 2.2f, x = s * (row ? 28.8f : 26.2f); const int c = (row * 7 + i) % 4;
        box(L_dark, {x, base + .9f, z}, {.9f, 1.8f, .8f}); quad(L_arcade[c], {x - s * .46f, base + 1.35f, z}, .6f, .45f, s > 0 ? -1.5707963f : 1.5707963f, -.3f); col(x - .45f, x + .45f, base - .5f, base + 1.9f, z - .4f, z + .4f); }
      box(L_fascia, {s * 24.5f, base + .02f, -50}, {7, .04f, 14}); for (float bz : {-50.f, -43.f, -57.f}) box(L_rubber, {s * 24.5f, base + .25f, bz}, {7, .5f, .3f});
      for (int i = 0; i < 5; i++) { const glm::vec3 p(s * (22 + (i % 3) * 2.2f), base, -53 + (i / 3) * 5.f); Look l; l.color = rgb(STORES[(i * 3) % 12].c); l.rough = .3f; l.metal = .3f; const int ck = look(l);
        box(ck, p + glm::vec3(0, .35f, 0), {1.4f, .5f, 1}); cyl(L_rubber, p + glm::vec3(0, .15f, 0), .8f, .3f, 18); col(p.x - .75f, p.x + .75f, base - .5f, base + .7f, p.z - .6f, p.z + .6f); }
      for (int i = 0; i < 3; i++) { const float z = -34 - i * 1.4f; box(L_glass, {s * 21.5f, base + 1.4f, z}, {.9f, 1.4f, .9f}); box(L_red, {s * 21.5f, base + .35f, z}, {.95f, .7f, .95f}); col(s * 21.05f, s * 21.95f, base - .5f, base + 2.1f, z - .45f, z + .45f); }
      Lamp L; L.pos = {s * 25, base + 3.5f, -60}; L.color = glm::vec3(.8f, .4f, 1); L.intensity = 4; L.range = 14; L.flicker = .4f; lamp(L);
      Lamp L2 = L; L2.pos.z = -42; L2.color = glm::vec3(.3f, .8f, 1); lamp(L2); }
  }
}

// ---------------------------------------------------------------- escalators: up and down side by side, the next pair beside the landing
void Mall::escalators() {
  for (const Esc& e : escList()) {
    const float x0 = -e.dir * VX, x1 = e.dir * VX, y0 = e.f * FH, y1 = y0 + FH, z = e.z, hw = 1.1f;
    ramp(L_step, x0, y0, x1, y1, z, hw, (e.up ? 1.f : -1.f) * e.dir * .7f);
    stairs.push_back({e.f, {x0 - e.dir * 1.3f, y0, z}, {x1 + e.dir * 1.5f, y1, z}});
    slant(L_fascia, {x0, y0, 0}, {x1, y1, 0}, z, 2.5f, 1.1f, 0, -.62f);
    for (int sz : {-1, 1}) { slant(L_glass, {x0, y0 + .55f, 0}, {x1, y1 + .55f, 0}, z, .02f, 1, sz * 1.2f); slant(L_rubber, {x0, y0 + 1.08f, 0}, {x1, y1 + 1.08f, 0}, z, .08f, .12f, sz * 1.2f);
      slant(L_steel, {x0, y0 + .04f, 0}, {x1, y1 + .04f, 0}, z, .1f, .16f, sz * 1.2f); }
    box(L_steel, {x0 - e.dir * .6f, y0 + .015f, z}, {1.2f, .03f, 2.3f}); box(L_steel, {x1 + e.dir * .6f, y1 + .015f, z}, {1.2f, .03f, 2.3f});
    // a little arrow plate at the bottom: green going up, red going down
    { Look l; l.color = glm::vec3(.02f); l.emissive = e.up ? glm::vec3(.1f, 1, .3f) : glm::vec3(1, .15f, .1f); l.emK = 1.5f; const int lk = look(l); box(lk, {x0 - e.dir * 1.05f, y0 + .9f, z + 1.25f}, {.15f, .25f, .03f}); }
    if (e.f == 0) { const float xs = x0 + e.dir * .5f, xe = x0 + e.dir * 6.8f; col(std::min(xs, xe), std::max(xs, xe), -1, 2.2f, z - 1.25f, z + 1.25f, true); }
    regions.push_back({e.f, -VX, VX, z - 1.2f, z + 1.2f, e.up ? "سلم كهربائي ↑" : "سلم كهربائي ↓", 4});
  }
}

// ---------------------------------------------------------------- the ground floor: fountain, planters, benches, food court, kiosk, south gate
void Mall::ground0() {
  cyl(L_marbleDark, {0, .3f, 16}, 3.8f, .6f, 48, 3.6f); cyl(L_water, {0, .28f, 16}, 3.5f, .02f, 48); cyl(L_marbleDark, {0, 1.2f, 16}, .6f, 2.4f, 20, .35f); col(-3.8f, 3.8f, -1, 1, 12.2f, 19.8f);
  regions.push_back({0, -4, 4, 12, 20, "النافورة", 4}); regions.push_back({0, -VX, VX, 58, 80, "الفود كورت", 4}); regions.push_back({0, -6, 6, -84, -78, "المخرج الجنوبي", 4}); regions.push_back({0, -2, 2, -32, -28, "الاستعلامات", 4});
  Rng r(5);
  const float PL[6][2] = {{-6, 36}, {6, 36}, {-6, -70}, {6, -70}, {-6, 50}, {6, 50}};
  for (auto& p : PL) { const float x = p[0], z = p[1]; box(L_marbleDark, {x, .42f, z}, {2.4f, .85f, 5}); box(L_soil, {x, .86f, z}, {2.2f, .02f, 4.8f});
    for (int i = 0; i < 16; i++) { const float sx = x + (r() - .5f) * 1.8f, sz = z + (r() - .5f) * 4.2f, h = .4f + r() * 1.1f; box(r() < .5f ? L_plant : L_plant2, {sx, .86f + h / 2, sz}, {.25f + r() * .3f, h, .25f + r() * .3f}, r() * 3); }
    cyl(L_wood, {x, 1.9f, z}, .08f, 2.6f, 8, .05f); for (int i = 0; i < 9; i++) box(L_plant2, {x + (r() - .5f) * 1.6f, 3.1f + r() * .9f, z + (r() - .5f) * 1.6f}, {.9f, .5f, .9f}, r() * 3);
    col(x - 1.2f, x + 1.2f, -1, 2, z - 2.5f, z + 2.5f); }
  const float BN[4][2] = {{-7.5f, 2}, {7.5f, 2}, {-7.5f, 44}, {7.5f, 44}};
  for (auto& b : BN) { box(L_wood, {b[0], .45f, b[1]}, {.6f, .06f, 2.4f}); box(L_wood, {b[0] + (b[0] > 0 ? .28f : -.28f), .75f, b[1]}, {.05f, .55f, 2.4f}); for (float dz : {-1.f, 1.f}) box(L_steel, {b[0], .22f, b[1] + dz}, {.5f, .44f, .06f}); col(b[0] - .35f, b[0] + .35f, -1, .6f, b[1] - 1.2f, b[1] + 1.2f); }
  for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) { const float x = -7.5f + i * 5, z = 62 + j * 6; cyl(L_white, {x, .76f, z}, .9f, .04f, 28); cyl(L_steel, {x, .38f, z}, .06f, .76f, 10);
    for (int c = 0; c < 4; c++) { const float a = c * 1.5707963f + .4f + r() * .3f; box(L_wood, {x + std::cos(a) * 1.25f, .46f, z + std::sin(a) * 1.25f}, {.45f, .05f, .45f}, a); for (float q : {-.18f, .18f}) for (float w : {-.18f, .18f}) box(L_steel, {x + std::cos(a) * 1.25f + q, .22f, z + std::sin(a) * 1.25f + w}, {.03f, .44f, .03f}); }
    col(x - 1, x + 1, -1, 1, z - 1, z + 1); }
  box(L_wood, {-3.4f, .25f, 67.6f}, {.45f, .05f, .45f}, .7f, 1.3f);
  box(L_marbleDark, {0, .55f, -30}, {3, 1.1f, 3}); box(L_wood, {0, 1.13f, -30}, {3.1f, .06f, 3.1f}); cyl(L_steel, {0, 2.2f, -30}, .06f, 2.2f, 8); box(L_dark, {0, 3.2f, -30}, {1.6f, .8f, .08f}); col(-1.5f, 1.5f, -1, 1.4f, -31.5f, -28.5f);
  box(L_dark, {0, 4.9f, -83.8f}, {12, .6f, .3f}); for (int s : {-1, 1}) box(L_dark, {s * 6.2f, 2.3f, -83.8f}, {.4f, 4.6f, .3f});
  // the gate's four glass doors are drawn each frame (they slide apart when it opens)
  quad(L_exit, {0, 5.1f, -83.45f}, 3, .75f, 0); quad(L_exitOn, {0, 5.1f, -83.46f}, 3, .75f, 0);
  { Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = .6f; l.tex = texSign("MEGA MALL", 0xf4e9d0, 0x1b1c1f, 1024, 192); const int lk = look(l); quad(lk, {0, 22, 83.95f}, 18, 3.4f, 3.14159f); }
  { Lamp L; L.pos = {0, 4.5f, -82.8f}; L.color = glm::vec3(1, .1f, .1f); L.intensity = 4; L.range = 8; L.fixture = -2; lamp(L); }
}

void Mall::details() {
  Rng r(77);
  for (int i = 0; i < 70; i++) { const int f = (int)(r() * FL); const int s = r() < .5f ? -1 : 1; const float x = s * (11.5f + r() * 8), z = -80 + r() * 160;
    quad(L_white, {x, f * FH + .004f, z}, .21f, .29f, r() * 6.28f, -1.5707963f); }
  for (int f = 0; f < FL; f++) { const int s = (f % 2) ? 1 : -1; const float z = -40 + f * 17;
    Look l; l.color = glm::vec3(.85f, .7f, .05f); l.rough = .4f; const int lk = look(l); const glm::vec3 p(s * 14.2f, f * FH, z);
    box(lk, p + glm::vec3(0, .32f, .12f), {.32f, .64f, .02f}); box(lk, p + glm::vec3(0, .32f, -.12f), {.32f, .64f, .02f}); col(p.x - .25f, p.x + .25f, p.y - .5f, p.y + .7f, p.z - .2f, p.z + .2f); }
  // seven years of nobody: shopping carts left where they stood, boxes, a knocked-over bin, water from the roof standing in puddles
  auto offDoor = [](float z) { for (int i = 0; i < 15; i++) if (std::fabs(z - shopZ(i)) < 2.2f) return false; return true; };   // never in front of a shop's opening
  auto clearOfStairs = [](float z) { return std::fabs(z + 8) > 7 && std::fabs(z + 56) > 7 && std::fabs(std::fabs(z) - 27.5f) > 3; };
  { Look l; l.color = glm::vec3(.5f); l.metal = .9f; l.rough = .35f; const int wire = look(l); Look l2; l2.color = glm::vec3(.6f, .08f, .06f); l2.rough = .5f; const int red = look(l2);
    for (int i = 0; i < 16; i++) { const int f = i % FL; const int s = r() < .5f ? -1 : 1; const float z = -76 + r() * 152; if (!clearOfStairs(z)) continue; const float x = s * (13 + r() * 5), ry = r() * 6.28f; const glm::vec3 p(x, f * FH, z);
      const glm::vec3 fw(std::sin(ry), 0, std::cos(ry)), rt(std::cos(ry), 0, -std::sin(ry));
      for (float sd : {-1.f, 1.f}) box(wire, p + rt * (sd * .27f) + glm::vec3(0, .72f, 0), {.02f, .42f, .85f}, ry);
      box(wire, p + fw * .42f + glm::vec3(0, .72f, 0), {.56f, .42f, .02f}, ry); box(wire, p - fw * .42f + glm::vec3(0, .72f, 0), {.56f, .42f, .02f}, ry); box(wire, p + glm::vec3(0, .52f, 0), {.56f, .02f, .85f}, ry);
      box(red, p - fw * .5f + glm::vec3(0, .98f, 0), {.56f, .04f, .04f}, ry); for (float a : {-1.f, 1.f}) for (float b2 : {-1.f, 1.f}) cyl(L_rubber, p + rt * (a * .23f) + fw * (b2 * .35f) + glm::vec3(0, .06f, 0), .06f, .04f, 8);
      for (float a : {-1.f, 1.f}) for (float b2 : {-1.f, 1.f}) box(wire, p + rt * (a * .23f) + fw * (b2 * .35f) + glm::vec3(0, .3f, 0), {.02f, .45f, .02f}, ry);
      col(x - .5f, x + .5f, p.y - .5f, p.y + 1, z - .5f, z + .5f); } }
  { Look l; l.color = glm::vec3(.42f, .3f, .18f); l.rough = .9f; const int card = look(l);
    for (int i = 0; i < 26; i++) { const int f = (int)(r() * FL); const int s = r() < .5f ? -1 : 1; const float z = -78 + r() * 156; if (!clearOfStairs(z) || !offDoor(z)) continue; const float x = s * (18.2f + r() * 1.4f); const float h = .3f + r() * .3f;
      box(card, {x, f * FH + h / 2, z}, {.5f + r() * .2f, h, .4f + r() * .2f}, r() * .5f); if (r() < .4f) box(card, {x + .05f, f * FH + h + .18f, z + .05f}, {.4f, .36f, .35f}, r() * .8f);
      col(x - .4f, x + .4f, f * FH - .5f, f * FH + h + .1f, z - .35f, z + .35f); } }
  { Look l; l.color = glm::vec3(.06f, .07f, .06f); l.rough = .6f; l.metal = .3f; const int bin = look(l);
    for (int i = 0; i < 10; i++) { const int f = i % FL; const int s = i % 2 ? 1 : -1; const float z = -70 + i * 14.3f; if (!clearOfStairs(z) || !offDoor(z)) continue; const glm::vec3 p(s * 19.2f, f * FH, z);
      if (i % 3 == 0) { box(bin, p + glm::vec3(-s * .45f, .25f, 0), {.9f, .5f, .5f}, 0, 1.5707963f); for (int k = 0; k < 6; k++) quad(L_white, p + glm::vec3(-s * (1 + r() * 1.5f), .004f, r() - .5f), .18f, .22f, r() * 6.28f, -1.5707963f); }
      else { cyl(bin, p + glm::vec3(0, .45f, 0), .25f, .9f, 14); col(p.x - .3f, p.x + .3f, p.y - .5f, p.y + 1, z - .3f, z + .3f); } } }
  { Look l; l.color = glm::vec3(.01f); l.rough = .03f; l.opacity = .55f; l.blend = true; l.cast = false; const int water = look(l);
    for (int i = 0; i < 22; i++) { const int f = (int)(r() * FL); const int s = r() < .5f ? -1 : 1; const float x = s * (11 + r() * 8), z = -80 + r() * 160; const float w = .8f + r() * 2.2f;
      quad(water, {x, f * FH + .006f, z}, w, w * (.4f + r() * .5f), r() * 6.28f, -1.5707963f); quad(water, {x + .3f, f * FH + .007f, z + .2f}, w * .6f, w * .35f, r() * 6.28f, -1.5707963f); } }
}

void Mall::place() {
  for (int i = 0; i < 5; i++) pickups.push_back({0, {TAPES[i].x, TAPES[i].f * FH, TAPES[i].z}, false, i});
  const float B[8][3] = {{0, -15, 2}, {1, -15, 20}, {2, 15, -40}, {3, 15, 10}, {4, -15, -20}, {1, 15, 50}, {2, -15, 60}, {3, -15, -75}};
  const float A[12][3] = {{0, 12, 60}, {0, -14, -20}, {1, -16, -40}, {1, 14, 24}, {2, 16, 0}, {2, -12, 40}, {3, 13, -30}, {3, -16, 70}, {4, 12, 30}, {4, -14, -70}, {0, -8, -66}, {2, 15, -78}};
  const float Md[6][3] = {{0, -12, 50}, {1, 16, -10}, {2, -15, -55}, {3, 15, 55}, {4, -16, 10}, {0, 10, -35}};
  for (auto& b : B) pickups.push_back({1, {b[1], b[0] * FH, b[2]}, false, 0});
  for (auto& a : A) pickups.push_back({2, {a[1], a[0] * FH, a[2]}, false, 0});
  for (auto& m : Md) pickups.push_back({3, {m[1], m[0] * FH, m[2]}, false, 0});
  // a med kit and ammo in the security room, a battery in the warehouse
  pickups.push_back({3, {-36.6f, 0, -26}, false, 0}); pickups.push_back({2, {-38, .8f, -28.5f}, false, 0}); pickups.push_back({1, {36, 0, -25}, false, 0});
  // the shotgun on the guard's desk, its shells around the mall
  pickups.push_back({5, {-37.8f, .78f, -26.6f}, false, 0}); pickups.push_back({4, {-37.8f, .78f, -28.6f}, false, 0});
  const float S4[7][3] = {{1, 15, -45}, {2, -15, 25}, {3, 15, 75}, {4, -15, 65}, {0, 15, 45}, {2, 15, -15}, {3, -15, -5}};
  for (auto& a : S4) pickups.push_back({4, {a[1], a[0] * FH, a[2]}, false, 0});
  // things in the walkways' shop rows go inside the nearest shop you can walk into (just past its glass front, clear of its shelves)
  std::vector<int> used(openShops_.size(), 0);
  for (Pickup& p : pickups) { const float ax = std::fabs(p.pos.x); if (ax <= VX + .5f || ax >= SD - .5f || openShops_.empty()) continue; const int f = floorAt(p.pos.y + .2f), sd = p.pos.x > 0 ? 1 : -1;
    int best = -1; float bd = 1e9f; for (int k = 0; k < (int)openShops_.size(); k++) { const glm::vec3& o = openShops_[k]; const float d = std::fabs(o.z - p.pos.z) + ((int)o.x != f ? 1000.f : 0) + ((int)o.y != sd ? 30.f : 0) + used[k] * 6.f; if (d < bd) { bd = d; best = k; } }
    if (best >= 0) { const glm::vec3& o = openShops_[best]; const int n = used[best]++; p.pos.x = o.y * (21.4f + (n % 2) * .7f); p.pos.z = o.z + 3.f - (n / 2) * .7f; p.pos.y = o.x * FH; } }
  // the tapes where their stories say they were filmed: the bookshop, the security room, beside escalator B
  for (Pickup& p : pickups) { if (p.type != 0) continue;
    if (p.idx == 1) { for (const Region& g : regions) if (g.kind == 1 && g.name == "مكتبة الصدى" && std::fabs(g.z0 + 5 - pickups[0].pos.z) + std::fabs(g.f * FH - pickups[0].pos.y) > 1) { const float sd = g.x0 > 0 ? 1.f : -1.f; p.pos = {sd * 21.4f, g.f * FH, (g.z0 + g.z1) / 2 + 3}; break; } }
    else if (p.idx == 2) p.pos = {-36.2f, 0, -31.6f};
    else if (p.idx == 3) p.pos = {12.6f, 3 * FH, -49.5f}; }
  Rng r(4321); for (int f = 0; f < FL; f++) for (int i = 0; i < 3; i++) { glm::vec3 p; do { const int s = r() < .5f ? -1 : 1; p = {s * (12 + r() * 6), f * FH, -70 + r() * 140}; } while (f == 0 && glm::distance(p, spawn) < 30); enemySpots.push_back(p); }   // never right at the start
}

const Region* Mall::regionAt(int f, float x, float z) const {
  const Region* best = nullptr; float area = 1e9f;
  for (const Region& g : regions) if (g.f == f && x >= g.x0 && x <= g.x1 && z >= g.z0 && z <= g.z1) { const float a = (g.x1 - g.x0) * (g.z1 - g.z0); if (a < area) { area = a; best = &g; } }
  return best; }

// ---------------------------------------------------------------- every frame
void Mall::tick(float t, float dt, const glm::vec3& eye, float red) {
  t_ = t; red_ = red; flickerAll = std::max(0.f, flickerAll - dt); (void)eye;
  for (Lamp& l : lamps_) {
    float k = 1;
    if (l.flicker > 0) { const float n = std::sin(t * 13.1f + l.phase) * std::sin(t * 7.7f + l.phase * 2.3f) + std::sin(t * 31.f + l.phase * .7f) * .4f;
      k = n > .55f - l.flicker * .5f ? .05f : 1; if (std::fmod(t + l.phase, 9.f) < .25f) k = (std::fmod(t * 40, 1.f) < .5f) ? 1 : 0; }
    if (flickerAll > 0) k *= (std::fmod(t * 23 + l.phase, 1.f) < .45f + .4f * (1 - flickerAll)) ? 1.f : .03f;
    l.color = l.fixture == -2 ? (exitOpen ? glm::vec3(.1f, 1, .3f) : glm::vec3(1, .1f, .1f)) : glm::mix(l.base, glm::vec3(1, .08f, .05f), red * .85f);   // the siren: every light bleeds red
    l.now = k * (1 + red * .3f); if (l.fixture >= 0) looks_[l.fixture].emK = 5 * k; }
  for (Door& d : doors) { d.open += (d.target - d.open) * std::min(1.f, dt * 3.5f); if (d.col >= 0) cols_[d.col].door = d.open > .25f ? -2 : (int)(&d - doors.data()); }
  gate_ += ((exitOpen ? 1.f : 0.f) - gate_) * std::min(1.f, dt * .9f);
  for (Lift& L : lifts) { const float sp = 1.6f * dt; L.y += glm::clamp(L.target - L.y, -sp, sp); if (L.surf >= 0) { surfs_[L.surf].y0 = surfs_[L.surf].y1 = L.y; } }
}
void Mall::draw(pge::Frame& f, const glm::vec3& eye, const glm::vec3& fwd) const {
  (void)fwd;
  for (const Batch& b : batches_) { if (!b.gpu.count) continue; const Look& L = looks_[b.look];
    if ((b.look == L_exit && exitOpen) || (b.look == L_exitOn && !exitOpen)) continue;
    { static const bool ng = std::getenv("TLR_NOGLASS"); if (ng && b.look == L_glass) continue; }
    pge::DrawItem d; d.mesh = &b.gpu; d.color = L.color; d.rough = L.rough; d.metal = L.metal; d.opacity = L.opacity; d.blend = L.blend; d.castShadow = L.cast; d.unlit = L.unlit;
    if (L.mat >= 0) { const Mat& m = mat(L.mat); if (m.ok()) { d.tex[0] = m.base; d.tex[1] = m.orm; d.tex[2] = m.orm; d.tex[3] = m.normal; d.tex[4] = m.orm; d.tiling = glm::vec2(1.f / m.meters); d.rough = 1; d.metal = 1; d.normalScale = .8f; static const bool nn = std::getenv("TLR_NONORM"), nr = std::getenv("TLR_NOORM"); if (nn) d.tex[3] = 0; if (nr) { d.tex[1] = d.tex[2] = d.tex[4] = 0; d.rough = .6f; d.metal = 0; } } }
    if (L.tex) { d.tex[0] = L.tex; if (L.emK > 0) { d.tex[5] = L.tex; d.emissive = glm::vec3(L.emK) * (1 - red_ * .6f); d.color = glm::vec3(.05f); } }
    else if (L.emK > 0) d.emissive = glm::mix(L.emissive, glm::vec3(1, .1f, .05f), red_ * .7f) * L.emK;
    if (red_ > 0 && L.mat == M_PLASTER) d.color = glm::mix(L.color, glm::vec3(.35f, .04f, .03f), red_ * .8f);   // the walls bleed
    f.draws.push_back(d); }
  // doors: frame-less leaves turning on their hinges
  for (const Door& d : doors) { if (glm::distance(d.hinge, eye) > 60) continue;
    const float ang = d.open * 1.5707963f * d.sign; glm::mat4 M = glm::translate(glm::mat4(1), d.hinge) * glm::rotate(glm::mat4(1), d.axis == 0 ? -ang : ang, {0, 1, 0});
    const glm::vec3 c = d.axis == 0 ? glm::vec3(0, d.height / 2, d.width / 2) : glm::vec3(d.width / 2, d.height / 2, 0), sz = d.axis == 0 ? glm::vec3(.045f, d.height, std::fabs(d.width) - .02f) : glm::vec3(std::fabs(d.width) - .02f, d.height, .045f);
    pge::DrawItem it; it.mesh = &pge::primitive("Cube"); it.model = glm::scale(glm::translate(M, c), sz); const Mat& m = mat(M_WOOD); it.tex[0] = m.base; it.tex[1] = it.tex[2] = it.tex[4] = m.orm; it.tex[3] = m.normal; it.color = glm::vec3(.65f, .55f, .45f); it.rough = 1; it.metal = 0; it.tiling = glm::vec2(1); f.draws.push_back(it);
    pge::DrawItem h; h.mesh = &pge::primitive("Cube"); const float hw = d.width - (d.width > 0 ? .12f : -.12f); const glm::vec3 hc = d.axis == 0 ? glm::vec3(0, 1.0f, hw) : glm::vec3(hw, 1.0f, 0); h.model = glm::scale(glm::translate(M, hc), glm::vec3(.12f, .03f, .12f)); h.color = glm::vec3(.8f); h.metal = 1; h.rough = .25f; f.draws.push_back(h); }
  if (!custom && gate_ > .01f) { pge::DrawItem o; o.mesh = &pge::primitive("Cube"); o.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(0, 2.3f, -83.98f)), glm::vec3(12, 4.6f, .02f));   // outside: the first light of the morning
    o.color = glm::vec3(0); o.emissive = glm::vec3(.1f, .14f, .24f) * gate_; o.unlit = true; o.castShadow = false; f.draws.push_back(o); }
  if (!custom && glm::distance(eye, glm::vec3(0, 2, -83.6f)) < 70) for (int i = 0; i < 4; i++) {   // the south gate: glass doors in steel frames, sliding apart
    const float slide = (i < 2 ? -1.f : 1.f) * gate_ * (i == 0 || i == 3 ? 1.4f : 2.9f); const float x = -4.5f + i * 3 + slide; const Look& G = looks_[L_glass];
    pge::DrawItem g; g.mesh = &pge::primitive("Cube"); g.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(x, 2.1f, -83.6f)), glm::vec3(2.6f, 4, .03f)); g.color = G.color; g.opacity = G.opacity; g.blend = true; g.rough = G.rough; g.castShadow = false; f.draws.push_back(g);
    for (float fx : {-1.34f, 1.34f}) { pge::DrawItem st; st.mesh = &pge::primitive("Cube"); st.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(x + fx, 2.1f, -83.6f)), glm::vec3(.08f, 4, .1f)); st.color = glm::vec3(.55f); st.metal = .9f; st.rough = .3f; f.draws.push_back(st); }
    pge::DrawItem h; h.mesh = &pge::primitive("Cube"); h.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3(x, 1.1f, -83.55f)), glm::vec3(.6f, .04f, .04f)); h.color = glm::vec3(.7f); h.metal = 1; h.rough = .25f; f.draws.push_back(h); }
  for (const Lift& L : lifts) { pge::DrawItem it; it.mesh = &pge::primitive("Cube"); it.model = glm::scale(glm::translate(glm::mat4(1), glm::vec3((L.x0 + L.x1) / 2, L.y - .05f, (L.z0 + L.z1) / 2)), glm::vec3(L.x1 - L.x0, .1f, L.z1 - L.z0)); it.color = glm::vec3(.5f); it.metal = .8f; it.rough = .3f; f.draws.push_back(it); }
  for (const Pickup& p : pickups) { if (p.taken) continue; const glm::vec3 c = p.pos + glm::vec3(0, .02f, 0); if (glm::distance(c, eye) > 60) continue;
    auto put = [&](const glm::vec3& at, const glm::vec3& sz, int lk, float ry) { const Look& L = looks_[lk]; pge::DrawItem d; d.mesh = &pge::primitive("Cube");
      d.model = glm::scale(glm::rotate(glm::translate(glm::mat4(1), at), ry, {0, 1, 0}), sz); d.color = L.color; d.rough = L.rough; d.metal = L.metal; d.emissive = L.emissive * L.emK; f.draws.push_back(d); };
    const float ry = p.idx * 1.3f + p.pos.x;
    { const float ph = std::fmod(t_ * .55f + p.pos.x * .37f + p.pos.z * .21f, 1.f); const float d = glm::distance(c, eye);   // a glint now and then, so things can be found in the dark
      if (ph < .12f && d < 14) { const float k = std::sin(ph / .12f * 3.14159f); for (int i = 0; i < 2; i++) { pge::DrawItem g; g.mesh = &pge::primitive("Cube"); const glm::vec3 at = c + glm::vec3(0, p.type == 5 ? .08f : .12f, 0);
          g.model = glm::scale(glm::translate(glm::mat4(1), at), i ? glm::vec3(.006f, .07f * k, .006f) : glm::vec3(.07f * k, .006f, .006f)); g.color = glm::vec3(0); g.emissive = glm::vec3(3.5f, 3.3f, 2.8f) * k; g.unlit = true; g.additive = true; g.castShadow = false; f.draws.push_back(g); } } }
    if (itemsOutside) continue;
    if (p.type == 0) { put(c + glm::vec3(0, .045f, 0), {.19f, .025f, .105f}, L_tape, ry); put(c + glm::vec3(0, .059f, 0), {.12f, .002f, .05f}, L_tapeLabel, ry); }
    else if (p.type == 1) { pge::DrawItem d; d.mesh = &pge::primitive("Cylinder"); d.model = glm::scale(glm::rotate(glm::translate(glm::mat4(1), c + glm::vec3(0, .025f, 0)), 1.5707963f, {0, 0, 1}), {.05f, .025f, .05f}); d.color = looks_[L_batt].color; d.metal = .6f; d.rough = .3f; f.draws.push_back(d); }
    else if (p.type == 2) { put(c + glm::vec3(0, .04f, 0), {.16f, .08f, .1f}, L_ammo, ry); put(c + glm::vec3(0, .081f, 0), {.161f, .01f, .101f}, L_ammoLabel, ry); }
    else if (p.type == 4) { put(c + glm::vec3(0, .035f, 0), {.13f, .07f, .085f}, L_red, ry); put(c + glm::vec3(0, .071f, 0), {.131f, .004f, .03f}, L_white, ry); }
    else if (p.type == 5) { put(c + glm::vec3(0, .03f, 0), {.06f, .06f, .95f}, L_dark, .2f); put(c + glm::vec3(.0f, .03f, -.12f), {.07f, .07f, .2f}, L_wood, .2f); }
    else { put(c + glm::vec3(0, .07f, 0), {.3f, .14f, .2f}, L_med, ry); put(c + glm::vec3(0, .141f, 0), {.16f, .003f, .05f}, L_medCross, ry); put(c + glm::vec3(0, .141f, 0), {.05f, .003f, .16f}, L_medCross, ry); } }
}
void Mall::lights(pge::Frame& f, const glm::vec3& eye, int max) const {
  std::vector<std::pair<float, int>> c; for (int i = 0; i < (int)lamps_.size(); i++) { const Lamp& l = lamps_[i]; if (l.now < .02f) continue;
    float d = glm::distance(l.pos, eye) - l.range * .5f; if (std::fabs(l.pos.y - eye.y) > 9) d += 30; if (d < 26) c.push_back({d, i}); }
  std::sort(c.begin(), c.end()); for (int k = 0; k < (int)c.size() && k < max; k++) { const Lamp& l = lamps_[c[k].second]; pge::LightItem li; li.type = l.type; li.pos = l.pos; li.dir = l.dir; li.color = l.color;
    li.intensity = l.intensity * l.now * (k < max - 2 ? 1.f : .5f); li.range = l.range; li.cosOuter = l.cosOuter; li.radius = .08f; f.lights.push_back(li); }
}

// ---------------------------------------------------------------- walking
const Surf* Mall::ground(float x, float y, float z, float& h, float up) const {
  const Surf* best = nullptr; float bh = -1e9f;
  for (const Surf& s : surfs_) {
    float sy;
    if (s.axis == 0) { if (x < s.x0 - .05f || x > s.x1 + .05f || z < s.z0 || z > s.z1) continue; sy = s.ramp ? s.y0 + (s.y1 - s.y0) * glm::clamp((x - s.x0) / (s.x1 - s.x0), 0.f, 1.f) : s.y0; }
    else { if (x < s.x0 || x > s.x1 || z < s.z0 - .05f || z > s.z1 + .05f) continue; sy = s.ramp ? s.y0 + (s.y1 - s.y0) * glm::clamp((z - s.z0) / (s.z1 - s.z0), 0.f, 1.f) : s.y0; }
    if (sy <= y + up && sy > bh) { bh = sy; best = &s; } }
  h = bh; return best; }
void Mall::collide(glm::vec3& p, float r, float hgt, bool onRamp) const {
  const float y0 = p.y + .1f, y1 = p.y + hgt;
  for (const Collider& c : cols_) { if ((c.noRamp && onRamp) || c.door == -2) continue; if (y1 < c.mn.y || y0 > c.mx.y) continue;
    const float cx = glm::clamp(p.x, c.mn.x, c.mx.x), cz = glm::clamp(p.z, c.mn.z, c.mx.z); const float dx = p.x - cx, dz = p.z - cz, d2 = dx * dx + dz * dz;
    if (d2 < r * r) { if (d2 > 1e-8f) { const float d = std::sqrt(d2); p.x = cx + dx / d * r; p.z = cz + dz / d * r; }
      else { const float ex = std::min(p.x - c.mn.x, c.mx.x - p.x), ez = std::min(p.z - c.mn.z, c.mx.z - p.z);
        if (ex < ez) p.x = (p.x - c.mn.x < c.mx.x - p.x) ? c.mn.x - r : c.mx.x + r; else p.z = (p.z - c.mn.z < c.mx.z - p.z) ? c.mn.z - r : c.mx.z + r; } } }
  p.x = glm::clamp(p.x, bounds.x + .4f, bounds.y - .4f); p.z = glm::clamp(p.z, bounds.z + .6f, bounds.w - .6f); }
bool Mall::rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t, glm::vec3* nrm) const {
  float best = maxT; bool hit = false; glm::vec3 bn(0, 1, 0);
  auto slab = [&](const glm::vec3& mn, const glm::vec3& mx) { float t0 = 0, t1 = best; int ax = -1; float sg = 1;
    for (int a = 0; a < 3; a++) { if (std::fabs(d[a]) < 1e-7f) { if (o[a] < mn[a] || o[a] > mx[a]) return; continue; }
      float ta = (mn[a] - o[a]) / d[a], tb = (mx[a] - o[a]) / d[a]; float s = -1; if (ta > tb) { std::swap(ta, tb); s = 1; } if (ta > t0) { t0 = ta; ax = a; sg = s; } t1 = std::min(t1, tb); if (t0 > t1) return; }
    if (t0 < best && t0 > 0) { best = t0; hit = true; bn = glm::vec3(0); if (ax >= 0) bn[ax] = sg; } };
  for (const Collider& c : cols_) if (c.door != -2) slab(c.mn, c.mx);
  // floors and ceilings: a ray going down stops at the walkable surface below, one going up at the slab above
  if (d.y < -1e-4f) { for (const Surf& s : surfs_) { const float tt = (s.ramp ? (s.y0 + s.y1) / 2 : s.y0) - o.y; const float tp = tt / d.y; if (tp <= 0 || tp >= best) continue; const glm::vec3 q = o + d * tp;
      if (q.x >= s.x0 && q.x <= s.x1 && q.z >= s.z0 && q.z <= s.z1) { best = tp; hit = true; bn = glm::vec3(0, 1, 0); } } }
  if (d.y > 1e-4f && !custom) { const int f = floorAt(o.y); const bool inVoid = std::fabs(o.x) < VX; const float cy = inVoid ? FL * FH : (f == FL - 1 ? FL * FH : (f + 1) * FH - .9f); const float tp = (cy - o.y) / d.y;
    if (tp > 0 && tp < best) { best = tp; hit = true; bn = glm::vec3(0, -1, 0); } }
  t = best; if (nrm) *nrm = bn; return hit; }
int Mall::doorAhead(const glm::vec3& eye, const glm::vec3& fwd) const {
  int bi = -1; float bd = 2.2f;
  for (int i = 0; i < (int)doors.size(); i++) { const Door& d = doors[i]; const glm::vec3 c = d.hinge + (d.axis == 0 ? glm::vec3(0, 1.1f, d.width / 2) : glm::vec3(d.width / 2, 1.1f, 0));
    const glm::vec3 v = c - eye; const float dist = glm::length(v); if (dist < bd && glm::dot(v / dist, fwd) > .55f) { bd = dist; bi = i; } }
  return bi; }
bool Mall::useDoor(const glm::vec3& eye, const glm::vec3& fwd, std::string* msg) {
  const int i = doorAhead(eye, fwd); if (i < 0) return false; Door& d = doors[i];
  if (d.locked) { if (msg) *msg = "الباب مقفل"; return true; }
  // it opens away from you
  if (d.target < .5f) { const glm::vec3 c = d.hinge + (d.axis == 0 ? glm::vec3(0, 0, d.width / 2) : glm::vec3(d.width / 2, 0, 0)); const float side = d.axis == 0 ? (eye.x - c.x) : (eye.z - c.z);
    d.sign = (side > 0 ? 1.f : -1.f) * (d.width < 0 ? -1.f : 1.f); d.target = 1; }
  else d.target = 0;
  if (d.pair >= 0 && d.pair < (int)doors.size()) { Door& o = doors[d.pair]; o.target = d.target; if (d.target > .5f) o.sign = -d.sign; }   // a double door: both leaves together
  return true; }
bool Mall::useLift(const glm::vec3& p) {
  for (Lift& L : lifts) if (p.x > L.x0 - .3f && p.x < L.x1 + .3f && p.z > L.z0 - .3f && p.z < L.z1 + .3f && std::fabs(p.y - L.y) < 1.2f) { L.target = L.target > (L.f0 + L.f1) * FH / 2 ? L.f0 * FH : L.f1 * FH; return true; }
  return false; }
}  // namespace tlr
