// The Material Editor, like Unreal Engine's: a material is either simple (colours, numbers, pictures) or a node graph.
//   Graph: right-click (or drag a wire into empty space) adds a node, searching in English or Arabic. Drag from a pin to
//   a pin: a wire. Alt+click / right-click a pin: break its wires. Drag nodes; drag on empty space to select.
//   Right-drag or middle-drag: pan. Wheel: zoom. Delete, Ctrl+C / Ctrl+V / Ctrl+D / Ctrl+A, F: frame everything, Ctrl+Z.
//   Hold a key and click (like Unreal): 1 2 3 4 constants, S scalar / V vector parameter, T texture, U texcoord,
//   A add, M multiply, D divide, L lerp, O one minus, E power, P panner.
//   Left: the preview (sphere, cube, plane: drag to turn it), how it is drawn (blend mode, lit), the selected node
//   explained in both languages with all its values, the parameters, and what the compiler says.
//   Drop a picture from the Content Browser on the graph: a Texture Sample of it.
#include "editor.h"
#include "matgraph.h"
#include "arabic.h"
#include "log.h"
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

namespace pge {
using json = nlohmann::json;

static std::string ar(const std::string& s) { return hasRtl(s) ? visualText(s) : s; }
static std::string L3(int lang, const std::string& en, const std::string& a) { return lang == 1 ? ar(a) : lang == 2 ? en + "  " + ar(a) : en; }
static void rowL(const char* l) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(l); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); }
static bool props(const char* id, float w = 120) { if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) return false;
  ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, w); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch); return true; }
// Arabic text wrapped to the width (lines split in reading order, each drawn right to left)
static void arText(const std::string& logical, ImU32 col = 0) {
  if (!hasRtl(logical)) { ImGui::PushTextWrapPos(0); if (col) ImGui::PushStyleColor(ImGuiCol_Text, col); ImGui::TextUnformatted(logical.c_str()); if (col) ImGui::PopStyleColor(); ImGui::PopTextWrapPos(); return; }
  float width = std::max(40.f, ImGui::GetContentRegionAvail().x); std::vector<std::string> words; { std::string w; for (char c : logical) { if (c == ' ') { if (!w.empty()) words.push_back(w); w.clear(); } else w += c; } if (!w.empty()) words.push_back(w); }
  std::vector<std::string> lines; std::string line; for (auto& w : words) { std::string t = line.empty() ? w : line + " " + w; if (!line.empty() && ImGui::CalcTextSize(visualText(t).c_str()).x > width) { lines.push_back(line); line = w; } else line = t; }
  if (!line.empty()) lines.push_back(line); float x0 = ImGui::GetCursorPosX(); if (col) ImGui::PushStyleColor(ImGuiCol_Text, col);
  for (auto& l : lines) { std::string v = visualText(l); ImGui::SetCursorPosX(x0 + std::max(0.f, width - ImGui::CalcTextSize(v.c_str()).x)); ImGui::TextUnformatted(v.c_str()); }
  if (col) ImGui::PopStyleColor(); }

static ImU32 pinCol(int n, float a = 1) { ImVec4 c = n == 1 ? ImVec4(0.62f, 0.9f, 0.5f, a) : n == 2 ? ImVec4(0.45f, 0.82f, 1.f, a) : n == 3 ? ImVec4(1.f, 0.83f, 0.3f, a) : n == 4 ? ImVec4(1.f, 0.5f, 0.82f, a) : ImVec4(0.78f, 0.78f, 0.78f, a); return ImGui::GetColorU32(c); }
static ImU32 catCol(const std::string& c) {
  if (c == "Output") return IM_COL32(120, 70, 30, 255); if (c == "Constants") return IM_COL32(70, 105, 45, 255); if (c == "Parameters") return IM_COL32(40, 110, 95, 255);
  if (c == "Inputs") return IM_COL32(120, 40, 40, 255); if (c == "Texture") return IM_COL32(40, 70, 140, 255); if (c == "Utility") return IM_COL32(100, 55, 130, 255);
  if (c == "Color") return IM_COL32(130, 95, 30, 255); return IM_COL32(60, 60, 66, 255); }
static const char* builtinName(const json& d) { if (!d.is_string()) return nullptr; std::string s = d.get<std::string>(); return s == "uv" ? "UV" : s == "pos" ? "Pos" : s == "normal" ? "Normal" : s == "time" ? "Time" : nullptr; }
static bool linkedIn(const MatGraph& G, int n, const std::string& p) { for (auto& l : G.links) if (l.to == n && l.toPin == p) return true; return false; }
static bool linkedOut(const MatGraph& G, int n, const std::string& p) { for (auto& l : G.links) if (l.from == n && l.fromPin == p) return true; return false; }
// does `node` use `other` (wires from `other` lead into it)? (a new wire from node into other would make a loop)
static bool uses(const MatGraph& G, int node, int other) { std::vector<int> st{node}; std::set<int> seen;
  while (!st.empty()) { int x = st.back(); st.pop_back(); if (x == other) return true; if (!seen.insert(x).second) continue; for (auto& l : G.links) if (l.to == x) st.push_back(l.from); } return false; }
static bool mgConnect(MatGraph& G, int a, const std::string& pa, int b, const std::string& pb) {
  if (a == b || uses(G, a, b)) return false;
  G.links.erase(std::remove_if(G.links.begin(), G.links.end(), [&](const MgLink& l) { return l.to == b && l.toPin == pb; }), G.links.end());
  G.links.push_back({a, pa, b, pb}); return true; }
static void breakPin(MatGraph& G, int n, const std::string& p, bool out) {
  G.links.erase(std::remove_if(G.links.begin(), G.links.end(), [&](const MgLink& l) { return out ? (l.from == n && l.fromPin == p) : (l.to == n && l.toPin == p); }), G.links.end()); }
static void deleteNodes(MatGraph& G, const std::set<int>& ids) {
  std::set<int> del; for (int id : ids) { const MgNode* n = G.node(id); if (n && n->type != "MaterialOutput") del.insert(id); }
  G.nodes.erase(std::remove_if(G.nodes.begin(), G.nodes.end(), [&](const MgNode& n) { return del.count(n.id) > 0; }), G.nodes.end());
  G.links.erase(std::remove_if(G.links.begin(), G.links.end(), [&](const MgLink& l) { return del.count(l.from) || del.count(l.to); }), G.links.end()); }
static json copyNodes(const MatGraph& G, const std::set<int>& ids) {
  json j; j["nodes"] = json::array(); j["links"] = json::array();
  for (auto& n : G.nodes) if (ids.count(n.id) && n.type != "MaterialOutput") j["nodes"].push_back({{"id", n.id}, {"type", n.type}, {"x", n.x}, {"y", n.y}, {"values", n.values}});
  for (auto& l : G.links) if (ids.count(l.from) && ids.count(l.to)) j["links"].push_back({l.from, l.fromPin, l.to, l.toPin});
  return j; }
static std::set<int> pasteNodes(MatGraph& G, const json& j, ImVec2 at) {
  std::set<int> out; if (!j.is_object() || !j.contains("nodes") || j["nodes"].empty()) return out;
  float mx = 1e9f, my = 1e9f; for (auto& n : j["nodes"]) { mx = std::min(mx, n.value("x", 0.f)); my = std::min(my, n.value("y", 0.f)); }
  std::map<int, int> ids; for (auto& n : j["nodes"]) { MgNode x; x.id = G.nextId++; x.type = n.value("type", std::string()); x.x = n.value("x", 0.f) - mx + at.x; x.y = n.value("y", 0.f) - my + at.y; x.values = n.value("values", json::object());
    if (!mgDef(x.type)) continue; ids[n.value("id", 0)] = x.id; G.nodes.push_back(x); out.insert(x.id); }
  for (auto& l : j["links"]) { int a = l[0].get<int>(), b = l[2].get<int>(); if (ids.count(a) && ids.count(b)) G.links.push_back({ids[a], l[1].get<std::string>(), ids[b], l[3].get<std::string>()}); }
  return out; }

