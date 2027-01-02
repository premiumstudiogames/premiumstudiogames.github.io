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

struct ImDrawList;

namespace pge { struct Frame; }

namespace blocki {

enum class Mode { Creative, Survival };

constexpr int HOTN = 11;              // the hand row: 1..9, then 0 (left end) and − (right end), like the original's HOT
constexpr int BAGW = 9, BAGH = 3, BAGN = 27;
struct Slot { int m = 0, n = 0; explicit operator bool() const { return m > 0 && n > 0; } };
extern int g_stackMax;
struct Inventory {
  int hot[HOTN] = {0}, hn[HOTN] = {0}; // hand row items and (survival) how many in each square
  std::map<int, int> bag;             // the rest of what you carry (not counting the hand row)
  int bl[BAGN] = {0};                 // where each thing sits in the bag's 27 squares (the original's SV.bl)
  int wantM = 0, wantA = -1;          // a stack just dropped on this square goes there
  int sel = 0;
  static int stackOf(int m);
  static void sizeOf(int m, int& w, int& h);
  int hotCount(int m) const;
  int bagCount(int m) const { auto it = bag.find(m); return it == bag.end() ? 0 : it->second; }
  int count(int m) const;
  int add(Mode mode, int m, int n);   // returns how many went in (invAdd)
  void take(int m, int n);            // from the bag first, then the hand row (invTake + hotFix)
  bool takeHand(Mode mode);           // one from the selected square (placing)
  int bagCells() const;               // squares the bag uses
  int room(int m) const;              // how many more of m fit (invRoom)
  void layout(int cnt[BAGN]);         // the bag's squares: what is where and how many (bagLayout)
  void bagAdd(int m, int n) { if (n <= 0) return; bag[m] += n; }
  void bagSub(int m, int n) { auto it = bag.find(m); if (it == bag.end()) return; it->second -= n; if (it->second <= 0) bag.erase(it); }
};

struct Drop { int m, n; glm::dvec3 p; glm::vec3 v; float t, ph; };   // p: world metres (double)
struct Debris { int m; glm::dvec3 p; glm::vec3 v, w, rot, size; float t, life; bool rest; };
struct Damage { int x, y, z, s, sy, m, Gy; std::vector<uint8_t> v; float prog = 0; double last = 0; bool dirty = true; int gone = 0; CpuPart mesh; GpuPart gpu; };

double HARD(int m);
double breakTime(const Block& b, int held);
double toolMul(int m, int held);
std::vector<std::pair<int, int>> dropsOf(const Block& b, std::mt19937& rng);

class Play {
 public:
  explicit Play(Chunks& w) : W(w) {}
  Mode mode = Mode::Creative;
  Inventory inv;
  int sizeI = 4;                      // 0..4: 20 cm .. 1 m, 5..7: 1 / 5 / 10 cm pieces (Z / X)
  // the build settings (C, the original's buildMenu): how a piece sits where you point — snap: 'c' its middle where you point (20 cm
  // steps), 'g' on a grid of its own size, 'f' at the edge of the block; align: 'o' like the snap, 'm' in the middle of the block you
  // point at, 'e' on the line between it and the next block; the building grid drawn on the surface (thin lines every 20 cm)
  char snap = 'c', align = 'o'; bool bgrid = true;

  bool mining = false;                // the break button held (survival)
  std::string toast; double toastT = 0;
  float swing = 0;
  std::function<bool(int, int)> guard; std::string guardMsg = "منطقة البوابة النجمية محمية: ما تقدر تكسر أو تبني فيها";   // a protected place (the Stargate's 64 m): no breaking or building there

  // aim: the block under the crosshair and where the ray met it (cells)
  struct Aim { bool ok = false; int x, y, z, nx, ny, nz; glm::dvec3 p; };
  void placeSpot(const Aim& a, int s, int o[3]) const;   // the original's placeSpot
  // what a click would build now (the ghost box): its corner, size and height, whether it fits, its facing; false: nothing to build
  bool ghostOf(const Aim& a, int& x, int& y, int& z, int& s, int& sy, int& fx, int& fz, int& r) const;
  void tick(double dt, const Aim& a, const glm::dvec3& player);
  void pressBreak(const Aim& a);      // the button goes down
  void releaseBreak();
  bool place(const Aim& a, const std::function<bool(int, int, int, int)>& blocked);
  int curSize() const { static const int S[8] = {1, 2, 3, 4, 5, 1, 1, 1}; return S[std::clamp(sizeI, 0, 7)]; }   // 5..7: the 1 / 5 / 10 cm pieces (in a 20 cm cell)
  void draw(pge::Frame& f);
  float mineProgress() const { return mineKey_ >= 0 ? (float)std::min(1.0, mineT_ / mineNeed_) : 0.f; }
  void say(const std::string& s) { toast = s; toastT = 2.2; }
  float mineMul = 1;                  // the character's level (mining): faster
  std::function<void(int what, int m, glm::dvec3 p)> sfx;   // sounds (life.cpp): 0 a block broke · 2 a hit while breaking
  void dropAt(int m, int n, glm::dvec3 p) { if (m > 0 && n > 0) spawnDrop(m, n, p); }   // something left on the ground (a creature's drops)

