// ---- engines' mods (the original's engine mod slots: modEngine, engineHP, normMd): holding a turbo, a supercharger, a manifold, a radiator, an exhaust,
// a gearbox, a boat drive, a boat propeller or an engine battery, the right button on an engine mounts it in its place, the left takes it off (the
// same kind). A turbo needs a manifold on that side; a propeller needs the boat drive. Power: each turbo adds less than the one before (12 % × 0.94ⁿ),
// each supercharger 15 %, the exhaust 5 %. Without a gearbox a built vehicle doesn't move; a radiator keeps the engine cool. Included by life.cpp.
namespace blocki {
static std::string fmtHP(int n) { std::string s = std::to_string(n); for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ","); return s + " حصان"; }
static int modKind(int h) { switch (h) { case 43: return 't'; case 44: return 's'; case 45: return 'h'; case 55: return 'r'; case 56: return 'x'; case 57: case 58: case 704: return 'g'; case 701: case 702: case 703: return 'p'; case 706: return 'b'; default: return 0; } }
std::string Life::engInfo(int m, const EngMd& d) const {
  const EngHP H = engHP(m, d); std::string s = MAT_NAME[m]; if (engElec(m)) return s;
  s += " · " + fmtHP(H.total); if (H.turbo + H.sup) s += " (+" + std::to_string(H.turbo + H.sup) + ")";
  if (H.nt) s += " · تيربو ×" + std::to_string(H.nt); if (H.ns) s += " · سوبر تشارجر ×" + std::to_string(H.ns); if (d.h[0] || d.h[1]) s += " · مشعب ×" + std::to_string(d.h[0] + d.h[1]);
  if (d.r) s += " · رديتر"; if (d.x) s += " · بوري"; s += d.g == 1 ? " · قير عادي" : d.g == 2 ? " · قير أوتوماتيك" : d.g == 3 ? " · جير قارب" : " · بلا قير";
  if (d.p) s += std::string(" · ") + MAT_NAME[d.p]; if (d.b) s += " · بطارية"; return s; }

