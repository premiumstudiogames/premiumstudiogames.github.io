#include "devmap.h"
#include "mall.h"
#include "tex.h"
#include "arabic.h"
#include "ui_style.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

namespace tlr {
static const char* CELL_NAMES[C_COUNT] = {"ممحاة", "ممر", "محل", "لوبي", "مصعد", "درج كهربائي", "درج", "باب", "منزل", "شقة", "جراج", "غرفة", "مستودع", "غرفة الحارس", "مخرج"};
static const uint32_t CELL_COL[C_COUNT] = {0x1a1c20, 0x8a8f98, 0x3a7ad8, 0xd8c070, 0xb050d0, 0x40c0c0, 0x60a060, 0xe08030, 0xc07850, 0xa060b0, 0x707070, 0x5a9a7a, 0x8a6a40, 0x2a50a0, 0xe03030};
const char* cellName(int c) { return CELL_NAMES[std::clamp(c, 0, C_COUNT - 1)]; }
static bool openType(int c) { return c == C_CORRIDOR || c == C_LOBBY || c == C_EXIT; }
static bool passType(int c) { return c == C_DOOR || c == C_ESCALATOR || c == C_STAIRS || c == C_LIFT; }

std::string DevMap::nameAt(int f, int x, int y) const {
  // a place's name: the one given to any of its cells (found through the place)
  for (auto& [p, n] : names) if (p.x == f && sameUnit(f, p.y, p.z, x, y)) {
      // same connected place?
      std::vector<char> seen(W * H, 0); std::vector<glm::ivec2> st{{x, y}}; seen[y * W + x] = 1; const int t = cell[f][y][x];
      while (!st.empty()) { auto q = st.back(); st.pop_back(); if (q.x == p.y && q.y == p.z) return n;
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1}; for (int k = 0; k < 4; k++) { const int nx = q.x + dx[k], ny = q.y + dy[k]; if (nx < 0 || ny < 0 || nx >= W || ny >= H || seen[ny * W + nx] || !sameUnit(f, q.x, q.y, nx, ny)) continue; seen[ny * W + nx] = 1; st.push_back({nx, ny}); } } }
  return ""; }
