// BLOCK I (C++): the bag, crafting, chest and furnace screens and the hand row, drawn like the original (renderMcInv,
// bagCraftUI, mccRender, renderStation, #bar). See inv_ui.h.
#include "inv_ui.h"
#include "devinv.h"

#include <SDL.h>

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "arabic.h"
#include "craft_data.h"
#include "mat_names.h"
#include "mats_data.h"

namespace blocki {
// where the pointer is, from SDL's own window-relative position (Dear ImGui's "global mouse" fallback can be off on
// high-DPI Windows screens: clicks then miss the buttons)
static ImVec2 mouseNow() { int x = 0, y = 0; SDL_GetMouseState(&x, &y); return ImVec2((float)x, (float)y); }

static ImFont* F() { ImFontAtlas* a = ImGui::GetIO().Fonts; return a->Fonts.Size > 1 ? a->Fonts[1] : a->Fonts[0]; }
static ImVec2 tsize(float size, const std::string& v) { return F()->CalcTextSizeA(size, FLT_MAX, 0, v.c_str()); }
// text: Arabic joined and ordered; align 0 left, .5 centre, 1 right
static void txt(ImDrawList* dl, float size, ImVec2 p, ImU32 col, const std::string& s, float align = 0, ImU32 shadow = 0, float sh = 2) {
  const std::string v = pge::visualText(s); const ImVec2 ts = tsize(size, v); p.x -= ts.x * align;
  if (shadow) dl->AddText(F(), size, {p.x + sh, p.y + sh}, shadow, v.c_str()); dl->AddText(F(), size, p, col, v.c_str());
}
// text standing up, read from the top (CSS writing-mode: vertical-rl), centred on x, starting at y, cut at maxLen
static void txtV(ImDrawList* dl, float size, float x, float y, float maxLen, ImU32 col, std::string s) {
  std::string v = pge::visualText(s); ImVec2 ts = tsize(size, v);
  if (ts.x > maxLen) { std::u32string u = pge::toU32(s); while (!u.empty()) { u.pop_back(); v = pge::visualText(pge::toUtf8(u) + "…"); ts = tsize(size, v); if (ts.x <= maxLen) break; } }
  const int v0 = dl->VtxBuffer.Size; const ImVec2 p(x - ts.x / 2, y + maxLen / 2 - ts.y / 2);
  dl->AddText(F(), size, {p.x + 1, p.y + 2}, IM_COL32(0, 0, 0, 160), v.c_str()); dl->AddText(F(), size, p, col, v.c_str());
  const float cx = x, cy = y + maxLen / 2; const float shiftY = -(maxLen - ts.x) / 2;   // the start of the text at the top
  for (int i = v0; i < dl->VtxBuffer.Size; i++) { ImDrawVert& q = dl->VtxBuffer[i]; const float dx = q.pos.x - cx, dy = q.pos.y - cy; q.pos.x = cx - dy; q.pos.y = cy + dx + shiftY; }
}
static ImU32 rgb(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

// ---------------------------------------------------------------- an item's picture: blocks as a little cube (isoClass), the rest flat
void InvUI::icon(ImDrawList* dl, int m, ImVec2 a, ImVec2 b, bool shadow) const {
  if (m <= 0 || m >= NMATS || !icons) return; const MatInfo& M = MATS[m]; const float AC = 30.f;
  auto uv = [&](int t, float u, float v) { return ImVec2(((t % 30) + u) / AC, ((t / 30) + v) / AC); };
  const bool iso = (M.k == 0 || M.iso) && (M.has & 2) && !M.shp;
  if (!iso) {
    const float w = b.x - a.x, h = b.y - a.y; const ImVec2 p0(a.x + w * .16f, a.y + h * .16f), p1(b.x - w * .12f, b.y - h * .12f);
    if (shadow) dl->AddImage((ImTextureID)(intptr_t)icons, {p0.x, p0.y + w * .04f}, {p1.x, p1.y + w * .04f}, uv(M.ic, 0, 0), uv(M.ic, 1, 1), IM_COL32(0, 0, 0, 120));
    dl->AddImage((ImTextureID)(intptr_t)icons, p0, p1, uv(M.ic, 0, 0), uv(M.ic, 1, 1));
    return;
  }
  // the original's 64 px cube: top (t0) and two sides (t1, 20 % and 40 % darker)
  const float w = b.x - a.x, s = w * 0.78f / 64.f; const ImVec2 o(a.x + w * 0.11f, a.y + w * 0.12f);
  auto P = [&](float x, float y) { return ImVec2(o.x + x * s, o.y + y * s); };
  auto face = [&](int t, ImVec2 p00, ImVec2 p10, ImVec2 p11, ImVec2 p01, float shade) { const int c = (int)(255 * (1 - shade));
    dl->AddImageQuad((ImTextureID)(intptr_t)icons, p00, p10, p11, p01, uv(t, .02f, .02f), uv(t, .98f, .02f), uv(t, .98f, .98f), uv(t, .02f, .98f), IM_COL32(c, c, c, 255)); };
  face(M.t0, P(32, 3), P(60, 17), P(32, 31), P(4, 17), 0);
  face(M.t1, P(4, 17), P(32, 31), P(32, 62), P(4, 48), .2f);
  face(M.t1, P(32, 31), P(60, 17), P(60, 48), P(32, 62), .4f);
}

static std::string num(int n) { return std::to_string(n); }

// ---------------------------------------------------------------- the hand row (#bar): 0 | 1 … 9 | −
void InvUI::hudImpl(Play& p, ImDrawList* dl, ImVec2 disp) {
  const float sl = std::max(26.f, std::min(52.f, (disp.x - 92) / 11.6f)), gap = 4, sep = 12;
  const float W = sl * 11 + gap * 10 + sep * 2 + 8, x0 = disp.x / 2 - W / 2, y0 = disp.y - 3 - sl - 8;
  dl->AddRectFilled({x0, y0}, {x0 + W, y0 + sl + 8}, rgb(16, 26, 36, 150), 3); dl->AddRect({x0, y0}, {x0 + W, y0 + sl + 8}, rgb(0, 0, 0, 255), 3, 0, 2);
  const int order[HOTN] = {9, 0, 1, 2, 3, 4, 5, 6, 7, 8, 10}; float x = x0 + 4;
  for (int k = 0; k < HOTN; k++) { const int i = order[k]; const ImVec2 a(x, y0 + 4), b(x + sl, y0 + 4 + sl);
    dl->AddRectFilled(a, b, i >= 9 ? rgb(255, 200, 61, 26) : rgb(255, 255, 255, 18), 2); dl->AddRect(a, b, i >= 9 ? rgb(255, 200, 61, 90) : rgb(0, 0, 0, 120), 2, 0, 1.5f);
    const int m = p.inv.hot[i]; if (m) icon(dl, m, a, b);
    txt(dl, 11, {a.x + 4, a.y + 1}, rgb(200, 205, 210, 170), i == 9 ? "0" : i == 10 ? "-" : num(i + 1));
    if (m && p.mode == Mode::Survival && p.inv.hn[i] > 1) txt(dl, sl * .3f, {b.x - 3, b.y - sl * .34f}, rgb(255, 255, 255), num(p.inv.hn[i]), 1, rgb(63, 63, 63), 1.5f);
    if (i == p.inv.sel) dl->AddRect({a.x - 2, a.y - 2}, {b.x + 2, b.y + 2}, rgb(235, 236, 238), 2, 0, 3);
    x += sl + gap; if (k == 0 || k == 9) { dl->AddLine({x + sep / 2 - gap / 2, y0 + 8}, {x + sep / 2 - gap / 2, y0 + sl}, rgb(0, 0, 0, 200), 2); x += sep; } }
}

// ---------------------------------------------------------------- input shared by the screens
void InvUI::keys(Play& p) {
  ImGuiIO& io = ImGui::GetIO();
  if (!hov || p.mode != Mode::Survival) return;
  for (int k = 0; k < 9; k++) if (ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + k), false)) {
    Inventory& I = p.inv;
    if (hov == 'b' && hovM) { const int t = std::min(hovN, Inventory::stackOf(hovM)); if (I.hot[k]) I.bagAdd(I.hot[k], I.hn[k]); I.bagSub(hovM, t); I.hot[k] = hovM; I.hn[k] = t; }
    else if (hov == 'h' && hovI >= 0 && hovI != k) { std::swap(I.hot[k], I.hot[hovI]); std::swap(I.hn[k], I.hn[hovI]); }
    return; }
  if (ImGui::IsKeyPressed(ImGuiKey_Q, false)) {
    const bool all = io.KeyCtrl;
    if (hov == 'b' && hovM) { const int t = all ? hovN : 1; p.inv.bagSub(hovM, t); p.throwOut(hovM, t); }
    else if (hov == 'h' && hovI >= 0 && p.inv.hot[hovI]) { Inventory& I = p.inv; const int m = I.hot[hovI], t = all ? I.hn[hovI] : 1; I.hn[hovI] -= t; if (I.hn[hovI] <= 0) { I.hot[hovI] = 0; I.hn[hovI] = 0; } p.throwOut(m, t); }
    hov = 0; }
}

