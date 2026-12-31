#pragma once
// The guns, as a body camera sees them: a 9 mm pistol and a pump shotgun, modelled part by part (slide, frame, barrel, sights with
// glowing dots, hammer, trigger, magazine; receiver, pump, tube, stock), held by gloved hands. Aiming down the sights, recoil that
// kicks the gun and the camera and settles on springs, the slide / pump moving, brass that flies out and bounces with a clink, a
// muzzle flash that lights the room for a moment, bullet holes, sparks and dust where it hits, blood where it hits a shadow.
// Reloads: the magazine drops, a new one goes in, the slide is released; shells are pushed in one by one.
#include <glm/glm.hpp>
#include <vector>
#include "renderer.h"
#include "assets.h"

namespace tlr {
class Mall; class Enemies; class Sound;
struct WeaponInput { bool fire = false, fireHeld = false, aim = false, reload = false, sprint = false, busy = false; float speed = 0; glm::vec2 look{0}; int select = 0; };
class Weapons {
 public:
  void init();
  void loadModels(const std::string& assetsDir);   // the real guns (glTF): when found they replace the built ones
  void reset();   // a new game: the pistol with a full magazine and a spare one
  void tick(float dt, const WeaponInput& in, const glm::mat4& camWorld, Mall& mall, Enemies& en, Sound& snd);   // camWorld: the camera's place (its −z looks ahead)
  void draw(pge::Frame& f, bool hands) const;   // the gun in the hands (camera space → world), the holes, the brass, the sparks
  void lights(pge::Frame& f) const;
  // the guns: 1 Beretta 92 (9 mm) · 2 pump shotgun (12 gauge) · 3 Desert Eagle (.50 AE) · 4 snub-nose revolver (.38 Special)
  static constexpr int N = 5;
  bool owns(int w) const { return w >= 1 && w < N && have[w]; }
  int next(int dir) const { for (int k = 1; k < N; k++) { const int w = ((cur - 1 + dir * k) % (N - 1) + (N - 1)) % (N - 1) + 1; if (have[w]) return w; } return cur; }
  int cur = 1; bool have[N] = {false, true, false, true, true}; int mag[N] = {0, 15, 0, 7, 5}, reserve[N] = {0, 15, 0, 14, 10};
  static constexpr int MAG[N] = {0, 15, 6, 7, 5};
  static const char* ammoLabel(int w) { static const char* L[N] = {"", "9MM", "12GA", ".50AE", ".38SPL"}; return L[w >= 0 && w < N ? w : 0]; }
  static int itemOf(int w) { static const int K[N] = {0, 1, 2, 9, 10}; return K[w >= 0 && w < N ? w : 0]; }      // the gun's picture in the case
  static int ammoItemOf(int w) { static const int K[N] = {0, 3, 4, 11, 12}; return K[w >= 0 && w < N ? w : 0]; }
  float aimK = 0;                 // 0 hip … 1 down the sights (the camera narrows its view)
  glm::vec2 recoilCam{0};         // this frame's kick for the camera (pitch, yaw), springs back
  float noise = 0;                // how loud the last shot was (the shadows hear it)
  bool reloading() const { return reloadT > 0; }
  float bloodFlash = 0;
  void addDecal(const glm::vec3& p, const glm::vec3& n, int kind, float size);
  // a thing on its own (the case's pictures, things lying about): 1 Beretta 2 shotgun 3 9 mm box 4 shells 5 first aid 6 battery 7 tape 8 torch 9 Desert Eagle 10 revolver 11 .50 box 12 .38 box; M puts its middle
  void drawItem(pge::Frame& f, int kind, const glm::mat4& M) const;
  float itemSize(int kind) const { return kind >= 1 && kind <= 12 ? itemSize_[kind] : .2f; }
  glm::vec3 itemHalf(int kind) const { return kind >= 1 && kind <= 12 ? itemHalf_[kind] : glm::vec3(.1f); }   // 0 bullet hole · 1 blood splash · 2 blood pool
 private:
  struct Part { pge::GpuMesh mesh; glm::vec3 color; float metal, rough; glm::vec3 emissive{0}; int move = 0; int mat = -1; };   // move: 1 slide / pump · 2 magazine · 3 hammer · 4 trigger
  // the models: how each sits in the gun's space (bore along −z, the top of the grip's back where the built pistol's is), each part's job
  pge::ModelRef gunM_[N]; glm::mat4 gunA_[N]{glm::mat4(1), glm::mat4(1), glm::mat4(1), glm::mat4(1), glm::mat4(1)}; std::vector<int> roles_[N];   // 0 still · 1 slide · 2 magazine · 3 hammer · 4 trigger · 5 pump · 6 cylinder · 7 crane
  float boreY_[N] = {0, .004f, .012f, .004f, .004f}, muzzleZ_[N] = {0, -.205f, -.735f, -.205f, -.205f};
  glm::vec3 cylC_{0}, craneP_{0}, hamP_{0}; float swingA_ = 0, cylAng_ = 0, cylTarget_ = 0;   // the revolver: its cylinder's axis, the crane's hinge, the hammer's pin (model space), how far it swings out
  void putModel(pge::Frame& f, int w, const glm::mat4& W, bool anim, bool shadows) const;
  float swingK() const; float magOffset() const; float pumpOffset() const;
  // the arms (a real skinned pair, gloved): each hand put on the gun by two-bone IK, the fingers curled round the grip
  pge::ModelRef arms_; int U_[2] = {-1, -1}, L_[2] = {-1, -1}, H_[2] = {-1, -1}, F_[2][5][3]; glm::mat4 camW_{1};
  pge::GpuMesh slideMesh_, frameMesh_; bool split_ = false;   // the pistol cut in two: the slide rides back on each shot
  void drawArms(pge::Frame& f) const;
  std::vector<Part> pistol_, shotgun_, hands_, items_[13]; glm::vec3 itemC_[13]{}, itemHalf_[13]{}; float itemSize_[13]{};
  struct Decal { glm::vec3 p, n; float t, size; int kind; };
  struct Spark { glm::vec3 p, v; float life, max; int kind; };   // 0 spark · 1 dust · 2 blood
  struct Shell { glm::vec3 p, v, axis; float ang, angV, life; int bounces; bool shotgun; };
  std::vector<Decal> decals_; std::vector<Spark> sparks_; std::vector<Shell> shells_;
  // springs: the gun's place and turn in camera space
  glm::vec3 pos_{.11f, -.17f, -.34f}, posV_{0}, rot_{0}, rotV_{0}; glm::vec3 kick_{0}, kickV_{0};
  float cool = 0, slide = 0, reloadT = 0, reloadLen = 0, flashT = 0, pumpT = 0, switchT = 0, swayX = 0, swayY = 0, bobT = 0, triggerT = 0; bool emptyReload = false; int pendingSwitch = 0;
  glm::vec3 muzzleW_{0}; float flashRot_ = 0;
  void fire(const glm::mat4& C, Mall& mall, Enemies& en, Sound& snd);
  glm::mat4 gunW_{1}; float tuck_ = 0, lowered_ = 0; unsigned holeTex_ = 0, bloodTex_ = 0, poolTex_ = 0, flashTex_ = 0;
};
}
