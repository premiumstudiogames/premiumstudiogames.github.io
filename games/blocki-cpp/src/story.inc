// BLOCK I (C++): BLOCK STORY MODE — the original's story (game.js: CH_META, PART_META, CAST, BUILD, the step machine,
// the cinematic camera; story/part-NN.js: each chapter's places, steps and scenes → story_data.h by tools/gen_story.js).
// Included at the end of life.cpp (it uses its helpers). Each chapter starts in its own world «القصة · BLOCK STORY MODE N ·
// الفصل …»; finishing it opens the next one, which goes on in the same world, and the part's last chapter ends that story.
#include <climits>
#include <deque>
#include "pms.h"
#include "story_data.h"

namespace blocki {
extern std::string g_devDir;
namespace {
std::string g_stFile; std::set<int> g_stDone;
struct CastDef { const char* id; const char* n; uint32_t skin, hair, hat, eyes; };
const CastDef CASTS[] = {{"nasser", "الرقيب ناصر", 0xb07a52, 0x1a1410, 0x4a5a32, 0x2a1a0a}, {"layla", "د. ليلى", 0xd6a884, 0x2a1810, 0x2a1810, 0x3a2a1a},
                         {"fahd", "القائد فهد", 0x9a6a48, 0x3a3a3a, 0x8a1a1a, 0x1a1208}, {"reem", "الطيارة ريم", 0xc8946c, 0x2a1a12, 0x6a6a5a, 0x2a1a0a},
                         {"dheeb", "الذيب", 0x8a5e40, 0x1a1416, 0x2a2224, 0xd83a1a}, {"radio", "إذاعة الطوارئ", 0, 0, 0, 0}, {"news", "نشرة الأخبار", 0, 0, 0, 0}, {"you", "أنت", 0, 0, 0, 0}};
int castIx(const std::string& id) { for (int i = 0; i < 8; i++) if (id == CASTS[i].id) return i; return 5; }
const char* ORD_AR[10] = {"الأول", "الثاني", "الثالث", "الرابع", "الخامس", "السادس", "السابع", "الثامن", "التاسع", "العاشر"};
std::string chName(int ch) { const StChapter& c = stC(ch); return "BLOCK STORY MODE " + std::to_string(c.part) + " · الفصل " + (c.idx >= 1 && c.idx <= 10 ? std::string(ORD_AR[c.idx - 1]) : std::to_string(c.idx)); }
bool hasTok(const char* list, const std::string& t) { std::string s = list ? list : ""; size_t a = 0; while (a <= s.size()) { size_t b = s.find(',', a); if (b == std::string::npos) b = s.size(); if (s.compare(a, b - a, t) == 0) return true; a = b + 1; } return false; }
std::vector<std::string> toks(const char* list) { std::vector<std::string> v; std::string s = list ? list : ""; size_t a = 0; while (a < s.size()) { size_t b = s.find(',', a); if (b == std::string::npos) b = s.size(); if (b > a) v.push_back(s.substr(a, b - a)); a = b + 1; } return v; }
const char* KIND_ZT[MK_N] = {"", "", "", "walker", "runner", "crawler", "brute", "boomer", "raider", "heavy", "", "", "", "archer", "jinn"};
int ztKind(const std::string& t) { if (t == "warlord") return MK_HEAVY; for (int k = 0; k < MK_N; k++) if (t == KIND_ZT[k]) return k; return MK_WALKER; }
// the families a «have» step counts (the original's stFam)
std::vector<int> stFamIds(const std::string& f) {
  std::vector<int> v;
  if (f == "stone") v = {3, 19}; else if (f == "food") v = {63, 65, 125, 132, 431, 433, 435, 437}; else if (f == "cookedMeat") v = {65, 132, 433, 435, 437};
  else if (f == "iron") v = {67}; else if (f == "torch") v = {120};
  else if (f == "log" || f == "plank") for (int m = 1; m < NMATS; m++) { const char* n = MAT_NAME[m]; if (std::strstr(n, "·")) continue;
      if (f == "log" ? !std::strncmp(n, "جذع", std::strlen("جذع")) : !std::strncmp(n, "ألواح", std::strlen("ألواح"))) v.push_back(m); }
  return v; }
}  // namespace

// a part's chapters (places, steps, scenes) come from its file (the PMS part story-NN): read once, kept for the game's life
namespace {
struct PartData { std::deque<std::string> S; std::deque<std::vector<StSite>> sites; std::deque<std::vector<StStep>> steps; std::deque<std::vector<StShot>> shots; std::deque<std::vector<StLine>> lines; std::deque<std::vector<StFx>> fx; bool ok = false; };
PartData g_partData[8];
}
// the chapters: the original's ten, or the developer's story (dev/story.json: «القصة» in the developer hub) in their place
std::vector<StChapter>& stChsV() { static std::vector<StChapter> v(ST_CHAPTERS, ST_CHAPTERS + ST_NCHAPTERS); return v; }
namespace { PartData g_devStory; bool g_devOn = false; }
int stN() { return (int)stChsV().size(); }
StChapter& stC(int ch) { auto& v = stChsV(); static StChapter none{1, 1, "", 3001, 1, 1, "", "", nullptr, 0, nullptr, 0}; return ch >= 0 && ch < (int)v.size() ? v[ch] : none; }
std::vector<int> storyPartChapters(int part) { std::vector<int> o; for (int i = 0; i < stN(); i++) if (stC(i).part == part) o.push_back(i); return o; }
// one chapter's places, steps and scenes (the part files' shape, and the developer's story's)
static void stParse(PartData& D, const json& c, StChapter& C) {
  auto str = [&](const json& v) -> const char* { D.S.push_back(v.is_string() ? v.get<std::string>() : std::string()); return D.S.back().c_str(); };
  auto num = [](const json& o, const char* k, float d) { auto it = o.find(k); return it != o.end() && it->is_number() ? it->get<float>() : d; };
  auto v3 = [](const json& a, float* o) { for (int i = 0; i < 3; i++) o[i] = a.is_array() && a.size() > (size_t)i && a[i].is_number() ? a[i].get<float>() : 0.f; };
  const json nul;
  D.sites.emplace_back(); for (auto& s : c.value("sites", json::array())) if (s.is_array() && s.size() >= 4) D.sites.back().push_back({str(s[0]), str(s[1]), s[2].is_number() ? s[2].get<float>() : 0.f, s[3].is_number() ? s[3].get<float>() : 0.f});
  D.steps.emplace_back();
  for (auto& st : c.value("steps", json::array())) {
    auto f = [&](const char* k) -> const json& { auto it = st.find(k); return it != st.end() ? *it : nul; };
    StStep T{}; T.t = str(f("t")); T.text = str(f("text")); T.hint = str(f("hint")); T.n = (int)num(st, "n", 1); T.fam = str(f("fam")); T.ids = str(f("ids")); T.site = str(f("site")); T.types = str(f("types"));
    T.sec = num(st, "sec", 0); T.m = num(st, "m", 0); T.strikes = (int)num(st, "strikes", 0); T.siren = st.value("siren", false); T.wvEvery = num(st, "wvEvery", 0); T.wvN = (int)num(st, "wvN", 0); T.wvTypes = str(f("wvTypes")); T.who = str(f("who"));
    D.shots.emplace_back();
    for (auto& x : st.value("shots", json::array())) { StShot H{}; H.d = num(x, "d", 5); v3(x.value("p0", json()), H.p0); v3(x.value("p1", json()), H.p1); v3(x.value("l0", json()), H.l0); v3(x.value("l1", json()), H.l1); H.hasL1 = x.value("hasL1", false);
      if (!x.contains("p0")) { H.p0[1] = 3.2f; H.p0[2] = 6; H.p1[1] = 2.6f; H.p1[2] = 4; H.l0[1] = 1.5f; H.l0[2] = -6; }   // a new scene: the camera slides in toward you
      H.t0 = str(x.value("t0", json())); H.t1 = str(x.value("t1", json()));
      D.lines.emplace_back(); for (auto& l : x.value("lines", json::array())) if (l.is_array() && l.size() >= 2) D.lines.back().push_back({str(l[0]), str(l[1])});
      D.fx.emplace_back(); for (auto& e : x.value("fx", json::array())) if (e.is_array() && e.size() >= 7) D.fx.back().push_back({e[0].get<float>(), str(e[1]), str(e[2]), e[3].get<float>(), e[4].get<float>(), e[5].get<float>(), e[6].get<float>()});
      H.lines = D.lines.back().data(); H.nLines = (int)D.lines.back().size(); H.fx = D.fx.back().data(); H.nFx = (int)D.fx.back().size(); D.shots.back().push_back(H); }
    T.shots = D.shots.back().empty() ? nullptr : D.shots.back().data(); T.nShots = (int)D.shots.back().size(); D.steps.back().push_back(T); }
  C.weather = str(c.value("weather", json())); C.sites = D.sites.back().data(); C.nSites = (int)D.sites.back().size(); C.steps = D.steps.back().data(); C.nSteps = (int)D.steps.back().size(); }

bool storyHasPart(int part) { return pmsHas(part == 1 ? "story-01" : "story-02"); }
bool storyLoadPart(int part) {
  if (part < 1 || part > ST_NPARTS) return false; if (g_devOn) return true; PartData& D = g_partData[part - 1]; if (D.ok) return true;
  const std::string f = pmsFile(part == 1 ? "story-01" : "story-02", std::string("data/story/part-") + (part < 10 ? "0" : "") + std::to_string(part) + ".json"); if (f.empty()) return false;
  std::ifstream in(f, std::ios::binary); if (!in) return false; json j; try { j = json::parse(in); } catch (...) { return false; }
  for (auto& c : j.value("chapters", json::array())) { const int idx = c.value("idx", 0); int ch = -1; for (int i = 0; i < stN(); i++) if (stC(i).part == part && stC(i).idx == idx) ch = i; if (ch < 0) continue; stParse(D, c, stC(ch)); }
  D.ok = true; return true; }

// ---- the developer's story: the whole story in one file, written by «القصة» in the developer hub
std::string storyDevFile() { return g_devDir + "story.json"; }
bool storyDevActive() { return g_devOn; }
static void storyBase() { auto& v = stChsV(); v.assign(ST_CHAPTERS, ST_CHAPTERS + ST_NCHAPTERS); for (auto& D : g_partData) D = PartData(); }
bool storyDevLoad() {   // at start and after a save: the developer's story in place of the original (or the original back)
  storyBase(); g_devOn = false; g_devStory = PartData(); if (g_devDir.empty()) return false;
  std::ifstream in(storyDevFile(), std::ios::binary); if (!in) return false; json j; try { j = json::parse(in); } catch (...) { return false; }
  auto chs = j.value("chapters", json::array()); if (!chs.is_array() || chs.empty()) return false;
  auto& v = stChsV(); v.clear(); int cnt[8] = {0};
  for (auto& c : chs) { StChapter C{}; C.part = std::clamp(c.value("part", 1), 1, ST_NPARTS); C.idx = ++cnt[C.part - 1];
    g_devStory.S.push_back(c.value("title", std::string("فصل"))); C.title = g_devStory.S.back().c_str(); g_devStory.S.push_back(c.value("blurb", std::string())); C.blurb = g_devStory.S.back().c_str();
    C.y = c.value("y", 3001); C.mo = std::clamp(c.value("mo", 1), 1, 12); C.d = std::clamp(c.value("d", 1), 1, 31); stParse(g_devStory, c, C); v.push_back(C); }
  std::stable_sort(v.begin(), v.end(), [](const StChapter& a, const StChapter& b) { return a.part < b.part; });
  g_devOn = true; return true; }
// the story as it is now (the original with its parts loaded, or the developer's), in the file's shape: what the editor starts from
std::string storyDevJson() {
  if (!g_devOn) for (int p = 1; p <= ST_NPARTS; p++) storyLoadPart(p);
  json out; out["v"] = 1; json& A = out["chapters"] = json::array();
  auto S = [](const char* c) { return std::string(c ? c : ""); };
  for (int i = 0; i < stN(); i++) { const StChapter& c = stC(i); json J; J["part"] = c.part; J["title"] = S(c.title); J["y"] = c.y; J["mo"] = c.mo; J["d"] = c.d; J["blurb"] = S(c.blurb); J["weather"] = S(c.weather);
    J["sites"] = json::array(); for (int k = 0; k < c.nSites; k++) J["sites"].push_back({S(c.sites[k].key), S(c.sites[k].type), c.sites[k].x, c.sites[k].z});
    J["steps"] = json::array();
    for (int k = 0; k < c.nSteps; k++) { const StStep& t = c.steps[k]; json T; T["t"] = S(t.t); T["text"] = S(t.text); T["hint"] = S(t.hint); T["n"] = t.n; T["fam"] = S(t.fam); T["ids"] = S(t.ids); T["site"] = S(t.site); T["types"] = S(t.types);
      T["sec"] = t.sec; T["m"] = t.m; T["strikes"] = t.strikes; T["siren"] = t.siren; T["wvEvery"] = t.wvEvery; T["wvN"] = t.wvN; T["wvTypes"] = S(t.wvTypes); T["who"] = S(t.who); T["shots"] = json::array();
      for (int h = 0; h < t.nShots; h++) { const StShot& x = t.shots[h]; json H; H["d"] = x.d; H["p0"] = {x.p0[0], x.p0[1], x.p0[2]}; H["p1"] = {x.p1[0], x.p1[1], x.p1[2]}; H["l0"] = {x.l0[0], x.l0[1], x.l0[2]}; H["l1"] = {x.l1[0], x.l1[1], x.l1[2]};
        H["hasL1"] = x.hasL1; H["t0"] = S(x.t0); H["t1"] = S(x.t1); H["lines"] = json::array(); for (int l = 0; l < x.nLines; l++) H["lines"].push_back({S(x.lines[l].who), S(x.lines[l].text)});
        H["fx"] = json::array(); for (int e = 0; e < x.nFx; e++) { const StFx& f = x.fx[e]; H["fx"].push_back({f.t, S(f.fn), S(f.a), f.x, f.y, f.z, f.n}); } T["shots"].push_back(H); }
      J["steps"].push_back(T); }
    A.push_back(J); }
  return out.dump(); }
bool storyDevSave(const std::string& text) { std::error_code ec; std::filesystem::create_directories(g_devDir, ec); { std::ofstream o(storyDevFile(), std::ios::binary); if (!o) return false; o << text; if (!o) return false; } storyDevLoad(); return true; }
void storyDevReset() { std::error_code ec; std::filesystem::remove(storyDevFile(), ec); storyDevLoad(); }
const char* storyCastName(const std::string& id) { return CASTS[castIx(id)].n; }

void storyInit(const std::string& file) { g_stFile = file; g_stDone.clear(); if (FILE* fp = std::fopen(file.c_str(), "rb")) { int c; while (std::fscanf(fp, "%d", &c) == 1) g_stDone.insert(c); std::fclose(fp); } }
void storyDone(int ch) { if (!g_stDone.insert(ch).second || g_stFile.empty()) return; if (FILE* fp = std::fopen(g_stFile.c_str(), "wb")) { for (int c : g_stDone) std::fprintf(fp, "%d\n", c); std::fclose(fp); } }
bool storyOpen(int ch) { return ch >= 0 && ch < stN() && (stC(ch).idx == 1 || g_stDone.count(ch - 1) || g_stDone.count(ch)); }
bool storyFinished(int ch) { return g_stDone.count(ch) > 0; }
std::string storyChapterName(int ch) { return ch >= 0 && ch < stN() ? chName(ch) : std::string(); }

int Life::stItem(const std::string& name) const {
  for (int m = 1; m < NMATS; m++) if (name == MAT_NAME[m]) return m;
  for (int i = 0; i < NWEAPONS; i++) if (name == WEAPONS[i].name) return WEAPONS[i].m;
  return 0; }
glm::dvec3 Life::stLand(double x, double z) const {   // the original's stLand: the nearest dry ground (not the sea)
  for (int r = 0; r <= 60; r += 4) for (double a = 0; a < 6.28; a += r ? .6 : 7) { const double px = x + std::cos(a) * r, pz = z + std::sin(a) * r; const int gx = (int)std::floor(px / C), gz = (int)std::floor(pz / C);
      if (!W.chunkAt(gx, gz)) return {x, 0, z}; const int t = W.topSolid(gx, gz); if (!W.waterAt(gx, t, gz)) return {px, t * C, pz}; }
  return {x, 0, z}; }

void Life::stAllySpawn(int cast, const glm::dvec3& at) {
  if (cast < 0 || cast > 4) return; for (auto& m : mobs) if ((m.kind == MK_ALLY && m.cast == cast) || (cast == 4 && m.boss)) return;
  const glm::dvec3 g = stLand(at.x, at.z); const double y = W.chunkAt((int)std::floor(g.x / C), (int)std::floor(g.z / C)) ? g.y : io_.pos.y;
  if (cast == 4) { spawn(MK_HEAVY, {g.x, y, g.z}); Mob& m = mobs.back(); m.boss = true; m.hp = m.maxHp = 150 * 3; return; }   // الذيب: an armoured warlord
  spawn(MK_ALLY, {g.x, y + .05, g.z}); mobs.back().cast = cast; stAllies |= 1 << cast; }
void Life::stAllyRemove(int cast) { for (size_t i = 0; i < mobs.size();) if ((mobs[i].kind == MK_ALLY && mobs[i].cast == cast) || (cast == 4 && mobs[i].boss)) mobs.erase(mobs.begin() + i); else i++; if (cast < 4) stAllies &= ~(1 << cast); }

void Life::stSpawnRing(const std::string& types, int n, const glm::dvec3& c) {
  const auto T = toks(types.c_str()); if (T.empty()) return; std::uniform_real_distribution<double> R(0, 1);
  for (int i = 0; i < n; i++) { const double a = R(rng_) * 6.28, r = 24 + R(rng_) * 14, x = c.x + std::cos(a) * r, z = c.z + std::sin(a) * r; const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C);
    if (!W.chunkAt(gx, gz)) continue; const int t = W.topSolid(gx, gz); if (W.waterAt(gx, t, gz)) continue;
    const std::string& zt = T[(size_t)(R(rng_) * T.size()) % T.size()]; spawn(ztKind(zt), {x, t * C + .05, z}); if (zt == "warlord") { Mob& m = mobs.back(); m.boss = true; m.hp = m.maxHp = 450; } }
}