// a simple material as the same graph (its pictures as Texture Samples, its numbers as constants), drawn the same way
static void toGraph(Material& m) {
  MatGraph G; auto add = [&](const char* t, float x, float y, json v = json::object()) { MgNode n; n.id = G.nextId++; n.type = t; n.x = x; n.y = y; n.values = v; G.nodes.push_back(n); return n.id; };
  int out = add("MaterialOutput", 820, 40); float y = 0;
  int uv = m.hasMaps() && !m.worldAligned ? add("TexCoord", -20, 300, {{"UTiling", m.tiling.x}, {"VTiling", m.tiling.y}}) : 0;
  auto sample = [&](const std::string& file, const char* type) { int s = m.worldAligned ? add("WorldAlignedTexture", 240, y, {{"Texture", file}, {"SamplerType", type}, {"TextureSize", 1.f / std::max(m.tiling.x, 1e-3f)}})
                                                                         : add("TextureSample", 240, y, {{"Texture", file}, {"SamplerType", type}}); if (uv) G.links.push_back({uv, "Result", s, "UVs"}); y += 340; return s; };
  int col = add("Constant3Vector", 240, y, {{"Value", {m.color.x, m.color.y, m.color.z}}}); y += 180;
  if (!m.baseMap.empty()) { int s = sample(m.baseMap, "Color"), mul = add("Multiply", 520, 40); G.links.push_back({s, "RGB", mul, "A"}); G.links.push_back({col, "RGB", mul, "B"}); G.links.push_back({mul, "Result", out, "BaseColor"});
    if (m.masked) G.links.push_back({s, "A", out, "OpacityMask"}); }
  else G.links.push_back({col, "RGB", out, "BaseColor"});
  int ro = add("Constant", 240, y, {{"Value", m.roughness}}); y += 110; int me = add("Constant", 240, y, {{"Value", m.metalness}}); y += 110;
  if (!m.roughnessMap.empty()) { int s = sample(m.roughnessMap, "Linear"), mul = add("Multiply", 520, y - 200); G.links.push_back({s, "G", mul, "A"}); G.links.push_back({ro, "Result", mul, "B"}); G.links.push_back({mul, "Result", out, "Roughness"}); }
  else G.links.push_back({ro, "Result", out, "Roughness"});
  if (!m.metalMap.empty()) { int s = sample(m.metalMap, "Linear"), mul = add("Multiply", 520, y - 200); G.links.push_back({s, "B", mul, "A"}); G.links.push_back({me, "Result", mul, "B"}); G.links.push_back({mul, "Result", out, "Metallic"}); }
  else G.links.push_back({me, "Result", out, "Metallic"});
  if (!m.normalMap.empty()) { int s = sample(m.normalMap, "Normal"); int src = s; std::string pin = "RGB";
    if (m.directXNormal) { int bk = add("BreakOutFloat4", 480, y - 200), ng = add("Multiply", 620, y - 180, {{"B", -1.0}}), mk = add("MakeFloat3", 620, y - 100); G.links.push_back({s, "RGBA", bk, "Input"}); G.links.push_back({bk, "R", mk, "R"});
      G.links.push_back({bk, "G", ng, "A"}); G.links.push_back({ng, "Result", mk, "G"}); G.links.push_back({bk, "B", mk, "B"}); src = mk; pin = "Result"; }
    if (std::abs(m.normalStrength - 1) > 1e-3f) { int fl = add("FlattenNormal", 640, y - 120, {{"Flatness", std::clamp(1 - m.normalStrength, 0.f, 1.f)}}); G.links.push_back({src, pin, fl, "Normal"}); src = fl; pin = "Result"; }
    G.links.push_back({src, pin, out, "Normal"}); }
  if (!m.aoMap.empty()) { int s = sample(m.aoMap, "Linear"), lp = add("Lerp", 520, y - 200, {{"A", 1.0}, {"Alpha", m.aoStrength}}); G.links.push_back({s, "R", lp, "B"}); G.links.push_back({lp, "Result", out, "AmbientOcclusion"}); }
  glm::vec3 e = m.emissive * m.emissiveIntensity;
  if (!m.emissiveMap.empty() || glm::length(e) > 1e-4f) { int ec = add("Constant3Vector", 240, y, {{"Value", {m.emissive.x, m.emissive.y, m.emissive.z}}}); y += 180; int ei = add("Multiply", 520, y - 100, {{"B", m.emissiveIntensity}});
    G.links.push_back({ec, "RGB", ei, "A"}); int src = ei;
    if (!m.emissiveMap.empty()) { int s = sample(m.emissiveMap, "Color"), mul = add("Multiply", 640, y - 100); G.links.push_back({s, "RGB", mul, "A"}); G.links.push_back({ei, "Result", mul, "B"}); src = mul; }
    G.links.push_back({src, "Result", out, "EmissiveColor"}); }
  if (m.opacity < 0.999f) { int op = add("Constant", 520, y, {{"Value", m.opacity}}); G.links.push_back({op, "Result", out, "Opacity"}); }
  m.graph = G.toJson(); m.blend = m.masked && !m.baseMap.empty() ? "Masked" : m.opacity < 0.999f ? "Translucent" : "Opaque"; m.unlit = false; }

void Editor::materialToGraph(Material& m) { toGraph(m); mated.frameNext = true; touch(); }

/* ------------------------------------------------------------------ the window */
void Editor::drawMaterial() {
  if (!ImGui::Begin("Material Editor", &wMaterial)) { ImGui::End(); return; }
  auto it = P.materials.find(materialOpen);
  if (it == P.materials.end()) { ImGui::TextDisabled("Open a material from the Content Browser or the Details panel."); ImGui::End(); return; }
  Material& m = it->second; MatEdState& S = mated; if (S.id != materialOpen) { S = MatEdState(); S.id = materialOpen; }
  int& lang = prefs.bpLang;
  // ---- the bar: name, simple / graph, language
  ImGui::AlignTextToFramePadding(); ImGui::Text("%s", materialOpen.c_str()); ImGui::SameLine();
  ImGui::TextDisabled("- used by %d actor(s) in this level", (int)std::count_if(L().actors.begin(), L().actors.end(), [&](const Actor& a) { return a.type == "StaticMesh" && a.material == materialOpen; }));
  if (m.usesGraph()) { ImGui::SameLine(); const char* langs[] = {"English", "", "English + Arabic"}; std::string arl = visualText("العربية"); langs[1] = arl.c_str();
    ImGui::SetNextItemWidth(150); ImGui::Combo("##mglang", &lang, langs, 3); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", visualText("لغة أسماء العقد: الإنجليزي أساسي، والعربي يشرح لك كل عقدة").c_str());
    ImGui::SameLine(); if (ImGui::Button(L3(lang, "Simple material", "مادة بسيطة").c_str())) ImGui::OpenPopup("mgToSimple");
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Back to a simple material (colours, numbers, pictures): the graph is removed (Ctrl+Z brings it back)");
    if (ImGui::BeginPopup("mgToSimple")) { ImGui::TextUnformatted("Remove the node graph? (Ctrl+Z brings it back)"); if (ImGui::Button("Remove the graph")) { m.graph = json(); m.mgc.reset(); touch(); ImGui::CloseCurrentPopup(); }
      ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); } }
  ImGui::Separator();
  if (!m.usesGraph()) { drawMaterialSimple(m); ImGui::End(); return; }
  MatGraph G = MatGraph::fromJson(m.graph); bool ch = false, commit = false;
  if (!G.output()) { MgNode o; o.id = G.nextId++; o.type = "MaterialOutput"; o.x = 600; o.y = 40; G.nodes.push_back(o); ch = commit = true; }
  auto C = m.compiled();
  float sideW = std::clamp(ImGui::GetContentRegionAvail().x * 0.27f, 260.f, 420.f);
  ImGui::BeginChild("##mgside", {sideW, 0}, ImGuiChildFlags_ResizeX);
  drawMatSide(m, G, C, ch, commit, lang);
  ImGui::EndChild(); ImGui::SameLine();
  ImGui::BeginChild("##mgcanvas", {0, 0}, ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  drawMatCanvas(m, G, C, ch, commit, lang);
  ImGui::EndChild();
  if (S.fieldEdited && !ImGui::IsAnyItemActive()) { commit = true; S.fieldEdited = false; }   // a typed / dragged value: one undo step when it is let go
  if (ch || commit) { m.graph = G.toJson(); } if (commit) touch();
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)) {   // its keys (Delete, Ctrl+C ...) are the graph's, not the level's; undo / redo / save still work
    codeFocusedNext_ = true; ImGuiIO& io = ImGui::GetIO(); auto K = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
    if (!io.WantTextInput && io.KeyCtrl) { if (K(ImGuiKey_Z) && !io.KeyShift) run("undo"); else if (K(ImGuiKey_Y) || (io.KeyShift && K(ImGuiKey_Z))) run("redo"); } }
  ImGui::End();
}

