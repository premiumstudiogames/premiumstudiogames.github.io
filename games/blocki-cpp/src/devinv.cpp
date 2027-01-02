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

static Inventions g_inv; static std::string g_invFile, g_tileFile; static std::map<int, std::array<uint32_t, 256>> g_tiles; static std::map<int, std::array<uint32_t, 256>> g_modTiles; static std::vector<uint32_t> g_small; static std::deque<std::string> g_names;   // g_small: the atlas at 16 px a tile, as it was before any painting · g_names: the names MAT_NAME points at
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
  std::map<int, std::array<uint32_t, 256>> all = g_tiles; for (auto& [t, a] : g_modTiles) all[t] = a;   // the players' mods paint over the developer's
  for (auto& [t, a] : all) { if (t >= tiles * tiles) continue; const int ox = (t % tiles) * ts, oy = (t / tiles) * ts;   // the painted tiles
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

// ---- the logo and the icon, pixel by pixel
namespace blocki {
bool pixLoad(const std::string& file, PixArt& a) {
  std::ifstream f(file); std::string tag; int w = 0, h = 0; if (!(f >> tag >> w >> h) || tag != "PIX" || w < 1 || h < 1 || w > 256 || h > 256) return false;
  PixArt o; o.w = w; o.h = h; o.px.assign((size_t)w * h, 0); std::string t;
  for (size_t i = 0; i < o.px.size() && f >> t; i++) if (t != "." && t.size() == 6) o.px[i] = 0xff000000u | (uint32_t)std::strtoul(t.c_str(), nullptr, 16);
  a = o; return true; }
bool pixSave(const std::string& file, const PixArt& a) {
  std::error_code ec; std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec); std::ofstream f(file); if (!f) return false;
  f << "PIX " << a.w << ' ' << a.h << '\n'; char b[8];
  for (int y = 0; y < a.h; y++) { for (int x = 0; x < a.w; x++) { const uint32_t v = a.px[(size_t)y * a.w + x]; if ((v >> 24) < 128) f << ". "; else { std::snprintf(b, sizeof b, "%06x", v & 0xffffff); f << b << ' '; } } f << '\n'; }
  return (bool)f; }
PixArt pixLogoDefault() {
  static const char* G[6][7] = {{"11110", "10001", "10001", "11110", "10001", "10001", "11110"}, {"10000", "10000", "10000", "10000", "10000", "10000", "11111"}, {"01110", "10001", "10001", "10001", "10001", "10001", "01110"},
                                {"01111", "10000", "10000", "10000", "10000", "10000", "01111"}, {"10001", "10010", "10100", "11000", "10100", "10010", "10001"}, {"111", "010", "010", "010", "010", "010", "111"}};
  PixArt a; a.w = 100; a.h = 32; a.px.assign(3200, 0); std::vector<uint8_t> M(3200, 0); const int S = 3, y0 = 4; const int order[6] = {0, 1, 2, 3, 4, 5};
  int wsum = 0; for (int k = 0; k < 6; k++) wsum += (int)std::strlen(G[order[k]][0]) * S; wsum += 4 * 2 + 6;   // the gaps, and the space before «I»
  int x = (100 - wsum) / 2;
  for (int k = 0; k < 6; k++) { const int gw = (int)std::strlen(G[k][0]); for (int r = 0; r < 7; r++) for (int c = 0; c < gw; c++) if (G[k][r][c] == '1') for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) { const int X = x + c * S + i, Y = y0 + r * S + j; if (X >= 0 && X < 100 && Y < 32) M[Y * 100 + X] = 1; }
    x += gw * S + (k == 4 ? 6 : 2); }
  auto at = [&](int X, int Y) { return X >= 0 && Y >= 0 && X < 100 && Y < 32 && M[Y * 100 + X]; };
  const uint32_t sh[3] = {0xffb9b9b9, 0xff7c7c7c, 0xff3e3e3e};
  for (int k = 3; k >= 1; k--) for (int Y = 0; Y < 32; Y++) for (int X = 0; X < 100; X++) if (at(X, Y - k) && !at(X, Y)) a.px[Y * 100 + X] = sh[k - 1];
  for (int i = 0; i < 3200; i++) if (M[i]) a.px[i] = 0xffe9e9e9;
  std::vector<uint8_t> solid(3200); for (int i = 0; i < 3200; i++) solid[i] = a.px[i] != 0;
  for (int Y = 0; Y < 32; Y++) for (int X = 0; X < 100; X++) { if (solid[Y * 100 + X]) continue; bool n = false; for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { const int A = X + i, B = Y + j; if (A >= 0 && B >= 0 && A < 100 && B < 32 && solid[B * 100 + A]) n = true; } if (n) a.px[Y * 100 + X] = 0xff1d1d1d; }
  return a; }
}  // namespace blocki
#include <stb_image.h>
namespace blocki {
PixArt pixIconDefault(const std::string& dataDir) {
  PixArt a; a.w = a.h = 64; a.px.assign(4096, 0); int w, h, n; unsigned char* p = stbi_load((dataDir + "/icon.png").c_str(), &w, &h, &n, 4); if (!p) return a;
  for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { const unsigned char* q = p + ((size_t)(y * h / 64) * w + (x * w / 64)) * 4; if (q[3] > 127) a.px[y * 64 + x] = 0xff000000u | (q[0] << 16) | (q[1] << 8) | q[2]; }
  stbi_image_free(p); return a; }
}  // namespace blocki

