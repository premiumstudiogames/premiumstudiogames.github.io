// ---- the small pieces (the original's MICRO: 1, 5 and 10 cm, the sizes before 20 cm): a 20 cm cell holding 1 cm pieces of any solid block.
// The cell is a hidden block in the world (you stand on it and it's saved with the world); its pieces are drawn here and kept as idx → block
// (idx = x + 20·(y + 20·z), in cm inside the cell). Aiming goes through the pieces 1 cm at a time. Included by life.cpp.
namespace blocki {
constexpr int MICRO_M = 720, MI = 20;
int Life::microG() const { return P.sizeI == 5 ? 1 : P.sizeI == 6 ? 5 : P.sizeI == 7 ? 10 : 0; }
// the first piece or block the ray meets (in cm); prev: the last empty cm before it
bool Life::microRay(const glm::dvec3& o, const glm::dvec3& d, double maxD, glm::ivec3& hit, glm::ivec3& prev, bool& inMicro) const {
  glm::ivec3 last(INT_MIN); bool havePrev = false;
  for (double t = 0; t <= maxD; t += .004) { const glm::dvec3 p = o + d * t; const glm::ivec3 q((int)std::floor(p.x * 100), (int)std::floor(p.y * 100), (int)std::floor(p.z * 100)); if (q == last) continue;
    const glm::ivec3 cl((int)std::floor(q.x / 20.0), (int)std::floor(q.y / 20.0), (int)std::floor(q.z / 20.0)); bool solid = false; inMicro = false;
    if (const Block* b = W.blockAt(cl.x, cl.y, cl.z)) { if (b->m == MICRO_M) { auto it = micro_.find({cl.x, cl.y, cl.z}); if (it != micro_.end()) { const glm::ivec3 L = q - cl * MI; solid = it->second.count(L.x + MI * (L.y + MI * L.z)) > 0; inMicro = solid; } } else solid = b->k != 1; }
    else solid = W.solidCell(cl.x, cl.y, cl.z) && !W.blockAt(cl.x, cl.y, cl.z) && W.cGet(cl.x, cl.y, cl.z) != 0;
    if (solid) { hit = q; if (!havePrev) return false; return true; } prev = q; havePrev = true; last = q; }
  return false; }
bool Life::microPlace(const LifeIO& io) {
  const int g = microG(), h = P.inv.hot[P.inv.sel]; if (!g || h <= 0 || h >= NMATS || MATS[h].k != 0 || h == MICRO_M) return false;
  if (P.mode == Mode::Survival && P.inv.count(h) <= 0) { P.say("خلصت البلوكات من الحقيبة"); return true; }
  glm::ivec3 hit, prev; bool inM = false; if (!microRay(io.eye, glm::dvec3(io.fwd), 6, hit, prev, inM)) return true;
  const glm::ivec3 qa((int)std::floor(prev.x / (double)g) * g, (int)std::floor(prev.y / (double)g) * g, (int)std::floor(prev.z / (double)g) * g);
  const glm::ivec3 cl((int)std::floor(qa.x / 20.0), (int)std::floor(qa.y / 20.0), (int)std::floor(qa.z / 20.0)); const glm::ivec3 L = qa - cl * MI;
  if (cl.y < 0 || cl.y >= HC) { P.say("في الأعماق والجبال العالية تنحط بلوكات متر كاملة بس"); return true; }
  const Block* cur = W.blockAt(cl.x, cl.y, cl.z); if (cur && cur->m != MICRO_M) { P.say("المكان مشغول"); return true; }
  // not inside you
  const glm::dvec3 a0 = glm::dvec3(qa) * .01, a1 = a0 + glm::dvec3(g * .01); if (a1.x > io.pos.x - .3 && a0.x < io.pos.x + .3 && a1.z > io.pos.z - .3 && a0.z < io.pos.z + .3 && a1.y > io.pos.y && a0.y < io.pos.y + 1.8) { P.say("ابتعد قليلًا، القطعة ستكون فوقك"); return true; }
  if (!cur) { if (!W.place(cl.x, cl.y, cl.z, 1, MICRO_M)) { P.say("ما تقدر تحطه هنا"); return true; } W.setHidden(cl.x, cl.y, cl.z, true); }
  auto& M = micro_[{cl.x, cl.y, cl.z}]; int add = 0;
  for (int z = 0; z < g; z++) for (int y = 0; y < g; y++) for (int x = 0; x < g; x++) { const int k = (L.x + x) + MI * ((L.y + y) + MI * (L.z + z)); if (!M.count(k)) { M[k] = h; add++; } }
  if (!add) return true; if (P.mode == Mode::Survival) P.inv.take(h, 1); sound("place", &io.eye, .35f, 1.8f); microMesh_.erase({cl.x, cl.y, cl.z}); return true; }
bool Life::microBreak(const LifeIO& io) {
  glm::ivec3 hit, prev; bool inM = false; if (!microRay(io.eye, glm::dvec3(io.fwd), 6, hit, prev, inM) || !inM) return false;
  const int g = std::max(1, microG()); const glm::ivec3 qa((int)std::floor(hit.x / (double)g) * g, (int)std::floor(hit.y / (double)g) * g, (int)std::floor(hit.z / (double)g) * g);
  const glm::ivec3 cl((int)std::floor(qa.x / 20.0), (int)std::floor(qa.y / 20.0), (int)std::floor(qa.z / 20.0)); const glm::ivec3 L = qa - cl * MI; auto it = micro_.find({cl.x, cl.y, cl.z}); if (it == micro_.end()) return false;
  std::map<int, int> got; for (int z = 0; z < g; z++) for (int y = 0; y < g; y++) for (int x = 0; x < g; x++) { const int k = (L.x + x) + MI * ((L.y + y) + MI * (L.z + z)); auto e = it->second.find(k); if (e != it->second.end()) { got[e->second]++; it->second.erase(e); } }
  if (got.empty()) return true;
  if (P.mode == Mode::Survival) for (auto& [m, n] : got) { const int back = std::max(1, n / std::max(1, g * g * g)); P.give(m, back); }
  if (it->second.empty()) { micro_.erase(it); W.setHidden(cl.x, cl.y, cl.z, false); W.breakAt(cl.x, cl.y, cl.z); }
  microMesh_.erase({cl.x, cl.y, cl.z}); sound("break", &io.eye, .35f, 1.8f); return true; }
// the cells stay hidden (after a load); one whose block went away (an explosion) loses its pieces
void Life::microTick(double dt) {
  microT_ -= (float)dt; if (microT_ > 0) return; microT_ = .5f;
  for (auto it = micro_.begin(); it != micro_.end();) { const auto& k = it->first; if (!W.chunkAt(k[0], k[2])) { ++it; continue; } const Block* b = W.blockAt(k[0], k[1], k[2]);
    if (!b || b->m != MICRO_M) { if (!b && W.chunkAt(k[0], k[2])->gen) { microMesh_.erase(k); it = micro_.erase(it); continue; } if (b && b->m != MICRO_M) { microMesh_.erase(k); it = micro_.erase(it); continue; } ++it; continue; }
    if (!b->hid) W.setHidden(k[0], k[1], k[2], true); if (it->second.empty()) { W.setHidden(k[0], k[1], k[2], false); W.breakAt(k[0], k[1], k[2]); it = micro_.erase(it); continue; } ++it; } }
// drawn: each cell's pieces merged into runs along x (same block), as boxes with the block's own look
void Life::microDraw(CpuPart& cp) {
  for (auto& [k, M] : micro_) { const glm::dvec3 c0(k[0] * C, k[1] * C, k[2] * C); if (glm::length(c0 - io_.eye) > 90 || M.empty()) continue;
    auto& runs = microMesh_[k]; if (runs.empty()) { for (int z = 0; z < MI; z++) for (int y = 0; y < MI; y++) { int x = 0; while (x < MI) { auto e = M.find(x + MI * (y + MI * z)); if (e == M.end()) { x++; continue; } const int m = e->second; int x1 = x + 1;
            while (x1 < MI) { auto f = M.find(x1 + MI * (y + MI * z)); if (f == M.end() || f->second != m) break; x1++; } runs.push_back({x, y, z, x1 - x, m}); x = x1; } } }
    const glm::vec3 o = relA(c0); for (auto& r : runs) { const glm::vec3 mn = o + glm::vec3(r[0], r[1], r[2]) * .01f, mx = mn + glm::vec3(r[3] * .01f, .01f, .01f); addBox(cp, mn, mx, r[4]); } } }
// ---- a full block put on a ramp's sloped face lies on it, turned with the ramp (the original's tiltPlace, shapes 20 / 21): above the ramp
// (in the ramp's own frame) or in front of it; the mesher draws it flush on the slope
static glm::ivec3 wedgeL2W(int r, glm::ivec3 v) { int X = v.x, Y = v.y, Z = v.z; const int tlt = r >> 2; if (tlt == 1) { Y = -Y; X = -X; } else if (tlt == 2) { const int t = Y; Y = -Z; Z = t; } for (int i = 0; i < (r & 3); i++) { const int t = X; X = Z; Z = -t; } return {X, Y, Z}; }
bool Life::tiltPlace(const LifeIO& io) {
  const int h = P.inv.hot[P.inv.sel]; if (!aimOk || h <= 0 || h >= NMATS || MATS[h].k != 0 || MATS[h].shp || h == MICRO_M || P.sizeI >= 5) return false;
  const Block* wb = W.blockAt(aimCell.x, aimCell.y, aimCell.z); if (!wb || wb->m >= NMATS || MATS[wb->m].shp != 1) return false;
  const int r = wb->r & 15, s = wb->s; glm::ivec3 ln(0); bool found = false;
  for (const glm::ivec3 a : {glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 1, 0), glm::ivec3(0, -1, 0), glm::ivec3(0, 0, 1), glm::ivec3(0, 0, -1)}) if (wedgeL2W(r, a) == aimN) { ln = a; found = true; break; }
  if (!found || !(ln.y == 1 || ln.z == 1)) return false;   // the ramp's flat faces: an ordinary block
  if (P.mode == Mode::Survival && P.inv.count(h) <= 0) { P.say("ما بقى منه شي في الحقيبة"); return true; }
  const std::pair<glm::ivec3, int> order[2][2] = {{{glm::ivec3(0, 0, 1), 21}, {glm::ivec3(0, 1, 0), 20}}, {{glm::ivec3(0, 1, 0), 20}, {glm::ivec3(0, 0, 1), 21}}};
  for (auto& [a, sh] : order[ln.z == 1 ? 0 : 1]) { const glm::ivec3 d = wedgeL2W(r, a); const int x = wb->x + d.x * s, y = wb->y + d.y * s, z = wb->z + d.z * s; if (y < 0 || y + s > HC) continue;
    const glm::dvec3 a0 = glm::dvec3(x, y, z) * C, a1 = a0 + glm::dvec3(s * C); if (a1.x > io.pos.x - .3 && a0.x < io.pos.x + .3 && a1.z > io.pos.z - .3 && a0.z < io.pos.z + .3 && a1.y > io.pos.y && a0.y < io.pos.y + 1.8) continue;
    if (!W.place(x, y, z, s, h, s, r | (sh << 4))) continue; if (P.mode == Mode::Survival) P.inv.take(h, 1); sound("place", &io.eye, .6f, 1.f); return true; }
  P.say("ما فيه مكان للقطعة على الميلان"); return true; }
}  // namespace blocki
