// ---- rails & trains (the original's section «rails & trains»): track pieces are smooth curves laid with two taps of
// the rail (a green / red preview between them), they join end to end, fork off the middle of a piece and merge into it;
// trains are coupled cars that move as one body along the pieces; at a fork the driver picks the way with A / D
namespace blocki {
static const double TRK_MAX = 40, TRK_STEP = .5, TCAR_GAP = 1.1;
static bool isTrainItem(int m) { return m == 92 || m == 95 || m == 97 || m == 98 || m == 105; }
static bool tcPowered(int m) { return m == 92 || m == 105; }
static double tcLen(int m) { return m == 105 ? 19 : m == 92 ? 14 : m == 97 ? 12 : m == 98 ? 11 : 13; }
static double tcMass(int m) { return m == 105 ? 70 : m == 92 ? 120 : m == 97 ? 32 : m == 98 ? 28 : 30; }   // tonnes
static double tcForce(int m) { return m == 105 ? 150 : m == 92 ? 160 : 0; }                                  // kN
static double tcVmax(int m) { return m == 105 ? 83 : 34; }                                                    // m/s (300 / 120 km/h)
static const char* tcName(int m) { return m == 105 ? "قطار سريع" : m == 92 ? "قاطرة" : m == 97 ? "عربة صهريج" : m == 98 ? "عربة حبوب وفحم" : "عربة بضائع"; }
static double yawOf(const glm::dvec3& f) { return std::atan2(-f.x, -f.z); }   // the models' front is -z

void Life::trkBuild(Track& t) const {
  const glm::dvec2 A(t.a.x, t.a.z), B(t.b.x, t.b.z); const double D = glm::length(B - A); const int n = std::max(2, (int)std::ceil(D / TRK_STEP));
  t.pts.clear(); t.cum.clear(); t.L = 0; t.gp.reset();
  for (int i = 0; i <= n; i++) { const double u = i / (double)n, u2 = u * u, u3 = u2 * u;
    const glm::dvec2 q = (2 * u3 - 3 * u2 + 1) * A + (u3 - 2 * u2 + u) * D * t.ta + (-2 * u3 + 3 * u2) * B + (u3 - u2) * D * t.tb;
    const glm::dvec3 p(q.x, t.a.y + (t.b.y - t.a.y) * (u2 * (3 - 2 * u)), q.y); if (i) t.L += glm::length(p - t.pts.back()); t.pts.push_back(p); t.cum.push_back(t.L); }
}
void Life::trkAt(const Track& t, double s, glm::dvec3& p, glm::dvec3& tan) const {
  s = std::clamp(s, 0.0, t.L); size_t i = std::upper_bound(t.cum.begin(), t.cum.end(), s) - t.cum.begin(); i = std::clamp<size_t>(i, 1, t.pts.size() - 1);
  const double l = t.cum[i] - t.cum[i - 1], u = l > 1e-9 ? (s - t.cum[i - 1]) / l : 0; p = glm::mix(t.pts[i - 1], t.pts[i], u);
  const glm::dvec3 d = t.pts[i] - t.pts[i - 1]; tan = glm::length(d) > 1e-9 ? glm::normalize(d) : glm::dvec3(t.ta.x, 0, t.ta.y);
}
// the nearest piece to p (within maxD): its index, where along it, how far
int Life::trkNear(const glm::dvec3& p, double maxD, double& s, double& dist) const {
  int best = -1; dist = maxD;
  for (size_t k = 0; k < tracks.size(); k++) { const Track& t = tracks[k];
    if (glm::length(glm::dvec2(p.x - (t.a.x + t.b.x) / 2, p.z - (t.a.z + t.b.z) / 2)) > t.L / 2 + maxD + 2) continue;
    for (size_t i = 1; i < t.pts.size(); i++) { const glm::dvec3 a = t.pts[i - 1], d = t.pts[i] - a; const double l2 = glm::dot(d, d); const double u = l2 > 1e-12 ? std::clamp(glm::dot(p - a, d) / l2, 0.0, 1.0) : 0;
      const glm::dvec3 q = a + d * u; const double e = glm::length(glm::dvec3(p.x - q.x, (p.y - q.y) * .5, p.z - q.z)); if (e < dist) { dist = e; best = (int)k; s = t.cum[i - 1] + (t.cum[i] - t.cum[i - 1]) * u; } } }
  return best;
}
// moves a train's place along the track by d (≥ 0, its own direction); steer: -1 left, 1 right at forks; rec: the
// switches it took (pref: switches to take again, backwards); false: it ran into the end of a line
bool Life::trkMove(TrkS& st, double d, int steer, std::vector<std::pair<int, int>>* rec, const std::vector<std::pair<int, int>>* pref) const {
  auto took = [&](int a, int b) { if (!pref) return false; for (auto& h : *pref) if (h.first == b && h.second == a) return true; return false; };
  auto log = [&](int a, int b) { if (!rec) return; rec->push_back({a, b}); if (rec->size() > 24) rec->erase(rec->begin()); };
  for (int guard = 0; guard < 64 && d > 1e-9; guard++) {
    if (st.tr < 0 || st.tr >= (int)tracks.size()) return false; const Track& T = tracks[st.tr];
    const double sEnd = st.dir > 0 ? T.L : 0, remain = std::fabs(sEnd - st.s), step = std::min(d, remain);
    // forks off the middle of this piece, crossed in this step
    int fk = -1, fe = 0; double fs = 0, fbest = 1e9;
    for (size_t k = 0; k < tracks.size(); k++) for (int e = 0; e < 2; e++) { const Track& K = tracks[k]; if ((int)k == st.tr || K.attJ[e] != st.tr) continue;
      const double sj = K.attS[e], ahead = (sj - st.s) * st.dir; if (ahead <= 1e-6 || ahead > step || sj < .3 || sj > T.L - .3) continue;
      glm::dvec3 jp, jt, kp, kt; trkAt(T, sj, jp, jt); jt *= st.dir; trkAt(K, e == 0 ? 0 : K.L, kp, kt); if (e == 1) kt = -kt;
      if (glm::dot(jt, kt) < .4) continue;
      const double side = glm::dot(glm::dvec2(kt.x, kt.z), glm::dvec2(-jt.z, jt.x)); const bool want = took(st.tr, (int)k) || (steer != 0 && (side > 0) == (steer > 0));
      if (want && ahead < fbest) { fbest = ahead; fk = (int)k; fe = e; fs = sj; } }
    if (fk >= 0) { d -= fbest; log(st.tr, fk); (void)fs; st.tr = fk; st.s = fe == 0 ? 0 : tracks[fk].L; st.dir = fe == 0 ? 1 : -1; continue; }
    if (d < remain) { st.s += st.dir * d; return true; }
    d -= remain; st.s = sEnd;
    // the end of the piece: what goes on from here (a piece joined here, or the one this end sits on)
    glm::dvec3 P0, w; trkAt(T, sEnd, P0, w); w *= st.dir; const int e = st.dir > 0 ? 1 : 0;
    int bk = -1, bdir = 0; double bs = 0, bscore = -1e9;
    auto cand = [&](int k, double sk) { const Track& K = tracks[k]; glm::dvec3 kp, kt; trkAt(K, sk, kp, kt); const double dt = glm::dot(kt, w); if (std::fabs(dt) < .45) return;
      const int dir = dt > 0 ? 1 : -1; if ((dir > 0 && sk > K.L - .05) || (dir < 0 && sk < .05)) return;
      double score = std::fabs(dt); const double side = glm::dot(glm::dvec2(kt.x, kt.z) * (double)dir, glm::dvec2(-w.z, w.x));
      if (steer != 0 && std::fabs(side) > .05 && (side > 0) == (steer > 0)) score += 2; if (took(st.tr, k)) score += 4;
      if (score > bscore) { bscore = score; bk = k; bs = sk; bdir = dir; } };
    if (T.attJ[e] >= 0 && T.attJ[e] < (int)tracks.size() && T.attJ[e] != st.tr) cand(T.attJ[e], T.attS[e]);
    for (size_t k = 0; k < tracks.size(); k++) { if ((int)k == st.tr) continue; const Track& K = tracks[k];
      if (glm::length(K.a - P0) < .35) cand((int)k, 0); if (glm::length(K.b - P0) < .35) cand((int)k, K.L);
      for (int e2 = 0; e2 < 2; e2++) if (K.attJ[e2] == st.tr && std::fabs(K.attS[e2] - sEnd) < .35) cand((int)k, e2 == 0 ? 0 : K.L); }
    if (bk < 0) return false;
    log(st.tr, bk); st.tr = bk; st.s = bs; st.dir = bdir;
  }
  return true;
}
// every car's place from the front car's: they follow it along the track at fixed distances
bool Life::consPose(Consist& c) const {
  bool all = true; double off = 0;
  for (size_t k = 0; k < c.cars.size(); k++) { TCar& tc = c.cars[k]; if (k) off += tcLen(c.cars[k - 1].m) / 2 + TCAR_GAP + tcLen(tc.m) / 2;
    TrkS st = c.head; glm::dvec3 p, tan;
    if (k) { st.dir = -st.dir; if (!trkMove(st, off, 0, nullptr, &c.hist)) all = false; st.dir = -st.dir; }
    if (st.tr < 0 || st.tr >= (int)tracks.size()) return false;
    trkAt(tracks[st.tr], st.s, p, tan); const glm::dvec3 f = tan * (double)st.dir * (tc.rev ? -1.0 : 1.0);
    tc.st = st; tc.p = p + glm::dvec3(0, .14, 0); tc.yaw = yawOf(f); tc.pitch = std::asin(std::clamp(f.y, -1.0, 1.0)); }
  return all;
}
// the second tap: plan the piece from the first tap (trkA_ ...) to b
struct TrkPlanR { bool ok = false; std::string why; Track t; int cost = 0; };
static TrkPlanR trkPlanFn(const Life& L, glm::dvec3 b, const glm::dvec3& look) {
  TrkPlanR r; Track& t = r.t; t.m = L.trkM_; t.a = L.trkA_; const bool mine = t.m == 90;
  // the end: on the end of a piece (it joins), on its middle (it merges), or free
  int ej = -1; double es = 0; glm::dvec2 etan(0); bool efix = false;
  for (size_t k = 0; k < L.tracks.size() && ej < 0; k++) { const Track& K = L.tracks[k];
    if (glm::length(K.a - b) < 2.2 && glm::length(K.a - t.a) > .5) { ej = (int)k; es = 0; b = K.a; etan = K.ta; efix = true; }
    else if (glm::length(K.b - b) < 2.2 && glm::length(K.b - t.a) > .5) { ej = (int)k; es = K.L; b = K.b; etan = -K.tb; efix = true; } }
  if (ej < 0) { double s = 0, dd = 0; const int k = L.trkNear(b, 1.0, s, dd);
    if (k >= 0 && s > 1 && s < L.tracks[k].L - 1 && !(k == L.trkAJ_)) { glm::dvec3 p, tn; L.trkAt(L.tracks[k], s, p, tn); ej = k; es = s; b = p; etan = glm::normalize(glm::dvec2(tn.x, tn.z)); efix = true; } }
  glm::dvec2 chord(b.x - t.a.x, b.z - t.a.z); double D = glm::length(chord);
  if (D < 1.5 && !L.trkAFix_ && ej < 0) {   // a short tap: a 2 m piece in one of 8 directions (the way you look)
    const double ang = std::round(std::atan2(look.z, look.x) / (PI / 4)) * (PI / 4); b = t.a + glm::dvec3(std::cos(ang) * 2, 0, std::sin(ang) * 2); chord = glm::dvec2(b.x - t.a.x, b.z - t.a.z); D = 2; }
  if (D < 1.5) { r.why = "قصيرة: كمّل أبعد"; return r; }
  if (D > TRK_MAX) { r.why = "طويلة: القطعة لين 40 م"; return r; }
  const glm::dvec2 cd = chord / D;
  if (L.trkAFix_) { t.ta = L.trkAT_; if (L.trkAMid_ && glm::dot(t.ta, cd) < 0) t.ta = -t.ta; } else t.ta = cd;
  if (efix) { t.tb = etan; if (es > .05 && es < L.tracks[ej].L - .05 && glm::dot(t.tb, cd) < 0) t.tb = -t.tb; } else t.tb = 2 * glm::dot(cd, t.ta) * cd - t.ta;
  if (std::fabs(b.y - t.a.y) > D * .3) { r.why = "منحدرة كثير"; return r; }
  if (glm::dot(t.ta, cd) < .5 || glm::dot(t.tb, cd) < .5) { r.why = "اللفة حادة"; return r; }
  t.b = b; L.trkBuild(t);
  const double minR = mine ? 3 : 6; for (size_t i = 2; i < t.pts.size(); i++) { const glm::dvec2 u(t.pts[i - 1].x - t.pts[i - 2].x, t.pts[i - 1].z - t.pts[i - 2].z), v(t.pts[i].x - t.pts[i - 1].x, t.pts[i].z - t.pts[i - 1].z);
    const double lu = glm::length(u), lv = glm::length(v); if (lu < 1e-6 || lv < 1e-6) continue; const double a = std::acos(std::clamp(glm::dot(u, v) / (lu * lv), -1.0, 1.0));
    if (a > 1e-4 && (lu + lv) / 2 / a < minR) { r.why = "اللفة حادة"; return r; } }
  if (L.trkAJ_ >= 0) { t.attJ[0] = L.trkAJ_; t.attS[0] = L.trkAS_; }
  if (ej >= 0) { t.attJ[1] = ej; t.attS[1] = es; }
  r.cost = (int)std::ceil(t.L / 2); r.ok = true; return r;
}
bool Life::trkPlace(const glm::dvec3& a, const glm::dvec3& b, int m, bool survival) {
  trkM_ = m; trkA_ = a; trkAJ_ = -1; trkAFix_ = false; trkAMid_ = false;
  for (size_t k = 0; k < tracks.size(); k++) { const Track& K = tracks[k];   // the first tap: on an end (it goes on) or the middle (a fork)
    if (glm::length(K.b - a) < 2.2) { trkA_ = K.b; trkAJ_ = (int)k; trkAS_ = K.L; trkAT_ = K.tb; trkAFix_ = true; break; }
    if (glm::length(K.a - a) < 2.2) { trkA_ = K.a; trkAJ_ = (int)k; trkAS_ = 0; trkAT_ = -K.ta; trkAFix_ = true; break; } }
  if (trkAJ_ < 0) { double s = 0, dd = 0; const int k = trkNear(a, 1.0, s, dd);
    if (k >= 0) { glm::dvec3 p, tn; trkAt(tracks[k], s, p, tn); trkA_ = p; trkAJ_ = k; trkAS_ = s; trkAT_ = glm::normalize(glm::dvec2(tn.x, tn.z)); trkAFix_ = true; trkAMid_ = true; } }
  TrkPlanR r = trkPlanFn(*this, b, b - a); if (!r.ok) { P.say("ما تنفع: " + r.why); return false; }
  if (survival && P.inv.count(m) < r.cost) { P.say("تحتاج " + std::to_string(r.cost) + " " + MAT_NAME[m]); return false; }
  if (survival) P.inv.take(m, r.cost);
  tracks.push_back(std::move(r.t)); stat("rail"); sound("place", &b, .8f, .8f); return true;
}

int Life::hitTCar(const glm::dvec3& o, const glm::dvec3& d, double maxD, double& tOut, int* car) const {
  int best = -1; double bt = maxD;
  for (size_t i = 0; i < trains.size(); i++) for (size_t k = 0; k < trains[i].cars.size(); k++) { const TCar& c = trains[i].cars[k];
    const double hw = c.m == 105 ? 1.55 : 1.6, hl = tcLen(c.m) / 2, h = c.m == 105 ? 3.9 : 4.3, cy = std::cos(c.yaw), sy = std::sin(c.yaw);
    auto loc = [&](glm::dvec3 v, bool dir) { if (!dir) v -= c.p; return glm::dvec3(v.x * cy - v.z * sy, v.y, v.x * sy + v.z * cy); };
    const glm::dvec3 lo = loc(o, false), ld = loc(d, true), mn(-hw, 0, -hl), mx(hw, h, hl); double t0 = 0, t1 = bt; bool ok = true;
    for (int a = 0; a < 3 && ok; a++) { if (std::fabs(ld[a]) < 1e-9) { if (lo[a] < mn[a] || lo[a] > mx[a]) ok = false; continue; } double u = (mn[a] - lo[a]) / ld[a], v = (mx[a] - lo[a]) / ld[a]; if (u > v) std::swap(u, v); t0 = std::max(t0, u); t1 = std::min(t1, v); if (t0 > t1) ok = false; }
    if (ok && t0 < bt) { bt = t0; best = (int)i; if (car) *car = (int)k; } }
  tOut = bt; return best;
}

void Life::trainExit() {
  if (!inTrain()) { drivingTrain = -1; return; } const TCar& c = trains[drivingTrain].cars[drivingTCar]; const double cy = std::cos(c.yaw), sy = std::sin(c.yaw);
  glm::dvec3 p(c.p.x + cy * -2.6, c.p.y + 1, c.p.z - sy * -2.6); const double g = floorBelow(p.x, p.y + 2, p.z, 8);
  exitTo_ = glm::dvec3(p.x, g > -1e8 ? g : c.p.y, p.z); exitAsk_ = true; drivingTrain = -1;
}

bool Life::trainRight(const LifeIO& io, bool aimBlock, double blockDist) {
  const int h = P.inv.hot[P.inv.sel]; const bool sv = P.mode == Mode::Survival; const glm::dvec3 f(io.fwd);
  // the rail in hand: the first tap starts a piece, the second lays it
  if (h == 89 || h == 90) {
    double tt = 0, s = 0, dd = 0; glm::dvec3 at; bool got = false;
    { int ci = 0; if (hitTCar(io.eye, f, 6, tt, &ci) >= 0 && (!aimBlock || tt < blockDist)) { P.say("وجّه على الأرض"); return true; } }
    // a piece under the cross (nearer than the block) counts as the tap point
    for (double t = .5; t <= 7 && !got; t += .25) { const glm::dvec3 q = io.eye + f * t; if (aimBlock && t > blockDist + .3) break; if (trkNear(q, .6, s, dd) >= 0) { at = q; got = true; } }
    if (!got) { if (!aimBlock) return false; at = io.eye + f * std::max(0.0, blockDist - .03); }
    if (!trkPend_) { trkPend_ = true; trkM_ = h; trkA_ = at; P.say("الحين اضغط وين تبغى تنتهي السكة (لين 40 م)"); sound("click", nullptr, .7f); return true; }
    trkPend_ = false; trkPlace(trkA_, at, h, sv); return true; }
  // a ready train car in hand: on the track
  if (isTrainItem(h)) {
    if (!aimBlock && !trkAimOk_) return false;
    const glm::dvec3 at = trkAimOk_ ? trkAim_ : io.eye + f * std::max(0.0, blockDist - .05); double s = 0, dd = 0; const int k = trkNear(at, 2.5, s, dd);
    if (k < 0) { P.say("حطها على سكة قطار"); return true; }
    Consist c; TCar tc; tc.m = h; c.cars.push_back(tc); glm::dvec3 p, tn; trkAt(tracks[k], s, p, tn);
    c.head = {k, s, glm::dot(tn, f) >= 0 ? 1 : -1}; consPose(c);
    for (auto& o : trains) for (auto& oc : o.cars) if (glm::length(oc.p - c.cars[0].p) < (tcLen(oc.m) + tcLen(h)) / 2 - .3) { P.say("المكان مشغول بعربة ثانية"); return true; }
    trains.push_back(std::move(c)); if (sv) P.inv.take(h, 1); stat("train"); sound("place", &p, .9f, .6f);
    P.say(tcPowered(h) ? "وُضعت. اركبها بحرف F: W تمشي · S تفرمل وترجع · A / D تختار التحويلة · G القطار · F تنزل" : "وُضعت العربة. اربطها بقاطرة بوصلة الربط"); return true; }
  // the coupler: joins the nearest train end to this one, or (nothing near) unhooks this car from the one in front
  double tt = 0; int ci = 0; const int ti = hitTCar(io.eye, f, 5, tt, &ci);
  if (ti < 0 || (aimBlock && tt > blockDist)) return false;
  if (h == 96) {
    auto ends = [&](const Consist& c, glm::dvec3& fr, glm::dvec3& bk) { const TCar& a = c.cars.front(); const TCar& z = c.cars.back();
      const glm::dvec3 fa(-std::sin(a.yaw) * (a.rev ? -1 : 1), 0, -std::cos(a.yaw) * (a.rev ? -1 : 1)), fz(-std::sin(z.yaw) * (z.rev ? -1 : 1), 0, -std::cos(z.yaw) * (z.rev ? -1 : 1));
      fr = a.p + fa * (tcLen(a.m) / 2); bk = z.p - fz * (tcLen(z.m) / 2); };
    glm::dvec3 af, ab; ends(trains[ti], af, ab); int bj = -1, how = 0; double bd = 4.5;
    for (size_t j = 0; j < trains.size(); j++) { if ((int)j == ti) continue; glm::dvec3 bf, bb; ends(trains[j], bf, bb);
      const double d4[4] = {glm::length(ab - bf), glm::length(ab - bb), glm::length(af - bb), glm::length(af - bf)};
      for (int q = 0; q < 4; q++) if (d4[q] < bd) { bd = d4[q]; bj = (int)j; how = q; } }
    if (bj >= 0) { Consist A = trains[ti], B = trains[bj]; Consist N;
      auto revd = [](std::vector<TCar> v) { std::reverse(v.begin(), v.end()); for (auto& c : v) c.rev = !c.rev; return v; };
      if (how == 0) { N = A; N.cars.insert(N.cars.end(), B.cars.begin(), B.cars.end()); }
      else if (how == 1) { N = A; auto r = revd(B.cars); N.cars.insert(N.cars.end(), r.begin(), r.end()); }
      else if (how == 2) { N = B; N.cars.insert(N.cars.end(), A.cars.begin(), A.cars.end()); }
      else { N = A; TrkS st = B.cars.back().st; st.dir = -st.dir; N.head = st; N.cars = revd(B.cars); N.cars.insert(N.cars.end(), A.cars.begin(), A.cars.end()); N.hist.clear(); }
      N.sp = 0; if (how != 3) N.hist.insert(N.hist.end(), B.hist.begin(), B.hist.end()); consPose(N);
      const bool drvA = drivingTrain == ti, drvB = drivingTrain == bj; const glm::dvec3 dp = (drvA || drvB) ? trains[drivingTrain].cars[drivingTCar].p : glm::dvec3(0);
      int dk = 0; double dbest = 1e9; for (size_t q = 0; q < N.cars.size(); q++) { const double e = glm::length(N.cars[q].p - dp); if (e < dbest) { dbest = e; dk = (int)q; } }
      trains[ti] = std::move(N); trains.erase(trains.begin() + bj); const int ni = bj < ti ? ti - 1 : ti;
      if (drvA || drvB) { drivingTrain = ni; drivingTCar = dk; } else if (drivingTrain > bj) drivingTrain--;
      if (sv) P.inv.take(96, 1); stat("couple"); sound("click", &trains[ni].cars[0].p, 1.f, .6f); P.say("انربطت العربات (" + std::to_string(trains[ni].cars.size()) + ")"); return true; }
    Consist& A = trains[ti]; if (A.cars.size() < 2) { P.say("ما فيه عربة قريبة تربطها (قرّبها لين 4 م)"); return true; }
    const int at = std::max(1, ci); Consist N; N.cars.assign(A.cars.begin() + at, A.cars.end()); N.head = N.cars[0].st; N.sp = A.sp * .9;
    N.hist = A.hist; A.cars.resize(at); trains.push_back(std::move(N)); consPose(trains.back());
    if (drivingTrain == ti && drivingTCar >= at) { drivingTrain = (int)trains.size() - 1; drivingTCar -= at; }
    if (sv) P.inv.add(P.mode, 96, 1); sound("click", nullptr, 1.f, .9f); P.say("انفكت العربات"); return true; }
  // get in a locomotive
  if (tcPowered(trains[ti].cars[ci].m)) { drivingTrain = ti; drivingTCar = ci; enterYaw_ = true; stat("drives"); stat("trainRide");
    P.say("بالقطار: W تسرّع · S تفرمل وترجع · Space فرامل · A / D التحويلة عند التفرعات · G القطار · F تنزل"); return true; }
  P.say(std::string(tcName(trains[ti].cars[ci].m)) + ": تحتاج قاطرة تسحبها (اربطها بوصلة الربط)"); return true;
}

bool Life::trainLeft(const LifeIO& io) {
  const glm::dvec3 f(io.fwd); double tt = 0; int ci = 0; const int ti = hitTCar(io.eye, f, 4.5, tt, &ci);
  if (ti >= 0 && rayBlock(io.eye, f, tt) >= tt - .05) { Consist& c = trains[ti]; TCar& tc = c.cars[ci]; tc.hp -= 8; tc.hurtT = .25f; sound("bump", &tc.p, .5f, 1.1f); P.swing = 1;
    if (tc.hp <= 0) { P.dropAt(tc.m, 1, tc.p + glm::dvec3(0, 1, 0));
      if (drivingTrain == ti) trainExit();
      std::vector<TCar> rest(c.cars.begin() + ci + 1, c.cars.end()); c.cars.resize(ci);
      if (!rest.empty()) { Consist N; N.cars = rest; N.head = rest[0].st; N.hist = c.hist; trains.push_back(std::move(N)); }
      if (c.cars.empty()) { trains.erase(trains.begin() + ti); if (drivingTrain > ti) drivingTrain--; } }
    return true; }
  // a hit on the rails: the piece comes up (its rails back)
  double bd = rayBlock(io.eye, f, 5);
  for (double t = .3; t <= std::min(5.0, bd + .3); t += .2) { double s = 0, dd = 0; const int k = trkNear(io.eye + f * t, .45, s, dd); if (k < 0) continue;
    for (auto& c : trains) for (auto& tc : c.cars) if (tc.st.tr == k) { P.say("فيه قطار على السكة"); return true; }
    Track T = tracks[k]; tracks.erase(tracks.begin() + k);
    for (auto& o : tracks) for (int e = 0; e < 2; e++) { if (o.attJ[e] == k) o.attJ[e] = -1; else if (o.attJ[e] > k) o.attJ[e]--; }
    for (auto& c : trains) { if (c.head.tr > k) c.head.tr--; for (auto& tc : c.cars) if (tc.st.tr > k) tc.st.tr--; for (auto& h : c.hist) { if (h.first > k) h.first--; if (h.second > k) h.second--; } }
    const int n = std::max(1, (int)std::ceil(T.L / 2)); if (P.mode == Mode::Survival) P.dropAt(T.m, n, io.eye + f * t);
    sound("break", &T.a, .8f, .8f); P.swing = 1; trkPend_ = false; return true; }
  return false;
}

void Life::trainTick(double dt, LifeIO& io) {
  trainHitT_ = std::max(0.f, trainHitT_ - (float)dt);
  // where the cross points (for the preview and placing cars)
  { const glm::dvec3 f(io.fwd); const double bd = rayBlock(io.eye, f, 8); trkAimOk_ = bd < 8; trkAim_ = io.eye + f * std::max(0.0, bd - .03);
    const int h = P.inv.hot[P.inv.sel]; if (trkPend_ && h != 89 && h != 90) trkPend_ = false;
    if (trkPend_) { glm::dvec3 b = trkAim_; double s = 0, dd = 0; for (double t = .5; t <= 7; t += .25) { const glm::dvec3 q = io.eye + f * t; if (trkAimOk_ && t > bd + .3) break; if (trkNear(q, .6, s, dd) >= 0) { b = q; break; } }
      const TrkPlanR r = trkPlanFn(*this, b, f); trkTipOk_ = r.ok; trkLastD_ = r.ok ? r.t.L : 0;
      trkTip_ = r.ok ? "سكة " + std::to_string((int)std::lround(r.t.L)) + " م" + (P.mode == Mode::Survival ? " · تحتاج " + std::to_string(r.cost) + " (معك " + std::to_string(P.inv.count(trkM_)) + ")" : "") : r.why; } }
  const bool drv = inTrain() && !dead;
  if (drv && !cplOpen) { int ec = 0; const int nb = cplNear(ec); if (nb >= 0 && std::fabs(trains[drivingTrain].sp) < 1.4) { if (cplTold_ != nb + 1) { cplTold_ = nb + 1; P.say("العربة لاصقة: اضغط G واختر «اشبك»"); } } else if (nb < 0) cplTold_ = 0; }
  for (int i = 0; i < (int)trains.size(); i++) { Consist& c = trains[i]; if (c.cars.empty()) continue;
    c.bumpT = std::max(0.f, c.bumpT - (float)dt); for (auto& tc : c.cars) tc.hurtT = std::max(0.f, tc.hurtT - (float)dt);
    if (!W.chunkAt((int)std::floor(c.cars[0].p.x / C), (int)std::floor(c.cars[0].p.z / C))) continue;   // far away: it waits
    double mass = 0, F = 0, vmax = 1e9; int hbs = 0; for (auto& tc : c.cars) { mass += tcMass(tc.m) * (tc.load ? 3.5 : 1); hbs += tc.hb; if (tcPowered(tc.m)) { F += tcForce(tc.m); vmax = std::min(vmax, tcVmax(tc.m)); } }
    const bool me = drv && i == drivingTrain; double a = 0;
    double thr = me ? drvThrottle : 0; if (me && c.cars[drivingTCar].rev) thr = -thr;
    if (me && F > 0 && std::fabs(thr) > .1) { if (thr * c.sp >= 0 || std::fabs(c.sp) < .3) a = thr * F / mass; else a = (thr > 0 ? 1 : -1) * 2.2; }
    const double sg = c.sp > 0 ? 1 : c.sp < 0 ? -1 : 0;
    const double fr = .06 + .00025 * c.sp * c.sp + (me && drvBrake ? 3.0 : 0) + hbs * 2.5 / c.cars.size();
    glm::dvec3 hp, ht; trkAt(tracks[c.head.tr], c.head.s, hp, ht); a -= 9.8 * ht.y * c.head.dir * .6;   // the slope pulls
    c.sp += a * dt; if (sg != 0) { const double nsp = c.sp - sg * fr * dt; c.sp = (nsp * sg < 0 && std::fabs(a) < fr) ? 0 : nsp; }
    if (vmax < 1e8) c.sp = std::clamp(c.sp, -vmax * .35, vmax); else c.sp = std::clamp(c.sp, -40.0, 40.0);
    if (std::fabs(c.sp) < 1e-4) continue;
    const TrkS old = c.head; const double d = std::fabs(c.sp) * dt; bool ok;
    const int steer = me ? (drvSteer > .3f ? 1 : drvSteer < -.3f ? -1 : 0) : 0;
    if (c.sp > 0) ok = trkMove(c.head, d, steer, &c.hist, nullptr);
    else { c.head.dir = -c.head.dir; ok = trkMove(c.head, d, 0, nullptr, &c.hist); c.head.dir = -c.head.dir; }
    const bool all = consPose(c);
    bool blocked = !ok || (c.sp < 0 && !all);
    // another train in the way
    if (!blocked) for (int j = 0; j < (int)trains.size() && !blocked; j++) if (j != i) for (auto& oc : trains[j].cars) {
      const TCar& lead = c.sp > 0 ? c.cars.front() : c.cars.back(); if (std::fabs(oc.p.y - lead.p.y) > 3) continue;
      if (glm::length(glm::dvec2(oc.p.x - lead.p.x, oc.p.z - lead.p.z)) < (tcLen(oc.m) + tcLen(lead.m)) / 2 + .2) { blocked = true;
        if (std::fabs(c.sp) > 6) { for (auto& q : trains[j].cars) { q.hp -= (float)std::fabs(c.sp) * .6f; q.hurtT = .4f; } } trains[j].sp += c.sp * .3; break; } }
    if (blocked) { if (std::fabs(c.sp) > 2 && c.bumpT <= 0) { sound("bump", &c.cars[0].p, std::min(1.f, (float)std::fabs(c.sp) / 10), .5f); c.bumpT = .6f; } c.head = old; consPose(c); c.sp = 0; continue; }
    // the cars run over what stands on the line
    if (std::fabs(c.sp) > 2) for (auto& tc : c.cars) { const double cy = std::cos(tc.yaw), sy = std::sin(tc.yaw), hl = tcLen(tc.m) / 2 + .3;
      auto inside = [&](const glm::dvec3& q) { const glm::dvec3 v = q - tc.p; const double lx = v.x * cy - v.z * sy, lz = v.x * sy + v.z * cy; return std::fabs(lx) < 1.9 && std::fabs(lz) < hl && v.y > -1 && v.y < 4.2; };
      for (auto& m : mobs) if (m.hp > 0 && inside(m.p)) { m.hp -= (float)std::fabs(c.sp) * 2.5f; m.hurtT = .3f; const glm::dvec3 fw(-std::sin(tc.yaw), 0, -std::cos(tc.yaw)); m.kx += fw.x * c.sp * .6 + cy * 6; m.kz += fw.z * c.sp * .6 - sy * 6; m.vy = 6; if (m.hp <= 0) kill(m); }
      if (!me && !dead && trainHitT_ <= 0 && false && !(inTrain()) && inside(io.pos)) { trainHitT_ = 1; hurt((float)std::fabs(c.sp) * 2.2f, "القطار"); sound("bump", &io.pos, 1.f, .6f); } }
  }
  // the player can't stand inside a car: pushed out to its nearer side (a moving one hits too)
  if (!inTrain() && !dead) for (auto& c : trains) for (auto& tc : c.cars) { const glm::dvec3 v = io.pos - tc.p; if (v.y < -1 || v.y > 4.2 || glm::length(glm::dvec2(v.x, v.z)) > tcLen(tc.m)) continue;
      const double cy = std::cos(tc.yaw), sy = std::sin(tc.yaw), lx = v.x * cy - v.z * sy, lz = v.x * sy + v.z * cy, hl = tcLen(tc.m) / 2 + .3; if (std::fabs(lx) > 1.9 || std::fabs(lz) > hl) continue;
      const double side = lx >= 0 ? 1 : -1, push = (1.95 - std::fabs(lx)) * side; io.pos.x += cy * push; io.pos.z -= sy * push; exitTo_ = io.pos; exitAsk_ = true;
      if (std::fabs(c.sp) > 2 && trainHitT_ <= 0) { trainHitT_ = 1; hurt((float)std::fabs(c.sp) * 2.2f, "القطار"); sound("bump", &io.pos, 1.f, .6f); io.vel.y = 5; } }
  // remove what broke
  for (int i = (int)trains.size() - 1; i >= 0; i--) { auto& cs = trains[i].cars; for (int k = (int)cs.size() - 1; k >= 0; k--) if (cs[k].hp <= 0) {
      sound("explode", &cs[k].p, .6f, 1.2f); if (drivingTrain == i) trainExit(); cs.erase(cs.begin() + k); }
    if (cs.empty()) { trains.erase(trains.begin() + i); if (drivingTrain > i) drivingTrain--; } else consPose(trains[i]); }
  // in the cab: the eye rides with the driver's seat (front of the locomotive)
  if (inTrain()) { const TCar& tc = trains[drivingTrain].cars[drivingTCar]; const double hl = tcLen(tc.m) / 2;
    const glm::dvec3 fw(-std::sin(tc.yaw), 0, -std::cos(tc.yaw)), rt(std::cos(tc.yaw), 0, -std::sin(tc.yaw)); const double eyeY = tc.m == 105 ? 2.35 : 3.0;
    io.pos = tc.p + fw * (hl - (tc.m == 105 ? 3.2 : 2.6)) - rt * .6 + glm::dvec3(0, eyeY - 1.62, 0); io.vel = glm::dvec3(0); io.ground = true;
    if (enterYaw_) { io.yaw = tc.yaw; enterYaw_ = false; } stat("dVeh", std::fabs(trains[drivingTrain].sp) * dt);
    if (au_) { if (!engH_) engH_ = au_->play("engine", json{{"loop", true}, {"volume", .0}}); if (engH_) au_->set(engH_, json{{"volume", .3 + std::min(.3, std::fabs(trains[drivingTrain].sp) / 90)}, {"pitch", .45 + std::fabs(trains[drivingTrain].sp) / 60}}); } }
}

// drawing: each piece of track is built once (sleepers, two rails, ballast), then copied in with the camera's offset
void Life::trainDraw(CpuPart& cp, pge::Frame& f) {
  for (Track& t : tracks) {
    if (glm::length(glm::dvec2(io_.eye.x - (t.a.x + t.b.x) / 2, io_.eye.z - (t.a.z + t.b.z) / 2)) > t.L / 2 + 220) continue;
    if (!t.gp) { CpuPart tp; const bool mine = t.m == 90; const float hw = mine ? .46f : .72f, sw = mine ? 1.5f : 2.5f;
      auto M = [&](const glm::dvec3& p, const glm::dvec3& d) { const glm::dvec3 n = glm::normalize(d); return glm::translate(glm::mat4(1), glm::vec3(p - t.a)) * glm::rotate(glm::mat4(1), (float)yawOf(n), glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), (float)std::asin(std::clamp(n.y, -1.0, 1.0)), glm::vec3(1, 0, 0)); };
      for (size_t i = 1; i < t.pts.size(); i++) { const glm::dvec3 a = t.pts[i - 1], b = t.pts[i], d = b - a; const float l = (float)glm::length(d); if (l < 1e-4f) continue; const glm::mat4 m = M((a + b) * .5, d);
        if (!mine) cbox(tp, {0, -.17f, 0}, {3.1f, .1f, l + .03f}, 0x7a756d, m);
        cbox(tp, {-hw, .07f, 0}, {.09f, .14f, l + .03f}, mine ? 0x5e5a55 : 0x8c9299, m); cbox(tp, {hw, .07f, 0}, {.09f, .14f, l + .03f}, mine ? 0x5e5a55 : 0x8c9299, m); }
      for (double s = .3; s < t.L; s += mine ? .7 : .6) { glm::dvec3 p, tn; trkAt(t, s, p, tn); cbox(tp, {0, -.07f, 0}, {sw, .13f, .24f}, mine ? 0x5a3c22 : 0x6b4a2e, M(p, tn)); }
      t.gp = std::shared_ptr<GpuPart>(new GpuPart(), [](GpuPart* g) { g->free(); delete g; }); uploadPart(*t.gp, tp, false, t.a); }
    drawPart(f, *t.gp, true); }
  // the preview of the piece being laid: green when it fits, red when not
  if (trkPend_) { const glm::dvec3 f(io_.fwd); glm::dvec3 b = trkAim_; double s = 0, dd = 0;
    for (double t = .5; t <= 7; t += .25) { const glm::dvec3 q = io_.eye + f * t; const double bd = glm::length(trkAim_ - io_.eye); if (trkAimOk_ && t > bd + .3) break; if (trkNear(q, .6, s, dd) >= 0) { b = q; break; } }
    TrkPlanR r = trkPlanFn(*this, b, f); const uint32_t col = r.ok ? 0x30e060 : 0xe03030;
    cbox(cp, glm::vec3(relA(trkA_)) + glm::vec3(0, .35f, 0), {.35f, .7f, .35f}, 0xffd23c, glm::mat4(1));
    if (r.ok) for (double q = 0; q <= r.t.L; q += .5) { glm::dvec3 p, tn; trkAt(r.t, q, p, tn); cbox(cp, glm::vec3(relA(p)) + glm::vec3(0, .1f, 0), {.5f, .12f, .5f}, col, glm::mat4(1)); }
    else for (int i = 0; i <= 12; i++) cbox(cp, glm::vec3(relA(glm::mix(trkA_, b, i / 12.0))) + glm::vec3(0, .1f, 0), {.3f, .12f, .3f}, col, glm::mat4(1)); }
  // the cars
  for (size_t ti = 0; ti < trains.size(); ti++) for (size_t k = 0; k < trains[ti].cars.size(); k++) { const TCar& c = trains[ti].cars[k];
    if (glm::length(c.p - io_.eye) > 260) continue;
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(c.p)) * glm::rotate(glm::mat4(1), (float)c.yaw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), (float)c.pitch, glm::vec3(1, 0, 0));
    const float hk = c.hurtT > 0 ? 1.f : 0.f, L = (float)tcLen(c.m), hl = L / 2; const bool inside = inTrain() && (int)ti == drivingTrain && (int)k == drivingTCar && camView == 0;
    auto B = [&](glm::vec3 p, glm::vec3 sz, uint32_t col) { cbox(cp, p, sz, col, M, hk); };
    // the running gear: two bogies (4 wheels each) and the frame
    for (int bg = -1; bg <= 1; bg += 2) { const float bz = bg * (hl - 2.4f); B({0, .55f, bz}, {2.2f, .35f, 2.6f}, 0x2a2b2d);
      for (int w = -1; w <= 1; w += 2) for (int sd = -1; sd <= 1; sd += 2) B({sd * .72f, .45f, bz + w * .85f}, {.16f, .9f, .9f}, 0x1c1c1c); }
    B({0, 1.0f, 0}, {2.9f, .3f, L - .2f}, 0x26282b);
    if (c.m == 92) {   // diesel freight locomotive: long hood, cab at the front, yellow nose and stripes
      if (!inside) B({0, 2.35f, -hl + 2.0f}, {3.1f, 2.5f, 3.2f}, 0xd9a21b); else { B({0, 4.0f, -hl + 2.0f}, {3.1f, .1f, 3.2f}, 0xd9a21b); B({0, 1.9f, -hl + .7f}, {3.0f, .7f, .5f}, 0x2a2a2a); B({-.6f, 2.3f, -hl + .8f}, {.5f, .3f, .1f}, 0x111111); }
      if (!inside) { B({0, 2.9f, -hl + .38f}, {2.6f, .8f, .06f}, 0x1c2a33); B({-1.56f, 2.9f, -hl + 2.0f}, {.06f, .7f, 1.6f}, 0x1c2a33); B({1.56f, 2.9f, -hl + 2.0f}, {.06f, .7f, 1.6f}, 0x1c2a33); }
      B({0, 2.2f, 1.3f}, {2.4f, 2.1f, L - 5.6f}, 0xc8901a); B({0, 3.35f, 2.5f}, {1.2f, .2f, 2.0f}, 0x333333); B({0, 1.4f, -hl + .25f}, {3.0f, .5f, .3f}, 0xf2c230);
      B({-1.0f, 1.8f, -hl + .3f}, {.35f, .2f, .05f}, 0xfff4c0); B({1.0f, 1.8f, -hl + .3f}, {.35f, .2f, .05f}, 0xfff4c0); B({0, 1.25f, hl - .05f}, {2.6f, .3f, .15f}, 0x222222); B({0, 3.75f, -hl + 2.0f}, {.4f, .15f, .4f}, 0x999999); }
    else if (c.m == 105) {   // high-speed train: white, a low pointed nose, a blue line, long windows
      B({0, 2.3f, 1.2f}, {3.0f, 2.6f, L - 6.4f}, 0xf2f3f5); B({0, 1.55f, 1.2f}, {3.02f, .3f, L - 6.4f}, 0x1f56c8); B({0, 2.75f, 1.2f}, {3.04f, .55f, L - 7.4f}, 0x1b2733);
      if (!inside) { B({0, 2.0f, -hl + 3.6f}, {2.9f, 2.0f, 2.4f}, 0xf2f3f5); B({0, 1.6f, -hl + 1.6f}, {2.6f, 1.2f, 1.8f}, 0xf2f3f5); B({0, 1.35f, -hl + .5f}, {1.9f, .7f, .8f}, 0xe8e9ec); B({0, 2.6f, -hl + 2.6f}, {2.5f, .5f, 1.2f}, 0x1b2733); }
      else { B({0, 3.6f, -hl + 3.6f}, {2.9f, .1f, 2.4f}, 0xf2f3f5); B({0, 1.75f, -hl + 2.6f}, {2.6f, .6f, .6f}, 0x2a2a2a); }
      B({-.8f, 1.35f, -hl + .15f}, {.4f, .12f, .05f}, 0xfff4c0); B({.8f, 1.35f, -hl + .15f}, {.4f, .12f, .05f}, 0xfff4c0); }
    else if (c.m == 97) {   // tank car: a round tank (crossed boxes) on the frame
      B({0, 2.45f, 0}, {2.7f, 1.9f, L - 1.4f}, 0x3b3f44); B({0, 2.45f, 0}, {1.9f, 2.7f, L - 1.4f}, 0x3b3f44); B({0, 3.85f, 0}, {.9f, .25f, .9f}, 0x26282b); B({0, 2.45f, 0}, {2.75f, .25f, L - 1.3f}, 0xd0d0d0); }
    else if (c.m == 98) {   // hopper: open top, coal inside, sloped sides
      B({0, 2.3f, 0}, {3.0f, 2.3f, L - .6f}, 0x2f6b3a); B({0, 3.3f, 0}, {2.7f, .3f, L - 1.0f}, 0x141414); B({0, 1.4f, -2}, {1.6f, .6f, 1.6f}, 0x2f6b3a); B({0, 1.4f, 2}, {1.6f, .6f, 1.6f}, 0x2f6b3a); }
    else {   // box car
      B({0, 2.55f, 0}, {3.0f, 2.8f, L - .4f}, 0x7a3a22); B({0, 4.0f, 0}, {3.1f, .14f, L - .3f}, 0x5a2a18); B({-1.52f, 2.4f, 0}, {.05f, 2.2f, 2.6f}, 0x60301c); B({1.52f, 2.4f, 0}, {.05f, 2.2f, 2.6f}, 0x60301c); }
    // couplers at both ends
    B({0, 1.1f, -hl - .3f}, {.3f, .25f, .7f}, 0x111111); B({0, 1.1f, hl + .3f}, {.3f, .25f, .7f}, 0x111111); }
}

