// BLOCK I (C++): driving, as in the original (toggleEngine, gearArrow / shiftGear, driveMode, brakePress / brakeRelease, hornOn / hornOff,
// the engine's revs and temperature, flying on propellers, the dashboard). Included by life.cpp.
namespace blocki {

void Life::driveKey(int k, bool down) {
  if (!inCar()) return; Car& c = cars[drivingCar];
  if (k == SDLK_h) { horn_ = down; if (au_) { if (down && !hornH_) hornH_ = au_->play("horn", json{{"loop", true}, {"volume", .55}}); else if (!down && hornH_) { au_->stop(hornH_, .08f); hornH_ = 0; } } return; }
  if (k == SDLK_SPACE) { const double now = SDL_GetTicks() / 1000.0; if (down) { if (spaceT_ < 0) spaceT_ = now; }
    else if (spaceT_ >= 0) { if (now - spaceT_ < .26) { c.pb = !c.pb; P.say(c.pb ? "فرامل اليد مفعّلة، اضغط مرة لفكّها" : "فُكّت فرامل اليد"); } spaceT_ = -1; } return; }
  if (!down) return;
  if (k == SDLK_e) {   // the engine: off, or it cranks for a moment and starts
    if (c.on) { c.on = false; c.starting = 0; P.say("أُطفئ المحرك"); sound("click", nullptr, .5f, .6f); }
    else if (c.starting > 0) return;
    else if (c.A <= 3.01f && c.pr == 0 && c.jetN <= 0) P.say("لا يوجد محرك في هذه المركبة، أضف محركًا من V3 إلى V12");
    else if (c.eh <= 0) P.say("المحرك خربان: صلّحه بسبيكة حديد (يمين على المركبة)");
    else { c.starting = .9f; sound("crank", &c.p, .7f); } return; }
  const bool slow = std::fabs(c.sp) < .9;
  auto gearTo = [&](bool up) {   // ↑ / ↓: automatic P-R-N-D (down goes towards D); manual R-N-1..6 (up goes higher). R and P only when nearly stopped
    if (c.gbt == 1) { const int ng = std::clamp(c.mg + (up ? 1 : -1), -1, 6); if (ng == -1 && !slow) { P.say("وقف تمامًا قبل R"); return; } if (ng == c.mg) return; c.mg = ng; }
    else { const int ni = std::clamp(c.ag + (up ? -1 : 1), 0, 3); if (ni <= 1 && !slow && ni != c.ag) { P.say(std::string("وقف تمامًا قبل ") + AGN[ni]); return; } if (ni == c.ag) return; c.ag = ni; }
    sound("click", nullptr, .4f, 1.6f); };
  if (k == SDLK_t && !c.rail) { if (std::fabs(c.sp) > 2) { P.say("وقف أول عشان ترجع المركبة على كفراتها"); return; }   // stuck or tipped: back on its wheels (the original's flip recovery)
    c.p.y += 1.2; c.vy = 0; c.sp = 0; c.pit = c.rol = 0; c.ground = false; sound("place", &c.p, .8f, .7f); P.say("رجّعنا المركبة على كفراتها"); return; }
  if (k == SDLK_UP) gearTo(true); else if (k == SDLK_DOWN) gearTo(false);
  else if (k == SDLK_r || k == SDLK_q) { if (c.gbt == 1) { const int ng = std::clamp(c.mg + (k == SDLK_r ? 1 : -1), -1, 6); if (ng != c.mg) { c.mg = ng; sound("click", nullptr, .4f, 1.6f); } } else gearTo(k == SDLK_q); }
  else if (k == SDLK_LEFT || k == SDLK_RIGHT) { const int n = std::clamp(c.dm + (k == SDLK_RIGHT ? 1 : -1), 0, 2); if (n != c.dm) { c.dm = n; sound("click", nullptr, .4f, n == 2 ? 1.8f : n == 0 ? 1.f : 1.4f); P.say(std::string("الوضع: ") + DMODE[n].n); } }
  else if (k == SDLK_g && c.gbt == 0 && c.m != 0) { c.gbt = 1; c.mg = 1; P.say("القير يدوي: R يرفع و Q ينزّل"); }
}

// once a frame for the car you drive: the engine starting, the revs, the temperature, the gear shown
void Life::driveTick(Car& c, double dt) {
  if (c.starting > 0) { c.starting -= (float)dt; if (c.starting <= 0) { c.on = true; sound("estart", &c.p, .7f); P.say("المحرك يعمل"); } }
  const double vabs = std::fabs(c.sp); const float thr = drvThrottle;
  if (c.m == 0 && !c.boat && !c.rail && (std::fabs(c.rol) > 1.2 || std::fabs(c.pit) > 1.2)) { c.flipT += (float)dt; if (c.flipT > 2) { c.flipT = 0; c.p.y += 1.2; c.vy = 0; c.sp = 0; c.pit = c.rol = 0; P.say("رجّعنا المركبة على كفراتها"); } } else c.flipT = 0;   // tipped over: after 2 s, back on its wheels
  if (c.turbo) { const float tgt = c.on && thr > 0 ? std::min(1.f, .25f + c.rpm / 4200.f) : 0.f; const float was = c.boost; c.boost += (tgt - c.boost) * (float)std::min(1.0, dt * (tgt > c.boost ? 1.3 : 5));
    if (was > .45f && tgt == 0) sound("click", &c.p, .25f * std::min(3, c.turbo), 2.2f); }   // the turbos spool up with the revs (and blow off when you let go)
  { const float load = c.on ? .25f + std::fabs(thr) * (1 + c.tMul + c.sMul) : 0.f, cool = c.on ? .35f + (c.m == 0 ? c.cool : 1.f) * 1.6f + (float)vabs * .02f : 1.2f;
    c.temp += (load * 4.2f - cool * (c.temp - 20) * .05f) * (float)dt; c.temp = std::clamp(c.temp, 20.f, 140.f);
    if (c.on && c.temp > 110 && !c.hotWarn) { c.hotWarn = true; P.say(c.m == 0 && c.cool < 1 ? "المحرك يسخن: ركّب رديتر لتبريده" : "المحرك يسخن، خفّف السرعة"); } if (c.temp < 95) c.hotWarn = false; }
  const double vtop = c.V, gs = std::max(4.0, vtop / 5); c.gear = c.gbt == 1 ? std::max(-1, c.mg) : std::min(5, (int)std::floor(vabs / gs) + 1);
  const double inG = c.gbt == 1 ? (c.mg >= 1 ? std::min(1.08, vabs / (c.mg * gs)) : c.mg == -1 ? std::min(1.0, vabs / gs) : 0) : (vabs - (c.gear - 1) * gs) / gs;
  const double target = c.on ? 850 + (c.gbt == 1 && c.mg == 0 ? (thr ? std::fabs(thr) * 5600 : 0) : inG * 5200 * (c.gbt == 1 ? 1 : std::min(1.0, vabs / 2)) + (thr ? 700 : 0)) : (c.starting > 0 ? 260 + std::sin(SDL_GetTicks() * .05) * 120 : 0);
  c.rpm += (float)((target * (c.on ? DMODE[c.dm].r : 1) - c.rpm) * std::min(1.0, dt * (c.dm == 2 ? 9 : c.dm == 0 ? 4 : 6)));
}
// the iron ingot on a car (right button): its engine mended
bool Life::carRepair(int ci) {
  if (ci < 0 || ci >= (int)cars.size()) return false; Car& c = cars[ci];
  if (c.eh >= 100 && c.hp >= c.hpMax) { P.say("المحرك سليم"); return true; }
  c.eh = std::min(100.f, c.eh + 35); c.hp = std::min(c.hpMax, c.hp + c.hpMax * .35f); if (P.mode == Mode::Survival) P.inv.take(67, 1);
  sound("click", &c.p, .7f, .7f); P.say("صلّحت المحرك: " + std::to_string((int)std::lround(c.eh)) + "%"); return true;
}

// the dashboard (bottom right while driving): the speed, the revs, the gear and mode, the lamps
void Life::dashDraw(ImDrawList* dl, const ImVec2& S, float K) {
  if (!inCar()) return; const Car& c = cars[drivingCar]; if (c.boat) return;
  const float R = 92 * K; const ImVec2 cc(S.x - R - 30 * K, S.y - R - 40 * K); const float a0 = 3.14159265f * .75f, a1 = 3.14159265f * 2.25f;
  dl->AddCircleFilled(cc, R + 10 * K, IM_COL32(10, 14, 20, 205), 48);
  dl->PathArcTo(cc, R * .92f, a0, a1, 48); dl->PathStroke(IM_COL32(255, 255, 255, 30), 0, 7 * K);
  const float rk = std::clamp(c.rpm / 7000.f, 0.f, 1.f); dl->PathArcTo(cc, R * .92f, a0, a0 + (a1 - a0) * rk, 48); dl->PathStroke(rk > .85f ? IM_COL32(255, 80, 60, 255) : IM_COL32(110, 200, 255, 255), 0, 7 * K);
  const float kmh = (float)std::fabs(c.sp) * 3.6f, vmax = std::max(60.f, std::ceil(c.V * 3.6f * DMODE[c.dm].v / 20) * 20);
  for (int i = 0; i <= 10; i++) { const float a = a0 + (a1 - a0) * i / 10.f; dl->AddLine({cc.x + std::cos(a) * R * .74f, cc.y + std::sin(a) * R * .74f}, {cc.x + std::cos(a) * R * .82f, cc.y + std::sin(a) * R * .82f}, IM_COL32(220, 225, 230, 200), 2 * K); }
  { const float a = a0 + (a1 - a0) * std::clamp(kmh / vmax, 0.f, 1.f); dl->AddLine(cc, {cc.x + std::cos(a) * R * .78f, cc.y + std::sin(a) * R * .78f}, IM_COL32(255, 90, 60, 255), 3 * K); dl->AddCircleFilled(cc, 6 * K, IM_COL32(230, 230, 230, 255)); }
  ImFont* f = ImGui::GetFont(); char b[32];
  std::snprintf(b, sizeof b, "%d", (int)std::lround(kmh)); { const ImVec2 ts = f->CalcTextSizeA(30 * K, FLT_MAX, 0, b); dl->AddText(f, 30 * K, {cc.x - ts.x / 2, cc.y + R * .2f}, IM_COL32(255, 255, 255, 255), b); }
  { const char* u = "km/h"; const ImVec2 ts = f->CalcTextSizeA(12 * K, FLT_MAX, 0, u); dl->AddText(f, 12 * K, {cc.x - ts.x / 2, cc.y + R * .2f + 32 * K}, IM_COL32(200, 205, 210, 220), u); }
  std::string g = c.gbt == 1 ? (c.mg == -1 ? "R" : c.mg == 0 ? "N" : std::to_string(c.mg)) : (c.ag == 3 && c.gear ? "D" + std::to_string(c.gear) : AGN[c.ag]);
  { const ImVec2 ts = f->CalcTextSizeA(24 * K, FLT_MAX, 0, g.c_str()); dl->AddRectFilled({cc.x - ts.x / 2 - 8 * K, cc.y - R * .55f}, {cc.x + ts.x / 2 + 8 * K, cc.y - R * .55f + ts.y + 4 * K}, IM_COL32(0, 0, 0, 160), 4 * K); dl->AddText(f, 24 * K, {cc.x - ts.x / 2, cc.y - R * .55f + 2 * K}, IM_COL32(255, 210, 60, 255), g.c_str()); }
  const std::string md = pge::visualText(DMODE[c.dm].n); { const ImVec2 ts = f->CalcTextSizeA(14 * K, FLT_MAX, 0, md.c_str()); dl->AddText(f, 14 * K, {cc.x - ts.x / 2, cc.y - R * .2f}, c.dm == 2 ? IM_COL32(255, 90, 60, 255) : c.dm == 0 ? IM_COL32(93, 255, 106, 255) : IM_COL32(159, 214, 238, 255), md.c_str()); }
  // the lamps: the engine, the hand brake, the heat
  float lx = cc.x - R; const float ly = cc.y + R + 2 * K;
  auto lamp = [&](bool on, ImU32 col, const char* t) { const std::string v = pge::visualText(t); const ImVec2 ts = f->CalcTextSizeA(13 * K, FLT_MAX, 0, v.c_str());
    dl->AddRectFilled({lx, ly}, {lx + ts.x + 12 * K, ly + 20 * K}, on ? col : IM_COL32(40, 44, 50, 200), 4 * K); dl->AddText(f, 13 * K, {lx + 6 * K, ly + 2 * K}, on ? IM_COL32(0, 0, 0, 255) : IM_COL32(150, 150, 150, 255), v.c_str()); lx += ts.x + 18 * K; };
  lamp(c.on, IM_COL32(110, 230, 120, 255), c.on ? "المحرك" : c.starting > 0 ? "يشتغل…" : "E شغّل");
  lamp(c.pb, IM_COL32(255, 80, 60, 255), "فرامل اليد"); if (c.temp > 100) lamp(true, IM_COL32(255, 170, 40, 255), "حرارة"); if (c.eh < 60) lamp(true, IM_COL32(255, 120, 40, 255), "عطل"); if (c.m == 0 && c.noGb) lamp(true, IM_COL32(255, 80, 60, 255), "بلا قير"); if (c.turbo && c.boost > .3f) lamp(true, IM_COL32(120, 220, 255, 255), "تيربو");
}
}  // namespace blocki
