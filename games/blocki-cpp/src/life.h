#pragma once
// BLOCK I (C++): the world's life, ported from the original. The day and the night (a 20-minute day, the sun and the moon,
// the stars), the weather (clear, cloudy, rain, storm, fog; snow where it's cold), survival (health, food, water, air,
// falling, drowning, starving, death and coming back), the sounds (made by code, like the original's Web Audio), the
// creatures (sheep, cows, chickens, six kinds of zombies, mercenaries with AKs and the armoured heavy with a machine gun),
// and the arsenal: the original's 100 real weapons (pistols, magnums, SMGs, rifles, marksman and sniper rifles, shotguns,
// machine guns and launchers with their rockets), with aiming, recoil, reloading, ammo, and explosions that break blocks.
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "chunks.h"

struct ImDrawList; struct ImVec2;
namespace pge { struct Frame; class Audio; }

namespace blocki {
class Play;

struct LifeIO {                 // the player, as main.cpp moves it (Life may change vel, pitch and yaw: knockback, recoil)
  glm::dvec3 pos{0}, vel{0};    // feet, metres
  double yaw = 0, pitch = 0;
  bool ground = false, fly = false, inWater = false, headWater = false, sprint = false, moving = false, sneak = false;
  bool locked = false;          // playing (not in a menu, the bag or the map)
  glm::dvec3 eye{0}; glm::vec3 fwd{0, 0, -1};
};

struct Mob {
  int kind = 0;                 // MobKind
  glm::dvec3 p{0}; double vy = 0, yaw = 0, kx = 0, kz = 0;
  float hp = 1, maxHp = 1, hurtT = 0, t = 0, ph = 0, atk = 0, fireCd = 0, sayT = 0, burst = 0, fuse = 0;
  int st = 0;                   // 0 idle · 1 walk · 2 flee · 3 chase
  double tx = 0, tz = 0;        // where it walks
  bool ground = false, female = false;
  int mag = 0;                  // armed humans: bullets left
};

class Life {
 public:
  Life(Chunks& w, Play& p);
  ~Life();
  // ---- time and weather
  double tod = 0.32;            // time of day: 0 midnight · 0.25 sunrise · 0.5 noon · 0.75 sunset (the original starts at 0.32)
  int day = 0;
  int wx = 0;                   // 0 clear · 1 cloudy · 2 rain · 3 storm · 4 fog
  double wxT = 300;             // seconds until the weather may change
  float mixCl = .25f, mixDark = 0, mixRain = 0, mixFog = 1, flash = 0; double boltT = 8;
  bool snowHere = false;
  // ---- survival (0..100, like the original)
  float hp = 100, food = 100, water = 100, air = 10;
  bool dead = false; std::string why; float hurtFlash = 0, deadT = 0;
  // ---- the frame: everything that moves, with the player as main.cpp has him
  void tick(double dt, LifeIO& io, bool survival);
  // the sky, the sun / moon light and the fog for this moment (main.cpp's frame)
  struct Sky { glm::vec3 sunDir, sunCol, sky, fog; float sunI, daylight, stars, clouds, fogMul; };
  Sky sky(bool cloudsOn) const;
  void draw(pge::Frame& f);                 // the creatures, rockets, the fireballs
  // the screen: rain and snow, the bars, the gun's sight, the scope, hits, the death screen. proj: world point -> screen
  void drawHud(ImDrawList* dl, const ImVec2& size, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj, bool hudOn);
  // input. true = Life used it (main.cpp then doesn't break / place)
  bool leftDown(const LifeIO& io);
  void leftUp();
  bool rightDown(const LifeIO& io, bool aimBlock, double blockDist);   // eat, drink, an egg, aim the gun
  void rightUp();
  bool key(int sdlKey, const LifeIO& io);  // R reload · B fire mode · F eat · V drink (Enter/Space on the death screen)
  float fovMul() const;                     // aiming down the sights / the scope: the view narrows
  bool scoped() const;
  bool respawnAsked = false;                // the death screen's button: main.cpp puts the player back at the start
  void respawned();
  void sleepAsk(const LifeIO& io);          // the bed (right button): skip the night
  // sounds
  void sound(const std::string& name, const glm::dvec3* at = nullptr, float vol = 1, float pitch = 1);
  void step(int m, const glm::dvec3& p);    // a footstep on this block
  void land(float vy);                      // the player hit the ground (fall damage, the thump)
  void hurt(float n, const std::string& why);
  // the save (lines "life ...")
  void saveTo(std::string& out) const;
  bool loadLine(const std::string& line);
  // spawning (creative: the eggs; the world: by itself)
  bool useEgg(int m, const glm::dvec3& at);
  void spawn(int kind, const glm::dvec3& at);
  std::vector<Mob> mobs;
  std::string held;                         // the weapon in hand (its name), for the hud

 private:
  Chunks& W; Play& P;
  std::mt19937 rng_{20260101};
  std::unique_ptr<pge::Audio> au_;
  LifeIO io_;
  double spawnT_ = 2, stepD_ = 0, rainSnd_ = 0; int rainH_ = 0, windH_ = 0; bool wasWater_ = false;
  // the gun
  struct GunState { int mag = -1; int loaded = 0; };
  std::map<int, GunState> guns_;
  int gunM_ = 0; float cd_ = 0, reload_ = 0, ads_ = 0, bloom_ = 0, kick_ = 0, flashT_ = 0, hitT_ = 0; int burst_ = 0; bool trig_ = false, adsHeld_ = false; int fireMode_ = -1;
  struct Tracer { glm::dvec3 a, b; float t; };
  std::vector<Tracer> tracers_;
  struct Impact { glm::dvec3 p; float t; bool blood; };
  std::vector<Impact> impacts_;
  struct Rocket { glm::dvec3 p, v; int ex; float t; bool enemy; float grav; };
  std::vector<Rocket> rockets_;
  struct Boom { glm::dvec3 p; float t, life, scale; };
  std::vector<Boom> booms_;
  float shake_ = 0;
  GpuPart gpu_;
  // the weather's cover: 1 m columns around the player, the height of the first roof (rain stops there)
  std::vector<int> roof_; int roofX_ = 1 << 30, roofZ_ = 1 << 30; double roofT_ = 0;
  struct Drop2 { glm::dvec3 p; float v; };
  std::vector<Drop2> rain_;
  // helpers
  const struct WeaponDef* weapon() const;
  void fire(const LifeIO& io);
  void startReload();
  void explode(const glm::dvec3& p, int ex, bool byPlayer);
  void mobTick(Mob& m, double dt, const LifeIO& io, bool survival);
  void kill(Mob& m);
  int hitMob(const glm::dvec3& o, const glm::dvec3& d, double maxD, double& t) const;
  double rayBlock(const glm::dvec3& o, const glm::dvec3& d, double maxD, glm::ivec3* cell = nullptr) const;
  bool mobHits(double x, double y, double z, double hw, double h) const;
  double groundAt(double x, double z) const;
  void makeSounds();
  void weatherTick(double dt, const LifeIO& io);
  float roofAt(double x, double z);
};

// the original's food values (MATS[m].food) and the creatures' kinds
int foodOf(int m);
enum MobKind { MK_SHEEP, MK_COW, MK_CHICKEN, MK_WALKER, MK_RUNNER, MK_CRAWLER, MK_BRUTE, MK_BOOMER, MK_MERC, MK_HEAVY, MK_N };
}  // namespace blocki