void Life::trainHud(ImDrawList* dl, const ImVec2& S, float K) {
  ImFont* bf = bodyFont();
  auto tag = [&](const std::string& s, float y, ImU32 col) { const std::string v = pge::visualText(s); const ImVec2 ts = bf->CalcTextSizeA(17 * K, FLT_MAX, 0, v.c_str());
    dl->AddRectFilled({S.x / 2 - ts.x / 2 - 12 * K, y}, {S.x / 2 + ts.x / 2 + 12 * K, y + ts.y + 8 * K}, IM_COL32(0, 0, 0, 150), 6 * K); dl->AddText(bf, 17 * K, {S.x / 2 - ts.x / 2, y + 4 * K}, col, v.c_str()); };
  if (trkPend_) tag(trkTip_, S.y * .74f, trkTipOk_ ? IM_COL32(120, 255, 150, 255) : IM_COL32(255, 120, 110, 255));
  // the speedometer: a dial at the bottom right (cars and trains)
  double sp = 0, vmax = 0; std::string sub, sub2;
  if (inTrain()) { const Consist& c = trains[drivingTrain]; double ms = 0; sp = std::fabs(c.sp); for (auto& tc : c.cars) { ms += tcMass(tc.m) * (tc.load ? 3.5 : 1); if (tcPowered(tc.m)) vmax = std::max(vmax, tcVmax(tc.m)); }
    sub = std::to_string(c.cars.size()) + " عربات · " + std::to_string((int)ms) + " طن"; sub2 = drvSteer > .3f ? "التحويلة: يمين ←" : drvSteer < -.3f ? "التحويلة: يسار →" : "التحويلة: مستقيم (A / D)"; }
  else if (inCar()) { const Car& cc = cars[drivingCar]; sp = std::fabs(cc.sp); vmax = cc.V; const float mx = cc.m == 0 ? cc.hpMax : 40.f; sub = "الصحة " + std::to_string((int)std::lround(std::max(0.f, cc.hp) / std::max(1.f, mx) * 100)) + "%";
    if (cc.boat) sub2 = cc.jets ? "قارب نفاث" : cc.props ? "قارب · " + std::to_string(cc.props) + " مروحة" : "قارب بلا دفع"; else if (cc.jets) sub2 = "دفع نفاث"; }
  else return;
  const float R = 74 * K; const ImVec2 c(S.x - R - 30 * K, S.y - R - 96 * K); const float a0 = 2.4f, a1 = 7.0f; const double top = std::ceil(vmax * 3.6 / 20) * 20;
  dl->AddCircleFilled(c, R, IM_COL32(10, 12, 16, 190), 48); dl->PathArcTo(c, R - 6 * K, a0, a1, 40); dl->PathStroke(IM_COL32(255, 255, 255, 90), 0, 3 * K);
  const float u = (float)std::clamp(sp * 3.6 / std::max(1.0, top), 0.0, 1.0); dl->PathArcTo(c, R - 6 * K, a0, a0 + (a1 - a0) * u, 40); dl->PathStroke(u > .85f ? IM_COL32(255, 90, 70, 255) : IM_COL32(90, 200, 255, 255), 0, 5 * K);
  const float na = a0 + (a1 - a0) * u; dl->AddLine(c, {c.x + std::cos(na) * (R - 16 * K), c.y + std::sin(na) * (R - 16 * K)}, IM_COL32(255, 80, 60, 255), 3 * K);
  char b[32]; std::snprintf(b, sizeof b, "%d", (int)std::lround(sp * 3.6)); const ImVec2 ts = bf->CalcTextSizeA(30 * K, FLT_MAX, 0, b); dl->AddText(bf, 30 * K, {c.x - ts.x / 2, c.y + 10 * K}, IM_COL32(255, 255, 255, 255), b);
  const std::string kmh = pge::visualText("كم/س"); const ImVec2 ks = bf->CalcTextSizeA(13 * K, FLT_MAX, 0, kmh.c_str()); dl->AddText(bf, 13 * K, {c.x - ks.x / 2, c.y + 44 * K}, IM_COL32(200, 200, 200, 255), kmh.c_str());
  float ty = c.y - R - 44 * K; for (const std::string& line : {sub, sub2}) { if (line.empty()) continue; const std::string v = pge::visualText(line); const ImVec2 vs = bf->CalcTextSizeA(14 * K, FLT_MAX, 0, v.c_str());
    dl->AddRectFilled({S.x - vs.x - 34 * K, ty - 2 * K}, {S.x - 14 * K, ty + vs.y + 2 * K}, IM_COL32(0, 0, 0, 120), 4 * K); dl->AddText(bf, 14 * K, {S.x - vs.x - 24 * K, ty}, IM_COL32(255, 255, 255, 235), v.c_str()); ty += vs.y + 6 * K; }
}
}  // namespace blocki

