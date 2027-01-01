// ---- what you hold, in first person: the weapons as the original's 1 cm voxel models (data/rvm.bin, baked from its RVM by
// tools/gen_rvm.js) with the gunsmith's parts clamped on (its rvAttach), aimed down the sights, kicking, reloading, swinging,
// thrown; a block in the hand; the arm
namespace blocki {
struct RvVox { int16_t x, y, z; uint8_t r, g, b, f; };
struct RvModel { std::string name; float a[16]; std::vector<RvVox> v; };
static std::vector<RvModel> g_rvm; static bool g_rvmLoaded = false;
static void rvmLoad() {
  if (g_rvmLoaded) return; g_rvmLoaded = true; std::ifstream in(pmsDataDir() + "/rvm.bin", std::ios::binary); if (!in) return;
  char hd[8]; in.read(hd, 8); if (std::memcmp(hd, "RVM1", 4)) return; uint32_t n; std::memcpy(&n, hd + 4, 4);
  for (uint32_t i = 0; i < n && in; i++) { RvModel m; uint16_t L = 0; in.read((char*)&L, 2); m.name.resize(L); in.read(&m.name[0], L); in.read((char*)m.a, 64); uint32_t nv = 0; in.read((char*)&nv, 4);
    m.v.resize(nv); for (auto& v : m.v) { char b[10]; in.read(b, 10); std::memcpy(&v.x, b, 2); std::memcpy(&v.y, b + 2, 2); std::memcpy(&v.z, b + 4, 2); v.r = (uint8_t)b[6]; v.g = (uint8_t)b[7]; v.b = (uint8_t)b[8]; v.f = (uint8_t)b[9]; }
    g_rvm.push_back(std::move(m)); }
}
// the developer's own versions of the models (the weapon studio): dev/weapons/<hex name>.txt, "v x y z rrggbb f" a line
extern std::string g_devDir;
static std::map<std::string, RvModel> g_rvmOv; static bool g_rvmOvLoaded = false;
static std::string rvmOvFile(const std::string& name) { std::string f; for (unsigned char ch : name) { char b[4]; if (std::isalnum(ch)) f += (char)ch; else { std::snprintf(b, sizeof b, "%02x", ch); f += b; } } return g_devDir + "weapons/" + f + ".txt"; }
static void rvmOvLoad() { if (g_rvmOvLoaded) return; g_rvmOvLoaded = true; g_rvmOv.clear(); rvmLoad();
  for (auto& m : g_rvm) { std::ifstream in(rvmOvFile(m.name)); if (!in) continue; RvModel o; o.name = m.name; std::memcpy(o.a, m.a, sizeof o.a); std::string l;
    while (std::getline(in, l)) { int x, y, z, f; unsigned c; if (std::sscanf(l.c_str(), "v %d %d %d %x %d", &x, &y, &z, &c, &f) == 5) o.v.push_back({(int16_t)x, (int16_t)y, (int16_t)z, (uint8_t)((c >> 16) & 255), (uint8_t)((c >> 8) & 255), (uint8_t)(c & 255), (uint8_t)f}); }
    if (!o.v.empty()) g_rvmOv[m.name] = std::move(o); } }
void rvmOvReset() { g_rvmOvLoaded = false; }
std::vector<std::string> rvmNames() { rvmLoad(); std::vector<std::string> v; for (auto& m : g_rvm) v.push_back(m.name); return v; }
bool rvmHasOv(const std::string& n) { rvmOvLoad(); return g_rvmOv.count(n) > 0; }
static const RvModel* rvmForBase(const WeaponDef* wd);
static const RvModel* rvmFor(const WeaponDef* wd) { const RvModel* m = rvmForBase(wd); if (!m) return m; rvmOvLoad(); auto it = g_rvmOv.find(m->name); return it == g_rvmOv.end() ? m : &it->second; }
// the studio: a model stands in a flat world a block (20 cm) a voxel (1 cm), each colour the nearest block; read back the same way
static int nearestBlock(uint8_t r, uint8_t g, uint8_t b) { static std::vector<int> cand; if (cand.empty()) for (int m = 1; m < 1000; m++) if (MATS[m].k == 0 && (MATS[m].has & 2) && !MATS[m].tr && MAT_NAME[m] && *MAT_NAME[m] && MATS[m].t1 >= 0 && MATS[m].t1 < NTILES) cand.push_back(m);
  int best = 3; double bd = 1e18; for (int m : cand) { const double* t = TAVG[MATS[m].t1]; const double d = std::pow(t[0] * 255 - r, 2) + std::pow(t[1] * 255 - g, 2) + std::pow(t[2] * 255 - b, 2); if (d < bd) { bd = d; best = m; } } return best; }
static const RvModel* rvmByName(const std::string& n) { rvmLoad(); rvmOvLoad(); auto it = g_rvmOv.find(n); if (it != g_rvmOv.end()) return &it->second; for (auto& m : g_rvm) if (m.name == n) return &m; return nullptr; }
static const RvModel* rvmForBase(const WeaponDef* wd) {
  rvmLoad(); if (!wd) return nullptr; auto find = [](const char* n) -> const RvModel* { for (auto& m : g_rvm) if (m.name == n) return &m; return nullptr; };
  if (const RvModel* m = find(wd->name)) return m;
  const std::string n = wd->name; auto has = [&](const char* s) { return n.find(s) != std::string::npos; };
  const char* to = nullptr;
  switch (wd->cls) { case 0: to = "M92 Pistol"; break; case 1: to = "Python Revolver"; break; case 2: to = has("Thompson") ? "Thompson" : "MP5A4"; break;
    case 3: to = has("AK") || has("SKS") ? "Assault Rifle" : "LR-300 Assault Rifle"; break; case 4: to = has("SKS") ? "SKS" : "M39 Rifle"; break; case 5: to = has("Barrett") || has("AWM") || has("L96") ? "L96 Rifle" : "Bolt Action Rifle"; break;
    case 6: to = has("SPAS") ? "Spas-12 Shotgun" : has("مزدوجة") ? "Double Barrel Shotgun" : "Pump Shotgun"; break; case 7: to = has("M134") ? "Minigun" : has("M249") ? "M249" : "HMLMG"; break;
    case 8: to = has("M79") || has("M32") ? "Multiple Grenade Launcher" : "Rocket Launcher"; break; default: break; }
  return to ? find(to) : nullptr;
}
// the model with its parts: a small voxel builder (the original's rvB) and its rvAttach
struct RvB { std::unordered_map<int64_t, RvVox> C;
  static int64_t key(int x, int y, int z) { return ((int64_t)(x + 30000) << 34) | ((int64_t)(y + 30000) << 17) | (int64_t)(z + 30000); }
  void set(double x, double y, double z, uint32_t c, uint8_t f = 0) { RvVox v; v.x = (int16_t)std::lround(x); v.y = (int16_t)std::lround(y); v.z = (int16_t)std::lround(z); v.r = (c >> 16) & 255; v.g = (c >> 8) & 255; v.b = c & 255; v.f = f; C[key(v.x, v.y, v.z)] = v; }
  void del(double x, double y, double z) { C.erase(key((int)std::lround(x), (int)std::lround(y), (int)std::lround(z))); }
  void box(double x, double y, double z, int w, int h, int d, uint32_t c) { for (int i = 0; i < w; i++) for (int j = 0; j < h; j++) for (int q = 0; q < d; q++) set(x + i, y + j, z + q, c); }
  void bc(double x, double y, int w, int h, int d, uint32_t c, double zo = 0) { box(x, y, zo - std::floor(d / 2.0), w, h, d, c); }
  void cut(double x, double y, int w, int h, int d, double zo = 0) { for (int i = 0; i < w; i++) for (int j = 0; j < h; j++) for (int q = 0; q < d; q++) del(x + i, y + j, zo - std::floor(d / 2.0) + q); }
  void cyl(double x, int len, double yc, double r, uint32_t c) { const int R = (int)std::ceil(r); for (int j = -R; j <= R; j++) for (int q = -R; q <= R; q++) if (j * j + q * q <= r * r + .35) for (int i = 0; i < len; i++) set(x + i, yc + j, q, c); }
  void ball(double cx, double cy, double cz, double r, uint32_t c) { const int R = (int)std::ceil(r); for (int i = -R; i <= R; i++) for (int j = -R; j <= R; j++) for (int q = -R; q <= R; q++) if (i * i + j * j + q * q <= r * r + .4) set(cx + i, cy + j, cz + q, c); }
  void line(double x0, double y0, double x1, double y1, int d, uint32_t c, double zo = 0) { const int n = (int)std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)) * 2 + 1; for (int i = 0; i <= n; i++) { const double t = i / (double)n; for (int q = 0; q < d; q++) set(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, zo - std::floor(d / 2.0) + q, c); } }
  void poly(const std::vector<std::pair<double, double>>& pts, int d, uint32_t c) { double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9; for (auto& p : pts) { x0 = std::min(x0, p.first); x1 = std::max(x1, p.first); y0 = std::min(y0, p.second); y1 = std::max(y1, p.second); }
    auto inside = [&](double px, double py) { bool cc = false; for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) { const double xi = pts[i].first, yi = pts[i].second, xj = pts[j].first, yj = pts[j].second; if (((yi > py) != (yj > py)) && (px < (xj - xi) * (py - yi) / (yj - yi) + xi)) cc = !cc; } return cc; };
    for (int x = (int)std::floor(x0); x <= (int)std::ceil(x1); x++) for (int y = (int)std::floor(y0); y <= (int)std::ceil(y1); y++) if (inside(x + .5, y + .5)) for (int q = 0; q < d; q++) set(x, y, -std::floor(d / 2.0) + q, c); } };
