// BLOCK I (C++): creative and survival play, ported from the original (game.js: invAdd, HARD/breakTime, mineTick, dmgFor,
// dmgChunk, dmgMesh, debrisSpawn/debrisTick, dropsOf, spawnDrop/dropTick, doPlace0/placeSpot). See play.h.
#include "play.h"
#include "devinv.h"
#include "models.h"

#include <algorithm>
#include <cmath>

#include <SDL.h>
#include <glm/gtc/matrix_transform.hpp>

#include "craft_data.h"
#include "mat_names.h"
#include "mats_data.h"
#include "renderer.h"
#include "world.h"

namespace blocki {

static constexpr int DG = 20;          // pieces across a block when it is being broken
static constexpr double DMG_HOLD = 8;  // a half-broken block heals after this many seconds

// ---------------------------------------------------------------- the bag and the hand row (the original's invRoom / invAdd / invTake)
int g_stackMax = 64;   // the shop's «حجم الستاك» (64 … 10,000)
int Inventory::stackOf(int m) { if (m <= 0 || m >= NMATS) return 64; const int k = MATS[m].k; return (k == 11 || k == 12 || k == 13) ? 1 : g_stackMax; }
void Inventory::sizeOf(int m, int& w, int& h) {   // squares in the bag: doors and the bed lie across two, armour takes four (sizeOf)
  w = h = 1; if (m <= 0 || m >= NMATS) return; const std::string n = MAT_NAME[m];
  if (n.rfind("باب", 0) == 0 || n.find("باب ") != std::string::npos || (m >= 51 && m <= 54) || n == "سرير") { w = 2; return; }
  for (auto& a : craft::ARMOR) if (a.m == m) { w = h = 2; return; }
}
int Inventory::hotCount(int m) const { int t = 0; for (int i = 0; i < HOTN; i++) if (hot[i] == m) t += hn[i]; return t; }
int Inventory::count(int m) const { return bagCount(m) + hotCount(m); }
int Inventory::bagCells() const { int u = 0; for (auto& [m, n] : bag) if (n > 0) { int w, h; sizeOf(m, w, h); u += (n + stackOf(m) - 1) / stackOf(m) * w * h; } return u; }
int Inventory::room(int m) const {
  const int S = stackOf(m); int r = 0, w, h; sizeOf(m, w, h);
  for (int i = 0; i < HOTN; i++) { if (hot[i] == m) r += std::max(0, S - hn[i]); else if (!hot[i]) r += S; }
  const int b = bagCount(m), slack = b > 0 ? (b + S - 1) / S * S - b : 0;
  return r + slack + std::max(0, BAGN - bagCells()) / (w * h) * S;
}
int Inventory::add(Mode mode, int m, int n) {
  if (n <= 0 || m <= 0) return 0;
  if (mode == Mode::Creative) { bag[m] += n; return n; }
  const int got = std::min(n, room(m)); if (got <= 0) return 0;
  const int S = stackOf(m); int left = got;
  // like Minecraft: 1) stacks already in the hand row (the one in hand first), 2) a half stack in the bag, 3) empty squares, 4) the bag
  int order[HOTN], no = 0; if (hot[sel] == m) order[no++] = sel; for (int i = 0; i < HOTN; i++) if (i != sel && hot[i] == m) order[no++] = i;
  for (int k = 0; k < no && left > 0; k++) { const int i = order[k], t = std::min(left, S - hn[i]); if (t > 0) { hn[i] += t; left -= t; } }
  { const int b = bagCount(m), slack = b > 0 ? (b + S - 1) / S * S - b : 0, t = std::min(left, slack); if (t > 0) { bag[m] += t; left -= t; } }
  for (int i = 0; i < HOTN && left > 0; i++) if (!hot[i]) { const int t = std::min(left, S); hot[i] = m; hn[i] = t; left -= t; }
  if (left > 0) bag[m] += left;
  return got;
}
void Inventory::take(int m, int n) {
  const int b = std::min(n, bagCount(m)); bagSub(m, b); n -= b;
  // the rest from the hand row, the squares not in hand first (hotFix)
  for (int pass = 0; pass < 2 && n > 0; pass++) for (int i = 0; i < HOTN && n > 0; i++) { if (hot[i] != m || (pass == 0) == (i == sel)) continue;
    const int t = std::min(n, hn[i]); hn[i] -= t; n -= t; if (!hn[i]) hot[i] = 0; }
}
bool Inventory::takeHand(Mode mode) {
  const int m = hot[sel]; if (!m) return false; if (mode == Mode::Creative) return true;
  if (hn[sel] <= 0) return false; hn[sel]--;
  if (!hn[sel]) { const int t = std::min(bagCount(m), stackOf(m)); if (t > 0) { hn[sel] = t; bagSub(m, t); } else hot[sel] = 0; }
  return true;
}
void Inventory::layout(int cnt[BAGN]) {
  const int S = g_stackMax;   // the original counts the bag's squares in its stack size (stackMax), whatever they hold
  auto fits = [](const int* occ, int x, int y, int w, int h) { if (x + w > BAGW || y + h > BAGH) return false; for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) if (occ[(y + j) * BAGW + x + k]) return false; return true; };
  auto occOf = [&](int* occ) { std::fill(occ, occ + BAGN, 0); for (int i = 0; i < BAGN; i++) { const int m = bl[i]; if (!m) continue; int w, h; sizeOf(m, w, h); const int x = i % BAGW, y = i / BAGW;
      for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) if (x + k < BAGW && y + j < BAGH) occ[(y + j) * BAGW + x + k] = i + 1; } };
  for (int pass = 0; pass < 2; pass++) {
    { int occ[BAGN] = {0}; for (int i = 0; i < BAGN; i++) { const int m = bl[i]; if (!m || bagCount(m) <= 0) { bl[i] = 0; continue; } int w, h; sizeOf(m, w, h); const int x = i % BAGW, y = i / BAGW;
        if (!fits(occ, x, y, w, h)) { bl[i] = 0; continue; } for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) occ[(y + j) * BAGW + x + k] = 1; } }
    bool full = false;
    for (auto& [m, b] : bag) { if (b <= 0) continue; const int need = (b + S - 1) / S; int w, h; sizeOf(m, w, h); std::vector<int> cells; for (int i = 0; i < BAGN; i++) if (bl[i] == m) cells.push_back(i);
      while ((int)cells.size() > need) { bl[cells.back()] = 0; cells.pop_back(); }
      while ((int)cells.size() < need) { int occ[BAGN]; occOf(occ); int at = -1;
        if (wantM == m && wantA >= 0 && fits(occ, wantA % BAGW, wantA / BAGW, w, h)) at = wantA;
        for (int i = 0; i < BAGN && at < 0; i++) if (fits(occ, i % BAGW, i / BAGW, w, h)) at = i;
        if (at < 0) { full = true; break; } bl[at] = m; cells.push_back(at); }
      if (full) break; }
    if (!full || pass == 1) break;
    // no free place left for something new: everything packed again, biggest first (bagCompact)
    std::vector<int> st; for (auto& [m, b] : bag) if (b > 0) for (int k = (b + S - 1) / S; k > 0; k--) st.push_back(m);
    std::stable_sort(st.begin(), st.end(), [](int a, int b) { int aw, ah, bw, bh; sizeOf(a, aw, ah); sizeOf(b, bw, bh); return aw * ah > bw * bh; });
    std::fill(bl, bl + BAGN, 0); int occ[BAGN] = {0};
    for (int m : st) { int w, h; sizeOf(m, w, h); for (int i = 0; i < BAGN; i++) if (fits(occ, i % BAGW, i / BAGW, w, h)) { bl[i] = m; for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) occ[(i / BAGW + j) * BAGW + i % BAGW + k] = 1; break; } }
  }
  wantM = 0; wantA = -1;
  std::fill(cnt, cnt + BAGN, 0);
  for (auto& [m, b] : bag) { int left = b; for (int i = 0; i < BAGN; i++) if (bl[i] == m) { cnt[i] = std::min(S, left); left -= cnt[i]; } }
}

