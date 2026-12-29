// BLOCK I (C++): مدينتي — the island where you build a city, like Cities: Skylines: the camera above the city (pan, turn,
// zoom), roads, the three zones (homes, shops, factories) that grow by themselves next to the roads when they have power
// and water, the services, the money (taxes and upkeep every month), the demand bars, and the cars on the roads.
// A city tile is 4 m (4 blocks); the city is 96 × 96 tiles. Included at the end of life.cpp.
namespace blocki {
namespace {
// the tools on the bar at the bottom: name, cost (per tile for roads), what it is
struct CityToolDef { const char* n; int cost; const char* hint; };
CityToolDef CTOOL[9] = {{"تصفح", 0, ""}, {"طريق", 20, "اسحب لرسم طريق"}, {"سكني", 0, "اسحب جنب الطرق: بيوت وعمارات"}, {"تجاري", 0, "اسحب جنب الطرق: محلات ومكاتب"},
                              {"صناعي", 0, "اسحب جنب الطرق: مصانع ووظايف"}, {"هدم", 0, "اسحب على اللي تبي تشيله"}, {"محطة كهرباء", 6000, "تغذي 24 مربع حولها بالكهرباء"},
                              {"برج ماء", 1500, "يوصل الماء 14 مربع حوله"}, {"حديقة", 300, "ترفع قيمة الأرض: المباني حولها تكبر"}};
const uint32_t ZCOL[4] = {0, 0x7ccf6a, 0x5aa0e8, 0xe8c04a};
int POP[4] = {0, 4, 14, 40}, JOB[4] = {0, 8, 20, 45}; double CITY_MONEY = 30000;
// the island's numbers come from its part (isl-city: data/islands/city.json): the tools, their costs, people and jobs per level
bool cityLoadCfg() {
  static bool done = false; static std::deque<std::string> S; if (done) return true; const std::string f = pmsFile("isl-city", "data/islands/city.json"); if (f.empty()) return false;
  std::ifstream in(f, std::ios::binary); json j; try { j = json::parse(in); } catch (...) { return false; }
  CITY_MONEY = j.value("money", 30000.0); const auto& t = j.value("tools", json::array());
  for (size_t i = 0; i < t.size() && i < 9; i++) { S.push_back(t[i][0].get<std::string>()); CTOOL[i].n = S.back().c_str(); CTOOL[i].cost = t[i][1].get<int>(); S.push_back(t[i][2].get<std::string>()); CTOOL[i].hint = S.back().c_str(); }
  const auto& p = j.value("pop", json::array()), &q = j.value("jobs", json::array()); for (size_t i = 0; i < 4 && i < p.size(); i++) POP[i] = p[i].get<int>(); for (size_t i = 0; i < 4 && i < q.size(); i++) JOB[i] = q[i].get<int>();
  done = true; return true; }
}  // namespace

void Life::cityStart(const glm::dvec3& at) {
  if (!cityLoadCfg()) { P.say("جزيرة مدينتي مو محمّلة"); return; }
  cityOn = true; if (!cityT.empty()) return;   // a city that came from the save
  cityT.assign((size_t)cityN * cityN, CityTile()); const double half = cityN * 2.0;
  cityOX = std::floor((at.x - half) / 4) * 4; cityOZ = std::floor((at.z - half) / 4) * 4; cityGC = W.topSolid((int)std::floor(at.x / C), (int)std::floor(at.z / C));
  camTX = camTXW = cityOX + half; camTZ = camTZW = cityOZ + half; cityMoney = CITY_MONEY; cityDay = 0;
  // a road to start from, like the highway exit in Cities: Skylines
  for (int x = 0; x < cityN; x++) { cityT[(size_t)(cityN / 2) * cityN + x].t = 1; citySlab(x, cityN / 2, 164); }
  cityMsg = "ابدأ: ارسم طرق، حط محطة كهرباء وبرج ماء، وقسّم الأرض سكني وتجاري وصناعي"; cityMsgT = 9;
}

// the asphalt (or grass, to undo it) as a thin layer on the ground of a tile
void Life::citySlab(int x, int z, int m) {
  const int x0 = (int)std::floor((cityOX + x * 4) / C), z0 = (int)std::floor((cityOZ + z * 4) / C);
  for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { const int cx = x0 + i * 5, cz = z0 + j * 5; if (!W.chunkAt(cx, cz)) continue;
    if (const Block* b = W.blockAt(cx, cityGC, cz)) { if (b->sy == 1) W.breakAt(cx, cityGC, cz); }
    if (m > 0) W.place(cx, cityGC, cz, 5, m, 1, 0); }
}
// everything on a tile goes (the building's blocks, the road)
void Life::cityClear(int x, int z, bool keepZone) {
  CityTile* q = ct(x, z); if (!q) return; const int x0 = (int)std::floor((cityOX + x * 4) / C), z0 = (int)std::floor((cityOZ + z * 4) / C);
  for (int y = cityGC; y < cityGC + 5 * 34; y += (y == cityGC ? 1 : 5)) for (int i = 0; i < 20; i += 5) for (int j = 0; j < 20; j += 5) { const int cx = x0 + i, cz = z0 + j; if (W.blockAt(cx, y, cz)) W.breakAt(cx, y, cz); }
  const uint8_t zz = q->z; *q = CityTile(); if (keepZone) q->z = zz;
}

// a building grows on its tile: its zone and level make it (1 m blocks)
void Life::cityBuild(int x, int z) {
  CityTile* q = ct(x, z); if (!q) return; const int x0 = (int)std::floor((cityOX + x * 4) / C), z0 = (int)std::floor((cityOZ + z * 4) / C), y0 = cityGC;
  std::mt19937 r((unsigned)(x * 7919 + z * 104729 + q->var * 31 + q->lv)); std::uniform_int_distribution<int> R(0, 99);
  auto put = [&](int i, int y, int j, int m) { if (i < 0 || j < 0 || i > 3 || j > 3 || m <= 0) return; const int cx = x0 + i * 5, cy = y0 + y * 5, cz = z0 + j * 5; if (!W.chunkAt(cx, cz) || W.blockAt(cx, cy, cz)) return; W.place(cx, cy, cz, 5, m, 5, 0); };
  // which side faces a road: the door / shop front goes there
  const bool rN = cityRoad(x, z - 1), rS = cityRoad(x, z + 1), rW = cityRoad(x - 1, z), rE = cityRoad(x + 1, z);
  auto front = [&](int i, int j, int i0, int i1) { return (rN && j == i0) || (rS && j == i1) || (rW && i == i0) || (rE && i == i1); };
  if (q->t == 2 && q->z == 1) {   // homes: a little house, a two-floor house, a block of flats
    static const int WALL[4] = {8, 7, 245, 222}; const int wall = WALL[q->var % 4], roof = q->var % 2 ? 26 : 259;
    if (q->lv == 1) { const int ox = rW ? 1 : 0, oz = rN ? 1 : 0;   // set back from the road
      for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) for (int y = 0; y < 3; y++) { const bool edge = i == 0 || j == 0 || i == 2 || j == 2; if (!edge) continue; put(ox + i, y, oz + j, y == 1 && (i == 1 || j == 1) ? 261 : wall); }
      for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) put(ox + i, 3, oz + j, roof); }
    else { const int h = q->lv == 2 ? 6 : 10 + q->var % 7; for (int y = 0; y < h; y++) for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { const bool edge = i == 0 || j == 0 || i == 3 || j == 3; if (!edge) continue;
          const bool win = y % 3 == 1 && (i == 1 || i == 2 || j == 1 || j == 2); put(i, y, j, win ? (q->lv == 3 ? 273 : 261) : wall); }
      for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) put(i, h, j, q->lv == 3 ? 72 : roof); }
  } else if (q->t == 2 && q->z == 2) {   // shops and offices: glass at the front, towers of glass at level 3
    const int h = q->lv == 1 ? 3 : q->lv == 2 ? 7 : 14 + q->var % 9, wall = q->lv == 3 ? 72 : (q->var % 2 ? 71 : 215), gl = q->var % 3 == 0 ? 265 : 273;
    for (int y = 0; y < h; y++) for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { const bool edge = i == 0 || j == 0 || i == 3 || j == 3; if (!edge) continue;
        const bool glass = q->lv == 3 ? (i + j + y) % 4 != 0 : (y < 2 && front(i, j, 0, 3)) || y % 3 == 1; put(i, y, j, glass ? gl : wall); }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) put(i, h, j, 72); if (q->lv >= 2) put(1, h + 1, 1, 332);
  } else if (q->t == 2 && q->z == 3) {   // factories: grey walls, an iron roof, chimneys
    const int h = q->lv == 1 ? 3 : q->lv == 2 ? 4 : 5;
    for (int y = 0; y < h; y++) for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { const bool edge = i == 0 || j == 0 || i == 3 || j == 3; if (!edge) continue; put(i, y, j, y == h - 1 ? 204 : (q->var % 2 ? 72 : 71)); }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) put(i, h, j, 204);
    for (int k = 0; k < q->lv; k++) for (int y = h + 1; y < h + 4 + q->lv * 2; y++) put(k == 1 ? 2 : 1, y, k == 2 ? 2 : 1, y % 3 == 0 ? 259 : 245);
  } else if (q->t == 3) {   // the power plant (2 × 2 tiles; this is its corner): a hall and two cooling towers
    for (int a = 0; a < 2; a++) for (int b = 0; b < 2; b++) { const int ox = (x0 + a * 20), oz = (z0 + b * 20);
      auto P2 = [&](int i, int y, int j, int m) { const int cx = ox + i * 5, cy = y0 + y * 5, cz = oz + j * 5; if (W.chunkAt(cx, cz) && !W.blockAt(cx, cy, cz)) W.place(cx, cy, cz, 5, m, 5, 0); };
      if (a == 0) { for (int y = 0; y < 5; y++) for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) if (i == 0 || j == 0 || i == 3 || j == 3) P2(i, y, j, y == 4 ? 204 : 72); for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) P2(i, 5, j, 204); }
      else for (int y = 0; y < 12; y++) { const int w = y < 3 ? 4 : y < 9 ? 3 : 4; const int o = (4 - w + 1) / 2; for (int i = 0; i < w && o + i < 4; i++) for (int j = 0; j < w && o + j < 4; j++) if (i == 0 || j == 0 || i == w - 1 || j == w - 1) P2(o + i, y, o + j, 215); } }
  } else if (q->t == 4) { for (int y = 0; y < 6; y++) put(1, y, 1, 204), put(2, y, 2, 204); for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) for (int y = 6; y < 9; y++) if (i == 0 || j == 0 || i == 3 || j == 3 || y != 7) put(i, y, j, y == 7 ? 273 : 204); }
  else if (q->t == 5) { put(0, 0, 0, 5); put(0, 1, 0, 5); put(0, 2, 0, 6); put(3, 0, 3, 5); put(3, 1, 3, 5); put(3, 2, 3, 6); put(2, 2, 3, 6); put(3, 2, 2, 6); put(1, 0, 2, 332); put(2, 0, 1, 7); }
}

