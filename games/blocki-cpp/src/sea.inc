// ---- the ocean event «بحر بلا نهاية» (the original's SEA_EV): survival on open water — you start on a 2 x 2 raft, barrels,
// crates, planks and leaves drift past with the current; right-click them (or swim into them) and take what's inside
namespace blocki {
struct SeaLoot { int m, lo, hi, w; };
static const SeaLoot SEA_BARREL[] = {{7, 2, 5, 5}, {5, 1, 2, 2}, {6, 2, 4, 2}, {123, 1, 3, 1}, {125, 1, 2, 1}, {131, 1, 2, 1}, {134, 1, 3, 1}, {119, 1, 2, 1}, {120, 1, 2, 1}};
static const SeaLoot SEA_CRATE[] = {{67, 1, 3, 3}, {419, 1, 3, 3}, {119, 1, 3, 2}, {7, 3, 6, 2}, {122, 1, 1, 1}, {133, 1, 2, 1}, {635, 2, 6, 1}, {701, 1, 1, 1}, {704, 1, 1, 1}, {642, 1, 1, 1}, {33, 1, 1, 1}, {695, 1, 1, 1}};
static const SeaLoot SEA_WOOD[] = {{7, 2, 4, 6}, {5, 1, 2, 2}};
static const SeaLoot SEA_LEAF[] = {{6, 2, 5, 5}, {123, 1, 2, 1}};
bool Life::seaOn() const { return W.world().cfg().genv == G_OCEAN; }
static bool seaWet(World& w, double x, double z) { return w.terrainCells((int)std::floor(x / C), (int)std::floor(z / C)) * C < WATER - .3; }
static void seaDrift(double t, double& dx, double& dz) { const double a = .6 + std::sin(t * .003) * .5; dx = std::cos(a) * .55; dz = std::sin(a) * .55; }
// the developer's sea treasures (the original's evLootEditor: dev/sea-loot.txt, "kind item from to weight"): they replace a kind's table
static std::vector<SeaLoot> g_seaOv[4]; static bool g_seaOvLoaded = false;
static void seaOvLoad() { if (g_seaOvLoaded) return; g_seaOvLoaded = true; for (auto& v : g_seaOv) v.clear(); std::ifstream f(g_devDir + "sea-loot.txt"); int k, m, lo, hi, w;
  while (f >> k >> m >> lo >> hi >> w) if (k >= 0 && k < 4 && m > 0 && m < NMATS) g_seaOv[k].push_back({m, std::max(1, lo), std::max(std::max(1, lo), hi), std::max(0, w)}); }
std::vector<std::array<int, 4>> seaLootGet(int kind, bool base) { std::vector<std::array<int, 4>> o; kind = std::clamp(kind, 0, 3); seaOvLoad();
  if (!base && !g_seaOv[kind].empty()) { for (auto& l : g_seaOv[kind]) o.push_back({l.m, l.lo, l.hi, l.w}); return o; }
  const SeaLoot* T = kind == 0 ? SEA_BARREL : kind == 1 ? SEA_CRATE : kind == 2 ? SEA_WOOD : SEA_LEAF; const int n = kind == 0 ? 9 : kind == 1 ? 12 : 2; for (int k = 0; k < n; k++) o.push_back({T[k].m, T[k].lo, T[k].hi, T[k].w}); return o; }
bool seaLootSave(const std::vector<std::array<int, 4>> tabs[4]) { std::error_code ec; std::filesystem::create_directories(g_devDir, ec); std::ofstream f(g_devDir + "sea-loot.txt"); if (!f) return false;
  for (int k = 0; k < 4; k++) for (auto& r : tabs[k]) f << k << ' ' << r[0] << ' ' << r[1] << ' ' << r[2] << ' ' << r[3] << '\n'; f.close(); g_seaOvLoaded = false; return true; }
bool seaLootReset() { std::error_code ec; const bool r = std::filesystem::remove(g_devDir + "sea-loot.txt", ec); g_seaOvLoaded = false; return r; }
void Life::seaTake(int i) {
  const SeaItem it = seaItems_[i]; seaItems_.erase(seaItems_.begin() + i);
  seaOvLoad(); const int kk = std::clamp(it.kind, 0, 3); const bool ov = !g_seaOv[kk].empty();
  const SeaLoot* T = ov ? g_seaOv[kk].data() : it.kind == 0 ? SEA_BARREL : it.kind == 1 ? SEA_CRATE : it.kind == 2 ? SEA_WOOD : SEA_LEAF;
  const int n = ov ? (int)g_seaOv[kk].size() : it.kind == 0 ? 9 : it.kind == 1 ? 12 : 2, picks = it.kind <= 1 ? 2 + (int)(std::uniform_real_distribution<double>(0, 1)(rng_) * 2) : 1; int tot = 0; for (int k = 0; k < n; k++) tot += T[k].w;
  std::string names;
  for (int p = 0; p < picks; p++) { double r = std::uniform_real_distribution<double>(0, 1)(rng_) * tot; for (int k = 0; k < n; k++) { r -= T[k].w; if (r <= 0) { const int m = T[k].m, c = T[k].lo + (int)(std::uniform_real_distribution<double>(0, 1)(rng_) * (T[k].hi - T[k].lo + 1));
        if (P.mode == Mode::Survival) P.inv.add(P.mode, m, c); else { bool has = false; for (int s = 0; s < 10; s++) if (P.inv.hot[s] == m) has = true; if (!has) for (int s = 0; s < 10; s++) if (!P.inv.hot[s]) { P.inv.hot[s] = m; break; } }
        names += (names.empty() ? "" : " · ") + std::string(MAT_NAME[m]) + " ×" + std::to_string(c); break; } } }
  sound("splash", nullptr, .7f, 1.2f); stat("seaLoot");
  P.say(std::string(it.kind == 0 ? "برميل" : it.kind == 1 ? "صندوق" : it.kind == 2 ? "خشب" : "أوراق") + ": " + names);
}
void Life::seaTick(double dt, const LifeIO& io) {
  seaClock_ += dt; if (!seaOn()) { seaItems_.clear(); return; } double dx, dz; seaDrift(seaClock_, dx, dz);
  if (seaStartPend && W.chunkAt((int)std::floor(io.pos.x / C), (int)std::floor(io.pos.z / C))) { seaStartPend = false; seaStart(io); }
  seaT_ -= dt;
  if (seaT_ <= 0 && seaItems_.size() < 14) { seaT_ = 2.2 + std::uniform_real_distribution<double>(0, 1)(rng_) * 2.5; const double L = std::hypot(dx, dz), ux = dx / L, uz = dz / L, side = (std::uniform_real_distribution<double>(0, 1)(rng_) - .5) * 60, back = 30 + std::uniform_real_distribution<double>(0, 1)(rng_) * 25;
    const double x = io.pos.x - ux * back - uz * side, z = io.pos.z - uz * back + ux * side;
    if (seaWet(W.world(), x, z)) { const double r = std::uniform_real_distribution<double>(0, 1)(rng_); seaItems_.push_back({r < .42 ? 0 : r < .55 ? 1 : r < .8 ? 2 : 3, x, z, std::uniform_real_distribution<double>(0, 1)(rng_) * 6.28, std::uniform_real_distribution<double>(0, 1)(rng_) * 6.28}); } }
  for (int i = (int)seaItems_.size() - 1; i >= 0; i--) { SeaItem& it = seaItems_[i]; it.x += dx * dt; it.z += dz * dt;
    if (!seaWet(W.world(), it.x, it.z) || std::hypot(it.x - io.pos.x, it.z - io.pos.z) > 110) { seaItems_.erase(seaItems_.begin() + i); continue; }
    if (!dead && std::hypot(it.x - io.pos.x, it.z - io.pos.z) < 1.1 && std::fabs(io.pos.y - WATER) < 1.4) seaTake(i); }
}
// the right button on a drifting thing (within 5.5 m, the cross within 70 cm of it)
bool Life::seaRight(const LifeIO& io, bool aimBlock, double blockDist) {
  if (!seaOn() || driving()) return false; const glm::dvec3 f(io.fwd); int best = -1; double bt = std::min(5.5, aimBlock ? blockDist + .3 : 5.5);
  for (int i = 0; i < (int)seaItems_.size(); i++) { const glm::dvec3 v(seaItems_[i].x - io.eye.x, WATER - io.eye.y, seaItems_[i].z - io.eye.z); const double t = glm::dot(v, f); if (t < 0 || t > bt) continue; if (glm::length(v - f * t) < .7) { bt = t; best = i; } }
  if (best < 0) return false; seaTake(best); return true;
}
// a new sea run: a 2 x 2 raft under you, a few planks and bread
void Life::seaStart(const LifeIO& io) {
  const int cx = (int)std::floor(io.pos.x / C / 5) * 5, cz = (int)std::floor(io.pos.z / C / 5) * 5, y = (int)std::lround((WATER - .8) / C);
  for (auto [a, b] : {std::pair<int, int>{0, 0}, {5, 0}, {0, 5}, {5, 5}}) W.place(cx + a, y, cz + b, 5, 7);
  exitTo_ = glm::dvec3((cx + 5) * C, (y + 5) * C + .01, (cz + 5) * C); exitAsk_ = true;
  for (int s = 0; s < 10; s++) { P.inv.hot[s] = 0; P.inv.hn[s] = 0; } P.inv.sel = 0;
  if (P.mode == Mode::Survival) { P.inv.add(P.mode, 7, 8); P.inv.add(P.mode, 125, 2); } else P.inv.hot[0] = 7;
  P.say("أنت في وسط البحر · البراميل جاية مع الموج: اضغط عليها أو اسبح لها");
}
void Life::seaDraw(CpuPart& cp) {
  if (!seaOn()) return; const double t = seaClock_;
  for (const SeaItem& it : seaItems_) {
    const glm::vec3 c = relA(glm::dvec3(it.x, WATER - .05 + std::sin(t * 1.6 + it.ph) * .06, it.z));
    const glm::mat4 M = glm::translate(glm::mat4(1), c) * glm::rotate(glm::mat4(1), (float)it.yaw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), (float)(std::sin(t * 1.1 + it.ph) * .08), glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), (float)(std::cos(t * 1.3 + it.ph) * .08), glm::vec3(0, 0, 1));
    auto B = [&](glm::vec3 p, glm::vec3 s, uint32_t col) { cbox(cp, p, s, col, M, 0.f); };
    if (it.kind == 0) { B({0, 0, 0}, {.8f, .6f, .6f}, 0x8a5a2e); for (float x : {-.28f, 0.f, .28f}) B({x, 0, 0}, {.05f, .66f, .66f}, 0x55585e); B({.41f, 0, 0}, {.02f, .5f, .5f}, 0x4a2e16); }
    else if (it.kind == 1) { B({0, .05f, 0}, {.7f, .55f, .7f}, 0xa8783e); for (float z : {-.36f, .36f}) for (float y : {-.18f, .28f}) B({0, y, z}, {.72f, .06f, .02f}, 0x4a2e16); for (float x : {-.36f, .36f}) B({x, .05f, 0}, {.02f, .55f, .72f}, 0x4a2e16); }
    else if (it.kind == 2) { for (int i = 0; i < 4; i++) B({std::sin(it.ph + i) * .1f, i * .07f - .05f, -.33f + i * .22f}, {1.2f, .08f, .22f}, 0x8a5a2e); B({.3f, 0, 0}, {.05f, .3f, .75f}, 0xc8b080); B({-.3f, 0, 0}, {.05f, .3f, .75f}, 0xc8b080); }
    else { for (int i = 0; i < 6; i++) B({std::sin(it.ph * 3 + i * 1.7f) * .25f, std::cos(i * 2.1f) * .05f, std::cos(it.ph * 2 + i * 2.3f) * .25f}, {.5f, .06f, .22f}, 0x4a7a2a); B({0, .02f, 0}, {.1f, .1f, .6f}, 0xc8b080); }
  }
}
}  // namespace blocki
