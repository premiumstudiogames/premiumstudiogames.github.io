#pragma once
// HTML5 canvas 2D for game scripts (see canvas2d.cpp)
#include <string>
#include <vector>
#include <cstdint>
#include <glm/glm.hpp>
#include <quickjs.h>
namespace pge {
void canvasBind(JSContext* c, JSValue natives, std::string (*asset)(JSContext*, const std::string&));   // __n.cv* functions
int canvasNew(int w, int h);
void canvasFree(int id);
void canvasClearAll();                                    // a new game
unsigned canvasTexture(int id);                           // its GL texture (uploaded when it changed)
void canvasTextureMode(int id, bool nearest, bool repeat);
glm::ivec2 canvasSize(int id);
const std::vector<uint8_t>& canvasPixels(int id, int* w, int* h);
void canvasAddFont(const std::string& family, int weight, const std::string& path);
void canvasDefaultFont(const std::string& path);
extern const char* CANVAS_JS;                             // document.createElement('canvas'), Image, CanvasRenderingContext2D
}