bool DevMap::empty() const { for (int f = 0; f < F; f++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (cell[f][y][x]) return false; return true; }
bool DevMap::save(const std::string& file) const {
  std::ofstream o(file, std::ios::binary); if (!o) return false; o << "TLR-DEVMAP 2\n";
  for (int f = 0; f < F; f++) for (int y = 0; y < H; y++) { o << "r " << f << " " << y << " "; for (int x = 0; x < W; x++) { o << (char)('a' + cell[f][y][x]) << (char)('a' + mark[f][y][x]) << (char)('a' + dir[f][y][x]); } o << "\n"; }
  for (auto& [p, n] : names) { std::string v = n; for (char& c : v) if (c == '\n') c = ' '; o << "n " << p.x << " " << p.y << " " << p.z << " " << v << "\n"; }
  return (bool)o; }
bool DevMap::load(const std::string& file) {
  std::ifstream in(file, std::ios::binary); std::string l; if (!std::getline(in, l) || l.rfind("TLR-DEVMAP 2", 0) != 0) { in.close(); if (l.rfind("TLR-DEVMAP", 0) == 0) std::rename(file.c_str(), (file + ".old").c_str()); return false; }   // the old small example: kept aside, the mall takes its place
  std::memset(cell, 0, sizeof cell); std::memset(mark, 0, sizeof mark); std::memset(dir, 0, sizeof dir); names.clear();
  while (std::getline(in, l)) { std::istringstream ls(l); std::string k; ls >> k;
    if (k == "r") { int f, y; std::string row; ls >> f >> y >> row; if (f < 0 || f >= F || y < 0 || y >= H) continue; for (int x = 0; x < W && x * 3 + 2 < (int)row.size(); x++) { cell[f][y][x] = (unsigned char)std::clamp(row[x * 3] - 'a', 0, C_COUNT - 1); mark[f][y][x] = (unsigned char)std::clamp(row[x * 3 + 1] - 'a', 0, 4); dir[f][y][x] = (unsigned char)std::clamp(row[x * 3 + 2] - 'a', 0, 3); } }
    else if (k == "n") { int f, x, y; ls >> f >> x >> y; std::string n; std::getline(ls, n); if (!n.empty() && n[0] == ' ') n.erase(0, 1); if (!n.empty()) names.push_back({{f, x, y}, n}); } }
  return true; }
void DevMap::sample() {
  std::memset(cell, 0, sizeof cell); std::memset(mark, 0, sizeof mark); std::memset(dir, 0, sizeof dir); names.clear();
  auto rect = [&](int f, int x0, int y0, int x1, int y1, int c, int dd = 0) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { cell[f][y][x] = (unsigned char)c; dir[f][y][x] = (unsigned char)dd; } };
  auto name = [&](int f, int x, int y, const char* n) { names.push_back({{f, x, y}, n}); };
  // the mall along the grid: the south gate on the left, the food court on the right. Across: rooms · shops · walkway · atrium · walkway · shops · rooms
  static const char* SH[16] = {"ميغا مارت", "غلوبال فاشن", "تك سيتي", "مكتبة الصدى", "أوربان وير", "كافيه يونيفرس", "متجر محمد", "برجر هاوس", "توي بلانيت", "عطور الليل", "شو زون", "فون سنتر", "قهوة المساء", "ساعات الذهب", "مكتبة الصدى", "ستايل"};
  static const char* FD[10] = {"مطعم البيت الشامي", "سوشي قو", "بيتزا روما", "مندي الريف", "ستيك هاوس", "نودلز بار", "مطعم البحر", "برجر هاوس", "حلويات الشرق", "كافيه يونيفرس"};
  static const char* RM[5][2] = {{"غرفة الحارس", "دورات المياه"}, {"غرفة الكهرباء", "دورات المياه"}, {"غرفة المراقبة", "دورات المياه"}, {"غرفة التكييف", "دورات المياه"}, {"مخزن السينما", "دورات المياه"}};
  static const char* RE[5][2] = {{"المستودع", "الجراج"}, {"غرفة الموظفين", "مستودع المحلات"}, {"مكتب الإدارة", "غرفة الموظفين"}, {"مستودع", "غرفة الصيانة"}, {"مطبخ المطاعم", "مخزن الملاهي"}};
  const int X0 = 8, rowsW[2] = {13, 38}, roomsW[2] = {8, 43};
  for (int f = 0; f < F; f++) {
    // the walkways and the atrium (open on the ground floor, a void above with two bridges)
    rect(f, X0, 18, X0 + 80, 22, C_CORRIDOR); rect(f, X0, 33, X0 + 80, 37, C_CORRIDOR); name(f, X0 + 40, 20, "الممشى الغربي"); name(f, X0 + 40, 35, "الممشى الشرقي");
    if (f == 0) { rect(0, X0, 23, X0 + 80, 32, C_LOBBY); name(0, X0 + 40, 28, "اللوبي"); rect(0, X0 - 2, 25, X0 - 1, 30, C_EXIT); name(0, X0 - 2, 27, "المخرج"); rect(0, X0 + 81, 23, X0 + 83, 32, C_LOBBY); }
    for (int g = 0; g < 2; g++) { const int cx = X0 + 25 + g * 28; if (f > 0) { rect(f, cx, 23, cx + 2, 32, C_CORRIDOR); name(f, cx + 1, 27, "الجسر"); } }
    for (int sd = 0; sd < 2; sd++) {
      const int r0 = rowsW[sd], q0 = roomsW[sd];
      for (int g = 0; g < 3; g++) for (int k = 0; k < 5; k++) { const int x = X0 + g * 28 + k * 5, i = g * 5 + k; rect(f, x, r0, x + 4, r0 + 4, C_SHOP, i % 2);
        const char* n = f == F - 1 ? FD[(i + sd * 5) % 10] : SH[(i * 3 + f * 5 + sd * 7) % 16];
        if (f == F - 1 && g == 0) n = sd == 0 ? "السينما" : "الملاهي"; name(f, x + 2, r0 + 2, n); }
      if (f == F - 1) { rect(f, X0, r0, X0 + 24, r0 + 4, C_SHOP, 3); }   // the cinema and the amusement hall: one big hall each
      for (int c = 0; c < 2; c++) { const int cx = X0 + 25 + c * 28; rect(f, cx, r0, cx + 2, r0 + 4, C_CORRIDOR); name(f, cx + 1, r0 + 2, "ممر");
        const int rt = sd == 0 ? C_ROOM : C_WAREHOUSE; const char* rn = sd == 0 ? RM[f][c] : RE[f][c];
        const int type = (sd == 0 && f == 0 && c == 0) ? C_GUARD : (sd == 1 && f == 0 && c == 1) ? C_GARAGE : rt;
        rect(f, cx - 4, q0, cx + 6, q0 + 4, type); rect(f, cx + 1, sd == 0 ? q0 + 4 : q0, cx + 1, sd == 0 ? q0 + 4 : q0, C_DOOR); name(f, cx + 1, sd == 0 ? q0 + 1 : q0 + 3, rn); } }
    // escalators: two banks across the atrium; up and down side by side, the next floor's pair right beside the landing
    if (f < F - 1) for (int b = 0; b < 2; b++) { const int bx = X0 + (b ? 36 : 12) + (f % 2) * 3; const int dd = f % 2 ? 3 : 2; rect(f, bx, 23, bx + 1, 32, C_ESCALATOR, dd); }
  }
  // the start (the food court end), the five tapes in their places, the shadows, things to find
  mark[0][28][X0 + 80] = K_START;
  mark[2][rowsW[0] + 2][X0 + 33 + 2] = K_TAPE; mark[0][rowsW[1] + 2][X0 + 3 * 5 + 2] = K_TAPE; mark[0][roomsW[0] + 2][X0 + 25 - 2] = K_TAPE; mark[3][35][X0 + 20] = K_TAPE; mark[0][24][X0 + 6] = K_TAPE;
  for (int f = 0; f < F; f++) { mark[f][20][X0 + 10 + f * 13] = K_ENEMY; mark[f][35][X0 + 60 - f * 9] = K_ENEMY; mark[f][rowsW[f % 2] + 2][X0 + 47 + f * 3] = K_ITEM; mark[f][rowsW[1 - f % 2] + 1][X0 + 7 + f * 5] = K_ITEM; }
}