// a month of the city in a day: power and water reach, demand, growth, levels, the money
void Life::citySim() {
  std::uniform_int_distribution<int> R(0, 1 << 20); auto rnd = [&](int n) { return R(rng_) % std::max(1, n); };
  // power and water: each plant reaches so far and carries so much
  int pwCap = 0, wtCap = 0; std::vector<glm::ivec2> plants, towers; int parks = 0, roads = 0;
  for (int z = 0; z < cityN; z++) for (int x = 0; x < cityN; x++) { const CityTile& q = cityT[(size_t)z * cityN + x]; if (q.t == 3) { plants.push_back({x, z}); pwCap += 900; } else if (q.t == 4) { towers.push_back({x, z}); wtCap += 500; } else if (q.t == 5) parks++; else if (q.t == 1) roads++; }
  int pwUse = 0, wtUse = 0; cityPop = 0; cityJobsC = 0; cityJobsI = 0;
  for (int z = 0; z < cityN; z++) for (int x = 0; x < cityN; x++) { CityTile& q = cityT[(size_t)z * cityN + x]; if (q.t != 2) { q.pw = q.wt = false; continue; }
    const int need = q.lv * 3; bool pw = false, wt = false;
    for (auto& p : plants) if (std::abs(p.x - x) <= 24 && std::abs(p.y - z) <= 24) pw = true; for (auto& p : towers) if (std::abs(p.x - x) <= 14 && std::abs(p.y - z) <= 14) wt = true;
    q.pw = pw && pwUse + need <= pwCap; q.wt = wt && wtUse + need <= wtCap; if (q.pw) pwUse += need; if (q.wt) wtUse += need; q.age = (uint16_t)std::min(60000, q.age + 1);
    if (q.z == 1) cityPop += POP[q.lv]; else if (q.z == 2) cityJobsC += JOB[q.lv]; else cityJobsI += JOB[q.lv]; }
  // the demand bars (like Cities: Skylines): people want jobs, shops want customers, factories want workers
  const float jobs = (float)(cityJobsC + cityJobsI);
  cityDR = std::clamp((jobs * 1.1f + 40 - cityPop) / std::max(30.f, cityPop * .25f) * 50, -100.f, 100.f);
  cityDC = std::clamp((cityPop * .32f + 6 - cityJobsC) / std::max(20.f, cityPop * .12f) * 50, -100.f, 100.f);
  cityDI = std::clamp((cityPop * .45f + 12 - cityJobsI) / std::max(20.f, cityPop * .15f) * 50, -100.f, 100.f);
  // growth: a few zoned tiles next to a road get a building, a few buildings near parks get bigger
  std::vector<glm::ivec2> cand;
  for (int z = 0; z < cityN; z++) for (int x = 0; x < cityN; x++) { const CityTile& q = cityT[(size_t)z * cityN + x]; if (q.t != 0 || !q.z) continue;
    bool near = false; for (int d = 1; d <= 3 && !near; d++) near = cityRoad(x - d, z) || cityRoad(x + d, z) || cityRoad(x, z - d) || cityRoad(x, z + d); if (!near) continue; cand.push_back({x, z}); }   // up to 3 tiles from a road, like the zoning
  int built = 0; bool noPw = false, noWt = false;
  for (int k = 0; k < 14 && !cand.empty(); k++) { const glm::ivec2 c = cand[rnd((int)cand.size())]; CityTile& q = cityT[(size_t)c.y * cityN + c.x]; if (q.t != 0) continue;
    const float d = q.z == 1 ? cityDR : q.z == 2 ? cityDC : cityDI; if (d <= 0 || rnd(100) > 55 + d * .45f) continue;
    bool pw = false, wt = false; for (auto& p : plants) if (std::abs(p.x - c.x) <= 24 && std::abs(p.y - c.y) <= 24) pw = true; for (auto& p : towers) if (std::abs(p.x - c.x) <= 14 && std::abs(p.y - c.y) <= 14) wt = true;
    if (!pw) { noPw = true; continue; } if (!wt) { noWt = true; continue; }
    q.t = 2; q.lv = 1; q.var = (uint8_t)rnd(250); q.age = 0; q.pw = q.wt = true; cityBuild(c.x, c.y); built++; }
  if (noPw && !plants.size()) { cityMsg = "الناس يبون يسكنون… بس ما فيه كهرباء. حط محطة كهرباء"; cityMsgT = 5; }
  else if (noWt && !towers.size()) { cityMsg = "ما فيه ماء: حط برج ماء قريب من المناطق"; cityMsgT = 5; }
  for (int k = 0; k < 3; k++) { const int x = rnd(cityN), z = rnd(cityN); CityTile& q = cityT[(size_t)z * cityN + x]; if (q.t != 2 || q.lv >= 3 || !q.pw || !q.wt || q.age < 25u * q.lv) continue;
    int near = 0; for (int dz = -6; dz <= 6; dz++) for (int dx = -6; dx <= 6; dx++) { const CityTile* o = ct(x + dx, z + dz); if (o && o->t == 5) near++; }
    const float d = q.z == 1 ? cityDR : q.z == 2 ? cityDC : cityDI; if (d < -20 || (q.lv == 2 && near == 0 && q.z != 3) || (q.lv == 1 && near == 0 && rnd(4))) continue;
    cityClear(x, z, true); q.t = 2; q.lv++; q.age = 0; q.pw = q.wt = true; cityBuild(x, z); }
  // the money: taxes and upkeep, paid a little every day (the month's totals on the bar)
  const double in = cityPop * .9 + cityJobsC * .7 + cityJobsI * .55, out = roads * .25 + plants.size() * 110 + towers.size() * 45 + parks * 12;
  cityMoney += (in - out) / 30; cityMonthIn = in; cityMonthOut = out; cityDay++;
  statMax("cityPopBest", cityPop);
  // the cars: as many as the city can fill
  const int want = std::min(90, cityPop / 6 + (cityJobsC + cityJobsI) / 10);
  std::vector<int> rs; if ((int)cityCars.size() < want) for (int i = 0; i < cityN * cityN; i++) if (cityT[i].t == 1) rs.push_back(i);
  while ((int)cityCars.size() < want && !rs.empty()) { static const uint32_t CC[6] = {0xd8d8d8, 0x2a2a2a, 0xb02020, 0x2050b0, 0xe0c040, 0x407040}; CityCar c; c.a = c.b = rs[rnd((int)rs.size())]; c.t = 1; c.col = CC[rnd(6)]; cityCars.push_back(c); }
  while ((int)cityCars.size() > want) cityCars.pop_back();
}

