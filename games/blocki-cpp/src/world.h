#pragma once
// BLOCK I (C++): world generation, ported line by line from the original (reference/world-worker.js).
// The same seed and settings give the same blocks as the original: tests/world_test.cpp compares whole chunks.
#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "noise.h"

namespace blocki {

constexpr double C = 0.2, WATER = 2.4;
constexpr int HC = 100, CS = 80, CELLS = 640000, CY_MIN = -490, CY_MAX = 1510, NCY = 400, CBW = 16, CCELLS = 102400;
constexpr int BEDROCK = 189, SNOWB = 10, GRAVEL = 19, CLAYB = 20, STUMP = 86, LIFT = 28, ORE = 62, DIAORE = 87, COALORE = 118;
constexpr int EARTH_W = 8192, EARTH_H = 4096, CITY_Y = 25, SIDEW = 3, CHM = 16, WMETERS = 4000;
constexpr double EM_X = 4891.9697265625, EM_Y = 4883.772216796875, ROX = 25233901.9932, ROZ = 7258092.9645, RIY_R = 15000;
constexpr int GOLDORE = 191, CUORE = 193, LAPORE = 195, REDORE = 197, EMORE = 199, DSLATE = 154, TUFFB = 156, OBSID = 188;
constexpr int DGOLDORE = 192, DREDORE = 198, DLAPORE = 196, GRIDF = 720, DRB1 = 162, DRB2 = 160, DRB3 = 331;
// the original's BMAT table
namespace BM {
constexpr int snow = 354, ice = 355, pice = 356, bice = 357, sand = 4, rsand = 182, sandst = 180, rsandst = 183, gravel = 184, mud = 185,
              moss = 358, clay = 20, mushB = 368, mushR = 369, stem = 245, tc = 278, deepT = 179, blackC = 73, lantern = 344, dryG = 371, cactus = 812;
constexpr int tcs[8] = {280, 279, 283, 291, 293, 287, 280, 283};
}

// GENV: the original mixes numbers (0..5) and names; the names get negative codes so "GENV>=2" stays the same test
enum : int { G_FLAT = -1, G_FLAT1 = -2, G_DGE = -3, G_ZC = -4, G_OCEAN = -5, G_DRAGON = -6 };
int genvFromName(const std::string& s);  // "flat1" -> G_FLAT1, "5" -> 5

enum Bio : uint8_t {
  B_NONE = 0, B_ocean, B_deep_ocean, B_frozen_ocean, B_warm_ocean, B_beach, B_snowy_beach, B_stony_shore, B_river, B_frozen_river, B_mushroom,
  B_plains, B_snowy_plains, B_ice_spikes, B_desert, B_savanna, B_badlands, B_forest, B_birch_forest, B_dark_forest, B_flower_forest,
  B_cherry_grove, B_taiga, B_snowy_taiga, B_jungle, B_sparse_jungle, B_swamp, B_meadow, B_grove, B_snowy_slopes, B_jagged_peaks,
  B_frozen_peaks, B_stony_peaks, B_windswept_hills, B_lush_caves, B_dripstone_caves, B_deep_dark, B_snow, B_COUNT
};
const char* bioName(int b);
const double* bioTint(int b);  // nullptr for the cave biomes (no tint in the original)

struct WorldCfg {
  int32_t seed = 1;
  int genv = 2, biov = 0;
  double bscale = 1, spx = 500, spz = 500, wsz = 1000, gox = 0, goz = 0;
  bool hasOres = false;
  bool earthN = false;                   // the natural world shaped like the real Earth (x = metres from 180°W, z = metres from the North Pole)
  bool natSpawn = false;                 // the start is like the rest of the world: nothing flattened, no lift (new worlds)
  std::vector<std::array<int, 8>> ores;  // [ore, deepslate ore, veins, size, minY, maxY, triangular, special]
  std::vector<uint8_t> ebits;            // the earth mask (GENV 3/4), 8192x4096 bits
};

struct Clim { double T, H, C, E, W, PV, riv, mush, h; uint8_t b; };

// one generated 16 m chunk, laid out exactly like the original's worker reply
struct GenChunk {
  int cx = 0, cz = 0, x0 = 0, z0 = 0;
  std::vector<uint16_t> g;     // block id per 20 cm cell of the 0..20 m band (CS*CS*HC)
  std::vector<uint8_t> sol;    // 1 = solid opaque cell
  std::vector<int32_t> rec;    // 8 ints per block: x,y,z,s,m,p,sy,r
  std::vector<uint16_t> gc;    // 1 m cells above and below the band (CBW*CBW*NCY)
  std::vector<float> ctop;     // the ground's height per 1 m column (CBW*CBW)
  std::vector<uint8_t> cav;    // caves inside the band per 1 m cell (empty = none)
  int nblocks = 0;
  // the skin (skin.cpp): fine pieces (x, y, z, s, m in 20 cm cells) over the 1 m cells outside the band — mountains' outsides and caves' walls —
  // and the 1 m cells they take the place of (indices into gc)
  std::vector<int32_t> skin; std::vector<int> skinClr;
};

class World {
 public:
  explicit World(const WorldCfg& c);
  const WorldCfg& cfg() const { return c_; }
  GenChunk gen(int cx, int cz);

