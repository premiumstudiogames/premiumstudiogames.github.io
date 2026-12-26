// BLOCK I (C++) on Premium Engine: the program. The world, its meshes and the player's movement are the original's,
// ported line by line; the picture is drawn by the engine's renderer (its lighting, shadows, ray traced light on High).
#include <SDL.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#define _USE_MATH_DEFINES
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include "app.h"
#include "chunks.h"
#include "inv_ui.h"
#include "play.h"
#include "gl.h"
#include "mats_data.h"
#include "renderer.h"
#include "stb_image.h"

using namespace blocki;

namespace {
std::string dataDir;
// ---------------------------------------------------------------- the player (the original's P, moveP, boxHits, tryStep)
struct Player { double x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, yaw = 0, pitch = 0; bool g = false, fly = false; double smoothY = 0, snk = 0; };
const double PW = 0.4, PH = 1.95, EYE = 1.78;
Player P; Chunks* W = nullptr;

bool boxHits(double x0, double y0, double z0, double x1, double y1, double z1) {
  const int a = (int)std::floor(x0 / C), b = (int)std::floor((x1 - 1e-4) / C), c = (int)std::floor(y0 / C), d = (int)std::floor((y1 - 1e-4) / C), e = (int)std::floor(z0 / C), f = (int)std::floor((z1 - 1e-4) / C);
  for (int y = c; y <= d; y++) {
    if (y < 0 || y >= HC) { for (int z = e; z <= f; z++) for (int x = a; x <= b; x++) if (W->cGet(x, y, z) != 0) return true; continue; }
    for (int z = e; z <= f; z++) for (int x = a; x <= b; x++) {
      const Chunk* ch = W->chunkAt(x, z); if (!ch || !ch->gen) return true;
      const int v = ch->g[(x - ch->x0) + CS * ((z - ch->z0) + CS * y)];
      if (v) { const Block& rb = ch->b[v]; if (rb.k != 1) return true; }
    }
  }
  return false;
}
bool pHits(double x, double y, double z) { return boxHits(x - PW, y, z - PW, x + PW, y + PH, z + PW); }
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

void placeSpawn(const WorldCfg& cfg) {
  const double x = cfg.spx + 0.1, z = cfg.spz + 1.1; const int cx = (int)std::floor(x / C), cz = (int)std::floor(z / C);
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
    else if (W->cGet(x, y, z) > 0) { h = {true, x, y, z, nx, ny, nz, t}; return h; }
    if (tx < ty && tx < tz) { x += sx; t = tx; tx += ddx; nx = -sx; ny = nz = 0; }
    else if (ty < tz) { y += sy; t = ty; ty += ddy; ny = -sy; nx = nz = 0; }
    else { z += sz; t = tz; tz += ddz; nz = -sz; nx = ny = 0; }
  }
  return h;
}

unsigned loadAtlas(const std::string& file, std::vector<uint8_t>& cutout, int tiles) {
  int w = 0, h = 0, n = 0; unsigned char* px = stbi_load(file.c_str(), &w, &h, &n, 4); if (!px) return 0;
  const int tw = w / tiles; cutout.assign(tiles * tiles, 0);
  for (int t = 0; t < tiles * tiles; t++) { const int x0 = (t % tiles) * tw, y0 = (t / tiles) * tw; bool any = false;
    for (int y = y0; y < y0 + tw && !any; y++) for (int x = x0; x < x0 + tw; x++) if (px[(y * w + x) * 4 + 3] < 128) { any = true; break; } cutout[t] = any; }
  unsigned tex; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 4);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  stbi_image_free(px); return tex;
}
unsigned loadIcons(const std::string& file) {   // the original's 32 px atlas for the item pictures: sharp pixels
  int w = 0, h = 0, n = 0; unsigned char* px = stbi_load(file.c_str(), &w, &h, &n, 4); if (!px) return 0;
  unsigned tex; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); stbi_image_free(px); return tex;
}