/* ------------------------------------------------------------------ the side: preview, how it is drawn, the selected node */
void Editor::drawMatSide(Material& m, MatGraph& G, const std::shared_ptr<MgCompiled>& C, bool& ch, bool& commit, int lang) {
  MatEdState& S = mated;
  auto H = [&](const char* en, const char* a) { ImGui::SeparatorText(L3(lang, en, a).c_str()); };
  // the preview: lit like the level, turning, animated (time)
  { static RenderTarget prt; float ps = std::min(ImGui::GetContentRegionAvail().x, 340.f); int px = std::max(16, (int)(ps * ImGui::GetIO().DisplayFramebufferScale.x));
    R.resizeTarget(prt, px, px); Frame F; F.world = L().world; F.world.sky = glm::vec3(0.1f); F.time = animClock; F.fog = false;
    const char* shapes[] = {"Sphere", "Cube", "Plane"}; DrawItem d; d.mesh = &primitive(shapes[S.shape]);
    glm::mat4 rot = glm::rotate(glm::mat4(1), S.yaw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), S.pitch, glm::vec3(1, 0, 0));
    d.model = rot * glm::scale(glm::mat4(1), glm::vec3(S.shape == 2 ? 2.2f : S.shape == 1 ? 1.15f : 1.6f)); if (S.shape == 2) d.model = rot * glm::rotate(glm::mat4(1), 0.9f, glm::vec3(1, 0, 0)) * glm::scale(glm::mat4(1), glm::vec3(2.2f, 1, 2.2f));
    applyMaterial(d, m); F.draws.push_back(d);
    { DrawItem fl; fl.mesh = &primitive("Plane"); fl.model = glm::translate(glm::mat4(1), glm::vec3(0, -1.25f, 0)) * glm::scale(glm::mat4(1), glm::vec3(8, 1, 8)); fl.color = glm::vec3(0.18f); fl.rough = 0.8f; F.draws.push_back(fl); }
    { LightItem l; l.type = 0; l.dir = glm::normalize(glm::vec3(-0.5f, -0.7f, -0.6f)); l.color = glm::vec3(1); l.intensity = 2.5f; l.shadows = true; F.lights.push_back(l); }
    Camera cam; cam.pos = {0, 0.35f, 3.4f}; cam.view = glm::lookAt(cam.pos, glm::vec3(0), glm::vec3(0, 1, 0)); cam.proj = glm::perspective(glm::radians(40.f), 1.f, 0.1f, 50.f);
    R.render(F, cam, px, px, &prt); S.previewTex = prt.color;
    ImGui::Image((ImTextureID)(intptr_t)prt.color, {ps, ps}, {0, 1}, {1, 0});
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0)) { S.yaw += ImGui::GetIO().MouseDelta.x * 0.01f; S.pitch = std::clamp(S.pitch + ImGui::GetIO().MouseDelta.y * 0.01f, -1.4f, 1.4f); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Drag to turn it");
    for (int k = 0; k < 3; k++) { if (k) ImGui::SameLine(); if (ImGui::RadioButton(shapes[k], S.shape == k)) S.shape = k; } }
  // how it is drawn
  H("Material", "المادة");
  if (props("mgset", 130)) {
    static const char* B[] = {"Opaque", "Masked", "Translucent", "Additive"}; static const char* BA[] = {"معتم", "مقصوص (قناع)", "شفاف", "مضيء (إضافة)"};
    rowL(L3(lang, "Blend Mode", "طريقة الرسم").c_str()); if (ImGui::BeginCombo("##bm", L3(lang, m.blend, BA[std::max(0, (int)(std::find(B, B + 4, m.blend) - B) % 4)]).c_str())) {
      for (int k = 0; k < 4; k++) if (ImGui::Selectable(L3(lang, B[k], BA[k]).c_str(), m.blend == B[k])) { m.blend = B[k]; commit = true; } ImGui::EndCombo(); }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Opaque: solid. Masked: cut out where Opacity Mask is below the clip (leaves, fences, dissolve).\nTranslucent: see-through by Opacity (glass, water). Additive: adds its light (fire, holograms, glows).");
    rowL(L3(lang, "Shading Model", "الإضاءة").c_str()); { int u = m.unlit ? 1 : 0; const char* sh[] = {"Default Lit", "Unlit"}; std::string a0 = L3(lang, sh[0], "تتأثر بالإضاءة"), a1 = L3(lang, sh[1], "بدون إضاءة"); const char* shl[] = {a0.c_str(), a1.c_str()};
      if (ImGui::Combo("##sm", &u, shl, 2)) { m.unlit = u == 1; commit = true; } }
    if (m.blend == "Masked") { rowL(L3(lang, "Opacity Mask Clip", "حد القص").c_str()); if (ImGui::SliderFloat("##clip", &m.cutoff, 0.01f, 0.99f)) commit = true; }
    if (m.blend == "Translucent") { rowL(L3(lang, "Opacity", "العتامة").c_str()); if (ImGui::SliderFloat("##op", &m.opacity, 0, 1)) commit = true; if (ImGui::IsItemHovered()) ImGui::SetTooltip("When the Opacity pin has no wire"); }
    ImGui::EndTable(); }
  if (ImGui::TreeNode(L3(lang, "Values of pins with no wire", "قيم المداخل اللي ما لها سلك").c_str())) {
    if (props("mgdef", 130)) { rowL("Base Color"); commit |= ImGui::ColorEdit3("##bc", &m.color.x); rowL("Metallic"); commit |= ImGui::SliderFloat("##me", &m.metalness, 0, 1);
      rowL("Roughness"); commit |= ImGui::SliderFloat("##ro", &m.roughness, 0, 1); rowL("Emissive"); commit |= ImGui::ColorEdit3("##em", &m.emissive.x); rowL("Emissive Strength"); commit |= ImGui::DragFloat("##ei", &m.emissiveIntensity, 0.05f, 0, 100); ImGui::EndTable(); }
    ImGui::TreePop(); }
  // ready made graphs
  if (ImGui::Button(L3(lang, "Start from a ready made one...", "ابدأ من مادة جاهزة...").c_str(), {-1, 0})) ImGui::OpenPopup("mgTemplates");
  if (ImGui::BeginPopup("mgTemplates")) {
    for (auto& t : mgTemplates()) { if (ImGui::Selectable(L3(lang, t.en, t.ar).c_str())) { G = t.graph; m.blend = t.blend; m.unlit = t.unlit; m.cutoff = t.cutoff; m.opacity = t.opacity; S.sel.clear(); S.frameNext = true; ch = commit = true; }
      if (ImGui::IsItemHovered()) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26); ImGui::TextUnformatted(t.descEn.c_str()); ImGui::PopTextWrapPos(); arText(t.descAr, IM_COL32(200, 215, 255, 255)); ImGui::EndTooltip(); } }
    ImGui::Separator(); ImGui::TextDisabled("Replaces this graph (Ctrl+Z brings it back)"); ImGui::EndPopup(); }
  // the selected node: explained, all its values
  MgNode* sn = S.sel.size() == 1 ? G.node(*S.sel.begin()) : nullptr; const MgNodeDef* sd = sn ? mgDef(sn->type) : nullptr;
  if (sn && sd) { H("Selected node", "العقدة المختارة");
    ImGui::TextUnformatted(sd->en.c_str()); ImGui::SameLine(); ImGui::TextColored({0.78f, 0.84f, 1, 1}, "%s", ar(sd->ar).c_str());
    ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", sd->descEn.c_str()); ImGui::PopTextWrapPos(); arText(sd->descAr, IM_COL32(170, 185, 225, 255));
    if (props("mgnode", 120)) { ImGui::PushID(sn->id);
      for (auto& f : sd->fields) { rowL(L3(lang, mgPinEn(f.id), f.ar).c_str()); if (matField(*sn, f, -1, lang)) { ch = true; S.fieldEdited = true; } }
      for (auto& p : sd->pins) { if (p.out || p.def.is_null() || linkedIn(G, sn->id, p.id)) continue; rowL(L3(lang, mgPinEn(p.id), p.ar).c_str());
        if (const char* b = builtinName(p.def)) { ImGui::TextDisabled("%s", b); continue; }
        if (matPinValue(*sn, p, -1)) { ch = true; S.fieldEdited = true; } }
      ImGui::PopID(); ImGui::EndTable(); } }
  else if (S.sel.size() > 1) { H("Selected nodes", "العقد المختارة"); ImGui::Text("%d nodes", (int)S.sel.size()); }
  // parameters: what scripts and Blueprints can change per actor
  if (C && !C->params.empty()) { H("Parameters", "المعاملات");
    for (auto& p : C->params) { ImGui::BulletText("%s", p.name.c_str()); ImGui::SameLine(); ImGui::TextDisabled(p.n == 1 ? "(number)" : "(colour)"); }
    ImGui::PushTextWrapPos(0); ImGui::TextDisabled("Scripts: actor.setMaterialParam('%s', value) - Blueprints: Set Scalar / Vector Parameter Value", C->params[0].name.c_str()); ImGui::PopTextWrapPos(); }
  // what the compiler says
  H("Compiler", "المترجم");
  std::string drv = C ? R.mgError(C->key) : std::string();
  if (!C) ImGui::TextDisabled("-");
  else {
    int errs = 0; for (auto& msg : C->msgs) errs += msg.error;
    if (C->msgs.empty() && drv.empty()) ImGui::TextColored({0.5f, 0.85f, 0.5f, 1}, "%s", L3(lang, "OK", "تمام").c_str());
    for (auto& msg : C->msgs) { ImGui::PushID(&msg); ImVec4 col = msg.error ? ImVec4(1, 0.45f, 0.4f, 1) : ImVec4(1, 0.8f, 0.35f, 1);
      std::string t = lang == 1 ? ar(msg.ar) : msg.en; if (ImGui::Selectable(("##m" + t).c_str(), false, 0, {0, ImGui::GetTextLineHeight()})) { S.sel = {msg.node}; S.centerOn = msg.node; } ImGui::SameLine(0, 0);
      ImGui::TextColored(col, "%s %s", msg.error ? "Error:" : "Warning:", t.c_str()); if (lang == 2) arText(msg.ar, IM_COL32(200, 200, 200, 255)); ImGui::PopID(); }
    if (!drv.empty()) { ImGui::PushTextWrapPos(0); ImGui::TextColored({1, 0.45f, 0.4f, 1}, "Shader: %s", drv.c_str()); ImGui::PopTextWrapPos(); }
    if (errs) { ImGui::PushTextWrapPos(0); ImGui::TextDisabled("%s", L3(lang, "Until it is fixed, actors draw with the values of pins with no wire.", "لين تنحل، الممثلات تنرسم بقيم المداخل اللي ما لها سلك.").c_str()); ImGui::PopTextWrapPos(); }
    ImGui::TextDisabled("%d numbers, %d / %d pictures%s", (int)C->k.size(), (int)C->tex.size(), MG_MAX_TEX, C->wpo ? ", moves vertices" : ""); }
  ImGui::Spacing(); ImGui::PushTextWrapPos(0);
  ImGui::TextDisabled("Right-click: add a node. Drag pin to pin: a wire. Alt+click a pin: break. Hold 1/2/3/4, S, V, T, U, A, M, D, L, O, E, P and click: that node.");
  ImGui::PopTextWrapPos();
}

