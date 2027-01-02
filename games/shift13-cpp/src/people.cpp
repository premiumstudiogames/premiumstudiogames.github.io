#include "people.h"
#include "sound.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <memory>

namespace tlr {
namespace {
constexpr float PI = 3.14159265f;
const glm::vec3 COUNTER(2.85f, 0, 1.6f);
const float AISLE[4] = {-6.4f, -3.9f, -1.3f, 1.75f};
const glm::vec3 SHIRTS[8] = {{.55f, .12f, .1f}, {.12f, .22f, .45f}, {.8f, .78f, .72f}, {.2f, .32f, .2f}, {.45f, .35f, .22f}, {.15f, .15f, .17f}, {.6f, .5f, .3f}, {.35f, .2f, .4f}};
}
bool People::init(const std::string& file) {
  model_ = pge::model(file); if (!model_ || !model_->ok()) return false;
  aIdle = model_->anim("Idle"); aWalk = model_->anim("Walk");
  for (int i = 0; i < (int)model_->nodes.size(); i++) { const std::string& n = model_->nodes[i].name; if (n == "Head") head_ = i;
    if (n == "LowerArm_L" || n == "LowerArm_R") tall_.push_back({i, glm::vec3(.9f, 1.3f, .9f)}); if (n == "Neck") tall_.push_back({i, glm::vec3(.9f, 1.5f, .9f)}); if (n == "Head") tall_.push_back({i, glm::vec3(.85f)}); }
  return true; }

int People::spawn(int kind, int seed) {
  Person q; q.kind = kind; q.color = SHIRTS[(seed * 5 + 3) % 8]; q.line = seed;
  if (model_ && aIdle >= 0) { q.anim.setSpace({{aIdle, 0.f}, {aWalk, 1.4f}}, 0, 0); q.anim.phase = (seed % 10) / 10.f; q.anim.playing = true; }
  if (kind <= 2) { const float sx = seed % 2 ? -16.f : 16.f; q.p = {sx, 0, 25}; const float a = AISLE[(seed * 3 + 1) % 4], bz = -2.6f + (float)((seed * 7) % 5) * 1.1f;
    q.path = {{sx * .35f, 0, 16}, {0, 0, 9.5f}, {0, 0, 7}, {.4f, 0, 4.9f}, {a, 0, 3.9f}, {a, 0, bz}}; q.browse = 7 + (seed % 5) * 1.5f; q.st = 0;
    if (kind == 1) q.color = glm::vec3(.62f, .63f, .66f); }
  else if (kind == 3) { q.p = {-3.6f, 0, 6.75f}; q.yaw = PI; q.st = 5; q.color = glm::vec3(.75f, .72f, .68f); }
  else if (kind == 4) { q.p = {-7.5f, .12f, .2f}; q.yaw = PI / 2; q.st = 5; q.color = glm::vec3(.01f); }
  else { q.p = {-3.9f, 0, 3.9f}; q.path = {{-3.9f, 0, -4.4f}, {1.75f, 0, -4.4f}, {1.75f, 0, 3.9f}, {-6.4f, 0, 3.9f}, {-6.4f, 0, -4.4f}, {-3.9f, 0, -4.4f}, {-3.9f, 0, 3.9f}}; q.st = 0; q.color = glm::vec3(.01f); if (model_) q.anim.scaled = tall_; }
  if (kind == 1 && model_) q.anim.scaled = {{head_, glm::vec3(.96f, 1.04f, .96f)}};
  v.push_back(q); return (int)v.size() - 1; }

int People::atCounter() const { for (int i = 0; i < (int)v.size(); i++) if (v[i].st == 3) return i; return -1; }
bool People::counterBusy() const { for (const Person& q : v) if (q.kind <= 2 && (q.st == 2 || q.st == 3)) return true; return false; }
bool People::nearFront() const { for (const Person& q : v) if (q.st != 6 && q.st != 5 && std::fabs(q.p.x) < 2.2f && std::fabs(q.p.z - 6.05f) < 2.4f) return true; return false; }
void People::leave(int i) { if (i < 0 || i >= (int)v.size()) return; Person& q = v[i]; const float sx = q.line % 2 ? 16.f : -16.f;
  q.path = {{1.9f, 0, 3.9f}, {.3f, 0, 5.0f}, {0, 0, 7}, {0, 0, 9.5f}, {sx * .35f, 0, 16}, {sx, 0, 25}}; q.wp = 0; q.st = 4; }

void People::tick(float dt, const glm::vec3& player, Sound& snd) {
  (void)player;
  for (Person& q : v) { if (q.st == 6) continue; q.t += dt;
    const bool walking = (q.st == 0 || q.st == 2 || q.st == 4) && q.wp < (int)q.path.size();
    if (walking) { const glm::vec3 to = q.path[q.wp] - q.p; const float d = glm::length(glm::vec2(to.x, to.z)); const float sp = q.kind == 5 ? .75f : q.kind == 1 ? 1.05f : 1.25f;
      if (d < .12f) { q.wp++; }
      else { const float want = std::atan2(to.x, to.z); q.yaw += std::remainder(want - q.yaw, 2 * PI) * std::min(1.f, dt * 7); const float z0 = q.p.z;
        q.p += glm::vec3(to.x, 0, to.z) / d * std::min(d, sp * dt); q.speed += (sp - q.speed) * std::min(1.f, dt * 6);
        if (q.kind != 1 && (z0 - 6.05f) * (q.p.z - 6.05f) < 0) snd.play("chime", .55f, nullptr);   // the door's chime (for the living)
        q.stepT -= dt; if (q.stepT <= 0 && q.kind != 1) { q.stepT = q.kind == 5 ? .8f : .55f; const glm::vec3 at = q.p + glm::vec3(0, .1f, 0); snd.play("step" + std::to_string((int)(q.t * 7) % 4) + (q.p.z < 6 ? "s" : ""), q.kind == 5 ? .7f : .3f, &at, q.kind == 5 ? .6f : 1.f); } } }
    else q.speed += (0 - q.speed) * std::min(1.f, dt * 6);
    if (q.st == 0 && q.wp >= (int)q.path.size()) { q.st = 1; q.wait = 0; }
    if (q.st == 1) { const float a = q.p.x; const float want = a < -6 ? -PI / 2 : a > 1.5f ? -PI / 2 : (q.line % 2 ? PI / 2 : -PI / 2); q.yaw += std::remainder(want - q.yaw, 2 * PI) * std::min(1.f, dt * 4);
      q.browse -= dt; if (q.browse <= 0) { if (q.kind <= 2) { bool other = false; for (const Person& o : v) if (&o != &q && o.kind <= 2 && (o.st == 2 || o.st == 3)) other = true;
          if (other) q.browse = 3; else { q.path = {{q.p.x, 0, 3.9f}, {1.9f, 0, 3.9f}, COUNTER}; q.wp = 0; q.st = 2; } } } }
    if (q.st == 2 && q.wp >= (int)q.path.size()) { q.st = 3; q.wait = 0; }
    if (q.st == 3) { q.yaw += std::remainder(PI / 2 - q.yaw, 2 * PI) * std::min(1.f, dt * 5); q.wait += dt; }
    if (q.st == 4 && q.wp >= (int)q.path.size()) q.st = 6;
    if (q.kind == 5 && q.wp >= (int)q.path.size()) q.wp = 0;   // round and round the aisles
    if (model_ && q.anim.playing) { q.anim.setSpace({{aIdle, 0.f}, {aWalk, 1.4f}}, q.speed, .15f); q.anim.advance(*model_, dt * (q.kind == 1 ? .35f : 1.f)); } }
  v.erase(std::remove_if(v.begin(), v.end(), [](const Person& q) { return q.st == 6; }), v.end());
}

void People::prep(Person& q) const { if (model_ && aIdle >= 0) { q.anim.setSpace({{aIdle, 0.f}, {aWalk, 1.4f}}, 0, 0); q.anim.phase = (q.line % 10) / 10.f; q.anim.playing = true; if (q.kind == 5) q.anim.scaled = tall_; } q.pz = q.p.z; }
void People::animOne(Person& q, float dt) const { if (model_ && q.anim.playing) { q.anim.setSpace({{aIdle, 0.f}, {aWalk, 1.4f}}, q.speed, .15f); q.anim.advance(*model_, dt * (q.kind == 1 ? .35f : 1.f)); } }
void People::animate(float dt, Sound& snd) {
  for (Person& q : v) { q.t += dt;
    if (q.kind != 1 && (q.pz - 6.05f) * (q.p.z - 6.05f) < 0) snd.play("chime", .55f, nullptr);
    if (q.speed > .4f && q.kind != 1) { q.stepT -= dt; if (q.stepT <= 0) { q.stepT = q.kind == 5 ? .8f : .55f; const glm::vec3 at = q.p + glm::vec3(0, .1f, 0); snd.play("step" + std::to_string((int)(q.t * 7) % 4) + (q.p.z < 6 ? "s" : ""), q.kind == 5 ? .7f : .3f, &at, q.kind == 5 ? .6f : 1.f); } }
    q.pz = q.p.z; animOne(q, dt); } }
void People::draw(pge::Frame& f, bool cctv) const {
  if (!model_ || !model_->ok()) return; f.keep.push_back(model_);
  for (const Person& q : v) { if (q.st == 6) continue; if (cctv && (q.kind == 1 || q.kind >= 3)) continue;   // the cameras see only the living
    drawOne(f, q); } }
void People::drawOne(pge::Frame& f, const Person& q) const {
  if (!model_ || !model_->ok()) return; f.keep.push_back(model_); {
    const float sc = q.kind == 3 ? .62f : q.kind == 4 ? .68f : q.kind == 5 ? 1.22f : q.kind == 1 ? 1.03f : .97f + (q.line % 3) * .025f;
    glm::mat4 W = glm::translate(glm::mat4(1), q.p) * glm::rotate(glm::mat4(1), q.yaw, {0, 1, 0});
    if (q.kind == 4) W = W * glm::translate(glm::mat4(1), glm::vec3(0, -.05f, -.05f)) * glm::rotate(glm::mat4(1), .35f, {1, 0, 0});   // hunched in the cold
    W = W * glm::scale(glm::mat4(1), glm::vec3(sc * (q.kind == 5 ? .82f : 1.f), sc, sc * (q.kind == 5 ? .82f : 1.f)));
    auto pose = std::make_shared<std::vector<glm::mat4>>(); pge::ModelPose mp; pge::poseModel(*model_, &q.anim, mp); *pose = mp.joints; f.bones.push_back(pose);
    for (const pge::ModelPrim& pr : model_->prims) { if (pr.node < 0) continue; pge::DrawItem d; d.mesh = &pr.gpu;
      if (pr.skin >= 0 && !model_->skins[pr.skin].joints.empty()) { d.model = W; d.bones = pose->data() + mp.skinAt[pr.skin]; d.boneCount = (int)model_->skins[pr.skin].joints.size(); } else d.model = W * mp.world[pr.node];
      d.color = q.color; d.rough = .85f; d.linear = true; if (q.kind == 4 || q.kind == 5) { d.color = glm::vec3(0); d.emissive = glm::vec3(.001f); d.unlit = true; }
      f.draws.push_back(d); }
    if ((q.kind == 4 || q.kind == 5 || q.kind == 3) && head_ >= 0) { const glm::vec3 hp(mp.world[head_][3]);   // eyes that catch the light
      for (float s : {-1.f, 1.f}) { pge::DrawItem d; d.mesh = &pge::primitive("Sphere"); d.model = glm::scale(glm::translate(W, hp + glm::vec3(s * .036f, .055f, .1f)), glm::vec3(.022f, .014f, .012f));
        d.color = glm::vec3(0); d.emissive = q.kind == 3 ? glm::vec3(1.5f) : glm::vec3(9, 8.4f, 7.5f); d.unlit = true; d.castShadow = false; f.draws.push_back(d); } } }
}
}  // namespace tlr
