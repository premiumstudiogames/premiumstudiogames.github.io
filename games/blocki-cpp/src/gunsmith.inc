// ---- weapon parts and the gunsmith (the original's ATTACHMENTS, 00.00.92): parts clamp onto a weapon, each in a slot
// (sight, muzzle, under the handguard, the side, the magazine); K opens the gunsmith, where you fit and take them off
namespace blocki {
struct AttDef { int m; int slot; const char* n; const char* t; float z0, z1; bool magn; };
static const AttDef ATTS[14] = {
  {611, 0, "منظار نقطة حمراء", "تصويب أسرع وأوضح · ×1", 1.25f, 1.25f, false},
  {612, 0, "منظار هولوغرافي", "حلقة ونقطة · ×1", 1.3f, 1.3f, false},
  {613, 0, "منظار ACOG ×4", "تكبير ×4 · شيفرون مع خطوط مسافة", 4, 4, true},
  {614, 0, "منظار قنص 4-12×", "تكبير متغير (عجلة الماوس وأنت تصوّب)", 4, 12, true},
  {615, 1, "كاتم صوت", "صوت أخف بكثير · بدون لهب", 0, 0, false},
  {616, 1, "معوّض ارتداد", "ارتداد رأسي أقل بـ 25%", 0, 0, false},
  {617, 1, "مخفي لهب", "لهب أقل يحجب النظر · ارتداد أقل قليلًا", 0, 0, false},
  {618, 2, "مقبض عمودي", "ارتداد أقل بـ 18% · ثبات عند الرمي من الورك", 0, 0, false},
  {619, 2, "مقبض مائل", "التصويب أسرع بـ 25% · ارتداد أقل قليلًا", 0, 0, false},
  {620, 2, "حامل ثنائي", "وأنت جالس (Shift): ارتداد أقل بـ 65%", 0, 0, false},
  {621, 3, "ليزر تصويب", "نقطة ليزر · الرمي من الورك أدق بـ 45% · L تشغيل / إطفاء", 0, 0, false},
  {622, 3, "كشاف تكتيكي", "يضيء قدامك بالليل والكهوف · L تشغيل / إطفاء", 0, 0, false},
  {623, 4, "مخزن ممتد", "رصاص أكثر بـ 50% · تعبئة أبطأ قليلًا", 0, 0, false},
  {624, 4, "مخزن طبلي", "رصاص أكثر ×2.5 · أثقل: تصويب وتعبئة أبطأ", 0, 0, false}};
static const char* SLOT_N[5] = {"المنظار", "الفوهة", "تحت السبطانة", "الجانب", "المخزن"};
// what each kind of weapon takes (bits over ATTS), by class: pistol, magnum, smg, rifle, dmr, sniper, shotgun, lmg, launcher
#define AB(i) (1 << (i))
static const int ATT_FIT[14][5] = {
  {AB(0), AB(4) | AB(5), 0, AB(10) | AB(11), AB(12)},
  {AB(0), 0, 0, AB(10) | AB(11), 0},
  {AB(0) | AB(1) | AB(2), AB(4) | AB(5) | AB(6), AB(7) | AB(8), AB(10) | AB(11), AB(12) | AB(13)},
  {AB(0) | AB(1) | AB(2) | AB(3), AB(4) | AB(5) | AB(6), AB(7) | AB(8) | AB(9), AB(10) | AB(11), AB(12) | AB(13)},
  {AB(0) | AB(1) | AB(2) | AB(3), AB(4) | AB(5) | AB(6), AB(7) | AB(8) | AB(9), AB(10) | AB(11), AB(12)},
  {AB(0) | AB(2) | AB(3), AB(4) | AB(5), AB(9), 0, AB(12)},
  {AB(0) | AB(1), AB(5), AB(7) | AB(8), AB(10) | AB(11), 0},
  {AB(0) | AB(1) | AB(2) | AB(3), AB(4) | AB(5) | AB(6), AB(7) | AB(9), AB(10) | AB(11), 0},
  {0, 0, 0, 0, 0},
  {AB(0) | AB(1), 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}, {0, 0, 0, 0, 0}};   // bow, flame, toy, melee, thrown
#undef AB
bool Life::smithFits(int cls, int slot) const { return ATT_FIT[std::clamp(cls, 0, 13)][std::clamp(slot, 0, 4)] != 0; }
static int attIndexOf(int m) { for (int i = 0; i < 14; i++) if (ATTS[i].m == m) return i; return -1; }
static const ImU32 RC_COL[3] = {IM_COL32(232, 52, 42, 255), IM_COL32(56, 224, 90, 255), IM_COL32(17, 17, 17, 255)};
static const char* RC_N[3] = {"أحمر", "أخضر", "أسود"};

Life::GunState& Life::gunOf(const WeaponDef* wd) {
  GunState& g = guns_[wd->m];
  if (!g.init) { g.init = true; const int cls = std::clamp(wd->cls, 0, 13);   // from the factory: snipers come with their scope
    if (wd->scope && (ATT_FIT[cls][0] & (1 << 3))) { g.att[0] = 3; g.zoom = cls == 5 ? 8 : 6; } }
  return g;
}
int Life::gunCap(const WeaponDef* wd, const GunState& g) const { const int a = g.att[4]; return (int)std::lround(wd->mag * (a == 12 ? 1.5 : a == 13 ? 2.5 : 1.0)); }
Life::GStat Life::gstat(const WeaponDef* wd, const GunState& g) const {
  GStat o; o.zoom = wd->zoom; const int op = g.att[0], mz = g.att[1], un = g.att[2], sd = g.att[3], mg = g.att[4];
  if (op >= 0) { const AttDef& A = ATTS[op]; o.magn = A.magn; o.zoom = A.z1 > A.z0 ? std::clamp((float)(g.zoom ? g.zoom : A.z0), A.z0, A.z1) : std::max(wd->zoom, A.z0); if (A.magn) o.adsSpd *= .8f; }
  if (mz == 4) { o.snd = .28f; o.flash = 0; o.rec *= .95f; } else if (mz == 5) { o.rec *= .75f; o.flash = 1.2f; } else if (mz == 6) { o.flash = .3f; o.rec *= .94f; }
  if (un == 7) { o.rec *= .82f; o.hip *= .88f; } else if (un == 8) { o.adsSpd *= 1.25f; o.rec *= .92f; } else if (un == 9) { if (io_.sneak) o.rec *= .35f; else o.adsSpd *= .9f; }
  if (sd == 10 && g.dev) o.hip *= .55f;
  if (mg == 12) o.rel = 1.12f; else if (mg == 13) { o.rel = 1.4f; o.adsSpd *= .8f; }
  return o;
}
bool Life::gunWheel(int dy) {
  const WeaponDef* wd = weapon(); if (!wd || ads_ < .5f) return false; GunState& g = gunOf(wd); if (g.att[0] != 3) return false;
  g.zoom = std::clamp((g.zoom ? g.zoom : 4) + (dy > 0 ? 1 : -1), 4, 12); sound("click", nullptr, .3f, 1.8f); return true;
}

// the gunsmith: the weapon side-on (drawn from its kind, with the parts on it), a row per slot, the adjustments, the sums
void Life::drawSmith(ImDrawList* dl, const ImVec2& S, float K) {
  const WeaponDef* wd = weapon(); if (!wd || wd->launcher) { smOpen = false; return; }
  K = std::min(K, S.y / 760.f); ImFont* bf = bodyFont(); ImGuiIO& io = ImGui::GetIO(); const bool click = ImGui::IsMouseClicked(0); const ImVec2 mp = io.MousePos;
  auto in = [&](ImVec2 a, ImVec2 b) { return mp.x >= a.x && mp.x < b.x && mp.y >= a.y && mp.y < b.y; };
  auto text = [&](const std::string& s0, float sz, ImVec2 a, ImU32 col, float al = 0) { const std::string s = pge::visualText(s0); const ImVec2 ts = bf->CalcTextSizeA(sz, FLT_MAX, 0, s.c_str()); a.x -= ts.x * al; dl->AddText(bf, sz, a, col, s.c_str()); return ts.x; };
  GunState& g = gunOf(wd); const int cls = std::clamp(wd->cls, 0, 13); const bool sv = P.mode == Mode::Survival;
  const float W = 860 * K, x0 = S.x / 2 - W / 2, x1 = x0 + W; float y = S.y / 2 - 360 * K;
  dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, 150)); dl->AddRectFilled({x0, y}, {x1, y + 720 * K}, IM_COL32(18, 20, 24, 244), 10 * K);
  text(wd->name, 24 * K, {x1 - 22 * K, y + 14 * K}, IM_COL32(255, 207, 74, 255), 1); text(std::string(wd->clsName) + " · تخصيص السلاح", 14 * K, {x1 - 22 * K, y + 46 * K}, IM_COL32(190, 190, 190, 255), 1);
  { const ImVec2 a(x0 + 16 * K, y + 14 * K), b(x0 + 52 * K, y + 50 * K); const bool h = in(a, b); dl->AddRectFilled(a, b, h ? IM_COL32(200, 60, 50, 255) : IM_COL32(60, 60, 60, 255), 6 * K); dl->AddLine({a.x + 11 * K, a.y + 11 * K}, {b.x - 11 * K, b.y - 11 * K}, IM_COL32(255, 255, 255, 255), 2.5f * K); dl->AddLine({b.x - 11 * K, a.y + 11 * K}, {a.x + 11 * K, b.y - 11 * K}, IM_COL32(255, 255, 255, 255), 2.5f * K); if (h && click) { smOpen = false; return; } }
  // the weapon, side-on: muzzle to the left
  { const float gx1 = x1 - 150 * K, gy = y + 150 * K, s = K * 1.15f; const float bl = cls == 0 || cls == 1 ? 70 : cls == 2 ? 120 : cls == 6 ? 200 : cls == 5 ? 250 : cls == 4 ? 220 : 190;
    const float rl = cls == 0 || cls == 1 ? 110 : cls == 2 ? 150 : 190, gx0 = gx1 - (rl + bl) * s; const ImU32 B = IM_COL32(40, 43, 48, 255), H = IM_COL32(74, 79, 86, 255), D = IM_COL32(22, 23, 26, 255);
    auto R = [&](float ax, float ay, float bx, float by, ImU32 c) { dl->AddRectFilled({gx0 + ax * s, gy + ay * s}, {gx0 + bx * s, gy + by * s}, c, 2 * s); };
    const float rx = bl;   // the receiver starts after the barrel
    R(0, -8, bl, 2, D); R(rx, -22, rx + rl, 14, B); R(rx, -22, rx + rl, -18, H);   // barrel, receiver
    if (cls >= 2) { R(rx - 60, -16, rx, 10, B); }   // handguard
    if (cls == 0 || cls == 1) { R(rx + rl - 40, 14, rx + rl - 8, 70, B); R(rx + 5, -26, rx + rl, -14, H); }   // the grip and the slide of a pistol
    else { R(rx + rl - 70, 14, rx + rl - 45, 66, B); R(rx + rl, -18, rx + rl + 90, 8, B); R(rx + rl + 60, -18, rx + rl + 90, 30, B); }   // pistol grip, stock
    // the magazine
    const int mg = g.att[4]; if (cls == 6) R(rx - 60, 10, rx + 20, 18, D); else if (mg == 13) { dl->AddCircleFilled({gx0 + (rx + rl * .4f) * s, gy + 46 * s}, 30 * s, B); dl->AddCircleFilled({gx0 + (rx + rl * .4f) * s, gy + 46 * s}, 20 * s, H); }
    else if (cls == 0 || cls == 1) { if (mg == 12) R(rx + rl - 38, 68, rx + rl - 10, 92, D); }
    else R(rx + rl * .3f, 14, rx + rl * .3f + 26, mg == 12 ? 92 : 62, D);
    // the parts
    const int op = g.att[0], mz = g.att[1], un = g.att[2], sd = g.att[3]; const ImU32 red = RC_COL[g.rc];
    if (op == 0) { R(rx + 40, -40, rx + 80, -22, B); dl->AddCircleFilled({gx0 + (rx + 60) * s, gy - 31 * s}, 3 * s, red); }
    else if (op == 1) { R(rx + 30, -46, rx + 90, -22, B); dl->AddRectFilled({gx0 + (rx + 38) * s, gy - 42 * s}, {gx0 + (rx + 82) * s, gy - 26 * s}, IM_COL32(106, 144, 176, 200)); }
    else if (op == 2) { R(rx + 20, -48, rx + 110, -22, B); R(rx + 100, -52, rx + 118, -20, B); }
    else if (op == 3) { R(rx - 10, -50, rx + 150, -34, B); R(rx - 24, -54, rx + 4, -30, B); R(rx + 136, -56, rx + 166, -28, B); R(rx + 40, -34, rx + 50, -22, D); R(rx + 100, -34, rx + 110, -22, D); }
    else if (cls >= 2) { R(rx + 6, -30, rx + 14, -22, D); R(rx + rl - 14, -30, rx + rl - 6, -22, D); }   // iron sights
    if (mz == 4) R(-70, -11, 4, 5, B); else if (mz == 5) { R(-28, -12, 2, 6, H); } else if (mz == 6) R(-24, -10, 2, 4, H);
    if (un == 7) R(rx - 40, 10, rx - 24, 52, B); else if (un == 8) { R(rx - 50, 10, rx - 14, 22, B); R(rx - 50, 22, rx - 38, 36, B); } else if (un == 9) { R(rx - 46, 10, rx - 38, 64, B); R(rx - 30, 10, rx - 22, 64, B); }
    if (sd == 10) { R(rx - 56, -10, rx - 22, 4, B); if (g.dev) dl->AddLine({gx0 + (rx - 56) * s, gy - 3 * s}, {gx0 - 80 * s, gy - 3 * s}, IM_COL32(255, 40, 30, 200), 1.5f * s); }
    else if (sd == 11) { R(rx - 60, -12, rx - 20, 6, B); R(rx - 64, -14, rx - 56, 8, IM_COL32(244, 239, 200, 255)); }
  }
  // a row per slot: «none» and each part that fits; survival: how many you carry
  float ry = y + 250 * K; std::string tip;
  for (int sl = 0; sl < 5; sl++) { const int fit = ATT_FIT[cls][sl]; if (!fit) continue;
    text(SLOT_N[sl], 15 * K, {x1 - 22 * K, ry + 12 * K}, IM_COL32(255, 207, 74, 255), 1);
    float bx = x1 - 140 * K; const float bh = 40 * K;
    auto chip = [&](int ai, const std::string& label, const std::string& sub, bool on, bool can) {
      const float tw = bf->CalcTextSizeA(12.5f * K, FLT_MAX, 0, pge::visualText(label).c_str()).x, w = std::max(80 * K, tw + (ai >= 0 ? 48 : 18) * K);
      const ImVec2 a(bx - w, ry), b(bx, ry + bh); const bool h = in(a, b);
      dl->AddRectFilled(a, b, on ? IM_COL32(255, 207, 74, 255) : h ? IM_COL32(70, 74, 82, 255) : IM_COL32(40, 43, 48, 255), 6 * K);
      if (!can && !on) dl->AddRectFilled(a, b, IM_COL32(0, 0, 0, 110), 6 * K);
      if (ai >= 0 && iconFn) iconFn(dl, ATTS[ai].m, {b.x - 36 * K, a.y + 5 * K}, {b.x - 6 * K, a.y + 35 * K});
      const ImU32 tc = on ? IM_COL32(20, 20, 20, 255) : IM_COL32(240, 240, 240, can ? 255 : 130);
      text(label, 12.5f * K, {b.x - (ai >= 0 ? 40 : 9) * K, a.y + 4 * K}, tc, 1); if (!sub.empty()) text(sub, 10.5f * K, {b.x - (ai >= 0 ? 40 : 9) * K, a.y + 22 * K}, tc, 1);
      if (h && ai >= 0) tip = ATTS[ai].t; bx -= w + 6 * K; return h && click; };
    if (chip(-1, sl == 0 ? "تصويب حديدي" : "بدون", "", g.att[sl] < 0, true) && g.att[sl] >= 0) {   // take it off: back to the bag
      const int old = g.att[sl]; g.att[sl] = -1; if (sv && P.inv.add(P.mode, ATTS[old].m, 1) < 1) P.dropAt(ATTS[old].m, 1, io_.pos + glm::dvec3(0, 1, 0));
      if (sl == 0) g.zoom = 0; if (sl == 4) { const int cap = gunCap(wd, g); if (g.mag > cap) { if (sv && wd->nAmmo) P.give(wd->ammo[std::clamp(g.loaded, 0, wd->nAmmo - 1)], g.mag - cap); g.mag = cap; } }
      sound("click", nullptr, .7f, .8f); }
    for (int ai = 0; ai < 14; ai++) { if (!(fit & (1 << ai))) continue; const bool on = g.att[sl] == ai; const int have = sv ? P.inv.count(ATTS[ai].m) : 1;
      if (chip(ai, ATTS[ai].n, on ? "مركّب" : sv ? "معك " + std::to_string(have) : "", on, have > 0) && !on) {
        if (have <= 0) { P.say(std::string("ما عندك ") + ATTS[ai].n + " · تنصنع على طاولة الأسلحة"); continue; }
        if (sv) P.inv.take(ATTS[ai].m, 1);
        const int old = g.att[sl]; if (old >= 0 && sv && P.inv.add(P.mode, ATTS[old].m, 1) < 1) P.dropAt(ATTS[old].m, 1, io_.pos + glm::dvec3(0, 1, 0));
        g.att[sl] = ai; if (sl == 0) g.zoom = ai == 3 ? (cls == 5 ? 8 : 6) : 0; if (sl == 3) g.dev = true;
        if (sl == 4) { const int cap = gunCap(wd, g); if (g.mag > cap) { if (sv && wd->nAmmo) P.give(wd->ammo[std::clamp(g.loaded, 0, wd->nAmmo - 1)], g.mag - cap); g.mag = cap; } }
        sound("click", nullptr, .9f, 1.4f); stat("attach"); } }
    ry += bh + 12 * K; }
  // adjustments: the scope's magnification, the reticle's colour, the laser / light switch
  { float ax = x1 - 22 * K; text("الضبط", 15 * K, {ax, ry + 10 * K}, IM_COL32(255, 207, 74, 255), 1); ax -= 118 * K;
    auto sb = [&](const std::string& t, bool on) { const float w = std::max(40 * K, bf->CalcTextSizeA(13 * K, FLT_MAX, 0, pge::visualText(t).c_str()).x + 18 * K); const ImVec2 a(ax - w, ry + 4 * K), b(ax, ry + 34 * K); const bool h = in(a, b);
      dl->AddRectFilled(a, b, on ? IM_COL32(255, 207, 74, 255) : h ? IM_COL32(70, 74, 82, 255) : IM_COL32(40, 43, 48, 255), 6 * K); text(t, 13 * K, {(a.x + b.x) / 2, a.y + 6 * K}, on ? IM_COL32(20, 20, 20, 255) : IM_COL32(240, 240, 240, 255), .5f); ax -= w + 6 * K; return h && click; };
    if (g.att[0] == 3) { if (sb("−", false)) g.zoom = std::max(4, (g.zoom ? g.zoom : 4) - 1); ax -= 2 * K; const float tw = text("×" + std::to_string(g.zoom ? g.zoom : 4), 15 * K, {ax, ry + 9 * K}, IM_COL32(255, 255, 255, 255), 1); ax -= tw + 8 * K; if (sb("+", false)) g.zoom = std::min(12, (g.zoom ? g.zoom : 4) + 1); ax -= 18 * K; }
    if (g.att[0] >= 0) { for (int i = 2; i >= 0; i--) if (sb(RC_N[i], g.rc == i)) g.rc = i; ax -= 18 * K; }
    if (g.att[3] >= 0) { if (sb(std::string(g.att[3] == 10 ? "الليزر: " : "الكشاف: ") + (g.dev ? "شغّال" : "طافي"), g.dev)) g.dev = !g.dev; }
    if (g.att[0] < 0 && g.att[3] < 0) text("ركّب منظار أو ليزر / كشاف عشان تضبطه", 13 * K, {x1 - 140 * K, ry + 10 * K}, IM_COL32(150, 150, 150, 255), 1);
    ry += 50 * K; }
  // what it adds up to
  { const GStat st = gstat(wd, g); auto pct = [](float v) { const int p = (int)std::lround((v - 1) * 100); return (p >= 0 ? "+" : "") + std::to_string(p) + "%"; };
    const std::string items[6] = {"الارتداد " + pct(st.rec), "دقة الورك " + pct(1 / st.hip), "سرعة التصويب " + pct(st.adsSpd), "التعبئة " + pct(st.rel), "المخزن " + std::to_string(gunCap(wd, g)), std::string("الصوت ") + (st.snd < .5f ? "مكتوم" : "عالي")};
    float sx = x1 - 22 * K; dl->AddRectFilled({x0 + 16 * K, ry}, {x1 - 16 * K, ry + 34 * K}, IM_COL32(30, 33, 38, 255), 6 * K);
    for (auto& it : items) { const float tw = text(it, 13.5f * K, {sx, ry + 8 * K}, IM_COL32(230, 230, 230, 255), 1); sx -= tw + 22 * K; }
    ry += 44 * K; }
  if (!tip.empty()) text(tip, 14 * K, {S.x / 2, ry}, IM_COL32(255, 230, 160, 255), .5f);
  text("عجلة الماوس وأنت تصوّب: تكبير منظار القنص · زر L: ليزر / كشاف · زر K: إغلاق", 12.5f * K, {S.x / 2, y + 690 * K}, IM_COL32(160, 160, 160, 255), .5f);
}
}  // namespace blocki