void Life::cityTick(double dt) {
  if (!cityOn) return;
  // the camera: WASD / arrows pan, Q / E turn, the wheel zooms; it eases to where you want it (smooth, never jumps)
  const Uint8* ks = SDL_GetKeyboardState(nullptr); const double sp = camDistW * 1.1 * dt;
  const double fx = -std::sin(camYawW), fz = -std::cos(camYawW), rx = std::cos(camYawW), rz = -std::sin(camYawW);
  double mx = (ks[SDL_SCANCODE_D] || ks[SDL_SCANCODE_RIGHT] ? 1 : 0) - (ks[SDL_SCANCODE_A] || ks[SDL_SCANCODE_LEFT] ? 1 : 0), mz = (ks[SDL_SCANCODE_W] || ks[SDL_SCANCODE_UP] ? 1 : 0) - (ks[SDL_SCANCODE_S] || ks[SDL_SCANCODE_DOWN] ? 1 : 0);
  if (!chatOpen) { camTXW += (rx * mx + fx * mz) * sp; camTZW += (rz * mx + fz * mz) * sp; if (ks[SDL_SCANCODE_Q]) camYawW += dt * 1.4; if (ks[SDL_SCANCODE_E]) camYawW -= dt * 1.4; }
  camTXW = std::clamp(camTXW, cityOX - 40, cityOX + cityN * 4 + 40); camTZW = std::clamp(camTZW, cityOZ - 40, cityOZ + cityN * 4 + 40);
  const double k = 1 - std::exp(-dt * 8); camTX += (camTXW - camTX) * k; camTZ += (camTZW - camTZ) * k; camYaw += (camYawW - camYaw) * k; camDist += (camDistW - camDist) * k;
  // the cursor's tile
  glm::ivec2 t; if (cityPick(t)) { cityHoverX = t.x; cityHoverZ = t.y; } else cityHoverX = cityHoverZ = -1;
  // the time: 1 day a second at ×1
  if (citySpeed > 0) { citySimT += dt * (citySpeed == 3 ? 4 : citySpeed); while (citySimT >= 1) { citySimT -= 1; citySim(); } }
  // the cars drive on the roads, a tile at a time, turning where they can
  std::uniform_int_distribution<int> R(0, 1 << 20);
  for (auto& c : cityCars) { c.t += (float)dt * (citySpeed ? 2.2f : 0); if (c.t < 1) continue; c.t -= 1; const int ax = c.b % cityN, az = c.b / cityN; int opts[4], n = 0;
    const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; for (auto& d : nb) { const int nx = ax + d[0], nz = az + d[1]; if (cityRoad(nx, nz) && nz * cityN + nx != c.a) opts[n++] = nz * cityN + nx; }
    c.a = c.b; if (n) c.b = opts[R(rng_) % n]; else if (cityRoad(c.a % cityN, c.a / cityN)) c.b = c.a; }
  cityMsgT = std::max(0.f, cityMsgT - (float)dt);
}

