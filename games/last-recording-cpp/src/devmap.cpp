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
  for (auto& [p, n] : names) if (p.x == f && cell[f][p.z][p.y] == cell[f][y][x]) {
      // same connected place?
      std::vector<char> seen(W * H, 0); std::vector<glm::ivec2> st{{x, y}}; seen[y * W + x] = 1; const int t = cell[f][y][x];
      while (!st.empty()) { auto q = st.back(); st.pop_back(); if (q.x == p.y && q.y == p.z) return n;
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1}; for (int k = 0; k < 4; k++) { const int nx = q.x + dx[k], ny = q.y + dy[k]; if (nx < 0 || ny < 0 || nx >= W || ny >= H || seen[ny * W + nx] || cell[f][ny][nx] != t) continue; seen[ny * W + nx] = 1; st.push_back({nx, ny}); } } }
  return ""; }
bool DevMap::empty() const { for (int f = 0; f < F; f++) for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) if (cell[f][y][x]) return false; return true; }
bool DevMap::save(const std::string& file) const {
  std::ofstream o(file, std::ios::binary); if (!o) return false; o << "TLR-DEVMAP 1\n";
  for (int f = 0; f < F; f++) for (int y = 0; y < H; y++) { o << "r " << f << " " << y << " "; for (int x = 0; x < W; x++) { o << (char)('a' + cell[f][y][x]) << (char)('a' + mark[f][y][x]) << (char)('a' + dir[f][y][x]); } o << "\n"; }
  for (auto& [p, n] : names) { std::string v = n; for (char& c : v) if (c == '\n') c = ' '; o << "n " << p.x << " " << p.y << " " << p.z << " " << v << "\n"; }
  return (bool)o; }
bool DevMap::load(const std::string& file) {
  std::ifstream in(file, std::ios::binary); std::string l; if (!std::getline(in, l) || l.rfind("TLR-DEVMAP", 0) != 0) return false;
  std::memset(cell, 0, sizeof cell); std::memset(mark, 0, sizeof mark); std::memset(dir, 0, sizeof dir); names.clear();
  while (std::getline(in, l)) { std::istringstream ls(l); std::string k; ls >> k;
    if (k == "r") { int f, y; std::string row; ls >> f >> y >> row; if (f < 0 || f >= F || y < 0 || y >= H) continue; for (int x = 0; x < W && x * 3 + 2 < (int)row.size(); x++) { cell[f][y][x] = (unsigned char)std::clamp(row[x * 3] - 'a', 0, C_COUNT - 1); mark[f][y][x] = (unsigned char)std::clamp(row[x * 3 + 1] - 'a', 0, 4); dir[f][y][x] = (unsigned char)std::clamp(row[x * 3 + 2] - 'a', 0, 3); } }
    else if (k == "n") { int f, x, y; ls >> f >> x >> y; std::string n; std::getline(ls, n); if (!n.empty() && n[0] == ' ') n.erase(0, 1); if (!n.empty()) names.push_back({{f, x, y}, n}); } }
  return true; }
