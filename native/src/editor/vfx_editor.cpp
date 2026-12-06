// The VFX Editor (like Unreal's Niagara editor): a particle system's emitters, each one's spawn, shape, start values,
// life curves, forces, collisions, events, look and light; a live preview it plays in; Particle System actors in the viewport.
#include "editor.h"
#include "platform.h"
#include "log.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cstring>
#include <filesystem>
namespace fs = std::filesystem;
namespace pge {
using json = nlohmann::json;

static void row(const char* l, const char* tip = nullptr) { ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(l);
  if (tip && ImGui::IsItemHovered()) ImGui::SetTooltip("%s", tip); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); }
static bool table(const char* id) { if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) return false;
  ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 150); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthStretch); return true; }
static bool range(const char* id, glm::vec2& v, float speed, float lo, float hi, const char* fmt) { bool c = ImGui::DragFloat2(id, &v.x, speed, lo, hi, fmt); if (c && v.y < v.x) v.y = v.x; return c; }

std::string Editor::newVfx(const std::string& preset, std::string name) {
  VfxSystem s = vfxPreset(preset.empty() ? "Empty" : preset); if (name.empty()) name = preset.empty() ? "NS_NewSystem" : "NS_" + preset;
  std::string id = name; for (int k = 2; P.vfx.count(id); k++) id = name + "_" + std::to_string(k);
  s.name = id; P.vfx[id] = s; touch(); logMsg("Particle system " + id + (preset.empty() ? "" : " (from " + preset + ")")); return id;
}

// Particle System actors of the level play in the viewport, as in the game (an instance each, made again when its system changes)
void Editor::vfxTick(float dt) {
  std::set<std::string> seen;
  for (auto& a : L().actors) { if (a.type != "ParticleSystem") continue;
    bool vis = a.visible; for (Actor* p = actor(a.parent); p && vis; p = actor(p->parent)) vis = p->visible; if (!vis) continue;
    auto it = P.vfx.find(a.particles.system); if (it == P.vfx.end()) continue;
    size_t h = std::hash<std::string>()(it->second.toJson().dump()) ^ (std::hash<std::string>()(a.particles.params.toJson().dump()) * 31);
    auto& slot = edVfxInst[a.id]; seen.insert(a.id);
    if (!edVfx.alive(slot.first) || slot.second != h) { edVfx.kill(slot.first); slot.first = edVfx.spawn(it->second, worldOf(a), a.particles.params); slot.second = h; }
    else { edVfx.setTransform(slot.first, worldOf(a)); if (edVfx.finished(slot.first)) edVfx.restart(slot.first); } }   // one-shots (explosions) play again in the viewport
  for (auto it = edVfxInst.begin(); it != edVfxInst.end();) { if (!seen.count(it->first)) { edVfx.kill(it->second.first); it = edVfxInst.erase(it); } else ++it; }
  VfxWorld::HitFn hit = [this](const glm::vec3& a, const glm::vec3& b, glm::vec3& p, glm::vec3& n) { glm::vec3 d = b - a; float L = glm::length(d); if (L < 1e-6f) return false; return raySurface(a, d / L, L, p, n); };
  edVfx.update(dt, hit);
}

void Editor::vfxMenu(const glm::vec3* at) {
  ImGui::Separator(); ImGui::TextDisabled("VISUAL EFFECTS");
  if (ImGui::BeginMenu("Particle System")) {
    for (auto& [id, s] : P.vfx) if (ImGui::MenuItem(id.c_str())) addActor("ParticleSystem", id, at);
    if (!P.vfx.empty()) ImGui::Separator();
    for (auto& pr : vfxPresets()) { std::string l = pr + "   " + vfxPresetAr(pr); if (ImGui::MenuItem(l.c_str())) addActor("ParticleSystem", pr, at); }
    ImGui::EndMenu(); }
}