  // the original's functions (names kept)
  int terrainCells(int x, int z);
  double terrainH(int x, int z);
  int biomeAt(double mx, double mz);
  const Clim& climate(double mx, double mz);
  const double* biomeTint(int x, int z);   // grass/leaf colour: smooth blend of the biomes around (7x7 m), interpolated between metres
  static inline bool refTint = false;     // tests: the original's 8x8 cached colour
  bool caveAir(double mx, double my, double mz, double surf);
  int caveBiome(double mx, double my, double mz, double surf);
  double mountainM(double mx, double mz);
  struct Portal { bool ok = false; double x = 0, z = 0, y = 0; bool ret = false; };
  const Portal& portalSite();
  bool inPortalZone(double xm, double zm);
  double cityW(double gx, double gz) const;
  int cityTop(double gx, double gz) const;
  bool isEarth() const { return c_.genv == 3 || c_.genv == 4; }
  bool isEvent() const { return c_.genv == 4; }
  bool deepOn() const { return c_.genv == 5; }
  void trimCaches(size_t maxEntries) { if (clim_.size() > maxEntries) clim_.clear(); if (bt_.size() > maxEntries) bt_.clear(); if (bm_.size() > maxEntries) bm_.clear(); if (eL_.size() > maxEntries) eL_.clear(); if (eL2_.size() > maxEntries) eL2_.clear(); }   // the far view's generator: memory stays bounded

 private:
  WorldCfg c_;
  std::unordered_map<int64_t, Clim> clim_;
  std::unordered_map<int64_t, std::array<double, 3>> bt_, bm_;
  const double* metreTint(int X, int Z);
  std::unordered_map<int64_t, double> eL_, eL2_;   // the Earth's land (8 m grid) and how far inland (512 m grid)
  double earthGrid(std::unordered_map<int64_t, double>& m, double step, double x, double z, bool wide);
  Portal portal_; bool portalDone_ = false;
  int32_t sd(int k) const { return (int32_t)((uint32_t)c_.seed + (uint32_t)k); }
  int zcCells(double gx, double gz);
  double terrainOffset(const Clim& c, double x, double z);
  int pickBiome(const Clim& c);
  int earthCells(int x, int z);
  double landAt(double gx, double gz);
  int eBit(int px, int py) const;
  int earthBiome(double gx, double gz);
  std::unordered_map<int64_t, int> oreVeins(int cx, int cz);
  struct Ctx;
  void deepPrep(Ctx& ch);
  void genDeep(Ctx& ch);
  void genNatural(Ctx& ch);
  void genBiome2(Ctx& ch);
};

// JS helpers
inline double jsround(double x) { double r = std::floor(x); return (x - r >= 0.5) ? r + 1 : r; }
double jshypot(double a, double b);  // V8's Math.hypot (same last bit)
void makeSkin(World& w, GenChunk& g);   // skin.cpp: the 20 cm skin over the 1 m cells outside the band (mountains, caves)

}  // namespace blocki