// ---------------------------------------------------------------- the level from the squares
struct DevBuild {
  static void run(Mall& m, const DevMap& d) {
    const int W = DevMap::W, H = DevMap::H; const float CS = 2;
    m.custom = true; m.beginLooks(); m.exitZone = {1e6f, 1e6f + 1, 1e6f, 1e6f + 1}; m.exitFloor = 0; m.spawnYaw = 0; m.exitOpen = false; int topF = 0; for (int f = 0; f < DevMap::F; f++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (d.cell[f][y][x]) topF = std::max(topF, f);
    m.floors = topF + 1; m.bounds = {-W * CS / 2 - 1, W * CS / 2 + 1, -H * CS / 2 - 1, H * CS / 2 + 1};
    auto WX_ = [&](int x) { return (x - W / 2) * CS; }; auto WZ_ = [&](int y) { return (y - H / 2) * CS; };   // a cell's corner
    auto C = [&](int f, int x, int y) -> int { return (f < 0 || f >= DevMap::F || x < 0 || y < 0 || x >= W || y >= H) ? 0 : d.cell[f][y][x]; };
    // places: connected cells of one kind
    std::vector<int> reg(DevMap::F * H * W, -1); struct P { int f, type; int x0, y0, x1, y1, n; std::string name; float sx = 0, sy = 0; }; std::vector<P> places;
    for (int f = 0; f <= topF; f++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const int t = d.cell[f][y][x]; if (!t || reg[(f * H + y) * W + x] >= 0) continue;
      P p{f, t, x, y, x, y, 0, "", 0, 0}; std::vector<glm::ivec2> st{{x, y}}; const int id = (int)places.size(); reg[(f * H + y) * W + x] = id;
      while (!st.empty()) { auto q = st.back(); st.pop_back(); p.x0 = std::min(p.x0, q.x); p.y0 = std::min(p.y0, q.y); p.x1 = std::max(p.x1, q.x); p.y1 = std::max(p.y1, q.y); p.n++; p.sx += q.x; p.sy += q.y;
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1}; for (int k = 0; k < 4; k++) { const int nx = q.x + dx[k], ny = q.y + dy[k]; if (C(f, nx, ny) != t || !d.sameUnit(f, q.x, q.y, nx, ny) || reg[(f * H + ny) * W + nx] >= 0) continue; reg[(f * H + ny) * W + nx] = id; st.push_back({nx, ny}); } }
      p.name = d.nameAt(f, x, y); if (p.name.empty()) p.name = cellName(t); places.push_back(p); }
    auto R = [&](int f, int x, int y) { return (f < 0 || f >= DevMap::F || x < 0 || y < 0 || x >= W || y >= H) ? -1 : reg[(f * H + y) * W + x]; };
    // above a ramp: a hole in the floor (the escalator / stair comes up through it)
    auto underRamp = [&](int f, int x, int y) { const int b = C(f - 1, x, y); return b == C_ESCALATOR || b == C_STAIRS; };
    Rng rnd; rnd.s = 12345;
    const float CEIL = 3.6f;
    for (int f = 0; f <= topF; f++) { const float base = f * FH;
      for (int y = 0; y < H; y++) for (int x = 0; x < W;) {   // floors and ceilings, in runs along a row
        const int t = C(f, x, y); if (!t || t == C_LIFT || t == C_ESCALATOR || t == C_STAIRS || underRamp(f, x, y)) { x++; continue; }
        int e = x; while (e + 1 < W && C(f, e + 1, y) == t && !underRamp(f, e + 1, y)) e++;
        const float x0 = WX_(x), x1 = WX_(e + 1), z0 = WZ_(y), z1 = WZ_(y + 1), xm = (x0 + x1) / 2, zm = (z0 + z1) / 2, L = x1 - x0;
        const int flk = t == C_SHOP || t == C_ROOM || t == C_GUARD || t == C_DOOR ? m.L_shop : t == C_HOUSE ? m.L_wood : t == C_APARTMENT ? m.L_carpet : t == C_GARAGE || t == C_WAREHOUSE ? m.L_concrete : m.L_marble;
        m.box(flk, {xm, base - .05f, zm}, {L, .1f, CS}); if (f > 0) m.box(m.L_slab, {xm, base - .4f, zm}, {L, .6f, CS});
        m.surf({x0, x1, z0, z1, base, base});
        m.box(t == C_GARAGE || t == C_WAREHOUSE ? m.L_slab : m.L_ceil, {xm, base + CEIL, zm}, {L, .06f, CS});
        x = e + 1; }
      // walls: where two places meet (or a place meets nothing); shop fronts are glass with openings; open places run into each other
      for (int y = 0; y <= H; y++) for (int x = 0; x <= W; x++) for (int dirn = 0; dirn < 2; dirn++) {
        const int ax = x - (dirn == 0 ? 1 : 0), ay = y - (dirn == 1 ? 1 : 0), bx = x, by = y;   // dirn 0: the edge between (x-1,y) and (x,y) · 1: between (x,y-1) and (x,y)
        if (dirn == 0 && y >= H) continue; if (dirn == 1 && x >= W) continue;
        const int a = C(f, ax, ay), b = C(f, bx, by); if (!a && !b) continue; if (R(f, ax, ay) == R(f, bx, by) && a) continue;
        if (underRamp(f, ax, ay) || underRamp(f, bx, by)) continue;
        const bool outer = !a || !b; const int in = a ? a : b, other = a ? b : a;
        if (!outer && (openType(a) && openType(b))) continue;
        if (!outer && (a == C_DOOR || b == C_DOOR)) { const int dx_ = a == C_DOOR ? ax : bx, dy_ = a == C_DOOR ? ay : by; const bool passY = C(f, dx_, dy_ - 1) && C(f, dx_, dy_ + 1);
          if ((passY && dirn == 1) || (!passY && dirn == 0)) continue; }   // through a door only the way it opens; its sides are wall
        else if (!outer && (passType(a) || passType(b)) && !(a == C_LIFT || b == C_LIFT)) continue;
        if (!outer && (a == C_LIFT || b == C_LIFT) && (openType(a == C_LIFT ? b : a))) continue;
        float wx, wz, sx, sz; if (dirn == 0) { wx = WX_(x); wz = WZ_(y) + CS / 2; sx = .2f; sz = CS; } else { wx = WX_(x) + CS / 2; wz = WZ_(y); sx = CS; sz = .2f; }
        const bool shopFront = !outer && ((in == C_SHOP && openType(other)) || (other == C_SHOP && openType(in)));
        const int along = dirn == 0 ? y : x;
        if (shopFront) { if (along % 3 == 1) { m.box(m.L_fascia, {wx, base + CEIL - .4f, wz}, {sx + .02f, .8f, sz}); continue; }
          m.box(m.L_glass, {wx, base + (CEIL - .8f) / 2, wz}, {dirn == 0 ? .03f : CS, CEIL - .8f, dirn == 0 ? CS : .03f}); m.box(m.L_alu, {wx, base + CEIL - .4f, wz}, {sx + .02f, .8f, sz});
          m.col(wx - sx / 2 - .05f, wx + sx / 2 + .05f, base - .5f, base + CEIL, wz - sz / 2 - .05f, wz + sz / 2 + .05f); continue; }
        const float h = outer ? FH : CEIL; m.box(outer ? m.L_wallDark : m.L_wall, {wx, base + h / 2, wz}, {sx, h, sz}); m.col(wx - sx / 2, wx + sx / 2, base - .5f, base + h, wz - sz / 2, wz + sz / 2); }
    }
    // places: escalators / stairs (to the floor above), lifts, doors, things inside, lights, names, signs
    std::vector<int> tapeN; int tapes = 0; m.lifts.clear();
    for (const P& p : places) { const float base = p.f * FH; const float x0 = WX_(p.x0), x1 = WX_(p.x1 + 1), z0 = WZ_(p.y0), z1 = WZ_(p.y1 + 1), xm = (x0 + x1) / 2, zm = (z0 + z1) / 2;
      m.regions.push_back({p.f, x0, x1, z0, z1, p.name, p.type == C_SHOP ? 1 : openType(p.type) ? 2 : 3});
      if (p.type == C_ESCALATOR || p.type == C_STAIRS) { const int dd = d.dir[p.f][p.y0][p.x0]; const bool alongX = dd < 2; const bool esc = p.type == C_ESCALATOR;
        const int lk = esc ? m.L_step : m.L_concrete; const float y0 = base, y1 = base + FH;
        if (alongX) { const float xa = dd == 0 ? x0 : x1, xb = dd == 0 ? x1 : x0; const float hw = (z1 - z0) / 2 - .15f;
          m.ramp(lk, xa, y0, xb, y1, zm, hw, esc ? (xb > xa ? .7f : -.7f) : 0);
          for (float side : {z0 + .1f, z1 - .1f}) { m.slantPub(m.L_steel, xa, y0 + 1.0f, xb, y1 + 1.0f, side, .08f, .1f); m.colSlant(xa, y0, xb, y1, side); } }
        else { const float za = dd == 2 ? z0 : z1, zb = dd == 2 ? z1 : z0; const float hw = (x1 - x0) / 2 - .15f;
          m.ramp(lk, za, y0, zb, y1, xm, hw, esc ? (zb > za ? .7f : -.7f) : 0, true); }
        continue; }
      if (p.type == C_LIFT) {   // the car runs from this floor up through the lift squares above it
        if (C(p.f - 1, p.x0, p.y0) == C_LIFT) continue; int top = p.f; while (C(top + 1, p.x0, p.y0) == C_LIFT) top++;
        Lift L; L.x0 = x0 + .1f; L.x1 = x1 - .1f; L.z0 = z0 + .1f; L.z1 = z1 - .1f; L.f0 = p.f; L.f1 = top == p.f ? p.f : top; L.y = base; L.target = base;
        Surf s{L.x0, L.x1, L.z0, L.z1, base, base}; s.lift = (int)m.lifts.size(); L.surf = (int)m.surfCount(); m.surf(s); m.lifts.push_back(L);
        for (int ff = p.f; ff <= top; ff++) { Lamp lp; lp.pos = {xm, ff * FH + 3.2f, zm}; lp.color = glm::vec3(1, .95f, .85f); lp.intensity = 2; lp.range = 5; m.lamp(lp); }
        continue; }
      if (p.type == C_DOOR) { for (int y = p.y0; y <= p.y1; y++) for (int x = p.x0; x <= p.x1; x++) {
          const bool alongZ = !(C(p.f, x, y - 1) && C(p.f, x, y + 1));   // places in front and behind (along the grid's y) → the way through runs that way, the leaf spans x; otherwise it spans z
          const float cx = WX_(x) + CS / 2, cz = WZ_(y) + CS / 2;
          if (alongZ) { for (float sd : {-1.f, 1.f}) { m.box(m.L_wall, {cx, base + CEIL / 2, cz + sd * .8f}, {.2f, CEIL, .4f}); m.col(cx - .1f, cx + .1f, base - .5f, base + CEIL, cz + sd * .8f - .2f, cz + sd * .8f + .2f); }
            m.box(m.L_wall, {cx, base + (CEIL + 2.2f) / 2, cz}, {.2f, CEIL - 2.2f, 1.2f}); m.door({cx, base, cz - .6f}, 1.2f, 2.15f, 0, 1, p.name, m.L_doorWood); }
          else { for (float sd : {-1.f, 1.f}) { m.box(m.L_wall, {cx + sd * .8f, base + CEIL / 2, cz}, {.4f, CEIL, .2f}); m.col(cx + sd * .8f - .2f, cx + sd * .8f + .2f, base - .5f, base + CEIL, cz - .1f, cz + .1f); }
            m.box(m.L_wall, {cx, base + (CEIL + 2.2f) / 2, cz}, {1.2f, CEIL - 2.2f, .2f}); m.door({cx - .6f, base, cz}, 1.2f, 2.15f, 1, 1, p.name, m.L_doorWood); } }
        continue; }
      // a light or two (some dead), a sign for shops, a few things inside
      const bool lit = p.type == C_GUARD || p.type == C_EXIT || rnd() < .55f; const int nl = std::max(1, p.n / 24);
      for (int i = 0; i < nl; i++) { const float lx = x0 + (x1 - x0) * (i + .5f) / nl; m.box(lit ? m.L_panel : m.L_lampOff, {lx, base + CEIL - .04f, zm}, {1.2f, .03f, .6f});
        if (lit) { Lamp L; L.pos = {lx, base + CEIL - .3f, zm}; L.color = p.type == C_GARAGE ? glm::vec3(.8f, .95f, 1) : glm::vec3(1, .92f, .78f); L.intensity = 4; L.range = 9; L.flicker = rnd() < .3f ? .5f : 0; L.phase = rnd() * 30; m.lamp(L); } }
      if (p.type == C_SHOP) { Mall::Look l; l.color = glm::vec3(.02f); l.emissive = glm::vec3(1); l.emK = 2; l.tex = texSign(p.name, 0xf0e0c0, 0x141414, 512, 96); const int lk = m.look(l);
        // on its front (an edge that meets an open place)
        for (int y = p.y0; y <= p.y1 + 1; y++) for (int x = p.x0; x <= p.x1 + 1; x++) {}
        bool done = false; for (int x = p.x0; x <= p.x1 && !done; x++) for (int dy : {-1, 1}) { const int yy = dy < 0 ? p.y0 - 1 : p.y1 + 1; if (openType(C(p.f, x, yy)) && x == (p.x0 + p.x1) / 2) { m.quad(lk, {WX_(x) + CS / 2, base + CEIL - .4f, (dy < 0 ? z0 : z1) + dy * .12f}, std::min(6.f, x1 - x0 - .5f), .7f, dy < 0 ? 3.14159f : 0); done = true; break; } }
        if (!done) for (int y = p.y0; y <= p.y1 && !done; y++) for (int dx : {-1, 1}) { const int xx = dx < 0 ? p.x0 - 1 : p.x1 + 1; if (openType(C(p.f, xx, y)) && y == (p.y0 + p.y1) / 2) { m.quad(lk, {(dx < 0 ? x0 : x1) + dx * .12f, base + CEIL - .4f, WZ_(y) + CS / 2}, std::min(6.f, z1 - z0 - .5f), .7f, dx < 0 ? -1.5707963f : 1.5707963f); done = true; break; } }
        if (x1 - x0 > 4 && z1 - z0 > 4) { m.box(m.L_dark, {xm, base + .8f, zm}, {std::max(1.f, (x1 - x0) * .5f), 1.6f, .9f}); m.col(xm - (x1 - x0) * .25f, xm + (x1 - x0) * .25f, base - .5f, base + 1.7f, zm - .45f, zm + .45f); } }
      else if (p.type == C_HOUSE || p.type == C_APARTMENT) { m.box(m.L_fabric, {x0 + 1.2f, base + .4f, zm}, {.9f, .8f, 2.2f}); m.col(x0 + .75f, x0 + 1.65f, base - .5f, base + .9f, zm - 1.1f, zm + 1.1f);
        m.box(m.L_wood, {xm, base + .4f, zm}, {1.2f, .05f, .8f}); m.box(m.L_white, {x1 - 1.1f, base + .3f, z0 + 1.2f}, {1.6f, .5f, 2}); m.col(x1 - 1.9f, x1 - .3f, base - .5f, base + .6f, z0 + .2f, z0 + 2.2f); }
      else if (p.type == C_GARAGE) { Mall::Look l; l.color = glm::vec3(.12f, .14f, .16f); l.rough = .25f; l.metal = .6f; const int ck = m.look(l); const glm::vec3 cb(xm, base, zm);
        m.box(ck, cb + glm::vec3(0, .65f, 0), {4.4f, .7f, 1.8f}); m.box(ck, cb + glm::vec3(-.2f, 1.25f, 0), {2.4f, .55f, 1.7f}); m.box(m.L_glass, cb + glm::vec3(-.2f, 1.25f, 0), {2.42f, .45f, 1.72f}); m.col(xm - 2.2f, xm + 2.2f, base - .5f, base + 1.6f, zm - .9f, zm + .9f); }
      else if (p.type == C_WAREHOUSE) { for (float zz = z0 + 1; zz < z1 - .5f; zz += 3) { m.box(m.L_steel, {xm, base + 1.2f, zz}, {std::max(1.f, x1 - x0 - 2), 2.4f, .8f}); m.col(x0 + 1, x1 - 1, base - .5f, base + 2.5f, zz - .45f, zz + .45f); } }
      else if (p.type == C_GUARD) { m.box(m.L_wood, {xm, base + .75f, zm}, {2.4f, .05f, 1}); for (int i = 0; i < 3; i++) m.quad(m.L_screen, {xm - .8f + i * .8f, base + 1.2f, zm - .45f}, .7f, .45f, 0); m.col(xm - 1.2f, xm + 1.2f, base - .5f, base + .9f, zm - .5f, zm + .5f); }
      else if (p.type == C_EXIT) { m.quad(m.L_exit, {xm, base + CEIL - .5f, zm}, 2, .5f, 0); m.quad(m.L_exitOn, {xm, base + CEIL - .51f, zm}, 2, .5f, 0); m.exitZone = {x0, x1, z0, z1}; m.exitFloor = p.f; }
    }
    // the start, the tapes, the shadows, things to find
    bool start = false;
    for (int f = 0; f <= topF; f++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { const int k = d.mark[f][y][x]; if (!k) continue; const glm::vec3 p(WX_(x) + CS / 2, f * FH, WZ_(y) + CS / 2);
      if (k == K_START) { m.spawn = p; start = true; } else if (k == K_TAPE && tapes < 5) m.pickups.push_back({0, p, false, tapes++}); else if (k == K_ENEMY) m.enemySpots.push_back(p);
      else if (k == K_ITEM) m.pickups.push_back({1 + (int)(rnd() * 3) % 3, p, false, 0}); }
    if (!start) for (const P& p : places) if (openType(p.type) && p.f == 0) { m.spawn = {WX_((p.x0 + p.x1) / 2) + CS / 2, 0, WZ_((p.y0 + p.y1) / 2) + CS / 2}; break; }
    m.tapeCount = tapes; m.finish(); }
  struct Rng { uint32_t s; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xffffff) / 16777216.f; } };
};
void devBuild(Mall& m, const DevMap& d) { DevBuild::run(m, d); }

