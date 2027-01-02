// BLOCK I (C++): the hydraulic lift, as in the original (liftAssemble, liftLoad, liftStart / liftStep / liftCommit, detachFromLift,
// the remote). Included by life.cpp.
namespace blocki {
static constexpr int LIFT_MIN = 5, LIFT_MAX = 50, REMOTE_M = 38;   // its deck from 1 m to 10 m, in 20 cm steps
static constexpr double LIFT_SPEED = 1.35;                         // metres a second (the original's LIFTP.speed)

bool Life::liftOf(glm::ivec3 k, Block& out) const {
  const Block* b = W.blockAt(k.x, k.y, k.z); if (!b || b->m != LIFT || b->x != k.x || b->y != k.y || b->z != k.z) return false; out = *b; return true; }
bool Life::remoteHeld() const {
  const int sel = P.inv.sel; if (P.inv.hot[sel] != REMOTE_M) return false; auto it = remLink.find(sel); if (it == remLink.end()) return false;
  if (lm_.on && glm::ivec3(lm_.L.x, lm_.L.y, lm_.L.z) == it->second) return true; Block L; return liftOf(it->second, L); }
void Life::liftPlaced(int x, int y, int z) {
  const int sel = P.inv.sel; P.inv.hot[sel] = REMOTE_M; P.inv.hn[sel] = 1; remLink[sel] = glm::ivec3(x, y, z);
  W.setHidden(x, y, z, true); lasm_.push_back({glm::ivec3(x, y, z), 0.f, 0});   // it unfolds (drawn here meanwhile)
  sound("place", nullptr, .7f, .7f); { double s = 0, dist = 0; if (trkNear(glm::dvec3((x + 2.5) * C, y * C, (z + 2.5) * C), 3, s, dist) >= 0) { P.say("الرافعة ركبت على السكة: ابنِ القطار فوقها بكفرات القطار، وإذا فصلتها ينزل على السكة على طول"); return; } }
  P.say("صار جهاز التحكم في يدك: الزر الأيمن أو سهم فوق للرفع، والأيسر أو سهم تحت للتنزيل · G يفصل المركبة"); }

// everything placed by hand that touches, going up from the lift's deck (face neighbours), as far as 10 m
std::vector<Block> Life::liftLoad(const Block& L) const {
  std::vector<Block> got; std::set<std::tuple<int, int, int>> seen; std::vector<Block> todo; const int top = L.y + (L.sy ? L.sy : L.s);
  for (int z = L.z; z < L.z + L.s; z++) for (int x = L.x; x < L.x + L.s; x++) if (const Block* q = W.blockAt(x, top, z)) if (q->p && q->m != LIFT && q->m != 720 && !seen.count({q->x, q->y, q->z})) { seen.insert({q->x, q->y, q->z}); todo.push_back(*q); }
  while (!todo.empty() && got.size() < 2000) { const Block q = todo.back(); todo.pop_back(); got.push_back(q); const int qs = q.sy ? q.sy : q.s, qx = footX(q), qz = footZ(q);
    auto look = [&](int x, int y, int z) { const Block* n = W.blockAt(x, y, z); if (!n || !n->p || n->m == LIFT || n->m == 720 || seen.count({n->x, n->y, n->z})) return; if (n->y < top) return;
      if (std::abs(n->x - L.x) * C > 10 || std::abs(n->z - L.z) * C > 10 || (n->y - L.y) * C > 20) return; seen.insert({n->x, n->y, n->z}); todo.push_back(*n); };
    for (int y = q.y; y < q.y + qs; y++) for (int z = q.z; z < q.z + qz; z++) { look(q.x - 1, y, z); look(q.x + qx, y, z); }
    for (int y = q.y; y < q.y + qs; y++) for (int x = q.x; x < q.x + qx; x++) { look(x, y, q.z - 1); look(x, y, q.z + qz); }
    for (int z = q.z; z < q.z + qz; z++) for (int x = q.x; x < q.x + qx; x++) { look(x, q.y - 1, z); look(x, q.y + qs, z); } }
  return got;
}

// what is on the lift becomes a vehicle where it stands (a seat, three wheels and an engine needed); it faces the way its seat faces
bool Life::liftToVehicle(const Block& lift, const LifeIO& io) {
  const std::vector<Block> got = liftLoad(lift); const int ls = lift.sy ? lift.sy : lift.s;
  if (got.empty()) { P.say("ما فيه شي فوق الرافعة"); return true; }
  int seats = 0, wheels = 0, hpw = 0; const Block* seat = nullptr; for (auto& q : got) { seats += q.m == 12; if (q.m == 12 && !seat) seat = &q; wheels += q.m == 13 || q.m == 136 || q.m == 137; hpw += engineHp(q.m); }
  int twh = 0; for (auto& q : got) twh += q.m == 91; int rtr = -1; double rs = 0;   // train wheels: it runs on the rails under the lift
  if (twh >= 2) { double dist = 0; rtr = trkNear(glm::dvec3((lift.x + lift.s * .5) * C, lift.y * C, (lift.z + lift.s * .5) * C), 3.5, rs, dist); if (rtr < 0) { P.say("القطار يمشي على السكة بس، ضعه فوق سكة"); return true; } wheels += twh; }
  std::string miss; if (!seats) miss += " مقعد"; if (wheels < 3) miss += " عجلات (3 على الأقل)"; if (!hpw) miss += " محرك";
  if (!miss.empty()) { P.say("المركبة ناقصها:" + miss); return true; }
  // into the vehicle's frame: turned the way the seat faces (by quarter turns; no seat: the way you look), its wheels' bottom at 0
  const double yaw = seat ? (seat->r & 3) * (PI / 2) : std::round(io.yaw / (PI / 2)) * (PI / 2); const double cy = std::cos(yaw), sy = std::sin(yaw);
  const glm::dvec3 org((lift.x + lift.s * .5) * C, (lift.y + ls) * C, (lift.z + lift.s * .5) * C); double ymin = 1e9; for (auto& q : got) ymin = std::min(ymin, q.y * C);
  Car c; c.m = 0; c.hp = -1; c.yaw = yaw; c.p = glm::dvec3(org.x, ymin, org.z);
  for (auto& q : got) { const double qs = (q.sy ? q.sy : q.s) * C; const glm::dvec3 ctr((q.x + footX(q) * .5) * C - org.x, q.y * C - ymin, (q.z + footZ(q) * .5) * C - org.z);
    const double lx = ctr.x * cy - ctr.z * sy, lz = ctr.x * sy + ctr.z * cy; const float s = (float)(q.s * C);
    const int qt = (int)std::lround(yaw / (PI / 2)); CarPart cpq{glm::vec3(0), s, (float)qs, q.m, (((q.r & 3) - qt) % 4 + 4) % 4};
    cpq.lo = glm::vec3((float)lx - cpq.W() * .5f, (float)ctr.y, (float)lz - cpq.D() * .5f); { auto it = emd_.find({q.x, q.y, q.z}); if (it != emd_.end()) { cpq.md = it->second; emd_.erase(it); } } c.parts.push_back(cpq); }
  for (auto& q : got) W.breakAt(q.x, q.y, q.z);
  carDims(c); if (rtr >= 0) { c.rail = true; c.rsTr = rtr; c.rsS = rs; glm::dvec3 p, tan; trkAt(tracks[rtr], rs, p, tan); const glm::dvec3 f(-std::sin(yaw), 0, -std::cos(yaw)); c.rsDir = glm::dot(f, tan) >= 0 ? 1 : -1; c.p = p; c.yaw = yawOf(tan * (double)c.rsDir); }
  cars.push_back(c); sound("place", &c.p, 1.f, .6f);
  int hpT = 0; for (auto& q : cars.back().parts) if (engineHp(q.m) > 0) hpT += engCyl(q.m) ? engHP(q.m, q.md).total : engineHp(q.m); if (!hpT) hpT = hpw;   // with the engines' mods
  char b[160]; std::snprintf(b, sizeof b, "فُصلت المركبة عن الرافعة: %d قطعة · %d حصان · اركبها بحرف F", (int)got.size(), hpT); P.say(b); stat("vehBuilt"); return true;
}
bool Life::liftDetach(const LifeIO& io) {
  if (!remoteHeld()) return false; if (lm_.on) { lm_.holding = false; liftDir = 0; return true; }
  Block L; if (!liftOf(remLink[P.inv.sel], L)) { P.say("الرافعة غير موجودة"); return true; } return liftToVehicle(L, io); }

// ---- moving: the lift and its load leave the world while they move (drawn here), and go back in at the 20 cm step they stop at
static bool liftFree(const Chunks& W, int x, int y, int z, int fx, int fz, int sy) {
  for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + fz; zz++) for (int xx = x; xx < x + fx; xx++) { const Block* b = W.blockAt(xx, yy, zz); if ((b && b->k != 1) || W.cGet(xx, yy, zz) > 0) return false; } return true; }
