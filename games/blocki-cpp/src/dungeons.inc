// ---- dungeons (the original's DUNGEONS: 10 places to raid, + the Stargate): data/dungeons.json is baked from its designs
// (tools/gen_dungeons.js). Each stands in the same spot of a world (the original's dgSiteAt), is built into the world the
// first time you come near (its ground dug out, a footing under it, its chests filled once), guarded by its own enemies with a
// boss; kill the boss and it's cleared. The Stargate stands once in every world: four crystals in its bases light it up.
namespace blocki {
struct DgDesign { std::string id, n, d, loot; std::vector<std::pair<std::string, int>> guards; std::string boss;
  std::unordered_map<int64_t, int> a; int x0 = 0, x1 = 0, y0 = 0, y1 = 0, z0 = 0, z1 = 0; std::unordered_map<int64_t, std::pair<int, int>> cols;
  std::vector<glm::ivec3> chests, spots; int W = 1, D = 1; };
std::string g_devDir;   // the player's folder + dev/ (main.cpp sets it)
static std::vector<DgDesign> g_dg; static DgDesign g_sg; static json g_dgLoot; static bool g_dgLoaded = false;
static int64_t dk(int x, int y, int z) { return ((int64_t)(x + 512) << 40) | ((int64_t)(y + 512) << 20) | (int64_t)(z + 512); }
static int64_t ck(int x, int z) { return ((int64_t)(x + 512) << 20) | (int64_t)(z + 512); }
static void dgPrep(DgDesign& d, const json& cells) {
  bool first = true;
  for (auto& c : cells) { const int x = c[0], y = c[1], z = c[2], m = c[3]; d.a[dk(x, y, z)] = m;
    if (first) { d.x0 = d.x1 = x; d.y0 = d.y1 = y; d.z0 = d.z1 = z; first = false; } d.x0 = std::min(d.x0, x); d.x1 = std::max(d.x1, x); d.y0 = std::min(d.y0, y); d.y1 = std::max(d.y1, y); d.z0 = std::min(d.z0, z); d.z1 = std::max(d.z1, z);
    if (m) { auto it = d.cols.find(ck(x, z)); if (it == d.cols.end()) d.cols[ck(x, z)] = {y, y}; else { it->second.first = std::min(it->second.first, y); it->second.second = std::max(it->second.second, y); } }
    if (m == 122) d.chests.push_back({x, y, z}); }
  std::vector<glm::ivec3> inside, all;
  for (auto& [k, m] : d.a) { if (m <= 0 || m == 122) continue; const int x = (int)(k >> 40) - 512, y = (int)((k >> 20) & 0xfffff) - 512, z = (int)(k & 0xfffff) - 512;
    auto freeAt = [&](int j) { auto it = d.a.find(dk(x, j, z)); return it == d.a.end() || it->second == 0; };
    if (!freeAt(y + 1) || !freeAt(y + 2)) continue; all.push_back({x, y + 1, z}); for (int j = y + 3; j <= y + 8; j++) { auto it = d.a.find(dk(x, j, z)); if (it != d.a.end() && it->second > 0) { inside.push_back({x, y + 1, z}); break; } } }
  d.spots = inside.size() > 4 ? inside : all; d.W = d.x1 - d.x0 + 1; d.D = d.z1 - d.z0 + 1;
}
static void dgLoad() {
  if (g_dgLoaded) return; g_dgLoaded = true; std::ifstream in(pmsDataDir() + "/dungeons.json"); if (!in) return; json j; try { in >> j; } catch (...) { return; }
  for (auto& o : j["dungeons"]) { DgDesign d; d.id = o["id"]; d.n = o["n"]; d.d = o["d"]; d.loot = o["loot"]; d.boss = o["boss"]; for (auto& g : o["guards"]) d.guards.push_back({g[0].get<std::string>(), g[1].get<int>()}); dgPrep(d, o["cells"]); g_dg.push_back(std::move(d)); }
  g_dgLoot = j["loot"]; g_sg.id = "stargate"; g_sg.n = "البوابة النجمية"; dgPrep(g_sg, j["stargate"]);
  // the developer's own versions (the studio): dev/dungeons/<id>.txt, one cell a line "x y z m"
  auto over = [&](DgDesign& d) { std::ifstream f(g_devDir + "dungeons/" + d.id + ".txt"); if (!f) return; json cells = json::array(); int x, y, z, m; while (f >> x >> y >> z >> m) cells.push_back({x, y, z, m}); if (cells.empty()) return;
    const std::string id = d.id, n = d.n, ds = d.d, loot = d.loot, boss = d.boss; auto guards = d.guards; d = DgDesign(); d.id = id; d.n = n; d.d = ds; d.loot = loot; d.boss = boss; d.guards = guards; dgPrep(d, cells); };
  for (auto& d : g_dg) over(d); over(g_sg);
}
void Life::dgReload() { vehOvReset(); g_dg.clear(); g_sg = DgDesign(); g_dgLoaded = false; dgCache_.clear(); dgLoad(); }
// the studio: a design built in a flat world around o (1 m cells), and read back from it
static DgDesign* dgById(const std::string& id) { dgLoad(); if (id == "stargate") return &g_sg; for (auto& d : g_dg) if (d.id == id) return &d; return nullptr; }
int Life::dgStudioPlace(const std::string& id, const glm::ivec3& o) { DgDesign* d = dgById(id); if (!d) return 0; int n = 0;
  for (auto& [k, m] : d->a) { if (m <= 0) continue; const int x = (int)(k >> 40) - 512, y = (int)((k >> 20) & 0xfffff) - 512, z = (int)(k & 0xfffff) - 512; n += W.place(o.x + (x - d->x0) * 5, o.y + (y - d->y0) * 5, o.z + (z - d->z0) * 5, 5, m, 5, 0); }
  return n; }
int Life::dgStudioSave(const std::string& id, const glm::ivec3& o) {
  std::vector<glm::ivec4> cells; for (const Chunk* c : W.loaded()) for (size_t i = 1; i < c->b.size(); i++) { const Block& b = c->b[i]; if (b.s <= 0 || b.m <= 0 || b.hid) continue;
      const int dx = b.x - o.x, dy = b.y - o.y, dz = b.z - o.z; if (dx < -20 || dz < -20 || dx > 600 || dz > 600 || dy < 0 || dy > 400) continue;
      for (int yy = 0; yy < std::max(1, b.sy / 5); yy++) for (int zz = 0; zz < std::max(1, b.s / 5); zz++) for (int xx = 0; xx < std::max(1, b.s / 5); xx++) cells.push_back({(int)std::floor(dx / 5.0) + xx, (int)std::floor(dy / 5.0) + yy, (int)std::floor(dz / 5.0) + zz, b.m}); }
  if (cells.empty()) return 0; std::error_code ec; std::filesystem::create_directories(g_devDir + "dungeons", ec); std::ofstream f(g_devDir + "dungeons/" + id + ".txt");
  for (auto& c : cells) f << c.x << ' ' << c.y << ' ' << c.z << ' ' << c.w << '\n'; f.close(); dgReload(); return (int)cells.size(); }
bool Life::dgStudioReset(const std::string& id) { std::error_code ec; const bool r = std::filesystem::remove(g_devDir + "dungeons/" + id + ".txt", ec); dgReload(); return r; }
struct Mulb { uint32_t a; double operator()() { a += 0x6D2B79F5u; uint32_t t = (a ^ (a >> 15)) * (1u | a); t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t; return (double)(t ^ (t >> 14)) / 4294967296.0; } };
static const int DG_RATE[10][3] = {{36, 12, 70}, {44, 14, 70}, {40, 12, 70}, {32, 10, 75}, {36, 12, 70}, {32, 10, 75}, {48, 16, 65}, {44, 14, 65}, {40, 12, 70}, {56, 18, 60}};
static int dgRateIx(const std::string& id) { static const char* I[10] = {"tower", "keep", "temple", "crypt", "camp", "mine", "spire", "ice", "ruin", "lab"}; for (int i = 0; i < 10; i++) if (id == I[i]) return i; return 0; }
bool Life::dgWorldOk() const { const WorldCfg& c = W.world().cfg(); return (c.genv == 5 || c.genv == G_FLAT1 || c.genv == G_DRAGON) && c.earthN == 0 && !zr && !cityOn; }
// the Stargate's spot: one per world, from the seed (the original's portalSite)
bool Life::sgSite(DgSite& s) {
  // the Stargate that matters now: the nearest one, the world's own or one you built
  dgLoad(); if (g_sg.a.empty() || zr || cityOn) return false; const WorldCfg& c = W.world().cfg(); bool have = false; double bd = 1e18;
  if ((c.genv == 5 || c.genv == G_FLAT1 || c.genv == G_DRAGON) && c.earthN == 0) { const World::Portal& ps = W.world().portalSite();
    if (ps.ok) { s.t = -1; s.key = "stargate"; s.x = ps.x; s.z = ps.z; s.y = (int)std::lround(ps.y); s.rad = std::max(g_sg.W, g_sg.D) / 2.0 + 4; s.sg = true; s.ret = ps.ret;
      s.ox = (int)std::lround(ps.x / C) - 40 - g_sg.x0 * 5; s.oz = (int)std::lround(ps.z / C) - 40 - g_sg.z0 * 5; have = true; bd = std::hypot(ps.x - io_.pos.x, ps.z - io_.pos.z); } }
  for (const glm::ivec3& o : sgBuilt_) { const double x = (o.x + (g_sg.x0 + g_sg.x1 + 1) * 2.5) * C, z = (o.z + (g_sg.z0 + g_sg.z1 + 1) * 2.5) * C, d2 = std::hypot(x - io_.pos.x, z - io_.pos.z);
    if (d2 < bd) { bd = d2; have = true; s.t = -1; s.key = "sgb@" + std::to_string(o.x) + "," + std::to_string(o.y) + "," + std::to_string(o.z); s.x = x; s.z = z; s.y = o.y; s.rad = std::max(g_sg.W, g_sg.D) / 2.0 + 4; s.sg = true; s.ret = false; s.ox = o.x; s.oz = o.z; dgBuilt_.insert(s.key); } }
  return have;
}
// a Stargate you build yourself (the original's pScanAround / pDetect): its frame, its four crystal bases and its glass, the way
// the world's own stands; after each portal block you place, the bases around you are checked against the whole design
static bool sgFrameM(int m) { for (auto& [k, v] : g_sg.a) if (v == m && v != 697 && v != 261) return true; return false; }
bool Life::sgDetect(const Block& sock, glm::ivec3& org, int& miss) {
  miss = 1 << 30; for (auto& [k, v] : g_sg.a) { if (v != 697) continue; const int i = (int)(k >> 40) - 512, j = (int)((k >> 20) & 0xfffff) - 512, kk = (int)(k & 0xfffff) - 512;
    const glm::ivec3 o(sock.x - i * 5, sock.y - j * 5, sock.z - kk * 5); int ms = 0;
    for (auto& [k2, v2] : g_sg.a) { const int i2 = (int)(k2 >> 40) - 512, j2 = (int)((k2 >> 20) & 0xfffff) - 512, kk2 = (int)(k2 & 0xfffff) - 512; const Block* b = W.blockAt(o.x + i2 * 5 + 2, o.y + j2 * 5 + 2, o.z + kk2 * 5 + 2); const int m = b ? b->m : 0;
      const bool ok = v2 == 697 ? (m == 697 || m == 698) : v2 == 261 ? (m == 0 || m == 261) : sgFrameM(m); if (!ok && ++ms > miss) break; }
    if (ms < miss) { miss = ms; org = o; } }
  return miss < (1 << 30); }
bool Life::sgScanNear(glm::ivec3& org, int& miss) {
  bool any = false; miss = 1 << 30; const int cx = (int)std::floor(io_.pos.x / C), cy = (int)std::floor(io_.pos.y / C), cz = (int)std::floor(io_.pos.z / C); DgSite gen; const bool hasGen = sgSite(gen) && gen.key == "stargate";
  for (const Chunk* c : W.loaded()) { if (c->x0 + CS < cx - 85 || c->x0 > cx + 85 || c->z0 + CS < cz - 85 || c->z0 > cz + 85) continue;
    for (size_t i = 1; i < c->b.size(); i++) { const Block& b = c->b[i]; if (b.s <= 0 || (b.m != 697 && b.m != 698) || std::abs(b.y - cy) > 30 || std::abs(b.x - cx) > 85 || std::abs(b.z - cz) > 85) continue;
      if (hasGen && std::fabs((b.x + 2.5) * C - gen.x) < 32 && std::fabs((b.z + 2.5) * C - gen.z) < 32) continue;
      glm::ivec3 o; int ms; if (sgDetect(b, o, ms) && ms < miss) { miss = ms; org = o; any = true; } } }
  return any; }
int Life::sgBuildTest(int skip) {   // tests: the whole design built 40 m ahead (leaving out `skip` frame blocks), then the check a placement makes
  dgLoad(); const glm::ivec3 o((int)std::floor(io_.pos.x / C / 5) * 5 + 30, (int)std::floor(io_.pos.y / C) + 10, (int)std::floor(io_.pos.z / C / 5) * 5 - 40); int n = 0, fm = 0;
  for (auto& [k, v] : g_sg.a) { if (v == 261) continue; if (v != 697 && skip > 0) { skip--; continue; } const int i = (int)(k >> 40) - 512, j = (int)((k >> 20) & 0xfffff) - 512, kk = (int)(k & 0xfffff) - 512; n += W.place(o.x + i * 5, o.y + j * 5, o.z + kk * 5, 5, v, 5, 0); if (v != 697) fm = v; }
  onPlaced(fm); return n; }
bool Life::sgRegister(const glm::ivec3& org) { for (auto& o : sgBuilt_) if (o == org) return false; sgBuilt_.push_back(org); return true; }
void Life::onPlaced(int m) {
  if (m >= 51 && m <= 54 && aimOk) { for (int dz = -10; dz <= 10; dz++) for (int dx = -10; dx <= 10; dx++) for (int dy = -10; dy <= 2; dy++) { const Block* a = W.blockAt(aimCell.x + dx, aimCell.y + dy, aimCell.z + dz); if (!a || !(a->m >= 51 && a->m <= 54)) continue;
        for (int sgn = -1; sgn <= 1; sgn += 2) { const Block* q = W.blockAt(a->x + ((a->r & 1) ? 0 : sgn * a->s), a->y, a->z + ((a->r & 1) ? sgn * a->s : 0)); if (q && doorPair(*a, *q)) { P.say("صار بابًا مزدوجًا"); return; } } } return; }
  dgLoad(); if (g_sg.a.empty() || !(m == 697 || m == 261 || sgFrameM(m))) return; glm::ivec3 o; int miss;
  if (!sgScanNear(o, miss)) return;
  if (miss == 0 && sgRegister(o)) P.say("شكل البوابة النجمية صحيح! حط «بلورة البوابة» في القواعد عشان تشتغل");
  else if (miss > 0 && miss <= 12 && m != 261) P.say("البوابة باقي لها " + std::to_string(miss) + " بلوك");
}
bool Life::dgSiteAt(int t, int rx, int rz, DgSite& s) {
  const int64_t key = ((int64_t)t << 40) ^ ((int64_t)(rx + 100000) << 20) ^ (int64_t)(rz + 100000); auto it = dgCache_.find(key); if (it != dgCache_.end()) { if (!it->second.ok) return false; s = it->second.s; return true; }
  DgCacheE e; dgCache_[key] = e; const DgDesign& P = g_dg[t]; const int* R = DG_RATE[dgRateIx(P.id)]; const WorldCfg& c = W.world().cfg();
  Mulb r{(uint32_t)c.seed ^ (0x9e3779b1u * (uint32_t)(t + 1)) ^ (0x85ebca6bu * (uint32_t)rx) ^ (0xc2b2ae35u * (uint32_t)rz)};
  if (r() * 100 >= R[2]) return false; const int span = std::max(1, R[0] - R[1]), cx = rx * R[0] + (int)(r() * span), cz = rz * R[0] + (int)(r() * span);
  const double x = cx * 16 + 8, z = cz * 16 + 8, rad = std::max(P.W, P.D) / 2.0 + 4;
  if (x < rad + 40 || z < rad + 40 || x > c.wsz - rad - 40 || z > c.wsz - rad - 40) return false; if (std::hypot(x - c.spx, z - c.spz) < 110) return false;
  DgSite g; if (sgSite(g) && std::hypot(x - g.x, z - g.z) < rad + 60) return false;
  int y = 125; if (c.genv != G_FLAT1) { double lo = 1e9, hi = -1e9, sum = 0; int k = 0; for (double ox = -rad; ox <= rad; ox += rad / 2) for (double oz = -rad; oz <= rad; oz += rad / 2) { const double h = W.world().terrainH((int)std::floor((x + ox) / C), (int)std::floor((z + oz) / C)); sum += h; k++; lo = std::min(lo, h); hi = std::max(hi, h); }
    if (lo < WATER + .4 || hi - lo > 3.5) return false; y = (int)std::lround(sum / k / C / 5) * 5; }
  int cl = 0, chh = 0; if (!P.chests.empty()) { cl = chh = P.chests[0].y; for (auto& q : P.chests) { cl = std::min(cl, q.y); chh = std::max(chh, q.y); } }
  const int yLo = std::max((int)std::ceil((WATER + 1) / C / 5) * 5, -5 * cl), yHi = std::max(yLo, HC - 10 - 5 * chh); y = std::clamp(y, yLo, yHi);
  for (int t2 = 0; t2 < t; t2++) { const int* R2 = DG_RATE[dgRateIx(g_dg[t2].id)]; const int S2 = R2[0] * 16;   // an earlier kind in the same place wins
    for (int ax = (int)std::floor((x - 120) / S2); ax <= (int)std::floor((x + 120) / S2); ax++) for (int az = (int)std::floor((z - 120) / S2); az <= (int)std::floor((z + 120) / S2); az++) { DgSite o; if (dgSiteAt(t2, ax, az, o) && std::hypot(o.x - x, o.z - z) < o.rad + rad + 8) return false; } }
  s.t = t; s.key = P.id + "@" + std::to_string(rx) + "," + std::to_string(rz); s.x = x; s.z = z; s.y = y; s.rad = rad; s.sg = false;
  s.ox = (int)std::lround(x / C) - (int)std::lround((P.x0 + P.x1 + 1) / 2.0) * 5; s.oz = (int)std::lround(z / C) - (int)std::lround((P.z0 + P.z1 + 1) / 2.0) * 5;
  dgCache_[key] = {true, s}; return true;
}
std::vector<Life::DgSite> Life::dgSitesNear(double px, double pz, double R) {
  std::vector<DgSite> out; if (!dgWorldOk()) return out; dgLoad();
  if (W.world().cfg().genv != G_DRAGON) for (int t = 0; t < (int)g_dg.size(); t++) { const int S = DG_RATE[dgRateIx(g_dg[t].id)][0] * 16;
    for (int rx = (int)std::floor((px - R - 64) / S); rx <= (int)std::floor((px + R + 64) / S); rx++) for (int rz = (int)std::floor((pz - R - 64) / S); rz <= (int)std::floor((pz + R + 64) / S); rz++) { DgSite s; if (dgSiteAt(t, rx, rz, s) && std::hypot(s.x - px, s.z - pz) < R + s.rad) out.push_back(s); } }
  DgSite g; if (sgSite(g) && std::hypot(g.x - px, g.z - pz) < R + g.rad) out.push_back(g);
  return out;
}
static const DgDesign& dgOf(const Life::DgSite& s) { return s.sg ? g_sg : g_dg[s.t]; }
static bool dgCarve(const DgDesign& P, int i, int j, int k) {
  if (i < P.x0 || i > P.x1 || k < P.z0 || k > P.z1) return false; if (P.a.count(dk(i, j, k))) return true; if (j >= 1) return j <= P.y1 + 1; if (j == 0) return false;
  auto it = P.cols.find(ck(i, k)); return it != P.cols.end() && j > it->second.first && j < it->second.second; }
// building one into the world, a slice at a time: dig, lay the blocks, fill the chests, a footing down to the ground
void Life::dgBuildStep(double budgetMs) {
  Play& P_ = P;
  if (!dgJob_.on) return; const auto t0 = std::chrono::steady_clock::now(); const DgDesign& P = dgOf(dgJob_.s); const DgSite& s = dgJob_.s;
  auto over = [&] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() > budgetMs; };
  while (!over()) {
    if (dgJob_.phase == 0) {   // dig: every 1 m cell the design keeps clear (and its own cells, for what nature put there)
      const int ni = P.x1 - P.x0 + 1, nj = P.y1 - P.y0 + 4, nk = P.z1 - P.z0 + 1; if (dgJob_.i >= ni * nj * nk) { dgJob_.phase = 1; dgJob_.i = 0; continue; }
      const int q = dgJob_.i++, i = P.x0 + q % ni, j = P.y0 - 1 + (q / ni) % nj, k = P.z0 + q / (ni * nj); if (!dgCarve(P, i, j, k)) continue;
      const int x = s.ox + i * 5, y = s.y + j * 5, z = s.oz + k * 5;
      for (int a = 0; a < 5; a++) for (int b = 0; b < 5; b++) for (int c = 0; c < 5; c++) { const int X = x + a, Y = y + b, Z = z + c; if (W.blockAt(X, Y, Z) || W.cGet(X, Y, Z) > 0) W.breakAt(X, Y, Z); } }
    else if (dgJob_.phase == 1) {   // the blocks
      if (dgJob_.i >= (int)dgJob_.order.size()) { dgJob_.phase = 2; dgJob_.i = 0; continue; }
      const glm::ivec4 c = dgJob_.order[dgJob_.i++]; const int x = s.ox + c.x * 5, y = s.y + c.y * 5, z = s.oz + c.z * 5; if (y < CY_MIN || y + 5 > CY_MAX) continue;
      W.place(x, y, z, 5, c.w);
      if (c.w == 122 && !s.sg) {   // a chest: filled once, from its kind's loot (the original's dgLoot)
        const std::string key = std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(z); auto& slots = P_.chests[key]; slots.assign(27, Slot{});
        const json& T = g_dgLoot.contains(P.loot) ? g_dgLoot[P.loot] : json::array(); double tot = 0; for (auto& e : T) tot += e[3].get<double>();
        Mulb r{(uint32_t)(x * 7 + y * 13 + z * 31 + W.world().cfg().seed)}; const int n = 3 + (int)(r() * 3); int si = 0;
        for (int q = 0; q < n && tot > 0; q++) { double w = r() * tot; for (auto& e : T) { w -= e[3].get<double>(); if (w <= 0) { const int lo = e[1], hi = e[2]; if (si < 27) slots[si++] = Slot{e[0].get<int>(), lo + (int)(r() * (hi - lo + 1))}; break; } } } } }
    else if (dgJob_.phase == 2) {   // a footing under the floor, down to the ground
      if (dgJob_.i >= (int)dgJob_.foot.size()) { dgJob_.phase = 3; continue; }
      const glm::ivec3 c = dgJob_.foot[dgJob_.i++]; const int x = s.ox + c.x * 5, z = s.oz + c.z * 5;
      for (int d = 1; d <= 12; d++) { const int y = s.y + (c.y - d) * 5; if (y < 0) break; if (W.blockAt(x + 2, y + 2, z + 2) || W.cGet(x + 2, y + 2, z + 2) > 0) break; W.place(x, y, z, 5, 19); } }
    else {   // done: zombie nests in the building (1-2 hearts), and it's in the save
      if (!s.sg && !P.spots.empty()) { Mulb r{(uint32_t)W.world().cfg().seed ^ (0x2c1b3c6du * (uint32_t)(s.key.size() * 977 + (int)s.x * 31 + (int)s.z * 17))}; const int n = 1 + (r() < .45 ? 1 : 0);
        for (int q = 0; q < n; q++) { const glm::ivec3 sp = P.spots[(size_t)(r() * P.spots.size()) % P.spots.size()]; const int x = s.ox + sp.x * 5, y = s.y + sp.y * 5, z = s.oz + sp.z * 5; if (y >= 0 && y + 5 <= HC && !W.blockAt(x + 2, y + 2, z + 2)) W.place(x, y, z, 5, 711); } }
      dgBuilt_.insert(s.key); dgJob_.on = false; return; } }
}
void Life::dgTick(double dt, const LifeIO& io) {
  Play& P_ = P;
  dgBuildStep(dgJob_.on ? 5 : 0); dgT_ -= dt; if (dgT_ > 0) return; dgT_ = 1.2; if (!dgWorldOk()) return;
  const bool sv = P_.mode == Mode::Survival;
  for (const DgSite& s : dgSitesNear(io.pos.x, io.pos.z, 200)) { const DgDesign& P = dgOf(s); const double dd = std::hypot(s.x - io.pos.x, s.z - io.pos.z);
    // built the first time you come near (its ground loaded)
    if (!dgBuilt_.count(s.key) && !dgJob_.on && dd < s.rad + 90) { bool loaded = true;
      for (double ax : {0.0, 1.0}) for (double az : {0.0, 1.0}) { const int X = s.ox + (int)((ax ? P.x1 + 1 : P.x0) * 5), Z = s.oz + (int)((az ? P.z1 + 1 : P.z0) * 5); if (!W.chunkAt(X, Z)) loaded = false; }
      if (loaded) { dgJob_ = DgJob(); dgJob_.on = true; dgJob_.s = s; for (auto& [k, m] : P.a) if (m > 0) dgJob_.order.push_back({(int)(k >> 40) - 512, (int)((k >> 20) & 0xfffff) - 512, (int)(k & 0xfffff) - 512, s.sg && m == 697 && (dgLit_.count(s.key) || s.ret) ? 698 : m});
        if (s.sg && (s.ret || dgLit_.count(s.key))) dgJob_.order.erase(std::remove_if(dgJob_.order.begin(), dgJob_.order.end(), [](const glm::ivec4& q) { return q.w == 261; }), dgJob_.order.end());
        std::sort(dgJob_.order.begin(), dgJob_.order.end(), [](const glm::ivec4& a, const glm::ivec4& b) { return a.y < b.y; });
        for (auto& [k, v] : P.cols) { const int i = (int)(k >> 20) - 512, kk = (int)(k & 0xfffff) - 512; if (v.first >= 0) dgJob_.foot.push_back({i, v.first, kk}); } } }
    if (s.sg) continue;
    const bool done = dgDone_.count(s.key) > 0;
    if (dd < s.rad + 14 && !dgSeen_.count(s.key)) { dgSeen_.insert(s.key); P_.say(done ? P.n + " · طهّرته من قبل" : P.n + " · " + P.d); sound("trophy", nullptr, .3f, .7f); }
    if (dd > s.rad + 120) dgSeen_.erase(s.key);
    if (!sv || done || dd > s.rad + 70 || !dgBuilt_.count(s.key)) continue;
    // its guards, then the boss near the treasure when you're inside
    int have = 0; bool boss = false; for (auto& m : mobs) if (m.dg == s.key && m.hp > 0) { if (m.dgBoss) boss = true; else have++; }
    int want = 0; for (auto& g : P.guards) want += g.second; std::uniform_real_distribution<double> R(0, 1);
    auto spot = [&](bool nearChest) -> glm::dvec3 { if (P.spots.empty()) return glm::dvec3(1e9); glm::ivec3 q = P.spots[(size_t)(R(rng_) * P.spots.size()) % P.spots.size()];
      if (nearChest && !P.chests.empty()) { const glm::ivec3 c = P.chests[0]; double bd = 1e9; for (auto& p : P.spots) { const double d2 = std::hypot(p.x - c.x, (p.y - c.y) * 2.0, p.z - c.z); if (d2 < bd && d2 > .5) { bd = d2; q = p; } } }
      return glm::dvec3((s.ox + q.x * 5 + 2.5) * C, (s.y + q.y * 5) * C + .05, (s.oz + q.z * 5 + 2.5) * C); };
    if (have < want && !dgFull_.count(s.key)) { for (int tries = 0; tries < 4; tries++) { const auto& g = P.guards[(size_t)tries % P.guards.size()]; const int k = ztKind(g.first); int nk = 0; for (auto& m : mobs) if (m.dg == s.key && !m.dgBoss && m.kind == k) nk++;
        if (nk >= g.second) continue; const glm::dvec3 p = spot(false); if (p.x > 1e8 || std::hypot(p.x - io.pos.x, p.z - io.pos.z) < 9) continue; spawn(k, p); Mob& m = mobs.back(); m.dg = s.key; break; }
      int n2 = 0; for (auto& m : mobs) if (m.dg == s.key && !m.dgBoss && m.hp > 0) n2++; if (n2 >= want) dgFull_.insert(s.key); }
    if (!boss && dd < s.rad + 4) { const glm::dvec3 p = spot(true); if (p.x < 1e8) { spawn(ztKind(P.boss), p); Mob& m = mobs.back(); m.dg = s.key; m.dgBoss = true; m.boss = P.boss == "warlord"; m.hp = m.maxHp = m.maxHp * 2.5f; P_.say("زعيم " + P.n + "!"); sound("groan", &p, 1.f, .6f); } } }
}
void Life::dgKilled(Mob& m) {
  Play& P_ = P;
  if (!m.dgBoss || m.dg.empty() || dgDone_.count(m.dg)) return; dgDone_.insert(m.dg); stat("dgClear"); const std::string id = m.dg.substr(0, m.dg.find('@'));
  for (auto& d : g_dg) if (d.id == id) P_.say("طهّرت " + d.n + "! كنوزه لك"); sound("trophy", nullptr, .7f, 1.f); m.dgBoss = false;
}
// the Stargate's working parts: put a crystal (بلورة البوابة) in each base; all four lit and the glass falls away
bool Life::sgUse(int x, int y, int z) {
  Play& P_ = P;
  const Block* b = W.blockAt(x, y, z); if (!b || (b->m != 697 && b->m != 698)) return false;
  if (b->m == 698) { P_.say("هذي القاعدة فيها بلورة"); return true; }
  if (P_.inv.hot[P_.inv.sel] != 696) { P_.say("تحتاج «بلورة البوابة» في يدك: حطها في القاعدة"); return true; }
  if (P_.mode == Mode::Survival) { if (P_.inv.count(696) < 1) { P_.say("ما عندك بلورة"); return true; } }
  { DgSite gen; const bool onGen = sgSite(gen) && gen.key == "stargate" && std::fabs((b->x + 2.5) * C - gen.x) < 32 && std::fabs((b->z + 2.5) * C - gen.z) < 32;
    if (!onGen) { glm::ivec3 o; int miss; if (sgDetect(*b, o, miss) && miss == 0) sgRegister(o); else { P_.say("شكل البوابة مو مكتمل: باقي " + std::to_string(miss < (1 << 30) ? miss : 0) + " بلوك"); return true; } } }
  if (P_.mode == Mode::Survival) P_.inv.take(696, 1);
  const Block bb = *b; W.breakAt(bb.x, bb.y, bb.z); W.place(bb.x, bb.y, bb.z, 5, 698); stat("crys");
  const glm::dvec3 c((bb.x + 2.5) * C, (bb.y + 5) * C + .3, (bb.z + 2.5) * C); for (int i = 0; i < 22; i++) parts_.push_back({c, glm::dvec3((std::sin(i * 1.7) * 3), 2 + (i % 5) * .6, std::cos(i * 2.3) * 3), 0, .9f, i % 2 ? 0xb070ffu : 0xf0e0ffu, .12f, 1.5f, 1.2f, true});
  sound("trophy", &c, .5f, 1.3f);
  DgSite s; if (sgSite(s)) { int lit = 0, n = 0; for (auto& [k, m] : g_sg.a) if (m == 697) { n++; const int i = (int)(k >> 40) - 512, j = (int)((k >> 20) & 0xfffff) - 512, kk = (int)(k & 0xfffff) - 512; const Block* q = W.blockAt(s.ox + i * 5 + 2, s.y + j * 5 + 2, s.oz + kk * 5 + 2); if (q && q->m == 698) lit++; }
    if (lit >= n) { dgLit_.insert(s.key); for (auto& [k, m] : g_sg.a) if (m == 261) { const int i = (int)(k >> 40) - 512, j = (int)((k >> 20) & 0xfffff) - 512, kk = (int)(k & 0xfffff) - 512; W.breakAt(s.ox + i * 5 + 2, s.y + j * 5 + 2, s.oz + kk * 5 + 2); }
      P_.say("البوابة النجمية اشتغلت!"); sound("boom", &c, .6f, .5f); shake_ = std::max(shake_, .6f); }
    else P_.say(std::to_string(lit) + " من " + std::to_string(n) + " بلورات"); }
  return true;
}
bool Life::sgProtected(int x, int z) { DgSite s; if (!sgSite(s)) return false; const double xm = (x + .5) * C, zm = (z + .5) * C; return std::fabs(xm - s.x) < 32 && std::fabs(zm - s.z) < 32; }
// the portal's surface: a purple glowing sheet over the opening once it's lit
void Life::sgDraw(CpuPart& cp, double t) {
  DgSite s; if (!sgSite(s) || !(dgLit_.count(s.key) || s.ret) || std::hypot(s.x - io_.pos.x, s.z - io_.pos.z) > 160) return; int SL = 0; for (auto& [k, m] : g_sg.a) if (m == 697) SL = (int)((k >> 20) & 0xfffff) - 512;
  for (auto& [k, m] : g_sg.a) if (m == 261) { const int i = (int)(k >> 40) - 512, kk = (int)(k & 0xfffff) - 512; const glm::dvec3 p((s.ox + i * 5 + 2.5) * C, (s.y + SL * 5 + 4.6) * C, (s.oz + kk * 5 + 2.5) * C);
    const float f = .5f + .5f * (float)std::sin(t * 2 + i * .7 + kk * .5); const size_t v0 = cp.v.size(); cbox(cp, relA(p), {1.f, .06f, 1.f}, f > .5f ? 0x9a40ff : 0x6a20d0, glm::mat4(1)); for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; }
}
// through the gate: drop into the lit opening and you cross (main.cpp switches worlds); arriving, you stand beside it
void Life::sgTravelTick(const LifeIO& io) {
  travelCd_ = std::max(0.f, travelCd_ - (float)(1.0 / 60)); DgSite s; if (!sgSite(s) || !dgBuilt_.count(s.key)) return;
  int SL = 0, jmax = -999, isum = 0, n = 0; for (auto& [k, m] : g_sg.a) { const int i = (int)(k >> 40) - 512, j = (int)((k >> 20) & 0xfffff) - 512, kk = (int)(k & 0xfffff) - 512; if (m == 697) SL = j; if (m == 261) { jmax = std::max(jmax, kk); isum += i; n++; } }
  if (!n) return; const double top = (s.y + (SL + 1) * 5) * C;
  if (arriveAsk_) { arriveAsk_ = false; travelCd_ = 3; const int ai = (int)std::lround((double)isum / n); exitTo_ = glm::dvec3((s.ox + ai * 5 + 2.5) * C, top + .02, (s.oz + (jmax + 1) * 5 + 2.5) * C); exitAsk_ = true;
    P.say(W.world().cfg().genv == G_DRAGON ? "وصلت أرض التنين… انتبه" : "رجعت لعالمك"); sound("boom", nullptr, .5f, .4f); return; }
  if (!(dgLit_.count(s.key) || s.ret) || travelCd_ > 0 || dead || driving()) return;
  const int i = (int)std::floor((io.pos.x / C - s.ox) / 5), j = (int)std::floor((io.pos.z / C - s.oz) / 5);
  auto it = g_sg.a.find(dk(i, SL, j)); if (it == g_sg.a.end() || it->second != 261) return;
  if (io.pos.y < top - .3 && io.pos.y > top - 7) { travelAsk_ = true; travelCd_ = 5; }
}
// tests: fill every base with a crystal (f), or put the player in the opening just under its top
int Life::sgCells(const DgSite& s, bool fill, double& px, double& py, double& pz) {
  int SL = 0, n = 0; for (auto& [k, m] : g_sg.a) if (m == 697) SL = (int)((k >> 20) & 0xfffff) - 512;
  for (auto& [k, m] : g_sg.a) { const int i = (int)(k >> 40) - 512, j = (int)((k >> 20) & 0xfffff) - 512, kk = (int)(k & 0xfffff) - 512; const int x = s.ox + i * 5 + 2, y = s.y + j * 5 + 2, z = s.oz + kk * 5 + 2;
    if (fill && m == 697) { P.inv.hot[P.inv.sel] = 696; P.inv.hn[P.inv.sel] = 64; if (sgUse(x, y, z)) n++; }
    if (!fill && m == 261) { px = x * C; pz = z * C; py = (s.y + SL * 5 + 3) * C; n++; } }
  return n;
}
}  // namespace blocki
