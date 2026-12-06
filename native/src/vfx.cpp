#include "vfx.h"
#include "renderer.h"
#include "gl.h"
#include "assets.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <numeric>

namespace pge {
using json = nlohmann::json;

/* ------------------------------------------------------------------ curves */
float VfxCurve::at(float t) const {
  if (k.empty()) return 1; if (t <= k.front().x) return k.front().y; if (t >= k.back().x) return k.back().y;
  for (size_t i = 1; i < k.size(); i++) if (t <= k[i].x) { float d = k[i].x - k[i - 1].x; float u = d > 1e-6f ? (t - k[i - 1].x) / d : 1; return k[i - 1].y + (k[i].y - k[i - 1].y) * u; }
  return k.back().y; }
glm::vec4 VfxGradient::at(float t) const {
  if (k.empty()) return glm::vec4(1); auto v = [](const Key& q) { return glm::vec4(q.c, q.a); };
  if (t <= k.front().t) return v(k.front()); if (t >= k.back().t) return v(k.back());
  for (size_t i = 1; i < k.size(); i++) if (t <= k[i].t) { float d = k[i].t - k[i - 1].t; float u = d > 1e-6f ? (t - k[i - 1].t) / d : 1; return glm::mix(v(k[i - 1]), v(k[i]), u); }
  return v(k.back()); }

/* ------------------------------------------------------------------ JSON */
static json j2(glm::vec2 v) { return json::array({v.x, v.y}); }
static json j3(glm::vec3 v) { return json::array({v.x, v.y, v.z}); }
static glm::vec2 g2(const json& j, const char* k, glm::vec2 d) { auto it = j.find(k); if (it == j.end()) return d; if (it->is_number()) return glm::vec2(it->get<float>());
  if (it->is_array() && it->size() >= 2 && (*it)[0].is_number() && (*it)[1].is_number()) return {(*it)[0].get<float>(), (*it)[1].get<float>()}; return d; }
static glm::vec3 g3(const json& j, const char* k, glm::vec3 d) { auto it = j.find(k); if (it == j.end()) return d; if (it->is_number()) return glm::vec3(it->get<float>());
  if (it->is_array() && it->size() >= 3 && (*it)[0].is_number() && (*it)[1].is_number() && (*it)[2].is_number()) return {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()}; return d; }
template <class T> static T gv(const json& j, const char* k, T d) { auto it = j.find(k); if (it == j.end() || it->is_null()) return d; try { return it->get<T>(); } catch (...) { return d; } }
static glm::vec3 gcol(const json& j, const char* k, glm::vec3 d) { auto it = j.find(k); if (it == j.end()) return d; if (it->is_string()) return hexColor(it->get<std::string>(), d); return g3(j, k, d); }
static json curveJ(const VfxCurve& c) { json a = json::array(); for (auto& q : c.k) a.push_back(json::array({q.x, q.y})); return a; }
static VfxCurve curveF(const json& j) { VfxCurve c; if (j.is_array()) for (auto& q : j) if (q.is_array() && q.size() >= 2 && q[0].is_number() && q[1].is_number()) c.k.push_back({q[0].get<float>(), q[1].get<float>()});
  std::sort(c.k.begin(), c.k.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x; }); return c; }
static json gradJ(const VfxGradient& g) { json a = json::array(); for (auto& q : g.k) a.push_back({{"t", q.t}, {"color", colorHex(q.c)}, {"alpha", q.a}}); return a; }
static VfxGradient gradF(const json& j) { VfxGradient g; if (j.is_array()) for (auto& q : j) if (q.is_object()) g.k.push_back({std::clamp(gv<float>(q, "t", 0.f), 0.f, 1.f), gcol(q, "color", glm::vec3(1)), std::clamp(gv<float>(q, "alpha", 1.f), 0.f, 1.f)});
  std::sort(g.k.begin(), g.k.end(), [](const VfxGradient::Key& a, const VfxGradient::Key& b) { return a.t < b.t; }); return g; }

json vfxEmitterJson(const VfxEmitter& e) {
  json b = json::array(); for (auto& q : e.bursts) b.push_back(j2(q));
  return {{"name", e.name}, {"enabled", e.enabled}, {"rate", e.rate}, {"perMetre", e.perMetre}, {"bursts", b}, {"duration", e.duration}, {"delay", e.delay}, {"prewarm", e.prewarm}, {"loop", e.loop},
    {"maxParticles", e.maxParticles}, {"localSpace", e.localSpace}, {"shape", e.shape}, {"radius", e.radius}, {"angle", e.angle}, {"arc", e.arc}, {"box", j3(e.box)}, {"surface", e.surface}, {"offset", j3(e.offset)},
    {"life", j2(e.life)}, {"speed", j2(e.speed)}, {"size", j2(e.size)}, {"rotation", j2(e.rotation)}, {"spin", j2(e.spin)}, {"direction", j3(e.direction)}, {"spread", e.spread},
    {"colorA", colorHex(e.colorA)}, {"colorB", colorHex(e.colorB)}, {"inheritVelocity", e.inheritVelocity}, {"color", gradJ(e.color)}, {"sizeOverLife", curveJ(e.sizeOverLife)}, {"speedOverLife", curveJ(e.speedOverLife)},
    {"intensity", e.intensity}, {"gravity", j3(e.gravity)}, {"wind", j3(e.wind)}, {"drag", e.drag}, {"noise", e.noise}, {"noiseFreq", e.noiseFreq}, {"vortex", e.vortex}, {"vortexAxis", j3(e.vortexAxis)},
    {"attract", e.attract}, {"attractTo", j3(e.attractTo)}, {"collide", e.collide}, {"dieOnHit", e.dieOnHit}, {"bounce", e.bounce}, {"friction", e.friction},
    {"onDeath", e.onDeath}, {"onDeathCount", e.onDeathCount}, {"onHit", e.onHit}, {"onHitCount", e.onHitCount}, {"render", e.render}, {"blend", e.blend}, {"texture", e.texture},
    {"cols", e.cols}, {"rows", e.rows}, {"fps", e.fps}, {"randomFrame", e.randomFrame}, {"stretch", e.stretch}, {"softness", e.softness}, {"cameraFade", e.cameraFade}, {"lit", e.lit},
    {"light", e.light}, {"lightRadius", e.lightRadius}, {"lightColor", colorHex(e.lightColor)}, {"lightFlicker", e.lightFlicker}};
}
VfxEmitter vfxEmitterFrom(const json& j) {
  VfxEmitter e; if (!j.is_object()) return e;
  auto pos = [](float v) { return std::max(v, 0.f); };
  e.name = gv<std::string>(j, "name", e.name); e.enabled = gv<bool>(j, "enabled", true); e.rate = pos(gv<float>(j, "rate", e.rate)); e.perMetre = pos(gv<float>(j, "perMetre", 0.f));
  if (j.contains("bursts") && j["bursts"].is_array()) for (auto& q : j["bursts"]) { if (q.is_array() && q.size() >= 2 && q[0].is_number() && q[1].is_number()) e.bursts.push_back({pos(q[0].get<float>()), pos(q[1].get<float>())});
      else if (q.is_object()) e.bursts.push_back({pos(gv<float>(q, "time", 0.f)), pos(gv<float>(q, "count", 10.f))}); }
  std::sort(e.bursts.begin(), e.bursts.end(), [](glm::vec2 a, glm::vec2 b) { return a.x < b.x; });
  e.duration = std::max(gv<float>(j, "duration", e.duration), 0.01f); e.delay = pos(gv<float>(j, "delay", 0.f)); e.prewarm = std::clamp(gv<float>(j, "prewarm", 0.f), 0.f, 30.f); e.loop = gv<bool>(j, "loop", true);
  e.maxParticles = std::clamp(gv<int>(j, "maxParticles", e.maxParticles), 1, 200000); e.localSpace = gv<bool>(j, "localSpace", false);
  e.shape = gv<std::string>(j, "shape", e.shape); e.radius = pos(gv<float>(j, "radius", e.radius)); e.angle = std::clamp(gv<float>(j, "angle", e.angle), 0.f, 180.f); e.arc = std::clamp(gv<float>(j, "arc", 360.f), 0.f, 360.f);
  e.box = glm::max(g3(j, "box", e.box), glm::vec3(0)); e.surface = gv<bool>(j, "surface", false); e.offset = g3(j, "offset", glm::vec3(0));
  e.life = glm::max(g2(j, "life", e.life), glm::vec2(0.01f)); e.speed = g2(j, "speed", e.speed); e.size = glm::max(g2(j, "size", e.size), glm::vec2(0)); e.rotation = g2(j, "rotation", e.rotation); e.spin = g2(j, "spin", e.spin);
  e.direction = g3(j, "direction", e.direction); e.spread = std::clamp(gv<float>(j, "spread", 0.f), 0.f, 180.f); e.colorA = gcol(j, "colorA", glm::vec3(1)); e.colorB = gcol(j, "colorB", e.colorA);
  e.inheritVelocity = gv<float>(j, "inheritVelocity", 0.f); if (j.contains("color")) e.color = gradF(j["color"]); if (j.contains("sizeOverLife")) e.sizeOverLife = curveF(j["sizeOverLife"]);
  if (j.contains("speedOverLife")) e.speedOverLife = curveF(j["speedOverLife"]); e.intensity = pos(gv<float>(j, "intensity", 1.f));
  e.gravity = g3(j, "gravity", glm::vec3(0)); e.wind = g3(j, "wind", glm::vec3(0)); e.drag = pos(gv<float>(j, "drag", 0.f)); e.noise = pos(gv<float>(j, "noise", 0.f)); e.noiseFreq = pos(gv<float>(j, "noiseFreq", e.noiseFreq));
  e.vortex = gv<float>(j, "vortex", 0.f); e.vortexAxis = g3(j, "vortexAxis", e.vortexAxis); e.attract = gv<float>(j, "attract", 0.f); e.attractTo = g3(j, "attractTo", glm::vec3(0));
  e.collide = gv<bool>(j, "collide", false); e.dieOnHit = gv<bool>(j, "dieOnHit", false); e.bounce = std::clamp(gv<float>(j, "bounce", e.bounce), 0.f, 1.f); e.friction = std::clamp(gv<float>(j, "friction", e.friction), 0.f, 1.f);
  e.onDeath = gv<int>(j, "onDeath", -1); e.onDeathCount = std::clamp(gv<int>(j, "onDeathCount", 0), 0, 1000); e.onHit = gv<int>(j, "onHit", -1); e.onHitCount = std::clamp(gv<int>(j, "onHitCount", 0), 0, 1000);
  e.render = gv<std::string>(j, "render", e.render); e.blend = gv<std::string>(j, "blend", e.blend); e.texture = gv<std::string>(j, "texture", e.texture);
  e.cols = std::clamp(gv<int>(j, "cols", 1), 1, 32); e.rows = std::clamp(gv<int>(j, "rows", 1), 1, 32); e.fps = pos(gv<float>(j, "fps", 0.f)); e.randomFrame = gv<bool>(j, "randomFrame", false);
  e.stretch = pos(gv<float>(j, "stretch", e.stretch)); e.softness = pos(gv<float>(j, "softness", e.softness)); e.cameraFade = pos(gv<float>(j, "cameraFade", e.cameraFade)); e.lit = gv<bool>(j, "lit", false);
  e.light = pos(gv<float>(j, "light", 0.f)); e.lightRadius = pos(gv<float>(j, "lightRadius", e.lightRadius)); e.lightColor = gcol(j, "lightColor", e.lightColor); e.lightFlicker = std::clamp(gv<float>(j, "lightFlicker", e.lightFlicker), 0.f, 1.f);
  return e;
}
json VfxSystem::toJson() const { json a = json::array(); for (auto& e : emitters) a.push_back(vfxEmitterJson(e)); return {{"emitters", a}}; }
VfxSystem VfxSystem::fromJson(const json& j, const std::string& name) { VfxSystem s; s.name = name; if (j.is_object() && j.contains("emitters") && j["emitters"].is_array()) for (auto& e : j["emitters"]) s.emitters.push_back(vfxEmitterFrom(e)); return s; }

