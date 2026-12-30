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
#include <deque>
#include <map>
#include <memory>
#include <sstream>

namespace tlr {
static const char* CELL_NAMES[C_COUNT] = {"ممحاة", "ممر", "محل", "لوبي", "مصعد", "درج كهربائي", "درج", "باب", "منزل", "شقة", "جراج", "غرفة", "مستودع", "غرفة الحارس", "مخرج", "باب دبل", "مستودع محل", "حمام"};
static const uint32_t CELL_COL[C_COUNT] = {0x1a1c20, 0x8a8f98, 0x3a7ad8, 0xd8c070, 0xb050d0, 0x40c0c0, 0x60a060, 0xe08030, 0xc07850, 0xa060b0, 0x707070, 0x5a9a7a, 0x8a6a40, 0x2a50a0, 0xe03030, 0xffb050, 0x4a6a9a, 0x9ad0e0};
const char* cellName(int c) { return CELL_NAMES[std::clamp(c, 0, C_COUNT - 1)]; }
static bool openType(int c) { return c == C_CORRIDOR || c == C_LOBBY || c == C_EXIT; }
static bool isDoor(int c) { return c == C_DOOR || c == C_DOUBLEDOOR; }
static bool passType(int c) { return c == C_ESCALATOR || c == C_STAIRS || c == C_LIFT; }

// what stands on a line between two squares (the builder and the editor agree through this)
enum WallKind { WK_NONE, WK_WALL, WK_OUTER, WK_GLASS, WK_DOOR, WK_DOUBLE };
static int wallAt(const DevMap& d, int f, int dirn, int x, int y) {   // dirn 0: the line on the left of (x, y) · 1: the line above it
  auto C = [&](int ff, int xx, int yy) -> int { return (ff < 0 || ff >= DevMap::F || xx < 0 || yy < 0 || xx >= DevMap::W || yy >= DevMap::H) ? 0 : d.cell[ff][yy][xx]; };
  const int ax = x - (dirn == 0 ? 1 : 0), ay = y - (dirn == 1 ? 1 : 0); const int a = C(f, ax, ay), b = C(f, x, y); if (!a && !b) return WK_NONE;
  const int e = dirn == 0 ? (y < DevMap::H ? d.edgeV[f][y][x] : 0) : (x < DevMap::W ? d.edgeH[f][y][x] : 0);
  if (e == E_DOOR) return WK_DOOR; if (e == E_DOUBLE) return WK_DOUBLE; if (e == E_WALL) return WK_WALL;
  auto ramp = [&](int xx, int yy) { const int c = C(f - 1, xx, yy); return c == C_ESCALATOR || c == C_STAIRS; };
  if (ramp(ax, ay) || ramp(x, y)) return WK_NONE;
  if (!a || !b) return WK_OUTER;
  if (d.sameUnit(f, ax, ay, x, y)) return WK_NONE;
  if (openType(a) && openType(b)) return WK_NONE;
  if ((a == C_LIFT || b == C_LIFT) && openType(a == C_LIFT ? b : a)) return WK_NONE;
  if (passType(a) || passType(b)) return (a == C_LIFT || b == C_LIFT) ? WK_WALL : WK_NONE;
  if ((a == C_SHOP && openType(b)) || (b == C_SHOP && openType(a))) return WK_GLASS;
  return WK_WALL; }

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
  std::ofstream o(file, std::ios::binary); if (!o) return false; o << "TLR-DEVMAP 4\n";
  for (int f = 0; f < F; f++) for (int y = 0; y < H; y++) { o << "r " << f << " " << y << " "; for (int x = 0; x < W; x++) { o << (char)('a' + cell[f][y][x]) << (char)('a' + mark[f][y][x]) << (char)('a' + dir[f][y][x]); } o << "\n"; }
  for (int f = 0; f < F; f++) { for (int y = 0; y < H; y++) { bool any = false; for (int x = 0; x <= W; x++) any |= edgeV[f][y][x] != 0; if (!any) continue; o << "v " << f << " " << y << " "; for (int x = 0; x <= W; x++) o << (char)('a' + edgeV[f][y][x]); o << "\n"; }
    for (int y = 0; y <= H; y++) { bool any = false; for (int x = 0; x < W; x++) any |= edgeH[f][y][x] != 0; if (!any) continue; o << "h " << f << " " << y << " "; for (int x = 0; x < W; x++) o << (char)('a' + edgeH[f][y][x]); o << "\n"; } }
  for (auto& [p, n] : names) { std::string v = n; for (char& c : v) if (c == '\n') c = ' '; o << "n " << p.x << " " << p.y << " " << p.z << " " << v << "\n"; }
  return (bool)o; }
