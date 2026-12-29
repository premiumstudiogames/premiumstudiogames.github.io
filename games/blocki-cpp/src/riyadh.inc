// ---- Grand Real Life: Riyadh (the original's procedural city on the real map, locked: no breaking or building). The ground
// and the roads come from the world itself (world.cpp: cityTop); here are the 100 m parcels around you (glass and office
// towers on Olaya and the main roads, villas with their walls and the odd mosque in the neighbourhoods, old mud-brick houses
// around Masmak) and the landmarks at their real places: Kingdom Centre, Al Faisaliah, Masmak, the TV tower. All solid.
namespace blocki {
static const double GRL_Y0 = CITY_Y * C;
static double gxOfLon(double lon) { return (lon + 180) / 360 * EARTH_W * EM_X; }
static double gzOfLat(double lat) { return (90 - lat) / 180 * EARTH_H * EM_Y; }
struct GrlLm { double u, v, clear; };
static GrlLm grlLm(double lat, double lon, double clear) { return {gxOfLon(lon) - ROX, gzOfLat(lat) - ROZ, clear}; }
static const GrlLm LM_KC = grlLm(24.7114, 46.6744, 80), LM_FAI = grlLm(24.6905, 46.6853, 70), LM_MASMAK = grlLm(24.6312, 46.7133, 50), LM_TV = grlLm(24.6497, 46.7106, 30);
static const double RD_[3][2] = {{2000, 22}, {500, 11}, {100, 5.5}};
static double edgeHW(double u) { for (auto& r : RD_) { const double m = std::fmod(std::fmod(u, r[0]) + r[0], r[0]); if (std::min(m, r[0] - m) < .01) return r[1]; } return 5.5; }
bool Life::grlOn() const { return W.world().cfg().genv == 4; }
// a building part: a box (u, v from Riyadh's middle; y up from the street), its colour; solid ones go in the collision list
struct GrlBox { glm::dvec3 lo, hi; uint32_t col; bool solid; };
static void grlFacade(std::vector<GrlBox>& out, glm::dvec3 lo, glm::dvec3 hi, int kind) {   // floors and windows drawn as bands on the walls
  const double h = hi.y - lo.y, fl = kind == 3 ? 3.5 : kind == 4 ? 2.6 : 3.4;
  if (kind == 0 || kind == 2) { for (double y = lo.y + fl; y < hi.y - .5; y += fl) out.push_back({{lo.x - .06, y, lo.z - .06}, {hi.x + .06, y + .28, hi.z + .06}, kind == 0 ? 0xc9d4daU : 0x8fa6b4U, false});
    const double w = hi.x - lo.x, d = hi.z - lo.z; for (double x = lo.x + 3; x < hi.x - 1; x += 3) { out.push_back({{x, lo.y, lo.z - .05}, {x + .2, hi.y, lo.z}, 0xc9d4daU, false}); out.push_back({{x, lo.y, hi.z}, {x + .2, hi.y, hi.z + .05}, 0xc9d4daU, false}); } (void)w; (void)d; }
  else if (kind == 1) { for (double y = lo.y + 1.2; y < hi.y - 1; y += fl) out.push_back({{lo.x - .05, y, lo.z - .05}, {hi.x + .05, y + 1.5, hi.z + .05}, 0x2f4250U, false}); }
  else if (kind == 3) { const int floors = std::max(1, (int)(h / fl)); for (int f = 0; f < floors; f++) { const double y = lo.y + f * fl + 1.0;
      for (double x = lo.x + 1.2; x < hi.x - 1.6; x += 3.2) { out.push_back({{x, y, lo.z - .06}, {x + 1.6, y + 1.5, lo.z}, 0x3c4a52U, false}); out.push_back({{x, y, hi.z}, {x + 1.6, y + 1.5, hi.z + .06}, 0x3c4a52U, false}); }
      for (double z = lo.z + 1.2; z < hi.z - 1.6; z += 3.2) { out.push_back({{lo.x - .06, y, z}, {lo.x, y + 1.5, z + 1.6}, 0x3c4a52U, false}); out.push_back({{hi.x, y, z}, {hi.x + .06, y + 1.5, z + 1.6}, 0x3c4a52U, false}); } } }
  else if (kind == 4) { for (double x = lo.x + 1; x < hi.x - .6; x += 2.5) out.push_back({{x, lo.y + 1.4, lo.z - .05}, {x + .5, lo.y + 1.9, lo.z}, 0x3a2a1aU, false}); }
}
std::vector<GrlBox> grlParcel(int pi, int pj) {
  std::vector<GrlBox> out; const double u0 = pi * 100, v0 = pj * 100, cx = u0 + 50, cz = v0 + 50; if (std::hypot(cx, cz) > RIY_R - 60) return out;
  Mulb R{(uint32_t)((pi + 7919) * 73856093u) ^ (uint32_t)((pj + 104729) * 19349663u)}; const double y0 = GRL_Y0;
  const double ix0 = u0 + edgeHW(u0) + SIDEW + .5, ix1 = u0 + 100 - edgeHW(u0 + 100) - SIDEW - .5, iz0 = v0 + edgeHW(v0) + SIDEW + .5, iz1 = v0 + 100 - edgeHW(v0 + 100) - SIDEW - .5;
  if (ix1 - ix0 < 12 || iz1 - iz0 < 12) return out;
  for (const GrlLm* L : {&LM_KC, &LM_FAI, &LM_MASMAK, &LM_TV}) if (std::fabs(L->u - cx) < L->clear + 50 && std::fabs(L->v - cz) < L->clear + 50) return out;
  auto box = [&](uint32_t col, double x, double y, double z, double w, double h, double d, bool solid = true) { out.push_back({{x, y, z}, {x + w, y + h, z + d}, col, solid}); };
  const double du = std::fabs(cx); const bool olaya = du < 800 && cz > -3000 && cz < 4500;
  const bool nearMain = std::fabs(std::fmod(std::fmod(cx, 500) + 500, 500) - 250) > 200 || std::fabs(std::fmod(std::fmod(cz, 500) + 500, 500) - 250) > 200;
  const bool masmak = std::hypot(cx - LM_MASMAK.u, cz - LM_MASMAK.v) < 900; const double W = ix1 - ix0, D = iz1 - iz0;
  if (olaya || (nearMain && R() < .45)) {   // commercial: towers and offices
    const int n = olaya ? 2 : R() < .5 ? 1 : 2;
    for (int a = 0; a < n; a++) for (int b = 0; b < n; b++) { const double pw = W / n, pd = D / n, fx = ix0 + a * pw, fz = iz0 + b * pd; if (R() < .12) continue;
      const double fw = pw * (.55 + R() * .3), fd = pd * (.55 + R() * .3), x = fx + (pw - fw) / 2, z = fz + (pd - fd) / 2;
      const double rr = R(); const double tall = olaya ? (rr < .1 ? 60 + R() * 45 : 12 + R() * (du < 300 ? 40 : 28)) : 10 + R() * 18; const double kind = R(); const int k = kind < .45 ? 0 : kind < .75 ? 1 : 2;
      const uint32_t col = k == 0 ? 0x4f84a0 : k == 1 ? 0xe7e1d4 : 0x24323c; box(col, x, y0, z, fw, tall, fd); grlFacade(out, {x, y0, z}, {x + fw, y0 + tall, z + fd}, k);
      if (tall > 40 && R() < .6) { box(col, x + fw * .15, y0 + tall, z + fd * .15, fw * .7, tall * .18, fd * .7); grlFacade(out, {x + fw * .15, y0 + tall, z + fd * .15}, {x + fw * .85, y0 + tall * 1.18, z + fd * .85}, k); }
      box(0xbdb6a8, x - .3, y0 + tall, z - .3, fw + .6, .6, fd + .6, false); box(0xf2efe8, x - 1, y0, z - 1, fw + 2, 4, fd + 2, false); } }
  else if (masmak) {   // old Riyadh: low mud-brick houses
    const int nx = 5, nz = 5; const double pw = W / nx, pd = D / nz;
    for (int a = 0; a < nx; a++) for (int b = 0; b < nz; b++) { if (R() < .12) continue; const double h = 4 + R() * 4, x = ix0 + a * pw + .8, z = iz0 + b * pd + .8, w = pw - 1.6, d = pd - 1.6;
      box(0xb88a58, x, y0, z, w, h, d); grlFacade(out, {x, y0, z}, {x + w, y0 + h, z + d}, 4); for (int i = 0; i < 4; i++) box(0xa87a48, x + i * w / 4 + w / 8 - .4, y0 + h, z, .8, .9, .8, false); } }
  else {   // villas with their walls; one plot in nine a mosque
    const int nx = 4, nz = 4; const double pw = W / nx, pd = D / nz; int mi = -1, mj = -1; if (R() < .11) { mi = (int)(R() * 4); mj = (int)(R() * 4); }
    for (int a = 0; a < nx; a++) for (int b = 0; b < nz; b++) { const double lx = ix0 + a * pw, lz = iz0 + b * pd;
      if (a == mi && b == mj) { const double s = std::min(pw, pd) - 3, x = lx + (pw - s) / 2, z = lz + (pd - s) / 2; box(0xf2efe8, x, y0, z, s, 7, s);
        for (int q = 0; q < 4; q++) { const double r = s * .3 * std::sqrt(1 - (q / 4.0) * (q / 4.0)); box(0xf2efe8, x + s / 2 - r, y0 + 7 + q * s * .075, z + s / 2 - r, 2 * r, s * .075 + .01, 2 * r, false); }
        box(0xf2efe8, x + s - 2.4, y0, z + .6, 1.8, 20, 1.8); box(0xe8e4dc, x + s - 2.6, y0 + 16, z + .4, 2.2, .5, 2.2, false); box(0xf2efe8, x + s - 2.0, y0 + 20, z + 1.0, 1.0, 3, 1.0, false); continue; }
      if (R() < .08) continue;
      const double wh = 2.6, t = .25; box(0xd2bc93, lx + .3, y0, lz + .3, pw - .6, wh, t); box(0xd2bc93, lx + .3, y0, lz + pd - .3 - t, pw - .6, wh, t);
      const double gate = pd * .35; box(0xd2bc93, lx + .3, y0, lz + .3, t, wh, (pd - .6 - gate) / 2); box(0xd2bc93, lx + .3, y0, lz + .3 + (pd - .6 + gate) / 2, t, wh, (pd - .6 - gate) / 2); box(0xd2bc93, lx + pw - .3 - t, y0, lz + .3, t, wh, pd - .6);
      const double vw = pw * (.55 + R() * .15), vd = pd * (.5 + R() * .15), x = lx + pw - vw - 2, z = lz + (pd - vd) / 2; const int fl = R() < .3 ? 3 : 2; const bool v2 = R() >= .6; const uint32_t vc = v2 ? 0xece6da : 0xdcc8a2;
      box(vc, x, y0, z, vw, fl * 3.5, vd); grlFacade(out, {x, y0, z}, {x + vw, y0 + fl * 3.5, z + vd}, 3); box(0xe9dcc0, x - .2, y0 + fl * 3.5, z - .2, vw + .4, .8, vd + .4, false);
      if (R() < .5) box(vc, x + vw * .1, y0 + fl * 3.5, z + vd * .1, vw * .4, 3.2, vd * .45); } }
  return out;
}
static void grlLandmarks(std::vector<GrlBox>& out) {
  const double y0 = GRL_Y0; auto box = [&](uint32_t col, double cxx, double y, double czz, double w, double h, double d, bool solid = true) { out.push_back({{cxx - w / 2, y, czz - d / 2}, {cxx + w / 2, y + h, czz + d / 2}, col, solid}); };
  { const double u = LM_KC.u, v = LM_KC.v, H = 302, hb = 196; auto ox = [&](double y) { return 40 - 26 * std::pow(y / H, 1.7); };   // Kingdom Centre: tapering, the opening at the top, the sky bridge
    for (double y = 0; y < H; y += 6) { const double w = 2 * ox(y + 3); if (y + 6 <= hb) box(0x7e9eb2, u, y0 + 18 + y, v, w, 6.02, 34);
      else { const double t = (y + 3 - hb) / (H - hb), hole = std::min(ox(y + 3) - 4.5, 8.5 * std::sqrt(std::max(0.0, t))), legW = (w / 2 - hole); box(0x7e9eb2, u - hole - legW / 2, y0 + 18 + y, v, legW, 6.02, 34); box(0x7e9eb2, u + hole + legW / 2, y0 + 18 + y, v, legW, 6.02, 34); }
      if (((int)y / 6) % 2 == 0) box(0x9ab8c8, u, y0 + 18 + y + 2.8, v, w + .2, .4, 34.2, false); }
    box(0xa8c0cc, u, y0 + 18 + H - 29, v, 26, 6, 14); box(0xe7e1d4, u, y0, v + 20, 190, 18, 110); grlFacade(out, {u - 95, y0, v + 20 - 55}, {u + 95, y0 + 18, v + 20 + 55}, 1); }
  { const double u = LM_FAI.u, v = LM_FAI.v, H = 267;   // Al Faisaliah: the pyramid, its white edges, the golden ball, the spire
    for (double y = 0; y < H; y += 4) { const double w = 44 * (1 - (y + 2) / H); box(0x3f6e88, u, y0 + y, v, w, 4.02, w); for (int a : {-1, 1}) for (int b : {-1, 1}) box(0xf4f4f0, u + a * w / 2, y0 + y, v + b * w / 2, 1.6, 4.02, 1.6, false); }
    for (int q = -6; q <= 6; q++) { const double r = std::sqrt(169.0 - q * q * 4.0); if (r > 0) box(0xd6a23a, u, y0 + 200 + q * 2 - 1, v, 2 * r, 2.02, 2 * r, false); }
    box(0xf4f4f0, u, y0 + H, v, 1, 30, 1, false); }
  { const double u = LM_MASMAK.u, v = LM_MASMAK.v, w = 56, d = 52, h = 11;   // Masmak: mud-brick walls, round towers, crenellations
    box(0xb88a58, u, y0, v - d / 2, w, h, 2.5); box(0xb88a58, u, y0, v + d / 2, w, h, 2.5); box(0xb88a58, u - w / 2, y0, v, 2.5, h, d); box(0xb88a58, u + w / 2, y0, v, 2.5, h, d);
    for (double i = -w / 2 + 1; i < w / 2; i += 2.4) { box(0xa87a48, u + i, y0 + h, v - d / 2, 1.2, 1.4, 2.5, false); box(0xa87a48, u + i, y0 + h, v + d / 2, 1.2, 1.4, 2.5, false); }
    for (double i = -d / 2 + 1; i < d / 2; i += 2.4) { box(0xa87a48, u - w / 2, y0 + h, v + i, 2.5, 1.4, 1.2, false); box(0xa87a48, u + w / 2, y0 + h, v + i, 2.5, 1.4, 1.2, false); }
    for (int a : {-1, 1}) for (int b : {-1, 1}) { box(0xb88a58, u + a * w / 2, y0, v + b * d / 2, 9, h + 5, 7); box(0xb88a58, u + a * w / 2, y0, v + b * d / 2, 7, h + 5, 9); }
    box(0x6a4a2a, u, y0, v + d / 2 + 1.3, 7, 8, 1, false); grlFacade(out, {u - w / 2, y0, v - d / 2 - 1.25}, {u + w / 2, y0 + h, v - d / 2 + 1.25}, 4); }
  { const double u = LM_TV.u, v = LM_TV.v;   // the TV tower
    for (double y = 0; y < 170; y += 10) { const double r = 5 - 1.8 * y / 170; box(0xf2efe8, u, y0 + y, v, 2 * r, 10.02, 2 * r); }
    box(0x24323c, u, y0 + 143, v, 18, 14, 12); box(0x24323c, u, y0 + 143, v, 12, 14, 18); box(0xf2efe8, u, y0 + 170, v, 1.2, 30, 1.2, false); }
}
// the meshes: one static part per parcel (and one for the landmarks), built as you come near, dropped when far
void Life::grlTick(const LifeIO& io) {
  if (!grlOn()) return; const double px = io.pos.x - ROX, pz = io.pos.z - ROZ, R = 420;
  if (!grlLmBuilt_) { grlLmBuilt_ = true; std::vector<GrlBox> b; grlLandmarks(b); grlMake(grlLm_, b); }
  const int pi0 = (int)std::floor((px - R) / 100), pi1 = (int)std::floor((px + R) / 100), pj0 = (int)std::floor((pz - R) / 100), pj1 = (int)std::floor((pz + R) / 100); int built = 0;
  for (int i = pi0; i <= pi1 && built < 3; i++) for (int j = pj0; j <= pj1 && built < 3; j++) { const int64_t k = ((int64_t)i << 32) ^ (uint32_t)j; if (grlP_.count(k)) continue; if (std::hypot(i * 100 + 50 - px, j * 100 + 50 - pz) > R) continue;
      grlMake(grlP_[k], grlParcel(i, j)); grlP_[k].i = i; grlP_[k].j = j; built++; }
  for (auto it = grlP_.begin(); it != grlP_.end();) { if (std::hypot(it->second.i * 100 + 50 - px, it->second.j * 100 + 50 - pz) > R + 200) it = grlP_.erase(it); else ++it; }
}
void Life::grlMake(GrlPart& gp, const std::vector<GrlBox>& boxes) {
  CpuPart cp; glm::dvec3 org(1e18); for (auto& b : boxes) org = glm::min(org, b.lo); if (boxes.empty()) return; gp.org = glm::dvec3(ROX, 0, ROZ) + glm::dvec3(org.x, 0, org.z);
  for (auto& b : boxes) { const glm::vec3 c = glm::vec3((b.lo + b.hi) * .5 - glm::dvec3(org.x, 0, org.z)), s = glm::vec3(b.hi - b.lo); cbox(cp, c, s, b.col, glm::mat4(1)); if (b.solid) gp.cols.push_back({b.lo + glm::dvec3(ROX, 0, ROZ), b.hi + glm::dvec3(ROX, 0, ROZ)}); }
  for (auto& v : cp.v) v.flags |= 128;   // never traded for the far view
  gp.gp = std::shared_ptr<GpuPart>(new GpuPart(), [](GpuPart* g) { g->free(); delete g; }); uploadPart(*gp.gp, cp, false, gp.org);
}
void Life::grlDraw(pge::Frame& f) {
  if (!grlOn()) return; if (grlLm_.gp) drawPart(f, *grlLm_.gp, true); for (auto& [k, p] : grlP_) if (p.gp) drawPart(f, *p.gp, true);
}
bool Life::grlHit(double x0, double y0, double z0, double x1, double y1, double z1) const {
  if (!grlOn()) return false; auto test = [&](const GrlPart& p) { for (auto& c : p.cols) if (x1 > c.first.x && x0 < c.second.x && y1 > c.first.y && y0 < c.second.y && z1 > c.first.z && z0 < c.second.z) return true; return false; };
  if (test(grlLm_)) return true; const int i0 = (int)std::floor((x0 - ROX) / 100), i1 = (int)std::floor((x1 - ROX) / 100), j0 = (int)std::floor((z0 - ROZ) / 100), j1 = (int)std::floor((z1 - ROZ) / 100);
  for (int i = i0; i <= i1; i++) for (int j = j0; j <= j1; j++) { auto it = grlP_.find(((int64_t)i << 32) ^ (uint32_t)j); if (it != grlP_.end() && test(it->second)) return true; }
  return false;
}
}  // namespace blocki