// ---- the places: the original's BUILD (house, tent, sandbags, tower, flag, bunker, ruins, radio, lab, wall, pad, camp, town, village) in 1 m blocks
void Life::stBuildSite(int i) {
  const StChapter& ch = stC(stCh); if (i < 0 || i >= ch.nSites) return; const std::string type = ch.sites[i].type; const double X = stSites[i].x, Z = stSites[i].z;
  std::mt19937 rr((unsigned)(stCh * 977 + i * 131)); std::uniform_real_distribution<double> R(0, 1);
  const int CEL = 5;   // a 1 m block: 5 cells
  auto gy = [&](double x, double z) -> int { const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C); if (!W.chunkAt(gx, gz)) return INT_MIN; return W.topSolid(gx, gz); };
  auto put = [&](double x, int ycell, double z, int m) { if (m <= 0) return; const int cx = (int)std::floor(x / C / CEL) * CEL, cz = (int)std::floor(z / C / CEL) * CEL; if (!W.chunkAt(cx, cz)) return;
    if (W.blockAt(cx, ycell, cz) || W.cGet(cx, ycell, cz) > 0) return; W.place(cx, ycell, cz, CEL, m, CEL, 0); };
  auto base = [&](double x, double z, int w, int d) { int top = INT_MIN; for (int a = -w / 2; a <= w / 2; a++) for (int b = -d / 2; b <= d / 2; b++) top = std::max(top, gy(x + a, z + b)); return top; };
  auto found = [&](double x, double z, int w, int d, int b0, int m) { for (int a = -w / 2; a < w - w / 2; a++) for (int b = -d / 2; b < d - d / 2; b++) { const int g = gy(x + a + .5, z + b + .5); if (g == INT_MIN) continue; for (int y = g; y < b0; y += CEL) put(x + a + .5, y, z + b + .5, m); } };
  const int BRICK = 8, PLANK = 7, DPLANK = 26, LOG = 5, COB = 19, MCOB = 173, SBRICK = 174, CRACK = 176, GLASS = 261, IRON = 204, WWOOL = 245, GWOOL = 258, QZ = stItem("كتلة كوارتز") ? stItem("كتلة كوارتز") : 425,
            GLOW = stItem("حجر متوهج") ? stItem("حجر متوهج") : 120, SMOOTH = stItem("حجر أملس") ? stItem("حجر أملس") : 3, CRATE = stItem("صندوق") ? stItem("صندوق") : PLANK, BLACKST = stItem("حجر أسود") ? stItem("حجر أسود") : 23;
  std::function<void(double, double, int, int, int, int, bool)> house = [&](double x0, double z0, int w, int d, int h, int wall, bool ruin) {
    const int b0 = base(x0, z0, w, d); if (b0 == INT_MIN) return; found(x0, z0, w, d, b0, COB);
    for (int i2 = 0; i2 < w; i2++) for (int j = 0; j < d; j++) { const bool edge = i2 == 0 || j == 0 || i2 == w - 1 || j == d - 1; const double x = x0 - w / 2.0 + i2 + .5, z = z0 - d / 2.0 + j + .5; put(x, b0, z, PLANK);
      for (int y = 1; y <= h; y++) { if (!edge) continue; const bool door = j == 0 && i2 == w / 2 && y <= 2, win = y == 2 && (((i2 == 0 || i2 == w - 1) && j % 3 == 1) || (j == d - 1 && i2 % 3 == 1)); if (door) continue; if (ruin && R(rr) < .35) continue;
        put(x, b0 + y * CEL, z, win ? (ruin ? BLACKST : GLASS) : wall); }
      if (!ruin || R(rr) < .4) put(x, b0 + (h + 1) * CEL, z, DPLANK); } };
  auto tent = [&](double x0, double z0, int col) { const int b0 = base(x0, z0, 4, 5); if (b0 == INT_MIN) return; for (int j = 0; j < 5; j++) for (int y = 0; y < 3; y++) { const double half = 2 - y; for (int s2 : {-1, 1}) put(x0 + s2 * (half - .5), b0 + (1 + y) * CEL, z0 - 2.5 + j + .5, col); if (y == 2) put(x0, b0 + (1 + y) * CEL, z0 - 2.5 + j + .5, col); } };
  auto sandbags = [&](double x0, double z0, int len, bool horiz) { for (int i2 = 0; i2 < len; i2++) { const double x = horiz ? x0 - len / 2.0 + i2 + .5 : x0, z = horiz ? z0 : z0 - len / 2.0 + i2 + .5; const int g = gy(x, z); if (g != INT_MIN) put(x, g, z, MCOB); } };
  auto tower = [&](double x0, double z0, int h) { const int b0 = base(x0, z0, 3, 3); if (b0 == INT_MIN) return; for (int a : {-1, 1}) for (int b : {-1, 1}) for (int y = 1; y <= h; y++) put(x0 + a, b0 + y * CEL, z0 + b, LOG);
    for (int a = -1; a <= 1; a++) for (int b = -1; b <= 1; b++) put(x0 + a, b0 + (h + 1) * CEL, z0 + b, PLANK); for (int a = -1; a <= 1; a++) { put(x0 + a, b0 + (h + 2) * CEL, z0 - 1, PLANK); put(x0 + a, b0 + (h + 2) * CEL, z0 + 1, PLANK); } put(x0, b0 + (h + 2) * CEL, z0 + 1, GLOW); };
  auto flag = [&](double x0, double z0) { const int b0 = base(x0, z0, 1, 1); if (b0 == INT_MIN) return; for (int y = 1; y <= 6; y++) put(x0, b0 + y * CEL, z0, LOG); for (int a = 1; a <= 2; a++) for (int y = 5; y <= 6; y++) put(x0 + a, b0 + y * CEL, z0, y == 6 ? GWOOL : WWOOL); };
  if (type == "house") house(X, Z, 7, 6, 3, BRICK, false);
  else if (type == "tent") tent(X, Z, GWOOL);
  else if (type == "tower") tower(X, Z, 5);
  else if (type == "flag") flag(X, Z);
  else if (type == "bunker") { const int w = 7, d = 7, h = 4, b0 = base(X, Z, w, d); if (b0 == INT_MIN) return; found(X, Z, w, d, b0, SBRICK);
    for (int a = 0; a < w; a++) for (int b = 0; b < d; b++) { const bool edge = a == 0 || b == 0 || a == w - 1 || b == d - 1; const double x = X - w / 2.0 + a + .5, z = Z - d / 2.0 + b + .5; put(x, b0, z, SBRICK);
      for (int y = 1; y <= h; y++) { if (!edge) continue; if (b == 0 && a == w / 2 && y <= 2) continue; put(x, b0 + y * CEL, z, SBRICK); } put(x, b0 + (h + 1) * CEL, z, SBRICK); }
    put(X, b0 + CEL, Z + 2, GLOW); }
  else if (type == "ruins") { const int H[5][5] = {{-9, -6, 7, 6, 4}, {6, -8, 6, 7, 3}, {-7, 8, 8, 6, 5}, {8, 7, 6, 6, 3}, {0, -18, 9, 7, 6}}; for (auto& q : H) house(X + q[0], Z + q[1], q[2], q[3], q[4], CRACK, true); }
  else if (type == "radio") { const int b0 = base(X, Z, 3, 3); if (b0 == INT_MIN) return; found(X, Z, 3, 3, b0, COB); for (int y = 1; y <= 18; y++) { put(X, b0 + y * CEL, Z, IRON); if (y % 4 == 0) { put(X + 1, b0 + y * CEL, Z, IRON); put(X - 1, b0 + y * CEL, Z, IRON); put(X, b0 + y * CEL, Z + 1, IRON); put(X, b0 + y * CEL, Z - 1, IRON); } }
    put(X, b0 + 19 * CEL, Z, GLOW); house(X + 5, Z, 5, 4, 3, SBRICK, false); }
  else if (type == "lab") { const int w = 14, d = 10, h = 5, b0 = base(X, Z, w, d); if (b0 == INT_MIN) return; found(X, Z, w, d, b0, QZ);
    for (int a = 0; a < w; a++) for (int b = 0; b < d; b++) { const bool edge = a == 0 || b == 0 || a == w - 1 || b == d - 1; const double x = X - w / 2.0 + a + .5, z = Z - d / 2.0 + b + .5; put(x, b0, z, QZ);
      for (int y = 1; y <= h; y++) { if (!edge) continue; if (b == 0 && (a == 6 || a == 7) && y <= 3) continue; put(x, b0 + y * CEL, z, y == 3 && a % 2 ? GLASS : (R(rr) < .5 ? QZ : IRON)); } put(x, b0 + (h + 1) * CEL, z, IRON); }
    for (auto [a, b] : std::vector<std::pair<int, int>>{{3, 3}, {10, 3}, {3, 7}, {10, 7}}) put(X - w / 2.0 + a + .5, b0 + CEL, Z - d / 2.0 + b + .5, GLOW); }
  else if (type == "wall" || type == "fort") { const double r = 22; for (double a = 0; a < 6.283; a += 1 / r) { if (std::sin(a * 3) > .55) continue; const double x = X + std::cos(a) * r, z = Z + std::sin(a) * r; const int g = gy(x, z); if (g == INT_MIN) continue; for (int y = 0; y < 3; y++) put(x, g + y * CEL, z, SBRICK); }
    tower(X + r, Z, 6); tower(X - r, Z, 6); flag(X, Z); }
  else if (type == "pad") { const int b0 = base(X, Z, 9, 9); if (b0 == INT_MIN) return; found(X, Z, 9, 9, b0, SMOOTH);
    for (int a = 0; a < 9; a++) for (int b = 0; b < 9; b++) { const bool H = ((a == 2 || a == 6) && b >= 2 && b <= 6) || (b == 4 && a > 2 && a < 6); const bool rim = a == 0 || b == 0 || a == 8 || b == 8; put(X - 4.5 + a + .5, b0, Z - 4.5 + b + .5, H ? WWOOL : rim && (a + b) % 2 ? GLOW : SMOOTH); } }
  else if (type == "camp") { tent(X - 6, Z - 2, GWOOL); tent(X + 5, Z - 3, GWOOL); tent(X - 5, Z + 6, WWOOL); tower(X + 9, Z + 7, 5); flag(X, Z + 1);
    sandbags(X, Z - 11, 14, true); sandbags(X - 11, Z, 12, false); sandbags(X + 12, Z - 2, 10, false); for (int a = 0; a < 4; a++) { const int g = gy(X + 2 + a, Z + 4); if (g != INT_MIN) put(X + 2 + a, g, Z + 4, CRATE); } }
  else if (type == "town") { const int H[4][5] = {{-10, -4, 7, 6, 3}, {9, -5, 6, 7, 3}, {-11, 10, 7, 6, 4}, {10, 9, 6, 6, 3}}; for (auto& q : H) house(X + q[0], Z + q[1], q[2], q[3], q[4], BRICK, false); }
  else if (type == "village") { const int H[5][2] = {{-12, -6}, {10, -8}, {-9, 9}, {12, 8}, {0, 16}}; for (auto& q : H) house(X + q[0], Z + q[1], 6, 6, 3, PLANK, false); flag(X, Z); }
}

