// Menu bar, toolbar, viewport and the docked panels (Outliner, Details, World Settings, Content Browser, Output Log, ...).
#include "editor.h"
#include "platform.h"
#include "log.h"
#include "script.h"
#include <TextEditor.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <ImGuizmo.h>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <filesystem>
#include <algorithm>
#include <cstring>

namespace fs = std::filesystem;
namespace pge {

static const ImU32 BLUE = IM_COL32(0, 112, 224, 255), GREEN = IM_COL32(60, 200, 90, 255), RED = IM_COL32(230, 70, 70, 255);
enum Icon { IC_Save, IC_Play, IC_Stop, IC_Add, IC_Cube, IC_Script, IC_Box, IC_Gear, IC_Window, IC_Select, IC_Down };
static void drawIcon(ImDrawList* dl, ImVec2 c, float s, int ic, ImU32 col) {
  float h = s * 0.5f;
  switch (ic) {
    case IC_Save: dl->AddRect({c.x - h, c.y - h}, {c.x + h, c.y + h}, col, 2, 0, 1.6f); dl->AddRectFilled({c.x - h * 0.5f, c.y - h}, {c.x + h * 0.5f, c.y - h * 0.3f}, col); dl->AddRect({c.x - h * 0.55f, c.y + h * 0.1f}, {c.x + h * 0.55f, c.y + h}, col); break;
    case IC_Play: dl->AddTriangleFilled({c.x - h * 0.7f, c.y - h}, {c.x - h * 0.7f, c.y + h}, {c.x + h, c.y}, col); break;
    case IC_Stop: dl->AddRectFilled({c.x - h * 0.8f, c.y - h * 0.8f}, {c.x + h * 0.8f, c.y + h * 0.8f}, col, 2); break;
    case IC_Add: dl->AddCircle(c, h, col, 20, 1.6f); dl->AddLine({c.x - h * 0.5f, c.y}, {c.x + h * 0.5f, c.y}, col, 1.8f); dl->AddLine({c.x, c.y - h * 0.5f}, {c.x, c.y + h * 0.5f}, col, 1.8f); break;
    case IC_Cube: { ImVec2 t(c.x, c.y - h), l(c.x - h, c.y - h * 0.45f), r(c.x + h, c.y - h * 0.45f), m(c.x, c.y + h * 0.1f), bl(c.x - h, c.y + h * 0.55f), br(c.x + h, c.y + h * 0.55f), b(c.x, c.y + h);
      dl->AddQuad(t, r, m, l, col, 1.5f); dl->AddLine(l, bl, col, 1.5f); dl->AddLine(r, br, col, 1.5f); dl->AddLine(m, b, col, 1.5f); dl->AddLine(bl, b, col, 1.5f); dl->AddLine(br, b, col, 1.5f); break; }
    case IC_Script: { ImFont* f = ImGui::GetFont(); float fs = s * 0.95f; ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, "{ }"); dl->AddText(f, fs, {c.x - ts.x / 2, c.y - ts.y / 2}, col, "{ }"); break; }
    case IC_Box: dl->AddRect({c.x - h, c.y - h * 0.5f}, {c.x + h, c.y + h}, col, 1, 0, 1.6f); dl->AddLine({c.x - h, c.y - h * 0.5f}, {c.x - h * 0.6f, c.y - h}, col, 1.5f); dl->AddLine({c.x + h, c.y - h * 0.5f}, {c.x + h * 0.6f, c.y - h}, col, 1.5f);
      dl->AddLine({c.x - h * 0.6f, c.y - h}, {c.x + h * 0.6f, c.y - h}, col, 1.5f); dl->AddLine({c.x - h * 0.25f, c.y - h * 0.5f}, {c.x + h * 0.25f, c.y - h * 0.5f}, col, 3); break;
    case IC_Gear: dl->AddCircle(c, h * 0.45f, col, 16, 1.8f); for (int i = 0; i < 8; i++) { float a = i * 3.14159f / 4; dl->AddLine({c.x + std::cos(a) * h * 0.6f, c.y + std::sin(a) * h * 0.6f}, {c.x + std::cos(a) * h, c.y + std::sin(a) * h}, col, 2.2f); } break;
    case IC_Window: dl->AddRect({c.x - h, c.y - h * 0.8f}, {c.x + h, c.y + h * 0.8f}, col, 2, 0, 1.6f); dl->AddLine({c.x - h, c.y - h * 0.4f}, {c.x + h, c.y - h * 0.4f}, col, 1.6f); break;
    case IC_Select: dl->AddTriangleFilled({c.x - h * 0.6f, c.y - h}, {c.x - h * 0.6f, c.y + h * 0.6f}, {c.x + h * 0.6f, c.y + h * 0.15f}, col); break;
    case IC_Down: dl->AddTriangleFilled({c.x - h * 0.5f, c.y - h * 0.25f}, {c.x + h * 0.5f, c.y - h * 0.25f}, {c.x, c.y + h * 0.3f}, col); break;
  }
}
// toolbar button: icon + optional label, returns clicked
static bool toolButton(const char* id, int icon, const char* label, ImU32 col, const char* tip, bool enabled = true) {
  ImGuiStyle& st = ImGui::GetStyle(); float h = ImGui::GetFrameHeight() + 6; float lw = label ? ImGui::CalcTextSize(label).x + 8 : 0;
  ImVec2 size(h + lw, h); ImGui::BeginDisabled(!enabled); bool r = ImGui::Button(id, size); ImGui::EndDisabled();
  ImVec2 mn = ImGui::GetItemRectMin(); ImDrawList* dl = ImGui::GetWindowDrawList(); ImU32 c = enabled ? col : IM_COL32(110, 110, 110, 255);
  drawIcon(dl, {mn.x + h / 2, mn.y + h / 2}, h * 0.45f, icon, c);
  if (label) dl->AddText({mn.x + h, mn.y + (h - ImGui::GetFontSize()) / 2}, ImGui::GetColorU32(enabled ? ImGuiCol_Text : ImGuiCol_TextDisabled), label);
  if (tip && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled | ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", tip);
  (void)st; return r;
}
static bool item(const char* label, const char* sc = nullptr, bool enabled = true, bool checked = false) { return ImGui::MenuItem(edTr(label), sc, checked, enabled); }
static void section(const char* t) { ImGui::Spacing(); ImGui::TextDisabled("%s", edTr(t)); ImGui::Separator(); }

/* ------------------------------------------------------------------ menu bar (Unreal order) */
void Editor::drawMenuBar() {
  if (!ImGui::BeginMainMenuBar()) return;
  if (ImGui::Button("=  PE")) wHome = !wHome; if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", edTr("Main Menu (Esc)")); ImGui::Spacing();
  Actor* s = actor(sel);
  if (ImGui::BeginMenu(edTr("File"))) {
    section("OPEN"); if (item("New Level...", "Ctrl+N")) run("newLevel"); if (item("Open Level...", "Ctrl+O")) run("openLevel");
    section("SAVE"); if (item("Save Current Level", "Ctrl+S")) run("save"); if (item("Save All", "Ctrl+Shift+S")) run("saveAll");
    if (!console) { section("IMPORT / EXPORT"); if (item("Import Model or Picture...")) run("importAsset"); if (item("Import Into Level...")) run("importLevel"); if (item("Open Project Folder")) openInExplorer(fs::u8path(P.path).parent_path().u8string()); }
    section("PROJECT"); if (item("New Project...")) run("newProject"); if (item("Open Project...")) run("openProject"); if (item("Package Project")) run("package");
    section("PREMIUM CLOUD"); if (item("Publish to Premium Games...", nullptr, hasProject)) { wPublish = true; save(); } if (item("Team Project...", nullptr, hasProject)) wTeam = true; if (item("Premium Cloud Account / Team Projects...")) wCloud = true;
    if (ImGui::BeginMenu(edTr("Recent Projects"))) { for (auto& r : recent) if (item(fs::u8path(r).stem().stem().u8string().c_str())) { if (dirty) save(); openProjectFile(r); break; } ImGui::EndMenu(); }
    ImGui::Separator(); if (item("Exit")) run("exit");
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(edTr("Edit"))) {
    section("HISTORY"); if (item("Undo", "Ctrl+Z", canUndo())) run("undo"); if (item("Redo", "Ctrl+Y", canRedo())) run("redo");
    section("EDIT"); if (item("Cut", "Ctrl+X", s)) run("cut"); if (item("Copy", "Ctrl+C", s)) run("copy"); if (item("Paste", "Ctrl+V")) run("paste");
    if (item("Duplicate", "Ctrl+D", s)) run("duplicate"); if (item("Delete", "Delete", s)) run("delete"); if (item("Rename", "F2", s)) run("rename");
    section("CONFIGURATION"); if (item("Editor Preferences...")) run("prefs"); if (item("Project Settings...")) run("projectSettings");
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(edTr("Window"))) {
    section("LEVEL EDITOR"); ImGui::MenuItem(edTr("Place Actors"), nullptr, &wPlaceActors); ImGui::MenuItem(edTr("Outliner"), nullptr, &wOutliner); ImGui::MenuItem(edTr("Details"), nullptr, &wDetails); ImGui::MenuItem(edTr("World Settings"), nullptr, &wWorld);
    section("GENERAL"); ImGui::MenuItem(edTr("Content Browser"), "Ctrl+Space", &wContent); ImGui::MenuItem(edTr("Output Log"), nullptr, &wLog); ImGui::MenuItem(edTr("Script Editor"), nullptr, &wScripts); ImGui::MenuItem(edTr("Blueprint Editor"), nullptr, &wBlueprints); ImGui::MenuItem("VFX Editor (Particles)", nullptr, &wVfx);
    section("CINEMATICS & AI"); ImGui::MenuItem(edTr("Sequencer"), nullptr, &wSeq); ImGui::MenuItem(edTr("Behavior Tree Editor"), nullptr, &wBt); ImGui::MenuItem(edTr("State Machine Editor"), nullptr, &wSm); ImGui::MenuItem(edTr("Data Tables"), nullptr, &wTables); ImGui::MenuItem(edTr("Dialogue Editor"), nullptr, &wDlg); ImGui::MenuItem(edTr("Quest Editor"), nullptr, &wQuest); ImGui::MenuItem(edTr("Widget Designer"), nullptr, &wWidget);
    section("DEBUG"); ImGui::MenuItem(edTr("Profiler"), nullptr, &wProfiler); ImGui::MenuItem(edTr("Debugger"), nullptr, &wDebugger);
    section("LAYOUT"); if (item("Load Layout: Default")) run("resetLayout");
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(edTr("Tools"))) {
    section("SCRIPTING"); if (item("New Blueprint...")) run("newBlueprint"); if (item("New Script...")) run("newScript"); if (item("New Material...")) run("newMaterial"); if (item("Script API Reference")) run("apiRef");
    section("DEBUG"); if (item("Statistics")) run("stats"); if (item("Toggle FPS Counter", nullptr, true, showStats)) run("toggleFps");
    if (item("Profiler")) wProfiler = true; if (item("Debugger")) wDebugger = true;
    if (ImGui::BeginMenu(edTr("Stat Overlays"))) { const char* nm[] = {"fps", "unit", "gpu", "scripts", "game"}; const char* lb[] = {"Stat FPS", "Stat Unit (frame, game, draw, GPU)", "Stat GPU (render passes)", "Stat Scripts", "Stat Game (its parts)"};
      for (int i = 0; i < 5; i++) { bool on = vpStats & (1u << i); if (ImGui::MenuItem(lb[i], nullptr, on)) run(std::string("stat ") + nm[i]); } ImGui::EndMenu(); }
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(edTr("Build"))) {
    section("BUILD"); if (item("Build All Levels")) run("buildAll"); if (item("Compile Scripts", "F7")) run("compile");
    section("VERIFICATION"); if (item("Map Check")) run("mapCheck");
    section("PACKAGE"); if (item("Package Project (Windows)")) run("package");
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(edTr("Select"))) {
    section("SELECTION"); if (item("Unselect All", "Esc", s)) run("deselect"); if (item("Select Parent", nullptr, s && actor(s->parent))) run("selectParent");
    section("BY TYPE"); if (item("Select Next: Same Mesh", nullptr, s && s->type == "StaticMesh")) run("selSameMesh"); if (item("Select Next: Same Material", nullptr, s && s->type == "StaticMesh")) run("selSameMat");
    if (item("Select Next: Light")) run("selLight");
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(edTr("Actor"))) {
    section("PLACE"); if (ImGui::BeginMenu(edTr("Place Actor"))) { addMenuItems(nullptr); ImGui::EndMenu(); }
    section("TRANSFORM"); if (item("Snap to Floor", "End", s)) run("snapFloor"); if (item("Reset Location", nullptr, s)) run("resetP"); if (item("Reset Rotation", nullptr, s)) run("resetR"); if (item("Reset Scale", nullptr, s)) run("resetS");
    section("ATTACHMENT"); if (item("Detach", nullptr, s && !s->parent.empty())) run("detach");
    section("VISIBILITY"); if (item(s && !s->visible ? "Show Selected" : "Hide Selected", "H", s)) run("hide"); if (item("Show All", "Ctrl+H")) run("showAll");
    section("VIEW"); if (item("Focus Selected", "F", s)) run("focus"); if (item("Frame All", "Home")) run("frameAll");
    ImGui::EndMenu();
  }
  if (ImGui::BeginMenu(edTr("Help"))) {
    section("HELP"); if (item("Documentation", "F1")) run("docs"); if (item("Keyboard Shortcuts")) run("shortcuts"); if (item("Script API Reference")) run("apiRef");
    ImGui::Separator(); if (item("About Premium Engine 1")) run("about");
    ImGui::EndMenu();
  }
  // project name on the right, like Unreal
  std::string pn = P.name + (dirty ? " *" : ""); float w = ImGui::CalcTextSize(pn.c_str()).x;
  ImGui::SameLine(ImGui::GetWindowWidth() - w - 20); ImGui::TextDisabled("%s", pn.c_str());
  ImGui::EndMainMenuBar();
}

void Editor::addMenuItems(const glm::vec3* at) {
  section("BASIC");
  const char* basic[][2] = {{"Landscape", "Landscape"}, {"Empty Actor", "Empty"}, {"Player Start", "PlayerStart"}, {"Trigger Box", "TriggerBox"}, {"Camera Actor", "CameraActor"}, {"Text Render", "TextRender"}, {"Water Body", "WaterBody"}, {"Spline (path)", "Spline"}};
  for (auto& b : basic) if (ImGui::MenuItem(b[0])) addActor(b[1], "", at);
  section("PHYSICS"); if (ImGui::MenuItem("Vehicle (Car)")) addActor("Vehicle", "", at); if (ImGui::MenuItem("Physics Constraint")) addActor("PhysicsConstraint", "", at); if (ImGui::MenuItem("Physics Box")) addActor("PhysicsBox", "", at);
  if (ImGui::MenuItem("Destructible Wall")) addActor("DestructibleWall", "", at); if (ImGui::MenuItem("Cloth")) addActor("Cloth", "", at); if (ImGui::MenuItem("Foliage")) addActor("Foliage", "", at);
  vfxMenu(at);
  section("SHAPES"); for (int i = 0; i < MESH_COUNT; i++) if (ImGui::MenuItem(MESHES[i])) addActor("StaticMesh", MESHES[i], at);
  section("LIGHTS"); for (const char* t : {"DirectionalLight", "PointLight", "SpotLight", "RectLight", "ReflectionCapture"}) if (ImGui::MenuItem(actorTypeLabel(t))) addActor(t, "", at);
}

/* ------------------------------------------------------------------ toolbar */
void Editor::drawToolbar() {
  ImGuiViewport* vp = ImGui::GetMainViewport(); float h = ImGui::GetFrameHeight() + 18;
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {8, 6}); ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(26, 26, 26, 255));
  if (ImGui::BeginViewportSideBar("##Toolbar", vp, ImGuiDir_Up, h, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar)) {
    ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(0, 0, 0, 0));
    if (toolButton("##save", IC_Save, nullptr, IM_COL32(210, 210, 210, 255), "Save (Ctrl+S)")) run("save");
    ImGui::SameLine(); ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical); ImGui::SameLine();
    if (toolButton("##mode", IC_Select, "Selection Mode", IM_COL32(210, 210, 210, 255), "Editing mode")) {}
    ImGui::SameLine(); ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical); ImGui::SameLine();
    if (toolButton("##add", IC_Add, nullptr, GREEN, "Quick Add to the Project")) ImGui::OpenPopup("quickAdd");
    if (ImGui::BeginPopup("quickAdd")) { addMenuItems(nullptr); section("CONTENT"); if (ImGui::MenuItem("New Material")) run("newMaterial"); if (ImGui::MenuItem("New Blueprint")) run("newBlueprint"); if (ImGui::MenuItem("New Script")) run("newScript"); if (ImGui::MenuItem("New Level")) run("newLevel"); ImGui::EndPopup(); }
    ImGui::SameLine();
    if (toolButton("##scripts", IC_Script, nullptr, IM_COL32(100, 170, 255, 255), "Scripts")) ImGui::OpenPopup("scriptsPop");
    if (ImGui::BeginPopup("scriptsPop")) {
      section("SCRIPTS"); if (ImGui::MenuItem("New Blueprint...")) run("newBlueprint"); if (ImGui::MenuItem("New Script...")) run("newScript");
      if (Actor* a = actor(sel)) if (ImGui::MenuItem("Open Script of Selected Actor", nullptr, false, !a->script.empty())) openScript(a->script);
      section("PROJECT SCRIPTS"); for (auto& [id, s] : P.scripts) if (ImGui::MenuItem(s.name.c_str())) openScript(id);
      ImGui::EndPopup(); }
    ImGui::SameLine(); ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical); ImGui::SameLine();
    // play controls
    if (!playing) { if (toolButton("##play", IC_Play, nullptr, GREEN, "Play in the viewport (Alt+P)")) play(); }
    else if (toolButton("##stop", IC_Stop, nullptr, RED, "Stop (Esc)")) stopPlay();
    ImGui::SameLine(0, 0); if (toolButton("##playopts", IC_Down, nullptr, IM_COL32(200, 200, 200, 255), "Play options")) ImGui::OpenPopup("playOpts");
    if (ImGui::BeginPopup("playOpts")) {
      section("PLAY"); if (ImGui::MenuItem("Selected Viewport", "Alt+P")) play(); if (ImGui::MenuItem("New Window (standalone game)")) playStandalone(); ImGui::MenuItem("Play as the Console Version", nullptr, &consolePreview);
      section("GAME MODE"); for (const char* m : {"FirstPerson", "ThirdPerson", "Spectator"}) if (ImGui::MenuItem(m, nullptr, L().world.gameMode == m)) run(std::string("gm:") + m);
      ImGui::EndPopup(); }
    ImGui::SameLine(); ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical); ImGui::SameLine();
    if (toolButton("##platforms", IC_Box, "Platforms", IM_COL32(230, 180, 80, 255), "Package the game")) ImGui::OpenPopup("platforms");
    if (ImGui::BeginPopup("platforms")) {
      section("PACKAGE"); if (!console && ImGui::MenuItem("Windows (.exe)")) packageProject(false, "Windows");
      if (!console && ImGui::MenuItem("Linux")) packageProject(false, "Linux"); if (!console && ImGui::MenuItem("macOS (.app)")) packageProject(false, "macOS"); if (ImGui::MenuItem("Console (controller, up to 2 GB)")) packageProject(true); if (!console && ImGui::MenuItem("Open Builds Folder")) { std::error_code ec; fs::create_directories(fs::u8path(buildsDir()), ec); openInExplorer(buildsDir()); }
      section("SETTINGS"); if (ImGui::MenuItem("Packaging Settings...")) run("projectSettings");
      ImGui::EndPopup(); }
    float right = ImGui::GetWindowWidth() - 130; ImGui::SameLine(std::max(right, ImGui::GetCursorPosX()));
    if (toolButton("##settings", IC_Gear, "Settings", IM_COL32(200, 200, 200, 255), "Settings")) ImGui::OpenPopup("settingsPop");
    if (ImGui::BeginPopup("settingsPop")) { if (ImGui::MenuItem("Project Settings...")) run("projectSettings"); if (ImGui::MenuItem("World Settings")) run("worldSettings"); if (ImGui::MenuItem("Editor Preferences...")) run("prefs"); ImGui::EndPopup(); }
    ImGui::PopStyleColor();
  }
  ImGui::End(); ImGui::PopStyleColor(); ImGui::PopStyleVar();
}