// a field of a node (its number, colour, picture, name, ...): w < 0 fills the width
bool Editor::matField(MgNode& n, const MgFieldDef& f, float w, int lang) {
  bool ch = false; ImGui::PushID(f.id.c_str()); json v = n.values.contains(f.id) ? n.values[f.id] : f.def; if (w < 0) ImGui::SetNextItemWidth(-1); else ImGui::SetNextItemWidth(w);
  auto arr = [&](int k, float* x, float d) { for (int i = 0; i < k; i++) x[i] = v.is_array() && i < (int)v.size() && v[i].is_number() ? v[i].get<float>() : (v.is_number() ? v.get<float>() : d); };
  auto put = [&](int k, const float* x) { json a = json::array(); for (int i = 0; i < k; i++) a.push_back(x[i]); n.values[f.id] = a; ch = true; };
  if (f.kind == "number") { float x = v.is_number() ? v.get<float>() : 0; if (ImGui::DragFloat("##v", &x, 0.01f, 0, 0, "%.3f")) { n.values[f.id] = x; ch = true; } }
  else if (f.kind == "vec2") { float x[2]; arr(2, x, 0); if (ImGui::DragFloat2("##v", x, 0.01f)) put(2, x); }
  else if (f.kind == "vec4") { float x[4]; arr(4, x, 1); if (ImGui::DragFloat4("##v", x, 0.01f)) put(4, x); }
  else if (f.kind == "color") { float x[3]; arr(3, x, 1); if (ImGui::ColorEdit3("##v", x, w >= 0 ? ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_NoLabel : ImGuiColorEditFlags_Float)) put(3, x); }
  else if (f.kind == "text") { std::string s = v.is_string() ? v.get<std::string>() : ""; if (ImGui::InputText("##v", &s)) { n.values[f.id] = s; ch = true; } }
  else if (f.kind == "check") { bool b = v.is_boolean() && v.get<bool>(); if (ImGui::Checkbox(w >= 0 ? f.id.c_str() : "##v", &b)) { n.values[f.id] = b; ch = true; } }
  else if (f.kind.rfind("choice:", 0) == 0) { std::string cur = v.is_string() ? v.get<std::string>() : ""; std::vector<std::string> opts; { std::string o, s = f.kind.substr(7); for (char c : s) { if (c == '|') { opts.push_back(o); o.clear(); } else o += c; } opts.push_back(o); }
    if (ImGui::BeginCombo("##v", cur.c_str())) { for (auto& o : opts) if (ImGui::Selectable(o.c_str(), o == cur)) { n.values[f.id] = o; ch = true; } ImGui::EndCombo(); } }
  else if (f.kind == "texture") { std::string file = v.is_string() ? v.get<std::string>() : "";
    if (w < 0) { if (textureSlot("tex", file, n.values.value("SamplerType", std::string("Color")) == "Color")) { n.values[f.id] = file; ch = true; } }
    else { const Texture* t = file.empty() ? nullptr : texture(file, true); ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList(); float h = w;
      dl->AddRectFilled(p, {p.x + h, p.y + h}, IM_COL32(15, 15, 15, 255), 3); if (t && t->id) dl->AddImage((ImTextureID)(intptr_t)t->id, {p.x + 2, p.y + 2}, {p.x + h - 2, p.y + h - 2});
      else { const char* q = file.empty() ? "drop a picture" : "?"; ImVec2 ts = ImGui::CalcTextSize(q); dl->AddText({p.x + (h - ts.x) / 2, p.y + (h - ts.y) / 2}, IM_COL32(160, 160, 160, 255), q); }
      ImGui::InvisibleButton("##tx", {h, h}); if (ImGui::IsItemHovered() && !file.empty()) ImGui::SetTooltip("%s", file.c_str());
      if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("PGE_TEX")) { n.values[f.id] = std::string((const char*)pl->Data, pl->DataSize); ch = true; } ImGui::EndDragDropTarget(); } } }
  (void)lang; ImGui::PopID(); return ch; }
// a value typed on an input pin with no wire
bool Editor::matPinValue(MgNode& n, const MgPinDef& p, float w) {
  bool ch = false; ImGui::PushID(p.id.c_str()); json v = n.values.contains(p.id) ? n.values[p.id] : p.def; if (w < 0) ImGui::SetNextItemWidth(-1); else ImGui::SetNextItemWidth(w);
  int k = v.is_array() ? std::clamp((int)v.size(), 1, 4) : 1; float x[4] = {0, 0, 0, 0}; for (int i = 0; i < k; i++) x[i] = v.is_array() ? (v[i].is_number() ? v[i].get<float>() : 0) : (v.is_number() ? v.get<float>() : 0);
  bool e = k == 1 ? ImGui::DragFloat("##p", x, 0.01f, 0, 0, "%.3g") : k == 2 ? ImGui::DragFloat2("##p", x, 0.01f, 0, 0, "%.3g") : k == 3 ? ImGui::DragFloat3("##p", x, 0.01f, 0, 0, "%.3g") : ImGui::DragFloat4("##p", x, 0.01f, 0, 0, "%.3g");
  if (e) { if (k == 1) n.values[p.id] = x[0]; else { json a = json::array(); for (int i = 0; i < k; i++) a.push_back(x[i]); n.values[p.id] = a; } ch = true; }
  ImGui::PopID(); return ch; }

