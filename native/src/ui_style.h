#pragma once
#include <string>
#include <vector>
// Look of the editor (dark, Unreal-like) and fonts. Font 0 = UI, font 1 = big (3D text, HUD), font 2 = monospace-ish for code.
struct ImFont;
namespace pge {
void applyEditorStyle(float scale = 1.0f);
void loadFonts(const std::string& assetsDir, float scale = 1.0f);
// a game's own fonts (ui.loadFont): asked for while playing, added to the font atlas between frames (applyGameFonts, in beginFrame)
ImFont* gameFont(const std::string& name);
void requestGameFont(const std::string& name, const std::vector<std::string>& files);
bool applyGameFonts();
extern void (*g_rebuildFontTexture)();   // another graphics API (Vulkan) remakes Dear ImGui's font picture its own way
}
