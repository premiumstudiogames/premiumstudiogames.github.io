// BLOCK I (C++): the body, as in the original (survivalTick, shapeTick, relieve, useBed / bedTick, graveOnDeath, plantSeed / cropTick,
// wearArmor). Included by life.cpp.
namespace blocki {
static constexpr int GRAVE_M = 353, TOILET_M = 352;
bool Life::canJump() const { return P.mode != Mode::Survival || sta >= 4; }
float Life::jumpMul() const { return P.mode == Mode::Survival ? 1 - .06f * std::max(0.f, wgt) + .03f * mus : 1.f; }
void Life::onJump() { if (P.mode == Mode::Survival) sta = std::max(0.f, sta - 5); }
float Life::speedMul() const { return (1 + .03f * lvMul(2)) * (P.mode == Mode::Survival ? (tired ? .8f : 1.f) * (1 - .18f * std::max(0.f, wgt) - .08f * std::max(0.f, -wgt - .6f) + .08f * mus) : 1.f); }

void Life::bodyTick(double dt, const LifeIO& io) {
  dt = std::min(dt, .1);
  // weight and muscle: eating well and moving keeps you fit, too much food makes you heavier, too little thinner
  { const float f = food; float dw = 0; if (f > 85) dw += .0045f; else if (f < 25) dw -= .006f; else dw -= (wgt > 0 ? 1.f : wgt < 0 ? -1.f : 0.f) * .0012f;
    if (io.sprint) dw -= .0015f; wgt = std::clamp(wgt + dw * (float)dt, -1.f, 1.f);
    const bool bal = std::fabs(wgt) < .3f && f >= 35 && f <= 88; mus = std::clamp(mus + (bal && io.moving ? (io.sprint ? .006f : .0025f) : f < 20 ? -.004f : -.0006f) * (float)dt, 0.f, 1.f);
    const std::string n = shapeName(wgt, mus); if (!shapeN.empty() && n != shapeN) P.say("صار جسمك " + n); shapeN = n; }
  // the bladder and the bowels
  pee = std::min(100.f, pee + (float)dt * .06f); poo = std::min(100.f, poo + (float)dt * .03f);
  if (pee >= 100 || poo >= 100) { hurt((float)dt * .5f, pee >= 100 ? "المثانة" : "البطن"); needT -= (float)dt; if (needT <= 0) { needT = 25; P.say("لازم تروح الحمام! اضغط U"); } }
  else if ((pee >= 85 || poo >= 85) && (needT -= (float)dt) <= 0) { needT = 40; P.say("تحتاج الحمام قريب (U)"); }
  // stamina: sprinting spends it (more when heavy, less with muscle), resting brings it back
  if (io.sprint) sta = std::max(0.f, sta - (float)dt * 14 * (1 + .8f * std::max(0.f, wgt)) * (1 - .3f * mus) * (1 - .05f * lvMul(4)));
  else if (food > 5 && water > 5) sta = std::min(100.f, sta + (float)dt * (io.moving ? 8 : 15));
  if (sta < 2) tired = true; else if (sta > 30) tired = false;
  // the toilet's moment
  if (relieveT_ > 0) { relieveT_ -= (float)dt; if (relieveT_ <= 0) { const bool bowel = poo >= 15; pee = 0; if (bowel) { poo = 0; if (!relieveNear_) food = std::max(0.f, food - 2); }
      P.say(relieveNear_ ? "ارتحت" : "ارتحت (المرحاض أنظف، تقدر تصنعه)"); } }
  // lying on the bed: at night you fall asleep after a moment and wake in the morning (not with monsters near)
  if (lie_.on) { lie_.t += (float)dt; const Block* b = W.blockAt(lie_.b.x, lie_.b.y, lie_.b.z); if (!b || (b->m != ids::BED && b->m != 712)) { bedStand(); return; }
    const bool night = std::sin(2 * PI * (tod - .25)) < -.02;
    if (!lie_.slept && lie_.t > 1.6f && night) { lie_.slept = true;
      for (auto& m : mobs) if (MD[m.kind].hostile && std::hypot(m.p.x - io.pos.x, m.p.z - io.pos.z) < 10) { P.say("ما تقدر تنام، فيه وحوش قريبة!"); return; }
      sleepFx_ = .01f; }
    if (sleepFx_ > 0) { sleepFx_ += (float)dt; if (sleepFx_ >= 1.8f && sleepFx_ - (float)dt < 1.8f) { tod = .255; day++; stat("sleep"); sta = 100;
        for (size_t i = mobs.size(); i-- > 0;) if (MD[mobs[i].kind].hostile) mobs.erase(mobs.begin() + i);
        P.say("صباح الخير"); }
      if (sleepFx_ > 3.4f) { sleepFx_ = 0; bedStand(); } } }
}
void Life::relieve() {
  if (P.mode != Mode::Survival || dead || relieveT_ > 0) return; if (pee < 15 && poo < 15) { P.say("ما تحتاج الحمام الحين"); return; }
  relieveNear_ = false; const int cx = (int)std::floor(io_.pos.x / C), cy = (int)std::floor(io_.pos.y / C), cz = (int)std::floor(io_.pos.z / C);
  for (int dz = -8; dz <= 8 && !relieveNear_; dz += 2) for (int dx = -8; dx <= 8 && !relieveNear_; dx += 2) for (int dy = -3; dy <= 3 && !relieveNear_; dy++) { const Block* b = W.blockAt(cx + dx, cy + dy, cz + dz); if (b && b->m == TOILET_M) relieveNear_ = true; }
  relieveT_ = 1.3f; sound("splash", nullptr, .35f, .7f); }

// the bed: lie on it (survival: it is your way back after dying); at night you sleep till morning
bool Life::useBed(const Block& b0) {
  Block b = b0; if (b.m == 712) {   // its foot: the bed is the next metre (any side)
    for (auto [dx, dz] : {std::pair{5, 0}, {-5, 0}, {0, 5}, {0, -5}}) if (const Block* q = W.blockAt(b.x + dx, b.y, b.z + dz)) if (q->m == ids::BED) { b = *q; break; } }
  if (P.mode == Mode::Survival) { hasBed = true; bed = glm::ivec3(b.x, b.y, b.z); }
  static const int TD[4][2] = {{5, 0}, {0, -5}, {-5, 0}, {0, 5}}; const int r = b.r & 3; bool two = false; if (const Block* e = W.blockAt(b.x + TD[r][0], b.y, b.z + TD[r][1])) two = e->m == 712;
  const double sy = b.sy ? b.sy : b.s, top = (b.y + std::min(sy, 2.6)) * C;
  lie_ = Lie(); lie_.on = true; lie_.b = glm::ivec3(b.x, b.y, b.z); lie_.p = glm::dvec3((b.x + b.s / 2.0 + (two ? TD[r][0] * .5 : 0)) * C, top, (b.z + b.s / 2.0 + (two ? TD[r][1] * .5 : 0)) * C);
  lie_.yaw = two ? std::atan2((double)TD[r][0], (double)TD[r][1]) : io_.yaw;
  const bool night = std::sin(2 * PI * (tod - .25)) < -.02;
  P.say(night ? "انبطحت على السرير… بتنام بعد شوي (تحرك عشان تقوم)" : P.mode == Mode::Survival ? "انبطحت على السرير · حفظت نقطة رجوعك هنا. النوم بالليل بس (تحرك عشان تقوم)" : "انبطحت على السرير · النوم بالليل بس (تحرك عشان تقوم)");
  return true;
}
void Life::bedStand() { if (!lie_.on) return; lie_.on = false; sleepFx_ = 0; exitTo_ = lie_.p + glm::dvec3(0, .02, 0); exitAsk_ = true; }

// dying in survival: everything you carry (and your armour) goes into a grave where you fell; break it to get it back
void Life::graveOnDeath() {
  if (P.mode != Mode::Survival || zr) return; std::map<int, int> items;
  for (auto& [m, n] : P.inv.bag) if (n > 0) items[m] += n;
  for (int i = 0; i < HOTN; i++) if (P.inv.hot[i] && P.inv.hot[i] != 38 && P.inv.hn[i] > 0) items[P.inv.hot[i]] += P.inv.hn[i];
  if (P.armorWorn) items[P.armorWorn]++; P.returnAll();
  for (auto& [m, n] : P.inv.bag) if (n > 0) items[m] += n;
  if (items.empty()) return;
  P.inv.bag.clear(); for (int i = 0; i < HOTN; i++) if (P.inv.hot[i] != 38) { P.inv.hot[i] = 0; P.inv.hn[i] = 0; } P.armorWorn = 0;
  const glm::dvec3 p = io_.pos; const int x = (int)std::floor(p.x / C / 5) * 5, z = (int)std::floor(p.z / C / 5) * 5; int y = std::max(0, (int)std::floor(p.y / C));
  auto freeBox = [&](int yy) { for (int a = 0; a < 4; a++) for (int c = 0; c < 5; c++) for (int d = 0; d < 5; d++) { const Block* b = W.blockAt(x + c, yy + a, z + d); if ((b && b->k != 1) || W.cGet(x + c, yy + a, z + d) > 0) return false; } return true; };
  auto ground = [&](int yy) { for (int c = 0; c < 5; c++) for (int d = 0; d < 5; d++) if (W.solidCell(x + c, yy - 1, z + d)) return true; return false; };
  bool ok = false; for (int k = 0; k < 30 && !ok; k++) { const int yy = y + k - 3; if (yy < 0 || yy + 4 >= HC) continue; if (freeBox(yy) && ground(yy)) { y = yy; ok = true; } }
  for (int k = 0; k < 40 && !ok; k++) if (y + k + 4 < HC && freeBox(y + k)) { y += k; ok = true; }
  if (ok) { for (int a = 0; a < 4; a++) for (int c = 0; c < 5; c++) for (int d = 0; d < 5; d++) { const Block* b = W.blockAt(x + c, y + a, z + d); if (b && b->k == 1) W.breakAt(x + c, y + a, z + d); } }
  if (ok && W.place(x, y, z, 5, GRAVE_M, 4, ((int)std::lround(io_.yaw / (PI / 2)) % 4 + 4) % 4)) {
    auto& a = P.chests[std::to_string(x) + "," + std::to_string(y) + "," + std::to_string(z)]; a.clear();
    for (auto& [m, n] : items) { int left = n; const int S = Inventory::stackOf(m); while (left > 0) { const int t = std::min(left, S); a.push_back(Slot{m, t}); left -= t; } }
    P.say("أغراضك في قبرك مكان ما مت، اكسره عشان تاخذها"); return; }
  for (auto& [m, n] : items) P.dropAt(m, n, p + glm::dvec3(0, .5, 0));
}

// crops: seeds on dirt or grass grow (seedling → young → ripe) now and then, near you
bool Life::plantSeed(const Block& b, int ny) {
  if (ny != 1) { P.say("ازرع البذور فوق تراب أو عشب"); return true; }
  if (b.m != 1 && b.m != 2 && b.m != 17) { P.say("البذور تنزرع في التراب أو العشب"); return true; }
  const int s = std::min(5, b.s), x = b.x, y = b.y + (b.sy ? b.sy : b.s), z = b.z;
  for (int a = 0; a < s; a++) for (int c = 0; c < s; c++) for (int d = 0; d < s; d++) { const Block* q = W.blockAt(x + c, y + a, z + d); if (q && q->k != 1) { P.say("المكان مشغول"); return true; } }
  for (int a = 0; a < s; a++) for (int c = 0; c < s; c++) for (int d = 0; d < s; d++) { const Block* q = W.blockAt(x + c, y + a, z + d); if (q) W.breakAt(x + c, y + a, z + d); }
  if (W.place(x, y, z, s, ids::CROP0)) { if (P.mode == Mode::Survival) P.inv.take(ids::SEEDS, 1); sound("place", nullptr, .5f, 1.3f); P.say("انزرع القمح ينمو مع الوقت"); stat("farm"); }
  return true;
}
void Life::cropTick(double dt, const LifeIO& io) {
  cropT_ += dt; if (cropT_ < 4) return; cropT_ = 0;
  const int pcx = (int)std::floor(io.pos.x / C / CS), pcz = (int)std::floor(io.pos.z / C / CS); std::vector<Block> grow;
  for (const Chunk* ch : W.loaded()) { if (std::max(std::abs(ch->cx - pcx), std::abs(ch->cz - pcz)) > 3) continue;
    for (size_t i = 1; i < ch->b.size(); i++) { const Block& b = ch->b[i]; if ((b.m == ids::CROP0 || b.m == ids::CROP1) && !b.hid && std::uniform_real_distribution<double>(0, 1)(rng_) < .09) grow.push_back(b); } }
  for (const Block& b : grow) { const int nx = b.m == ids::CROP0 ? ids::CROP1 : ids::CROP2; if (W.breakAt(b.x, b.y, b.z)) W.place(b.x, b.y, b.z, b.s, nx, b.sy, b.r); }
}
// T: eat what is in your hand if it is food, else the best you carry (cooked first)
void Life::eatAuto() {
  if (P.mode != Mode::Survival || dead) return; int m = P.inv.hot[P.inv.sel];
  if (!(m > 0 && foodOf(m) > 0 && P.inv.count(m) > 0)) { m = 0; for (int f : {130, 132, 449, 125, 63, 64, 129, 131, 135}) if (P.inv.count(f) > 0) { m = f; break; }
    if (!m) for (auto& [k, n] : P.inv.bag) if (n > 0 && foodOf(k) > 0) { m = k; break; } }
  if (!m) { P.say("ما عندك أكل: اكسر أوراق الشجر للتفاح، أو اصطد خروف واطبخ لحمه"); return; }
  if (food >= 98) { P.inv.take(m, 1); wgt = std::min(1.f, wgt + .06f); P.say("أكلت وأنت شبعان · وزنك يزيد (" + shapeName(wgt, mus) + ")"); return; }
  const int fv = foodOf(m); P.inv.take(m, 1); stat("eat"); food = std::min(100.f, food + fv); poo = std::min(100.f, poo + fv * .25f); hp = std::min(hpMax(), hp + (m == 65 ? 10.f : 3.f)); sound("eat", nullptr, .8f);
  if (m == 135 && std::uniform_real_distribution<double>(0, 1)(rng_) < .6) { food = std::max(0.f, food - 8); P.say("اللحم المتعفن خرّب معدتك… جوعك زاد"); }
  else if ((m == 64 || m == 129 || m == 131) && std::uniform_real_distribution<double>(0, 1)(rng_) < .4) { food = std::max(0.f, food - 4); P.say("أكلت لحمًا نيئًا… الأفضل تطبخه"); }
  else P.say(std::string("أكلت ") + MAT_NAME[m] + " · باقي " + std::to_string(P.inv.count(m)));
}
// armour from the hand (right button): you put it on (the one you wore goes to the bag)
bool Life::wearArmor(int m) {
  float red = -1; for (auto& a : craft::ARMOR) if (a.m == m) red = a.red; if (red < 0 || P.mode != Mode::Survival) return false;
  const int old = P.armorWorn; P.inv.take(m, 1); if (old) P.inv.add(P.mode, old, 1); P.armorWorn = m; sound("click", nullptr, .6f, 1.4f);
  P.say(std::string("لبست ") + MAT_NAME[m] + " · يخفف الضرر " + std::to_string((int)std::lround(red * 100)) + "%"); return true;
}
}  // namespace blocki
