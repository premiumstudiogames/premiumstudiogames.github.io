#include "enemies.h"
#include "mall.h"
using tlr::FH;
#include "sound.h"
#include "weapons.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <random>
#include <cstdio>
#include <cstdlib>

namespace tlr {
namespace {
std::mt19937 g_r(7);
float rr(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_r); }
constexpr float PI = 3.14159265f;
bool raySphere(const glm::vec3& o, const glm::vec3& d, const glm::vec3& c, float r, float& t) { const glm::vec3 oc = o - c; const float b = glm::dot(oc, d), cc = glm::dot(oc, oc) - r * r, h = b * b - cc; if (h < 0) return false; t = -b - std::sqrt(h); return t > 0; }
// a ray against an upright capsule (feet at p, height h, radius r)
bool rayCapsule(const glm::vec3& o, const glm::vec3& d, const glm::vec3& p, float h, float r, float& t) {
  const glm::vec2 oc(o.x - p.x, o.z - p.z), dd(d.x, d.z); const float a = glm::dot(dd, dd); float best = 1e9f; bool hit = false;
  if (a > 1e-8f) { const float b = glm::dot(oc, dd), c = glm::dot(oc, oc) - r * r, disc = b * b - a * c; if (disc >= 0) { const float tt = (-b - std::sqrt(disc)) / a; const float y = o.y + d.y * tt; if (tt > 0 && y >= p.y + r && y <= p.y + h - r) { best = tt; hit = true; } } }
  float ts; if (raySphere(o, d, p + glm::vec3(0, r, 0), r, ts) && ts < best) { best = ts; hit = true; } if (raySphere(o, d, p + glm::vec3(0, h - r, 0), r, ts) && ts < best) { best = ts; hit = true; }
  t = best; return hit; }
}  // namespace

bool Enemies::init(const std::string& file) {
  model_ = pge::model(file); if (!model_ || !model_->ok()) return false;
  aIdle = model_->anim("Idle"); aWalk = model_->anim("Walk"); aRun = model_->anim("Run");
  for (int i = 0; i < (int)model_->nodes.size(); i++) { const std::string& n = model_->nodes[i].name; if (n == "Head") head_ = i;
    // not quite human: the forearms a little too long, the head a little too small, the neck stretched
    if (n == "LowerArm_L" || n == "LowerArm_R") stretch_.push_back({i, glm::vec3(.92f, 1.22f, .92f)}); if (n == "Head") stretch_.push_back({i, glm::vec3(.88f)}); if (n == "Neck") stretch_.push_back({i, glm::vec3(.95f, 1.35f, .95f)}); }
  return true; }

void Enemies::setKind(E& e, int k) { e.kind = k; e.size = k == 1 ? .94f : k == 2 ? 1.24f : 1.f; e.pace = k == 1 ? 1.45f : k == 2 ? .72f : 1.f; e.hp = k == 1 ? 60.f : k == 2 ? 260.f : 100.f; }
void Enemies::spawn(const Mall& m) {
  e_.clear(); spots_ = m.enemySpots; if (!model_ || !model_->ok()) return;   // no body to show: no shadows at all (never an invisible one that hits)
  for (const glm::vec3& s : spots_) { E e; e.p = s; e.home = s; e.yaw = rr(0, 2 * PI); e.groan = rr(3, 12);
    if (model_ && aIdle >= 0) { e.anim.setSpace({{aIdle, 0.f}, {aWalk, 1.5f}, {aRun, 5.f}}, 0, 0); e.anim.phase = rr(0, 1); e.anim.playing = true; e.anim.scaled = stretch_; }
    setKind(e, (int)e_.size() % 6 == 5 ? 2 : (int)e_.size() % 4 == 3 ? 1 : 0); e_.push_back(e); } }

int Enemies::alive() const { if (std::getenv("TLR_DBGHIT")) for (auto& e : e_) std::fprintf(stderr, "enemy %.2f %.2f %.2f hp %.0f dead %d aggro %d side %.0f speed %.2f stage %d climb %d\n", e.p.x, e.p.y, e.p.z, e.hp, (int)e.dead, (int)e.aggro, e.side, e.speed, e.stage, e.climb); int n = 0; for (auto& e : e_) if (!e.dead) n++; return n; }
int Enemies::nearest(const glm::vec3& p, float& d) const { int bi = -1; d = 1e9f; for (int i = 0; i < (int)e_.size(); i++) { if (e_[i].dead) continue; const float dd = glm::distance(e_[i].p, p) + std::fabs(e_[i].p.y - p.y) * 3; if (dd < d) { d = dd; bi = i; } } return bi; }