bool Life::cityCam(glm::dvec3& eye, glm::vec3& fwd) const {
  if (!cityOn) return false; const double pitch = -.62 - std::clamp((camDist - 20) / 240, 0.0, 1.0) * .5;   // closer: lower and more along the street; further: more from above
  const glm::dvec3 tgt(camTX, cityGC * C, camTZ), dir(-std::sin(camYaw) * std::cos(pitch), std::sin(pitch), -std::cos(camYaw) * std::cos(pitch));
  eye = tgt - dir * camDist; fwd = glm::vec3(dir); return true; }
bool Life::cityPick(glm::ivec2& t) const {   // the tile under the mouse: the ray from the eye through the cursor, down to the ground
  glm::dvec3 eye; glm::vec3 f; if (!cityCam(eye, f)) return false; const ImVec2 m = ImGui::GetIO().MousePos; if (m.x < 0 || cityScreen.x < 2) return false;
  const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0))), u = glm::cross(r, f); const float th = std::tan(glm::radians(cityFov) / 2), asp = cityScreen.x / cityScreen.y;
  const float nx = (2 * m.x / cityScreen.x - 1) * th * asp, ny = (1 - 2 * m.y / cityScreen.y) * th; const glm::dvec3 d = glm::normalize(glm::dvec3(f + r * nx + u * ny)); if (d.y > -1e-3) return false;
  const double s = (cityGC * C - eye.y) / d.y; const glm::dvec3 p = eye + d * s; t = {(int)std::floor((p.x - cityOX) / 4), (int)std::floor((p.z - cityOZ) / 4)};
  return t.x >= 0 && t.y >= 0 && t.x < cityN && t.y < cityN; }

