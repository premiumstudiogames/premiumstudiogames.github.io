#pragma once
// BLOCK I (C++): the world's life, ported from the original. The day and the night (a 20-minute day, the sun and the moon,
// the stars), the weather (clear, cloudy, rain, storm, fog; snow where it's cold), survival (health, food, water, air,
// falling, drowning, starving, death and coming back), the sounds (made by code, like the original's Web Audio), the
// creatures (sheep, cows, chickens, six kinds of zombies, mercenaries with AKs and the armoured heavy with a machine gun),
// and the arsenal: the original's 100 real weapons (pistols, magnums, SMGs, rifles, marksman and sniper rifles, shotguns,
// machine guns and launchers with their rockets), with aiming, recoil, reloading, ammo, and explosions that break blocks.
#include <functional>
#include <map>
#include <array>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <imgui.h>

#include "chunks.h"

struct ImDrawList; struct ImVec2;
namespace pge { struct Frame; class Audio; }

namespace blocki {
struct WeaponDef;
struct GrlBox;
class Play;

struct LifeIO {                 // the player, as main.cpp moves it (Life may change vel, pitch and yaw: knockback, recoil)
  glm::dvec3 pos{0}, vel{0};    // feet, metres
  double yaw = 0, pitch = 0;
  bool ground = false, fly = false, inWater = false, headWater = false, sprint = false, moving = false, sneak = false;
  bool locked = false;          // playing (not in a menu, the bag or the map)
  glm::dvec3 eye{0}; glm::vec3 fwd{0, 0, -1};
};

// the 100 trophies + the platinum (the original's TRO): progress in stats that follow the player (not the world), in
// trophies.txt beside the settings. stat() adds, statMax() keeps the biggest.
void trophiesInit(const std::string& file);
void stat(const std::string& k, double add = 1);
void statMax(const std::string& k, double v);
void trophiesSave();
double statValue(const std::string& k);
void drawTrophyList(ImDrawList* dl, const ImVec2& S, float K, float& scroll);   // the trophy screen (in the game: T; the main menu: التروفيات)
// the player's look (شخصيتي): chosen in the main menu, worn in the game (third person: F5), kept in character.txt
struct CharLook { uint32_t skin = 0xc89a72, hair = 0x2b1d14, shirt = 0x2e6fb0, pants = 0x2f3a4a, shoes = 0x1e1e1e, eyes = 0x2a5a8a; int outfit = 0; };   // outfit: the shop's (0 your own clothes)
CharLook& charLook();
// a character built block by block (وضع المطور · «ابنِ شخصيتك»): each block of the studio is a quarter of its size here (5 cm the smallest);
// x, y, z, s in 5 cm cells from the feet (the face looks to -z). part: 0 left leg · 1 right leg · 2 body · 3 left arm · 4 right arm · 5 head
struct CharVox { int part; int x, y, z, s; uint32_t c; };
std::vector<CharVox>& charVox(); bool& charVoxOn(); void charVoxLoad(const std::string& f); void charVoxSave();
// the creatures' own models (the original's «الكائنات» workshop): built in the character studio, one per creature —
// "k<kind>" for the game's own, "i:<name>" for an invented one; each piece keeps its block (to build it again) and its colour
struct MobVox { CharVox v; int m; };
std::map<std::string, std::vector<MobVox>>& mobVoxes(); void mobVoxLoad(const std::string& dir); bool mobVoxSave(const std::string& key); bool mobVoxReset(const std::string& key);
inline int charVoxPart(double x, double y) { if (y < 15) return x < 0 ? 0 : 1; if (y >= 28) return 5; if (x < -6) return 3; if (x > 6) return 4; return 2; }
// the marketplace (ماركت بلايس): cubes, outfits, what you bought (waits for a survival world), the add-ons; kept with the trophies
struct Outfit { int id; const char* n; const char* d; int p; uint32_t c[4]; uint32_t v, h; bool ngv, pilot; };
extern const Outfit OUTFITS[7];
struct ShopItem { int m, p; const char* d; };
extern const ShopItem SHOP_VEH[7], SHOP_PART[7];
extern const int STACKS[6], STACK_P[6];
double shopCubes(); void shopEarn(double n); bool shopPay(int p, std::string& msg);
int outfitWorn(); bool outfitOwned(int id); void outfitSet(int id); void outfitOwn(int id);
void shopStash(int m, int n); std::vector<std::pair<int, int>> shopStashList(); void shopStashClear();
bool shopAddon(const char* id); void shopAddonSet(const char* id); int shopStackLv(); void shopStackSet(int lv);
long long scoreOf();
// the marketplace's mods (the original's MODS): bought once, switched on and off; packs give several for less
struct ModDef { const char* id; const char* cat; const char* n; const char* d; int p; uint32_t c[3]; const char* inc[3]; };
extern const ModDef MODS[9];
bool modOn(const char* id); bool modOwned(const ModDef& m); bool modIsOn(const ModDef& m); void modBuy(const ModDef& m); void modToggle(const ModDef& m);
void drawMenuCar(pge::Frame& f, const glm::dvec3& at, float yaw); void drawMenuFigure(pge::Frame& f, const glm::dvec3& at, float yaw, float t);   // the main menu's pickup
extern bool g_ashOn;
extern int g_diff;   // settings: 0 easy · 1 normal · 2 hard
float diffHurt(); float diffHp(); float diffSpawn();   // settings: ash drifting in the air   // أفضل اللاعبين: minutes ×2 + broken + placed + trees ×10 + sheep ×5 (the original's scoreOf)
void charLoad(const std::string& file);
void charSave();
void drawCharPreview(ImDrawList* dl, float cx, float top, float h, int outfit = -1);   // the figure, from the front (the menu)

// an engine's mods (the original's md): turbos on each cylinder (up to 2 stacked, on a manifold's side), 2 superchargers, the manifolds (a side each),
// a radiator, an exhaust, the gearbox (1 manual, 2 automatic, 3 a boat drive), the boat propeller on that drive (701..703) and a battery
struct EngMd { uint8_t t[20] = {}, s[2] = {}, h[2] = {}; uint8_t r = 0, x = 0, g = 0, b = 0; int p = 0;
  bool any() const { for (int i = 0; i < 20; i++) if (t[i]) return true; return s[0] || s[1] || h[0] || h[1] || r || x || g || b || p; } };
int engCyl(int m); bool engElec(int m); std::string engMdCode(const EngMd& d); EngMd engMdParse(const std::string& s);
struct CarPart { glm::vec3 lo; float s, sy; int m; int r = 0; int sh = 0; EngMd md; float W() const { return m == 47 && (r & 1) ? 3 * s : s; } float D() const { return m == 47 && !(r & 1) ? 3 * s : s; } };   // W, D: its size across x and z (a long part: the suspension spring, 3 cells along its facing)   // r: which way it faces in the vehicle (quarter turns), for the parts that have a direction (suspensions, the steering hinge)   // a block of a built vehicle, in the vehicle's own frame (metres)
struct AudioVol { float master = 1, sfx = 1, music = .7f; }; extern AudioVol g_audioVol;   // settings → sound
struct MusicState;
struct Car {                    // a ready-made vehicle (the roadster «سهم», RAPTOR) or one you built on the lift (m = 0: its parts)
  int m = 39; glm::dvec3 p{0}; double yaw = 0, sp = 0, vy = 0, steer = 0, wheel = 0; bool ground = false; float hp = 40, hurtT = 0;
  std::vector<CarPart> parts;   // built: its blocks; the numbers below come from them (size, seat, engines' power)
  float hw = .9f, hl = 2.1f, h = 1.3f, eyeH = 1.12f, sx = -.42f, sz = 0, V = 44, A = 11, wr = .35f;
  int bEngs = 0, bNoGear = 0, bNoProp = 0, bNoBat = 0; float bHp = 0, bTot = 0; bool sinks = false, sinkTold = false, partTold = false;   // a boat's drive chain (see carDims)
  bool boat = false; float jetN = 0, mass = 1000, draft = .3f, hpMax = 40, spool = 0; int props = 0, jets = 0, jetsDead = 0; double bob = 0;
  double pit = 0, rol = 0, pitV = 0, rolV = 0, so = 0, sv = 0, lastSp = 0, lastYaw = 0, lastY = 0; float sk = 180, sd = 16; int susp = 0;   // the suspension: the body's pitch / roll / bounce on its springs (stiffness, damping), its kind
  // a boat (built round a helm), jet engines (with a battery), its weight
  // driving (drive.inc, the original's toggleEngine / gearArrow / driveMode / brakePress / hornOn / the dashboard): the engine (E: it cranks
  // and starts), the gearbox (automatic P R N D with ↑ ↓, or manual R N 1..6 with R / Q), the drive mode (← →: eco, normal, sport), the hand
  // brake (a tap on Space), the horn (H), the revs, the engine's temperature, its health (crashes hurt it, an iron ingot mends it), flying on propellers
  bool on = false; float starting = 0, rpm = 0, temp = 20, eh = 100; int ag = 0, mg = 1, gbt = 0, dm = 1, gear = 1; bool pb = false, hotWarn = false, gTip = false, offTip = false;
  float thrust = 0; int pr = 0;
  int turbo = 0, sc = 0; float tMul = 0, sMul = 0, boost = 0, cool = 1; bool noGb = false, gbWarn = false, elec = false;
  bool rail = false; int rsTr = -1, rsDir = 1; double rsS = 0; float flipT = 0;   // built with train wheels on a lift over the rails: it runs on the track (where along it, which way it faces)   // its engines' mods (carDims)
};
void carDims(Car& c);
inline std::string shapeName(float w, float mu) { return w > .55f ? "سمين" : w > .2f ? "ممتلئ" : w < -.55f ? "نحيف جدًا" : w < -.2f ? "نحيف" : mu > .5f ? "رياضي" : "طبيعي"; }
Car designCar(bool roadster, double yaw);   // the roadster «سهم» or the RAPTOR, block by block as the original builds them
// rails: a piece of track is a smooth curve from a to b (ta / tb: its direction at each end, flat); an end may sit on
// another piece (att: that piece and where along it), which makes the joins, the forks and the merges
struct Track { int m = 89; glm::dvec3 a{0}, b{0}; glm::dvec2 ta{0, 1}, tb{0, 1}; int attJ[2] = {-1, -1}; double attS[2] = {0, 0};
  std::vector<glm::dvec3> pts; std::vector<double> cum; double L = 0; std::shared_ptr<GpuPart> gp; };   // gp: its mesh (built once)
struct TrkS { int tr = -1; double s = 0; int dir = 1; };
struct TCar { int m = 95; float hp = 40, hurtT = 0; bool rev = false; glm::dvec3 p{0}; double yaw = 0, pitch = 0; TrkS st; bool load = false, hb = false; };   // load: a wagon carrying its cargo (heavier) · hb: its hand brake
struct Consist { std::vector<TCar> cars; TrkS head; double sp = 0; std::vector<std::pair<int, int>> hist; float bumpT = 0; };           // the size, seat and power of a car (from its kind, or from its parts)

struct Mob {
  int kind = 0;                 // MobKind
  glm::dvec3 p{0}; double vy = 0, yaw = 0, kx = 0, kz = 0;
  float hp = 1, maxHp = 1, hurtT = 0, t = 0, ph = 0, atk = 0, fireCd = 0, sayT = 0, burst = 0, fuse = 0;
  int st = 0;                   // 0 idle · 1 walk · 2 flee · 3 chase
  double tx = 0, tz = 0;        // where it walks
  bool ground = false, female = false;
  int mag = 0;                  // armed humans: bullets left
  bool boss = false;            // الذيب: the story's warlord
  int zl = 1; float zdm = 1, zsp = 1, zinf = 5;   // a zombie's level (1-5: stronger, faster, its bite infects more) · turned: your old character
  int turned = -1; int litT = 0; bool lit = false;
  int cast = 0;                 // an ally (the story's cast): 0 Nasser · 1 Layla · 2 Fahd · 3 Reem
  float burn = 0, stun = 0;     // on fire (seconds left) · dazed by a flashbang
  float draw = 0;               // the archer: drawing its bow (seconds left)
  int inv = -1; float scale = 1;   // one of the developer's invented creatures (devinv.h): its index, its size
  int stk = 0; float stkWant = 0, stkT = 0, look = 0, blT = -999, smT = 0; bool stkAt = false, stkMove = false;   // the jinn: stalking (1) or hunting (-1), its spot, stared at, its blink
  bool cl = false; float clT = 0; double clX = 0, clZ = 0, clTop = 0, clFx = 0, clFz = 0, clBase = 0, clT0 = 0;   // climbing a wall on the others (the hardest difficulty)
  int prof = -1, num = 0; float fr = 0, giftT = 0, lastHp = 0; bool follow = false;
  float rise = 0, zstuck = 0; double riseY = 0, zpx = 0, zpz = 0; bool zrm = false; int zhow = 0;   // ZOMBIE ROUND: climbing out of the ground (seconds left), stuck, one of the round's, how it was last hit (1 gun · 2 head)
  std::string dg; bool dgBoss = false;   // a dungeon's guard (its site), its boss   // a villager: profession, its number, friendship (0-100), following you
};

class Life {
 public:
  void figureForBag(CpuPart& cp, float yaw, float pitch);   // you, standing at 0 0 0 (the bag's picture of your character, turned to the pointer)

