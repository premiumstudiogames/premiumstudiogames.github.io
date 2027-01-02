// BLOCK I (C++): the world's life (life.h): the day and the night, the weather, survival, the sounds, the creatures and
// the arsenal. The numbers are the original's (game.js): DAY_LEN 1200 s, WEATHERS, the survival rates (food -0.09/s,
// water -0.14/s, ×1.3 walking, ×2.2 running; healing above 60; drowning after 10 s of air; falls past 14.5 m/s), MOBDEF and
// ZT (the zombies), the food values, and the arsenal (WCLS / WLIST / RAM / EXCFG → weapons_data.h by tools/gen_weapons.py).
#include <climits>
#include "life.h"
#include "devinv.h"
#include "vehicle_designs.h"
#include "craft_data.h"
#include "models.h"

#define _USE_MATH_DEFINES
#include <SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstring>
#include <ctime>
#include <set>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <tuple>

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include "arabic.h"
#include "audio.h"
#include "mat_names.h"
#include "mats_data.h"
#include "menu.h"
#include "play.h"
#include "renderer.h"
#include "weapons_data.h"
#include "trophies_data.h"
#include "story_data.h"
#include "pms.h"
#include <deque>
#include <fstream>
#include <unordered_map>

namespace blocki {
using json = nlohmann::json;
namespace {
constexpr double DAY_LEN = 1200;   // a whole day: 20 minutes
constexpr double PI = 3.14159265358979;
double sstep(double a, double b, double x) { const double t = std::clamp((x - a) / (b - a), 0.0, 1.0); return t * t * (3 - 2 * t); }
struct WxDef { const char* n; float cl, dark, rain, fog; bool storm; };
const WxDef WX[5] = {{"صافٍ", .25f, 0, 0, 1, false}, {"غائم", .9f, .25f, 0, .85f, false}, {"ممطر", 1, .45f, 1, .65f, false}, {"عاصفة", 1, .62f, 1.8f, .5f, true}, {"ضباب", .6f, .2f, 0, .28f, false}};
// the creatures: the original's MOBDEF (animals) and ZT (zombies); hp, walk / run speed, damage, reach, size, how far they see
struct MobDef { const char* n; float hp, spd, run, dmg, reach, w, h; float see; bool hostile; };
const MobDef MD[MK_N] = {
  {"خروف", 4, .9f, 2.2f, 0, 0, .62f, 1.0f, 0, false}, {"بقرة", 5, .8f, 2.0f, 0, 0, .7f, 1.4f, 0, false}, {"دجاجة", 2, 1.1f, 2.4f, 0, 0, .34f, .75f, 0, false},
  {"زومبي", 22, .9f, 2.7f, 7, 1.35f, .5f, 1.85f, 24, true}, {"زومبي راكض", 14, 1.4f, 5.2f, 5, 1.25f, .48f, 1.8f, 30, true}, {"زومبي زاحف", 11, .6f, 1.8f, 5, 1.05f, .5f, .62f, 16, true},
  {"زومبي ضخم", 75, .7f, 2.3f, 17, 1.8f, .66f, 2.35f, 22, true}, {"زومبي متفجر", 16, .7f, 2.1f, 0, 2.3f, .55f, 1.9f, 20, true},
  {"مرتزق", 30, 1.0f, 3.2f, 6, 45, .5f, 1.85f, 45, true}, {"المدرّع", 150, .7f, 1.6f, 5, 40, .66f, 2.3f, 40, true}, {"حليف", 300, 1.1f, 4.6f, 0, 40, .5f, 1.85f, 40, false}, {"قروي", 20, .7f, 2.6f, 0, 0, .5f, 1.95f, 0, false}, {"التنين ذو الرؤوس الثلاثة", 900, 0, 0, 0, 0, 6.f, 5.f, 0, true},
  {"زومبي الأسهم", 16, .9f, 2.5f, 6, 1.3f, .5f, 1.85f, 30, true}, {"جني", 40, 1.1f, 3.4f, 9, 1.6f, .5f, 1.95f, 34, true}};
int weaponIndex(int m) { static std::vector<int> ix; if (ix.empty()) { ix.assign(NMATS, -1); for (int i = 0; i < NWEAPONS; i++) if (WEAPONS[i].m > 0 && WEAPONS[i].m < NMATS) ix[WEAPONS[i].m] = i; } return m > 0 && m < NMATS ? ix[m] : -1; }
const RocketDef* rocketOf(int m) { for (int i = 0; i < NROCKETS; i++) if (ROCKETS[i].m == m) return &ROCKETS[i]; return nullptr; }
bool nameHas(int m, const char* s) { return m > 0 && m < NMATS && std::strstr(MAT_NAME[m], s) != nullptr; }
// a coloured box (no picture: the voxel shaders draw tile 65535 in the vertex colour × 2)
void cbox(CpuPart& out, glm::vec3 c, glm::vec3 s, uint32_t col, const glm::mat4& M, float hurt = 0) {
  const glm::vec3 mn = c - s * 0.5f, mx = c + s * 0.5f;
  const glm::vec3 P[8] = {{mn.x, mn.y, mn.z}, {mx.x, mn.y, mn.z}, {mx.x, mx.y, mn.z}, {mn.x, mx.y, mn.z}, {mn.x, mn.y, mx.z}, {mx.x, mn.y, mx.z}, {mx.x, mx.y, mx.z}, {mn.x, mx.y, mx.z}};
  const int F[6][4] = {{1, 5, 6, 2}, {4, 0, 3, 7}, {3, 2, 6, 7}, {4, 5, 1, 0}, {5, 4, 7, 6}, {0, 1, 2, 3}};
  const glm::vec3 N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  float r = ((col >> 16) & 255) / 255.f, g = ((col >> 8) & 255) / 255.f, b = (col & 255) / 255.f;
  if (hurt > 0) { r = r + (1 - r) * hurt * .8f; g *= 1 - hurt * .7f; b *= 1 - hurt * .7f; }
  const glm::mat3 R(M);
  for (int f = 0; f < 6; f++) { const uint32_t b0 = (uint32_t)out.v.size(); const glm::vec3 n = glm::normalize(R * N[f]);
    for (int k = 0; k < 4; k++) { const glm::vec3 p = glm::vec3(M * glm::vec4(P[F[f][k]], 1)); VVert v{}; v.x = p.x; v.y = p.y; v.z = p.z; v.u = 0; v.v = 0;
      v.r = (uint8_t)std::lround(r * 127); v.g = (uint8_t)std::lround(g * 127); v.b = (uint8_t)std::lround(b * 127); v.ao = 255;
      v.nx = (int8_t)std::lround(n.x * 127); v.ny = (int8_t)std::lround(n.y * 127); v.nz = (int8_t)std::lround(n.z * 127); v.tile = 65535; v.flags = 0;
      out.v.push_back(v); out.mn = glm::min(out.mn, p); out.mx = glm::max(out.mx, p); }
    for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) out.i.push_back(b0 + i); }
}
ImU32 rgba(int r, int g, int b, int a) { return IM_COL32(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255), std::clamp(a, 0, 255)); }
}  // namespace

// ---------------------------------------------------------------- trophies (global: they follow the player, not the world)
namespace { std::map<std::string, double> g_stats; std::map<std::string, long long> g_have; std::string g_troFile; bool g_troDirty = false; }
void trophiesInit(const std::string& f) { g_troFile = f; g_stats.clear(); g_have.clear(); if (FILE* fp = std::fopen(f.c_str(), "rb")) { char k[64]; double v;
    while (std::fscanf(fp, "%63s %lf", k, &v) == 2) { if (!std::strncmp(k, "have:", 5)) g_have[k + 5] = (long long)v; else g_stats[k] = v; } std::fclose(fp); } }
void trophiesSave() { if (g_troFile.empty() || !g_troDirty) return; g_troDirty = false; const std::string tmp = g_troFile + ".tmp"; if (FILE* fp = std::fopen(tmp.c_str(), "wb")) {
    for (auto& [k, v] : g_stats) std::fprintf(fp, "%s %.3f\n", k.c_str(), v); for (auto& [k, v] : g_have) std::fprintf(fp, "have:%s %lld\n", k.c_str(), v); std::fclose(fp); std::remove(g_troFile.c_str()); std::rename(tmp.c_str(), g_troFile.c_str()); } }
void stat(const std::string& k, double add) { g_stats[k] += add; g_troDirty = true; }
void statMax(const std::string& k, double v) { double& x = g_stats[k]; if (v > x) { x = v; g_troDirty = true; } }
double statValue(const std::string& k) { const auto it = g_stats.find(k); return it == g_stats.end() ? 0 : it->second; }
static double statOf(const char* k) { const auto it = g_stats.find(k); return it == g_stats.end() ? 0 : it->second; }
static double troValue(const TrophyDef& t) {
  const std::string k = t.stat;
  if (k == "kz") return statOf("k_walker") + statOf("k_runner") + statOf("k_crawler") + statOf("k_brute") + statOf("k_boomer") + statOf("k_archer");
  if (k == "kanimal") return statOf("k_sheep") + statOf("k_cow") + statOf("k_chicken");
  if (k == "sheep") return statOf("k_sheep");
  return statOf(t.stat);
}

// ---------------------------------------------------------------- the player's look
namespace { CharLook g_look; std::string g_lookFile; }
CharLook& charLook() { return g_look; }
void charLoad(const std::string& f) { g_lookFile = f; if (FILE* fp = std::fopen(f.c_str(), "rb")) { unsigned a[6]; if (std::fscanf(fp, "%x %x %x %x %x %x", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5]) == 6) g_look = {a[0], a[1], a[2], a[3], a[4], a[5]}; std::fclose(fp); } }
void charSave() { if (g_lookFile.empty()) return; if (FILE* fp = std::fopen(g_lookFile.c_str(), "wb")) { std::fprintf(fp, "%06x %06x %06x %06x %06x %06x\n", g_look.skin, g_look.hair, g_look.shirt, g_look.pants, g_look.shoes, g_look.eyes); std::fclose(fp); } }
namespace { std::vector<CharVox> g_vox; bool g_voxOn = false; std::string g_voxFile; }
std::vector<CharVox>& charVox() { return g_vox; }
bool& charVoxOn() { return g_voxOn; }
void charVoxLoad(const std::string& f) { g_voxFile = f; g_vox.clear(); g_voxOn = false; std::ifstream in(f, std::ios::binary); std::string l;
  while (std::getline(in, l)) { if (l.rfind("on ", 0) == 0) g_voxOn = std::atoi(l.c_str() + 3) != 0;
    else if (l.rfind("v ", 0) == 0) { CharVox v{}; unsigned c = 0; if (std::sscanf(l.c_str() + 2, "%d %d %d %d %d %x", &v.part, &v.x, &v.y, &v.z, &v.s, &c) == 6) { v.c = c; v.part = std::clamp(v.part, 0, 5); v.s = std::clamp(v.s, 1, 20); g_vox.push_back(v); } } }
  if (g_vox.empty()) g_voxOn = false; }
void charVoxSave() { if (g_voxFile.empty()) return; std::ofstream o(g_voxFile, std::ios::binary); o << "on " << (g_voxOn ? 1 : 0) << "\n"; char b[96];
  for (auto& v : g_vox) { std::snprintf(b, sizeof b, "v %d %d %d %d %d %06x\n", v.part, v.x, v.y, v.z, v.s, v.c); o << b; } }
namespace { std::map<std::string, std::vector<MobVox>> g_mobVox; std::string g_mobVoxDir; }
std::map<std::string, std::vector<MobVox>>& mobVoxes() { return g_mobVox; }
static std::string mobVoxFile(const std::string& key) { std::string f; for (unsigned char ch : key) { char b[4]; if (std::isalnum(ch)) f += (char)ch; else { std::snprintf(b, sizeof b, "%02x", ch); f += b; } } return g_mobVoxDir + f + ".txt"; }
void mobVoxLoad(const std::string& dir) { g_mobVoxDir = dir; g_mobVox.clear(); std::error_code ec;
  for (auto it = std::filesystem::directory_iterator(dir, ec); !ec && it != std::filesystem::directory_iterator(); it.increment(ec)) { std::ifstream in(it->path(), std::ios::binary); std::string key, l; if (!std::getline(in, key) || key.rfind("key ", 0) != 0) continue; key = key.substr(4);
    std::vector<MobVox> v; while (std::getline(in, l)) { MobVox q{}; unsigned c = 0; if (std::sscanf(l.c_str(), "v %d %d %d %d %d %x %d", &q.v.part, &q.v.x, &q.v.y, &q.v.z, &q.v.s, &c, &q.m) == 7) { q.v.c = c; q.v.part = std::clamp(q.v.part, 0, 5); q.v.s = std::clamp(q.v.s, 1, 20); v.push_back(q); } }
    if (!v.empty()) g_mobVox[key] = v; } }
bool mobVoxSave(const std::string& key) { auto it = g_mobVox.find(key); if (it == g_mobVox.end() || g_mobVoxDir.empty()) return false; std::error_code ec; std::filesystem::create_directories(g_mobVoxDir, ec);
  std::ofstream o(mobVoxFile(key), std::ios::binary); o << "key " << key << "\n"; char b[96]; for (auto& q : it->second) { std::snprintf(b, sizeof b, "v %d %d %d %d %d %06x %d\n", q.v.part, q.v.x, q.v.y, q.v.z, q.v.s, q.v.c, q.m); o << b; } return (bool)o; }
bool mobVoxReset(const std::string& key) { std::error_code ec; const bool had = g_mobVox.erase(key) > 0; std::filesystem::remove(mobVoxFile(key), ec); return had; }
void drawCharPreview(ImDrawList* dl, float cx, float top, float h, int outfit) {   // front view, in proportion to the 1.8 m body (outfit -1: the one you wear)
  const float k = h / 1.8f;
  if (outfit < 0 && g_voxOn && !g_vox.empty()) {   // the built character: its blocks from the front, the back ones first
    std::vector<const CharVox*> o; for (auto& v : g_vox) o.push_back(&v); std::sort(o.begin(), o.end(), [](const CharVox* a, const CharVox* b) { return a->z + a->s > b->z + b->s; });
    for (const CharVox* v : o) { const float x0 = v->x * .05f, x1 = (v->x + v->s) * .05f, y0 = v->y * .05f, y1 = (v->y + v->s) * .05f; const uint32_t c = v->c;
      dl->AddRectFilled({cx + x0 * k, top + (1.8f - y1) * k}, {cx + x1 * k, top + (1.8f - y0) * k}, IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255)); }
    return; } auto col = [](uint32_t c) { return IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255); };
  auto R = [&](float x0, float y0, float x1, float y1, uint32_t c) { dl->AddRectFilled({cx + x0 * k, top + (1.8f - y1) * k}, {cx + x1 * k, top + (1.8f - y0) * k}, col(c)); dl->AddRect({cx + x0 * k, top + (1.8f - y1) * k}, {cx + x1 * k, top + (1.8f - y0) * k}, IM_COL32(0, 0, 0, 90)); };
  auto F = [&](float x0, float y0, float x1, float y1, uint32_t c) { dl->AddRectFilled({cx + x0 * k, top + (1.8f - y1) * k}, {cx + x1 * k, top + (1.8f - y0) * k}, col(c)); };
  if (outfit < 0) outfit = outfitWorn(); const Outfit* O = outfit > 0 && outfit < 7 ? &OUTFITS[outfit] : nullptr;
  CharLook L = g_look; if (O) { L.shirt = O->c[0]; L.pants = O->c[1]; L.shoes = 0x1b1b1b; }
  R(-.25f, .0f, -.02f, .08f, L.shoes); R(.02f, .0f, .25f, .08f, L.shoes); R(-.24f, .08f, -.02f, .84f, L.pants); R(.02f, .08f, .24f, .84f, L.pants);
  R(-.26f, .84f, .26f, 1.4f, L.shirt); R(-.42f, .86f, -.27f, 1.38f, L.shirt); R(.27f, .86f, .42f, 1.38f, L.shirt); R(-.42f, .74f, -.27f, .9f, L.skin); R(.27f, .74f, .42f, .9f, L.skin);
  R(-.19f, 1.42f, .19f, 1.8f, L.skin); R(-.2f, 1.7f, .2f, 1.82f, L.hair); R(-.2f, 1.5f, -.17f, 1.72f, L.hair); R(.17f, 1.5f, .2f, 1.72f, L.hair);
  R(-.12f, 1.6f, -.05f, 1.65f, L.eyes); R(.05f, 1.6f, .12f, 1.65f, L.eyes); R(-.06f, 1.5f, .06f, 1.52f, 0x7a4a3a);
  if (O) {   // camouflage patches, the vest with pouches, the helmet (night vision · pilot's goggles)
    F(-.2f, 1.22f, -.08f, 1.3f, O->c[2]); F(.08f, .95f, .2f, 1.05f, O->c[3]); F(-.38f, 1.2f, -.3f, 1.28f, O->c[2]); F(.3f, 1.0f, .4f, 1.1f, O->c[3]);
    F(-.2f, .6f, -.08f, .7f, O->c[2]); F(.06f, .3f, .2f, .4f, O->c[3]); F(-.22f, .2f, -.1f, .28f, O->c[3]); F(.08f, .66f, .22f, .74f, O->c[2]);
    R(-.27f, 1.0f, .27f, 1.34f, O->v); for (float x : {-.2f, -.05f, .1f}) R(x, 1.02f, x + .1f, 1.14f, O->c[3]);
    R(-.22f, 1.68f, .22f, 1.86f, O->h); R(-.22f, 1.55f, -.18f, 1.72f, O->h); R(.18f, 1.55f, .22f, 1.72f, O->h);
    if (O->ngv) F(-.08f, 1.64f, .08f, 1.69f, 0x3cff5a); if (O->pilot) F(-.15f, 1.58f, .15f, 1.66f, 0x222233); }
}

int foodOf(int m) {
  switch (m) { case 63: return 22; case 64: return 8; case 65: return 40; case 125: return 30; case 129: return 10; case 130: return 45; case 131: return 8; case 132: return 32; case 135: return 6;
    case 445: return 12; case 446: return 6; case 447: return 30; case 448: return 8; case 449: return 45; case 450: return 6; case 451: return 30; case 452: return 6; case 453: return 35;
    case 454: return 10; case 455: return 40; case 456: return 45; case 457: return 10; case 458: return 70; case 459: return 8; case 460: return 35; case 461: return 30; default: return 0; }
}

Life::Life(Chunks& w, Play& p) : W(w), P(p) {
  au_ = std::make_unique<pge::Audio>(false); if (!au_->ok()) au_.reset(); else makeSounds();
  P.sfx = [this](int what, int m, glm::dvec3 at) { if (what == 0) { stat("brk"); lvXp(1); if (nameHas(m, "جذع")) { stat("tree"); treeCut(m, at, io_); } sound("break", &at, .8f, .9f + (float)std::uniform_real_distribution<double>(0, .2)(rng_)); } else if (what == 3) { stat("craft"); lvXp(1); } else step(m, at); };
  rain_.resize(900);
}
Life::~Life() { gpu_.free(); trophiesSave(); }

// ---------------------------------------------------------------- the sounds (made by code, like the original's tone() / burst())
void Life::makeSounds() {
  auto mk = [&](const char* n, const json& d) { au_->make(n, d); };
  auto noise = [](float len, json filt, float vol, json gain = json()) { json v = {{"type", "noise"}, {"length", len}, {"volume", vol}, {"filter", filt}};
    v["gain"] = gain.is_null() ? json{{"attack", .002}, {"decay", len}, {"sustain", 0}, {"release", .01}} : gain; return v; };
  mk("step_grass", {{"voices", {noise(.09f, {{"type", "lowpass"}, {"freq", 900}}, .5f)}}});
  mk("step_stone", {{"voices", {noise(.07f, {{"type", "bandpass"}, {"freq", 1800}, {"q", 1.2}}, .7f)}}});
  mk("step_sand", {{"voices", {noise(.11f, {{"type", "lowpass"}, {"freq", 600}}, .55f)}}});
  mk("step_wood", {{"voices", {noise(.06f, {{"type", "bandpass"}, {"freq", 650}, {"q", 2}}, .6f), {{"type", "sine"}, {"freq", {200, 120}}, {"length", .06}, {"volume", .25}}}}});
  mk("hurt", {{"voices", {{{"type", "sawtooth"}, {"freq", {420, 170}}, {"length", .22}, {"volume", .35}, {"filter", {{"type", "lowpass"}, {"freq", 1500}}}, {"gain", {{"attack", .005}, {"decay", .2}, {"sustain", 0}}}}}}});
  mk("eat", {{"voices", {noise(.12f, {{"type", "bandpass"}, {"freq", 900}, {"q", 2}}, .7f), json{{"type", "noise"}, {"start", .15}, {"length", .1}, {"volume", .6}, {"filter", {{"type", "bandpass"}, {"freq", 700}, {"q", 2}}}, {"gain", {{"attack", .002}, {"decay", .1}, {"sustain", 0}}}}}}});
  mk("splash", {{"voices", {noise(.4f, {{"type", "lowpass"}, {"freq", {2600, 300}}}, .7f)}}});
  mk("land", {{"voices", {noise(.16f, {{"type", "lowpass"}, {"freq", 320}}, .9f)}}});
  mk("siren", {{"voices", {{{"type", "sawtooth"}, {"freq", {380, 880}}, {"length", 1.4}, {"volume", .16}, {"filter", {{"type", "lowpass"}, {"freq", 2400}}}, {"gain", {{"attack", .05}, {"decay", 1.4}, {"sustain", .8}, {"release", .05}}}},
                           {{"type", "sawtooth"}, {"start", 1.4}, {"freq", {880, 380}}, {"length", 1.4}, {"volume", .16}, {"filter", {{"type", "lowpass"}, {"freq", 2400}}}, {"gain", {{"attack", .05}, {"decay", 1.4}, {"sustain", .8}, {"release", .05}}}}}}});
  mk("nuke", {{"voices", {noise(6.f, {{"type", "lowpass"}, {"freq", 90}, {"q", .5}}, 1.f), noise(3.f, {{"type", "lowpass"}, {"freq", 200}, {"q", .6}}, .6f)}}});
  mk("rotor", {{"voices", {noise(.07f, {{"type", "lowpass"}, {"freq", 110}, {"q", 1}}, 1.f)}}});
  mk("radio", {{"voices", {noise(.08f, {{"type", "bandpass"}, {"freq", 1800}, {"q", 6}}, .4f), json{{"type", "noise"}, {"start", .08}, {"length", .25}, {"volume", .25}, {"filter", {{"type", "bandpass"}, {"freq", 900}, {"q", 2}}}, {"gain", {{"attack", .002}, {"decay", .25}, {"sustain", 0}}}}}}});
  mk("baa", {{"voices", {{{"type", "sawtooth"}, {"freq", {330, 260}}, {"length", .55}, {"volume", .22}, {"vibrato", {{"rate", 7}, {"depth", 18}}}, {"filter", {{"type", "lowpass"}, {"freq", 1800}}}, {"gain", {{"attack", .04}, {"decay", .5}, {"sustain", 0}}}}}}});
  mk("moo", {{"voices", {{{"type", "sawtooth"}, {"freq", {150, 108}}, {"length", .95}, {"volume", .28}, {"filter", {{"type", "lowpass"}, {"freq", 700}}}, {"gain", {{"attack", .08}, {"decay", .85}, {"sustain", 0}}}}}}});
  mk("cluck", {{"voices", {{{"type", "square"}, {"freq", {950, 620}}, {"length", .06}, {"volume", .12}}, {{"type", "square"}, {"start", .1}, {"freq", {900, 600}}, {"length", .06}, {"volume", .1}}}}});
  mk("groan", {{"voices", {{{"type", "sawtooth"}, {"freq", {115, 78}}, {"length", 1.1}, {"volume", .3}, {"vibrato", {{"rate", 4}, {"depth", 30}}}, {"filter", {{"type", "lowpass"}, {"freq", 520}}}, {"gain", {{"attack", .15}, {"decay", .9}, {"sustain", 0}}}}}}});
  mk("hitmob", {{"voices", {noise(.12f, {{"type", "lowpass"}, {"freq", 1300}}, .6f), {{"type", "sine"}, {"freq", {110, 60}}, {"length", .12}, {"volume", .4}}}}});
  mk("trophy", {{"voices", {{{"type", "sine"}, {"freq", 880}, {"length", .14}, {"volume", .3}}, {{"type", "sine"}, {"start", .12}, {"freq", 1175}, {"length", .14}, {"volume", .3}}, {{"type", "sine"}, {"start", .24}, {"freq", 1568}, {"length", .3}, {"volume", .32}}}}});
  mk("engine", {{"voices", {{{"type", "sawtooth"}, {"freq", 62}, {"length", 2.0}, {"volume", .5}, {"filter", {{"type", "lowpass"}, {"freq", 420}}}}, {{"type", "square"}, {"freq", 31}, {"length", 2.0}, {"volume", .25}, {"filter", {{"type", "lowpass"}, {"freq", 300}}}}}}});
  mk("bump", {{"voices", {noise(.25f, {{"type", "lowpass"}, {"freq", 500}}, 1.f), {{"type", "sine"}, {"freq", {90, 40}}, {"length", .2}, {"volume", .6}}}}});
  mk("break", {{"voices", {noise(.2f, {{"type", "lowpass"}, {"freq", {3200, 400}}}, .8f), {{"type", "sine"}, {"freq", {160, 70}}, {"length", .12}, {"volume", .3}}}}});
  mk("place", {{"voices", {noise(.07f, {{"type", "bandpass"}, {"freq", 900}, {"q", 1.5}}, .7f), {{"type", "sine"}, {"freq", {140, 90}}, {"length", .07}, {"volume", .3}}}}});
  mk("punch", {{"voices", {noise(.07f, {{"type", "lowpass"}, {"freq", 700}}, .6f)}}});
  auto gun = [&](const char* n, float len, float f0, float f1, float vol, float boom, float echo) {
    json d = {{"voices", {noise(len, {{"type", "lowpass"}, {"freq", {f0, f1}}}, vol), {{"type", "sine"}, {"freq", {boom, 40}}, {"length", len * .7f}, {"volume", vol * .8f}, {"gain", {{"attack", .001}, {"decay", len * .7f}, {"sustain", 0}}}}}}};
    if (echo > 0) d["echo"] = {{"time", echo}, {"feedback", .3}, {"mix", .3}};
    mk(n, d); };
  gun("gun_p", .18f, 6000, 800, .8f, 170, 0); gun("gun_m", .3f, 5000, 500, 1.f, 120, .12f); gun("gun_r", .22f, 7500, 900, .85f, 150, .09f);
  gun("gun_R", .32f, 7000, 600, 1.f, 120, .13f); gun("gun_S", .55f, 8000, 400, 1.f, 90, .22f); gun("gun_g", .36f, 5000, 350, 1.f, 100, .1f);
  mk("gun_L", {{"voices", {noise(.7f, {{"type", "bandpass"}, {"freq", {500, 2400}}, {"q", .8}}, .9f, json{{"attack", .01}, {"decay", .65}, {"sustain", 0}}), {{"type", "sine"}, {"freq", {90, 45}}, {"length", .3}, {"volume", .7}}}}});
  mk("swing", {{"voices", {noise(.3f, {{"type", "bandpass"}, {"freq", {600, 2600}}, {"q", .7}}, .6f, json{{"attack", .08}, {"decay", .22}, {"sustain", 0}})}}});
  mk("flame", {{"voices", {noise(.3f, {{"type", "lowpass"}, {"freq", 700}}, .8f, json{{"attack", .02}, {"decay", .28}, {"sustain", 0}}), noise(.2f, {{"type", "bandpass"}, {"freq", 1600}, {"q", .6}}, .25f)}}});
  mk("bees", {{"voices", {{{"type", "sawtooth"}, {"freq", {210, 240}}, {"length", .5}, {"volume", .12}, {"vibrato", {{"rate", 30}, {"depth", 25}}}}, {{"type", "sawtooth"}, {"freq", {260, 230}}, {"length", .5}, {"volume", .1}, {"vibrato", {{"rate", 27}, {"depth", 20}}}}}}});
  mk("bow", {{"voices", {{{"type", "sine"}, {"freq", {250, 180}}, {"length", .3}, {"volume", .5}}, noise(.05f, {{"type", "lowpass"}, {"freq", 1800}}, .4f)}}});
  mk("xbow", {{"voices", {{{"type", "sine"}, {"freq", {170, 120}}, {"length", .3}, {"volume", .5}}, {{"type", "sine"}, {"freq", {90, 60}}, {"length", .15}, {"volume", .5}}, noise(.06f, {{"type", "lowpass"}, {"freq", 1500}}, .5f)}}});
  mk("creak", {{"voices", {{{"type", "sawtooth"}, {"freq", {120, 160}}, {"length", .5}, {"volume", .08}, {"filter", {{"type", "lowpass"}, {"freq", 400}}}}}}});
  gun("gun_T", .08f, 2200, 900, .5f, 300, 0); gun("gun_b", .2f, 1800, 600, .5f, 180, 0); gun("gun_F", .25f, 700, 300, .7f, 80, 0); gun("gun_M", .1f, 900, 400, .3f, 120, 0); gun("gun_X", .1f, 900, 400, .3f, 120, 0);
  mk("vhmm", {{"voices", {{{"type", "sawtooth"}, {"freq", {200, 172}}, {"length", .3}, {"volume", .22}, {"vibrato", {{"rate", 5}, {"depth", 6}}}, {"filter", {{"type", "lowpass"}, {"freq", 900}}}, {"gain", {{"attack", .03}, {"decay", .26}, {"sustain", 0}}}}}}});
  mk("vyes", {{"voices", {{{"type", "sawtooth"}, {"freq", {180, 235}}, {"length", .3}, {"volume", .22}, {"filter", {{"type", "lowpass"}, {"freq", 1000}}}, {"gain", {{"attack", .03}, {"decay", .26}, {"sustain", 0}}}}}}});
  mk("vno", {{"voices", {{{"type", "sawtooth"}, {"freq", {160, 115}}, {"length", .32}, {"volume", .22}, {"filter", {{"type", "lowpass"}, {"freq", 800}}}, {"gain", {{"attack", .03}, {"decay", .28}, {"sustain", 0}}}}}}});
  mk("roar", {{"voices", {{{"type", "sawtooth"}, {"freq", {75, 40}}, {"length", 2.0}, {"volume", .5}, {"vibrato", {{"rate", 6}, {"depth", 8}}}, {"filter", {{"type", "lowpass"}, {"freq", 700}}}, {"gain", {{"attack", .08}, {"decay", 1.9}, {"sustain", 0}}}},
    {{"type", "sawtooth"}, {"freq", {98, 48}}, {"length", 2.0}, {"volume", .4}, {"vibrato", {{"rate", 7}, {"depth", 8}}}, {"filter", {{"type", "lowpass"}, {"freq", 900}}}, {"gain", {{"attack", .1}, {"decay", 1.8}, {"sustain", 0}}}},
    {{"type", "brown"}, {"length", 2.0}, {"volume", .5}, {"filter", {{"type", "lowpass"}, {"freq", {700, 160}}}}, {"gain", {{"attack", .1}, {"decay", 1.9}, {"sustain", 0}}}}}}});
  mk("click", {{"voices", {{{"type", "square"}, {"freq", 2200}, {"length", .012}, {"volume", .25}}}}});
  mk("reload", {{"voices", {{{"type", "square"}, {"freq", {700, 1100}}, {"length", .035}, {"volume", .18}}, json{{"type", "noise"}, {"start", .22}, {"length", .05}, {"volume", .5}, {"filter", {{"type", "bandpass"}, {"freq", 2500}, {"q", 3}}}, {"gain", {{"attack", .001}, {"decay", .05}, {"sustain", 0}}}}, {{"type", "square"}, {"start", .4}, {"freq", {1400, 900}}, {"length", .03}, {"volume", .2}}}}});
  mk("boom", {{"voices", {noise(1.7f, {{"type", "lowpass"}, {"freq", {1900, 110}}}, 1.f, json{{"attack", .002}, {"decay", 1.6}, {"sustain", 0}}), {{"type", "sine"}, {"freq", {70, 30}}, {"length", 1.3}, {"volume", 1.}, {"gain", {{"attack", .002}, {"decay", 1.2}, {"sustain", 0}}}}}}, {"echo", {{"time", .25}, {"feedback", .35}, {"mix", .35}}}});
  mk("thunder", {{"voices", {{{"type", "brown"}, {"length", 3.2}, {"volume", 1.}, {"filter", {{"type", "lowpass"}, {"freq", {1000, 90}}}}, {"gain", {{"attack", .05}, {"decay", 3.0}, {"sustain", 0}}}}}}});
  mk("horn", {{"voices", {{{"type", "sawtooth"}, {"freq", 392}, {"length", 1.0}, {"volume", .5}, {"filter", {{"type", "lowpass"}, {"freq", 2400}}}}, {{"type", "sawtooth"}, {"freq", 494}, {"length", 1.0}, {"volume", .5}, {"filter", {{"type", "lowpass"}, {"freq", 2400}}}}}}});
  mk("crank", {{"voices", {{{"type", "square"}, {"freq", 38}, {"length", .9}, {"volume", .5}, {"filter", {{"type", "lowpass"}, {"freq", 500}}}}, {{"type", "noise"}, {"length", .9}, {"volume", .25}, {"filter", {{"type", "bandpass"}, {"freq", 900}}}}}}});
  mk("estart", {{"voices", {{{"type", "sawtooth"}, {"freq", json::array({json::array({0, 70}), json::array({.45, 130})})}, {"length", .45}, {"volume", .6}, {"filter", {{"type", "lowpass"}, {"freq", 700}}}}}}});
  mk("rainloop", {{"voices", {{{"type", "pink"}, {"length", 3.0}, {"volume", .55}, {"filter", {{"type", "bandpass"}, {"freq", 1600}, {"q", .5}}}}}}});
  mk("windloop", {{"voices", {{{"type", "brown"}, {"length", 4.0}, {"volume", .5}, {"filter", {{"type", "lowpass"}, {"freq", 420}}}}}}});
  mk("fuse", {{"voices", {noise(.8f, {{"type", "highpass"}, {"freq", 3000}}, .35f, json{{"attack", .05}, {"decay", .7}, {"sustain", 0}})}}});
}
void Life::sound(const std::string& name, const glm::dvec3* at, float vol, float pitch) {
  if (name == "place") musicPlace(); if (!au_) return; json o = {{"volume", vol}, {"pitch", pitch}};
  if (at) { const glm::vec3 r = relA(*at); o["position"] = {{"x", r.x}, {"y", r.y}, {"z", r.z}}; o["minDistance"] = 2; o["maxDistance"] = 90; o["rolloff"] = 1; }
  au_->play(name, o);
}
void Life::step(int m, const glm::dvec3& p) {
  const char* s = "step_stone"; if (m == 1 || m == 2 || m == 17 || m == 18 || m == 20 || nameHas(m, "عشب") || nameHas(m, "تراب")) s = "step_grass";
  else if (m == 4 || nameHas(m, "رمل") || nameHas(m, "ثلج")) s = "step_sand"; else if (m == 5 || m == 7 || m == 26 || nameHas(m, "خشب") || nameHas(m, "ألواح")) s = "step_wood";
  std::uniform_real_distribution<float> R(.9f, 1.12f); sound(s, &p, .5f, R(rng_));
}

