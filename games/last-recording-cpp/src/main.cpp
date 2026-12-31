// التسجيل الأخير · THE LAST RECORDING — a psychological horror game on Premium Engine (C++), seen through a security guard's
// body camera. 3:33 in the night, the closed Mega Mall, five surveillance tapes hidden inside, the south gate, and the shadows.
#include <SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>
#include "app.h"
#include "arabic.h"
#include "gl.h"
#include "renderer.h"
#include "ui_style.h"
#include "mall.h"
#include "sound.h"
#include "tex.h"
#include "weapons.h"
#include "enemies.h"
#include "devmap.h"

#ifndef TLR_VERSION
#define TLR_VERSION "00.02.00"
#endif

namespace tlr {
static std::string g_data;
std::string dataDir() { return g_data; }
}
using namespace tlr;

namespace {
constexpr float PI = 3.14159265f;
// ---------------------------------------------------------------- settings
struct Settings { int quality = 1; float sens = 1, volume = .9f, fov = 92, bright = 0; bool motionBlur = true, invertY = false; };
std::string g_pref;
void loadSettings(Settings& s) { std::ifstream f(g_pref + "settings.txt"); std::string k; while (f >> k) { if (k == "quality") f >> s.quality; else if (k == "sens") f >> s.sens; else if (k == "volume") f >> s.volume; else if (k == "fov") f >> s.fov; else if (k == "mblur") f >> s.motionBlur; else if (k == "invertY") f >> s.invertY; else if (k == "bright") f >> s.bright; }
  s.quality = std::clamp(s.quality, 0, 2); s.sens = std::clamp(s.sens, .2f, 3.f); s.volume = std::clamp(s.volume, 0.f, 1.f); s.fov = std::clamp(s.fov, 70.f, 110.f); s.bright = std::clamp(s.bright, -1.f, 1.5f); }
void saveSettings(const Settings& s) { std::ofstream f(g_pref + "settings.txt"); f << "quality " << s.quality << "\nsens " << s.sens << "\nvolume " << s.volume << "\nfov " << s.fov << "\nmblur " << s.motionBlur << "\ninvertY " << s.invertY << "\nbright " << s.bright << "\n"; }
// the graphics levels, tuned for this game: indoors, at night, lit by a torch — the light that matters is local, the sky is a skylight
void applyQuality(pge::Renderer& R, int q) {
  R.applyPreset(q); auto& Q = R.quality;
  Q.atmoSky = false; Q.clouds = false; Q.rtgi = false;   // no open sky to light; the voxel light would rebuild the whole mall (the stutter)
  if (q == 0) { Q.aa = pge::Renderer::AA_FXAA; Q.msaa = 0; }
  else if (q == 1) { Q.aa = pge::Renderer::AA_TAA; Q.msaa = 0; Q.ssgiRays = 6; Q.shadowDistance = 70; Q.giProbes = 256; Q.giBudgetMs = 1.5f; }
  else { Q.aa = pge::Renderer::AA_TAA; Q.msaa = 0; Q.ssgiRays = 8; Q.shadowDistance = 90; Q.giProbes = 384; Q.giBudgetMs = 2.f; Q.lodScale = 1.4f; Q.aoRadius = .7f; Q.bloomAmount = .06f; } }

ImFont* fontBody() { if (ImFont* f = pge::gameFont("body")) return f; return ImGui::GetIO().Fonts->Fonts[0]; }
ImFont* fontTitle() { if (ImFont* f = pge::gameFont("title")) return f; return fontBody(); }
ImFont* fontMono() { if (ImFont* f = pge::gameFont("mono")) return f; return fontBody(); }
ImU32 rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
// text: Arabic joined and in its order; align 0 left · .5 centre · 1 right
ImVec2 text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const std::string& s, float align = 0, bool shadow = true) {
  const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0, v.c_str()); p.x -= ts.x * align;
  if (shadow) dl->AddText(f, size, {p.x + size * .06f, p.y + size * .06f}, rgba(0, 0, 0, (int)(((col >> 24) & 255) * .8f)), v.c_str());
  dl->AddText(f, size, p, col, v.c_str()); return ts; }
ImVec2 textSize(ImFont* f, float size, const std::string& s) { return f->CalcTextSizeA(size, FLT_MAX, 0, pge::visualText(s).c_str()); }
// several lines, right to left, wrapped to a width
float paragraph(ImDrawList* dl, ImFont* f, float size, ImVec2 p, float width, ImU32 col, const std::string& s, size_t chars = std::string::npos, float lh = 1.55f) {
  std::vector<std::string> lines; std::stringstream ss(s); std::string para; size_t used = 0;
  while (std::getline(ss, para)) { std::string cur; std::stringstream ws(para); std::string w;
    while (ws >> w) { const std::string t = cur.empty() ? w : cur + " " + w; if (f->CalcTextSizeA(size, FLT_MAX, 0, pge::visualText(t).c_str()).x > width && !cur.empty()) { lines.push_back(cur); cur = w; } else cur = t; }
    lines.push_back(cur); }
  float y = p.y;
  for (auto& l : lines) { std::string show = l; if (chars != std::string::npos) {
      size_t n = 0, i = 0; while (i < l.size() && used + n < chars) { unsigned char c = l[i]; i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; n++; } show = l.substr(0, i); used += n; if (show.empty() && i < l.size()) break; }
    text(dl, f, size, {p.x, y}, col, show, 1); y += size * lh; if (chars != std::string::npos && show.size() < l.size()) break; }
  return y; }
size_t letters(const std::string& s) { size_t n = 0; for (size_t i = 0; i < s.size();) { unsigned char c = s[i]; i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; if (c != '\n') n++; } return n; }

enum State { ST_BOOT, ST_MENU, ST_INTRO, ST_PLAY, ST_TAPE, ST_PAUSE, ST_END, ST_DEMOEND, ST_INV, ST_MAP, ST_DEAD, ST_DEV };
// the body camera on the chest: springs for its place and turn, kicked by every heel strike, a landing, a hit; it breathes
struct CamRig {
  glm::vec3 off{0}, offV{0}, ang{0}, angV{0};   // place (right, up, back) and turn (pitch, yaw, roll) off the body
  float phase = 0; int lastStep = 0; int side = 1; float breath = 0; float yawPrev = 0;
};
struct Player {
  glm::vec3 pos{0, 0, 74}, vel{0}; float yaw = 0, pitch = 0, stam = 1, hp = 100, batt = 1; bool flash = true, crouch = false; float crouchK = 0;
  const Surf* on = nullptr; bool ir = false; float turnLeft = 0; int tapes = 0; bool tapeHave[5] = {}; int med = 0, batteries = 0; float healT = 0, hurtT = 0, shake = 0, deadT = 0, exert = 0;
  glm::vec3 lightDir{0, 0, -1}; bool grounded = true; float airVel = 0; CamRig rig;
};
}  // namespace

