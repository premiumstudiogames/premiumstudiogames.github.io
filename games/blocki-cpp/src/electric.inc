// ---- electricity (the original's «ELECTRICITY: devices, ports and the power network»): every device has ports — outputs (green)
// and inputs (orange). A cable laid from an output to an input links them; power is counted in watts and flows output → input,
// evaluated 5 times a second (6 passes so chains settle). Sources make power, batteries store it, the branch / splitter /
// combiner share it, the logic parts decide, the consumers use it (lights, siren, neon sign, door controller, tesla coil,
// turret, electric furnace). Cables run along the axes from port to port (at most 20 m); the remote sends a 2 s pulse
namespace blocki {
struct ElPort { const char* id; bool out; float pos[3]; int n[3]; const char* label; };
struct ElDef { int m; const char* k; float h; int need, out, cap, max; char cfg; uint32_t light; std::vector<ElPort> ports; const char* desc; bool creative; };
static ElPort PF(const char* id, bool out, char face, float u, float v, const char* label) {
  ElPort p{id, out, {u, v, 0}, {0, 0, -1}, label};
  if (face == 'b') { p.pos[2] = 1; p.n[2] = 1; } else if (face == 'l') { p.pos[0] = 0; p.pos[1] = v; p.pos[2] = u; p.n[2] = 0; p.n[0] = -1; } else if (face == 'r') { p.pos[0] = 1; p.pos[1] = v; p.pos[2] = u; p.n[2] = 0; p.n[0] = 1; }
  else if (face == 't') { p.pos[0] = u; p.pos[1] = 1; p.pos[2] = v; p.n[2] = 0; p.n[1] = 1; }
  return p; }
static ElPort PP(const char* id, bool out, float x, float y, float z, const char* label) { return ElPort{id, out, {x, y, z}, {0, 0, -1}, label}; }
static const bool O_ = true, I_ = false;
// cfg: f fuel · b branch · t timer · c count · q frequency · r range · l colour · n neon · s switch (toggle)
static const std::vector<ElDef>& elDefs() {
  static const std::vector<ElDef> D = {
    {636, "gen", .75f, 0, 40, 0, 0, 'f', 0, {PF("o", O_, 'f', .68f, .33f, "الخرج")}, "يشتغل بالفحم: كل فحمة تكفي دقيقتين · 40 واط", false},
    {637, "solar", .45f, 0, 20, 0, 0, 0, 0, {PF("o", O_, 'f', .5f, .2f, "الخرج")}, "يعطي لين 20 واط في الشمس", false},
    {638, "solarL", .3f, 0, 60, 0, 0, 0, 0, {PF("o", O_, 'f', .5f, .3f, "الخرج")}, "يعطي لين 60 واط في الشمس", false},
    {639, "wind", 3, 0, 50, 0, 0, 0, 0, {PF("o", O_, 'f', .5f, .12f, "الخرج")}, "كل ما كان أعلى، أعطى أكثر (لين 50 واط)", false},
    {640, "water", 1, 0, 30, 0, 0, 0, 0, {PF("o", O_, 'f', .84f, .11f, "الخرج")}, "30 واط إذا كانت جنب الماي", false},
    {641, "testgen", 1, 0, 1000, 0, 0, 0, 0, {PF("o", O_, 'f', .5f, .5f, "الخرج")}, "طاقة بلا حدود (1000 واط) · للإبداعي", true},
    {642, "batS", 1, 0, 0, 9000, 10, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الشحن"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تطلّع لين 10 واط", false},
    {643, "batM", 1, 0, 0, 90000, 50, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الشحن"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تطلّع لين 50 واط", false},
    {644, "batL", 1, 0, 0, 360000, 100, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الشحن"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تطلّع لين 100 واط", false},
    {706, "batE", 1, 0, 0, 90000, 50, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الشحن"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "بطارية محرك 12 فولت · تطلّع لين 50 واط", false},
    {645, "branch", 1, 0, 0, 0, 0, 'b', 0, {PF("i", I_, 'b', .5f, .5f, "الدخل"), PF("o1", O_, 'f', .3f, .5f, "الفرع"), PF("o2", O_, 'f', .72f, .5f, "الباقي")}, "يطلّع كمية تحددها من طرف، والباقي من الطرف الثاني", false},
    {646, "split", 1, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الدخل"), PF("o1", O_, 'f', .2f, .5f, "1"), PF("o2", O_, 'f', .5f, .5f, "2"), PF("o3", O_, 'f', .8f, .5f, "3")}, "يقسم الطاقة على ثلاث مخارج بالتساوي", false},
    {647, "comb", 1, 0, 0, 0, 0, 0, 0, {PF("a", I_, 'b', .28f, .5f, "دخل 1"), PF("b", I_, 'b', .72f, .5f, "دخل 2"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "يجمع دخلين في خرج واحد", false},
    {648, "block", 1, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الطاقة"), PF("k", I_, 'l', .5f, .5f, "المنع"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "يقطع الطاقة إذا وصله شي من الجنب", false},
    {649, "and", 1, 0, 0, 0, 0, 0, 0, {PF("a", I_, 'b', .28f, .5f, "أ"), PF("b", I_, 'b', .72f, .5f, "ب"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تمرر إذا الدخلين شغالين", false},
    {650, "or", 1, 0, 0, 0, 0, 0, 0, {PF("a", I_, 'b', .28f, .5f, "أ"), PF("b", I_, 'b', .72f, .5f, "ب"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تمرر إذا واحد منهم أو الاثنين شغالين", false},
    {651, "xor", 1, 0, 0, 0, 0, 0, 0, {PF("a", I_, 'b', .28f, .5f, "أ"), PF("b", I_, 'b', .72f, .5f, "ب"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تمرر إذا واحد بس شغال", false},
    {652, "rand", 1, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .3f, .5f, "الطاقة"), PF("t", I_, 'l', .5f, .5f, "التشغيل"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "كل ما انشحن التشغيل يقرر عشوائي: يمرر أو لا", false},
    {653, "mem", 1, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الطاقة"), PF("s", I_, 'l', .5f, .5f, "تشغيل"), PF("r", I_, 'r', .5f, .5f, "مسح"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تحفظ حالتها: «تشغيل» تخليها تمرر و«مسح» يوقفها", false},
    {654, "timer", 1, 0, 0, 0, 0, 't', 0, {PF("i", I_, 'b', .5f, .5f, "الطاقة"), PF("t", I_, 'l', .5f, .5f, "التشغيل"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "إذا انشحن التشغيل يمرر الطاقة لعدد ثواني تحدده", false},
    {655, "count", 1, 0, 0, 0, 0, 'c', 0, {PF("i", I_, 'b', .5f, .5f, "الطاقة"), PF("t", I_, 'l', .5f, .5f, "عدّ"), PF("r", I_, 'r', .5f, .5f, "تصفير"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "يعد النبضات ويمرر لما يوصل للرقم اللي تحدده", false},
    {656, "switch", 1, 0, 0, 0, 0, 's', 0, {PP("i", I_, .25f, .1f, .85f, "الدخل"), PP("o", O_, .75f, .1f, .85f, "الخرج")}, "اضغط عليه يشغّل ويطفي", false},
    {657, "button", 1, 0, 0, 0, 0, 0, 0, {PP("i", I_, .25f, .1f, .85f, "الدخل"), PP("o", O_, .75f, .1f, .85f, "الخرج")}, "اضغطه: يمرر ثانية ونص", false},
    {658, "pad", .06f, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الدخل"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "تشتغل إذا أحد وقف فوقها", false},
    {659, "sense", 1, 0, 0, 0, 0, 'r', 0, {PF("i", I_, 'b', .5f, .25f, "الدخل"), PF("o", O_, 'f', .7f, .25f, "الخرج")}, "يشتغل إذا قرّب لاعب أو كائن", false},
    {660, "laser", 1, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الدخل"), PF("o", O_, 't', .5f, .75f, "الخرج")}, "يطلق خط ليزر قدّامه 10 متر، ويشتغل إذا قطعه أحد", false},
    {661, "seis", 1, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الدخل"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "يشتغل 5 ثواني إذا صار انفجار قريب (40 متر)", false},
    {662, "target", 1.4f, 0, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .6f, .07f, "الدخل"), PF("o", O_, 'b', .4f, .07f, "الخرج")}, "إذا ضربته رصاصة يمرر 3 ثواني", false},
    {663, "rfTx", 1, 0, 0, 0, 0, 'q', 0, {PF("i", I_, 'b', .5f, .5f, "الدخل")}, "إذا وصله طاقة يرسل على تردد تختاره", false},
    {664, "rfRx", 1, 0, 0, 0, 0, 'q', 0, {PF("i", I_, 'b', .5f, .5f, "الطاقة"), PF("o", O_, 'f', .5f, .5f, "الخرج")}, "يمرر الطاقة إذا التردد حقه شغال", false},
    {665, "lampC", .3f, 5, 0, 0, 0, 'l', 0xfff2d8, {PF("i", I_, 'b', .5f, .8f, "الدخل")}, "5 واط", false},
    {666, "lampW", 1, 3, 0, 0, 0, 'l', 0xffe2b0, {PF("i", I_, 'b', .5f, .5f, "الدخل")}, "3 واط", false},
    {667, "flash", 1, 3, 0, 0, 0, 'l', 0xff6a10, {PF("i", I_, 'b', .5f, .3f, "الدخل")}, "يومض · 3 واط", false},
    {668, "spot", 1.1f, 10, 0, 0, 0, 0, 0xf4f8ff, {PF("i", I_, 'b', .5f, .15f, "الدخل")}, "شعاع قوي قدّامه · 10 واط", false},
    {669, "siren", 1, 5, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .3f, "الدخل")}, "تصفّر إذا وصلها كهرباء · 5 واط", false},
    {670, "neon", .5f, 5, 0, 0, 0, 'n', 0, {PF("i", I_, 'b', .5f, .5f, "الدخل")}, "تكتب فيها اللي تبي بلون تختاره · 5 واط", false},
    {671, "door", 1, 1, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .5f, "الدخل")}, "حطه جنب باب: يفتحه إذا وصله كهرباء ويقفله إذا انقطعت · 1 واط", false},
    {672, "tesla", 2.2f, 30, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .08f, "الدخل")}, "يصعق الأعداء القريبين (5 متر) · 30 واط", false},
    {673, "turret", 1.1f, 10, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .12f, "الدخل")}, "يرمي على الزومبي والأعداء لين 25 متر · 10 واط", false},
    {674, "efurn", 1, 20, 0, 0, 0, 0, 0, {PF("i", I_, 'b', .5f, .2f, "الدخل")}, "يذوّب الخامات اللي تحطها فيه بدون وقود · 20 واط", false}};
  return D; }
static const ElDef* elDef(int m) { static std::map<int, const ElDef*> idx; if (idx.empty()) for (auto& d : elDefs()) idx[d.m] = &d; auto it = idx.find(m); return it == idx.end() ? nullptr : it->second; }
static int elPortIx(const ElDef& d, const char* id) { for (size_t i = 0; i < d.ports.size(); i++) if (!std::strcmp(d.ports[i].id, id)) return (int)i; return -1; }
static const char* elName(int m) { return MAT_NAME[m]; }
static bool isElDev(int m) { return elDef(m) != nullptr; }
static double elNow() { return SDL_GetTicks() / 1000.0; }
static uint32_t rgbCol(uint32_t c) { return c; }

Life::ElSt& Life::elState(const glm::ivec3& k, int m) {
  auto it = elSt_.find(k); if (it != elSt_.end() && it->second.m == m) return it->second;
  ElSt s; s.m = m; const ElDef* d = elDef(m); if (d) { if (d->light) s.c = d->light; if (d->cfg == 'n') s.c = 0xff2a8a; if (d->cfg == 'f') s.on = 1; if (d->cfg == 's') s.on = 0; }
  elSt_[k] = s; return elSt_[k]; }
// a port's place in the world (and the way it faces): the device's turn r, its height h
glm::dvec3 Life::elPortWorld(const Block& b, int port, glm::ivec3* nrm) const {
  const ElDef* d = elDef(b.m); if (!d || port < 0 || port >= (int)d->ports.size()) return glm::dvec3((b.x + b.s * .5) * C, (b.y + .5) * C, (b.z + b.s * .5) * C);
  const ElPort& p = d->ports[port]; const double e = b.s * C, a = (b.r & 3) * PI / 2, ca = std::cos(a), sa = std::sin(a), h = d->h, off = (.05 + .025 * .6) / e;
  const double lx = (p.pos[0] - .5) + p.n[0] * off, ly = p.n[1] ? h + off : p.pos[1] * h, lz = (p.pos[2] - .5) + p.n[2] * off;
  const double rx = lx * ca + lz * sa, rz = -lx * sa + lz * ca;
  if (nrm) *nrm = glm::ivec3((int)std::lround(p.n[0] * ca + p.n[2] * sa), p.n[1], (int)std::lround(-p.n[0] * sa + p.n[2] * ca));
  return glm::dvec3(b.x * C + e / 2 + rx * e, b.y * C + ly * e, b.z * C + e / 2 + rz * e); }
bool Life::elPortUsed(const glm::ivec3& k, int port) const { for (auto& l : links) if ((l.a == k && l.ap == port) || (l.b == k && l.bp == port)) return true; return false; }
// the cable's way: from the port a short stub straight out, then along the axes (the longest first), then into the other port
std::vector<glm::dvec3> Life::elRoute(const glm::dvec3& A, const glm::ivec3& na, const glm::dvec3& B, const glm::ivec3& nb) const {
  std::vector<glm::dvec3> pts{A}; const glm::dvec3 s0 = A + glm::dvec3(na) * .08, s1 = B + glm::dvec3(nb) * .08; pts.push_back(s0); glm::dvec3 cur = s0;
  int ax[3] = {0, 1, 2}; std::sort(ax, ax + 3, [&](int i, int j) { return std::fabs(s1[i] - s0[i]) > std::fabs(s1[j] - s0[j]); });
  for (int k : ax) { if (std::fabs(s1[k] - cur[k]) < 1e-4) continue; cur[k] = s1[k]; pts.push_back(cur); }
  pts.push_back(B); return pts; }
static double routeLen(const std::vector<glm::dvec3>& p) { double L = 0; for (size_t i = 1; i < p.size(); i++) L += glm::length(p[i] - p[i - 1]); return L; }
bool Life::elLinkPts(const Link& l, std::vector<glm::dvec3>& pts) const {
  const Block* a = W.blockAt(l.a.x, l.a.y, l.a.z); const Block* b = W.blockAt(l.b.x, l.b.y, l.b.z); if (!a || !b) return false;
  glm::ivec3 na, nb; const glm::dvec3 A = elPortWorld(*a, l.ap, &na), B = elPortWorld(*b, l.bp, &nb); pts = elRoute(A, na, B, nb); return true; }

// ---- the network
void Life::powerTick() {
  const double now = elNow(), R = 64;
  std::vector<ElDev>& ds = elDevs_; std::map<glm::ivec3, int, IvLess> at; std::vector<ElDev> keep; keep.swap(ds);
  for (const Chunk* c : W.loaded()) { if (std::fabs((c->x0 + CS / 2) * C - io_.pos.x) > R + CS * C || std::fabs((c->z0 + CS / 2) * C - io_.pos.z) > R + CS * C) continue;
    for (size_t i = 1; i < c->b.size(); i++) { const Block& b = c->b[i]; if (b.s <= 0 || b.hid || !isElDev(b.m)) continue; ElDev d; d.b = b; d.k = glm::ivec3(b.x, b.y, b.z);
      for (auto& o : keep) if (o.k == d.k && o.b.m == b.m) { std::memcpy(d.outW, o.outW, sizeof d.outW); d.act = o.act; d.wasOn = o.wasOn; d.until = o.until; d.zT = o.zT; d.fT = o.fT; d.sT = o.sT; d.aim = o.aim; break; }
      at[d.k] = (int)ds.size(); ds.push_back(d); } }
  // old saves: links from before the ports (device to device): the first free output of one, the first free input of the other
  for (auto& l : links) if (l.ap < 0 || l.bp < 0) { const Block* a = W.blockAt(l.a.x, l.a.y, l.a.z); const Block* b = W.blockAt(l.b.x, l.b.y, l.b.z); if (!a || !b) continue; const ElDef* da = elDef(a->m); const ElDef* db = elDef(b->m); if (!da || !db) continue;
    auto first = [&](const ElDef& d, const glm::ivec3& k, bool out) { for (size_t i = 0; i < d.ports.size(); i++) if (d.ports[i].out == out && !elPortUsed(k, (int)i)) return (int)i; return -1; };
    int ap = first(*da, l.a, true), bp = first(*db, l.b, false); if (ap < 0 || bp < 0) { std::swap(l.a, l.b); ap = first(*db, l.a, true); bp = first(*da, l.b, false); }
    l.ap = ap < 0 ? 0 : ap; l.bp = bp < 0 ? 0 : bp; }
  // cables whose device is gone (near you) go too
  for (size_t i = 0; i < links.size();) { const bool aliveA = W.blockAt(links[i].a.x, links[i].a.y, links[i].a.z), aliveB = W.blockAt(links[i].b.x, links[i].b.y, links[i].b.z);
    if ((!aliveA || !aliveB) && glm::length(glm::dvec3(links[i].a) * C - io_.pos) < R - 8) { links.erase(links.begin() + i); continue; } i++; }
  const double dt = .25;
  // the radio: senders that get power, the remote's pulses
  auto ev = [&](ElDev& D, double sdt, const std::set<int>& rf, bool last) {
    const ElDef& d = *elDef(D.b.m); ElSt& st = elState(D.k, D.b.m); auto in = [&](const char* id) { const int p = elPortIx(d, id); return p < 0 ? 0.0 : D.inW[p]; };
    double O[4] = {0, 0, 0, 0}; auto set = [&](const char* id, double v) { const int p = elPortIx(d, id); if (p >= 0) O[p] = v; }; bool act = false; const std::string k = d.k;
    const glm::dvec3 ctr((D.b.x + D.b.s * .5) * C, D.b.y * C + d.h * D.b.s * C / 2, (D.b.z + D.b.s * .5) * C);
    auto beings = [&](const std::function<bool(const glm::dvec3&)>& f) { if (f(io_.pos)) return true; for (auto& r : remotes) if (r.has && f(r.p)) return true; for (auto& m : mobs) if (m.hp > 0 && f(m.p)) return true; return false; };
    if (k == "gen") { const bool on = st.on && st.fuel > 0; if (on && last) { st.burn += sdt * 6; if (st.burn >= 120) { st.burn = 0; st.fuel--; } } set("o", on ? d.out : 0); act = on; }
    else if (k == "solar" || k == "solarL") { const double sunY = std::sin(2 * PI * (tod - .25)), sun = std::clamp((sunY - .02) * 2.2, 0.0, 1.0); double sky = 1;
      for (int y = D.b.y + (int)std::ceil(d.h * D.b.s) + 1; y < D.b.y + 60; y += 3) if (W.blockAt(D.b.x + D.b.s / 2, y, D.b.z + D.b.s / 2)) { sky = .15; break; }
      set("o", std::round(d.out * sun * sky)); act = O[0] > 0; }
    else if (k == "wind") { const double hgt = D.b.y * C + 3, w = std::clamp((hgt - 2) / 30, 0.0, 1.0) * (.6 + .4 * std::sin(now * .13 + D.b.x)); set("o", std::round(d.out * w)); act = O[0] > 0; }
    else if (k == "water") { bool wet = false; for (int x = D.b.x - 1; x <= D.b.x + D.b.s && !wet; x++) for (int z = D.b.z - 1; z <= D.b.z + D.b.s && !wet; z++) for (int y = D.b.y - 1; y <= D.b.y + 3; y++) if (W.waterAt(x, y, z)) { wet = true; break; }
      set("o", wet ? d.out : 0); act = wet; }
    else if (k == "testgen") { set("o", d.out); act = true; }
    else if (d.cap) { set("o", st.e > 0 ? d.max : 0); act = st.e > 0; }
    else if (k == "branch") { const double a = std::min(in("i"), st.amt); set("o1", a); set("o2", std::max(0.0, in("i") - a)); act = in("i") > 0; }
    else if (k == "split") { set("o1", in("i") / 3); set("o2", in("i") / 3); set("o3", in("i") / 3); act = in("i") > 0; }
    else if (k == "comb") { set("o", in("a") + in("b")); act = in("a") + in("b") > 0; }
    else if (k == "block") { set("o", in("k") > 0 ? 0 : in("i")); act = in("k") <= 0 && in("i") > 0; }
    else if (k == "and") { const bool on = in("a") > 0 && in("b") > 0; set("o", on ? std::max(in("a"), in("b")) : 0); act = on; }
    else if (k == "or") { const bool on = in("a") > 0 || in("b") > 0; set("o", on ? std::max(in("a"), in("b")) : 0); act = on; }
    else if (k == "xor") { const bool on = (in("a") > 0) != (in("b") > 0); set("o", on ? std::max(in("a"), in("b")) : 0); act = on; }
    else if (k == "rand") { const bool t = in("t") > 0; if (last) { if (t && !st.pt) st.v = std::uniform_real_distribution<double>(0, 1)(rng_) < .5; st.pt = t; } set("o", st.v ? in("i") : 0); act = st.v && in("i") > 0; }
    else if (k == "mem") { if (last) { if (in("r") > 0) st.v = 0; else if (in("s") > 0) st.v = 1; } set("o", st.v ? in("i") : 0); act = st.v; }
    else if (k == "timer") { const bool t = in("t") > 0; if (last) { if (t && !st.pt) D.until = now + st.sec; st.pt = t; } const bool on = D.until > now; set("o", on ? in("i") : 0); act = on; }
    else if (k == "count") { const bool t = in("t") > 0; if (last) { if (in("r") > 0) st.n = 0; else if (t && !st.pt) st.n = std::min(9999, st.n + 1); st.pt = t; } const bool on = st.n >= st.tgt; set("o", on ? in("i") : 0); act = on; }
    else if (k == "switch") { set("o", st.on ? in("i") : 0); act = st.on; }
    else if (k == "button" || k == "seis" || k == "target") { const bool on = D.until > now; set("o", on ? in("i") : 0); act = on; }
    else if (k == "pad") { const double x0 = D.b.x * C, z0 = D.b.z * C, e = D.b.s * C, y0 = D.b.y * C; const bool on = beings([&](const glm::dvec3& o) { return o.x > x0 && o.x < x0 + e && o.z > z0 && o.z < z0 + e && o.y >= y0 - .05 && o.y < y0 + .4; }); set("o", on ? in("i") : 0); act = on; }
    else if (k == "sense") { const bool on = beings([&](const glm::dvec3& o) { return glm::length(o + glm::dvec3(0, .9, 0) - ctr) < st.r; }); set("o", on ? in("i") : 0); act = on; }
    else if (k == "laser") { const double a = (D.b.r & 3) * PI / 2; const double fx = -std::sin(a), fz = -std::cos(a);
      const bool on = beings([&](const glm::dvec3& o) { const double dx = o.x - ctr.x, dz = o.z - ctr.z, t = dx * fx + dz * fz; if (t < .2 || t > 10) return false; return std::hypot(dx - fx * t, dz - fz * t) < .35 && o.y < ctr.y + .2 && o.y + 1.8 > ctr.y; });
      set("o", on ? in("i") : 0); act = on; }
    else if (k == "rfTx") act = in("i") > 0;
    else if (k == "rfRx") { const bool on = rf.count(st.f) > 0; set("o", on ? in("i") : 0); act = on; }
    else act = d.need && in("i") >= d.need;
    for (size_t p = 0; p < d.ports.size() && p < 4; p++) D.outW[p] = d.ports[p].out ? std::max(0.0, std::round(O[p] * 10) / 10) : 0;
    if (last) D.act = act; };
  auto dev = [&](const glm::ivec3& k) -> ElDev* { auto it = at.find(k); return it == at.end() ? nullptr : &ds[it->second]; };
  for (int pass = 0; pass < 6; pass++) {
    for (auto& D : ds) std::fill(D.inW, D.inW + 4, 0.0);
    for (auto& l : links) { ElDev* S = dev(l.a); ElDev* T = dev(l.b); if (!S || !T || l.ap < 0 || l.bp < 0 || l.ap > 3 || l.bp > 3) continue; T->inW[l.bp] += S->outW[l.ap]; }
    std::set<int> rf; for (auto& D : ds) { const ElDef* d = elDef(D.b.m); if (!std::strcmp(d->k, "rfTx") && D.inW[0] > 0) rf.insert(elState(D.k, D.b.m).f); } for (auto& [f, t] : rfAir_) if (t > now) rf.insert(f);
    for (auto& D : ds) ev(D, dt / 6, rf, pass == 5); }
  // batteries charge by what reaches them and drain by what their output feeds
  std::function<double(const ElDev&, int, int)> demand = [&](const ElDev& D, int port, int depth) -> double { if (depth > 12) return 0; double s = 0;
    for (auto& l : links) if (l.a == D.k && l.ap == port) { ElDev* T = dev(l.b); if (!T) continue; const ElDef& td = *elDef(T->b.m);
      if (td.need) s += td.need; else if (td.cap) s += elState(T->k, T->b.m).e < td.cap ? td.max : 0; else for (size_t q = 0; q < td.ports.size(); q++) if (td.ports[q].out) s += demand(*T, (int)q, depth + 1); }
    return s; };
  for (auto& D : ds) { const ElDef& d = *elDef(D.b.m); if (!d.cap) continue; ElSt& st = elState(D.k, D.b.m); const int op = elPortIx(d, "o"), ip = elPortIx(d, "i");
    const double used = std::min(D.outW[op], demand(D, op, 0)); st.e = std::clamp(st.e + (std::min(D.inW[ip], (double)d.max) - used) * dt, 0.0, (double)d.cap); }
  // what the powered things do
  lit_.clear(); int big = 0;
  // the developer's glowing blocks light up around them too
  for (const Chunk* c : W.loaded()) { if (lit_.size() >= 24) break; if (std::fabs((c->x0 + CS / 2) * C - io_.pos.x) > 40 + CS * C || std::fabs((c->z0 + CS / 2) * C - io_.pos.z) > 40 + CS * C) continue;
    for (size_t i = 1; i < c->b.size() && lit_.size() < 24; i++) { const Block& b = c->b[i]; if (b.s <= 0 || b.hid || !invIsBlock(b.m) || !inventions().blocks[b.m - INV_B0].glow) continue;
      lit_.push_back({glm::dvec3((b.x + b.s * .5) * C, (b.y + b.s * .5) * C, (b.z + b.s * .5) * C), 666, inventions().blocks[b.m - INV_B0].col}); } }
  for (auto& D : ds) { const ElDef& d = *elDef(D.b.m); ElSt& st = elState(D.k, D.b.m); const std::string k = d.k;
    const glm::dvec3 ctr((D.b.x + D.b.s * .5) * C, D.b.y * C + d.h * D.b.s * C / 2, (D.b.z + D.b.s * .5) * C);
    if (k == "door") { if (D.act || D.wasOn) elDoors(D, D.act); }
    if (!D.act) continue; big++;
    if (d.light) { glm::dvec3 p = ctr - glm::dvec3(0, k == "lampC" ? .25 : 0, 0); if (k == "spot") { const double a = (D.b.r & 3) * PI / 2; p += glm::dvec3(-std::sin(a) * 3, -1, -std::cos(a) * 3); } lit_.push_back({p, D.b.m, st.c}); }
    if (k == "siren") { D.sT -= dt; if (D.sT <= 0) { D.sT = 1.2; sound("siren", &ctr, .7f); } }
    if (k == "tesla") { D.zT -= dt; if (D.zT <= 0) { D.zT = .6; for (auto& m : mobs) { if (!MD[m.kind].hostile || m.hp <= 0) continue; const double dd = std::hypot(m.p.x - ctr.x, m.p.z - ctr.z); if (dd < 5 && std::fabs(m.p.y - ctr.y) < 4) {
            m.hp -= 14; m.hurtT = .3f; elArcs_.push_back({ctr + glm::dvec3(0, .9, 0), m.p + glm::dvec3(0, 1, 0), .12f}); sound("zap", &ctr, .6f, 1.4f); if (m.hp <= 0) kill(m); } } } }
    if (k == "turret") { D.fT -= dt; Mob* best = nullptr; double bd = 25; for (auto& m : mobs) { if (!MD[m.kind].hostile || m.hp <= 0) continue; const double dd = std::hypot(m.p.x - ctr.x, m.p.z - ctr.z); if (dd < bd && std::fabs(m.p.y - ctr.y) < 8) { bd = dd; best = &m; } }
      if (best) { D.aim = std::atan2(-(best->p.x - ctr.x), -(best->p.z - ctr.z)); while (D.fT <= 0) { D.fT += .18; best->hp -= 9; best->hurtT = .2f; sound("shot", &ctr, .35f, 1.3f); if (best->hp <= 0) { kill(*best); break; } } } }
    if (k == "efurn" && !st.q.empty()) { st.cook += dt; if (st.cook >= 4) { st.cook = 0; const int out = st.q.front().second; st.q.erase(st.q.begin()); P.dropAt(out, 1, ctr + glm::dvec3(0, .7, 0)); } } }
  statMax("links", std::max(0, (int)links.size()));
  (void)big;
}
// the door controller: opens the doors around it while it has power, closes them when the power goes
void Life::elDoors(ElDev& D, bool open) {
  if (open == D.wasOn) return; D.wasOn = open;
  if (open) { for (int dx = -6; dx <= 6; dx++) for (int dy = -2; dy <= 6; dy++) for (int dz = -6; dz <= 6; dz++) { const Block* b0 = W.blockAt(D.b.x + dx, D.b.y + dy, D.b.z + dz);
        if (b0 && b0->m >= 51 && b0->m <= 54) { const Block b = *b0; if (W.breakAt(b.x, b.y, b.z)) { doors.push_back({b}); elDoorsOpen_.push_back(glm::ivec3(b.x, b.y, b.z)); } } } sound("place", nullptr, .5f, 1.2f); }
  else { for (size_t i = 0; i < doors.size();) { const Block& b = doors[i].b; const glm::ivec3 k(b.x, b.y, b.z); auto it = std::find(elDoorsOpen_.begin(), elDoorsOpen_.end(), k);
      if (it != elDoorsOpen_.end() && std::abs(b.x - D.b.x) <= 6 && std::abs(b.z - D.b.z) <= 6) { W.place(b.x, b.y, b.z, b.s, b.m, b.sy, b.r); elDoorsOpen_.erase(it); doors.erase(doors.begin() + i); continue; } i++; } sound("place", nullptr, .5f, .8f); }
}
void Life::elExplosion(const glm::dvec3& p) { const double now = elNow(); for (auto& D : elDevs_) if (D.b.m == 661 && glm::length(glm::dvec3((D.b.x + .5) * C, (D.b.y + .5) * C, (D.b.z + .5) * C) - p) < 40) D.until = now + 5; }
void Life::elShot(const glm::dvec3& o, const glm::dvec3& dir) { const double now = elNow();
  for (auto& D : elDevs_) if (D.b.m == 662) { const glm::dvec3 c((D.b.x + D.b.s * .5) * C, D.b.y * C + .25 + 1.4 * D.b.s * C / 2, (D.b.z + D.b.s * .5) * C); const glm::dvec3 v = c - o; const double t = glm::dot(v, dir); if (t > 0 && t < 80 && glm::length(v - dir * t) < .5) D.until = now + 3; } }

// ---- the cable in hand: tap a port, then another port (an output to an input) · left button cancels · aim at a cable and hit it to take it
int Life::elAimPort(const LifeIO& io, double blockDist, glm::ivec3& k) const {
  if (!aimOk) return -1; const Block* b = W.blockAt(aimCell.x, aimCell.y, aimCell.z); if (!b || !isElDev(b->m)) return -1; k = glm::ivec3(b->x, b->y, b->z);
  const ElDef& d = *elDef(b->m); const glm::dvec3 hitp = io.eye + glm::dvec3(io.fwd) * blockDist; int best = -1; double bd = 1e9;
  const bool want = wirePend_ ? !wireAOut_ : true;   // the other kind from the first end (or an output first, if both are free)
  for (size_t i = 0; i < d.ports.size(); i++) { double dd = glm::length(elPortWorld(*b, (int)i) - hitp); if (elPortUsed(k, (int)i)) dd += 5; if (wirePend_ && d.ports[i].out != want) dd += 3; if (dd < bd) { bd = dd; best = (int)i; } }
  return best; }
bool Life::elWireRight(const LifeIO& io, bool aimBlock, double blockDist) {
  const int h = P.inv.hot[P.inv.sel]; if (h != 635 && h != 694) return false;
  glm::ivec3 k; const int port = aimBlock ? elAimPort(io, blockDist, k) : -1;
  if (port < 0) { P.say(wirePend_ ? "وجّه على طرف جهاز تخلّص السلك فيه" : "وجّه على سطح أو على طرف جهاز"); return true; }
  const Block* b = W.blockAt(k.x, k.y, k.z); const ElDef& d = *elDef(b->m); const ElPort& p = d.ports[port];
  if (elPortUsed(k, port)) { P.say("هذا الطرف موصول بسلك ثاني"); return true; }
  if (!wirePend_) { wirePend_ = true; wireA_ = k; wireAP_ = port; wireAOut_ = p.out; wireItem_ = h; sound("click", nullptr, .6f, 1.4f);
    P.say(std::string(p.out ? "خرج" : "دخل") + " " + elName(b->m) + " «" + p.label + "» ← … · اضغط على طرف جهاز ثاني (يسار يلغي)"); return true; }
  if (k == wireA_) { P.say("ما ينفع توصل الجهاز بنفسه"); return true; }
  if (p.out == wireAOut_) { P.say(wireAOut_ ? "خرج مع خرج: وصّله بدخل (برتقالي)" : "دخل مع دخل: وصّله بخرج (أخضر)"); return true; }
  Link l; if (wireAOut_) { l.a = wireA_; l.ap = wireAP_; l.b = k; l.bp = port; } else { l.a = k; l.ap = port; l.b = wireA_; l.bp = wireAP_; } l.big = wireItem_ == 694;
  std::vector<glm::dvec3> pts; if (!elLinkPts(l, pts)) { wirePend_ = false; return true; } const double L = routeLen(pts); const int need = std::max(1, (int)std::ceil(L));
  if (L > 20) { P.say("أطول من 20 متر"); return true; }
  if (P.mode == Mode::Survival && P.inv.count(wireItem_) < need) { P.say("تحتاج " + std::to_string(need) + (l.big ? " كابل" : " سلك") + " (عندك " + std::to_string(P.inv.count(wireItem_)) + ")"); return true; }
  if (P.mode == Mode::Survival) P.inv.take(wireItem_, need);
  wirePend_ = false; links.push_back(l); stat("wire"); sound("click", nullptr, .8f); powerT_ = 0;
  const Block* fa = W.blockAt(l.a.x, l.a.y, l.a.z); const Block* fb = W.blockAt(l.b.x, l.b.y, l.b.z); P.say(std::string("انوصل: ") + elName(fa->m) + " ← " + elName(fb->m)); return true; }
bool Life::elLeft(const LifeIO& io, double blockDist) {
  if (wirePend_) { wirePend_ = false; P.say("انلغى السلك"); return true; }
  // a cable under the cross (nearer than the block): it comes up
  int best = -1; double bt = std::min(6.0, blockDist + .03); const glm::dvec3 o = io.eye, f(io.fwd);
  for (size_t i = 0; i < links.size(); i++) { std::vector<glm::dvec3> pts; if (!elLinkPts(links[i], pts)) continue; const double r = links[i].big ? .12 : .05;
    for (size_t s = 1; s < pts.size(); s++) { const glm::dvec3 a = pts[s - 1], b = pts[s]; glm::dvec3 mn = glm::min(a, b) - r, mx = glm::max(a, b) + r; double t0 = 0, t1 = bt; bool ok = true;
      for (int ax = 0; ax < 3 && ok; ax++) { if (std::fabs(f[ax]) < 1e-9) { if (o[ax] < mn[ax] || o[ax] > mx[ax]) ok = false; continue; } double u = (mn[ax] - o[ax]) / f[ax], v = (mx[ax] - o[ax]) / f[ax]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); if (t0 > t1) ok = false; }
      if (ok && t0 < bt) { bt = t0; best = (int)i; } } }
  if (best < 0) return false; std::vector<glm::dvec3> pts; elLinkPts(links[best], pts); const int n = std::max(1, (int)std::ceil(routeLen(pts)));
  if (P.mode == Mode::Survival && !pts.empty()) P.dropAt(links[best].big ? 694 : 635, n, pts[pts.size() / 2] + glm::dvec3(0, .2, 0));
  links.erase(links.begin() + best); sound("break", nullptr, .5f, 1.6f); powerT_ = 0; return true; }

// ---- right-click on a device: the switch, the button, the generator's coal, the furnace's ore, a device's settings, or what it is
bool Life::elUse(const LifeIO& io, bool aimBlock) {
  const int h = P.inv.hot[P.inv.sel];
  if (h == 641 && P.mode == Mode::Survival) { P.say("هذا للوضع الإبداعي بس"); return true; }
  if (h == 675) { if (io.sneak) { elCfgK_ = glm::ivec3(INT32_MIN); elCfgOpen = true; elCfgF_ = (int)std::max(1.0, statValue("rfF")); return true; }
    const int f = (int)std::max(1.0, statValue("rfF")); rfAir_[f] = elNow() + 2; powerT_ = 0; sound("click", nullptr, .5f, 2.2f); P.say("أرسلت على التردد " + std::to_string(f)); return true; }
  if (!aimBlock || !aimOk || io.sneak || h == 635 || h == 694) return false;
  const Block* b0 = W.blockAt(aimCell.x, aimCell.y, aimCell.z); if (!b0 || !isElDev(b0->m)) return false; const Block b = *b0; const ElDef& d = *elDef(b.m); const glm::ivec3 k(b.x, b.y, b.z); ElSt& st = elState(k, b.m); const std::string kk = d.k;
  if (kk == "switch") { st.on = !st.on; sound("click", nullptr, .8f, .6f); P.say(st.on ? "المفتاح: شغّال" : "المفتاح: مطفي"); powerT_ = 0; return true; }
  if (kk == "button") { for (auto& D : elDevs_) if (D.k == k) D.until = elNow() + 1.5; sound("click", nullptr, .8f, 1.3f); powerT_ = 0; return true; }
  if (kk == "gen") { if (h == 119) { if (P.mode == Mode::Survival) { if (P.inv.count(119) < 1) return true; P.inv.take(119, 1); } st.fuel = std::min(64, st.fuel + 1); P.say("الوقود: " + std::to_string(st.fuel) + " فحم"); return true; }
    st.on = !st.on; P.say(st.on ? (st.fuel > 0 ? "المولد شغال" : "المولد ما فيه وقود: امسك فحم واضغط عليه") : "المولد طفى"); powerT_ = 0; return true; }
  if (kk == "efurn") { static const std::map<int, int> SM = {{3, 67}, {69, 67}}; int out = 0;
    for (const char* a : {"خام حديد", "ذهب خام", "نحاس خام", "رمل"}) { (void)a; }
    { const std::string n = MAT_NAME[h] ? MAT_NAME[h] : ""; auto idOf = [](const char* nm) { for (int i = 1; i < NMATS; i++) if (MAT_NAME[i] && !std::strcmp(MAT_NAME[i], nm)) return i; return 0; };
      if (n == "خام حديد" || n == "صخرة حديد") out = 67; else if (n == "ذهب خام") out = idOf("سبيكة ذهب"); else if (n == "نحاس خام") out = idOf("سبيكة نحاس"); else if (n == "رمل") out = idOf("زجاج"); }
    if (out > 0) { if (P.mode == Mode::Survival) { if (P.inv.count(h) < 1) return true; P.inv.take(h, 1); } st.q.push_back({h, out}); bool act = false; for (auto& D : elDevs_) if (D.k == k) act = D.act;
      P.say("انحط في الفرن (" + std::to_string(st.q.size()) + " بالدور)" + (act ? "" : " · يحتاج 20 واط")); return true; } }
  if (d.cfg && d.cfg != 'f' && d.cfg != 's') { elCfgK_ = k; elCfgOpen = true; elCfgM_ = b.m; return true; }
  P.say(std::string(elName(b.m)) + " · " + d.desc); return true; }
void Life::elText(const char* s) { if (!elCfgOpen) return; auto it = elSt_.find(elCfgK_); if (it == elSt_.end()) return; if (it->second.txt.size() < 40) it->second.txt += s; }
void Life::elKey(int sym) { if (!elCfgOpen) return; auto it = elSt_.find(elCfgK_);
  if (sym == SDLK_ESCAPE || sym == SDLK_RETURN || sym == SDLK_KP_ENTER) { elCfgOpen = false; SDL_StopTextInput(); return; }
  if (sym == SDLK_BACKSPACE && it != elSt_.end()) { std::string& t = it->second.txt; while (!t.empty() && ((unsigned char)t.back() & 0xC0) == 0x80) t.pop_back(); if (!t.empty()) t.pop_back(); } }
// the settings card (the original's elConfig)
void Life::elPanel(ImDrawList* dl, const ImVec2& S, float K) {
  if (!elCfgOpen) return; const bool remote = elCfgK_.x == INT32_MIN; const ElDef* d = remote ? nullptr : elDef(elCfgM_);
  if (!remote && (!d || !W.blockAt(elCfgK_.x, elCfgK_.y, elCfgK_.z))) { elCfgOpen = false; return; }
  ElSt* st = remote ? nullptr : &elState(elCfgK_, elCfgM_); const char cfg = remote ? 'q' : d->cfg; if (cfg == 'n') SDL_StartTextInput();
  ImFont* f = ImGui::GetFont(); const ImVec2 m2 = ImGui::GetIO().MousePos; const bool clk = ImGui::IsMouseClicked(0);
  const float W2 = 440 * K, H2 = (cfg == 'n' ? 330 : cfg == 'l' ? 250 : 210) * K, x0 = S.x / 2 - W2 / 2, y0 = S.y / 2 - H2 / 2;
  dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, 110)); dl->AddRectFilled({x0, y0}, {x0 + W2, y0 + H2}, IM_COL32(22, 26, 32, 245), 10 * K);
  auto T = [&](const std::string& s, float sz, ImVec2 a, ImU32 col, float al = 1) { const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); dl->AddText(f, sz, {a.x - ts.x * al, a.y}, col, v.c_str()); };
  auto B = [&](float x, float y, float w, const std::string& s, bool on) { const bool hv = m2.x >= x && m2.x < x + w && m2.y >= y && m2.y < y + 30 * K; dl->AddRectFilled({x, y}, {x + w, y + 30 * K}, on ? IM_COL32(255, 210, 61, 255) : hv ? IM_COL32(80, 86, 96, 255) : IM_COL32(56, 60, 68, 255), 5 * K);
    T(s, 14 * K, {x + w / 2, y + 7 * K}, on ? IM_COL32(0, 0, 0, 255) : IM_COL32(235, 235, 235, 255), .5f); return hv && clk; };
  const float xr = x0 + W2 - 18 * K; float y = y0 + 16 * K;
  T(remote ? "جهاز تحكم لاسلكي" : elName(elCfgM_), 19 * K, {xr, y}, IM_COL32(255, 255, 255, 255)); y += 30 * K;
  T(remote ? "يرسل نبضة ثانيتين على التردد اللي تختاره" : d->desc, 13 * K, {xr, y}, IM_COL32(180, 185, 190, 255)); y += 34 * K;
  auto num = [&](const std::string& lbl, double& v, double lo, double hi, double st1, double st2) {
    T(lbl, 15 * K, {xr, y + 6 * K}, IM_COL32(230, 230, 230, 255)); char b[32]; std::snprintf(b, sizeof b, "%g", v); float x = x0 + 18 * K;
    if (B(x, y, 44 * K, "-" + std::to_string((int)st2), false)) v = std::max(lo, v - st2); x += 48 * K; if (B(x, y, 34 * K, "-", false)) v = std::max(lo, v - st1); x += 38 * K;
    dl->AddRectFilled({x, y}, {x + 70 * K, y + 30 * K}, IM_COL32(8, 9, 11, 255), 4 * K); T(b, 15 * K, {x + 35 * K, y + 6 * K}, IM_COL32(255, 222, 40, 255), .5f); x += 74 * K;
    if (B(x, y, 34 * K, "+", false)) v = std::min(hi, v + st1); x += 38 * K; if (B(x, y, 44 * K, "+" + std::to_string((int)st2), false)) v = std::min(hi, v + st2); y += 42 * K; };
  if (cfg == 'b') num("كم واط يطلع من الفرع", st->amt, 1, 1000, 1, 10);
  if (cfg == 't') num("كم ثانية", st->sec, 1, 600, 1, 10);
  if (cfg == 'c') { double t = st->tgt; num("الرقم المطلوب", t, 1, 999, 1, 10); st->tgt = (int)t; T("العداد الحين: " + std::to_string(st->n), 14 * K, {xr, y + 6 * K}, IM_COL32(200, 200, 200, 255)); if (B(x0 + 18 * K, y, 90 * K, "تصفير", false)) st->n = 0; y += 42 * K; }
  if (cfg == 'q') { double fq = remote ? elCfgF_ : st->f; num("التردد (1–9999)", fq, 1, 9999, 1, 100); if (remote) elCfgF_ = (int)fq; else st->f = (int)fq; }
  if (cfg == 'r') num("المسافة (متر)", st->r, 1, 12, 1, 3);
  if (cfg == 'n') { T("الكتابة", 15 * K, {xr, y + 6 * K}, IM_COL32(230, 230, 230, 255)); const ImVec2 a(x0 + 18 * K, y), b(xr - 70 * K, y + 32 * K); dl->AddRectFilled(a, b, IM_COL32(8, 9, 11, 255), 4 * K); dl->AddRect(a, b, IM_COL32(255, 222, 40, 255), 4 * K);
    T(st->txt + (std::fmod(ImGui::GetTime(), 1.0) < .5 ? "|" : ""), 15 * K, {b.x - 8 * K, y + 7 * K}, IM_COL32(255, 255, 255, 255)); y += 44 * K; }
  if (cfg == 'l' || cfg == 'n') { T("اللون", 15 * K, {xr, y + 6 * K}, IM_COL32(230, 230, 230, 255)); static const uint32_t CL[10] = {0xfff2d8, 0xffe2b0, 0xff6a10, 0xff2a8a, 0x30a0ff, 0x40e070, 0xffffff, 0xe02020, 0xa040ff, 0xffd020};
    float x = x0 + 18 * K; for (uint32_t c : CL) { const ImU32 ic = IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255); const ImVec2 a(x, y), b(x + 26 * K, y + 26 * K); dl->AddRectFilled(a, b, ic, 4 * K); if (st->c == c) dl->AddRect(a, b, IM_COL32(255, 222, 40, 255), 4 * K, 0, 3 * K);
      if (clk && m2.x >= a.x && m2.x < b.x && m2.y >= a.y && m2.y < b.y) st->c = c; x += 30 * K; } y += 40 * K; }
  if (B(x0 + W2 / 2 - 60 * K, y0 + H2 - 46 * K, 120 * K, "تمام", true)) { if (remote) { stat("rfF", elCfgF_ - statValue("rfF")); trophiesSave(); P.say("التردد: " + std::to_string(elCfgF_)); } elCfgOpen = false; SDL_StopTextInput(); powerT_ = 0; }
}
// the line under the cross when you look at a device: its inputs and outputs in watts, and its state
void Life::elAimHud(ImDrawList* dl, const ImVec2& S, float K) {
  if (!aimOk || driving()) return; const Block* b = W.blockAt(aimCell.x, aimCell.y, aimCell.z); if (!b || !isElDev(b->m)) return; const ElDef& d = *elDef(b->m); const glm::ivec3 k(b->x, b->y, b->z);
  const ElDev* D = nullptr; for (auto& q : elDevs_) if (q.k == k) D = &q; ElSt& st = elState(k, b->m); auto R = [](double v) { char t[24]; std::snprintf(t, sizeof t, "%g", std::round(v * 10) / 10); return std::string(t); };
  std::string s = elName(b->m); std::string ins, outs; for (size_t i = 0; i < d.ports.size(); i++) { (d.ports[i].out ? outs : ins) += ((d.ports[i].out ? outs : ins).empty() ? "" : "/") + R(D ? (d.ports[i].out ? D->outW[i] : D->inW[i]) : 0) + "W"; }
  if (!ins.empty()) s += " · دخل " + ins; if (!outs.empty()) s += " · خرج " + outs;
  if (d.need) s += " · يحتاج " + std::to_string(d.need) + "W " + (D && D->act ? "(شغال)" : "(مطفي)"); if (d.cap) s += " · شحن " + std::to_string((int)std::lround(st.e / d.cap * 100)) + "%";
  if (std::string(d.k) == "gen") s += " · وقود " + std::to_string(st.fuel) + (st.on ? "" : " · طافي"); if (d.cfg == 'q') s += " · تردد " + std::to_string(st.f);
  if (std::string(d.k) == "count") s += " · " + std::to_string(st.n) + "/" + std::to_string(st.tgt); if (std::string(d.k) == "switch") s += st.on ? " · شغال" : " · طافي";
  ImFont* f = ImGui::GetFont(); const std::string v = pge::visualText(s); const float sz = 14 * K; const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); const ImVec2 a(S.x / 2 - ts.x / 2 - 10 * K, S.y / 2 + 26 * K);
  dl->AddRectFilled(a, {a.x + ts.x + 20 * K, a.y + ts.y + 8 * K}, IM_COL32(0, 0, 0, 170), 4 * K); dl->AddText(f, sz, {a.x + 10 * K, a.y + 4 * K}, IM_COL32(255, 255, 255, 255), v.c_str());
  // the neon signs' words, over them in the world
}
// the cables (black, 5 cm · the big cable 20 cm) along their routes, a plug at each end; the tesla's sparks; the neon signs' light
void Life::elDraw(CpuPart& cp) {
  for (const Link& l : links) { std::vector<glm::dvec3> pts; if (!elLinkPts(l, pts) || glm::length(pts[0] - io_.pos) > 90) continue; const float r = l.big ? .2f : .05f;
    for (size_t i = 1; i < pts.size(); i++) { const glm::dvec3 a = pts[i - 1], b = pts[i], d = b - a; const double L = glm::length(d); if (L < 1e-4) continue;
      const glm::vec3 sz(std::fabs(d.x) > 1e-4 ? (float)L + r : r, std::fabs(d.y) > 1e-4 ? (float)L + r : r, std::fabs(d.z) > 1e-4 ? (float)L + r : r); cbox(cp, relA((a + b) * .5), sz, 0x0b0c0e, glm::mat4(1)); }
    for (const glm::dvec3& e : {pts.front(), pts.back()}) cbox(cp, relA(e), glm::vec3(r * 1.5f), 0x8a9098, glm::mat4(1)); }
  if (wirePend_) { const Block* b = W.blockAt(wireA_.x, wireA_.y, wireA_.z); if (b) { const glm::dvec3 p = elPortWorld(*b, wireAP_); cbox(cp, relA(p), glm::vec3(.09f), wireAOut_ ? 0x7dff8a : 0xffa64a, glm::mat4(1)); } }
  // the ports of the device you aim at with a cable in hand: green outputs, orange inputs (red: taken)
  { const int h = P.inv.hot[P.inv.sel]; if ((h == 635 || h == 694) && aimOk) { const Block* b = W.blockAt(aimCell.x, aimCell.y, aimCell.z); if (b && isElDev(b->m)) { const ElDef& d = *elDef(b->m); const glm::ivec3 k(b->x, b->y, b->z);
        for (size_t i = 0; i < d.ports.size(); i++) cbox(cp, relA(elPortWorld(*b, (int)i)), glm::vec3(.06f), elPortUsed(k, (int)i) ? 0xff5a4a : d.ports[i].out ? 0x7dff8a : 0xffa64a, glm::mat4(1)); } } }
  for (auto& a : elArcs_) { const glm::dvec3 d = a.b - a.a; for (int i = 0; i < 8; i++) { const glm::dvec3 p = a.a + d * ((i + .5) / 8.0) + glm::dvec3(std::sin(i * 2.7 + a.t * 90) * .12, std::cos(i * 1.9) * .12, std::sin(i * 3.3) * .12); cbox(cp, relA(p), glm::vec3(.05f), 0xa8d8ff, glm::mat4(1)); } }
  for (auto& D : elDevs_) if (D.b.m == 670 && D.act && glm::length(glm::dvec3(D.b.x * C, D.b.y * C, D.b.z * C) - io_.pos) < 40) { const ElSt& st = elState(D.k, D.b.m);
      const glm::dvec3 c((D.b.x + D.b.s * .5) * C, D.b.y * C + .5 * D.b.s * C + .02, (D.b.z + D.b.s * .5) * C); cbox(cp, relA(c), glm::vec3((float)(D.b.s * C) * .9f, .03f, (float)(D.b.s * C) * .5f), st.c, glm::mat4(1)); }
}
void Life::elTick(double dt) { for (auto& a : elArcs_) a.t -= (float)dt; elArcs_.erase(std::remove_if(elArcs_.begin(), elArcs_.end(), [](const ElArc& a) { return a.t <= 0; }), elArcs_.end());
  const int h = P.inv.hot[P.inv.sel]; if (wirePend_ && h != wireItem_) wirePend_ = false; }
// neon words: drawn over the sign on the screen (the HUD pass)
void Life::elNeonHud(ImDrawList* dl, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj, float K) {
  ImFont* f = ImGui::GetFont();
  for (auto& D : elDevs_) if (D.b.m == 670 && D.act) { const glm::dvec3 c((D.b.x + D.b.s * .5) * C, D.b.y * C + .6 * D.b.s * C, (D.b.z + D.b.s * .5) * C); const double dd = glm::length(c - io_.pos); if (dd > 40) continue; ImVec2 q; if (!proj(c, q)) continue;
    const ElSt& st = elState(D.k, D.b.m); const std::string v = pge::visualText(st.txt.empty() ? std::string("OPEN") : st.txt); const float sz = std::clamp((float)(260 / dd), 10.f, 64.f) * K; const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str());
    const ImU32 col = IM_COL32((st.c >> 16) & 255, (st.c >> 8) & 255, st.c & 255, 255); for (int g = 3; g >= 1; g--) dl->AddText(f, sz, {q.x - ts.x / 2 + g * .6f, q.y - ts.y / 2}, (col & 0x00ffffff) | 0x40000000, v.c_str()); dl->AddText(f, sz, {q.x - ts.x / 2, q.y - ts.y / 2}, col, v.c_str()); }
}
}  // namespace blocki
