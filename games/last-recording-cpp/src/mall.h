#pragma once
// ميغا مول: five floors round a glass-roofed atrium, 60 × 168 m (plus the service rooms behind). Each side of each floor has 15
// shops in three rows of 5, a service corridor between the rows with a door at its end (security room, warehouse, toilets,
// electrical room, staff room, the garage…). The escalators go up and down side by side, like a real mall: you step off one and
// the next one up is right beside you. The top floor is the cinema, the amusement hall and the restaurants. At 3:33 in the night
// the power is mostly gone: a few ceiling lights, emergency lights, some shops still lit by their LEDs, the moon through the skylight.
// The same class also builds a level drawn in the developer's map editor (devmap.h), cell by cell.
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include "renderer.h"

namespace tlr {
constexpr int FL = 5; constexpr float FH = 7, ZM = 84, VX = 10, WX = 20, SD = 30, RX = 40;   // RX: the service rooms reach this far out

struct Collider { glm::vec3 mn, mx; bool noRamp = false; int door = -1; };
// a surface you stand on: flat (y0), or a ramp rising along an axis from y0 to y1; moving: its steps carry you (m/s along +axis)
struct Surf { float x0, x1, z0, z1, y0, y1; bool ramp = false; int axis = 0; float carry = 0; int lift = -1; };
struct Lamp {
  glm::vec3 pos, color{1}, dir{0, -1, 0}; float intensity = 1, range = 9, cosOuter = .5f; int type = 1;   // 1 point · 2 spot
  bool on = true; float flicker = 0, phase = 0; int fixture = -1; float now = 1; glm::vec3 base{1};
};
struct Pickup { int type; glm::vec3 pos; bool taken = false; int idx = 0; };   // 0 tape · 1 battery · 2 9 mm ammo · 3 med kit · 4 shotgun shells · 5 the shotgun
// a place on the map: a shop, a corridor, a room… (its name shows once you have been near it)
struct Region { int f; float x0, x1, z0, z1; std::string name; int kind; };   // kind: 0 walkway · 1 shop · 2 corridor · 3 room · 4 special
struct Door { glm::vec3 hinge; float width, height; int axis; float open = 0, target = 0, sign = 1; int col = -1; std::string name; bool locked = false; int pair = -1; };   // width < 0: the leaf runs the other way from its hinge · pair: the other leaf of a double door
struct Lift { float x0, x1, z0, z1; int f0, f1; float y = 0, target = 0; int surf = -1; };   // an elevator car (the developer's maps)
struct Tape { int f; float x, z; const char* head; const char* title; const char* body; };
extern const Tape TAPES[5];
extern const char* INTRO;

class Mall {
 public:
  void build(int quality);
  void tick(float t, float dt, const glm::vec3& eye, float red);   // red: the siren's world (0..1)
  void draw(pge::Frame& f, const glm::vec3& eye, const glm::vec3& fwd) const;
  void lights(pge::Frame& f, const glm::vec3& eye, int max) const;
  const Surf* ground(float x, float y, float z, float& h, float up = .55f) const;
  void collide(glm::vec3& p, float r, float h, bool onRamp) const;
  bool rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t, glm::vec3* n = nullptr) const;
  bool useDoor(const glm::vec3& eye, const glm::vec3& fwd, std::string* msg);   // E on a door in front: opens / closes it
  int doorAhead(const glm::vec3& eye, const glm::vec3& fwd) const;
  bool useLift(const glm::vec3& p);
  std::vector<Pickup> pickups; std::vector<Region> regions; std::vector<Door> doors; std::vector<Lift> lifts;
  std::vector<glm::vec3> enemySpots;   // where the shadows wait
  struct Stair { int f; glm::vec3 bottom, top; }; std::vector<Stair> stairs;   // the ways between floors (the shadows follow you up and down them)
  glm::vec3 spawn{0, 0, 74}; float spawnYaw = 0; int floors = FL; glm::vec4 bounds{-RX, RX, -ZM, ZM};   // the map's extent (x0, x1, z0, z1)
  glm::vec4 exitZone{-5.8f, 5.8f, -84, -82.4f}; int exitFloor = 0;   // reach it with the five tapes
  bool exitOpen = false; void setExitOpen(bool on) { exitOpen = on; }
  int floorAt(float y) const { return glm::clamp((int)std::floor((y + .5f) / FH), 0, floors - 1); }
  const Region* regionAt(int f, float x, float z) const;
  float flickerAll = 0; bool custom = false; bool itemsOutside = false;   // the things lying about are drawn by the game (their real models), the mall only makes them glint
  // building blocks (also used by the developer's maps)
  struct Look { int mat = -1; glm::vec3 color{1}, emissive{0}; float rough = .6f, metal = 0, opacity = 1; bool blend = false, unlit = false, cast = true; unsigned tex = 0; float emK = 0; };
  int look(const Look& l);
  void box(int look, glm::vec3 c, glm::vec3 size, float ry = 0, float rz = 0);
  void quad(int look, glm::vec3 c, float w, float h, float ry, float rx = 0, bool uv01 = true);
  void cyl(int look, glm::vec3 c, float r, float h, int seg, float r2 = -1, bool caps = true);
  void col(float x0, float x1, float y0, float y1, float z0, float z1, bool noRamp = false) { cols_.push_back({{std::min(x0, x1), y0, std::min(z0, z1)}, {std::max(x0, x1), y1, std::max(z0, z1)}, noRamp}); }
  void surf(const Surf& s) { surfs_.push_back(s); }
  int lamp(const Lamp& l) { lamps_.push_back(l); lamps_.back().base = l.color; return (int)lamps_.size() - 1; }
  void ramp(int lookStep, float xa, float ya, float xb, float yb, float z, float hw, float carry, bool alongZ = false);   // an escalator / a stair, walkable
  void door(glm::vec3 hinge, float w, float h, int axis, float sign, const std::string& name, int look, bool locked = false);
  void slantPub(int lk, float xa, float ya, float xb, float yb, float z, float w, float h) { slant(lk, {xa, ya, 0}, {xb, yb, 0}, z, w, h, 0); }
  void colSlant(float xa, float ya, float xb, float yb, float z) { col(std::min(xa, xb), std::max(xa, xb), std::min(ya, yb) - .5f, std::max(ya, yb) + 1.3f, z - .1f, z + .1f); }
  int surfCount() const { return (int)surfs_.size(); }
  int tapeCount = 5;
  void beginLooks();   // the shared looks (materials) every level uses
  void finish();       // uploads the meshes
  int L_marble, L_marbleDark, L_ceil, L_slab, L_wall, L_wallDark, L_glass, L_steel, L_alu, L_dark, L_rubber, L_step, L_shop, L_wood, L_shutter, L_fascia, L_plant, L_plant2, L_soil, L_water,
      L_lampOn, L_lampOff, L_panel, L_screen, L_screenOff, L_white, L_carpet, L_fabric, L_mannequin, L_exit, L_exitOn, L_emerg, L_tape, L_tapeLabel, L_batt, L_ammo, L_ammoLabel, L_med, L_medCross, L_sky,
      L_concrete, L_doorWood, L_doorMetal, L_red, L_seat, L_cinemaScreen, L_arcade[4], L_led[12];
 private:
  struct Batch { int look; pge::MeshData md; pge::GpuMesh gpu; glm::vec3 mn{1e9f}, mx{-1e9f}; };
  std::vector<Look> looks_; std::vector<Batch> batches_; std::vector<int> batchOf_;
  std::vector<Collider> cols_; std::vector<Surf> surfs_; std::vector<Lamp> lamps_;
  pge::MeshData& md(int look, const glm::vec3& at);
  void slant(int look, glm::vec3 a, glm::vec3 b, float z, float w, float h, float dz, float yoff = 0);
  void floorsAndRoof(); void stores(); void escalators(); void ground0(); void service(); void topFloor(); void details(); void place();
  int signLook_[16] = {}; int shelfLook_[3] = {}; std::vector<glm::vec3> openShops_;   // (floor, side, z) of shops you can walk into
  float t_ = 0, red_ = 0, gate_ = 0;
  friend struct DevBuild;
};
}
