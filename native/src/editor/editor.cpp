#include "editor.h"
#include "../water.h"
#include "zipwrite.h"
#include "bp_editor.h"
#include "platform.h"
#include "gl.h"
#include "log.h"
#include "script.h"
#include <TextEditor.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_impl_sdl2.h>
#include <imgui_impl_opengl3.h>
#include <ImGuizmo.h>
#include <nlohmann/json.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cmath>
#include <set>

namespace fs = std::filesystem;
using json = nlohmann::json;
namespace pge {

Editor::Editor(AppWindow& w) : win(w) {}
Editor::~Editor() { cloudShutdown(); if (game) stopPlay(); destroy(navLines); R.freeTarget(vpRT); R.shutdown(); }

bool Editor::init() {
  R.init(); loadPrefs(); prof::setEnabled(true);
  std::error_code ec; fs::create_directories(fs::u8path(projectsDir()), ec);
  logMsg(std::string("Premium Engine 1 - ") + PGE_VERSION + " - OpenGL " + (const char*)glGetString(GL_VERSION));
  lastTick_ = SDL_GetPerformanceCounter(); init_ = true; return true;
}

/* ------------------------------------------------------------------ project */
void Editor::setProject(Project&& p) {
  if (game) stopPlay();
  P = std::move(p); hasProject = true; setAssetRoot(P.path.empty() ? std::string() : fs::u8path(P.path).parent_path().u8string()); filesScanned_ = -1; level = P.level(P.startLevel) ? P.startLevel : P.levels[0].first; sel.clear();
  undo_.clear(); redo_.clear(); stable_ = toJson(P, -1); pending_ = false; dirty = false; tabs.clear(); bpTabs.clear(); materialOpen.clear(); wScripts = wMaterial = wBlueprints = false;
  frameAll(); SDL_SetWindowTitle(win.win, (P.name + " - Premium Engine 1").c_str());
  addRecent(P.path); lastAutosave_ = SDL_GetTicks() / 1000.0; loadBreakpoints();
}
void Editor::newProject(const std::string& templ, const std::string& name, std::string* err) {
  std::string n = sanitizeName(name); fs::path dir = fs::u8path(projectsDir()) / fs::u8path(n), file = dir / fs::u8path(n + ".pge.json");
  if (fs::exists(file)) { if (err) *err = "A project called " + n + " already exists."; return; }
  std::error_code ec; fs::create_directories(dir, ec);
  Project p = makeTemplate(templ, name); std::string e;
  if (!saveProjectFile(p, file.u8string(), &e)) { if (err) *err = e; return; }
  p.path = file.u8string(); setProject(std::move(p)); saveThumbnail(); logMsg("Created project " + P.name + " (" + templ + ") at " + P.path, LogKind::Ok);
}
bool Editor::openProjectFile(const std::string& file) {
  Project p; std::string err;
  if (!loadProjectFile(file, p, &err)) { logMsg("error: could not open " + file + ": " + err, LogKind::Error); notify("Could not open the project: " + err); return false; }
  setProject(std::move(p)); logMsg("Opened " + file, LogKind::Ok); return true;
}
void Editor::closeProject() { if (game) stopPlay(); setAssetRoot(""); hasProject = false; P = Project(); sel.clear(); tabs.clear(); SDL_SetWindowTitle(win.win, "Premium Engine"); }
bool Editor::save() {
  if (!hasProject) return false;
  seqPreviewRestore();   // the Sequencer's preview isn't saved: the actors as they really are
  for (auto& t : tabs) { auto it = P.scripts.find(t.id); std::string txt = t.ed->GetText(); if (it != P.scripts.end() && it->second.code != txt) { it->second.code = txt; t.savedText = txt; touch(); } }
  if (pending_) commit();
  P.updated = nowMs(); std::string err;
  if (P.path.empty()) P.path = (fs::u8path(projectsDir()) / fs::u8path(sanitizeName(P.name)) / fs::u8path(sanitizeName(P.name) + ".pge.json")).u8string();
  std::error_code ec; fs::create_directories(fs::u8path(P.path).parent_path(), ec); setAssetRoot(fs::u8path(P.path).parent_path().u8string());
  const bool split = cloudLinked() || isSplitProject(P.path);   // team projects: one file per actor (see saveProjectSplit)
  if (!(split ? saveProjectSplit(P, P.path, &err) : saveProjectFile(P, P.path, &err))) { logMsg("error: save failed: " + err, LogKind::Error); notify("Save failed: " + err); return false; }
  dirty = false; saveThumbnail(); logMsg("Saved " + P.path, LogKind::Ok); notify("Saved"); lastAutosave_ = SDL_GetTicks() / 1000.0; return true;
}
void Editor::saveThumbnail() {
  if (!hasProject || P.path.empty()) return;
  static RenderTarget rt; const int w = 480, h = 270; R.resizeTarget(rt, w, h);
  bool icons = showIcons, grid = showGrid; std::string s = sel; showIcons = false; showGrid = false; sel.clear();
  Frame f; Camera c; buildFrame(f, c, (float)w / h); showIcons = icons; showGrid = grid; sel = s;
  R.render(f, c, w, h, &rt);
  fs::path dir = fs::u8path(P.path).parent_path() / "Saved"; std::error_code ec; fs::create_directories(dir, ec);
  readPixelsBMP((dir / "thumbnail.bmp").u8string(), rt.fbo, w, h);
}
Level& Editor::L() { Level* l = P.level(level); if (!l) { level = P.levels[0].first; l = &P.levels[0].second; } return *l; }
Actor* Editor::actor(const std::string& id) { if (id.empty() || !hasProject) return nullptr; for (auto& a : L().actors) if (a.id == id) return &a; return nullptr; }
std::string Editor::uniqueName(const std::string& base) {
  auto taken = [&](const std::string& n) { for (auto& a : L().actors) if (a.name == n) return true; return false; };
  if (!taken(base)) return base; std::string b = base; while (!b.empty() && std::isdigit((unsigned char)b.back())) b.pop_back(); if (!b.empty() && b.back() == '_') b.pop_back();
  for (int i = 2;; i++) { std::string n = b + "_" + std::to_string(i); if (!taken(n)) return n; }
}

/* ------------------------------------------------------------------ undo */
void Editor::touch() { pending_ = true; dirty = true; }
void Editor::commit() { undo_.push_back(stable_); while (undo_.size() > 200) undo_.pop_front(); redo_.clear(); stable_ = toJson(P, -1); pending_ = false; cloudAfterCommit(); }
static void restoreInto(Project& P, const std::string& j) { std::string path = P.path; Project q; if (fromJson(j, q)) { P = std::move(q); P.path = path; } }
void Editor::undo() {
  if (pending_) commit(); if (undo_.empty()) return;
  redo_.push_back(stable_); stable_ = undo_.back(); undo_.pop_back(); restoreInto(P, stable_); if (!P.level(level)) level = P.levels[0].first; if (!actor(sel)) sel.clear(); dirty = true;
}
void Editor::redo() {
  if (redo_.empty()) return; undo_.push_back(stable_); stable_ = redo_.back(); redo_.pop_back(); restoreInto(P, stable_); if (!P.level(level)) level = P.levels[0].first; if (!actor(sel)) sel.clear(); dirty = true;
}

/* ------------------------------------------------------------------ actors */
glm::mat4 Editor::worldOf(const Actor& a) {
  glm::mat4 m = trsMatrix(a.p, glm::radians(a.r), a.s); int guard = 0;
  for (Actor* p = actor(a.parent); p && guard < 64; p = actor(p->parent), guard++) m = trsMatrix(p->p, glm::radians(p->r), p->s) * m;
  return m;
}
glm::vec3 Editor::dropPoint(float mx, float my) {
  // ray from the camera through the mouse onto the ground plane (y = 0), else 6 m in front
  Frame f; Camera c; buildFrame(f, c, vpW / std::max(vpH, 1.f));
  float nx = (mx - vpX) / vpW * 2 - 1, ny = 1 - (my - vpY) / vpH * 2; glm::mat4 inv = glm::inverse(c.proj * c.view);
  glm::vec4 a = inv * glm::vec4(nx, ny, -1, 1), b = inv * glm::vec4(nx, ny, 1, 1); glm::vec3 o = glm::vec3(a) / a.w, d = glm::normalize(glm::vec3(b) / b.w - o);
  if (view == View::Perspective && d.y < -0.01f) { float t = -o.y / d.y; if (t > 0 && t < 400) return o + d * t; }
  if (view != View::Perspective) { glm::vec3 p = o; if (view == View::Top) p.y = 0; else if (view == View::Front) p.z = 0; else p.x = 0; return p; }
  return o + d * 6.f;
}
Actor& Editor::addActor(const std::string& type0, const std::string& mesh, const glm::vec3* at) {
  // ready-made actors: a car (a body on 4 wheels), a box that falls and can be pushed
  if (type0 == "DestructibleWall") { Actor& a = addActor("StaticMesh", "Cube", at); a.name = uniqueName("Wall"); a.s = {4, 3, 0.3f}; a.p.y = std::max(a.p.y, 1.5f); a.destructible.enabled = true; a.destructible.pieces = 16; a.destructible.health = 40; touch(); return a; }
  if (type0 == "Vehicle" || type0 == "PhysicsBox") { Actor& a = addActor("StaticMesh", "Cube", at);
    if (type0 == "Vehicle") { a.name = uniqueName("Car"); a.s = {1.9f, 0.75f, 4.2f}; a.p.y = std::max(a.p.y, 1.1f); a.physics.simulate = true; a.physics.mass = 1300; a.vehicle.enabled = true;
      if (!P.materials.count("M_CarPaint")) { Material m; m.name = "M_CarPaint"; m.color = {0.75f, 0.08f, 0.06f}; m.metalness = 0.6f; m.roughness = 0.25f; P.materials["M_CarPaint"] = m; }
      if (!P.materials.count("M_Tire")) { Material m; m.name = "M_Tire"; m.color = glm::vec3(0.06f); m.roughness = 0.9f; P.materials["M_Tire"] = m; }
      a.material = "M_CarPaint"; Actor cab = newActor("StaticMesh", uniqueName("Cabin")); cab.mesh = "Cube"; cab.parent = a.id; cab.p = {0, 0.95f, 0.08f}; cab.s = {0.92f, 0.9f, 0.5f}; cab.material = "M_CarPaint";
      std::string id = a.id; L().actors.push_back(cab); sel = id; touch(); return *actor(id); }
    a.name = uniqueName("PhysicsBox"); a.physics.simulate = true; a.physics.mass = 20; touch(); return a; }
  const std::string& type = type0;
  Actor a = newActor(type, type == "StaticMesh" ? mesh : actorTypeLabel(type)); if (type == "StaticMesh") a.mesh = mesh.empty() ? "Cube" : mesh;
  bool isModel = type == "StaticMesh" && isModelFile(a.mesh); if (isModel) a.material.clear();   // a model keeps its own materials
  a.name = uniqueName(type == "StaticMesh" ? (isModel ? fs::u8path(a.mesh).stem().u8string() : a.mesh) : type);
  if (at) a.p = *at;
  else { glm::vec3 f(-std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), -std::cos(camYaw) * std::cos(camPitch)); a.p = view == View::Perspective ? camPos + f * 6.f : orthoCenter; }
  if (isModel) { const MeshData& md = meshShape(a.mesh); a.p.y = std::max(a.p.y, -md.bmin.y * a.s.y); }   // stands on the ground
  else if (type == "StaticMesh" && a.mesh != "Plane") a.p.y = std::max(a.p.y, 0.5f * a.s.y);
  if (type == "DirectionalLight") a.r = {-50, 35, 0};
  if (type == "ParticleSystem") {   // mesh = which system: one of the project, or a ready made one (added to the project)
    std::string sys = mesh.empty() ? "NS_Fire" : mesh; if (!P.vfx.count(sys)) { std::string pre = sys.rfind("NS_", 0) == 0 ? sys.substr(3) : sys; bool known = false; for (auto& p : vfxPresets()) known |= p == pre;
      if (P.vfx.count("NS_" + pre)) sys = "NS_" + pre; else sys = newVfx(known ? pre : "Fire"); }
    a.particles.system = sys; a.name = uniqueName(sys.rfind("NS_", 0) == 0 ? sys.substr(3) : sys); }
  if (type == "Landscape") { a.p = glm::vec3(0); landTool = 0;   // ready to sculpt; its 4 layers get the project's grass, rock, dirt and sand (made if missing)
    const char* names[4] = {"M_Grass", "M_Rock", "M_Dirt", "M_Sand"}; const glm::vec3 cols[4] = {{0.32f, 0.5f, 0.22f}, {0.48f, 0.47f, 0.45f}, {0.45f, 0.34f, 0.24f}, {0.82f, 0.74f, 0.55f}};
    for (int k = 0; k < 4; k++) { if (!P.materials.count(names[k])) { Material m; m.name = names[k]; m.color = cols[k]; m.roughness = k == 1 ? 0.75f : 0.92f; P.materials[names[k]] = m; } a.land->layer[k] = names[k]; } }
  if (snapT) a.p = glm::round(a.p / snapTv) * snapTv;
  L().actors.push_back(a); sel = a.id; touch(); logMsg("Placed " + a.name);
  return L().actors.back();
}
void Editor::deleteSelected() {
  Actor* a = actor(sel); if (!a) return; std::string name = a->name, id = sel;
  std::function<void(const std::string&)> del = [&](const std::string& x) {
    std::vector<std::string> kids; for (auto& c : L().actors) if (c.parent == x) kids.push_back(c.id);
    for (auto& k : kids) del(k);
    auto& v = L().actors; v.erase(std::remove_if(v.begin(), v.end(), [&](const Actor& q) { return q.id == x; }), v.end()); };
  del(id); sel.clear(); touch(); logMsg("Deleted " + name);
}
static json actorTreeJson(Editor& E, const Actor& root) {
  json arr = json::array(); std::function<void(const Actor&)> add = [&](const Actor& a) {
    Level tmp; tmp.actors.push_back(a); json one = json::parse(levelToJson(tmp))["actors"][0]; arr.push_back(one);
    for (auto& c : E.L().actors) if (c.parent == a.id) add(c); };
  add(root); return arr;
}
static void pasteTree(Editor& E, const json& arr, const glm::vec3& offset) {
  Level tmp; try { tmp.actors.clear(); json lj = {{"actors", arr}}; levelFromJson(lj.dump(), tmp); } catch (...) { return; }
  if (tmp.actors.empty()) return; std::map<std::string, std::string> ids;
  for (auto& a : tmp.actors) ids[a.id] = newId("a");
  std::string first;
  for (size_t i = 0; i < tmp.actors.size(); i++) { Actor a = tmp.actors[i]; a.id = ids[a.id];
    if (!a.parent.empty() && ids.count(a.parent)) a.parent = ids[a.parent]; else if (i == 0) { a.parent = E.actor(a.parent) ? a.parent : ""; a.p += offset; }
    a.name = E.uniqueName(a.name); if (i == 0) first = a.id; E.L().actors.push_back(a); }
  E.sel = first; E.touch();
}
void Editor::duplicateSelected() { Actor* a = actor(sel); if (!a) return; json t = actorTreeJson(*this, *a); pasteTree(*this, t, glm::vec3(snapT ? std::max(snapTv, 0.5f) : 0.5f, 0, 0)); logMsg("Duplicated"); }
void Editor::copySelected() { Actor* a = actor(sel); if (!a) return; clip_ = actorTreeJson(*this, *a).dump(); SDL_SetClipboardText(("PGE_ACTORS:" + clip_).c_str()); }
void Editor::paste() {
  std::string c = clip_; if (char* t = SDL_GetClipboardText()) { std::string s = t; SDL_free(t); if (s.rfind("PGE_ACTORS:", 0) == 0) c = s.substr(11); }
  if (c.empty()) return; try { pasteTree(*this, json::parse(c), glm::vec3(0.5f, 0, 0.5f)); logMsg("Pasted"); } catch (...) {}
}
void Editor::focusSelected() {
  Actor* a = actor(sel); if (!a) return; glm::mat4 W = worldOf(*a); glm::vec3 c(W[3]);
  float r = std::max({glm::length(glm::vec3(W[0])), glm::length(glm::vec3(W[1])), glm::length(glm::vec3(W[2])), 1.f});
  glm::vec3 f(-std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), -std::cos(camYaw) * std::cos(camPitch)); camPos = c - f * (r * 2.2f + 2.f); orthoCenter = c;
}
void Editor::frameAll() {
  if (!hasProject) return; glm::vec3 mn(1e9f), mx(-1e9f); int n = 0;
  for (auto& a : L().actors) { if (a.type == "DirectionalLight") continue; glm::vec3 p(worldOf(a)[3]); if (a.type == "StaticMesh" && glm::length(a.s) > 40) continue; mn = glm::min(mn, p); mx = glm::max(mx, p); n++; }
  if (!n) { mn = glm::vec3(-5); mx = glm::vec3(5); }
  glm::vec3 c = (mn + mx) * 0.5f; float r = std::max(glm::length(mx - mn) * 0.5f, 4.f);
  camYaw = 0.6f; camPitch = -0.45f; glm::vec3 f(-std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), -std::cos(camYaw) * std::cos(camPitch));
  camPos = c - f * (r * 1.6f + 3.f); orthoCenter = c; orthoZoom = r * 1.3f;
}
// Show > Navigation (P): the floors AI can walk on, made like the game makes them (from the still meshes with collision), green
void Editor::navShow(Frame& f) {
  double t = SDL_GetTicks() / 1000.0;
  if (t - navAt_ > 0.5) { navAt_ = t; std::string lj = levelToJson(L()); size_t key = std::hash<std::string>()(lj) ^ std::hash<std::string>()(assetRoot());
    if (key != navKey_) { navKey_ = key; Physics ph; ph.init(-9.81f); glm::vec3 mn(1e9f), mx(-1e9f); int n = 0;
      for (auto& a : L().actors) { if (a.type != "StaticMesh" || !a.physics.collision || a.physics.simulate || !a.visible) continue;
        glm::mat4 W = worldOf(a); glm::vec3 pos(W[3]), sc(glm::length(glm::vec3(W[0])), glm::length(glm::vec3(W[1])), glm::length(glm::vec3(W[2])));
        glm::quat q = glm::quat_cast(glm::mat3(glm::vec3(W[0]) / std::max(sc.x, 1e-6f), glm::vec3(W[1]) / std::max(sc.y, 1e-6f), glm::vec3(W[2]) / std::max(sc.z, 1e-6f)));
        ph.addMesh(a.mesh, sc, pos, glm::normalize(q), Motion::Static, 1, 0); const MeshData& md = meshShape(a.mesh);
        for (int k = 0; k < 8; k++) { glm::vec3 w = W * glm::vec4((k & 1) ? md.bmax.x : md.bmin.x, (k & 2) ? md.bmax.y : md.bmin.y, (k & 4) ? md.bmax.z : md.bmin.z, 1); mn = glm::min(mn, w); mx = glm::max(mx, w); } n++; }
      navPreview.clear(); if (n) { ph.optimize(); navPreview.build(ph, glm::max(mn, glm::vec3(-2000)), glm::min(mx, glm::vec3(2000)), L().world.nav); }
      ph.shutdown(); destroy(navLines); std::vector<glm::vec3> L2; navPreview.lines(L2); if (!L2.empty()) navLines = uploadLines(L2);
      logMsg("Navigation: " + std::to_string(navPreview.walkable()) + " walkable cells"); } }
  if (navLines.vao) { LineItem l; l.mesh = &navLines; l.color = glm::vec4(0.2f, 0.95f, 0.35f, 0.55f); f.lines.push_back(l); }
}
// the brush on the selected Landscape: a circle on its surface under the mouse; held left button sculpts or paints (one undo step a stroke)
bool Editor::landscapeBrush(const Camera& C, ImVec2 pos, ImVec2 size, ImDrawList* dl) {
  Actor* a = actor(sel); if (!a || a->type != "Landscape" || !a->land || landTool < 0) { landDown = false; return false; }
  ImVec2 m = ImGui::GetMousePos(); bool in = m.x >= pos.x && m.y >= pos.y && m.x < pos.x + size.x && m.y < pos.y + size.y;
  glm::mat4 W = worldOf(*a), IW = glm::inverse(W), VP = C.proj * C.view, IVP = glm::inverse(VP);
  float nx = (m.x - pos.x) / size.x * 2 - 1, ny = 1 - (m.y - pos.y) / size.y * 2; glm::vec4 p0 = IVP * glm::vec4(nx, ny, -1, 1), p1 = IVP * glm::vec4(nx, ny, 1, 1);
  glm::vec3 o = glm::vec3(p0) / p0.w, e = glm::vec3(p1) / p1.w; glm::vec3 lo = glm::vec3(IW * glm::vec4(o, 1)), le = glm::vec3(IW * glm::vec4(e, 1)), ld = glm::normalize(le - lo);
  float t = 0; bool hit = in && a->land->raycast(lo, ld, std::min(glm::length(le - lo), 3000.f), t);
  if (!hit) { if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && landDown) { landDown = false; touch(); } return landDown; }
  glm::vec3 hp = lo + ld * t; Landscape& L = *a->land;
  // the circle, on the ground
  std::vector<ImVec2> pts; for (int k = 0; k <= 48; k++) { float ang = k / 48.f * 6.2831853f; float x = hp.x + std::cos(ang) * landRadius, z = hp.z + std::sin(ang) * landRadius;
    glm::vec4 c = VP * W * glm::vec4(x, L.heightAt(x, z) + 0.05f, z, 1); if (c.w <= 0) continue; pts.push_back({pos.x + (c.x / c.w * 0.5f + 0.5f) * size.x, pos.y + (0.5f - c.y / c.w * 0.5f) * size.y}); }
  ImU32 col = landTool == Landscape::Paint ? IM_COL32(120, 220, 255, 230) : landTool == Landscape::Lower ? IM_COL32(255, 140, 90, 230) : IM_COL32(255, 220, 90, 230);
  if (pts.size() > 2) dl->AddPolyline(pts.data(), (int)pts.size(), col, 0, 2.f);
  bool alt = ImGui::GetIO().KeyAlt; bool hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);
  if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !alt) { landDown = true; landFlat = L.heightAt(hp.x, hp.z); }
  if (landDown && ImGui::IsMouseDown(ImGuiMouseButton_Left)) { Landscape::Tool tl = (Landscape::Tool)landTool; if (ImGui::GetIO().KeyShift && tl == Landscape::Raise) tl = Landscape::Lower;   // Shift: the other way, like Unreal
    L.brush(tl, hp.x, hp.z, landRadius, landStrength, std::min(dt_, 0.05f), landLayer, landFlat); dirty = true; }
  if (landDown && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) { landDown = false; touch(); }
  return true;
}
// the first surface on a line: landscapes (their heights) and meshes with collision (their triangles)
bool Editor::raySurface(const glm::vec3& o, const glm::vec3& d, float maxT, glm::vec3& hit, glm::vec3& nrm) const {
  float best = maxT; bool any = false;
  for (auto& a : const_cast<Editor*>(this)->L().actors) {
    glm::mat4 W = const_cast<Editor*>(this)->worldOf(a), IW = glm::inverse(W); glm::vec3 lo = glm::vec3(IW * glm::vec4(o, 1)), le = glm::vec3(IW * glm::vec4(o + d * best, 1)); glm::vec3 ld = le - lo; float L = glm::length(ld); if (L < 1e-6f) continue; ld /= L;
    if (a.type == "Landscape" && a.land) { float t = 0; if (a.land->raycast(lo, ld, L, t)) { glm::vec3 lp = lo + ld * t, w = glm::vec3(W * glm::vec4(lp, 1)); float dist = glm::length(w - o);
        if (dist < best) { best = dist; hit = w; nrm = glm::normalize(glm::mat3(glm::transpose(IW)) * a.land->normalAt(lp.x, lp.z)); any = true; } } continue; }
    if (a.type != "StaticMesh" || !a.physics.collision || a.physics.simulate || a.vehicle.enabled) continue;   /* not on things that move */
    { bool moves = false; std::string up = a.parent; for (int d = 0; d < 32 && !up.empty() && !moves; d++) { const Actor* pa = const_cast<Editor*>(this)->actor(up); if (!pa) break; moves = pa->physics.simulate || pa->vehicle.enabled; up = pa->parent; } if (moves) continue; } const MeshData& m = meshShape(a.mesh); if (m.v.empty()) continue;
    // the box first
    glm::vec3 inv = 1.f / (ld + glm::vec3(1e-9f)), t0 = (m.bmin - lo) * inv, t1 = (m.bmax - lo) * inv; glm::vec3 tn = glm::min(t0, t1), tf = glm::max(t0, t1);
    float tin = std::max({tn.x, tn.y, tn.z, 0.f}), tout = std::min({tf.x, tf.y, tf.z, L}); if (tin > tout) continue;
    float bt = L; glm::vec3 bn(0, 1, 0); bool h = false; auto tri = [&](const glm::vec3& A, const glm::vec3& B, const glm::vec3& C) {
      glm::vec3 e1 = B - A, e2 = C - A, p = glm::cross(ld, e2); float det = glm::dot(e1, p); if (std::abs(det) < 1e-9f) return; float f = 1 / det; glm::vec3 s = lo - A; float u = f * glm::dot(s, p); if (u < 0 || u > 1) return;
      glm::vec3 q = glm::cross(s, e1); float v = f * glm::dot(ld, q); if (v < 0 || u + v > 1) return; float t = f * glm::dot(e2, q); if (t > 1e-5f && t < bt) { bt = t; bn = glm::normalize(glm::cross(e1, e2)); h = true; } };
    if (!m.i.empty()) for (size_t k = 0; k + 2 < m.i.size(); k += 3) tri(m.v[m.i[k]].p, m.v[m.i[k + 1]].p, m.v[m.i[k + 2]].p); else for (size_t k = 0; k + 2 < m.v.size(); k += 3) tri(m.v[k].p, m.v[k + 1].p, m.v[k + 2].p);
    if (!h) continue; glm::vec3 w = glm::vec3(W * glm::vec4(lo + ld * bt, 1)); float dist = glm::length(w - o);
    if (dist < best) { best = dist; hit = w; glm::vec3 n = glm::normalize(glm::mat3(glm::transpose(IW)) * bn); if (glm::dot(n, d) > 0) n = -n; nrm = n; any = true; } }
  return any;
}
// painting foliage with the selected Foliage actor: a circle on the ground under the mouse, held left button paints (Shift erases)
bool Editor::foliageBrush(const Camera& C, ImVec2 pos, ImVec2 size, ImDrawList* dl) {
  Actor* a = actor(sel); if (!a || a->type != "Foliage" || !a->fol || folTool < 0) { folDown = false; return false; }
  ImVec2 m = ImGui::GetMousePos(); bool in = m.x >= pos.x && m.y >= pos.y && m.x < pos.x + size.x && m.y < pos.y + size.y;
  glm::mat4 VP = C.proj * C.view, IVP = glm::inverse(VP); float nx = (m.x - pos.x) / size.x * 2 - 1, ny = 1 - (m.y - pos.y) / size.y * 2;
  glm::vec4 p0 = IVP * glm::vec4(nx, ny, -1, 1), p1 = IVP * glm::vec4(nx, ny, 1, 1); glm::vec3 o = glm::vec3(p0) / p0.w, e = glm::vec3(p1) / p1.w;
  glm::vec3 hp, hn; bool hit = in && raySurface(o, glm::normalize(e - o), std::min(glm::length(e - o), 3000.f), hp, hn);
  if (!hit) { if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && folDown) { folDown = false; touch(); } return folDown; }
  std::vector<ImVec2> pts; for (int k = 0; k <= 40; k++) { float ang = k / 40.f * 6.2831853f; glm::vec4 c = VP * glm::vec4(hp.x + std::cos(ang) * folRadius, hp.y + 0.05f, hp.z + std::sin(ang) * folRadius, 1);
    if (c.w > 0) pts.push_back({pos.x + (c.x / c.w * 0.5f + 0.5f) * size.x, pos.y + (0.5f - c.y / c.w * 0.5f) * size.y}); }
  bool erase = folTool == 1 || ImGui::GetIO().KeyShift; if (pts.size() > 2) dl->AddPolyline(pts.data(), (int)pts.size(), erase ? IM_COL32(255, 120, 90, 230) : IM_COL32(120, 255, 140, 230), 0, 2.f);
  bool alt = ImGui::GetIO().KeyAlt; if (ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !alt) folDown = true;
  if (folDown && ImGui::IsMouseDown(ImGuiMouseButton_Left)) { static uint32_t seed = 12345;
    if (erase) a->fol->erase(folType, hp, folRadius);
    else a->fol->paint(folType, hp, folRadius, std::min(dt_, 0.05f), [&](float px, float pz, glm::vec3& p, glm::vec3& nr) { return raySurface({px, hp.y + 50, pz}, {0, -1, 0}, 120, p, nr); }, foliageRand(seed));
    dirty = true; }
  if (folDown && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) { folDown = false; touch(); }
  return true;
}
void Editor::snapToFloor() {
  Actor* a = actor(sel); if (!a) return; glm::mat4 W = worldOf(*a);
  float bottom = 0; if (a->type == "StaticMesh") { const MeshData& m = meshShape(a->mesh); float mn = 1e9f; for (auto& v : m.v) mn = std::min(mn, (W * glm::vec4(v.p, 1)).y); bottom = mn - W[3].y; }
  // highest surface below: other meshes' tops under the actor's x/z, else y = 0
  glm::vec3 c(W[3]); float floorY = 0;
  for (auto& o : L().actors) { if (o.id == a->id || o.type != "StaticMesh") continue; glm::mat4 OW = worldOf(o); const MeshData& m = meshShape(o.mesh); glm::vec3 mn(1e9f), mx(-1e9f);
    for (int k = 0; k < 8; k++) { glm::vec3 w = OW * glm::vec4((k & 1) ? m.bmax.x : m.bmin.x, (k & 2) ? m.bmax.y : m.bmin.y, (k & 4) ? m.bmax.z : m.bmin.z, 1); mn = glm::min(mn, w); mx = glm::max(mx, w); }
    if (c.x >= mn.x && c.x <= mx.x && c.z >= mn.z && c.z <= mx.z && mx.y <= c.y + bottom + 0.01f && mx.y > floorY) floorY = mx.y; }
  float dy = floorY - (c.y + bottom); a->p.y += dy; touch();
}
void Editor::attach(const std::string& child, const std::string& parent) {
  Actor* c = actor(child); if (!c || child == parent) return;
  for (Actor* p = actor(parent); p; p = actor(p->parent)) if (p->id == child) { notify("Can't attach an actor to its own child"); return; }
  glm::mat4 W = worldOf(*c), PW = parent.empty() ? glm::mat4(1) : worldOf(*actor(parent)); glm::mat4 local = glm::inverse(PW) * W;
  glm::vec3 p(local[3]), s(glm::length(glm::vec3(local[0])), glm::length(glm::vec3(local[1])), glm::length(glm::vec3(local[2])));
  glm::mat3 R(glm::vec3(local[0]) / s.x, glm::vec3(local[1]) / s.y, glm::vec3(local[2]) / s.z);
  c->parent = parent; c->p = p; c->r = glm::degrees(eulerYXZ(glm::quat_cast(R))); c->s = s; touch();
  logMsg(parent.empty() ? "Detached " + c->name : "Attached " + c->name + " to " + actor(parent)->name);
}