void Life::storyStart(int ch) {
  if (ch < 0 || ch >= stN() || !storyLoadPart(stC(ch).part)) { P.say("هذا الجزء من القصة مو محمّل"); return; } const StChapter& c = stC(ch);
  for (int k = 0; k < 5; k++) stAllyRemove(k);
  stOn = true; stEnd = false; stCh = ch; stStep = 0; stOrg = io_.pos; stSites.clear(); stBuilt.assign(c.nSites, 0);
  for (int i = 0; i < c.nSites; i++) stSites.push_back(stLand(stOrg.x + c.sites[i].x, stOrg.z + c.sites[i].z));
  const std::string w = c.weather ? c.weather : ""; wx = w == "storm" ? 3 : w == "rain" ? 2 : w == "fog" || w == "ash" ? 4 : w == "snow" ? 2 : w == "cloudy" ? 1 : 0; wxT = 600;
  tod = .33; stat("storyChapters", 0);
  stBegin(); }

void Life::stBegin() {
  if (!storyLoadPart(stC(stCh).part)) { stOn = false; P.say("هذا الجزء من القصة مو محمّل: حمّله من BLOCK STORY MODE"); return; }
  const StChapter& c = stC(stCh); stCnt = 0; stAcc = 0; stWv = 0; stSk = 0; stNightSeen = false; stHasLast = false; stP0 = statOf("plc");
  if (stStep >= c.nSteps) { stFinish(); return; }
  const StStep& st = c.steps[stStep]; stSirenOn = st.siren; stSirenT = 0; stHasGoal = false;
  if (!std::strcmp(st.t, "go")) { for (int i = 0; i < c.nSites; i++) if (!std::strcmp(c.sites[i].key, st.site)) { stGoal = stSites[i]; stHasGoal = true; } if (!stHasGoal) { stGoal = stLand(stOrg.x, stOrg.z - 60); stHasGoal = true; } }
  if (!std::strcmp(st.t, "night")) tod = .72;
  if (!std::strcmp(st.t, "say")) { const std::string who = st.who && *st.who ? st.who : "radio"; P.say(std::string(CASTS[castIx(who)].n) + ": " + st.text); sound("radio", nullptr, .6f, 1.f); }
  if (!std::strcmp(st.t, "cine") && st.nShots > 0) { stCine = true; stShot = 0; stCamO = io_.pos; stCamYaw = io_.yaw; stSaveYaw = io_.yaw; stSavePitch = io_.pitch; stHold = 0; trig_ = false; stShotStart(); }
}
void Life::stNext() { stStep++; sound("radio", nullptr, .5f, 1.3f); stBegin(); }
void Life::stFinish() {
  const StChapter& c = stC(stCh); storyDone(stCh); stat("storyChapters"); stSirenOn = false; stHasGoal = false; stCardOn = true; stCardT = 0;
  const bool last = stCh + 1 >= stN() || stC(stCh + 1).part != c.part;
  if (last) { stCardK = "انتهى BLOCK STORY MODE " + std::to_string(c.part); stCardTitle = "خلصت قصة هذا الجزء"; stCardLines = {"خلصت الفصول الخمسة كلها.", "تقدر تلعب أي جزء ثاني من قائمة BLOCK STORY MODE.", "العالم الحين لك: ابنِ، انجُ، عِش."}; stCardNext = -1; stat("storyParts"); }
  else { const StChapter& n = stC(stCh + 1); stCardK = "انتهى " + chName(stCh); stCardTitle = c.title; stCardLines = {"التالي: " + chName(stCh + 1) + " · " + n.title, n.blurb}; stCardNext = stCh + 1; }
}