// ---------------------------------------------------------------- survival
void Life::hurt(float n, const std::string& w) {
  if (dead || n <= 0 || P.mode != Mode::Survival) return;
  n *= diffHurt() * ugcRule(4);   // the difficulty (and the players' mods)
  if (zr) { if (zrOver) return; if (zrPerk[0]) n *= .45f; zrLastHurt = zrClock_; }
  if (P.armorWorn) { float red = .25f; for (auto& a : craft::ARMOR) if (a.m == P.armorWorn) red = a.red; n *= 1 - red; } n *= 1 - .03f * lvMul(3);
  if (oh > 0) { const float t = std::min(oh, n); oh -= t; n -= t; }   // the syringe's extra health goes first
  if (!zr && w != "النزيف" && n >= 12 && !bleed && std::uniform_real_distribution<float>(0, 1)(rng_) < std::min(.75f, (n - 8) / 22)) { bleed = true; bleedT = 20; P.say("تنزف! دمك ينقص شوي شوي: استخدم باندج (يتسوى من 10 فايبر بـ L)"); sound("hurt", nullptr, .5f, .6f); }
  hp -= n; hurtFlash = std::min(1.f, hurtFlash + .35f + n / 40); sound("hurt", nullptr, .7f);
  if (hp <= 0 && zr && zrDie()) return;
  if (zr) bleed = false;
  if (hp <= 0) { hp = 0; dead = true; why = w; stat("deaths"); graveOnDeath(); lie_.on = false; deadT = 0; bleed = false; oh = 0; inf = 0; infE = 0; adsHeld_ = false; trig_ = false; }
}
void Life::land(float vy) {
  if (vy < -7) sound("land", &io_.pos, std::min(1.f, -vy / 20));
  if (vy < -14.5f && !io_.inWater && rollAbs > 0) hurt((-vy - 14.5f) * 6.5f * rollAbs, "السقوط");
  rollAbs = 1;
}
void Life::respawned() { sta = 100; pee = poo = 0; tired = false; lie_.on = false;
  if (hasBed) { const Block* b = W.blockAt(bed.x, bed.y, bed.z); if (b && (b->m == ids::BED || b->m == 712)) { exitTo_ = glm::dvec3((b->x + b->s / 2.0) * C, (b->y + (b->sy ? b->sy : b->s)) * C + .02, (b->z + b->s / 2.0) * C); exitAsk_ = true; } else { hasBed = false; P.say("سريرك انكسر، رجعت لنقطة البداية"); } }
  bleed = false; oh = 0; hp = 100; food = water = 100; air = 10; dead = false; why.clear(); hurtFlash = 0; respawnAsked = false; reload_ = 0; if (zr) zrStart(); }

// ---------------------------------------------------------------- the sky for this moment
Life::Sky Life::sky(bool cloudsOn) const {
  Sky s; const double a = 2 * PI * (tod - 0.25); const glm::vec3 sun = glm::normalize(glm::vec3((float)std::cos(a) * .9f, (float)std::sin(a), .35f));
  const float day = (float)sstep(-.12, .2, sun.y), dark = mixDark, dusk = (float)(std::exp(-std::pow(sun.y / .2, 2.0)) * sstep(-.3, 0, sun.y));
  const glm::vec3 noon(0xc4 / 255.f, 0xe4 / 255.f, 0xf1 / 255.f), duskC(.98f, .6f, .38f), night(.025f, .035f, .075f);
  glm::vec3 sk = glm::mix(night, noon, day); sk = glm::mix(sk, duskC, dusk * .55f);
  const float lum = sk.r * .3f + sk.g * .59f + sk.b * .11f; sk = glm::mix(sk, glm::vec3(lum * .95f), dark * .75f); sk *= 1 - dark * .35f;
  if (flash > 0) sk = glm::mix(sk, glm::vec3(.9f, .92f, 1.f), std::min(1.f, flash));
  s.sky = sk; s.fog = sk;
  if (sun.y > -.06f) { s.sunDir = sun; s.sunCol = glm::mix(glm::vec3(1.f, .58f, .32f), glm::vec3(1.f, .96f, .88f), (float)sstep(0, .35, sun.y)); s.sunI = 2.4f * std::max(.05f, day) * (1 - .62f * dark); }
  else { s.sunDir = -sun; s.sunCol = glm::vec3(.55f, .66f, .95f); s.sunI = .34f * (1 - .5f * dark); }
  s.daylight = std::max(.06f, day * (1 - .55f * dark)); s.stars = (1 - day) * (1 - mixCl * .9f);
  s.clouds = cloudsOn ? mixCl * .55f + .05f : 0.f; s.fogMul = 1.f / std::max(.2f, mixFog);
  if (W.world().cfg().genv == G_DRAGON) {   // the dragon's land: a red, ashen sky, always the end of the day, thick red haze
    const glm::vec3 hor(.42f, .12f, .055f); s.sky = hor; s.fog = hor; s.sunDir = glm::normalize(glm::vec3(.9f, .16f, .35f)); s.sunCol = glm::vec3(1.f, .42f, .22f); s.sunI = 1.3f; s.daylight = .55f; s.stars = 0; s.clouds = cloudsOn ? .3f : 0.f; s.fogMul = 3.2f; }
  return s;
}

// ---------------------------------------------------------------- weather
void Life::weatherTick(double dt, const LifeIO& io) {
  wxT -= dt; std::uniform_real_distribution<double> R(0, 1);
  if (wxT <= 0) { const double r = R(rng_); wx = r < .45 ? 0 : r < .7 ? 1 : r < .88 ? 2 : r < .94 ? 3 : 4; wxT = 240 + R(rng_) * 480; }
  const WxDef& d = WX[wx]; const float k = (float)std::min(1.0, dt * .08);
  mixCl += (d.cl - mixCl) * k; mixDark += (d.dark - mixDark) * k; mixRain += (d.rain - mixRain) * k; mixFog += (d.fog - mixFog) * k;
  { const Clim& c = W.world().climate(io.pos.x, io.pos.z); snowHere = c.T < -.12; if (c.T > .62 && c.H < .2) mixRain *= 1 - k; }   // deserts stay dry
  flash = std::max(0.f, flash - (float)dt * 3);
  if (d.storm) { boltT -= dt; if (boltT <= 0) { boltT = 5 + R(rng_) * 14; flash = 1.2f; glm::dvec3 p = io.pos + glm::dvec3((R(rng_) - .5) * 300, 40, (R(rng_) - .5) * 300); const float dist = (float)glm::length(p - io.pos);
      if (au_) au_->play("thunder", json{{"volume", std::max(.25f, 1 - dist / 260)}, {"delay", dist / 340.f}, {"pitch", .85 + R(rng_) * .3}}); } }
  // the rain's and the wind's loops follow how hard it rains (and if you're under a roof)
  if (au_) { const float under = roofAt(io.eye.x, io.eye.z) > io.eye.y + .3 ? .35f : 1.f; const float rv = (snowHere ? .0f : std::min(1.f, mixRain)) * .5f * under, wv = std::min(1.f, mixDark * 1.2f) * .25f;
    if (rv > .01f && !rainH_) rainH_ = au_->play("rainloop", json{{"loop", true}, {"volume", 0}}); if (rainH_) { if (rv <= .01f) { au_->stop(rainH_, .5f); rainH_ = 0; } else au_->set(rainH_, json{{"volume", rv}}); }
    if (wv > .01f && !windH_) windH_ = au_->play("windloop", json{{"loop", true}, {"volume", 0}}); if (windH_) { if (wv <= .01f) { au_->stop(windH_, .5f); windH_ = 0; } else au_->set(windH_, json{{"volume", wv}}); } }
}
// the tops of what's built or grown over the 1 m columns around you (rain and snow stop there). Made again only when you
// move 4 m or every 1.5 s: it used to be made again for nearly every rain drop (each drop far from the last one asked),
// 841 columns × hundreds of drops a frame — rain made the game stutter.
void Life::roofUpdate(const glm::dvec3& eye) {
  const int cx = (int)std::floor(eye.x), cz = (int)std::floor(eye.z), R = 20, N = 2 * R + 1;
  if (!(std::abs(cx - roofX_) > 4 || std::abs(cz - roofZ_) > 4 || roofT_ > 1.5 || roof_.empty())) return;
  roofX_ = cx; roofZ_ = cz; roofT_ = 0; roof_.assign(N * N, -100000);
  for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) { const int gx = (int)std::floor((roofX_ - R + i + .5) / C), gz = (int)std::floor((roofZ_ - R + j + .5) / C); if (!W.chunkAt(gx, gz)) continue; roof_[j * N + i] = W.topSolid(gx, gz); } }
float Life::roofAt(double x, double z) {
  const int R = 20, N = 2 * R + 1; if (roof_.empty()) return -1e9f; const int i = (int)std::floor(x) - (roofX_ - R), j = (int)std::floor(z) - (roofZ_ - R);
  if (i < 0 || j < 0 || i >= N || j >= N) return -1e9f; const int v = roof_[j * N + i]; return v <= -100000 ? -1e9f : (float)(v * C);
}

// ---------------------------------------------------------------- the frame
void Life::tick(double dt, LifeIO& io, bool survival) {
  const bool wasGround = io_.ground; const double prevVy = io_.vel.y; io_ = io;
  if (zrPending) { zrPending = false; zrStart(); }
  liftTick(dt, io); cropTick(dt, io); gunPlusTick(dt);
  tod += dt / (DAY_LEN * ugcRule(5)); if (tod >= 1) { tod -= 1; day++; }
  roofT_ += dt; roofUpdate(io.eye); weatherTick(dt, io);
  if (au_) au_->update(relA(io.eye), io.fwd, nullptr);
  musicTick(dt, io); shopTick(dt, survival); modsTick(dt); engModTick(dt); microTick(dt); arrowTick(dt, io); clClock_ += dt;
  hurtFlash = std::max(0.f, hurtFlash - (float)dt * 1.6f);
  // the body's needs (survival)
  if (survival && !dead) {
    const float k = io.sprint ? 2.2f : io.moving ? 1.3f : 1.f;
    food = std::max(0.f, food - (float)dt * .09f * k * ugcRule(3) * (1 - .05f * lvMul(1))); water = std::max(0.f, water - (float)dt * .14f * k * ugcRule(3) * (1 - .05f * lvMul(4)));
    if (hpBoostT > 0) { hpBoostT -= (float)dt; if (hpBoostT <= 0) { hpBoostM = 100; if (hp > 100) hp = 100; P.say("انتهى مفعول زيادة الصحة"); } }
    if (inf > 0 && turnT <= 0) { inf = std::min(100.f, inf + (float)dt / 60); if (inf >= 100) { infE += (float)dt; if (infE >= 10 + 10 * lvMul(6)) infTurn(); } else infE = 0; }
    if (bleed) { hurt((float)dt * .55f, "النزيف"); bleedT -= (float)dt; if (bleedT <= 0) { bleedT = 20; P.say("تنزف! استخدم باندج"); } }   // the original's rates
    if (food <= 0 || water <= 0) hurt((float)dt * 1.2f, water <= 0 ? "العطش" : "الجوع");
    else if (food > 60 && water > 60 && hp < hpMax()) hp = std::min(hpMax(), hp + (float)dt * .6f);
    bodyTick(dt, io);
    if (io.headWater) { air -= (float)dt; if (air < 0) hurt((float)dt * 8, "الغرق"); } else air = std::min(10.f, air + (float)dt * 4);
    if (!wasGround && io.ground && !io.fly) land((float)prevVy);
  } else if (!survival) { hp = 100; food = water = 100; air = 10; dead = false; }
  if (!wasGround && io.ground && !io.fly && !survival && prevVy < -7) sound("land", &io.pos, .6f);
  if (io.inWater && !wasWater_ && prevVy < -3) sound("splash", &io.pos, std::min(1.f, (float)-prevVy / 10)); wasWater_ = io.inWater;
  walkPh_ += (float)(io.ground && io.moving ? std::hypot(io.vel.x, io.vel.z) * dt * 2.2 : 0); if (!io.moving) walkPh_ *= (float)std::pow(.02, dt);
  // footsteps
  if (io.ground && !io.fly && io.moving) { stepD_ += std::hypot(io.vel.x, io.vel.z) * dt; if (stepD_ > (io.sprint ? .75 : .6)) { stepD_ = 0;
      const Block* b = W.blockAt((int)std::floor(io.pos.x / C), (int)std::floor((io.pos.y - .05) / C), (int)std::floor(io.pos.z / C)); if (b) step(b->m, io.pos); } }
  // the trophies' counters
  statT_ += dt; if (statT_ >= 1) { stat("t", statT_); statT_ = 0; }
  if (io.inWater && !driving()) stat("swim", dt);
  if (io.ground && io.moving && !driving()) stat("dWalk", std::hypot(io.vel.x, io.vel.z) * dt);
  statMax("hiY", io.pos.y); statMax("deepY", -io.pos.y);
  if (survival && !dead) { if (lastTod_ >= 0 && lastTod_ < .25 && tod >= .25 && troNight_) { stat("nights"); troNight_ = false; } if (tod > .8 || tod < .2) troNight_ = true; } lastTod_ = tod;
  troChk_ -= dt; if (troChk_ <= 0) { troChk_ = 1; int have = 0;
    for (int i = 0; i < NTROPHIES; i++) { const TrophyDef& t = TROPHIES[i]; if (g_have.count(t.id)) { have++; continue; }
      if (troValue(t) >= t.target) { g_have[t.id] = (long long)std::time(nullptr); g_troDirty = true; have++; troCards_.push_back({i, 0}); sound("trophy", nullptr, .8f); } }
    if (have >= NTROPHIES && !g_have.count("platinum")) { g_have["platinum"] = (long long)std::time(nullptr); g_troDirty = true; troCards_.push_back({-1, 0}); sound("trophy", nullptr, 1.f, .8f); } }
  troSave_ -= dt; if (troSave_ <= 0) { troSave_ = 30; trophiesSave(); }
  sirenT_ -= dt; for (size_t i = 0; i < buttons_.size();) { const bool was = buttons_[i].second > 0; buttons_[i].second -= dt; if (was && buttons_[i].second <= 0) { buttons_.erase(buttons_.begin() + i); powerT_ = 0; } else i++; }
  powerT_ -= dt; if (powerT_ <= 0) { powerT_ = .25; powerTick(); } elTick(dt); injTick(dt);
  for (auto& tc : troCards_) tc.t += (float)dt; while (!troCards_.empty() && troCards_.front().t > 4.5f) { troCards_.erase(troCards_.begin()); if (!troCards_.empty()) troCards_.front().t = std::min(troCards_.front().t, 0.f); }
  // the cars: the one you drive follows W/S/A/D, the others roll to a stop
  for (int i = 0; i < (int)cars.size(); i++) if (W.chunkAt((int)std::floor(cars[i].p.x / C), (int)std::floor(cars[i].p.z / C))) carTick(cars[i], dt, i == drivingCar && !dead);
  for (int i = (int)cars.size() - 1; i >= 0; i--) if (cars[i].hp <= 0) carBreak(i);   // a wreck breaks into its parts
  if (inCar()) { Car& c = cars[drivingCar]; const double eyeH = c.eyeH, sx = c.sx, sz = c.sz, cy = std::cos(c.yaw), sy = std::sin(c.yaw);
    io.pos = glm::dvec3(c.p.x + cy * sx + sy * sz, c.p.y + eyeH - 1.62 + c.so - sz * std::sin(c.pit) + sx * std::sin(c.rol), c.p.z - sy * sx + cy * sz);   // the seat rides on the springs io.vel = glm::dvec3(0); io.ground = true; stat("dVeh", std::fabs(c.sp) * dt);
    if (enterYaw_) { io.yaw = c.yaw; enterYaw_ = false; }
    if (au_) { if (!engH_) engH_ = au_->play("engine", json{{"loop", true}, {"volume", .0}}); if (engH_) au_->set(engH_, json{{"volume", .22 + std::min(.3, std::fabs(c.sp) / 120)}, {"pitch", .6 + std::fabs(c.sp) / 30}}); } }
  else if (engH_ && au_ && !inTrain()) { au_->stop(engH_, .3f); engH_ = 0; }
  trainTick(dt, io);
  seaTick(dt, io);
  villTick(dt, io);
  dgTick(dt, io);
  grlTick(io);
  sgTravelTick(io);
  if (dead) { deadT += (float)dt; if (driving()) { drivingCar = -1; drivingTrain = -1; } return; }
  // the gun
  const WeaponDef* wd = weapon(); held = wd ? wd->name : "";
  if (wd && wd->m != gunM_) { gunM_ = wd->m; reload_ = 0; burst_ = 0; fireMode_ = wd->mode; auto& g = gunOf(wd); if (g.mag < 0) g.mag = P.mode == Mode::Creative ? gunCap(wd, g) : 0; }
  if (!wd) { gunM_ = 0; reload_ = 0; adsHeld_ = false; }
  { const int hh = P.inv.hot[P.inv.sel]; if (hh != heldTip_) { heldTip_ = hh;
      if (hh == 141) P.say("جهاز لاسلكي · القناة " + std::to_string((int)std::max(1.0, statValue("vch"))) + " · اضغط Y وتكلم، و R تغيّر القناة");
      else if (hh == 142) { int n = 0; for (int k : injS) if (k) n++; P.say(std::string("جهاز الحقن · ") + (n ? std::to_string(n) + " مصل" : "فاضي") + " · " + (injH == 1 ? "الرأس جاهز" : injH == 2 ? "الرأس مكسور" : "بدون رأس") + " · زر يمين يحقن · H للتعبئة"); } } }
  cd_ = std::max(0.f, cd_ - (float)dt); bloom_ = std::max(0.f, bloom_ - (float)dt * 1.8f); flashT_ = std::max(0.f, flashT_ - (float)dt); hitT_ = std::max(0.f, hitT_ - (float)dt);
  ads_ += ((adsHeld_ && wd && reload_ <= 0 && !smOpen ? 1.f : 0.f) - ads_) * std::min(1.f, (float)dt * 12 * (wd ? gstat(wd, gunOf(wd)).adsSpd : 1.f));
  if (wd && reload_ > 0) { reload_ -= (float)dt; if (reload_ <= 0) { auto& g = guns_[wd->m]; const int ammo = wd->ammo[std::clamp(g.loaded, 0, std::max(0, wd->nAmmo - 1))];
      if (wd->flags & 8) { if (P.mode == Mode::Survival) { if (P.inv.count(ammo) > 0) { P.inv.take(ammo, 1); P.give(400, 1); g.mag = gunCap(wd, g); } } else g.mag = gunCap(wd, g); reload_ = 0; }
      else { const int need = wd->shell ? 1 : gunCap(wd, g) - g.mag, have = P.mode == Mode::Creative ? need : std::min(need, P.inv.count(ammo));
      if (have > 0) { if (P.mode == Mode::Survival) P.inv.take(ammo, have); g.mag += have; }
      if (wd->shell && g.mag < gunCap(wd, g) && (P.mode == Mode::Creative || P.inv.count(ammo) > 0)) { reload_ = reloadT0_ = wd->reload * gstat(wd, g).rel * (zr && zrPerk[1] ? .5f : 1.f); sound("reload", nullptr, .4f, 1.4f); } else reload_ = 0; } } }
  arsenalTick(dt, io);
  if (wd && trig_ && io.locked) { if (fireMode_ == 1) fire(io); else if (fireMode_ == 2 && burst_ > 0 && cd_ <= 0) { fire(io); burst_--; } }
  if (kick_ > 0) { const float k = std::min(kick_, (float)dt * 12 * std::max(.02f, kick_ * 6)); io.pitch = std::min(1.55, io.pitch + k); kick_ -= k; }
  // rockets, booms, tracers
  for (size_t i = 0; i < rockets_.size();) { Rocket& r = rockets_[i]; r.t += (float)dt; const glm::dvec3 d = r.v * dt; const double len = glm::length(d); bool hit = false; glm::dvec3 at = r.p + d;
    if (len > 0) { const glm::dvec3 dn = d / len; double tm = 0; const int mi = hitMob(r.p, dn, len, tm); const double tb = rayBlock(r.p, dn, len);
      if (mi >= 0 && tm < tb) { hit = true; at = r.p + dn * tm; } else if (tb < len) { hit = true; at = r.p + dn * std::max(0.0, tb - .05); }
      if (r.enemy && glm::length(at - (io.pos + glm::dvec3(0, .9, 0))) < 1.0) hit = true; }
    r.p = at; r.v.y -= r.grav * dt; if (r.t > 8) hit = true;
    if (!hit && r.tgt >= 0 && r.tgt < (int)mobs.size() && mobs[r.tgt].hp > 0 && r.t > .2f) { const double sp = glm::length(r.v); const glm::dvec3 want = glm::normalize(mobs[r.tgt].p + glm::dvec3(0, .9, 0) - r.p) * sp; r.v += (want - r.v) * std::min(1.0, dt * 3.5); }   // homing
    if (hit) { explode(r.p, r.ex, !r.enemy); rockets_.erase(rockets_.begin() + i); } else i++; }
  for (size_t i = 0; i < booms_.size();) { booms_[i].t += (float)dt; if (booms_[i].t > booms_[i].life) booms_.erase(booms_.begin() + i); else i++; }
  for (size_t i = 0; i < tracers_.size();) { tracers_[i].t -= (float)dt; if (tracers_[i].t <= 0) tracers_.erase(tracers_.begin() + i); else i++; }
  for (size_t i = 0; i < impacts_.size();) { impacts_[i].t -= (float)dt; if (impacts_[i].t <= 0) impacts_.erase(impacts_.begin() + i); else i++; }
  shake_ = std::max(0.f, shake_ - (float)dt);
  // the creatures: they come by themselves around the player (animals on grass; at night, or always in survival's dark, the hostile ones)
  spawnT_ -= dt;
  cityTick(dt);
  nestTick(dt, io);
  { static double tt = 0; tt += dt; if (tt > 2) { tt = 0;   // your old characters walk the world: they come back when you're near
      for (int i = 0; i < (int)turned_.size(); i++) { bool here = false; for (auto& m : mobs) if (m.turned == i) { turned_[i].p = m.p; here = true; }
        if (!here && glm::length(turned_[i].p - io.pos) < 48 && W.chunkAt((int)std::floor(turned_[i].p.x / C), (int)std::floor(turned_[i].p.z / C))) { spawn(MK_WALKER, turned_[i].p); Mob& z = mobs.back(); z.turned = i; z.zl = turned_[i].lv; z.hp = z.maxHp = MD[MK_WALKER].hp * (1 + .45f * (z.zl - 1)); } } } }
  infFlash = std::max(0.f, infFlash - (float)dt * 2.5f); if (turnT > 0) { turnT -= (float)dt; }
  for (auto& f : falls_) f.t += (float)dt; falls_.erase(std::remove_if(falls_.begin(), falls_.end(), [](const Fall& f) { return f.t > 2.2f; }), falls_.end());
  P.mineMul = mineMul();
  if (stResume_ && io.ground) { stResume_ = false; stBegin(); }   // a story world loaded: its step starts again (a scene plays again)
  for (auto& r : remotes) { const glm::dvec3 d = r.tp - r.p; if (glm::length(d) > 8) r.p = r.tp; else r.p += d * std::min(1.0, dt * 12); r.ph += (float)(std::hypot(d.x, d.z) * std::min(1.0, dt * 12) * 3.2);
    r.yaw += std::remainder(r.tyaw - r.yaw, 2 * PI) * std::min(1.0, dt * 14); }
  for (auto& c : chat) c.t -= (float)dt; while (!chat.empty() && chat.front().t <= 0 && !chatOpen) chat.erase(chat.begin());
  storyTick(dt, io); if (stRestoreLook_) { stRestoreLook_ = false; io.yaw = stSaveYaw; io.pitch = stSavePitch; }
  if (W.world().cfg().genv == G_DRAGON) tod = .73;   // the dragon's land: always the end of the day
  if (zr) zrTick(dt, io);
  else if (spawnT_ <= 0 && W.world().cfg().genv != G_DRAGON) { spawnT_ = 1 / diffSpawn();
    int passive = 0, hostile = 0; for (auto& m : mobs) (MD[m.kind].hostile ? hostile : passive)++;
    std::uniform_real_distribution<double> R(0, 1); const double a = R(rng_) * 2 * PI, r = 24 + R(rng_) * 40; const double x = io.pos.x + std::cos(a) * r, z = io.pos.z + std::sin(a) * r;
    const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C);
    if (W.chunkAt(gx, gz)) { const int top = W.topSolid(gx, gz); const Block* b = W.blockAt(gx, top - 1, gz); const double gy = top * C;
      const bool water = W.waterAt(gx, top, gz), night = std::sin(2 * PI * (tod - 0.25)) < -.05;
      if (b && !water && night && survival) for (size_t q = 0; q < inventions().mobs.size(); q++) { const int want = inventions().mobs[q].night; if (want <= 0) continue; int have = 0; for (auto& mm : mobs) if (mm.inv == (int)q) have++;
          if (have < want && R(rng_) < .35) { invSpawn((int)q, glm::dvec3(x, gy, z)); break; } }
      if (b && !water) {
        if (passive < 12 && (b->m == 1 || b->m == 17) && R(rng_) < .5) { static const int K[5] = {MK_SHEEP, MK_SHEEP, MK_COW, MK_COW, MK_CHICKEN}; const int k = K[(int)(R(rng_) * 5) % 5];
          const int n = 1 + (int)(R(rng_) * 3); for (int q = 0; q < n; q++) spawn(k, glm::dvec3(x + (R(rng_) - .5) * 4, gy, z + (R(rng_) - .5) * 4)); }
        else if (survival && hostile < (int)(10 * diffSpawn()) && !(stOn && stCh % 5 < 2)) { const double rr = R(rng_);   // the story's first two chapters: no zombies yet
          if (night && rr < .55) { const double q = R(rng_); spawn(q < .48 ? MK_WALKER : q < .62 ? MK_RUNNER : q < .72 ? MK_CRAWLER : q < .80 ? MK_BOOMER : q < .86 ? MK_BRUTE : q < .96 ? MK_ARCHER : MK_JINN, glm::dvec3(x, gy, z)); }
          else if (rr < (night ? .62 : .06)) spawn(R(rng_) < .8 ? MK_MERC : MK_HEAVY, glm::dvec3(x, gy, z)); } } } }
  for (auto& m : mobs) if (m.kind != MK_DRAGON && W.chunkAt((int)std::floor(m.p.x / C), (int)std::floor(m.p.z / C))) mobTick(m, dt, io, survival);
  if (Mob* dm = drgMob()) drgTick(*dm, dt, io);
  eggTick(dt);
  if (W.world().cfg().genv == G_DRAGON && !drgDead_ && !drgMob()) { const double x = W.world().cfg().spx, z = W.world().cfg().spz - 45; if (W.chunkAt((int)std::floor(x / C), (int)std::floor(z / C))) drgSpawn(glm::dvec3(x, 20, z), false, false); }   // it waits in the arena   // a creature whose ground isn't loaded waits
  for (size_t i = 0; i < mobs.size();) { Mob& m = mobs[i]; const double d = std::hypot(m.p.x - io.pos.x, m.p.z - io.pos.z);
    if (m.hp <= 0 || (!zr && m.kind != MK_DRAGON && (d > 140 || (MD[m.kind].hostile && !survival && d > 60)))) mobs.erase(mobs.begin() + i); else i++; }
  // drops, if the gun or a hit moved the player
  io_ = io;
}

// ---------------------------------------------------------------- creatures
void Life::spawn(int kind, const glm::dvec3& at) {
  if (kind < 0 || kind >= MK_N) return; Mob m; m.kind = kind; m.p = at; m.hp = m.maxHp = MD[kind].hp; std::uniform_real_distribution<double> R(0, 1);
  m.yaw = R(rng_) * 2 * PI; m.t = (float)(R(rng_) * 3); m.sayT = (float)(4 + R(rng_) * 12); m.female = R(rng_) < .5; m.tx = at.x; m.tz = at.z;
  m.mag = kind == MK_MERC ? 30 : kind == MK_HEAVY ? 100 : 0;
  if (isZombie(kind)) {   // its level: around the player's (60/25/10/4/1 % by distance from it)
    static const int ZW[5] = {60, 25, 10, 4, 1}; const int band = lvl < 20 ? 1 : lvl < 40 ? 2 : lvl < 60 ? 3 : lvl < 80 ? 4 : 5; int tot = 0, w[5]; for (int k = 0; k < 5; k++) { w[k] = ZW[std::abs(k + 1 - band)]; tot += w[k]; }
    int r = (int)(R(rng_) * tot); int L = 1; for (int k = 0; k < 5; k++) { r -= w[k]; if (r < 0) { L = k + 1; break; } }
    m.zl = L; m.hp = m.maxHp = MD[kind].hp * (1 + .45f * (L - 1)); m.zdm = 1 + .25f * (L - 1); m.zsp = 1 + .06f * (L - 1); m.zinf = 5 + 2.5f * (L - 1); }
  if (MD[kind].hostile && kind != MK_DRAGON) m.hp = m.maxHp = m.maxHp * diffHp();   // the difficulty
  for (int g = 0; g < 60 && mobHits(m.p.x, m.p.y, m.p.z, MD[kind].w * .5, MD[kind].h); g++) m.p.y += C;
  mobs.push_back(m);
}
bool Life::useEgg(int m, const glm::dvec3& at) {
  int k = -1;
  switch (m) { case 625: case 681: k = MK_SHEEP; break; case 626: k = MK_COW; break; case 627: k = MK_CHICKEN; break; case 629: case 683: k = MK_WALKER; break; case 634: case 688: k = MK_ARCHER; break; case 680: case 693: k = MK_JINN; break;
    case 630: case 684: k = MK_RUNNER; break; case 631: case 685: k = MK_CRAWLER; break; case 632: case 686: k = MK_BRUTE; break; case 633: case 687: k = MK_BOOMER; break;
    case 700: return eggUse(io_);
    case 628: case 682: vSpawn(at, -1); if (!mobs.empty()) mobs.back().female = m == 682; return true;
    case 676: case 689: k = MK_MERC; break; case 677: case 690: k = MK_HEAVY; break; default: break; }
  if (k < 0 && invIsEgg(m)) return invSpawn(m - INV_E0, at);
  if (k < 0) return false; spawn(k, at); if (!mobs.empty()) mobs.back().female = m >= 681; return true;
}
// one of the developer's creatures: the game's own body and way of fighting (its base), with the invented numbers
bool Life::invSpawn(int i, const glm::dvec3& at) {
  if (i < 0 || i >= (int)inventions().mobs.size()) return false; const InvMob& d = inventions().mobs[i]; const int k = std::clamp(d.base, 0, MK_N - 1); if (k == MK_DRAGON || k == MK_ALLY) return false;
  spawn(k, at); if (mobs.empty()) return false; Mob& m = mobs.back(); m.inv = i; m.hp = m.maxHp = std::max(1.f, d.hp); m.zdm = MD[k].dmg > 0 ? d.dmg / MD[k].dmg : 1; m.zsp = std::clamp(d.spd, .2f, 4.f); m.scale = std::clamp(d.scale, .3f, 4.f); return true; }
