#pragma once
// Visual effects (like Unreal's Niagara / Unity's VFX Graph): a Particle System is a project asset made of emitters.
// Each emitter spawns particles (a rate, bursts, over distance), where (a point, sphere, box, cone, ring, disc, line),
// how they start (life, speed, size, rotation, colour), what moves them (gravity, drag, wind, noise, vortex, attraction,
// collisions with the level), how they change over their life (colour and alpha gradient, size curve) and how they are
// drawn (camera facing sprites, stretched along their speed, lying flat, ribbons / trails; soft against the scene,
// flipbooks, additive glow in HDR so it blooms, or lit by the sun and the lights). A particle that dies or hits something
// can start another emitter (fireworks, sparks on impact). Emitters can also give light (fire lights what is around it).
// The same systems run in the editor's viewport, its VFX Editor preview, Play In Editor and packaged games.
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <cstdint>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

namespace pge {

struct Frame;

// a number over a particle's life (0 = born, 1 = dies): keys (t, value) between which it goes straight; none = 1
struct VfxCurve { std::vector<glm::vec2> k; float at(float t) const; };
// a colour (display colour, like '#ff8800') and its alpha over a particle's life; none = white, opaque
struct VfxGradient { struct Key { float t; glm::vec3 c; float a; }; std::vector<Key> k; glm::vec4 at(float t) const; };

struct VfxEmitter {
  std::string name = "Emitter"; bool enabled = true;
  // ---- spawn: per second (while it runs), bursts (at a time of each loop: how many), per metre the system moves (trails)
  float rate = 20, perMetre = 0; std::vector<glm::vec2> bursts;
  float duration = 2, delay = 0, prewarm = 0; bool loop = true; int maxParticles = 1000;
  bool localSpace = false;   // particles move with the system (a jet's flame); else they stay where they were born (smoke)
  // ---- shape: where particles start (system space, before its scale): point, sphere, box, cone, ring, disc, line
  std::string shape = "point"; float radius = 0.5f, angle = 25, arc = 360; glm::vec3 box{1, 1, 1}, offset{0}; bool surface = false;
  // ---- initialize (each a random value between the two)
  glm::vec2 life{1, 2}, speed{1, 2}, size{0.2f, 0.4f}, rotation{0, 360}, spin{0, 0};
  glm::vec3 direction{0, 1, 0}; float spread = 0;   // the way they go (cone and sphere shapes: out of the shape); spread: degrees of randomness
  glm::vec3 colorA{1}, colorB{1};                  // a random tint between the two (display colours)
  float inheritVelocity = 0;                       // takes this much of the system's own speed
  // ---- over life
  VfxGradient color; VfxCurve sizeOverLife, speedOverLife; float intensity = 1;   // intensity > 1: brighter than white (glows, blooms)
  // ---- forces (m/s²)
  glm::vec3 gravity{0}, wind{0}; float drag = 0, noise = 0, noiseFreq = 0.6f, vortex = 0, attract = 0; glm::vec3 vortexAxis{0, 1, 0}, attractTo{0};
  // ---- collision with the level (meshes with collision, landscapes, the block world)
  bool collide = false, dieOnHit = false; float bounce = 0.3f, friction = 0.3f;
  // ---- events: a particle that dies / hits something starts particles of another emitter (its index) there
  int onDeath = -1, onDeathCount = 0, onHit = -1, onHitCount = 0;
  // ---- render: sprite (faces the camera), stretched (along its speed), flat (lies on the ground), ribbon (a trail through the particles)
  std::string render = "sprite", blend = "additive";   // blend: additive (glows), alpha (smoke, dust)
  std::string texture = "soft";   // built in: soft, smoke, spark, star, ring, flare, fire (flipbook), smokesheet (flipbook), dot, or a picture of the project
  int cols = 1, rows = 1; float fps = 0; bool randomFrame = false;   // flipbook: frames in a grid; fps 0 = once over its life
  float stretch = 0.08f, softness = 0.4f, cameraFade = 0.4f; bool lit = false, facing = true;   // softness: m it fades in front of the scene; cameraFade: m from the camera
  // ---- light: the emitter lights what is around it (fire, magic), at the middle of its particles
  float light = 0, lightRadius = 4; glm::vec3 lightColor{1, 0.6f, 0.3f}; float lightFlicker = 0.3f;
};

struct VfxSystem {
  std::string name = "NS_System";
  std::vector<VfxEmitter> emitters;
  nlohmann::json toJson() const;
  static VfxSystem fromJson(const nlohmann::json& j, const std::string& name);
};
nlohmann::json vfxEmitterJson(const VfxEmitter& e);
VfxEmitter vfxEmitterFrom(const nlohmann::json& j);

// ready made systems: Fire, Smoke, Sparks, Explosion, Magic, Rain, Snow, Fireflies, Fountain, Portal, Steam, Dust, MuzzleFlash, Trail, Fireworks, Waterfall
const std::vector<std::string>& vfxPresets();
VfxSystem vfxPreset(const std::string& name);   // its name NS_<name>
const char* vfxPresetAr(const std::string& name);

// what a system plays with (Niagara's User Parameters): more / fewer particles, bigger, faster, a tint, see-through
struct VfxParams { float rate = 1, size = 1, speed = 1, alpha = 1; glm::vec3 tint{1}; float timeScale = 1;
  nlohmann::json toJson() const; void fromJson(const nlohmann::json& j); bool isDefault() const; };

// the running effects of a world (a game, the editor's viewport, a preview)
class VfxWorld {
public:
  // a line from a to b: the first surface on it (where, its normal); none = no collisions
  using HitFn = std::function<bool(const glm::vec3& a, const glm::vec3& b, glm::vec3& p, glm::vec3& n)>;
  int spawn(const VfxSystem& sys, const glm::mat4& xf, const VfxParams& prm = VfxParams(), bool autoRemove = false);
  void setTransform(int id, const glm::mat4& xf);   // where it is now (moving systems: inherit speed, trails, local space)
  void setParams(int id, const VfxParams& prm);
  void setActive(int id, bool on);   // off: stops spawning, what is out finishes its life; on: starts again from the beginning
  void restart(int id);
  void kill(int id);                 // gone at once, with its particles
  bool alive(int id) const;
  bool active(int id) const;
  bool finished(int id) const;       // nothing more will come (emitters that don't loop are done, or it is off) and no particle is left
  void clear();
  void update(float dt, const HitFn& hit = nullptr);
  // adds its particles to the frame (camera: where it is, which way it looks), and the lights of emitters that give light
  void draw(Frame& f, const glm::vec3& camPos, const glm::vec3& camFwd) const;
  int particles() const;             // all, now
  int particles(int id) const;
  int systems() const { return (int)inst_.size(); }
  int collisions = 0, deaths = 0;    // so far (tests)
private:
  struct P { glm::vec3 pos, vel; float age, life, size, rot, spin, frame; glm::vec3 tint; uint32_t seed; };
  struct Em { std::vector<P> p; float acc = 0, t = 0, distAcc = 0; size_t burst = 0; int loops = 0; bool done = false; uint32_t rng = 1; uint32_t trail = 0; };
  struct Inst { int id = 0; VfxSystem sys; glm::mat4 xf{1}, prevXf{1}; bool first = true, active = true, autoRemove = false; VfxParams prm; float age = 0; glm::vec3 vel{0}; std::vector<Em> em; };
  std::vector<Inst> inst_; int next_ = 1;
  Inst* find(int id); const Inst* find(int id) const; static bool done(const Inst& s);
  void reset(Inst& s);
  void emit(Inst& s, int e, int n, float dt, const glm::vec3* at, const glm::vec3* atVel, float frac0);
  void step(Inst& s, float dt, const HitFn& hit);
};

// the pictures particles are drawn with (made by the engine on first use), as GL textures
unsigned vfxBuiltinTexture(const std::string& name, int* cols = nullptr, int* rows = nullptr);
bool vfxIsBuiltin(const std::string& name);
const std::vector<std::string>& vfxBuiltinTextures();
}