void InvUI::screenImpl(Play& p, ImDrawList* dl, ImVec2 disp) {
  ImGuiIO& io = ImGui::GetIO(); { const ImVec2 m = mouseNow(); mouse = ImVec2(m.x / k_, m.y / k_); } for (int b = 0; b < 2; b++) { down[b] = ImGui::IsMouseClicked(b); up[b] = ImGui::IsMouseReleased(b); }
  dbl = ImGui::IsMouseDoubleClicked(0); shift = io.KeyShift; ctrl = io.KeyCtrl; wheel = io.MouseWheel; hov = 0; hovI = -1; hovM = hovN = 0; tip.clear(); hotHover = -1; overPanel = false;
  // a stack picked up by a press and dragged: letting go is a click where it is let go (put down there)
  if (synth >= 0) { down[synth] = true; synth = -1; dbl = false; }
  const bool hadCur = (bool)p.cur;
  if (p.station == 'i') bag(p, dl, disp); else card(p, dl, disp);
  if (!hadCur && p.cur && (down[0] || down[1])) { pickedByPress = true; pickBtn = down[1] ? 1 : 0; pickAt = mouse; }
  if (pickedByPress && up[pickBtn]) { pickedByPress = false; const float dx = mouse.x - pickAt.x, dy = mouse.y - pickAt.y; if (p.cur && dx * dx + dy * dy > 64 && !dragOn) synth = 0; }
  if (!p.cur) pickedByPress = false;
  // a stack held over nothing (outside the bag's panel) and clicked: survival throws it out in front of you, creative lets it go
  if (p.station == 'i' && p.cur && !overPanel && (down[0] || down[1]) && !dragOn) { if (p.mode == Mode::Survival) { p.throwOut(p.cur.m, down[1] ? 1 : p.cur.n); p.cur.n -= down[1] ? 1 : p.cur.n; if (p.cur.n <= 0) p.cur = Slot(); } else p.cur = Slot(); }
  // creative: the dragged block
  if (cdrag.on) { const float dx = mouse.x - cdrag.at.x, dy = mouse.y - cdrag.at.y, lim = cdrag.from >= 0 ? 12.f : 6.f; if (dx * dx + dy * dy > lim * lim) cdrag.moved = true;
    if (cdrag.moved) { const float s = 50; const ImVec2 a(mouse.x - s / 2, mouse.y - s / 2), b(mouse.x + s / 2, mouse.y + s / 2); icon(dl, cdrag.m, a, b);
      if (cdrag.from >= 0 && hotHover < 0) { dl->AddCircleFilled({b.x - 4, a.y + 4}, 10, rgb(200, 45, 40)); txt(dl, 15, {b.x - 4, a.y - 5}, rgb(255, 255, 255), "×", .5f); } }
    if (up[0]) { Inventory& I = p.inv; const CDrag d = cdrag; cdrag = CDrag();
      if (!d.moved) { if (d.from < 0) { int at = -1; for (int j = 0; j < HOTN; j++) if (!I.hot[j]) { at = j; break; } if (at < 0) at = I.sel; I.hot[at] = d.m; I.hn[at] = 1; I.sel = at; } else I.sel = d.from; }
      else if (hotHover >= 0) { if (d.from < 0) { I.hot[hotHover] = d.m; I.hn[hotHover] = 1; I.sel = hotHover; } else if (hotHover != d.from) { std::swap(I.hot[hotHover], I.hot[d.from]); std::swap(I.hn[hotHover], I.hn[d.from]); I.sel = hotHover; } }
      else if (d.from >= 0) { I.hot[d.from] = 0; I.hn[d.from] = 0; p.say(d.from == 9 ? "أُفرغت الخانة 0" : d.from == 10 ? "أُفرغت الخانة اليمنى" : "أُفرغت الخانة " + num(d.from + 1)); } } }
  // the sweep ends: the held stack is shared out over the squares it passed
  if (dragOn && up[dragBtn]) { dragOn = false; p.spread(dragCells, dragBtn == 1); dragCells.clear(); }
  keys(p);
  // what the pointer holds follows it
  if (p.cur) { const float s = 44; const ImVec2 a(mouse.x - s / 2, mouse.y - s / 2), b(mouse.x + s / 2, mouse.y + s / 2); icon(dl, p.cur.m, a, b);
    if (p.cur.n > 1) txt(dl, 15, {b.x, b.y - 16}, rgb(255, 255, 255), num(p.cur.n), 1, rgb(63, 63, 63), 1.5f); }
  else if (!tip.empty() && p.station != 'i') { const std::string v = pge::visualText(tip); const ImVec2 ts = tsize(15, v); const ImVec2 a(mouse.x + 14, mouse.y + 18);
    dl->AddRectFilled(a, {a.x + ts.x + 12, a.y + ts.y + 8}, rgb(20, 20, 24, 235), 3); dl->AddText(F(), 15, {a.x + 6, a.y + 4}, rgb(255, 255, 255), v.c_str()); }
}

// big screens (4K): the hand row and the card screens are drawn at their original size, then scaled up together
static float uiScale(ImVec2 disp) { return std::max(1.f, std::min(disp.y / 900.f, disp.x / 1600.f)); }
template <class F> static void scaled(ImDrawList* dl, float k, F draw) {
  const int v0 = dl->VtxBuffer.Size, c0 = dl->CmdBuffer.Size > 0 ? dl->CmdBuffer.Size - 1 : 0; draw();
  if (k == 1.f) return; for (int i = v0; i < dl->VtxBuffer.Size; i++) { dl->VtxBuffer[i].pos.x *= k; dl->VtxBuffer[i].pos.y *= k; }
  for (int i = c0; i < dl->CmdBuffer.Size; i++) { ImVec4& r = dl->CmdBuffer[i].ClipRect; r.x *= k; r.y *= k; r.z *= k; r.w *= k; }
}
void InvUI::hud(Play& p, ImDrawList* dl, ImVec2 disp) { const float k = uiScale(disp); scaled(dl, k, [&] { hudImpl(p, dl, ImVec2(disp.x / k, disp.y / k)); }); }
void InvUI::screen(Play& p, ImDrawList* dl, ImVec2 disp) {
  if (p.station == 'i') { k_ = 1; screenImpl(p, dl, disp); return; }   // the bag sizes itself to the screen
  k_ = uiScale(disp); scaled(dl, k_, [&] { screenImpl(p, dl, ImVec2(disp.x / k_, disp.y / k_)); });
}

// a square of the bag screens: the hover colour, the picture and the count
static void bagSlot(ImDrawList* dl, ImVec2 a, ImVec2 b, bool hover, ImU32 base = IM_COL32(97, 99, 103, 255)) { dl->AddRectFilled(a, b, hover ? IM_COL32(93, 95, 94, 255) : base); }