// ---- the scenes: the camera moves between two points around where the scene started (turned with your view), lines spread over the shot
void Life::stShotStart() {
  const StShot& sh = stC(stCh).steps[stStep].shots[stShot]; stShotT = 0; stFxDone.assign(sh.nFx, 0);
  for (int i = 0; i < sh.nFx; i++) if (sh.fx[i].t <= 0) { stFxDone[i] = 1; stFx(sh.fx[i], false); } }
void Life::stCineEnd() { stCine = false; stRestoreLook_ = true; stNext(); }
bool Life::cineCam(glm::dvec3& eye, glm::vec3& fwd) const {
  if (!stCine) return false; const StStep& st = stC(stCh).steps[stStep]; if (stShot >= st.nShots) return false; const StShot& sh = st.shots[stShot];
  const double k = std::min(1.0, (double)stShotT / std::max(.1, (double)sh.d)), e = k * k * (3 - 2 * k), y = stCamYaw, fx = -std::sin(y), fz = -std::cos(y), rx = std::cos(y), rz = -std::sin(y);
  auto rel = [&](const float* v) { return glm::dvec3(stCamO.x + rx * v[0] - fx * v[2], stCamO.y + v[1], stCamO.z + rz * v[0] - fz * v[2]); };
  const glm::dvec3 p = glm::mix(rel(sh.p0), rel(sh.p1), e), l = glm::mix(rel(sh.l0), rel(sh.l1), e); eye = p;
  if (shake_ > 0) { eye.x += std::sin(stShotT * 53) * shake_ * .2; eye.y += std::cos(stShotT * 47) * shake_ * .2; }
  const glm::dvec3 d = l - p; const double L = glm::length(d); fwd = L > 1e-4 ? glm::vec3(d / L) : glm::vec3(0, 0, -1); return true; }