// ---------------------------------------------------------------- how long a block takes to break
static bool isCon(int m) { return m >= ids::CON0 && m < ids::CON0 + ids::CONN; }
double HARD(int m) {
  if (m <= 0 || m >= NMATS) return 1.2; const MatInfo& M = MATS[m];
  if (M.k == 1 && M.hard < 0) return 0.08; if (M.hard >= 0) return M.hard;
  if (m == 6 || m == 27) return 0.35;
  if (m == 1 || m == 2 || m == 4 || m == 17 || m == 20 || m == ids::WOOL) return 0.7;
  if (m == 5 || m == 7 || m == 26 || m == 12 || m == ids::CRAFT || m == ids::STUMP) return 1.6;
  if (m == 3 || m == 19 || m == 8 || m == ids::FURN || m == ids::OVEN) return 2.6;
  if (isCon(m)) return 2.0; if (m == ids::ORE) return 3.2; if (m == ids::COALORE) return 2.8;
  if (m == ids::CHEST || m == ids::CHESTB || m == ids::CHESTBX) return 1.6; if (m == ids::BED) return 0.6;
  if (m == ids::TORCH || m == ids::CROP0 || m == ids::CROP1 || m == ids::CROP2) return 0.05;
  if (m == ids::DIAORE) return 4.2; if (m == 9) return 3.6; if (m == ids::LIFT) return 2; return 1.2;
}
// the tool in hand: a shovel digs earth, an axe wood, a pick rock, a hoe leaves; the better the tier the faster (toolMul)
static const craft::Tool* toolOf(int held) { for (auto& t : craft::TOOLS) if (t.m == held) return &t; return nullptr; }
static bool isLeafM(int m) { return m == 6 || m == 27 || (m > 0 && m < NMATS && MATS[m].tr); }
double toolMul(int m, int held) {
  const craft::Tool* T = toolOf(held); if (!T) return 1;
  const double x = T->tier >= 3 ? 8 : T->tier == 2 ? 6 : T->tier == 1 ? 3.5 : T->tier == 0.5f ? 9 : T->tier == 0 ? 2.2 : 1.6;
  const int MM = (m > 0 && m < NMATS) ? MATS[m].mine : 0;
  if (MM) { if ((T->t == 4 && MM == 1) || (T->t == 3 && MM == 2) || (T->t == 2 && MM == 3)) return x; }
  if (T->t == 5 && isLeafM(m)) return x;
  const bool dig = m == 1 || m == 2 || m == 4 || m == 17 || m == 20;
  const bool wood = m == 5 || m == 7 || m == 26 || m == ids::CRAFT || m == ids::STUMP || m == 6 || m == 27 || (m > 0 && m < NMATS && MATS[m].k == 1);
  const bool rock = m == 3 || m == 19 || m == 8 || m == 9 || m == 10 || m == ids::FURN || m == ids::OVEN || m == ids::ORE || m == ids::DIAORE || m == ids::IRONORE || m == ids::COALORE || isCon(m);
  if (T->t == 4 && dig) return x; if (T->t == 3 && wood) return x; if (T->t == 2 && rock) return x; if (T->t == 1 && isLeafM(m)) return 2; return 1;
}
double breakTime(const Block& b, int held) { return HARD(b.m) * (0.45 + 0.55 * std::min(5, b.s) / 5.0) / toolMul(b.m, held); }

std::vector<std::pair<int, int>> dropsOf(const Block& b, std::mt19937& rng) {
  std::uniform_real_distribution<double> R(0, 1); std::vector<std::pair<int, int>> out; const int m = b.m, s = b.s;
  const int big = std::max(1, (int)std::lround(s * s / 25.0));
  { int dm = 0, dc = 0; if (invDrop(m, dm, dc)) { out.push_back({dm, dc * big}); return out; } }
  if (m == 1 || m == 17) { out.push_back({2, 1}); if (R(rng) < 0.5) out.push_back({ids::FIBER, big}); }
  else if (m == 6 || m == 27) { if (R(rng) < 0.3) out.push_back({ids::APPLE, 1}); if (R(rng) < 0.25) out.push_back({ids::STICK, 1}); out.push_back({ids::FIBER, (1 + (int)(R(rng) * 3)) * big}); }
  else if (m == 18) { if (R(rng) < 0.35) out.push_back({ids::SEEDS, 1}); out.push_back({ids::FIBER, 1 + (R(rng) < 0.5 ? 1 : 0)}); }
  else if (m == ids::ORE) out.push_back({ids::IRONORE, 1});
  else if (m == ids::DIAORE) out.push_back({ids::DIAM, 1});
  else if (m == ids::COALORE) out.push_back({ids::COAL, 1});
  else if (m == ids::BEDROCK_M || m == BEDROCK || m == ids::LIFT || m == 353) {}   // the lift: its remote turns back into it
  else if (m == ids::GOLDORE || m == ids::DGOLDORE) out.push_back({ids::GOLDRAW, 1});
  else if (m == ids::CROP0 || m == ids::CROP1) out.push_back({ids::SEEDS, 1});
  else if (m == ids::CROP2) { out.push_back({ids::WHEAT, 1}); out.push_back({ids::SEEDS, 1 + (R(rng) < 0.5 ? 1 : 0)}); }
  else out.push_back({m, 1});
  return out;
}

static double eroHash(uint32_t i) { uint32_t h = i * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return h / 4294967296.0; }