std::string Life::mobName(const Mob& m) const { return m.inv >= 0 && m.inv < (int)inventions().mobs.size() ? inventions().mobs[m.inv].name : std::string(MD[m.kind].n); }
bool Life::mobHits(double x, double y, double z, double hw, double h) const {
  const int a = (int)std::floor((x - hw) / C), b = (int)std::floor((x + hw - 1e-4) / C), c = (int)std::floor(y / C), d = (int)std::floor((y + h - 1e-4) / C), e = (int)std::floor((z - hw) / C), f = (int)std::floor((z + hw - 1e-4) / C);
  for (int yy = c; yy <= d; yy++) for (int zz = e; zz <= f; zz++) for (int xx = a; xx <= b; xx++) { if (!W.chunkAt(xx, zz)) return true; if (W.solidCell(xx, yy, zz)) return true; }
  return false;
}
void Life::mobTick(Mob& m, double dt, const LifeIO& io, bool survival) {
  const MobDef& D = MD[m.kind]; std::uniform_real_distribution<double> R(0, 1);
  m.t -= (float)dt; m.hurtT = std::max(0.f, m.hurtT - (float)dt); m.atk = std::max(0.f, m.atk - (float)dt); m.fireCd = std::max(0.f, m.fireCd - (float)dt); m.sayT -= (float)dt;
  if (m.rise > 0) {   // ZOMBIE ROUND: climbing out of the ground, turned toward you; then a scream
    m.rise -= (float)dt; const double k = std::clamp(1 - m.rise / 2.1, 0.0, 1.0), q = std::min(1.0, k / .72), up = q < .5 ? 2 * q * q : 1 - std::pow(-2 * q + 2, 2) / 2;
    m.p.y = m.riseY - 1.9 * (1 - up); m.vy = 0; m.yaw = std::atan2(-(io.pos.x - m.p.x), -(io.pos.z - m.p.z)); m.ph += (float)dt * 6; m.lastHp = m.hp;
    if (k < .72 && std::fmod(m.ph, .6f) < dt * 6) parts_.push_back({glm::dvec3(m.p.x, m.riseY + .08, m.p.z), glm::dvec3(std::sin(m.ph * 7) * 1.2, 1.5, std::cos(m.ph * 5) * 1.2), 0, .7f, 0x4a3020u, .16f, 2, 1, false, 6});
    if (m.rise <= 0) { m.rise = 0; m.p.y = m.riseY; zVoice(m, 1); } return; }
  if (zrHit(m)) return;
  if (m.kind == MK_JINN && std::sin(2 * PI * (tod - 0.25)) > .05) { jinnPuff(m); m.hp = 0; return; }   // the day takes the jinn
  if (isZombie(m.kind)) { if (m.hp < m.lastHp - .01f && m.hp > 0) zVoice(m, 3); m.lastHp = m.hp; }
  const glm::dvec3 me = io.pos; const double dx = me.x - m.p.x, dz = me.z - m.p.z, dist = std::hypot(dx, dz), dy = me.y - m.p.y;
  double spd = D.spd, want = m.yaw; bool walk = false;
  const bool armed = m.kind == MK_MERC || m.kind == MK_HEAVY;
  if (m.kind == MK_ALLY) {   // the story's cast: stays near you, shoots the hostile ones it sees
    m.hp = std::min(m.maxHp, m.hp + (float)dt * 4); int best = -1; double bd = 30;
    for (size_t i = 0; i < mobs.size(); i++) { const Mob& o = mobs[i]; if (!MD[o.kind].hostile || o.hp <= 0) continue; const double d2 = glm::length(o.p - m.p); if (d2 < bd) { bd = d2; best = (int)i; } }
    if (best >= 0) { Mob& t = mobs[best]; want = std::atan2(-(t.p.x - m.p.x), -(t.p.z - m.p.z));
      if (m.fireCd <= 0) { const glm::dvec3 eye = m.p + glm::dvec3(0, 1.55, 0), tg = t.p + glm::dvec3(0, MD[t.kind].h * .6, 0); const glm::dvec3 dd = tg - eye; const double L = glm::length(dd);
        if (rayBlock(eye, dd / L, L) >= L - .3) { m.fireCd = (float)(.25 + R(rng_) * .3); tracers_.push_back({eye + glm::dvec3(-std::sin(m.yaw) * .5, -.15, -std::cos(m.yaw) * .5), tg, .06f}); sound("gun_r", &eye, .7f, 1.05f);
          if (R(rng_) < .55) { t.hp -= 3; t.hurtT = .2f; if (t.hp <= 0) kill(t); } } } }
    if (dist > 4.5) { walk = true; spd = dist > 12 ? D.run : D.spd * 1.6; if (best < 0) want = std::atan2(-dx, -dz); else if (dist > 9) want = std::atan2(-dx, -dz); }
    if (dist > 60) { m.p = me + glm::dvec3(2, 1, 2); m.vy = 0; }   // left far behind: it catches up
  } else
  if (D.hostile && survival && !dead && m.stun <= 0 && (dist < D.see || zr)) {
    if (m.st != 3 && R(rng_) < .8 && m.stk != 1) zVoice(m, 1); m.st = 3; want = std::atan2(-dx, -dz);
    if (m.kind == MK_JINN && jinnAI(m, dt, io, want, walk)) { if (m.hp <= 0) return; }   // the jinn stalks (or blinks behind you)
    else if (m.kind == MK_ARCHER) archerAI(m, dt, io, dist, dy, walk, spd, want);
    else if (armed) {   // keep a fighting distance, shoot in bursts when it sees you
      const glm::dvec3 eye = m.p + glm::dvec3(0, D.h * .85, 0), tgt = io.eye - glm::dvec3(0, .3, 0); const glm::dvec3 dd = tgt - eye; const double L = glm::length(dd);
      const bool sees = rayBlock(eye, dd / L, L) >= L - .3;
      if (dist > 22 || !sees) { walk = true; spd = D.run * .7; } else if (dist < 8) { walk = true; spd = D.spd; want += PI; }
      if (sees && m.fireCd <= 0) {
        if (m.mag <= 0) { m.mag = m.kind == MK_MERC ? 30 : 100; m.fireCd = m.kind == MK_MERC ? 2.3f : 4.6f; }
        else { if (m.burst <= 0) m.burst = (float)(m.kind == MK_MERC ? 3 + (int)(R(rng_) * 4) : 6 + (int)(R(rng_) * 8));
          m.burst -= 1; m.mag--; m.fireCd = m.burst > 0 ? (m.kind == MK_MERC ? 60.f / 600 : 60.f / 800) : (float)(.8 + R(rng_) * 1.2);
          const glm::dvec3 mz = eye + glm::dvec3(-std::sin(m.yaw) * .5, -.15, -std::cos(m.yaw) * .5);
          const double acc = std::clamp(.42 - dist / 120 - (io.moving ? .12 : 0) - (io.sneak ? .06 : 0), .05, .5);
          const bool hitMe = R(rng_) < acc; glm::dvec3 end = tgt + glm::dvec3((R(rng_) - .5) * (hitMe ? .2 : 2.5), (R(rng_) - .5) * (hitMe ? .3 : 1.6), (R(rng_) - .5) * (hitMe ? .2 : 2.5));
          tracers_.push_back({mz, end, .07f}); sound(m.kind == MK_MERC ? "gun_r" : "gun_R", &mz, .9f, .95f + (float)R(rng_) * .1f);
          if (hitMe) hurt(D.dmg, m.kind == MK_MERC ? "رصاص مرتزق" : "رشاش المدرّع"); } }
    } else {
      walk = true; spd = D.run * m.zsp; if (isZombie(m.kind)) { if (--m.litT <= 0) { m.litT = 20; m.lit = nearLight(m.p, 7); } if (m.lit) spd *= .65; }
      if (m.kind == MK_BOOMER && dist < D.reach && std::fabs(dy) < 2) { if (m.fuse <= 0) { sound("fuse", &m.p, .8f); zVoice(m, 5); } m.fuse += (float)dt; walk = false; if (m.fuse > 1.2f) { m.hp = 0; explode(m.p + glm::dvec3(0, .8, 0), 4, false); return; } }
      else if (dist < D.reach && std::fabs(dy) < 1.6 && m.atk <= 0) { m.atk = 1.1f; hurt(D.dmg * m.zdm, mobName(m).c_str()); if (isZombie(m.kind) && !dead) infBite(m.zinf); sound("hitmob", &me, .7f, .8f); zVoice(m, 2); }
      if (m.sayT <= 0) { m.sayT = (float)(2.5 + R(rng_) * 8); if (isZombie(m.kind) || m.kind == MK_JINN) zVoice(m, R(rng_) < .4 ? 1 : 0); else sound("groan", &m.p, .8f, .85f + (float)R(rng_) * .3f); } }
  } else if (m.kind == MK_VILL && villAI(m, dt, io, want, walk, spd)) {}
  else if (m.st == 2 && m.t > 0) { want = std::atan2(dx, dz); walk = true; spd = D.run; }   // running away (hurt)
  else {
    if (m.st == 3) m.st = 0;
    if (m.t <= 0) { m.t = (float)(2 + R(rng_) * 5); if (R(rng_) < .6) { m.st = 1; m.tx = m.p.x + (R(rng_) - .5) * 12; m.tz = m.p.z + (R(rng_) - .5) * 12; } else m.st = 0; }
    if (m.st == 1) { const double ex = m.tx - m.p.x, ez = m.tz - m.p.z; if (std::hypot(ex, ez) < .4) m.st = 0; else { want = std::atan2(-ex, -ez); walk = true;
        if (D.hostile && isZombie(m.kind) && m.t > .5f && R(rng_) < .05 && nearLight(m.p + glm::dvec3(-std::sin(want) * .9, 0, -std::cos(want) * .9), 6.5) && !nearLight(m.p, 6.5)) { m.tx = m.p.x - ex; m.tz = m.p.z - ez; m.t = 1.5f; } } }   // a zombie turns away from bright light
    if (!D.hostile && m.kind != MK_VILL && m.sayT <= 0 && dist < 22) { m.sayT = (float)(6 + R(rng_) * 14); sound(m.kind == MK_SHEEP ? "baa" : m.kind == MK_COW ? "moo" : "cluck", &m.p, .9f, .9f + (float)R(rng_) * .2f); }
  }
  // turn toward where it goes, walk, fall, step up, jump when blocked
  double da = std::remainder(want - m.yaw, 2 * PI); m.yaw += std::clamp(da, -dt * 6, dt * 6);
  const double hw = D.w * .5; double vx = walk ? -std::sin(m.yaw) * spd : 0, vz = walk ? -std::cos(m.yaw) * spd : 0;
  vx += m.kx; vz += m.kz; m.kx *= std::pow(.02, dt); m.kz *= std::pow(.02, dt);
  m.vy -= 24 * dt; if (W.waterAt((int)std::floor(m.p.x / C), (int)std::floor((m.p.y + .4) / C), (int)std::floor(m.p.z / C))) { m.vy = std::max(m.vy, -1.0); if (walk) m.vy = std::min(m.vy + 30 * dt, 2.0); }
  auto tryMove = [&](double ddx, double ddz) {
    if (!mobHits(m.p.x + ddx, m.p.y, m.p.z + ddz, hw, D.h)) { m.p.x += ddx; m.p.z += ddz; return true; }
    for (double h : {.2, .4, .6, .8, 1.0, 1.2}) { if (h > .45 && !m.zrm) break; if (m.ground && !mobHits(m.p.x, m.p.y + h, m.p.z, hw, D.h) && !mobHits(m.p.x + ddx, m.p.y + h, m.p.z + ddz, hw, D.h)) { m.p.x += ddx; m.p.z += ddz; m.p.y += h; return true; } }   // the round's dead climb over anything up to 1.25 m (a window's sill)
    return false; };
  if (m.cl) { zClimb(m, dt, io); return; }   // up the pile at a wall
  const bool bx = !tryMove(vx * dt, 0), bz = !tryMove(0, vz * dt);
  if ((bx || bz) && walk && m.st == 3 && g_diff == 2 && zClimb(m, dt, io)) return;
  if ((bx || bz) && walk && m.ground) { m.vy = 7; if (m.st == 1) m.t = 0; }
  const double ny = m.p.y + m.vy * dt; if (!mobHits(m.p.x, ny, m.p.z, hw, D.h)) { m.p.y = ny; m.ground = false; } else { if (m.vy < 0) { m.ground = true; m.p.y = std::floor(m.p.y / C + 1e-6) * C; while (mobHits(m.p.x, m.p.y, m.p.z, hw, D.h) && m.p.y < 4000) m.p.y += C; } m.vy = 0; }
  if (m.p.y < -400) m.hp = 0;
  m.ph += (float)(walk ? spd * dt * 5 : 0); if (!walk) m.ph *= (float)std::pow(.001, dt);
}
// ---------------------------------------------------------------- cars
double Life::floorBelow(double x, double y, double z, double down) const {   // the top of the first solid cell under (x, y, z), down to `down` metres
  const int cx = (int)std::floor(x / C), cz = (int)std::floor(z / C); int cy = (int)std::floor(y / C); const int lo = cy - (int)std::ceil(down / C);
  if (!W.chunkAt(cx, cz)) return y; for (; cy >= lo; cy--) if (W.solidCell(cx, cy, cz)) return (cy + 1) * C; return -1e9;
}
static int engineHp(int m) { switch (m) { case 33: return 150; case 34: return 260; case 35: return 420; case 36: return 650; case 37: return 1000; case 49: return 3000;
    case 99: return 200; case 100: return 500; case 101: return 1000; case 102: return 2500; case 103: return 5000; default: return 0; } }
// engines and their mods (emods.inc has the mounting)
int engCyl(int m) { switch (m) { case 33: return 3; case 34: return 4; case 35: return 6; case 36: return 8; case 37: return 12; case 49: return 20; default: return 0; } }
bool engElec(int m) { return m >= 99 && m <= 103; }
std::string engMdCode(const EngMd& d) { std::string o; for (int i = 0; i < 20; i++) o += char('0' + d.t[i]); o += char('0' + d.s[0]); o += char('0' + d.s[1]); o += char('0' + d.h[0]); o += char('0' + d.h[1]);
  o += char('0' + d.r); o += char('0' + d.x); o += char('0' + d.g); o += char('0' + d.b); o += std::to_string(d.p); return o; }
EngMd engMdParse(const std::string& s) { EngMd d; if (s.size() < 29) return d; auto v = [&](int i) { return (uint8_t)std::clamp(s[i] - '0', 0, 3); };
  for (int i = 0; i < 20; i++) d.t[i] = std::min<uint8_t>(2, v(i)); d.s[0] = v(20) ? 1 : 0; d.s[1] = v(21) ? 1 : 0; d.h[0] = v(22) ? 1 : 0; d.h[1] = v(23) ? 1 : 0; d.r = v(24) ? 1 : 0; d.x = v(25) ? 1 : 0; d.g = v(26); d.b = v(27) ? 1 : 0; d.p = std::atoi(s.c_str() + 28); return d; }
static int engTurbos(const EngMd& d) { int n = 0; for (int i = 0; i < 20; i++) n += d.t[i]; return n; }
struct EngHP { int base = 0, turbo = 0, sup = 0, total = 0, nt = 0, ns = 0; };
static EngHP engHP(int m, const EngMd& d) { EngHP H; H.base = engineHp(m); if (!H.base) return H; H.nt = engTurbos(d); H.ns = d.s[0] + d.s[1]; double t = 0; for (int i = 0; i < H.nt; i++) t += .12 * std::pow(.94, i);
  H.turbo = (int)std::lround(H.base * t); H.sup = (int)std::lround(H.base * .15 * H.ns) + (d.x ? (int)std::lround(H.base * .05) : 0); H.total = H.base + H.turbo + H.sup; return H; }
static bool isTyre(int m) { return m == 13 || m == 136 || m == 137; }
// a tyre steers when it touches a steering hinge (their boxes meet, a few cm apart at most)
static bool onHinge(const Car& c, const CarPart& t) {
  for (auto& h : c.parts) { if (h.m != 48) continue; const float e = .06f;
    if (t.lo.x <= h.lo.x + h.W() + e && h.lo.x <= t.lo.x + t.W() + e && t.lo.z <= h.lo.z + h.D() + e && h.lo.z <= t.lo.z + t.D() + e && t.lo.y <= h.lo.y + h.sy + e && h.lo.y <= t.lo.y + t.sy + e) return true; }
  return false;
}
// the gearbox's automatic positions and the drive modes (the original's AG, DMODE)
static const char* AGN[4] = {"P", "R", "N", "D"};
struct DMode { const char* n; float p, r, v; };
static const DMode DMODE[3] = {{"إيكو", .68f, .86f, .72f}, {"عادي", 1.f, 1.f, 1.f}, {"سبورت", 1.18f, 1.14f, 1.32f}};
// the ready-made vehicles as the original builds them (vehicle_designs.h: the roadster «سهم», the RAPTOR), block by block; front is -z
extern std::string g_devDir;
// the developer's own version of a ready-made vehicle (the studio): dev/vehicles/<roadster|raptor>.txt, one block a line
static bool g_vehLoaded[2] = {false, false};
static void vehOvReset() { g_vehLoaded[0] = g_vehLoaded[1] = false; }
static std::vector<VehBlk>& vehOv(bool roadster) { static std::vector<VehBlk> ov[2]; bool* loaded = g_vehLoaded; const int i = roadster ? 0 : 1;
  if (!loaded[i]) { loaded[i] = true; ov[i].clear(); std::ifstream f(g_devDir + "vehicles/" + (roadster ? "roadster" : "raptor") + ".txt"); int v[9]; while (f >> v[0] >> v[1] >> v[2] >> v[3] >> v[4] >> v[5] >> v[6] >> v[7] >> v[8]) ov[i].push_back({(short)v[0], (short)v[1], (short)v[2], (short)v[3], (short)v[4], (short)v[5], (short)v[6], (short)v[7], (short)v[8]}); }
  return ov[i]; }
static std::vector<VehBlk> vehDesign(bool roadster) { const auto& o = vehOv(roadster); if (!o.empty()) return o;
  const VehBlk* d = roadster ? VEH_ROADSTER : VEH_RAPTOR; const int n = roadster ? (int)(sizeof(VEH_ROADSTER) / sizeof(VehBlk)) : (int)(sizeof(VEH_RAPTOR) / sizeof(VehBlk)); return std::vector<VehBlk>(d, d + n); }
int Life::vehStudioPlace(bool roadster, const glm::ivec3& o) { int n = 0; for (const VehBlk& b : vehDesign(roadster)) { const int m = b.sh ? 1000 + b.m * 10 + b.sh : b.m; n += W.place(o.x + b.x, o.y + b.y, o.z + b.z, b.s, m, b.s, b.r & 3); } return n; }
int Life::vehStudioSave(bool roadster, const glm::ivec3& o) {
  std::vector<VehBlk> out; for (const Chunk* c : W.loaded()) for (size_t i = 1; i < c->b.size(); i++) { const Block& b = c->b[i]; if (b.s <= 0 || b.m <= 0 || b.hid) continue;
      const int dx = b.x - o.x, dy = b.y - o.y, dz = b.z - o.z; if (std::abs(dx) > 60 || std::abs(dz) > 80 || dy < 0 || dy > 60) continue;
      int m = b.m, sh = 0; if (m >= 1000 && m < NMATS) { sh = (m - 1000) % 10; m = (m - 1000) / 10; } out.push_back({(short)dx, (short)dy, (short)dz, (short)b.s, (short)m, (short)(b.r & 3), (short)sh, 0, 0}); }
  if (out.empty()) return 0; std::error_code ec; std::filesystem::create_directories(g_devDir + "vehicles", ec); std::ofstream f(g_devDir + "vehicles/" + (roadster ? "roadster" : "raptor") + ".txt");
  for (auto& b : out) f << b.x << ' ' << b.y << ' ' << b.z << ' ' << b.s << ' ' << b.m << ' ' << b.r << ' ' << b.sh << " 0 0\n"; f.close(); vehOvReset(); return (int)out.size(); }
bool Life::vehStudioReset(bool roadster) { std::error_code ec; const bool r = std::filesystem::remove(g_devDir + "vehicles/" + std::string(roadster ? "roadster" : "raptor") + ".txt", ec); vehOvReset(); return r; }
Car designCar(bool roadster, double yaw) {
  const std::vector<VehBlk> dv = vehDesign(roadster); const VehBlk* d = dv.data(); const int n = (int)dv.size();
  int x0 = 1 << 20, x1 = -(1 << 20), z0 = 1 << 20, z1 = -(1 << 20), y0 = 1 << 20; for (int i = 0; i < n; i++) { x0 = std::min(x0, (int)d[i].x); x1 = std::max(x1, d[i].x + d[i].s); z0 = std::min(z0, (int)d[i].z); z1 = std::max(z1, d[i].z + d[i].s); y0 = std::min(y0, (int)d[i].y); }
  const float cx = (x0 + x1) * .5f, cz = (z0 + z1) * .5f; Car c; c.m = 0; c.hp = -1; c.yaw = yaw;
  for (int i = 0; i < n; i++) { const VehBlk& b = d[i]; CarPart q{glm::vec3((b.x - cx) * (float)C, (b.y - y0) * (float)C, (b.z - cz) * (float)C), b.s * (float)C, b.s * (float)C, b.m, b.r & 3}; q.sh = b.sh; if (engineHp(b.m) > 0 && !engElec(b.m)) { q.md.g = 2; q.md.r = 1; } c.parts.push_back(q); }
  carDims(c); return c;
}
void carDims(Car& c) {
  if (c.m != 0 && c.hp < 0) c.hp = 40;
  if (c.m == 39) { c.sk = 210; c.sd = 19; c.susp = 46; c.hw = .9f; c.hl = 2.1f; c.h = 1.3f; c.eyeH = 1.12f; c.sx = -.42f; c.sz = 0; c.V = 44; c.A = 11; c.wr = .35f; return; }
  if (c.m != 0) { c.sk = 95; c.sd = 10; c.susp = 48; c.hw = 1.05f; c.hl = 2.5f; c.h = 2.2f; c.eyeH = 1.95f; c.sx = -.48f; c.sz = 0; c.V = 36; c.A = 9; c.wr = .5f; return; }
  glm::vec3 mn(1e9f), mx(-1e9f); int hp = 0; const CarPart* seat = nullptr;
  for (auto& q : c.parts) { mn = glm::min(mn, q.lo); mx = glm::max(mx, q.lo + glm::vec3(q.W(), q.sy, q.D())); hp += engCyl(q.m) ? engHP(q.m, q.md).total : engineHp(q.m); if (q.m == 12 && !seat) seat = &q; }
  { int engN = 0, elec = 0, rad = 0, gb = 0, base = 0, tb = 0, sp = 0; c.turbo = c.sc = 0;   // the engines' mods: the gearbox, the radiators, the turbos' and superchargers' share of the power
    for (auto& q : c.parts) { const int e = engineHp(q.m); if (e <= 0) continue; engN++; if (engElec(q.m)) { elec++; gb = gb ? gb : 2; continue; } const EngHP H = engHP(q.m, q.md); base += H.base; tb += H.turbo; sp += H.sup; c.turbo += H.nt; c.sc += H.ns; rad += q.md.r; if (q.md.g == 1 || q.md.g == 2) gb = gb ? gb : q.md.g; }
    c.elec = engN > 0 && elec == engN; c.cool = c.elec ? 2.f : engN ? (float)rad / engN : 1.f; c.tMul = base ? (float)tb / base : 0; c.sMul = base ? (float)sp / base : 0;
    c.noGb = engN > 0 && gb == 0; if (gb) c.gbt = gb == 1 ? 1 : 0; }
  c.hw = std::max(.4f, std::max(std::fabs(mn.x), std::fabs(mx.x))); c.hl = std::max(.5f, std::max(std::fabs(mn.z), std::fabs(mx.z))); c.h = std::max(.5f, mx.y);
  if (seat) { c.sx = seat->lo.x + seat->s * .5f; c.sz = seat->lo.z + seat->s * .5f; c.eyeH = seat->lo.y + seat->sy * .6f + .75f; } else { c.sx = 0; c.sz = 0; c.eyeH = mx.y + .2f; }
  c.V = (float)std::clamp(16.0 + hp / 22.0, 16.0, 95.0); c.A = (float)std::clamp(3.0 + hp / 70.0, 3.0, 28.0); c.wr = .35f; c.hpMax = std::max(30.f, (float)c.parts.size() * 4); if (c.hp < 0) c.hp = c.hpMax;
  // jet engines: pure thrust, each one needs a battery on the vehicle (the original's jetList)
  int bats = 0, jets = 0, props = 0, helm = -1; c.mass = 0; for (size_t i = 0; i < c.parts.size(); i++) { const auto& q = c.parts[i]; bats += q.m == 706; jets += q.m == 705; props += q.m >= 701 && q.m <= 703; if (q.m == 695 && helm < 0) helm = (int)i; c.mass += std::max(20.f, q.W() * q.D() * q.sy * (q.m == 705 ? 1200 : 700)); }
  { int s46 = 0, s47 = 0; for (auto& q : c.parts) { s46 += q.m == 46; s47 += q.m == 47 || q.m == 48; }   // its suspension: the kind it has most of: straight (stiff, short travel) or the spring arm (soft, long travel); none: hard
    c.susp = s46 + s47 == 0 ? 0 : s46 > s47 ? 46 : 47;
    c.sk = c.susp == 46 ? 200.f : c.susp == 47 ? 85.f : 420.f; c.sd = c.susp == 46 ? 18.f : c.susp == 47 ? 9.f : 36.f; }
  { c.pr = 0; c.thrust = 0; for (auto& q : c.parts) if (q.m == 14 || q.m == 31 || q.m == 32) { c.pr++; c.thrust += (q.m == 14 ? 6 : q.m == 31 ? 14 : 30) * 1000.f * std::max(.25f, std::pow(q.s / 1.f, 1.5f)); } }   // propellers: it flies (the original's PROPS)
  c.jets = std::min(jets, bats); c.jetsDead = jets - c.jets; c.jetN = c.jets * 60000.f; c.props = props;
  if (c.jetN > 0) c.V = std::max(c.V, 95.f);
  if (c.boat) {   // a boat: the driver at the helm; power through its propellers; it floats as deep as its weight needs
    if (helm >= 0) { const auto& q = c.parts[helm]; c.sx = q.lo.x + q.s * .5f; c.sz = q.lo.z + q.s * .5f; c.eyeH = q.lo.y + q.sy + .9f; }
    // the original's chain: an engine, a boat drive («جير قارب») for it, a propeller on that drive, and a battery for the engine.
    // Each engine takes one drive, one propeller (the biggest left first) and one battery; what reaches the water is the engine's
    // power up to the propeller's limit, times its efficiency
    std::vector<int> engs, prs; int gears = 0, batsB = 0; for (auto& q : c.parts) { const int e = engineHp(q.m); if (e > 0) engs.push_back(e); gears += q.m == 704 || q.md.g == 3; batsB += q.m == 706 || (q.m >= 642 && q.m <= 644) || q.md.b; if (q.m >= 701 && q.m <= 703) prs.push_back(q.m); if (q.md.p) prs.push_back(q.md.p); }
    std::sort(engs.rbegin(), engs.rend()); std::sort(prs.rbegin(), prs.rend());
    c.bEngs = (int)engs.size(); c.bNoGear = c.bNoProp = c.bNoBat = 0; c.bHp = 0; c.bTot = 0; size_t pi = 0;
    for (int e : engs) { if (gears <= 0) { c.bNoGear++; continue; } if (pi >= prs.size()) { c.bNoProp++; continue; } if (batsB <= 0) { c.bNoBat++; continue; }
      gears--; batsB--; const int p = prs[pi++]; const float cap = p == 701 ? 350 : p == 702 ? 900 : 4000, ef = p == 701 ? .6f : p == 702 ? .78f : .95f; c.bHp += std::min((float)e, cap) * ef; c.bTot += e; }
    c.props = (int)pi; const float eff = c.bHp; c.V = (float)std::clamp(4.0 + eff / 60.0, 4.0, 30.0); c.A = (float)std::clamp(1.0 + eff / 300.0, 1.0, 8.0); if (c.jetN > 0) c.V = std::max(c.V, 40.f);
    std::set<std::pair<int, int>> cols; for (auto& q : c.parts) for (float x = q.lo.x; x < q.lo.x + q.W() - .01f; x += .2f) for (float z = q.lo.z; z < q.lo.z + q.D() - .01f; z += .2f) cols.insert({(int)std::floor(x / .2f), (int)std::floor(z / .2f)});
    const float area = std::max(.04f, cols.size() * .04f); c.draft = std::clamp(c.mass / 1000.f / area, .05f, std::max(.1f, c.h * .8f));
    c.sinks = area * c.h < c.mass / 1000.f; } }   // even all of it under the water pushes aside less than it weighs: it sinks