void Enemies::tick(float dt, const glm::vec3& pl, const glm::vec3& eye, const glm::vec3& fwd, int tapes, float red, float heard, Mall& m, Sound& snd, Weapons& w, float& hurt) {
  const float notice = 8 + tapes * 1.6f + red * 10;
  for (E& e : e_) {
    if (e.dead) { e.deadT += dt; e.fall = std::min(1.f, e.fall + dt * 2.2f);
      if (e.deadT > 0.7f && e.deadT - dt <= 0.7f) { w.addDecal(e.p + glm::vec3(0, .012f, 0), glm::vec3(0, 1, 0), 2, 1.3f); snd.play("fall", .8f, &e.p); }
      // the dead get up again later, somewhere you aren't
      if (e.deadT > 38 && !spots_.empty()) { const glm::vec3 s = spots_[(size_t)rr(0, (float)spots_.size() - .01f)]; const glm::vec3 to = s - eye;
        if (glm::length(to) > 22 && (glm::dot(glm::normalize(to), fwd) < .3f || std::fabs(s.y - pl.y) > 3)) { { const int k = e.kind; e = E(); setKind(e, k); } e.p = s; e.home = s; e.yaw = rr(0, 2 * PI); if (aIdle >= 0) { e.anim.setSpace({{aIdle, 0.f}, {aWalk, 1.5f}, {aRun, 5.f}}, 0, 0); e.anim.playing = true; e.anim.scaled = stretch_; } } }
      continue; }
    const glm::vec3 to = pl - e.p; const float dist = glm::length(glm::vec2(to.x, to.z)); const bool sameFloor = std::fabs(to.y) < 2.6f;
    const glm::vec3 toE = e.p + glm::vec3(0, 1.4f, 0) - eye; const float dE = glm::length(toE); const bool seen = dE < 40 && glm::dot(toE / dE, fwd) > .72f;
    float occl; const bool clear = !m.rayHit(eye, toE / dE, dE - .3f, occl);
    e.lit = (seen && clear && dE < 13) ? e.lit + dt : std::max(0.f, e.lit - dt);
    if (!e.aggro && sameFloor && clear && (dist < notice || (heard > .5f && dist < 32) || e.lit > .8f)) { e.aggro = true; if (dist < 20) snd.play("scream", .7f, &e.p, rr(.85f, 1.1f)); }
    const bool oneFloor = !sameFloor && std::fabs(to.y) < FH * 1.4f && !m.stairs.empty();   // you went up or down one floor: it follows by the escalators
    if (e.aggro && ((!sameFloor && !oneFloor) || dist > 34)) { e.cd += dt; if (e.cd > 6) { e.aggro = false; e.cd = 0; } } else if (e.aggro) e.cd = std::max(0.f, e.cd - dt);
    e.flinch = std::max(0.f, e.flinch - dt); e.lunge = std::max(0.f, e.lunge - dt);
    float speed = 0; glm::vec3 goal = e.home;
    if (e.aggro && oneFloor && e.flinch <= 0) {
      const int ef = m.floorAt(e.p.y + .3f); const int dirUp = to.y > 0 ? 1 : -1;
      if (e.climb < 0 || e.climbDir != dirUp) { float best = 1e9f; e.climb = -1; e.climbDir = dirUp; e.stage = 0;
        for (int k = 0; k < (int)m.stairs.size(); k++) { const Mall::Stair& st = m.stairs[k]; if (st.f != (dirUp > 0 ? ef : ef - 1)) continue; const glm::vec3 in = dirUp > 0 ? st.bottom : st.top, out = dirUp > 0 ? st.top : st.bottom;
          const float c = glm::distance(glm::vec2(e.p.x, e.p.z), glm::vec2(in.x, in.z)) + glm::distance(glm::vec2(out.x, out.z), glm::vec2(pl.x, pl.z)); if (c < best) { best = c; e.climb = k; } } }
      if (e.climb >= 0) { const Mall::Stair& st = m.stairs[e.climb]; const glm::vec3 in = dirUp > 0 ? st.bottom : st.top, out = dirUp > 0 ? st.top : st.bottom;
        if (e.stage == 0 && glm::distance(glm::vec2(e.p.x, e.p.z), glm::vec2(in.x, in.z)) < 1.f) e.stage = 1;   // at the foot (or the head): now along it
        goal = e.stage ? glm::vec3(out.x, out.y, in.z) : in; speed = std::min(5.f, (red > .3f ? 4.2f : 2.3f) * e.pace); } }
    else { e.climb = -1; e.stage = 0; }
    if (e.aggro && sameFloor) { goal = pl; speed = std::min(5.f, (red > .3f ? 4.2f : 2.3f) * e.pace); if (dist < 1.25f * e.size) speed = 0; }
    else if (!e.aggro && sameFloor && dist < 26 && !(seen && clear)) { goal = pl; speed = .75f; }   // creeping closer while you look away
    else if (!(e.aggro && oneFloor && e.climb >= 0) && glm::distance(glm::vec2(e.p.x, e.p.z), glm::vec2(e.home.x, e.home.z)) > 1.5f) speed = .9f;
    if (e.flinch > 0) speed = 0;
    // moving: straight for it, sliding along the walls
    glm::vec3 dir = goal - e.p; dir.y = 0; const float dl = glm::length(dir);
    if (dl > .05f) { dir /= dl; float wantYaw = std::atan2(dir.x, dir.z); if (e.side != 0) wantYaw += e.side * 1.2f;   // stuck on a wall or a counter: go round it for a moment
      float dy = std::remainder(wantYaw - e.yaw, 2 * PI); e.yaw += glm::clamp(dy, -dt * 5, dt * 5); }
    e.speed += (speed - e.speed) * std::min(1.f, dt * 5);
    if (e.speed > .02f && dl > .3f) { const glm::vec3 want = e.p + glm::vec3(std::sin(e.yaw), 0, std::cos(e.yaw)) * e.speed * dt; glm::vec3 np = want; float g0; const Surf* under = m.ground(e.p.x, e.p.y, e.p.z, g0, .6f); m.collide(np, .32f, 1.8f, under && under->ramp); float gh; const glm::vec3 before = e.p;
      if (m.ground(np.x, e.p.y, np.z, gh, .6f) && std::fabs(gh - e.p.y) < .7f) { np.y = gh; e.p = np; }
      const float moved = glm::length(glm::vec2(e.p.x - before.x, e.p.z - before.z)), meant = e.speed * dt;
      if (e.side == 0) { e.stuck = moved < meant * .35f ? e.stuck + dt : std::max(0.f, e.stuck - dt); if (e.stuck > .45f) { e.side = rr(0, 1) < .5f ? -1.f : 1.f; e.stuck = 1.2f; } }
      else { e.stuck -= dt; if (e.stuck <= 0) { e.side = 0; e.stuck = 0; } } }
    // lit by the torch while hunting: it glitches like a bad tape (a twitch, sometimes a jump)
    e.glitch -= dt; if (e.lit > .2f && e.aggro && e.glitch <= 0) { e.glitch = rr(.05f, .35f); e.gOff = rr(0, 1) < .15f ? glm::vec3(rr(-.25f, .25f), 0, rr(-.25f, .25f)) : glm::vec3(rr(-.04f, .04f), rr(-.02f, .02f), rr(-.04f, .04f)); }
    if (e.lit <= .2f) e.gOff *= std::pow(.01f, dt);
    // steps, groans
    if (e.speed > .5f) { e.step += e.speed * dt; if (e.step > (e.speed > 3 ? 1.2f : .8f)) { e.step = 0; snd.play(rr(0, 1) < .5f ? "estep0" : "estep1", std::min(.8f, .25f + e.speed * .12f), &e.p, rr(.85f, 1.05f)); } }
    e.groan -= dt; if (e.groan <= 0) { e.groan = e.aggro ? rr(2.5f, 5) : rr(7, 16); if (dist < 22) snd.play("groan", e.aggro ? .7f : .45f, &e.p, rr(.75f, 1.05f)); }
    // the hit: close enough, it winds up and claws (you can back off in time)
    if (e.aggro && sameFloor && dist < 1.5f * e.size && e.flinch <= 0) { e.atk += dt; if (e.atk >= (red > .3f ? .9f : 1.4f)) { e.atk = 0; e.lunge = .3f; snd.play("swing", .9f, &e.p);
        if (dist < 1.7f * e.size) hurt += (red > .3f ? 24.f : 16.f) * (e.kind == 2 ? 1.8f : e.kind == 1 ? .7f : 1.f); } }
    else e.atk = std::max(0.f, e.atk - dt * 2);
    if (model_ && aIdle >= 0) { e.anim.setSpace({{aIdle, 0.f}, {aWalk, 1.5f}, {aRun, 5.f}}, e.speed, .15f); e.anim.advance(*model_, dt * (red > .3f ? 1.15f : 1.f) * (e.kind == 2 ? .8f : 1.f)); }
  }
}