json VfxParams::toJson() const { return {{"rate", rate}, {"size", size}, {"speed", speed}, {"alpha", alpha}, {"tint", colorHex(tint)}, {"timeScale", timeScale}}; }
void VfxParams::fromJson(const json& j) { if (!j.is_object()) return; rate = std::max(gv<float>(j, "rate", rate), 0.f); size = std::max(gv<float>(j, "size", size), 0.f); speed = gv<float>(j, "speed", speed);
  alpha = std::clamp(gv<float>(j, "alpha", alpha), 0.f, 1.f); tint = gcol(j, "tint", tint); timeScale = std::clamp(gv<float>(j, "timeScale", timeScale), 0.f, 10.f); }
bool VfxParams::isDefault() const { return rate == 1 && size == 1 && speed == 1 && alpha == 1 && tint == glm::vec3(1) && timeScale == 1; }

/* ------------------------------------------------------------------ presets */
static VfxGradient G(std::initializer_list<std::tuple<float, const char*, float>> k) { VfxGradient g; for (auto& [t, c, a] : k) g.k.push_back({t, hexColor(c), a}); return g; }
static VfxCurve C(std::initializer_list<glm::vec2> k) { VfxCurve c; c.k = k; return c; }
const std::vector<std::string>& vfxPresets() { static const std::vector<std::string> v = {"Fire", "Smoke", "Sparks", "Explosion", "Magic", "Rain", "Snow", "Fireflies", "Fountain", "Portal", "Steam", "Dust", "MuzzleFlash", "Trail", "Fireworks", "Waterfall"}; return v; }
const char* vfxPresetAr(const std::string& n) {
  static const std::map<std::string, const char*> m = {{"Fire", "نار"}, {"Smoke", "دخان"}, {"Sparks", "شرار"}, {"Explosion", "انفجار"}, {"Magic", "سحر"}, {"Rain", "مطر"}, {"Snow", "ثلج"}, {"Fireflies", "يراعات"},
    {"Fountain", "نافورة"}, {"Portal", "بوابة"}, {"Steam", "بخار"}, {"Dust", "غبار"}, {"MuzzleFlash", "وميض سلاح"}, {"Trail", "أثر (ذيل)"}, {"Fireworks", "ألعاب نارية"}, {"Waterfall", "شلال"}};
  auto it = m.find(n); return it == m.end() ? "" : it->second; }

