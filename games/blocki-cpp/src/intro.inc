// ---- the start of the game (the original's boot and splash): a black boot screen — FALCON, the game, Premium Games and Premium
// Engine one after another — then the studio's splash: red, white pixel blocks fly in and build PREMIUM, STUDIO under it and a
// bar; a chime; it fades into the menu. A click skips. And the cartoon «THE LAST LAUGH» in the main menu's news card.
namespace {
struct Intro { float t = 0; int phase = 0; float out = 0; bool chimed = false; struct Cell { int c, r; float a, d, sp, del; }; std::vector<Cell> cells; int gw = 0; } g_intro;
std::unique_ptr<pge::Audio> g_menuAu;
pge::Audio* menuAudio() { if (!g_menuAu) { g_menuAu = std::make_unique<pge::Audio>(false); if (!g_menuAu->ok()) g_menuAu.reset(); } return g_menuAu.get(); }
void tone(float f0, float f1, float dur, float g, const char* w, float delay) { if (pge::Audio* a = menuAudio()) a->playDef(nlohmann::json{{"voices", {{{"type", w}, {"freq", {f0, f1}}, {"start", delay}, {"length", dur}, {"volume", g}, {"gain", {{"attack", .01}, {"decay", dur}, {"sustain", 0}}}}}}}, nlohmann::json{{"volume", 1}}); }
bool introOn() { return g_intro.phase < 2; }
bool introCovers() { return g_intro.phase < 2 && g_intro.out <= 0; }
void introSkip() { if (g_intro.phase == 0) { g_intro.phase = 1; g_intro.t = 0; } else if (g_intro.phase == 1 && g_intro.out <= 0) g_intro.out = .001f; }
// the falcon on its shield (the boot's mark)
void falcon(ImDrawList* dl, ImVec2 c, float s, int A) {
  auto P = [&](float x, float y) { return ImVec2(c.x + (x - 32) * s, c.y + (y - 36) * s); };
  const ImVec2 sh[] = {P(32, 3), P(59, 13), P(59, 35), P(55, 47), P(47, 58), P(32, 69), P(17, 58), P(9, 47), P(5, 35), P(5, 13)};
  dl->AddConvexPolyFilled(sh, 10, IM_COL32(13, 13, 15, A)); dl->AddPolyline(sh, 10, IM_COL32(217, 178, 95, A), ImDrawFlags_Closed, 3 * s);
  const ImVec2 bird[] = {P(47, 24), P(41, 17), P(32, 15), P(24, 19), P(20, 25), P(17, 33), P(18, 41), P(22, 48), P(27, 55), P(29, 45), P(25, 38), P(27, 32), P(33, 28), P(41, 31), P(50, 31), P(50, 27)};
  for (int i = 1; i < 15; i++) dl->AddTriangleFilled(P(30, 34), bird[i], bird[i + 1], IM_COL32(233, 233, 233, A)); dl->AddTriangleFilled(P(30, 34), bird[15], bird[0], IM_COL32(233, 233, 233, A));
  dl->AddTriangleFilled(P(41, 31), P(50, 31), P(44, 36), IM_COL32(217, 178, 95, A)); dl->AddCircleFilled(P(35, 26), 2.4f * s, IM_COL32(13, 13, 15, A));
}
void introDraw(ImDrawList* dl, ImVec2 S, float dt, bool ready) {
  Intro& I = g_intro; if (I.phase >= 2) return; I.t += dt; const float K = std::max(.6f, S.y / 720.f);
  if (ImGui::IsMouseClicked(0)) introSkip();
  auto text = [&](ImFont* f, const std::string& s, float sz, ImVec2 p, ImU32 col, float ax = .5f) { const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(sz, FLT_MAX, 0, v.c_str()); dl->AddText(f, sz, {p.x - ts.x * ax, p.y}, col, v.c_str()); return ts; };
  if (I.phase == 0) {   // the boot: black; each line comes up softly
    dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, 255)); auto al = [&](float at) { return (int)(255 * std::clamp((I.t - at) / .9f, 0.f, 1.f)); }; auto dy = [&](float at) { return 10 * K * (1 - std::clamp((I.t - at) / .9f, 0.f, 1.f)); };
    const float cx = S.x / 2, y1 = S.y * .3f, y2 = S.y * .42f, y3 = S.y * .66f;
    { const int A = al(.15f); falcon(dl, {cx - 90 * K, y1 + dy(.15f)}, .9f * K, A); text(bodyFont(), "F A L C O N", 24 * K, {cx - 50 * K, y1 - 22 * K + dy(.15f)}, IM_COL32(233, 233, 233, A), 0);
      text(bodyFont(), "محمي بنظام فالكون", 14 * K, {cx - 50 * K, y1 + 10 * K + dy(.15f)}, IM_COL32(217, 178, 95, A), 0); }
    { const int A = al(.75f); text(displayFont(), "BLOCK I", 110 * K, {cx, y2 + dy(.75f)}, IM_COL32(242, 242, 242, A)); }
    { const int A = al(1.35f); const float yy = y3 + dy(1.35f);
      dl->AddRectFilled({cx - 250 * K, yy}, {cx - 210 * K, yy + 30 * K}, IM_COL32(0, 0, 0, A), 5 * K); dl->AddRect({cx - 250 * K, yy}, {cx - 210 * K, yy + 30 * K}, IM_COL32(58, 58, 58, A), 5 * K);
      text(bodyFont(), "P", 18 * K, {cx - 236 * K, yy + 4 * K}, IM_COL32(255, 255, 255, A)); text(bodyFont(), "G", 18 * K, {cx - 222 * K, yy + 4 * K}, IM_COL32(255, 204, 31, A));
      const ImVec2 t1 = text(bodyFont(), "PREMIUM ", 16 * K, {cx - 200 * K, yy + 5 * K}, IM_COL32(233, 233, 233, A), 0); text(bodyFont(), "GAMES", 16 * K, {cx - 200 * K + t1.x, yy + 5 * K}, IM_COL32(217, 178, 95, A), 0);
      dl->AddLine({cx + 20 * K, yy}, {cx + 20 * K, yy + 28 * K}, IM_COL32(51, 51, 51, A), 1);
      dl->AddRectFilledMultiColor({cx + 50 * K, yy}, {cx + 80 * K, yy + 30 * K}, IM_COL32(10, 132, 255, A), IM_COL32(10, 132, 255, A), IM_COL32(0, 60, 150, A), IM_COL32(0, 60, 150, A)); text(bodyFont(), "PE", 13 * K, {cx + 65 * K, yy + 7 * K}, IM_COL32(255, 255, 255, A));
      const ImVec2 t2 = text(bodyFont(), "PREMIUM ", 16 * K, {cx + 92 * K, yy + 5 * K}, IM_COL32(233, 233, 233, A), 0); text(bodyFont(), "ENGINE", 16 * K, {cx + 92 * K + t2.x, yy + 5 * K}, IM_COL32(90, 169, 255, A), 0); }
    if (I.t > 4) { I.phase = 1; I.t = 0; } return; }
  // the splash: PREMIUM built of white pixel blocks that fly in from everywhere
  if (I.cells.empty()) { static const char* G[7][7] = {{"11110", "11110", "11111", "10001", "11111", "10001", "10001"}, {"10001", "10001", "10000", "11011", "00100", "10001", "11011"},
                                                       {"10001", "10001", "10000", "10101", "00100", "10001", "10101"}, {"11110", "11110", "11110", "10101", "00100", "10001", "10101"},
                                                       {"10000", "10100", "10000", "10001", "00100", "10001", "10001"}, {"10000", "10010", "10000", "10001", "00100", "10001", "10001"},
                                                       {"10000", "10001", "11111", "10001", "11111", "01110", "10001"}};   // P R E M I U M, row by row
    std::mt19937 r((unsigned)SDL_GetTicks()); std::uniform_real_distribution<float> U(0, 1);
    for (int L = 0; L < 7; L++) for (int row = 0; row < 7; row++) for (int c = 0; c < 5; c++) if (G[row][L][c] == '1') I.cells.push_back({L * 6 + c, row, U(r) * 6.28f, .6f + U(r) * .6f, (U(r) - .5f) * 12, (L * 6 + c) * .022f + U(r) * .25f});
    I.gw = 7 * 6 - 1; }
  float A = 1; if (I.out > 0) { I.out += dt; A = std::max(0.f, 1 - I.out / .75f); if (A <= 0) { I.phase = 2; return; } }
  const int a8 = (int)(255 * A); dl->AddRectFilled({0, 0}, S, IM_COL32(234, 74, 67, a8));
  const float ps = std::floor(std::min(S.x * .66f / I.gw, S.y * .2f / 7)), ox = (S.x - I.gw * ps) / 2, oy = S.y / 2 - 7 * ps * .75f;
  for (const auto& k : I.cells) { const float f = std::clamp((I.t - k.del) / .75f, 0.f, 1.f); if (f <= 0) continue; const float e = f < 1 ? 1 - std::pow(1 - f, 3) * (1 - f * 1.7f * (1 - f)) : 1;
    const float tx = ox + k.c * ps, ty = oy + k.r * ps, sx = tx + std::cos(k.a) * S.x * k.d, sy = ty + std::sin(k.a) * S.y * k.d, px = sx + (tx - sx) * e + ps / 2, py = sy + (ty - sy) * e + ps / 2;
    const float rot = (1 - e) * k.sp, sc = (.3f + .7f * std::min(1.f, f * 1.4f)) * ps * .49f; const int al = (int)(255 * std::min(1.f, f * 3) * A);
    auto R = [&](float x, float y) { return ImVec2(px + (x * std::cos(rot) - y * std::sin(rot)) * sc, py + (x * std::sin(rot) + y * std::cos(rot)) * sc); };
    dl->AddQuadFilled(R(-1, -1), R(1, -1), R(1, 1), R(-1, 1), IM_COL32(255, 255, 255, al));
    dl->AddQuadFilled(R(-1, .64f), R(1, .64f), R(1, 1), R(-1, 1), IM_COL32(120, 20, 20, al * 46 / 255)); dl->AddQuadFilled(R(.64f, -1), R(1, -1), R(1, 1), R(.64f, 1), IM_COL32(120, 20, 20, al * 46 / 255)); }
  if (I.t > 1.25f && !I.chimed) { I.chimed = true; tone(523, 523, .5f, .08f, "triangle", 0); tone(784, 784, .7f, .07f, "triangle", .12f); }
  if (I.t > 1.45f) { const float s = std::min(1.f, (I.t - 1.45f) / .6f); const float sp = 0.9f - .35f * std::min(1.f, (I.t - 1.45f) / .9f);   // STUDIO comes in, its letters close up
    const char* W = "STUDIO"; const float fs = std::max(16.f, ps * 1.1f); float w = 0; for (int i = 0; i < 6; i++) { char c[2] = {W[i], 0}; w += displayFont()->CalcTextSizeA(fs, FLT_MAX, 0, c).x + fs * sp; }
    float x = S.x / 2 - w / 2 + fs * sp / 2; const float y = S.y / 2 + 7 * ps * .25f + 18; for (int i = 0; i < 6; i++) { char c[2] = {W[i], 0}; dl->AddText(displayFont(), fs, {x, y}, IM_COL32(255, 255, 255, (int)(255 * s * A)), c); x += displayFont()->CalcTextSizeA(fs, FLT_MAX, 0, c).x + fs * sp; }
    const float bw = std::min(420.f * K, S.x * .6f), bx = S.x / 2 - bw / 2, by = S.y * .84f; const int ba = (int)(255 * std::min(1.f, (I.t - 1.45f) / .4f) * A);
    dl->AddRect({bx, by}, {bx + bw, by + 12}, IM_COL32(255, 255, 255, ba), 0, 0, 2); dl->AddRectFilled({bx + 4, by + 4}, {bx + 4 + (bw - 8) * std::min(ready ? 1.f : .9f, I.t / 3.4f), by + 8}, IM_COL32(255, 255, 255, ba)); }
  if (I.out <= 0 && I.t > 3.6f && (ready || I.t > 14)) I.out = .001f;
}