static const uint32_t K_BK = 0x2a2c30, K_BK2 = 0x3a3d42, K_GM = 0x464b52, K_GL = 0x78b4d6, K_WH = 0xe8e8e4, K_GLOW = 0xff3a2a;
int Life::wpnStudioPlace(const std::string& name, const glm::ivec3& o) { const RvModel* M = rvmByName(name); if (!M) return 0; int n = 0; int y0 = 30000; for (auto& v : M->v) y0 = std::min(y0, (int)v.y);
  for (auto& v : M->v) n += W.place(o.x + v.x, o.y + (v.y - y0), o.z + v.z, 1, nearestBlock(v.r, v.g, v.b), 1, 0); return n; }
int Life::wpnStudioSave(const std::string& name, const glm::ivec3& o) { const RvModel* base = nullptr; rvmLoad(); for (auto& m : g_rvm) if (m.name == name) base = &m; if (!base) return 0;
  int y0 = 30000; for (auto& v : base->v) y0 = std::min(y0, (int)v.y); std::vector<RvVox> out; std::unordered_map<int64_t, uint8_t> fl; for (auto& v : base->v) fl[RvB::key(v.x, v.y, v.z)] = v.f;   // the magazine's marks stay where they were
  for (const Chunk* c : W.loaded()) for (size_t i = 1; i < c->b.size(); i++) { const Block& b = c->b[i]; if (b.s <= 0 || b.m <= 0 || b.hid || b.m >= NMATS) continue; const int dx = b.x - o.x, dy = b.y - o.y, dz = b.z - o.z; if (dx < -60 || dx > 260 || dy < 0 || dy > 160 || std::abs(dz) > 40) continue;
      const int t = MATS[b.m].t1; const double* a = TAVG[std::clamp(t, 0, NTILES - 1)]; for (int q = 0; q < b.s; q++) for (int w = 0; w < b.s; w++) for (int e = 0; e < b.s; e++) out.push_back({(int16_t)(dx + q), (int16_t)(dy + w + y0), (int16_t)(dz + e), (uint8_t)(a[0] * 255), (uint8_t)(a[1] * 255), (uint8_t)(a[2] * 255), 0}); }
  for (auto& v : out) { auto it = fl.find(RvB::key(v.x, v.y, v.z)); if (it != fl.end()) v.f = it->second; }
  if (out.empty()) return 0; std::error_code ec; std::filesystem::create_directories(g_devDir + "weapons", ec); std::ofstream f(rvmOvFile(name)); char bf[64];
  for (auto& v : out) { std::snprintf(bf, sizeof bf, "v %d %d %d %02x%02x%02x %d\n", v.x, v.y, v.z, v.r, v.g, v.b, v.f); f << bf; } f.close(); g_rvmOvLoaded = false; held_.clear(); return (int)out.size(); }