/* ------------------------------------------------------------------ levels, scripts, materials */
void Editor::openLevel(const std::string& n) { if (!P.level(n)) return; if (playing) stopPlay(); level = n; sel.clear(); frameAll(); logMsg("Opened level " + n); }
void Editor::newLevel(const std::string& name, bool templ) {
  std::string n = sanitizeName(name); if (P.level(n)) { notify("A level called " + n + " already exists"); return; }
  Level l; if (templ) { Project t = makeTemplate("Blank", "x"); l = t.levels[0].second; } else { Actor s = newActor("DirectionalLight", "Sun"); s.r = {-50, 35, 0}; s.p = {0, 10, 0}; l.actors.push_back(s); Actor ps = newActor("PlayerStart", "PlayerStart"); ps.p = {0, 1, 0}; l.actors.push_back(ps); }
  P.levels.push_back({n, l}); touch(); openLevel(n);
}
std::string Editor::newScript(const std::string& name) {
  std::string id = sanitizeName(name.rfind("SC_", 0) == 0 ? name : "SC_" + name); std::string b = id; for (int i = 2; P.scripts.count(id); i++) id = b + "_" + std::to_string(i);
  P.scripts[id] = {id, SCRIPT_TEMPLATE}; touch(); logMsg("Created script " + id); return id;
}
std::string Editor::newMaterial(const std::string& name) {
  std::string id = sanitizeName(name.rfind("M_", 0) == 0 ? name : "M_" + name); std::string b = id; for (int i = 2; P.materials.count(id); i++) id = b + "_" + std::to_string(i);
  Material m; m.name = id; P.materials[id] = m; touch(); logMsg("Created material " + id); return id;
}
void Editor::openScript(const std::string& id) {
  if (!P.scripts.count(id)) return; if (P.scripts[id].blueprint()) { openBlueprint(id); return; }   // a Blueprint opens in the Blueprint Editor
  wScripts = true;
  for (auto& t : tabs) if (t.id == id) { t.focus = true; return; }
  ScriptTab t; t.id = id; t.ed.reset(new TextEditor()); t.ed->SetLanguageDefinition(TextEditor::LanguageDefinitionId::JavaScript); t.ed->SetPalette(TextEditor::PaletteId::Dark);
  t.ed->SetTabSize(2); t.ed->SetShowWhitespacesEnabled(false); t.ed->SetText(P.scripts[id].code); t.savedText = t.ed->GetText(); t.focus = true; tabs.push_back(std::move(t));
}
void Editor::compileScripts(bool quiet) {
  for (auto& t : tabs) { auto it = P.scripts.find(t.id); if (it == P.scripts.end()) continue; std::string txt = t.ed->GetText(); if (it->second.code != txt) { it->second.code = txt; touch(); } t.savedText = txt; }
  int bad = 0;
  for (auto& [id, s] : P.scripts) if (s.blueprint() && !compileBlueprint(id, true)) bad++;   // Blueprints: the graph → its code
  for (auto& [id, s] : P.scripts) {
    std::string e = ScriptHost::check(s.code);
    for (auto& t : tabs) if (t.id == id) { t.error = e; t.errorLine = 0; auto p = e.find("(line "); if (p != std::string::npos) t.errorLine = std::atoi(e.c_str() + p + 6); }
    if (!e.empty()) { bad++; logMsg("error: " + s.name + ": " + e, LogKind::Error); }
  }
  if (!quiet || bad) logMsg(bad ? "Compile: " + std::to_string(bad) + " script(s) have errors" : "Compile: " + std::to_string(P.scripts.size()) + " script(s) OK", bad ? LogKind::Error : LogKind::Ok);
  if (bad) { wLog = true; focusLog = true; }
}
void Editor::runMapCheck() {
  mapCheck.clear(); int errs = 0, warns = 0;
  for (auto& [ln, lv] : P.levels) {
    bool ps = false; std::set<std::string> ids; for (auto& a : lv.actors) ids.insert(a.id);
    for (auto& a : lv.actors) {
      if (a.type == "PlayerStart") ps = true;
      if (a.type == "StaticMesh" && !(a.material.empty() && isModelFile(a.mesh)) && !P.materials.count(a.material)) { mapCheck.push_back("warning: " + ln + ": " + a.name + " uses a missing material " + a.material); warns++; }
      if (a.type == "StaticMesh" && isModelFile(a.mesh)) { ModelRef m = model(a.mesh);   // a model the game can't load is an error: it would be a pink box
        if (!m || !m->ok()) { mapCheck.push_back("error: " + ln + ": " + a.name + ": model " + a.mesh + ": " + (m ? m->error : "missing")); errs++; }
        else if (!a.anim.empty() && m->anim(a.anim) < 0) { mapCheck.push_back("warning: " + ln + ": " + a.name + ": the model has no animation " + a.anim); warns++; } }
      if (!a.script.empty() && !P.scripts.count(a.script)) { mapCheck.push_back("error: " + ln + ": " + a.name + " uses a missing script " + a.script); errs++; }
      if (!a.parent.empty() && !ids.count(a.parent)) { mapCheck.push_back("warning: " + ln + ": " + a.name + " is attached to an actor that doesn't exist"); warns++; }
      if (a.type == "StaticMesh" && a.physics.simulate && a.p.y < lv.world.killZ) { mapCheck.push_back("warning: " + ln + ": " + a.name + " starts below Kill Z"); warns++; }
    }
    if (!ps && lv.world.gameMode != "Spectator") { mapCheck.push_back("warning: " + ln + ": no Player Start, the player will start at (0, 2, 5)"); warns++; }
  }
  for (auto& [id, m] : P.materials) for (const std::string* f : {&m.baseMap, &m.normalMap, &m.roughnessMap, &m.metalMap, &m.aoMap, &m.emissiveMap}) {
    if (f->empty()) continue; const Texture* t = texture(*f, f == &m.baseMap || f == &m.emissiveMap); if (t && !t->error.empty()) { mapCheck.push_back("error: material " + id + ": " + t->error); errs++; } }
  for (auto& [id, s] : P.scripts) { std::string e = ScriptHost::check(s.code); if (!e.empty()) { mapCheck.push_back("error: script " + s.name + ": " + e); errs++; } }
  for (auto& [id, s] : P.scripts) if (s.blueprint()) { std::vector<BpMessage> m; bpCompile(bpFromJson(s.graph), id, m); Blueprint g = bpFromJson(s.graph);
    for (auto& x : m) { const BpNode* n = g.node(x.node); const BpNodeDef* d = n ? bpDef(n->type) : nullptr;
      mapCheck.push_back(std::string(x.error ? "error: " : "warning: ") + "Blueprint " + id + ": " + (d ? d->en + ": " : "") + x.text); (x.error ? errs : warns)++; } }
  mapCheck.insert(mapCheck.begin(), "Map check: " + std::to_string(errs) + " error(s), " + std::to_string(warns) + " warning(s)");
  for (auto& m : mapCheck) logMsg(m); wMapCheck = true;
}
// the console version has a size limit (the whole game folder); the PC version has none
static const uintmax_t CONSOLE_LIMIT_MB = 2048;
void Editor::packageProject(bool console, std::string target) {
  compileScripts(true); runMapCheck(); wMapCheck = false;
  packageOk = false; packageDir.clear(); packageZip.clear();
  for (auto& m : mapCheck) if (m.rfind("error", 0) == 0) { packageResult = "Packaging stopped: fix the errors in the Output Log first.\n\n" + m; wPackage = true; wLog = true; return; }
  if (target.empty() || console) target = hostPlatform();
  // the game player program for that system: this editor's own, or the one shipped for it in players/<system>
  bool host = target == hostPlatform(); std::string psuf = target == "Windows" ? ".exe" : "";
  std::string lower = target; for (char& ch : lower) ch = (char)std::tolower((unsigned char)ch);
  fs::path player = host ? fs::u8path(exeDir()) / fs::u8path("PremiumEnginePlayer" + exeSuffix()) : fs::u8path(exeDir()) / "players" / lower / fs::u8path("PremiumEnginePlayer" + psuf);
  std::string name = sanitizeName(P.name); fs::path folder = fs::u8path(buildsDir()) / fs::u8path(name) / (console ? "Console" : target);
  std::error_code ec;
  if (!fs::exists(player)) { packageResult = "The game player program for " + target + " is missing next to the editor:\n" + player.u8string() + "\n\nDownload the full Premium Engine again (it has the players for Windows, Linux and macOS)."; wPackage = true; return; }
  fs::remove_all(folder, ec); fs::create_directories(folder, ec);
  // where the game's files go: next to the program; on a Mac inside the app (Name.app/Contents/Resources, the program in Contents/MacOS)
  bool mac = target == "macOS" && !console; fs::path out = mac ? folder / fs::u8path(P.name + ".app") / "Contents" / "Resources" : folder;
  fs::path exe = mac ? folder / fs::u8path(P.name + ".app") / "Contents" / "MacOS" / fs::u8path(name) : folder / fs::u8path(name + psuf);
  fs::create_directories(out, ec); fs::create_directories(exe.parent_path(), ec);
  fs::copy_file(player, exe, fs::copy_options::overwrite_existing, ec);
  if (ec) { packageResult = "Could not copy the game program: " + ec.message(); wPackage = true; return; }
  fs::copy(fs::u8path(exeDir()) / "assets", out / "assets", fs::copy_options::recursive | fs::copy_options::overwrite_existing, ec);
  if (mac) { std::ofstream pl(folder / fs::u8path(P.name + ".app") / "Contents" / "Info.plist"); std::string bid = "games.premium."; for (char ch : name) bid += std::isalnum((unsigned char)ch) ? (char)std::tolower((unsigned char)ch) : '-';
    pl << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n<plist version=\"1.0\"><dict>\n"
       << "<key>CFBundleExecutable</key><string>" << name << "</string>\n<key>CFBundleIdentifier</key><string>" << bid << "</string>\n<key>CFBundleName</key><string>" << P.name << "</string>\n"
       << "<key>CFBundlePackageType</key><string>APPL</string>\n<key>CFBundleShortVersionString</key><string>1.0</string>\n<key>CFBundleVersion</key><string>1</string>\n"
       << "<key>LSMinimumSystemVersion</key><string>11.0</string>\n<key>NSHighResolutionCapable</key><true/>\n<key>LSApplicationCategoryType</key><string>public.app-category.games</string>\n</dict></plist>\n"; }
  if (target == "Linux" && !console) { std::ofstream sh(folder / fs::u8path(name + ".sh")); sh << "#!/bin/sh\n# starts " << P.name << " (double-click, or: sh \"" << name << ".sh\")\ncd \"$(dirname \"$0\")\"\nchmod +x \"./" << name << "\" 2>/dev/null\nexec \"./" << name << "\" \"$@\"\n"; }
  // the game's own files next to its project (textures, sounds, fonts, models, data): the packaged game finds them the same way
  int own = 0;
  if (!P.path.empty()) { fs::path root = fs::u8path(P.path).parent_path(), builds = fs::u8path(buildsDir());
    static const std::set<std::string> media = {".png", ".jpg", ".jpeg", ".bmp", ".tga", ".wav", ".ogg", ".mp3", ".flac", ".ttf", ".otf", ".glb", ".gltf", ".bin", ".json", ".txt", ".csv"};
    static const std::set<std::string> skipDirs = {"Builds", "Saved", "dist", "reference", "node_modules", "Intermediate"};
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if (ec) break; const fs::path& f = it->path(); std::string nm = f.filename().u8string();
      if (it->is_directory(ec)) { if (skipDirs.count(nm) || (!nm.empty() && nm[0] == '.') || f == builds) it.disable_recursion_pending(); continue; }
      std::string ext = f.extension().u8string(); for (char& ch : ext) ch = (char)std::tolower((unsigned char)ch);
      if (!media.count(ext) || nm.size() > 9 && nm.substr(nm.size() - 9) == ".pge.json" || it->file_size(ec) > (512ull << 20)) continue;
      fs::path rel = fs::relative(f, root, ec); if (ec || rel.empty() || rel.u8string().rfind("..", 0) == 0) continue;
      fs::create_directories((out / rel).parent_path(), ec); fs::copy_file(f, out / rel, fs::copy_options::overwrite_existing, ec); if (!ec) own++; }
    if (own) logMsg("Package: " + std::to_string(own) + " file(s) of the game copied (textures, sounds, ...)"); }
  Project q = P; q.path.clear(); std::string err;
  if (!saveProjectFile(q, (out / "game.pge.json").u8string(), &err)) { packageResult = "Could not write the game data: " + err; wPackage = true; return; }
