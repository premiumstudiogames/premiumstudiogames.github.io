// Premium Engine editor entry point.
//   PremiumEngine [project.pge.json]
//   PremiumEngine --new <Blank|FirstPerson|ThirdPerson> <Name>
//   PremiumEngine --selftest <folder>   (CI: makes a project, plays it, packages it, saves a screenshot, exits 0 when all worked)
#include "editor.h"
#include <TextEditor.h>
#include "zipwrite.h"
#include "platform.h"
#include "log.h"
#include "gl.h"
#include "platform.h"
#include "project.h"
#include "assets.h"
#include "testmodel.h"
#include "director.h"
#include <imgui.h>
#include <SDL.h>
#include <cstring>
#include <cmath>
#include <glm/glm.hpp>
#include <fstream>
#include <filesystem>
#include <atomic>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#include <cstdlib>
// self-tests: if the editor stops moving for 60 s, where its main thread is (function, file, line) goes to stderr and the
// progress file, and it ends - a test machine has no one to look
static std::atomic<int> g_beat{0}; static std::string g_watchFile;
// how long a frame may take before the watchdog speaks: 60 s, or PGE_WATCHDOG_S (CI's software GL can take minutes for a first big shader)
static int g_watchS = [] { const char* e = std::getenv("PGE_WATCHDOG_S"); int v = e ? std::atoi(e) : 0; return v >= 10 ? v : 60; }();
static void watchdog(HANDLE mainThread) {
  int last = -1; int still = 0;
  while (true) { Sleep(1000); int b = g_beat.load(); if (b != last) { last = b; still = 0; continue; } if (++still < g_watchS) continue;
    SuspendThread(mainThread); CONTEXT c{}; c.ContextFlags = CONTEXT_FULL; GetThreadContext(mainThread, &c);
    HANDLE proc = GetCurrentProcess(); SymSetOptions(SYMOPT_LOAD_LINES | SYMOPT_UNDNAME); SymInitialize(proc, nullptr, TRUE);
    STACKFRAME64 f{}; f.AddrPC.Offset = c.Rip; f.AddrPC.Mode = AddrModeFlat; f.AddrFrame.Offset = c.Rbp; f.AddrFrame.Mode = AddrModeFlat; f.AddrStack.Offset = c.Rsp; f.AddrStack.Mode = AddrModeFlat;
    std::string out = "THE EDITOR STOPPED (no frame for " + std::to_string(g_watchS) + " s). Main thread:\n";
    for (int i = 0; i < 48 && StackWalk64(IMAGE_FILE_MACHINE_AMD64, proc, mainThread, &f, &c, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr); i++) {
      char buf[sizeof(SYMBOL_INFO) + 256]; SYMBOL_INFO* sym = (SYMBOL_INFO*)buf; sym->SizeOfStruct = sizeof(SYMBOL_INFO); sym->MaxNameLen = 255; DWORD64 d = 0;
      std::string name = SymFromAddr(proc, f.AddrPC.Offset, &d, sym) ? sym->Name : "?"; IMAGEHLP_LINE64 ln{}; ln.SizeOfStruct = sizeof ln; DWORD dl = 0;
      out += "  " + name + (SymGetLineFromAddr64(proc, f.AddrPC.Offset, &dl, &ln) ? std::string("  ") + ln.FileName + ":" + std::to_string(ln.LineNumber) : std::string()) + "\n"; }
    std::fprintf(stderr, "%s", out.c_str()); std::fflush(stderr); if (!g_watchFile.empty()) { std::ofstream o(std::filesystem::u8path(g_watchFile), std::ios::app); o << out; }
    TerminateProcess(proc, 3); }
}
#endif

int main(int argc, char** argv) {
  std::string selftest, ctest, bptest, mtest, uishot, dirshot, advshot; bool console = false;
  for (int i = 1; i + 1 < argc; i++) if (!std::strcmp(argv[i], "--uishot")) uishot = argv[i + 1];
  for (int i = 1; i + 1 < argc; i++) if (!std::strcmp(argv[i], "--dirshot")) dirshot = argv[i + 1];
  for (int i = 1; i + 1 < argc; i++) if (!std::strcmp(argv[i], "--advshot")) advshot = argv[i + 1];   // the Adventure template played   // pictures of the director's windows   // pictures of the Publish and Team windows (checking their look)
  for (int i = 1; i + 1 < argc; i++) { if (!std::strcmp(argv[i], "--selftest")) selftest = argv[i + 1]; if (!std::strcmp(argv[i], "--consoletest")) ctest = argv[i + 1]; if (!std::strcmp(argv[i], "--bptest")) bptest = argv[i + 1]; if (!std::strcmp(argv[i], "--modeltest")) mtest = argv[i + 1]; }
  if (!bptest.empty() || !mtest.empty()) selftest.clear();
#ifdef _WIN32
  if (!selftest.empty() || !bptest.empty() || !mtest.empty() || !ctest.empty()) {   // tests: a crash ends the program (no dialog waiting for a click on CI)
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    HANDLE me = nullptr; DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &me, 0, FALSE, DUPLICATE_SAME_ACCESS);
    g_watchFile = (!mtest.empty() ? mtest : !bptest.empty() ? bptest : !ctest.empty() ? ctest : selftest) + "/stopped.txt"; std::thread(watchdog, me).detach(); }