// ---------------------------------------------------------------- textured boxes in the engine's voxel vertex format
static void tilesOf(int m, int& top, int& side, int& bot) {
  if (m > 0 && m < NMATS && (MATS[m].has & 2)) { top = MATS[m].t0; side = MATS[m].t1; bot = MATS[m].t2; } else top = side = bot = 9;
}
static void quad(CpuPart& out, const glm::vec3 p[4], glm::vec3 n, int tile, float lightK) {
  const uint32_t b = (uint32_t)out.v.size(); const bool grass = tile == 0 || tile == 1 || tile == 13 || tile == 14;
  for (int k = 0; k < 4; k++) { VVert v{}; v.x = p[k].x; v.y = p[k].y; v.z = p[k].z;
    const float ax = std::fabs(n.x), ay = std::fabs(n.y); if (ax > 0.5f) { v.u = p[k].z; v.v = p[k].y; } else if (ay > 0.5f) { v.u = p[k].x; v.v = p[k].z; } else { v.u = p[k].x; v.v = p[k].y; }
    if (grass) { v.r = (uint8_t)(56 * lightK); v.g = (uint8_t)(82 * lightK); v.b = (uint8_t)(41 * lightK); } else v.r = v.g = v.b = (uint8_t)(128 * lightK);
    v.ao = 255; v.nx = (int8_t)std::lround(n.x * 127); v.ny = (int8_t)std::lround(n.y * 127); v.nz = (int8_t)std::lround(n.z * 127); v.tile = (uint16_t)tile; v.flags = grass ? 32 : 0;
    out.v.push_back(v); out.mn = glm::min(out.mn, p[k]); out.mx = glm::max(out.mx, p[k]); }
  for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) out.i.push_back(b + i);
}
void addBox(CpuPart& out, glm::vec3 mn, glm::vec3 mx, int m, const glm::mat3* rot, glm::vec3 c, float lightK) {
  int top, side, bot; tilesOf(m, top, side, bot);
  const glm::vec3 P[8] = {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z}, {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}};
  const int F[6][4] = {{1, 5, 6, 2}, {4, 0, 3, 7}, {3, 2, 6, 7}, {4, 5, 1, 0}, {5, 4, 7, 6}, {0, 1, 2, 3}};
  const glm::vec3 N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  for (int f = 0; f < 6; f++) { glm::vec3 q[4]; for (int k = 0; k < 4; k++) q[k] = rot ? c + *rot * (P[F[f][k]] - c) : P[F[f][k]];
    quad(out, q, rot ? *rot * N[f] : N[f], f == 2 ? top : f == 3 ? bot : side, lightK); }
}