#ifndef _WIN32
  fs::permissions(exe, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
  if (target == "Linux") fs::permissions(folder / fs::u8path(name + ".sh"), fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);
#endif
  if ((target == "Linux" || target == "macOS") && !console) {   // a zip that keeps the program executable (a folder zipped on Windows would lose it)
    fs::path zip = folder.parent_path() / fs::u8path(name + "-" + target + ".zip"); std::string zerr; std::string top = mac ? "" : name + "/";
    std::string exeRel = mac ? P.name + ".app/Contents/MacOS/" + name : name;
    if (!writeZip(zip.u8string(), folder.u8string(), top, [&](const std::string& rel) { return rel == exeRel || rel == name + ".sh"; }, &zerr)) { packageResult = "Could not make the zip: " + zerr; wPackage = true; return; }
    packageZip = zip.u8string(); }
  if (console) {   // full screen, controller first, the console's picture settings
    std::ofstream cf(out / "console.json"); cf << json{{"console", true}, {"limitMB", CONSOLE_LIMIT_MB}, {"quality", {{"msaa", 2}, {"ssao", true}, {"bloom", true}, {"shadowDistance", 120}}}}.dump(2); }
  uintmax_t size = 0; for (auto& e : fs::recursive_directory_iterator(out, ec)) if (e.is_regular_file()) size += e.file_size();
  char mb[64]; std::snprintf(mb, sizeof mb, "%.1f MB", size / 1048576.0);
  if (console && size > CONSOLE_LIMIT_MB * 1048576ull) {
    fs::remove_all(out, ec); char lim[96]; std::snprintf(lim, sizeof lim, "%.1f MB of %llu MB", size / 1048576.0, (unsigned long long)CONSOLE_LIMIT_MB);
    packageResult = std::string("The console version is too big: ") + lim + ".\n\nMake the game's files smaller (pictures, sounds, music) and package again."; wPackage = true;
    logMsg(std::string("error: Package (Console): too big, ") + lim, LogKind::Error); return; }
  packageOk = true; packageDir = folder.u8string();
  if (console) { char lim[96]; std::snprintf(lim, sizeof lim, "%s of %llu MB", mb, (unsigned long long)CONSOLE_LIMIT_MB); std::snprintf(mb, sizeof mb, "%s", lim); }
  std::string how = console ? "\n\nThe console version opens full screen, is played with a controller and has the on-screen keyboard. Upload it next to the PC version on Premium Games."
    : target == "Windows" ? "\n\nThe folder is the whole game: zip it and share it, or upload it to Premium Games."
    : target == "Linux" ? "\n\nShare the zip (" + fs::u8path(packageZip).filename().u8string() + "): unzipped, the game starts with " + name + ".sh (or the program " + name + ")."
    : "\n\nShare the zip (" + fs::u8path(packageZip).filename().u8string() + "): unzipped, open " + P.name + ".app. It isn't signed by Apple: the first time, right-click it and choose Open.";
  packageResult = "Packaged " + P.name + (console ? " for the console (" : " for " + target + " (") + mb + ").\n\n" + (mac ? (folder / fs::u8path(P.name + ".app")).u8string() : exe.u8string()) + how;
  packageDir = folder.u8string(); packageTarget = target; packageExe = exe.u8string(); logMsg("Package: " + exe.u8string(), LogKind::Ok); wPackage = true;
}

