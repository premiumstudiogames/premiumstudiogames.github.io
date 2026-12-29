// ---- the arsenal's other weapons (the original's 00.01.16 «THE ARSENAL»): melee swings, thrown grenades (frag, beancan,
// bees, flashbang, molotov, snowball), flamethrowers, water guns, bows and crossbows (draw the string with the right
// button), spearguns, paintball and snowball guns; fire on the ground, burning creatures, a homing launcher's lock
namespace blocki {
// what an arrow / a handmade shell changes (the original's AMOD)
struct AmMod { int m; float dmg, spd; bool fire; };
static const AmMod AMODS[] = {{778, .8f, 1.5f, false}, {779, .9f, 1.f, true}, {780, 1.15f, .9f, false}};
static const AmMod* amodOf(int m) { for (auto& a : AMODS) if (a.m == m) return &a; return nullptr; }
static int ammoOf(const WeaponDef* wd, int loaded) { return wd->nAmmo ? wd->ammo[std::clamp(loaded, 0, wd->nAmmo - 1)] : 0; }

void Life::fireZone(const glm::dvec3& p, float r, float life) { if (fires_.size() > 60) fires_.erase(fires_.begin()); fires_.push_back({p, r, 0, life}); }
void Life::launch(char kind, const WeaponDef* wd, const glm::dvec3& o, const glm::dvec3& v, int ammo, float pow) {
  Proj q; q.kind = kind; q.wd = wd; q.p = o; q.v = v; q.ammo = ammo; q.pow = pow; q.v0 = (float)glm::length(v);
  if (kind == 't') { q.ex = wd->ex; q.fuse = (wd->ex == -4 || wd->ex == -5) ? 0 : (wd->fuse > 0 ? wd->fuse : 3); }
  if (kind == 'p') { static const uint32_t PC[5] = {0x2f6be0, 0xe86aa0, 0x3d8f3a, 0xe2b52a, 0xe0782a}; q.col = PC[std::uniform_int_distribution<int>(0, 4)(rng_)]; }
  if (projs_.size() > 300) projs_.erase(projs_.begin()); projs_.push_back(q);
}
// a thrown thing goes off: the blast, the bees, the flash, the fire
void Life::detonate(Proj& q, const glm::dvec3& p) {
  std::uniform_real_distribution<float> U(0, 1);
  if (q.ex >= 0) { if (q.wd && q.wd->dud > 0 && !q.reIgn && U(rng_) < q.wd->dud) { P.say("القنبلة فشلت…"); sound("fuse", &p, .5f, 1.3f);
      if (U(rng_) < .5f) { Proj n = q; n.p = p; n.v = glm::dvec3(0); n.t = 0; n.fuse = 2; n.reIgn = true; n.rest = true; projs_.push_back(n); } return; }
    explode(p, q.ex, true); return; }
  if (q.ex == -4) {   // molotov: the bottle breaks, the fire spreads
    sound("break", &p, .9f, 1.6f); sound("flame", &p, .8f, .8f); std::uniform_real_distribution<double> A(0, 6.283);
    for (int k = 0; k < 5; k++) { const double a = A(rng_), r = k ? 1.2 + U(rng_) * 1.2 : 0; fireZone(p + glm::dvec3(std::cos(a) * r, 0, std::sin(a) * r), 1.6f, 9 + U(rng_) * 3); }
    for (auto& m : mobs) if (glm::length(m.p - p) < 2.6) m.burn = std::max(m.burn, 6.f);
    if (glm::length(io_.pos - p) < 2.4) hurt(8, "المولوتوف"); return; }
  if (q.ex == -2) { bees_.push_back({p + glm::dvec3(0, .4, 0), 0, 9}); sound("bees", &p, .8f); return; }
  if (q.ex == -3) {   // flashbang: white if you look its way and nothing is between; creatures near stand dazed
    sound("boom", &p, .7f, 2.2f); const glm::dvec3 eye = io_.eye; const double dd = glm::length(p - eye);
    if (dd < 26) { const glm::dvec3 dir = (p - eye) / std::max(.01, dd); const double facing = std::max(0.0, glm::dot(dir, glm::dvec3(io_.fwd)));
      if (rayBlock(eye, dir, dd) > dd - .4) flashW_ = std::max(flashW_, (float)(std::max(.25, facing) * (1 - dd / 26) * 1.4)); }
    for (auto& m : mobs) { const double d2 = glm::length(m.p - p); if (d2 < 12) { m.stun = (float)(3.5 * (1 - d2 / 12) + 1); if (!MD[m.kind].hostile) { m.st = 2; m.t = 5; } } }
    return; }
}
// melee: the blow lands a moment after the click
void Life::meleeLand(const WeaponDef* wd) {
  const glm::dvec3 o = io_.eye, f(io_.fwd); double tm = 0; const int mi = hitMob(o, f, wd->range, tm); const double tb = rayBlock(o, f, wd->range);
  const bool blunt = wd->flags & 1;
  if (mi >= 0 && tm <= tb) { Mob& m = mobs[mi]; m.hp -= wd->dmg / 4 * (1 + .1f * lvMul(0)); m.hurtT = .3f; m.kx += f.x * (blunt ? 6 : 3); m.kz += f.z * (blunt ? 6 : 3); m.vy = std::max(m.vy, blunt ? 4.0 : 2.0);
    if (!MD[m.kind].hostile) { m.st = 2; m.t = 5; } impacts_.push_back({o + f * tm, .25f, true}); sound("hitmob", &m.p, .8f, blunt ? .7f : 1.2f); hitT_ = .15f; if (m.hp <= 0) kill(m); return; }
  if (tb <= wd->range) { impacts_.push_back({o + f * (tb - .02), .3f, false}); sound(blunt ? "bump" : "punch", nullptr, .6f, blunt ? .8f : 1.6f); }
}
// the special weapons' shot (false: an ordinary gun, fire() goes on)
bool Life::fireSpecial(const LifeIO& io, const WeaponDef* wd, GunState& g) {
  const char fx = wd->fx; std::uniform_real_distribution<double> R(0, 1);
  const glm::dvec3 o = io.eye; const glm::dvec3 f(io.fwd); const glm::dvec3 up(0, 1, 0), rt = glm::normalize(glm::cross(f, up)), u2 = glm::cross(rt, f);
  auto spreadDir = [&](double sp) { const double a = R(rng_) * 2 * PI, r = std::sqrt(R(rng_)) * sp; return glm::normalize(f + rt * (std::cos(a) * r) + u2 * (std::sin(a) * r)); };
  if (fx == 'm') { if (swingT_ <= 0 && cd_ <= 0) { cd_ = 60.f / std::max(1.f, wd->rpm); swing0_ = swingT_ = std::clamp(60.f / std::max(1.f, wd->rpm) * .7f, .32f, .8f); swingHit_ = false; sound("swing", nullptr, .5f, (wd->flags & 1) ? .8f : 1.1f); P.swing = 1; } return true; }
  if (fx == 't') { if (throwT_ <= 0 && cd_ <= 0) { if (P.mode == Mode::Survival && P.inv.count(wd->m) <= 0) return true; cd_ = .9f; throwT_ = .45f; throwSoft_ = adsHeld_; throwW_ = wd; sound("swing", nullptr, .4f, 1.3f); } return true; }
  if (fx == '0') {   // a gun: the misfire of a handmade pistol, the minigun's spin
    if (wd->misfire > 0 && g.mag > 0 && R(rng_) < wd->misfire) { cd_ = .35f; trig_ = false; sound("click", nullptr, .6f, .7f); flashT_ = .02f; return true; }
    if ((wd->flags & 16) && spin_ < 1) return true;
    return false; }
  if (g.mag <= 0) { sound("click"); cd_ = .25f; trig_ = false; startReload(); return true; }
  if (fx == 'f') {   // flames: a burning jet; creatures in it catch fire, the ground burns now and then
    g.mag--; cd_ = 60.f / std::max(1.f, wd->rpm); const double rng = wd->range; const bool mil = wd->range > 10; flashT_ = .04f;
    for (int k = 0; k < 3; k++) { const glm::dvec3 d = spreadDir(.07); const double sp = rng * (1.1 + R(rng_) * .4); parts_.push_back({o + f * .5 - u2 * .2 + d * .1, d * sp + glm::dvec3(0, .6, 0), 0, (float)(.55 + R(rng_) * .25), k ? 0xff8a2au : 0xffd070u, .08f, 7, 1.6f, true}); }
    for (auto& m : mobs) { glm::dvec3 to = m.p + glm::dvec3(0, .8, 0) - o; const double dist = glm::length(to); if (dist > rng || dist < .2) continue; to /= dist; if (glm::dot(to, f) < .93) continue; if (rayBlock(o, to, dist) < dist - .3) continue;
      m.burn = std::max(m.burn, mil ? 6.f : 4.f); if (R(rng_) < .35) { m.hp -= wd->dmg * (float)(1 - dist / rng * .5); m.hurtT = .2f; if (m.hp <= 0) kill(m); } }
    { const double tb = rayBlock(o, f, rng); int nf = 0; for (auto& z : fires_) if (z.small) nf++; if (tb < rng && R(rng_) < .12 && nf < 16) { fireZone(o + f * (tb - .05), 1.3f, 5); fires_.back().small = true; } }
    if (flameSnd_ <= 0) { flameSnd_ = .12f; sound("flame", nullptr, .5f, mil ? .8f : 1.f); } return true; }
  if (fx == 'w') {   // water: pushes, puts out fire and burning creatures
    g.mag--; cd_ = 60.f / std::max(1.f, wd->rpm); const double sp = wd->range * 1.3;
    for (int k = 0; k < 2; k++) { const glm::dvec3 d = spreadDir(.012); parts_.push_back({o + f * .4 - u2 * .2, d * sp + glm::dvec3(0, .4, 0), 0, 1.1f, 0x8ac8f0u, .03f, 0, 0, false, 9.8f}); }
    double tm = 0; const int mi = hitMob(o, f, wd->range, tm); const double tb = rayBlock(o, f, wd->range);
    if (mi >= 0 && tm < tb) { Mob& m = mobs[mi]; m.burn = 0; m.kx += f.x * .6; m.kz += f.z * .6; }
    const glm::dvec3 hp = o + f * std::min(tb, (double)wd->range); for (auto& z : fires_) if (glm::length(z.p - hp) < z.r + .8) z.life = std::min(z.life, z.t + .3f);
    if (flameSnd_ <= 0) { flameSnd_ = .09f; sound("splash", nullptr, .2f, 2.f); } return true; }
  // arrows, spears, paintballs, snowballs: real things in flight, with drop
  float pow = 1; const bool bow = fx == 'a' && !(wd->flags & 2);
  if (bow) { if (draw_ < .85f) { P.say("اسحب الوتر أول: اضغط يمين الفأرة واثبت"); trig_ = false; return true; } pow = draw_; }
  const int am = ammoOf(wd, g.loaded); const AmMod* mod = amodOf(am);
  g.mag--; cd_ = 60.f / std::max(1.f, wd->rpm); const double sp = ads_ > .6f ? wd->ads : wd->spread * (io.moving ? 1.6 : 1);
  const double v0 = (wd->mv > 0 ? wd->mv : 60) * (mod ? mod->spd : 1) * (bow ? (.55 + .45 * pow) : 1);
  const char kind = fx == 'a' ? 'a' : fx == 's' ? 's' : fx == 'p' ? 'p' : 'n';
  launch(kind, wd, o + f * .25 + glm::dvec3(0, -.03, 0), spreadDir(sp) * v0, am, pow);
  kick_ += wd->recoil * (ads_ > .6f ? .62f : 1.f); draw_ = 0;
  sound(kind == 'a' || kind == 's' ? ((wd->flags & 2) || kind == 's' ? "xbow" : "bow") : "gun_T", nullptr, .7f, kind == 'n' ? .7f : 1.f);
  if (g.mag <= 0 && (kind == 'a' || kind == 's')) startReload();
  return true;
}
void Life::arsenalTick(double dt, LifeIO& io) {
  std::uniform_real_distribution<double> R(0, 1); const WeaponDef* wd = weapon(); const bool sv = P.mode == Mode::Survival;
  flameSnd_ = std::max(0.f, flameSnd_ - (float)dt); flashW_ = std::max(0.f, flashW_ - (float)dt / 3.5f);
  // the melee swing and the throw
  if (swingT_ > 0) { const float was = 1 - swingT_ / swing0_; swingT_ -= (float)dt; const float p = 1 - std::max(0.f, swingT_) / swing0_; if (!swingHit_ && was < .42f && p >= .42f && wd && wd->fx == 'm') { swingHit_ = true; meleeLand(wd); } }
  if (throwT_ > 0) { const float was = throwT_; throwT_ -= (float)dt;
    if (was > .45f * .55f && throwT_ <= .45f * .55f && throwW_ && wd == throwW_) { const bool soft = throwSoft_; const glm::dvec3 f(io.fwd), rt = glm::normalize(glm::cross(f, glm::dvec3(0, 1, 0)));
      const glm::dvec3 v = f * (soft ? 7.0 : 16.0) + glm::dvec3(0, soft ? 2.5 : 2.2, 0) + glm::dvec3(io.vel.x, 0, io.vel.z) * .5;
      launch('t', wd, io.eye + rt * .15 - glm::dvec3(0, .08, 0), v, wd->m, 1); stat("throws"); if (sv) P.inv.take(wd->m, 1); } }
  // the bow's string, the minigun's barrels, the homing launcher's lock
  { const bool want = wd && wd->fx == 'a' && !(wd->flags & 2) && adsHeld_ && reload_ <= 0 && guns_[wd->m].mag > 0; const float was = draw_;
    draw_ = std::clamp(draw_ + (want ? (float)dt / .55f : -(float)dt * 4), 0.f, 1.f); if (want && was == 0) sound("creak", nullptr, .3f); }
  spin_ = (wd && (wd->flags & 16) && trig_) ? std::min(1.5f, spin_ + (float)dt / .6f) : std::max(0.f, spin_ - (float)dt);
  barrelA_ = std::fmod(barrelA_ + std::min(1.f, spin_) * (float)dt * 38.f, 6.2832f);   // the minigun's barrels: up to ~6 turns a second
  if (wd && (wd->flags & 4) && ads_ > .8f) { const glm::dvec3 o = io.eye, f(io.fwd); int best = -1; double bd = .985;
    for (size_t i = 0; i < mobs.size(); i++) { const Mob& m = mobs[i]; if (m.hp <= 0 || m.kind == MK_ALLY) continue; glm::dvec3 to = m.p + glm::dvec3(0, .9, 0) - o; const double dist = glm::length(to); if (dist > 220) continue; const double c = glm::dot(to / dist, f); if (c > bd) { bd = c; best = (int)i; } }
    if (best >= 0 && best == lockOn_) { const float was = lockT_; lockT_ += (float)dt; if (lockT_ < 1 && std::fmod(lockT_, .2f) < std::fmod(was, .2f)) sound("click", nullptr, .3f, 2.4f); if (was < 1 && lockT_ >= 1) { sound("trophy", nullptr, .3f, 1.6f); P.say("قفل على الهدف"); } }
    else { lockOn_ = best; lockT_ = 0; } }
  else { lockOn_ = -1; lockT_ = 0; }
  // things in flight
  for (size_t i = 0; i < projs_.size();) { Proj& q = projs_[i]; q.t += (float)dt; bool gone = false;
    if (q.stuck > 0) { if (q.t > q.stuck) gone = true; if (gone) projs_.erase(projs_.begin() + i); else i++; continue; }
    const bool thrown = q.kind == 't', wat = W.waterAt((int)std::floor(q.p.x / C), (int)std::floor(q.p.y / C), (int)std::floor(q.p.z / C));
    if (!q.rest) { q.v.y -= (q.kind == 's' && wat ? 1.5 : 9.8) * dt; if (wat) q.v *= std::max(0.0, 1 - dt * (q.kind == 's' ? .3 : 2.5)); }
    const double step = glm::length(q.v) * dt;
    if (step > 1e-5 && !q.rest) { const glm::dvec3 d = q.v / glm::length(q.v); double tm = 0; const int mi = hitMob(q.p, d, step + .02, tm); glm::ivec3 cell; const double tb = rayBlock(q.p, d, step + .02, &cell);
      if (mi >= 0 && tm <= tb && (!thrown || q.ex == -4 || q.ex == -5)) { Mob& m = mobs[mi]; const glm::dvec3 pt = q.p + d * tm; const AmMod* mod = amodOf(q.ammo);
        if (q.kind == 'p') { m.hp -= .1f; m.hurtT = .2f; parts_.push_back({pt, glm::dvec3(0), 0, .4f, q.col, .12f, 1.6f, 0, false}); }
        else if (q.kind == 'n' || q.ex == -5) { m.hp -= (q.wd ? std::max(.5f, q.wd->dmg) : 2) / 2; m.hurtT = .2f; m.kx += d.x * 5; m.kz += d.z * 5; for (int k = 0; k < 8; k++) parts_.push_back({pt, glm::dvec3(d.x + (R(rng_) - .5) * 3, 1 + R(rng_) * 2, d.z + (R(rng_) - .5) * 3), 0, .6f, 0xf2f6fau, .03f, 0, 0, false, 9.8f}); sound("splash", &pt, .3f, 2.f); }
        else if (q.ex == -4) { detonate(q, pt); }
        else { const double spr = glm::length(q.v) / std::max(1.0, (double)q.v0); const float dmg = (q.wd ? q.wd->dmg : 20) * (mod ? mod->dmg : 1) * q.pow * (float)std::max(.55, spr);
          m.hp -= dmg / 4 * (1 + .1f * lvMul(0)); m.hurtT = .3f; m.kx += d.x * 2; m.kz += d.z * 2; if (!MD[m.kind].hostile) { m.st = 2; m.t = 5; } if (mod && mod->fire) m.burn = std::max(m.burn, 4.f);
          impacts_.push_back({pt, .25f, true}); sound("hitmob", &pt, .6f); hitT_ = .15f; if (sv && q.ammo && R(rng_) < .5) P.dropAt(q.ammo, 1, m.p + glm::dvec3(0, .3, 0)); }
        if (m.hp <= 0) kill(m); gone = true; }
      else if (tb <= step + .02) { const glm::dvec3 hp = q.p + d * std::max(0.0, tb - .01);
        if (thrown && q.ex != -4 && q.ex != -5) {   // it bounces: the face it hit is where it came from
          glm::dvec3 n(0); const glm::dvec3 lo(cell.x * C, cell.y * C, cell.z * C), hi = lo + glm::dvec3(C);
          if (q.p.y >= hi.y - 1e-3) n = {0, 1, 0}; else if (q.p.y <= lo.y + 1e-3) n = {0, -1, 0}; else if (q.p.x <= lo.x + 1e-3) n = {-1, 0, 0}; else if (q.p.x >= hi.x - 1e-3) n = {1, 0, 0}; else if (q.p.z <= lo.z + 1e-3) n = {0, 0, -1}; else n = {0, 0, 1};
          const double vn = glm::dot(q.v, n); q.v = (q.v - n * (1.45 * vn)) * .55; q.p = hp + n * .04; if (std::fabs(vn) > 2) sound("place", &q.p, .3f, 1.8f); if (glm::length(q.v) < .6 && n.y > .5) { q.rest = true; q.v = glm::dvec3(0); } }
        else if (q.ex == -4) { detonate(q, hp); gone = true; }
        else if (q.kind == 'n' || q.ex == -5) { for (int k = 0; k < 10; k++) parts_.push_back({hp, glm::dvec3((R(rng_) - .5) * 3, R(rng_) * 2, (R(rng_) - .5) * 3), 0, .7f, 0xf2f6fau, .03f, 0, 0, false, 9.8f}); stains_.push_back({hp, 0, 25, 0xf2f6fau, .12f}); sound("splash", &hp, .3f, 2.f); gone = true; }
        else if (q.kind == 'p') { stains_.push_back({hp, 0, 90, q.col, .07f + (float)R(rng_) * .05f}); sound("splash", &hp, .2f, 2.4f); gone = true; }
        else { impacts_.push_back({hp, .3f, false}); sound("place", &hp, .5f, q.kind == 's' ? .9f : 1.5f); const AmMod* mod = amodOf(q.ammo); if (mod && mod->fire) fireZone(hp, 1.1f, 4);
          q.p = hp + d * .06; q.dir = d; q.stuck = q.t + 20; if (sv && q.ammo && R(rng_) < (q.kind == 's' ? 1 : .75)) { P.dropAt(q.ammo, 1, hp - d * .3 + glm::dvec3(0, .1, 0)); q.stuck = q.t + .3f; } } }
      else q.p += q.v * dt;
      if (q.ammo == 779 && R(rng_) < .6) parts_.push_back({q.p, glm::dvec3(0, .3, 0), 0, .25f, 0xff9a30u, .06f, 0, 0, true}); }
    if (!gone && thrown && q.fuse > 0 && q.t >= q.fuse) { const glm::dvec3 at = q.p; Proj c = q; projs_.erase(projs_.begin() + i); detonate(c, at); continue; }
    if (!gone && (q.t > (thrown ? 30 : 12) || q.p.y < -490)) gone = true;
    if (gone) projs_.erase(projs_.begin() + i); else i++; }
  // fire on the ground, bees, particles, stains
  for (size_t i = 0; i < fires_.size();) { FireZ& z = fires_[i]; z.t += (float)dt; if (z.t > z.life) { fires_.erase(fires_.begin() + i); continue; }
    for (auto& m : mobs) if (glm::length(glm::dvec2(m.p.x - z.p.x, m.p.z - z.p.z)) < z.r && std::fabs(m.p.y - z.p.y) < 2) m.burn = std::max(m.burn, 3.f);
    if (!dead && glm::length(glm::dvec2(io.pos.x - z.p.x, io.pos.z - z.p.z)) < z.r * .8 && std::fabs(io.pos.y - z.p.y) < 1.6 && !io.inWater) hurt((float)dt * 4, "النار");
    if (R(rng_) < dt * 18) parts_.push_back({z.p + glm::dvec3((R(rng_) - .5) * z.r * 1.4, .05, (R(rng_) - .5) * z.r * 1.4), glm::dvec3(0, 1.2 + R(rng_), 0), 0, .6f, R(rng_) < .5 ? 0xff8a2au : 0xffc040u, .14f, 1.5f, .5f, true});
    i++; }
  for (size_t i = 0; i < bees_.size();) { Bees& b = bees_[i]; b.t += (float)dt; if (b.t > b.life) { bees_.erase(bees_.begin() + i); continue; }
    Mob* tg = nullptr; double bd = 10; for (auto& m : mobs) { const double d = glm::length(m.p + glm::dvec3(0, .8, 0) - b.p); if (d < bd && m.kind != MK_ALLY) { bd = d; tg = &m; } }
    if (tg) { const glm::dvec3 to = tg->p + glm::dvec3(0, 1, 0) - b.p; if (glm::length(to) > .3) b.p += glm::normalize(to) * dt * 2.6; }
    for (auto& m : mobs) if (m.kind != MK_ALLY && glm::length(m.p + glm::dvec3(0, .8, 0) - b.p) < 1.6) { m.hp -= (float)dt * 1.4f; m.hurtT = .1f; if (m.hp <= 0) kill(m); }
    if (!dead && glm::length(io.pos + glm::dvec3(0, 1, 0) - b.p) < 1.5) hurt((float)dt * 3, "النحل");
    if (std::fmod(b.t, .8f) < dt) sound("bees", &b.p, .4f, .9f + (float)R(rng_) * .2f); i++; }
  for (size_t i = 0; i < parts_.size();) { Part& p = parts_[i]; p.t += (float)dt; if (p.t > p.life) { parts_[i] = parts_.back(); parts_.pop_back(); continue; }
    p.v.y -= p.g * dt; if (p.drag > 0) p.v *= std::max(0.0, 1 - dt * p.drag); p.p += p.v * dt; i++; }
  if (parts_.size() > 900) parts_.erase(parts_.begin(), parts_.begin() + (parts_.size() - 900));
  for (size_t i = 0; i < stains_.size();) { stains_[i].t += (float)dt; if (stains_[i].t > stains_[i].life) stains_.erase(stains_.begin() + i); else i++; }
  if (stains_.size() > 300) stains_.erase(stains_.begin());
  // burning creatures
  for (auto& m : mobs) { if (m.burn > 0) { m.burn -= (float)dt; m.hp -= (float)dt * 2.5f; if (R(rng_) < dt * 10) parts_.push_back({m.p + glm::dvec3((R(rng_) - .5) * .6, .3 + R(rng_) * 1.4, (R(rng_) - .5) * .6), glm::dvec3(0, 1, 0), 0, .4f, 0xff8a2au, .1f, 1.5f, 0, true}); if (m.hp <= 0) kill(m); }
    if (m.stun > 0) m.stun -= (float)dt; }
}
void Life::arsenalDraw(CpuPart& cp) {
  auto glow = [&](size_t v0) { for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; };
  for (const Proj& q : projs_) { const glm::vec3 c = relA(q.p); if (glm::length(q.p - io_.eye) > 120) continue;
    if (q.kind == 'a' || q.kind == 's') { const glm::dvec3 dv = q.stuck > 0 ? q.dir : (glm::length(q.v) > 1e-3 ? glm::normalize(q.v) : glm::dvec3(0, 0, -1)); const float yaw = (float)std::atan2(-dv.x, -dv.z), pit = (float)std::asin(std::clamp(dv.y, -1.0, 1.0));
      const glm::mat4 M = glm::translate(glm::mat4(1), c) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1), pit, glm::vec3(1, 0, 0)); const float len = q.kind == 's' ? 1.0f : .72f;
      cbox(cp, {0, 0, len / 2 - .02f}, {.02f, .02f, len}, q.kind == 's' ? 0xb8bcc2 : q.ammo == 780 ? 0xd8ccb0 : 0xa86e3c, M); cbox(cp, {0, 0, -.02f}, {.035f, .035f, .07f}, 0x8b9097, M);
      if (q.kind == 'a') cbox(cp, {0, 0, len - .08f}, {.06f, .06f, .1f}, q.ammo == 779 ? 0xd86a1a : q.ammo == 778 ? 0x3a6ad0 : 0xd8d4cc, M); }
    else if (q.kind == 'p') cbox(cp, c, glm::vec3(.03f), q.col, glm::mat4(1));
    else if (q.kind == 'n') cbox(cp, c, glm::vec3(.08f), 0xf2f6fa, glm::mat4(1));
    else { const glm::mat4 M = glm::translate(glm::mat4(1), c) * glm::rotate(glm::mat4(1), q.rest ? 0.f : q.t * 7, glm::vec3(1, 0, .4f)); const int m = q.wd ? q.wd->m : 0;
      const uint32_t col = m == 771 ? 0x3a8a3a : m == 768 ? 0xe2b52a : m == 770 ? 0x5a5e64 : m == 772 ? 0xf2f6fa : m == 767 ? 0x8a6a3a : 0x4a5a3a;
      cbox(cp, {0, 0, 0}, {.09f, .12f, .09f}, col, M); cbox(cp, {0, .08f, 0}, {.04f, .04f, .04f}, 0x8a8f93, M);
      if (m == 771) { const size_t v0 = cp.v.size(); cbox(cp, {0, .12f, 0}, {.03f, .05f, .03f}, 0xff9a30, M); glow(v0); } } }
  for (const FireZ& z : fires_) { if (glm::length(z.p - io_.eye) > 150) continue; const float k = std::min(1.f, std::min(z.t / .3f, (z.life - z.t) / 1.f)); const size_t v0 = cp.v.size();
    cbox(cp, relA(z.p) + glm::vec3(0, .02f, 0), {z.r * 1.4f * k, .03f, z.r * 1.4f * k}, 0x3a1a0a, glm::mat4(1)); cbox(cp, relA(z.p) + glm::vec3(0, .25f * k, 0), glm::vec3(.35f * k), 0xff7a20, glm::mat4(1)); glow(v0 + 24); }
  for (const Bees& b : bees_) { const float t = b.t; for (int k = 0; k < 14; k++) { const float a = t * 6 + k * 1.7f, r = .5f + .4f * std::sin(t * 3 + k); cbox(cp, relA(b.p) + glm::vec3(std::cos(a) * r, std::sin(a * 1.3f) * .5f, std::sin(a) * r), glm::vec3(.05f), k & 1 ? 0xe2b52a : 0x1c1d20, glm::mat4(1)); } }
  for (const Part& p : parts_) { if (glm::length(p.p - io_.eye) > 120) continue; const float s = p.size * (1 + p.grow * p.t / p.life); const size_t v0 = cp.v.size(); cbox(cp, relA(p.p), glm::vec3(s), p.col, glm::mat4(1)); if (p.glow) glow(v0); }
  for (const Stain& s : stains_) { if (glm::length(s.p - io_.eye) > 80) continue; cbox(cp, relA(s.p), glm::vec3(s.size, s.size * .5f, s.size), s.col, glm::mat4(1)); }
  for (const Mob& m : mobs) if (m.burn > 0 && glm::length(m.p - io_.eye) < 100) { const size_t v0 = cp.v.size(); const float f = .8f + .2f * std::sin(m.burn * 30); cbox(cp, relA(m.p) + glm::vec3(0, .9f, 0), glm::vec3(.5f * f, 1.4f * f, .5f * f), 0xff6a10, glm::mat4(1)); glow(v0); }
}
void Life::arsenalHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj) {
  if (flashW_ > 0) dl->AddRectFilled({0, 0}, S, IM_COL32(255, 255, 255, (int)(std::min(1.f, flashW_) * 255)));
  const WeaponDef* wd = weapon(); if (!wd || dead) return; const ImVec2 c(S.x / 2, S.y / 2);
  if (wd->fx == 'a' && !(wd->flags & 2) && draw_ > 0) { const float w = 120 * K; dl->AddRectFilled({c.x - w / 2, c.y + 40 * K}, {c.x + w / 2, c.y + 46 * K}, IM_COL32(0, 0, 0, 140), 3 * K); dl->AddRectFilled({c.x - w / 2, c.y + 40 * K}, {c.x - w / 2 + w * draw_, c.y + 46 * K}, draw_ >= .85f ? IM_COL32(120, 255, 140, 255) : IM_COL32(255, 220, 120, 255), 3 * K); }
  if (swingT_ > 0 && wd->fx == 'm') { const float p = 1 - swingT_ / swing0_; if (p > .3f && p < .75f) { const float a0 = 3.6f + (p - .3f) * 4, r = std::min(S.x, S.y) * .32f; dl->PathArcTo({c.x + r * .3f, c.y + r * .6f}, r, a0, a0 + .9f, 16); dl->PathStroke(IM_COL32(255, 255, 255, 90), 0, 10 * K); } }
  if ((wd->flags & 4) && lockOn_ >= 0 && lockOn_ < (int)mobs.size()) { ImVec2 sp; if (proj(mobs[lockOn_].p + glm::dvec3(0, .9, 0), sp)) { const float s = (lockT_ >= 1 ? 18 : 30 - lockT_ * 12) * K; dl->AddRect({sp.x - s, sp.y - s}, {sp.x + s, sp.y + s}, lockT_ >= 1 ? IM_COL32(255, 60, 40, 255) : IM_COL32(255, 220, 80, 220), 0, 0, 2 * K); } }
  if ((wd->flags & 16) && trig_ && spin_ < 1) { const float w = 80 * K; dl->AddRectFilled({c.x - w / 2, c.y + 40 * K}, {c.x - w / 2 + w * spin_, c.y + 44 * K}, IM_COL32(255, 200, 80, 220), 2 * K); }
}
}  // namespace blocki