// a wedge (the original's shape 1: a ramp falling towards +z, turned by r quarter turns), cell at mn, size metres
void addWedge(CpuPart& out, glm::vec3 mn, float size, int m, int r, const glm::mat3* rot, glm::vec3 c, float lightK) {
  int top, side, bot; tilesOf(m, top, side, bot);
  auto T = [&](float x, float y, float z) { float X = x - .5f, Z = z - .5f; for (int i = 0; i < (r & 3); i++) { const float t = X; X = Z; Z = -t; } const glm::vec3 p = mn + glm::vec3(X + .5f, y, Z + .5f) * size; return rot ? c + *rot * (p - c) : p; };
  const glm::vec3 cen = T(.5f, .33f, .33f);
  auto face = [&](std::initializer_list<glm::vec3> pts, int tile) { glm::vec3 q[4]; int k = 0; for (auto& p : pts) q[k++] = T(p.x, p.y, p.z); if (k == 3) q[3] = q[2];
    glm::vec3 n = glm::cross(q[1] - q[0], q[2] - q[0]); const float l = glm::length(n); if (l < 1e-9f) return; n /= l;
    if (glm::dot(n, q[0] - cen) < 0) { if (k == 3) { std::swap(q[1], q[2]); q[3] = q[2]; } else std::swap(q[1], q[3]); n = -n; }
    quad(out, q, n, tile, lightK); };
  face({{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}, bot); face({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}, side); face({{0, 1, 0}, {1, 1, 0}, {1, 0, 1}, {0, 0, 1}}, top);
  face({{0, 0, 0}, {0, 0, 1}, {0, 1, 0}}, side); face({{1, 0, 0}, {1, 0, 1}, {1, 1, 0}}, side);
}

// ---------------------------------------------------------------- breaking
Damage* Play::dmgFor(const Block& b) {
  for (auto& d : dmg_) if (d.x == b.x && d.y == b.y && d.z == b.z && d.m == b.m && d.s == b.s) return &d;
  Damage d; d.x = b.x; d.y = b.y; d.z = b.z; d.s = b.s; d.sy = b.sy ? b.sy : b.s; d.m = b.m; d.Gy = std::max(1, (int)std::lround(DG * (double)d.sy / b.s));
  d.v.assign((size_t)DG * DG * d.Gy, 1); dmg_.push_back(std::move(d)); W.setHidden(b.x, b.y, b.z, true); return &dmg_.back();
}
void Play::dmgDrop(size_t i) { Damage& d = dmg_[i]; d.gpu.free(); W.setHidden(d.x, d.y, d.z, false); dmg_.erase(dmg_.begin() + i); }
void Play::dmgChunk(Damage& d, float f, glm::dvec3 hp, glm::ivec3 n) {
  std::uniform_real_distribution<double> R(0, 1); const int G = DG, Gy = d.Gy; const double vs = (double)d.s / G, vy = (double)d.sy / Gy; const int total = (int)d.v.size();
  const double target = total * std::min(0.6, 0.08 + f * 0.62); int tries = 0;
  while (d.gone < target && tries < 4) { tries++;
    const double jx = (R(rng_) - .5) * 7, jy = (R(rng_) - .5) * 7, jz = (R(rng_) - .5) * 7;
    const double px = hp.x / vs - n.x * 2 + jx * (n.x ? 0.3 : 1), py = hp.y / vy - n.y * 2 + jy * (n.y ? 0.3 : 1), pz = hp.z / vs - n.z * 2 + jz * (n.z ? 0.3 : 1);
    int best = -1; double bd = 1e9;
    for (int q = 0; q < total; q += 3) { if (!d.v[q]) continue; const int i = q % G, k = (q / G) % G, j = q / (G * G); const double dd = (i + .5 - px) * (i + .5 - px) + (j + .5 - py) * (j + .5 - py) + (k + .5 - pz) * (k + .5 - pz); if (dd < bd) { bd = dd; best = q; } }
    if (best < 0) break; const int ci = best % G, ck = (best / G) % G, cj = best / (G * G); const double r = 2.2 + R(rng_) * 2.6 + f * 2; int cnt = 0;
    for (int j = std::max(0, cj - 6); j <= std::min(Gy - 1, cj + 6); j++) for (int k = std::max(0, ck - 6); k <= std::min(G - 1, ck + 6); k++) for (int i = std::max(0, ci - 6); i <= std::min(G - 1, ci + 6); i++) {
      const int q = (j * G + k) * G + i; if (!d.v[q]) continue; if (std::sqrt((double)(i - ci) * (i - ci) + ((j - cj) * vy / vs) * ((j - cj) * vy / vs) + (double)(k - ck) * (k - ck)) + eroHash(q) * 1.8 < r) { d.v[q] = 0; cnt++; } }
    if (cnt) { d.gone += cnt; const float sz = (float)(std::max(vs, std::cbrt((double)cnt) * vs) * C);
      const glm::dvec3 at((d.x + (ci + .5) * vs) * C, (d.y + (cj + .5) * vy) * C, (d.z + (ck + .5) * vs) * C);
      debrisSpawn(d.m, at, sz * 0.9f, glm::vec3(n)); if (cnt > 40 && R(rng_) < .6) debrisSpawn(d.m, at, sz * 0.5f, glm::vec3(n)); } }
  d.dirty = true;
}
void Play::dmgMesh(Damage& d) {
  d.mesh = CpuPart(); const int G = DG, Gy = d.Gy; const double vs = (double)d.s / G, vy = (double)d.sy / Gy;
  auto solidV = [&](int i, int j, int k) -> bool {
    if (i >= 0 && i < G && j >= 0 && j < Gy && k >= 0 && k < G) return d.v[(j * G + k) * G + i];
    const int x = (int)std::floor(d.x + (i + .5) * vs), y = (int)std::floor(d.y + (j + .5) * vy), z = (int)std::floor(d.z + (k + .5) * vs);
    if (x >= d.x && x < d.x + d.s && z >= d.z && z < d.z + d.s && y >= d.y && y < d.y + d.sy) return false;
    const Block* a = W.blockAt(x, y, z); return a && a->k == 0 && !a->hid; };
  int top, side, bot; tilesOf(d.m, top, side, bot);
  const int D[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  for (int j = 0; j < Gy; j++) for (int k = 0; k < G; k++) for (int i = 0; i < G; i++) { if (!d.v[(j * G + k) * G + i]) continue;
    const glm::vec3 a(relA(glm::dvec3((d.x + i * vs) * C, (d.y + j * vy) * C, (d.z + k * vs) * C))), b(relA(glm::dvec3((d.x + (i + 1) * vs) * C, (d.y + (j + 1) * vy) * C, (d.z + (k + 1) * vs) * C)));
    for (int f = 0; f < 6; f++) { if (solidV(i + D[f][0], j + D[f][1], k + D[f][2])) continue; glm::vec3 q[4];
      switch (f) { case 0: q[0] = {b.x, a.y, a.z}; q[1] = {b.x, a.y, b.z}; q[2] = {b.x, b.y, b.z}; q[3] = {b.x, b.y, a.z}; break;
        case 1: q[0] = {a.x, a.y, b.z}; q[1] = {a.x, a.y, a.z}; q[2] = {a.x, b.y, a.z}; q[3] = {a.x, b.y, b.z}; break;
        case 2: q[0] = {a.x, b.y, a.z}; q[1] = {b.x, b.y, a.z}; q[2] = {b.x, b.y, b.z}; q[3] = {a.x, b.y, b.z}; break;
        case 3: q[0] = {a.x, a.y, b.z}; q[1] = {b.x, a.y, b.z}; q[2] = {b.x, a.y, a.z}; q[3] = {a.x, a.y, a.z}; break;
        case 4: q[0] = {b.x, a.y, b.z}; q[1] = {a.x, a.y, b.z}; q[2] = {a.x, b.y, b.z}; q[3] = {b.x, b.y, b.z}; break;
        default: q[0] = {a.x, a.y, a.z}; q[1] = {b.x, a.y, a.z}; q[2] = {b.x, b.y, a.z}; q[3] = {a.x, b.y, a.z}; }
      // the inside of a block (where pieces came off) is a little darker, like the original's broken faces
      const bool outer = (f == 0 && i == G - 1) || (f == 1 && i == 0) || (f == 2 && j == Gy - 1) || (f == 3 && j == 0) || (f == 4 && k == G - 1) || (f == 5 && k == 0);
      quad(d.mesh, q, glm::vec3(D[f][0], D[f][1], D[f][2]), f == 2 ? top : f == 3 ? bot : side, outer ? 1.f : 0.82f); } }
  uploadPart(d.gpu, d.mesh, true, g_anchor); d.dirty = false;
}
void Play::debrisSpawn(int m, glm::dvec3 p, float size, glm::vec3 n) {
  std::uniform_real_distribution<float> R(0, 1); if (debris_.size() > 70) debris_.erase(debris_.begin());
  Debris o; o.m = m; o.p = p; o.size = glm::vec3(size * (0.75f + R(rng_) * .5f), size * (0.55f + R(rng_) * .5f), size * (0.7f + R(rng_) * .5f));
  o.rot = glm::vec3(R(rng_) * 6, R(rng_) * 6, R(rng_) * 6); o.v = glm::vec3(n.x * 1.6f + (R(rng_) - .5f) * 1.4f, 0.8f + R(rng_) * 1.6f + n.y * 1.2f, n.z * 1.6f + (R(rng_) - .5f) * 1.4f);
  o.w = glm::vec3((R(rng_) - .5f) * 9, (R(rng_) - .5f) * 9, (R(rng_) - .5f) * 9); o.t = 0; o.life = 3 + R(rng_) * 1.5f; o.rest = false; debris_.push_back(o);
}
Drop* Play::spawnDrop(int m, int n, glm::dvec3 p) {
  if (m <= 0 || n <= 0) return nullptr; for (auto& d : drops_) if (d.m == m && glm::length(d.p - p) < 0.6 && d.n < 64) { d.n += n; return &d; }
  if (drops_.size() > 300) drops_.erase(drops_.begin()); std::uniform_real_distribution<float> R(0, 1); const float a = R(rng_) * 6.28f;
  drops_.push_back({m, n, p, glm::vec3(std::cos(a) * 1.2f, 2.5f + R(rng_), std::sin(a) * 1.2f), 0, R(rng_) * 6}); return &drops_.back();
}
// the other half of a 2 m piece (crafting table + its EXTB, big chest + CHESTBX)
static const int TBL_D2[4][2] = {{5, 0}, {0, -5}, {-5, 0}, {0, 5}};
const Block* Play::mainOf(const Block* b) const {
  if (!b || (b->m != ids::EXTB && b->m != ids::CHESTBX && b->m != 712)) return b; const int want = b->m == ids::EXTB ? ids::CRAFT : b->m == 712 ? ids::BED : ids::CHESTB;
  for (int r = 0; r < 4; r++) { const Block* q = W.blockAt(b->x - TBL_D2[r][0], b->y, b->z - TBL_D2[r][1]); if (q && q->m == want && (q->r & 3) == r) return q; }
  return b;
}
void Play::breakNow(const Aim& a0, bool drops) {
  Aim a = a0;
  { const Block* b0 = W.blockAt(a.x, a.y, a.z); const Block* mb = mainOf(b0); if (sfx && (mb || b0)) sfx(0, (mb ? mb : b0)->m, glm::dvec3(a.p * C));
    if (mb && mb != b0) { a.x = mb->x; a.y = mb->y; a.z = mb->z; }
    if (mb && (mb->m == ids::CRAFT || mb->m == ids::CHESTB || mb->m == ids::BED)) { const int r = mb->r & 3; const Block* ex = W.blockAt(mb->x + TBL_D2[r][0], mb->y, mb->z + TBL_D2[r][1]);
      if (ex && (ex->m == ids::EXTB || ex->m == ids::CHESTBX || ex->m == 712)) W.breakAt(ex->x, ex->y, ex->z); } }
  const Block* b = W.blockAt(a.x, a.y, a.z); Block copy{}; bool coarse = false;
  if (b) copy = *b; else { const int cm = W.cGet(a.x, a.y, a.z); if (cm <= 0) return; coarse = true; copy = Block{a.x - ((a.x % 5) + 5) % 5, a.y, a.z - ((a.z % 5) + 5) % 5, 5, 5, cm, 0, 0, false}; }
  if (copy.m == BEDROCK || copy.m == ids::BEDROCK_M) { say("البيدروك ما ينكسر"); return; }
  for (size_t i = 0; i < dmg_.size(); i++) if (dmg_[i].x == copy.x && dmg_[i].y == copy.y && dmg_[i].z == copy.z) { dmgDrop(i); break; }
  if (!W.breakAt(a.x, a.y, a.z)) return;
  const glm::dvec3 c((copy.x + copy.s / 2.0) * C, (copy.y + (copy.sy ? copy.sy : copy.s) / 2.0) * C, (copy.z + copy.s / 2.0) * C);
  // the block bursts into a few pieces (the original's debrisBurst, solid blocks)
  std::uniform_real_distribution<float> R(0, 1); const float s = copy.s * (float)C; const int n = std::min(9, 3 + (int)std::lround(copy.s * 1.4));
  if (copy.k == 0) for (int i = 0; i < n; i++) debrisSpawn(copy.m, c + glm::dvec3((R(rng_) - .5f) * s * .6f, (R(rng_) - .5f) * s * .6f, (R(rng_) - .5f) * s * .6f), s * (0.22f + R(rng_) * 0.18f), glm::vec3((R(rng_) - .5f) * 1.2f, 0.4f, (R(rng_) - .5f) * 1.2f));
  if (drops && mode == Mode::Survival) for (auto& [m, k] : dropsOf(copy, rng_)) spawnDrop(m, k, c);
  if (copy.m == ids::CHEST || copy.m == ids::CHESTB || copy.m == 353) {   // a chest (or a grave) gives back what was in it
    const std::string key = std::to_string(copy.x) + "," + std::to_string(copy.y) + "," + std::to_string(copy.z); auto it = chests.find(key);
    if (it != chests.end()) { if (mode == Mode::Survival) for (auto& s2 : it->second) if (s2) spawnDrop(s2.m, s2.n, c); chests.erase(it); } }
  (void)coarse;
}
void Play::pressBreak(const Aim& a) {
  if (!a.ok) return; swing = 0.25f;
  if (guard && guard(a.x, a.z)) { say(guardMsg); return; }
  if (const Block* b = W.blockAt(a.x, a.y, a.z)) if (b->m == ids::STUMP) { const Block* up = W.blockAt(b->x, b->y + (b->sy ? b->sy : b->s), b->z); if (up && up->m > 0 && up->m < NMATS && up->m != ids::STUMP && std::string(MAT_NAME[up->m]).find("جذع") != std::string::npos) { say("ما تقدر تكسر أصل الجذع والجذع فوقه، اقطع الجذع أول"); return; } }   // the stump holds the trunk (the original's rule)
  if (mode == Mode::Creative) { breakNow(a, false); return; }
  mining = true;
}
void Play::releaseBreak() { mining = false; mineKey_ = -1; }

// ---------------------------------------------------------------- placing (doPlace0 / placeSpot, the default "center" snap)
// where a piece of s cells goes on the face you point at (the original's placeSpot, with its build settings)
void Play::placeSpot(const Aim& a, int s, int o[3]) const {
  const Block* hb = W.blockAt(a.x, a.y, a.z); const Block H = hb ? *hb : Block{a.x - ((a.x % 5) + 5) % 5, a.y, a.z - ((a.z % 5) + 5) % 5, 5, 5, 3, 0, 0, false};
  const int n[3] = {a.nx, a.ny, a.nz}, ad[3] = {a.x + a.nx, a.y + a.ny, a.z + a.nz}, ho[3] = {H.x, H.y, H.z}; const double hp[3] = {a.p.x, a.p.y, a.p.z};
  for (int k = 0; k < 3; k++) { const int ext = k == 1 ? (H.sy ? H.sy : H.s) : H.s;
    if (n[k]) o[k] = n[k] > 0 ? ((k == 1 && H.k == 1) ? ho[1] : ad[k]) : ad[k] - (s - 1);   // on grass / flowers: in their place
    else if (align == 'm' || align == 'e') {   // centred on the block you point at, or on the line between it and the next (the side you point nearer to)
      if (align == 'm') o[k] = ho[k] + (int)std::lround((ext - s) / 2.0); else { const int B = (hp[k] - ho[k]) < ext / 2.0 ? ho[k] : ho[k] + ext; o[k] = B - (int)std::lround(s / 2.0); } }
    else if (snap == 'g') o[k] = (int)std::floor(hp[k] / s) * s;
    else if (snap != 'f') { if (hb && hb->p && ext >= s && ext % s == 0) { const double pp = std::min(std::max(hp[k], (double)ho[k]), ho[k] + ext - 1e-3); o[k] = ho[k] + (int)std::floor((pp - ho[k]) / s) * s; } else o[k] = (int)std::lround(hp[k] - s / 2.0); }
    else { const double pp = std::min(std::max(hp[k], (double)ho[k]), ho[k] + ext - 1e-3); o[k] = ho[k] + (int)std::floor((pp - ho[k]) / s) * s; } }
}
bool Play::ghostOf(const Aim& a, int& x, int& y, int& z, int& s, int& sy, int& fx, int& fz, int& r) const {
  if (sizeI >= 5 && inv.hot[inv.sel] > 0 && inv.hot[inv.sel] < NMATS && MATS[inv.hot[inv.sel]].k == 0) return false;   // the small pieces: Life places them (no 20 cm ghost)
  if (!a.ok) return false; const int m = inv.hot[inv.sel]; if (!m || m >= NMATS) return false; if (mode == Mode::Survival && inv.hn[inv.sel] <= 0) return false;
  const bool model = hasModel(m); if (!model && (MATS[m].k == 11 || MATS[m].k == 12 || MATS[m].k == 13 || !(MATS[m].has & 2))) return false;
  int msy = 5; const int ms = model ? modelSize(m, &msy) : 5; s = model ? ms : curSize(); sy = model ? ((m == ids::CHEST || m == ids::CHESTB) ? 4 : (m >= 51 && m <= 54) ? 10 : msy) : s;
  int o[3]; placeSpot(a, s, o); r = ((int)std::lround(meYaw / 1.5707963267948966) % 4 + 4) % 4; footprint(m, s, r, fx, fz);
  if (fx != s || fz != s) { const int ax = o[0], az = o[2], cx0 = (int)std::floor(ax / (double)CS) * CS, cz0 = (int)std::floor(az / (double)CS) * CS;
    const int nx0 = a.nx > 0 ? ax : a.nx < 0 ? ax - (fx - s) : ax - (fx - s) / 2, nz0 = a.nz > 0 ? az : a.nz < 0 ? az - (fz - s) : az - (fz - s) / 2;
    o[0] = std::clamp(nx0, cx0, cx0 + CS - fx); o[2] = std::clamp(nz0, cz0, cz0 + CS - fz); }
  x = o[0]; y = o[1]; z = o[2]; return true;
}
bool Play::place(const Aim& a, const std::function<bool(int, int, int, int)>& blocked) {
  if (!a.ok) return false; swing = 0.25f; const int m = inv.hot[inv.sel];
  if (guard && guard(a.x + a.nx, a.z + a.nz)) { say(guardMsg); return false; }
  if (!m) { say("الخانة فارغة، اختر مادة من الحقيبة (E)"); return false; }
  if (mode == Mode::Survival && inv.hn[inv.sel] <= 0) return false;
  const bool model = hasModel(m);
  if (!model && (MATS[m].k == 11 || MATS[m].k == 12 || MATS[m].k == 13 || !(MATS[m].has & 2))) return false;   // tools, guns, things that aren't blocks
  int msy = 5; const int ms = model ? modelSize(m, &msy) : 5; const int s = model ? ms : curSize(); const Block* hb = W.blockAt(a.x, a.y, a.z); Block H = hb ? *hb : Block{a.x - ((a.x % 5) + 5) % 5, a.y, a.z - ((a.z % 5) + 5) % 5, 5, 5, 3, 0, 0, false};
  const int n[3] = {a.nx, a.ny, a.nz}, ad[3] = {a.x + a.nx, a.y + a.ny, a.z + a.nz}; int o[3]; placeSpot(a, s, o); (void)H;
  if (o[1] < HC && o[1] + s > HC) o[1] = ad[1] >= HC ? HC : HC - s; if (o[1] < 0 && o[1] + s > 0) o[1] = ad[1] < 0 ? -s : 0;
  if (o[1] < CY_MIN || o[1] + (model ? msy : s) > CY_MAX) { say("وصلت حد العالم (من −100 إلى +300)"); return false; }
  if (H.k == 1 && n[1] > 0) W.breakAt(a.x, a.y, a.z);   // the grass / flower gives way
  if (model) {   // the crafting table (2 m long) and the big chest (2 m wide) take the next metre too, the way you face (TBL_D)
    static const int TBL_D[4][2] = {{5, 0}, {0, -5}, {-5, 0}, {0, 5}};
    const int r = ((int)std::lround(meYaw / 1.5707963267948966) % 4 + 4) % 4, sy = (m == ids::CHEST || m == ids::CHESTB) ? 4 : (m >= 51 && m <= 54) ? 10 : msy;   // doors are 2 m tall
    const bool two = m == ids::CRAFT || m == ids::CHESTB || m == ids::BED; /* the bed is 2 m long too */ const int ex = o[0] + TBL_D[r][0], ez = o[2] + TBL_D[r][1];
    auto freeAt = [&](int x, int y, int z) { for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) { const Block* b = W.blockAt(xx, yy, zz); if ((b && b->k != 1) || W.cGet(xx, yy, zz) > 0) return false; } return true; };
    // a long part (the suspension spring: 1 x 3 cells) lies along the way you face, centred on the cell you aim at, and stays inside one chunk
    int fx, fz; footprint(m, s, r, fx, fz);
    if (fx != s || fz != s) { const int ax = o[0], az = o[2], cx0 = (int)std::floor(ax / (double)CS) * CS, cz0 = (int)std::floor(az / (double)CS) * CS;
      // against a wall it starts at the wall and goes away from it; otherwise it is centred on the aim
      const int nx0 = n[0] > 0 ? ax : n[0] < 0 ? ax - (fx - s) : ax - (fx - s) / 2, nz0 = n[2] > 0 ? az : n[2] < 0 ? az - (fz - s) : az - (fz - s) / 2;
      o[0] = std::clamp(nx0, cx0, cx0 + CS - fx); o[2] = std::clamp(nz0, cz0, cz0 + CS - fz); }
    auto freeRect = [&](int x, int y, int z) { for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + fz; zz++) for (int xx = x; xx < x + fx; xx++) { const Block* b = W.blockAt(xx, yy, zz); if ((b && b->k != 1) || W.cGet(xx, yy, zz) > 0) return false; } return true; };
    auto blockedRect = [&](int x, int y, int z) { for (int zz = 0; zz < fz; zz += s) for (int xx = 0; xx < fx; xx += s) if (blocked(x + xx, y, z + zz, s)) return true; return false; };
    if (!freeRect(o[0], o[1], o[2]) || blockedRect(o[0], o[1], o[2])) { say(m == 47 ? "التعليق يحتاج مكانًا فاضيًا 20 × 60 سم وارتفاعه 60 سم" : m == ids::BED ? "السرير يحتاج مكانًا بعرض متر" : m == ids::CHEST || m == ids::CHESTB ? "الصندوق يحتاج مكانًا بحجم متر" : "يحتاج مكانًا بحجم متر"); return false; }
    if (two && (!freeAt(ex, o[1], ez) || blocked(ex, o[1], ez, 5))) { say(m == ids::CRAFT ? "طاولة الصناعة طولها مترين، ما فيه مكان كافٍ جنبها" : m == ids::BED ? "السرير طوله مترين، ما فيه مكان كافٍ قدامه" : "الصندوق الكبير عرضه مترين، ما فيه مكان كافٍ جنبه"); return false; }
    if (!W.place(o[0], o[1], o[2], s, m, sy, r)) return false;
    if (two) W.place(ex, o[1], ez, 5, m == ids::CRAFT ? ids::EXTB : m == ids::BED ? 712 : ids::CHESTBX, sy, r);
    inv.takeHand(mode); return true; }
  if (blocked(o[0], o[1], o[2], s)) { say("ابتعد قليلًا، البلوكة ستكون فوقك"); return false; }
  if (!W.place(o[0], o[1], o[2], s, m)) { say("ما فيه مكان هنا"); return false; }
  inv.takeHand(mode); return true;
}

