#pragma once
// بقالة الواحة 24: a small all-night store on the old highway. The shop floor (three aisles of shelves, five fridges along the
// left wall, the counter with the register, the phone, the camera monitor and the rules on the wall behind it), the staff
// corridor behind (the storage room, the electrical room with the breaker, the toilet, the mirror, the back door), and outside
// the forecourt under the canopy, the car park, the road and the dark desert. Lights come in groups: the breaker cuts the store
// and the back rooms, the switch behind the counter cuts the storefront, the emergency lamps come on in a blackout.
#include <glm/glm.hpp>
#include <string>
#include <vector>
#include "renderer.h"

namespace tlr {
constexpr float SH = 3.2f;   // the ceiling

struct Collider { glm::vec3 mn, mx; int door = -1; };
struct Lamp { glm::vec3 pos, color{1}, dir{0, -1, 0}; float intensity = 1, range = 9, cosOuter = .5f; int type = 1, group = 0; float flicker = 0, phase = 0, now = 1; bool shadows = false; };
// a door: kind 0 plain · 1 the storage room (it locks) · 2 the back door · 3 a fridge · 4 the staff door
struct Door { glm::vec3 hinge; float width, height; int axis; float open = 0, target = 0, sign = 1; int col = -1; std::string name; int kind = 0; bool locked = false; bool glass = false; };
struct Spot { glm::vec3 pos; std::string name; };   // a thing you use with E (the register, the phone, the monitor, the rules, the switch, the breaker)

class Store {
 public:
  void build();
  void tick(float t, float dt, bool someoneAtFront);
  void draw(pge::Frame& f, const glm::vec3& eye) const;
  void lights(pge::Frame& f, const glm::vec3& eye, int max) const;
  void collide(glm::vec3& p, float r) const;
  bool rayHit(const glm::vec3& o, const glm::vec3& d, float maxT, float& t) const;   // walls, shelves, closed doors
  bool seen(const glm::vec3& a, const glm::vec3& b) const { const glm::vec3 d = b - a; const float L = glm::length(d); float t; return L < 1e-3f || !rayHit(a, d / L, L - .15f, t); }
  int doorAhead(const glm::vec3& eye, const glm::vec3& fwd) const;
  int spotAhead(const glm::vec3& eye, const glm::vec3& fwd, float reach = 1.9f) const;
  std::vector<Door> doors; std::vector<Spot> spots;
  int dStorage = -1, dBack = -1, dStaff = -1, dFridge[5] = {};
  enum { S_REGISTER, S_PHONE, S_MONITOR, S_RULES, S_SWITCH, S_BREAKER, S_COUNT };
  bool power = true, front = true;   // the breaker · the storefront lights
  float slide = 0;                   // the front doors: 0 shut, 1 open
  float flickerAll = 0;              // every light stutters (a scare)
  bool rule14 = false;               // a line in your own handwriting, under the twelve… thirteen rules
  void reset();                      // the night's start: the storage room ajar, the power on, every fridge shut
  static bool behindCounter(const glm::vec3& p) { return p.x > 4.25f && p.x < 7.9f && p.z > -1.0f && p.z < 5.9f; }
  static bool inside(const glm::vec3& p) { return p.z < 6.1f; }
  glm::vec3 mirrorC{5.7f, 1.55f, -7.68f};   // the corridor's mirror (faces the staff door)
 private:
  struct Look { int mat = -1; glm::vec3 color{1}, emissive{0}; float rough = .6f, metal = 0, opacity = 1; bool blend = false, cast = true; unsigned tex = 0; float emK = 0; int group = -1; };
  struct Batch { int look; pge::MeshData md; pge::GpuMesh gpu; };
  std::vector<Look> looks_; std::vector<Batch> batches_; std::vector<int> batchOf_;
  std::vector<Collider> cols_; std::vector<Lamp> lamps_;
  int look(const Look& l) { looks_.push_back(l); return (int)looks_.size() - 1; }
  pge::MeshData& md(int look);
  void box(int look, glm::vec3 c, glm::vec3 size, float ry = 0);
  void quad(int look, glm::vec3 c, float w, float h, float ry, float rx = 0);
  void cyl(int look, glm::vec3 c, float r, float h, int seg);
  void col(float x0, float x1, float y0, float y1, float z0, float z1) { cols_.push_back({{std::min(x0, x1), y0, std::min(z0, z1)}, {std::max(x0, x1), y1, std::max(z0, z1)}}); }
  void wall(int lk, float x0, float z0, float x1, float z1, float y0 = 0, float y1 = SH);   // a wall along x or z, 0.2 thick
  int door(glm::vec3 hinge, float w, float h, int axis, const std::string& name, int kind);
  int lamp(const Lamp& l) { lamps_.push_back(l); return (int)lamps_.size() - 1; }
  bool groupOn(int g) const;
  int L_tile, L_conc, L_asph, L_wall, L_wallDark, L_ceil, L_glass, L_steel, L_alu, L_dark, L_wood, L_paper, L_box, L_white, L_red, L_panel0, L_panel2, L_fridgeIn, L_sign, L_fnum[5],
      L_prod[3], L_rules, L_mirror, L_line, L_emerg, L_screen, L_sand, L_canopy, L_canopyLit, L_car, L_carGlass, L_green;
  float t_ = 0;
};
}