VfxSystem vfxPreset(const std::string& n) {
  VfxSystem s; s.name = "NS_" + n; auto E = [&](const char* name) -> VfxEmitter& { s.emitters.push_back(VfxEmitter()); s.emitters.back().name = name; return s.emitters.back(); };
  if (n == "Fire") {
    { auto& e = E("Flames"); e.shape = "disc"; e.radius = 0.22f; e.rate = 42; e.life = {0.55f, 0.95f}; e.speed = {0.8f, 1.4f}; e.size = {0.6f, 0.9f}; e.spread = 8; e.spin = {-12, 12};
      e.sizeOverLife = C({{0, 0.55f}, {0.3f, 1}, {1, 0.35f}}); e.texture = "fire"; e.intensity = 1.25f; e.gravity = {0, 1.6f, 0}; e.drag = 0.6f; e.noise = 1.1f; e.noiseFreq = 1.3f; e.softness = 0.3f;
      e.color = G({{0, "#ffc45a", 0}, {0.1f, "#ff9a2a", 0.85f}, {0.45f, "#ff4a0c", 0.6f}, {1, "#300a02", 0}}); e.light = 6; e.lightRadius = 6; e.lightColor = hexColor("#ff8a3a"); e.lightFlicker = 0.35f; }
    { auto& e = E("Embers"); e.shape = "disc"; e.radius = 0.3f; e.rate = 9; e.life = {1.5f, 3}; e.speed = {1, 2.6f}; e.size = {0.025f, 0.05f}; e.spread = 25; e.texture = "dot"; e.intensity = 7;
      e.color = G({{0, "#ffe08a", 1}, {0.6f, "#ff6a1a", 1}, {1, "#ff3a0a", 0}}); e.noise = 2.2f; e.noiseFreq = 1.6f; e.gravity = {0, 0.6f, 0}; e.drag = 0.4f; e.softness = 0; }
    { auto& e = E("Smoke"); e.shape = "disc"; e.radius = 0.22f; e.offset = {0, 0.9f, 0}; e.rate = 9; e.life = {2.2f, 3.6f}; e.speed = {0.7f, 1.1f}; e.size = {0.6f, 0.9f}; e.sizeOverLife = C({{0, 0.6f}, {1, 2.8f}});
      e.blend = "alpha"; e.texture = "smokesheet"; e.lit = true; e.spin = {-20, 20}; e.noise = 0.6f; e.gravity = {0, 0.4f, 0}; e.drag = 0.4f; e.color = G({{0, "#4a4744", 0}, {0.2f, "#55524e", 0.45f}, {1, "#7a7774", 0}}); }
  } else if (n == "Smoke") {
    { auto& e = E("Smoke"); e.shape = "disc"; e.radius = 0.4f; e.rate = 14; e.life = {3.5f, 5.5f}; e.speed = {0.6f, 1.2f}; e.size = {0.9f, 1.3f}; e.sizeOverLife = C({{0, 0.5f}, {1, 3.2f}}); e.spread = 10;
      e.blend = "alpha"; e.texture = "smokesheet"; e.lit = true; e.spin = {-15, 15}; e.noise = 0.5f; e.noiseFreq = 0.35f; e.gravity = {0, 0.25f, 0}; e.wind = {0.35f, 0, 0}; e.drag = 0.3f; e.prewarm = 4;
      e.color = G({{0, "#6b6966", 0}, {0.15f, "#706e6b", 0.55f}, {1, "#8f8d8a", 0}}); }
  } else if (n == "Sparks") {
    { auto& e = E("Sparks"); e.shape = "cone"; e.angle = 28; e.rate = 45; e.bursts = {{0, 30}}; e.life = {0.6f, 1.3f}; e.speed = {4, 8}; e.size = {0.02f, 0.04f}; e.render = "stretched"; e.stretch = 0.05f;
      e.texture = "spark"; e.intensity = 9; e.gravity = {0, -9.81f, 0}; e.drag = 0.4f; e.collide = true; e.bounce = 0.35f; e.friction = 0.4f; e.softness = 0;
      e.color = G({{0, "#fff4c8", 1}, {0.35f, "#ffb05a", 1}, {1, "#ff3a0a", 0}}); e.light = 2; e.lightRadius = 4; e.lightColor = hexColor("#ffa24a"); e.lightFlicker = 0.6f; }
  } else if (n == "Explosion") {
    auto once = [](VfxEmitter& e) { e.loop = false; e.duration = 3; e.rate = 0; };
    { auto& e = E("Flash"); once(e); e.bursts = {{0, 1}}; e.life = {0.14f, 0.18f}; e.speed = {0, 0}; e.size = {3, 3.5f}; e.sizeOverLife = C({{0, 0.6f}, {1, 1.3f}}); e.texture = "flare"; e.intensity = 7;
      e.color = G({{0, "#fff2d0", 1}, {1, "#ffb060", 0}}); e.softness = 0.8f; e.light = 40; e.lightRadius = 16; e.lightColor = hexColor("#ffc27a"); e.lightFlicker = 0; }
    { auto& e = E("Fireball"); once(e); e.bursts = {{0, 40}}; e.shape = "sphere"; e.radius = 0.5f; e.life = {0.6f, 1.1f}; e.speed = {2, 5.5f}; e.size = {1.1f, 1.8f}; e.sizeOverLife = C({{0, 0.5f}, {1, 1.7f}});
      e.texture = "smokesheet"; e.blend = "alpha"; e.intensity = 2.6f; e.spin = {-60, 60}; e.drag = 2.2f; e.gravity = {0, 1.2f, 0}; e.light = 14; e.lightRadius = 12;
      e.color = G({{0, "#fff0b0", 1}, {0.3f, "#ff8a2a", 0.9f}, {0.7f, "#a02a08", 0.5f}, {1, "#2a0a02", 0}}); }
    { auto& e = E("Smoke"); once(e); e.bursts = {{0.08f, 26}}; e.shape = "sphere"; e.radius = 0.8f; e.life = {2.6f, 4.2f}; e.speed = {1, 3}; e.size = {1.6f, 2.4f}; e.sizeOverLife = C({{0, 0.6f}, {1, 2.3f}});
      e.blend = "alpha"; e.texture = "smokesheet"; e.lit = true; e.spin = {-25, 25}; e.drag = 1.6f; e.gravity = {0, 0.8f, 0}; e.noise = 0.4f; e.color = G({{0, "#3a3530", 0}, {0.1f, "#35312d", 0.75f}, {1, "#5a5650", 0}}); }
    { auto& e = E("Debris"); once(e); e.bursts = {{0, 70}}; e.shape = "sphere"; e.radius = 0.3f; e.life = {0.8f, 1.7f}; e.speed = {6, 15}; e.size = {0.03f, 0.06f}; e.render = "stretched"; e.stretch = 0.04f;
      e.texture = "spark"; e.intensity = 6; e.gravity = {0, -9.81f, 0}; e.drag = 0.6f; e.collide = true; e.bounce = 0.3f; e.softness = 0; e.color = G({{0, "#fff2c0", 1}, {0.5f, "#ff9a3a", 1}, {1, "#ff3010", 0}}); }
    { auto& e = E("Shockwave"); once(e); e.bursts = {{0, 1}}; e.render = "flat"; e.texture = "ring"; e.life = {0.5f, 0.5f}; e.speed = {0, 0}; e.size = {1, 1}; e.sizeOverLife = C({{0, 1}, {1, 9}}); e.offset = {0, 0.1f, 0};
      e.intensity = 3; e.color = G({{0, "#ffd8a0", 0.8f}, {1, "#ff9a50", 0}}); e.softness = 0.2f; }
  } else if (n == "Magic") {
    { auto& e = E("Swirl"); e.shape = "ring"; e.radius = 0.7f; e.rate = 70; e.life = {1.2f, 2}; e.speed = {0.3f, 0.8f}; e.size = {0.06f, 0.12f}; e.texture = "star"; e.intensity = 6; e.spin = {-180, 180};
      e.vortex = 5; e.attract = 0.6f; e.attractTo = {0, 1.2f, 0}; e.noise = 0.5f; e.color = G({{0, "#7af5ff", 0}, {0.2f, "#7af5ff", 1}, {0.7f, "#b46aff", 0.9f}, {1, "#6a2bff", 0}}); e.softness = 0;
      e.light = 3; e.lightRadius = 5; e.lightColor = hexColor("#9a7aff"); e.lightFlicker = 0.2f; }
    { auto& e = E("Glow"); e.rate = 4; e.life = {1, 1.4f}; e.speed = {0, 0}; e.size = {1.6f, 2}; e.offset = {0, 0.9f, 0}; e.texture = "flare"; e.intensity = 2.5f; e.color = G({{0, "#6a7aff", 0}, {0.5f, "#8a6aff", 0.6f}, {1, "#6a2bff", 0}}); }
    { auto& e = E("Trail"); e.offset = {0.6f, 0, 0}; e.rate = 30; e.life = {1.4f, 1.4f}; e.speed = {0.6f, 1}; e.size = {0.05f, 0.05f}; e.render = "ribbon"; e.texture = "soft"; e.intensity = 4; e.vortex = 6; e.noise = 0.8f;
      e.color = G({{0, "#9af8ff", 0}, {0.2f, "#9af8ff", 0.8f}, {1, "#8a5aff", 0}}); }
  } else if (n == "Rain") {
    { auto& e = E("Drops"); e.shape = "box"; e.box = {24, 0.1f, 24}; e.offset = {0, 11, 0}; e.direction = {0.05f, -1, 0}; e.rate = 900; e.life = {1.3f, 1.4f}; e.speed = {10, 12}; e.size = {0.012f, 0.018f};
      e.render = "stretched"; e.stretch = 0.045f; e.texture = "spark"; e.blend = "alpha"; e.color = G({{0, "#b8d2ff", 0.45f}, {1, "#b8d2ff", 0.45f}}); e.collide = true; e.dieOnHit = true; e.onHit = 1; e.onHitCount = 1;
      e.softness = 0; e.maxParticles = 3000; e.lit = true; }
    { auto& e = E("Splash"); e.rate = 0; e.render = "flat"; e.texture = "ring"; e.life = {0.25f, 0.35f}; e.speed = {0, 0}; e.size = {0.05f, 0.08f}; e.sizeOverLife = C({{0, 0.3f}, {1, 2.5f}}); e.blend = "alpha";
      e.color = G({{0, "#d8e6ff", 0.6f}, {1, "#d8e6ff", 0}}); e.offset = {0, 0.02f, 0}; e.softness = 0; e.maxParticles = 2000; }
  } else if (n == "Snow") {
    { auto& e = E("Flakes"); e.shape = "box"; e.box = {24, 0.1f, 24}; e.offset = {0, 9, 0}; e.direction = {0, -1, 0}; e.rate = 220; e.life = {9, 13}; e.speed = {0.6f, 1}; e.size = {0.03f, 0.07f};
      e.texture = "soft"; e.blend = "alpha"; e.lit = true; e.noise = 0.7f; e.noiseFreq = 0.45f; e.color = G({{0, "#ffffff", 0}, {0.08f, "#ffffff", 0.95f}, {0.9f, "#ffffff", 0.95f}, {1, "#ffffff", 0}});
      e.collide = true; e.bounce = 0; e.friction = 1; e.softness = 0; e.maxParticles = 4000; e.prewarm = 10; }
  } else if (n == "Fireflies") {
    { auto& e = E("Fireflies"); e.shape = "box"; e.box = {7, 2, 7}; e.offset = {0, 1.2f, 0}; e.rate = 6; e.life = {4, 7}; e.speed = {0.1f, 0.3f}; e.direction = {0, 0, 0}; e.spread = 180; e.size = {0.04f, 0.06f};
      e.texture = "dot"; e.intensity = 8; e.noise = 1.4f; e.noiseFreq = 0.5f; e.prewarm = 6; e.softness = 0;
      e.color = G({{0, "#c8ff6a", 0}, {0.2f, "#c8ff6a", 1}, {0.35f, "#c8ff6a", 0.15f}, {0.55f, "#c8ff6a", 1}, {0.75f, "#c8ff6a", 0.2f}, {0.9f, "#c8ff6a", 0.9f}, {1, "#c8ff6a", 0}});
      e.light = 1.2f; e.lightRadius = 4; e.lightColor = hexColor("#c8ff6a"); e.lightFlicker = 0.3f; }
  } else if (n == "Fountain") {
    { auto& e = E("Water"); e.shape = "cone"; e.angle = 7; e.rate = 220; e.life = {1.5f, 1.8f}; e.speed = {6.2f, 7}; e.size = {0.04f, 0.07f}; e.sizeOverLife = C({{0, 0.6f}, {1, 1.4f}}); e.render = "stretched"; e.stretch = 0.03f;
      e.texture = "soft"; e.blend = "alpha"; e.lit = true; e.gravity = {0, -9.81f, 0}; e.color = G({{0, "#e8f4ff", 0.7f}, {1, "#bcdcff", 0.4f}}); e.collide = true; e.dieOnHit = true; e.onHit = 1; e.onHitCount = 1; e.softness = 0; e.maxParticles = 3000; }
    { auto& e = E("Splash"); e.rate = 0; e.shape = "sphere"; e.radius = 0.05f; e.direction = {0, 1, 0}; e.life = {0.3f, 0.5f}; e.speed = {0.6f, 1.4f}; e.size = {0.05f, 0.09f}; e.sizeOverLife = C({{0, 1}, {1, 2}});
      e.texture = "smoke"; e.blend = "alpha"; e.lit = true; e.gravity = {0, -4, 0}; e.color = G({{0, "#ffffff", 0.5f}, {1, "#ffffff", 0}}); e.offset = {0, 0.05f, 0}; e.maxParticles = 3000; }
  } else if (n == "Portal") {
    { auto& e = E("Ring"); e.shape = "ring"; e.radius = 1.2f; e.rate = 160; e.life = {0.8f, 1.4f}; e.speed = {0.05f, 0.2f}; e.direction = {0, 0, 0}; e.size = {0.05f, 0.1f}; e.texture = "star"; e.intensity = 7;
      e.vortex = 4; e.attract = 0.8f; e.color = G({{0, "#b06aff", 0}, {0.2f, "#d08aff", 1}, {1, "#4a2aff", 0}}); e.softness = 0; e.light = 4; e.lightRadius = 6; e.lightColor = hexColor("#a06aff"); }
    { auto& e = E("Core"); e.rate = 5; e.life = {1.2f, 1.6f}; e.speed = {0, 0}; e.size = {2.4f, 2.8f}; e.texture = "flare"; e.intensity = 2.2f; e.spin = {-30, 30}; e.color = G({{0, "#4a2aff", 0}, {0.5f, "#8a4aff", 0.7f}, {1, "#2a1aff", 0}}); }
  } else if (n == "Steam") {
    { auto& e = E("Steam"); e.shape = "disc"; e.radius = 0.15f; e.rate = 22; e.life = {1.6f, 2.4f}; e.speed = {1.4f, 2.2f}; e.spread = 10; e.size = {0.3f, 0.45f}; e.sizeOverLife = C({{0, 0.4f}, {1, 3}});
      e.blend = "alpha"; e.texture = "smokesheet"; e.lit = true; e.drag = 0.8f; e.noise = 0.6f; e.color = G({{0, "#ffffff", 0}, {0.15f, "#f4f6f8", 0.45f}, {1, "#ffffff", 0}}); e.spin = {-30, 30}; }
  } else if (n == "Dust") {
    { auto& e = E("Dust"); e.shape = "box"; e.box = {8, 0.5f, 8}; e.offset = {0, 0.4f, 0}; e.rate = 10; e.life = {4, 7}; e.speed = {0.05f, 0.2f}; e.direction = {1, 0.1f, 0}; e.spread = 40; e.size = {0.8f, 1.5f};
      e.sizeOverLife = C({{0, 0.6f}, {1, 1.6f}}); e.blend = "alpha"; e.texture = "smoke"; e.lit = true; e.noise = 0.2f; e.prewarm = 5; e.spin = {-10, 10}; e.color = G({{0, "#b49a78", 0}, {0.3f, "#b49a78", 0.25f}, {1, "#c8b294", 0}}); }
  } else if (n == "MuzzleFlash") {
    auto once = [](VfxEmitter& e) { e.loop = false; e.duration = 0.6f; e.rate = 0; };
    { auto& e = E("Flash"); once(e); e.bursts = {{0, 1}}; e.life = {0.05f, 0.07f}; e.speed = {0, 0}; e.size = {0.45f, 0.6f}; e.rotation = {0, 360}; e.texture = "star"; e.intensity = 25; e.softness = 0; e.cameraFade = 0.1f;
      e.color = G({{0, "#fff0c0", 1}, {1, "#ffb050", 0}}); e.light = 20; e.lightRadius = 6; e.lightColor = hexColor("#ffc070"); e.lightFlicker = 0; }
    { auto& e = E("Sparks"); once(e); e.bursts = {{0, 12}}; e.shape = "cone"; e.angle = 18; e.direction = {0, 0, -1}; e.life = {0.08f, 0.16f}; e.speed = {8, 16}; e.size = {0.01f, 0.02f}; e.render = "stretched";
      e.stretch = 0.03f; e.texture = "spark"; e.intensity = 14; e.softness = 0; e.color = G({{0, "#fff4d0", 1}, {1, "#ff8a3a", 0}}); }
    { auto& e = E("Smoke"); once(e); e.bursts = {{0.02f, 3}}; e.shape = "cone"; e.angle = 10; e.direction = {0, 0, -1}; e.life = {0.5f, 0.9f}; e.speed = {0.8f, 1.6f}; e.size = {0.12f, 0.2f}; e.sizeOverLife = C({{0, 0.6f}, {1, 2.5f}});
      e.blend = "alpha"; e.texture = "smoke"; e.lit = true; e.drag = 2; e.color = G({{0, "#9a9894", 0.35f}, {1, "#b0aeaa", 0}}); }
  } else if (n == "Trail") {
    { auto& e = E("Ribbon"); e.rate = 30; e.perMetre = 12; e.life = {1.4f, 1.4f}; e.speed = {0.7f, 0.7f}; e.size = {0.25f, 0.25f}; e.sizeOverLife = C({{0, 1}, {1, 0.1f}}); e.render = "ribbon"; e.texture = "soft";
      e.intensity = 4; e.noise = 1.2f; e.noiseFreq = 0.8f; e.color = G({{0, "#8af0ff", 1}, {0.5f, "#5a8aff", 0.7f}, {1, "#8a4aff", 0}}); }
    { auto& e = E("Sparkles"); e.rate = 25; e.shape = "sphere"; e.radius = 0.1f; e.life = {0.5f, 1}; e.speed = {0.2f, 0.6f}; e.size = {0.03f, 0.06f}; e.texture = "star"; e.intensity = 6; e.softness = 0; e.inheritVelocity = 0.3f;
      e.color = G({{0, "#ffffff", 1}, {1, "#6ab0ff", 0}}); }
  } else if (n == "Fireworks") {
    { auto& e = E("Rocket"); e.rate = 0; e.duration = 1.6f; e.bursts = {{0, 1}}; e.shape = "cone"; e.angle = 8; e.life = {1.1f, 1.3f}; e.speed = {15, 17}; e.size = {0.12f, 0.12f}; e.texture = "star"; e.intensity = 10;
      e.gravity = {0, -9.81f, 0}; e.softness = 0; e.color = G({{0, "#fff0c0", 1}, {1, "#ffb060", 1}}); e.onDeath = 1; e.onDeathCount = 140; }
    { auto& e = E("Burst"); e.rate = 0; e.shape = "sphere"; e.radius = 0.05f; e.surface = true; e.life = {1.3f, 2}; e.speed = {6, 7.5f}; e.size = {0.03f, 0.05f}; e.render = "stretched"; e.stretch = 0.04f;
      e.texture = "spark"; e.intensity = 12; e.gravity = {0, -3, 0}; e.drag = 1.3f; e.softness = 0; e.colorA = hexColor("#ff5a8a"); e.colorB = hexColor("#6ad8ff"); e.maxParticles = 3000;
      e.color = G({{0, "#ffffff", 1}, {0.7f, "#ffffff", 1}, {1, "#ffffff", 0}}); e.light = 10; e.lightRadius = 25; e.lightColor = hexColor("#ffc0e0"); e.lightFlicker = 0.4f; }
  } else if (n == "Waterfall") {
    { auto& e = E("Water"); e.shape = "box"; e.box = {3, 0.05f, 0.3f}; e.offset = {0, 5, 0}; e.direction = {0, 0, 1}; e.rate = 260; e.life = {1.1f, 1.2f}; e.speed = {1, 1.5f}; e.size = {0.08f, 0.14f};
      e.render = "stretched"; e.stretch = 0.06f; e.texture = "soft"; e.blend = "alpha"; e.lit = true; e.gravity = {0, -9.81f, 0}; e.color = G({{0, "#e0f0ff", 0.55f}, {1, "#d0e8ff", 0.35f}}); e.maxParticles = 3000; e.softness = 0.2f; }
    { auto& e = E("Mist"); e.shape = "box"; e.box = {3.5f, 0.2f, 1}; e.offset = {0, 0.3f, 1.2f}; e.rate = 18; e.life = {2, 3.5f}; e.speed = {0.4f, 1}; e.spread = 50; e.size = {0.8f, 1.3f}; e.sizeOverLife = C({{0, 0.5f}, {1, 2.2f}});
      e.blend = "alpha"; e.texture = "smokesheet"; e.lit = true; e.drag = 0.6f; e.noise = 0.4f; e.color = G({{0, "#ffffff", 0}, {0.2f, "#f0f6ff", 0.35f}, {1, "#ffffff", 0}}); }
  } else { auto& e = E("Emitter"); e.color = G({{0, "#ffffff", 0}, {0.1f, "#ffffff", 1}, {1, "#ffffff", 0}}); }
  return s;
}

