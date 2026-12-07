// "stat" overlays (like Unreal's stat fps / stat unit / stat gpu): read from the profiler's last frames, drawn in a corner.
#include "profiler.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <map>
#include <vector>

namespace pge {
// mask: 1 fps, 2 unit (frame, game, draw, GPU), 4 GPU passes, 8 scripts, 16 the game's parts
void drawStatOverlay(ImDrawList* dl, float x, float y, float w, float h, unsigned mask) {
  (void)h; if (!mask) return; const auto& H = prof::history(); if (H.empty()) return;
  int n = 0; double frame = 0, game = 0, draw = 0, gpu = 0; int gpuN = 0; std::map<std::string, double> passes, scripts, parts;
  for (auto it = H.rbegin(); it != H.rend() && n < 30; ++it, n++) { frame += it->cpu;
    for (auto& s : it->scopes) { if (s.depth == 0 && s.name == "Game") game += s.dur; if (s.name.rfind("Render: ", 0) == 0 || s.name == "Game: Build Frame") draw += s.dur; if (s.depth == 1 && s.name != "Network") parts[s.name] += s.dur; }
    if (it->gpu >= 0) { gpu += it->gpu; gpuN++; for (auto& p : it->gpuPasses) passes[p.first] += p.second; }
    for (auto& [k, v] : it->scripts) scripts[k] += v; }
  frame /= n; game /= n; draw /= n; if (gpuN) gpu /= gpuN;
  std::vector<std::pair<std::string, ImU32>> lines; char b[200];
  auto col = [](double ms) { return ms < 16.7 ? IM_COL32(120, 255, 120, 255) : ms < 33.4 ? IM_COL32(255, 220, 90, 255) : IM_COL32(255, 110, 100, 255); };
  if (mask & 1) { std::snprintf(b, sizeof b, "%.0f FPS  %.2f ms", frame > 0 ? 1000.0 / frame : 0.0, frame); lines.push_back({b, col(frame)}); }
  if (mask & 2) { std::snprintf(b, sizeof b, "Frame %6.2f ms", frame); lines.push_back({b, col(frame)}); std::snprintf(b, sizeof b, "Game  %6.2f ms", game); lines.push_back({b, col(game)});
    std::snprintf(b, sizeof b, "Draw  %6.2f ms", draw); lines.push_back({b, col(draw)}); if (gpuN) std::snprintf(b, sizeof b, "GPU   %6.2f ms", gpu); else std::snprintf(b, sizeof b, "GPU   -"); lines.push_back({b, col(gpu)}); }
  auto top = [&](std::map<std::string, double>& m, int div, const char* title) { std::vector<std::pair<double, std::string>> v; for (auto& [k, t] : m) v.push_back({t / std::max(div, 1), k});
    std::sort(v.rbegin(), v.rend()); lines.push_back({title, IM_COL32(200, 200, 255, 255)});
    for (size_t i = 0; i < v.size() && i < 8; i++) { std::snprintf(b, sizeof b, "  %6.2f ms  %s", v[i].first, v[i].second.c_str()); lines.push_back({b, IM_COL32(230, 230, 230, 255)}); } };
  if (mask & 4) top(passes, gpuN, "GPU");
  if (mask & 16) top(parts, n, "Game");
  if (mask & 8) top(scripts, n, "Scripts");
  float lw = 0, lh = ImGui::GetTextLineHeight(); for (auto& l : lines) lw = std::max(lw, ImGui::CalcTextSize(l.first.c_str()).x);
  float x0 = x + w - lw - 20, y0 = y + 36;
  dl->AddRectFilled({x0 - 8, y0 - 6}, {x0 + lw + 8, y0 + lines.size() * lh + 6}, IM_COL32(0, 0, 0, 120), 4);
  for (size_t i = 0; i < lines.size(); i++) dl->AddText({x0, y0 + i * lh}, lines[i].second, lines[i].first.c_str());
}
}