// ---------------------------------------------------------------- the save: the player, what you carry, chests, furnaces and every block you broke or built
std::string savePath;
bool saveGame(const WorldCfg& cfg, Play& play) {
  if (savePath.empty()) return false;
  std::string o = "BLOCKI-CPP 1\nseed " + std::to_string(cfg.seed) + " " + std::to_string(cfg.genv) + "\n";
  char b[200]; std::snprintf(b, sizeof b, "player %.4f %.4f %.4f %.5f %.5f %d\n", P.x, P.y, P.z, P.yaw, P.pitch, P.fly ? 1 : 0); o += b;
  play.saveTo(o);
  for (auto& [k, v] : W->edits()) for (auto& e : v) { std::snprintf(b, sizeof b, "e %lld %d %d %d %d %d %d %d %d\n", (long long)k, e.op, e.x, e.y, e.z, e.s, e.m, e.sy, e.r); o += b; }
  const std::string tmp = savePath + ".tmp"; { std::ofstream f(tmp, std::ios::binary); if (!f) return false; f << o; if (!f) return false; }
  std::remove(savePath.c_str()); return std::rename(tmp.c_str(), savePath.c_str()) == 0;
}
bool loadGame(const WorldCfg& cfg, Play& play, bool& havePos) {
  havePos = false; std::ifstream f(savePath, std::ios::binary); if (!f) return false; std::string all((std::istreambuf_iterator<char>(f)), {});
  std::istringstream is(all); std::string line, rest; std::getline(is, line); if (line.rfind("BLOCKI-CPP", 0) != 0) return false;
  while (std::getline(is, line)) {
    if (line.rfind("seed ", 0) == 0) { int sd = 0, gv = 0; std::sscanf(line.c_str() + 5, "%d %d", &sd, &gv); if (sd != cfg.seed || gv != cfg.genv) return false; }
    else if (line.rfind("player ", 0) == 0) { int fl = 0; if (std::sscanf(line.c_str() + 7, "%lf %lf %lf %lf %lf %d", &P.x, &P.y, &P.z, &P.yaw, &P.pitch, &fl) == 6) { P.fly = fl; P.smoothY = P.y; havePos = true; } }
    else if (line.rfind("e ", 0) == 0) { long long k; Chunks::Edit e{}; if (std::sscanf(line.c_str() + 2, "%lld %d %d %d %d %d %d %d %d", &k, &e.op, &e.x, &e.y, &e.z, &e.s, &e.m, &e.sy, &e.r) >= 7) W->edits()[(int64_t)k].push_back(e); }
    else rest += line + "\n"; }
  play.loadFrom(rest); return true;
}
}  // namespace

