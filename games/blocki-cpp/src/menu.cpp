// BLOCK I (C++): the menus. See menu.h.
#include "i18.h"
#include "menu.h"
#include "devinv.h"
#include "mat_names.h"
#include "mats_data.h"
#include "life.h"

#include <SDL.h>

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "arabic.h"
#include "ui_style.h"
#include "story_data.h"
#include <nlohmann/json.hpp>
#include <map>
#include "mat_names.h"

namespace blocki {
// where the pointer is, from SDL's own window-relative position (Dear ImGui's "global mouse" fallback can be off on
// high-DPI Windows screens: clicks then miss the buttons)
static ImVec2 mouseNow() { int x = 0, y = 0; SDL_GetMouseState(&x, &y); return ImVec2((float)x, (float)y); }

ImFont* bodyFont() { if (ImFont* f = pge::gameFont("body")) return f; ImFontAtlas* a = ImGui::GetIO().Fonts; return a->Fonts.Size > 1 ? a->Fonts[1] : a->Fonts[0]; }
ImFont* displayFont() { if (ImFont* f = pge::gameFont("display")) return f; return bodyFont(); }
static ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
static ImVec2 tsz(ImFont* f, float size, const std::string& v) { return f->CalcTextSizeA(size, FLT_MAX, 0, v.c_str()); }
// white text with the original's black outline (menus over the scene)
static void outlined(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const std::string& v, float o = 1.5f) {
  const ImU32 k = IM_COL32(0, 0, 0, (col >> 24) & 0xff);
  for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) if (dx || dy) dl->AddText(f, size, {p.x + dx * o, p.y + dy * o}, k, v.c_str());
  dl->AddText(f, size, p, col, v.c_str());
}

// ---------------------------------------------------------------- settings and worlds on disk
bool loadSettings(const std::string& file, Settings& s) {
  std::ifstream in(file); if (!in) return false; std::string k;
  while (in >> k) { auto& r = s.rpg;
    if (k == "viewR") in >> s.viewR; else if (k == "preset") in >> s.preset; else if (k == "fov") in >> s.fov; else if (k == "fullscreen") in >> s.fullscreen;
    else if (k == "shadows") in >> s.shadows; else if (k == "clouds") in >> s.clouds; else if (k == "sens") in >> s.sens; else if (k == "volMaster") in >> s.volMaster; else if (k == "volSfx") in >> s.volSfx; else if (k == "volMusic") in >> s.volMusic; else if (k == "ash") in >> s.ash; else if (k == "diff") in >> s.diff; else if (k == "lang") in >> s.lang; else if (k == "dev") in >> s.dev; else if (k == "invertY") in >> s.invertY; else if (k == "cinematic") in >> s.cinematic; else if (k == "backend") in >> s.backend; else if (k == "mapAll") in >> s.mapAll; else if (k == "mapMini") in >> s.mapMini; else if (k == "mapGlobe") in >> s.mapGlobe; else if (k == "mapRound") in >> s.mapRound; else if (k == "mapBeams") in >> s.mapBeams; else if (k == "mapSize") in >> s.mapSize; else if (k == "mapZoom") in >> s.mapZoom;
    else if (k == "rpg.on") in >> r.enabled; else if (k == "rpg.mode") in >> r.mode; else if (k == "rpg.sharp") in >> r.sharpness; else if (k == "rpg.neural") in >> r.neural;
    else if (k == "rpg.neuralK") in >> r.neuralStrength; else if (k == "rpg.dyn") in >> r.dynamicRes; else if (k == "rpg.fps") in >> r.targetFps; else if (k == "rpg.fg") in >> r.frameGen;
    else if (k == "rpg.stats") in >> r.showStats; else if (k == "ledC") in >> s.ledC; else if (k == "ledMode") in >> s.ledMode; else if (k == "ledB") in >> s.ledB; else if (k == "ledOn") in >> s.ledOn; else { std::string skip; std::getline(in, skip); } }
  s.ledMode = std::clamp(s.ledMode, 0, 4); s.ledB = std::clamp(s.ledB, 10, 100); s.ledC &= 0xffffff;
  s.viewR = std::clamp(s.viewR, 2, 100); s.preset = std::clamp(s.preset, 0, 2); s.fov = std::clamp(s.fov, 60, 110); s.sens = std::clamp(s.sens, 0.2f, 3.f); s.volMaster = std::clamp(s.volMaster, 0.f, 1.f); s.volSfx = std::clamp(s.volSfx, 0.f, 1.f); s.volMusic = std::clamp(s.volMusic, 0.f, 1.f);
  s.rpg.mode = std::clamp(s.rpg.mode, 0, 5); s.rpg.sharpness = std::clamp(s.rpg.sharpness, 0.f, 1.f); s.rpg.neuralStrength = std::clamp(s.rpg.neuralStrength, 0.f, 1.f); s.rpg.targetFps = std::clamp(s.rpg.targetFps, 30, 240);
  return true;
}
void saveSettings(const std::string& file, const Settings& s) {
  std::ofstream o(file); const auto& r = s.rpg;
  o << "mapAll " << s.mapAll << "\nmapMini " << s.mapMini << "\nmapGlobe " << s.mapGlobe << "\nmapRound " << s.mapRound << "\nmapBeams " << s.mapBeams << "\nmapSize " << s.mapSize << "\nmapZoom " << s.mapZoom << "\nviewR " << s.viewR << "\npreset " << s.preset << "\nfov " << s.fov << "\nfullscreen " << s.fullscreen << "\nshadows " << s.shadows << "\nclouds " << s.clouds << "\nsens " << s.sens << "\nvolMaster " << s.volMaster << "\nvolSfx " << s.volSfx << "\nvolMusic " << s.volMusic << "\nash " << s.ash << "\ndiff " << s.diff << "\nlang " << s.lang << "\ndev " << s.dev << "\ninvertY " << s.invertY << "\ncinematic " << s.cinematic << "\nbackend " << s.backend
    << "\nrpg.on " << r.enabled << "\nrpg.mode " << r.mode << "\nrpg.sharp " << r.sharpness << "\nrpg.neural " << r.neural << "\nrpg.neuralK " << r.neuralStrength << "\nrpg.dyn " << r.dynamicRes
    << "\nrpg.fps " << r.targetFps << "\nrpg.fg " << r.frameGen << "\nrpg.stats " << r.showStats << "\nledC " << s.ledC << "\nledMode " << s.ledMode << "\nledB " << s.ledB << "\nledOn " << s.ledOn << "\n";
}
bool readWorldInfo(const std::string& file, WorldInfo& w) {
  std::ifstream in(file, std::ios::binary); if (!in) return false; std::string line; std::getline(in, line); if (line.rfind("BLOCKI-CPP", 0) != 0) return false;
  w.file = file; int n = 0;
  while (std::getline(in, line) && n++ < 12) {
    if (line.rfind("name ", 0) == 0) w.name = line.substr(5);
    else if (line.rfind("seed ", 0) == 0) std::sscanf(line.c_str() + 5, "%d %d", &w.seed, &w.genv);
    else if (line.rfind("ear ", 0) == 0) w.earth = std::atoi(line.c_str() + 4) != 0;
    else if (line.rfind("meta ", 0) == 0) { char m = 's'; int lb = 0; long long c = 0, p = 0; std::sscanf(line.c_str() + 5, "%c %d %d %lld %lld", &m, &w.size, &lb, &c, &p); w.mode = m; w.lb = lb; w.created = c; w.played = p; } }
  if (w.name.empty()) w.name = "عالمي";
  return true;
}
std::vector<WorldInfo> listWorlds(const std::string& dir) {
  std::vector<WorldInfo> v; std::error_code ec;
  for (auto& e : std::filesystem::directory_iterator(dir, ec)) { if (e.path().extension() != ".sav") continue; WorldInfo w; if (readWorldInfo(e.path().string(), w)) v.push_back(w); }
  std::sort(v.begin(), v.end(), [](const WorldInfo& a, const WorldInfo& b) { return a.played > b.played; });
  return v;
}

// ---------------------------------------------------------------- the kit
void Menu::label(ImDrawList* dl, ImVec2 p, const std::string& t, float size, float align, ImU32 col) {
  const std::string v = pge::visualText(t); const ImVec2 s = tsz(bodyFont(), size * u_, v); outlined(dl, bodyFont(), size * u_, {p.x - s.x * align, p.y}, col, v, 1.2f * u_);
}
void Menu::title(ImDrawList* dl, ImVec2 disp, float y, const std::string& t) {
  const std::string v = pge::visualText(t); const float fs = 30 * u_; const ImVec2 s = tsz(displayFont(), fs, v); outlined(dl, displayFont(), fs, {disp.x / 2 - s.x / 2, y * u_}, rgb(255, 255, 255), v, 2 * u_);
}
bool Menu::button(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& lbl, BtnStyle st, bool enabled, int icon, bool on, float fs) {
  const bool h = enabled && hit(a, b); const float r = 0;
  ImU32 fill = st == GREEN ? rgb(61, 142, 58, 235) : st == YELLOW ? rgb(240, 192, 50, 245) : st == RED ? rgb(142, 61, 53, 225) : st == CHIP ? (on ? rgb(233, 234, 236) : rgb(85, 88, 94, 225)) : rgb(98, 100, 106, 225);
  if (h && st != YELLOW && !(st == CHIP && on)) fill = st == GREEN ? rgb(78, 165, 72, 240) : st == RED ? rgb(165, 72, 62, 235) : rgb(91, 96, 104, 240);
  if (h && st == YELLOW) fill = rgb(252, 208, 74, 250);
  if (!enabled) fill = (fill & 0x00ffffff) | (150u << 24);
  dl->AddRectFilled(a, b, fill, r); dl->AddRect(a, b, rgb(0, 0, 0, enabled ? 255 : 150), r, 0, 2 * u_);
  dl->AddLine({a.x + 2 * u_, a.y + 2 * u_}, {b.x - 2 * u_, a.y + 2 * u_}, rgb(255, 255, 255, enabled ? 60 : 25), 2 * u_);
  dl->AddLine({a.x + 2 * u_, b.y - 2.5f * u_}, {b.x - 2 * u_, b.y - 2.5f * u_}, rgb(0, 0, 0, enabled ? 70 : 30), 2.5f * u_);
  if (h) dl->AddRect({a.x + 2, a.y + 2}, {b.x - 2, b.y - 2}, rgb(255, 255, 255), 0, 0, 2);
  const float size = (fs > 0 ? fs : 17) * u_; const std::string v = pge::visualText(lbl); const ImVec2 s = tsz(bodyFont(), size, v);
  const ImU32 tc = st == YELLOW || (st == CHIP && on) ? rgb(37, 40, 44, enabled ? 255 : 140) : rgb(255, 255, 255, enabled ? 255 : 130);
  const float cy = (a.y + b.y) / 2 - s.y / 2;
  if (icon) {   // the original's small square icon at the left end; the label on the right
    const float isz = 14 * u_, ix = a.x + 16 * u_, iy = (a.y + b.y) / 2;
    if (icon == 1) dl->AddTriangleFilled({ix - isz * .35f, iy - isz * .45f}, {ix - isz * .35f, iy + isz * .45f}, {ix + isz * .45f, iy}, tc);
    else if (icon == 2) dl->AddRect({ix - isz * .35f, iy - isz * .45f}, {ix + isz * .35f, iy + isz * .45f}, tc, 0, 0, 1.5f * u_);
    else if (icon == 3) { dl->AddTriangleFilled({ix - isz * .45f, iy + isz * .05f}, {ix + isz * .45f, iy + isz * .05f}, {ix, iy - isz * .45f}, tc); dl->AddRectFilled({ix - isz * .45f, iy + isz * .2f}, {ix + isz * .45f, iy + isz * .4f}, tc); }
    else if (icon == 4) { dl->AddCircle({ix, iy}, isz * .32f, tc, 12, 2 * u_); for (int k = 0; k < 8; k++) { const float an = k * 0.785f; dl->AddLine({ix + std::cos(an) * isz * .32f, iy + std::sin(an) * isz * .32f}, {ix + std::cos(an) * isz * .5f, iy + std::sin(an) * isz * .5f}, tc, 2 * u_); } }
    else if (icon == 5) { dl->AddText(bodyFont(), 16 * u_, {ix - 7 * u_, iy - 10 * u_}, tc, "*"); }
    float tsz2 = size; { const float room = b.x - (ix + isz) - 10 * u_; if (s.x > room && room > 0) tsz2 = size * room / s.x; }   // a long label shrinks to fit its button (English is longer)
    const float tx = b.x - 18 * u_ - s.x * tsz2 / size; if (st == YELLOW) dl->AddText(displayFont(), size, {(a.x + b.x) / 2 - tsz(displayFont(), size, v).x / 2, cy}, tc, v.c_str());
    else dl->AddText(bodyFont(), tsz2, {i18En() ? ix + isz : std::max(tx, ix + isz), (a.y + b.y) / 2 - s.y * tsz2 / size / 2}, tc, v.c_str());   // English: the label beside its icon (left to right)
  } else dl->AddText(bodyFont(), size, {(a.x + b.x) / 2 - s.x / 2, cy}, tc, v.c_str());
  return h && click_;
}
int Menu::chips(ImDrawList* dl, ImVec2 a, float w, const std::vector<std::string>& opts, int cur) {
  const float gap = 6 * u_, h = 34 * u_; const int n = (int)opts.size(); const int per = n > 4 ? 3 : n; const float bw = (w - gap * (per - 1)) / per; int out = cur;
  for (int i = 0; i < n; i++) { const int r = i / per, c = i % per; const float x = i18En() ? a.x + c * (bw + gap) : a.x + w - (c + 1) * bw - c * gap, y = a.y + r * (h + gap);   // right to left (English: left to right)
    if (button(dl, {x, y}, {x + bw, y + h}, opts[i], CHIP, true, 0, i == cur, 15)) out = i; }
  return out;
}
bool Menu::slider(ImDrawList* dl, int id, ImVec2 a, float w, float& v, float lo, float hi, float step) {
  const float h = 26 * u_, cy = a.y + h / 2; const ImVec2 b(a.x + w, a.y + h);
  if (hit(a, b) && click_) dragSlider_ = id; if (!held_ && dragSlider_ == id) dragSlider_ = 0;
  const float old = v;
  if (dragSlider_ == id) { float t = std::clamp((mouse_.x - a.x) / w, 0.f, 1.f); v = lo + (hi - lo) * t; if (step > 0) v = std::round(v / step) * step; v = std::clamp(v, lo, hi); }
  const float t = (v - lo) / (hi - lo);
  dl->AddRectFilled({a.x, cy - 3 * u_}, {b.x, cy + 3 * u_}, rgb(40, 42, 46, 220)); dl->AddRectFilled({a.x, cy - 3 * u_}, {a.x + w * t, cy + 3 * u_}, rgb(255, 207, 74));
  const float kx = a.x + w * t; dl->AddRectFilled({kx - 7 * u_, a.y}, {kx + 7 * u_, b.y}, rgb(210, 212, 216)); dl->AddRect({kx - 7 * u_, a.y}, {kx + 7 * u_, b.y}, rgb(0, 0, 0), 0, 0, 2 * u_);
  return v != old;
}
void Menu::field(ImDrawList* dl, int id, ImVec2 a, ImVec2 b, std::string& text, const std::string& ph, size_t maxLen) {
  if (click_) { if (hit(a, b)) focus_ = id; else if (focus_ == id) focus_ = 0; }
  const bool f = focus_ == id;
  if (f) { ImGuiIO& io = ImGui::GetIO(); std::u32string u = pge::toU32(text);
    for (ImWchar c : io.InputQueueCharacters) if (c >= 32 && c != 127 && u.size() < maxLen) u.push_back((char32_t)c);
    if (ImGui::IsKeyPressed(ImGuiKey_Backspace, true) && !u.empty()) u.pop_back();
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) focus_ = 0;
    text = pge::toUtf8(u); }
  dl->AddRectFilled(a, b, rgb(0, 0, 0, 200)); dl->AddRect(a, b, f ? rgb(255, 255, 255) : rgb(160, 160, 160), 0, 0, 2 * u_);
  const float size = 16 * u_; const bool empty = text.empty(); const std::string v = pge::visualText(empty ? ph : text); const ImVec2 s = tsz(bodyFont(), size, v);
  const float tx = b.x - 10 * u_ - s.x, ty = (a.y + b.y) / 2 - s.y / 2;
  dl->PushClipRect(a, b, true); dl->AddText(bodyFont(), size, {tx, ty}, empty ? rgb(150, 150, 150) : rgb(255, 255, 255), v.c_str());
  if (f && std::fmod(t_, 1.0f) < 0.55f) { const float cx = empty ? b.x - 10 * u_ : tx - 2 * u_; dl->AddLine({cx, ty + 2 * u_}, {cx, ty + s.y - 2 * u_}, rgb(255, 255, 255), 1.5f * u_); }
  dl->PopClipRect();
}
// the sub-screens' background: dirt, darkened (the original's camera goes into the ground for them)
void Menu::dirt(ImDrawList* dl, ImVec2 disp) const {
  if (!icons) { dl->AddRectFilled({0, 0}, disp, rgb(60, 40, 25)); return; }
  const float ts = 216 * u_, AC = 30.f; const int t = 2; const ImVec2 u0((t % 30) / AC, (t / 30) / AC), u1((t % 30 + 1) / AC, (t / 30 + 1) / AC);
  for (float y = 0; y < disp.y; y += ts) for (float x = 0; x < disp.x; x += ts) dl->AddImage((ImTextureID)(intptr_t)icons, {x, y}, {x + ts, y + ts}, u0, u1, rgb(120, 120, 120));
  dl->AddRectFilled({0, 0}, disp, rgb(0, 0, 0, 70));
}
void Menu::logo(ImDrawList* dl, ImVec2 disp) {
  if (logoArt.w > 0) {   // the developer's drawn logo in place of the written one
    const float ps = std::floor(std::min(disp.x * .5f / logoArt.w, 110 * u_ / logoArt.h)), w = ps * logoArt.w, x0 = std::floor(disp.x / 2 - w / 2), y0 = 14 * u_;
    for (int yy = 0; yy < logoArt.h; yy++) for (int xx = 0; xx < logoArt.w; xx++) { const uint32_t v = logoArt.px[yy * logoArt.w + xx]; if ((v >> 24) < 128) continue; dl->AddRectFilled({x0 + xx * ps, y0 + yy * ps}, {x0 + (xx + 1) * ps, y0 + (yy + 1) * ps}, rgb((v >> 16) & 255, (v >> 8) & 255, v & 255)); }
    const std::string tg = pge::visualText("ابنِ · ركّب · انطلق"); const float gfs = 20 * u_; const ImVec2 gs = tsz(displayFont(), gfs, tg); const float bob = std::sin(t_ * 2.2f) * 0.04f + 1.f;
    outlined(dl, displayFont(), gfs * bob, {x0 + w - gs.x * bob * .9f, y0 + ps * logoArt.h - gs.y * .4f}, rgb(255, 222, 40), tg, 2 * u_); return; }
  const float cx = disp.x / 2, y = 26 * u_, fs = 58 * u_; const std::string t = "BLOCK I"; const ImVec2 s = tsz(displayFont(), fs, t);
  const std::string tag = "C++"; const float tfs = 22 * u_; const ImVec2 ts = tsz(displayFont(), tfs, tag); const float bw = ts.x + 20 * u_, bh = 36 * u_;
  const float total = bw + 14 * u_ + s.x, x0 = cx - total / 2;
  dl->AddRectFilled({x0, y + 4 * u_}, {x0 + bw, y + 4 * u_ + bh}, rgb(235, 235, 235)); dl->AddRect({x0, y + 4 * u_}, {x0 + bw, y + 4 * u_ + bh}, rgb(0, 0, 0), 0, 0, 3 * u_);
  dl->AddText(displayFont(), tfs, {x0 + 10 * u_, y + 4 * u_ + bh / 2 - ts.y / 2}, rgb(20, 20, 20), tag.c_str());
  outlined(dl, displayFont(), fs, {x0 + bw + 14 * u_, y - 6 * u_}, rgb(255, 255, 255), t, 3 * u_);
  const std::string tg = pge::visualText("ابنِ · ركّب · انطلق"); const float gfs = 20 * u_; const ImVec2 gs = tsz(displayFont(), gfs, tg);
  const float bob = std::sin(t_ * 2.2f) * 0.04f + 1.f;   // the yellow line pulses gently, like Minecraft's
  dl->AddText(displayFont(), gfs * bob, {cx - gs.x * bob / 2 + 20 * u_, y + 62 * u_}, rgb(255, 222, 40), tg.c_str());
}

void Menu::go(Scr s) { if (s == SET) setBack_ = scr; scr = s; fade_ = 0; focus_ = 0; renaming_ = confirmDel_ = false; listScroll_ = 0; if (s == NEWW) { nw_ = NewWorld(); nwTab_ = 0; nw_.name = "عالم " + std::to_string(worlds.size() + 1); } }

// ---------------------------------------------------------------- the main menu (#pMain): news, story, play and the 2-column buttons
void Menu::mainMenu(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  const float u = u_; const float L = 22 * u, R = 335 * u, M1 = 174 * u, M2 = 184 * u;
  // the news card: slides that change by themselves (smoothly)
  { const ImVec2 a(18 * u, 24 * u), b(336 * u, 160 * u); dl->AddRectFilled(a, b, rgb(16, 18, 22, 235)); dl->AddRect(a, b, rgb(0, 0, 0), 0, 0, 3 * u);
    struct Slide { const char* badge; const char* title; const char* sub; bool logo; };
    static const Slide S[3] = {{"جديد", "نظام RPG", "جرافيكس أقوى بالذكاء الاصطناعي", true}, {"BLOCK I C++", "Premium Engine", "نفس عالم الأصلية · أسرع وأجمل", false}, {"النجاة", "اصنع وابنِ", "طاولة الصناعة · الأفران · الصناديق", false}};
    const bool hasCart = cartState == 2 && cartTex; const int NS = hasCart ? 4 : 3; slide_ %= NS;   // the cartoon is the first slide once it's in (it stays longer)
    slideT_ += 1.f / 60; if (slideT_ > ((hasCart && slide_ == 0) ? 18 : 6)) { slideT_ = 0; slide_ = (slide_ + 1) % NS; }
    cartShown = hasCart && slide_ == 0;
    if (cartShown) { const float al = std::min(1.f, slideT_ / 0.5f); const int A = (int)(255 * al); dl->PushClipRect(a, b, true);
      dl->AddImage((ImTextureID)(intptr_t)cartTex, a, b, {0, 0}, {1, 1}, IM_COL32(255, 255, 255, A));
      dl->AddRectFilledMultiColor({a.x, b.y - 46 * u}, b, rgb(0, 0, 0, 0), rgb(0, 0, 0, 0), rgb(0, 0, 0, 200), rgb(0, 0, 0, 200));
      { const std::string bv = pge::visualText("كرتون"); const ImVec2 bs = tsz(bodyFont(), 13 * u, bv); const ImVec2 p(b.x - 12 * u - bs.x - 12 * u, a.y + 12 * u);
        dl->AddRectFilled(p, {p.x + bs.x + 12 * u, p.y + bs.y + 6 * u}, rgb(234, 74, 67, A)); dl->AddText(bodyFont(), 13 * u, {p.x + 6 * u, p.y + 3 * u}, rgb(255, 255, 255, A), bv.c_str()); }
      outlined(dl, bodyFont(), 14 * u, {b.x - 14 * u - tsz(bodyFont(), 14 * u, pge::visualText("اضغط وشاهد الحلقة الأولى")).x, b.y - 26 * u}, IM_COL32(255, 255, 255, A), pge::visualText("اضغط وشاهد الحلقة الأولى"), 1 * u);
      const ImVec2 c(a.x + 34 * u, b.y - 22 * u); dl->AddCircleFilled(c, 13 * u, rgb(234, 74, 67, A)); dl->AddTriangleFilled({c.x - 4 * u, c.y - 7 * u}, {c.x - 4 * u, c.y + 7 * u}, {c.x + 7 * u, c.y}, rgb(255, 255, 255, A));
      for (int i = 0; i < NS; i++) dl->AddRectFilled({a.x + 60 * u + i * 16 * u, b.y - 26 * u}, {a.x + 68 * u + i * 16 * u, b.y - 18 * u}, i == slide_ ? rgb(232, 182, 40) : rgb(90, 90, 90));
      dl->PopClipRect(); if (hit(a, b) && click_) cartBigAsk = true; }
    else { const int si = hasCart ? slide_ - 1 : slide_;
    const float al = std::min(1.f, slideT_ / 0.5f); const Slide& sl = S[si]; const int A = (int)(255 * al);
    dl->PushClipRect(a, b, true);
    const float textL = sl.logo && logoRpg ? a.x + 118 * u : a.x + 14 * u;
    if (sl.logo && logoRpg) { const float lh = b.y - a.y - 28 * u; dl->AddImage((ImTextureID)(intptr_t)logoRpg, {a.x + 6 * u, a.y + 4 * u}, {a.x + 6 * u + lh, a.y + 4 * u + lh}, {0, 0}, {1, 1}, IM_COL32(255, 255, 255, A)); }
    else { for (int i = 0; i < 6; i++) dl->AddRectFilled({a.x + 10 * u + i * 16 * u, b.y - 52 * u - (i % 3) * 10 * u}, {a.x + 24 * u + i * 16 * u, b.y - 22 * u}, rgb(70 + i * 12, 110 + i * 6, 60, A / 3)); }
    { const std::string bv = pge::visualText(sl.badge); const ImVec2 bs = tsz(bodyFont(), 13 * u, bv); const ImVec2 p(b.x - 12 * u - bs.x - 12 * u, a.y + 14 * u);
      dl->AddRectFilled(p, {p.x + bs.x + 12 * u, p.y + bs.y + 6 * u}, rgb(232, 182, 40, A)); dl->AddRect(p, {p.x + bs.x + 12 * u, p.y + bs.y + 6 * u}, rgb(0, 0, 0, A), 0, 0, 1.5f * u); dl->AddText(bodyFont(), 13 * u, {p.x + 6 * u, p.y + 3 * u}, rgb(20, 20, 20, A), bv.c_str()); }
    { const float room = b.x - 14 * u - textL; const std::string tv = pge::visualText(sl.title); float f1 = 26 * u; ImVec2 s = tsz(displayFont(), f1, tv); if (s.x > room) { f1 *= room / s.x; s = tsz(displayFont(), f1, tv); }
      outlined(dl, displayFont(), f1, {b.x - 14 * u - s.x, a.y + 52 * u}, IM_COL32(255, 255, 255, A), tv, 1.5f * u);
      const std::string sv = pge::visualText(sl.sub); float f2 = 12.5f * u; ImVec2 ss = tsz(bodyFont(), f2, sv); if (ss.x > room) { f2 *= room / ss.x; ss = tsz(bodyFont(), f2, sv); }
      outlined(dl, bodyFont(), f2, {b.x - 14 * u - ss.x, a.y + 94 * u}, IM_COL32(255, 255, 255, A), sv, 1 * u); }
    for (int i = 0; i < NS; i++) dl->AddRectFilled({a.x + 16 * u + i * 16 * u, b.y - 20 * u}, {a.x + 24 * u + i * 16 * u, b.y - 12 * u}, i == slide_ ? rgb(232, 182, 40) : rgb(90, 90, 90));
    dl->PopClipRect(); if (hit(a, b) && click_) { slide_ = (slide_ + 1) % NS; slideT_ = 0; } } }
  if (button(dl, {L, 180 * u}, {R, 228 * u}, "BLOCK STORY MODE", YELLOW, true, 5)) go(STO);
  if (button(dl, {L, 263 * u}, {R, 311 * u}, "اللعب", GREEN, true, 1)) go(WORLDS);
  const char* rightCol[4] = {"السيرفرات", "شخصيتي", "الإعدادات", "أفضل اللاعبين"}, *leftCol[4] = {"اللعب عبر الشبكة", "ماركت بلايس", "التروفيات", "جزر المبدعين"};
  for (int i = 0; i < 4; i++) { const float y = (321 + i * 60) * u;
    const bool isSet = i == 2, isChar = i == 1, isTop = i == 3, isSrv = i == 0; if (button(dl, {M2, y}, {R, y + 54 * u}, rightCol[i], GREY, true, isSet ? 4 : 2)) { if (isSet) go(SET); else if (isChar) go(CHR); else if (isTop) go(TOP); else if (isSrv) go(SRV); }
    const bool isTro = i == 2, isIsl = i == 3, isNet = i == 0, isShop = i == 1; if (button(dl, {L, y}, {M1, y + 54 * u}, leftCol[i], GREY, isTro || isIsl || isNet || isShop, 2)) { if (isShop) { shopBack_ = MAIN; go(SHOP); } else if (isTro) { troScroll_ = 0; go(TRO); } else if (isIsl) go(ISL); else if (isNet) { netStatus.clear(); go(NET); } } }
  if (button(dl, {M2, 567 * u}, {R, 615 * u}, "المحتوى", GREY, true, 2)) go(CONT);   // the parts to download (طور اللعب, the story's parts, the islands)
  if (devOn) { const float mid = (L + M1) / 2; if (button(dl, {mid + 3 * u, 567 * u}, {M1, 615 * u}, "الكريدت")) go(CRED); if (button(dl, {L, 567 * u}, {mid - 3 * u, 615 * u}, "المطور", YELLOW)) { devStatus.clear(); go(DEV); } }
  else if (button(dl, {L, 567 * u}, {M1, 615 * u}, "الكريدت")) go(CRED);
  if (button(dl, {L, 625 * u}, {R, 672 * u}, "مغادرة اللعبة", RED, true, 3) && h.quit) h.quit();
  label(dl, {disp.x - 12 * u, disp.y - 26 * u}, "BLOCK I C++ · Premium Engine", 12.5f, 1, rgb(255, 255, 255, 200));
}

