// التسجيل الأخير · THE LAST RECORDING — a psychological horror game on Premium Engine (C++), seen through a security guard's
// body camera. 3:33 in the night, the closed Mega Mall, five surveillance tapes hidden inside, the south gate.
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

#ifndef TLR_VERSION
#define TLR_VERSION "00.01.00"
#endif

namespace tlr {
static std::string g_data;
std::string dataDir() { return g_data; }
}
using namespace tlr;

namespace {
// ---------------------------------------------------------------- settings
struct Settings { int quality = 1; float sens = 1, volume = .9f, fov = 92; bool motionBlur = true, invertY = false; };
std::string g_pref;
void loadSettings(Settings& s) { std::ifstream f(g_pref + "settings.txt"); std::string k; while (f >> k) { if (k == "quality") f >> s.quality; else if (k == "sens") f >> s.sens; else if (k == "volume") f >> s.volume; else if (k == "fov") f >> s.fov; else if (k == "mblur") f >> s.motionBlur; else if (k == "invertY") f >> s.invertY; }
  s.quality = std::clamp(s.quality, 0, 2); s.sens = std::clamp(s.sens, .2f, 3.f); s.volume = std::clamp(s.volume, 0.f, 1.f); s.fov = std::clamp(s.fov, 70.f, 110.f); }
void saveSettings(const Settings& s) { std::ofstream f(g_pref + "settings.txt"); f << "quality " << s.quality << "\nsens " << s.sens << "\nvolume " << s.volume << "\nfov " << s.fov << "\nmblur " << s.motionBlur << "\ninvertY " << s.invertY << "\n"; }

ImFont* fontBody() { if (ImFont* f = pge::gameFont("body")) return f; return ImGui::GetIO().Fonts->Fonts[0]; }
ImFont* fontTitle() { if (ImFont* f = pge::gameFont("title")) return f; return fontBody(); }
ImFont* fontMono() { if (ImFont* f = pge::gameFont("mono")) return f; return fontBody(); }
ImU32 rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
// text: Arabic joined and in its order; align 0 left · .5 centre · 1 right
ImVec2 text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const std::string& s, float align = 0, bool shadow = true) {
  const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0, v.c_str()); p.x -= ts.x * align;
  if (shadow) dl->AddText(f, size, {p.x + size * .06f, p.y + size * .06f}, rgba(0, 0, 0, (int)(((col >> 24) & 255) * .8f)), v.c_str());
  dl->AddText(f, size, p, col, v.c_str()); return ts; }
// several lines, right to left, wrapped to a width
float paragraph(ImDrawList* dl, ImFont* f, float size, ImVec2 p, float width, ImU32 col, const std::string& s, size_t chars = std::string::npos, float lh = 1.55f) {
  std::vector<std::string> lines; std::stringstream ss(s); std::string para; size_t used = 0;
  while (std::getline(ss, para)) { std::string cur; std::stringstream ws(para); std::string w;
    while (ws >> w) { const std::string t = cur.empty() ? w : cur + " " + w; if (f->CalcTextSizeA(size, FLT_MAX, 0, pge::visualText(t).c_str()).x > width && !cur.empty()) { lines.push_back(cur); cur = w; } else cur = t; }
    lines.push_back(cur); }
  float y = p.y;
  for (auto& l : lines) { std::string show = l; if (chars != std::string::npos) { // the typewriter: only so many letters yet
      size_t n = 0, i = 0; while (i < l.size() && used + n < chars) { unsigned char c = l[i]; i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; n++; } show = l.substr(0, i); used += n; if (show.empty() && i < l.size()) break; }
    text(dl, f, size, {p.x, y}, col, show, 1); y += size * lh; if (chars != std::string::npos && show.size() < l.size()) break; }
  return y; }
size_t letters(const std::string& s) { size_t n = 0; for (size_t i = 0; i < s.size();) { unsigned char c = s[i]; i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; if (c != '\n') n++; } return n; }

enum State { ST_BOOT, ST_MENU, ST_INTRO, ST_PLAY, ST_TAPE, ST_PAUSE, ST_END, ST_DEMOEND };
struct Player {
  glm::vec3 pos{0, 0, 74}, vel{0}; float yaw = 0, pitch = 0, stam = 1, hp = 100, batt = 1; bool flash = true, crouch = false; float crouchK = 0;
  const Surf* on = nullptr; float bob = 0, stepAcc = 0; int tapes = 0; bool tapeHave[5] = {};
  float camYaw = 0, camPitch = 0, roll = 0, shake = 0; glm::vec3 lightDir{0, 0, -1}; float ammo = 0;
};
}  // namespace