/* ------------------------------------------------------------------ the graph */
void Editor::drawMatCanvas(Material& m, MatGraph& G, const std::shared_ptr<MgCompiled>& C, bool& ch, bool& commit, int lang) {
  MatEdState& S = mated; ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetWindowDrawList(); ImFont* font = ImGui::GetFont(); const float fs = ImGui::GetFontSize();
  ImVec2 O = ImGui::GetCursorScreenPos(), size = ImGui::GetContentRegionAvail(); if (size.x < 50 || size.y < 50) return;
  ImVec2 E(O.x + size.x, O.y + size.y); S.origin = O; S.size = size;
  ImGui::SetNextItemAllowOverlap(); ImGui::InvisibleButton("##mgc", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
  ImGuiID canvasId = ImGui::GetItemID(); bool canvasHover = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem);
  float z = S.zoom; auto Sc = [&](ImVec2 w) { return ImVec2(O.x + (w.x + S.pan.x) * z, O.y + (w.y + S.pan.y) * z); };
  auto W = [&](ImVec2 s) { return ImVec2((s.x - O.x) / z - S.pan.x, (s.y - O.y) / z - S.pan.y); };
  // ---- layout of every node (world units)
  const float rh = fs * 1.55f, pad = fs * 0.5f;
  struct Lay { ImVec2 a, b; float hh = 0; std::vector<std::pair<const MgFieldDef*, float>> fields; };
  std::map<int, Lay> lay; S.pins.clear();
  auto title = [&](const MgNode& n, const MgNodeDef* d) -> std::string { if (!d) return n.type; std::string en = d->en, a = d->ar;
    if (n.type == "MaterialOutput") { en = S.id; a = S.id; }
    if ((n.type == "ScalarParameter" || n.type == "VectorParameter") && n.values.contains("Name") && n.values["Name"].is_string()) { en = n.values["Name"].get<std::string>() + " (" + (n.type == "ScalarParameter" ? "Param" : "Color Param") + ")"; a = n.values["Name"].get<std::string>(); }
    return lang == 1 ? ar(a) : en; };
  for (auto& n : G.nodes) { const MgNodeDef* d = mgDef(n.type); Lay L; float hh = fs * (lang == 2 ? 2.4f : 1.6f);
    std::string tt = title(n, d); float w = font->CalcTextSizeA(fs, 1e9f, 0, tt.c_str()).x + fs * 2; if (lang == 2 && d) w = std::max(w, font->CalcTextSizeA(fs * 0.85f, 1e9f, 0, ar(d->ar).c_str()).x + fs * 2);
    float fy = 0; if (d) for (auto& f : d->fields) { if (n.type == "ComponentMask" && f.id != "R") continue; float h = f.kind == "texture" ? fs * 5.2f : rh; L.fields.push_back({&f, fy}); fy += h;
      w = std::max(w, f.kind == "texture" ? fs * 7.f : n.type == "ComponentMask" ? fs * 12.f : f.kind == "vec4" ? fs * 14.f : fs * 9.5f); }
    float inW = 0, outW = 0; int nin = 0, nout = 0;
    if (d) for (auto& p : d->pins) { std::string lb = lang == 1 ? ar(p.ar) : mgPinEn(p.id); bool single = p.out && std::count_if(d->pins.begin(), d->pins.end(), [](const MgPinDef& q) { return q.out; }) == 1;
      float tw = single ? 0 : font->CalcTextSizeA(fs, 1e9f, 0, lb.c_str()).x; tw += fs * 1.4f; if (!p.out && !linkedIn(G, n.id, p.id) && !p.def.is_null()) tw += builtinName(p.def) ? fs * 3.f : (p.def.is_array() ? fs * 4.5f : fs * 3.6f);
      if (p.out) { outW = std::max(outW, tw); nout++; } else { inW = std::max(inW, tw); nin++; } }
    w = std::max({w, inW + outW + fs * 0.8f, fs * 6}); float h = hh + fy + std::max(nin, nout) * rh + pad;
    L.a = {n.x, n.y}; L.b = {n.x + w, n.y + h}; L.hh = hh;
    int ri = 0, ro = 0; if (d) for (auto& p : d->pins) { float y = n.y + hh + fy + (p.out ? ro++ : ri++) * rh + rh * 0.5f; ImVec2 c = p.out ? ImVec2(n.x + w - fs * 0.7f, y) : ImVec2(n.x + fs * 0.7f, y);
      int pn = p.n; if (p.out && pn == 0) pn = 0; S.pins.push_back({n.id, p.id, c, pn, p.out}); }
    lay[n.id] = L; }
  auto pinAt = [&](int node, const std::string& pin, bool out) -> const MatEdState::Pin* { for (auto& p : S.pins) if (p.node == node && p.pin == pin && p.out == out) return &p; return nullptr; };
  if (S.frameNext && !G.nodes.empty()) { ImVec2 a(1e9f, 1e9f), b(-1e9f, -1e9f); for (auto& [id, L] : lay) { a = ImMin(a, L.a); b = ImMax(b, L.b); }
    float zx = size.x / std::max(1.f, b.x - a.x + 120), zy = size.y / std::max(1.f, b.y - a.y + 120); S.zoom = z = std::clamp(std::min(zx, zy), 0.25f, 1.f);
    S.pan = ImVec2(size.x / 2 / z - (a.x + b.x) / 2, size.y / 2 / z - (a.y + b.y) / 2); S.frameNext = false; }
  if (S.centerOn) { if (lay.count(S.centerOn)) { Lay& L = lay[S.centerOn]; S.pan = ImVec2(size.x / 2 / z - (L.a.x + L.b.x) / 2, size.y / 2 / z - (L.a.y + L.b.y) / 2); } S.centerOn = 0; }
  // ---- background
  dl->PushClipRect(O, E, true); dl->AddRectFilled(O, E, IM_COL32(36, 36, 38, 255));
  for (int big = 0; big < 2; big++) { float step = (big ? 128.f : 16.f) * z; if (step < 6) continue; ImU32 c = big ? IM_COL32(20, 20, 22, 255) : IM_COL32(46, 46, 49, 255);
    float sx = std::fmod(S.pan.x * z, step), sy = std::fmod(S.pan.y * z, step); if (sx < 0) sx += step; if (sy < 0) sy += step;
    for (float x = O.x + sx; x < E.x; x += step) dl->AddLine({x, O.y}, {x, E.y}, c, big ? 1.5f : 1); for (float y = O.y + sy; y < E.y; y += step) dl->AddLine({O.x, y}, {E.x, y}, c, big ? 1.5f : 1); }
  std::map<int, bool> nodeErr; if (C) for (auto& msg : C->msgs) if (msg.node) nodeErr[msg.node] = nodeErr[msg.node] || msg.error;
  // ---- wires
  auto wire = [&](ImVec2 p1, ImVec2 p4, ImU32 col, float th) { float dx = std::max(40.f * z, std::fabs(p4.x - p1.x) * 0.5f); dl->AddBezierCubic(p1, {p1.x + dx, p1.y}, {p4.x - dx, p4.y}, p4, col, th); };
  for (auto& l : G.links) { const auto* a = pinAt(l.from, l.fromPin, true); const auto* b = pinAt(l.to, l.toPin, false); if (!a || !b) continue; wire(Sc(a->pos), Sc(b->pos), pinCol(a->n ? a->n : b->n, 0.9f), 2.4f * std::max(0.5f, z)); }
  if (S.dragLink) { const auto* a = pinAt(S.linkNode, S.linkPin, S.linkOut); if (a) { ImVec2 p1 = Sc(a->pos), p4 = io.MousePos; if (!a->out) std::swap(p1, p4); wire(p1, p4, pinCol(a->n), 2.6f * std::max(0.5f, z)); } }
  // ---- nodes
  bool widgetHover = false, widgetActive = false; std::vector<int> hoverOrder;
  ImGui::SetWindowFontScale(std::max(0.3f, z));
  S.rects.clear(); for (auto& [id, L] : lay) S.rects.push_back({Sc(L.a), Sc(L.b)});
  for (auto& n : G.nodes) { const MgNodeDef* d = mgDef(n.type); Lay& L = lay[n.id]; ImVec2 a = Sc(L.a), b = Sc(L.b); if (b.x < O.x || a.x > E.x || b.y < O.y || a.y > E.y) continue;
    bool s = S.sel.count(n.id) > 0; float r = 6 * z; bool bad = nodeErr.count(n.id) && nodeErr[n.id], warn = nodeErr.count(n.id) && !nodeErr[n.id];
    dl->AddRectFilled({a.x + 3 * z, a.y + 4 * z}, {b.x + 3 * z, b.y + 4 * z}, IM_COL32(0, 0, 0, 90), r);
    dl->AddRectFilled(a, b, IM_COL32(22, 22, 24, 240), r);
    ImU32 hc = catCol(d ? d->cat : ""); dl->AddRectFilledMultiColor({a.x + 1, a.y + 1}, {b.x - 1, a.y + L.hh * z}, hc, IM_COL32(28, 28, 30, 230), IM_COL32(28, 28, 30, 230), hc);
    dl->AddText(font, fs * z, {a.x + fs * 0.5f * z, a.y + fs * 0.25f * z}, IM_COL32_WHITE, title(n, d).c_str());
    if (lang == 2 && d) dl->AddText(font, fs * 0.85f * z, {a.x + fs * 0.5f * z, a.y + fs * 1.2f * z}, IM_COL32(200, 215, 255, 230), ar(n.type == "MaterialOutput" ? std::string("مخرج المادة") : d->ar).c_str());
    dl->AddRect(a, b, bad ? IM_COL32(255, 60, 50, 255) : s ? IM_COL32(245, 166, 35, 255) : warn ? IM_COL32(240, 190, 60, 200) : IM_COL32(10, 10, 10, 200), r, 0, (s || bad) ? 2.2f : 1.f);
    if (bad || warn) { ImVec2 c(b.x - fs * 0.4f * z, a.y - fs * 0.1f * z); dl->AddCircleFilled(c, fs * 0.55f * z, bad ? IM_COL32(220, 40, 30, 255) : IM_COL32(230, 170, 30, 255)); dl->AddText(font, fs * 0.9f * z, {c.x - fs * 0.13f * z, c.y - fs * 0.48f * z}, IM_COL32_WHITE, "!"); }
    // fields in the node (its number, colour, picture)
    if (z > 0.45f) for (auto& [f, fy] : L.fields) { ImGui::SetCursorScreenPos(Sc({n.x + fs * 0.5f, n.y + L.hh + fy + rh * 0.1f})); ImGui::PushID(n.id);
      float fw = (L.b.x - L.a.x - fs * 1.0f) * z;
      if (n.type == "ComponentMask") { for (const char* c : {"R", "G", "B", "A"}) { const MgFieldDef* fd = nullptr; for (auto& x : d->fields) if (x.id == c) fd = &x; if (!fd) continue; if (std::strcmp(c, "R")) ImGui::SameLine();
          if (matField(n, *fd, 0, lang)) { ch = commit = true; } widgetHover |= ImGui::IsItemHovered(); widgetActive |= ImGui::IsItemActive(); } }
      else { if (matField(n, *f, f->kind == "texture" ? fs * 4.8f * z : f->kind == "color" ? 0 : fw, lang)) { ch = true; S.fieldEdited = true; }
        if (f->kind == "color") { ImGui::SameLine(); ImGui::TextDisabled("%s", lang == 1 ? ar(f->ar).c_str() : f->id.c_str()); }
        else if (f->kind == "texture") { ImGui::SameLine(); std::string fl = n.values.value("Texture", std::string()); ImGui::TextDisabled("%s", fl.empty() ? "" : fl.substr(fl.find_last_of("/\\") == std::string::npos ? 0 : fl.find_last_of("/\\") + 1).c_str()); } }
      widgetHover |= ImGui::IsItemHovered(); widgetActive |= ImGui::IsItemActive(); if (ImGui::IsItemDeactivatedAfterEdit()) { commit = true; S.fieldEdited = false; }
      ImGui::PopID(); }
    // pins
    if (d) for (auto& p : d->pins) { const auto* pp = pinAt(n.id, p.id, p.out); if (!pp) continue; ImVec2 c = Sc(pp->pos); bool on = p.out ? linkedOut(G, n.id, p.id) : linkedIn(G, n.id, p.id); float pr = fs * 0.34f * z;
      if (on) dl->AddCircleFilled(c, pr, pinCol(p.n)); else dl->AddCircle(c, pr, pinCol(p.n), 0, 1.8f * std::max(0.6f, z));
      bool single = p.out && std::count_if(d->pins.begin(), d->pins.end(), [](const MgPinDef& q) { return q.out; }) == 1; if (single) continue;
      std::string lb = lang == 1 ? ar(p.ar) : mgPinEn(p.id); ImVec2 ts = font->CalcTextSizeA(fs * z, 1e9f, 0, lb.c_str());
      float lx = p.out ? c.x - fs * 0.65f * z - ts.x : c.x + fs * 0.65f * z; bool unused = n.type == "MaterialOutput" && ((p.id == "Opacity" && m.blend != "Translucent" && m.blend != "Additive") || (p.id == "OpacityMask" && m.blend != "Masked") || (m.unlit && (p.id == "BaseColor" || p.id == "Metallic" || p.id == "Roughness" || p.id == "Normal" || p.id == "AmbientOcclusion")));
      dl->AddText(font, fs * z, {lx, c.y - ts.y * 0.5f}, unused ? IM_COL32(95, 95, 95, 255) : n.type == "MaterialOutput" && !on ? IM_COL32(150, 150, 150, 255) : IM_COL32(220, 220, 220, 255), lb.c_str());
      if (unused && on && z > 0.45f) { ImVec2 tp(lx + ts.x + fs * 0.3f * z, c.y - ts.y * 0.45f); dl->AddText(font, fs * 0.8f * z, tp, IM_COL32(230, 170, 60, 255), (lang == 1 ? ar(p.id == "Opacity" ? "تحتاج شفاف" : p.id == "OpacityMask" ? "تحتاج مقصوص" : "بدون إضاءة: ما يأثر") : std::string(p.id == "Opacity" ? "(Blend Mode: Translucent)" : p.id == "OpacityMask" ? "(Blend Mode: Masked)" : "(Unlit: unused)")).c_str()); }
      if (!p.out && !on && !p.def.is_null() && z > 0.45f) { float vx = lx + ts.x + fs * 0.3f * z;
        if (const char* bn = builtinName(p.def)) dl->AddText(font, fs * 0.9f * z, {vx, c.y - ts.y * 0.45f}, IM_COL32(140, 140, 140, 255), (std::string("(") + bn + ")").c_str());
        else if (p.def.is_array() || (n.values.contains(p.id) && n.values[p.id].is_array())) { json v = n.values.contains(p.id) ? n.values[p.id] : p.def; std::string t = "("; for (size_t i = 0; i < v.size(); i++) { char nb[24]; std::snprintf(nb, sizeof nb, "%s%.3g", i ? ", " : "", v[i].is_number() ? v[i].get<float>() : 0.f); t += nb; } t += ")";
          dl->AddText(font, fs * 0.85f * z, {vx, c.y - ts.y * 0.42f}, IM_COL32(150, 150, 150, 255), t.c_str()); }
        else { ImGui::SetCursorScreenPos({vx, c.y - ImGui::GetFrameHeight() * 0.5f}); ImGui::PushID(n.id); ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {3 * z, 1 * z});
          if (matPinValue(n, p, fs * 3.2f * z)) { ch = true; S.fieldEdited = true; } ImGui::PopStyleVar();
          widgetHover |= ImGui::IsItemHovered(); widgetActive |= ImGui::IsItemActive(); if (ImGui::IsItemDeactivatedAfterEdit()) { commit = true; S.fieldEdited = false; } ImGui::PopID(); } } }
    if (ImGui::IsMouseHoveringRect(a, b)) hoverOrder.push_back(n.id); }
  ImGui::SetWindowFontScale(1);
  if (S.boxSel) { ImVec2 a = S.boxA, b = io.MousePos; dl->AddRectFilled(ImMin(a, b), ImMax(a, b), IM_COL32(245, 166, 35, 30)); dl->AddRect(ImMin(a, b), ImMax(a, b), IM_COL32(245, 166, 35, 200)); }
  { std::string t = L3(lang, "MATERIAL", "مادة"); dl->AddText(font, fs * 1.5f, {O.x + 12, O.y + 8}, IM_COL32(220, 220, 220, 70), t.c_str()); char zb[32]; std::snprintf(zb, sizeof zb, "Zoom 1:%.2g", 1 / z); dl->AddText({E.x - fs * 6, O.y + 6}, IM_COL32(200, 200, 200, 120), zb); }
  dl->PopClipRect();

  // ---- what is under the mouse
  ImVec2 mw = W(io.MousePos); const MatEdState::Pin* hp = nullptr; float best = fs * 0.7f;
  for (auto& p : S.pins) { float dx = (p.pos.x - mw.x) * z, dy = (p.pos.y - mw.y) * z, dd = std::sqrt(dx * dx + dy * dy); if (dd < best) { best = dd; hp = &p; } }
  int hn = hoverOrder.empty() ? 0 : hoverOrder.back();
  bool otherActive = ImGui::IsAnyItemActive() && ImGui::GetActiveID() != canvasId, free = canvasHover && !widgetHover && !widgetActive && !otherActive;
  if (free && !S.dragLink && !S.dragNodes && !S.boxSel) {
    if (hp) ImGui::SetTooltip("%s", (mgPinEn(hp->pin) + (hp->n ? "  (float" + (hp->n > 1 ? std::to_string(hp->n) : std::string()) + ")" : "  (any size)") + "\nAlt+click or right-click: break its wires").c_str());
    else if (hn) { const MgNode* n = G.node(hn); const MgNodeDef* d = n ? mgDef(n->type) : nullptr;
      if (d && io.MousePos.y < Sc(lay[hn].a).y + lay[hn].hh * z) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(fs * 24); ImGui::TextUnformatted(d->descEn.c_str()); ImGui::PopTextWrapPos(); arText(d->descAr, IM_COL32(200, 215, 255, 255));
        if (C) for (auto& msg : C->msgs) if (msg.node == hn) ImGui::TextColored(msg.error ? ImVec4(1, 0.45f, 0.4f, 1) : ImVec4(1, 0.8f, 0.35f, 1), "%s", msg.en.c_str()); ImGui::EndTooltip(); } } }
  // pictures dropped from the Content Browser: on a Texture Sample its picture, else a new one
  if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("PGE_TEX")) { std::string file((const char*)pl->Data, pl->DataSize);
      MgNode* on = hn ? G.node(hn) : nullptr; if (on && (on->type == "TextureSample" || on->type == "WorldAlignedTexture")) on->values["Texture"] = file;
      else { MgNode t; t.id = G.nextId++; t.type = "TextureSample"; t.x = mw.x; t.y = mw.y; t.values["Texture"] = file; G.nodes.push_back(t); S.sel = {t.id}; }
      ch = commit = true; } ImGui::EndDragDropTarget(); }
  auto addNode = [&](const std::string& type, ImVec2 at) -> MgNode* { if (type == "MaterialOutput" && G.output()) return nullptr; MgNode n; n.id = G.nextId++; n.type = type; n.x = at.x; n.y = at.y; G.nodes.push_back(n); S.sel = {n.id}; ch = commit = true; return G.node(n.id); };
  // ---- mouse
  bool ctrl = io.KeyCtrl;
  if (canvasHover && ImGui::IsMouseClicked(0) && !free) S.lastClick = std::string("not free:") + (widgetHover ? " widget" : "") + (widgetActive ? " active" : "") + (otherActive ? " other" : "");
  if (free && ImGui::IsMouseClicked(0)) {
    static const std::pair<ImGuiKey, const char*> hot[] = {{ImGuiKey_1, "Constant"}, {ImGuiKey_2, "Constant2Vector"}, {ImGuiKey_3, "Constant3Vector"}, {ImGuiKey_4, "Constant4Vector"}, {ImGuiKey_S, "ScalarParameter"},
      {ImGuiKey_V, "VectorParameter"}, {ImGuiKey_T, "TextureSample"}, {ImGuiKey_U, "TexCoord"}, {ImGuiKey_A, "Add"}, {ImGuiKey_M, "Multiply"}, {ImGuiKey_D, "Divide"}, {ImGuiKey_L, "Lerp"}, {ImGuiKey_O, "OneMinus"},
      {ImGuiKey_E, "Power"}, {ImGuiKey_P, "Panner"}};
    const char* hk = nullptr; if (!hp && !hn && !ctrl) for (auto& [k, t] : hot) if (ImGui::IsKeyDown(k)) hk = t;
    S.lastClick = std::string(hk ? hk : "-") + (hp ? " pin" : "") + (hn ? " node" : "");
    if (hk) addNode(hk, mw);
    else if (hp && io.KeyAlt) { breakPin(G, hp->node, hp->pin, hp->out); ch = commit = true; }
    else if (hp) { S.dragLink = true; S.linkNode = hp->node; S.linkPin = hp->pin; S.linkOut = hp->out;
      if (!hp->out && linkedIn(G, hp->node, hp->pin)) { for (auto& l : G.links) if (l.to == hp->node && l.toPin == hp->pin) { S.linkNode = l.from; S.linkPin = l.fromPin; S.linkOut = true; } breakPin(G, hp->node, hp->pin, false); ch = true; } }   // dragging a wire off an input moves it
    else if (hn) { if (ctrl) { if (S.sel.count(hn)) S.sel.erase(hn); else S.sel.insert(hn); } else if (!S.sel.count(hn)) S.sel = {hn}; S.dragNodes = true; S.moved = false; }
    else { S.boxSel = true; S.boxA = io.MousePos; if (!ctrl) S.sel.clear(); } }
  if (S.dragNodes) { if (ImGui::IsMouseDragging(0, 2)) { for (int id : S.sel) if (MgNode* n = G.node(id)) { n->x += io.MouseDelta.x / z; n->y += io.MouseDelta.y / z; } ch = true; S.moved = true; }
    if (ImGui::IsMouseReleased(0)) { S.dragNodes = false; if (S.moved) { for (int id : S.sel) if (MgNode* n = G.node(id)) { n->x = std::round(n->x / 8) * 8; n->y = std::round(n->y / 8) * 8; } ch = commit = true; } } }
  if (S.boxSel && ImGui::IsMouseReleased(0)) { ImVec2 a = W(ImMin(S.boxA, io.MousePos)), b = W(ImMax(S.boxA, io.MousePos));
    for (auto& [id, L] : lay) if (L.b.x >= a.x && L.a.x <= b.x && L.b.y >= a.y && L.a.y <= b.y) S.sel.insert(id); S.boxSel = false; }
  if (S.dragLink && ImGui::IsMouseReleased(0)) { S.dragLink = false;
    if (hp && hp->out != S.linkOut && hp->node != S.linkNode) { bool ok = S.linkOut ? mgConnect(G, S.linkNode, S.linkPin, hp->node, hp->pin) : mgConnect(G, hp->node, hp->pin, S.linkNode, S.linkPin);
      if (!ok) notify("That wire would make a loop"); ch = commit = true; }
    else if (!hp && !hn && canvasHover) { S.menuFrom = S.linkNode; S.menuFromPin = S.linkPin; S.menuFromOut = S.linkOut; S.menuAt = mw; S.search.clear(); S.menuFocus = true; ImGui::OpenPopup("mgAdd"); }
    else commit = true; }
  // right button: on a pin breaks it, on a node its menu, a short click on the graph the add menu, a drag pans
  if (canvasHover && ImGui::IsMouseClicked(1)) { S.rightMoved = 0; S.rightNode = hn; S.rightPin = hp ? 1 : 0; }
  if (ImGui::IsMouseDown(1) && ImGui::IsMouseDragging(1, 3) && canvasHover) { S.pan.x += io.MouseDelta.x / z; S.pan.y += io.MouseDelta.y / z; S.rightMoved += std::fabs(io.MouseDelta.x) + std::fabs(io.MouseDelta.y); }
  if (ImGui::IsMouseDown(2) && canvasHover) { S.pan.x += io.MouseDelta.x / z; S.pan.y += io.MouseDelta.y / z; }
  if (canvasHover && ImGui::IsMouseReleased(1) && S.rightMoved < 4) {
    if (hp) { breakPin(G, hp->node, hp->pin, hp->out); ch = commit = true; }
    else if (hn) { if (!S.sel.count(hn)) S.sel = {hn}; ImGui::OpenPopup("mgNode"); }
    else { S.menuFrom = 0; S.menuAt = mw; S.search.clear(); S.menuFocus = true; ImGui::OpenPopup("mgAdd"); } }
  if (canvasHover && io.MouseWheel != 0) { float nz = std::clamp(z * std::pow(1.12f, io.MouseWheel), 0.2f, 2.f); ImVec2 before = mw; S.zoom = nz; S.pan.x = (io.MousePos.x - O.x) / nz - before.x; S.pan.y = (io.MousePos.y - O.y) / nz - before.y; }
  // ---- keys
  if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !io.WantTextInput) {
    auto K = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
    if ((K(ImGuiKey_Delete) || K(ImGuiKey_Backspace)) && !S.sel.empty()) { deleteNodes(G, S.sel); S.sel.clear(); ch = commit = true; }
    if (ctrl && K(ImGuiKey_A)) for (auto& n : G.nodes) S.sel.insert(n.id);
    if (ctrl && K(ImGuiKey_C) && !S.sel.empty()) S.clip = copyNodes(G, S.sel).dump();
    if (ctrl && K(ImGuiKey_X) && !S.sel.empty()) { S.clip = copyNodes(G, S.sel).dump(); deleteNodes(G, S.sel); S.sel.clear(); ch = commit = true; }
    if (ctrl && K(ImGuiKey_V) && !S.clip.empty()) { auto s = pasteNodes(G, json::parse(S.clip, nullptr, false), canvasHover ? mw : W({O.x + size.x / 2, O.y + size.y / 2})); if (!s.empty()) { S.sel = s; ch = commit = true; } }
    if (ctrl && K(ImGuiKey_D) && !S.sel.empty()) { json c = copyNodes(G, S.sel); float mx = 1e9f, my = 1e9f; for (int id : S.sel) if (const MgNode* n = G.node(id)) { mx = std::min(mx, n->x); my = std::min(my, n->y); }
      auto s = pasteNodes(G, c, {mx + 40, my + 40}); if (!s.empty()) { S.sel = s; ch = commit = true; } }
    if (!ctrl && K(ImGuiKey_F)) S.frameNext = true;
  }
  // ---- menus
  if (ImGui::BeginPopup("mgNode")) {
    if (ImGui::MenuItem(L3(lang, "Delete", "احذف").c_str(), "Del")) { deleteNodes(G, S.sel); S.sel.clear(); ch = commit = true; }
    if (ImGui::MenuItem(L3(lang, "Duplicate", "كرر").c_str(), "Ctrl+D")) { json c = copyNodes(G, S.sel); float mx = 1e9f, my = 1e9f; for (int id : S.sel) if (const MgNode* n = G.node(id)) { mx = std::min(mx, n->x); my = std::min(my, n->y); } auto s = pasteNodes(G, c, {mx + 40, my + 40}); if (!s.empty()) { S.sel = s; ch = commit = true; } }
    if (ImGui::MenuItem(L3(lang, "Copy", "انسخ").c_str(), "Ctrl+C")) S.clip = copyNodes(G, S.sel).dump();
    if (ImGui::MenuItem(L3(lang, "Break all wires", "افصل كل الأسلاك").c_str())) { G.links.erase(std::remove_if(G.links.begin(), G.links.end(), [&](const MgLink& l) { return S.sel.count(l.from) || S.sel.count(l.to); }), G.links.end()); ch = commit = true; }
    ImGui::EndPopup(); }
  ImGui::SetNextWindowSizeConstraints({fs * 16, 0}, {fs * 26, fs * 30});
  if (ImGui::BeginPopup("mgAdd")) {
    if (S.menuFocus) { ImGui::SetKeyboardFocusHere(); S.menuFocus = false; }
    ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##s", L3(lang, "Search (English or Arabic)", "ابحث (إنجليزي أو عربي)").c_str(), &S.search);
    std::string q = S.search; std::transform(q.begin(), q.end(), q.begin(), ::tolower); const MgNodeDef* pick = nullptr;
    // dragged from a pin: only nodes that can take it
    auto fits = [&](const MgNodeDef& d) { if (!S.menuFrom) return true; for (auto& p : d.pins) if (p.out != S.menuFromOut) return true; return false; };
    auto show = [&](const MgNodeDef& d) { std::string lb = L3(lang, d.en, d.ar) + "##" + d.type; if (ImGui::Selectable(lb.c_str())) pick = &d;
      if (ImGui::IsItemHovered()) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(fs * 24); ImGui::TextUnformatted(d.descEn.c_str()); ImGui::PopTextWrapPos(); arText(d.descAr, IM_COL32(200, 215, 255, 255)); ImGui::EndTooltip(); } };
    bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter); const MgNodeDef* first = nullptr;   // Enter: the first that fits
    if (!q.empty()) for (auto& d : mgLibrary()) { if (d.type == "MaterialOutput" || !fits(d)) continue; std::string h = d.en + " " + d.type + " " + d.cat; std::transform(h.begin(), h.end(), h.begin(), ::tolower);
      if (h.find(q) != std::string::npos || d.ar.find(S.search) != std::string::npos) { first = &d; break; } }
    if (enter && first) pick = first;
    ImGui::BeginChild("##list", {0, fs * 22}, ImGuiChildFlags_None);
    if (q.empty()) { std::vector<std::string> cats; for (auto& d : mgLibrary()) if (d.type != "MaterialOutput" && std::find(cats.begin(), cats.end(), d.cat) == cats.end()) cats.push_back(d.cat);
      for (auto& c : cats) if (ImGui::TreeNodeEx(L3(lang, c, mgCategoryAr(c)).c_str(), S.menuFrom ? ImGuiTreeNodeFlags_DefaultOpen : 0)) { for (auto& d : mgLibrary()) if (d.cat == c && fits(d)) show(d); ImGui::TreePop(); } }
    else for (auto& d : mgLibrary()) { if (d.type == "MaterialOutput" || !fits(d)) continue; std::string h = d.en + " " + d.type + " " + d.cat; std::transform(h.begin(), h.end(), h.begin(), ::tolower);
      if (h.find(q) != std::string::npos || d.ar.find(S.search) != std::string::npos || mgCategoryAr(d.cat).find(S.search) != std::string::npos) show(d); }
    ImGui::EndChild();
    if (pick) { MgNode* nn = addNode(pick->type, S.menuAt);
      if (nn && S.menuFrom) { const MgNodeDef* d = pick; for (auto& p : d->pins) if (p.out != S.menuFromOut) {   // wire it to the pin it was dragged from
            if (S.menuFromOut) mgConnect(G, S.menuFrom, S.menuFromPin, nn->id, p.id); else mgConnect(G, nn->id, p.id, S.menuFrom, S.menuFromPin); break; } }
      ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup(); }
}