void Life::stFx(const StFx& e, bool skip) {
  const std::string fn = e.fn, a = e.a; const glm::dvec3 o = stCamO;
  if (fn == "invAdd") { const int m = stItem(a); if (m > 0) P.give(m, std::max(1, (int)e.n)); }
  else if (fn == "toast") P.say(a);
  else if (fn == "setTime") { if (e.n >= 0) { const double t = std::fmod(e.n + 1, 1.0); if (t < tod - .05) day++; tod = t; } }
  else if (fn == "siren") stSirenOn = e.n > 0;
  else if (fn == "allySpawn") stAllySpawn(castIx(a), o + glm::dvec3(e.x, 0, e.z));
  else if (fn == "allyRemove") stAllyRemove(castIx(a));
  else if (fn == "spawnZombie") { const glm::dvec3 g = stLand(o.x + e.x, o.z + e.z); spawn(ztKind(a), {g.x, g.y + .05, g.z}); if (a == "warlord") { Mob& m = mobs.back(); m.boss = true; m.hp = m.maxHp = 450; } }
  else if (fn == "explode") { if (!skip) { const glm::dvec3 g = stLand(o.x + e.x, o.z + e.z); explode({g.x, g.y + e.y, g.z}, a == "tandem" ? 3 : 1, false); } }
  else if (fn == "missile") { if (!skip) { const glm::dvec3 to = o + glm::dvec3(e.x, 0, e.z); const glm::dvec3 g = glm::length(to - o) < 150 ? stLand(to.x, to.z) : to; stMis_.push_back({g + glm::dvec3(200, 150, 200), g + glm::dvec3(0, .3, 0), 0, std::max(1.f, e.n), glm::length(to - o) < 150}); } }
  else if (fn == "nuke") { if (!skip) { flash = 1.f; nukeT_ = 1.f; const double d = std::hypot(e.x, e.z); nukeWave_ = (float)std::min(6.0, d / 340); sound("nuke", nullptr, 1.f, 1.f); } }
  else if (fn == "heliBuild") {   // the original's heliBuild + heliFly: it comes down on the pad; the second time it takes off and goes
    glm::dvec3 pad = o; for (int i = 0; i < stC(stCh).nSites; i++) if (!std::strcmp(stC(stCh).sites[i].type, "pad")) pad = stSites[i];
    if (pad.y == 0) pad = stLand(pad.x, pad.z);
    if (!heli_.on) { const glm::dvec3 A(pad.x + 300, o.y + 80, pad.z - 500), B(pad.x, o.y + 30, pad.z), Cc(pad.x, pad.y + 1, pad.z); heli_ = Heli(); heli_.on = true; heli_.path = {A, B, Cc}; heli_.dur = skip ? .01f : 8; heli_.p = A; }
    else { const glm::dvec3 a = heli_.p; heli_.path = {a, a + glm::dvec3(0, 40, 0), a + glm::dvec3(-200, 120, -900)}; heli_.t = 0; heli_.dur = skip ? .01f : 9; heli_.leave = true; } }
}
void Life::stKilled(const Mob& m) {
  if (!stOn || stCine || stCardOn) return; const StChapter& c = stC(stCh); if (stStep >= c.nSteps) return; const StStep& st = c.steps[stStep];
  if (std::strcmp(st.t, "kill") || m.kind == MK_ALLY) return; const std::string zt = m.boss ? "warlord" : KIND_ZT[m.kind]; if (zt.empty()) return;
  if (!st.types[0] || hasTok(st.types, zt)) stCnt++; }

