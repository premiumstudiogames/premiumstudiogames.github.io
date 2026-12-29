// BLOCK I (C++): PMS in the game (pms.h).
#include "pms.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

#include <nlohmann/json.hpp>

namespace blocki {
namespace {
std::string g_pms, g_data; bool g_dev = false; std::vector<PmsPart> g_parts; std::map<std::string, bool> g_has; double g_lastScan = -10, g_lastProg = -10; PmsProg g_prog;
// the parts this game is made of: what each holds (the build takes these files out of data/ into their parts)
struct Def { const char* id; const char* name; const char* desc; const char* file; };
const Def DEFS[] = {{"world", "طور اللعب · العالم المفتوح", "عوالمك: الطبيعي الكبير، الأرض الحقيقية، والمسطح، مع خريطة الدول", "data/earth.rle"},
                    {"story-01", "BLOCK STORY MODE 1", "2998–3001: الصواريخ، الرماد، الموتى، والحصن. خمسة فصول", "data/story/part-01.json"},
                    {"story-02", "BLOCK STORY MODE 2", "3001: السماء سوداء والثلج رمادي. خمسة فصول", "data/story/part-02.json"},
                    {"isl-zombie", "ZOMBIE ROUND", "جزيرة: جولات زومبي تكبر كل مرة", "data/islands/zombie-round.json"},
                    {"isl-city", "مدينتي", "جزيرة: ابنِ مدينتك مثل Cities: Skylines", "data/islands/city.json"}};
const Def* def(const std::string& id) { for (auto& d : DEFS) if (id == d.id) return &d; return nullptr; }
bool exists(const std::string& f) { std::error_code ec; return std::filesystem::exists(f, ec); }
void scan() {
  g_has.clear(); for (auto& d : DEFS) { const std::string in = g_pms + d.id + "/pms.json"; g_has[d.id] = exists(in) || (g_dev && exists(g_data + "/" + (std::string(d.file).substr(5)))); }
  // Premium Games' catalog: names, descriptions and sizes as the store has them
  std::vector<PmsPart> L; for (auto& d : DEFS) { PmsPart p; p.id = d.id; p.name = d.name; p.desc = d.desc; L.push_back(p); }
  std::ifstream f(g_pms + "catalog.json"); if (f) { try { const auto j = nlohmann::json::parse(f); for (auto& m : j.value("modules", nlohmann::json::array())) for (auto& p : L) if (p.id == m.value("id", "")) p.size = m.value("size", 0LL); } catch (...) {} }
  g_parts = L; }
}  // namespace

void pmsInit(const std::string& gameDir, const std::string& dataDir) {
  g_pms = gameDir + "/PMS/"; g_data = dataDir; g_dev = true;   // a part's files in data/ count too (a build run from its folder has them all; the store's build has them only in PMS/)
  scan(); }
const std::vector<PmsPart>& pmsParts() { return g_parts; }
bool pmsHas(const std::string& id) { auto it = g_has.find(id); return it != g_has.end() && it->second; }
const std::string& pmsDataDir() { return g_data; }
std::string pmsFile(const std::string& id, const std::string& rel) {
  const std::string a = g_pms + id + "/" + rel; if (exists(a)) return a;
  if (g_dev && rel.rfind("data/", 0) == 0 && exists(g_data + "/" + rel.substr(5))) return g_data + "/" + rel.substr(5);
  return ""; }
bool pmsCanAsk() { const char* e = std::getenv("PREMIUM_GAMES_EVENTS"); return e && *e; }
bool pmsAsk(const std::vector<std::string>& ids, bool add) {
  const char* e = std::getenv("PREMIUM_GAMES_EVENTS"); if (!e || !*e || ids.empty()) return false; std::string l = std::string("pms ") + (add ? "add " : "remove ");
  for (size_t i = 0; i < ids.size(); i++) { if (!def(ids[i])) return false; l += (i ? "," : "") + ids[i]; }
  FILE* f = std::fopen(e, "ab"); if (!f) return false; std::fputs((l + "\n").c_str(), f); std::fclose(f);
  g_prog = PmsProg(); g_prog.id = ids[0]; g_prog.state = add ? "download" : "removed"; return true; }
PmsProg pmsProgress() { return g_prog; }
void pmsTick(double now) {
  if (now - g_lastProg > .25) { g_lastProg = now; std::ifstream f(g_pms + ".progress.json"); if (f) { try { const auto j = nlohmann::json::parse(f); PmsProg p; p.id = j.value("id", ""); p.state = j.value("state", "");
        const double tot = j.value("total", 0.0), rec = j.value("received", 0.0); p.frac = tot > 0 ? rec / tot : 0; p.err = j.value("error", ""); if (!p.id.empty()) g_prog = p; } catch (...) {} } }
  if (now - g_lastScan > (g_prog.state == "download" ? .5 : 2.0)) { g_lastScan = now; scan(); } }

}  // namespace blocki
