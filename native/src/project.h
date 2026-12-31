#pragma once
// Project data: levels, actors, materials and scripts. Saved as JSON (.pge.json), the same format as
// Premium Engine 0.1 (web), so projects move between the two.
#include <string>
#include <vector>
#include <map>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>
#include <memory>
#include "landscape.h"
#include "foliage.h"
#include "vfx.h"
#include "matgraph.h"

namespace pge {

// a material: colours and numbers, and pictures (files of the project, e.g. Textures/Bricks_Color.png) that it multiplies them by.
// Roughness reads the green channel, metal the blue, ambient occlusion the red: one packed ORM picture can go in all three.
struct Material { std::string name = "M_Default"; glm::vec3 color{0.784f, 0.8f, 0.83f}; float metalness = 0, roughness = 0.6f; glm::vec3 emissive{0}; float emissiveIntensity = 1, opacity = 1;
  std::string baseMap, normalMap, roughnessMap, metalMap, aoMap, emissiveMap;
  glm::vec2 tiling{1}; float normalStrength = 1, aoStrength = 1, cutoff = 0.5f;
  bool worldAligned = false, directXNormal = false, masked = false;
  // Shading Model (like Unreal's): Default Lit, Subsurface, Clear Coat, Cloth, Two Sided Foliage, and their values
  std::string shading = "Default Lit"; glm::vec3 subsurfaceColor{0.9f, 0.3f, 0.2f}, fuzzColor{0.9f, 0.9f, 0.9f}; float clearCoat = 1, clearCoatRoughness = 0.1f;
  std::string heightMap; float heightScale = 0.04f;   // a height picture (white high): Parallax Occlusion Mapping makes the surface look deep   // world aligned: the pictures are laid on the world (1 tile = 1 m / tiling), not stretched with the mesh
  bool hasMaps() const { return !baseMap.empty() || !normalMap.empty() || !roughnessMap.empty() || !metalMap.empty() || !aoMap.empty() || !emissiveMap.empty() || !heightMap.empty(); }
  int shadingId() const { return shading == "Subsurface" ? 1 : shading == "Clear Coat" ? 2 : shading == "Cloth" ? 3 : shading == "Two Sided Foliage" ? 4 : 0; }
  // a node graph (matgraph.h, like Unreal's Material Editor): its Material Output decides the surface; the values above are what an
  // output pin with no wire keeps. blend: Opaque, Masked (cut out below cutoff: Opacity Mask), Translucent (Opacity), Additive (glows)
  nlohmann::json graph; std::string blend = "Opaque"; bool unlit = false;
  bool usesGraph() const { return graph.is_object() && graph.contains("nodes"); }
  mutable std::shared_ptr<MgCompiled> mgc; mutable size_t mgHash = 0;   // what the graph compiled to (kept until it changes)
  std::shared_ptr<MgCompiled> compiled() const; };
// a script: code, or a Blueprint (its graph is kept; code = what the graph compiled to, so it runs like any script)
struct Script { std::string name, code; nlohmann::json graph; bool blueprint() const { return graph.is_object(); } };
struct LightProps { glm::vec3 color{1}; float intensity = 1, range = 12, angle = 35, sourceRadius = 0, sourceWidth = 1, sourceHeight = 0.5f; bool shadows = true; };   // source width / height: a rect light's panel (m)   // sourceRadius: the light's size (m): wider, softer highlights
struct TextProps { std::string value = "Text"; glm::vec3 color{1}; float size = 0.6f; };
struct PhysicsProps { bool simulate = false, collision = true; float mass = 1; bool replicates = false; };   // replicates: kept the same for every player of an online game (physics actors and cars always are)
// a Particle System actor (Niagara System component): which system of the project, starts by itself, its User Parameters
struct ParticleProps { std::string system = "NS_Fire"; bool autoActivate = true; VfxParams params; };
struct ProbeProps { float radius = 10, intensity = 1; };   // Sphere Reflection Capture: what it reflects, within radius m
// a car (Unreal's Wheeled Vehicle): a Static Mesh with Simulate Physics drives on 4 wheels (placed from its size, or by wheel list)
struct VehicleProps {
  bool enabled = false, enterable = true;
  float torque = 650, maxRpm = 6000, maxSteer = 35, wheelRadius = 0.4f, wheelWidth = 0.3f, travel = 0.3f, stiffness = 1.5f, axleInset = 0.18f, camDistance = 7;
  int drive = 2;                                  // 0 rear, 1 front, 2 all wheels
  std::string wheelMesh = "Cylinder", wheelMaterial = "M_Tire";   // drawn at each wheel ("" = none: the model has its own)
  bool isDefault() const { return !enabled; }
};
// breaks into pieces (Unreal's Geometry Collection / Chaos Destruction): enough damage (or a hard hit, an explosion) and the
// mesh cracks into pieces that fly and fall; they go after debrisLife seconds (0 = stay)
struct DestructibleProps { bool enabled = false; int pieces = 10; float health = 50, debrisLife = 10; bool isDefault() const { return !enabled; } };
// cloth (a flag, a curtain, a cape): a sheet of points held at its top (or corners, left edge) that falls, sways in the wind and
// rests on what it touches; it moves with its actor (attach it to a character's bone: a cape)
// Water Body (Unreal's Water Body Lake / Ocean): a box of water, its top the surface - waves (Gerstner), colour from shallow to deep, foam on the
// crests; bodies float in it (buoyancy), the player swims, the camera under it sees through the water (water.cpp)
// Spline actor (Unreal's Spline): a smooth path through its points (camera rails, roads, patrols); any actor can ride one (Follow Spline)
struct SplineProps { std::vector<glm::vec3> points{{0, 0, 0}, {4, 0, 0}, {8, 0, 4}}; bool closed = false; float width = 0; std::string material; bool collision = true; };   // width > 0: a road / path laid along it (its material, walkable)
struct FollowProps { std::string spline; float speed = 2, start = 0; bool loop = true, pingPong = false, orient = true; };
struct WaterProps { glm::vec3 shallow{0.10f, 0.48f, 0.52f}, deep{0.02f, 0.10f, 0.17f}; float waveHeight = 0.25f, waveLength = 9, waveSpeed = 1, direction = 30, choppy = 0.6f;
  float opacity = 0.82f, roughness = 0.04f, foam = 0.5f, buoyancy = 1, current = 0; bool swim = true; };
struct ClothProps { float width = 2, height = 2; int res = 16; std::string pin = "top"; float stiffness = 1, wind = 0.5f, mass = 1; std::string material; glm::vec3 windDir{1, 0, 0.3f}; };
// Physics Constraint (Unreal's): holds two actors together (or one to the world): a door's hinge, a chain, a drawer, a rope
struct JointProps {
  std::string kind = "Hinge";                     // Hinge, Fixed, BallSocket, Slider, Distance
  std::string a, b;                               // actor ids (b "" = the world)
  bool limits = true; float min = -90, max = 90;  // Hinge degrees, Slider / Distance m
  float motorSpeed = 0, motorForce = 0, friction = 0, breakForce = 0;
};

struct Actor {
  std::string id, name, type, parent;           // type: StaticMesh, Empty, PointLight, SpotLight, DirectionalLight, PlayerStart, CameraActor, TriggerBox, TextRender, ReflectionCapture
  glm::vec3 p{0}, r{0}, s{1};                   // location (m), rotation (degrees, applied Y then X then Z), scale
  bool visible = true;
  std::vector<std::string> tags;
  std::string behavior, animGraph;   // AI: the Behavior Tree it runs from the start (like an AI Controller); its animation State Machine (Animation Blueprint)
  std::string mesh = "Cube", material = "M_Default", script;   // mesh: a shape (Cube, Sphere, ...) or a model file of the project (Models/Robot.glb); material "" = the model's own
  std::string anim; bool animLoop = true; float animSpeed = 1;   // a model's animation that plays from the start
  PhysicsProps physics; LightProps light; TextProps text; ProbeProps probe; ParticleProps particles; VehicleProps vehicle; JointProps joint; DestructibleProps destructible; ClothProps cloth; WaterProps water; SplineProps spline; FollowProps follow;
  LandscapeRef land;   // a Landscape actor's heights and paint
  FoliageRef fol;      // a Foliage actor's painted copies
  bool isLight() const { return type == "PointLight" || type == "SpotLight" || type == "RectLight" || type == "DirectionalLight"; }
};

// camera effects over the whole picture (like Unreal's Post Process Volume / Unity's Volume): 0 = off; saturation / contrast / bloom 1 = as is.
// Every number: X(member, name in files and scripts, default, lowest, highest)
#define PGE_POST_FLOATS(X) \
  X(vignette, "vignette", 0, 0, 1) X(grain, "grain", 0, 0, 1) X(chromatic, "chromatic", 0, 0, 1) X(scanlines, "scanlines", 0, 0, 1) X(vhs, "vhs", 0, 0, 1) \
  X(saturation, "saturation", 1, 0, 3) X(contrast, "contrast", 1, 0, 3) X(temperature, "temperature", 0, -1, 1) X(bloom, "bloom", 1, 0, 10) \
  X(autoExposure, "autoExposure", 0, 0, 1) X(exposureComp, "exposureCompensation", 0, -8, 8) X(adaptSpeed, "adaptSpeed", 1.5f, 0.05f, 20) \
  X(exposureMin, "exposureMin", -4, -16, 16) X(exposureMax, "exposureMax", 4, -16, 16) \
  X(dof, "depthOfField", 0, 0, 1) X(focusDistance, "focusDistance", 10, 0.05f, 100000) X(focusRange, "focusRange", 2, 0, 10000) \
  X(motionBlur, "motionBlur", 0, 0, 1) X(sunShafts, "sunShafts", 0, 0, 4) X(lensFlare, "lensFlare", 0, 0, 4) X(sharpen, "sharpen", 0, 0, 1) \
  X(tonemapper, "tonemapper", 0, 0, 3) X(lutAmount, "lutAmount", 1, 0, 1) X(lensDistortion, "lensDistortion", 0, -1, 1)
// vectors: X(member, name, default)
#define PGE_POST_VECS(X) X(tint, "tint", glm::vec3(1)) X(lift, "lift", glm::vec3(0)) X(gammaC, "gamma", glm::vec3(1)) X(gain, "gain", glm::vec3(1))
struct PostProcess {
#define PGE_PF(m, k, d, lo, hi) float m = d;
#define PGE_PV(m, k, d) glm::vec3 m = d;
  PGE_POST_FLOATS(PGE_PF) PGE_POST_VECS(PGE_PV)
#undef PGE_PF
#undef PGE_PV
  // tonemapper: 0 ACES (as three.js), 1 AgX, 2 Khronos PBR Neutral, 3 none; autoExposure 0 / 1 (eye adaptation; exposure in EV stops:
  // compensation, the range it may go to); depthOfField: how blurred (0 off) away from focusDistance (m) +- focusRange / 2; motionBlur: shutter (0 off)
  std::string lut;   // a colour lookup table of the project (Textures/Grade.png: 256 x 16 or 1024 x 32, like Unity / Unreal), lutAmount of it
  bool isDefault() const { PostProcess d; bool same = lut == d.lut;
#define PGE_PF(m, k, dv, lo, hi) same = same && m == d.m;
#define PGE_PV(m, k, dv) same = same && m == d.m;
    PGE_POST_FLOATS(PGE_PF) PGE_POST_VECS(PGE_PV)
#undef PGE_PF
#undef PGE_PV
    return same; }
  void clampAll() {
#define PGE_PF(m, k, dv, lo, hi) m = m < lo ? lo : m > hi ? hi : m;
    PGE_POST_FLOATS(PGE_PF)
#undef PGE_PF
  }
};
// the characters that walk with AI Move To: their size, the highest step, the steepest slope; how fine the grid is (m)
struct NavSettings { float radius = 0.35f, height = 1.8f, step = 0.45f, maxSlope = 45, cell = 0.5f;
  bool isDefault() const { return radius == 0.35f && height == 1.8f && step == 0.45f && maxSlope == 45 && cell == 0.5f; } };
// global illumination worked out by the editor and kept with the level (the game starts with it, nothing to work out)
struct GiBake { glm::vec3 mn{0}, mx{0}; glm::ivec3 n{0}; std::vector<glm::vec3> data; uint64_t hash = 0; bool valid() const { return n.x >= 2 && n.y >= 2 && n.z >= 2 && data.size() == (size_t)n.x * n.y * n.z * 6; } };
struct WorldSettings {
  std::string gameMode = "FirstPerson";
  glm::vec3 sky{0.56f, 0.72f, 0.88f}, skyLight{0.87f, 0.92f, 1.0f}, groundLight{0.23f, 0.25f, 0.29f}, fogColor{0.56f, 0.72f, 0.88f};
  float ambient = 0.8f, exposure = 1, gravity = -9.81f, killZ = -30, fogDensity = 0.01f, fov = 75;
  bool fog = false; PostProcess post; NavSettings nav;
  bool gi = false; float giIntensity = 1;   // global illumination: light bounced off the level (like Lumen), how strong
  bool giDynamic = false;   // ... worked out again all the time (a moving sun, day and night, lights that change, doors that open) and following the camera
  // the physical sky (like Unreal's Sky Atmosphere): the sky drawn from the sun's direction, the sun's colour after the air and the
  // sky's light on the scene follow it (sunrise, noon, sunset, night); haze: how much dust / mist in the air (the glow round the sun)
  bool atmosphere = false; float haze = 1;
  // volumetric fog: light in the air (shafts through trees and windows), how thick near the ground, how fast it thins with height (m),
  // the height where it starts thinning, how much it glows towards the sun (0 even .. 0.95), how far it reaches (m)
  float volFog = 0, volFogHeight = 25, volFogBase = 0, volFogScatter = 0.7f, volFogDistance = 200;
  // volumetric clouds (like Unreal's Volumetric Clouds): how much of the sky they cover (0 = none), where their layer starts and how thick
  // it is (m), how fast the wind moves them (m/s), how dark their shadows are on the ground (0 .. 1)
  float clouds = 0, cloudHeight = 1500, cloudThickness = 900, cloudSpeed = 12, cloudShadows = 0.75f;
  // the exponential fog thins with height like Unreal's Exponential Height Fog (0 = even everywhere), from fogBase up; looking
  // towards the sun it glows in the sun's colour (Directional Inscattering, 0 .. 1)
  float fogHeightFalloff = 0, fogBase = 0, fogSunScatter = 0;
  float fogEdgeStart = 0, fogEdgeEnd = 0;
  float lodFadeStart = 0, lodFadeEnd = 0; bool lodAtCenter = false; float lodCX = 0, lodCZ = 0;   // the near blocks' centre (relative to the anchor); off: the eye
  float worldOffX = 0, worldOffZ = 0;   // a game drawing relative to a moving anchor: where it is (wrapped), so patterns stay on the world   // a game's far view (vertex flag 64) and its near blocks trade places between these distances (m) by a fine dither: no seam where the detail changes   // the end of what can be seen (a game's view distance): the fog thickens to full between these (m), so the world's edge never shows (0 = off)
  float shadowSoftness = 1;   // how big the sun looks to the shadows: wider soft edges the farther a shadow falls (0 sharp)
  bool ssr = false; float ssrIntensity = 1, ssrMaxRoughness = 0.6f;   // screen space reflections (like Unreal): floors, water, metal mirror what is on screen
  float ssgi = 0;   // screen space global illumination: light bounced from what is on screen, moving things too (0 = off, 1 = full)
  std::shared_ptr<GiBake> giBake;           // its light, worked out in the editor
  std::string playerModel;   // Third Person: the player's character ("" = the engine's mannequin, "Capsule", or a model of the project)
  // a sky drawn behind everything (scripts, world.setSky): colour at the top (sky is the horizon), the sun's disc and glow,
  // the moon, stars. Not saved with the level; skyTop.x < 0 = a flat sky of the sky colour (as before)
  glm::vec3 skyTop{-1, -1, -1}, sunDisc{0}, sunDiscDir{0, 1, 0}; float sunSize = 0.035f, moon = 0, stars = 0;
};

glm::vec3 vecOrColor(const nlohmann::json& j, const char* k, glm::vec3 d);   // "#rrggbb" or [r, g, b]
struct Level { std::vector<Actor> actors; WorldSettings world; };

struct Project {
  std::string id, name = "MyProject", templ = "Blank", description, startLevel = "Main", engine;
  std::string antiAliasing = "msaa";   // the game's smoothing of edges: off, fxaa, msaa, taa (Project Settings > Rendering)
  std::vector<std::pair<std::string, Level>> levels;   // keeps order
  std::map<std::string, Material> materials;
  std::map<std::string, Script> scripts;
  std::map<std::string, VfxSystem> vfx;   // particle systems (VFX/NS_Fire ...), made in the VFX Editor
  // kept as JSON, read by director.h: Level Sequences (Sequencer: cinematics), Behavior Trees (AI), animation State Machines, Data Tables
  std::map<std::string, nlohmann::json> sequences, behaviors, animGraphs, tables, dialogues, quests, widgets;   // widgets: Widget Blueprints (the Widget Designer)
  std::string path;   // where it's saved on disk
  double created = 0, updated = 0;