int main(int argc, char** argv) {
  // where the data is: next to the program (data/) or the source tree
  { std::string exe = argv[0]; size_t s = exe.find_last_of("/\\"); std::string dir = s == std::string::npos ? "." : exe.substr(0, s);
    for (std::string d : {dir + "/data", dir + "/../data", dir + "/../../games/blocki-cpp/data", std::string("games/blocki-cpp/data")}) { std::ifstream f(d + "/cm.png", std::ios::binary); if (f) { dataDir = d; break; } } }
  int winW = 1280, winH = 720, preset = 1, viewR = 6; bool windowed = false, fresh = false; std::string drive, modeArg; WorldCfg cfg; cfg.seed = 1; cfg.genv = 5; cfg.biov = 3; cfg.wsz = 1000; cfg.spx = cfg.spz = 500;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i]; auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--size") { std::sscanf(next().c_str(), "%dx%d", &winW, &winH); } else if (a == "--drive") drive = next();
    else if (a == "--seed") cfg.seed = std::atoi(next().c_str()); else if (a == "--genv") cfg.genv = genvFromName(next()); else if (a == "--biov") cfg.biov = std::atoi(next().c_str());
    else if (a == "--windowed") windowed = true;
    else if (a == "--mode") modeArg = next();
    else if (a == "--save") savePath = next();
    else if (a == "--fresh") fresh = true;
    else if (a == "--preset") { std::string p = next(); preset = p == "low" ? 0 : p == "high" ? 2 : 1; } else if (a == "--view") viewR = std::atoi(next().c_str());
  }
  { std::ifstream f(dataDir + "/ores.json"); std::string s((std::istreambuf_iterator<char>(f)), {}); std::array<int, 8> r{}; int k = 0; std::string num; bool in = false;
    for (char ch : s) { if ((ch >= '0' && ch <= '9') || ch == '-') { num += ch; in = true; } else if (in) { r[k++] = std::atoi(num.c_str()); num.clear(); in = false; if (k == 8) { cfg.ores.push_back(r); k = 0; } } }
    cfg.hasOres = !cfg.ores.empty(); }
  pge::AppWindow AW; if (!pge::openWindow(AW, "BLOCK I", winW, winH, false, false)) return 1;
  if (!windowed && drive.empty()) SDL_SetWindowFullscreen(AW.win, SDL_WINDOW_FULLSCREEN_DESKTOP);
  pge::Renderer R; R.init(); R.applyPreset(preset);
  Chunks chunks(cfg); W = &chunks;
  Play play(chunks); play.mode = modeArg == "survival" ? Mode::Survival : Mode::Creative;
  std::vector<uint8_t> cutout; const unsigned atlas = loadAtlas(dataDir + "/cm.png", cutout, 30); chunks.setAtlas(atlas, 30, cutout);
  InvUI ui; ui.icons = loadIcons(dataDir + "/atlas.png");
  // where the game is kept: the player's own folder (one world for now, the seed's)
  if (savePath.empty() && drive.empty()) { if (char* pp = SDL_GetPrefPath("Premium Studio", "BLOCK I C++")) { savePath = std::string(pp) + "world-" + std::to_string(cfg.seed) + ".sav"; SDL_free(pp); } }
  bool havePos = false; const bool loaded = !fresh && !savePath.empty() && loadGame(cfg, play, havePos);
  if (!modeArg.empty()) play.mode = modeArg == "survival" ? Mode::Survival : Mode::Creative;
  double saveT = 0; int savedV = -1;
  // drive script (tests): wait N | shot FILE | look YAW PITCH | pos X Y Z | key NAME down|up | quit
  std::vector<std::string> dcmd; size_t dpc = 0; int dwait = 0; std::string dshot;
  if (!drive.empty()) { std::ifstream in(drive); std::string l; while (std::getline(in, l)) if (!l.empty() && l[0] != '#') dcmd.push_back(l); }
  std::vector<bool> keys(SDL_NUM_SCANCODES, false);
  bool running = true, spawned = false, locked = drive.empty(); int& hot = play.inv.sel; const int HOTBAR[9] = {1, 2, 3, 4, 5, 8, 9, 6, 13};
  if (!loaded && play.mode == Mode::Creative) for (int i = 0; i < 9; i++) { play.inv.hot[i] = HOTBAR[i]; play.inv.hn[i] = 1; }
  auto openUI = [&](bool on) { SDL_SetRelativeMouseMode(on || !locked ? SDL_FALSE : SDL_TRUE); if (on) { int ww, wh; SDL_GetWindowSize(AW.win, &ww, &wh); SDL_WarpMouseInWindow(AW.win, ww / 2, wh / 2); } };
  auto aimNow = [&]() { Play::Aim A; const double cp = std::cos(P.pitch); const double fx = -std::sin(P.yaw) * cp, fy = std::sin(P.pitch), fz = -std::cos(P.yaw) * cp;
    const double ey = P.smoothY + EYE - P.snk * 0.28; Hit h = ray(P.x, ey, P.z, fx, fy, fz, 6); if (!h.ok) return A;
    A.ok = true; A.x = h.x; A.y = h.y; A.z = h.z; A.nx = h.nx; A.ny = h.ny; A.nz = h.nz; A.p = glm::dvec3((P.x + fx * h.t) / C, (ey + fy * h.t) / C, (P.z + fz * h.t) / C); return A; };
  SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE);
  Uint64 last = SDL_GetPerformanceCounter(); int frame = 0; double lastSpace = -1;
  const glm::vec3 SUN = glm::normalize(glm::vec3(0.45f, 0.85f, 0.3f));
  while (running) {
    frame++;
    SDL_Event e; bool kJumpTap = false;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL2_ProcessEvent(&e);
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_KEYDOWN) { keys[e.key.keysym.scancode] = true;
        if (!e.key.repeat) {
          if (e.key.keysym.sym == SDLK_F11) { const bool full = SDL_GetWindowFlags(AW.win) & SDL_WINDOW_FULLSCREEN_DESKTOP; SDL_SetWindowFullscreen(AW.win, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); }
          if (e.key.keysym.sym == SDLK_ESCAPE) { if (play.station) play.closeStation(); else locked = !locked; SDL_SetRelativeMouseMode(locked && !play.station ? SDL_TRUE : SDL_FALSE); }
          if (e.key.keysym.sym == SDLK_e && (locked || play.station)) { if (play.station) play.closeStation(); else play.openStation('i'); openUI(play.station != 0); }
          if (e.key.keysym.sym == SDLK_q && locked && !play.station) play.throwHeld((SDL_GetModState() & KMOD_CTRL) != 0);
          if (!play.station && e.key.keysym.scancode == SDL_SCANCODE_0) hot = 9;
          if (!play.station && e.key.keysym.scancode == SDL_SCANCODE_MINUS) hot = 10;
          if (e.key.keysym.sym == SDLK_z) play.sizeI = std::max(0, play.sizeI - 1);
          if (e.key.keysym.sym == SDLK_x) play.sizeI = std::min(4, play.sizeI + 1);
          if (e.key.keysym.scancode == SDL_SCANCODE_SPACE) { const double now = SDL_GetTicks() / 1000.0; if (now - lastSpace < 0.3) { P.fly = !P.fly; P.vy = 0; lastSpace = -1; } else lastSpace = now; kJumpTap = true; }
          if (!play.station && e.key.keysym.scancode >= SDL_SCANCODE_1 && e.key.keysym.scancode <= SDL_SCANCODE_9) hot = e.key.keysym.scancode - SDL_SCANCODE_1;
        } }
      else if (e.type == SDL_KEYUP) keys[e.key.keysym.scancode] = false;
      else if (e.type == SDL_MOUSEBUTTONUP && e.button.button == SDL_BUTTON_LEFT) play.releaseBreak();
      else if (e.type == SDL_MOUSEMOTION && locked && !play.station) { P.yaw -= e.motion.xrel * 0.0025; P.pitch = std::max(-1.55, std::min(1.55, P.pitch - e.motion.yrel * 0.0025)); }
      else if (e.type == SDL_MOUSEWHEEL && !play.station) hot = ((hot - e.wheel.y) % 9 + 9) % 9;
      else if (e.type == SDL_MOUSEBUTTONDOWN && locked && !play.station) {
        const Play::Aim A = aimNow();
        if (e.button.button == SDL_BUTTON_LEFT) play.pressBreak(A);
        else if (e.button.button == SDL_BUTTON_RIGHT) { const bool sneak = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
          if (!sneak && play.use(A)) openUI(true); else play.place(A, [&](int x, int y, int z, int s) { return pBoxOverlap(x, y, z, s); }); }
      }
    }
    // the test driver
    if (!dcmd.empty()) {
      if (dwait > 0) dwait--;
      else while (dpc < dcmd.size()) {
        std::string l = dcmd[dpc++]; char op[32] = {0}; std::sscanf(l.c_str(), "%31s", op); std::string arg = l.size() > strlen(op) ? l.substr(strlen(op) + 1) : "";
        if (!std::strcmp(op, "wait")) { dwait = std::atoi(arg.c_str()); break; }
        if (!std::strcmp(op, "until-ready")) { if (!spawned || chunks.pendingJobs() > 0) { dpc--; break; } continue; }
        if (!std::strcmp(op, "shot")) { dshot = arg; break; }
        if (!std::strcmp(op, "look")) { std::sscanf(arg.c_str(), "%lf %lf", &P.yaw, &P.pitch); continue; }
        if (!std::strcmp(op, "pos")) { std::sscanf(arg.c_str(), "%lf %lf %lf", &P.x, &P.y, &P.z); P.smoothY = P.y; P.vx = P.vy = P.vz = 0; continue; }
        if (!std::strcmp(op, "fly")) { P.fly = arg == "on"; continue; }
        if (!std::strcmp(op, "key")) { char k[32], how[8]; std::sscanf(arg.c_str(), "%31s %7s", k, how); SDL_Scancode sc = SDL_GetScancodeFromName(k); keys[sc] = !std::strcmp(how, "down"); continue; }
        if (!std::strcmp(op, "quit")) { running = false; break; }
        if (!std::strcmp(op, "mode")) { play.mode = arg == "survival" ? Mode::Survival : Mode::Creative; continue; }
        if (!std::strcmp(op, "mine")) { if (arg == "down") play.pressBreak(aimNow()); else play.releaseBreak(); continue; }
        if (!std::strcmp(op, "placeit")) { play.place(aimNow(), [&](int x, int y, int z, int s) { return pBoxOverlap(x, y, z, s); }); continue; }
        if (!std::strcmp(op, "size")) { play.sizeI = std::max(0, std::min(4, std::atoi(arg.c_str()))); continue; }
        if (!std::strcmp(op, "inv")) { if (arg == "on") play.openStation('i'); else play.closeStation(); continue; }
        if (!std::strcmp(op, "give")) { int m = 0, n = 1; std::sscanf(arg.c_str(), "%d %d", &m, &n); play.inv.add(play.mode, m, n); continue; }
        if (!std::strcmp(op, "use")) { play.use(aimNow()); continue; }
        if (!std::strcmp(op, "open")) { play.openStation(arg.empty() ? 'i' : arg[0], "0,0,0", 27); continue; }
        if (!std::strcmp(op, "close")) { play.closeStation(); continue; }
        if (!std::strcmp(op, "throw")) { play.throwHeld(arg == "all"); continue; }
        if (!std::strcmp(op, "sel")) { hot = std::atoi(arg.c_str()); continue; }
        if (!std::strcmp(op, "save")) { std::printf("save %d\n", saveGame(cfg, play)); std::fflush(stdout); continue; }
        if (!std::strcmp(op, "mouse")) { float mx, my; std::sscanf(arg.c_str(), "%f %f", &mx, &my); SDL_WarpMouseInWindow(AW.win, (int)mx, (int)my); ImGui::GetIO().AddMousePosEvent(mx, my); continue; }
        if (!std::strcmp(op, "mdown") || !std::strcmp(op, "mup")) { ImGui::GetIO().AddMouseButtonEvent(arg == "right" ? 1 : 0, op[1] == 'd'); dwait = 1; break; }
        if (!std::strcmp(op, "shift")) { ImGui::GetIO().AddKeyEvent(ImGuiMod_Shift, arg == "on"); continue; }
        if (!std::strcmp(op, "ikey")) { const ImGuiKey k = arg == "q" ? ImGuiKey_Q : (ImGuiKey)(ImGuiKey_1 + std::atoi(arg.c_str()) - 1); ImGui::GetIO().AddKeyEvent(k, true); ImGui::GetIO().AddKeyEvent(k, false); dwait = 1; break; }
        if (!std::strcmp(op, "state")) { std::printf("state station=%c cur=%d/%d hot=", play.station ? play.station : '-', play.cur.m, play.cur.n); for (int i = 0; i < HOTN; i++) std::printf("%d:%d ", play.inv.hot[i], play.inv.hn[i]);
          std::printf("bag="); for (auto& [m, n] : play.inv.bag) std::printf("%d:%d ", m, n); std::printf("grid="); for (auto& g : play.grid) std::printf("%d:%d ", g.m, g.n); std::printf("armor=%d edits=%d\n", play.armorWorn, W->editsVersion()); std::fflush(stdout); continue; }
        if (!std::strcmp(op, "aim")) { const Play::Aim A = aimNow(); const Block* b = A.ok ? chunks.blockAt(A.x, A.y, A.z) : nullptr;
          std::printf("aim ok=%d cell=%d,%d,%d n=%d,%d,%d block=%s s=%d sy=%d m=%d k=%d hid=%d prog=%.2f bag=%d hot=%d/%d\n", A.ok, A.x, A.y, A.z, A.nx, A.ny, A.nz, b ? "yes" : "no", b ? b->s : 0, b ? b->sy : 0, b ? b->m : 0, b ? b->k : 0, b ? (int)b->hid : 0, play.mineProgress(), (int)play.inv.bag.size(), play.inv.hot[play.inv.sel], play.inv.hn[play.inv.sel]); std::fflush(stdout); continue; }
      }
    }
    Uint64 now = SDL_GetPerformanceCounter(); double dt = (now - last) / (double)SDL_GetPerformanceFrequency(); last = now;
    if (!drive.empty()) dt = 1.0 / 60; dt = std::min(dt, 0.05);
    chunks.update(glm::vec3((float)P.x, (float)P.y, (float)P.z), viewR);
    if (!spawned) { if (havePos) { if (chunks.ready(glm::vec3((float)P.x, 0, (float)P.z))) { int g = 0; while (pHits(P.x, P.y, P.z) && g++ < 80) P.y += C; P.smoothY = P.y; spawned = true; } }
      else { const double sx = cfg.spx + 0.1, sz = cfg.spz + 1.1; P.x = sx; P.z = sz; if (chunks.ready(glm::vec3((float)sx, 0, (float)sz))) { placeSpawn(cfg); spawned = true; } } }
    else {
      // the original's update(): Minecraft-like walking, sprinting (Ctrl), sneaking (Shift), jumping, flying (double Space), swimming
      double mx = (keys[SDL_SCANCODE_D] ? 1 : 0) - (keys[SDL_SCANCODE_A] ? 1 : 0), mz = (keys[SDL_SCANCODE_W] ? 1 : 0) - (keys[SDL_SCANCODE_S] ? 1 : 0);
      const double l = std::hypot(mx, mz); if (l > 1) { mx /= l; mz /= l; }
      const bool kJump = keys[SDL_SCANCODE_SPACE] || kJumpTap, kDown = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
      const bool sneak = !P.fly && kDown, mv = l > 0.1, spr = (keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_RCTRL]) && mv && !sneak && (P.fly || mz > 0.2);
      P.snk += ((sneak ? 1 : 0) - P.snk) * std::min(1.0, dt * 14);
      const double sy = std::sin(P.yaw), cy = std::cos(P.yaw), sp = (P.fly ? 8 : sneak ? 1.31 : 4.317) * (spr ? (P.fly ? 1.6 : 1.3) : 1);
      const double wx = (-sy * mz + cy * mx) * sp, wz = (-cy * mz - sy * mx) * sp, acc = (P.g || P.fly) ? (mv ? 46 : 34) : 9;
      P.vx += std::max(-acc * dt, std::min(acc * dt, wx - P.vx)); P.vz += std::max(-acc * dt, std::min(acc * dt, wz - P.vz));
      if (P.fly) P.vy = ((kJump ? 1 : 0) - (kDown ? 1 : 0)) * 6.0;
      else if (isWaterW(P.x, P.y + 0.6, P.z)) { P.vy = std::max(P.vy - 8 * dt, -3.0); if (kJump) P.vy = 3.2; }
      else { P.vy -= 32 * dt; if (kJump && P.g && !sneak) { P.vy = 8.4; P.g = false; if (spr) { P.vx -= sy * 1.2; P.vz -= cy * 1.2; } } }
      P.vy = std::max(P.vy, P.fly ? -1e9 : -30.0);
      const bool wasG = P.g; const double ox = P.x, oz = P.z;
      moveP(P.vx * dt, P.vy * dt, P.vz * dt);
      if (sneak && wasG && !pHits(P.x, P.y - 0.15, P.z)) { const double nx = P.x, nz = P.z; P.x = ox; if (pHits(P.x, P.y - 0.15, nz)) { P.z = nz; P.vx = 0; } else { P.x = nx; P.z = oz; if (pHits(nx, P.y - 0.15, oz)) P.vz = 0; else { P.x = ox; P.vx = P.vz = 0; } } }
      P.g = !P.fly && P.vy <= 0 && pHits(P.x, P.y - 0.02, P.z);
      if (P.y > P.smoothY && P.y - P.smoothY < 0.6) P.smoothY += (P.y - P.smoothY) * std::min(1.0, dt * 14); else P.smoothY = P.y;
    }
    // the frame
    int dw, dh; SDL_GL_GetDrawableSize(AW.win, &dw, &dh);
    pge::Frame F; pge::Camera Cm;
    const double cp = std::cos(P.pitch); const glm::vec3 fwd((float)(-std::sin(P.yaw) * cp), (float)std::sin(P.pitch), (float)(-std::cos(P.yaw) * cp));
    const glm::vec3 eye((float)P.x, (float)(P.smoothY + EYE - P.snk * 0.28), (float)P.z);
    Cm.pos = eye; Cm.view = glm::lookAt(eye, eye + fwd, glm::vec3(0, 1, 0)); Cm.proj = glm::perspective(glm::radians(80.f), dh ? (float)dw / dh : 1.f, 0.05f, 3000.f);
    F.eye = eye; F.time = SDL_GetTicks() / 1000.f; F.shadowCenter = eye;
    F.world.atmosphere = true; F.world.sky = glm::vec3(0xc4, 0xe4, 0xf1) / 255.f; F.world.fog = true; F.world.fogColor = F.world.sky; F.world.fogDensity = 0.004f;
    F.world.gi = preset >= 1; F.world.giDynamic = true; F.world.ssgi = preset >= 1 ? 1.f : 0.f; F.world.clouds = 0.3f;
    pge::LightItem sun; sun.type = 0; sun.dir = -SUN; sun.color = glm::vec3(1.0f, 0.96f, 0.88f); sun.intensity = 2.4f; sun.shadows = true; F.lights.push_back(sun);
    if (spawned) { play.meYaw = P.yaw; play.mePitch = P.pitch; play.tick(dt, aimNow(), glm::dvec3(P.x, P.y, P.z)); }
    // kept every 20 seconds when something changed (and when the game closes)
    saveT += dt; if (spawned && saveT > 20 && !savePath.empty()) { saveT = 0; static std::string lastSave; std::string now; play.saveTo(now); now += std::to_string(chunks.editsVersion()) + std::to_string((int)(P.x * 2)) + std::to_string((int)(P.z * 2));
      if (now != lastSave) { saveGame(cfg, play); lastSave = now; } }
    chunks.draw(F, Cm); play.draw(F);
    R.render(F, Cm, dw, dh, nullptr);
    pge::beginFrame();
    { ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetForegroundDrawList(); const float cx = io.DisplaySize.x / 2, cyy = io.DisplaySize.y / 2;
      dl->AddLine({cx - 9, cyy}, {cx + 9, cyy}, IM_COL32(255, 255, 255, 220), 2); dl->AddLine({cx, cyy - 9}, {cx, cyy + 9}, IM_COL32(255, 255, 255, 220), 2);
      const float bw = 44, x0 = cx - bw * 4.5f, y0 = io.DisplaySize.y - 72;
      if (!play.station) ui.hud(play, dl, io.DisplaySize);
      if (!spawned) dl->AddText({cx - 60, cyy + 30}, IM_COL32(255, 255, 255, 255), "... loading the world");
      { // the size of what you place (Z / X), the mode, and the breaking under the crosshair
        static const char* SZ[5] = {"20 cm", "40 cm", "60 cm", "80 cm", "1 m"}; char sb[64]; std::snprintf(sb, sizeof sb, "%s  ·  %s", SZ[play.sizeI], play.mode == Mode::Survival ? "SURVIVAL" : "CREATIVE");
        if (!play.station) dl->AddText({x0, y0 - 22}, IM_COL32(255, 255, 255, 220), sb);
        const float pr = play.mineProgress(); if (pr > 0) { dl->PathArcTo({cx, cyy}, 16, -1.5708f, -1.5708f + pr * 6.2832f, 32); dl->PathStroke(IM_COL32(255, 255, 255, 230), 0, 3); }
        if (play.toastT > 0) { const ImVec2 ts = ImGui::CalcTextSize(play.toast.c_str()); dl->AddRectFilled({cx - ts.x / 2 - 12, y0 - 64}, {cx + ts.x / 2 + 12, y0 - 38}, IM_COL32(0, 0, 0, 160), 6); dl->AddText({cx - ts.x / 2, y0 - 59}, IM_COL32(255, 255, 255, 255), play.toast.c_str()); } }
      if (play.station) { ui.screen(play, ImGui::GetBackgroundDrawList() == dl ? dl : dl, io.DisplaySize); if (ui.closeAsked) { ui.closeAsked = false; play.closeStation(); openUI(false); } }
      if (!locked && drive.empty() && !play.station) {   // the pause menu (Esc)
        ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 120));
        ImGui::SetNextWindowPos({cx, cyy}, ImGuiCond_Always, {0.5f, 0.5f}); ImGui::SetNextWindowSize({300 * AW.dpi, 0});
        ImGui::Begin("BLOCK I C++ (test)", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
        const ImVec2 bw(-1, 34 * AW.dpi);
        if (ImGui::Button("Resume", bw)) { locked = true; SDL_SetRelativeMouseMode(SDL_TRUE); }
        if (ImGui::Button((SDL_GetWindowFlags(AW.win) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? "Windowed (F11)" : "Full Screen (F11)", bw)) { const bool full = SDL_GetWindowFlags(AW.win) & SDL_WINDOW_FULLSCREEN_DESKTOP; SDL_SetWindowFullscreen(AW.win, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); }
        { const char* L[] = {"Graphics: Low", "Graphics: Medium", "Graphics: High"}; ImGui::SetNextItemWidth(-1);
          if (ImGui::BeginCombo("##q", L[preset])) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(L[i], preset == i)) { preset = i; R.applyPreset(i); } ImGui::EndCombo(); } }
        { ImGui::SetNextItemWidth(-1); ImGui::SliderInt("##vd", &viewR, 2, 12, "View distance: %d chunks"); }
        if (ImGui::Button(play.mode == Mode::Survival ? "Mode: Survival" : "Mode: Creative", bw)) { play.mode = play.mode == Mode::Survival ? Mode::Creative : Mode::Survival; play.releaseBreak();
          if (play.mode == Mode::Survival) { for (int i = 0; i < HOTN; i++) { play.inv.hot[i] = 0; play.inv.hn[i] = 0; } play.inv.bag.clear(); } else for (int i = 0; i < 9; i++) { play.inv.hot[i] = HOTBAR[i]; play.inv.hn[i] = 1; } }
        if (ImGui::Button("Quit", bw)) running = false;
        ImGui::End();
      }
    }
    pge::endFrame(AW, dshot); dshot.clear();
  }
  if (spawned) { play.closeStation(); saveGame(cfg, play); }
  // Premium Games: the game is closing (its black screen comes in smoothly before the window goes)
  if (const char* ev = std::getenv("PREMIUM_GAMES_EVENTS"); ev && *ev) {
    if (FILE* o = std::fopen(ev, "ab")) { std::fputs("quit\n", o); std::fclose(o); }
    const Uint32 t0 = SDL_GetTicks(); while (SDL_GetTicks() - t0 < 650) { SDL_PumpEvents(); SDL_Delay(15); } }
  R.shutdown(); pge::closeWindow(AW);
  return 0;
}