void Menu::pauseMenu(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  dl->AddRectFilled({0, 0}, disp, rgb(0, 0, 0, 110));
  title(dl, disp, 150, "قائمة اللعبة");
  const float w = 400 * u_, x0 = disp.x / 2 - w / 2; float y = 220 * u_; const float bh = 48 * u_, g = 10 * u_;
  if (button(dl, {x0, y}, {x0 + w, y + bh}, "استئناف", GREEN) && h.resume) h.resume(); y += bh + g;
  if (button(dl, {x0, y}, {x0 + w, y + bh}, "الإعدادات")) go(SET); y += bh + g;
  if (devEditing.empty() && islEditing.empty() && h.trophies) { if (button(dl, {x0, y}, {x0 + w, y + bh}, "التروفيات")) h.trophies(); y += bh + g; }
  if (!devEditing.empty()) {   // وضع المطور: the menu's background / the ZOMBIE ROUND map
    if (devEditing == "menu") {
      { static const char* PG[5] = {"الرئيسية", "الإعدادات", "العوالم", "شخصيتي", "طريقة اللعب"}; const float cw = (w - 4 * 4 * u_) / 5;
        for (int i = 0; i < 5; i++) if (button(dl, {x0 + w - (i + 1) * cw - i * 4 * u_, y}, {x0 + w - i * (cw + 4 * u_), y + 34 * u_}, PG[i], CHIP, true, 0, devPage == i, 12)) devPage = i; y += 34 * u_ + g; }
      if (button(dl, {x0, y}, {x0 + w, y + bh}, "ثبّت الكاميرا هنا", YELLOW) && h.dev) h.dev("pin"); y += bh + g;
      if (button(dl, {x0, y}, {x0 + w, y + bh}, "رجّع كاميرا هذي الصفحة للافتراضي") && h.dev) h.dev("pagedef"); y += bh + g;
      if (devPage == 3) { if (button(dl, {x0, y}, {x0 + w, y + bh}, "حط شخصيتي هنا (مكانك)", YELLOW) && h.dev) h.dev("chrspot"); y += bh + g; }
      if (button(dl, {x0, y}, {x0 + w, y + bh}, "شوف القائمة") && h.dev) h.dev("preview"); y += bh + g;
      if (button(dl, {x0, y}, {x0 + w, y + bh}, "احفظ الخلفية", GREEN) && h.dev) h.dev("save"); y += bh + g; }
    if (devEditing.rfind("studio:", 0) == 0) {
      if (button(dl, {x0, y}, {x0 + w, y + bh}, "احفظ التصميم", GREEN) && h.dev) h.dev("studiosave"); y += bh + g;
      const bool ask = t_ - devResetT_ < 3; if (button(dl, {x0, y}, {x0 + w, y + bh}, ask ? "متأكد؟ اضغط مرة ثانية" : "امسح وارجع لآخر تصميم محفوظ")) { if (ask) { devResetT_ = -9; if (h.dev) h.dev("studionew"); } else devResetT_ = t_; } y += bh + g; }
    if (devEditing == "zc") { if (button(dl, {x0, y}, {x0 + w, y + bh}, "احفظ خريطة مدينة الزومبي", GREEN) && h.dev) h.dev("zcsave"); y += bh + g; }
    if (devEditing == "char") {
      if (button(dl, {x0, y}, {x0 + w, y + bh}, "احفظ الشخصية", GREEN) && h.dev) h.dev("charsave"); y += bh + g;
      const bool ask = t_ - devResetT_ < 3; if (button(dl, {x0, y}, {x0 + w, y + bh}, ask ? "متأكد؟ اضغط مرة ثانية" : "ابدأ من جديد")) { if (ask) { devResetT_ = -9; if (h.dev) h.dev("charnew"); } else devResetT_ = t_; } y += bh + g; }
    if (button(dl, {x0, y}, {x0 + w, y + bh}, "حفظ والرجوع للمطور", RED) && h.dev) h.dev("exit");
    if (!devStatus.empty()) label(dl, {disp.x / 2, y + bh + 14 * u_}, devStatus, 14, .5f, rgb(255, 207, 74));
    return; }
  if (islEditing.empty()) { if (button(dl, {x0, y}, {x0 + w, y + bh}, "ماركت بلايس")) { shopBack_ = PAUSE; go(SHOP); } y += bh + g; }
  if (!inIsland && netRole != 2 && islEditing.empty()) { if (button(dl, {x0, y}, {x0 + w, y + bh}, std::string("وضع اللعب: ") + (gameMode == 's' ? "النجاة" : "الإبداع")) && h.toggleMode) h.toggleMode(); y += bh + g; }
  if (!islEditing.empty()) { if (button(dl, {x0, y}, {x0 + w, y + bh}, "حط نقطة البداية هنا", YELLOW) && h.isl) h.isl("start", islEditing); y += bh + g;
    if (button(dl, {x0, y}, {x0 + w, y + bh}, "حفظ والرجوع للجزر", RED) && h.saveExit) h.saveExit(); return; }   // editing an island
  if (!inIsland && netRole == 0) { if (button(dl, {x0, y}, {x0 + w, y + bh}, "افتح اللعبة للشبكة") && h.netHost) h.netHost(); y += bh + g; }
  else if (netRole == 1) { label(dl, {disp.x / 2, y + 4 * u_}, netInfo, 14, .5f, rgb(255, 207, 74)); y += 30 * u_; if (button(dl, {x0, y}, {x0 + w, y + bh}, "قفل اللعبة عن الشبكة") && h.netStop) h.netStop(); y += bh + g; }
  if (netRole == 2) { label(dl, {disp.x / 2, y + 4 * u_}, netInfo, 14, .5f, rgb(255, 207, 74)); y += 30 * u_; if (button(dl, {x0, y}, {x0 + w, y + bh}, "طلوع من اللعبة", RED) && h.saveExit) h.saveExit(); return; }
  if (inIsland) { if (button(dl, {x0, y}, {x0 + w, y + bh}, "مغادرة", RED) && h.saveExit) h.saveExit(); return; }   // an island: one fixed «مغادرة» back to the game
  if (button(dl, {x0, y}, {x0 + w, y + bh}, "حفظ والخروج للقائمة", RED) && h.saveExit) h.saveExit(); y += bh + g;
  if (button(dl, {x0, y}, {x0 + w, y + bh}, "مغادرة اللعبة") && h.quit) h.quit();
}

static std::string dateOf(int64_t t) { if (!t) return ""; std::time_t tt = (std::time_t)t; std::tm* m = std::localtime(&tt); if (!m) return ""; char b[32]; std::strftime(b, sizeof b, "%Y/%m/%d", m); return b; }

// ---------------------------------------------------------------- choose a world (#pWorlds)
void Menu::worldsScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  const float u = u_, w = 620 * u, x0 = disp.x / 2 - w / 2, x1 = x0 + w;
  title(dl, disp, 34, "اللعب · عوالمك");
  if (!part("world") || !part("world")->has) {   // طور اللعب is a part of its own: downloaded from here
    const ImVec2 a(x0, 130 * u), b(x1, 330 * u); dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 8 * u); dl->AddRect(a, b, rgb(232, 182, 40, 160), 8 * u, 0, 2 * u);
    label(dl, {x1 - 20 * u, 146 * u}, "طور اللعب · العالم المفتوح", 22, 1, rgb(255, 207, 74));
    label(dl, {x1 - 20 * u, 186 * u}, "عوالمك: الطبيعي الكبير، الأرض الحقيقية، والمسطح، مع خريطة الدول. حمّله عشان تلعب فيه.", 14, 1, rgb(225, 225, 225));
    partGate(dl, {x0 + 20 * u, 250 * u}, {x1 - 20 * u, 300 * u}, "world", h);
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) go(MAIN); return; }
  field(dl, 1, {x0, 130 * u}, {x1, 166 * u}, search_, "ابحث عن عالم…", 32);
  const ImVec2 la(x0, 176 * u), lb(x1, 520 * u); dl->AddRectFilled(la, lb, rgb(0, 0, 0, 115));
  std::vector<int> shown; for (int i = 0; i < (int)worlds.size(); i++) if (search_.empty() || worlds[i].name.find(search_) != std::string::npos) shown.push_back(i);
  const float rh = 62 * u, gap = 4 * u, total = shown.size() * (rh + gap); const float maxS = std::max(0.f, total - (lb.y - la.y - 12 * u));
  if (wheel_ != 0 && hit(la, lb)) listScroll_ = std::clamp(listScroll_ - wheel_ * rh, 0.f, maxS);
  dl->PushClipRect(la, lb, true);
  for (size_t k = 0; k < shown.size(); k++) { const WorldInfo& W = worlds[shown[k]]; const float y = la.y + 6 * u + k * (rh + gap) - listScroll_; const ImVec2 a(x0 + 6 * u, y), b(x1 - 6 * u, y + rh);
    if (b.y < la.y || a.y > lb.y) continue; const bool on = sel_ == shown[k], hv = hit(a, b) && hit(la, lb);
    dl->AddRectFilled(a, b, on ? rgb(255, 255, 255, 40) : hv ? rgb(255, 255, 255, 18) : rgb(0, 0, 0, 0)); if (on) dl->AddRect(a, b, rgb(255, 255, 255), 0, 0, 2 * u);
    // the world's little picture: a grass block for normal worlds, flat stone for flat, the globe for the earth
    { const float s = rh - 14 * u; const ImVec2 ia(b.x - 8 * u - s, a.y + 7 * u); if (icons) { const int t = (W.genv == 3 || W.earth) ? 0 : W.genv == 5 ? 1 : 3; const float AC = 30.f; dl->AddImage((ImTextureID)(intptr_t)icons, ia, {ia.x + s, ia.y + s}, {(t % 30) / AC, (t / 30) / AC}, {(t % 30 + 1) / AC, (t / 30 + 1) / AC}); }
      dl->AddRect(ia, {ia.x + s, ia.y + s}, rgb(0, 0, 0), 0, 0, 1.5f * u); }
    label(dl, {b.x - rh - 6 * u, a.y + 6 * u}, W.name, 18);
    const std::string sub = std::string(W.mode == 's' ? "النجاة" : "الإبداع") + " · " + ((W.genv == 3 || W.earth) ? "الأرض" : W.genv == 5 ? "عشوائي" : W.genv == -5 ? "بحر بلا نهاية" : W.genv == -4 ? "مدينة الزومبي" : "مسطح") + " · آخر لعب " + dateOf(W.played);
    label(dl, {b.x - rh - 6 * u, a.y + 34 * u}, sub, 13, 1, rgb(200, 200, 200));
    if (hv && click_) { if (on && ImGui::IsMouseDoubleClicked(0) && h.play) h.play(W); sel_ = shown[k]; }
    if (hv && ImGui::IsMouseDoubleClicked(0) && h.play) h.play(W); }
  if (worlds.empty()) label(dl, {disp.x / 2, 320 * u}, "ما عندك عوالم، أنشئ عالمك الأول", 16, .5f);
  dl->PopClipRect();
  label(dl, {x1, 526 * u}, "عدد العوالم: " + std::to_string(worlds.size()), 13);
  const bool has = sel_ >= 0 && sel_ < (int)worlds.size(); const float bh = 44 * u, g = 8 * u, hw = (w - g) / 2, tw = (w - 2 * g) / 3;
  if (button(dl, {x0 + hw + g, 556 * u}, {x1, 556 * u + bh}, "العب العالم المحدد", GREY, has) && has && h.play) h.play(worlds[sel_]);
  if (button(dl, {x0, 556 * u}, {x0 + hw, 556 * u + bh}, "إنشاء عالم جديد", GREEN)) go(NEWW);
  if (button(dl, {x1 - tw, 608 * u}, {x1, 608 * u + bh}, "تعديل الاسم", GREY, has) && has) { renaming_ = true; renameText_ = worlds[sel_].name; focus_ = 9; }
  if (button(dl, {x1 - 2 * tw - g, 608 * u}, {x1 - tw - g, 608 * u + bh}, "حذف", GREY, has) && has) confirmDel_ = true;
  if (button(dl, {x0, 608 * u}, {x0 + tw, 608 * u + bh}, "إلغاء")) go(inGame ? PAUSE : MAIN);
  // the two small windows over it: a new name, and are you sure (delete)
  if ((renaming_ || confirmDel_) && has) {
    dl->AddRectFilled({0, 0}, disp, rgb(0, 0, 0, 150)); const float mw = 460 * u, mx = disp.x / 2 - mw / 2, my = 250 * u;
    dl->AddRectFilled({mx, my}, {mx + mw, my + 190 * u}, rgb(30, 30, 34, 245)); dl->AddRect({mx, my}, {mx + mw, my + 190 * u}, rgb(0, 0, 0), 0, 0, 2 * u);
    if (renaming_) { label(dl, {mx + mw - 16 * u, my + 14 * u}, "تعديل الاسم", 20); field(dl, 9, {mx + 16 * u, my + 60 * u}, {mx + mw - 16 * u, my + 98 * u}, renameText_, "اسم العالم");
      if (button(dl, {mx + mw / 2 + 4 * u, my + 126 * u}, {mx + mw - 16 * u, my + 170 * u}, "حفظ", GREEN) && h.rename) { std::string n = renameText_; if (n.empty()) n = worlds[sel_].name; h.rename(worlds[sel_], n); renaming_ = false; }
      if (button(dl, {mx + 16 * u, my + 126 * u}, {mx + mw / 2 - 4 * u, my + 170 * u}, "إلغاء")) renaming_ = false; }
    else { label(dl, {mx + mw - 16 * u, my + 14 * u}, "حذف «" + worlds[sel_].name + "»؟", 20); label(dl, {mx + mw - 16 * u, my + 56 * u}, "العالم وكل اللي فيه ينحذف وما يرجع", 15, 1, rgb(220, 200, 200));
      if (button(dl, {mx + mw / 2 + 4 * u, my + 126 * u}, {mx + mw - 16 * u, my + 170 * u}, "حذف", RED) && h.remove) { h.remove(worlds[sel_]); sel_ = -1; confirmDel_ = false; }
      if (button(dl, {mx + 16 * u, my + 126 * u}, {mx + mw / 2 - 4 * u, my + 170 * u}, "إلغاء")) confirmDel_ = false; } }
}

// ---------------------------------------------------------------- make a world (#pNewW)
void Menu::newWorldScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  const float u = u_, w = 560 * u, x0 = disp.x / 2 - w / 2, x1 = x0 + w; static const char* SH[6][2] = {{"عشوائي", "تضاريس وغابات وبحيرات تتولد من البذرة"}, {"مسطح", "أرض مستوية ببلوكات متر، مناسبة للبناء"}, {"الأرض", "الكرة الأرضية بحجمها الحقيقي بكل قاراتها وبحارها"}, {"", ""}, {"بحر بلا نهاية", "نجاة في وسط البحر: طوف صغير تحتك، والبراميل والصناديق والخشب تجي مع الموج"}, {"مدينة الزومبي", "جزيرة مرج خضراء 20 × 20 كم يحيطها البحر، نجاة والزومبي يطلعون بالليل"}};
  static const int SZ[4] = {1000, 4000, 64000, 22627417}; static const char* SZN[4] = {"صغير", "متوسط", "كبير", "طبيعي"};   // طبيعي: 1.41 مليون شنك في كل اتجاه = 2 تريليون شنك
  title(dl, disp, 34, "إنشاء عالم جديد");
  { const float tw = 170 * u, g = 6 * u, tx = disp.x / 2 - (tw * 2 + g) / 2, ty = 90 * u;
    if (button(dl, {tx, ty}, {tx + tw, ty + 36 * u}, "العالم", CHIP, true, 0, nwTab_ == 1, 15)) nwTab_ = 1;
    if (button(dl, {tx + tw + g, ty}, {tx + 2 * tw + g, ty + 36 * u}, "اللعبة", CHIP, true, 0, nwTab_ == 0, 15)) nwTab_ = 0; }
  float y = 156 * u; const float bh = 46 * u;
  if (nwTab_ == 0) {
    label(dl, {x1, y}, "اسم العالم", 15); y += 26 * u; field(dl, 2, {x0, y}, {x1, y + 40 * u}, nw_.name, "اسم العالم"); y += 60 * u;
    if (button(dl, {x0, y}, {x1, y + bh}, std::string("وضع اللعب: ") + (nw_.mode == 's' ? "النجاة" : "الإبداع"))) nw_.mode = nw_.mode == 's' ? 'c' : 's'; y += bh + 10 * u;
    label(dl, {disp.x / 2, y}, nw_.mode == 's' ? "النجاة: تجمع وتكسر وتصنع، والطيران ما فيه" : "الإبداع: بناء حر، كل البلوكات معك، والطيران معك", 13.5f, .5f);
  } else {
    if (button(dl, {x0, y}, {x1, y + bh}, std::string("شكل الخريطة: ") + SH[nw_.shape][0])) nw_.shape = nw_.shape == 2 ? 4 : nw_.shape == 5 ? 0 : nw_.shape + 1; y += bh + 6 * u;
    label(dl, {disp.x / 2, y}, SH[nw_.shape][1], 13, .5f); y += 30 * u;
    const bool earth = nw_.shape == 2 || nw_.shape >= 4;
    if (button(dl, {x0, y}, {x1, y + bh}, earth ? std::string(nw_.shape == 4 ? "حجم العالم: 4 × 4 كم" : nw_.shape == 5 ? "حجم العالم: 21.6 × 21.6 كم" : "حجم العالم: حجم الأرض الحقيقي") : std::string("حجم العالم: ") + SZN[nw_.size] + (nw_.size == 3 ? std::string(" (2 تريليون شنك · 22,627 كم)") : " (" + std::to_string(SZ[nw_.size]) + " × " + std::to_string(SZ[nw_.size]) + " م)"), GREY, !earth)) nw_.size = (nw_.size + 1) % 4; y += bh + 10 * u;
    if (button(dl, {x0, y}, {x1, y + bh}, std::string("البايومات: ") + (nw_.large && nw_.shape == 0 ? "كبيرة (أكبر ٤ مرات)" : "عادية"), GREY, nw_.shape == 0)) nw_.large = !nw_.large; y += bh + 16 * u;
    label(dl, {x1, y}, "البذرة (السيد)", 15); y += 26 * u; field(dl, 3, {x0, y}, {x1, y + 40 * u}, nw_.seedText, "اتركها فاضية لبذرة عشوائية", 32);
  }
  const float by = 600 * u, hw = (w - 8 * u) / 2;
  if (button(dl, {x0 + hw + 8 * u, by}, {x1, by + bh}, "إنشاء العالم", GREEN) && h.create) h.create(nw_);
  if (button(dl, {x0, by}, {x0 + hw, by + bh}, "إلغاء")) go(WORLDS);
}

// ---------------------------------------------------------------- settings (#pSet): graphics, RPG, controls
void Menu::settingsScr(ImDrawList* dl, ImVec2 disp, Settings& S, const pge::Rpg& rpg, MenuHooks& h) {
  const float u = u_, W = 880 * u, x0 = disp.x / 2 - W / 2, navW = 190 * u; title(dl, disp, 26, "الإعدادات");
  const char* NAV[4] = {"الرسومات", "RPG", "التحكم", "الصوت"}; float ny = 84 * u;
  for (int i = 0; i < 4; i++) { if (button(dl, {x0, ny}, {x0 + navW, ny + 42 * u}, NAV[i], CHIP, true, 0, setTab_ == i, 16)) { setTab_ = i; listScroll_ = 0; } ny += 49 * u; }
  if (button(dl, {x0, ny + 10 * u}, {x0 + navW, ny + 52 * u}, "رجوع")) { if (h.settingsChanged) h.settingsChanged(); go(setBack_); return; }
  const float bx0 = x0 + navW + 22 * u, bx1 = x0 + W, bw = bx1 - bx0; const ImVec2 ba(bx0 - 8 * u, 80 * u), bb(bx1 + 8 * u, disp.y - 20 * u);
  dl->AddRectFilled(ba, bb, rgb(0, 0, 0, 90));
  if (wheel_ != 0 && hit(ba, bb)) listScroll_ = std::max(0.f, listScroll_ - wheel_ * 50 * u);
  dl->PushClipRect(ba, bb, true);
  float y = 92 * u - listScroll_; bool changed = false;
  auto row = [&](const std::string& name, const std::string& val = std::string()) { label(dl, {bx1, y}, name, 15); if (!val.empty()) label(dl, {bx0, y}, val, 15, 0, rgb(255, 207, 74)); y += 26 * u; };
  auto hint = [&](const std::string& t) { label(dl, {bx1, y}, t, 12, 1, rgb(205, 205, 205)); y += 22 * u; };
  auto chipsRow = [&](const std::vector<std::string>& o, int cur) { const int r = chips(dl, {bx0, y}, bw, o, cur); const int per = o.size() > 4 ? 3 : (int)o.size(), rows = ((int)o.size() + per - 1) / per; y += rows * 40 * u + 14 * u; if (r != cur) changed = true; return r; };
  if (setTab_ == 0) {
    float v = (float)S.viewR; row("مسافة الرؤية", std::to_string(S.viewR) + " شنك"); if (slider(dl, 1, {bx0, y}, bw, v, 2, 100, 1)) { S.viewR = (int)v; changed = true; } y += 34 * u;
    hint("كل شنك 16 × 16 م. أول 16 شنك بلوكات كاملة، وبعدها الأرض البعيدة لين 100 شنك (1.6 كم)");
    row("جودة الرسومات"); S.preset = chipsRow({"منخفضة", "متوسطة", "عالية"}, S.preset);
    float f = (float)S.fov; row("زاوية الرؤية", std::to_string(S.fov)); if (slider(dl, 2, {bx0, y}, bw, f, 60, 110, 1)) { S.fov = (int)f; changed = true; } y += 40 * u;
    row("الظلال"); S.shadows = chipsRow({"تشغيل", "إيقاف"}, S.shadows ? 0 : 1) == 0;
    row("مؤثرات الصورة السينمائية"); S.cinematic = chipsRow({"تشتغل", "طافية"}, S.cinematic ? 0 : 1) == 0;
    hint("توهج الأضواء، أشعة الشمس، ألوان أغنى وتغبيش خفيف للأطراف");
    row("الغيوم"); S.clouds = chipsRow({"تطلع", "مخفية"}, S.clouds ? 0 : 1) == 0;
    row("الرماد في الهواء"); S.ash = chipsRow({"يطلع", "مخفي"}, S.ash ? 0 : 1) == 0;
    row("الشاشة"); S.fullscreen = chipsRow({"ملء الشاشة", "نافذة"}, S.fullscreen ? 0 : 1) == 0;
    row("واجهة الرسم"); S.backend = chipsRow({"OpenGL", "Vulkan · تتبع الأشعة"}, S.backend == 1 ? 1 : 0);
    hint(S.backend == 1 ? "تجريبي: ظلال وإضاءة سماء بتتبع الأشعة الحقيقي · يتطبق لما تعيد تشغيل اللعبة" : "Vulkan تجريبي: ظلال بتتبع الأشعة الحقيقي · يتطبق لما تعيد تشغيل اللعبة");
  } else if (setTab_ == 1) {
    pge::RpgSettings& R = S.rpg;
    if (logoRpg) { const float ls = 120 * u; dl->AddImage((ImTextureID)(intptr_t)logoRpg, {bx1 - ls, y}, {bx1, y + ls}); }
    label(dl, {bx1 - 136 * u, y + 20 * u}, "Real Premium Generation", 22); label(dl, {bx1 - 136 * u, y + 56 * u}, "يحسّن الصورة على كرت الشاشة: دقة أعلى، حواف ناعمة، تفاصيل بالذكاء الاصطناعي، وفريمات أكثر", 12.5f, 1, rgb(215, 215, 215));
    y += 132 * u;
    row("النظام"); R.enabled = chipsRow({"يشتغل", "طافي"}, R.enabled ? 0 : 1) == 0;
    row("الوضع", std::to_string((int)std::lround(pge::rpgModeScale(R.mode) * 100)) + "%"); { std::vector<std::string> m; for (int i = 0; i < 6; i++) m.push_back(pge::rpgModeName(i)); R.mode = chipsRow(m, R.mode); }
    hint("أصلية: يرسم بحجم الشاشة وينعّم. البقية يرسم أصغر ويكبّر بذكاء: أسرع بكثير وتبقى الصورة حادة");
    float sh = R.sharpness * 100; row("الحدة", std::to_string((int)std::lround(sh)) + "%"); if (slider(dl, 3, {bx0, y}, bw, sh, 0, 100, 5)) { R.sharpness = sh / 100; changed = true; } y += 40 * u;
    row("تحسين التفاصيل بالذكاء الاصطناعي"); R.neural = chipsRow({"يشتغل", "طافي"}, R.neural ? 0 : 1) == 0;
    if (R.neural) { float k = R.neuralStrength * 100; row("قوة التحسين", std::to_string((int)std::lround(k)) + "%"); if (slider(dl, 4, {bx0, y}, bw, k, 0, 100, 5)) { R.neuralStrength = k / 100; changed = true; } y += 40 * u; }
    row("الدقة الديناميكية"); R.dynamicRes = chipsRow({"تشتغل", "طافية"}, R.dynamicRes ? 0 : 1) == 0;
    hint("تكبّر وتصغّر حجم الرسم لحاله عشان الفريمات تبقى ثابتة");
    if (R.dynamicRes) { static const int F[5] = {30, 60, 90, 120, 144}; int cur = 1; for (int i = 0; i < 5; i++) if (F[i] == R.targetFps) cur = i; row("الفريمات المطلوبة"); R.targetFps = F[chipsRow({"30", "60", "90", "120", "144"}, cur)]; }
    row("توليد الإطارات"); R.frameGen = chipsRow({"يشتغل", "طافي"}, R.frameGen ? 0 : 1) == 0;
    hint("يصنع إطارًا بين كل إطارين من حركة الكاميرا والعمق: فريمات أكثر بنفس كرت الشاشة");
    row("معلومات RPG على الشاشة"); R.showStats = chipsRow({"تطلع", "مخفية"}, R.showStats ? 0 : 1) == 0;
    y += 6 * u_; if (button(dl, {bx0, y}, {bx1, y + 44 * u_}, "اختبار الأداء (F8): يقيس الفريمات بكل إعداد ويحفظ النتيجة", GREEN) && h.benchmark) h.benchmark(); y += 56 * u_;
    if (rpg.outW) { char b[160]; std::snprintf(b, sizeof b, "الرسم %d×%d ← الشاشة %d×%d · كرت الشاشة %.1f ms", rpg.internalW, rpg.internalH, rpg.outW, rpg.outH, rpg.gpuMs); hint(b); }
  } else if (setTab_ == 3) {
    auto vol = [&](int id, const char* name, float& v) { float k = v * 100; row(name, std::to_string((int)std::lround(k)) + "%"); if (slider(dl, id, {bx0, y}, bw, k, 0, 100, 5)) { v = k / 100; changed = true; } y += 40 * u; };
    vol(6, "الصوت العام", S.volMaster); vol(7, "المؤثرات", S.volSfx); vol(8, "الموسيقى", S.volMusic);
    hint("الموسيقى تتولّد وأنت تلعب: قطعة للكهف والبناء والليل والبحر والطريق والنهار، كل مرة غير");
  } else {
    row("اللغة · Language"); { const bool en = S.lang >= 2; const int l = chipsRow({"العربية", "English"}, en ? 1 : 0); if ((l == 1) != en) { S.lang = l == 1 ? 2 : 0; changed = true; } }
    row(S.lang >= 2 ? "Dialect" : "اللهجة"); { const int sub = S.lang & 1; const int d = S.lang >= 2 ? chipsRow({"British", "American"}, sub) : chipsRow({"الفصحى", "السعودية"}, sub); if (d != sub) { S.lang = (S.lang & 2) | d; changed = true; } }
    row("وضع المطور"); { const int d = chipsRow({"طافي", "يشتغل"}, S.dev ? 1 : 0); if ((d == 1) != S.dev) { S.dev = d == 1; devOn = S.dev; changed = true; } }
    hint("أدوات المطور: تعدّل خلفية القائمة الرئيسية وكاميرتها، وخريطة ZOMBIE ROUND. يطلع زر «المطور» جنب الكريدت");
    row("الصعوبة"); { const int d = chipsRow({"سهل", "متوسط", "صعب"}, std::clamp(S.diff, 0, 2)); if (d != S.diff) { S.diff = d; changed = true; } }
    float s = S.sens * 100; row("حساسية الماوس", std::to_string((int)std::lround(s)) + "%"); if (slider(dl, 5, {bx0, y}, bw, s, 20, 300, 5)) { S.sens = s / 100; changed = true; } y += 40 * u;
    row("عكس الماوس (فوق وتحت)"); S.invertY = chipsRow({"لا", "نعم"}, S.invertY ? 1 : 0) == 1;
    row("الخريطة (M)"); S.mapAll = chipsRow({"تكشف العالم كامل", "بس الأماكن اللي رحتها"}, S.mapAll ? 0 : 1) == 0;
    hint("M الخريطة · E الحقيبة · Q رمي · Z / X حجم البلوك · مسافة مرتين طيران (الإبداع) · F11 ملء الشاشة");
  }
  dl->PopClipRect();
  listScroll_ = std::min(listScroll_, std::max(0.f, (y + listScroll_) - (bb.y - 20 * u)));
  if (changed && h.settingsChanged) h.settingsChanged();
}