void Editor::drawStatusBar() {
  ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::PushStyleColor(ImGuiCol_WindowBg, IM_COL32(21, 21, 21, 255));
  if (ImGui::BeginViewportSideBar("##Status", vp, ImGuiDir_Down, ImGui::GetFrameHeight() + 6, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_MenuBar)) {
    if (ImGui::BeginMenuBar()) {
      if (ImGui::Button("Content Browser")) run("toggleContent"); ImGui::SameLine(); if (ImGui::Button("Output Log")) run("showLog");
      ImGui::SameLine(); ImGui::TextDisabled("Cmd"); ImGui::SameLine(); ImGui::SetNextItemWidth(260);
      if (ImGui::InputTextWithHint("##cmd", "Enter Console Command", cmd, sizeof cmd, ImGuiInputTextFlags_EnterReturnsTrue)) {
        std::string c = cmd; cmd[0] = 0; logMsg("> " + c);
        if (c == "help") logMsg("Commands: play, stop, save, stat fps|unit|gpu|scripts|game|none, profile, profile save, compile, mapcheck, clear, frame, viewmode lit|unlit|wireframe|normals, open <level>");
        else if (c == "play") play(); else if (c == "stop") stopPlay(); else if (c == "save") save(); else if (c.rfind("stat ", 0) == 0) run(c);
        else if (c == "profile" || c == "profiler") wProfiler = true; else if (c == "profile save") { std::string f = saveProfile(); if (!f.empty()) logMsg("Profile saved: " + f, LogKind::Ok); }
        else if (c == "compile") compileScripts(false); else if (c == "mapcheck") runMapCheck(); else if (c == "clear") logClear(); else if (c == "frame") frameAll();
        else if (c.rfind("viewmode ", 0) == 0) { std::string m = c.substr(9); viewMode = m == "unlit" ? VM_Unlit : m == "wireframe" ? VM_Wire : m == "normals" ? VM_Normals : VM_Lit; }
        else if (c.rfind("open ", 0) == 0) openLevel(c.substr(5));
        else if (!c.empty()) logMsg("warning: unknown command '" + c + "' (type help)", LogKind::Warn);
      }
      std::string st = dirty ? "Unsaved changes" : "All Saved"; float w = ImGui::CalcTextSize(st.c_str()).x + ImGui::CalcTextSize("Premium Engine 1 - " PGE_VERSION).x + 40;
      ImGui::SameLine(ImGui::GetWindowWidth() - w); ImGui::TextColored(dirty ? ImVec4(1, 0.75f, 0.3f, 1) : ImVec4(0.5f, 0.8f, 0.5f, 1), "%s", st.c_str());
      ImGui::SameLine(); ImGui::TextDisabled("Premium Engine 1 - " PGE_VERSION);
      ImGui::EndMenuBar();
    }
  }
  ImGui::End(); ImGui::PopStyleColor();
}

/* ------------------------------------------------------------------ viewport */
static bool vpMenuButton(const char* label, const char* popup) {
  ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(20, 20, 20, 200)); bool r = ImGui::Button(label); ImGui::PopStyleColor();
  if (r) ImGui::OpenPopup(popup); return r;
}
void Editor::drawViewport() {
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  bool open = ImGui::Begin("Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoCollapse);
  ImGui::PopStyleVar();
  if (!open) { ImGui::End(); return; }
  ImVec2 pos = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail(); size.x = std::max(size.x, 8.f); size.y = std::max(size.y, 8.f);
  vpX = pos.x; vpY = pos.y; vpW = size.x; vpH = size.y;
  float sc = ImGui::GetIO().DisplayFramebufferScale.x; int pw = (int)(size.x * sc), ph = (int)(size.y * sc);
  R.resizeTarget(vpRT, pw, ph);
  if (hasProject && !aaForced) R.quality.aa = Renderer::aaFromName(P.antiAliasing, Renderer::AA_MSAA);   // Project Settings > Rendering
  vpFocused = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows);
  Frame F; Camera C;
  if (playing && game) { game->buildFrame(F, C, size.x / size.y); }
  else buildFrame(F, C, size.x / size.y);
  R.profileNext = true; R.profileGpu = wProfiler || (vpStats & 6) || (playing && game && (game->statMask() & 6)); { PGE_PROF("Viewport"); R.render(F, C, pw, ph, &vpRT); }
  ImGui::Image((ImTextureID)(intptr_t)vpRT.color, size, {0, 1}, {1, 0});
  bool imgHovered = ImGui::IsItemHovered();
  // drag & drop from Place Actors / Content Browser
  if (!playing && ImGui::BeginDragDropTarget()) {
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_ADD")) { std::string s((const char*)p->Data, p->DataSize); auto bar = s.find('|'); glm::vec3 at = dropPoint(ImGui::GetMousePos().x, ImGui::GetMousePos().y);
      Actor& a = addActor(s.substr(0, bar), bar == std::string::npos ? "" : s.substr(bar + 1), &at); (void)a; }
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_MAT")) { std::string m((const char*)p->Data, p->DataSize);
      unsigned id = R.pick(F, C, vpRT, (int)((ImGui::GetMousePos().x - vpX) * sc), (int)((ImGui::GetMousePos().y - vpY) * sc));
      if (id >= 1 && id <= L().actors.size() && L().actors[id - 1].type == "StaticMesh") { L().actors[id - 1].material = m; sel = L().actors[id - 1].id; touch(); logMsg("Applied " + m + " to " + L().actors[id - 1].name); } }
    if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_SCRIPT")) { std::string m((const char*)p->Data, p->DataSize);
      unsigned id = R.pick(F, C, vpRT, (int)((ImGui::GetMousePos().x - vpX) * sc), (int)((ImGui::GetMousePos().y - vpY) * sc));
      if (id >= 1 && id <= L().actors.size()) { L().actors[id - 1].script = m; sel = L().actors[id - 1].id; touch(); logMsg("Added " + m + " to " + L().actors[id - 1].name); } }
    ImGui::EndDragDropTarget();
  }
  ImDrawList* dl = ImGui::GetWindowDrawList();
  if (playing && game) {
    dl->PushClipRect(pos, {pos.x + size.x, pos.y + size.y}); game->drawHud(dl, pos.x, pos.y, size.x, size.y);
    const char* msg = mouseFree ? "Playing in editor - click the viewport to control the game - Esc stops" : "Playing in editor - Esc stops - Shift+F1 frees the mouse";
    ImVec2 ts = ImGui::CalcTextSize(msg); ImVec2 bp(pos.x + (size.x - ts.x) / 2 - 12, pos.y + size.y - ts.y - 26);
    dl->AddRectFilled(bp, {bp.x + ts.x + 24, bp.y + ts.y + 12}, IM_COL32(0, 0, 0, 160), 6); dl->AddText({bp.x + 12, bp.y + 6}, IM_COL32(255, 255, 255, 220), msg);
    dl->PopClipRect();
    vpHovered = imgHovered;
  } else {
    // gizmo (not while sculpting a landscape: the mouse is the brush)
    Actor* s = actor(sel); bool gizmoOver = false;
    bool brush = landscapeBrush(C, pos, size, dl) || foliageBrush(C, pos, size, dl); if (brush) gizmoOver = true;
    if (s && !brush) {
      ImGuizmo::SetOrthographic(view != View::Perspective); ImGuizmo::SetDrawlist(dl); ImGuizmo::SetRect(pos.x, pos.y, size.x, size.y);
      glm::mat4 W = worldOf(*s); float snap[3]; float* snapPtr = nullptr;
      ImGuizmo::OPERATION op = gizmoOp == 0 ? ImGuizmo::TRANSLATE : gizmoOp == 1 ? ImGuizmo::ROTATE : ImGuizmo::SCALE;
      if (gizmoOp == 0 && snapT) { snap[0] = snap[1] = snap[2] = snapTv; snapPtr = snap; } if (gizmoOp == 1 && snapR) { snap[0] = snapRv; snapPtr = snap; } if (gizmoOp == 2 && snapS) { snap[0] = snap[1] = snap[2] = snapSv; snapPtr = snap; }
      if (ImGuizmo::Manipulate(glm::value_ptr(C.view), glm::value_ptr(C.proj), op, gizmoLocal || gizmoOp == 2 ? ImGuizmo::LOCAL : ImGuizmo::WORLD, glm::value_ptr(W), nullptr, snapPtr)) {
        glm::mat4 PW = actor(s->parent) ? worldOf(*actor(s->parent)) : glm::mat4(1); glm::mat4 local = glm::inverse(PW) * W;
        glm::vec3 sc3(glm::length(glm::vec3(local[0])), glm::length(glm::vec3(local[1])), glm::length(glm::vec3(local[2])));
        glm::mat3 Rm(glm::vec3(local[0]) / sc3.x, glm::vec3(local[1]) / sc3.y, glm::vec3(local[2]) / sc3.z);
        if (gizmoOp == 0) s->p = glm::vec3(local[3]);
        else if (gizmoOp == 1) s->r = glm::degrees(eulerYXZ(glm::normalize(glm::quat_cast(Rm))));
        else s->s = sc3 * glm::sign(s->s + glm::vec3(1e-9f));
        touch();
      }
      gizmoOver = ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    }
    vpHovered = imgHovered && !ImGuizmo::IsUsing();
    // click to select
    static ImVec2 downAt; static bool downIn = false;
    if (imgHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !gizmoOver && !ImGui::GetIO().KeyAlt) { downAt = ImGui::GetMousePos(); downIn = true; }
    if (downIn && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) { downIn = false; ImVec2 m = ImGui::GetMousePos();
      if (std::abs(m.x - downAt.x) + std::abs(m.y - downAt.y) < 5 && imgHovered) {
        unsigned id = R.pick(F, C, vpRT, (int)((m.x - pos.x) * sc), (int)((m.y - pos.y) * sc));
        sel = id >= 1 && id <= L().actors.size() ? L().actors[id - 1].id : ""; } }
    // right click without moving: context menu
    static ImVec2 rdown; if (imgHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) rdown = ImGui::GetMousePos();
    if (imgHovered && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && std::abs(ImGui::GetMousePos().x - rdown.x) + std::abs(ImGui::GetMousePos().y - rdown.y) < 4 && !flying) ImGui::OpenPopup("vpContext");
    if (ImGui::BeginPopup("vpContext")) {
      static glm::vec3 at; if (ImGui::IsWindowAppearing()) at = dropPoint(rdown.x, rdown.y);
      if (Actor* a = actor(sel)) { ImGui::TextDisabled("%s", a->name.c_str()); if (ImGui::MenuItem("Focus", "F")) focusSelected(); if (ImGui::MenuItem("Duplicate", "Ctrl+D")) duplicateSelected();
        if (ImGui::MenuItem("Snap to Floor", "End")) snapToFloor(); if (ImGui::MenuItem("Delete", "Delete")) deleteSelected(); ImGui::Separator(); }
      if (ImGui::BeginMenu(edTr("Place Actor"))) { addMenuItems(&at); ImGui::EndMenu(); }
      if (ImGui::MenuItem("Paste", "Ctrl+V")) paste();
      ImGui::EndPopup();
    }
    cameraInput(dt_ > 0 ? dt_ : 1.f / 60);
  }
  // overlay toolbar (top of the viewport, like Unreal)
  ImGui::SetCursorScreenPos({pos.x + 6, pos.y + 6});
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {7, 3});
  if (!playing) {
    vpMenuButton("=", "vpView"); ImGui::SameLine();
    const char* views[] = {"Perspective", "Top", "Front", "Right"}; vpMenuButton(views[(int)view], "vpCam"); ImGui::SameLine();
    const char* modes[] = {"Lit", "Unlit", "Wireframe", "Normals"}; vpMenuButton(modes[viewMode], "vpMode"); ImGui::SameLine();
    vpMenuButton("Show", "vpShow");
    if (ImGui::BeginPopup("vpView")) { if (ImGui::MenuItem("Frame All", "Home")) frameAll(); if (ImGui::MenuItem("Focus Selected", "F", false, actor(sel))) focusSelected(); ImGui::Separator();
      if (ImGui::MenuItem("Game View (hide editor icons)", "G", !showIcons)) showIcons = !showIcons; ImGui::EndPopup(); }
    if (ImGui::BeginPopup("vpCam")) { section("PERSPECTIVE"); if (ImGui::MenuItem("Perspective", nullptr, view == View::Perspective)) view = View::Perspective; section("ORTHOGRAPHIC");
      for (int i = 1; i < 4; i++) if (ImGui::MenuItem(views[i], nullptr, (int)view == i)) { view = (View)i; if (Actor* a = actor(sel)) orthoCenter = glm::vec3(worldOf(*a)[3]); } ImGui::EndPopup(); }
    if (ImGui::BeginPopup("vpMode")) { section("VIEW MODE"); for (int i = 0; i < 4; i++) if (ImGui::MenuItem(modes[i], nullptr, viewMode == i)) viewMode = i; ImGui::EndPopup(); }
    if (ImGui::BeginPopup("vpShow")) { ImGui::MenuItem("Grid", nullptr, &showGrid); ImGui::MenuItem("Editor Icons", nullptr, &showIcons); ImGui::MenuItem("Stats (FPS)", nullptr, &showStats); ImGui::MenuItem("Navigation", "P", &showNav); ImGui::EndPopup(); }
    // right side: transform tools and snapping
    float rw = 430; ImGui::SetCursorScreenPos({pos.x + size.x - rw, pos.y + 6});
    auto tog = [&](const char* l, bool on, const char* tip) { ImGui::PushStyleColor(ImGuiCol_Button, on ? IM_COL32(0, 112, 224, 255) : IM_COL32(20, 20, 20, 200)); bool r = ImGui::Button(l); ImGui::PopStyleColor(); if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip); return r; };
    if (tog("Move", gizmoOp == 0, "Select and translate (W)")) gizmoOp = 0; ImGui::SameLine(0, 2); if (tog("Rotate", gizmoOp == 1, "Select and rotate (E)")) gizmoOp = 1; ImGui::SameLine(0, 2); if (tog("Scale", gizmoOp == 2, "Select and scale (R)")) gizmoOp = 2;
    ImGui::SameLine(); if (tog(gizmoLocal ? "Local" : "World", false, "Coordinate system")) gizmoLocal = !gizmoLocal;
    ImGui::SameLine(); if (tog("#", snapT, "Grid snap")) snapT = !snapT; ImGui::SameLine(0, 1); char b[16]; std::snprintf(b, sizeof b, "%g##st", snapTv); vpMenuButton(b, "snapT");
    ImGui::SameLine(); if (tog("<", snapR, "Rotation snap")) snapR = !snapR; ImGui::SameLine(0, 1); std::snprintf(b, sizeof b, "%g%s##sr", snapRv, "deg"); vpMenuButton(b, "snapR");
    ImGui::SameLine(); std::snprintf(b, sizeof b, "Cam %d##cs", (int)prefs.camSpeed); vpMenuButton(b, "camSpeed");
    if (ImGui::BeginPopup("snapT")) { for (float v : {0.01f, 0.1f, 0.25f, 0.5f, 1.f, 2.f, 5.f, 10.f}) { char t[16]; std::snprintf(t, sizeof t, "%g", v); if (ImGui::MenuItem(t, nullptr, snapTv == v)) { snapTv = v; snapT = true; } } ImGui::EndPopup(); }
    if (ImGui::BeginPopup("snapR")) { for (float v : {5.f, 10.f, 15.f, 30.f, 45.f, 90.f}) { char t[16]; std::snprintf(t, sizeof t, "%g deg", v); if (ImGui::MenuItem(t, nullptr, snapRv == v)) { snapRv = v; snapR = true; } } ImGui::EndPopup(); }
    if (ImGui::BeginPopup("camSpeed")) { for (int v = 1; v <= 8; v++) if (ImGui::MenuItem(("Speed " + std::to_string(v)).c_str(), nullptr, (int)prefs.camSpeed == v)) { prefs.camSpeed = (float)v; savePrefs(); } ImGui::EndPopup(); }
  }
  ImGui::PopStyleVar();
  if (vpStats && !(playing && game)) drawStatOverlay(dl, pos.x, pos.y + 40, size.x, size.y, vpStats);
  if (showStats) {
    char st[200]; std::snprintf(st, sizeof st, "%.0f FPS  %.1f ms\n%d draws  %d tris\n%d far (LOD)  %d hidden", fps_, 1000.f / std::max(fps_, 1.f), R.drawCalls, R.triangles, R.lodDraws, R.occluded);
    ImVec2 ts = ImGui::CalcTextSize(st); dl->AddText({pos.x + size.x - ts.x - 12, pos.y + 40}, IM_COL32(120, 255, 120, 255), st);
  }
  if (!playing) { std::string lv = "Level: " + level; dl->AddText({pos.x + 10, pos.y + size.y - 24}, IM_COL32(255, 255, 255, 120), lv.c_str()); }
  ImGui::End();
}