/* ------------------------------------------------------------------ simulation */
static inline float rnd(uint32_t& s) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) * (1.f / 16777216.f); }
static inline float rr(uint32_t& s, glm::vec2 v) { return v.x + (v.y - v.x) * rnd(s); }
static glm::vec3 randDir(uint32_t& s) { float z = rnd(s) * 2 - 1, a = rnd(s) * 6.2831853f, r = std::sqrt(std::max(0.f, 1 - z * z)); return {r * std::cos(a), z, r * std::sin(a)}; }
// a random direction within `deg` degrees of d
static glm::vec3 jitter(uint32_t& s, glm::vec3 d, float deg) {
  float L = glm::length(d); if (L < 1e-6f) return randDir(s); d /= L; if (deg <= 0) return d;
  float c = std::cos(glm::radians(std::min(deg, 180.f))); float z = 1 - rnd(s) * (1 - c), a = rnd(s) * 6.2831853f, r = std::sqrt(std::max(0.f, 1 - z * z));
  glm::vec3 t = std::abs(d.y) < 0.99f ? glm::normalize(glm::cross(d, glm::vec3(0, 1, 0))) : glm::vec3(1, 0, 0), b = glm::cross(d, t);
  return glm::normalize(t * (r * std::cos(a)) + b * (r * std::sin(a)) + d * z); }
