#pragma once
// The profiler (like Unreal Insights and "stat unit"): how long each part of a frame takes on the CPU (nested scopes: game,
// physics, scripts, animation, render passes ...), the GPU's time for each render pass (timer queries, read a few frames
// later), counters (draw calls, triangles, particles, bodies, actors) and how long each script's events take.
// The last 600 frames are kept; a capture is saved / opened as JSON (Saved/Profiling/*.json).
#include <string>
#include <vector>
#include <deque>
#include <map>
#include <cstdint>

namespace pge::prof {

struct Scope { std::string name; int depth = 0; double start = 0, dur = 0; };   // ms from the frame's start
struct Frame {
  uint64_t index = 0; double start = 0, cpu = 0, gpu = -1;   // gpu: the render passes' total (-1 = not known yet)
  std::vector<Scope> scopes;                                 // in the order they began
  std::vector<std::pair<std::string, double>> gpuPasses;     // name, ms
  std::map<std::string, double> counters;                    // draw calls, triangles, ...
  std::map<std::string, double> scripts;                     // "SC_Door.onUpdate (Door)" -> ms this frame
};

bool enabled();                 // collecting (the editor turns it on when the Profiler window or a stat overlay is open, games always)
void setEnabled(bool on);
bool paused(); void setPaused(bool p);   // paused: frames are not added (the history stays to look at)
void beginFrame();              // starts a frame (ends the last one)
void endFrame();
void push(const char* name); void push(const std::string& name);
void pop();
struct Timer { bool on; explicit Timer(const char* n) : on(enabled()) { if (on) push(n); } ~Timer() { if (on) pop(); } };
void counter(const char* name, double v);          // set for this frame
void addScript(const std::string& key, double ms); // a script's event took ms
void gpuFrame(uint64_t frameIndex, const std::vector<std::pair<std::string, double>>& passes);   // results of an earlier frame
uint64_t frameIndex();          // the frame being recorded
double now();                   // ms since the profiler started

const std::deque<Frame>& history();
void clear();
// a capture (the frames kept) as JSON, and back
std::string toJson();
bool fromJson(const std::string& text, std::deque<Frame>& out, std::string* err = nullptr);
// averages over the last n frames: scope name -> {avg ms, max ms, calls a frame}
struct Stat { double avg = 0, max = 0, calls = 0, self = 0; int depth = 0; };
std::vector<std::pair<std::string, Stat>> scopeStats(const std::deque<Frame>& frames, int last);
}
#define PGE_PROF_CAT2(a, b) a##b
#define PGE_PROF_CAT(a, b) PGE_PROF_CAT2(a, b)
#define PGE_PROF(name) pge::prof::Timer PGE_PROF_CAT(pgeProf_, __LINE__)(name)