// ---------------------------------------------------------------- وضع المطور (the original's «المطور» board)
void Menu::devScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  if (invView_ >= 0) { invScr(dl, disp, h); return; }
  const float u = u_, w = std::min(disp.x - 60 * u, 940 * u), x0 = disp.x / 2 - w / 2, x1 = x0 + w, g = 10 * u, cw = (w - g) / 2; float y = 120 * u;
  const float bh = std::clamp((disp.y - 120 * u - 150 * u) / 9 - g, 34 * u, 50 * u);
  title(dl, disp, 40, "المطور");
  label(dl, {disp.x / 2, 86 * u}, "أدوات تصميم اللعبة: اللي تحفظه هنا يطلع للاعب", 14, .5f, rgb(220, 220, 220));
  const ImVec2 A(x0 - 16 * u, y - 14 * u), B(x1 + 16 * u, y + 9 * (bh + g) + 34 * u); dl->AddRectFilled(A, B, rgb(0, 0, 0, 140)); dl->AddRect(A, B, rgb(232, 182, 40, 150), 0, 0, 2 * u);
  struct It { const char* t; BtnStyle st; int icon; std::function<void()> go; };
  const It items[] = {
    {"عدّل خلفية القائمة", YELLOW, 3, [&] { if (h.dev) h.dev("menu"); }}, {"عدّل خريطة ZOMBIE ROUND", GREY, 2, [&] { if (h.dev) h.dev("zr"); }},
    {"اختراعاتي: بلوكات ووحوش جديدة", YELLOW, 3, [&] { invView_ = 0; invStatus_.clear(); }}, {"الاستوديو: المركبات والدنجن والبوابة", GREY, 2, [&] { invView_ = 3; devStatus.clear(); }},
    {"القصة: الفصول وخطواتها ومشاهدها", GREY, 2, [&] { invView_ = 7; storyEdFresh_ = true; devStatus.clear(); }}, {"ارسم صور البلوكات", GREY, 2, [&] { invView_ = 4; devStatus.clear(); }},
    {"أشكال الكائنات: ابنِ شكل كل وحش", GREY, 2, [&] { invView_ = 5; devStatus.clear(); }}, {"محرر السلاح: غيّر شكل أي سلاح", GREY, 2, [&] { invView_ = 6; devStatus.clear(); }},
    {"ارسم شعار اللعبة", GREY, 2, [&] { invView_ = 8; devStatus.clear(); }}, {"ارسم أيقونة اللعبة", GREY, 2, [&] { invView_ = 9; devStatus.clear(); }},
    {"ابنِ شخصيتك", GREY, 2, [&] { if (h.dev) h.dev("char"); }}, {"عدّل خريطة مدينة الزومبي", GREY, 2, [&] { if (h.dev) h.dev("zc"); }}, {"كنوز البحر", GREY, 2, [&] { invView_ = 13; devStatus.clear(); }}, {"النسخة الأساسية: انشر لكل اللاعبين", YELLOW, 1, [&] { invView_ = 10; devStatus.clear(); }},
    {"مكتبة المطورين: السحابة والمشاركة", YELLOW, 3, [&] { invView_ = 11; devStatus.clear(); }}, {"تصدير واستيراد التعديلات", GREY, 0, [&] { invView_ = 12; }}};
  for (int i = 0; i < (int)(sizeof items / sizeof items[0]); i++) { const float xr = x1 - (i % 2) * (cw + g), yy = y + (i / 2) * (bh + g);
    if (button(dl, {xr - cw, yy}, {xr, yy + bh}, items[i].t, items[i].st, true, items[i].icon)) { items[i].go(); return; } }
  y += 8 * (bh + g);
  const bool ask = t_ - devResetT_ < 3;
  if (button(dl, {x0, y}, {x1, y + bh}, ask ? "متأكد؟ اضغط مرة ثانية" : "رجّع خلفية القائمة الافتراضية", RED, devHasLayout)) { if (ask) { devResetT_ = -9; if (h.dev) h.dev("reset"); } else devResetT_ = t_; } y += bh + 8 * u;
  label(dl, {disp.x / 2, y}, devHasLayout ? "فيه خلفية محفوظة: القائمة تطلع منها ومن كاميرتها" : "الشخصية: كل قطعة ربع حجمها (أصغر قطعة 5 سم) · الرأس أصفر، الجسم أزرق، الأيدي خضر، الأرجل حمر", 12.5f, .5f, rgb(200, 200, 200));
  if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 15, .5f, rgb(255, 207, 74));
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) go(MAIN);
}

