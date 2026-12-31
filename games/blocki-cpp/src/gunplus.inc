// BLOCK I (C++): the weapon's handling, as in the original (00.01.08, like Escape from Tarkov): wear, malfunctions, clearing them, inspecting,
// and the ammo choice on R (the original's gunFire / gunReload / gunInspect wrappers, ammoMenuOpen / ammoPick). Included by life.cpp.
namespace blocki {
static const char* MAL_N[5] = {"", "الطلقة ما انطلقت", "الظرف انحشر في فتحة القذف", "طلقة انحشرت بين المخزن والحجرة", "الترباس معلّق (عطل قوي)"};
static const float MAL_T[5] = {0, 1.1f, 1.4f, 2.5f, 3.4f};
static bool malOK(const WeaponDef* wd) { return wd && !wd->launcher && wd->cls != 1 && wd->cls != 6 && wd->cls < 8; }   // not launchers, revolvers (magnum) or shotguns' shells
static float malBase(const WeaponDef* wd, const Life::GunState& g, float heat) { const float worn = 1 + std::pow((100 - g.du) / 22, 2.f), hot = 1 + std::max(0.f, heat - 18) * .06f;
  return (wd->cls == 0 ? .0012f : wd->cls == 7 ? .0016f : .0013f) * worn * hot; }

// before a shot: being cleared → nothing; jammed → it only clicks; now and then the round doesn't go off
bool Life::gunPreFire(const WeaponDef* wd, GunState& g) {
  if (g.fixT > 0) return false;
  if (g.mal) { sound("click", nullptr, .5f, 1.6f); trig_ = false; if (!g.malSaid) { g.malSaid = true; P.say("السلاح علّق! R تصلحه · I تفحص وش العطل"); } cd_ = .2f; return false; }
  std::uniform_real_distribution<float> R(0, 1);
  if (malOK(wd) && g.mag > 0 && R(rng_) < malBase(wd, g, gunHeat_) * .35f) { g.mal = 1; g.malKnown = false; g.malSaid = true; sound("click", nullptr, .5f, 1.6f); trig_ = false; P.say("الطلقة ما انطلقت! R تصلحه"); cd_ = .2f; return false; }
  return true;
}
// after a shot: the weapon wears and warms; worn and hot it may jam (bolt guns and pumps: the case sticks)
void Life::gunPostFire(const WeaponDef* wd, GunState& g) {
  g.du = std::max(0.f, g.du - (wd->cls == 7 || wd->cls == 3 ? .035f : wd->cls == 5 ? .05f : .025f)); gunHeat_ = std::min(60.f, gunHeat_ + 1);
  std::uniform_real_distribution<float> R(0, 1);
  if (malOK(wd) && R(rng_) < malBase(wd, g, gunHeat_)) { const float x = R(rng_); g.mal = wd->mode == 0 || wd->cls == 5 ? 2 : x < .45f ? 2 : x < .85f ? 3 : 4; g.malKnown = false; g.malSaid = false; trig_ = false; }
}
// R: a jam is cleared (each kind its own time, quicker once inspected); else the ammo choice when you carry more than one kind
bool Life::gunR() {
  const WeaponDef* wd = weapon(); if (!wd) return false; GunState& g = gunOf(wd);
  if (g.mal && g.fixT <= 0) { g.fixTot = g.fixT = MAL_T[g.mal] * (g.malKnown ? .75f : 1); trig_ = false; sound("reload", nullptr, .5f, .8f); return true; }
  if (g.fixT > 0) return true;
  if (wd->nAmmo > 1 && !wd->launcher) { am_.list.clear(); for (int k = 0; k < wd->nAmmo; k++) if (P.mode != Mode::Survival || P.inv.count(wd->ammo[k]) > 0) am_.list.push_back(k);
    if (am_.list.empty()) { std::string a; for (int k = 0; k < wd->nAmmo; k++) a += (k ? " أو " : "") + std::string(MAT_NAME[wd->ammo[k]]); P.say(std::string("ما معك ذخيرة لـ ") + wd->name + " · يبي " + a); return true; }
    if (am_.list.size() > 1) { am_.open = true; am_.hi = 0; for (size_t i = 0; i < am_.list.size(); i++) if (am_.list[i] == g.loaded) am_.hi = (int)i; sound("click", nullptr, .4f, 1.8f); return true; } }
  startReload(); return true;
}
void Life::ammoPick(int i) {
  am_.open = false; const WeaponDef* wd = weapon(); if (!wd || i < 0 || i >= (int)am_.list.size()) return; GunState& g = gunOf(wd); const int k = am_.list[i];
  if (k != g.loaded) { if (g.mag > 0 && P.mode == Mode::Survival) P.give(wd->ammo[g.loaded], g.mag); g.mag = 0; g.loaded = k; P.say(std::string("الذخيرة: ") + MAT_NAME[wd->ammo[k]]); }
  startReload();
}
bool Life::ammoKey(int k) {
  if (k >= SDLK_1 && k <= SDLK_9) { const int i = k - SDLK_1; if (i < (int)am_.list.size()) ammoPick(i); return true; }
  if (k == SDLK_r || k == SDLK_RETURN || k == SDLK_SPACE) { ammoPick(am_.hi); return true; }
  if (k == SDLK_ESCAPE) { am_.open = false; return true; }
  if (k == SDLK_UP || k == SDLK_DOWN) { const int n = (int)am_.list.size(); am_.hi = (am_.hi + (k == SDLK_DOWN ? 1 : -1) + n) % n; return true; }
  return false;
}
// I: a look at the weapon: what is wrong with it, and how worn it is
void Life::gunInspect() { const WeaponDef* wd = weapon(); if (!wd) return; inspT_ = 1.3f; sound("reload", nullptr, .3f, 1.3f); }
void Life::gunPlusTick(double dt) {
  gunHeat_ = std::max(0.f, gunHeat_ - (float)dt * 2.2f);
  const WeaponDef* wd = weapon(); if (!wd) { am_.open = false; inspT_ = 0; return; } GunState& g = gunOf(wd);
  if (inspT_ > 0) { inspT_ -= (float)dt; if (inspT_ <= 0) { const int du = (int)std::lround(g.du);
      if (g.mal) { g.malKnown = true; P.say(std::string(MAL_N[g.mal]) + " · R تصلحه · حالة السلاح " + std::to_string(du) + "%"); }
      else P.say("حالة السلاح " + std::to_string(du) + "%" + (du < 60 ? " · كثير التعليق، صلّحه أو بدّله" : du < 85 ? " · يعلّق أحياناً" : "")); } }
  if (g.fixT > 0) { g.fixT -= (float)dt; if (g.fixT <= 0) { if ((g.mal == 1 || g.mal == 3) && g.mag > 0) g.mag--; g.mal = 0; g.malSaid = false; g.fixT = 0; sound("click", nullptr, .5f, 1.2f); P.say("صلّحته، جاهز"); } }
}
void Life::ammoHud(ImDrawList* dl, const ImVec2& S, float K) {
  if (!am_.open) return; const WeaponDef* wd = weapon(); if (!wd) return; const GunState& g = gunOf(wd); ImFont* f = ImGui::GetFont();
  const float w = 300 * K, rh = 38 * K, h = 40 * K + rh * am_.list.size(), x0 = S.x / 2 + 60 * K, y0 = S.y / 2 - h / 2;
  dl->AddRectFilled({x0, y0}, {x0 + w, y0 + h}, IM_COL32(16, 22, 30, 230), 8 * K);
  auto T = [&](const std::string& s, float sz, ImVec2 at, ImU32 col) { const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); dl->AddText(f, sz, {at.x - ts.x, at.y}, col, v.c_str()); };
  T(std::string("الذخيرة · ") + wd->name, 16 * K, {x0 + w - 12 * K, y0 + 10 * K}, IM_COL32(255, 210, 61, 255));
  for (size_t i = 0; i < am_.list.size(); i++) { const float y = y0 + 38 * K + rh * i; const int a = wd->ammo[am_.list[i]];
    if ((int)i == am_.hi) dl->AddRectFilled({x0 + 6 * K, y}, {x0 + w - 6 * K, y + rh - 4 * K}, IM_COL32(255, 255, 255, 40), 5 * K);
    std::string t = MAT_NAME[a]; if (P.mode == Mode::Survival) t += " · " + std::to_string(P.inv.count(a)); if (am_.list[i] == g.loaded && g.mag > 0) t += " · محشوة";
    T(t, 15 * K, {x0 + w - 14 * K, y + 8 * K}, IM_COL32(240, 240, 240, 255)); char nb[4]; std::snprintf(nb, sizeof nb, "%d", (int)i + 1); dl->AddText(f, 15 * K, {x0 + 14 * K, y + 8 * K}, IM_COL32(255, 210, 61, 255), nb); }
}
}  // namespace blocki