/* ------------------------------------------------------------------ Outliner */
void Editor::drawOutliner() {
  if (!ImGui::Begin("Outliner", &wOutliner)) { ImGui::End(); return; }
  ImGui::SetNextItemWidth(-34); ImGui::InputTextWithHint("##olf", "Search...", &olFilter); ImGui::SameLine();
  if (ImGui::Button("+", {26, 0})) ImGui::OpenPopup("olAdd");
  if (ImGui::BeginPopup("olAdd")) { addMenuItems(nullptr); ImGui::EndPopup(); }
  auto& acts = L().actors; std::string lf = olFilter; std::transform(lf.begin(), lf.end(), lf.begin(), ::tolower);
  auto match = [&](const Actor& a) { if (lf.empty()) return true; std::string n = a.name; std::transform(n.begin(), n.end(), n.begin(), ::tolower); return n.find(lf) != std::string::npos; };
  std::string dropOn, dragId; bool dropRoot = false;
  if (ImGui::BeginTable("ol", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV, ImVec2(0, -ImGui::GetFrameHeightWithSpacing()))) {
    ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableSetupColumn("Item Label", ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn("Type", ImGuiTableColumnFlags_WidthFixed, 90); ImGui::TableSetupColumn("##vis", ImGuiTableColumnFlags_WidthFixed, 24);
    ImGui::TableHeadersRow();
    // level root row
    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::SetNextItemOpen(true, ImGuiCond_Always);
    bool rootOpen = ImGui::TreeNodeEx("##root", ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_DefaultOpen, "%s (Editor)", level.c_str());
    if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_ACTOR")) { dragId.assign((const char*)p->Data, p->DataSize); dropRoot = true; } ImGui::EndDragDropTarget(); }
    ImGui::TableNextColumn(); ImGui::TextDisabled("World");
    if (rootOpen) {
      std::function<void(const std::string&)> rows = [&](const std::string& parent) {
        for (size_t i = 0; i < acts.size(); i++) { Actor& a = acts[i]; if (a.parent != parent && !(parent.empty() && !actor(a.parent) && !a.parent.empty())) continue;
          bool hasKids = false; for (auto& c : acts) if (c.parent == a.id) { hasKids = true; break; }
          if (!lf.empty() && !match(a) && !hasKids) continue;
          ImGui::PushID(a.id.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn();
          ImGuiTreeNodeFlags fl = ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_DefaultOpen | (hasKids ? 0 : ImGuiTreeNodeFlags_Leaf) | (a.id == sel ? ImGuiTreeNodeFlags_Selected : 0);
          if (!a.visible) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
          bool open = ImGui::TreeNodeEx("##n", fl, "%s %s", actorTypeIcon(a.type), a.name.c_str());
          if (!a.visible) ImGui::PopStyleColor();
          if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) sel = a.id;
          if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) { sel = a.id; focusSelected(); }
          if (ImGui::BeginPopupContextItem("ctx")) { sel = a.id; ImGui::TextDisabled("%s", a.name.c_str());
            if (ImGui::MenuItem("Rename", "F2")) run("rename"); if (ImGui::MenuItem("Duplicate", "Ctrl+D")) duplicateSelected(); if (ImGui::MenuItem("Focus", "F")) focusSelected();
            if (ImGui::MenuItem("Detach", nullptr, false, !a.parent.empty())) attach(a.id, ""); if (ImGui::MenuItem("Delete", "Delete")) deleteSelected(); ImGui::EndPopup(); }
          if (ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("PGE_ACTOR", a.id.data(), a.id.size()); ImGui::Text("Attach %s to...", a.name.c_str()); ImGui::EndDragDropSource(); }
          if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_ACTOR")) { dragId.assign((const char*)p->Data, p->DataSize); dropOn = a.id; } ImGui::EndDragDropTarget(); }
          ImGui::TableNextColumn(); ImGui::TextDisabled("%s", actorTypeLabel(a.type));
          ImGui::TableNextColumn(); bool v = a.visible; if (ImGui::Checkbox("##v", &v)) { a.visible = v; touch(); } if (ImGui::IsItemHovered()) ImGui::SetTooltip("Visible");
          if (open) { std::string id = a.id; ImGui::PopID(); rows(id); ImGui::TreePop(); } else ImGui::PopID();
        }
      };
      rows(""); ImGui::TreePop();
    }
    ImGui::EndTable();
  }
  if (!dragId.empty()) { if (dropRoot) attach(dragId, ""); else if (!dropOn.empty()) attach(dragId, dropOn); }
  ImGui::TextDisabled("%d actors%s", (int)acts.size(), actor(sel) ? " (1 selected)" : "");
  ImGui::End();
}

/* ------------------------------------------------------------------ Details */
static bool vec3Row(const char* label, glm::vec3& v, float speed, const glm::vec3& reset, const char* fmt = "%.2f") {
  bool ch = false; ImGui::PushID(label); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(label);
  ImGui::TableNextColumn(); float w = (ImGui::GetContentRegionAvail().x - 26) / 3 - 4; const ImU32 cols[3] = {IM_COL32(200, 60, 60, 255), IM_COL32(80, 170, 60, 255), IM_COL32(50, 110, 220, 255)};
  for (int i = 0; i < 3; i++) { if (i) ImGui::SameLine(0, 4); ImVec2 p = ImGui::GetCursorScreenPos(); ImGui::SetNextItemWidth(w); ImGui::PushID(i);
    ch |= ImGui::DragFloat("##c", &v[i], speed, 0, 0, fmt); ImGui::PopID(); ImGui::GetWindowDrawList()->AddRectFilled(p, {p.x + 3, p.y + ImGui::GetFrameHeight()}, cols[i]); }
  ImGui::SameLine(0, 4); if (ImGui::Button("R", {22, 0})) { v = reset; ch = true; } if (ImGui::IsItemHovered()) ImGui::SetTooltip("Reset to default");
  ImGui::PopID(); return ch;
}
static void rowLabel(const char* l) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(l); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); }
static bool beginProps(const char* id) { return ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX); }
static void propCols() { ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 110); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch); }

