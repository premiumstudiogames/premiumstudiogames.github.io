// ---- the dragon (the original's «the living dragon»): the three-headed dragon sleeps in the middle of the dragon's land
// (through the Stargate) until it's beaten; or it hatches from its egg anywhere. It wakes, chases, bites, stomps, sweeps its
// tail at you behind it, rears up and burns with one head (all three when it's hurt), and flies circles throwing fireballs.
namespace blocki {
static const float DRG_HP = 900;
static double drgGround(Chunks& W, double x, double z, double fallback) { const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C); return W.chunkAt(gx, gz) ? W.topSolid(gx, gz) * C : fallback; }
Mob* Life::drgMob() { for (auto& m : mobs) if (m.kind == MK_DRAGON && m.hp > 0) return &m; return nullptr; }
void Life::drgSpawn(const glm::dvec3& at, bool awake, bool egg) {
  if (drgMob()) return; spawn(MK_DRAGON, at); Mob& m = mobs.back(); m.p.y = drgGround(W, at.x, at.z, at.y); m.hp = m.maxHp = DRG_HP; m.yaw = std::atan2(-(io_.pos.x - at.x), -(io_.pos.z - at.z));
  drg_ = DrgState(); drg_.st = awake ? 1 : 0; drg_.egg = egg; if (awake) drgRoar(m.p, false);
}
void Life::drgRoar(const glm::dvec3& p, bool soft) { sound("roar", &p, soft ? .5f : 1.f, soft ? 1.3f : 1.f); if (!soft && glm::length(p - io_.pos) < 60) shake_ = std::max(shake_, .5f); }
// the heads' mouths in the world (for fire and bites): necks rise from the shoulders, splayed left, middle, right
glm::dvec3 Life::drgMouth(const Mob& m, int k, glm::dvec3* dir) const {
  const double cy = std::cos(m.yaw), sy = std::sin(m.yaw), side = (k - 1) * 1.4, rear = drg_.rear;
  const glm::dvec3 fw(-sy, 0, -cy), rt(cy, 0, -sy); const double h = 4.4 + rear * 1.6 + drg_.alt;
  const glm::dvec3 p = m.p + fw * (3.6 + drg_.lunge[k] * 1.6 - rear * .6) + rt * side + glm::dvec3(0, h - drg_.pitch[k] * .6, 0);
  if (dir) { glm::dvec3 to = io_.pos + glm::dvec3(0, 1.2, 0) - p; const double L = glm::length(to); *dir = L > .1 && glm::dot(to / L, fw) > .2 ? to / L : glm::normalize(fw + glm::dvec3(0, -.25, 0)); }
  return p;
}
void Life::drgTick(Mob& m, double dt, LifeIO& io) {
  DrgState& D = drg_; std::uniform_real_distribution<double> R(0, 1); const bool sv = P.mode == Mode::Survival;
  const double dx = io.pos.x - m.p.x, dz = io.pos.z - m.p.z, d = std::hypot(dx, dz), want = std::atan2(-dx, -dz), rel = std::remainder(want - m.yaw, 2 * PI);
  D.stT += (float)dt; D.atkCd -= (float)dt; D.flyCd -= (float)dt; m.hurtT = std::max(0.f, m.hurtT - (float)dt);
  double mv = 0; float rearT = 0, wingT = 0, flyT = 0; for (int k = 0; k < 3; k++) { D.jaw[k] = std::max(0.f, D.jaw[k] - (float)dt * 2); D.lunge[k] = 0; }
  auto turnTo = [&](double k) { m.yaw += std::clamp(rel, -k * dt, k * dt); };
  if (m.hp < D.lastHp - .01f && D.st == 0) { D.st = 1; D.stT = 0; drgRoar(m.p, false); }   // hit while asleep: it wakes
  if (m.hp < D.lastHp - .01f && R(rng_) < .12) drgRoar(m.p, true); D.lastHp = m.hp;
  switch (D.st) {
    case 0: for (int k = 0; k < 3; k++) D.pitch[k] += (float)((1 - D.pitch[k]) * dt); if ((d < 38 && sv) || d < 20) { D.st = 1; D.stT = 0; drgRoar(m.p, false); } break;   // asleep
    case 1: rearT = D.stT < 2.4f ? 1.f : 0.f; wingT = D.stT < 2.6f ? 1.f : 0.f; for (int k = 0; k < 3; k++) { D.pitch[k] = std::max(0.f, D.pitch[k] - (float)dt); if (D.stT > .3f && D.stT < 2.4f) D.jaw[k] = 1; } turnTo(.8); if (D.stT > 3) { D.st = 2; D.stT = 0; } break;   // waking
    case 2: turnTo(1.0); mv = d > 11 ? (d > 34 ? 6 : 3.6) * (std::fabs(rel) < .9 ? 1 : .3) : 0;   // the chase
      if (D.atkCd <= 0 && sv && !dead) { const bool behind = std::fabs(rel) > 2.1;
        if (m.hp < DRG_HP * .6f && D.flyCd <= 0 && d < 60) { D.st = 7; D.stT = 0; D.flyCd = 26; D.circ = std::atan2(m.p.z - io.pos.z, m.p.x - io.pos.x); drgRoar(m.p, false); }
        else if (behind && d < 16) { D.st = 5; D.stT = 0; }
        else if (d < 11) { D.st = R(rng_) < .62 ? 3 : 4; D.stT = 0; D.bh = (int)(R(rng_) * 3) % 3; }
        else if (d < 28 && std::fabs(rel) < .7) { D.st = 6; D.stT = 0; D.fh = m.hp < DRG_HP * .45f ? 7 : 1 << ((int)(R(rng_) * 3) % 3); drgRoar(m.p, true); } }
      break;
    case 3: { turnTo(1.4); const int k = D.bh; D.lunge[k] = D.stT > .25f && D.stT < .7f ? 1.f : 0.f; D.jaw[k] = D.stT < .45f ? 1.f : 0.f;   // a bite
      if (D.stT >= .45f && !D.done) { D.done = true; const glm::dvec3 mp = drgMouth(m, k); if (glm::length(mp - (io.pos + glm::dvec3(0, 1, 0))) < 4.4) { hurt(20, "عضة التنين"); io.vel += glm::dvec3(dx, 0, dz) / std::max(1.0, d) * 6.0; } sound("bump", &mp, 1.f, .6f); }
      mv = d > 5 ? 2 : 0; if (D.stT > 1.1f) { D.st = 2; D.stT = 0; D.done = false; D.atkCd = 1 + (float)R(rng_) * 1.2f; } break; }
    case 4: rearT = D.stT < 1 ? 1.f : 0.f; wingT = D.stT < 1.1f ? .7f : 0.f; turnTo(.6);   // a stomp
      if (D.stT >= 1.15f && !D.done) { D.done = true; sound("boom", &m.p, .8f, .4f); shake_ = std::max(shake_, .55f);
        for (int i = 0; i < 36; i++) { const double a = i / 36.0 * 6.283; parts_.push_back({m.p + glm::dvec3(-std::sin(m.yaw) * 5 + std::cos(a) * 2, .3, -std::cos(m.yaw) * 5 + std::sin(a) * 2), glm::dvec3(std::cos(a) * 7, .6, std::sin(a) * 7), 0, 1, 0x6a5a50u, .5f, 2.5f, 2, false}); }
        if (d < 10 && io.pos.y - m.p.y < 2.5) { hurt(18 * (float)(1 - d / 13), "دعسة التنين"); io.vel.y = 7.5; } }
      if (D.stT > 1.8f) { D.st = 2; D.stT = 0; D.done = false; D.atkCd = 1.2f + (float)R(rng_); } break;
    case 5: D.tailSw = (float)(std::sin(std::min(1.f, D.stT / 1.2f) * PI) * (rel > 0 ? 1 : -1));   // the tail sweep
      if (D.stT > .55f && !D.done) { D.done = true; if (std::fabs(rel) > 1.8 && d < 17) { hurt(16, "ذيل التنين"); io.vel.x += std::cos(m.yaw) * 8 * (rel > 0 ? 1 : -1); io.vel.y = std::max(io.vel.y, 5.0); } sound("swing", &m.p, 1.f, .4f); }
      if (D.stT > 1.3f) { D.st = 2; D.stT = 0; D.done = false; D.tailSw = 0; D.atkCd = .9f + (float)R(rng_); } break;
    case 6: rearT = .45f; turnTo(.55); mv = d > 14 ? 1.2 : 0;   // rears up and burns
      for (int k = 0; k < 3; k++) if (D.fh & (1 << k)) { D.jaw[k] = 1;
        if (D.stT > .5f && D.stT < 2.6f) { glm::dvec3 md; const glm::dvec3 mp = drgMouth(m, k, &md);
          for (int i = 0; i < 2; i++) parts_.push_back({mp, md * 16.0 + glm::dvec3((R(rng_) - .5) * 2.5, (R(rng_) - .5) * 2.5, (R(rng_) - .5) * 2.5), 0, .7f, i ? 0xff5a10u : 0xffc040u, .3f, 3, 1.2f, true});
          D.fireT -= (float)dt; if (D.fireT <= 0) { D.fireT = .25f; const glm::dvec3 to = io.pos + glm::dvec3(0, 1, 0) - mp; const double al = glm::dot(to, md), perp = std::sqrt(std::max(0.0, glm::dot(to, to) - al * al));
            if (al > 0 && al < 24 && perp < 1.3 + al * .22) hurt(6, "نار التنين");
            for (double s = 4; s < 24; s += 1.5) { const glm::dvec3 q = mp + md * s; const double g = drgGround(W, q.x, q.z, -1e9); if (q.y <= g + .6) { int nf = 0; for (auto& z : fires_) if (z.small) nf++; if (nf < 14) { fireZone(glm::dvec3(q.x, g, q.z), 1.6f, 4.5f); fires_.back().small = true; } break; } } }
          if (flameSnd_ <= 0) { flameSnd_ = .15f; sound("flame", &mp, .8f, .7f); } } }
      if (D.stT > 2.9f) { D.st = 2; D.stT = 0; D.atkCd = 1.6f + (float)R(rng_) * 1.2f; } break;
    case 7: { wingT = 1; const float T = D.stT; flyT = T < 2 ? T / 2 : T < 12 ? 1.f : std::max(0.f, 1 - (T - 12) / 2.2f); D.alt = flyT * 16; D.circ += dt * .38;   // the flight: circles, fireballs
      const double tx = io.pos.x + std::cos(D.circ) * 24, tz = io.pos.z + std::sin(D.circ) * 24, vx = tx - m.p.x, vz = tz - m.p.z, vl = std::max(1e-3, std::hypot(vx, vz)), sp = T < 2 ? 3 : T < 12 ? std::min(11.0, vl * 1.2) : std::min(6.0, vl);
      m.p.x += vx / vl * sp * dt; m.p.z += vz / vl * sp * dt; m.yaw += std::remainder(std::atan2(-vx, -vz) - m.yaw, 2 * PI) * std::min(1.0, dt * 2);
      D.fbT -= (float)dt; if (T > 2.5f && T < 12 && D.fbT <= 0) { D.fbT = 1.3f; const int k = (int)(R(rng_) * 3) % 3; D.jaw[k] = 1; const glm::dvec3 mp = drgMouth(m, k);
        const glm::dvec3 to(io.pos.x + io.vel.x * .6, io.pos.y, io.pos.z + io.vel.z * .6); glm::dvec3 v = to - mp; const double tt = std::max(.8, glm::length(v) / 22); v /= tt; v.y += 4.9 * tt * .5; D.fb.push_back({mp, v, 0}); sound("flame", &mp, 1.f, .6f); }
      if (T > 14.3f) { D.st = 2; D.stT = 0; D.alt = 0; D.atkCd = 1.5f; sound("boom", &m.p, .7f, .4f); } break; }
  }
  if (mv > 0) { const double nx = m.p.x - std::sin(m.yaw) * mv * dt, nz = m.p.z - std::cos(m.yaw) * mv * dt; const double g = drgGround(W, nx, nz, m.p.y); if (g - m.p.y < 3.2) { m.p.x = nx; m.p.z = nz; } }
  D.walk += (float)(((mv > 0 ? std::min(1.0, mv / 3.6) : 0) - D.walk) * std::min(1.0, dt * 4)); const float prevPh = D.ph; D.ph += (float)(dt * (1.6 + mv * .55) * (D.walk > .05f ? 1 : 0));
  if (D.walk > .3f && std::floor(prevPh / PI) != std::floor(D.ph / PI)) { sound("bump", &m.p, .6f, .4f); if (d < 40) shake_ = std::max(shake_, .12f); }
  D.rear += (float)((rearT - D.rear) * std::min(1.0, dt * (rearT > D.rear ? 2.4 : 4))); D.wing += (float)((wingT - D.wing) * std::min(1.0, dt * 2)); D.flap = D.wing > .5f ? (float)std::sin(SDL_GetTicks() / 1000.0 * (D.alt > 1 ? 3.4 : 2.2)) : D.flap * .9f;
  if (D.st != 7) D.alt = std::max(0.f, D.alt - (float)dt * 8);
  { const double g = drgGround(W, m.p.x, m.p.z, m.p.y); m.p.y += (g - m.p.y) * std::min(1.0, dt * 6); } m.vy = 0; m.kx = m.kz = 0;
  // fireballs in flight
  for (size_t i = 0; i < D.fb.size();) { auto& f = D.fb[i]; f.t += (float)dt; f.v.y -= 9.8 * .5 * dt; f.p += f.v * dt; if (R(rng_) < dt * 40) parts_.push_back({f.p, glm::dvec3(0, .6, 0), 0, .5f, R(rng_) < .5 ? 0xff6a10u : 0xffc040u, .5f, 1.2f, 0, true});
    const double g = drgGround(W, f.p.x, f.p.z, -1e9); const bool hitP = glm::length(io.pos + glm::dvec3(0, 1, 0) - f.p) < 1.4;
    if (hitP || f.p.y <= g + .3 || f.t > 6) { const double gy = g > -1e8 ? g : f.p.y; for (int k = 0; k < 26; k++) parts_.push_back({glm::dvec3(f.p.x, gy + .4, f.p.z), glm::dvec3((R(rng_) - .5) * 7, 2 + R(rng_) * 4, (R(rng_) - .5) * 7), 0, .8f, k % 3 ? 0xff6a10u : 0xffd060u, .5f, 2, 1.5f, true});
      fireZone(glm::dvec3(f.p.x, gy, f.p.z), 2.6f, 5); const double pd = std::hypot(io.pos.x - f.p.x, io.pos.z - f.p.z); if (pd < 3.6 && std::fabs(io.pos.y - gy) < 3) hurt(16 * (float)(1 - pd / 4.5), "نار التنين");
      sound("boom", &f.p, .7f, .8f); D.fb.erase(D.fb.begin() + i); } else i++; }
  // the body is solid: you are pushed out of it
  if (!inCar() && !inTrain()) { const glm::dvec3 c = m.p + glm::dvec3(0, D.alt, 0); const double hx = io.pos.x - c.x, hz = io.pos.z - c.z, hd = std::hypot(hx, hz), rr = 3.2;
    if (hd < rr && io.pos.y < c.y + 4 && io.pos.y + 1.8 > c.y) { const double k = (rr - hd) / std::max(.01, hd); exitTo_ = glm::dvec3(io.pos.x + hx * k, io.pos.y, io.pos.z + hz * k); exitAsk_ = true; } }
}
// the egg: 2 m, glows, shakes and cracks, then bursts and the dragon climbs out (24 s)
void Life::eggTick(double dt) {
  std::uniform_real_distribution<double> R(0, 1);
  for (size_t i = 0; i < eggs_.size();) { auto& E = eggs_[i]; E.t += (float)dt; const int s = E.t < 8 ? 0 : E.t < 15 ? 1 : E.t < 21 ? 2 : 3; const uint32_t gc = E.v == 1 ? 0xc040ffu : E.v == 2 ? 0xffc030u : 0xff6a10u;
    if (R(rng_) < dt * (2 + s * 6)) { const double a = R(rng_) * 6.283; parts_.push_back({E.p + glm::dvec3(std::cos(a) * .7, .6 + R(rng_) * 1.3, std::sin(a) * .7), glm::dvec3(std::cos(a) * .6, 1 + s * .5, std::sin(a) * .6), 0, .6f, gc, .12f + s * .05f, 1.5f, 0, true}); }
    if (s >= 2 && R(rng_) < dt * 2.5) sound("break", &E.p, .3f, 2.f);
    if (E.t >= 24) { for (int k = 0; k < 60; k++) { const double a = R(rng_) * 6.283, sp = 2 + R(rng_) * 6; parts_.push_back({E.p + glm::dvec3(0, 1 + R(rng_), 0), glm::dvec3(std::cos(a) * sp, 2 + R(rng_) * 6, std::sin(a) * sp), 0, 1.1f, k % 3 ? gc : 0x2a1418u, .2f, 1.5f, 1.2f, k % 3 != 0}); }
      const glm::dvec3 at = E.p; eggs_.erase(eggs_.begin() + i); drgSpawn(at, true, true); P.say("فقست البيضة… التنين ذو الرؤوس الثلاثة!"); continue; }
    i++; }
}
bool Life::eggUse(const LifeIO& io) {
  if (!eggs_.empty()) { P.say("فيه بيضة تفقس الحين"); return true; } if (drgMob()) { P.say("فيه تنين صاحي"); return true; }
  const double x = io.pos.x - std::sin(io.yaw) * 14, z = io.pos.z - std::cos(io.yaw) * 14; if (!W.chunkAt((int)std::floor(x / C), (int)std::floor(z / C))) { P.say("ما فيه مكان كافي"); return true; }
  const double r = std::uniform_real_distribution<double>(0, 1)(rng_); Egg E; E.p = glm::dvec3(x, drgGround(W, x, z, io.pos.y), z); E.v = r < .05 ? 2 : r < .2 ? 1 : 0; eggs_.push_back(E);
  static const char* VN[3] = {"النسخة الأساسية", "نسخة نادرة", "نسخة أسطورية"}; P.say(std::string("بيضة التنين · ") + VN[E.v] + " · بدأت تفقس… ابتعد"); return true;
}
void Life::drgKilled(Mob& m) {
  const glm::dvec3 l = m.p + glm::dvec3(-std::sin(m.yaw) * 4, 1, -std::cos(m.yaw) * 4);
  P.dropAt(88, 10, l); P.dropAt(699, 16, l); P.dropAt(67, 12, l); P.dropAt(700, 1, l); stat("dragon");
  if (!drg_.egg && W.world().cfg().genv == G_DRAGON) drgDead_ = true;
  drgRoar(m.p, false); P.say("هزمت التنين ذو الرؤوس الثلاثة!"); sound("trophy", nullptr, .8f, .8f);
  for (int k = 0; k < 120; k++) { const double a = k * .37, sp = 2 + (k % 7); parts_.push_back({m.p + glm::dvec3(0, 2.5, 0), glm::dvec3(std::cos(a) * sp, 2 + (k % 5), std::sin(a) * sp), 0, 1.4f, k % 3 ? 0x3a0a08u : 0xff7a30u, .35f, 1.5f, 1, k % 3 != 0}); }
}
void Life::drgDraw(CpuPart& cp, const Mob& m) {
  const DrgState& D = drg_; const float hk = m.hurtT > 0 ? 1.f : 0.f, t = (float)SDL_GetTicks() / 1000.f;
  const glm::mat4 M = glm::translate(glm::mat4(1), relA(m.p + glm::dvec3(0, D.alt, 0))) * glm::rotate(glm::mat4(1), (float)m.yaw, glm::vec3(0, 1, 0));
  auto B = [&](glm::vec3 c, glm::vec3 s, uint32_t col, const glm::mat4& L = glm::mat4(1)) { cbox(cp, c, s, col, M * L, hk); };
  auto G = [&](glm::vec3 c, glm::vec3 s, uint32_t col, const glm::mat4& L = glm::mat4(1)) { const size_t v0 = cp.v.size(); cbox(cp, c, s, col, M * L); for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; };
  const uint32_t SC = 0x3a1014, SC2 = 0x24080a, BL = 0x6a2a1a, HORN = 0xd8c8a0;
  // the body rears up from the hips
  const glm::mat4 Body = glm::translate(glm::mat4(1), glm::vec3(0, 2.2f, 1.2f)) * glm::rotate(glm::mat4(1), D.rear * .55f, glm::vec3(1, 0, 0)) * glm::translate(glm::mat4(1), glm::vec3(0, -2.2f, -1.2f));
  B({0, 2.4f, 0}, {3.2f, 2.4f, 6.4f}, SC, Body); B({0, 1.4f, -.2f}, {2.6f, .6f, 5.4f}, BL, Body);
  for (int i = 0; i < 6; i++) B({0, 3.75f, -2.5f + i * 1.0f}, {.3f, .5f, .5f}, HORN, Body);
  // legs: walk in pairs
  for (int i = 0; i < 4; i++) { const float sx = i & 1 ? 1.4f : -1.4f, sz = i < 2 ? -2.2f : 2.0f, a = std::sin(D.ph + (i == 0 || i == 3 ? 0 : 3.14f)) * .45f * D.walk;
    const glm::mat4 L = (i < 2 ? Body : glm::mat4(1)) * glm::translate(glm::mat4(1), glm::vec3(sx, 1.6f, sz)) * glm::rotate(glm::mat4(1), a - (i < 2 ? D.rear * .5f : 0), glm::vec3(1, 0, 0));
    B({0, -.8f, 0}, {.8f, 1.8f, .9f}, SC2, L); B({0, -1.65f, -.25f}, {1.f, .3f, 1.3f}, SC2, L); }
  // the tail: segments that swing (and sweep)
  { glm::mat4 T = glm::translate(glm::mat4(1), glm::vec3(0, 2.3f, 3.1f)); for (int i = 0; i < 7; i++) { const float sw = std::sin(t * 1.3f - i * .6f) * .12f + D.tailSw * .32f; T = T * glm::rotate(glm::mat4(1), sw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), .08f, glm::vec3(1, 0, 0));
      const float w = 1.6f - i * .2f; B({0, 0, .7f}, {w, w * .8f, 1.5f}, i % 2 ? SC : SC2, T); B({0, w * .45f, .7f}, {.2f, .3f, .3f}, HORN, T); T = T * glm::translate(glm::mat4(1), glm::vec3(0, 0, 1.4f)); } }
  // wings: fold on the back, spread and flap
  for (int s = -1; s <= 1; s += 2) { const float open = .2f + D.wing * .8f, flap = D.flap * .5f * D.wing;
    const glm::mat4 W1 = Body * glm::translate(glm::mat4(1), glm::vec3(s * 1.5f, 3.5f, -.8f)) * glm::rotate(glm::mat4(1), -s * (1 - D.wing) * 1.25f, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), s * (.15f + D.wing * .35f + flap), glm::vec3(0, 0, 1));   // folded back along the body, or spread
    B({s * 2.2f, 0, 0}, {4.4f, .25f, .35f}, SC2, W1); B({s * 2.2f, 0, 1.6f}, {4.2f, .08f, 3.0f}, 0x5a1a20, W1);
    const glm::mat4 W2 = W1 * glm::translate(glm::mat4(1), glm::vec3(s * 4.4f, 0, 0)) * glm::rotate(glm::mat4(1), -s * (1 - D.wing) * .9f, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), s * (-.3f + open * .3f + flap * .6f), glm::vec3(0, 0, 1));
    B({s * 1.8f, 0, 0}, {3.6f, .2f, .3f}, SC2, W2); B({s * 1.8f, 0, 1.2f}, {3.4f, .07f, 2.4f}, 0x5a1a20, W2); }
  // three necks and heads, each looking at you when awake; jaws open
  for (int k = 0; k < 3; k++) { const float side = (k - 1) * 1.4f; glm::mat4 N = Body * glm::translate(glm::mat4(1), glm::vec3(side * .5f, 3.2f, -2.8f)) * glm::rotate(glm::mat4(1), (k - 1) * .25f, glm::vec3(0, 1, 0));
    const float lift = .9f - D.pitch[k] * 1.1f, lunge = D.lunge[k] * .4f;
    for (int i = 0; i < 4; i++) { N = N * glm::rotate(glm::mat4(1), (i == 0 ? lift : -.12f) - (i == 3 ? lunge : 0), glm::vec3(1, 0, 0)); B({0, 0, -.45f}, {.9f - i * .08f, .9f - i * .08f, 1.f}, i % 2 ? SC : SC2, N); B({0, .5f, -.45f}, {.15f, .25f, .25f}, HORN, N); N = N * glm::translate(glm::mat4(1), glm::vec3(0, 0, -.9f)); }
    N = N * glm::rotate(glm::mat4(1), -(lift - .36f) * .9f - .15f, glm::vec3(1, 0, 0));
    B({0, .1f, -.7f}, {1.0f, .7f, 1.6f}, SC, N); B({-.35f, .55f, -.1f}, {.15f, .5f, .15f}, HORN, N * glm::rotate(glm::mat4(1), .5f, glm::vec3(1, 0, 0))); B({.35f, .55f, -.1f}, {.15f, .5f, .15f}, HORN, N * glm::rotate(glm::mat4(1), .5f, glm::vec3(1, 0, 0)));
    const bool awake = D.st != 0; if (awake) { G({-.38f, .3f, -1.1f}, {.14f, .12f, .14f}, 0xffd020, N); G({.38f, .3f, -1.1f}, {.14f, .12f, .14f}, 0xffd020, N); } else { B({-.38f, .3f, -1.1f}, {.14f, .04f, .14f}, 0x1a0404, N); B({.38f, .3f, -1.1f}, {.14f, .04f, .14f}, 0x1a0404, N); }
    const glm::mat4 J = N * glm::translate(glm::mat4(1), glm::vec3(0, -.2f, -.1f)) * glm::rotate(glm::mat4(1), D.jaw[k] * .55f, glm::vec3(1, 0, 0)); B({0, -.1f, -.65f}, {.85f, .25f, 1.4f}, SC2, J);
    if (D.jaw[k] > .3f) G({0, -.05f, -.9f}, {.5f, .1f, .8f}, 0xff5a10, N); }
}
void Life::drgHud(ImDrawList* dl, const ImVec2& S, float K) {
  Mob* m = drgMob(); if (!m || drg_.st == 0 || glm::length(m->p - io_.pos) > 150) return; ImFont* bf = bodyFont(); const float W = std::min(560 * K, S.x * .7f), x0 = S.x / 2 - W / 2, y = 14 * K;
  const std::string n = pge::visualText("التنين ذو الرؤوس الثلاثة"); const ImVec2 ts = bf->CalcTextSizeA(15 * K, FLT_MAX, 0, n.c_str()); dl->AddText(bf, 15 * K, {S.x / 2 - ts.x / 2, y}, IM_COL32(255, 200, 180, 255), n.c_str());
  dl->AddRectFilled({x0, y + 22 * K}, {x0 + W, y + 34 * K}, IM_COL32(26, 6, 6, 230)); dl->AddRectFilled({x0, y + 22 * K}, {x0 + W * std::max(0.f, m->hp / DRG_HP), y + 34 * K}, IM_COL32(200, 30, 20, 255)); dl->AddRect({x0, y + 22 * K}, {x0 + W, y + 34 * K}, IM_COL32(0, 0, 0, 255), 0, 0, 2 * K);
}
void Life::drgDrawEggs(CpuPart& cp) {
  for (auto& E : eggs_) { const int s = E.t < 8 ? 0 : E.t < 15 ? 1 : E.t < 21 ? 2 : 3; const float wob = (float)(s * .035), t = E.t; const uint32_t gc = E.v == 1 ? 0xc040ff : E.v == 2 ? 0xffc030 : 0xff6a10;
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(E.p)) * glm::rotate(glm::mat4(1), std::sin(t * 11) * wob, glm::vec3(1, 0, 0)) * glm::rotate(glm::mat4(1), std::cos(t * 9.3f) * wob, glm::vec3(0, 0, 1));
    cbox(cp, {0, .2f, 0}, {1.4f, .4f, 1.4f}, 0x4a3c42, M); cbox(cp, {0, 1.1f, 0}, {1.3f, 1.4f, 1.3f}, 0x2a1418, M); cbox(cp, {0, 1.9f, 0}, {.9f, .4f, .9f}, 0x2a1418, M);
    const size_t v0 = cp.v.size(); for (int i = 0; i < 3 + s * 2; i++) cbox(cp, {std::sin(i * 2.1f) * .66f, .6f + (i % 4) * .35f, std::cos(i * 2.1f) * .66f}, {.08f, .25f + s * .05f, .08f}, gc, M); for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; }
}
}  // namespace blocki
