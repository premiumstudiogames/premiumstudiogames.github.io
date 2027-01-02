// BLOCK I (C++) on Premium Engine: the program. The world, its meshes and the player's movement are the original's,
// ported line by line; the picture is drawn by the engine's renderer (its lighting, shadows, ray traced light on High).
#include <SDL.h>
#include <SDL_vulkan.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#define _USE_MATH_DEFINES
#include <cmath>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <map>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "i18.h"
#include "app.h"
#include "chunks.h"
#include "lod.h"
#include "inv_ui.h"
#include "models.h"
#include "menu.h"
#include "worldmap.h"
#include "devinv.h"
namespace blocki { extern std::string g_devDir; std::vector<std::string> rvmNames(); bool rvmHasOv(const std::string& n); void rvmOvReset(); }
#include "rpg.h"
#include "ui_style.h"
#include "play.h"
#include "life.h"
#include "mat_names.h"
#include "gl.h"
#include "mats_data.h"
#include "renderer.h"
#include "vkr.h"
#include "stb_image.h"
#include "arabic.h"
#include "net.h"
#include "pms.h"
#include "story_data.h"
#include "cartoon.h"
#include "audio.h"
#include "cloud.h"
#include <atomic>
#include <mutex>
#include <thread>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <ctime>
#include <memory>
#include <random>

using namespace blocki;

namespace {
std::string dataDir;
// ---------------------------------------------------------------- the player (the original's P, moveP, boxHits, tryStep)
struct Player { double x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, yaw = 0, pitch = 0; bool g = false, fly = false; double smoothY = 0, snk = 0; };
const double PW = 0.4, PH = 1.95, EYE = 1.78;
Player P; Chunks* W = nullptr;

std::function<bool(double, double, double, double, double, double)> g_extraHit;   // Riyadh's buildings (Life)
bool boxHits(double x0, double y0, double z0, double x1, double y1, double z1) {
  if (g_extraHit && g_extraHit(x0, y0, z0, x1, y1, z1)) return true;
  const int a = (int)std::floor(x0 / C), b = (int)std::floor((x1 - 1e-4) / C), c = (int)std::floor(y0 / C), d = (int)std::floor((y1 - 1e-4) / C), e = (int)std::floor(z0 / C), f = (int)std::floor((z1 - 1e-4) / C);
  for (int y = c; y <= d; y++) {
    if (y < 0 || y >= HC) { for (int z = e; z <= f; z++) for (int x = a; x <= b; x++) if (W->solidCell(x, y, z)) return true; continue; }   // 1 m cells and loose pieces
    for (int z = e; z <= f; z++) for (int x = a; x <= b; x++) {
      const Chunk* ch = W->chunkAt(x, z); if (!ch || !ch->gen) return true;
      const int v = ch->g[(x - ch->x0) + CS * ((z - ch->z0) + CS * y)];
      if (v) { const Block& rb = ch->b[v]; if (rb.k != 1) return true; }
    }
  }
  return false;
}
double g_ph = PH;   // the body's height (low while sliding)
bool pHits(double x, double y, double z) { return boxHits(x - PW, y, z - PW, x + PW, y + g_ph, z + PW); }
bool pHitsFull(double x, double y, double z) { return boxHits(x - PW, y, z - PW, x + PW, y + PH, z + PW); }
// a block of s cells at this corner would be inside the player (the original's overlapsPlayer)
bool pBoxOverlap(int x, int y, int z, int s) { const double e = s * C; return x * C < P.x + PW && x * C + e > P.x - PW && z * C < P.z + PW && z * C + e > P.z - PW && y * C < P.y + PH && y * C + e > P.y; }
bool tryStep(double dx, double dz) {
  for (double h : {0.2, 0.4}) if (!pHits(P.x, P.y + h, P.z) && !pHits(P.x + dx, P.y + h, P.z + dz)) { P.x += dx; P.z += dz; P.y += h; return true; }
  return false;
}
void moveP(double dx, double dy, double dz) {
  const int n = std::max(1, (int)std::ceil(std::max({std::fabs(dx), std::fabs(dy), std::fabs(dz)}) / 0.1)); dx /= n; dy /= n; dz /= n;
  for (int i = 0; i < n; i++) {
    if (dx) { if (!pHits(P.x + dx, P.y, P.z)) P.x += dx; else if (!(P.g && !P.fly && tryStep(dx, 0))) { P.vx = 0; dx = 0; } }
    if (dz) { if (!pHits(P.x, P.y, P.z + dz)) P.z += dz; else if (!(P.g && !P.fly && tryStep(0, dz))) { P.vz = 0; dz = 0; } }
    if (dy) { if (!pHits(P.x, P.y + dy, P.z)) P.y += dy;
      else { if (dy < 0) { const double sn = std::floor(P.y / C + 1e-6) * C; if (sn <= P.y && !pHits(P.x, sn, P.z)) P.y = sn; P.g = true; } P.vy = 0; dy = 0; } }
  }
}
bool isWaterW(double x, double y, double z) { return W->waterAt((int)std::floor(x / C), (int)std::floor(y / C), (int)std::floor(z / C)); }
// ---------------------------------------------------------------- parkour (the original's 00.01.18): climb a ledge, vault, wall run, slide, roll
struct Parkour { int st = 0; double t = 0, dur = 0, a[3] = {0, 0, 0}, b[3] = {0, 0, 0}, arc = 0, out = 0, sp = 0, dir[2] = {0, 0}, n[2] = {0, 0}, tan[2] = {0, 0}, rv = 0, wrCd = 0, cp = 0, cr = 0, camDy = 0, shiftT = -9, rollAbs = 1; int side = 1; bool lock = false, jp = false, sh = false; };
enum { PK_NONE, PK_VAULT, PK_MANTLE, PK_WALL, PK_SLIDE, PK_ROLL };
Parkour PK;
static bool rbCell(int x, int y, int z) { return boxHits(x * C + .001, y * C + .001, z * C + .001, (x + 1) * C - .001, (y + 1) * C - .001, (z + 1) * C - .001); }
static bool pkWall(double fx, double fz, double d, double h) { return rbCell((int)std::floor((P.x + fx * d) / C), (int)std::floor((P.y + h) / C), (int)std::floor((P.z + fz * d) / C)); }
static bool pkSideWall(double fx, double fz, double h) { return pkWall(fx, fz, PW + .08, h) || pkWall(fx, fz, PW + .2, h) || pkWall(fx, fz, PW + .34, h); }
static double groundAtXZ(double x, double z, double from) { for (double y = from; y > from - 6; y -= C) { const int cy = (int)std::floor(y / C); if (rbCell((int)std::floor(x / C), cy, (int)std::floor(z / C))) return (cy + 1) * C; } return -1e9; }
struct PkLedge { bool ok = false, blocked = false; double top = 0, x = 0, z = 0; };
static PkLedge pkLedge(double fx, double fz, double lo, double hi, double reach) {
  PkLedge L; const double x = P.x + fx * reach, z = P.z + fz * reach; const int cx = (int)std::floor(x / C), cz = (int)std::floor(z / C);
  for (double y = P.y + hi; y >= P.y + lo - 1e-3; y -= C) { const int cy = (int)std::floor(y / C); if (!rbCell(cx, cy, cz)) continue; const double top = (cy + 1) * C; if (top - P.y < lo || top - P.y > hi) return L;
    L.ok = true; L.top = top; for (double r : {PW + .15, PW + .35, PW + .55}) { const double sx = P.x + fx * (reach + r - .1), sz = P.z + fz * (reach + r - .1); if (!pHitsFull(sx, top + .01, sz) && pHitsFull(sx, top - .05, sz)) { L.x = sx; L.z = sz; return L; } }
    L.blocked = true; L.x = P.x + fx * (reach + PW + .2); L.z = P.z + fz * (reach + PW + .2); return L; }
  return L; }
static std::function<bool(float)> g_pkSta;   // survival: the stamina a move costs
static std::function<void(const char*, float, float)> g_pkSnd;
static bool pkSta(float n) { return !g_pkSta || g_pkSta(n); }
static void pkSnd(const char* s, float v, float p) { if (g_pkSnd) g_pkSnd(s, v, p); }
// slide: Shift while sprinting on the ground (fast, low, under anything 1 m high)
static bool pkPre(bool shift, bool spr, double now) {
  PK.lock = false; if (shift && !PK.sh) PK.shiftT = now; PK.sh = shift;
  if (!PK.st && shift && spr && P.g && !P.fly && std::hypot(P.vx, P.vz) > 3.6 && pkSta(6)) { PK.st = PK_SLIDE; PK.t = 0; const double s = std::hypot(P.vx, P.vz); PK.dir[0] = P.vx / s; PK.dir[1] = P.vz / s; PK.sp = std::max(s, 7.6); pkSnd("land", .5f, 1.6f); }
  return PK.st == PK_SLIDE; }
static void pkMove(double dt, bool mv, bool spr, bool kJump, double sy, double cy, double mz, bool water) {
  PK.wrCd = std::max(0.0, PK.wrCd - dt);
  if (P.fly || water) { if (PK.st && PK.st != PK_ROLL) { PK.st = 0; g_ph = PH; } return; }
  const double fx = -sy, fz = -cy, hs = std::hypot(P.vx, P.vz); const bool jumpNew = kJump && !PK.jp; PK.jp = kJump; PK.t += dt;
  if (PK.st == PK_VAULT || PK.st == PK_MANTLE) { PK.lock = true; const double k = std::min(1.0, PK.t / PK.dur), e = k * k * (3 - 2 * k);
    P.x = PK.a[0] + (PK.b[0] - PK.a[0]) * e; P.z = PK.a[2] + (PK.b[2] - PK.a[2]) * e;
    if (PK.st == PK_MANTLE) { const double up = std::min(1.0, k / .6); P.y = PK.a[1] + (PK.b[1] - PK.a[1]) * (up * up * (3 - 2 * up)); PK.cp = -.35 * std::sin(std::min(1.0, k / .7) * 3.14159); }
    else { P.y = PK.a[1] + (PK.b[1] - PK.a[1]) * e + PK.arc * std::sin(k * 3.14159); PK.cr = .1 * std::sin(k * 3.14159) * PK.side; PK.cp = -.1 * std::sin(k * 3.14159); }
    P.smoothY = P.y; P.vx = fx * PK.out; P.vz = fz * PK.out; P.vy = 0;
    if (k >= 1) { P.x = PK.b[0]; P.y = PK.b[1] + .01; P.z = PK.b[2]; PK.st = 0; PK.cp = PK.cr = 0; P.g = true; pkSnd("land", .6f, 1.2f); } return; }
  if (PK.st == PK_WALL) { const bool onWall = pkSideWall(-PK.n[0], -PK.n[1], 1.0); P.vx = PK.tan[0] * PK.sp; P.vz = PK.tan[1] * PK.sp; P.vy = std::max(P.vy, -1.2) + 32 * dt * .82; PK.cr += (PK.side * .16 - PK.cr) * std::min(1.0, dt * 10);
    if (jumpNew && pkSta(4)) { P.vy = 7.8; P.vx = PK.tan[0] * PK.sp * .9 + PK.n[0] * 4.5; P.vz = PK.tan[1] * PK.sp * .9 + PK.n[1] * 4.5; PK.st = 0; PK.wrCd = .35; pkSnd("jump", .6f, 1.1f); return; }
    if (!onWall || P.g || PK.t > 1.7 || !mv) { PK.st = 0; PK.wrCd = .4; } return; }
  PK.cr += (0 - PK.cr) * std::min(1.0, dt * 8);
  if (PK.st == PK_SLIDE) { g_ph = .95; PK.camDy += (1.0 - PK.camDy) * std::min(1.0, dt * 14); PK.sp = std::max(0.0, PK.sp - dt * (P.g ? 6.5 : 1.5)); P.vx = PK.dir[0] * PK.sp; P.vz = PK.dir[1] * PK.sp; PK.cr = .05;
    const bool roof = pHitsFull(P.x, P.y, P.z); if (jumpNew && !roof && P.g) { PK.st = 0; g_ph = PH; P.vy = 8; P.vx *= 1.05; P.vz *= 1.05; pkSnd("jump", .6f, 1.f); return; }
    if ((PK.t > .95 || PK.sp < 1.5) && !roof) { PK.st = 0; g_ph = PH; } else if (PK.t > .95 && roof) PK.sp = std::max(PK.sp, 1.4); return; }
  if (g_ph < PH && !pHitsFull(P.x, P.y, P.z)) g_ph = PH; PK.camDy += ((g_ph < PH ? 1 : 0) - PK.camDy) * std::min(1.0, dt * 10);
  if (PK.st == PK_ROLL) { const double k = std::min(1.0, PK.t / .6); PK.cp = -k * 3.14159 * 2; PK.camDy = .9 * std::sin(k * 3.14159); P.vx = fx * PK.rv * (1 - k * .4); P.vz = fz * PK.rv * (1 - k * .4); if (k >= 1) { PK.st = 0; PK.cp = 0; PK.camDy = 0; } return; }
  const bool fwdIn = mv && mz > .2;
  if (fwdIn && (jumpNew || (!P.g && P.vy < 3 && hs > 1) || (spr && P.g && hs > 3))) {
    for (double d : {PW + .06, PW + .16, PW + .27, PW + .38, PW + .5, PW + .62, PW + .75}) { if (!pkWall(fx, fz, d, .35) && !pkWall(fx, fz, d, .9)) continue;
      const PkLedge L = pkLedge(fx, fz, .35, 2.25, d); if (!L.ok || (L.blocked && L.top - P.y > 1.15)) break; const double h = L.top - P.y;
      if (spr && h <= 1.15 && (jumpNew || d <= PW + .45)) { double thick = -1; for (double t : {.3, .6, .9, 1.2}) if (!rbCell((int)std::floor((P.x + fx * (d + t)) / C), (int)std::floor((L.top - .1) / C), (int)std::floor((P.z + fz * (d + t)) / C))) { thick = t; break; }
        if (thick >= 0) { const double lx = P.x + fx * (d + thick + PW + .35), lz = P.z + fz * (d + thick + PW + .35); const double gy = groundAtXZ(lx, lz, L.top + .4);
          if (gy > P.y - 3 && !pHitsFull(lx, gy + .01, lz) && pkSta(5)) { PK.st = PK_VAULT; PK.t = 0; PK.dur = .42 + h * .12; PK.a[0] = P.x; PK.a[1] = P.y; PK.a[2] = P.z; PK.b[0] = lx; PK.b[1] = gy; PK.b[2] = lz;
            PK.arc = std::max(.15, L.top + .25 - std::max(P.y, gy) - (gy - P.y) * .5); PK.out = std::max(hs, 5.0); PK.side = (std::rand() & 1) ? -1 : 1; pkSnd("jump", .5f, 1.3f); return; } } }
      if (h > .6 && !L.blocked && (jumpNew || !P.g) && pkSta(6)) { PK.st = PK_MANTLE; PK.t = 0; PK.dur = .38 + h * .18; PK.a[0] = P.x; PK.a[1] = P.y; PK.a[2] = P.z; PK.b[0] = L.x; PK.b[1] = L.top; PK.b[2] = L.z; PK.out = 0; pkSnd("land", .5f, .8f); return; }
      break; } }
  if (!P.g && spr && hs > 4.2 && PK.wrCd <= 0 && P.vy < 6) for (int side : {-1, 1}) { const double rx = -fz * side, rz = fx * side;
    if (pkSideWall(rx, rz, .9) && pkSideWall(rx, rz, 1.5) && pkSta(5)) { PK.st = PK_WALL; PK.t = 0; PK.n[0] = -rx; PK.n[1] = -rz; PK.tan[0] = fx; PK.tan[1] = fz; PK.sp = std::max(hs, 6.2); PK.side = side; P.vy = std::max(P.vy, 2.2); pkSnd("jump", .4f, 1.5f); return; } }
}
// landing: Shift held (or pressed just before) turns a hard landing into a roll — no damage up to about 8 m, much less above
static void pkLand(double vyB, bool shift, double now) { PK.rollAbs = 1; const bool recent = now - PK.shiftT < .45 || shift;
  if (vyB < -9 && recent && !PK.st) { PK.st = PK_ROLL; PK.t = 0; PK.rollAbs = vyB > -24 ? 0 : .35; PK.rv = std::max(4.0, std::hypot(P.vx, P.vz)); pkSnd("land", .8f, .7f); } }

void placeSpawn(const WorldCfg& cfg) {
  const double x = (cfg.hasRs ? cfg.rsx : cfg.spx + 0.1), z = (cfg.hasRs ? cfg.rsz : cfg.spz + 1.1); const int cx = (int)std::floor(x / C), cz = (int)std::floor(z / C);   // the start point chosen on the map, or the world's
  P.x = x; P.z = z; P.y = W->topSolid(cx, cz) * C + 0.01; P.vx = P.vy = P.vz = 0; P.yaw = -3.141592653589793 / 2 + 0.35; P.pitch = -0.2; P.fly = false;
  int g = 0; while (pHits(P.x, P.y, P.z) && g++ < 80) P.y += C;
  P.smoothY = P.y;
}

// ---------------------------------------------------------------- aiming: the cell the eye looks at (a DDA through 20 cm cells)
struct Hit { bool ok = false; int x, y, z, nx, ny, nz; double t; };
Hit ray(double ox, double oy, double oz, double dx, double dy, double dz, double maxD) {
  Hit h; int x = (int)std::floor(ox / C), y = (int)std::floor(oy / C), z = (int)std::floor(oz / C);
  const int sx = dx > 0 ? 1 : -1, sy = dy > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1;
  auto nb = [](double o, double d, int i) { if (d == 0) return 1e30; double b = (d > 0 ? (i + 1) : i) * C; return (b - o) / d; };
  double tx = nb(ox, dx, x), ty = nb(oy, dy, y), tz = nb(oz, dz, z); const double ddx = dx ? C / std::fabs(dx) : 1e30, ddy = dy ? C / std::fabs(dy) : 1e30, ddz = dz ? C / std::fabs(dz) : 1e30;
  int nx = 0, ny = 0, nz = 0; double t = 0;
  while (t <= maxD) {
    if (y >= 0 && y < HC) { const Block* b = W->blockAt(x, y, z); if (b) { h = {true, x, y, z, nx, ny, nz, t}; return h; } }
    else if (W->blockAt(x, y, z) || W->cGet(x, y, z) > 0) { h = {true, x, y, z, nx, ny, nz, t}; return h; }   // loose pieces, then 1 m cells
    if (tx < ty && tx < tz) { x += sx; t = tx; tx += ddx; nx = -sx; ny = nz = 0; }
    else if (ty < tz) { y += sy; t = ty; ty += ddy; ny = -sy; nx = nz = 0; }
    else { z += sz; t = tz; tz += ddz; nz = -sz; nx = ny = 0; }
  }
  return h;
}

// Nature X (a marketplace mod): autumn in the blocks' pictures — the leaves red, orange and gold, the grass golden
void autumnize(unsigned char* px, int w, int tiles) {
  const int tw = w / tiles; std::vector<char> leaf(tiles * tiles, 0); auto mark = [&](int t, char k) { if (t >= 0 && t < tiles * tiles) leaf[t] = std::max(leaf[t], k); };
  for (int m = 1; m < NMATS; m++) if (std::strncmp(MAT_NAME[m], "أوراق", std::strlen("أوراق")) == 0) { mark(MATS[m].t0, 1); mark(MATS[m].t1, 1); mark(MATS[m].t2, 1); }
  mark(MATS[1].t1, 2); mark(MATS[1].t0, 3);   // grass: its top, its side (only the green part)
  static const float PAL[4][3] = {{.78f, .25f, .12f}, {.91f, .54f, .12f}, {.95f, .76f, .23f}, {.66f, .2f, .09f}};
  for (int t = 0; t < tiles * tiles; t++) { if (!leaf[t]) continue; const int x0 = (t % tiles) * tw, y0 = (t / tiles) * tw;
    for (int y = y0; y < y0 + tw; y++) for (int x = x0; x < x0 + tw; x++) { unsigned char* q = &px[((size_t)y * w + x) * 4]; if (q[3] < 10) continue; const float r = q[0] / 255.f, g = q[1] / 255.f, b = q[2] / 255.f;
      if (leaf[t] == 3 && !(g > r + .03f && g > b)) continue; const float L = std::clamp((r + g + b) / 3 * 1.9f, .25f, 1.3f);
      const float* c = leaf[t] == 1 ? PAL[(unsigned)(((x / 2) * 73856093) ^ ((y / 2) * 19349663) ^ (t * 83492791)) % 4] : PAL[2];
      const float k = leaf[t] == 1 ? 1.f : .9f; q[0] = (unsigned char)std::min(255.f, c[0] * L * 255 * k); q[1] = (unsigned char)std::min(255.f, c[1] * L * 255 * k); q[2] = (unsigned char)std::min(255.f, c[2] * L * 255 * k); } }
}
unsigned loadAtlas(const std::string& file, std::vector<uint8_t>& cutout, int tiles, bool autumn = false) {
  int w = 0, h = 0, n = 0; unsigned char* px = stbi_load(file.c_str(), &w, &h, &n, 4); if (!px) return 0;
  if (autumn) autumnize(px, w, tiles);
  invPaint(px, w, tiles);   // the developer's invented blocks
  const int tw = w / tiles; cutout.assign(tiles * tiles, 0);
  for (int t = 0; t < tiles * tiles; t++) { const int x0 = (t % tiles) * tw, y0 = (t / tiles) * tw; bool any = false;
    for (int y = y0; y < y0 + tw && !any; y++) for (int x = x0; x < x0 + tw; x++) if (px[(y * w + x) * 4 + 3] < 128) { any = true; break; } cutout[t] = any; }
  if (g_vulkan) { pge::vkr::setAtlas(px, w, h, tiles); stbi_image_free(px);
    // the PBR maps made from the pictures (tools/gen_pbr.py): normal + height, roughness/metalness/cavity
    const std::string base = file.substr(0, file.size() - 4); int nw = 0, nh = 0, sw = 0, sh = 0, nn = 0;
    unsigned char* nm = stbi_load((base + "_n.png").c_str(), &nw, &nh, &nn, 4); unsigned char* sm = stbi_load((base + "_s.png").c_str(), &sw, &sh, &nn, 4);
    if (nm && sm && nw == w && sw == w && nh == h && sh == h) pge::vkr::setAtlasMaps(nm, sm, w, h);
    if (nm) stbi_image_free(nm); if (sm) stbi_image_free(sm); return 1; }
  unsigned tex; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 4);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  stbi_image_free(px); return tex;
}
uint64_t loadIcons(const std::string& file, bool smooth = false) {   // the original's 32 px atlas for the item pictures: sharp pixels (the logo: smooth)
  int w = 0, h = 0, n = 0; unsigned char* px = stbi_load(file.c_str(), &w, &h, &n, 4); if (!px) return 0;
  if (!smooth && w == h && w % 30 == 0 && file.find("atlas") != std::string::npos) invPaint(px, w, 30);
  if (g_vulkan) { const uint64_t t = (uint64_t)pge::vkr::uiTexture(px, w, h, smooth); stbi_image_free(px); return t; }
  unsigned tex; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  if (smooth) { glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR); } stbi_image_free(px); return tex;
}

// ---------------------------------------------------------------- the save: the world's settings, the player, what you carry, chests, furnaces and every block you broke or built
std::string savePath; WorldInfo curInfo;
std::unique_ptr<WorldMap> g_map;   // the world map (M)
std::unique_ptr<Life> g_life;      // the day and night, the weather, survival, sounds, creatures and weapons
bool g_hideHud = false;
// the world's file is written off the main thread (the changes list grows the longer you play: writing it used to freeze the game)
std::thread g_saveTh; void saveJoin() { if (g_saveTh.joinable()) g_saveTh.join(); }
// ---------------------------------------------------------------- voice chat (the original's 00.01.08): hold Y to talk. Close by, players
// within 40 m hear you from where you stand (quieter further away, left / right). Holding a radio (جهاز لاسلكي, item 141) you talk on
// its channel and everyone with a radio on that channel hears you at any distance, through the radio's sound (narrow band, a click
// at the ends). R with the radio in hand changes the channel (1-9). 16 kHz, µ-law (8 bits a sample), 80 ms a message
struct VoiceChat { SDL_AudioDeviceID cap = 0; bool talk = false, radioTx = false, tried = false; std::vector<int16_t> buf; struct Spk { SDL_AudioDeviceID dev = 0; double until = 0, last = 0; std::string name; bool radio = false; float hp = 0, lp = 0; }; std::map<int, Spk> spk; };
VoiceChat g_vc; const int VC_RATE = 16000; const double VC_RANGE = 40;
static uint8_t vcEnc1(int x) { int sgn = x < 0 ? 0x80 : 0; if (x < 0) x = -x; x = std::min(32635, x) + 132; int e = 7; for (int mm = 0x4000; (x & mm) == 0 && e > 0; mm >>= 1) e--; const int mant = (x >> (e + 3)) & 15; return (uint8_t)(~(sgn | (e << 4) | mant) & 255); }
static int vcDec1(uint8_t b) { const int u = ~b & 255, sgn = u & 0x80, e = (u >> 4) & 7, mm = u & 15; int x = ((mm << 3) + 132) << e; x -= 132; return sgn ? -x : x; }
static bool vcMic(std::string& why) {
  if (g_vc.cap) return true; if (!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
  if (SDL_GetNumAudioDevices(1) <= 0) { why = "ما لقيت مايكروفون في جهازك"; return false; }
  SDL_AudioSpec want{}, have{}; want.freq = VC_RATE; want.format = AUDIO_S16SYS; want.channels = 1; want.samples = 512;
  g_vc.cap = SDL_OpenAudioDevice(nullptr, 1, &want, &have, 0); if (!g_vc.cap) { why = "ما قدرت أفتح المايك"; return false; } SDL_PauseAudioDevice(g_vc.cap, 0); return true; }
static std::string vcPack(const int16_t* s, size_t n, bool radio, int ch) { std::string o = "v " + std::string(radio ? "1" : "0") + " " + std::to_string(ch) + " "; o.reserve(o.size() + n); for (size_t i = 0; i < n; i++) o.push_back((char)vcEnc1(s[i])); return o; }
// a voice that came: through the radio (if you have one on that channel) or from where the speaker stands
static void vcPlay(int id, bool radio, int ch, const char* data, size_t n, const std::string& name, const glm::dvec3* at, const glm::dvec3& me, double yaw, bool haveRadio, int myCh) {
  if (n == 0 || n > 20000) return; float gain = 1, pan = 0;
  if (radio) { if (!haveRadio || ch != myCh) return; gain = .9f; }
  else { if (!at) return; const glm::dvec3 d = *at - me; const double dist = glm::length(d); if (dist > VC_RANGE) return; gain = (float)std::min(1.4, (1 - dist / VC_RANGE) * 1.6 + .05);
    const double rx = std::cos(yaw), rz = -std::sin(yaw); pan = (float)std::clamp((d.x * rx + d.z * rz) / std::max(1.0, dist), -1.0, 1.0); }
  if (!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO)) SDL_InitSubSystem(SDL_INIT_AUDIO);
  VoiceChat::Spk& S = g_vc.spk[id]; S.name = name; S.radio = radio;
  if (!S.dev) { SDL_AudioSpec want{}, have{}; want.freq = VC_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512; S.dev = SDL_OpenAudioDevice(nullptr, 0, &want, &have, 0); if (!S.dev) return; SDL_PauseAudioDevice(S.dev, 0); }
  if (SDL_GetQueuedAudioSize(S.dev) > (Uint32)(VC_RATE * 4 * .6)) SDL_ClearQueuedAudio(S.dev);   // too far behind: catch up
  const double now = SDL_GetTicks() / 1000.0; std::vector<int16_t> out; out.reserve(n * 2 + 6000);
  auto put = [&](float v) { v = std::clamp(v, -1.f, 1.f); out.push_back((int16_t)(v * (1 - std::max(0.f, pan)) * 32767)); out.push_back((int16_t)(v * (1 + std::min(0.f, pan)) * 32767)); };
  if (radio && now - S.last > .5) for (int i = 0; i < 2200; i++) { const float t = i / (float)VC_RATE, env = std::exp(-t * 30); put((float)((std::rand() % 2001 - 1000) / 1000.0) * .16f * env); }   // the click
  for (size_t i = 0; i < n; i++) { float v = vcDec1((uint8_t)data[i]) / 32768.f * gain;
    if (radio) { S.hp += (v - S.hp) * .14f; const float h = v - S.hp; S.lp += (h - S.lp) * .55f; v = std::tanh(S.lp * 2.2f); }   // narrow band, a little crunch
    put(v); }
  SDL_QueueAudio(S.dev, out.data(), (Uint32)(out.size() * sizeof(int16_t))); S.last = now; S.until = now + n / (double)VC_RATE + .15; }
// crash recovery (the original's edit journal): every change is written straight to <save>.jrn; a save empties it; if the game
// closed suddenly, the next start puts the changes back after the last save
std::FILE* g_jrn = nullptr; std::string g_jrnPath;
void jrnOpen(const std::string& save) { if (g_jrn) { std::fclose(g_jrn); g_jrn = nullptr; } g_jrnPath = save.empty() ? std::string() : save + ".jrn"; if (!g_jrnPath.empty()) g_jrn = std::fopen(g_jrnPath.c_str(), "ab"); }
void jrnAdd(const Chunks::Edit& e) { if (!g_jrn) return; std::fprintf(g_jrn, "%d %d %d %d %d %d %d %d\n", e.op, e.x, e.y, e.z, e.s, e.m, e.sy, e.r); std::fflush(g_jrn); }
void jrnClear() { if (g_jrnPath.empty()) return; if (g_jrn) std::fclose(g_jrn); g_jrn = std::fopen(g_jrnPath.c_str(), "wb"); }
int jrnReplay(Chunks& w, const std::string& save) { std::FILE* f = std::fopen((save + ".jrn").c_str(), "rb"); if (!f) return 0; int n = 0; Chunks::Edit e{};
  while (std::fscanf(f, "%d %d %d %d %d %d %d %d", &e.op, &e.x, &e.y, &e.z, &e.s, &e.m, &e.sy, &e.r) == 8) { w.applyRemote(e); n++; } std::fclose(f); return n; }
bool saveGame(const WorldCfg& cfg, Play& play) {
  if (savePath.empty()) return false; saveJoin();
  curInfo.played = (int64_t)std::time(nullptr); if (!curInfo.created) curInfo.created = curInfo.played;
  char b[300];
  std::string o = "BLOCKI-CPP 1\nname " + curInfo.name + "\nseed " + std::to_string(cfg.seed) + " " + std::to_string(cfg.genv) + "\n";
  std::snprintf(b, sizeof b, "meta %c %d %d %lld %lld\n", play.mode == Mode::Survival ? 's' : 'c', curInfo.size, curInfo.lb ? 1 : 0, (long long)curInfo.created, (long long)curInfo.played); o += b;
  std::snprintf(b, sizeof b, "cfg %d %d %.6f %.6f %.6f %.6f %.6f %.6f\n", cfg.genv, cfg.biov, cfg.bscale, cfg.wsz, cfg.spx, cfg.spz, cfg.gox, cfg.goz); o += b;
  if (cfg.natSpawn) o += "nsp 1\n"; if (cfg.hasRs) { char rb[96]; std::snprintf(rb, sizeof rb, "rsp %.3f %.3f\n", cfg.rsx, cfg.rsz); o += rb; } if (cfg.earthN) o += "ear " + std::to_string(cfg.earthN) + "\n";
  std::snprintf(b, sizeof b, "player %.4f %.4f %.4f %.5f %.5f %d\n", P.x, P.y, P.z, P.yaw, P.pitch, P.fly ? 1 : 0); o += b;
  play.saveTo(o); if (g_map) g_map->saveTo(o); if (g_life) g_life->saveTo(o);
  std::vector<std::pair<int64_t, Chunks::Edit>> ed; { size_t n = 0; for (auto& [k, v] : W->edits()) n += v.size(); ed.reserve(n); } for (auto& [k, v] : W->edits()) for (auto& e : v) ed.push_back({k, e});
  const std::string path = savePath; jrnClear();
  g_saveTh = std::thread([o = std::move(o), ed = std::move(ed), path]() mutable {
    char b[160]; for (auto& [k, e] : ed) { std::snprintf(b, sizeof b, "e %lld %d %d %d %d %d %d %d %d\n", (long long)k, e.op, e.x, e.y, e.z, e.s, e.m, e.sy, e.r); o += b; }
    const std::string tmp = path + ".tmp"; { std::ofstream f(tmp, std::ios::binary); if (!f) return; f << o; if (!f) return; } std::remove(path.c_str()); std::rename(tmp.c_str(), path.c_str()); });
  return true;
}
// playing together: the network, this player's id (a client), and whether the world here came from a host
double g_updMs = 0, g_farMs = 0;   // tests (BLOCKI_PROF): the slowest world / far view update in the last 120 frames
Net g_net; int g_netMe = 0; bool g_netWorld = false;
struct SrvRun { bool on = false; int idx = -1; std::string name, pass; int max = 8; } g_srv; std::map<int, std::string> g_pw;   // the server running here · the passwords players sent
// host migration (the original's 00.01.x): the host tells everyone who comes after it (heirs, in the order they joined, with their
// addresses); if the host goes, the first heir opens the same game on its PC with the world as it is, the others connect to it
// and carry on without reloading the world
struct NetHeir { int id; std::string ip, name; };
std::vector<NetHeir> g_hr; struct NetMig { bool on = false; double t0 = 0, lastTry = 0; int rank = -1; } g_mig;
// what a joining player gets: the world's settings, where the host is, the time, and every change made to it (not the host's things)
std::string netWorldText(const WorldCfg& cfg, Play& play) {
  char b[300]; std::string o = "BLOCKI-CPP 1\nname " + curInfo.name + "\nseed " + std::to_string(cfg.seed) + " " + std::to_string(cfg.genv) + "\n";
  std::snprintf(b, sizeof b, "meta %c %d %d %lld %lld\n", play.mode == Mode::Survival ? 's' : 'c', curInfo.size, curInfo.lb ? 1 : 0, (long long)curInfo.created, (long long)curInfo.played); o += b;
  std::snprintf(b, sizeof b, "cfg %d %d %.6f %.6f %.6f %.6f %.6f %.6f\n", cfg.genv, cfg.biov, cfg.bscale, cfg.wsz, cfg.spx, cfg.spz, cfg.gox, cfg.goz); o += b;
  if (cfg.natSpawn) o += "nsp 1\n"; if (cfg.hasRs) { std::snprintf(b, sizeof b, "rsp %.3f %.3f\n", cfg.rsx, cfg.rsz); o += b; } if (cfg.earthN) o += "ear " + std::to_string(cfg.earthN) + "\n";
  std::snprintf(b, sizeof b, "player %.4f %.4f %.4f %.5f %.5f %d\n", P.x + 1.5, P.y + .2, P.z + 1.5, P.yaw, P.pitch, 0); o += b;
  if (g_life) { std::snprintf(b, sizeof b, "life t %.5f %d %d %.1f\n", g_life->tod, g_life->day, g_life->wx, g_life->wxT); o += b; }
  for (auto& [k, v] : W->edits()) for (auto& e : v) { std::snprintf(b, sizeof b, "e %lld %d %d %d %d %d %d %d %d\n", (long long)k, e.op, e.x, e.y, e.z, e.s, e.m, e.sy, e.r); o += b; }
  return o;
}
std::string lookHex() { const CharLook& L = charLook(); char b[80]; std::snprintf(b, sizeof b, "%06x,%06x,%06x,%06x,%06x,%06x", L.skin, L.hair, L.shirt, L.pants, L.shoes, L.eyes); return b; }
CharLook lookOf(const std::string& h) { CharLook L; unsigned v[6]; if (std::sscanf(h.c_str(), "%x,%x,%x,%x,%x,%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6) { L.skin = v[0]; L.hair = v[1]; L.shirt = v[2]; L.pants = v[3]; L.shoes = v[4]; L.eyes = v[5]; } return L; }
// جزر المبدعين: an island is a world file (its map, built in creative) and a small card beside it (name, description, how it's
// played, published as, downloaded from). Playing one runs a fresh copy that isn't kept.
struct IslMeta { std::string id, name, desc, author, pub, net, mtitle, msub; char mode = 's'; int mcol = 0, mpos = 0; };   // mtitle…mpos: the island's own main menu
bool islRead(const std::string& dir, const std::string& id, IslMeta& m) {
  std::ifstream f(dir + id + ".txt", std::ios::binary); if (!f) return false; m = IslMeta(); m.id = id; std::string l;
  while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); const size_t sp = l.find(' '); const std::string k = l.substr(0, sp), v = sp == std::string::npos ? "" : l.substr(sp + 1);
    if (k == "name") m.name = v; else if (k == "desc") m.desc = v; else if (k == "author") m.author = v; else if (k == "pub") m.pub = v; else if (k == "net") m.net = v; else if (k == "mode") m.mode = v == "c" ? 'c' : 's'; else if (k == "mtitle") m.mtitle = v; else if (k == "msub") m.msub = v; else if (k == "mcol") m.mcol = std::atoi(v.c_str()) % 6; else if (k == "mpos") m.mpos = std::atoi(v.c_str()) % 3; }
  return true; }
void islWrite(const std::string& dir, const IslMeta& m) {
  auto one = [](std::string v) { for (char& c : v) if (c == '\n' || c == '\r') c = ' '; return v; };
  std::ofstream f(dir + m.id + ".txt", std::ios::binary); f << "name " << one(m.name) << "\ndesc " << one(m.desc) << "\nmode " << m.mode << "\n"; if (!m.author.empty()) f << "author " << one(m.author) << "\n"; if (!m.pub.empty()) f << "pub " << m.pub << "\n"; if (!m.net.empty()) f << "net " << m.net << "\n"; if (!m.mtitle.empty()) f << "mtitle " << one(m.mtitle) << "\n"; if (!m.msub.empty()) f << "msub " << one(m.msub) << "\n"; f << "mcol " << m.mcol << "\nmpos " << m.mpos << "\n"; }
// what a player of the island gets: its ground, its start point, every block placed (not the maker's things, place, or time)
std::string islPlayable(const std::string& sav, char mode) {
  std::istringstream is(sav); std::string l, o; bool first = true;
  while (std::getline(is, l)) { if (first) { first = false; if (l.rfind("BLOCKI-CPP", 0) != 0) return ""; o += l + "\n"; continue; }
    if (l.rfind("meta ", 0) == 0 && l.size() > 5) { l[5] = mode; o += l + "\n"; }
    else if (l.rfind("name ", 0) == 0 || l.rfind("seed ", 0) == 0 || l.rfind("cfg ", 0) == 0 || l.rfind("nsp ", 0) == 0 || l.rfind("rsp ", 0) == 0 || l.rfind("ear ", 0) == 0 || l.rfind("e ", 0) == 0) o += l + "\n"; }
  return o; }
std::string readAll(const std::string& f) { saveJoin(); std::ifstream in(f, std::ios::binary); if (!in) return ""; return std::string((std::istreambuf_iterator<char>(in)), {}); }
std::string islErr(const std::string& e) { return e == "signin" ? "سجّل دخولك في Premium Games أول" : e == "big" ? "الجزيرة كبيرة مرة، صغّرها" : e == "gone" ? "هذي الجزيرة انسحبت" : e == "nobridge" ? "افتح اللعبة من Premium Games عشان جزر اللاعبين" : "ما قدرت أوصل لجزر اللاعبين، تأكد من الإنترنت"; }
// the world's settings from a save (before its chunks are made)
bool readCfg(const std::string& file, WorldCfg& cfg) {
  saveJoin();
  std::ifstream f(file, std::ios::binary); if (!f) return false; std::string line; std::getline(f, line); if (line.rfind("BLOCKI-CPP", 0) != 0) return false; int n = 0;
  while (std::getline(f, line) && n++ < 12) {
    if (line.rfind("seed ", 0) == 0) std::sscanf(line.c_str() + 5, "%d %d", &cfg.seed, &cfg.genv);
    else if (line.rfind("cfg ", 0) == 0) std::sscanf(line.c_str() + 4, "%d %d %lf %lf %lf %lf %lf %lf", &cfg.genv, &cfg.biov, &cfg.bscale, &cfg.wsz, &cfg.spx, &cfg.spz, &cfg.gox, &cfg.goz);
    else if (line.rfind("nsp ", 0) == 0) cfg.natSpawn = std::atoi(line.c_str() + 4) != 0;
    else if (line.rfind("rsp ", 0) == 0) cfg.hasRs = std::sscanf(line.c_str() + 4, "%lf %lf", &cfg.rsx, &cfg.rsz) == 2;
    else if (line.rfind("ear ", 0) == 0) cfg.earthN = std::atoi(line.c_str() + 4); }
  return true;
}
bool loadGame(Play& play, bool& havePos) {
  saveJoin();
  havePos = false; std::ifstream f(savePath, std::ios::binary); if (!f) return false; std::string all((std::istreambuf_iterator<char>(f)), {});
  std::istringstream is(all); std::string line, rest; std::getline(is, line); if (line.rfind("BLOCKI-CPP", 0) != 0) return false;
  while (std::getline(is, line)) {
    if (line.rfind("player ", 0) == 0) { int fl = 0; if (std::sscanf(line.c_str() + 7, "%lf %lf %lf %lf %lf %d", &P.x, &P.y, &P.z, &P.yaw, &P.pitch, &fl) == 6) { P.fly = fl; P.smoothY = P.y; havePos = true; } }
    else if (line.rfind("e ", 0) == 0) { long long k; Chunks::Edit e{}; if (std::sscanf(line.c_str() + 2, "%lld %d %d %d %d %d %d %d %d", &k, &e.op, &e.x, &e.y, &e.z, &e.s, &e.m, &e.sy, &e.r) >= 7) W->edits()[(int64_t)k].push_back(e); }
    else if (line.rfind("name ", 0) == 0 || line.rfind("seed ", 0) == 0 || line.rfind("meta ", 0) == 0 || line.rfind("cfg ", 0) == 0 || line.rfind("nsp ", 0) == 0 || line.rfind("ear ", 0) == 0 || line.rfind("rsp ", 0) == 0) continue;
    else if (g_map && g_map->loadLine(line)) continue;
    else if (g_life && g_life->loadLine(line)) continue;
    else rest += line + "\n"; }
  play.loadFrom(rest); return true;
}
// the real Earth's land and sea (Natural Earth, 8192 x 4096, run lengths): for "الأرض" worlds
std::vector<uint8_t> earthBits() {
  static std::vector<uint8_t> bits; if (!bits.empty()) return bits;
  const std::string ef = pmsFile("world", "data/earth.rle"); std::ifstream f(ef.empty() ? dataDir + "/earth.rle" : ef, std::ios::binary); std::vector<uint8_t> d((std::istreambuf_iterator<char>(f)), {}); if (d.empty()) return bits;
  const int EW = 8192, EH = 4096; bits.assign((size_t)EW * EH / 8, 0); size_t p = 0;
  auto rd = [&]() { uint32_t v = 0; int sh = 0; uint8_t b; do { if (p >= d.size()) return v; b = d[p++]; v |= (uint32_t)(b & 127) << sh; sh += 7; } while (b & 128); return v; };
  for (int y = 0; y < EH; y++) { int x = 0, cur = 0; while (x < EW) { const int n = (int)rd(); if (n <= 0 && p >= d.size()) break; if (cur) for (int i = x; i < std::min(EW, x + n); i++) { const int64_t k = (int64_t)y * EW + i; bits[(size_t)(k >> 3)] |= (uint8_t)(1 << (k & 7)); } x += n; cur = 1 - cur; } }
  return bits;
}
int32_t seedOf(const std::string& t0) {   // the original's seedOf: empty = random, a number = itself, text = its hash
  std::string t = t0; while (!t.empty() && t.back() == ' ') t.pop_back(); while (!t.empty() && t.front() == ' ') t.erase(t.begin());
  if (t.empty()) { std::random_device rd; return (int32_t)(rd() % 1000000000u); }
  bool num = true; for (size_t i = 0; i < t.size(); i++) if (!(std::isdigit((unsigned char)t[i]) || (i == 0 && t[i] == '-'))) num = false;
  if (num && t.size() < 11) return (int32_t)std::atoll(t.c_str());
  uint32_t h = 0; for (char32_t c : pge::toU32(t)) h = (h ^ (uint32_t)c) * 16777619u; return (int32_t)h;
}
FILE* gLog = nullptr;   // log.txt in the player's folder: what happened (to find problems on any computer)
void logf(const char* fmt, ...) { if (!gLog) return; char b[600]; va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof b, fmt, a); va_end(a);
  std::time_t t = std::time(nullptr); char ts[32]; std::strftime(ts, sizeof ts, "%H:%M:%S", std::localtime(&t)); std::fprintf(gLog, "[%s] %s\n", ts, b); std::fflush(gLog); }
std::string slug() { char b[40]; std::snprintf(b, sizeof b, "w%llx", (unsigned long long)std::time(nullptr) * 1000ull + (unsigned long long)(SDL_GetTicks() % 1000)); return b; }
}  // namespace

#include "intro.inc"
#ifndef BLOCKI_VERSION
#define BLOCKI_VERSION "dev"
#endif
static glm::dvec3 g_menuCar(0); static float g_menuCarYaw = 0;
static const std::string g_version = BLOCKI_VERSION; static bool f3Info = false, f3Borders = false, f3Down = false, f3Used = false; constexpr double PI_D = 3.14159265358979;
int main(int argc, char** argv) {
  // where the data is: next to the program (data/) or the source tree
  { std::string exe = argv[0]; size_t s = exe.find_last_of("/\\"); std::string dir = s == std::string::npos ? "." : exe.substr(0, s);
    for (std::string d : {dir + "/data", dir + "/../data", dir + "/../../games/blocki-cpp/data", std::string("games/blocki-cpp/data")}) { std::ifstream f(d + "/cm.png", std::ios::binary); if (f) { dataDir = d; break; } } }
  int winW = 1280, winH = 720; bool windowed = false, fresh = false, menuTest = false; int backendArg = -1; std::string drive, modeArg, presetArg; int viewArg = 0;
  WorldCfg argCfg; argCfg.seed = 1; argCfg.genv = 5; argCfg.biov = 3; argCfg.wsz = 1000; argCfg.spx = argCfg.spz = 500;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--size") { std::sscanf(next().c_str(), "%dx%d", &winW, &winH); } else if (a == "--drive") drive = next();
    else if (a == "--earth") { const double la = std::atof(next().c_str()), lo = std::atof(next().c_str()); argCfg.earthN = 2; argCfg.natSpawn = true; argCfg.genv = 5; argCfg.wsz = eqe::width(); eqe::fwd(lo, la, argCfg.spx, argCfg.spz); }   // tests: the Earth world at a latitude/longitude
    else if (a == "--grl") { argCfg.genv = 4; argCfg.seed = 24680; argCfg.wsz = EARTH_W * EM_X; argCfg.spx = (46.6800 + 180) / 360 * EARTH_W * EM_X; argCfg.spz = (90 - 24.7090) / 180 * EARTH_H * EM_Y; argCfg.natSpawn = true; }   // tests: Grand Real Life (Riyadh)
    else if (a == "--seed") argCfg.seed = std::atoi(next().c_str()); else if (a == "--genv") argCfg.genv = genvFromName(next()); else if (a == "--biov") argCfg.biov = std::atoi(next().c_str());
    else if (a == "--windowed") windowed = true;
    else if (a == "--mode") modeArg = next();
    else if (a == "--save") savePath = next();
    else if (a == "--fresh") fresh = true;
    else if (a == "--menu") menuTest = true;
    else if (a == "--wsz") { argCfg.wsz = std::atof(next().c_str()); argCfg.spx = argCfg.spz = argCfg.wsz / 2; }   // tests: the world's size (spawn in the middle)
    else if (a == "--vulkan") backendArg = 1; else if (a == "--opengl") backendArg = 0;
    else if (a == "--preset") presetArg = next(); else if (a == "--view") viewArg = std::atoi(next().c_str());
  }
  std::vector<std::array<int, 8>> ores;
  { std::ifstream f(dataDir + "/ores.json"); std::string s((std::istreambuf_iterator<char>(f)), {}); std::array<int, 8> r{}; int k = 0; std::string num; bool in = false;
    for (char ch : s) { if ((ch >= '0' && ch <= '9') || ch == '-') { num += ch; in = true; } else if (in) { r[k++] = std::atoi(num.c_str()); num.clear(); in = false; if (k == 8) { ores.push_back(r); k = 0; } } } }
  auto withOres = [&](WorldCfg c) { c.seaV = 1; c.ores = ores; c.hasOres = !ores.empty(); if (c.genv == 3 || c.genv == 4 || c.earthN) c.ebits = earthBits(); return c; };
  // the player's folder: settings and worlds
  if (!drive.empty()) { if (!std::getenv("BLOCKI_INTRO")) g_intro.phase = 2; g_cartNoDl = !std::getenv("BLOCKI_CARTOON"); }   // tests: no boot, no download
  std::string prefDir; if (char* pp = SDL_GetPrefPath("Premium Studio", "BLOCK I C++")) { prefDir = pp; SDL_free(pp); }
  const std::string worldsDir = prefDir + "worlds/", settingsFile = prefDir + "settings.txt"; { std::error_code ec; std::filesystem::create_directories(worldsDir, ec); }
  // a world saved by 00.00.03 (one world, "world-<seed>.sav") joins the list
  { std::error_code ec; for (auto& e : std::filesystem::directory_iterator(prefDir, ec)) { const std::string n = e.path().filename().string(); if (n.rfind("world-", 0) == 0 && e.path().extension() == ".sav") std::filesystem::rename(e.path(), worldsDir + n, ec); } }
  trophiesInit(prefDir + "trophies.txt"); charLoad(prefDir + "character.txt"); charVoxLoad(prefDir + "character-vox.txt"); storyInit(prefDir + "story.txt");   // the 100 trophies follow the player across worlds
  gLog = std::fopen((prefDir + "log.txt").c_str(), "wb"); logf("BLOCK I C++ starts (data: %s)", dataDir.c_str());
  Settings set; const bool hadSettings = loadSettings(settingsFile, set);
  i18Load(dataDir); if (const char* L = std::getenv("BLOCKI_LANG")) set.lang = std::atoi(L); i18Set(set.lang);   // the languages (the original's I18)
  g_audioVol = {set.volMaster, set.volSfx, set.volMusic};
  if (!presetArg.empty()) set.preset = presetArg == "low" ? 0 : presetArg == "high" ? 2 : 1; if (viewArg) set.viewR = viewArg;
  // the window: Vulkan (ray tracing) when chosen and the computer has it, otherwise OpenGL
  pge::AppWindow AW; g_vulkan = (backendArg >= 0 ? backendArg : set.backend) == 1;
  if (g_vulkan && !pge::vkr::openWindow(AW.win, "BLOCK I", winW, winH, AW.dpi)) { logf("Vulkan could not start: OpenGL instead"); pge::vkr::closeWindow(AW.win); g_vulkan = false; }
  if (g_vulkan) logf("Vulkan: %s%s", pge::vkr::gpuName().c_str(), pge::vkr::rtSupported() ? " (ray tracing)" : " (no ray tracing)");
  if (!g_vulkan && !pge::openWindow(AW, "BLOCK I", winW, winH, false, false)) return 1;
  if (!windowed && drive.empty() && set.fullscreen) SDL_SetWindowFullscreen(AW.win, SDL_WINDOW_FULLSCREEN_DESKTOP);
  // the original's fonts: IBM Plex Sans Arabic for everything, Pixelify Sans (Latin) with Reem Kufi (Arabic) for titles
  pge::requestGameFont("body", {dataDir + "/fonts/IBMPlexSansArabic-600.ttf"}); pge::requestGameFont("display", {dataDir + "/fonts/PixelifySans-700.ttf", dataDir + "/fonts/ReemKufi-700.ttf"});
  pge::Renderer R; if (!g_vulkan) { R.init(); R.applyPreset(set.preset); }
  auto setVsync = [&](bool on) { if (g_vulkan) pge::vkr::setVsync(on); else SDL_GL_SetSwapInterval(on ? 1 : 0); };
  pge::Rpg rpg; auto gpuNow = [&]() { return g_vulkan ? pge::vkr::gpuMs() : rpg.gpuMs; }; rpg.s = set.rpg; if (!hadSettings && !g_vulkan && R.softwareGL()) rpg.s.mode = 4;
  g_devDir = prefDir + "dev/"; mobVoxLoad(prefDir + "dev/mobs/"); storyDevLoad();
  invLoad(prefDir); invApply(); ugcLoad(prefDir);   // the developer's inventions and the players' mods: before the pictures are made
  for (size_t i = 0; i < inventions().blocks.size(); i++) if (inventions().blocks[i].ore) ores.push_back({INV_B0 + (int)i, 0, 5, 6, -100, 40, 1, 0});
  std::vector<uint8_t> cutout; bool autumnNow = modOn("nat"); unsigned atlas = loadAtlas(dataDir + "/cm.png", cutout, 30, autumnNow);
  InvUI ui; ui.icons = loadIcons(dataDir + "/atlas.png");
  ui.figure = [](float yaw, float pitch, std::vector<InvUI::FigTri>& out) {   // the bag's picture of you: the game's own figure, its boxes as triangles
    out.clear(); if (!g_life) return; CpuPart cp; g_life->figureForBag(cp, yaw, pitch);
    for (size_t k = 0; k + 2 < cp.i.size(); k += 3) { InvUI::FigTri t; const VVert& v0 = cp.v[cp.i[k]];
      for (int j = 0; j < 3; j++) { const VVert& v = cp.v[cp.i[k + j]]; t.p[j * 3] = v.x; t.p[j * 3 + 1] = v.y; t.p[j * 3 + 2] = v.z; }
      t.col = (uint32_t)std::min(255, v0.r * 255 / 127) << 16 | (uint32_t)std::min(255, v0.g * 255 / 127) << 8 | (uint32_t)std::min(255, v0.b * 255 / 127);
      t.nx = v0.nx / 127.f; t.ny = v0.ny / 127.f; t.nz = v0.nz / 127.f; out.push_back(t); } };
  Menu menu; menu.icons = ui.icons; menu.iconFn = [&ui](ImDrawList* dl, int m, ImVec2 a, ImVec2 b) { ui.icon(dl, m, a, b); };
  { std::string lp; for (std::string d : {dataDir + "/../assets/rpg/rpg-logo.jpg", dataDir + "/../../../native/assets/rpg/rpg-logo.jpg", std::string("assets/rpg/rpg-logo.jpg")}) if (std::filesystem::exists(d)) { lp = d; break; }
    if (!lp.empty()) menu.logoRpg = loadIcons(lp, true); }
  // the menu's world behind the buttons (the original's menu world: seed 1, its spawn)
  WorldCfg menuCfg = withOres(argCfg); menuCfg.seed = 1; menuCfg.genv = 5; menuCfg.biov = 3;
  std::unique_ptr<Chunks> menuW, gameW; std::unique_ptr<Play> play; WorldCfg cfg = argCfg;
  enum State { ST_MENU, ST_LOADING, ST_GAME } state = ST_MENU;
  const bool autoStart = !drive.empty() && !menuTest;
  // وضع المطور: the menu's background the developer built (its blocks, as changes to the menu world) and its camera
  const std::string devBgFile = prefDir + "menu-bg.sav", devLayFile = prefDir + "menu-layout.txt";
  struct MenuCam { bool on = false; double x = 0, y = 0, z = 0, yaw = 0, pitch = 0; } menuCam, devCam, pageCam[5], devPageCam[5]; struct MenuChr { bool on = false; double x = 0, y = 0, z = 0, yaw = 0; } menuChr, devChr;   // pageCam: each menu page's own view (the original's DEV.cams: settings, worlds, my character, how to play)
  glm::ivec3 studioO{0}; int studioPend = 0;   // the studio: where the design stands · 1 put it there (a new studio) · 2 clear it and put the saved one back
  bool devPreview = false, devBack = false; int charSeedPend = 0; glm::ivec3 charO(0); std::string charKey, charKeyName;   // charKey: building a creature's model (mobVoxes), empty: your character   // the character studio: build the default figure once the ground is there · its origin (cells)
  auto menuMake = [&]() {
    menuW = std::make_unique<Chunks>(menuCfg); menuW->setAtlas(atlas, 30, cutout); menuCam = MenuCam(); menuChr = MenuChr(); for (auto& pc : pageCam) pc = MenuCam(); menu.devHasLayout = false;
    std::ifstream f(devLayFile, std::ios::binary); std::string l;
    while (std::getline(f, l)) {
      if (l.rfind("cam ", 0) == 0) menuCam.on = std::sscanf(l.c_str() + 4, "%lf %lf %lf %lf %lf", &menuCam.x, &menuCam.y, &menuCam.z, &menuCam.yaw, &menuCam.pitch) == 5;
      if (l.rfind("chr ", 0) == 0) menuChr.on = std::sscanf(l.c_str() + 4, "%lf %lf %lf %lf", &menuChr.x, &menuChr.y, &menuChr.z, &menuChr.yaw) == 4;
      if (l.rfind("camp ", 0) == 0) { int k = 0; MenuCam m; if (std::sscanf(l.c_str() + 5, "%d %lf %lf %lf %lf %lf", &k, &m.x, &m.y, &m.z, &m.yaw, &m.pitch) == 6 && k >= 1 && k < 5) { m.on = true; pageCam[k] = m; } }
      else if (l.rfind("e ", 0) == 0) { long long k; Chunks::Edit e{}; if (std::sscanf(l.c_str() + 2, "%lld %d %d %d %d %d %d %d %d", &k, &e.op, &e.x, &e.y, &e.z, &e.s, &e.m, &e.sy, &e.r) >= 7) menuW->edits()[(int64_t)k].push_back(e); } }
    menu.devHasLayout = menuCam.on || !menuW->edits().empty(); };
  if (!autoStart) menuMake();
  bool locked = false, spawned = false, havePos = false, pauseOpen = false, buildOpen = false; static int dummySel = 0; int* hotp = &dummySel;
  const int HOTBAR[9] = {1, 2, 3, 4, 5, 8, 9, 6, 13};
  double saveT = 0; std::string lastSave;
  std::unique_ptr<FarLand> farW; const Chunks* farOwner = nullptr;
  std::vector<uint8_t> atlasPx; int atlasW = 0, atlasH = 0;   // the blocks' pictures (the far view's colours)
  { int n = 0; if (unsigned char* px = stbi_load((dataDir + "/cm.png").c_str(), &atlasW, &atlasH, &n, 4)) { atlasPx.assign(px, px + (size_t)atlasW * atlasH * 4); stbi_image_free(px); } }
  // the map's colour of each block picture: the average of its opaque pixels (30 x 30 tiles)
  std::vector<std::array<float, 3>> tileCol(900, {128, 128, 128});
  if (!atlasPx.empty()) { const int ts = atlasW / 30; for (int t = 0; t < 900; t++) { double a[3] = {0, 0, 0}; int n = 0; const int ox = (t % 30) * ts, oy = (t / 30) * ts;
      for (int y = 0; y < ts; y += 2) for (int x = 0; x < ts; x += 2) { const uint8_t* p = &atlasPx[((size_t)(oy + y) * atlasW + ox + x) * 4]; if (p[3] < 128) continue; a[0] += p[0]; a[1] += p[1]; a[2] += p[2]; n++; }
      if (n) tileCol[t] = {(float)(a[0] / n), (float)(a[1] / n), (float)(a[2] / n)}; } }
  g_texMake = [](const uint8_t* px, int w, int h) -> uint64_t { if (g_vulkan) return (uint64_t)pge::vkr::uiTexture(px, w, h, false);
      unsigned t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); return t; };
  g_texUpd = [](uint64_t id, const uint8_t* px, int w, int h) { if (g_vulkan) { pge::vkr::uiTextureUpdate((ImTextureID)id, px, w, h); return; }
      glBindTexture(GL_TEXTURE_2D, (unsigned)id); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); };
  g_map = std::make_unique<WorldMap>(
    [](const uint8_t* px, int w, int h) -> uint64_t { if (g_vulkan) return (uint64_t)pge::vkr::uiTexture(px, w, h, false);
      unsigned t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); return t; },
    [](uint64_t id, const uint8_t* px, int w, int h) { if (g_vulkan) { pge::vkr::uiTextureUpdate((ImTextureID)id, px, w, h); return; }
      glBindTexture(GL_TEXTURE_2D, (unsigned)id); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); }, tileCol);
  pmsInit(dataDir + "/..", dataDir);   // the game's parts (PMS): what is downloaded
  bool countriesIn = false; auto countriesLoad = [&]() { if (countriesIn || !g_map) return; const std::string f = pmsFile("world", "data/countries.bin"); if (f.empty()) return; g_map->loadCountries(f); countriesIn = true; }; countriesLoad();
  if (g_map) g_map->setAlias([](uint64_t id) -> uint64_t { return g_vulkan ? (uint64_t)pge::vkr::uiTextureAlias((ImTextureID)id, true) : id; });
  glm::vec4 ripples[8] = {}; glm::dvec2 ripplesW[8] = {}; int ripN = 0; double rippleT = 0; bool wasInWater = false;
  // the saves of BLOCK STORY MODE and of the official islands are theirs (in their own menus), not in اللعب: their own folders
  const std::string storyDir = prefDir + "story/", offDir = prefDir + "islands/official/";
  { std::error_code ec; std::filesystem::create_directories(storyDir, ec); std::filesystem::create_directories(offDir, ec);
    for (auto& w : listWorlds(worldsDir)) { const bool st = w.name.rfind("القصة · ", 0) == 0, off = w.name == "ZOMBIE ROUND" || w.name == "مدينتي"; if (!st && !off) continue;   // from before: moved once
      const std::string to = (st ? storyDir : offDir) + std::filesystem::path(w.file).filename().string();
      for (const char* ext : {"", ".jm", ".lod"}) { std::error_code e2; if (std::filesystem::exists(w.file + ext, e2)) std::filesystem::rename(w.file + ext, to + ext, e2); } } }
  std::string createFile;   // a new world that isn't one of yours in اللعب (a story chapter, an island) goes in its own folder
  auto refreshStory = [&]() { menu.storySaves.clear(); for (auto& w : listWorlds(storyDir)) for (int ch = 0; ch < stN(); ch++) if (w.name == "القصة · " + storyChapterName(ch)) menu.storySaves.push_back({ch, w.played}); };
  auto refreshWorlds = [&]() { saveJoin(); menu.worlds = listWorlds(worldsDir); refreshStory(); };
  refreshWorlds();
  auto applySettings = [&]() { g_audioVol = {set.volMaster, set.volSfx, set.volMusic}; if (!g_vulkan) R.applyPreset(set.preset); rpg.s = set.rpg; const bool full = SDL_GetWindowFlags(AW.win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
    if (drive.empty() && full != set.fullscreen) SDL_SetWindowFullscreen(AW.win, set.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); saveSettings(settingsFile, set); };
  // starting a world: its chunks, the player's things from its save, then the loading screen until the ground is there
  auto startWorld = [&](const WorldCfg& c, const std::string& file, bool fromSave) {
    g_extraHit = nullptr; g_life.reset(); play.reset(); gameW.reset(); cfg = withOres(c); savePath = file; spawned = false; havePos = false; P = Player(); if (g_map) g_map->start(cfg, file);
    gameW = std::make_unique<Chunks>(cfg); gameW->setAtlas(atlas, 30, cutout); W = gameW.get();
    gameW->onEdit = [](const Chunks::Edit& e) { jrnAdd(e); if (g_net.role == Net::NONE || (g_net.role == Net::CLIENT && !g_netWorld)) return; char b[120]; std::snprintf(b, sizeof b, "e %d %d %d %d %d %d %d %d", e.op, e.x, e.y, e.z, e.s, e.m, e.sy, e.r); g_net.sendAll(b); };
    play = std::make_unique<Play>(*gameW); g_life = std::make_unique<Life>(*gameW, *play); g_pkSta = [&](float n) { if (!g_life || !play || play->mode != Mode::Survival) return true; if (g_life->sta < n) return false; g_life->sta -= n; return true; }; g_pkSnd = [&](const char* s, float v, float p) { if (g_life) g_life->sound(s, nullptr, v, p); }; PK = Parkour(); g_ph = PH; hotp = &play->inv.sel; g_life->iconFn = [&ui](ImDrawList* dl, int m, ImVec2 a, ImVec2 b) { ui.icon(dl, m, a, b); }; { blocki::Life* lp = g_life.get(); const bool grl = cfg.genv == 4; play->guard = [lp, grl](int x, int z) { return grl || lp->sgProtected(x, z); }; if (grl) play->guardMsg = "الخريطة ثابتة: ما فيها كسر ولا بناء"; g_extraHit = [lp](double a, double b, double c, double d, double e, double f) { return lp->grlHit(a, b, c, d, e, f); }; }
    bool loaded = false; if (fromSave && !fresh) { loaded = loadGame(*play, havePos); WorldInfo wi; if (readWorldInfo(file, wi)) curInfo = wi; }
    if (c.genv == G_ZC && file != g_devDir + "zc.sav" && !g_devDir.empty()) {   // the developer's (or the official) town, into this island's chunks the player hasn't changed himself
      std::ifstream dz(g_devDir + "zc.sav"); std::string l; int added = 0; auto& E = gameW->edits(); std::set<int64_t> mine; for (auto& [k, v] : E) if (!v.empty()) mine.insert(k);
      while (std::getline(dz, l)) { if (l.rfind("e ", 0) != 0) continue; long long k; Chunks::Edit e{}; if (std::sscanf(l.c_str() + 2, "%lld %d %d %d %d %d %d %d %d", &k, &e.op, &e.x, &e.y, &e.z, &e.s, &e.m, &e.sy, &e.r) >= 7 && !mine.count((int64_t)k)) { E[(int64_t)k].push_back(e); added++; } }
      if (added) logf("zc town: %d edits", added); }
    { int rec = 0; if (fromSave && !fresh) { std::FILE* j0 = g_jrn; g_jrn = nullptr; rec = jrnReplay(*gameW, file); g_jrn = j0; } jrnOpen(file); if (rec > 0) { play->toast = "رجّعنا آخر تعديلاتك بعد ما انقفلت اللعبة فجأة"; play->toastT = 4; logf("journal: %d edits back", rec); } }
    if (!modeArg.empty()) play->mode = modeArg == "survival" ? Mode::Survival : Mode::Creative; else if (!loaded) play->mode = curInfo.mode == 'c' ? Mode::Creative : Mode::Survival;
    if (!loaded && play->mode == Mode::Creative) for (int i = 0; i < 9; i++) { play->inv.hot[i] = HOTBAR[i]; play->inv.hn[i] = 1; }
    if (!loaded && play->mode == Mode::Survival) { int kn = 0; for (auto& [id, n] : ugcKit()) { play->inv.add(play->mode, id, n); kn++; } if (kn) play->toast = "وصلت حقيبة البداية من موداتك"; }   // the players' mods: a new survival world's starting bag
    logf("world starts: %s seed %d genv %d file %s (from save %d, loaded %d)", curInfo.name.c_str(), cfg.seed, cfg.genv, file.c_str(), fromSave, loaded);
    state = ST_LOADING; locked = false; pauseOpen = false; menu.inGame = true; menu.scr = Menu::PAUSE; SDL_SetRelativeMouseMode(SDL_FALSE); saveT = 0; lastSave.clear(); };
  auto netClose = [&]() {   // leaving a world: a host tells the others, a player lets go of the host
    g_srv = SrvRun(); menu.srvOn = -1; g_mig.on = false; g_hr.clear();
    if (g_net.role == Net::HOST) { g_net.sendAll("bye صاحب اللعبة قفلها"); std::vector<NetMsg> m; std::vector<NetEvent> ev; g_net.poll(m, ev); }
    g_net.stop(); g_netWorld = false; menu.netRole = 0; menu.netBusy = false; if (g_life) g_life->remotes.clear(); };
  bool islBack = false; std::function<void()> islRefresh; int storyBack = -1;
  // an island's own main menu over its world (0 ZOMBIE ROUND · 1 مدينتي · 2 a player's island), before you play it
  struct Home { bool on = false; int kind = 0; HomeSpec spec; std::string islId; } home; bool cityWorld = false;
  auto leaveWorld = [&]() { const bool toIsl = islBack || !menu.islEditing.empty(); islBack = false; const int toPart = storyBack; storyBack = -1; home.on = false; cityWorld = false; menu.islEditing.clear(); netClose(); menu.inIsland = false; if (play && spawned) { play->closeStation(); saveGame(cfg, *play); } if (g_map) { g_map->saveExplored(true); g_map->stop(); g_map->closeMap(); } g_extraHit = nullptr; g_life.reset(); play.reset(); gameW.reset(); hotp = &dummySel; W = menuW.get(); state = ST_MENU; locked = false; pauseOpen = false; SDL_SetRelativeMouseMode(SDL_FALSE);
    if (!menuW) menuMake(); W = menuW.get(); menu.devEditing.clear(); devPreview = false; g_hideHud = false; if (devBack) { devBack = false; menu.go(Menu::DEV); return; } menu.inGame = false; menu.go(Menu::MAIN); refreshWorlds(); if (toIsl) { if (islRefresh) islRefresh(); menu.go(Menu::ISL); } else if (toPart >= 0) { menu.stPart = toPart; menu.go(Menu::STP); } };
  bool running = true;
  MenuHooks hooks;
  hooks.quit = [&]() { running = false; };
  hooks.trophies = [&]() { if (g_life) { g_life->troOpen = true; g_life->troScroll = 0; } pauseOpen = false; locked = false; SDL_SetRelativeMouseMode(SDL_FALSE); };
  hooks.resume = [&]() { pauseOpen = false; locked = drive.empty() && !(g_life && g_life->cityOn); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); };
  hooks.saveExit = [&]() { leaveWorld(); };
  auto logoLoad = [&]() {   // the developer's drawn logo (the main menu) and icon (the window)
    menu.devDir = g_devDir; menu.dataDir = dataDir; menu.logoArt = PixArt(); pixLoad(g_devDir + "logo.txt", menu.logoArt);
    PixArt ic; if (!pixLoad(g_devDir + "icon.txt", ic)) ic = pixIconDefault(dataDir);
    if (ic.w > 0 && AW.win) { std::vector<uint32_t> px(ic.px); if (SDL_Surface* sf = SDL_CreateRGBSurfaceFrom(px.data(), ic.w, ic.h, 32, ic.w * 4, 0x00ff0000, 0x0000ff00, 0x000000ff, 0xff000000)) { SDL_SetWindowIcon(AW.win, sf); SDL_FreeSurface(sf); } } };
  logoLoad();
  menu.hasMobVox = [](const std::string& k) { return mobVoxes().count(k) > 0; }; menu.rvmNames = []() { return rvmNames(); }; menu.rvmHasOv = [](const std::string& n) { return rvmHasOv(n); };
  // the developer's edits as one pack («BLOCKI-DEV-EDITS»): everything under dev/ (not the studio's worlds), the menu's background, the character
  auto devPack = [&](int& n) { namespace fs = std::filesystem; std::error_code ec; std::ostringstream o; o << "BLOCKI-DEV-EDITS 1\n"; n = 0; std::vector<std::string> files;
    for (auto it = fs::recursive_directory_iterator(prefDir + "dev", ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) { if (!it->is_regular_file()) continue; const std::string p = it->path().string(); if (p.find("studio-") != std::string::npos || p.find("-build-") != std::string::npos) continue; files.push_back(p); }
    std::sort(files.begin(), files.end()); for (const std::string& f : {devLayFile, prefDir + "character-vox.txt"}) if (fs::exists(f, ec)) files.push_back(f);
    for (auto& p : files) { std::ifstream i(p, std::ios::binary); std::string s((std::istreambuf_iterator<char>(i)), {}); std::string rel = p.substr(prefDir.size()); std::replace(rel.begin(), rel.end(), '\\', '/'); o << "@@ " << rel << ' ' << s.size() << '\n' << s << '\n'; n++; }
    return o.str(); };
  // a pack into the game's folder. layered (the official version): a file the developer changed since the official one wrote it stays theirs, and an official file that
  // went away goes too (if untouched); official/manifest.txt remembers what it wrote (path and hash). -1: not a pack
  auto devUnpack = [&](const std::string& t, bool layered) -> int { namespace fs = std::filesystem; std::error_code ec; std::istringstream i(t); std::string head, l; if (!std::getline(i, head) || head.rfind("BLOCKI-DEV-EDITS", 0) != 0) return -1;
    auto hashOf = [](const std::string& s) { char b[24]; std::snprintf(b, sizeof b, "%016llx", (unsigned long long)std::hash<std::string>()(s)); return std::string(b); };
    auto readF = [](const std::string& p, std::string& s) { std::ifstream f(p, std::ios::binary); if (!f) return false; s.assign((std::istreambuf_iterator<char>(f)), {}); return true; };
    const std::string man = prefDir + "official/manifest.txt"; std::map<std::string, std::string> old, now; if (layered) { std::ifstream m(man); std::string h, r; while (m >> h && std::getline(m >> std::ws, r)) old[r] = h; }
    int n = 0; while (std::getline(i, l)) { if (l.rfind("@@ ", 0) != 0) continue; const size_t sp = l.rfind(' '); const std::string rel = l.substr(3, sp - 3); const size_t sz = (size_t)std::atoll(l.c_str() + sp + 1);
      if (rel.find("..") != std::string::npos || rel.empty() || rel[0] == '/' || rel.find(':') != std::string::npos || sz > 64u * 1024 * 1024) break; std::string s(sz, '\0'); i.read(&s[0], (std::streamsize)sz); i.get();
      const std::string p = prefDir + rel; if (layered) { now[rel] = hashOf(s); std::string cur; if (readF(p, cur) && cur != s && (!old.count(rel) || hashOf(cur) != old[rel])) continue; }   // the developer's own version stays
      fs::create_directories(fs::path(p).parent_path(), ec); std::ofstream o(p, std::ios::binary); o << s; n++; }
    if (layered) { for (auto& [rel, h] : old) if (!now.count(rel)) { std::string cur; if (readF(prefDir + rel, cur) && hashOf(cur) == h) { fs::remove(prefDir + rel, ec); n++; } }
      fs::create_directories(prefDir + "official", ec); std::ofstream m(man); for (auto& [rel, h] : now) m << h << ' ' << rel << '\n'; }
    return n; };
  hooks.dev = [&](const std::string& op) {   // وضع المطور
    if (op == "export") { std::ofstream o(prefDir + "blockfall-dev-edits.txt", std::ios::binary); int n = 0; o << devPack(n);   // the developer's edits in one file (the original's blockfall-dev-edits.json)
      menu.devStatus = "انحفظ الملف: blockfall-dev-edits.txt (" + std::to_string(n) + " ملف) في مجلد اللعبة"; logf("dev export %d files", n); return; }
    if (op == "import") { std::ifstream i(prefDir + "blockfall-dev-edits.txt", std::ios::binary); const std::string t((std::istreambuf_iterator<char>(i)), {}); const int n = devUnpack(t, false);
      if (n < 0) { menu.devStatus = "هذا مو ملف تعديلات المطور (حطه في مجلد اللعبة باسم blockfall-dev-edits.txt)"; return; } hooks.dev("reload"); menu.devStatus = "انضافت التعديلات (" + std::to_string(n) + " ملف)"; return; }
    if (op == "reload") {   // the edits' files changed under the game (an import, the official version): into the game again, no restart
      namespace fs = std::filesystem; std::error_code ec; invLoad(prefDir); hooks.dev("inv"); storyDevLoad(); logoLoad(); charVoxLoad(prefDir + "character-vox.txt"); mobVoxLoad(prefDir + "dev/mobs/"); rvmOvReset();
      if (g_life) { g_life->dgReload(); g_life->held_.clear(); } menuW.reset(); menu.devHasLayout = fs::exists(devLayFile, ec); return; }
    if (op == "logo") { logoLoad(); return; }
    if (op == "inv") {   // the inventions changed: into the tables, the blocks' pictures repainted (no restart)
      invApply(); const unsigned old = atlas; atlas = loadAtlas(dataDir + "/cm.png", cutout, 30, autumnNow); if (!g_vulkan && old && old != atlas) glDeleteTextures(1, &old);
      if (gameW) gameW->setAtlas(atlas, 30, cutout); if (menuW) menuW->setAtlas(atlas, 30, cutout); ui.icons = loadIcons(dataDir + "/atlas.png"); menu.icons = ui.icons; logf("dev: inventions %d blocks, %d creatures", (int)inventions().blocks.size(), (int)inventions().mobs.size()); return; }
    if (op == "zc") {   // مدينة الزومبي: the developer builds the town on a creative copy of the island; every player's island gets it where they haven't built themselves
      menu.devStatus.clear(); const std::string file = g_devDir + "zc.sav"; { std::error_code ec; std::filesystem::create_directories(g_devDir, ec); } WorldCfg c = argCfg;
      if (readCfg(file, c)) { curInfo = WorldInfo(); curInfo.name = "تعديل مدينة الزومبي"; curInfo.mode = 'c'; startWorld(c, file, true); }
      else { NewWorld n; n.name = "تعديل مدينة الزومبي"; n.seedText = "zc"; n.mode = 'c'; n.shape = 5; n.size = 0; createFile = file; hooks.create(n); }
      if (play) play->mode = Mode::Creative; menu.inIsland = false; menu.devEditing = op; devPreview = false; return; }
    if (op == "menu" || op == "zr") {
      menu.devStatus.clear(); std::string file; WorldCfg c = menuCfg; bool exists = false;
      if (op == "menu") { file = devBgFile; exists = readCfg(file, c); curInfo = WorldInfo(); curInfo.name = "خلفية القائمة"; curInfo.mode = 'c'; startWorld(c, file, exists); devChr = menuChr; for (int k = 0; k < 5; k++) devPageCam[k] = pageCam[k]; devCam = menuCam; }
      else { if (!pmsHas("isl-zombie")) { menu.devStatus = "ZOMBIE ROUND مو محمّلة: حمّلها من المحتوى"; return; }
        bool found = false; for (auto& w : listWorlds(offDir)) if (w.name == "ZOMBIE ROUND") { WorldCfg c2 = argCfg; c2.seed = w.seed; c2.genv = w.genv; readCfg(w.file, c2); curInfo = w; curInfo.mode = 'c'; startWorld(c2, w.file, true); found = true; break; }
        if (!found) { NewWorld n; n.name = "ZOMBIE ROUND"; n.seedText = "zombie-round"; n.mode = 'c'; n.shape = 1; n.size = 0; createFile = offDir + slug() + ".sav"; hooks.create(n); } }
      if (play) play->mode = Mode::Creative; if (g_life) g_life->zrPending = false; menu.inIsland = false; menu.devEditing = op; devPreview = false; return; }
    if (op.rfind("studio:", 0) == 0 || op.rfind("studioreset:", 0) == 0) {   // the studio: a ready-made vehicle / a dungeon / the Stargate, built in a flat world to change and save
      const bool reset = op[6] == 'r'; const std::string id = op.substr(op.find(':') + 1); const bool veh = id == "roadster" || id == "raptor";
      const bool wpn = id.rfind("wpn:", 0) == 0;
      if (reset) { bool ok = false; if (g_life) ok = wpn ? g_life->wpnStudioReset(id.substr(4)) : veh ? g_life->vehStudioReset(id == "roadster") : g_life->dgStudioReset(id);
        else if (!wpn) { std::error_code ec; ok = std::filesystem::remove(prefDir + "dev/" + (veh ? "vehicles/" : "dungeons/") + id + ".txt", ec); }
        menu.devStatus = ok ? "رجع لتصميمه الأصلي" : "هذا أصلًا على تصميمه الأصلي"; return; }
      menu.devStatus.clear(); std::string idf; for (unsigned char ch : id) { char b[4]; if (std::isalnum(ch)) idf += (char)ch; else { std::snprintf(b, sizeof b, "%02x", ch); idf += b; } } const std::string file = prefDir + "dev/studio-" + idf + ".sav"; { std::error_code ec; std::filesystem::create_directories(prefDir + "dev", ec); }
      WorldCfg c = argCfg; c.seed = 4243; c.genv = genvFromName("flat1"); c.wsz = 1000; c.spx = c.spz = 500.5; const bool exists = readCfg(file, c);
      curInfo = WorldInfo(); curInfo.name = "الاستوديو"; curInfo.mode = 'c'; startWorld(c, file, exists);
      if (play) play->mode = Mode::Creative; if (g_life) g_life->zrPending = false; menu.inIsland = false; menu.devEditing = "studio:" + id; devPreview = false;
      studioO = glm::ivec3((int)std::floor(c.spx / C / 5) * 5 - 20, 0, (int)std::floor(c.spz / C / 5) * 5 - 60); studioPend = exists ? 0 : 1;
      if (exists) { std::ifstream of(file + ".o"); if (!(of >> studioO.x >> studioO.y >> studioO.z)) studioPend = 3; } return; }
    if (op.rfind("mobvoxreset:", 0) == 0) { const std::string key = op.substr(12); menu.devStatus = mobVoxReset(key) ? "رجع لشكله الأصلي" : "هذا أصلًا على شكله الأصلي"; return; }
    if (op == "char" || op.rfind("charm:", 0) == 0) {   // «ابنِ شخصيتك» (or a creature's model): a flat studio; the default figure stands there the first time, in its coloured bounds
      charKey.clear(); charKeyName.clear(); if (op != "char") { const std::string rest = op.substr(6); const size_t bar = rest.find('|'); charKey = rest.substr(0, bar); charKeyName = bar == std::string::npos ? rest : rest.substr(bar + 1); }
      std::string kf; for (unsigned char ch : charKey) { char b[4]; if (std::isalnum(ch)) kf += (char)ch; else { std::snprintf(b, sizeof b, "%02x", ch); kf += b; } }
      menu.devStatus.clear(); const std::string file = charKey.empty() ? prefDir + "char-build.sav" : prefDir + "dev/mob-build-" + kf + ".sav"; { std::error_code ec; std::filesystem::create_directories(prefDir + "dev", ec); } WorldCfg c = argCfg; c.seed = 4242; c.genv = genvFromName("flat1"); c.wsz = 1000; c.spx = c.spz = 500.5;
      const bool exists = readCfg(file, c); curInfo = WorldInfo(); curInfo.name = charKey.empty() ? "مصمم الشخصية" : "شكل " + charKeyName; curInfo.mode = 'c'; startWorld(c, file, exists);
      if (play) play->mode = Mode::Creative; if (g_life) g_life->zrPending = false; menu.inIsland = false; menu.devEditing = "char"; devPreview = false;
      charO = glm::ivec3((int)std::floor(c.spx / C), 0, (int)std::floor(c.spz / C) + 40); charSeedPend = exists ? 1 : 2; return; }
    if (op == "reset") { saveJoin(); std::error_code ec; for (const std::string& f : {devLayFile, devBgFile, devBgFile + ".jm", devBgFile + ".lod"}) std::filesystem::remove(f, ec);
      if (state == ST_MENU) { W = nullptr; menuW.reset(); menuMake(); W = menuW.get(); } else menuW.reset(); menu.devStatus = "رجعت الخلفية الافتراضية"; return; }
    if (!play) return;
    static const char* PGN[5] = {"القائمة الرئيسية", "الإعدادات", "العوالم والشبكة", "شخصيتي", "طريقة اللعب"};
    if (op == "pin") { MenuCam& d = menu.devPage > 0 ? devPageCam[std::clamp(menu.devPage, 1, 4)] : devCam; d.on = true; d.x = P.x; d.y = P.smoothY + EYE; d.z = P.z; d.yaw = P.yaw; d.pitch = P.pitch;
      menu.devStatus = std::string("ثبّتنا خلفية «") + PGN[std::clamp(menu.devPage, 0, 4)] + "» هنا، اضغط «احفظ الخلفية» عشان تنحفظ"; }
    else if (op == "chrspot") {   // «شخصيتي»: the character stands where you stand, the page looks at it from 2.6 m in front
      devChr.on = true; devChr.x = P.x; devChr.y = P.y; devChr.z = P.z; devChr.yaw = P.yaw + 3.14159265; const double fx = -std::sin(P.yaw), fz = -std::cos(P.yaw);
      MenuCam& q = devPageCam[3]; q.on = true; q.x = P.x + fx * 2.6 - fz * .9; q.y = P.y + 1.25; q.z = P.z + fz * 2.6 + fx * .9; q.yaw = std::atan2((q.x - (P.x - fz * .5)), (q.z - (P.z + fx * .5))); q.pitch = -.12;
      menu.devStatus = "شخصيتك بتوقف هنا (مكانك الحين)، اضغط «احفظ الخلفية» عشان تنحفظ"; }
    else if (op == "pagedef") { if (menu.devPage == 3) devChr = MenuChr(); if (menu.devPage > 0) devPageCam[std::clamp(menu.devPage, 1, 4)] = MenuCam(); else devCam = MenuCam(); menu.devStatus = std::string("رجعت خلفية «") + PGN[std::clamp(menu.devPage, 0, 4)] + "» للافتراضي، اضغط «احفظ الخلفية» عشان تنحفظ"; }
    else if (op == "preview") { devPreview = true; g_hideHud = true; hooks.resume(); }
    else if (op == "save") {
      saveGame(cfg, *play); saveJoin(); std::string o = "BLOCKI-MENU 1\n"; char b[200];
      const MenuCam& mc = devCam.on ? devCam : menuCam; if (mc.on) { std::snprintf(b, sizeof b, "cam %.4f %.4f %.4f %.5f %.5f\n", mc.x, mc.y, mc.z, mc.yaw, mc.pitch); o += b; }
      if (devChr.on) { std::snprintf(b, sizeof b, "chr %.4f %.4f %.4f %.5f\n", devChr.x, devChr.y, devChr.z, devChr.yaw); o += b; }
      for (int k = 1; k < 5; k++) if (devPageCam[k].on) { const MenuCam& q = devPageCam[k]; std::snprintf(b, sizeof b, "camp %d %.4f %.4f %.4f %.5f %.5f\n", k, q.x, q.y, q.z, q.yaw, q.pitch); o += b; }
      int n = 0; for (auto& [k, v] : W->edits()) for (auto& e : v) { if (std::hypot((e.x + e.s * .5) * C - menuCfg.spx, (e.z + e.s * .5) * C - menuCfg.spz) > 90) continue;
        std::snprintf(b, sizeof b, "e %lld %d %d %d %d %d %d %d %d\n", (long long)k, e.op, e.x, e.y, e.z, e.s, e.m, e.sy, e.r); o += b; n++; }
      { std::ofstream f(devLayFile + ".tmp", std::ios::binary); f << o; } std::error_code ec; std::filesystem::remove(devLayFile, ec); std::filesystem::rename(devLayFile + ".tmp", devLayFile, ec);
      menuW.reset(); menu.devHasLayout = true; menu.devStatus = "انحفظت خلفية القائمة · " + std::to_string(n) + " تعديل" + (mc.on ? " والكاميرا" : ""); }
    else if (op == "charsave") {   // the blocks inside the bounds become your character (a quarter of their size)
      saveGame(cfg, *play); std::vector<CharVox> out;
      for (const Chunk* ch : W->loaded()) for (size_t i = 1; i < ch->b.size(); i++) { const Block& b = ch->b[i]; if (b.s <= 0 || b.m <= 0 || b.m >= NMATS || MATS[b.m].k != 0) continue;
        const int x = b.x - charO.x, y = b.y - charO.y, z = b.z - charO.z; if (x < -24 || x > 24 || z < -24 || z > 24 || y < 0 || y > 60) continue;
        const auto& tc = tileCol[std::clamp((int)MATS[b.m].t1, 0, 899)]; const uint32_t col = ((uint32_t)tc[0] << 16) | ((uint32_t)tc[1] << 8) | (uint32_t)tc[2];
        out.push_back({charVoxPart(x + b.s * .5, y + b.s * .5), x, y, z, b.s, col}); }
      if (out.empty()) { menu.devStatus = "ما فيه قطع، ابنِ داخل الحدود الملونة"; return; }
      if (!charKey.empty()) { std::vector<MobVox> mv; for (auto& v : out) { int bm = 4; if (const Block* b = W->blockAt(charO.x + v.x, charO.y + v.y, charO.z + v.z)) bm = b->m; mv.push_back({v, bm}); }
        mobVoxes()[charKey] = mv; mobVoxSave(charKey); menu.devStatus = "انحفظ شكل «" + charKeyName + "» · " + std::to_string(mv.size()) + " قطعة"; return; }
      charVox() = out; charVoxOn() = true; charVoxSave(); menu.devStatus = "انحفظت شخصيتك · " + std::to_string(out.size()) + " قطعة"; }
    else if (op == "studiosave" && g_life && menu.devEditing.rfind("studio:", 0) == 0) { const std::string id = menu.devEditing.substr(7); const bool veh = id == "roadster" || id == "raptor"; saveGame(cfg, *play);
      const bool wpn = id.rfind("wpn:", 0) == 0; const int n = wpn ? g_life->wpnStudioSave(id.substr(4), studioO) : veh ? g_life->vehStudioSave(id == "roadster", studioO) : g_life->dgStudioSave(id, studioO);
      if (wpn) { menu.devStatus = n ? "انحفظ شكل السلاح · " + std::to_string(n) + " مكعب" : std::string("ما فيه بلوكات، ابنِ السلاح أول"); return; }
      menu.devStatus = n ? std::string(veh ? "انحفظت المركبة · " : "انحفظ التصميم · ") + std::to_string(n) + " قطعة" : std::string(veh ? "ما فيه بلوكات فوق الأرض، ابنِ المركبة أول" : "ما فيه بلوكات فوق الأرض، ابنِ شي أول"); }
    else if (op == "studionew" && g_life && menu.devEditing.rfind("studio:", 0) == 0) { studioPend = 2; menu.devStatus = "رجع لتصميم البداية"; }
    else if (op == "charnew") { charSeedPend = 3; menu.devStatus = "رجعت الشخصية الأولى"; }
    else if (op == "zcsave" && menu.devEditing == "zc") { saveGame(cfg, *play); saveJoin(); int n = 0; { std::ifstream f(g_devDir + "zc.sav"); std::string l; while (std::getline(f, l)) n += l.rfind("e ", 0) == 0; }
      menu.devStatus = "انحفظت خريطة مدينة الزومبي (" + std::to_string(n) + " قطعة) · انشرها مع النسخة الأساسية عشان توصل للكل"; }
    else if (op == "exit") { devBack = true; leaveWorld(); } };

  hooks.settingsChanged = [&]() { applySettings(); };
  hooks.toggleMode = [&]() { if (!play) return; play->mode = play->mode == Mode::Survival ? Mode::Creative : Mode::Survival; play->releaseBreak();
    if (play->mode == Mode::Survival) { for (int i = 0; i < HOTN; i++) { play->inv.hot[i] = 0; play->inv.hn[i] = 0; } play->inv.bag.clear(); } else for (int i = 0; i < 9; i++) { play->inv.hot[i] = HOTBAR[i]; play->inv.hn[i] = 1; }
    menu.gameMode = play->mode == Mode::Survival ? 's' : 'c'; };
  hooks.island = [&](int id) {   // جزر المبدعين: ZOMBIE ROUND (its own flat world; every visit starts at round 1) · مدينتي (your city, kept)
    const std::string nm = id == 0 ? "ZOMBIE ROUND" : id == 1 ? "مدينتي" : "جراند الحياة الواقعية"; bool found = false;
    if (!pmsHas(id == 0 ? "isl-zombie" : id == 1 ? "isl-city" : "world")) { menu.islStatus = "الجزيرة مو محمّلة"; return; }
    for (auto& w : listWorlds(offDir)) if (w.name == nm) { hooks.play(w); found = true; break; }
    if (!found) { NewWorld n; n.name = nm; n.seedText = id == 0 ? "zombie-round" : "my-city"; n.mode = id == 0 ? 's' : 'c'; n.shape = id == 2 ? 3 : 1; n.size = 0; createFile = offDir + slug() + ".sav"; hooks.create(n); }
    if (g_life) g_life->zrPending = false; menu.inIsland = true; islBack = true; menu.islTab = 0; home = Home(); home.on = true; home.kind = id;
    if (id == 0) { home.spec.kicker = "جزر المبدعين"; home.spec.title = "ZOMBIE ROUND"; home.spec.sub = "صمد أطول ما تقدر"; home.spec.desc = "جولات تكبر كل مرة · سلاح أقوى كل كم جولة";
      const int best = (int)statValue("zrBest"); if (best > 0) home.spec.info = "أبعد جولة وصلتها: " + std::to_string(best); home.spec.accent = 0xe02020; home.spec.pos = 2; home.spec.btns = {"العب", "مغادرة"}; }
    else if (id == 2) { home.kind = 3; home.spec.kicker = "الأحداث"; home.spec.title = "جراند الحياة الواقعية"; home.spec.sub = "الرياض على خريطتها الحقيقية";
      home.spec.desc = "تمشي وتسوق بين برج المملكة والفيصلية والمصمك وبرج التلفزيون · الخريطة ثابتة: ما فيها كسر ولا بناء"; home.spec.accent = 0xf0b040; home.spec.pos = 0; home.spec.btns = {"العب", "مغادرة"}; }
    else { cityWorld = true; home.spec.kicker = "جزر المبدعين"; home.spec.title = "مدينتي"; home.spec.sub = "ابنِ مدينتك من الصفر"; home.spec.desc = "طرق · سكني وتجاري وصناعي · كهرباء وماء · والمدينة تكبر بروحها";
      home.spec.accent = 0x78beff; home.spec.pos = 1; home.spec.btns = {found ? "كمّل مدينتك" : "ابدأ البناء", "مدينة جديدة", "مغادرة"}; if (!found) home.spec.btns.erase(home.spec.btns.begin() + 1); } };
  hooks.storyReset = [&](int part) {   // the part's saves go (its chapters stay done)
    saveJoin(); for (auto& w : listWorlds(storyDir)) for (int ch = 0; ch < stN(); ch++) if (stC(ch).part == part + 1 && w.name == "القصة · " + storyChapterName(ch)) { std::error_code ec; for (const char* ext : {"", ".jm", ".lod"}) std::filesystem::remove(w.file + ext, ec); }
    refreshStory(); };
  hooks.pms = [&](const std::string& id, bool add) {   // a part: Premium Games downloads (or removes) it while the game stays open
    std::vector<std::string> ids; if (id == "all") { for (auto& p : pmsParts()) if (!pmsHas(p.id)) ids.push_back(p.id); } else ids.push_back(id);
    if (!pmsAsk(ids, add)) logf("pms: can't ask (not from Premium Games)"); };
  hooks.story = [&](int ch) {   // BLOCK STORY MODE: each chapter opens its own world (the original's «القصة · …»); the next chapters go on in it
    storyBack = ch >= 0 && ch < stN() ? stC(ch).part - 1 : -1;
    if (ch < 0 || ch >= stN() || !storyHasPart(stC(ch).part)) return;
    const std::string nm = "القصة · " + storyChapterName(ch); for (auto& w : listWorlds(storyDir)) if (w.name == nm) { hooks.play(w); storyBack = ch >= 0 && ch < stN() ? stC(ch).part - 1 : -1; return; }
    NewWorld n; n.name = nm; n.seedText = "story-" + std::to_string(2999 + ch); n.mode = 's'; n.shape = 0; n.size = 3; createFile = storyDir + slug() + ".sav"; hooks.create(n); if (g_life) g_life->stPending = ch; storyBack = ch >= 0 && ch < stN() ? stC(ch).part - 1 : -1; };
  { if (FILE* f = std::fopen((prefDir + "name.txt").c_str(), "rb")) { char b[128] = {0}; if (std::fgets(b, sizeof b, f)) menu.netName = b; std::fclose(f); while (!menu.netName.empty() && (menu.netName.back() == '\n' || menu.netName.back() == '\r')) menu.netName.pop_back(); }
    if (menu.netName.empty()) { const char* u = std::getenv("USERNAME"); if (!u) u = std::getenv("USER"); menu.netName = u && *u ? u : "لاعب"; } }
  auto netNameNow = [&]() { std::string n = menu.netName; for (char& ch : n) if (ch == '\n' || ch == '\r') ch = ' '; if (n.empty()) n = "لاعب"; return n; };
  hooks.netHost = [&]() {   // افتح اللعبة للشبكة: the friends on the network see it in their list (or type the address)
    if (!play || !gameW) return; std::string err; if (!g_net.host(NET_PORT, err)) { play->toast = err; play->toastT = 4; return; }
    const auto ips = Net::localIPs(); menu.netRole = 1; menu.netInfo = "مفتوحة للشبكة · العنوان " + (ips.empty() ? std::string("هذا الجهاز") : ips[0]) + ":" + std::to_string(NET_PORT);
    if (g_life) g_life->chatAdd("", "اللعبة مفتوحة للشبكة · العنوان " + (ips.empty() ? std::string() : ips[0])); play->toast = menu.netInfo; play->toastT = 5; logf("net: hosting on %d", NET_PORT); };
  auto srvSaveList = [&]() { std::ofstream f(prefDir + "servers.txt", std::ios::binary); for (auto& s : menu.servers) { std::string n = s.name, p = s.pass; for (char& ch : n) if (ch == '\t' || ch == '\n') ch = ' '; for (char& ch : p) if (ch == '\t' || ch == '\n') ch = ' '; f << n << '\t' << s.file << '\t' << s.max << '\t' << p << '\n'; } };
  { std::ifstream f(prefDir + "servers.txt", std::ios::binary); std::string l; while (std::getline(f, l)) { std::vector<std::string> p; size_t a = 0; for (;;) { const size_t b = l.find('\t', a); p.push_back(l.substr(a, b - a)); if (b == std::string::npos) break; a = b + 1; }
      if (p.size() < 3) continue; Menu::SrvRow r; r.name = p[0]; r.file = p[1]; r.max = std::clamp(std::atoi(p[2].c_str()), 2, 16); r.pass = p.size() > 3 ? p[3] : ""; WorldInfo wi; if (readWorldInfo(r.file, wi)) r.world = wi.name; menu.servers.push_back(r); } }
  hooks.srv = [&](const std::string& op, int i) {
    if (op == "save") { srvSaveList(); return; }
    if (op == "start" && i >= 0 && i < (int)menu.servers.size()) { const Menu::SrvRow s = menu.servers[i]; WorldInfo wi; if (!readWorldInfo(s.file, wi)) { menu.srvStatus = "ما لقيت عالم السيرفر"; return; }
      hooks.play(wi); if (!play) { menu.srvStatus = "ما قدرت أفتح العالم"; return; } std::string err; if (!g_net.host(NET_PORT, err)) { menu.srvStatus = "ما قدرت أشغل السيرفر: " + err; return; }
      g_srv = SrvRun(); g_srv.on = true; g_srv.idx = i; g_srv.name = s.name; g_srv.pass = s.pass; g_srv.max = s.max; menu.srvOn = i; g_pw.clear();
      const auto ips = Net::localIPs(); menu.netRole = 1; menu.netInfo = "السيرفر «" + s.name + "» شغّال · العنوان " + (ips.empty() ? std::string("هذا الجهاز") : ips[0]) + ":" + std::to_string(NET_PORT);
      play->toast = "السيرفر اشتغل على جهازك · أصحابك يدخلون من «السيرفرات»"; play->toastT = 5; if (g_life) g_life->chatAdd("", menu.netInfo); logf("net: server %s on", s.name.c_str()); return; }
    if (op == "stop") { if (play) saveGame(cfg, *play); if (g_net.role == Net::HOST) { g_net.sendAll("bye السيرفر وقف"); std::vector<NetMsg> mm; std::vector<NetEvent> ev; g_net.poll(mm, ev); } g_net.stop(); g_srv = SrvRun(); menu.srvOn = -1; menu.netRole = 0; menu.srvStatus = "وقف السيرفر وانحفظ العالم"; return; } };
  hooks.netStop = [&]() { netClose(); g_srv = SrvRun(); menu.srvOn = -1; if (play) { play->toast = "اللعبة مقفولة عن الشبكة"; play->toastT = 3; } };
  hooks.netJoin = [&](const std::string& addr) {
    if (FILE* f = std::fopen((prefDir + "name.txt").c_str(), "wb")) { std::fputs(netNameNow().c_str(), f); std::fclose(f); }
    menu.netStatus.clear(); std::string err; if (!g_net.join(addr, err)) { menu.netStatus = err; logf("net: join %s failed: %s", addr.c_str(), err.c_str()); return; }
    if (!menu.netPass.empty()) g_net.send(0, "pw " + menu.netPass);
    g_net.send(0, "hello " + std::to_string(NET_PROTO) + " " + lookHex() + " " + netNameNow()); menu.netBusy = true; menu.netStatus = "جارٍ تحميل العالم من صاحب اللعبة…"; logf("net: joined %s", addr.c_str()); };
  const std::string islDir = prefDir + "islands/"; { std::error_code ec; std::filesystem::create_directories(islDir, ec); }
  const std::string bridge = std::getenv("PREMIUM_GAMES_BRIDGE") ? std::getenv("PREMIUM_GAMES_BRIDGE") : ""; menu.islOnline = !bridge.empty();
  std::mutex asyncM; std::vector<std::function<void()>> asyncDone;   // work off the main thread (the network), its end back on it
  auto runAsync = [&](std::function<std::function<void()>()> work) { menu.islBusy = true; std::thread([work, &asyncM, &asyncDone]() { auto fin = work(); std::lock_guard<std::mutex> g(asyncM); asyncDone.push_back(fin); }).detach(); };
  // «النسخة الأساسية»: the developers' edits for every copy of the game, through Premium Games (bfOfficial/blocki). Fetched when the game starts; a developer publishes
  // (or brings an older one back) from the hub. What the developer changed themselves stays theirs (devUnpack's layers); an official version for a newer game waits
  auto offSeqFile = prefDir + "official/seq.txt";
  auto offShow = [&menu](const nlohmann::json& j) { menu.offHist.clear(); if (!j.is_object() || !j.value("rev", 0)) { menu.offCur = "ما فيه نسخة أساسية منشورة للحين"; return; }
    std::string at = j.value("at", std::string()); if (at.size() > 16) at = at.substr(0, 10) + " " + at.substr(11, 5);
    menu.offCur = "رقم " + std::to_string(j.value("rev", 0)) + " · نشرها " + j.value("by", std::string()) + " · " + at + (j.value("note", std::string()).empty() ? "" : " · " + j.value("note", std::string())) + " · للعبة " + j.value("ver", std::string());
    if (j.contains("hist") && j["hist"].is_array()) for (auto& h : j["hist"]) if (h.is_string()) menu.offHist.push_back(h.get<std::string>()); };
  auto offTake = [&, offSeqFile](const nlohmann::json& j, bool quiet) {   // a fetched official version into the game
    offShow(j); if (!j.is_object() || !j.contains("text") || !j["text"].is_string()) { if (!quiet) menu.devStatus = j.value("same", false) ? "عندك آخر نسخة أساسية" : menu.offCur; return; }
    const std::string ver = j.value("ver", std::string()); if (!ver.empty() && g_version != "dev" && ver > g_version) { menu.devStatus = "النسخة الأساسية الجديدة تحتاج تحديث اللعبة"; return; }
    const int n = devUnpack(j["text"].get<std::string>(), true); if (n < 0) { menu.devStatus = "النسخة الأساسية خربانة"; return; }
    { std::error_code ec; std::filesystem::create_directories(prefDir + "official", ec); std::ofstream f(offSeqFile); f << j.value("seq", 0); }
    hooks.dev("reload"); logf("official %d: %d files", j.value("rev", 0), n); if (!quiet || n) menu.devStatus = "نزلت آخر نسخة أساسية (" + std::to_string(n) + " ملف تغيّر)"; };
  auto offFetch = [&, offSeqFile](bool quiet) { if (bridge.empty()) { if (!quiet) menu.devStatus = "افتح اللعبة من بريميوم جيمز عشان توصل للنسخة الأساسية"; return; }
    std::string seq; { std::ifstream f(offSeqFile); f >> seq; } menu.offBusy = true;
    runAsync([bridge, seq, quiet, &menu, offTake]() -> std::function<void()> { std::string out, err; const bool ok = bridgeCall(bridge, "GET", "off/get?seq=" + seq, "", out, err);
      return [ok, out, err, quiet, &menu, offTake]() { menu.offBusy = false; menu.islBusy = false; if (!ok) { if (!quiet) menu.devStatus = "ما قدرت أجيب النسخة الأساسية: " + err; return; }
        try { offTake(nlohmann::json::parse(out), quiet); } catch (...) { if (!quiet) menu.devStatus = "ما قدرت أقرأ النسخة الأساسية"; } }; }); };
  { auto base = hooks.dev; hooks.dev = [&, base](const std::string& op) {
      if (op == "offget") { offFetch(false); return; }
      if (op.rfind("offpub:", 0) == 0 || op.rfind("offrestore:", 0) == 0) {
        if (bridge.empty()) { menu.devStatus = "افتح اللعبة من بريميوم جيمز عشان تنشر"; return; }
        const bool pub = op[3] == 'p'; std::string body, path; if (pub) { int n = 0; const std::string pk = devPack(n); if (n == 0) { menu.devStatus = "ما عندك تعديلات تنشرها"; return; }
          body = nlohmann::json({{"ver", g_version}, {"note", op.substr(7)}}).dump() + "\n" + pk; path = "off/publish"; } else path = "off/restore?rev=" + op.substr(11);
        menu.offBusy = true; menu.devStatus = pub ? "جارٍ النشر…" : "جارٍ الرجوع…";
        runAsync([bridge, body, path, pub, &menu, offShow, offSeqFile]() -> std::function<void()> { std::string out, err; const bool ok = bridgeCall(bridge, "POST", path, body, out, err);
          return [ok, out, err, pub, &menu, offShow, offSeqFile]() { menu.offBusy = false; menu.islBusy = false;
            if (!ok) { const bool perm = err.find("PERMISSION") != std::string::npos || err.find("permission") != std::string::npos; menu.devStatus = perm ? "حسابك مو من ناشري النسخة الأساسية (الاستوديو يضيفك)" : err.find("signin") != std::string::npos ? "سجّل دخولك في بريميوم جيمز أول" : "ما انرفعت: " + err; return; }
            try { const auto j = nlohmann::json::parse(out); offShow(j); if (pub) { std::ofstream f(offSeqFile); f << j.value("seq", 0); } } catch (...) {}
            menu.devStatus = pub ? "انشرت: كل نسخ اللعبة تاخذها لما تفتح" : "رجعت النسخة: كل نسخ اللعبة تاخذها لما تفتح"; }; }); return; }
      base(op); }; }
  offFetch(true);
  // the players' mods in the workshop (the original's BFMOD): the list, publishing yours (again: it replaces the old one), taking one back, installing
  { auto base = hooks.dev; hooks.dev = [&, base](const std::string& op) {
      if (op.rfind("ugc:", 0) != 0) { base(op); return; }
      const std::string cmd = op.substr(4, op.find(':', 4) == std::string::npos ? std::string::npos : op.find(':', 4) - 4), arg = op.find(':', 4) == std::string::npos ? "" : op.substr(op.find(':', 4) + 1);
      auto bad = [](const std::string& e) -> std::string { return e.find("signin") != std::string::npos ? "سجّل دخولك في Premium Games أول" : e.find("big") != std::string::npos ? "المود كبير مرة" : e.find("gone") != std::string::npos ? "هذا المود انسحب" : "ما قدرت أوصل لمودات اللاعبين، تأكد من الإنترنت"; };
      if (bridge.empty()) { menu.ugcMsg = "مودات اللاعبين تشتغل لما تلعب من Premium Games."; return; }
      auto call = [&, bad](const std::string& method, const std::string& path, const std::string& body, std::function<void(const std::string&)> ok) { menu.ugcBusy = true;
        runAsync([bridge, method, path, body, ok, bad, &menu]() -> std::function<void()> { std::string out, err; const bool good = bridgeCall(bridge, method, path, body, out, err);
          return [good, out, err, ok, bad, &menu]() { menu.ugcBusy = false; menu.islBusy = false; if (!good) { menu.ugcMsg = bad(err + " " + out); return; } ok(out); }; }); };
      if (cmd == "list") { menu.ugcMsg = "جارِ تحميل مودات اللاعبين…"; call("GET", "isl/list?kind=mod", "", [&](const std::string& out) { menu.ugcList.clear(); try { for (auto& c : nlohmann::json::parse(out)) { Menu::UgcRow r; r.id = c.value("id", ""); r.title = c.value("title", ""); r.desc = c.value("desc", ""); r.author = c.value("authorName", ""); r.subs = c.value("subs", 0); menu.ugcList.push_back(r); } } catch (...) {}
          menu.ugcMsg = menu.ugcList.empty() ? "ما نشر أحد مود بعد. اصنع مودك وانشره!" : ""; }); return; }
      if (cmd == "pub") { const int i = std::atoi(arg.c_str()); if (i < 0 || i >= (int)ugcMine().size()) return; UgcMod m = ugcMine()[i]; const std::string old = m.pub; m.pub.clear(); m.net.clear();
        const nlohmann::json meta = {{"title", m.name}, {"desc", m.desc}, {"mode", "c"}, {"kind", "mod"}}; const std::string mid = m.id;
        call("POST", "isl/publish" + (old.empty() ? std::string() : "?old=" + old), meta.dump() + "\n" + ugcJson(m), [&, mid, old](const std::string& out) { std::string id; try { id = nlohmann::json::parse(out).value("id", ""); } catch (...) {}
          for (auto& x : ugcMine()) if (x.id == mid) x.pub = id; ugcSave(); menu.ugcMsg = old.empty() ? "انشر مودك! الكل يقدر يثبّته الحين" : "تحدّث مودك عند اللاعبين"; hooks.dev("ugc:list"); }); return; }
      if (cmd == "unpub") { const int i = std::atoi(arg.c_str()); if (i < 0 || i >= (int)ugcMine().size() || ugcMine()[i].pub.empty()) return; const std::string id = ugcMine()[i].pub;
        call("POST", "isl/remove?id=" + id, "", [&, id](const std::string&) { for (auto& x : ugcMine()) if (x.pub == id) x.pub.clear(); ugcSave(); menu.ugcMsg = "انسحب مودك"; hooks.dev("ugc:list"); }); return; }
      if (cmd == "get") { const std::string id = arg; std::string author; for (auto& r : menu.ugcList) if (r.id == id) author = r.author;
        call("GET", "isl/get?id=" + id, "", [&, id, author](const std::string& out) { UgcMod m; if (!ugcParse(out, m)) { menu.ugcMsg = "هذا المود من نسخة أحدث من لعبتك، حدّث اللعبة"; return; }
          m.id = "net_" + id; m.net = id; m.pub.clear(); m.author = author; m.on = true; auto& N = ugcNet(); N.erase(std::remove_if(N.begin(), N.end(), [&](const UgcMod& x) { return x.net == id; }), N.end()); N.push_back(m);
          if (ugcSave()) { hooks.dev("inv"); menu.ugcMsg = "ثبّت «" + m.name + "» وشغّلته"; } }); return; }
    }; }
  // the developers' library (the original's «المكتبة»): each edit file is a project; kept in the cloud, shared with developers by name (they change and upload it too), or public
  // for every developer to try (your own copy comes back when you stop) or to take. dev-lib.txt: which cloud project each file is, at which version; dev-try.txt: what a try put aside
  auto libName = [&](const std::string& rel) -> std::string {
    auto base = [&](std::string r) { const size_t a = r.rfind('/'); r = r.substr(a + 1); const size_t d = r.rfind('.'); return d == std::string::npos ? r : r.substr(0, d); };
    if (rel == "dev/story.json") return "القصة"; if (rel == "dev/logo.txt") return "شعار اللعبة"; if (rel == "dev/icon.txt") return "أيقونة اللعبة"; if (rel == "dev/tiles.txt") return "صور البلوكات";
    if (rel == "dev/inventions.txt") return "اختراعاتي (البلوكات والوحوش)"; if (rel == "menu-layout.txt") return "خلفية القائمة"; if (rel == "character-vox.txt") return "الشخصية";
    if (rel.rfind("dev/vehicles/", 0) == 0) { const std::string b = base(rel); return std::string("مركبة: ") + (b == "roadster" ? "الرودستر «سهم»" : b == "raptor" ? "البيك أب «RAPTOR»" : b); }
    if (rel.rfind("dev/dungeons/", 0) == 0) return "دنجن: " + base(rel);
    if (rel.rfind("dev/weapons/", 0) == 0) { const std::string b = base(rel); for (auto& n : rvmNames()) { std::string f; for (unsigned char ch : n) { char x[4]; if (std::isalnum(ch)) f += (char)ch; else { std::snprintf(x, sizeof x, "%02x", ch); f += x; } } if (f == b) return "سلاح: " + n; } return "سلاح: " + b; }
    if (rel.rfind("dev/mobs/", 0) == 0) { std::ifstream f(prefDir + rel); std::string k, key; f >> k >> key; static const std::map<std::string, std::string> N = {{"k3", "زومبي"}, {"k4", "زومبي راكض"}, {"k6", "زومبي ضخم"}, {"k7", "زومبي متفجر"}, {"k13", "زومبي الأسهم"}, {"k8", "مرتزق"}, {"k9", "مرتزق ثقيل"}, {"k14", "جني"}, {"k10", "حليف"}, {"k11", "قروي"}};
      return "شكل كائن: " + (N.count(key) ? N.at(key) : key.rfind("i:", 0) == 0 ? key.substr(2) : key); }
    return rel; };
  auto libOkPath = [](const std::string& rel) { return !rel.empty() && rel.find("..") == std::string::npos && rel.find(':') == std::string::npos && rel.find('\\') == std::string::npos && rel[0] != '/'
      && (rel.rfind("dev/", 0) == 0 || rel == "menu-layout.txt" || rel == "character-vox.txt") && rel.find("studio-") == std::string::npos; };
  auto libLinksLoad = [&]() { menu.libLinks.clear(); std::ifstream f(prefDir + "dev-lib.txt"); std::string rel, id; int rev; while (f >> id >> rev && std::getline(f >> std::ws, rel)) menu.libLinks[rel] = {id, rev}; };
  auto libLinksSave = [&]() { std::ofstream f(prefDir + "dev-lib.txt"); for (auto& [rel, v] : menu.libLinks) f << v.first << ' ' << v.second << ' ' << rel << '\n'; };
  auto libLocal = [&]() { menu.libLocal.clear(); int n = 0; const std::string pk = devPack(n); std::istringstream i(pk); std::string l;
    while (std::getline(i, l)) { if (l.rfind("@@ ", 0) != 0) continue; const size_t sp = l.rfind(' '); const std::string rel = l.substr(3, sp - 3); const size_t sz = (size_t)std::atoll(l.c_str() + sp + 1); i.ignore((std::streamsize)sz + 1); menu.libLocal.push_back({rel, libName(rel)}); }
    libLinksLoad(); { std::ifstream t(prefDir + "dev-try.txt"); std::string h; std::getline(t, h); menu.libTry = h.rfind("TRY ", 0) == 0 ? h.substr(4) : ""; } };
  auto libRows = [](const nlohmann::json& a) { std::vector<Menu::LibRow> v; if (!a.is_array()) return v; for (auto& j : a) { Menu::LibRow r; r.id = j.value("id", ""); r.name = j.value("name", ""); r.desc = j.value("desc", ""); r.path = j.value("path", ""); r.ownerId = j.value("ownerId", "");
      r.pub = j.value("public", false); r.rev = j.value("rev", 0); if (j.contains("memberIds")) for (auto& x : j["memberIds"]) r.memberIds.push_back(x.get<std::string>()); if (j.contains("memberNames")) for (auto& x : j["memberNames"]) r.memberNames.push_back(x.get<std::string>()); v.push_back(r); } return v; };
  auto libErr = [](const std::string& e) -> std::string { if (e.find("signin") != std::string::npos) return "سجّل دخولك في بريميوم جيمز أول"; if (e.find("CONFLICT") != std::string::npos) return "CONFLICT";
    if (e.find("nouser") != std::string::npos) return "ما لقيت لاعب بهذا الاسم"; if (e.find("full") != std::string::npos) return "المشروع فيه 20 مطور (الحد)"; if (e.find("big") != std::string::npos) return "الملف كبير مرة";
    if (e.find("ermission") != std::string::npos) return "ما عندك صلاحية على هذا المشروع"; if (e.find("gone") != std::string::npos) return "المشروع انحذف"; return "ما زبط: " + e; };
  auto libCall = [&](const std::string& method, const std::string& path, const std::string& body, std::function<void(const nlohmann::json&)> ok) {
    if (bridge.empty()) { menu.devStatus = "المكتبة السحابية تشتغل لما تفتح اللعبة من بريميوم جيمز"; return; } menu.libBusy = true;
    runAsync([bridge, method, path, body, ok, libErr, &menu]() -> std::function<void()> { std::string out, err; const bool good = bridgeCall(bridge, method, path, body, out, err);
      return [good, out, err, ok, libErr, &menu]() { menu.libBusy = false; menu.islBusy = false; if (!good) { const std::string m = libErr(err + " " + out); if (m == "CONFLICT") menu.libConflict = true; else menu.devStatus = m; return; }
        nlohmann::json j; try { j = nlohmann::json::parse(out); } catch (...) {} ok(j); }; }); };
  auto libWriteFile = [&](const std::string& rel, const std::string& text) { namespace fs = std::filesystem; std::error_code ec; fs::create_directories(fs::path(prefDir + rel).parent_path(), ec); std::ofstream o(prefDir + rel, std::ios::binary); o << text; };
  auto libRefresh = [&]() { libLocal(); libCall("GET", "lib/mine", "", [&, libRows](const nlohmann::json& j) { menu.libMe = j.value("uid", ""); menu.libMine = libRows(j.value("list", nlohmann::json::array()));
      libCall("GET", "lib/public", "", [&, libRows](const nlohmann::json& p) { menu.libPub = libRows(p); }); }); };
  { auto base = hooks.dev; hooks.dev = [&, base](const std::string& op) {
      if (op.rfind("lib:", 0) != 0) { base(op); return; }
      const std::string o = op.substr(4), arg = o.find(':') == std::string::npos ? "" : o.substr(o.find(':') + 1), cmd = o.substr(0, o.find(':'));
      if (cmd == "refresh") { libRefresh(); return; }
      if (cmd == "up" || cmd == "upf") { const std::string rel = arg; if (!libOkPath(rel)) return; std::ifstream f(prefDir + rel, std::ios::binary); if (!f) { menu.devStatus = "الملف مو موجود"; return; } const std::string text((std::istreambuf_iterator<char>(f)), {});
        nlohmann::json meta = {{"name", libName(rel)}, {"path", rel}, {"ver", g_version}, {"force", cmd == "upf"}}; if (menu.libLinks.count(rel)) { meta["id"] = menu.libLinks[rel].first; meta["rev"] = menu.libLinks[rel].second; }
        menu.libConflictRel = rel; libCall("POST", "lib/save", meta.dump() + "\n" + text, [&, rel](const nlohmann::json& j) { menu.libLinks[rel] = {j.value("id", ""), j.value("rev", 0)}; libLinksSave(); menu.devStatus = "انرفع «" + libName(rel) + "» للسحابة"; libRefresh(); }); return; }
      if (cmd == "down" || cmd == "try") { const bool tr = cmd == "try"; libCall("GET", "lib/get?id=" + arg, "", [&, tr](const nlohmann::json& j) { const std::string rel = j.value("path", ""), text = j.value("text", ""), name = j.value("name", "");
          if (!libOkPath(rel)) { menu.devStatus = "المشروع خربان"; return; }
          if (tr) { std::ifstream t0(prefDir + "dev-try.txt"); if (t0) { menu.devStatus = "وقّف التجربة الحالية أول"; return; } std::ifstream f(prefDir + rel, std::ios::binary); const bool had = (bool)f; const std::string old = had ? std::string((std::istreambuf_iterator<char>(f)), {}) : std::string();
            std::ofstream t(prefDir + "dev-try.txt", std::ios::binary); t << "TRY " << name << "\n" << rel << "\n" << (had ? 1 : 0) << "\n" << old; }
          else { menu.libLinks[rel] = {j.value("id", ""), j.value("rev", 0)}; libLinksSave(); }
          libWriteFile(rel, text); hooks.dev("reload"); libLocal(); menu.devStatus = tr ? "تجرب «" + name + "» · وقّفها من المكتبة" : "نزل «" + name + "»"; }); return; }
      if (cmd == "stop") { std::ifstream t(prefDir + "dev-try.txt", std::ios::binary); std::string h, rel, had; if (!std::getline(t, h) || !std::getline(t, rel) || !std::getline(t, had)) return; const std::string old((std::istreambuf_iterator<char>(t)), {}); t.close();
        std::error_code ec; if (libOkPath(rel)) { if (had == "1") libWriteFile(rel, old); else std::filesystem::remove(prefDir + rel, ec); } std::filesystem::remove(prefDir + "dev-try.txt", ec); hooks.dev("reload"); libLocal(); menu.devStatus = "رجعت مشاريعك زي ما كانت"; return; }
      const std::string id = arg.substr(0, arg.find(':')), v = arg.find(':') == std::string::npos ? "" : arg.substr(arg.find(':') + 1);
      auto enc = [](const std::string& s) { std::string o; char b[4]; for (unsigned char c : s) { if (std::isalnum(c) || c == '_' || c == '-' || c == '.') o += (char)c; else { std::snprintf(b, sizeof b, "%%%02X", c); o += b; } } return o; };
      auto after = [&](const std::string& msg) { return [&, msg](const nlohmann::json&) { menu.devStatus = msg; libRefresh(); }; };
      if (cmd == "pub") libCall("POST", "lib/setpublic?id=" + id + "&on=" + v, "", after(v == "1" ? "صار عام: كل المطورين يشوفونه" : "صار خاص"));
      else if (cmd == "add") libCall("POST", "lib/add?id=" + id + "&un=" + enc(v), "", after("انضاف المطور «" + v + "»"));
      else if (cmd == "rm") libCall("POST", "lib/remove?id=" + id + "&uid=" + enc(v), "", after(v == menu.libMe ? "طلعت من المشروع" : "انشال المطور"));
      else if (cmd == "del") libCall("POST", "lib/del?id=" + id, "", [&, id](const nlohmann::json&) { for (auto it = menu.libLinks.begin(); it != menu.libLinks.end();) if (it->second.first == id) it = menu.libLinks.erase(it); else ++it; libLinksSave(); menu.devStatus = "انحذف من السحابة (نسختك في جهازك باقية)"; libRefresh(); }); }; }
  islRefresh = [&]() {
    std::vector<std::pair<std::filesystem::file_time_type, IslMeta>> L; std::error_code ec;
    for (auto& e2 : std::filesystem::directory_iterator(islDir, ec)) if (e2.path().extension() == ".txt") { IslMeta m; const std::string id = e2.path().stem().string(); if (islRead(islDir, id, m)) { std::error_code e3; const auto sv = islDir + id + ".sav"; L.push_back({std::filesystem::exists(sv, e3) ? std::filesystem::last_write_time(sv, e3) : e2.last_write_time(e3), m}); } }
    std::sort(L.begin(), L.end(), [](auto& a, auto& b) { return a.first > b.first; });
    menu.islMine.clear(); for (auto& [t, m] : L) { Menu::IslRow r; r.id = m.id; r.name = m.name; r.desc = m.desc; r.author = m.author; r.mode = m.mode; r.pub = !m.pub.empty(); r.net = !m.net.empty(); r.mtitle = m.mtitle; r.msub = m.msub; r.mcol = m.mcol; r.mpos = m.mpos; menu.islMine.push_back(r); }
    for (auto& n : menu.islNet) { n.have = false; for (auto& r : menu.islMine) if (r.id == "net_" + n.id) n.have = true; } };
  islRefresh();
  hooks.isl = [&](const std::string& op, const std::string& id) {
    menu.islStatus.clear(); IslMeta m; const bool has = !id.empty() && islRead(islDir, id, m);
    if (op == "new") { m = IslMeta(); m.id = "i" + slug(); m.name = menu.islNewName.empty() ? "جزيرتي" : menu.islNewName; m.desc = menu.islNewDesc; m.mode = menu.islNewMode; islWrite(islDir, m);
      NewWorld n; n.name = "جزيرة · " + m.name; n.seedText = m.id; n.mode = 'c'; n.shape = menu.islNewFlat ? 1 : 0; n.size = 0; createFile = islDir + m.id + ".sav"; hooks.create(n);
      if (play) play->mode = Mode::Creative; menu.islEditing = m.id; menu.gameMode = 'c'; islRefresh(); return; }
    if (!has) { menu.islStatus = "ما لقيت الجزيرة"; islRefresh(); return; }
    const std::string sav = islDir + id + ".sav";
    if (op == "edit") { WorldCfg c = argCfg; if (!readCfg(sav, c)) { menu.islStatus = "خريطة الجزيرة ما انحفظت"; return; } startWorld(c, sav, true); if (play) play->mode = Mode::Creative; menu.islEditing = id; menu.gameMode = 'c'; }
    else if (op == "play") {   // the island keeps its own save (your progress in it): «كمّل» from its menu, or «ابدأ من جديد»
      const std::string pf = islDir + id + "~play.sav"; std::error_code ec; const bool had = std::filesystem::exists(pf, ec);
      if (!had) { const std::string txt = islPlayable(readAll(sav), m.mode); if (txt.empty()) { menu.islStatus = "خريطة الجزيرة ما انحفظت"; return; } std::ofstream f(pf, std::ios::binary); f << txt; }
      WorldCfg c = argCfg; readCfg(pf, c); startWorld(c, pf, true);
      curInfo.name = m.name; if (play) play->mode = m.mode == 'c' ? Mode::Creative : Mode::Survival; menu.inIsland = true; islBack = true; stat("islands");
      home = Home(); home.on = true; home.kind = 2; home.spec.kicker = "جزر المبدعين"; home.spec.title = m.mtitle.empty() ? m.name : m.mtitle; home.spec.sub = m.msub; home.spec.desc = m.desc;
      if (!m.author.empty()) home.spec.info = "صانعها " + m.author; home.spec.accent = ISL_COLS[m.mcol % 6]; home.spec.pos = m.mpos % 3; home.islId = id;
      home.spec.btns = had ? std::vector<std::string>{"كمّل", "ابدأ من جديد", "مغادرة"} : std::vector<std::string>{"ابدأ", "مغادرة"}; }
    else if (op == "menu") { m.mtitle = menu.islMenuTitle; m.msub = menu.islMenuSub; m.mcol = menu.islMenuCol; m.mpos = menu.islMenuPos; islWrite(islDir, m); islRefresh(); menu.islStatus = "انحفظت القائمة الرئيسية للجزيرة"; }
    else if (op == "start") { if (!play) return; cfg.hasRs = true; cfg.rsx = P.x; cfg.rsz = P.z; saveGame(cfg, *play); play->toast = "صارت نقطة البداية هنا: اللي يلعب جزيرتك يبدأ منها"; play->toastT = 3; }
    else if (op == "mode") { m.mode = m.mode == 's' ? 'c' : 's'; islWrite(islDir, m); islRefresh(); }
    else if (op == "delete") { const std::string pub = m.pub; std::error_code ec; for (const char* x : {".txt", ".sav", ".sav.jm", ".sav.lod", "~play.tmp", "~play.sav", "~play.sav.jm", "~play.sav.lod"}) std::filesystem::remove(islDir + id + x, ec); islRefresh(); menu.islStatus = m.net.empty() ? "انحذفت الجزيرة" : "انحذفت من جهازك";
      if (!pub.empty() && !bridge.empty()) runAsync([bridge, pub, &menu]() -> std::function<void()> { std::string out, err; bridgeCall(bridge, "POST", "isl/remove?id=" + pub, "", out, err); return [&menu]() { menu.islBusy = false; }; }); }
    else if (op == "publish" || op == "unpublish") {
      if (bridge.empty()) { menu.islStatus = islErr("nobridge"); return; }
      if (op == "unpublish") { const std::string pub = m.pub; menu.islStatus = "جارٍ السحب…"; runAsync([bridge, pub, id, &menu, &islDir, &islRefresh]() -> std::function<void()> { std::string out, err; const bool ok = bridgeCall(bridge, "POST", "isl/remove?id=" + pub, "", out, err);
          return [ok, err, id, &menu, &islDir, &islRefresh]() { menu.islBusy = false; IslMeta q; if (ok && islRead(islDir, id, q)) { q.pub.clear(); islWrite(islDir, q); islRefresh(); } menu.islStatus = ok ? "انسحبت جزيرتك من جزر اللاعبين" : islErr(err); }; }); return; }
      const std::string txt = islPlayable(readAll(sav), m.mode); if (txt.empty()) { menu.islStatus = "خريطة الجزيرة ما انحفظت، عدّلها واحفظها أول"; return; }
      const std::string body = nlohmann::json({{"title", m.name}, {"desc", m.desc}, {"mode", std::string(1, m.mode)}}).dump() + "\nBLOCKI-ISL 1\nname " + m.name + "\ndesc " + m.desc + "\nmode " + m.mode + "\nmtitle " + m.mtitle + "\nmsub " + m.msub + "\nmcol " + std::to_string(m.mcol) + "\nmpos " + std::to_string(m.mpos) + "\n" + txt;
      menu.islStatus = "جارٍ النشر…"; const std::string old = m.pub;
      runAsync([bridge, body, old, id, &menu, &islDir, &islRefresh]() -> std::function<void()> { std::string out, err; const bool ok = bridgeCall(bridge, "POST", "isl/publish" + (old.empty() ? std::string() : "?old=" + old), body, out, err);
        std::string nid; if (ok) { try { nid = nlohmann::json::parse(out).value("id", ""); } catch (...) {} }
        return [ok, err, nid, old, id, &menu, &islDir, &islRefresh]() { menu.islBusy = false; IslMeta q; if (ok && !nid.empty() && islRead(islDir, id, q)) { q.pub = nid; islWrite(islDir, q); islRefresh(); menu.islStatus = old.empty() ? "انشرت جزيرتك! الكل يقدر يلعبها من «جزر اللاعبين»" : "تحدّثت جزيرتك عند اللاعبين"; } else menu.islStatus = islErr(err); }; }); }
  };
  hooks.isl = [&, base = hooks.isl](const std::string& op, const std::string& id) {   // everyone's islands: the list, and downloading one
    if (op != "netlist" && op != "netget") { base(op, id); return; }
    menu.islStatus.clear(); if (bridge.empty()) { menu.islStatus = islErr("nobridge"); return; }
    if (op == "netlist") { runAsync([bridge, &menu, &islRefresh]() -> std::function<void()> { std::string out, err, me; const bool ok = bridgeCall(bridge, "GET", "isl/list", "", out, err); std::string uid; if (bridgeCall(bridge, "GET", "me", "", me, err)) { try { uid = nlohmann::json::parse(me).value("uid", ""); } catch (...) {} }
        std::vector<Menu::IslNetRow> rows; if (ok) { try { for (auto& c : nlohmann::json::parse(out)) { Menu::IslNetRow r; r.id = c.value("id", ""); r.title = c.value("title", ""); r.desc = c.value("desc", ""); r.author = c.value("authorName", ""); r.mode = c.value("mode", "c") == "s" ? 's' : 'c'; r.plays = c.value("plays", 0); r.size = c.value("size", 0); r.mine = !uid.empty() && c.value("author", "") == uid; if (!r.id.empty()) rows.push_back(r); } } catch (...) {} }
        return [ok, err, rows, &menu, &islRefresh]() { menu.islBusy = false; if (ok) { menu.islNet = rows; islRefresh(); } else menu.islStatus = islErr(err); }; }); return; }
    std::string author; for (auto& r : menu.islNet) if (r.id == id) author = r.author; menu.islStatus = "جارٍ التحميل…";
    runAsync([bridge, id, author, &menu, &islDir, &islRefresh]() -> std::function<void()> { std::string out, err; const bool ok = bridgeCall(bridge, "GET", "isl/get?id=" + id, "", out, err);
      return [ok, err, out, id, author, &menu, &islDir, &islRefresh]() { menu.islBusy = false; if (!ok) { menu.islStatus = islErr(err); return; }
        std::istringstream is(out); std::string l; std::getline(is, l); if (l.rfind("BLOCKI-ISL 1", 0) != 0) { menu.islStatus = "هذي الجزيرة من نسخة أحدث من لعبتك، حدّث اللعبة"; return; }
        IslMeta m; m.id = "net_" + id; m.net = id; m.author = author; std::string rest; bool body = false;
        while (std::getline(is, l)) { if (!body && l.rfind("name ", 0) == 0) m.name = l.substr(5); else if (!body && l.rfind("desc ", 0) == 0) m.desc = l.substr(5); else if (!body && l.rfind("mode ", 0) == 0) m.mode = l.size() > 5 && l[5] == 'c' ? 'c' : 's'; else if (!body && l.rfind("mtitle ", 0) == 0) m.mtitle = l.substr(7); else if (!body && l.rfind("msub ", 0) == 0) m.msub = l.substr(5);
          else if (!body && l.rfind("mcol ", 0) == 0) m.mcol = std::atoi(l.c_str() + 5) % 6; else if (!body && l.rfind("mpos ", 0) == 0) m.mpos = std::atoi(l.c_str() + 5) % 3; else { body = true; rest += l + "\n"; } }
        { std::ofstream f(islDir + m.id + ".sav", std::ios::binary); f << rest; } islWrite(islDir, m); islRefresh(); menu.islStatus = "تحمّلت «" + m.name + "»، تقدر تلعبها الحين"; }; }); };
  hooks.play = [&](const WorldInfo& w) { menu.inIsland = w.name == "ZOMBIE ROUND"; WorldCfg c = argCfg; c.seed = w.seed; c.genv = w.genv; readCfg(w.file, c); curInfo = w; startWorld(c, w.file, true); };
  hooks.create = [&](const NewWorld& n) {
    if (createFile.empty() && !pmsHas("world")) return;   // your own worlds are طور اللعب's (a part)
    stat("worldsMade"); { int nw = 1; std::error_code ec; for (auto& e2 : std::filesystem::directory_iterator(worldsDir, ec)) if (e2.path().extension() == ".sav") nw++; statMax("worlds", nw); }
    static const int SZ[4] = {1000, 4000, 64000, 22627417}; WorldCfg c = argCfg; c.seed = seedOf(n.seedText); c.biov = 3; c.bscale = 1; c.gox = c.goz = 0;
    if (n.shape == 0) { c.genv = 5; c.wsz = SZ[n.size]; c.bscale = n.large ? 4 : 1; }
    else if (n.shape == 1) { c.genv = genvFromName("flat1"); c.wsz = SZ[n.size]; }
    else if (n.shape == 4) { c.genv = G_OCEAN; c.seed = 77031; c.wsz = 4000; }   // بحر بلا نهاية
    else if (n.shape == 5) { c.genv = G_ZC; c.seed = 61407; c.wsz = 21600; }    // مدينة الزومبي: the 20 km island and its sea round it
    else if (n.shape == 3) { c.genv = 4; c.seed = 24680; c.wsz = EARTH_W * EM_X; c.spx = (46.6800 + 180) / 360 * EARTH_W * EM_X; c.spz = (90 - 24.7090) / 180 * EARTH_H * EM_Y; c.natSpawn = true; }   // Grand Real Life: Riyadh on the real map
    else { c.genv = 5; c.earthN = 2; c.wsz = eqe::width();   // the natural world shaped like the real Earth, at its real size; the start is near a famous place (the original's EARTH_SPOTS)
      static const double SP[12][2] = {{46.5, 10.6}, {-1.4, 36.9}, {-3.2, -60.1}, {36.6, -119.4}, {35.5, 138.6}, {57.1, -4.6}, {-43.9, -70.2}, {-24.8, 133.2}, {54.2, -104.8}, {26.1, 32.6}, {61.2, 99.8}, {64.1, -19.5}};
      std::mt19937 rg((uint32_t)c.seed); const auto& sp = SP[rg() % 12]; const double CHM = CS * C;
      eqe::fwd(sp[1], sp[0], c.spx, c.spz); (void)CHM; }
    if (!c.earthN && n.shape != 3) c.spx = c.spz = c.wsz / 2;
    const double cx0 = c.spx, cz0 = c.spz;
    if (c.genv == 5) {   // like Minecraft: the world is not changed for the start; the start looks for dry land near the middle
      c.natSpawn = true; World probe(withOres(c)); bool found = false;
      for (int r = 0; r <= (c.earthN ? 60000 : 3000) && !found; r += (r < 3000 ? 8 : 200)) for (int i = 0, n = r ? std::max(8, (int)(r * 6.2832 / 8)) : 1; i < n && !found; i++) {
        const double a = i * 6.2832 / n, x = cx0 + std::cos(a) * r, z = cz0 + std::sin(a) * r; if (x < 120 || z < 120 || x > c.wsz - 120 || z > c.wsz - 120) continue;
        const int fx = (int)std::floor(x / C), fz = (int)std::floor(z / C); const double h = probe.terrainH(fx, fz) ;
        if (h > WATER + 0.8 && h < HC * C - 2 && std::fabs(probe.terrainH(fx + 10, fz) - h) < 1.5 && std::fabs(probe.terrainH(fx, fz + 10) - h) < 1.5) { c.spx = std::floor(x) + .5; c.spz = std::floor(z) + .5; found = true; } }
    }
    curInfo = WorldInfo(); curInfo.name = n.name.empty() ? "عالم " + std::to_string(menu.worlds.size() + 1) : n.name; curInfo.mode = n.mode; curInfo.seed = c.seed; curInfo.genv = c.genv; curInfo.size = (int)c.wsz; curInfo.lb = n.large; curInfo.created = (int64_t)std::time(nullptr);
    startWorld(c, createFile.empty() ? worldsDir + slug() + ".sav" : createFile, false); createFile.clear(); if (n.shape == 4 && g_life) g_life->seaStartPend = true; };
  hooks.rename = [&](const WorldInfo& w, const std::string& name) { saveJoin();   // the first lines change, the rest stays
    std::ifstream f(w.file, std::ios::binary); std::string all((std::istreambuf_iterator<char>(f)), {}); f.close(); std::istringstream is(all); std::string line, out; bool done = false;
    std::getline(is, line); out = line + "\n"; while (std::getline(is, line)) { if (!done && line.rfind("name ", 0) == 0) { out += "name " + name + "\n"; done = true; } else out += line + "\n"; }
    if (!done) out.insert(out.find('\n') + 1, "name " + name + "\n"); std::ofstream o(w.file, std::ios::binary); o << out; o.close(); refreshWorlds(); };
  hooks.remove = [&](const WorldInfo& w) { saveJoin(); std::error_code ec; std::filesystem::remove(w.file, ec); refreshWorlds(); };
  // the performance test (F8 in the menus, or the RPG settings' button): flies a fixed path in a test world with each RPG setting
  struct Bench { bool on = false; int phase = -1; double t = 0; std::vector<double> ft; double gpu = 0; int gpuN = 0; std::vector<std::string> lines; Settings keep; } bench;
  std::string benchResult;
  static const char* BN[8] = {"بدون RPG", "RPG أصلية + تنعيم", "RPG جودة", "RPG متوازن", "RPG أداء", "RPG أداء فائق", "RPG جودة بدون ذكاء اصطناعي", "RPG جودة + توليد الإطارات"};
  auto benchSet = [&](int ph) { pge::RpgSettings r = bench.keep.rpg; r.dynamicRes = false; r.frameGen = false; r.neural = true; r.showStats = false; r.enabled = ph != 0;
    r.mode = ph == 1 ? 0 : ph == 3 ? 3 : ph == 4 ? 4 : ph == 5 ? 5 : 2; if (ph == 6) r.neural = false; if (ph == 7) r.frameGen = true; rpg.s = r; };
  hooks.benchmark = [&]() { if (bench.on) return; bench = Bench(); bench.on = true; bench.keep = set; benchResult.clear(); setVsync(false);
    WorldCfg c = argCfg; c.seed = 1; c.genv = 5; c.biov = 3; c.wsz = 1000; c.spx = c.spz = 500; curInfo = WorldInfo(); curInfo.name = "اختبار الأداء"; curInfo.mode = 'c';
    logf("benchmark starts"); startWorld(c, "", false); };
  if (autoStart) { curInfo.name = "اختبار"; curInfo.mode = modeArg == "creative" ? 'c' : 's'; startWorld(argCfg, savePath, !savePath.empty()); }
  // drive script (tests): wait N | shot FILE | look YAW PITCH | pos X Y Z | key NAME down|up | quit | ...
  std::vector<std::string> dcmd; size_t dpc = 0; int dwait = 0; std::string dshot;
  if (!drive.empty()) { std::ifstream in(drive); std::string l; while (std::getline(in, l)) if (!l.empty() && l[0] != '#') dcmd.push_back(l); }
  std::vector<bool> keys(SDL_NUM_SCANCODES, false);
  auto mapMe = [&]() { WorldMap::Me m; m.x = P.x; m.y = P.y; m.z = P.z; m.yaw = P.yaw; m.creative = play && play->mode == Mode::Creative; return m; };
  auto aimNow = [&]() { Play::Aim A; if (!gameW) return A; const double cp = std::cos(P.pitch); const double fx = -std::sin(P.yaw) * cp, fy = std::sin(P.pitch), fz = -std::cos(P.yaw) * cp;
    const double ey = P.smoothY + EYE - P.snk * 0.28; Hit h = ray(P.x, ey, P.z, fx, fy, fz, 6); if (!h.ok) return A;
    A.ok = true; A.x = h.x; A.y = h.y; A.z = h.z; A.nx = h.nx; A.ny = h.ny; A.nz = h.nz; A.p = glm::dvec3((P.x + fx * h.t) / C, (ey + fy * h.t) / C, (P.z + fz * h.t) / C); return A; };
  auto lifeIO = [&]() { LifeIO o; o.pos = {P.x, P.y, P.z}; o.vel = {P.vx, P.vy, P.vz}; o.yaw = P.yaw; o.pitch = P.pitch; o.ground = P.g; o.fly = P.fly;
    o.inWater = isWaterW(P.x, P.y + 0.3, P.z); o.headWater = isWaterW(P.x, P.smoothY + EYE, P.z); const double cp = std::cos(P.pitch);
    o.fwd = glm::vec3((float)(-std::sin(P.yaw) * cp), (float)std::sin(P.pitch), (float)(-std::cos(P.yaw) * cp)); o.eye = glm::dvec3(P.x, P.smoothY + EYE - P.snk * 0.28, P.z);
    o.locked = locked && play && !play->station; o.sneak = P.snk > 0.5; return o; };
  auto openUI = [&](bool on) { SDL_SetRelativeMouseMode(on || !locked ? SDL_FALSE : SDL_TRUE); if (on) { int ww, wh; SDL_GetWindowSize(AW.win, &ww, &wh); SDL_WarpMouseInWindow(AW.win, ww / 2, wh / 2); } };
  int dw0 = 0, dh0 = 0;
  Uint64 last = SDL_GetPerformanceCounter(); int frame = 0; double lastSpace = -1; float menuT = 0; bool genNext = false;
  // a controller (Xbox / PlayStation, like the original): its buttons become the keys and mouse buttons the game already knows
  SDL_GameController* pad = nullptr; bool padRT = false, padLT = false;
  for (int i = 0; i < SDL_NumJoysticks() && !pad; i++) if (SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);
  auto padKey = [](SDL_Keycode k, bool down) { SDL_Event x{}; x.type = down ? SDL_KEYDOWN : SDL_KEYUP; x.key.state = down ? SDL_PRESSED : SDL_RELEASED; x.key.keysym.sym = k; x.key.keysym.scancode = SDL_GetScancodeFromKey(k); SDL_PushEvent(&x); };
  auto padMouse = [](int b, bool down) { SDL_Event x{}; x.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; x.button.button = (Uint8)b; x.button.state = down ? SDL_PRESSED : SDL_RELEASED; x.button.which = 0; SDL_PushEvent(&x); };
  const glm::vec3 SUN = glm::normalize(glm::vec3(0.45f, 0.85f, 0.3f));
  W = gameW ? gameW.get() : menuW.get();
  // building a row, a wall or a floor by dragging (the original's DRAG): the first piece goes down on the press; hold the right
  // button and move, whole pieces lined up with the first follow the crosshair on the surface you started on; letting go builds them
  struct Drag { bool on = false; int m = 0, s = 5, k = 1; glm::ivec3 o{0}; double surf = 0; bool valid = false; glm::ivec3 lo{0}, hi{0}; int n = 0; } drag;
  double netPT = 0, netTT = 0;
  auto netTick = [&](double dt) {
    pmsTick(SDL_GetTicks() / 1000.0); { const PmsProg pg = pmsProgress(); menu.pmsCan = pmsCanAsk(); menu.parts.clear();
      for (auto& p : pmsParts()) { Menu::PartRow r; r.id = p.id; r.name = p.name; r.desc = p.desc; r.size = p.size; r.has = pmsHas(p.id); if (pg.id == p.id && !r.has) { r.state = pg.state; r.frac = pg.frac; r.err = pg.err; } menu.parts.push_back(r); } }
    if (pmsHas("world")) countriesLoad();
    g_net.lanTick(SDL_GetTicks() / 1000.0, g_srv.on ? g_srv.name : netNameNow(), curInfo.name, g_srv.on ? g_srv.max : 0, g_srv.on && !g_srv.pass.empty(), g_srv.on);
    menu.lanRows.clear(); for (auto& g : g_net.lan) { Menu::LanRow r; r.addr = g.ip + (g.port == NET_PORT ? std::string() : ":" + std::to_string(g.port)); r.name = g.name; r.world = g.world; r.players = g.players; r.max = g.max; r.locked = g.locked; r.server = g.server; menu.lanRows.push_back(r); }
    if (g_mig.on && play && gameW && g_life) { const double now = SDL_GetTicks() / 1000.0, el = now - g_mig.t0;
      if (el > 90) { g_mig.on = false; g_hr.clear(); g_netWorld = false; leaveWorld(); menu.netStatus = "انقطع الاتصال باللعبة وما قدر أحد يكمل الاستضافة"; menu.go(Menu::NET); }
      else if (g_mig.rank == 0) { std::string err; if (g_net.host(NET_PORT, err)) {   // I am the host now: the world stays, and it is kept as one of my worlds
          g_mig.on = false; g_netWorld = false; g_hr.clear(); savePath = worldsDir + slug() + ".sav"; curInfo.name = curInfo.name.empty() ? "لعبة جماعية" : curInfo.name; saveGame(cfg, *play); jrnOpen(savePath);
          const auto ips = Net::localIPs(); menu.netRole = 1; menu.netInfo = "مفتوحة للشبكة · العنوان " + (ips.empty() ? std::string("هذا الجهاز") : ips[0]) + ":" + std::to_string(NET_PORT);
          play->toast = "صرت أنت المستضيف، اللعبة كملت بدون توقف"; play->toastT = 4; g_life->chatAdd("", "صرت المستضيف الجديد"); logf("net: promoted to host"); }
        else if (el > 10) g_mig.rank = -2; }   // can't open the port: the next one will
      else if (now - g_mig.lastTry > 3) { g_mig.lastTry = now; int k = std::min((int)g_hr.size() - 1, std::max(0, (int)(el / 15)));   // the first heir, then (if it doesn't come up) the next
        if (g_mig.rank >= 0 && k >= g_mig.rank) { g_mig.rank = 0; }
        else if (k >= 0 && k < (int)g_hr.size() && g_hr[k].id != g_netMe) { std::string err; if (g_net.join(g_hr[k].ip, err)) { g_net.send(0, "hellom " + std::to_string(NET_PROTO) + " " + lookHex() + " " + netNameNow()); g_mig.on = false; play->toast = "رجعنا للعبة"; play->toastT = 3; g_life->chatAdd("", "رجعنا للعبة · المستضيف الحين " + g_hr[k].name); logf("net: rejoined %s", g_hr[k].ip.c_str()); } } } }
    if (g_net.role == Net::NONE) { if (g_vc.cap) { SDL_CloseAudioDevice(g_vc.cap); g_vc.cap = 0; } g_vc.talk = false; return; }
    if (g_vc.cap) { int16_t tmp[4096]; Uint32 got; while ((got = SDL_DequeueAudio(g_vc.cap, tmp, sizeof tmp)) > 0) if (g_vc.talk) g_vc.buf.insert(g_vc.buf.end(), tmp, tmp + got / 2);
      const size_t chunk = (size_t)(VC_RATE * .08); const int ch = (int)std::max(1.0, statValue("vch"));
      while (g_vc.buf.size() >= chunk) { const std::string pk = vcPack(g_vc.buf.data(), chunk, g_vc.radioTx, ch); g_vc.buf.erase(g_vc.buf.begin(), g_vc.buf.begin() + chunk); if (g_net.role == Net::HOST) g_net.sendAll("v 0 " + pk.substr(2)); else if (g_netWorld) g_net.send(0, pk); } }
    std::vector<NetMsg> ms; std::vector<NetEvent> evs; g_net.poll(ms, evs);
    auto lost = [&](const std::string& why) { const bool was = g_netWorld; g_net.stop(); g_netWorld = false; menu.netRole = 0; menu.netBusy = false; if (was) leaveWorld(); menu.netStatus = why; menu.go(Menu::NET); logf("net: closed: %s", why.c_str()); };
    for (auto& ev : evs) {
      if (ev.kind == 2 && g_life) { for (size_t i = 0; i < g_life->remotes.size(); i++) if (g_life->remotes[i].id == ev.id) { g_life->chatAdd("", g_life->remotes[i].name + " طلع من اللعبة"); g_life->remotes.erase(g_life->remotes.begin() + i); break; } g_net.sendAll("l " + std::to_string(ev.id)); }
      if (ev.kind == 3) { if (g_netWorld && play && gameW && g_life) { int rank = -1; for (size_t i = 0; i < g_hr.size(); i++) if (g_hr[i].id == g_netMe) rank = (int)i;
          if (!g_hr.empty() && rank >= 0) { g_mig.on = true; g_mig.t0 = SDL_GetTicks() / 1000.0; g_mig.lastTry = -9; g_mig.rank = rank; g_life->remotes.clear();
            play->toast = rank == 0 ? "صاحب اللعبة طلع… أنت صرت المستضيف الجديد" : "صاحب اللعبة طلع… ننقل اللعبة إلى " + g_hr[0].name; play->toastT = 4; logf("net: host gone, migrating (rank %d)", rank); return; } }
        lost(ev.why); return; } }
    for (auto& m : ms) {
      if (m.d.size() > 2 && m.d[0] == 'v' && m.d[1] == ' ' && g_life && play) {   // a voice: "v [id] radio ch <bytes>"
        size_t p = 2; auto field = [&]() { const size_t e2 = m.d.find(' ', p); const std::string f = m.d.substr(p, e2 - p); p = e2 == std::string::npos ? m.d.size() : e2 + 1; return f; };
        int id = m.from; if (g_net.role != Net::HOST) id = std::atoi(field().c_str()); const bool radio = field() == "1"; const int ch = std::atoi(field().c_str()); if (p > m.d.size()) continue;
        if (g_net.role == Net::HOST) g_net.sendAll("v " + std::to_string(m.from) + " " + m.d.substr(2), m.from); if (id == g_netMe && g_net.role != Net::HOST) continue;
        const Life::Remote* r = g_life->remote(id); const glm::dvec3 me(P.x, P.y, P.z); const bool haveRadio = play->inv.hot[play->inv.sel] == 141 || play->inv.count(141) > 0 || (play->mode == Mode::Creative && std::count(play->inv.hot, play->inv.hot + 10, 141) > 0);
        vcPlay(id, radio, ch, m.d.data() + p, m.d.size() - p, r ? r->name : std::string("لاعب"), r && r->has ? &r->p : nullptr, me, P.yaw, haveRadio, (int)std::max(1.0, statValue("vch"))); continue; }
      std::istringstream is(m.d); std::string t; is >> t; std::string rest; std::getline(is, rest); if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
      if (g_net.role == Net::HOST) {
        if (!play || !g_life || !gameW) continue;
        if (t == "hellom") { int proto = 0; char lk[96] = {0}; int nn = 0; std::sscanf(rest.c_str(), "%d %95s %n", &proto, lk, &nn); const std::string name = nn > 0 && nn <= (int)rest.size() ? rest.substr(nn) : "لاعب";
          g_net.send(m.from, "welcome " + std::to_string(m.from)); g_net.send(m.from, "j 0 " + lookHex() + " " + netNameNow());
          for (auto& r : g_life->remotes) { char b[160]; std::snprintf(b, sizeof b, "j %d %06x,%06x,%06x,%06x,%06x,%06x ", r.id, r.look.skin, r.look.hair, r.look.shirt, r.look.pants, r.look.shoes, r.look.eyes); g_net.send(m.from, b + r.name); }
          g_net.sendAll("j " + std::to_string(m.from) + " " + lk + " " + name, m.from); Life::Remote r; r.id = m.from; r.name = name; r.look = lookOf(lk); g_life->remotes.push_back(r); logf("net: %s came back after the host changed (%d)", name.c_str(), m.from); continue; }
        if (t == "pw") { g_pw[m.from] = rest; continue; }
        if ((t == "hello" || t == "hellom") && g_srv.on) { if (!g_srv.pass.empty() && g_pw[m.from] != g_srv.pass) { g_net.send(m.from, "bye كلمة السر غلط"); continue; }
          if ((int)g_life->remotes.size() + 1 >= g_srv.max) { g_net.send(m.from, "bye السيرفر مليان (" + std::to_string(g_srv.max) + " لاعب)"); continue; } }
        if (t == "hello") { int proto = 0; char lk[96] = {0}; int nn = 0; std::sscanf(rest.c_str(), "%d %95s %n", &proto, lk, &nn); const std::string name = nn > 0 && nn <= (int)rest.size() ? rest.substr(nn) : "لاعب";
          if (proto != NET_PROTO) { g_net.send(m.from, "bye نسختك من اللعبة غير نسخة صاحب اللعبة. حدّث اللعبة"); g_net.kick(m.from); continue; }
          g_net.send(m.from, "welcome " + std::to_string(m.from)); g_net.send(m.from, "world " + netWorldText(cfg, *play));
          g_net.send(m.from, "j 0 " + lookHex() + " " + netNameNow()); for (auto& r : g_life->remotes) { char b[160]; std::snprintf(b, sizeof b, "j %d %06x,%06x,%06x,%06x,%06x,%06x ", r.id, r.look.skin, r.look.hair, r.look.shirt, r.look.pants, r.look.shoes, r.look.eyes); g_net.send(m.from, b + r.name); }
          g_net.sendAll("j " + std::to_string(m.from) + " " + lk + " " + name, m.from);
          Life::Remote r; r.id = m.from; r.name = name; r.look = lookOf(lk); g_life->remotes.push_back(r); g_life->chatAdd("", name + " دخل اللعبة"); logf("net: %s joined (%d)", name.c_str(), m.from); }
        else if (t == "p") { if (Life::Remote* r = g_life->remote(m.from)) { double x, y, z, yw, pt; int fl; if (std::sscanf(rest.c_str(), "%lf %lf %lf %lf %lf %d", &x, &y, &z, &yw, &pt, &fl) == 6) { r->tp = {x, y, z}; if (!r->has) r->p = r->tp; r->has = true; r->tyaw = yw; r->pitch = pt; r->sneak = fl & 1; r->armed = fl & 2; } }
          g_net.sendAll("p " + std::to_string(m.from) + " " + rest, m.from); }
        else if (t == "e") { Chunks::Edit e{}; if (std::sscanf(rest.c_str(), "%d %d %d %d %d %d %d %d", &e.op, &e.x, &e.y, &e.z, &e.s, &e.m, &e.sy, &e.r) == 8) { gameW->applyRemote(e); g_net.sendAll(m.d, m.from); } }
        else if (t == "c") { const Life::Remote* r = g_life->remote(m.from); g_life->chatAdd(r ? r->name : "", rest); g_net.sendAll("c " + std::to_string(m.from) + " " + rest, m.from); }
      } else {
        if (t == "welcome") g_netMe = std::atoi(rest.c_str());
        else if (t == "bye") { if (!g_hr.empty() && g_netWorld) { g_net.stop(); std::vector<NetEvent> e1{{3, 0, rest}}; (void)e1; int rank = -1; for (size_t i = 0; i < g_hr.size(); i++) if (g_hr[i].id == g_netMe) rank = (int)i; if (rank >= 0) { g_mig.on = true; g_mig.t0 = SDL_GetTicks() / 1000.0; g_mig.lastTry = -9; g_mig.rank = rank; g_life->remotes.clear(); play->toast = rank == 0 ? "صاحب اللعبة طلع… أنت صرت المستضيف الجديد" : "صاحب اللعبة طلع… ننقل اللعبة إلى " + g_hr[0].name; play->toastT = 4; return; } } lost(rest.empty() ? "انقطع الاتصال باللعبة" : rest); return; }
        else if (t == "world") {   // the host's world: made here from its settings, with every change; it isn't kept as one of your worlds
          const std::string file = prefDir + "net-world.sav"; { std::ofstream f(file, std::ios::binary); f << m.d.substr(6); }
          WorldCfg c = argCfg; readCfg(file, c); WorldInfo wi; if (readWorldInfo(file, wi)) curInfo = wi; const std::string keepMode = modeArg; modeArg.clear(); startWorld(c, file, true); modeArg = keepMode; savePath.clear();
          if (play) play->mode = curInfo.mode == 'c' ? Mode::Creative : Mode::Survival; g_netWorld = true; menu.netRole = 2; menu.netBusy = false; menu.netStatus.clear(); menu.netInfo = "متصل بلعبة " + g_net.hostAddr; logf("net: world %d bytes", (int)m.d.size()); }
        else if (!g_life || !gameW || !g_netWorld) continue;
        else if (t == "j") { int id = 0; char lk[96] = {0}; int nn = 0; std::sscanf(rest.c_str(), "%d %95s %n", &id, lk, &nn); if (id == g_netMe) continue; const std::string name = nn > 0 && nn <= (int)rest.size() ? rest.substr(nn) : "لاعب";
          Life::Remote* r = g_life->remote(id); if (!r) { g_life->remotes.push_back(Life::Remote()); r = &g_life->remotes.back(); r->id = id; if (id != 0 || g_life->remotes.size() > 1) g_life->chatAdd("", name + " دخل اللعبة"); } r->name = name; r->look = lookOf(lk); }
        else if (t == "l") { const int id = std::atoi(rest.c_str()); for (size_t i = 0; i < g_life->remotes.size(); i++) if (g_life->remotes[i].id == id) { g_life->chatAdd("", g_life->remotes[i].name + " طلع من اللعبة"); g_life->remotes.erase(g_life->remotes.begin() + i); break; } }
        else if (t == "p") { int id; double x, y, z, yw, pt; int fl; if (std::sscanf(rest.c_str(), "%d %lf %lf %lf %lf %lf %d", &id, &x, &y, &z, &yw, &pt, &fl) == 7) if (Life::Remote* r = g_life->remote(id)) { r->tp = {x, y, z}; if (!r->has) r->p = r->tp; r->has = true; r->tyaw = yw; r->pitch = pt; r->sneak = fl & 1; r->armed = fl & 2; } }
        else if (t == "e") { Chunks::Edit e{}; if (std::sscanf(rest.c_str(), "%d %d %d %d %d %d %d %d", &e.op, &e.x, &e.y, &e.z, &e.s, &e.m, &e.sy, &e.r) == 8) gameW->applyRemote(e); }
        else if (t == "c") { const size_t sp = rest.find(' '); const int id = std::atoi(rest.c_str()); const Life::Remote* r = g_life->remote(id); g_life->chatAdd(r ? r->name : "", sp == std::string::npos ? "" : rest.substr(sp + 1)); }
        else if (t == "hr") { g_hr.clear(); std::istringstream hs(rest); std::string w; while (hs >> w) { const size_t a = w.find('|'), b = w.find('|', a + 1); if (a == std::string::npos || b == std::string::npos) continue; NetHeir h; h.id = std::atoi(w.substr(0, a).c_str()); h.ip = w.substr(a + 1, b - a - 1); h.name = w.substr(b + 1); for (char& ch : h.name) if (ch == '_') ch = ' '; g_hr.push_back(h); } }
        else if (t == "t") { double tod; int day, wx; if (std::sscanf(rest.c_str(), "%lf %d %d", &tod, &day, &wx) == 3) { if (std::fabs(tod - g_life->tod) > .01) g_life->tod = tod; g_life->day = day; if (g_life->wx != wx) { g_life->wx = wx; g_life->wxT = 1e9; } } }
      } }
    if (state == ST_GAME && play && g_life && (g_net.role == Net::HOST || g_netWorld)) {   // where I am, ten times a second; the host's time every five seconds
      netPT += dt; if (netPT >= .1) { netPT = 0; char b[160]; const int fl = (P.snk > .5 ? 1 : 0) | (g_life->armed() ? 2 : 0);
        if (g_net.role == Net::HOST) { std::snprintf(b, sizeof b, "p 0 %.3f %.3f %.3f %.4f %.4f %d", P.x, P.smoothY, P.z, P.yaw, P.pitch, fl); g_net.sendAll(b); }
        else { std::snprintf(b, sizeof b, "p %.3f %.3f %.3f %.4f %.4f %d", P.x, P.smoothY, P.z, P.yaw, P.pitch, fl); g_net.send(0, b); } }
      if (g_net.role == Net::HOST && netTT + dt >= 5) { std::string hr = "hr"; for (auto& r : g_life->remotes) { const std::string ip = g_net.peerIP(r.id); if (!ip.empty()) { std::string nm = r.name; for (char& ch : nm) if (ch == '|' || ch == ' ') ch = '_'; hr += " " + std::to_string(r.id) + "|" + ip + "|" + nm; } } g_net.sendAll(hr); }
      if (g_net.role == Net::HOST) { netTT += dt; if (netTT >= 5) { netTT = 0; char b[96]; std::snprintf(b, sizeof b, "t %.5f %d %d", g_life->tod, g_life->day, g_life->wx); g_net.sendAll(b); } } }
  };
  auto chatSend = [&](const std::string& txt) { if (txt.empty() || !g_life) return; g_life->chatAdd(netNameNow(), txt); if (g_net.role == Net::HOST) g_net.sendAll("c 0 " + txt); else if (g_netWorld) g_net.send(0, "c " + txt); };
  Uint32 netLast = SDL_GetTicks();
  while (running) {
    frame++;
    { std::vector<std::function<void()>> fin; { std::lock_guard<std::mutex> g(asyncM); fin.swap(asyncDone); } for (auto& f : fin) f(); }   // the network's answers (islands)
    { const Uint32 nn = SDL_GetTicks(); netTick((nn - netLast) / 1000.0); netLast = nn; }   // first in the frame: a world from the host starts before anything holds the old one
    const bool inGame = state == ST_GAME && play; int& hot = *hotp;
    SDL_Event e; bool kJumpTap = false;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL2_ProcessEvent(&e);
      if (state == ST_GAME && g_life && g_life->vOpenNum_ >= 0) {   // talking to a villager: the keys write to it
        if (e.type == SDL_TEXTINPUT) { g_life->vText(e.text.text); continue; }
        if (e.type == SDL_KEYDOWN) { if (e.key.keysym.sym != SDLK_F11) g_life->vKey(e.key.keysym.sym); continue; }
        if (e.type == SDL_KEYUP) { keys[e.key.keysym.scancode] = false; continue; } }
      if (state == ST_GAME && g_life && g_life->elTyping()) {   // a device's settings card: the keys write into it (the neon sign's words)
        if (e.type == SDL_TEXTINPUT) { g_life->elText(e.text.text); continue; }
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym != SDLK_F11) { g_life->elKey(e.key.keysym.sym); continue; }
        if (e.type == SDL_KEYUP) { keys[e.key.keysym.scancode] = false; continue; } }
      if (state == ST_GAME && g_map && g_map->typing()) {   // naming a territory on the map: the keys write its name
        if (e.type == SDL_TEXTINPUT) { g_map->textIn(e.text.text); continue; }
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym != SDLK_F11) { g_map->keyIn(e.key.keysym.sym); continue; }
        if (e.type == SDL_KEYUP) { keys[e.key.keysym.scancode] = false; continue; } }
      if (state == ST_GAME && g_life && g_life->chatOpen) {   // typing in the chat: the keys write, nothing else happens
        if (e.type == SDL_TEXTINPUT) { if (g_life->chatInput.size() < 300) g_life->chatInput += e.text.text; continue; }
        if (e.type == SDL_KEYDOWN) { const SDL_Keycode k = e.key.keysym.sym;
          if (k == SDLK_RETURN || k == SDLK_KP_ENTER) { chatSend(g_life->chatInput); g_life->chatInput.clear(); g_life->chatOpen = false; }
          else if (k == SDLK_ESCAPE) { g_life->chatInput.clear(); g_life->chatOpen = false; }
          else if (k == SDLK_BACKSPACE) { std::string& t = g_life->chatInput; while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back(); if (!t.empty()) t.pop_back(); }
          continue; }
        if (e.type == SDL_KEYUP) { keys[e.key.keysym.scancode] = false; continue; }
        if (e.type == SDL_MOUSEBUTTONDOWN) continue; }
      if (state == ST_GAME && home.on) {   // an island's main menu: only its buttons (and the window's keys)
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym != SDLK_F11) continue; if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEWHEEL) continue; }
      if (state == ST_GAME && g_life && g_life->cityOn && !pauseOpen && !g_life->chatOpen) {   // مدينتي: the mouse and keys build the city
        if (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP) { g_life->cityMouse(e.button.button == SDL_BUTTON_LEFT ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 3 : 2, e.type == SDL_MOUSEBUTTONDOWN); continue; }
        if (e.type == SDL_MOUSEMOTION) { g_life->cityMotion((float)e.motion.xrel); continue; }
        if (e.type == SDL_MOUSEWHEEL) { g_life->cityWheel((float)e.wheel.y); continue; }
        if (e.type == SDL_KEYDOWN) { const SDL_Keycode k = e.key.keysym.sym; if (g_life->cityKey(k)) continue; if (k != SDLK_ESCAPE && k != SDLK_F11 && k != SDLK_RETURN && k != SDLK_KP_ENTER && k != SDLK_F2) continue; }
        if (e.type == SDL_KEYUP) { keys[e.key.keysym.scancode] = false; continue; } }
      if (state == ST_GAME && g_life && e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER) && locked && play && !play->station && !g_life->stFrozen() && !g_life->dead && (g_net.role == Net::HOST || g_netWorld)) {
        g_life->chatOpen = true; g_life->chatInput.clear(); SDL_StartTextInput(); std::fill(keys.begin(), keys.end(), false); continue; }   // Enter: write to the others
      if (e.type == SDL_QUIT) { running = false; trophiesSave(); }
      else if (e.type == SDL_CONTROLLERDEVICEADDED) { if (!pad) pad = SDL_GameControllerOpen(e.cdevice.which); }
      else if (e.type == SDL_CONTROLLERDEVICEREMOVED) { if (pad && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)) == e.cdevice.which) { SDL_GameControllerClose(pad); pad = nullptr; } }
      else if (e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_CONTROLLERBUTTONUP) { const bool dn = e.type == SDL_CONTROLLERBUTTONDOWN;
        switch (e.cbutton.button) { case SDL_CONTROLLER_BUTTON_A: padKey(SDLK_SPACE, dn); break; case SDL_CONTROLLER_BUTTON_B: padKey(SDLK_LSHIFT, dn); break; case SDL_CONTROLLER_BUTTON_X: padKey(SDLK_r, dn); break;
          case SDL_CONTROLLER_BUTTON_Y: padKey(SDLK_e, dn); break; case SDL_CONTROLLER_BUTTON_START: padKey(SDLK_ESCAPE, dn); break; case SDL_CONTROLLER_BUTTON_BACK: padKey(SDLK_m, dn); break;
          case SDL_CONTROLLER_BUTTON_LEFTSTICK: padKey(SDLK_LCTRL, dn); break; case SDL_CONTROLLER_BUTTON_DPAD_UP: padKey(SDLK_n, dn); break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: padKey(SDLK_q, dn); break;
          case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: if (dn) { SDL_Event x{}; x.type = SDL_MOUSEWHEEL; x.wheel.y = e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSHOULDER ? 1 : -1; SDL_PushEvent(&x); } break;
          default: break; } }
      else if (e.type == SDL_KEYDOWN && introCovers()) { if (!e.key.repeat) introSkip(); }   // the boot / splash: any key skips
      else if (e.type == SDL_KEYDOWN && g_cartBig) { if (e.key.keysym.sym == SDLK_ESCAPE) cartClose(); else if (e.key.keysym.sym == SDLK_SPACE && !e.key.repeat) cartToggle(); }   // the cartoon big: Esc closes, Space pauses
      else if (e.type == SDL_KEYUP && e.key.keysym.sym == SDLK_y && g_vc.talk) { keys[e.key.keysym.scancode] = false; g_vc.talk = false;
        if (!g_vc.buf.empty()) { const std::string pk = vcPack(g_vc.buf.data(), g_vc.buf.size(), g_vc.radioTx, (int)std::max(1.0, statValue("vch"))); if (g_net.role == Net::HOST) g_net.sendAll("v 0 " + pk.substr(2)); else if (g_netWorld) g_net.send(0, pk); } g_vc.buf.clear(); g_vc.radioTx = false; }
      else if (e.type == SDL_KEYUP && e.key.keysym.sym == SDLK_F3) { if (inGame && !f3Used) f3Info = !f3Info; f3Down = false; }   // F3 alone: the info; F3+G: the borders
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F3) { if (!e.key.repeat) { f3Down = true; f3Used = false; } }
      else if (e.type == SDL_KEYDOWN && f3Down && e.key.keysym.sym == SDLK_g) { if (!e.key.repeat) { f3Used = true; f3Borders = !f3Borders; if (play) { play->toast = f3Borders ? "حدود الشنك: ظاهرة" : "حدود الشنك: مخفية"; play->toastT = 2; } } }
      else if (e.type == SDL_KEYDOWN) { keys[e.key.keysym.scancode] = true;
        if (!e.key.repeat) {
          if (e.key.keysym.sym == SDLK_y && inGame && locked && g_life && !g_life->chatOpen) {   // push to talk
            if (g_net.role == Net::NONE) { play->toast = "المحادثة الصوتية تشتغل لما تلعب مع غيرك أونلاين"; play->toastT = 2.5; }
            else { std::string why; if (vcMic(why)) { g_vc.talk = true; g_vc.radioTx = play->inv.hot[play->inv.sel] == 141; g_vc.buf.clear(); if (g_vc.cap) SDL_ClearQueuedAudio(g_vc.cap); } else { play->toast = why; play->toastT = 2.5; } } }
          if (e.key.keysym.sym == SDLK_r && inGame && locked && play && play->inv.hot[play->inv.sel] == 141 && !(g_life && g_life->driving())) { const int ch = (int)std::max(1.0, statValue("vch")) % 9 + 1; stat("vch", ch - statValue("vch")); trophiesSave(); play->toast = "القناة " + std::to_string(ch); play->toastT = 2; continue; }
          if (e.key.keysym.sym == SDLK_F5 && inGame && g_life) { g_life->camView = (g_life->camView + 1) % 3; play->toast = g_life->camView == 0 ? "منظور: من عيونك" : g_life->camView == 1 ? "منظور: من ورا" : "منظور: من قدام"; play->toastT = 1.5; }
          if (e.key.keysym.sym == SDLK_F11) { set.fullscreen = !(SDL_GetWindowFlags(AW.win) & SDL_WINDOW_FULLSCREEN_DESKTOP); SDL_SetWindowFullscreen(AW.win, set.fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); saveSettings(settingsFile, set); }
          if (inGame && g_map && (e.key.keysym.sym == SDLK_m || e.key.keysym.sym == SDLK_j) && !pauseOpen && !play->station) {   // the map (JourneyMap): the mouse is free while it is open
            if (!g_map->open) { g_map->openMap(mapMe()); locked = false; SDL_SetRelativeMouseMode(SDL_FALSE); } else { g_map->closeMap(); locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); } }
          else if (inGame && g_life && g_life->smOpen && (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_k)) { g_life->smOpen = false; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); }
          else if (inGame && g_life && g_life->lvOpen && (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_l)) { g_life->lvOpen = false; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); }
          else if (inGame && g_life && g_life->injOpen && e.key.keysym.sym == SDLK_ESCAPE) { g_life->injOpen = false; }
          else if (inGame && g_life && g_life->troOpen && (e.key.keysym.sym == SDLK_ESCAPE || e.key.keysym.sym == SDLK_t)) { g_life->troOpen = false; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); }
          else if (e.key.keysym.sym == SDLK_ESCAPE && inGame && g_map && g_map->open) { g_map->closeMap(); locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); }
          else if (inGame && g_map && locked && !play->station && e.key.keysym.sym == SDLK_BACKSLASH) { set.mapMini = !set.mapMini; saveSettings(settingsFile, set); play->toast = set.mapMini ? "الخريطة الصغيرة ظاهرة" : "الخريطة الصغيرة مخفية"; play->toastT = 2; }
          else if (inGame && g_map && locked && !play->station && (e.key.keysym.sym == SDLK_LEFTBRACKET || e.key.keysym.sym == SDLK_RIGHTBRACKET)) { static const int Z[6] = {1, 2, 3, 4, 6, 8}; int i = 3; for (int q = 0; q < 6; q++) if (Z[q] == set.mapZoom) i = q;
            i = std::clamp(i + (e.key.keysym.sym == SDLK_RIGHTBRACKET ? 1 : -1), 0, 5); set.mapZoom = Z[i]; saveSettings(settingsFile, set); play->toast = "الخريطة الصغيرة: " + std::to_string(set.mapZoom) + " بكسل لكل بلوكة"; play->toastT = 2; }
          else if (inGame && g_map && locked && !play->station && e.key.keysym.sym == SDLK_b) { Waypoint& w = g_map->addWaypoint(P.x, P.z, P.y); play->toast = w.name + " انحفظت · عدّلها من الخريطة (M)"; play->toastT = 3; }
          else if (e.key.keysym.sym == SDLK_ESCAPE && inGame && devPreview) { devPreview = false; g_hideHud = false; locked = false; pauseOpen = true; menu.go(Menu::PAUSE); SDL_SetRelativeMouseMode(SDL_FALSE); }
          else if (e.key.keysym.sym == SDLK_ESCAPE) {
            if (inGame) { if (play->station) { play->closeStation(); openUI(false); }
              else if (!pauseOpen) { locked = false; pauseOpen = true; menu.inGame = true; menu.gameMode = play->mode == Mode::Survival ? 's' : 'c'; menu.go(Menu::PAUSE); SDL_SetRelativeMouseMode(SDL_FALSE); }
              else if (menu.scr == Menu::PAUSE) hooks.resume(); else menu.go(Menu::PAUSE); }
            else if (state == ST_MENU && !benchResult.empty()) benchResult.clear();
            else if (state == ST_MENU && menu.scr != Menu::MAIN) menu.go(menu.scr == Menu::NEWW ? Menu::WORLDS : Menu::MAIN); }
          if (e.key.keysym.sym == SDLK_F8 && state == ST_MENU && !bench.on) hooks.benchmark();
          if (inGame && g_life && g_life->inCar() && locked && !play->station && (e.key.keysym.sym == SDLK_SPACE) && !e.key.repeat) g_life->driveKey(SDLK_SPACE, true);   // the hand brake: a tap
          if (inGame && e.key.keysym.sym == SDLK_e && (locked || play->station) && !(g_life && g_life->inCar() && !play->station)) { if (play->station) play->closeStation(); else play->openStation('i'); openUI(play->station != 0); }
          if (inGame && e.key.keysym.sym == SDLK_c && !play->station && !(g_life && g_life->driving()) && (locked || buildOpen || !drive.empty())) { buildOpen = !buildOpen; locked = !buildOpen && drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); }   // C: the build settings
          if (inGame && buildOpen && e.key.keysym.sym == SDLK_ESCAPE) { buildOpen = false; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); continue; }
          if (inGame && e.key.keysym.sym == SDLK_q && locked && !play->station) play->throwHeld((SDL_GetModState() & KMOD_CTRL) != 0);
          if (inGame && g_life && !play->station && (locked || g_life->dead || !drive.empty()) && e.key.keysym.sym != SDLK_ESCAPE) { g_life->key(e.key.keysym.sym, lifeIO());
            if ((g_life->troOpen || g_life->lvOpen || g_life->smOpen || g_life->cplOpen || g_life->elCfgOpen || g_life->injOpen) && locked) { locked = false; play->releaseBreak(); SDL_SetRelativeMouseMode(SDL_FALSE); }
            else if (!locked && e.key.keysym.sym == SDLK_g && !g_life->cplOpen && g_life->inTrain()) { locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); } }   // R reload · N fire mode · Enter / Space on the death screen
          if (inGame && locked && !play->station) {
            if (e.key.keysym.scancode == SDL_SCANCODE_0) hot = 9; if (e.key.keysym.scancode == SDL_SCANCODE_MINUS) hot = 10;
            if (e.key.keysym.scancode >= SDL_SCANCODE_1 && e.key.keysym.scancode <= SDL_SCANCODE_9) hot = e.key.keysym.scancode - SDL_SCANCODE_1;
            { static const int ORD[8] = {5, 6, 7, 0, 1, 2, 3, 4}; int at = 0; for (int q = 0; q < 8; q++) if (ORD[q] == play->sizeI) at = q;   // 1 / 5 / 10 cm pieces, then 20 cm .. 1 m
              if (e.key.keysym.sym == SDLK_z) play->sizeI = ORD[std::max(0, at - 1)]; if (e.key.keysym.sym == SDLK_x) play->sizeI = ORD[std::min(7, at + 1)]; }
            if (e.key.keysym.scancode == SDL_SCANCODE_SPACE) { const double now = SDL_GetTicks() / 1000.0; if (now - lastSpace < 0.3 && play->mode == Mode::Creative) { P.fly = !P.fly; P.vy = 0; lastSpace = -1; } else lastSpace = now; kJumpTap = true; } }
        } }
      else if (e.type == SDL_KEYUP) { keys[e.key.keysym.scancode] = false; if (g_life && (e.key.keysym.sym == SDLK_h || e.key.keysym.sym == SDLK_SPACE)) g_life->driveKey(e.key.keysym.sym, false); if (g_life && ((e.key.keysym.sym == SDLK_UP && g_life->liftDir > 0) || (e.key.keysym.sym == SDLK_DOWN && g_life->liftDir < 0))) g_life->liftDir = 0; }
      else if (inGame && e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) { play->releaseBreak(); if (g_life) { g_life->leftUp(); if (g_life->liftDir < 0) g_life->liftDir = 0; } }
      else if (inGame && e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_RIGHT) { if (g_life) { g_life->rightUp(); if (g_life->liftDir > 0) g_life->liftDir = 0; }
        if (drag.on && drag.valid && drag.n > 1) { int built = 0; bool shortOf = false; const bool sv = play->mode == Mode::Survival;   // letting go: the row / wall / floor goes up
          for (int y = drag.lo.y; y < drag.hi.y && !shortOf; y += drag.s) for (int z = drag.lo.z; z < drag.hi.z && !shortOf; z += drag.s) for (int x = drag.lo.x; x < drag.hi.x && !shortOf; x += drag.s) {
            if (x == drag.o.x && y == drag.o.y && z == drag.o.z) continue; if (pBoxOverlap(x, y, z, drag.s)) continue;
            if (sv && !(play->inv.hot[play->inv.sel] == drag.m && play->inv.hn[play->inv.sel] > 0)) { shortOf = true; break; }
            if (gameW->place(x, y, z, drag.s, drag.m)) { built++; if (sv) play->inv.takeHand(play->mode); } }
          if (built) { stat("plc", built); if (g_life) g_life->sound("place", nullptr, .7f, .9f); } if (shortOf) { play->toast = "خلصت القطع اللي معك"; play->toastT = 2.5; } }
        drag = Drag(); }
      else if (inGame && e.type == SDL_MOUSEMOTION && locked && !play->station) { const double k = 0.0025 * set.sens; P.yaw -= e.motion.xrel * k; P.pitch = std::max(-1.55, std::min(1.55, P.pitch - e.motion.yrel * k * (set.invertY ? -1 : 1))); }
      else if (inGame && e.type == SDL_MOUSEWHEEL && locked && !play->station) { if (!(g_life && e.wheel.y && g_life->gunWheel(e.wheel.y))) hot = ((hot - e.wheel.y) % 9 + 9) % 9; }
      else if (inGame && e.type == SDL_MOUSEBUTTONDOWN && locked && !play->station && !(g_life && g_life->stFrozen())) {
        const Play::Aim A = aimNow();
        const LifeIO lio = lifeIO(); const double aimD = A.ok ? glm::length(glm::dvec3(A.p.x * C, A.p.y * C, A.p.z * C) - lio.eye) : 6;
        if (g_life && g_life->remoteHeld() && !g_life->driving() && (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT)) g_life->liftDir = e.button.button == SDL_BUTTON_RIGHT ? 1 : -1;   // the lift's remote: right raises, left lowers
        else if (e.button.button == SDL_BUTTON_LEFT) { if (!(g_life && g_life->leftDown(lio))) play->pressBreak(A); }
        else if (e.button.button == SDL_BUTTON_RIGHT) { const bool sneak = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
          const Block* bb = A.ok ? gameW->blockAt(A.x, A.y, A.z) : nullptr;
          if (g_life && bb && !sneak && (bb->m == 121 || bb->m == 712)) g_life->useBed(*bb);   // the bed: lie down (your way back), sleep through the night
          else if (g_life && (g_life->aimCell = glm::ivec3(A.x, A.y, A.z), g_life->aimOk = A.ok, g_life->aimNy = A.ny, g_life->aimN = glm::ivec3(A.nx, A.ny, A.nz), g_life->rightDown(lio, A.ok, aimD))) { if ((g_life->elCfgOpen || g_life->injOpen) && locked) { locked = false; play->releaseBreak(); SDL_SetRelativeMouseMode(SDL_FALSE); } }
          else if (!sneak && play->use(A)) openUI(true); else { const int pm = play->inv.hot[play->inv.sel]; const int seq0 = gameW->placeSeq; if (play->place(A, [&](int x, int y, int z, int s) { return pBoxOverlap(x, y, z, s); }) && g_life) { g_life->sound("place", nullptr, .6f); g_life->onPlaced(pm);
            { const Chunks::Edit& le = gameW->lastPlaced; drag = Drag();   // a whole cube of a plain block: it can drag
              if (gameW->placeSeq != seq0 && pm > 0 && pm < NMATS && MATS[pm].k == 0 && le.m == pm && (le.sy == 0 || le.sy == le.s)) { const int n3[3] = {A.nx, A.ny, A.nz}; const int k = A.nx ? 0 : A.ny ? 1 : 2; const int o3[3] = {le.x, le.y, le.z};
                drag.on = true; drag.m = pm; drag.s = le.s; drag.k = k; drag.o = {le.x, le.y, le.z}; drag.surf = n3[k] > 0 ? o3[k] : o3[k] + le.s; } }
            if (pm == LIFT && gameW->placeSeq != seq0 && gameW->lastPlaced.m == LIFT) g_life->liftPlaced(gameW->lastPlaced.x, gameW->lastPlaced.y, gameW->lastPlaced.z);   // its remote in your hand, and it unfolds
            stat("plc"); if (pm > 0 && pm < NMATS) { const char* nm = MAT_NAME[pm]; if (std::strstr(nm, "زجاج")) stat("pGlass"); if (std::strstr(nm, "مشعل")) stat("pTorch"); if (pm == 635) stat("wire"); } } } }
      }
    }
    // the test driver
    if (!dcmd.empty()) {
      if (dwait > 0) dwait--;
      else while (dpc < dcmd.size()) {
        std::string l = dcmd[dpc++]; char op[32] = {0}; std::sscanf(l.c_str(), "%31s", op); std::string arg = l.size() > strlen(op) ? l.substr(strlen(op) + 1) : "";
        if (!std::strcmp(op, "wait")) { dwait = std::atoi(arg.c_str()); break; }
        if (!std::strcmp(op, "until-ready")) { if (!spawned || !gameW || gameW->pendingJobs() > 0) { dpc--; break; } continue; }
        if (!std::strcmp(op, "until-menu")) { if (!menuW || !menuW->ready(glm::dvec3(menuCfg.spx, 0, menuCfg.spz)) || menuW->pendingJobs() > 0) { dpc--; break; } continue; }
        if (!std::strcmp(op, "shot")) { dshot = arg; break; }
        if (!std::strcmp(op, "quit")) { running = false; break; }
        if (!std::strcmp(op, "mouse")) { float mx, my; std::sscanf(arg.c_str(), "%f %f", &mx, &my); SDL_WarpMouseInWindow(AW.win, (int)mx, (int)my); ImGui::GetIO().AddMousePosEvent(mx, my); continue; }
        if (!std::strcmp(op, "mdown") || !std::strcmp(op, "mup")) { ImGui::GetIO().AddMouseButtonEvent(arg == "right" ? 1 : 0, op[1] == 'd'); dwait = 1; break; }
        if (!std::strcmp(op, "shift")) { ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, arg == "on"); continue; }
        if (!std::strcmp(op, "type")) { ImGui::GetIO().AddInputCharactersUTF8(arg.c_str()); dwait = 1; break; }
        if (!std::strcmp(op, "menu")) { static const std::pair<const char*, Menu::Scr> M[] = {{"main", Menu::MAIN}, {"worlds", Menu::WORLDS}, {"neww", Menu::NEWW}, {"set", Menu::SET}, {"cred", Menu::CRED}, {"pause", Menu::PAUSE}};
          for (auto& [n, sc] : M) if (arg.rfind(n, 0) == 0) menu.go(sc); if (arg == "pause") { menu.inGame = true; locked = false; pauseOpen = true; } continue; }
        if (!std::strcmp(op, "bench")) { hooks.benchmark(); continue; }
        if (!std::strcmp(op, "until-menu-state")) { if (state != ST_MENU || bench.on) { dpc--; break; } continue; }
        if (!std::strcmp(op, "settab")) { /* the settings' section by clicking (see tests) */ continue; }
        if (!std::strcmp(op, "rpg")) { char k[32]; float v = 0; std::sscanf(arg.c_str(), "%31s %f", k, &v); std::string K = k;
          if (K == "on") set.rpg.enabled = v != 0; else if (K == "mode") set.rpg.mode = (int)v; else if (K == "neural") set.rpg.neural = v != 0; else if (K == "sharp") set.rpg.sharpness = v; else if (K == "fg") set.rpg.frameGen = v != 0; else if (K == "stats") set.rpg.showStats = v != 0;
          rpg.s = set.rpg; continue; }
        if (!std::strcmp(op, "dump")) { char file[256], what[16] = "final"; std::sscanf(arg.c_str(), "%255s %15s", file, what); std::vector<uint8_t> px; int w, h;
          if (g_vulkan) continue; rpg.readScene = !std::strcmp(what, "scene"); const bool okb = rpg.readBack(!std::strcmp(what, "final"), px, w, h); rpg.readScene = false; if (okb) { if (FILE* o = std::fopen(file, "wb")) { std::fprintf(o, "P6\n%d %d\n255\n", w, h); for (int y = h - 1; y >= 0; y--) std::fwrite(&px[(size_t)y * w * 3], 1, (size_t)w * 3, o); std::fclose(o); } } continue; }
        if (!std::strcmp(op, "stats")) { std::printf("rpg %dx%d -> %dx%d gpu %.2f ms dyn %.2f trained %d\n", rpg.internalW, rpg.internalH, rpg.outW, rpg.outH, rpg.gpuMs, rpg.dynScale, rpg.neuralTrained()); std::fflush(stdout); continue; }
        if (!std::strcmp(op, "dev")) { if (arg == "pause") { locked = false; pauseOpen = true; menu.inGame = true; menu.go(Menu::PAUSE); } else if (hooks.dev) hooks.dev(arg); logf("dev %s: %s", arg.c_str(), menu.devStatus.c_str()); continue; }   // tests: وضع المطور
        if (!std::strcmp(op, "invscr")) { menu.go(Menu::DEV); menu.invOpen(std::atoi(arg.c_str())); continue; }
        if (!std::strcmp(op, "srv")) { char o2[16] = {0}; int i2 = 0; std::sscanf(arg.c_str(), "%15s %d", o2, &i2); if (hooks.srv) hooks.srv(o2, i2); logf("srv %s: %s · role %d · on %d", arg.c_str(), menu.srvStatus.c_str(), (int)g_net.role, (int)g_srv.on); continue; }
        if (!std::strcmp(op, "scr")) { const int v = std::atoi(arg.c_str()); menu.stPart = v / 100; menu.go((Menu::Scr)(v % 100)); continue; }   // tests: a menu screen (part*100 + screen)
        if (!std::strcmp(op, "mod")) { char id[32] = {0}; int v = 2; std::sscanf(arg.c_str(), "%31s %d", id, &v); stat(std::string("mod_") + id, v - statValue(std::string("mod_") + id)); logf("mod %s = %.0f on %d", id, statValue(std::string("mod_") + id), (int)modOn(id)); continue; }   // tests: a mod (0 not bought · 1 off · 2 on)
        if (!std::strcmp(op, "hold")) { play->inv.hot[play->inv.sel] = std::atoi(arg.c_str()); play->inv.hn[play->inv.sel] = 1; continue; }
        if (!std::strcmp(op, "f3")) { f3Info = arg.find("i") != std::string::npos; f3Borders = arg.find("b") != std::string::npos; continue; }
        if (!std::strcmp(op, "cart")) { if (arg == "big") menu.cartBigAsk = true; else if (arg == "close") cartClose(); else if (arg == "info") logf("cart: state %d %dx%d t %.1f / %.1f playing %d sound %d big %d tex %d", g_cart.state(), g_cart.w, g_cart.h, g_cart.time(), g_cart.length(), (int)g_cart.playing(), (int)g_cart.withSound(), (int)g_cartBig, (int)(g_cartTex != 0)); continue; }
        if (!std::strcmp(op, "island")) { hooks.island(std::atoi(arg.c_str())); continue; }
        if (!std::strcmp(op, "home")) { const int b = std::atoi(arg.c_str()); if (home.on) { home.on = false; if (b == 0 && home.kind == 0 && g_life) g_life->zrPending = true; if (b == 0 && home.kind == 1 && g_life) g_life->cityStart(glm::dvec3(P.x, P.y, P.z)); } continue; }
        if (!std::strcmp(op, "city") && g_life) { char w2[16] = {0}; int a1 = 0, a2 = 0, a3 = 0, a4 = 0, a5 = 0; std::sscanf(arg.c_str(), "%15s %d %d %d %d %d", w2, &a1, &a2, &a3, &a4, &a5);   // tests: city tool T x0 z0 x1 z1 · city sim N · city cam dist yaw
          if (!std::strcmp(w2, "tool")) { g_life->cityTool = a1; g_life->cityApply(a2, a3, a4, a5); } else if (!std::strcmp(w2, "sim")) { for (int i = 0; i < a1; i++) g_life->citySim(); }
          else if (!std::strcmp(w2, "cam")) { g_life->camDistW = a1; g_life->camYawW = a2 / 100.0; } logf("city: money %.0f pop %d jobs %d/%d", g_life->cityMoney, g_life->cityPop, g_life->cityJobsC, g_life->cityJobsI); continue; }
        if (!std::strcmp(op, "isl")) { char o2[16] = {0}, id2[64] = {0}; std::sscanf(arg.c_str(), "%15s %63s", o2, id2); if (!std::strcmp(o2, "new")) { menu.islNewName = "جزيرة الاختبار"; menu.islNewDesc = "وصف"; } std::string idS = id2; if (idS == "first" && !menu.islMine.empty()) idS = menu.islMine[0].id; hooks.isl(o2, idS); logf("isl %s %s: %s · mine %d net %d", o2, idS.c_str(), menu.islStatus.c_str(), (int)menu.islMine.size(), (int)menu.islNet.size()); continue; }
        if (!std::strcmp(op, "netjoin")) { menu.netName = "Joiner"; const size_t sp = arg.find(' '); menu.netPass = sp == std::string::npos ? "" : arg.substr(sp + 1); hooks.netJoin(arg.substr(0, sp)); continue; }
        if (!play) continue;
        if (!std::strcmp(op, "placetest")) {   // tests: build 40 blocks in a row here (the 16-bit id limit used to stop it)
          int ok = 0, big = 0; for (int i = 0; i < 40; i++) { const int x = (int)std::floor(P.x / C) + i * 5 - 100, z = (int)std::floor(P.z / C); const int t = gameW->topSolid(x - ((x % 5) + 5) % 5, z - ((z % 5) + 5) % 5);
            if (const Chunk* c = gameW->chunkAt(x, z)) big = std::max(big, (int)c->b.size()); if (t >= 0 && t + 5 <= HC && gameW->place(x - ((x % 5) + 5) % 5, t, z - ((z % 5) + 5) % 5, 5, 7)) ok++; else logf("placetest miss: t %d at %d %d", t, x, z); }
          logf("placetest: %d/40 placed · biggest chunk list %d", ok, big); continue; }
        if (!std::strcmp(op, "nethost")) { hooks.netHost(); continue; }
        if (!std::strcmp(op, "netsay")) { chatSend(arg); continue; }
        if (!std::strcmp(op, "look")) { std::sscanf(arg.c_str(), "%lf %lf", &P.yaw, &P.pitch); continue; }
        if (!std::strcmp(op, "sea")) {   // tests: go to the nearest sea at least N m deep (the surface above it)
          double want = 20; std::sscanf(arg.c_str(), "%lf", &want); bool found = false;
          for (int r = 16; r < 6000 && !found; r += 16) for (int a = 0; a < 64 && !found; a++) { const double x = P.x + std::cos(a * 0.098) * r, z = P.z + std::sin(a * 0.098) * r;
            if (gameW->world().terrainH((int)std::floor(x / C), (int)std::floor(z / C)) < -want) { P.x = x; P.z = z; P.y = 3; P.smoothY = P.y; found = true; } }
          logf("sea %s at %.1f %.1f", found ? "found" : "not found", P.x, P.z); continue; }
        if (!std::strcmp(op, "pos")) { std::sscanf(arg.c_str(), "%lf %lf %lf", &P.x, &P.y, &P.z); P.smoothY = P.y; P.vx = P.vy = P.vz = 0; continue; }
        if (!std::strcmp(op, "hud")) { g_hideHud = arg == "off"; continue; }
        if (!std::strcmp(op, "life") && g_life && play) {   // tests: life tod T | life wx N | life spawn KIND [dist] | life hold M | life fire | life hp N
          char w2[16] = {0}; double v = 0, v2 = 6; std::sscanf(arg.c_str(), "%15s %lf %lf", w2, &v, &v2);
          if (!std::strcmp(w2, "invtest")) {   // tests: the invented blocks in a row ahead, the first invented creature beside them
            const double fx = -std::sin(P.yaw), fz = -std::cos(P.yaw); int n = 0; for (int i = 0; i < (int)inventions().blocks.size(); i++) { const int x = (int)std::floor((P.x + fx * 3 + fz * (i - 1)) / C / 5) * 5, z = (int)std::floor((P.z + fz * 3 - fx * (i - 1)) / C / 5) * 5; n += gameW->place(x, (int)std::floor(P.y / C) + 5, z, 5, INV_B0 + i, 5, 0); }
            const bool ok = !inventions().mobs.empty() && g_life->invSpawn(0, glm::dvec3(P.x + fx * 5, P.y, P.z + fz * 5)); logf("invtest: %d blocks · creature %d (%s) hp %.0f", n, (int)ok, ok ? g_life->mobName(g_life->mobs.back()).c_str() : "-", ok ? g_life->mobs.back().hp : 0.f); continue; }
          if (!std::strcmp(w2, "sgbuild")) { const int n = g_life->sgBuildTest((int)v); logf("sgbuild: %d blocks · built %d · %s", n, (int)g_life->sgBuilt_.size(), play->toast.c_str()); continue; }
          if (!std::strcmp(w2, "pkwall")) {   // tests: a wall v cells high (5 = 1 m), 3 m ahead, 3 m wide, 40 cm thick
            const double fx = -std::sin(P.yaw), fz = -std::cos(P.yaw); const int y0 = (int)std::floor(P.y / C + .01);
            for (int w = -7; w <= 7; w++) for (int t = 0; t < 2; t++) { const double px = P.x + fx * (3 + t * C) + fz * w * C, pz = P.z + fz * (3 + t * C) - fx * w * C; for (int y = 0; y < (int)v; y++) gameW->place((int)std::floor(px / C), y0 + y, (int)std::floor(pz / C), 1, 3, 1, 0); }
            logf("pkwall %d", (int)v); continue; }
          if (!std::strcmp(w2, "pkinfo")) { logf("pk: st %d pos %.2f %.2f %.2f g %d", PK.st, P.x, P.y, P.z, (int)P.g); continue; }
          if (!std::strcmp(w2, "elec")) {   // tests: a test generator -> a branch (3 W) -> a wall lamp, the rest -> a small battery -> a ceiling lamp; a switch before the wall lamp
            const int bx = (int)std::floor(P.x / C / 5) * 5 + 30, bz = (int)std::floor(P.z / C / 5) * 5 - 20, by = (int)std::floor(P.y / C) + 1;
            const int M[5] = {641, 645, 666, 642, 665}; std::string pr; for (int i = 0; i < 5; i++) pr += std::to_string((int)gameW->place(bx + i * 10, by, bz, 5, M[i], 5, 0));
            using L = blocki::Life::Link; auto K = [&](int i) { return glm::ivec3(bx + i * 10, by, bz); };
            auto add = [&](int a, int ap, int b, int bp) { L l; l.a = K(a); l.ap = ap; l.b = K(b); l.bp = bp; g_life->links.push_back(l); };
            add(0, 0, 1, 0); add(1, 1, 2, 0); add(1, 2, 3, 0); add(3, 1, 4, 0); logf("elec: placed %s, links %d", pr.c_str(), (int)g_life->links.size()); continue; }
          if (!std::strcmp(w2, "elinfo")) { for (auto& D : g_life->elDevs_) logf("el: m %d in %.1f/%.1f out %.1f/%.1f/%.1f act %d e %.0f", D.b.m, D.inW[0], D.inW[1], D.outW[0], D.outW[1], D.outW[2], (int)D.act, g_life->elState(D.k, D.b.m).e); logf("lamps lit %d", (int)g_life->litCount()); continue; }
          if (!std::strcmp(w2, "lamps")) { logf("lamps lit %d", (int)g_life->litCount()); continue; }
          if (!std::strcmp(w2, "tod")) g_life->tod = v; else if (!std::strcmp(w2, "wx")) { g_life->wx = (int)v; g_life->wxT = 1e9; g_life->mixRain = (int)v == 2 ? 1.f : (int)v == 3 ? 1.8f : 0.f; g_life->mixCl = (int)v >= 1 ? 1.f : .25f; g_life->mixDark = (int)v == 3 ? .62f : (int)v == 2 ? .45f : 0.f; }
          else if (!std::strcmp(w2, "spawn")) { const double cp = std::cos(P.pitch); const double x = P.x - std::sin(P.yaw) * v2, z = P.z - std::cos(P.yaw) * v2; (void)cp; g_life->spawn((int)v, glm::dvec3(x, gameW->topSolid((int)std::floor(x / C), (int)std::floor(z / C)) * C, z)); }
          else if (!std::strcmp(w2, "hold")) { play->inv.hot[play->inv.sel] = (int)v; play->inv.hn[play->inv.sel] = 1; }
          else if (!std::strcmp(w2, "fire")) { const LifeIO lio = lifeIO(); g_life->leftDown(lio); g_life->leftUp(); }
          else if (!std::strcmp(w2, "aim")) { const LifeIO lio = lifeIO(); if (v > 0) g_life->rightDown(lio, false, 6); else g_life->rightUp(); }
          else if (!std::strcmp(w2, "hp")) g_life->hurt((float)v, "اختبار");
          else if (!std::strcmp(w2, "car")) { Car c = blocki::designCar(v != 41, std::round(P.yaw / 1.5707963) * 1.5707963); c.p = glm::dvec3(P.x - std::sin(P.yaw) * 6, 0, P.z - std::cos(P.yaw) * 6); c.p.y = gameW->topSolid((int)std::floor(c.p.x / C), (int)std::floor(c.p.z / C)) * C; c.yaw = P.yaw + 0.6; g_life->cars.push_back(c); }
          else if (!std::strcmp(w2, "enter")) { g_life->drivingCar = (int)g_life->cars.size() - 1; }
          else if (!std::strcmp(w2, "rail")) {   // tests: a line ahead (straight, a curve, a fork), a locomotive and two cars on it, the player in the cab
            const double fx = -std::sin(P.yaw), fz = -std::cos(P.yaw); auto at = [&](double f, double r) { const double x = P.x + fx * f + -fz * r, z = P.z + fz * f + fx * r; return glm::dvec3(x, (gameW->topSolid((int)std::floor(x / C), (int)std::floor(z / C)) + 0) * C, z); };
            glm::dvec3 a = at(4, 0); const double y0 = a.y; auto fl = [&](glm::dvec3 p) { p.y = y0 + std::clamp(p.y - y0, -2.0, 2.0); return p; };
            const bool sv = play->mode == Mode::Survival; int ok = 0;
            ok += g_life->trkPlace(a, fl(at(40, 0)), 89, sv); ok += g_life->trkPlace(fl(at(40, 0)), fl(at(76, 0)), 89, sv); ok += g_life->trkPlace(fl(at(76, 0)), fl(at(108, 10)), 89, sv);
            ok += g_life->trkPlace(fl(at(50, 0)), fl(at(80, -12)), 89, sv);   // a fork off the middle of the second piece
            const LifeIO lio0 = lifeIO(); (void)lio0; logf("rail: %d pieces of %d · total %.1f m", ok, 4, [&] { double L = 0; for (auto& t : g_life->tracks) L += t.L; return L; }());
            for (int q = 2; q >= 0; q--) { blocki::Consist c; blocki::TCar tc; tc.m = q == 0 ? 92 : q == 1 ? 95 : 97; c.cars.push_back(tc); c.head = {0, std::min(g_life->tracks[0].L - .5, q == 0 ? 35.0 : q == 1 ? 20.0 : 6.0), 1}; g_life->consPose(c); g_life->trains.push_back(c); (void)q; }
            logf("rail: trains %d", (int)g_life->trains.size()); }
          else if (!std::strcmp(w2, "cab")) {   // tests: sit in the locomotive, couple what touches it from the cab, load the wagons, open the panel
            auto& T = g_life->trains; int li = -1; for (size_t i = 0; i < T.size(); i++) for (size_t j = 0; j < T[i].cars.size(); j++) if (T[i].cars[j].m == 92) { li = (int)i; g_life->drivingTCar = (int)j; }
            g_life->drivingTrain = li; int ec = 0; const int nb = g_life->cplNear(ec); bool ok = false; for (int q = 0; q < 3; q++) { for (int st = 0; st < 400 && g_life->cplNear(ec) < 0; st++) for (size_t i = 0; i < T.size(); i++) if ((int)i != g_life->drivingTrain) { T[i].head.s += .1; g_life->consPose(T[i]); }
              if (g_life->cplNear(ec) < 0) break; const bool c = g_life->cplCouple(); ok = c || ok; logf("cab: couple %d · %s", (int)c, play->toast.c_str()); }
            for (auto& c : T[g_life->drivingTrain].cars) if (c.m != 92) c.load = true; g_life->cplOpen = true;
            logf("cab: near %d coupled %d · trains %d · cars %d · %s", nb, (int)ok, (int)T.size(), (int)T[g_life->drivingTrain].cars.size(), play->toast.c_str()); }
          else if (!std::strcmp(w2, "couple")) {   // tests: couple all trains into one, front to back (as the coupler item would)
            auto& T = g_life->trains; std::sort(T.begin(), T.end(), [](const blocki::Consist& x, const blocki::Consist& y) { return x.head.s > y.head.s; });
            for (size_t q = 1; q < T.size(); q++) T[0].cars.insert(T[0].cars.end(), T[q].cars.begin(), T[q].cars.end()); T.resize(1);
            g_life->consPose(T[0]); logf("couple: %d cars", (int)g_life->trains[0].cars.size()); }
          else if (!std::strcmp(w2, "tap") || !std::strcmp(w2, "hit")) { const Play::Aim A = aimNow(); const LifeIO lio = lifeIO(); const double aimD = A.ok ? glm::length(glm::dvec3(A.p.x * C, A.p.y * C, A.p.z * C) - lio.eye) : 6;
            if (w2[0] == 't') { g_life->aimCell = glm::ivec3(A.x, A.y, A.z); g_life->aimOk = A.ok; g_life->rightDown(lio, A.ok, aimD); } else { g_life->aimCell = glm::ivec3(A.x, A.y, A.z); g_life->aimOk = A.ok; g_life->leftDown(lio); }
            logf("%s: aim %d · tracks %d · trains %d · %s", w2, (int)A.ok, (int)g_life->tracks.size(), (int)g_life->trains.size(), play->toast.c_str()); }
          else if (!std::strcmp(w2, "ars")) { std::string hp; for (auto& m : g_life->mobs) hp += std::to_string((int)m.hp) + (m.burn > 0 ? "b " : m.stun > 0 ? "s " : " "); logf("ars: projs %d fires %d bees %d parts %d · mobs %s · toast %s", (int)g_life->projs_.size(), (int)g_life->fires_.size(), (int)g_life->bees_.size(), (int)g_life->parts_.size(), hp.c_str(), play->toast.c_str()); }
          else if (!std::strcmp(w2, "dg") || !std::strcmp(w2, "dggo")) { auto L = g_life->dgSitesNear(P.x, P.z, 1500); std::sort(L.begin(), L.end(), [&](const blocki::Life::DgSite& a, const blocki::Life::DgSite& b) { return std::hypot(a.x - P.x, a.z - P.z) < std::hypot(b.x - P.x, b.z - P.z); });
            for (size_t i = 0; i < L.size() && i < 8; i++) logf("dg %d: %s at %.0f %.0f y %d · %.0f m · built %d", (int)i, L[i].key.c_str(), L[i].x, L[i].z, L[i].y, std::hypot(L[i].x - P.x, L[i].z - P.z), (int)g_life->dgBuilt_.count(L[i].key));
            if (w2[2] == 'g') { size_t i = (size_t)v; if (v < 0) { for (size_t q = 0; q < L.size(); q++) if (L[q].sg) i = q; } if (i < L.size()) { P.x = L[i].x + v2; P.z = L[i].z + v2; P.y = L[i].y * C + 30; P.smoothY = P.y; P.vx = P.vy = P.vz = 0; P.fly = true; } } }
          else if (!std::strcmp(w2, "sgfill") || !std::strcmp(w2, "sgin")) { blocki::Life::DgSite s; if (g_life->sgSite(s)) { int n = g_life->sgCells(s, w2[2] == 'f', P.x, P.y, P.z); logf("%s: %d · built %d · %s", w2, n, (int)g_life->dgBuilt_.count("stargate"), play->toast.c_str()); if (w2[2] == 'i') { P.smoothY = P.y; P.vx = P.vy = P.vz = 0; P.fly = false; } } }
          else if (!std::strcmp(w2, "drg")) { if (blocki::Mob* d = g_life->drgMob()) logf("dragon: hp %.0f st %d at %.1f %.1f · me %.1f m", d->hp, g_life->drg_.st, d->p.x, d->p.z, std::hypot(d->p.x - P.x, d->p.z - P.z)); else logf("dragon: none · dead %d · genv %d", (int)g_life->drgDead_, cfg.genv); }
          else if (!std::strcmp(w2, "grl")) { auto& L = g_life->grlLm_; logf("grl: lm cols %d count %d org %.1f %.1f mn %.1f %.1f %.1f mx %.1f %.1f %.1f · parcels %d · me %.1f %.1f", (int)L.cols.size(), L.gp ? L.gp->count : -1, L.org.x, L.org.z, L.gp ? L.gp->mn.x : 0, L.gp ? L.gp->mn.y : 0, L.gp ? L.gp->mn.z : 0, L.gp ? L.gp->mx.x : 0, L.gp ? L.gp->mx.y : 0, L.gp ? L.gp->mx.z : 0, (int)g_life->grlP_.size(), P.x, P.z); }
          else if (!std::strcmp(w2, "boat")) {   // tests: a small boat on the nearest sea in front: a hull, a helm, an engine with a boat propeller (or a jet with a battery: v = 1)
            const int bx = (int)std::floor(P.x / C), bz = (int)std::floor(P.z / C) - 30; const int y0 = (int)std::floor((WATER - .4) / C);
            for (int x = -10; x < 15; x += 5) for (int z = -15; z < 20; z += 5) gameW->place(bx + x, y0, bz + z, 5, 5, 3, 0);
            gameW->place(bx, y0 + 3, bz - 10, 5, 695, 5, 0); if (v == 1) { gameW->place(bx, y0 + 3, bz + 10, 5, 705, 5, 0); gameW->place(bx + 5, y0 + 3, bz + 10, 5, 706, 5, 0); } else { gameW->place(bx, y0 + 3, bz + 10, 5, 36, 5, 0); gameW->place(bx, y0 - 5, bz + 15, 5, 702, 5, 0); if (v >= 2) { gameW->place(bx + 5, y0 + 3, bz + 10, 5, 704, 5, 0); gameW->place(bx - 5, y0 + 3, bz + 10, 5, 706, 5, 0); } }
            const LifeIO lio = lifeIO(); g_life->aimCell = glm::ivec3(bx, y0 + 3, bz - 10); g_life->aimOk = true; g_life->rightDown(lio, true, 3); logf("boat: %s · cars %d", play->toast.c_str(), (int)g_life->cars.size());
            if (!g_life->cars.empty()) { auto& c = g_life->cars.back(); logf("boat: boat %d V %.1f A %.1f draft %.2f mass %.0f props %d jets %d · hp %.0f/%.0f engs %d noGear %d noProp %d noBat %d sinks %d · %s", (int)c.boat, c.V, c.A, c.draft, c.mass, c.props, c.jets, c.bHp, c.bTot, c.bEngs, c.bNoGear, c.bNoProp, c.bNoBat, (int)c.sinks, g_life->boatHello(c).c_str()); } }
          else if (!std::strcmp(w2, "zrinfo")) { auto& L = *g_life; int alive = 0; for (auto& m : L.mobs) if (m.hp > 0) alive++; logf("zr: on %d over %d round %d left %d alive %d pts %d kills %d heads %d stations %d custom %d perks %d%d%d%d pups %d hp %.0f dead %d brk %.2f clk %.1f toast %s", (int)L.zr, (int)L.zrOver, L.zrRound, L.zrLeft, alive, L.zrScore, L.zrKills, L.zrHeads, (int)L.zrSt_.size(), (int)L.zrCustom, L.zrPerk[0], L.zrPerk[1], L.zrPerk[2], L.zrPerk[3], (int)L.zrPups_.size(), L.hp, (int)L.dead, L.zrBreak, L.zrClock_, play->toast.c_str()); }
          else if (!std::strcmp(w2, "zrpts")) g_life->zrScore = (int)v;
          else if (!std::strcmp(w2, "zrgo")) { const int i = (int)v; if (i >= 0 && i < (int)g_life->zrSt_.size()) { auto& s = g_life->zrSt_[i]; P.x = s.p.x + std::sin(s.yaw) * v2; P.z = s.p.z + std::cos(s.yaw) * v2; P.y = s.p.y + 1; P.yaw = s.yaw; P.pitch = -.12; logf("zr: at station %d kind %d", i, s.kind); } }
          else if (!std::strcmp(w2, "zrbuy")) g_life->zrBuy();
          else if (!std::strcmp(w2, "zrpup")) { g_life->zrPups_.push_back({(int)v, glm::dvec3(P.x + 3, P.y, P.z), 25.f}); }
          else if (!std::strcmp(w2, "zrhurt")) g_life->hurt((float)v, "test");
          else if (!std::strcmp(w2, "zrkillall")) { for (auto& m : g_life->mobs) if (m.hp > 0 && m.rise <= 0) { m.hp -= 3; m.zhow = 2; g_life->killMob(m); } }
          else if (!std::strcmp(w2, "outfit")) { blocki::outfitOwn((int)v); blocki::outfitSet((int)v); }
          else if (!std::strcmp(w2, "shopbuy")) { std::string why; const bool ok = blocki::shopPay(1500, why); if (ok) blocki::shopStash(39, 1); logf("shop: %d %s cubes %.0f stash %d", (int)ok, why.c_str(), blocki::shopCubes(), (int)blocki::shopStashList().size()); }
          else if (!std::strcmp(w2, "invc")) logf("inv: %d of %d", play->inv.count((int)v), (int)v);
          else if (!std::strcmp(w2, "music")) g_life->musicNow();
          else if (!std::strcmp(w2, "musinfo")) logf("music: %s", g_life->musicInfo().c_str());   // tests: a piece starts now (for where you are)
          else if (!std::strcmp(w2, "zv")) { for (auto& m : g_life->mobs) if (isZombie(m.kind)) { g_life->zVoice(m, v); break; } }
          else if (!std::strcmp(w2, "board") && !g_life->cars.empty()) { g_life->drivingCar = (int)g_life->cars.size() - 1; g_life->cars.back().on = true; logf("board: car %d rail %d", g_life->drivingCar, (int)g_life->cars.back().rail); }
          else if (!std::strcmp(w2, "cinfo")) { for (auto& c : g_life->cars) logf("car: boat %d at %.1f %.2f %.1f sp %.1f hp %.0f · susp %d pit %.3f rol %.3f so %.3f", (int)c.boat, c.p.x, c.p.y, c.p.z, c.sp, c.hp, c.susp, c.pit, c.rol, c.so); }
          else if (!std::strcmp(w2, "vill")) { const double x = P.x - std::sin(P.yaw) * v2, z = P.z - std::cos(P.yaw) * v2; g_life->vSpawn(glm::dvec3(x, gameW->topSolid((int)std::floor(x / C), (int)std::floor(z / C)) * C, z), (int)v); }
          else if (!std::strcmp(w2, "vsay")) { g_life->vPlayer(arg.substr(5)); }
          else if (!std::strcmp(w2, "vtr")) { if (blocki::Mob* vm = g_life->vFind(g_life->vOpenNum_)) g_life->vTrade(*vm, (int)v); }
          else if (!std::strcmp(w2, "vlog")) { for (auto& l : g_life->vLog_) logf("v: %s %s", l.me ? ">" : "<", l.text.c_str()); logf("vopen %d · cubes %.0f · %s", g_life->vOpenNum_, blocki::statValue("cubes"), play->toast.c_str()); }
          else if (!std::strcmp(w2, "smith")) { g_life->smOpen = v > 0; }
          else if (!std::strcmp(w2, "fit")) { if (const blocki::WeaponDef* wd = g_life->weapon()) { auto& g = g_life->gunOf(wd); g.att[(int)v] = (int)v2; logf("fit: cap %d · zoom %.1f", g_life->gunCap(wd, g), g_life->gstat(wd, g).zoom); } }
          else if (!std::strcmp(w2, "trsp")) { if (!g_life->trains.empty()) g_life->trains[0].sp = v; }
          else if (!std::strcmp(w2, "board")) { g_life->drivingTrain = 0; g_life->drivingTCar = 0; }
          else if (!std::strcmp(w2, "trinfo")) { for (auto& c : g_life->trains) { logf("train: cars %d tr %d s %.2f dir %d sp %.2f · front %.1f %.1f %.1f", (int)c.cars.size(), c.head.tr, c.head.s, c.head.dir, c.sp, c.cars[0].p.x, c.cars[0].p.y, c.cars[0].p.z); } logf("toast: %s", play->toast.c_str()); }
          else if (!std::strcmp(w2, "tro")) { g_life->troOpen = !g_life->troOpen; }
          else if (!std::strcmp(w2, "zr")) g_life->zrStart();
          else if (!std::strcmp(w2, "liftdir")) { g_life->liftDir = (int)v; logf("liftdir %d remote %d moving %d", g_life->liftDir, g_life->remoteHeld(), g_life->lm_.on); }   // tests: the remote's buttons
          else if (!std::strcmp(w2, "liftinfo")) { std::string s; for (auto& [i, k] : g_life->remLink) { const Block* b = gameW->blockAt(k.x, k.y, k.z); s += " " + std::to_string(i) + ":" + (b ? std::to_string(b->m) + "/sy" + std::to_string(b->sy) : std::string("none")); } logf("liftinfo hot%d=%d links%s moving %d load %d off %.2f", play->inv.sel, play->inv.hot[play->inv.sel], s.c_str(), g_life->lm_.on, (int)g_life->lm_.list.size(), g_life->lm_.off); }
          else if (!std::strcmp(w2, "liftv")) { const LifeIO lio = lifeIO(); g_life->liftDetach(lio); logf("liftv: %s · cars %d", play->toast.c_str(), (int)g_life->cars.size()); }
          else if (!std::strcmp(w2, "fkey")) { const LifeIO lio = lifeIO(); g_life->key(SDLK_f, lio); logf("fkey: driving %d · %s", g_life->drivingCar, play->toast.c_str()); }
          else if (!std::strcmp(w2, "veh")) {   // tests: a lift 6 m ahead, a small vehicle on it (frame, 4 wheels, seat, V8), then the lift's right click
            int bx = (int)std::floor((P.x - std::sin(P.yaw) * 6) / C), bz = (int)std::floor((P.z - std::cos(P.yaw) * 6) / C); bx = (int)std::floor(bx / (double)CS) * CS + 25; bz = (int)std::floor(bz / (double)CS) * CS + 25; const int by = gameW->topSolid(bx, bz);
            gameW->place(bx, by, bz, 5, LIFT, 5, 0); const int y1 = by + 5;
            for (int x = -5; x < 10; x += 5) for (int z = -10; z < 15; z += 5) gameW->place(bx + x, y1, bz + z, 5, 5, 3, 0);
            gameW->place(bx - 10, y1, bz - 10, 5, 13, 5, 0); gameW->place(bx + 10, y1, bz - 10, 5, 13, 5, 0); gameW->place(bx - 10, y1, bz + 10, 5, 13, 5, 0); gameW->place(bx + 10, y1, bz + 10, 5, 13, 5, 0);
            const bool ps = gameW->place(bx, y1 + 3, bz + 5, 5, 12, 5, 0), pe = gameW->place(bx, y1 + 3, bz - 10, 5, 36, 5, 0), pw = gameW->place(bx - 10, y1, bz - 10, 5, 13, 5, 0); logf("veh place seat %d eng %d wheel %d", ps, pe, pw);
            g_life->aimCell = glm::ivec3(bx, by, bz); g_life->aimOk = true; const LifeIO lio = lifeIO(); g_life->rightDown(lio, true, 6); logf("veh: %s · cars %d", play->toast.c_str(), (int)g_life->cars.size()); }
          else if (!std::strcmp(w2, "vehrail")) {   // tests: a straight track, a lift over it, a rail vehicle on it (frame, train wheels, seat, V8 with an automatic gearbox), detached
            int bx = (int)std::floor((P.x - std::sin(P.yaw) * 6) / C), bz = (int)std::floor((P.z - std::cos(P.yaw) * 6) / C); bx = (int)std::floor(bx / (double)CS) * CS + 25; bz = (int)std::floor(bz / (double)CS) * CS + 25; int by = 0; for (int dz = -15; dz < 20; dz++) for (int dx = -15; dx < 20; dx++) by = std::max(by, gameW->topSolid(bx + dx, bz + dz));
            const double gy = by * C; g_life->trkPlace(glm::dvec3((bx + 2.5) * C, gy, (bz - 60) * C), glm::dvec3((bx + 2.5) * C, gy, (bz + 60) * C), 89, false);
            const bool lp = gameW->place(bx, by, bz, 5, LIFT, 5, 0); const int y1 = by + 5; g_life->liftPlaced(bx, by, bz); logf("vehrail lift %d at %d %d %d sel %d: %s", (int)lp, bx, by, bz, play->inv.sel, play->toast.c_str());
            for (int x = -5; x < 10; x += 5) for (int z = -10; z < 15; z += 5) gameW->place(bx + x, y1, bz + z, 5, 5, 3, 0);
            gameW->place(bx - 10, y1, bz - 10, 5, 91, 5, 0); gameW->place(bx + 10, y1, bz - 10, 5, 91, 5, 0); gameW->place(bx - 10, y1, bz + 10, 5, 91, 5, 0); gameW->place(bx + 10, y1, bz + 10, 5, 91, 5, 0);
            gameW->place(bx, y1 + 3, bz + 5, 5, 12, 5, 0); gameW->place(bx, y1 + 3, bz - 10, 5, 36, 5, 0); { EngMd d; d.g = 2; d.r = 1; d.h[0] = d.h[1] = 1; d.t[0] = 1; g_life->emd_[{bx, y1 + 3, bz - 10}] = d; }
            logf("vehrail: %s · cars %d rail %d", play->toast.c_str(), (int)g_life->cars.size(), g_life->cars.empty() ? -1 : (int)g_life->cars.back().rail); }
          else if (!std::strcmp(w2, "carinfo")) { for (auto& c : g_life->cars) logf("car m %d p %.2f %.2f %.2f sp %.2f rail %d gb %d nogb %d V %.1f tb %d", c.m, c.p.x, c.p.y, c.p.z, c.sp, (int)c.rail, c.gbt, (int)c.noGb, c.V, c.turbo); }
          else if (!std::strcmp(w2, "veh2")) {   // tests: a buggy built like in the building games: a frame, the front wheels each on a suspension spring and a steering hinge, the back ones on the frame
            int bx = (int)std::floor((P.x - std::sin(P.yaw) * 6) / C), bz = (int)std::floor((P.z - std::cos(P.yaw) * 6) / C); bx = (int)std::floor(bx / (double)CS) * CS + 25; bz = (int)std::floor(bz / (double)CS) * CS + 25; const int by = gameW->topSolid(bx, bz);
            gameW->place(bx, by, bz, 5, LIFT, 5, 0); const int y1 = by + 5;
            for (int x = -5; x < 10; x += 5) for (int z = -10; z < 15; z += 5) gameW->place(bx + x, y1, bz + z, 5, 5, 5, 0);
            int ok = 0; for (int sd : {-1, 1}) { const int fx = sd > 0 ? bx + 10 : bx - 5;   // the frame's side
              ok += gameW->place(sd > 0 ? fx : fx - 3, y1 + 2, bz - 8, 1, 47, 3, sd > 0 ? 1 : 3);       // the suspension spring (1 x 3 cells), its wheel end outwards
              ok += gameW->place(sd > 0 ? fx + 3 : fx - 4, y1 + 2, bz - 8, 1, 48, 1, sd > 0 ? 1 : 3);   // the steering hinge on its plate
              ok += gameW->place(sd > 0 ? fx + 4 : fx - 9, y1, bz - 10, 5, 137, 5, 0);                  // the wheel on the hinge
              ok += gameW->place(sd > 0 ? fx : fx - 5, y1, bz + 10, 5, 137, 5, 0); }                     // a back wheel on the frame
            ok += gameW->place(bx, y1 + 5, bz + 5, 5, 12, 5, 0); ok += gameW->place(bx, y1 + 5, bz - 5, 5, 36, 5, 0); logf("veh2 placed %d of 10", ok);
            g_life->aimCell = glm::ivec3(bx, by, bz); g_life->aimOk = true; const LifeIO lio = lifeIO(); g_life->rightDown(lio, true, 6); logf("veh2: %s · cars %d", play->toast.c_str(), (int)g_life->cars.size());
            if (!g_life->cars.empty()) { const auto& c = g_life->cars.back(); logf("veh2 car at %.2f %.2f %.2f yaw %.2f parts %d", c.p.x, c.p.y, c.p.z, c.yaw, (int)c.parts.size()); } }
          else if (!std::strcmp(w2, "carsteer")) { if (!g_life->cars.empty()) g_life->cars.back().steer = v; }
          else if (!std::strcmp(w2, "carso")) { if (!g_life->cars.empty()) { g_life->cars.back().so = v; g_life->cars.back().sv = 0; } }
          else if (!std::strcmp(w2, "cam")) g_life->camView = (int)v;
          else if (!std::strcmp(w2, "story")) g_life->stPending = (int)v;
          else if (!std::strcmp(w2, "seap")) g_life->seaStartPend = true;
          else if (!std::strcmp(w2, "seaput")) { const LifeIO li = lifeIO(); for (int k = 0; k < 4; k++) g_life->seaItems_.push_back({k, li.pos.x - std::sin(li.yaw) * (3 + k * 1.5) + (k - 1.5) * 1.2, li.pos.z - std::cos(li.yaw) * (3 + k * 1.5), k * 1.3, k * .7}); }
          else if (!std::strcmp(w2, "seainfo")) logf("sea: items %d · on %d", (int)g_life->seaItems_.size(), (int)g_life->seaOn());
          else if (!std::strcmp(w2, "turn")) { g_life->infTurn(); }
          else if (!std::strcmp(w2, "nest")) { const int gx = (int)std::floor((P.x - 12) / C / 5) * 5, gz = (int)std::floor(P.z / C / 5) * 5; const int t = gameW->topSolid(gx, gz); bool ok = false; for (int y = t; y < t + 8 && !ok; y++) ok = gameW->place(gx, y, gz, 5, 711); logf("nest heart: %d", (int)ok); P.yaw = 1.5708; }
          else if (!std::strcmp(w2, "inf")) { g_life->inf = (float)v; g_life->infE = 0; }
          else if (!std::strcmp(w2, "xp")) { g_life->lvXp((float)v); } else if (!std::strcmp(w2, "lvopen")) { g_life->lvOpen = true; }
          else if (!std::strcmp(w2, "bleed")) { g_life->hurt(20, "test"); g_life->bleed = true; }
          else if (!std::strcmp(w2, "tree")) {   // tests: the nearest trunk (a log with a log on it) is cut at its foot
            bool done = false; const int px = (int)std::floor(P.x / C), pz = (int)std::floor(P.z / C);
            for (int r = 0; r < 1500 && !done; r += 5) for (int dz = -r; dz <= r && !done; dz += 5) for (int dx = -r; dx <= r && !done; dx += 5) { if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
              const int x = px + dx, z = pz + dz; if (!gameW->chunkAt(x, z)) continue; const int t = gameW->topSolid(x, z);
              for (int y = std::max(0, t - 60); y < t && !done; y++) { const Block* b = gameW->blockAt(x, y, z); if (!b || b->p || !std::strstr(MAT_NAME[b->m], "جذع")) continue; const Block* up = gameW->blockAt(x, y + (b->sy ? b->sy : b->s), z);
                if (!up || !std::strstr(MAT_NAME[up->m], "جذع")) continue; const Block bb = *b; LifeIO lio = lifeIO(); P.x = (bb.x - 20) * C; P.z = bb.z * C; P.y = bb.y * C + 1; P.smoothY = P.y; P.yaw = -1.5708;
                gameW->breakAt(bb.x, bb.y, bb.z); g_life->treeCut(bb.m, glm::dvec3((bb.x + .5) * C, (bb.y + .5) * C, (bb.z + .5) * C), lio); logf("tree cut at %d %d %d · falling %d", bb.x, bb.y, bb.z, (int)g_life->falls_.size()); done = true; } } }   // start a chapter here
          else if (!std::strcmp(w2, "stnext")) { if (g_life->stCine) { g_life->stCine = false; g_life->stStep++; g_life->stBegin(); } else if (g_life->stCardOn) { g_life->stCardOn = false; if (g_life->stCardNext >= 0) g_life->storyStart(g_life->stCardNext); } else { g_life->stStep++; g_life->stBegin(); } logf("story: ch %d step %d cine %d", g_life->stCh, g_life->stStep, (int)g_life->stCine); }
          else if (!std::strcmp(w2, "stat")) stat("plc", v);
          continue; }   // tests / store pictures: no hand row, no minimap
        if (!std::strcmp(op, "move")) { double dx = 0, dy = 0, dz = 0; std::sscanf(arg.c_str(), "%lf %lf %lf", &dx, &dy, &dz); P.x += dx; P.y += dy; P.z += dz; P.smoothY = P.y; continue; }   // tests: move by
        if (!std::strcmp(op, "findmount")) {   // tests: go above the highest ground within 400 m
          double best = -1e9, bx = P.x, bz = P.z; for (int dz = -400; dz <= 400; dz += 8) for (int dx = -400; dx <= 400; dx += 8) { const double h = W->world().terrainH((int)std::floor((P.x + dx) / C), (int)std::floor((P.z + dz) / C)); if (h > best) { best = h; bx = P.x + dx; bz = P.z + dz; } }
          std::printf("findmount %.1f at %.1f %.1f\n", best, bx, bz); std::fflush(stdout); P.x = bx; P.z = bz; P.y = best + 8; P.smoothY = P.y; continue; }
        if (!std::strcmp(op, "findwater")) {   // tests: go to the nearest shore (water with land beside it)
          const bool deep = arg == "deep" || arg == "under"; double best = 1e9, bx = 0, bz = 0; for (int dz = -160; dz <= 160; dz++) for (int dx = -160; dx <= 160; dx++) { const double x = P.x + dx, z = P.z + dz;
            if (!isWaterW(x, WATER - 0.1, z)) continue;
            if (deep) { bool ok = true; for (int k = 0; k < 4 && ok; k++) ok = isWaterW(x + (k == 0 ? 3 : k == 1 ? -3 : 0), WATER - 2.2, z + (k == 2 ? 3 : k == 3 ? -3 : 0)); if (!ok || !isWaterW(x, WATER - 2.2, z)) continue; }
            else if (isWaterW(x + 4, WATER - 0.1, z) == isWaterW(x - 4, WATER - 0.1, z)) continue; const double d = dx * dx + dz * dz; if (d < best) { best = d; bx = x; bz = z; } }
          std::printf("findwater %s %.1f %.1f\n", best < 1e9 ? "ok" : "none", bx, bz); std::fflush(stdout); if (best < 1e9) { P.x = bx; P.z = bz; P.y = arg == "under" ? WATER - 1.1 - EYE : WATER + 3; P.smoothY = P.y; } continue; }
        if (!std::strcmp(op, "fly")) { P.fly = arg == "on"; continue; }
        if (!std::strcmp(op, "press")) { SDL_Event x{}; x.type = SDL_KEYDOWN; x.key.keysym.sym = SDL_GetKeyFromName(arg.c_str()); x.key.keysym.scancode = SDL_GetScancodeFromName(arg.c_str()); x.key.state = SDL_PRESSED; SDL_PushEvent(&x); x.type = SDL_KEYUP; x.key.state = SDL_RELEASED; SDL_PushEvent(&x); dwait = 1; break; }   // tests: a key pressed and let go
        if (!std::strcmp(op, "key")) { char k[32], how[8]; std::sscanf(arg.c_str(), "%31s %7s", k, how); for (char* q = k; *q; q++) if (*q == '_') *q = ' '; SDL_Scancode sc = SDL_GetScancodeFromName(k); keys[sc] = !std::strcmp(how, "down"); continue; }
        if (!std::strcmp(op, "mode")) { play->mode = arg == "survival" ? Mode::Survival : Mode::Creative; continue; }
        if (!std::strcmp(op, "mine")) { if (arg == "down") play->pressBreak(aimNow()); else play->releaseBreak(); continue; }
        if (!std::strcmp(op, "placeit")) { const int pm = play->inv.hot[play->inv.sel], seq0 = gameW->placeSeq; play->place(aimNow(), [&](int x, int y, int z, int s) { return pBoxOverlap(x, y, z, s); });
          if (g_life && pm == LIFT && gameW->placeSeq != seq0 && gameW->lastPlaced.m == LIFT) g_life->liftPlaced(gameW->lastPlaced.x, gameW->lastPlaced.y, gameW->lastPlaced.z); continue; }
        if (!std::strcmp(op, "size")) { play->sizeI = std::max(0, std::min(7, std::atoi(arg.c_str()))); continue; }
        if (!std::strcmp(op, "inv")) { if (arg == "on") play->openStation('i'); else play->closeStation(); continue; }
        if (!std::strcmp(op, "give")) { int m = 0, n = 1; std::sscanf(arg.c_str(), "%d %d", &m, &n); play->inv.add(play->mode, m, n); continue; }
        if (!std::strcmp(op, "use")) { play->use(aimNow()); continue; }
        if (!std::strcmp(op, "open")) { play->openStation(arg.empty() ? 'i' : arg[0], "0,0,0", 27); continue; }
        if (!std::strcmp(op, "book")) { play->bookOpen = arg != "off"; continue; }   // tests: the recipe book
        if (!std::strcmp(op, "led")) { int md = 0, c = set.ledC; std::sscanf(arg.c_str(), "%d %x", &md, &c); set.ledMode = md; set.ledC = c; set.ledOn = md >= 0; continue; }   // tests: the bag's LED
        if (!std::strcmp(op, "modelrow")) {   // tests: the model blocks in a row 5 m ahead (each a metre, 1.4 m apart)
          const double fx = -std::sin(P.yaw), fz = -std::cos(P.yaw), rx = std::cos(P.yaw), rz = -std::sin(P.yaw); std::vector<int> ms; double gapM = 1.6; { std::string a2 = arg; if (a2.rfind("touch ", 0) == 0) { gapM = 1.0; a2 = a2.substr(6); } std::istringstream is(a2); int m; while (is >> m) ms.push_back(m); }
          for (size_t i = 0; i < ms.size(); i++) { const double off = (i - (ms.size() - 1) / 2.0) * gapM; const int bx = (int)std::floor((P.x + fx * 5 + rx * off) / C / 5) * 5, bz = (int)std::floor((P.z + fz * 5 + rz * off) / C / 5) * 5;
            const int by = gameW->topSolid(bx + 2, bz + 2); int sy = 5; const int sz = blocki::modelSize(ms[i], &sy); if (ms[i] >= 51 && ms[i] <= 54) sy = 10; const bool ok = gameW->place(bx, by, bz, sz, ms[i], sy, 2); logf("modelrow %d at %d %d %d: %d", ms[i], bx, by, bz, ok); }
          continue; }
        if (!std::strcmp(op, "close")) { play->closeStation(); continue; }
        if (!std::strcmp(op, "throw")) { play->throwHeld(arg == "all"); continue; }
        if (!std::strcmp(op, "claim") && g_map) { g_map->paintTest(P.x - 20, P.z - 20, P.x + 20, P.z + 20, arg.empty() ? std::string("مملكة الاختبار") : arg); logf("claims: %d · %s", (int)g_map->claims.size(), g_map->claimCheck(P.x, P.z).c_str()); }
        if (!std::strcmp(op, "map")) { if (g_map) { if (arg == "off") g_map->open = false; else if (arg.rfind("zoom ", 0) == 0) g_map->zoomTo(P.x, P.z, std::atof(arg.c_str() + 5)); else if (arg.rfind("ll ", 0) == 0) { double la = 0, lo = 0, pp = 1e-5, X, Z; std::sscanf(arg.c_str() + 3, "%lf %lf %lf", &la, &lo, &pp); eqe::fwd(lo, la, X, Z); g_map->zoomTo(X, Z, pp); } else if (arg == "wp") g_map->addWaypoint(P.x + 40, P.z - 30, P.y); else if (arg == "3d") g_map->set3D(true); else if (arg == "sel") g_map->selectAt(P.x + 3, P.z + 2); else if (arg == "2d") g_map->set3D(false); else if (arg.rfind("panel ", 0) == 0) g_map->panelTest(std::atoi(arg.c_str() + 6)); else g_map->openMap(mapMe()); } continue; }   // tests: the world map
        if (!std::strcmp(op, "hot")) { int i = 0, m = 0, n = 1; std::sscanf(arg.c_str(), "%d %d %d", &i, &m, &n); if (i >= 0 && i < HOTN) { play->inv.hot[i] = m; play->inv.hn[i] = n; } continue; }   // tests: put blocks in the hand row
        if (!std::strcmp(op, "sel")) { play->inv.sel = std::atoi(arg.c_str()); continue; }
        if (!std::strcmp(op, "save")) { std::printf("save %d\n", saveGame(cfg, *play)); std::fflush(stdout); continue; }
        if (!std::strcmp(op, "ikey")) { const ImGuiKey k = arg == "q" ? ImGuiKey_Q : (ImGuiKey)(ImGuiKey_1 + std::atoi(arg.c_str()) - 1); ImGui::GetIO().AddKeyEvent(k, true); ImGui::GetIO().AddKeyEvent(k, false); dwait = 1; break; }
        if (!std::strcmp(op, "state")) { std::printf("state station=%c cur=%d/%d hot=", play->station ? play->station : '-', play->cur.m, play->cur.n); for (int i = 0; i < HOTN; i++) std::printf("%d:%d ", play->inv.hot[i], play->inv.hn[i]);
          std::printf("bag="); for (auto& [m, n] : play->inv.bag) std::printf("%d:%d ", m, n); std::printf("grid="); for (auto& g : play->grid) std::printf("%d:%d ", g.m, g.n); std::printf("armor=%d edits=%d\n", play->armorWorn, W->editsVersion()); std::fflush(stdout); continue; }
        if (!std::strcmp(op, "aim")) { const Play::Aim A = aimNow(); const Block* b = A.ok ? W->blockAt(A.x, A.y, A.z) : nullptr;
          std::printf("aim ok=%d cell=%d,%d,%d block=%s m=%d prog=%.2f\n", A.ok, A.x, A.y, A.z, b ? "yes" : "no", b ? b->m : 0, play->mineProgress()); std::fflush(stdout); continue; }
      }
    }
    Uint64 now = SDL_GetPerformanceCounter(); double dt = (now - last) / (double)SDL_GetPerformanceFrequency(); last = now; const double realDt = dt;
    { static const bool prof = std::getenv("BLOCKI_PROF") != nullptr; static double acc = 0, worst = 0; static int n = 0;   // tests: frame times and memory over a long session
      if (prof) { acc += realDt; worst = std::max(worst, realDt); if (++n == 120) { long rss = 0;
#ifndef _WIN32
          if (FILE* f = std::fopen("/proc/self/statm", "r")) { long a2 = 0; if (std::fscanf(f, "%ld %ld", &a2, &rss) != 2) rss = 0; std::fclose(f); rss = rss * 4 / 1024; }
#endif
          size_t ne = 0; if (gameW) for (auto& [k, v] : gameW->edits()) ne += v.size();
          logf("prof: upd %.1f far %.1f · avg %.1f ms worst %.1f ms · rss %ld MB · chunks %d · edits %zu · mobs %d", g_updMs, g_farMs, acc / n * 1000, worst * 1000, rss, gameW ? (int)gameW->loadedCount() : 0, ne, g_life ? (int)g_life->mobs.size() : 0); acc = worst = 0; n = 0; g_updMs = g_farMs = 0; } } }
    { int a, b; if (g_vulkan) SDL_Vulkan_GetDrawableSize(AW.win, &a, &b); else SDL_GL_GetDrawableSize(AW.win, &a, &b); dw0 = a; dh0 = b; }
    if (g_life && g_life->travelAsk_ && state == ST_GAME && !savePath.empty() && play) {   // through the Stargate: this world is kept, the other side opens (made the first time), you carry what you have
      g_life->travelAsk_ = false; const bool toDragon = cfg.genv != G_DRAGON; const std::string suf = "~dragon"; std::string target; WorldCfg c;
      if (toDragon) { target = savePath + suf; c = cfg; c.seed = (int32_t)((uint32_t)cfg.seed ^ 0x2d9f1u); c.genv = G_DRAGON; c.wsz = 1200; c.spx = c.spz = 600; c.hasRs = false; c.natSpawn = true; c.earthN = 0; c.ebits.clear(); }
      else { target = savePath.size() > suf.size() && savePath.compare(savePath.size() - suf.size(), suf.size(), suf) == 0 ? savePath.substr(0, savePath.size() - suf.size()) : savePath; c = argCfg; readCfg(target, c); }
      const Inventory inv = play->inv; const int armor = play->armorWorn; const Mode mode = play->mode; const float hp = g_life->hp, food = g_life->food, water = g_life->water; const WorldInfo home = curInfo;
      saveGame(cfg, *play); saveJoin(); std::ifstream probe(target); const bool exists = (bool)probe; probe.close();
      if (toDragon) { curInfo.name = home.name; }
      startWorld(c, target, exists); if (play && g_life) { play->inv = inv; play->armorWorn = armor; play->mode = mode; g_life->hp = hp; g_life->food = food; g_life->water = water; g_life->arriveAsk_ = true; }
      logf("stargate: to %s (%s)", target.c_str(), exists ? "kept" : "new"); }
    { static bool vWas = false; const bool vNow = g_life && g_life->vOpenNum_ >= 0 && state == ST_GAME;   // the villager's window: the mouse is free while it's open
      if (vNow && !vWas) { locked = false; play->releaseBreak(); SDL_SetRelativeMouseMode(SDL_FALSE); std::fill(keys.begin(), keys.end(), false); }
      if (!vNow && vWas && state == ST_GAME && !pauseOpen) { locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); } vWas = vNow; }
    if (!drive.empty()) { static const double ddt = std::getenv("BLOCKI_DT") ? std::atof(std::getenv("BLOCKI_DT")) : 1.0 / 60; dt = ddt; } dt = std::min(dt, 0.05); menuT += (float)dt;
    menu.devOn = set.dev; g_modChest = modOn("chest"); g_ashOn = set.ash && !(g_life && g_life->zr); g_diff = std::clamp(set.diff, 0, 2); i18Set(set.lang);   // the marketplace's mods, the settings' ash
    { const bool want = modOn("nat"); if (want != autumnNow) { autumnNow = want; const unsigned old = atlas; atlas = loadAtlas(dataDir + "/cm.png", cutout, 30, want);   // Nature X switched: the blocks' pictures again
        if (!g_vulkan && old && old != atlas) glDeleteTextures(1, &old); if (gameW) gameW->setAtlas(atlas, 30, cutout); if (menuW) menuW->setAtlas(atlas, 30, cutout); } }
    Chunks* CW = gameW ? gameW.get() : menuW.get();
    // the view: chunks block by block up to 16 (the menu: 6), the far land past them to the chosen distance (up to 100 chunks)
    static const int detailCap = std::getenv("BLOCKI_DETAIL") ? std::atoi(std::getenv("BLOCKI_DETAIL")) : 12;   // tests: fewer block chunks
    const int detailR = std::min(set.viewR, gameW ? detailCap : 6);
    if (CW != farOwner) { farW.reset(); if (CW) farW = std::make_unique<FarLand>(CW == gameW.get() ? cfg : menuCfg, atlasPx, atlasW, atlasH, CW == gameW.get() ? (savePath.empty() ? std::string() : savePath + ".lod") : (drive.empty() ? prefDir + "menu.lod" : std::string()), cutout); farOwner = CW; }
    // the map's 3D view: the world is drawn from the map's camera, and the chunks load around what it looks at
    if (g_map) { g_map->setMax3D(std::max(40.0, detailR * 16.0 * .6)); g_map->setFov(set.fov); }   // from straight above, the view's sides stay inside the full-quality blocks
    const bool map3d = g_map && gameW && state == ST_GAME && g_map->in3D(); glm::dvec3 m3eye(0), m3tgt(0);
    if (map3d) { static double gys = -1e9; double ex, ey, ez, tx, ty, tz; g_map->camera3D(0, ex, ey, ez, tx, ty, tz); const int fx = (int)std::floor(tx / C), fz = (int)std::floor(tz / C);
      double gy = cfg.genv == 5 ? gameW->world().terrainH(fx, fz) : gameW->world().terrainCells(fx, fz) * C; if (gameW->chunkAt(fx, fz)) gy = std::max(gy, gameW->topSolid(fx, fz) * C);
      if (gys < -1e8 || std::fabs(gy - gys) > 60) gys = gy; gys += (gy - gys) * std::min(1.0, dt * 4); g_map->camera3D(gys, ex, ey, ez, tx, ty, tz); m3eye = {ex, ey, ez}; m3tgt = {tx, ty, tz}; g_map->setReady3D(gameW->ready(m3tgt)); }
    const glm::dvec3 focusW = map3d ? m3tgt : (g_life && g_life->cityOn) ? glm::dvec3(g_life->camTX, P.y, g_life->camTZ) : glm::dvec3(P.x, P.y, P.z);   // مدينتي: the ground loads where the camera looks
    if (gameW) {
      { const Uint64 u0 = SDL_GetPerformanceCounter(); gameW->update(focusW, detailR); g_updMs = std::max(g_updMs, (SDL_GetPerformanceCounter() - u0) * 1000.0 / SDL_GetPerformanceFrequency()); }
      if (!spawned) { if (havePos) { if (gameW->ready(glm::dvec3(P.x, 0, P.z))) { int g = 0; while (pHits(P.x, P.y, P.z) && g++ < 80) P.y += C; P.smoothY = P.y; spawned = true; } }
        else { const double sx = cfg.hasRs ? cfg.rsx : cfg.spx + 0.1, sz = cfg.hasRs ? cfg.rsz : cfg.spz + 1.1; P.x = sx; P.z = sz; if (gameW->ready(glm::dvec3(sx, 0, sz))) { placeSpawn(cfg); spawned = true; } }
        if (spawned) { logf("in the world at %.1f %.1f %.1f", P.x, P.y, P.z); state = ST_GAME; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); if (!savePath.empty()) saveGame(cfg, *play); } }
      else if (state == ST_GAME) {
        const bool canMove = locked && !play->station && !home.on && !(g_life && (g_life->dead || g_life->stFrozen() || g_life->chatOpen || g_life->cityOn));   // a story scene or card: no walking
        // the original's update(): Minecraft-like walking, sprinting (Ctrl), sneaking (Shift), jumping, flying (double Space), swimming
        double mx = canMove ? (keys[SDL_SCANCODE_D] ? 1 : 0) - (keys[SDL_SCANCODE_A] ? 1 : 0) : 0, mz = canMove ? (keys[SDL_SCANCODE_W] ? 1 : 0) - (keys[SDL_SCANCODE_S] ? 1 : 0) : 0;
        if (!drive.empty()) { mx = (keys[SDL_SCANCODE_D] ? 1 : 0) - (keys[SDL_SCANCODE_A] ? 1 : 0); mz = (keys[SDL_SCANCODE_W] ? 1 : 0) - (keys[SDL_SCANCODE_S] ? 1 : 0); }
        if (pad && canMove) { const double lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 32767.0, ly = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 32767.0;
          if (std::hypot(lx, ly) > 0.22) { mx = lx; mz = -ly; }
          const double rx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0, ry = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0, k = dt * set.sens * (g_life ? g_life->fovMul() : 1.f);
          auto curve = [](double v) { return std::fabs(v) < 0.15 ? 0.0 : (v > 0 ? 1 : -1) * std::pow((std::fabs(v) - 0.15) / 0.85, 1.6); };
          P.yaw -= curve(rx) * 3.0 * k; P.pitch = std::max(-1.55, std::min(1.55, P.pitch - curve(ry) * 2.2 * k * (set.invertY ? -1 : 1))); }
        if (pad) { const bool rt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000, lt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000;   // the triggers: break / fire, place / aim
          if (rt != padRT) { padRT = rt; padMouse(SDL_BUTTON_LEFT, rt); } if (lt != padLT) { padLT = lt; padMouse(SDL_BUTTON_RIGHT, lt); } }
        const double l = std::hypot(mx, mz); if (l > 1) { mx /= l; mz /= l; }
        const bool kJump = (canMove || !drive.empty()) && (keys[SDL_SCANCODE_SPACE] || kJumpTap), kDown = (canMove || !drive.empty()) && (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]);
        const bool sneak = !P.fly && kDown, mv = l > 0.1, spr = (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]) && mv && !sneak && (P.fly || mz > 0.2) && !(g_life && g_life->tired && play->mode == Mode::Survival);
        P.snk += ((sneak ? 1 : 0) - P.snk) * std::min(1.0, dt * 14);
        const bool drivingNow = g_life && g_life->driving();
        if (g_life) { g_life->drvThrottle = drivingNow ? (float)mz : 0.f; g_life->drvSteer = drivingNow ? (float)mx : 0.f; g_life->drvBrake = drivingNow && canMove && keys[SDL_SCANCODE_SPACE]; g_life->drvUp = drivingNow && canMove && keys[SDL_SCANCODE_SPACE]; g_life->drvDown = drivingNow && canMove && (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]); }
        const double sy = std::sin(P.yaw), cy = std::cos(P.yaw), sp = (P.fly ? 8 : sneak ? 1.31 : 4.317) * (spr ? (P.fly ? 1.6 : 1.3) : 1) * (g_life && !P.fly ? g_life->speedMul() : 1.0) * (P.fly ? 1.0 : ugcRule(0));
        if (!drivingNow) {
        const double wx = (-sy * mz + cy * mx) * sp, wz = (-cy * mz - sy * mx) * sp, acc = (P.g || P.fly) ? (mv ? 46 : 34) : 9;
        P.vx += std::max(-acc * dt, std::min(acc * dt, wx - P.vx)); P.vz += std::max(-acc * dt, std::min(acc * dt, wz - P.vz));
        if (P.fly) P.vy = ((kJump ? 1 : 0) - (kDown ? 1 : 0)) * 6.0;
        else if (isWaterW(P.x, P.y + 0.6, P.z)) { P.vy = std::max(P.vy - 8 * dt, -3.0); if (kJump) P.vy = 3.2; }
        else { P.vy -= 32 * ugcRule(2) * dt; if (kJump && P.g && !sneak && (!g_life || g_life->canJump())) { P.vy = 8.4 * (g_life ? g_life->jumpMul() : 1.f) * ugcRule(1); P.g = false; if (g_life) g_life->onJump(); if (spr) { P.vx -= sy * 1.2; P.vz -= cy * 1.2; } } }
        { const double now = SDL_GetTicks() / 1000.0; const bool lying = g_life && g_life->lie_.on; if (!lying) { const bool sliding = pkPre(kDown && canMove, spr, now); (void)sliding; pkMove(dt, mv, spr, kJump, sy, cy, mz, isWaterW(P.x, P.y + .6, P.z)); } }
        P.vy = std::max(P.vy, P.fly ? -1e9 : -30.0);
        const bool wasG = P.g; const double ox = P.x, oz = P.z, vyB = P.vy;
        if (!PK.lock) moveP(P.vx * dt, P.vy * dt, P.vz * dt);
        if (sneak && wasG && !pHits(P.x, P.y - 0.15, P.z)) { const double nx = P.x, nz = P.z; P.x = ox; if (pHits(P.x, P.y - 0.15, nz)) { P.z = nz; P.vx = 0; } else { P.x = nx; P.z = oz; if (pHits(nx, P.y - 0.15, oz)) P.vz = 0; else { P.x = ox; P.vx = P.vz = 0; } } }
        P.g = !P.fly && P.vy <= 0 && pHits(P.x, P.y - 0.02, P.z);
        if (!wasG && P.g && !PK.lock) { pkLand(vyB, kDown, SDL_GetTicks() / 1000.0); if (g_life) g_life->rollAbs = (float)PK.rollAbs; }
        if (P.y > P.smoothY && P.y - P.smoothY < 0.6) P.smoothY += (P.y - P.smoothY) * std::min(1.0, dt * 14); else P.smoothY = P.y;
        }
        if (g_life) { LifeIO lio = lifeIO(); lio.sprint = spr; lio.moving = mv; lio.sneak = sneak; lio.locked = canMove;
          g_life->tick(dt, lio, play->mode == Mode::Survival); P.pitch = lio.pitch; P.yaw = lio.yaw;
          if (g_life->driving()) { P.x = lio.pos.x; P.y = lio.pos.y; P.z = lio.pos.z; P.smoothY = P.y; P.vx = P.vy = P.vz = 0; P.g = true; P.fly = false; }   // in the car: the seat carries you
          if (g_life->lie_.on) { if (mv || kJump) g_life->bedStand(); else { P.x = g_life->lie_.p.x; P.y = g_life->lie_.p.y; P.z = g_life->lie_.p.z; P.smoothY = P.y; P.vx = P.vy = P.vz = 0; P.g = true; } }   // lying on the bed: moving gets you up
          { double top; if (!g_life->driving() && g_life->liftFloor(P.x, P.z, P.y, top) && P.vy <= .5 && P.y < top + .05) { P.y = top; P.smoothY = top; P.vy = 0; P.g = true; } }   // standing on the moving lift
          if (g_life->exitAsk_) { g_life->exitAsk_ = false; P.x = g_life->exitTo_.x; P.y = g_life->exitTo_.y; P.z = g_life->exitTo_.z; P.smoothY = P.y; for (int q = 0; q < 40 && pHits(P.x, P.y, P.z); q++) P.y += C; }
          if (g_life->dead && locked) { locked = false; play->releaseBreak(); SDL_SetRelativeMouseMode(SDL_FALSE); }   // the death screen: the mouse is free for its button
          if (g_life->respawnAsked) { placeSpawn(cfg); g_life->respawned(); locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); } }
      }
    } else if (menuW) menuW->update(glm::dvec3(menuCfg.spx, 30.0, menuCfg.spz), detailR);
    if (farW && CW) { const Uint64 u0 = SDL_GetPerformanceCounter(); farW->update(gameW ? focusW : glm::dvec3(menuCfg.spx, 30.0, menuCfg.spz), detailR, set.viewR, *CW); g_farMs = std::max(g_farMs, (SDL_GetPerformanceCounter() - u0) * 1000.0 / SDL_GetPerformanceFrequency()); }
    // the frame
    int dw, dh; SDL_GL_GetDrawableSize(AW.win, &dw, &dh);
    pge::Frame F; pge::Camera Cm; glm::vec3 eye, fwd; glm::dvec3 eyeW;   // eyeW: the eye in world metres (double); eye: relative to the render anchor
    if (bench.on && state == ST_GAME && play) {
      bench.t += dt; const double T = bench.t; locked = false; pauseOpen = false; P.fly = true;
      P.x = 500 + std::sin(T * 0.35) * 30; P.z = 501 - T * 3.0; P.y = P.smoothY = 13 + std::sin(T * 0.9) * 3; P.yaw = 0.3 + std::sin(T * 0.5) * 1.2; P.pitch = -0.3 + std::sin(T * 0.7) * 0.18; P.vx = P.vy = P.vz = 0;
      static const double PH = std::getenv("BLOCKI_BENCH_SECONDS") ? std::atof(std::getenv("BLOCKI_BENCH_SECONDS")) : 8, WARM = PH / 4; const int ph = (int)(T / PH);
      if (ph != bench.phase) {
        if (bench.phase >= 0 && !bench.ft.empty()) { std::vector<double> f = bench.ft; std::sort(f.begin(), f.end()); double sum = 0; for (double x : f) sum += x;
          const double avg = f.size() / sum, low = 1.0 / f[std::min(f.size() - 1, (size_t)(f.size() * 0.99))]; char b[200], gms[32] = "-"; if (bench.gpuN) std::snprintf(gms, sizeof gms, "%.1f ms", bench.gpu / bench.gpuN);
          std::snprintf(b, sizeof b, "%s|%.1f FPS   ·   1%%: %.1f   ·   GPU %s", BN[bench.phase], avg, low, gms);
          bench.lines.push_back(b); logf("benchmark: %s", b); }
        bench.phase = ph; bench.ft.clear(); bench.gpu = 0; bench.gpuN = 0;
        if (ph >= 8) {   // done: the results on screen and in a file, the player's settings back
          char head[300]; std::snprintf(head, sizeof head, "BLOCK I C++ — RPG\n%dx%d · %s · graphics %d · view %d\n", dw0, dh0, glGetString(GL_RENDERER) ? (const char*)glGetString(GL_RENDERER) : "?", set.preset, set.viewR);
          benchResult = head; for (auto& l : bench.lines) benchResult += l + "\n";
          std::string fileText = head; for (auto& l : bench.lines) { std::string t = l; const size_t bar = t.find('|'); if (bar != std::string::npos) t = t.substr(0, bar) + " — " + t.substr(bar + 1); fileText += t + "\n"; }
          std::string dl = std::string(std::getenv("USERPROFILE") ? std::getenv("USERPROFILE") : (std::getenv("HOME") ? std::getenv("HOME") : ".")) + "/Downloads/BLOCK I - RPG test.txt";
          for (const std::string& f : {dl, prefDir + "rpg-test.txt"}) if (FILE* o = std::fopen(f.c_str(), "wb")) { std::fputs("\xEF\xBB\xBF", o); std::fputs(fileText.c_str(), o); std::fclose(o); }
          bench.on = false; set = bench.keep; rpg.s = set.rpg; setVsync(true); savePath.clear(); leaveWorld(); }
        else benchSet(ph); }
      else if (std::fmod(T, PH) > WARM) { bench.ft.push_back(std::max(1e-5, realDt)); if (gpuNow() > 0) { bench.gpu += gpuNow(); bench.gpuN++; } }
    }
    if (map3d) { eyeW = m3eye; fwd = glm::normalize(glm::vec3(m3tgt - m3eye)); }
    else if (gameW && state == ST_GAME) { const double cp = std::cos(P.pitch); fwd = glm::vec3((float)(-std::sin(P.yaw) * cp), (float)std::sin(P.pitch), (float)(-std::cos(P.yaw) * cp)); eyeW = glm::dvec3(P.x, P.smoothY + EYE - P.snk * 0.28 - PK.camDy * .9, P.z); if (PK.cp != 0) { const double cp2 = std::cos(P.pitch + PK.cp * .25); fwd = glm::vec3((float)(-std::sin(P.yaw) * cp2), (float)std::sin(P.pitch + PK.cp * .25), (float)(-std::cos(P.yaw) * cp2)); } }
    else { // the menu's camera: turning slowly over the world (like the original's menu)
      const float yaw = menuT * 0.035f + 0.6f; const double mx = menuCfg.spx + std::sin(menuT * 0.02f) * 6, mz = menuCfg.spz + std::cos(menuT * 0.02f) * 6;
      double gy = 20; if (menuW && menuW->chunkAt((int)std::floor(mx / C), (int)std::floor(mz / C))) gy = menuW->topSolid((int)std::floor(mx / C), (int)std::floor(mz / C)) * C;
      static double smoothGy = -1; if (smoothGy < 0) smoothGy = gy; smoothGy += (gy - smoothGy) * std::min(1.0, dt * 0.8);
      eyeW = glm::dvec3(mx, smoothGy + 3.2, mz); fwd = glm::normalize(glm::vec3(-std::sin(yaw), -0.12f, -std::cos(yaw)));
      if (menuCam.on) {   // the developer's camera: still, breathing a little (the original's MS.cam)
        const double sy = menuCam.yaw + std::sin(menuT * .21) * .018, sp = menuCam.pitch + std::sin(menuT * .17 + 1) * .008, cp = std::cos(sp);
        eyeW = glm::dvec3(menuCam.x, menuCam.y + std::sin(menuT * .3) * .03, menuCam.z); fwd = glm::vec3((float)(-std::sin(sy) * cp), (float)std::sin(sp), (float)(-std::cos(sy) * cp));
        const double cx = menuCam.x - std::sin(menuCam.yaw) * 10.5 + std::cos(menuCam.yaw) * 3.6, cz = menuCam.z - std::cos(menuCam.yaw) * 10.5 - std::sin(menuCam.yaw) * 3.6; double cy = menuCam.y - 3;   // the pickup: in front of the camera, to the right, on the ground
        if (menuW && menuW->chunkAt((int)std::floor(cx / C), (int)std::floor(cz / C))) cy = menuW->topSolid((int)std::floor(cx / C), (int)std::floor(cz / C)) * C;
        g_menuCar = glm::dvec3(cx, cy, cz); g_menuCarYaw = (float)menuCam.yaw + 2.35f; }
      if (!menuCam.on) { double cx = mx - std::sin(yaw) * 10.5 + std::cos(yaw) * 3.6, cz = mz - std::cos(yaw) * 10.5 - std::sin(yaw) * 3.6, cy = smoothGy;   // the menu's pickup: in front, to the right, on the ground
        if (menuW && menuW->chunkAt((int)std::floor(cx / C), (int)std::floor(cz / C))) cy = menuW->topSolid((int)std::floor(cx / C), (int)std::floor(cz / C)) * C;
        static double carGy = -1; if (carGy < 0) carGy = cy; carGy += (cy - carGy) * std::min(1.0, dt * 1.5); g_menuCar = glm::dvec3(cx, carGy, cz); g_menuCarYaw = yaw + 2.35f; } }
    if (state != ST_GAME || !gameW) {   // the menu's page has its own view (the developer's): the camera eases there, softly
      const int pg = menu.scr == Menu::SET ? 1 : (menu.scr == Menu::WORLDS || menu.scr == Menu::NEWW || menu.scr == Menu::NET || menu.scr == Menu::SRV) ? 2 : menu.scr == Menu::CHR ? 3 : (menu.scr == Menu::STO || menu.scr == Menu::ISL || menu.scr == Menu::CONT || menu.scr == Menu::STP) ? 4 : 0;
      if (pg > 0 && pageCam[pg].on) { const MenuCam& q = pageCam[pg]; const double sy = q.yaw + std::sin(menuT * .21) * .018, sp = q.pitch + std::sin(menuT * .17 + 1) * .008, cp2 = std::cos(sp);
        eyeW = glm::dvec3(q.x, q.y + std::sin(menuT * .3) * .03, q.z); fwd = glm::vec3((float)(-std::sin(sy) * cp2), (float)std::sin(sp), (float)(-std::cos(sy) * cp2)); }
      static glm::dvec3 ce0(0); static glm::vec3 cf0(0); static bool have = false; if (!have || glm::length(ce0 - eyeW) > 400) { ce0 = eyeW; cf0 = fwd; have = true; }
      const double k = 1 - std::exp(-dt * 2.2); ce0 += (eyeW - ce0) * k; cf0 = glm::normalize(cf0 + (fwd - cf0) * (float)k); eyeW = ce0; fwd = cf0; }
    if (state == ST_GAME && g_life && !map3d && !(g_map && g_map->open)) { glm::dvec3 ce; glm::vec3 cf; if (g_life->cineCam(ce, cf)) { eyeW = ce; fwd = cf; } }
    if (state == ST_GAME && devPreview) { const MenuCam& mc = devCam.on ? devCam : menuCam; if (mc.on) { const double cp = std::cos(mc.pitch); eyeW = glm::dvec3(mc.x, mc.y, mc.z); fwd = glm::vec3((float)(-std::sin(mc.yaw) * cp), (float)std::sin(mc.pitch), (float)(-std::cos(mc.yaw) * cp)); } }   // وضع المطور: what the menu will show   // BLOCK STORY MODE: the scene's camera
    if (state == ST_GAME && g_life && !map3d) { g_life->cityFov = (float)set.fov; glm::dvec3 ce; glm::vec3 cf; if (g_life->cityCam(ce, cf)) { eyeW = ce; fwd = cf; } }   // مدينتي: from above
    if (state == ST_GAME && home.on && !map3d) {   // an island's main menu: the camera turns slowly around the island
      const double a = SDL_GetTicks() / 1000.0 * .05, R = home.kind == 1 ? 110 : home.kind == 3 ? 220 : 34, Hh = home.kind == 1 ? 70 : home.kind == 3 ? 120 : 16; const glm::dvec3 c(P.x, P.y + 2, P.z);
      eyeW = c + glm::dvec3(std::sin(a) * R, Hh, std::cos(a) * R); fwd = glm::vec3(glm::normalize(c - eyeW)); }   // BLOCK STORY MODE: the scene's camera
    if (state == ST_GAME && g_life && g_life->camView != 0 && !g_life->stCine && !g_life->cityOn && !home.on && !map3d && !(g_map && g_map->open)) {   // third person: the camera steps back (or in front) until a wall
      const glm::dvec3 dir = glm::dvec3(g_life->camView == 1 ? -fwd : fwd); const double want = g_life->inTrain() ? 18.0 : g_life->driving() ? 7.0 : 4.0; double d = 0;
      while (d < want) { const glm::dvec3 q = eyeW + dir * (d + .25); if (gameW && gameW->solidCell((int)std::floor(q.x / C), (int)std::floor(q.y / C), (int)std::floor(q.z / C))) break; d += .1; }
      eyeW += dir * std::max(0.0, d - .15); if (g_life->camView == 2) fwd = -fwd; }
    // the render anchor follows the eye in 256 m steps (moved once it is 1 km away): what is drawn stays near 0, exact in floats anywhere in the world
    if (std::fabs(eyeW.x - g_anchor.x) > 1024 || std::fabs(eyeW.z - g_anchor.z) > 1024) g_anchor = glm::dvec3(std::round(eyeW.x / 256) * 256, 0, std::round(eyeW.z / 256) * 256);
    eye = glm::vec3(eyeW - g_anchor);
    if (g_life) { g_life->vmEye = eyeW; g_life->vmFwd = fwd; g_life->vmOn = state == ST_GAME && !map3d && !(g_map && g_map->open) && !home.on && !g_life->cityOn && !devPreview; }
    Cm.pos = eye; Cm.view = glm::lookAt(eye, eye + fwd, glm::vec3(0, 1, 0)); Cm.proj = glm::perspective(glm::radians((float)set.fov * (g_life && state == ST_GAME && !map3d ? g_life->fovMul() : 1.f)), dh ? (float)dw / dh : 1.f, 0.05f, 3000.f);   // aiming a weapon narrows the view
    if (g_map) { const glm::mat4 vp = Cm.proj * Cm.view; const float W2 = (float)dw, H2 = (float)dh; ImVec2 dsz = ImGui::GetIO().DisplaySize; const float sx = dsz.x > 0 ? dsz.x / std::max(1.f, W2) : 1, sy = dsz.y > 0 ? dsz.y / std::max(1.f, H2) : 1;
      g_map->setProject([vp, W2, H2, sx, sy](double x, double y, double z, ImVec2& o) { const glm::vec4 q = vp * glm::vec4((float)(x - g_anchor.x), (float)(y - g_anchor.y), (float)(z - g_anchor.z), 1); if (q.w < .05f) return false;
        o = {(q.x / q.w * .5f + .5f) * W2 * sx, (1 - (q.y / q.w * .5f + .5f)) * H2 * sy}; return true; }); }
    F.eye = eye; F.time = drive.empty() ? SDL_GetTicks() / 1000.f : frame / 60.f; F.shadowCenter = eye;
    if (state == ST_GAME && (home.on || (g_life && g_life->cityOn))) { const glm::dvec3 g = home.on ? glm::dvec3(P.x, P.y, P.z) : glm::dvec3(g_life->camTX, g_life->cityGC * C, g_life->camTZ); F.shadowCenter = glm::vec3(g - g_anchor); }   // seen from above: the shadows are where you look
    F.world.atmosphere = true; F.world.sky = glm::vec3(0xc4, 0xe4, 0xf1) / 255.f; F.world.fog = true; F.world.fogColor = F.world.sky; F.world.fogDensity = 0.004f * std::sqrt(10.f / (float)std::max(10, set.viewR));   // thinner with a far view: the land far away still shows through the air
    F.world.gi = set.preset >= 1; F.world.giDynamic = true; F.world.ssgi = set.preset >= 1 ? 1.f : 0.f; F.world.clouds = set.clouds ? 0.3f : 0.f;
    glm::vec3 sunDirNow = SUN, sunColNow(1.0f, 0.96f, 0.88f); float sunINow = 2.4f, daylightNow = 1, starsNow = 0;
    if (g_life && state == ST_GAME) { const Life::Sky ls = g_life->sky(set.clouds); F.world.sky = ls.sky; F.world.fogColor = ls.fog; F.world.fogDensity *= ls.fogMul; F.world.clouds = ls.clouds;   // the day and night, the weather
      sunDirNow = ls.sunDir; sunColNow = ls.sunCol; sunINow = ls.sunI; daylightNow = ls.daylight; starsNow = ls.stars; }
    if (set.cinematic) { auto& pp = F.world.post; pp.bloom = 1.3f; pp.vignette = 0.22f; pp.sunShafts = set.preset >= 1 ? 0.8f : 0.f; pp.saturation = 1.08f; pp.contrast = 1.05f; pp.tonemapper = 0; }
    // the view's end hides in the fog (it moves out with the view distance): the last blocks never show the empty space past them
    { const float edge = (float)set.viewR * 16.f, far3 = map3d ? (float)glm::length(m3eye - m3tgt) : (state == ST_GAME && g_life && g_life->cityOn) ? (float)g_life->camDist : (state == ST_GAME && home.on) ? (home.kind == 1 ? 130.f : 40.f) : 0.f;   // seen from above (مدينتي, an island's menu): the fog starts past what the camera looks at F.world.fogEdgeStart = edge * 0.55f + far3; F.world.fogEdgeEnd = edge * 0.93f + far3;   // the map's 3D view: the fog starts past what it looks at
      if (map3d || far3 > 0) F.world.fogDensity *= 0.25f; }
    // the near blocks hand over to the far view within one ring of chunks, by a fine dither (TAA blends it): no line where the detail changes
    { const int dR = std::min(set.viewR, gameW ? detailCap : 6); F.world.lodFadeStart = (dR - 1) * 16.f + 2.f; F.world.lodFadeEnd = dR * 16.f - 2.f;
      F.world.worldOffX = (float)std::fmod(g_anchor.x, 8192.0); F.world.worldOffZ = (float)std::fmod(g_anchor.z, 8192.0);
      F.world.lodAtCenter = map3d || (state == ST_GAME && ((g_life && g_life->cityOn) || home.on)); F.world.lodCX = (float)(focusW.x - g_anchor.x); F.world.lodCZ = (float)(focusW.z - g_anchor.z); }
    // the water: under it (its murk), and rings where the player moves at its surface (a big splash when jumping in)
    const bool underwaterNow = W && isWaterW(eyeW.x, eyeW.y, eyeW.z);
    if (underwaterNow && !g_vulkan) { F.world.sky = F.world.fogColor = glm::vec3(0.08f, 0.32f, 0.40f); F.world.fogDensity = 0.12f; }
    if (gameW && state == ST_GAME && spawned) {
      const bool atSurface = isWaterW(P.x, P.y + 0.05, P.z) && P.y + EYE > WATER - 0.35; const double sp = std::hypot(P.vx, P.vz);
      if (atSurface && !wasInWater && P.vy < -2) { ripples[ripN++ % 8] = glm::vec4((float)P.x, (float)P.z, F.time, 2.0f); ripplesW[(ripN - 1) % 8] = glm::dvec2(P.x, P.z); rippleT = 0; }
      else if (atSurface && sp > 0.4) { rippleT += dt; if (rippleT > 0.16) { rippleT = 0; ripples[ripN++ % 8] = glm::vec4((float)P.x, (float)P.z, F.time, (float)std::min(1.0, sp / 4.0)); ripplesW[(ripN - 1) % 8] = glm::dvec2(P.x, P.z); } }
      wasInWater = atSurface; }
    pge::LightItem sun; sun.type = 0; sun.dir = -sunDirNow; sun.color = sunColNow; sun.intensity = sunINow; sun.shadows = set.shadows; F.lights.push_back(sun);
    if (play && spawned) { play->meYaw = P.yaw; play->mePitch = P.pitch; play->tick(dt, aimNow(), glm::dvec3(P.x, P.y, P.z)); }
    const bool loading = state == ST_LOADING;
    // Real Premium Generation: a real frame, or (frame generation) one made from the last real one
    bool vkFrame = false; if (g_vulkan) { int vw = 0, vh = 0; vkFrame = pge::vkr::beginFrame(vw, vh);
      if (vkFrame && !loading) { if (CW) CW->draw(F, Cm); if (farW) farW->draw(F, Cm); if (play) play->draw(F); if (g_life && state == ST_GAME) g_life->draw(F); if (state == ST_MENU && menu.scr == Menu::MAIN && !g_cartBig) drawMenuCar(F, g_menuCar, g_menuCarYaw); if (state == ST_MENU && menu.scr == Menu::CHR && menuChr.on) drawMenuFigure(F, glm::dvec3(menuChr.x, menuChr.y, menuChr.z), (float)menuChr.yaw, (float)menuT); pge::vkr::Options vo; vo.deep = modOn("deep") ? 1.f : 0.f; vo.daylight = daylightNow; vo.stars = starsNow; vo.shadows = set.shadows; vo.rt = true; vo.giRays = set.preset >= 2 ? 2 : 1; vo.godRays = set.cinematic ? 1.f : 0.f;
        vo.fogStart = F.world.fogEdgeStart; vo.fogEnd = F.world.fogEdgeEnd; vo.underwater = underwaterNow; vo.waterLevel = (float)WATER; for (int i = 0; i < 8; i++) { vo.ripples[i] = ripples[i]; vo.ripples[i].x = (float)(ripplesW[i].x - g_anchor.x); vo.ripples[i].y = (float)(ripplesW[i].y - g_anchor.z); }   /* relative to the anchor */ vo.worldOffset = glm::vec2(F.world.worldOffX, F.world.worldOffZ); vo.lodFadeStart = F.world.lodFadeStart; vo.lodFadeEnd = F.world.lodFadeEnd; vo.lodAtCenter = F.world.lodAtCenter; vo.lodCenter = glm::vec2(F.world.lodCX, F.world.lodCZ); pge::vkr::drawWorld(F, Cm, vo); } }
    else if (loading) { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, dw, dh); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
    else if (rpg.s.enabled && rpg.s.frameGen && genNext && rpg.generate(Cm, dw, dh)) genNext = false;
    else { if (CW) CW->draw(F, Cm); if (farW) farW->draw(F, Cm); if (play) play->draw(F); if (g_life && state == ST_GAME) g_life->draw(F); if (state == ST_MENU && menu.scr == Menu::MAIN && !g_cartBig) drawMenuCar(F, g_menuCar, g_menuCarYaw); if (state == ST_MENU && menu.scr == Menu::CHR && menuChr.on) drawMenuFigure(F, glm::dvec3(menuChr.x, menuChr.y, menuChr.z), (float)menuChr.yaw, (float)menuT); rpg.render(R, F, Cm, dw, dh); genNext = true; }
    // kept every 20 seconds when something changed (and when the game closes)
    if (play && spawned && state == ST_GAME) { saveT += dt; if (saveT > 20 && !savePath.empty()) { saveT = 0; std::string nowS; play->saveTo(nowS); nowS += std::to_string(gameW->editsVersion()) + std::to_string((int)(P.x * 2)) + std::to_string((int)(P.z * 2));
        if (nowS != lastSave) { saveGame(cfg, *play); lastSave = nowS; } } }
    if (studioPend && play && g_life && gameW && spawned && menu.devEditing.rfind("studio:", 0) == 0) { const std::string id = menu.devEditing.substr(7); const bool veh = id == "roadster" || id == "raptor";
      if (studioPend != 2) { studioO.y = gameW->topSolid(studioO.x, studioO.z); if (studioO.y < 0) studioO.y = (int)std::floor(P.y / C); }
      if (studioPend == 3) { studioO.y = std::max(0, (int)std::floor(P.y / C)); studioPend = 0; std::ofstream of(savePath + ".o"); of << studioO.x << ' ' << studioO.y << ' ' << studioO.z; }   // an old studio without its mark: the ground you stand on
      else if (gameW->chunkAt(studioO.x, studioO.z)) { if (studioPend == 2) { std::vector<glm::ivec3> del; for (const Chunk* ch : gameW->loaded()) for (size_t i = 1; i < ch->b.size(); i++) { const Block& b = ch->b[i]; if (b.s > 0 && b.y >= studioO.y && std::abs(b.x - studioO.x) < 700 && std::abs(b.z - studioO.z) < 700) del.push_back({b.x, b.y, b.z}); } for (auto& k : del) gameW->breakAt(k.x, k.y, k.z); }
        { std::ofstream of(savePath + ".o"); of << studioO.x << ' ' << studioO.y << ' ' << studioO.z; }   // where it stands, for the next time
        const int n = id.rfind("wpn:", 0) == 0 ? g_life->wpnStudioPlace(id.substr(4), studioO) : veh ? g_life->vehStudioPlace(id == "roadster", studioO) : g_life->dgStudioPlace(id, studioO); studioPend = 0; play->toast = "ابنِ وعدّل، ومن Esc اضغط «احفظ التصميم»"; play->toastT = 4; logf("studio %s: %d placed", id.c_str(), n); } }
    if (g_map && play && !g_map->say) g_map->say = [&](const std::string& s) { if (play) { play->toast = s; play->toastT = 2.5; } };
    if (g_map && play && spawned && state == ST_GAME && (frame % 15) == 0) { const std::string s = g_map->claimCheck(P.x, P.z); if (!s.empty()) { play->toast = s; play->toastT = 3; } }
    if (g_map) { g_map->uploads(); if (play && spawned && gameW && state == ST_GAME) { g_map->tick(*gameW, (float)dt, set.mapAll); static double jmT = 0; jmT += dt; if (jmT > 60) { jmT = 0; g_map->saveExplored(); } } }
    if (g_vulkan) pge::vkr::uiNewFrame(); else pge::beginFrame();
    { ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetForegroundDrawList(); const float cx = io.DisplaySize.x / 2, cyy = io.DisplaySize.y / 2;
      if (loading && modOn("classicLS")) {   // the classic loading screen (a marketplace choice): black, and the save icon turning in the corner
        dl->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 255)); const float u = std::max(0.6f, io.DisplaySize.y / 720.f), t = (float)SDL_GetTicks() / 1000.f; const ImVec2 c(io.DisplaySize.x - 48 * u, io.DisplaySize.y - 48 * u);
        for (int i = 0; i < 8; i++) { const float a = t * 4 + i * .785f; const int al = 60 + (int)(195 * ((i + (int)(t * 8)) % 8) / 7.f); dl->AddRectFilled({c.x + std::cos(a) * 14 * u - 3 * u, c.y + std::sin(a) * 14 * u - 3 * u}, {c.x + std::cos(a) * 14 * u + 3 * u, c.y + std::sin(a) * 14 * u + 3 * u}, IM_COL32(255, 255, 255, al)); } }
      else if (loading) {   // the loading screen: dirt, the world's name, how far it has got
        const float u = std::max(0.6f, io.DisplaySize.y / 720.f), ts = 216 * u, AC = 30.f; for (float y = 0; y < io.DisplaySize.y; y += ts) for (float x = 0; x < io.DisplaySize.x; x += ts) dl->AddImage((ImTextureID)(intptr_t)ui.icons, {x, y}, {x + ts, y + ts}, {2 / AC, 0}, {3 / AC, 1 / AC}, IM_COL32(120, 120, 120, 255));
        const std::string t1 = pge::visualText(curInfo.name), t2 = pge::visualText("جارٍ تحميل العالم…"); ImFont* df = displayFont(); ImFont* bf = bodyFont();
        const ImVec2 s1 = df->CalcTextSizeA(30 * u, FLT_MAX, 0, t1.c_str()), s2 = bf->CalcTextSizeA(17 * u, FLT_MAX, 0, t2.c_str());
        dl->AddText(df, 30 * u, {cx - s1.x / 2, cyy - 70 * u}, IM_COL32(255, 255, 255, 255), t1.c_str()); dl->AddText(bf, 17 * u, {cx - s2.x / 2, cyy - 20 * u}, IM_COL32(230, 230, 230, 255), t2.c_str());
        const float pw = 360 * u, pr = gameW ? std::min(1.f, (float)gameW->loadedCount() / std::max(1, (2 * std::min(set.viewR, 16) + 1) * (2 * std::min(set.viewR, 16) + 1))) : 0;
        dl->AddRectFilled({cx - pw / 2, cyy + 20 * u}, {cx + pw / 2, cyy + 30 * u}, IM_COL32(40, 40, 40, 255)); dl->AddRectFilled({cx - pw / 2, cyy + 20 * u}, {cx - pw / 2 + pw * pr, cyy + 30 * u}, IM_COL32(110, 200, 80, 255));
        dl->AddRect({cx - pw / 2, cyy + 20 * u}, {cx + pw / 2, cyy + 30 * u}, IM_COL32(0, 0, 0, 255), 0, 0, 2); }
      else if (state == ST_GAME && play) {
        { const float k2 = std::max(1.f, io.DisplaySize.y / 900.f); if (!play->station && locked && !home.on && !(g_life && (g_life->scoped() || g_life->stFrozen() || g_life->cityOn))) { dl->AddLine({cx - 9 * k2, cyy}, {cx + 9 * k2, cyy}, IM_COL32(255, 255, 255, 220), 2 * k2); dl->AddLine({cx, cyy - 9 * k2}, {cx, cyy + 9 * k2}, IM_COL32(255, 255, 255, 220), 2 * k2); } }
        const float K = std::max(1.f, std::min(io.DisplaySize.y / 900.f, io.DisplaySize.x / 1600.f)), y0 = io.DisplaySize.y - 72 * K;
        if (!play->station && !(g_map && g_map->open) && !(g_hideHud || home.on || (g_life && (g_life->stFrozen() || g_life->cityOn)))) ui.hud(*play, dl, io.DisplaySize);
        static const char* SZ[8] = {"20 cm", "40 cm", "60 cm", "80 cm", "1 m", "1 cm", "5 cm", "10 cm"}; char sb[64]; std::snprintf(sb, sizeof sb, "%s  ·  %s", SZ[play->sizeI], play->mode == Mode::Survival ? "SURVIVAL" : "CREATIVE");
        if (!play->station && locked) dl->AddText(bodyFont(), 15 * K, {cx - 230 * K, y0 - 24 * K}, IM_COL32(255, 255, 255, 220), sb);
        const float pr = play->mineProgress(); if (pr > 0) { dl->PathArcTo({cx, cyy}, 16 * K, -1.5708f, -1.5708f + pr * 6.2832f, 32); dl->PathStroke(IM_COL32(255, 255, 255, 230), 0, 3 * K); }
        if (play->toastT > 0) { const std::string v = pge::visualText(play->toast); ImFont* bf = bodyFont(); const ImVec2 ts = bf->CalcTextSizeA(16 * K, FLT_MAX, 0, v.c_str()); dl->AddRectFilled({cx - ts.x / 2 - 12 * K, y0 - 66 * K}, {cx + ts.x / 2 + 12 * K, y0 - 34 * K}, IM_COL32(0, 0, 0, 160), 6 * K); dl->AddText(bf, 16 * K, {cx - ts.x / 2, y0 - 62 * K}, IM_COL32(255, 255, 255, 255), v.c_str()); }
        if (play->station) { ui.ledC = set.ledC; ui.ledMode = set.ledMode; ui.ledB = set.ledB; ui.ledOn = set.ledOn; ui.screen(*play, dl, io.DisplaySize);
          if (ui.ledDirty && !ImGui::IsMouseDown(0)) { ui.ledDirty = false; saveSettings(settingsFile, set); }   // the bag's LED lights: kept in the settings
          set.ledC = ui.ledC; set.ledMode = ui.ledMode; set.ledB = ui.ledB; set.ledOn = ui.ledOn; if (ui.closeAsked) { ui.closeAsked = false; play->closeStation(); openUI(false); } }
        if (g_map && !g_map->open && !play->station && gameW && !(g_hideHud || home.on || (g_life && (g_life->stFrozen() || g_life->cityOn)))) {
          if (set.mapBeams) for (auto& w : g_map->wps) if (w.on) {   // waypoints' beams in the world, with their name and how far
            const glm::mat4 vp = Cm.proj * Cm.view; auto proj = [&](double y, ImVec2& o) { const glm::vec4 q = vp * glm::vec4((float)(w.x - g_anchor.x), (float)(y - g_anchor.y), (float)(w.z - g_anchor.z), 1); if (q.w < .05f) return false; o = {(q.x / q.w * .5f + .5f) * io.DisplaySize.x, (1 - (q.y / q.w * .5f + .5f)) * io.DisplaySize.y}; return true; };
            ImVec2 a, b; const double base = std::max(w.y - 2, 0.0); if (!proj(base, a) || !proj(base + 160, b)) continue; const ImU32 c = (w.col & 0x00ffffff) | 0x99000000u;
            const float K2 = std::max(1.f, io.DisplaySize.y / 900.f); dl->AddLine(a, b, c, 4 * K2); const double d = std::hypot(w.x - P.x, w.z - P.z); char db[48]; if (d >= 1000) std::snprintf(db, sizeof db, "%.1f كم", d / 1000); else std::snprintf(db, sizeof db, "%.0f م", d);
            ImVec2 l; if (proj(std::max(P.y, base) + 3, l)) { const std::string t = pge::visualText(w.name + " · " + db); ImFont* bf = bodyFont(); const ImVec2 ts = bf->CalcTextSizeA(14 * K2, FLT_MAX, 0, t.c_str());
              dl->AddRectFilled({l.x - ts.x / 2 - 6 * K2, l.y - ts.y - 4 * K2}, {l.x + ts.x / 2 + 6 * K2, l.y + 2 * K2}, IM_COL32(0, 0, 0, 150), 4 * K2); dl->AddText(bf, 14 * K2, {l.x - ts.x / 2, l.y - ts.y - 1 * K2}, IM_COL32(255, 255, 255, 255), t.c_str()); } }
          g_map->drawMini(dl, io.DisplaySize, mapMe(), set, gameW->world()); }
        { const double now = SDL_GetTicks() / 1000.0; std::vector<std::pair<std::string, int>> rows; if (g_vc.talk) rows.push_back({g_vc.radioTx ? "تتكلم على القناة " + std::to_string((int)std::max(1.0, statValue("vch"))) : std::string("تتكلم"), 0});   // who's talking (top left)
          for (auto& [id, S] : g_vc.spk) if (S.until > now) rows.push_back({(S.radio ? "لاسلكي: " : "يتكلم: ") + S.name, S.radio ? 2 : 1});
          const float K2 = std::max(1.f, io.DisplaySize.y / 900.f); float y = 120 * K2; ImFont* f2 = ImGui::GetFont();
          for (auto& [s, kind] : rows) { const std::string v = pge::visualText(s); const ImVec2 ts = f2->CalcTextSizeA(14 * K2, FLT_MAX, 0, v.c_str()); dl->AddRectFilled({12 * K2, y}, {12 * K2 + ts.x + 20 * K2, y + ts.y + 8 * K2}, kind == 0 ? IM_COL32(40, 140, 60, 210) : kind == 2 ? IM_COL32(160, 110, 20, 220) : IM_COL32(0, 0, 0, 140), 4 * K2);
            dl->AddText(f2, 14 * K2, {22 * K2, y + 4 * K2}, IM_COL32(255, 255, 255, 255), v.c_str()); y += ts.y + 12 * K2; } }
        if (g_map && g_map->open && g_map->drawFull(dl, io.DisplaySize, mapMe(), (float)dt, set, [&](double x, double z, int kind) {
            if (kind == 1) { cfg.rsx = x; cfg.rsz = z; cfg.hasRs = true; play->toast = "صارت نقطة البداية هنا"; play->toastT = 2.5; return; }   // the start point (creative)
            P.x = x; P.z = z; const int fx = (int)std::floor(x / C), fz = (int)std::floor(z / C);
            P.y = std::max(P.y, (cfg.genv == 5 ? gameW->world().terrainH(fx, fz) : gameW->world().terrainCells(fx, fz) * C) + 3); P.smoothY = P.y; P.vx = P.vy = P.vz = 0; P.fly = true; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); })) saveSettings(settingsFile, set);
        { static bool wasEl = false; const bool nowEl = g_life && (g_life->elCfgOpen || g_life->injOpen); if (g_life && wasEl && !nowEl && !pauseOpen && !play->station) { locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); } wasEl = nowEl; }
        { static bool wasOpen = false; if (g_map && wasOpen && !g_map->open && !pauseOpen && !play->station) { locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); } wasOpen = g_map && g_map->open; }   // closed from its own button
        if (drag.on && !(SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_RMASK)) drag = Drag();   // the button went up somewhere else
        // the building aids (the original's outline, ghost, buildGrid, faceArrow and the name under the crosshair): the block you point at
        // outlined; where the piece in your hand would go (white = it fits, red = it doesn't); the grid on that surface (thin lines every
        // 20 cm, strong ones every piece size, fading out from the crosshair); an arrow on pieces that face a way
        if ((locked || !drive.empty()) && !(g_map && g_map->open) && !pauseOpen && !buildOpen && !play->station && !(g_life && (g_life->driving() || g_life->scoped() || g_life->cityOn)) && !home.on && menu.devEditing != "char") {
          const Play::Aim A = aimNow(); const glm::mat4 vp = Cm.proj * Cm.view; const ImVec2 ds = io.DisplaySize; const float K2 = std::max(1.f, ds.y / 900.f);
          auto pj = [&](double x, double y, double z, ImVec2& o2) { const glm::vec4 q = vp * glm::vec4((float)(x - g_anchor.x), (float)(y - g_anchor.y), (float)(z - g_anchor.z), 1.f); if (q.w < .05f) return false; o2 = {(q.x / q.w * .5f + .5f) * ds.x, (1 - (q.y / q.w * .5f + .5f)) * ds.y}; return true; };
          auto box3 = [&](double x0, double y0, double z0, double x1, double y1, double z1, ImU32 col, float w) { ImVec2 pt[8]; for (int i = 0; i < 8; i++) if (!pj(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0, pt[i])) return;
            static const int E3[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}}; for (auto& e3 : E3) dl->AddLine(pt[e3[0]], pt[e3[1]], col, w); };
          const Block* hb = A.ok ? gameW->blockAt(A.x, A.y, A.z) : nullptr;
          if (A.ok) { if (hb) { const double e = 0.004; box3(hb->x * C - e, hb->y * C - e, hb->z * C - e, (hb->x + footX(*hb)) * C + e, (hb->y + (hb->sy ? hb->sy : hb->s)) * C + e, (hb->z + footZ(*hb)) * C + e, IM_COL32(255, 255, 255, 150), 1.5f * K2); }
            else { const int X = A.x - ((A.x % 5) + 5) % 5, Y = A.y - ((A.y % 5) + 5) % 5, Z = A.z - ((A.z % 5) + 5) % 5; box3(X * C, Y * C, Z * C, (X + 5) * C, (Y + 5) * C, (Z + 5) * C, IM_COL32(255, 255, 255, 120), 1.5f * K2); } }
          int gx, gy, gz, gs, gsy, gfx, gfz, gr;
          if (A.ok && !(g_life && g_life->remoteHeld()) && play->ghostOf(A, gx, gy, gz, gs, gsy, gfx, gfz, gr)) {
            bool fits = !pBoxOverlap(gx, gy, gz, gs); for (int yy = gy; yy < gy + gsy && fits; yy++) for (int zz = gz; zz < gz + gfz && fits; zz++) for (int xx = gx; xx < gx + gfx; xx++) { const Block* b = gameW->blockAt(xx, yy, zz); if ((b && b->k != 1) || gameW->cGet(xx, yy, zz) > 0) { fits = false; break; } }
            // the grid on the face you build on
            if (play->bgrid && MATS[play->inv.hot[play->inv.sel]].k < 4) { const int k = A.nx ? 0 : A.ny ? 1 : 2; const int ax0 = k == 0 ? 2 : 0, ax1 = k == 1 ? 2 : 1;
              const int go3[3] = {gx, gy, gz}, nn[3] = {A.nx, A.ny, A.nz}; const double face = (nn[k] > 0 ? go3[k] : go3[k] + gs) * C, hp3[3] = {A.p.x * C, A.p.y * C, A.p.z * C};
              const double R = std::max(1.6, gs * C * 1.6), cu = hp3[ax0], cv = hp3[ax1];
              auto P3 = [&](double u, double v, double* o3) { o3[k] = face + (nn[k] > 0 ? .004 : -.004); o3[ax0] = u; o3[ax1] = v; };
              const ImU32 base = fits ? IM_COL32(255, 255, 255, 0) : IM_COL32(255, 115, 90, 0);
              auto line = [&](bool alongU, double at, bool major) { const double half = std::sqrt(std::max(0.0, R * R - (alongU ? (at - cv) * (at - cv) : (at - cu) * (at - cu)))); if (half <= 0) return; const int segs = 10;
                for (int i = 0; i < segs; i++) { const double t0 = -half + 2 * half * i / segs, t1 = -half + 2 * half * (i + 1) / segs; double a3[3], b3[3];
                  if (alongU) { P3(cu + t0, at, a3); P3(cu + t1, at, b3); } else { P3(at, cv + t0, a3); P3(at, cv + t1, b3); }
                  const double mu = alongU ? cu + (t0 + t1) / 2 : at, mv = alongU ? at : cv + (t0 + t1) / 2, d = std::hypot(mu - cu, mv - cv) / R, fade = 1 - std::clamp((d - .35) / .65, 0.0, 1.0);
                  const int al = (int)(255 * .9 * (major ? 1.0 : .5) * fade); if (al < 3) continue; ImVec2 p0, p1; if (pj(a3[0], a3[1], a3[2], p0) && pj(b3[0], b3[1], b3[2], p1)) dl->AddLine(p0, p1, base | ((ImU32)al << 24), (major ? 1.8f : 1.f) * K2); } };
              const double st = C, orgU = play->snap == 'c' ? go3[ax0] * C : 0, orgV = play->snap == 'c' ? go3[ax1] * C : 0;
              for (double u = std::floor((cu - R) / st) * st; u <= cu + R; u += st) { const double rel = (u - orgU) / (gs * C); line(false, u, std::fabs(rel - std::round(rel)) < 1e-6); }
              for (double v = std::floor((cv - R) / st) * st; v <= cv + R; v += st) { const double rel = (v - orgV) / (gs * C); line(true, v, std::fabs(rel - std::round(rel)) < 1e-6); } }
            box3(gx * C, gy * C, gz * C, (gx + gfx) * C, (gy + gsy) * C, (gz + gfz) * C, fits ? IM_COL32(255, 255, 255, 215) : IM_COL32(255, 90, 60, 230), 2.f * K2);
            { const int m = play->inv.hot[play->inv.sel]; const bool dirPiece = hasModel(m) && (m == ids::CRAFT || m == ids::CHESTB || m == ids::BED || m == 12 || m == 47 || m == 48 || (m >= 51 && m <= 54) || (m >= 33 && m <= 37) || m == 49 || (m >= 99 && m <= 104));
              if (dirPiece) { static const int TD[4][2] = {{1, 0}, {0, -1}, {-1, 0}, {0, 1}}; const double cx = (gx + gfx / 2.0) * C, cz = (gz + gfz / 2.0) * C, ty = (gy + gsy) * C + .02, L = std::max(.35, std::min(gfx, gfz) * C * .42);
                const double dx = -std::sin(play->meYaw), dz = -std::cos(play->meYaw); const double qx = std::abs(dx) > std::abs(dz) ? (dx > 0 ? 1 : -1) : 0, qz = qx ? 0 : (dz > 0 ? 1 : -1); (void)TD;
                ImVec2 tip, l2, r2; if (pj(cx + qx * L, ty, cz + qz * L, tip) && pj(cx - qx * L * .5 - qz * L * .6, ty, cz - qz * L * .5 + qx * L * .6, l2) && pj(cx - qx * L * .5 + qz * L * .6, ty, cz - qz * L * .5 - qx * L * .6, r2)) dl->AddTriangleFilled(tip, r2, l2, IM_COL32(255, 211, 74, 230)); } } }
          // the name and size of what you point at (top middle)
          if (hb && hb->m > 0 && hb->m < NMATS && !g_hideHud) { std::string nm = MAT_NAME[hb->m]; if (hb->m == LIFT) { char t[64]; std::snprintf(t, sizeof t, " · ارتفاع %.1f م", (hb->sy ? hb->sy : hb->s) * C); nm = "رافعة هيدروليكية" + std::string(t); }
            else nm += " · " + std::to_string(hb->s * 20) + " سم"; const std::string v = pge::visualText(nm); ImFont* bf = bodyFont(); const ImVec2 ts = bf->CalcTextSizeA(15 * K2, FLT_MAX, 0, v.c_str());
            dl->AddRectFilled({ds.x / 2 - ts.x / 2 - 10 * K2, 64 * K2}, {ds.x / 2 + ts.x / 2 + 10 * K2, 64 * K2 + ts.y + 8 * K2}, IM_COL32(16, 22, 30, 170), 5 * K2); dl->AddText(bf, 15 * K2, {ds.x / 2 - ts.x / 2, 68 * K2}, IM_COL32(255, 255, 255, 235), v.c_str()); } }
        if (drag.on && locked) {   // the drag follows the crosshair: on the surface it started on, whole pieces lined up with the first
          const double cam[3] = {eyeW.x / C, eyeW.y / C, eyeW.z / C}, dir[3] = {fwd.x, fwd.y, fwd.z}; const double sz = drag.s, o3[3] = {(double)drag.o.x, (double)drag.o.y, (double)drag.o.z};
          int pk = drag.k; double ps = drag.surf; if (drag.k != 1 && std::fabs(dir[1]) > std::fabs(dir[drag.k])) { pk = 1; ps = o3[1] + sz / 2; }
          drag.valid = false;
          if (std::fabs(dir[pk]) >= .18) { const double t = (ps - cam[pk]) / dir[pk]; const double p[3] = {cam[0] + dir[0] * t, cam[1] + dir[1] * t, cam[2] + dir[2] * t};
            const double d0 = std::sqrt(std::pow(o3[0] + sz / 2 - cam[0], 2) + std::pow(o3[1] + sz / 2 - cam[1], 2) + std::pow(o3[2] + sz / 2 - cam[2], 2));
            if (t > 0 && t <= d0 + 12 / C) { int c[3] = {drag.o.x, drag.o.y, drag.o.z}; for (int a = 0; a < 3; a++) if (a != pk) c[a] = (int)(o3[a] + std::round((p[a] - sz / 2 - o3[a]) / sz) * sz);
              int lo[3], hi[3]; long n = 1; for (int a = 0; a < 3; a++) { lo[a] = std::min((int)o3[a], c[a]); hi[a] = std::max((int)o3[a], c[a]) + drag.s; n *= (hi[a] - lo[a]) / drag.s; }
              for (int a = 0; a < 3 && n > 144; a++) { if (a == pk) continue; while (n > 144 && hi[a] - lo[a] > drag.s) { if (c[a] > o3[a]) hi[a] -= drag.s; else lo[a] += drag.s; n = 1; for (int b2 = 0; b2 < 3; b2++) n *= (hi[b2] - lo[b2]) / drag.s; } }   // 144 pieces at most
              drag.lo = {lo[0], lo[1], lo[2]}; drag.hi = {hi[0], hi[1], hi[2]}; drag.n = (int)n; drag.valid = true; } }
          if (drag.valid && drag.n > 1) { const glm::mat4 vp = Cm.proj * Cm.view; const ImVec2 ds = io.DisplaySize; ImVec2 pt[8]; bool ok = true;
            for (int i = 0; i < 8; i++) { const glm::dvec3 w((i & 1 ? drag.hi.x : drag.lo.x) * C, (i & 2 ? drag.hi.y : drag.lo.y) * C, (i & 4 ? drag.hi.z : drag.lo.z) * C); const glm::vec4 q = vp * glm::vec4(glm::vec3(w - g_anchor), 1);
              if (q.w < .05f) { ok = false; break; } pt[i] = {(q.x / q.w * .5f + .5f) * ds.x, (1 - (q.y / q.w * .5f + .5f)) * ds.y}; }
            if (ok) { static const int E2[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}}; for (auto& e2 : E2) dl->AddLine(pt[e2[0]], pt[e2[1]], IM_COL32(255, 211, 74, 230), 2.f); }
            const std::string t = pge::visualText(std::to_string(drag.n) + " قطعة · اترك الزر وتنبني"); const ImVec2 ts = bodyFont()->CalcTextSizeA(15 * K, FLT_MAX, 0, t.c_str());
            dl->AddRectFilled({cx - ts.x / 2 - 10 * K, cyy + 28 * K}, {cx + ts.x / 2 + 10 * K, cyy + 54 * K}, IM_COL32(0, 0, 0, 150), 5 * K); dl->AddText(bodyFont(), 15 * K, {cx - ts.x / 2, cyy + 32 * K}, IM_COL32(255, 230, 150, 255), t.c_str()); } }
        if (g_life && !(g_map && g_map->open) && !play->station) { const glm::mat4 vp = Cm.proj * Cm.view; const ImVec2 ds = io.DisplaySize;   // rain, the bars, the weapon, the death screen
          if (buildOpen) {   // the build settings (the original's buildMenu): the piece's size, how it sticks, how it lines up on the block, the grid
            const float K = std::max(1.f, ds.y / 900.f); ImFont* bf = bodyFont(); const ImVec2 m2 = ImGui::GetIO().MousePos; const bool clk = ImGui::IsMouseClicked(0);
            const float W2 = 560 * K, H2 = 420 * K, x0 = ds.x / 2 - W2 / 2, y0 = ds.y / 2 - H2 / 2;
            dl->AddRectFilled({0, 0}, ds, IM_COL32(0, 0, 0, 120)); dl->AddRectFilled({x0, y0}, {x0 + W2, y0 + H2}, IM_COL32(28, 32, 38, 245), 10 * K); dl->AddRect({x0, y0}, {x0 + W2, y0 + H2}, IM_COL32(0, 0, 0, 255), 10 * K, 0, 2 * K);
            auto T = [&](const std::string& t, float sz, ImVec2 at, ImU32 col, float al) { const std::string v = pge::visualText(t); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); dl->AddText(bf, sz, {at.x - ts.x * al, at.y}, col, v.c_str()); return ts; };
            auto chip = [&](float x, float y, float w, const std::string& t, bool on) { const bool h = m2.x >= x && m2.x < x + w && m2.y >= y && m2.y < y + 34 * K;
              dl->AddRectFilled({x, y}, {x + w, y + 34 * K}, on ? IM_COL32(255, 210, 61, 255) : h ? IM_COL32(70, 76, 86, 255) : IM_COL32(52, 56, 64, 255), 6 * K); T(t, 15 * K, {x + w / 2, y + 8 * K}, on ? IM_COL32(20, 20, 20, 255) : IM_COL32(235, 235, 235, 255), .5f); return h && clk; };
            T("إعدادات البناء", 22 * K, {x0 + W2 - 20 * K, y0 + 16 * K}, IM_COL32(255, 255, 255, 255), 1); if (chip(x0 + 16 * K, y0 + 14 * K, 120 * K, "إغلاق (C)", false)) { buildOpen = false; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); }
            float y = y0 + 64 * K; const float right = x0 + W2 - 20 * K;
            T("حجم القطعة", 16 * K, {right, y}, IM_COL32(200, 205, 210, 255), 1); y += 26 * K;
            { static const char* SZ[8] = {"1 سم", "5 سم", "10 سم", "20 سم", "40 سم", "60 سم", "80 سم", "1 م"}; static const int ID[8] = {5, 6, 7, 0, 1, 2, 3, 4}; const float w = (W2 - 40 * K - 7 * 6 * K) / 8;
              for (int i = 0; i < 8; i++) if (chip(right - (i + 1) * w - i * 6 * K, y, w, SZ[i], play->sizeI == ID[i])) play->sizeI = ID[i]; } y += 50 * K;
            T("طريقة الالتصاق", 16 * K, {right, y}, IM_COL32(200, 205, 210, 255), 1); y += 26 * K;
            { const char* N[3] = {"في المنتصف", "شبكة بحجم القطعة", "على حافة القطعة"}; const char V3[3] = {'c', 'g', 'f'}; const float w = (W2 - 40 * K - 2 * 8 * K) / 3; for (int i = 0; i < 3; i++) if (chip(right - (i + 1) * w - i * 8 * K, y, w, N[i], play->snap == V3[i])) play->snap = V3[i]; }
            y += 40 * K; T(play->snap == 'c' ? "نص القطعة يروح مكان ما تأشر (كل 20 سم)، وعلى قطعة بنفس حجمها تصطف معها" : play->snap == 'g' ? "القطعة تنحط على شبكة العالم بحجمها" : "القطعة تنحط على حافة البلوكة اللي تأشر عليها", 13 * K, {right, y}, IM_COL32(170, 175, 180, 255), 1); y += 30 * K;
            T("المحاذاة على البلوكة", 16 * K, {right, y}, IM_COL32(200, 205, 210, 255), 1); y += 26 * K;
            { const char* N[3] = {"مثل الالتصاق", "في نص البلوكة", "بين بلوكتين"}; const char V3[3] = {'o', 'm', 'e'}; const float w = (W2 - 40 * K - 2 * 8 * K) / 3; for (int i = 0; i < 3; i++) if (chip(right - (i + 1) * w - i * 8 * K, y, w, N[i], play->align == V3[i])) play->align = V3[i]; }
            y += 40 * K; T(play->align == 'm' ? "نص القطعة على نص البلوكة اللي تأشر عليها بالضبط" : play->align == 'e' ? "نص القطعة على الخط اللي بين البلوكة واللي جنبها (الجهة الأقرب)" : "حسب طريقة الالتصاق", 13 * K, {right, y}, IM_COL32(170, 175, 180, 255), 1); y += 30 * K;
            T("شبكة البناء", 16 * K, {right, y}, IM_COL32(200, 205, 210, 255), 1); y += 26 * K;
            { const float w = (W2 - 40 * K - 8 * K) / 2; if (chip(right - w, y, w, "تظهر", play->bgrid)) play->bgrid = true; if (chip(right - 2 * w - 8 * K, y, w, "مخفية", !play->bgrid)) play->bgrid = false; }
            if (clk && !(m2.x >= x0 && m2.x < x0 + W2 && m2.y >= y0 && m2.y < y0 + H2)) { buildOpen = false; locked = drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); } }
          { const Play::Aim A = aimNow(); g_life->aimCell = glm::ivec3(A.x, A.y, A.z); g_life->aimOk = A.ok; g_life->aimNy = A.ny; g_life->aimN = glm::ivec3(A.nx, A.ny, A.nz); }   // what the cross points at, for the HUD (the engines' mods)
          g_life->drawHud(dl, ds, [&](const glm::dvec3& p, ImVec2& o) { const glm::vec4 q = vp * glm::vec4((float)(p.x - g_anchor.x), (float)(p.y - g_anchor.y), (float)(p.z - g_anchor.z), 1); if (q.w < .05f) return false;
            o = {(q.x / q.w * .5f + .5f) * ds.x, (1 - (q.y / q.w * .5f + .5f)) * ds.y}; return true; }, !(g_hideHud || home.on || (g_life && (g_life->stFrozen() || g_life->cityOn)))); }
        if (g_life && (f3Info || f3Borders) && !(g_map && g_map->open)) {   // F3 (like Minecraft): where you are and how the world is doing · F3+G: the chunk's borders
          const glm::mat4 vp = Cm.proj * Cm.view; const ImVec2 ds = io.DisplaySize; const float K = std::max(1.f, ds.y / 900.f);
          auto pj = [&](glm::dvec3 p, ImVec2& o) { const glm::vec4 q = vp * glm::vec4((float)(p.x - g_anchor.x), (float)(p.y - g_anchor.y), (float)(p.z - g_anchor.z), 1); if (q.w < .05f) return false; o = {(q.x / q.w * .5f + .5f) * ds.x, (1 - (q.y / q.w * .5f + .5f)) * ds.y}; return true; };
          const double CM = CS * C; const int ccx = (int)std::floor(P.x / CM), ccz = (int)std::floor(P.z / CM);
          if (f3Borders) { ImDrawList* bl = ImGui::GetBackgroundDrawList(); (void)bl;
            auto seg = [&](glm::dvec3 a, glm::dvec3 b, ImU32 col) { const int n = std::max(1, (int)(glm::length(b - a) / 1.0)); ImVec2 p0; bool h0 = pj(a, p0); for (int i = 1; i <= n; i++) { ImVec2 p1; const bool h1 = pj(a + (b - a) * ((double)i / n), p1); if (h0 && h1) dl->AddLine(p0, p1, col, 1.5f); p0 = p1; h0 = h1; } };
            const double x0 = ccx * CM, z0 = ccz * CM, y0 = std::floor(P.y) - 16, y1 = std::floor(P.y) + 24;
            for (double k = 0; k <= CM + 1e-6; k += 2) { seg({x0 + k, y0, z0}, {x0 + k, y1, z0}, IM_COL32(255, 210, 61, 190)); seg({x0 + k, y0, z0 + CM}, {x0 + k, y1, z0 + CM}, IM_COL32(255, 210, 61, 190)); seg({x0, y0, z0 + k}, {x0, y1, z0 + k}, IM_COL32(255, 210, 61, 190)); seg({x0 + CM, y0, z0 + k}, {x0 + CM, y1, z0 + k}, IM_COL32(255, 210, 61, 190)); }
            for (double y = y0; y <= y1; y += 2) { seg({x0, y, z0}, {x0 + CM, y, z0}, IM_COL32(255, 210, 61, 190)); seg({x0 + CM, y, z0}, {x0 + CM, y, z0 + CM}, IM_COL32(255, 210, 61, 190)); seg({x0 + CM, y, z0 + CM}, {x0, y, z0 + CM}, IM_COL32(255, 210, 61, 190)); seg({x0, y, z0 + CM}, {x0, y, z0}, IM_COL32(255, 210, 61, 190)); }
            for (int a = -1; a <= 2; a++) for (int b = -1; b <= 2; b++) if (a == -1 || a == 2 || b == -1 || b == 2) seg({(ccx + a) * CM, y0, (ccz + b) * CM}, {(ccx + a) * CM, y1, (ccz + b) * CM}, IM_COL32(255, 59, 48, 220)); }
          if (f3Info) { static double fpsS = 60; fpsS += (1.0 / std::max(1e-4, realDt) - fpsS) * .05; const double inX = std::fmod(std::fmod(P.x, CM) + CM, CM), inZ = std::fmod(std::fmod(P.z, CM) + CM, CM);
            char b[900]; std::snprintf(b, sizeof b, "BLOCK I C++ %s · %.0f FPS · %s\nXYZ: %.2f / %.2f / %.2f\nChunk: %d %d  ·  داخل الشنك: %.1f %.1f\nChunk 16×16 م · محمّل: %d · بانتظار البناء: %d\nمسافة الرؤية: %d شنك\nكائنات: %d · مركبات: %d\nالاتجاه: %.0f° · الميل: %.0f°\nالوقت: %.3f · اليوم %d\nF3+G حدود الشنك",
              g_version.c_str(), fpsS, g_vulkan ? "Vulkan" : "OpenGL", P.x - cfg.spx, P.y - WATER, P.z - cfg.spz, ccx, ccz, inX, inZ, (int)W->loadedCount(), W->pendingJobs(), set.viewR, (int)g_life->mobs.size(), (int)g_life->cars.size(),
              std::fmod(std::fmod(-P.yaw * 180 / PI_D, 360) + 360, 360), P.pitch * 180 / PI_D, g_life->tod, g_life->day + 1);
            std::istringstream is(b); std::string line; float y = 54 * K; ImFont* bf = bodyFont();
            while (std::getline(is, line)) { const std::string v = pge::visualText(line); const ImVec2 ts = bf->CalcTextSizeA(15 * K, FLT_MAX, 0, v.c_str()); dl->AddRectFilled({8 * K, y - 2 * K}, {16 * K + ts.x, y + ts.y + 2 * K}, IM_COL32(0, 0, 0, 140)); dl->AddText(bf, 15 * K, {12 * K, y}, IM_COL32(235, 235, 235, 255), v.c_str()); y += ts.y + 5 * K; } } }
        if (home.on && !pauseOpen) {   // an island's own main menu
          if (locked) { locked = false; SDL_SetRelativeMouseMode(SDL_FALSE); }
          const int b = menu.home(dl, io.DisplaySize, (float)dt, home.spec); const int last = (int)home.spec.btns.size() - 1;
          if (b == last) leaveWorld();
          else if (b == 0) { home.on = false; if (home.kind == 0 && g_life) g_life->zrPending = true; if (home.kind == 1 && g_life) g_life->cityStart(glm::dvec3(P.x, P.y, P.z));
            locked = drive.empty() && home.kind != 1; SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); }
          else if (b == 1 && home.kind == 2) {   // a player's island from the start: its save goes, a fresh copy of its map
            const std::string id = home.islId; leaveWorld(); saveJoin(); std::error_code ec; for (const char* x : {"~play.sav", "~play.sav.jm", "~play.sav.lod"}) std::filesystem::remove(islDir + id + x, ec); hooks.isl("play", id); }
          else if (b == 1 && home.kind == 1) {   // مدينة جديدة: the old city goes, a new one starts
            std::string f; for (auto& w : listWorlds(offDir)) if (w.name == "مدينتي") f = w.file; leaveWorld(); saveJoin(); if (!f.empty()) { std::error_code ec; std::filesystem::remove(f, ec); std::filesystem::remove(f + ".lod", ec); } refreshWorlds(); hooks.island(1); } }
        if (g_life && g_life->leaveAsk) { g_life->leaveAsk = false; leaveWorld(); }   // ZOMBIE ROUND's game over: القائمة الرئيسية
        if (menu.devEditing == "char" && charSeedPend && spawned && gameW->chunkAt(charO.x + 30, charO.z) && gameW->chunkAt(charO.x, charO.z - 34)) {   // the character studio: its ground, then the default figure
          charO.y = gameW->topSolid(charO.x + 30, charO.z);
          if (charSeedPend >= 2) {
            if (charSeedPend == 3) { std::vector<glm::ivec3> rm; for (const Chunk* ch : gameW->loaded()) for (size_t i = 1; i < ch->b.size(); i++) { const Block& b = ch->b[i]; if (b.s <= 0) continue;
                const int x = b.x - charO.x, y = b.y - charO.y, z = b.z - charO.z; if (x >= -24 && x <= 24 && z >= -24 && z <= 24 && y >= 0 && y <= 60) rm.push_back({b.x, b.y, b.z}); }
              for (auto& r : rm) gameW->breakAt(r.x, r.y, r.z); }
            std::set<int64_t> used; auto K = [](int x, int y, int z) { return ((int64_t)(x + 64) << 32) | ((int64_t)(y + 64) << 16) | (int64_t)(z + 64); };
            auto fill = [&](int x0, int x1, int y0, int y1, int z0, int z1, int m) { for (int y = y0; y < y1; y++) for (int z = z0; z < z1; z++) for (int x = x0; x < x1; x++) { if (used.count(K(x, y, z))) continue;
                int s = 1; for (int t = 5; t > 1; t--) { if (x + t > x1 || y + t > y1 || z + t > z1) continue; bool ok = true; for (int a = 0; a < t && ok; a++) for (int b = 0; b < t && ok; b++) for (int c = 0; c < t; c++) if (used.count(K(x + a, y + b, z + c))) { ok = false; break; } if (ok) { s = t; break; } }
                for (int a = 0; a < s; a++) for (int b = 0; b < s; b++) for (int c = 0; c < s; c++) used.insert(K(x + a, y + b, z + c));
                gameW->place(charO.x + x, charO.y + y, charO.z + z, s, m); } };
            auto mv = charKey.empty() ? mobVoxes().end() : mobVoxes().find(charKey);
            if (mv != mobVoxes().end()) for (auto& q : mv->second) gameW->place(charO.x + q.v.x, charO.y + q.v.y, charO.z + q.v.z, q.v.s, q.m > 0 ? q.m : 4);
            else { fill(-5, 5, 0, 3, -3, 3, 73); fill(-5, 5, 3, 15, -3, 3, 72); fill(-6, 6, 15, 28, -3, 3, 81); fill(-10, -6, 21, 28, -3, 3, 81); fill(6, 10, 21, 28, -3, 3, 81); fill(-10, -6, 15, 21, -3, 3, 4); fill(6, 10, 15, 21, -3, 3, 4);
            fill(-2, -1, 32, 33, -4, -3, 73); fill(1, 2, 32, 33, -4, -3, 73); fill(-4, 4, 34, 36, -4, 4, 85); fill(-4, 4, 28, 34, -4, 4, 4); }
            if (charSeedPend == 2) { P.x = (charO.x + .5) * C; P.z = (charO.z - 34) * C; P.y = charO.y * C + .01; P.smoothY = P.y; P.yaw = 3.14159265; P.pitch = -.05; P.vx = P.vy = P.vz = 0; } }
          charSeedPend = 0; }
        if (menu.devEditing == "char" && !pauseOpen && !charSeedPend) {   // the bounds: legs red, body blue, arms green, head yellow (each studio block = a quarter on the character)
          const glm::mat4 vp = Cm.proj * Cm.view; auto pj = [&](double x, double y, double z, ImVec2& o) { const glm::vec4 q = vp * glm::vec4((float)((charO.x + x) * C - g_anchor.x), (float)((charO.y + y) * C - g_anchor.y), (float)((charO.z + z) * C - g_anchor.z), 1.f);
            if (q.w < .05f) return false; o = {(q.x / q.w * .5f + .5f) * io.DisplaySize.x, (1 - (q.y / q.w * .5f + .5f)) * io.DisplaySize.y}; return true; };
          auto box = [&](int x0, int x1, int y0, int y1, int z0, int z1, ImU32 col) { ImVec2 p[8]; for (int i = 0; i < 8; i++) if (!pj(i & 1 ? x1 : x0, i & 2 ? y1 : y0, i & 4 ? z1 : z0, p[i])) return;
            static const int E[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}}; for (auto& e : E) dl->AddLine(p[e[0]], p[e[1]], col, 2); };
          box(-5, 0, 0, 15, -3, 3, IM_COL32(255, 106, 90, 220)); box(0, 5, 0, 15, -3, 3, IM_COL32(255, 106, 90, 220)); box(-6, 6, 15, 28, -3, 3, IM_COL32(90, 168, 255, 220));
          box(-10, -6, 15, 28, -3, 3, IM_COL32(106, 214, 106, 220)); box(6, 10, 15, 28, -3, 3, IM_COL32(106, 214, 106, 220)); box(-4, 4, 28, 36, -4, 4, IM_COL32(255, 210, 61, 220));
          ImVec2 a, b, c2; if (pj(0, 0, -12, a) && pj(-1.5, 0, -9, b) && pj(1.5, 0, -9, c2)) dl->AddTriangleFilled(a, c2, b, IM_COL32(255, 210, 61, 230)); }   // the arrow: where the face looks
        if (!menu.devEditing.empty() && !pauseOpen) {   // وضع المطور: the bar on top, and where the menu's camera stands
          const float K = std::max(1.f, io.DisplaySize.y / 900.f); ImFont* bf = bodyFont();
          const std::string bt = pge::visualText(devPreview ? "هذا اللي يطلع بالقائمة · Esc للرجوع" : menu.devEditing == "char" ? (charKey.empty() ? std::string("مصمم الشخصية · القطعة هنا = ربع حجمها · Esc للحفظ") : "شكل " + charKeyName + " · القطعة هنا = ربع حجمها · Esc للحفظ") : menu.devEditing.rfind("studio:", 0) == 0 ? "الاستوديو · عدّل التصميم · Esc للحفظ" : menu.devEditing == "zr" ? "وضع المطور · خريطة ZOMBIE ROUND · Esc للخيارات" : "وضع المطور · خلفية القائمة · Esc للخيارات"); const ImVec2 ts = bf->CalcTextSizeA(16 * K, FLT_MAX, 0, bt.c_str());
          dl->AddRectFilled({cx - ts.x / 2 - 16 * K, 10 * K}, {cx + ts.x / 2 + 16 * K, 18 * K + ts.y + 8 * K}, IM_COL32(232, 182, 40, 235)); dl->AddRect({cx - ts.x / 2 - 16 * K, 10 * K}, {cx + ts.x / 2 + 16 * K, 18 * K + ts.y + 8 * K}, IM_COL32(0, 0, 0, 255), 0, 0, 2 * K);
          dl->AddText(bf, 16 * K, {cx - ts.x / 2, 14 * K + 4 * K}, IM_COL32(25, 25, 25, 255), bt.c_str());
          const MenuCam& mc = devCam.on ? devCam : menuCam;
          if (menu.devEditing == "menu" && mc.on && !devPreview) { const glm::mat4 vp = Cm.proj * Cm.view; const glm::vec4 q = vp * glm::vec4((float)(mc.x - g_anchor.x), (float)(mc.y - g_anchor.y), (float)(mc.z - g_anchor.z), 1.f);
            if (q.w > .1f) { const ImVec2 o((q.x / q.w * .5f + .5f) * io.DisplaySize.x, (1 - (q.y / q.w * .5f + .5f)) * io.DisplaySize.y); const float s = std::clamp(220.f / q.w, 6.f, 26.f) * K;
              dl->AddRectFilled({o.x - s, o.y - s * .65f}, {o.x + s * .55f, o.y + s * .65f}, IM_COL32(42, 45, 51, 240)); dl->AddRect({o.x - s, o.y - s * .65f}, {o.x + s * .55f, o.y + s * .65f}, IM_COL32(255, 200, 61, 255), 0, 0, 1.5f * K);
              dl->AddTriangleFilled({o.x + s * .55f, o.y}, {o.x + s * 1.15f, o.y - s * .5f}, {o.x + s * 1.15f, o.y + s * .5f}, IM_COL32(255, 200, 61, 255)); dl->AddCircleFilled({o.x - s * .5f, o.y - s * .95f}, s * .35f, IM_COL32(255, 200, 61, 255)); dl->AddCircleFilled({o.x, o.y - s * .95f}, s * .35f, IM_COL32(255, 200, 61, 255));
              const std::string ct = pge::visualText("كاميرا القائمة"); const ImVec2 cs = bf->CalcTextSizeA(13 * K, FLT_MAX, 0, ct.c_str()); dl->AddText(bf, 13 * K, {o.x - cs.x / 2, o.y + s * .8f}, IM_COL32(255, 222, 120, 255), ct.c_str()); } } }
        if (menu.devEditing == "zr" && g_life) { g_life->zrPending = false; if (g_life->zr) g_life->zrEnd(); }   // the map is edited, the game doesn't start
        if (pauseOpen && !play->station) menu.draw(dl, io.DisplaySize, (float)dt, set, rpg, hooks);
      }
      else { cartFrame(menu, realDt, menu.scr == Menu::MAIN && !introCovers(), prefDir);
        if (!introCovers() && !g_cartBig) menu.draw(dl, io.DisplaySize, (float)dt, set, rpg, hooks);
        if (!benchResult.empty()) { const float K = std::max(1.f, io.DisplaySize.y / 900.f); ImFont* bf = bodyFont(); std::istringstream is(benchResult); std::string line; std::vector<std::string> L; while (std::getline(is, line)) L.push_back(line);
          const float lh = 24 * K, w = 760 * K, h = (L.size() + 3) * lh; const ImVec2 a(cx - w / 2, cyy - h / 2), b(cx + w / 2, cyy + h / 2);
          dl->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 150)); dl->AddRectFilled(a, b, IM_COL32(20, 22, 26, 245)); dl->AddRect(a, b, IM_COL32(0, 0, 0, 255), 0, 0, 2 * K);
          float y = a.y + lh * .6f; const std::string t = pge::visualText("نتيجة اختبار الأداء"); dl->AddText(displayFont(), 24 * K, {cx - displayFont()->CalcTextSizeA(24 * K, FLT_MAX, 0, t.c_str()).x / 2, y}, IM_COL32(255, 222, 40, 255), t.c_str()); y += lh * 1.4f;
          for (auto& l : L) { const size_t bar = l.find('|');
            if (bar == std::string::npos) { const std::string v = pge::visualText(l); dl->AddText(bf, 14 * K, {a.x + 20 * K, y}, IM_COL32(200, 200, 200, 255), v.c_str()); }
            else { const std::string n = pge::visualText(l.substr(0, bar)), r = l.substr(bar + 1); dl->AddText(bf, 16 * K, {b.x - 20 * K - bf->CalcTextSizeA(16 * K, FLT_MAX, 0, n.c_str()).x, y}, IM_COL32(255, 255, 255, 255), n.c_str());
              dl->AddText(bf, 16 * K, {a.x + 20 * K, y}, IM_COL32(255, 222, 40, 255), r.c_str()); }
            y += lh; }
          const std::string f = pge::visualText("انحفظت في التنزيلات · Esc للإغلاق"); dl->AddText(bf, 13 * K, {a.x + 20 * K, b.y - lh}, IM_COL32(190, 190, 190, 255), f.c_str()); } }
      if (bench.on) { const float K = std::max(1.f, io.DisplaySize.y / 900.f); char b[160]; std::snprintf(b, sizeof b, "اختبار الأداء %d/8 · %s", std::max(1, bench.phase + 1), bench.phase >= 0 && bench.phase < 8 ? BN[bench.phase] : "التحميل…");
        const std::string v = pge::visualText(b); ImFont* bf = bodyFont(); const ImVec2 ts = bf->CalcTextSizeA(18 * K, FLT_MAX, 0, v.c_str()); dl->AddRectFilled({cx - ts.x / 2 - 14 * K, 20 * K}, {cx + ts.x / 2 + 14 * K, 24 * K + ts.y + 8 * K}, IM_COL32(0, 0, 0, 180), 6 * K); dl->AddText(bf, 18 * K, {cx - ts.x / 2, 24 * K}, IM_COL32(255, 255, 255, 255), v.c_str()); }
      if (g_vulkan && rpg.s.showStats && !loading) { char b[200]; std::snprintf(b, sizeof b, "Vulkan  %s%s  %d×%d  GPU %.1f ms  FPS %.0f", pge::vkr::gpuName().c_str(), pge::vkr::rtSupported() ? "  RT" : "", dw0, dh0, pge::vkr::gpuMs(), io.Framerate);
        const float K = std::max(1.f, io.DisplaySize.y / 900.f); const std::string v = pge::visualText(b); ImFont* bf = bodyFont(); const ImVec2 ts = bf->CalcTextSizeA(15 * K, FLT_MAX, 0, v.c_str());
        const float sx = io.DisplaySize.x - ts.x - 24 * K, sy = 8 * K; dl->AddRectFilled({sx, sy}, {sx + ts.x + 14 * K, sy + ts.y + 8 * K}, IM_COL32(0, 0, 0, 160), 4 * K); dl->AddText(bf, 15 * K, {sx + 7 * K, sy + 4 * K}, IM_COL32(255, 255, 255, 255), v.c_str()); }
      else if (rpg.s.showStats && !loading) { char b[200]; std::snprintf(b, sizeof b, "RPG  %s  %d×%d → %d×%d  GPU %.1f ms%s%s  FPS %.0f", pge::rpgModeName(rpg.s.mode), rpg.internalW, rpg.internalH, rpg.outW, rpg.outH, rpg.gpuMs, rpg.s.neural ? "  AI" : "", rpg.s.frameGen ? "  FG" : "", io.Framerate);
        const float K = std::max(1.f, io.DisplaySize.y / 900.f); const std::string v = pge::visualText(b); ImFont* bf = bodyFont(); const ImVec2 ts = bf->CalcTextSizeA(15 * K, FLT_MAX, 0, v.c_str());
        const float sx = io.DisplaySize.x - ts.x - 24 * K, sy = 8 * K; dl->AddRectFilled({sx, sy}, {sx + ts.x + 14 * K, sy + ts.y + 8 * K}, IM_COL32(0, 0, 0, 160), 4 * K); dl->AddText(bf, 15 * K, {sx + 7 * K, sy + 4 * K}, IM_COL32(255, 255, 255, 255), v.c_str()); }
    }
    { ImDrawList* fdl = ImGui::GetForegroundDrawList(); const ImVec2 ds = ImGui::GetIO().DisplaySize;   // the cartoon big, the boot and the splash (over everything)
      if (state == ST_MENU) cartBigDraw(fdl, ds); else if (g_cartBig) cartClose();
      if (state != ST_MENU && g_cart.playing()) g_cart.pause();
      introDraw(fdl, ds, (float)std::min(realDt, .05), menuW && menuW->ready(glm::dvec3(menuCfg.spx, 0, menuCfg.spz))); }
    if (g_vulkan) pge::vkr::endFrame(vkFrame ? dshot : std::string()); else pge::endFrame(AW, dshot); dshot.clear();
  }
  if (g_cartDlTh.joinable()) g_cartDlTh.detach();
  if (play && spawned) { play->closeStation(); saveGame(cfg, *play); }
  // Premium Games: the game is closing (its black screen comes in smoothly before the window goes)
  if (const char* ev = std::getenv("PREMIUM_GAMES_EVENTS"); ev && *ev) {
    if (FILE* o = std::fopen(ev, "ab")) { std::fputs("quit\n", o); std::fclose(o); }
    const Uint32 t0 = SDL_GetTicks(); while (SDL_GetTicks() - t0 < 650) { SDL_PumpEvents(); SDL_Delay(15); } }
  farW.reset(); play.reset(); gameW.reset(); menuW.reset();
  if (g_vulkan) pge::vkr::closeWindow(AW.win); else { rpg.shutdown(); R.shutdown(); pge::closeWindow(AW); }
  if (g_map) g_map->saveExplored(true); saveJoin(); g_extraHit = nullptr; g_life.reset(); trophiesSave(); g_net.stop();   // before the statics go (the trophies' file name is one of them)
  return 0;
}