// a smooth swirling field without divergence-looking sinks (sums of sines, curl of a potential): cheap "curl noise"
static glm::vec3 curl(glm::vec3 p, float t) {
  glm::vec3 a(std::sin(p.y * 1.7f + t * 0.9f + 1.3f) + std::sin(p.z * 2.3f - t * 0.6f) * 0.5f, std::sin(p.z * 1.9f + t * 1.1f + 4.1f) + std::sin(p.x * 2.1f + t * 0.7f) * 0.5f,
              std::sin(p.x * 1.6f + t * 0.8f + 2.7f) + std::sin(p.y * 2.6f - t * 0.9f) * 0.5f);
  glm::vec3 b(std::cos(p.z * 1.3f - t * 0.5f + 0.7f), std::cos(p.x * 1.4f + t * 0.6f + 2.2f), std::cos(p.y * 1.2f - t * 0.4f + 5.1f));
  return glm::vec3(a.x - b.y, a.y - b.z, a.z - b.x) * 0.5f; }

VfxWorld::Inst* VfxWorld::find(int id) { for (auto& s : inst_) if (s.id == id) return &s; return nullptr; }
const VfxWorld::Inst* VfxWorld::find(int id) const { for (auto& s : inst_) if (s.id == id) return &s; return nullptr; }
void VfxWorld::reset(Inst& s) {
  s.age = 0; s.em.assign(s.sys.emitters.size(), Em()); for (size_t e = 0; e < s.em.size(); e++) s.em[e].rng = 0x9E3779B9u ^ (uint32_t)(s.id * 7919 + e * 104729 + 1); s.first = true;
  float pre = 0; for (auto& e : s.sys.emitters) pre = std::max(pre, e.prewarm);
  if (pre > 0) { float st = 1.f / 30; for (float t = 0; t < pre; t += st) step(s, st, nullptr); }
}
int VfxWorld::spawn(const VfxSystem& sys, const glm::mat4& xf, const VfxParams& prm, bool autoRemove) {
  Inst s; s.id = next_++; s.sys = sys; s.xf = s.prevXf = xf; s.prm = prm; s.autoRemove = autoRemove; inst_.push_back(std::move(s)); reset(inst_.back()); inst_.back().prevXf = xf; return inst_.back().id; }
void VfxWorld::setTransform(int id, const glm::mat4& xf) { if (Inst* s = find(id)) s->xf = xf; }
void VfxWorld::setParams(int id, const VfxParams& p) { if (Inst* s = find(id)) s->prm = p; }
void VfxWorld::setActive(int id, bool on) { Inst* s = find(id); if (!s || s->active == on) return; s->active = on;
  if (on) { s->age = 0; for (size_t e = 0; e < s->em.size(); e++) { Em& m = s->em[e]; m.t = 0; m.acc = 0; m.burst = 0; m.loops = 0; m.done = false; } } }