void Life::carTick(Car& c, double dt, bool mine) {
  if (c.rail) { railCarTick(c, dt, mine); return; }
  if (c.boat) { boatTick(c, dt, mine); return; }
  const bool rs = c.m == 39; const double V = c.V, A = c.A, hw = c.hw, hl = c.hl, wb = std::max(1.2, c.hl * 1.2); (void)rs;
  c.hurtT = std::max(0.f, c.hurtT - (float)dt);
  const double sg = c.sp > 0 ? 1 : c.sp < 0 ? -1 : 0;
  if (mine) driveTick(c, dt);
  // W drives in the selected gear (S only brakes); P holds it, N lets it roll; the engine must run; the drive mode pulls harder or softer
  float thr = 0; bool brk = c.pb; const float dmP = DMODE[c.dm].p, dmV = DMODE[c.dm].v;
  if (mine) { const float w = std::max(0.f, drvThrottle), bk = std::max(0.f, -drvThrottle); brk = brk || drvBrake || bk > .05f;
    if (c.gbt == 1) thr = c.mg >= 1 ? w : c.mg == -1 ? -w : 0; else { thr = c.ag == 3 ? w : c.ag == 1 ? -w : 0; if (c.ag == 0) brk = true;
      if (w > .2f && (c.ag == 0 || c.ag == 2) && !c.gTip && c.on) { c.gTip = true; P.say(std::string("القير على ") + AGN[c.ag] + ": اضغط السهم تحت لين D (أو R للخلف)"); } }
    if (!c.on) { if (w > .2f && !c.offTip) { c.offTip = true; P.say("شغّل المحرك (E)"); } thr = 0; }
    else if (c.m == 0 && c.noGb && c.pr == 0) { if (w > .2f && !c.gbWarn) { c.gbWarn = true; P.say("المحرك بدون قير: ركّب «قير عادي» أو «قير أوتوماتيك» على المحرك"); } thr = 0; } }
  else if (c.pb || c.ag == 0) brk = true;
  if (c.pr > 0 && c.thrust > 0) {   // a flying vehicle (propellers): Space climbs, Shift comes down, W / S forwards and back (the original's fly branch)
    const double m = std::max(80.f, c.mass), G = 9.8, Wt = m * G, T = c.on ? c.thrust : 0, exc = std::max(0.0, T - Wt); const float f = mine ? drvThrottle : 0;
    c.sp += ((mine ? f * exc / m * .6 : 0) - .35 * c.sp * std::fabs(c.sp) * 3 / m * 3 - (mine && f ? 0 : c.sp * .8)) * dt;
    double frac; if (T <= 0) frac = 0; else if (mine && drvUp) frac = 1; else if (mine && drvDown) frac = std::min(1.0, Wt / T) * .55; else if (mine) frac = std::min(1.0, Wt / T); else frac = c.ground ? 0 : std::min(1.0, Wt / T) * .8;
    c.vy += ((frac * T - Wt) / m - c.vy * 1.4) * dt;
    if (mine && drvUp && T < Wt && c.hurtT <= 0) { P.say("المراوح ضعيفة لهذا الوزن، أضف مراوح أكبر أو خفّف المركبة"); c.hurtT = 4; }
    c.steer += ((mine ? drvSteer : 0) * .5 - c.steer) * std::min(1.0, dt * 4); c.yaw -= c.steer * 1.4 * dt;
    const double fx = -std::sin(c.yaw), fz = -std::cos(c.yaw), nx = c.p.x + fx * c.sp * dt, nz = c.p.z + fz * c.sp * dt, ny = c.p.y + c.vy * dt;
    if (!W.solidCell((int)std::floor(nx / C), (int)std::floor((ny + .3) / C), (int)std::floor(nz / C))) { c.p.x = nx; c.p.z = nz; } else c.sp = 0;
    const double g = floorBelow(c.p.x, c.p.y + .5, c.p.z, 2); if (g > -1e8 && ny <= g) { c.p.y = g; c.vy = std::max(0.0, c.vy); c.ground = true; } else { c.p.y = ny; c.ground = false; }
    c.pit += ((mine ? -f * .12 : 0) - c.pit) * std::min(1.0, dt * 4); c.rol += ((mine ? -drvSteer * .14 : 0) - c.rol) * std::min(1.0, dt * 4); return; }
  if (c.gbt == 1 && c.mg >= 1) { const double gs = std::max(4.0, V / 5); if (std::fabs(c.sp) > c.mg * gs * 1.08 && thr > 0) thr = 0; }   // a gear has its top speed
  if (c.ground) {
    const double pwK = (1 - c.tMul * (1 - c.boost) / (1 + c.tMul + c.sMul)) * (c.temp > 110 ? .45 : 1);   // the turbos before they spool up; a hot engine gives less
    if (thr > .05f) c.sp += A * pwK * dmP * thr * dt * (c.sp < 0 ? 2.5 : 1) * (1 - std::max(0.0, c.sp) / (V * dmV) * .7);
    else if (thr < -.05f) c.sp -= A * dmP * -thr * dt * (c.sp > 0 ? 2.5 : 1) * (1 - std::max(0.0, -c.sp) / 10 * .7);
    else c.sp -= sg * std::min(std::fabs(c.sp), (mine ? 2.5 : 6) * dt);
    if (brk) c.sp -= sg * std::min(std::fabs(c.sp), (mine && drvThrottle < -.05f ? 18 : 24) * dt);
  } else c.sp -= sg * std::min(std::fabs(c.sp), .5 * dt);
  if (mine && c.jetN > 0 && drvThrottle > .05f && c.on) c.sp = std::min(95.0, c.sp + drvThrottle * c.jetN / std::max(200.f, c.mass) * dt);   // jets push in the air too
  c.spool += ((mine && drvThrottle > .05f && c.jetN > 0 ? 1.f : 0.f) - c.spool) * (float)std::min(1.0, dt * 2.5);
  c.sp = std::clamp(c.sp, -10.0, V * dmV);
  const double maxSt = .55 / (1 + std::fabs(c.sp) / 14); c.steer += ((mine ? drvSteer : 0) * maxSt - c.steer) * std::min(1.0, dt * 6);
  if (c.ground) c.yaw -= c.sp * std::tan(c.steer) / wb * dt;
  const double fx = -std::sin(c.yaw), fz = -std::cos(c.yaw), rx = std::cos(c.yaw), rz = -std::sin(c.yaw);
  const double nx = c.p.x + fx * c.sp * dt, nz = c.p.z + fz * c.sp * dt;
  // a wall in front (taller than a step): it stops and bounces back a little
  bool blocked = false; if (std::fabs(c.sp) > .01) { const double dir = c.sp > 0 ? 1 : -1;
    for (double q : {-hw * .85, 0.0, hw * .85}) { const double px = nx + fx * hl * dir + rx * q, pz = nz + fz * hl * dir + rz * q; const double g = floorBelow(px, c.p.y + 1.6, pz, 1.6);
      if (g > c.p.y + .62) { blocked = true; break; } } }
  if (blocked) { if (std::fabs(c.sp) > 4) sound("bump", &c.p, std::min(1.f, (float)std::fabs(c.sp) / 20)); if (std::fabs(c.sp) > 9) { c.hp -= (float)(std::fabs(c.sp) - 9) * 2.2f; c.hurtT = .3f; { const float was = c.eh; c.eh = std::max(0.f, c.eh - (float)(std::fabs(c.sp) - 9) * 3); if (mine && c.eh <= 0 && was > 0) { c.on = false; P.say("المحرك خرب · صلّحه بسبيكة حديد (يمين على المركبة)"); } else if (mine && (int)(was / 25) != (int)(c.eh / 25)) P.say("المحرك تضرر: " + std::to_string((int)std::lround(c.eh)) + "% · صلّحه بسبيكة حديد (يمين على المركبة)"); } if (mine) hurt((float)(std::fabs(c.sp) - 9) * .8f, "حادث"); } c.sp = -c.sp * .25; }
  else { c.p.x = nx; c.p.z = nz; }
  // the ground under the four wheels: it climbs steps, falls off edges
  const double vy0 = c.vy; const bool g0 = c.ground;
  double g = -1e9; for (double a : {-1.0, 1.0}) for (double b : {-1.0, 1.0}) g = std::max(g, floorBelow(c.p.x + fx * hl * .75 * a + rx * hw * .8 * b, c.p.y + .7, c.p.z + fz * hl * .75 * a + rz * hw * .8 * b, 6));
  if (g > -1e8 && g >= c.p.y - .02) { c.p.y = g; c.vy = 0; c.ground = true; }
  else { c.vy -= 24 * dt; c.p.y += c.vy * dt; c.ground = false; if (g > -1e8 && c.p.y <= g) { if (c.vy < -12 && mine) hurt((float)(-c.vy - 12) * 3, "حادث"); c.p.y = g; c.vy = 0; c.ground = true; } }
  if (W.waterAt((int)std::floor(c.p.x / C), (int)std::floor((c.p.y + .4) / C), (int)std::floor(c.p.z / C))) c.sp *= std::pow(.25, dt);
  c.wheel += c.sp * dt / (rs ? .35 : .5);
  suspTick(c, dt, vy0, g0);
  // running into creatures
  if (std::fabs(c.sp) > 6) for (auto& m : mobs) { const double dx = m.p.x - (c.p.x + fx * hl * (c.sp > 0 ? 1 : -1)), dz = m.p.z - (c.p.z + fz * hl * (c.sp > 0 ? 1 : -1));
    if (dx * dx + dz * dz < 2.2 && std::fabs(m.p.y - c.p.y) < 1.5 && m.hurtT <= 0) { m.hp -= (float)std::fabs(c.sp) * 1.5f; m.hurtT = .4f; m.kx += fx * c.sp * .6; m.kz += fz * c.sp * .6; m.vy = 5; sound("hitmob", &m.p, .8f); if (m.hp <= 0) kill(m); c.sp *= .8; } }
}
int Life::hitCar(const glm::dvec3& o, const glm::dvec3& d, double maxD, double& tOut) const {
  int best = -1; double bt = maxD;
  for (size_t i = 0; i < cars.size(); i++) { const Car& c = cars[i]; const double hw = c.hw, hl = c.hl, h = c.h;
    // into the car's own frame (turned by its yaw), then a box test
    const double cy = std::cos(c.yaw), sy = std::sin(c.yaw); auto loc = [&](glm::dvec3 v, bool dir) { if (!dir) v -= c.p; return glm::dvec3(v.x * cy - v.z * sy, v.y, v.x * sy + v.z * cy); };
    const glm::dvec3 lo = loc(o, false), ld = loc(d, true), mn(-hw, 0, -hl), mx(hw, h, hl); double t0 = 0, t1 = bt; bool ok = true;
    for (int a = 0; a < 3 && ok; a++) { if (std::fabs(ld[a]) < 1e-9) { if (lo[a] < mn[a] || lo[a] > mx[a]) ok = false; continue; } double u = (mn[a] - lo[a]) / ld[a], v = (mx[a] - lo[a]) / ld[a]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); if (t0 > t1) ok = false; }
    if (ok && t0 < bt) { bt = t0; best = (int)i; } }
  tOut = bt; return best;
}
int Life::hitDoor(const glm::dvec3& o, const glm::dvec3& d, double maxD) const {
  int best = -1; double bt = maxD;
  for (size_t i = 0; i < doors.size(); i++) { const Block& b = doors[i].b; const glm::dvec3 mn(b.x * C, b.y * C, b.z * C), mx((b.x + b.s) * C, (b.y + (b.sy ? b.sy : b.s)) * C, (b.z + b.s) * C);
    double t0 = 0, t1 = bt; bool ok = true;
    for (int a = 0; a < 3 && ok; a++) { if (std::fabs(d[a]) < 1e-9) { if (o[a] < mn[a] || o[a] > mx[a]) ok = false; continue; } double u = (mn[a] - o[a]) / d[a], v = (mx[a] - o[a]) / d[a]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); if (t0 > t1) ok = false; }
    if (ok && t0 < bt) { bt = t0; best = (int)i; } }
  return best;
}
// a push button stays on a moment after it is pressed; a pressure plate while someone stands on it; a motion sensor while something moves near it
bool Life::sensorOn(const Block& b) const {
  const glm::ivec3 k(b.x, b.y, b.z); const int sy = b.sy ? b.sy : b.s;
  if (b.m == 657) { for (auto& [bk, t] : buttons_) if (bk == k && t > 0) return true; return false; }
  const double now = SDL_GetTicks() / 1000.0;
  if (b.m == 654) return std::fmod(now, 2.0) < 1.0;   // the timer: a second on, a second off
  if (b.m == 652) { const unsigned h = (unsigned)(b.x * 73856093u) ^ (unsigned)(b.y * 19349663u) ^ (unsigned)(b.z * 83492791u) ^ (unsigned)(now / 1.5) * 2654435761u; return ((h >> 7) & 1) != 0; }   // the random switch: on or off, again every second and a half
  const double x0 = b.x * C, x1 = (b.x + b.s) * C, z0 = b.z * C, z1 = (b.z + b.s) * C, top = (b.y + sy) * C;
  if (b.m == 658) { auto on = [&](const glm::dvec3& q) { return q.x > x0 - .1 && q.x < x1 + .1 && q.z > z0 - .1 && q.z < z1 + .1 && q.y > top - .35 && q.y < top + .5; };
    if (on(io_.pos)) return true; for (const Mob& m : mobs) if (m.hp > 0 && on(m.p)) return true; return false; }
  if (b.m == 659) { const glm::dvec3 c((x0 + x1) * .5, top, (z0 + z1) * .5);
    if (glm::length(io_.pos - c) < 6 && glm::length(glm::dvec2(io_.vel.x, io_.vel.z)) > .3) return true;
    for (const Mob& m : mobs) if (m.hp > 0 && glm::length(m.p - c) < 6) return true; return false; }
  return false;
}
// electricity: devices near the player, joined by wires and by touching; a group with a generator / battery is powered
// ---------------------------------------------------------------- ZOMBIE ROUND
// ZOMBIE ROUND's numbers come from its part (isl-zombie: data/islands/zombie-round.json)
namespace { struct ZrCfg { int gun = 477, ammo = 80, base = 6, per = 3; float brk = 10, hpGrow = .12f; std::vector<std::pair<int, int>> rew{{3, 466}, {5, 463}, {8, 468}, {12, 555}, {16, 93}}; struct Mix { int from; float p; int kind; }; std::vector<Mix> mix{{5, .1f, MK_BRUTE}, {4, .2f, MK_BOOMER}, {3, .45f, MK_RUNNER}, {2, .55f, MK_CRAWLER}}; } g_zr; bool g_zrLoaded = false; }
static bool zrLoadCfg() {
  if (g_zrLoaded) return true; const std::string f = pmsFile("isl-zombie", "data/islands/zombie-round.json"); if (f.empty()) return false;
  std::ifstream in(f, std::ios::binary); json j; try { j = json::parse(in); } catch (...) { return false; }
  g_zr.gun = j.value("startWeapon", 477); g_zr.ammo = j.value("startAmmo", 80); g_zr.base = j.value("base", 6); g_zr.per = j.value("perRound", 3); g_zr.brk = j.value("breakSec", 10.f); g_zr.hpGrow = j.value("hpGrow", .12f);
  if (j.contains("rewards")) { g_zr.rew.clear(); for (auto& r : j["rewards"]) g_zr.rew.push_back({r[0].get<int>(), r[1].get<int>()}); }
  if (j.contains("mix")) { g_zr.mix.clear(); for (auto& m : j["mix"]) { const std::string k = m.value("kind", "walker"); g_zr.mix.push_back({m.value("from", 1), m.value("p", 0.f), k == "brute" ? MK_BRUTE : k == "boomer" ? MK_BOOMER : k == "runner" ? MK_RUNNER : k == "crawler" ? MK_CRAWLER : MK_WALKER}); } }
  g_zrLoaded = true; return true; }
void Life::kill(Mob& m) {
  if (m.kind == MK_ALLY) { m.hp = m.maxHp; return; }
  if (m.inv >= 0 && m.inv < (int)inventions().mobs.size() && P.mode == Mode::Survival) { const InvMob& d = inventions().mobs[m.inv]; if (d.dropM > 0) P.dropAt(d.dropM, std::max(1, d.dropC), m.p + glm::dvec3(0, .6, 0)); }
  if (m.kind == MK_DRAGON) drgKilled(m);
  zVoice(m, 4);
  lvXp(MD[m.kind].hostile ? 5 + (m.zl - 1) * 3 : 2);
  if (m.turned >= 0 && m.turned < (int)turned_.size()) { turned_.erase(turned_.begin() + m.turned); for (auto& o : mobs) if (o.turned > m.turned) o.turned--; m.turned = -1; P.say("ارتاحت شخصيتك القديمة"); }
  if (P.mode == Mode::Survival && isZombie(m.kind)) { std::uniform_real_distribution<float> U(0, 1); const glm::dvec3 dp = m.p + glm::dvec3(0, .6, 0); const int L = m.zl;   // the cure's pieces, now and then
    if (U(rng_) < .05f + .01f * L) P.dropAt(143, 1, dp); if (U(rng_) < .04f + .01f * L) P.dropAt(145, 1, dp); if (U(rng_) < .015f + .006f * L) P.dropAt(146, 1, dp); if (U(rng_) < .006f + .004f * L) P.dropAt(147, 1, dp); }
  if (P.mode == Mode::Survival && (m.kind == MK_MERC || m.kind == MK_HEAVY)) { std::uniform_real_distribution<float> U(0, 1); if (U(rng_) < .12f) P.dropAt(611 + (int)(U(rng_) * 13.99f), 1, m.p + glm::dvec3(0, .6, 0)); }   // now and then a weapon part
  dgKilled(m);
  stKilled(m);
  std::uniform_real_distribution<double> R(0, 1); const glm::dvec3 p = m.p + glm::dvec3(0, .4, 0); m.hp = 0;
  { static const char* KS[MK_N] = {"k_sheep", "k_cow", "k_chicken", "k_walker", "k_runner", "k_crawler", "k_brute", "k_boomer", "k_raider", "k_heavy", "k_ally", "k_vill", "k_dragon", "k_archer", "k_jinn"}; stat(KS[m.kind]); }
  if (zr && m.zrm) { zrKilled(m); m.hp = 0; return; }   // ZOMBIE ROUND: points and power-ups, nothing else falls
  switch (m.kind) { case MK_SHEEP: P.dropAt(64, 1 + (int)(R(rng_) * 2), p); P.dropAt(69, 1, p); break; case MK_COW: P.dropAt(129, 1 + (int)(R(rng_) * 3), p); P.dropAt(133, (int)(R(rng_) * 3), p); break;
    case MK_CHICKEN: P.dropAt(131, 1, p); P.dropAt(134, (int)(R(rng_) * 3), p); break; case MK_MERC: P.dropAt(468, R(rng_) < .25 ? 1 : 0, p); P.dropAt(473, 10 + (int)(R(rng_) * 30), p); break;
    case MK_HEAVY: P.dropAt(555, R(rng_) < .3 ? 1 : 0, p); P.dropAt(469, 30 + (int)(R(rng_) * 60), p); P.dropAt(138, 1, p); break;
    default: if (R(rng_) < .7) P.dropAt(135, 1 + (int)(R(rng_) * 2), p); break; }
}
int Life::hitMob(const glm::dvec3& o, const glm::dvec3& d, double maxD, double& tOut) const {
  int best = -1; double bt = maxD;
  for (size_t i = 0; i < mobs.size(); i++) { const Mob& m = mobs[i]; if (m.hp <= 0 || m.kind == MK_ALLY) continue; const double hw = MD[m.kind].w * .5 + .05; const glm::dvec3 mn(m.p.x - hw, m.p.y, m.p.z - hw), mx(m.p.x + hw, m.p.y + MD[m.kind].h, m.p.z + hw);
    double t0 = 0, t1 = bt; bool ok = true;
    for (int a = 0; a < 3 && ok; a++) { if (std::fabs(d[a]) < 1e-9) { if (o[a] < mn[a] || o[a] > mx[a]) ok = false; continue; } double u = (mn[a] - o[a]) / d[a], v = (mx[a] - o[a]) / d[a]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); if (t0 > t1) ok = false; }
    if (ok && t0 < bt) { bt = t0; best = (int)i; } }
  tOut = bt; return best;
}
double Life::rayBlock(const glm::dvec3& o, const glm::dvec3& d, double maxD, glm::ivec3* cell) const {
  int x = (int)std::floor(o.x / C), y = (int)std::floor(o.y / C), z = (int)std::floor(o.z / C);
  const int sx = d.x > 0 ? 1 : -1, sy = d.y > 0 ? 1 : -1, sz = d.z > 0 ? 1 : -1;
  auto nb = [](double oo, double dd, int i) { if (dd == 0) return 1e30; double b = (dd > 0 ? (i + 1) : i) * C; return (b - oo) / dd; };
  double tx = nb(o.x, d.x, x), ty = nb(o.y, d.y, y), tz = nb(o.z, d.z, z); const double ddx = d.x ? C / std::fabs(d.x) : 1e30, ddy = d.y ? C / std::fabs(d.y) : 1e30, ddz = d.z ? C / std::fabs(d.z) : 1e30;
  double t = 0;
  for (int it = 0; it < 4000 && t <= maxD; it++) {
    if (W.solidCell(x, y, z)) { if (cell) *cell = {x, y, z}; return t; }
    if (tx < ty && tx < tz) { x += sx; t = tx; tx += ddx; } else if (ty < tz) { y += sy; t = ty; ty += ddy; } else { z += sz; t = tz; tz += ddz; }
  }
  return 1e30;
}
double Life::groundAt(double x, double z) const { const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C); return W.chunkAt(gx, gz) ? W.topSolid(gx, gz) * C : 0; }

// ---------------------------------------------------------------- weapons
const WeaponDef* Life::weapon() const { const int m = P.inv.hot[P.inv.sel]; const int i = weaponIndex(m); return i >= 0 ? &WEAPONS[i] : nullptr; }
void Life::startReload() {
  const WeaponDef* wd = weapon(); if (!wd || reload_ > 0 || wd->fx == 'm' || wd->fx == 't') return; auto& g = gunOf(wd); if (g.mag >= gunCap(wd, g)) { P.say("السلاح مليان"); return; }
  if (P.mode == Mode::Survival) { int have = -1; for (int k = 0; k < wd->nAmmo; k++) if (P.inv.count(wd->ammo[k]) > 0) { have = k; break; }
    if (have < 0) { P.say(std::string("ما عندك ") + (wd->nAmmo ? MAT_NAME[wd->ammo[0]] : "ذخيرة") + " · اصنعها من طاولة الصنع"); sound("click"); return; }
    if (g.mag > 0 && have != g.loaded) { P.give(wd->ammo[g.loaded], g.mag); g.mag = 0; } g.loaded = have; }
  reload_ = reloadT0_ = wd->reload * gstat(wd, g).rel * (zr && zrPerk[1] ? .5f : 1.f); sound("reload", nullptr, .55f);
}
double Life::gunZero(const WeaponDef* wd, const GunState& g) const { if (g.zero) return g.zero; const int c = wd ? wd->cls : 3; return c == 0 || c == 1 ? 25 : c == 2 || c == 6 ? 50 : 100; }
void Life::fire(const LifeIO& io) {
  const WeaponDef* wd = weapon(); if (!wd || reload_ > 0 || cd_ > 0 || smOpen) return; auto& g = gunOf(wd); const GStat st = gstat(wd, g);
  if ((wd->fx != '0' || wd->misfire > 0 || (wd->flags & 16)) && fireSpecial(io, wd, g)) return;
  if (!gunPreFire(wd, g)) return;
  if (g.mag <= 0) { sound("click"); cd_ = .25f; trig_ = false; startReload(); return; }
  g.mag--; gunPostFire(wd, g); elShot(io.eye, glm::dvec3(io.fwd)); stat("shots"); cd_ = 60.f / std::max(1.f, wd->rpm); flashT_ = .05f * std::min(1.f, st.flash); std::uniform_real_distribution<double> R(0, 1), N(-1, 1);
  { char s[8] = "gun_p"; s[4] = wd->snd; sound(s, nullptr, .8f * st.snd, (st.snd < .5f ? .78f : .96f) + (float)R(rng_) * .08f); }
  kick_ += wd->recoil * st.rec * (ads_ > .6f ? .6f : 1.f) * (io.sneak ? .75f : 1.f); bloom_ = std::min(2.f, bloom_ + .18f); shake_ = std::max(shake_, .04f + wd->recoil * .5f);
  const glm::dvec3 o = io.eye; glm::dvec3 f(io.fwd); const glm::dvec3 up(0, 1, 0), rt = glm::normalize(glm::cross(f, up)), u2 = glm::cross(rt, f);
  if (wd->launcher) {   // a rocket (or a 40 mm grenade): it flies, then explodes where it hits
    const int am = wd->ammo[std::clamp(g.loaded, 0, std::max(0, wd->nAmmo - 1))]; const RocketDef* rd = rocketOf(am); const int ex = rd ? rd->ex : 0; const double v = rd ? rd->v : 60;
    rockets_.push_back({o + f * .7 - u2 * .1, f * v, ex, 0, false, rd ? rd->grav : 0.f}); if ((wd->flags & 4) && lockOn_ >= 0 && lockT_ >= 1) rockets_.back().tgt = lockOn_; if (g.mag <= 0) startReload(); return; }
  const bool air = !(io.ground || io.fly);
  const double sp = (ads_ > .6f ? wd->ads : wd->spread * st.hip) * (io.moving ? 1.45 : 1) * (1 + bloom_) * (air ? 1.8 : 1) * (io.sneak ? .8 : 1);
  for (int k = 0; k < std::max(1, wd->pellets); k++) {
    const double a = R(rng_) * 2 * PI, r = std::sqrt(R(rng_)) * sp; glm::dvec3 d = glm::normalize(f + rt * (std::cos(a) * r) + u2 * (std::sin(a) * r));
    { // the bullet's drop (the original's muzzleV and zeroing): sighted in at the zero distance, it falls below it further out and flies a little high before it
      static const double MV[14] = {360, 440, 400, 900, 840, 880, 400, 850, 120, 80, 60, 60, 60, 60}; const double v = MV[std::clamp(wd->cls, 0, 13)], zero = gunZero(wd, g);
      const double t0 = rayBlock(o, d, wd->range); double tt = std::min(t0, (double)wd->range); { double tm = 0; if (hitMob(o, d, tt, tm) >= 0) tt = tm; }
      const double off = 9.8 * zero / (2 * v * v) * tt - 9.8 * tt * tt / (2 * v * v); if (std::fabs(off) > 1e-4 && tt > 1) d = glm::normalize(d * tt + glm::dvec3(0, off, 0)); }
    glm::ivec3 cell; double tb = rayBlock(o, d, wd->range, &cell); int pierce = wd->pierce;
    for (const Mob& am : mobs) { if (am.kind != MK_ALLY || am.hp <= 0) continue; const glm::dvec3 rel = am.p + glm::dvec3(0, .9, 0) - o; const double t = glm::dot(rel, d);   // a friend in the line of fire (the original's warning)
      if (t > 0 && t < tb && glm::length(rel - d * t) < .45 && SDL_GetTicks() / 1000.0 - allyWarnT_ > 2) { static const char* N[4] = {"الرقيب ناصر", "د. ليلى", "القائد فهد", "الطيارة ريم"}; allyWarnT_ = SDL_GetTicks() / 1000.0; P.say(std::string("لا تطلق على ") + N[std::clamp(am.cast, 0, 3)] + "!"); break; } } glm::dvec3 start = o; double gone = 0; glm::dvec3 end = o + d * std::min(tb, (double)wd->range);
    while (true) { double tm = 0; const int mi = hitMob(start, d, std::min(tb - gone, (double)wd->range - gone), tm);
      if (mi < 0) break; Mob& m = mobs[mi]; const glm::dvec3 hp = start + d * tm; impacts_.push_back({hp, .25f, true});
      if (m.zrm) { const float hs = m.kind == MK_BRUTE ? 1.28f : 1.f; m.zhow = hp.y > m.p.y + MD[m.kind].h * hs * .8 ? 2 : 1; }
      m.hp -= wd->dmg / 4 * (1 + .1f * lvMul(0)) * (m.zrm && m.zhow == 2 ? 1.5f : 1.f) * (m.zrm && zrPerk[2] ? 1.5f : 1.f); m.hurtT = .25f; m.kx += d.x * 2; m.kz += d.z * 2; if (!MD[m.kind].hostile) { m.st = 2; m.t = 5; } hitT_ = .15f; sound("hitmob", &hp, .6f);
      if (m.zrm && zrInsta > 0) m.hp = 0; if (m.zrm && m.hp > 0) zrAdd(10); m.lastHp = m.hp;
      if (m.hp <= 0) kill(m);
      if (pierce-- <= 0) { end = hp; tb = -1; break; } gone += tm + .3; start = hp + d * .3; }
    if (tb >= 0 && tb < wd->range) { impacts_.push_back({end, .3f, false});
      const glm::ivec3 c = cell; const Block* b = W.blockAt(c.x, c.y, c.z); if (b && (nameHas(b->m, "زجاج"))) W.breakAt(c.x, c.y, c.z); }   // glass breaks under bullets
    if (k == 0 && (wd->mode != 1 || (g.mag % 3) == 0)) tracers_.push_back({o + rt * .12 - u2 * .1 + d * .6, end, .06f});
  }
  if (g.mag <= 0) startReload();
}
void Life::explode(const glm::dvec3& p, int ex, bool byPlayer) {
  elExplosion(p);
  const ExplDef& E = EXPLS[std::clamp(ex, 0, NEXPL - 1)];
  // the blocks inside the blast break (the original's R; the quake's crater is capped like the original's 60000)
  const int r = (int)std::ceil(E.R / C), cx = (int)std::floor(p.x / C), cy = (int)std::floor(p.y / C), cz = (int)std::floor(p.z / C); int broken = 0; const int cap = E.R > 5 ? 60000 : 4000;
  for (int y = cy - r; y <= cy + r && broken < cap; y++) for (int z = cz - r; z <= cz + r && broken < cap; z++) for (int x = cx - r; x <= cx + r && broken < cap; x++) {
    const double dd = std::sqrt((double)(x - cx) * (x - cx) + (double)(y - cy) * (y - cy) + (double)(z - cz) * (z - cz)); if (dd > r) continue;
    if (W.blockAt(x, y, z) || W.cGet(x, y, z) > 0) { if (W.breakAt(x, y, z)) broken++; } }
  // who is in the blast
  const double pd = glm::length(io_.pos + glm::dvec3(0, .9, 0) - p);
  if (pd < 30) stat("boom");
  if (pd < E.dmgR) { hurt((float)((E.dmgR - pd) / E.dmgR * E.dmg * 3.2), "الانفجار"); shake_ = .6f + E.scale * .25f; }
  else if (pd < 50 * E.scale) shake_ = std::max(shake_, (float)(.35 * E.scale * (1 - pd / (50 * E.scale))));
  for (auto& m : mobs) { const double d = glm::length(m.p + glm::dvec3(0, .6, 0) - p); if (m.kind == MK_ALLY) continue; if (d < E.dmgR) { m.hp -= (float)((E.dmgR - d) / E.dmgR * E.dmg * (byPlayer ? 1.5 : 1)); m.hurtT = .3f; const glm::dvec3 k = (m.p - p) / std::max(.5, d); m.kx += k.x * 6; m.kz += k.z * 6; m.vy += 5; if (m.hp <= 0) kill(m); } }
  if (E.fire) { std::uniform_real_distribution<double> A(0, 6.283); for (int k = 0; k < 7; k++) { const double a = A(rng_), rr = k ? E.R * (.6 + A(rng_) / 10) : 0; fireZone(p + glm::dvec3(std::cos(a) * rr, 0, std::sin(a) * rr), 1.8f, 10); } }   // thermobaric: the ground burns
  booms_.push_back({p, 0, 1.1f + E.scale * .3f, E.scale}); sound("boom", &p, std::min(1.f, .6f + E.scale * .2f), 1.1f / std::sqrt(E.scale));
  if (pd < 120) flash = std::max(flash, .25f * E.scale * (float)(1 - pd / 120));
}

// ---------------------------------------------------------------- input
bool Life::leftDown(const LifeIO& io) {
  if (dead) return true; const WeaponDef* wd = weapon();
  if (wd) { trig_ = true; if (fireMode_ == 2) { if (burst_ <= 0 && cd_ <= 0) { burst_ = 3; fire(io); burst_--; } } else fire(io); return true; }
  { const double bd = aimOk ? glm::length((glm::dvec3(aimCell) + .5) * C - io.eye) : 6.0; if (elLeft(io, bd)) return true; }
  if (driving()) return true;
  { const int h = P.inv.hot[P.inv.sel]; if ((h == 43 || h == 44 || h == 45 || h == 55 || h == 56 || h == 57 || h == 58 || (h >= 701 && h <= 704) || h == 706) && aimOk) { const Block* eb = W.blockAt(aimCell.x, aimCell.y, aimCell.z);
      if (eb && engineHp(eb->m) > 0 && engModUse(io, true)) return true; } }
  if (trainLeft(io)) return true;
  if (microBreak(io)) return true;
  // a hit on a car (it breaks after a few: back to its item)
  { double tc = 0; const int ci = hitCar(io.eye, glm::dvec3(io.fwd), 4, tc); if (ci >= 0 && rayBlock(io.eye, glm::dvec3(io.fwd), tc) >= tc - .05) { Car& c = cars[ci]; c.hp -= 8; c.hurtT = .25f; sound("bump", &c.p, .5f, 1.3f); P.swing = 1;
      if (c.hp <= 0) { if (c.m) P.dropAt(c.m, 1, c.p + glm::dvec3(0, .8, 0)); else for (auto& q : c.parts) P.dropAt(q.m, 1, c.p + glm::dvec3(0, .8, 0)); cars.erase(cars.begin() + ci); if (drivingCar > ci) drivingCar--; } return true; } }
  // a hit with the hand or a sword: the creature in front, nearer than the block
  double tm = 0; const glm::dvec3 d(io.fwd); const int mi = hitMob(io.eye, d, 3.6, tm); if (mi < 0) return false;
  if (rayBlock(io.eye, d, tm) < tm - .05) return false;
  Mob& m = mobs[mi]; const int h = P.inv.hot[P.inv.sel]; float dmg = 1;
  switch (h) { case 372: case 378: dmg = 4; break; case 114: dmg = 5; break; case 106: dmg = 6; break; case 107: dmg = 7; break; case 385: dmg = 8; break; case 110: case 111: case 116: dmg = 4.5f; break; default: break; }
  m.hp -= dmg * (1 + .1f * lvMul(0)); m.hurtT = .3f; m.kx += d.x * 5; m.kz += d.z * 5; m.vy = std::max(m.vy, 4.0); if (!MD[m.kind].hostile) { m.st = 2; m.t = 5; }
  sound(dmg > 1 ? "hitmob" : "punch", &m.p, .7f); P.swing = 1; if (m.hp <= 0) kill(m); return true;
}
void Life::leftUp() { trig_ = false; }
// two doors side by side facing the same way: a double door (the original's doorPartner)
bool doorPair(const Block& a, const Block& b) { if (!(b.m >= 51 && b.m <= 54) || (a.r & 1) != (b.r & 1) || a.y != b.y || a.s != b.s || (a.x == b.x && a.z == b.z)) return false;
  return (a.r & 1) ? (a.x == b.x && std::abs(a.z - b.z) == a.s) : (a.z == b.z && std::abs(a.x - b.x) == a.s); }