void Editor::drawDetails() {
  if (!ImGui::Begin("Details", &wDetails)) { ImGui::End(); return; }
  Actor* a = actor(sel);
  if (!a) { ImGui::Spacing(); ImGui::TextDisabled("Select an object to view details."); ImGui::End(); return; }
  bool ch = false;
  ImGui::SetNextItemWidth(-1); std::string nm = a->name; if (ImGui::InputText("##name", &nm, ImGuiInputTextFlags_EnterReturnsTrue) && !nm.empty()) { a->name = nm; ch = true; }
  ImGui::TextDisabled("%s  -  %s", actorTypeLabel(a->type), a->id.c_str());
  if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("tr")) { propCols();
    ch |= vec3Row("Location", a->p, 0.05f, glm::vec3(0)); ch |= vec3Row("Rotation", a->r, 0.5f, glm::vec3(0), "%.1f"); ch |= vec3Row("Scale", a->s, 0.02f, glm::vec3(1), "%.3f");
    ImGui::EndTable(); }
  if (a->type == "StaticMesh") {
    if (ImGui::CollapsingHeader("Static Mesh", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("sm")) { propCols();
      rowLabel("Static Mesh"); if (ImGui::BeginCombo("##mesh", a->mesh.c_str(), ImGuiComboFlags_HeightLarge)) {
        for (int i = 0; i < MESH_COUNT; i++) if (ImGui::Selectable(MESHES[i], a->mesh == MESHES[i])) { if (isModelFile(a->mesh) && a->material.empty()) a->material = "M_Default"; a->mesh = MESHES[i]; a->anim.clear(); ch = true; }
        scanFiles(); if (!projModels.empty()) { ImGui::Separator(); ImGui::TextDisabled("Models"); }
        for (auto& m : projModels) if (ImGui::Selectable(m.c_str(), a->mesh == m)) { if (!isModelFile(a->mesh) && a->material == "M_Default") a->material.clear(); a->mesh = m; a->anim.clear(); ch = true; }
        if (hasFileDialogs()) { ImGui::Separator(); if (ImGui::Selectable("Import a model...")) { std::string f = openFileDialog("Import a model", "glTF models", "*.glb;*.gltf"); if (!f.empty()) { auto r = importFiles({f}); if (!r.empty()) { if (a->material == "M_Default") a->material.clear(); a->mesh = r[0]; a->anim.clear(); ch = true; } } } }
        ImGui::EndCombo(); }
      if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_ADD")) { std::string s((const char*)p->Data, p->DataSize); auto bar = s.find('|');
          if (bar != std::string::npos && s.substr(0, bar) == "StaticMesh") { std::string m = s.substr(bar + 1); if (isModelFile(m) && a->material == "M_Default") a->material.clear(); if (!isModelFile(m) && a->material.empty()) a->material = "M_Default"; a->mesh = m; a->anim.clear(); ch = true; } } ImGui::EndDragDropTarget(); }
      ImGui::EndTable();
      if (isModelFile(a->mesh)) ch |= modelDetails(*a); }
    if (ImGui::CollapsingHeader("Materials", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("mt")) { propCols();
      rowLabel("Element 0"); ImGui::SetNextItemWidth(-60);
      bool mdl = isModelFile(a->mesh); const char* shown = a->material.empty() ? (mdl ? "The model's own" : "M_Default") : a->material.c_str();
      if (ImGui::BeginCombo("##mat", shown)) { if (mdl && ImGui::Selectable("The model's own", a->material.empty())) { a->material.clear(); ch = true; }
        for (auto& [id, m] : P.materials) if (ImGui::Selectable(id.c_str(), a->material == id)) { a->material = id; ch = true; } ImGui::EndCombo(); }
      if (mdl && ImGui::IsItemHovered()) ImGui::SetTooltip("A model draws with the materials in its file, or one material of the project on all of it.");
      if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_MAT")) { a->material.assign((const char*)p->Data, p->DataSize); ch = true; } ImGui::EndDragDropTarget(); }
      ImGui::SameLine(); ImGui::BeginDisabled(a->material.empty()); if (ImGui::Button("Edit")) { materialOpen = a->material; wMaterial = true; ImGui::SetWindowFocus("Material Editor"); } ImGui::EndDisabled();
      ImGui::EndTable(); }
    if (ImGui::CollapsingHeader("Physics", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("ph")) { propCols();
      rowLabel("Simulate Physics"); ch |= ImGui::Checkbox("##sim", &a->physics.simulate);
      rowLabel("Mass (kg)"); ImGui::BeginDisabled(!a->physics.simulate); ch |= ImGui::DragFloat("##mass", &a->physics.mass, 0.1f, 0.01f, 10000.f, "%.2f"); ImGui::EndDisabled();
      rowLabel("Collision"); ch |= ImGui::Checkbox("##col", &a->physics.collision);
      rowLabel("Replicates"); ch |= ImGui::Checkbox("##repl", &a->physics.replicates); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Online: kept the same for every player (moved by the host's scripts).\nPhysics actors and cars always are.");
      if (isModelFile(a->mesh) && a->physics.simulate) { ModelRef md = model(a->mesh); if (md && !md->skins.empty()) { rowLabel(""); ImGui::TextDisabled("A character model: it falls as a ragdoll."); } }
      ImGui::EndTable(); }
    // breaks into pieces: Unreal's Geometry Collection
    if (ImGui::CollapsingHeader("Destructible", a->destructible.enabled ? ImGuiTreeNodeFlags_DefaultOpen : 0) && beginProps("ds")) { propCols(); DestructibleProps& d = a->destructible;
      rowLabel("Breaks"); ch |= ImGui::Checkbox("##den", &d.enabled); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Enough damage (a shot, an explosion, applyDamage) breaks it into pieces that fly and fall.");
      ImGui::BeginDisabled(!d.enabled);
      rowLabel("Pieces"); ch |= ImGui::SliderInt("##dp", &d.pieces, 2, 40);
      rowLabel("Health"); ch |= ImGui::DragFloat("##dh", &d.health, 1, 1, 100000, "%.0f damage");
      rowLabel("Pieces Last"); ch |= ImGui::DragFloat("##dl", &d.debrisLife, 0.5f, 0, 3600, d.debrisLife > 0 ? "%.0f s" : "Forever");
      ImGui::EndDisabled(); ImGui::EndTable(); }
    // a car: Unreal's Wheeled Vehicle (the player gets in with E)
    if (ImGui::CollapsingHeader("Vehicle", a->vehicle.enabled ? ImGuiTreeNodeFlags_DefaultOpen : 0) && beginProps("vh")) { propCols(); VehicleProps& v = a->vehicle;
      rowLabel("Is a Car"); if (ImGui::Checkbox("##ven", &v.enabled)) { ch = true; if (v.enabled && a->physics.mass < 100) a->physics.mass = 1300; if (v.enabled) a->physics.simulate = true; }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("4 wheels from its size; it drives with W / S, A / D, Space (hand brake); E gets in and out.");
      ImGui::BeginDisabled(!v.enabled);
      rowLabel("Player Can Drive"); ch |= ImGui::Checkbox("##vent", &v.enterable);
      rowLabel("Drive"); { const char* dr[] = {"Rear Wheels", "Front Wheels", "All Wheels"}; ch |= ImGui::Combo("##vdr", &v.drive, dr, 3); }
      rowLabel("Engine Torque"); ch |= ImGui::DragFloat("##vtq", &v.torque, 5, 50, 20000, "%.0f Nm");
      rowLabel("Max RPM"); ch |= ImGui::DragFloat("##vrpm", &v.maxRpm, 50, 1500, 20000, "%.0f");
      rowLabel("Max Steering"); ch |= ImGui::SliderFloat("##vst", &v.maxSteer, 5, 70, "%.0f deg");
      rowLabel("Wheel Radius"); ch |= ImGui::DragFloat("##vwr", &v.wheelRadius, 0.01f, 0.05f, 3, "%.2f m");
      rowLabel("Wheel Width"); ch |= ImGui::DragFloat("##vww", &v.wheelWidth, 0.01f, 0.02f, 2, "%.2f m");
      rowLabel("Suspension"); ch |= ImGui::DragFloat("##vtr", &v.travel, 0.01f, 0.05f, 2, "%.2f m travel");
      rowLabel("Stiffness"); ch |= ImGui::DragFloat("##vsf", &v.stiffness, 0.05f, 0.3f, 6, "%.2f Hz"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("How hard the springs are (1 soft .. 3 sporty)");
      rowLabel("Axle Inset"); ch |= ImGui::SliderFloat("##vai", &v.axleInset, 0, 0.45f, "%.2f"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("How far the axles are from the ends (part of its length)");
      rowLabel("Camera Distance"); ch |= ImGui::DragFloat("##vcd", &v.camDistance, 0.1f, 2, 40, "%.1f m");
      rowLabel("Wheel Mesh"); if (ImGui::BeginCombo("##vwm", v.wheelMesh.empty() ? "None (the model has wheels)" : v.wheelMesh.c_str())) {
        if (ImGui::Selectable("None (the model has wheels)", v.wheelMesh.empty())) { v.wheelMesh.clear(); ch = true; } if (ImGui::Selectable("Cylinder", v.wheelMesh == "Cylinder")) { v.wheelMesh = "Cylinder"; ch = true; }
        scanFiles(); for (auto& m : projModels) if (ImGui::Selectable(m.c_str(), v.wheelMesh == m)) { v.wheelMesh = m; ch = true; } ImGui::EndCombo(); }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drawn at each wheel, turning and steering. A wheel model has its axle along X.");
      rowLabel("Wheel Material"); if (ImGui::BeginCombo("##vwmat", P.materials.count(v.wheelMaterial) ? v.wheelMaterial.c_str() : "Black rubber")) {
        if (ImGui::Selectable("Black rubber", !P.materials.count(v.wheelMaterial))) { v.wheelMaterial = "M_Tire"; ch = true; }
        for (auto& [id, m] : P.materials) if (ImGui::Selectable(id.c_str(), v.wheelMaterial == id)) { v.wheelMaterial = id; ch = true; } ImGui::EndCombo(); }
      ImGui::EndDisabled();
      ImGui::EndTable(); }
  }
  if (a->type == "PhysicsConstraint" && ImGui::CollapsingHeader("Constraint", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("pc")) { propCols(); JointProps& c = a->joint;
    rowLabel("Kind"); { const char* K[] = {"Hinge", "Fixed", "BallSocket", "Slider", "Distance"}; int cur = 0; for (int i = 0; i < 5; i++) if (c.kind == K[i]) cur = i;
      if (ImGui::Combo("##pck", &cur, K, 5)) { c.kind = K[cur]; ch = true; if (cur == 3 || cur == 4) { c.min = 0; c.max = 1; } else { c.min = -90; c.max = 90; } } }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Hinge: turns about the green (Y) axis (a door)\nFixed: held as it is (breakable)\nBallSocket: turns any way about the point (a chain, a lamp)\nSlider: moves along the red (X) axis (a drawer, a lift)\nDistance: keeps within Min..Max m (a rope)");
    auto pick = [&](const char* label, const char* idn, std::string& who, bool world) { rowLabel(label); const Actor* cur = actor(who); std::string shown = cur ? cur->name : world ? "World" : "None";
      if (ImGui::BeginCombo(idn, shown.c_str())) { if (ImGui::Selectable(world ? "World" : "None", who.empty())) { who.clear(); ch = true; }
        for (auto& x : L().actors) if (x.type == "StaticMesh" && x.id != a->id && ImGui::Selectable((x.name + "##" + x.id).c_str(), who == x.id)) { who = x.id; ch = true; } ImGui::EndCombo(); }
      if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("PGE_ACTOR")) { who.assign((const char*)pl->Data, pl->DataSize); ch = true; } ImGui::EndDragDropTarget(); } };
    pick("Actor 1", "##pca", c.a, false); pick("Actor 2", "##pcb", c.b, true);
    rowLabel(""); ImGui::TextDisabled("Actors need Collision; Simulate Physics to move.");
    bool lin = c.kind == "Slider" || c.kind == "Distance"; bool lim = c.kind != "Fixed" && c.kind != "BallSocket";
    if (lim) { rowLabel("Limited"); ch |= ImGui::Checkbox("##pcl", &c.limits); ImGui::BeginDisabled(!c.limits);
      rowLabel(lin ? "Min (m)" : "Min (deg)"); ch |= ImGui::DragFloat("##pcmin", &c.min, lin ? 0.01f : 1, lin ? -100 : -180, lin ? 100 : 0, "%.2f");
      rowLabel(lin ? "Max (m)" : "Max (deg)"); ch |= ImGui::DragFloat("##pcmax", &c.max, lin ? 0.01f : 1, lin ? -100 : 0, lin ? 100 : 180, "%.2f"); ImGui::EndDisabled(); }
    if (c.kind == "Hinge" || c.kind == "Slider") { rowLabel(c.kind == "Hinge" ? "Motor (deg/s)" : "Motor (m/s)"); ch |= ImGui::DragFloat("##pcms", &c.motorSpeed, c.kind == "Hinge" ? 1 : 0.05f, -10000, 10000, "%.2f");
      rowLabel("Motor Force"); ch |= ImGui::DragFloat("##pcmf", &c.motorForce, 10, 0, 1e7f, "%.0f"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("0 = no motor; Nm for a hinge, N for a slider");
      rowLabel("Friction"); ch |= ImGui::DragFloat("##pcfr", &c.friction, 1, 0, 1e6f, "%.0f"); }
    rowLabel("Break Force"); ch |= ImGui::DragFloat("##pcbf", &c.breakForce, 50, 0, 1e8f, c.breakForce > 0 ? "%.0f N" : "Unbreakable");
    ImGui::EndTable(); }
  if (a->isLight() && ImGui::CollapsingHeader("Light", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("lt")) { propCols();
    rowLabel("Light Color"); ch |= ImGui::ColorEdit3("##lc", &a->light.color.x);
    rowLabel(a->type == "DirectionalLight" ? "Intensity (lux)" : "Intensity (cd)"); ch |= ImGui::DragFloat("##li", &a->light.intensity, a->type == "DirectionalLight" ? 0.02f : 0.5f, 0, 100000, "%.2f");
    if (a->type != "DirectionalLight") { rowLabel("Attenuation Radius"); ch |= ImGui::DragFloat("##lr", &a->light.range, 0.1f, 0.1f, 1000, "%.1f m"); }
    if (a->type == "SpotLight") { rowLabel("Outer Cone Angle"); ch |= ImGui::SliderFloat("##la", &a->light.angle, 1, 89, "%.0f deg"); }
    if (a->type == "RectLight") { rowLabel("Source Width"); ch |= ImGui::DragFloat("##lsw", &a->light.sourceWidth, 0.01f, 0.01f, 100, "%.2f m"); rowLabel("Source Height"); ch |= ImGui::DragFloat("##lsh", &a->light.sourceHeight, 0.01f, 0.01f, 100, "%.2f m");
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("A glowing panel (like Unreal's Rect Light): windows, screens, studio lights. It shines from its front."); }
    else if (a->type != "DirectionalLight") { rowLabel("Source Radius"); ch |= ImGui::DragFloat("##lsr", &a->light.sourceRadius, 0.01f, 0, 50, "%.2f m"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("How big the light is (like Unreal's Source Radius): bigger lights give wider, softer highlights on shiny things."); }
    rowLabel("Cast Shadows"); ch |= ImGui::Checkbox("##ls", &a->light.shadows);
    if (a->type != "DirectionalLight" && a->light.shadows) { rowLabel(""); ImGui::TextDisabled("Up to 8 shadow sides at a time (a spot light 1, a point light 6), nearest first."); }
    ImGui::EndTable(); }
  if (a->type == "Landscape" && a->land && ImGui::CollapsingHeader("Landscape", ImGuiTreeNodeFlags_DefaultOpen)) { Landscape& L = *a->land;
    // tools, like Unreal's Landscape mode: Sculpt (Raise, Lower, Smooth, Flatten, Noise) and Paint (4 layers)
    const char* tools[] = {"Raise", "Lower", "Smooth", "Flatten", "Noise", "Paint"}; const char* tips[] = {"Raise the ground (Shift: lower)", "Lower the ground", "Smooth bumps", "Flatten to the height where you start", "Rough it up", "Paint a layer"};
    ImGui::TextDisabled("Hold the left mouse button on the landscape in the viewport. Alt: move the camera.");
    for (int k = 0; k < 6; k++) { if (k) ImGui::SameLine(); bool on = landTool == k; if (on) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(40, 110, 230, 255)); if (ImGui::Button(tools[k])) landTool = on ? -1 : k; if (on) ImGui::PopStyleColor(); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tips[k]); }
    if (beginProps("ls")) { propCols();
      rowLabel("Brush Size"); ImGui::SliderFloat("##lbr", &landRadius, 0.5f, 60, "%.1f m", ImGuiSliderFlags_Logarithmic);
      rowLabel("Strength"); ImGui::SliderFloat("##lbs", &landStrength, 0.05f, 5, "%.2f", ImGuiSliderFlags_Logarithmic);
      for (int k = 0; k < 4; k++) { ImGui::PushID(k); char lb[32]; std::snprintf(lb, sizeof lb, "Layer %d", k + 1); rowLabel(lb);
        if (ImGui::RadioButton("##pl", landTool == Landscape::Paint && landLayer == k)) { landTool = Landscape::Paint; landLayer = k; } if (ImGui::IsItemHovered()) ImGui::SetTooltip("Paint this layer");
        ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.62f);
        if (ImGui::BeginCombo("##lm", L.layer[k].empty() ? "None" : L.layer[k].c_str())) { if (ImGui::Selectable("None", L.layer[k].empty())) { L.layer[k].clear(); L.changed(); ch = true; }
          for (auto& [mid, m] : P.materials) if (ImGui::Selectable(mid.c_str(), L.layer[k] == mid)) { L.layer[k] = mid; L.changed(); ch = true; } ImGui::EndCombo(); }
        if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("PGE_MAT")) { L.layer[k].assign((const char*)pl->Data, pl->DataSize); L.changed(); ch = true; } ImGui::EndDragDropTarget(); }
        ImGui::SameLine(); ImGui::SetNextItemWidth(-1); if (ImGui::DragFloat("##lt", &L.tiling[k], 0.05f, 0.1f, 200, "%.1f m")) {} if (ImGui::IsItemDeactivatedAfterEdit()) ch = true; if (ImGui::IsItemHovered()) ImGui::SetTooltip("How many metres the layer's picture covers");
        ImGui::PopID(); }
      rowLabel("Hills"); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.35f); ImGui::DragFloat("##hh", &hillsH, 0.1f, 0, 200, "%.0f m high"); ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.5f); ImGui::DragFloat("##hs", &hillsScale, 0.5f, 2, 1000, "%.0f m wide"); ImGui::SameLine();
      if (ImGui::Button("Make")) { L.hills(hillsH, hillsScale, (uint32_t)SDL_GetTicks()); ch = true; }
      rowLabel(""); if (ImGui::Button("Flatten All")) { std::fill(L.h.begin(), L.h.end(), 0.f); L.changed(); ch = true; }
      rowLabel("Size"); { float sz = L.size; int rs = L.res; ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x * 0.45f); bool c1 = ImGui::DragFloat("##lsz", &sz, 1, 8, 4000, "%.0f m"); ImGui::SameLine();
        static const int R[] = {64, 128, 256, 512}; ImGui::SetNextItemWidth(-1); if (ImGui::BeginCombo("##lrs", (std::to_string(rs) + " x " + std::to_string(rs)).c_str())) { for (int r : R) if (ImGui::Selectable((std::to_string(r) + " x " + std::to_string(r)).c_str(), r == rs)) rs = r; ImGui::EndCombo(); }
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Points along each side (more = finer detail). Changing it starts flat.");
        if (rs != L.res) { L.resize(rs, L.size); ch = true; } else if (c1 && sz != L.size) { L.size = sz; L.changed(); ch = true; } }
      ImGui::EndTable(); } }
  if (a->type == "Foliage" && a->fol && ImGui::CollapsingHeader("Foliage", ImGuiTreeNodeFlags_DefaultOpen)) { Foliage& F = *a->fol;
    // like Unreal's Foliage mode: kinds of mesh, painted on the ground (landscapes and meshes with collision)
    ImGui::TextDisabled("Paint: hold the left mouse button on the ground. Shift: erase. Alt: move the camera.");
    for (int k = 0; k < 2; k++) { if (k) ImGui::SameLine(); bool on = folTool == k; if (on) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(40, 110, 230, 255)); if (ImGui::Button(k ? "Erase" : "Paint")) folTool = on ? -1 : k; if (on) ImGui::PopStyleColor(); }
    ImGui::SameLine(); ImGui::TextDisabled("%d copies", F.count());
    if (beginProps("fo")) { propCols();
      rowLabel("Brush Size"); ImGui::SliderFloat("##fbr", &folRadius, 0.5f, 60, "%.1f m", ImGuiSliderFlags_Logarithmic);
      if (folType >= (int)F.types.size()) folType = 0;
      for (int t = 0; t < (int)F.types.size(); t++) { FoliageType& T = F.types[t]; ImGui::PushID(t); char lb[32]; std::snprintf(lb, sizeof lb, "Kind %d", t + 1); rowLabel(lb);
        if (ImGui::RadioButton("##ft", folType == t)) folType = t; if (ImGui::IsItemHovered()) ImGui::SetTooltip("Paint this kind"); ImGui::SameLine(); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 70);
        if (ImGui::BeginCombo("##fm", T.mesh.c_str())) { for (int m = 0; m < MESH_COUNT; m++) if (ImGui::Selectable(MESHES[m], T.mesh == MESHES[m])) { T.mesh = MESHES[m]; F.changed(); ch = true; }
          scanFiles(); for (auto& m : projModels) if (ImGui::Selectable(m.c_str(), T.mesh == m)) { T.mesh = m; F.changed(); ch = true; } ImGui::EndCombo(); }
        ImGui::SameLine(); ImGui::TextDisabled("%d", (int)T.inst.size()); ImGui::SameLine(); if (ImGui::SmallButton("x")) { F.types.erase(F.types.begin() + t); F.changed(); ch = true; ImGui::PopID(); break; }
        if (folType == t) {
          rowLabel("  Material"); if (ImGui::BeginCombo("##fmat", T.material.empty() ? "Default" : T.material.c_str())) { if (ImGui::Selectable("Default", T.material.empty())) { T.material.clear(); F.changed(); ch = true; }
            for (auto& [mid, m] : P.materials) if (ImGui::Selectable(mid.c_str(), T.material == mid)) { T.material = mid; F.changed(); ch = true; } ImGui::EndCombo(); }
          rowLabel("  Density"); ch |= ImGui::DragFloat("##fd", &T.density, 0.01f, 0.001f, 50, "%.3f per m2", ImGuiSliderFlags_Logarithmic);
          rowLabel("  Scale"); { float r[2] = {T.scaleMin, T.scaleMax}; if (ImGui::DragFloat2("##fs", r, 0.01f, 0.01f, 50, "%.2f")) { T.scaleMin = r[0]; T.scaleMax = std::max(r[0], r[1]); } if (ImGui::IsItemDeactivatedAfterEdit()) ch = true; }
          rowLabel("  Wind"); if (ImGui::SliderFloat("##fw", &T.wind, 0, 2, "%.2f")) F.changed(); if (ImGui::IsItemDeactivatedAfterEdit()) ch = true; if (ImGui::IsItemHovered()) ImGui::SetTooltip("How much it sways (grass, leaves)");
          rowLabel("  Cull Distance"); ch |= ImGui::DragFloat("##fc", &T.cullDistance, 1, 5, 5000, "%.0f m"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Farther than this it isn't drawn");
          rowLabel("  Sink"); ch |= ImGui::DragFloat("##fk", &T.sink, 0.01f, -5, 5, "%.2f m");
          rowLabel("  Align to Slope"); if (ImGui::Checkbox("##fa", &T.alignToNormal)) { F.changed(); ch = true; }
          rowLabel("  Random Turn"); ch |= ImGui::Checkbox("##fy", &T.randomYaw);
          rowLabel("  Collision"); ch |= ImGui::Checkbox("##fcol", &T.collision); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Players and bodies hit it (trees, rocks)");
          rowLabel("  Cast Shadow"); if (ImGui::Checkbox("##fsh", &T.castShadow)) { F.changed(); ch = true; }
          rowLabel(""); if (ImGui::Button("Fill Landscapes")) {   // scatter it over every landscape at its density
            uint32_t s = (uint32_t)SDL_GetTicks() | 1; int n = 0; for (auto& x : L().actors) if (x.type == "Landscape" && x.land) { glm::mat4 W = worldOf(x); float hs = x.land->size * 0.5f;
              for (float zz = -hs; zz < hs; zz += 8) for (float xx = -hs; xx < hs; xx += 8) { glm::vec3 c = glm::vec3(W * glm::vec4(xx + 4, 0, zz + 4, 1));
                n += F.paint(t, c, 5.7f, 0.1f, [&](float px, float pz, glm::vec3& p, glm::vec3& nr) { return raySurface({px, 5000, pz}, {0, -1, 0}, 10000, p, nr); }, foliageRand(s)); } }
            ch = true; logMsg("Foliage: " + std::to_string(n) + " copies"); }
          ImGui::SameLine(); if (ImGui::Button("Clear Kind")) { T.inst.clear(); F.changed(); ch = true; } }
        ImGui::PopID(); }
      rowLabel(""); if (ImGui::Button("+ Kind")) { FoliageType T; T.mesh = "Sphere"; T.density = 0.05f; F.types.push_back(T); folType = (int)F.types.size() - 1; F.changed(); ch = true; }
      ImGui::EndTable(); } }
  if (a->type == "Spline" && ImGui::CollapsingHeader("Spline", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("sp")) { propCols(); SplineProps& sp = a->spline;
    rowLabel("Closed Loop"); ch |= ImGui::Checkbox("##spc", &sp.closed);
    rowLabel("Road Width"); ImGui::DragFloat("##spw", &sp.width, 0.05f, 0, 100, sp.width > 0 ? "%.2f m" : "none (only a path)"); if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
    if (sp.width > 0) { rowLabel("Road Material"); if (ImGui::BeginCombo("##spm", sp.material.empty() ? "Asphalt grey" : sp.material.c_str())) { if (ImGui::Selectable("Asphalt grey", sp.material.empty())) { sp.material.clear(); ch = true; }
        for (auto& [mid, m] : P.materials) if (ImGui::Selectable(mid.c_str(), sp.material == mid)) { sp.material = mid; ch = true; } ImGui::EndCombo(); }
      rowLabel("Collision"); ch |= ImGui::Checkbox("##spcol", &sp.collision); }
    int del = -1, ins = -1;
    for (size_t i = 0; i < sp.points.size(); i++) { ImGui::PushID((int)i); rowLabel(i == 0 ? "Points (local)" : ""); ImGui::SetNextItemWidth(-56); ImGui::DragFloat3("##p", &sp.points[i].x, 0.05f, -1e5f, 1e5f, "%.2f"); if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
      ImGui::SameLine(); if (ImGui::SmallButton("+")) ins = (int)i; ImGui::SameLine(); if (ImGui::SmallButton("x")) del = (int)i; ImGui::PopID(); }
    if (ins >= 0) { glm::vec3 a0 = sp.points[ins], b0 = ins + 1 < (int)sp.points.size() ? sp.points[ins + 1] : a0 + (ins > 0 ? a0 - sp.points[ins - 1] : glm::vec3(3, 0, 0)); sp.points.insert(sp.points.begin() + ins + 1, (a0 + b0) * 0.5f + (ins + 1 < (int)sp.points.size() ? glm::vec3(0) : (b0 - a0) * 0.5f)); ch = true; }
    if (del >= 0 && sp.points.size() > 2) { sp.points.erase(sp.points.begin() + del); ch = true; }
    rowLabel(""); ImGui::TextDisabled("A smooth path through the points. Actors ride it (Details > Follow Spline), AI patrols it (Patrol: its name), scripts: spline.at(s, t).");
    ImGui::EndTable(); }
  if (a->type == "StaticMesh" || a->type == "Empty" || a->type == "CameraActor" || a->type == "PointLight" || a->type == "SpotLight" || a->type == "ParticleSystem") {
    if (ImGui::CollapsingHeader("Follow Spline") && beginProps("fs")) { propCols(); FollowProps& fo = a->follow;
      rowLabel("Spline"); if (ImGui::BeginCombo("##fsp", fo.spline.empty() ? "None" : fo.spline.c_str())) { if (ImGui::Selectable("None", fo.spline.empty())) { fo.spline.clear(); ch = true; }
        for (auto& s2 : L().actors) if (s2.type == "Spline" && ImGui::Selectable(s2.name.c_str(), fo.spline == s2.name)) { fo.spline = s2.name; ch = true; } ImGui::EndCombo(); }
      rowLabel("Speed"); ImGui::DragFloat("##fss", &fo.speed, 0.05f, -100, 100, "%.2f m/s"); if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
      rowLabel("Start At"); ImGui::SliderFloat("##fst", &fo.start, 0, 1, "%.2f"); if (ImGui::IsItemDeactivatedAfterEdit()) ch = true;
      rowLabel("Loop"); ch |= ImGui::Checkbox("##fsl", &fo.loop); ImGui::SameLine(); ch |= ImGui::Checkbox("Ping Pong", &fo.pingPong); ImGui::SameLine(); ch |= ImGui::Checkbox("Face the Way", &fo.orient);
      rowLabel(""); ImGui::TextDisabled("While playing it moves along the spline (a lift, a train, a camera rail, a patrolling guard).");
      ImGui::EndTable(); } }
  if (a->type == "WaterBody" && ImGui::CollapsingHeader("Water", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("wa")) { propCols(); WaterProps& w = a->water;
    auto done = [&] { if (ImGui::IsItemDeactivatedAfterEdit()) ch = true; };
    rowLabel("Shallow Colour"); ImGui::ColorEdit3("##wsh", &w.shallow.x); done(); rowLabel("Deep Colour"); ImGui::ColorEdit3("##wdp", &w.deep.x); done();
    rowLabel("Opacity"); ImGui::SliderFloat("##wop", &w.opacity, 0.2f, 1, "%.2f"); done(); rowLabel("Roughness"); ImGui::SliderFloat("##wro", &w.roughness, 0, 0.5f, "%.2f"); done();
    rowLabel("Wave Height"); ImGui::DragFloat("##wwh", &w.waveHeight, 0.01f, 0, 6, "%.2f m"); done(); rowLabel("Wave Length"); ImGui::DragFloat("##wwl", &w.waveLength, 0.05f, 0.5f, 200, "%.1f m"); done();
    rowLabel("Wave Speed"); ImGui::SliderFloat("##wws", &w.waveSpeed, 0, 3, "%.2f"); done(); rowLabel("Wind Direction"); ImGui::SliderFloat("##wwd", &w.direction, -180, 180, "%.0f deg"); done();
    rowLabel("Choppiness"); ImGui::SliderFloat("##wch", &w.choppy, 0, 1, "%.2f"); done(); rowLabel("Foam"); ImGui::SliderFloat("##wfo", &w.foam, 0, 1, "%.2f"); done();
    rowLabel("Buoyancy"); ImGui::SliderFloat("##wbu", &w.buoyancy, 0, 3, "%.2f"); done(); rowLabel("Current"); ImGui::DragFloat("##wcu", &w.current, 0.05f, -10, 10, "%.2f m/s"); done();
    rowLabel("Swimmable"); ch |= ImGui::Checkbox("##wsw", &w.swim);
    rowLabel("Presets"); if (ImGui::SmallButton("Lake")) { w = WaterProps(); w.waveHeight = 0.12f; w.waveLength = 5; w.choppy = 0.3f; w.foam = 0.2f; ch = true; } ImGui::SameLine();
    if (ImGui::SmallButton("Ocean")) { w = WaterProps(); w.shallow = {0.08f, 0.42f, 0.55f}; w.deep = {0.01f, 0.07f, 0.16f}; w.waveHeight = 1.1f; w.waveLength = 22; w.choppy = 0.75f; w.foam = 0.7f; ch = true; } ImGui::SameLine();
    if (ImGui::SmallButton("Pool")) { w = WaterProps(); w.shallow = {0.25f, 0.75f, 0.85f}; w.deep = {0.05f, 0.35f, 0.55f}; w.waveHeight = 0.03f; w.waveLength = 2; w.opacity = 0.55f; w.foam = 0; ch = true; } ImGui::SameLine();
    if (ImGui::SmallButton("River")) { w = WaterProps(); w.shallow = {0.25f, 0.42f, 0.33f}; w.deep = {0.06f, 0.15f, 0.12f}; w.waveHeight = 0.08f; w.waveLength = 3; w.current = 2.5f; w.opacity = 0.9f; ch = true; }
    rowLabel(""); ImGui::TextDisabled("Its top is the water's surface. Bodies with Simulate Physics float; the player swims. Scripts: water.at(position).");
    ImGui::EndTable(); }
  if (a->type == "Cloth" && ImGui::CollapsingHeader("Cloth", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("cl")) { propCols(); ClothProps& c = a->cloth;
    rowLabel("Size"); { float v[2] = {c.width, c.height}; if (ImGui::DragFloat2("##csz", v, 0.01f, 0.1f, 50, "%.2f m")) { c.width = v[0]; c.height = v[1]; } if (ImGui::IsItemDeactivatedAfterEdit()) ch = true; }
    rowLabel("Detail"); ch |= ImGui::SliderInt("##cres", &c.res, 4, 48, "%d points a side");
    rowLabel("Held At"); { const char* pins[] = {"top", "corners", "left", "none", "all"}; const char* names[] = {"Top Edge", "Top Corners", "Left Edge", "Nothing (falls)", "Everywhere (still)"}; int cur = 0; for (int k = 0; k < 5; k++) if (c.pin == pins[k]) cur = k;
      if (ImGui::Combo("##cpin", &cur, names, 5)) { c.pin = pins[cur]; ch = true; } }
    rowLabel("Stiffness"); ch |= ImGui::SliderFloat("##cst", &c.stiffness, 0, 2, "%.2f");
    rowLabel("Wind"); ch |= ImGui::SliderFloat("##cw", &c.wind, 0, 3, "%.2f"); rowLabel("Wind Direction"); ch |= ImGui::DragFloat3("##cwd", &c.windDir.x, 0.01f, -1, 1, "%.2f");
    rowLabel("Weight"); ch |= ImGui::DragFloat("##cm", &c.mass, 0.01f, 0.1f, 10, "%.2f");
    rowLabel("Material"); if (ImGui::BeginCombo("##cmat", c.material.empty() ? "Default (red)" : c.material.c_str())) { if (ImGui::Selectable("Default (red)", c.material.empty())) { c.material.clear(); ch = true; }
      for (auto& [mid, m] : P.materials) if (ImGui::Selectable(mid.c_str(), c.material == mid)) { c.material = mid; ch = true; } ImGui::EndCombo(); }
    rowLabel(""); ImGui::TextDisabled("It hangs down from here. Attach it to a bone for a cape.");
    ImGui::EndTable(); }
  if (a->type == "ParticleSystem") ch |= vfxDetails(*a);
  if (a->type == "ReflectionCapture" && ImGui::CollapsingHeader("Reflection Capture", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("rc")) { propCols();
    rowLabel("Influence Radius"); ch |= ImGui::DragFloat("##rcr", &a->probe.radius, 0.1f, 0.5f, 500, "%.1f m"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Shiny surfaces within this distance reflect what the capture sees from here (floors, metal, glass, water).");
    rowLabel("Brightness"); ch |= ImGui::DragFloat("##rci", &a->probe.intensity, 0.01f, 0, 10, "%.2f");
    rowLabel(""); if (ImGui::Button("Recapture")) probeBump_++; ImGui::SameLine(); ImGui::TextDisabled("%d ready", R.probesReady());
    ImGui::EndTable(); }
  if (a->type == "TextRender" && ImGui::CollapsingHeader("Text", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("tx")) { propCols();
    rowLabel("Text"); ch |= ImGui::InputTextMultiline("##tv", &a->text.value, {-1, ImGui::GetTextLineHeight() * 3});
    rowLabel("Text Color"); ch |= ImGui::ColorEdit3("##tc", &a->text.color.x);
    rowLabel("World Size"); ch |= ImGui::DragFloat("##ts", &a->text.size, 0.01f, 0.05f, 50, "%.2f m");
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Script", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("sc")) { propCols();
    rowLabel("Script"); ImGui::SetNextItemWidth(-60);
    if (ImGui::BeginCombo("##scr", a->script.empty() ? "None" : a->script.c_str())) {
      if (ImGui::Selectable("None", a->script.empty())) { a->script.clear(); ch = true; }
      for (auto& [id, s] : P.scripts) if (ImGui::Selectable(id.c_str(), a->script == id)) { a->script = id; ch = true; }
      ImGui::Separator(); if (ImGui::Selectable("+ New Blueprint...")) { std::string id = newBlueprint("BP_" + sanitizeName(a->name)); a->script = id; ch = true; openBlueprint(id); }
      if (ImGui::Selectable("+ New Script...")) { std::string id = newScript("SC_" + sanitizeName(a->name)); a->script = id; ch = true; openScript(id); }
      ImGui::EndCombo(); }
    if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* p = ImGui::AcceptDragDropPayload("PGE_SCRIPT")) { a->script.assign((const char*)p->Data, p->DataSize); ch = true; } ImGui::EndDragDropTarget(); }
    ImGui::SameLine(); ImGui::BeginDisabled(a->script.empty()); if (ImGui::Button("Edit##s")) openScript(a->script); ImGui::EndDisabled();
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("AI & Animation") ) { ImGui::Indent(6); ch |= directorDetails(*a); ImGui::Unindent(6); }
  if (ImGui::CollapsingHeader("Rendering") && beginProps("rd")) { propCols(); rowLabel("Visible"); ch |= ImGui::Checkbox("##vis", &a->visible); ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Actor", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("ac")) { propCols();
    rowLabel("Tags"); std::string tags; for (size_t i = 0; i < a->tags.size(); i++) tags += (i ? ", " : "") + a->tags[i];
    if (ImGui::InputTextWithHint("##tags", "comma, separated", &tags, ImGuiInputTextFlags_EnterReturnsTrue)) { a->tags.clear(); std::string cur;
      for (char c : tags + ",") { if (c == ',') { while (!cur.empty() && cur.front() == ' ') cur.erase(0, 1); while (!cur.empty() && cur.back() == ' ') cur.pop_back(); if (!cur.empty()) a->tags.push_back(cur); cur.clear(); } else cur += c; } ch = true; }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Press Enter to apply. Scripts find tagged actors with world.findAll(tag).");
    rowLabel("Attached To"); { std::string pn = actor(a->parent) ? actor(a->parent)->name : "None"; if (ImGui::BeginCombo("##par", pn.c_str())) {
      if (ImGui::Selectable("None", a->parent.empty())) attach(a->id, "");
      for (auto& o : L().actors) if (o.id != a->id && ImGui::Selectable(o.name.c_str(), a->parent == o.id)) { std::string oid = o.id; attach(a->id, oid); break; }
      ImGui::EndCombo(); } }
    ImGui::EndTable(); }
  if (ch) touch();
  ImGui::End();
}

/* ------------------------------------------------------------------ World Settings */
void Editor::drawWorldSettings() {
  if (!ImGui::Begin("World Settings", &wWorld)) { ImGui::End(); return; }
  WorldSettings& w = L().world; bool ch = false;
  if (ImGui::CollapsingHeader("Game Mode", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("gm")) { propCols();
    rowLabel("GameMode Override"); if (ImGui::BeginCombo("##gm", w.gameMode.c_str())) { for (const char* m : {"FirstPerson", "ThirdPerson", "Spectator"}) if (ImGui::Selectable(m, w.gameMode == m)) { w.gameMode = m; ch = true; } ImGui::EndCombo(); }
    if (w.gameMode == "ThirdPerson") { rowLabel("Player Character"); const char* shown = w.playerModel.empty() ? "Mannequin (the engine's)" : w.playerModel.c_str();
      if (ImGui::BeginCombo("##pch", shown, ImGuiComboFlags_HeightLarge)) {
        if (ImGui::Selectable("Mannequin (the engine's)", w.playerModel.empty())) { w.playerModel.clear(); ch = true; }
        if (ImGui::Selectable("Capsule", w.playerModel == "Capsule")) { w.playerModel = "Capsule"; ch = true; }
        scanFiles(); if (!projModels.empty()) ImGui::Separator(); for (auto& m : projModels) if (ImGui::Selectable(m.c_str(), w.playerModel == m)) { w.playerModel = m; ch = true; }
        ImGui::EndCombo(); }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("The player's character. Its animations are picked by name: Idle, Walk, Run, Jump, Fall (Mixamo / Blender names work).\nScripts: world.player.set({ model: 'Models/Hero.glb' })."); }
    rowLabel("Field of View"); ch |= ImGui::SliderFloat("##fov", &w.fov, 40, 120, "%.0f deg");
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("li")) { propCols();
    rowLabel("Sky Color"); ch |= ImGui::ColorEdit3("##sky", &w.sky.x);
    rowLabel("Sky Light"); ch |= ImGui::ColorEdit3("##skl", &w.skyLight.x);
    rowLabel("Ground Light"); ch |= ImGui::ColorEdit3("##gl", &w.groundLight.x);
    rowLabel("Ambient Intensity"); ch |= ImGui::SliderFloat("##amb", &w.ambient, 0, 5, "%.2f");
    rowLabel("Exposure"); ch |= ImGui::SliderFloat("##exp", &w.exposure, 0.1f, 4, "%.2f");
    rowLabel("Physical Sky"); ch |= ImGui::Checkbox("##atmo", &w.atmosphere);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("The sky worked out from the sun like real air (like Unreal's Sky Atmosphere): blue at noon, orange and red at sunset,\ndark at night. The sun's colour and the sky's light on the level follow it (Sky Light and Ground Light are not used).");
    ImGui::BeginDisabled(!w.atmosphere); rowLabel("  Haze"); ch |= ImGui::SliderFloat("##haze", &w.haze, 0, 5, "%.2f"); ImGui::EndDisabled();
    { rowLabel("Volumetric Clouds"); bool on = w.clouds > 0; if (ImGui::Checkbox("##vcl", &on)) { w.clouds = on ? 0.45f : 0.f; ch = true; }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Real clouds in the sky (like Unreal's Volumetric Clouds): lit by the sun, dark underneath, glowing at sunset,\nmoving with the wind, and their shadows pass over the ground."); }
    if (w.clouds > 0) { rowLabel("  Coverage"); ch |= ImGui::SliderFloat("##vcc", &w.clouds, 0.02f, 1, "%.2f");
      rowLabel("  Height (m)"); ch |= ImGui::SliderFloat("##vch", &w.cloudHeight, 200, 6000, "%.0f", ImGuiSliderFlags_Logarithmic);
      rowLabel("  Thickness (m)"); ch |= ImGui::SliderFloat("##vct", &w.cloudThickness, 100, 4000, "%.0f", ImGuiSliderFlags_Logarithmic);
      rowLabel("  Wind (m/s)"); ch |= ImGui::SliderFloat("##vcw", &w.cloudSpeed, 0, 80, "%.0f");
      rowLabel("  Shadows"); ch |= ImGui::SliderFloat("##vcs", &w.cloudShadows, 0, 1, "%.2f"); }
    rowLabel("Shadow Softness"); ch |= ImGui::SliderFloat("##shs", &w.shadowSoftness, 0, 4, w.shadowSoftness > 0 ? "%.2f" : "sharp");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("How big the sun looks to the shadows: sharp where things touch, softer the farther the shadow falls (like real light).");
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Fog, Global Illumination, Reflections###Fog", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("fg")) { propCols();
    rowLabel("Exponential Fog"); ch |= ImGui::Checkbox("##fog", &w.fog);
    ImGui::BeginDisabled(!w.fog); rowLabel("Fog Color"); ch |= ImGui::ColorEdit3("##fc", &w.fogColor.x); rowLabel("Fog Density"); ch |= ImGui::SliderFloat("##fd", &w.fogDensity, 0.001f, 0.2f, "%.3f", ImGuiSliderFlags_Logarithmic);
      rowLabel("  Height Falloff"); ch |= ImGui::SliderFloat("##fhf", &w.fogHeightFalloff, 0, 1, w.fogHeightFalloff > 0 ? "%.3f" : "even", ImGuiSliderFlags_Logarithmic);
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Thick low down, thinner the higher it goes (like Unreal's Exponential Height Fog): valleys fill, hills rise out of it.");
      ImGui::BeginDisabled(w.fogHeightFalloff <= 0); rowLabel("  Base Height"); ch |= ImGui::DragFloat("##fhb", &w.fogBase, 0.5f); ImGui::EndDisabled();
      rowLabel("  Sun Glow"); ch |= ImGui::SliderFloat("##fss", &w.fogSunScatter, 0, 1, "%.2f");
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("The fog glows in the sun's colour looking towards it (Directional Inscattering)."); ImGui::EndDisabled();
    { rowLabel("Volumetric Fog"); bool on = w.volFog > 0; if (ImGui::Checkbox("##vf", &on)) { w.volFog = on ? 0.02f : 0.f; ch = true; }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("Light in the air (like Unreal's Volumetric Fog): shafts of sunlight through trees, windows and dust,\nthick near the ground and thinner higher up; the shadows cut it."); }
    if (w.volFog > 0) { rowLabel("  Density"); ch |= ImGui::SliderFloat("##vfd", &w.volFog, 0.0005f, 0.3f, "%.4f", ImGuiSliderFlags_Logarithmic);
      rowLabel("  Height Falloff (m)"); ch |= ImGui::SliderFloat("##vfh", &w.volFogHeight, 1, 500, "%.0f", ImGuiSliderFlags_Logarithmic);
      rowLabel("  Base Height"); ch |= ImGui::DragFloat("##vfb", &w.volFogBase, 0.5f);
      rowLabel("  Scattering"); ch |= ImGui::SliderFloat("##vfs", &w.volFogScatter, 0, 0.95f, "%.2f"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("How much brighter it glows looking towards the sun.");
      rowLabel("  Distance"); ch |= ImGui::SliderFloat("##vfx", &w.volFogDistance, 10, 2000, "%.0f m", ImGuiSliderFlags_Logarithmic); }
    rowLabel("Global Illumination"); ch |= ImGui::Checkbox("##gi", &w.gi); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Light bounces off walls and floors onto what is near (a red wall makes the floor by it red,\nrooms are dark inside and lit by their windows). Worked out by itself when the level changes.");
    if (w.gi) { ImGui::SameLine(); if (R.giFinished()) ImGui::TextDisabled("ready"); else ImGui::TextDisabled("%d%%", R.giTotal() ? R.giDone() * 100 / R.giTotal() : 0); }
    ImGui::BeginDisabled(!w.gi); rowLabel("  Bounced Light"); ch |= ImGui::SliderFloat("##gii", &w.giIntensity, 0, 4, "%.2f"); ImGui::EndDisabled();
    ImGui::BeginDisabled(!w.gi); rowLabel("  Dynamic"); ch |= ImGui::Checkbox("##gid", &w.giDynamic); ImGui::EndDisabled();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Worked out again all the time (like Lumen): a moving sun, day and night, lights switched on and off,\ndoors that open, things built and broken; the probes follow the camera through big levels.");
    rowLabel("Screen Space Reflections"); ch |= ImGui::Checkbox("##ssr", &w.ssr);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Shiny floors, water, metal and glass mirror what is on the screen (like Unreal's SSR);\nwhat is off screen comes from Sphere Reflection Captures and the sky.");
    ImGui::BeginDisabled(!w.ssr); rowLabel("  Intensity"); ch |= ImGui::SliderFloat("##ssri", &w.ssrIntensity, 0, 1, "%.2f");
    rowLabel("  Max Roughness"); ch |= ImGui::SliderFloat("##ssrr", &w.ssrMaxRoughness, 0.05f, 1, "%.2f"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Rougher surfaces than this don't get them (they are blurry anyway)."); ImGui::EndDisabled();
    rowLabel("Screen Space GI"); ch |= ImGui::SliderFloat("##ssgi", &w.ssgi, 0, 2, w.ssgi > 0 ? "%.2f" : "off");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Light bounced from what is on screen, moving things too (like Unreal's SSGI):\na red car makes the road under it red, a lit floor lights the room's corners. Adds to Global Illumination.");
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Post Process (Camera Effects)") && beginProps("pp")) { propCols(); PostProcess& q = w.post;
    auto tipIf = [](const char* tip) { if (tip && *tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip); };
    auto sl = [&](const char* l, const char* id, float* v, float lo, float hi, const char* tip, const char* fmt = "%.2f") { rowLabel(l); bool c = ImGui::SliderFloat(id, v, lo, hi, fmt); tipIf(tip); ch |= c; };
    auto head = [&](const char* t) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::Spacing(); ImGui::TextDisabled("%s", t); ImGui::TableNextColumn(); };
    head("EXPOSURE");
    { rowLabel("Auto Exposure"); bool on = q.autoExposure > 0.5f; if (ImGui::Checkbox("##pae", &on)) { q.autoExposure = on ? 1.f : 0.f; ch = true; }
      tipIf("Eye adaptation (like Unreal's Auto Exposure): coming out of a dark room the picture is too bright, then the eyes get used to it."); }
    sl("Compensation", "##pec", &q.exposureComp, -8, 8, "Brighter or darker, in stops (EV): +1 = twice as bright.", "%.1f EV");
    ImGui::BeginDisabled(q.autoExposure < 0.5f);
    sl("  Min Brightness", "##pemn", &q.exposureMin, -16, 16, "How far the eyes may darken the picture (EV).", "%.1f EV");
    sl("  Max Brightness", "##pemx", &q.exposureMax, -16, 16, "How far the eyes may brighten the picture (EV).", "%.1f EV");
    sl("  Speed", "##pesp", &q.adaptSpeed, 0.05f, 20, "How fast the eyes get used to the light.");
    ImGui::EndDisabled();
    head("LENS");
    sl("Bloom", "##pbl", &q.bloom, 0, 4, "How much bright light glows (1 = as is).");
    sl("Lens Flare", "##plf", &q.lensFlare, 0, 4, "Ghosts and a halo from bright lights, like a camera lens.");
    sl("Sun Shafts", "##pss", &q.sunShafts, 0, 4, "Rays of light from the sun through trees, windows and clouds (god rays).");
    sl("Depth of Field", "##pdf", &q.dof, 0, 1, "Blur away from the focus distance, like a camera with a wide aperture (bokeh).");
    ImGui::BeginDisabled(q.dof <= 0);
    rowLabel("  Focus Distance"); ch |= ImGui::DragFloat("##pfd", &q.focusDistance, 0.05f, 0.05f, 100000, "%.2f m", ImGuiSliderFlags_Logarithmic); tipIf("How far away things are sharp (metres).");
    rowLabel("  Focus Range"); ch |= ImGui::DragFloat("##pfr", &q.focusRange, 0.05f, 0, 10000, "%.2f m"); tipIf("How deep the sharp part is (metres).");
    ImGui::EndDisabled();
    sl("Motion Blur", "##pmb", &q.motionBlur, 0, 1, "Things that move fast, and the camera turning, are smeared (the shutter: 0.5 = half a frame).");
    sl("Chromatic Aberration", "##pc", &q.chromatic, 0, 1, "Red and blue split towards the edges, like a lens.");
    sl("Vignette", "##pv", &q.vignette, 0, 1, "Darker corners.");
    head("COLOR GRADING");
    { rowLabel("Tonemapper"); const char* T[] = {"ACES (default)", "AgX", "Neutral (Khronos PBR)", "None"}; int k = (int)q.tonemapper;
      if (ImGui::Combo("##ptmo", &k, T, 4)) { q.tonemapper = (float)k; ch = true; } tipIf("How bright light is fitted on the screen. AgX: bright colours turn to white naturally; Neutral: colours as they are."); }
    sl("Temperature", "##ptm", &q.temperature, -1, 1, "Cold (blue) to warm (orange).");
    rowLabel("Tint"); ch |= ImGui::ColorEdit3("##ptn", &q.tint.x);
    sl("Saturation", "##pst", &q.saturation, 0, 2, "0 = black and white, 1 = as is.");
    sl("Contrast", "##pct", &q.contrast, 0, 2, "1 = as is.");
    rowLabel("Lift (shadows)"); ch |= ImGui::DragFloat3("##plift", &q.lift.x, 0.002f, -0.5f, 0.5f, "%.3f"); tipIf("Raises or lowers the dark parts (per colour).");
    rowLabel("Gamma (mids)"); ch |= ImGui::DragFloat3("##pgam", &q.gammaC.x, 0.005f, 0.2f, 3.f, "%.2f"); tipIf("Brighter or darker middle tones (per colour, 1 = as is).");
    rowLabel("Gain (lights)"); ch |= ImGui::DragFloat3("##pgain", &q.gain.x, 0.005f, 0.f, 3.f, "%.2f"); tipIf("Brighter or darker light parts (per colour, 1 = as is).");
    rowLabel("Color Lookup (LUT)"); ch |= textureSlot("plut", q.lut, false);
    if (!q.lut.empty()) sl("  LUT Amount", "##plua", &q.lutAmount, 0, 1, "How much of the lookup table.");
    rowLabel(""); if (ImGui::SmallButton("Export Neutral LUT")) exportNeutralLut(); tipIf("Writes Textures/NeutralLUT.png (1024 x 32) into the project: grade a screenshot with it in a photo editor,\nsave the changed LUT, then pick it above (the way Unity and Unreal do it).");
    head("FILM");
    sl("Sharpen", "##psh", &q.sharpen, 0, 1, "Crisper edges (good with TAA).");
    sl("Film Grain", "##pg", &q.grain, 0, 1, "Moving noise, like film or a cheap camera.");
    sl("Scanlines", "##ps", &q.scanlines, 0, 1, "Thin dark lines, like an old screen.");
    sl("VHS", "##ph", &q.vhs, 0, 1, "A worn tape: wobbling lines, colour bleed, a rolling tracking band (found footage, horror).");
    rowLabel(""); if (ImGui::Button("Reset")) { q = PostProcess(); ch = true; } ImGui::SameLine(); if (ImGui::Button("Found Footage")) { q = PostProcess(); q.vhs = 0.6f; q.grain = 0.35f; q.vignette = 0.45f; q.chromatic = 0.3f; q.scanlines = 0.25f; q.saturation = 0.8f; ch = true; }
    ImGui::SameLine(); if (ImGui::Button("Cinematic")) { q = PostProcess(); q.vignette = 0.35f; q.grain = 0.12f; q.contrast = 1.12f; q.temperature = 0.15f; q.bloom = 1.4f; q.tonemapper = 1; q.lensFlare = 0.4f; q.sunShafts = 0.8f; q.motionBlur = 0.5f; q.sharpen = 0.2f; ch = true; }
    ImGui::SameLine(); if (ImGui::Button("Realistic")) { q = PostProcess(); q.autoExposure = 1; q.bloom = 1.2f; q.sunShafts = 0.6f; q.motionBlur = 0.4f; q.sharpen = 0.25f; ch = true; }
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Navigation (AI)") && beginProps("nv")) { propCols(); NavSettings& n = w.nav;
    rowLabel("Show (P)"); ImGui::Checkbox("##nvs", &showNav);
    rowLabel("Agent Radius"); ch |= ImGui::DragFloat("##nvr", &n.radius, 0.01f, 0.05f, 5, "%.2f m"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("How wide the characters are: they keep this far from walls.");
    rowLabel("Agent Height"); ch |= ImGui::DragFloat("##nvh", &n.height, 0.02f, 0.2f, 20, "%.2f m"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("They don't walk under anything lower than this.");
    rowLabel("Max Step Height"); ch |= ImGui::DragFloat("##nvst", &n.step, 0.01f, 0.f, 3, "%.2f m");
    rowLabel("Max Slope"); ch |= ImGui::SliderFloat("##nvsl", &n.maxSlope, 5, 85, "%.0f deg");
    rowLabel("Cell Size"); ch |= ImGui::DragFloat("##nvc", &n.cell, 0.01f, 0.1f, 4, "%.2f m"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Smaller = finer (narrow doors), slower to make. Big levels get coarser cells by themselves.");
    rowLabel(""); ImGui::TextDisabled("Scripts: self.moveTo(...). Blueprints: AI Move To.");
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Physics", ImGuiTreeNodeFlags_DefaultOpen) && beginProps("wp")) { propCols();
    rowLabel("Gravity Z"); ch |= ImGui::DragFloat("##grav", &w.gravity, 0.05f, -100, 100, "%.2f m/s2");
    rowLabel("Kill Z"); ch |= ImGui::DragFloat("##kz", &w.killZ, 0.5f, -10000, 1000, "%.1f m");
    ImGui::EndTable(); }
  if (ch) touch();
  ImGui::End();
}

/* ------------------------------------------------------------------ Place Actors */
void Editor::drawPlaceActors() {
  if (!ImGui::Begin("Place Actors", &wPlaceActors)) { ImGui::End(); return; }
  ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##paf", "Search Classes", &paFilter);
  std::string f = paFilter; std::transform(f.begin(), f.end(), f.begin(), ::tolower);
  auto entry = [&](const char* label, const std::string& payload, int icon) {
    std::string l = label; std::transform(l.begin(), l.end(), l.begin(), ::tolower); if (!f.empty() && l.find(f) == std::string::npos) return;
    ImGui::PushID(payload.c_str()); ImVec2 p = ImGui::GetCursorScreenPos(); float h = ImGui::GetFrameHeight() + 8;
    if (ImGui::Selectable("##e", false, 0, {0, h})) { auto bar = payload.find('|'); addActor(payload.substr(0, bar), bar == std::string::npos ? "" : payload.substr(bar + 1)); }
    if (ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("PGE_ADD", payload.data(), payload.size()); ImGui::Text("Place %s", label); ImGui::EndDragDropSource(); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click to place in front of the camera, or drag into the viewport");
    ImDrawList* dl = ImGui::GetWindowDrawList(); dl->AddRectFilled({p.x + 2, p.y + 2}, {p.x + h - 2, p.y + h - 2}, IM_COL32(15, 15, 15, 255), 3);
    drawIcon(dl, {p.x + h / 2, p.y + h / 2}, h * 0.32f, icon, IM_COL32(190, 190, 190, 255)); dl->AddText({p.x + h + 8, p.y + (h - ImGui::GetFontSize()) / 2}, ImGui::GetColorU32(ImGuiCol_Text), label);
    ImGui::PopID(); };
  if (ImGui::CollapsingHeader("Basic", ImGuiTreeNodeFlags_DefaultOpen)) { entry("Landscape", "Landscape", IC_Cube); entry("Empty Actor", "Empty", IC_Select); entry("Player Start", "PlayerStart", IC_Play); entry("Trigger Box", "TriggerBox", IC_Window); entry("Camera Actor", "CameraActor", IC_Window); entry("Text Render", "TextRender", IC_Script); }
  if (ImGui::CollapsingHeader("Physics", ImGuiTreeNodeFlags_DefaultOpen)) { entry("Vehicle (Car)", "Vehicle", IC_Play); entry("Physics Constraint", "PhysicsConstraint", IC_Gear); entry("Physics Box", "PhysicsBox", IC_Cube); entry("Destructible Wall", "DestructibleWall", IC_Cube); entry("Cloth", "Cloth", IC_Window); }
  if (ImGui::CollapsingHeader("World", ImGuiTreeNodeFlags_DefaultOpen)) { entry("Foliage", "Foliage", IC_Cube); entry("Water Body (lake, sea)", "WaterBody", IC_Window); entry("Spline (path)", "Spline", IC_Select); }
  if (ImGui::CollapsingHeader("Visual Effects", ImGuiTreeNodeFlags_DefaultOpen)) { for (auto& [id, s] : P.vfx) entry(id.c_str(), "ParticleSystem|" + id, IC_Gear);
    for (auto& pr : vfxPresets()) if (!P.vfx.count("NS_" + pr)) { std::string l = pr + " (" + vfxPresetAr(pr) + ")"; entry(l.c_str(), "ParticleSystem|" + pr, IC_Gear); } }
  if (ImGui::CollapsingHeader("Lights", ImGuiTreeNodeFlags_DefaultOpen)) for (const char* t : {"DirectionalLight", "PointLight", "SpotLight", "RectLight", "ReflectionCapture"}) entry(actorTypeLabel(t), t, IC_Gear);
  if (ImGui::CollapsingHeader("Shapes", ImGuiTreeNodeFlags_DefaultOpen)) for (int i = 0; i < MESH_COUNT; i++) entry(MESHES[i], std::string("StaticMesh|") + MESHES[i], IC_Cube);
  ImGui::End();
}

/* ------------------------------------------------------------------ Content Browser */
void Editor::drawContent() {
  if (!ImGui::Begin("Content Browser", &wContent)) { ImGui::End(); return; }
  if (ImGui::Button("+ Add")) ImGui::OpenPopup("cbAdd"); ImGui::SameLine();
  if (!console) { if (ImGui::Button("Import")) importDialog(); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Bring a model (.glb, .gltf) or a picture (.png, .jpg, .tga) into the project.\nOr drop the files on this window."); ImGui::SameLine(); }
  if (ImGui::Button("Save All")) save(); ImGui::SameLine();
  ImGui::SetNextItemWidth(220); ImGui::InputTextWithHint("##cbf", "Search Content", &cbFilter);
  ImGui::SameLine(); ImGui::TextDisabled("Content > %s", cbFolder.c_str());
  if (ImGui::BeginPopup("cbAdd")) { if (ImGui::MenuItem("Level Sequence")) { seqOpen = newDirectorAsset("sequence", ""); wSeq = true; cbFolder = "Cinematics"; }
    if (ImGui::MenuItem("Behavior Tree")) { btOpen = newDirectorAsset("behavior", ""); wBt = true; cbFolder = "AI"; } if (ImGui::MenuItem("State Machine")) { smOpen = newDirectorAsset("animGraph", ""); wSm = true; cbFolder = "AI"; }
    if (ImGui::MenuItem("Data Table")) { tableOpen = newDirectorAsset("table", ""); wTables = true; cbFolder = "Data"; } if (ImGui::MenuItem("Widget Blueprint")) { widgetOpen = newDirectorAsset("widget", ""); wWidget = true; widgetSel.clear(); cbFolder = "UI"; } if (ImGui::MenuItem("Dialogue")) { dlgOpen = newDirectorAsset("dialogue", ""); wDlg = true; cbFolder = "Cinematics"; } if (ImGui::MenuItem("Quest")) { questOpen = newDirectorAsset("quest", ""); wQuest = true; cbFolder = "Cinematics"; } ImGui::Separator();
    if (ImGui::MenuItem("Level")) run("newLevel"); if (ImGui::MenuItem("Material")) run("newMaterial"); if (ImGui::MenuItem("Blueprint")) run("newBlueprint"); if (ImGui::MenuItem("Script")) run("newScript");
    if (ImGui::BeginMenu("Particle System (VFX)")) { if (ImGui::MenuItem("Empty")) { vfxOpen = newVfx(""); wVfx = true; cbFolder = "VFX"; } ImGui::Separator();
      for (auto& pr : vfxPresets()) { std::string l = pr + "   " + vfxPresetAr(pr); if (ImGui::MenuItem(l.c_str())) { vfxOpen = newVfx(pr); wVfx = true; cbFolder = "VFX"; } } ImGui::EndMenu(); }
    ImGui::EndPopup(); }
  ImGui::Separator();
  ImGui::BeginChild("folders", {170, 0}, ImGuiChildFlags_ResizeX);
  if (ImGui::TreeNodeEx("Content", ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth)) {
    for (const char* f : {"Levels", "Materials", "Scripts", "VFX", "Cinematics", "AI", "Data", "UI", "Models", "Textures", "Shapes"}) { if (ImGui::TreeNodeEx(f, ImGuiTreeNodeFlags_Leaf | ImGuiTreeNodeFlags_SpanAvailWidth | (cbFolder == f ? ImGuiTreeNodeFlags_Selected : 0))) ImGui::TreePop(); if (ImGui::IsItemClicked()) cbFolder = f; }
    ImGui::TreePop(); }
  ImGui::EndChild(); ImGui::SameLine();
  ImGui::BeginChild("assets", {0, 0});
  if (cbFolder == "Models" || cbFolder == "Textures") scanFiles();
  std::string flt = cbFilter; std::transform(flt.begin(), flt.end(), flt.begin(), ::tolower);
  float tile = 96 * ImGui::GetIO().FontGlobalScale * win.dpi, avail = ImGui::GetContentRegionAvail().x; int cols = std::max(1, (int)(avail / (tile + 10))); int n = 0;
  std::string delMat, delScript, delLevel, dupMat;
  auto tileItem = [&](const std::string& id, const std::string& label, const char* kind, ImU32 color, const char* payloadType, std::function<void()> open, std::function<void()> ctx) {
    std::string l = label; std::transform(l.begin(), l.end(), l.begin(), ::tolower); if (!flt.empty() && l.find(flt) == std::string::npos) return;
    if (n % cols) ImGui::SameLine(); n++;
    ImGui::PushID(id.c_str()); ImGui::BeginGroup(); ImVec2 p = ImGui::GetCursorScreenPos();
    bool selected = (cbFolder == "Levels" && id == level) || (cbFolder == "Materials" && id == materialOpen);
    ImGui::Selectable("##t", selected, ImGuiSelectableFlags_AllowDoubleClick, {tile, tile + 34});
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0)) open();
    if (payloadType && ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload(payloadType, id.data(), id.size()); ImGui::Text("%s", label.c_str()); ImGui::EndDragDropSource(); }
    if (ImGui::BeginPopupContextItem("ctx")) { ImGui::TextDisabled("%s", label.c_str()); if (ImGui::MenuItem("Open")) open(); ctx(); ImGui::EndPopup(); }
    ImDrawList* dl = ImGui::GetWindowDrawList(); dl->AddRectFilled({p.x + 4, p.y + 4}, {p.x + tile - 4, p.y + tile - 8}, IM_COL32(18, 18, 18, 255), 4);
    dl->AddRectFilled({p.x + 4, p.y + tile - 11}, {p.x + tile - 4, p.y + tile - 8}, color);
    if (std::strcmp(kind, "Material") == 0) { auto it = P.materials.find(id); if (it != P.materials.end()) { glm::vec3 c = it->second.color; dl->AddCircleFilled({p.x + tile / 2, p.y + tile / 2 - 4}, tile * 0.3f, ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, 1}), 32);
        dl->AddCircleFilled({p.x + tile / 2 - tile * 0.09f, p.y + tile / 2 - 4 - tile * 0.09f}, tile * 0.07f, IM_COL32(255, 255, 255, (int)(150 * (1 - it->second.roughness))), 16); } }
    else if (std::strcmp(kind, "Texture") == 0) { const Texture* t = texture(id, true); if (t && t->id) dl->AddImage((ImTextureID)(intptr_t)t->id, {p.x + 10, p.y + 10}, {p.x + tile - 10, p.y + tile - 16}); else dl->AddText({p.x + tile / 2 - 4, p.y + tile / 2 - 10}, IM_COL32(255, 90, 90, 255), "?"); }
    else drawIcon(dl, {p.x + tile / 2, p.y + tile / 2 - 4}, tile * 0.26f, std::strcmp(kind, "Script") == 0 ? IC_Script : std::strcmp(kind, "Level") == 0 ? IC_Window : IC_Cube, IM_COL32(200, 200, 200, 255));
    ImGui::PushClipRect(p, {p.x + tile, p.y + tile + 40}, true);
    dl->AddText({p.x + 6, p.y + tile - 4}, ImGui::GetColorU32(ImGuiCol_Text), label.c_str()); dl->AddText({p.x + 6, p.y + tile + 12}, ImGui::GetColorU32(ImGuiCol_TextDisabled), kind);
    ImGui::PopClipRect(); ImGui::EndGroup(); ImGui::PopID(); };
  if (cbFolder == "Levels") for (auto& [ln, lv] : P.levels) { std::string name = ln;
    tileItem(ln, ln + (ln == P.startLevel ? " (start)" : ""), "Level", IM_COL32(230, 140, 40, 255), nullptr, [&, name] { openLevel(name); },
      [&, name] { if (ImGui::MenuItem("Set as Start Level")) { P.startLevel = name; touch(); } if (ImGui::MenuItem("Delete", nullptr, false, P.levels.size() > 1)) delLevel = name; }); }
  if (cbFolder == "Materials") for (auto& [id, m] : P.materials) { std::string mid = id;
    tileItem(id, id, "Material", IM_COL32(60, 180, 90, 255), "PGE_MAT", [&, mid] { materialOpen = mid; wMaterial = true; ImGui::SetWindowFocus("Material Editor"); },
      [&, mid] { if (ImGui::MenuItem("Duplicate")) dupMat = mid; if (ImGui::MenuItem("Delete", nullptr, false, mid != "M_Default")) delMat = mid; }); }
  if (cbFolder == "Scripts") for (auto& [id, s] : P.scripts) { std::string sid = id;
    tileItem(id, s.name, s.blueprint() ? "Blueprint" : "Script", s.blueprint() ? IM_COL32(60, 120, 255, 255) : IM_COL32(60, 130, 230, 255), "PGE_SCRIPT", [&, sid] { openScript(sid); }, [&, sid] { if (ImGui::MenuItem("Delete")) delScript = sid; }); }
  std::string delVfx, dupVfx;
  // the director's assets: sequences, behavior trees and state machines, data tables
  { std::string delKind, delId;
    auto dirTiles = [&](std::map<std::string, nlohmann::json>& m, const char* kind, ImU32 col, bool& win, std::string& open, const char* key) {
      for (auto& [id, _] : m) { std::string aid = id; tileItem(std::string(key) + "|" + id, id, kind, col, nullptr, [&, aid] { open = aid; win = true; ImGui::SetWindowFocus(kind); },
        [&, aid] { if (ImGui::MenuItem("Open")) { open = aid; win = true; } if (ImGui::MenuItem("Delete")) { delKind = key; delId = aid; } }); } };
    if (cbFolder == "Cinematics") { dirTiles(P.sequences, "Sequencer", IM_COL32(220, 70, 90, 255), wSeq, seqOpen, "seq"); dirTiles(P.dialogues, "Dialogue Editor", IM_COL32(240, 170, 60, 255), wDlg, dlgOpen, "dlg"); dirTiles(P.quests, "Quest Editor", IM_COL32(120, 200, 90, 255), wQuest, questOpen, "qst"); }
    if (cbFolder == "AI") { dirTiles(P.behaviors, "Behavior Tree", IM_COL32(120, 70, 200, 255), wBt, btOpen, "bt"); dirTiles(P.animGraphs, "State Machine", IM_COL32(230, 120, 40, 255), wSm, smOpen, "sm"); }
    if (cbFolder == "Data") dirTiles(P.tables, "Data Tables", IM_COL32(60, 170, 150, 255), wTables, tableOpen, "dt");
    if (cbFolder == "UI") dirTiles(P.widgets, "Widget Designer", IM_COL32(70, 150, 240, 255), wWidget, widgetOpen, "wbp");
    if (!delId.empty()) { (delKind == "seq" ? P.sequences : delKind == "bt" ? P.behaviors : delKind == "sm" ? P.animGraphs : delKind == "dlg" ? P.dialogues : delKind == "qst" ? P.quests : delKind == "wbp" ? P.widgets : P.tables).erase(delId); touch(); } }
  if (cbFolder == "VFX") for (auto& [id, sys] : P.vfx) { std::string vid = id;
    tileItem("ParticleSystem|" + id, id, "Particle System", IM_COL32(255, 140, 40, 255), "PGE_ADD", [&, vid] { vfxOpen = vid; wVfx = true; ImGui::SetWindowFocus("VFX Editor"); },
      [&, vid] { if (ImGui::MenuItem("Place in Level")) addActor("ParticleSystem", vid); if (ImGui::MenuItem("Duplicate")) dupVfx = vid; if (ImGui::MenuItem("Delete")) delVfx = vid; }); }
  if (cbFolder == "Shapes") for (int i = 0; i < MESH_COUNT; i++) { std::string m = MESHES[i];
    tileItem("StaticMesh|" + m, m, "Static Mesh", IM_COL32(40, 180, 220, 255), "PGE_ADD", [&, m] { addActor("StaticMesh", m); }, [] {}); }
  if (cbFolder == "Models") for (auto& m : projModels) { std::string mm = m;
    tileItem("StaticMesh|" + m, fs::u8path(m).stem().u8string(), "Model", IM_COL32(230, 90, 170, 255), "PGE_ADD", [&, mm] { addActor("StaticMesh", mm); },
      [&, mm] { ImGui::TextDisabled("%s", mm.c_str()); if (ImGui::MenuItem("Place in Level")) addActor("StaticMesh", mm); if (!console && ImGui::MenuItem("Show in Folder")) openInExplorer((fs::u8path(P.path).parent_path() / fs::u8path(mm)).parent_path().u8string()); }); }
  if (cbFolder == "Textures") for (auto& t : projTextures) { std::string tt = t;
    tileItem(t, fs::u8path(t).filename().u8string(), "Texture", IM_COL32(200, 60, 60, 255), "PGE_TEX", [&, tt] { if (P.materials.count(materialOpen)) { P.materials[materialOpen].baseMap = tt; touch(); wMaterial = true; } else notify("Drag the picture into a slot of the Material Editor"); },
      [&, tt] { ImGui::TextDisabled("%s", tt.c_str()); if (!console && ImGui::MenuItem("Show in Folder")) openInExplorer((fs::u8path(P.path).parent_path() / fs::u8path(tt)).parent_path().u8string()); }); }
  if (!n) ImGui::TextDisabled(cbFolder == "Models" || cbFolder == "Textures" ? (console ? "Nothing here yet: put files in the project's Models / Textures folders." : "Nothing here yet: Import, or drop .glb / .gltf models and .png / .jpg pictures on the window.") : flt.empty() ? "This folder is empty. Use + Add." : "Nothing matches the search.");
  ImGui::EndChild();
  auto inUse = [&](auto pred) { int k = 0; for (auto& [ln, lv] : P.levels) for (auto& a : lv.actors) k += pred(a); return k; };
  if (!dupVfx.empty()) { VfxSystem c = P.vfx[dupVfx]; std::string id = uniqueName(dupVfx + "_Copy"); while (P.vfx.count(id)) id += "_"; c.name = id; P.vfx[id] = c; touch(); }
  if (!delVfx.empty()) { int k = inUse([&](const Actor& a) { return a.type == "ParticleSystem" && a.particles.system == delVfx; }); P.vfx.erase(delVfx); if (vfxOpen == delVfx) vfxOpen.clear(); touch();
    logMsg("Deleted " + delVfx + (k ? " (" + std::to_string(k) + " Particle System actor(s) now play nothing)" : "")); }
  if (!dupMat.empty()) { std::string id = newMaterial(dupMat + "_Copy"); Material m = P.materials[dupMat]; m.name = id; P.materials[id] = m; }
  if (!delMat.empty()) { int k = inUse([&](const Actor& a) { return a.type == "StaticMesh" && a.material == delMat; });
    for (auto& [ln, lv] : P.levels) for (auto& a : lv.actors) if (a.material == delMat) a.material = "M_Default";
    P.materials.erase(delMat); if (materialOpen == delMat) { materialOpen.clear(); wMaterial = false; } touch(); logMsg("Deleted " + delMat + (k ? " (" + std::to_string(k) + " actor(s) now use M_Default)" : "")); }
  if (!delScript.empty()) { int k = inUse([&](const Actor& a) { return a.script == delScript; });
    for (auto& [ln, lv] : P.levels) for (auto& a : lv.actors) if (a.script == delScript) a.script.clear();
    P.scripts.erase(delScript); bpTabs.erase(std::remove_if(bpTabs.begin(), bpTabs.end(), [&](auto& t) { return t->id == delScript; }), bpTabs.end()); tabs.erase(std::remove_if(tabs.begin(), tabs.end(), [&](const ScriptTab& t) { return t.id == delScript; }), tabs.end()); touch();
    logMsg("Deleted " + delScript + (k ? " (removed from " + std::to_string(k) + " actor(s))" : "")); }
  if (!delLevel.empty()) { auto& v = P.levels; v.erase(std::remove_if(v.begin(), v.end(), [&](auto& x) { return x.first == delLevel; }), v.end());
    if (P.startLevel == delLevel) P.startLevel = v[0].first; if (level == delLevel) openLevel(P.startLevel); touch(); logMsg("Deleted level " + delLevel); }
  ImGui::End();
}

/* ------------------------------------------------------------------ Output Log */
void Editor::drawLog() {
  if (focusLog) { ImGui::SetNextWindowFocus(); focusLog = false; }
  if (!ImGui::Begin("Output Log", &wLog)) { ImGui::End(); return; }
  ImGui::SetNextItemWidth(260); ImGui::InputTextWithHint("##lf", "Search Log", &logFilter); ImGui::SameLine(); if (ImGui::Button("Clear")) logClear();
  ImGui::Separator(); ImGui::BeginChild("lines", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);
  std::string f = logFilter; std::transform(f.begin(), f.end(), f.begin(), ::tolower);
  for (auto& l : logLines()) {
    if (!f.empty()) { std::string t = l.text; std::transform(t.begin(), t.end(), t.begin(), ::tolower); if (t.find(f) == std::string::npos) continue; }
    ImVec4 c = l.kind == LogKind::Error ? ImVec4(1, 0.42f, 0.42f, 1) : l.kind == LogKind::Warn ? ImVec4(1, 0.8f, 0.35f, 1) : l.kind == LogKind::Ok ? ImVec4(0.5f, 0.85f, 0.5f, 1) : ImVec4(0.8f, 0.8f, 0.8f, 1);
    ImGui::TextDisabled("[%s]", l.time.c_str()); ImGui::SameLine(); ImGui::TextColored(c, "%s", l.text.c_str());
  }
  if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 20) ImGui::SetScrollHereY(1.0f);
  ImGui::EndChild(); ImGui::End();
}

/* ------------------------------------------------------------------ Script Editor */
void Editor::drawScripts() {
  if (!ImGui::Begin("Script Editor", &wScripts)) { ImGui::End(); return; }
  if (tabs.empty()) { ImGui::TextDisabled("No script open. Double-click a script in the Content Browser, or use Tools > New Script."); ImGui::End(); return; }
  if (ImGui::Button("Compile (F7)")) compileScripts(false); ImGui::SameLine(); if (ImGui::Button("Save")) save(); ImGui::SameLine();
  if (ImGui::Button("API Reference")) wApi = true; ImGui::SameLine(); ImGui::TextDisabled("JavaScript - Ctrl+/ comments - hover a name for help");
  int closeIdx = -1;
  if (ImGui::BeginTabBar("scripttabs", ImGuiTabBarFlags_Reorderable | ImGuiTabBarFlags_AutoSelectNewTabs)) {
    for (size_t i = 0; i < tabs.size(); i++) { ScriptTab& t = tabs[i]; bool open = true; bool changed = t.ed->GetText() != t.savedText;
      ImGuiTabItemFlags fl = (changed ? ImGuiTabItemFlags_UnsavedDocument : 0) | (t.focus ? ImGuiTabItemFlags_SetSelected : 0); t.focus = false;
      std::string label = t.id + ".js###" + t.id;
      if (ImGui::BeginTabItem(label.c_str(), &open, fl)) {
        if (!t.error.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 110, 110, 255)); ImGui::TextWrapped("%s", t.error.c_str()); ImGui::PopStyleColor();
          if (t.errorLine > 0) { ImGui::SameLine(); if (ImGui::SmallButton("Go to line")) { t.ed->SetCursorPosition(t.errorLine - 1, 0); t.ed->SelectLine(t.errorLine - 1); } } }
        ImGui::PushFont(ImGui::GetIO().Fonts->Fonts.Size > 2 ? ImGui::GetIO().Fonts->Fonts[2] : ImGui::GetFont());
        t.ed->mBreakpointLines.clear(); { auto it = dbg.lineBps.find(t.id); if (it != dbg.lineBps.end()) for (int l : it->second) t.ed->mBreakpointLines.insert(l); }
        t.ed->mDebugLine = dbgWaiting_ && dbg.hit.script == t.id && dbg.hit.line > 0 ? dbg.hit.line : -1;
        t.ed->Render(("##code" + t.id).c_str(), ImGui::IsWindowFocused(), ImVec2(0, 0), false);
        if (t.ed->mGutterClick > 0) { dbg.toggleLine(t.id, t.ed->mGutterClick); t.ed->mGutterClick = -1; saveBreakpoints(); }   // the debugger: click left of a line number
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_F9, false)) { int l = 0, c = 0; t.ed->GetCursorPosition(l, c); dbg.toggleLine(t.id, l + 1); saveBreakpoints(); }
        if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) codeFocusedNext_ = true;
        ImGui::PopFont();
        ImGui::EndTabItem();
      }
      if (!open) closeIdx = (int)i;
    }
    ImGui::EndTabBar();
  }
  if (closeIdx >= 0) { ScriptTab& t = tabs[closeIdx]; auto it = P.scripts.find(t.id); std::string txt = t.ed->GetText();
    if (it != P.scripts.end() && it->second.code != txt) { it->second.code = txt; touch(); }   // keep the edits (Ctrl+Z undoes)
    tabs.erase(tabs.begin() + closeIdx); }
  ImGui::End();
}

}
