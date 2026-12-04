#pragma once
// fonts and text for the page and 2D canvases: CSS font families by weight / style, each letter from the first font that
// has it, Arabic joined and in right-to-left order (pw_text.cpp)
#include "stb_truetype.h"
#include <string>
#include <vector>
#include <memory>
struct hb_font_t;
namespace pw {
struct FontFace { std::string bytes; stbtt_fontinfo info; bool ok = false; int ascent = 0, descent = 0, lineGap = 0; float upem = 1000; std::string name; hb_font_t* hb = nullptr; bool colr = false; std::vector<uint32_t> palette; };
// colour glyphs (emoji: COLR layers): each layer a glyph and its colour; fg: the text's own colour
struct ColorLayer { int glyph; float r, g, b, a; bool fg; };
bool colorLayers(FontFace* f, int glyph, std::vector<ColorLayer>& out);
std::vector<FontFace*> fontsFor(const std::string& families, int weight, bool italic);
struct GlyphRun { FontFace* f; std::u32string s; };
// text in drawing order (left to right) cut where the font changes; logical: as typed
std::vector<GlyphRun> shapeRuns(const std::string& logical, const std::vector<FontFace*>& fonts, bool rtlBase);
float runWidth(const GlyphRun& r, float size, float letterSpacing);
// shaped text (HarfBuzz): glyphs in drawing order, x / y from the start of the text at the baseline (px), y down
struct Glyph { FontFace* f; int id; float x, y, adv; };
std::vector<Glyph> shapeText(const std::string& logical, const std::vector<FontFace*>& fonts, float size, float letterSpacing, bool rtlBase, float* width);
float textWidth(const std::string& logical, const std::vector<FontFace*>& fonts, float size, float letterSpacing, bool rtlBase);
}