bool Life::rightDown(const LifeIO& io, bool aimBlock, double blockDist) {
  if (dead) return true; const int h = P.inv.hot[P.inv.sel];
  if (driving()) return true;
  { const int k = h == 43 || h == 44 || h == 45 || h == 55 || h == 56 || h == 57 || h == 58; const Block* eb = aimOk && aimBlock ? W.blockAt(aimCell.x, aimCell.y, aimCell.z) : nullptr;   // an engine's mods
    if (k || (((h >= 701 && h <= 704) || h == 706) && eb && engineHp(eb->m) > 0)) if (engModUse(io, false)) return true; }
  if (microPlace(io)) return true;   // 1, 5 or 10 cm pieces
  if (aimBlock && tiltPlace(io)) return true;   // a cube on a ramp's slope
  if (seaRight(io, aimBlock, blockDist)) return true;
  if ((h == 13 || h == 136 || h == 137) && aimBlock) { const Block* hb = W.blockAt(aimCell.x, aimCell.y, aimCell.z);   // a wheel straight on the body: hard (once a minute)
    if (!(hb && (hb->m == 46 || hb->m == 47 || hb->m == 717 || hb->m == 718)) && seaClock_ - wheelTipT_ > 60) { wheelTipT_ = seaClock_; P.say("الكفر بدون تعليق يكون قاسي: ركّب قطعة التعليق أول، بعدين الكفر عليها"); } }
  if (aimBlock && sgUse(aimCell.x, aimCell.y, aimCell.z)) return true;   // a crystal into the Stargate's base
  { double tm = 0; const int mi = hitMob(io.eye, glm::dvec3(io.fwd), 4, tm); if (mi >= 0 && mobs[mi].kind == MK_VILL && (!aimBlock || tm < blockDist)) { vOpen(mobs[mi]); return true; } }   // talk to a villager
  if (trainRight(io, aimBlock, blockDist)) return true;
  if ((h == 708 || h == 709) && useMed(h)) return true;   // the bandage, the blood syringe
  if (h == 142 && useInjector()) return true;
  if (wearArmor(h)) return true;
  if (h == 67) { double tc = 0; const int ci = hitCar(io.eye, glm::dvec3(io.fwd), 4, tc); if (ci >= 0 && (!aimBlock || tc < blockDist)) return carRepair(ci); }   // an iron ingot mends a car's engine
  if (h == ids::SEEDS && aimOk && aimBlock) { if (const Block* b = W.blockAt(aimCell.x, aimCell.y, aimCell.z)) return plantSeed(*b, aimNy); }   // the injector (a needle head and the serums you carry)
  if (aimOk && aimBlock && boatAssemble(aimCell)) return true;   // a helm: what you built round it on the water becomes a boat
  // the lift (or its controller): what you built on it becomes a vehicle (a seat, wheels and an engine needed)
  if (aimOk && aimBlock && h != 635) { const Block* b0 = W.blockAt(aimCell.x, aimCell.y, aimCell.z);
    if (b0 && (b0->m == LIFT || b0->m == 38)) { Block lift = *b0; bool ok = b0->m == LIFT;
      if (!ok) { double best = 1e18; for (const Chunk* ch : W.loaded()) for (size_t i = 1; i < ch->b.size(); i++) { const Block& q = ch->b[i]; if (q.s <= 0 || q.m != LIFT || q.hid) continue;
            const double d = glm::length(glm::dvec3(q.x - b0->x, q.y - b0->y, q.z - b0->z)) * C; if (d < 16 && d < best) { best = d; lift = q; ok = true; } } }
      if (!ok) { P.say("ما فيه رافعة قريبة"); return true; }
      return liftToVehicle(lift, io); } }
  // an open door in front: it closes (if nobody stands in it)
  { const int di = hitDoor(io.eye, glm::dvec3(io.fwd), aimBlock ? std::min(blockDist, 4.0) : 4.0); if (di >= 0) { const Block& b = doors[di].b;
      const double x0 = b.x * C, x1 = (b.x + b.s) * C, z0 = b.z * C, z1 = (b.z + b.s) * C, y0 = b.y * C, y1 = (b.y + (b.sy ? b.sy : b.s)) * C;
      if (io.pos.x + .3 > x0 && io.pos.x - .3 < x1 && io.pos.z + .3 > z0 && io.pos.z - .3 < z1 && io.pos.y + 1.8 > y0 && io.pos.y < y1) { P.say("ابتعد عن الباب لتغلقه"); return true; }
      const Block shut = b; W.place(b.x, b.y, b.z, b.s, b.m, b.sy, b.r); doors.erase(doors.begin() + di);
      for (size_t k = 0; k < doors.size(); k++) if (doorPair(shut, doors[k].b)) { const Block o = doors[k].b; W.place(o.x, o.y, o.z, o.s, o.m, o.sy, o.r); doors.erase(doors.begin() + k); break; }   // a double door shuts together
      sound("place", &io.pos, .6f, .8f); return true; } }
  if (aimOk && aimBlock) { const Block* b0 = W.blockAt(aimCell.x, aimCell.y, aimCell.z);
    if (b0 && b0->m >= 51 && b0->m <= 54 && h != 635) { Block b = *b0; if (W.breakAt(b.x, b.y, b.z)) { doors.push_back({b});   // open the door (and its other half)
        for (int sgn = -1; sgn <= 1; sgn += 2) { const int px = b.x + ((b.r & 1) ? 0 : sgn * b.s), pz = b.z + ((b.r & 1) ? sgn * b.s : 0); const Block* q = W.blockAt(px, b.y, pz);
          if (q && doorPair(b, *q)) { const Block o = *q; if (W.breakAt(o.x, o.y, o.z)) doors.push_back({o}); break; } }
        sound("place", &io.pos, .6f, 1.2f); } return true; }
  }
  if (elWireRight(io, aimBlock, blockDist)) return true;
  if (elUse(io, aimBlock)) return true;
  if ((h == 39 || h == 41 || h == 42) && aimBlock) { const glm::dvec3 at = io.eye + glm::dvec3(io.fwd) * std::max(0.0, blockDist - .05); Car c = designCar(h == 39, std::round(io.yaw / (PI / 2)) * (PI / 2)); c.p = glm::dvec3(at.x, at.y, at.z) + glm::dvec3(io.fwd.x, 0, io.fwd.z) * 2.5;
    const double g = floorBelow(c.p.x, c.p.y + 1, c.p.z, 4); if (g > -1e8) c.p.y = g; c.yaw = io.yaw; cars.push_back(c); if (P.mode == Mode::Survival) P.inv.take(h, 1); sound("place", &c.p, .8f, .7f); return true; }
  if (weapon()) { adsHeld_ = true; return true; }
  if (((h >= 625 && h <= 693) || invIsEgg(h)) && aimBlock) { const glm::dvec3 at = io.eye + glm::dvec3(io.fwd) * std::max(0.0, blockDist - .1); if (useEgg(h, glm::dvec3(at.x, at.y, at.z))) { if (P.mode == Mode::Survival) P.inv.take(h, 1); return true; } }
  if (P.mode == Mode::Survival) {
    const int fv = foodOf(h);
    if (fv > 0) { if (food >= 98) { P.inv.take(h, 1); wgt = std::min(1.f, wgt + .06f); P.say("أكلت وأنت شبعان · وزنك يزيد (" + shapeName(wgt, mus) + ")"); return true; } P.inv.take(h, 1); stat("eat"); food = std::min(100.f, food + fv); poo = std::min(100.f, poo + fv * .25f); hp = std::min(100.f, hp + (h == 65 ? 10.f : 3.f)); sound("eat", nullptr, .8f);
      if (h == 135 && std::uniform_real_distribution<double>(0, 1)(rng_) < .6) { food = std::max(0.f, food - 8); P.say("اللحم المتعفن خرّب معدتك… جوعك زاد"); }
      else if (h == 64 || h == 129 || h == 131 || h == 448) P.say("أكلت لحمًا نيئًا… الأفضل تطبخه"); return true; }
    if (!h || h == 413) {   // drink: water within reach (or standing in it)
      bool near = io.inWater; for (double t = .3; t <= 3 && !near; t += .15) { const glm::dvec3 q = io.eye + glm::dvec3(io.fwd) * t; if (W.waterAt((int)std::floor(q.x / C), (int)std::floor(q.y / C), (int)std::floor(q.z / C))) near = true; if (aimBlock && t > blockDist) break; }
      if (near) { if (water >= 98) P.say("أنت مرتوي"); else { water = std::min(100.f, water + 25); pee = std::min(100.f, pee + 12); sound("splash", nullptr, .6f); P.say("شربت ماء"); } return true; } }
  }
  return false;
}
void Life::rightUp() { adsHeld_ = false; }
void Life::sleepAsk(const LifeIO&) {
  const double s = std::sin(2 * PI * (tod - 0.25)); if (s > -.02) { P.say("تقدر تنام بالليل بس"); return; }
  for (auto& m : mobs) if (MD[m.kind].hostile && std::hypot(m.p.x - io_.pos.x, m.p.z - io_.pos.z) < 12) { P.say("ما تقدر تنام والأعداء قريبين"); return; }
  tod = 0.255; day++; stat("sleep"); P.say("صباح الخير");
}
bool Life::key(int k, const LifeIO& io) {
  if (am_.open && ammoKey(k)) return true;
  if (dead) { if (k == SDLK_RETURN || k == SDLK_SPACE) { respawnAsked = true; return true; } return true; }
  if (zr && k == SDLK_f) { zrBuy(); return true; }
  if (remoteHeld() && (k == SDLK_UP || k == SDLK_DOWN)) { liftDir = k == SDLK_UP ? 1 : -1; return true; }   // the lift's remote: ↑ raise, ↓ lower (held)
  if (k == SDLK_g && remoteHeld()) { liftDetach(io); return true; }
  if (k == SDLK_t && !driving()) { eatAuto(); return true; }   // T eats (the trophies: the game's menu)
  if (k == SDLK_v && !driving()) { camView = camView == 0 ? 1 : 0; return true; }   // V: from your eyes / from behind
  if (k == SDLK_u && !driving()) { relieve(); return true; }
  if (k == SDLK_h && !driving() && injHave() && P.mode == Mode::Survival) { injOpen = !injOpen; return true; }
  if (inCar() && (k == SDLK_e || k == SDLK_h || k == SDLK_r || k == SDLK_q || k == SDLK_UP || k == SDLK_DOWN || k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_g)) { driveKey(k, true); return true; }
  if (k == SDLK_k) { const WeaponDef* w = weapon(); if (!w) { P.say("امسك سلاح عشان تخصصه (K)"); return true; } { const int cl = std::clamp(w->cls, 0, 13); bool any = false; for (int q = 0; q < 5; q++) if (smithFits(cl, q)) any = true; if (w->launcher || !any) { P.say(w->launcher ? std::string("القاذف ما يركب عليه قطع") : std::string(w->name) + ": ما يركب عليه قطع"); return true; } } smOpen = !smOpen; adsHeld_ = false; trig_ = false; sound("click", nullptr, .6f, smOpen ? 1.5f : .9f); return true; }
  if (k == SDLK_l) { if (const WeaponDef* w = weapon()) { GunState& g = gunOf(w); if (g.att[3] >= 0) { g.dev = !g.dev; sound("click", nullptr, .6f, 2.f); P.say(std::string(g.att[3] == 10 ? "الليزر " : "الكشاف ") + (g.dev ? "شغّال" : "طافي")); return true; } P.say("ما في ليزر أو كشاف على السلاح · K تركّبه"); return true; } lvOpen = !lvOpen; return true; }
  if (inTrain() && (k == SDLK_LSHIFT || k == SDLK_RSHIFT)) { trainExit(); return true; }
  if (inTrain() && k == SDLK_g) { cplOpen = !cplOpen; return true; }   // G: the train's panel (couple, hand brakes, cargo, uncouple)
  if (inTrain() && k == SDLK_f) { cplOpen = false; trainExit(); return true; }
  if (k == SDLK_f && !inCar() && !inTrain()) { const double bd = aimOk ? glm::length((glm::dvec3(aimCell) + .5) * C - io.eye) : 1e9; if (trainF(io, bd)) return true; }
  // F: into the car you look at (within 4 m), and F again out of it
  if (k == SDLK_f && !inCar() && !inTrain()) { double tc = 0; const int ci = hitCar(io.eye, glm::dvec3(io.fwd), 4, tc);
    const double bd = aimOk ? glm::length((glm::dvec3(aimCell) + .5) * C - io.eye) : 1e9; if (ci >= 0 && tc < bd + .3) { drivingCar = ci; enterYaw_ = true; stat("drives"); cars[ci].partTold = false; P.say(cars[ci].boat ? boatHello(cars[ci]) : "بالسيارة: E تشغّل المحرك · السهم تحت لين D · W تمشي · S تفرمل · Space فرامل (ضغطة: فرامل اليد) · H البوري · ← → الوضع · F تنزل"); sound("click", nullptr, .5f, .8f); return true; } }
  if (inCar() && k == SDLK_f) {   // out of the car, beside the driver's door
    Car& c = cars[drivingCar]; const double cy = std::cos(c.yaw), sy = std::sin(c.yaw), side = c.m == 39 ? -1.7 : -1.9; glm::dvec3 p(c.p.x + cy * side, c.p.y + 1, c.p.z - sy * side);
    const double g = floorBelow(p.x, p.y + 1, p.z, 6); exitTo_ = glm::dvec3(p.x, g > -1e8 ? g : c.p.y, p.z); exitAsk_ = true; drivingCar = -1; return true; }
  const WeaponDef* wd = weapon();
  if (k == SDLK_r && wd) { gunR(); return true; }
  if (k == SDLK_i && wd) { gunInspect(); return true; }
  if ((k == SDLK_PAGEUP || k == SDLK_PAGEDOWN) && wd && !wd->launcher) { GunState& g = gunOf(wd); static const int Z[10] = {25, 50, 100, 150, 200, 300, 400, 500, 600, 800}; int i = 2; const int z = (int)gunZero(wd, g);   // the zeroing
    for (int q = 0; q < 10; q++) if (Z[q] == z) i = q; i = std::clamp(i + (k == SDLK_PAGEUP ? 1 : -1), 0, 9); g.zero = Z[i]; sound("click", nullptr, .5f, 2.f); P.say("التصفير: " + std::to_string(g.zero) + " م"); return true; }
  if (k == SDLK_n && wd && (wd->flags & 8)) { P.say("اضغط R وتختار نوع القذيفة"); return true; }
  if (k == SDLK_n && wd) { static const int order[6] = {1, 2, 0, 3, 4, 5}; (void)order; const int m0 = wd->mode;
    if (m0 == 1 || m0 == 2) { fireMode_ = fireMode_ == 1 ? 0 : fireMode_ == 0 && m0 == 2 ? 2 : fireMode_ == 2 ? 1 : 1; P.say(std::string("وضع الإطلاق: ") + (fireMode_ == 1 ? "آلي" : fireMode_ == 2 ? "رشقة" : "طلقة طلقة")); } else P.say(std::string(wd->name) + ": " + (m0 == 0 ? "طلقة طلقة" : "آلي") + " فقط"); return true; }
  (void)io; return false;
}
float Life::fovMul() const { const WeaponDef* wd = weapon(); if (!wd) return 1; auto it = guns_.find(wd->m); const float z = it != guns_.end() ? gstat(wd, it->second).zoom : wd->zoom; return 1.f / (1.f + (z - 1.f) * ads_); }
bool Life::scoped() const { const WeaponDef* wd = weapon(); if (!wd || ads_ <= .85f) return false; auto it = guns_.find(wd->m); return it != guns_.end() ? it->second.att[0] == 3 : wd->scope != 0; }

// ---------------------------------------------------------------- drawing in the world
// the player's body (seen in third person): knees and elbows bend, the head follows the look, the weapon in both hands
void Life::drawPlayer(CpuPart& cp) { if (!hasAlt && g_voxOn && !g_vox.empty()) { drawVoxFigure(cp, io_.pos, io_.yaw, io_.pitch, walkPh_, io_.sneak, weapon() != nullptr, hurtFlash > .3f ? 1.f : 0.f); return; }
  CharLook L = hasAlt ? alt : g_look; if (!hasAlt) L.outfit = outfitWorn(); if (inf > 60) L.eyes = 0xd01818; drawFigure(cp, io_.pos, io_.yaw, io_.pitch, L, walkPh_, io_.sneak, weapon() != nullptr, hurtFlash > .3f ? .6f : 0.f); }
void Life::figureForBag(CpuPart& cp, float yaw, float pitch) {
  const glm::dvec3 at = g_anchor;   // relA(at) = 0: the figure at the origin
  if (!hasAlt && g_voxOn && !g_vox.empty()) { drawVoxFigure(cp, at, yaw, pitch, 0, false, false, 0); return; }
  CharLook L = hasAlt ? alt : g_look; if (!hasAlt) L.outfit = outfitWorn(); const bool keep = figGunReal_; figGunReal_ = true;   // no gun box in the bag
  drawFigure(cp, at, yaw, pitch, L, 0, false, false, 0); figGunReal_ = keep;
}
// a player's figure (you in third person, the others when playing together): legs with knees, arms with elbows, the gun, the head following the view
// the built character: every block goes with its part (the legs swing from the hips, the arms from the shoulders, the head turns with the look)
void Life::drawVoxFigure(CpuPart& cp, const glm::dvec3& pos, double yaw, double pitchD, float walkPh_, bool sneak, bool armedNow, float hurtK) {
  const float sw = std::sin(walkPh_) * .55f, crouch = sneak ? .14f : 0.f, pit = (float)pitchD;
  const glm::mat4 M = glm::translate(glm::mat4(1), relA(pos)) * glm::rotate(glm::mat4(1), (float)yaw, glm::vec3(0, 1, 0)) * glm::translate(glm::mat4(1), glm::vec3(0, -crouch, 0));
  auto rotX = [](glm::vec3 pv, float a) { return glm::translate(glm::mat4(1), pv) * glm::rotate(glm::mat4(1), a, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), -pv); };
  glm::mat4 PM[6]; PM[0] = rotX({0, .75f, 0}, -sw - crouch * 2); PM[1] = rotX({0, .75f, 0}, sw - crouch * 2); PM[2] = glm::mat4(1);
  PM[3] = rotX({0, 1.35f, 0}, armedNow ? -1.35f - pit : sw * .8f); PM[4] = rotX({0, 1.35f, 0}, armedNow ? -1.35f - pit : -sw * .8f); PM[5] = rotX({0, 1.4f, 0}, -pit * .8f);
  for (const CharVox& v : g_vox) { const float h = v.s * .05f; cbox(cp, {(v.x + v.s * .5f) * .05f, (v.y + v.s * .5f) * .05f, (v.z + v.s * .5f) * .05f}, {h, h, h}, v.c, M * PM[v.part], hurtK); }
}
// a creature's own model: its pieces on the same six parts as a person (legs swing, arms out for the zombies, the head still)
void Life::drawVoxModel(CpuPart& cp, const std::vector<MobVox>& vox, const glm::dvec3& pos, double yaw, float ph, bool armsOut, float hurtK, float scale) {
  const float sw = std::sin(ph) * .55f; const glm::mat4 M = glm::translate(glm::mat4(1), relA(pos)) * glm::rotate(glm::mat4(1), (float)yaw, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1), glm::vec3(scale));
  auto rotX = [](glm::vec3 pv, float a) { return glm::translate(glm::mat4(1), pv) * glm::rotate(glm::mat4(1), a, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), -pv); };
  glm::mat4 PM[6]; PM[0] = rotX({0, .75f, 0}, -sw); PM[1] = rotX({0, .75f, 0}, sw); PM[2] = glm::mat4(1); PM[3] = rotX({0, 1.35f, 0}, armsOut ? -1.45f + sw * .15f : sw * .8f); PM[4] = rotX({0, 1.35f, 0}, armsOut ? -1.45f - sw * .15f : -sw * .8f); PM[5] = glm::mat4(1);
  for (const MobVox& q : vox) { const CharVox& v = q.v; const float h = v.s * .05f; cbox(cp, {(v.x + v.s * .5f) * .05f, (v.y + v.s * .5f) * .05f, (v.z + v.s * .5f) * .05f}, {h, h, h}, v.c, M * PM[v.part], hurtK); }
}
void Life::drawFigure(CpuPart& cp, const glm::dvec3& pos, double yaw, double pitchD, const CharLook& L0, float walkPh_, bool sneak, bool armedNow, float hurtK) {
  CharLook L = L0; const Outfit* O = L.outfit > 0 && L.outfit < 7 ? &OUTFITS[L.outfit] : nullptr;   // a shop outfit: camouflage, a vest and a helmet
  if (O) { L.shirt = O->c[0]; L.pants = O->c[1]; L.shoes = 0x1b1b1b; }
  const glm::vec3 base = relA(pos); const float sw = std::sin(walkPh_) * .55f, crouch = sneak ? .14f : 0.f;
  const glm::mat4 M = glm::translate(glm::mat4(1), base) * glm::rotate(glm::mat4(1), (float)yaw, glm::vec3(0, 1, 0));
  auto B = [&](glm::vec3 c, glm::vec3 sz, uint32_t col, const glm::mat4& Lm = glm::mat4(1)) { cbox(cp, c, sz, col, M * Lm, hurtK); };
  auto rotX = [](glm::vec3 pv, float a) { return glm::translate(glm::mat4(1), pv) * glm::rotate(glm::mat4(1), a, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), -pv); };
  for (int i = 0; i < 2; i++) { const float X = i ? .12f : -.12f, a = (i ? sw : -sw), knee = std::max(0.f, (i ? -1.f : 1.f) * std::sin(walkPh_)) * .9f + crouch * 3;   // legs: hip, then the knee
    const glm::mat4 hip = rotX({X, .84f - crouch, 0}, a - crouch * 2), kn = hip * rotX({X, .46f - crouch, 0}, knee);
    B({X, .66f - crouch, 0}, {.2f, .38f, .22f}, L.pants, hip); B({X, .27f - crouch, 0}, {.19f, .38f, .2f}, L.pants, kn); B({X, .05f - crouch, -.03f}, {.21f, .1f, .28f}, L.shoes, kn);
    if (O) { B({X + .03f, .72f - crouch, -.112f}, {.1f, .1f, .01f}, O->c[2], hip); B({X - .04f, .56f - crouch, .112f}, {.08f, .12f, .01f}, O->c[3], hip); B({X, .3f - crouch, -.102f}, {.12f, .08f, .01f}, O->c[3], kn); } }
  const float ty = .84f - crouch; B({0, ty + .28f, 0}, {.5f, .56f, .26f}, L.shirt);
  if (O) {   // the camouflage's patches, the tactical vest with its pouches
    B({-.13f, ty + .44f, -.132f}, {.12f, .08f, .01f}, O->c[2]); B({.15f, ty + .12f, -.132f}, {.1f, .1f, .01f}, O->c[3]); B({.1f, ty + .4f, .132f}, {.14f, .08f, .01f}, O->c[2]); B({-.12f, ty + .14f, .132f}, {.1f, .1f, .01f}, O->c[3]);
    B({0, ty + .3f, 0}, {.52f, .4f, .3f}, O->v); for (float x : {-.15f, 0.f, .15f}) B({x, ty + .2f, -.16f}, {.11f, .12f, .04f}, O->c[3]); }
  const bool wd = armedNow; const float pit = (float)pitchD;
  for (int i = 0; i < 2; i++) { const float X = i ? .34f : -.34f; const float a = wd ? -1.35f - pit : (i ? -sw : sw) * .8f, el = wd ? (i ? -.5f : -.2f) : -.25f - std::fabs(sw) * .3f;   // arms: shoulder, then the elbow
    const glm::mat4 sh = rotX({X, ty + .52f, 0}, a), elb = sh * rotX({X, ty + .26f, 0}, el);
    B({X, ty + .39f, 0}, {.16f, .28f, .17f}, L.shirt, sh); B({X, ty + .13f, 0}, {.15f, .28f, .16f}, L.skin, elb); }
  if (wd && !figGunReal_) { const glm::mat4 g = rotX({0, ty + .5f, 0}, -pit); B({.05f, ty + .48f, -.55f}, {.08f, .12f, .7f}, 0x1c1c1c, g); B({.05f, ty + .38f, -.45f}, {.06f, .18f, .08f}, 0x1c1c1c, g); }
  const glm::mat4 hd = rotX({0, ty + .58f, 0}, -pit * .8f);
  B({0, ty + .77f, 0}, {.38f, .38f, .38f}, L.skin, hd);
  if (O) { B({0, ty + .99f, .01f}, {.44f, .12f, .44f}, O->h, hd); B({0, ty + .9f, .2f}, {.44f, .2f, .05f}, O->h, hd); B({-.21f, ty + .9f, 0}, {.03f, .18f, .4f}, O->h, hd); B({.21f, ty + .9f, 0}, {.03f, .18f, .4f}, O->h, hd);   // the helmet
    if (O->ngv) { const size_t v0 = cp.v.size(); B({0, ty + .95f, -.23f}, {.16f, .06f, .06f}, 0x3cff5a, hd); for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; }   // night vision
    if (O->pilot) B({0, ty + .82f, -.2f}, {.3f, .08f, .02f}, 0x222233, hd); }   // the pilot's goggles
  else { B({0, ty + .97f, .02f}, {.4f, .06f, .4f}, L.hair, hd); B({0, ty + .82f, .19f}, {.4f, .3f, .04f}, L.hair, hd); }
  B({-.085f, ty + .8f, -.192f}, {.07f, .05f, .01f}, L.eyes, hd); B({.085f, ty + .8f, -.192f}, {.07f, .05f, .01f}, L.eyes, hd); B({0, ty + .68f, -.192f}, {.1f, .025f, .01f}, 0x7a4a3a, hd);
}
void Life::draw(pge::Frame& f) {
  CpuPart cp;
  if (camView != 0 && !driving() && !dead) {
    // the weapon in your hands as you see it from outside: its real model (the first person's), held where the arms reach
    const WeaponDef* wd = weapon(); figGunReal_ = false;
    if (wd) { GunState& g = gunOf(wd); const std::string sig = std::to_string(wd->m) + ":" + std::to_string(g.att[0]) + "." + std::to_string(g.att[1]) + "." + std::to_string(g.att[2]) + "." + std::to_string(g.att[3]) + "." + std::to_string(g.att[4]);
      HeldMesh& hm = held_[sig]; if (!hm.built) { hm.built = true; heldBuild(hm, wd, &g); }
      if (hm.ok) { figGunReal_ = true; const float ty = .84f - (io_.sneak ? .14f : 0.f), pit = (float)io_.pitch;
        const glm::mat4 M = glm::translate(glm::mat4(1), relA(io_.pos)) * glm::rotate(glm::mat4(1), (float)io_.yaw, glm::vec3(0, 1, 0)) * glm::translate(glm::mat4(1), glm::vec3(0, ty + .5f, 0)) * glm::rotate(glm::mat4(1), -pit, glm::vec3(1, 0, 0))
                            * glm::translate(glm::mat4(1), glm::vec3(.06f, -.04f, wd->fx == 'm' || wd->fx == 't' ? -.32f : -.36f));
        pge::VoxelDraw v; v.vao = hm.gp.vao; v.count = hm.gp.count; v.offset = glm::vec3(0); v.model = M; v.castShadow = true; v.visible = true; const glm::vec3 c = relA(io_.pos); v.mn = c - glm::vec3(3); v.mx = c + glm::vec3(3); if (v.vao && v.count) f.voxels.push_back(v);
        if (hm.spin) { pge::VoxelDraw b2 = v; b2.vao = hm.gp2.vao; b2.count = hm.gp2.count; b2.model = M * glm::translate(glm::mat4(1), glm::vec3(0, hm.axisY, 0)) * glm::rotate(glm::mat4(1), barrelA_, glm::vec3(0, 0, 1)); if (b2.vao && b2.count) f.voxels.push_back(b2); } } }
    drawPlayer(cp); figGunReal_ = false; }
  trainDraw(cp, f);
  seaDraw(cp);
  liftDraw(cp);
  for (const Remote& r : remotes) if (r.has) drawFigure(cp, r.p, r.yaw, r.pitch, r.look, r.ph, r.sneak, r.armed, 0);
  for (const Mob& m : mobs) {
    if (m.turned >= 0 && m.turned < (int)turned_.size()) { CharLook L = turned_[m.turned].look; L.skin = 0x7d8a6a; L.eyes = 0xd01818; drawFigure(cp, m.p, m.yaw, 0, L, m.ph, false, false, m.hurtT > 0 ? 1.f : 0.f); continue; }   // your old character, a zombie now
    const glm::vec3 base = relA(m.p); const float sw = std::sin(m.ph) * .6f, hurtK = m.hurtT > 0 ? 1.f : 0.f, s = (m.kind == MK_BRUTE ? 1.28f : m.kind == MK_HEAVY ? 1.25f : 1.f) * m.scale;
    const InvMob* IM = m.inv >= 0 && m.inv < (int)inventions().mobs.size() ? &inventions().mobs[m.inv] : nullptr;
    { const auto& MV = mobVoxes(); auto it = IM ? MV.find("i:" + IM->name) : MV.end(); if (it == MV.end()) it = MV.find("k" + std::to_string(m.kind));
      if (it != MV.end()) { drawVoxModel(cp, it->second, m.p, m.yaw, m.ph, MD[m.kind].hostile && m.kind != MK_ARCHER && m.kind != MK_MERC, hurtK, s); continue; } }
    glm::mat4 M = glm::translate(glm::mat4(1), base) * glm::rotate(glm::mat4(1), (float)m.yaw, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1), glm::vec3(s));
    auto B = [&](glm::vec3 c, glm::vec3 sz, uint32_t col, const glm::mat4& L = glm::mat4(1)) { if (IM) { const int l = (((col >> 16) & 255) + ((col >> 8) & 255) + (col & 255)) / 3; const uint32_t t = l > 140 ? IM->col2 : IM->col;   // its own colours, by how light each part was
        auto ch = [&](int sh) { return std::clamp((int)(((t >> sh) & 255) * (.55f + l / 255.f * .6f)), 0, 255); }; col = (uint32_t)(ch(16) << 16 | ch(8) << 8 | ch(0)); } cbox(cp, c, sz, col, M * L, hurtK); };
    auto leg = [&](glm::vec3 pivot, float a) { return glm::translate(glm::mat4(1), pivot) * glm::rotate(glm::mat4(1), a, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), -pivot); };
    switch (m.kind) {
      case MK_SHEEP: B({0, .62f, 0}, {.62f, .5f, .95f}, 0xefede6); B({0, .9f, 0}, {.5f, .12f, .8f}, 0xefede6);
        B({0, .78f, -.58f}, {.3f, .3f, .34f}, 0x3b3633); B({0, .92f, -.5f}, {.34f, .14f, .24f}, 0xefede6); B({-.09f, .82f, -.755f}, {.04f, .05f, .02f}, 0x111111); B({.09f, .82f, -.755f}, {.04f, .05f, .02f}, 0x111111);
        { const float X[4] = {-.18f, .18f, -.18f, .18f}, Z[4] = {-.3f, -.3f, .3f, .3f}; for (int i = 0; i < 4; i++) { const glm::mat4 L = leg({X[i], .4f, Z[i]}, (i == 0 || i == 3) ? sw : -sw); B({X[i], .36f, Z[i]}, {.14f, .12f, .14f}, 0xefede6, L); B({X[i], .16f, Z[i]}, {.11f, .32f, .11f}, 0x3b3633, L); } } break;
      case MK_COW: B({0, .95f, 0}, {.7f, .6f, 1.15f}, 0x4a3528); B({.18f, 1.1f, .1f}, {.34f, .26f, .4f}, 0xf2efe8); B({-.2f, .85f, -.2f}, {.3f, .24f, .3f}, 0xf2efe8);
        B({0, 1.05f, -.68f}, {.42f, .4f, .36f}, 0x4a3528); B({0, .95f, -.88f}, {.3f, .16f, .08f}, 0xe8c3b0); B({-.17f, 1.29f, -.68f}, {.06f, .12f, .06f}, 0xe8e3d0); B({.17f, 1.29f, -.68f}, {.06f, .12f, .06f}, 0xe8e3d0);
        B({-.11f, 1.1f, -.865f}, {.05f, .05f, .02f}, 0x111111); B({.11f, 1.1f, -.865f}, {.05f, .05f, .02f}, 0x111111);
        { const float X[4] = {-.22f, .22f, -.22f, .22f}, Z[4] = {-.4f, -.4f, .4f, .4f}; for (int i = 0; i < 4; i++) { const glm::mat4 L = leg({X[i], .65f, Z[i]}, (i == 0 || i == 3) ? sw : -sw); B({X[i], .32f, Z[i]}, {.18f, .65f, .18f}, 0x3a2a20, L); B({X[i], .03f, Z[i]}, {.19f, .08f, .19f}, 0x1a1a1a, L); } } break;
      case MK_CHICKEN: B({0, .42f, 0}, {.34f, .32f, .42f}, 0xf4f4f0); B({-.19f, .44f, 0}, {.06f, .2f, .24f}, 0xe8e8e2); B({.19f, .44f, 0}, {.06f, .2f, .24f}, 0xe8e8e2);
        B({0, .64f, -.2f}, {.2f, .24f, .18f}, 0xf4f4f0); B({0, .62f, -.32f}, {.16f, .06f, .1f}, 0xe0a020); B({0, .54f, -.3f}, {.08f, .08f, .04f}, 0xd02020); B({-.07f, .69f, -.295f}, {.04f, .04f, .02f}, 0x111111); B({.07f, .69f, -.295f}, {.04f, .04f, .02f}, 0x111111);
        for (int i = 0; i < 2; i++) { const float X = i ? .08f : -.08f; const glm::mat4 L = leg({X, .26f, 0}, i ? sw : -sw); B({X, .13f, 0}, {.04f, .26f, .04f}, 0xe0a020, L); B({X, 0.01f, -.03f}, {.12f, .02f, .12f}, 0xe0a020, L); } break;
      case MK_VILL: villDraw(cp, m, M, hurtK, sw); break;
      case MK_DRAGON: drgDraw(cp, m); break;
      case MK_JINN: {   // black as the dark itself, two glowing white eyes
        const uint32_t bk = 0x060606; B({0, 1.08f, 0}, {.5f, .62f, .26f}, bk); B({0, 1.6f, 0}, {.4f, .4f, .4f}, 0x080808);
        { const size_t v0 = cp.v.size(); B({-.085f, 1.62f, -.205f}, {.08f, .036f, .01f}, 0xffffff); B({.085f, 1.62f, -.205f}, {.08f, .036f, .01f}, 0xffffff); for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; }
        for (int i = 0; i < 2; i++) { const float X = i ? .13f : -.13f; const glm::mat4 L = leg({X, .78f, 0}, (i ? sw : -sw) * .6f); B({X, .39f, 0}, {.22f, .78f, .22f}, bk, L); }
        const glm::mat4 arm = glm::translate(glm::mat4(1), glm::vec3(0, 1.32f, 0)) * glm::rotate(glm::mat4(1), m.stk == 1 ? -.05f : -1.2f + std::sin(m.ph * .7f) * .1f, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), glm::vec3(0, -1.32f, 0));
        B({-.34f, 1.02f, 0}, {.18f, .68f, .18f}, bk, arm); B({.34f, 1.02f, 0}, {.18f, .68f, .18f}, bk, arm); break; }
      case MK_CRAWLER: B({0, .32f, .1f}, {.5f, .26f, .6f}, 0x2e5a7a); B({0, .4f, -.38f}, {.4f, .36f, .36f}, 0x5f9a4a); B({-.09f, .44f, -.565f}, {.09f, .06f, .01f}, 0x111111); B({.09f, .44f, -.565f}, {.09f, .06f, .01f}, 0x111111);
        for (int i = 0; i < 2; i++) { const float X = i ? .3f : -.3f; B({X, .12f, -.35f + (i ? sw : -sw) * .15f}, {.18f, .18f, .6f}, 0x5f9a4a); } B({0, .15f, .55f}, {.42f, .2f, .3f}, 0x3b3a8a); break;
      case MK_MERC: case MK_HEAVY: case MK_ALLY: {   // armed humans: camo or dark armour, a balaclava / helmet, the rifle held forward; the cast in their own clothes
        const bool hv = m.kind == MK_HEAVY, al = m.kind == MK_ALLY; static const uint32_t CS_[4][3] = {{0x4a5a32, 0x3d4a2a, 0xb07a52}, {0xe8e8e4, 0x3a3a44, 0xd6a884}, {0x5b5b3a, 0x3d3d2a, 0x9a6a48}, {0x6a6a5a, 0x4a4a3e, 0xc8946c}};
        const int cs = std::clamp(m.cast, 0, 3); const uint32_t shirt = al ? CS_[cs][0] : hv ? 0x2a2d30 : 0x5b5b3a, pants = al ? CS_[cs][1] : hv ? 0x232528 : 0x3d3d2a, skin = al ? CS_[cs][2] : 0xc89a72, head = al ? CS_[cs][2] : hv ? 0x1e2022 : 0x2b2b2b;
        if (al) { B({0, 1.83f, 0}, {.42f, .1f, .42f}, cs == 0 ? 0x4a5a32 : cs == 2 ? 0x8a1a1a : 0x2a1810); if (cs == 1) B({0, 1.62f, -.205f}, {.3f, .07f, .01f}, 0x222222); }
        B({0, 1.08f, 0}, {.5f, .62f, .28f}, shirt); if (hv) B({0, 1.12f, 0}, {.56f, .5f, .34f}, 0x3a3e42);
        B({0, 1.6f, 0}, {.4f, .42f, .4f}, head); B({0, 1.6f, -.205f}, {.3f, .1f, .01f}, skin); B({-.08f, 1.61f, -.21f}, {.06f, .04f, .01f}, 0x111111); B({.08f, 1.61f, -.21f}, {.06f, .04f, .01f}, 0x111111);
        if (hv) { B({0, 1.83f, 0}, {.46f, .12f, .46f}, 0x30352c); B({0, 1.6f, -.215f}, {.34f, .14f, .02f}, 0x14161a); }
        for (int i = 0; i < 2; i++) { const float X = i ? .13f : -.13f; const glm::mat4 L = leg({X, .78f, 0}, i ? sw : -sw); B({X, .39f, 0}, {.24f, .78f, .24f}, pants, L); B({X, .04f, -.03f}, {.26f, .1f, .3f}, 0x1a1a1a, L); }
        const glm::mat4 armR = glm::translate(glm::mat4(1), glm::vec3(0, 1.32f, 0)) * glm::rotate(glm::mat4(1), -1.35f, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), glm::vec3(0, -1.32f, 0));
        B({-.32f, 1.02f, 0}, {.18f, .62f, .18f}, shirt, armR); B({.32f, 1.02f, 0}, {.18f, .62f, .18f}, shirt, armR);
        B({0, 1.2f, -.55f}, {.08f, .12f, hv ? 1.05f : .85f}, hv ? 0x1c1c1c : 0x5a3a22); B({0, 1.2f, -.95f}, {.04f, .04f, .3f}, 0x1c1c1c); B({0, 1.08f, -.5f}, {.07f, .2f, .1f}, 0x1c1c1c);   // the gun
        if (hv) B({0, 1.06f, -.38f}, {.14f, .14f, .16f}, 0x3a3a2a); break; }
      default: {   // zombies (walker, runner, brute, boomer): the original's zombie, arms out
        const uint32_t shirt = m.kind == MK_RUNNER ? 0x7a2e2e : m.kind == MK_BRUTE ? 0x4a4a4a : m.kind == MK_BOOMER ? 0x6a8a3a : m.kind == MK_ARCHER ? 0x5a4a32 : 0x2e7fb0, skin = m.kind == MK_BOOMER ? 0x8aa04a : 0x5f9a4a;
        const float fat = m.kind == MK_BOOMER ? 1.35f : 1.f; const float fz = m.fuse > 0 ? std::fabs(std::sin(m.fuse * 18)) : 0;
        B({0, 1.08f, 0}, {.5f * fat, .6f, .26f * fat}, fz > .5f ? 0xffffff : shirt); B({0, 1.58f, 0}, {.4f, .4f, .4f}, skin);
        { static const uint32_t ZE[5] = {0x111111, 0xe89a30, 0xf06a2a, 0xff3a2a, 0xff1040}; const uint32_t ec = ZE[std::clamp(m.zl, 1, 5) - 1]; B({-.09f, 1.6f, -.205f}, {.09f, .06f, .01f}, ec); B({.09f, 1.6f, -.205f}, {.09f, .06f, .01f}, ec); } B({0, 1.46f, -.205f}, {.14f, .04f, .01f}, 0x2a4a20);
        for (int i = 0; i < 2; i++) { const float X = i ? .13f : -.13f; const glm::mat4 L = leg({X, .78f, 0}, i ? sw : -sw); B({X, .39f, 0}, {.24f, .78f, .24f}, 0x3b3a8a, L); }
        const float up = m.cl ? 2.7f + std::sin(m.ph) * .25f : 0;   // climbing: the arms reach up the wall
        const glm::mat4 arm = glm::translate(glm::mat4(1), glm::vec3(0, 1.32f, 0)) * glm::rotate(glm::mat4(1), m.cl ? -up : -1.45f + std::sin(m.ph * .7f) * .1f, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), glm::vec3(0, -1.32f, 0));
        B({-.36f, 1.02f, 0}, {.2f, .66f, .2f}, skin, arm); B({.36f, 1.02f, 0}, {.2f, .66f, .2f}, skin, arm);
        if (m.kind == MK_ARCHER) {   // the quiver on its back, the bow in its left hand (bent while it draws)
          B({.12f, 1.2f, .19f}, {.14f, .5f, .12f}, 0x5a3a22); for (int k = 0; k < 3; k++) B({.06f + k * .04f, 1.5f, .19f}, {.02f, .16f, .02f}, 0xd8d0b8);
          const float bend = m.draw > 0 ? .06f : 0; for (int k = -3; k <= 3; k++) B({-.36f, 1.0f + k * .09f, -.5f - std::fabs((float)k) * (-.012f) - (3 - std::abs(k)) * (.025f + bend)}, {.04f, .1f, .04f}, 0x6a4424, arm);
          B({-.36f, 1.0f, -.42f + bend * 3}, {.01f, .55f, .01f}, 0xe8e4dc, arm); } break; }
    }
  }
  for (size_t ci = 0; ci < cars.size(); ci++) { const Car& c = cars[ci];   // the roadster «سهم» (low, red) and RAPTOR (a big grey pickup); wheels turn and steer
    if (c.m == 0) {   // built on the lift: its own blocks (textured), the wheels turn; the front wheels steer
      const glm::mat4 M = glm::translate(glm::mat4(1), relA(c.p)) * glm::rotate(glm::mat4(1), (float)c.yaw, glm::vec3(0, 1, 0)); const float hk = c.hurtT > 0 ? 1.f : 0.f;
      const glm::mat4 Mb = M * glm::translate(glm::mat4(1), glm::vec3(0, (float)c.so, 0)) * glm::rotate(glm::mat4(1), (float)c.pit, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), (float)c.rol, glm::vec3(0, 0, 1)); const glm::mat3 R3(Mb);
      float zmin = 1e9f, zmax = -1e9f; for (auto& q : c.parts) if (isTyre(q.m)) { zmin = std::min(zmin, q.lo.z); zmax = std::max(zmax, q.lo.z); }
      bool hinges = false; for (auto& q : c.parts) hinges |= q.m == 48;
      for (auto& q : c.parts) { const glm::vec3 lc = q.lo + glm::vec3(q.W(), q.sy, q.D()) * .5f;
        if (isTyre(q.m)) { const bool front = hinges ? onHinge(c, q) : q.lo.z <= (zmin + zmax) * .5f - .05f;   // the tyre's own model, turning (and steering: on a steering hinge, or at the front when it has none)
          const glm::mat4 W2 = M * glm::translate(glm::mat4(1), lc) * glm::rotate(glm::mat4(1), front ? (float)-c.steer : 0.f, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), (float)-c.wheel, glm::vec3(1, 0, 0));
          buildModelAt(cp, q.m, W2 * glm::translate(glm::mat4(1), glm::vec3(0, -q.s * .5f, 0)), q.s); continue; }
        if ((int)ci == drivingCar && q.m == 12) continue;   // your own seat, from inside
        if (hasModel(q.m)) { const float spin = (q.m == 14 || q.m == 31 || q.m == 32) ? (float)c.wheel * 3.f : 0.f;   // seats, engines, propellers ... with their models
          // the suspension spring follows the body on its springs (the wheel's end stays with the wheels); the steering hinge turns with the steering
          const float pose = q.m == 47 || q.m == 46 ? (float)-c.so : q.m == 48 ? (float)-c.steer : 0.f;
          buildModelAtPose(cp, q.m, Mb * glm::translate(glm::mat4(1), glm::vec3(lc.x, q.lo.y, lc.z)) * glm::rotate(glm::mat4(1), spin + q.r * 1.5707963f, glm::vec3(0, 1, 0)), q.s, pose); continue; }
        const glm::vec3 wc = glm::vec3(Mb * glm::vec4(lc, 1)), h(q.W() * .5f, q.sy * .5f, q.D() * .5f); if (q.sh == 1) addWedge(cp, wc - h, q.s, q.m, q.r, &R3, wc, 1.f); else addBox(cp, wc - h, wc + h, q.m, &R3, wc, 1.f); }
      engModOnCar(c, cp, Mb); continue; }
    const bool rs = c.m == 39, inside = (int)ci == drivingCar; const float hk = c.hurtT > 0 ? 1.f : 0.f, wr = rs ? .35f : .5f;   // inside: from the driver's seat, no glass or roof in front of the eyes, a dashboard instead
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(c.p)) * glm::rotate(glm::mat4(1), (float)c.yaw, glm::vec3(0, 1, 0));
    const glm::mat4 Mb = M * glm::translate(glm::mat4(1), glm::vec3(0, (float)c.so, 0)) * glm::rotate(glm::mat4(1), (float)c.pit, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), (float)c.rol, glm::vec3(0, 0, 1));
    auto B = [&](glm::vec3 p, glm::vec3 sz, uint32_t col) { cbox(cp, p, sz, col, Mb, hk); };
    if (rs) { B({0, .62f, 0}, {1.8f, .42f, 4.2f}, 0xc0262b); B({0, .9f, .75f}, {1.7f, .16f, 1.6f}, 0xb02227); B({0, .92f, -1.3f}, {1.7f, .14f, 1.5f}, 0xb02227);
      if (!inside) { B({0, 1.08f, -.35f}, {1.5f, .34f, .12f}, 0x1c2a33); B({-.42f, .95f, .15f}, {.5f, .5f, .55f}, 0x1a1a1a); } else { B({0, .9f, -.55f}, {1.5f, .1f, .3f}, 0x1a1a1a); B({-.42f, .98f, -.42f}, {.34f, .34f, .04f}, 0x2a2a2a); B({-.76f, 1.08f, -.35f}, {.04f, .34f, .1f}, 0x1a1a1a); B({.76f, 1.08f, -.35f}, {.04f, .34f, .1f}, 0x1a1a1a); }
      B({.42f, .95f, .15f}, {.5f, .5f, .55f}, 0x1a1a1a);
      B({-.42f, 1.0f, -.5f}, {.36f, .1f, .1f}, 0x222222); B({-.65f, .66f, -2.11f}, {.34f, .12f, .03f}, 0xfff4c0); B({.65f, .66f, -2.11f}, {.34f, .12f, .03f}, 0xfff4c0); B({-.65f, .7f, 2.11f}, {.34f, .1f, .03f}, 0xd01010); B({.65f, .7f, 2.11f}, {.34f, .1f, .03f}, 0xd01010);
      B({0, 1.06f, 1.95f}, {1.6f, .06f, .3f}, 0x1a1a1a); }
    else { B({0, 1.0f, 0}, {2.1f, .7f, 5.0f}, 0x5a6066);
      if (!inside) { B({0, 1.75f, -.3f}, {1.95f, .8f, 2.3f}, 0x4e545a); B({0, 1.8f, -1.47f}, {1.8f, .55f, .06f}, 0x1c2a33); B({-.99f, 1.8f, -.3f}, {.04f, .5f, 1.9f}, 0x1c2a33); B({.99f, 1.8f, -.3f}, {.04f, .5f, 1.9f}, 0x1c2a33); }
      else { B({0, 2.17f, -.1f}, {1.95f, .06f, 1.9f}, 0x4e545a); B({0, 1.47f, -1.25f}, {1.9f, .22f, .5f}, 0x1a1a1a); B({-.48f, 1.58f, -1.05f}, {.28f, .28f, .04f}, 0x2a2a2a);
        B({-.96f, 1.8f, -1.4f}, {.06f, .8f, .08f}, 0x4e545a); B({.96f, 1.8f, -1.4f}, {.06f, .8f, .08f}, 0x4e545a); }
      B({0, 1.4f, 1.75f}, {2.0f, .1f, 1.5f}, 0x2a2e32); B({0, .85f, -2.55f}, {2.0f, .35f, .12f}, 0x1a1a1a); B({-.7f, 1.12f, -2.52f}, {.4f, .16f, .03f}, 0xfff4c0); B({.7f, 1.12f, -2.52f}, {.4f, .16f, .03f}, 0xfff4c0);
      B({-.8f, 1.1f, 2.52f}, {.3f, .2f, .03f}, 0xd01010); B({.8f, 1.1f, 2.52f}, {.3f, .2f, .03f}, 0xd01010); if (!inside) B({-.48f, 1.55f, -.2f}, {.6f, .7f, .6f}, 0x1a1a1a); }
    const float wx = rs ? .88f : 1.05f, wz = rs ? 1.35f : 1.7f, ww = rs ? .3f : .42f;
    for (int i = 0; i < 4; i++) { const float sx = i & 1 ? wx : -wx, sz = i < 2 ? -wz : wz; const bool front = i < 2;
      const glm::mat4 W2 = M * glm::translate(glm::mat4(1), glm::vec3(sx, wr, sz)) * glm::rotate(glm::mat4(1), front ? (float)-c.steer : 0.f, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), (float)-c.wheel, glm::vec3(1, 0, 0));
      cbox(cp, {0, 0, 0}, {ww, wr * 2, wr * 1.4f}, 0x151515, W2, hk); cbox(cp, {0, 0, 0}, {ww, wr * 1.4f, wr * 2}, 0x151515, W2, hk); cbox(cp, {0, 0, 0}, {ww + .02f, wr * .9f, wr * .9f}, 0x9aa0a6, W2, hk); } }
  for (const Door& d : doors) { const Block& b = d.b; const float e = b.s * (float)C;   // an open door: its own model, the leaf swung about its hinge
    const glm::mat4 M = glm::rotate(glm::translate(glm::mat4(1), relA(glm::dvec3(b.x * C + e / 2.0, b.y * C, b.z * C + e / 2.0))), (b.r & 3) * 1.5707963f, glm::vec3(0, 1, 0));
    if (b.m >= 51 && b.m <= 54) buildModelAt(cp, b.m, M, e, 1.f); }
  elDraw(cp);
  { std::vector<std::pair<double, const Lamp*>> near; for (const Lamp& l : lit_) near.push_back({glm::length(l.p - io_.pos), &l}); std::sort(near.begin(), near.end(), [](auto& a, auto& b) { return a.first < b.first; });
    const float tt = (float)SDL_GetTicks() / 1000.f;
    for (size_t i = 0; i < near.size() && i < 24; i++) { const Lamp& l = *near[i].second; const bool warn = l.m == 667; if (warn && std::fmod(tt, 1.f) > .5f) continue;
      pge::LightItem L; L.type = 1; L.pos = relA(l.p) - glm::vec3(0, .15f, 0); L.color = glm::vec3(((l.c >> 16) & 255) / 255.f, ((l.c >> 8) & 255) / 255.f, (l.c & 255) / 255.f);
      L.intensity = l.m == 668 ? 14.f : warn ? 5.f : 7.f; L.range = l.m == 668 ? 30.f : 14.f; L.radius = .1f; f.lights.push_back(L);
      cbox(cp, relA(l.p) - glm::vec3(0, .02f, 0), glm::vec3(.16f), l.c, glm::mat4(1)); } }
  arsenalDraw(cp);
  drgDrawEggs(cp);
  sgDraw(cp, SDL_GetTicks() / 1000.0);
  zrDraw(f, cp);
  modsDraw(f, cp); engModDraw(cp); microDraw(cp);
  for (const ZArrow& a : zArrows_) { const glm::dvec3 d = glm::length(a.v) > 1e-6 ? glm::normalize(a.v) : glm::dvec3(0, 0, -1);   // the archers' arrows (stuck ones stay a while)
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(a.p)) * glm::rotate(glm::mat4(1), (float)std::atan2(-d.x, -d.z), glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), (float)std::asin(std::clamp(d.y, -1.0, 1.0)), glm::vec3(1, 0, 0));
    cbox(cp, {0, 0, 0}, {.025f, .025f, .6f}, 0xd8d0b8, M); cbox(cp, {0, 0, .26f}, {.06f, .06f, .08f}, 0xe8e4dc, M); }
  heldDraw(f, cp);
  grlDraw(f);
  for (const Rocket& r : rockets_) { const glm::vec3 c = relA(r.p), d = glm::normalize(glm::vec3(r.v)); const float yaw = std::atan2(-d.x, -d.z), pit = std::asin(std::clamp(d.y, -1.f, 1.f));
    const glm::mat4 M = glm::translate(glm::mat4(1), c) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), pit, glm::vec3(1, 0, 0));
    cbox(cp, {0, 0, 0}, {.09f, .09f, .5f}, 0x4d5a3c, M); cbox(cp, {0, 0, -.3f}, {.12f, .12f, .14f}, 0x3a3d32, M); cbox(cp, {0, 0, .3f}, {.06f, .06f, .12f}, 0xffb040, M); }
  for (const Boom& b : booms_) { const float k = b.t / b.life; std::mt19937 g((unsigned)(b.p.x * 13 + b.p.z * 7)); std::uniform_real_distribution<float> R(-1, 1);
    const int n = std::min(40, (int)(14 * b.scale) + 6);
    for (int i = 0; i < n; i++) { const glm::vec3 dir = glm::normalize(glm::vec3(R(g), std::fabs(R(g)) * .9f + .15f, R(g))); const float spd = (.8f + 1.6f * std::fabs(R(g))) * b.scale;
      const float fire = std::max(0.f, 1 - k * 3.2f), rise = k * k * 2.2f * b.scale, sz = (.18f + .55f * std::sqrt(k)) * b.scale * (.6f + .4f * std::fabs(R(g))) * (k > .8f ? (1 - k) * 5 : 1.f);
      const glm::vec3 c = relA(b.p) + dir * spd * std::sqrt(k) + glm::vec3(0, rise, 0);
      const float hot = fire * fire; const int r = (int)(60 + 195 * hot), gg = (int)(55 + 150 * hot * hot), bb = (int)(50 + 60 * hot * hot * hot);   // white-hot, orange, then grey smoke
      cbox(cp, c, glm::vec3(sz), (uint32_t)((r << 16) | (gg << 8) | bb), glm::mat4(1)); } }
  storyDraw(cp);
  for (const Fall& f : falls_) { const float k = std::min(1.f, f.t / 1.3f), ang = k * k * 1.5708f, sh = f.t > 1.6f ? std::max(0.f, 1 - (f.t - 1.6f) / .6f) : 1.f;   // a felled tree: it tips over, then breaks up
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(f.pivot)) * glm::rotate(glm::mat4(1), ang, f.axis);
    for (const FallBlk& b : f.b) cbox(cp, b.o, glm::vec3(b.s * sh), b.col, M); }
  cityDraw(cp);
  // the gun's side part: the laser's dot where it points, the light's beam
  if (const WeaponDef* wd = weapon()) { auto it = guns_.find(wd->m); if (it != guns_.end() && it->second.dev && it->second.att[3] >= 0 && !dead && !smOpen) { const glm::dvec3 fw(io_.fwd);
      if (it->second.att[3] == 10) { const double t = std::min(rayBlock(io_.eye, fw, 80), 80.0); if (t < 80) { const float sz = .03f + (float)t * .004f; const size_t v0 = cp.v.size(); cbox(cp, relA(io_.eye + fw * (t - .03)), glm::vec3(sz), 0xff2018, glm::mat4(1)); for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; } }
      else { pge::LightItem L; L.type = 2; L.pos = relA(io_.eye) + glm::vec3(fw) * .4f; L.dir = glm::vec3(fw); L.color = glm::vec3(1, .97f, .88f); L.intensity = 22; L.range = 34; L.cosOuter = std::cos(.38f); L.radius = .05f; f.lights.push_back(L); } } }
  if (!cp.v.empty()) { uploadPart(gpu_, cp, true, g_anchor); drawPart(f, gpu_, true); }
}