int main(int argc, char** argv) {
  int winW = 1600, winH = 900; bool windowed = false; std::string drive; int qualityArg = -1;
  for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--windowed") windowed = true; else if (a == "--size") { const std::string v = next(); std::sscanf(v.c_str(), "%dx%d", &winW, &winH); windowed = true; } else if (a == "--drive") drive = next();
    else if (a == "--quality") qualityArg = std::atoi(next().c_str()); }
  { char* bp = SDL_GetBasePath(); const std::string base = bp ? bp : "./"; if (bp) SDL_free(bp);
    for (std::string d : {base + "data", base + "../data", base + "../../games/last-recording-cpp/data", std::string("games/last-recording-cpp/data"), std::string("data")}) if (std::filesystem::exists(d + "/fonts/VT323.ttf")) { g_data = d; break; } }
  if (char* pp = SDL_GetPrefPath("Premium Studio", "THE LAST RECORDING")) { g_pref = pp; SDL_free(pp); }
  bool demo = (std::getenv("PREMIUM_EDITION") && std::string(std::getenv("PREMIUM_EDITION")) == "demo"); for (int i = 1; i < argc; i++) if (std::string(argv[i]) == "--demo") demo = true;
  const int TAPE_GOAL = demo ? 2 : 5;
  Settings set; loadSettings(set); if (qualityArg >= 0) set.quality = std::clamp(qualityArg, 0, 2);
  pge::AppWindow AW; if (!pge::openWindow(AW, "التسجيل الأخير · THE LAST RECORDING", winW, winH, false, false, !windowed && drive.empty())) return 1;
  pge::requestGameFont("body", {g_data + "/fonts/IBMPlexSansArabic-600.ttf"});
  pge::requestGameFont("title", {g_data + "/fonts/Lalezar-latin.ttf", g_data + "/fonts/Lalezar-ar.ttf"});
  pge::requestGameFont("mono", {g_data + "/fonts/VT323.ttf", g_data + "/fonts/IBMPlexSansArabic-500.ttf"});
  pge::Renderer R; R.init(); R.applyPreset(set.quality);
  texInit(set.quality == 0 ? 256 : set.quality == 1 ? 512 : 1024);
  Mall mall; mall.build(set.quality);
  Sound snd; snd.init(); snd.volume(set.volume);

  State state = drive.empty() ? ST_BOOT : ST_MENU; float stT = 0, t = 0; Player P; bool locked = false, running = true;
  int menuSel = 0, setOpen = 0, pauseSel = 0; int tapeShown = -1; float clockSec = 3 * 3600 + 33 * 60;   // the camera's clock starts at 03:33
  std::string toast; float toastT = 0; float scareT = 25 + 20 * (std::rand() % 100) / 100.f; bool ended = false;
  auto lockMouse = [&](bool on) { locked = on && drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); };
  auto newGame = [&]() { P = Player(); P.yaw = 0; for (auto& p : mall.pickups) p.taken = false; mall.setExitOpen(false); clockSec = 3 * 3600 + 33 * 60; ended = false; state = ST_INTRO; stT = 0; snd.menu(false); };
  auto say = [&](const std::string& s, float sec = 2.5f) { toast = s; toastT = sec; };
  // the drive file (tests): one command a line, run in order (wait N: frames)
  std::vector<std::string> dcmd; size_t dpc = 0; int dwait = 0; std::string dshot;
  if (!drive.empty()) { std::ifstream f(drive); std::string l; while (std::getline(f, l)) if (!l.empty()) dcmd.push_back(l); }
  bool keys[SDL_NUM_SCANCODES] = {}; float mdx = 0, mdy = 0; bool click = false, ePress = false, escPress = false, fPress = false, upPress = false, downPress = false, enterPress = false;
  Uint64 last = SDL_GetPerformanceCounter(); float fps = 60; glm::vec3 eye_dbg(0), fwd_dbg(0);

  while (running) {
    const Uint64 now = SDL_GetPerformanceCounter(); float dt = (float)((now - last) / (double)SDL_GetPerformanceFrequency()); last = now; dt = std::min(dt, .1f);
    if (!drive.empty()) dt = 1.f / 30; fps += (1 / std::max(dt, 1e-4f) - fps) * .05f; t += dt; stT += dt;
    mdx = mdy = 0; click = ePress = escPress = fPress = upPress = downPress = enterPress = false;
    SDL_Event e;
    while (SDL_PollEvent(&e)) { ImGui_ImplSDL2_ProcessEvent(&e);
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_MOUSEMOTION && locked) { mdx += e.motion.xrel; mdy += e.motion.yrel; }
      else if (e.type == SDL_MOUSEBUTTONDOWN) { click = true; if (state == ST_PLAY && !locked) lockMouse(true); }
      else if (e.type == SDL_KEYDOWN && !e.key.repeat) { const SDL_Scancode sc = e.key.keysym.scancode; keys[sc] = true;
        if (sc == SDL_SCANCODE_ESCAPE) escPress = true; if (sc == SDL_SCANCODE_E || sc == SDL_SCANCODE_SPACE) ePress = true; if (sc == SDL_SCANCODE_F) fPress = true;
        if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) upPress = true; if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) downPress = true; if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) enterPress = true; }
      else if (e.type == SDL_KEYUP) keys[e.key.keysym.scancode] = false; }
    // the drive file
    if (!dcmd.empty()) { if (dwait > 0) dwait--; else while (dpc < dcmd.size()) { std::istringstream ls(dcmd[dpc++]); std::string op; ls >> op; std::string arg; std::getline(ls, arg); if (!arg.empty() && arg[0] == ' ') arg.erase(0, 1);
        if (op == "wait") { dwait = std::atoi(arg.c_str()); break; } if (op == "shot") { dshot = arg; std::fprintf(stderr, "shot eye %.2f %.2f %.2f fwd %.2f %.2f %.2f ld %.2f %.2f %.2f\n", eye_dbg.x, eye_dbg.y, eye_dbg.z, fwd_dbg.x, fwd_dbg.y, fwd_dbg.z, P.lightDir.x, P.lightDir.y, P.lightDir.z); break; } if (op == "quit") { running = false; break; }
        if (op == "play") { newGame(); state = ST_PLAY; lockMouse(false); continue; } if (op == "intro") { newGame(); continue; } if (op == "menu") { state = ST_MENU; continue; }
        if (op == "pos") { std::sscanf(arg.c_str(), "%f %f %f", &P.pos.x, &P.pos.y, &P.pos.z); P.vel = glm::vec3(0); continue; }
        if (op == "look") { std::sscanf(arg.c_str(), "%f %f", &P.yaw, &P.pitch); P.camYaw = P.yaw; P.camPitch = P.pitch; continue; }
        if (op == "key") { char k[32], how[8]; std::sscanf(arg.c_str(), "%31s %7s", k, how); keys[SDL_GetScancodeFromName(k)] = !std::strcmp(how, "down"); continue; }
        if (op == "press") { if (arg == "e") ePress = true; if (arg == "esc") escPress = true; if (arg == "f") fPress = true; if (arg == "enter") enterPress = true; continue; }
        if (op == "tape") { const int i = std::atoi(arg.c_str()); P.pos = glm::vec3(TAPES[i].x + .8f, TAPES[i].f * FH, TAPES[i].z); P.yaw = 1.5707963f; P.camYaw = P.yaw; continue; }
        if (op == "flash") { P.flash = arg == "on"; continue; } if (op == "hp") { P.hp = (float)std::atof(arg.c_str()); continue; } if (op == "batt") { P.batt = (float)std::atof(arg.c_str()); continue; }
        if (op == "time") { t = (float)std::atof(arg.c_str()); continue; } }
      if (dpc >= dcmd.size() && dwait == 0 && dshot.empty()) running = false; }

    // ---------------------------------------------------------------- the game
    int dw, dh; SDL_GL_GetDrawableSize(AW.win, &dw, &dh); const float aspect = dh ? (float)dw / dh : 1.f;
    glm::vec3 eye, fwd;
    if (state == ST_PLAY) {
      clockSec += dt;
      if (escPress) { state = ST_PAUSE; pauseSel = 0; setOpen = 0; lockMouse(false); }
      // looking (the body camera turns with the chest: a little late, a little heavy)
      const float sens = .0022f * set.sens; P.yaw -= mdx * sens; P.pitch = glm::clamp(P.pitch - mdy * sens * (set.invertY ? -1 : 1), -1.25f, 1.2f);
      // moving: walk, run (stamina), crouch; the escalators carry you
      glm::vec3 wish(0); const glm::vec3 fw(-std::sin(P.yaw), 0, -std::cos(P.yaw)), rt(std::cos(P.yaw), 0, -std::sin(P.yaw));
      if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) wish += fw; if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) wish -= fw; if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) wish += rt; if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) wish -= rt;
      const bool moving = glm::length(wish) > .1f; if (moving) wish = glm::normalize(wish);
      P.crouch = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C]; P.crouchK += ((P.crouch ? 1.f : 0.f) - P.crouchK) * std::min(1.f, dt * 8);
      const bool run = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) && moving && P.stam > .05f && !P.crouch && glm::dot(wish, fw) > .3f;
      P.stam = glm::clamp(P.stam + (run ? -.16f : .11f) * dt, 0.f, 1.f);
      const float speed = P.crouch ? 1.1f : run ? 4.9f : 2.05f; const glm::vec3 target = wish * speed * (P.hp < 30 ? .8f : 1.f);
      const float acc = moving ? 7.f : 9.f; P.vel.x += (target.x - P.vel.x) * std::min(1.f, dt * acc); P.vel.z += (target.z - P.vel.z) * std::min(1.f, dt * acc);
      glm::vec3 np = P.pos + glm::vec3(P.vel.x, 0, P.vel.z) * dt;
      if (P.on && P.on->ramp) { np.x += P.on->carry * dt; np.z = glm::clamp(np.z, P.on->z0 + .3f, P.on->z1 - .3f); }
      mall.collide(np, .33f, P.crouch ? 1.2f : 1.75f, P.on && P.on->ramp);
      float gh; const Surf* g = mall.ground(np.x, P.pos.y, np.z, gh, .45f);
      if (g && P.pos.y - gh < .5f && P.vel.y <= 0) { np.y = gh; P.vel.y = 0; P.on = g; }
      else { P.vel.y -= 22 * dt; np.y = P.pos.y + P.vel.y * dt; if (g && np.y <= gh) { np.y = gh; P.vel.y = 0; P.on = g; } else P.on = nullptr; }
      if (np.y < -5) { np = glm::vec3(0, 0, 74); P.vel = glm::vec3(0); }
      // steps: heel on marble every ~0.75 m (shorter strides running), the bob of the chest
      const float hs = glm::length(glm::vec2(P.vel.x, P.vel.z)); P.bob += hs * dt * (run ? 1.75f : 2.1f);
      if (P.on && hs > .4f) { P.stepAcc += hs * dt; const float stride = run ? 1.05f : P.crouch ? .55f : .78f; if (P.stepAcc > stride) { P.stepAcc = 0; snd.step(hs, std::fabs(np.x) > WX + .2f); } }
      P.pos = np;
      // the flashlight: F; its battery runs down (and stutters when low)
      if (fPress) { P.flash = !P.flash; snd.click(); }
      if (P.flash) P.batt = std::max(0.f, P.batt - dt / 420.f); if (P.batt <= 0 && P.flash) { P.flash = false; say("البطارية خلصت"); }
      // taking things: E on what's in front of you
      int best = -1; float bd = 2.1f;
      for (int i = 0; i < (int)mall.pickups.size(); i++) { const Pickup& p = mall.pickups[i]; if (p.taken) continue; const glm::vec3 d = p.pos - (P.pos + glm::vec3(0, .9f, 0)); const float dist = glm::length(d);
        if (dist < bd && glm::dot(glm::normalize(glm::vec3(d.x, 0, d.z)), fw) > .2f) { bd = dist; best = i; } }
      if (best >= 0 && ePress) { Pickup& p = mall.pickups[best]; p.taken = true; snd.pickup(p.type);
        if (p.type == 0) { P.tapes++; P.tapeHave[p.idx] = true; tapeShown = p.idx; state = ST_TAPE; stT = 0; snd.tapeStart(); lockMouse(false); }
        else if (p.type == 1) { P.batt = std::min(1.f, P.batt + .45f); say("بطارية +45%"); }
        else if (p.type == 2) { P.ammo += 15; say("ذخيرة 9mm +15"); }
        else { P.hp = std::min(100.f, P.hp + 50); say("إسعافات +50"); } }
      // the south gate: out, when it's open
      if (mall.exitOpen && P.pos.y < 1 && P.pos.z < -82.4f && std::fabs(P.pos.x) < 5.8f && !ended) { ended = true; state = ST_END; stT = 0; lockMouse(false); snd.sting(); }
      // now and then the mall reminds you it's awake: every light stutters, a hit of static
      scareT -= dt; if (scareT <= 0) { scareT = 40 + (std::rand() % 100) * .5f; mall.flickerAll = 1.4f; snd.sting(); P.shake = .6f; }
    }
    else if (state == ST_TAPE) { if ((ePress || enterPress || click) && stT > .6f) { const size_t n = letters(TAPES[tapeShown].body);
        if (stT * 38 < n) stT = n / 38.f + .01f; else { snd.tapeStop(); state = ST_PLAY; lockMouse(true);
          if (demo && P.tapes >= TAPE_GOAL) { state = ST_DEMOEND; stT = 0; lockMouse(false); snd.sting(); }
          else if (P.tapes >= 5) { mall.setExitOpen(true); say("البوابة الجنوبية انفتحت", 4); } else { mall.flickerAll = 1.2f; snd.sting(); } } } }
    else if (state == ST_PAUSE) { if (escPress && !setOpen) { state = ST_PLAY; lockMouse(true); } }
    else if (state == ST_INTRO) { if ((ePress || enterPress || click || escPress) && stT > .5f) { const size_t n = letters(INTRO); if (stT * 30 < n && !escPress) stT = n / 30.f + .01f; else { state = ST_PLAY; stT = 0; lockMouse(true); } } }
    else if (state == ST_DEMOEND) { if ((ePress || enterPress || click) && stT > 3) { state = ST_MENU; stT = 0; } }
    else if (state == ST_END) { if ((ePress || enterPress || click) && stT > 3) { state = ST_MENU; stT = 0; } }
    else if (state == ST_BOOT) { if (stT > 6.5f || ((click || enterPress || escPress) && stT > .8f)) { state = ST_MENU; stT = 0; } }
    snd.menu(state == ST_MENU || state == ST_BOOT);

    // ---------------------------------------------------------------- the camera: a body camera on the chest
    if (state == ST_MENU || state == ST_BOOT) {   // the menu: a slow drift along the ground floor's atrium, the camera held still
      const float k = std::fmod(t * .012f, 1.f), z = 60 - k * 120; eye = glm::vec3(std::sin(t * .05f) * 2.5f, 1.55f + std::sin(t * .3f) * .03f, z);
      fwd = glm::normalize(glm::vec3(std::sin(t * .07f) * .35f, -.05f + std::sin(t * .11f) * .04f, -1)); }
    else {
      // the camera lags the body a little and rolls with the steps (a real body camera is strapped to the chest, not the head)
      const float lag = std::min(1.f, dt * 14); P.camYaw += (P.yaw - P.camYaw) * lag; P.camPitch += (P.pitch - P.camPitch) * lag;
      const float hs = glm::length(glm::vec2(P.vel.x, P.vel.z)), amp = std::min(1.f, hs / 4.f);
      const float bobY = std::sin(P.bob * 6.2832f) * .035f * amp + std::fabs(std::sin(P.bob * 3.1416f)) * .02f * amp, bobX = std::sin(P.bob * 3.1416f) * .03f * amp;
      P.roll += ((std::sin(P.bob * 3.1416f) * .03f * amp + (P.yaw - P.camYaw) * .6f) - P.roll) * std::min(1.f, dt * 8); P.shake = std::max(0.f, P.shake - dt);
      const float sh = P.shake * P.shake, sx = (std::sin(t * 61) + std::sin(t * 37)) * .012f * sh, sy = (std::sin(t * 53) + std::sin(t * 29)) * .012f * sh;
      const float h = 1.42f - P.crouchK * .55f; const glm::vec3 rt(std::cos(P.camYaw), 0, -std::sin(P.camYaw));
      eye = P.pos + glm::vec3(0, h + bobY, 0) + rt * bobX; const float cp = std::cos(P.camPitch + sy);
      fwd = glm::normalize(glm::vec3(-std::sin(P.camYaw + sx) * cp, std::sin(P.camPitch + sy), -std::cos(P.camYaw + sx) * cp));
      if (state == ST_TAPE || state == ST_PAUSE || state == ST_END) {} }
    // the escalator nearest (its drone)
    float escD = 99; { const float zs[4] = {-6, 6, -56, -44}; for (float z : zs) escD = std::min(escD, std::hypot(std::max(0.f, std::fabs(eye.x) - VX), eye.z - z)); if (std::fabs(eye.x) < VX) for (float z : zs) escD = std::min(escD, std::fabs(eye.z - z)); }
    eye_dbg = eye; fwd_dbg = fwd;
    snd.tick(dt, eye, fwd, escD, state == ST_PLAY || state == ST_TAPE || state == ST_PAUSE);
    mall.tick(t, dt, eye);

    // ---------------------------------------------------------------- the frame
    pge::Frame F; F.time = t; F.eye = eye;
    pge::WorldSettings& W = F.world;
    W.sky = glm::vec3(.004f, .005f, .008f); W.skyLight = glm::vec3(.05f, .06f, .09f); W.groundLight = glm::vec3(.012f, .011f, .01f); W.ambient = .045f; W.exposure = 1;
    F.fog = true; W.fog = true; W.fogColor = glm::vec3(.006f, .006f, .008f); W.fogDensity = .028f; W.fov = set.fov;
    W.ssr = set.quality > 0; W.ssrIntensity = 1; W.ssrMaxRoughness = .45f; W.ssgi = set.quality == 2 ? .6f : 0; W.volFog = set.quality > 0 ? .035f : 0; W.volFogHeight = 40; W.volFogScatter = .55f; W.volFogDistance = 60;
    W.shadowSoftness = 1.4f;
    if (std::getenv("TLR_NOVOL")) W.volFog = 0; if (std::getenv("TLR_NOSSR")) W.ssr = false; if (std::getenv("TLR_NOSSGI")) W.ssgi = 0;
    auto& pp = W.post; pp.vignette = .55f; pp.grain = .32f; pp.chromatic = .35f; pp.lensDistortion = .3f; pp.sharpen = .22f; pp.autoExposure = 1; pp.exposureComp = 0; pp.exposureMin = -2.5f; pp.exposureMax = .6f; pp.adaptSpeed = 1.1f;
    pp.motionBlur = set.motionBlur ? .35f : 0; pp.tonemapper = 1; pp.saturation = .82f; pp.contrast = 1.1f; pp.temperature = -.1f; pp.bloom = .45f;
    if (mall.flickerAll > 0 && state == ST_PLAY) { pp.vhs = .5f * mall.flickerAll; pp.chromatic = .35f + mall.flickerAll * .5f; }
    if (P.hp < 35 && state == ST_PLAY) pp.saturation = .45f;
    if (std::getenv("TLR_NOFOG")) F.fog = false; if (std::getenv("TLR_NOAA")) R.quality.aa = pge::Renderer::AA_OFF; if (std::getenv("TLR_UNLIT")) F.viewMode = pge::VM_Unlit;
    if (std::getenv("TLR_NOBLOOM")) pp.bloom = 0; if (std::getenv("TLR_NOAE")) pp.autoExposure = 0; if (std::getenv("TLR_NOPOST")) W.post = pge::PostProcess();
    // the moon through the skylight (blue, soft, its shadows on the atrium floor)
    { pge::LightItem moon; moon.type = 0; moon.dir = glm::normalize(glm::vec3(-.35f, -1, .25f)); moon.color = glm::vec3(.55f, .65f, 1); moon.intensity = .17f; moon.shadows = true; if (!std::getenv("TLR_NOMOON")) F.lights.push_back(moon); }
    // the flashlight: mounted on the body camera's side, follows where you look a touch late
    const bool flashOn = P.flash && (state == ST_PLAY || state == ST_TAPE || state == ST_PAUSE);
    if (flashOn) { P.lightDir += (fwd - P.lightDir) * std::min(1.f, dt * 18); P.lightDir = glm::normalize(P.lightDir);
      float k = 1; if (P.batt < .15f) k = (std::sin(t * 37) * std::sin(t * 11.3f) > .3f) ? .25f : .9f; if (mall.flickerAll > 0 && std::fmod(t * 19, 1.f) < .3f) k *= .1f;
      const glm::vec3 rt(std::cos(P.camYaw), 0, -std::sin(P.camYaw));
      // a real torch: a hot narrow beam (its shadows) inside a dim wide spill
      pge::LightItem fl; fl.type = 2; fl.pos = std::getenv("TLR_LPOS") ? eye + fwd * (float)std::atof(std::getenv("TLR_LPOS")) : eye - fwd * .08f + rt * .06f - glm::vec3(0, .06f, 0); fl.dir = P.lightDir; fl.color = glm::vec3(1, .94f, .84f); fl.intensity = 11 * k * (.55f + .45f * P.batt); fl.range = 30;
      fl.cosOuter = std::cos(glm::radians(17.f)); fl.radius = .05f; fl.shadows = !std::getenv("TLR_NOFLSH"); if (!std::getenv("TLR_NOBEAM")) F.lights.push_back(fl);
      pge::LightItem sp = fl; sp.intensity = 2.6f * k * (.55f + .45f * P.batt); sp.cosOuter = std::cos(glm::radians(48.f)); sp.range = 16; sp.shadows = false; if (!std::getenv("TLR_NOSPILL")) F.lights.push_back(sp); }
    if (!std::getenv("TLR_NOLAMPS")) mall.lights(F, eye, flashOn ? 6 : 8);
    mall.draw(F, eye, fwd);
    pge::Camera cam; cam.pos = eye; cam.view = glm::lookAt(eye, eye + fwd, glm::vec3(std::sin(P.roll) * (state == ST_PLAY ? 1.f : 0.f), 1, 0)); cam.proj = glm::perspective(glm::radians(set.fov * .78f), aspect, .05f, 400.f);
    static State lastState = ST_BOOT; cam.cut = lastState != state && (state == ST_PLAY || lastState == ST_MENU || state == ST_MENU); lastState = state;
    if ((state == ST_BOOT && stT < 4.2f) || state == ST_INTRO || ((state == ST_END || state == ST_DEMOEND) && stT > 1.5f)) { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, dw, dh); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); }
    else R.render(F, cam, dw, dh);

    // ---------------------------------------------------------------- the screen
    pge::beginFrame();
    { ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetForegroundDrawList(); const ImVec2 S = io.DisplaySize; const float K = std::max(.6f, S.y / 900.f); const ImVec2 M = ImGui::GetMousePos();
      auto button = [&](ImVec2 a, ImVec2 b, const std::string& label, bool sel) { const bool hv = M.x >= a.x && M.x < b.x && M.y >= a.y && M.y < b.y && !locked;
        if (hv || sel) { dl->AddRectFilled(a, b, rgba(255, 255, 255, hv ? 28 : 16)); dl->AddRectFilled(a, {a.x + 3 * K, b.y}, rgba(220, 30, 40)); }
        text(dl, fontBody(), 24 * K, {b.x - 18 * K, (a.y + b.y) / 2 - 15 * K}, (hv || sel) ? rgba(255, 255, 255) : rgba(200, 200, 200), label, 1); return hv && click; };
      auto chips = [&](ImVec2 a, float w, const std::vector<std::string>& o, int cur) { int out = cur; const float bw = (w - (o.size() - 1) * 8 * K) / o.size();
        for (size_t i = 0; i < o.size(); i++) { const ImVec2 p(a.x + w - (i + 1) * bw - i * 8 * K, a.y), q(p.x + bw, a.y + 40 * K); const bool hv = M.x >= p.x && M.x < q.x && M.y >= p.y && M.y < q.y;
          dl->AddRectFilled(p, q, (int)i == cur ? rgba(220, 30, 40, 200) : rgba(255, 255, 255, hv ? 30 : 14)); text(dl, fontBody(), 20 * K, {(p.x + q.x) / 2, p.y + 8 * K}, rgba(240, 240, 240), o[i], .5f, false);
          if (hv && click) out = (int)i; } return out; };
      auto slider = [&](ImVec2 a, float w, float& v, float lo, float hi) { const ImVec2 b(a.x + w, a.y + 8 * K); dl->AddRectFilled(a, b, rgba(255, 255, 255, 30)); const float k = (v - lo) / (hi - lo);
        dl->AddRectFilled(a, {a.x + w * k, b.y}, rgba(220, 30, 40)); dl->AddCircleFilled({a.x + w * k, a.y + 4 * K}, 9 * K, rgba(240, 240, 240));
        if (ImGui::IsMouseDown(0) && M.y > a.y - 14 * K && M.y < b.y + 14 * K && M.x >= a.x - 10 && M.x <= b.x + 10) { v = lo + glm::clamp((M.x - a.x) / w, 0.f, 1.f) * (hi - lo); return true; } return false; };
      auto settingsPanel = [&]() {   // graphics, look, sound
        const float w = 620 * K, x0 = S.x / 2 - w / 2, x1 = x0 + w; float y = S.y * .2f; dl->AddRectFilled({x0 - 30 * K, y - 70 * K}, {x1 + 30 * K, y + 520 * K}, rgba(0, 0, 0, 200));
        text(dl, fontTitle(), 44 * K, {S.x / 2, y - 62 * K}, rgba(240, 240, 240), "الإعدادات", .5f);
        auto row = [&](const std::string& n) { text(dl, fontBody(), 21 * K, {x1, y}, rgba(220, 220, 220), n, 1); y += 34 * K; };
        row("الرسومات"); { const int q = chips({x0, y}, w, {"منخفضة", "متوسطة", "عالية"}, set.quality); if (q != set.quality) { set.quality = q; R.applyPreset(q); saveSettings(set); } y += 56 * K; }
        row("حساسية الماوس"); if (slider({x0, y + 10 * K}, w, set.sens, .2f, 3.f)) saveSettings(set); y += 44 * K;
        row("زاوية الكاميرا"); if (slider({x0, y + 10 * K}, w, set.fov, 70, 110)) saveSettings(set); y += 44 * K;
        row("الصوت"); if (slider({x0, y + 10 * K}, w, set.volume, 0, 1)) { snd.volume(set.volume); saveSettings(set); } y += 44 * K;
        row("ضبابية الحركة"); { const int q = chips({x0, y}, w, {"تشتغل", "طافية"}, set.motionBlur ? 0 : 1); if ((q == 0) != set.motionBlur) { set.motionBlur = q == 0; saveSettings(set); } y += 56 * K; }
        if (button({x0, y}, {x1, y + 48 * K}, "رجوع", false) || escPress) { setOpen = 0; snd.uiMove(); } };
      // the body camera's overlay: REC, the unit, the clock, the battery, the tapes
      auto overlay = [&](bool rec) {
        const float m = 34 * K; ImFont* mono = fontMono(); const float fs = 30 * K;
        if (rec) { if (std::fmod(t, 1.2f) < .7f) dl->AddCircleFilled({m + 10 * K, m + 16 * K}, 9 * K, rgba(235, 25, 30)); text(dl, mono, fs, {m + 26 * K, m}, rgba(240, 240, 240), "REC"); }
        const int sec = (int)clockSec; char b[96]; std::snprintf(b, sizeof b, "1999-11-03  %02d:%02d:%02d", (sec / 3600) % 24, (sec / 60) % 60, sec % 60);
        text(dl, mono, fs, {S.x - m, m}, rgba(240, 240, 240), b, 1); text(dl, mono, 22 * K, {S.x - m, m + 30 * K}, rgba(220, 220, 220), "SECURICAM BODY-2  X81044  MEGA MALL SEC.07", 1);
        // the flashlight's battery, the tapes, health as words (FINE · CAUTION · DANGER)
        const ImVec2 bp(m, S.y - m - 26 * K); dl->AddRect(bp, {bp.x + 56 * K, bp.y + 24 * K}, rgba(230, 230, 230), 2, 0, 2 * K); dl->AddRectFilled({bp.x + 56 * K, bp.y + 7 * K}, {bp.x + 61 * K, bp.y + 17 * K}, rgba(230, 230, 230));
        for (int i = 0; i < 4; i++) if (P.batt > i * .25f + .02f) dl->AddRectFilled({bp.x + 4 * K + i * 13 * K, bp.y + 4 * K}, {bp.x + 15 * K + i * 13 * K, bp.y + 20 * K}, P.batt < .25f ? rgba(235, 60, 40) : rgba(230, 230, 230));
        text(dl, mono, 24 * K, {bp.x + 72 * K, bp.y - 2 * K}, rgba(230, 230, 230), P.flash ? "LIGHT ON" : "LIGHT OFF");
        std::snprintf(b, sizeof b, demo ? "TAPES %d/2  DEMO" : "TAPES %d/5", P.tapes); text(dl, mono, fs, {S.x - m, S.y - m - 30 * K}, rgba(240, 240, 240), b, 1);
        const char* hs = P.hp > 66 ? "FINE" : P.hp > 33 ? "CAUTION" : "DANGER"; text(dl, mono, 24 * K, {S.x - m, S.y - m - 60 * K}, P.hp > 66 ? rgba(120, 230, 140) : P.hp > 33 ? rgba(240, 200, 60) : rgba(240, 60, 50), hs, 1);
        if (P.stam < .98f) { const float w = 120 * K; dl->AddRectFilled({S.x / 2 - w / 2, S.y - m - 6 * K}, {S.x / 2 + w / 2, S.y - m}, rgba(255, 255, 255, 40)); dl->AddRectFilled({S.x / 2 - w / 2, S.y - m - 6 * K}, {S.x / 2 - w / 2 + w * P.stam, S.y - m}, rgba(240, 240, 240, 160)); } };
      if (state == ST_BOOT) {   // black: FALCON, PREMIUM GAMES, PREMIUM ENGINE, then the game's name
        const float a = glm::clamp(std::min(stT / .8f, (4.2f - stT) / .8f), 0.f, 1.f);
        if (stT < 4.2f) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0)); text(dl, fontTitle(), 64 * K, {S.x / 2, S.y * .4f}, rgba(255, 255, 255, (int)(255 * a)), "PREMIUM GAMES", .5f, false);
          text(dl, fontMono(), 30 * K, {S.x / 2, S.y * .4f + 80 * K}, rgba(200, 200, 200, (int)(200 * a)), "PREMIUM ENGINE 1  ·  FALCON", .5f, false); }
        else { const float b2 = glm::clamp((stT - 4.2f) / 1.2f, 0.f, 1.f); dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, (int)(255 * (1 - b2)))); } }
      if (state == ST_MENU) {
        if (!setOpen) {
          const float x1 = S.x - 90 * K; text(dl, fontTitle(), 110 * K, {x1, S.y * .16f}, rgba(240, 240, 240), "التسجيل الأخير", 1);
          text(dl, fontMono(), 40 * K, {x1, S.y * .16f + 130 * K}, rgba(220, 40, 45), "THE LAST RECORDING", 1);
          const char* items[3] = {"ابدأ التسجيل", "الإعدادات", "الخروج"}; if (upPress) { menuSel = (menuSel + 2) % 3; snd.uiMove(); } if (downPress) { menuSel = (menuSel + 1) % 3; snd.uiMove(); }
          for (int i = 0; i < 3; i++) { const float y = S.y * .5f + i * 62 * K; const bool hit = button({x1 - 380 * K, y}, {x1, y + 52 * K}, items[i], menuSel == i);
            if (hit || (enterPress && menuSel == i)) { snd.uiMove(); if (i == 0) newGame(); else if (i == 1) setOpen = 1; else running = false; } }
          text(dl, fontMono(), 22 * K, {34 * K, S.y - 52 * K}, rgba(170, 170, 170), std::string("v") + TLR_VERSION + (demo ? "  ·  DEMO" : "") + "  ·  PREMIUM ENGINE", 0); }
        else settingsPanel(); }
      if (state == ST_INTRO) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0));
        const size_t n = (size_t)(stT * 30); paragraph(dl, fontBody(), 26 * K, {S.x / 2 + 420 * K, S.y * .2f}, 840 * K, rgba(225, 225, 225), INTRO, n);
        if (n >= letters(INTRO)) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .86f}, rgba(220, 40, 45, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  ابدأ", .5f); }
      if (state == ST_PLAY || state == ST_PAUSE) { overlay(true);
        // what you can take, in front of you
        if (state == ST_PLAY) { int best = -1; float bd = 2.1f; const glm::vec3 fw(-std::sin(P.yaw), 0, -std::cos(P.yaw));
          for (int i = 0; i < (int)mall.pickups.size(); i++) { const Pickup& p = mall.pickups[i]; if (p.taken) continue; const glm::vec3 d = p.pos - (P.pos + glm::vec3(0, .9f, 0)); const float dist = glm::length(d); if (dist < bd && glm::dot(glm::normalize(glm::vec3(d.x, 0, d.z)), fw) > .2f) { bd = dist; best = i; } }
          if (best >= 0) { static const char* N[4] = {"خذ الشريط", "خذ البطارية", "خذ الذخيرة", "خذ الإسعافات"}; text(dl, fontBody(), 24 * K, {S.x / 2, S.y * .62f}, rgba(240, 240, 240), std::string("[E]  ") + N[mall.pickups[best].type], .5f); } }
        if (toastT > 0) { toastT -= dt; text(dl, fontBody(), 24 * K, {S.x / 2, S.y * .74f}, rgba(240, 240, 240, (int)(255 * std::min(1.f, toastT))), toast, .5f); }
        if (state == ST_PAUSE) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, 150));
          if (!setOpen) { text(dl, fontTitle(), 60 * K, {S.x / 2, S.y * .24f}, rgba(240, 240, 240), "إيقاف التسجيل مؤقتاً", .5f);
            const char* items[3] = {"كمّل", "الإعدادات", "القائمة الرئيسية"}; if (upPress) pauseSel = (pauseSel + 2) % 3; if (downPress) pauseSel = (pauseSel + 1) % 3;
            for (int i = 0; i < 3; i++) { const float y = S.y * .42f + i * 62 * K; if (button({S.x / 2 - 200 * K, y}, {S.x / 2 + 200 * K, y + 52 * K}, items[i], pauseSel == i) || (enterPress && pauseSel == i)) {
                snd.uiMove(); if (i == 0) { state = ST_PLAY; lockMouse(true); } else if (i == 1) setOpen = 1; else { state = ST_MENU; stT = 0; snd.tapeStop(); } } } }
          else settingsPanel(); } }
      if (state == ST_TAPE && tapeShown >= 0) {   // the tape plays: its time code, its title, the words as they come
        const Tape& tp = TAPES[tapeShown]; dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, 225));
        for (int i = 0; i < 3; i++) { const float y = std::fmod(t * 90 + i * 260, S.y); dl->AddRectFilled({0, y}, {S.x, y + 3 * K}, rgba(255, 255, 255, 10)); }
        text(dl, fontMono(), 34 * K, {S.x / 2 + 420 * K, S.y * .16f}, rgba(235, 30, 35), std::string("PLAY  ·  ") + tp.head, 1);
        text(dl, fontTitle(), 50 * K, {S.x / 2 + 420 * K, S.y * .16f + 52 * K}, rgba(240, 240, 240), tp.title, 1);
        paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 420 * K, S.y * .16f + 140 * K}, 840 * K, rgba(225, 225, 225), tp.body, (size_t)(stT * 38));
        if (stT * 38 >= letters(tp.body)) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .86f}, rgba(220, 220, 220, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  STOP", .5f); }
      if (state == ST_END) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, (int)(255 * std::min(1.f, stT / 1.5f))));
        if (stT > 1.2f) { text(dl, fontMono(), 34 * K, {S.x / 2 + 420 * K, S.y * .18f}, rgba(235, 30, 35), "STOP · 05:58:12 AM", 1); text(dl, fontTitle(), 52 * K, {S.x / 2 + 420 * K, S.y * .18f + 52 * K}, rgba(240, 240, 240), "نهاية الشريط", 1);
          paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 420 * K, S.y * .18f + 140 * K}, 840 * K, rgba(225, 225, 225), "طلعت. الشمس كانت طالعة، والمول ساكت.\nفرّغت الشريط على الكمبيوتر عشان أشوف اللي صوّرته.\nآخر ثلاث دقايق… الكاميرا ما كانت بإيدي.\nكانت تصوّرني من فوق.\n\n— انتهى التسجيل —", (size_t)((stT - 1.2f) * 30)); } }
      if (state == ST_DEMOEND) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, (int)(255 * std::min(1.f, stT / 1.5f))));
        if (stT > 1.2f) { text(dl, fontMono(), 34 * K, {S.x / 2 + 420 * K, S.y * .2f}, rgba(235, 30, 35), "STOP · DEMO", 1); text(dl, fontTitle(), 52 * K, {S.x / 2 + 420 * K, S.y * .2f + 52 * K}, rgba(240, 240, 240), "نهاية الديمو", 1);
          paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 420 * K, S.y * .2f + 140 * K}, 840 * K, rgba(225, 225, 225), "لقيت شريطين من خمسة.\nالثلاثة الباقية، والصفّارة، والبوابة الجنوبية… في اللعبة كاملة.\n\nاشترِ «التسجيل الأخير» من Premium Games وكمّل التسجيل.", (size_t)((stT - 1.2f) * 30));
          if (stT > 3) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .86f}, rgba(220, 220, 220, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  القائمة الرئيسية", .5f); } }
      if (!drive.empty() && std::getenv("TLR_FPS")) { char b[64]; std::snprintf(b, sizeof b, "%.0f fps", fps); text(dl, fontMono(), 20 * K, {10, 10}, rgba(255, 255, 0), b); } }
    pge::endFrame(AW, dshot); dshot.clear();
  }
  return 0;
}