  // ---- crafting like Minecraft (2 x 2 in the bag, 3 x 3 on the table), furnaces, chests, throwing (craft.cpp)
  int armorWorn = 0;                  // the armour on the character (the bag's chest square)
  char station = 0;                   // 0 closed · 'i' the bag (E) · 'c' crafting table · 'f' furnace · 'o' oven · 'x' chest
  int N = 2; Slot grid[9]; Slot cur;  // the crafting squares and what the pointer holds (survival: out of the bag meanwhile)
  int hintS = -1, hintL = -1;         // the last recipe that matched is tried first (MCC.hint)
  struct Match { int o = 0, n = 0; };
  Match match();
  void craftTake(bool all);           // click on the result (Shift: as many as you can)
  void slotOp(Slot* g, int i, bool right);
  void gridClick(int i, bool right, bool shift);
  void bagClick(int m, int n, bool right, bool shift);
  void bagDrop(bool right, int at = -1);
  void hotClick(int i, bool right, bool shift);
  void listClick(int m, bool right);  // creative: every item, free
  void gather();                      // double click: collect matching items into the held stack
  void spread(const std::vector<int>& cells, bool right);   // a held stack swept over grid squares
  void returnAll();
  // the recipe book (the original's mccBookList / mccFill): every recipe that fits these squares, the ones you can make first; a click puts it in the squares
  struct BookItem { bool shaped = true; int ri = 0, o = 0, n = 0; bool can = true; };
  std::vector<BookItem> bookList() const;
  void bookFill(const BookItem& b);
  bool bookOpen = false, bookOnlyCan = false;
  void give(int m, int n);            // into the bag, what doesn't fit falls at your feet
  int takeSurv(int m, int n);
  bool openStation(char k, const std::string& chest = std::string(), int chestN = 27);
  void closeStation();
  struct Job { int o = 0, left = 0; double t = 0; };
  Job jobs[2]; std::vector<Job> jobQ[2]; int fuel = 0;   // [0] furnace, [1] oven
  bool canMake(int r, int times) const;
  void make(int r, int times);
  int fuelUnits() const;
  bool takeFuel();
  std::map<std::string, std::vector<Slot>> chests; std::string chestOpen; int chestN = 27;
  void chestClick(int i, bool right, bool shift);
  int chestPut(int m, int n);
  bool use(const Aim& a);             // the right button on a crafting table, furnace or chest
  glm::dvec3 me{0}; double meYaw = 0, mePitch = 0;   // where the player is (throwing)
  void throwHeld(bool all);           // Q (Ctrl+Q: the whole stack)
  void throwOut(int m, int n);        // from the bag screen (Q over a square)
  // the game is kept between sessions (save.cpp)
  void saveTo(std::string& out) const;
  bool loadFrom(const std::string& in);

 private:
  Chunks& W;
  std::mt19937 rng_{1234567};
  std::vector<Drop> drops_; std::vector<Debris> debris_; std::vector<Damage> dmg_;
  long long mineKey_ = -1; double mineT_ = 0, mineNeed_ = 1, mineTap_ = 0;
  std::vector<Block> spinners_; GpuPart spinGpu_;   // model blocks with a turning part
  GpuPart dropGpu_, debrisGpu_, modelsGpu_; int modelsV_ = -1; float lidA_ = 0; std::string lidKey_; double dtLast_ = 0;
  const Block* mainOf(const Block* b) const;
  Damage* dmgFor(const Block& b);
  void dmgDrop(size_t i);
  void dmgChunk(Damage& d, float f, glm::dvec3 hp, glm::ivec3 n);
  void dmgMesh(Damage& d);
  void breakNow(const Aim& a, bool drops);
  Drop* spawnDrop(int m, int n, glm::dvec3 p);
  void debrisSpawn(int m, glm::dvec3 p, float size, glm::vec3 n);
};

class Play;
void jobTickAll(Play& p, double dt);
void addBox(CpuPart& out, glm::vec3 mn, glm::vec3 mx, int m, const glm::mat3* rot = nullptr, glm::vec3 c = glm::vec3(0), float lightK = 1.f);
void addWedge(CpuPart& out, glm::vec3 mn, float size, int m, int r, const glm::mat3* rot = nullptr, glm::vec3 c = glm::vec3(0), float lightK = 1.f);
}  // namespace blocki