  Life(Chunks& w, Play& p);
  ~Life();
  // ---- time and weather
  double tod = 0.32;            // time of day: 0 midnight · 0.25 sunrise · 0.5 noon · 0.75 sunset (the original starts at 0.32)
  int day = 0;
  int wx = 0;                   // 0 clear · 1 cloudy · 2 rain · 3 storm · 4 fog
  double wxT = 300;             // seconds until the weather may change
  float mixCl = .25f, mixDark = 0, mixRain = 0, mixFog = 1, flash = 0; double boltT = 8;
  bool snowHere = false;
  // ---- survival (0..100, like the original)
  float hp = 100, food = 100, water = 100, air = 10;
  bool dead = false; std::string why; float hurtFlash = 0, deadT = 0;
  // ---- the frame: everything that moves, with the player as main.cpp has him
  void tick(double dt, LifeIO& io, bool survival);
  // the sky, the sun / moon light and the fog for this moment (main.cpp's frame)
  struct Sky { glm::vec3 sunDir, sunCol, sky, fog; float sunI, daylight, stars, clouds, fogMul; };
  Sky sky(bool cloudsOn) const;
  size_t litCount() const { return lit_.size(); }   // the powered lights (tests)
  void draw(pge::Frame& f);                 // the creatures, rockets, the fireballs
  // the screen: rain and snow, the bars, the gun's sight, the scope, hits, the death screen. proj: world point -> screen
  void drawHud(ImDrawList* dl, const ImVec2& size, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj, bool hudOn);
  // input. true = Life used it (main.cpp then doesn't break / place)
  bool leftDown(const LifeIO& io);
  void leftUp();
  bool rightDown(const LifeIO& io, bool aimBlock, double blockDist);   // eat, drink, an egg, aim the gun
  void rightUp();
  bool key(int sdlKey, const LifeIO& io);  // R reload · B fire mode · F eat · V drink (Enter/Space on the death screen)
  float fovMul() const;                     // aiming down the sights / the scope: the view narrows
  bool scoped() const;
  bool respawnAsked = false;                // the death screen's button: main.cpp puts the player back at the start
  void respawned();
  void sleepAsk(const LifeIO& io);          // the bed (right button): skip the night
  // sounds
  void sound(const std::string& name, const glm::dvec3* at = nullptr, float vol = 1, float pitch = 1);
  void step(int m, const glm::dvec3& p);    // a footstep on this block
  void land(float vy); float rollAbs = 1;   // a parkour roll takes the fall (main.cpp sets it on landing)                      // the player hit the ground (fall damage, the thump)
  void hurt(float n, const std::string& why);
  // the archer, the jinn, the climbing piles (creatures.inc)
  struct ZArrow { glm::dvec3 p, v; float t; bool stuck; }; std::vector<ZArrow> zArrows_; double clClock_ = 0;
  bool archerAI(Mob& m, double dt, const LifeIO& io, double dist, double dy, bool& walk, double& spd, double& want); void arrowShoot(Mob& m, const LifeIO& io); void arrowTick(double dt, const LifeIO& io);
  void jinnWhisper(const Mob& m, bool loud); void jinnPuff(const Mob& m); bool jinnAI(Mob& m, double dt, const LifeIO& io, double& want, bool& walk); bool zClimb(Mob& m, double dt, const LifeIO& io);
  // the save (lines "life ...")
  void saveTo(std::string& out) const;
  bool loadLine(const std::string& line);
  // spawning (creative: the eggs; the world: by itself)
  void dgReload(); int dgStudioPlace(const std::string& id, const glm::ivec3& o); int dgStudioSave(const std::string& id, const glm::ivec3& o); bool dgStudioReset(const std::string& id);   // the studio (dungeons.inc)
  int wpnStudioPlace(const std::string& name, const glm::ivec3& o); int wpnStudioSave(const std::string& name, const glm::ivec3& o); bool wpnStudioReset(const std::string& name);   // the weapon studio (held.inc)
  int vehStudioPlace(bool roadster, const glm::ivec3& o); int vehStudioSave(bool roadster, const glm::ivec3& o); bool vehStudioReset(bool roadster);
  bool useEgg(int m, const glm::dvec3& at); bool invSpawn(int i, const glm::dvec3& at); std::string mobName(const Mob& m) const;
  void spawn(int kind, const glm::dvec3& at);
  std::vector<Mob> mobs;
  std::vector<Car> cars;
  int drivingCar = -1;                      // the car the player sits in (-1: walking)
  bool inCar() const { return drivingCar >= 0 && drivingCar < (int)cars.size(); }
  bool inTrain() const { return drivingTrain >= 0 && drivingTrain < (int)trains.size() && drivingTCar >= 0 && drivingTCar < (int)trains[drivingTrain].cars.size(); }
  bool driving() const { return inCar() || inTrain(); }
  // rails and trains (train.inc)
  std::vector<Track> tracks; std::vector<Consist> trains; int drivingTrain = -1, drivingTCar = 0;
  void trkBuild(Track& t) const;
  void trkAt(const Track& t, double s, glm::dvec3& p, glm::dvec3& tan) const;
  bool trkMove(TrkS& st, double d, int steer, std::vector<std::pair<int, int>>* rec, const std::vector<std::pair<int, int>>* pref) const;
  bool consPose(Consist& c) const;
  void trainTick(double dt, LifeIO& io);
  // the ocean event (sea.inc): drifting barrels / crates / planks / leaves with loot, the raft start
  struct SeaItem { int kind; double x, z, ph, yaw; };
  std::vector<SeaItem> seaItems_; double seaT_ = 0, seaClock_ = 0; bool seaStartPend = false;
  double wheelTipT_ = -100, giftT_ = 0; int heldTip_ = -1; std::string boatNeed(const Car& c) const; std::string boatHello(const Car& c) const;
  bool seaOn() const; void seaTick(double dt, const LifeIO& io); void seaTake(int i); bool seaRight(const LifeIO& io, bool aimBlock, double blockDist); void seaStart(const LifeIO& io); void seaDraw(CpuPart& cp);
  bool trainRight(const LifeIO& io, bool aimBlock, double blockDist);
  bool trainLeft(const LifeIO& io);
  void trainDraw(CpuPart& cp, pge::Frame& f);
  void trainHud(ImDrawList* dl, const ImVec2& S, float K);
  void trainExit();
  // the cab's panel (G, the original's coupling from the cab): couple a car that touches (slowly), each car's hand brake, a wagon's cargo, uncouple from here
  bool trainF(const LifeIO& io, double bd);
  bool cplOpen = false; int cplNear(int& endCar) const; bool cplCouple(); void cplPanel(ImDrawList* dl, const ImVec2& S, float K); double cplTold_ = 0;
  int hitTCar(const glm::dvec3& o, const glm::dvec3& d, double maxD, double& t, int* car) const;
  int trkNear(const glm::dvec3& p, double maxD, double& s, double& dist) const;
  bool trkPlace(const glm::dvec3& a, const glm::dvec3& b, int m, bool survival);   // tests and the second tap
  bool trkPend_ = false; glm::dvec3 trkA_{0}; int trkAJ_ = -1; double trkAS_ = 0; glm::dvec2 trkAT_{0}; bool trkAFix_ = false, trkAMid_ = false; int trkM_ = 89;
  glm::dvec3 trkAim_{0}; bool trkAimOk_ = false; std::string trkTip_; bool trkTipOk_ = false; float trainHitT_ = 0; double trkLastD_ = 0;
  float drvThrottle = 0, drvSteer = 0; bool drvBrake = false, drvUp = false, drvDown = false, horn_ = false; uint64_t hornH_ = 0; double spaceT_ = -1;
  void driveKey(int k, bool down); void driveTick(Car& c, double dt); void dashDraw(ImDrawList* dl, const ImVec2& S, float K); bool carRepair(int ci);   // main.cpp: W/S, A/D, Space while driving
  glm::ivec3 aimCell{0}; bool aimOk = false; int aimNy = 0; glm::ivec3 aimN{0};   // main.cpp: the block the cross points at (doors, switches, wires)
  // the hydraulic lift (lift.inc, the original's lift / remote): putting one down gives you its remote in that hand square. Holding the
  // remote: the right button or ↑ raises it, the left button or ↓ lowers it (20 cm steps, 1 m .. 10 m), whatever you built on it goes
  // with it, smoothly; G detaches what you built into a vehicle. Breaking the lift turns its remote back into a lift.
  std::map<int, glm::ivec3> remLink;        // hand square → the lift it works (its corner cell)
  int liftDir = 0;                          // main.cpp: the remote's buttons / arrows held: +1 up, -1 down
  struct LiftMove { bool on = false; Block L{}; std::vector<Block> list; double off = 0, v = 0, settle = 0, stepAcc = 0; int dir = 0, lo = 0, hi = 0; bool holding = false, warned = false; glm::dvec3 box0{0}, box1{0}; };
  LiftMove lm_;
  struct LiftAsm { glm::ivec3 k; float t = 0; int ev = 0; }; std::vector<LiftAsm> lasm_;
  // engines' mods in the world (emods.inc): by the engine block's cell; they go into the vehicle made on the lift
  std::map<std::array<int, 3>, EngMd> emd_; float emdSweepT_ = 0; double allyWarnT_ = -9;
  // the small pieces (micro.inc): a 20 cm cell's 1 cm pieces; their boxes (made again when the cell changes)
  std::map<std::array<int, 3>, std::map<int, int>> micro_; std::map<std::array<int, 3>, std::vector<std::array<int, 5>>> microMesh_; float microT_ = 0;
  bool tiltPlace(const LifeIO& io);   // a cube on a ramp's slope (micro.inc)
  int microG() const; bool microRay(const glm::dvec3& o, const glm::dvec3& d, double maxD, glm::ivec3& hit, glm::ivec3& prev, bool& inMicro) const; bool microPlace(const LifeIO& io); bool microBreak(const LifeIO& io);
  void microTick(double dt); void microDraw(CpuPart& cp);
  bool engModUse(const LifeIO& io, bool remove); void engModTick(double dt); void engModDraw(CpuPart& cp); void engModHud(ImDrawList* dl, const ImVec2& S); std::string engInfo(int m, const EngMd& md) const;
  void engModOnCar(const Car& c, CpuPart& cp, const glm::mat4& Mb); void railCarTick(Car& c, double dt, bool mine);
  void liftPlaced(int x, int y, int z);     // main.cpp: a lift was put down (the remote replaces it in the hand)
  bool remoteHeld() const;                  // the selected square holds a remote linked to a lift that is there
  bool liftOf(glm::ivec3 k, Block& out) const;
  std::vector<Block> liftLoad(const Block& L) const;   // what was built on it (placed by hand, touching, going up from its deck)
  void liftTick(double dt, LifeIO& io);
  void liftDraw(CpuPart& cp);
  void liftHud(ImDrawList* dl, const ImVec2& S, float K);
  bool liftDetach(const LifeIO& io);        // G (or the right button on the lift): what is on it becomes a vehicle
  bool liftToVehicle(const Block& lift, const LifeIO& io);
  bool liftFloor(double x, double z, double y, double& top) const;   // main.cpp: standing on the moving lift or its load
  // doors (open = the block steps aside, drawn swung open) and electricity: generators / batteries feed lamps through
  // wires (the wire item links two devices) and through devices that touch; switches cut it; wireless senders feed receivers
  struct Door { Block b; };
  std::vector<Door> doors;
  struct Link { glm::ivec3 a, b; int ap = -1, bp = -1; bool big = false; };   // a cable: from device a's output port ap to device b's input port bp
  struct IvLess { bool operator()(const glm::ivec3& p, const glm::ivec3& q) const { return p.x != q.x ? p.x < q.x : p.y != q.y ? p.y < q.y : p.z < q.z; } };
  struct ElSt { int m = 0; double amt = 10, sec = 5, r = 5, e = 0, burn = 0, cook = 0; int tgt = 3, f = 1, fuel = 0, n = 0; bool on = true, v = false, pt = false; uint32_t c = 0xffffff; std::string txt = "OPEN"; std::vector<std::pair<int, int>> q; };
  struct ElDev { Block b; glm::ivec3 k{0}; double inW[4] = {0, 0, 0, 0}, outW[4] = {0, 0, 0, 0}; bool act = false, wasOn = false; double until = 0, zT = 0, fT = 0, sT = 0, aim = 0; };
  struct ElArc { glm::dvec3 a, b; float t; };
  std::map<glm::ivec3, ElSt, IvLess> elSt_; std::vector<ElDev> elDevs_; std::vector<ElArc> elArcs_; std::map<int, double> rfAir_; std::vector<glm::ivec3> elDoorsOpen_;
  bool elCfgOpen = false; glm::ivec3 elCfgK_{0}; int elCfgM_ = 0, elCfgF_ = 1, wireAP_ = 0, wireItem_ = 635; bool wireAOut_ = true;
  ElSt& elState(const glm::ivec3& k, int m); const ElSt& elState(const glm::ivec3& k, int m) const { return const_cast<Life*>(this)->elState(k, m); }
  glm::dvec3 elPortWorld(const Block& b, int port, glm::ivec3* nrm = nullptr) const; bool elPortUsed(const glm::ivec3& k, int port) const;
  std::vector<glm::dvec3> elRoute(const glm::dvec3& A, const glm::ivec3& na, const glm::dvec3& B, const glm::ivec3& nb) const; bool elLinkPts(const Link& l, std::vector<glm::dvec3>& pts) const;
  void elDoors(ElDev& D, bool open); void elExplosion(const glm::dvec3& p); void elShot(const glm::dvec3& o, const glm::dvec3& dir);
  int elAimPort(const LifeIO& io, double blockDist, glm::ivec3& k) const; bool elWireRight(const LifeIO& io, bool aimBlock, double blockDist); bool elLeft(const LifeIO& io, double blockDist);
  bool elUse(const LifeIO& io, bool aimBlock); void elText(const char* s); void elKey(int sym); bool elTyping() const { return elCfgOpen; }
  void elPanel(ImDrawList* dl, const ImVec2& S, float K); void elAimHud(ImDrawList* dl, const ImVec2& S, float K); void elDraw(CpuPart& cp); void elTick(double dt);
  void elNeonHud(ImDrawList* dl, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj, float K);
  std::vector<Link> links;
  std::vector<glm::ivec3> switchesOff;
  int camView = 0;                          // 0 first person · 1 behind · 2 in front (F5); the body is drawn in 1 and 2
  // ZOMBIE ROUND (an island, like Black Ops' zombies): rounds that grow, points for each zombie, a new weapon every few rounds
  bool zr = false; int zrRound = 0, zrLeft = 0, zrScore = 0, zrKills = 0; float zrBreak = 0;
  void zrStart(); bool zrPending = false;   // main.cpp: start it once the world is there
  bool leaveAsk = false;                    // main.cpp: back to the menu (ZOMBIE ROUND's game over)
  struct ZrStation { int kind = 0, gun = 0, perk = 0, cost = 0, pick = 0; glm::dvec3 p{0}; double yaw = 0; float spin = 0; glm::ivec3 cell{0}; };   // 0 a wall weapon · 1 a kola fridge · 2 the weapons box
  struct ZrSpawn { glm::dvec3 p; double yaw; bool ground; }; struct ZrPup { int k; glm::dvec3 p; float t; };
  bool zrOver = false, zrCustom = false, zrPerk[4] = {false, false, false, false}, zrNuke_ = false; int zrHeads = 0, zrRevives = 0, zrPwRound = 0, zrBanNum_ = 0;
  double zrInsta = 0, zrDbl = 0, zrClock_ = 0, zrLastHurt = -99, zrEdgeT_ = -99; float zrInv = 0, zrBanT_ = 0; std::string zrBan_; glm::dvec3 zrC{0};
  std::vector<ZrStation> zrSt_; std::vector<ZrSpawn> zrSpawns_; std::vector<ZrPup> zrPups_; std::vector<glm::dvec3> zrLamps_; std::vector<glm::ivec3> zrHide_;
  void zrGive(int m, bool first); void zrBuild(); void zrEnd(); void zrBannerSay(const std::string& t, int num, float sec); void zrSting(int kind); void zrAdd(int n); void zrSpawnOne(const LifeIO& io);
  void zrPupDrop(const glm::dvec3& p); void zrPupTake(int k); int zrNear() const; std::string zrPrompt(const ZrStation& s) const; void zrBuy(); bool zrHit(Mob& m); void zrKilled(Mob& m); bool zrDie();
  void killMob(Mob& m) { kill(m); }
  void zrDraw(pge::Frame& f, CpuPart& cp); void zrHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj);
  // BLOCK STORY MODE (story.inc): the original's chapters, their places, steps, scenes and cast
  int stPending = -1;                       // main.cpp: start this chapter (0..9) once the world is there
  bool stOn = false, stEnd = false; int stCh = 0, stStep = 0, stCnt = 0; double stAcc = 0, stP0 = 0, stWv = 0, stSk = 0; glm::dvec3 stOrg{0}, stGoal{0}; bool stHasGoal = false;
  std::vector<glm::dvec3> stSites; std::vector<char> stBuilt; int stAllies = 0;   // bit per cast member who walks with you
  bool stCine = false; int stShot = 0; float stShotT = 0, stHold = 0; glm::dvec3 stCamO{0}; double stCamYaw = 0, stSaveYaw = 0, stSavePitch = 0; std::vector<char> stFxDone; bool stNightSeen = false;
  bool stSirenOn = false; double stSirenT = 0; bool stHasLast = false; glm::dvec3 stLast{0};
  bool stCardOn = false; std::string stCardK, stCardTitle; std::vector<std::string> stCardLines; int stCardNext = -1; float stCardT = 0;
  struct Heli { bool on = false; std::vector<glm::dvec3> path; float t = 0, dur = 1, rot = 0, snd = 0; glm::dvec3 p{0}; double yaw = 0, tilt = 0; bool leave = false; } heli_;
  struct StMis { glm::dvec3 a, b; float t, d; bool boom; }; std::vector<StMis> stMis_; float nukeT_ = 0, nukeWave_ = -1;
  bool stResume_ = false, stRestoreLook_ = false; int stLine_ = -1;
  bool stFrozen() const { return stCine || stCardOn; }      // main.cpp: no walking in a scene or on a card
  bool cineCam(glm::dvec3& eye, glm::vec3& fwd) const;      // main.cpp: the scene's camera
  void storyStart(int ch); void storyTick(double dt, LifeIO& io); void stBegin();
  void storyHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj);
  // playing together (main.cpp runs the network): the other players as main.cpp hears of them, and the chat
  struct Remote { int id = 0; std::string name; CharLook look; glm::dvec3 p{0}, tp{0}; double yaw = 0, tyaw = 0, pitch = 0; float ph = 0; bool armed = false, sneak = false, has = false; };
  std::vector<Remote> remotes;
  Remote* remote(int id) { for (auto& r : remotes) if (r.id == id) return &r; return nullptr; }
  struct ChatLine { std::string who, text; float t; }; std::vector<ChatLine> chat; bool chatOpen = false; std::string chatInput;
  void chatAdd(const std::string& who, const std::string& text) { chat.push_back({who, text, 10}); if (chat.size() > 8) chat.erase(chat.begin()); }
  bool armed() const { return weapon() != nullptr; }
  // مدينتي (city.inc): the island where you build a city like Cities: Skylines, seen from above
  struct CityTile { uint8_t t = 0, z = 0, lv = 0, var = 0; uint16_t age = 0; bool pw = false, wt = false; };   // t: 0 empty · 1 road · 2 building · 3 power · 4 water · 5 park · 6 power (its other tiles) ; z: zone 0 none · 1 R · 2 C · 3 I
  struct CityCar { int a = 0, b = 0; float t = 0; uint32_t col = 0; };
  struct CityBtn { ImVec2 a, b; int act; };
  bool cityOn = false; int cityN = 96; double cityOX = 0, cityOZ = 0; int cityGC = 0; std::vector<CityTile> cityT; double cityMoney = 30000, cityDay = 0, citySimT = 0, cityMonthIn = 0, cityMonthOut = 0;
  int cityTool = 0, citySpeed = 1, cityPop = 0, cityJobsC = 0, cityJobsI = 0, cityHoverX = -1, cityHoverZ = -1, cityDragX = -1, cityDragZ = -1; float cityDR = 0, cityDC = 0, cityDI = 0; bool cityDrag = false;
  double camTX = 0, camTZ = 0, camYaw = .6, camDist = 90, camYawW = .6, camDistW = 90, camTXW = 0, camTZW = 0; float cityFov = 80; ImVec2 cityScreen{1, 1};
  std::vector<CityCar> cityCars; std::vector<CityBtn> cityBtns; std::string cityMsg; float cityMsgT = 0; bool cityRot = false; float cityRotX = 0;
  void cityStart(const glm::dvec3& at); void cityTick(double dt); bool cityCam(glm::dvec3& eye, glm::vec3& fwd) const; void cityHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj);
  void cityApply(int x0, int z0, int x1, int z1); void citySim();
  void cityMouse(int button, bool down); void cityMotion(float dx); void cityWheel(float dy); bool cityKey(int sym);
  // survival additions (the original's 00.00.89 / levels): bleeding, the bandage and the blood syringe, the character's level
  bool bleed = false; float bleedT = 0, oh = 0;               // oh: health above 100 (the syringe, up to 30)
  int lvl = 1, lvPts = 0; float lvXpNow = 0; int lvUpg[7] = {0, 0, 0, 0, 0, 0, 0};   // dmg · food · spd · hp · sta · mine · end (the turn comes later)
  // the infection (the original's 00.01.11): a bite infects, it climbs 1% a minute through five stages to the turn; the injector cures it
  float inf = 0, infE = 0, infFlash = 0, hpBoostT = 0, hpBoostM = 100, turnT = 0; bool hasAlt = false; CharLook alt; struct Turned { glm::dvec3 p; CharLook look; int lv; }; std::vector<Turned> turned_;
  // zombie nests (the original's): a heart (قلب عش الزومبي) grows a ring of flesh round it, gains a level each in-game day (to 5),
  // and while you're near zombies come up out of it (6 at most); breaking the heart brings the nest down. Survival worlds
  // grow one now and then, far from you. Zombies keep out of bright light (torches, lamps, glowstone).
  struct Nest { glm::ivec3 h; int born = 0; std::vector<glm::ivec3> q; bool grown = false, dead = false; float t = 4, beat = 0; std::vector<int> alive; };
  std::vector<Nest> nests_; double nestScanT_ = 0, nestNewT_ = 0; std::string nestSaid_;
  void nestTick(double dt, const LifeIO& io); int nestLv(const Nest& n) const; bool nearLight(const glm::dvec3& p, double r);
  float hpMax() const { return hpBoostT > 0 ? hpBoostM : 100.f; } void infBite(float add); bool useInjector(); void infTurn();
  int injS[3] = {0, 0, 0}, injH = 0; double injT = 0; bool injOpen = false; bool injHave() const; std::vector<std::string> injPlan(int& cure) const; void injLoad(int i, int k); void injHead(); void injTick(double dt); void injPanel(ImDrawList* dl, const ImVec2& S, float K);   // the injector: 3 vials (0 empty · 1 red · 2 yellow · 3 green), its needle head (0 none · 1 new · 2 broken)
  bool vmOn = false; glm::dvec3 vmEye{0}; glm::vec3 vmFwd{0, 0, -1};   // main.cpp: the first-person camera (the held weapon follows it)
  struct HeldMesh { GpuPart gp, gp2; bool built = false, ok = false, spin = false; float a[16] = {0}, axisY = 0; };   // gp2: the minigun's barrels (they turn)
  float barrelA_ = 0; bool figGunReal_ = false;   // third person: the real weapon model is drawn (not the figure's box gun)
  std::map<std::string, HeldMesh> held_;
  void heldDraw(pge::Frame& f, CpuPart& cp);
  // villagers (villagers.inc)
  struct VLine { bool me; std::string text; }; struct VSub { std::string who, text; float t; };
  int vNum_ = 0, vOpenNum_ = -1; std::vector<VLine> vLog_; std::vector<VSub> vSubs_; bool vShowTr_ = false; std::string vInput_, vPend_; float vChatT_ = 0, vPendT_ = 0, vCloseT_ = 0, vSpawnT_ = 5; double cubeT_ = 0;
  std::string vName(const Mob& v) const; Mob* vFind(int num); void vSpawn(const glm::dvec3& at, int prof); void vSay(Mob& v, const std::string& t, int kind = 0); void vFriend(Mob& v, float n);
  void vOpen(Mob& v); void vClose(); void vGift(Mob& v); void vTrade(Mob& v, int ti); std::string vReply(Mob& v, const std::string& raw); void vPlayer(const std::string& t);
  void vText(const char* utf8); void vKey(int k); bool villAI(Mob& v, double dt, const LifeIO& io, double& want, bool& walk, double& spd); void vHurt(Mob& v); void villTick(double dt, const LifeIO& io);
  void villDraw(CpuPart& cp, const Mob& m, const glm::mat4& M, float hurtK, float sw); void villHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj);
  // dungeons and the Stargate (dungeons.inc)
  struct DgSite { int t = 0; std::string key; double x = 0, z = 0; int y = 0; double rad = 0; bool sg = false, ret = false; int ox = 0, oz = 0; };
  struct DgCacheE { bool ok = false; DgSite s; };
  std::vector<glm::ivec3> sgBuilt_; void onPlaced(int m); bool sgDetect(const Block& sock, glm::ivec3& org, int& miss); bool sgScanNear(glm::ivec3& org, int& miss); bool sgRegister(const glm::ivec3& org); int sgBuildTest(int skip);   // Stargates the player built (ox, y, oz)
  struct DgJob { bool on = false; DgSite s; int phase = 0, i = 0; std::vector<glm::ivec4> order; std::vector<glm::ivec3> foot; };
  std::unordered_map<int64_t, DgCacheE> dgCache_; DgJob dgJob_; std::set<std::string> dgBuilt_, dgDone_, dgSeen_, dgFull_, dgLit_; double dgT_ = 0;
  bool dgWorldOk() const; bool sgSite(DgSite& s); bool dgSiteAt(int t, int rx, int rz, DgSite& s); std::vector<DgSite> dgSitesNear(double px, double pz, double R);
  void dgBuildStep(double budgetMs); void dgTick(double dt, const LifeIO& io); void dgKilled(Mob& m); bool sgUse(int x, int y, int z); bool sgProtected(int x, int z); void sgDraw(CpuPart& cp, double t);
  // the dragon (dragon.inc) and the way through the Stargate
  struct DrgState { int st = 0; float stT = 0, atkCd = 2.5f, flyCd = 20, ph = 0, walk = 0, rear = 0, wing = 0, flap = 0, alt = 0, tailSw = 0, fireT = 0, fbT = 1.5f, lastHp = 900; double circ = 0; int bh = 0, fh = 0; bool done = false, egg = false;
    float jaw[3] = {0, 0, 0}, lunge[3] = {0, 0, 0}, pitch[3] = {1, 1, 1}; struct Fb { glm::dvec3 p, v; float t; }; std::vector<Fb> fb; };
  struct Egg { glm::dvec3 p{0}; float t = 0; int v = 0; };
  DrgState drg_; bool drgDead_ = false; std::vector<Egg> eggs_; bool travelAsk_ = false, arriveAsk_ = false; float travelCd_ = 3;
  Mob* drgMob(); void drgSpawn(const glm::dvec3& at, bool awake, bool egg); void drgRoar(const glm::dvec3& p, bool soft); glm::dvec3 drgMouth(const Mob& m, int k, glm::dvec3* dir = nullptr) const;
  void drgTick(Mob& m, double dt, LifeIO& io); void eggTick(double dt); bool eggUse(const LifeIO& io); void drgKilled(Mob& m); void drgDraw(CpuPart& cp, const Mob& m); void drgHud(ImDrawList* dl, const ImVec2& S, float K); void drgDrawEggs(CpuPart& cp);
  void sgTravelTick(const LifeIO& io); int sgCells(const DgSite& s, bool fill, double& px, double& py, double& pz);
  // Grand Real Life: Riyadh's buildings and landmarks (riyadh.inc)
  struct GrlPart { std::shared_ptr<GpuPart> gp; std::vector<std::pair<glm::dvec3, glm::dvec3>> cols; glm::dvec3 org{0}; int i = 0, j = 0; };
  std::unordered_map<int64_t, GrlPart> grlP_; GrlPart grlLm_; bool grlLmBuilt_ = false;
  bool grlOn() const; void grlTick(const LifeIO& io); void grlMake(GrlPart& gp, const std::vector<GrlBox>& boxes); void grlDraw(pge::Frame& f); bool grlHit(double x0, double y0, double z0, double x1, double y1, double z1) const;
  bool smOpen = false;                                         // the gunsmith (K): fit and take off the weapon's parts
  std::function<void(ImDrawList*, int, ImVec2, ImVec2)> iconFn;  // main.cpp: an item's picture
  bool gunWheel(int dy);                                       // the scope's magnification (mouse wheel while aiming)
  void drawSmith(ImDrawList* dl, const ImVec2& S, float K);
  bool smithFits(int cls, int slot) const;
  bool lvOpen = false;                                         // the level and first-aid screen (L)
  void lvXp(float n); float lvMul(int k) const;
  // the body (body.inc, the original's survivalTick / shapeTick / relieve / useBed / graveOnDeath / farming): stamina (sprinting tires you,
  // tired = slower and no sprint), the bladder and the bowels (U: the toilet), weight and muscle (eating, sprinting), the bed (lie down,
  // sleep through the night, your way back), the grave (dying leaves what you carry there), crops that grow
  float sta = 100, pee = 0, poo = 0, wgt = 0, mus = 0, needT = 0; bool tired = false; std::string shapeN;
  bool hasBed = false; glm::ivec3 bed{0};
  struct Lie { bool on = false; glm::dvec3 p{0}; double yaw = 0; float t = 0; bool slept = false; glm::ivec3 b{0}; float fx = 0; } lie_;
  float relieveT_ = 0; bool relieveNear_ = false; double cropT_ = 0; float sleepFx_ = 0;
  void bodyTick(double dt, const LifeIO& io);
  void relieve();
  bool useBed(const Block& b);
  void bedStand();
  void graveOnDeath();
  bool plantSeed(const Block& b, int ny);
  void cropTick(double dt, const LifeIO& io);
  bool wearArmor(int m);
  void eatAuto();   // T: what is in your hand, else the best food you carry
  bool canJump() const; float jumpMul() const; void onJump(); float speedMul() const; float mineMul() const { return 1 + .08f * lvMul(5); }
  bool useMed(int m);
  // trees fall when their trunk is cut (the original's falling trees)
  struct FallBlk { glm::vec3 o; float s; uint32_t col; }; struct Fall { glm::dvec3 pivot; std::vector<FallBlk> b; float t = 0; glm::vec3 axis{1, 0, 0}; };
  public: std::vector<Fall> falls_; void treeCut(int m, const glm::dvec3& at, const LifeIO& io);
  bool troOpen = false; float troScroll = 0;   // the trophy screen (T)
  std::string held;                         // the weapon in hand (its name), for the hud

 private:
  Chunks& W; Play& P;
  std::mt19937 rng_{20260101};
  std::unique_ptr<pge::Audio> au_;
  LifeIO io_;
  double spawnT_ = 2, stepD_ = 0, rainSnd_ = 0; int rainH_ = 0, windH_ = 0; bool wasWater_ = false;
  // the gun
 public:
  struct GunState { int mag = -1; int loaded = 0; int att[5] = {-1, -1, -1, -1, -1}; int zoom = 0, rc = 0, zero = 0; bool dev = true, init = false; float du = 100; int mal = 0; bool malKnown = false, malSaid = false; float fixT = 0, fixTot = 0; };
  double gunZero(const WeaponDef* wd, const GunState& g) const;   // a gun's zeroing (PageUp / PageDown)
  // the weapon's handling (gunplus.inc, the original's 00.01.08: like Escape from Tarkov): it wears with each shot; worn and hot it jams —
  // a misfire, a stuck case, a feed failure or a hard jam; R clears it (quicker once you've looked with I); R also opens the ammo choice
  float gunHeat_ = 0, inspT_ = 0; struct AmmoMenu { bool open = false; std::vector<int> list; int hi = 0; } am_;
  bool gunPreFire(const WeaponDef* wd, GunState& g); void gunPostFire(const WeaponDef* wd, GunState& g); bool gunR(); void gunInspect(); void gunPlusTick(double dt); void ammoPick(int i); void ammoHud(ImDrawList* dl, const ImVec2& S, float K); bool ammoKey(int k);   // att: the part in each slot (sight, muzzle, under, side, magazine)
  struct GStat { float rec = 1, hip = 1, adsSpd = 1, rel = 1, snd = 1, flash = 1, zoom = 1; bool magn = false; };
  GunState& gunOf(const WeaponDef* wd);
  GStat gstat(const WeaponDef* wd, const GunState& g) const;
  int gunCap(const WeaponDef* wd, const GunState& g) const;
  float reloadT0_ = 1;
  void heldBuild(HeldMesh& hm, const WeaponDef* wd, const GunState* g);
  const struct WeaponDef* weapon() const;
 private:
  std::map<int, GunState> guns_;
  int gunM_ = 0; float cd_ = 0, reload_ = 0, ads_ = 0, bloom_ = 0, kick_ = 0, flashT_ = 0, hitT_ = 0; int burst_ = 0; bool trig_ = false, adsHeld_ = false; int fireMode_ = -1;
  struct Tracer { glm::dvec3 a, b; float t; };
  std::vector<Tracer> tracers_;
  struct Impact { glm::dvec3 p; float t; bool blood; };
  std::vector<Impact> impacts_;
  struct Rocket { glm::dvec3 p, v; int ex; float t; bool enemy; float grav; int tgt = -1; };
  // the arsenal (arsenal.inc): things in flight, fire on the ground, bee swarms, sparks and flames, paint and snow stains
  struct Proj { char kind = 'a'; const WeaponDef* wd = nullptr; glm::dvec3 p{0}, v{0}, dir{0, 0, -1}; int ammo = 0; float pow = 1, v0 = 1, t = 0, stuck = 0, fuse = 0; int ex = -1; bool rest = false, reIgn = false; uint32_t col = 0; };
  struct FireZ { glm::dvec3 p; float r, t, life; bool small = false; };
  struct Bees { glm::dvec3 p; float t, life; };
  struct Part { glm::dvec3 p, v; float t, life; uint32_t col; float size, grow, drag; bool glow; float g = 0; };
  struct Stain { glm::dvec3 p; float t, life; uint32_t col; float size; };
 public:
  std::vector<Proj> projs_; std::vector<FireZ> fires_; std::vector<Bees> bees_; std::vector<Part> parts_; std::vector<Stain> stains_;

 private:
  float swingT_ = 0, swing0_ = 1, throwT_ = 0, draw_ = 0, spin_ = 0, lockT_ = 0, flashW_ = 0, flameSnd_ = 0; bool swingHit_ = false, throwSoft_ = false; const WeaponDef* throwW_ = nullptr; int lockOn_ = -1;
  void fireZone(const glm::dvec3& p, float r, float life);
  void launch(char kind, const WeaponDef* wd, const glm::dvec3& o, const glm::dvec3& v, int ammo, float pow);
  void detonate(Proj& q, const glm::dvec3& p);
  void meleeLand(const WeaponDef* wd);
  bool fireSpecial(const LifeIO& io, const WeaponDef* wd, GunState& g);
  void arsenalTick(double dt, LifeIO& io);
  void arsenalDraw(CpuPart& cp);
  void arsenalHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj);
  std::vector<Rocket> rockets_;
  struct Boom { glm::dvec3 p; float t, life, scale; };
  std::vector<Boom> booms_;
  float shake_ = 0;
  GpuPart gpu_;
  // the weather's cover: 1 m columns around the player, the height of the first roof (rain stops there)
  std::vector<int> roof_; int roofX_ = 1 << 30, roofZ_ = 1 << 30; double roofT_ = 0;
  struct Drop2 { glm::dvec3 p; float v; };
  std::vector<Drop2> rain_;
  // helpers
  void fire(const LifeIO& io);
  void startReload();
  void explode(const glm::dvec3& p, int ex, bool byPlayer);
  void mobTick(Mob& m, double dt, const LifeIO& io, bool survival);
  void kill(Mob& m);
  int hitMob(const glm::dvec3& o, const glm::dvec3& d, double maxD, double& t) const;
  double rayBlock(const glm::dvec3& o, const glm::dvec3& d, double maxD, glm::ivec3* cell = nullptr) const;
  bool mobHits(double x, double y, double z, double hw, double h) const;
  double groundAt(double x, double z) const;
  void makeSounds();
  void weatherTick(double dt, const LifeIO& io);
  void carTick(Car& c, double dt, bool mine);
  void boatTick(Car& c, double dt, bool mine); void suspTick(Car& c, double dt, double vyBefore, bool wasGround);
 public:
  void modsTick(double dt); void modsDraw(pge::Frame& f, CpuPart& cp); std::vector<glm::dvec3> ash_; double leafT_ = 0;
  void shopTick(double dt, bool survival); double shopA_ = -1, shopT_ = 3;
  void musicTick(double dt, const LifeIO& io); void musicPlace(); void musicNow(); std::string musicInfo() const; int musicCtx(const LifeIO& io); void musicHud(ImDrawList* dl, const ImVec2& S, float K); void zVoice(const Mob& m, int kind);
  std::shared_ptr<MusicState> mus_; double musClock_ = 0; bool boatAssemble(const glm::ivec3& cell); void carBreak(int ci);
 private:
  void powerTick();
  void stNext(); void stFinish(); void stBuildSite(int i); void stFx(const struct StFx& e, bool skip); void stSpawnRing(const std::string& types, int n, const glm::dvec3& c);
  void stAllySpawn(int cast, const glm::dvec3& at); void stAllyRemove(int cast); void stShotStart(); void stCineEnd(); void stKilled(const Mob& m); void storyDraw(CpuPart& cp); glm::dvec3 stLand(double x, double z) const; int stItem(const std::string& name) const;
  void drawPlayer(CpuPart& cp);
  void cityDraw(CpuPart& cp); bool cityPick(glm::ivec2& t) const; void cityBuild(int x, int z); void cityClear(int x, int z, bool keepZone); void citySlab(int x, int z, int m);
  CityTile* ct(int x, int z) { return x >= 0 && z >= 0 && x < cityN && z < cityN ? &cityT[(size_t)z * cityN + x] : nullptr; }
  const CityTile* ct(int x, int z) const { return x >= 0 && z >= 0 && x < cityN && z < cityN ? &cityT[(size_t)z * cityN + x] : nullptr; }
  bool cityRoad(int x, int z) const { const CityTile* q = ct(x, z); return q && q->t == 1; }
  glm::dvec3 cityPos(double x, double z) const { return {cityOX + x * 4, cityGC * C, cityOZ + z * 4}; }
  void drawVoxFigure(CpuPart& cp, const glm::dvec3& pos, double yaw, double pitch, float ph, bool sneak, bool armed, float hurtK);
  void drawVoxModel(CpuPart& cp, const std::vector<MobVox>& vox, const glm::dvec3& pos, double yaw, float ph, bool armsOut, float hurtK, float scale);
  void drawFigure(CpuPart& cp, const glm::dvec3& pos, double yaw, double pitch, const CharLook& L, float ph, bool sneak, bool armed, float hurtK);
  void netHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj);
  void zrTick(double dt, LifeIO& io);
  float walkPh_ = 0;
  struct Lamp { glm::dvec3 p; int m; uint32_t c = 0xffffff; };
  std::vector<std::pair<glm::ivec3, double>> buttons_; double sirenT_ = 0; bool sensorOn(const Block& b) const;   // push buttons pressed (how long they stay on)
  std::vector<Lamp> lit_; double powerT_ = 0; bool wirePend_ = false; glm::ivec3 wireA_{0};
  int hitDoor(const glm::dvec3& o, const glm::dvec3& d, double maxD) const;
  int hitCar(const glm::dvec3& o, const glm::dvec3& d, double maxD, double& t) const;
  double floorBelow(double x, double y, double z, double down) const;
  void drawTrophies(ImDrawList* dl, const ImVec2& S, float K);
  void drawLevel(ImDrawList* dl, const ImVec2& S, float K);
  struct TroCard { int i; float t; };
  std::vector<TroCard> troCards_; bool enterYaw_ = false; int engH_ = 0;
 public:
  bool exitAsk_ = false; glm::dvec3 exitTo_{0};   // main.cpp: the player steps out of the car here
 private:
  double troChk_ = 1, troSave_ = 30, statT_ = 0; bool troNight_ = false; double lastTod_ = -1;
  float roofAt(double x, double z); void roofUpdate(const glm::dvec3& eye);
};