/* ------------------------------------------------------------------ a simple material (colours, numbers, pictures) */
void Editor::drawMaterialSimple(Material& m) {
  bool ch = false; int lang = prefs.bpLang;
  if (ImGui::Button(L3(lang, "Use a Node Graph (like Unreal's Material Editor)", "استخدم مخطط عقد (مثل محرر المواد في أنريل)").c_str())) { materialToGraph(m); return; }
  if (ImGui::IsItemHovered()) ImGui::SetTooltip("Turns this material into the same node graph (its pictures become Texture Samples): then add noise, panners, fresnel,\nmoving vertices, parameters scripts can change...");
  ImGui::SameLine(); if (ImGui::Button(L3(lang, "Start from a ready made graph...", "ابدأ من مادة جاهزة...").c_str())) ImGui::OpenPopup("mgTemplates0");
  if (ImGui::BeginPopup("mgTemplates0")) { for (auto& t : mgTemplates()) { if (ImGui::Selectable(L3(lang, t.en, t.ar).c_str())) { m.graph = t.graph.toJson(); m.blend = t.blend; m.unlit = t.unlit; m.cutoff = t.cutoff; m.opacity = t.opacity; mated.frameNext = true; touch(); }
      if (ImGui::IsItemHovered()) { ImGui::BeginTooltip(); ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26); ImGui::TextUnformatted(t.descEn.c_str()); ImGui::PopTextWrapPos(); arText(t.descAr, IM_COL32(200, 215, 255, 255)); ImGui::EndTooltip(); } }
    ImGui::EndPopup(); }
  ImGui::Spacing();
  // preview: a sphere lit like the level, rendered into its own target
  static RenderTarget prt; float ps = std::min(ImGui::GetContentRegionAvail().x * 0.45f, 320.f); int px = std::max(16, (int)(ps * ImGui::GetIO().DisplayFramebufferScale.x));
  R.resizeTarget(prt, px, px); Frame F; F.world = L().world; F.world.sky = glm::vec3(0.1f);
  { DrawItem d; d.mesh = &primitive(m.worldAligned ? "Cube" : "Sphere"); d.model = glm::scale(glm::mat4(1), glm::vec3(m.worldAligned ? 1.1f : 1.6f)); if (m.worldAligned) d.model = glm::rotate(d.model, 0.6f, glm::vec3(0.3f, 1, 0)); applyMaterial(d, m); F.draws.push_back(d); }
  { LightItem l; l.type = 0; l.dir = glm::normalize(glm::vec3(-0.5f, -0.7f, -0.6f)); l.color = glm::vec3(1); l.intensity = 2.5f; F.lights.push_back(l); }
  Camera C; C.pos = {0, 0, 3}; C.view = glm::lookAt(C.pos, glm::vec3(0), glm::vec3(0, 1, 0)); C.proj = glm::perspective(glm::radians(40.f), 1.f, 0.1f, 50.f);
  R.render(F, C, px, px, &prt);
  ImGui::Image((ImTextureID)(intptr_t)prt.color, {ps, ps}, {0, 1}, {1, 0}); ImGui::SameLine();
  ImGui::BeginGroup();
  if (props("mat", 110)) {
    rowL("Base Color"); ch |= ImGui::ColorEdit3("##bc", &m.color.x);
    rowL("Metallic"); ch |= ImGui::SliderFloat("##me", &m.metalness, 0, 1);
    rowL("Roughness"); ch |= ImGui::SliderFloat("##ro", &m.roughness, 0, 1);
    rowL("Emissive Color"); ch |= ImGui::ColorEdit3("##em", &m.emissive.x);
    rowL("Emissive Strength"); ch |= ImGui::DragFloat("##ei", &m.emissiveIntensity, 0.05f, 0, 100);
    rowL("Opacity"); ch |= ImGui::SliderFloat("##op", &m.opacity, 0, 1);
    rowL("Shading Model"); { static const char* SM[] = {"Default Lit", "Subsurface", "Clear Coat", "Cloth", "Two Sided Foliage"}; int cur = m.shadingId();
      if (ImGui::Combo("##sm", &cur, SM, 5)) { m.shading = SM[cur]; ch = true; }
      if (ImGui::IsItemHovered()) ImGui::SetTooltip("How light behaves on it (like Unreal's Shading Model):\nSubsurface: light goes into it and glows through (skin, wax, jade, ice)\nClear Coat: a shiny layer on top (car paint, lacquered wood, carbon)\nCloth: a soft sheen (velvet, cotton, wool)\nTwo Sided Foliage: sunlight through leaves and grass"); }
    if (m.shading == "Subsurface" || m.shading == "Two Sided Foliage") { rowL("Subsurface Color"); ch |= ImGui::ColorEdit3("##ssc", &m.subsurfaceColor.x); }
    if (m.shading == "Clear Coat") { rowL("Clear Coat"); ch |= ImGui::SliderFloat("##cc", &m.clearCoat, 0, 1); rowL("Clear Coat Roughness"); ch |= ImGui::SliderFloat("##ccr", &m.clearCoatRoughness, 0, 1); }
    if (m.shading == "Cloth") { rowL("Fuzz Color"); ch |= ImGui::ColorEdit3("##fz", &m.fuzzColor.x); }
    ImGui::EndTable(); }
  ImGui::EndGroup();
  // pictures: each one multiplies its value above (roughness reads green, metal blue, occlusion red: a packed ORM picture fits all three)
  ImGui::SeparatorText("Textures"); ImGui::BeginGroup();
  if (props("maps", 110)) { auto slot = [&](const char* l, std::string& f, bool srgb, const char* tip) { rowL(l); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip); bool c = textureSlot(l, f, srgb); ch |= c; return c; };
    if (slot("Base Color", m.baseMap, true, "The surface's colours (and see-through parts in its alpha). Multiplies Base Color.") && !m.baseMap.empty() && glm::length(m.color - Material().color) < 1e-3f) m.color = glm::vec3(1);
    slot("Normal", m.normalMap, false, "Bumps and grooves (a blue-purple picture).");
    if (slot("Roughness", m.roughnessMap, false, "Rough (white) or shiny (black): the green channel. Multiplies Roughness.") && !m.roughnessMap.empty()) m.roughness = 1;
    if (slot("Metallic", m.metalMap, false, "Metal (white) or not (black): the blue channel. Multiplies Metallic.") && !m.metalMap.empty()) m.metalness = 1;
    slot("Ambient Occlusion", m.aoMap, false, "Dark creases: the red channel.");
    slot("Height", m.heightMap, false, "How high each point is (white high, black deep): Parallax Occlusion Mapping makes bricks stand out and gaps look deep.");
    if (slot("Emissive", m.emissiveMap, true, "Glowing parts. Multiplies Emissive Color.") && !m.emissiveMap.empty() && glm::length(m.emissive) < 1e-4f) m.emissive = glm::vec3(1);
    if (m.hasMaps()) {
      rowL("Tiling"); ch |= ImGui::DragFloat2("##til", &m.tiling.x, 0.01f, 0.001f, 1000, "%.2f");
      rowL("World Aligned"); ch |= ImGui::Checkbox("##wa", &m.worldAligned); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Lay the pictures on the world (Tiling per metre): they don't stretch when an actor is scaled. For walls, floors, level blocks.");
      if (!m.normalMap.empty()) { rowL("Normal Strength"); ch |= ImGui::SliderFloat("##ns", &m.normalStrength, 0, 4); rowL("DirectX Normal"); ch |= ImGui::Checkbox("##dx", &m.directXNormal); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Normal maps made for DirectX / Unreal have green flipped: tick this if the bumps look upside down."); }
      if (!m.aoMap.empty()) { rowL("AO Strength"); ch |= ImGui::SliderFloat("##aos", &m.aoStrength, 0, 1); }
      if (!m.heightMap.empty()) { rowL("Height Depth"); ch |= ImGui::SliderFloat("##hs", &m.heightScale, 0, 0.2f, "%.3f"); }
      if (!m.baseMap.empty()) { rowL("Masked"); ch |= ImGui::Checkbox("##msk", &m.masked); if (ImGui::IsItemHovered()) ImGui::SetTooltip("Cut out where the picture's alpha is low: leaves, fences, grass. Shadows are cut too.");
        if (m.masked) { rowL("Opacity Clip"); ch |= ImGui::SliderFloat("##cut", &m.cutoff, 0.01f, 0.99f); } } }
    ImGui::EndTable(); }
  ImGui::Spacing(); ImGui::TextDisabled("Drag pictures from the Content Browser (Textures) into the slots. Drag the material onto an actor in the viewport to apply it.");
  ImGui::EndGroup();
  if (ch) touch();
}
}