/* ------------------------------------------------------------------ play */
void Editor::play() {
  if (!hasProject || dbg.paused) return; if (playing) stopPlay();
  seqPreviewRestore();
  compileScripts(true);
  logMsg("PIE: Play in editor - " + level + " (" + L().world.gameMode + ")", LogKind::Ok);
#ifdef _WIN32
  _putenv_s("PREMIUM_CONSOLE", consolePreview ? "1" : "0");
#else
  setenv("PREMIUM_CONSOLE", consolePreview ? "1" : "0", 1);
#endif
  // the debugger: Blueprints compiled again (their node marks, each node's pins as expressions), scripts get its calls in start()
  dbg.pinExprs.clear(); dbg.stopLines.clear(); dbg.names.clear(); dbg.ran.clear(); dbg.step = DbgAction::Continue;
  for (auto& [id, sc] : P.scripts) if (sc.blueprint()) { Blueprint bp = bpFromJson(sc.graph); std::vector<BpMessage> m; std::map<int, std::vector<std::pair<std::string, std::string>>> pins; std::string code = bpCompile(bp, id, m, &pins);
    bool bad = false; for (auto& x : m) bad |= x.error; if (!bad) sc.code = code; dbg.pinExprs[id] = pins; }
  dbg.onPause = [this](DbgHit& h) { return debugPause(h); };
  game.reset(new Game(P, level)); game->setConsole(consolePreview); game->setDebugger(&dbg); game->setStatMask(vpStats); if (!game->start()) { game.reset(); return; }
  for (auto& [s, lines] : dbg.lineBps) { std::set<int> moved; for (int l : lines) { int k = dbg.canStop(s, l) || !dbg.stopLines.count(s) ? l : dbg.nearestStop(s, l); moved.insert(k ? k : l); } if (moved != lines) { lines = moved; saveBreakpoints(); } }   // a breakpoint on a line that can't stop: the next one that can
  playing = true; mouseFree = !game->wantsMouseLock(); ImGui::SetWindowFocus("Viewport");
  if (game->wantsMouseLock()) SDL_SetRelativeMouseMode(SDL_TRUE);
}
void Editor::stopPlay() {
  if (dbg.paused) { dbgAct_ = DbgAction::Stop; dbgWaiting_ = false; dbgStopAfter_ = true; return; }   // stopped inside the game's frame: it ends once that frame unwinds
  if (!game) return; SDL_SetRelativeMouseMode(SDL_FALSE); game.reset(); playing = false; logMsg("PIE: stopped");
}
void Editor::playStandalone() {
  compileScripts(true); fs::path dir = fs::u8path(documentsDir()) / "Saved"; std::error_code ec; fs::create_directories(dir, ec);
  Project q = P; q.startLevel = level; fs::path f = dir / "standalone.pge.json"; std::string err;
  if (!saveProjectFile(q, f.u8string(), &err)) { notify(err); return; }
  fs::path player = fs::u8path(exeDir()) / fs::u8path("PremiumEnginePlayer" + exeSuffix());
#ifdef _WIN32
  _putenv_s("PREMIUM_CONSOLE", consolePreview ? "1" : "0");
#else
  setenv("PREMIUM_CONSOLE", consolePreview ? "1" : "0", 1);
#endif
  std::vector<std::string> args = {"--game", f.u8string()}; if (!console) args.push_back("--windowed");
  if (!launchProgram(player.u8string(), args, &err)) { logMsg("error: " + err, LogKind::Error); notify(err); }
  else logMsg("Started " + P.name + " in a new window");
}