void Life::storyTick(double dt, LifeIO& io) {
  auto R01 = [&] { return std::uniform_real_distribution<double>(0, 1)(rng_); };
  if (stPending >= 0 && io.ground && !dead) { const int c = stPending; stPending = -1; storyStart(c); }
  // the far missiles, the flash and the blast wave of a nuke happen in any step
  for (size_t i = 0; i < stMis_.size();) { StMis& m = stMis_[i]; m.t += (float)dt; if (m.t >= m.d) { if (m.boom) explode(m.b, R01() < .3 ? 3 : 1, false); else sound("boom", nullptr, .35f, .5f); stMis_.erase(stMis_.begin() + i); } else i++; }
  if (nukeWave_ >= 0) { nukeWave_ -= (float)dt; if (nukeWave_ < 0) { shake_ = std::max(shake_, 1.2f); P.say("موجة الانفجار!"); sound("boom", nullptr, 1.f, .4f); } }
  if (heli_.on) { heli_.rot += (float)dt * 28; if (!heli_.path.empty()) { heli_.t += (float)dt; const int n = (int)heli_.path.size() - 1; const double k = std::min(1.0, (double)heli_.t / heli_.dur) * n; const int i = std::min(n - 1, (int)k); const double f = k - i, e = f * f * (3 - 2 * f);
      const glm::dvec3 a = heli_.path[i], b = heli_.path[i + 1]; heli_.p = glm::mix(a, b, e); const double dx = b.x - a.x, dz = b.z - a.z;
      if (std::hypot(dx, dz) > 1) { double want = std::atan2(-dx, -dz), d = std::remainder(want - heli_.yaw, 2 * PI); heli_.yaw += d * std::min(1.0, dt * 2); } heli_.tilt = i < n - 1 && std::hypot(dx, dz) > 1 ? -.15 : 0;
      if (heli_.t >= heli_.dur) { heli_.path.clear(); heli_.tilt = 0; if (heli_.leave) heli_.on = false; } }
    heli_.snd -= (float)dt; if (heli_.snd <= 0) { heli_.snd = .07f; const double dd = glm::length(heli_.p - io.pos); if (dd < 400) sound("rotor", &heli_.p, (float)std::max(.05, .8 - dd / 500), 1.f); } }
  nukeT_ = std::max(0.f, nukeT_ - (float)dt / 3.5f); flash = std::max(flash, nukeT_ * .95f);
  if (!stOn) return;
  const StChapter& c = stC(stCh);
  if (stSirenOn) { stSirenT -= dt; if (stSirenT <= 0) { stSirenT = 2.8; sound("siren", nullptr, .55f, 1.f); } }
  for (int i = 0; i < c.nSites && i < (int)stBuilt.size(); i++) if (!stBuilt[i]) { const glm::dvec3& s = stSites[i]; if (std::hypot(s.x - io.pos.x, s.z - io.pos.z) > 110) continue;
      if (!W.chunkAt((int)std::floor(s.x / C), (int)std::floor(s.z / C))) continue; stBuilt[i] = 1; if (s.y == 0) stSites[i] = stLand(s.x, s.z); stBuildSite(i); }
  // the cast walks with you again after a load
  if (!stCine) for (int k = 0; k < 4; k++) if (stAllies & (1 << k)) { bool here = false; for (auto& m : mobs) if (m.kind == MK_ALLY && m.cast == k) here = true; if (!here) stAllySpawn(k, io.pos + glm::dvec3(2 + k, 0, 2)); }
  const Uint8* ks = SDL_GetKeyboardState(nullptr); const bool mouseDn = (SDL_GetMouseState(nullptr, nullptr) & SDL_BUTTON_LMASK) != 0;
  if (stCardOn) { stCardT += (float)dt; static bool was = true; const bool dn = ks[SDL_SCANCODE_RETURN] || ks[SDL_SCANCODE_SPACE] || ks[SDL_SCANCODE_KP_ENTER] || mouseDn;
    if (stCardT > .6f && dn && !was) { stCardOn = false; for (int k = 0; k < 5; k++) stAllyRemove(k); if (stCardNext >= 0) storyStart(stCardNext); else { stOn = false; stEnd = true; } } was = dn; return; }
  if (stCine) {
    io.vel.x = io.vel.z = 0; const StStep& st = c.steps[stStep]; const StShot& sh = st.shots[stShot]; stShotT += (float)dt;
    if (sh.nLines > 0) { const int li = std::min(sh.nLines - 1, (int)(stShotT / (sh.d / sh.nLines))) + stShot * 64; if (li != stLine_) { stLine_ = li; if (std::strcmp(sh.lines[li % 64].who, "news")) sound("radio", nullptr, .6f, 1.f); } }
    for (int i = 0; i < sh.nFx; i++) if (!stFxDone[i] && stShotT >= sh.fx[i].t) { stFxDone[i] = 1; stFx(sh.fx[i], false); }
    stHold = ks[SDL_SCANCODE_SPACE] ? stHold + (float)dt : 0.f;
    if (stHold > 1.2f) { stHold = 0; for (;;) { const StShot& s2 = st.shots[stShot]; for (int i = 0; i < s2.nFx; i++) if (!stFxDone[i]) { stFxDone[i] = 1; stFx(s2.fx[i], true); } if (++stShot >= st.nShots) break; stShotStart(); } stCineEnd(); return; }
    if (stShotT >= sh.d) { if (++stShot >= st.nShots) stCineEnd(); else stShotStart(); }
    return; }
  if (stStep >= c.nSteps) { stFinish(); return; }
  const StStep& st = c.steps[stStep]; const std::string t = st.t;
  if (st.strikes > 0) { stSk += dt; if (stSk >= st.strikes * (.6 + R01() * .8)) { stSk = 0; const double a = R01() * 6.28, r = 30 + R01() * 45; const glm::dvec3 g = stLand(io.pos.x + std::cos(a) * r, io.pos.z + std::sin(a) * r); stMis_.push_back({g + glm::dvec3(200, 150, 200), g + glm::dvec3(0, .3, 0), 0, 3, true}); } }
  if (st.wvEvery > 0) { stWv += dt; if (stWv >= st.wvEvery) { stWv = 0; int hostile = 0; for (auto& m : mobs) if (MD[m.kind].hostile) hostile++; if (hostile < 26) stSpawnRing(st.wvTypes, st.wvN, t == "go" || !stHasGoal ? io.pos : stGoal); } }
  bool done = false; const int n = std::max(1, st.n);
  auto have = [&]() { int k = 0; const auto ids = st.fam[0] ? stFamIds(st.fam) : [&] { std::vector<int> v; for (auto& s : toks(st.ids)) v.push_back(std::atoi(s.c_str())); return v; }(); for (int m : ids) k += P.inv.count(m); return k; };
  if (t == "have") done = have() >= n;
  else if (t == "kill") done = stCnt >= n;
  else if (t == "place") done = statOf("plc") - stP0 >= n;
  else if (t == "survive") { if (!dead) stAcc += dt; done = stAcc >= st.sec; }
  else if (t == "ride") { if (driving()) { const glm::dvec3 p = inCar() ? cars[drivingCar].p : trains[drivingTrain].cars[drivingTCar].p; if (stHasLast) stAcc += std::min(30 * dt, std::hypot(p.x - stLast.x, p.z - stLast.z)); stLast = p; stHasLast = true; } else stHasLast = false; done = stAcc >= st.m; }
  else if (t == "night") { if (tod > .78 || tod < .2) stNightSeen = true; done = stNightSeen && tod > .27 && tod < .5; }
  else if (t == "go") done = std::hypot(io.pos.x - stGoal.x, io.pos.z - stGoal.z) < 14;
  else if (t == "say") { stAcc += dt; done = stAcc >= std::max(3.0, std::strlen(st.text) / 18.0); }   // a message: it stays on the screen long enough to read
  else done = true;
  if (done) stNext();
}