// اختراعاتي (the original's «🧱 بلوكة جديدة» / «👾 وحش جديد»): a block with its own colour, hardness, light, glass, fuel and drop
// (and whether it grows in the ground as an ore); a creature on one of the game's bodies with its own numbers and colours
static const uint32_t INV_COLS[16] = {0x8a7ac8, 0xc84a4a, 0xe8a23a, 0xf0d84a, 0x5ab45a, 0x3a9a8a, 0x4a8ae8, 0x2a3a8a, 0xb04ac8, 0xe87ab0, 0xf2f2f2, 0x9a9a9a, 0x4a4a4a, 0x141414, 0x8a5a2e, 0xd8c8a0};
static const char* INV_BDROP[10] = {"نفسها", "فحم", "ألماس", "سبيكة حديد", "سبيكة ذهب", "زمرد", "لازورد", "كوارتز", "عظمة", "بارود"};
static const char* INV_MDROP[9] = {"ولا شي", "فحم", "ألماس", "سبيكة حديد", "سبيكة ذهب", "زمرد", "عظمة", "بارود", "جلد"};
static const int INV_BASES[9] = {3, 4, 5, 6, 7, 13, 14, 8, 0}; static const char* INV_BASEN[9] = {"زومبي", "زومبي راكض", "زومبي زاحف", "زومبي ضخم", "زومبي متفجر", "زومبي الأسهم", "جني", "مرتزق", "خروف"};
void Menu::invScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  static InvBlock fb; static InvMob fm; const float u = u_, W = std::min(disp.x - 60 * u, 980 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; float y = 70 * u; Inventions& I = inventions();
  auto swatches = [&](float xr, float yy, float w, uint32_t& col) { const float s = (w - 7 * 5 * u) / 8; for (int i = 0; i < 16; i++) { const float xa = xr - (i % 8 + 1) * s - (i % 8) * 5 * u, ya = yy + (i / 8) * (s + 5 * u); const ImVec2 a(xa, ya), b(xa + s, ya + s);
      dl->AddRectFilled(a, b, rgb((INV_COLS[i] >> 16) & 255, (INV_COLS[i] >> 8) & 255, INV_COLS[i] & 255), 3 * u); dl->AddRect(a, b, col == INV_COLS[i] ? rgb(255, 222, 40) : rgb(0, 0, 0, 160), 3 * u, 0, (col == INV_COLS[i] ? 3 : 1.5f) * u);
      if (hit(a, b) && click_) col = INV_COLS[i]; } return 2 * s + 5 * u; };
  auto dropIx = [&](int m, const char* const* L, int n) { for (int i = 1; i < n; i++) if (invIdOf(L[i]) == m && m) return i; return 0; };
  auto applyAll = [&](const std::string& msg) { if (!invSave()) { invStatus_ = "ما قدرت أحفظ، المساحة ممتلئة"; return; } if (h.dev) h.dev("inv"); invStatus_ = msg; invView_ = 0; };
  if (invView_ == 13) {   // كنوز البحر (the original's evLootEditor): what each drifting thing gives — the thing, from how many to how many, and its weight against the rest
    static std::vector<std::array<int, 4>> T[4]; static bool loaded = false; static int tab = 0; static float scr = 0; static std::map<int, std::string> buf; static float rsT = -9;
    if (!loaded) { for (int k = 0; k < 4; k++) T[k] = seaLootGet(k, false); loaded = true; buf.clear(); }
    title(dl, disp, 26, "كنوز البحر"); label(dl, {disp.x / 2, y - 6 * u}, "كل صف شي ممكن يطلع، من كم لكم، و«الوزن» يعني قد إيش يطلع مقارنة بالباقي", 13.5f, .5f, rgb(210, 210, 210)); y += 24 * u;
    { const int t = chips(dl, {x0, y}, W, {"برميل", "صندوق", "خشب", "أوراق"}, tab); if (t != tab) { tab = t; scr = 0; buf.clear(); focus_ = 0; } } y += 46 * u;
    auto itOk = [](int b) { return b > 0 && b < NMATS && b < 1000 && MAT_NAME[b] && *MAT_NAME[b]; };
    const float top = y, bot = disp.y - 150 * u; if (hit({x0, top}, {x1, bot})) scr = std::max(0.f, scr - wheel_ * 50 * u); dl->PushClipRect({x0, top}, {x1, bot}, true);
    label(dl, {x1, y + 2 * u - scr}, "الشي", 13, 1, rgb(170, 170, 170)); label(dl, {x0 + 330 * u, y + 2 * u - scr}, "من", 13, .5f, rgb(170, 170, 170)); label(dl, {x0 + 240 * u, y + 2 * u - scr}, "إلى", 13, .5f, rgb(170, 170, 170)); label(dl, {x0 + 150 * u, y + 2 * u - scr}, "الوزن", 13, .5f, rgb(170, 170, 170));
    float ry = y + 26 * u - scr; int fid = 40000; auto& R = T[tab];
    for (size_t i = 0; i < R.size(); i++) { auto& r = R[i]; const bool vis = ry + 34 * u > top && ry < bot;
      if (vis) { if (!itOk(r[0])) r[0] = 5; if (button(dl, {x1 - 40 * u, ry}, {x1, ry + 32 * u}, ">", GREY, true, 0, false, 14)) { int b = r[0]; do { b = b <= 1 ? 999 : b - 1; } while (!itOk(b)); r[0] = b; }
        if (button(dl, {x0 + 390 * u, ry}, {x0 + 430 * u, ry + 32 * u}, "<", GREY, true, 0, false, 14)) { int b = r[0]; do { b = b >= 999 ? 1 : b + 1; } while (!itOk(b)); r[0] = b; }
        label(dl, {(x1 - 40 * u + x0 + 430 * u) / 2, ry + 8 * u}, MAT_NAME[r[0]], 14, .5f); }
      for (int c = 1; c <= 3; c++) { const int id = ++fid; if (!vis) continue; const float cx = x0 + (c == 1 ? 330 : c == 2 ? 240 : 150) * u; std::string s = focus_ == id && buf.count(id) ? buf[id] : std::to_string(r[c]);
        field(dl, id, {cx - 38 * u, ry}, {cx + 38 * u, ry + 32 * u}, s, "0", 3); if (focus_ == id) { buf[id] = s; if (!s.empty() && std::all_of(s.begin(), s.end(), ::isdigit)) r[c] = std::clamp(std::atoi(s.c_str()), c == 3 ? 0 : 1, c == 3 ? 999 : 64); } else buf.erase(id); }
      if (r[2] < r[1]) r[2] = r[1];
      if (vis && button(dl, {x0, ry}, {x0 + 40 * u, ry + 32 * u}, "X", RED, R.size() > 1, 0, false, 13)) { R.erase(R.begin() + i); buf.clear(); focus_ = 0; break; }
      ry += 38 * u; }
    if (ry + 34 * u > top && ry < bot && button(dl, {x1 - 180 * u, ry}, {x1, ry + 34 * u}, "+ أضف شي", GREY, R.size() < 30, 0, false, 14)) R.push_back({7, 1, 2, 1});
    dl->PopClipRect(); scr = std::clamp(scr, 0.f, std::max(0.f, ry + scr - bot + 60 * u));
    const float by = disp.y - 136 * u;
    if (button(dl, {x1 - 220 * u, by}, {x1, by + 44 * u}, "احفظ الكنوز", YELLOW)) devStatus = seaLootSave(T) ? "انحفظت كنوز البحر · تطلع من الحين، وتوصل للكل مع النسخة الأساسية" : "ما قدرت أحفظ";
    { const bool ask = t_ - rsT < 3; if (button(dl, {x0, by}, {x0 + 260 * u, by + 44 * u}, ask ? "متأكد؟" : "رجّع الكنوز الأصلية", RED)) { if (ask) { rsT = -9; seaLootReset(); loaded = false; devStatus = "رجعت الكنوز الأصلية"; } else rsT = t_; } }
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 80 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) { invView_ = -1; loaded = false; }
    return; }
  if (invView_ == 12) {   // the edits as one file in the game's folder
    title(dl, disp, 26, "تصدير واستيراد التعديلات"); const float w2 = 420 * u, xa = disp.x / 2 - w2 / 2;
    label(dl, {disp.x / 2, y + 10 * u}, "الملف blockfall-dev-edits.txt في مجلد اللعبة: فيه كل تعديلات المطور", 14, .5f, rgb(210, 210, 210));
    if (button(dl, {xa, y + 60 * u}, {xa + w2, y + 110 * u}, "تصدير التعديلات", YELLOW) && h.dev) h.dev("export");
    if (button(dl, {xa, y + 124 * u}, {xa + w2, y + 174 * u}, "استيراد التعديلات", GREY) && h.dev) h.dev("import");
    if (!devStatus.empty()) label(dl, {disp.x / 2, y + 200 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) invView_ = -1;
    return; }
  if (invView_ == 11) {   // the developers' library: your edits as projects, your cloud projects (with the developers you share them with), other developers' public ones
    static int tab = 0; static bool asked = false; static std::string addName, openId; static std::string delAsk; static float delT = -9;
    if (!asked) { asked = true; if (h.dev) h.dev("lib:refresh"); }
    title(dl, disp, 26, "مكتبة المطورين");
    { const int t = chips(dl, {x0, y - 8 * u}, W, {"مشاريعي في الجهاز", "مشاريعي في السحابة", "مشاريع المطورين العامة"}, tab); if (t != tab) { tab = t; openId.clear(); } } y += 40 * u;
    if (!libTry.empty()) { dl->AddRectFilled({x0, y}, {x1, y + 40 * u}, rgb(122, 92, 214, 200), 5 * u); label(dl, {x1 - 14 * u, y + 10 * u}, "تجرب «" + libTry + "»", 15, 1); if (button(dl, {x0 + 6 * u, y + 4 * u}, {x0 + 180 * u, y + 36 * u}, "وقّف التجربة", RED, true, 0, false, 14) && h.dev) h.dev("lib:stop"); y += 48 * u; }
    const float rh = 46 * u, bot = disp.y - 110 * u; auto row = [&](float yy) { dl->AddRectFilled({x0, yy}, {x1, yy + rh}, rgb(0, 0, 0, 150), 5 * u); };
    auto bt = [&](float& xa, float w, const char* t, BtnStyle st, bool en, float yy) { const bool r = button(dl, {xa, yy + 7 * u}, {xa + w, yy + rh - 7 * u}, t, st, en && !libBusy, 0, false, 13); xa += w + 6 * u; return r; };
    if (tab == 0) {
      if (libLocal.empty()) label(dl, {disp.x / 2, y + 30 * u}, "ما عندك تعديلات للحين: أي شي تحفظه بأدوات المطور يطلع هنا", 14, .5f, rgb(190, 190, 190));
      for (auto& [rel, name] : libLocal) { if (y > bot - rh) break; row(y); const bool linked = libLinks.count(rel) > 0; label(dl, {x1 - 14 * u, y + 13 * u}, name + (linked ? "  · في السحابة" : ""), 15, 1, linked ? rgb(140, 220, 120) : rgb(255, 255, 255));
        float xa = x0 + 8 * u; if (bt(xa, 190 * u, linked ? "ارفع التعديل للسحابة" : "احفظه في السحابة", YELLOW, true, y) && h.dev) h.dev("lib:up:" + rel); y += rh + 6 * u; } }
    else { const auto& L = tab == 1 ? libMine : libPub;
      if (L.empty()) label(dl, {disp.x / 2, y + 30 * u}, libBusy ? "…" : tab == 1 ? "ما عندك مشاريع في السحابة (ارفعها من «مشاريعي في الجهاز»)" : "ما فيه مشاريع عامة للحين", 14, .5f, rgb(190, 190, 190));
      for (auto& r : L) { if (y > bot - rh) break; row(y); const bool own = r.ownerId == libMe; std::string by = r.memberNames.empty() ? "" : r.memberNames[0];
        label(dl, {x1 - 14 * u, y + 5 * u}, r.name + (r.pub ? "  · عام" : ""), 15, 1); label(dl, {x1 - 14 * u, y + 25 * u}, "صاحبه " + by + (r.memberIds.size() > 1 ? " · " + std::to_string(r.memberIds.size()) + " مطورين" : "") + " · نسخة " + std::to_string(r.rev), 11.5f, 1, rgb(185, 185, 185));
        float xa = x0 + 8 * u;
        if (tab == 1) { if (bt(xa, 90 * u, "نزّل", GREY, true, y) && h.dev) h.dev("lib:down:" + r.id); if (bt(xa, 90 * u, r.pub ? "خلّه خاص" : "خلّه عام", GREY, own, y) && h.dev) h.dev("lib:pub:" + r.id + ":" + (r.pub ? "0" : "1"));
          if (bt(xa, 100 * u, openId == r.id ? "سكّر" : "المطورين", CHIP, true, y)) { openId = openId == r.id ? "" : r.id; addName.clear(); }
          const bool ask = delAsk == r.id && t_ - delT < 3; if (own) { if (bt(xa, 80 * u, ask ? "متأكد؟" : "احذف", RED, true, y) && h.dev) { if (ask) { delAsk.clear(); h.dev("lib:del:" + r.id); } else { delAsk = r.id; delT = t_; } } }
          else if (bt(xa, 80 * u, ask ? "متأكد؟" : "اطلع", RED, true, y) && h.dev) { if (ask) { delAsk.clear(); h.dev("lib:rm:" + r.id + ":" + libMe); } else { delAsk = r.id; delT = t_; } } }
        else { if (bt(xa, 90 * u, "جرّب", YELLOW, libTry.empty(), y) && h.dev) h.dev("lib:try:" + r.id); if (bt(xa, 120 * u, "خذه لمكتبتي", GREY, true, y) && h.dev) h.dev("lib:down:" + r.id); }
        y += rh + 6 * u;
        if (tab == 1 && openId == r.id) {   // its developers: add one by their name in Premium Games; the owner takes one out
          for (size_t m = 0; m < r.memberIds.size() && y < bot - 40 * u; m++) { const std::string nm = m < r.memberNames.size() ? r.memberNames[m] : r.memberIds[m]; label(dl, {x1 - 40 * u, y + 6 * u}, nm + (r.memberIds[m] == r.ownerId ? "  · صاحب المشروع" : ""), 14, 1, rgb(220, 220, 220));
            if (own && r.memberIds[m] != r.ownerId && button(dl, {x1 - 300 * u, y}, {x1 - 220 * u, y + 30 * u}, "شيله", RED, !libBusy, 0, false, 13) && h.dev) h.dev("lib:rm:" + r.id + ":" + r.memberIds[m]); y += 34 * u; }
          field(dl, 81, {x1 - 400 * u, y}, {x1 - 40 * u, y + 36 * u}, addName, "اسم المطور في بريميوم جيمز", 30);
          if (button(dl, {x1 - 540 * u, y}, {x1 - 410 * u, y + 36 * u}, "أضفه", GREEN, !addName.empty() && !libBusy, 0, false, 14) && h.dev) { h.dev("lib:add:" + r.id + ":" + addName); addName.clear(); }
          label(dl, {x1 - 560 * u, y + 8 * u}, "اللي تضيفه يقدر يفتح المشروع ويعدّله ويرفعه", 12, 1, rgb(180, 180, 180)); y += 46 * u; } } }
    if (libConflict) {   // somebody uploaded after you
      const ImVec2 a(disp.x / 2 - 300 * u, disp.y / 2 - 80 * u), b(disp.x / 2 + 300 * u, disp.y / 2 + 80 * u); dl->AddRectFilled({0, 0}, disp, rgb(0, 0, 0, 150)); dl->AddRectFilled(a, b, rgb(24, 24, 24), 8 * u); dl->AddRect(a, b, rgb(255, 207, 74), 8 * u, 0, 2 * u);
      label(dl, {disp.x / 2, a.y + 24 * u}, "فيه نسخة أحدث رفعها مطور ثاني بعدك", 16, .5f);
      std::string id; if (libLinks.count(libConflictRel)) id = libLinks[libConflictRel].first;
      if (button(dl, {disp.x / 2 + 10 * u, b.y - 60 * u}, {b.x - 20 * u, b.y - 18 * u}, "نزّل نسختهم", GREY) && h.dev) { libConflict = false; if (!id.empty()) h.dev("lib:down:" + id); }
      if (button(dl, {a.x + 20 * u, b.y - 60 * u}, {disp.x / 2 - 10 * u, b.y - 18 * u}, "ارفع نسختي فوقها", YELLOW) && h.dev) { libConflict = false; h.dev("lib:upf:" + libConflictRel); }
      return; }
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x - 230 * u, disp.y - 60 * u}, {disp.x - 30 * u, disp.y - 16 * u}, libBusy ? "…" : "حدّث", GREY, !libBusy) && h.dev) h.dev("lib:refresh");
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) { invView_ = -1; asked = false; }
    return; }
  if (invView_ == 10) {   // «النسخة الأساسية»: what every copy of the game gets from the developers; publish yours, fetch the newest, bring an older one back
    static std::string note; static int askRev = -1; static float askT = -9; static bool asked = false;
    if (!asked) { asked = true; if (h.dev) h.dev("offget"); }
    title(dl, disp, 26, "النسخة الأساسية"); label(dl, {disp.x / 2, y - 4 * u}, "اللي تنشره هنا ينزل لكل اللاعبين لما يفتحون اللعبة: الاختراعات، صور البلوكات، الاستوديو، القصة، الشعار، خلفية القائمة…", 13.5f, .5f, rgb(210, 210, 210)); y += 30 * u;
    auto box = [&](float hgt, const char* head) { dl->AddRectFilled({x0, y}, {x1, y + hgt}, rgb(0, 0, 0, 150), 6 * u); label(dl, {x1 - 16 * u, y + 10 * u}, head, 16, 1, rgb(255, 207, 74)); };
    box(110 * u, "المنشورة الحين"); label(dl, {x1 - 16 * u, y + 42 * u}, offCur.empty() ? "…" : offCur, 14, 1); if (button(dl, {x0 + 14 * u, y + 56 * u}, {x0 + 200 * u, y + 96 * u}, offBusy ? "…" : "جيب آخر نسخة", GREY, !offBusy) && h.dev) h.dev("offget"); y += 122 * u;
    box(120 * u, "انشر تعديلاتك"); field(dl, 71, {x0 + 220 * u, y + 44 * u}, {x1 - 16 * u, y + 82 * u}, note, "وش تغيّر؟ (اختياري)", 120);
    if (button(dl, {x0 + 14 * u, y + 44 * u}, {x0 + 210 * u, y + 82 * u}, "انشر للنسخة الأساسية", YELLOW, !offBusy) && h.dev) { h.dev("offpub:" + note); note.clear(); }
    label(dl, {x1 - 16 * u, y + 90 * u}, "ينشر كل تعديلات المطور اللي في جهازك (نفس ملف التصدير)", 12, 1, rgb(180, 180, 180)); y += 132 * u;
    const float hh = std::max(120 * u, disp.y - 110 * u - y); box(hh, "النسخ القديمة (ترجع لأي وحدة)"); float ly = y + 42 * u;
    for (int i = (int)offHist.size() - 1; i >= 0 && ly < y + hh - 40 * u; i--) { std::vector<std::string> f; { std::string c; for (char ch : offHist[i] + "|") { if (ch == '|') { f.push_back(c); c.clear(); } else c += ch; } } if (f.size() < 6) continue;
      const int rev = std::atoi(f[0].c_str()); char d[40] = ""; { const time_t t = (time_t)(std::atoll(f[4].c_str()) / 1000); if (const std::tm* tm = std::localtime(&t)) std::strftime(d, sizeof d, "%Y/%m/%d %H:%M", tm); }
      label(dl, {x1 - 16 * u, ly + 6 * u}, "رقم " + f[0] + (f[3].empty() ? "" : " · " + f[3]) + " · " + d + (f[5].empty() ? "" : " · " + f[5]) + " · للعبة " + f[2], 13.5f, 1);
      const bool ask = askRev == rev && t_ - askT < 3; if (button(dl, {x0 + 14 * u, ly}, {x0 + 154 * u, ly + 32 * u}, ask ? "متأكد؟" : "رجّعها", GREY, !offBusy, 0, false, 13) && h.dev) { if (ask) { askRev = -1; h.dev("offrestore:" + f[0]); } else { askRev = rev; askT = t_; } }
      ly += 38 * u; }
    if (offHist.empty()) label(dl, {x1 - 16 * u, ly + 6 * u}, "ما فيه", 13.5f, 1, rgb(170, 170, 170));
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) { invView_ = -1; asked = false; }
    return; }
  if (invView_ == 8 || invView_ == 9) {   // draw the game's logo (100 × 32) or its icon (64 × 64) pixel by pixel: pen, eraser, fill, picker, sizes, mirror, grid, undo
    const bool isLogo = invView_ == 8; static PixArt art; static int loadedFor = -1; static int tool = 0, size = 1; static bool mirror = false, grid = true; static uint32_t col = 0xffe9e9e9;
    static std::vector<std::vector<uint32_t>> undo, redo; static int lastX = -1, lastY = -1; static bool drawing = false;
    const std::string file = devDir + (isLogo ? "logo.txt" : "icon.txt");
    if (loadedFor != invView_) { loadedFor = invView_; undo.clear(); redo.clear(); if (!pixLoad(file, art) || art.w != (isLogo ? 100 : 64)) art = isLogo ? pixLogoDefault() : pixIconDefault(dataDir); devStatus.clear(); }
    title(dl, disp, 26, isLogo ? "ارسم شعار اللعبة" : "ارسم أيقونة اللعبة");
    label(dl, {disp.x / 2, y - 6 * u}, isLogo ? "الشعار يطلع في القائمة الرئيسية بدال الكتابة" : "الأيقونة تطلع على نافذة اللعبة وشريط المهام", 13.5f, .5f, rgb(210, 210, 210));
    const float side = 230 * u, availW = W - side - 30 * u, availH = disp.y - 200 * u; const float cs = std::floor(std::min(availW / art.w, availH / art.h)); const float gx1 = x1 - side - 30 * u, gx0 = gx1 - cs * art.w, gy0 = y + 30 * u;
    auto snap = [&] { undo.push_back(art.px); if (undo.size() > 80) undo.erase(undo.begin()); redo.clear(); };
    auto stamp = [&](int X, int Y, uint32_t v) { const int o = (size - 1) / 2; auto put = [&](int cx) { for (int j = 0; j < size; j++) for (int i = 0; i < size; i++) { const int A = cx - o + i, B = Y - o + j; if (A >= 0 && B >= 0 && A < art.w && B < art.h) art.px[B * art.w + A] = v; } }; put(X); if (mirror) put(art.w - 1 - X); };
    auto fill = [&](int X, int Y, uint32_t v) { const uint32_t from = art.px[Y * art.w + X]; if (from == v) return; std::vector<std::pair<int, int>> st{{X, Y}};
      while (!st.empty()) { auto [a, b] = st.back(); st.pop_back(); if (a < 0 || b < 0 || a >= art.w || b >= art.h || art.px[b * art.w + a] != from) continue; art.px[b * art.w + a] = v; st.push_back({a + 1, b}); st.push_back({a - 1, b}); st.push_back({a, b + 1}); st.push_back({a, b - 1}); } };
    // the canvas
    for (int yy = 0; yy < art.h; yy++) for (int xx = 0; xx < art.w; xx++) { const uint32_t v = art.px[yy * art.w + xx]; const ImVec2 a(gx0 + xx * cs, gy0 + yy * cs), b(a.x + cs, a.y + cs);
        dl->AddRectFilled(a, b, (v >> 24) >= 128 ? rgb((v >> 16) & 255, (v >> 8) & 255, v & 255) : (((xx >> 1) + (yy >> 1)) & 1) ? rgb(44, 47, 52) : rgb(36, 39, 43)); }
    if (grid && cs >= 5) { for (int xx = 1; xx < art.w; xx++) dl->AddLine({gx0 + xx * cs, gy0}, {gx0 + xx * cs, gy0 + art.h * cs}, xx % 10 ? rgb(255, 255, 255, 18) : rgb(255, 255, 255, 45));
      for (int yy = 1; yy < art.h; yy++) dl->AddLine({gx0, gy0 + yy * cs}, {gx0 + art.w * cs, gy0 + yy * cs}, yy % 8 ? rgb(255, 255, 255, 18) : rgb(255, 255, 255, 45)); }
    if (mirror) dl->AddLine({gx0 + art.w * cs / 2, gy0}, {gx0 + art.w * cs / 2, gy0 + art.h * cs}, rgb(255, 200, 40, 160), 2 * u);
    dl->AddRect({gx0, gy0}, {gx0 + art.w * cs, gy0 + art.h * cs}, rgb(0, 0, 0), 0, 0, 2 * u);
    { const bool inside = hit({gx0, gy0}, {gx0 + art.w * cs, gy0 + art.h * cs}); const int X = (int)std::floor((mouse_.x - gx0) / cs), Y = (int)std::floor((mouse_.y - gy0) / cs);
      const bool rdown = ImGui::IsMouseDown(1), down = held_ || rdown;
      if (inside) dl->AddRect({gx0 + X * cs, gy0 + Y * cs}, {gx0 + (X + 1) * cs, gy0 + (Y + 1) * cs}, rgb(255, 255, 255), 0, 0, 1.5f * u);
      if (inside && (click_ || ImGui::IsMouseClicked(1))) {
        if (tool == 3) { const uint32_t v = art.px[Y * art.w + X]; if (v >> 24) { col = v; tool = 0; } }
        else { snap(); if (tool == 2 && !rdown) fill(X, Y, col); else { drawing = true; lastX = X; lastY = Y; stamp(X, Y, tool == 1 || rdown ? 0 : col); } } }
      else if (drawing && down) { const int cx = std::clamp(X, 0, art.w - 1), cy = std::clamp(Y, 0, art.h - 1); if (cx != lastX || cy != lastY) {   // a line from the last cell (fast strokes stay whole)
          int x0 = lastX, y0 = lastY; const int dx = std::abs(cx - x0), dy = -std::abs(cy - y0), sx = x0 < cx ? 1 : -1, sy = y0 < cy ? 1 : -1; int er = dx + dy;
          for (int k = 0; k < 400; k++) { stamp(x0, y0, tool == 1 || rdown ? 0 : col); if (x0 == cx && y0 == cy) break; const int e2 = 2 * er; if (e2 >= dy) { er += dy; x0 += sx; } if (e2 <= dx) { er += dx; y0 += sy; } }
          lastX = cx; lastY = cy; } }
      if (!down) drawing = false; }
    // the tools, the colours, and what to do with it
    { const float sx1 = x1, sx0 = x1 - side; float sy = gy0; const float bh = 34 * u;
      const int nt = chips(dl, {sx0, sy}, side, {"قلم", "ممحاة", "تعبئة", "قطارة"}, tool); if (nt != tool) tool = nt; sy += bh + 14 * u;
      label(dl, {sx1, sy}, "حجم القلم", 13, 1, rgb(200, 200, 200)); sy += 22 * u; { const int z = chips(dl, {sx0, sy}, side, {"1", "2", "3", "5"}, size == 1 ? 0 : size == 2 ? 1 : size == 3 ? 2 : 3); static const int Z[4] = {1, 2, 3, 5}; size = Z[z]; } sy += bh + 12 * u;
      if (button(dl, {sx1 - side / 2 + 3 * u, sy}, {sx1, sy + bh}, "مرآة", CHIP, true, 0, mirror, 14)) mirror = !mirror; if (button(dl, {sx0, sy}, {sx1 - side / 2 - 3 * u, sy + bh}, "الشبكة", CHIP, true, 0, grid, 14)) grid = !grid; sy += bh + 8 * u;
      if (button(dl, {sx1 - side / 2 + 3 * u, sy}, {sx1, sy + bh}, "تراجع", GREY, !undo.empty(), 0, false, 14)) { redo.push_back(art.px); art.px = undo.back(); undo.pop_back(); }
      if (button(dl, {sx0, sy}, {sx1 - side / 2 - 3 * u, sy + bh}, "إعادة", GREY, !redo.empty(), 0, false, 14)) { undo.push_back(art.px); art.px = redo.back(); redo.pop_back(); } sy += bh + 12 * u;
      static const uint32_t PAL[24] = {0xffffff, 0xe9e9e9, 0xb9b9b9, 0x9a9a9a, 0x7c7c7c, 0x5d5d5d, 0x3e3e3e, 0x1d1d1d, 0x000000, 0xffeb3b, 0xffb020, 0xff6a2a, 0xe02424, 0x9a1010, 0xff6ab0, 0x8a3ad0, 0x2a5ae0, 0x4aa8ff, 0x3ac0a0, 0x3a9a2a, 0x8ad04a, 0x8a5a34, 0xc89a74, 0xf2d2b0};
      const float pw = (side - 5 * 5 * u) / 6;
      for (int i = 0; i < 24; i++) { const ImVec2 a(sx1 - (i % 6 + 1) * pw - (i % 6) * 5 * u, sy + (i / 6) * (pw + 5 * u)), b(a.x + pw, a.y + pw); dl->AddRectFilled(a, b, rgb((PAL[i] >> 16) & 255, (PAL[i] >> 8) & 255, PAL[i] & 255), 3 * u);
        const bool on = (col & 0xffffff) == PAL[i]; dl->AddRect(a, b, on ? rgb(255, 222, 40) : rgb(0, 0, 0), 3 * u, 0, (on ? 3 : 1.5f) * u); if (hit(a, b) && click_) { col = 0xff000000u | PAL[i]; if (tool == 1 || tool == 3) tool = 0; } }
      sy += 4 * (pw + 5 * u) + 6 * u; dl->AddRectFilled({sx0, sy}, {sx1, sy + 26 * u}, rgb((col >> 16) & 255, (col >> 8) & 255, col & 255), 3 * u); label(dl, {sx1 - 8 * u, sy + 4 * u}, "اللون", 13, 1, (((col >> 16) & 255) + ((col >> 8) & 255) + (col & 255)) > 380 ? rgb(0, 0, 0) : rgb(255, 255, 255)); sy += 36 * u;
      label(dl, {sx1, sy}, "الزر اليمين يمسح · القطارة تاخذ لون من الرسمة", 11.5f, 1, rgb(180, 180, 180)); sy += 26 * u;
      if (button(dl, {sx1 - side / 2 + 3 * u, sy}, {sx1, sy + bh}, "الأصلي", GREY, true, 0, false, 14)) { snap(); art = isLogo ? pixLogoDefault() : pixIconDefault(dataDir); }
      if (button(dl, {sx0, sy}, {sx1 - side / 2 - 3 * u, sy + bh}, "امسح الكل", RED, true, 0, false, 14)) { snap(); std::fill(art.px.begin(), art.px.end(), 0u); } sy += bh + 10 * u;
      if (button(dl, {sx0, sy}, {sx1, sy + 44 * u}, "احفظ", YELLOW)) { if (pixSave(file, art)) { devStatus = isLogo ? "انحفظ الشعار: يطلع في القائمة الرئيسية" : "انحفظت الأيقونة"; if (h.dev) h.dev("logo"); } else devStatus = "ما قدرت أحفظ"; } sy += 54 * u;
      { const bool has = std::filesystem::exists(file); static float askT = -9; const bool ask = t_ - askT < 3; if (button(dl, {sx0, sy}, {sx1, sy + bh}, ask ? "متأكد؟" : isLogo ? "رجّع الشعار المكتوب" : "رجّع الأيقونة الأصلية", RED, has || ask, 0, false, 14)) { if (ask) { askT = -9; std::error_code ec; std::filesystem::remove(file, ec); loadedFor = -1; devStatus = "رجع الأصلي"; if (h.dev) h.dev("logo"); } else askT = t_; } } }
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) { invView_ = -1; loadedFor = -1; }
    return; }
  if (invView_ == 7) {   // «القصة» (the original's hub story editor): the chapters in order, each its title, part, date, line, weather and places; its steps and their numbers; its scenes' lines
    using nlohmann::json; static json D; static bool loaded = false; static int sel = 0, newT = 1; static float scr = 0, resetT = -9, delT = -9; static std::string msg; static std::map<int, std::string> buf;
    if (storyEdFresh_) { storyEdFresh_ = false; loaded = false; }
    if (!loaded) { try { D = json::parse(storyDevJson()); } catch (...) { D = json::object(); } if (!D.contains("chapters") || !D["chapters"].is_array()) D["chapters"] = json::array(); loaded = true; sel = 0; scr = 0; msg.clear(); buf.clear(); }
    json& chs = D["chapters"]; sel = std::clamp(sel, 0, std::max(0, (int)chs.size() - 1));
    static const char* TY[9][2] = {{"cine", "مشهد (كلام)"}, {"have", "اجمع"}, {"kill", "اقتل"}, {"go", "روح لمكان"}, {"survive", "اصمد وقت"}, {"night", "اصمد لين الصبح"}, {"place", "ابنِ بلوكات"}, {"ride", "سوق مركبة"}, {"say", "رسالة"}};
    static const char* WHO[8] = {"nasser", "layla", "fahd", "reem", "dheeb", "radio", "news", "you"};
    static const char* FAM[7][2] = {{"log", "جذوع"}, {"plank", "ألواح"}, {"stone", "حجر"}, {"food", "أكل"}, {"cookedMeat", "لحم مطبوخ"}, {"iron", "حديد"}, {"torch", "شعل"}};
    static const char* SIT[14][2] = {{"town", "بلدة"}, {"camp", "مخيم"}, {"bunker", "ملجأ"}, {"ruins", "أنقاض"}, {"radio", "برج راديو"}, {"village", "قرية"}, {"lab", "مختبر"}, {"fort", "حصن"}, {"pad", "مهبط"}, {"house", "بيت"}, {"tent", "خيمة"}, {"tower", "برج"}, {"flag", "علم"}, {"wall", "سور"}};
    static const char* WX[7][2] = {{"", "عادي"}, {"fog", "ضباب"}, {"ash", "رماد"}, {"rain", "مطر"}, {"snow", "ثلج"}, {"storm", "عاصفة"}, {"cloudy", "غيوم"}};
    static const char* ZT[10][2] = {{"walker", "زومبي"}, {"runner", "راكض"}, {"crawler", "زاحف"}, {"brute", "ضخم"}, {"boomer", "متفجر"}, {"archer", "الأسهم"}, {"jinn", "جني"}, {"raider", "مرتزق"}, {"heavy", "مرتزق ثقيل"}, {"warlord", "الذيب"}};
    auto S = [](const json& j, const char* k) { auto it = j.find(k); return it != j.end() && it->is_string() ? it->get<std::string>() : std::string(); };
    auto N = [](const json& j, const char* k) { auto it = j.find(k); return it != j.end() && it->is_number() ? it->get<double>() : 0.0; };
    title(dl, disp, 26, "القصة");
    const float top = 118 * u, bot = disp.y - 76 * u, lw = 270 * u, mx1 = x1 - lw - 16 * u, mw = mx1 - x0;
    // the bar: save, the original back, back
    { const float by = 66 * u, bh = 40 * u;
      if (button(dl, {x1 - 200 * u, by}, {x1, by + bh}, "احفظ القصة", YELLOW, !chs.empty())) { for (auto& c : chs) if (!c.contains("steps") || c["steps"].empty()) c["steps"] = json::array({{{"t", "say"}, {"who", "radio"}, {"text", "…"}}});
        msg = storyDevSave(D.dump()) ? "انحفظت القصة · " + std::to_string(chs.size()) + " فصول (تطلع في BLOCK STORY MODE)" : "ما قدرت أحفظ القصة"; }
      const bool ask = t_ - resetT < 3; if (button(dl, {x1 - 470 * u, by}, {x1 - 210 * u, by + bh}, ask ? "متأكد؟ تنمسح تعديلاتك" : "رجّع القصة الأصلية", RED, storyDevActive() || ask)) { if (ask) { resetT = -9; storyDevReset(); loaded = false; msg = "رجعت القصة الأصلية"; return; } resetT = t_; }
      if (!msg.empty()) label(dl, {x1 - 490 * u, by + 10 * u}, msg, 14, 1, rgb(255, 207, 74)); }
    // the chapters
    { float y = top; const float rh = 40 * u;
      for (int i = 0; i < (int)chs.size() && y < bot - 100 * u; i++) { const json& c = chs[i]; const ImVec2 a(x1 - lw, y), b(x1, y + rh); const bool hv = hit(a, b); dl->AddRectFilled(a, b, i == sel ? rgb(10, 80, 160, 200) : hv ? rgb(255, 255, 255, 30) : rgb(0, 0, 0, 150), 4 * u);
        label(dl, {b.x - 10 * u, y + 10 * u}, std::to_string((int)N(c, "part")) + "·" + std::to_string(i + 1) + "  " + S(c, "title"), 14, 1, i == sel ? rgb(255, 255, 255) : rgb(220, 220, 220)); if (hv && click_) { sel = i; scr = 0; buf.clear(); focus_ = 0; } y += rh + 4 * u; }
      if (button(dl, {x1 - lw, y + 4 * u}, {x1, y + 44 * u}, "+ فصل جديد", GREEN)) { const int part = chs.empty() ? 1 : (int)N(chs[sel], "part");
        json nc = {{"part", part}, {"title", "فصل جديد"}, {"y", 3001}, {"mo", 1}, {"d", 1}, {"blurb", ""}, {"weather", ""}, {"sites", json::array({json::array({"goal", "camp", 0, -300})})},
                   {"steps", json::array({{{"t", "cine"}, {"shots", json::array({{{"d", 6}, {"t0", "فصل جديد"}, {"t1", ""}, {"lines", json::array({json::array({"you", "…"})})}}})}}, {{"t", "go"}, {"site", "goal"}, {"text", "روح للمخيم"}}})}};
        int at = (int)chs.size(); for (int i = 0; i < (int)chs.size(); i++) if ((int)N(chs[i], "part") == part) at = i + 1; chs.insert(chs.begin() + at, nc); sel = at; scr = 0; buf.clear(); } }
    if (chs.empty()) { if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) invView_ = -1; return; }
    // the chapter (scrolls)
    json& c = chs[sel]; if (hit({x0, top}, {mx1, bot})) scr = std::max(0.f, scr - wheel_ * 60 * u); float y = top - scr; int fid = 30000; bool changedList = false;
    dl->PushClipRect({x0, top}, {mx1, bot}, true);
    auto vis = [&](float h) { return y + h > top && y < bot; };
    auto lab = [&](float xr, const std::string& t, float fs = 14, ImU32 col = IM_COL32(220, 220, 220, 255)) { if (vis(30 * u)) label(dl, {xr, y + 8 * u}, t, fs, 1, col); };
    auto txt = [&](float xa, float xb, json& j, const char* k, const char* ph, size_t mx) { const int id = ++fid; if (!vis(34 * u)) return; std::string s = S(j, k); field(dl, id, {xa, y}, {xb, y + 34 * u}, s, ph, mx); if (s != S(j, k)) j[k] = s; };
    auto num = [&](float xa, float xb, json& j, const char* k, bool isInt) { const int id = ++fid; if (!vis(34 * u)) return; char t[32]; const double v = N(j, k); if (isInt) std::snprintf(t, sizeof t, "%d", (int)v); else std::snprintf(t, sizeof t, "%g", v);
      std::string s = focus_ == id && buf.count(id) ? buf[id] : std::string(t); field(dl, id, {xa, y}, {xb, y + 34 * u}, s, "0", 8); if (focus_ == id) { buf[id] = s; char* e = nullptr; const double nv = std::strtod(s.c_str(), &e); if (e && e != s.c_str() && !*e) j[k] = isInt ? json((int)nv) : json(nv); } else buf.erase(id); };
    auto cyc = [&](float xa, float xb, const std::string& shown, int& ix, int n) { if (!vis(34 * u)) return false; const float bw = 30 * u; bool ch = false; if (button(dl, {xb - bw, y}, {xb, y + 34 * u}, ">", GREY, true, 0, false, 14)) { ix = (ix + n - 1) % n; ch = true; }
      if (button(dl, {xa, y}, {xa + bw, y + 34 * u}, "<", GREY, true, 0, false, 14)) { ix = (ix + 1) % n; ch = true; } dl->AddRectFilled({xa + bw + 2 * u, y}, {xb - bw - 2 * u, y + 34 * u}, rgb(0, 0, 0, 170)); label(dl, {(xa + xb) / 2, y + 8 * u}, shown, 14, .5f); return ch; };
    auto pick = [&](float xa, float xb, json& j, const char* k, const char* const (*L)[2], int n) { int ix = 0; const std::string cur = S(j, k); for (int i = 0; i < n; i++) if (cur == L[i][0]) ix = i; if (cyc(xa, xb, L[ix][1], ix, n)) j[k] = L[ix][0]; };
    auto who = [&](float xa, float xb, json& v) { int ix = 7; const std::string cur = v.is_string() ? v.get<std::string>() : ""; for (int i = 0; i < 8; i++) if (cur == WHO[i]) ix = i; if (cyc(xa, xb, storyCastName(WHO[ix]), ix, 8)) v = WHO[ix]; };
    auto toks = [&](float xa, float xb, json& j, const char* k) {   // a set of the creatures: each a toggle
      std::string cur = S(j, k); auto has = [&](const std::string& t) { return ("," + cur + ",").find("," + t + ",") != std::string::npos; }; const float bw = (xb - xa - 4 * 4 * u) / 5;
      for (int i = 0; i < 10; i++) { const float xr = xb - (i % 5) * (bw + 4 * u), yy = y + (i / 5) * 38 * u; if (yy + 34 * u < top || yy > bot) continue;
        if (button(dl, {xr - bw, yy}, {xr, yy + 34 * u}, ZT[i][1], CHIP, true, 0, has(ZT[i][0]), 13)) { std::string o; for (int q = 0; q < 10; q++) { const bool on = q == i ? !has(ZT[q][0]) : has(ZT[q][0]); if (on) o += (o.empty() ? "" : ",") + std::string(ZT[q][0]); } j[k] = o; cur = o; } }
      y += 76 * u; };
    auto box = [&](float h, ImU32 col) { if (vis(h)) dl->AddRectFilled({x0, y}, {mx1, y + h}, col, 4 * u); };
    const float L = 150 * u;   // the labels' column
    // its head: move it, delete it
    if (vis(40 * u)) { label(dl, {mx1, y + 8 * u}, "الفصل " + std::to_string(sel + 1), 18, 1, rgb(255, 207, 74));
      if (button(dl, {x0, y}, {x0 + 60 * u, y + 36 * u}, "فوق", GREY, sel > 0) && (int)N(chs[sel - 1], "part") == (int)N(c, "part")) { std::swap(chs[sel - 1], chs[sel]); sel--; changedList = true; }
      if (!changedList && button(dl, {x0 + 66 * u, y}, {x0 + 126 * u, y + 36 * u}, "تحت", GREY, sel + 1 < (int)chs.size()) && (int)N(chs[sel + 1], "part") == (int)N(c, "part")) { std::swap(chs[sel + 1], chs[sel]); sel++; changedList = true; }
      const bool ask = t_ - delT < 3; if (!changedList && button(dl, {x0 + 132 * u, y}, {x0 + 282 * u, y + 36 * u}, ask ? "متأكد؟" : "احذف الفصل", RED, chs.size() > 1)) { if (ask) { delT = -9; chs.erase(chs.begin() + sel); sel = std::max(0, sel - 1); changedList = true; } else delT = t_; } }
    if (changedList) { dl->PopClipRect(); buf.clear(); focus_ = 0; return; }
    y += 46 * u;
    lab(mx1, "العنوان"); txt(x0, mx1 - L, c, "title", "اسم الفصل", 40); y += 40 * u;
    lab(mx1, "الجزء"); { int p = std::clamp((int)N(c, "part"), 1, 2) - 1; if (cyc(mx1 - L - 260 * u, mx1 - L, p == 0 ? "BLOCK STORY MODE 1" : "BLOCK STORY MODE 2", p, 2)) { c["part"] = p + 1; json mv = c; chs.erase(chs.begin() + sel); int at = (int)chs.size(); for (int i = 0; i < (int)chs.size(); i++) if ((int)N(chs[i], "part") == p + 1) at = i + 1; else if ((int)N(chs[i], "part") > p + 1 && at == (int)chs.size()) at = i; chs.insert(chs.begin() + at, mv); sel = at; dl->PopClipRect(); buf.clear(); return; } } y += 40 * u;
    lab(mx1, "التاريخ (سنة / شهر / يوم)"); num(mx1 - L - 110 * u, mx1 - L, c, "y", true); num(mx1 - L - 180 * u, mx1 - L - 120 * u, c, "mo", true); num(mx1 - L - 250 * u, mx1 - L - 190 * u, c, "d", true); y += 40 * u;
    lab(mx1, "سطر التعريف"); txt(x0, mx1 - L, c, "blurb", "جملة تحت اسم الفصل", 160); y += 40 * u;
    lab(mx1, "الجو"); pick(mx1 - L - 220 * u, mx1 - L, c, "weather", WX, 7); y += 48 * u;
    // the places: where a «روح» step goes (metres from where the chapter starts; north is minus)
    if (!c.contains("sites") || !c["sites"].is_array()) c["sites"] = json::array(); json& sites = c["sites"];
    lab(mx1, "الأماكن (بالمتر من نقطة البداية · الشمال بالسالب)", 15, rgb(255, 207, 74)); y += 36 * u;
    for (int i = 0; i < (int)sites.size(); i++) { json& s = sites[i]; if (!s.is_array() || s.size() < 4) { s = json::array({"مكان", "camp", 0, 0}); }
      json o = {{"k", s[0]}, {"t", s[1]}, {"x", s[2]}, {"z", s[3]}}; const float w4 = (mw - 60 * u) / 4;
      txt(mx1 - w4, mx1, o, "k", "اسمه", 20); pick(mx1 - 2 * w4 - 6 * u, mx1 - w4 - 6 * u, o, "t", SIT, 14); lab(mx1 - 2 * w4 - 12 * u, "x"); num(mx1 - 3 * w4 + 20 * u, mx1 - 2 * w4 - 30 * u, o, "x", false); lab(mx1 - 3 * w4 + 10 * u, "z"); num(x0 + 50 * u, mx1 - 3 * w4 - 10 * u, o, "z", false);
      s = json::array({o["k"], o["t"], o["x"], o["z"]}); if (vis(34 * u) && button(dl, {x0, y}, {x0 + 40 * u, y + 34 * u}, "X", RED)) { sites.erase(sites.begin() + i); break; } y += 40 * u; }
    if (vis(36 * u) && button(dl, {mx1 - 160 * u, y}, {mx1, y + 34 * u}, "+ مكان", GREY)) { int n = (int)sites.size() + 1; sites.push_back(json::array({"مكان" + std::to_string(n), "camp", 0, -200})); } y += 50 * u;
    // the steps, in order
    if (!c.contains("steps") || !c["steps"].is_array()) c["steps"] = json::array(); json& steps = c["steps"];
    lab(mx1, "الخطوات (اللاعب يمشي عليها بالترتيب)", 15, rgb(255, 207, 74)); y += 36 * u;
    std::vector<std::pair<std::string, std::string>> siteL; for (auto& s : sites) if (s.is_array() && s.size() >= 4 && s[0].is_string()) siteL.push_back({s[0].get<std::string>(), s[0].get<std::string>()});
    for (int i = 0; i < (int)steps.size(); i++) { json& st = steps[i]; const std::string t = S(st, "t"); const float y0 = y; dl->AddRectFilled({x0, y0}, {mx1, y0 + 4 * u}, rgb(120, 92, 214, 200)); y += 10 * u;
      bool gone = false;
      if (vis(36 * u)) { label(dl, {mx1, y + 8 * u}, std::to_string(i + 1) + ".", 16, 1, rgb(255, 207, 74));
        if (button(dl, {x0, y}, {x0 + 40 * u, y + 34 * u}, "X", RED)) { steps.erase(steps.begin() + i); gone = true; }
        else if (button(dl, {x0 + 46 * u, y}, {x0 + 100 * u, y + 34 * u}, "فوق", GREY, i > 0)) { std::swap(steps[i - 1], steps[i]); gone = true; }
        else if (button(dl, {x0 + 106 * u, y}, {x0 + 160 * u, y + 34 * u}, "تحت", GREY, i + 1 < (int)steps.size())) { std::swap(steps[i + 1], steps[i]); gone = true; } }
      if (gone) break;
      pick(mx1 - 40 * u - 260 * u, mx1 - 40 * u, st, "t", TY, 9); if (S(st, "t") == "cine" && (!st.contains("shots") || !st["shots"].is_array() || st["shots"].empty())) st["shots"] = json::array({{{"d", 6}, {"lines", json::array({json::array({"you", "…"})})}}}); y += 42 * u;
      if (t == "cine") { json& shots = st["shots"];
        for (int h = 0; h < (int)shots.size(); h++) { json& sh = shots[h]; if (!sh.contains("lines") || !sh["lines"].is_array()) sh["lines"] = json::array();
          lab(mx1, "لقطة " + std::to_string(h + 1) + " · المدة (ث)", 14, rgb(190, 170, 255)); num(mx1 - L - 80 * u, mx1 - L, sh, "d", false); if (vis(34 * u) && button(dl, {x0, y}, {x0 + 110 * u, y + 34 * u}, "احذف اللقطة", RED, shots.size() > 1)) { shots.erase(shots.begin() + h); break; } y += 40 * u;
          lab(mx1, "عنوان كبير (اختياري)"); txt(mx1 - L - (mw - L) / 2 + 3 * u, mx1 - L, sh, "t0", "السطر الأول", 40); txt(x0, mx1 - L - (mw - L) / 2 - 3 * u, sh, "t1", "السطر الثاني", 60); y += 40 * u;
          json& lines = sh["lines"];
          for (int l = 0; l < (int)lines.size(); l++) { json& ln = lines[l]; if (!ln.is_array() || ln.size() < 2) ln = json::array({"you", ""}); who(mx1 - 200 * u, mx1, ln[0]); json o = {{"x", ln[1]}}; txt(x0 + 46 * u, mx1 - 206 * u, o, "x", "الكلام", 200); ln[1] = o["x"];
            if (vis(34 * u) && button(dl, {x0, y}, {x0 + 40 * u, y + 34 * u}, "X", RED)) { lines.erase(lines.begin() + l); break; } y += 40 * u; }
          if (vis(34 * u) && button(dl, {mx1 - 140 * u, y}, {mx1, y + 34 * u}, "+ سطر", GREY)) lines.push_back(json::array({"you", ""})); y += 42 * u; }
        if (vis(34 * u) && button(dl, {mx1 - 140 * u, y}, {mx1, y + 34 * u}, "+ لقطة", GREY)) shots.push_back({{"d", 6}, {"lines", json::array({json::array({"you", ""})})}}); y += 44 * u; }
      else {
        if (t == "say") { lab(mx1, "مين يتكلم"); if (!st.contains("who") || !st["who"].is_string() || S(st, "who").empty()) st["who"] = "radio"; who(mx1 - L - 220 * u, mx1 - L, st["who"]); y += 40 * u; }
        lab(mx1, t == "say" ? "الكلام" : "النص اللي يشوفه اللاعب"); txt(x0, mx1 - L, st, "text", "…", 160); y += 40 * u;
        if (t == "have" || t == "kill" || t == "place") { lab(mx1, "العدد"); num(mx1 - L - 100 * u, mx1 - L, st, "n", true); y += 40 * u; }
        if (t == "have") { lab(mx1, "وش يجمع"); if (S(st, "fam").empty() && !S(st, "ids").empty()) { lab(mx1 - L, "قطع محددة من القصة الأصلية"); if (vis(34 * u) && button(dl, {x0, y}, {x0 + 140 * u, y + 34 * u}, "غيّرها لعائلة", GREY)) { st["fam"] = "log"; st["ids"] = ""; } }
          else pick(mx1 - L - 220 * u, mx1 - L, st, "fam", FAM, 7); y += 40 * u; }
        if (t == "kill") { lab(mx1, "مين (ولا شي = أي أحد)"); y += 34 * u; toks(x0, mx1 - 10 * u, st, "types"); }
        if (t == "survive") { lab(mx1, "كم ثانية"); num(mx1 - L - 100 * u, mx1 - L, st, "sec", false); y += 40 * u; }
        if (t == "ride") { lab(mx1, "كم متر"); num(mx1 - L - 100 * u, mx1 - L, st, "m", false); y += 40 * u; }
        if (t == "go") { lab(mx1, "المكان"); int ix = 0; const std::string cur = S(st, "site"); for (int q = 0; q < (int)siteL.size(); q++) if (siteL[q].first == cur) ix = q;
          if (siteL.empty()) lab(mx1 - L, "أضف مكان فوق أول"); else { if (cur != siteL[ix].first) st["site"] = siteL[ix].first; if (cyc(mx1 - L - 220 * u, mx1 - L, siteL[ix].second, ix, (int)siteL.size())) st["site"] = siteL[ix].first; } y += 40 * u; }
        if (t == "have" || t == "ride" || !S(st, "hint").empty()) { lab(mx1, "تلميح"); txt(x0, mx1 - L, st, "hint", "اختياري", 120); y += 40 * u; }
        if (t != "say") {
          lab(mx1, "هجمات: كل كم ثانية / كم واحد"); num(mx1 - L - 80 * u, mx1 - L, st, "wvEvery", false); num(mx1 - L - 170 * u, mx1 - L - 90 * u, st, "wvN", true); y += 40 * u;
          if (N(st, "wvN") > 0 && N(st, "wvEvery") > 0) { lab(mx1, "مين يهجم"); y += 34 * u; if (S(st, "wvTypes").empty()) st["wvTypes"] = "walker"; toks(x0, mx1 - 10 * u, st, "wvTypes"); }
          lab(mx1, "صواريخ بعيدة (كل كم ثانية تقريبًا · 0 ما فيه)"); num(mx1 - L - 80 * u, mx1 - L, st, "strikes", true); y += 40 * u;
          lab(mx1, "صفارة إنذار"); if (vis(34 * u)) { const bool on = st.value("siren", false); if (button(dl, {mx1 - L - 120 * u, y}, {mx1 - L, y + 34 * u}, on ? "تشتغل" : "طافية", CHIP, true, 0, on, 14)) st["siren"] = !on; } y += 42 * u; } }
      if (vis(1)) dl->AddRect({x0, y0}, {mx1, y}, rgb(255, 255, 255, 30), 4 * u); y += 10 * u; }
    if (vis(36 * u)) { int ix = newT; if (cyc(mx1 - 260 * u, mx1, TY[ix][1], ix, 9)) newT = ix;
      if (button(dl, {mx1 - 420 * u, y}, {mx1 - 270 * u, y + 34 * u}, "+ أضف خطوة", GREEN)) { const std::string t = TY[newT][0]; json s = {{"t", t}, {"text", ""}};
        if (t == "kill") s.update({{"n", 5}, {"text", "اقتل 5"}}); if (t == "have") s.update({{"fam", "log"}, {"n", 10}, {"text", "اجمع 10 جذوع"}}); if (t == "survive") s.update({{"sec", 60}, {"text", "اصمد دقيقة"}});
        if (t == "place") s.update({{"n", 30}, {"text", "ابنِ 30 بلوكة"}}); if (t == "ride") s.update({{"m", 300}, {"text", "سوق 300 متر"}}); if (t == "night") s["text"] = "اصمد لين الصبح";
        if (t == "go") { s["site"] = siteL.empty() ? "" : siteL[0].first; s["text"] = "روح للمكان"; } if (t == "say") s.update({{"who", "radio"}, {"text", "…"}});
        if (t == "cine") s["shots"] = json::array({{{"d", 6}, {"lines", json::array({json::array({"you", ""})})}}}); steps.push_back(s); } }
    y += 60 * u; dl->PopClipRect();
    const float total = y + scr - top; scr = std::clamp(scr, 0.f, std::max(0.f, total - (bot - top)));
    if (total > bot - top) { const float th = (bot - top) * (bot - top) / total, ty = top + (bot - top - th) * (scr / std::max(1.f, total - (bot - top))); dl->AddRectFilled({x0 - 8 * u, ty}, {x0 - 3 * u, ty + th}, rgb(255, 255, 255, 90), 2 * u); }
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) { invView_ = -1; loaded = false; }
    return; }
  if (invView_ == 6) {   // the weapon studio: each model stands a block a centimetre; build it again and save
    static int page = 0; title(dl, disp, 26, "محرر السلاح"); label(dl, {disp.x / 2, y}, "السلاح يطلع في الاستوديو: كل بلوكة 20 سم = سنتي واحد في السلاح، ولونه من لون البلوكة. القبضة والفوهة تبقى في مكانها", 13.5f, .5f, rgb(210, 210, 210)); y += 34 * u;
    const std::vector<std::string> names = rvmNames ? rvmNames() : std::vector<std::string>(); const int per = 14, pages = std::max(1, ((int)names.size() + per - 1) / per); page = std::clamp(page, 0, pages - 1);
    const float cw = (W - 20 * u) / 2, rh = 46 * u;
    for (int i = page * per; i < std::min((int)names.size(), (page + 1) * per); i++) { const int j = i - page * per, col = j % 2, r = j / 2; const float xr = x1 - col * (cw + 20 * u), yy = y + r * (rh + 6 * u); const ImVec2 a(xr - cw, yy), b(xr, yy + rh);
      dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 5 * u); const bool has = rvmHasOv && rvmHasOv(names[i]); label(dl, {xr - 12 * u, yy + 12 * u}, names[i] + (has ? "  · شكل خاص" : ""), 15, 1, has ? rgb(255, 222, 40) : rgb(255, 255, 255));
      if (button(dl, {a.x + 8 * u, yy + 7 * u}, {a.x + 98 * u, yy + rh - 7 * u}, "افتح", YELLOW) && h.dev) { invView_ = -1; h.dev("studio:wpn:" + names[i]); return; }
      if (button(dl, {a.x + 104 * u, yy + 7 * u}, {a.x + 194 * u, yy + rh - 7 * u}, "الأصلي", GREY, has) && h.dev) h.dev("studioreset:wpn:" + names[i]); }
    if (pages > 1) { const float py = y + 7 * (rh + 6 * u) + 6 * u; if (button(dl, {disp.x / 2 + 70 * u, py}, {disp.x / 2 + 150 * u, py + 38 * u}, ">", GREY, page > 0)) page--; label(dl, {disp.x / 2, py + 9 * u}, std::to_string(page + 1) + " / " + std::to_string(pages), 15, .5f);
      if (button(dl, {disp.x / 2 - 150 * u, py}, {disp.x / 2 - 70 * u, py + 38 * u}, "<", GREY, page < pages - 1)) page++; }
    if (names.empty()) label(dl, {disp.x / 2, y + 40 * u}, "ما لقيت نماذج الأسلحة (rvm.bin)", 15, .5f, rgb(255, 120, 100));
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) invView_ = -1;
    return; }
  if (invView_ == 5) {   // the creatures' models: each one built in the character studio (its pieces on legs, body, arms and head)
    title(dl, disp, 26, "أشكال الكائنات"); label(dl, {disp.x / 2, y}, "ابنِ الشكل في الاستوديو داخل الحدود الملونة (كل قطعة = ربع حجمها على الكائن) واحفظه من Esc", 14, .5f, rgb(210, 210, 210)); y += 36 * u;
    struct E { std::string key, name; }; std::vector<E> es = {{"k3", "زومبي"}, {"k4", "زومبي راكض"}, {"k6", "زومبي ضخم"}, {"k7", "زومبي متفجر"}, {"k13", "زومبي الأسهم"}, {"k8", "مرتزق"}, {"k9", "مرتزق ثقيل"}, {"k14", "جني"}, {"k10", "حليف"}, {"k11", "قروي"}};
    for (auto& im : inventions().mobs) es.push_back({"i:" + im.name, im.name});
    const float cw = (W - 20 * u) / 2, rh = 46 * u;
    for (int i = 0; i < (int)es.size() && i < 24; i++) { const int col = i % 2, r = i / 2; const float xr = x1 - col * (cw + 20 * u), yy = y + r * (rh + 6 * u); if (yy > disp.y - 120 * u) break; const ImVec2 a(xr - cw, yy), b(xr, yy + rh);
      dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 5 * u); const bool has = hasMobVox && hasMobVox(es[i].key); label(dl, {xr - 12 * u, yy + 12 * u}, es[i].name + (has ? "  · شكل خاص" : ""), 15, 1, has ? rgb(255, 222, 40) : rgb(255, 255, 255));
      if (button(dl, {a.x + 8 * u, yy + 7 * u}, {a.x + 118 * u, yy + rh - 7 * u}, "ابنِ الشكل", YELLOW) && h.dev) { invView_ = -1; h.dev("charm:" + es[i].key + "|" + es[i].name); return; }
      if (button(dl, {a.x + 124 * u, yy + 7 * u}, {a.x + 214 * u, yy + rh - 7 * u}, "الأصلي", GREY, has) && h.dev) h.dev("mobvoxreset:" + es[i].key); }
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) invView_ = -1;
    return; }
  if (invView_ == 4) {   // the block painter: find a block, pick its top or its side, paint it 16 × 16
    static std::string q; static int pick = 0, face = 1; static uint32_t px[256]; static int loaded = -1; static uint32_t cur = 0xff8a7ac8;
    title(dl, disp, 26, "ارسم صور البلوكات"); const float lw = 300 * u; float yy = y;
    label(dl, {x1, yy}, "دوّر على بلوكة", 14, 1, rgb(220, 220, 220)); field(dl, 61, {x1 - lw, yy + 22 * u}, {x1, yy + 58 * u}, q, "اسمها", 30); yy += 66 * u;
    int shown = 0; for (int m = 1; m < 1000 && shown < 9; m++) { if (!MAT_NAME[m] || !*MAT_NAME[m] || !(MATS[m].has & 2) || MATS[m].k != 0) continue; if (!q.empty() && std::string(MAT_NAME[m]).find(q) == std::string::npos) continue;
      const ImVec2 a(x1 - lw, yy), b(x1, yy + 40 * u); const bool hv = hit(a, b); dl->AddRectFilled(a, b, pick == m ? rgb(255, 207, 74, 60) : hv ? rgb(255, 255, 255, 30) : rgb(0, 0, 0, 130), 4 * u);
      if (iconFn) iconFn(dl, m, {b.x - 38 * u, yy + 3 * u}, {b.x - 4 * u, yy + 37 * u}); label(dl, {b.x - 44 * u, yy + 10 * u}, MAT_NAME[m], 14, 1); if (hv && click_) { pick = m; loaded = -1; } yy += 44 * u; shown++; }
    if (!pick) { label(dl, {disp.x / 2 - 80 * u, y + 200 * u}, "اختر بلوكة من القائمة", 16, .5f, rgb(200, 200, 200)); }
    else { const int tile = face == 0 ? MATS[pick].t0 : MATS[pick].t1; if (loaded != tile) { if (!tileGet16(tile, px)) std::fill(px, px + 256, 0xff808080u); loaded = tile; }
      const float gx1 = x1 - lw - 30 * u, cs = std::min(26 * u, (disp.y - 230 * u) / 16), gx0 = gx1 - cs * 16, gy0 = y + 40 * u;
      label(dl, {gx1, y}, MAT_NAME[pick], 17, 1, rgb(255, 222, 40)); { const int f2 = chips(dl, {gx0, y + 0 * u - 2 * u}, 220 * u, {"الجوانب", "الوجه العلوي"}, face == 0 ? 1 : 0); const int nf = f2 == 1 ? 0 : 1; if (nf != face) { face = nf; loaded = -1; } }
      for (int yy2 = 0; yy2 < 16; yy2++) for (int xx = 0; xx < 16; xx++) { const uint32_t v = px[yy2 * 16 + xx]; const ImVec2 a(gx0 + xx * cs, gy0 + yy2 * cs), b(a.x + cs, a.y + cs);
          if ((v >> 24) < 128) { dl->AddRectFilled(a, b, ((xx + yy2) & 1) ? rgb(70, 70, 70) : rgb(110, 110, 110)); } else dl->AddRectFilled(a, b, rgb((v >> 16) & 255, (v >> 8) & 255, v & 255));
          if (hit(a, b)) { dl->AddRect(a, b, rgb(255, 255, 255), 0, 0, 1.5f * u); if (held_) px[yy2 * 16 + xx] = cur; if (ImGui::IsMouseClicked(1)) cur = v | 0xff000000u; } }
      dl->AddRect({gx0, gy0}, {gx0 + cs * 16, gy0 + cs * 16}, rgb(0, 0, 0), 0, 0, 2 * u);
      // the colours: the palette, see-through, and the one in use (right-click a pixel to take its colour)
      static const uint32_t PAL[20] = {0x141414, 0x4a4a4a, 0x9a9a9a, 0xf2f2f2, 0x8a5a2e, 0xd8c8a0, 0xc84a4a, 0xe8a23a, 0xf0d84a, 0x5ab45a, 0x2e7a3a, 0x3a9a8a, 0x4a8ae8, 0x2a3a8a, 0xb04ac8, 0xe87ab0, 0x6a4a2a, 0xa07850, 0x7a7a6a, 0x3a2a1a};
      const float pw = 30 * u; float py = gy0; const float pxl = gx0 - 20 * u - pw * 2 - 6 * u;
      for (int i = 0; i < 20; i++) { const ImVec2 a(pxl + (i % 2) * (pw + 6 * u), py + (i / 2) * (pw + 6 * u)), b(a.x + pw, a.y + pw); dl->AddRectFilled(a, b, rgb((PAL[i] >> 16) & 255, (PAL[i] >> 8) & 255, PAL[i] & 255), 3 * u);
        dl->AddRect(a, b, (cur & 0xffffff) == PAL[i] && (cur >> 24) ? rgb(255, 222, 40) : rgb(0, 0, 0), 3 * u, 0, 2 * u); if (hit(a, b) && click_) cur = 0xff000000u | PAL[i]; }
      py += 10 * (pw + 6 * u) + 6 * u; if (button(dl, {pxl, py}, {pxl + pw * 2 + 6 * u, py + 34 * u}, "شفاف", CHIP, true, 0, (cur >> 24) == 0, 13)) cur = 0; py += 42 * u;
      dl->AddRectFilled({pxl, py}, {pxl + pw * 2 + 6 * u, py + 30 * u}, (cur >> 24) ? rgb((cur >> 16) & 255, (cur >> 8) & 255, cur & 255) : rgb(90, 90, 90), 3 * u);
      const float by = gy0 + cs * 16 + 14 * u;
      if (button(dl, {gx1 - 180 * u, by}, {gx1, by + 44 * u}, "حفظ", YELLOW, true, 1)) { tileSet16(tile, px); if (h.dev) h.dev("inv"); devStatus = std::string("انحفظت صورة «") + MAT_NAME[pick] + "»"; }
      if (button(dl, {gx1 - 370 * u, by}, {gx1 - 190 * u, by + 44 * u}, "الأصلي", GREY)) { tileReset(tile); loaded = -1; if (h.dev) h.dev("inv"); devStatus = "رجعت الصورة الأصلية"; }
      if (button(dl, {gx1 - 560 * u, by}, {gx1 - 380 * u, by + 44 * u}, "امسح", GREY)) std::fill(px, px + 256, cur);
      { static uint32_t clip[256]; static bool hasClip = false; const float by2 = by + 52 * u;   // copy a face, paste it on another, flip it (the original's skin editor)
        if (button(dl, {gx1 - 180 * u, by2}, {gx1, by2 + 40 * u}, "انسخ الوجه", GREY, true, 0, false, 14)) { std::copy(px, px + 256, clip); hasClip = true; devStatus = "نسخت الوجه"; }
        if (button(dl, {gx1 - 370 * u, by2}, {gx1 - 190 * u, by2 + 40 * u}, "الصق", GREY, hasClip, 0, false, 14)) std::copy(clip, clip + 256, px);
        if (button(dl, {gx1 - 560 * u, by2}, {gx1 - 380 * u, by2 + 40 * u}, "اقلب", GREY, true, 0, false, 14)) for (int yy = 0; yy < 16; yy++) std::reverse(px + yy * 16, px + yy * 16 + 16); } }
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) invView_ = -1;
    return; }
  if (invView_ == 3) {   // the studio: the ready-made things you can rebuild
    title(dl, disp, 26, "الاستوديو"); label(dl, {disp.x / 2, y}, "افتح التصميم في عالم مسطح، عدّله بأدوات اللعبة، واحفظه من Esc: يصير هو اللي يطلع في اللعبة", 14, .5f, rgb(210, 210, 210)); y += 36 * u;
    static const char* ID[13] = {"roadster", "raptor", "stargate", "tower", "keep", "temple", "crypt", "camp", "mine", "spire", "ice", "ruin", "lab"};
    static const char* NM[13] = {"سيارة سهم", "RAPTOR", "البوابة النجمية", "برج المرتزقة", "القلعة المهجورة", "المعبد الصحراوي", "سرداب الموتى", "معسكر الحرب", "المنجم المهجور", "برج الساحر", "الحصن الجليدي", "الأطلال الملعونة", "المختبر السري"};
    const float cw = (W - 20 * u) / 2, rh = 50 * u;
    for (int i = 0; i < 13; i++) { const int col = i % 2, r = i / 2; const float xr = x1 - col * (cw + 20 * u), yy = y + r * (rh + 8 * u); const ImVec2 a(xr - cw, yy), b(xr, yy + rh); dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 5 * u);
      label(dl, {xr - 12 * u, yy + 13 * u}, NM[i], 16, 1); label(dl, {xr - 12 * u - tsz(bodyFont(), 16 * u, pge::visualText(NM[i])).x - 10 * u, yy + 17 * u}, i < 2 ? "مركبة" : i == 2 ? "بوابة" : "دنجن", 12, 1, rgb(170, 170, 170));
      if (button(dl, {a.x + 8 * u, yy + 8 * u}, {a.x + 98 * u, yy + rh - 8 * u}, "افتح", YELLOW) && h.dev) { invView_ = -1; h.dev(std::string("studio:") + ID[i]); return; }
      if (button(dl, {a.x + 104 * u, yy + 8 * u}, {a.x + 204 * u, yy + rh - 8 * u}, "الأصلي", GREY) && h.dev) h.dev(std::string("studioreset:") + ID[i]); }
    if (!devStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, devStatus, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) invView_ = -1;
    return; }
  if (invView_ == 0) {
    title(dl, disp, 26, "اختراعاتي"); label(dl, {disp.x / 2, y}, "اللي تخترعه يطلع في الإبداع (تبويب «اختراعاتي») وفي كل عوالمك", 14, .5f, rgb(210, 210, 210)); y += 34 * u;
    const float hw = (W - 20 * u) / 2;
    if (button(dl, {x1 - hw, y}, {x1, y + 46 * u}, "+ بلوكة جديدة", YELLOW, (int)I.blocks.size() < INV_BN, 1)) { fb = InvBlock(); invEdit_ = -1; invView_ = 1; return; }
    if (button(dl, {x0, y}, {x0 + hw, y + 46 * u}, "+ وحش جديد", YELLOW, (int)I.mobs.size() < INV_MN, 1)) { fm = InvMob(); invEdit_ = -1; invView_ = 2; return; } y += 60 * u;
    label(dl, {x1, y}, "البلوكات (" + std::to_string(I.blocks.size()) + "/" + std::to_string(INV_BN) + ")", 16, 1, rgb(255, 222, 40)); label(dl, {x0 + hw, y}, "الوحوش (" + std::to_string(I.mobs.size()) + "/" + std::to_string(INV_MN) + ")", 16, 1, rgb(255, 222, 40)); y += 30 * u;
    auto row = [&](float xr, float yy, const std::string& nm, const std::string& sub, uint32_t col, int itemId, bool isB, int idx) { const ImVec2 a(xr - hw, yy), b(xr, yy + 54 * u); dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 5 * u);
      if (iconFn) iconFn(dl, itemId, {b.x - 50 * u, yy + 5 * u}, {b.x - 6 * u, yy + 49 * u}); else dl->AddRectFilled({b.x - 44 * u, yy + 10 * u}, {b.x - 10 * u, yy + 44 * u}, rgb((col >> 16) & 255, (col >> 8) & 255, col & 255));
      label(dl, {b.x - 58 * u, yy + 5 * u}, nm, 15, 1); label(dl, {b.x - 58 * u, yy + 29 * u}, sub, 11.5f, 1, rgb(180, 180, 180));
      const int key = isB ? idx : 1000 + idx; if (button(dl, {a.x + 8 * u, yy + 10 * u}, {a.x + 88 * u, yy + 44 * u}, invDel_ == key ? "متأكد؟" : "احذف", RED)) { if (invDel_ == key) { invDel_ = -1; return 2; } invDel_ = key; }
      if (button(dl, {a.x + 94 * u, yy + 10 * u}, {a.x + 174 * u, yy + 44 * u}, "عدّل", GREY)) return 1; return 0; };
    float yb = y; for (int i = 0; i < (int)I.blocks.size() && yb < disp.y - 130 * u; i++) { const InvBlock& b = I.blocks[i]; char sb[64]; std::snprintf(sb, sizeof sb, "صلابة %.1f%s%s", b.hard, b.glow ? " · تضوي" : "", b.ore ? " · خام" : "");
      const int r = row(x1, yb, b.name, sb, b.col, INV_B0 + i, true, i); if (r == 1) { fb = b; invEdit_ = i; invView_ = 1; return; } if (r == 2) { I.blocks.erase(I.blocks.begin() + i); applyAll("انحذفت البلوكة"); return; } yb += 60 * u; }
    if (I.blocks.empty()) label(dl, {x1, yb}, "ما اخترعت بلوكات للحين", 13, 1, rgb(170, 170, 170));
    float ym = y; for (int i = 0; i < (int)I.mobs.size() && ym < disp.y - 130 * u; i++) { const InvMob& m = I.mobs[i]; char sb[96]; std::snprintf(sb, sizeof sb, "صحة %.0f · ضربة %.0f%s", m.hp, m.dmg, m.night ? " · يطلع بالليل" : "");
      const int r = row(x0 + hw, ym, m.name, sb, m.col, INV_E0 + i, false, i); if (r == 1) { fm = m; invEdit_ = i; invView_ = 2; return; } if (r == 2) { I.mobs.erase(I.mobs.begin() + i); applyAll("انحذف الوحش"); return; } ym += 60 * u; }
    if (I.mobs.empty()) label(dl, {x0 + hw, ym}, "ما اخترعت وحوش للحين", 13, 1, rgb(170, 170, 170));
    if (!invStatus_.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, invStatus_, 14, .5f, rgb(255, 207, 74));
    if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) invView_ = -1;
    return; }
  const bool isB = invView_ == 1; title(dl, disp, 26, isB ? (invEdit_ < 0 ? "بلوكة جديدة" : "عدّل البلوكة") : (invEdit_ < 0 ? "وحش جديد" : "عدّل الوحش"));
  const float cw = (W - 30 * u) / 2, xr = x1, xl = x0 + cw; std::string& nm = isB ? fb.name : fm.name; std::string& ds = isB ? fb.desc : fm.desc;
  float yr = y; label(dl, {xr, yr}, "الاسم", 14, 1, rgb(220, 220, 220)); field(dl, 41, {xr - cw, yr + 22 * u}, {xr, yr + 58 * u}, nm, isB ? "مثلًا: حجر القمر" : "مثلًا: حارس الكهف", 40); yr += 66 * u;
  label(dl, {xr, yr}, isB ? "وصفها وفايدتها" : "وصفه", 14, 1, rgb(220, 220, 220)); field(dl, 42, {xr - cw, yr + 22 * u}, {xr, yr + 58 * u}, ds, isB ? "وش تسوي؟" : "", 120); yr += 68 * u;
  float yl = y;
  if (isB) {
    label(dl, {xr, yr}, "لونها", 14, 1, rgb(220, 220, 220)); yr += 24 * u + swatches(xr, yr + 24 * u, cw, fb.col) + 12 * u;
    char hb[48]; std::snprintf(hb, sizeof hb, "صلابتها: %.1f ثانية بدون أداة", fb.hard); label(dl, {xr, yr}, hb, 14, 1, rgb(220, 220, 220)); slider(dl, 43, {xr - cw, yr + 24 * u}, cw, fb.hard, .1f, 30, .1f); yr += 62 * u;
    label(dl, {xl, yl}, "تضوي (تنوّر حولها)", 14, 1, rgb(220, 220, 220)); fb.glow = chips(dl, {xl - cw, yl + 22 * u}, cw, {"لا", "نعم"}, fb.glow ? 1 : 0) == 1; yl += 64 * u;
    label(dl, {xl, yl}, "شفافة (زي الزجاج)", 14, 1, rgb(220, 220, 220)); fb.tr = chips(dl, {xl - cw, yl + 22 * u}, cw, {"لا", "نعم"}, fb.tr ? 1 : 0) == 1; yl += 64 * u;
    label(dl, {xl, yl}, "تطلع في العالم كخام (في العوالم الجديدة)", 14, 1, rgb(220, 220, 220)); fb.ore = chips(dl, {xl - cw, yl + 22 * u}, cw, {"لا", "نعم"}, fb.ore ? 1 : 0) == 1; yl += 64 * u;
    float fu = (float)fb.fuel; label(dl, {xl, yl}, fb.fuel ? "وقود في الفرن: " + std::to_string(fb.fuel) + " ثانية" : std::string("وقود في الفرن: لا"), 14, 1, rgb(220, 220, 220)); slider(dl, 44, {xl - cw, yl + 24 * u}, cw, fu, 0, 600, 10); fb.fuel = (int)fu; yl += 60 * u;
    label(dl, {xl, yl}, "لما تنكسر تعطي", 14, 1, rgb(220, 220, 220)); { std::vector<std::string> o(INV_BDROP, INV_BDROP + 10); const int k = chips(dl, {xl - cw, yl + 22 * u}, cw, o, dropIx(fb.dropM, INV_BDROP, 10)); fb.dropM = k == 0 ? 0 : invIdOf(INV_BDROP[k]); } yl += 22 * u + 4 * 40 * u;
    if (fb.dropM) { float dc = (float)fb.dropC; label(dl, {xl, yl}, "العدد: " + std::to_string(fb.dropC), 14, 1, rgb(220, 220, 220)); slider(dl, 45, {xl - cw, yl + 24 * u}, cw, dc, 1, 64, 1); fb.dropC = (int)dc; yl += 56 * u; } }
  else {
    label(dl, {xr, yr}, "مبني على (جسمه وطريقة قتاله)", 14, 1, rgb(220, 220, 220)); { int cur = 0; for (int i = 0; i < 9; i++) if (INV_BASES[i] == fm.base) cur = i; std::vector<std::string> o(INV_BASEN, INV_BASEN + 9); fm.base = INV_BASES[chips(dl, {xr - cw, yr + 22 * u}, cw, o, cur)]; } yr += 22 * u + 3 * 40 * u + 6 * u;
    label(dl, {xr, yr}, "لونه", 14, 1, rgb(220, 220, 220)); yr += 22 * u + swatches(xr, yr + 22 * u, cw, fm.col) + 8 * u;
    label(dl, {xr, yr}, "لونه الثاني", 14, 1, rgb(220, 220, 220)); yr += 22 * u + swatches(xr, yr + 22 * u, cw, fm.col2) + 8 * u;
    auto sl = [&](int id, const std::string& l, float& v, float lo, float hi, float st) { label(dl, {xl, yl}, l, 14, 1, rgb(220, 220, 220)); slider(dl, id, {xl - cw, yl + 22 * u}, cw, v, lo, hi, st); yl += 54 * u; };
    char b[64]; std::snprintf(b, sizeof b, "الصحة: %.0f", fm.hp); sl(51, b, fm.hp, 1, 2000, 1); std::snprintf(b, sizeof b, "الضربة: %.0f", fm.dmg); sl(52, b, fm.dmg, 0, 200, 1);
    std::snprintf(b, sizeof b, "السرعة: × %.1f", fm.spd); sl(53, b, fm.spd, .2f, 4, .1f); std::snprintf(b, sizeof b, "الحجم: × %.1f", fm.scale); sl(54, b, fm.scale, .3f, 4, .1f);
    float nt = (float)fm.night; sl(55, fm.night ? "يطلع بالليل: لين " + std::to_string(fm.night) + " مع الزومبي" : std::string("يطلع بالليل: لا (من البيضة بس)"), nt, 0, 50, 1); fm.night = (int)nt;
    label(dl, {xl, yl}, "لما يموت يعطي", 14, 1, rgb(220, 220, 220)); { std::vector<std::string> o(INV_MDROP, INV_MDROP + 9); const int k = chips(dl, {xl - cw, yl + 22 * u}, cw, o, dropIx(fm.dropM, INV_MDROP, 9)); fm.dropM = k == 0 ? 0 : invIdOf(INV_MDROP[k]); } yl += 22 * u + 3 * 40 * u; }
  // save / cancel
  const float by = disp.y - 62 * u; std::string trimmed = nm; while (!trimmed.empty() && trimmed.back() == ' ') trimmed.pop_back();
  if (!invStatus_.empty()) label(dl, {disp.x / 2, by - 30 * u}, invStatus_, 14, .5f, rgb(255, 120, 100));
  if (button(dl, {disp.x / 2 + 10 * u, by}, {disp.x / 2 + 250 * u, by + 46 * u}, invEdit_ < 0 ? (isB ? "اخترعها" : "اخترعه") : "حفظ", YELLOW, true, 1)) {
    if (trimmed.empty()) { invStatus_ = isB ? "اكتب اسم البلوكة" : "اكتب اسم الوحش"; return; }
    if (isB) { const int same = invIdOf(trimmed); if (same && !(invEdit_ >= 0 && same == INV_B0 + invEdit_) && !(same >= INV_B0 && same < INV_B0 + INV_BN)) { invStatus_ = "فيه بلوك بنفس الاسم"; return; }
      fb.name = trimmed; if (invEdit_ >= 0 && invEdit_ < (int)I.blocks.size()) I.blocks[invEdit_] = fb; else I.blocks.push_back(fb); applyAll((invEdit_ < 0 ? "اخترعت «" : "انحفظت «") + trimmed + "»"); }
    else { fm.name = trimmed; if (invEdit_ >= 0 && invEdit_ < (int)I.mobs.size()) I.mobs[invEdit_] = fm; else I.mobs.push_back(fm); applyAll((invEdit_ < 0 ? "اخترعت «" : "انحفظ «") + trimmed + "» · بيضته في الإبداع"); }
    return; }
  if (button(dl, {disp.x / 2 - 250 * u, by}, {disp.x / 2 - 10 * u, by + 46 * u}, "إلغاء", GREY)) { invView_ = 0; invStatus_.clear(); }
}

