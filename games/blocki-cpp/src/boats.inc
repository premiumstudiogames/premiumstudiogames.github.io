// ---- boats (the original's BOATS): build a hull on the water round a helm (دفة قارب), right-click the helm and it becomes a
// boat: it floats as deep as its weight needs, the helm is the driver's place, engines push it only through a boat propeller
// (small / medium / large carry more of the power), a jet engine with a battery pushes anything; and vehicles have health:
// hard crashes hurt them, and a wrecked one breaks into its parts
namespace blocki {
bool Life::boatAssemble(const glm::ivec3& cell) {
  const Block* h0 = W.blockAt(cell.x, cell.y, cell.z); if (!h0 || h0->m != 695) return false; const Block helm = *h0;
  std::vector<Block> got; std::set<std::tuple<int, int, int>> seen; std::vector<Block> todo{helm}; seen.insert({helm.x, helm.y, helm.z}); bool wet = false, stuck = false;
  while (!todo.empty()) { const Block q = todo.back(); todo.pop_back(); got.push_back(q); if (q.y * C < WATER) wet = true; if (got.size() > 1500) { P.say("القارب كبير مرة (الحد 1500 قطعة)"); return true; }
    const int qs = q.sy ? q.sy : q.s;
    auto look = [&](int x, int y, int z) { const Block* n = W.blockAt(x, y, z); if (!n || seen.count({n->x, n->y, n->z})) return; seen.insert({n->x, n->y, n->z}); if (!n->p) { stuck = true; return; } todo.push_back(*n); };
    for (int y = q.y; y < q.y + qs; y++) for (int z = q.z; z < q.z + q.s; z++) { look(q.x - 1, y, z); look(q.x + q.s, y, z); }
    for (int y = q.y; y < q.y + qs; y++) for (int x = q.x; x < q.x + q.s; x++) { look(x, y, q.z - 1); look(x, y, q.z + q.s); }
    for (int z = q.z; z < q.z + q.s; z++) for (int x = q.x; x < q.x + q.s; x++) { look(x, q.y - 1, z); look(x, q.y + qs, z); } }
  if (stuck) { P.say("القارب لازق بالأرض، افصله عن الأرض أول"); return true; }
  if (!wet) { P.say("ابنِ القارب على الماي: لازم جزء منه في الماي"); return true; }
  // into the boat's frame, turned like the helm (it faces the way you look), its bottom at 0
  const double yaw = std::round(io_.yaw / (PI / 2)) * (PI / 2), cy = std::cos(yaw), sy = std::sin(yaw); double ymin = 1e9, sx = 0, sz = 0;
  for (auto& q : got) { ymin = std::min(ymin, q.y * C); sx += (q.x + q.s * .5) * C; sz += (q.z + q.s * .5) * C; }
  const glm::dvec3 org(sx / got.size(), ymin, sz / got.size());
  Car c; c.m = 0; c.boat = true; c.hp = -1; c.yaw = yaw; c.p = org;
  for (auto& q : got) { const double qs = (q.sy ? q.sy : q.s) * C; const glm::dvec3 ctr((q.x + q.s * .5) * C - org.x, q.y * C - ymin, (q.z + q.s * .5) * C - org.z);
    const double lx = ctr.x * cy - ctr.z * sy, lz = ctr.x * sy + ctr.z * cy; const float s = (float)(q.s * C); c.parts.push_back({glm::vec3((float)lx - s * .5f, (float)ctr.y, (float)lz - s * .5f), s, (float)qs, q.m}); }
  for (auto& q : got) W.breakAt(q.x, q.y, q.z);
  carDims(c); cars.push_back(c); sound("splash", &c.p, 1.f, .7f); stat("boats");
  int hp = 0; for (auto& q : c.parts) hp += engineHp(q.m);
  std::string msg = "صار قارب · " + std::to_string(got.size()) + " قطعة · اضغط على الدفة عشان تسوقه";
  if (c.jetsDead) msg += " · ركّب «بطارية محرك» عشان يشتغل المحرك النفاث"; else if (!c.jets && (!hp || !c.props)) msg += !hp ? " · ما فيه محرك: بيمشي مع الموج بس" : " · المحرك يحتاج «مروحة قارب» عشان يدفع";
  P.say(msg); return true;
}
void Life::boatTick(Car& c, double dt, bool mine) {
  const double fx = -std::sin(c.yaw), fz = -std::cos(c.yaw); c.hurtT = std::max(0.f, c.hurtT - (float)dt); c.bob += dt;
  const bool afloat = W.waterAt((int)std::floor(c.p.x / C), (int)std::floor((WATER - .1) / C), (int)std::floor(c.p.z / C)) && floorBelow(c.p.x, WATER, c.p.z, 6) < WATER - .25;
  const double sg = c.sp > 0 ? 1 : c.sp < 0 ? -1 : 0;
  if (mine && afloat) { if (drvThrottle > .05f) c.sp += c.A * drvThrottle * dt * (1 - std::max(0.0, c.sp) / c.V * .7); else if (drvThrottle < -.05f) c.sp -= c.A * .6 * -drvThrottle * dt; }
  if (mine && c.jetN > 0 && drvThrottle > .05f) c.sp = std::min((double)c.V, c.sp + drvThrottle * c.jetN / std::max(200.f, c.mass) * dt);
  c.spool += ((mine && drvThrottle > .05f && c.jetN > 0 ? 1.f : 0.f) - c.spool) * (float)std::min(1.0, dt * 2.5);
  c.sp -= sg * std::min(std::fabs(c.sp), (afloat ? .6 + std::fabs(c.sp) * .08 : 8.0) * dt); c.sp = std::clamp(c.sp, -c.V * .4, (double)c.V);
  // the rudder turns it even slowly; it turns harder when it goes
  const double st = mine ? drvSteer : 0; c.steer += (st * .5 - c.steer) * std::min(1.0, dt * 4); c.yaw -= c.steer * (.35 + std::min(1.2, std::fabs(c.sp) / 8)) * dt * (c.sp < 0 ? -1 : 1);
  const double nx = c.p.x + fx * c.sp * dt, nz = c.p.z + fz * c.sp * dt; bool blocked = false;
  for (double q : {-c.hw * .8, 0.0, c.hw * .8}) { const double rx = std::cos(c.yaw), rz = -std::sin(c.yaw); const double px = nx + fx * c.hl * (c.sp >= 0 ? 1 : -1) + rx * q, pz = nz + fz * c.hl * (c.sp >= 0 ? 1 : -1) + rz * q;
    if (floorBelow(px, c.p.y + 1.2, pz, 1.4) > c.p.y + .1) { blocked = true; break; } }
  if (blocked) { if (std::fabs(c.sp) > 3) { sound("bump", &c.p, .7f, .8f); if (std::fabs(c.sp) > 8) { c.hp -= (float)(std::fabs(c.sp) - 8) * 2; c.hurtT = .3f; } } c.sp = -c.sp * .2; } else { c.p.x = nx; c.p.z = nz; }
  // floating: the waterline is where the water it pushes aside weighs as much as it does; a little swell
  if (afloat) { const double want = WATER - c.draft + std::sin(c.bob * 1.3) * .04; c.p.y += (want - c.p.y) * std::min(1.0, dt * 3); c.vy = 0; c.ground = true; }
  else { const double g = floorBelow(c.p.x, c.p.y + .6, c.p.z, 6); if (g > -1e8 && c.p.y <= g + .02) { c.p.y = g; c.vy = 0; } else { c.vy -= 24 * dt; c.p.y += c.vy * dt; } }
  if (afloat && std::fabs(c.sp) > 3 && std::fmod(c.bob, .12) < dt) parts_.push_back({c.p + glm::dvec3(fx * c.hl, .05, fz * c.hl) + glm::dvec3(std::cos(c.yaw) * c.hw * (std::fmod(c.bob, .24) < .12 ? 1 : -1), 0, -std::sin(c.yaw) * c.hw * (std::fmod(c.bob, .24) < .12 ? 1 : -1)), glm::dvec3(0, 1.2, 0) - glm::dvec3(fx, 0, fz) * c.sp * .3, 0, .6f, 0xe8f4ffu, .12f, 1.5f, 1, false, 6});
}
// a wreck: its parts fall where it stood, a bang, the driver out
void Life::carBreak(int ci) {
  if (ci < 0 || ci >= (int)cars.size()) return; Car& c = cars[ci]; const glm::dvec3 p = c.p + glm::dvec3(0, .8, 0);
  if (ci == drivingCar) { exitTo_ = c.p + glm::dvec3(std::cos(c.yaw) * (c.hw + 1), .2, -std::sin(c.yaw) * (c.hw + 1)); exitAsk_ = true; drivingCar = -1; }
  if (c.m) P.dropAt(c.m, 1, p); else { std::map<int, int> n; for (auto& q : c.parts) n[q.m]++; for (auto& [m, k] : n) P.dropAt(m, std::max(1, k / 2), p); }
  sound("boom", &p, .7f, 1.3f); for (int k = 0; k < 30; k++) parts_.push_back({p, glm::dvec3(std::sin(k * 1.7) * 4, 2 + (k % 5), std::cos(k * 2.3) * 4), 0, 1.2f, k % 2 ? 0x3a3632u : 0xff8a30u, .25f, 2, 1, k % 2 == 0, 4});
  P.say("المركبة تكسّرت"); cars.erase(cars.begin() + ci); if (drivingCar > ci) drivingCar--;
}
}  // namespace blocki