// ---------------------------------------------------------------- the screen
void Life::drawHud(ImDrawList* dl, const ImVec2& S, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj, bool hudOn) {
  const float K = std::max(1.f, std::min(S.y / 900.f, S.x / 1600.f)); std::uniform_real_distribution<double> R(0, 1);
  if (hudOn) engModHud(dl, S);
  // rain / snow around the eye (stops at roofs)
  const float rainK = std::min(1.f, mixRain);
  if (rainK > .02f) { const int n = (int)(rain_.size() * std::min(1.f, rainK)); const double dt = std::min(.05, (double)ImGui::GetIO().DeltaTime);
    for (int i = 0; i < n; i++) { Drop2& d = rain_[i];
      if (d.v <= 0 || d.p.y < io_.eye.y - 14 || std::fabs(d.p.x - io_.eye.x) > 18 || std::fabs(d.p.z - io_.eye.z) > 18) { d.p = io_.eye + glm::dvec3((R(rng_) - .5) * 34, R(rng_) * 22 - 4, (R(rng_) - .5) * 34); d.v = snowHere ? (float)(1.2 + R(rng_) * .8) : (float)(13 + R(rng_) * 5); }
      d.p.y -= d.v * dt; if (snowHere) { d.p.x += std::sin(d.p.y * .7 + i) * dt * .6; d.p.z += std::cos(d.p.y * .5 + i * .3) * dt * .5; }
      if (d.p.y < roofAt(d.p.x, d.p.z)) { d.v = 0; continue; }
      ImVec2 a, b; if (!proj(d.p, a)) continue; const double dist = glm::length(d.p - io_.eye); const int al = (int)(std::clamp(1.0 - dist / 20, 0.0, 1.0) * (snowHere ? 220 : 120) * rainK);
      if (snowHere) { dl->AddCircleFilled(a, std::max(1.f, (float)(2.4 * K * (6 / std::max(2.0, dist)))), rgba(255, 255, 255, al)); continue; }
      if (!proj(d.p + glm::dvec3(0, .55, 0), b)) continue; dl->AddLine(a, b, rgba(200, 215, 235, al), std::max(1.f, (float)(1.3 * K * (5 / std::max(2.0, dist))))); } }
  // tracers, hits, muzzle flash
  for (auto& t : tracers_) { ImVec2 a, b; if (proj(t.a, a) && proj(t.b, b)) dl->AddLine(a, b, rgba(255, 220, 140, (int)(255 * std::min(1.f, t.t / .06f))), 2 * K); }
  for (auto& im : impacts_) { ImVec2 a; if (!proj(im.p, a)) continue; const double d = glm::length(im.p - io_.eye); const float r = (float)(std::max(2.0, 26 / std::max(1.0, d)) * K) * (1.5f - im.t * 2);
    dl->AddCircleFilled(a, r, im.blood ? rgba(150, 10, 10, (int)(im.t * 700)) : rgba(90, 85, 80, (int)(im.t * 500))); }
  const ImVec2 c(S.x / 2, S.y / 2);
  if (flashT_ > 0 && !scoped()) { const ImVec2 mp(c.x + 150 * K, c.y + 170 * K); dl->AddCircleFilled(mp, 34 * K, rgba(255, 220, 140, 160)); dl->AddCircleFilled(mp, 16 * K, rgba(255, 250, 220, 230)); }
  if (scoped()) {   // the scope: black around a round window, its cross
    const float rr = std::min(S.x, S.y) * .42f; const int N = 64;
    for (int i = 0; i < N; i++) { const float a0 = i * 6.2832f / N, a1 = (i + 1) * 6.2832f / N + .02f; const ImVec2 p0(c.x + std::cos(a0) * rr, c.y + std::sin(a0) * rr), p1(c.x + std::cos(a1) * rr, c.y + std::sin(a1) * rr);
      const ImVec2 q0(c.x + std::cos(a0) * S.x * 2, c.y + std::sin(a0) * S.x * 2), q1(c.x + std::cos(a1) * S.x * 2, c.y + std::sin(a1) * S.x * 2); dl->AddQuadFilled(p0, q0, q1, p1, IM_COL32(0, 0, 0, 255)); }
    dl->AddCircle(c, rr, IM_COL32(0, 0, 0, 255), 64, 6 * K); dl->AddLine({c.x - rr, c.y}, {c.x + rr, c.y}, IM_COL32(0, 0, 0, 230), 1.5f * K); dl->AddLine({c.x, c.y - rr}, {c.x, c.y + rr}, IM_COL32(0, 0, 0, 230), 1.5f * K);
    dl->AddCircleFilled(c, 2 * K, IM_COL32(220, 30, 30, 255)); }
  else if (const WeaponDef* wd0 = weapon()) { auto it = guns_.find(wd0->m); const int op = it != guns_.end() ? it->second.att[0] : -1;   // a red dot, a holographic ring, the ACOG's chevron
    if (op >= 0 && op <= 2 && ads_ > .7f) { static const ImU32 RCC[3] = {IM_COL32(232, 52, 42, 255), IM_COL32(56, 224, 90, 255), IM_COL32(17, 17, 17, 255)}; const ImU32 rc = RCC[std::clamp(it->second.rc, 0, 2)]; const int a = (int)((ads_ - .7f) / .3f * 255); const ImU32 rcA = (rc & 0x00ffffff) | ((ImU32)std::clamp(a, 0, 255) << 24);
      if (op == 0) dl->AddCircleFilled(c, 2.6f * K, rcA);
      else if (op == 1) { dl->AddCircle(c, 15 * K, rcA, 40, 1.6f * K); dl->AddCircleFilled(c, 1.8f * K, rcA); }
      else { const float rr = std::min(S.x, S.y) * .47f; for (int i = 0; i < 48; i++) { const float a0 = i * 6.2832f / 48, a1 = (i + 1) * 6.2832f / 48 + .02f;
          dl->AddQuadFilled({c.x + std::cos(a0) * rr, c.y + std::sin(a0) * rr}, {c.x + std::cos(a0) * S.x * 2, c.y + std::sin(a0) * S.x * 2}, {c.x + std::cos(a1) * S.x * 2, c.y + std::sin(a1) * S.x * 2}, {c.x + std::cos(a1) * rr, c.y + std::sin(a1) * rr}, IM_COL32(0, 0, 0, std::clamp(a, 0, 255))); }
        dl->AddCircle(c, rr, IM_COL32(0, 0, 0, 255), 48, 10 * K); dl->AddTriangleFilled({c.x, c.y}, {c.x - 9 * K, c.y + 12 * K}, {c.x + 9 * K, c.y + 12 * K}, rcA);
        for (int i = 1; i <= 4; i++) dl->AddLine({c.x - (14 - i * 2) * K, c.y + (12 + i * 14) * K}, {c.x + (14 - i * 2) * K, c.y + (12 + i * 14) * K}, IM_COL32(0, 0, 0, 220), 1.2f * K);
        dl->AddLine({c.x, c.y + 12 * K}, {c.x, c.y + rr}, IM_COL32(0, 0, 0, 200), 1.2f * K); } } }
  if (hitT_ > 0) { const float a = 6 * K, b = 13 * K; const ImU32 hc = rgba(255, 255, 255, (int)(hitT_ / .15f * 255)); dl->AddLine({c.x - b, c.y - b}, {c.x - a, c.y - a}, hc, 2 * K); dl->AddLine({c.x + b, c.y - b}, {c.x + a, c.y - a}, hc, 2 * K); dl->AddLine({c.x - b, c.y + b}, {c.x - a, c.y + a}, hc, 2 * K); dl->AddLine({c.x + b, c.y + b}, {c.x + a, c.y + a}, hc, 2 * K); }
  if (hurtFlash > 0) { const int a = (int)(hurtFlash * 140); dl->AddRectFilledMultiColor({0, 0}, S, rgba(160, 0, 0, a), rgba(160, 0, 0, a), rgba(160, 0, 0, a), rgba(160, 0, 0, a)); }
  if (flash > .05f) dl->AddRectFilled({0, 0}, S, rgba(235, 240, 255, (int)(std::min(1.f, flash) * 90)));
  ImFont* bf = bodyFont();
  auto text = [&](const std::string& s0, float sz, ImVec2 at, ImU32 col, float align = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); at.x -= ts.x * align; dl->AddText(bf, sz, at, col, s.c_str()); return ts; };
  // sleeping / the toilet: the screen fades to black and back (the original's #sleepFx)
  { float a = 0; std::string t; if (sleepFx_ > 0) { a = sleepFx_ < 1.2f ? sleepFx_ / 1.2f : sleepFx_ < 2.4f ? 1.f : std::max(0.f, 1 - (sleepFx_ - 2.4f) / 1.f); t = "نوم…"; }
    else if (relieveT_ > 0) { a = std::min(1.f, (1.3f - relieveT_) / .4f) * std::min(1.f, relieveT_ / .3f) * .9f; t = "…"; }
    if (a > 0) { dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, (int)(235 * a))); text(t, 34 * K, {S.x / 2, S.y / 2 - 20 * K}, IM_COL32(255, 255, 255, (int)(255 * a)), .5f); } }
  // survival's bars (bottom left): health, food, water, and air under water
  if (hudOn && P.mode == Mode::Survival && !dead) {
    const float x0 = 22 * K, w = 200 * K, h = 11 * K; const int nb = 4 + (air < 10) + (pee >= 50) + (poo >= 50); float y = 30 * K + nb * (h + 8 * K);   // top left: nothing else is there
    auto bar = [&](float v, ImU32 col, const char* label) { dl->AddRectFilled({x0, y - h}, {x0 + w, y}, IM_COL32(0, 0, 0, 150), 4 * K); dl->AddRectFilled({x0, y - h}, {x0 + w * std::clamp(v / 100, 0.f, 1.f), y}, col, 4 * K);
      dl->AddRect({x0, y - h}, {x0 + w, y}, IM_COL32(0, 0, 0, 220), 4 * K, 0, 1.5f * K); text(label, 13 * K, {x0 + w + 8 * K, y - h - 2 * K}, IM_COL32(255, 255, 255, 230)); y -= h + 8 * K; };
    if (air < 10) bar(air * 10, IM_COL32(120, 200, 255, 255), "الهواء");
    if (poo >= 50) bar(poo, poo >= 85 ? IM_COL32(200, 120, 40, 255) : IM_COL32(150, 100, 60, 255), "البطن"); if (pee >= 50) bar(pee, pee >= 85 ? IM_COL32(240, 210, 40, 255) : IM_COL32(200, 180, 60, 255), "المثانة");
    bar(sta, tired ? IM_COL32(160, 160, 160, 255) : IM_COL32(120, 220, 110, 255), "التحمل");
    bar(water, IM_COL32(60, 140, 235, 255), "الماء"); bar(food, IM_COL32(230, 150, 50, 255), "الأكل"); bar(hp, hp < 25 ? IM_COL32(255, 60, 60, 255) : IM_COL32(220, 40, 40, 255), "الصحة");
    if (oh > 0) { const float yy = y + h + 8 * K; dl->AddRectFilled({x0, yy - h}, {x0 + w * std::min(1.f, oh / 100), yy - h + 3 * K}, IM_COL32(255, 220, 60, 255)); }   // the syringe's extra, over the health bar
    y = 30 * K + nb * (h + 8 * K) + 6 * K;   // under the bars: bleeding, the level
    if (bleed) { const float a = .6f + .4f * std::sin((float)SDL_GetTicks() / 180.f); const ImVec2 bp(x0, y); dl->AddRectFilled(bp, {bp.x + 70 * K, bp.y + 22 * K}, IM_COL32(150, 0, 0, (int)(220 * a)), 5 * K);
      text("نزيف", 14 * K, {bp.x + 35 * K, bp.y + 2 * K}, IM_COL32(255, 255, 255, 255), .5f); }
    if (inf > 0) { static const char* ST[6] = {"", "الأولى", "الثانية", "الثالثة", "الرابعة", "الخامسة"}; const int stg = std::min(5, (int)std::ceil(inf / 20)); const ImVec2 bp(x0, y + 26 * K);   // the infection: its percent and stage
      dl->AddRectFilled(bp, {bp.x + w, bp.y + 24 * K}, IM_COL32(40, 60, 20, 210), 5 * K); dl->AddRectFilled({bp.x, bp.y + 20 * K}, {bp.x + w * inf / 100, bp.y + 24 * K}, IM_COL32(150, 220, 60, 255), 2 * K);
      char t2[96]; std::snprintf(t2, sizeof t2, "العدوى %.0f%% · المرحلة %s", inf < 1 ? std::ceil(inf * 10) / 10 : std::floor(inf), ST[stg]); text(t2, 13 * K, {bp.x + 8 * K, bp.y + 3 * K}, IM_COL32(230, 255, 200, 255)); }
    { char lv[32]; std::snprintf(lv, sizeof lv, "ليفل %d", lvl); text(std::string(lv) + (lvPts ? " · +" + std::to_string(lvPts) + " (L)" : ""), 12 * K, {x0 + (bleed ? 80 : 0) * K, y + 3 * K}, lvPts ? IM_COL32(255, 220, 90, 255) : IM_COL32(220, 220, 220, 200)); } }
  // the weapon (bottom right): name, rounds, reserve, fire mode, reloading
  if (hudOn && !dead && !smOpen) if (const WeaponDef* wd = weapon()) { auto& g = guns_[wd->m]; const int am = wd->nAmmo ? wd->ammo[std::clamp(g.loaded, 0, wd->nAmmo - 1)] : 0;
    const float x1 = S.x - 26 * K; float y = S.y - 205 * K;   // over the hand row
    text(wd->name, 22 * K, {x1, y}, IM_COL32(255, 255, 255, 240), 1); y += 26 * K;
    char b[96]; if (P.mode == Mode::Creative) std::snprintf(b, sizeof b, "%d", std::max(0, g.mag)); else std::snprintf(b, sizeof b, "%d / %d", std::max(0, g.mag), am ? P.inv.count(am) : 0);
    if (wd->fx == 'm') { char d[48]; std::snprintf(d, sizeof d, "%.1f", wd->dmg / 4); text(std::string(wd->clsName) + " · ضرر " + d, 16 * K, {x1, y}, IM_COL32(255, 255, 255, 230), 1); text("يسار: ضربة", 12 * K, {x1, y + 24 * K}, IM_COL32(200, 200, 200, 200), 1); }
    else if (wd->fx == 't') { text(P.mode == Mode::Creative ? std::string("بلا حد") : std::to_string(P.inv.count(wd->m)), 30 * K, {x1, y}, IM_COL32(255, 255, 255, 255), 1); text("يسار: رمي بعيد · مع يمين: رمية قريبة", 12 * K, {x1, y + 36 * K}, IM_COL32(200, 200, 200, 200), 1); }
    else {
    text(b, 30 * K, {x1, y}, g.mag == 0 ? IM_COL32(255, 90, 80, 255) : IM_COL32(255, 255, 255, 255), 1); y += 34 * K;
    const char* md = fireMode_ == 1 ? "آلي" : fireMode_ == 2 ? "رشقة" : fireMode_ == 3 ? "ترباس" : fireMode_ == 4 ? "مضخة" : fireMode_ == 5 ? "طلقة واحدة" : "طلقة طلقة";
    text(std::string(wd->clsName) + " · " + md + (am ? std::string(" · ") + MAT_NAME[am] : "") + (wd->launcher || wd->cls > 7 ? std::string() : " · تصفير " + std::to_string((int)gunZero(wd, gunOf(wd))) + " م"), 14 * K, {x1, y}, IM_COL32(220, 225, 230, 220), 1); y += 20 * K;
    if (reload_ > 0) { const float w = 160 * K, p = 1 - reload_ / std::max(.01f, reloadT0_); dl->AddRectFilled({x1 - w, y}, {x1, y + 6 * K}, IM_COL32(0, 0, 0, 150)); dl->AddRectFilled({x1 - w, y}, {x1 - w + w * p, y + 6 * K}, IM_COL32(255, 210, 80, 255)); text("تلقيم…", 13 * K, {x1, y + 9 * K}, IM_COL32(255, 220, 120, 230), 1); }
    else if (wd->fx == 'a' && !(wd->flags & 2)) text("يمين: شد الوتر · يسار: إطلاق", 12 * K, {x1, y}, IM_COL32(200, 205, 210, 170), 1);
    else if (wd->flags & 4) text("صوّب على الهدف لين يقفل · بعدين أطلق", 12 * K, {x1, y}, IM_COL32(200, 205, 210, 170), 1);
    else text("R تلقيم · N نوع الإطلاق · الزر اليمين تصويب", 12 * K, {x1, y}, IM_COL32(200, 205, 210, 170), 1); } }
  // the time and the weather (top right, small)
  if (hudOn && zr) {   // the round: tally marks for 1-5, then red brush numerals (the approved style); points and what's left
    const float x0 = 26 * K, y0 = (P.mode == Mode::Survival && !dead ? 112 : 20) * K;   // under the bars
    if (zrRound <= 5) { for (int i = 0; i < std::min(zrRound, 4); i++) dl->AddLine({x0 + i * 16 * K, y0}, {x0 + i * 16 * K + 3 * K, y0 + 52 * K}, IM_COL32(200, 20, 20, 255), 7 * K);
      if (zrRound == 5) dl->AddLine({x0 - 8 * K, y0 + 40 * K}, {x0 + 58 * K, y0 + 10 * K}, IM_COL32(200, 20, 20, 255), 7 * K); }
    else { ImFont* df = displayFont(); const std::string t = std::to_string(zrRound); dl->AddText(df, 66 * K, {x0 + 3 * K, y0 - 6 * K}, IM_COL32(0, 0, 0, 200), t.c_str()); dl->AddText(df, 66 * K, {x0, y0 - 9 * K}, IM_COL32(200, 20, 20, 255), t.c_str()); }
    if (zrBreak > 0 && zrRound > 0) text("استعد… الجولة " + std::to_string(zrRound + 1), 15 * K, {x0, y0 + 86 * K}, IM_COL32(255, 210, 90, 230));
    else if (zrBreak > 0) text("الجولة الأولى تبدأ…", 15 * K, {x0, y0 + 86 * K}, IM_COL32(255, 210, 90, 230)); }
  else if (hudOn && !dead) { const int mins = (int)(tod * 24 * 60); char b[64]; std::snprintf(b, sizeof b, "%02d:%02d", mins / 60, mins % 60); text(std::string(b) + " · " + (snowHere && mixRain > .3f ? "ثلج" : WX[wx].n), 14 * K, {22 * K, 10 * K}, IM_COL32(255, 255, 255, 210)); }
  { float red = 0; if (inf > 60) red = inf <= 80 ? (inf - 60) / 20 * .32f : .32f + (inf - 80) / 20 * .38f; if (inf >= 95) red += .12f + std::sin((float)SDL_GetTicks() / 180.f) * .1f;   // the eyes redden
    red = std::min(.95f, red + infFlash * .45f); if (red > .01f) { const ImU32 c0 = IM_COL32(150, 0, 0, (int)(255 * red)), c1 = IM_COL32(150, 0, 0, 0); const float e = S.x * .28f;
      dl->AddRectFilledMultiColor({0, 0}, {e, S.y}, c0, c1, c1, c0); dl->AddRectFilledMultiColor({S.x - e, 0}, S, c1, c0, c0, c1); dl->AddRectFilledMultiColor({0, 0}, {S.x, S.y * .25f}, c0, c0, c1, c1); dl->AddRectFilledMultiColor({0, S.y * .75f}, S, c1, c1, c0, c0); } }
  if (turnT > 0) { const float a = std::min(1.f, turnT > 2.5f ? (4 - turnT) / 1.5f : turnT / 2.5f); dl->AddRectFilled({0, 0}, S, IM_COL32(60, 0, 0, (int)(240 * a)));
    ImFont* df = displayFont(); const std::string t1 = pge::visualText("تحوّلت إلى زومبي"); const ImVec2 ts = df->CalcTextSizeA(48 * K, FLT_MAX, 0, t1.c_str()); dl->AddText(df, 48 * K, {S.x / 2 - ts.x / 2, S.y * .4f}, IM_COL32(255, 255, 255, (int)(255 * a)), t1.c_str());
    const std::string t2 = pge::visualText("شخصيتك السابقة صارت زومبي في العالم · أغراضك طاحت جنبها"); const ImVec2 t2s = bf->CalcTextSizeA(16 * K, FLT_MAX, 0, t2.c_str()); dl->AddText(bf, 16 * K, {S.x / 2 - t2s.x / 2, S.y * .4f + 64 * K}, IM_COL32(230, 230, 230, (int)(255 * a)), t2.c_str()); }
  { const glm::dvec3 me = io_.pos; float k = 0; int lv = 0; for (auto& n : nests_) { if (n.dead) continue; const int L = nestLv(n); const double R = (10 + 2 * (L - 1)) * 16.0, d = std::hypot((n.h.x + 2.5) * C - me.x, (n.h.z + 2.5) * C - me.z);
      if (d < R) { const float kk = (float)(1 - d / R) * (.35f + .13f * L); if (kk > k) { k = kk; lv = L; } } }
    if (k > .01f) { const ImU32 c0 = IM_COL32(90, 10, 10, (int)(255 * std::min(.6f, k))), c1 = IM_COL32(90, 10, 10, 0); dl->AddRectFilledMultiColor({0, S.y * .5f}, S, c1, c1, c0, c0); }   // a nest's danger: a red haze
    (void)lv; }
  storyHud(dl, S, K, proj);
  if (hudOn && !dead) trainHud(dl, S, K);
  if (hudOn && !dead) liftHud(dl, S, K);
  if (hudOn && !dead) dashDraw(dl, S, K);
  if (hudOn && !dead) ammoHud(dl, S, K);
  if (!dead) cplPanel(dl, S, K);
  if (!dead) injPanel(dl, S, K);
  if (!dead) { elNeonHud(dl, proj, K); if (hudOn) elAimHud(dl, S, K); elPanel(dl, S, K); }
  if (hudOn) musicHud(dl, S, K);
  if (hudOn || zrOver) zrHud(dl, S, K, proj);
  arsenalHud(dl, S, K, proj);
  villHud(dl, S, K, proj);
  if (hudOn && !dead) drgHud(dl, S, K);
  if (smOpen) drawSmith(dl, S, K);
  if (lvOpen) drawLevel(dl, S, K);
  cityHud(dl, S, K, proj);
  netHud(dl, S, K, proj);
  drawTrophies(dl, S, K);
  // death
  if (dead && !zrOver) { const float a = std::min(1.f, deadT * 1.5f); dl->AddRectFilled({0, 0}, S, rgba(90, 0, 0, (int)(170 * a)));
    ImFont* df = displayFont(); const std::string t = pge::visualText("مت"); const ImVec2 ts = df->CalcTextSizeA(64 * K, FLT_MAX, 0, t.c_str()); dl->AddText(df, 64 * K, {c.x - ts.x / 2, c.y - 130 * K}, rgba(255, 255, 255, (int)(255 * a)), t.c_str());
    text("السبب: " + why, 20 * K, {c.x, c.y - 40 * K}, rgba(255, 220, 220, (int)(255 * a)), .5f);
    if (zr) text("وصلت للجولة " + std::to_string(zrRound) + " · النقاط " + std::to_string(zrScore), 18 * K, {c.x, c.y - 14 * K}, rgba(255, 210, 90, (int)(255 * a)), .5f);
    const ImVec2 b0(c.x - 150 * K, c.y + 10 * K), b1(c.x + 150 * K, c.y + 58 * K); const ImVec2 mp = ImGui::GetIO().MousePos; const bool over = mp.x >= b0.x && mp.x <= b1.x && mp.y >= b0.y && mp.y <= b1.y;
    dl->AddRectFilled(b0, b1, over ? IM_COL32(150, 150, 150, 255) : IM_COL32(110, 110, 110, 255)); dl->AddRect(b0, b1, IM_COL32(0, 0, 0, 255), 0, 0, 2 * K);
    text(zr ? "العب من جديد" : "ارجع للحياة", 18 * K, {c.x, c.y + 22 * K}, IM_COL32(255, 255, 255, 255), .5f);
    if (deadT > .6f && over && ImGui::IsMouseClicked(0)) respawnAsked = true; }
}

