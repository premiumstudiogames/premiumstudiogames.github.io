#pragma once
// BLOCK I (C++): playing the world like the original — creative and survival. Survival: the bag and the hotbar with real
// stacks (invAdd's order), holding the button to break a block in the original's time (HARD x size / tool), each hit
// knocking a lump off where it lands (a 20 x 20 grid of pieces per block, the original's dmgChunk) with the lumps falling
// away, and what the block drops (dropsOf) lying on the ground until you walk over it. Placing takes from the hand.
// Creative: blocks break at once and the hotbar never runs out (the original's 'c' mode).
#include <functional>
#include <map>
#include <random>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "chunks.h"

namespace pge { struct Frame; }

namespace blocki {

enum class Mode { Creative, Survival };

struct Inventory {
  int hot[9] = {0}, hn[9] = {0};      // hotbar items and (survival) how many in each square
  std::map<int, int> bag;             // the rest of what you carry
  int sel = 0;
  static int stackOf(int m);
  int hotCount(int m) const;
  int count(int m) const;
  int add(Mode mode, int m, int n);   // returns how many went in (invAdd)
  bool takeHand(Mode mode);           // one from the selected square (placing)
  int bagCells() const;               // squares the bag uses
};

struct Drop { int m, n; glm::vec3 p, v; float t, ph; };
struct Debris { int m; glm::vec3 p, v, w, rot, size; float t, life; bool rest; };
struct Damage { int x, y, z, s, sy, m, Gy; std::vector<uint8_t> v; float prog = 0; double last = 0; bool dirty = true; int gone = 0; CpuPart mesh; GpuPart gpu; };

double HARD(int m);
double breakTime(const Block& b);
std::vector<std::pair<int, int>> dropsOf(const Block& b, std::mt19937& rng);

class Play {
 public:
  explicit Play(Chunks& w) : W(w) {}
  Mode mode = Mode::Creative;
  Inventory inv;
  int sizeI = 4;                      // 0..4: 20 cm .. 1 m (Z / X)
  bool mining = false;                // the break button held (survival)
  std::string toast; double toastT = 0;
  float swing = 0;

  // aim: the block under the crosshair and where the ray met it (cells)
  struct Aim { bool ok = false; int x, y, z, nx, ny, nz; glm::dvec3 p; };
  void tick(double dt, const Aim& a, const glm::dvec3& player);
  void pressBreak(const Aim& a);      // the button goes down
  void releaseBreak();
  bool place(const Aim& a, const std::function<bool(int, int, int, int)>& blocked);
  int curSize() const { static const int S[5] = {1, 2, 3, 4, 5}; return S[sizeI]; }
  void draw(pge::Frame& f);
  float mineProgress() const { return mineKey_ >= 0 ? (float)std::min(1.0, mineT_ / mineNeed_) : 0.f; }
  void say(const std::string& s) { toast = s; toastT = 2.2; }

 private:
  Chunks& W;
  std::mt19937 rng_{1234567};
  std::vector<Drop> drops_; std::vector<Debris> debris_; std::vector<Damage> dmg_;
  long long mineKey_ = -1; double mineT_ = 0, mineNeed_ = 1, mineTap_ = 0;
  GpuPart dropGpu_, debrisGpu_;
  Damage* dmgFor(const Block& b);
  void dmgDrop(size_t i);
  void dmgChunk(Damage& d, float f, glm::dvec3 hp, glm::ivec3 n);
  void dmgMesh(Damage& d);
  void breakNow(const Aim& a, bool drops);
  void spawnDrop(int m, int n, glm::vec3 p);
  void debrisSpawn(int m, glm::vec3 p, float size, glm::vec3 n);
};

void addBox(CpuPart& out, glm::vec3 mn, glm::vec3 mx, int m, const glm::mat3* rot = nullptr, glm::vec3 c = glm::vec3(0), float lightK = 1.f);
}  // namespace blocki