#endif
  if (!ctest.empty()) selftest.clear();
  // the console version (from Premium Games console mode): --console --home <the console's engine folder>
  for (int i = 1; i < argc; i++) { if (!std::strcmp(argv[i], "--console")) console = true; if (!std::strcmp(argv[i], "--home") && i + 1 < argc) pge::setDocumentsDir(argv[i + 1]); }
  pge::setConsoleSystem(console);
  pge::AppWindow W; pge::g_quietErrors = !selftest.empty();
  if (!pge::openWindow(W, "Premium Engine 1", 1600, 900, selftest.empty() && !console, true, console)) return 1;   // the console version fills the screen
  if (console) ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
  int code = 0;
  {
    pge::Editor ed(W); ed.console = console; ed.consolePreview = console; ed.init();
    if (!selftest.empty() || !bptest.empty() || !mtest.empty() || !ctest.empty()) { ed.homeOff = true; ed.wHome = false; }   // tests drive the editor themselves
    std::string newT, newN; for (int i = 1; i + 2 < argc; i++) if (!std::strcmp(argv[i], "--new")) { newT = argv[i + 1]; newN = argv[i + 2]; }   // from Premium Games: new project
    if (!newT.empty()) ed.queue("newProject:" + newT + ":" + newN);
    else for (int i = 1; i < argc && selftest.empty(); i++) { const char* prev = i > 1 ? argv[i - 1] : ""; if (argv[i][0] != '-' && std::strcmp(prev, "--home") && std::strcmp(prev, "--consoletest") && std::strcmp(prev, "--bptest") && std::strcmp(prev, "--modeltest") && std::strcmp(prev, "--uishot") && std::strcmp(prev, "--dirshot") && std::strcmp(prev, "--advshot")) { ed.openProjectFile(argv[i]); break; } }
    if (!selftest.empty()) { std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(selftest), ec); ed.prefs.autosave = false;
      ed.queue("newProject:FirstPerson:SelfTest" + std::to_string(SDL_GetTicks())); }
    int frame = 0;
    while (!ed.wantsQuit()) {
      SDL_Event e;
      while (SDL_PollEvent(&e)) ed.event(e);
      if (SDL_GetWindowFlags(W.win) & SDL_WINDOW_MINIMIZED) { SDL_Delay(30); continue; }
      ed.frame();
#ifdef _WIN32
      g_beat++;
#endif
      if (!advshot.empty()) {
        static int f = 0; f++; ed.homeOff = true; ed.wHome = false;
        if (f == 3) ed.queue("newProject:Adventure:AdvShot");
        if (f == 40) { ed.camPos = {16, 12, 18}; ed.camYaw = 0.75f; ed.camPitch = -0.45f; }
        if (f == 56) ed.shotFile = advshot + "/editor.bmp";
        if (f == 60) ed.play();
        if (f == 60 + 150) ed.shotFile = advshot + "/intro.bmp";   // the camera gliding, the subtitle
        if (f == 60 + 420 && ed.game) ed.game->evalScript("dialogue.play('DLG_Guard')");
        if (f == 60 + 470) ed.shotFile = advshot + "/talk.bmp";
        if (f == 60 + 474 && ed.game) ed.game->evalScript("dialogue.stop(); quest.start('Q_Gate'); story.set('talked_guard', 1); story.add('coins', 5); dialogue.play('DLG_Guard')");
        if (f == 60 + 520 && ed.game) ed.game->dialogueInput("Digit1");
        if (f == 60 + 620) ed.shotFile = advshot + "/gate.bmp";
        if (f == 60 + 626) ed.stopPlay();
        if (f == 60 + 632) break; }
      if (!dirshot.empty()) {   // pictures of the director's windows (Sequencer, Behavior Tree, State Machine, Data Tables) and a Water Body
        static int f = 0; f++; ed.homeOff = true; ed.wHome = false;
        if (f == 3) ed.queue("newProject:FirstPerson:DirShot");
        if (f == 40) { pge::Actor& w = ed.addActor("WaterBody"); w.p = {0, -1.2f, -6}; w.s = {40, 3, 30}; w.water.waveHeight = 0.45f; w.water.waveLength = 9;
          pge::Actor& c = ed.addActor("CameraActor"); c.name = "Cam_Intro"; c.p = {4, 3, 6};
          { pge::Actor& sp = ed.addActor("Spline"); sp.name = "Road"; sp.p = {-9, 0.05f, 4}; sp.spline.points = {{0, 0, 0}, {5, 0, -3}, {9, 0.6f, -9}, {6, 1.2f, -16}}; sp.spline.width = 3; }
          std::string cubeId; for (auto& a : ed.L().actors) if (a.type == "StaticMesh" && cubeId.empty() && a.name != "Floor") cubeId = a.id;
          ed.seqOpen = ed.newDirectorAsset("sequence", "LS_Intro"); pge::Sequence S = pge::Sequence::fromJson(ed.P.sequences[ed.seqOpen]); S.length = 8;
          pge::SeqTrack t; t.type = "Transform"; t.actor = cubeId; pge::SeqKey k; k.t = 0; t.keys.push_back(k); k.t = 3; k.p = {2, 1, 0}; t.keys.push_back(k); k.t = 6; k.p = {2, 3, -2}; t.keys.push_back(k); S.tracks.push_back(t);
          pge::SeqTrack cm; cm.type = "Camera"; pge::SeqKey ck; ck.t = 0; ck.str = c.id; cm.keys.push_back(ck); S.tracks.push_back(cm);
          pge::SeqTrack ev; ev.type = "Event"; pge::SeqKey ek; ek.t = 2.5f; ek.str = "Explode"; ev.keys.push_back(ek); S.tracks.push_back(ev);
          pge::SeqTrack sb; sb.type = "Subtitle"; pge::SeqKey sk; sk.t = 1; sk.str = "Welcome"; sk.v = 3; sb.keys.push_back(sk); S.tracks.push_back(sb);
          pge::SeqTrack fd; fd.type = "Fade"; pge::SeqKey fk; fk.t = 6.5f; fk.v = 0; fd.keys.push_back(fk); fk.t = 8; fk.v = 1; fd.keys.push_back(fk); S.tracks.push_back(fd);
          ed.P.sequences[ed.seqOpen] = S.toJson(); ed.seqTime = 1.6f; ed.wSeq = true; ed.touch(); }
        if (f == 60) ed.shotFile = dirshot + "/sequencer.bmp";
        if (f == 64) { ed.wSeq = false; ed.btOpen = ed.newDirectorAsset("behavior", "BT_Guard"); ed.wBt = true; ed.btSel = 1; }
        if (f == 76) ed.shotFile = dirshot + "/behavior.bmp";
        if (f == 80) { ed.wBt = false; ed.smOpen = ed.newDirectorAsset("animGraph", "SM_Hero"); pge::AnimGraph G = pge::AnimGraph::fromJson(ed.P.animGraphs[ed.smOpen]);
          pge::AgState j; j.name = "Jump"; j.anim = "Jump"; j.loop = false; G.states.push_back(j); pge::AgState at; at.name = "Attack"; at.anim = "Punch"; at.loop = false; G.states.push_back(at);
          G.trans.push_back({"Locomotion", "Jump", "jump > 0", 0.1f, false}); G.trans.push_back({"Jump", "Locomotion", "", 0.2f, true}); G.trans.push_back({"*", "Attack", "attack > 0", 0.1f, false}); G.trans.push_back({"Attack", "Locomotion", "", 0.2f, true});
          ed.P.animGraphs[ed.smOpen] = G.toJson(); ed.wSm = true; }
        if (f == 92) ed.shotFile = dirshot + "/statemachine.bmp";
        if (f == 96) { ed.wSm = false; ed.tableOpen = ed.newDirectorAsset("table", "DT_Weapons"); ed.wTables = true; }
        if (f == 108) ed.shotFile = dirshot + "/tables.bmp";
        if (f == 112) { ed.wTables = false; ed.dlgOpen = ed.newDirectorAsset("dialogue", "DLG_Gate"); ed.wDlg = true; ed.dlgSel = 0; ed.dlgPrevNode = "n1"; ed.dlgPrevVars = {{"gold", 25}}; }
        if (f == 124) ed.shotFile = dirshot + "/dialogue.bmp";
        if (f == 128) { ed.wDlg = false; for (auto& a : ed.L().actors) if (a.type == "WaterBody") ed.sel = a.id; ed.camPos = {0, 3.5f, 9}; ed.camYaw = 0; ed.camPitch = -0.28f; }
        if (f == 146) ed.shotFile = dirshot + "/water.bmp";
        if (f == 146 + 2) { }
        if (f == 150) { ed.questOpen = ed.newDirectorAsset("quest", "Q_Main"); ed.play(); }   // in the game: the dialogue box, then the cinematic (black bars, subtitle, the camera cut)
        if (f == 200 && ed.game) ed.game->evalScript("quest.start('Q_Main'); story.set('talked_guard', 1); story.add('coins'); story.add('coins'); dialogue.set('gold', 25); dialogue.play('DLG_Gate')");
        if (f == 240) ed.shotFile = dirshot + "/dlg-game.bmp";
        if (f == 244 && ed.game) ed.game->evalScript("dialogue.stop(); sequence.play('LS_Intro', { from: 1.5 })");
        if (f == 262) ed.shotFile = dirshot + "/seq-game.bmp";
        if (f == 266) ed.stopPlay();
        if (f == 270) { ed.widgetOpen = ed.newDirectorAsset("widget", "WBP_Menu"); ed.wWidget = true; ed.widgetSel = {2, 0}; }
        if (f == 276) { ed.widgetMove_ = {{2, 2}, {0}}; ed.widgetTry = true; }   // the Quit button dragged after the title; Try it on
        if (f == 286) ed.shotFile = dirshot + "/widget.bmp";
        if (f == 290) { ed.wWidget = false; ed.play(); }
        if (f == 320 && ed.game) ed.game->evalScript("ui.widget('WBP_Menu', { show: 'fade' }); ui.get('Title').set({ text: 'BUILT IN THE DESIGNER' })");
        if (f == 350) ed.shotFile = dirshot + "/widget-game.bmp";
        if (f == 354) ed.stopPlay();
        if (f == 360) break; }
      if (!uishot.empty()) {   // the Premium Cloud windows, each Publish step, then the Team window
        static int f = 0; f++; ed.homeOff = true; ed.wHome = false;
        if (f == 3) ed.queue("newProject:FirstPerson:CloudShot");
        if (f == 40) ed.cloudTestState(0);
        for (int st = 0; st < 6; st++) { if (f == 50 + st * 12) ed.cloudTestState(st); if (f == 58 + st * 12) ed.shotFile = uishot + "/publish-" + std::to_string(st) + ".bmp"; }
        if (f == 130) { ed.wPublish = false; ed.wTeam = true; } if (f == 140) ed.shotFile = uishot + "/team.bmp";
        if (f == 150) { ed.cloudTestState(7); ed.wTeam = false; } if (f == 160) ed.shotFile = uishot + "/publish-done.bmp";
        if (f == 170) break; }
      if (!bptest.empty()) {   // CI: the Blueprint Editor used like a person would - a wire dragged with the mouse, a node found by searching, Play
        frame++; static std::string log; auto check = [&](bool c, const std::string& what) { log += (c ? "ok   " : "FAIL ") + what + "\n"; if (!c) code = 2; };
        Uint32 wid = SDL_GetWindowID(W.win); SDL_Window* sw = W.win; auto mouse = [wid, sw](float x, float y, int btn = 0, bool down = false, bool up = false) { SDL_WarpMouseInWindow(sw, (int)x, (int)y); SDL_Event e{}; e.type = SDL_MOUSEMOTION; e.motion.windowID = wid; e.motion.x = (int)x; e.motion.y = (int)y; SDL_PushEvent(&e);
          if (down || up) { SDL_Event b{}; b.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; b.button.button = (Uint8)btn; b.button.windowID = wid; b.button.x = (int)x; b.button.y = (int)y; b.button.clicks = 1; SDL_PushEvent(&b); } };
        static std::string bpId, cube; static int addN = 0, mkN = 0; static ImVec2 p1, p2; static float y0 = 0;
        pge::BpTab* t = ed.bpTabs.empty() ? nullptr : ed.bpTabs.back().get();
        auto pinScreen = [&](int node, const char* pin) { for (auto& p : t->pins_) if (p.node == node && p.pin == pin) return t->toScreen(p.pos); return ImVec2(-1, -1); };
        if (frame == 5) { std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(bptest), ec); ed.queue("newProject:FirstPerson:BPTest" + std::to_string(SDL_GetTicks())); }
        if (frame == 40) { check(ed.hasProject, "a project");
          for (auto& a : ed.L().actors) if (a.type == "StaticMesh" && a.name != "Floor" && a.physics.simulate == false && a.p.y > 0.2f) { cube = a.id; break; }
          bpId = ed.newBlueprint("Mover"); if (pge::Actor* a = ed.actor(cube)) a->script = bpId; ed.openBlueprint(bpId); }
        if (frame == 46 && t) { pge::BpNode a; a.id = t->bp.nextId++; a.type = "Actor.AddOffset"; a.x = 400; a.y = 220; t->bp.nodes.push_back(a); addN = a.id;
          pge::BpNode m; m.id = t->bp.nextId++; m.type = "Vector.Make"; m.x = 128; m.y = 400; t->bp.nodes.push_back(m); mkN = m.id;
          t->bp.links.push_back({2, "DeltaSeconds", mkN, "Y"}); t->bp.links.push_back({mkN, "ReturnValue", addN, "DeltaLocation"}); t->commit(ed); t->frameNext = true; }
        if (frame == 52 && t) { p1 = pinScreen(2, "then"); p2 = pinScreen(addN, "exec"); check(p1.x > 0 && p2.x > 0, "the pins are on screen"); mouse(p1.x, p1.y); }
        if (frame == 53) mouse(p1.x, p1.y, SDL_BUTTON_LEFT, true);
        if (frame == 54) mouse((p1.x + p2.x) / 2, (p1.y + p2.y) / 2 + 30);
        if (frame == 55) mouse(p2.x, p2.y);
        if (frame == 56) mouse(p2.x, p2.y, SDL_BUTTON_LEFT, false, true);
        if (frame == 60 && t) { bool w = false; for (auto& l : t->bp.links) w = w || (l.from == 2 && l.fromPin == "then" && l.to == addN && l.toPin == "exec"); check(w, "a wire dragged from Tick's exec pin to Add Actor World Offset");
          ImVec2 c(t->origin_.x + t->size_.x - 60, t->origin_.y + t->size_.y - 60); mouse(c.x, c.y); }
        if (frame == 61 && t) { ImVec2 c(t->origin_.x + t->size_.x - 60, t->origin_.y + t->size_.y - 60); mouse(c.x, c.y, SDL_BUTTON_RIGHT, true); }
        if (frame == 62 && t) { ImVec2 c(t->origin_.x + t->size_.x - 60, t->origin_.y + t->size_.y - 60); mouse(c.x, c.y, SDL_BUTTON_RIGHT, false, true); }
        if (frame == 66) { SDL_Event e{}; e.type = SDL_TEXTINPUT; e.text.windowID = wid; std::strcpy(e.text.text, "print"); SDL_PushEvent(&e); }
        if (frame == 68) ed.shotFile = bptest + "/bp-menu.bmp";
        if (frame == 70) { SDL_Event e{}; e.type = SDL_KEYDOWN; e.key.windowID = wid; e.key.keysym.scancode = SDL_SCANCODE_RETURN; e.key.keysym.sym = SDLK_RETURN; SDL_PushEvent(&e); SDL_Event u = e; u.type = SDL_KEYUP; SDL_PushEvent(&u); }
        if (frame == 76 && t) { bool pr = false; for (auto& n : t->bp.nodes) pr = pr || n.type == "Utilities.PrintString"; check(pr, "right-click → search \"print\" → Enter adds Print String");
          int errs = 0; for (auto& m : t->msgs) errs += m.error; check(errs == 0, "the Blueprint compiles"); t->frameNext = true; ed.prefs.bpLang = 0; }
        if (frame == 80) ed.shotFile = bptest + "/bp-english.bmp";
        if (frame == 84) { ed.prefs.bpLang = 1; } if (frame == 88) ed.shotFile = bptest + "/bp-arabic.bmp";
        if (frame == 92) { ed.prefs.bpLang = 2; } if (frame == 96) ed.shotFile = bptest + "/bp-both.bmp";
        if (frame == 100) { ed.prefs.bpLang = 0; ed.play(); }
        if (frame == 104 && ed.game) { y0 = ed.game->worldPos(ed.game->find(ed.actor(cube) ? ed.actor(cube)->name : "")).y; }
        if (frame == 170) { check(ed.playing && ed.game, "Play");
          float y1 = ed.game ? ed.game->worldPos(ed.game->find(ed.actor(cube) ? ed.actor(cube)->name : "")).y : 0; check(y1 > y0 + 0.2f, "the Blueprint moves the cube up while playing (" + std::to_string(y0) + " → " + std::to_string(y1) + ")");
          ed.stopPlay(); ed.undo(); check(t && t->bp.nodes.size() >= 4, "undo keeps the editor in step"); }
        if (frame == 172 && t) {   // a function with an input and an output, opened in its own graph, called from the Event Graph
          pge::BpFunction f; f.name = "Double"; f.inputs = {{"Value", pge::PinType::Number}}; f.outputs = {{"Result", pge::PinType::Number}};
          pge::BpNode en; en.id = t->bp.nextId++; en.type = "Function.Entry"; en.values["Function"] = "Double"; pge::BpNode m; m.id = t->bp.nextId++; m.type = "Math.Multiply"; m.x = 260; m.y = 120; m.values["B"] = 2;
          pge::BpNode rt; rt.id = t->bp.nextId++; rt.type = "Function.Return"; rt.x = 560; rt.values["Function"] = "Double"; f.nodes = {en, m, rt};
          f.links = {{en.id, "then", rt.id, "exec"}, {en.id, "Value", m.id, "A"}, {m.id, "ReturnValue", rt.id, "Result"}}; t->bp.funcs.push_back(f);
          pge::BpNode c; c.id = t->bp.nextId++; c.type = "Function.Call"; c.x = 700; c.y = 500; c.values["Function"] = "Double"; t->bp.nodes.push_back(c);
          t->commit(ed); t->graph = 0; t->frameNext = true; ed.prefs.bpLang = 2; ImGui::SetWindowFocus("Blueprint Editor"); }
        if (frame == 174) ed.shotFile = bptest + "/bp-function.bmp";
        if (frame == 175 && t) { int errs = 0; for (auto& m : t->msgs) errs += m.error; check(errs == 0 && ed.P.scripts.count(bpId) && ed.P.scripts[bpId].code.find("function __fn_Double(__a0)") != std::string::npos, "a function (Double: Value → Result) compiles into the Blueprint's code"); ed.prefs.bpLang = 0; }
        // the Material Editor used the same way: a simple material made a node graph, a node added with a key + click, a wire dragged,
        // a node found by searching, the three languages, a ready made graph, a parameter set by a script while playing, undo
        static std::string matId; pge::MatEdState& M = ed.mated;
        auto mpin = [&](int node, const char* pin, bool out) { for (auto& p : M.pins) if (p.node == node && p.pin == pin && p.out == out) return ImVec2(M.origin.x + (p.pos.x + M.pan.x) * M.zoom, M.origin.y + (p.pos.y + M.pan.y) * M.zoom); return ImVec2(-1, -1); };
        auto G = [&]() { return pge::MatGraph::fromJson(ed.P.materials[matId].graph); };
        auto key = [&](SDL_Scancode sc, bool down) { SDL_Event e{}; e.type = down ? SDL_KEYDOWN : SDL_KEYUP; e.key.windowID = wid; e.key.keysym.scancode = sc; e.key.keysym.sym = SDL_GetKeyFromScancode(sc); SDL_PushEvent(&e); };
        static int outId = 0, constId = 0; static ImVec2 q1, q2, empty;
        if (frame == 176) { matId = ed.newMaterial("M_Graph"); ed.P.materials[matId].color = {0.2f, 0.5f, 0.9f}; if (pge::Actor* a = ed.actor(cube)) a->material = matId;
          ed.materialOpen = matId; ed.wMaterial = true; ed.materialToGraph(ed.P.materials[matId]); ImGui::SetWindowFocus("Material Editor"); }
        if (frame == 182) { auto g = G(); outId = g.output() ? g.output()->id : 0; bool base = false; for (auto& l : g.links) base |= l.to == outId && l.toPin == "BaseColor";
          check(ed.P.materials[matId].usesGraph() && base && !M.pins.empty() && M.previewTex != 0, "Use a Node Graph: the material as nodes wired to Material Output, a preview");
          ed.shotFile = bptest + "/mat-editor.bmp"; empty = ImVec2(-1, -1);   // a place on the graph with no node
          for (float y = M.origin.y + 40; y < M.origin.y + M.size.y - 120 && empty.x < 0; y += 20) for (float x = M.origin.x + 30; x < M.origin.x + M.size.x - 200 && empty.x < 0; x += 20) {
            bool hit = false; for (auto& r : M.rects) hit |= x > r.first.x - 30 && x < r.second.x + 30 && y > r.first.y - 30 && y < r.second.y + 30; if (!hit) empty = ImVec2(x, y); }
          check(empty.x > 0, "…an empty place on the graph"); mouse(empty.x, empty.y); }
        if (frame == 186) { key(SDL_SCANCODE_1, true); mouse(empty.x, empty.y, SDL_BUTTON_LEFT, true); }   // the key with the click (Windows lets a held key go between frames when the window isn't the focused one)
        if (frame == 187) mouse(empty.x, empty.y, SDL_BUTTON_LEFT, false, true);
        if (frame == 188) key(SDL_SCANCODE_1, false);
        if (frame == 192) { auto g = G(); for (auto& n : g.nodes) if (n.type == "Constant" && n.id > constId) constId = n.id; bool fresh = false; for (auto& n : g.nodes) fresh |= n.id == constId && n.y > 0;
          int consts = 0; for (auto& n : g.nodes) consts += n.type == "Constant"; check(consts >= 3 && !M.sel.empty() && *M.sel.begin() == constId, "hold 1 and click: a Constant where the mouse is (" + std::to_string(consts) + " constants, click: " + M.lastClick + ")"); (void)fresh;
          q1 = mpin(constId, "Result", true); q2 = mpin(outId, "Opacity", false); check(q1.x > 0 && q2.x > 0, "…its pin and Material Output's are on screen"); mouse(q1.x, q1.y); }
        if (frame == 193) mouse(q1.x, q1.y, SDL_BUTTON_LEFT, true);
        if (frame == 194) mouse((q1.x + q2.x) / 2, (q1.y + q2.y) / 2 + 20);
        if (frame == 195) mouse(q2.x, q2.y);
        if (frame == 196) mouse(q2.x, q2.y, SDL_BUTTON_LEFT, false, true);
        if (frame == 200) { auto g = G(); bool w = false; for (auto& l : g.links) w |= l.from == constId && l.to == outId && l.toPin == "Opacity"; check(w, "a wire dragged from the Constant to Opacity");
          auto c = ed.P.materials[matId].compiled(); check(c && c->ok && c->fs.find("O.opacity") != std::string::npos, "…it compiles into the shader");
          ImVec2 r(M.origin.x + M.size.x - 80, M.origin.y + M.size.y - 80); mouse(r.x, r.y); }
        if (frame == 201) { ImVec2 r(M.origin.x + M.size.x - 80, M.origin.y + M.size.y - 80); mouse(r.x, r.y, SDL_BUTTON_RIGHT, true); }
        if (frame == 202) { ImVec2 r(M.origin.x + M.size.x - 80, M.origin.y + M.size.y - 80); mouse(r.x, r.y, SDL_BUTTON_RIGHT, false, true); }
        if (frame == 206) { SDL_Event e{}; e.type = SDL_TEXTINPUT; e.text.windowID = wid; std::strcpy(e.text.text, "fresnel"); SDL_PushEvent(&e); }
        if (frame == 208) ed.shotFile = bptest + "/mat-menu.bmp";
        if (frame == 210) { key(SDL_SCANCODE_RETURN, true); key(SDL_SCANCODE_RETURN, false); }
        if (frame == 214) { auto g = G(); bool fr = false; for (auto& n : g.nodes) fr |= n.type == "Fresnel"; check(fr, "right-click → search \"fresnel\" → Enter adds Fresnel"); ed.prefs.bpLang = 1; }
        if (frame == 218) ed.shotFile = bptest + "/mat-arabic.bmp";
        if (frame == 220) ed.prefs.bpLang = 2; if (frame == 224) ed.shotFile = bptest + "/mat-both.bmp";
        if (frame == 226) { ed.prefs.bpLang = 0; const pge::MgTemplate* t = pge::mgTemplate("Pulse"); pge::Material& m = ed.P.materials[matId]; m.graph = t->graph.toJson(); m.blend = t->blend; ed.mated.frameNext = true; ed.touch(); }
        if (frame == 230) { ed.shotFile = bptest + "/mat-pulse.bmp"; auto c = ed.P.materials[matId].compiled(); check(c && c->ok && ed.R.mgBuilt(c->key) && ed.R.mgError(c->key).empty(), "a ready made graph (Pulsing Glow): its shader builds on this GPU"); ed.play(); }
        if (frame == 250) { std::string id = ed.game ? ed.game->find(ed.actor(cube) ? ed.actor(cube)->name : "") : "";
          check(ed.game && ed.game->gameplay("matParam", id, "{\"name\":\"Color\",\"value\":\"#ff0000\"}") == "1", "Play: a script sets the Color parameter on the cube");
          check(ed.game && ed.game->gameplay("matParam", id, "{\"name\":\"Nope\",\"value\":1}").rfind("!", 0) == 0, "…a name the material doesn't have is refused"); }
        if (frame == 254) ed.shotFile = bptest + "/mat-play.bmp";
        if (frame == 258) { ed.stopPlay(); ed.undo(); auto g = G(); bool fr = false; for (auto& n : g.nodes) fr |= n.type == "Fresnel"; check(fr, "undo brings the graph before the ready made one back"); }
        // the debugger used like a person would: F9 on a script's line, Play stops there (the editor keeps running), the variables,
        // F10 steps to the next line, F5 goes on; a Blueprint node with a breakpoint; then the Profiler with the frames it timed
        static int ticks = 0, stops0 = 0; static std::vector<std::string> seen;
        if (frame == 264) { ed.P.scripts["SC_Dbg"] = {"SC_Dbg", "function onStart() {\n  let a = 20;\n  let b = a + 22;\n  world.vars.answer = b;\n}\n"};
          { glm::vec3 at(0, 1, 3); pge::Actor& e = ed.addActor("Empty", "", &at); e.name = "Debugged"; e.script = "SC_Dbg"; } ed.touch(); ed.openScript("SC_Dbg"); ImGui::SetWindowFocus("Script Editor"); }
        if (frame == 268) { for (auto& t : ed.tabs) if (t.id == "SC_Dbg") t.ed->SetCursorPosition(2, 0); }
        if (frame == 270) { key(SDL_SCANCODE_F9, true); key(SDL_SCANCODE_F9, false); }
        if (frame == 274) { check(ed.dbg.hasLine("SC_Dbg", 3), "F9 in the Script Editor: a breakpoint on line 3");
          for (auto& [id, sc] : ed.P.scripts) if (id == bpId) { pge::Blueprint b = pge::bpFromJson(sc.graph); for (auto& n : b.nodes) if (n.type == "Actor.AddOffset") ed.dbg.nodeBps[bpId] = {n.id}; }
          stops0 = ed.dbg.stops; seen.clear(); ticks = 0;
          ed.pauseTick = [&ed, wid, &code, bptestDir = bptest]() {   // the editor's loop while the game is stopped (the test goes on in it)
            ticks++; const pge::DbgHit& h = ed.dbg.hit; auto ck = [&](bool c, const std::string& w) { log += (c ? "ok   " : "FAIL ") + w + "\n"; if (!c) code = 2; };
            auto press = [&](SDL_Scancode sc, bool shift = false) { SDL_Event e{}; e.type = SDL_KEYDOWN; e.key.windowID = wid; e.key.keysym.scancode = sc; e.key.keysym.sym = SDL_GetKeyFromScancode(sc); if (shift) e.key.keysym.mod = KMOD_LSHIFT; SDL_PushEvent(&e); SDL_Event u = e; u.type = SDL_KEYUP; SDL_PushEvent(&u); };
            std::string here = h.script + ":" + std::to_string(h.node ? -h.node : h.line);
            if (ticks % 8 == 4) { seen.push_back(here);
              if (seen.size() == 1) { std::string a, b; for (auto& v : h.locals) { if (v.name == "a") a = v.value; if (v.name == "b") b = v.value; }
                ck(ed.dbgWaiting_ && h.line == 3 && a == "20" && b.empty(), "Play stops at the breakpoint (line 3), the editor still runs: a = " + a); ed.shotFile = bptestDir + "/dbg-stopped.bmp"; }
              if (seen.size() == 2) { std::string b; for (auto& v : h.locals) if (v.name == "b") b = v.value; ck(h.line == 4 && b == "42", "F10 (Step Over): line 4, b = " + b); }
              if (seen.size() == 3) { ck(h.node > 0 && h.script.rfind("BP_", 0) == 0, "a Blueprint node's breakpoint stops it too (" + here + ")"); ed.shotFile = bptestDir + "/dbg-blueprint.bmp"; } }
            if (ticks % 8 == 6) { if (seen.size() == 1) press(SDL_SCANCODE_F10); else { if (seen.size() >= 3) ed.dbg.nodeBps.clear(); press(SDL_SCANCODE_F5); } } };
          ed.play(); }
        if (frame == 290) { ed.pauseTick = nullptr; check(seen.size() >= 3 && ed.dbg.stops - stops0 >= 3, "the debugger stopped " + std::to_string(ed.dbg.stops - stops0) + " times");
          check(ed.game && ed.game->evalScript("world.vars.answer").find("42") != std::string::npos, "F5 (Continue): the script ran on (answer 42)"); ed.dbg.lineBps.clear(); ed.wProfiler = true; }
        if (frame == 310) { ed.shotFile = bptest + "/profiler.bmp"; const auto& H = pge::prof::history(); bool render = false, gm = false, scr = false; int gpu = 0;
          for (auto& f : H) { for (auto& s : f.scopes) { render |= s.name == "Render: Opaque"; gm |= s.name == "Game"; } if (f.gpu > 0) gpu++; scr |= !f.scripts.empty(); }
          check(H.size() > 30 && render && gm && scr, "the Profiler: frames with the game's parts, the render passes and the scripts (" + std::to_string(H.size()) + " frames)");
          check(gpu > 5, "…the GPU's time for each render pass (" + std::to_string(gpu) + " frames)");
          if (getenv("PGE_PROF_DUMP")) for (size_t k = H.size() - 3; k < H.size(); k++) { log += "frame " + std::to_string(H[k].index) + " cpu " + std::to_string(H[k].cpu) + ":"; for (auto& sc : H[k].scopes) log += " [" + std::to_string(sc.depth) + "]" + sc.name + "=" + std::to_string(sc.dur); log += "\n"; } }
        if (frame == 314) { ed.stopPlay(); std::ofstream o(std::filesystem::u8path(bptest + "/bp-result.txt")); o << (code == 0 ? "PASS\n" : "FAIL\n") << log; break; }
      }
      if (!mtest.empty()) {   // CI: models and textures used like a person would - a .glb dropped on the viewport, its animation, a picture on a material, Play, Package
        frame++; static std::string log;
        { std::ofstream pr(std::filesystem::u8path(mtest + "/model-progress.txt"), std::ios::trunc); pr << "frame " << frame << " at " << SDL_GetTicks() << " ms\n" << log; for (auto& l : pge::logLines()) pr << "[" << l.time << "] " << l.text << "\n"; }   // CI: where it was if it stops
        auto check = [&](bool c, const std::string& what) { log += (c ? "ok   " : "FAIL ") + what + "\n"; if (!c) code = 2; };
        namespace fs = std::filesystem; static fs::path src; static std::string botId, cubeId;
        // what a screenshot shows: how many pixels are mostly red / green, and how wide the red ones spread
        struct Px { int red = 0, green = 0, rx0 = 1 << 30, rx1 = -1; };
        int rx = (int)ed.vpX, ry = (int)ed.vpY, rw = (int)ed.vpW, rh = (int)ed.vpH;   // only the viewport (the panels have red X fields)
        auto look = [&](const std::string& f) { Px r; SDL_Surface* s0 = SDL_LoadBMP(f.c_str()); if (!s0) return r; SDL_Surface* s = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(s0); if (!s) return r;
          for (int y = std::max(ry, 0); y < std::min(ry + rh, s->h); y++) for (int x = std::max(rx, 0); x < std::min(rx + rw, s->w); x++) { const Uint8* p = (const Uint8*)s->pixels + y * s->pitch + x * 4;
            if (p[0] > 50 && p[0] > 3 * p[1] && p[0] > 3 * p[2]) { r.red++; r.rx0 = std::min(r.rx0, x); r.rx1 = std::max(r.rx1, x); } if (p[1] > 50 && p[1] > 2 * p[0] && p[1] > 2 * p[2]) r.green++; }
          SDL_FreeSurface(s); return r; };
        if (frame == 5) { std::error_code ec; fs::create_directories(fs::u8path(mtest), ec); src = fs::u8path(mtest) / "source"; fs::create_directories(src, ec);
          check(pge::writeTestModel((src / "TestBot.glb").u8string()), "a model file outside the project (TestBot.glb)");
          unsigned char g[8 * 8 * 4]; for (int i = 0; i < 64; i++) { g[i * 4] = 20; g[i * 4 + 1] = 230; g[i * 4 + 2] = 30; g[i * 4 + 3] = 255; } stbi_write_png((src / "Grass.png").u8string().c_str(), 8, 8, 4, g, 32);
          ed.queue("newProject:Blank:ModelTest" + std::to_string(SDL_GetTicks())); ed.prefs.autosave = false; }
        if (frame == 30) { check(ed.hasProject, "a project"); ed.camYaw = 0; ed.camPitch = 0; ed.camPos = {0, 1, 4}; ed.animPaused = true; ed.animClock = 0; ed.shotFile = mtest + "/model-before.bmp"; }
        if (frame == 34) { SDL_WarpMouseInWindow(W.win, (int)(ed.vpX + ed.vpW / 2), (int)(ed.vpY + ed.vpH * 0.8f)); }
        if (frame == 36) { SDL_Event e{}; e.type = SDL_DROPFILE; e.drop.file = SDL_strdup((src / "TestBot.glb").u8string().c_str()); e.drop.windowID = SDL_GetWindowID(W.win); SDL_PushEvent(&e); }
        if (frame == 40) { fs::path inProj = fs::u8path(ed.P.path).parent_path() / "Models" / "TestBot.glb"; check(fs::exists(inProj), "dropped on the window: copied into the project's Models folder");
          for (auto& a : ed.L().actors) if (a.mesh == "Models/TestBot.glb") botId = a.id; pge::Actor* b = ed.actor(botId);
          check(b != nullptr, "dropped on the viewport: placed in the level"); check(b && b->material.empty() && b->name == "TestBot", "…with its own materials, named after the file");
          if (b) { check(b->p.y > -0.01f && b->p.y < 0.6f, "…standing on the ground (y = " + std::to_string(b->p.y) + ")"); b->p = {0, 0, 0}; b->anim = "Wave"; b->animLoop = true; ed.touch(); ed.sel = botId; }
          ed.scanFiles(true); check(ed.projModels.size() == 1 && ed.projModels[0] == "Models/TestBot.glb", "the Content Browser's Models folder shows it"); }
        if (frame == 44) ed.shotFile = mtest + "/model-rest.bmp";
        if (frame == 48) { ed.animClock = 0.5f; ed.shotFile = mtest + "/model-wave.bmp"; }
        if (frame == 52) { Px a = look(mtest + "/model-before.bmp"), b = look(mtest + "/model-rest.bmp"), c = look(mtest + "/model-wave.bmp");
          check(b.red > a.red + 2000, "the model is drawn with the red picture inside its file (" + std::to_string(a.red) + " → " + std::to_string(b.red) + " red pixels)");
          check(c.rx1 - c.rx0 > (b.rx1 - b.rx0) + 20, "its animation bends it on the GPU (red width " + std::to_string(b.rx1 - b.rx0) + " → " + std::to_string(c.rx1 - c.rx0) + " px)");
          ed.animPaused = false;
          auto r = ed.importFiles({(src / "Grass.png").u8string()}); check(r.size() == 1 && r[0] == "Textures/Grass.png", "a picture imported into Textures");
          std::string mid = ed.newMaterial("M_Grass"); ed.P.materials[mid].baseMap = r.empty() ? "" : r[0]; glm::vec3 at(1.2f, 0, 0); pge::Actor& cb = ed.addActor("StaticMesh", "Cube", &at); cb.material = mid; cubeId = cb.id; ed.touch(); ed.shotFile = mtest + "/model-texture.bmp"; }
        if (frame == 54) { ed.materialOpen = "M_Grass"; ed.wMaterial = true; ed.cbFolder = "Textures"; ed.wContent = true; ImGui::SetWindowFocus("Content Browser"); }
        if (frame == 55) ed.shotFile = mtest + "/model-ui.bmp";
        if (frame == 56) { Px a = look(mtest + "/model-wave.bmp"), d = look(mtest + "/model-texture.bmp"); check(d.green > a.green + 2000, "a material with a Base Color picture draws it (" + std::to_string(a.green) + " → " + std::to_string(d.green) + " green pixels)");
          ed.runMapCheck(); bool bad = false; for (auto& m : ed.mapCheck) bad = bad || m.rfind("error", 0) == 0; check(!bad, "Map Check: no errors"); ed.play(); }
        if (frame == 90) { check(ed.playing && ed.game, "Play"); std::string st = ed.game ? ed.game->animation(ed.game->find("TestBot"), "state", "") : "";
          check(st.find("\"Wave\"") != std::string::npos && st.find("\"playing\":true") != std::string::npos, "in the game the model plays Wave from the start: " + st); ed.shotFile = mtest + "/model-play.bmp"; }
        if (frame == 94) { ed.stopPlay(); ed.packageProject(); }
        // more models to look at (a folder of .glb / .gltf): placed in a row, each with its first animation, a screenshot (not checked)
        if (const char* extra = std::getenv("PGE_MODELTEST_EXTRA")) {
          static std::vector<std::string> ids;
          if (frame == 96) { std::vector<std::string> fl; std::error_code ec; for (auto& e : fs::directory_iterator(fs::u8path(extra), ec)) if (pge::isModelFile(e.path().u8string())) fl.push_back(e.path().u8string());
            std::sort(fl.begin(), fl.end()); auto r = ed.importFiles(fl); float x = -3; for (auto& m : r) { glm::vec3 at(x, 0, 1.5f); pge::Actor& a = ed.addActor("StaticMesh", m, &at); pge::ModelRef md = pge::model(m);
              if (md && md->ok()) { glm::vec3 sz = md->shape.bmax - md->shape.bmin; float k = 1.8f / std::max({sz.x, sz.y, sz.z, 1e-3f}); a.s = glm::vec3(k); a.p.y = -md->shape.bmin.y * k; if (!md->anims.empty()) a.anim = md->anims[0].name; }
              log += "extra: " + m + (md ? (md->ok() ? " " + std::to_string(md->triangles) + " tris, " + std::to_string(md->anims.size()) + " anims" : " ERROR " + md->error) : "") + "\n"; x += 2.5f; }
            ed.sel.clear(); ed.wPackage = false; ed.camPos = {-0.5f, 1.4f, 5.5f}; ed.camYaw = 0; ed.camPitch = -0.08f; ed.animPaused = false; ed.touch(); }
          if (frame == 99) ed.shotFile = mtest + "/model-extra.bmp";
          if (frame == 100) ed.shotFile.clear(); }
        // camera effects: the vignette darkens the corners, the VHS look changes the picture (in the editor's viewport, as in the game)
        static float corner0 = 0, corner1 = 0; static double diff = 0;
        auto cornerLum = [&](const std::string& f, double* d2 = nullptr, const std::string& other = "") { SDL_Surface* s0 = SDL_LoadBMP(f.c_str()); if (!s0) return 0.f; SDL_Surface* s = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(s0);
          SDL_Surface* o = nullptr; if (d2 && !other.empty()) { SDL_Surface* o0 = SDL_LoadBMP(other.c_str()); if (o0) { o = SDL_ConvertSurfaceFormat(o0, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(o0); } }
          double sum = 0; int n = 0; double dd = 0; int dn = 0;
          for (int y = ry + 30; y < ry + rh - 4; y += 2) for (int x = rx + 4; x < rx + rw - 4; x += 2) { const Uint8* p = (const Uint8*)s->pixels + y * s->pitch + x * 4;
            bool corner = (x < rx + rw / 8 || x > rx + rw * 7 / 8) && (y < ry + rh / 6 || y > ry + rh * 5 / 6); if (corner) { sum += p[0] + p[1] + p[2]; n++; }
            if (o) { const Uint8* q = (const Uint8*)o->pixels + y * o->pitch + x * 4; dd += std::abs(p[0] - q[0]) + std::abs(p[1] - q[1]) + std::abs(p[2] - q[2]); dn++; } }
          if (o) SDL_FreeSurface(o); SDL_FreeSurface(s); if (d2) *d2 = dn ? dd / dn : 0; return n ? (float)(sum / n) : 0.f; };
        if (frame == 104) { ed.sel.clear(); ed.wPackage = false; ed.L().world.post = pge::PostProcess(); ed.shotFile = mtest + "/post-off.bmp"; }
        if (frame == 106) { ed.L().world.post.vignette = 1; ed.shotFile = mtest + "/post-vignette.bmp"; }
        if (frame == 108) { ed.L().world.post = pge::PostProcess(); ed.L().world.post.vhs = 0.8f; ed.L().world.post.grain = 0.4f; ed.L().world.post.scanlines = 0.4f; ed.shotFile = mtest + "/post-vhs.bmp"; }
        if (frame == 110) { corner0 = cornerLum(mtest + "/post-off.bmp"); corner1 = cornerLum(mtest + "/post-vignette.bmp"); cornerLum(mtest + "/post-vhs.bmp", &diff, mtest + "/post-off.bmp");
          check(corner1 < corner0 * 0.75f, "Post Process: the vignette darkens the corners (" + std::to_string((int)corner0) + " → " + std::to_string((int)corner1) + ")");
          check(diff > 6, "Post Process: VHS + grain + scanlines change the picture (" + std::to_string(diff) + " per pixel)"); ed.L().world.post = pge::PostProcess(); }
        if (frame == 111) ed.showNav = true;
        if (frame == 114) { check(ed.navPreview.walkable() > 1000, "Show > Navigation: the walkable floor (" + std::to_string(ed.navPreview.walkable()) + " cells)"); ed.shotFile = mtest + "/navigation.bmp"; }
        // a reflection capture: a mirror cube shows what is around it (the red model, the green cube) instead of the sky colours
        if (frame == 116) { ed.showNav = false; std::string mid = ed.newMaterial("M_Mirror"); ed.P.materials[mid].metalness = 1; ed.P.materials[mid].roughness = 0.05f; ed.P.materials[mid].color = glm::vec3(0.95f);
          glm::vec3 at(0.6f, 0.45f, 1.6f); pge::Actor& m = ed.addActor("StaticMesh", "Sphere", &at); m.material = mid; m.s = glm::vec3(0.9f); m.p = at; ed.touch(); ed.sel.clear(); ed.shotFile = mtest + "/refl-off.bmp"; }
        if (frame == 118) { glm::vec3 at(0.4f, 1.5f, 2.6f); pge::Actor& c = ed.addActor("ReflectionCapture", "", &at); c.probe.radius = 8; ed.touch(); ed.sel.clear(); }
        if (frame == 126) { check(ed.R.probesReady() >= 1, "a Sphere Reflection Capture is made"); ed.shotFile = mtest + "/refl-on.bmp"; }
        if (frame == 128) { double dd = 0; cornerLum(mtest + "/refl-on.bmp", &dd, mtest + "/refl-off.bmp"); check(dd > 0.3, "…and shiny surfaces reflect what it sees (" + std::to_string(dd) + " per pixel)"); }
        // Third Person: the mannequin runs (W + Shift) in Play, the camera behind it
        if (frame == 132) { ed.L().world.gameMode = "ThirdPerson"; ed.touch(); ed.play(); }
        if (frame == 140 && ed.game) { SDL_Event k{}; k.type = SDL_KEYDOWN; k.key.keysym.scancode = SDL_SCANCODE_W; ed.game->event(k); k.key.keysym.scancode = SDL_SCANCODE_LSHIFT; ed.game->event(k); }
        if (frame == 170) { check(ed.game && ed.game->playerAnimation() == "Run", "Third Person: the mannequin runs (" + std::string(ed.game ? ed.game->playerAnimation() : "no game") + ")"); ed.shotFile = mtest + "/third-person.bmp"; }
        if (frame == 174) { ed.stopPlay(); ed.L().world.gameMode = "FirstPerson"; }
        // Landscape: placed, hills made, then sculpted with the mouse like a person would (left button held on it)
        static std::string landId; static float hBefore = 0; static glm::vec3 brushAt(0);
        Uint32 wid2 = SDL_GetWindowID(W.win); auto mouse2 = [&](float x, float y, int btn = 0, bool down = false, bool up = false) { SDL_WarpMouseInWindow(W.win, (int)x, (int)y); SDL_Event e{}; e.type = SDL_MOUSEMOTION; e.motion.windowID = wid2; e.motion.x = (int)x; e.motion.y = (int)y; SDL_PushEvent(&e);
          if (down || up) { SDL_Event b{}; b.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; b.button.button = (Uint8)btn; b.button.windowID = wid2; b.button.x = (int)x; b.button.y = (int)y; b.button.clicks = 1; SDL_PushEvent(&b); } };
        if (frame == 178) { for (auto it = ed.L().actors.begin(); it != ed.L().actors.end();) { if (it->name == "Floor") it = ed.L().actors.erase(it); else ++it; }
          glm::vec3 at(0); pge::Actor& la = ed.addActor("Landscape", "", &at); landId = la.id; la.land->resize(128, 96); la.land->hills(4, 25, 11); ed.landTool = 0; ed.landRadius = 6; ed.landStrength = 3; ed.sel = landId; ed.touch();
          ed.camPos = {0, 18, 30}; ed.camYaw = 0; ed.camPitch = -0.5f; ImGui::SetWindowFocus("Viewport"); }
        if (frame == 182) mouse2(ed.vpX + ed.vpW / 2, ed.vpY + ed.vpH / 2);
        if (frame == 184) { // where the brush is: the landscape under the viewport's middle
          pge::Actor* la = ed.actor(landId); if (la) { float px = ed.camPos.x, py = ed.camPos.y, pz = ed.camPos.z; glm::vec3 d(-std::sin(ed.camYaw) * std::cos(ed.camPitch), std::sin(ed.camPitch), -std::cos(ed.camYaw) * std::cos(ed.camPitch)); float tt = 0;
            if (la->land->raycast({px, py, pz}, d, 500, tt)) { brushAt = glm::vec3(px, py, pz) + d * tt; hBefore = la->land->heightAt(brushAt.x, brushAt.z); } }
          mouse2(ed.vpX + ed.vpW / 2, ed.vpY + ed.vpH / 2, SDL_BUTTON_LEFT, true); }
        if (frame == 196) mouse2(ed.vpX + ed.vpW / 2, ed.vpY + ed.vpH / 2, SDL_BUTTON_LEFT, false, true);
        if (frame == 199) { pge::Actor* la = ed.actor(landId); float h1 = la ? la->land->heightAt(brushAt.x, brushAt.z) : 0;
          check(la && h1 > hBefore + 0.3f, "Landscape: holding the mouse on it raises the ground under the brush (" + std::to_string(hBefore) + " → " + std::to_string(h1) + ")"); check(ed.canUndo(), "…one undo step");
          ed.landTool = -1; ed.shotFile = mtest + "/landscape.bmp"; }
        if (frame == 203) { if (const char* v = std::getenv("PGE_MT_VARIANT")) { std::string vv = v;   // CI: which part of a Play on a landscape stops a driver
            if (vv.find("noprobe") != std::string::npos) for (auto it = ed.L().actors.begin(); it != ed.L().actors.end();) { if (it->type == "ReflectionCapture") it = ed.L().actors.erase(it); else ++it; }
            if (vv.find("nomsaa") != std::string::npos) ed.R.quality.msaa = 0;
            if (vv.find("noshadow") != std::string::npos) ed.R.quality.shadowDistance = 0;
            if (vv.find("nopost") != std::string::npos) { ed.R.quality.ssao = false; ed.R.quality.bloom = false; }
            if (vv.find("noland") != std::string::npos) for (auto it = ed.L().actors.begin(); it != ed.L().actors.end();) { if (it->type == "Landscape") it = ed.L().actors.erase(it); else ++it; }
            std::fprintf(stderr, "variant %s\n", v); }
          ed.L().world.gameMode = std::getenv("PGE_MT_FP") ? "FirstPerson" : "ThirdPerson"; for (auto& a : ed.L().actors) if (a.type == "PlayerStart") a.p = {0, 12, 8}; ed.touch(); ed.play(); }
        if (frame > 203 && frame < 240 && ed.game && std::getenv("PGE_DEBUG_PLAY")) { glm::vec3 pp = ed.game->playerPos(), cp = ed.game->cameraPos(); std::fprintf(stderr, "f%d player %.3f %.3f %.3f cam %.3f %.3f %.3f t=%u\n", frame, pp.x, pp.y, pp.z, cp.x, cp.y, cp.z, SDL_GetTicks()); }
        if (std::getenv("PGE_DEBUG_PLAY") || (std::getenv("PGE_MT_VARIANT") && frame > 200)) { std::fprintf(stderr, "frame %d t=%u draws=%d tris=%d\n", frame, SDL_GetTicks(), ed.R.drawCalls, ed.R.triangles); std::fflush(stderr); }
        // the landscape check waits for 3 s of game time (a fast graphics card makes many frames in a moment)
        static int landCheckAt = 0; if (frame > 203 && !landCheckAt && ed.game && ed.game->gameTime() >= 3.0) landCheckAt = frame;
        if (frame > 203 && !landCheckAt && frame > 2400) landCheckAt = frame;
        if (landCheckAt && frame == landCheckAt) { glm::vec3 pp = ed.game ? ed.game->playerPos() : glm::vec3(0); pge::Actor* la = ed.actor(landId); float gy = la ? la->land->heightAt(pp.x, pp.z) : -99;
          check(ed.game && std::abs(pp.y - 0.9f - gy) < 0.3f, "Play: the mannequin stands on the landscape (feet " + std::to_string(pp.y - 0.9f) + ", ground " + std::to_string(gy) + ")"); ed.shotFile = mtest + "/landscape-play.bmp"; }
        if (landCheckAt && frame == landCheckAt + 4) { ed.stopPlay(); }
        if (landCheckAt && frame == landCheckAt + 8) { check(ed.packageOk, "Package"); check(fs::exists(fs::u8path(ed.packageDir) / "Models" / "TestBot.glb") && fs::exists(fs::u8path(ed.packageDir) / "Textures" / "Grass.png"), "the packaged game has the model and the picture"); }
        // gameplay: a car placed from Place Actors (its wheels drawn), a door on a Physics Constraint; Play: in the car, W drives it; blood and bullet holes drawn
        static std::string carId, doorId; static glm::vec3 car0(0); static int carAt = 0, carDone = 0;
        if (landCheckAt && frame == landCheckAt + 10) {   // on a flat floor (the software driver of the CI machine stalls in long Plays on a landscape)
          for (auto it = ed.L().actors.begin(); it != ed.L().actors.end();) { if (it->type == "Landscape") it = ed.L().actors.erase(it); else ++it; }
          { glm::vec3 fp(0, -0.5f, 0); pge::Actor& fl = ed.addActor("StaticMesh", "Cube", &fp); fl.p = fp; fl.s = {120, 1, 120}; fl.name = "Ground"; }
          pge::Actor* la = nullptr; float gy = 0;
          glm::vec3 at(4, gy + 1.4f, 0); pge::Actor& car = ed.addActor("Vehicle", "", &at); carId = car.id;
          check(car.vehicle.enabled && car.physics.simulate && ed.P.materials.count("M_Tire"), "Place Actors > Vehicle: a car (a body, a cabin, 4 wheels)");
          glm::vec3 dp(-4, gy + 1.2f, 0); (void)la; pge::Actor& door = ed.addActor("StaticMesh", "Cube", &dp); door.s = {1, 2, 0.1f}; door.physics.simulate = true; door.physics.mass = 15; doorId = door.id;
          glm::vec3 hp = dp + glm::vec3(-0.5f, 0, 0); pge::Actor& hinge = ed.addActor("PhysicsConstraint", "", &hp); hinge.joint.a = doorId; ed.sel = carId; ed.touch();
          ed.camPos = {4, gy + 4, 9}; ed.camYaw = 0; ed.camPitch = -0.35f; ed.shotFile = mtest + "/vehicle-editor.bmp"; }
        if (landCheckAt && frame == landCheckAt + 14) { ed.L().world.gameMode = "ThirdPerson"; for (auto& a : ed.L().actors) if (a.type == "PlayerStart") a.p = {0, 12, 8}; ed.touch(); ed.play(); }
        if (landCheckAt && frame > landCheckAt + 14 && !carAt && ed.game && ed.game->gameTime() >= 1.5) { carAt = frame; std::string cid = ed.game->find(ed.actor(carId) ? ed.actor(carId)->name : "");
          check(!cid.empty() && ed.game->gameplay("vehicle", cid, "{\"enter\":true}") == "1", "Play: the player gets in the car"); car0 = ed.game->worldPos(cid);
          SDL_Event k{}; k.type = SDL_KEYDOWN; k.key.keysym.scancode = SDL_SCANCODE_W; ed.game->event(k);
          for (int i = 0; i < 20; i++) { float x = car0.x - 3 + (i % 5) * 1.5f, z = car0.z + 2.5f + (i / 5) * 1.2f; auto h = nlohmann::json::parse(ed.game->gameplay("raycast", nlohmann::json{{"from", {x, car0.y + 20, z}}, {"to", {x, car0.y - 40, z}}, {"ignorePlayer", true}}.dump(), "").c_str(), nullptr, false);
            if (h.is_object()) ed.game->gameplay("decal", nlohmann::json{{"position", h["p"]}, {"normal", h["n"]}, {"type", i % 3 == 0 ? "bullet" : i % 3 == 1 ? "blood" : "scorch"}, {"size", i % 3 == 0 ? 0.5 : 1.2}}.dump(), ""); } }
        if (carAt && frame == carAt + 2) ed.shotFile = mtest + "/decals.bmp";
        if (carAt && !carDone && ed.game && ed.game->gameTime() >= 4.5) { carDone = frame; std::string cid = ed.game->find(ed.actor(carId) ? ed.actor(carId)->name : ""); glm::vec3 p = ed.game->worldPos(cid);
          check(glm::length(glm::vec2(p.x - car0.x, p.z - car0.z)) > 5, "…W drives it (" + std::to_string(glm::length(glm::vec2(p.x - car0.x, p.z - car0.z))) + " m)");
          check(ed.game->decalCount() == 20, "…decals (blood, bullet holes, scorch) drawn"); ed.shotFile = mtest + "/vehicle-play.bmp"; }
        if (carDone && frame == carDone + 4) ed.stopPlay();
        // Foliage painted with the mouse, a flag of cloth, a wall that breaks: placed from Place Actors, then played
        static std::string folId, wallId, flagId; static int worldAt = 0, painted = 0; static int rendAt = 0, giWait = 0, tris1 = 0;
        if (carDone && frame == carDone + 8) { worldAt = frame; ed.sel.clear();
          glm::vec3 at(0, 0, -6); pge::Actor& fo = ed.addActor("Foliage", "", &at); folId = fo.id; check(fo.fol && fo.fol->types.size() == 1, "Place Actors > Foliage: a Foliage actor with one kind");
          fo.fol->types[0].mesh = "Cone"; fo.fol->types[0].density = 0.8f; fo.fol->types[0].wind = 0.6f; ed.folType = 0; ed.folTool = 0; ed.folRadius = 4; ed.sel = folId;
          glm::vec3 wp(-3, 0, -3); pge::Actor& w = ed.addActor("DestructibleWall", "", &wp); wallId = w.id; check(w.destructible.enabled && w.destructible.pieces >= 8, "Place Actors > Destructible Wall: a wall that breaks");
          glm::vec3 cp(3, 3.5f, -3); pge::Actor& fl = ed.addActor("Cloth", "", &cp); flagId = fl.id; fl.p = cp; fl.cloth.wind = 1; ed.sel = folId; ed.touch();
          ed.camPos = {0, 9, 8}; ed.camYaw = 0; ed.camPitch = -0.7f; ImGui::SetWindowFocus("Viewport"); }
        if (worldAt && frame == worldAt + 4) mouse2(ed.vpX + ed.vpW * 0.4f, ed.vpY + ed.vpH * 0.6f);
        if (worldAt && frame == worldAt + 6) mouse2(ed.vpX + ed.vpW * 0.4f, ed.vpY + ed.vpH * 0.6f, SDL_BUTTON_LEFT, true);
        if (worldAt && frame > worldAt + 6 && frame < worldAt + 30) mouse2(ed.vpX + ed.vpW * (0.4f + (frame - worldAt - 6) * 0.01f), ed.vpY + ed.vpH * 0.6f);
        if (worldAt && frame == worldAt + 30) mouse2(ed.vpX + ed.vpW * 0.64f, ed.vpY + ed.vpH * 0.6f, SDL_BUTTON_LEFT, false, true);
        if (worldAt && frame == worldAt + 33) { pge::Actor* fo = ed.actor(folId); painted = fo && fo->fol ? fo->fol->count() : 0;
          check(painted > 15, "Foliage: holding the mouse on the ground paints copies along the stroke (" + std::to_string(painted) + ")"); check(ed.canUndo(), "…one undo step");
          ed.folTool = -1; ed.sel = flagId; }
        if (worldAt && frame == worldAt + 35) ed.shotFile = mtest + "/world-editor.bmp";
        if (worldAt && frame == worldAt + 38) { ed.sel.clear(); ed.play(); }
        if (worldAt && frame == worldAt + 50 && ed.game) { std::string wid = ed.game->find(ed.actor(wallId) ? ed.actor(wallId)->name : "");
          ed.game->gameplay("damage", nlohmann::json(wid).dump(), nlohmann::json{{"amount", 1000}, {"point", {-3, 1.5f, -2.8f}}}.dump()); }
        if (worldAt && frame == worldAt + 54 && ed.game) { int pieces = 0; std::string nm = ed.actor(wallId) ? ed.actor(wallId)->name : ""; check(ed.game->find(nm).empty() && !ed.game->find(nm + " piece").empty(), "Play: enough damage breaks the wall into pieces");
          std::string fid = ed.game->find(ed.actor(flagId) ? ed.actor(flagId)->name : ""); auto b = nlohmann::json::parse(ed.game->gameplay("clothPoint", fid, "-1"), nullptr, false);
          check(b.is_array() && b[1].get<float>() < 3.5f - 1.0f, "Play: the flag hangs and moves in the wind"); (void)pieces; ed.shotFile = mtest + "/world-play.bmp"; }
        if (worldAt && frame == worldAt + 58) ed.stopPlay();
        if (worldAt && frame == worldAt + 62) { pge::Actor* fo = ed.actor(folId); check(fo && fo->fol && fo->fol->count() == painted, "after Play the painted foliage is still there");
          rendAt = frame + 2; }
        // the renderer: far meshes with fewer triangles (LOD), what a wall hides not drawn (occlusion), light bounced off walls (GI)
        auto cube = [&](glm::vec3 p, glm::vec3 sc, const std::string& mat = "") { pge::Actor& c = ed.addActor("StaticMesh", "Cube", &p); c.p = p; c.s = sc; if (!mat.empty()) c.material = mat; return c.id; };
        if (rendAt && frame == rendAt) { auto& A = ed.L().actors; for (auto it = A.begin(); it != A.end();) { if (it->type != "DirectionalLight" && it->type != "PlayerStart") it = A.erase(it); else ++it; }
          ed.sel.clear(); cube({0, -0.5f, -60}, {30, 1, 140}); for (int i = 0; i < 40; i++) { glm::vec3 at(0, 1, -6.f - i * 5.f); pge::Actor& b = ed.addActor("StaticMesh", "Sphere", &at); b.p = at; b.s = glm::vec3(2); }
          ed.R.quality.occlusion = false; ed.camPos = {0, 2, 5}; ed.camYaw = 0; ed.camPitch = 0; ed.touch(); }
        if (rendAt && frame == rendAt + 4) { check(ed.R.lodDraws >= 20, "LOD: far spheres are drawn with fewer triangles (" + std::to_string(ed.R.lodDraws) + " of 40)"); tris1 = ed.R.triangles; ed.R.quality.lod = false; ed.shotFile = mtest + "/lod-on.bmp"; }
        if (rendAt && frame == rendAt + 6) { check(ed.R.triangles > tris1 * 1.5, "…far fewer triangles drawn (" + std::to_string(tris1) + " instead of " + std::to_string(ed.R.triangles) + ")"); ed.shotFile = mtest + "/lod-off.bmp"; }
        if (rendAt && frame == rendAt + 8) { double dd = 0; cornerLum(mtest + "/lod-on.bmp", &dd, mtest + "/lod-off.bmp"); check(dd < 2.5, "…and it looks the same (" + std::to_string(dd) + " per pixel)"); ed.R.quality.lod = true;
          cube({0, 10, -3}, {60, 30, 1}); ed.R.quality.occlusion = true; ed.touch(); }
        if (rendAt && frame == rendAt + 16) { check(ed.R.occluded >= 30, "Occlusion: what is behind a wall isn't drawn (" + std::to_string(ed.R.occluded) + " of 40)"); ed.shotFile = mtest + "/occ-on.bmp"; }
        if (rendAt && frame == rendAt + 17) ed.R.quality.occlusion = false;
        if (rendAt && frame == rendAt + 19) ed.shotFile = mtest + "/occ-off.bmp";
        if (rendAt && frame == rendAt + 21) { double dd = 0; cornerLum(mtest + "/occ-on.bmp", &dd, mtest + "/occ-off.bmp"); check(dd < 0.5, "…the picture is the same (" + std::to_string(dd) + " per pixel)"); ed.R.quality.occlusion = true;
          ed.camPos = {0, 4, -4.6f}; }   // past the wall: they are in view again
        if (rendAt && frame == rendAt + 25) check(ed.R.occluded == 0, "…the wall behind the camera: all drawn again (" + std::to_string(ed.R.occluded) + " hidden)");
        static glm::vec3 roomC(0);
        if (rendAt && frame == rendAt + 27) { auto& A = ed.L().actors; for (auto it = A.begin(); it != A.end();) { if (it->type != "DirectionalLight" && it->type != "PlayerStart") it = A.erase(it); else ++it; }
          std::string red = ed.newMaterial("M_RedWall"); ed.P.materials[red].color = {0.9f, 0.05f, 0.05f}; ed.P.materials[red].roughness = 0.9f;
          cube({0, -0.5f, 0}, {24, 1, 24}); cube({3, 2, 0}, {0.4f, 4, 10}, red);
          roomC = {-6, 1.6f, 0}; cube(roomC + glm::vec3(0, 1.75f, 0), {5.6f, 0.3f, 5.6f}); cube(roomC + glm::vec3(2.65f, 0, 0), {0.3f, 3.5f, 5.6f}); cube(roomC + glm::vec3(-2.65f, 0, 0), {0.3f, 3.5f, 5.6f});
          cube(roomC + glm::vec3(0, 0, 2.65f), {5.6f, 3.5f, 0.3f}); cube(roomC + glm::vec3(0, 0, -2.65f), {5.6f, 3.5f, 0.3f});
          ed.L().world.gi = false; ed.camPos = {-1, 5, 12}; ed.camYaw = 0; ed.camPitch = -0.35f; ed.touch(); }
        if (rendAt && frame == rendAt + 30) ed.shotFile = mtest + "/gi-off.bmp";
        if (rendAt && frame == rendAt + 32) { ed.L().world.gi = true; giWait = frame; }
        if (giWait && frame > giWait && (ed.R.giFinished() || frame > giWait + 4000) && giWait > 0) {
          check(ed.R.giFinished(), "Global Illumination: worked out (" + std::to_string(ed.R.giDone()) + " of " + std::to_string(ed.R.giTotal()) + " probes, " + std::to_string(frame - giWait) + " frames)");
          glm::vec3 byRed = ed.R.giAt({2.2f, 0.4f, 0}, {1, 0, 0}), open = ed.R.giAt({-1, 0.4f, 6}, {1, 0, 0}), inRoom = ed.R.giAt(roomC, {0, 1, 0}), outside = ed.R.giAt({-1, 1.6f, 6}, {0, 1, 0});
          auto f3 = [](glm::vec3 v) { char b[64]; std::snprintf(b, sizeof b, "%.2f %.2f %.2f", v.x, v.y, v.z); return std::string(b); };
          check(byRed.r > byRed.g * 1.6f && byRed.r > open.r * 0.5f, "…a red wall lights what is by it red (" + f3(byRed) + ", in the open " + f3(open) + ")");
          check(glm::length(inRoom) < glm::length(outside) * 0.35f, "…inside a closed room it is dark (" + f3(inRoom) + ", outside " + f3(outside) + ")");
          ed.shotFile = mtest + "/gi-on.bmp"; giWait = -frame; }
        if (giWait < 0 && frame == -giWait + 3) { double dd = 0; cornerLum(mtest + "/gi-on.bmp", &dd, mtest + "/gi-off.bmp"); check(dd > 1.0, "…and the picture shows it (" + std::to_string(dd) + " per pixel)");
          { auto& w = ed.L().world; pge::Level back; bool kept = w.giBake && w.giBake->valid() && pge::levelFromJson(pge::levelToJson(ed.L()), back) && back.world.giBake && back.world.giBake->valid() && back.world.giBake->data.size() == w.giBake->data.size();
            check(kept, "…kept with the level (saved: a game starts with it, nothing to work out)"); ed.play(); } }
        if (giWait < 0 && frame == -giWait + 6) { check(ed.playing && ed.R.giFinished(), "…Play: the light is there from the first frame"); ed.stopPlay();
          // Platforms > Linux and macOS: the game for those systems, zipped with its program executable
          for (std::string tg : {"Linux", "macOS", "Windows"}) { std::string lw = tg; for (char& ch : lw) ch = (char)std::tolower((unsigned char)ch);
            if (tg != pge::hostPlatform() && !fs::exists(fs::u8path(pge::exeDir()) / "players" / lw)) { log += "skip Package " + tg + " (no player for it next to the editor)\n"; continue; }
            ed.packageProject(false, tg); std::string nm = pge::sanitizeName(ed.P.name); check(ed.packageOk, "Platforms > " + tg + ": packaged");
            if (tg == "Windows") { check(fs::exists(fs::u8path(ed.packageDir) / fs::u8path(nm + ".exe")) && fs::exists(fs::u8path(ed.packageDir) / "game.pge.json"), "…" + nm + ".exe and its data"); continue; }
            std::vector<pge::ZipEntry> zs; bool rd = pge::readZip(ed.packageZip, zs); bool crc = rd && !zs.empty(); for (auto& z : zs) crc &= z.crcOk;
            std::string exeName = tg == "macOS" ? ed.P.name + ".app/Contents/MacOS/" + nm : nm + "/" + nm; uint32_t mode = 0; bool data = false, plist = false;
            for (auto& z : zs) { if (z.name == exeName) mode = z.mode; if (z.name == (tg == "macOS" ? ed.P.name + ".app/Contents/Resources/game.pge.json" : nm + "/game.pge.json")) data = true; if (z.name == ed.P.name + ".app/Contents/Info.plist") plist = true; }
            check(crc && (mode & 0777) == 0755 && data && (tg != "macOS" || plist), "…" + fs::u8path(ed.packageZip).filename().u8string() + ": " + std::to_string(zs.size()) + " files, the program executable (" + std::to_string(mode & 0777) + " octal " + [&] { char b[8]; std::snprintf(b, 8, "%o", mode & 0777); return std::string(b); }() + ")" + (tg == "macOS" ? ", an app with Info.plist" : ""));
            if (tg == "Linux") { std::vector<pge::ZipEntry> z2 = zs; bool sh = false; for (auto& z : z2) if (z.name == nm + "/" + nm + ".sh") sh = (z.mode & 0777) == 0755; check(sh, "…and " + nm + ".sh to start it"); } }
        }
        // camera effects and anti-aliasing, each looked at in the viewport: edges smoother (less change from pixel to pixel), eye adaptation,
        // depth of field, motion blur, a colour lookup table (one that swaps red and green turns the red wall green), sun shafts and lens flare
        struct St { double mean = 0, grad = 0, steps = 0, mids = 0; };   // steps: hard edges; mids: pixels part way across an edge (smoothed)
        auto stats = [&](const std::string& f) { St r; SDL_Surface* s0 = SDL_LoadBMP(f.c_str()); if (!s0) return r; SDL_Surface* s = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(s0); if (!s) return r;
          auto L = [&](int x, int y) { const Uint8* q = (const Uint8*)s->pixels + y * s->pitch + x * 4; return 0.2126 * q[0] + 0.7152 * q[1] + 0.0722 * q[2]; }; long n = 0;
          for (int y = std::max(ry + 30, 0); y < std::min(ry + rh - 5, s->h - 1); y++) for (int x = std::max(rx + 4, 0); x < std::min(rx + rw - 5, s->w - 1); x++) { double l = L(x, y); double gx = std::abs(L(x + 1, y) - l), gy = std::abs(L(x, y + 1) - l); r.mean += l; r.grad += gx + gy; r.steps += (gx > 40) + (gy > 40);
            if (x > rx + 4 && y > ry + 30) { auto mid = [](double a, double b, double c) { return std::abs(b - a) > 6 && std::abs(b - c) > 6 && ((b > a && b < c) || (b < a && b > c)); };
              r.mids += mid(L(x - 1, y), l, L(x + 1, y)) + mid(L(x, y - 1), l, L(x, y + 1)); }
            n++; }
          SDL_FreeSurface(s); if (n) { r.mean /= n; r.grad /= n; } return r; };
        auto f2 = [](double v) { char b[32]; std::snprintf(b, sizeof b, "%.2f", v); return std::string(b); };
        const int G0 = -giWait; static float keepYaw = 0, keepExpo = 1; static int keepMsaa = 4;
        static pge::PostProcess dummyPQ; pge::PostProcess& PQ = giWait < 0 ? ed.L().world.post : dummyPQ;
        if (giWait < 0 && frame == G0 + 8) { ed.wPackage = false; ed.sel.clear(); ed.showGrid = false; ed.showIcons = false; ed.aaForced = true; ed.R.quality.aa = pge::Renderer::AA_OFF; PQ = pge::PostProcess(); keepYaw = ed.camYaw; keepExpo = ed.L().world.exposure; ed.shotFile = mtest + "/pfx-off.bmp"; }
        if (giWait < 0 && frame == G0 + 10) { keepMsaa = ed.R.quality.msaa; ed.R.quality.msaa = 4; ed.R.quality.aa = pge::Renderer::AA_MSAA; ed.shotFile = mtest + "/pfx-msaa.bmp"; }
        if (giWait < 0 && frame == G0 + 12) { ed.R.quality.aa = pge::Renderer::AA_FXAA; ed.shotFile = mtest + "/pfx-fxaa.bmp"; }
        if (giWait < 0 && frame == G0 + 14) ed.R.quality.aa = pge::Renderer::AA_TAA;
        if (giWait < 0 && frame == G0 + 24) ed.shotFile = mtest + "/pfx-taa.bmp";
        if (giWait < 0 && frame == G0 + 26) { St off = stats(mtest + "/pfx-off.bmp"), ms = stats(mtest + "/pfx-msaa.bmp"), fx = stats(mtest + "/pfx-fxaa.bmp"), ta = stats(mtest + "/pfx-taa.bmp");
          check(ms.mids > off.mids * 1.25, "Anti-aliasing: MSAA smooths the edges (" + f2(off.mids) + " → " + f2(ms.mids) + " pixels part way across them)");
          check(fx.mids > off.mids * 1.25, "…FXAA smooths them (" + f2(fx.mids) + ")"); check(ta.mids > off.mids * 1.25, "…TAA smooths them (" + f2(ta.mids) + ")");
          check(std::abs(ta.mean - off.mean) < off.mean * 0.06 + 1, "…TAA keeps the picture as bright (" + f2(off.mean) + " → " + f2(ta.mean) + ")");
          ed.R.quality.aa = pge::Renderer::AA_MSAA; PQ.tonemapper = 1; ed.shotFile = mtest + "/pfx-agx.bmp"; }
        if (giWait < 0 && frame == G0 + 28) { double dd = 0; cornerLum(mtest + "/pfx-agx.bmp", &dd, mtest + "/pfx-msaa.bmp"); check(dd > 1.0, "Tonemapper: AgX changes how light is shown (" + f2(dd) + " per pixel)");
          PQ.tonemapper = 0; ed.L().world.exposure = keepExpo * 0.2f; ed.shotFile = mtest + "/pfx-dark.bmp"; }
        if (giWait < 0 && frame == G0 + 30) PQ.autoExposure = 1;
        if (giWait < 0 && frame == G0 + 33) ed.shotFile = mtest + "/pfx-ae.bmp";
        if (giWait < 0 && frame == G0 + 35) { St d = stats(mtest + "/pfx-dark.bmp"), a = stats(mtest + "/pfx-ae.bmp");
          check(a.mean > d.mean * 1.3, "Auto Exposure: a dark picture is brightened by the eyes (" + f2(d.mean) + " → " + f2(a.mean) + ", as set: " + f2(stats(mtest + "/pfx-msaa.bmp").mean) + ")");
          ed.L().world.exposure = keepExpo; PQ = pge::PostProcess(); PQ.dof = 1; PQ.focusDistance = 0.3f; PQ.focusRange = 0; }
        if (giWait < 0 && frame == G0 + 37) ed.shotFile = mtest + "/pfx-dof.bmp";
        if (giWait < 0 && frame == G0 + 39) { St m = stats(mtest + "/pfx-msaa.bmp"), d = stats(mtest + "/pfx-dof.bmp"); check(d.steps < m.steps * 0.3, "Depth of Field: what is away from the focus is blurred (" + f2(m.steps) + " → " + f2(d.steps) + " hard edges)");
          PQ = pge::PostProcess(); PQ.motionBlur = 1; }
        if (giWait < 0 && frame >= G0 + 39 && frame <= G0 + 52) ed.camYaw += 0.03f;
        if (giWait < 0 && frame == G0 + 44) ed.shotFile = mtest + "/pfx-mb.bmp";
        if (giWait < 0 && frame == G0 + 46) PQ.motionBlur = 0;
        if (giWait < 0 && frame == G0 + 50) ed.shotFile = mtest + "/pfx-rot.bmp";
        if (giWait < 0 && frame == G0 + 53) { St a = stats(mtest + "/pfx-rot.bmp"), b = stats(mtest + "/pfx-mb.bmp"); check(b.steps < a.steps * 0.5, "Motion Blur: the camera turning smears the picture (" + f2(a.steps) + " → " + f2(b.steps) + " hard edges)");
          ed.camYaw = keepYaw; PQ = pge::PostProcess();
          fs::path tx = fs::u8path(ed.P.path).parent_path() / "Textures"; std::error_code ec; fs::create_directories(tx, ec);
          SDL_Surface* lut = SDL_CreateRGBSurfaceWithFormat(0, 1024, 32, 32, SDL_PIXELFORMAT_RGBA32);   // red and green swapped
          for (int y = 0; y < 32; y++) for (int x = 0; x < 1024; x++) { Uint8* q = (Uint8*)lut->pixels + y * lut->pitch + x * 4; int r = x % 32, b = x / 32, g = y;
            q[0] = (Uint8)(g * 255 / 31); q[1] = (Uint8)(r * 255 / 31); q[2] = (Uint8)(b * 255 / 31); q[3] = 255; }
          SDL_SaveBMP(lut, (tx / "SwapRG.bmp").u8string().c_str()); SDL_FreeSurface(lut); PQ.lut = "Textures/SwapRG.bmp"; }
        if (giWait < 0 && frame == G0 + 55) ed.shotFile = mtest + "/pfx-lut.bmp";
        if (giWait < 0 && frame == G0 + 57) { Px a = look(mtest + "/pfx-msaa.bmp"), b = look(mtest + "/pfx-lut.bmp");
          check(b.green > a.green + 1500 && b.red < a.red, "Color Lookup (LUT): a table that swaps red and green turns the red wall green (" + std::to_string(a.green) + " → " + std::to_string(b.green) + " green px)");
          ed.exportNeutralLut(); PQ.lut = "Textures/NeutralLUT.png"; }
        if (giWait < 0 && frame == G0 + 59) ed.shotFile = mtest + "/pfx-lutn.bmp";
        if (giWait < 0 && frame == G0 + 61) { double dd = 0; cornerLum(mtest + "/pfx-lutn.bmp", &dd, mtest + "/pfx-msaa.bmp"); check(dd < 2.5, "…Export Neutral LUT: a table that changes nothing (" + f2(dd) + " per pixel)");
          PQ = pge::PostProcess(); PQ.sunShafts = 2; PQ.lensFlare = 2; PQ.sharpen = 0.5f; PQ.lift = glm::vec3(0.02f); PQ.gain = glm::vec3(1.05f); }
        if (giWait < 0 && frame == G0 + 63) ed.shotFile = mtest + "/pfx-shafts.bmp";
        if (giWait < 0 && frame == G0 + 65) { St a = stats(mtest + "/pfx-shafts.bmp"); check(a.mean > 5 && a.mean < 250 && std::isfinite(a.mean), "Sun shafts, lens flare, sharpen, lift / gain: a picture (" + f2(a.mean) + ")");
          { pge::Level lv; lv.world.post = PQ; lv.world.post.lut = "Textures/X.png"; pge::Level back; check(pge::levelFromJson(pge::levelToJson(lv), back) && back.world.post.sunShafts == 2 && back.world.post.lift == glm::vec3(0.02f) && back.world.post.lut == "Textures/X.png", "…kept with the level"); }
          PQ = pge::PostProcess(); }
        // screen space reflections and bounced light, dynamic global illumination
        static uint64_t giU0 = 0; static glm::vec3 keepSun(1);
        if (giWait < 0 && frame == G0 + 67) { ed.L().world.ssr = false; ed.L().world.ssgi = 0; ed.shotFile = mtest + "/ss-off.bmp"; }
        if (giWait < 0 && frame == G0 + 69) { ed.L().world.ssr = true; ed.L().world.ssrMaxRoughness = 1; }
        if (giWait < 0 && frame == G0 + 72) ed.shotFile = mtest + "/ss-ssr.bmp";
        if (giWait < 0 && frame == G0 + 74) { double dd = 0; cornerLum(mtest + "/ss-ssr.bmp", &dd, mtest + "/ss-off.bmp");
          check(dd > 0.12, "Screen Space Reflections: surfaces mirror what is on screen (" + f2(dd) + " per pixel)"); ed.L().world.ssr = false; ed.L().world.ssrMaxRoughness = 0.6f; ed.L().world.ssgi = 1; }
        if (giWait < 0 && frame == G0 + 80) ed.shotFile = mtest + "/ss-ssgi.bmp";
        if (giWait < 0 && frame == G0 + 82) { double dd = 0; cornerLum(mtest + "/ss-ssgi.bmp", &dd, mtest + "/ss-off.bmp");
          check(dd > 0.15, "Screen Space GI: light bounced from what is on screen (" + f2(dd) + " per pixel)"); ed.L().world.ssgi = 0; }
        // global illumination worked out again (it was, after Play): then it rests; the sun's colour changes: again; dynamic: all the time
        static int rs = -1;
        if (giWait < 0 && rs < 0 && frame > G0 + 84 && (ed.R.giFinished() || frame > G0 + 2500)) { rs = frame; giU0 = ed.R.giUpdates(); }
        if (giWait < 0 && rs > 0 && frame == rs + 4) { check(ed.R.giUpdates() == giU0, "Global Illumination: done, it rests while nothing changes");
          for (auto& a : ed.L().actors) if (a.type == "DirectionalLight") { keepSun = a.light.color; a.light.color = glm::vec3(1, 0.45f, 0.2f); } giU0 = ed.R.giUpdates(); }
        if (giWait < 0 && rs > 0 && frame == rs + 90) { check(ed.R.giUpdates() > giU0, "…the sun's colour changed: worked out again (" + std::to_string(ed.R.giUpdates() - giU0) + " probes)");
          for (auto& a : ed.L().actors) if (a.type == "DirectionalLight") a.light.color = keepSun; ed.L().world.giDynamic = true; }
        if (giWait < 0 && rs > 0 && frame == rs + 94) giU0 = ed.R.giUpdates();
        if (giWait < 0 && rs > 0 && frame == rs + 160) { check(ed.R.giUpdates() > giU0, "…Dynamic: worked out all the time (" + std::to_string(ed.R.giUpdates() - giU0) + " probes in 66 frames)");
          ed.L().world.giDynamic = false; ed.aaForced = false; ed.R.quality.msaa = keepMsaa; ed.showGrid = true; ed.showIcons = true; }
        // visual effects: a Particle System actor from a ready made one (Fire) burns in the viewport (its glow, its light), the VFX Editor plays it, an explosion
        auto warm = [&](const std::string& f) { int n = 0; SDL_Surface* s0 = SDL_LoadBMP(f.c_str()); if (!s0) return 0; SDL_Surface* sf = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(s0); if (!sf) return 0;
          for (int y = std::max(ry, 0); y < std::min(ry + rh, sf->h); y++) for (int x = std::max(rx, 0); x < std::min(rx + rw, sf->w); x++) { const Uint8* q = (const Uint8*)sf->pixels + y * sf->pitch + x * 4; n += q[0] > 150 && q[0] > q[2] + 70 && q[1] > q[2] + 20; }
          SDL_FreeSurface(sf); return n; };
        static std::string fireId;
        if (giWait < 0 && rs > 0 && frame == rs + 162) { ed.sel.clear(); ed.showGrid = false; ed.showIcons = false; ed.shotFile = mtest + "/vfx-before.bmp"; }
        if (giWait < 0 && rs > 0 && frame == rs + 164) { pge::Actor& fa = ed.addActor("ParticleSystem", "Fire"); fireId = fa.id; fa.s = glm::vec3(1.5f); ed.touch();
          check(ed.P.vfx.count("NS_Fire") == 1 && fa.particles.system == "NS_Fire", "Place Actors > Visual Effects > Fire: a Particle System actor and NS_Fire in the project"); }
        if (giWait < 0 && rs > 0 && frame == rs + 176) { ed.vfxTick(0.3f); ed.shotFile = mtest + "/vfx-fire.bmp"; }
        if (giWait < 0 && rs > 0 && frame == rs + 178) { int a = warm(mtest + "/vfx-before.bmp"), b = warm(mtest + "/vfx-fire.bmp");
          check(ed.edVfx.particles() > 30 && ed.R.particlesDrawn > 0, "the fire plays in the viewport (" + std::to_string(ed.edVfx.particles()) + " particles, " + std::to_string(ed.R.particlesDrawn) + " drawn)");
          check(b > a + 400, "…and burns: glowing flames on screen (" + std::to_string(a) + " → " + std::to_string(b) + " fire coloured px)");
          ed.vfxOpen = "NS_Fire"; ed.vfxSel = 0; ed.wVfx = true; }
        if (giWait < 0 && rs > 0 && frame == rs + 186) ed.shotFile = mtest + "/vfx-editor.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 188) { check(ed.vfxPrev.particles() > 30, "the VFX Editor plays it in its preview (" + std::to_string(ed.vfxPrev.particles()) + " particles)"); ed.wVfx = false;
          if (pge::Actor* f = ed.actor(fireId)) f->particles.system = ed.newVfx("Explosion"); ed.touch(); }
        if (giWait < 0 && rs > 0 && frame == rs + 191) ed.shotFile = mtest + "/vfx-explosion.bmp";
        static std::vector<std::string> allIds, hidden; static int drawnMin = 1 << 30;
        auto group = [&](int g) {   // the ready made systems, 5 at a time in front of the camera (what stands in the way hidden, not the floor)
          for (auto& id : allIds) { ed.sel = id; ed.deleteSelected(); } allIds.clear();
          glm::vec3 fw(-std::sin(ed.camYaw), 0, -std::cos(ed.camYaw)), rt(std::cos(ed.camYaw), 0, -std::sin(ed.camYaw)); const auto& all = pge::vfxPresets();
          for (int k = 0; k < 5 && g * 5 + k < (int)all.size(); k++) { const std::string& pr = all[g * 5 + k]; glm::vec3 at = ed.camPos + fw * 8.f + rt * ((k - 2.f) * 2.6f); at.y = 0.3f;
            if (pr == "Rain" || pr == "Snow") at = ed.camPos + fw * 8.f + rt * ((k - 2.f) * 2.6f) - glm::vec3(0, ed.camPos.y, 0);
            pge::Actor& x = ed.addActor("ParticleSystem", pr, &at); x.p = at; if (pr == "Rain" || pr == "Snow" || pr == "Dust") x.s = glm::vec3(0.12f); allIds.push_back(x.id); }
          ed.sel.clear(); ed.touch(); };
        if (giWait < 0 && rs > 0 && frame == rs + 193) { check(ed.edVfx.particles() > 20, "an explosion (flash, fireball, smoke, debris, shockwave): " + std::to_string(ed.edVfx.particles()) + " particles");
          ed.sel = fireId; ed.deleteSelected();
          for (auto& a : ed.L().actors) if (a.type == "StaticMesh" && a.s.x * a.s.z < 50) { if (a.visible) hidden.push_back(a.id); a.visible = false; }
          group(0); }
        for (int g = 0; g < 4; g++) {
          if (giWait < 0 && rs > 0 && frame == rs + 203 + g * 12) { ed.vfxTick(0.5f);   // half a second more of play whatever the frame rate (a fast computer runs these frames in a few ms)
            ed.shotFile = mtest + "/vfx-presets" + std::to_string(g + 1) + ".bmp"; }
          if (giWait < 0 && rs > 0 && frame == rs + 205 + g * 12) { drawnMin = std::min(drawnMin, ed.R.particlesDrawn); if (g < 3) group(g + 1); } }
        if (giWait < 0 && rs > 0 && frame == rs + 242) { check(drawnMin > 100, "the ready made systems play (" + std::to_string(drawnMin) + "+ particles drawn in each group of 5)");
          for (auto& id : allIds) { ed.sel = id; ed.deleteSelected(); } for (auto& id : hidden) if (pge::Actor* a = ed.actor(id)) a->visible = true; ed.showGrid = true; ed.showIcons = true; }
        // material graphs (like Unreal's Material Editor): every node builds a shader on this GPU, ready made ones look like they should
        // (lava glows, a checker has edges, wind moves the vertices, dissolve cuts the mesh and its shadow away), a simple material made a
        // graph looks the same, a parameter set by a script while playing shows
        static pge::Frame mgF; static pge::Camera mgCam; static std::vector<std::pair<std::string, size_t>> mgKeys; static int mgN = 0; static std::vector<pge::Material> mgMats; static std::string mgCube, mgMat; static std::vector<std::string> mgHidden, mgRow; static int mgEdges0 = 0;
        auto edges = [&](const std::string& f) { int n = 0; SDL_Surface* s0 = SDL_LoadBMP(f.c_str()); if (!s0) return 0; SDL_Surface* sf = SDL_ConvertSurfaceFormat(s0, SDL_PIXELFORMAT_RGBA32, 0); SDL_FreeSurface(s0); if (!sf) return 0;
          auto lum = [&](int x, int y) { const Uint8* q = (const Uint8*)sf->pixels + y * sf->pitch + x * 4; return 0.3f * q[0] + 0.59f * q[1] + 0.11f * q[2]; };
          for (int y = std::max(ry, 0); y < std::min(ry + rh, sf->h); y++) for (int x = std::max(rx, 0); x + 1 < std::min(rx + rw, sf->w); x++) n += std::fabs(lum(x, y) - lum(x + 1, y)) > 60; SDL_FreeSurface(sf); return n; };
        auto mgSet = [&](const char* tpl) { const pge::MgTemplate* t = pge::mgTemplate(tpl); pge::Material& m = ed.P.materials[mgMat]; m.graph = t->graph.toJson(); m.blend = t->blend; m.unlit = t->unlit; m.cutoff = t->cutoff; m.opacity = t->opacity; ed.touch(); };
        auto mgValue = [&](const char* param, float v) { pge::Material& m = ed.P.materials[mgMat]; for (auto& n : m.graph["nodes"]) if (n["values"].value("Name", std::string()) == param) n["values"]["Value"] = v; ed.touch(); };
        if (giWait < 0 && rs > 0 && frame == rs + 246) {
          for (auto& a : ed.L().actors) if (a.type == "StaticMesh" && a.s.x * a.s.z < 50 && a.visible) { mgHidden.push_back(a.id); a.visible = false; }
          ed.sel.clear(); ed.showGrid = false; ed.showIcons = false; ed.camPos = {0, 1.6f, 5}; ed.camYaw = 0; ed.camPitch = -0.12f; ed.animPaused = true; ed.animClock = 0;
          // every node on its own (its first output into Emissive Color and World Position Offset), drawn once: a program each
          std::string texFile = ed.P.materials.count("M_Grass") && !ed.P.materials["M_Grass"].baseMap.empty() ? ed.P.materials["M_Grass"].baseMap : std::string("Textures/none.png");
          pge::Frame F; F.world = ed.L().world; std::vector<std::pair<std::string, size_t>> keys; int i = 0; std::vector<pge::Material> mats;
          for (auto& d : pge::mgLibrary()) { if (d.type == "MaterialOutput") continue; pge::MatGraph g; pge::MgNode o; o.id = 1; o.type = "MaterialOutput"; pge::MgNode n; n.id = 2; n.type = d.type;
            if (d.type == "TextureSample" || d.type == "WorldAlignedTexture") n.values["Texture"] = texFile; g.nodes = {o, n}; g.nextId = 3;
            for (auto& pd : d.pins) if (pd.out) { g.links.push_back({2, pd.id, 1, "EmissiveColor"}); g.links.push_back({2, pd.id, 1, "WorldPositionOffset"}); break; }
            pge::Material m; m.graph = g.toJson(); mats.push_back(m); }
          for (auto& m : mats) { pge::DrawItem d; d.mesh = &pge::primitive("Sphere"); d.model = glm::translate(glm::mat4(1), glm::vec3((i % 10) - 4.5f, (float)(i / 10) - 3, -6)) * glm::scale(glm::mat4(1), glm::vec3(0.4f)); i++;
            pge::applyMaterial(d, m); if (d.mg) keys.push_back({m.graph["nodes"][1]["type"].get<std::string>(), d.mg->key}); F.draws.push_back(d); }
          { pge::LightItem l; l.type = 0; l.dir = glm::normalize(glm::vec3(-0.4f, -0.8f, -0.4f)); l.shadows = true; F.lights.push_back(l); }
          static pge::RenderTarget rt; ed.R.resizeTarget(rt, 320, 200); pge::Camera cam; cam.pos = {0, 0, 4}; cam.view = glm::lookAt(cam.pos, glm::vec3(0, 0, -6), glm::vec3(0, 1, 0)); cam.proj = glm::perspective(glm::radians(70.f), 1.6f, 0.1f, 100.f);
          mgF = F; mgCam = cam; mgKeys = keys; mgN = (int)mats.size(); mgMats = mats;
          mgMat = ed.newMaterial("M_MgTest"); glm::vec3 at(0, 1, 0); pge::Actor& c = ed.addActor("StaticMesh", "Cube", &at); c.p = at; c.s = glm::vec3(1.6f); c.material = mgMat; c.visible = false; mgCube = c.id; mgSet("Lava");
          }
        if (giWait < 0 && rs > 0 && frame > rs + 246 && frame < rs + 274) {   // a couple of shaders a frame (the renderer builds a few at a time)
          static pge::RenderTarget rt; ed.R.resizeTarget(rt, 320, 200); ed.R.render(mgF, mgCam, 320, 200, &rt);
          if (frame == rs + 273) { int built = 0; std::string bad; for (auto& [t, k] : mgKeys) { if (ed.R.mgBuilt(k)) built++; else bad += t + ": " + ed.R.mgError(k).substr(0, 300) + " "; }
            check(built == mgN && (int)mgKeys.size() == mgN, "Material Editor: every node builds a shader on this GPU (" + std::to_string(built) + "/" + std::to_string(mgN) + ") " + bad);
            mgF = pge::Frame(); mgMats.clear(); ed.shotFile = mtest + "/mat-none.bmp"; } }
        if (giWait < 0 && rs > 0 && frame == rs + 275) { if (pge::Actor* c = ed.actor(mgCube)) c->visible = true; ed.touch(); }
        if (giWait < 0 && rs > 0 && frame == rs + 281) ed.shotFile = mtest + "/mat-lava.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 283) { int a = warm(mtest + "/mat-none.bmp"), b = warm(mtest + "/mat-lava.bmp"); auto c = ed.P.materials[mgMat].compiled();
          check(c && ed.R.mgBuilt(c->key) && b > a + 300, "Lava: glowing cracks on the cube (" + std::to_string(a) + " → " + std::to_string(b) + " hot pixels)"); mgEdges0 = edges(mtest + "/mat-none.bmp"); mgSet("Checker"); }
        if (giWait < 0 && rs > 0 && frame == rs + 286) ed.shotFile = mtest + "/mat-checker.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 288) { int e = edges(mtest + "/mat-checker.bmp"); check(e > mgEdges0 + 150, "Checker: a chess board on the cube (" + std::to_string(mgEdges0) + " → " + std::to_string(e) + " sharp edges)");
          mgSet("Wind"); mgValue("Sway", 0.8f); if (pge::Actor* c = ed.actor(mgCube)) c->s = {0.4f, 2.6f, 0.4f}; ed.animClock = 0; }
        if (giWait < 0 && rs > 0 && frame == rs + 291) ed.shotFile = mtest + "/mat-wind0.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 293) ed.animClock = 1.4f;
        if (giWait < 0 && rs > 0 && frame == rs + 295) ed.shotFile = mtest + "/mat-wind1.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 297) { double dd = 0; cornerLum(mtest + "/mat-wind0.bmp", &dd, mtest + "/mat-wind1.bmp"); auto c = ed.P.materials[mgMat].compiled();
          check(c && c->wpo && dd > 0.3, "Wind: the vertices sway with time (World Position Offset; " + std::to_string(dd) + " per pixel)");
          mgSet("Dissolve"); mgValue("Dissolve", 0.f); if (pge::Actor* c2 = ed.actor(mgCube)) c2->s = glm::vec3(1.6f); ed.animClock = 0; }
        if (giWait < 0 && rs > 0 && frame == rs + 300) ed.shotFile = mtest + "/mat-dis0.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 302) mgValue("Dissolve", 1.3f);
        if (giWait < 0 && rs > 0 && frame == rs + 305) ed.shotFile = mtest + "/mat-dis1.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 307) { double d0 = 0, d1 = 0; cornerLum(mtest + "/mat-dis0.bmp", &d0, mtest + "/mat-none.bmp"); cornerLum(mtest + "/mat-dis1.bmp", &d1, mtest + "/mat-none.bmp");
          check(d0 > 1.0 && d1 < d0 * 0.15, "Dissolve: 0 shows the cube, 1.3 cuts it and its shadow away (" + std::to_string(d0) + " / " + std::to_string(d1) + " per pixel from no cube)");
          pge::Material& m = ed.P.materials[mgMat]; m = pge::Material(); m.name = mgMat; m.baseMap = ed.P.materials.count("M_Grass") ? ed.P.materials["M_Grass"].baseMap : ""; m.color = glm::vec3(1); m.roughness = 0.4f; ed.touch(); }
        if (giWait < 0 && rs > 0 && frame == rs + 310) ed.shotFile = mtest + "/mat-simple.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 312) ed.materialToGraph(ed.P.materials[mgMat]);
        if (giWait < 0 && rs > 0 && frame == rs + 315) ed.shotFile = mtest + "/mat-converted.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 317) { double dd = 0, d0 = 0; cornerLum(mtest + "/mat-simple.bmp", &dd, mtest + "/mat-converted.bmp"); cornerLum(mtest + "/mat-simple.bmp", &d0, mtest + "/mat-none.bmp");
          bool tex = false; for (auto& n : ed.P.materials[mgMat].graph["nodes"]) tex |= n["type"] == "TextureSample";
          check(ed.P.materials[mgMat].usesGraph() && tex && d0 > 1.0 && dd < 0.6, "Use a Node Graph: a textured material as nodes looks the same (" + std::to_string(dd) + " per pixel apart)");
          if (pge::Actor* c = ed.actor(mgCube)) c->visible = false;
          int k = 0; for (auto& t : pge::mgTemplates()) { std::string id = ed.newMaterial("M_T" + t.id); pge::Material& m = ed.P.materials[id]; m.graph = t.graph.toJson(); m.blend = t.blend; m.unlit = t.unlit; m.cutoff = t.cutoff; m.opacity = t.opacity;
            glm::vec3 at((k % 5) * 1.6f - 3.2f, 0.7f + (k / 5) * 1.5f, -1.f - (k / 5) * 1.2f); pge::Actor& c = ed.addActor("StaticMesh", k % 2 ? "Cube" : "Sphere", &at); c.p = at; c.s = glm::vec3(1.1f); c.material = id; mgRow.push_back(c.id); k++; }
          ed.animClock = 0.8f; ed.touch(); }
        if (giWait < 0 && rs > 0 && frame == rs + 321) ed.shotFile = mtest + "/mat-templates.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 323) { int built = 0, want = 0; for (auto& t : pge::mgTemplates()) { if (t.id == "Textured") continue; want++; auto c = ed.P.materials["M_T" + t.id].compiled(); built += c && ed.R.mgBuilt(c->key); }
          check(built == want, "every ready made material draws (" + std::to_string(built) + "/" + std::to_string(want) + ")");
          for (auto& id : mgRow) { ed.sel = id; ed.deleteSelected(); } mgRow.clear(); if (pge::Actor* c = ed.actor(mgCube)) c->visible = true; mgSet("Basic"); ed.play(); }
        if (giWait < 0 && rs > 0 && frame == rs + 330 && ed.game) { std::string gid = ed.game->find(ed.actor(mgCube) ? ed.actor(mgCube)->name : "");
          check(ed.game->gameplay("matParam", gid, "{\"name\":\"Color\",\"value\":\"#ff1000\"}") == "1", "Play: actor.setMaterialParam('Color', '#ff1000')"); }
        if (giWait < 0 && rs > 0 && frame == rs + 334) ed.shotFile = mtest + "/mat-param.bmp";
        if (giWait < 0 && rs > 0 && frame == rs + 336) { Px a = look(mtest + "/mat-none.bmp"), b = look(mtest + "/mat-param.bmp"); check(b.red > a.red + 400, "…the cube turns red on screen (" + std::to_string(a.red) + " → " + std::to_string(b.red) + " red pixels)"); ed.stopPlay(); }
        if (giWait < 0 && rs > 0 && frame == rs + 340) { ed.sel = mgCube; ed.deleteSelected(); for (auto& id : mgHidden) if (pge::Actor* a = ed.actor(id)) a->visible = true; ed.showGrid = true; ed.showIcons = true; ed.animPaused = false;
          std::string bad; for (auto& l : pge::logLines()) if (l.text.find("material graph's shader did not build") != std::string::npos) bad = l.text; check(bad.empty(), "no material graph failed to build " + bad.substr(0, 400)); }
        // the light: physical sky, volumetric fog, soft shadows that harden where things touch, contact shadows
        if (giWait < 0 && rs > 0 && frame >= rs + 342 && frame <= rs + 359) { pge::WorldSettings& W2 = ed.L().world;
          if (giWait < 0 && rs > 0 && frame == rs + 342) { ed.R.quality.softShadows = ed.R.quality.contactShadows = ed.R.quality.volumetric = true;
#ifndef _WIN32
            ed.R.quality.atmoSky = true;   // (the Windows runner's Mesa 24 stalls under the per pixel sky: there the CPU gradient is tested)
#endif
 W2.atmosphere = false; W2.volFog = 0; W2.shadowSoftness = 1; ed.shotFile = mtest + "/gfx-base.bmp"; }
          if (giWait < 0 && rs > 0 && frame == rs + 344) W2.atmosphere = true;
          if (giWait < 0 && rs > 0 && frame == rs + 347) ed.shotFile = mtest + "/gfx-sky.bmp";
          if (giWait < 0 && rs > 0 && frame == rs + 349) { double dd = 0; cornerLum(mtest + "/gfx-sky.bmp", &dd, mtest + "/gfx-base.bmp"); St a = stats(mtest + "/gfx-sky.bmp");
            check(dd > 1.0 && std::isfinite(a.mean) && a.mean > 5, "Physical Sky: the sky and its light from the sun's direction (" + f2(dd) + " per pixel)");
            auto L = pge::Renderer::atmoLight(glm::normalize(glm::vec3(0.3f, 0.9f, 0.2f))), S = pge::Renderer::atmoLight(glm::normalize(glm::vec3(1, 0.03f, 0)));
            check(L.skyUp.b > L.skyUp.r && S.sunTrans.r > S.sunTrans.b * 2 && L.sunTrans.g > 0.7f, "…blue sky at noon, a red sun at sunset (" + f2(S.sunTrans.r) + " / " + f2(S.sunTrans.b) + ")");
            W2.atmosphere = false; W2.volFog = 0.08f; W2.volFogHeight = 50; }
          if (giWait < 0 && rs > 0 && frame == rs + 352) ed.shotFile = mtest + "/gfx-vfog.bmp";
          if (giWait < 0 && rs > 0 && frame == rs + 354) { double dd = 0; cornerLum(mtest + "/gfx-vfog.bmp", &dd, mtest + "/gfx-base.bmp"); St a = stats(mtest + "/gfx-vfog.bmp");
            check(dd > 1.0 && std::isfinite(a.mean), "Volumetric Fog: light in the air (" + f2(dd) + " per pixel)"); W2.volFog = 0; W2.shadowSoftness = 6; }
          if (giWait < 0 && rs > 0 && frame == rs + 357) ed.shotFile = mtest + "/gfx-soft.bmp";
          if (giWait < 0 && rs > 0 && frame == rs + 359) { St a = stats(mtest + "/gfx-soft.bmp"); check(std::isfinite(a.mean) && a.mean > 5, "Soft shadows: a picture (" + f2(a.mean) + ")");
            pge::Level lv; lv.world.atmosphere = true; lv.world.haze = 2; lv.world.volFog = 0.03f; lv.world.volFogHeight = 12; lv.world.shadowSoftness = 2; pge::Level back;
            check(pge::levelFromJson(pge::levelToJson(lv), back) && back.world.atmosphere && back.world.haze == 2 && back.world.volFog == 0.03f && back.world.volFogHeight == 12 && back.world.shadowSoftness == 2, "…the sky, fog and shadows are kept with the level");
            W2.shadowSoftness = 1; bool sw = ed.R.softwareGL(); ed.R.quality.softShadows = ed.R.quality.contactShadows = ed.R.quality.volumetric = ed.R.quality.atmoSky = !sw; } }
        // volumetric clouds, height fog, a point light's shadows
        static std::string plId, plCube;
        if (giWait < 0 && rs > 0 && frame >= rs + 360 && frame <= rs + 376) { pge::WorldSettings& W2 = ed.L().world;
          if (frame == rs + 360) { ed.R.quality.clouds = true; ed.R.quality.localShadows = true; W2.clouds = 0; ed.camPitch = 0.3f; ed.shotFile = mtest + "/gfx-noclouds.bmp"; }
          if (frame == rs + 362) { W2.clouds = 0.8f; W2.cloudHeight = 300; W2.cloudThickness = 500; W2.cloudShadows = 1; }
          if (frame == rs + 364) ed.shotFile = mtest + "/gfx-clouds.bmp";
          if (frame == rs + 366) { double dd = 0; cornerLum(mtest + "/gfx-clouds.bmp", &dd, mtest + "/gfx-noclouds.bmp"); St a = stats(mtest + "/gfx-clouds.bmp");
            check(dd > 0.5 && std::isfinite(a.mean), "Volumetric Clouds: clouds in the sky and their shadows (" + f2(dd) + " per pixel)");
            pge::Level lv; lv.world.clouds = 0.6f; lv.world.cloudHeight = 2000; lv.world.fogHeightFalloff = 0.05f; lv.world.fogSunScatter = 0.4f; pge::Level back;
            check(pge::levelFromJson(pge::levelToJson(lv), back) && back.world.clouds == 0.6f && back.world.cloudHeight == 2000 && back.world.fogHeightFalloff == 0.05f && back.world.fogSunScatter == 0.4f, "…clouds and height fog are kept with the level");
            W2.clouds = 0; ed.camPitch = -0.3f; glm::vec3 at = glm::vec3(0.6f, 2.2f, 1.2f); pge::Actor& l = ed.addActor("PointLight", "", &at); l.p = at; l.light.intensity = 60; l.light.range = 15; l.light.shadows = true; plId = l.id;
            glm::vec3 cb = at + glm::vec3(0.8f, -1.0f, 0); pge::Actor& c = ed.addActor("StaticMesh", "Cube", &cb); c.p = cb; c.s = glm::vec3(0.5f); plCube = c.id; ed.touch(); }
          if (frame == rs + 369) ed.shotFile = mtest + "/gfx-plshadow.bmp";
          if (frame == rs + 371) { int tiles = ed.R.localShadowTiles(); if (pge::Actor* l = ed.actor(plId)) { l->light.shadows = false; ed.touch(); }
            check(tiles > 0 || !ed.R.localShadowsSupported(), "Point light shadows: the light has its sides in the atlas (" + std::to_string(tiles) + " light)"); }
          if (frame == rs + 373) ed.shotFile = mtest + "/gfx-plnoshadow.bmp";
          if (frame == rs + 375) { double dd = 0; cornerLum(mtest + "/gfx-plshadow.bmp", &dd, mtest + "/gfx-plnoshadow.bmp");
            check(dd > 0.2 || !ed.R.localShadowsSupported(), "…and the things round it throw shadows (" + f2(dd) + " per pixel from no shadows)");
            ed.sel = plId; ed.deleteSelected(); ed.sel = plCube; ed.deleteSelected(); bool sw = ed.R.softwareGL(); ed.R.quality.localShadows = !sw; } }
        if (giWait < 0 && rs > 0 && frame == rs + 380) {
          check(glGetError() == GL_NO_ERROR, "no OpenGL errors");
          { std::string bad; for (auto& l : pge::logLines()) if (l.text.rfind("error: shader", 0) == 0 || l.text.rfind("error: program", 0) == 0) bad = l.text; check(bad.empty(), "every shader compiles " + bad); }
          std::ofstream o(fs::u8path(mtest + "/model-result.txt")); o << (code == 0 ? "PASS\n" : "FAIL\n") << log; for (auto& l : pge::logLines()) o << "[" << l.time << "] " << l.text << "\n"; break; }
        if (landCheckAt && frame > landCheckAt + 6000) { check(false, "the gameplay part finished in time"); std::ofstream o(fs::u8path(mtest + "/model-result.txt")); o << "FAIL\n" << log; break; }
      }
      if (!ctest.empty()) {   // CI: the console version - its folder, the keyboard typing with the controller, a project made with it
        frame++; auto pad = [](int b, bool down = true) { SDL_Event e{}; e.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP; e.cbutton.button = (Uint8)b; SDL_PushEvent(&e); };
        static std::string log; auto check = [&](bool c, const std::string& what) { log += (c ? "ok   " : "FAIL ") + what + "\n"; if (!c) code = 2; };
        if (frame == 10) { int ww, wh, dw, dh; SDL_GetWindowSize(W.win, &ww, &wh); SDL_GL_GetDrawableSize(W.win, &dw, &dh); check(ww == dw && wh == dh, "window " + std::to_string(ww) + "x" + std::to_string(wh) + ", drawable " + std::to_string(dw) + "x" + std::to_string(dh) + ", ui " + std::to_string((int)ImGui::GetIO().DisplaySize.x) + "x" + std::to_string((int)ImGui::GetIO().DisplaySize.y) + " vp " + std::to_string((int)ImGui::GetMainViewport()->Size.x)); std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(ctest), ec); ed.shotFile = ctest + "/console-browser.bmp"; }
        if (frame == 14) ed.focusNameField = true;
        if (frame == 18) { check(ed.oskOpen(), "a text field opens the on-screen keyboard"); pad(SDL_CONTROLLER_BUTTON_X); }
        if (frame == 20) pad(SDL_CONTROLLER_BUTTON_X);
        if (frame == 22) { pad(SDL_CONTROLLER_BUTTON_DPAD_RIGHT); pad(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, false); }
        if (frame == 23) { pad(SDL_CONTROLLER_BUTTON_DPAD_RIGHT); pad(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, false); }
        if (frame == 24) pad(SDL_CONTROLLER_BUTTON_A);
        if (frame == 26) pad(SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
        if (frame == 27) pad(SDL_CONTROLLER_BUTTON_A);
        if (frame == 29) ed.shotFile = ctest + "/console-keyboard.bmp";
        if (frame == 31) pad(SDL_CONTROLLER_BUTTON_B);
        if (frame == 36) { check(ed.projectNameField() == "MyProjeeE", "typed with the controller: " + ed.projectNameField()); check(!ed.oskOpen(), "B closes the keyboard");
          ed.queue("newProject:FirstPerson:" + ed.projectNameField()); }
        static int vj = -1; static SDL_Joystick* vjoy = nullptr; static glm::vec3 p0, c0; static std::string moved;
        if (frame == 44) { vj = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0); vjoy = vj >= 0 ? SDL_JoystickOpen(vj) : nullptr;
          check(vjoy != nullptr, "a (virtual) controller"); for (auto& a : ed.L().actors) if (a.type == "StaticMesh" && a.name != "Floor") { moved = a.id; break; } ed.sel = moved; c0 = ed.camPos; }
        if (frame == 46 && vjoy) { p0 = ed.actor(moved)->p; SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767); SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTX, 32767); }
        if (frame == 52 && vjoy) { glm::vec3 p = ed.actor(moved)->p; check(glm::length(p - p0) > 0.05f, "RT + left stick moves the selected actor"); check(!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad), "the menus don't take the sticks meanwhile");
          SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768); SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTX, 0); }
        if (frame == 54 && vjoy) { glm::vec3 p = ed.actor(moved)->p; check(std::fabs(p.x / ed.snapTv - std::round(p.x / ed.snapTv)) < 1e-3f, "let go: on the grid"); check(ed.canUndo(), "one undo step");
          SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767); SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTY, -32767); }
        if (frame == 58 && vjoy) { check(glm::length(ed.camPos - c0) > 0.05f, "LT + left stick flies the camera"); SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768); SDL_JoystickSetVirtualAxis(vjoy, SDL_CONTROLLER_AXIS_LEFTY, 0); }
        if (frame == 59) check(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad, "the menus have the controller again");
        if (frame == 60) { check(ed.hasProject && ed.P.path.rfind(pge::documentsDir(), 0) == 0, "the project is in the console's own folder: " + ed.P.path); ed.shotFile = ctest + "/console-editor.bmp"; }
        // the main menu: Options opens it on the left, B closes it, Esc opens and closes it, and it changes the language
        if (frame == 61) { ed.homeOff = false; ed.wHome = false; pad(SDL_CONTROLLER_BUTTON_START); }
        if (frame == 63) { check(ed.wHome, "Options opens the main menu"); ed.shotFile = ctest + "/console-menu.bmp"; }
        if (frame == 65) { pad(SDL_CONTROLLER_BUTTON_B); }
        if (frame == 67) { check(!ed.wHome, "B closes the main menu"); SDL_Event k{}; k.type = SDL_KEYDOWN; k.key.keysym.sym = SDLK_ESCAPE; k.key.keysym.scancode = SDL_SCANCODE_ESCAPE; k.key.windowID = SDL_GetWindowID(W.win); SDL_PushEvent(&k); }
        if (frame == 68) { SDL_Event k{}; k.type = SDL_KEYUP; k.key.keysym.sym = SDLK_ESCAPE; k.key.keysym.scancode = SDL_SCANCODE_ESCAPE; k.key.windowID = SDL_GetWindowID(W.win); SDL_PushEvent(&k); }
        if (frame == 70) { check(ed.wHome, "Esc opens the main menu"); SDL_Event k{}; k.type = SDL_KEYDOWN; k.key.keysym.sym = SDLK_ESCAPE; k.key.keysym.scancode = SDL_SCANCODE_ESCAPE; k.key.windowID = SDL_GetWindowID(W.win); SDL_PushEvent(&k); }
        if (frame == 71) { SDL_Event k{}; k.type = SDL_KEYUP; k.key.keysym.sym = SDLK_ESCAPE; k.key.keysym.scancode = SDL_SCANCODE_ESCAPE; k.key.windowID = SDL_GetWindowID(W.win); SDL_PushEvent(&k); }
        if (frame == 73) { check(!ed.wHome, "Esc closes it again"); ed.homeOff = true; }
        if (frame == 74) { pad(SDL_CONTROLLER_BUTTON_BACK); }
        if (frame == 100) { check(ed.playing, "View plays the level"); ed.shotFile = ctest + "/console-play.bmp"; }
        if (frame == 104) pad(SDL_CONTROLLER_BUTTON_BACK);
        if (frame == 110) { check(!ed.playing, "View stops playing");
          SDL_Event q{}; q.type = SDL_QUIT; ed.dirty = true; ed.event(q); check(ed.wantsQuit() && !ed.dirty, "closing saves by itself (no question)");
          std::ofstream o(std::filesystem::u8path(ctest + "/console-result.txt")); o << (code == 0 ? "PASS\n" : "FAIL\n") << log; break; }
      }
      if (!selftest.empty()) {
        frame++;
        if (frame == 20) { ed.sel = ed.L().actors.size() > 3 ? ed.L().actors[3].id : ""; ed.queue("duplicate"); ed.queue("undo"); }
        if (frame == 30) ed.queue("play");
        if (frame == 99) ed.shotFile = selftest + "/editor-play.bmp";
        if (frame == 110) ed.queue("stop");
        if (frame == 115) ed.queue("package");
        if (frame == 124) ed.shotFile = selftest + "/editor.bmp";
        if (frame == 130) {
          int errors = 0; for (auto& l : pge::logLines()) errors += l.kind == pge::LogKind::Error;
          bool thumb = std::filesystem::exists(std::filesystem::u8path(ed.P.path).parent_path() / "Saved" / "thumbnail.bmp");
          bool ok = thumb && ed.hasProject && ed.packageOk && errors == 0 && glGetError() == GL_NO_ERROR;
          std::ofstream o(std::filesystem::u8path(selftest + "/editor-result.txt"));
          o << (ok ? "PASS" : "FAIL") << "\nproject: " << ed.P.path << "\npackage: " << ed.packageDir << "\nthumbnail: " << thumb << "\nerrors: " << errors << "\n";
          for (auto& l : pge::logLines()) o << "[" << l.time << "] " << l.text << "\n";
          code = ok ? 0 : 2; break;
        }
      }
    }
    ed.savePrefs();
  }
  pge::closeWindow(W);
  return code;
}