// ---- the cartoon in the menu
blocki::Cartoon g_cart; uint64_t g_cartTex = 0; bool g_cartBig = false; std::thread g_cartDlTh; std::atomic<double> g_cartDl{-1}; std::atomic<bool> g_cartDlDone{false};
bool g_cartNoDl = false, g_cartDlTried = false;
std::function<uint64_t(const uint8_t*, int, int)> g_texMake; std::function<void(uint64_t, const uint8_t*, int, int)> g_texUpd;
std::string cartFile(const std::string& prefDir) { const std::string p = pmsFile("story-01", "data/story/ep01.ts"); if (!p.empty()) return p; std::error_code ec; return std::filesystem::exists(prefDir + "ep01.ts", ec) ? prefDir + "ep01.ts" : ""; }
// every frame: load it (from the story's part, or the site's copy kept in the player's folder), the picture moves, the texture follows
void cartFrame(Menu& menu, double dt, bool onMain, const std::string& prefDir) {
  if (g_cart.state() == 0) { const std::string f = cartFile(prefDir);
    if (!f.empty()) g_cart.load(f);
    else if (!g_cartDlTh.joinable() && !g_cartDlTried && onMain && !g_cartNoDl) { g_cartDlTried = true; { g_cartDl = 0; g_cartDlTh = std::thread([prefDir]() {   // the site's copy (like the original streams it)
        auto r = pge::cloud::request("GET", "https://premiumstudiogames.github.io/media/blockfall/ep01.ts", {}, "", "", prefDir + "ep01.ts.part", &g_cartDl); std::error_code ec;
        if (r.ok()) std::filesystem::rename(prefDir + "ep01.ts.part", prefDir + "ep01.ts", ec); else std::filesystem::remove(prefDir + "ep01.ts.part", ec); g_cartDlDone = true; }); } } }
  if (g_cartDlDone && g_cartDlTh.joinable()) { g_cartDlTh.join(); g_cartDl = -1; }
  menu.cartProg = g_cartDl; menu.cartState = g_cart.state();
  if (g_cart.state() != 2) return;
  if (!g_cartTex) { g_cart.tick(1e-6); g_cartTex = g_texMake(g_cart.rgba.data(), g_cart.w, g_cart.h); menu.cartTex = g_cartTex; }   // its first picture: the slide can show
  if (menu.cartBigAsk) { menu.cartBigAsk = false; g_cartBig = true; g_cart.play(menuAudio(), true); }
  const bool show = g_cartBig || (onMain && menu.cartShown);
  if (!show) { if (g_cart.playing() && !g_cart.withSound()) g_cart.pause(); return; }
  if (!g_cart.playing() && !g_cartBig) g_cart.play(nullptr, false);
  if (g_cart.tick(dt) || !g_cartTex) { if (!g_cartTex) g_cartTex = g_texMake(g_cart.rgba.data(), g_cart.w, g_cart.h); else g_texUpd(g_cartTex, g_cart.rgba.data(), g_cart.w, g_cart.h); }
  menu.cartTex = g_cartTex;
}
void cartClose() { if (!g_cartBig) return; g_cartBig = false; g_cart.pause(); }
void cartToggle() { if (g_cart.playing()) g_cart.pause(); else g_cart.play(menuAudio(), true); }
// big: the picture fills the screen (in its 16:9), play / pause, the time, close (Esc)
void cartBigDraw(ImDrawList* dl, ImVec2 S) {
  if (!g_cartBig || !g_cartTex) return; const float K = std::max(.6f, S.y / 720.f); dl->AddRectFilled({0, 0}, S, IM_COL32(0, 0, 0, 255));
  const float ar = g_cart.w / (float)std::max(1, g_cart.h); float w = S.x, h = w / ar; if (h > S.y - 70 * K) { h = S.y - 70 * K; w = h * ar; } const ImVec2 a(S.x / 2 - w / 2, (S.y - 70 * K) / 2 - h / 2);
  dl->AddImage((ImTextureID)(intptr_t)g_cartTex, a, {a.x + w, a.y + h});
  const ImVec2 mp = ImGui::GetIO().MousePos; const bool click = ImGui::IsMouseClicked(0); const float by = S.y - 52 * K;
  auto btn = [&](ImVec2 p0, ImVec2 p1) { const bool o = mp.x >= p0.x && mp.x <= p1.x && mp.y >= p0.y && mp.y <= p1.y; dl->AddRectFilled(p0, p1, o ? IM_COL32(255, 255, 255, 60) : IM_COL32(255, 255, 255, 25), 6 * K); return o && click; };
  { const ImVec2 p0(24 * K, by), p1(64 * K, by + 36 * K); if (btn(p0, p1)) cartToggle(); const ImVec2 c((p0.x + p1.x) / 2, (p0.y + p1.y) / 2);
    if (g_cart.playing()) { dl->AddRectFilled({c.x - 8 * K, c.y - 9 * K}, {c.x - 3 * K, c.y + 9 * K}, IM_COL32(255, 255, 255, 255)); dl->AddRectFilled({c.x + 3 * K, c.y - 9 * K}, {c.x + 8 * K, c.y + 9 * K}, IM_COL32(255, 255, 255, 255)); }
    else dl->AddTriangleFilled({c.x - 6 * K, c.y - 10 * K}, {c.x - 6 * K, c.y + 10 * K}, {c.x + 10 * K, c.y}, IM_COL32(255, 255, 255, 255)); }
  { const ImVec2 p0(S.x - 64 * K, by), p1(S.x - 24 * K, by + 36 * K); if (btn(p0, p1)) cartClose(); const ImVec2 c((p0.x + p1.x) / 2, (p0.y + p1.y) / 2);
    dl->AddLine({c.x - 8 * K, c.y - 8 * K}, {c.x + 8 * K, c.y + 8 * K}, IM_COL32(255, 255, 255, 255), 2.5f * K); dl->AddLine({c.x + 8 * K, c.y - 8 * K}, {c.x - 8 * K, c.y + 8 * K}, IM_COL32(255, 255, 255, 255), 2.5f * K); }
  const float x0 = 80 * K, x1 = S.x - 200 * K, L = (float)std::max(1.0, g_cart.length()), f = std::clamp((float)g_cart.time() / L, 0.f, 1.f);
  dl->AddRectFilled({x0, by + 15 * K}, {x1, by + 21 * K}, IM_COL32(255, 255, 255, 50), 3 * K); dl->AddRectFilled({x0, by + 15 * K}, {x0 + (x1 - x0) * f, by + 21 * K}, IM_COL32(234, 74, 67, 255), 3 * K);
  char b[48]; const int t = (int)g_cart.time(), l = (int)g_cart.length(); std::snprintf(b, sizeof b, "%d:%02d / %d:%02d", t / 60, t % 60, l / 60, l % 60); dl->AddText(bodyFont(), 15 * K, {x1 + 14 * K, by + 8 * K}, IM_COL32(230, 230, 230, 255), b);
  const std::string tt = pge::visualText("THE LAST LAUGH · الحلقة 1"); dl->AddText(bodyFont(), 16 * K, {24 * K, 18 * K}, IM_COL32(255, 255, 255, 200), tt.c_str());
}
}  // namespace