/* ------------------------------------------------------------------ prefs */
void Editor::loadPrefs() {
  if (console) prefs.uiScale = 1.4f;   // read from the sofa
  std::ifstream i(fs::u8path(documentsDir()) / "editor-settings.json"); if (!i) { ImGui::GetIO().FontGlobalScale = prefs.uiScale; return; }
  try { json j; i >> j; prefs.autosave = j.value("autosave", true); prefs.autosaveMinutes = j.value("autosaveMinutes", 2); prefs.invertY = j.value("invertY", false);
    prefs.camSpeed = j.value("camSpeed", 4.f); prefs.showFps = j.value("showFps", false); prefs.uiScale = j.value("uiScale", prefs.uiScale); prefs.bpLang = std::clamp(j.value("bpLang", 0), 0, 2); prefs.lang = std::clamp(j.value("lang", 0), 0, 1); prefs.gfx = std::clamp(j.value("gfx", 1), 0, 2); if (j.contains("gfx")) R.applyPreset(prefs.gfx);
    if (j.contains("recent")) for (auto& r : j["recent"]) recent.push_back(r); } catch (...) {}
  showStats = prefs.showFps; ImGui::GetIO().FontGlobalScale = prefs.uiScale; g_edLang = prefs.lang;
}
void Editor::savePrefs() {
  json j = {{"autosave", prefs.autosave}, {"autosaveMinutes", prefs.autosaveMinutes}, {"invertY", prefs.invertY}, {"camSpeed", prefs.camSpeed}, {"showFps", prefs.showFps}, {"uiScale", prefs.uiScale}, {"bpLang", prefs.bpLang}, {"gfx", prefs.gfx}, {"lang", prefs.lang}, {"recent", recent}};
  std::error_code ec; fs::create_directories(fs::u8path(documentsDir()), ec); std::ofstream o(fs::u8path(documentsDir()) / "editor-settings.json"); o << j.dump(1);
}
void Editor::addRecent(const std::string& f) {
  if (f.empty()) return; recent.erase(std::remove(recent.begin(), recent.end(), f), recent.end()); recent.insert(recent.begin(), f); if (recent.size() > 12) recent.resize(12); savePrefs();
}
void Editor::notify(const std::string& t) { toast = t; toastUntil = SDL_GetTicks() / 1000.0 + 2.5; }
void Editor::requestQuit() {
  if (console) { if (dirty && hasProject) save(); quit_ = true; return; }   // a console app saves itself when it is closed (Premium Games closes it from the Control Center)
  if (dirty && hasProject) confirmQuit_ = true; else quit_ = true; }