bool Life::engModUse(const LifeIO& io, bool remove) {
  const int h = P.inv.hot[P.inv.sel], k = modKind(h); if (!k) return false;
  const Block* eb = aimOk ? W.blockAt(aimCell.x, aimCell.y, aimCell.z) : nullptr;
  if (!eb || !(engineHp(eb->m) > 0)) { if (remove) return false; P.say(std::string("وجّه العلامة إلى محرك لتركّب ") + MAT_NAME[h]); return true; }
  if (engElec(eb->m)) { P.say(k == 'b' || k == 'g' ? "المحرك الكهربائي ما يحتاجها" : "المحرك الكهربائي ما تنركّب عليه هذي القطعة"); return true; }
  const std::array<int, 3> key{eb->x, eb->y, eb->z}; EngMd d = emd_.count(key) ? emd_[key] : EngMd(); const int cyl = engCyl(eb->m), banks = cyl == 3 ? 1 : 2, per = cyl == 3 ? 3 : cyl / 2;
  const std::string name = k == 'g' ? (h == 57 ? "قير عادي" : h == 58 ? "قير أوتوماتيك" : "جير قارب") : MAT_NAME[h]; const bool sv = P.mode == Mode::Survival;
  auto done = [&](const std::string& what) { if (d.any()) emd_[key] = d; else emd_.erase(key); P.say(what + " · " + MAT_NAME[eb->m] + ": " + fmtHP(engHP(eb->m, d).total)); sound(remove ? "break" : "place", &io.eye, .6f, remove ? 1.3f : 1.6f); };
  if (remove) {   // the same kind, the last one put on
    bool ok = false;
    if (k == 't') { for (int i = banks * per - 1; i >= 0 && !ok; i--) if (d.t[i]) { d.t[i]--; ok = true; } }
    else if (k == 's') { for (int i = 1; i >= 0 && !ok; i--) if (d.s[i]) { d.s[i] = 0; ok = true; } }
    else if (k == 'h') { for (int i = banks - 1; i >= 0 && !ok; i--) if (d.h[i]) { bool tb = false; for (int q = i * per; q < i * per + per; q++) tb |= d.t[q] > 0; if (tb) { P.say("فكّ التيربو الموجود على هذا المشعب أولًا"); return true; } d.h[i] = 0; ok = true; } }
    else if (k == 'r') { ok = d.r; d.r = 0; } else if (k == 'x') { ok = d.x; d.x = 0; } else if (k == 'b') { ok = d.b; d.b = 0; }
    else if (k == 'g') { if (d.g == 3 && d.p) { P.say("فكّ المروحة من جير القارب أولًا"); return true; } const int back = d.g == 1 ? 57 : d.g == 2 ? 58 : d.g == 3 ? 704 : 0; ok = d.g != 0; d.g = 0; if (ok && sv) P.give(back, 1); if (ok) { done("فُكّ " + std::string(MAT_NAME[back])); return true; } }
    else if (k == 'p') { const int back = d.p; ok = d.p != 0; d.p = 0; if (ok && sv) P.give(back, 1); if (ok) { done("فُكّ " + std::string(MAT_NAME[back])); return true; } }
    if (!ok) { P.say("هذا المكان فارغ"); return true; } if (sv) P.give(h, 1); done("فُكّ " + name); return true; }
  // mount
  if (k == 't') { int best = -1; for (int b = 0; b < banks; b++) if (d.h[b]) for (int i = b * per; i < b * per + per; i++) if (d.t[i] < 2 && (best < 0 || d.t[i] < d.t[best])) best = i;
    if (best < 0) { bool any = false; for (int b = 0; b < banks; b++) any |= d.h[b] != 0; P.say(any ? "المشعب مليان تيربو (اثنين فوق كل أسطوانة)" : "ركّب «مشعب متعدد المخارج» على جانب المحرك أولًا، ثم ركّب التيربو عليه"); return true; }
    d.t[best]++; if (sv) P.inv.take(h, 1); done(d.t[best] == 2 ? "رُكّب تيربو فوق تيربو" : "رُكّب تيربو"); return true; }
  if (k == 's') { if (d.s[0] && d.s[1]) { P.say("فيه سوبر تشارجر اثنين، وهذا الحد"); return true; } d.s[d.s[0] ? 1 : 0] = 1; if (sv) P.inv.take(h, 1); done("رُكّب سوبر تشارجر"); return true; }
  if (k == 'h') { int b = -1; for (int i = 0; i < banks && b < 0; i++) if (!d.h[i]) b = i; if (b < 0) { P.say("المشعب مركّب هنا من قبل"); return true; } d.h[b] = 1; if (sv) P.inv.take(h, 1);
    done("رُكّب مشعب متعدد المخارج: صار هذا الجانب جاهزًا لـ " + std::to_string(per) + " تيربو"); return true; }
  if (k == 'r') { if (d.r) { P.say("الرديتر مركّب"); return true; } d.r = 1; if (sv) P.inv.take(h, 1); done("رُكّب رديتر"); return true; }
  if (k == 'x') { if (d.x) { P.say("البوري مركّب"); return true; } d.x = 1; if (sv) P.inv.take(h, 1); done("رُكّب بوري"); return true; }
  if (k == 'b') { if (d.b) { P.say("المحرك فيه بطارية"); return true; } d.b = 1; if (sv) P.inv.take(h, 1); done("رُكّبت بطارية محرك"); return true; }
  if (k == 'g') { if (d.g) { P.say("المحرك فيه قير، فكّه أولًا لتركّب نوعًا آخر"); return true; } d.g = h == 57 ? 1 : h == 58 ? 2 : 3; if (sv) P.inv.take(h, 1); done("رُكّب " + name); return true; }
  if (k == 'p') { if (d.g != 3) { P.say("ركّب «جير قارب» على المحرك أولًا، ثم ركّب المروحة عليه"); return true; } if (d.p) { P.say("الجير عليه مروحة، فكّها أولًا لتركّب نوعًا آخر"); return true; }
    d.p = h; if (sv) P.inv.take(h, 1); done("رُكّب " + name); return true; }
  return false; }

// a mod's entry whose engine went away (broken, blown up): its parts drop there; the moving lift's load keeps its own
void Life::engModTick(double dt) {
  emdSweepT_ -= (float)dt; if (emdSweepT_ > 0) return; emdSweepT_ = .5f;
  for (auto it = emd_.begin(); it != emd_.end();) { const auto& k = it->first; if (!W.chunkAt(k[0], k[2])) { ++it; continue; }
    bool carried = false; if (lm_.on) for (auto& q : lm_.list) if (q.x == k[0] && q.y == k[1] && q.z == k[2]) carried = true;
    const Block* b = W.blockAt(k[0], k[1], k[2]); if (carried || (b && b->x == k[0] && b->y == k[1] && b->z == k[2] && engineHp(b->m) > 0)) { ++it; continue; }
    if (P.mode == Mode::Survival) { const EngMd& d = it->second; const glm::dvec3 at((k[0] + .5) * C, (k[1] + .5) * C, (k[2] + .5) * C); const int nt = engTurbos(d);
      if (nt) P.dropAt(43, nt, at); if (d.s[0] + d.s[1]) P.dropAt(44, d.s[0] + d.s[1], at); if (d.h[0] + d.h[1]) P.dropAt(45, d.h[0] + d.h[1], at); if (d.r) P.dropAt(55, 1, at); if (d.x) P.dropAt(56, 1, at);
      if (d.g) P.dropAt(d.g == 1 ? 57 : d.g == 2 ? 58 : 704, 1, at); if (d.p) P.dropAt(d.p, 1, at); if (d.b) P.dropAt(706, 1, at); }
    it = emd_.erase(it); } }