bool Life::wpnStudioReset(const std::string& name) { std::error_code ec; const bool r = std::filesystem::remove(rvmOvFile(name), ec); g_rvmOvLoaded = false; held_.clear(); return r; }

void Life::heldBuild(HeldMesh& hm, const WeaponDef* wd, const GunState* g) {
  const RvModel* M = rvmFor(wd); hm.ok = false; if (!M) return; RvB B; for (const RvVox& v : M->v) B.C[RvB::key(v.x, v.y, v.z)] = v;
  float A[16]; std::memcpy(A, M->a, sizeof A);   // grip 0-1, lh 2-3, muzzle 4-5, rail 6-8, under 9-10, sight 11, sr 12, eyeX 13, tip 14-15
  const int op = g ? g->att[0] : -1, mz = g ? g->att[1] : -1, un = g ? g->att[2] : -1, sd = g ? g->att[3] : -1, mg = g ? g->att[4] : -1;
  // the parts (rvAttach): sights on the rail, the muzzle device, under the handguard
  if (A[6] > -900 && op >= 0) { const double x0 = A[6], y = A[8];
    if (op <= 1) { B.bc(x0, y, 9, 1, 3, K_BK); B.bc(x0 + 1, y + 1, 2, 5, 1, K_BK, -2); B.bc(x0 + 1, y + 1, 2, 5, 1, K_BK, 2); B.bc(x0 + 1, y + 6, 8, 1, 5, K_BK); B.bc(x0 + 7, y + 1, 2, 5, 1, K_BK, -2); B.bc(x0 + 7, y + 1, 2, 5, 1, K_BK, 2);
      if (op == 1) B.bc(x0 + 8, y + 1, 1, 5, 3, K_GL); A[11] = (float)(y + 3.5); A[12] = (float)(x0 + 1); }
    else { const bool big = op == 3; const int len = big ? 30 : 15; const double xs = x0 - (big ? 4 : 0); B.bc(xs + 4, y, 3, 2, 3, K_BK); B.bc(xs + len - 7, y, 3, 2, 3, K_BK); B.cyl(xs, len, y + 4, 2, K_BK);
      if (big) { B.cyl(xs, 5, y + 4, 3, K_BK); B.cyl(xs + len - 6, 6, y + 4, 3, K_BK); } A[11] = (float)(y + 4); A[12] = (float)xs; } }
  if (A[4] != 0 || A[5] != 0) { const double mx = A[4], my = A[5];
    if (mz == 4) { B.cyl(mx, 16, my, 2, K_BK); for (int i = 0; i < 13; i += 3) B.bc(mx + 2 + i, my + 2, 1, 1, 1, K_BK2); A[4] = (float)(mx + 16); }
    else if (mz == 5) { B.cyl(mx, 5, my, 1.5, K_GM); B.cut(mx + 1, my + 1, 1, 1, 1); B.cut(mx + 3, my + 1, 1, 1, 1); A[4] = (float)(mx + 5); }
    else if (mz == 6) { B.cyl(mx, 4, my, 1.5, K_BK); A[4] = (float)(mx + 4); } }
  if (A[9] > -900) { const double ux = A[9], uy = A[10];
    if (un == 7) { B.bc(ux, uy - 9, 3, 9, 3, K_BK); B.bc(ux - 1, uy - 1, 5, 1, 3, K_BK); }
    else if (un == 8) B.poly({{ux - 3, uy}, {ux + 5, uy}, {ux + 5, uy - 3}, {ux + 1, uy - 4}}, 3, K_BK);
    else if (un == 9) { B.bc(ux + 4, uy - 2, 4, 2, 5, K_BK); B.line(ux + 5, uy - 2, ux + 12, uy - 4, 1, K_GM, -2); B.line(ux + 5, uy - 2, ux + 12, uy - 4, 1, K_GM, 2); }
    if (sd >= 0) { B.bc(ux + 6, uy - 3, 7, 3, 3, K_BK); B.bc(ux + 13, uy - 2, 1, 1, 1, sd == 11 ? K_WH : K_GLOW); } }
  if (mg == 12 || mg == 13) { int y0 = 30000; std::vector<RvVox> low; for (auto& [k, v] : B.C) if (v.f & 2) y0 = std::min(y0, (int)v.y); for (auto& [k, v] : B.C) if ((v.f & 2) && v.y == y0) low.push_back(v);
    if (!low.empty()) { if (mg == 13) { double cx = 0; for (auto& v : low) cx += v.x; B.ball(std::round(cx / low.size()), y0 - 3, 0, 4.5, K_BK); } else for (int i = 1; i <= 5; i++) for (auto& v : low) B.set(v.x, v.y - i, v.z, (v.r << 16) | (v.g << 8) | v.b, 2); } }
  // the faces you can see, in metres: x (butt → muzzle) becomes −z, y up, z across; 0 at the grip
  // the minigun: its barrel cluster (in front of the left hand, round the muzzle's line) is a part of its own that turns
  const bool spin = wd && (wd->flags & 16) && (A[4] != 0 || A[5] != 0); const float bx0 = A[2] + (A[4] - A[2]) * .1f, ay = A[5];
  auto isBarrel = [&](const RvVox& v) { return spin && v.x >= bx0 && std::fabs(v.y + .5f - ay) <= 5.5f && std::fabs((float)v.z) <= 5.5f; };
  CpuPart cp1, cp2; const float S = .01f, ox = A[0], oy = A[1];
  static const int D[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}; static const float SH[6] = {.92f, .86f, 1.06f, .72f, .95f, .9f};
  for (auto& [k, v] : B.C) for (int f = 0; f < 6; f++) { if (B.C.count(RvB::key(v.x + D[f][0], v.y + D[f][1], v.z + D[f][2]))) { auto it = B.C.find(RvB::key(v.x + D[f][0], v.y + D[f][1], v.z + D[f][2])); if (isBarrel(it->second) == isBarrel(v)) continue; }
      const bool bar = isBarrel(v); CpuPart& cp = bar ? cp2 : cp1; const float oyy = bar ? ay : oy;
      // the face's 4 corners in voxel space, then mapped
      glm::vec3 c[4]; const float x = v.x, y = v.y, z = v.z - .5f;   // odd widths sit centred on 0
      switch (f) { case 0: c[0] = {x + 1, y, z}; c[1] = {x + 1, y + 1, z}; c[2] = {x + 1, y + 1, z + 1}; c[3] = {x + 1, y, z + 1}; break; case 1: c[0] = {x, y, z + 1}; c[1] = {x, y + 1, z + 1}; c[2] = {x, y + 1, z}; c[3] = {x, y, z}; break;
        case 2: c[0] = {x, y + 1, z}; c[1] = {x, y + 1, z + 1}; c[2] = {x + 1, y + 1, z + 1}; c[3] = {x + 1, y + 1, z}; break; case 3: c[0] = {x, y, z}; c[1] = {x + 1, y, z}; c[2] = {x + 1, y, z + 1}; c[3] = {x, y, z + 1}; break;
        case 4: c[0] = {x + 1, y, z + 1}; c[1] = {x + 1, y + 1, z + 1}; c[2] = {x, y + 1, z + 1}; c[3] = {x, y, z + 1}; break; default: c[0] = {x, y, z}; c[1] = {x, y + 1, z}; c[2] = {x + 1, y + 1, z}; c[3] = {x + 1, y, z}; break; }
      auto map = [&](glm::vec3 p) { return glm::vec3(p.z * S, (p.y - oyy) * S, -(p.x - ox) * S); };
      const glm::vec3 n = glm::vec3(D[f][2], D[f][1], -D[f][0]); const uint32_t b0 = (uint32_t)cp.v.size(); const float sh = SH[f];
      glm::vec3 P4[4]; for (int i = 0; i < 4; i++) P4[i] = map(c[i]);
      const bool flip = glm::dot(glm::cross(P4[1] - P4[0], P4[2] - P4[0]), n) < 0;
      for (int i = 0; i < 4; i++) { VVert w{}; w.x = P4[i].x; w.y = P4[i].y; w.z = P4[i].z; w.r = (uint8_t)std::min(127.f, v.r * sh / 2.008f); w.g = (uint8_t)std::min(127.f, v.g * sh / 2.008f); w.b = (uint8_t)std::min(127.f, v.b * sh / 2.008f); w.ao = 255;
        w.nx = (int8_t)(n.x * 127); w.ny = (int8_t)(n.y * 127); w.nz = (int8_t)(n.z * 127); w.tile = 65535; w.flags = (v.r == 0xff && v.g == 0x3a && v.b == 0x2a) ? 15 : 0; cp.v.push_back(w); cp.mn = glm::min(cp.mn, P4[i]); cp.mx = glm::max(cp.mx, P4[i]); }
      if (!flip) for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) cp.i.push_back(b0 + i); else for (uint32_t i : {0u, 2u, 1u, 0u, 3u, 2u}) cp.i.push_back(b0 + i); }
  uploadPart(hm.gp, cp1, false); hm.spin = spin && !cp2.v.empty(); if (hm.spin) uploadPart(hm.gp2, cp2, false); hm.axisY = (ay - oy) * S; hm.ok = true; std::memcpy(hm.a, A, sizeof A);
}

