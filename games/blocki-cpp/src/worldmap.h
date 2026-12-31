// The world map, ported from the original's JourneyMap-style map (J / M): 1 block = 1 pixel when zoomed in, day / night / topo,
// a minimap in the corner, waypoints with beams. What you explored is drawn from the real chunks (what you built shows);
// the rest of the world comes straight from the generator, so the whole world is on the map from the start
// (option: only the places you have been).
#pragma once
#include <memory>
#include "chunks.h"
#include "world.h"
#include <imgui.h>
#include <array>
#include <atomic>
#include <condition_variable>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>



namespace blocki {
struct Settings;

struct Waypoint { std::string name; double x = 0, z = 0, y = 0; uint32_t col = 0xff3f42e8; bool on = true; };

class WorldMap {
 public:
  using MakeTex = std::function<uint64_t(const uint8_t*, int, int)>;
  using UpdTex = std::function<void(uint64_t, const uint8_t*, int, int)>;
  struct Me { double x = 0, y = 0, z = 0, yaw = 0; bool creative = false; };
  WorldMap(MakeTex mk, UpdTex up, std::vector<std::array<float, 3>> tileCol) : mk_(std::move(mk)), up_(std::move(up)), tileCol_(std::move(tileCol)) {}
  ~WorldMap() { stop(); if (saveTh_.joinable()) saveTh_.join(); }

  void start(const WorldCfg& cfg, const std::string& savePath);   // a world starts: the whole world's map starts drawing at once
  void stop();
  void saveTo(std::string& o) const;            // waypoints, in the world's save
  bool loadLine(const std::string& line);
  void saveExplored(bool wait = false);   // wait: leaving the world (it's all on disk when this returns)                          // the explored pictures, next to the save (<save>.jm)
  void tick(Chunks& W, float dt, bool all);     // draws newly loaded / changed chunks into the map
  void uploads();                               // pictures to the GPU (before the frame's drawing)

  // territories (the original's claims): painted block by block on the map (brush / rectangle / eraser), named, a kind and a colour;
  // drawn on both maps; walking into one tells you (claimCheck). Kept in the world's save
  struct Claim { std::string name; int kind = 2; uint32_t col = 0xff3f42e8; int x0 = 0, z0 = 0, w = 0, h = 0; std::vector<uint8_t> m; int n = 0; double cx = 0, cz = 0; uint64_t tex = 0; int tf = 1; };
  std::vector<Claim> claims;
  std::function<void(const std::string&)> say;   // a message on the screen
  std::string claimCheck(double x, double z);    // the message when you walk into / out of one (empty: nothing new)
  bool typing() const { return open && panel_ == 4; }
  void panelTest(int p) { if (p == 5) paintStart(-1); else panel_ = p; }   // tests
  void textIn(const char* s); void keyIn(int sym);
  void paintTest(double x0, double z0, double x1, double z1, const std::string& name);   // tests: a rectangle claim saved at once
  bool open = false;
  void openMap(const Me& me);
  void closeMap() { open = false; panel_ = 0; ctx_ = false; drag_ = false; }
  // returns true when a setting changed (the caller saves them); teleport: creative "go here"
  bool drawFull(ImDrawList* dl, ImVec2 disp, const Me& me, float dt, Settings& set, const std::function<void(double, double, int)>& teleport);   // teleport kind: 0 go there, 1 make it the start point
  void drawMini(ImDrawList* dl, ImVec2 disp, const Me& me, Settings& set, World& w);
  Waypoint& addWaypoint(double x, double z, double y, const std::string& name = std::string());
  std::vector<Waypoint> wps;
  void selectAt(double x, double z) { ctx_ = true; ctxX_ = std::floor(x) + .5; ctxZ_ = std::floor(z) + .5; }   // tests
  void set3D(bool on) { want3_ = v3d_ = on; dist3_ = tdist3_ = 70; }   // tests
  void zoomTo(double x, double z, double ppm) { follow_ = false; zoomAnchor_ = false; cx_ = tcx_ = x; cz_ = tcz_ = z; ppm_ = tppm_ = ppm; }   // tests
  static std::string bioAr(int b);
  void loadCountries(const std::string& file);   // borders, names and real areas (Natural Earth): for the Earth world
  // the 3D view: zoomed right in, the map shows the real world in 3D (the renderer draws it from this camera; chunks load around it)
  bool in3D() const { return open && v3d_; }
  float blend3D() const { return blend3_; }
  void camera3D(double groundY, double& ex, double& ey, double& ez, double& tx, double& ty, double& tz) const;
  void setProject(std::function<bool(double, double, double, ImVec2&)> p) { proj_ = std::move(p); }