// where each mod sits on an engine (its bottom centre, in the engine's size; the original's slotDefs), drawn with the mod's own model
static void engModParts(int m, const EngMd& d, const std::function<void(int, glm::vec3, float, float)>& put) {
  const int cyl = engCyl(m); if (!cyl) return; const int banks = cyl == 3 ? 1 : 2, per = cyl == 3 ? 3 : cyl / 2; const float ts = cyl >= 20 ? .13f : cyl >= 12 ? .17f : cyl >= 8 ? .2f : cyl >= 6 ? .24f : .28f;
  for (int b = 0; b < banks; b++) { const float side = banks == 1 ? 1.f : (b ? 1.f : -1.f);
    if (d.h[b]) put(45, glm::vec3(side * .47f, .3f, 0), .3f, side > 0 ? 0.f : 3.14159f);
    for (int i = 0; i < per; i++) { const float z = per == 1 ? 0 : -.3f + i * (.6f / (per - 1)); for (int k = 0; k < d.t[b * per + i]; k++) put(43, glm::vec3(side * .6f, .3f + k * ts * 1.1f, z), ts * 1.1f, side > 0 ? 0.f : 3.14159f); } }
  for (int i = 0; i < 2; i++) if (d.s[i]) put(44, glm::vec3(0, .7f, i ? .19f : -.17f), .34f, 0);
  if (d.r) put(55, glm::vec3(0, .05f, -.62f), .55f, 0); if (d.x) put(56, glm::vec3(.37f, .02f, .8f), .3f, 0);
  if (d.g) put(d.g == 1 ? 57 : d.g == 2 ? 58 : 704, glm::vec3(0, .1f, .62f), .4f, 0); if (d.p) put(d.p, glm::vec3(0, -.35f, 1.f), .45f, 0); if (d.b) put(706, glm::vec3(-.34f, .45f, -.4f), .3f, 0); }
// the mods' own shapes (their models in the original: turboBaked, superBaked, headerBaked, radBaked, exhBaked, gboxBaked), in a 1-unit box at M's bottom centre;
// the boat drive, its propellers and the battery have models of their own
static void modShape(CpuPart& cp, int m, const glm::mat4& M0, float e) {
  const glm::mat4 M = M0 * glm::scale(glm::mat4(1), glm::vec3(e)); auto B = [&](float x, float y, float z, float w, float h, float d, uint32_t c) { cbox(cp, {x, y, z}, {w, h, d}, c, M); };
  switch (m) {
    case 43: B(-.2f, .03f, 0, .22f, .06f, .22f, 0x6e5a4a); B(-.2f, .17f, 0, .1f, .24f, .1f, 0x6e5a4a); B(-.2f, .42f, 0, .22f, .38f, .38f, 0x6e5a4a); B(-.33f, .42f, 0, .06f, .24f, .24f, 0x2a2a2a);
      B(0, .42f, 0, .16f, .17f, .17f, 0x8a8f95); B(.2f, .42f, 0, .22f, .44f, .44f, 0xc9ced3); B(.36f, .42f, 0, .12f, .28f, .28f, 0xc9ced3); B(.43f, .42f, 0, .02f, .22f, .22f, 0x1a1a1a); B(.24f, .72f, -.14f, .1f, .24f, .1f, 0xc9ced3); break;
    case 44: B(0, .04f, 0, .7f, .08f, .62f, 0x2a2a2a); B(0, .26f, 0, .6f, .36f, .5f, 0x8a8f95); for (int i = 0; i < 7; i++) B(-.24f + i * .08f, .47f, 0, .04f, .06f, .46f, 0xc9ced3);
      B(0, .5f, 0, .5f, .04f, .4f, 0xc8281e); B(0, .6f, 0, .3f, .16f, .22f, 0xd8dde2); B(0, .72f, 0, .2f, .08f, .2f, 0x222222); B(0, .3f, -.29f, .28f, .28f, .06f, 0x6a6f75); break;
    case 45: B(0, 0, 0, .06f, .08f, .8f, 0x7a6655); for (int i = 0; i < 6; i++) { const float z = -.33f + i * .132f; B(-.07f, .04f, z, .12f, .04f, .04f, 0x7a6655); B(-.13f, .06f, z, .04f, .06f, .06f, 0x2a2a2a); } B(.02f, .08f, 0, .1f, .12f, .1f, 0xd8dde2); break;
    case 55: B(0, .3f, -.05f, .86f, .5f, .06f, 0x2a2a2a); for (int i = 0; i < 14; i++) B(0, .08f + i * .032f, -.05f, .8f, .012f, .05f, 0xc9ced3); B(0, .31f, .0f, .5f, .46f, .03f, 0x222222); B(0, .31f, .03f, .36f, .36f, .01f, 0x333333); break;
    case 56: B(0, .1f, 0, .1f, .1f, .9f, 0xa8adb2); B(0, .1f, .5f, .16f, .16f, .1f, 0xd8dde2); B(0, .1f, .56f, .1f, .1f, .02f, 0x111111); break;
    case 57: case 58: B(0, .25f, 0, .5f, .4f, .5f, 0x5d6166); for (int i = 0; i < 4; i++) B(0, .12f + i * .09f, .26f, .46f, .02f, .02f, 0x3a3d41); B(0, .48f, 0, .3f, .06f, .3f, 0x3a3d41);
      if (m == 57) { B(0, .62f, 0, .04f, .22f, .04f, 0x111111); B(0, .75f, 0, .09f, .09f, .09f, 0x111111); } else B(0, .46f, .26f, .4f, .06f, .01f, 0xc8281e); break;
    default: buildModelAt(cp, m, M0, e); } }
