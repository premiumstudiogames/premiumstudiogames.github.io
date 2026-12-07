// The profiler (profiler.h): scopes of the main thread into the frame being recorded, the last 600 frames kept.
#include "profiler.h"
#include <chrono>
#include <thread>
#include <algorithm>
#include <nlohmann/json.hpp>

namespace pge::prof {
using json = nlohmann::json;
namespace {
struct State {
  bool on = false, paused = false, inFrame = false; std::deque<Frame> hist; Frame cur; std::vector<int> open; uint64_t next = 1;
  std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now(); std::thread::id main = std::this_thread::get_id(); bool mainSet = false;
  std::map<uint64_t, std::vector<std::pair<std::string, double>>> lateGpu;   // GPU results that came before their frame was kept
};
State& S() { static State s; return s; }
bool mainThread() { State& s = S(); if (!s.mainSet) { s.main = std::this_thread::get_id(); s.mainSet = true; } return std::this_thread::get_id() == s.main; }
const size_t KEEP = 600, MAX_SCOPES = 4000;
}
double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - S().t0).count(); }
bool enabled() { return S().on; }
void setEnabled(bool on) { State& s = S(); if (s.on == on) return; s.on = on; s.inFrame = false; s.open.clear(); }
bool paused() { return S().paused; }
void setPaused(bool p) { S().paused = p; }
uint64_t frameIndex() { return S().cur.index; }

void endFrame() {
  State& s = S(); if (!s.on || !s.inFrame || !mainThread()) return;
  double t = now(); while (!s.open.empty()) pop();
  s.cur.cpu = t - s.cur.start; s.inFrame = false;
  if (s.paused) return;
  auto it = s.lateGpu.find(s.cur.index); if (it != s.lateGpu.end()) { s.cur.gpuPasses = it->second; double g = 0; for (auto& p : it->second) g += p.second; s.cur.gpu = g; s.lateGpu.erase(it); }
  s.hist.push_back(std::move(s.cur)); while (s.hist.size() > KEEP) s.hist.pop_front();
}
void beginFrame() {
  State& s = S(); if (!s.on || !mainThread()) return;
  if (s.inFrame) endFrame();
  s.cur = Frame(); s.cur.index = s.next++; s.cur.start = now(); s.inFrame = true; s.open.clear();
}
void push(const std::string& name) {
  State& s = S(); if (!s.on || !mainThread()) return; if (!s.inFrame) beginFrame();
  if (s.cur.scopes.size() >= MAX_SCOPES) { s.open.push_back(-1); return; }
  Scope sc; sc.name = name; sc.depth = (int)s.open.size(); sc.start = now() - s.cur.start; s.open.push_back((int)s.cur.scopes.size()); s.cur.scopes.push_back(std::move(sc));
}
void push(const char* name) { if (!S().on) return; push(std::string(name)); }
void pop() {
  State& s = S(); if (!s.on || !mainThread() || s.open.empty()) return;
  int i = s.open.back(); s.open.pop_back(); if (i >= 0 && i < (int)s.cur.scopes.size()) s.cur.scopes[i].dur = now() - s.cur.start - s.cur.scopes[i].start;
}
void counter(const char* name, double v) { State& s = S(); if (!s.on || !mainThread()) return; if (!s.inFrame) beginFrame(); s.cur.counters[name] = v; }
void addScript(const std::string& key, double ms) { State& s = S(); if (!s.on || !mainThread()) return; if (!s.inFrame) beginFrame(); s.cur.scripts[key] += ms; }
void gpuFrame(uint64_t idx, const std::vector<std::pair<std::string, double>>& passes) {
  State& s = S(); if (!s.on) return; double g = 0; for (auto& p : passes) g += p.second;
  for (auto& f : s.hist) if (f.index == idx) { f.gpuPasses = passes; f.gpu = g; return; }
  if (idx == s.cur.index) { s.lateGpu[idx] = passes; return; }   // the frame isn't over yet
  if (idx > s.cur.index) s.lateGpu[idx] = passes;
  while (s.lateGpu.size() > 16) s.lateGpu.erase(s.lateGpu.begin());
}
const std::deque<Frame>& history() { return S().hist; }
void clear() { State& s = S(); s.hist.clear(); s.lateGpu.clear(); }

std::string toJson() {
  json fr = json::array();
  for (auto& f : S().hist) { json sc = json::array(); for (auto& x : f.scopes) sc.push_back({x.name, x.depth, x.start, x.dur});
    json gp = json::array(); for (auto& p : f.gpuPasses) gp.push_back({p.first, p.second});
    fr.push_back({{"i", f.index}, {"cpu", f.cpu}, {"gpu", f.gpu}, {"s", sc}, {"g", gp}, {"c", f.counters}, {"sc", f.scripts}}); }
  return json{{"format", "premium-engine-profile"}, {"version", 1}, {"frames", fr}}.dump();
}
bool fromJson(const std::string& text, std::deque<Frame>& out, std::string* err) {
  json j = json::parse(text, nullptr, false);
  if (!j.is_object() || j.value("format", std::string()) != "premium-engine-profile" || !j.contains("frames") || !j["frames"].is_array()) { if (err) *err = "not a Premium Engine profile"; return false; }
  out.clear();
  try {
    for (auto& f : j["frames"]) { Frame x; x.index = f.value("i", (uint64_t)0); x.cpu = f.value("cpu", 0.0); x.gpu = f.value("gpu", -1.0);
      for (auto& s : f["s"]) { Scope c; c.name = s[0].get<std::string>(); c.depth = s[1].get<int>(); c.start = s[2].get<double>(); c.dur = s[3].get<double>(); x.scopes.push_back(c); }
      for (auto& g : f["g"]) x.gpuPasses.push_back({g[0].get<std::string>(), g[1].get<double>()});
      if (f.contains("c")) for (auto& [k, v] : f["c"].items()) x.counters[k] = v.get<double>();
      if (f.contains("sc")) for (auto& [k, v] : f["sc"].items()) x.scripts[k] = v.get<double>();
      out.push_back(std::move(x)); }
  } catch (...) { if (err) *err = "the file is damaged"; out.clear(); return false; }
  return true;
}
std::vector<std::pair<std::string, Stat>> scopeStats(const std::deque<Frame>& frames, int last) {
  std::map<std::string, Stat> m; std::vector<std::string> order; int n = 0;
  for (auto it = frames.rbegin(); it != frames.rend() && n < last; ++it, ++n) {
    std::map<std::string, std::pair<double, double>> f;   // this frame: total, self
    const auto& sc = it->scopes;
    for (size_t i = 0; i < sc.size(); i++) { double child = 0; for (size_t k = i + 1; k < sc.size() && sc[k].depth > sc[i].depth; k++) if (sc[k].depth == sc[i].depth + 1) child += sc[k].dur;
      auto& e = f[sc[i].name]; e.first += sc[i].dur; e.second += std::max(0.0, sc[i].dur - child);
      if (!m.count(sc[i].name)) { order.push_back(sc[i].name); m[sc[i].name].depth = sc[i].depth; }
      m[sc[i].name].calls += 1; }
    for (auto& [k, v] : f) { Stat& s = m[k]; s.avg += v.first; s.self += v.second; s.max = std::max(s.max, v.first); } }
  std::vector<std::pair<std::string, Stat>> out;
  for (auto& k : order) { Stat s = m[k]; if (n) { s.avg /= n; s.self /= n; s.calls /= n; } out.push_back({k, s}); }
  return out;
}
}