void Enemies::damage(int idx, float dmg, bool head, const glm::vec3& dir, Sound& snd) {
  if (idx < 0 || idx >= (int)e_.size()) return; E& e = e_[idx]; if (e.dead) return;
  e.hp -= dmg; e.flinch = (head ? .5f : .28f) * (e.kind == 2 ? .4f : 1.f); e.aggro = true; e.p += glm::vec3(dir.x, 0, dir.z) * .08f;
  if (e.hp <= 0) { e.dead = true; e.deadT = 0; e.fall = 0; e.fallAxis = glm::normalize(glm::cross(glm::vec3(0, 1, 0), glm::vec3(dir.x, 0, dir.z) + glm::vec3(1e-4f))); snd.play("groan", .9f, &e.p, .6f); }
  else snd.play("hurt", .7f, &e.p, rr(.7f, .9f)); }

bool Enemies::rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t, int& idx, bool& head) const {
  t = maxT; idx = -1; head = false;
  for (int i = 0; i < (int)e_.size(); i++) { const E& e = e_[i]; if (e.dead) continue; float tt;
    if (raySphere(o, d, e.p + glm::vec3(0, 1.66f * e.size, 0) + glm::vec3(std::sin(e.yaw), 0, std::cos(e.yaw)) * .03f, .14f * e.size, tt) && tt < t) { t = tt; idx = i; head = true; }
    if (rayCapsule(o, d, e.p, 1.52f * e.size, .26f * e.size, tt) && tt < t) { t = tt; idx = i; head = false; } }
  return idx >= 0; }

