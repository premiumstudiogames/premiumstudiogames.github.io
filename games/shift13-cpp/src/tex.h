#pragma once
// The mall's surfaces, made by the program (no picture files): each one a set of PBR pictures like a scanned material —
// base colour (sRGB), ORM (ambient occlusion · roughness · metal) and a normal map worked out from its height.
#include <cstdint>
#include <string>

namespace tlr {
struct Mat {
  unsigned base = 0, orm = 0, normal = 0;   // GL textures
  float meters = 1;                         // one picture covers this many metres
  float rough = 0.6f, metal = 0;            // used when there is no picture
  bool ok() const { return base != 0; }
};
enum MatId {
  M_MARBLE, M_MARBLE_DARK, M_CEIL, M_PLASTER, M_CONCRETE, M_STEEL, M_ALU, M_WOOD, M_SHUTTER, M_TILE_SHOP, M_CARPET,
  M_RUBBER, M_STEP, M_FABRIC, M_SOIL, M_PAPER, M_COUNT
};
void texInit(int size);          // makes them all (size: 256 · 512 · 1024 by the graphics level)
const Mat& mat(int id);
unsigned texSolid(uint32_t rgba); // a 1×1 picture
unsigned texFromRGBA(const uint8_t* px, int w, int h, bool srgb, bool mips = true);
// a sign: its name drawn big on a coloured board (shops, EXIT), RGBA w × h, lit from behind
unsigned texSign(const std::string& text, uint32_t col, uint32_t bg, int w, int h);
// a shelf full of products (books, groceries, clothes)
unsigned texProducts(int kind, uint32_t seed);
}