void Life::storyDraw(CpuPart& cp) {
  for (const StMis& m : stMis_) { const float k = std::min(1.f, m.t / m.d); glm::dvec3 p = glm::mix(m.a, m.b, (double)k); p.y += std::sin(k * PI) * 120;
    cbox(cp, relA(p), glm::vec3(1.2f), 0xffe0a0, glm::mat4(1));
    for (int i = 1; i <= 10; i++) { const float kk = std::max(0.f, k - i * .02f); glm::dvec3 q = glm::mix(m.a, m.b, (double)kk); q.y += std::sin(kk * PI) * 120; cbox(cp, relA(q), glm::vec3(1.2f + i * .5f), 0xc8c4bc, glm::mat4(1)); } }
  if (heli_.on) {   // the original's helicopter: body, glass, tail, skids, the two rotors
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(heli_.p)) * glm::rotate(glm::mat4(1), (float)heli_.yaw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), (float)heli_.tilt, glm::vec3(1, 0, 0));
    auto b = [&](float w, float h, float d, uint32_t c, float x, float y, float z) { cbox(cp, {x, y, z}, {w, h, d}, c, M); };
    const uint32_t G = 0x4a5640, D = 0x1e2228, GL = 0x9ac8e0;
    b(2.6f, 2.2f, 5.6f, G, 0, 1.9f, 0); b(2.2f, 1.2f, 1.6f, GL, 0, 2.3f, -2.9f); b(.8f, .8f, 6, G, 0, 2.4f, 5.4f); b(.15f, 1.8f, 1.2f, G, 0, 3.2f, 8.2f); b(.2f, .2f, 5, D, -1, .35f, 0); b(.2f, .2f, 5, D, 1, .35f, 0);
    for (float z : {-1.5f, 1.5f}) for (float x : {-1.f, 1.f}) b(.12f, .9f, .12f, D, x, .75f, z);
    b(2.8f, .12f, 2.2f, G, 0, 3.1f, 0); b(.3f, .3f, .3f, D, 0, 3.35f, 0);
    const glm::mat4 R1 = M * glm::translate(glm::mat4(1), glm::vec3(0, 3.45f, 0)) * glm::rotate(glm::mat4(1), heli_.rot, glm::vec3(0, 1, 0)); cbox(cp, {0, 0, 0}, {14, .08f, .5f}, D, R1); cbox(cp, {0, 0, 0}, {.5f, .08f, 14}, D, R1);
    const glm::mat4 R2 = M * glm::translate(glm::mat4(1), glm::vec3(.2f, 3.2f, 8.2f)) * glm::rotate(glm::mat4(1), heli_.rot * 1.4f, glm::vec3(1, 0, 0)); cbox(cp, {0, 0, 0}, {.06f, 2.4f, .25f}, D, R2); }
  if (stOn && stHasGoal && !stCine) { const glm::vec3 c0 = relA(glm::dvec3(stGoal.x, stGoal.y + 35, stGoal.z)); cbox(cp, c0, {.9f, 70.f, .9f}, 0xffcf4a, glm::mat4(1)); }
}