  Level* level(const std::string& n) { for (auto& l : levels) if (l.first == n) return &l.second; return nullptr; }
  const Level* level(const std::string& n) const { for (auto& l : levels) if (l.first == n) return &l.second; return nullptr; }
};

extern const char* MESHES[];
extern const int MESH_COUNT;
extern const char* ACTOR_TYPES[];
extern const int ACTOR_TYPE_COUNT;
const char* actorTypeLabel(const std::string& type);
const char* actorTypeIcon(const std::string& type);

std::string newId(const char* prefix);
Actor newActor(const std::string& type, const std::string& name = "");
Project makeTemplate(const std::string& kind, const std::string& name);
extern const char* SCRIPT_TEMPLATE;

std::string toJson(const Project& p, int indent = 1);
bool fromJson(const std::string& text, Project& out, std::string* err = nullptr);
bool saveProjectFile(Project& p, const std::string& file, std::string* err = nullptr);
bool loadProjectFile(const std::string& file, Project& out, std::string* err = nullptr);
// team projects: the same project kept as many small files (Content/Levels/<level>/Actors/<id>.json, one per actor, and one per
// material, script and effect) so people working together rarely touch the same file. The .pge.json then says "split": true;
// loadProjectFile reads both kinds. Only files whose contents changed are written; removed things' files are deleted.
bool saveProjectSplit(Project& p, const std::string& file, std::string* err = nullptr);
bool isSplitProject(const std::string& file);
// one actor as JSON and back (live editing sends changed actors to the others in the session)
std::string actorToJson(const Actor& a);
bool actorFromJson(const std::string& text, Actor& out);
std::string levelToJson(const Level& l, bool withBake = true);   // withBake false: what the level is, not its worked out light
bool levelFromJson(const std::string& text, Level& out);

// folders
std::string documentsDir();              // ~/Documents/PremiumEngine
void setDocumentsDir(const std::string& dir);   // the console version keeps its projects, builds, saves and settings in the console's own storage
std::string projectsDir();
std::string buildsDir();
std::string exeDir();
std::string sanitizeName(const std::string& s);
std::string colorHex(const glm::vec3& c);
glm::vec3 hexColor(const std::string& s, glm::vec3 fallback = glm::vec3(1));
double nowMs();
}