namespace blocki {
// the nearest other train whose end touches one of ours (within 1.6 m): its index (and which of its cars is at that end)
int Life::cplNear(int& endCar) const {
  if (!inTrain()) return -1; const Consist& A = trains[drivingTrain];
  auto ends = [&](const Consist& c, glm::dvec3& fr, glm::dvec3& bk) { const TCar& a = c.cars.front(); const TCar& z = c.cars.back();
    const glm::dvec3 fa(-std::sin(a.yaw) * (a.rev ? -1 : 1), 0, -std::cos(a.yaw) * (a.rev ? -1 : 1)), fz(-std::sin(z.yaw) * (z.rev ? -1 : 1), 0, -std::cos(z.yaw) * (z.rev ? -1 : 1));
    fr = a.p + fa * (tcLen(a.m) / 2); bk = z.p - fz * (tcLen(z.m) / 2); };
  glm::dvec3 af, ab; ends(A, af, ab); int best = -1; double bd = 1.6;
  for (size_t j = 0; j < trains.size(); j++) { if ((int)j == drivingTrain || trains[j].cars.empty()) continue; glm::dvec3 bf, bb; ends(trains[j], bf, bb);
    const double d4[4] = {glm::length(ab - bf), glm::length(ab - bb), glm::length(af - bb), glm::length(af - bf)};
    for (int q = 0; q < 4; q++) if (d4[q] < bd) { bd = d4[q]; best = (int)j; endCar = (q == 0 || q == 3) ? 0 : (int)trains[j].cars.size() - 1; } }
  return best;
}
// F on a train car: into a locomotive
bool Life::trainF(const LifeIO& io, double bd) { double tt = 0; int ci = 0; const int ti = hitTCar(io.eye, glm::dvec3(io.fwd), 5, tt, &ci); if (ti < 0 || tt > bd + .3) return false;
  if (tcPowered(trains[ti].cars[ci].m)) { drivingTrain = ti; drivingTCar = ci; enterYaw_ = true; stat("drives"); stat("trainRide"); P.say("بالقطار: W تسرّع · S تفرمل وترجع · Space فرامل · A / D التحويلة عند التفرعات · G القطار · F تنزل"); }
  else P.say(std::string(tcName(trains[ti].cars[ci].m)) + ": تحتاج قاطرة تسحبها (اشبكها من القاطرة بـ G)"); return true; }
// couple from the cab: the touching car joins (the coupler item's joining, without the item)
bool Life::cplCouple() {
  int ec = 0; const int j = cplNear(ec); if (j < 0) return false; if (std::fabs(trains[drivingTrain].sp) >= 1.4) { P.say("خفّف السرعة تحت 5 كم/س عشان تشبك"); return false; }
  // reuse the coupler: aim at that car as if holding one
  const int keepSel = P.inv.sel, keepM = P.inv.hot[keepSel], keepN = P.inv.hn[keepSel]; const Mode keepMode = P.mode;
  P.inv.hot[keepSel] = 96; P.inv.hn[keepSel] = 1; P.mode = Mode::Creative;
  const TCar& t = trains[j].cars[ec]; LifeIO io2 = io_; io2.eye = t.p + glm::dvec3(0, 3, 0); io2.fwd = glm::vec3(0, -1, 0);
  const std::string nm = tcName(t.m); const bool ok = trainRight(io2, false, 9);   // (it keeps you in the cab of the joined train)
  P.inv.hot[keepSel] = keepM; P.inv.hn[keepSel] = keepN; P.mode = keepMode;
  if (ok) { sound("click", nullptr, 1.f, .5f); P.say("تشبكت: " + nm); }
  return ok;
}
void Life::cplPanel(ImDrawList* dl, const ImVec2& S, float K) {
  if (!cplOpen) return; if (!inTrain()) { cplOpen = false; return; }
  Consist& A = trains[drivingTrain]; ImFont* f = ImGui::GetFont(); const ImVec2 m2 = ImGui::GetIO().MousePos; const bool clk = ImGui::IsMouseClicked(0); const double kmh = std::fabs(A.sp) * 3.6;
  const float W2 = 620 * K, rh = 64 * K, H2 = 150 * K + rh * A.cars.size(), x0 = S.x / 2 - W2 / 2, y0 = std::max(20 * K, S.y / 2 - H2 / 2);
  dl->AddRectFilled({x0, y0}, {x0 + W2, y0 + H2}, IM_COL32(22, 26, 32, 240), 10 * K);
  auto T = [&](const std::string& s, float sz, ImVec2 at, ImU32 col, float al = 1) { const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); dl->AddText(f, sz, {at.x - ts.x * al, at.y}, col, v.c_str()); return ts; };
  auto btn = [&](float x, float y, float w, const std::string& s, bool on) { const bool h = m2.x >= x && m2.x < x + w && m2.y >= y && m2.y < y + 28 * K; dl->AddRectFilled({x, y}, {x + w, y + 28 * K}, on ? IM_COL32(255, 210, 61, 255) : h ? IM_COL32(80, 86, 96, 255) : IM_COL32(56, 60, 68, 255), 5 * K);
    T(s, 13 * K, {x + w / 2, y + 6 * K}, on ? IM_COL32(0, 0, 0, 255) : IM_COL32(235, 235, 235, 255), .5f); return h && clk; };
  T("القطار · G تقفل", 18 * K, {x0 + W2 - 16 * K, y0 + 12 * K}, IM_COL32(255, 255, 255, 255));
  int ec = 0; const int j = cplNear(ec); float y = y0 + 44 * K;
  if (j >= 0) { if (kmh < 5) { if (btn(x0 + W2 - 216 * K, y, 200 * K, std::string("اشبك ") + tcName(trains[j].cars[ec].m), false)) cplCouple(); } else T("خفّف السرعة تحت 5 كم/س عشان تشبك", 14 * K, {x0 + W2 - 16 * K, y + 4 * K}, IM_COL32(255, 200, 80, 255)); }
  else T("قرّب طرف القطار من عربة ثانية ببطء عشان تشبكها", 14 * K, {x0 + W2 - 16 * K, y + 4 * K}, IM_COL32(190, 195, 200, 255));
  y += 40 * K; double tons = 0; for (auto& tc : A.cars) tons += tcMass(tc.m) * (tc.load ? 3.5 : 1);
  T("العربات: " + std::to_string(A.cars.size()) + " · الوزن: " + std::to_string((int)std::lround(tons)) + " طن", 14 * K, {x0 + W2 - 16 * K, y}, IM_COL32(200, 205, 210, 255)); y += 30 * K;
  for (int i = 0; i < (int)A.cars.size(); i++) { TCar& u = A.cars[i]; const bool mine = i == drivingTCar;
    std::string st = tcPowered(u.m) ? "قاطرة" : std::string("الحمل: ") + (u.load ? "محمّلة" : "فاضية"); st += std::string(" · فرامل اليد: ") + (u.hb ? "مشدودة" : "مفكوكة");
    T(std::string(tcName(u.m)) + (mine ? " · أنت تسوقها" : "") + " · " + std::to_string(i + 1), 15 * K, {x0 + W2 - 16 * K, y}, IM_COL32(255, 255, 255, 255)); T(st, 12 * K, {x0 + W2 - 16 * K, y + 22 * K}, IM_COL32(170, 175, 180, 255));
    float bx = x0 + 16 * K;
    if (btn(bx, y + 8 * K, 130 * K, u.hb ? "فك فرامل اليد" : "شد فرامل اليد", u.hb)) u.hb = !u.hb; bx += 138 * K;
    if (!tcPowered(u.m)) { if (btn(bx, y + 8 * K, 110 * K, u.load ? "تفريغ الحمل" : "تحميل", u.load)) { if (kmh > 1) P.say("وقف القطار عشان تحمّل أو تفرّغ"); else { u.load = !u.load; P.say(u.load ? "انحملت العربة (صارت أثقل بكثير)" : "تفرّغت العربة"); } } bx += 118 * K; }
    if (!mine && i > 0 && btn(bx, y + 8 * K, 110 * K, "فصل من هنا", false)) { if (kmh > 2) P.say("وقف القطار أول عشان تفصل");
      else { const int at = i > drivingTCar ? i : i + 1; Consist N; N.cars.assign(A.cars.begin() + at, A.cars.end()); N.head = N.cars[0].st; N.sp = 0; N.hist = A.hist; const std::string nm = tcName(A.cars[i].m); A.cars.resize(at); trains.push_back(std::move(N)); consPose(trains.back()); sound("click", nullptr, 1.f, .9f); P.say("انفصلت " + nm + " وصارت لحالها"); return; } }
    y += rh; }
  if (A.cars.size() == 1) T("ما فيه عربات مشبوكة", 13 * K, {x0 + W2 / 2, y}, IM_COL32(170, 175, 180, 255), .5f);
}
}  // namespace blocki

