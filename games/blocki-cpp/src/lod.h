#pragma once
// BLOCK I (C++): the far view, the way Distant Horizons does it for Minecraft. Past the chunks that are loaded block by block,
// every chunk out to the view's end (up to 100 chunks) is made by the real generator once (trees, mountains, sea and all), boiled down
// to 1 m columns (top height + colour + water) and kept on disk. They are drawn as blocky columns in 64 m regions, coarser with distance
// (1, 2, 4, 8 m: the levels of detail), so the whole world shows from far away and it still looks like blocks.
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include "chunks.h"

namespace blocki {
class FarLand {
 public:
  // atlas: the blocks' pictures (RGBA, 30 x 30 tiles): the columns' colours are their pictures' mean light, tinted like the near blocks.
  // cacheFile: where the columns are kept between games ("" = not kept)
  FarLand(const WorldCfg& cfg, const std::vector<uint8_t>& atlas, int aw, int ah, const std::string& cacheFile, std::vector<uint8_t> cutoutTiles = {});
  ~FarLand();
  void update(const glm::dvec3& focus, int detailR, int viewR, const Chunks& near);   // every frame
  void draw(pge::Frame& f, const pge::Camera& cam) const;
  int chunksReady() const { return (int)nCols_.load(); }
  static constexpr int REG = 64;   // m (4 x 4 chunks)
  // a 1 m column: the ground (top gh, colour) and, when something hangs over it with a gap (tree tops, overhangs), that too (from hb up to h)
  // tiles: the ground's top and side pictures and the hanging part's; tint: the biome's colour for grass and leaves; fl: 1 ground tinted, 2 hanging tinted, 4 hanging see-through (leaves)
  struct Col { int16_t gh = -32768, hb = -32768, h = -32768; uint16_t tile = 0, side = 0, ttile = 0; uint8_t tr = 0, tg = 0, tb = 0, water = 0, fl = 0, pad = 0; };   // heights in dm (-32768 = nothing)
  using ChunkCols = std::array<Col, 256>;
 private:
  struct Region { int rx = 0, rz = 0; bool busy = false, want = false; uint64_t sig = 0, built = ~0ull; GpuPart land, sea; };
  struct MeshJob { int rx, rz, level; uint32_t skip; uint64_t sig; };
  struct MeshOut { int rx, rz; uint64_t sig; std::shared_ptr<CpuPart> land, sea; };
  void work(int idx);
  void makeCols(World& w, int cx, int cz, ChunkCols& out);
  void mesh(const MeshJob& j, MeshOut& o);
  glm::vec3 tileColor(int tile, const double* tint);
  std::shared_ptr<const ChunkCols> cols(int cx, int cz);
  void saveCols(int cx, int cz, const ChunkCols& c);

  WorldCfg cfg_; std::string cacheFile_; std::vector<uint8_t> cutout_;
  std::vector<glm::dvec3> tileLin_;                          // each tile's mean linear colour
  std::vector<std::vector<uint8_t>> tilePx_; int tw_ = 0;    // each tile's pixels (for tinted ones)
  std::mutex colorM_; std::map<int64_t, glm::vec3> tinted_;
  std::mutex colsM_; std::unordered_map<int64_t, std::shared_ptr<const ChunkCols>> cols_; std::atomic<int> nCols_{0};
  std::mutex qM_; std::condition_variable qC_; std::deque<std::pair<int, int>> genQ_; std::deque<MeshJob> meshQ_; std::set<int64_t> asked_;
  std::deque<MeshOut> done_; std::mutex doneM_; std::mutex fileM_;
  std::map<std::pair<int, int>, Region> regions_;
  int lastPcx_ = 1 << 30, lastPcz_ = 1 << 30, lastViewR_ = -1;
  std::atomic<bool> quit_{false}, nearBusy_{false};   // nearBusy: the near chunks are loading: they go first (the far view waits)
  std::map<std::pair<int, int>, int> level_;   // each region's level (changed with a margin, so it does not flicker)
  std::vector<std::thread> th_;
};
}  // namespace blocki