// ---------------------------------------------------------------- every frame
void Play::tick(double dt, const Aim& a, const glm::dvec3& P) {
  const double now = SDL_GetTicks() / 1000.0; swing = std::max(0.f, swing - (float)dt); toastT = std::max(0.0, toastT - dt); me = P; dtLast_ = dt; jobTickAll(*this, dt);
  // holding the button (survival): the block breaks in the original's time, a lump falls off it every 0.3 s
  if (mining && guard && a.ok && guard(a.x, a.z)) mining = false;
  if (mining && mode == Mode::Survival && a.ok) {
    const Block* b = W.blockAt(a.x, a.y, a.z); Block bb{}; bool coarse = false;
    if (b) bb = *b; else { const int cm = W.cGet(a.x, a.y, a.z); if (cm > 0) { bb = Block{a.x - ((a.x % 5) + 5) % 5, a.y, a.z - ((a.z % 5) + 5) % 5, 5, 5, cm, 0, 0, false}; coarse = true; } else bb.m = 0; }
    if (bb.m) {
      const long long key = ((long long)(bb.x & 0xfffff) << 40) ^ ((long long)(bb.y & 0xfff) << 28) ^ ((long long)(bb.z & 0xfffff) << 8) ^ (bb.m & 0xff);
      if (mineKey_ != key) { mineKey_ = key; mineNeed_ = breakTime(bb, inv.hot[inv.sel]) / std::max(.1f, mineMul * ugcRule(6)); mineT_ = 0; mineTap_ = 0;
        for (auto& d : dmg_) if (d.x == bb.x && d.y == bb.y && d.z == bb.z && d.m == bb.m) mineT_ = d.prog * mineNeed_; }   // damage left on it: go on from there
      mineT_ += dt; mineTap_ -= dt; bool tapped = false; if (mineTap_ <= 0) { mineTap_ = 0.3; swing = 0.25f; tapped = true; if (sfx) sfx(2, bb.m, glm::dvec3(a.p * C)); }
      const float f = (float)std::min(1.0, mineT_ / mineNeed_);
      if (!coarse && bb.k == 0) { Damage* d = dmgFor(bb); d->prog = f; d->last = now; if (tapped) dmgChunk(*d, f, glm::dvec3(a.p.x - bb.x, a.p.y - bb.y, a.p.z - bb.z), glm::ivec3(a.nx, a.ny, a.nz)); }
      if (mineT_ >= mineNeed_) { mineKey_ = -1; breakNow(a, true); }
    } else mineKey_ = -1;
  } else mineKey_ = -1;
  // half-broken blocks you left heal after a while
  for (size_t i = dmg_.size(); i-- > 0;) { const Damage& d = dmg_[i]; const Block* b = W.blockAt(d.x, d.y, d.z);
    if (!b || b->m != d.m || b->x != d.x || b->y != d.y || b->z != d.z) { dmg_[i].gpu.free(); dmg_.erase(dmg_.begin() + i); continue; }
    const long long key = ((long long)(d.x & 0xfffff) << 40) ^ ((long long)(d.y & 0xfff) << 28) ^ ((long long)(d.z & 0xfffff) << 8) ^ (d.m & 0xff);
    if (key != mineKey_ && now - d.last > DMG_HOLD) dmgDrop(i); }
  // the lumps that came off: they fall, bounce and settle, then fade
  for (size_t i = debris_.size(); i-- > 0;) { Debris& p = debris_[i]; p.t += (float)dt;
    if (!p.rest) { p.v.y -= 12 * (float)dt; const glm::dvec3 nx = p.p + glm::dvec3(p.v) * dt; const double h = p.size.y / 2;
      auto sol = [&](double x, double y, double z) { return W.solidCell((int)std::floor(x / C), (int)std::floor(y / C), (int)std::floor(z / C)); };
      if (sol(nx.x, nx.y - h, nx.z) && p.v.y < 0) { p.v.y = -p.v.y * 0.28f; p.v.x *= 0.55f; p.v.z *= 0.55f; p.w *= 0.5f; if (std::fabs(p.v.y) < 0.6f) { p.rest = true; p.v = glm::vec3(0); } }
      else { if (sol(nx.x, nx.y, p.p.z)) p.v.x *= -0.3f; else p.p.x = nx.x; if (sol(p.p.x, nx.y, nx.z)) p.v.z *= -0.3f; else p.p.z = nx.z; p.p.y = nx.y; }
      p.rot += p.w * (float)dt; }
    if (p.t >= p.life || p.p.y < -50) debris_.erase(debris_.begin() + i); }
  // what fell on the ground: it waits, and comes to you when you walk over it (survival)
  const glm::dvec3 me(P.x, P.y + 0.7, P.z);
  for (size_t i = drops_.size(); i-- > 0;) { Drop& d = drops_[i]; d.t += (float)dt; const double dist = glm::length(d.p - me);
    if (mode == Mode::Survival && d.t > 0.5f && dist < 1.7) { const double k = std::min(1.0, dt * 10); d.p += (me - d.p) * k;
      if (dist < 0.55f) { const int got = inv.add(mode, d.m, d.n); if (got < d.n) { d.n -= got; d.t = -3; if (!got) { if (toastT <= 0) say("الحقيبة ممتلئة"); continue; } } else { drops_.erase(drops_.begin() + i); continue; } } }
    else { d.v.y -= 16 * (float)dt; const glm::dvec3 np = d.p + glm::dvec3(d.v.x, 0, d.v.z) * dt;
      if (W.solidCell((int)std::floor(np.x / C), (int)std::floor((d.p.y + 0.05) / C), (int)std::floor(np.z / C))) { d.v.x *= -0.3f; d.v.z *= -0.3f; } else { d.p.x = np.x; d.p.z = np.z; }
      d.p.y += d.v.y * dt; const int gx = (int)std::floor(d.p.x / C), gz = (int)std::floor(d.p.z / C);
      if (W.solidCell(gx, (int)std::floor((d.p.y - 0.12) / C), gz) && d.v.y <= 0) { d.p.y = (std::floor((d.p.y - 0.12) / C) + 1) * C + 0.12; d.v.y = d.v.y < -3 ? -d.v.y * 0.3f : 0; d.v.x *= 0.55f; d.v.z *= 0.55f; }
      if (W.waterAt(gx, (int)std::floor(d.p.y / C), gz)) d.v.y = std::max(d.v.y, 0.5f); }
    if (d.t > 300 || d.p.y < -60) drops_.erase(drops_.begin() + i); }
}