// ---- a vehicle built on the lift with train wheels, over the rails (the original's v.trw): it runs along the track — W / S, A / D at the forks
namespace blocki {
void Life::railCarTick(Car& c, double dt, bool mine) {
  if (c.rsTr < 0 || c.rsTr >= (int)tracks.size()) { c.rail = false; return; }
  if (mine) driveTick(c, dt);
  float thr = 0; bool brk = c.pb; if (mine) { const float w = drvThrottle; brk = brk || drvBrake;
    if (!c.on) { if (std::fabs(w) > .2f && !c.offTip) { c.offTip = true; P.say("شغّل المحرك (E)"); } }
    else if (c.noGb) { if (std::fabs(w) > .2f && !c.gbWarn) { c.gbWarn = true; P.say("المحرك بدون قير: ركّب «قير عادي» أو «قير أوتوماتيك» على المحرك"); } }
    else thr = c.gbt == 1 ? (c.mg >= 1 ? std::max(0.f, w) : c.mg == -1 ? -std::max(0.f, w) : 0.f) : w; }
  const double pwK = (1 - c.tMul * (1 - c.boost) / (1 + c.tMul + c.sMul)) * (c.temp > 110 ? .45 : 1), sg = c.sp > 0 ? 1 : c.sp < 0 ? -1 : 0;
  if (std::fabs(thr) > .05f) c.sp += c.A * .6 * pwK * DMODE[c.dm].p * thr * dt * (thr * c.sp < 0 ? 2 : 1); else c.sp -= sg * std::min(std::fabs(c.sp), .6 * dt);   // steel on steel: it rolls a long way
  if (brk) c.sp -= sg * std::min(std::fabs(c.sp), 9 * dt); c.sp = std::clamp(c.sp, -12.0, c.V * 1.15 * DMODE[c.dm].v);
  TrkS st{c.rsTr, c.rsS, c.rsDir}; const int steer = mine ? (drvSteer < -.3f ? -1 : drvSteer > .3f ? 1 : 0) : 0; bool ok = true;
  if (c.sp > 0) ok = trkMove(st, c.sp * dt, steer, nullptr, nullptr); else if (c.sp < 0) { TrkS b = st; b.dir = -b.dir; ok = trkMove(b, -c.sp * dt, -steer, nullptr, nullptr); st = b; st.dir = -b.dir; }
  if (!ok) { if (std::fabs(c.sp) > 4) { c.hp -= (float)std::fabs(c.sp) * .6f; c.hurtT = .3f; sound("hit", &c.p, .6f, .6f); } c.sp = 0; }   // the end of the line
  c.rsTr = st.tr; c.rsS = st.s; c.rsDir = st.dir; glm::dvec3 p, tan; trkAt(tracks[c.rsTr], c.rsS, p, tan); c.p = p; c.yaw = yawOf(tan * (double)c.rsDir); c.ground = true; c.vy = 0;
  c.wheel += c.sp * dt / .45; c.pit += (0 - c.pit) * std::min(1.0, dt * 4); c.rol += (0 - c.rol) * std::min(1.0, dt * 4); c.steer = 0; }
}  // namespace blocki
