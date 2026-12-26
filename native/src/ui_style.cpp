#include "ui_style.h"
#include "canvas2d.h"
#include <imgui.h>
#include <filesystem>
#include <map>
#include <vector>
#include <imgui_impl_opengl3.h>
#include <fstream>
#include <iterator>

namespace pge {
void applyEditorStyle(float scale) {
  ImGuiStyle& s = ImGui::GetStyle(); ImGui::StyleColorsDark(&s);
  s.WindowRounding = 4; s.FrameRounding = 3; s.TabRounding = 3; s.ScrollbarRounding = 6; s.GrabRounding = 3; s.PopupRounding = 4; s.ChildRounding = 3;
  s.WindowBorderSize = 1; s.FrameBorderSize = 0; s.TabBorderSize = 0; s.WindowPadding = {8, 8}; s.FramePadding = {6, 4}; s.ItemSpacing = {6, 5}; s.IndentSpacing = 14;
  s.WindowMenuButtonPosition = ImGuiDir_None; s.DockingSeparatorSize = 3;
  ImVec4* c = s.Colors;
  auto rgb = [](int r, int g, int b, float a = 1) { return ImVec4(r / 255.f, g / 255.f, b / 255.f, a); };
  c[ImGuiCol_Text] = rgb(220, 220, 220); c[ImGuiCol_TextDisabled] = rgb(120, 120, 120);
  c[ImGuiCol_WindowBg] = rgb(36, 36, 36); c[ImGuiCol_ChildBg] = rgb(30, 30, 30); c[ImGuiCol_PopupBg] = rgb(26, 26, 26, 0.98f);
  c[ImGuiCol_Border] = rgb(14, 14, 14); c[ImGuiCol_BorderShadow] = rgb(0, 0, 0, 0);
  c[ImGuiCol_FrameBg] = rgb(15, 15, 15); c[ImGuiCol_FrameBgHovered] = rgb(24, 24, 24); c[ImGuiCol_FrameBgActive] = rgb(30, 30, 30);
  c[ImGuiCol_TitleBg] = rgb(21, 21, 21); c[ImGuiCol_TitleBgActive] = rgb(21, 21, 21); c[ImGuiCol_TitleBgCollapsed] = rgb(21, 21, 21);
  c[ImGuiCol_MenuBarBg] = rgb(21, 21, 21); c[ImGuiCol_ScrollbarBg] = rgb(26, 26, 26); c[ImGuiCol_ScrollbarGrab] = rgb(70, 70, 70);
  c[ImGuiCol_CheckMark] = rgb(0, 112, 224); c[ImGuiCol_SliderGrab] = rgb(0, 112, 224); c[ImGuiCol_SliderGrabActive] = rgb(30, 140, 250);
  c[ImGuiCol_Button] = rgb(56, 56, 56); c[ImGuiCol_ButtonHovered] = rgb(76, 76, 76); c[ImGuiCol_ButtonActive] = rgb(0, 112, 224);
  c[ImGuiCol_Header] = rgb(0, 82, 160, 0.75f); c[ImGuiCol_HeaderHovered] = rgb(60, 60, 60); c[ImGuiCol_HeaderActive] = rgb(0, 112, 224);
  c[ImGuiCol_Separator] = rgb(14, 14, 14); c[ImGuiCol_SeparatorHovered] = rgb(0, 112, 224); c[ImGuiCol_SeparatorActive] = rgb(0, 112, 224);
  c[ImGuiCol_ResizeGrip] = rgb(0, 0, 0, 0); c[ImGuiCol_ResizeGripHovered] = rgb(0, 112, 224); c[ImGuiCol_ResizeGripActive] = rgb(0, 112, 224);
  c[ImGuiCol_Tab] = rgb(21, 21, 21); c[ImGuiCol_TabHovered] = rgb(56, 56, 56); c[ImGuiCol_TabSelected] = rgb(36, 36, 36); c[ImGuiCol_TabSelectedOverline] = rgb(0, 112, 224);
  c[ImGuiCol_TabDimmed] = rgb(21, 21, 21); c[ImGuiCol_TabDimmedSelected] = rgb(36, 36, 36); c[ImGuiCol_TabDimmedSelectedOverline] = rgb(60, 60, 60);
  c[ImGuiCol_DockingPreview] = rgb(0, 112, 224, 0.6f); c[ImGuiCol_DockingEmptyBg] = rgb(16, 16, 16);
  c[ImGuiCol_TextSelectedBg] = rgb(0, 112, 224, 0.45f); c[ImGuiCol_NavHighlight] = rgb(0, 112, 224); c[ImGuiCol_ModalWindowDimBg] = rgb(0, 0, 0, 0.55f);
  c[ImGuiCol_TableHeaderBg] = rgb(26, 26, 26); c[ImGuiCol_TableRowBgAlt] = rgb(255, 255, 255, 0.03f);
  s.ScaleAllSizes(scale);
}
static std::string g_assets; static float g_scale = 1;
static std::map<std::string, ImFont*> g_fonts; static std::vector<std::pair<std::string, std::vector<std::string>>> g_pending;
void loadFonts(const std::string& assets, float scale) {
  ImGuiIO& io = ImGui::GetIO(); io.Fonts->Clear(); g_fonts.clear(); g_assets = assets; g_scale = scale;
  std::string f = assets + "/Roboto-Medium.ttf"; canvasDefaultFont(f); canvasDefaultFont(assets + "/NotoSansArabic-Medium.ttf");   // canvas text: any letter no game font has
  static const ImWchar ranges[] = {0x0020, 0x00FF, 0x2010, 0x205E, 0x2190, 0x21FF, 0x25A0, 0x25FF, 0};
  if (std::filesystem::exists(f)) {
    // Arabic letters and their joined forms come from Noto Sans Arabic, merged into each font
    std::string ar = assets + "/NotoSansArabic-Medium.ttf"; bool hasAr = std::filesystem::exists(ar);
    static const ImWchar arabic[] = {0x0600, 0x06FF, 0xFB50, 0xFBFF, 0xFE70, 0xFEFF, 0};
    auto addArabic = [&](float size) { if (!hasAr) return; ImFontConfig m; m.MergeMode = true; m.OversampleH = 2; m.GlyphOffset.y = size * 0.04f; io.Fonts->AddFontFromFileTTF(ar.c_str(), size * 1.3f, &m, arabic); };   // bigger: Arabic letters are small next to Latin ones next to Latin capitals
    ImFontConfig c; c.OversampleH = 2;
    io.Fonts->AddFontFromFileTTF(f.c_str(), 15.f * scale, &c, ranges); addArabic(15.f * scale);
    ImFontConfig b; b.OversampleH = 2; io.Fonts->AddFontFromFileTTF(f.c_str(), 72.f, &b, ranges); addArabic(72.f);   // 3D text and HUD (scaled down when drawn)
  } else { io.Fonts->AddFontDefault(); ImFontConfig b; b.SizePixels = 39; io.Fonts->AddFontDefault(&b); }
  std::string mono = assets + "/Cousine-Regular.ttf";   // code editor (monospace)
  if (std::filesystem::exists(mono)) { ImFontConfig m; m.OversampleH = 2; io.Fonts->AddFontFromFileTTF(mono.c_str(), 15.f * scale, &m, ranges); }
  else { ImFontConfig m; m.SizePixels = 13.f * scale; io.Fonts->AddFontDefault(&m); }
}
// game fonts: the first file is the font, the next ones fill in the letters it lacks (Arabic from a second font, then the engine's Noto Sans Arabic)
// a font's size like CSS (the em square), not ImGui's (ascent to descent): the factor from the file's head and hhea tables
static float emFactor(const std::string& file) {
  std::ifstream in(file, std::ios::binary); std::vector<unsigned char> d((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()); if (d.size() < 12) return 1;
  auto u16 = [&](size_t o) { return o + 2 <= d.size() ? (unsigned)(d[o] << 8 | d[o + 1]) : 0u; }; auto s16 = [&](size_t o) { return (int)(short)u16(o); };
  auto u32 = [&](size_t o) { return o + 4 <= d.size() ? (unsigned)(d[o] << 24 | d[o + 1] << 16 | d[o + 2] << 8 | d[o + 3]) : 0u; };
  unsigned n = u16(4); size_t head = 0, hhea = 0; for (unsigned i = 0; i < n; i++) { size_t r = 12 + i * 16; std::string tag(d.begin() + r, d.begin() + r + 4); if (tag == "head") head = u32(r + 8); if (tag == "hhea") hhea = u32(r + 8); }
  if (!head || !hhea) return 1; float upem = (float)u16(head + 18); int asc = s16(hhea + 4), desc = s16(hhea + 6); if (upem <= 0 || asc - desc <= 0) return 1;
  return (asc - desc) / upem; }
void (*g_rebuildFontTexture)() = nullptr;
ImFont* gameFont(const std::string& name) { auto it = g_fonts.find(name); return it == g_fonts.end() ? nullptr : it->second; }
void requestGameFont(const std::string& name, const std::vector<std::string>& files) { if (!name.empty() && !files.empty() && !g_fonts.count(name)) g_pending.push_back({name, files}); }
bool applyGameFonts() { if (g_pending.empty()) return false; ImGuiIO& io = ImGui::GetIO(); bool any = false;
  static const ImWchar ranges[] = {0x0020, 0x00FF, 0x0600, 0x06FF, 0x2010, 0x205E, 0x2190, 0x21FF, 0x25A0, 0x25FF, 0xFB50, 0xFBFF, 0xFE70, 0xFEFF, 0};
  static const ImWchar arabic[] = {0x0600, 0x06FF, 0xFB50, 0xFBFF, 0xFE70, 0xFEFF, 0};
  for (auto& [name, files] : g_pending) { if (g_fonts.count(name)) continue; ImFont* f = nullptr;
    for (size_t i = 0; i < files.size(); i++) { if (!std::filesystem::exists(files[i])) continue; ImFontConfig c; c.OversampleH = 2; c.MergeMode = f != nullptr; ImFont* r = io.Fonts->AddFontFromFileTTF(files[i].c_str(), 48.f * emFactor(files[i]), &c, ranges); if (!f) f = r; }
    if (!f) continue; std::string ar = g_assets + "/NotoSansArabic-Medium.ttf";
    if (std::filesystem::exists(ar)) { ImFontConfig m; m.MergeMode = true; m.OversampleH = 2; m.GlyphOffset.y = 48.f * 0.04f; io.Fonts->AddFontFromFileTTF(ar.c_str(), 48.f * 1.3f, &m, arabic); }
    g_fonts[name] = f; any = true; }
  g_pending.clear(); if (!any) return false;
  io.Fonts->Build(); for (auto& [nm, f] : g_fonts) f->FontSize = 48.f;   // drawn sizes are CSS sizes (the em square)
  if (g_rebuildFontTexture) g_rebuildFontTexture(); else { ImGui_ImplOpenGL3_DestroyFontsTexture(); ImGui_ImplOpenGL3_CreateFontsTexture(); } return true; }
}