// a tool on a line (roads: straight along the longer side, then the other) or an area (zones, bulldozer), or one place (services)
void Life::cityApply(int x0, int z0, int x1, int z1) {
  const int tool = cityTool; auto note = [&](const std::string& m) { cityMsg = m; cityMsgT = 3.5f; };
  if (tool == 1) { std::vector<glm::ivec2> path; const bool xf = std::abs(x1 - x0) >= std::abs(z1 - z0);
    if (xf) { for (int x = x0; x != x1 + (x1 >= x0 ? 1 : -1); x += x1 >= x0 ? 1 : -1) path.push_back({x, z0}); for (int z = z0; z != z1 + (z1 >= z0 ? 1 : -1); z += z1 >= z0 ? 1 : -1) path.push_back({x1, z}); }
    else { for (int z = z0; z != z1 + (z1 >= z0 ? 1 : -1); z += z1 >= z0 ? 1 : -1) path.push_back({x0, z}); for (int x = x0; x != x1 + (x1 >= x0 ? 1 : -1); x += x1 >= x0 ? 1 : -1) path.push_back({x, z1}); }
    int n = 0; for (auto& p : path) { CityTile* q = ct(p.x, p.y); if (!q || q->t == 1) continue; if (q->t >= 3) continue; if (cityMoney < CTOOL[1].cost) { note("ما عندك فلوس كافية"); break; }
      if (q->t == 2) cityClear(p.x, p.y, false); q->t = 1; q->z = 0; citySlab(p.x, p.y, 164); cityMoney -= CTOOL[1].cost; n++; }
    if (n) sound("place", nullptr, .5f, .8f); return; }
  const int ax = std::min(x0, x1), bx = std::max(x0, x1), az = std::min(z0, z1), bz = std::max(z0, z1);
  if (tool >= 2 && tool <= 4) { for (int z = az; z <= bz; z++) for (int x = ax; x <= bx; x++) { CityTile* q = ct(x, z); if (!q || q->t == 1 || q->t >= 3) continue;
      bool near = false; for (int d = 1; d <= 3 && !near; d++) near = cityRoad(x - d, z) || cityRoad(x + d, z) || cityRoad(x, z - d) || cityRoad(x, z + d); if (!near) continue;
      if (q->z != tool - 1 && q->t == 2) cityClear(x, z, false); q->z = (uint8_t)(tool - 1); } return; }
  if (tool == 5) { for (int z = az; z <= bz; z++) for (int x = ax; x <= bx; x++) { CityTile* q = ct(x, z); if (!q || (!q->t && !q->z)) continue; const int t0 = q->t;
      if (t0 == 3 || t0 == 6) { for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { CityTile* o = ct(x + dx, z + dz); if (o && (o->t == 3 || o->t == 6)) { cityClear(x + dx, z + dz, false); } } continue; }
      cityClear(x, z, false); if (t0 == 1) citySlab(x, z, 0); } sound("hit", nullptr, .5f, .7f); return; }
  if (tool >= 6) { const int w = tool == 6 ? 2 : 1; const int cost = CTOOL[tool].cost; if (cityMoney < cost) { note("ما عندك فلوس كافية"); return; }
    for (int dz = 0; dz < w; dz++) for (int dx = 0; dx < w; dx++) { const CityTile* q = ct(x1 + dx, z1 + dz); if (!q || q->t != 0) { note("المكان مو فاضي"); return; } }
    for (int dz = 0; dz < w; dz++) for (int dx = 0; dx < w; dx++) { CityTile* q = ct(x1 + dx, z1 + dz); q->z = 0; q->t = (dx || dz) ? 6 : (uint8_t)(tool == 6 ? 3 : tool == 7 ? 4 : 5); }
    cityMoney -= cost; cityBuild(x1, z1); sound("place", nullptr, .6f, .7f); }
}