void Life::engModDraw(CpuPart& cp) {
  for (auto& [k, d] : emd_) { const Block* b = W.blockAt(k[0], k[1], k[2]); if (!b || b->hid || engineHp(b->m) <= 0) continue; const glm::dvec3 c((b->x + b->s * .5) * C, b->y * C, (b->z + b->s * .5) * C);
    if (glm::length(c - io_.eye) > 80) continue; const float e = (float)(b->s * C); const float ry = (b->r & 3) * 1.5707963f;
    const glm::mat4 M = glm::translate(glm::mat4(1), relA(c)) * glm::rotate(glm::mat4(1), ry, glm::vec3(0, 1, 0));
    engModParts(b->m, d, [&](int mm, glm::vec3 p, float sz, float rot) { modShape(cp, mm, M * glm::translate(glm::mat4(1), p * e) * glm::rotate(glm::mat4(1), rot, glm::vec3(0, 1, 0)), sz * e); }); } }
void Life::engModOnCar(const Car& c, CpuPart& cp, const glm::mat4& Mb) {
  for (auto& q : c.parts) { if (!q.md.any()) continue; const glm::vec3 lc = q.lo + glm::vec3(q.W(), 0, q.D()) * .5f;
    const glm::mat4 M = Mb * glm::translate(glm::mat4(1), lc) * glm::rotate(glm::mat4(1), q.r * 1.5707963f, glm::vec3(0, 1, 0));
    engModParts(q.m, q.md, [&](int mm, glm::vec3 p, float sz, float rot) { modShape(cp, mm, M * glm::translate(glm::mat4(1), p * q.s) * glm::rotate(glm::mat4(1), rot, glm::vec3(0, 1, 0)), sz * q.s); }); } }
// holding a mod and looking at an engine: what it has
void Life::engModHud(ImDrawList* dl, const ImVec2& S) {
  const int h = P.inv.hot[P.inv.sel]; if (!modKind(h) || !aimOk || driving()) return; const Block* b = W.blockAt(aimCell.x, aimCell.y, aimCell.z); if (!b || engineHp(b->m) <= 0) return;
  const auto it = emd_.find({b->x, b->y, b->z}); const std::string t = engInfo(b->m, it == emd_.end() ? EngMd() : it->second) + "   ·   يمين: ركّب · يسار: فك";
  const std::string v = pge::visualText(t); ImFont* f = ImGui::GetFont(); const float fs = 15 * S.y / 720.f; const ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, v.c_str());
  const ImVec2 a(S.x / 2 - ts.x / 2 - 12, S.y * .62f), bb(S.x / 2 + ts.x / 2 + 12, S.y * .62f + ts.y + 10); dl->AddRectFilled(a, bb, IM_COL32(0, 0, 0, 170), 6); dl->AddText(f, fs, ImVec2(a.x + 12, a.y + 5), IM_COL32(120, 255, 150, 255), v.c_str()); }
}  // namespace blocki
