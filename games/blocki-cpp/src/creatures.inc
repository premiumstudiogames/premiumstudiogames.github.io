// ---- more of the original's dead: the archer (keeps its distance, draws and shoots arrows that fly, drop and stick), the jinn
// (a body black as the dark with two glowing white eyes: it waits far off by a wall or a tree and watches you — stare at it and
// it's gone; come close, hurt it, or let it watch long enough and it comes, and now and then it is suddenly right behind you; the
// day takes it), the climbing piles of the hardest difficulty (they climb on each other over a wall, up to 10 m) — and the
// difficulty itself (how hard they hit, how much they take, how many come)
namespace blocki {
int g_diff = 1;   // settings: 0 easy · 1 normal · 2 hard
float diffHurt() { return g_diff == 0 ? .5f : g_diff == 2 ? 1.6f : 1.f; }
float diffHp() { return g_diff == 0 ? .7f : g_diff == 2 ? 1.5f : 1.f; }
float diffSpawn() { return g_diff == 0 ? .55f : g_diff == 2 ? 1.6f : 1.f; }
// the archer: true when it decided (stand, back off, draw, shoot)
bool Life::archerAI(Mob& m, double dt, const LifeIO& io, double dist, double dy, bool& walk, double& spd, double& want) {
  const MobDef& D = MD[m.kind]; std::uniform_real_distribution<double> R(0, 1);
  if (m.draw > 0) { m.draw -= (float)dt; walk = false; if (m.draw <= 0) { if (dist < 26 && !dead) { arrowShoot(m, io); } m.atk = (float)(1.6 + R(rng_) * 1.2); } return true; }
  if (dist < 1.6 && std::fabs(dy) < 1.7 && m.atk <= 0) { m.atk = 1.2f; hurt(D.dmg * m.zdm, D.n); sound("hitmob", &io.pos, .6f, .9f); return true; }
  if (dist < 7) { walk = true; spd = D.spd; want += PI; } else if (dist < 16) walk = false; else { walk = true; spd = D.run; }
  if (dist < 24 && dist > 3 && m.atk <= 0) { const glm::dvec3 eye = m.p + glm::dvec3(0, 1.5, 0), t = io.eye - eye; const double L = glm::length(t); if (rayBlock(eye, t / L, L) >= L - .3) { m.draw = 1.1f; walk = false; sound("bow", &m.p, .5f, .8f); } }
  return true;
}
void Life::arrowShoot(Mob& m, const LifeIO& io) {
  std::uniform_real_distribution<double> R(-.5, .5); const glm::dvec3 from = m.p + glm::dvec3(0, 1.45, 0), to = io.pos + io.vel * .35 + glm::dvec3(0, 1.2, 0); glm::dvec3 d = to - from; const double dist = glm::length(d);
  d /= dist; d.y += dist * .0105; d.x += R(rng_) * .05; d.z += R(rng_) * .05; d = glm::normalize(d); zArrows_.push_back({from, d * 26.0, 0, false}); sound("bow", &from, .7f, 1.1f);
}
void Life::arrowTick(double dt, const LifeIO& io) {
  for (size_t i = 0; i < zArrows_.size();) { ZArrow& a = zArrows_[i]; a.t += (float)dt;
    if (a.stuck) { if (a.t > 10) { zArrows_.erase(zArrows_.begin() + i); continue; } i++; continue; }
    a.v.y -= 9.8 * .55 * dt; const double step = glm::length(a.v) * dt; const glm::dvec3 dir = a.v / std::max(1e-6, glm::length(a.v));
    const glm::dvec3 chest = io.pos + glm::dvec3(0, 1.0, 0), toP = chest - a.p; const double along = std::clamp(glm::dot(toP, dir), 0.0, step);
    if (glm::length(a.p + dir * along - chest) < .5 && P.mode == Mode::Survival && !dead) { hurt(6, "سهم زومبي"); sound("hitmob", &io.pos, .6f, 1.2f); zArrows_.erase(zArrows_.begin() + i); continue; }
    const double h = rayBlock(a.p, dir, step + .05); if (h < step + .05) { a.p += dir * std::max(0.0, h - .15); a.stuck = true; a.t = 0; sound("bump", &a.p, .3f, 1.6f); i++; continue; }
    if (a.t > 5) { zArrows_.erase(zArrows_.begin() + i); continue; } a.p += dir * step; i++; }
}
// the jinn: true when it decided everything this frame (it stalks, or it's gone)
void Life::jinnWhisper(const Mob& m, bool loud) {
  if (!au_) return; std::uniform_real_distribution<float> U(0, 1); json V = json::array();
  for (int i = 0; i < (loud ? 3 : 2); i++) V.push_back({{"type", "noise"}, {"start", i * .28f}, {"length", .5f + U(rng_) * .6f}, {"volume", loud ? .16f * 3 : .08f * 3}, {"filter", {{"type", "bandpass"}, {"freq", 1800 + U(rng_) * 1600}, {"q", 3}}}, {"gain", {{"attack", .15}, {"decay", .5}, {"sustain", 0}}}});
  V.push_back({{"type", "triangle"}, {"freq", {110 + U(rng_) * 30, 70}}, {"length", 1.2f}, {"volume", loud ? .12f * 3 : .06f * 3}, {"gain", {{"attack", .1}, {"decay", 1}, {"sustain", 0}}}});
  const glm::vec3 rp = relA(m.p + glm::dvec3(0, 1.6, 0)); au_->playDef(json{{"voices", V}}, json{{"volume", 1.2}, {"position", {{"x", rp.x}, {"y", rp.y}, {"z", rp.z}}}, {"minDistance", 2}, {"maxDistance", 40}, {"rolloff", 1}});
}
void Life::jinnPuff(const Mob& m) { std::uniform_real_distribution<double> U(0, 1);
  for (int i = 0; i < 14; i++) { const double a = U(rng_) * 2 * PI, s = .6 + U(rng_) * 1.4; parts_.push_back({m.p + glm::dvec3(std::cos(a) * .3, .4 + U(rng_) * 1.6, std::sin(a) * .3), glm::dvec3(std::cos(a) * s, .3 + U(rng_), std::sin(a) * s), 0, 1.1f, i % 4 ? 0x050505u : 0x151515u, .3f, 2.4f, 1.4f, false, 0}); }
  sound("swing", &m.p, .4f, .5f); }
bool Life::jinnAI(Mob& m, double dt, const LifeIO& io, double& want, bool& walk) {
  std::uniform_real_distribution<double> R(0, 1); const double dist = std::hypot(io.pos.x - m.p.x, io.pos.z - m.p.z);
  if (std::sin(2 * PI * (tod - 0.25)) > .05) { jinnPuff(m); m.hp = 0; return true; }   // daylight: it is gone
  if (m.smT -= (float)dt, m.smT <= 0) { m.smT = .25f; parts_.push_back({m.p + glm::dvec3((R(rng_) - .5) * .35, .2 + R(rng_) * .4, (R(rng_) - .5) * .35), glm::dvec3((R(rng_) - .5) * .2, .25, (R(rng_) - .5) * .2), 0, 1.1f, 0x030303u, .22f, 2, 1, false, 0}); }
  if (m.stk == 0) m.stk = R(rng_) < .85 ? 1 : -1, m.stkWant = (float)(8 + R(rng_) * 16);
  if (m.stk == 1) {   // the stalker: it waits far off beside a wall or a tree and only looks at you
    if (dist < 9 || m.stkT > m.stkWant || m.hp < m.maxHp - .5f) { m.stk = -1; m.st = 3; jinnWhisper(m, true); return false; }   // too close, done waiting, or hurt: now it comes
    const glm::vec3 fw = glm::normalize(glm::vec3(io.fwd.x, 0, io.fwd.z)); const glm::dvec3 to = glm::normalize(glm::dvec3(m.p.x - io.pos.x, 0, m.p.z - io.pos.z)); const double seen = fw.x * to.x + fw.z * to.z;
    if (!m.stkAt || (m.stkMove && seen < .5)) {   // a new place: out of sight, near cover
      double bs = -1e9; glm::dvec3 best(0); bool ok = false;
      for (int k = 0; k < 28; k++) { const double a = R(rng_) * 2 * PI, r = 14 + R(rng_) * 12, x = io.pos.x + std::sin(a) * r, z = io.pos.z + std::cos(a) * r; const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C); if (!W.chunkAt(gx, gz)) continue;
        const double g = W.topSolid(gx, gz) * C; if (std::fabs(g - io.pos.y) > 6 || W.waterAt(gx, W.topSolid(gx, gz), gz)) continue; int cover = 0;
        for (int i = 0; i < 8; i++) { const double aa = i / 8.0 * 2 * PI; for (double hh : {.5, 1.2, 1.8}) if (W.solidCell((int)std::floor((x + std::sin(aa) * .7) / C), (int)std::floor((g + hh) / C), (int)std::floor((z + std::cos(aa) * .7) / C))) { cover++; break; } }
        const glm::dvec3 dd = glm::normalize(glm::dvec3(x - io.pos.x, 0, z - io.pos.z)); const double sc = cover * 3 + ((fw.x * dd.x + fw.z * dd.z) < .3 ? 4 : 0) + R(rng_); if (sc > bs) { bs = sc; best = glm::dvec3(x, g, z); ok = true; } }
      if (ok) { if (m.stkAt) jinnPuff(m); m.p = best; m.vy = 0; m.stkAt = true; m.stkMove = false; m.look = 0; jinnPuff(m); } }
    if (m.stkAt) { m.vy = 0; walk = false; want = std::atan2(-(io.pos.x - m.p.x), -(io.pos.z - m.p.z)); m.yaw = want; m.stkT += (float)dt;
      const glm::dvec3 te = glm::normalize(m.p + glm::dvec3(0, 1.5, 0) - io.eye); const double look = glm::dot(glm::dvec3(io.fwd), te);   // stared at: after a moment it is simply not there any more
      if (look > .985) { m.look += (float)dt; if (m.look > 1.6f && R(rng_) < .6) { m.stkMove = true; m.look = 0; if (R(rng_) < .5) jinnWhisper(m, false); } } else m.look = std::max(0.f, m.look - (float)dt * .5f); }
    return true; }
  // hunting: the blink — gone in a puff, back right behind you
  m.blT -= (float)dt; if (m.blT < -100) m.blT = (float)(4 + R(rng_) * 4);
  if (m.st == 3 && m.blT <= 0 && dist > 5 && dist < 30 && P.mode == Mode::Survival && !inCar()) { m.blT = (float)(7 + R(rng_) * 7); const double a = std::atan2(-io.fwd.x, -io.fwd.z) + (R(rng_) - .5) * 1.1, nx = io.pos.x + std::sin(a) * 2.6, nz = io.pos.z + std::cos(a) * 2.6;
    const int gx = (int)std::floor(nx / C), gz = (int)std::floor(nz / C); if (W.chunkAt(gx, gz)) { const double g = W.topSolid(gx, gz) * C; if (std::fabs(g - io.pos.y) < 2.5) { jinnPuff(m); m.p = glm::dvec3(nx, g, nz); m.vy = 0; m.yaw = std::atan2(-(io.pos.x - nx), -(io.pos.z - nz)); m.atk = std::min(m.atk, .4f); jinnPuff(m); jinnWhisper(m, true); } } }
  return false;
}
// the hardest difficulty: at a wall they pile up and climb on each other (each one a step higher), up to 10 m, then over
bool Life::zClimb(Mob& m, double dt, const LifeIO& io) {
  if (g_diff != 2 || m.kind == MK_CRAWLER || m.kind == MK_ARCHER || m.kind == MK_BOOMER || m.kind == MK_JINN || !isZombie(m.kind)) { m.cl = false; return false; }
  if (m.st != 3 && !m.cl) return false;
  const double fx = -std::sin(m.yaw), fz = -std::cos(m.yaw);
  if (!m.cl) { m.clT -= (float)dt; if (m.clT > 0) return false; m.clT = .4f;
    double ax = m.p.x + fx * .6, az = m.p.z + fz * .6; bool wall = false;
    for (double k : {.6, .95, 1.3, 1.75}) { const double x = m.p.x + fx * k, z = m.p.z + fz * k, g = floorBelow(x, m.p.y + 1.2, z, 3); if (g > m.p.y + 1.25 || mobHits(x, m.p.y + .05, z, .2, 1.3)) { ax = x; az = z; wall = true; break; } }
    if (!wall) return false;
    double top = -1e9; for (double h = m.p.y + 1.25; h <= m.p.y + 10.01; h += C) { const int cx = (int)std::floor(ax / C), cz = (int)std::floor(az / C), cy = (int)std::floor(h / C);
      if (W.solidCell(cx, cy - 1, cz) && !W.solidCell(cx, cy, cz) && !W.solidCell(cx, cy + 5, cz) && !W.solidCell(cx, cy + 8, cz)) { top = cy * C; break; } }
    if (top < -1e8) return false; m.cl = true; m.clX = ax; m.clZ = az; m.clTop = top; m.clFx = fx; m.clFz = fz; m.clBase = m.p.y; m.clT0 = clClock_; }
  if (clClock_ - m.clT0 > 25 || m.hp <= 0) { m.cl = false; return false; }
  int idx = 0; for (const Mob& o : mobs) if (&o != &m && o.cl && std::hypot(o.clX - m.clX, o.clZ - m.clZ) < 2.2 && std::fabs(o.clTop - m.clTop) < .5 && o.clT0 < m.clT0) idx++;
  const double need = m.clTop - m.clBase, myH = m.clBase + idx * 1.35;
  m.yaw = std::atan2(-m.clFx, -m.clFz); m.p.x += (m.clX - m.clFx * .5 - m.p.x) * std::min(1.0, dt * 3) + (idx % 2 ? .12 : -.12) * dt; m.p.z += (m.clZ - m.clFz * .5 - m.p.z) * std::min(1.0, dt * 3);
  if (myH + 1.7 >= m.clTop || idx * 1.35 + 1.7 >= need) { m.p.y = std::min(m.clTop, m.p.y + dt * 2.2);   // high enough: it pulls itself up and over
    if (m.p.y >= m.clTop - .02) { m.p.x = m.clX + m.clFx * .35; m.p.z = m.clZ + m.clFz * .35; m.p.y = m.clTop; m.vy = 0; m.cl = false; return true; } }
  else m.p.y += (myH - m.p.y) * std::min(1.0, dt * 3);   // it climbs onto the one under it and waits for the next
  m.vy = 0; m.ph += (float)dt * 6; return true;
}
}  // namespace blocki