// ---------------------------------------------------------------- the bag's LED lights (the original's applyLed / tvLed: colour, brightness, still, pulse, wave, rainbow, blink)
static const int LEDSW[9] = {0xb3302c, 0xff7a1a, 0xffd21a, 0x2bff5a, 0x1ae8ff, 0x2a6bff, 0xa82aff, 0xff2ad0, 0xffffff};
static const char* LEDSWN[9] = {"أحمر", "برتقالي", "أصفر", "أخضر", "سماوي", "أزرق", "بنفسجي", "وردي", "أبيض"};
static const char* LEDMODES[5] = {"ثابت", "نبض", "موجة", "قوس قزح", "وميض"};
static void hueRotate(float& r, float& g, float& b, float deg) {   // CSS hue-rotate()
  const float a = deg * 3.14159265f / 180, c = std::cos(a), s = std::sin(a);
  const float R = (.213f + c * .787f - s * .213f) * r + (.715f - c * .715f - s * .715f) * g + (.072f - c * .072f + s * .928f) * b;
  const float G = (.213f - c * .213f + s * .143f) * r + (.715f + c * .285f + s * .140f) * g + (.072f - c * .072f - s * .283f) * b;
  const float B = (.213f - c * .213f - s * .787f) * r + (.715f - c * .715f + s * .715f) * g + (.072f + c * .928f + s * .072f) * b;
  r = std::clamp(R, 0.f, 255.f); g = std::clamp(G, 0.f, 255.f); b = std::clamp(B, 0.f, 255.f);
}
ImU32 InvUI::ledColor(float k, float alpha) const {
  if (!ledOn) return rgb(70, 70, 70, (int)(255 * std::min(1.f, alpha * 1.4f)));
  const int hx = ledMode == 3 ? 0xff2a2a : ledC; const float br = std::clamp(ledB, 10, 100) / 100.f, core = .45f + .55f * br;
  float r = ((hx >> 16) & 255) * core, g = ((hx >> 8) & 255) * core, b = (hx & 255) * core; const double t = ImGui::GetTime(); float op = 1;
  if (ledMode == 1) op = .675f + .325f * std::cos((float)(t / 2.6 * 6.2831853));                                   // pulse: 1 → .35 → 1
  else if (ledMode == 2) op = .675f + .325f * std::cos((float)((t + k * .16) / 1.6 * 6.2831853));                 // wave: the pulse running along
  else if (ledMode == 4) op = std::fmod(t + k * .23, 1.1) < .605 ? 1.f : .18f;                                   // blink
  else if (ledMode == 3) hueRotate(r, g, b, (float)std::fmod((t + k * .35) / 5.0 * 360.0, 360.0));                 // rainbow
  return rgb((int)r, (int)g, (int)b, (int)(255 * std::clamp(alpha * op, 0.f, 1.f)));
}
// a lit bar: its core and the glow round it
static void ledBar(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 core, ImU32 glow, float spread) {
  for (int i = 3; i >= 1; i--) { const float e = spread * i / 3; ImU32 c = (glow & 0x00ffffff) | ((ImU32)(((glow >> 24) & 255) * (.28f + .25f * (3 - i))) << 24); dl->AddRectFilled({a.x - e, a.y - e}, {b.x + e, b.y + e}, c, e); }
  dl->AddRectFilled(a, b, core, 1);
}