// ---------------------------------------------------------------- trophies on the screen: the card when one is earned, and the list (J)
void Life::drawTrophies(ImDrawList* dl, const ImVec2& S, float K) {
  ImFont* bf = bodyFont();
  auto text = [&](const std::string& s0, float sz, ImVec2 at, ImU32 col, float align = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); at.x -= ts.x * align; dl->AddText(bf, sz, at, col, s.c_str()); };
  auto tierCol = [](char t, int a) { switch (t) { case 'b': return IM_COL32(205, 132, 76, a); case 's': return IM_COL32(176, 186, 197, a); case 'g': return IM_COL32(232, 184, 60, a); default: return IM_COL32(165, 220, 238, a); } };
  auto cup = [&](ImVec2 c, float r, char t, bool on) { dl->AddCircleFilled(c, r, on ? tierCol(t, 255) : IM_COL32(60, 66, 72, 255)); dl->AddCircle(c, r, IM_COL32(0, 0, 0, 200), 0, 2 * K);
    const ImU32 k = on ? IM_COL32(30, 24, 14, 255) : IM_COL32(110, 116, 122, 255); dl->AddRectFilled({c.x - r * .42f, c.y - r * .45f}, {c.x + r * .42f, c.y + r * .05f}, k, r * .2f); dl->AddRectFilled({c.x - r * .08f, c.y}, {c.x + r * .08f, c.y + r * .32f}, k); dl->AddRectFilled({c.x - r * .3f, c.y + r * .3f}, {c.x + r * .3f, c.y + r * .45f}, k); };
  if (!troCards_.empty()) { const TroCard& tc = troCards_.front(); const float a = std::clamp(std::min(tc.t * 4, (4.5f - tc.t) * 3), 0.f, 1.f); const float w = 420 * K, h = 74 * K, x0 = S.x / 2 - w / 2, y0 = 20 * K - (1 - a) * 30 * K;
    const char tier = tc.i < 0 ? 'p' : TROPHIES[tc.i].tier; dl->AddRectFilled({x0, y0}, {x0 + w, y0 + h}, IM_COL32(14, 18, 24, (int)(235 * a)), 8 * K); dl->AddRect({x0, y0}, {x0 + w, y0 + h}, tierCol(tier, (int)(255 * a)), 8 * K, 0, 2 * K);
    cup({x0 + w - 40 * K, y0 + h / 2}, 24 * K, tier, true);
    text(tc.i < 0 ? "التروفي البلاتيني!" : "حصلت على تروفي", 13 * K, {x0 + w - 74 * K, y0 + 10 * K}, IM_COL32(200, 206, 212, (int)(255 * a)), 1);
    text(tc.i < 0 ? "جمعت كل الـ 100 تروفي" : TROPHIES[tc.i].name, 20 * K, {x0 + w - 74 * K, y0 + 28 * K}, IM_COL32(255, 255, 255, (int)(255 * a)), 1);
    if (tc.i >= 0) text(TROPHIES[tc.i].how, 12 * K, {x0 + w - 74 * K, y0 + 52 * K}, IM_COL32(190, 196, 202, (int)(230 * a)), 1); }
  if (troOpen) drawTrophyList(dl, S, K, troScroll);
}
void drawTrophyList(ImDrawList* dl, const ImVec2& S, float K, float& troScroll) {
  ImFont* bf = bodyFont();
  auto text = [&](const std::string& s0, float sz, ImVec2 at, ImU32 col, float align = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); at.x -= ts.x * align; dl->AddText(bf, sz, at, col, s.c_str()); };
  auto tierCol = [](char t, int a) { switch (t) { case 'b': return IM_COL32(205, 132, 76, a); case 's': return IM_COL32(176, 186, 197, a); case 'g': return IM_COL32(232, 184, 60, a); default: return IM_COL32(165, 220, 238, a); } };
  auto cup = [&](ImVec2 c, float r, char t, bool on) { dl->AddCircleFilled(c, r, on ? tierCol(t, 255) : IM_COL32(60, 66, 72, 255)); dl->AddCircle(c, r, IM_COL32(0, 0, 0, 200), 0, 2 * K);
    const ImU32 k = on ? IM_COL32(30, 24, 14, 255) : IM_COL32(110, 116, 122, 255); dl->AddRectFilled({c.x - r * .42f, c.y - r * .45f}, {c.x + r * .42f, c.y + r * .05f}, k, r * .2f); dl->AddRectFilled({c.x - r * .08f, c.y}, {c.x + r * .08f, c.y + r * .32f}, k); dl->AddRectFilled({c.x - r * .3f, c.y + r * .3f}, {c.x + r * .3f, c.y + r * .45f}, k); };
  dl->AddRectFilled({0, 0}, S, IM_COL32(6, 9, 12, 225));
  int have = 0; for (int i = 0; i < NTROPHIES; i++) if (g_have.count(TROPHIES[i].id)) have++; const bool plat = g_have.count("platinum") > 0;
  const float pw = std::min(S.x - 60 * K, 1100 * K), x0 = (S.x - pw) / 2, top = 30 * K;
  text("التروفيات", 34 * K, {x0 + pw, top}, IM_COL32(255, 255, 255, 255), 1);
  char b[96]; std::snprintf(b, sizeof b, "%d من %d · %d%%", have, NTROPHIES, have * 100 / NTROPHIES); text(b, 16 * K, {x0 + pw, top + 44 * K}, IM_COL32(200, 206, 212, 255), 1);
  dl->AddRectFilled({x0, top + 70 * K}, {x0 + pw, top + 76 * K}, IM_COL32(40, 46, 52, 255)); dl->AddRectFilled({x0 + pw - pw * have / NTROPHIES, top + 70 * K}, {x0 + pw, top + 76 * K}, IM_COL32(232, 184, 60, 255));
  cup({x0 + 30 * K, top + 30 * K}, 26 * K, 'p', plat); text(plat ? "البلاتيني: معك" : "البلاتيني: اجمع الـ 100", 14 * K, {x0 + 64 * K, top + 22 * K}, plat ? IM_COL32(165, 220, 238, 255) : IM_COL32(150, 156, 162, 255));
  text("Esc للرجوع · العجلة للتمرير", 12 * K, {x0, top + 48 * K}, IM_COL32(150, 156, 162, 200));
  const float listTop = top + 92 * K, rowH = 64 * K, colW = (pw - 16 * K) / 2; const int rows = (NTROPHIES + 1) / 2; const float maxScroll = std::max(0.f, rows * rowH - (S.y - listTop - 20 * K));
  troScroll = std::clamp(troScroll - ImGui::GetIO().MouseWheel * rowH * 1.5f, 0.f, maxScroll);
  dl->PushClipRect({0, listTop}, {S.x, S.y - 10 * K}, true);
  for (int i = 0; i < NTROPHIES; i++) { const TrophyDef& t = TROPHIES[i]; const bool on = g_have.count(t.id) > 0; const int col = i % 2, row = i / 2;
    const float rx1 = x0 + pw - col * (colW + 16 * K), rx0 = rx1 - colW, ry = listTop + row * rowH - troScroll; if (ry > S.y || ry + rowH < listTop) continue;
    dl->AddRectFilled({rx0, ry}, {rx1, ry + rowH - 8 * K}, on ? IM_COL32(26, 32, 40, 255) : IM_COL32(18, 22, 28, 255), 6 * K); if (on) dl->AddRect({rx0, ry}, {rx1, ry + rowH - 8 * K}, tierCol(t.tier, 160), 6 * K, 0, 1.5f * K);
    cup({rx1 - 30 * K, ry + (rowH - 8 * K) / 2}, 20 * K, t.tier, on);
    text(t.name, 16 * K, {rx1 - 60 * K, ry + 7 * K}, on ? IM_COL32(255, 255, 255, 255) : IM_COL32(190, 196, 202, 255), 1);
    text(t.how, 12 * K, {rx1 - 60 * K, ry + 29 * K}, IM_COL32(160, 166, 172, 255), 1);
    if (!on) { const double v = std::min(troValue(t), t.target); const float bw = 120 * K, p = (float)(v / t.target); dl->AddRectFilled({rx0 + 12 * K, ry + 24 * K}, {rx0 + 12 * K + bw, ry + 30 * K}, IM_COL32(40, 46, 52, 255)); dl->AddRectFilled({rx0 + 12 * K + bw * (1 - p), ry + 24 * K}, {rx0 + 12 * K + bw, ry + 30 * K}, tierCol(t.tier, 255));
      char q[64]; std::snprintf(q, sizeof q, "%.0f / %.0f", std::floor(v), t.target); text(q, 11 * K, {rx0 + 12 * K, ry + 34 * K}, IM_COL32(150, 156, 162, 255)); } }
  dl->PopClipRect();
}