// ---------------------------------------------------------------- the editor
int devEditor(DevMap& d, const std::string& file, float dt) {
  static int tool = C_CORRIDOR, mk = K_NONE, floorSel = 0, dirSel = 0; static bool naming = false; static glm::ivec3 nameCell; static char nameBuf[96] = ""; static std::string msg; static float msgT = 0; static float zoom = 1; static ImVec2 pan(0, 0); static int shopNo = 0;
  (void)dt; ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetForegroundDrawList(); const ImVec2 S = io.DisplaySize; const float K = std::max(.6f, S.y / 900.f); const ImVec2 M = ImGui::GetMousePos();
  ImFont* fb = pge::gameFont("body") ? pge::gameFont("body") : io.Fonts->Fonts[0];
  auto txt = [&](ImVec2 p, float sz, ImU32 c, const std::string& s, float align = 0) { const std::string v = pge::visualText(s); const ImVec2 ts = fb->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); p.x -= ts.x * align; dl->AddText(fb, sz, p, c, v.c_str()); return ts; };
  dl->AddRectFilled({0, 0}, S, IM_COL32(14, 15, 18, 255));
  const bool click = ImGui::IsMouseClicked(0), held = ImGui::IsMouseDown(0), rheld = ImGui::IsMouseDown(1);
  auto btn = [&](ImVec2 a, ImVec2 b, const std::string& l, bool on, uint32_t sw = 0) { const bool hv = M.x >= a.x && M.x < b.x && M.y >= a.y && M.y < b.y && !naming;
    dl->AddRectFilled(a, b, on ? IM_COL32(200, 40, 50, 230) : hv ? IM_COL32(60, 64, 72, 255) : IM_COL32(36, 38, 44, 255), 4 * K);
    if (sw) dl->AddRectFilled({b.x - 22 * K, a.y + 7 * K}, {b.x - 8 * K, b.y - 7 * K}, IM_COL32(sw >> 16 & 255, sw >> 8 & 255, sw & 255, 255), 2 * K);
    txt({b.x - (sw ? 30 : 10) * K, (a.y + b.y) / 2 - 11 * K}, 18 * K, IM_COL32(235, 235, 235, 255), l, 1); return hv && click; };
  // the palette on the right: two columns, so the map gets the rest of the screen
  const float pw = 250 * K, px1 = S.x - 10 * K, px0 = px1 - pw, cw = (pw - 6 * K) / 2, bh = 26 * K; float y = 10 * K;
  txt({px1, y}, 20 * K, IM_COL32(255, 255, 255, 255), "وضع المبرمج · رسم الخريطة", 1); y += 32 * K;
  int slot = 0; auto pbtn = [&](const std::string& l, bool on, uint32_t sw = 0) { const int c = slot % 2; const float x1 = px1 - c * (cw + 6 * K); const float yy = y + (slot / 2) * (bh + 4 * K); slot++; return btn({x1 - cw, yy}, {x1, yy + bh}, l, on, sw); };
  for (int c = 1; c < C_COUNT; c++) if (pbtn(cellName(c), tool == c && !mk, CELL_COL[c])) { tool = c; mk = K_NONE; }
  if (pbtn("ممحاة", tool == 0 && !mk)) { tool = 0; mk = K_NONE; }
  static const char* MK[5] = {"", "البداية", "شريط", "ظل (عدو)", "غرض"}; for (int k = 1; k < 5; k++) if (pbtn(MK[k], mk == k)) mk = k;
  if (pbtn("تسمية مكان", mk == 5)) mk = 5;
  { static const char* DN[4] = {"يمين", "يسار", "تحت", "فوق"}; if (pbtn(std::string("الطلوع: ") + DN[dirSel], false)) dirSel = (dirSel + 1) % 4; }
  if (pbtn(std::string("رقم المحل: ") + std::to_string(shopNo + 1), false)) shopNo = (shopNo + 1) % 4;
  y += ((slot + 1) / 2) * (bh + 4 * K) + 8 * K;
  txt({px1, y}, 14 * K, IM_COL32(160, 160, 160, 255), "محلين جنب بعض: غيّر رقم المحل", 1); y += 22 * K;
  // floors, file (a thin bar on top)
  float bx = 10 * K; static const char* FN[5] = {"الأرضي", "الأول", "الثاني", "الثالث", "الرابع"}; const float tb = 34 * K;
  for (int f = 4; f >= 0; f--) { if (btn({bx, 8 * K}, {bx + 84 * K, 8 * K + tb}, FN[f], floorSel == f)) floorSel = f; bx += 88 * K; }
  int result = 0; bx += 14 * K;
  if (btn({bx, 8 * K}, {bx + 80 * K, 8 * K + tb}, "حفظ", false)) { msg = d.save(file) ? "انحفظت الخريطة" : "ما قدرت أحفظ"; msgT = 2.5f; } bx += 84 * K;
  if (btn({bx, 8 * K}, {bx + 80 * K, 8 * K + tb}, "العب", false)) { d.save(file); result = 1; } bx += 84 * K;
  if (btn({bx, 8 * K}, {bx + 100 * K, 8 * K + tb}, "مسح الدور", false)) { std::memset(d.cell[floorSel], 0, sizeof d.cell[floorSel]); std::memset(d.mark[floorSel], 0, sizeof d.mark[floorSel]); } bx += 104 * K;
  if (btn({bx, 8 * K}, {bx + 110 * K, 8 * K + tb}, "خريطة المول", false)) { d.sample(); msg = "رجعت خريطة المول"; msgT = 2.5f; } bx += 114 * K;
  if (btn({bx, 8 * K}, {bx + 80 * K, 8 * K + tb}, "رجوع", false) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !naming)) { d.save(file); result = 2; }
  // the grid (2 m squares), the floor below faint; the wheel zooms where the mouse is, the middle button (or the arrows) moves the map
  const float gx0 = 10 * K, gy0 = 8 * K + tb + 8 * K, gx1 = px0 - 10 * K, gy1 = S.y - 28 * K, aw = gx1 - gx0, ah = gy1 - gy0;
  const float fit = std::min(aw / DevMap::W, ah / DevMap::H); const bool inGrid = M.x >= gx0 && M.x < gx1 && M.y >= gy0 && M.y < gy1 && !naming;
  if (io.MouseWheel != 0 && inGrid) { const float old = fit * zoom; const float nz = std::clamp(zoom * (io.MouseWheel > 0 ? 1.15f : .87f), 1.f, 6.f); const float now = fit * nz;
    pan.x = (M.x - gx0) - ((M.x - gx0) - pan.x) * now / old; pan.y = (M.y - gy0) - ((M.y - gy0) - pan.y) * now / old; zoom = nz; }
  if (ImGui::IsMouseDragging(2) && inGrid) { pan.x += io.MouseDelta.x; pan.y += io.MouseDelta.y; }
  if (!naming) { const float st = 600 * dt; if (ImGui::IsKeyDown(ImGuiKey_LeftArrow)) pan.x += st; if (ImGui::IsKeyDown(ImGuiKey_RightArrow)) pan.x -= st; if (ImGui::IsKeyDown(ImGuiKey_UpArrow)) pan.y += st; if (ImGui::IsKeyDown(ImGuiKey_DownArrow)) pan.y -= st; }
  const float cs = fit * zoom; { const float mw = DevMap::W * cs, mh = DevMap::H * cs;
    pan.x = mw <= aw ? (aw - mw) / 2 : std::clamp(pan.x, aw - mw, 0.f); pan.y = mh <= ah ? (ah - mh) / 2 : std::clamp(pan.y, ah - mh, 0.f); }
  const float ox = gx0 + pan.x, oy = gy0 + pan.y;
  dl->PushClipRect({gx0, gy0}, {gx1, gy1}, true);
  for (int yy = 0; yy < DevMap::H; yy++) for (int xx = 0; xx < DevMap::W; xx++) { const ImVec2 a(ox + xx * cs, oy + yy * cs), b(a.x + cs - 1, a.y + cs - 1); if (b.x < gx0 || a.x > gx1 || b.y < gy0 || a.y > gy1) continue;
    const int c = d.cell[floorSel][yy][xx]; ImU32 col = IM_COL32(26, 28, 33, 255);
    if (!c && floorSel > 0 && d.cell[floorSel - 1][yy][xx]) col = IM_COL32(38, 40, 46, 255);
    if (c) { const uint32_t v = CELL_COL[c]; int r = v >> 16 & 255, g = v >> 8 & 255, bl = v & 255; if (c == C_SHOP && d.dir[floorSel][yy][xx] % 2) { r = r * 3 / 4; g = g * 3 / 4; bl = bl * 3 / 4; } col = IM_COL32(r, g, bl, 255); }
    dl->AddRectFilled(a, b, col);
    if (c == C_ESCALATOR || c == C_STAIRS) { const int dd = d.dir[floorSel][yy][xx]; const ImVec2 m((a.x + b.x) / 2, (a.y + b.y) / 2); const float r = cs * .3f; ImVec2 t = m; if (dd == 0) t.x += r; else if (dd == 1) t.x -= r; else if (dd == 2) t.y += r; else t.y -= r;
      dl->AddLine({2 * m.x - t.x, 2 * m.y - t.y}, t, IM_COL32(20, 20, 20, 255), 2); dl->AddCircleFilled(t, cs * .1f, IM_COL32(20, 20, 20, 255)); }
    const int k = d.mark[floorSel][yy][xx]; if (k) { static const ImU32 KC[5] = {0, IM_COL32(60, 255, 120, 255), IM_COL32(255, 60, 60, 255), IM_COL32(10, 10, 10, 255), IM_COL32(255, 220, 60, 255)}; dl->AddCircleFilled({(a.x + b.x) / 2, (a.y + b.y) / 2}, cs * .3f, KC[k]); dl->AddCircle({(a.x + b.x) / 2, (a.y + b.y) / 2}, cs * .3f, IM_COL32(255, 255, 255, 200), 0, 1.5f); }
    const bool hv = inGrid && M.x >= a.x && M.x <= b.x + 1 && M.y >= a.y && M.y <= b.y + 1;
    if (hv) { dl->AddRect(a, b, IM_COL32(255, 255, 255, 255), 0, 0, 2);
      if (held) { if (mk == 5) { if (click && c) { naming = true; nameCell = {floorSel, xx, yy}; std::snprintf(nameBuf, sizeof nameBuf, "%s", d.nameAt(floorSel, xx, yy).c_str()); } }
        else if (mk) d.mark[floorSel][yy][xx] = (unsigned char)mk; else { d.cell[floorSel][yy][xx] = (unsigned char)tool; d.dir[floorSel][yy][xx] = (unsigned char)(tool == C_SHOP ? shopNo : dirSel); } }
      if (rheld) { if (mk && mk != 5) d.mark[floorSel][yy][xx] = 0; else d.cell[floorSel][yy][xx] = 0; } } }
  // the places' names on the grid (where they fit)
  for (auto& [p, n] : d.names) if (p.x == floorSel) { const float fs = std::clamp(cs * 1.1f, 9 * K, 18 * K); txt({ox + (p.y + .5f) * cs, oy + (p.z + .5f) * cs - fs * .6f}, fs, IM_COL32(255, 255, 255, 235), n, .5f); }
  dl->PopClipRect();
  txt({gx0, S.y - 24 * K}, 14 * K, IM_COL32(170, 170, 170, 255), "يسار: ارسم · يمين: امسح · العجلة: تكبير · الزر الأوسط أو الأسهم: تحريك · كل مربع 2 م · الدرج الكهربائي يطلع للدور اللي فوقه باتجاه السهم", 0);
  if (msgT > 0) { msgT -= dt; txt({S.x / 2, S.y - 60 * K}, 20 * K, IM_COL32(255, 220, 120, 255), msg, .5f); }
  if (naming) { ImGui::SetNextWindowPos({S.x / 2, S.y / 2}, ImGuiCond_Always, {.5f, .5f}); ImGui::SetNextWindowSize({420 * K, 0});
    ImGui::PushFont(fb); ImGui::Begin("##name", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted(pge::visualText("اسم المكان (مثلاً: متجر محمد)").c_str()); ImGui::SetKeyboardFocusHere(); const bool ok = ImGui::InputText("##n", nameBuf, sizeof nameBuf, ImGuiInputTextFlags_EnterReturnsTrue);
    if (ok || ImGui::Button(pge::visualText("حفظ").c_str())) { std::string n = nameBuf; auto& v = d.names; v.erase(std::remove_if(v.begin(), v.end(), [&](auto& q) { return q.first.x == nameCell.x && d.nameAt(nameCell.x, nameCell.y, nameCell.z) == q.second && d.cell[q.first.x][q.first.z][q.first.y] == d.cell[nameCell.x][nameCell.z][nameCell.y]; }), v.end());
      if (!n.empty()) v.push_back({nameCell, n}); naming = false; }
    ImGui::SameLine(); if (ImGui::Button(pge::visualText("إلغاء").c_str())) naming = false;
    if (nameBuf[0]) ImGui::TextUnformatted(pge::visualText(nameBuf).c_str());   // how it will read (joined, right to left)
    ImGui::End(); ImGui::PopFont(); }
  return result; }
}  // namespace tlr