// ---------------------------------------------------------------- the bag (renderMcInv): everything on a grid of small squares u, a slot 5 x 5 of them
void InvUI::bag(Play& p, ImDrawList* dl, ImVec2 disp) {
  const bool sv = p.mode == Mode::Survival;
  const float cs = std::max(20.f, 5 * std::floor(std::min({(disp.x - 16 - 10) / 14.6f, (disp.y - 12 - 10) / 10.8f, 130.f}) / 5)), u = cs / 5;
  const float ox = std::floor((disp.x - 73 * u) / 2), oy = std::floor((disp.y - 54 * u) / 2);
  auto A = [&](float x, float y) { return ImVec2(ox + x * u, oy + (y + 7) * u); };
  auto cell = [&](int c, int r) { return A(10 + (c - 1) * 6.f, 2 + (r - 1) * 6.f); };   // the items area: column c, row r (from 1)
  const float fs = cs * .3f;
  auto count = [&](ImVec2 b, int n) { if (n > 1) txt(dl, fs, {b.x - cs * .06f, b.y - fs * 1.05f}, rgb(255, 255, 255), num(n), 1, rgb(63, 63, 63), 2); };
  int prev = 0;
  // the creative tabs above the panel: arrow, 9 categories, arrow
  static std::vector<int> invv; invv = invItems(); const int ncat = (int)(sizeof(craft::CATS) / sizeof(craft::CATS[0]));
  const int ntabs = ncat + 1 + (invv.empty() ? 0 : 1), pages = (ntabs + 8) / 9;   // the last one: the developer's inventions (اختراعاتي)
  auto catOf = [&](int t, int& n, const int*& ms) -> std::string { static std::vector<int> all; if (all.empty()) for (auto& c : craft::CATS) all.insert(all.end(), c.m, c.m + c.n);
    if (t == 0) { n = (int)all.size(); ms = all.data(); return "الكل"; } if (t == ncat + 1) { n = (int)invv.size(); ms = invv.data(); return "اختراعاتي"; } n = craft::CATS[t - 1].n; ms = craft::CATS[t - 1].m; return craft::CATS[t - 1].name; };
  if (!sv) {
    for (int d = -1; d <= 1; d += 2) { const ImVec2 a = A(d < 0 ? 1 : 65, -7), b(a.x + 7 * u, a.y + 7 * u); const bool h = hit(a, b);
      dl->AddRectFilled(a, b, rgb(140, 140, 140)); dl->AddRect(a, b, rgb(194, 194, 194), 0, 0, u * .5f);
      const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2, r = u * 2.2f * (h ? 1.08f : 1); const ImU32 g = rgb(41, 193, 76);
      if (d < 0) { dl->AddTriangleFilled({cx - r, cy}, {cx - r * .1f, cy - r}, {cx - r * .1f, cy + r}, g); dl->AddRectFilled({cx - r * .15f, cy - r * .36f}, {cx + r, cy + r * .36f}, g); }
      else { dl->AddTriangleFilled({cx + r, cy}, {cx + r * .1f, cy + r}, {cx + r * .1f, cy - r}, g); dl->AddRectFilled({cx - r, cy - r * .36f}, {cx + r * .15f, cy + r * .36f}, g); }
      if (h && down[0]) { tabPage = (tabPage + d + pages) % pages; } }
    for (int k = 0; k < 9; k++) { const int t = tabPage * 9 + k; const ImVec2 a = A(10 + 6.f * k, -6), b(a.x + 5 * u, a.y + 5 * u);
      const bool on = t == tab; dl->AddRectFilled(a, ImVec2(b.x, b.y + (on ? u : 0)), on ? rgb(169, 173, 177) : rgb(176, 176, 176)); dl->AddRect(a, b, rgb(0, 0, 0, 90));
      if (t >= ntabs) continue; int n; const int* ms; const std::string nm = catOf(t, n, ms); icon(dl, t == 0 ? 1 : ms[0], a, b);
      if (hit(a, b)) { tip = nm; if (down[0]) { tab = t; row = 0; } } } }
  // the panel and its glass, LED strips and scroll bar
  { const ImVec2 a = A(0, 0), b = A(73, 40); dl->AddRectFilled(a, b, rgb(169, 173, 177)); if (hit(A(0, -8), A(73, 47))) overPanel = true; }
  const ImVec2 ga = A(2, 2), gb = A(7, 31); dl->AddRectFilled(ga, gb, rgb(97, 98, 103));
  for (float lx : {8.f, 64.f}) { const ImVec2 a = A(lx, 2), b = A(lx + 1, 31); dl->AddRectFilled(a, b, rgb(31, 33, 36));
    const int segs = 12; for (int q = 0; q < segs; q++) { const float y0 = a.y + u + (b.y - a.y - 2 * u) * q / segs, y1 = a.y + u + (b.y - a.y - 2 * u) * (q + 1) / segs;   // the strip lights along its length (waves run down it)
      ledBar(dl, {a.x, y0}, {b.x, y1 + .5f}, ledColor((lx > 30 ? 12 : 0) + q * .5f, 1), ledColor((lx > 30 ? 12 : 0) + q * .5f, ledOn ? .35f : 0), ledOn ? u * .55f : 0); } }
  int maxRow = 0;
  // ---- the items (or the LED panel)
  if (ledOpen_) {
    for (int r = 0; r < 5; r++) for (int c = 0; c < 9; c++) { const ImVec2 a = cell(c + 1, r + 1); dl->AddRectFilled(a, {a.x + cs, a.y + cs}, rgb(80, 82, 86)); }
    const ImVec2 pa = A(13, 4), pb = A(60, 29); dl->AddRectFilled(pa, pb, rgb(32, 34, 38, 245), u); dl->AddRect(pa, pb, rgb(0, 0, 0), u, 0, 2);
    txt(dl, cs * .32f, {pb.x - u * 1.5f, pa.y + u}, rgb(255, 255, 255), "إضاءة الليد", 1);
    { const ImVec2 xa(pa.x + u, pa.y + u * .8f), xb(xa.x + u * 3, xa.y + u * 3); const bool h = hit(xa, xb); dl->AddRectFilled(xa, xb, h ? rgb(190, 60, 50) : rgb(90, 90, 96), 3); txt(dl, cs * .3f, {(xa.x + xb.x) / 2, xa.y + u * .3f}, rgb(255, 255, 255), "×", .5f); if (h && down[0]) ledOpen_ = false; }
    // the colours, then the rainbow
    for (int i = 0; i < 10; i++) { const ImVec2 a(pa.x + u * (2 + i * 4.3f), pa.y + u * 5), b(a.x + u * 3.4f, a.y + u * 3.4f); const bool h = hit(a, b);
      const bool on = i < 9 ? (ledMode != 3 && ledC == LEDSW[i]) : ledMode == 3;
      if (i < 9) dl->AddRectFilled(a, b, rgb((LEDSW[i] >> 16) & 255, (LEDSW[i] >> 8) & 255, LEDSW[i] & 255), u * .4f);
      else for (int q = 0; q < 6; q++) { float r = 255, g = 42, bb = 42; hueRotate(r, g, bb, q * 60.f); dl->AddRectFilled({a.x + (b.x - a.x) * q / 6, a.y}, {a.x + (b.x - a.x) * (q + 1) / 6, b.y}, rgb((int)r, (int)g, (int)bb)); }
      dl->AddRect({a.x - 2, a.y - 2}, {b.x + 2, b.y + 2}, on ? rgb(255, 255, 255) : h ? rgb(170, 170, 170) : rgb(0, 0, 0, 0), u * .4f, 0, on ? 3.f : 2.f);
      if (h) { tip = i < 9 ? LEDSWN[i] : "قوس قزح"; if (down[0]) { if (i < 9) { ledC = LEDSW[i]; if (ledMode == 3) ledMode = 0; } else ledMode = 3; ledOn = true; ledDirty = true; } } }
    // how it moves
    for (int m = 0; m < 5; m++) { const ImVec2 a(pa.x + u * (2 + m * 8.7f), pa.y + u * 10.5f), b(a.x + u * 8, a.y + u * 3.4f); const bool h = hit(a, b), on = ledMode == m;
      dl->AddRectFilled(a, b, on ? ledColor(m, 1) : h ? rgb(80, 82, 90) : rgb(58, 60, 66), u * .5f); txt(dl, cs * .24f, {(a.x + b.x) / 2, a.y + u * .7f}, on ? rgb(20, 20, 20) : rgb(230, 230, 230), LEDMODES[m], .5f);
      if (h && down[0]) { ledMode = m; ledOn = true; ledDirty = true; } }
    // brightness
    { const ImVec2 a(pa.x + u * 10, pa.y + u * 16.2f), b(pb.x - u * 9, a.y + u * 1.2f); txt(dl, cs * .24f, {pb.x - u * 2, a.y - u * .7f}, rgb(230, 230, 230), "السطوع", 1);
      dl->AddRectFilled(a, b, rgb(70, 72, 78), u); const float k = (ledB - 10) / 90.f; dl->AddRectFilled(a, {a.x + (b.x - a.x) * k, b.y}, ledColor(0, 1), u);
      dl->AddCircleFilled({a.x + (b.x - a.x) * k, (a.y + b.y) / 2}, u * 1.1f, rgb(240, 240, 240)); txt(dl, cs * .24f, {pa.x + u * 2, a.y - u * .7f}, rgb(230, 230, 230), num(ledB) + "%", 0);
      if (ImGui::IsMouseDown(0) && mouse.y > a.y - u * 1.5f && mouse.y < b.y + u * 1.5f && mouse.x > a.x - u && mouse.x < b.x + u) { const int nb = (int)std::lround(10 + 90 * std::clamp((mouse.x - a.x) / (b.x - a.x), 0.f, 1.f)); if (nb != ledB) { ledB = nb; ledDirty = true; } } }
    // on / off
    { const ImVec2 a(pa.x + u * 13, pa.y + u * 20), b(pb.x - u * 13, a.y + u * 3.4f); const bool h = hit(a, b);
      dl->AddRectFilled(a, b, ledOn ? rgb(106, 168, 79) : h ? rgb(90, 90, 96) : rgb(70, 70, 76), u * .5f); txt(dl, cs * .26f, {(a.x + b.x) / 2, a.y + u * .7f}, rgb(255, 255, 255), ledOn ? "الإضاءة: تشتغل" : "الإضاءة: طافية", .5f);
      if (h && down[0]) { ledOn = !ledOn; ledDirty = true; } }
  } else if (!sv) {
    int n; const int* ms; catOf(tab, n, ms);
    std::vector<int> items; for (int i = 0; i < n; i++) if (ms[i] > 0 && ms[i] < NMATS) items.push_back(ms[i]);
    const int rows = std::max(5, ((int)items.size() + 8) / 9); maxRow = rows - 5; row = std::max(0, std::min(maxRow, row));
    if (wheel != 0 && hit(A(10, 2), A(63, 31))) row = std::max(0, std::min(maxRow, row + (wheel < 0 ? 5 : -5)));
    for (int r = 0; r < 5; r++) for (int c = 0; c < 9; c++) { const int k = (row + r) * 9 + c; const ImVec2 a = cell(c + 1, r + 1), b(a.x + cs, a.y + cs); const bool h = hit(a, b);
      bagSlot(dl, a, b, h && k < (int)items.size()); if (k >= (int)items.size()) continue; const int m = items[k]; icon(dl, m, a, b);
      if (h) { prev = m; if (down[0] && !cdrag.on) cdrag = CDrag{true, m, -1, mouse, false};
        else if (down[1]) { int at = -1; for (int j = 0; j < 9; j++) if (!p.inv.hot[j]) { at = j; break; } if (at < 0) at = p.inv.sel; p.inv.hot[at] = m; p.inv.hn[at] = 1; } } }
  } else {
    // armour either side of the character, crafting 2 x 2 → arrow → result, 27 bag squares below
    const char* armN[4] = {"الخوذة", "الدرع", "البنطلون", "الجزمة"}; const int armC[4][2] = {{1, 1}, {1, 2}, {4, 1}, {4, 2}};
    for (int k = 0; k < 4; k++) { const ImVec2 a = cell(armC[k][0], armC[k][1]), b(a.x + cs, a.y + cs); const bool h = hit(a, b); bagSlot(dl, a, b, h);
      const int m = k == 1 ? p.armorWorn : 0; if (m) icon(dl, m, a, b); else { // the empty square's outline picture
        const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2, r = cs * .22f; const ImU32 g = rgb(130, 132, 136);
        if (k == 0) { dl->AddRectFilled({cx - r, cy - r * .6f}, {cx + r, cy + r * .2f}, g, r * .5f); dl->AddRectFilled({cx - r * 1.2f, cy + r * .1f}, {cx + r * 1.2f, cy + r * .35f}, g); }
        else if (k == 1) { dl->AddRectFilled({cx - r * .8f, cy - r}, {cx + r * .8f, cy + r}, g, 2); dl->AddRectFilled({cx - r * 1.3f, cy - r}, {cx + r * 1.3f, cy - r * .4f}, g, 2); }
        else if (k == 2) { dl->AddRectFilled({cx - r, cy - r}, {cx + r, cy - r * .5f}, g); dl->AddRectFilled({cx - r, cy - r}, {cx - r * .15f, cy + r}, g); dl->AddRectFilled({cx + r * .15f, cy - r}, {cx + r, cy + r}, g); }
        else { dl->AddRectFilled({cx - r, cy - r * .2f}, {cx - r * .2f, cy + r * .6f}, g); dl->AddRectFilled({cx + r * .2f, cy - r * .2f}, {cx + r, cy + r * .6f}, g); dl->AddRectFilled({cx - r * 1.3f, cy + r * .4f}, {cx - r * .2f, cy + r * .8f}, g); dl->AddRectFilled({cx + r * .2f, cy + r * .4f}, {cx + r * 1.3f, cy + r * .8f}, g); } }
      if (h) { if (m) prev = m; else tip = armN[k];
        if (down[0] && k == 1) { bool isArm = false; for (auto& ar : craft::ARMOR) if (p.cur && ar.m == p.cur.m) isArm = true;
          if (isArm) { const int old = p.armorWorn; p.armorWorn = p.cur.m; p.cur = old ? Slot{old, 1} : Slot(); }
          else if (!p.cur && p.armorWorn) { p.cur = {p.armorWorn, 1}; p.armorWorn = 0; } } } }
    { // the character: your figure as in the game (its parts, clothes, outfit), turned towards the pointer like the original's
      const ImVec2 a = cell(2, 1), b(a.x + 11 * u, a.y + 11 * u); dl->AddRectFilled(a, b, rgb(17, 17, 17)); dl->AddRect(a, b, rgb(118, 118, 118), 0, 0, cs * .045f);
      const float cx = (a.x + b.x) / 2, cyc = (a.y + b.y) / 2;
      std::vector<FigTri> tris;
      if (figure) { const float yawT = std::atan((mouse.x - cx) / (u * 14.f)) * 0.9f, pitT = std::atan((mouse.y - (a.y + u * 2.5f)) / (u * 14.f)) * 0.7f;
        figYaw_ += (yawT - figYaw_) * .25f; figPit_ += (pitT - figPit_) * .25f;   // smooth, no jumps
        figure(3.14159265f + figYaw_, -figPit_, tris); }
      if (!tris.empty()) {
        float mnY = 1e9f, mxY = -1e9f; for (auto& t : tris) for (int k = 0; k < 3; k++) { mnY = std::min(mnY, t.p[k * 3 + 1]); mxY = std::max(mxY, t.p[k * 3 + 1]); }
        const float H = std::max(.5f, mxY - mnY), sc = (b.y - a.y) * .78f / H, midY = (mnY + mxY) * .5f;
        dl->AddEllipseFilled({cx, cyc + H * .5f * sc + u * .1f}, {u * 2.4f, u * .5f}, rgb(0, 0, 0, 110));
        // seen from in front and a little above: x right, y up, z towards the screen; far triangles first
        const float tilt = .18f, ct = std::cos(tilt), st = std::sin(tilt);
        struct D { float z; int i; }; std::vector<D> order; order.reserve(tris.size());
        auto view = [&](float x, float y, float z, float& ox, float& oy, float& oz) { const float y2 = y - midY; ox = x; oy = y2 * ct - z * st; oz = y2 * st + z * ct; };
        for (size_t i = 0; i < tris.size(); i++) { float zs = 0; for (int k = 0; k < 3; k++) { float ox, oy, oz; view(tris[i].p[k * 3], tris[i].p[k * 3 + 1], tris[i].p[k * 3 + 2], ox, oy, oz); zs += oz; } order.push_back({zs, (int)i}); }
        std::sort(order.begin(), order.end(), [](const D& x, const D& y) { return x.z < y.z; });
        dl->PushClipRect(a, b, true);
        for (auto& o : order) { const FigTri& t = tris[o.i]; ImVec2 q[3]; float nz;
          { float ox, oy, oz; view(t.nx, t.ny + midY, t.nz, ox, oy, oz); nz = oz; }
          if (nz < -0.02f) continue;   // facing away
          for (int k = 0; k < 3; k++) { float ox, oy, oz; view(t.p[k * 3], t.p[k * 3 + 1], t.p[k * 3 + 2], ox, oy, oz); q[k] = {cx + ox * sc, cyc - oy * sc}; }
          // light from the front, above, left; the sides darker like the game's
          const float lit = std::clamp(.52f + .3f * std::max(0.f, nz) + .28f * std::max(0.f, t.ny) - .08f * std::max(0.f, -t.ny) + .1f * std::max(0.f, -t.nx), 0.f, 1.15f);
          const int r = std::min(255, (int)(((t.col >> 16) & 255) * lit)), g = std::min(255, (int)(((t.col >> 8) & 255) * lit)), bl = std::min(255, (int)((t.col & 255) * lit));
          dl->AddTriangleFilled(q[0], q[1], q[2], rgb(r, g, bl)); }
        dl->PopClipRect();
      } else {   // no figure yet: a flat one in the player's colours
        const float s = u * .42f, top = a.y + u * 1.3f;
        auto R = [&](float x0, float y0, float x1, float y1, ImU32 c) { dl->AddRectFilled({cx + x0 * s, top + y0 * s}, {cx + x1 * s, top + y1 * s}, c); };
        R(-3, 0, 3, 6, rgb(0xe0, 0xb4, 0x8c)); R(-3, 0, 3, 2, rgb(0x3a, 0x24, 0x14)); R(-3, 6, 3, 13, rgb(0x2f, 0x9e, 0x9a)); R(-3, 13, 3, 19, rgb(0x2b, 0x3a, 0x6a)); } }
    // crafting 2 x 2
    const Play::Match res = p.match();
    for (int i = 0; i < 4; i++) { const ImVec2 a = cell(6 + i % 2, 1 + i / 2), b(a.x + cs, a.y + cs); const bool h = hit(a, b); bagSlot(dl, a, b, h); const Slot& s = p.grid[i];
      if (s) { icon(dl, s.m, a, b); count(b, s.n); }
      if (h) { hov = 'g'; hovI = i; if (s) prev = s.m;
        if (dragOn && std::find(dragCells.begin(), dragCells.end(), i) == dragCells.end() && (!s || s.m == dragM) && !(dragBtn == 0 && (int)dragCells.size() >= dragN0)) dragCells.push_back(i);
        if (dbl) p.gather();
        else for (int bt = 0; bt < 2; bt++) if (down[bt]) { if (p.cur && (!s || s.m == p.cur.m) && !shift) { dragOn = true; dragBtn = bt; dragCells = {i}; dragN0 = p.cur.n; dragM = p.cur.m; } else p.gridClick(i, bt == 1, shift); } } }
    for (int c : dragCells) { const ImVec2 a = cell(6 + c % 2, 1 + c / 2); dl->AddRect(a, {a.x + cs, a.y + cs}, rgb(255, 255, 255, 160), 0, 0, 2); }
    { const ImVec2 a = A(52, 5), b(a.x + 5 * u, a.y + 5 * u); const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2, r = cs * .5f; const ImU32 g = rgb(108, 190, 58);
      dl->AddRectFilled({cx - r * .25f, cy - r}, {cx + r * .25f, cy + r}, g); dl->AddRectFilled({cx - r, cy - r * .25f}, {cx + r, cy + r * .25f}, g);
      dl->AddRectFilled({cx - r * .6f, cy - r * .6f}, {cx + r * .6f, cy + r * .6f}, g); dl->AddRectFilled({cx + r, cy - r * .1f}, {cx + r * 1.25f, cy + r * .1f}, g); }
    { const ImVec2 a = A(58, 5), b(a.x + cs, a.y + cs); const bool h = hit(a, b); bagSlot(dl, a, b, h && res.o);
      if (res.o) { icon(dl, res.o, a, b); count(b, res.n); if (h) { prev = res.o; if (down[0] || down[1]) p.craftTake(shift); } } }
    // the 27 bag squares
    int cnt[BAGN]; p.inv.layout(cnt); int occ[BAGN] = {0};
    for (int i = 0; i < BAGN; i++) { const int m = p.inv.bl[i]; if (!m) continue; int w, h; Inventory::sizeOf(m, w, h); for (int j = 0; j < h; j++) for (int k = 0; k < w; k++) if (i % 9 + k < 9 && i / 9 + j < 3) occ[(i / 9 + j) * 9 + i % 9 + k] = i + 1; }
    for (int i = 0; i < BAGN; i++) { if (occ[i] && occ[i] != i + 1) continue; const int m = occ[i] ? p.inv.bl[i] : 0; int w = 1, h = 1; if (m) Inventory::sizeOf(m, w, h);
      const ImVec2 a = cell(i % 9 + 1, i / 9 + 3), b(a.x + w * cs + (w - 1) * u, a.y + h * cs + (h - 1) * u); const bool hv = hit(a, b); bagSlot(dl, a, b, hv);
      if (m) { if (w > 1 || h > 1) { const float s = std::min(b.x - a.x, b.y - a.y); const ImVec2 c((a.x + b.x) / 2, (a.y + b.y) / 2); icon(dl, m, {c.x - s / 2, c.y - s / 2}, {c.x + s / 2, c.y + s / 2}); } else icon(dl, m, a, b); count(b, cnt[i]); }
      if (hv) { if (m) { prev = m; hov = 'b'; hovM = m; hovN = cnt[i]; }
        if (dbl && p.cur) p.gather();
        else for (int bt = 0; bt < 2; bt++) if (down[bt]) { if (p.cur) p.bagDrop(bt == 1, m ? -1 : i); else if (m) p.bagClick(m, cnt[i], bt == 1, shift); } } }
  }
  // the scroll bar: a grey thumb on a dark track
  { const ImVec2 a = A(67, 2), b = A(70, 31); dl->AddRectFilled(a, b, rgb(37, 33, 36)); const float th = 10 * u, t = maxRow ? (float)row / maxRow * 19 * u : 0;
    dl->AddRectFilled({a.x, a.y + t}, {b.x, a.y + t + th}, rgb(99, 97, 102));
    if (maxRow && hit(a, b) && down[0]) { const float y = mouse.y - a.y; row = std::max(0, std::min(maxRow, row + (y < t ? -5 : y > t + th ? 5 : 0))); } }
  // the hand row inside the panel: 0 | 1..9 | −
  for (int i = 0; i < HOTN; i++) { const ImVec2 a = A(i == 9 ? 2.f : i == 10 ? 66.f : 10 + 6.f * i, 33), b(a.x + cs, a.y + cs); const bool h = hit(a, b);
    if (i == p.inv.sel) dl->AddRectFilled({a.x - u, a.y - u}, {b.x + u, b.y + u}, rgb(233, 235, 236));
    bagSlot(dl, a, b, h); const int m = p.inv.hot[i]; if (m) { icon(dl, m, a, b); if (sv) count(b, p.inv.hn[i]); }
    if (cdrag.on && cdrag.moved && h) dl->AddRect({a.x - u * .6f, a.y - u * .6f}, {b.x + u * .6f, b.y + u * .6f}, rgb(255, 255, 255), 0, 0, u * .6f);   // where the dragged block goes
    if (cdrag.on && cdrag.moved && cdrag.from == i) dl->AddRectFilled(a, b, rgb(0, 0, 0, 90));
    if (h) { if (m) prev = m; hov = 'h'; hovI = i; hotHover = i;
      if (dbl && p.cur && sv) p.gather();
      else for (int bt = 0; bt < 2; bt++) if (down[bt]) { if (sv) p.hotClick(i, bt == 1, shift);
        else if (bt == 1) { p.inv.hot[i] = 0; p.inv.hn[i] = 0; }
        else if (p.cur) { p.inv.hot[i] = p.cur.m; p.inv.hn[i] = 1; p.cur = Slot(); p.inv.sel = i; }
        else if (m) cdrag = CDrag{true, m, i, mouse, false}; else p.inv.sel = i; } } }
  // under the panel: the LED tab | the box's options | the inventory
  { for (int k = -1; k <= 9; k++) { const ImVec2 a = k < 0 ? A(2, 41) : k == 9 ? A(66, 41) : A(10 + 6.f * k, 41), b(a.x + 5 * u, a.y + 5 * u * .86f);
      const bool on = k == 9 && sv; dl->AddRectFilled({a.x, a.y - (on ? u : 0)}, b, on ? rgb(169, 173, 177) : rgb(150, 150, 150)); dl->AddRect(a, b, rgb(0, 0, 0, 70));
      if (k < 0 && hit(a, b)) { tip = "إضاءة الليد: اللون، الحركة، التشغيل والإطفاء"; if (down[0]) { ledOpen_ = !ledOpen_; if (ledOpen_ && sv) p.returnAll(); } }
      if (k < 0 && ledOpen_) dl->AddRectFilled({a.x, a.y - u}, b, rgb(169, 173, 177));
      if (k < 0) { const float cx = (a.x + b.x) / 2, cy = a.y + (b.y - a.y) * .45f; dl->AddCircleFilled({cx, cy}, cs * .19f, ledColor(0, ledOn ? .35f : 0)); dl->AddCircleFilled({cx, cy}, cs * .13f, ledColor(0, 1)); dl->AddCircleFilled({cx - cs * .03f, cy - cs * .04f}, cs * .04f, rgb(255, 220, 210)); dl->AddRectFilled({cx - cs * .07f, cy + cs * .12f}, {cx + cs * .07f, cy + cs * .2f}, rgb(130, 130, 130)); }
      if (k == 1 && sv) { const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2; dl->AddRectFilled({cx - cs * .25f, cy - cs * .13f}, {cx + cs * .25f, cy + cs * .13f}, rgb(240, 240, 240), 3); dl->AddRectFilled({cx - cs * .06f, cy - cs * .06f}, {cx + cs * .06f, cy + cs * .06f}, rgb(220, 40, 40)); }
      if (k == 8 && sv) txt(dl, cs * .4f, {(a.x + b.x) / 2, a.y + (b.y - a.y) / 2 - cs * .22f}, rgb(240, 190, 40), "1", .5f);
      if (k == 9) icon(dl, ids::CHEST, a, b); } }
  // the little LED bars in the gaps of the grid (the original's LEDPOS: row, column, side)
  if (!ledOpen_) { static const int LP[11][3] = {{1, 1, 't'}, {1, 2, 't'}, {1, 3, 't'}, {1, 8, 'l'}, {2, 3, 't'}, {2, 5, 't'}, {3, 2, 'l'}, {3, 3, 't'}, {3, 7, 't'}, {4, 8, 'r'}, {5, 3, 't'}};
    for (int i = 0; i < 11; i++) { if (sv && LP[i][0] == 2 && (LP[i][1] == 2 || LP[i][1] == 3) && LP[i][2] == 't') continue;   // under the character's picture
      const ImVec2 a = cell(LP[i][1], LP[i][0]); ImVec2 b0, b1;
      if (LP[i][2] == 't') { b0 = {a.x + u, a.y - u * .72f}; b1 = {a.x + 4 * u, a.y - u * .28f}; } else if (LP[i][2] == 'l') { b0 = {a.x - u * .72f, a.y + u}; b1 = {a.x - u * .28f, a.y + 4 * u}; } else { b0 = {a.x + cs + u * .28f, a.y + u}; b1 = {a.x + cs + u * .72f, a.y + 4 * u}; }
      ledBar(dl, b0, b1, ledColor(i * 1.3f, 1), ledColor(i * 1.3f, ledOn ? .4f : 0), ledOn ? u * .5f : 0); } }
  // the glass: the section's name, or the name and picture of what is under the pointer
  if (prev) prevM = prev; else prevM = 0;
  { const std::string nm = prevM ? MAT_NAME[prevM] : (sv ? "المخزون" : [&] { int n; const int* ms; return catOf(tab, n, ms); }());
    const float prevH = prevM ? cs * .78f : 0; txtV(dl, cs * .26f, (ga.x + gb.x) / 2, ga.y + u * .6f, (gb.y - ga.y) - prevH - u * 1.4f, rgb(255, 255, 255), nm);
    if (prevM) { const ImVec2 c((ga.x + gb.x) / 2, gb.y - u * .6f - prevH / 2); icon(dl, prevM, {c.x - prevH / 2, c.y - prevH / 2}, {c.x + prevH / 2, c.y + prevH / 2}); } }
}