// ---------------------------------------------------------------- the save
void Life::saveTo(std::string& out) const {
  char b[200]; std::snprintf(b, sizeof b, "life t %.5f %d %d %.1f\nlife sv %.2f %.2f %.2f %.2f %d\n", tod, day, wx, wxT, hp, food, water, air, dead ? 1 : 0); out += b;
  for (auto& [m, g] : guns_) { std::snprintf(b, sizeof b, "life gun %d %d %d\nlife gdu %d %.2f\n", m, g.mag, g.loaded, m, g.du); out += b;
    if (g.init) { std::snprintf(b, sizeof b, "life gatt %d %d %d %d %d %d %d %d %d\n", m, g.att[0], g.att[1], g.att[2], g.att[3], g.att[4], g.zoom, g.rc, g.dev ? 1 : 0); out += b; if (g.zero) { std::snprintf(b, sizeof b, "life gzero %d %d\n", m, g.zero); out += b; } } }
  { std::snprintf(b, sizeof b, "life body %.2f %.2f %.2f %.4f %.4f %d %d %d %d\n", sta, pee, poo, wgt, mus, hasBed ? 1 : 0, bed.x, bed.y, bed.z); out += b; }
  if (zr) out += "life zr\n";   // an island world: each visit starts from round 1
  { std::snprintf(b, sizeof b, "life lv %d %d %.1f %d %d %d %d %d %d %d %.2f %.1f %d\n", lvl, lvPts, lvXpNow, lvUpg[0], lvUpg[1], lvUpg[2], lvUpg[3], lvUpg[4], lvUpg[5], bleed ? 1 : 0, bleedT, oh, lvUpg[6]); out += b; }
  { std::snprintf(b, sizeof b, "life inf %.3f %.2f %.1f %.1f\n", inf, infE, hpBoostT, hpBoostM); out += b; }
  for (auto& n : nests_) if (!n.dead) { std::snprintf(b, sizeof b, "life nest %d %d %d %d %d\n", n.h.x, n.h.y, n.h.z, n.born, n.grown ? 1 : 0); out += b; }
  if (hasAlt) { std::snprintf(b, sizeof b, "life alt %06x %06x %06x %06x %06x %06x\n", alt.skin, alt.hair, alt.shirt, alt.pants, alt.shoes, alt.eyes); out += b; }
  for (auto& t : turned_) { std::snprintf(b, sizeof b, "life turned %.2f %.2f %.2f %d %06x %06x %06x %06x %06x\n", t.p.x, t.p.y, t.p.z, t.lv, t.look.skin, t.look.hair, t.look.shirt, t.look.pants, t.look.shoes); out += b; }
  if (cityOn && !cityT.empty()) { std::snprintf(b, sizeof b, "life city %.2f %.2f %d %d %.2f %.2f %.3f %.3f %.2f\n", cityOX, cityOZ, cityGC, cityN, cityMoney, cityDay, camTXW, camTZW, camDistW); out += b;
    for (size_t i = 0; i < cityT.size(); i++) { const CityTile& q = cityT[i]; if (!q.t && !q.z) continue; std::snprintf(b, sizeof b, "life ct %d %d %d %d %d %d\n", (int)i, q.t, q.z, q.lv, q.var, q.age); out += b; } }
  if (stOn) { std::snprintf(b, sizeof b, "life st %d %d %d %.2f %.2f %.2f %d", stCh, stStep, stAllies, stOrg.x, stOrg.y, stOrg.z, (int)stSites.size()); out += b;
    for (size_t i = 0; i < stSites.size(); i++) { std::snprintf(b, sizeof b, " %.2f %.2f %.2f %d", stSites[i].x, stSites[i].y, stSites[i].z, i < stBuilt.size() ? (int)stBuilt[i] : 0); out += b; } out += "\n"; }
  else if (stPending >= 0) { std::snprintf(b, sizeof b, "life stp %d\n", stPending); out += b; }
  if (seaStartPend) out += "life seap\n";
  for (auto& [i, k] : remLink) { std::snprintf(b, sizeof b, "life rem %d %d %d %d\n", i, k.x, k.y, k.z); out += b; }
  for (auto& d : doors) { std::snprintf(b, sizeof b, "life door %d %d %d %d %d %d %d\n", d.b.x, d.b.y, d.b.z, d.b.s, d.b.sy, d.b.m, d.b.r); out += b; }
  { std::snprintf(b, sizeof b, "life inj %d %d %d %d\n", injS[0], injS[1], injS[2], injH); out += b; }
  for (auto& o : sgBuilt_) { std::snprintf(b, sizeof b, "life sgb %d %d %d\n", o.x, o.y, o.z); out += b; }
  for (auto& l : links) { std::snprintf(b, sizeof b, "life link %d %d %d %d %d %d %d %d %d\n", l.a.x, l.a.y, l.a.z, l.b.x, l.b.y, l.b.z, l.ap, l.bp, l.big ? 1 : 0); out += b; }
  for (auto& [k, s] : elSt_) { std::snprintf(b, sizeof b, "life el %d %d %d %d %g %g %g %.1f %d %d %d %d %d %d %u ", k.x, k.y, k.z, s.m, s.amt, s.sec, s.r, s.e, s.tgt, s.f, s.fuel, s.n, s.on ? 1 : 0, s.v ? 1 : 0, s.c); out += b; out += s.txt.empty() ? std::string("OPEN") : s.txt; out += "\n"; }
  for (auto& k : switchesOff) { std::snprintf(b, sizeof b, "life swoff %d %d %d\n", k.x, k.y, k.z); out += b; }
  for (auto& [k, M] : micro_) { if (M.empty()) continue; out += "life mic " + std::to_string(k[0]) + " " + std::to_string(k[1]) + " " + std::to_string(k[2]); for (auto& [i, m] : M) out += " " + std::to_string(i) + ":" + std::to_string(m); out += "\n"; }
  for (auto& [k, d] : emd_) out += "life emd " + std::to_string(k[0]) + " " + std::to_string(k[1]) + " " + std::to_string(k[2]) + " " + engMdCode(d) + "\n";
  for (auto& c : cars) { std::snprintf(b, sizeof b, "life car %d %.3f %.3f %.3f %.4f %d %.1f\n", c.m, c.p.x, c.p.y, c.p.z, c.yaw, c.boat ? 1 : 0, c.hp); out += b;
    if (c.rail) { std::snprintf(b, sizeof b, "life crs %d %.3f %d\n", c.rsTr, c.rsS, c.rsDir); out += b; }
    for (auto& q : c.parts) { std::snprintf(b, sizeof b, "life cp %.3f %.3f %.3f %.3f %.3f %d %d %d", q.lo.x, q.lo.y, q.lo.z, q.s, q.sy, q.m, q.r, q.sh); out += b; out += q.md.any() ? " " + engMdCode(q.md) + "\n" : "\n"; } }
  if (drgDead_) out += "life drgdead\n";
  for (auto& k : dgBuilt_) out += "life dgb " + k + "\n"; for (auto& k : dgDone_) out += "life dgd " + k + "\n"; for (auto& k : dgLit_) out += "life dgl " + k + "\n";
  for (auto& t : tracks) { std::snprintf(b, sizeof b, "life trk %d %.3f %.3f %.3f %.3f %.3f %.3f %.5f %.5f %.5f %.5f %d %.3f %d %.3f\n", t.m, t.a.x, t.a.y, t.a.z, t.b.x, t.b.y, t.b.z, t.ta.x, t.ta.y, t.tb.x, t.tb.y, t.attJ[0], t.attS[0], t.attJ[1], t.attS[1]); out += b; }
  for (auto& c : trains) { std::snprintf(b, sizeof b, "life tcs %d %.3f %d %.3f %d", c.head.tr, c.head.s, c.head.dir, c.sp, (int)c.cars.size()); out += b;
    for (auto& tc : c.cars) { std::snprintf(b, sizeof b, " %d %d %.1f", tc.m, (tc.rev ? 1 : 0) | (tc.load ? 2 : 0) | (tc.hb ? 4 : 0), tc.hp); out += b; } out += "\n"; }
  for (auto& m : mobs) if (!MD[m.kind].hostile && m.kind != MK_ALLY) { std::snprintf(b, sizeof b, "life mob %d %.3f %.3f %.3f %.2f", m.kind, m.p.x, m.p.y, m.p.z, m.hp); out += b; if (m.kind == MK_VILL) { std::snprintf(b, sizeof b, " %d %d %.1f %d %d", m.prof, m.num, m.fr, m.follow ? 1 : 0, m.female ? 1 : 0); out += b; } out += "\n"; }
}
bool Life::loadLine(const std::string& line) {
  if (line.rfind("life ", 0) != 0) return false; std::istringstream l(line.substr(5)); std::string w; l >> w;
  if (w == "t") { l >> tod >> day >> wx >> wxT; tod = std::fmod(std::max(0.0, tod), 1.0); wx = std::clamp(wx, 0, 4); mixCl = WX[wx].cl; mixDark = WX[wx].dark; mixRain = WX[wx].rain; mixFog = WX[wx].fog; }
  else if (w == "gdu") { int m; float du; if (l >> m >> du) guns_[m].du = du; }
  else if (w == "body") { int hb = 0; l >> sta >> pee >> poo >> wgt >> mus >> hb >> bed.x >> bed.y >> bed.z; hasBed = hb != 0; }
  else if (w == "sv") { int d = 0; l >> hp >> food >> water >> air >> d; dead = d != 0; if (dead) why = "—"; }
  else if (w == "zr") zrPending = true;
  else if (w == "stp") { l >> stPending; }
  else if (w == "seap") seaStartPend = true;
  else if (w == "lv") { int bl = 0; l >> lvl >> lvPts >> lvXpNow; for (int i = 0; i < 6; i++) l >> lvUpg[i]; l >> bl >> bleedT >> oh; if (!(l >> lvUpg[6])) lvUpg[6] = 0; bleed = bl != 0; lvl = std::max(1, lvl); for (int& u : lvUpg) u = std::clamp(u, 0, 10); }
  else if (w == "inf") { l >> inf >> infE >> hpBoostT >> hpBoostM; }
  else if (w == "nest") { Nest n; int g = 0; l >> n.h.x >> n.h.y >> n.h.z >> n.born >> g; n.grown = g != 0; nests_.push_back(n); }
  else if (w == "alt") { l >> std::hex >> alt.skin >> alt.hair >> alt.shirt >> alt.pants >> alt.shoes >> alt.eyes; hasAlt = true; }
  else if (w == "turned") { Turned t; l >> t.p.x >> t.p.y >> t.p.z >> t.lv >> std::hex >> t.look.skin >> t.look.hair >> t.look.shirt >> t.look.pants >> t.look.shoes; turned_.push_back(t); }
  else if (w == "city") { int n = 96; l >> cityOX >> cityOZ >> cityGC >> n >> cityMoney >> cityDay >> camTXW >> camTZW >> camDistW; cityN = std::clamp(n, 8, 256); cityT.assign((size_t)cityN * cityN, CityTile()); camTX = camTXW; camTZ = camTZW; camDist = camDistW; }
  else if (w == "ct") { int i, t, z, lv, var, age; if (l >> i >> t >> z >> lv >> var >> age && i >= 0 && i < (int)cityT.size()) { CityTile& q = cityT[(size_t)i]; q.t = (uint8_t)t; q.z = (uint8_t)z; q.lv = (uint8_t)lv; q.var = (uint8_t)var; q.age = (uint16_t)age; } }
  else if (w == "st") { int ch, stp, al, n; double x, y, z; if (l >> ch >> stp >> al >> x >> y >> z >> n && ch >= 0 && ch < stN()) { stOn = true; stCh = ch; stStep = stp; stAllies = al; stOrg = {x, y, z}; stSites.clear(); stBuilt.clear();
      for (int i = 0; i < n; i++) { double a, b2, c2; int bt; if (!(l >> a >> b2 >> c2 >> bt)) break; stSites.push_back(glm::dvec3(a, b2, c2)); stBuilt.push_back((char)bt); }
      while ((int)stSites.size() < stC(ch).nSites) { const auto& s2 = stC(ch).sites[stSites.size()]; stSites.push_back(glm::dvec3(x + s2.x, 0, z + s2.z)); stBuilt.push_back(0); }
      stResume_ = true; } }
  else if (w == "drgdead") drgDead_ = true;
  else if (w == "dgb") { std::string k; l >> k; dgBuilt_.insert(k); } else if (w == "dgd") { std::string k; l >> k; dgDone_.insert(k); } else if (w == "dgl") { std::string k; l >> k; dgLit_.insert(k); }
  else if (w == "trk") { Track t; if (l >> t.m >> t.a.x >> t.a.y >> t.a.z >> t.b.x >> t.b.y >> t.b.z >> t.ta.x >> t.ta.y >> t.tb.x >> t.tb.y >> t.attJ[0] >> t.attS[0] >> t.attJ[1] >> t.attS[1]) { trkBuild(t); tracks.push_back(std::move(t)); } }
  else if (w == "tcs") { Consist c; int n = 0; if (l >> c.head.tr >> c.head.s >> c.head.dir >> c.sp >> n && c.head.tr >= 0 && c.head.tr < (int)tracks.size()) { for (int i = 0; i < n; i++) { TCar tc; int rv = 0; if (!(l >> tc.m >> rv >> tc.hp)) break; tc.rev = (rv & 1) != 0; tc.load = (rv & 2) != 0; tc.hb = (rv & 4) != 0; c.cars.push_back(tc); }
      if (!c.cars.empty()) { c.head.dir = c.head.dir < 0 ? -1 : 1; consPose(c); trains.push_back(std::move(c)); } } }
  else if (w == "rem") { int i; glm::ivec3 k; if (l >> i >> k.x >> k.y >> k.z && i >= 0 && i < HOTN) remLink[i] = k; }
  else if (w == "door") { Block b{}; if (l >> b.x >> b.y >> b.z >> b.s >> b.sy >> b.m >> b.r) doors.push_back({b}); }
  else if (w == "link") { Link k; if (l >> k.a.x >> k.a.y >> k.a.z >> k.b.x >> k.b.y >> k.b.z) { int big = 0; if (!(l >> k.ap >> k.bp >> big)) { k.ap = k.bp = -1; } k.big = big != 0; links.push_back(k); } }
  else if (w == "inj") { l >> injS[0] >> injS[1] >> injS[2] >> injH; for (int& q : injS) q = std::clamp(q, 0, 3); injH = std::clamp(injH, 0, 2); }
  else if (w == "sgb") { glm::ivec3 o; if (l >> o.x >> o.y >> o.z) sgBuilt_.push_back(o); }
  else if (w == "el") { glm::ivec3 k; ElSt s; int on = 1, v = 0; unsigned col = 0; if (l >> k.x >> k.y >> k.z >> s.m >> s.amt >> s.sec >> s.r >> s.e >> s.tgt >> s.f >> s.fuel >> s.n >> on >> v >> col) { s.on = on != 0; s.v = v != 0; s.c = col; std::string t; std::getline(l, t); if (!t.empty() && t[0] == ' ') t.erase(0, 1); s.txt = t; elSt_[k] = s; } }
  else if (w == "swoff") { glm::ivec3 k; if (l >> k.x >> k.y >> k.z) { switchesOff.push_back(k); ElSt s; s.m = 656; s.on = false; if (!elSt_.count(k)) elSt_[k] = s; } }
  else if (w == "car") { Car c; c.hp = -1; if (l >> c.m >> c.p.x >> c.p.y >> c.p.z >> c.yaw) { int bt = 0; float hp = 0; if (l >> bt) { c.boat = bt != 0; if (l >> hp) c.hp = hp; } carDims(c); cars.push_back(c); } }
  else if (w == "crs" && !cars.empty()) { Car& c = cars.back(); if (l >> c.rsTr >> c.rsS >> c.rsDir) c.rail = true; }
  else if (w == "mic") { int x, y, z; std::string t; if (l >> x >> y >> z) { auto& M = micro_[{x, y, z}]; while (l >> t) { const size_t c = t.find(':'); if (c == std::string::npos) continue; const int i = std::atoi(t.c_str()), m = std::atoi(t.c_str() + c + 1); if (i >= 0 && i < 8000 && m > 0 && m < NMATS) M[i] = m; } } }
  else if (w == "emd") { int x, y, z; std::string mc; if (l >> x >> y >> z >> mc) { const EngMd d = engMdParse(mc); if (d.any()) emd_[{x, y, z}] = d; } }
  else if (w == "cp" && !cars.empty()) { CarPart q; if (l >> q.lo.x >> q.lo.y >> q.lo.z >> q.s >> q.sy >> q.m) { int r = 0; if (l >> r) q.r = r & 3; { int sh = 0; if (l >> sh) q.sh = sh; std::string mc; if (l >> mc) q.md = engMdParse(mc); } if (q.m == 47 && q.s > .21f) { q.s = .2f; q.sy = .6f; } cars.back().parts.push_back(q); carDims(cars.back()); } }
  else if (w == "gun") { int m, mg, ld; if (l >> m >> mg >> ld) { guns_[m].mag = mg; guns_[m].loaded = ld; } }
  else if (w == "gzero") { int m, z; if (l >> m >> z) guns_[m].zero = std::clamp(z, 25, 800); }
  else if (w == "gatt") { int m, a[5], z, rc, dv; if (l >> m >> a[0] >> a[1] >> a[2] >> a[3] >> a[4] >> z >> rc >> dv) { GunState& g = guns_[m]; for (int i = 0; i < 5; i++) g.att[i] = a[i] >= -1 && a[i] < 14 ? a[i] : -1; g.zoom = z; g.rc = std::clamp(rc, 0, 2); g.dev = dv != 0; g.init = true; } }
  else if (w == "mob") { int k; double x, y, z; float h; if (l >> k >> x >> y >> z >> h && k >= 0 && k < MK_N) { Mob m; m.kind = k; m.p = {x, y, z}; m.maxHp = MD[k].hp; m.hp = h; m.tx = x; m.tz = z; m.sayT = 8; int pf, nm, fl, fe; float fr; if (k == MK_VILL && l >> pf >> nm >> fr >> fl >> fe) { m.prof = pf; m.num = nm; m.fr = fr; m.follow = fl != 0; m.female = fe != 0; vNum_ = std::max(vNum_, nm); } m.lastHp = m.hp; mobs.push_back(m); } }
  return true;
}
}  // namespace blocki
#include "story.inc"
namespace blocki {
void Life::netHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj) {
  ImFont* bf = bodyFont();
  for (const Remote& r : remotes) { if (!r.has || stCine) continue; ImVec2 sp; if (glm::length(r.p - io_.pos) > 96 || !proj(r.p + glm::dvec3(0, 2.25, 0), sp)) continue;   // names over the other players
    const std::string v = pge::visualText(r.name); const ImVec2 ts = bf->CalcTextSizeA(14 * K, FLT_MAX, 0, v.c_str());
    dl->AddRectFilled({sp.x - ts.x / 2 - 8 * K, sp.y - 2 * K}, {sp.x + ts.x / 2 + 8 * K, sp.y + ts.y + 2 * K}, IM_COL32(0, 0, 0, 140), 4 * K); dl->AddText(bf, 14 * K, {sp.x - ts.x / 2, sp.y}, IM_COL32(255, 255, 255, 255), v.c_str()); }
  // the chat: bottom-left above the hotbar; the line being typed under it
  float y = S.y - 150 * K;
  if (chatOpen) { const std::string v = pge::visualText(chatInput + (std::fmod(SDL_GetTicks() / 500.0, 2.0) < 1 ? "|" : " ")); dl->AddRectFilled({16 * K, y}, {S.x * .45f, y + 30 * K}, IM_COL32(0, 0, 0, 170), 4 * K);
    const ImVec2 ts = bf->CalcTextSizeA(16 * K, FLT_MAX, 0, v.c_str()); dl->AddText(bf, 16 * K, {S.x * .45f - 10 * K - ts.x, y + 6 * K}, IM_COL32(255, 255, 255, 255), v.c_str()); }
  y -= 8 * K;
  for (int i = (int)chat.size() - 1; i >= 0; i--) { const ChatLine& c = chat[i]; const float a = chatOpen ? 1.f : std::min(1.f, c.t); if (a <= 0) continue; y -= 26 * K;
    const std::string v = pge::visualText(c.who.empty() ? c.text : c.who + ": " + c.text); const ImVec2 ts = bf->CalcTextSizeA(15 * K, FLT_MAX, 0, v.c_str());
    dl->AddRectFilled({16 * K, y}, {16 * K + ts.x + 20 * K, y + 24 * K}, IM_COL32(0, 0, 0, (int)(130 * a)), 4 * K); dl->AddText(bf, 15 * K, {26 * K, y + 4 * K}, IM_COL32(255, 255, 255, (int)(255 * a)), v.c_str()); }
}
}  // namespace blocki
#include "city.inc"
#include "train.inc"
#include "gunsmith.inc"
#include "arsenal.inc"
#include "held.inc"
#include "villagers.inc"
#include "dungeons.inc"
#include "dragon.inc"
#include "riyadh.inc"
#include "boats.inc"
#include "music.inc"
#include "zround.inc"
#include "shop.inc"
#include "mods.inc"
#include "emods.inc"
#include "micro.inc"
#include "creatures.inc"
#include "lift.inc"
#include "body.inc"
#include "drive.inc"
#include "gunplus.inc"
#include "sea.inc"
#include "electric.inc"
namespace blocki {
// ---- the character's level: experience from breaking, fighting, making; each level gives a point to raise one ability (10 each)
float Life::lvMul(int k) const { return P.mode == Mode::Survival ? (float)lvUpg[k] : 0.f; }
void Life::lvXp(float n) {
  if (P.mode != Mode::Survival || dead || n <= 0) return; lvXpNow += n; int up = 0;
  while (lvXpNow >= 20 + (lvl - 1) * 15) { lvXpNow -= 20 + (lvl - 1) * 15; lvl++; lvPts++; up++; }
  if (up) { P.say("وصلت ليفل " + std::to_string(lvl) + " · عندك " + std::to_string(lvPts) + " نقطة تطوير (L)"); sound("radio", nullptr, .5f, 2.f); statMax("level", lvl); } }
// the bandage stops bleeding (+10); the blood syringe fills health and gives up to 30 more
bool Life::useMed(int m) {
  if (P.mode != Mode::Survival || dead || P.inv.count(m) <= 0) return false;
  if (m == 708) { if (!bleed && hp >= 100) { P.say("ما تنزف ودمك كامل، خلّ الباندج لوقته"); return true; } P.inv.takeHand(P.mode); const bool was = bleed; bleed = false; hp = std::min(100.f, hp + 10); P.say(was ? "وقف النزيف · دمك زاد 10" : "دمك زاد 10"); }
  else { if (hp >= 100 && oh >= 30) { P.say("دمك في أعلى شي يقدر يوصله"); return true; } P.inv.takeHand(P.mode); bleed = false; hp = 100; oh = std::min(30.f, oh + 10); P.say("دمك تعبّى 100% · وعندك حماية زيادة"); }
  sound("eat", nullptr, .6f, 1.6f); return true; }
// the level and first-aid screen (L): the bar, the six abilities with their «+», and making the bandage / syringe from fiber
void Life::drawLevel(ImDrawList* dl, const ImVec2& S, float K) {
  K = std::min(K, S.y / 690.f);   // it fits the window
  ImFont* bf = bodyFont(); ImGuiIO& io = ImGui::GetIO(); const bool click = ImGui::IsMouseClicked(0); const ImVec2 mp = io.MousePos;
  auto text = [&](const std::string& s0, float sz, ImVec2 a, ImU32 col, float al = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); a.x -= ts.x * al; dl->AddText(bf, sz, a, col, s.c_str()); };
  auto btn = [&](ImVec2 a, ImVec2 b, const std::string& t, bool en) { const bool h = en && mp.x >= a.x && mp.x < b.x && mp.y >= a.y && mp.y < b.y; dl->AddRectFilled(a, b, !en ? IM_COL32(50, 50, 50, 230) : h ? IM_COL32(255, 207, 74, 255) : IM_COL32(70, 76, 84, 255), 5 * K);
    text(t, 14 * K, {(a.x + b.x) / 2, a.y + (b.y - a.y) / 2 - 9 * K}, h ? IM_COL32(20, 20, 20, 255) : IM_COL32(240, 240, 240, en ? 255 : 120), .5f); return h && click; };
  dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, 150)); const float W = 620 * K, x0 = S.x / 2 - W / 2, x1 = x0 + W; float y = S.y * .12f;
  dl->AddRectFilled({x0, y}, {x1, y + 606 * K}, IM_COL32(18, 20, 24, 240), 10 * K); y += 18 * K;
  const bool sv = P.mode == Mode::Survival; const float need = 20 + (lvl - 1) * 15.f;
  text("ليفل " + std::to_string(lvl), 26 * K, {x1 - 22 * K, y}, IM_COL32(255, 207, 74, 255), 1); text(lvPts ? "نقاط التطوير: " + std::to_string(lvPts) : "ما عندك نقاط الحين", 15 * K, {x0 + 22 * K, y + 8 * K}, IM_COL32(220, 220, 220, 255)); y += 42 * K;
  dl->AddRectFilled({x0 + 22 * K, y}, {x1 - 22 * K, y + 8 * K}, IM_COL32(40, 40, 40, 255), 4 * K); dl->AddRectFilled({x1 - 22 * K - (W - 44 * K) * std::min(1.f, lvXpNow / need), y}, {x1 - 22 * K, y + 8 * K}, IM_COL32(255, 207, 74, 255), 4 * K); y += 20 * K;
  if (!sv) { text("الخبرة تنجمع في وضع النجاة: تكسير البلوكات، قتل الوحوش، والصناعة", 13 * K, {S.x / 2, y}, IM_COL32(180, 180, 180, 255), .5f); } y += 26 * K;
  static const char* NM[7][2] = {{"الضرب", "ضرب أقوى"}, {"الجوع", "جوع أبطأ"}, {"السرعة", "حركة أسرع"}, {"الصحة", "ضرر أقل"}, {"العطش", "عطش أبطأ"}, {"التعدين", "تكسير أسرع"}, {"التحمل", "تحوّل أبطأ"}};
  for (int i = 0; i < 7; i++) { const float ry = y + i * 46 * K; text(NM[i][0], 17 * K, {x1 - 22 * K, ry + 4 * K}, IM_COL32(255, 255, 255, 255), 1); text(NM[i][1], 12.5f * K, {x1 - 110 * K, ry + 8 * K}, IM_COL32(170, 170, 170, 255), 1);
    for (int q = 0; q < 10; q++) dl->AddRectFilled({x0 + 80 * K + q * 18 * K, ry + 8 * K}, {x0 + 94 * K + q * 18 * K, ry + 22 * K}, q < lvUpg[i] ? IM_COL32(255, 207, 74, 255) : IM_COL32(60, 60, 60, 255), 2 * K);
    if (btn({x0 + 22 * K, ry + 2 * K}, {x0 + 66 * K, ry + 30 * K}, "+", sv && lvPts > 0 && lvUpg[i] < 10)) { lvUpg[i]++; lvPts--; sound("radio", nullptr, .3f, 1.8f); } }
  y += 7 * 46 * K + 10 * K; dl->AddLine({x0 + 22 * K, y}, {x1 - 22 * K, y}, IM_COL32(255, 255, 255, 40)); y += 12 * K;
  const int fib = P.inv.count(707); text("الإسعاف · عندك " + std::to_string(fib) + " فايبر (من أوراق الشجر والعشب)", 16 * K, {x1 - 22 * K, y}, IM_COL32(255, 255, 255, 255), 1); y += 34 * K;
  struct Rec { int o, need; const char* d; } R2[2] = {{708, 10, "باندج: يوقف النزيف ويزيد دمك 10"}, {709, 1000, "إبرة دم: تعبّي دمك وتعطيك حماية 10 (لين 30)"}};
  for (auto& r : R2) { text(std::string(r.d) + " · " + std::to_string(r.need) + " فايبر", 14 * K, {x1 - 22 * K, y + 6 * K}, IM_COL32(220, 220, 220, 255), 1);
    for (int t : {1, 5}) { const float bx = x0 + 22 * K + (t == 5 ? 90 * K : 0); const bool can = !sv || fib >= r.need * t;
      if (btn({bx, y}, {bx + 80 * K, y + 30 * K}, t == 1 ? "اصنع" : "×5", can)) { if (sv) { P.inv.take(707, r.need * t); P.give(r.o, t); lvXp((float)t); } else P.give(r.o, t); P.say("صنعت " + std::string(MAT_NAME[r.o]) + " ×" + std::to_string(t)); sound("craft", nullptr, .5f); } }
    y += 40 * K; }
  text("L أو Esc للإغلاق", 12 * K, {S.x / 2, S.y * .12f + 606 * K - 24 * K}, IM_COL32(160, 160, 160, 255), .5f);
}
// ---- a trunk cut: the tree above it (its logs and leaves, not what players built) comes down, tipping away from you
void Life::treeCut(int m, const glm::dvec3& at, const LifeIO& io) {
  (void)m; const int cx = (int)std::floor(at.x / C), cy = (int)std::floor(at.y / C), cz = (int)std::floor(at.z / C);
  auto isTree = [&](const Block* b) { return b && !b->p && b->m > 0 && b->m < NMATS && (nameHas(b->m, "جذع") || nameHas(b->m, "أوراق")); };
  std::vector<Block> got; std::set<std::tuple<int, int, int>> seen; std::vector<glm::ivec3> q;
  for (int d = 1; d <= 6; d++) if (const Block* b = W.blockAt(cx, cy + d, cz)) { if (isTree(b) && nameHas(b->m, "جذع")) { q.push_back({b->x, b->y, b->z}); break; } else if (!isTree(b)) return; }
  if (q.empty()) return;
  // what holds the tree up besides this trunk? a log resting on the ground elsewhere keeps it standing
  while (!q.empty() && got.size() < 900) { const glm::ivec3 c = q.back(); q.pop_back(); const Block* b = W.blockAt(c.x, c.y, c.z); if (!isTree(b)) continue;
    if (!seen.insert({b->x, b->y, b->z}).second) continue; got.push_back(*b); const int s = b->s, sy = b->sy ? b->sy : b->s;
    if (std::hypot((b->x - cx) * C, (b->z - cz) * C) > 9) continue;
    const int nb[6][3] = {{-1, 0, 0}, {s, 0, 0}, {0, -1, 0}, {0, sy, 0}, {0, 0, -1}, {0, 0, s}};
    for (auto& d : nb) for (int o = 0; o < s; o += std::max(1, s / 2)) { const int x = b->x + (d[0] ? d[0] : o), y = b->y + (d[1] ? d[1] : 0), z = b->z + (d[2] ? d[2] : o); if (y < cy) continue; if (const Block* n = W.blockAt(x, y, z)) if (isTree(n)) q.push_back({x, y, z}); } }
  if (got.size() < 3) return;
  Fall f; f.pivot = glm::dvec3((cx + .5) * C, (cy + 1) * C, (cz + .5) * C); const glm::dvec3 away(io.fwd.x, 0, io.fwd.z); const double L = glm::length(away);
  const glm::dvec3 dir = L > .01 ? away / L : glm::dvec3(1, 0, 0); f.axis = glm::vec3((float)dir.z, 0, (float)-dir.x);   // it tips the way you face
  int logs = 0;
  for (const Block& b : got) { const bool log = nameHas(b.m, "جذع"); if (log) logs += std::max(1, b.s / 5); const int t0 = MATS[b.m].t0;
    (void)t0; f.b.push_back({glm::vec3((float)((b.x + b.s * .5) * C - f.pivot.x), (float)((b.y + (b.sy ? b.sy : b.s) * .5) * C - f.pivot.y), (float)((b.z + b.s * .5) * C - f.pivot.z)), (float)(b.s * C), log ? 0x6b4a2bu : 0x3f7a2au});
    W.breakAt(b.x, b.y, b.z); }
  falls_.push_back(f); sound("land", &at, 1.f, .5f); stat("treesDown");
  if (P.mode == Mode::Survival) { const int logM = [&] { for (const Block& b : got) if (nameHas(b.m, "جذع")) return b.m; return 5; }(); const glm::dvec3 drop = f.pivot + dir * 3.0;
    P.dropAt(logM, logs, drop); P.dropAt(707, std::max(1, (int)(got.size() - logs) / 4), drop + glm::dvec3(0, .5, 0)); }
}
}  // namespace blocki
namespace blocki {
void Life::infBite(float add) {
  if (dead || turnT > 0 || P.mode != Mode::Survival) return; const float was = inf; inf = std::min(100.f, inf + add); infFlash = 1;
  if (was <= 0) P.say("انعضّيت! صرت مصاب بالعدوى " + std::to_string((int)std::round(inf)) + "% · عالجها بجهاز الحقن والمصل");
  sound("hurt", nullptr, .6f, .5f); }
// the injector: a needle head (it breaks: you keep the broken one) and up to three serums at once — red 5%, yellow 10% and health up
// to 135 for an hour, green 20% and thirst and hunger full; mixed, the cures add up and the extras drop to +10 health / +35 each
bool Life::injHave() const { return P.mode != Mode::Survival || P.inv.count(142) > 0; }
static const char* SER_N3[4] = {"", "الأحمر", "الأصفر", "الأخضر"}; static const int SER_CURE3[4] = {0, 5, 10, 20};
std::vector<std::string> Life::injPlan(int& cure) const {
  int n = 0; bool y = false, g = false; cure = 0; for (int k : injS) if (k) { n++; cure += SER_CURE3[k]; y |= k == 2; g |= k == 3; }
  std::vector<std::string> out{"يعالج " + std::to_string(cure) + "% من العدوى"};
  if (n == 1) { if (y) out.push_back("الصحة القصوى 135% لمدة ساعة"); if (g) out.push_back("يعبّي العطش والجوع والطاقة"); }
  else if (n > 1) { if (y) out.push_back("الصحة القصوى +10% لمدة ساعة"); if (g) out.push_back("العطش والجوع والطاقة +35%"); }
  return out; }
void Life::injLoad(int i, int k) {
  if (injS[i] == k) return;
  if (k && P.mode == Mode::Survival) { if (P.inv.count(144 + k) < 1) { P.say(std::string("ما عندك المصل ") + SER_N3[k]); return; } P.inv.take(144 + k, 1); }
  if (injS[i] && P.mode == Mode::Survival) P.give(144 + injS[i], 1); injS[i] = k; sound("click", nullptr, .5f, 1.8f); }
void Life::injHead() {
  if (injH == 1) { P.say("فيه رأس جديد مركّب"); return; }
  if (P.mode == Mode::Survival) { if (P.inv.count(143) < 1) { P.say("ما عندك رأس حقن"); return; } P.inv.take(143, 1); }
  if (injH == 2) P.give(144, 1);   // the broken one comes off into your bag
  injH = 1; sound("click", nullptr, .6f, .7f); }
// the injector (the original's injUse): a new needle head, at least one serum; it takes a second, then the head is broken and the vials empty
bool Life::useInjector() {
  if (dead || turnT > 0) return false; int n = 0; for (int k : injS) if (k) n++;
  if (!injHave()) { P.say("ما عندك جهاز حقن"); return true; }
  if (injH != 1) { P.say(injH == 2 ? "الرأس مكسور، ركّب رأس جديد (H)" : "ركّب رأس حقن أول (H)"); injOpen = true; return true; }
  if (!n) { P.say("حط مصل في الجهاز أول (H)"); injOpen = true; return true; }
  if (injT > 0) return true; injOpen = false; injT = 1.1; sound("reload", nullptr, .5f, .6f); return true; }
void Life::injTick(double dt) {
  if (injT <= 0) return; injT -= dt; if (injT > 0) return; injT = 0;
  int n = 0; bool y = false, g = false; for (int k : injS) if (k) { n++; y |= k == 2; g |= k == 3; } int cure = 0; const std::vector<std::string> pl = injPlan(cure);
  const float was = inf; inf = std::max(0.f, inf - cure); if (inf <= 0) infE = 0;
  if (y) { const float m = n == 1 ? 135.f : 110.f; if (hpBoostT <= 0 || hpBoostM <= m) { hpBoostM = m; hpBoostT = 3600; } else hpBoostT = std::max(hpBoostT, 3600.f); }
  if (g) { if (n == 1) { food = water = sta = 100; tired = false; } else { food = std::min(100.f, food + 35); water = std::min(100.f, water + 35); sta = std::min(100.f, sta + 35); } }
  std::string s; for (auto& t : pl) s += (s.empty() ? "" : " · ") + t; if (was > 0) s += " · العدوى " + std::to_string((int)std::lround(was)) + "% ← " + std::to_string((int)std::lround(inf)) + "%";
  injS[0] = injS[1] = injS[2] = 0; injH = 2; P.say(s); sound("eat", nullptr, .7f, 1.8f); }
// its card: three vials (red / yellow / green / empty each), the needle head, what it will do
void Life::injPanel(ImDrawList* dl, const ImVec2& S, float K) {
  if (!injOpen) return; if (!injHave()) { injOpen = false; return; }
  ImFont* f = ImGui::GetFont(); const ImVec2 m2 = ImGui::GetIO().MousePos; const bool clk = ImGui::IsMouseClicked(0);
  const float W2 = 620 * K, H2 = 420 * K, x0 = S.x / 2 - W2 / 2, y0 = S.y / 2 - H2 / 2, xr = x0 + W2 - 18 * K;
  dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, 110)); dl->AddRectFilled({x0, y0}, {x0 + W2, y0 + H2}, IM_COL32(22, 26, 32, 245), 10 * K);
  auto T = [&](const std::string& s, float sz, ImVec2 a, ImU32 col, float al = 1) { const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); dl->AddText(f, sz, {a.x - ts.x * al, a.y}, col, v.c_str()); };
  auto B = [&](float x, float y, float w, const std::string& s, bool on, bool en = true, ImU32 dot = 0) { const bool hv = en && m2.x >= x && m2.x < x + w && m2.y >= y && m2.y < y + 30 * K;
    dl->AddRectFilled({x, y}, {x + w, y + 30 * K}, !en ? IM_COL32(40, 42, 46, 255) : on ? IM_COL32(255, 210, 61, 255) : hv ? IM_COL32(80, 86, 96, 255) : IM_COL32(56, 60, 68, 255), 5 * K);
    if (dot) dl->AddCircleFilled({x + w - 14 * K, y + 15 * K}, 6 * K, dot); T(s, 13 * K, {x + w / 2 - (dot ? 6 * K : 0), y + 7 * K}, !en ? IM_COL32(110, 110, 110, 255) : on ? IM_COL32(0, 0, 0, 255) : IM_COL32(235, 235, 235, 255), .5f); return hv && clk; };
  float y = y0 + 16 * K; T("جهاز الحقن", 20 * K, {xr, y}, IM_COL32(255, 255, 255, 255)); if (B(x0 + 14 * K, y, 40 * K, "X", false)) injOpen = false; y += 30 * K;
  T("3 خانات للمصل · تختار واحد أو اثنين أو ثلاثة مع بعض", 13 * K, {xr, y}, IM_COL32(180, 185, 190, 255)); y += 30 * K;
  static const ImU32 SC[4] = {IM_COL32(159, 216, 232, 255), IM_COL32(216, 50, 58, 255), IM_COL32(242, 198, 46, 255), IM_COL32(62, 200, 90, 255)};
  const float cw = (W2 - 36 * K - 20 * K) / 3; const bool sv = P.mode == Mode::Survival;
  for (int i = 0; i < 3; i++) { const float cx = xr - (i + 1) * cw - i * 10 * K; T("الخانة " + std::to_string(i + 1), 14 * K, {cx + cw, y}, IM_COL32(230, 230, 230, 255));
    dl->AddRectFilled({cx + cw - 30 * K, y + 22 * K}, {cx + cw - 6 * K, y + 70 * K}, SC[injS[i]], 4 * K); float yy = y + 22 * K;
    for (int k = 1; k <= 3; k++) { const int have = sv ? P.inv.count(144 + k) : 99; if (B(cx, yy, cw - 40 * K, std::string(SER_N3[k]) + " " + (sv ? std::to_string(have) : std::string("∞")), injS[i] == k, injS[i] == k || have > 0, SC[k])) injLoad(i, k); yy += 34 * K; }
    if (B(cx, yy, cw - 40 * K, "فاضية", injS[i] == 0)) injLoad(i, 0); }
  y += 22 * K + 4 * 34 * K + 10 * K;
  T(std::string("الرأس: ") + (injH == 1 ? "رأس جديد" : injH == 2 ? "الرأس مكسور" : "ما فيه رأس"), 15 * K, {xr, y + 6 * K}, injH == 1 ? IM_COL32(125, 255, 138, 255) : IM_COL32(255, 120, 100, 255));
  if (B(x0 + 18 * K, y, 230 * K, "ركّب رأس جديد (عندك " + (sv ? std::to_string(P.inv.count(143)) : std::string("∞")) + ")", false, injH != 1 && (!sv || P.inv.count(143) > 0))) injHead(); y += 42 * K;
  int cure = 0; int n = 0; for (int k : injS) if (k) n++; const std::vector<std::string> pl = injPlan(cure); std::string sum; for (auto& t : pl) sum += (sum.empty() ? "" : " · ") + t;
  T(n ? sum + (n > 1 ? " (الدمج: العلاج يتجمع، والإضافات تقل)" : "") : std::string("حط مصل في خانة وحدة على الأقل"), 13 * K, {xr, y}, IM_COL32(255, 222, 40, 255)); y += 30 * K;
  if (B(xr - 160 * K, y, 160 * K, "احقن الحين", true, injH == 1 && n > 0)) useInjector(); if (B(xr - 330 * K, y, 160 * K, "سكّر", false)) injOpen = false; y += 40 * K;
  T("وأنت ماسك الجهاز: زر الفأرة الأيمن يحقن · H يفتح هذي اللوحة", 12 * K, {xr, y}, IM_COL32(170, 175, 180, 255));
}
// the turn: your character becomes a zombie that stays in the world, what it carried falls beside it, and a new one carries on (same level)
void Life::infTurn() {
  if (turnT > 0) return; turnT = 4; const glm::dvec3 at = io_.pos; const CharLook old = hasAlt ? alt : g_look;
  // what it carried falls where it was
  for (int i = 0; i < HOTN; i++) { if (P.inv.hot[i] && P.inv.hn[i] > 0) P.dropAt(P.inv.hot[i], P.inv.hn[i], at + glm::dvec3(.3 * (i % 3), .4, .3 * (i / 3))); P.inv.hot[i] = 0; P.inv.hn[i] = 0; }
  for (auto& [m, n] : P.inv.bag) if (n > 0) P.dropAt(m, n, at + glm::dvec3(0, .6, 0)); P.inv.bag.clear();
  Turned t; t.p = at; t.look = old; t.lv = std::clamp(lvl / 20 + 1, 1, 5); turned_.push_back(t);
  spawn(MK_WALKER, at); Mob& z = mobs.back(); z.turned = (int)turned_.size() - 1; z.zl = t.lv; z.hp = z.maxHp = MD[MK_WALKER].hp * (1 + .45f * (t.lv - 1)); z.atk = 30;   // it leaves you alone a while
  // a new character
  std::uniform_int_distribution<int> R6(0, 5); static const uint32_t SK[6] = {0xe0b48c, 0xc89064, 0x9a6a48, 0x6e4a32, 0xf0c8a0, 0xb07a52}, HR[6] = {0x1a1410, 0x3a2a1a, 0x6a4a2a, 0xc8a060, 0x2a2a2a, 0x8a3a1a}, SH[6] = {0x2f7fd8, 0xd83a3a, 0x3aa860, 0xe0a030, 0x7a4ad8, 0x404448}, PA[6] = {0x2f3a4a, 0x3a3a3a, 0x4a3a2a, 0x22304a, 0x1e1e1e, 0x5a5a5a};
  alt = old; alt.skin = SK[R6(rng_)]; alt.hair = HR[R6(rng_)]; alt.shirt = SH[R6(rng_)]; alt.pants = PA[R6(rng_)]; alt.eyes = 0x2a5a8a; hasAlt = true;
  inf = 0; infE = 0; hpBoostT = 0; hpBoostM = 100; bleed = false; oh = 0; hp = 100; food = water = 100; respawnAsked = true; stat("turns");
  sound("thunder", nullptr, .8f, .5f); }
}  // namespace blocki
namespace blocki {
int Life::nestLv(const Nest& n) const { return std::clamp(1 + std::max(0, day - n.born), 1, 5); }
bool Life::nearLight(const glm::dvec3& p, double r) {
  for (auto& l : lit_) if (glm::length(l.p - p) < r) return true;
  const int R = (int)r; for (int dz = -R; dz <= R; dz++) for (int dx = -R; dx <= R; dx++) { if (dx * dx + dz * dz > R * R) continue; for (int dy = -2; dy <= 3; dy++) {
        const Block* b = W.blockAt((int)std::floor((p.x + dx) / C), (int)std::floor((p.y + dy) / C), (int)std::floor((p.z + dz) / C)); if (b && (b->m == 120 || b->m == 140 || b->m == 332 || b->m == 344 || b->m == 361 || b->m == 666)) return true; } }
  return false; }
void Life::nestTick(double dt, const LifeIO& io) {
  const bool sv = P.mode == Mode::Survival; std::uniform_real_distribution<double> R(0, 1);
  // the hearts near you (placed by a player in creative, or grown by the world)
  nestScanT_ -= dt; if (nestScanT_ <= 0) { nestScanT_ = .15; static int rot = 0; rot = (rot + 1) % 25; const int px = (int)std::floor(io.pos.x / C), pz = (int)std::floor(io.pos.z / C);   // one chunk of the 5 × 5 round you each time (a chunk's list is long)
    { const int cx = rot % 5 - 2, cz = rot / 5 - 2; const Chunk* ch = W.chunkAt(px + cx * CS, pz + cz * CS); if (ch && ch->gen)
        for (size_t i = 1; i < ch->b.size() && i < 65536; i++) { const Block& b = ch->b[i]; if (b.m != 711) continue; bool known = false; for (auto& n : nests_) if (n.h == glm::ivec3(b.x, b.y, b.z)) known = true;
          if (!known) { Nest n; n.h = {b.x, b.y, b.z}; n.born = day; nests_.push_back(n); } } } }
  // a survival world grows a nest now and then: one an in-game day at most, 60–120 m from you, on open ground
  if (sv && !zr && !cityOn && !(stOn && stCh % 5 < 2)) { nestNewT_ -= dt; if (nestNewT_ <= 0) { nestNewT_ = 300 + R(rng_) * 300; int live = 0; for (auto& n : nests_) if (!n.dead) live++;
      if (live < 4 && R(rng_) < .5) { const double a = R(rng_) * 6.283, r = 60 + R(rng_) * 60; const double x = io.pos.x + std::cos(a) * r, z = io.pos.z + std::sin(a) * r; const int gx = (int)std::floor(x / C / 5) * 5, gz = (int)std::floor(z / C / 5) * 5;
        if (W.chunkAt(gx, gz)) { const int t = W.topSolid(gx, gz); int py = -1; if (t > 0 && t + 12 <= HC && !W.waterAt(gx, t, gz)) for (int y = t; y < t + 8 && py < 0; y++) if (W.place(gx, y, gz, 5, 711)) py = y; if (py >= 0) { Nest n; n.h = {gx, py, gz}; n.born = day; nests_.push_back(n); } } } } }
  for (size_t ni = 0; ni < nests_.size();) { Nest& n = nests_[ni]; const glm::dvec3 c((n.h.x + 2.5) * C, (n.h.y + 5) * C, (n.h.z + 2.5) * C); const double d = std::hypot(c.x - io.pos.x, c.z - io.pos.z);
    const Block* hb = W.chunkAt(n.h.x, n.h.z) ? W.blockAt(n.h.x + 2, n.h.y + 2, n.h.z + 2) : nullptr;
    if (W.chunkAt(n.h.x, n.h.z) && (!hb || hb->m != 711)) {   // the heart is gone: the nest falls apart
      if (!n.dead) { n.dead = true; n.q.clear(); for (int x = n.h.x - 70; x <= n.h.x + 75; x += 2) for (int z = n.h.z - 70; z <= n.h.z + 75; z += 2) for (int y = n.h.y - 25; y <= n.h.y + 40; y += 2) { const Block* b = W.blockAt(x, y, z); if (b && b->m == 710) n.q.push_back({b->x, b->y, b->z}); }
        if (d < 40) { P.say("دمّرت عش الزومبي"); lvXp(25); stat("nests"); } }
      for (int i = 0; i < 12 && !n.q.empty(); i++) { const glm::ivec3 a = n.q.back(); n.q.pop_back(); W.breakAt(a.x, a.y, a.z); }
      if (n.q.empty()) { nests_.erase(nests_.begin() + ni); continue; } ni++; continue; }
    if (!hb) { ni++; continue; }
    // growing: a ring of flesh round the heart, 40 cm pieces, a few a frame (the original's nestPlan)
    if (!n.grown && n.q.empty() && d < 60) { std::mt19937 r((unsigned)(n.h.x * 73856093 ^ n.h.y * 19349663 ^ n.h.z * 83492791)); std::uniform_real_distribution<double> U(0, 1);
      const double cx = n.h.x + 2.5, cz = n.h.z + 2.5, Rr = 7 + 5 * .6 + U(r) * 2; const double ph[3] = {U(r) * 6, U(r) * 6, U(r) * 6}, gaps[2] = {U(r) * 6.28, U(r) * 6.28 + 2.4};
      for (int x = (int)std::floor((cx - Rr - 6) / 2) * 2; x <= cx + Rr + 6; x += 2) for (int z = (int)std::floor((cz - Rr - 6) / 2) * 2; z <= cz + Rr + 6; z += 2) {
        const double dx = x + 1 - cx, dz = z + 1 - cz, dd = std::hypot(dx, dz), a = std::atan2(dz, dx); if (std::max(std::fabs(dx), std::fabs(dz)) < 2.5 + 1.2) continue;
        const double rr = Rr + std::sin(a * 3 + ph[0]) * 1.2 + std::sin(a * 5 + ph[1]) * .7; bool gap = false; for (double g : gaps) if (std::fabs(std::fmod(a - g + 9.42, 6.283) - 3.14) < .32) gap = true;
        int g = -1; for (int y = n.h.y + 5; y >= n.h.y - 6; y--) if (W.blockAt(x, y - 1, z) && W.blockAt(x + 1, y - 1, z + 1)) { g = y; break; } if (g < 0) continue;
        int h = 0; if (std::fabs(dd - rr) < 1.9) h = gap ? 1 : std::max(2, (int)std::round((5 + std::sin(a * 4 + ph[2]) * 2.5 + U(r) * 1.5) / 2)); else if (dd < rr - 1.9) h = 1; else if (dd >= rr + 1.9 && dd < rr + 6 && std::fabs(std::sin(a * 7 + ph[0])) > .9) h = 1;
        for (int k = 0; k < h; k++) n.q.push_back({x, g + k * 2, z}); }
      std::sort(n.q.begin(), n.q.end(), [&](const glm::ivec3& p, const glm::ivec3& q) { return std::hypot(p.x - cx, p.z - cz) > std::hypot(q.x - cx, q.z - cz); });   // the far ones last out of the back
      if (n.q.empty()) n.grown = true; else if (d < 30) P.say("عش زومبي قريب منك…"); }
    for (int i = 0; i < 8 && !n.q.empty(); i++) { const glm::ivec3 a = n.q.back(); n.q.pop_back(); if (a.y >= 0 && a.y + 2 <= HC) W.place(a.x, a.y, a.z, 2, 710); if (n.q.empty()) n.grown = true; }
    // its beat, close by
    if (d < 28) { n.beat -= (float)dt; if (n.beat <= 0) { n.beat = 1.5f; sound("land", &c, (float)(.6 * (1 - d / 28)), .4f); } }
    // the zombies it sends (more with its level), and the level you're told when you come close
    n.alive.erase(std::remove_if(n.alive.begin(), n.alive.end(), [&](int idx) { (void)idx; return false; }), n.alive.end());
    int mine = 0; for (auto& m : mobs) if (m.hp > 0 && isZombie(m.kind) && glm::length(m.p - c) < 30) mine++;
    if (sv && d < 46 && n.grown) { n.t -= (float)dt; if (n.t <= 0 && mine < 6) { n.t = (float)(6 + R(rng_) * 6) / (1 + .2f * (nestLv(n) - 1)); static const int K5[5] = {MK_WALKER, MK_WALKER, MK_RUNNER, MK_CRAWLER, MK_BRUTE};
        spawn(K5[(int)(R(rng_) * std::min(5, 1 + nestLv(n)))], c + glm::dvec3((R(rng_) - .5) * .4, 0, (R(rng_) - .5) * .4)); Mob& z = mobs.back(); const int L = std::clamp(z.zl + (nestLv(n) - 1) / 2, 1, 5);
        z.zl = L; z.hp = z.maxHp = MD[z.kind].hp * (1 + .45f * (L - 1)) * (1 + .1f * (nestLv(n) - 1)); z.zdm = 1 + .25f * (L - 1); z.zsp = 1 + .06f * (L - 1); z.zinf = 5 + 2.5f * (L - 1); z.st = 3; } }
    if (d < 45) { const std::string key = std::to_string(n.h.x) + "," + std::to_string(n.h.z) + "," + std::to_string(nestLv(n)); if (nestSaid_ != key) { nestSaid_ = key; P.say("عش زومبي قريب · المستوى " + std::to_string(nestLv(n)) + (nestLv(n) < 5 ? " · يكبر كل يوم" : " · أقصى مستوى")); } }
    ni++; }
}
}  // namespace blocki
