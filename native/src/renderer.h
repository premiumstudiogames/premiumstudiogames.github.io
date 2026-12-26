#pragma once
#include <unordered_map>
#include <vector>
#include <string>
#include <glm/glm.hpp>
#include <memory>
#include <map>
#include "mesh.h"
#include "project.h"
#include "assets.h"

namespace pge {
struct Camera { glm::mat4 view{1}, proj{1}; glm::vec3 pos{0}; bool ortho = false; bool cut = false; };   // cut: a jump (no motion blur / history from the frame before)
struct DrawItem { const GpuMesh* mesh = nullptr; glm::mat4 model{1}; glm::vec3 color{1}, emissive{0}; float metal = 0, rough = 0.6f, opacity = 1; bool castShadow = true, unlit = false, pickOnly = false; unsigned id = 0;   // pickOnly: invisible, only for clicking (editor icons)
  // textures (GL names, 0 = none): base colour (sRGB, alpha), roughness (green), metal (blue), normal, ambient occlusion (red), emissive (sRGB)
  unsigned tex[6] = {0, 0, 0, 0, 0, 0}; glm::vec2 tiling{1}; float normalScale = 1, aoStrength = 1, cutoff = -1;   // cutoff >= 0: cut out where alpha is below it
  bool vcolor = false, worldUV = false, flipGreen = false, blend = false, linear = false, decal = false, additive = false, noDepthTest = false;   // additive: adds its light (glows); noDepthTest: drawn over everything   // decal: drawn over the surface under it (no z-fighting)   // linear: color / emissive are linear light (glTF), not screen colours;   // vertex colours (models), textures laid on the world (no stretching), DirectX normal map, see-through
  const glm::mat4* bones = nullptr; int boneCount = 0;
  const std::vector<glm::mat4>* inst = nullptr; glm::vec3 instMin{0}, instMax{0}; float wind = 0;   // instances (model = their parent), their world bounds; wind: sways (grass, leaves)
  // a landscape: 4 painted layers blended by the vertex colour (their colour, picture laid on the world every `tile` m, roughness)
  // a material graph (matgraph.h): its compiled code, its numbers (uMgK, an actor can have its own), its pictures
  std::shared_ptr<const MgCompiled> mg; std::shared_ptr<const std::vector<glm::vec4>> mgK; unsigned mgTex[MG_MAX_TEX] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  // shading model (0 Default Lit, 1 Subsurface, 2 Clear Coat, 3 Cloth, 4 Two Sided Foliage) and its values; a height picture (parallax)
  int shading = 0; glm::vec3 ssColor{0}, fuzz{0}; float coat = 0, coatRough = 0.1f; unsigned heightTex = 0; float heightScale = 0;
  bool splat = false; unsigned layerTex[4] = {0, 0, 0, 0}; glm::vec3 layerCol[4] = {glm::vec3(1), glm::vec3(1), glm::vec3(1), glm::vec3(1)}; float layerTile[4] = {4, 4, 4, 4}, layerRough[4] = {0.9f, 0.9f, 0.9f, 0.9f}; };   // a skinned model: its joints (model space), model = the actor
struct LightItem { int type = 1; glm::vec3 pos{0}, dir{0, -1, 0}, color{1}; float intensity = 1, range = 10, cosOuter = 0.8f, radius = 0; bool shadows = false; glm::vec3 right{1, 0, 0}; glm::vec2 size{0.5f, 0.25f}; };   // type 3: a rect light (right: its width direction; size: half width / height)   // radius: Source Radius (m): softer, wider highlights
struct LineItem { const GpuMesh* mesh = nullptr; glm::mat4 model{1}; glm::vec4 color{1}; bool onTop = false, wire = false; unsigned id = 0; };   // wire: draw a triangle mesh as wireframe
struct ProbeItem { glm::vec3 pos{0}; float radius = 10, intensity = 1; unsigned id = 0; };   // a Sphere Reflection Capture (id: for the editor's clicks)
struct TextItem { std::string text; glm::mat4 model{1}; glm::vec3 color{1}; float size = 0.6f; unsigned id = 0; };   // camera-independent text in the XY plane, centred
enum ViewMode { VM_Lit = 0, VM_Unlit, VM_Wire, VM_Normals };
// particles of one emitter (vfx.h), ready to draw. Sprites: 16 floats each (position, size, linear colour × intensity, alpha,
// velocity, rotation, flipbook frame, 3 spare); ribbons: triangles of 9 floats a vertex (position, uv, colour, alpha)
struct VfxDraw { unsigned tex = 0; std::string texName; int cols = 1, rows = 1, mode = 0, count = 0;   // mode 0 sprite, 1 stretched along its speed, 2 flat (on the ground), 3 ribbon
  bool additive = true, lit = false, facing = true; float soft = 0.4f, camFade = 0.4f, stretch = 0.08f, dist = 0; std::vector<float> data; };
struct VoxelDraw { unsigned vao = 0; int count = 0; glm::vec3 offset{0}, mn{0}, mx{0}; bool visible = true, castShadow = true; glm::mat4 model{1}; glm::vec3 tint{1}; };   // one chunk of the block world, or a part of a model (model matrix, colour tint); world bounds; not visible = only casts shadows
struct Frame {
  std::vector<VoxelDraw> voxels, voxelWater; unsigned voxelAtlas = 0; int voxelTiles = 0;   // block world: solid chunks, liquid surfaces
  float time = 0;   // seconds (moving water)
  glm::vec3 eye{0};  // where the camera is (foliage shows near it)
  std::vector<DrawItem> draws; std::vector<LightItem> lights; std::vector<VfxDraw> vfx; std::vector<LineItem> lines; std::vector<TextItem> texts;
  WorldSettings world; bool fog = false; int viewMode = VM_Lit; bool grid = false; glm::vec3 shadowCenter{0};
  std::vector<ProbeItem> probes; size_t probeVersion = 0;
  bool giUseBake = false;   // the game: global illumination from the level (world.giBake) when it has it   // reflection captures; a new version captures them again (the editor: the level changed)
  std::vector<ModelRef> keep; std::vector<std::shared_ptr<std::vector<glm::mat4>>> bones, keepInst;   // models drawn this frame and their joints (DrawItem points into them)
};
struct RenderTarget { unsigned fbo = 0, color = 0, depth = 0, idFbo = 0, idTex = 0, idDepth = 0; int w = 0, h = 0; };

class Renderer {
public:
  bool init();
  bool profileNext = false;   // set before drawing the main view: its passes are timed for the profiler (CPU)
  bool profileGpu = false;    // ... and on the GPU too (timestamp queries cost a flush of the frame on software GPUs, so only while someone looks: the Profiler window, stat unit / gpu)
  void shutdown();
  // draw the frame into a target (0 = window) of size w×h
  void render(const Frame& f, const Camera& cam, int w, int h, const RenderTarget* rt = nullptr);
  // which actor id is under pixel (x, y) (top-left origin); 0 = none
  unsigned pick(const Frame& f, const Camera& cam, RenderTarget& rt, int x, int y);
  void resizeTarget(RenderTarget& rt, int w, int h);
  void freeTarget(RenderTarget& rt);
  const GpuMesh& wireBox() const { return wireBox_; }
  const GpuMesh& wireCapsule() const { return wireCapsule_; }
  const GpuMesh& arrow() const { return arrow_; }
  const GpuMesh& axes() const { return axes_; }
  const GpuMesh& wireCam() const { return wireCam_; }
  const GpuMesh& gridMesh() const { return grid_; }
  int drawCalls = 0, triangles = 0, particlesDrawn = 0;
  // picture quality (the console can lower it): MSAA samples (0 = off), ambient occlusion, bloom, how far sun shadows reach
  // lod: far meshes with fewer triangles; occlusion: what is hidden behind other things isn't drawn (tested on the GPU, a frame late)
  // aa: how edges are smoothed (AA_MSAA uses msaa samples; AA_TAA: temporal, from jittered frames, also smooths shimmering and noise)
  enum { AA_OFF = 0, AA_FXAA = 1, AA_MSAA = 2, AA_TAA = 3 };
  static int aaFromName(const std::string& n, int fallback);
  struct Quality { int aa = AA_MSAA; int msaa = 4; bool ssao = true, bloom = true, lod = true, occlusion = true; bool ssr = true, ssgi = true; bool softShadows = true, contactShadows = true, volumetric = true, atmoSky = true; bool localShadows = true, clouds = true; float giBudgetMs = 2.5f; int giProbes = 384, ssgiRays = 6; bool rtgi = false; float rtgiSize = 64; /* rtgi: ray traced light through the voxel scene (High; needs OpenGL 4.4); its box round the camera (m) */ float aoAmount = 0.8f, aoRadius = 0.6f, bloomAmount = 0.07f, bloomThreshold = 1.0f, shadowDistance = 160.f, lodScale = 1; } quality;
  // the physical sky's light for a sun direction: the sun's colour after the air, the sky's light on the ground (irradiance), the horizon
  struct AtmoLight { glm::vec3 sunTrans{1}, skyUp{0}, horizon{0}; };
  static AtmoLight atmoLight(glm::vec3 sunDir, float haze = 1);
  bool softwareGL() const { return softwareGL_; }   // no graphics card: the heavy light starts off
  int lodDraws = 0, occluded = 0;   // this frame: draws with fewer triangles, things not drawn because something hides them
  // global illumination (World Settings): light bounced off surfaces, from a grid of probes around the level (each sees the scene
  // around it, a few a frame; twice: the second time with the light the first time gave, two bounces). How far it has got: done / total
  int giDone() const { return giPass_ >= 2 ? giTotal() : (giPass_ * giTotal() + giNext_) / 2; } int giTotal() const { return giN_.x * giN_.y * giN_.z; }
  // the 3 graphics levels (like Unreal's Scalability): 0 Low (fast, weak computers), 1 Medium (the default), 2 High (everything at its most)
  void applyPreset(int level);
  uint64_t giUpdates() const { return giUpdates_; }   // probes worked out so far (tests: it goes on when the lights change, or always when dynamic)
  bool giFinished() const { return giTotal() > 0 && (giPass_ >= 2 || (giDyn_ && giSettled_)); }   // dynamic: once round (it never stops)
  size_t giBakedFor() const { return giVersion_; }   // the probe version (level) the light was worked out for
  void giExport(GiBake& b) const { b.mn = giMin_; b.mx = giMax_; b.n = giN_; b.data = giData_; }
  glm::vec3 giAt(const glm::vec3& p, const glm::vec3& n) const;   // the bounced light at a place facing a way (tests)
  static int lodOf(const DrawItem& it, const glm::vec3& eye, float projY, const Quality& q);
  // Real Premium Generation (rpg.h): the sub-pixel offset of this frame (pixels, 0 = none), motion vectors always, and a view's buffers
  glm::vec2 extJitter{0}; bool forceVelocity = false; float mipScale = 1;   // mipScale < 1: textures as sharp as the full-size picture (drawn smaller)
  bool viewBuffers(const RenderTarget* rt, unsigned& vel, unsigned& depth) const;
private:
  static constexpr int SHADOW_SIZE = 2048;   // one cascade; the shadow texture holds 2 x 2
  // one view's buffers (the game's window, the editor's viewport, a preview: each keeps its own, with what it saw last frame)
  struct Post { int w = 0, h = 0, samples = 0, want = -1; unsigned msFbo = 0, msColor = 0, msVel = 0, msDepth = 0, hdrFbo = 0, hdrTex = 0, velTex = 0, depthTex = 0, aoFbo[2] = {0, 0}, aoTex[2] = {0, 0};
    unsigned bloomFbo[6] = {0}, bloomTex[6] = {0}; int bloomN = 0, bw[6] = {0}, bh[6] = {0};
    // camera effects: full size work buffers, TAA history, depth of field (half size), sun shafts (half), luminance for eye adaptation, LDR for FXAA
    unsigned workFbo[2] = {0, 0}, workTex[2] = {0, 0}, histFbo[2] = {0, 0}, histTex[2] = {0, 0}, dofFbo[2] = {0, 0}, dofTex[2] = {0, 0}, shaftFbo = 0, shaftTex = 0;
    unsigned lumFbo = 0, lumTex = 0, aeFbo[2] = {0, 0}, aeTex[2] = {0, 0}, ldrFbo = 0, ldrTex = 0;
    int hist = 0, ae = 0; bool histOk = false, aeOk = false; unsigned aePbo = 0; void* aeFence = nullptr; float aeEV = 0;   // aeEV: the eyes' exposure (stops), read back a frame late
    float lastTime = -1; unsigned frame = 0; glm::mat4 prevVP{1}; glm::vec3 prevPos{0}; bool prevOk = false;
    std::unordered_map<uint64_t, glm::mat4> prevM, curM;   // where each drawn thing was last frame (motion vectors)
    // screen space reflections and bounced light: the pass before (depth, normal + roughness), last frame's picture (with smaller
    // copies for rough reflections), the reflections, the bounced light (half size: raw, over frames with its depth, smoothed)
    unsigned preFbo = 0, preDepth = 0, preNorm = 0, prevFbo = 0, prevColor = 0, ssrFbo = 0, ssrTex = 0, ssgiRawFbo = 0, ssgiRaw = 0;
    unsigned volFbo = 0, volTex = 0, volOutFbo = 0, volOut = 0;   // volumetric fog: the light in the air (half size), the picture with it
    unsigned vfxDepthFbo = 0, vfxDepth = 0;   // the scene's depth for soft particles (a copy: the scene's own is drawn into)
    unsigned ssgiHistFbo[2] = {0, 0}, ssgiHist[2] = {0, 0}, ssgiZ[2] = {0, 0}, ssgiBlurFbo[2] = {0, 0}, ssgiBlur[2] = {0, 0}; int ssgiIdx = 0; bool ssgiOk = false, prevColorOk = false;
  } post_;
  std::unordered_map<const void*, Post> views_;
  void ensureFx(Post& P, bool work, bool taa, bool dof, bool shafts, bool ae, bool ldr);
  void ensureSS(Post& P, bool ssgi);
  unsigned ssr_ = 0, ssgi_ = 0, ssgiT_ = 0, ssgiB_ = 0;
  unsigned taa_ = 0, dofPre_ = 0, dofBlur_ = 0, dofComp_ = 0, mblur_ = 0, lum_ = 0, adapt_ = 0, shaft_ = 0, fxaa_ = 0;
  unsigned vfx_ = 0, vfxRib_ = 0, vfxVao_ = 0, vfxQuad_ = 0, vfxInst_ = 0, vfxRibVao_ = 0, vfxRibVbo_ = 0;   // particles (sprites drawn as instances, ribbons as triangles)
  int vfxParticles_ = 0;
  unsigned sky_ = 0;   // the sky behind everything (world.setSky skyTop / sun / moon / stars)
  unsigned postVao_ = 0, ssao_ = 0, aoBlur_ = 0, bloomPre_ = 0, bloomDown_ = 0, bloomUp_ = 0, compose_ = 0;
  glm::mat4 casc_[4]; float split_[4] = {0, 0, 0, 0}, texel_[4] = {0, 0, 0, 0}, depthR_[4] = {1, 1, 1, 1}; int cascN_ = 0; unsigned rawSampler_ = 0, volFog_ = 0, volApply_ = 0; bool softOk_ = false; bool softwareGL_ = false;
  static constexpr float ATMO_K = 8.f;   // the physical sky's brightness for a sun of 1 (one bounce only: what more bounces would add)
  AtmoLight atmo_; glm::vec3 atmoD_{0, -2, 0}; float atmoHaze_ = -1;
  void ensurePost(int w, int h);
  void freePost();
  unsigned boneTex_ = 0; void bindBones(unsigned prog, const DrawItem& it);
  unsigned instTex_ = 0; void bindInst(unsigned prog, const DrawItem& it, float time);
  // reflection captures: a cube picture of the scene around each one (mip levels = rougher), made once (one a frame)
  struct Probe { unsigned tex = 0; bool ready = false; size_t version = 0; }; std::map<std::string, Probe> probes_; RenderTarget capRT_; unsigned capFbo_ = 0; bool capturing_ = false;
  void captureProbes(const Frame& f);
  Post capPost_;   // captures draw at their own size without remaking the screen's buffers
  // occlusion queries, kept by what is drawn (its actor, mesh, which one): hidden = the last test saw no pixel of its box
  struct Occ { unsigned q = 0; bool pending = false, hidden = false; glm::vec3 c{0}; int seen = 0; }; std::unordered_map<uint64_t, Occ> occ_; unsigned occProg_ = 0; int occFrame_ = 0;
  // global illumination: the grid, its light (6 directions a probe: +x +y +z then -x -y -z), the textures, where the baking is
  glm::vec3 giMin_{0}, giMax_{0}; glm::ivec3 giN_{0}; std::vector<glm::vec3> giData_; std::vector<uint8_t> giValid_; unsigned giTex_[2] = {0, 0};
  int giNext_ = 0, giPass_ = 0; size_t giVersion_ = (size_t)-1; bool giCapturing_ = false; bool giOn_ = false; RenderTarget giRT_;
  void bakeGI(const Frame& f); void giShadow(const Frame& f); void giUpload();
  std::vector<float> giDist_; unsigned giPack_ = 0;
  // the voxel scene for ray traced light: two (one written while the last is read), its box, the program that fills it
  unsigned vxTex_[2] = {0, 0}, vxl_ = 0, vxFbo_ = 0, vxRb_ = 0; int vxCur_ = 0; glm::vec3 vxMin_[2]{glm::vec3(1e9f), glm::vec3(1e9f)}; bool vxOk_ = false, vxReady_ = false; static constexpr int VX_RES = 128;
  bool rtgiAvailable() const { return vxOk_; }   // each probe's open distance in each of its 6 directions (how far it sees: walls stop its light leaking through)
  void farShadow(const Frame& f, const Camera& cam);   // far shadows: one big sun shadow map round the camera, past the cascades (redone when the camera or sun moves far enough)
  unsigned farTex_ = 0, farFbo_ = 0; glm::mat4 farVP_{1}; float farTexel_ = 1; bool farOk_ = false; glm::vec3 farAt_{1e9f}, farSun_{0}; uint64_t farVer_ = ~0ull; int farUnit_ = 0;
  uint64_t giLightKey_ = 0, giShadowKey_ = 0, giUpdates_ = 0; glm::vec3 giAnchor_{1e9f}; bool giBlend_ = false, giSettled_ = false, giDyn_ = false;   // the lights it was worked out with; where the grid follows the camera (dynamic)
  const void* giLoaded_ = nullptr; float giCredit_ = 0, giCost_ = 0; unsigned giShadowTex_ = 0, giShadowFbo_ = 0, giAtlasTex_ = 0, giAtlasFbo_ = 0;
  struct GiRead { unsigned pbo = 0; void* fence = nullptr; int probe = -1, pass = 0; }; GiRead giRead_[3]; glm::mat4 giCasc_{1}; float giTexel_ = 0; bool giShadowOk_ = false; int giShadowPass_ = -1;
  static std::string probeKey(const ProbeItem& p);
public:
  int probesReady() const { int n = 0; for (auto& [k, p] : probes_) n += p.ready; return n; }
private:
  // material graphs: a program per compiled code (lit, and shadows), built the first time it is drawn
  // the profiler's GPU timing: timestamps at the main view's passes, 4 frames in flight
  struct GpuSet { std::vector<unsigned> q; std::vector<std::string> names; int n = 0; uint64_t frame = 0; bool busy = false; };
  GpuSet gpuSets_[4]; int gpuCur_ = 0; bool gpuOn_ = false, gpuCpuOpen_ = false, gpuOk_ = true, gpuNow_ = false;
  void gpuMark(const char* name); void gpuCollect();
  struct MgProg { unsigned lit = 0, depth = 0; bool bad = false; std::string error; };
  std::unordered_map<size_t, MgProg> mgProgs_; int mgBudget_ = 2;
  const MgProg* mgProg(const DrawItem& it);
  void mgBind(unsigned p, const DrawItem& it, float time);
  bool mgDepth(const DrawItem& it, const glm::mat4& vp, const glm::vec3& eye, float time);
public:
  // a material graph's shader: "" = it built (or has not been drawn yet), else the driver's error
  std::string mgError(size_t key) const { auto it = mgProgs_.find(key); return it == mgProgs_.end() ? std::string() : it->second.error; }
  bool mgBuilt(size_t key) const { auto it = mgProgs_.find(key); return it != mgProgs_.end() && !it->second.bad; }
private:
  unsigned lit_ = 0, vox_ = 0, wat_ = 0, flat_ = 0, depth_ = 0, vdepth_ = 0, idp_ = 0, text_ = 0, shadowFbo_ = 0, shadowTex_ = 0, textVao_ = 0, textVbo_ = 0;
  int buildText(const TextItem& t);   // fills textVbo_, returns vertex count
  GpuMesh wireBox_, wireCapsule_, arrow_, axes_, wireCam_, grid_, grid10_;
  void shadowPass(const Frame& f, const Camera& cam, bool& has);
  // point and spot lights' shadows: an atlas of 4 x 2 tiles (1024 each); which tile each of the frame's lights starts at (-1 none)
  unsigned lshFbo_ = 0, lshTex_ = 0; int lshTile_[8] = {-1, -1, -1, -1, -1, -1, -1, -1}; glm::mat4 lshMat_[8]; bool lshOk_ = false;
  void localShadowPass(const Frame& f, const Camera& cam);
public:
  int localShadowTiles() const { int n = 0; for (int t : lshTile_) n += t >= 0; return n; }   // lights with shadows this frame (tests)
  bool localShadowsSupported() const { return lshOk_; }
private:
};
glm::mat4 actorLocal(const Actor& a);
}
