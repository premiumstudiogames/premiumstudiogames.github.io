// The Debugger and the Profiler windows.
//   Debugger (like Visual Studio's / Unreal's): breakpoints on script lines (click left of the line numbers, or F9) and on
//   Blueprint nodes (F9, or right-click a node); in Play the game stops there and the editor keeps running: the call stack,
//   the variables (a Blueprint node's pins), watches; Continue F5, Step Over F10, Step Into F11, Step Out Shift+F11, Stop
//   Shift+F5. "Pause on errors" stops where a script fails. Breakpoints are kept in the project's Saved/breakpoints.json.
//   Profiler (like Unreal Insights): the last 600 frames as a graph (CPU and GPU), one frame's timeline, tables of the
//   CPU parts, the GPU's render passes, the scripts' events and the counters; save / open captures (Saved/Profiling).
#include "editor.h"
#include "platform.h"
#include "log.h"
#include <TextEditor.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <SDL.h>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <ctime>

namespace pge {
namespace fs = std::filesystem;
using json = nlohmann::json;

/* ------------------------------------------------------------------ the debugger */
void Editor::openAt(const std::string& script, int line, int node) {
  if (!P.scripts.count(script)) return;
  if (node || P.scripts[script].blueprint()) { openBlueprint(script); for (auto& t : bpTabs) if (t->id == script) { t->focus = true;
      if (node) { int g = -1; for (size_t k = 0; k < t->bp.funcs.size(); k++) for (auto& n : t->bp.funcs[k].nodes) if (n.id == node) g = (int)k; t->graph = g; t->centerOn = node; t->sel = {node}; } }
    ImGui::SetWindowFocus("Blueprint Editor"); return; }
  openScript(script); for (auto& t : tabs) if (t.id == script) { t.focus = true; if (line > 0) { t.ed->SetCursorPosition(line - 1, 0); t.ed->SelectLine(line - 1); } }
  ImGui::SetWindowFocus("Script Editor");
}
DbgAction Editor::debugPause(DbgHit& h) {
  if (dbgWaiting_) return DbgAction::Continue;   // never inside itself
  dbgWaiting_ = true; dbgAct_ = DbgAction::Continue; wDebugger = true; dbgFocus_ = true;
  if (SDL_GetRelativeMouseMode()) SDL_SetRelativeMouseMode(SDL_FALSE); mouseFree = true;
  std::string where = h.script + (h.node ? " node " + std::to_string(h.node) : " line " + std::to_string(h.line)) + (h.actor.empty() ? "" : " (" + h.actor + ")");
  logMsg(h.error.empty() ? "Debugger: stopped at " + where : "Debugger: " + where + ": " + h.error, h.error.empty() ? LogKind::Info : LogKind::Error);
  openAt(h.script, h.line, h.node);
  while (dbgWaiting_ && !quit_) {   // the editor runs (the game doesn't) until Continue, a step or Stop
    SDL_Event e; while (SDL_PollEvent(&e)) event(e);
    frame(); if (pauseTick) pauseTick();
  }
  if (quit_) dbgAct_ = DbgAction::Stop;
  dbgWaiting_ = false; for (auto& t : tabs) t.ed->mDebugLine = -1;
  if (dbgAct_ == DbgAction::Stop) dbgStopAfter_ = true;
  else if (playing && game && game->wantsMouseLock() && dbgAct_ == DbgAction::Continue) { mouseFree = false; SDL_SetRelativeMouseMode(SDL_TRUE); ImGui::SetWindowFocus("Viewport"); }
  return dbgAct_;
}
void Editor::debugKeys() {
  ImGuiIO& io = ImGui::GetIO(); auto K = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  if (!dbgWaiting_) return;
  auto go = [&](DbgAction a) { dbgAct_ = a; dbgWaiting_ = false; };
  if (K(ImGuiKey_F5)) go(io.KeyShift ? DbgAction::Stop : DbgAction::Continue);
  else if (K(ImGuiKey_F10)) go(DbgAction::StepOver);
  else if (K(ImGuiKey_F11)) go(io.KeyShift ? DbgAction::StepOut : DbgAction::StepInto);
}
void Editor::saveBreakpoints() {
  if (P.path.empty()) return; json j = json::object(), l = json::object(), n = json::object();
  for (auto& [s, v] : dbg.lineBps) if (!v.empty()) l[s] = std::vector<int>(v.begin(), v.end());
  for (auto& [s, v] : dbg.nodeBps) if (!v.empty()) n[s] = std::vector<int>(v.begin(), v.end());
  j["lines"] = l; j["nodes"] = n; j["watches"] = dbg.watches; j["pauseOnErrors"] = dbg.pauseOnErrors;
  fs::path d = fs::u8path(P.path).parent_path() / "Saved"; std::error_code ec; fs::create_directories(d, ec); std::ofstream(d / "breakpoints.json") << j.dump(1);
}
void Editor::loadBreakpoints() {
  dbg.lineBps.clear(); dbg.nodeBps.clear(); dbg.watches.clear(); if (P.path.empty()) return;
  std::ifstream in(fs::u8path(P.path).parent_path() / "Saved" / "breakpoints.json"); if (!in) return; std::string t((std::istreambuf_iterator<char>(in)), {});
  json j = json::parse(t, nullptr, false); if (!j.is_object()) return;
  auto rd = [&](const char* k, std::map<std::string, std::set<int>>& m) { if (j.contains(k) && j[k].is_object()) for (auto& [s, v] : j[k].items()) if (v.is_array()) for (auto& x : v) if (x.is_number_integer()) m[s].insert(x.get<int>()); };
  rd("lines", dbg.lineBps); rd("nodes", dbg.nodeBps);
  if (j.contains("watches") && j["watches"].is_array()) for (auto& w : j["watches"]) if (w.is_string()) dbg.watches.push_back(w.get<std::string>());
  dbg.pauseOnErrors = j.value("pauseOnErrors", true);
}
void Editor::drawDebugger() {
  if (dbgFocus_) { ImGui::SetNextWindowFocus(); dbgFocus_ = false; }
  ImGui::SetNextWindowSize({420, 520}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Debugger", &wDebugger)) { ImGui::End(); return; }
  const DbgHit& h = dbg.hit;
  if (dbgWaiting_) {
    std::string where = h.script + (h.node ? "  node " + std::to_string(h.node) : "  line " + std::to_string(h.line));
    ImGui::TextColored(h.error.empty() ? ImVec4(1, 0.82f, 0.2f, 1) : ImVec4(1, 0.45f, 0.4f, 1), "%s %s", h.error.empty() ? "Stopped:" : "Error:", where.c_str());
    if (!h.actor.empty()) { ImGui::SameLine(); ImGui::TextDisabled("(%s)", h.actor.c_str()); }
    if (!h.error.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextColored({1, 0.55f, 0.5f, 1}, "%s", h.error.c_str()); ImGui::PopTextWrapPos(); }
  } else ImGui::TextDisabled(playing ? "Running - the game stops at a breakpoint" : "Not playing - breakpoints stop the game in Play");
  auto go = [&](DbgAction a) { dbgAct_ = a; dbgWaiting_ = false; };
  ImGui::BeginDisabled(!dbgWaiting_);
  if (ImGui::Button("Continue (F5)")) go(DbgAction::Continue); ImGui::SameLine();
  ImGui::BeginDisabled(!h.error.empty());
  if (ImGui::Button("Step Over (F10)")) go(DbgAction::StepOver); ImGui::SameLine(); if (ImGui::Button("Step Into (F11)")) go(DbgAction::StepInto); ImGui::SameLine();
  if (ImGui::Button("Step Out")) go(DbgAction::StepOut); ImGui::SameLine();
  ImGui::EndDisabled();
  if (ImGui::Button("Stop")) go(DbgAction::Stop);
  ImGui::EndDisabled();
  if (ImGui::Checkbox("Pause on errors", &dbg.pauseOnErrors)) saveBreakpoints();
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("When a script fails while playing, the game stops there (the error and the call stack shown)");
  if (dbgWaiting_ && ImGui::CollapsingHeader("Call Stack", ImGuiTreeNodeFlags_DefaultOpen)) {
    for (size_t i = 0; i < h.stack.size(); i++) { ImGui::PushID((int)i);
      if (ImGui::Selectable(h.stack[i].c_str(), i == 0)) { const std::string& f = h.stack[i]; size_t a = f.rfind('('), c = f.rfind(':');   // "fn (SC_Door:12)"
        if (a != std::string::npos && c != std::string::npos && c > a) openAt(f.substr(a + 1, c - a - 1), std::atoi(f.c_str() + c + 1), 0); }
      ImGui::PopID(); } }
  if (dbgWaiting_ && ImGui::CollapsingHeader(h.node ? "Pins" : "Variables", ImGuiTreeNodeFlags_DefaultOpen)) {
    if (h.locals.empty()) ImGui::TextDisabled("-");
    else if (ImGui::BeginTable("##vars", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) {
      ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 130); ImGui::TableSetupColumn("Value");
      for (auto& v : h.locals) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(v.name.c_str()); ImGui::TableNextColumn(); ImGui::TextWrapped("%s", v.value.c_str()); }
      ImGui::EndTable(); } }
  if (ImGui::CollapsingHeader("Watch", ImGuiTreeNodeFlags_DefaultOpen)) {
    int del = -1;
    if (ImGui::BeginTable("##watch", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable)) {
      ImGui::TableSetupColumn("Expression", ImGuiTableColumnFlags_WidthFixed, 140); ImGui::TableSetupColumn("Value"); ImGui::TableSetupColumn("##x", ImGuiTableColumnFlags_WidthFixed, 22);
      for (size_t i = 0; i < dbg.watches.size(); i++) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(dbg.watches[i].c_str()); ImGui::TableNextColumn();
        std::string v = dbgWaiting_ && dbg.evalHere ? dbg.evalHere(dbg.watches[i]) : std::string("-"); bool bad = !v.empty() && v[0] == '!';
        if (bad) ImGui::TextColored({1, 0.5f, 0.45f, 1}, "%s", v.c_str() + 1); else ImGui::TextWrapped("%s", v.c_str());
        ImGui::TableNextColumn(); ImGui::PushID((int)i); if (ImGui::SmallButton("x")) del = (int)i; ImGui::PopID(); }
      ImGui::EndTable(); }
    if (del >= 0) { dbg.watches.erase(dbg.watches.begin() + del); saveBreakpoints(); }
    ImGui::SetNextItemWidth(-60); bool add = ImGui::InputTextWithHint("##wn", "an expression (self.position.y, score * 2 ...)", &watchNew, ImGuiInputTextFlags_EnterReturnsTrue); ImGui::SameLine();
    if ((ImGui::Button("Add") || add) && !watchNew.empty()) { dbg.watches.push_back(watchNew); watchNew.clear(); saveBreakpoints(); } }
  if (ImGui::CollapsingHeader("Breakpoints", ImGuiTreeNodeFlags_DefaultOpen)) {
    int n = 0; std::string rmS; int rmL = 0; bool rmNode = false;
    for (auto& [s, v] : dbg.lineBps) for (int l : v) { n++; ImGui::PushID(n); if (ImGui::SmallButton("x")) { rmS = s; rmL = l; rmNode = false; } ImGui::SameLine();
      ImGui::TextColored({0.9f, 0.25f, 0.25f, 1}, "o"); ImGui::SameLine(); if (ImGui::Selectable((s + "  line " + std::to_string(l)).c_str())) openAt(s, l, 0); ImGui::PopID(); }
    for (auto& [s, v] : dbg.nodeBps) for (int id : v) { n++; ImGui::PushID(n); if (ImGui::SmallButton("x")) { rmS = s; rmL = id; rmNode = true; } ImGui::SameLine();
      std::string nm = "node " + std::to_string(id); auto it = P.scripts.find(s); if (it != P.scripts.end() && it->second.blueprint()) { Blueprint bp = bpFromJson(it->second.graph); if (const BpNode* bn = bp.node(id)) { if (const BpNodeDef* d = bpDef(bn->type)) nm = d->en; } else for (auto& f : bp.funcs) for (auto& fn : f.nodes) if (fn.id == id) if (const BpNodeDef* d = bpDef(fn.type)) nm = d->en; }
      ImGui::TextColored({0.9f, 0.25f, 0.25f, 1}, "o"); ImGui::SameLine(); if (ImGui::Selectable((s + "  " + nm).c_str())) openAt(s, 0, id); ImGui::PopID(); }
    if (!n) ImGui::TextDisabled("None: click left of a script's line numbers, or select a Blueprint node and press F9");
    else if (ImGui::SmallButton("Remove All")) { dbg.lineBps.clear(); dbg.nodeBps.clear(); saveBreakpoints(); }
    if (!rmS.empty()) { (rmNode ? dbg.nodeBps : dbg.lineBps)[rmS].erase(rmL); saveBreakpoints(); } }
  ImGui::End();
}