void Life::liftTick(double dt, LifeIO& io) {
  // the unfolding of a lift just put down
  for (size_t i = lasm_.size(); i-- > 0;) { LiftAsm& A = lasm_[i]; A.t += (float)dt; Block L; if (!liftOf(A.k, L)) { lasm_.erase(lasm_.begin() + i); continue; }
    const float u = std::min(1.f, A.t / 2.1f); const glm::dvec3 at((L.x + 2.5) * C, L.y * C + .4, (L.z + 2.5) * C);
    static const float EV[] = {.36f, .42f, .58f, .68f, .8f, .83f, .86f, .89f}; while (A.ev < 8 && u >= EV[A.ev]) { sound("click", &at, .45f, .6f + A.ev * .1f); A.ev++; }
    if (u >= 1) { W.setHidden(A.k.x, A.k.y, A.k.z, false); sound("place", &at, .7f, .5f); lasm_.erase(lasm_.begin() + i); } }
  // a remote whose lift is gone (broken) is a lift again
  for (auto it = remLink.begin(); it != remLink.end();) { const int i = it->first; Block L;
    const bool moving = lm_.on && glm::ivec3(lm_.L.x, lm_.L.y, lm_.L.z) == it->second;
    if (P.inv.hot[i] != REMOTE_M) {   // the remote moved to another square (dragged, swapped): its link goes with it
      int j = -1; for (int q = 0; q < HOTN && j < 0; q++) if (P.inv.hot[q] == REMOTE_M && !remLink.count(q)) j = q;
      const glm::ivec3 k = it->second; it = remLink.erase(it); if (j >= 0) { remLink[j] = k; it = remLink.begin(); } continue; }
    if (!moving && !liftOf(it->second, L)) { P.inv.hot[i] = LIFT; P.inv.hn[i] = 1; it = remLink.erase(it); continue; } ++it; }
  if (!remoteHeld()) liftDir = 0;
  // start moving
  if (liftDir && !lm_.on) { Block L; if (liftOf(remLink[P.inv.sel], L)) {
      const glm::dvec3 c((L.x + 2.5) * C, L.y * C, (L.z + 2.5) * C); if (glm::length(glm::dvec2(c.x - io.pos.x, c.z - io.pos.z)) > 40) { P.say("الرافعة بعيدة جدًا، اقترب منها"); liftDir = 0; }
      else { for (auto& A : lasm_) if (A.k == glm::ivec3(L.x, L.y, L.z)) A.t = 99;
        lm_ = LiftMove(); lm_.on = true; lm_.L = L; lm_.list = liftLoad(L); lm_.dir = liftDir; lm_.holding = true;
        glm::dvec3 a(L.x, L.y, L.z), b(L.x + L.s, L.y, L.z + L.s); for (auto& q : lm_.list) { a = glm::min(a, glm::dvec3(q.x, q.y, q.z)); b = glm::max(b, glm::dvec3(q.x + footX(q), q.y, q.z + footZ(q))); }
        lm_.box0 = a * C; lm_.box1 = b * C;
        for (auto& q : lm_.list) W.breakAt(q.x, q.y, q.z); W.breakAt(L.x, L.y, L.z); sound("click", &c, .6f, .5f); } } }
  if (!lm_.on) return;
  LiftMove& A = lm_; const int sy0 = A.L.sy ? A.L.sy : A.L.s;
  auto valid = [&](int k) { const int sy = sy0 + k; if (sy < LIFT_MIN || sy > LIFT_MAX) return false; if (!liftFree(W, A.L.x, A.L.y, A.L.z, A.L.s, A.L.s, sy)) return false;
    for (auto& q : A.list) if (!liftFree(W, q.x, q.y + k, q.z, footX(q), footZ(q), q.sy ? q.sy : q.s)) return false; return true; };
  if (liftDir) { A.holding = true; if (liftDir != A.dir) { A.dir = liftDir; A.warned = false; } } else A.holding = false;
  if (A.holding) { const double want = A.dir * LIFT_SPEED, dv = want - A.v, mx = 4.5 * dt; A.v += std::clamp(dv, -mx, mx); A.settle = 0; }
  else { const int kt = std::clamp((int)std::lround((A.off + A.v * .06) / C), A.lo, A.hi); const double d = kt * C - A.off; A.settle += dt; A.v += (d * 170 - A.v * 17) * dt;
    if ((std::fabs(d) < .0015 && std::fabs(A.v) < .02) || A.settle > 1.2) { A.off = kt * C;
      // commit: back into the world at the step it stopped at
      const int k = kt; W.place(A.L.x, A.L.y, A.L.z, A.L.s, LIFT, sy0 + k, A.L.r);
      for (auto& q : A.list) W.place(q.x, q.y + k, q.z, q.s, q.m, q.sy, q.r);
      if (k) { std::vector<std::pair<std::array<int, 3>, EngMd>> mv; for (auto& q : A.list) { auto it = emd_.find({q.x, q.y, q.z}); if (it != emd_.end()) { mv.push_back({{q.x, q.y + k, q.z}, it->second}); emd_.erase(it); } } for (auto& [kk, d] : mv) emd_[kk] = d; }   // engines' mods ride with them
      const glm::dvec3 c((A.L.x + 2.5) * C, (A.L.y + sy0 + k) * C, (A.L.z + 2.5) * C); sound("place", &c, .6f, .55f); lm_ = LiftMove(); return; } }
  A.stepAcc += std::fabs(A.v) * dt; if (A.stepAcc >= C) { A.stepAcc -= C; const glm::dvec3 c((A.L.x + 2.5) * C, A.L.y * C + .3, (A.L.z + 2.5) * C); sound("click", &c, .18f, 1.4f); }   // a soft click every 20 cm
  double no = A.off + A.v * dt;
  while (no / C > A.hi + 1e-6) { if (valid(A.hi + 1)) A.hi++; else { no = A.hi * C; if (A.v > .3 && !A.warned) { P.say(sy0 + A.hi >= LIFT_MAX ? "الرافعة في أعلى ارتفاع" : "لا توجد مساحة كافية"); A.warned = true; } A.v = 0; break; } }
  while (no / C < A.lo - 1e-6) { if (valid(A.lo - 1)) A.lo--; else { no = A.lo * C; if (A.v < -.3 && !A.warned) { P.say(sy0 + A.lo <= LIFT_MIN ? "الرافعة في أدنى ارتفاع" : "لا توجد مساحة كافية"); A.warned = true; } A.v = 0; break; } }
  A.off = no; (void)io;
}
// standing on the moving lift's deck or its load: the highest top under (x, z) not far above the feet
bool Life::liftFloor(double x, double z, double y, double& top) const {
  if (!lm_.on) return false; const LiftMove& A = lm_; bool any = false; top = -1e9; const double pw = .3;
  auto test = [&](double x0, double z0, double x1, double z1, double t) { if (x + pw > x0 && x - pw < x1 && z + pw > z0 && z - pw < z1 && t <= y + .45 && t > top) { top = t; any = true; } };
  const int sy0 = A.L.sy ? A.L.sy : A.L.s; test(A.L.x * C, A.L.z * C, (A.L.x + A.L.s) * C, (A.L.z + A.L.s) * C, (A.L.y + sy0) * C + A.off);
  for (auto& q : A.list) test(q.x * C, q.z * C, (q.x + footX(q)) * C, (q.z + footZ(q)) * C, (q.y + (q.sy ? q.sy : q.s)) * C + A.off);
  return any;
}
void Life::liftDraw(CpuPart& cp) {
  for (const LiftAsm& A : lasm_) { Block L; if (!liftOf(A.k, L)) continue; const float u = std::min(1.f, A.t / 2.1f);
    buildLiftAt(cp, glm::translate(glm::mat4(1), relA(glm::dvec3((L.x + 2.5) * C, L.y * C, (L.z + 2.5) * C))), (L.sy ? L.sy : L.s) * (float)C, u); }
  if (!lm_.on) return; const LiftMove& A = lm_; const int sy0 = A.L.sy ? A.L.sy : A.L.s; const float off = (float)A.off;
  buildLiftAt(cp, glm::translate(glm::mat4(1), relA(glm::dvec3((A.L.x + 2.5) * C, A.L.y * C, (A.L.z + 2.5) * C))), sy0 * (float)C + off, 1.f);
  for (const Block& q : A.list) { const double e = q.s * C; const int qx = footX(q), qz = footZ(q);
    if (hasModel(q.m)) { const glm::mat4 M = glm::translate(glm::mat4(1), relA(glm::dvec3((q.x + qx / 2.0) * C, q.y * C + A.off, (q.z + qz / 2.0) * C))) * glm::rotate(glm::mat4(1), (q.r & 3) * 1.5707963f, glm::vec3(0, 1, 0));
      buildModelAt(cp, q.m, M, (float)e); continue; }
    const glm::vec3 mn = relA(glm::dvec3(q.x * C, q.y * C + A.off, q.z * C)), mx = relA(glm::dvec3((q.x + qx) * C, (q.y + (q.sy ? q.sy : q.s)) * C + A.off, (q.z + qz) * C)); addBox(cp, mn, mx, q.m); }
}
void Life::liftHud(ImDrawList* dl, const ImVec2& S, float K) {
  if (!remoteHeld()) return; Block L{}; const bool mv = lm_.on; if (!mv && !liftOf(remLink[P.inv.sel], L)) return;
  const double h = mv ? ((lm_.L.sy ? lm_.L.sy : lm_.L.s) * C + lm_.off) : (L.sy ? L.sy : L.s) * C;
  const float w = 300 * K, hh = 118 * K, x0 = S.x - w - 18 * K, y0 = S.y * .5f - hh * .5f;
  dl->AddRectFilled({x0, y0}, {x0 + w, y0 + hh}, IM_COL32(16, 22, 30, 225), 8 * K); dl->AddRect({x0, y0}, {x0 + w, y0 + hh}, IM_COL32(243, 197, 22, 200), 8 * K, 0, 2 * K);
  auto T = [&](float y, float sz, ImU32 col, const std::string& s) { const std::string v = pge::visualText(s); ImFont* f = ImGui::GetFont(); const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); dl->AddText(f, sz, {x0 + w - 14 * K - ts.x, y}, col, v.c_str()); };
  T(y0 + 10 * K, 18 * K, IM_COL32(243, 197, 22, 255), "جهاز التحكم");
  char b[64]; std::snprintf(b, sizeof b, "%.1f m", h); { ImFont* f = ImGui::GetFont(); dl->AddText(f, 26 * K, {x0 + 16 * K, y0 + 8 * K}, IM_COL32(255, 255, 255, 255), b); }
  T(y0 + 42 * K, 15 * K, IM_COL32(225, 230, 235, 255), (liftDir > 0 ? std::string("• ") : "") + "ارفع: الزر الأيمن أو سهم فوق");
  T(y0 + 64 * K, 15 * K, IM_COL32(225, 230, 235, 255), (liftDir < 0 ? std::string("• ") : "") + "نزّل: الزر الأيسر أو سهم تحت");
  T(y0 + 88 * K, 15 * K, IM_COL32(52, 195, 255, 255), "فصل المركبة: G");
}
}  // namespace blocki