bool Editor::vfxDetails(Actor& a) {
  bool ch = false; ParticleProps& pp = a.particles;
  if (!ImGui::CollapsingHeader("Particle System", ImGuiTreeNodeFlags_DefaultOpen) || !table("vfxd")) return false;
  row("System", "Which particle system of the project it plays (VFX Editor)");
  if (ImGui::BeginCombo("##sys", pp.system.c_str())) { for (auto& [id, s] : P.vfx) if (ImGui::Selectable(id.c_str(), pp.system == id)) { pp.system = id; ch = true; }
    ImGui::Separator(); for (auto& pr : vfxPresets()) { std::string l = "+ " + pr + "  " + vfxPresetAr(pr); if (ImGui::Selectable(l.c_str())) { pp.system = P.vfx.count("NS_" + pr) ? "NS_" + pr : newVfx(pr); ch = true; } }
    ImGui::EndCombo(); }
  row(""); if (ImGui::Button("Edit in VFX Editor")) { vfxOpen = pp.system; vfxSel = 0; wVfx = true; ImGui::SetWindowFocus("VFX Editor"); }
  if (!P.vfx.count(pp.system)) { ImGui::SameLine(); ImGui::TextColored({1, 0.5f, 0.4f, 1}, "not in the project"); }
  row("Auto Activate", "Starts by itself when the game starts (else: a script or Blueprint activates it)"); ch |= ImGui::Checkbox("##aa", &pp.autoActivate);
  ImGui::EndTable();
  if (ImGui::TreeNodeEx("User Parameters", ImGuiTreeNodeFlags_DefaultOpen) && table("vfxp")) { VfxParams& q = pp.params;
    row("Spawn Rate", "More or fewer particles (x)"); ch |= ImGui::DragFloat("##pr", &q.rate, 0.01f, 0, 20, "x %.2f");
    row("Size", "Bigger / smaller particles (x)"); ch |= ImGui::DragFloat("##ps", &q.size, 0.01f, 0, 20, "x %.2f");
    row("Speed"); ch |= ImGui::DragFloat("##pv", &q.speed, 0.01f, -10, 20, "x %.2f");
    row("Tint"); ch |= ImGui::ColorEdit3("##pt", &q.tint.x); row("Alpha"); ch |= ImGui::SliderFloat("##pa", &q.alpha, 0, 1);
    row("Time Scale", "Slow motion < 1 < faster"); ch |= ImGui::DragFloat("##pts", &q.timeScale, 0.01f, 0, 10, "x %.2f");
    row(""); if (ImGui::SmallButton("Reset")) { q = VfxParams(); ch = true; }
    ImGui::EndTable(); ImGui::TreePop(); }
  return ch;
}

