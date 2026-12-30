#pragma once
// الظلال: the 214 who vanished, standing in the dark. Human bodies (the engine's skinned character, animated: idle, walk, run),
// black and wet like tar, two pale points for eyes. They creep closer when you aren't looking, follow you once you're near (the
// more tapes you have, the further they notice you), hit hard, flinch when shot; a shot to the head drops them. When the siren
// sounds they run. The dead get up again later somewhere else.
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>
#include "assets.h"
#include "renderer.h"

namespace tlr {
class Mall; class Sound; class Weapons;
class Enemies {
 public:
  bool init(const std::string& modelFile);
  void spawn(const Mall& m);
  void tick(float dt, const glm::vec3& player, const glm::vec3& eye, const glm::vec3& fwd, int tapes, float red, float heard, Mall& m, Sound& snd, Weapons& w, float& hurt);
  void draw(pge::Frame& f) const;
  bool rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t, int& idx, bool& head) const;
  void damage(int idx, float dmg, bool head, const glm::vec3& dir, Sound& snd);
  int alive() const;
  int nearest(const glm::vec3& p, float& d) const;
  glm::vec3 posOf(int i) const { return i >= 0 && i < (int)e_.size() ? e_[i].p : glm::vec3(0); }   // for the heartbeat
 private:
  struct E { glm::vec3 p, home; float yaw = 0, hp = 100, cd = 0, flinch = 0, deadT = 0, lit = 0, speed = 0, fall = 0, groan = 0, step = 0, lunge = 0, atk = 0, stuck = 0, side = 0, glitch = 0, size = 1, pace = 1; int kind = 0, climb = -1, climbDir = 0, stage = 0; glm::vec3 gOff{0}; bool aggro = false, dead = false; pge::AnimPlay anim; glm::vec3 fallAxis{1, 0, 0}; };
  std::vector<E> e_; pge::ModelRef model_; float scale_ = 1, yoff_ = 0; int head_ = -1, aIdle = -1, aWalk = -1, aRun = -1;
  void setKind(E& e, int k);   // 0 a shadow · 1 a thin one that runs · 2 a big slow one that takes many bullets
  std::vector<glm::vec3> spots_; std::vector<std::pair<int, glm::vec3>> stretch_;
  float hipHeight_ = .9f;
};
}