int main(int argc, char** argv) {
  int winW = 1600, winH = 900; bool windowed = false; std::string drive; int qualityArg = -1;
  for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--windowed") windowed = true; else if (a == "--size") { const std::string v = next(); std::sscanf(v.c_str(), "%dx%d", &winW, &winH); windowed = true; } else if (a == "--drive") drive = next();
    else if (a == "--quality") qualityArg = std::atoi(next().c_str()); }
  { char* bp = SDL_GetBasePath(); const std::string base = bp ? bp : "./"; if (bp) SDL_free(bp);
    for (std::string d : {base + "data", base + "../data", base + "../../games/last-recording-cpp/data", std::string("games/last-recording-cpp/data"), std::string("data")}) if (std::filesystem::exists(d + "/fonts/VT323.ttf")) { g_data = d; break; } }
  std::string assets; { char* bp = SDL_GetBasePath(); const std::string base = bp ? bp : "./"; if (bp) SDL_free(bp);
    for (std::string d : {base + "assets", base + "../assets", base + "../../native/assets", std::string("native/assets"), std::string("assets")}) if (std::filesystem::exists(d + "/Characters/Mannequin.glb")) { assets = d; break; } }
  if (char* pp = SDL_GetPrefPath("Premium Studio", "THE LAST RECORDING")) { g_pref = pp; SDL_free(pp); }
  bool demo = (std::getenv("PREMIUM_EDITION") && std::string(std::getenv("PREMIUM_EDITION")) == "demo"); for (int i = 1; i < argc; i++) if (std::string(argv[i]) == "--demo") demo = true;
  Settings set; loadSettings(set); if (qualityArg >= 0) set.quality = std::clamp(qualityArg, 0, 2);
  pge::AppWindow AW; if (!pge::openWindow(AW, "التسجيل الأخير · THE LAST RECORDING", winW, winH, false, false, !windowed && drive.empty())) return 1;
  pge::requestGameFont("body", {g_data + "/fonts/IBMPlexSansArabic-600.ttf"});
  pge::requestGameFont("title", {g_data + "/fonts/Lalezar-latin.ttf", g_data + "/fonts/Lalezar-ar.ttf"});
  pge::requestGameFont("mono", {g_data + "/fonts/VT323.ttf", g_data + "/fonts/IBMPlexSansArabic-500.ttf"});
  pge::Renderer R; R.init(); applyQuality(R, set.quality);
  texInit(set.quality == 0 ? 256 : set.quality == 1 ? 512 : 1024);
  Mall mall; mall.build(set.quality); bool devLevel = false;
  Sound snd; snd.init(); snd.volume(set.volume);
  auto gunOfKind = [](int k) { return k == 1 ? 1 : k == 2 ? 2 : k == 9 ? 3 : k == 10 ? 4 : 0; };   // the case's picture → the gun
  pge::ModelRef dbgGlb; float dbgGlbYaw = 0, dbgGlbScale = 1;
  Weapons W; W.init(); W.loadModels(assets); Enemies EN; EN.init(assets + "/Characters/Mannequin.glb"); EN.spawn(mall);
  static DevMap devmap; const std::string devFile = g_pref + "devmap.txt"; if (!devmap.load(devFile)) devmap.sample();

  State state = drive.empty() ? ST_BOOT : ST_MENU; float stT = 0, t = 0; Player P; bool locked = false, running = true;
  int menuSel = 0, setOpen = 0, pauseSel = 0, invSel = 0, mapFloor = 0; int tapeShown = -1; float clockSec = 3 * 3600 + 33 * 60;
  std::string toast; float toastT = 0; float scareT = 25 + 20 * (std::rand() % 100) / 100.f; bool ended = false; float red = 0, redT = 0, hurtFlash = 0;
  struct Splat { float x, y, r, a; int n; }; std::vector<Splat> splats; float nearShadow = 99; std::vector<char> seen(mall.regions.size(), 0), pickSeen(mall.pickups.size(), 0); std::vector<std::vector<char>> cover(mall.regions.size()); /* seen: 0 not been in · 1 been in (red on the map) · 2 all of it walked, nothing left in it (blue) */ std::string inspect; float inspectT = 0;
  int tapeGoal = demo ? 2 : 5;
  auto lockMouse = [&](bool on) { locked = on && drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); };
  auto say = [&](const std::string& s, float sec = 2.5f) { toast = s; toastT = sec; };
  auto resetWorld = [&]() { for (auto& p : mall.pickups) p.taken = false; for (auto& d : mall.doors) { d.target = 0; d.open = 0; } mall.setExitOpen(false); EN.spawn(mall); W.reset(); seen.assign(mall.regions.size(), 0); cover.assign(mall.regions.size(), {}); pickSeen.assign(mall.pickups.size(), 0); red = redT = 0; snd.siren(false); };
  auto newGame = [&](bool intro) { splats.clear(); P = Player(); P.pos = mall.spawn; P.yaw = mall.spawnYaw; resetWorld(); clockSec = 3 * 3600 + 33 * 60; ended = false; state = intro ? ST_INTRO : ST_PLAY; stT = 0; snd.menu(false);
    tapeGoal = devLevel ? std::max(1, mall.tapeCount) : demo ? 2 : 5; };
  // the save: written when a tape is put away (the old games' typewriter), read by «كمّل التسجيل»
  const std::string saveFile = g_pref + (demo ? "save-demo.txt" : "save.txt");
  auto saveGame = [&]() { if (devLevel) return; std::ofstream o(saveFile); o << "TLRSAVE 1\n" << P.pos.x << " " << P.pos.y << " " << P.pos.z << " " << P.yaw << " " << P.hp << " " << P.batt << " " << P.med << " " << P.batteries << " " << P.tapes << " " << clockSec << "\n";
    for (int i = 0; i < 5; i++) o << (int)P.tapeHave[i] << " "; o << "\n" << (int)W.have[2] << " " << W.mag[1] << " " << W.reserve[1] << " " << W.mag[2] << " " << W.reserve[2] << " " << (int)mall.exitOpen << "\n";
    for (auto& p : mall.pickups) o << (int)p.taken; o << "\n"; o << "M "; for (char v : seen) o << (int)v; o << "\n"; o << "G " << (int)W.have[3] << " " << W.mag[3] << " " << W.reserve[3] << " " << (int)W.have[4] << " " << W.mag[4] << " " << W.reserve[4] << " " << W.cur << "\n"; };
  auto hasSave = [&]() { std::ifstream f(saveFile); std::string h; return (bool)(f >> h) && h == "TLRSAVE"; };
  auto loadGame = [&]() -> bool { std::ifstream f(saveFile); std::string h; int ver; if (!(f >> h >> ver) || h != "TLRSAVE") return false;
    Player Q; f >> Q.pos.x >> Q.pos.y >> Q.pos.z >> Q.yaw >> Q.hp >> Q.batt >> Q.med >> Q.batteries >> Q.tapes >> clockSec; for (int i = 0; i < 5; i++) { int v; f >> v; Q.tapeHave[i] = v; }
    int h2, ex; f >> h2 >> W.mag[1] >> W.reserve[1] >> W.mag[2] >> W.reserve[2] >> ex; std::string taken; f >> taken; if (!f) return false;
    P = Q; W.have[2] = h2; for (size_t i = 0; i < mall.pickups.size() && i < taken.size(); i++) mall.pickups[i].taken = taken[i] == '1'; mall.setExitOpen(ex);
    std::string mk, mv; if (f >> mk >> mv && mk == "M" && mv.size() == mall.regions.size()) { seen.assign(mv.size(), 0); cover.assign(mv.size(), {}); for (size_t i = 0; i < mv.size(); i++) seen[i] = (char)std::clamp(mv[i] - '0', 0, 2); }
    { std::string gk; int h3, m3, r3, h4, m4, r4, c; if (f >> gk >> h3 >> m3 >> r3 >> h4 >> m4 >> r4 >> c && gk == "G") { W.have[3] = h3; W.mag[3] = m3; W.reserve[3] = r3; W.have[4] = h4; W.mag[4] = m4; W.reserve[4] = r4; if (W.owns(c)) W.cur = c; } }
    return true; };
  auto backToMall = [&]() { if (devLevel) { devLevel = false; mall.build(set.quality); EN.spawn(mall); seen.assign(mall.regions.size(), 0); cover.assign(mall.regions.size(), {}); } };
  // the drive file (tests): one command a line, run in order (wait N: frames)
  std::vector<std::string> dcmd; size_t dpc = 0; int dwait = 0; std::string dshot;
  if (!drive.empty()) { std::ifstream f(drive); std::string l; while (std::getline(f, l)) if (!l.empty()) dcmd.push_back(l); }
  bool keys[SDL_NUM_SCANCODES] = {}; float mdx = 0, mdy = 0; bool click = false, ePress = false, escPress = false, fPress = false, upPress = false, downPress = false, leftPress = false, rightPress = false, enterPress = false;
  int wheelDir = 0; bool lmb = false, rmb = false, lmbPress = false, rPress = false, hPress = false, tabPress = false, mPress = false, nPress = false, vPress = false; int numPress = 0;
  Uint64 last = SDL_GetPerformanceCounter(); float fps = 60; glm::vec3 eye_dbg(0), fwd_dbg(0); bool dAim = false, dFire = false;

  while (running) {
    const Uint64 now = SDL_GetPerformanceCounter(); float dt = (float)((now - last) / (double)SDL_GetPerformanceFrequency()); last = now; dt = std::min(dt, .1f);
    if (!drive.empty()) dt = 1.f / 30; fps += (1 / std::max(dt, 1e-4f) - fps) * .05f; t += dt; stT += dt;
    mdx = mdy = 0; wheelDir = 0; click = ePress = escPress = fPress = upPress = downPress = leftPress = rightPress = enterPress = lmbPress = rPress = hPress = tabPress = mPress = nPress = vPress = false; numPress = 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) { ImGui_ImplSDL2_ProcessEvent(&e);
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_MOUSEMOTION && locked) { mdx += e.motion.xrel; mdy += e.motion.yrel; }
      else if (e.type == SDL_MOUSEBUTTONDOWN) { click = true; if (e.button.button == SDL_BUTTON_LEFT) { lmb = true; lmbPress = true; } if (e.button.button == SDL_BUTTON_RIGHT) rmb = true; if (state == ST_PLAY && !locked) { lockMouse(true); lmbPress = false; } }
      else if (e.type == SDL_MOUSEWHEEL && e.wheel.y != 0) wheelDir = e.wheel.y > 0 ? -1 : 1;   // the wheel: the next gun
      else if (e.type == SDL_MOUSEBUTTONUP) { if (e.button.button == SDL_BUTTON_LEFT) lmb = false; if (e.button.button == SDL_BUTTON_RIGHT) rmb = false; }
      else if (e.type == SDL_KEYDOWN && !e.key.repeat) { const SDL_Scancode sc = e.key.keysym.scancode; keys[sc] = true;
        if (sc == SDL_SCANCODE_ESCAPE) escPress = true; if (sc == SDL_SCANCODE_E || sc == SDL_SCANCODE_SPACE) ePress = true; if (sc == SDL_SCANCODE_F) fPress = true;
        if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) upPress = true; if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) downPress = true; if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_A) leftPress = true; if (sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_D) rightPress = true;
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) enterPress = true; if (sc == SDL_SCANCODE_R) rPress = true; if (sc == SDL_SCANCODE_H) hPress = true; if (sc == SDL_SCANCODE_TAB || sc == SDL_SCANCODE_I) tabPress = true; if (sc == SDL_SCANCODE_M) mPress = true; if (sc == SDL_SCANCODE_N) nPress = true; if (sc == SDL_SCANCODE_V) vPress = true;
        if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_5) numPress = sc - SDL_SCANCODE_1 + 1; if (sc == SDL_SCANCODE_PAGEUP) numPress = 10; if (sc == SDL_SCANCODE_PAGEDOWN) numPress = 11; }
      else if (e.type == SDL_KEYUP) keys[e.key.keysym.scancode] = false; }
    // the drive file
    if (!dcmd.empty()) { if (dwait > 0) dwait--; else while (dpc < dcmd.size()) { std::istringstream ls(dcmd[dpc++]); std::string op; ls >> op; std::string arg; std::getline(ls, arg); if (!arg.empty() && arg[0] == ' ') arg.erase(0, 1);
        if (op == "wait") { dwait = std::atoi(arg.c_str()); break; } if (op == "shot") { dshot = arg; EN.alive(); { float th = -1; glm::vec3 nh(0); mall.rayHit(eye_dbg, fwd_dbg, 200, th, &nh); std::fprintf(stderr, "hit t %.2f n %.1f %.1f %.1f at %.2f %.2f %.2f\n", th, nh.x, nh.y, nh.z, eye_dbg.x + fwd_dbg.x * th, eye_dbg.y + fwd_dbg.y * th, eye_dbg.z + fwd_dbg.z * th); } std::fprintf(stderr, "shot eye %.2f %.2f %.2f fwd %.2f %.2f %.2f hp %.0f mag %d/%d st %d\n", eye_dbg.x, eye_dbg.y, eye_dbg.z, fwd_dbg.x, fwd_dbg.y, fwd_dbg.z, P.hp, W.mag[W.cur], W.reserve[W.cur], (int)state); break; } if (op == "quit") { running = false; break; }
        if (op == "play") { backToMall(); newGame(false); lockMouse(false); continue; } if (op == "intro") { newGame(true); continue; } if (op == "menu") { state = ST_MENU; continue; }
        if (op == "pos") { std::sscanf(arg.c_str(), "%f %f %f", &P.pos.x, &P.pos.y, &P.pos.z); P.vel = glm::vec3(0); continue; }
        if (op == "look") { std::sscanf(arg.c_str(), "%f %f", &P.yaw, &P.pitch); continue; }
        if (op == "key") { char k[32], how[8]; std::sscanf(arg.c_str(), "%31s %7s", k, how); keys[SDL_GetScancodeFromName(k)] = !std::strcmp(how, "down"); continue; }
        if (op == "press") { if (arg == "e") ePress = true; if (arg == "esc") escPress = true; if (arg == "f") fPress = true; if (arg == "enter") enterPress = true; if (arg == "r") rPress = true; if (arg == "h") hPress = true; if (arg == "tab") tabPress = true; if (arg == "m") mPress = true; if (arg == "n") nPress = true; if (arg == "v") vPress = true; if (arg == "down") downPress = true; if (arg == "right") rightPress = true; if (arg.size() == 1 && arg[0] >= '1' && arg[0] <= '5') numPress = arg[0] - '0'; continue; }
        if (op == "aim") { dAim = arg == "on"; continue; } if (op == "fire") { dFire = true; continue; }
        if (op == "tape") { const int i = std::atoi(arg.c_str()); for (auto& p : mall.pickups) if (p.type == 0 && p.idx == i) { P.pos = p.pos + glm::vec3(0, 0, 1.2f); P.yaw = 0; P.pitch = -.5f; } continue; }
        if (op == "showglb") { std::istringstream as(arg); std::string path; as >> path >> dbgGlbYaw >> dbgGlbScale; dbgGlb = pge::model(path); continue; }   // testing: a model held up in front of the camera
        if (op == "give") { if (arg == "shotgun") { W.have[2] = true; W.mag[2] = 6; W.reserve[2] = 12; } if (arg == "deagle") { W.have[3] = true; W.mag[3] = 7; } if (arg == "revolver") { W.have[4] = true; W.mag[4] = 5; } if (arg == "med") P.med += 2; if (arg == "batt") P.batteries += 2; continue; }
        if (op == "enemy") { glm::vec3 p; std::sscanf(arg.c_str(), "%f %f %f", &p.x, &p.y, &p.z); mall.enemySpots.clear(); mall.enemySpots.push_back(p); EN.spawn(mall); continue; }
        if (op == "aimat") { float nd; const int ni = EN.nearest(P.pos, nd); if (ni >= 0) { const glm::vec3 h = EN.posOf(ni) + glm::vec3(0, (float)std::atof(arg.c_str()), 0) - (P.pos + glm::vec3(0, 1.45f, 0)); P.yaw = std::atan2(-h.x, -h.z); P.pitch = std::atan2(h.y, glm::length(glm::vec2(h.x, h.z))); } continue; }
        if (op == "mouse") { int mx = 0, my = 0; char how[8] = "move"; std::sscanf(arg.c_str(), "%d %d %7s", &mx, &my, how); SDL_WarpMouseInWindow(AW.win, mx, my);
          if (std::strcmp(how, "move")) { SDL_Event ev{}; ev.type = !std::strcmp(how, "down") ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; ev.button.button = SDL_BUTTON_LEFT; ev.button.x = mx; ev.button.y = my; ev.button.state = ev.type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED; ev.button.windowID = SDL_GetWindowID(AW.win); SDL_PushEvent(&ev); } continue; }
        if (op == "wheel") { SDL_Event ev{}; ev.type = SDL_MOUSEWHEEL; ev.wheel.y = std::atoi(arg.c_str()); ev.wheel.preciseY = (float)ev.wheel.y; ev.wheel.windowID = SDL_GetWindowID(AW.win); SDL_PushEvent(&ev); continue; }
        if (op == "exitopen") { mall.setExitOpen(true); continue; }
        if (op == "noenemies") { mall.enemySpots.clear(); EN.spawn(mall); continue; }
        if (op == "red") { redT = (float)std::atof(arg.c_str()); continue; } if (op == "seeall") { seen.assign(mall.regions.size(), 1); continue; } if (op == "exploreall") { seen.assign(mall.regions.size(), 2); continue; }
        if (op == "explorehalf") { for (size_t i = 0; i < seen.size(); i++) seen[i] = (char)(i % 3); continue; }
        if (op == "dev") { state = ST_DEV; continue; } if (op == "devplay") { devmap.sample(); devLevel = true; devBuild(mall, devmap); newGame(false); continue; }
        if (op == "flash") { P.flash = arg == "on"; continue; } if (op == "hp") { P.hp = (float)std::atof(arg.c_str()); continue; } if (op == "batt") { P.batt = (float)std::atof(arg.c_str()); continue; }
        if (op == "time") { t = (float)std::atof(arg.c_str()); continue; } }
      if (dpc >= dcmd.size() && dwait == 0 && dshot.empty()) running = false; }
    if (!drive.empty()) { rmb = dAim; if (dFire) { lmbPress = true; dFire = false; } }

    // ---------------------------------------------------------------- the game
    int dw, dh; SDL_GL_GetDrawableSize(AW.win, &dw, &dh); const float aspect = dh ? (float)dw / dh : 1.f;
    glm::vec3 eye, fwd; float hurt = 0; bool busy = false;
    const glm::vec3 fw(-std::sin(P.yaw), 0, -std::cos(P.yaw)), rt(std::cos(P.yaw), 0, -std::sin(P.yaw));
    if (state == ST_PLAY) {
      clockSec += dt;
      if (escPress) { state = ST_PAUSE; pauseSel = 0; setOpen = 0; lockMouse(false); }
      if (tabPress) { state = ST_INV; stT = 0; lockMouse(false); snd.play("pick", .3f); }
      if (mPress) { state = ST_MAP; stT = 0; mapFloor = mall.floorAt(P.pos.y); lockMouse(false); snd.play("pick", .3f); }
      // looking
      if (vPress && P.turnLeft == 0) P.turnLeft = PI;   // the quick turn (like the old Resident Evil games): V
      if (P.turnLeft > 0) { const float st = std::min(P.turnLeft, dt * PI / .32f); P.yaw += st; P.turnLeft -= st; if (P.turnLeft < 1e-4f) P.turnLeft = 0; }
      const float sens = .0022f * set.sens * (1 - W.aimK * .35f); P.yaw -= mdx * sens; P.pitch = glm::clamp(P.pitch - mdy * sens * (set.invertY ? -1 : 1), -1.3f, 1.25f);
      // moving: walk, run (stamina), crouch, slower while aiming or bandaging; the escalators carry you
      glm::vec3 wish(0);
      if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) wish += fw; if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) wish -= fw; if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) wish += rt; if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) wish -= rt;
      const bool moving = glm::length(wish) > .1f; if (moving) wish = glm::normalize(wish);
      P.crouch = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C]; P.crouchK += ((P.crouch ? 1.f : 0.f) - P.crouchK) * std::min(1.f, dt * 7);
      const bool run = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) && moving && P.stam > .05f && !P.crouch && glm::dot(wish, fw) > .3f && W.aimK < .3f && P.healT <= 0;
      P.stam = glm::clamp(P.stam + (run ? -.13f : (moving ? .07f : .12f)) * dt, 0.f, 1.f); P.exert += ((run ? 1.f : moving ? .25f : 0.f) - P.exert) * std::min(1.f, dt * (run ? .5f : .25f));
      float speed = P.crouch ? 1.05f : run ? 4.6f : 1.8f; if (glm::dot(wish, fw) < -.3f) speed *= .75f; speed *= glm::mix(1.f, .55f, W.aimK); if (P.healT > 0) speed *= .45f; if (P.hp < 30) speed *= .85f;
      const glm::vec3 target = wish * speed; const float acc = moving ? (run ? 5.f : 8.f) : 10.f;
      P.vel.x += (target.x - P.vel.x) * std::min(1.f, dt * acc); P.vel.z += (target.z - P.vel.z) * std::min(1.f, dt * acc);
      glm::vec3 np = P.pos + glm::vec3(P.vel.x, 0, P.vel.z) * dt;
      if (P.on && P.on->ramp) { if (P.on->axis == 0) { np.x += P.on->carry * dt; np.z = glm::clamp(np.z, P.on->z0 + .3f, P.on->z1 - .3f); } else { np.z += P.on->carry * dt; np.x = glm::clamp(np.x, P.on->x0 + .3f, P.on->x1 - .3f); } }
      mall.collide(np, .33f, P.crouch ? 1.2f : 1.75f, P.on && P.on->ramp);
      float gh; const Surf* g = mall.ground(np.x, P.pos.y, np.z, gh, .45f); const bool wasG = P.grounded;
      if (g && P.pos.y - gh < .5f && P.vel.y <= 0) { np.y = gh; if (!wasG) P.airVel = P.vel.y; P.vel.y = 0; P.on = g; P.grounded = true; }
      else { P.vel.y -= 22 * dt; np.y = P.pos.y + P.vel.y * dt; if (g && np.y <= gh) { np.y = gh; P.airVel = P.vel.y; P.vel.y = 0; P.on = g; P.grounded = true; } else { P.on = nullptr; P.grounded = false; } }
      if (P.grounded && !wasG && P.airVel < -2.5f) { P.rig.offV.y += P.airVel * .06f; P.rig.angV.x -= P.airVel * .05f; snd.step(4, false); if (P.airVel < -11) hurt += (-P.airVel - 11) * 6; }
      if (np.y < -5) { np = mall.spawn; P.vel = glm::vec3(0); }
      P.pos = np;
      // the flashlight: F; its battery runs down (and stutters when low); a spare goes in by itself when it dies
      if (fPress) { P.flash = !P.flash; snd.click(); }
      if (nPress) { P.ir = !P.ir; snd.click(); say(P.ir ? "الرؤية الليلية (IR) تشتغل" : "الرؤية الليلية طافية", 1.5f); }   // the body camera's infrared: sees in the dark, in grey, eats the battery
      if (P.ir) { P.batt = std::max(0.f, P.batt - dt / 300.f); if (P.batt <= 0) { P.ir = false; } }
      if (P.flash) P.batt = std::max(0.f, P.batt - dt / 480.f);
      if (P.batt <= 0 && P.flash) { if (P.batteries > 0) { P.batteries--; P.batt = 1; say("بدّلت البطارية"); snd.play("magin", .4f); } else { P.flash = false; say("البطارية خلصت"); } }
      // healing: H uses a med kit (bandaging takes a moment)
      if (hPress && P.healT <= 0) { if (P.med <= 0) say("ما عندك إسعافات"); else if (P.hp >= 100) say("صحتك كاملة"); else { P.med--; P.healT = 2.4f; snd.play("bandage", .7f); } }
      if (P.healT > 0) { busy = true; const float before = P.healT; P.healT = std::max(0.f, P.healT - dt); P.hp = std::min(100.f, P.hp + (before - P.healT) / 2.4f * 55); }
      // what's in front of you: a thing to take, a door, the lift
      const glm::vec3 eyeNow = P.pos + glm::vec3(0, 1.45f, 0); const glm::vec3 lookNow = glm::vec3(-std::sin(P.yaw) * std::cos(P.pitch), std::sin(P.pitch), -std::cos(P.yaw) * std::cos(P.pitch));
      int best = -1; float bd = 2.3f;
      for (int i = 0; i < (int)mall.pickups.size(); i++) { const Pickup& p = mall.pickups[i]; if (p.taken) continue; const glm::vec3 d = p.pos + glm::vec3(0, .05f, 0) - eyeNow; const float dist = glm::length(d);
        if (dist < bd && glm::dot(d / dist, lookNow) > .8f) { bd = dist; best = i; } }
      if (ePress && best >= 0) { Pickup& p = mall.pickups[best]; p.taken = true; snd.pickup(p.type);
        if (p.type == 0) { P.tapes++; P.tapeHave[std::clamp(p.idx, 0, 4)] = true; tapeShown = std::clamp(p.idx, 0, 4); state = ST_TAPE; stT = 0; snd.tapeStart(); lockMouse(false); }
        else if (p.type == 1) { P.batteries++; say("بطارية ← الحقيبة"); }
        else if (p.type == 2) { const int k = p.idx % 3; if (k == 1) { W.reserve[3] += 7; say("ذخيرة .50 AE +7"); } else if (k == 2) { W.reserve[4] += 10; say("ذخيرة .38 +10"); } else { W.reserve[1] += 15; say("ذخيرة 9mm +15"); } }   // the boxes: 9 mm, .50 and .38 by turns
        else if (p.type == 3) { P.med++; say("إسعافات ← الحقيبة  ·  [H] للعلاج"); }
        else if (p.type == 4) { W.reserve[2] += 6; say("خرطوش +6"); }
        else if (p.type == 5) { W.have[2] = true; W.mag[2] = 6; W.reserve[2] += 6; say("أخذت الشوزن  ·  [2]", 3.5f); } }
      else if (ePress) { std::string m; if (mall.useDoor(eyeNow, lookNow, &m)) { if (!m.empty()) say(m); else snd.play("door", .7f); } else if (mall.useLift(P.pos)) { say("المصعد يتحرك"); snd.play("door", .4f, nullptr, .7f); } }
      // the south gate: out, when it's open
      { const glm::vec4& z = mall.exitZone; if (mall.exitOpen && mall.floorAt(P.pos.y + .2f) == mall.exitFloor && P.pos.x > z.x && P.pos.x < z.y && P.pos.z > z.z && P.pos.z < z.w && !ended) { ended = true; if (!devLevel) std::remove(saveFile.c_str()); /* a map of your own leaves the story's save alone */ state = ST_END; stT = 0; lockMouse(false); snd.sting(); snd.siren(false); } }
      // now and then the mall reminds you it's awake: every light stutters, a hit of static
      scareT -= dt; if (scareT <= 0) { scareT = 35 + (std::rand() % 100) * .4f; const int kind = std::rand() % 4;   // the mall reminds you it's awake: never the same way twice in a row
        static int lastKind = -1; const int k = kind == lastKind ? (kind + 1) % 4 : kind; lastKind = k;
        const float a = (std::rand() % 628) / 100.f; const glm::vec3 farPt = P.pos + glm::vec3(std::cos(a) * 16, 1, std::sin(a) * 16), behind = P.pos - fw * 4.f + glm::vec3(0, .1f, 0);
        if (k == 0) { mall.flickerAll = 1.4f; snd.sting(); P.shake = .6f; }                                        // every light stutters
        else if (k == 1) { snd.play("knock", .9f, &farPt, .9f); }                                                    // something knocks, farPt off
        else if (k == 2) { snd.play("estep0", .5f, &behind, .9f); snd.play("estep1", .4f, &behind, .85f); }      // a step, right behind you
        else { snd.play("door", .7f, &farPt, .6f); mall.flickerAll = .5f; } }                                         // a door swings somewhere
      // the map, as in the old games: a place you step into turns red; once you have walked all of it and left nothing in it, blue
      { const int f = mall.floorAt(P.pos.y + .2f); if (seen.size() != mall.regions.size()) { seen.assign(mall.regions.size(), 0); cover.assign(mall.regions.size(), {}); }
        for (size_t i = 0; i < mall.regions.size(); i++) { const Region& r = mall.regions[i]; if (r.f != f) continue;
          const bool in = P.pos.x >= r.x0 - .1f && P.pos.x <= r.x1 + .1f && P.pos.z >= r.z0 - .1f && P.pos.z <= r.z1 + .1f;
          if (in && !seen[i]) seen[i] = 1;
          if (seen[i] != 1) continue;
          const float C2 = 2; const int nx = std::max(1, (int)std::ceil((r.x1 - r.x0) / C2)), nz = std::max(1, (int)std::ceil((r.z1 - r.z0) / C2)); auto& cv = cover[i]; if ((int)cv.size() != nx * nz) cv.assign(nx * nz, 0);
          if (in) { const float rad = r.kind == 0 || r.kind == 2 ? 6.f : 4.5f;   // what you pass close to counts as walked
            for (int a = 0; a < nx; a++) for (int b = 0; b < nz; b++) { char& c = cv[a * nz + b]; if (c) continue; const float cx = std::min(r.x0 + (a + .5f) * C2, r.x1), cz = std::min(r.z0 + (b + .5f) * C2, r.z1);
              if ((cx - P.pos.x) * (cx - P.pos.x) + (cz - P.pos.z) * (cz - P.pos.z) < rad * rad) c = 1; } }
          int n = 0; for (char c : cv) n += c; if (n < (int)cv.size() * 9 / 10) continue;
          bool left = false; for (auto& pk : mall.pickups) if (!pk.taken && mall.floorAt(pk.pos.y + .2f) == r.f && pk.pos.x >= r.x0 && pk.pos.x <= r.x1 && pk.pos.z >= r.z0 && pk.pos.z <= r.z1) { left = true; break; }
          if (!left) seen[i] = 2; } }
      // things you have seen (the map marks them, like the old games)
      if (pickSeen.size() != mall.pickups.size()) pickSeen.assign(mall.pickups.size(), 0);
      for (size_t i = 0; i < mall.pickups.size(); i++) if (!pickSeen[i] && !mall.pickups[i].taken && std::fabs(mall.pickups[i].pos.y - P.pos.y) < 2 && glm::distance(mall.pickups[i].pos, P.pos) < 6) pickSeen[i] = 1;
      // the siren's world
      if (redT > 0) { redT -= dt; if (redT <= 0) { snd.siren(false); say("الصفّارة وقفت"); } }
      hurtFlash = std::max(0.f, hurtFlash - dt);
    }
    else if (state == ST_TAPE) { if ((ePress || enterPress || click) && stT > .6f) { const size_t n = letters(TAPES[tapeShown].body);
        if (stT * 38 < n) stT = n / 38.f + .01f; else { snd.tapeStop(); state = ST_PLAY; lockMouse(true);
          if (demo && !devLevel && P.tapes >= tapeGoal) { state = ST_DEMOEND; stT = 0; lockMouse(false); snd.sting(); }
          else if (P.tapes >= tapeGoal) { mall.setExitOpen(true); say(devLevel ? "المخرج انفتح" : "البوابة الجنوبية انفتحت", 4); redT = 0; snd.siren(false); }
          else { mall.flickerAll = 1.2f; snd.sting(); redT = 50; snd.siren(true); say("الصفّارة! المول يتغيّر…", 3.5f); }
          if (state == ST_PLAY) saveGame(); } } }
    else if (state == ST_PAUSE) { if (escPress && !setOpen) { state = ST_PLAY; lockMouse(true); } }
    else if (state == ST_INV) { if (tabPress || escPress) { state = ST_PLAY; lockMouse(true); inspect.clear(); } }
    else if (state == ST_MAP) { if (mPress || escPress || tabPress) { state = ST_PLAY; lockMouse(true); } if (upPress || numPress == 10) mapFloor = std::min(mall.floors - 1, mapFloor + 1); if (downPress || numPress == 11) mapFloor = std::max(0, mapFloor - 1); if (numPress >= 1 && numPress <= mall.floors) mapFloor = numPress - 1; }
    else if (state == ST_INTRO) { if ((ePress || enterPress || click || escPress) && stT > .5f) { const size_t n = letters(INTRO); if (stT * 30 < n && !escPress) stT = n / 30.f + .01f; else { state = ST_PLAY; stT = 0; lockMouse(true); } } }
    else if (state == ST_DEMOEND || state == ST_END) { if ((ePress || enterPress || click) && stT > 3) { if (devLevel) state = ST_DEV; else { state = ST_MENU; backToMall(); } stT = 0; } }
    else if (state == ST_DEAD) { P.deadT += dt; }
    else if (state == ST_BOOT) { if (stT > 6.5f || ((click || enterPress || escPress) && stT > .8f)) { state = ST_MENU; stT = 0; } }
    snd.menu(state == ST_MENU || state == ST_BOOT || state == ST_DEV);
    red += ((redT > 0 && state != ST_MENU ? 1.f : 0.f) - red) * std::min(1.f, dt * .6f);

    // ---------------------------------------------------------------- the camera: a body camera on the chest
    const bool inGame = state == ST_PLAY || state == ST_TAPE || state == ST_PAUSE || state == ST_INV || state == ST_MAP || state == ST_DEAD;
    if (!inGame) {   // the menu: a slow drift along the ground floor's atrium
      const float k = std::fmod(t * .012f, 1.f), z = 60 - k * 120; eye = glm::vec3(std::sin(t * .05f) * 2.5f, 1.55f + std::sin(t * .3f) * .03f, devLevel ? 0 : z);
      fwd = glm::normalize(glm::vec3(std::sin(t * .07f) * .35f, -.05f + std::sin(t * .11f) * .04f, -1)); }
    else {
      CamRig& C = P.rig; const bool live = state == ST_PLAY; const float hs = live ? glm::length(glm::vec2(P.vel.x, P.vel.z)) : 0;
      // the steps: one heel strike per stride; each one drops the chest and rolls the camera to that foot's side
      const float stride = hs > 3.2f ? 1.15f : P.crouch ? .6f : .78f;
      if (P.grounded && hs > .25f) C.phase += hs * dt / stride; const int step = (int)std::floor(C.phase);
      if (step != C.lastStep) { C.lastStep = step; C.side = -C.side; const float k = std::min(1.f, hs / 4.6f);
        C.offV.y -= .22f + k * .5f; C.angV.z += C.side * (.05f + k * .1f); C.angV.x += .03f + k * .09f; C.angV.y += C.side * (.01f + k * .03f);
        snd.step(hs, (std::fabs(P.pos.x) > WX - .1f && !devLevel) || (devLevel && mall.regionAt(mall.floorAt(P.pos.y + .2f), P.pos.x, P.pos.z) && mall.regionAt(mall.floorAt(P.pos.y + .2f), P.pos.x, P.pos.z)->kind != 2)); }
      const float sway = std::sin(C.phase * PI) * std::min(1.f, hs / 2.f);   // the body's weight going from foot to foot
      const float kk = std::min(1.f, hs / 4.6f); glm::vec3 offT(sway * (.012f + kk * .01f), (std::cos(C.phase * 2 * PI) - 1) * .5f * (.008f + kk * .018f) * std::min(1.f, hs / 1.2f), 0), angT(0, 0, 0);   // the chest rises and falls once a step, lowest as the heel lands
      // leaning into a strafe, the turn's inertia, breathing (faster and deeper when out of breath), the hands' tiny tremor
      const float strafe = glm::dot(glm::vec3(P.vel.x, 0, P.vel.z), rt); angT.z += -strafe * .011f;
      const float yawRate = std::remainder(P.yaw - C.yawPrev, 2 * PI) / std::max(dt, 1e-4f); C.yawPrev = P.yaw; angT.z += glm::clamp(yawRate * .006f, -.04f, .04f);
      C.breath += dt * (1.6f + P.exert * 3.2f); angT.x += std::sin(C.breath) * (.0035f + P.exert * .012f + (1 - P.stam) * .008f); offT.y += std::sin(C.breath) * (.003f + P.exert * .006f);
      angT.x += (std::sin(t * 1.7f) + std::sin(t * 2.9f) * .5f) * .0011f; angT.y += (std::sin(t * 1.3f) + std::sin(t * 3.7f) * .4f) * .0011f;
      if (P.healT > 0) { angT.x -= .35f; offT.y -= .05f; }   // looking down at the bandage
      // springs: the place a little bouncy, the turn a little heavier
      C.offV += ((offT - C.off) * 170.f - C.offV * 17.f) * dt; C.off += C.offV * dt; C.angV += ((angT - C.ang) * 130.f - C.angV * 15.f) * dt; C.ang += C.angV * dt;
      P.shake = std::max(0.f, P.shake - dt * .9f); const float sh = P.shake * P.shake;
      const float sx = (std::sin(t * 61) + std::sin(t * 37)) * .015f * sh, sy = (std::sin(t * 53) + std::sin(t * 29)) * .015f * sh;
      const float h = 1.45f - P.crouchK * .55f; const glm::vec3 r(std::cos(P.yaw), 0, -std::sin(P.yaw));
      eye = P.pos + glm::vec3(0, h, 0) + r * C.off.x + glm::vec3(0, C.off.y, 0) - fw * C.off.z;
      const float yaw = P.yaw + C.ang.y + sx, pitch = P.pitch + C.ang.x + sy; const float cp = std::cos(pitch);
      fwd = glm::normalize(glm::vec3(-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp)); }
    float escD = 99; if (!devLevel) { for (float z : {-8.f, -56.f}) { const float dz = std::max(0.f, std::fabs(eye.z - z) - 4); const float dx = std::max(0.f, std::fabs(eye.x) - VX); escD = std::min(escD, std::hypot(dx, dz)); } }
    eye_dbg = eye; fwd_dbg = fwd;
    const float roll = inGame ? P.rig.ang.z : 0;
    glm::mat4 view = glm::lookAt(eye, eye + fwd, glm::vec3(0, 1, 0)); view = glm::rotate(glm::mat4(1), roll, glm::vec3(0, 0, 1)) * view; const glm::mat4 camWorld = glm::inverse(view);
    // the gun, the shadows (they move only while you play)
    if (state == ST_PLAY) {
      WeaponInput wi; wi.fire = lmbPress && locked || (lmbPress && !drive.empty()); wi.aim = rmb; wi.reload = rPress; wi.sprint = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) && glm::length(glm::vec2(P.vel.x, P.vel.z)) > 3; wi.busy = busy; wi.speed = glm::length(glm::vec2(P.vel.x, P.vel.z)); wi.look = {mdx, mdy}; wi.select = numPress >= 1 && numPress <= 4 ? numPress : wheelDir ? W.next(wheelDir) : 0;
      W.tick(dt, wi, camWorld, mall, EN, snd); P.pitch = glm::clamp(P.pitch + W.recoilCam.x * .65f, -1.3f, 1.25f); P.yaw += W.recoilCam.y; P.rig.angV.x += W.recoilCam.x * 9; P.rig.angV.z += W.recoilCam.y * 20;
      EN.tick(dt, P.pos, eye, fwd, P.tapes, red, W.noise, mall, snd, W, hurt);
      if (hurt > 0) { P.hp -= hurt; P.hurtT = .6f; hurtFlash = .7f; P.shake = std::min(1.2f, P.shake + .7f); P.rig.angV += glm::vec3(.6f, (std::rand() % 2 ? 1 : -1) * .5f, .6f); snd.play("hurt", .8f, nullptr, 1.25f); for (int i = 0; i < 2 + (int)(hurt / 10); i++) { const float side = std::rand() % 2 ? 1.f : -1.f; splats.push_back({.5f + side * (.32f + std::rand() % 100 * .0016f), .15f + std::rand() % 100 * .007f, .03f + std::rand() % 100 * .0006f, .85f, std::rand() % 5 + 3}); } if (splats.size() > 24) splats.erase(splats.begin(), splats.begin() + (splats.size() - 24));
        if (P.hp <= 0) { P.hp = 0; state = ST_DEAD; stT = 0; P.deadT = 0; lockMouse(false); snd.sting(); snd.siren(false); } }
      float nd; const int ni = EN.nearest(P.pos, nd); (void)ni; nearShadow = nd; snd.heart(nd < 14 ? (1 - nd / 14) : (P.hp < 30 ? .4f : 0)); snd.breath(std::max(0.f, (1 - P.stam) * 1.3f - .3f));
    } else { snd.heart(0); snd.breath(0); }
    snd.tick(dt, eye, fwd, escD, inGame);
    mall.tick(t, dt, eye, red);

    // ---------------------------------------------------------------- the frame
    pge::Frame F; F.time = t; F.eye = eye;
    pge::WorldSettings& WS = F.world;
    WS.sky = glm::vec3(.005f, .005f, .006f); WS.skyLight = glm::mix(glm::vec3(.042f, .042f, .044f), glm::vec3(.08f, .01f, .01f), red); WS.groundLight = glm::vec3(.012f, .011f, .01f); WS.ambient = .055f; WS.exposure = 1;
    F.fog = true; WS.fog = true; WS.fogColor = glm::mix(glm::vec3(.006f, .006f, .008f), glm::vec3(.05f, .004f, .003f), red); WS.fogDensity = .024f + red * .02f; WS.fov = set.fov;
    WS.ssr = set.quality > 0; WS.ssrIntensity = 1; WS.ssrMaxRoughness = .45f; WS.ssgi = set.quality == 2 ? .6f : set.quality == 1 ? .3f : 0; WS.volFog = set.quality > 0 ? .03f + red * .03f : 0; WS.volFogHeight = 40; WS.volFogScatter = .55f; WS.volFogDistance = 60;
    WS.shadowSoftness = 1.4f;
    if (std::getenv("TLR_NOVOL")) WS.volFog = 0; if (std::getenv("TLR_NOSSR")) WS.ssr = false; if (std::getenv("TLR_NOSSGI")) WS.ssgi = 0;
    // the picture: a real body camera (a little wide, its lens bent at the edges, a fine grain) but clean enough to see by
    auto& pp = WS.post; pp.vignette = .45f; pp.grain = .16f; pp.chromatic = .14f; pp.lensDistortion = .22f; pp.sharpen = .3f; pp.autoExposure = 1; pp.exposureComp = .4f + set.bright; pp.exposureMin = -2.f; pp.exposureMax = 1.2f; pp.adaptSpeed = 1.3f;
    pp.motionBlur = set.motionBlur ? .2f : 0; pp.tonemapper = 1; pp.saturation = .9f; pp.contrast = 1.08f; pp.temperature = 0.f; pp.bloom = .32f;
    if (mall.flickerAll > 0 && state == ST_PLAY) { pp.vhs = .5f * mall.flickerAll; pp.chromatic = .14f + mall.flickerAll * .5f; }
    if (state == ST_PLAY && nearShadow < 7) { const float k = 1 - nearShadow / 7; pp.vhs = std::max(pp.vhs, k * .35f); pp.chromatic += k * .3f; pp.grain += k * .12f; }   // a shadow near: the tape goes bad
    if (inGame) { const float lowHp = std::clamp((40 - P.hp) / 40, 0.f, 1.f); pp.saturation = glm::mix(pp.saturation, .4f, lowHp); pp.vignette += lowHp * .25f + hurtFlash * .3f; pp.chromatic += hurtFlash * .6f; }
    if (inGame && P.ir) { pp.saturation = 0; pp.exposureComp += .7f; pp.exposureMax = 2; pp.grain += .3f; pp.contrast = 1.18f; pp.vignette += .15f; pp.bloom += .2f; }
    if (red > 0) { pp.saturation = glm::mix(pp.saturation, 1.15f, red); pp.temperature += red * .25f; pp.grain += red * .1f; }
    if (std::getenv("TLR_NOCONTACT")) R.quality.contactShadows = false; if (std::getenv("TLR_NOSSAO")) R.quality.ssao = false; if (std::getenv("TLR_NOSOFT")) R.quality.softShadows = false; if (std::getenv("TLR_NOFOG")) F.fog = false; if (std::getenv("TLR_NOAA")) R.quality.aa = pge::Renderer::AA_OFF; if (std::getenv("TLR_UNLIT")) F.viewMode = pge::VM_Unlit;
    if (std::getenv("TLR_NOBLOOM")) pp.bloom = 0; if (std::getenv("TLR_NOAE")) pp.autoExposure = 0; if (std::getenv("TLR_NOPOST")) WS.post = pge::PostProcess();
    // the moon through the skylight (soft, its shadows on the atrium floor)
    { pge::LightItem moon; moon.type = 0; moon.dir = glm::normalize(glm::vec3(-.35f, -1, .25f)); moon.color = glm::mix(glm::vec3(.86f, .86f, .88f), glm::vec3(1, .2f, .15f), red); moon.intensity = .11f; moon.shadows = !devLevel; if (!std::getenv("TLR_NOMOON") && !devLevel) F.lights.push_back(moon); }
    // the flashlight: mounted on the body camera's side, follows where you look a touch late
    const bool flashOn = P.flash && inGame && state != ST_DEAD;
    if (flashOn) { P.lightDir += (fwd - P.lightDir) * std::min(1.f, dt * 16); P.lightDir = glm::normalize(P.lightDir);
      float k = 1; if (P.batt < .15f) k = (std::sin(t * 37) * std::sin(t * 11.3f) > .3f) ? .25f : .9f; if (mall.flickerAll > 0 && std::fmod(t * 19, 1.f) < .3f) k *= .1f; if (nearShadow < 9 && state == ST_PLAY) { const float n = std::sin(t * 23.f) * std::sin(t * 7.3f + 1.f); if (n > .55f - (9 - nearShadow) * .06f) k *= .15f; }   // the torch stutters when one of them is near
      const glm::vec3 r(std::cos(P.yaw), 0, -std::sin(P.yaw));
      // the light starts just past the hands (the gun in them stays a dark shape, like real body camera footage), never inside a wall
      float ahead = .5f; { float tw; if (mall.rayHit(eye, fwd, .6f, tw)) ahead = std::max(0.f, tw - .08f); }
      pge::LightItem fl; fl.type = 2; fl.pos = eye + fwd * ahead + r * .03f - glm::vec3(0, .04f, 0); fl.dir = P.lightDir; fl.color = glm::vec3(1, .95f, .87f); fl.intensity = 10 * k * (.55f + .45f * P.batt); fl.range = 32;
      fl.cosOuter = std::cos(glm::radians(18.f)); fl.radius = .04f; if (const char* v = std::getenv("TLR_FLTYPE")) fl.type = std::atoi(v); if (const char* v = std::getenv("TLR_FLRANGE")) fl.range = (float)std::atof(v); if (const char* v = std::getenv("TLR_FLINT")) fl.intensity = (float)std::atof(v); if (const char* v = std::getenv("TLR_FLUP")) fl.pos.y += (float)std::atof(v); fl.shadows = !std::getenv("TLR_NOFLSH"); if (!std::getenv("TLR_NOBEAM")) F.lights.push_back(fl);
      pge::LightItem sp = fl; sp.intensity = 2.4f * k * (.55f + .45f * P.batt); sp.cosOuter = std::cos(glm::radians(50.f)); sp.range = 16; sp.shadows = false; if (!std::getenv("TLR_NOSPILL")) F.lights.push_back(sp); }
    // dust hanging in the air, seen only where the torch's beam passes through it (one instanced draw)
    static std::vector<glm::vec3> motes; static std::shared_ptr<std::vector<glm::mat4>> moteM = std::make_shared<std::vector<glm::mat4>>();
    if (motes.empty()) { std::srand(7); for (int i = 0; i < 1400; i++) motes.push_back(glm::vec3(std::rand() % 1000 / 1000.f * 7 - 3.5f, std::rand() % 1000 / 1000.f * 7 - 3.5f, std::rand() % 1000 / 1000.f * 7 - 3.5f)); }
    if (flashOn && set.quality > 0) { moteM->clear(); const float cb = std::cos(glm::radians(17.f));
      for (size_t i = 0; i < motes.size(); i++) { glm::vec3& m = motes[i]; m += glm::vec3(std::sin(t * .21f + i) * .04f, std::sin(t * .13f + i * 1.7f) * .025f - .006f, std::cos(t * .17f + i * .7f) * .04f) * dt;
        glm::vec3 w = m - eye - P.lightDir * 3.f; for (int a = 0; a < 3; a++) { if (w[a] > 3.5f) m[a] -= 7; if (w[a] < -3.5f) m[a] += 7; } w = m - eye; const float d = glm::length(w);
        if (d < .9f || d > 6.5f || glm::dot(w / d, P.lightDir) < cb) continue; const float sz = .008f + (i % 5) * .0025f;
        moteM->push_back(glm::scale(glm::translate(glm::mat4(1), m), glm::vec3(sz))); }
      if (!moteM->empty()) { pge::DrawItem dm; dm.mesh = &pge::primitive("Sphere"); dm.inst = moteM.get(); dm.instMin = eye - glm::vec3(7); dm.instMax = eye + glm::vec3(7); dm.color = glm::vec3(0); dm.emissive = glm::vec3(.3f, .29f, .27f) * (.5f + .5f * P.batt);
        dm.unlit = true; dm.additive = true; dm.castShadow = false; F.bones.push_back(moteM); F.draws.push_back(dm); } }
    if (inGame && P.ir && state != ST_DEAD) { pge::LightItem irl; irl.type = 2; irl.pos = eye; irl.dir = fwd; irl.cosOuter = std::cos(glm::radians(70.f)); irl.color = glm::vec3(1); irl.intensity = .9f; irl.range = 16; F.lights.push_back(irl); }   // the infrared lamp: wide, even
    W.lights(F);
    // a faint fill just round the body (the torch's light coming back off the room): the gun and the hands read as shapes, the room doesn't change
    if (inGame && state != ST_DEAD) { pge::LightItem fill; fill.type = 1; fill.pos = eye + glm::vec3(0, .12f, 0) - fwd * .05f; fill.color = glm::vec3(1, .96f, .9f); fill.intensity = flashOn ? 1.1f : .2f; fill.range = 1.f; F.lights.push_back(fill); }
    if (!std::getenv("TLR_NOLAMPS")) mall.lights(F, eye, 8 - (int)F.lights.size() + 1);
    if (dbgGlb && dbgGlb->ok()) { pge::ModelPose mp; pge::poseModel(*dbgGlb, nullptr, mp); F.keep.push_back(dbgGlb);
      const glm::mat4 W0 = glm::translate(glm::mat4(1), eye + fwd * .55f) * glm::rotate(glm::mat4(1), dbgGlbYaw, {0, 1, 0}) * glm::scale(glm::mat4(1), glm::vec3(dbgGlbScale));
      for (const pge::ModelPrim& pr : dbgGlb->prims) { if (pr.node < 0) continue; pge::DrawItem d; d.mesh = &pr.gpu; d.model = W0 * mp.world[pr.node]; d.linear = true;
        if (pr.material >= 0) { const pge::ModelMaterial& mm = dbgGlb->mats[pr.material]; auto tid = [](const pge::Texture* t) { return t && t->ok ? t->id : 0u; };
          d.color = glm::vec3(mm.base); d.metal = mm.metal; d.rough = mm.rough; d.tex[0] = tid(mm.baseTex); d.tex[1] = d.tex[2] = tid(mm.mrTex); d.tex[3] = tid(mm.normalTex); d.tex[4] = tid(mm.occTex); }
        F.draws.push_back(d); }
      pge::LightItem l; l.type = 1; l.pos = eye + fwd * .2f + glm::vec3(0, .3f, 0); l.color = glm::vec3(1); l.intensity = 2; l.range = 3; F.lights.push_back(l); }
    mall.itemsOutside = true; mall.draw(F, eye, fwd); if (inGame) { EN.draw(F); W.draw(F, state != ST_DEAD && state != ST_TAPE); }
    for (const Pickup& p : mall.pickups) { if (p.taken || glm::distance(p.pos, eye) > 40) continue;   // the things lying about: their real models
      static const int KIND[6] = {7, 6, 3, 5, 4, 2}; const int k = p.type >= 0 && p.type < 6 ? KIND[p.type] : 0; if (!k) continue; const float ry = p.type == 5 ? .2f : p.idx * 1.3f + p.pos.x;
      glm::mat4 O(1); float up = W.itemHalf(k).y;
      if (k == 7) { O = glm::rotate(glm::mat4(1), -1.5707963f, {1, 0, 0}); up = W.itemHalf(k).z; }          // the tape lies flat
      else if (k == 2) { O = glm::rotate(glm::mat4(1), 1.5707963f, {0, 0, 1}); up = W.itemHalf(k).x; }      // the shotgun on its side
      W.drawItem(F, k, glm::translate(glm::mat4(1), p.pos + glm::vec3(0, up + .003f, 0)) * glm::rotate(glm::mat4(1), ry, {0, 1, 0}) * O); }
    pge::Camera cam; cam.pos = eye; cam.view = view;
    if (const char* sc = std::getenv("TLR_SIDECAM")) { float ox = 0, oy = 0, oz = 0; std::sscanf(sc, "%f %f %f", &ox, &oy, &oz);   // a look at the arms and the gun from outside (testing)
      const glm::vec3 at = glm::vec3(camWorld * glm::vec4(.03f, -.17f, -.3f, 1)), from = glm::vec3(camWorld * glm::vec4(ox, oy, oz, 1)); cam.pos = from; cam.view = glm::lookAt(from, at, glm::vec3(0, 1, 0)); } const float fovNow = set.fov * .78f * glm::mix(1.f, .84f, W.aimK); static const float zNear = std::getenv("TLR_NEAR") ? (float)std::atof(std::getenv("TLR_NEAR")) : .03f; cam.proj = glm::perspective(glm::radians(fovNow), aspect, zNear, 400.f);
    static State lastState = ST_BOOT; cam.cut = lastState != state && (state == ST_PLAY && (lastState == ST_MENU || lastState == ST_INTRO || lastState == ST_DEV)); lastState = state;
    const bool black = (state == ST_BOOT && stT < 4.2f) || state == ST_INTRO || ((state == ST_END || state == ST_DEMOEND) && stT > 1.5f) || state == ST_DEV || (state == ST_DEAD && stT > 2.5f);
    if (black) { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, dw, dh); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
    else R.render(F, cam, dw, dh);

    // ---------------------------------------------------------------- the screen
    pge::beginFrame();
    { ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetForegroundDrawList(); const ImVec2 S = io.DisplaySize; const float K = std::max(.6f, S.y / 900.f); const ImVec2 M = ImGui::GetMousePos();
      auto hover = [&](ImVec2 a, ImVec2 b) { return M.x >= a.x && M.x < b.x && M.y >= a.y && M.y < b.y && !locked; };
      auto button = [&](ImVec2 a, ImVec2 b, const std::string& label, bool sel) { const bool hv = hover(a, b);
        if (hv || sel) { dl->AddRectFilled(a, b, rgba(255, 255, 255, hv ? 28 : 16)); dl->AddRectFilled({b.x - 3 * K, a.y}, b, rgba(220, 30, 40)); }
        text(dl, fontBody(), 24 * K, {b.x - 18 * K, (a.y + b.y) / 2 - 15 * K}, (hv || sel) ? rgba(255, 255, 255) : rgba(200, 200, 200), label, 1); return hv && click; };
      auto chips = [&](ImVec2 a, float w, const std::vector<std::string>& o, int cur) { int out = cur; const float bw = (w - (o.size() - 1) * 8 * K) / o.size();
        for (size_t i = 0; i < o.size(); i++) { const ImVec2 p(a.x + w - (i + 1) * bw - i * 8 * K, a.y), q(p.x + bw, a.y + 40 * K); const bool hv = hover(p, q);
          dl->AddRectFilled(p, q, (int)i == cur ? rgba(220, 30, 40, 200) : rgba(255, 255, 255, hv ? 30 : 14)); text(dl, fontBody(), 20 * K, {(p.x + q.x) / 2, p.y + 8 * K}, rgba(240, 240, 240), o[i], .5f, false);
          if (hv && click) out = (int)i; } return out; };
      auto slider = [&](ImVec2 a, float w, float& v, float lo, float hi) { const ImVec2 b(a.x + w, a.y + 8 * K); dl->AddRectFilled(a, b, rgba(255, 255, 255, 30)); const float k = (v - lo) / (hi - lo);
        dl->AddRectFilled(a, {a.x + w * k, b.y}, rgba(220, 30, 40)); dl->AddCircleFilled({a.x + w * k, a.y + 4 * K}, 9 * K, rgba(240, 240, 240));
        if (ImGui::IsMouseDown(0) && M.y > a.y - 14 * K && M.y < b.y + 14 * K && M.x >= a.x - 10 && M.x <= b.x + 10) { v = lo + glm::clamp((M.x - a.x) / w, 0.f, 1.f) * (hi - lo); return true; } return false; };
      auto settingsPanel = [&]() {
        const float w = 620 * K, x0 = S.x / 2 - w / 2, x1 = x0 + w; float y = S.y * .14f; dl->AddRectFilled({x0 - 30 * K, y - 70 * K}, {x1 + 30 * K, y + 660 * K}, rgba(0, 0, 0, 200));
        text(dl, fontTitle(), 44 * K, {S.x / 2, y - 62 * K}, rgba(240, 240, 240), "الإعدادات", .5f);
        auto row = [&](const std::string& n) { text(dl, fontBody(), 21 * K, {x1, y}, rgba(220, 220, 220), n, 1); y += 34 * K; };
        row("الرسومات"); { const int q = chips({x0, y}, w, {"منخفضة", "متوسطة", "عالية"}, set.quality); if (q != set.quality) { set.quality = q; applyQuality(R, q); saveSettings(set); } y += 56 * K; }
        row("حساسية الماوس"); if (slider({x0, y + 10 * K}, w, set.sens, .2f, 3.f)) saveSettings(set); y += 44 * K;
        row("زاوية الكاميرا"); if (slider({x0, y + 10 * K}, w, set.fov, 70, 110)) saveSettings(set); y += 44 * K;
        row("الصوت"); if (slider({x0, y + 10 * K}, w, set.volume, 0, 1)) { snd.volume(set.volume); saveSettings(set); } y += 44 * K;
        row("السطوع"); if (slider({x0, y + 10 * K}, w, set.bright, -1, 1.5f)) saveSettings(set); y += 44 * K;
        row("عكس الماوس (فوق / تحت)"); { const int q = chips({x0, y}, w, {"لا", "نعم"}, set.invertY ? 1 : 0); if ((q == 1) != set.invertY) { set.invertY = q == 1; saveSettings(set); } y += 56 * K; }
        row("ضبابية الحركة"); { const int q = chips({x0, y}, w, {"تشتغل", "طافية"}, set.motionBlur ? 0 : 1); if ((q == 0) != set.motionBlur) { set.motionBlur = q == 0; saveSettings(set); } y += 56 * K; }
        if (button({x0, y}, {x1, y + 48 * K}, "رجوع", false) || escPress) { setOpen = 0; snd.uiMove(); } };
      // the body camera's overlay: REC, the unit, the clock, the battery, the tapes, the gun's rounds
      auto overlay = [&](bool rec) {
        const float m = 34 * K; ImFont* mono = fontMono(); const float fs = 30 * K;
        if (rec) { if (std::fmod(t, 1.2f) < .7f) dl->AddCircleFilled({m + 10 * K, m + 16 * K}, 9 * K, rgba(235, 25, 30)); text(dl, mono, fs, {m + 26 * K, m}, rgba(240, 240, 240), "REC"); }
        const int sec = (int)clockSec; char b[96]; std::snprintf(b, sizeof b, "1999-11-03  %02d:%02d:%02d", (sec / 3600) % 24, (sec / 60) % 60, sec % 60);
        text(dl, mono, fs, {S.x - m, m}, rgba(240, 240, 240), b, 1); text(dl, mono, 22 * K, {S.x - m, m + 30 * K}, rgba(220, 220, 220), "SECURICAM BODY-2  X81044  MEGA MALL SEC.07", 1);
        { const Region* rg = mall.regionAt(mall.floorAt(P.pos.y + .2f), P.pos.x, P.pos.z); static const char* FN[5] = {"G", "L1", "L2", "L3", "L4"};
          std::string where = std::string(FN[std::clamp(mall.floorAt(P.pos.y + .2f), 0, 4)]) + "  ·  " + (rg ? rg->name : std::string("—")); text(dl, fontBody(), 18 * K, {S.x - m, m + 56 * K}, rgba(200, 200, 200, 200), where, 1); }
        const ImVec2 bp(m, S.y - m - 26 * K); dl->AddRect(bp, {bp.x + 56 * K, bp.y + 24 * K}, rgba(230, 230, 230), 2, 0, 2 * K); dl->AddRectFilled({bp.x + 56 * K, bp.y + 7 * K}, {bp.x + 61 * K, bp.y + 17 * K}, rgba(230, 230, 230));
        for (int i = 0; i < 4; i++) if (P.batt > i * .25f + .02f) dl->AddRectFilled({bp.x + 4 * K + i * 13 * K, bp.y + 4 * K}, {bp.x + 15 * K + i * 13 * K, bp.y + 20 * K}, P.batt < .25f ? rgba(235, 60, 40) : rgba(230, 230, 230));
        text(dl, mono, 24 * K, {bp.x + 72 * K, bp.y - 2 * K}, rgba(230, 230, 230), std::string(P.flash ? "LIGHT ON" : "LIGHT OFF") + (P.ir ? "   IR" : ""));
        std::snprintf(b, sizeof b, devLevel ? "TAPES %d/%d  DEV" : demo ? "TAPES %d/%d  DEMO" : "TAPES %d/%d", P.tapes, tapeGoal); text(dl, mono, fs, {S.x - m, S.y - m - 30 * K}, rgba(240, 240, 240), b, 1);
        const char* hs = P.hp > 66 ? "FINE" : P.hp > 33 ? "CAUTION" : "DANGER"; text(dl, mono, 24 * K, {S.x - m, S.y - m - 60 * K}, P.hp > 66 ? rgba(120, 230, 140) : P.hp > 33 ? rgba(240, 200, 60) : rgba(240, 60, 50), hs, 1);
        if (W.have[W.cur]) { std::snprintf(b, sizeof b, "%s  %02d | %02d", Weapons::ammoLabel(W.cur), W.mag[W.cur], W.reserve[W.cur]); text(dl, mono, 28 * K, {S.x - m, S.y - m - 92 * K}, W.mag[W.cur] == 0 ? rgba(240, 70, 60) : rgba(235, 235, 235), b, 1);
          if (W.reloading()) text(dl, mono, 22 * K, {S.x - m, S.y - m - 116 * K}, rgba(240, 200, 80), "RELOADING", 1); }
        if (P.med || P.batteries) { std::snprintf(b, sizeof b, "MED x%d   BATT x%d", P.med, P.batteries); text(dl, mono, 22 * K, {m, S.y - m - 58 * K}, rgba(200, 200, 200), b); }
        if (red > .05f) { const int a = (int)(160 * red * (.6f + .4f * std::sin(t * 6))); text(dl, mono, 26 * K, {S.x / 2, m}, rgba(255, 50, 40, a), "!! ALARM !!", .5f); }
        if (P.stam < .98f) { const float w = 120 * K; dl->AddRectFilled({S.x / 2 - w / 2, S.y - m - 6 * K}, {S.x / 2 + w / 2, S.y - m}, rgba(255, 255, 255, 40)); dl->AddRectFilled({S.x / 2 - w / 2, S.y - m - 6 * K}, {S.x / 2 - w / 2 + w * P.stam, S.y - m}, rgba(240, 240, 240, 160)); }
        if (P.healT > 0) { const float w = 220 * K, k = 1 - P.healT / 2.4f; dl->AddRectFilled({S.x / 2 - w / 2, S.y * .7f}, {S.x / 2 + w / 2, S.y * .7f + 8 * K}, rgba(255, 255, 255, 40)); dl->AddRectFilled({S.x / 2 - w / 2, S.y * .7f}, {S.x / 2 - w / 2 + w * k, S.y * .7f + 8 * K}, rgba(120, 230, 140, 200)); text(dl, fontBody(), 20 * K, {S.x / 2, S.y * .7f - 32 * K}, rgba(230, 230, 230), "تعالج نفسك…", .5f); }
        // blood on the camera's lens: drops at the edges that dry and fade (it heals off with the health)
        for (auto& sp : splats) { sp.a = std::max(0.f, sp.a - dt * (P.hp > 60 ? .08f : .02f)); if (sp.a <= 0) continue; const ImVec2 c(sp.x * S.x, sp.y * S.y); const float r = sp.r * S.y;
          dl->AddCircleFilled(c, r, rgba(70, 0, 0, (int)(170 * sp.a)), 20); for (int k = 0; k < sp.n; k++) { const float an = k * 2.399f + sp.x * 9, rr = r * (.8f + (k % 3) * .35f); dl->AddCircleFilled({c.x + std::cos(an) * rr, c.y + std::sin(an) * rr}, r * (.18f + (k % 2) * .14f), rgba(80, 0, 0, (int)(150 * sp.a)), 10); }
          dl->AddCircleFilled({c.x - r * .3f, c.y - r * .3f}, r * .18f, rgba(160, 60, 60, (int)(50 * sp.a)), 10); }
        if (!splats.empty() && splats.front().a <= 0) splats.erase(std::remove_if(splats.begin(), splats.end(), [](const Splat& q) { return q.a <= 0; }), splats.end());
        if (hurtFlash > 0) { const int a = (int)(120 * hurtFlash); dl->AddRectFilledMultiColor({0, 0}, {S.x, S.y * .25f}, rgba(160, 0, 0, a), rgba(160, 0, 0, a), rgba(160, 0, 0, 0), rgba(160, 0, 0, 0)); dl->AddRectFilledMultiColor({0, S.y * .75f}, {S.x, S.y}, rgba(160, 0, 0, 0), rgba(160, 0, 0, 0), rgba(160, 0, 0, a), rgba(160, 0, 0, a)); } };
      if (state == ST_BOOT) {
        const float a = glm::clamp(std::min(stT / .8f, (4.2f - stT) / .8f), 0.f, 1.f);
        if (stT < 4.2f) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0)); text(dl, fontTitle(), 64 * K, {S.x / 2, S.y * .4f}, rgba(255, 255, 255, (int)(255 * a)), "PREMIUM GAMES", .5f, false);
          text(dl, fontMono(), 30 * K, {S.x / 2, S.y * .4f + 80 * K}, rgba(200, 200, 200, (int)(200 * a)), "PREMIUM ENGINE 1  ·  FALCON", .5f, false); }
        else { const float b2 = glm::clamp((stT - 4.2f) / 1.2f, 0.f, 1.f); dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, (int)(255 * (1 - b2)))); } }
      if (state == ST_MENU) {
        if (!setOpen) {
          const float x1 = S.x - 90 * K; text(dl, fontTitle(), 110 * K, {x1, S.y * .16f}, rgba(240, 240, 240), "التسجيل الأخير", 1);
          text(dl, fontMono(), 40 * K, {x1, S.y * .16f + 130 * K}, rgba(220, 40, 45), "THE LAST RECORDING", 1);
          static int saveKnown = -1; if (saveKnown < 0 || stT < .05f) saveKnown = hasSave() ? 1 : 0;
          std::vector<std::pair<int, const char*>> items; if (saveKnown) items.push_back({4, "كمّل التسجيل"}); items.push_back({0, "ابدأ التسجيل"}); items.push_back({1, "الإعدادات"}); items.push_back({2, "وضع المبرمج"}); items.push_back({3, "الخروج"});
          const int n = (int)items.size(); menuSel = std::min(menuSel, n - 1); if (upPress) { menuSel = (menuSel + n - 1) % n; snd.uiMove(); } if (downPress) { menuSel = (menuSel + 1) % n; snd.uiMove(); }
          for (int i = 0; i < n; i++) { const float y = S.y * .46f + i * 62 * K; const bool hit = button({x1 - 380 * K, y}, {x1, y + 52 * K}, items[i].second, menuSel == i);
            if (hit || (enterPress && menuSel == i)) { snd.uiMove(); const int a = items[i].first;
              if (a == 4) { backToMall(); newGame(false); if (loadGame()) { state = ST_PLAY; lockMouse(true); say("كمّلت من آخر شريط", 2.5f); } else { saveKnown = 0; state = ST_MENU; } }
              else if (a == 0) { backToMall(); newGame(true); } else if (a == 1) setOpen = 1; else if (a == 2) { state = ST_DEV; stT = 0; } else running = false; } }
          text(dl, fontMono(), 22 * K, {34 * K, S.y - 52 * K}, rgba(170, 170, 170), std::string("v") + TLR_VERSION + (demo ? "  ·  DEMO" : "") + "  ·  PREMIUM ENGINE", 0); }
        else settingsPanel(); }
      if (state == ST_DEV) { const int r = devEditor(devmap, devFile, dt);
        if (r == 1) { if (devmap.empty()) devmap.sample(); devLevel = true; devBuild(mall, devmap); newGame(false); lockMouse(true); say("خريطتك — " + std::to_string(mall.tapeCount) + " أشرطة", 3); }
        else if (r == 2) { state = ST_MENU; stT = 0; } }
      if (state == ST_INTRO) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0));
        const size_t n = (size_t)(stT * 30); paragraph(dl, fontBody(), 26 * K, {S.x / 2 + 420 * K, S.y * .2f}, 840 * K, rgba(225, 225, 225), INTRO, n);
        if (n >= letters(INTRO)) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .86f}, rgba(220, 40, 45, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  ابدأ", .5f); }
      if (state == ST_PLAY || state == ST_PAUSE) { overlay(true);
        if (state == ST_PLAY) {   // what you can do in front of you
          const glm::vec3 eyeNow = P.pos + glm::vec3(0, 1.45f, 0); const glm::vec3 lookNow = glm::vec3(-std::sin(P.yaw) * std::cos(P.pitch), std::sin(P.pitch), -std::cos(P.yaw) * std::cos(P.pitch));
          int best = -1; float bd = 2.3f; for (int i = 0; i < (int)mall.pickups.size(); i++) { const Pickup& p = mall.pickups[i]; if (p.taken) continue; const glm::vec3 d = p.pos + glm::vec3(0, .05f, 0) - eyeNow; const float dist = glm::length(d); if (dist < bd && glm::dot(d / dist, lookNow) > .8f) { bd = dist; best = i; } }
          std::string prompt;
          if (best >= 0) { static const char* N[6] = {"خذ الشريط", "خذ البطارية", "خذ الذخيرة", "خذ الإسعافات", "خذ الخرطوش", "خذ الشوزن"}; prompt = std::string("[E]  ") + N[std::clamp(mall.pickups[best].type, 0, 5)]; }
          else { const int di = mall.doorAhead(eyeNow, lookNow); if (di >= 0) { const Door& d = mall.doors[di]; prompt = std::string("[E]  ") + (d.target > .5f ? "سكّر الباب" : "افتح: ") + (d.target > .5f ? "" : d.name); }
            else for (const Lift& L : mall.lifts) if (P.pos.x > L.x0 - .3f && P.pos.x < L.x1 + .3f && P.pos.z > L.z0 - .3f && P.pos.z < L.z1 + .3f && std::fabs(P.pos.y - L.y) < 1.2f) { prompt = L.target > (L.f0 + L.f1) * FH / 2 ? "[E]  المصعد: انزل" : "[E]  المصعد: اطلع"; break; } }
          if (!prompt.empty()) text(dl, fontBody(), 24 * K, {S.x / 2, S.y * .62f}, rgba(240, 240, 240), prompt, .5f);
          if (stT < 8 && !devLevel && !std::getenv("TLR_NOHINT")) text(dl, fontBody(), 15 * K, {S.x / 2, S.y * .86f}, rgba(220, 220, 220, (int)(255 * std::clamp(6 - stT, 0.f, 1.f))), "يمين الماوس: صوّب · يسار: اطلق · R: لقّم · H: علاج · Tab: الحقيبة · M: الخريطة · F: الكشاف · N: رؤية ليلية", .5f); }
        if (toastT > 0) { toastT -= dt; text(dl, fontBody(), 24 * K, {S.x / 2, S.y * .74f}, rgba(240, 240, 240, (int)(255 * std::min(1.f, toastT))), toast, .5f); }
        if (state == ST_PAUSE) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, 150));
          if (!setOpen) { text(dl, fontTitle(), 60 * K, {S.x / 2, S.y * .24f}, rgba(240, 240, 240), "إيقاف التسجيل مؤقتاً", .5f);
            const char* items[4] = {"كمّل", "التحكم", "الإعدادات", devLevel ? "رجوع للمحرر" : "القائمة الرئيسية"}; if (upPress) pauseSel = (pauseSel + 3) % 4; if (downPress) pauseSel = (pauseSel + 1) % 4;
            for (int i = 0; i < 4; i++) { const float y = S.y * .38f + i * 62 * K; if (button({S.x / 2 - 200 * K, y}, {S.x / 2 + 200 * K, y + 52 * K}, items[i], pauseSel == i) || (enterPress && pauseSel == i)) {
                snd.uiMove(); if (i == 0) { state = ST_PLAY; lockMouse(true); } else if (i == 1) setOpen = 2; else if (i == 2) setOpen = 1; else if (devLevel) { state = ST_DEV; stT = 0; snd.tapeStop(); snd.siren(false); } else { state = ST_MENU; stT = 0; snd.tapeStop(); snd.siren(false); backToMall(); } } } }
          else if (setOpen == 2) {   // the controls
            const float w = 620 * K, x0 = S.x / 2 - w / 2, x1 = x0 + w; float y = S.y * .18f; dl->AddRectFilled({x0 - 30 * K, y - 70 * K}, {x1 + 30 * K, y + 600 * K}, rgba(0, 0, 0, 210));
            text(dl, fontTitle(), 44 * K, {S.x / 2, y - 62 * K}, rgba(240, 240, 240), "التحكم", .5f);
            static const char* C[][2] = {{"W A S D", "المشي"}, {"Shift", "الركض"}, {"Ctrl / C", "القرفصة"}, {"E", "أخذ · فتح الأبواب · المصعد"}, {"الماوس يمين", "التصويب"}, {"الماوس يسار", "الإطلاق"}, {"R", "التلقيم"},
              {"1 2 3 4 · العجلة", "بيريتا · شوزن · ديزرت إيقل · مسدس جيب"}, {"H", "العلاج"}, {"F", "الكشاف"}, {"N", "الرؤية الليلية"}, {"Tab / I", "الحقيبة"}, {"M", "الخريطة"}, {"V", "التفاتة سريعة"}, {"Esc", "إيقاف"}};
            for (auto& c : C) { text(dl, fontBody(), 21 * K, {x1, y}, rgba(225, 225, 225), c[1], 1); text(dl, fontMono(), 24 * K, {x0, y - 2 * K}, rgba(235, 60, 60), c[0], 0); y += 36 * K; }
            if (button({x0, y + 6 * K}, {x1, y + 52 * K}, "رجوع", false) || escPress) { setOpen = 0; snd.uiMove(); } }
          else settingsPanel(); } }
      // ---- the inventory: a grid of what you carry (Resident Evil's case), what each is, use / equip
      if (state == ST_INV) { dl->AddRectFilled({0, 0}, S, rgba(4, 5, 7, 236));
        struct It { std::string name, desc; int kind, count; bool use; int stat[3]; };   // kind: 1 pistol 2 shotgun 3 9mm 4 shells 5 med 6 battery 7 tapes 8 torch · stat: power, reach, speed (0-10)
        std::vector<It> items;
        items.push_back({"بيريتا 92", "مسدسي من أيام الخدمة: بيريتا 92 سوداء بمقبض خشب. مخزن 15 طلقة 9mm. ثابت ودقيق.", 1, W.mag[1], W.cur != 1, {4, 7, 8}});
        if (W.have[2]) items.push_back({"شوزن 12", "من درج غرفة الحارس. ست طلقات تنحط وحدة وحدة. من قريب ما يرحم، ومن بعيد يتفرّق.", 2, W.mag[2], W.cur != 2, {10, 3, 3}});
        if (W.have[3]) items.push_back({"ديزرت إيقل .50", "ديزرت إيقل كروم، عيار .50 AE. سبع طلقات. ثقيلة وارتدادها قوي، بس الطلقة توقف أي شي.", 9, W.mag[3], W.cur != 3, {9, 7, 4}});
        if (W.have[4]) items.push_back({"مسدس جيب .38", "ريفولفر صغير بماسورة قصيرة ومقبض خشب. خمس طلقات .38، والأسطوانة تنفتح وتتعبى مرة وحدة.", 10, W.mag[4], W.cur != 4, {6, 4, 5}});
        items.push_back({"ذخيرة 9mm", "طلقات احتياط للبيريتا. R للتلقيم.", 3, W.reserve[1], false, {}});
        if (W.have[2] || W.reserve[2]) items.push_back({"خرطوش 12", "خرطوش أحمر للشوزن.", 4, W.reserve[2], false, {}});
        if (W.have[3] || W.reserve[3]) items.push_back({"ذخيرة .50 AE", "طلقات ديزرت إيقل.", 11, W.reserve[3], false, {}});
        if (W.have[4] || W.reserve[4]) items.push_back({"ذخيرة .38", "طلقات المسدس الصغير.", 12, W.reserve[4], false, {}});
        if (P.med > 0) items.push_back({"إسعافات أولية", "ضماد ومطهّر. يرجّع نص صحتك تقريباً. (H)", 5, P.med, P.hp < 100, {}});
        if (P.batteries > 0) items.push_back({"بطارية", "بطارية للكشّاف. تتبدّل لحالها لما تخلص.", 6, P.batteries, P.batt < .95f, {}});
        items.push_back({"الكشّاف", "كشّاف على كاميرا الجسم. F للتشغيل.", 8, (int)std::round(P.batt * 100), false, {}});
        if (P.tapes > 0) { items.push_back({"أشرطة المراقبة", "", 7, P.tapes, false, {}}); std::string d; for (int i = 0; i < 5; i++) if (P.tapeHave[i]) d += std::string(TAPES[i].title) + "\n"; items.back().desc = d; }
        const int cols = 4, rows = 3; invSel = std::clamp(invSel, 0, (int)items.size() - 1);
        if (rightPress) invSel = std::max(0, invSel - 1); if (leftPress) invSel = std::min((int)items.size() - 1, invSel + 1); if (downPress) invSel = std::min((int)items.size() - 1, invSel + cols); if (upPress) invSel = std::max(0, invSel - cols);
        // pictures of the things: each one turning in the light, rendered (the case's slots once a visit, the chosen one every frame, turned with the mouse)
        static pge::RenderTarget slotRT[13], bigRT; static int slotDone[13] = {}; static int invVisit = 0; static State invLast = ST_BOOT; if (invLast != ST_INV) invVisit++; invLast = state;
        auto shoot = [&](pge::RenderTarget& rt, int kind, int w, int h, float yaw, float pitch, glm::vec3 bg, bool big) {
          R.resizeTarget(rt, w, h); pge::Frame Fi; Fi.time = t; pge::WorldSettings& ws = Fi.world; ws.sky = bg; ws.skyLight = glm::vec3(.55f, .58f, .64f); ws.groundLight = glm::vec3(.12f, .11f, .1f); ws.ambient = .5f; ws.exposure = 2.2f;
          ws.ssr = false; ws.ssgi = 0; ws.volFog = 0; ws.fog = false; Fi.fog = false; auto& q = ws.post; q.vignette = big ? .25f : 0; q.grain = 0; q.chromatic = 0; q.lensDistortion = 0; q.autoExposure = 0; q.exposureComp = 0; q.motionBlur = 0; q.tonemapper = 1; q.bloom = .08f; q.sharpen = .25f; q.saturation = 1; q.contrast = 1.05f;
          const float sz = std::max(.05f, W.itemSize(kind)); glm::mat4 O(1); if (gunOfKind(kind)) O = glm::rotate(glm::mat4(1), -1.5707963f, {0, 1, 0});   // guns side on
          W.drawItem(Fi, kind, glm::rotate(glm::mat4(1), pitch, {1, 0, 0}) * glm::rotate(glm::mat4(1), yaw, {0, 1, 0}) * O);
          pge::LightItem k; k.type = 0; k.dir = glm::normalize(glm::vec3(-.5f, -.7f, -.6f)); k.color = glm::vec3(1, .98f, .96f); k.intensity = 3.f; Fi.lights.push_back(k);
          pge::LightItem r; r.type = 1; r.pos = glm::vec3(sz * .9f, sz * .6f, -sz * .9f); r.color = glm::vec3(.6f, .75f, 1); r.intensity = 3.f * sz; r.range = sz * 4; Fi.lights.push_back(r);
          pge::LightItem l; l.type = 1; l.pos = glm::vec3(-sz, -sz * .2f, sz); l.color = glm::vec3(1, .85f, .7f); l.intensity = 1.5f * sz; l.range = sz * 4; Fi.lights.push_back(l);
          pge::Camera c; const glm::vec3 hh = W.itemHalf(kind); const float vf = glm::radians(36.f) / 2, hf = std::atan(std::tan(vf) * w / h), rh = gunOfKind(kind) ? std::max(hh.x, hh.z) : std::sqrt(hh.x * hh.x + hh.z * hh.z);   // guns sway side on; the rest turn round   // fit it as it turns: its turning width across, its height up
          const float dist = std::max(rh / std::tan(hf) + (gunOfKind(kind) ? std::min(hh.x, hh.z) * 2 : rh), (std::max(hh.y, rh * std::sin(std::fabs(pitch))) + hh.y * .3f) / std::tan(vf) + rh) * (big ? 1.08f : 1.f); c.pos = glm::vec3(0, 0, dist); c.view = glm::lookAt(c.pos, glm::vec3(0), glm::vec3(0, 1, 0)); c.proj = glm::perspective(glm::radians(36.f), (float)w / h, dist * .05f, dist * 6); c.cut = true;
          R.render(Fi, c, w, h, &rt); };
        static float spinYaw = .5f, spinPitch = .15f; static bool dragging = false; static int lastSel = -1;
        const float cs = 150 * K, gap = 12 * K, gw = cols * cs + (cols - 1) * gap, gx1 = S.x - 90 * K, gy0 = S.y * .17f, gx0 = gx1 - gw;
        const ImVec2 pa(90 * K, gy0), pb(gx0 - 60 * K, gy0 + (S.y * .4f)); const float pw = pb.x - pa.x, ph = pb.y - pa.y;
        if (invSel != lastSel) { lastSel = invSel; spinYaw = 0; spinPitch = .15f; }
        if (hover(pa, pb) && ImGui::IsMouseDown(0)) dragging = true; if (!ImGui::IsMouseDown(0)) dragging = false;
        if (dragging) { spinYaw += io.MouseDelta.x * .01f; spinPitch = std::clamp(spinPitch + io.MouseDelta.y * .01f, -1.2f, 1.2f); } else if (gunOfKind(items[invSel].kind)) spinYaw += (std::sin(t * .5f) * .45f - spinYaw) * std::min(1.f, dt * 1.5f); else spinYaw += dt * .45f;   // turning by itself (guns: swaying side on), or with the mouse
        const It& cur = items[invSel];
        shoot(bigRT, cur.kind, std::max(64, (int)pw), std::max(64, (int)ph), spinYaw, spinPitch, glm::vec3(.006f, .007f, .009f), true);
        for (int i = 0; i < (int)items.size() && i < cols * rows; i++) { const int k = items[i].kind; if (slotDone[k] != invVisit) { slotDone[k] = invVisit; shoot(slotRT[k], k, (int)cs, (int)cs, .55f, .22f, glm::vec3(.009f, .01f, .012f), false); } }
        glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, dw, dh);
        text(dl, fontTitle(), 52 * K, {gx1, gy0 - 96 * K}, rgba(235, 235, 235), "الحقيبة", 1);
        // the chosen thing, big, turning
        dl->AddImage((ImTextureID)(intptr_t)bigRT.color, pa, pb, {0, 1}, {1, 0}); dl->AddRect(pa, pb, rgba(60, 64, 72), 0, 0, 1.5f * K);
        text(dl, fontBody(), 15 * K, {pb.x - 12 * K, pb.y - 30 * K}, rgba(140, 140, 140), "اسحب بالماوس عشان تقلّبه", 1, false);
        // health: the heart line (green, amber, red) like the old games
        { const ImVec2 a(pa.x, gy0 - 100 * K), b(a.x + 260 * K, a.y + 74 * K); dl->AddRectFilled(a, b, rgba(10, 14, 12, 255)); dl->AddRect(a, b, rgba(80, 90, 85, 255));
          const ImU32 c = P.hp > 66 ? rgba(90, 230, 120) : P.hp > 33 ? rgba(240, 190, 60) : rgba(240, 60, 50); ImVec2 prev(a.x, (a.y + b.y) / 2);
          for (int i = 1; i <= 70; i++) { const float x = a.x + (b.x - a.x) * i / 70, ph0 = i / 70.f * 3 - t * (P.hp > 33 ? 1.f : 1.8f), phs = ph0 - std::floor(ph0); float y = (a.y + b.y) / 2;
            if (phs > .45f && phs < .5f) y -= 26 * K; else if (phs > .5f && phs < .55f) y += 16 * K; const ImVec2 q(x, y); dl->AddLine(prev, q, c, 2 * K); prev = q; }
          text(dl, fontMono(), 26 * K, {b.x + 14 * K, a.y + 22 * K}, c, P.hp > 66 ? "FINE" : P.hp > 33 ? "CAUTION" : "DANGER"); }
        // the case: its slots (empty ones too: there is room for more)
        for (int i = 0; i < cols * rows; i++) { const int cx = i % cols, cy = i / cols; const ImVec2 a(gx1 - (cx + 1) * cs - cx * gap, gy0 + cy * (cs + gap)), b(a.x + cs, a.y + cs);
          if (i >= (int)items.size()) { dl->AddRectFilled(a, b, rgba(12, 13, 16, 255)); dl->AddRect(a, b, rgba(38, 40, 46), 0, 0, 1 * K); continue; }
          const bool hv = hover(a, b); if (hv && click) invSel = i; const bool sel = i == invSel; const It& it = items[i];
          dl->AddImage((ImTextureID)(intptr_t)slotRT[it.kind].color, a, b, {0, 1}, {1, 0});
          dl->AddRectFilledMultiColor({a.x, b.y - 44 * K}, b, rgba(0, 0, 0, 0), rgba(0, 0, 0, 0), rgba(0, 0, 0, 200), rgba(0, 0, 0, 200));
          dl->AddRect(a, b, sel ? rgba(230, 45, 50) : hv ? rgba(140, 144, 152) : rgba(70, 74, 82), 0, 0, sel ? 3 * K : 1.5f * K);
          text(dl, fontBody(), 17 * K, {b.x - 8 * K, b.y - 34 * K}, rgba(230, 230, 230), it.name, 1, false);
          char cb[32]; std::snprintf(cb, sizeof cb, it.kind == 8 ? "%d%%" : (gunOfKind(it.kind) ? "%d" : "x%d"), it.count); text(dl, fontMono(), 24 * K, {a.x + 8 * K, a.y + 4 * K}, it.count > 0 || it.kind == 8 ? rgba(240, 240, 240) : rgba(230, 70, 60), cb, 0, false);
          if (gunOfKind(it.kind) && gunOfKind(it.kind) == W.cur) { const ImVec2 e0(b.x - 64 * K, a.y + 6 * K), e1(b.x - 6 * K, a.y + 30 * K); dl->AddRectFilled(e0, e1, rgba(30, 120, 60, 230)); text(dl, fontBody(), 15 * K, {e1.x - 6 * K, e0.y + 2 * K}, rgba(235, 255, 240), "مجهّز", 1, false); } }
        // what it is, what you can do with it
        { const It& it = cur; float y = pb.y + 20 * K; text(dl, fontTitle(), 36 * K, {pb.x, y}, rgba(240, 240, 240), it.name, 1); y += 54 * K;
          if (const int gw = gunOfKind(it.kind)) { char ab[64]; std::snprintf(ab, sizeof ab, "%d / %d   +%d", W.mag[gw], Weapons::MAG[gw], W.reserve[gw]); text(dl, fontMono(), 26 * K, {pa.x, y - 50 * K}, rgba(235, 200, 120), ab, 0);
            static const char* SN[3] = {"القوة", "المدى", "السرعة"};
            for (int k = 0; k < 3; k++) { const float yy = y + k * 30 * K; text(dl, fontBody(), 18 * K, {pb.x, yy}, rgba(190, 190, 190), SN[k], 1); const ImVec2 b0(pb.x - 330 * K, yy + 8 * K), b1(pb.x - 90 * K, yy + 18 * K);
              dl->AddRectFilled(b0, b1, rgba(40, 42, 48)); dl->AddRectFilled(b0, {b0.x + (b1.x - b0.x) * it.stat[k] / 10.f, b1.y}, rgba(220, 45, 50)); }
            y += 100 * K; }
          y = gy0 + rows * (cs + gap) + 10 * K; paragraph(dl, fontBody(), 20 * K, {gx1, y}, gw, rgba(200, 200, 200), it.desc); y += (it.kind == 7 ? 34.f * P.tapes : 66.f) * K + 14 * K;
          if (it.use) { const std::string l = gunOfKind(it.kind) ? "جهّز" : "استخدم"; const ImVec2 a(gx1 - 220 * K, y), b(gx1, y + 46 * K);
            if (button(a, b, l + "  [Enter]", true) || enterPress || ePress) { snd.uiMove();
              if (gunOfKind(it.kind)) { WeaponInput wi; wi.select = gunOfKind(it.kind); W.tick(0, wi, camWorld, mall, EN, snd); state = ST_PLAY; lockMouse(true); }
              else if (it.kind == 5) { P.med--; P.healT = 2.4f; snd.play("bandage", .7f); state = ST_PLAY; lockMouse(true); }
              else if (it.kind == 6) { P.batteries--; P.batt = 1; snd.play("magin", .4f); } } } }
        text(dl, fontBody(), 18 * K, {S.x / 2, S.y - 50 * K}, rgba(170, 170, 170), "الأسهم: اختر · Enter: استخدم / جهّز · اسحب الصورة: قلّب الشي · Tab: رجوع", .5f, false); }
      // ---- the map: the floor's places from above; the ones you have been to are drawn and named; you, the doors, the escalators
      if (state == ST_MAP) { dl->AddRectFilled({0, 0}, S, rgba(6, 8, 10, 238));
        static const char* FN[5] = {"الأرضي", "الأول", "الثاني", "الثالث", "الرابع"};
        text(dl, fontTitle(), 46 * K, {S.x - 60 * K, 30 * K}, rgba(235, 235, 235), std::string("الخريطة — الدور ") + FN[std::clamp(mapFloor, 0, 4)], 1);
        for (int f = 0; f < mall.floors; f++) { const ImVec2 a(60 * K + (mall.floors - 1 - f) * 0 + f * 0, 0); (void)a; const float bx = S.x - 60 * K - (f + 1) * 118 * K - f * 8 * K; const ImVec2 p(bx, 96 * K), q(bx + 118 * K, 136 * K);
          if (button(p, q, FN[f], f == mapFloor)) mapFloor = f; }
        glm::vec4 B(1e9f, -1e9f, 1e9f, -1e9f); for (const Region& r : mall.regions) { B.x = std::min(B.x, r.x0); B.y = std::max(B.y, r.x1); B.z = std::min(B.z, r.z0); B.w = std::max(B.w, r.z1); }   // what the places cover, all floors
        if (B.x > B.y) B = mall.bounds; B += glm::vec4(-2, 2, -2, 2);
        const bool zAcross = (B.w - B.z) >= (B.y - B.x);   // the long side across the screen (the story's mall: the south gate on the left; a map of your own: as drawn)
        const float mx0 = 60 * K, my0 = 160 * K, mw = S.x - 120 * K, mh = S.y - 240 * K; const float ew = zAcross ? B.w - B.z : B.y - B.x, eh = zAcross ? B.y - B.x : B.w - B.z;
        const float sc = std::min(mw / ew, mh / eh); const float ox = mx0 + (mw - ew * sc) / 2, oy = my0 + (mh - eh * sc) / 2;
        auto toS = [&](float x, float z) { return zAcross ? ImVec2(ox + (z - B.z) * sc, oy + (x - B.x) * sc) : ImVec2(ox + (x - B.x) * sc, oy + (z - B.z) * sc); };
        std::vector<int> order; for (int i = 0; i < (int)mall.regions.size(); i++) if (mall.regions[i].f == mapFloor) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) { const Region &A = mall.regions[a], &Bb = mall.regions[b]; return (A.x1 - A.x0) * (A.z1 - A.z0) > (Bb.x1 - Bb.x0) * (Bb.z1 - Bb.z0); });
        // places you have not been in stay empty; red: been in, not all of it yet (or something left in it); blue: done
        for (int i : order) { const Region& r = mall.regions[i]; if (!seen[i]) continue; ImVec2 a = toS(r.x0, r.z0), b = toS(r.x1, r.z1); if (a.x > b.x) std::swap(a.x, b.x); if (a.y > b.y) std::swap(a.y, b.y);
          dl->AddRectFilled(a, b, seen[i] == 2 ? rgba(38, 86, 168) : rgba(150, 34, 34)); }
        for (int i : order) { const Region& r = mall.regions[i]; if (!seen[i]) continue; ImVec2 a = toS(r.x0, r.z0), b = toS(r.x1, r.z1); if (a.x > b.x) std::swap(a.x, b.x); if (a.y > b.y) std::swap(a.y, b.y);
          dl->AddRect(a, b, rgba(225, 228, 232, 230), 0, 0, 1.6f * K); }
        for (int i : order) { const Region& r = mall.regions[i]; if (!seen[i]) continue; ImVec2 a = toS(r.x0, r.z0), b = toS(r.x1, r.z1); if (a.x > b.x) std::swap(a.x, b.x); if (a.y > b.y) std::swap(a.y, b.y);
          const float w = b.x - a.x, h = b.y - a.y; if (r.kind == 0 && w * h > mw * mh * .15f) continue; float fsz = std::min(18 * K, h * .5f); ImVec2 ts = textSize(fontBody(), fsz, r.name);
          if (ts.x > w - 4) { fsz *= (w - 4) / ts.x; ts = textSize(fontBody(), fsz, r.name); } if (fsz < 7 * K) continue;
          text(dl, fontBody(), fsz, {(a.x + b.x) / 2, (a.y + b.y) / 2 - ts.y / 2}, rgba(245, 245, 245), r.name, .5f, false); }
        for (const Door& d : mall.doors) { if (mall.floorAt(d.hinge.y + .2f) != mapFloor) continue;   // doors of the places you know: blue open, red shut
          const glm::vec3 e = d.hinge + (d.axis == 0 ? glm::vec3(0, 0, d.width) : glm::vec3(d.width, 0, 0)), c = (d.hinge + e) * .5f; bool known = false;
          for (int i : order) { const Region& r = mall.regions[i]; if (seen[i] && c.x >= r.x0 - .8f && c.x <= r.x1 + .8f && c.z >= r.z0 - .8f && c.z <= r.z1 + .8f) { known = true; break; } }
          if (!known) continue; const ImVec2 p0 = toS(d.hinge.x, d.hinge.z), p1 = toS(e.x, e.z); const bool open = d.open > .3f || d.target > .5f;
          const float th = std::max(3.f, 4 * K); dl->AddRectFilled({std::min(p0.x, p1.x) - th / 2, std::min(p0.y, p1.y) - th / 2}, {std::max(p0.x, p1.x) + th / 2, std::max(p0.y, p1.y) + th / 2}, open ? rgba(70, 150, 255) : rgba(235, 50, 45)); }
        for (size_t i = 0; i < mall.pickups.size() && i < pickSeen.size(); i++) { const Pickup& pk = mall.pickups[i]; if (!pickSeen[i] || pk.taken || mall.floorAt(pk.pos.y + .2f) != mapFloor) continue; const ImVec2 p = toS(pk.pos.x, pk.pos.z);
          dl->AddCircleFilled(p, (pk.type == 0 ? 6 : 4) * K, pk.type == 0 ? rgba(255, 60, 50) : pk.type == 3 ? rgba(120, 230, 140) : rgba(240, 210, 80)); dl->AddCircle(p, (pk.type == 0 ? 6 : 4) * K, rgba(0, 0, 0, 200), 0, 1.5f); }
        if (mapFloor == mall.exitFloor) { const glm::vec4& z = mall.exitZone; const ImVec2 p = toS((z.x + z.y) / 2, (z.z + z.w) / 2); text(dl, fontMono(), 22 * K, {p.x, p.y - 11 * K}, mall.exitOpen ? rgba(80, 255, 120) : rgba(255, 70, 60), "EXIT", .5f, false); }
        if (mall.floorAt(P.pos.y + .2f) == mapFloor) { const ImVec2 p = toS(P.pos.x, P.pos.z); const ImVec2 pf = toS(P.pos.x - std::sin(P.yaw), P.pos.z - std::cos(P.yaw)); glm::vec2 d(pf.x - p.x, pf.y - p.y); d = glm::length(d) > 1e-4f ? glm::normalize(d) : glm::vec2(0, -1);   // where you face, on the screen
          const ImVec2 tip(p.x + d.x * 14 * K, p.y + d.y * 14 * K), l(p.x - d.x * 7 * K - d.y * 7 * K, p.y - d.y * 7 * K + d.x * 7 * K), r2(p.x - d.x * 7 * K + d.y * 7 * K, p.y - d.y * 7 * K - d.x * 7 * K);
          dl->AddTriangleFilled(tip, l, r2, rgba(255, 60, 50)); dl->AddCircle(p, 18 * K * (1 + .2f * std::sin(t * 4)), rgba(255, 60, 50, 120), 0, 2 * K); }
        text(dl, fontBody(), 18 * K, {S.x / 2, S.y - 50 * K}, rgba(170, 170, 170), "↑ ↓ أو 1-5: الأدوار · M: رجوع · أحمر: دخلته وباقي فيه شي · أزرق: استكشفته كامل · الباب: أزرق مفتوح، أحمر مسكّر", .5f); }
      if (state == ST_TAPE && tapeShown >= 0) {
        const Tape& tp = TAPES[tapeShown]; dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, 225));
        for (int i = 0; i < 3; i++) { const float y = std::fmod(t * 90 + i * 260, S.y); dl->AddRectFilled({0, y}, {S.x, y + 3 * K}, rgba(255, 255, 255, 10)); }
        text(dl, fontMono(), 34 * K, {S.x / 2 + 420 * K, S.y * .16f}, rgba(235, 30, 35), std::string("PLAY  ·  ") + tp.head, 1);
        text(dl, fontTitle(), 50 * K, {S.x / 2 + 420 * K, S.y * .16f + 52 * K}, rgba(240, 240, 240), tp.title, 1);
        paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 420 * K, S.y * .16f + 140 * K}, 840 * K, rgba(225, 225, 225), tp.body, (size_t)(stT * 38));
        if (stT * 38 >= letters(tp.body)) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .86f}, rgba(220, 220, 220, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  STOP", .5f); }
      if (state == ST_DEAD) { const float a = std::min(1.f, stT / 2.5f); dl->AddRectFilled({0, 0}, S, rgba(40, 0, 0, (int)(200 * a)));
        for (int i = 0; i < 40; i++) { const float y = std::fmod(i * 97.f + t * 400, S.y); dl->AddRectFilled({0, y}, {S.x, y + 2 * K}, rgba(255, 255, 255, (int)(30 * a))); }
        if (stT > 1) { text(dl, fontMono(), 64 * K, {S.x / 2, S.y * .3f}, rgba(255, 60, 50), "SIGNAL LOST", .5f); text(dl, fontTitle(), 42 * K, {S.x / 2, S.y * .3f + 80 * K}, rgba(235, 235, 235), "انقطع التسجيل", .5f);
          if (stT > 2.5f) { const char* items[2] = {"حاول مرة ثانية", devLevel ? "رجوع للمحرر" : "القائمة الرئيسية"}; if (upPress || downPress) pauseSel = 1 - pauseSel;
            for (int i = 0; i < 2; i++) { const float y = S.y * .55f + i * 62 * K; if (button({S.x / 2 - 200 * K, y}, {S.x / 2 + 200 * K, y + 52 * K}, items[i], pauseSel == i) || ((enterPress || ePress) && pauseSel == i)) { snd.uiMove();
                if (i == 0) { const int tapes = P.tapes; bool have[5]; std::memcpy(have, P.tapeHave, sizeof have); const int med = P.med, bat = P.batteries; const auto keepTaken = mall.pickups;
                  P = Player(); P.pos = mall.spawn; P.yaw = mall.spawnYaw; P.tapes = tapes; std::memcpy(P.tapeHave, have, sizeof have); P.med = std::max(1, med); P.batteries = bat; mall.pickups = keepTaken; EN.spawn(mall); red = redT = 0;
                  if (W.reserve[1] + W.mag[1] < 15) W.reserve[1] = 15 - W.mag[1]; state = ST_PLAY; stT = 0; lockMouse(true); }
                else if (devLevel) { state = ST_DEV; stT = 0; } else { state = ST_MENU; stT = 0; backToMall(); } } } } } }
      if (state == ST_END) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, (int)(255 * std::min(1.f, stT / 1.5f))));
        if (stT > 1.2f) { text(dl, fontMono(), 34 * K, {S.x / 2 + 420 * K, S.y * .18f}, rgba(235, 30, 35), "STOP · 05:58:12 AM", 1); text(dl, fontTitle(), 52 * K, {S.x / 2 + 420 * K, S.y * .18f + 52 * K}, rgba(240, 240, 240), "نهاية الشريط", 1);
          paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 420 * K, S.y * .18f + 140 * K}, 840 * K, rgba(225, 225, 225), devLevel ? "طلعت من خريطتك.\n\n— انتهى التسجيل —" : "طلعت. الشمس كانت طالعة، والمول ساكت.\nفرّغت الشريط على الكمبيوتر عشان أشوف اللي صوّرته.\nآخر ثلاث دقايق… الكاميرا ما كانت بإيدي.\nكانت تصوّرني من فوق.\n\n— انتهى التسجيل —", (size_t)((stT - 1.2f) * 30)); } }
      if (state == ST_DEMOEND) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, (int)(255 * std::min(1.f, stT / 1.5f))));
        if (stT > 1.2f) { text(dl, fontMono(), 34 * K, {S.x / 2 + 420 * K, S.y * .2f}, rgba(235, 30, 35), "STOP · DEMO", 1); text(dl, fontTitle(), 52 * K, {S.x / 2 + 420 * K, S.y * .2f + 52 * K}, rgba(240, 240, 240), "نهاية الديمو", 1);
          paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 420 * K, S.y * .2f + 140 * K}, 840 * K, rgba(225, 225, 225), "لقيت شريطين من خمسة.\nالثلاثة الباقية، والصفّارة، والبوابة الجنوبية… في اللعبة كاملة.\n\nاشترِ «التسجيل الأخير» من Premium Games وكمّل التسجيل.", (size_t)((stT - 1.2f) * 30));
          if (stT > 3) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .86f}, rgba(220, 220, 220, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  القائمة الرئيسية", .5f); } }
      if (std::getenv("TLR_FPS")) { char b[64]; std::snprintf(b, sizeof b, "%.0f fps", fps); text(dl, fontMono(), 20 * K, {10, 10}, rgba(255, 255, 0), b); } }
    pge::endFrame(AW, dshot); dshot.clear();
  }
  return 0;
}