void Life::storyHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj) {
  ImFont* bf = bodyFont();
  auto text = [&](const std::string& s0, float sz, ImVec2 at, ImU32 col, float align = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); at.x -= ts.x * align; dl->AddText(bf, sz, at, col, s.c_str()); return ts; };
  auto face = [&](int ci, ImVec2 a, float s) {   // the cast's 8×8 face (the original's castFace, simpler)
    const CastDef& cd = CASTS[ci]; const float p = s / 8; auto px = [&](int i, int j, int w, int h, uint32_t col) { dl->AddRectFilled({a.x + i * p, a.y + j * p}, {a.x + (i + w) * p, a.y + (j + h) * p}, IM_COL32((col >> 16) & 255, (col >> 8) & 255, col & 255, 255)); };
    if (ci >= 5) { px(0, 0, 8, 8, 0x2a2e34); if (ci == 5) { px(2, 3, 4, 3, 0x9aa0a6); px(5, 1, 1, 2, 0x9aa0a6); px(3, 4, 1, 1, 0xff4a3a); } else if (ci == 6) { px(1, 2, 6, 4, 0x6ab0ff); px(3, 6, 2, 1, 0x9aa0a6); } else { px(2, 1, 4, 4, 0xc89a72); px(1, 5, 6, 3, 0x2e6fb0); } return; }
    px(0, 0, 8, 8, cd.skin); px(0, 0, 8, 2, ci == 1 ? cd.hair : cd.hat); if (ci == 1) { px(0, 2, 1, 4, cd.hair); px(7, 2, 1, 4, cd.hair); }
    px(2, 3, 1, 1, ci == 4 ? 0xd83a1a : 0xffffff); px(5, 3, 1, 1, ci == 4 ? 0xd83a1a : 0xffffff); px(2, 3, 1, 1, cd.eyes); px(5, 3, 1, 1, cd.eyes);
    if (ci == 1) { px(1, 3, 3, 1, 0x222222); px(4, 3, 3, 1, 0x222222); } if (ci == 0 || ci == 2) px(1, 5, 6, 3, ci == 0 ? 0x241a12 : 0x5a5a5a); if (ci == 4) px(1, 5, 6, 3, 0x1a1416); px(3, 6, 2, 1, 0x6a3a2a); };
  // the cast's names over their heads
  if (!stCine) for (const Mob& m : mobs) if ((m.kind == MK_ALLY || m.boss) && glm::length(m.p - io_.pos) < 40) { ImVec2 sp; if (!proj(m.p + glm::dvec3(0, MD[m.kind].h + .45, 0), sp)) continue;
      const std::string nm = m.boss ? "الذيب" : CASTS[m.cast].n; const std::string v = pge::visualText(nm); const ImVec2 ts = bf->CalcTextSizeA(14 * K, FLT_MAX, 0, v.c_str());
      dl->AddRectFilled({sp.x - ts.x / 2 - 8 * K, sp.y - 2 * K}, {sp.x + ts.x / 2 + 8 * K, sp.y + ts.y + 2 * K}, IM_COL32(0, 0, 0, 140), 4 * K); dl->AddText(bf, 14 * K, {sp.x - ts.x / 2, sp.y}, m.boss ? IM_COL32(255, 106, 74, 255) : IM_COL32(255, 207, 74, 255), v.c_str()); }
  if (stCardOn) {   // the chapter's end
    const float a = std::min(1.f, stCardT / .4f); dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, (int)(210 * a)));
    const float cx = S.x / 2; float y = S.y * .32f; text(stCardK, 15 * K, {cx, y}, rgba(255, 207, 74, (int)(255 * a)), .5f); y += 30 * K;
    text(stCardTitle, 40 * K, {cx, y}, rgba(255, 255, 255, (int)(255 * a)), .5f); y += 62 * K;
    for (auto& l : stCardLines) { text(l, 16 * K, {cx, y}, rgba(225, 225, 225, (int)(235 * a)), .5f); y += 28 * K; }
    text("اضغط للمتابعة · Enter", 13 * K, {cx, y + 24 * K}, rgba(255, 207, 74, (int)(200 * a * (.6f + .4f * std::sin(stCardT * 4)))), .5f); return; }
  if (stCine) {
    const StStep& st = stC(stCh).steps[stStep]; const StShot& sh = st.shots[std::min(stShot, st.nShots - 1)]; const float bar = S.y * .11f;
    dl->AddRectFilled({0, 0}, {S.x, bar}, IM_COL32(0, 0, 0, 255)); dl->AddRectFilled({0, S.y - bar}, S, IM_COL32(0, 0, 0, 255));
    if (sh.t0 && sh.t0[0]) { const float k = std::min({1.f, stShotT / .8f, std::max(0.f, (sh.d - stShotT) / .8f)}); text(sh.t0, 46 * K, {S.x / 2, S.y * .36f}, rgba(255, 255, 255, (int)(255 * k)), .5f);
      if (sh.t1 && sh.t1[0]) text(sh.t1, 18 * K, {S.x / 2, S.y * .36f + 62 * K}, rgba(255, 207, 74, (int)(255 * k)), .5f); }
    if (sh.nLines > 0) { const float per = sh.d / sh.nLines; const int li = std::min(sh.nLines - 1, (int)(stShotT / per)); const StLine& L = sh.lines[li]; const int ci = castIx(L.who);
      const float fs = 17 * K, maxW = std::min(S.x * .7f, 900 * K);   // Arabic wraps by its own words, first line on top (wrapping the reversed text put the lines bottom-up)
      std::vector<std::string> rows; { std::istringstream ws(L.text); std::string w, cur; while (ws >> w) { const std::string t = cur.empty() ? w : cur + " " + w; const std::string tv = pge::visualText(t);
          if (!cur.empty() && bf->CalcTextSizeA(fs, FLT_MAX, 0, tv.c_str()).x > maxW) { rows.push_back(cur); cur = w; } else cur = t; } if (!cur.empty()) rows.push_back(cur); }
      float tw = 0; for (auto& r : rows) tw = std::max(tw, bf->CalcTextSizeA(fs, FLT_MAX, 0, pge::visualText(r).c_str()).x); const float lh = fs * 1.35f;
      const float bw = std::max(tw, 220 * K) + 96 * K, bh = rows.size() * lh + 44 * K, x0 = S.x / 2 - bw / 2, y0 = S.y - bar - bh - 14 * K;
      dl->AddRectFilled({x0, y0}, {x0 + bw, y0 + bh}, IM_COL32(8, 8, 10, 205), 6 * K); dl->AddRect({x0, y0}, {x0 + bw, y0 + bh}, IM_COL32(255, 207, 74, 90), 6 * K, 0, 1.5f * K);
      face(ci, {x0 + bw - 58 * K, y0 + 12 * K}, 44 * K);
      text(ci < 8 && std::strcmp(L.who, CASTS[ci].id) == 0 ? CASTS[ci].n : L.who, 15 * K, {x0 + bw - 70 * K, y0 + 8 * K}, rgba(255, 207, 74, 255), 1);
      for (size_t r = 0; r < rows.size(); r++) { const std::string v = pge::visualText(rows[r]); const ImVec2 rt = bf->CalcTextSizeA(fs, FLT_MAX, 0, v.c_str()); dl->AddText(bf, fs, {x0 + bw - 70 * K - rt.x, y0 + 30 * K + r * lh}, IM_COL32(240, 240, 240, 255), v.c_str()); } }
    const std::string sk = pge::visualText("اضغط مطوّل Space للتخطي"); const ImVec2 st2 = bf->CalcTextSizeA(12 * K, FLT_MAX, 0, sk.c_str());
    dl->AddText(bf, 12 * K, {S.x - st2.x - 20 * K, S.y - bar / 2 - st2.y / 2}, IM_COL32(200, 200, 200, 200), sk.c_str());
    if (stHold > 0) dl->AddRectFilled({S.x - st2.x - 20 * K, S.y - bar / 2 + st2.y / 2 + 3 * K}, {S.x - st2.x - 20 * K + st2.x * std::min(1.f, stHold / 1.2f), S.y - bar / 2 + st2.y / 2 + 6 * K}, IM_COL32(255, 207, 74, 255));
    return; }
  if (!stOn) return;
  // the objective: top-right under the chapter's name and the date, a bar for counts, an arrow and the distance for places
  const StChapter& c = stC(stCh); if (stStep >= c.nSteps) return; const StStep& st = c.steps[stStep]; const std::string t = st.t;
  int a = 0, b = 0;
  if (t == "have") { int k = 0; const auto ids = st.fam[0] ? stFamIds(st.fam) : [&] { std::vector<int> v; for (auto& s : toks(st.ids)) v.push_back(std::atoi(s.c_str())); return v; }(); for (int m : ids) k += P.inv.count(m); b = std::max(1, st.n); a = std::min(b, k); }
  else if (t == "kill") { b = std::max(1, st.n); a = std::min(b, stCnt); }
  else if (t == "place") { b = std::max(1, st.n); a = std::min(b, (int)(statOf("plc") - stP0)); }
  else if (t == "ride") { b = (int)st.m; a = std::min(b, (int)stAcc); }
  else if (t == "survive") { b = (int)st.sec; a = std::min(b, (int)stAcc); }
  const float w = 360 * K, x0 = S.x / 2 - w / 2, x1 = x0 + w, y0 = 14 * K; float h = 74 * K; if (b) h += 12 * K;   // top centre (the minimap is top-right)
  dl->AddRectFilled({x0, y0}, {x1, y0 + h}, IM_COL32(0, 0, 0, 120), 6 * K); dl->AddRectFilled({x1 - 4 * K, y0}, {x1, y0 + h}, IM_COL32(255, 207, 74, 220));
  text("الفصل " + std::to_string(stCh % 5 + 1) + " · " + c.title, 14 * K, {x1 - 12 * K, y0 + 6 * K}, rgba(255, 207, 74, 255), 1);
  { char d[32]; const int dd = c.d + day % 28; std::snprintf(d, sizeof d, "%d/%02d/%02d", c.y, c.mo, std::min(28, dd)); text(d, 11 * K, {x0 + 10 * K, y0 + 8 * K}, rgba(200, 200, 200, 200)); }
  text(st.text, 16 * K, {x1 - 12 * K, y0 + 28 * K}, rgba(255, 255, 255, 255), 1);
  if (b) { const std::string q = std::to_string(a) + " / " + std::to_string(b); dl->AddText(bf, 15 * K, {x0 + 10 * K, y0 + 30 * K}, IM_COL32(255, 207, 74, 255), q.c_str()); }   // the count apart (LTR), not inside the Arabic line
  if (st.hint && st.hint[0] && !b) text(st.hint, 12 * K, {x1 - 12 * K, y0 + 50 * K}, rgba(200, 200, 200, 220), 1);
  if (b) { const float by = y0 + 56 * K; dl->AddRectFilled({x0 + 10 * K, by}, {x1 - 12 * K, by + 6 * K}, IM_COL32(26, 26, 26, 220)); dl->AddRectFilled({x1 - 12 * K - (w - 22 * K) * a / std::max(1, b), by}, {x1 - 12 * K, by + 6 * K}, IM_COL32(255, 207, 74, 255)); }
  if (stHasGoal) { const double dx = stGoal.x - io_.pos.x, dz = stGoal.z - io_.pos.z, d = std::hypot(dx, dz); const double ang = std::atan2(-dx, -dz) - io_.yaw;
    const ImVec2 cc(x0 + 24 * K, y0 + h - 22 * K); const float r = 10 * K; const float s = (float)std::sin(ang), co = (float)std::cos(ang);
    const ImVec2 dv(-s, -co), pv(co, -s); const ImVec2 tip(cc.x + dv.x * r, cc.y + dv.y * r), l(cc.x - dv.x * r * .5f - pv.x * r * .6f, cc.y - dv.y * r * .5f - pv.y * r * .6f), rr2(cc.x - dv.x * r * .5f + pv.x * r * .6f, cc.y - dv.y * r * .5f + pv.y * r * .6f);
    dl->AddTriangleFilled(tip, rr2, l, IM_COL32(255, 207, 74, 255)); text(std::to_string((int)std::round(d)) + " م", 13 * K, {cc.x + 16 * K, cc.y - 8 * K}, rgba(255, 255, 255, 230)); }
}
}  // namespace blocki