/* ------------------------------------------------------------------ commands */
void Editor::run(const std::string& c) {
  auto is = [&](const char* p) { return c.rfind(p, 0) == 0; };
  if (c == "save" || c == "saveAll") save();
  else if (c == "undo") undo(); else if (c == "redo") redo();
  else if (c == "cut") { copySelected(); deleteSelected(); } else if (c == "copy") copySelected(); else if (c == "paste") paste();
  else if (c == "duplicate") duplicateSelected(); else if (c == "delete") deleteSelected();
  else if (c == "newLevel") { newName = "NewLevel"; wNewLevel = true; } else if (c == "openLevel") wOpenLevel = true;
  else if (c == "newProject" || c == "openProject") { if (dirty) save(); closeProject(); }
  else if (c == "importLevel") wImport = true;
  else if (c == "importAsset") importDialog();
  else if (c == "package") packageProject(); else if (c == "exit") requestQuit();
  else if (c == "prefs") wPrefs = true; else if (c == "projectSettings") wProjectSettings = true;
  else if (c == "worldSettings") { wWorld = true; ImGui::SetWindowFocus("World Settings"); }
  else if (c == "toggleContent") { wContent = !wContent; if (wContent) ImGui::SetWindowFocus("Content Browser"); }
  else if (c == "showLog") { wLog = true; focusLog = true; } else if (c == "resetLayout") resetLayout = true;
  else if (c == "newScript") { newName = "SC_NewScript"; wNewScript = true; } else if (c == "newBlueprint") { newName = "BP_NewBlueprint"; wNewBlueprint = true; } else if (c == "newMaterial") { newName = "M_NewMaterial"; wNewMaterial = true; }
  else if (c.rfind("stat ", 0) == 0) { std::string n = c.substr(5); unsigned b = statBit(n);   // stat fps / unit / gpu / scripts / game / none: the viewport's (the game's while playing)
    if (n == "none" || n == "off") { vpStats = 0; if (game) game->setStatMask(0); } else if (b) { vpStats ^= b; if (game) game->setStatMask(vpStats); } else logMsg("warning: stat fps, unit, gpu, scripts, game or none", LogKind::Warn); }
  else if (c == "apiRef") wApi = true; else if (c == "stats") wStats = true; else if (c == "toggleFps") { showStats = !showStats; prefs.showFps = showStats; savePrefs(); }
  else if (c == "buildAll" || c == "mapCheck") runMapCheck(); else if (c == "compile") compileScripts(false);
  else if (c == "deselect") sel.clear();
  else if (c == "selectParent") { Actor* a = actor(sel); if (a && actor(a->parent)) sel = a->parent; }
  else if (c == "selSameMesh" || c == "selSameMat" || c == "selLight") {
    Actor* a = actor(sel); auto& v = L().actors; size_t start = 0; for (size_t i = 0; i < v.size(); i++) if (v[i].id == sel) start = i + 1;
    for (size_t k = 0; k < v.size(); k++) { Actor& b = v[(start + k) % v.size()];
      bool ok = c == "selLight" ? b.isLight() : (a && b.type == "StaticMesh" && (c == "selSameMesh" ? b.mesh == a->mesh : b.material == a->material));
      if (ok && b.id != sel) { sel = b.id; focusSelected(); break; } } }
  else if (c == "snapFloor") snapToFloor();
  else if (c == "resetP" || c == "resetR" || c == "resetS") { if (Actor* a = actor(sel)) { if (c == "resetP") a->p = glm::vec3(0); if (c == "resetR") a->r = glm::vec3(0); if (c == "resetS") a->s = glm::vec3(1); touch(); } }
  else if (c == "detach") { Actor* a = actor(sel); if (a) attach(a->id, ""); }
  else if (c == "hide") { if (Actor* a = actor(sel)) { a->visible = !a->visible; touch(); } }
  else if (c == "showAll") { for (auto& a : L().actors) a.visible = true; touch(); }
  else if (c == "focus") focusSelected(); else if (c == "frameAll") frameAll();
  else if (c == "rename") { if (Actor* a = actor(sel)) { rename = a->name; wRename = true; } }
  else if (c == "docs") wDocs = true; else if (c == "shortcuts") wShortcuts = true; else if (c == "about") wAbout = true;
  else if (c == "play") play(); else if (c == "stop") stopPlay(); else if (c == "playWindow") playStandalone();
  else if (c == "toggleIcons") showIcons = !showIcons;
  else if (is("gm:")) { L().world.gameMode = c.substr(3); touch(); }
  else if (is("view:")) { std::string v = c.substr(5); view = v == "Top" ? View::Top : v == "Front" ? View::Front : v == "Right" ? View::Right : View::Perspective; }
  else if (is("mode:")) viewMode = std::atoi(c.c_str() + 5);
  else if (is("add:")) addActor(c.substr(4)); else if (is("shape:")) addActor("StaticMesh", c.substr(6));
  else if (is("level:")) openLevel(c.substr(6)); else if (is("script:")) openScript(c.substr(7));
  else if (is("material:")) { materialOpen = c.substr(9); wMaterial = true; }
  else if (is("open:")) openProjectFile(c.substr(5));
  else if (is("newProject:")) { auto p = c.find(':', 11); std::string err; newProject(c.substr(11, p - 11), c.substr(p + 1), &err); if (!err.empty()) logMsg("error: " + err, LogKind::Error); }
  else logMsg("warning: unknown command " + c, LogKind::Warn);
}

void Editor::shortcuts() {
  ImGuiIO& io = ImGui::GetIO(); if (io.WantTextInput) return;
  bool ctrl = io.KeyCtrl, shift = io.KeyShift, alt = io.KeyAlt;
  auto K = [&](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  if (ctrl && K(ImGuiKey_S)) run("save");
  if (ctrl && K(ImGuiKey_Space)) run("toggleContent");
  if (alt && K(ImGuiKey_P)) { if (playing) stopPlay(); else play(); }
  if (K(ImGuiKey_F7)) run("compile");
  if (K(ImGuiKey_F1)) wDocs = true;
  if (playing || codeFocused) return;   // the code editor has its own undo, copy, paste, ...
  if (ctrl && K(ImGuiKey_Z)) run("undo"); if (ctrl && (K(ImGuiKey_Y) || (shift && K(ImGuiKey_Z)))) run("redo");
  if (ctrl && K(ImGuiKey_N)) run("newLevel"); if (ctrl && K(ImGuiKey_O)) run("openLevel");
  if (ctrl && K(ImGuiKey_C)) run("copy"); if (ctrl && K(ImGuiKey_X)) run("cut"); if (ctrl && K(ImGuiKey_V)) run("paste"); if (ctrl && K(ImGuiKey_D)) run("duplicate");
  if (K(ImGuiKey_Delete)) run("delete"); if (K(ImGuiKey_F2)) run("rename"); if (K(ImGuiKey_End)) run("snapFloor");
  if (ctrl && K(ImGuiKey_H)) run("showAll"); else if (!ctrl && K(ImGuiKey_H)) run("hide");
  if (K(ImGuiKey_Home)) run("frameAll");   // (Escape opens and closes the main menu; Unselect All is in Edit)
  if (!flying && !ctrl && !alt) {
    if (K(ImGuiKey_F)) run("focus"); if (K(ImGuiKey_G)) run("toggleIcons"); if (K(ImGuiKey_P)) showNav = !showNav;
    if (K(ImGuiKey_W)) gizmoOp = 0; if (K(ImGuiKey_E)) gizmoOp = 1; if (K(ImGuiKey_R)) gizmoOp = 2;
  }
}

/* ------------------------------------------------------------------ events and frame */
static float g_flyDx = 0, g_flyDy = 0;
void Editor::event(const SDL_Event& e) {
  if (console && consoleEvent(e)) return;
  bool captured = playing && game && !mouseFree && SDL_GetRelativeMouseMode();
  if (e.type == SDL_QUIT) { requestQuit(); return; }
  if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_CLOSE && e.window.windowID == SDL_GetWindowID(win.win)) { requestQuit(); return; }
  if (e.type == SDL_DROPFILE) { std::string f = e.drop.file; SDL_free(e.drop.file); if (f.size() > 9 && f.substr(f.size() - 9) == ".pge.json") { if (hasProject && dirty) save(); openProjectFile(f); return; }
    if (hasProject && (isModelFile(f) || isImageFile(f))) {   // models and pictures dropped on the window: into the project; a model on the viewport is placed there
      auto r = importFiles({f}); int mx = 0, my = 0; SDL_GetMouseState(&mx, &my); float sx = (float)mx, sy = (float)my;
      if (r.size() == 1 && isModelFile(r[0]) && sx >= vpX && sy >= vpY && sx < vpX + vpW && sy < vpY + vpH && !playing) { glm::vec3 at = dropPoint(sx, sy); addActor("StaticMesh", r[0], &at); }
      else if (r.size() == 1) { cbFolder = isModelFile(r[0]) ? "Models" : "Textures"; wContent = true; } }
    else if (hasProject) notify("Drop models (.glb, .gltf) or pictures (.png, .jpg) here to import them");
    return; }
  if (e.type == SDL_MOUSEMOTION) { g_flyDx += e.motion.xrel; g_flyDy += e.motion.yrel; }
  if (playing && game) {
    // Escape stops playing; when the game's own menus use Escape (ui.escape = true), Shift+Escape does
    if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE && (!game->ownsEscape() || (e.key.keysym.mod & KMOD_SHIFT))) { stopPlay(); return; }
    if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F1 && (e.key.keysym.mod & KMOD_SHIFT)) { mouseFree = true; SDL_SetRelativeMouseMode(SDL_FALSE); game->releaseInput(); return; }
    if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) { game->releaseInput(); mouseFree = true; SDL_SetRelativeMouseMode(SDL_FALSE); }
    if (captured) { game->event(e); return; }   // the game owns keyboard and mouse
    ImGui_ImplSDL2_ProcessEvent(&e);
    bool typing = ImGui::GetIO().WantTextInput;
    if (vpFocused && !typing && (e.type == SDL_KEYDOWN || e.type == SDL_KEYUP)) game->event(e);
    if (vpFocused && !typing && e.type == SDL_TEXTINPUT && game->uiTyping()) game->event(e);   // typing in the game's text fields
    if (vpHovered && e.type == SDL_MOUSEWHEEL) game->event(e);
    if (e.type == SDL_KEYUP) game->event(e);   // never leave a key stuck
    if (vpHovered && (e.type == SDL_MOUSEBUTTONDOWN || e.type == SDL_MOUSEBUTTONUP || e.type == SDL_MOUSEMOTION)) {
      if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT && game->wantsMouseLock()) { mouseFree = false; SDL_SetRelativeMouseMode(SDL_TRUE); }
      game->event(e);
    }
    return;
  }
  ImGui_ImplSDL2_ProcessEvent(&e);
}