void Menu::creditsScr(ImDrawList* dl, ImVec2 disp) {
  title(dl, disp, 40, "الكريدت"); float y = 120 * u_;
  const char* L[] = {"BLOCK I C++", "Premium Studio", "", "المحرك: Premium Engine", "تحسين الصورة: Real Premium Generation (RPG)", "", "الخطوط: IBM Plex Sans Arabic · Pixelify Sans · Reem Kufi (رخصة OFL)",
                     "خريطة الأرض: Natural Earth", "Dear ImGui · SDL2 · GLM · stb · pl_mpeg", "", "شكرًا لأنك تلعب"};
  for (const char* l : L) { if (*l) label(dl, {disp.x / 2, y}, l, l == L[0] ? 26 : 16, .5f, l == L[0] ? rgb(255, 222, 40) : rgb(255, 255, 255)); y += (l == L[0] ? 40 : 30) * u_; }
  if (button(dl, {disp.x / 2 - 150 * u_, 620 * u_}, {disp.x / 2 + 150 * u_, 666 * u_}, "رجوع")) go(MAIN);
}

// ---------------------------------------------------------------- التروفيات · شخصيتي · جزر المبدعين
void Menu::trophiesScr(ImDrawList* dl, ImVec2 disp) {
  drawTrophyList(dl, {disp.x, disp.y - 70 * u_}, u_, troScroll_);
  if (button(dl, {disp.x / 2 - 150 * u_, disp.y - 60 * u_}, {disp.x / 2 + 150 * u_, disp.y - 16 * u_}, "رجوع")) go(MAIN);
}
void Menu::charScr(ImDrawList* dl, ImVec2 disp) {
  title(dl, disp, 26, "شخصيتي"); const float u = u_, W = 900 * u, x0 = disp.x / 2 - W / 2, top = 90 * u;
  dl->AddRectFilled({x0, top}, {x0 + 300 * u, top + 470 * u}, rgb(0, 0, 0, 120), 6 * u); drawCharPreview(dl, x0 + 150 * u, top + 25 * u, 420 * u);
  CharLook& L = charLook(); bool changed = false;
  struct Row { const char* n; uint32_t* v; std::vector<uint32_t> c; };
  Row rows[6] = {{"البشرة", &L.skin, {0xf3d2b3, 0xe2b48f, 0xc89a72, 0xa97852, 0x8a5a3a, 0x6a4128, 0x4a2c1a, 0x3a2216}},
                 {"الشعر", &L.hair, {0x0e0e0e, 0x2b1d14, 0x4a3020, 0x7a4a24, 0xb8863b, 0xe2c26a, 0x9a9a9a, 0x8a1e1e}},
                 {"القميص", &L.shirt, {0x2e6fb0, 0xb02e2e, 0x2e8a3a, 0xe8e8e8, 0x1e1e1e, 0x5b5b3a, 0xd08a1e, 0x6a2e9a}},
                 {"البنطلون", &L.pants, {0x2f3a4a, 0x1e1e1e, 0x5a4a32, 0x3d3d2a, 0x22395a, 0x8a8a8a, 0x6a2a2a, 0xd8c8a0}},
                 {"الحذاء", &L.shoes, {0x1e1e1e, 0x4a3020, 0xe8e8e8, 0x7a2020, 0x2a3a5a, 0x6a6a6a, 0xb08a5a, 0x2a4a2a}},
                 {"العيون", &L.eyes, {0x2a5a8a, 0x3a2a1a, 0x2a6a3a, 0x6a6a6a, 0x1a1a1a, 0x5a3a1a, 0x4a8aba, 0x8a6a2a}}};
  const float rx1 = x0 + W, sw = 46 * u, gap = 10 * u; float y = top + 6 * u;
  for (auto& r : rows) { label(dl, {rx1, y}, r.n, 17, 1); y += 28 * u;
    for (int i = 0; i < 8; i++) { const float bx1 = rx1 - i * (sw + gap), bx0 = bx1 - sw; const ImVec2 a(bx0, y), b(bx1, y + sw * .7f); const uint32_t c = r.c[i];
      dl->AddRectFilled(a, b, rgb((c >> 16) & 255, (c >> 8) & 255, c & 255), 4 * u); const bool on = *r.v == c; dl->AddRect(a, b, on ? rgb(255, 222, 40) : rgb(0, 0, 0, 160), 4 * u, 0, (on ? 3 : 1.5f) * u);
      if (hit(a, b) && click_) { *r.v = c; changed = true; } }
    y += sw * .7f + 16 * u; }
  if (changed) charSave();
  if (devOn || !charVox().empty()) {   // the character built block by block (وضع المطور)
    const bool has = !charVox().empty(); const float cy0 = top + 478 * u;   // under the picture
    if (has) { const int k = chips(dl, {x0, cy0}, 300 * u, {"جاهزة", "مبنية بالقطع"}, charVoxOn() ? 1 : 0); if ((k == 1) != charVoxOn()) { charVoxOn() = k == 1; charVoxSave(); } }
    else label(dl, {x0 + 150 * u, cy0 + 8 * u}, "الشخصية بالقطع: المطور ← «ابنِ شخصيتك»", 13, .5f, rgb(200, 200, 200)); }
  label(dl, {rx1, y + 4 * u}, "تشوف شخصيتك في اللعبة بزر F5", 13, 1, rgb(220, 220, 220));
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) go(MAIN);
}
void Menu::islandsScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  title(dl, disp, 26, "جزر المبدعين"); const float u = u_, W = std::min(disp.x - 60 * u, 860 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; float top = 92 * u;
  { const char* T[3] = {"الرسمية", "جزري", "جزر اللاعبين"}; const float tw = (W - 20 * u) / 3;   // the tabs (right to left)
    for (int i = 0; i < 3; i++) { const float bx1 = x1 - i * (tw + 10 * u); if (button(dl, {bx1 - tw, top}, {bx1, top + 42 * u}, T[i], islTab == i ? YELLOW : GREY, true, 0, islTab == i) && islTab != i) { islTab = i; listScroll_ = 0; islNewOpen = false; islMenuId.clear(); islDelAsk_.clear(); if (i == 2 && h.isl) h.isl("netlist", ""); } } }
  top += 58 * u; const float bot = disp.y - 96 * u;
  auto row = [&](float y, float hgt) { const ImVec2 a(x0, y), b(x1, y + hgt); dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 6 * u); return hit(a, b); };
  auto smallBtn = [&](float& bx, float y, const std::string& t, BtnStyle st, bool en = true) { const float w = std::max(84.f * u, 26 * u + (float)t.size() * 4.2f * u); const bool r = button(dl, {bx, y}, {bx + w, y + 36 * u}, t, st, en && !islBusy, 0, false, 14); bx += w + 8 * u; return r; };
  if (islTab == 0) {   // the official one
    const ImVec2 a(x0, top), b(x1, top + 150 * u); dl->AddRectFilled(a, b, rgb(20, 8, 8, 220), 8 * u); dl->AddRect(a, b, rgb(170, 20, 20), 8 * u, 0, 2 * u);
    label(dl, {b.x - 24 * u, top + 12 * u}, "ZOMBIE ROUND", 28, 1, rgb(220, 30, 30));
    label(dl, {b.x - 24 * u, top + 54 * u}, "كل جولة يجون أكثر وأسرع. اجمع نقاط من كل طلقة وكل قتلة، واشترِ أسلحة من الجدران وصندوق الأسلحة والمشروبات.", 14, 1, rgb(235, 235, 235));
    label(dl, {b.x - 24 * u, top + 78 * u}, "حياة وحدة · تبدأ بمسدس · مكافآت تطيح من الزومبي · كم جولة تصمد؟", 12.5f, 1, rgb(190, 190, 190));
    if (part("isl-zombie") && part("isl-zombie")->has) { if (button(dl, {x0 + 24 * u, top + 98 * u}, {x0 + 264 * u, top + 138 * u}, "العب", GREEN, true, 1) && h.island) h.island(0); }
    else partGate(dl, {x0 + 24 * u, top + 98 * u}, {x0 + 324 * u, top + 138 * u}, "isl-zombie", h);
    const float t2 = top + 162 * u; const ImVec2 c(x0, t2), d(x1, t2 + 138 * u); dl->AddRectFilledMultiColor(c, d, rgb(20, 40, 70, 230), rgb(20, 40, 70, 230), rgb(10, 18, 30, 230), rgb(10, 18, 30, 230)); dl->AddRect(c, d, rgb(90, 160, 232), 8 * u, 0, 2 * u);
    label(dl, {d.x - 24 * u, t2 + 12 * u}, "مدينتي", 28, 1, rgb(120, 190, 255));
    label(dl, {d.x - 24 * u, t2 + 52 * u}, "ابنِ مدينة من الصفر، من فوق: طرق، سكني وتجاري وصناعي، كهرباء وماء، والمدينة تكبر بروحها.", 14, 1, rgb(235, 235, 235));
    if (part("isl-city") && part("isl-city")->has) { if (button(dl, {x0 + 24 * u, t2 + 86 * u}, {x0 + 264 * u, t2 + 126 * u}, "العب", GREEN, true, 1) && h.island) h.island(1); }
    else partGate(dl, {x0 + 24 * u, t2 + 86 * u}, {x0 + 324 * u, t2 + 126 * u}, "isl-city", h);
    const float t3 = t2 + 150 * u; const ImVec2 e(x0, t3), f(x1, t3 + 138 * u); dl->AddRectFilledMultiColor(e, f, rgb(70, 46, 20, 230), rgb(70, 46, 20, 230), rgb(30, 20, 10, 230), rgb(30, 20, 10, 230)); dl->AddRect(e, f, rgb(240, 176, 64), 8 * u, 0, 2 * u);   // the event: Riyadh
    label(dl, {f.x - 24 * u, t3 + 12 * u}, "جراند الحياة الواقعية", 28, 1, rgb(240, 176, 64));
    label(dl, {f.x - 24 * u, t3 + 52 * u}, "الرياض على خريطتها الحقيقية: برج المملكة والفيصلية والمصمك وبرج التلفزيون. الخريطة ثابتة: ما فيها كسر ولا بناء.", 14, 1, rgb(235, 235, 235));
    if (part("world") && part("world")->has) { if (button(dl, {x0 + 24 * u, t3 + 86 * u}, {x0 + 264 * u, t3 + 126 * u}, "العب", GREEN, true, 1) && h.island) h.island(2); }
    else partGate(dl, {x0 + 24 * u, t3 + 86 * u}, {x0 + 324 * u, t3 + 126 * u}, "world", h); }
  else if (islTab == 1 && islNewOpen) {   // a new island: its name, what it says, its ground and how it's played
    float y = top; label(dl, {x1, y}, "اسم الجزيرة", 15, 1, rgb(220, 220, 220)); field(dl, 31, {x0, y + 24 * u}, {x1, y + 64 * u}, islNewName, "مثلاً: باركور السماء", 48); y += 80 * u;
    label(dl, {x1, y}, "وصف قصير (اختياري)", 15, 1, rgb(220, 220, 220)); field(dl, 32, {x0, y + 24 * u}, {x1, y + 64 * u}, islNewDesc, "وش يسوي اللاعب في جزيرتك؟", 200); y += 84 * u;
    const float hw = (W - 10 * u) / 2;
    if (button(dl, {x1 - hw, y}, {x1, y + 44 * u}, std::string("الأرض: ") + (islNewFlat ? "مسطحة" : "طبيعية"))) islNewFlat = !islNewFlat;
    if (button(dl, {x0, y}, {x0 + hw, y + 44 * u}, std::string("اللعب فيها: ") + (islNewMode == 's' ? "نجاة" : "إبداع"))) islNewMode = islNewMode == 's' ? 'c' : 's'; y += 60 * u;
    label(dl, {x1, y}, "تبنيها بوضع الإبداع، ومن قائمة اللعبة تحط نقطة البداية. اللي يلعبها يبدأ منها كل مرة من جديد.", 13, 1, rgb(180, 180, 180)); y += 34 * u;
    if (button(dl, {x1 - 240 * u, y}, {x1, y + 46 * u}, "سوّ الجزيرة", GREEN, !islNewName.empty(), 1) && h.isl) { islNewOpen = false; h.isl("new", ""); return; }
    if (button(dl, {x1 - 490 * u, y}, {x1 - 250 * u, y + 46 * u}, "إلغاء")) islNewOpen = false; }
  else if (islTab == 1 && !islMenuId.empty()) {   // an island's own main menu: its title, line, colour and where it sits (shown when players come in)
    float y = top; label(dl, {x1, y}, "عنوان القائمة الرئيسية", 15, 1, rgb(220, 220, 220)); field(dl, 33, {x0, y + 24 * u}, {x1, y + 64 * u}, islMenuTitle, "اسم الجزيرة", 48); y += 80 * u;
    label(dl, {x1, y}, "سطر تحت العنوان", 15, 1, rgb(220, 220, 220)); field(dl, 34, {x0, y + 24 * u}, {x1, y + 64 * u}, islMenuSub, "مثلاً: وصّل للقمة قبل الكل", 120); y += 84 * u;
    const float hw = (W - 10 * u) / 2; static const char* PN[3] = {"بالنص", "يمين", "يسار"}; static const char* CN[6] = {"ذهبي", "أخضر", "أزرق", "أحمر", "بنفسجي", "أبيض"};
    if (button(dl, {x1 - hw, y}, {x1, y + 44 * u}, std::string("اللون: ") + CN[islMenuCol % 6])) islMenuCol = (islMenuCol + 1) % 6;
    if (button(dl, {x0, y}, {x0 + hw, y + 44 * u}, std::string("مكانها: ") + PN[islMenuPos % 3])) islMenuPos = (islMenuPos + 1) % 3; y += 58 * u;
    { const uint32_t A = ISL_COLS[islMenuCol % 6]; const float pw = 320 * u, ph = 120 * u, px0 = disp.x / 2 - pw / 2; dl->AddRectFilled({px0, y}, {px0 + pw, y + ph}, rgb(30, 60, 40), 6 * u);   // a small preview
      const float bx = islMenuPos == 1 ? px0 + pw - 120 * u : islMenuPos == 2 ? px0 + 12 * u : px0 + pw / 2 - 54 * u; dl->AddRectFilled({bx, y + 14 * u}, {bx + 108 * u, y + 30 * u}, IM_COL32((A >> 16) & 255, (A >> 8) & 255, A & 255, 255), 3 * u);
      dl->AddRectFilled({bx + 10 * u, y + 46 * u}, {bx + 98 * u, y + 64 * u}, rgb(20, 22, 26)); dl->AddRectFilled({bx + 10 * u, y + 72 * u}, {bx + 98 * u, y + 90 * u}, rgb(90, 24, 24)); y += ph + 14 * u; }
    if (button(dl, {x1 - 240 * u, y}, {x1, y + 46 * u}, "احفظ القائمة", GREEN, true, 1) && h.isl) { h.isl("menu", islMenuId); islMenuId.clear(); return; }
    if (button(dl, {x1 - 490 * u, y}, {x1 - 250 * u, y + 46 * u}, "إلغاء")) islMenuId.clear(); }
  else if (islTab == 1) {   // my islands: made here, or downloaded from the players
    if (button(dl, {x1 - 240 * u, top}, {x1, top + 44 * u}, "جزيرة جديدة", GREEN, islMine.size() < 30, 1)) { islNewOpen = true; islNewName.clear(); islNewDesc.clear(); islNewFlat = true; islNewMode = 's'; focus_ = 31; }
    const float lt = top + 56 * u, rh = 76 * u; if (islMine.empty()) label(dl, {disp.x / 2, lt + 60 * u}, "ما عندك جزر بعد. سوّ وحدة، أو حمّل من «جزر اللاعبين».", 14, .5f, rgb(170, 170, 170));
    const int vis = std::max(1, (int)((bot - lt) / (rh + 6 * u))); if (wheel_ != 0) listScroll_ = std::clamp(listScroll_ - wheel_, 0.f, (float)std::max(0, (int)islMine.size() - vis));
    for (int k = 0; k < vis && k + (int)listScroll_ < (int)islMine.size(); k++) { const IslRow& r = islMine[k + (int)listScroll_]; const float y = lt + k * (rh + 6 * u); row(y, rh);
      label(dl, {x1 - 16 * u, y + 8 * u}, r.name, 17, 1, rgb(255, 255, 255));
      std::string sub = std::string(r.mode == 's' ? "نجاة" : "إبداع") + (r.net ? " · من " + (r.author.empty() ? std::string("لاعب") : r.author) : r.pub ? " · منشورة" : "") + (r.desc.empty() ? "" : " · " + r.desc);
      if (sub.size() > 150) sub = sub.substr(0, 150) + "…"; label(dl, {x1 - 16 * u, y + 36 * u}, sub, 12.5f, 1, rgb(180, 180, 180));
      float bx = x0 + 12 * u; const float by = y + (rh - 36 * u) / 2;
      if (smallBtn(bx, by, "العب", GREEN) && h.isl) { h.isl("play", r.id); return; }
      if (!r.net) { if (smallBtn(bx, by, "عدّل", GREY) && h.isl) { h.isl("edit", r.id); return; }
        if (smallBtn(bx, by, r.pub ? "حدّث النشر" : "انشر", YELLOW, islOnline) && h.isl) h.isl("publish", r.id);
        if (r.pub && smallBtn(bx, by, "اسحبها", GREY, islOnline) && h.isl) h.isl("unpublish", r.id);
        if (smallBtn(bx, by, r.mode == 's' ? "خلّها إبداع" : "خلّها نجاة", GREY) && h.isl) h.isl("mode", r.id);
        if (smallBtn(bx, by, "القائمة", GREY)) { islMenuId = r.id; islMenuTitle = r.mtitle.empty() ? r.name : r.mtitle; islMenuSub = r.msub; islMenuCol = r.mcol; islMenuPos = r.mpos; focus_ = 33; return; } }
      const bool ask = islDelAsk_ == r.id; if (smallBtn(bx, by, ask ? "متأكد؟ احذف" : r.net ? "احذف التحميل" : "احذف", RED)) { if (ask) { islDelAsk_.clear(); if (h.isl) h.isl("delete", r.id); return; } islDelAsk_ = r.id; } } }
  else {   // everyone's islands (Premium Games)
    float lt = top; const float rh = 70 * u;
    { row(lt, rh); label(dl, {x1 - 16 * u, lt + 8 * u}, "مدينتي  (من Premium Games)", 17, 1, rgb(120, 190, 255)); label(dl, {x1 - 16 * u, lt + 36 * u}, "ابنِ مدينتك مثل Cities: Skylines · طرق ومناطق وخدمات", 12.5f, 1, rgb(180, 180, 180));
      if (part("isl-city") && part("isl-city")->has) { if (button(dl, {x0 + 12 * u, lt + 17 * u}, {x0 + 112 * u, lt + 53 * u}, "العب", GREEN, true, 0, false, 14) && h.island) { h.island(1); return; } }
      else partGate(dl, {x0 + 12 * u, lt + 17 * u}, {x0 + 252 * u, lt + 53 * u}, "isl-city", h); lt += rh + 6 * u; }
    if (!islOnline) label(dl, {disp.x / 2, lt + 60 * u}, "جزر اللاعبين تشتغل لما تفتح اللعبة من Premium Games وأنت مسجّل دخولك.", 14, .5f, rgb(170, 170, 170));
    else if (islBusy && islNet.empty()) label(dl, {disp.x / 2, lt + 60 * u}, "جارٍ تحميل جزر اللاعبين…", 14, .5f, rgb(200, 200, 200));
    else if (islNet.empty()) label(dl, {disp.x / 2, lt + 60 * u}, "ما نشر أحد جزيرة بعد. كن أول واحد: انشر جزيرتك من «جزري».", 14, .5f, rgb(170, 170, 170));
    const int vis = std::max(1, (int)((bot - lt) / (rh + 6 * u))); if (wheel_ != 0) listScroll_ = std::clamp(listScroll_ - wheel_, 0.f, (float)std::max(0, (int)islNet.size() - vis));
    for (int k = 0; k < vis && k + (int)listScroll_ < (int)islNet.size(); k++) { const IslNetRow& r = islNet[k + (int)listScroll_]; const float y = lt + k * (rh + 6 * u); row(y, rh);
      label(dl, {x1 - 16 * u, y + 8 * u}, r.title + (r.mine ? "  (جزيرتك)" : ""), 17, 1, rgb(255, 255, 255));
      std::string sub = "صانعها " + (r.author.empty() ? std::string("لاعب") : r.author) + " · " + (r.mode == 's' ? "نجاة" : "إبداع") + " · لعبوها " + std::to_string(r.plays) + (r.desc.empty() ? "" : " · " + r.desc);
      if (sub.size() > 150) sub = sub.substr(0, 150) + "…"; label(dl, {x1 - 16 * u, y + 36 * u}, sub, 12.5f, 1, rgb(180, 180, 180));
      float bx = x0 + 12 * u; const float by = y + (rh - 36 * u) / 2;
      if (r.have) { if (smallBtn(bx, by, "العب", GREEN) && h.isl) { h.isl("play", "net_" + r.id); return; } }
      else { char sz[48]; std::snprintf(sz, sizeof sz, "تحميل · %.1f MB", std::max(.1, r.size / 1048576.0)); if (smallBtn(bx, by, sz, YELLOW) && h.isl) h.isl("netget", r.id); } }
    if (islOnline && button(dl, {x0, bot + 6 * u}, {x0 + 160 * u, bot + 40 * u}, "تحديث", GREY, !islBusy) && h.isl) h.isl("netlist", ""); }
  if (!islStatus.empty()) label(dl, {disp.x / 2, disp.y - 88 * u}, islStatus, 14, .5f, rgb(255, 207, 74));
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) { islNewOpen = false; go(MAIN); }
}

