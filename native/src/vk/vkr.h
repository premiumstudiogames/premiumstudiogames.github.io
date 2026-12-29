#pragma once
// Premium Engine's Vulkan renderer (first stage): block worlds drawn with Vulkan, ray traced sun shadows and sky light on
// graphics cards with ray tracing (RTX / RX 6000+ / Arc), Dear ImGui on top. The OpenGL renderer stays for everything else.
// Frame: beginFrame() → drawWorld() → uiNewFrame() → (the game's UI) → endFrame().
#include <SDL.h>

#include <cstdint>
#include <string>

#include <imgui.h>

#include "renderer.h"

namespace pge { namespace vkr {

bool openWindow(SDL_Window*& win, const std::string& title, int width, int height, float& dpi);   // SDL + Vulkan + Dear ImGui
void closeWindow(SDL_Window*& win);
bool ready();
bool rtSupported();                 // hardware ray tracing (ray queries) on this card
std::string gpuName();
void setVsync(bool on);

// meshes in the engine's voxel vertex format (32 bytes, native/src/voxel.cpp VVert); returns the mesh's id (0 = none)
uint32_t meshUpload(uint32_t id, const void* verts, size_t nverts, const uint32_t* idx, size_t nidx, bool dynamic);
void meshFree(uint32_t id);
void setAtlas(const uint8_t* rgba, int w, int h, int tiles);
void setAtlasMaps(const uint8_t* normalRgba, const uint8_t* specRgba, int w, int h);   // the atlas' PBR maps (same layout): normal + height, roughness/metalness/cavity
ImTextureID uiTexture(const uint8_t* rgba, int w, int h, bool smooth);   // a picture for Dear ImGui (icons, logos)
void uiTextureUpdate(ImTextureID id, const uint8_t* rgba, int w, int h);
ImTextureID uiTextureAlias(ImTextureID id, bool smooth);   // the same picture with the other filtering (sharp pixels / smooth)   // new pixels for one made by uiTexture (same size); call outside the frame's drawing

struct Options { bool shadows = true, rt = true; float exposure = 1; int giRays = 1; float godRays = 1;   // giRays: bounced-light rays per pixel each frame; godRays: the sun through the air (0 off)
  float fogStart = 0, fogEnd = 0;   // the view's edge melts into the sky between these (m; 0 = off)
  bool underwater = false; float waterLevel = -1e9f;   // the camera is in the water; the sea's surface (caustics below it)
  glm::vec4 ripples[8] = {};
  glm::vec2 worldOffset{0};
  glm::vec2 lodCenter{0}; bool lodAtCenter = false;   // where the near blocks are centred (relative to the render anchor); off: the camera
  float daylight = 1, stars = 0; float deep = 0;   // deep: the blocks' pixels stand out of their faces (parallax relief, near ones)   // the day's light (1 noon .. ~0.06 night: the sky's light dims with it) and how many stars show
  float lodFadeStart = 0, lodFadeEnd = 0;   // the near blocks and the far view (vertex flag 64) trade places between these distances (m)   // where the render anchor is in the world (wrapped to a few km): clouds and waves stay put when it moves   // rings on the water: x, z, when (Frame::time), strength (0 = none)
};   // giRays: bounced-light rays per pixel each frame; godRays: the sun through the air (0 off)
bool beginFrame(int& w, int& h);    // false: nothing to draw into (minimised)
void drawWorld(const Frame& f, const Camera& cam, const Options& o);
void uiNewFrame();
void endFrame(const std::string& shotBmp = std::string());
float gpuMs();
}}  // namespace pge::vkr