void Editor::frame() {
  Uint64 now = SDL_GetPerformanceCounter(); dt_ = (float)((now - lastTick_) / (double)SDL_GetPerformanceFrequency()); lastTick_ = now; dt_ = std::min(dt_, 0.25f);
  fps_ = fps_ * 0.95f + (dt_ > 0 ? 1.f / dt_ : 0) * 0.05f;
  if (!dbgWaiting_) prof::beginFrame();
  if (playing && game && !dbg.paused) { game->update(dt_); if (!game) playing = false; }   // stopped at a breakpoint: the game stands still, the editor runs
  if (dbgStopAfter_ && !dbg.paused) { dbgStopAfter_ = false; stopPlay(); }
  if (!animPaused) animClock += dt_;
  if (!playing) waterClock() = animClock;   // the Water Bodies' waves in the viewport
  if (hasProject && !playing) vfxTick(dt_);   // Particle System actors play in the viewport (and the VFX Editor's preview)
  if (hasProject && SDL_GetTicks() / 1000.0 - assetsChecked_ > 1.0) { assetsChecked_ = SDL_GetTicks() / 1000.0; if (reloadChangedAssets()) { filesScanned_ = -1; logMsg("Files of the project changed on disk: loaded again"); } }
  if (playing && game && !mouseFree && SDL_GetRelativeMouseMode() && !game->wantsMouseLock()) { mouseFree = true; SDL_SetRelativeMouseMode(SDL_FALSE); }   // the game opened a menu
  if (console) consoleFrame();
  beginFrame(); ImGuizmo::BeginFrame();
  { auto q = std::move(queued_); queued_.clear(); for (auto& c : q) run(c); }
  if (!hasProject) { drawProjectBrowser(); drawDialogs(); }
  else {
    shortcuts(); drawMenuBar(); drawToolbar(); drawStatusBar();
    ImGuiID dock = ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport(), ImGuiDockNodeFlags_None);
    static bool firstFrame = true;   // no saved layout yet (first start): use the default one
    if (firstFrame) { firstFrame = false; if (!ImGui::FindWindowSettingsByID(ImHashStr("Viewport"))) resetLayout = true; }
    if (resetLayout) { defaultLayout(dock); resetLayout = false; }
    codeFocusedNext_ = false; drawViewport();
    if (wOutliner) drawOutliner(); if (wDetails) drawDetails(); if (wWorld) drawWorldSettings(); if (wContent) drawContent(); if (wLog) drawLog();
    if (wPlaceActors) drawPlaceActors(); if (wScripts) drawScripts(); if (wBlueprints) drawBlueprints(); if (wMaterial) drawMaterial(); if (wVfx) drawVfxEditor(); if (wSeq) drawSequencer(); else if (!seqSaved.empty()) seqPreviewRestore(); if (wBt) drawBehaviorTree(); if (wSm) drawStateMachine(); if (wTables) drawDataTables(); if (wDlg) drawDialogueEditor(); if (wQuest) drawQuestEditor(); if (wWidget) drawWidgetDesigner();
    if (wDebugger) drawDebugger(); if (wProfiler) drawProfiler(); debugKeys();
    drawDialogs(); drawHomeMenu(); codeFocused = codeFocusedNext_;
    if (pending_ && !padMove_ && !ImGui::IsAnyItemActive() && !ImGuizmo::IsUsing() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) commit();
    double t = SDL_GetTicks() / 1000.0;
    if (prefs.autosave && dirty && !playing && t - lastAutosave_ > prefs.autosaveMinutes * 60.0 && !ImGui::IsAnyItemActive()) { logMsg("Autosave"); save(); }
  }
  if (confirmQuit_) { ImGui::OpenPopup("Save changes?"); confirmQuit_ = false; }
  if (ImGui::BeginPopupModal("Save changes?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
    ImGui::Text("%s has unsaved changes.", P.name.c_str()); ImGui::Spacing();
    if (ImGui::Button("Save and Exit", {140, 0})) { if (save()) quit_ = true; ImGui::CloseCurrentPopup(); } ImGui::SameLine();
    if (ImGui::Button("Exit Without Saving", {160, 0})) { quit_ = true; ImGui::CloseCurrentPopup(); } ImGui::SameLine();
    if (ImGui::Button("Cancel", {90, 0})) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
  }
  if (console) drawConsole();
  if (!toast.empty() && SDL_GetTicks() / 1000.0 < toastUntil) {
    ImGuiViewport* v = ImGui::GetMainViewport(); ImVec2 s = ImGui::CalcTextSize(toast.c_str()); ImVec2 p(v->Pos.x + v->Size.x - s.x - 40, v->Pos.y + v->Size.y - s.y - 60);
    ImDrawList* dl = ImGui::GetForegroundDrawList(); dl->AddRectFilled(p, {p.x + s.x + 24, p.y + s.y + 16}, IM_COL32(20, 20, 20, 235), 6); dl->AddRect(p, {p.x + s.x + 24, p.y + s.y + 16}, IM_COL32(0, 112, 224, 255), 6);
    dl->AddText({p.x + 12, p.y + 8}, IM_COL32_WHITE, toast.c_str());
  }
  if (!shotFile.empty()) { ImGui::Render(); int w, h; SDL_GL_GetDrawableSize(win.win, &w, &h); glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData()); saveScreenshotBMP(shotFile, w, h); shotFile.clear(); SDL_GL_SwapWindow(win.win); windowShown(); return; }
  if (homeGrab_) {   // the main menu opens: this frame is drawn without it, kept, blurred, and shown behind it from the next frame on
    homeGrab_ = false; ImGui::Render(); int w, h; SDL_GL_GetDrawableSize(win.win, &w, &h); glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    if (w > 0 && h > 0) { std::vector<unsigned char> px((size_t)w * h * 4); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
      const int f = 4, sw = std::max(1, w / f), sh = std::max(1, h / f); std::vector<float> a((size_t)sw * sh * 3), b(a.size());
      for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) { float r = 0, g = 0, bl = 0; int n = 0;   // smaller first
        for (int yy = y * f; yy < std::min(h, y * f + f); yy++) for (int xx = x * f; xx < std::min(w, x * f + f); xx++) { const unsigned char* q = &px[((size_t)yy * w + xx) * 4]; r += q[0]; g += q[1]; bl += q[2]; n++; }
        float* o = &a[((size_t)y * sw + x) * 3]; o[0] = r / n; o[1] = g / n; o[2] = bl / n; }
      const int R = 2;   // then a box blur, three times each way (close to a Gaussian)
      for (int pass = 0; pass < 3; pass++) {
        for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) for (int c = 0; c < 3; c++) { float t = 0; int n = 0; for (int k = -R; k <= R; k++) { int xx = std::clamp(x + k, 0, sw - 1); t += a[((size_t)y * sw + xx) * 3 + c]; n++; } b[((size_t)y * sw + x) * 3 + c] = t / n; }
        for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) for (int c = 0; c < 3; c++) { float t = 0; int n = 0; for (int k = -R; k <= R; k++) { int yy = std::clamp(y + k, 0, sh - 1); t += b[((size_t)yy * sw + x) * 3 + c]; n++; } a[((size_t)y * sw + x) * 3 + c] = t / n; } }
      std::vector<unsigned char> o(a.size()); for (size_t i = 0; i < a.size(); i++) o[i] = (unsigned char)std::clamp(a[i], 0.f, 255.f);
      if (!homeBlur_) glGenTextures(1, &homeBlur_); glBindTexture(GL_TEXTURE_2D, homeBlur_); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, sw, sh, 0, GL_RGB, GL_UNSIGNED_BYTE, o.data());
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); glBindTexture(GL_TEXTURE_2D, 0); }
    SDL_GL_SwapWindow(win.win); windowShown(); return; }
  { PGE_PROF("Editor: Draw UI + Present"); endFrame(win); }
}