bool DevMap::load(const std::string& file) {
  std::ifstream in(file, std::ios::binary); std::string l; if (!std::getline(in, l) || l.rfind("TLR-DEVMAP 4", 0) != 0) { in.close(); if (l.rfind("TLR-DEVMAP", 0) == 0) std::rename(file.c_str(), (file + ".old").c_str()); return false; }   // the old small example: kept aside, the mall takes its place
  std::memset(cell, 0, sizeof cell); std::memset(mark, 0, sizeof mark); std::memset(dir, 0, sizeof dir); std::memset(edgeV, 0, sizeof edgeV); std::memset(edgeH, 0, sizeof edgeH); names.clear();
  while (std::getline(in, l)) { std::istringstream ls(l); std::string k; ls >> k;
    if (k == "r") { int f, y; std::string row; ls >> f >> y >> row; if (f < 0 || f >= F || y < 0 || y >= H) continue; for (int x = 0; x < W && x * 3 + 2 < (int)row.size(); x++) { cell[f][y][x] = (unsigned char)std::clamp(row[x * 3] - 'a', 0, C_COUNT - 1); mark[f][y][x] = (unsigned char)std::clamp(row[x * 3 + 1] - 'a', 0, 4); dir[f][y][x] = (unsigned char)std::clamp(row[x * 3 + 2] - 'a', 0, 3); } }
    else if (k == "v" || k == "h") { int f, y; std::string row; ls >> f >> y >> row; if (f < 0 || f >= F || y < 0 || y > H || (k == "v" && y >= H)) continue;
      if (k == "v") { for (int x = 0; x <= W && x < (int)row.size(); x++) edgeV[f][y][x] = (unsigned char)std::clamp(row[x] - 'a', 0, 3); } else for (int x = 0; x < W && x < (int)row.size(); x++) edgeH[f][y][x] = (unsigned char)std::clamp(row[x] - 'a', 0, 3); }
    else if (k == "n") { int f, x, y; ls >> f >> x >> y; std::string n; std::getline(ls, n); if (!n.empty() && n[0] == ' ') n.erase(0, 1); if (!n.empty()) names.push_back({{f, x, y}, n}); } }
  return true; }
void DevMap::sample() {
  std::memset(cell, 0, sizeof cell); std::memset(mark, 0, sizeof mark); std::memset(dir, 0, sizeof dir); std::memset(edgeV, 0, sizeof edgeV); std::memset(edgeH, 0, sizeof edgeH); names.clear();
  auto rect = [&](int f, int x0, int y0, int x1, int y1, int c, int dd = 0) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { cell[f][y][x] = (unsigned char)c; dir[f][y][x] = (unsigned char)dd; } };
  auto name = [&](int f, int x, int y, const char* n) { names.push_back({{f, x, y}, n}); };
  // the mall, one square a metre: the south gate on the left, the food court on the right; across (top to bottom): rooms · shops (their storerooms behind) · walkway · atrium · walkway · shops · rooms
  static const char* SH[16] = {"ميغا مارت", "غلوبال فاشن", "تك سيتي", "مكتبة الصدى", "أوربان وير", "كافيه يونيفرس", "متجر محمد", "برجر هاوس", "توي بلانيت", "عطور الليل", "شو زون", "فون سنتر", "قهوة المساء", "ساعات الذهب", "غلوبال بوكس", "ستايل"};
  static const char* FD[10] = {"مطعم البيت الشامي", "سوشي قو", "بيتزا روما", "مندي الريف", "ستيك هاوس", "نودلز بار", "مطعم البحر", "برجر هاوس", "حلويات الشرق", "كافيه يونيفرس"};
  static const char* RM[5][2] = {{"غرفة الحارس", "الحمامات"}, {"غرفة الكهرباء", "الحمامات"}, {"غرفة المراقبة", "الحمامات"}, {"غرفة التكييف", "الحمامات"}, {"مخزن السينما", "الحمامات"}};
  static const char* RE[5][2] = {{"المستودع", "الجراج"}, {"غرفة الموظفين", "مستودع المحلات"}, {"مكتب الإدارة", "غرفة الموظفين"}, {"مستودع", "غرفة الصيانة"}, {"مطبخ المطاعم", "مخزن الملاهي"}};
  const int X0 = 14;                                   // the gate's wall; the mall runs 162 m to the right
  const int roomY[2] = {14, 86}, shopY[2] = {24, 76}; // each 10 m deep
  for (int f = 0; f < F; f++) {
    rect(f, X0, 34, X0 + 161, 43, C_CORRIDOR); rect(f, X0, 66, X0 + 161, 75, C_CORRIDOR); name(f, X0 + 80, 38, "الممشى الغربي"); name(f, X0 + 80, 70, "الممشى الشرقي");
    if (f == 0) { rect(0, X0, 44, X0 + 161, 65, C_LOBBY); name(0, X0 + 80, 54, "اللوبي"); rect(0, X0 - 3, 50, X0 - 1, 59, C_EXIT); name(0, X0 - 2, 54, "المخرج"); rect(0, X0 + 162, 44, X0 + 167, 65, C_LOBBY); }
    for (int c = 0; c < 2; c++) { const int cx = X0 + 50 + c * 56; if (f > 0) { rect(f, cx, 44, cx + 5, 65, C_CORRIDOR); name(f, cx + 2, 54, "الجسر"); } }
    for (int sd = 0; sd < 2; sd++) {
      const int y0 = shopY[sd], ry = roomY[sd];
      const int sy0 = sd == 0 ? y0 : y0 + 7, sy1 = sy0 + 2;          // the storeroom: the 3 m at the back of the shop
      const int fy0 = sd == 0 ? y0 + 3 : y0, fy1 = fy0 + 6;          // the shop floor: 7 m deep, open to the walkway
      for (int g = 0; g < 3; g++) for (int k = 0; k < 5; k++) { const int x = X0 + g * 56 + k * 10, i = g * 5 + k;
        const bool hall = f == F - 1 && g == 0;   // top floor: the cinema / the amusement hall fill the first five
        rect(f, x, fy0, x + 9, fy1, C_SHOP, hall ? 2 : i % 2); if (!hall) { rect(f, x, sy0, x + 9, sy1, C_SHOPSTORE, i % 2); edgeH[f][sd == 0 ? sy1 + 1 : sy0][x + 7] = E_DOOR; }   // the storeroom's door: in the 20 cm wall between it and the shop
        else rect(f, x, sy0, x + 9, sy1, C_SHOP, 2);
        const char* n = f == F - 1 ? FD[(i + sd * 5) % 10] : SH[(i * 3 + f * 5 + sd * 7) % 16]; if (hall) n = sd == 0 ? "السينما" : "الملاهي";
        if (!hall || k == 2) name(f, x + 4, (fy0 + fy1) / 2, n); if (!hall) name(f, x + 3, (sy0 + sy1) / 2, "مستودع المحل"); }
      for (int c = 0; c < 2; c++) { const int cx = X0 + 50 + c * 56; rect(f, cx, y0, cx + 5, y0 + 9, C_CORRIDOR); name(f, cx + 2, y0 + 4, "ممر");
        const int type = (sd == 0 && f == 0 && c == 0) ? C_GUARD : (sd == 1 && f == 0 && c == 1) ? C_GARAGE : (sd == 0 && c == 1) ? C_BATH : sd == 0 ? C_ROOM : C_WAREHOUSE;
        rect(f, cx - 8, ry, cx + 13, ry + 9, type); const int ey = sd == 0 ? ry + 10 : ry; edgeH[f][ey][cx + 2] = edgeH[f][ey][cx + 3] = E_DOUBLE;   // the corridor's end: a double door in the wall
        name(f, cx + 2, sd == 0 ? ry + 3 : ry + 5, sd == 0 ? RM[f][c] : RE[f][c]); } }
    // escalators: two banks across the atrium, 2 m wide; the next floor's pair right beside the landing
    if (f < F - 1) for (int b = 0; b < 2; b++) { const int bx = X0 + (b ? 72 : 24) + (f % 2) * 6; const int dd = f % 2 ? 3 : 2; rect(f, bx, 44, bx + 1, 65, C_ESCALATOR, dd); rect(f, bx + 3, 44, bx + 4, 65, C_ESCALATOR, dd); }
  }
  mark[0][54][X0 + 160] = K_START;
  mark[2][27][X0 + 66 + 3] = K_TAPE; mark[0][79][X0 + 30 + 4] = K_TAPE; mark[0][roomY[0] + 4][X0 + 46] = K_TAPE; mark[3][70][X0 + 40] = K_TAPE; mark[0][48][X0 + 12] = K_TAPE;
  for (int f = 0; f < F; f++) { mark[f][38][X0 + 20 + f * 26] = K_ENEMY; mark[f][70][X0 + 120 - f * 18] = K_ENEMY; mark[f][shopY[f % 2] + 4][X0 + 94 + f * 6] = K_ITEM; mark[f][shopY[1 - f % 2] + 5][X0 + 14 + f * 10] = K_ITEM; }
}