// ---------------------------------------------------------------- the card screens (mccRender / renderStation): crafting table, chest, furnaces
void InvUI::card(Play& p, ImDrawList* dl, ImVec2 disp) {
  const bool sv = p.mode == Mode::Survival; const float W = 632, H = std::min(disp.y - 20, 640.f); const ImVec2 o(std::floor(disp.x / 2 - W / 2), std::floor(disp.y / 2 - H / 2));
  dl->AddRectFilled({0, 0}, disp, rgb(0, 0, 0, 90));
  dl->AddRectFilled(o, {o.x + W, o.y + H}, rgb(198, 198, 198)); dl->AddRect(o, {o.x + W, o.y + H}, rgb(0, 0, 0), 0, 0, 2);
  const char st = p.station; std::string title = st == 'c' ? "طاولة الصناعة" : st == 'f' ? "فرن المعادن" : st == 'o' ? "فرن الطبخ" : (p.chestN > 27 ? "صندوق كبير" : "صندوق");
  txt(dl, 21, {o.x + 16, o.y + 22}, rgb(51, 51, 51), title, 0);
  { const ImVec2 a(o.x + 554, o.y + 16), b(a.x + 62, a.y + 36); const bool h = hit(a, b); dl->AddRectFilled(a, b, h ? rgb(140, 140, 140) : rgb(125, 125, 125)); dl->AddRect(a, b, rgb(20, 20, 20), 0, 0, 2);
    dl->AddRect({a.x + 2, a.y + 2}, {b.x - 2, b.y - 2}, rgb(181, 181, 181), 0, 0, 1); txt(dl, 15, {(a.x + b.x) / 2, a.y + 8}, rgb(255, 255, 255), "إغلاق", .5f); if (h && down[0]) closeAsked = true; }
  const float S = 52, G = 4;
  auto slot = [&](ImVec2 a, float s, bool hv, ImU32 base = IM_COL32(139, 139, 139, 255)) { dl->AddRectFilled(a, {a.x + s, a.y + s}, hv ? IM_COL32(160, 160, 160, 255) : base); };
  auto cnt = [&](ImVec2 a, float s, int n) { if (n > 1) txt(dl, 15, {a.x + s - 3, a.y + s - 18}, rgb(255, 255, 255), num(n), 1, rgb(63, 63, 63), 1.5f); };
  float y = o.y + 66;
  if (st == 'c') {
    const Play::Match res = p.match(); const ImVec2 g0(o.x + 131, y);
    for (int i = 0; i < 9; i++) { const ImVec2 a(g0.x + (i % 3) * (S + G), g0.y + (i / 3) * (S + G)); const bool h = hit(a, {a.x + S, a.y + S}); slot(a, S, h); const Slot& s = p.grid[i];
      if (s) { icon(dl, s.m, a, {a.x + S, a.y + S}); cnt(a, S, s.n); }
      if (h) { hov = 'g'; hovI = i; if (s) tip = MAT_NAME[s.m];
        if (dragOn && std::find(dragCells.begin(), dragCells.end(), i) == dragCells.end() && (!s || s.m == dragM) && !(dragBtn == 0 && (int)dragCells.size() >= dragN0)) dragCells.push_back(i);
        if (dbl) p.gather();
        else for (int bt = 0; bt < 2; bt++) if (down[bt]) { if (p.cur && (!s || s.m == p.cur.m) && !shift) { dragOn = true; dragBtn = bt; dragCells = {i}; dragN0 = p.cur.n; dragM = p.cur.m; } else p.gridClick(i, bt == 1, shift); } } }
    for (int c : dragCells) { const ImVec2 a(g0.x + (c % 3) * (S + G), g0.y + (c / 3) * (S + G)); dl->AddRect(a, {a.x + S, a.y + S}, rgb(255, 255, 255, 200), 0, 0, 2); }
    { const float cx = o.x + 331, cy = y + 80; const ImU32 g = rgb(41, 193, 76), dk = rgb(11, 77, 28);   // the green arrow (←)
      dl->AddTriangleFilled({cx - 18, cy + 1}, {cx - 4, cy - 12}, {cx - 4, cy + 14}, dk); dl->AddRectFilled({cx - 6, cy - 4}, {cx + 18, cy + 6}, dk);
      dl->AddTriangleFilled({cx - 18, cy}, {cx - 4, cy - 13}, {cx - 4, cy + 13}, g); dl->AddRectFilled({cx - 6, cy - 5}, {cx + 18, cy + 5}, g); }
    { const ImVec2 a(o.x + 367, y + 46); const bool h = hit(a, {a.x + 72, a.y + 72}); slot(a, 72, h && res.o, IM_COL32(162, 162, 162, 255));
      if (res.o) { icon(dl, res.o, a, {a.x + 72, a.y + 72}); cnt(a, 72, res.n); if (h) { tip = MAT_NAME[res.o]; if (down[0] || down[1]) p.craftTake(shift); } } }
    { // the recipe book's button (the original's: green when open)
      const ImVec2 a(o.x + 468, y + 60), b(a.x + 44, a.y + 44); const bool h = hit(a, b);
      dl->AddRectFilled(a, b, p.bookOpen ? rgb(106, 168, 79) : h ? rgb(160, 160, 160) : rgb(139, 139, 139)); dl->AddLine(a, {b.x, a.y}, rgb(55, 55, 55), 2); dl->AddLine(a, {a.x, b.y}, rgb(55, 55, 55), 2);
      dl->AddLine({a.x, b.y}, b, rgb(255, 255, 255), 2); dl->AddLine({b.x, a.y}, b, rgb(255, 255, 255), 2);
      const float cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2;   // a closed book: brown cover, pages, a mark
      dl->AddRectFilled({cx - 12, cy - 13}, {cx + 12, cy + 13}, rgb(110, 62, 28), 2); dl->AddRectFilled({cx - 9, cy - 11}, {cx + 12, cy + 11}, rgb(150, 90, 40), 2);
      dl->AddRectFilled({cx + 8, cy - 10}, {cx + 12, cy + 10}, rgb(235, 228, 205)); dl->AddRectFilled({cx - 3, cy - 6}, {cx + 5, cy - 2}, rgb(240, 200, 80));
      if (h) { tip = "كتاب الوصفات"; if (down[0]) { p.bookOpen = !p.bookOpen; bookScroll_ = 0; } } }
    txt(dl, 15, {o.x + W / 2, y + 180}, rgb(51, 51, 51), res.o ? std::string(MAT_NAME[res.o]) + (res.n > 1 ? " ×" + num(res.n) : "") : std::string("حط المواد في المربعات بالشكل الصحيح"), .5f);
    y += 214;
  } else if (st == 'x') {
    auto it = p.chests.find(p.chestOpen); const int n = it == p.chests.end() ? 0 : (int)it->second.size(); const float x0 = o.x + 66;
    static double openAt = 0; static std::string openKey; if (openKey != p.chestOpen) { openKey = p.chestOpen; openAt = ImGui::GetTime(); } const float since = (float)(ImGui::GetTime() - openAt);
    const ImVec2 from(o.x + W / 2 - S / 2, y + ((n + 8) / 9) * (S + G) + 40);   // Immersive Interfaces: from the chest (under the squares), one after another
    for (int i = 0; i < n; i++) { ImVec2 a(x0 + (i % 9) * (S + G), y + (i / 9) * (S + G));
      if (g_modChest) { const float k = std::clamp((since - .1f - i * .012f) / .3f, 0.f, 1.f), e = 1 - (1 - k) * (1 - k) * (1 - k); if (k <= 0) continue; a = ImVec2(from.x + (a.x - from.x) * e, from.y + (a.y - from.y) * e - std::sin(e * 3.1416f) * 30); }
      const bool h = hit(a, {a.x + S, a.y + S}); slot(a, S, h); const Slot& s = it->second[i];
      if (s) { icon(dl, s.m, a, {a.x + S, a.y + S}); cnt(a, S, s.n); }
      if (h) { if (s) tip = MAT_NAME[s.m]; for (int bt = 0; bt < 2; bt++) if (down[bt]) p.chestClick(i, bt == 1, shift); } }
    if (g_modChest && since < .8f) { const float al = 1 - std::clamp((since - .5f) / .3f, 0.f, 1.f), lid = std::clamp(since / .25f, 0.f, 1.f); const int A = (int)(255 * al); const ImVec2 c(from.x + S / 2, from.y + S / 2);   // the chest, its lid opening
      dl->AddRectFilled({c.x - 40, c.y - 8}, {c.x + 40, c.y + 30}, IM_COL32(138, 90, 43, A)); dl->AddRect({c.x - 40, c.y - 8}, {c.x + 40, c.y + 30}, IM_COL32(91, 58, 26, A), 0, 0, 3);
      dl->AddQuadFilled({c.x - 40, c.y - 8}, {c.x + 40, c.y - 8}, {c.x + 40, c.y - 8 - 22 * (1 - lid) - 6 * lid}, {c.x - 40, c.y - 8 - 22 * (1 - lid) - 30 * lid}, IM_COL32(160, 108, 55, A));
      dl->AddRectFilled({c.x - 5, c.y - 6}, {c.x + 5, c.y + 6}, IM_COL32(201, 201, 201, A)); }
    y += ((n + 8) / 9) * (S + G) + 12;
  } else {   // the furnaces: the recipes you can make there (the original's list), fuel at the top
    const int k = st == 'f' ? 0 : 1; const Play::Job& j = p.jobs[k];
    std::string note = !sv ? std::string("في وضع الإبداع الصنع مجاني، والغرض يصير في يدك مباشرة") : "الوقود: " + num(p.fuelUnits()) + " (جذع=4، ألواح=2، عصا=1)" + (j.o ? std::string(" · جاري: ") + MAT_NAME[j.o] + " باقي " + num(j.left) : std::string());
    txt(dl, 14, {o.x + W - 16, o.y + 62}, rgb(70, 70, 70), note, 1);
    std::vector<int> show; for (int i = 0; i < (int)(sizeof(craft::RECIPES) / sizeof(craft::RECIPES[0])); i++) if (craft::RECIPES[i].st == st) show.push_back(i);
    std::stable_sort(show.begin(), show.end(), [&](int a, int b) { return p.canMake(a, 1) && !p.canMake(b, 1); });
    const float top = o.y + 88, bot = o.y + H - 14, RH = 58; const float total = show.size() * RH;
    if (wheel != 0 && hit({o.x, top}, {o.x + W, bot})) listScroll = std::max(0.f, std::min(std::max(0.f, total - (bot - top)), listScroll - wheel * RH * 1.5f));
    dl->PushClipRect({o.x + 4, top}, {o.x + W - 4, bot}, true);
    for (size_t q = 0; q < show.size(); q++) { const float ry = top + q * RH - listScroll; if (ry + RH < top || ry > bot) continue; const craft::Recipe& r = craft::RECIPES[show[q]]; const bool can = p.canMake(show[q], 1);
      const ImVec2 a(o.x + 14, ry + 3), b(o.x + W - 14, ry + RH - 3); dl->AddRectFilled(a, b, can ? rgb(214, 214, 214) : rgb(186, 186, 186));
      icon(dl, r.o, {b.x - 52, a.y}, {b.x, a.y + 52});
      txt(dl, 16, {b.x - 60, a.y + 5}, can ? rgb(30, 30, 30) : rgb(90, 90, 90), std::string(MAT_NAME[r.o]) + (r.n > 1 ? " ×" + num(r.n) : ""), 1);
      std::string ing; float ix = b.x - 60;
      for (int i = 0; i < r.ni; i++) { const int have = p.inv.count(r.i[i].m); const std::string s = num(have) + "/" + num(r.i[i].n) + " " + MAT_NAME[r.i[i].m]; const std::string v = pge::visualText(s); const float w = tsize(13, v).x;
        txt(dl, 13, {ix, a.y + 30}, have >= r.i[i].n || !sv ? rgb(40, 120, 40) : rgb(170, 40, 40), s, 1); ix -= w + 18; }
      const char* verb = st == 'f' ? "اصهر" : "اطبخ";
      for (int t = 0; t < 2; t++) { const int times = t ? 5 : 1; const ImVec2 ba(a.x + 6 + t * 64, a.y + 9), bb(ba.x + 58, ba.y + 34); const bool ok = p.canMake(show[q], times), h = hit(ba, bb) && hit({o.x, top}, {o.x + W, bot});
        dl->AddRectFilled(ba, bb, ok ? (h ? rgb(140, 140, 140) : rgb(125, 125, 125)) : rgb(165, 165, 165)); dl->AddRect(ba, bb, rgb(20, 20, 20), 0, 0, 2);
        txt(dl, 14, {(ba.x + bb.x) / 2, ba.y + 8}, ok ? rgb(255, 255, 255) : rgb(210, 210, 210), t ? "×5" : verb, .5f); if (h && ok && down[0]) p.make(show[q], times); } }
    dl->PopClipRect();
    return;
  }
  // the bag and the hand row (survival); creative: every item to pick up
  const float x0 = o.x + 66;
  if (sv) {
    txt(dl, 15, {o.x + W - 16, y}, rgb(51, 51, 51), "الحقيبة", 1); y += 22;
    int cn[BAGN]; p.inv.layout(cn);
    for (int i = 0; i < BAGN; i++) { const int m = p.inv.bl[i]; const ImVec2 a(x0 + (i % 9) * (S + G), y + (i / 9) * (S + G)); const bool h = hit(a, {a.x + S, a.y + S}); slot(a, S, h);
      if (m) { icon(dl, m, a, {a.x + S, a.y + S}); cnt(a, S, cn[i]); }
      if (h) { if (m) { tip = MAT_NAME[m]; hov = 'b'; hovM = m; hovN = cn[i]; }
        if (dbl && p.cur) p.gather(); else for (int bt = 0; bt < 2; bt++) if (down[bt]) { if (p.cur) p.bagDrop(bt == 1, m ? -1 : i); else if (m) p.bagClick(m, cn[i], bt == 1, shift); } } }
    y += 3 * (S + G) + 18;
    for (int i = 0; i < 9; i++) { const ImVec2 a(x0 + i * (S + G), y); const bool h = hit(a, {a.x + S, a.y + S}); slot(a, S, h); const int m = p.inv.hot[i];
      if (i == p.inv.sel) dl->AddRect({a.x - 2, a.y - 2}, {a.x + S + 2, a.y + S + 2}, rgb(255, 255, 255), 0, 0, 2);
      if (m) { icon(dl, m, a, {a.x + S, a.y + S}); cnt(a, S, p.inv.hn[i]); }
      if (h) { if (m) tip = MAT_NAME[m]; hov = 'h'; hovI = i; if (dbl && p.cur) p.gather(); else for (int bt = 0; bt < 2; bt++) if (down[bt]) p.hotClick(i, bt == 1, shift); } }
    y += S + 14;
  } else {
    txt(dl, 15, {o.x + W - 16, y}, rgb(51, 51, 51), "كل المواد (إبداع)", 1); y += 22;
    std::vector<int> all; for (int m = 1; m < NMATS && all.size() < 300; m++) { const MatInfo& M = MATS[m]; if (M.k < 0 || M.shp || M.k == 5 || !MAT_NAME[m][0]) continue; all.push_back(m); }
    const float bot = o.y + H - 50, top = y; const int rowsVis = std::max(1, (int)((bot - top) / (S + G))), rows = ((int)all.size() + 8) / 9;
    if (wheel != 0 && hit({x0, top}, {x0 + 9 * (S + G), bot})) listScroll = std::max(0.f, std::min((float)std::max(0, rows - rowsVis), listScroll - (wheel > 0 ? 1 : -1)));
    const int r0 = (int)listScroll;
    for (int r = 0; r < rowsVis; r++) for (int c = 0; c < 9; c++) { const int k = (r0 + r) * 9 + c; if (k >= (int)all.size()) break; const ImVec2 a(x0 + c * (S + G), top + r * (S + G)); const bool h = hit(a, {a.x + S, a.y + S}); slot(a, S, h);
      icon(dl, all[k], a, {a.x + S, a.y + S}); if (h) { tip = MAT_NAME[all[k]]; for (int bt = 0; bt < 2; bt++) if (down[bt]) p.listClick(all[k], bt == 1); } }
    y = bot + 6;
  }
  txt(dl, 11.5f, {o.x + W - 16, o.y + H - 36}, rgb(95, 95, 95), "يسار: تشيل/تحط · يمين: النص أو وحدة · اسحب على المربعات توزّع · دبل كلك يجمع · Shift ينقل بسرعة", 1);
  txt(dl, 11.5f, {o.x + W - 16, o.y + H - 20}, rgb(95, 95, 95), "مرّر الماوس واضغط 1-9 تبدّل مع الشريط · Q ترمي", 1);
  if (st == 'c' && p.bookOpen) {   // the recipe book: on the left of the table, every recipe for 3 x 3 (what you can make first, the rest greyed); a click lays it in the squares
    const float PW = 252, x0 = o.x - PW - 10, y0 = o.y; const ImVec2 a(x0, y0), b(x0 + PW, y0 + H);
    dl->AddRectFilled(a, b, rgb(179, 179, 179)); dl->AddRect(a, b, rgb(0, 0, 0), 0, 0, 2); dl->AddLine({a.x + 2, a.y + 2}, {b.x - 2, a.y + 2}, rgb(238, 238, 238), 2); dl->AddLine({a.x + 2, a.y + 2}, {a.x + 2, b.y - 2}, rgb(238, 238, 238), 2);
    txt(dl, 18, {x0 + PW - 14, y0 + 14}, rgb(51, 51, 51), "كتاب الوصفات", 1);
    { const ImVec2 ca(x0 + 12, y0 + 46), cb(ca.x + 18, ca.y + 18); const bool h = hit(ca, {x0 + PW - 12, cb.y}); dl->AddRectFilled(ca, cb, rgb(139, 139, 139)); if (p.bookOnlyCan) dl->AddRectFilled({ca.x + 4, ca.y + 4}, {cb.x - 4, cb.y - 4}, rgb(106, 168, 79));
      txt(dl, 14, {x0 + PW - 14, ca.y + 1}, rgb(51, 51, 51), "اللي أقدر أسويه بس", 1); if (h && down[0]) { p.bookOnlyCan = !p.bookOnlyCan; bookScroll_ = 0; } }
    std::vector<Play::BookItem> list = p.bookList(); if (p.bookOnlyCan) list.erase(std::remove_if(list.begin(), list.end(), [](const Play::BookItem& x) { return !x.can; }), list.end());
    const float BS = 42, BG = 4, top = y0 + 76, bot = y0 + H - 12; const int cols = 5; const float lx = x0 + (PW - cols * (BS + BG) + BG) / 2;
    const int rows = ((int)list.size() + cols - 1) / cols; const float maxScroll = std::max(0.f, rows * (BS + BG) - (bot - top));
    if (hit(a, b) && wheel != 0) bookScroll_ = std::clamp(bookScroll_ - wheel * (BS + BG) * 1.5f, 0.f, maxScroll); bookScroll_ = std::clamp(bookScroll_, 0.f, maxScroll);
    dl->PushClipRect({x0 + 4, top}, {x0 + PW - 4, bot}, true);
    for (size_t q = 0; q < list.size(); q++) { const Play::BookItem& it = list[q]; const ImVec2 c0(lx + (q % cols) * (BS + BG), top + (q / cols) * (BS + BG) - bookScroll_), c1(c0.x + BS, c0.y + BS);
      if (c1.y < top || c0.y > bot) continue; const bool h = hit(c0, c1) && mouse.y >= top && mouse.y < bot;
      dl->AddRectFilled(c0, c1, !it.can ? rgb(118, 118, 118) : h ? rgb(160, 160, 160) : rgb(139, 139, 139)); icon(dl, it.o, c0, c1, it.can);
      if (it.n > 1) txt(dl, 13, {c1.x - 3, c1.y - 16}, rgb(255, 255, 255), num(it.n), 1, rgb(63, 63, 63), 1.5f);
      if (!it.can) dl->AddRectFilled(c0, c1, rgb(90, 90, 90, h ? 60 : 120));   // greyed: not enough in the bag
      if (h) { tip = MAT_NAME[it.o]; if (down[0]) p.bookFill(it); } }
    dl->PopClipRect();
    if (maxScroll > 0) { const float th = (bot - top) * (bot - top) / (bot - top + maxScroll), ty = top + (bot - top - th) * (bookScroll_ / maxScroll); dl->AddRectFilled({x0 + PW - 7, ty}, {x0 + PW - 4, ty + th}, rgb(90, 90, 90), 2); }
    if (list.empty()) txt(dl, 14, {x0 + PW / 2, top + 20}, rgb(80, 80, 80), "ما فيه شي تقدر تسويه بأغراضك", .5f);
  }
}
}  // namespace blocki