void Editor::defaultLayout(unsigned dockId) {
  ImGui::DockBuilderRemoveNode(dockId); ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace); ImGui::DockBuilderSetNodeSize(dockId, ImGui::GetMainViewport()->WorkSize);
  ImGuiID main = dockId, right, bottom, rightBottom, left;
  right = ImGui::DockBuilderSplitNode(main, ImGuiDir_Right, 0.22f, nullptr, &main);
  rightBottom = ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.62f, nullptr, &right);
  bottom = ImGui::DockBuilderSplitNode(main, ImGuiDir_Down, 0.27f, nullptr, &main);
  left = ImGui::DockBuilderSplitNode(main, ImGuiDir_Left, 0.16f, nullptr, &main);
  ImGui::DockBuilderDockWindow("Viewport", main); ImGui::DockBuilderDockWindow("Script Editor", main); ImGui::DockBuilderDockWindow("Blueprint Editor", main); ImGui::DockBuilderDockWindow("Material Editor", main);
  ImGui::DockBuilderDockWindow("Outliner", right);
  ImGui::DockBuilderDockWindow("Details", rightBottom); ImGui::DockBuilderDockWindow("World Settings", rightBottom);
  ImGui::DockBuilderDockWindow("Content Browser", bottom); ImGui::DockBuilderDockWindow("Output Log", bottom);
  ImGui::DockBuilderDockWindow("Place Actors", left);
  ImGui::DockBuilderFinish(dockId);
  wOutliner = wDetails = wWorld = wContent = wLog = true;
}

/* ------------------------------------------------------------------ viewport */
void Editor::buildFrame(Frame& f, Camera& cam, float aspect) {
  f = Frame(); f.world = L().world; f.fog = L().world.fog; f.viewMode = viewMode; f.grid = showGrid; f.time = animClock; f.eye = camPos;
  cloudFrame(f);   // live editing: the others' changes in, their cameras shown
  { double t = SDL_GetTicks() / 1000.0; if (t - levelHashAt_ > 0.5) { levelHashAt_ = t; Level lv = L(); WorldSettings& lw = lv.world;   // what the light depends on: camera effects, screen space rays and exposure don't (no work again for them)
    lw.post = PostProcess(); lw.ssr = false; lw.ssrIntensity = 1; lw.ssrMaxRoughness = 0.6f; lw.ssgi = 0; lw.exposure = 1; lw.fov = 75; lw.giDynamic = false; lw.giIntensity = 1; lw.volFog = 0; lw.clouds = 0; lw.fogHeightFalloff = 0; lw.fogSunScatter = 0; lw.volFogHeight = 25; lw.volFogBase = 0; lw.volFogScatter = 0.7f; lw.volFogDistance = 200; lw.shadowSoftness = 1;
    levelHash_ = std::hash<std::string>()(levelToJson(lv, false)); } f.probeVersion = levelHash_ + probeBump_;
    // global illumination worked out for the level as it is: kept with it (saved; the game starts with it)
    WorldSettings& w = L().world; if (w.gi && R.giFinished() && R.giBakedFor() == f.probeVersion && (!w.giBake || w.giBake->hash != f.probeVersion)) {
      auto b = std::make_shared<GiBake>(); R.giExport(*b); b->hash = f.probeVersion; w.giBake = b; f.world.giBake = b; dirty = true; } }
  unsigned idx = 0;
  for (auto& a : L().actors) { idx++;
    bool vis = a.visible; for (Actor* p = actor(a.parent); p && vis; p = actor(p->parent)) vis = p->visible;
    if (!vis) continue;
    AnimPlay ap; const AnimPlay* anim = nullptr;   // a model's animation plays in the viewport too (as it will in the game)
    if (a.type == "StaticMesh" && !a.anim.empty() && isModelFile(a.mesh)) { ModelRef m = model(a.mesh); int ai = m ? m->anim(a.anim) : -1;
      if (ai >= 0) { float d = m->anims[ai].duration; ap.anim = ai; ap.playing = true; ap.time = d > 0 ? (a.animLoop ? std::fmod(std::fmod(animClock * a.animSpeed, d) + d, d) : std::min(std::fmod(animClock, d + 1.f) * std::abs(a.animSpeed), d)) : 0; anim = &ap; } }
    addActorVisual(f, P, a, worldOf(a), showIcons, idx, nullptr, nullptr, &R, anim); }
  if (showNav) navShow(f);
  if (Actor* s = actor(sel)) {   // selection outline
    glm::mat4 W = worldOf(*s); LineItem l; l.color = glm::vec4(1, 0.55f, 0.1f, 1); l.onTop = false;
    if (s->type == "StaticMesh" && isModelFile(s->mesh)) { const MeshData& md = meshShape(s->mesh); l.mesh = &R.wireBox(); l.model = W * glm::translate(glm::mat4(1), (md.bmin + md.bmax) * 0.5f) * glm::scale(glm::mat4(1), glm::max(md.bmax - md.bmin, glm::vec3(0.01f))); f.lines.push_back(l); }
    else if (s->type == "StaticMesh") { l.mesh = &primitive(s->mesh); l.model = W; l.wire = true; f.lines.push_back(l); }
    else if (s->type == "TriggerBox") { l.mesh = &R.wireBox(); l.model = W; l.onTop = true; f.lines.push_back(l); }
  }
  float asp = std::max(aspect, 0.01f);
  if (view == View::Perspective) {
    glm::mat4 cw = glm::translate(glm::mat4(1), camPos) * glm::mat4_cast(quatYXZ({camPitch, camYaw, 0})); cam.view = glm::inverse(cw); cam.pos = camPos;
    cam.proj = glm::perspective(glm::radians(70.f), asp, 0.05f, 4000.f); f.shadowCenter = camPos;
  } else {
    glm::vec3 c = orthoCenter, eye, up(0, 1, 0);
    if (view == View::Top) { eye = c + glm::vec3(0, 500, 0); up = {0, 0, -1}; } else if (view == View::Front) eye = c + glm::vec3(0, 0, 500); else eye = c + glm::vec3(500, 0, 0);
    cam.view = glm::lookAt(eye, c, up); cam.pos = eye; cam.ortho = true; cam.proj = glm::ortho(-orthoZoom * asp, orthoZoom * asp, -orthoZoom, orthoZoom, 0.1f, 2000.f); f.shadowCenter = c;
    if (view != View::Top) f.grid = false;
  }
  edVfx.draw(f, cam.pos, -glm::vec3(glm::inverse(cam.view)[2]));   // the particles of the level's Particle System actors
}

void Editor::cameraInput(float dt) {
  ImGuiIO& io = ImGui::GetIO(); float dx = g_flyDx, dy = g_flyDy; g_flyDx = g_flyDy = 0;
  static const float SPEEDS[8] = {0.6f, 1.5f, 3, 6, 10, 16, 26, 45};
  float speed = SPEEDS[glm::clamp((int)prefs.camSpeed, 1, 8) - 1];
  glm::vec3 f(-std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), -std::cos(camYaw) * std::cos(camPitch)), r(std::cos(camYaw), 0, -std::sin(camYaw)), u = glm::cross(r, f);
  bool rmb = ImGui::IsMouseDown(ImGuiMouseButton_Right), mmb = ImGui::IsMouseDown(ImGuiMouseButton_Middle), lmb = ImGui::IsMouseDown(ImGuiMouseButton_Left);
  if (vpHovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && view == View::Perspective && !io.KeyAlt) { flying = true; SDL_SetRelativeMouseMode(SDL_TRUE); }
  if (flying && !rmb) { flying = false; SDL_SetRelativeMouseMode(SDL_FALSE); }
  float iy = prefs.invertY ? -1.f : 1.f;
  if (flying) {
    camYaw -= dx * 0.0035f; camPitch = glm::clamp(camPitch - dy * 0.0035f * iy, -1.55f, 1.55f);
    glm::vec3 mv(0); auto k = [&](ImGuiKey key) { return ImGui::IsKeyDown(key); };
    if (k(ImGuiKey_W)) mv += f; if (k(ImGuiKey_S)) mv -= f; if (k(ImGuiKey_D)) mv += r; if (k(ImGuiKey_A)) mv -= r; if (k(ImGuiKey_E)) mv.y += 1; if (k(ImGuiKey_Q)) mv.y -= 1;
    if (io.MouseWheel != 0) { prefs.camSpeed = glm::clamp(prefs.camSpeed + (io.MouseWheel > 0 ? 1.f : -1.f), 1.f, 8.f); notify("Camera speed " + std::to_string((int)prefs.camSpeed)); }
    if (glm::dot(mv, mv) > 0) camPos += glm::normalize(mv) * speed * dt * (io.KeyShift ? 3.f : 1.f);
    return;
  }
  if (!vpHovered) return;
  if (view == View::Perspective) {
    if (io.MouseWheel != 0) camPos += f * io.MouseWheel * std::max(1.f, speed * 0.4f);
    if (mmb) { camPos -= r * io.MouseDelta.x * 0.01f * std::max(1.f, speed * 0.3f); camPos += u * io.MouseDelta.y * 0.01f * std::max(1.f, speed * 0.3f); }
    if (io.KeyAlt && lmb) {   // orbit around the point in front / the selection
      glm::vec3 pivot = camPos + f * 10.f; if (Actor* a = actor(sel)) pivot = glm::vec3(worldOf(*a)[3]); float d = glm::length(camPos - pivot);
      camYaw -= io.MouseDelta.x * 0.005f; camPitch = glm::clamp(camPitch - io.MouseDelta.y * 0.005f, -1.55f, 1.55f);
      glm::vec3 nf(-std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), -std::cos(camYaw) * std::cos(camPitch)); camPos = pivot - nf * d;
    }
    if (io.KeyAlt && rmb) camPos += f * (io.MouseDelta.x + io.MouseDelta.y) * 0.03f;
  } else {
    if (io.MouseWheel != 0) orthoZoom = glm::clamp(orthoZoom * (io.MouseWheel > 0 ? 0.85f : 1.18f), 0.5f, 500.f);
    if (rmb || mmb) { float k = orthoZoom * 2 / std::max(vpH, 1.f);
      glm::vec3 R2 = view == View::Top ? glm::vec3(1, 0, 0) : view == View::Front ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, -1), U2 = view == View::Top ? glm::vec3(0, 0, -1) : glm::vec3(0, 1, 0);
      orthoCenter -= R2 * io.MouseDelta.x * k; orthoCenter += U2 * io.MouseDelta.y * k; }
  }
}
}
