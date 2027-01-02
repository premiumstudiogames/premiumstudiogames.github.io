#pragma once
// BLOCK I (C++): the game's menus like the original's (index.html #pMain, #pWorlds, #pNewW, #pSet, #pCred and the pause
// menu): the main menu over a live world, the worlds list, making a world, the settings (graphics, Real Premium Generation,
// controls), the credits, and the pause menu. Drawn with the original's fonts (IBM Plex Sans Arabic, Pixelify Sans, Reem Kufi).
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <map>

#include <imgui.h>

#include "rpg.h"
#include "devinv.h"

namespace blocki {

struct Settings {
  int viewR = 6, preset = 1, fov = 80; bool fullscreen = true, shadows = true, clouds = true; float sens = 1.0f; bool invertY = false; bool cinematic = true; bool mapAll = true;   // the map shows the whole world from the start (off: only where you have been)
  bool mapMini = true, mapRound = false, mapBeams = true, mapGlobe = true; int mapSize = 2, mapZoom = 4;   // the minimap (the original's JMS)
  float volMaster = 1, volSfx = 1, volMusic = .7f; bool ash = true;   // ash drifting in the air
  bool dev = false;   // وضع المطور: the developer's tools (the main menu's background, the ZOMBIE ROUND map)
  int lang = 0;   // the language (the original's LANG): 0 Arabic Fusha · 1 Arabic Saudi · 2 English British · 3 English American
  int diff = 1;   // the difficulty: 0 easy · 1 normal · 2 hard (the hardest: the dead climb on each other)   // settings → sound
  int ledC = 0xb3302c, ledMode = 0, ledB = 100; bool ledOn = true;   // the bag's LED lights (the original's settings.led): colour, 0 still · 1 pulse · 2 wave · 3 rainbow · 4 blink, brightness %
  int backend = 0;   // 0 OpenGL, 1 Vulkan (ray tracing): used when the game starts
  pge::RpgSettings rpg;
};
bool loadSettings(const std::string& file, Settings& s);
void saveSettings(const std::string& file, const Settings& s);

struct WorldInfo { std::string file, name; char mode = 's'; int seed = 1, genv = 5, size = 1000; bool lb = false, earth = false; int64_t created = 0, played = 0; };
std::vector<WorldInfo> listWorlds(const std::string& dir);
bool readWorldInfo(const std::string& file, WorldInfo& w);

struct NewWorld { std::string name, seedText; char mode = 's'; int shape = 0, size = 3; bool large = false; };   // size 3: the natural world (2 trillion chunks)

struct MenuHooks {
  std::function<void(const WorldInfo&)> play;
  std::function<void(const NewWorld&)> create;
  std::function<void(const WorldInfo&, const std::string&)> rename;
  std::function<void(const WorldInfo&)> remove;
  std::function<void()> quit, resume, saveExit, settingsChanged, toggleMode, benchmark, trophies;
  std::function<void(int)> island;   // جزر المبدعين: 0 ZOMBIE ROUND
  std::function<void(int)> story;    // BLOCK STORY MODE: a chapter 0..9
  std::function<void(const std::string&)> netJoin;   // اللعب عبر الشبكة: join a game at this address
  std::function<void()> netHost, netStop;            // open this world to the network / close it
  std::function<void(const std::string&, int)> srv;  // السيرفرات: start / stop / save / delete (and the list is saved)
  std::function<void(const std::string&, bool)> pms;   // download (true) or remove a part ("all": every part)
  std::function<void(int)> storyReset;                 // BLOCK STORY MODE: forget a part's saves (its worlds)
  std::function<void(const std::string&)> dev;   // وضع المطور: menu, zr, reset, pin, preview, save, exit
  std::function<void(const std::string&, const std::string&)> isl;   // جزر المبدعين: new, play, edit, publish, unpublish, delete, mode, netlist, netget, start
};

// an island's own main menu (and ZOMBIE ROUND's, مدينتي's): shown over its world when you come in
inline const uint32_t ISL_COLS[6] = {0xffcf4a, 0x4ac06a, 0x4a9aff, 0xe0484a, 0xb06aff, 0xffffff};   // the colours an island's menu can have
struct HomeSpec { std::string kicker, title, sub, desc, info; uint32_t accent = 0xffcf4a; int pos = 0; std::vector<std::string> btns; };   // pos: 0 middle · 1 right · 2 left

class Menu {
 public:
  enum Scr { MAIN, WORLDS, NEWW, SET, CRED, PAUSE, TRO, CHR, ISL, STO, NET, STP, CONT, SHOP, TOP, DEV, SRV };
  Scr scr = MAIN;
  uint64_t icons = 0, logoRpg = 0;     // the item atlas (dirt, icons), the RPG logo
  std::function<void(ImDrawList*, int, ImVec2, ImVec2)> iconFn;
  uint64_t cartTex = 0; int cartState = 0; double cartProg = -1; bool cartShown = false, cartBigAsk = false;   // the cartoon (main.cpp plays it)   // main.cpp: an item's picture (the marketplace)
  bool inGame = false, inIsland = false; char gameMode = 's';
  struct UgcRow { std::string id, title, desc, author; int subs = 0; }; std::vector<UgcRow> ugcList; std::string ugcMsg; bool ugcBusy = false;   // the players' mods in the workshop
  int ugcEdit_ = -2; UgcMod ugcDraft_; int ugcBlk_ = 1, ugcFace_ = 0, ugcTile_ = -1, ugcKitM_ = 5; std::array<uint32_t, 256> ugcPx_{}; uint32_t ugcCol_ = 0xffc8401e; bool ugcAsked_ = false;   // the mod maker (-2: closed, -1: a new one)
  void ugcEditor(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  struct LibRow { std::string id, name, desc, path, ownerId; std::vector<std::string> memberIds, memberNames; bool pub = false; int rev = 0; };   // the developers' library (main.cpp fills it)
  std::vector<LibRow> libMine, libPub; std::vector<std::pair<std::string, std::string>> libLocal; std::map<std::string, std::pair<std::string, int>> libLinks; std::string libMe, libTry, libConflictRel; bool libBusy = false, libConflict = false;
  std::string offCur; std::vector<std::string> offHist; bool offBusy = false;   // «النسخة الأساسية»: what is published now, its older ones (rev|parts|ver|by|ms|note)
  PixArt logoArt; std::string devDir, dataDir; int devPage = 0;   // devPage: which menu page's background view the developer pins   // the developer's drawn logo; dev/ and data/ (main.cpp fills these)
  bool devOn = false, devHasLayout = false; std::string devEditing, devStatus;   // وضع المطور (main.cpp fills these): on, a saved menu background, the dev world open (menu · zr)
  // the network (main.cpp fills these): your name, the address typed, what happened, LAN games found, hosting
  std::string netName, netAddr, netStatus, netInfo; bool netBusy = false; int netRole = 0;   // 0 none · 1 hosting · 2 joined
  // جزر المبدعين (main.cpp fills these): your islands (made here or downloaded), everyone's online, what happened
  struct IslRow { std::string id, name, desc, author, mtitle, msub; char mode = 'c'; bool pub = false, net = false; int mcol = 0, mpos = 0; };
  struct IslNetRow { std::string id, title, desc, author; char mode = 'c'; int plays = 0, size = 0; bool have = false, mine = false; };
  std::vector<IslRow> islMine; std::vector<IslNetRow> islNet; std::string islStatus, islEditing; bool islBusy = false, islOnline = false; int islTab = 0;
  std::string islMenuId, islMenuTitle, islMenuSub; int islMenuCol = 0, islMenuPos = 0;   // the island's main menu being set
  std::string islNewName, islNewDesc; bool islNewFlat = true, islNewOpen = false; char islNewMode = 's';
  struct LanRow { std::string addr, name, world; int players; bool locked = false, server = false; int max = 0; }; std::vector<LanRow> lanRows;
  // السيرفرات: your own servers (a world of yours that opens to the network under a name, with a player limit and a password)
  struct SrvRow { std::string name, world, file, pass; int max = 8; }; std::vector<SrvRow> servers; std::string netPass, srvStatus; int srvOn = -1;   // srvOn: the one running now
  std::vector<WorldInfo> worlds;
  void go(Scr s);
  void invOpen(int v) { invView_ = v; }   // tests
  std::function<bool(const std::string&)> hasMobVox; std::function<std::vector<std::string>()> rvmNames; std::function<bool(const std::string&)> rvmHasOv;   // the weapon studio's models   // does this creature have its own model (set by main)
  void draw(ImDrawList* dl, ImVec2 disp, float dt, Settings& set, const pge::Rpg& rpg, MenuHooks& h);
  bool wantsDirt() const { return scr != MAIN && scr != PAUSE && scr != STP; }
  int home(ImDrawList* dl, ImVec2 disp, float dt, const HomeSpec& s);   // the button pressed (or -1)
  int stPart = 0;                      // the story part whose own main menu is open (STP)
  // the game's parts (PMS: main.cpp fills these): in or not, downloading, how far
  struct PartRow { std::string id, name, desc, state, err; long long size = 0; bool has = false; double frac = 0; };
  std::vector<PartRow> parts; bool pmsCan = false;
  const PartRow* part(const std::string& id) const { for (auto& p : parts) if (p.id == id) return &p; return nullptr; }
  bool partGate(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& id, MenuHooks& h);   // the part's download button (or its progress) here; true when it's in
  struct StorySave { int ch = 0; int64_t played = 0; }; std::vector<StorySave> storySaves;   // BLOCK STORY MODE's own saves (not in اللعب)

 private:
  Scr setBack_ = MAIN; float fade_ = 1, t_ = 0; int sel_ = -1, slide_ = 0; float slideT_ = 0;
  std::string search_, renameText_; bool renaming_ = false, confirmDel_ = false;
  NewWorld nw_; int nwTab_ = 0; int setTab_ = 0;
  int focus_ = 0;                       // the text field being typed in (0 none)
  int dragSlider_ = 0; float listScroll_ = 0;
  // input of this frame
  ImVec2 mouse_{0, 0}; bool click_ = false, held_ = false; float wheel_ = 0; float u_ = 1;
  bool hit(ImVec2 a, ImVec2 b) const { return mouse_.x >= a.x && mouse_.x < b.x && mouse_.y >= a.y && mouse_.y < b.y; }
  // the kit
  enum BtnStyle { GREY, GREEN, YELLOW, RED, CHIP };
  bool button(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& label, BtnStyle st = GREY, bool enabled = true, int icon = 0, bool on = false, float fs = 0);
  int chips(ImDrawList* dl, ImVec2 a, float w, const std::vector<std::string>& opts, int cur);
  bool slider(ImDrawList* dl, int id, ImVec2 a, float w, float& v, float lo, float hi, float step);
  void field(ImDrawList* dl, int id, ImVec2 a, ImVec2 b, std::string& text, const std::string& placeholder, size_t maxLen = 24);
  void title(ImDrawList* dl, ImVec2 disp, float y, const std::string& t);
  void label(ImDrawList* dl, ImVec2 p, const std::string& t, float size, float align = 1, ImU32 col = IM_COL32(255, 255, 255, 255));
  void dirt(ImDrawList* dl, ImVec2 disp) const;
  void logo(ImDrawList* dl, ImVec2 disp);
  void mainMenu(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void pauseMenu(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void worldsScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void newWorldScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void settingsScr(ImDrawList* dl, ImVec2 disp, Settings& set, const pge::Rpg& rpg, MenuHooks& h);
  void srvScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h); int srvEdit_ = -2; SrvRow srvForm_; int srvDel_ = -1;
  void invScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h); int invView_ = -1, invEdit_ = -1, invDel_ = -1; bool storyEdFresh_ = false; std::string invStatus_;   // the developer's inventions (اختراعاتي): -1 closed · 0 the list · 1 a block · 2 a creature
  void creditsScr(ImDrawList* dl, ImVec2 disp);
  void trophiesScr(ImDrawList* dl, ImVec2 disp);
  void charScr(ImDrawList* dl, ImVec2 disp);
  void islandsScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void storyScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void netScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void storyPartScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void contentScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void shopScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h);
  void topScr(ImDrawList* dl, ImVec2 disp);
  void devScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h); float devResetT_ = -9;
  int shopTab_ = 0, modCat_ = 0; std::string shopMsg_; float shopMsgT_ = 0; Scr shopBack_ = MAIN;
  std::string partDelAsk_;
  std::string islDelAsk_;
  float troScroll_ = 0;
};
ImFont* bodyFont();
ImFont* displayFont();
}  // namespace blocki