// BLOCK STORY MODE: the parts side by side (the first on the right), each with its five chapters; a chapter opens when the
// one before it is done (the first of each part is always open)
// a story part's picture (the original's PART_META art): its sky, its sun or moon, its ground and city, its weather
static void partArt(ImDrawList* dl, ImVec2 a, ImVec2 b, int part, float t) {
  const bool snow = part == 1; const ImU32 top = snow ? IM_COL32(26, 30, 40, 255) : IM_COL32(42, 26, 58, 255), bot = snow ? IM_COL32(106, 112, 128, 255) : IM_COL32(255, 122, 58, 255);
  dl->AddRectFilledMultiColor(a, b, top, top, bot, bot); const float W = b.x - a.x, H = b.y - a.y;
  const ImVec2 sun(a.x + W * .7f, a.y + H * .42f); dl->AddCircleFilled(sun, H * .09f, snow ? IM_COL32(184, 192, 208, 200) : IM_COL32(255, 224, 138, 255), 48);
  if (!snow) { for (int i = 0; i < 4; i++) dl->AddCircleFilled({a.x + W * .25f, a.y + H * (.38f - i * .05f)}, H * (.05f + i * .025f), IM_COL32(255, 160 - i * 20, 90 - i * 15, 120 - i * 25), 40);   // the far mushroom cloud
    dl->AddRectFilled({a.x + W * .245f, a.y + H * .42f}, {a.x + W * .255f, a.y + H * .72f}, IM_COL32(255, 170, 110, 140)); }
  std::mt19937 r(7 + part); std::uniform_real_distribution<float> R(0, 1); float x = a.x;   // the city's blocks against the sky
  while (x < b.x) { const float w = W * (.025f + R(r) * .05f), h = H * (.12f + R(r) * .3f); dl->AddRectFilled({x, b.y - H * .22f - h}, {x + w, b.y - H * .22f}, snow ? IM_COL32(40, 44, 54, 255) : IM_COL32(30, 18, 28, 255));
    for (float wy = b.y - H * .22f - h + 6; wy < b.y - H * .24f; wy += 10) if (R(r) < .25f) dl->AddRectFilled({x + w * .3f, wy}, {x + w * .3f + 3, wy + 3}, snow ? IM_COL32(200, 210, 230, 120) : IM_COL32(255, 190, 90, 160)); x += w + 2; }
  dl->AddRectFilled({a.x, b.y - H * .22f}, b, snow ? IM_COL32(216, 220, 228, 255) : IM_COL32(58, 51, 40, 255));
  if (snow) { std::mt19937 q(3); for (int i = 0; i < 160; i++) { const float px = a.x + std::fmod(R(q) * W + t * 12 * (.5f + R(q)), W), py = a.y + std::fmod(R(q) * H + t * 40 * (.6f + R(q)), H); dl->AddRectFilled({px, py}, {px + 2.5f, py + 2.5f}, IM_COL32(240, 244, 250, 200)); } }
  else { std::mt19937 q(5); for (int i = 0; i < 90; i++) { const float px = a.x + std::fmod(R(q) * W + t * 8, W), py = a.y + std::fmod(R(q) * H + t * 18 * (.5f + R(q)), H); dl->AddRectFilled({px, py}, {px + 2, py + 2}, IM_COL32(150, 140, 130, 160)); } }   // ash
}
// BLOCK STORY MODE: the parts; each opens its own main menu
void Menu::storyScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  (void)h; title(dl, disp, 26, "BLOCK STORY MODE"); const float u = u_, gap = 24 * u, W = std::min(disp.x - 60 * u, 1000 * u), cw = (W - gap) / 2, x0 = disp.x / 2 - W / 2, top = 96 * u;
  for (int p = 0; p < ST_NPARTS && p < 2; p++) { const float bx1 = x0 + W - p * (cw + gap), bx0 = bx1 - cw, by1 = disp.y - 84 * u; const ImVec2 a(bx0, top), b(bx1, by1); const bool hv = hit(a, b);
    const float ah = (by1 - top) * .55f; partArt(dl, a, {bx1, top + ah}, p, t_); dl->AddRectFilled({bx0, top + ah}, b, rgb(10, 8, 6, 235)); dl->AddRect(a, b, hv ? rgb(255, 207, 74) : rgb(255, 255, 255, 40), 0, 0, (hv ? 3 : 2) * u);
    const StPart& P = ST_PARTS[p]; label(dl, {bx1 - 18 * u, top + ah + 14 * u}, P.title, 22, 1, rgb(255, 207, 74)); label(dl, {bx0 + 18 * u, top + ah + 20 * u}, P.years, 13, 0, rgb(200, 200, 200));
    label(dl, {bx1 - 18 * u, top + ah + 50 * u}, P.blurb, 13, 1, rgb(225, 225, 225)); const auto PC = storyPartChapters(p + 1); int done = 0; for (int ch : PC) if (storyFinished(ch)) done++;
    label(dl, {bx1 - 18 * u, top + ah + 78 * u}, std::to_string(done) + " من " + std::to_string(PC.size()) + " فصول", 13, 1, rgb(170, 210, 140));
    const std::string pid = p == 0 ? "story-01" : "story-02"; const PartRow* pr = part(pid);
    if (pr && pr->has) { if (button(dl, {bx0 + 18 * u, by1 - 58 * u}, {bx1 - 18 * u, by1 - 14 * u}, "العب", YELLOW, true, 1) || (hv && click_ && mouse_.y < by1 - 62 * u)) { stPart = p; go(STP); return; } }
    else partGate(dl, {bx0 + 18 * u, by1 - 58 * u}, {bx1 - 18 * u, by1 - 14 * u}, pid, h); }
  bool missing = false; for (int p = 0; p < ST_NPARTS && p < 2; p++) { const PartRow* pr = part(p == 0 ? "story-01" : "story-02"); if (!pr || !pr->has) missing = true; }
  if (missing && pmsCan && button(dl, {disp.x - 300 * u, disp.y - 60 * u}, {disp.x - 30 * u, disp.y - 16 * u}, "حمّل كل الأجزاء", YELLOW, true, 1) && h.pms) { h.pms("story-01", true); h.pms("story-02", true); }
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) go(MAIN);
}
// a part's own main menu: its picture across the screen, its name and story, its five chapters, and «كمّل»
void Menu::storyPartScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  const int p = std::clamp(stPart, 0, ST_NPARTS - 1); const float u = u_; { const PartRow* pr = part(p == 0 ? "story-01" : "story-02"); if (!pr || !pr->has) { go(STO); return; } } partArt(dl, {0, 0}, disp, p, t_);
  dl->AddRectFilledMultiColor({disp.x * .38f, 0}, disp, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 215), IM_COL32(0, 0, 0, 215), IM_COL32(0, 0, 0, 0));
  const StPart& P = ST_PARTS[p]; const float x1 = disp.x - 50 * u, w = std::min(560 * u, disp.x * .5f), x0 = x1 - w; float y = 70 * u;
  { const std::string v = pge::visualText(P.title); const float fs = 46 * u; const ImVec2 sz = tsz(displayFont(), fs, v); outlined(dl, displayFont(), fs, {x1 - sz.x, y}, rgb(255, 207, 74), v, 2.5f * u); y += sz.y + 8 * u; }
  label(dl, {x1, y}, P.years, 16, 1, rgb(230, 230, 230)); y += 30 * u; label(dl, {x1, y}, P.blurb, 15, 1, rgb(225, 225, 225)); y += 44 * u;
  static const char* ORD[10] = {"الأول", "الثاني", "الثالث", "الرابع", "الخامس", "السادس", "السابع", "الثامن", "التاسع", "العاشر"}; int next = -1; const auto PC = storyPartChapters(p + 1);
  for (int ch : PC) if (next < 0 && storyOpen(ch) && !storyFinished(ch)) next = ch;
  int last = -1; int64_t lastT = -1; for (auto& sv : storySaves) if (stC(sv.ch).part == p + 1 && sv.played > lastT) { lastT = sv.played; last = sv.ch; }   // the part's own save: where you were
  auto saved = [&](int ch) { for (auto& sv : storySaves) if (sv.ch == ch) return true; return false; };
  const float rh = std::clamp((disp.y - y - 160 * u) / std::max<size_t>(1, PC.size()) - 6 * u, 30 * u, 54 * u);
  for (int i = 0; i < (int)PC.size(); i++) { const int ch = PC[i]; const StChapter& c = stC(ch); const bool open = storyOpen(ch), fin = storyFinished(ch);
    const ImVec2 a(x0, y), b(x1, y + rh); const bool hv = open && hit(a, b); dl->AddRectFilled(a, b, hv ? rgb(255, 207, 74, 50) : rgb(0, 0, 0, 120), 6 * u); if (ch == next) dl->AddRect(a, b, rgb(255, 207, 74, 200), 6 * u, 0, 1.5f * u);
    label(dl, {b.x - 14 * u, y + 6 * u}, std::string("الفصل ") + (i < 10 ? std::string(ORD[i]) : std::to_string(i + 1)) + " · " + c.title, 16, 1, open ? rgb(255, 255, 255) : rgb(130, 130, 130));
    char d[24]; std::snprintf(d, sizeof d, "%d/%02d/%02d", c.y, c.mo, c.d); label(dl, {b.x - 14 * u, y + 30 * u}, std::string(d) + " · " + c.blurb, 12, 1, open ? rgb(190, 190, 190) : rgb(110, 110, 110));
    label(dl, {a.x + 14 * u, y + rh / 2 - 9 * u}, saved(ch) && !fin ? "محفوظ · كمّل" : fin ? "خلص" : open ? "العب" : "مقفل", 14, 0, fin ? rgb(140, 220, 120) : open ? rgb(255, 207, 74) : rgb(120, 120, 120));
    if (hv && click_ && h.story) { h.story(ch); return; } y += rh + 6 * u; }
  y += 10 * u; const int go2 = last >= 0 ? last : next;
  if (go2 >= 0 && button(dl, {x0, y}, {x1, y + 52 * u}, last >= 0 ? "كمّل · " + std::string(stC(go2).title) : !PC.empty() && go2 == PC[0] ? "ابدأ" : "ابدأ · " + std::string(stC(go2).title), YELLOW, true, 1) && h.story) { h.story(go2); return; }
  if (button(dl, {x0, disp.y - 64 * u}, {x0 + 220 * u, disp.y - 18 * u}, "رجوع")) go(STO);
  if (last >= 0) { const bool ask = partDelAsk_ == "st" + std::to_string(p); if (button(dl, {x0 + 230 * u, disp.y - 64 * u}, {x1, disp.y - 18 * u}, ask ? "متأكد؟ يمسح حفظ هذا الجزء" : "ابدأ الجزء من جديد", RED)) { if (ask) { partDelAsk_.clear(); if (h.storyReset) h.storyReset(p); } else partDelAsk_ = "st" + std::to_string(p); } }
}