void VfxWorld::restart(int id) { if (Inst* s = find(id)) { s->active = true; reset(*s); } }
void VfxWorld::kill(int id) { inst_.erase(std::remove_if(inst_.begin(), inst_.end(), [&](const Inst& s) { return s.id == id; }), inst_.end()); }
bool VfxWorld::alive(int id) const { return find(id) != nullptr; }
bool VfxWorld::active(int id) const { const Inst* s = find(id); return s && s->active; }
void VfxWorld::clear() { inst_.clear(); }
bool VfxWorld::done(const Inst& s) {   // emitters that only spawn from events (rate 0, no bursts) wait for others: they don't keep it going
  for (size_t e = 0; e < s.em.size(); e++) { if (!s.em[e].p.empty()) return false; const VfxEmitter& E = s.sys.emitters[e];
    if (s.active && E.enabled && !s.em[e].done && (E.rate > 0 || !E.bursts.empty() || E.perMetre > 0)) return false; }
  return true; }
bool VfxWorld::finished(int id) const { const Inst* s = find(id); return !s || done(*s); }
int VfxWorld::particles() const { int n = 0; for (auto& s : inst_) for (auto& e : s.em) n += (int)e.p.size(); return n; }
int VfxWorld::particles(int id) const { const Inst* s = find(id); int n = 0; if (s) for (auto& e : s->em) n += (int)e.p.size(); return n; }

static float scaleOf(const glm::mat4& m) { return (glm::length(glm::vec3(m[0])) + glm::length(glm::vec3(m[1])) + glm::length(glm::vec3(m[2]))) / 3.f; }

// n new particles of emitter e. at: an event's place (world), else the system's shape; frac0: where in this frame the first is born (0..1, trails)
void VfxWorld::emit(Inst& s, int ei, int n, float dt, const glm::vec3* at, const glm::vec3* atVel, float frac0) {
  if (ei < 0 || ei >= (int)s.sys.emitters.size() || n <= 0) return;
  const VfxEmitter& e = s.sys.emitters[ei]; Em& m = s.em[ei]; if (!e.enabled) return;
  n = std::min(n, e.maxParticles - (int)m.p.size()); if (n <= 0) return;
  uint32_t& r = m.rng; float sc = scaleOf(s.xf);
  for (int i = 0; i < n; i++) {
    float u = n > 1 ? frac0 + (1 - frac0) * (float)i / n : frac0;   // spread along the frame: smooth trails from moving systems
    glm::vec3 pos(0), dir = e.direction; float arc = glm::radians(e.arc);
    if (e.shape == "sphere") { glm::vec3 d = randDir(r); if (e.arc < 360) { float a = rnd(r) * arc; float h = std::sqrt(std::max(0.f, 1 - d.y * d.y)); d = {h * std::cos(a), d.y, h * std::sin(a)}; }
      pos = d * e.radius * (e.surface ? 1.f : std::cbrt(rnd(r))); dir = d; }   // out of the sphere
    else if (e.shape == "box") { if (e.surface) { int f = (int)(rnd(r) * 6); glm::vec3 q(rnd(r) - 0.5f, rnd(r) - 0.5f, rnd(r) - 0.5f); q[f % 3] = f < 3 ? -0.5f : 0.5f; pos = q * e.box; }
      else pos = glm::vec3(rnd(r) - 0.5f, rnd(r) - 0.5f, rnd(r) - 0.5f) * e.box; }
    else if (e.shape == "cone") { glm::vec3 ax = glm::length(e.direction) > 1e-4f ? glm::normalize(e.direction) : glm::vec3(0, 1, 0); dir = jitter(r, ax, e.angle);
      if (e.radius > 0 && e.angle < 179) { glm::vec3 t = std::abs(ax.y) < 0.99f ? glm::normalize(glm::cross(ax, glm::vec3(0, 1, 0))) : glm::vec3(1, 0, 0), b = glm::cross(ax, t);
        float a = rnd(r) * arc, rad = e.radius * (e.surface ? 1.f : std::sqrt(rnd(r))) * 0.15f; pos = (t * std::cos(a) + b * std::sin(a)) * rad; } }
    else if (e.shape == "ring" || e.shape == "disc") { float a = rnd(r) * arc, rad = e.shape == "ring" || e.surface ? e.radius : e.radius * std::sqrt(rnd(r)); pos = {std::cos(a) * rad, 0, std::sin(a) * rad};
      if (glm::length(e.direction) < 1e-4f) dir = glm::normalize(pos + glm::vec3(0, 1e-4f, 0)); }
    else if (e.shape == "line") pos = {(rnd(r) * 2 - 1) * e.radius, 0, 0};
    if (e.shape != "cone") dir = glm::length(dir) > 1e-4f ? jitter(r, dir, e.spread) : (e.spread > 0 ? randDir(r) : glm::vec3(0));
    pos += e.offset;
    glm::vec3 vel = dir * rr(r, e.speed) * s.prm.speed;
    // born u of the way through this step: it moves only for the rest of it (no rows of particles when frames are long)
    P p; p.age = -u * dt; p.life = std::max(rr(r, e.life), 0.01f); p.size = rr(r, e.size) * s.prm.size; p.rot = glm::radians(rr(r, e.rotation)); p.spin = glm::radians(rr(r, e.spin)); p.seed = (uint32_t)(rnd(r) * 4294967000.f);
    p.tint = glm::mix(e.colorA, e.colorB, rnd(r)); int frames = std::max(e.cols * e.rows, 1); p.frame = e.randomFrame ? std::floor(rnd(r) * frames) : 0;
    if (at) { glm::mat3 R = glm::mat3(s.xf) / std::max(sc, 1e-6f); p.pos = *at + R * (pos * sc); p.vel = R * vel * sc; if (atVel) p.vel += *atVel * e.inheritVelocity; if (e.localSpace) { glm::mat4 inv = glm::inverse(s.xf); p.pos = glm::vec3(inv * glm::vec4(p.pos, 1)); p.vel = glm::mat3(inv) * p.vel; } }
    else if (e.localSpace) { p.pos = pos; p.vel = vel; }
    else { glm::mat4 X = s.prevXf + (s.xf - s.prevXf) * u;   // where the system was when it was born (moving systems leave an even trail)
      p.pos = glm::vec3(X * glm::vec4(pos, 1)); p.vel = glm::mat3(X) * vel + s.vel * e.inheritVelocity; p.size *= sc; }
    { float back = u * dt; glm::vec3 acc = (e.gravity + e.wind) * (e.localSpace ? 1.f : sc); p.vel -= acc * back; p.pos -= p.vel * back + 0.5f * acc * back * back; }   // as it was when this step began
    m.p.push_back(p);
  }
}