// ---- the players' mods
#include <nlohmann/json.hpp>
namespace blocki {
const char* UGC_RULE_N[7] = {"سرعة المشي والجري", "قوة القفزة", "الجاذبية", "سرعة الجوع والعطش", "الضرر اللي تاخذه", "طول اليوم", "سرعة التكسير"};
const float UGC_RULE_LO[7] = {.5f, .5f, .2f, 0, 0, .25f, .25f}, UGC_RULE_HI[7] = {3, 3, 2, 3, 3, 4, 5};
static std::vector<UgcMod> g_ugcMine, g_ugcNet; static std::string g_ugcDir; static float g_ugcR[7] = {1, 1, 1, 1, 1, 1, 1};
std::vector<UgcMod>& ugcMine() { return g_ugcMine; } std::vector<UgcMod>& ugcNet() { return g_ugcNet; }
float ugcRule(int k) { return k >= 0 && k < 7 ? g_ugcR[k] : 1.f; }
std::string ugcJson(const UgcMod& m) { nlohmann::json j; j["v"] = 1; j["id"] = m.id; j["name"] = m.name; j["desc"] = m.desc; j["color"] = m.color; j["on"] = m.on; j["pub"] = m.pub; j["net"] = m.net; j["author"] = m.author;
  j["rules"] = nlohmann::json::array(); for (float r : m.rules) j["rules"].push_back(r); j["kit"] = nlohmann::json::array(); for (auto& [id, n] : m.kit) j["kit"].push_back({id, n});
  j["tiles"] = nlohmann::json::object(); char b[12]; for (auto& [t, a] : m.tiles) { std::string s; for (uint32_t v : a) { std::snprintf(b, sizeof b, "%08x", v); s += b; } j["tiles"][std::to_string(t)] = s; } return j.dump(); }
// only what a mod may hold, within bounds (one from the internet is data to check, not to trust)
static UgcMod ugcFrom(const nlohmann::json& j) { UgcMod m; if (!j.is_object()) return m; auto S = [&](const char* k, size_t mx) { auto it = j.find(k); return it != j.end() && it->is_string() ? it->get<std::string>().substr(0, mx) : std::string(); };
  m.id = S("id", 40); m.name = S("name", 64); if (m.name.empty()) m.name = "مود"; m.desc = S("desc", 400); m.pub = S("pub", 60); m.net = S("net", 60); m.author = S("author", 40);
  if (j.contains("color") && j["color"].is_number_unsigned()) m.color = j["color"].get<uint32_t>() & 0xffffff; m.on = j.value("on", true);
  if (j.contains("rules") && j["rules"].is_array()) for (int k = 0; k < 7 && k < (int)j["rules"].size(); k++) if (j["rules"][k].is_number()) m.rules[k] = std::clamp(j["rules"][k].get<float>(), UGC_RULE_LO[k], UGC_RULE_HI[k]);
  if (j.contains("kit") && j["kit"].is_array()) for (auto& it : j["kit"]) { if (m.kit.size() >= 20) break; if (it.is_array() && it.size() >= 2 && it[0].is_number_integer() && it[1].is_number_integer()) { const int id = it[0], n = it[1]; if (id > 0 && id < NMATS && MAT_NAME[id] && *MAT_NAME[id] && n > 0) m.kit.push_back({id, std::min(999, n)}); } }
  if (j.contains("tiles") && j["tiles"].is_object()) for (auto& [k, v] : j["tiles"].items()) { const int t = std::atoi(k.c_str()); if (t < 0 || t >= 900 || !v.is_string() || v.get<std::string>().size() != 2048) continue; std::array<uint32_t, 256> a; const std::string s = v.get<std::string>();
      for (int i = 0; i < 256; i++) a[i] = (uint32_t)std::strtoul(s.substr(i * 8, 8).c_str(), nullptr, 16); m.tiles[t] = a; if (m.tiles.size() >= 64) break; }
  return m; }
bool ugcParse(const std::string& text, UgcMod& m) { try { const auto j = nlohmann::json::parse(text); if (j.value("v", 0) != 1) return false; m = ugcFrom(j); return true; } catch (...) { return false; } }
static void ugcLoadFile(const std::string& f, std::vector<UgcMod>& out) { out.clear(); std::ifstream in(f, std::ios::binary); if (!in) return; try { const auto j = nlohmann::json::parse(in); if (j.is_array()) for (auto& e : j) out.push_back(ugcFrom(e)); } catch (...) {} }
static bool ugcSaveFile(const std::string& f, const std::vector<UgcMod>& v) { std::string s = "["; for (size_t i = 0; i < v.size(); i++) { if (i) s += ","; s += ugcJson(v[i]); } s += "]"; std::ofstream o(f, std::ios::binary); if (!o) return false; o << s; return (bool)o; }
void ugcLoad(const std::string& prefDir) { g_ugcDir = prefDir; ugcLoadFile(prefDir + "mods-mine.json", g_ugcMine); ugcLoadFile(prefDir + "mods-net.json", g_ugcNet); ugcApply(); }
bool ugcSave() { if (g_ugcDir.empty()) return false; const bool a = ugcSaveFile(g_ugcDir + "mods-mine.json", g_ugcMine), b = ugcSaveFile(g_ugcDir + "mods-net.json", g_ugcNet); ugcApply(); return a && b; }
void ugcApply() { for (float& r : g_ugcR) r = 1; g_modTiles.clear();
  for (auto* L : {&g_ugcMine, &g_ugcNet}) for (auto& m : *L) { if (!m.on) continue; for (int k = 0; k < 7; k++) g_ugcR[k] *= m.rules[k]; for (auto& [t, a] : m.tiles) g_modTiles[t] = a; } }
std::map<int, int> ugcKit() { std::map<int, int> o; for (auto* L : {&g_ugcMine, &g_ugcNet}) for (auto& m : *L) if (m.on) for (auto& [id, n] : m.kit) o[id] = std::min(999, o[id] + n); return o; }
std::string ugcSummary(const UgcMod& m) { std::string s; char b[64]; for (int k = 0; k < 7; k++) if (std::fabs(m.rules[k] - 1) > .001f) { std::snprintf(b, sizeof b, " ×%.2g", m.rules[k]); s += (s.empty() ? "" : " · ") + std::string(UGC_RULE_N[k]) + b; }
  if (!m.tiles.empty()) s += (s.empty() ? "" : " · ") + std::to_string(m.tiles.size()) + " تكسشر"; if (!m.kit.empty()) s += (s.empty() ? "" : " · ") + std::string("حقيبة بداية (") + std::to_string(m.kit.size()) + ")"; return s.empty() ? "ما فيه تغييرات بعد" : s; }
}  // namespace blocki