void Life::cityMouse(int button, bool down) {
  if (button == 3 || button == 2) { cityRot = down; return; }   // the right (or middle) button turns the view
  if (button != 1) return; const ImVec2 m = ImGui::GetIO().MousePos;
  if (down) { for (auto& b : cityBtns) if (m.x >= b.a.x && m.x < b.b.x && m.y >= b.a.y && m.y < b.b.y) {   // the bar's buttons
        if (b.act < 100) cityTool = b.act; else citySpeed = b.act - 100; sound("radio", nullptr, .3f, 2.f); return; }
    if (cityTool && cityHoverX >= 0) { cityDrag = true; cityDragX = cityHoverX; cityDragZ = cityHoverZ; if (cityTool >= 6) { cityApply(cityHoverX, cityHoverZ, cityHoverX, cityHoverZ); cityDrag = false; } } }
  else if (cityDrag) { cityDrag = false; if (cityHoverX >= 0) cityApply(cityDragX, cityDragZ, cityHoverX, cityHoverZ); }
}
void Life::cityMotion(float dx) { if (cityRot) camYawW -= dx * .006; }
void Life::cityWheel(float dy) { camDistW = std::clamp(camDistW * std::pow(.86, dy), 14.0, 320.0); }
bool Life::cityKey(int sym) {
  if (sym >= SDLK_1 && sym <= SDLK_8) { cityTool = sym - SDLK_0; return true; }
  if (sym == SDLK_SPACE) { citySpeed = citySpeed ? 0 : 1; return true; }
  if (sym == SDLK_ESCAPE && (cityTool || cityDrag)) { cityTool = 0; cityDrag = false; return true; }
  return false; }

void Life::cityDraw(CpuPart& cp) {
  if (!cityOn) return; const float gy = (float)(cityGC * C);
  auto at = [&](double x, double y, double z) { return relA(glm::dvec3(x, y, z)); };
  // the zones (pastel squares on the empty zoned tiles), near the camera
  const int cx = (int)((camTX - cityOX) / 4), cz = (int)((camTZ - cityOZ) / 4), rr = (int)std::clamp(camDist / 2.5, 20.0, 70.0);
  for (int z = std::max(0, cz - rr); z < std::min(cityN, cz + rr); z++) for (int x = std::max(0, cx - rr); x < std::min(cityN, cx + rr); x++) { const CityTile& q = cityT[(size_t)z * cityN + x];
    if (q.t == 0 && q.z) cbox(cp, at(cityOX + x * 4 + 2, gy + .03, cityOZ + z * 4 + 2), {3.5f, .04f, 3.5f}, ZCOL[q.z], glm::mat4(1));
    if (q.t == 1) { const bool ew = cityRoad(x - 1, z) || cityRoad(x + 1, z), ns = cityRoad(x, z - 1) || cityRoad(x, z + 1);   // the white dashes in the middle of the road
      if (ew && !ns) for (int k = 0; k < 2; k++) cbox(cp, at(cityOX + x * 4 + .6 + k * 2, gy + .21, cityOZ + z * 4 + 2), {.9f, .02f, .12f}, 0xf0f0f0, glm::mat4(1));
      if (ns && !ew) for (int k = 0; k < 2; k++) cbox(cp, at(cityOX + x * 4 + 2, gy + .21, cityOZ + z * 4 + .6 + k * 2), {.12f, .02f, .9f}, 0xf0f0f0, glm::mat4(1)); }
    if (q.t == 2 && q.z == 3 && citySpeed) { const float tt = (float)SDL_GetTicks() / 1000.f; for (int k = 0; k < 3; k++) { const float f = std::fmod(tt * .4f + k / 3.f + (x * 7 + z) * .13f, 1.f);   // smoke
        const int hc = (q.lv == 1 ? 3 : q.lv == 2 ? 4 : 5) + 4 + q.lv * 2; cbox(cp, at(cityOX + x * 4 + 1.5, gy + hc + f * 6, cityOZ + z * 4 + 1.5), glm::vec3(.5f + f * 1.2f), 0xb8b4ac, glm::mat4(1)); } } }
  // the cars: on the right side of the road, turning smoothly from tile to tile
  for (const auto& c : cityCars) { const glm::dvec2 a((c.a % cityN) * 4 + 2, (c.a / cityN) * 4 + 2), b((c.b % cityN) * 4 + 2, (c.b / cityN) * 4 + 2); glm::dvec2 d = b - a; const double L = glm::length(d); if (L < .1) d = {1, 0}; else d /= L;
    const glm::dvec2 p = a + (b - a) * (double)c.t + glm::dvec2(-d.y, d.x) * 0.85; const float yaw = (float)std::atan2(-d.x, -d.y);
    const glm::mat4 M = glm::translate(glm::mat4(1), at(cityOX + p.x, gy + .2, cityOZ + p.y)) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0));
    cbox(cp, {0, .35f, 0}, {.8f, .45f, 1.7f}, c.col, M); cbox(cp, {0, .7f, .1f}, {.7f, .3f, .9f}, 0x1a2a3a, M); }
  // the cursor: the tile, the drag, the service's size
  if (cityHoverX >= 0) { const int tool = cityTool; int x0 = cityHoverX, z0 = cityHoverZ, x1 = x0, z1 = z0; if (cityDrag && tool < 6) { x0 = std::min(cityDragX, cityHoverX); x1 = std::max(cityDragX, cityHoverX); z0 = std::min(cityDragZ, cityHoverZ); z1 = std::max(cityDragZ, cityHoverZ); }
    if (tool == 6) { x1 = x0 + 1; z1 = z0 + 1; }
    const uint32_t col = tool == 5 ? 0xe04040 : tool >= 2 && tool <= 4 ? ZCOL[tool - 1] : tool == 1 ? 0x9aa0a6 : 0xffffff;
    if (cityDrag && tool == 1) { const bool xf = std::abs(cityHoverX - cityDragX) >= std::abs(cityHoverZ - cityDragZ);   // the road's L
      auto seg = [&](int ax, int az, int bx, int bz) { const double X0 = cityOX + std::min(ax, bx) * 4, X1 = cityOX + (std::max(ax, bx) + 1) * 4, Z0 = cityOZ + std::min(az, bz) * 4, Z1 = cityOZ + (std::max(az, bz) + 1) * 4;
        cbox(cp, at((X0 + X1) / 2, gy + .25, (Z0 + Z1) / 2), {(float)(X1 - X0) - .2f, .06f, (float)(Z1 - Z0) - .2f}, 0x6a7078, glm::mat4(1)); };
      if (xf) { seg(cityDragX, cityDragZ, cityHoverX, cityDragZ); seg(cityHoverX, cityDragZ, cityHoverX, cityHoverZ); } else { seg(cityDragX, cityDragZ, cityDragX, cityHoverZ); seg(cityDragX, cityHoverZ, cityHoverX, cityHoverZ); } }
    else { const double X0 = cityOX + x0 * 4, X1 = cityOX + (x1 + 1) * 4, Z0 = cityOZ + z0 * 4, Z1 = cityOZ + (z1 + 1) * 4, w = .15;
      cbox(cp, at((X0 + X1) / 2, gy + .3, Z0), {(float)(X1 - X0), .08f, (float)w}, col, glm::mat4(1)); cbox(cp, at((X0 + X1) / 2, gy + .3, Z1), {(float)(X1 - X0), .08f, (float)w}, col, glm::mat4(1));
      cbox(cp, at(X0, gy + .3, (Z0 + Z1) / 2), {(float)w, .08f, (float)(Z1 - Z0)}, col, glm::mat4(1)); cbox(cp, at(X1, gy + .3, (Z0 + Z1) / 2), {(float)w, .08f, (float)(Z1 - Z0)}, col, glm::mat4(1)); } }
}

