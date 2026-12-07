#pragma once
// Game scripts are JavaScript (QuickJS). Same API as Premium Engine 0.1:
//   self (the actor), world, input, log(...), math — events onStart, onUpdate(dt), onOverlap(other), onHit(other), onKey(code)
#include <string>
#include <vector>
#include <memory>
#include <glm/glm.hpp>

namespace pge {
class Debugger;
class VoxelWorld; class Ui; class Audio; class Models;
// what scripts can do to the game (implemented by Game)
class ScriptWorld {
public:
  virtual ~ScriptWorld() = default;
  virtual bool exists(const std::string& id) = 0;
  virtual glm::vec3 getVec(const std::string& id, char field) = 0;              // 'p' position, 'r' rotation (radians), 's' scale, 'v' velocity
  virtual void setVec(const std::string& id, char field, const glm::vec3& v) = 0;
  virtual bool getVisible(const std::string& id) = 0;
  virtual void setVisible(const std::string& id, bool v) = 0;
  virtual void setColor(const std::string& id, const std::string& hex) = 0;
  virtual void setText(const std::string& id, const std::string& t) = 0;
  virtual void addForce(const std::string& id, const glm::vec3& f) = 0;
  virtual void lookAt(const std::string& id, const glm::vec3& target) = 0;
  virtual glm::vec3 worldPos(const std::string& id) = 0;
  virtual void destroyActor(const std::string& id) = 0;
  virtual std::string actorInfo(const std::string& id) = 0;                  // JSON {name, type, tags}
  virtual std::string find(const std::string& name) = 0;                      // id or ""
  virtual std::vector<std::string> findAll(const std::string& tag) = 0;
  virtual std::string spawn(const std::string& mesh, const std::string& optsJson) = 0;
  virtual void message(const std::string& t, float sec) = 0;
  virtual void hud(const std::string& id, const std::string& t) = 0;
  virtual void restart() = 0;
  virtual void setGravity(float y) = 0;
  virtual double time() = 0;
  virtual glm::vec3 playerPos() = 0;
  virtual void playerTeleport(const glm::vec3& p) = 0;
  virtual void playerLaunch(const glm::vec3& v) = 0;
  virtual bool key(const std::string& k) = 0;
  virtual bool pressed(const std::string& k) = 0;
  virtual glm::vec4 mouse() = 0;
  virtual float axis(const std::string& name) { return 0; }                   // the controller: LeftX, LeftY, RightX, RightY (-1 .. 1), LT, RT (0 .. 1)
  virtual bool padConnected() { return false; }
  virtual void padSet(const std::string& json) {}                             // { aliases: bool, lookSpeed, invertY }
  virtual void rumble(float low, float high, float seconds) {}                                               // dx, dy, left, right
  virtual void log(const std::string& t) = 0;
  // block world (BLOCKFALL style); nullptr until a script calls voxels.create()
  virtual VoxelWorld* voxels() { return nullptr; }
  virtual std::string createVoxels(const std::string& optsJson) { (void)optsJson; return "no block world in this game"; }   // "" = ok
  virtual std::string assetPath(const std::string& p) { return p; }
  virtual glm::vec3 cameraPos() { return glm::vec3(0); }
  virtual glm::vec3 cameraDir() { return glm::vec3(0, 0, -1); }
  virtual bool playerSwimming() { return false; }
  virtual std::string savePath(const std::string& name) { return name; }   // Documents/PremiumEngine/Saves/<game>/<name>
  // Premium Games: a trophy for the player's account (only when the game was started from the Premium Games store)
  virtual void trophy(const std::string& id) { log("[trophy] " + id); }
  virtual Models* models() { return nullptr; }                               // models.* and particles.*
  virtual Audio* audio() { return nullptr; }                                 // sound.* (made the first time a script uses it)
  virtual Ui* ui() { return nullptr; }                                       // the game's menus and HUD (ui.*)
  // the player's movement settings and state as JSON (fly, speeds, keys, yaw / pitch, grounded); playerSet merges a JSON object
  virtual std::string playerGet() { return "{}"; }
  virtual void playerSet(const std::string& json) { (void)json; }
  virtual void setSky(const std::string& json) { (void)json; }
  virtual std::string postGet() { return "{}"; }   // the camera effects now (JSON)
  virtual void setQuality(const std::string& json) { (void)json; }
  virtual void setCamera(const std::string& json) { (void)json; }
  virtual std::string net(const std::string& op, const std::string& a, const std::string& b) { (void)op; (void)a; (void)b; return ""; }
  // the game's own small saved values (settings, world list, inventories): op = get / set / remove / keys; get gives "\x01" when missing
  virtual std::string storage(const std::string& op, const std::string& key, const std::string& val) { (void)op; (void)key; (void)val; return "\x01"; }
  // a model's animations: op = play ({name, loop, speed, blend}) / stop / state / list / speed / bone (name → {position, rotation}); "" = no model
  virtual std::string animation(const std::string& id, const std::string& op, const std::string& arg) { (void)id; (void)op; (void)arg; return ""; }
  // walking (AI Move To): op = move ({x, y, z} | {actor} | {player}, speed, acceptance, turn) / stop / state; path ({from, to}) / rebuild / info with id ""
  virtual std::string nav(const std::string& id, const std::string& op, const std::string& arg) { (void)id; (void)op; (void)arg; return ""; }
  // the gameplay toolkit (gameplay.cpp): raycast, attach / detach, damage, radial damage, decals, joints, grab, ragdoll, vehicles (JSON in and out)
  virtual std::string gameplay(const std::string& op, const std::string& a, const std::string& b) { (void)op; (void)a; (void)b; return ""; }
};

enum ScriptEvent { EV_Start = 0, EV_Update, EV_Overlap, EV_Hit, EV_Key, EV_Stop, EV_AnimEnd, EV_MoveDone,
                   EV_Damage, EV_PlayerDamage, EV_PlayerDeath, EV_JointBreak, EV_VehicleEnter, EV_VehicleExit, EV_COUNT };

class ScriptHost {
public:
  ScriptHost();
  ~ScriptHost();
  bool init(ScriptWorld* w);
  void shutdown();
  // compile a script for an actor; returns a behaviour index or -1 (the error is logged)
  int attach(const std::string& actorId, const std::string& actorName, const std::string& scriptName, const std::string& code);
  bool has(int b, ScriptEvent e) const;
  // arg: for onUpdate a number, for onOverlap/onHit an actor id ("" = nothing, "@player" = the player), for onKey a key code;
  // onDamage / onPlayerDamage: num = amount, arg = the details (JSON); onJointBreak: arg = the joint; onVehicleEnter / Exit: arg = the vehicle's id
  void call(int b, ScriptEvent e, double num = 0, const std::string& arg = "");
  void drop(int b);                                     // actor destroyed
  const std::string& actorOf(int b) const;
  int count() const;
  void runJobs();
  std::string eval(const std::string& code);   // tests: run code in the scripts' context (globally; __in['SC_Name']('expr') looks inside a script)
  void uiDispatch(const std::string& eventsJson);       // clicks, drops, typing ... to the handlers scripts gave (ui node.on)
  void setDebugger(Debugger* dbg);   // Play in the editor: scripts attached after this can stop at breakpoints
  // syntax check for the editor; returns "" when fine
  static std::string check(const std::string& code);
  struct Impl;
private:
  std::unique_ptr<Impl> d;
};
std::string keyAlias(const std::string& k);   // "w" → "KeyW", "space" → "Space", ...
}
