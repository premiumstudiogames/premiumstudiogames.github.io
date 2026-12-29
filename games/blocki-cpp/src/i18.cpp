#include "i18.h"
#include "arabic.h"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>
#include <unordered_map>
#include <vector>
namespace blocki {
namespace {
struct Row { std::string ar, en, fu, sa; };
std::vector<Row> rows; std::unordered_map<std::string, int> exact; std::vector<std::pair<std::regex, int>> pats; std::vector<int> words;   // words: rows to find inside longer text (longest first)
std::unordered_map<std::string, std::string> memo; int lang = LANG_FUSHA;
bool hasAr(const std::string& s) { for (size_t i = 0; i + 1 < s.size(); i++) { const unsigned char c = (unsigned char)s[i]; if (c == 0xD8 || c == 0xD9 || c == 0xDA || c == 0xDB) return true; } return false; }
std::string unesc(std::string s) { std::string o; for (size_t i = 0; i < s.size(); i++) { if (s[i] == '\\' && i + 1 < s.size()) { const char n = s[i + 1]; if (n == 'n') { o += '\n'; i++; continue; } if (n == '\\') { o += '\\'; i++; continue; } } o += s[i]; } return o; }
std::string pick(const Row& r) {
  if (lang >= LANG_UK) { std::string t = r.en; if (lang == LANG_US) { static const std::pair<const char*, const char*> US[] = {{"colour", "color"}, {"Colour", "Color"}, {"metre", "meter"}, {"centre", "center"}, {"grey", "gray"}, {"Grey", "Gray"}, {"armour", "armor"}, {"Armour", "Armor"}, {"licence", "license"}, {"Your bag", "Your backpack"}, {"kilometre", "kilometer"}};
      for (auto& [a, b] : US) for (size_t p = t.find(a); p != std::string::npos; p = t.find(a, p + std::strlen(b))) t.replace(p, std::strlen(a), b); } return t; }
  if (lang == LANG_SAUDI) return r.sa.empty() ? r.ar : r.sa; return r.fu.empty() ? r.ar : r.fu; }
// the parts that change ({} in the original's rows, %d / %.1f / %s in the game's own): a pattern, and their places in the translation
const std::regex SPEC(R"(\{\}|%[-+ #0]*[0-9]*(?:\.[0-9]+)?[dsfgxuc])");
bool isPattern(const std::string& s) { return std::regex_search(s, SPEC); }
std::string reEsc(const std::string& s) { static const std::string sp = R"(\.^$|()[]{}*+?)"; std::string o; for (char c : s) { if (sp.find(c) != std::string::npos) o += '\\'; o += c; } return o; }
std::string fill(std::string t, const std::smatch& m) { size_t k = 1; std::string o; std::sregex_iterator it(t.begin(), t.end(), SPEC), end; size_t last = 0;
  for (; it != end; ++it) { o += t.substr(last, it->position() - last); o += k < m.size() ? tr(m[k].str()) : ""; k++; last = it->position() + it->length(); } return o + t.substr(last); }
void add(const std::string& file, bool own) {
  std::ifstream in(file); std::string line;
  while (std::getline(in, line)) { std::vector<std::string> c; std::stringstream ss(line); std::string f; while (std::getline(ss, f, '\t')) c.push_back(f); while (c.size() < 4) c.push_back("");
    Row r{unesc(c[0]), unesc(c[1]), unesc(c[2]), unesc(c[3])}; if (r.ar.empty() || r.en.empty()) continue; (void)own;
    for (auto* x : {&r.ar, &r.en, &r.fu, &r.sa}) { size_t p; while ((p = x->find("%%")) != std::string::npos) x->replace(p, 2, "%"); }
    const int id = (int)rows.size(); rows.push_back(r);
    if (isPattern(r.ar)) { std::string re; std::sregex_iterator it(r.ar.begin(), r.ar.end(), SPEC), end; size_t last = 0; for (; it != end; ++it) { re += reEsc(r.ar.substr(last, it->position() - last)) + "(.+?)"; last = it->position() + it->length(); }
      re += reEsc(r.ar.substr(last)); try { pats.push_back({std::regex("^" + re + "$"), id}); } catch (...) {} }
    else { exact.emplace(r.ar, id); std::string t = r.ar; t.erase(0, t.find_first_not_of(" ·،,")); t.erase(t.find_last_not_of(" ·،,:") + 1); if (!t.empty() && t != r.ar) exact.emplace(t, id); } }
}
std::string trim(const std::string& s, std::string& lead, std::string& tail) { const size_t a = s.find_first_not_of(" \n"), b = s.find_last_not_of(" \n"); if (a == std::string::npos) { lead = s; tail.clear(); return ""; } lead = s.substr(0, a); tail = s.substr(b + 1); return s.substr(a, b - a + 1); }
std::string trWords(std::string s) {   // last: the known words inside a longer text
  for (int id : words) { const Row& r = rows[id]; if (r.ar.size() < 4) continue; for (size_t p = s.find(r.ar); p != std::string::npos; p = s.find(r.ar, p + 1)) { const std::string t = pick(r); s.replace(p, r.ar.size(), t); p += t.size() ? t.size() - 1 : 0; if (!hasAr(s)) return s; } }
  return s; }
std::string trOne(const std::string& s0) {
  std::string lead, tail; const std::string s = trim(s0, lead, tail); if (s.empty() || !hasAr(s)) return s0;
  if (auto it = exact.find(s); it != exact.end()) return lead + pick(rows[it->second]) + tail;
  for (auto& [re, id] : pats) { std::smatch m; if (std::regex_match(s, m, re)) return lead + fill(pick(rows[id]), m) + tail; }
  if (s.find(" · ") != std::string::npos) { std::string o; size_t a = 0; for (;;) { const size_t b = s.find(" · ", a); o += trOne(s.substr(a, b == std::string::npos ? std::string::npos : b - a)); if (b == std::string::npos) break; o += " · "; a = b + std::strlen(" · "); } return lead + o + tail; }
  if (s.find('\n') != std::string::npos) { std::string o, l; std::stringstream ss(s); bool first = true; while (std::getline(ss, l)) { if (!first) o += '\n'; first = false; o += trOne(l); } return lead + o + tail; }
  if (lang >= LANG_UK) return lead + trWords(s) + tail;
  return s0;
}
std::string hook(const std::string& s) { return tr(s); }
}  // namespace
void i18Load(const std::string& dataDir) {
  rows.clear(); exact.clear(); pats.clear(); words.clear(); memo.clear(); add(dataDir + "/i18.tsv", false); add(dataDir + "/i18_cpp.tsv", true);
  for (size_t i = 0; i < rows.size(); i++) if (!isPattern(rows[i].ar) && hasAr(rows[i].ar)) words.push_back((int)i);
  std::sort(words.begin(), words.end(), [](int a, int b) { return rows[a].ar.size() > rows[b].ar.size(); });
  pge::setTextHook(&hook);
}
void i18Set(int l) { if (l == lang) return; lang = std::clamp(l, 0, 3); memo.clear(); }
int i18Lang() { return lang; }
bool i18En() { return lang >= LANG_UK; }
std::string tr(const std::string& s) {
  if (lang == LANG_FUSHA && rows.empty()) return s; if (!hasAr(s)) return s;
  if (auto it = memo.find(s); it != memo.end()) return it->second; if (memo.size() > 30000) memo.clear();
  const std::string o = trOne(s); memo.emplace(s, o); return o;
}
}  // namespace blocki
