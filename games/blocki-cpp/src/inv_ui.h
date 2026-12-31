#pragma once
// BLOCK I (C++): the screens drawn like the original's: the hand row at the bottom, the bag (E: the 2 x 2 crafting, armour,
// the 27 squares, the hand row; creative: every block by category), the crafting table (3 x 3), the chest, the furnaces.
// Minecraft clicks: left takes / puts, right half or one, Shift moves fast, double click gathers, sweep to share out,
// 1-9 over a square swaps it with the hand row, Q throws.
#include <functional>
#include <string>
#include <vector>

#include <imgui.h>

#include "play.h"

namespace blocki {
inline bool g_modChest = false;   // Immersive Interfaces (a marketplace mod): the chest's squares come out of it

class InvUI {
 public:
  // your character in the bag, as in the game (its parts and clothes): the triangles of the figure turned to yaw / pitch
  struct FigTri { float p[9]; uint32_t col; float nx, ny, nz; };
  std::function<void(float yaw, float pitch, std::vector<FigTri>& out)> figure;
  uint64_t icons = 0;                  // the original's 32 px atlas (data/atlas.png): item pictures and block faces
  void hud(Play& p, ImDrawList* dl, ImVec2 disp);        // the hand row (always)
  void screen(Play& p, ImDrawList* dl, ImVec2 disp);     // the open station's screen (p.station != 0)
  bool closeAsked = false;
  int ledC = 0xb3302c, ledMode = 0, ledB = 100; bool ledOn = true, ledDirty = false;   // the bag's LED lights (settings: main copies them in and saves them when ledDirty)
  void icon(ImDrawList* dl, int m, ImVec2 a, ImVec2 b, bool shadow = true) const;
  float k_ = 1;                        // the card screens' scale (big screens)             // the screen's own close button was pressed

 private:
  // the creative bag
  int tab = 0, tabPage = 0, row = 0;
  // input for this frame
  ImVec2 mouse{0, 0}; bool down[2] = {false, false}, dbl = false, shift = false, ctrl = false, up[2] = {false, false};
  float wheel = 0;
  // creative (the original's startDrag / endDrag): press on a block or a hand square and drag it. Over a hand square it goes there
  // (from another square: they swap); a hand square's block let go anywhere else is gone; a tap puts a block in the row / picks a square
  struct CDrag { bool on = false; int m = 0, from = -1; ImVec2 at{0, 0}; bool moved = false; } cdrag;
  int hotHover = -1;                   // the hand square under the pointer this frame (-1: none)
  bool overPanel = false;              // the pointer is over the bag's panel (not outside it)
  // survival (Minecraft clicks): a stack picked up by a press and let go somewhere else is put there, as if clicked there
  bool pickedByPress = false; int pickBtn = 0; ImVec2 pickAt{0, 0}; int synth = -1;
  // the sweep over crafting squares with a held stack
  bool dragOn = false; int dragBtn = 0; std::vector<int> dragCells; int dragN0 = 0, dragM = 0;
  // what the pointer is over (for 1-9 and Q): 'b' bag cell (m), 'h' hand square (i), 'g' grid
  char hov = 0; int hovI = -1, hovM = 0, hovN = 0;
  int prevM = 0;                       // the picture in the bag's glass
  float listScroll = 0, figYaw_ = 0, figPit_ = 0, bookScroll_ = 0; bool ledOpen_ = false;
  ImU32 ledColor(float k, float alpha) const;   // the LED's colour now for a bar k (its place: waves and blinks go along)
  std::string tip;                     // a name under the pointer (card screens)

  bool hit(ImVec2 a, ImVec2 b) const { return mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y; }
  void bag(Play& p, ImDrawList* dl, ImVec2 disp);
  void card(Play& p, ImDrawList* dl, ImVec2 disp);
  void keys(Play& p);
  void hudImpl(Play& p, ImDrawList* dl, ImVec2 disp);
  void screenImpl(Play& p, ImDrawList* dl, ImVec2 disp);
};
}  // namespace blocki
