#pragma once
// The people of the night: customers who walk in from the road, take something from the shelves and wait at the register; and
// the others. The engine's skinned character (idle, walk), dressed in a colour each, lit like everything else.
// kind: 0 a customer · 1 the one the cameras don't see · 2 the one who wants cold water from the last fridge · 3 the child at the
// glass · 4 the thing in fridge 4 · 5 the tall one walking the aisles at three
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include "assets.h"
#include "renderer.h"

namespace tlr {
class Sound;
struct Person {
  int kind = 0; glm::vec3 p{0}, color{.5f}; float yaw = 0, speed = 0, t = 0, wait = 0, browse = 0, tilt = 0; int st = 0, wp = 0, line = 0; bool served = false, gone = false, chimed = false;
  std::vector<glm::vec3> path; pge::AnimPlay anim; float stepT = 0, pz = 0;
  // st: 0 walking in · 1 browsing · 2 to the counter · 3 waiting at the counter · 4 walking out · 5 standing (the others) · 6 gone
};
class People {
 public:
  bool init(const std::string& modelFile);
  int spawn(int kind, int seed);   // a new one, walking in from the road (kinds 0–2) or standing where it belongs (3–5)
  void tick(float dt, const glm::vec3& player, Sound& snd);
  void draw(pge::Frame& f, bool cctv) const;
  void drawOne(pge::Frame& f, const Person& q) const;   // one figure (the scare in your face)
  void prep(Person& q) const;                     // its animations (a figure made from the network, a player's body)
  void animOne(Person& q, float dt) const;         // only its animation (walking by its speed)
  void animate(float dt, Sound& snd);              // online, a player's copy: the host moves them; here they only animate, chime and step   // cctv: as the cameras see it (the one they don't see isn't there)
  void clear() { v.clear(); }
  int atCounter() const;            // the one waiting at the register (or -1)
  bool counterBusy() const;
  bool nearFront() const;           // someone by the front doors (they slide open)
  void leave(int i);                // done: walks out
  std::vector<Person> v;
  glm::vec3 headOf(const Person& q) const { return q.p + glm::vec3(0, q.kind == 3 ? 1.1f : q.kind == 5 ? 2.15f : 1.62f, 0); }
 private:
  pge::ModelRef model_; int aIdle = -1, aWalk = -1, head_ = -1; std::vector<std::pair<int, glm::vec3>> tall_;
};
}