// the original's food values (MATS[m].food) and the creatures' kinds
int foodOf(int m);
enum MobKind { MK_SHEEP, MK_COW, MK_CHICKEN, MK_WALKER, MK_RUNNER, MK_CRAWLER, MK_BRUTE, MK_BOOMER, MK_MERC, MK_HEAVY, MK_ALLY, MK_VILL, MK_DRAGON, MK_ARCHER, MK_JINN, MK_N };
inline bool isZombie(int k) { return (k >= MK_WALKER && k <= MK_BOOMER) || k == MK_ARCHER; }   // the real zombies: they bite (infect), have levels, groan — not the jinn
// BLOCK STORY MODE: which chapters are open (the first of each part always), kept in story.txt beside the settings
void storyInit(const std::string& file);
bool storyOpen(int ch);
void storyDone(int ch);
bool storyFinished(int ch);
bool storyHasPart(int part); bool storyLoadPart(int part);
std::string storyChapterName(int ch);
// the chapters (the original's, or the developer's story from dev/story.json) and the hub's «القصة»
struct StChapter; int stN(); StChapter& stC(int ch); std::vector<int> storyPartChapters(int part);
std::vector<std::array<int, 4>> seaLootGet(int kind, bool base); bool seaLootSave(const std::vector<std::array<int, 4>> tabs[4]); bool seaLootReset();   // the sea treasures (dev)
bool storyDevLoad(); bool storyDevActive(); std::string storyDevJson(); bool storyDevSave(const std::string& text); void storyDevReset(); const char* storyCastName(const std::string& id);
}  // namespace blocki
