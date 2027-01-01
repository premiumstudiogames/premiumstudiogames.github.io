// BLOCK I (C++): the developer's inventions — see devinv.h
#include "devinv.h"
#include "mats_data.h"
#include "mat_names.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <array>
#include <sstream>

namespace blocki {

static Inventions g_inv; static std::string g_invFile, g_tileFile; static std::map<int, std::array<uint32_t, 256>> g_tiles; static std::vector<uint32_t> g_small; static std::deque<std::string> g_names;   // g_small: the atlas at 16 px a tile, as it was before any painting · g_names: the names MAT_NAME points at
static MatInfo g_keep[INV_BN + INV_MN]; static const char* g_keepN[INV_BN + INV_MN]; static bool g_kept = false;
Inventions& inventions() { return g_inv; }

static std::string clean(std::string s) { for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; }
static std::vector<std::string> split(const std::string& l) { std::vector<std::string> p; size_t a = 0; for (;;) { const size_t b = l.find('\t', a); p.push_back(l.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; a = b + 1; } return p; }

void invLoad(const std::string& prefDir) {
  g_tiles.clear(); g_tileFile = prefDir + "dev/tiles.txt"; { std::ifstream t(g_tileFile); int tile; while (t >> tile) { std::array<uint32_t, 256> a{}; for (auto& v : a) { std::string hx; t >> hx; v = (uint32_t)std::strtoul(hx.c_str(), nullptr, 16); } if (tile >= 0 && tile < 900) g_tiles[tile] = a; } }
  g_inv = Inventions(); g_invFile = prefDir + "dev/inventions.txt"; std::ifstream f(g_invFile, std::ios::binary); std::string l;
  while (std::getline(f, l)) { const auto p = split(l); if (p.empty()) continue;
    auto F = [&](size_t i, float d) { return i < p.size() && !p[i].empty() ? (float)std::atof(p[i].c_str()) : d; }; auto I = [&](size_t i, int d) { return i < p.size() && !p[i].empty() ? std::atoi(p[i].c_str()) : d; };
    auto U = [&](size_t i, uint32_t d) { return i < p.size() && !p[i].empty() ? (uint32_t)std::strtoul(p[i].c_str(), nullptr, 16) : d; };
    if (p[0] == "B" && p.size() >= 3 && (int)g_inv.blocks.size() < INV_BN) { InvBlock b; b.name = p[1]; b.desc = p[2]; b.col = U(3, b.col); b.hard = F(4, 1.5f); b.glow = I(5, 0); b.tr = I(6, 0); b.fuel = I(7, 0); b.dropM = I(8, 0); b.dropC = I(9, 1); b.ore = I(10, 0); g_inv.blocks.push_back(b); }
    else if (p[0] == "M" && p.size() >= 3 && (int)g_inv.mobs.size() < INV_MN) { InvMob m; m.name = p[1]; m.desc = p[2]; m.base = I(3, 3); m.hp = F(4, 30); m.dmg = F(5, 8); m.spd = F(6, 1); m.scale = F(7, 1); m.night = I(8, 0); m.dropM = I(9, 0); m.dropC = I(10, 1); m.col = U(11, m.col); m.col2 = U(12, m.col2); g_inv.mobs.push_back(m); } }
}
bool invSave() {
  if (g_invFile.empty()) return false; std::error_code ec; std::filesystem::create_directories(std::filesystem::path(g_invFile).parent_path(), ec);
  std::ofstream f(g_invFile, std::ios::binary); if (!f) return false; char b[64];
  for (auto& x : g_inv.blocks) { std::snprintf(b, sizeof b, "%06x", x.col); f << "B\t" << clean(x.name) << '\t' << clean(x.desc) << '\t' << b << '\t' << x.hard << '\t' << (int)x.glow << '\t' << (int)x.tr << '\t' << x.fuel << '\t' << x.dropM << '\t' << x.dropC << '\t' << (int)x.ore << '\n'; }
  for (auto& x : g_inv.mobs) { char c1[16], c2[16]; std::snprintf(c1, sizeof c1, "%06x", x.col); std::snprintf(c2, sizeof c2, "%06x", x.col2);
    f << "M\t" << clean(x.name) << '\t' << clean(x.desc) << '\t' << x.base << '\t' << x.hp << '\t' << x.dmg << '\t' << x.spd << '\t' << x.scale << '\t' << x.night << '\t' << x.dropM << '\t' << x.dropC << '\t' << c1 << '\t' << c2 << '\n'; }
  return (bool)f;
}
void invApply() {
  if (!g_kept) { for (int i = 0; i < INV_BN; i++) { g_keep[i] = MATS[INV_B0 + i]; g_keepN[i] = MAT_NAME[INV_B0 + i]; } for (int i = 0; i < INV_MN; i++) { g_keep[INV_BN + i] = MATS[INV_E0 + i]; g_keepN[INV_BN + i] = MAT_NAME[INV_E0 + i]; } g_kept = true; }
  for (int i = 0; i < INV_BN; i++) { MATS[INV_B0 + i] = g_keep[i]; MAT_NAME[INV_B0 + i] = g_keepN[i]; }
  for (int i = 0; i < INV_MN; i++) { MATS[INV_E0 + i] = g_keep[INV_BN + i]; MAT_NAME[INV_E0 + i] = g_keepN[INV_BN + i]; }
  for (size_t i = 0; i < g_inv.blocks.size(); i++) { const InvBlock& b = g_inv.blocks[i]; const int id = INV_B0 + (int)i, t = INV_T0 + (int)i; MatInfo M{};
    M.k = 0; M.tr = b.tr ? 1 : 0; M.own = 0; M.shp = 0; M.has = 1 | 2; M.t0 = M.t1 = M.t2 = (int16_t)t; M.hard = b.hard; M.ic = (int16_t)t; M.mine = 0; M.iso = 1; MATS[id] = M;
    g_names.push_back(b.name); MAT_NAME[id] = g_names.back().c_str();
    if (t < NTILES) { TAVG[t][0] = ((b.col >> 16) & 255) / 255.0; TAVG[t][1] = ((b.col >> 8) & 255) / 255.0; TAVG[t][2] = (b.col & 255) / 255.0; } }
  for (size_t i = 0; i < g_inv.mobs.size(); i++) { const int id = INV_E0 + (int)i; MATS[id] = MATS[629]; g_names.push_back("بيضة " + g_inv.mobs[i].name); MAT_NAME[id] = g_names.back().c_str(); }
}
// a block's picture: its colour with a little grain and a darker rim (glass: see-through in the middle)
void invPaint(unsigned char* px, int w, int tiles) {
  const int ts = w / tiles;
  if (g_small.empty() && tiles == 30) { g_small.assign(480 * 480, 0); for (int y = 0; y < 480; y++) for (int x = 0; x < 480; x++) { const int sx = (x / 16) * ts + (x % 16) * ts / 16 + ts / 32, sy = (y / 16) * ts + (y % 16) * ts / 16 + ts / 32; const unsigned char* p = &px[((size_t)sy * w + sx) * 4];
        g_small[(size_t)y * 480 + x] = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 | (uint32_t)p[1] << 8 | p[2]; } }
  for (size_t i = 0; i < g_inv.blocks.size(); i++) { const InvBlock& b = g_inv.blocks[i]; const int t = INV_T0 + (int)i; if (t >= tiles * tiles) break; const int ox = (t % tiles) * ts, oy = (t / tiles) * ts;
    const int R = (b.col >> 16) & 255, G = (b.col >> 8) & 255, B = b.col & 255; uint32_t s = 2166136261u ^ (uint32_t)i * 16777619u;
    for (int y = 0; y < ts; y++) for (int x = 0; x < ts; x++) { s = s * 1664525u + 1013904223u; const int px8 = x * 8 / ts, py8 = y * 8 / ts; uint32_t h = (uint32_t)(px8 * 73856093) ^ (uint32_t)(py8 * 19349663) ^ (uint32_t)i * 83492791u; h = (h ^ (h >> 13)) * 1274126177u;
      const float n = ((h >> 8) & 255) / 255.f * .22f - .11f; const bool rim = px8 == 0 || py8 == 0 || px8 == 7 || py8 == 7; const float k = 1 + n - (rim ? .16f : 0);
      unsigned char* p = &px[((size_t)(oy + y) * w + ox + x) * 4]; p[0] = (unsigned char)std::clamp(R * k, 0.f, 255.f); p[1] = (unsigned char)std::clamp(G * k, 0.f, 255.f); p[2] = (unsigned char)std::clamp(B * k, 0.f, 255.f);
      p[3] = b.tr && !rim ? 110 : 255; } }
  for (auto& [t, a] : g_tiles) { if (t >= tiles * tiles) continue; const int ox = (t % tiles) * ts, oy = (t / tiles) * ts;   // the painted tiles
    for (int y = 0; y < ts; y++) for (int x = 0; x < ts; x++) { const uint32_t v = a[(y * 16 / ts) * 16 + x * 16 / ts]; unsigned char* p = &px[((size_t)(oy + y) * w + ox + x) * 4]; p[0] = (v >> 16) & 255; p[1] = (v >> 8) & 255; p[2] = v & 255; p[3] = (v >> 24) & 255; } }
}
bool invDrop(int m, int& dm, int& dc) { if (!invIsBlock(m)) return false; const InvBlock& b = g_inv.blocks[m - INV_B0]; dm = b.dropM > 0 ? b.dropM : m; dc = b.dropM > 0 ? std::max(1, b.dropC) : 1; return true; }
int invFuel(int m) { if (!invIsBlock(m)) return 0; const int s = g_inv.blocks[m - INV_B0].fuel; return s <= 0 ? 0 : std::max(1, s / 10); }
std::vector<int> invItems() { std::vector<int> v; for (size_t i = 0; i < g_inv.blocks.size(); i++) v.push_back(INV_B0 + (int)i); for (size_t i = 0; i < g_inv.mobs.size(); i++) v.push_back(INV_E0 + (int)i); return v; }
int invIdOf(const std::string& name) { for (int i = 1; i < NMATS && i < 1000; i++) if (MAT_NAME[i] && name == MAT_NAME[i]) return i; return 0; }

bool tilePainted(int tile) { return g_tiles.count(tile) > 0; }
bool tileGet16(int tile, uint32_t out[256]) { if (tile < 0 || tile >= 900) return false; auto it = g_tiles.find(tile); if (it != g_tiles.end()) { std::memcpy(out, it->second.data(), 256 * 4); return true; }
  if (g_small.empty()) return false; for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) out[y * 16 + x] = g_small[(size_t)((tile / 30) * 16 + y) * 480 + (tile % 30) * 16 + x]; return true; }
static void tilesSave() { std::error_code ec; std::filesystem::create_directories(std::filesystem::path(g_tileFile).parent_path(), ec); std::ofstream f(g_tileFile); char b[16];
  for (auto& [t, a] : g_tiles) { f << t; for (uint32_t v : a) { std::snprintf(b, sizeof b, " %08x", v); f << b; } f << '\n'; } }
void tileSet16(int tile, const uint32_t px[256]) { if (tile < 0 || tile >= 900) return; std::array<uint32_t, 256> a; std::memcpy(a.data(), px, 256 * 4); g_tiles[tile] = a; tilesSave(); }
bool tileReset(int tile) { const bool had = g_tiles.erase(tile) > 0; tilesSave(); return had; }

}  // namespace blocki