// اللعب عبر الشبكة: the games open on your network (found by themselves), or an address; your name as the others see it
void Menu::netScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  title(dl, disp, 26, "اللعب عبر الشبكة"); const float u = u_, W = std::min(disp.x - 60 * u, 760 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; float y = 96 * u;
  label(dl, {x1, y}, "اسمك", 15, 1, rgb(220, 220, 220)); field(dl, 21, {x0, y + 24 * u}, {x1, y + 66 * u}, netName, "اسمك اللي يشوفونه", 24); y += 86 * u;
  label(dl, {x1, y}, "ألعاب مفتوحة على شبكتك", 15, 1, rgb(220, 220, 220)); y += 28 * u;
  const float lh = 54 * u, listH = lh * 4 + 18 * u; const ImVec2 la(x0, y), lb(x1, y + listH); dl->AddRectFilled(la, lb, rgb(0, 0, 0, 140), 6 * u);
  if (lanRows.empty()) label(dl, {disp.x / 2, y + listH / 2 - 10 * u}, "ما فيه ألعاب مفتوحة الحين… صاحب اللعبة يفتحها من قائمة اللعبة: «افتح اللعبة للشبكة»", 13, .5f, rgb(170, 170, 170));
  for (size_t i = 0; i < lanRows.size() && i < 4; i++) { const auto& r = lanRows[i]; const ImVec2 a(x0 + 8 * u, y + 8 * u + i * lh), b(x1 - 8 * u, y + 8 * u + i * lh + lh - 6 * u); const bool hv = !netBusy && hit(a, b);
    dl->AddRectFilled(a, b, hv ? rgb(255, 207, 74, 40) : rgb(255, 255, 255, 14), 5 * u); label(dl, {b.x - 12 * u, a.y + 6 * u}, r.world + " · " + r.name, 16, 1, rgb(255, 255, 255));
    label(dl, {b.x - 12 * u, a.y + 28 * u}, std::to_string(r.players) + (r.max ? "/" + std::to_string(r.max) : std::string()) + " لاعب · " + r.addr + (r.server ? " · سيرفر" : "") + (r.locked ? " · بكلمة سر" : ""), 12, 1, rgb(180, 180, 180)); label(dl, {a.x + 12 * u, a.y + 14 * u}, "ادخل", 15, 0, rgb(255, 207, 74));
    if (hv && click_ && h.netJoin) { h.netJoin(r.addr); return; } }
  y += listH + 22 * u;
  label(dl, {x1, y}, "أو اكتب عنوان اللعبة (مثل 192.168.1.5 أو عنوان الإنترنت وبعده :47777)", 14, 1, rgb(220, 220, 220));
  field(dl, 22, {x0 + 170 * u, y + 26 * u}, {x1, y + 68 * u}, netAddr, "العنوان", 64);
  if (button(dl, {x0, y + 26 * u}, {x0 + 160 * u, y + 68 * u}, netBusy ? "جارٍ الاتصال…" : "دخول", GREEN, !netBusy && !netAddr.empty(), 1) && h.netJoin) { h.netJoin(netAddr); return; }
  y += 80 * u; label(dl, {x1, y}, "كلمة السر (للسيرفرات المقفولة بس)", 14, 1, rgb(220, 220, 220)); field(dl, 23, {x1 - 300 * u, y + 24 * u}, {x1, y + 62 * u}, netPass, "كلمة السر", 24);
  y += 74 * u; if (!netStatus.empty()) label(dl, {disp.x / 2, y}, netStatus, 14, .5f, rgb(255, 120, 100));
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) go(MAIN);
}
// السيرفرات (the original's server board): your servers — a world of yours opened to the network under a name, with a player
// limit and a password if you want one; the servers running on your network; start / stop / edit / delete
void Menu::srvScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  title(dl, disp, 26, "السيرفرات"); const float u = u_, W = std::min(disp.x - 60 * u, 820 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; float y = 84 * u;
  if (srvEdit_ != -2) {   // the form: a new server or one being changed
    SrvRow& F = srvForm_; label(dl, {x1, y}, srvEdit_ < 0 ? "سيرفر جديد" : "عدّل السيرفر", 20, 1, rgb(255, 222, 40)); y += 40 * u;
    label(dl, {x1, y}, "اسم السيرفر", 15, 1, rgb(220, 220, 220)); field(dl, 31, {x0, y + 24 * u}, {x1, y + 64 * u}, F.name, "مثلًا: سيرفر الشباب", 28); y += 80 * u;
    label(dl, {x1, y}, "العالم", 15, 1, rgb(220, 220, 220)); y += 26 * u;
    if (worlds.empty()) { label(dl, {x1, y}, "ما عندك عوالم، سوّ عالم أول من «اللعب»", 14, 1, rgb(255, 120, 100)); y += 30 * u; }
    else { int cur = 0; for (size_t i = 0; i < worlds.size(); i++) if (worlds[i].file == F.file) cur = (int)i; if (F.file.empty()) { F.file = worlds[0].file; F.world = worlds[0].name; }
      if (button(dl, {x0, y}, {x0 + 60 * u, y + 40 * u}, "<", GREY)) cur = (cur + (int)worlds.size() - 1) % (int)worlds.size(); if (button(dl, {x1 - 60 * u, y}, {x1, y + 40 * u}, ">", GREY)) cur = (cur + 1) % (int)worlds.size();
      F.file = worlds[cur].file; F.world = worlds[cur].name; label(dl, {disp.x / 2, y + 9 * u}, F.world + (worlds[cur].mode == 'c' ? " · إبداعي" : " · نجاة"), 16, .5f); y += 54 * u; }
    label(dl, {x1, y}, "أقصى عدد لاعبين: " + std::to_string(F.max), 15, 1, rgb(220, 220, 220)); { const int k = chips(dl, {x0, y + 24 * u}, W, {"2", "4", "8", "12", "16"}, F.max <= 2 ? 0 : F.max <= 4 ? 1 : F.max <= 8 ? 2 : F.max <= 12 ? 3 : 4); static const int MX[5] = {2, 4, 8, 12, 16}; F.max = MX[k]; } y += 78 * u;
    label(dl, {x1, y}, "كلمة السر (اتركها فاضية لو تبيه مفتوح)", 15, 1, rgb(220, 220, 220)); field(dl, 32, {x1 - 320 * u, y + 24 * u}, {x1, y + 64 * u}, F.pass, "بدون", 24); y += 84 * u;
    const bool ok = !F.name.empty() && !F.file.empty();
    if (button(dl, {x1 - 220 * u, y}, {x1, y + 48 * u}, "حفظ", YELLOW, ok, 1)) { if (srvEdit_ < 0) { servers.push_back(F); srvStatus = "انسوّى السيرفر «" + F.name + "»"; } else if (srvEdit_ < (int)servers.size()) { servers[srvEdit_] = F; srvStatus = "انحفظ السيرفر"; } srvEdit_ = -2; if (h.srv) h.srv("save", -1); }
    if (button(dl, {x1 - 450 * u, y}, {x1 - 230 * u, y + 48 * u}, "إلغاء", GREY)) srvEdit_ = -2;
    return; }
  label(dl, {disp.x / 2, y}, "السيرفر عالم من عوالمك ينفتح للشبكة باسم، وأصحابك يدخلونه من «اللعب عبر الشبكة» أو من هنا", 13.5f, .5f, rgb(210, 210, 210)); y += 34 * u;
  if (button(dl, {x1 - 260 * u, y}, {x1, y + 46 * u}, "+ سيرفر جديد", YELLOW, true, 1)) { srvForm_ = SrvRow(); srvEdit_ = -1; } y += 60 * u;
  label(dl, {x1, y}, "سيرفراتك", 16, 1, rgb(255, 222, 40)); y += 30 * u;
  if (servers.empty()) { label(dl, {x1, y}, "ما عندك سيرفرات للحين", 14, 1, rgb(170, 170, 170)); y += 34 * u; }
  for (int i = 0; i < (int)servers.size(); i++) { const SrvRow& s = servers[i]; const float rh = 62 * u; const ImVec2 a(x0, y), b(x1, y + rh); dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 6 * u); if (srvOn == i) dl->AddRectFilled({b.x - 5 * u, a.y}, b, rgb(120, 210, 110), 3 * u);
    label(dl, {b.x - 16 * u, y + 6 * u}, s.name, 17, 1); label(dl, {b.x - 16 * u, y + 34 * u}, s.world + " · لين " + std::to_string(s.max) + " لاعب" + (s.pass.empty() ? "" : " · بكلمة سر") + (srvOn == i ? " · شغّال" : ""), 12.5f, 1, rgb(180, 180, 180));
    float bx = x0 + 10 * u; auto sb = [&](const std::string& t, BtnStyle st, bool en = true) { const float w = 110 * u; const bool r = button(dl, {bx, y + 12 * u}, {bx + w, y + rh - 12 * u}, t, st, en); bx += w + 8 * u; return r; };
    if (srvOn == i) { if (sb("وقّف", RED)) { srvStatus = "السيرفر يحفظ العالم ويوقف…"; if (h.srv) h.srv("stop", i); return; } }
    else if (sb("شغّل", GREEN, srvOn < 0)) { if (h.srv) h.srv("start", i); return; }
    if (sb("عدّل", GREY, srvOn != i)) { srvForm_ = s; srvEdit_ = i; return; }
    if (sb(srvDel_ == i ? "متأكد؟" : "احذف", RED, srvOn != i)) { if (srvDel_ == i) { servers.erase(servers.begin() + i); srvDel_ = -1; srvStatus = "انحذف السيرفر"; if (h.srv) h.srv("save", -1); return; } srvDel_ = i; }
    y += rh + 8 * u; }
  y += 10 * u; label(dl, {x1, y}, "سيرفرات على شبكتك", 16, 1, rgb(255, 222, 40)); y += 30 * u; int shown = 0;
  for (const auto& r : lanRows) { if (!r.server || shown >= 3) continue; shown++; const ImVec2 a(x0, y), b(x1, y + 50 * u); const bool hv = hit(a, b); dl->AddRectFilled(a, b, hv ? rgb(255, 207, 74, 40) : rgb(255, 255, 255, 14), 5 * u);
    label(dl, {b.x - 12 * u, y + 4 * u}, r.name, 16, 1); label(dl, {b.x - 12 * u, y + 27 * u}, r.world + " · " + std::to_string(r.players) + "/" + std::to_string(r.max) + " لاعب" + (r.locked ? " · بكلمة سر" : ""), 12, 1, rgb(180, 180, 180));
    label(dl, {a.x + 12 * u, y + 14 * u}, "ادخل", 15, 0, rgb(255, 207, 74)); if (hv && click_ && h.netJoin) { if (r.locked && netPass.empty()) { netAddr = r.addr; netStatus = "اكتب كلمة السر وادخل"; go(NET); return; } h.netJoin(r.addr); return; } y += 56 * u; }
  if (!shown) { label(dl, {x1, y}, "ما فيه سيرفرات شغالة على شبكتك الحين", 14, 1, rgb(170, 170, 170)); y += 30 * u; }
  if (!srvStatus.empty()) label(dl, {disp.x / 2, disp.y - 92 * u}, srvStatus, 14, .5f, rgb(255, 207, 74));
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) go(MAIN);
}

// a part's download: its size on the button, then how far it has got; removing is in المحتوى
static std::string mbText(long long b) { char s[32]; if (b <= 0) return ""; std::snprintf(s, sizeof s, b >= 1048576 ? "%.1f MB" : "%.0f KB", b >= 1048576 ? b / 1048576.0 : std::max(1.0, b / 1024.0)); return s; }
bool Menu::partGate(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::string& id, MenuHooks& h) {
  const PartRow* p = part(id); if (!p) return false; if (p->has) return true; const float u = u_;
  if (p->state == "download") { dl->AddRectFilled(a, b, rgb(20, 22, 26, 230), 6 * u); dl->AddRectFilled(a, {a.x + (b.x - a.x) * (float)std::clamp(p->frac, 0.0, 1.0), b.y}, rgb(232, 182, 40, 200), 6 * u);
    char t[64]; std::snprintf(t, sizeof t, "يتحمّل… %d%%", (int)(std::clamp(p->frac, 0.0, 1.0) * 100)); const std::string v = pge::visualText(t); const ImVec2 ts = tsz(bodyFont(), 15 * u, v);
    dl->AddText(bodyFont(), 15 * u, {(a.x + b.x - ts.x) / 2, (a.y + b.y - ts.y) / 2}, IM_COL32(255, 255, 255, 255), v.c_str()); return false; }
  if (!pmsCan) { label(dl, {(a.x + b.x) / 2, (a.y + b.y) / 2 - 9 * u}, "يتحمّل من Premium Games: افتح اللعبة منه", 13, .5f, rgb(200, 200, 200)); return false; }
  const std::string sz = mbText(p->size); if (button(dl, a, b, std::string("تحميل") + (sz.empty() ? "" : " · " + sz), YELLOW, true, 1) && h.pms) h.pms(id, true);
  if (p->state == "error" && !p->err.empty()) label(dl, {(a.x + b.x) / 2, b.y + 4 * u}, p->err, 12, .5f, rgb(255, 120, 100));
  return false; }
// المحتوى: every part of the game — what's in, what to download, what to remove (like Halo MCC's)
void Menu::contentScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  title(dl, disp, 26, "المحتوى"); const float u = u_, W = std::min(disp.x - 60 * u, 820 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; float y = 84 * u;
  label(dl, {disp.x / 2, y}, "حمّل اللي تبي تلعبه بس: كل جزء يتحمّل ويتحذف لحاله، واللعبة شغالة", 14, .5f, rgb(210, 210, 210)); y += 34 * u;
  bool any = false; for (auto& p : parts) if (!p.has) any = true;
  for (auto& p : parts) { const float rh = 70 * u; const ImVec2 a(x0, y), b(x1, y + rh); dl->AddRectFilled(a, b, rgb(0, 0, 0, 150), 6 * u); if (p.has) dl->AddRectFilled({b.x - 5 * u, a.y}, b, rgb(120, 210, 110), 3 * u);
    label(dl, {b.x - 16 * u, y + 8 * u}, p.name, 18, 1, rgb(255, 255, 255)); label(dl, {b.x - 16 * u, y + 38 * u}, p.desc + (p.size > 0 ? " · " + mbText(p.size) : ""), 12.5f, 1, rgb(180, 180, 180));
    const ImVec2 ba(x0 + 14 * u, y + 14 * u), bb(x0 + 214 * u, y + rh - 14 * u);
    if (p.has) { const bool ask = partDelAsk_ == p.id; if (pmsCan && button(dl, ba, bb, ask ? "متأكد؟ احذف" : "محمّل · احذف", ask ? RED : GREY)) { if (ask) { partDelAsk_.clear(); if (h.pms) h.pms(p.id, false); } else partDelAsk_ = p.id; }
      if (!pmsCan) label(dl, {(ba.x + bb.x) / 2, ba.y + 10 * u}, "محمّل", 15, .5f, rgb(140, 220, 120)); }
    else partGate(dl, ba, bb, p.id, h);
    y += rh + 8 * u; }
  if (any && pmsCan && button(dl, {x1 - 300 * u, y + 6 * u}, {x1, y + 52 * u}, "حمّل كل شي", YELLOW, true, 1) && h.pms) h.pms("all", true);
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 60 * u}, {disp.x / 2 + 150 * u, disp.y - 16 * u}, "رجوع")) go(MAIN);
}

// an island's own main menu over its world (the original's islDefMenu: where it sits, its colour, its title, its buttons)
int Menu::home(ImDrawList* dl, ImVec2 disp, float dt, const HomeSpec& sp) {
  ImGuiIO& io = ImGui::GetIO(); mouse_ = mouseNow(); click_ = ImGui::IsMouseClicked(0); held_ = ImGui::IsMouseDown(0); t_ += dt; (void)io;
  u_ = std::max(0.6f, std::min(disp.y / 720.f, disp.x / 1100.f)); const float u = u_; const uint32_t A = sp.accent; const ImU32 ac = IM_COL32((A >> 16) & 255, (A >> 8) & 255, A & 255, 255);
  const float w = std::min(520 * u, disp.x * .46f); float x0, x1;
  if (sp.pos == 1) { x1 = disp.x - 40 * u; x0 = x1 - w; dl->AddRectFilledMultiColor({disp.x * .4f, 0}, disp, IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 200), IM_COL32(0, 0, 0, 200), IM_COL32(0, 0, 0, 0)); }
  else if (sp.pos == 2) { x0 = 40 * u; x1 = x0 + w; dl->AddRectFilledMultiColor({0, 0}, {disp.x * .6f, disp.y}, IM_COL32(0, 0, 0, 200), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 200)); }
  else { x0 = disp.x / 2 - w / 2; x1 = x0 + w; dl->AddRectFilled({0, 0}, disp, IM_COL32(0, 0, 0, 90)); }
  const bool mid = sp.pos == 0; const float ax = mid ? disp.x / 2 : x1, al = mid ? .5f : 1.f; float y = disp.y * .2f;
  if (!sp.kicker.empty()) { label(dl, {ax, y}, sp.kicker, 14, al, IM_COL32(220, 220, 220, 220)); y += 26 * u; }
  { const std::string v = pge::visualText(sp.title); const float fs = 52 * u; const ImVec2 sz = tsz(displayFont(), fs, v); outlined(dl, displayFont(), fs, {ax - sz.x * al, y}, ac, v, 3 * u); y += sz.y + 6 * u; }
  if (!sp.sub.empty()) { label(dl, {ax, y}, sp.sub, 18, al, rgb(245, 245, 245)); y += 32 * u; }
  if (!sp.desc.empty()) { label(dl, {ax, y}, sp.desc, 14, al, rgb(210, 210, 210)); y += 28 * u; }
  if (!sp.info.empty()) { label(dl, {ax, y}, sp.info, 14, al, ac); y += 28 * u; }
  y += 24 * u; int hitI = -1; const float bw = std::min(w, 380 * u), bx0 = mid ? disp.x / 2 - bw / 2 : (sp.pos == 1 ? x1 - bw : x0);
  for (size_t i = 0; i < sp.btns.size(); i++) { const bool last = i + 1 == sp.btns.size() && sp.btns.size() > 1; const ImVec2 a(bx0, y), b(bx0 + bw, y + 50 * u); const bool hv = hit(a, b);
    dl->AddRectFilled(a, b, last ? (hv ? rgb(150, 40, 40, 235) : rgb(90, 24, 24, 220)) : hv ? ac : rgb(20, 22, 26, 220), 6 * u); dl->AddRect(a, b, last ? rgb(200, 60, 60) : ac, 6 * u, 0, 2 * u);
    const std::string v = pge::visualText(sp.btns[i]); const ImVec2 ts = tsz(bodyFont(), 18 * u, v); const bool dark = hv && !last && ((A >> 16) & 255) + ((A >> 8) & 255) + (A & 255) > 380;
    dl->AddText(bodyFont(), 18 * u, {(a.x + b.x - ts.x) / 2, (a.y + b.y - ts.y) / 2}, dark ? IM_COL32(20, 20, 20, 255) : IM_COL32(255, 255, 255, 255), v.c_str());
    if (hv && click_) hitI = (int)i; y += 60 * u; }
  return hitI; }

void Menu::draw(ImDrawList* dl, ImVec2 disp, float dt, Settings& set, const pge::Rpg& rpg, MenuHooks& h) {
  ImGuiIO& io = ImGui::GetIO(); mouse_ = mouseNow(); click_ = ImGui::IsMouseClicked(0); held_ = ImGui::IsMouseDown(0); wheel_ = io.MouseWheel; t_ += dt;
  u_ = std::max(0.6f, std::min(disp.y / 720.f, disp.x / 1100.f)); fade_ = std::min(1.f, fade_ + dt / 0.18f);
  if (wantsDirt()) dirt(dl, disp);
  const int v0 = dl->VtxBuffer.Size;
  if (scr == MAIN) { logo(dl, disp); mainMenu(dl, disp, h); }
  else if (scr == PAUSE) pauseMenu(dl, disp, h);
  else if (scr == WORLDS) worldsScr(dl, disp, h);
  else if (scr == NEWW) newWorldScr(dl, disp, h);
  else if (scr == SET) settingsScr(dl, disp, set, rpg, h);
  else if (scr == CRED) creditsScr(dl, disp);
  else if (scr == TRO) trophiesScr(dl, disp);
  else if (scr == CHR) charScr(dl, disp);
  else if (scr == ISL) islandsScr(dl, disp, h);
  else if (scr == STO) storyScr(dl, disp, h);
  else if (scr == NET) netScr(dl, disp, h);
  else if (scr == SRV) srvScr(dl, disp, h);
  else if (scr == STP) storyPartScr(dl, disp, h);
  else if (scr == CONT) contentScr(dl, disp, h);
  else if (scr == SHOP) { if (ugcEdit_ > -2) ugcEditor(dl, disp, h); else shopScr(dl, disp, h); }
  else if (scr == TOP) topScr(dl, disp);
  else if (scr == DEV) devScr(dl, disp, h);
  // a new screen comes in softly
  if (fade_ < 1) { const float a = fade_ * fade_ * (3 - 2 * fade_); for (int i = v0; i < dl->VtxBuffer.Size; i++) { ImU32& c = dl->VtxBuffer[i].col; const unsigned al = (unsigned)(((c >> 24) & 0xff) * a); c = (c & 0x00ffffff) | (al << 24); } }
}
}  // namespace blocki