void DevMap::sample() {
  std::memset(cell, 0, sizeof cell); std::memset(mark, 0, sizeof mark); std::memset(dir, 0, sizeof dir); names.clear();
  auto rect = [&](int f, int x0, int y0, int x1, int y1, int c) { for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) cell[f][y][x] = (unsigned char)c; };
  rect(0, 10, 16, 49, 23, C_CORRIDOR); rect(0, 22, 10, 37, 15, C_LOBBY); rect(0, 10, 10, 15, 15, C_SHOP); rect(0, 16, 10, 21, 15, C_SHOP); rect(0, 38, 10, 43, 15, C_SHOP); rect(0, 44, 10, 49, 15, C_GUARD);
  rect(0, 10, 24, 17, 31, C_GARAGE); rect(0, 18, 24, 25, 31, C_WAREHOUSE); rect(0, 26, 24, 33, 29, C_HOUSE); rect(0, 34, 24, 41, 29, C_APARTMENT); rect(0, 42, 24, 49, 29, C_ROOM);
  cell[0][15][12] = C_DOOR; cell[0][15][18] = C_DOOR; cell[0][15][40] = C_DOOR; cell[0][15][46] = C_DOOR; cell[0][24][13] = C_DOOR; cell[0][24][21] = C_DOOR; cell[0][24][29] = C_DOOR; cell[0][24][37] = C_DOOR; cell[0][24][45] = C_DOOR;
  rect(0, 50, 18, 52, 21, C_EXIT); rect(0, 26, 18, 31, 19, C_ESCALATOR); for (int y = 18; y <= 19; y++) for (int x = 26; x <= 31; x++) dir[0][y][x] = 0;
  rect(1, 10, 16, 49, 23, C_CORRIDOR); rect(1, 10, 10, 21, 15, C_SHOP); rect(1, 38, 10, 49, 15, C_SHOP); cell[1][15][15] = C_DOOR; cell[1][15][44] = C_DOOR;
  for (int y = 18; y <= 19; y++) for (int x = 26; x <= 31; x++) cell[1][y][x] = C_EMPTY;   // the hole the escalator comes up through
  rect(0, 50, 16, 51, 17, C_LIFT); rect(1, 50, 16, 51, 17, C_LIFT);   // a lift at the corridor's end, ground to first
  names.push_back({{0, 12, 12}, "متجر محمد"}); names.push_back({{0, 18, 12}, "محل قهوة"}); names.push_back({{0, 40, 12}, "صيدلية"}); names.push_back({{1, 12, 12}, "مطعم"});
  mark[0][20][12] = K_START; mark[0][12][30] = K_TAPE; mark[0][27][14] = K_TAPE; mark[1][12][45] = K_TAPE; mark[0][20][40] = K_ENEMY; mark[1][20][20] = K_ENEMY; mark[0][27][22] = K_ITEM; }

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
        const int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1}; for (int k = 0; k < 4; k++) { const int nx = q.x + dx[k], ny = q.y + dy[k]; if (C(f, nx, ny) != t || reg[(f * H + ny) * W + nx] >= 0) continue; reg[(f * H + ny) * W + nx] = id; st.push_back({nx, ny}); } }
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
        if (!outer && (passType(a) || passType(b)) && !(a == C_LIFT || b == C_LIFT)) continue;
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
          const bool alongZ = C(p.f, x - 1, y) && C(p.f, x + 1, y);   // walls left and right → the way through runs along x → the leaf spans z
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
  static int tool = C_CORRIDOR, mk = K_NONE, floorSel = 0, dirSel = 0; static bool naming = false; static glm::ivec3 nameCell; static char nameBuf[96] = ""; static std::string msg; static float msgT = 0; static float zoom = 1;
  (void)dt; ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetForegroundDrawList(); const ImVec2 S = io.DisplaySize; const float K = std::max(.6f, S.y / 900.f); const ImVec2 M = ImGui::GetMousePos();
  ImFont* fb = pge::gameFont("body") ? pge::gameFont("body") : io.Fonts->Fonts[0];
  auto txt = [&](ImVec2 p, float sz, ImU32 c, const std::string& s, float align = 0) { const std::string v = pge::visualText(s); const ImVec2 ts = fb->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); p.x -= ts.x * align; dl->AddText(fb, sz, p, c, v.c_str()); return ts; };
  dl->AddRectFilled({0, 0}, S, IM_COL32(14, 15, 18, 255));
  const bool click = ImGui::IsMouseClicked(0), held = ImGui::IsMouseDown(0), rheld = ImGui::IsMouseDown(1);
  auto btn = [&](ImVec2 a, ImVec2 b, const std::string& l, bool on, uint32_t sw = 0) { const bool hv = M.x >= a.x && M.x < b.x && M.y >= a.y && M.y < b.y && !naming;
    dl->AddRectFilled(a, b, on ? IM_COL32(200, 40, 50, 230) : hv ? IM_COL32(60, 64, 72, 255) : IM_COL32(36, 38, 44, 255), 4 * K);
    if (sw) dl->AddRectFilled({b.x - 22 * K, a.y + 7 * K}, {b.x - 8 * K, b.y - 7 * K}, IM_COL32(sw >> 16 & 255, sw >> 8 & 255, sw & 255, 255), 2 * K);
    txt({b.x - (sw ? 30 : 10) * K, (a.y + b.y) / 2 - 11 * K}, 18 * K, IM_COL32(235, 235, 235, 255), l, 1); return hv && click; };
  // the palette on the right
  const float pw = 230 * K, px1 = S.x - 14 * K, px0 = px1 - pw; float y = 14 * K;
  txt({px1, y}, 24 * K, IM_COL32(255, 255, 255, 255), "وضع المبرمج · رسم الخريطة", 1); y += 40 * K;
  for (int c = 1; c < C_COUNT; c++) { if (btn({px0, y}, {px1, y + 30 * K}, cellName(c), tool == c && !mk, CELL_COL[c])) { tool = c; mk = K_NONE; } y += 34 * K; }
  if (btn({px0, y}, {px1, y + 30 * K}, "ممحاة", tool == 0 && !mk)) { tool = 0; mk = K_NONE; } y += 40 * K;
  static const char* MK[5] = {"", "البداية", "شريط", "ظل (عدو)", "غرض"}; for (int k = 1; k < 5; k++) { if (btn({px0, y}, {px1, y + 30 * K}, MK[k], mk == k)) mk = k; y += 34 * K; }
  if (btn({px0, y}, {px1, y + 30 * K}, "تسمية مكان", mk == 5)) mk = 5; y += 40 * K;
  { static const char* DN[4] = {"↑ يمين", "↑ يسار", "↑ تحت", "↑ فوق"}; if (btn({px0, y}, {px1, y + 30 * K}, std::string("اتجاه الطلوع: ") + DN[dirSel], false)) dirSel = (dirSel + 1) % 4; y += 40 * K; }
  // floors, file
  float bx = 14 * K; static const char* FN[5] = {"الأرضي", "الأول", "الثاني", "الثالث", "الرابع"};
  for (int f = 4; f >= 0; f--) { if (btn({bx, 14 * K}, {bx + 96 * K, 48 * K}, FN[f], floorSel == f)) floorSel = f; bx += 102 * K; }
  int result = 0; bx += 20 * K;
  if (btn({bx, 14 * K}, {bx + 96 * K, 48 * K}, "حفظ", false)) { msg = d.save(file) ? "انحفظت الخريطة" : "ما قدرت أحفظ"; msgT = 2.5f; } bx += 102 * K;
  if (btn({bx, 14 * K}, {bx + 96 * K, 48 * K}, "العب", false)) { d.save(file); result = 1; } bx += 102 * K;
  if (btn({bx, 14 * K}, {bx + 110 * K, 48 * K}, "مسح الدور", false)) { std::memset(d.cell[floorSel], 0, sizeof d.cell[floorSel]); std::memset(d.mark[floorSel], 0, sizeof d.mark[floorSel]); } bx += 116 * K;
  if (btn({bx, 14 * K}, {bx + 96 * K, 48 * K}, "مثال", false)) d.sample(); bx += 102 * K;
  if (btn({bx, 14 * K}, {bx + 96 * K, 48 * K}, "رجوع", false) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !naming)) { d.save(file); result = 2; }
  // the grid (2 m squares), the floor below faint
  if (io.MouseWheel != 0 && M.x < px0) zoom = std::clamp(zoom * (io.MouseWheel > 0 ? 1.12f : .89f), .5f, 2.5f);
  const float gx0 = 14 * K, gy0 = 64 * K, aw = px0 - 28 * K, ah = S.y - gy0 - 40 * K; const float cs = std::min(aw / DevMap::W, ah / DevMap::H) * zoom;
  for (int yy = 0; yy < DevMap::H; yy++) for (int xx = 0; xx < DevMap::W; xx++) { const ImVec2 a(gx0 + xx * cs, gy0 + yy * cs), b(a.x + cs - 1, a.y + cs - 1); if (b.x > px0 - 8 || b.y > S.y - 30 * K) continue;
    const int c = d.cell[floorSel][yy][xx]; ImU32 col = IM_COL32(26, 28, 33, 255);
    if (!c && floorSel > 0 && d.cell[floorSel - 1][yy][xx]) col = IM_COL32(38, 40, 46, 255);
    if (c) { const uint32_t v = CELL_COL[c]; col = IM_COL32(v >> 16 & 255, v >> 8 & 255, v & 255, 255); }
    dl->AddRectFilled(a, b, col);
    if (c == C_ESCALATOR || c == C_STAIRS) { const int dd = d.dir[floorSel][yy][xx]; const ImVec2 m((a.x + b.x) / 2, (a.y + b.y) / 2); const float r = cs * .3f; ImVec2 t = m; if (dd == 0) t.x += r; else if (dd == 1) t.x -= r; else if (dd == 2) t.y += r; else t.y -= r;
      dl->AddLine({2 * m.x - t.x, 2 * m.y - t.y}, t, IM_COL32(20, 20, 20, 255), 2); dl->AddCircleFilled(t, cs * .1f, IM_COL32(20, 20, 20, 255)); }
    const int k = d.mark[floorSel][yy][xx]; if (k) { static const ImU32 KC[5] = {0, IM_COL32(60, 255, 120, 255), IM_COL32(255, 60, 60, 255), IM_COL32(10, 10, 10, 255), IM_COL32(255, 220, 60, 255)}; dl->AddCircleFilled({(a.x + b.x) / 2, (a.y + b.y) / 2}, cs * .3f, KC[k]); dl->AddCircle({(a.x + b.x) / 2, (a.y + b.y) / 2}, cs * .3f, IM_COL32(255, 255, 255, 200), 0, 1.5f); }
    const bool hv = M.x >= a.x && M.x <= b.x + 1 && M.y >= a.y && M.y <= b.y + 1 && !naming;
    if (hv) { dl->AddRect(a, b, IM_COL32(255, 255, 255, 255), 0, 0, 2);
      if (held) { if (mk == 5) { if (click && c) { naming = true; nameCell = {floorSel, xx, yy}; std::snprintf(nameBuf, sizeof nameBuf, "%s", d.nameAt(floorSel, xx, yy).c_str()); } }
        else if (mk) d.mark[floorSel][yy][xx] = (unsigned char)mk; else { d.cell[floorSel][yy][xx] = (unsigned char)tool; d.dir[floorSel][yy][xx] = (unsigned char)dirSel; } }
      if (rheld) { if (mk && mk != 5) d.mark[floorSel][yy][xx] = 0; else d.cell[floorSel][yy][xx] = 0; } } }
  // the places' names on the grid
  for (auto& [p, n] : d.names) if (p.x == floorSel) txt({gx0 + p.y * cs, gy0 + p.z * cs - 2}, 14 * K, IM_COL32(255, 255, 255, 230), n);
  txt({gx0, S.y - 30 * K}, 15 * K, IM_COL32(170, 170, 170, 255), "يسار: ارسم · يمين: امسح · العجلة: تكبير · كل مربع 2 م · الدرج الكهربائي يطلعك للدور اللي فوقه باتجاه السهم", 0);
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