void Life::heldDraw(pge::Frame& f, CpuPart& cp) {
  if (!vmOn || dead || driving() || camView != 0 || stCine || smOpen) return;
  const glm::dvec3 eye = vmEye; const glm::vec3 fw = glm::normalize(vmFwd); const float yaw = std::atan2(-fw.x, -fw.z), pitch = std::asin(std::clamp(fw.y, -1.f, 1.f));
  const glm::mat4 Cam = glm::translate(glm::mat4(1), relA(eye)) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), pitch, glm::vec3(1, 0, 0));
  const float t = (float)SDL_GetTicks() / 1000.f, bob = std::sin(walkPh_) * .012f, bobY = std::fabs(std::cos(walkPh_)) * .01f;
  const WeaponDef* wd = weapon(); const CharLook& L = charLook();
  if (wd) {
    GunState& g = gunOf(wd); const std::string sig = std::to_string(wd->m) + ":" + std::to_string(g.att[0]) + "." + std::to_string(g.att[1]) + "." + std::to_string(g.att[2]) + "." + std::to_string(g.att[3]) + "." + std::to_string(g.att[4]);
    HeldMesh& hm = held_[sig]; if (!hm.built) { hm.built = true; heldBuild(hm, wd, &g); }
    if (!hm.ok) return;
    const float* A = hm.a; const float ads = ads_, k = std::min(1.f, kick_ * 8);
    // hip: low on the right; aiming: the sight's line on the eye
    // aiming: the cheek on the stock (eyeX) and the eye on the sights' line; at the hip: lower, to the right, a little forward
    const glm::vec3 aim(0, -(A[11] - A[1]) * .01f - .004f, -(A[0] - A[13]) * .01f - .07f);
    const glm::vec3 hip = (wd->fx == 'm' || wd->fx == 't') ? glm::vec3(.2f, -.21f, -.36f) : glm::vec3(.15f, aim.y - .07f, std::min(aim.z - .07f, -.22f));
    glm::vec3 pos = glm::mix(hip, aim, ads); pos.x += bob * (1 - ads * .8f); pos.y -= bobY * (1 - ads * .8f) + std::sin(t * 1.6f) * .003f * (1 - ads);
    pos.z += k * .045f; float rx = k * .12f, ry = 0, rz = 0;
    if (reload_ > 0) { const float p = 1 - reload_ / std::max(.01f, reloadT0_), e = std::sin(std::min(1.f, p) * 3.1416f); pos.y -= e * .12f; rx -= e * .5f; rz += e * .35f; }
    if (wd->fx == 'm') { rx += .2f; if (swingT_ > 0) { const float p = 1 - swingT_ / swing0_, e = p < .3f ? p / .3f : 1, s = p < .3f ? 0 : std::min(1.f, (p - .3f) / .35f), back = p > .75f ? (p - .75f) / .25f : 0;
        rx += .5f * e - 2.2f * s * (1 - back); ry += -.5f * e + 1.3f * s * (1 - back); rz += .4f * e - .6f * s * (1 - back); pos.x += -.12f * s * (1 - back); pos.z += -.08f * s * (1 - back); } }
    if (wd->fx == 't' && throwT_ > 0) { const float p = 1 - throwT_ / .45f; if (p < .45f) { pos.y += .08f * p / .45f; pos.z += .12f * p / .45f; rx -= .9f * p / .45f; } else { const float q = (p - .45f) / .55f; pos.z += .12f - .4f * q; rx += -.9f + 1.6f * q; if (q > .2f) return; } }
    if (wd->fx == 't' && P.mode == Mode::Survival && P.inv.count(wd->m) <= 0) return;
    if (wd->fx == 'a') pos.z += draw_ * .05f;
    const glm::mat4 Mv = Cam * glm::translate(glm::mat4(1), pos) * glm::rotate(glm::mat4(1), rx, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), ry, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), rz, glm::vec3(0, 0, 1));
    pge::VoxelDraw v; v.vao = hm.gp.vao; v.count = hm.gp.count; v.offset = glm::vec3(0); v.model = Mv; v.castShadow = false; v.visible = true;
    v.mn = relA(eye) - glm::vec3(3); v.mx = relA(eye) + glm::vec3(3); if (v.vao && v.count) f.voxels.push_back(v);
    if (hm.spin) { pge::VoxelDraw b2 = v; b2.vao = hm.gp2.vao; b2.count = hm.gp2.count; b2.model = Mv * glm::translate(glm::mat4(1), glm::vec3(0, hm.axisY, 0)) * glm::rotate(glm::mat4(1), barrelA_, glm::vec3(0, 0, 1)); if (b2.vao && b2.count) f.voxels.push_back(b2); }   // the barrels turn
    // the hands: right on the grip, left under the handguard (not with a pistol at the hip)
    const glm::mat4 Hm = Mv; auto hand = [&](float gx, float gy) { const glm::vec3 c(0, (gy - A[1]) * .01f - .03f, -(gx - A[0]) * .01f); cbox(cp, c, {.05f, .06f, .08f}, L.skin, Hm); };
    hand(A[0], A[1]); if (wd->fx != 'm' && wd->fx != 't' && (wd->cls != 0 && wd->cls != 1)) hand(A[2], A[3] + 2);
    return; }
  // a block (or an item) in the hand: a small cube that swings when you break or place; and the bare arm
  const int m = P.inv.hot[P.inv.sel]; const float sw = P.swing > 0 ? std::sin(std::min(1.f, P.swing / .25f) * 3.1416f) : 0;
  const glm::mat4 Ma = Cam * glm::translate(glm::mat4(1), glm::vec3(.26f + bob, -.27f - bobY - sw * .05f, -.42f + sw * .06f)) * glm::rotate(glm::mat4(1), -.35f - sw * .7f, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), .25f, glm::vec3(0, 1, 0));
  if (m > 0 && m < NMATS) { const glm::mat3 R3(Ma); const glm::vec3 c = glm::vec3(Ma * glm::vec4(0, .06f, -.1f, 1)); const float h = MATS[m].k == 0 ? .07f : .05f; addBox(cp, c - glm::vec3(h), c + glm::vec3(h), m, &R3, c, 1.f); }
  else { cbox(cp, {0, 0, .05f}, {.09f, .09f, .32f}, L.skin, Ma); cbox(cp, {0, -.005f, .3f}, {.1f, .1f, .25f}, L.shirt, Ma); }
}
}  // namespace blocki