namespace blocki {
// ---------------------------------------------------------------- ماركت بلايس (the original's shop): outfits, vehicles, parts, add-ons, buying cubes
static std::string fmtN(double v) { std::string s = std::to_string((long long)std::llround(v)); for (int i = (int)s.size() - 3; i > 0 && s[i - 1] != '-'; i -= 3) s.insert((size_t)i, ","); return s; }
static void cubeIcon(ImDrawList* dl, ImVec2 c, float r) {   // a little isometric cube (the cubes' mark)
  const ImVec2 t(c.x, c.y - r), l(c.x - r * .87f, c.y - r * .5f), rr(c.x + r * .87f, c.y - r * .5f), m(c.x, c.y), bl(c.x - r * .87f, c.y + r * .5f), br(c.x + r * .87f, c.y + r * .5f), b(c.x, c.y + r);
  dl->AddQuadFilled(t, rr, m, l, IM_COL32(150, 230, 255, 255)); dl->AddQuadFilled(l, m, b, bl, IM_COL32(60, 150, 210, 255)); dl->AddQuadFilled(m, rr, br, b, IM_COL32(30, 100, 160, 255));
}
void Menu::shopScr(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  title(dl, disp, 26, "ماركت بلايس"); const float u = u_, W = std::min(disp.x - 60 * u, 920 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; float top = 84 * u;
  // your cubes (top left)
  { const std::string v = fmtN(shopCubes()); const ImVec2 ts = tsz(displayFont(), 24 * u, v); const ImVec2 a(x0, 26 * u), b(x0 + ts.x + 58 * u, 66 * u); dl->AddRectFilled(a, b, rgb(0, 0, 0, 160), 8 * u); dl->AddRect(a, b, rgb(120, 200, 255, 200), 8 * u, 0, 2 * u);
    cubeIcon(dl, {a.x + 22 * u, (a.y + b.y) / 2}, 11 * u); dl->AddText(displayFont(), 24 * u, {a.x + 42 * u, a.y + 7 * u}, rgb(255, 255, 255), v.c_str()); }
  const char* T[6] = {"الأزياء", "المركبات", "القطع", "الإضافات", "المودات", "شراء كيوب"}; const float tw = (W - 50 * u) / 6;
  for (int i = 0; i < 6; i++) { const float bx1 = x1 - i * (tw + 10 * u); if (button(dl, {bx1 - tw, top}, {bx1, top + 40 * u}, T[i], shopTab_ == i ? YELLOW : GREY, true, 0, shopTab_ == i, 15) && shopTab_ != i) { shopTab_ = i; listScroll_ = 0; } }
  top += 50 * u;
  static const char* NOTE[6] = {"الزي يتلبس على شخصيتك في كل العوالم", "المشتريات توصل حقيبتك في عوالم البقاء، وتقدر تحطها مثل أي غرض", "المشتريات توصل حقيبتك في عوالم البقاء، وتقدر تحطها مثل أي غرض",
                                "الإضافات الدائمة تشتغل في كل العوالم", "تشتري المود مرة وحدة، وتشغّله أو توقفه متى ما تبي. المود باك يعطيك عدة مودات بسعر أقل", "كل 10 كيوب بريال. الدفع الحقيقي يحتاج ربط بوابة دفع، وحاليًا غير مفعّل"};
  label(dl, {x1, top}, NOTE[shopTab_], 13, 1, rgb(210, 210, 210)); top += 28 * u;
  const ImVec2 ba(x0 - 6 * u, top), bb(x1 + 6 * u, disp.y - 80 * u); dl->AddRectFilled(ba, bb, rgb(0, 0, 0, 90), 6 * u);
  if (wheel_ != 0 && hit(ba, bb)) listScroll_ = std::max(0.f, listScroll_ - wheel_ * 60 * u);
  dl->PushClipRect(ba, bb, true);
  const float cw = (W - 12 * u) / 2, ch = 112 * u; int n = 0;
  auto msg = [&](const std::string& m) { shopMsg_ = m; shopMsgT_ = 2.6f; };
  // a card: its picture on the left (drawn by pic), the name and what it is, a button (right to left like the original)
  auto card = [&](const std::function<void(ImVec2, ImVec2)>& pic, const std::string& name, const std::string& desc, const std::string& btn, BtnStyle st, bool en, const std::string& tag, bool cubeBtn) {
    const int col = n % 2, row = n / 2; n++; const float cx1 = x1 - col * (cw + 12 * u), cx0 = cx1 - cw, cy = top + 8 * u + row * (ch + 10 * u) - listScroll_;
    const ImVec2 a(cx0, cy), b(cx1, cy + ch); dl->AddRectFilled(a, b, rgb(24, 26, 30, 235), 8 * u); dl->AddRect(a, b, en ? rgb(80, 80, 80) : rgb(232, 182, 40), 8 * u, 0, 2 * u);
    pic({cx0 + 10 * u, cy + 10 * u}, {cx0 + 102 * u, cy + ch - 10 * u});
    label(dl, {cx1 - 14 * u, cy + 10 * u}, name, 17, 1); label(dl, {cx1 - 14 * u, cy + 38 * u}, desc, 12.5f, 1, rgb(200, 200, 200));
    if (!tag.empty()) label(dl, {cx1 - 14 * u, cy + 60 * u}, tag, 12, 1, rgb(120, 220, 255));
    const ImVec2 p0(cx0 + 112 * u, cy + ch - 44 * u), p1(cx0 + 262 * u, cy + ch - 10 * u); bool r = false;
    if (p1.y > ba.y && p0.y < bb.y) r = button(dl, p0, p1, cubeBtn ? std::string("     ") + btn : btn, st, en, 0, false, 15);
    if (cubeBtn) { const std::string v = pge::visualText(btn); const ImVec2 ts = tsz(bodyFont(), 15 * u, v); cubeIcon(dl, {(p0.x + p1.x) / 2 - ts.x / 2 - 4 * u, (p0.y + p1.y) / 2}, 8 * u); }
    return r && hit(ba, bb); };
  auto iconPic = [&](int m) { return [this, dl, m, u](ImVec2 a, ImVec2 b) { const float s = std::min(b.x - a.x, b.y - a.y) * .8f; const ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2); if (iconFn) iconFn(dl, m, {c.x - s / 2, c.y - s / 2}, {c.x + s / 2, c.y + s / 2}); (void)u; }; };
  auto textPic = [&](const std::string& t, ImU32 c, float fs) { return [this, dl, t, c, fs, u](ImVec2 a, ImVec2 b) { const ImVec2 ts = tsz(displayFont(), fs * u, t); dl->AddText(displayFont(), fs * u, {(a.x + b.x - ts.x) / 2, (a.y + b.y - ts.y) / 2}, c, t.c_str()); }; };
  std::string why;
  if (shopTab_ == 0) { const int cur = outfitWorn();
    for (const Outfit& o : OUTFITS) { const bool own = outfitOwned(o.id), on = cur == o.id;
      if (card([&](ImVec2 a, ImVec2 b) { dl->AddRectFilled(a, b, rgb(40, 44, 50), 6 * u); drawCharPreview(dl, (a.x + b.x) / 2, a.y + 4 * u, b.y - a.y - 8 * u, o.id); },
               o.n, o.d, on ? "لابسه" : own ? "البس" : fmtN(o.p), on ? GREY : own ? GREEN : YELLOW, !on, "", !own)) {
        if (!own) { if (!shopPay(o.p, why)) { msg(why); continue; } outfitOwn(o.id); msg(std::string("اشتريت «") + o.n + "»"); } outfitSet(o.id); } } }
  else if (shopTab_ == 1 || shopTab_ == 2) { const ShopItem* L = shopTab_ == 1 ? SHOP_VEH : SHOP_PART; std::map<int, int> st; for (auto& [m, k] : shopStashList()) st[m] = k;
    for (int i = 0; i < 7; i++) { const ShopItem& it = L[i]; const std::string tag = st.count(it.m) ? "عندك " + fmtN(st[it.m]) + " بانتظار التوصيل" : "";
      if (card(iconPic(it.m), MAT_NAME[it.m], it.d, fmtN(it.p), YELLOW, true, tag, true)) { if (shopPay(it.p, why)) { shopStash(it.m, 1); msg(std::string("انضافت لمشترياتك، توصل حقيبتك أول ما تدخل عالم بقاء: ") + MAT_NAME[it.m]); } else msg(why); } } }
  else if (shopTab_ == 3) {
    { const int lv = shopStackLv(), nx = lv + 1; const bool max = nx >= 6; std::string lvls; for (int i = 0; i < 6; i++) { if (i) lvls += " · "; lvls += fmtN(STACKS[i]); }
      if (card(textPic(fmtN(STACKS[lv]), rgb(255, 201, 74), 26), "حجم الستاك", max ? "وصلت أعلى حجم: كل مربع يشيل 10,000" : "كل مربع يشيل " + fmtN(STACKS[lv]) + " حاليًا، طوّره لـ " + fmtN(STACKS[nx]),
               max ? "أعلى مستوى" : fmtN(STACK_P[nx]), max ? GREY : YELLOW, !max, lvls, !max)) { if (shopPay(STACK_P[nx], why)) { shopStackSet(nx); msg("صار كل مربع يشيل " + fmtN(STACKS[nx]) + ""); } else msg(why); } }
    { const bool own = shopAddon("x2");
      if (card(textPic("x2", rgb(120, 220, 255), 34), "مضاعف الكيوب", "كل الكيوب اللي تجمعه من اللعب يصير ضعف (دائم)", own ? "مفعّلة" : fmtN(2000), own ? GREY : YELLOW, !own, "", !own)) { if (shopPay(2000, why)) { shopAddonSet("x2"); msg("صار الكيوب يتضاعف"); } else msg(why); } }
    if (card(iconPic(67), "حزمة البداية", "32 سبيكة حديد + 16 جذع + 8 ألماس توصل لعالمك", fmtN(500), YELLOW, true, "", true)) { if (shopPay(500, why)) { shopStash(67, 32); shopStash(5, 16); shopStash(88, 8); msg("انضافت لمشترياتك"); } else msg(why); }
    if (card(iconPic(5), "حزمة الوقود", "64 جذع للأفران", fmtN(150), YELLOW, true, "", true)) { if (shopPay(150, why)) { shopStash(5, 64); msg("انضافت لمشترياتك"); } else msg(why); } }
  else if (shopTab_ == 4) {   // the mods: packs, mods, shaders, texture packs, loading screens
    static const char* CK[6] = {"pack", "mod", "shader", "rp", "load", "ugc"}; static const char* CN[6] = {"مود باك", "مودات", "شادرات", "حزم تكسشر", "شاشات التحميل", "مودات اللاعبين"};
    { const float cw2 = (W - 50 * u) / 6; for (int i = 0; i < 6; i++) { const float bx1 = x1 - i * (cw2 + 10 * u); if (button(dl, {bx1 - cw2, top + 8 * u - listScroll_}, {bx1, top + 42 * u - listScroll_}, CN[i], modCat_ == i ? YELLOW : CHIP, true, 0, modCat_ == i, 13) && hit(ba, bb)) modCat_ = i; } }
    n = 2;   // the cards start under the chips
    if (modCat_ == 5) {   // the players' mods: yours (on / off, edit, publish), the ones you installed, and everyone's in the workshop
      if (!ugcAsked_) { ugcAsked_ = true; if (h.dev) h.dev("ugc:list"); }
      auto modPic = [&](uint32_t c, const std::string& nm) { return [this, dl, c, nm, u](ImVec2 a, ImVec2 b) { const float s3 = std::min(b.x - a.x, b.y - a.y) * .8f; const ImVec2 q0((a.x + b.x) / 2 - s3 / 2, (a.y + b.y) / 2 - s3 / 2);
          dl->AddRectFilled(q0, {q0.x + s3, q0.y + s3}, rgb(32, 38, 46), 6 * u); dl->AddRectFilled({q0.x + s3 * .12f, q0.y + s3 * .12f}, {q0.x + s3 * .88f, q0.y + s3 * .88f}, rgb((c >> 16) & 255, (c >> 8) & 255, c & 255), 4 * u);
          std::string f = nm.empty() ? "?" : nm.substr(0, (unsigned char)nm[0] >= 0xc0 ? 2 : 1); const std::string v = pge::visualText(f); const ImVec2 ts = tsz(displayFont(), 30 * u, v); dl->AddText(displayFont(), 30 * u, {q0.x + s3 / 2 - ts.x / 2, q0.y + s3 / 2 - ts.y / 2}, rgb(255, 255, 255), v.c_str()); }; };
      if (card(textPic("+", rgb(120, 220, 120), 44), "اصنع مود", "قوانين لعب، تكسشرات للبلوكات، وحقيبة بداية", "اصنع", GREEN, true, "", false)) { ugcEdit_ = -1; ugcDraft_ = UgcMod(); ugcDraft_.id = "mod" + std::to_string((long long)time(nullptr)); ugcDraft_.name = "مودي " + std::to_string(ugcMine().size() + 1); ugcTile_ = -1; }
      if (card(textPic(ugcBusy ? "…" : "مودات", rgb(200, 200, 200), 22), "مودات اللاعبين", ugcMsg.empty() ? std::to_string(ugcList.size()) + " مود منشور" : ugcMsg, "حدّث", GREY, !ugcBusy, "", false) && h.dev) h.dev("ugc:list");
      for (size_t i = 0; i < ugcMine().size(); i++) { UgcMod& m = ugcMine()[i];
        if (card(modPic(m.color, m.name), m.name, ugcSummary(m), m.on ? "شغّال · إيقاف" : "تشغيل", m.on ? GREY : GREEN, true, m.pub.empty() ? "مودك" : "مودك · منشور", false)) { m.on = !m.on; ugcSave(); if (h.dev) h.dev("inv"); msg(std::string(m.on ? "شغّلت «" : "وقّفت «") + m.name + "»"); }
        if (card(modPic(m.color, m.name), m.name, m.desc.empty() ? "عدّله أو انشره للاعبين" : m.desc, m.pub.empty() ? "انشره" : "حدّث النشر", YELLOW, !ugcBusy, "", false) && h.dev) h.dev("ugc:pub:" + std::to_string(i));
        if (card(modPic(m.color, m.name), "عدّل «" + m.name + "»", m.pub.empty() ? "احذفه من هنا كمان" : "تقدر تسحبه من اللاعبين", "عدّل", GREY, true, "", false)) { ugcEdit_ = (int)i; ugcDraft_ = m; ugcTile_ = -1; }
        if (!m.pub.empty() && card(modPic(m.color, m.name), "اسحب «" + m.name + "»", "ينشال من مودات اللاعبين (اللي ثبّتوه يبقى عندهم)", "اسحبه", RED, !ugcBusy, "", false) && h.dev) h.dev("ugc:unpub:" + std::to_string(i)); }
      for (size_t i = 0; i < ugcNet().size(); i++) { UgcMod& m = ugcNet()[i];
        if (card(modPic(m.color, m.name), m.name + (m.author.empty() ? "" : " · " + m.author), ugcSummary(m), m.on ? "شغّال · إيقاف" : "تشغيل", m.on ? GREY : GREEN, true, "ثبّته من اللاعبين", false)) { m.on = !m.on; ugcSave(); if (h.dev) h.dev("inv"); }
        if (card(modPic(m.color, m.name), "احذف «" + m.name + "»", "ينشال من جهازك", "احذف", RED, true, "", false)) { ugcNet().erase(ugcNet().begin() + i); ugcSave(); if (h.dev) h.dev("inv"); break; } }
      for (auto& r : ugcList) { bool got = false, mine = false; for (auto& x : ugcNet()) got |= x.net == r.id; for (auto& x : ugcMine()) mine |= x.pub == r.id;
        if (card(modPic(0x3a7bd5, r.title), r.title, (r.desc.empty() ? "" : r.desc + " · ") + "صانعه " + (r.author.empty() ? "لاعب" : r.author) + " · ثبّته " + std::to_string(r.subs), mine ? "مودك" : got ? "مثبّت" : "ثبّته", got || mine ? GREY : YELLOW, !got && !mine && !ugcBusy, "مودات اللاعبين", false) && h.dev) h.dev("ugc:get:" + r.id); } }
    else
    for (const ModDef& m : MODS) { if (std::strcmp(m.cat, CK[modCat_])) continue; const bool own = modOwned(m), on = modIsOn(m);
      std::string tag = own ? (on ? "مفعّل" : "موقّف") : CN[modCat_]; if (m.inc[0] && !own) for (auto* i : m.inc) if (i && statValue(std::string("mod_") + i) >= 1) { tag = "عندك جزء منها"; break; }
      if (card([&](ImVec2 a, ImVec2 b) { const float s3 = std::min(b.x - a.x, b.y - a.y) * .8f; const ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2); const ImVec2 q0(c.x - s3 / 2, c.y - s3 / 2);
                 dl->AddRectFilled(q0, {q0.x + s3, q0.y + s3}, rgb(32, 38, 46), 6 * u); for (int k = 0; k < 3; k++) { const uint32_t cc = m.c[k]; const float qx = q0.x + s3 * (k == 2 ? .3f : k * .5f + .06f), qy = q0.y + s3 * (k == 2 ? .52f : .08f);
                   dl->AddRectFilled({qx, qy}, {qx + s3 * .4f, qy + s3 * .4f}, rgb((cc >> 16) & 255, (cc >> 8) & 255, cc & 255), 4 * u); } },
               m.n, m.d, !own ? fmtN(m.p) : on ? "شغّال · إيقاف" : "تشغيل", !own ? YELLOW : on ? GREY : GREEN, true, tag, !own)) {
        if (!own) { if (shopPay(m.p, why)) { modBuy(m); msg(std::string("اشتريت «") + m.n + "» وشغّلته"); } else msg(why); }
        else { modToggle(m); msg(std::string(modIsOn(m) ? "شغّلت «" : "وقّفت «") + m.n + "»"); } } } }
  else { static const int B[4][3] = {{100, 10, 0}, {550, 50, 50}, {1200, 100, 200}, {3200, 250, 700}};
    for (auto& r : B) if (card([&](ImVec2 a, ImVec2 b) { cubeIcon(dl, {(a.x + b.x) / 2, (a.y + b.y) / 2}, 26 * u); }, fmtN(r[0]) + " كيوب", r[2] ? "+" + fmtN(r[2]) + " هدية" : "", std::to_string(r[1]) + " ريال", GREY, true, "", false))
      msg("الدفع غير مفعّل بعد، يحتاج ربط بوابة دفع"); }
  dl->PopClipRect();
  const float content = 8 * u + ((n + 1) / 2) * (ch + 10 * u); listScroll_ = std::min(listScroll_, std::max(0.f, content - (bb.y - ba.y)));
  if (shopMsgT_ > 0) { shopMsgT_ -= 1.f / 60; const std::string v = pge::visualText(shopMsg_); const ImVec2 ts = tsz(bodyFont(), 16 * u, v); const ImVec2 a(disp.x / 2 - ts.x / 2 - 16 * u, disp.y - 128 * u);
    dl->AddRectFilled(a, {a.x + ts.x + 32 * u, a.y + ts.y + 14 * u}, rgb(0, 0, 0, 210), 8 * u); dl->AddText(bodyFont(), 16 * u, {a.x + 16 * u, a.y + 7 * u}, rgb(255, 255, 255), v.c_str()); }
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 64 * u}, {disp.x / 2 + 150 * u, disp.y - 18 * u}, "رجوع")) go(shopBack_);
}
// ---------------------------------------------------------------- أفضل اللاعبين: your points and your records
void Menu::topScr(ImDrawList* dl, ImVec2 disp) {
  title(dl, disp, 26, "أفضل اللاعبين"); const float u = u_, W = std::min(disp.x - 60 * u, 720 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; float y = 92 * u;
  { const ImVec2 a(x0, y), b(x1, y + 120 * u); dl->AddRectFilledMultiColor(a, b, rgb(60, 46, 10, 235), rgb(60, 46, 10, 235), rgb(20, 16, 6, 235), rgb(20, 16, 6, 235)); dl->AddRect(a, b, rgb(232, 182, 40), 8 * u, 0, 2 * u);
    label(dl, {x1 - 20 * u, y + 12 * u}, "نقاطك", 18, 1, rgb(255, 222, 120)); const std::string v = fmtN((double)scoreOf()); const ImVec2 ts = tsz(displayFont(), 48 * u, v);
    dl->AddText(displayFont(), 48 * u, {x1 - 20 * u - ts.x, y + 40 * u}, rgb(255, 255, 255), v.c_str());
    label(dl, {x0 + 20 * u, y + 18 * u}, "دقيقة لعب ×2 + الكسر + البناء", 12.5f, 0, rgb(210, 210, 210)); label(dl, {x0 + 20 * u, y + 40 * u}, "+ الأشجار ×10 + الخرفان ×5", 12.5f, 0, rgb(210, 210, 210)); }
  y += 136 * u;
  struct Row { const char* n; double v; };
  const Row R[] = {{"دقائق اللعب", std::floor(statValue("t") / 60)}, {"بلوكات كسرتها", statValue("brk")}, {"بلوكات بنيتها", statValue("plc")}, {"أشجار قطعتها", statValue("tree")}, {"خرفان", statValue("k_sheep")},
                   {"أبعد جولة في ZOMBIE ROUND", statValue("zrBest")}, {"زومبي قتلتهم", statValue("k_walker") + statValue("k_runner") + statValue("k_crawler") + statValue("k_brute") + statValue("k_boomer")},
                   {"كيوب جمعته", statValue("cubesE")}, {"مسافة مشي (م)", statValue("dWalk")}, {"مسافة بالمركبات (م)", statValue("dVeh")}};
  int i = 0; for (const Row& r : R) { const float ry = y + i * 38 * u; const ImVec2 a(x0, ry), b(x1, ry + 32 * u); dl->AddRectFilled(a, b, i % 2 ? rgb(0, 0, 0, 120) : rgb(0, 0, 0, 160), 4 * u);
    label(dl, {x1 - 16 * u, ry + 5 * u}, r.n, 15, 1); label(dl, {x0 + 16 * u, ry + 5 * u}, fmtN(r.v), 15, 0, rgb(255, 216, 74)); i++; }
  label(dl, {disp.x / 2, y + i * 38 * u + 10 * u}, "لوحة اللاعبين العالمية تطلع هنا لما يرتبط حسابك في Premium Games", 13, .5f, rgb(190, 190, 190));
  if (button(dl, {disp.x / 2 - 150 * u, disp.y - 64 * u}, {disp.x / 2 + 150 * u, disp.y - 18 * u}, "رجوع")) go(MAIN);
}
// ---- the mod maker (the original's modEdit): its name, description and colour; the play rules (×); block pictures painted 16 × 16; a starting bag
void Menu::ugcEditor(ImDrawList* dl, ImVec2 disp, MenuHooks& h) {
  const float u = u_, W = std::min(disp.x - 60 * u, 980 * u), x0 = disp.x / 2 - W / 2, x1 = x0 + W; UgcMod& m = ugcDraft_;
  title(dl, disp, 26, "صانع المودات"); float y = 70 * u;
  label(dl, {x1, y + 8 * u}, "اسم المود", 14, 1); field(dl, 91, {x1 - 420 * u, y}, {x1 - 100 * u, y + 34 * u}, m.name, "اسم المود", 32);
  { static const uint32_t PC[8] = {0x4caf50, 0x3a7bd5, 0xe0a020, 0xc8281e, 0x8a3ad0, 0x2aa8a8, 0x607080, 0xe86aa0}; for (int i = 0; i < 8; i++) { const ImVec2 a(x0 + i * 38 * u, y), b(a.x + 32 * u, y + 32 * u); dl->AddRectFilled(a, b, rgb((PC[i] >> 16) & 255, (PC[i] >> 8) & 255, PC[i] & 255), 4 * u);
      if (m.color == PC[i]) dl->AddRect(a, b, rgb(255, 222, 40), 4 * u, 0, 3 * u); if (hit(a, b) && click_) m.color = PC[i]; } label(dl, {x0 + 8 * 38 * u + 40 * u, y + 8 * u}, "لونه", 14, 1); }
  y += 42 * u; label(dl, {x1, y + 8 * u}, "وصف", 14, 1); field(dl, 92, {x0, y}, {x1 - 100 * u, y + 34 * u}, m.desc, "وش يسوي مودك؟", 200); y += 46 * u;
  // the rules
  label(dl, {x1, y}, "قوانين اللعب", 16, 1, rgb(255, 207, 74)); y += 26 * u; const float cw = (W - 20 * u) / 2;
  for (int k = 0; k < 7; k++) { const float cx1 = x1 - (k % 2) * (cw + 20 * u), cy = y + (k / 2) * 40 * u; label(dl, {cx1, cy + 8 * u}, UGC_RULE_N[k], 14, 1); char b[16]; std::snprintf(b, sizeof b, "×%.2f", m.rules[k]);
    const float bx = cx1 - 330 * u; if (button(dl, {bx, cy}, {bx + 40 * u, cy + 32 * u}, "-", GREY, m.rules[k] > UGC_RULE_LO[k] + .001f, 0, false, 15)) m.rules[k] = std::max(UGC_RULE_LO[k], m.rules[k] - .25f);
    label(dl, {bx + 100 * u, cy + 8 * u}, b, 15, .5f, std::fabs(m.rules[k] - 1) > .001f ? rgb(120, 220, 255) : rgb(230, 230, 230));
    if (button(dl, {bx + 160 * u, cy}, {bx + 200 * u, cy + 32 * u}, "+", GREY, m.rules[k] < UGC_RULE_HI[k] - .001f, 0, false, 15)) m.rules[k] = std::min(UGC_RULE_HI[k], m.rules[k] + .25f); }
  y += 4 * 40 * u + 8 * u;
  // the pictures: a block, its face, 16 × 16 pixels
  label(dl, {x1, y}, "تكسشرات البلوكات", 16, 1, rgb(255, 207, 74)); const float py = y + 26 * u;
  { float by = py; auto blkOk = [](int b) { return b > 0 && b < 900 && MATS[b].k == 0 && (MATS[b].has & 2) && MAT_NAME[b] && *MAT_NAME[b]; };
    if (!blkOk(ugcBlk_)) ugcBlk_ = 1;
    if (button(dl, {x1 - 40 * u, by}, {x1, by + 32 * u}, ">", GREY, true, 0, false, 14)) { int b = ugcBlk_; do { b = b <= 1 ? 899 : b - 1; } while (!blkOk(b)); ugcBlk_ = b; ugcTile_ = -1; }
    if (button(dl, {x1 - 300 * u, by}, {x1 - 260 * u, by + 32 * u}, "<", GREY, true, 0, false, 14)) { int b = ugcBlk_; do { b = b >= 899 ? 1 : b + 1; } while (!blkOk(b)); ugcBlk_ = b; ugcTile_ = -1; }
    label(dl, {x1 - 150 * u, by + 8 * u}, MAT_NAME[ugcBlk_], 14, .5f); by += 40 * u;
    { const int nf = chips(dl, {x1 - 300 * u, by}, 300 * u, {"فوق", "الجوانب", "تحت"}, ugcFace_); if (nf != ugcFace_) { ugcFace_ = nf; ugcTile_ = -1; } } by += 44 * u;
    const int tile = ugcFace_ == 0 ? MATS[ugcBlk_].t0 : ugcFace_ == 1 ? MATS[ugcBlk_].t1 : MATS[ugcBlk_].t2;
    if (ugcTile_ != tile) { ugcTile_ = tile; auto it = m.tiles.find(tile); if (it != m.tiles.end()) ugcPx_ = it->second; else if (!tileGet16(tile, ugcPx_.data())) ugcPx_.fill(0xff808080u); }
    static const uint32_t PAL[16] = {0xffffffff, 0xffb9b9b9, 0xff6a6a6a, 0xff1d1d1d, 0xffc8401e, 0xffe88a1f, 0xfff2c23a, 0xff3a9a2a, 0xff8ad04a, 0xff2a5ae0, 0xff4aa8ff, 0xff8a3ad0, 0xff8a5a34, 0xffc89a74, 0xffe86aa0, 0xff2aa8a8};
    for (int i = 0; i < 16; i++) { const ImVec2 a(x1 - 300 * u + (i % 8) * 37 * u, by + (i / 8) * 37 * u), b(a.x + 32 * u, a.y + 32 * u); dl->AddRectFilled(a, b, rgb((PAL[i] >> 16) & 255, (PAL[i] >> 8) & 255, PAL[i] & 255), 3 * u);
      if (ugcCol_ == PAL[i]) dl->AddRect(a, b, rgb(255, 222, 40), 3 * u, 0, 3 * u); if (hit(a, b) && click_) ugcCol_ = PAL[i]; } by += 80 * u;
    if (button(dl, {x1 - 300 * u, by}, {x1 - 154 * u, by + 34 * u}, "احفظ الصورة", YELLOW, true, 0, false, 14)) m.tiles[tile] = ugcPx_;
    if (button(dl, {x1 - 146 * u, by}, {x1, by + 34 * u}, "رجّع الأصل", GREY, m.tiles.count(tile) > 0, 0, false, 14)) { m.tiles.erase(tile); ugcTile_ = -1; }
    label(dl, {x1, by + 42 * u}, std::to_string(m.tiles.size()) + " تكسشر في المود · الزر اليمين يمسح", 12, 1, rgb(180, 180, 180));
    // the canvas
    const float cs = std::floor(std::min(14 * u, (disp.y - 100 * u - py) / 16)), gx0 = x1 - 330 * u - cs * 16, gy0 = py;
    for (int yy = 0; yy < 16; yy++) for (int xx = 0; xx < 16; xx++) { const uint32_t v = ugcPx_[yy * 16 + xx]; const ImVec2 a(gx0 + xx * cs, gy0 + yy * cs); dl->AddRectFilled(a, {a.x + cs, a.y + cs}, rgb((v >> 16) & 255, (v >> 8) & 255, v & 255)); }
    dl->AddRect({gx0, gy0}, {gx0 + cs * 16, gy0 + cs * 16}, rgb(0, 0, 0), 0, 0, 2 * u);
    if (hit({gx0, gy0}, {gx0 + cs * 16, gy0 + cs * 16}) && (held_ || ImGui::IsMouseDown(1))) { const int xx = (int)((mouse_.x - gx0) / cs), yy = (int)((mouse_.y - gy0) / cs); if (xx >= 0 && yy >= 0 && xx < 16 && yy < 16) ugcPx_[yy * 16 + xx] = ImGui::IsMouseDown(1) ? 0xff808080u : ugcCol_; }
    // the starting bag
    const float kx1 = gx0 - 30 * u, kx0 = x0; float ky = py; label(dl, {kx1, ky}, "حقيبة البداية (عوالم البقاء الجديدة)", 14, 1, rgb(255, 207, 74)); ky += 26 * u;
    auto itOk = [](int b) { return b > 0 && b < NMATS && b < 1000 && MAT_NAME[b] && *MAT_NAME[b]; }; if (!itOk(ugcKitM_)) ugcKitM_ = 5;
    if (button(dl, {kx1 - 40 * u, ky}, {kx1, ky + 32 * u}, ">", GREY, true, 0, false, 14)) { int b = ugcKitM_; do { b = b <= 1 ? 999 : b - 1; } while (!itOk(b)); ugcKitM_ = b; }
    if (button(dl, {kx0, ky}, {kx0 + 40 * u, ky + 32 * u}, "<", GREY, true, 0, false, 14)) { int b = ugcKitM_; do { b = b >= 999 ? 1 : b + 1; } while (!itOk(b)); ugcKitM_ = b; }
    label(dl, {(kx0 + kx1) / 2, ky + 8 * u}, MAT_NAME[ugcKitM_], 13, .5f); ky += 38 * u;
    if (button(dl, {kx0, ky}, {kx1, ky + 32 * u}, "أضف للحقيبة (+8)", GREEN, m.kit.size() < 20, 0, false, 14)) { bool f = false; for (auto& k : m.kit) if (k.first == ugcKitM_) { k.second = std::min(999, k.second + 8); f = true; } if (!f) m.kit.push_back({ugcKitM_, 8}); } ky += 40 * u;
    for (size_t i = 0; i < m.kit.size() && ky < disp.y - 100 * u; i++) { label(dl, {kx1, ky + 6 * u}, std::string(MAT_NAME[m.kit[i].first]) + " ×" + std::to_string(m.kit[i].second), 13, 1);
      if (button(dl, {kx0, ky}, {kx0 + 34 * u, ky + 28 * u}, "X", RED, true, 0, false, 13)) { m.kit.erase(m.kit.begin() + i); break; } ky += 32 * u; } }
  // done
  if (button(dl, {disp.x / 2 + 10 * u, disp.y - 60 * u}, {disp.x / 2 + 250 * u, disp.y - 16 * u}, "احفظ المود", YELLOW)) {
    if (m.name.empty()) m.name = "مود"; if (ugcEdit_ >= 0 && ugcEdit_ < (int)ugcMine().size()) ugcMine()[ugcEdit_] = m; else ugcMine().push_back(m);
    ugcSave(); if (h.dev) h.dev("inv"); ugcEdit_ = -2; shopMsg_ = "انحفظ «" + m.name + "» وشغّلته"; shopMsgT_ = 2.6f; }
  if (ugcEdit_ >= 0) { static float askT = -9; const bool ask = t_ - askT < 3; if (button(dl, {x0, disp.y - 60 * u}, {x0 + 200 * u, disp.y - 16 * u}, ask ? "متأكد؟" : "احذف المود", RED)) { if (ask) { askT = -9; ugcMine().erase(ugcMine().begin() + ugcEdit_); ugcSave(); if (h.dev) h.dev("inv"); ugcEdit_ = -2; return; } askT = t_; } }
  if (button(dl, {disp.x / 2 - 250 * u, disp.y - 60 * u}, {disp.x / 2 - 10 * u, disp.y - 16 * u}, "رجوع")) ugcEdit_ = -2;
}

}  // namespace blocki