void VfxWorld::step(Inst& s, float dt, const HitFn& hit) {
  s.age += dt; glm::vec3 origin(s.xf[3]); float sc = scaleOf(s.xf);
  float moved = s.first ? 0.f : glm::length(origin - glm::vec3(s.prevXf[3]));
  s.vel = s.first || dt <= 0 ? glm::vec3(0) : (origin - glm::vec3(s.prevXf[3])) / dt;
  struct Ev { int em, n; glm::vec3 p, v; }; std::vector<Ev> ev;
  for (size_t ei = 0; ei < s.sys.emitters.size(); ei++) {
    const VfxEmitter& e = s.sys.emitters[ei]; Em& m = s.em[ei];
    // ---- spawn
    if (e.enabled && s.active && !m.done && s.age > e.delay) {
      float run = std::min(dt, s.age - e.delay); m.t += run;
      float want = e.rate * s.prm.rate * run + e.perMetre * s.prm.rate * moved; m.acc += want; int n = (int)m.acc; m.acc -= n;
      if (n > 0) emit(s, (int)ei, n, run, nullptr, nullptr, 0);
      for (;;) { while (m.burst < e.bursts.size() && e.bursts[m.burst].x <= m.t) { int c = (int)std::lround(e.bursts[m.burst].y * s.prm.rate); emit(s, (int)ei, c, 0, nullptr, nullptr, 1); m.burst++; }
        if (m.t < e.duration) break;
        if (e.loop) { m.t -= e.duration; m.burst = 0; m.loops++; if (e.duration <= 0.011f) break; } else { m.done = true; break; } }
    }
    // ---- move
    float scl = e.localSpace ? 1.f : sc; glm::vec3 vAx = glm::length(e.vortexAxis) > 1e-5f ? glm::normalize(e.vortexAxis) : glm::vec3(0, 1, 0);
    glm::vec3 center = e.localSpace ? glm::vec3(0) : origin; glm::mat3 R = e.localSpace ? glm::mat3(1) : glm::mat3(s.xf) / std::max(sc, 1e-6f);
    glm::vec3 axW = glm::normalize(R * vAx), attW = e.localSpace ? e.attractTo : glm::vec3(s.xf * glm::vec4(e.attractTo, 1));
    float dragK = std::exp(-e.drag * dt); bool forces = e.noise > 0 || e.vortex != 0 || e.attract != 0;
    glm::vec3 acc = (e.gravity + e.wind) * scl;
    for (auto& p : m.p) {
      p.age += dt; if (p.age >= p.life) continue;
      p.vel += acc * dt;
      if (forces) {
        if (e.noise > 0) p.vel += curl(p.pos * e.noiseFreq / std::max(scl, 1e-3f) + glm::vec3((p.seed & 1023) * 0.001f), s.age * 0.7f) * e.noise * scl * dt;
        if (e.vortex != 0) { glm::vec3 d = p.pos - center; d -= axW * glm::dot(d, axW); glm::vec3 t = glm::cross(axW, d); float L = glm::length(t); if (L > 1e-5f) p.vel += t / L * e.vortex * scl * dt; }
        if (e.attract != 0) { glm::vec3 d = attW - p.pos; float L = glm::length(d); if (L > 1e-4f) p.vel += d / L * e.attract * scl * dt; } }
      p.vel *= dragK;
      float k = e.speedOverLife.k.empty() ? 1.f : e.speedOverLife.at(p.age / p.life);
      glm::vec3 to = p.pos + p.vel * k * dt;
      if (e.collide && hit && !e.localSpace) { glm::vec3 hp, hn;
        if (hit(p.pos, to, hp, hn)) { collisions++; hn = glm::length(hn) > 1e-5f ? glm::normalize(hn) : glm::vec3(0, 1, 0);
          if (e.onHit >= 0 && e.onHitCount > 0) ev.push_back({e.onHit, e.onHitCount, hp, p.vel});
          if (e.dieOnHit) { p.pos = hp; p.age = p.life; continue; }
          glm::vec3 vn = hn * glm::dot(p.vel, hn), vt = p.vel - vn; p.vel = vt * (1 - e.friction) - vn * e.bounce; to = hp + hn * 0.005f * scl; } }
      p.pos = to; p.rot += p.spin * dt;
    }
    // ---- die (keeping the order: ribbons go through them oldest first)
    if (e.onDeath >= 0 && e.onDeathCount > 0) for (auto& p : m.p) if (p.age >= p.life) {
        glm::vec3 wp = e.localSpace ? glm::vec3(s.xf * glm::vec4(p.pos, 1)) : p.pos; ev.push_back({e.onDeath, e.onDeathCount, wp, p.vel}); }
    size_t before = m.p.size(); m.p.erase(std::remove_if(m.p.begin(), m.p.end(), [](const P& p) { return p.age >= p.life; }), m.p.end()); deaths += (int)(before - m.p.size());
  }
  for (auto& q : ev) { float rs = s.prm.rate; int c = std::max(1, (int)std::lround(q.n * rs)); emit(s, q.em, c, 0, &q.p, &q.v, 1); }
  s.prevXf = s.xf; s.first = false;
}

void VfxWorld::update(float dt, const HitFn& hit) {
  if (dt <= 0) return; dt = std::min(dt, 0.1f);
  for (auto& s : inst_) { float d = dt * s.prm.timeScale; if (d > 0) step(s, d, hit); else s.prevXf = s.xf; }
  inst_.erase(std::remove_if(inst_.begin(), inst_.end(), [](const Inst& s) { return s.autoRemove && done(s); }), inst_.end());
}

/* ------------------------------------------------------------------ drawing */
static glm::vec3 lin3(glm::vec3 c) { auto f = [](float x) { return x <= 0.04045f ? x / 12.92f : std::pow((x + 0.055f) / 1.055f, 2.4f); }; return {f(c.r), f(c.g), f(c.b)}; }
void VfxWorld::draw(Frame& f, const glm::vec3& camPos, const glm::vec3& camFwd) const {
  for (auto& s : inst_) {
    glm::vec3 tint = lin3(s.prm.tint); float sc = scaleOf(s.xf);
    for (size_t ei = 0; ei < s.sys.emitters.size(); ei++) {
      const VfxEmitter& e = s.sys.emitters[ei]; const Em& m = s.em[ei]; if (!e.enabled || m.p.empty()) continue;
      VfxDraw d; d.additive = e.blend != "alpha"; d.lit = e.lit; d.soft = e.softness; d.camFade = e.cameraFade; d.stretch = e.stretch; d.facing = e.facing;
      d.mode = e.render == "stretched" ? 1 : e.render == "flat" ? 2 : e.render == "ribbon" ? 3 : 0; d.texName = e.texture; d.cols = e.cols; d.rows = e.rows;
      int bc = 1, br = 1; if (vfxIsBuiltin(e.texture)) { d.tex = vfxBuiltinTexture(e.texture, &bc, &br); if (e.cols == 1 && e.rows == 1) { d.cols = bc; d.rows = br; } }
      else if (!e.texture.empty() && glGenTextures) { const Texture* t = texture(e.texture, true); d.tex = t && t->ok ? t->id : vfxBuiltinTexture("soft"); }   // a picture of the project
      int frames = d.cols * d.rows; glm::vec3 sum(0); float lightW = 0;
      auto world = [&](const P& p) { return e.localSpace ? glm::vec3(s.xf * glm::vec4(p.pos, 1)) : p.pos; };
      auto wvel = [&](const P& p) { return e.localSpace ? glm::mat3(s.xf) * p.vel : p.vel; };
      std::vector<int> order(m.p.size()); std::iota(order.begin(), order.end(), 0);
      if (!d.additive && d.mode != 3) { std::vector<float> dist(m.p.size()); for (size_t i = 0; i < m.p.size(); i++) dist[i] = glm::dot(world(m.p[i]) - camPos, camFwd);
        std::sort(order.begin(), order.end(), [&](int a, int b) { return dist[a] > dist[b]; }); }
      auto look = [&](const P& p, glm::vec4& col, float& size, float& frame) {
        float t = std::clamp(p.age / p.life, 0.f, 1.f); glm::vec4 g = e.color.at(t);
        col = glm::vec4(lin3(glm::vec3(g)) * lin3(p.tint) * tint * e.intensity, g.a * s.prm.alpha);
        size = p.size * e.sizeOverLife.at(t) * (e.localSpace ? sc : 1.f);
        frame = frames > 1 ? (e.fps > 0 ? std::fmod(p.frame + p.age * e.fps, (float)frames) : (e.randomFrame ? p.frame : t * (frames - 1))) : 0; };
      if (d.mode == 3) {   // ribbon: a strip through the particles, oldest first, turned to the camera
        int n = (int)m.p.size(); if (n < 2) continue; d.data.reserve((size_t)(n - 1) * 6 * 9);
        std::vector<glm::vec3> P(n); for (int i = 0; i < n; i++) P[i] = world(m.p[i]);
        auto side = [&](int i, float w) { glm::vec3 t = P[std::min(i + 1, n - 1)] - P[std::max(i - 1, 0)]; glm::vec3 v = camPos - P[i]; glm::vec3 sd = glm::cross(t, v); float L = glm::length(sd);
          return L > 1e-6f ? sd / L * w * 0.5f : glm::vec3(0); };
        std::vector<glm::vec3> A(n), B(n); std::vector<glm::vec4> Cc(n); std::vector<float> U(n);
        for (int i = 0; i < n; i++) { float sz, fr; look(m.p[i], Cc[i], sz, fr); glm::vec3 sd = side(i, sz); A[i] = P[i] - sd; B[i] = P[i] + sd; U[i] = std::clamp(m.p[i].age / m.p[i].life, 0.f, 1.f); sum += P[i]; lightW += Cc[i].a; }
        auto V = [&](glm::vec3 p, float u, float v, glm::vec4 c) { d.data.insert(d.data.end(), {p.x, p.y, p.z, u, v, c.r, c.g, c.b, c.a}); };
        for (int i = 0; i + 1 < n; i++) { V(A[i], U[i], 0, Cc[i]); V(B[i], U[i], 1, Cc[i]); V(B[i + 1], U[i + 1], 1, Cc[i + 1]); V(A[i], U[i], 0, Cc[i]); V(B[i + 1], U[i + 1], 1, Cc[i + 1]); V(A[i + 1], U[i + 1], 0, Cc[i + 1]); }
        d.count = (int)(d.data.size() / 9);
      } else {
        d.data.reserve(m.p.size() * 16);
        for (int i : order) { const P& p = m.p[i]; glm::vec4 col; float sz, fr; look(p, col, sz, fr); if (col.a <= 0.0005f || sz <= 0) continue;
          glm::vec3 w = world(p), v = wvel(p); sum += w; lightW += col.a;
          d.data.insert(d.data.end(), {w.x, w.y, w.z, sz, col.r, col.g, col.b, col.a, v.x, v.y, v.z, p.rot, fr, 0, 0, 0}); }
        d.count = (int)(d.data.size() / 16);
      }
      if (!d.count) continue;
      glm::vec3 c = sum / (float)std::max<size_t>(m.p.size(), 1); d.dist = glm::dot(c - camPos, camFwd);
      if (e.light > 0 && lightW > 0) {   // light at the middle of the particles, as strong as they are many and bright (and flickering)
        LightItem L; L.type = 1; L.pos = c; L.color = e.lightColor * s.prm.tint; float fl = 1 - e.lightFlicker * (0.5f + 0.5f * std::sin(s.age * 17.3f + ei) * std::sin(s.age * 7.1f + 1.3f));
        L.intensity = e.light * std::min(1.f, lightW / 8.f) * fl * sc * sc; L.range = e.lightRadius * sc; f.lights.push_back(L); }
      f.vfx.push_back(std::move(d));
    }
  }
}

