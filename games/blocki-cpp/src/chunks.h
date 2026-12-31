#pragma once
// BLOCK I (C++): the loaded world around the player. Chunks are generated and meshed on background threads with the ported
// original code (world.cpp, mesher.cpp), then uploaded and drawn by Premium Engine's renderer.
#include <array>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>

#include "mesher.h"
#include "world.h"

namespace pge { struct Frame; struct Camera; }

namespace blocki {

// the engine's voxel vertex (native/src/voxel.cpp VVert): same layout
struct VVert { float x, y, z, u, v; uint8_t r, g, b, ao; int8_t nx, ny, nz, pad; uint16_t tile; uint8_t flags, pad2; };
static_assert(sizeof(VVert) == 32, "VVert layout");

struct GpuPart { unsigned vao = 0, vbo = 0, ibo = 0; int count = 0; glm::vec3 mn{0}, mx{0}; glm::dvec3 at{0}; void free(); };   // at: where its vertices' 0 is in the world (they are local to it)
// the render anchor: everything drawn is placed relative to it (a whole metre point near the player, moved now and then),
// so floats stay exact even millions of metres from the world's corner
extern glm::dvec3 g_anchor;
inline glm::vec3 relA(const glm::dvec3& p) { return glm::vec3(p - g_anchor); }
void drawPart(pge::Frame& f, const GpuPart& gp, bool visible, bool water = false);   // adds it to the frame at its place relative to the anchor
struct CpuPart { std::vector<VVert> v; std::vector<uint32_t> i; glm::vec3 mn{1e9f}, mx{-1e9f}; };

struct Block { int x, y, z, s, sy, m, k, r; bool p; bool hid = false; };   // hid: being broken (play.cpp draws its pieces instead)
// a block's ground footprint in cells: s x s, except the long parts (the suspension spring, 47: 1 wide, 3 long, its length along its
// facing: r even along z, odd along x). x, z is the footprint's corner; everything that walks a block's cells goes through this.
inline void footprint(int m, int s, int r, int& fx, int& fz) { fx = fz = s; if (m == 47) { const bool alongZ = (r & 1) == 0; fx = alongZ ? s : 3 * s; fz = alongZ ? 3 * s : s; } }
inline int footX(const Block& b) { int fx, fz; footprint(b.m, b.s, b.r, fx, fz); return fx; }
inline int footZ(const Block& b) { int fx, fz; footprint(b.m, b.s, b.r, fx, fz); return fz; }

struct Chunk {
  int cx = 0, cz = 0, x0 = 0, z0 = 0;
  bool gen = false;                 // generated (blocks in)
  std::vector<Block> b;             // index = block id inside the chunk (b[0] unused, like the original)
  std::vector<uint16_t> g, gc; std::vector<uint8_t> sol, cav; std::vector<float> ctop;
  std::vector<uint8_t> w;           // water cells below sea level (CS*CS*WL)
  int meshV = 0, meshAsked = -1, cmeshV = 0, cmeshAsked = -1;   // versions: a change bumps meshV, a finished job brings the asked one
  bool meshBusy = false, cmeshBusy = false;
  GpuPart solid, water, cU, cL;
  // loose blocks: pieces outside the 20 m band (the skin of mountains and caves, what is built there): per 20 cm column, the runs of cells they fill
  struct LzRun { int16_t y0, y1; uint32_t id; };   // cells y0 .. y1-1 belong to block id
  std::vector<std::vector<LzRun>> lz;   // CS*CS columns (empty: none in this chunk)
  uint32_t lzAt(int x, int y, int z) const { if (lz.empty()) return 0; for (const LzRun& r : lz[(x - x0) + CS * (z - z0)]) if (y >= r.y0 && y < r.y1) return r.id; return 0; }
  void lzFill(const Block& b, uint32_t id);   // marks (id) or clears (0) its cells
};

class Chunks {
 public:
  Chunks(const WorldCfg& cfg, int threads = 0);
  ~Chunks();
  void setAtlas(unsigned tex, int tiles, std::vector<uint8_t> cutoutTiles) { atlas_ = tex; tiles_ = tiles; cutout_ = std::move(cutoutTiles); }
  void update(const glm::dvec3& focus, int viewR);   // main thread, every frame
  void draw(pge::Frame& f, const pge::Camera& cam) const;
  bool ready(const glm::dvec3& p) const;             // the chunk under p and its neighbours are meshed
  int pendingJobs() const { return (int)pending_.load(); }
  size_t loadedCount() const { return map_.size(); }
  bool meshed(int cx, int cz) const { Chunk* c = get(cx, cz); return c && c->gen && c->meshAsked >= 0 && !c->meshBusy; }   // its blocks are drawn (the far view leaves it out)

