#pragma once
// ميغا مول: five floors round a glass-roofed atrium, 60 × 168 m — the same plan as the original (FL 5, FH 7, ZM 84, VX 10,
// WX 20, SD 30): escalators across the atrium, two bridges, 14 shops a side a floor you can walk into, the fountain, the
// food court, the south gate. At 3:33 in the night the power is mostly gone: a few ceiling lights, emergency lights, some
// shops still lit by their LEDs, the moon through the skylight.
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include "renderer.h"

namespace tlr {
constexpr int FL = 5; constexpr float FH = 7, ZM = 84, VX = 10, WX = 20, SD = 30;

struct Collider { glm::vec3 mn, mx; bool noRamp = false; };
// a surface you stand on: flat (y0), or a ramp (an escalator) rising along x from y0 at x0 to y1 at x1; moving: its steps carry you
struct Surf { float x0, x1, z0, z1, y0, y1; bool ramp = false; float carry = 0; };
struct Lamp {
  glm::vec3 pos, color{1}, dir{0, -1, 0}; float intensity = 1, range = 9, cosOuter = .5f; int type = 1;   // 1 point · 2 spot
  bool on = true; float flicker = 0, phase = 0;   // flicker: how much it stutters (a dying tube)
  int fixture = -1;                               // its glowing part (emissive changes with it)
  float now = 1;                                  // this frame's brightness (0..)
};
struct Pickup { int type; glm::vec3 pos; bool taken = false; int idx = 0; };   // 0 tape · 1 battery · 2 ammo · 3 med kit
struct Tape { int f; float x, z; const char* head; const char* title; const char* body; };
extern const Tape TAPES[5];
extern const char* INTRO;

class Mall {
 public:
  void build(int quality);
  void tick(float t, float dt, const glm::vec3& eye);   // flickering lights, the escalators' steps
  void draw(pge::Frame& f, const glm::vec3& eye, const glm::vec3& fwd) const;
  void lights(pge::Frame& f, const glm::vec3& eye, int max) const;   // the nearest lamps that are on (the renderer takes 8)
  // the player: where the ground is under (x, z) at most `up` above y (nullptr: none); push out of walls
  const Surf* ground(float x, float y, float z, float& h, float up = .55f) const;
  void collide(glm::vec3& p, float r, float h, bool onRamp) const;
  bool rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t) const;   // walls, columns, shelves (the flashlight's spot, later bullets)
  std::vector<Pickup> pickups;
  bool exitOpen = false; void setExitOpen(bool on);
  int floorAt(float y) const { return glm::clamp((int)std::floor((y + .5f) / FH), 0, FL - 1); }
  float flickerAll = 0;   // all lights stutter for a while (after a tape)
 private:
  struct Look { int mat = -1; glm::vec3 color{1}, emissive{0}; float rough = .6f, metal = 0, opacity = 1; bool blend = false, unlit = false, cast = true; unsigned tex = 0; float emK = 0; };
  struct Batch { int look; pge::MeshData md; pge::GpuMesh gpu; glm::vec3 mn{1e9f}, mx{-1e9f}; };
  std::vector<Look> looks_; std::vector<Batch> batches_; std::vector<int> batchOf_;   // batchOf_: look * 64 + cell
  std::vector<Collider> cols_; std::vector<Surf> surfs_; std::vector<Lamp> lamps_;
  int look(const Look& l);
  pge::MeshData& md(int look, const glm::vec3& at);
  void box(int look, glm::vec3 c, glm::vec3 size, float ry = 0, float rz = 0);
  void quad(int look, glm::vec3 c, float w, float h, float ry, float rx = 0, bool uv01 = true);
  void cyl(int look, glm::vec3 c, float r, float h, int seg, float r2 = -1, bool caps = true);
  void slant(int look, glm::vec3 a, glm::vec3 b, float z, float w, float h, float dz, float yoff = 0);   // a box from a to b (in x, y) at depth z
  void col(float x0, float x1, float y0, float y1, float z0, float z1, bool noRamp = false) { cols_.push_back({{std::min(x0, x1), y0, std::min(z0, z1)}, {std::max(x0, x1), y1, std::max(z0, z1)}, noRamp}); }
  int lamp(const Lamp& l) { lamps_.push_back(l); return (int)lamps_.size() - 1; }
  void floors(); void stores(); void escalators(); void ground0(); void details(); void place();
  int L_marble, L_marbleDark, L_ceil, L_slab, L_wall, L_wallDark, L_glass, L_steel, L_alu, L_dark, L_rubber, L_step, L_shop, L_wood, L_shutter, L_fascia, L_plant, L_plant2, L_soil, L_water,
      L_lampOn, L_lampOff, L_panel, L_screen, L_screenOff, L_white, L_carpet, L_fabric, L_mannequin, L_exit, L_exitOn, L_emerg, L_tape, L_tapeLabel, L_batt, L_ammo, L_ammoLabel, L_med, L_medCross, L_sky, L_led[12];
  int signLook_[14] = {}; int shelfLook_[3] = {};
  std::vector<std::pair<int, float>> fixtures_;   // (batch-less) glowing parts: their look, set by their lamp each frame
  std::vector<std::pair<int, int>> lampLook_;      // lamp → its own look (so it can glow or go dark alone)
  float t_ = 0;
};
}
