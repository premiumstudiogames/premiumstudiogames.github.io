// PremiumEnginePlayer: runs a packaged game. A packaged game is this program (renamed to the game's name)
// next to game.pge.json and the assets folder.
#include "app.h"
#include "game.h"
#include "profiler.h"
#include "gl.h"
#include "log.h"
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_opengl3.h>
#include <filesystem>
#include <cstring>
#include <fstream>
#include <nlohmann/json.hpp>

using namespace pge;

int main(int argc, char** argv) {
  std::string file = exeDir() + "/game.pge.json";
  for (int i = 1; i < argc; i++) if (std::strcmp(argv[i], "--game") == 0 && i + 1 < argc) file = argv[++i];
  bool windowed = false; for (int i = 1; i < argc; i++) if (std::strcmp(argv[i], "--windowed") == 0) windowed = true;
  std::string selftest; for (int i = 1; i + 1 < argc; i++) if (std::strcmp(argv[i], "--selftest") == 0) { selftest = argv[i + 1]; windowed = true; }   // CI check
  // --drive FILE: a test script, one command a line, run frame by frame (keys, mouse, JS in the game's scripts, screenshots);
  // results in FILE's folder: drive-log.txt and the screenshots. See driveStep below.
  std::string drive; for (int i = 1; i + 1 < argc; i++) if (std::strcmp(argv[i], "--drive") == 0) { drive = argv[i + 1]; windowed = true; }
  Project P; std::string err; g_quietErrors = !selftest.empty();
  // CI: where it got to, written as it goes (a stop shows the last step)
  auto progress = [&](const std::string& st) { if (selftest.empty()) return; if (FILE* f = std::fopen((selftest + "/player-progress.txt").c_str(), "a")) { std::fprintf(f, "[%u ms] %s\n", SDL_GetTicks(), st.c_str()); std::fclose(f); } };
  progress("start");
  // --size 640x360: the window's size; --low: the lightest settings (a computer without a graphics card)
  int winW = 1280, winH = 720; bool low = false; for (int i = 1; i < argc; i++) { if (std::strcmp(argv[i], "--low") == 0) low = true;
    if (std::strcmp(argv[i], "--size") == 0 && i + 1 < argc) { int a = 0, b = 0; if (std::sscanf(argv[i + 1], "%dx%d", &a, &b) == 2 && a >= 160 && b >= 90) { winW = a; winH = b; } } }
  AppWindow W; if (!openWindow(W, "Premium Engine 1", winW, winH, false, false)) { progress("no window / OpenGL"); return 1; }
  { auto gs = (const unsigned char* (*)(unsigned))SDL_GL_GetProcAddress("glGetString"); progress(std::string("window, OpenGL ") + (gs && gs(0x1F02) ? (const char*)gs(0x1F02) : "?") + " " + (gs && gs(0x1F01) ? (const char*)gs(0x1F01) : "")); }
  if (!loadProjectFile(file, P, &err)) {
    showError("Premium Engine 1", "This game's data is missing or damaged.\n\n" + err, W.win); closeWindow(W); return 1; }
  SDL_SetWindowTitle(W.win, P.name.c_str());
  if (!windowed) SDL_SetWindowFullscreen(W.win, SDL_WINDOW_FULLSCREEN_DESKTOP);
  Renderer R; R.init(); progress("renderer ready");
  // the console version: console.json next to the game (made by Package > Console), or Premium Games' console mode.
  // Full screen, no mouse pointer, controller first (menus, the on-screen keyboard), its own picture settings
  bool console = false; { const char* e = std::getenv("PREMIUM_CONSOLE"); console = e && std::string(e) == "1"; }
  nlohmann::json cj = nlohmann::json::object();
  { std::ifstream in(std::filesystem::u8path(exeDir() + "/console.json")); if (in) { try { in >> cj; console = console || cj.value("console", false); } catch (...) {} } }
  if (console) {
#ifdef _WIN32
    _putenv_s("PREMIUM_CONSOLE", "1");
#else
    setenv("PREMIUM_CONSOLE", "1", 1);
#endif
    if (cj.contains("quality") && cj["quality"].is_object()) { auto& q = cj["quality"]; if (q.contains("preset") && q["preset"].is_string()) { std::string ps = q["preset"]; R.applyPreset(ps == "low" ? 0 : ps == "high" ? 2 : 1); } R.quality.msaa = q.value("msaa", R.quality.msaa); R.quality.ssao = q.value("ssao", R.quality.ssao);
      R.quality.bloom = q.value("bloom", R.quality.bloom); R.quality.shadowDistance = q.value("shadowDistance", R.quality.shadowDistance); }
    if (!windowed) SDL_ShowCursor(SDL_DISABLE);
  }
  R.quality.aa = Renderer::aaFromName(P.antiAliasing, Renderer::AA_MSAA);   // Project Settings > Rendering
  if (console && cj.contains("quality") && cj["quality"].is_object() && cj["quality"].contains("aa") && cj["quality"]["aa"].is_string()) R.quality.aa = Renderer::aaFromName(cj["quality"]["aa"].get<std::string>(), R.quality.aa);
  if (low) { R.quality.aa = Renderer::AA_OFF; R.quality.msaa = 0; R.quality.ssao = false; R.quality.bloom = false; R.quality.shadowDistance = 40; R.quality.softShadows = false; R.quality.contactShadows = false; R.quality.volumetric = false; R.quality.atmoSky = false; }
  ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   // the pause menu works with a controller
  Game G(P, P.startLevel); G.setConsole(console); progress("starting the game"); if (!G.start()) { showError(P.name, "The start level could not be loaded.", W.win); closeWindow(W); return 1; }
  bool running = true, paused = false, focused = true; Uint64 last = SDL_GetPerformanceCounter(); size_t seenLog = 0; std::string lastError; double errorUntil = 0;
  auto lock = [&](bool on) { SDL_SetRelativeMouseMode(on && G.wantsMouseLock() ? SDL_TRUE : SDL_FALSE); };
  auto toggleFull = [&]() { bool full = SDL_GetWindowFlags(W.win) & SDL_WINDOW_FULLSCREEN_DESKTOP; SDL_SetWindowFullscreen(W.win, full ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); };
  if (selftest.empty()) lock(true);
  int frame = 0; glm::vec3 startPos(0); bool finishSelftest = false;
  // the test driver
  std::vector<std::string> dcmd; size_t dpc = 0; int dwait = 0, duntil = 0; std::string dshot, ddir; FILE* dlog = nullptr; std::vector<std::pair<int, SDL_Event>> dlater;
  if (!drive.empty()) { std::ifstream in(std::filesystem::u8path(drive)); std::string l; while (std::getline(in, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty() && l[0] != '#') dcmd.push_back(l); }
    ddir = std::filesystem::u8path(drive).parent_path().u8string(); if (ddir.empty()) ddir = "."; dlog = std::fopen((ddir + "/drive-log.txt").c_str(), "w"); }
  auto dprint = [&](const std::string& s) { if (dlog) { std::fprintf(dlog, "[%d] %s\n", frame, s.c_str()); std::fflush(dlog); } };
  auto dpush = [&](SDL_Event e, int delay = 0) { if (delay) dlater.push_back({frame + delay, e}); else SDL_PushEvent(&e); };
  auto driveStep = [&]() {
    for (auto it = dlater.begin(); it != dlater.end();) { if (it->first <= frame) { SDL_PushEvent(&it->second); it = dlater.erase(it); } else ++it; }
    if (dwait > 0) { dwait--; return; }
    while (dpc < dcmd.size()) {
      std::string l = dcmd[dpc]; std::string op = l.substr(0, l.find(' ')), arg = l.find(' ') == std::string::npos ? "" : l.substr(l.find(' ') + 1);
      if (op == "until") {   // until EXPR [frames]: each frame until the JS is true
        size_t sp = arg.rfind(" ~"); int mx = 3600; std::string ex = arg; if (sp != std::string::npos) { mx = std::atoi(arg.c_str() + sp + 2); ex = arg.substr(0, sp); }
        std::string r = G.evalScript(ex); if (r == "true") { dprint("until ok: " + ex); duntil = 0; dpc++; continue; }
        if (++duntil > mx) { dprint("until TIMEOUT: " + ex + " -> " + r); duntil = 0; dpc++; continue; } return; }
      dpc++;
      if (op == "wait") { dwait = std::max(0, std::atoi(arg.c_str()) - 1); return; }
      else if (op == "js") dprint("js " + arg.substr(0, 200) + " -> " + G.evalScript(arg));
      else if (op == "in") { std::string sc = arg.substr(0, arg.find(' ')), ex = arg.substr(arg.find(' ') + 1); dprint("in " + ex.substr(0, 200) + " -> " + G.evalScript("__in[" + nlohmann::json(sc).dump() + "](" + nlohmann::json(ex).dump() + ")")); }
      else if (op == "key") { std::string k = arg.substr(0, arg.find(' ')), how = arg.find(' ') == std::string::npos ? "tap" : arg.substr(arg.find(' ') + 1);
        SDL_Event e{}; e.key.keysym.scancode = SDL_GetScancodeFromName(k.c_str()); e.key.keysym.sym = SDL_GetKeyFromScancode(e.key.keysym.scancode);
        if (e.key.keysym.scancode == SDL_SCANCODE_UNKNOWN) dprint("unknown key " + k);
        if (how != "up") { e.type = SDL_KEYDOWN; e.key.state = SDL_PRESSED; dpush(e); } if (how != "down") { e.type = SDL_KEYUP; e.key.state = SDL_RELEASED; dpush(e, how == "tap" ? 3 : 0); } }
      else if (op == "text") { SDL_Event e{}; e.type = SDL_TEXTINPUT; std::snprintf(e.text.text, sizeof e.text.text, "%s", arg.c_str()); dpush(e); }
      else if (op == "mouse" || op == "click" || op == "rclick" || op == "mdown" || op == "mup") {   // positions in window points
        float x = 0, y = 0; std::sscanf(arg.c_str(), "%f %f", &x, &y); SDL_WarpMouseInWindow(W.win, (int)x, (int)y);
        SDL_Event m{}; m.type = SDL_MOUSEMOTION; m.motion.x = (int)x; m.motion.y = (int)y; dpush(m);
        Uint8 bt = op == "rclick" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT; if (arg.find("right") != std::string::npos) bt = SDL_BUTTON_RIGHT;
        SDL_Event b{}; b.button.button = bt; b.button.x = (int)x; b.button.y = (int)y; b.button.clicks = 1;
        if (op != "mouse" && op != "mup") { b.type = SDL_MOUSEBUTTONDOWN; b.button.state = SDL_PRESSED; dpush(b, 1); }
        if (op == "click" || op == "rclick" || op == "mup") { b.type = SDL_MOUSEBUTTONUP; b.button.state = SDL_RELEASED; dpush(b, op == "mup" ? 1 : 4); } }
      else if (op == "look") { float dx = 0, dy = 0; std::sscanf(arg.c_str(), "%f %f", &dx, &dy); SDL_Event m{}; m.type = SDL_MOUSEMOTION; m.motion.xrel = (int)dx; m.motion.yrel = (int)dy; dpush(m); }
      else if (op == "wheel") { SDL_Event m{}; m.type = SDL_MOUSEWHEEL; m.wheel.y = std::atoi(arg.c_str()); dpush(m); }
      else if (op == "shot") { dshot = ddir + "/" + arg + ".bmp"; return; }
      else if (op == "log") dprint(arg);
      else if (op == "quit") { running = false; return; }
      else dprint("unknown command: " + l);
    }
    if (dpc >= dcmd.size()) { dprint("end"); running = false; }
  };
  prof::setEnabled(true);   // debug.stat overlays read it
  while (running) {
    prof::beginFrame();
    if (!drive.empty() && !G.loading()) { frame++; driveStep(); }
    else if (!drive.empty()) { frame++; if (frame % 120 == 0) dprint("loading"); if (frame < 36000) driveStep(); }
    if (!selftest.empty()) {   // walk forward for a second, then check the player moved and save a screenshot
      auto key = [&](Uint32 t) { SDL_Event k{}; k.type = t; k.key.keysym.scancode = SDL_SCANCODE_W; G.event(k); };
      { static Uint32 lastWait = 0; if (G.loading() && SDL_GetTicks() - lastWait > 2000) { lastWait = SDL_GetTicks(); progress("loading"); } }
      if (!G.loading() || SDL_GetTicks() > 120000) {   // a block world is built first
        frame++;
        if (frame == 30) { startPos = G.playerPos(); key(SDL_KEYDOWN); } if (frame == 90) key(SDL_KEYUP);
        if (frame == 120) finishSelftest = true;
        if (frame % 20 == 1) progress("frame " + std::to_string(frame));
      }
    }
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      ImGui_ImplSDL2_ProcessEvent(&e);
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) { focused = false; G.releaseInput(); if (!paused) { paused = true; lock(false); } }
      else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) focused = true;
      // Escape: the engine's pause menu, unless the game's own menus use it (ui.escape = true; the pause menu is then the game's)
      else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE && !e.key.repeat && (paused || !G.ownsEscape())) { paused = !paused; G.releaseInput(); lock(!paused); }
      // the controller's Start: the pause menu (unless the game has its own), B closes it
      else if (e.type == SDL_CONTROLLERBUTTONDOWN && ((e.cbutton.button == SDL_CONTROLLER_BUTTON_START && (paused || !G.ownsEscape())) || (paused && e.cbutton.button == SDL_CONTROLLER_BUTTON_B))) { paused = !paused; G.releaseInput(); lock(!paused); if (paused) ImGui::SetWindowFocus("Paused"); }
      else if (e.type == SDL_KEYDOWN && !e.key.repeat && (e.key.keysym.sym == SDLK_F11 || (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT)))) toggleFull();
      else if (!paused) { if (e.type == SDL_MOUSEBUTTONDOWN && !SDL_GetRelativeMouseMode()) lock(true); G.event(e); }
    }
    Uint64 now = SDL_GetPerformanceCounter(); float dt = (float)((now - last) / (double)SDL_GetPerformanceFrequency()); last = now;
    if (!selftest.empty() || !drive.empty()) dt = 1.f / 60;
    if (!paused) G.update(dt); else G.netPump();   // playing together goes on behind the pause menu
    { static int qv = 0; int v; const std::string& q = G.quality(v); if (v != qv) { qv = v; nlohmann::json j = nlohmann::json::parse(q, nullptr, false);   // world.setQuality (the game's settings)
        if (j.is_object() && j.contains("aa") && j["aa"].is_string()) R.quality.aa = Renderer::aaFromName(j["aa"].get<std::string>(), R.quality.aa);
        if (j.is_object() && j.contains("preset") && j["preset"].is_string()) { std::string ps = j["preset"]; R.applyPreset(ps == "low" ? 0 : ps == "high" ? 2 : 1); }
        if (j.is_object()) { R.quality.msaa = j.value("msaa", R.quality.msaa); R.quality.ssao = j.value("ssao", R.quality.ssao); R.quality.bloom = j.value("bloom", R.quality.bloom); R.quality.shadowDistance = j.value("shadowDistance", R.quality.shadowDistance);
          R.quality.softShadows = j.value("softShadows", R.quality.softShadows); R.quality.contactShadows = j.value("contactShadows", R.quality.contactShadows); R.quality.volumetric = j.value("volumetric", R.quality.volumetric);
          R.quality.ssr = j.value("ssr", R.quality.ssr); R.quality.ssgi = j.value("ssgi", R.quality.ssgi); } } }
    G.pauseSound(paused);   // the pause menu (or another window in front) stops the game's sounds where they are
    // the game's menus free the mouse while they are open, and take it back when they close
    if (selftest.empty() && drive.empty()) { bool want = !paused && focused && G.wantsMouseLock(); if (want != (bool)SDL_GetRelativeMouseMode()) {
        SDL_SetRelativeMouseMode(want ? SDL_TRUE : SDL_FALSE); if (!want) { int ww, wh; SDL_GetWindowSize(W.win, &ww, &wh); SDL_WarpMouseInWindow(W.win, ww / 2, wh / 2); } } }
    auto& L = logLines(); if (seenLog > L.size()) seenLog = L.size(); for (; seenLog < L.size(); seenLog++) if (L[seenLog].kind == LogKind::Error) { lastError = L[seenLog].text; errorUntil = SDL_GetTicks() / 1000.0 + 6; }
    int dw, dh; SDL_GL_GetDrawableSize(W.win, &dw, &dh);
    Frame F; Camera C; G.buildFrame(F, C, dh ? (float)dw / dh : 1.f); R.profileNext = true; R.profileGpu = (G.statMask() & 6) != 0; R.render(F, C, dw, dh, nullptr);
    beginFrame();
    ImGuiIO& io = ImGui::GetIO();
    G.drawHud(ImGui::GetBackgroundDrawList(), 0, 0, io.DisplaySize.x, io.DisplaySize.y);
    if (SDL_GetTicks() / 1000.0 < errorUntil) ImGui::GetForegroundDrawList()->AddText({12, io.DisplaySize.y - 28}, IM_COL32(255, 110, 110, 255), lastError.c_str());
    if (paused) {
      ImGui::GetBackgroundDrawList()->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(0, 0, 0, 140));
      ImGui::SetNextWindowPos({io.DisplaySize.x / 2, io.DisplaySize.y / 2}, ImGuiCond_Always, {0.5f, 0.5f}); ImGui::SetNextWindowSize({300 * W.dpi, 0});
      ImGui::SetNextWindowFocus();
      ImGui::Begin("Paused", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);
      ImGui::TextUnformatted(P.name.c_str()); ImGui::Separator();
      ImVec2 bw(-1, 34 * W.dpi);
      if (ImGui::Button("Resume", bw)) { paused = false; lock(true); }
      if (ImGui::Button("Restart Level", bw)) { G.start(); paused = false; lock(true); }
      if (ImGui::Button((SDL_GetWindowFlags(W.win) & SDL_WINDOW_FULLSCREEN_DESKTOP) ? "Windowed (F11)" : "Full Screen (F11)", bw)) toggleFull();
      { const char* L[] = {"Anti-Aliasing: Off", "Anti-Aliasing: FXAA", "Anti-Aliasing: MSAA", "Anti-Aliasing: TAA"}; ImGui::SetNextItemWidth(-1);   // the player's own choice for this run
        if (ImGui::BeginCombo("##aa", L[std::clamp(R.quality.aa, 0, 3)])) { for (int i = 0; i < 4; i++) if (ImGui::Selectable(L[i], R.quality.aa == i)) R.quality.aa = i; ImGui::EndCombo(); } }
      if (ImGui::Button("Quit Game", bw)) running = false;
      ImGui::End();
    }
    if (finishSelftest) {   // screenshot of this frame (before it is shown), then the result
      ImGui::Render(); int w, h; SDL_GL_GetDrawableSize(W.win, &w, &h); glViewport(0, 0, w, h); ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
      saveScreenshotBMP(selftest + "/player.bmp", w, h);
      float moved = glm::length(G.playerPos() - startPos); int errors = 0; for (auto& l : logLines()) errors += l.kind == LogKind::Error;
      bool ok = moved > 1.0f && errors == 0 && glGetError() == GL_NO_ERROR;
      if (FILE* f = std::fopen((selftest + "/player-result.txt").c_str(), "w")) { std::fprintf(f, "%s\nmoved %.2f m, %d errors\n", ok ? "PASS" : "FAIL", moved, errors);
        for (auto& l : logLines()) std::fprintf(f, "%s\n", l.text.c_str()); std::fclose(f); }   // the Output Log, for finding what went wrong
      R.shutdown(); closeWindow(W); return ok ? 0 : 2;
    }
    endFrame(W, dshot); if (!dshot.empty()) { dprint("shot " + dshot); dshot.clear(); }
  }
  if (dlog) { for (auto& l : logLines()) std::fprintf(dlog, "LOG %s\n", l.text.c_str()); std::fclose(dlog); }
  // leaving the game from Premium Games: it says so first, keeps its window a moment while Premium Games fades the screen to
  // black over it, then closes (the black then fades away over the store)
  if (const char* ev = std::getenv("PREMIUM_GAMES_EVENTS"); ev && *ev) {
    if (FILE* o = std::fopen(ev, "ab")) { std::fputs("quit\n", o); std::fclose(o); }
    Uint32 t0 = SDL_GetTicks(); while (SDL_GetTicks() - t0 < 650) { SDL_PumpEvents(); SDL_Delay(15); } }
  R.shutdown(); closeWindow(W);
  return 0;
}
