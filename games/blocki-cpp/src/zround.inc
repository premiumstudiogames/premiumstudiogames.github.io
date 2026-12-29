// ---- ZOMBIE ROUND (the original's 00.01.36-37): an island of rounds — the dead come in waves, each round more, stronger and
// faster, climbing out of the ground. Points for every hit and kill; spend them on weapons off the walls, the weapons box
// and the kola fridges (perks); power-ups fall from the dead. One life (unless you drank «النفس الثاني»); the best round is kept.
// Its map: the pieces the developer placed (kola fridges, the box, wall weapons, the two spawns), or the default arena: a fence of
// stone posts with lanterns, 30 m round the start, and the stations on a ring.
namespace blocki {
namespace {
struct ZrKola { const char* n; const char* info; int cost; uint32_t col; };
const ZrKola ZR_KOLA[4] = {{"كولا الحديد", "تتحمل ضربات أكثر من الضعف", 2500, 0xc8221c}, {"كولا السرعة", "تعبّي السلاح بنص الوقت", 3000, 0x1f9a4a},
                           {"كولا الضربة المزدوجة", "ضرر أسلحتك ×١٫٥", 2000, 0xe0a01a}, {"كولا النفس الثاني", "لو طحت تقوم مرة وحدة", 500, 0x2a6ad8}};
struct ZrPupDef { const char* n; uint32_t col; const char* tag; };
const ZrPupDef ZR_PUPS[4] = {{"ذخيرة كاملة", 0x7aff5a, "ذخيرة"}, {"قتل بضربة", 0xff4a4a, "☠"}, {"نقاط مضاعفة", 0xffd84a, "×2"}, {"قنبلة", 0xffa040, "قنبلة"}};
constexpr double ZR_R = 30;
int zrCount(int r) { static const int F[5] = {6, 8, 13, 18, 24}; return r <= 5 ? F[std::max(1, r) - 1] : std::min(150, (int)std::lround(24 + (r - 5) * 4.5)); }
float zrHP(int r) { return r < 10 ? 8.f + 5.f * (r - 1) : 53.f * (float)std::pow(1.1, r - 9); }
int zrGunByName(const char* n) { for (int i = 0; i < NWEAPONS; i++) if (!std::strcmp(WEAPONS[i].name, n)) return WEAPONS[i].m; return 0; }
int zrGunCost(int m) { const int i = weaponIndex(m); if (i < 0) return 1200; const char* n = WEAPONS[i].name;
  return !std::strcmp(n, "MP5A4") ? 1000 : !std::strcmp(n, "Pump Shotgun") ? 1500 : !std::strcmp(n, "Assault Rifle") ? 1400 : !std::strcmp(n, "Thompson") ? 1200 : !std::strcmp(n, "LR-300 Assault Rifle") ? 1300 : !std::strcmp(n, "M249") ? 2500 : 1200; }
const char* ZR_WALL[6] = {"MP5A4", "Pump Shotgun", "Assault Rifle", "Thompson", "LR-300 Assault Rifle", "M249"};   // the wall pieces 818-823
}  // namespace

// ---------------------------------------------------------------- a run
void Life::zrStart() {
  if (!zrLoadCfg()) { P.say("ZOMBIE ROUND مو محمّلة"); return; }
  zr = true; zrOver = false; zrRound = 0; zrLeft = 0; zrScore = 500; zrKills = 0; zrHeads = 0; zrRevives = 0; zrBreak = 4; zrInsta = zrDbl = 0; zrPwRound = 0; zrLastHurt = -99; zrInv = 0;
  for (bool& b : zrPerk) b = false; zrPups_.clear(); mobs.clear(); rockets_.clear(); tod = .93; wx = 0; wxT = 1e9; stat("islands");
  hp = food = water = 100; air = 10; dead = false; bleed = false; inf = 0;
  // empty hands: only the start pistol (M92, like the original; the part may name another)
  P.inv = Inventory(); guns_.clear();
  int pistol = zrGunByName("M92 Pistol"); if (weaponIndex(g_zr.gun) >= 0 && g_zr.gun != 477) pistol = g_zr.gun; if (!pistol) pistol = 477;
  zrGive(pistol, true);
  zrBuild(); zrBannerSay("ZOMBIE ROUND · استعد", 0, 3);
}
void Life::zrGive(int m, bool first) {
  const int wi = weaponIndex(m); if (wi < 0) return; const WeaponDef& w = WEAPONS[wi];
  if (P.inv.count(m) == 0) { P.give(m, 1); GunState& g = gunOf(&w); g.mag = gunCap(&w, g); }
  GunState& g = gunOf(&w); if (w.nAmmo) P.give(w.ammo[0], gunCap(&w, g) * (first ? 4 : 5));
  for (int i = 0; i < HOTN; i++) if (P.inv.hot[i] == m) { P.inv.sel = i; break; }
}
// the stations: the developer's pieces where he placed them, or the default ring
void Life::zrBuild() {
  for (auto& h : zrHide_) W.setHidden(h.x, h.y, h.z, false); zrHide_.clear(); zrSt_.clear(); zrSpawns_.clear(); zrLamps_.clear(); zrC = io_.pos; zrCustom = false;
  for (const Chunk* c : W.loaded()) for (size_t i = 1; i < c->b.size(); i++) { const Block& b = c->b[i]; if (b.s <= 0 || b.m < 813 || b.m > 825) continue;
    const glm::dvec3 p((b.x + b.s * .5) * C, b.y * C, (b.z + b.s * .5) * C); const double yaw = (b.r & 3) * PI / 2; zrCustom = true;
    if (b.m >= 824) { zrSpawns_.push_back({p + glm::dvec3(0, (b.sy ? b.sy : b.s) * C, 0), yaw, b.m == 824}); zrHide_.push_back(glm::ivec3(b.x, b.y, b.z)); continue; }
    ZrStation s; s.p = p; s.yaw = yaw; s.cell = glm::ivec3(b.x, b.y, b.z);
    if (b.m <= 816) { s.kind = 1; s.perk = b.m - 813; s.cost = ZR_KOLA[s.perk].cost; }
    else if (b.m == 817) { s.kind = 2; s.cost = 950; }
    else { s.kind = 0; s.gun = zrGunByName(ZR_WALL[b.m - 818]); if (!s.gun) continue; s.cost = zrGunCost(s.gun); }
    zrSt_.push_back(s); zrHide_.push_back(s.cell); }
  for (auto& h : zrHide_) W.setHidden(h.x, h.y, h.z, true);   // the pieces become the real thing (the spawns vanish)
  if (zrCustom) return;
  // no map: the default arena — a fence of stone posts (two blocks high), lanterns on every sixth, the stations on two rings
  const double cX = zrC.x, cZ = zrC.z;
  for (int i = 0; i < 48; i++) { const double a = i / 48.0 * 2 * PI, px = cX + std::cos(a) * (ZR_R + 1.5), pz = cZ + std::sin(a) * (ZR_R + 1.5);
    const int bx = (int)std::lround(px / C), bz = (int)std::lround(pz / C); if (!W.chunkAt(bx, bz)) continue; const int by = W.topSolid(bx, bz);
    if (!W.blockAt(bx, by, bz)) W.place(bx, by, bz, 5, 3); if (!W.blockAt(bx, by + 5, bz)) W.place(bx, by + 5, bz, 5, 3);
    if (i % 6 == 0) zrLamps_.push_back(glm::dvec3(bx * C + .5, by * C + 2.2, bz * C + .5)); }
  auto add = [&](ZrStation s, double a, double r) { s.p = glm::dvec3(cX + std::cos(a) * r, 0, cZ + std::sin(a) * r); const int gx = (int)std::floor(s.p.x / C), gz = (int)std::floor(s.p.z / C);
    s.p.y = W.chunkAt(gx, gz) ? W.topSolid(gx, gz) * C : zrC.y; s.yaw = std::atan2(cX - s.p.x, cZ - s.p.z); zrSt_.push_back(s); };
  auto gun = [&](const char* n, const char* alt, double a) { ZrStation s; s.kind = 0; s.gun = zrGunByName(n); if (!s.gun && alt) s.gun = zrGunByName(alt); if (!s.gun) return; s.cost = zrGunCost(s.gun); add(s, a, 12); };
  gun("MP5A4", nullptr, 0); gun("Pump Shotgun", nullptr, PI / 2); gun("Assault Rifle", nullptr, PI); gun("Thompson", "LR-300 Assault Rifle", -PI / 2);
  const double pa[4] = {PI / 4, 3 * PI / 4, -3 * PI / 4, -PI / 4}; for (int k = 0; k < 4; k++) { ZrStation s; s.kind = 1; s.perk = k; s.cost = ZR_KOLA[k].cost; add(s, pa[k], 20); }
  { ZrStation s; s.kind = 2; s.cost = 950; add(s, PI * .12, 6); }
}
void Life::zrEnd() { for (auto& h : zrHide_) W.setHidden(h.x, h.y, h.z, false); zrHide_.clear(); zrSt_.clear(); zrPups_.clear(); zr = false; }
void Life::zrBannerSay(const std::string& t, int num, float sec) { zrBan_ = t; zrBanNum_ = num; zrBanT_ = sec; }
void Life::zrSting(int kind) {
  if (!au_) return; json V = json::array();
  auto tone = [&](float f0, float f1, float dur, float g, const char* w, float st) { V.push_back({{"type", w}, {"freq", {f0, f1}}, {"start", st}, {"length", dur}, {"volume", g}, {"gain", {{"attack", .01}, {"decay", dur * .9f}, {"sustain", 0}}}}); };
  if (kind == 0) { tone(98, 96, 1.4f, .22f, "sawtooth", 0); tone(92, 90, 1.4f, .22f, "sawtooth", .45f); tone(73, 71.5f, 1.4f, .22f, "sawtooth", .9f); tone(49, 46, 3, .25f, "triangle", .9f); }
  else if (kind == 1) { const float F[4] = {147, 131, 110, 82}; for (int i = 0; i < 4; i++) tone(F[i], F[i] * .97f, 1.1f, .18f, "triangle", i * .35f); }
  else if (kind == 2) { tone(1320, 1320, .12f, .12f, "square", 0); tone(1760, 1760, .2f, .12f, "square", .1f); }
  else if (kind == 3) tone(180, 150, .25f, .15f, "square", 0);
  else if (kind == 4) { const float F[4] = {660, 880, 1100, 1320}; for (int i = 0; i < 4; i++) tone(F[i], F[i], .14f, .12f, "triangle", i * .07f); }
  else tone(900 + (float)(rng_() % 700), 900, .05f, .05f, "square", 0);
  au_->playDef(json{{"voices", V}}, json{{"volume", 1}});
}
void Life::zrAdd(int n) { if (zrDbl > 0) n *= 2; zrScore += n; }
// a zombie of this round: shamblers, joggers, sprinters, and brutes now and then on every fifth round
void Life::zrSpawnOne(const LifeIO& io) {
  std::uniform_real_distribution<double> R(0, 1); const int r = zrRound; const double q = R(rng_);
  int k = MK_WALKER; double run = 1.45, dmg = 34; float hpk = 1;
  const double sp = r < 6 ? 0 : std::min(.75, (r - 5) * .09), jg = r < 3 ? 0 : std::min(.8, .25 + (r - 3) * .12);
  if (r % 5 == 0 && q < .12) { k = MK_BRUTE; run = 2.2; dmg = 55; hpk = 3; } else if (q < sp) { k = MK_RUNNER; run = 4.4; dmg = 30; } else if (q < sp + jg) run = 2.7;
  glm::dvec3 at; bool ground = true, ok = false; double yaw = 0;
  if (!zrSpawns_.empty()) {   // the developer's spawns: the near ones (like the windows of the room you're in)
    std::vector<std::pair<double, int>> L; for (size_t i = 0; i < zrSpawns_.size(); i++) { const double d = std::hypot(zrSpawns_[i].p.x - io.pos.x, zrSpawns_[i].p.z - io.pos.z); if (d > 4) L.push_back({d, (int)i}); }
    std::sort(L.begin(), L.end()); std::vector<int> pool; for (auto& o : L) if (o.first < 45) pool.push_back(o.second); if (pool.empty()) for (size_t i = 0; i < L.size() && i < 3; i++) pool.push_back(L[i].second);
    if (!pool.empty()) { const ZrSpawn& s = zrSpawns_[pool[rng_() % pool.size()]]; at = s.p + glm::dvec3((R(rng_) - .5) * .3, 0, (R(rng_) - .5) * .3); ground = s.ground; yaw = s.yaw + PI; ok = true; } }
  else for (int t = 0; t < 14 && !ok; t++) { const double a = R(rng_) * 2 * PI, d = 9 + R(rng_) * 11, x = io.pos.x + std::cos(a) * d, z = io.pos.z + std::sin(a) * d;
    if (!zrCustom && std::hypot(x - zrC.x, z - zrC.z) > ZR_R - 1) continue; const int gx = (int)std::floor(x / C), gz = (int)std::floor(z / C); if (!W.chunkAt(gx, gz)) continue;
    bool near = false; for (auto& s : zrSt_) if (std::hypot(s.p.x - x, s.p.z - z) < 2.2) near = true; if (near) continue;
    at = glm::dvec3(x, W.topSolid(gx, gz) * C, z); ok = true; }
  if (!ok) return;
  spawn(k, at); Mob& m = mobs.back(); m.zrm = true; m.hp = m.maxHp = zrHP(r) * hpk; m.lastHp = m.hp; m.zsp = (float)(run / MD[k].run); m.zdm = (float)(dmg / std::max(1.f, MD[k].dmg)); m.zinf = 0; m.st = 3;
  if (ground) { m.rise = 2.1f; m.riseY = at.y; m.p.y = at.y - 1.9; m.yaw = std::atan2(-(io.pos.x - at.x), -(io.pos.z - at.z)); } else { m.yaw = yaw; zVoice(m, 1); }
  zrLeft--;
}
void Life::zrPupDrop(const glm::dvec3& p) {
  if (zrPwRound >= 4 || std::uniform_real_distribution<double>(0, 1)(rng_) > .035) return; zrPwRound++; zrPups_.push_back({(int)(rng_() % 4), p, 25.f});
}
void Life::zrPupTake(int k) {
  zrSting(4); zrBannerSay(ZR_PUPS[k].n, 0, 2.2f);
  if (k == 0) { for (int i = 0; i < NWEAPONS; i++) { const WeaponDef& w = WEAPONS[i]; if (P.inv.count(w.m) <= 0) continue; GunState& g = gunOf(&w); g.mag = gunCap(&w, g); if (w.nAmmo) P.give(w.ammo[0], gunCap(&w, g) * 6); } }
  else if (k == 1) zrInsta = 30; else if (k == 2) zrDbl = 30;
  else { zrNuke_ = true; for (auto& m : mobs) if (m.zrm && m.hp > 0) kill(m); zrNuke_ = false; zrAdd(400); sound("boom", nullptr, 1.f, .8f); }
}
int Life::zrNear() const { int best = -1; double bd = 2.4; for (size_t i = 0; i < zrSt_.size(); i++) { const double d = std::hypot(zrSt_[i].p.x - io_.pos.x, zrSt_[i].p.z - io_.pos.z); if (d < bd && std::fabs(zrSt_[i].p.y - io_.pos.y) < 2.5) { bd = d; best = (int)i; } } return best; }
std::string Life::zrPrompt(const ZrStation& s) const {
  if (s.kind == 0) { const int wi = weaponIndex(s.gun); const std::string n = wi >= 0 ? WEAPONS[wi].name : "?"; return P.inv.count(s.gun) > 0 ? "ذخيرة " + n + " — " + std::to_string(s.cost / 2) + " نقطة" : "اشترِ " + n + " — " + std::to_string(s.cost) + " نقطة"; }
  if (s.kind == 1) return zrPerk[s.perk] ? std::string("عندك ") + ZR_KOLA[s.perk].n : std::string("اشرب ") + ZR_KOLA[s.perk].n + " (" + ZR_KOLA[s.perk].info + ") — " + std::to_string(s.cost) + " نقطة";
  return s.spin > 0 ? "الصندوق يدوّر…" : "افتح صندوق الأسلحة (سلاح عشوائي) — " + std::to_string(s.cost) + " نقطة";
}
void Life::zrBuy() {
  const int i = zrNear(); if (i < 0) return; ZrStation& s = zrSt_[i];
  auto pay = [&](int c) { if (zrScore < c) { zrSting(3); P.say("نقاطك ما تكفي"); return false; } zrScore -= c; zrSting(2); return true; };
  if (s.kind == 0) { const bool own = P.inv.count(s.gun) > 0; if (!pay(own ? s.cost / 2 : s.cost)) return; zrGive(s.gun, false); P.say(own ? "تعبّت ذخيرتك" : std::string("صار معك ") + WEAPONS[weaponIndex(s.gun)].name); }
  else if (s.kind == 1) { if (zrPerk[s.perk]) { P.say("عندك هذا المشروب"); return; } if (s.perk == 3 && zrRevives >= 3) { P.say("خلصت مرات القومة"); return; } if (!pay(s.cost)) return; zrPerk[s.perk] = true; sound("eat", nullptr, .8f, 1.2f); P.say(std::string("شربت ") + ZR_KOLA[s.perk].n + ": " + ZR_KOLA[s.perk].info); }
  else { if (s.spin > 0) return; if (!pay(s.cost)) return; s.spin = 2.6f;
    static const char* CL[7] = {"رشاش خفيف", "بندقية هجومية", "شوزن", "رشاش ثقيل", "بندقية معركة / قنص نصف آلي", "بندقية قنص", "ماغنوم"}; std::vector<int> pool;
    for (int k = 0; k < NWEAPONS; k++) { const WeaponDef& w = WEAPONS[k]; if (w.m < 721 || w.m > 776 || w.launcher) continue; for (const char* c : CL) if (!std::strcmp(w.clsName, c)) pool.push_back(w.m); }
    s.pick = pool.empty() ? 0 : pool[rng_() % pool.size()]; P.say("الصندوق يدوّر…"); }
}
// ---------------------------------------------------------------- every frame
void Life::zrTick(double dt, LifeIO& io) {
  tod = .93; if (zrOver) return; zrClock_ += dt;
  zrBanT_ = std::max(0.f, zrBanT_ - (float)dt); zrInsta = std::max(0.0, zrInsta - dt); zrDbl = std::max(0.0, zrDbl - dt); zrInv = std::max(0.f, zrInv - (float)dt);
  food = water = 100; bleed = false; inf = 0; infE = 0; if (zrInv > 0) hp = std::max(hp, 60.f);
  if (zrClock_ - zrLastHurt > 4 && hp < 100 && !dead) hp = std::min(100.f, hp + (float)dt * 30);
  // the arena's edge
  if (!zrCustom) { const double dx = io.pos.x - zrC.x, dz = io.pos.z - zrC.z, dd = std::hypot(dx, dz);
    if (dd > ZR_R && !exitAsk_) { exitTo_ = glm::dvec3(zrC.x + dx / dd * (ZR_R - .05), io.pos.y, zrC.z + dz / dd * (ZR_R - .05)); exitAsk_ = true; if (zrClock_ - zrEdgeT_ > 3) { zrEdgeT_ = zrClock_; P.say("هذي حدود الساحة"); } } }
  // only the round's dead belong here
  for (size_t i = 0; i < mobs.size();) if (!mobs[i].zrm) mobs.erase(mobs.begin() + i); else i++;
  int alive = 0; for (auto& m : mobs) if (m.hp > 0) alive++;
  if (zrBreak > 0) { zrBreak -= (float)dt; if (zrBreak <= 0) { zrRound++; zrLeft = zrCount(zrRound); spawnT_ = 1.5; zrPwRound = 0; zrSting(0); zrBannerSay("الجولة", zrRound, 3.2f); } }
  else {
    spawnT_ -= dt;
    if (zrLeft > 0 && spawnT_ <= 0 && alive < 24) { spawnT_ = std::max(.35, 2.2 - zrRound * .15); zrSpawnOne(io); }
    for (size_t i = 0; i < mobs.size();) { Mob& m = mobs[i]; const double d = std::hypot(m.p.x - io.pos.x, m.p.z - io.pos.z);
      bool lost = d > 60 || m.p.y < -20; if (m.rise <= 0) { if (glm::length(glm::dvec2(m.p.x - m.zpx, m.p.z - m.zpz)) < .05) { m.zstuck += (float)dt; if (m.zstuck > 12 && d > 6) lost = true; } else m.zstuck = 0; m.zpx = m.p.x; m.zpz = m.p.z; }
      if (lost && m.hp > 0) { mobs.erase(mobs.begin() + i); zrLeft++; continue; } i++; }   // lost: it comes again from somewhere else
    alive = 0; for (auto& m : mobs) if (m.hp > 0) alive++;
    if (zrLeft <= 0 && alive == 0) { zrBreak = 10; statMax("zrBest", zrRound); zrSting(1); zrBannerSay("انتهت الجولة " + std::to_string(zrRound) + " · الجولة الجاية بعد ١٠ ثواني", 0, 4); } }
  // power-ups
  for (size_t i = 0; i < zrPups_.size();) { ZrPup& p = zrPups_[i]; p.t -= (float)dt;
    if (std::hypot(p.p.x - io.pos.x, p.p.z - io.pos.z) < 1.4 && std::fabs(io.pos.y - p.p.y) < 2) { const int k = p.k; zrPups_.erase(zrPups_.begin() + i); zrPupTake(k); continue; }
    if (p.t <= 0) { zrPups_.erase(zrPups_.begin() + i); continue; } i++; }
  // the box
  for (auto& s : zrSt_) if (s.kind == 2 && s.spin > 0) { s.spin -= (float)dt; if (std::uniform_real_distribution<double>(0, 1)(rng_) < dt * 12) zrSting(5);
      if (s.spin <= 0) { s.spin = 0; if (s.pick) { zrGive(s.pick, false); P.say(std::string("من الصندوق: ") + WEAPONS[weaponIndex(s.pick)].name); zrSting(4); } } }
}
// hits and kills (from mobTick and kill): points, the perks and the power-ups
bool Life::zrHit(Mob& m) {
  if (!zr || !m.zrm || m.hp >= m.lastHp - .01f || m.hp <= 0) return false; const float lost = m.lastHp - m.hp;
  if (zrInsta > 0) { kill(m); return true; }
  if (zrPerk[2]) m.hp -= lost * .5f;   // the double tap (guns have it already)
  if (m.hp <= 0) { kill(m); return true; }
  zrAdd(10); return false;
}
void Life::zrKilled(Mob& m) {
  if (!zr || !m.zrm) return; const WeaponDef* wd = weapon(); const int how = (!wd || wd->fx == 'm') && !zrNuke_ ? 3 : m.zhow == 2 ? 2 : 1;
  zrKills++; if (how == 2) zrHeads++; zrAdd(how == 3 ? 130 : how == 2 ? 100 : 60); zrPupDrop(m.p);
}
// the player falls: «النفس الثاني» stands him up again (three times at most), otherwise the run is over
bool Life::zrDie() {
  if (!zr || zrOver) return false;
  if (zrPerk[3] && zrRevives < 3) { zrRevives++; for (bool& b : zrPerk) b = false; hp = 100; dead = false; bleed = false; zrInv = 3;
    for (auto& m : mobs) if (std::hypot(m.p.x - io_.pos.x, m.p.z - io_.pos.z) < 5) { m.kx = (m.p.x - io_.pos.x) * 4; m.kz = (m.p.z - io_.pos.z) * 4; }
    zrBannerSay("النفس الثاني · قمت!", 0, 2.5f); zrSting(4); return true; }
  zrOver = true; statMax("zrBest", zrRound); zrSting(1); return false;
}

// ---------------------------------------------------------------- drawing: the stations, the lanterns, the power-ups
void Life::zrDraw(pge::Frame& f, CpuPart& cp) {
  if (!zr) return; const float t = (float)zrClock_; int lights = 0;
  auto light = [&](glm::vec3 p, uint32_t col, float I, float range) { if (lights >= 7) return; lights++; pge::LightItem L; L.type = 1; L.pos = p; L.color = glm::vec3(((col >> 16) & 255) / 255.f, ((col >> 8) & 255) / 255.f, (col & 255) / 255.f); L.intensity = I; L.range = range; L.radius = .1f; f.lights.push_back(L); };
  // the nearest first (the light budget is small)
  auto glow = [&](size_t v0) { for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; };
  std::vector<std::pair<double, int>> ord; for (size_t i = 0; i < zrSt_.size(); i++) ord.push_back({glm::length(zrSt_[i].p - io_.pos), (int)i}); std::sort(ord.begin(), ord.end());
  for (auto& [dist, i] : ord) { const ZrStation& s = zrSt_[i]; if (dist > 120) continue;
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(s.p)) * glm::rotate(glm::mat4(1), (float)s.yaw, glm::vec3(0, 1, 0)); auto B = [&](glm::vec3 c, glm::vec3 sz, uint32_t col) { cbox(cp, c, sz, col, M); };
    auto G = [&](glm::vec3 c, glm::vec3 sz, uint32_t col) { const size_t v0 = cp.v.size(); cbox(cp, c, sz, col, M); glow(v0); };   // lit (it shines at night)
    if (s.kind == 0) {   // a wall with a chalk outline and the weapon hanging on it
      B({0, 1.1f, 0}, {2.4f, 2.2f, .3f}, 0x6a5a4c); B({0, 1.3f, .155f}, {1.8f, .7f, .01f}, 0x8a8070); G({0, 2.24f, .2f}, {.5f, .06f, .12f}, 0xffe0a0);   // the wall, the chalk outline, its little lamp
      if (dist < 40) light(glm::vec3(M * glm::vec4(0, 2.1f, 1.f, 1)), 0xffd8a0, 5, 6);
      const WeaponDef* wd = &WEAPONS[weaponIndex(s.gun)]; HeldMesh& hm = held_["zr:" + std::to_string(s.gun)]; if (!hm.built) { hm.built = true; heldBuild(hm, wd, nullptr); }
      if (hm.ok && dist < 60) { const glm::mat4 Mg = M * glm::translate(glm::mat4(1), glm::vec3(0, 1.3f, .3f)) * glm::rotate(glm::mat4(1), (float)PI / 2, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1), glm::vec3(1.6f));
        pge::VoxelDraw v; v.vao = hm.gp.vao; v.count = hm.gp.count; v.offset = glm::vec3(0); v.model = Mg; v.castShadow = false; v.visible = true; const glm::vec3 c = relA(s.p); v.mn = c - glm::vec3(3); v.mx = c + glm::vec3(4); if (v.vao && v.count) f.voxels.push_back(v); } }
    else if (s.kind == 1) {   // an old juice fridge: its colour, a lit glass door with bottles, the name on its sign
      const uint32_t col = ZR_KOLA[s.perk].col; B({0, .98f, 0}, {1, 1.62f, .74f}, col); B({0, 1.83f, 0}, {.96f, .12f, .7f}, col);
      for (float x : {-.42f, .42f}) for (float z : {-.28f, .28f}) B({x, .085f, z}, {.08f, .17f, .08f}, 0xd8dde2);
      B({0, .24f, .375f}, {.98f, .12f, .02f}, 0x1a1a1a); B({0, .98f, .375f}, {.84f, 1.12f, .03f}, 0xd8dde2); G({0, .98f, .385f}, {.76f, 1.04f, .02f}, 0xc8dcea);
      for (float y : {.62f, .96f, 1.3f}) { B({0, y - .14f, .4f}, {.74f, .015f, .06f}, 0xd8dde2); for (int k = 0; k < 6; k++) { B({-.3f + k * .12f, y - .03f, .4f}, {.07f, .2f, .04f}, col); B({-.3f + k * .12f, y + .1f, .4f}, {.035f, .05f, .03f}, 0xf2f2f2); } }
      B({.36f, 1.02f, .42f}, {.04f, .36f, .05f}, 0xd8dde2); G({0, 1.62f, .38f}, {.9f, .24f, .02f}, 0xe6dfcc); B({0, 1.73f, .39f}, {.9f, .03f, .01f}, col); B({0, 1.51f, .39f}, {.9f, .03f, .01f}, col);
      if (dist < 40) light(glm::vec3(M * glm::vec4(0, 1.1f, .9f, 1)), col, 4, 6); }
    else {   // the weapons box: the lid opens while it turns, a blue beam over it, the weapons flicker over it
      const float open = s.spin > 0 ? std::min(.5f, (2.6f - s.spin) * .6f) : 0; B({0, .4f, 0}, {1.6f, .8f, .8f}, 0x6a4424); B({0, .86f + open, 0}, {1.62f, .12f, .82f}, 0x8a5a30);
      G({0, .5f, .41f}, {.3f, .3f, .02f}, 0x6ad0ff); G({0, 12.f, 0}, {.14f, 22.f, .14f}, 0x3a90c0);
      if (dist < 40) light(glm::vec3(M * glm::vec4(0, 1.4f, 0, 1)), 0x6ad0ff, 5, 8);
      if (s.spin > 0) { const int pick = s.spin > .4f ? WEAPONS[(int)(t * 7) % NWEAPONS].m : s.pick; const int wi = weaponIndex(pick);
        if (wi >= 0) { HeldMesh& hm = held_["zr:" + std::to_string(pick)]; if (!hm.built) { hm.built = true; heldBuild(hm, &WEAPONS[wi], nullptr); }
          if (hm.ok) { const glm::mat4 Mg = M * glm::translate(glm::mat4(1), glm::vec3(0, 1.1f + open, 0)) * glm::rotate(glm::mat4(1), (float)PI / 2, glm::vec3(0, 1, 0)) * glm::scale(glm::mat4(1), glm::vec3(1.4f));
            pge::VoxelDraw v; v.vao = hm.gp.vao; v.count = hm.gp.count; v.offset = glm::vec3(0); v.model = Mg; v.castShadow = false; v.visible = true; const glm::vec3 c = relA(s.p); v.mn = c - glm::vec3(3); v.mx = c + glm::vec3(4); if (v.vao && v.count) f.voxels.push_back(v); } } } } }
  for (const glm::dvec3& l : zrLamps_) { const size_t v0 = cp.v.size(); cbox(cp, relA(l), glm::vec3(.3f, .4f, .3f), 0xffb050, glm::mat4(1)); glow(v0); if (glm::length(l - io_.pos) < 30) light(relA(l), 0xff8a3a, 6, 16); }
  for (const ZrPup& p : zrPups_) { if (p.t < 5 && (int)(p.t * 6) % 2) continue; const glm::vec3 c = relA(p.p) + glm::vec3(0, .8f + std::sin(t * 3.3f) * .12f, 0);
    const glm::mat4 M = glm::translate(glm::mat4(1), c) * glm::rotate(glm::mat4(1), t * 2, glm::vec3(0, 1, 0)); const size_t v0 = cp.v.size(); cbox(cp, {0, 0, 0}, {.45f, .45f, .45f}, ZR_PUPS[p.k].col, M); cbox(cp, {0, 0, 0}, {.5f, .12f, .5f}, 0xffffff, M); glow(v0);
    light(c, ZR_PUPS[p.k].col, 3, 4); }
}
// ---------------------------------------------------------------- the HUD: points, perks, power-ups, labels, the prompt, the banner, game over
void Life::zrHud(ImDrawList* dl, const ImVec2& S, float K, const std::function<bool(const glm::dvec3&, ImVec2&)>& proj) {
  if (!zr) return; ImFont* bf = bodyFont(); ImFont* df = displayFont();
  auto txt = [&](ImFont* f, const std::string& s, float sz, ImVec2 p, ImU32 col, float ax = 0, bool shadow = true) { const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); p.x -= ts.x * ax;
    if (shadow) dl->AddText(f, sz, {p.x + 2 * K, p.y + 2 * K}, IM_COL32(0, 0, 0, 200), v.c_str()); dl->AddText(f, sz, p, col, v.c_str()); return ts; };
  if (zrOver) {   // game over: the rounds you held, the numbers, play again / the main menu
    dl->AddRectFilled({0, 0}, S, IM_COL32(10, 0, 0, 235)); dl->AddRectFilledMultiColor({0, 0}, {S.x, S.y * .5f}, IM_COL32(60, 6, 6, 200), IM_COL32(60, 6, 6, 200), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
    const float cx = S.x / 2, y = S.y * .2f; txt(df, "انتهت اللعبة", 60 * K, {cx, y}, IM_COL32(212, 42, 31, 255), .5f);
    txt(bf, "صمدت " + std::to_string(zrRound) + (zrRound == 1 ? " جولة" : " جولات"), 24 * K, {cx, y + 80 * K}, IM_COL32(235, 235, 235, 255), .5f);
    const int best = (int)statValue("zrBest"); const std::string V[4] = {std::to_string(zrKills), std::to_string(zrHeads), std::to_string(zrScore), std::to_string(std::max(best, zrRound))}; const char* N[4] = {"قتلات", "طلقات بالراس", "نقاط", "أفضل جولة"};
    for (int i = 0; i < 4; i++) { const float x = cx + (1.5f - i) * 130 * K; txt(df, V[i], 30 * K, {x, y + 130 * K}, IM_COL32(255, 216, 74, 255), .5f); txt(bf, N[i], 16 * K, {x, y + 172 * K}, IM_COL32(220, 220, 220, 230), .5f); }
    const ImVec2 mp = ImGui::GetIO().MousePos; auto btn = [&](float x, const char* s, ImU32 c) { const ImVec2 a(x - 110 * K, y + 230 * K), b(x + 110 * K, y + 276 * K); const bool over = mp.x >= a.x && mp.x <= b.x && mp.y >= a.y && mp.y <= b.y;
      dl->AddRectFilled(a, b, over ? IM_COL32(255, 255, 255, 40) : 0, 8 * K); dl->AddRectFilled(a, b, c, 8 * K); dl->AddRect(a, b, IM_COL32(0, 0, 0, 255), 8 * K, 0, 2 * K); txt(bf, s, 18 * K, {x, y + 241 * K}, IM_COL32(255, 255, 255, 255), .5f, false);
      return over && ImGui::IsMouseClicked(0) && deadT > .6f; };
    if (btn(cx + 120 * K, "العب من جديد", IM_COL32(201, 35, 26, 255))) respawnAsked = true;
    if (btn(cx - 120 * K, "القائمة الرئيسية", IM_COL32(51, 51, 51, 255))) leaveAsk = true;
    return; }
  // the labels over the stations (name and price)
  for (const ZrStation& s : zrSt_) { const double d = glm::length(s.p - io_.pos); if (d > 16) continue; ImVec2 sp; const float h = s.kind == 0 ? 2.55f : s.kind == 1 ? 2.45f : 1.9f; if (!proj(s.p + glm::dvec3(0, h, 0), sp)) continue;
    const float a = (float)std::min(1.0, (16 - d) / 4); const uint32_t col = s.kind == 0 ? 0xe0c070 : s.kind == 1 ? ZR_KOLA[s.perk].col : 0x6ad0ff; const ImU32 ic = IM_COL32((col >> 16) & 255, (col >> 8) & 255, col & 255, (int)(255 * a));
    const std::string n = s.kind == 0 ? WEAPONS[weaponIndex(s.gun)].name : s.kind == 1 ? ZR_KOLA[s.perk].n : "صندوق الأسلحة"; const std::string c = std::to_string(s.cost) + " نقطة";
    const std::string v1 = pge::visualText(n), v2 = pge::visualText(c); const ImVec2 t1 = bf->CalcTextSizeA(16 * K, FLT_MAX, 0, v1.c_str()), t2 = bf->CalcTextSizeA(14 * K, FLT_MAX, 0, v2.c_str()); const float w = std::max(t1.x, t2.x) + 20 * K;
    dl->AddRectFilled({sp.x - w / 2, sp.y - 22 * K}, {sp.x + w / 2, sp.y + 22 * K}, IM_COL32(8, 6, 6, (int)(200 * a)), 4 * K); dl->AddRect({sp.x - w / 2, sp.y - 22 * K}, {sp.x + w / 2, sp.y + 22 * K}, ic, 4 * K, 0, 2 * K);
    dl->AddText(bf, 16 * K, {sp.x - t1.x / 2, sp.y - 20 * K}, IM_COL32(255, 255, 255, (int)(255 * a)), v1.c_str()); dl->AddText(bf, 14 * K, {sp.x - t2.x / 2, sp.y + 1 * K}, ic, v2.c_str()); }
  for (const ZrPup& p : zrPups_) { ImVec2 sp; if (glm::length(p.p - io_.pos) < 25 && proj(p.p + glm::dvec3(0, 1.45, 0), sp)) txt(bf, ZR_PUPS[p.k].tag, 15 * K, sp, IM_COL32((ZR_PUPS[p.k].col >> 16) & 255, (ZR_PUPS[p.k].col >> 8) & 255, ZR_PUPS[p.k].col & 255, 255), .5f); }
  // points (big), the perks you drank (their colour and first letter), the power-ups running
  const float x0 = 22 * K, yb = S.y - 96 * K;
  { char b[32]; std::snprintf(b, sizeof b, "%d", zrScore); const ImVec2 ts = df->CalcTextSizeA(34 * K, FLT_MAX, 0, b); dl->AddText(df, 34 * K, {x0 + 2 * K, yb - 46 * K + 2 * K}, IM_COL32(0, 0, 0, 200), b); dl->AddText(df, 34 * K, {x0, yb - 46 * K}, IM_COL32(240, 230, 200, 255), b);
    txt(bf, "نقطة", 18 * K, {x0 + ts.x + 8 * K, yb - 36 * K}, IM_COL32(255, 216, 74, 255)); }
  float px = x0; for (int k = 0; k < 4; k++) if (zrPerk[k]) { const uint32_t c = ZR_KOLA[k].col; dl->AddRectFilled({px, yb}, {px + 30 * K, yb + 30 * K}, IM_COL32((c >> 16) & 255, (c >> 8) & 255, c & 255, 255), 6 * K); dl->AddRect({px, yb}, {px + 30 * K, yb + 30 * K}, IM_COL32(0, 0, 0, 255), 6 * K, 0, 2 * K);
      const std::string n = ZR_KOLA[k].n; const std::string L = n.substr(std::strlen("كولا "), 2); txt(bf, L, 15 * K, {px + 15 * K, yb + 5 * K}, IM_COL32(255, 255, 255, 255), .5f, false); px += 36 * K; }
  { std::string pw; if (zrInsta > 0) pw += "قتل بضربة " + std::to_string((int)std::ceil(zrInsta)); if (zrDbl > 0) { if (!pw.empty()) pw += " · "; pw += "نقاط ×2 " + std::to_string((int)std::ceil(zrDbl)); }
    if (!pw.empty()) txt(bf, pw, 15 * K, {x0, yb + 36 * K}, IM_COL32(159, 255, 122, 255)); }
  // the buy prompt
  if (!dead) { const int i = zrNear(); if (i >= 0) { const std::string v = pge::visualText("اضغط F  " + zrPrompt(zrSt_[i])); const ImVec2 ts = bf->CalcTextSizeA(18 * K, FLT_MAX, 0, v.c_str()); const ImVec2 a(S.x / 2 - ts.x / 2 - 18 * K, S.y - 150 * K - ts.y - 8 * K);
      dl->AddRectFilled(a, {S.x / 2 + ts.x / 2 + 18 * K, S.y - 150 * K + 8 * K}, IM_COL32(0, 0, 0, 168), 8 * K); dl->AddRect(a, {S.x / 2 + ts.x / 2 + 18 * K, S.y - 150 * K + 8 * K}, IM_COL32(255, 255, 255, 50), 8 * K);
      dl->AddText(bf, 18 * K, {S.x / 2 - ts.x / 2, S.y - 150 * K - ts.y}, IM_COL32(255, 255, 255, 255), v.c_str()); } }
  // the banner (with the round's number in the brush style)
  if (zrBanT_ > 0) { const float a = std::min(1.f, zrBanT_ * 2); const float y = S.y * .22f; txt(bf, zrBan_, 26 * K, {S.x / 2, y}, IM_COL32(232, 220, 200, (int)(255 * a)), .5f);
    if (zrBanNum_ > 0) { const std::string n = std::to_string(zrBanNum_); const ImVec2 ts = df->CalcTextSizeA(64 * K, FLT_MAX, 0, n.c_str()); dl->AddText(df, 64 * K, {S.x / 2 - ts.x / 2 + 3 * K, y + 40 * K + 3 * K}, IM_COL32(0, 0, 0, (int)(200 * a)), n.c_str()); dl->AddText(df, 64 * K, {S.x / 2 - ts.x / 2, y + 40 * K}, IM_COL32(200, 20, 20, (int)(255 * a)), n.c_str()); } }
}
}  // namespace blocki