 private:
  static constexpr int TS = 256;   // a tile: 256 x 256 pixels; level 0 = 1 m a pixel (a 256 m region), level L = 2^L m a pixel
  struct Tile {
    int level = 0; int64_t tx = 0, tz = 0;
    std::vector<uint8_t> day, topo;       // from the generator
    bool ready = false, asked = false;
    uint64_t tex = 0; int texMode = -1, texVer = -1; int ver = 0; float shown = 0; uint64_t shownFrame = 0;   // ver: the explored data / mask changed
    uint64_t used = 0;
  };
  // an explored region: its pixels while in use, its PNG (what's on disk) always; far ones keep only the PNG (memory stays small)
  struct Explored { std::vector<uint8_t> day, topo, mask; std::shared_ptr<const std::string> png; bool dirty = false, pend = false; uint64_t used = 0; };
  Explored* expGet(int64_t k, bool create) const;     // decoded (from its PNG if needed)
  std::thread saveTh_; std::mutex saveM_; std::vector<std::pair<int64_t, std::shared_ptr<const std::string>>> saved_;   // the map's file is written off the main thread
  static uint64_t tkey(int L, int64_t tx, int64_t tz) { return ((uint64_t)L << 58) | ((uint64_t)(tx & 0x1fffffff) << 29) | (uint64_t)(tz & 0x1fffffff); }
  static int64_t rkey(int64_t rx, int64_t rz) { return (rx << 32) ^ (rz & 0xffffffffLL); }

  Tile& tile(int L, int64_t tx, int64_t tz);
  void want(Tile& t);
  void worker(int id);
  void renderGen(World& w, int L, int64_t tx, int64_t tz, std::vector<uint8_t>& day, std::vector<uint8_t>& topo);
  void buildChunk(Chunks& W, const Chunk& c);
  void compose(const Tile& t, int mode, std::vector<uint8_t>& out) const;
  int levelFor(double ppm) const;
  void drawTiles(ImDrawList* dl, const std::vector<ImVec2>& clip, ImVec2 ctr, double cx, double cz, double ppm, int mode, float alpha = 1);
  bool ensureTex(Tile& t, int tm); uint64_t budgetFrame_ = ~0ull; int budget_ = 0;
  void drawMarks(ImDrawList* dl, ImVec2 c0, ImVec2 c1, ImVec2 ctr, double cx, double cz, double ppm, const Me& me, bool mini, bool round);

