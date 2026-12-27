#pragma once
// BLOCK I (C++): the far view. Past the chunks that are loaded block by block, the land is drawn from the generator's own heights and biomes
// as light terrain tiles (64 m each, coarser with distance: 2, 4, 8 m), with the sea over it: the view can reach 100 chunks (1.6 km).
#include <atomic>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "chunks.h"

namespace blocki {
class FarLand {
 public:
  // grassTile: the grass top's pixels (RGBA, tw x tw): the far grass gets the same colour as the near blocks (each pixel tinted like the shader does)
  FarLand(const WorldCfg& cfg, std::vector<uint8_t> grassTile, int tw);
  ~FarLand();
  // every frame: which tiles to have (from the detail radius to the view's end, in chunks), uploads finished ones
  void update(const glm::vec3& focus, int detailR, int viewR, const Chunks& near);
  void draw(pge::Frame& f, const pge::Camera& cam) const;
  static constexpr int TILE = 64;   // m
 private:
  struct Tile { int tx = 0, tz = 0, step = 0; bool busy = false, want = false; GpuPart land, sea; };
  struct Job { int tx, tz, step; };
  struct Out { int tx, tz, step; std::shared_ptr<CpuPart> land, sea; };
  void work();
  void build(World& w, const Job& j, Out& o);
  glm::vec3 grassColor(const double* tint);
  WorldCfg cfg_; std::vector<uint8_t> grass_; int gtw_ = 0; std::map<int64_t, glm::vec3> grassCache_;
  std::map<std::pair<int, int>, Tile> tiles_;
  std::deque<Job> jobs_; std::deque<Out> done_; std::mutex m_; std::condition_variable cv_; std::atomic<bool> quit_{false};
  std::thread th_;
};
}  // namespace blocki