  // the world's cells (fine 20 cm coordinates). id: block id in its chunk, -1 = not loaded
  Chunk* chunkAt(int x, int z);
  const Chunk* chunkAt(int x, int z) const;
  int getId(int x, int y, int z) const;
  const Block* blockAt(int x, int y, int z) const;
  int cGet(int x, int y, int z) const;              // coarse cell material (y in fine units), -1 = not loaded
  bool solidCell(int x, int y, int z) const;        // collides (blocks that aren't plants, coarse cells)
  int topSolid(int x, int z) const;                 // the first free cell above the highest solid one in the band
  bool waterAt(int x, int y, int z) const;
  World& world() { return main_; }
  bool breakAt(int x, int y, int z);                 // removes the block (or the 1 m cell) at this cell
  bool place(int x, int y, int z, int s, int m, int sy = 0, int r = 0);   // a block of s cells (sy tall), corner at this cell, facing r
  std::vector<const Chunk*> loaded() const;
  int modelsVersion() const { return modelsV_; }   // changes when blocks with their own model may have come or gone
  void setHidden(int x, int y, int z, bool on);      // the block at this cell stops / starts being drawn by its chunk
  // everything the player broke and built, chunk by chunk, in order: played again when a chunk is made (and saved with the game)
  struct Edit { int op, x, y, z, s, m, sy, r; };            // op 0: broke the block at this cell · 1: placed a block of s cells
  std::unordered_map<int64_t, std::vector<Edit>>& edits() { return edits_; }
  int editsVersion() const { return editsV_; }
  std::function<void(const Edit&)> onEdit;                  // the network: a change made here goes to the others
  void applyRemote(const Edit& e);
  Edit lastPlaced{}; int placeSeq = 0;                       // the last block put in the world (drag building starts from it)                          // a change from another player (kept for later if its chunk isn't here yet)

 private:
  WorldCfg cfg_; World main_;
  std::unordered_map<int64_t, std::unique_ptr<Chunk>> map_;
  static int64_t key(int cx, int cz) { return ((int64_t)cx << 32) ^ (uint32_t)cz; }
  Chunk* get(int cx, int cz) const { auto it = map_.find(key(cx, cz)); return it == map_.end() ? nullptr : it->second.get(); }
  // the background threads: each has its own World (the original's workers too)
  struct Job { std::function<void(World&)> run; };
  std::vector<std::thread> th_; std::deque<std::function<void(World&)>> q_; std::mutex qm_; std::condition_variable qc_; bool stop_ = false;
  std::deque<std::function<void()>> done_; std::mutex dm_; std::atomic<int> pending_{0};
  void post(std::function<void(World&)> job);
  void requestMesh(Chunk& c);
  void requestCmesh(Chunk& c);
  void applyGen(Chunk& c, Chunk&& prepared);
  void buildWater(Chunk& c, CpuPart& out) const;
  std::unordered_map<int64_t, std::vector<Edit>> edits_; bool replaying_ = false, netRx_ = false; int editsV_ = 0, modelsV_ = 0;
  void logEdit(const Chunk& c, const Edit& e);
  unsigned atlas_ = 0; int tiles_ = 0; std::vector<uint8_t> cutout_;
  glm::dvec3 focus_{0};
};

void uploadPart(GpuPart& gp, const CpuPart& cp, bool dynamic = false, glm::dvec3 at = glm::dvec3(0));   // dynamic: changes often (no ray tracing structure)
extern bool g_vulkan;   // the world is drawn by the Vulkan renderer (vkr.h)
}  // namespace blocki