/* ------------------------------------------------------------------ built-in pictures */
const std::vector<std::string>& vfxBuiltinTextures() { static const std::vector<std::string> v = {"soft", "dot", "smoke", "spark", "star", "flare", "ring", "fire", "smokesheet"}; return v; }
bool vfxIsBuiltin(const std::string& n) { for (auto& b : vfxBuiltinTextures()) if (b == n) return true; return false; }
static float h2(int x, int y, int s) { uint32_t h = (uint32_t)(x * 374761393 + y * 668265263 + s * 2147483647); h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xffffff) / 16777215.f; }
static float vnoise(float x, float y, int s) { int xi = (int)std::floor(x), yi = (int)std::floor(y); float fx = x - xi, fy = y - yi; fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
  float a = h2(xi, yi, s), b = h2(xi + 1, yi, s), c = h2(xi, yi + 1, s), d = h2(xi + 1, yi + 1, s); return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy; }
static float fbm(float x, float y, int s, int oct = 5) { float v = 0, a = 0.5f, f = 1; for (int i = 0; i < oct; i++) { v += vnoise(x * f, y * f, s + i * 17) * a; f *= 2.03f; a *= 0.5f; } return v; }
static float sstep(float a, float b, float x) { float t = std::clamp((x - a) / (b - a), 0.f, 1.f); return t * t * (3 - 2 * t); }
unsigned vfxBuiltinTexture(const std::string& name, int* cols, int* rows) {
  if (cols) *cols = 1; if (rows) *rows = 1;
  bool sheet = name == "fire" || name == "smokesheet"; if (sheet) { if (cols) *cols = 8; if (rows) *rows = 8; }
  static std::map<std::string, unsigned> made; auto it = made.find(name); if (it != made.end()) return it->second;
  if (!glGenTextures || !vfxIsBuiltin(name)) return 0;
  int S = sheet ? 64 : 128, N = sheet ? 8 : 1, W = S * N; std::vector<unsigned char> px((size_t)W * W * 4);
  for (int fy = 0; fy < N; fy++) for (int fx = 0; fx < N; fx++) { int fi = fy * N + fx; float tt = (float)fi / (N * N);
    for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
      float u = (x + 0.5f) / S * 2 - 1, v = 1 - (y + 0.5f) / S * 2, r = std::sqrt(u * u + v * v); float a = 0, l = 1;
      if (name == "soft") { float q = std::max(0.f, 1 - r * r); a = q * q; }
      else if (name == "dot") a = 1 - sstep(0.55f, 1.f, r);
      else if (name == "smoke") { float n = fbm(u * 2.2f + 7, v * 2.2f + 3, 11); a = std::max(0.f, 1 - r) * sstep(0.2f, 0.75f, n + 0.35f * (1 - r)); a = std::pow(std::clamp(a * 1.6f, 0.f, 1.f), 1.2f); l = 0.75f + 0.25f * n; }
      else if (name == "spark") { a = std::exp(-u * u * 40) * std::exp(-v * v * 1.6f) * (1 - sstep(0.85f, 1.f, std::abs(v))); }
      else if (name == "star") { float core = std::exp(-r * r * 18), rays = std::exp(-std::abs(u) * 26) * std::exp(-v * v * 2.5f) + std::exp(-std::abs(v) * 26) * std::exp(-u * u * 2.5f); a = std::min(1.f, core + rays * 0.8f) * (1 - sstep(0.85f, 1.f, r)); }
      else if (name == "flare") { a = std::min(1.f, std::exp(-r * r * 9) + 0.35f * std::exp(-r * r * 2.5f)) * (1 - sstep(0.8f, 1.f, r)); }
      else if (name == "ring") { float d = std::abs(r - 0.78f); a = std::exp(-d * d * 260) * (1 - sstep(0.95f, 1.f, r)); }
      else if (name == "fire") {   // a flame over time: a tongue narrowing upwards, bent by noise rising through it (brighter at its heart)
        float yy = (v + 1) * 0.5f; float n = fbm(u * 2.f + 1.3f, yy * 2.2f - tt * 4.f, 5), n2 = fbm(u * 4.5f + 7.1f, yy * 4.f - tt * 8.f, 9, 4);
        float uw = u + (n - 0.5f) * 1.2f * yy + (n2 - 0.5f) * 0.35f * yy, wd = 0.62f * std::pow(std::max(1 - yy, 0.f), 0.8f) + 0.04f;
        float field = 1 - std::abs(uw) / std::max(wd, 1e-3f) - (n2 - 0.5f) * 0.6f * yy;
        a = std::clamp(field * 1.6f, 0.f, 1.f) * sstep(0.f, 0.1f, yy) * (1 - sstep(0.8f, 1.f, yy + (n - 0.5f) * 0.4f)) * (1 - sstep(0.88f, 1.f, std::abs(u)));
        l = std::clamp(0.35f + 0.9f * field * (1 - yy * 0.6f), 0.f, 1.f); }
      else if (name == "smokesheet") {   // a billowing puff that turns, grows and thins over the 64 frames, lit a little from above
        float ang = tt * 1.4f, ca = std::cos(ang), sa = std::sin(ang); float ru = u * ca - v * sa, rv = u * sa + v * ca; float n = fbm(ru * 2.2f + 3, rv * 2.2f + 9, 23, 6);
        float edge = 0.58f + 0.3f * tt, d = 1 - r / edge * 0.9f + (n - 0.5f) * 0.8f; a = sstep(0.f, 0.75f, d) * (1 - 0.4f * tt) * (1 - sstep(0.72f, 1.f, r)); l = (0.6f + 0.4f * n) * (0.85f + 0.15f * v); }
      size_t o = (((size_t)(fy * S + y)) * W + (fx * S + x)) * 4; unsigned char L = (unsigned char)std::lround(std::clamp(l, 0.f, 1.f) * 255), A = (unsigned char)std::lround(std::clamp(a, 0.f, 1.f) * 255);
      px[o] = px[o + 1] = px[o + 2] = L; px[o + 3] = A; } }
  unsigned t = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, W, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  if (sheet) glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5);   // frames don't bleed into each other in the small mip levels
  glGenerateMipmap(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, 0); made[name] = t; return t;
}
}