/* ------------------------------------------------------------------ the profiler */
std::string Editor::saveProfile() {
  if (P.path.empty()) return ""; fs::path d = fs::u8path(P.path).parent_path() / "Saved" / "Profiling"; std::error_code ec; fs::create_directories(d, ec);
  std::time_t t = std::time(nullptr); char nm[64]; std::strftime(nm, sizeof nm, "Profile-%Y%m%d-%H%M%S.json", std::localtime(&t));
  fs::path f = d / nm; std::ofstream o(f); if (!o) return ""; o << prof::toJson(); return f.u8string();
}
static ImU32 scopeColor(const std::string& n) { size_t h = std::hash<std::string>()(n.substr(0, n.find(':'))) ^ (std::hash<std::string>()(n) * 7); float hue = (h % 360) / 360.f;
  ImVec4 c; ImGui::ColorConvertHSVtoRGB(hue, 0.45f, 0.78f, c.x, c.y, c.z); c.w = 1; return ImGui::GetColorU32(c); }
void Editor::drawProfiler() {
  ImGui::SetNextWindowSize({900, 600}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Profiler", &wProfiler)) { ImGui::End(); return; }
  const std::deque<prof::Frame>& F = profLoaded ? profFile : prof::history();
  // ---- the bar
  if (profLoaded) { if (ImGui::Button("Back to Live")) { profLoaded = false; profSel = -1; } ImGui::SameLine(); ImGui::TextDisabled("%s", profFileName.c_str()); }
  else { bool rec = !prof::paused(); if (ImGui::Button(rec ? "Pause" : "Record")) { prof::setPaused(rec); if (!rec) profSel = -1; } ImGui::SameLine();
    if (ImGui::Button("Clear")) { prof::clear(); profSel = -1; } ImGui::SameLine();
    if (ImGui::Button("Save Capture")) { std::string f = saveProfile(); if (!f.empty()) { notify("Saved " + fs::u8path(f).filename().u8string()); logMsg("Profile saved: " + f, LogKind::Ok); } } }
  ImGui::SameLine();
  if (ImGui::Button("Open Capture...")) ImGui::OpenPopup("profOpen");
  if (ImGui::BeginPopup("profOpen")) { std::vector<fs::path> files; std::error_code ec; fs::path d = fs::u8path(P.path).parent_path() / "Saved" / "Profiling";
    if (fs::exists(d, ec)) for (auto& e : fs::directory_iterator(d, ec)) if (e.path().extension() == ".json") files.push_back(e.path());
    std::sort(files.rbegin(), files.rend()); if (files.empty()) ImGui::TextDisabled("No captures yet (Save Capture)");
    auto open = [&](const fs::path& f) { std::ifstream in(f); std::string t((std::istreambuf_iterator<char>(in)), {}); std::string err;
      if (prof::fromJson(t, profFile, &err)) { profLoaded = true; profSel = -1; profFileName = f.filename().u8string(); } else notify("Couldn't open it: " + err); };
    for (auto& f : files) if (ImGui::Selectable(f.filename().u8string().c_str())) open(f);
    if (hasFileDialogs()) { ImGui::Separator(); if (ImGui::Selectable("Other file...")) { std::string f = openFileDialog("Open a profile", "Profiles", "*.json"); if (!f.empty()) open(fs::u8path(f)); } }
    ImGui::EndPopup(); }
  if (F.empty()) { ImGui::TextDisabled("No frames yet."); ImGui::End(); return; }
  int count = (int)F.size(); if (profSel >= count) profSel = -1; int sel = profSel >= 0 ? profSel : count - 1;
  { double a = 0, g = 0; int gn = 0, n = 0; for (int i = std::max(0, count - 120); i < count; i++) { a += F[i].cpu; n++; if (F[i].gpu >= 0) { g += F[i].gpu; gn++; } }
    ImGui::SameLine(); ImGui::TextDisabled("  %d frames - CPU %.2f ms (%.0f FPS)%s", count, a / std::max(n, 1), a > 0 ? 1000.0 * n / a : 0.0, gn ? (" - GPU " + std::to_string(g / gn).substr(0, 5) + " ms").c_str() : ""); }
  // ---- the frames: a bar each (CPU), the GPU as a line; click one to look at it
  { ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetCursorScreenPos(); float W = ImGui::GetContentRegionAvail().x, Hh = 110;
    ImGui::InvisibleButton("##frames", {W, Hh}); bool hov = ImGui::IsItemHovered();
    dl->AddRectFilled(o, {o.x + W, o.y + Hh}, IM_COL32(24, 24, 26, 255));
    int shown = std::min(count, (int)std::max(1.f, W / 3)); float bw = W / shown; int first = count - shown; double top = 33.4;
    for (int i = first; i < count; i++) top = std::max(top, std::max(F[i].cpu, F[i].gpu)); top *= 1.1;
    auto Y = [&](double ms) { return o.y + Hh - (float)(ms / top) * Hh; };
    for (double ln : {16.7, 33.3}) { dl->AddLine({o.x, Y(ln)}, {o.x + W, Y(ln)}, IM_COL32(255, 255, 255, 40)); char t[16]; std::snprintf(t, sizeof t, "%.1f ms", ln); dl->AddText({o.x + 4, Y(ln) - 15}, IM_COL32(255, 255, 255, 90), t); }
    ImVec2 prev(-1, -1);
    for (int i = first; i < count; i++) { float x = o.x + (i - first) * bw; double ms = F[i].cpu; ImU32 c = ms < 16.7 ? IM_COL32(90, 190, 110, 255) : ms < 33.4 ? IM_COL32(220, 190, 70, 255) : IM_COL32(220, 90, 80, 255);
      if (i == sel) dl->AddRectFilled({x, o.y}, {x + std::max(bw, 2.f), o.y + Hh}, IM_COL32(255, 255, 255, 40));
      dl->AddRectFilled({x, Y(ms)}, {x + std::max(bw - 1, 1.f), o.y + Hh}, c);
      if (F[i].gpu >= 0) { ImVec2 p(x + bw / 2, Y(F[i].gpu)); if (prev.x >= 0) dl->AddLine(prev, p, IM_COL32(90, 160, 255, 255), 1.5f); prev = p; } }
    dl->AddText({o.x + W - 160, o.y + 4}, IM_COL32(90, 190, 110, 255), "CPU"); dl->AddText({o.x + W - 120, o.y + 4}, IM_COL32(90, 160, 255, 255), "GPU");
    if (hov) { int i = first + (int)((ImGui::GetIO().MousePos.x - o.x) / bw); if (i >= first && i < count) {
        ImGui::SetTooltip("Frame %llu\nCPU %.2f ms\nGPU %s", (unsigned long long)F[i].index, F[i].cpu, F[i].gpu >= 0 ? (std::to_string(F[i].gpu).substr(0, 5) + " ms").c_str() : "-");
        if (ImGui::IsMouseClicked(0)) { profSel = i; if (!profLoaded) prof::setPaused(true); } } } }
  const prof::Frame& fr = F[sel];
  ImGui::Text("Frame %llu: CPU %.2f ms", (unsigned long long)fr.index, fr.cpu); if (fr.gpu >= 0) { ImGui::SameLine(); ImGui::Text(" GPU %.2f ms", fr.gpu); }
  if (ImGui::BeginTabBar("##proftabs")) {
    // ---- one frame's timeline: the scopes as bars, nested under each other
    if (ImGui::BeginTabItem("Timeline")) {
      ImDrawList* dl = ImGui::GetWindowDrawList(); int depth = 0; for (auto& s : fr.scopes) depth = std::max(depth, s.depth + 1);
      ImVec2 o = ImGui::GetCursorScreenPos(); float W = ImGui::GetContentRegionAvail().x, rh = ImGui::GetFontSize() + 8, Hh = std::max(1, depth) * rh + 26;
      ImGui::InvisibleButton("##tl", {W, Hh}); bool hov = ImGui::IsItemHovered(); ImVec2 m = ImGui::GetIO().MousePos;
      double span = std::max(fr.cpu, 0.001); auto X = [&](double ms) { return o.x + (float)(ms / span) * W; };
      double step = 0.01; for (double c : {0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0}) { step = c; if (span / c * 70 <= W) break; }   // a mark every 70 px or more
      for (double t = 0; t <= span; t += step) { dl->AddLine({X(t), o.y}, {X(t), o.y + Hh}, IM_COL32(255, 255, 255, 25)); char b[16]; std::snprintf(b, sizeof b, "%g ms", t); dl->AddText({X(t) + 2, o.y + Hh - 16}, IM_COL32(255, 255, 255, 80), b); }
      const prof::Scope* tip = nullptr;
      for (auto& s : fr.scopes) { ImVec2 a(X(s.start), o.y + s.depth * rh), b(std::max(X(s.start + s.dur), X(s.start) + 1.f), o.y + s.depth * rh + rh - 2);
        dl->AddRectFilled(a, b, scopeColor(s.name), 2); if (b.x - a.x > 30) { dl->PushClipRect(a, b, true); char t[160]; std::snprintf(t, sizeof t, "%s %.2f", s.name.c_str(), s.dur); dl->AddText({a.x + 4, a.y + 3}, IM_COL32(20, 20, 20, 255), t); dl->PopClipRect(); }
        if (hov && m.x >= a.x && m.x <= b.x && m.y >= a.y && m.y <= b.y) tip = &s; }
      if (tip) ImGui::SetTooltip("%s\n%.3f ms (from %.3f ms)", tip->name.c_str(), tip->dur, tip->start);
      if (fr.scopes.empty()) ImGui::TextDisabled("Nothing timed in this frame");
      ImGui::EndTabItem(); }
    // ---- the CPU's parts over the last frames
    if (ImGui::BeginTabItem("CPU")) {
      int last = profLoaded ? count : std::min(count, 120); auto st = prof::scopeStats(F, last);
      if (ImGui::BeginTable("##cpu", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable, {0, 0})) {
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableSetupColumn("Part", ImGuiTableColumnFlags_NoSort); ImGui::TableSetupColumn("Average ms", ImGuiTableColumnFlags_PreferSortDescending);
        ImGui::TableSetupColumn("Self ms", ImGuiTableColumnFlags_PreferSortDescending); ImGui::TableSetupColumn("Max ms", ImGuiTableColumnFlags_PreferSortDescending); ImGui::TableSetupColumn("Calls a frame", ImGuiTableColumnFlags_PreferSortDescending);
        ImGui::TableHeadersRow();
        bool flat = false; if (ImGuiTableSortSpecs* ss = ImGui::TableGetSortSpecs()) if (ss->SpecsCount > 0) { const auto& sp = ss->Specs[0]; flat = true;
          std::stable_sort(st.begin(), st.end(), [&](auto& a, auto& b) { double x = sp.ColumnIndex == 1 ? a.second.avg : sp.ColumnIndex == 2 ? a.second.self : sp.ColumnIndex == 3 ? a.second.max : a.second.calls;
            double y = sp.ColumnIndex == 1 ? b.second.avg : sp.ColumnIndex == 2 ? b.second.self : sp.ColumnIndex == 3 ? b.second.max : b.second.calls; return sp.SortDirection == ImGuiSortDirection_Ascending ? x < y : x > y; }); }
        for (auto& [nm, s] : st) { ImGui::TableNextRow(); ImGui::TableNextColumn(); if (!flat) ImGui::Indent(s.depth * 12.f); ImGui::TextUnformatted(nm.c_str()); if (!flat) ImGui::Unindent(s.depth * 12.f);
          ImGui::TableNextColumn(); ImGui::Text("%.3f", s.avg); ImGui::TableNextColumn(); ImGui::Text("%.3f", s.self); ImGui::TableNextColumn(); ImGui::Text("%.3f", s.max); ImGui::TableNextColumn(); ImGui::Text("%.1f", s.calls); }
        ImGui::EndTable(); }
      ImGui::EndTabItem(); }
    // ---- the GPU's render passes
    if (ImGui::BeginTabItem("GPU")) {
      std::map<std::string, std::pair<double, double>> pass; std::vector<std::string> order; int n = 0;
      for (int i = std::max(0, count - 120); i < count; i++) { if (F[i].gpu < 0) continue; n++; for (auto& p : F[i].gpuPasses) { if (!pass.count(p.first)) order.push_back(p.first); auto& e = pass[p.first]; e.first += p.second; e.second = std::max(e.second, p.second); } }
      if (!n) ImGui::TextDisabled("No GPU times yet (they come a few frames late; this GPU may not have timer queries)");
      else if (ImGui::BeginTable("##gpu", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
        ImGui::TableSetupColumn("Render pass"); ImGui::TableSetupColumn("Average ms"); ImGui::TableSetupColumn("Max ms"); ImGui::TableSetupColumn("This frame ms"); ImGui::TableHeadersRow();
        for (auto& p : order) { double now = -1; for (auto& q : fr.gpuPasses) if (q.first == p) now = q.second;
          ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(p.c_str()); ImGui::TableNextColumn(); ImGui::Text("%.3f", pass[p].first / n); ImGui::TableNextColumn(); ImGui::Text("%.3f", pass[p].second);
          ImGui::TableNextColumn(); if (now >= 0) ImGui::Text("%.3f", now); else ImGui::TextDisabled("-"); }
        ImGui::EndTable(); }
      ImGui::EndTabItem(); }
    // ---- the scripts: each one's events (and on which actor)
    if (ImGui::BeginTabItem("Scripts")) {
      std::map<std::string, std::pair<double, double>> sc; int n = 0;
      for (int i = std::max(0, count - 120); i < count; i++) { n++; for (auto& [k, v] : F[i].scripts) { auto& e = sc[k]; e.first += v; e.second = std::max(e.second, v); } }
      std::vector<std::pair<std::string, std::pair<double, double>>> v(sc.begin(), sc.end()); std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.first > b.second.first; });
      if (v.empty()) ImGui::TextDisabled("No scripts ran (press Play)");
      else if (ImGui::BeginTable("##sc", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY)) {
        ImGui::TableSetupScrollFreeze(0, 1); ImGui::TableSetupColumn("Script . event (actor)"); ImGui::TableSetupColumn("Average ms"); ImGui::TableSetupColumn("Max ms"); ImGui::TableHeadersRow();
        for (auto& [k, e] : v) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::TextUnformatted(k.c_str()); ImGui::TableNextColumn(); ImGui::Text("%.3f", e.first / std::max(n, 1)); ImGui::TableNextColumn(); ImGui::Text("%.3f", e.second); }
        ImGui::EndTable(); }
      ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem("Counters")) {
      if (fr.counters.empty()) ImGui::TextDisabled("-");
      for (auto& [k, v] : fr.counters) ImGui::Text("%-18s %.0f", k.c_str(), v);
      ImGui::EndTabItem(); }
    ImGui::EndTabBar(); }
  ImGui::End();
}
}
