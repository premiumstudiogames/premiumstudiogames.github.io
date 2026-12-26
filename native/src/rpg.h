#pragma once
// Real Premium Generation (RPG): Premium Engine's picture booster, all on the graphics card.
//  · Temporal super resolution: the scene is drawn smaller (or at full size for its anti-aliasing) with a new sub-pixel offset
//    every frame; each frame's samples are laid on a full-size history that follows the motion vectors, so the picture comes
//    out sharper and smoother than one drawn at that size. Motion and new things are kept clean by clamping the history.
//  · Neural detail (AI): a small trained convolutional network brings back the fine detail of the full-size picture.
//  · Sharpening (contrast adaptive), dynamic resolution (keeps your frame rate), frame generation (a made-up frame between
//    two real ones from the camera's motion and the depth).
#include <string>

#include <glm/glm.hpp>

#include "renderer.h"

namespace pge {

struct RpgSettings {
  bool enabled = true;
  int mode = 2;                 // 0 Native AA (100%) · 1 Ultra Quality (77%) · 2 Quality (67%) · 3 Balanced (58%) · 4 Performance (50%) · 5 Ultra Performance (33%)
  float sharpness = 0.5f;       // 0 .. 1
  bool neural = true;           // the AI detail network
  float neuralStrength = 0.8f;  // 0 .. 1
  bool dynamicRes = false; int targetFps = 60;   // the drawing size follows the frame rate
  bool frameGen = false;        // a generated frame between every two real ones
  bool showStats = false;
};
const char* rpgModeName(int mode);    // Arabic name of a mode
float rpgModeScale(int mode);

class Rpg {
 public:
  RpgSettings s;
  // the whole frame into the window (0) or a target: the scene drawn by the renderer at the internal size, then RPG's passes
  void render(Renderer& R, const Frame& f, const Camera& cam, int w, int h);
  // frame generation: a frame made from the last real one for this camera (call between real frames); false = not possible
  bool generate(const Camera& cam, int w, int h);
  void shutdown();
  // what happened last frame (the stats overlay)
  int internalW = 0, internalH = 0, outW = 0, outH = 0; float gpuMs = 0, dynScale = 1; bool lastGenerated = false;
  bool neuralTrained() const;
  // tests / training: the picture before the AI network and sharpening (TAAU), and the final one, read back
  bool readBack(bool final, std::vector<uint8_t>& rgb, int& w, int& h);
  bool bypassNeural = false, bypassSharpen = false, readScene = false;

 private:
  bool inited_ = false; void init();
  unsigned taau_ = 0, conv_[3] = {0, 0, 0}, rcas_ = 0, warp_ = 0, copy_ = 0, vao_ = 0;
  RenderTarget rt_;                         // the scene at the internal size
  unsigned histFbo_[2] = {0, 0}, histTex_[2] = {0, 0}; int hist_ = 0; bool histOk_ = false;
  unsigned featFbo_[2] = {0, 0}, featTex_[2][2] = {{0, 0}, {0, 0}};   // the network's 8 channels (2 RGBA16F) x 2
  unsigned netFbo_ = 0, netTex_ = 0, finFbo_ = 0, finTex_ = 0;
  unsigned genDepth_ = 0;                   // the last real frame's depth at the internal size (frame generation)
  int bw_ = 0, bh_ = 0;                     // the output buffers' size
  glm::mat4 prevVP_{1}, lastVP_{1}, lastInvVP_{1}; bool prevOk_ = false; unsigned frame_ = 0;
  unsigned q_[2] = {0, 0}; int qi_ = 0; bool qBusy_[2] = {false, false}; double lastResize_ = 0; float scaleNow_ = 0;
  void ensure(int w, int h);
  void freeBuffers();
};
}  // namespace pge