void Life::cityHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj) {
  if (!cityOn) return; cityScreen = S; ImFont* bf = bodyFont(); cityBtns.clear();
  auto text = [&](const std::string& s0, float sz, ImVec2 a, ImU32 col, float align = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); a.x -= ts.x * align; dl->AddText(bf, sz, a, col, s.c_str()); return ts; };
  auto num = [](double v) { char b[32]; std::snprintf(b, sizeof b, "%.0f", v); std::string s = b; for (int i = (int)s.size() - 3; i > (s[0] == '-' ? 1 : 0); i -= 3) s.insert((size_t)i, ","); return s; };
  // the problems over the buildings: no power (yellow), no water (blue)
  for (int z = 0; z < cityN; z++) for (int x = 0; x < cityN; x++) { const CityTile& q = cityT[(size_t)z * cityN + x]; if (q.t != 2 || (q.pw && q.wt)) continue; ImVec2 sp;
    if (!proj(cityPos(x + .5, z + .5) + glm::dvec3(0, 4 + q.lv * 4, 0), sp)) continue; const float r = 9 * K;
    if (!q.pw) { dl->AddCircleFilled(sp, r, IM_COL32(240, 200, 40, 235)); text("ك", 12 * K, {sp.x, sp.y - 8 * K}, IM_COL32(40, 30, 0, 255), .5f); sp.x += 2.2f * r; }
    if (!q.wt) { dl->AddCircleFilled(sp, r, IM_COL32(60, 140, 240, 235)); text("م", 12 * K, {sp.x, sp.y - 8 * K}, IM_COL32(255, 255, 255, 255), .5f); } }
  // the top bar: money, people, jobs, the date, the speed, the demand (R C I)
  const float bh = 46 * K, w = std::min(S.x - 40 * K, 980 * K), x0 = S.x / 2 - w / 2, x1 = x0 + w; dl->AddRectFilled({x0, 10 * K}, {x1, 10 * K + bh}, IM_COL32(16, 20, 26, 225), 8 * K);
  const double bal = cityMonthIn - cityMonthOut; const int yr = 1 + (int)(cityDay / 360), mo = 1 + (int)std::fmod(cityDay / 30, 12), dd = 1 + (int)std::fmod(cityDay, 30);
  float x = x1 - 16 * K; auto item = [&](const std::string& t, ImU32 c) { const ImVec2 ts = text(t, 16 * K, {x, 10 * K + 13 * K}, c, 1); x -= ts.x + 26 * K; };
  item("الفلوس " + num(cityMoney), cityMoney < 0 ? IM_COL32(255, 110, 100, 255) : IM_COL32(150, 230, 140, 255));
  item((bal >= 0 ? "+" : "") + num(bal) + " بالشهر", bal >= 0 ? IM_COL32(150, 230, 140, 255) : IM_COL32(255, 130, 110, 255));
  item("السكان " + num(cityPop), IM_COL32(255, 255, 255, 255)); item("وظايف " + num(cityJobsC + cityJobsI), IM_COL32(210, 210, 210, 255));
  { char d[48]; std::snprintf(d, sizeof d, "%d/%02d/%02d", yr, mo, dd); dl->AddText(bf, 15 * K, {x0 + 160 * K, 10 * K + 14 * K}, IM_COL32(200, 200, 200, 255), d); }
  { static const char* SP[4] = {"||", ">", ">>", ">>>"}; for (int i = 0; i < 4; i++) { const ImVec2 a(x0 + 10 * K + i * 36 * K, 10 * K + 8 * K), b(a.x + 32 * K, a.y + 30 * K);   // the speed
      dl->AddRectFilled(a, b, citySpeed == i ? IM_COL32(255, 207, 74, 255) : IM_COL32(60, 66, 74, 255), 5 * K); const ImVec2 ts = bf->CalcTextSizeA(14 * K, FLT_MAX, 0, SP[i]);
      dl->AddText(bf, 14 * K, {(a.x + b.x - ts.x) / 2, a.y + 7 * K}, citySpeed == i ? IM_COL32(20, 20, 20, 255) : IM_COL32(230, 230, 230, 255), SP[i]); cityBtns.push_back({a, b, 100 + i}); } }
  { const float by = 10 * K + bh + 8 * K; const float dv[3] = {cityDR, cityDC, cityDI}; const char* nm[3] = {"س", "ت", "ص"};   // the demand bars, like Cities: Skylines' R C I
    dl->AddRectFilled({x0, by}, {x0 + 110 * K, by + 64 * K}, IM_COL32(16, 20, 26, 210), 6 * K);
    for (int i = 0; i < 3; i++) { const float cx2 = x0 + 22 * K + i * 34 * K, mid = by + 30 * K, h = dv[i] / 100 * 24 * K; const uint32_t c = ZCOL[i + 1];
      dl->AddRectFilled({cx2 - 8 * K, std::min(mid, mid - h)}, {cx2 + 8 * K, std::max(mid, mid - h)}, IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255)); dl->AddLine({cx2 - 11 * K, mid}, {cx2 + 11 * K, mid}, IM_COL32(200, 200, 200, 120));
      text(nm[i], 12 * K, {cx2, by + 46 * K}, IM_COL32(220, 220, 220, 255), .5f); } }
  // the tools at the bottom
  { const int n = 9; const float tw = std::min(118 * K, (S.x - 40 * K) / n), th = 54 * K, tx0 = S.x / 2 - tw * n / 2, ty = S.y - th - 14 * K;
    dl->AddRectFilled({tx0 - 8 * K, ty - 8 * K}, {tx0 + tw * n + 8 * K, ty + th + 8 * K}, IM_COL32(16, 20, 26, 225), 8 * K);
    for (int i = 0; i < n; i++) { const int tool = n - 1 - i; const ImVec2 a(tx0 + i * tw + 3 * K, ty), b(a.x + tw - 6 * K, ty + th); const bool on = cityTool == tool;   // right to left: تصفح first
      const uint32_t zc = tool >= 2 && tool <= 4 ? ZCOL[tool - 1] : tool == 5 ? 0xd04040 : 0x5a646e; dl->AddRectFilled(a, b, on ? IM_COL32(255, 207, 74, 255) : IM_COL32(44, 50, 58, 255), 6 * K);
      dl->AddRectFilled({a.x, b.y - 5 * K}, {b.x, b.y}, IM_COL32((zc >> 16) & 255, (zc >> 8) & 255, zc & 255, 255), 2 * K);
      text(CTOOL[tool].n, 14 * K, {(a.x + b.x) / 2, a.y + 8 * K}, on ? IM_COL32(20, 20, 20, 255) : IM_COL32(240, 240, 240, 255), .5f);
      if (CTOOL[tool].cost) text(num(CTOOL[tool].cost), 11 * K, {(a.x + b.x) / 2, a.y + 30 * K}, on ? IM_COL32(60, 50, 10, 255) : IM_COL32(170, 200, 160, 255), .5f);
      if (tool) { char kb[4]; std::snprintf(kb, sizeof kb, "%d", tool); dl->AddText(bf, 10 * K, {a.x + 4 * K, a.y + 3 * K}, IM_COL32(150, 150, 150, 200), kb); }
      cityBtns.push_back({a, b, tool}); }
    std::string hint = cityTool ? CTOOL[cityTool].hint : "حرّك بـ WASD · لف بـ Q و E أو بالزر اليمين · قرّب بالعجلة";
    if (cityHoverX >= 0 && !cityTool) { const CityTile& q = cityT[(size_t)cityHoverZ * cityN + cityHoverX]; if (q.t == 2) { static const char* ZN[4] = {"", "سكني", "تجاري", "صناعي"};
        hint = std::string(ZN[q.z]) + " · المستوى " + std::to_string(q.lv) + (q.z == 1 ? " · " + std::to_string(POP[q.lv]) + " ساكن" : " · " + std::to_string(JOB[q.lv]) + " وظيفة") + (q.pw ? "" : " · بدون كهرباء") + (q.wt ? "" : " · بدون ماء"); } }
    text(hint, 14 * K, {S.x / 2, ty - 34 * K}, IM_COL32(230, 230, 230, 230), .5f); }
  if (cityMsgT > 0) { const float a = std::min(1.f, cityMsgT); const ImVec2 ts = bf->CalcTextSizeA(17 * K, FLT_MAX, 0, pge::visualText(cityMsg).c_str()); const float y = 10 * K + bh + 16 * K;
    dl->AddRectFilled({S.x / 2 - ts.x / 2 - 14 * K, y}, {S.x / 2 + ts.x / 2 + 14 * K, y + ts.y + 12 * K}, IM_COL32(0, 0, 0, (int)(170 * a)), 6 * K); text(cityMsg, 17 * K, {S.x / 2, y + 6 * K}, IM_COL32(255, 230, 150, (int)(255 * a)), .5f); }
}
}  // namespace blocki