void Play::draw(pge::Frame& f) {
  { // the blocks with their own model (rebuilt when blocks come or go, or a chest's lid moves)
    const float want = station == 'x' ? 1.f : 0.f; const bool lidMoving = std::fabs(lidA_ - want) > 0.004f;
    if (lidMoving) lidA_ += (want - lidA_) * std::min(1.f, (float)dtLast_ * 8); else lidA_ = want;
    if (W.modelsVersion() != modelsV_ || lidMoving || lidKey_ != chestOpen || modelsGpu_.at != g_anchor) { modelsV_ = W.modelsVersion(); if (!chestOpen.empty()) lidKey_ = chestOpen; else if (!lidMoving) lidKey_.clear();
      spinners_.clear(); CpuPart cp; for (const Chunk* c : W.loaded()) for (size_t i = 1; i < c->b.size(); i++) { const Block& b = c->b[i]; if (!b.m || !hasModel(b.m)) continue; if (b.x < c->x0 || b.x >= c->x0 + CS || b.z < c->z0 || b.z >= c->z0 + CS) continue;
          const std::string key = std::to_string(b.x) + "," + std::to_string(b.y) + "," + std::to_string(b.z);
          bool turns = hasRotor(b.m);
          if (turns && b.m == 640) { turns = false; const int sy = b.sy ? b.sy : b.s;   /* a water wheel turns only in water */
            for (int x = b.x - 1; x <= b.x + b.s && !turns; x++) for (int z = b.z - 1; z <= b.z + b.s && !turns; z++) for (int y = b.y - 1; y <= b.y + sy / 2 && !turns; y++) turns = W.waterAt(x, y, z); }
          if (turns) { buildModelPart(cp, b, 1, 0); spinners_.push_back(b); } else buildModel(cp, b, key == lidKey_ ? lidA_ : 0.f); }
      modelsGpu_.free(); if (!cp.v.empty()) uploadPart(modelsGpu_, cp, false, g_anchor); else modelsGpu_.at = g_anchor; }
    drawPart(f, modelsGpu_, true);
    // the parts that turn: wind turbines and water wheels slowly, propellers fast (near ones, each frame)
    { CpuPart sp; const float t = (float)(SDL_GetTicks() / 1000.0); const glm::dvec3 me3(me.x, me.y, me.z);
      for (const Block& b : spinners_) { const glm::dvec3 c((b.x + b.s * .5) * C, b.y * C, (b.z + b.s * .5) * C); if (glm::length(c - me3) > 90) continue;
        const float speed = b.m == 639 ? 1.4f : b.m == 640 ? .9f : 9.f; buildModelPart(sp, b, 2, std::fmod(t * speed + (b.x * 7 + b.z * 3) * .1f, 6.2831853f)); }
      spinGpu_.free(); if (!sp.v.empty()) { uploadPart(spinGpu_, sp, true, g_anchor); drawPart(f, spinGpu_, true); } } }
  for (auto& d : dmg_) { if (d.dirty || (d.gpu.vao && d.gpu.at != g_anchor)) dmgMesh(d); drawPart(f, d.gpu, true); }
  CpuPart cp; const float t = SDL_GetTicks() / 1000.f;
  for (auto& p : debris_) { const float k = std::max(0.01f, std::min(1.f, (p.life - p.t) / 0.6f)); const glm::vec3 h = p.size * 0.5f * k;
    glm::mat3 R = glm::mat3(glm::rotate(glm::mat4(1), p.rot.x, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), p.rot.y, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), p.rot.z, glm::vec3(0, 0, 1)));
    const glm::vec3 pr = relA(p.p); addBox(cp, pr - h, pr + h, p.m, &R, pr, 1.f); }
  for (auto& d : drops_) { const glm::vec3 c = relA(d.p) + glm::vec3(0, 0.05f + std::sin(d.t * 2.4f + d.ph) * 0.04f, 0); const float h = 0.11f;
    glm::mat3 R = glm::mat3(glm::rotate(glm::mat4(1), t * 1.6f + d.ph, glm::vec3(0, 1, 0)));
    const int k = MATS[d.m].k;
    if ((k == 1 || k == 9 || k == 11) && (MATS[d.m].has & 2)) {   // plants, crops and tools: two crossed pictures (the original's sprite)
      for (int r = 0; r < 2; r++) { const glm::mat3 Q = R * glm::mat3(glm::rotate(glm::mat4(1), r * 1.5708f, glm::vec3(0, 1, 0))); const float w = 0.16f;
        glm::vec3 q[4] = {c + Q * glm::vec3(-w, -w, 0), c + Q * glm::vec3(w, -w, 0), c + Q * glm::vec3(w, w, 0), c + Q * glm::vec3(-w, w, 0)};
        const uint32_t b0 = (uint32_t)cp.v.size(); const glm::vec3 n = Q * glm::vec3(0, 0, 1); const float uvs[4][2] = {{0, 0}, {0.9999f, 0}, {0.9999f, 0.9999f}, {0, 0.9999f}};
        for (int i = 0; i < 4; i++) { VVert v{}; v.x = q[i].x; v.y = q[i].y; v.z = q[i].z; v.u = uvs[i][0]; v.v = uvs[i][1]; v.r = v.g = v.b = 128; v.ao = 255;
          v.nx = (int8_t)std::lround(n.x * 127); v.ny = (int8_t)std::lround(n.y * 127); v.nz = (int8_t)std::lround(n.z * 127); v.tile = (uint16_t)MATS[d.m].t1; v.flags = 16; cp.v.push_back(v); cp.mn = glm::min(cp.mn, q[i]); cp.mx = glm::max(cp.mx, q[i]); }
        for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u, 0u, 2u, 1u, 0u, 3u, 2u}) cp.i.push_back(b0 + i); }
      continue; } addBox(cp, c - glm::vec3(h), c + glm::vec3(h), d.m, &R, c, 1.f);
    if (d.n > 1) { const glm::vec3 c2 = c + glm::vec3(0.06f, 0.05f, 0.04f); addBox(cp, c2 - glm::vec3(h), c2 + glm::vec3(h), d.m, &R, c2, 0.9f); } }
  if (!cp.v.empty()) { uploadPart(debrisGpu_, cp, true, g_anchor); drawPart(f, debrisGpu_, true); }
}
}  // namespace blocki