void Enemies::draw(pge::Frame& f) const {
  if (!model_ || !model_->ok()) return; f.keep.push_back(model_);
  for (const E& e : e_) { if (glm::distance(e.p, f.eye) > 45 || std::fabs(e.p.y - f.eye.y) > 10) continue;
    glm::mat4 W = glm::translate(glm::mat4(1), e.p + (e.dead ? glm::vec3(0) : e.gOff));
    if (e.dead) { const float k = e.fall * e.fall * (3 - 2 * e.fall); W = W * glm::rotate(glm::mat4(1), k * 1.5f, e.fallAxis); }
    if (e.lunge > 0) W = glm::translate(W, glm::vec3(std::sin(e.yaw), 0, std::cos(e.yaw)) * (e.lunge * .8f));
    W = W * glm::rotate(glm::mat4(1), e.yaw, {0, 1, 0}) * glm::scale(glm::mat4(1), glm::vec3(.93f, 1.06f, .93f) * e.size * (e.kind == 1 ? glm::vec3(.82f, 1.f, .82f) : glm::vec3(1)));
    if (e.flinch > 0) W = W * glm::rotate(glm::mat4(1), -e.flinch * .5f, {1, 0, 0});
    auto pose = std::make_shared<std::vector<glm::mat4>>(); pge::ModelPose mp; pge::poseModel(*model_, &e.anim, mp); *pose = mp.joints; f.bones.push_back(pose);
    for (const pge::ModelPrim& pr : model_->prims) { if (pr.node < 0) continue; pge::DrawItem d; d.mesh = &pr.gpu;
      if (pr.skin >= 0 && !model_->skins[pr.skin].joints.empty()) { d.model = W; d.bones = pose->data() + mp.skinAt[pr.skin]; d.boneCount = (int)model_->skins[pr.skin].joints.size(); } else d.model = W * mp.world[pr.node];
      d.color = glm::vec3(0); d.emissive = glm::vec3(.0012f, .001f, .0012f); d.unlit = true; d.linear = true; if (std::getenv("TLR_ENLIT")) { d.unlit = false; d.emissive = glm::vec3(0); d.rough = .9f; if (std::getenv("TLR_ENNOSKIN")) { d.bones = nullptr; d.boneCount = 0; d.model = W * mp.world[pr.node]; } } f.draws.push_back(d); }   // a shadow: it takes the light and gives nothing back, a hole in the shape of a person
    if (std::getenv("TLR_ENCUBE")) { pge::DrawItem c; c.mesh = &pge::primitive("Cube"); c.model = glm::scale(glm::translate(glm::mat4(1), e.p + glm::vec3(1.2f, .8f, 0)), glm::vec3(.6f, 1.6f, .6f)); c.color = glm::vec3(0); c.rough = .9f; f.draws.push_back(c);
      pge::DrawItem c2 = c; c2.mesh = &pge::primitive("Sphere"); c2.model = glm::scale(glm::translate(glm::mat4(1), e.p + glm::vec3(-1.2f, 1.f, 0)), glm::vec3(.8f)); f.draws.push_back(c2); }
    // the eyes: two pale points
    if (!e.dead && head_ >= 0) { const glm::vec3 hp(mp.world[head_][3]);
      for (float s : {-1.f, 1.f}) { pge::DrawItem d; d.mesh = &pge::primitive("Sphere"); d.model = glm::scale(glm::translate(W, hp + glm::vec3(s * .036f, .055f, .1f)), glm::vec3(.024f, .016f, .014f));
        d.color = glm::vec3(0); d.emissive = glm::vec3(9, 8.4f, 7.5f) * (e.aggro ? 1.5f : 1.f); d.unlit = true; d.castShadow = false; f.draws.push_back(d); } } }
}
}  // namespace tlr
