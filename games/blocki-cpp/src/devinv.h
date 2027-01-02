// BLOCK I (C++): the developer's inventions (the original's «اختراعاتي»: NEW_LS blocks and mobs). A block gets one of the free ids
// 960-998 and one of the free atlas tiles 861-899 (painted from its colour); a creature is built on one of the game's own (its body
// and way of fighting) with its own health, hit, speed, size, colours and drop, and gets an egg (ids 930-959). Kept in the player's
// folder (dev/inventions.txt); applied at start and again right after a change (the atlas is repainted, no restart).
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <map>
#include <array>

namespace blocki {

constexpr int INV_B0 = 960, INV_BN = 39, INV_T0 = 861, INV_E0 = 930, INV_MN = 30;
struct InvBlock { std::string name, desc; uint32_t col = 0x8a7ac8; float hard = 1.5f; bool glow = false, tr = false, ore = false; int fuel = 0, dropM = 0, dropC = 1; };
struct InvMob { std::string name, desc; int base = 3; float hp = 30, dmg = 8, spd = 1, scale = 1; int night = 0, dropM = 0, dropC = 1; uint32_t col = 0x5ab45a, col2 = 0xd8c8a0; };
struct Inventions { std::vector<InvBlock> blocks; std::vector<InvMob> mobs; };
Inventions& inventions();
void invLoad(const std::string& prefDir);
bool invSave();
void invApply();                                              // into MATS / MAT_NAME / TAVG (call after a load or a change)
void invPaint(unsigned char* px, int w, int tiles);          // the invented blocks' pictures, into an atlas image (RGBA)
inline bool invIsBlock(int m) { return m >= INV_B0 && m < INV_B0 + INV_BN && m - INV_B0 < (int)inventions().blocks.size(); }
inline bool invIsEgg(int m) { return m >= INV_E0 && m < INV_E0 + INV_MN && m - INV_E0 < (int)inventions().mobs.size(); }
bool invDrop(int m, int& dm, int& dc);                        // what an invented block gives when it breaks
int invFuel(int m);                                           // its worth in the furnace (units of a smelt), 0: none
std::vector<int> invItems();                                  // the creative tab «اختراعاتي»: the blocks and the eggs
int invIdOf(const std::string& name);                         // an item's id by its name (the drop lists)
// the block painter (the original's «🧱 البلوكات» project): any tile drawn again, 16 × 16; kept in dev/tiles.txt, painted over the atlas
bool tileGet16(int tile, uint32_t out[256]);                  // its pixels now (the painted version, else the game's own, made small)
void tileSet16(int tile, const uint32_t px[256]);
bool tileReset(int tile);                                     // back to the game's own picture
bool tilePainted(int tile);
// the players' own mods (the original's «صانع المودات» · bf-mods-mine / bf-mods-net): play rules (×), block pictures, a starting bag; made here,
// published to Premium Games' workshop, installed from it; each one on or off. mods-mine.json / mods-net.json beside the settings
struct UgcMod { std::string id, name, desc, pub, net, author; uint32_t color = 0x4caf50; float rules[7] = {1, 1, 1, 1, 1, 1, 1}; std::map<int, std::array<uint32_t, 256>> tiles; std::vector<std::pair<int, int>> kit; bool on = true; };
extern const char* UGC_RULE_N[7]; extern const float UGC_RULE_LO[7], UGC_RULE_HI[7];   // speed, jump, gravity, hunger, damage taken, day length, mining
std::vector<UgcMod>& ugcMine(); std::vector<UgcMod>& ugcNet(); void ugcLoad(const std::string& prefDir); bool ugcSave(); void ugcApply();
float ugcRule(int k); std::map<int, int> ugcKit(); std::string ugcJson(const UgcMod& m); bool ugcParse(const std::string& text, UgcMod& m); std::string ugcSummary(const UgcMod& m);
// the game's logo and icon drawn pixel by pixel (the original's «ارسم شعار اللعبة» / «ارسم أيقونة اللعبة»): dev/logo.txt, dev/icon.txt
struct PixArt { int w = 0, h = 0; std::vector<uint32_t> px; };   // 0xAARRGGBB, alpha 0 = nothing there
bool pixLoad(const std::string& file, PixArt& a);
bool pixSave(const std::string& file, const PixArt& a);
PixArt pixLogoDefault();                                      // «BLOCK I» in the game's pixel letters, 100 × 32
PixArt pixIconDefault(const std::string& dataDir);            // the game's own icon (data/icon.png), 64 × 64

}  // namespace blocki