// ---------------------------------------------------------------- the level from the squares
struct DevBuild {
  static void run(Mall& m, const DevMap& d) {
    const int W = DevMap::W, H = DevMap::H; const float CS = 1;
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
        const int flk = t == C_SHOP || t == C_ROOM || t == C_GUARD || t == C_BATH ? m.L_shop : t == C_SHOPSTORE ? m.L_concrete : t == C_HOUSE ? m.L_wood : t == C_APARTMENT ? m.L_carpet : t == C_GARAGE || t == C_WAREHOUSE ? m.L_concrete : m.L_marble;
        m.box(flk, {xm, base - .05f, zm}, {L, .1f, CS}); if (f > 0) m.box(m.L_slab, {xm, base - .4f, zm}, {L, .6f, CS});
        m.surf({x0, x1, z0, z1, base, base});
        m.box(t == C_GARAGE || t == C_WAREHOUSE ? m.L_slab : m.L_ceil, {xm, base + CEIL, zm}, {L, .06f, CS});
        x = e + 1; }
      // walls: where two places meet (or a place meets nothing); shop fronts are glass with openings; open places run into each other
      std::vector<char> used((H + 1) * (W + 1) * 2, 0);
      for (int y = 0; y <= H; y++) for (int x = 0; x <= W; x++) for (int dirn = 0; dirn < 2; dirn++) {
        const int ax = x - (dirn == 0 ? 1 : 0), ay = y - (dirn == 1 ? 1 : 0), bx = x, by = y;   // dirn 0: the line between (x-1,y) and (x,y) · 1: between (x,y-1) and (x,y)
        if (dirn == 0 && y >= H) continue; if (dirn == 1 && x >= W) continue; if (used[(y * (W + 1) + x) * 2 + dirn]) continue;
        const int k = wallAt(d, f, dirn, x, y); if (k == WK_NONE) continue;
        const int a = C(f, ax, ay), b = C(f, bx, by); const bool outer = !a || !b;
        float wx, wz, sx, sz; if (dirn == 0) { wx = WX_(x); wz = WZ_(y) + CS / 2; sx = .2f; sz = CS; } else { wx = WX_(x) + CS / 2; wz = WZ_(y); sx = CS; sz = .2f; }
        if (k == WK_DOOR || k == WK_DOUBLE) {   // a door in the 20 cm wall: one leaf a metre wide, or two leaves over two metres that open together
          bool dbl = false; if (k == WK_DOUBLE) { const int nx = x + (dirn == 1 ? 1 : 0), ny = y + (dirn == 0 ? 1 : 0); if (nx <= W && ny <= H && wallAt(d, f, dirn, nx, ny) == WK_DOUBLE && !used[(ny * (W + 1) + nx) * 2 + dirn]) { dbl = true; used[(ny * (W + 1) + nx) * 2 + dirn] = 1; } }
          const float w = dbl ? 2 * CS : CS; const char* nm = dbl ? cellName(C_DOUBLEDOOR) : cellName(C_DOOR);
          if (dirn == 1) { const float zc = WZ_(y), xa = WX_(x), xb = xa + w; m.box(m.L_wall, {(xa + xb) / 2, base + (CEIL + 2.15f) / 2, zc}, {w, CEIL - 2.15f, .2f});
            if (dbl) { const int i0 = (int)m.doors.size(); m.door({xa + .02f, base, zc}, w / 2 - .03f, 2.1f, 1, 1, nm, m.L_doorWood); m.door({xb - .02f, base, zc}, -(w / 2 - .03f), 2.1f, 1, 1, nm, m.L_doorWood); m.doors[i0].pair = i0 + 1; m.doors[i0 + 1].pair = i0; }
            else m.door({xa + .04f, base, zc}, w - .08f, 2.1f, 1, 1, nm, m.L_doorWood); }
          else { const float xc = WX_(x), za = WZ_(y), zb = za + w; m.box(m.L_wall, {xc, base + (CEIL + 2.15f) / 2, (za + zb) / 2}, {.2f, CEIL - 2.15f, w});
            if (dbl) { const int i0 = (int)m.doors.size(); m.door({xc, base, za + .02f}, w / 2 - .03f, 2.1f, 0, 1, nm, m.L_doorWood); m.door({xc, base, zb - .02f}, -(w / 2 - .03f), 2.1f, 0, 1, nm, m.L_doorWood); m.doors[i0].pair = i0 + 1; m.doors[i0 + 1].pair = i0; }
            else m.door({xc, base, za + .04f}, w - .08f, 2.1f, 0, 1, nm, m.L_doorWood); }
          continue; }
        const int along = dirn == 0 ? y : x;
        if (k == WK_GLASS) { const P& sp = places[R(f, a == C_SHOP ? ax : bx, a == C_SHOP ? ay : by)]; const float mid = dirn == 0 ? (sp.y0 + sp.y1) / 2.f : (sp.x0 + sp.x1) / 2.f;
          if (std::fabs(along - mid) <= 1.6f) { m.box(m.L_fascia, {wx, base + CEIL - .4f, wz}, {sx + .02f, .8f, sz}); continue; }   // the way in: three metres in the middle of the front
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
      if (isDoor(p.type)) continue;   // (old maps: doors now stand on the lines)
      // a light or two (some dead), a sign for shops, a few things inside
      const bool lit = p.type == C_GUARD || p.type == C_EXIT || rnd() < .55f; const int nl = std::max(1, p.n / 90);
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
      else if (p.type == C_BATH) {   // a washroom: toilet stalls along the wall away from the door, sinks under mirrors along the door's wall (kept clear of the doorway)
        const bool longX = (x1 - x0) >= (z1 - z0); const float L = longX ? x1 - x0 : z1 - z0, D = longX ? z1 - z0 : x1 - x0;
        bool doorHi = false; std::vector<float> dU;   // which long wall has the door, and where along it
        if (longX) { for (int x = p.x0; x <= p.x1; x++) { if (d.edgeH[p.f][p.y1 + 1][x]) { doorHi = true; dU.push_back(WX_(x)); } if (d.edgeH[p.f][p.y0][x]) dU.push_back(WX_(x)); } }
        else { for (int y = p.y0; y <= p.y1; y++) { if (d.edgeV[p.f][y][p.x1 + 1]) { doorHi = true; dU.push_back(WZ_(y)); } if (d.edgeV[p.f][y][p.x0]) dU.push_back(WZ_(y)); } }
        auto clear = [&](float u) { for (float d : dU) if (std::fabs(u - d - .5f) < 1.8f) return false; return true; };
        const float lo = longX ? z0 : x0, hi = longX ? z1 : x1, kW = doorHi ? hi - .35f : lo + .35f, kM = doorHi ? hi - .03f : lo + .03f, sW = doorHi ? lo + .75f : hi - .75f, sB = doorHi ? lo : hi, sgn = doorHi ? 1.f : -1.f;
        auto P = [&](float u, float v, float y) { return longX ? glm::vec3(u, y, v) : glm::vec3(v, y, u); };
        auto S = [&](float a, float b) { return longX ? glm::vec3(a, 0, b) : glm::vec3(b, 0, a); };
        const int nS = std::max(1, (int)((L - .6f) / 1.1f));
        for (int i = 0; i < nS; i++) { const float u = (longX ? x0 : z0) + .6f + i * 1.1f + .5f; if (u > (longX ? x1 : z1) - .5f) break;
          if (clear(u)) { m.box(m.L_white, P(u, kW, base + .85f), S(.55f, .45f) + glm::vec3(0, .12f, 0)); m.box(m.L_glass, P(u, kM, base + 1.6f), S(.9f, .02f) + glm::vec3(0, .8f, 0));
            const glm::vec3 a = P(u - .3f, kW - .3f, 0), b = P(u + .3f, kW + .3f, 0); m.col(std::min(a.x, b.x), std::max(a.x, b.x), base - .5f, base + .9f, std::min(a.z, b.z), std::max(a.z, b.z)); }
          if (D > 2.8f) { const glm::vec3 t = P(u, sB + sgn * .4f, base + .2f); m.box(m.L_white, t, {.38f, .4f, .38f}); m.col(t.x - .2f, t.x + .2f, base - .5f, base + .45f, t.z - .2f, t.z + .2f);   // the toilet, and the partition between stalls
            const glm::vec3 w = P(u + .55f, sW, base + 1.05f); m.box(m.L_steel, w, S(.03f, 1.45f) + glm::vec3(0, 1.8f, 0)); const glm::vec3 a = P(u + .53f, sB, 0), b = P(u + .57f, sB + sgn * 1.5f, 0); m.col(std::min(a.x, b.x), std::max(a.x, b.x), base - .5f, base + 2, std::min(a.z, b.z), std::max(a.z, b.z)); } } }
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
  static int tool = C_CORRIDOR, mk = K_NONE, floorSel = 0, dirSel = 0; static bool naming = false; static glm::ivec3 nameCell; static char nameBuf[96] = ""; static std::string msg; static float msgT = 0; static float zoom = 1; static ImVec2 pan(0, 0); static int shopNo = 0, brush = 1, etool = 0; static bool rectMode = true, dragging = false; static int dragBtn = 0; static glm::ivec2 dragA(0);
  static std::deque<std::unique_ptr<DevMap>> undo, redo;   // every change can be taken back (Ctrl+Z) and put back (Ctrl+Y)
  auto pushUndo = [&]() { undo.push_back(std::make_unique<DevMap>(d)); if (undo.size() > 40) undo.pop_front(); redo.clear(); };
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
  for (int c = 1; c < C_COUNT; c++) { if (c == C_DOOR || c == C_DOUBLEDOOR) continue; if (pbtn(cellName(c), tool == c && !mk && !etool, CELL_COL[c])) { tool = c; mk = K_NONE; etool = 0; } }
  if (pbtn("ممحاة", tool == 0 && !mk && !etool)) { tool = 0; mk = K_NONE; etool = 0; }
  // on the lines between squares (20 cm, like the walls): a door (1 m), a double door (2 m), a wall
  if (pbtn("باب", etool == E_DOOR, CELL_COL[C_DOOR])) { etool = E_DOOR; mk = K_NONE; }
  if (pbtn("باب دبل", etool == E_DOUBLE, CELL_COL[C_DOUBLEDOOR])) { etool = E_DOUBLE; mk = K_NONE; }
  if (pbtn("جدار", etool == E_WALL, 0xe8e8ec)) { etool = E_WALL; mk = K_NONE; }
  static const char* MK[5] = {"", "البداية", "شريط", "ظل (عدو)", "غرض"}; for (int k = 1; k < 5; k++) if (pbtn(MK[k], mk == k)) { mk = k; etool = 0; }
  if (pbtn("تسمية مكان", mk == 5)) { mk = 5; etool = 0; }
  { static const char* DN[4] = {"يمين", "يسار", "تحت", "فوق"}; if (pbtn(std::string("الطلوع: ") + DN[dirSel], false)) dirSel = (dirSel + 1) % 4; }
  if (pbtn(std::string("رقم المحل: ") + std::to_string(shopNo + 1), false)) shopNo = (shopNo + 1) % 4;
  if (pbtn(rectMode ? "سحب مربع" : "فرشاة", rectMode)) rectMode = !rectMode;
  if (pbtn(std::string("الفرشاة ") + std::to_string(brush) + " م", false)) brush = brush == 1 ? 2 : brush == 2 ? 5 : brush == 5 ? 10 : 1;
  y += ((slot + 1) / 2) * (bh + 4 * K) + 8 * K;
  txt({px1, y}, 14 * K, IM_COL32(160, 160, 160, 255), "سحب مربع: من زاوية لزاوية", 1); y += 20 * K; txt({px1, y}, 14 * K, IM_COL32(160, 160, 160, 255), "المحلات اللي جنب بعض تنفصل لحالها", 1); y += 20 * K; txt({px1, y}, 14 * K, IM_COL32(160, 160, 160, 255), "الجدار والباب سمكهم 20 سم", 1); y += 20 * K; txt({px1, y}, 14 * K, IM_COL32(160, 160, 160, 255), "الباب متر · الدبل مترين · حطه على خط الجدار", 1); y += 22 * K;
  // floors, file (a thin bar on top)
  float bx = 10 * K; static const char* FN[5] = {"الأرضي", "الأول", "الثاني", "الثالث", "الرابع"}; const float tb = 34 * K;
  for (int f = 4; f >= 0; f--) { if (btn({bx, 8 * K}, {bx + 84 * K, 8 * K + tb}, FN[f], floorSel == f)) floorSel = f; bx += 88 * K; }
  int result = 0; bx += 14 * K;
  if (btn({bx, 8 * K}, {bx + 80 * K, 8 * K + tb}, "حفظ", false)) { msg = d.save(file) ? "انحفظت الخريطة" : "ما قدرت أحفظ"; msgT = 2.5f; } bx += 84 * K;
  if (btn({bx, 8 * K}, {bx + 120 * K, 8 * K + tb}, "جرّب الخريطة", false)) { d.save(file); result = 1; } bx += 124 * K;
  const bool ctrl = io.KeyCtrl && !naming;
  if ((btn({bx, 8 * K}, {bx + 80 * K, 8 * K + tb}, "تراجع", false) || (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z, false))) && !undo.empty()) { redo.push_back(std::make_unique<DevMap>(d)); d = *undo.back(); undo.pop_back(); } bx += 84 * K;
  if ((btn({bx, 8 * K}, {bx + 80 * K, 8 * K + tb}, "إعادة", false) || (ctrl && ImGui::IsKeyPressed(ImGuiKey_Y, false))) && !redo.empty()) { undo.push_back(std::make_unique<DevMap>(d)); d = *redo.back(); redo.pop_back(); } bx += 84 * K + 14 * K;
  if (btn({bx, 8 * K}, {bx + 100 * K, 8 * K + tb}, "مسح الدور", false)) { pushUndo(); std::memset(d.cell[floorSel], 0, sizeof d.cell[floorSel]); std::memset(d.mark[floorSel], 0, sizeof d.mark[floorSel]); std::memset(d.edgeV[floorSel], 0, sizeof d.edgeV[floorSel]); std::memset(d.edgeH[floorSel], 0, sizeof d.edgeH[floorSel]); } bx += 104 * K;
  if (btn({bx, 8 * K}, {bx + 110 * K, 8 * K + tb}, "خريطة المول", false)) { pushUndo(); d.sample(); msg = "رجعت خريطة المول"; msgT = 2.5f; } bx += 114 * K;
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
    if (c) { const uint32_t v = CELL_COL[c]; int r = v >> 16 & 255, g = v >> 8 & 255, bl = v & 255; if ((c == C_SHOP || c == C_SHOPSTORE) && d.dir[floorSel][yy][xx] % 2) { r = r * 3 / 4; g = g * 3 / 4; bl = bl * 3 / 4; } col = IM_COL32(r, g, bl, 255); }
    dl->AddRectFilled(a, b, col);
    if (c == C_ESCALATOR || c == C_STAIRS) { const int dd = d.dir[floorSel][yy][xx]; const ImVec2 m((a.x + b.x) / 2, (a.y + b.y) / 2); const float r = cs * .3f; ImVec2 t = m; if (dd == 0) t.x += r; else if (dd == 1) t.x -= r; else if (dd == 2) t.y += r; else t.y -= r;
      dl->AddLine({2 * m.x - t.x, 2 * m.y - t.y}, t, IM_COL32(20, 20, 20, 255), 2); dl->AddCircleFilled(t, cs * .1f, IM_COL32(20, 20, 20, 255)); }
    const int k = d.mark[floorSel][yy][xx]; if (k) { static const ImU32 KC[5] = {0, IM_COL32(60, 255, 120, 255), IM_COL32(255, 60, 60, 255), IM_COL32(10, 10, 10, 255), IM_COL32(255, 220, 60, 255)}; dl->AddCircleFilled({(a.x + b.x) / 2, (a.y + b.y) / 2}, cs * .3f, KC[k]); dl->AddCircle({(a.x + b.x) / 2, (a.y + b.y) / 2}, cs * .3f, IM_COL32(255, 255, 255, 200), 0, 1.5f); }
    const bool hv = inGrid && !etool && M.x >= a.x && M.x <= b.x + 1 && M.y >= a.y && M.y <= b.y + 1;
    if (hv) { dl->AddRect(a, b, IM_COL32(255, 255, 255, 255), 0, 0, 2);
      if ((click || ImGui::IsMouseClicked(1)) && mk != 5 && (mk || !rectMode)) pushUndo();
      if (held) { if (mk == 5) { if (click && c) { naming = true; nameCell = {floorSel, xx, yy}; std::snprintf(nameBuf, sizeof nameBuf, "%s", d.nameAt(floorSel, xx, yy).c_str()); } }
        else if (mk) d.mark[floorSel][yy][xx] = (unsigned char)mk;
        else if (!rectMode) for (int by = yy; by < std::min(DevMap::H, yy + brush); by++) for (int bx2 = xx; bx2 < std::min(DevMap::W, xx + brush); bx2++) { d.cell[floorSel][by][bx2] = (unsigned char)tool; d.dir[floorSel][by][bx2] = (unsigned char)(tool == C_SHOP || tool == C_SHOPSTORE ? shopNo : dirSel); } }
      if (rheld) { if (mk && mk != 5) d.mark[floorSel][yy][xx] = 0; else if (!mk && !rectMode) for (int by = yy; by < std::min(DevMap::H, yy + brush); by++) for (int bx2 = xx; bx2 < std::min(DevMap::W, xx + brush); bx2++) d.cell[floorSel][by][bx2] = 0; }
      if (brush > 1 && !rectMode && !mk) dl->AddRect(a, {a.x + cs * brush, a.y + cs * brush}, IM_COL32(255, 255, 255, 160), 0, 0, 1.5f); } }
  // the walls, to scale (20 cm), and the doors in them
  { const float th = std::max(3.f, cs * .2f); const int gx0i = std::max(0, (int)((gx0 - ox) / cs) - 1), gx1i = std::min(DevMap::W, (int)((gx1 - ox) / cs) + 1), gy0i = std::max(0, (int)((gy0 - oy) / cs) - 1), gy1i = std::min(DevMap::H, (int)((gy1 - oy) / cs) + 1);
    for (int yy = gy0i; yy <= gy1i; yy++) for (int xx = gx0i; xx <= gx1i; xx++) for (int dn = 0; dn < 2; dn++) { if (dn == 0 && yy >= DevMap::H) continue; if (dn == 1 && xx >= DevMap::W) continue;
      const int k = wallAt(d, floorSel, dn, xx, yy); if (k == WK_NONE) continue;
      const ImVec2 p0(ox + xx * cs, oy + yy * cs), p1 = dn == 0 ? ImVec2(p0.x, p0.y + cs) : ImVec2(p0.x + cs, p0.y);
      const ImVec2 r0 = dn == 0 ? ImVec2(p0.x - th / 2, p0.y - th / 2) : ImVec2(p0.x - th / 2, p0.y - th / 2), r1 = dn == 0 ? ImVec2(p1.x + th / 2, p1.y + th / 2) : ImVec2(p1.x + th / 2, p1.y + th / 2);
      if (k == WK_DOOR || k == WK_DOUBLE) { const uint32_t v = CELL_COL[k == WK_DOOR ? C_DOOR : C_DOUBLEDOOR]; const float g = std::max(0.f, 4 - th) / 2; dl->AddRectFilled({r0.x - g, r0.y - g}, {r1.x + g, r1.y + g}, IM_COL32(v >> 16 & 255, v >> 8 & 255, v & 255, 255));
        continue; }
      if (k == WK_GLASS) {   // the shop's way in (3 m in the middle of its front) shows as a gap
        const int sx = dn == 0 ? (d.cell[floorSel][yy][xx] == C_SHOP ? xx : xx - 1) : xx, sy = dn == 1 ? (yy < DevMap::H && d.cell[floorSel][yy][xx] == C_SHOP ? yy : yy - 1) : yy;
        int lo = dn == 0 ? sy : sx, hi = lo; if (dn == 0) { while (lo > 0 && d.sameUnit(floorSel, sx, sy, sx, lo - 1)) lo--; while (hi + 1 < DevMap::H && d.sameUnit(floorSel, sx, sy, sx, hi + 1)) hi++; }
        else { while (lo > 0 && d.sameUnit(floorSel, sx, sy, lo - 1, sy)) lo--; while (hi + 1 < DevMap::W && d.sameUnit(floorSel, sx, sy, hi + 1, sy)) hi++; }
        if (std::fabs((dn == 0 ? yy : xx) - (lo + hi) / 2.f) <= 1.6f) continue; }
      const ImU32 col = k == WK_GLASS ? IM_COL32(140, 210, 255, 255) : k == WK_OUTER ? IM_COL32(250, 250, 252, 255) : IM_COL32(215, 215, 222, 255);
      dl->AddRectFilled(r0, r1, col); } }
  // drag from corner to corner: the squares between fill (left) or empty (right) · the wall tool draws a straight wall from point to point
  { const float fx = (M.x - ox) / cs, fy = (M.y - oy) / cs; const glm::ivec2 hc(std::clamp((int)std::floor(fx), 0, DevMap::W - 1), std::clamp((int)std::floor(fy), 0, DevMap::H - 1)), hv(std::clamp((int)std::lround(fx), 0, DevMap::W), std::clamp((int)std::lround(fy), 0, DevMap::H));
    const bool rectTool = rectMode && !mk && !etool, lineTool = etool == E_WALL;
    if (!dragging && inGrid && (rectTool || lineTool)) for (int bt = 0; bt < 2; bt++) if (ImGui::IsMouseClicked(bt)) { pushUndo(); dragging = true; dragBtn = bt; dragA = lineTool ? hv : hc; }
    if (dragging && !(rectTool || lineTool)) dragging = false;
    if (dragging) { const bool done = !ImGui::IsMouseDown(dragBtn);
      if (rectTool) { const int x0 = std::min(dragA.x, hc.x), x1 = std::max(dragA.x, hc.x), y0 = std::min(dragA.y, hc.y), y1 = std::max(dragA.y, hc.y);
        const ImVec2 a(ox + x0 * cs, oy + y0 * cs), b(ox + (x1 + 1) * cs, oy + (y1 + 1) * cs); const uint32_t v = CELL_COL[dragBtn ? 0 : tool];
        dl->AddRectFilled(a, b, dragBtn ? IM_COL32(0, 0, 0, 120) : IM_COL32(v >> 16 & 255, v >> 8 & 255, v & 255, 110)); dl->AddRect(a, b, dragBtn ? IM_COL32(255, 80, 80, 255) : IM_COL32(255, 255, 255, 255), 0, 0, 2);
        txt({M.x + 16 * K, M.y + 14 * K}, 18 * K, IM_COL32(255, 255, 255, 255), std::to_string(x1 - x0 + 1) + "×" + std::to_string(y1 - y0 + 1) + " م", 0);
        if (done) { int sn = dirSel; const int put = dragBtn ? 0 : tool;
          if (put == C_SHOP || put == C_SHOPSTORE) { bool used[4] = {}; auto look = [&](int x, int y) { if (x >= 0 && y >= 0 && x < DevMap::W && y < DevMap::H && d.cell[floorSel][y][x] == put) used[d.dir[floorSel][y][x] & 3] = true; };   // a number its neighbours don't have
            for (int x = x0; x <= x1; x++) { look(x, y0 - 1); look(x, y1 + 1); } for (int y = y0; y <= y1; y++) { look(x0 - 1, y); look(x1 + 1, y); } sn = 0; while (sn < 3 && used[sn]) sn++; }
          for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) { d.cell[floorSel][y][x] = (unsigned char)put; d.dir[floorSel][y][x] = (unsigned char)(put ? sn : 0); }
          dragging = false; } }
      else { const bool horiz = std::abs(hv.x - dragA.x) >= std::abs(hv.y - dragA.y); const int a0 = horiz ? std::min(dragA.x, hv.x) : std::min(dragA.y, hv.y), a1 = horiz ? std::max(dragA.x, hv.x) : std::max(dragA.y, hv.y);
        const float th = std::max(3.f, cs * .2f); const ImVec2 p0 = horiz ? ImVec2(ox + a0 * cs, oy + dragA.y * cs) : ImVec2(ox + dragA.x * cs, oy + a0 * cs), p1 = horiz ? ImVec2(ox + a1 * cs, oy + dragA.y * cs) : ImVec2(ox + dragA.x * cs, oy + a1 * cs);
        dl->AddRectFilled({p0.x - th / 2, p0.y - th / 2}, {p1.x + th / 2, p1.y + th / 2}, dragBtn ? IM_COL32(255, 80, 80, 220) : IM_COL32(255, 255, 255, 220));
        txt({M.x + 16 * K, M.y + 14 * K}, 18 * K, IM_COL32(255, 255, 255, 255), std::to_string(a1 - a0) + " م", 0);
        if (done) { for (int i = a0; i < a1; i++) { if (horiz) { if (dragA.y <= DevMap::H && i < DevMap::W) d.edgeH[floorSel][dragA.y][i] = dragBtn ? 0 : E_WALL; } else if (dragA.x <= DevMap::W && i < DevMap::H) d.edgeV[floorSel][i][dragA.x] = dragBtn ? 0 : E_WALL; }
          dragging = false; } } }
    // what is under the mouse
    if (inGrid) { const int c = d.cell[floorSel][hc.y][hc.x]; std::string info = "(" + std::to_string(hc.x) + ", " + std::to_string(hc.y) + ")";
      if (c) { int x0 = hc.x, x1 = hc.x, y0 = hc.y, y1 = hc.y; std::vector<char> seenC(DevMap::W * DevMap::H, 0); std::vector<glm::ivec2> st{hc}; seenC[hc.y * DevMap::W + hc.x] = 1;
        while (!st.empty()) { auto q = st.back(); st.pop_back(); x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y);
          const int ddx[4] = {1, -1, 0, 0}, ddy[4] = {0, 0, 1, -1}; for (int k = 0; k < 4; k++) { const int nx = q.x + ddx[k], ny = q.y + ddy[k]; if (nx < 0 || ny < 0 || nx >= DevMap::W || ny >= DevMap::H || seenC[ny * DevMap::W + nx] || !d.sameUnit(floorSel, q.x, q.y, nx, ny)) continue; seenC[ny * DevMap::W + nx] = 1; st.push_back({nx, ny}); } }
        std::string nm = d.nameAt(floorSel, hc.x, hc.y); info = std::string(cellName(c)) + (nm.empty() ? "" : " · " + nm) + " · " + std::to_string(x1 - x0 + 1) + "×" + std::to_string(y1 - y0 + 1) + " م  " + info; }
      dl->AddRectFilled({gx1 - 420 * K, gy1 - 30 * K}, {gx1, gy1}, IM_COL32(0, 0, 0, 170)); txt({gx1 - 10 * K, gy1 - 26 * K}, 17 * K, IM_COL32(240, 240, 240, 255), info, 1); } }
  // the line under the mouse, for the door / wall tools: right click takes it away
  if (etool && etool != E_WALL && inGrid) { const float fx = (M.x - ox) / cs, fy = (M.y - oy) / cs; const int rx = (int)std::lround(fx), ry = (int)std::lround(fy);
    const bool vert = std::fabs(fx - rx) < std::fabs(fy - ry); int ex = vert ? rx : (int)std::floor(fx), ey = vert ? (int)std::floor(fy) : ry;
    const int len = etool == E_DOUBLE ? 2 : 1; if (len == 2) { if (vert && fy - ey < .5f) ey--; if (!vert && fx - ex < .5f) ex--; }   // a double door: the two lines nearest the mouse
    const bool ok = vert ? (ex >= 0 && ex <= DevMap::W && ey >= 0 && ey + len <= DevMap::H) : (ey >= 0 && ey <= DevMap::H && ex >= 0 && ex + len <= DevMap::W);
    if (ok) { const float th = std::max(3.f, cs * .2f); const ImVec2 p0(ox + ex * cs, oy + ey * cs), p1 = vert ? ImVec2(p0.x, p0.y + cs * len) : ImVec2(p0.x + cs * len, p0.y);
      dl->AddRect({p0.x - th, p0.y - th}, {p1.x + th, p1.y + th}, IM_COL32(255, 255, 255, 255), 0, 0, 2);
      auto E_ = [&](int i) -> unsigned char& { return vert ? d.edgeV[floorSel][ey + i][ex] : d.edgeH[floorSel][ey][ex + i]; };
      if (click) { pushUndo(); for (int i = 0; i < len; i++) E_(i) = (unsigned char)etool; }
      if (ImGui::IsMouseClicked(1)) { pushUndo(); const unsigned char was = E_(0); E_(0) = 0; if (was == E_DOUBLE) for (int dd : {-1, 1}) { const int nx = vert ? ex : ex + dd, ny = vert ? ey + dd : ey; if (nx < 0 || ny < 0) continue;   // a double door goes as a whole
            unsigned char& o = vert ? (ny < DevMap::H ? d.edgeV[floorSel][ny][nx] : E_(0)) : (nx < DevMap::W ? d.edgeH[floorSel][ny][nx] : E_(0)); if (o == E_DOUBLE) { o = 0; break; } } } } }
  // the places' names on the grid (where they fit)
  for (auto& [p, n] : d.names) if (p.x == floorSel) { const float fs = std::clamp(cs * 1.1f, 9 * K, 18 * K); txt({ox + (p.y + .5f) * cs, oy + (p.z + .5f) * cs - fs * .6f}, fs, IM_COL32(255, 255, 255, 235), n, .5f); }
  dl->PopClipRect();
  txt({gx0, S.y - 24 * K}, 14 * K, IM_COL32(170, 170, 170, 255), "يسار: ارسم · يمين: امسح · العجلة: تكبير · الزر الأوسط أو الأسهم: تحريك · كل مربع متر واحد · الجدار والباب 20 سم على خط المربع · الدرج الكهربائي يطلع للدور اللي فوقه باتجاه السهم", 0);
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