// one emitter's settings, in Niagara's order: emitter, spawn, shape, initialize, over life, forces, collision, events, render, light
void Editor::drawVfxRows(VfxEmitter& e, bool& ch) {
  const ImGuiTreeNodeFlags open = ImGuiTreeNodeFlags_DefaultOpen; int n = 0; auto it = P.vfx.find(vfxOpen); if (it != P.vfx.end()) n = (int)it->second.emitters.size();
  auto emitterCombo = [&](const char* id, int& v) { std::string cur = v < 0 || v >= n ? std::string("None") : it->second.emitters[v].name + " (#" + std::to_string(v + 1) + ")";
    if (ImGui::BeginCombo(id, cur.c_str())) { if (ImGui::Selectable("None", v < 0)) { v = -1; ch = true; }
      for (int k = 0; k < n; k++) { std::string l = it->second.emitters[k].name + " (#" + std::to_string(k + 1) + ")"; if (ImGui::Selectable(l.c_str(), v == k)) { v = k; ch = true; } } ImGui::EndCombo(); } };
  if (ImGui::CollapsingHeader("Emitter", open) && table("em")) {
    row("Name"); ch |= ImGui::InputText("##nm", &e.name); row("Enabled"); ch |= ImGui::Checkbox("##en", &e.enabled);
    row("Local Space", "Particles move with the system (a jet's flame). Off: they stay where they were born (smoke)"); ch |= ImGui::Checkbox("##ls", &e.localSpace);
    row("Max Particles"); ch |= ImGui::DragInt("##mx", &e.maxParticles, 10, 1, 200000); ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Spawn", open) && table("sp")) {
    row("Spawn Rate", "Particles a second"); ch |= ImGui::DragFloat("##rt", &e.rate, 0.5f, 0, 100000, "%.1f /s");
    row("Spawn Per Metre", "As the system moves (trails)"); ch |= ImGui::DragFloat("##pm", &e.perMetre, 0.1f, 0, 10000, "%.1f /m");
    row("Duration", "One loop (s)"); ch |= ImGui::DragFloat("##du", &e.duration, 0.01f, 0.01f, 600, "%.2f s"); row("Loop"); ch |= ImGui::Checkbox("##lp", &e.loop);
    row("Delay", "Waits before it starts (s)"); ch |= ImGui::DragFloat("##dl", &e.delay, 0.01f, 0, 600, "%.2f s");
    row("Prewarm", "Starts as if it had run this long (smoke already there)"); ch |= ImGui::DragFloat("##pw", &e.prewarm, 0.05f, 0, 30, "%.1f s");
    row("Bursts", "At a time of each loop: how many at once");
    for (size_t k = 0; k < e.bursts.size(); k++) { ImGui::PushID((int)k); ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 30); ch |= ImGui::DragFloat2("##b", &e.bursts[k].x, 0.05f, 0, 100000, "%.2f");
      ImGui::SameLine(); if (ImGui::SmallButton("x")) { e.bursts.erase(e.bursts.begin() + k); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
    if (ImGui::SmallButton("+ Burst")) { e.bursts.push_back({0, 20}); ch = true; } ImGui::SameLine(); ImGui::TextDisabled("time s, count");
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Shape", open) && table("sh")) {
    const char* shapes[] = {"point", "sphere", "box", "cone", "ring", "disc", "line"}; const char* labels[] = {"Point", "Sphere", "Box", "Cone", "Ring", "Disc", "Line"};
    int cur = 0; for (int k = 0; k < 7; k++) if (e.shape == shapes[k]) cur = k; row("Shape"); if (ImGui::Combo("##shp", &cur, labels, 7)) { e.shape = shapes[cur]; ch = true; }
    if (e.shape == "sphere" || e.shape == "ring" || e.shape == "disc" || e.shape == "cone" || e.shape == "line") { row(e.shape == "line" ? "Half Length" : "Radius"); ch |= ImGui::DragFloat("##rad", &e.radius, 0.01f, 0, 1000, "%.2f m"); }
    if (e.shape == "cone") { row("Cone Angle", "Degrees from its direction"); ch |= ImGui::SliderFloat("##ang", &e.angle, 0, 180, "%.0f deg"); }
    if (e.shape == "sphere" || e.shape == "ring" || e.shape == "disc" || e.shape == "cone") { row("Arc", "Degrees around (360 = all the way)"); ch |= ImGui::SliderFloat("##arc", &e.arc, 0, 360, "%.0f deg"); }
    if (e.shape == "box") { row("Box Size"); ch |= ImGui::DragFloat3("##box", &e.box.x, 0.01f, 0, 1000, "%.2f"); }
    if (e.shape != "point" && e.shape != "line") { row("Surface Only", "On its surface / edge, not inside"); ch |= ImGui::Checkbox("##srf", &e.surface); }
    row("Offset", "Moved from the system's middle (m)"); ch |= ImGui::DragFloat3("##off", &e.offset.x, 0.01f, -1000, 1000, "%.2f"); ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Initialize Particle", open) && table("in")) {
    row("Lifetime", "Seconds (random between)"); ch |= range("##lf", e.life, 0.01f, 0.01f, 600, "%.2f s");
    row("Speed", "m/s"); ch |= range("##spd", e.speed, 0.02f, -1000, 1000, "%.2f");
    row("Direction", "Which way they go (Sphere / Ring with no direction: outwards; Cone: its axis)"); ch |= ImGui::DragFloat3("##dir", &e.direction.x, 0.01f, -1, 1, "%.2f");
    row("Spread", "Degrees of randomness around the direction"); ch |= ImGui::SliderFloat("##spr", &e.spread, 0, 180, "%.0f deg");
    row("Size", "m"); ch |= range("##sz", e.size, 0.005f, 0, 1000, "%.3f");
    row("Rotation", "Degrees"); ch |= range("##rot", e.rotation, 1, -3600, 3600, "%.0f"); row("Spin", "Degrees a second"); ch |= range("##spn", e.spin, 1, -7200, 7200, "%.0f");
    row("Color A / B", "A random tint between the two"); ch |= ImGui::ColorEdit3("##ca", &e.colorA.x, ImGuiColorEditFlags_NoInputs); ImGui::SameLine(); ch |= ImGui::ColorEdit3("##cb", &e.colorB.x, ImGuiColorEditFlags_NoInputs);
    row("Inherit Velocity", "Takes this much of the system's own speed"); ch |= ImGui::SliderFloat("##inh", &e.inheritVelocity, -1, 2, "%.2f"); ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Color Over Life", open)) {
    ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, h = 18;
    for (int k = 0; k < 64; k++) { float t0 = k / 64.f, t1 = (k + 1) / 64.f; glm::vec4 c0 = e.color.at(t0); for (int ch2 = 0; ch2 < 2; ch2++) { bool dark = ((k / 4) + ch2) % 2; glm::vec3 bg = dark ? glm::vec3(0.25f) : glm::vec3(0.4f);
        glm::vec3 c = glm::mix(bg, glm::vec3(c0), c0.a); dl->AddRectFilled({p.x + w * t0, p.y + h * 0.5f * ch2}, {p.x + w * t1 + 1, p.y + h * 0.5f * (ch2 + 1)}, ImGui::ColorConvertFloat4ToU32({c.r, c.g, c.b, 1})); } }
    ImGui::Dummy({w, h + 4});
    for (size_t k = 0; k < e.color.k.size(); k++) { auto& q = e.color.k[k]; ImGui::PushID((int)k);
      ImGui::SetNextItemWidth(w * 0.35f); if (ImGui::SliderFloat("##t", &q.t, 0, 1, "at %.2f")) ch = true; if (ImGui::IsItemDeactivatedAfterEdit()) std::sort(e.color.k.begin(), e.color.k.end(), [](auto& a, auto& b) { return a.t < b.t; });
      ImGui::SameLine(); ch |= ImGui::ColorEdit3("##c", &q.c.x, ImGuiColorEditFlags_NoInputs); ImGui::SameLine(); ImGui::SetNextItemWidth(w * 0.3f); ch |= ImGui::SliderFloat("##a", &q.a, 0, 1, "alpha %.2f");
      ImGui::SameLine(); if (ImGui::SmallButton("x")) { e.color.k.erase(e.color.k.begin() + k); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
    if (ImGui::SmallButton("+ Key")) { float t = e.color.k.empty() ? 0.f : std::min(1.f, e.color.k.back().t + 0.25f); glm::vec4 c = e.color.at(t); e.color.k.push_back({t, glm::vec3(c), c.a});
      std::sort(e.color.k.begin(), e.color.k.end(), [](auto& a, auto& b) { return a.t < b.t; }); ch = true; }
    ImGui::SameLine(); ImGui::TextDisabled("born (0) to dies (1)");
    if (table("int")) { row("Intensity", "> 1 brighter than white: glows, blooms"); ch |= ImGui::DragFloat("##ity", &e.intensity, 0.05f, 0, 1000, "%.2f"); ImGui::EndTable(); } }
  auto curveUi = [&](const char* title, VfxCurve& c, float hi) {
    if (!ImGui::CollapsingHeader(title, open)) return; ImGui::PushID(title);
    ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 p = ImGui::GetCursorScreenPos(); float w = ImGui::GetContentRegionAvail().x, h = 60; float top = hi;
    for (auto& k : c.k) top = std::max(top, k.y); dl->AddRectFilled(p, {p.x + w, p.y + h}, IM_COL32(25, 25, 25, 255), 3);
    for (int k = 0; k < 48; k++) { float t0 = k / 48.f, t1 = (k + 1) / 48.f; dl->AddLine({p.x + w * t0, p.y + h - h * c.at(t0) / top}, {p.x + w * t1, p.y + h - h * c.at(t1) / top}, IM_COL32(255, 160, 60, 255), 2); }
    char lab[32]; std::snprintf(lab, 32, "%.1f", top); dl->AddText({p.x + 4, p.y + 2}, IM_COL32(150, 150, 150, 255), lab); ImGui::Dummy({w, h + 4});
    for (size_t k = 0; k < c.k.size(); k++) { ImGui::PushID((int)k); ImGui::SetNextItemWidth(w * 0.4f); ch |= ImGui::SliderFloat("##t", &c.k[k].x, 0, 1, "at %.2f");
      if (ImGui::IsItemDeactivatedAfterEdit()) std::sort(c.k.begin(), c.k.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x; });
      ImGui::SameLine(); ImGui::SetNextItemWidth(w * 0.4f); ch |= ImGui::DragFloat("##v", &c.k[k].y, 0.01f, 0, 1000, "x %.2f"); ImGui::SameLine(); if (ImGui::SmallButton("x")) { c.k.erase(c.k.begin() + k); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
    if (ImGui::SmallButton("+ Key")) { float t = c.k.empty() ? 0.f : std::min(1.f, c.k.back().x + 0.25f); c.k.push_back({t, c.at(t)}); ch = true; } ImGui::SameLine(); ImGui::TextDisabled(c.k.empty() ? "none: stays x 1" : "x its starting value");
    ImGui::PopID(); };
  curveUi("Size Over Life", e.sizeOverLife, 1); curveUi("Speed Over Life", e.speedOverLife, 1);
  if (ImGui::CollapsingHeader("Forces", open) && table("fo")) {
    row("Gravity", "m/s² (-9.81 down; up: hot air)"); ch |= ImGui::DragFloat3("##gr", &e.gravity.x, 0.02f, -100, 100, "%.2f");
    row("Wind", "A push (m/s²)"); ch |= ImGui::DragFloat3("##wi", &e.wind.x, 0.02f, -100, 100, "%.2f");
    row("Drag", "Slows them (air)"); ch |= ImGui::DragFloat("##dr", &e.drag, 0.01f, 0, 50, "%.2f");
    row("Curl Noise", "Swirls them (smoke, fireflies)"); ch |= ImGui::DragFloat("##no", &e.noise, 0.02f, 0, 100, "%.2f"); row("Noise Frequency", "Smaller = bigger swirls"); ch |= ImGui::DragFloat("##nf", &e.noiseFreq, 0.01f, 0.01f, 20, "%.2f");
    row("Vortex", "Turns them around the axis (portal, tornado)"); ch |= ImGui::DragFloat("##vo", &e.vortex, 0.05f, -200, 200, "%.2f"); row("Vortex Axis"); ch |= ImGui::DragFloat3("##va", &e.vortexAxis.x, 0.01f, -1, 1, "%.2f");
    row("Attraction", "Pulls them to a point (negative: pushes away)"); ch |= ImGui::DragFloat("##at", &e.attract, 0.05f, -200, 200, "%.2f"); row("Attract To", "System space (m)"); ch |= ImGui::DragFloat3("##att", &e.attractTo.x, 0.01f, -1000, 1000, "%.2f");
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Collision", e.collide ? open : 0) && table("co")) {
    row("Collide", "With meshes that have collision, landscapes and the block world"); ch |= ImGui::Checkbox("##cl", &e.collide);
    if (e.collide) { row("Bounce"); ch |= ImGui::SliderFloat("##bo", &e.bounce, 0, 1); row("Friction"); ch |= ImGui::SliderFloat("##fr", &e.friction, 0, 1); row("Die On Hit"); ch |= ImGui::Checkbox("##dh", &e.dieOnHit);
      row("On Hit: Spawn", "Starts particles of another emitter where it hit (splashes, sparks)"); emitterCombo("##oh", e.onHit); row("  how many"); ch |= ImGui::DragInt("##ohc", &e.onHitCount, 0.2f, 0, 1000); }
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Events", e.onDeath >= 0 ? open : 0) && table("ev")) {
    row("On Death: Spawn", "Starts particles of another emitter where one dies (fireworks)"); emitterCombo("##od", e.onDeath); row("  how many"); ch |= ImGui::DragInt("##odc", &e.onDeathCount, 0.2f, 0, 1000); ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Render", open) && table("re")) {
    const char* modes[] = {"sprite", "stretched", "flat", "ribbon"}; const char* ml[] = {"Sprite (faces the camera)", "Stretched (along its speed)", "Flat (lies on the ground)", "Ribbon (a trail)"};
    int m = 0; for (int k = 0; k < 4; k++) if (e.render == modes[k]) m = k; row("Renderer"); if (ImGui::Combo("##rm", &m, ml, 4)) { e.render = modes[m]; ch = true; }
    int b = e.blend == "alpha" ? 1 : 0; const char* bl[] = {"Additive (glows)", "Alpha (smoke, dust, water)"}; row("Blend"); if (ImGui::Combo("##bl", &b, bl, 2)) { e.blend = b ? "alpha" : "additive"; ch = true; }
    row("Texture", "Built in, or a picture of the project (Textures)");
    if (ImGui::BeginCombo("##tx", e.texture.c_str())) { for (auto& t : vfxBuiltinTextures()) { int c = 1, r = 1; unsigned id = vfxBuiltinTexture(t, &c, &r); if (id) { ImGui::Image((ImTextureID)(intptr_t)id, {18, 18}); ImGui::SameLine(); }
          if (ImGui::Selectable(t.c_str(), e.texture == t)) { e.texture = t; ch = true; } }
      scanFiles(); if (!projTextures.empty()) ImGui::Separator(); for (auto& t : projTextures) if (ImGui::Selectable(t.c_str(), e.texture == t)) { e.texture = t; ch = true; } ImGui::EndCombo(); }
    if (!vfxIsBuiltin(e.texture)) { row("Flipbook", "Frames in a grid: columns, rows"); int g[2] = {e.cols, e.rows}; if (ImGui::DragInt2("##fb", g, 0.1f, 1, 32)) { e.cols = g[0]; e.rows = g[1]; ch = true; } }
    row("Frames / s", "0 = once over its life"); ch |= ImGui::DragFloat("##fps", &e.fps, 0.1f, 0, 240, "%.1f"); row("Random Frame"); ch |= ImGui::Checkbox("##rf", &e.randomFrame);
    if (e.render == "stretched") { row("Stretch", "Longer the faster it goes (m per m/s)"); ch |= ImGui::DragFloat("##st", &e.stretch, 0.001f, 0, 5, "%.3f"); }
    row("Soft Particles", "Fades over this distance in front of what it meets (no hard line where smoke touches the ground)"); ch |= ImGui::DragFloat("##so", &e.softness, 0.01f, 0, 20, "%.2f m");
    row("Camera Fade", "Fades when this close to the camera"); ch |= ImGui::DragFloat("##cf", &e.cameraFade, 0.01f, 0, 20, "%.2f m");
    row("Lit", "Lit by the sun (with shadows), the sky and the lights: smoke, dust, water. Off: its own light (fire, magic)"); ch |= ImGui::Checkbox("##lit", &e.lit);
    ImGui::EndTable(); }
  if (ImGui::CollapsingHeader("Light", e.light > 0 ? open : 0) && table("li")) {
    row("Light Intensity", "It lights what is around it (0 = no light)"); ch |= ImGui::DragFloat("##lin", &e.light, 0.05f, 0, 1000, "%.2f");
    row("Light Radius"); ch |= ImGui::DragFloat("##lr", &e.lightRadius, 0.05f, 0, 500, "%.2f m"); row("Light Color"); ch |= ImGui::ColorEdit3("##lc", &e.lightColor.x);
    row("Flicker"); ch |= ImGui::SliderFloat("##lfl", &e.lightFlicker, 0, 1); ImGui::EndTable(); }
}

void Editor::drawVfxEditor() {
  ImGui::SetNextWindowSize({980, 680}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("VFX Editor", &wVfx)) { ImGui::End(); return; }
  // ---- which system
  ImGui::SetNextItemWidth(220);
  if (ImGui::BeginCombo("##vsys", vfxOpen.empty() ? "Choose a particle system" : vfxOpen.c_str())) { for (auto& [id, s] : P.vfx) if (ImGui::Selectable(id.c_str(), id == vfxOpen)) { vfxOpen = id; vfxSel = 0; } ImGui::EndCombo(); }
  ImGui::SameLine(); if (ImGui::Button("+ New")) ImGui::OpenPopup("vnew");
  if (ImGui::BeginPopup("vnew")) { if (ImGui::MenuItem("Empty")) { vfxOpen = newVfx(""); vfxSel = 0; } ImGui::Separator();
    for (auto& pr : vfxPresets()) { std::string l = pr + "   " + vfxPresetAr(pr); if (ImGui::MenuItem(l.c_str())) { vfxOpen = newVfx(pr); vfxSel = 0; } } ImGui::EndPopup(); }
  auto it = P.vfx.find(vfxOpen);
  if (it == P.vfx.end()) { ImGui::Spacing(); ImGui::TextDisabled("Make a particle system (+ New: from a ready made one such as Fire, Explosion, Rain) or open one from the Content Browser (VFX)."); ImGui::End(); return; }
  VfxSystem& S = it->second; bool ch = false;
  ImGui::SameLine(); if (ImGui::Button("Place in Level")) addActor("ParticleSystem", vfxOpen);
  ImGui::SameLine(); if (ImGui::Button(vfxPrevPause ? "Play" : "Pause")) vfxPrevPause = !vfxPrevPause;
  ImGui::SameLine(); if (ImGui::Button("Restart")) vfxPrev.restart(vfxPrevId);
  ImGui::SameLine(); ImGui::SetNextItemWidth(110); ImGui::SliderFloat("##vspd", &vfxPrevSpeed, 0.05f, 2, "speed x%.2f");
  ImGui::SameLine(); ImGui::Checkbox("Ground", &vfxPrevGround);
  ImGui::Separator();
  // ---- left: preview and emitters
  float leftW = std::min(380.f * win.dpi, ImGui::GetContentRegionAvail().x * 0.42f);
  ImGui::BeginChild("vleft", {leftW, 0}, ImGuiChildFlags_ResizeX);
  { size_t h = std::hash<std::string>()(S.toJson().dump());
    if (!vfxPrev.alive(vfxPrevId) || h != vfxPrevHash) { vfxPrev.clear(); vfxPrevId = vfxPrev.spawn(S, glm::mat4(1)); vfxPrevHash = h; vfxPrevWait = 0; }
    float dt = vfxPrevPause ? 0.f : std::min(ImGui::GetIO().DeltaTime, 0.1f) * vfxPrevSpeed;
    VfxWorld::HitFn ground = [this](const glm::vec3& a, const glm::vec3& b, glm::vec3& p, glm::vec3& n) { if (!vfxPrevGround || a.y < 0 || b.y > 0) return false; float t = a.y / std::max(a.y - b.y, 1e-6f); p = a + (b - a) * t; n = {0, 1, 0}; return true; };
    if (dt > 0) { vfxPrev.update(dt, ground); if (vfxPrev.finished(vfxPrevId)) { vfxPrevWait += dt; if (vfxPrevWait > 0.8f) { vfxPrev.restart(vfxPrevId); vfxPrevWait = 0; } } }   // one-shots play again
    float ps = ImGui::GetContentRegionAvail().x; int px = std::max(16, (int)(ps * ImGui::GetIO().DisplayFramebufferScale.x)), py = std::max(16, (int)(ps * 0.8f * ImGui::GetIO().DisplayFramebufferScale.y));
    R.resizeTarget(vfxRT, px, py); Frame F; F.world = L().world; F.world.sky = glm::vec3(0.07f, 0.08f, 0.1f); F.world.skyTop = glm::vec3(-1); F.fog = false; F.time = animClock;
    if (vfxPrevGround) { DrawItem d; d.mesh = &primitive("Plane"); d.model = glm::scale(glm::mat4(1), glm::vec3(30, 1, 30)); d.color = glm::vec3(0.22f, 0.23f, 0.25f); d.rough = 0.85f; F.draws.push_back(d); }
    { LightItem l; l.type = 0; l.dir = glm::normalize(glm::vec3(-0.45f, -0.75f, -0.5f)); l.color = glm::vec3(1, 0.96f, 0.9f); l.intensity = 2.2f; l.shadows = true; F.lights.push_back(l); }
    Camera C; glm::vec3 tgt(0, 1, 0); C.pos = tgt + glm::vec3(std::sin(vfxPrevYaw) * std::cos(vfxPrevPitch), std::sin(vfxPrevPitch), std::cos(vfxPrevYaw) * std::cos(vfxPrevPitch)) * vfxPrevDist;
    C.view = glm::lookAt(C.pos, tgt, glm::vec3(0, 1, 0)); C.proj = glm::perspective(glm::radians(50.f), (float)px / py, 0.05f, 500.f); F.shadowCenter = tgt; F.eye = C.pos;
    vfxPrev.draw(F, C.pos, glm::normalize(tgt - C.pos));
    R.render(F, C, px, py, &vfxRT);
    ImGui::Image((ImTextureID)(intptr_t)vfxRT.color, {ps, ps * 0.8f}, {0, 1}, {1, 0});
    if (ImGui::IsItemHovered()) { ImGuiIO& io = ImGui::GetIO(); if (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Right)) { vfxPrevYaw -= io.MouseDelta.x * 0.01f; vfxPrevPitch = glm::clamp(vfxPrevPitch + io.MouseDelta.y * 0.01f, -0.3f, 1.5f); }
      if (io.MouseWheel != 0) vfxPrevDist = glm::clamp(vfxPrevDist * (io.MouseWheel > 0 ? 0.88f : 1.14f), 1.f, 200.f); ImGui::SetTooltip("Drag: turn around · Wheel: closer / further"); }
    ImGui::TextDisabled("%d particles · %d emitters · %d drawn", vfxPrev.particles(vfxPrevId), (int)S.emitters.size(), R.particlesDrawn); }
  ImGui::SeparatorText("Emitters");
  for (int k = 0; k < (int)S.emitters.size(); k++) { ImGui::PushID(k); VfxEmitter& e = S.emitters[k];
    ch |= ImGui::Checkbox("##on", &e.enabled); ImGui::SameLine(); std::string l = e.name + "##sel"; if (ImGui::Selectable(l.c_str(), vfxSel == k)) vfxSel = k;
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 4); ImGui::TextDisabled("%s", e.render == "ribbon" ? "~" : e.blend == "alpha" ? "o" : "*"); ImGui::PopID(); }
  if (ImGui::Button("+ Emitter")) ImGui::OpenPopup("vadd"); ImGui::SameLine();
  if (ImGui::BeginPopup("vadd")) { if (ImGui::MenuItem("Empty")) { VfxEmitter e = vfxPreset("Empty").emitters[0]; S.emitters.push_back(e); vfxSel = (int)S.emitters.size() - 1; ch = true; }
    for (auto& pr : vfxPresets()) if (ImGui::BeginMenu(pr.c_str())) { VfxSystem t = vfxPreset(pr); for (auto& e : t.emitters) if (ImGui::MenuItem(e.name.c_str())) { VfxEmitter c = e; c.onDeath = c.onHit = -1; S.emitters.push_back(c); vfxSel = (int)S.emitters.size() - 1; ch = true; } ImGui::EndMenu(); }
    ImGui::EndPopup(); }
  bool has = vfxSel >= 0 && vfxSel < (int)S.emitters.size();
  if (ImGui::Button("Duplicate") && has) { S.emitters.insert(S.emitters.begin() + vfxSel + 1, S.emitters[vfxSel]); S.emitters[vfxSel + 1].name += " Copy"; vfxSel++; ch = true; } ImGui::SameLine();
  if (ImGui::Button("Delete") && has) { S.emitters.erase(S.emitters.begin() + vfxSel);
    for (auto& e : S.emitters) { auto fix = [&](int& v) { if (v == vfxSel) v = -1; else if (v > vfxSel) v--; }; fix(e.onDeath); fix(e.onHit); }   // events keep pointing at the same emitters
    vfxSel = std::max(0, vfxSel - 1); ch = true; }
  ImGui::SameLine(); if (ImGui::ArrowButton("##up", ImGuiDir_Up) && has && vfxSel > 0) { std::swap(S.emitters[vfxSel], S.emitters[vfxSel - 1]);
    for (auto& e : S.emitters) for (int* v : {&e.onDeath, &e.onHit}) { if (*v == vfxSel) *v = vfxSel - 1; else if (*v == vfxSel - 1) *v = vfxSel; } vfxSel--; ch = true; }
  ImGui::SameLine(); if (ImGui::ArrowButton("##dn", ImGuiDir_Down) && has && vfxSel + 1 < (int)S.emitters.size()) { std::swap(S.emitters[vfxSel], S.emitters[vfxSel + 1]);
    for (auto& e : S.emitters) for (int* v : {&e.onDeath, &e.onHit}) { if (*v == vfxSel) *v = vfxSel + 1; else if (*v == vfxSel + 1) *v = vfxSel; } vfxSel++; ch = true; }
  ImGui::EndChild(); ImGui::SameLine();
  // ---- right: the chosen emitter
  ImGui::BeginChild("vright", {0, 0});
  if (vfxSel >= 0 && vfxSel < (int)S.emitters.size()) drawVfxRows(S.emitters[vfxSel], ch); else ImGui::TextDisabled("Add an emitter (+ Emitter).");
  ImGui::EndChild();
  if (ch) touch();
  ImGui::End();
}
}