  MakeTex mk_; UpdTex up_; std::vector<std::array<float, 3>> tileCol_;
  WorldCfg cfg_; std::string jmFile_; double wx_ = 1000, wz_ = 1000; int lmax_ = 0;
  std::unordered_map<uint64_t, Tile> tiles_; uint64_t frame_ = 0;
  mutable std::unordered_map<int64_t, Explored> exp_; std::unordered_map<int64_t, int> built_;   // explored regions; chunk -> version drawn
  std::set<int64_t> seenR_; int seenVer_ = 0; bool expChanged_ = false;
  std::vector<std::thread> th_; std::mutex m_; std::condition_variable cv_; bool quit_ = false;
  std::vector<uint64_t> queue_;   // tiles to draw (the newest first)
  struct Done { uint64_t k; std::vector<uint8_t> day, topo; };
  std::vector<Done> done_;
  bool all_ = true;
  // the full map's view
  double cx_ = 0, cz_ = 0, ppm_ = 4; bool follow_ = true; int mode_ = 0; bool grid_ = true; int panel_ = 0;   // mode: 0 auto 1 day 2 night 3 topo; panel: 1 options 2 waypoints
  bool drag_ = false; ImVec2 dragAt_; double dcx_ = 0, dcz_ = 0; float moved_ = 0;
  bool ctx_ = false; ImVec2 ctxAt_; double ctxX_ = 0, ctxZ_ = 0;
  // textures: a fixed pool (the UI's descriptor pool is limited), reused by whatever tile is in view
  static constexpr int MAXTEX = 280;
  std::vector<uint64_t> freeTex_; int texCount_ = 0;
  uint64_t takeTex();
  std::function<uint64_t(uint64_t)> al_; std::unordered_map<uint64_t, uint64_t> smooth_; uint64_t smoothTex(uint64_t t);
 public:
  void setAlias(std::function<uint64_t(uint64_t)> a) { al_ = std::move(a); }   // the same picture with smooth filtering
  void setMax3D(double m) { max3_ = m; }
  void setReady3D(bool r) { ready3_ = r; }
  void setFov(double f) { fov_ = f; }   // 3D only this far (the blocks' full quality reach)
 private:
  double max3_ = 150;
  double tppm_ = 4, tcx_ = 0, tcz_ = 0; bool globe_ = false; double dlon_ = 0, dlat_ = 0;   // where the view glides to; the Earth seen as a globe from far
  void drawGlobe(ImDrawList* dl, ImVec2 ctr, ImVec2 a0, ImVec2 a1, int mode, const Me& me, float alpha);
  bool screenLL(ImVec2 p, ImVec2 ctr, double gr, double& lon, double& lat) const;
  bool want3_ = false, ready3_ = false; double tdist3_ = 120, fov_ = 80; float blend3_ = 0;   // the 3D view: asked for, its blocks there, the cross-fade
  bool zoomAnchor_ = false, anGlobe_ = false; ImVec2 anS_; double anX_ = 0, anZ_ = 0, anLon_ = 0, anLat_ = 0;   // the point kept under the mouse while zooming
  ImVec2 spaceView(ImDrawList* dl, ImVec2 ctr, ImVec2 a0, ImVec2 a1, double minP, double minSpace);
  void dropTile(Tile& t) { if (t.tex) { freeTex_.push_back(t.tex); t.tex = 0; t.texVer = -1; t.shown = 0; } }
  bool lonLat(double x, double z, double& lon, double& lat) const;
  std::string where(double x, double z) const;
  // countries (Earth worlds): rings in longitude / latitude, and placed on the world
  struct Country { std::string name; double area = 0; std::vector<std::vector<std::array<float, 2>>> ll; std::vector<std::vector<std::array<double, 2>>> w; double bx0 = 0, bz0 = 0, bx1 = 0, bz1 = 0, lx = 0, lz = 0, lon0 = 0, lat0 = 0; };
  std::vector<Country> countries_; bool countriesPlaced_ = false; void placeCountries();
  int countryAt(double x, double z) const;
  bool borders_ = true, stats_ = false;   // layers
  int cmpC_ = -1; bool cmpTool_ = false, cmpHeld_ = false; double cmpLon_ = 0, cmpLat_ = 0;   // the size comparison
  void drawCountries(ImDrawList* dl, ImVec2 a0, ImVec2 a1, ImVec2 ctr, bool lore, int hover);
  void drawCompare(ImDrawList* dl, ImVec2 a0, ImVec2 a1, ImVec2 ctr);
  void distortion(double x, double z, double& area, double& ang) const;
  // the 3D view's camera
  bool v3d_ = false; double dist3_ = 120, yaw3_ = 0, pitch3_ = .9; bool rot_ = false; ImVec2 rotAt_; double ryaw_ = 0, rpitch_ = 0;
  std::function<bool(double, double, double, ImVec2&)> proj_;
  // territories
  struct Paint { std::map<int64_t, std::vector<uint8_t>> t; int tool = 0, size = 3, edit = -1, count = 0; bool erase = false, down = false, rect = false; double lx = 0, lz = 0, rx0 = 0, rz0 = 0, rx1 = 0, rz1 = 0; uint32_t col = 0; };
  std::unique_ptr<Paint> paint_; int inClaim_ = -1; bool inClaimInit_ = false;
  struct Form { int x0 = 0, z0 = 0, w = 0, h = 0, n = 0; std::vector<uint8_t> m; int edit = -1, kind = 2; uint32_t col = 0; std::string name; } form_; int delAsk_ = -1;
  void claimPrep(Claim& c); void claimTex(Claim& c); bool claimHas(const Claim& c, int x, int z) const;
  void paintPx(int x, int z, int v); void paintBrush(double gx, double gz); void paintStart(int edit); void paintEnd(bool ok);
  void drawClaims(ImDrawList* dl, ImVec2 c0, ImVec2 c1, ImVec2 ctr, double cx, double cz, double ppm, bool mini);
};

}  // namespace blocki
