#include "project.h"
#include "director.h"
#include <algorithm>
#include <set>
#include "blueprint.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <random>
#include <chrono>
#include <filesystem>
#include <cstdlib>
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace pge {

const char* MESHES[] = {"Cube", "Sphere", "Cylinder", "Cone", "Plane", "Capsule", "Torus", "Wedge"};
const int MESH_COUNT = 8;
const char* ACTOR_TYPES[] = {"Empty", "PlayerStart", "TriggerBox", "CameraActor", "TextRender", "DirectionalLight", "PointLight", "SpotLight", "RectLight", "StaticMesh", "ReflectionCapture", "Landscape", "PhysicsConstraint", "Foliage", "Cloth", "ParticleSystem", "WaterBody", "Spline"};
const int ACTOR_TYPE_COUNT = 18;

const char* actorTypeLabel(const std::string& t) {
  if (t == "StaticMesh") return "Static Mesh"; if (t == "Empty") return "Empty Actor"; if (t == "PointLight") return "Point Light"; if (t == "SpotLight") return "Spot Light"; if (t == "RectLight") return "Rect Light";
  if (t == "DirectionalLight") return "Directional Light"; if (t == "PlayerStart") return "Player Start"; if (t == "CameraActor") return "Camera Actor"; if (t == "TriggerBox") return "Trigger Box";
  if (t == "TextRender") return "Text Render"; if (t == "ReflectionCapture") return "Sphere Reflection Capture"; if (t == "Landscape") return "Landscape"; if (t == "PhysicsConstraint") return "Physics Constraint"; if (t == "Foliage") return "Foliage"; if (t == "Cloth") return "Cloth"; if (t == "ParticleSystem") return "Particle System"; if (t == "WaterBody") return "Water Body"; if (t == "Spline") return "Spline"; return "Actor";
}
const char* actorTypeIcon(const std::string& t) {
  if (t == "StaticMesh") return "[M]"; if (t == "PointLight" || t == "SpotLight" || t == "RectLight" || t == "DirectionalLight") return "[L]"; if (t == "PlayerStart") return "[P]";
  if (t == "CameraActor") return "[C]"; if (t == "TriggerBox") return "[T]"; if (t == "TextRender") return "[A]"; if (t == "ReflectionCapture") return "[R]"; if (t == "Landscape") return "[G]"; if (t == "PhysicsConstraint") return "[J]"; if (t == "Foliage") return "[F]"; if (t == "Cloth") return "[C]"; if (t == "ParticleSystem") return "[V]"; if (t == "WaterBody") return "[W]"; if (t == "Spline") return "[S]"; return "[ ]";
}

double nowMs() { return (double)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count(); }
std::string newId(const char* prefix) {
  static std::mt19937_64 rng{std::random_device{}() ^ (uint64_t)nowMs()};
  static const char* A = "abcdefghijklmnopqrstuvwxyz0123456789"; std::string s = prefix; for (int i = 0; i < 8; i++) s += A[rng() % 36]; return s;
}
std::string colorHex(const glm::vec3& c) {
  char b[8]; auto q = [](float v) { int i = (int)std::lround(glm::clamp(v, 0.f, 1.f) * 255); return i; };
  std::snprintf(b, sizeof b, "#%02x%02x%02x", q(c.r), q(c.g), q(c.b)); return b;
}
glm::vec3 hexColor(const std::string& s, glm::vec3 fb) {
  if (s.size() < 7 || s[0] != '#') return fb; unsigned v = 0; if (std::sscanf(s.c_str() + 1, "%06x", &v) != 1) return fb;
  return {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f};
}
std::string sanitizeName(const std::string& s) {
  // letters of any language stay (UTF-8 bytes >= 0x80), ASCII symbols and spaces become '_'
  std::string o; for (char c : s) { unsigned char u = (unsigned char)c; o += (u >= 0x80 || std::isalnum(u) || c == '_' || c == '-') ? c : '_'; }
  if (o.size() > 40) { size_t n = 40; while (n > 0 && ((unsigned char)o[n] & 0xC0) == 0x80) n--; o = o.substr(0, n); }   // never cut a letter in half
  if (o.empty()) o = "MyProject"; return o;
}

Actor newActor(const std::string& type, const std::string& name) {
  Actor a; a.id = newId("a"); a.type = type; a.name = name.empty() ? type : name;
  auto lp = [](glm::vec3 c, float in, float rg, float ang) { LightProps l; l.color = c; l.intensity = in; l.range = rg; l.angle = ang; l.shadows = true; return l; };   // (by name: new fields can't shift)
  if (type == "PointLight") a.light = lp(hexColor("#ffd9a0"), 30, 12, 35);
  if (type == "SpotLight") a.light = lp(glm::vec3(1), 60, 20, 35);
  if (type == "RectLight") { a.light = LightProps(); a.light.intensity = 40; a.light.range = 14; }
  if (type == "DirectionalLight") a.light = lp(hexColor("#fff4e0"), 2.2f, 0, 0);
  if (type == "TriggerBox") a.s = glm::vec3(2);
  if (type == "WaterBody") a.s = glm::vec3(24, 4, 24);   // the surface is its top
  if (type == "Landscape") a.land = std::make_shared<Landscape>();
  if (type == "Foliage") { a.fol = std::make_shared<Foliage>(); a.fol->types.push_back(FoliageType()); a.fol->types[0].mesh = "Cone"; a.fol->types[0].density = 1; a.fol->types[0].scaleMin = 0.25f; a.fol->types[0].scaleMax = 0.5f; a.fol->types[0].wind = 0.6f; }
  return a;
}

const char* SCRIPT_TEMPLATE = R"(// Runs once when the game starts.
function onStart() {
  log('Hello from ' + self.name);
}

// Runs every frame. dt = seconds since the last frame.
function onUpdate(dt) {
  self.rotation.y += dt;            // spin slowly
}

// Runs when the player walks into this actor (Trigger Boxes and meshes).
function onOverlap(other) {
  // world.message('You found ' + self.name + '!');
}
)";
static const char* SC_ROTATOR = R"(// Spins this actor. Change speed in degrees per second.
const speed = 90;

function onUpdate(dt) {
  self.rotation.y += speed * dt * Math.PI / 180;
}
)";
static const char* SC_PICKUP = R"(// A coin: spins, bobs, and adds to the score when the player touches it.
let baseY = 0;

function onStart() {
  baseY = self.position.y;
  world.vars.score = world.vars.score || 0;
  world.vars.total = (world.vars.total || 0) + 1;
  world.hud('score', 'Coins: ' + world.vars.score + ' / ' + world.vars.total);
}

function onUpdate(dt) {
  self.rotation.y += 2 * dt;
  self.position.y = baseY + Math.sin(world.time * 3) * 0.15;
}

function onOverlap(other) {
  world.vars.score++;
  story.add('coins');   // quests and dialogues can count them
  world.hud('score', 'Coins: ' + world.vars.score + ' / ' + world.vars.total);
  if (world.vars.score === world.vars.total) world.message('All coins collected!');
  self.destroy();
}
)";
static const char* SC_GUARD = R"(// The guard: press E near him to talk (his Dialogue). He patrols with his Behavior Tree and turns to you when you're close.
function onUpdate(dt) {
  const near = self.distanceTo(world.player) < 3.2;
  world.hud('talk', near && !dialogue.isPlaying() ? 'E: talk' : '');
  if (near && input.pressed('KeyE') && !dialogue.isPlaying()) dialogue.play(story.get('gate_open') ? 'DLG_GuardAfter' : 'DLG_Guard');
}
)";
static const char* SC_STORY = R"(// The story's events: the guard's dialogue opens the gate (a Level Sequence moves it up), the quest's end thanks you.
function onStart() {
  dialogue.on('OpenGate', () => { story.set('gate_open', 1); sequence.play('LS_Gate'); });
  quest.onComplete('Q_Gate', () => world.message('Well done! The way is open.', 3));
  ui.widget('WBP_HUD');   // the gold counter: Window > Widget Designer; its text is bound to the story's coins
}
)";
static const char* SC_GOAL = R"(// Shows a message when the player reaches this trigger.
function onOverlap(other) {
  world.message('Goal reached in ' + world.time.toFixed(1) + 's');
}
)";
static const char* SC_LAUNCH = R"(// A jump pad: throws the player up when they step on it.
function onOverlap(other) {
  if (other.isPlayer) other.launch(0, 11, 0);
}
)";

static const char* SC_BLOCKS = R"(// A BLOCKFALL-style block world. The ground is made in 16 m chunks on background threads:
// 20 cm blocks near the surface (the near layer), 1 m blocks deeper down and in the mountains.
// Left click: break.  Right click: place.  1 - 5: block size 20 cm - 1 m.  Q / E: change block.
const BLOCKS = [
  [1, 'Grass', ['#62a544', '#6f8f3e', '#7a5a3a']],
  [2, 'Dirt', '#7a5a3a'],
  [3, 'Stone', '#8b9097'],
  [4, 'Sand', '#dcca92'],
  [5, 'Planks', '#b88a55'],
  [6, 'Brick', '#a8513f'],
  [7, 'Snow', '#f2f5f8'],
];
let size = 0.2, pick = 5, spawned = false;

function onStart() {
  voxels.create({ bottom: -32, top: 64, nearLayer: [-6, 14], viewDistance: 6, seed: 2026 });
  for (const [id, name, color] of BLOCKS) voxels.defineBlock(id, { name, color });
  // runs on background threads, once per chunk: (chunk, noise, params)
  voxels.setGenerator(function (chunk, noise) {
    for (let x = 0; x < 16; x++) for (let z = 0; z < 16; z++) {
      const wx = chunk.x + x, wz = chunk.z + z;
      const mountain = Math.max(0, noise.fbm(wx * 0.004, wz * 0.004, 3)) * 40;
      const h = noise.fbm(wx * 0.02, wz * 0.02, 4) * 6 + 3 + mountain;
      const top = Math.floor(h);
      chunk.column(x, z, -32, top - 3, 3);
      chunk.column(x, z, top - 3, top - 1, mountain > 12 ? 3 : 2);
      chunk.column(x, z, top - 1, top, h > 26 ? 7 : h < 0.5 ? 4 : 1);
      // the rest of the metre in 20 cm steps: smooth hills
      const rest = Math.floor((h - top) * 5);
      for (let k = 0; k < rest; k++) for (let a = 0; a < 5; a++) for (let c = 0; c < 5; c++)
        chunk.set(x + a / 5, top + k / 5, z + c / 5, h > 26 ? 7 : h < 0.5 ? 4 : 1, 0.2);
      if (noise.hash(wx, 7, wz) < 0.012) chunk.set(x, top + rest / 5, z, 3, 0.6);   // rocks
    }
  });
  world.hud('help', 'Left click: break   Right click: place   1-5: size   Q / E: block');
}

function onUpdate(dt) {
  if (!spawned && voxels.ready(0, 0, 0)) {   // put the player on the ground once it is built
    world.player.teleport(0.5, voxels.topY(0.5, 0.5) + 1.2, 0.5); spawned = true;
  }
  for (let i = 1; i <= 5; i++) if (input.pressed(String(i))) size = i / 5;
  if (input.pressed('e')) pick = pick % BLOCKS.length + 1;
  if (input.pressed('q')) pick = (pick + BLOCKS.length - 2) % BLOCKS.length + 1;
  const cam = world.camera, hit = voxels.raycast(cam.position, cam.forward, 7);
  if (hit && input.pressed('MouseLeft')) voxels.removeBlock(hit.point.clone().addScaledVector(hit.normal, -0.05));
  if (hit && input.pressed('MouseRight')) {
    const p = hit.placePosition(size);
    if (!voxels.setBlock(p, pick, size)) world.message(voxels.lastError, 1.5);
  }
  world.hud('block', BLOCKS[pick - 1][1] + '  ' + Math.round(size * 100) + ' cm' + (hit ? '   looking at: ' + BLOCKS[hit.id - 1][1] : ''));
}
)";

static Material mat(const char* n, const char* c, float m, float r, const char* e = "#000000", float op = 1) { Material x; x.name = n; x.color = hexColor(c); x.metalness = m; x.roughness = r; x.emissive = hexColor(e, glm::vec3(0)); x.opacity = op; return x; }
static Actor mesh(const char* name, const char* m, glm::vec3 p, glm::vec3 s, const char* material, glm::vec3 r = glm::vec3(0)) { Actor a = newActor("StaticMesh", name); a.mesh = m; a.p = p; a.s = s; a.material = material; a.r = r; return a; }

Project makeTemplate(const std::string& kind, const std::string& name) {
  Project P; P.id = newId("p"); P.name = name.empty() ? "MyProject" : name; P.templ = kind; P.engine = PGE_VERSION; P.created = P.updated = nowMs();
  P.materials["M_Default"] = Material();
  P.materials["M_Floor"] = mat("M_Floor", "#5d6168", 0, 0.92f); P.materials["M_Wall"] = mat("M_Wall", "#a9aeb6", 0, 0.75f);
  P.materials["M_Accent"] = mat("M_Accent", "#3a7bff", 0.1f, 0.4f); P.materials["M_Gold"] = mat("M_Gold", "#e3b341", 0.95f, 0.25f, "#3a2a00");
  P.materials["M_Red"] = mat("M_Red", "#e05252", 0, 0.5f); P.materials["M_Glass"] = mat("M_Glass", "#9fd3ff", 0.1f, 0.05f, "#000000", 0.35f);
  Level L; auto& A = L.actors;
  A.push_back(mesh("Floor", "Cube", {0, -0.5f, 0}, {60, 1, 60}, "M_Floor"));
  { Actor s = newActor("DirectionalLight", "Sun"); s.p = {0, 12, 0}; s.r = {-50, 35, 0}; A.push_back(s); }
  L.world.gameMode = "Spectator";
  if (kind == "Blank") { Actor ps = newActor("PlayerStart", "PlayerStart"); ps.p = {0, 1, 8}; A.push_back(ps); }
  if (kind == "Blocks") {
    A.erase(A.begin());   // no floor: the ground is blocks
    L.world.gameMode = "FirstPerson"; L.world.fog = true; L.world.fogDensity = 0.011f; L.world.killZ = -60;
    for (auto& a : A) if (a.type == "DirectionalLight") { a.r = {-55, 40, 0}; a.light.intensity = 2.4f; }
    { Actor ps = newActor("PlayerStart", "PlayerStart"); ps.p = {0.5f, 40, 0.5f}; A.push_back(ps); }
    { Actor w = newActor("Empty", "BlockWorld"); w.script = "SC_BlockWorld"; A.push_back(w); }
    P.scripts["SC_BlockWorld"] = {"SC_BlockWorld", SC_BLOCKS};
  }
  if (kind == "FirstPerson" || kind == "ThirdPerson" || kind == "Adventure") { L.world.gi = true; L.world.ssr = true;
    L.world.gameMode = kind == "Adventure" ? "ThirdPerson" : kind;
    { Actor ps = newActor("PlayerStart", "PlayerStart"); ps.p = {0, 1, 10}; A.push_back(ps); }
    float W[4][4] = {{0, -15, 30, 1}, {0, 15, 30, 1}, {-15, 0, 1, 30}, {15, 0, 1, 30}};
    for (auto& w : W) A.push_back(mesh("Wall", "Cube", {w[0], 1.5f, w[1]}, {w[2], 3, w[3]}, "M_Wall"));
    A.push_back(mesh("Ramp", "Wedge", {-7, 1, -4}, {4, 2, 4}, "M_Wall", {0, -90, 0}));   // its high end meets the platform
    A.push_back(mesh("Platform", "Cube", {-7, 1, -9}, {4, 2, 6}, "M_Wall"));
    for (int i = 0; i < 4; i++) A.push_back(mesh("Step", "Cube", {7, 0.25f + i * 0.5f, -2.f - i}, {3, 0.5f + i, 1}, "M_Wall"));
    for (int i = 0; i < 6; i++) { Actor c = mesh("PhysicsCube", "Cube", {-2 + (i % 3) * 1.1f, 0.5f + (i / 3) * 1.05f, -2}, glm::vec3(1), "M_Accent"); c.physics.simulate = true; c.physics.mass = 5; A.push_back(c); }
    { Actor b = mesh("PhysicsBall", "Sphere", {3, 3, 0}, glm::vec3(1.2f), "M_Red"); b.physics.simulate = true; A.push_back(b); }
    // a Blueprint to start from: Event Tick → Add Actor Rotation (Speed degrees a second, a variable you can change)
    { Blueprint bp; bp.vars.push_back({"Speed", PinType::Number, 90});
      auto node = [&](int id, const char* type, float x, float y, json v = json::object()) { BpNode n; n.id = id; n.type = type; n.x = x; n.y = y; n.values = v; bp.nodes.push_back(n); };
      node(1, "Event.Tick", 0, 0); node(2, "Actor.AddRotation", 448, 0); node(3, "Var.Get", 0, 176, {{"Var", "Speed"}}); node(4, "Math.Multiply", 160, 160); node(5, "Vector.Make", 304, 144);
      node(6, "Comment", -32, -64, {{"Text", "Spins this actor: Speed degrees a second"}}); bp.nodes.back().w = 720; bp.nodes.back().h = 320;
      bp.links = {{1, "then", 2, "exec"}, {1, "DeltaSeconds", 4, "A"}, {3, "Value", 4, "B"}, {4, "ReturnValue", 5, "Y"}, {5, "ReturnValue", 2, "DeltaRotation"}}; bp.nextId = 7;
      std::vector<BpMessage> m; Script sc{"BP_Rotator", bpCompile(bp, "BP_Rotator", m)}; sc.graph = bpToJson(bp); P.scripts["BP_Rotator"] = sc;
      Actor sp = mesh("Spinner", "Cube", {10, 1.5f, 0}, glm::vec3(1), "M_Accent"); sp.script = "BP_Rotator"; A.push_back(sp); }
    P.scripts["SC_Pickup"] = {"SC_Pickup", SC_PICKUP}; P.scripts["SC_Rotator"] = {"SC_Rotator", SC_ROTATOR}; P.scripts["SC_Goal"] = {"SC_Goal", SC_GOAL}; P.scripts["SC_JumpPad"] = {"SC_JumpPad", SC_LAUNCH};
    float C[5][3] = {{-7, 2.6f, -9}, {7, 2.6f, -5}, {0, 1, -8}, {10, 1, 8}, {-10, 1, 8}};
    for (auto& c : C) { Actor x = mesh("Coin", "Torus", {c[0], c[1], c[2]}, glm::vec3(0.8f), "M_Gold"); x.script = "SC_Pickup"; x.physics.collision = false; A.push_back(x); }
    { Actor pad = mesh("JumpPad", "Cylinder", {4, 0.05f, 6}, {2, 0.1f, 2}, "M_Accent"); pad.script = "SC_JumpPad"; A.push_back(pad); }
    { Actor t = newActor("TriggerBox", "GoalTrigger"); t.p = {-7, 3, -9}; t.s = {4, 2, 6}; t.script = "SC_Goal"; A.push_back(t); }
    { Actor t = newActor("TextRender", "Welcome"); t.p = {0, 2.6f, -14.4f}; t.text.value = P.name; A.push_back(t); }
    { Actor l = newActor("PointLight", "PointLight"); l.p = {7, 3, -5}; A.push_back(l); }
  }
  // Adventure: the playground with a story - an intro cinematic, a guard who patrols and talks, a quest, a gate that opens, a pool with floating crates, a road
  if (kind == "Adventure") {
    A.erase(std::remove_if(A.begin(), A.end(), [](const Actor& a) { return a.name == "GoalTrigger" || a.name == "Spinner"; }), A.end());
    P.materials["M_Road"] = mat("M_Road", "#2c2e33", 0, 0.9f); P.materials["M_Stone"] = mat("M_Stone", "#8d8576", 0, 0.85f);
    // the gate in the back wall's middle (the wall split round it)
    for (auto& a : A) if (a.name == "Wall" && std::abs(a.p.z + 15) < 0.1f) { a.s.x = 12; a.p.x = -9; }
    A.push_back(mesh("Wall", "Cube", {9, 1.5f, -15}, {12, 3, 1}, "M_Wall"));
    A.push_back(mesh("Gate", "Cube", {0, 1.5f, -15}, {6, 3, 0.6f}, "M_Red"));
    // the road from the start to the gate
    { Actor r = newActor("Spline", "Road"); r.p = {0, 0.01f, 0}; r.spline.points = {{0, 0, 10}, {-3, 0, 4}, {2, 0, -3}, {0, 0, -9}, {0, 0, -14}}; r.spline.width = 2.6f; r.spline.material = "M_Road"; r.spline.collision = false; A.push_back(r); }
    // the guard and the path he walks
    { Actor pth = newActor("Spline", "PatrolPath"); pth.p = {0, 0.05f, 0}; pth.spline.points = {{-4, 0, -11}, {4, 0, -11}, {4, 0, -7}, {-4, 0, -7}}; pth.spline.closed = true; A.push_back(pth); }
    { Actor g = newActor("StaticMesh", "Guard"); g.mesh = "Characters/Mannequin.glb"; g.material.clear(); g.p = {-4, 0, -11}; g.physics.collision = false; g.script = "SC_Guard"; g.behavior = "BT_Guard"; A.push_back(g); }
    P.scripts["SC_Guard"] = {"SC_Guard", SC_GUARD};
    { Actor st = newActor("Empty", "Story"); st.p = {0, 3, 0}; st.script = "SC_Story"; A.push_back(st); P.scripts["SC_Story"] = {"SC_Story", SC_STORY}; }
    P.behaviors["BT_Guard"] = json::parse(R"({"blackboard":{"sightRange":0,"hearRange":0},"root":{"type":"Selector","children":[
      {"type":"Condition","name":"The player is close","params":{"if":"distance < 4"},"children":[{"type":"Sequence","children":[{"type":"Stop"},{"type":"LookAt","params":{"target":"player","speed":5}},{"type":"Wait","params":{"seconds":0.3}}]}]},
      {"type":"Condition","name":"Gate open: off duty","params":{"if":"gate_open"},"children":[{"type":"MoveTo","params":{"target":[6,0,-4],"speed":2,"acceptance":0.8}}]},
      {"type":"Sequence","name":"Patrol","children":[{"type":"Patrol","params":{"points":"PatrolPath","speed":1.6,"acceptance":0.6}},{"type":"Wait","params":{"seconds":1,"random":0.5}}]}]}})");
    P.dialogues["DLG_Guard"] = json::parse(R"({"start":"hi","lockPlayer":true,"speakers":{"Guard":"#ffcc66"},"nodes":[
      {"id":"hi","speaker":"Guard","text":"Halt! Nobody goes through this gate.","choices":[
        {"text":"Here are 5 coins.","next":"paid","if":"coins >= 5"},{"text":"How do I get through?","next":"how"},{"text":"Never mind.","next":""}]},
      {"id":"how","speaker":"Guard","text":"Bring me five gold coins and I'll look the other way.","event":"quest:Q_Gate","set":{"talked_guard":1}},
      {"id":"paid","speaker":"Guard","text":"Pleasure doing business. Go on.","event":"OpenGate","set":{"talked_guard":1}}]})");
    P.widgets["WBP_HUD"] = json::parse(R"({"root":{"type":"panel","name":"HUD","props":{"anchor":"top-right","x":-28,"y":28,"layout":"row","gap":12,"pad":[10,18],"bg":"#0b0e14b8","radius":14,"align":"center"},"kids":[
      {"type":"text","name":"GoldIcon","props":{"text":"GOLD","size":22,"bold":true,"color":"#ffcc33ff"},"kids":[]},
      {"type":"text","name":"GoldText","props":{"text":"0","size":28,"bold":true},"bind":{"text":"{coins} / 5"},"kids":[]},
      {"type":"text","name":"GateOpen","props":{"text":"GATE OPEN","size":22,"color":"#8fe38fff","visible":false},"bind":{"visible":"gate_open"},"kids":[]}]}})");
    P.dialogues["DLG_GuardAfter"] = json::parse(R"({"start":"a","speakers":{"Guard":"#ffcc66"},"nodes":[{"id":"a","speaker":"Guard","text":"I didn't see anything.","wait":2.5}]})");
    P.quests["Q_Gate"] = json::parse(R"({"title":"Through the gate","ordered":true,"objectives":[{"id":"talk","text":"Ask the guard","done":"talked_guard"},{"id":"coins","text":"Collect coins","count":5,"countOf":"coins"},{"id":"pay","text":"Pay the guard","done":"gate_open"}]})");
    // the intro: two cameras, the second glides in; black at first; a subtitle
    { Actor c1 = newActor("CameraActor", "Cam_Intro1"); c1.p = {14, 9, 14}; c1.r = {-28, 45, 0}; A.push_back(c1); Actor c2 = newActor("CameraActor", "Cam_Intro2"); c2.p = {0, 3, 16}; c2.r = {-8, 0, 0}; A.push_back(c2);
      Sequence S; S.length = 6; S.lockPlayer = true; S.autoPlay = true;
      SeqTrack cam; cam.type = "Camera"; SeqKey k1; k1.t = 0; k1.str = "Cam_Intro1"; SeqKey k2 = k1; k2.t = 2; k2.str = "Cam_Intro2"; k2.blend = 3.5f; cam.keys = {k1, k2}; S.tracks.push_back(cam);
      SeqTrack fd; fd.type = "Fade"; SeqKey f1; f1.t = 0; f1.v = 1; f1.ease = 1; SeqKey f2 = f1; f2.t = 1.2f; f2.v = 0; fd.keys = {f1, f2}; S.tracks.push_back(fd);
      SeqTrack sb; sb.type = "Subtitle"; SeqKey s1; s1.t = 1.4f; s1.str = "The guard won't let anyone through the gate..."; s1.v = 3.6f; sb.keys = {s1}; S.tracks.push_back(sb);
      P.sequences["LS_Intro"] = S.toJson(); }
    // the gate opening: it slides into the ground
    { Sequence S; S.length = 2.5f; S.lockPlayer = false; S.letterbox = false; SeqTrack t; t.type = "Transform"; t.actor = "Gate"; SeqKey a; a.t = 0; a.p = {0, 1.5f, -15}; a.s = {6, 3, 0.6f}; SeqKey b = a; b.t = 2.5f; b.p = {0, -1.6f, -15}; t.keys = {a, b}; S.tracks.push_back(t); P.sequences["LS_Gate"] = S.toJson(); }
    // a pool with crates that float
    for (auto [x, z, sx, sz] : {std::tuple{9.f, 3.5f, 8.f, 0.4f}, {9.f, 10.5f, 8.f, 0.4f}, {5.2f, 7.f, 0.4f, 7.4f}, {12.8f, 7.f, 0.4f, 7.4f}}) A.push_back(mesh("PoolWall", "Cube", {x, 0.45f, z}, {sx, 0.9f, sz}, "M_Stone"));
    { Actor w = newActor("WaterBody", "Pool"); w.p = {9, 0.35f, 7}; w.s = {7.2f, 0.7f, 6.6f}; w.water.waveHeight = 0.08f; w.water.waveLength = 3; w.water.choppy = 0.3f; w.water.foam = 0.2f; w.water.shallow = {0.2f, 0.65f, 0.75f}; A.push_back(w); }
    for (int i = 0; i < 3; i++) { Actor c = mesh("Crate", "Cube", {7.5f + i * 1.5f, 2 + i, 7}, glm::vec3(0.7f), "M_Accent"); c.physics.simulate = true; c.physics.mass = 30; A.push_back(c); }
    for (auto& a : A) if (a.name == "JumpPad") a.p = {-10, 0.05f, 3};
  }
  P.levels.push_back({"Main", L});
  return P;
}

/* ------------------------------------------------------------------ JSON */
static json v3(const glm::vec3& v) { return json::array({v.x, v.y, v.z}); }
static glm::vec3 v3(const json& j, glm::vec3 d) { if (!j.is_array() || j.size() < 3) return d; return {j[0].get<float>(), j[1].get<float>(), j[2].get<float>()}; }
template <class T> static T get(const json& j, const char* k, T d) { auto it = j.find(k); if (it == j.end() || it->is_null()) return d; try { return it->get<T>(); } catch (...) { return d; } }
static glm::vec3 col(const json& j, const char* k, glm::vec3 d);
// a colour as '#rrggbb' or a vector [r, g, b] (lift / gamma / gain go below 0 and above 1)
glm::vec3 vecOrColor(const json& j, const char* k, glm::vec3 d) { auto it = j.find(k); if (it == j.end()) return d;
  if (it->is_array() && it->size() == 3 && (*it)[0].is_number() && (*it)[1].is_number() && (*it)[2].is_number()) return {(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>()};
  return col(j, k, d); }
static glm::vec3 col(const json& j, const char* k, glm::vec3 d) { auto it = j.find(k); if (it == j.end() || !it->is_string()) return d; return hexColor(it->get<std::string>(), d); }

static json actorJson(const Actor& a) {
  json j = {{"id", a.id}, {"name", a.name}, {"type", a.type}, {"parent", a.parent.empty() ? json() : json(a.parent)}, {"p", v3(a.p)}, {"r", v3(a.r)}, {"s", v3(a.s)}, {"visible", a.visible}, {"tags", a.tags}};
  if (a.type == "StaticMesh") { j["mesh"] = a.mesh; j["material"] = a.material; j["physics"] = {{"simulate", a.physics.simulate}, {"mass", a.physics.mass}, {"collision", a.physics.collision}}; if (a.physics.replicates) j["physics"]["replicates"] = true;
    if (!a.anim.empty()) j["animation"] = {{"name", a.anim}, {"loop", a.animLoop}, {"speed", a.animSpeed}};
    if (!a.vehicle.isDefault()) { const VehicleProps& v = a.vehicle; j["vehicle"] = {{"enabled", v.enabled}, {"enterable", v.enterable}, {"torque", v.torque}, {"maxRpm", v.maxRpm}, {"maxSteer", v.maxSteer},
      {"wheelRadius", v.wheelRadius}, {"wheelWidth", v.wheelWidth}, {"travel", v.travel}, {"stiffness", v.stiffness}, {"axleInset", v.axleInset}, {"camDistance", v.camDistance}, {"drive", v.drive},
      {"wheelMesh", v.wheelMesh}, {"wheelMaterial", v.wheelMaterial}}; } }
  if (a.type == "StaticMesh" && !a.destructible.isDefault()) { const DestructibleProps& d = a.destructible; j["destructible"] = {{"enabled", d.enabled}, {"pieces", d.pieces}, {"health", d.health}, {"debrisLife", d.debrisLife}}; }
  if (a.type == "Foliage" && a.fol) j["foliage"] = a.fol->toJson();
  if (a.type == "Spline") { json pts = json::array(); for (auto& p : a.spline.points) pts.push_back({p.x, p.y, p.z}); j["spline"] = {{"points", pts}, {"closed", a.spline.closed}, {"width", a.spline.width}, {"material", a.spline.material}, {"collision", a.spline.collision}}; }
  if (!a.follow.spline.empty()) { const FollowProps& f = a.follow; j["follow"] = {{"spline", f.spline}, {"speed", f.speed}, {"start", f.start}, {"loop", f.loop}, {"pingPong", f.pingPong}, {"orient", f.orient}}; }
  if (a.type == "WaterBody") { const WaterProps& w = a.water; j["water"] = {{"shallow", colorHex(w.shallow)}, {"deep", colorHex(w.deep)}, {"waveHeight", w.waveHeight}, {"waveLength", w.waveLength}, {"waveSpeed", w.waveSpeed},
    {"direction", w.direction}, {"choppy", w.choppy}, {"opacity", w.opacity}, {"roughness", w.roughness}, {"foam", w.foam}, {"buoyancy", w.buoyancy}, {"current", w.current}, {"swim", w.swim}}; }
  if (a.type == "Cloth") { const ClothProps& c = a.cloth; j["cloth"] = {{"width", c.width}, {"height", c.height}, {"res", c.res}, {"pin", c.pin}, {"stiffness", c.stiffness}, {"wind", c.wind}, {"mass", c.mass}, {"material", c.material}, {"windDir", {c.windDir.x, c.windDir.y, c.windDir.z}}}; }
  if (a.type == "PhysicsConstraint") { const JointProps& c = a.joint; j["joint"] = {{"kind", c.kind}, {"a", c.a}, {"b", c.b}, {"limits", c.limits}, {"min", c.min}, {"max", c.max},
      {"motorSpeed", c.motorSpeed}, {"motorForce", c.motorForce}, {"friction", c.friction}, {"breakForce", c.breakForce}}; }
  if (a.type == "Landscape" && a.land) j["landscape"] = a.land->toJson();
  if (a.type == "ParticleSystem") { j["particles"] = {{"system", a.particles.system}, {"autoActivate", a.particles.autoActivate}}; if (!a.particles.params.isDefault()) j["particles"]["params"] = a.particles.params.toJson(); }
  if (a.type == "ReflectionCapture") j["probe"] = {{"radius", a.probe.radius}, {"intensity", a.probe.intensity}};
  if (a.isLight()) j["light"] = {{"color", colorHex(a.light.color)}, {"intensity", a.light.intensity}, {"range", a.light.range}, {"angle", a.light.angle}, {"shadows", a.light.shadows}}; if (a.isLight() && a.light.sourceRadius > 0) j["light"]["sourceRadius"] = a.light.sourceRadius; if (a.type == "RectLight") { j["light"]["sourceWidth"] = a.light.sourceWidth; j["light"]["sourceHeight"] = a.light.sourceHeight; }
  if (a.type == "TextRender") j["text"] = {{"value", a.text.value}, {"color", colorHex(a.text.color)}, {"size", a.text.size}};
  if (!a.script.empty()) j["script"] = a.script;
  if (!a.behavior.empty()) j["behavior"] = a.behavior; if (!a.animGraph.empty()) j["animGraph"] = a.animGraph;
  return j;
}
static Actor actorFrom(const json& j) {
  Actor a = newActor(get<std::string>(j, "type", "Empty")); a.id = get<std::string>(j, "id", a.id); a.name = get<std::string>(j, "name", a.type);
  a.parent = j.contains("parent") && j["parent"].is_string() ? j["parent"].get<std::string>() : "";
  a.p = v3(j.value("p", json()), glm::vec3(0)); a.r = v3(j.value("r", json()), glm::vec3(0)); a.s = v3(j.value("s", json()), glm::vec3(1));
  a.visible = get<bool>(j, "visible", true); if (j.contains("tags") && j["tags"].is_array()) for (auto& t : j["tags"]) if (t.is_string()) a.tags.push_back(t);
  a.mesh = get<std::string>(j, "mesh", "Cube"); a.material = get<std::string>(j, "material", "M_Default");
  if (j.contains("animation") && j["animation"].is_object()) { const json& an = j["animation"]; a.anim = get<std::string>(an, "name", ""); a.animLoop = get<bool>(an, "loop", true); a.animSpeed = get<float>(an, "speed", 1.f); } a.script = get<std::string>(j, "script", ""); a.behavior = get<std::string>(j, "behavior", ""); a.animGraph = get<std::string>(j, "animGraph", "");
  if (j.contains("physics")) { auto& p = j["physics"]; a.physics.simulate = get<bool>(p, "simulate", false); a.physics.mass = get<float>(p, "mass", 1); a.physics.collision = get<bool>(p, "collision", true); a.physics.replicates = get<bool>(p, "replicates", false); }
  if (a.type == "Landscape") { a.land = std::make_shared<Landscape>(); if (j.contains("landscape")) a.land->fromJson(j["landscape"]); }
  if (j.contains("vehicle") && j["vehicle"].is_object()) { auto& q = j["vehicle"]; VehicleProps& v = a.vehicle; v.enabled = get<bool>(q, "enabled", false); v.enterable = get<bool>(q, "enterable", true);
    v.torque = get<float>(q, "torque", v.torque); v.maxRpm = get<float>(q, "maxRpm", v.maxRpm); v.maxSteer = get<float>(q, "maxSteer", v.maxSteer); v.wheelRadius = get<float>(q, "wheelRadius", v.wheelRadius);
    v.wheelWidth = get<float>(q, "wheelWidth", v.wheelWidth); v.travel = get<float>(q, "travel", v.travel); v.stiffness = get<float>(q, "stiffness", v.stiffness); v.axleInset = get<float>(q, "axleInset", v.axleInset);
    v.camDistance = get<float>(q, "camDistance", v.camDistance); v.drive = get<int>(q, "drive", v.drive); v.wheelMesh = get<std::string>(q, "wheelMesh", v.wheelMesh); v.wheelMaterial = get<std::string>(q, "wheelMaterial", v.wheelMaterial); }
  if (j.contains("destructible") && j["destructible"].is_object()) { auto& q = j["destructible"]; DestructibleProps& d = a.destructible; d.enabled = get<bool>(q, "enabled", false); d.pieces = get<int>(q, "pieces", 10); d.health = get<float>(q, "health", 50.f); d.debrisLife = get<float>(q, "debrisLife", 10.f); }
  if (a.type == "Foliage") { a.fol = std::make_shared<Foliage>(); if (j.contains("foliage")) a.fol->fromJson(j["foliage"]); }
  if (j.contains("spline") && j["spline"].is_object()) { auto& q = j["spline"]; a.spline.closed = get<bool>(q, "closed", false); a.spline.width = get<float>(q, "width", 0.f); a.spline.material = get<std::string>(q, "material", ""); a.spline.collision = get<bool>(q, "collision", true);
    if (q.contains("points") && q["points"].is_array()) { a.spline.points.clear(); for (auto& p : q["points"]) if (p.is_array() && p.size() == 3) a.spline.points.push_back({p[0].get<float>(), p[1].get<float>(), p[2].get<float>()}); } }
  if (j.contains("follow") && j["follow"].is_object()) { auto& q = j["follow"]; FollowProps& f = a.follow; f.spline = get<std::string>(q, "spline", ""); f.speed = get<float>(q, "speed", 2.f); f.start = get<float>(q, "start", 0.f);
    f.loop = get<bool>(q, "loop", true); f.pingPong = get<bool>(q, "pingPong", false); f.orient = get<bool>(q, "orient", true); }
  if (j.contains("water") && j["water"].is_object()) { auto& q = j["water"]; WaterProps& w = a.water; WaterProps d;
    w.shallow = hexColor(get<std::string>(q, "shallow", ""), d.shallow); w.deep = hexColor(get<std::string>(q, "deep", ""), d.deep); w.waveHeight = get<float>(q, "waveHeight", d.waveHeight); w.waveLength = get<float>(q, "waveLength", d.waveLength);
    w.waveSpeed = get<float>(q, "waveSpeed", d.waveSpeed); w.direction = get<float>(q, "direction", d.direction); w.choppy = get<float>(q, "choppy", d.choppy); w.opacity = get<float>(q, "opacity", d.opacity); w.roughness = get<float>(q, "roughness", d.roughness);
    w.foam = get<float>(q, "foam", d.foam); w.buoyancy = get<float>(q, "buoyancy", d.buoyancy); w.current = get<float>(q, "current", d.current); w.swim = get<bool>(q, "swim", d.swim); }
  if (j.contains("cloth") && j["cloth"].is_object()) { auto& q = j["cloth"]; ClothProps& c = a.cloth; c.width = get<float>(q, "width", 2.f); c.height = get<float>(q, "height", 2.f); c.res = get<int>(q, "res", 16); c.pin = get<std::string>(q, "pin", "top");
    c.stiffness = get<float>(q, "stiffness", 1.f); c.wind = get<float>(q, "wind", 0.5f); c.mass = get<float>(q, "mass", 1.f); c.material = get<std::string>(q, "material", "");
    if (q.contains("windDir") && q["windDir"].is_array() && q["windDir"].size() == 3) c.windDir = {q["windDir"][0].get<float>(), q["windDir"][1].get<float>(), q["windDir"][2].get<float>()}; }
  if (j.contains("joint") && j["joint"].is_object()) { auto& q = j["joint"]; JointProps& c = a.joint; c.kind = get<std::string>(q, "kind", c.kind); c.a = get<std::string>(q, "a", ""); c.b = get<std::string>(q, "b", "");
    c.limits = get<bool>(q, "limits", c.limits); c.min = get<float>(q, "min", c.min); c.max = get<float>(q, "max", c.max); c.motorSpeed = get<float>(q, "motorSpeed", 0.f); c.motorForce = get<float>(q, "motorForce", 0.f);
    c.friction = get<float>(q, "friction", 0.f); c.breakForce = get<float>(q, "breakForce", 0.f); }
  if (j.contains("particles") && j["particles"].is_object()) { auto& q = j["particles"]; a.particles.system = get<std::string>(q, "system", a.particles.system); a.particles.autoActivate = get<bool>(q, "autoActivate", true);
    if (q.contains("params")) a.particles.params.fromJson(q["params"]); }
  if (j.contains("probe") && j["probe"].is_object()) { auto& q = j["probe"]; a.probe.radius = get<float>(q, "radius", 10.f); a.probe.intensity = get<float>(q, "intensity", 1.f); }
  if (j.contains("light")) { auto& l = j["light"]; a.light.color = col(l, "color", a.light.color); a.light.intensity = get<float>(l, "intensity", a.light.intensity); a.light.range = get<float>(l, "range", a.light.range); a.light.angle = get<float>(l, "angle", a.light.angle); a.light.shadows = get<bool>(l, "shadows", true); a.light.sourceRadius = std::clamp(get<float>(l, "sourceRadius", 0.f), 0.f, 50.f); a.light.sourceWidth = std::clamp(get<float>(l, "sourceWidth", 1.f), 0.01f, 100.f); a.light.sourceHeight = std::clamp(get<float>(l, "sourceHeight", 0.5f), 0.01f, 100.f); }
  if (j.contains("text")) { auto& t = j["text"]; a.text.value = get<std::string>(t, "value", "Text"); a.text.color = col(t, "color", glm::vec3(1)); a.text.size = get<float>(t, "size", 0.6f); }
  return a;
}
static json worldJson(const WorldSettings& w) {
  json j = {{"gameMode", w.gameMode}, {"sky", colorHex(w.sky)}, {"skyLight", colorHex(w.skyLight)}, {"groundLight", colorHex(w.groundLight)}, {"ambient", w.ambient}, {"exposure", w.exposure},
          {"gravity", w.gravity}, {"killZ", w.killZ}, {"fog", w.fog}, {"fogColor", colorHex(w.fogColor)}, {"fogDensity", w.fogDensity}, {"fov", w.fov}, {"gi", w.gi}, {"giIntensity", w.giIntensity}, {"giDynamic", w.giDynamic}, {"ssr", w.ssr}, {"ssrIntensity", w.ssrIntensity}, {"ssrMaxRoughness", w.ssrMaxRoughness}, {"ssgi", w.ssgi}};
  if (w.atmosphere) { j["atmosphere"] = true; j["haze"] = w.haze; }
  if (w.volFog > 0) j["volumetricFog"] = {{"density", w.volFog}, {"height", w.volFogHeight}, {"base", w.volFogBase}, {"scatter", w.volFogScatter}, {"distance", w.volFogDistance}};
  if (w.shadowSoftness != 1) j["shadowSoftness"] = w.shadowSoftness;
  if (w.clouds > 0) j["clouds"] = {{"amount", w.clouds}, {"height", w.cloudHeight}, {"thickness", w.cloudThickness}, {"speed", w.cloudSpeed}, {"shadows", w.cloudShadows}};
  if (w.fogHeightFalloff > 0) { j["fogHeightFalloff"] = w.fogHeightFalloff; j["fogBase"] = w.fogBase; } if (w.fogSunScatter > 0) j["fogSunScatter"] = w.fogSunScatter;
  if (!w.post.isDefault()) { const PostProcess& q = w.post; json o = json::object();
#define PGE_PF(m, k, d, lo, hi) o[k] = q.m;
#define PGE_PV(m, k, d) o[k] = std::string(k) == "tint" ? json(colorHex(q.m)) : json::array({q.m.x, q.m.y, q.m.z});
    PGE_POST_FLOATS(PGE_PF) PGE_POST_VECS(PGE_PV)
#undef PGE_PF
#undef PGE_PV
    if (!q.lut.empty()) o["lut"] = q.lut; j["post"] = o; }
  if (!w.playerModel.empty()) j["playerModel"] = w.playerModel;
  if (w.gi && w.giBake && w.giBake->valid()) { const GiBake& b = *w.giBake; json d = json::array(); for (auto& v : b.data) for (int k = 0; k < 3; k++) d.push_back(std::round(v[k] * 1000) / 1000);
    j["giBake"] = {{"min", {b.mn.x, b.mn.y, b.mn.z}}, {"max", {b.mx.x, b.mx.y, b.mx.z}}, {"n", {b.n.x, b.n.y, b.n.z}}, {"hash", std::to_string(b.hash)}, {"data", d}}; }
  if (!w.nav.isDefault()) j["navigation"] = {{"radius", w.nav.radius}, {"height", w.nav.height}, {"step", w.nav.step}, {"maxSlope", w.nav.maxSlope}, {"cell", w.nav.cell}};
  return j;
}
static WorldSettings worldFrom(const json& j) {
  WorldSettings w; if (!j.is_object()) return w;
  w.gameMode = get<std::string>(j, "gameMode", w.gameMode); w.sky = col(j, "sky", w.sky); w.skyLight = col(j, "skyLight", w.skyLight); w.groundLight = col(j, "groundLight", w.groundLight);
  w.ambient = get<float>(j, "ambient", w.ambient); w.exposure = get<float>(j, "exposure", w.exposure); w.gravity = get<float>(j, "gravity", w.gravity); w.killZ = get<float>(j, "killZ", w.killZ);
  w.fog = get<bool>(j, "fog", false); w.fogColor = col(j, "fogColor", w.sky); w.fogDensity = get<float>(j, "fogDensity", w.fogDensity); w.fov = get<float>(j, "fov", w.fov); w.gi = get<bool>(j, "gi", false); w.giDynamic = get<bool>(j, "giDynamic", false); w.ssr = get<bool>(j, "ssr", false); w.ssrIntensity = std::clamp(get<float>(j, "ssrIntensity", 1.f), 0.f, 1.f);
  w.ssrMaxRoughness = std::clamp(get<float>(j, "ssrMaxRoughness", 0.6f), 0.f, 1.f); w.ssgi = std::clamp(get<float>(j, "ssgi", 0.f), 0.f, 2.f); w.giIntensity = get<float>(j, "giIntensity", 1.f);
  w.atmosphere = get<bool>(j, "atmosphere", false); w.haze = std::clamp(get<float>(j, "haze", 1.f), 0.f, 10.f); w.shadowSoftness = std::clamp(get<float>(j, "shadowSoftness", 1.f), 0.f, 10.f);
  if (j.contains("clouds") && j["clouds"].is_object()) { const auto& c = j["clouds"]; w.clouds = std::clamp(get<float>(c, "amount", 0.5f), 0.f, 1.f); w.cloudHeight = std::clamp(get<float>(c, "height", 1500.f), 100.f, 12000.f);
    w.cloudThickness = std::clamp(get<float>(c, "thickness", 900.f), 50.f, 6000.f); w.cloudSpeed = std::clamp(get<float>(c, "speed", 12.f), 0.f, 200.f); w.cloudShadows = std::clamp(get<float>(c, "shadows", 0.75f), 0.f, 1.f); }
  w.fogHeightFalloff = std::clamp(get<float>(j, "fogHeightFalloff", 0.f), 0.f, 2.f); w.fogBase = get<float>(j, "fogBase", 0.f); w.fogSunScatter = std::clamp(get<float>(j, "fogSunScatter", 0.f), 0.f, 1.f);
  if (j.contains("volumetricFog") && j["volumetricFog"].is_object()) { const json& v = j["volumetricFog"]; w.volFog = std::clamp(get<float>(v, "density", 0.f), 0.f, 1.f);
    w.volFogHeight = std::clamp(get<float>(v, "height", 25.f), 0.5f, 10000.f); w.volFogBase = get<float>(v, "base", 0.f); w.volFogScatter = std::clamp(get<float>(v, "scatter", 0.7f), 0.f, 0.95f);
    w.volFogDistance = std::clamp(get<float>(v, "distance", 200.f), 10.f, 2000.f); }
  if (j.contains("post") && j["post"].is_object()) { const json& q = j["post"]; PostProcess& o = w.post;
#define PGE_PF(m, k, d, lo, hi) o.m = get<float>(q, k, d);
#define PGE_PV(m, k, d) o.m = vecOrColor(q, k, d);
    PGE_POST_FLOATS(PGE_PF) PGE_POST_VECS(PGE_PV)
#undef PGE_PF
#undef PGE_PV
    o.lut = get<std::string>(q, "lut", ""); o.clampAll(); }
  w.playerModel = get<std::string>(j, "playerModel", "");
  if (j.contains("giBake") && j["giBake"].is_object()) { const json& g = j["giBake"]; auto b = std::make_shared<GiBake>(); auto v3 = [&](const char* k, glm::vec3& o) { if (g.contains(k) && g[k].is_array() && g[k].size() == 3) for (int i = 0; i < 3; i++) o[i] = g[k][i].is_number() ? g[k][i].get<float>() : 0.f; };
    v3("min", b->mn); v3("max", b->mx); glm::vec3 n(0); v3("n", n); b->n = glm::ivec3(n); try { b->hash = std::stoull(get<std::string>(g, "hash", "0")); } catch (...) {}
    if (g.contains("data") && g["data"].is_array()) { const json& d = g["data"]; for (size_t k = 0; k + 2 < d.size(); k += 3) b->data.push_back({d[k].is_number() ? d[k].get<float>() : 0.f, d[k + 1].is_number() ? d[k + 1].get<float>() : 0.f, d[k + 2].is_number() ? d[k + 2].get<float>() : 0.f}); }
    if (b->valid()) w.giBake = b; }
  if (j.contains("navigation") && j["navigation"].is_object()) { const json& q = j["navigation"]; NavSettings& n = w.nav; n.radius = get<float>(q, "radius", n.radius); n.height = get<float>(q, "height", n.height);
    n.step = get<float>(q, "step", n.step); n.maxSlope = get<float>(q, "maxSlope", n.maxSlope); n.cell = get<float>(q, "cell", n.cell); }
  return w;
}
static json levelJ(const Level& l) { json a = json::array(); for (auto& x : l.actors) a.push_back(actorJson(x)); return {{"actors", a}, {"world", worldJson(l.world)}}; }
static Level levelF(const json& j) { Level l; if (j.contains("actors")) for (auto& a : j["actors"]) l.actors.push_back(actorFrom(a)); if (j.contains("world")) l.world = worldFrom(j["world"]); return l; }
std::string actorToJson(const Actor& a) { return actorJson(a).dump(); }
bool actorFromJson(const std::string& t, Actor& out) { try { out = actorFrom(json::parse(t)); return true; } catch (...) { return false; } }
std::string levelToJson(const Level& l, bool withBake) { json j = levelJ(l); if (!withBake && j.contains("world")) j["world"].erase("giBake"); return j.dump(); }
bool levelFromJson(const std::string& t, Level& out) { try { out = levelF(json::parse(t)); return true; } catch (...) { return false; } }

std::string toJson(const Project& p, int indent) {
  json levels = json::object(); for (auto& [n, l] : p.levels) levels[n] = levelJ(l);
  json mats = json::object(); for (auto& [id, m] : p.materials) { json& j = mats[id]; j = {{"name", m.name}, {"color", colorHex(m.color)}, {"metalness", m.metalness}, {"roughness", m.roughness}, {"emissive", colorHex(m.emissive)}, {"emissiveIntensity", m.emissiveIntensity}, {"opacity", m.opacity}};
    const std::pair<const char*, const std::string*> maps[6] = {{"baseMap", &m.baseMap}, {"normalMap", &m.normalMap}, {"roughnessMap", &m.roughnessMap}, {"metalMap", &m.metalMap}, {"aoMap", &m.aoMap}, {"emissiveMap", &m.emissiveMap}};
    for (auto& [k, v] : maps) if (!v->empty()) j[k] = *v;
    if (m.hasMaps()) { j["tiling"] = {m.tiling.x, m.tiling.y}; j["normalStrength"] = m.normalStrength; j["aoStrength"] = m.aoStrength; }
    if (!m.heightMap.empty()) { j["heightMap"] = m.heightMap; j["heightScale"] = m.heightScale; }
    if (m.shading != "Default Lit") { j["shading"] = m.shading; if (m.shading == "Subsurface" || m.shading == "Two Sided Foliage") j["subsurfaceColor"] = colorHex(m.subsurfaceColor); if (m.shading == "Cloth") j["fuzzColor"] = colorHex(m.fuzzColor); if (m.shading == "Clear Coat") { j["clearCoat"] = m.clearCoat; j["clearCoatRoughness"] = m.clearCoatRoughness; } }
    if (m.worldAligned) j["worldAligned"] = true; if (m.directXNormal) j["directXNormal"] = true; if (m.masked) { j["masked"] = true; j["cutoff"] = m.cutoff; }
    if (m.usesGraph()) { j["graph"] = m.graph; j["blend"] = m.blend; if (m.unlit) j["unlit"] = true; if (m.blend == "Masked") j["cutoff"] = m.cutoff; } }
  json scr = json::object(); for (auto& [id, s] : p.scripts) { scr[id] = {{"name", s.name}, {"code", s.code}}; if (s.blueprint()) scr[id]["blueprint"] = s.graph; }
  json j = {{"id", p.id}, {"name", p.name}, {"template", p.templ}, {"engine", PGE_VERSION}, {"created", p.created}, {"updated", p.updated}, {"description", p.description},
            {"startLevel", p.startLevel}, {"antiAliasing", p.antiAliasing}, {"levelOrder", json::array()}, {"levels", levels}, {"assets", {{"materials", mats}, {"scripts", scr}}}};
  if (!p.vfx.empty()) { json v = json::object(); for (auto& [id, s] : p.vfx) v[id] = s.toJson(); j["assets"]["vfx"] = v; }
  for (auto [k, m] : {std::make_pair("sequences", &p.sequences), std::make_pair("behaviors", &p.behaviors), std::make_pair("animGraphs", &p.animGraphs), std::make_pair("tables", &p.tables), std::make_pair("dialogues", &p.dialogues), std::make_pair("quests", &p.quests), std::make_pair("widgets", &p.widgets)})
    if (!m->empty()) { json v = json::object(); for (auto& [id, x] : *m) v[id] = x; j["assets"][k] = v; }
  for (auto& l : p.levels) j["levelOrder"].push_back(l.first);
  return j.dump(indent);
}
bool fromJson(const std::string& text, Project& P, std::string* err) {
  try {
    json j = json::parse(text); Project p;
    p.id = get<std::string>(j, "id", newId("p")); p.name = get<std::string>(j, "name", "MyProject"); p.templ = get<std::string>(j, "template", "Blank");
    p.description = get<std::string>(j, "description", ""); p.startLevel = get<std::string>(j, "startLevel", "Main"); p.antiAliasing = get<std::string>(j, "antiAliasing", "msaa"); p.created = get<double>(j, "created", nowMs()); p.updated = get<double>(j, "updated", nowMs());
    std::vector<std::string> order; if (j.contains("levelOrder")) for (auto& n : j["levelOrder"]) order.push_back(n);
    if (j.contains("levels")) for (auto& [n, l] : j["levels"].items()) if (std::find(order.begin(), order.end(), n) == order.end()) order.push_back(n);
    for (auto& n : order) if (j["levels"].contains(n)) p.levels.push_back({n, levelF(j["levels"][n])});
    if (p.levels.empty()) { if (err) *err = "The project has no levels"; return false; }
    if (!p.level(p.startLevel)) p.startLevel = p.levels[0].first;
    if (j.contains("assets")) {
      auto& as = j["assets"];
      if (as.contains("materials")) for (auto& [id, m] : as["materials"].items()) { Material x; x.name = get<std::string>(m, "name", id); x.color = col(m, "color", x.color); x.metalness = get<float>(m, "metalness", 0); x.roughness = get<float>(m, "roughness", 0.6f); x.emissive = col(m, "emissive", glm::vec3(0)); x.emissiveIntensity = get<float>(m, "emissiveIntensity", 1); x.opacity = get<float>(m, "opacity", 1);
        for (auto [k, v] : {std::make_pair("baseMap", &x.baseMap), std::make_pair("normalMap", &x.normalMap), std::make_pair("roughnessMap", &x.roughnessMap), std::make_pair("metalMap", &x.metalMap), std::make_pair("aoMap", &x.aoMap), std::make_pair("emissiveMap", &x.emissiveMap)}) *v = get<std::string>(m, k, "");
        if (m.contains("tiling") && m["tiling"].is_array() && m["tiling"].size() == 2 && m["tiling"][0].is_number() && m["tiling"][1].is_number()) x.tiling = {m["tiling"][0].get<float>(), m["tiling"][1].get<float>()};
        x.normalStrength = get<float>(m, "normalStrength", 1); x.aoStrength = get<float>(m, "aoStrength", 1); x.worldAligned = get<bool>(m, "worldAligned", false); x.directXNormal = get<bool>(m, "directXNormal", false);
        x.masked = get<bool>(m, "masked", false); x.cutoff = get<float>(m, "cutoff", 0.5f);
        x.heightMap = get<std::string>(m, "heightMap", ""); x.heightScale = std::clamp(get<float>(m, "heightScale", 0.04f), 0.f, 0.3f);
        x.shading = get<std::string>(m, "shading", "Default Lit"); x.subsurfaceColor = col(m, "subsurfaceColor", x.subsurfaceColor); x.fuzzColor = col(m, "fuzzColor", x.fuzzColor);
        x.clearCoat = std::clamp(get<float>(m, "clearCoat", 1.f), 0.f, 1.f); x.clearCoatRoughness = std::clamp(get<float>(m, "clearCoatRoughness", 0.1f), 0.f, 1.f);
        if (m.contains("graph") && m["graph"].is_object()) { x.graph = MatGraph::fromJson(m["graph"]).toJson(); x.blend = get<std::string>(m, "blend", "Opaque"); x.unlit = get<bool>(m, "unlit", false); }
        p.materials[id] = x; }
      if (as.contains("vfx") && as["vfx"].is_object()) for (auto& [id, s] : as["vfx"].items()) p.vfx[id] = VfxSystem::fromJson(s, id);
      for (auto [k, m] : {std::make_pair("sequences", &p.sequences), std::make_pair("behaviors", &p.behaviors), std::make_pair("animGraphs", &p.animGraphs), std::make_pair("tables", &p.tables), std::make_pair("dialogues", &p.dialogues), std::make_pair("quests", &p.quests), std::make_pair("widgets", &p.widgets)})
        if (as.contains(k) && as[k].is_object()) for (auto& [id, x] : as[k].items()) if (x.is_object()) (*m)[id] = x;
      if (as.contains("scripts")) for (auto& [id, s] : as["scripts"].items()) { p.scripts[id] = {get<std::string>(s, "name", id), get<std::string>(s, "code", "")}; if (s.contains("blueprint") && s["blueprint"].is_object()) p.scripts[id].graph = s["blueprint"]; }
    }
    if (!p.materials.count("M_Default")) p.materials["M_Default"] = Material();
    P = std::move(p); return true;
  } catch (std::exception& e) { if (err) *err = e.what(); return false; }
}
bool saveProjectFile(Project& p, const std::string& file, std::string* err) {
  try {
    p.updated = nowMs(); fs::create_directories(fs::u8path(file).parent_path());
    std::string tmp = file + ".tmp";
    { std::ofstream o(fs::u8path(tmp), std::ios::binary); if (!o) { if (err) *err = "Can't write " + file; return false; } o << toJson(p); }
    fs::rename(fs::u8path(tmp), fs::u8path(file)); p.path = file; return true;
  } catch (std::exception& e) { if (err) *err = e.what(); return false; }
}
static std::string slurp(const fs::path& f) { std::ifstream i(f, std::ios::binary); if (!i) return ""; std::stringstream ss; ss << i.rdbuf(); return ss.str(); }
static bool writeIfChanged(const fs::path& f, const std::string& text) {
  if (fs::exists(f) && slurp(f) == text) return true; std::error_code ec; fs::create_directories(f.parent_path(), ec);
  fs::path tmp = f; tmp += ".tmp"; { std::ofstream o(tmp, std::ios::binary); if (!o) return false; o << text; } fs::rename(tmp, f, ec); return !ec; }
// a name safe as a file name (levels, ids): letters, digits, - _ . and anything else as %XX
static std::string fileKey(const std::string& s) { std::string o; char t[4]; for (unsigned char c : s) { if (std::isalnum(c) || c == '-' || c == '_' || c == '.') o += (char)c; else { std::snprintf(t, sizeof t, "%%%02X", c); o += t; } } return o; }
static std::string unKey(const std::string& s) { std::string o; for (size_t i = 0; i < s.size(); i++) { if (s[i] == '%' && i + 2 < s.size()) { o += (char)std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; } else o += s[i]; } return o; }
bool isSplitProject(const std::string& file) { try { auto j = json::parse(slurp(fs::u8path(file))); return j.value("split", false); } catch (...) { return false; } }
bool saveProjectSplit(Project& p, const std::string& file, std::string* err) {
  try {
    p.updated = nowMs(); json all = json::parse(toJson(p, -1)); const fs::path root = fs::u8path(file).parent_path(), C = root / "Content";
    std::set<fs::path> keep;
    auto put = [&](const fs::path& f, const json& j) { keep.insert(f); if (!writeIfChanged(f, j.dump(1))) throw std::runtime_error("Can't write " + f.u8string()); };
    for (auto& [ln, lv] : all["levels"].items()) {
      const fs::path L = C / "Levels" / fs::u8path(fileKey(ln));
      put(L / "World.json", lv.value("world", json::object()));
      // each actor keeps its place in the list ("o") across saves, so adding or removing one doesn't rewrite the others
      int maxO = -1; std::map<std::string, int> oldO;
      for (auto& a : lv["actors"]) { fs::path f = L / "Actors" / fs::u8path(fileKey(a.value("id", "")) + ".json"); if (fs::exists(f)) { try { int o = json::parse(slurp(f)).value("o", -1); oldO[a.value("id", "")] = o; maxO = std::max(maxO, o); } catch (...) {} } }
      int prev = -1;
      for (auto& a : lv["actors"]) { const std::string id = a.value("id", ""); int o = oldO.count(id) && oldO[id] > prev ? oldO[id] : std::max(prev, maxO) + 1; if (!oldO.count(id)) maxO = std::max(maxO, o); prev = o;
        json x = a; x["o"] = o; put(L / "Actors" / fs::u8path(fileKey(id) + ".json"), x); }
    }
    for (auto& [kind, dir] : std::vector<std::pair<std::string, std::string>>{{"materials", "Materials"}, {"scripts", "Scripts"}, {"vfx", "VFX"}, {"sequences", "Sequences"}, {"behaviors", "Behaviors"}, {"animGraphs", "AnimGraphs"}, {"tables", "DataTables"}, {"dialogues", "Dialogues"}, {"quests", "Quests"}, {"widgets", "Widgets"}})
      if (all["assets"].contains(kind)) for (auto& [id, a] : all["assets"][kind].items()) put(C / dir / fs::u8path(fileKey(id) + ".json"), a);
    // what is gone: its file goes too
    std::error_code ec;
    if (fs::exists(C)) for (auto it = fs::recursive_directory_iterator(C, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) if (it->is_regular_file() && it->path().extension() == ".json" && !keep.count(it->path())) fs::remove(it->path(), ec);
    json head = all; head.erase("levels"); head.erase("assets"); head["split"] = true;
    if (!writeIfChanged(fs::u8path(file), head.dump(1))) { if (err) *err = "Can't write " + file; return false; }
    p.path = file; return true;
  } catch (std::exception& e) { if (err) *err = e.what(); return false; }
}
static bool readSplit(const std::string& file, json head, std::string& text) {
  const fs::path C = fs::u8path(file).parent_path() / "Content"; json levels = json::object(), assets = {{"materials", json::object()}, {"scripts", json::object()}, {"vfx", json::object()}, {"sequences", json::object()}, {"behaviors", json::object()}, {"animGraphs", json::object()}, {"tables", json::object()}, {"dialogues", json::object()}, {"quests", json::object()}, {"widgets", json::object()}};
  std::error_code ec;
  for (auto& d : fs::directory_iterator(C / "Levels", ec)) { if (!d.is_directory()) continue; const std::string ln = unKey(d.path().filename().u8string());
    json lv = {{"world", json::object()}, {"actors", json::array()}}; try { lv["world"] = json::parse(slurp(d.path() / "World.json")); } catch (...) {}
    std::vector<json> acts; for (auto& a : fs::directory_iterator(d.path() / "Actors", ec)) if (a.path().extension() == ".json") { try { acts.push_back(json::parse(slurp(a.path()))); } catch (...) {} }
    std::sort(acts.begin(), acts.end(), [](const json& a, const json& b) { int x = a.value("o", 0), y = b.value("o", 0); return x != y ? x < y : a.value("id", "") < b.value("id", ""); });
    for (auto& a : acts) { a.erase("o"); lv["actors"].push_back(a); } levels[ln] = lv; }
  for (auto& [kind, dir] : std::vector<std::pair<std::string, std::string>>{{"materials", "Materials"}, {"scripts", "Scripts"}, {"vfx", "VFX"}, {"sequences", "Sequences"}, {"behaviors", "Behaviors"}, {"animGraphs", "AnimGraphs"}, {"tables", "DataTables"}, {"dialogues", "Dialogues"}, {"quests", "Quests"}, {"widgets", "Widgets"}})
    for (auto& a : fs::directory_iterator(C / dir, ec)) if (a.path().extension() == ".json") { try { assets[kind][unKey(a.path().stem().u8string())] = json::parse(slurp(a.path())); } catch (...) {} }
  head["levels"] = levels; head["assets"] = assets; head.erase("split"); text = head.dump(); return true;
}
bool loadProjectFile(const std::string& file, Project& out, std::string* err) {
  std::ifstream i(fs::u8path(file), std::ios::binary); if (!i) { if (err) *err = "Can't open " + file; return false; }
  std::stringstream ss; ss << i.rdbuf(); std::string text = ss.str();
  try { json h = json::parse(text); if (h.value("split", false)) readSplit(file, h, text); } catch (...) {}
  if (!fromJson(text, out, err)) return false; out.path = file; return true;
}

static std::string g_docs;
void setDocumentsDir(const std::string& dir) { g_docs = dir; }
std::string documentsDir() {
  if (!g_docs.empty()) return g_docs;
#ifdef _WIN32
  // the real Documents folder (also when moved to OneDrive or another drive), as UTF-8 so non-English user names work
  std::string base = ".";
  PWSTR w = nullptr;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &w)) && w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (n > 1) { base.assign(n - 1, '\0'); WideCharToMultiByte(CP_UTF8, 0, w, -1, base.data(), n, nullptr, nullptr); }
  }
  if (w) CoTaskMemFree(w);
  return base + "\\PremiumEngine";
#else
  const char* h = std::getenv("HOME"); return std::string(h ? h : ".") + "/Documents/PremiumEngine";
#endif
}
std::string projectsDir() { return (fs::u8path(documentsDir()) / "Projects").u8string(); }
std::string buildsDir() { return (fs::u8path(documentsDir()) / "Builds").u8string(); }
std::string exeDir() { char* b = SDL_GetBasePath(); std::string s = b ? b : "."; SDL_free(b); while (s.size() > 1 && (s.back() == '/' || s.back() == '\\')) s.pop_back(); return s; }
}
namespace pge {
std::shared_ptr<MgCompiled> Material::compiled() const {
  if (!usesGraph()) return nullptr;
  size_t h = std::hash<nlohmann::json>()(graph); if (mgc && h == mgHash) return mgc;
  mgc = mgCompile(MatGraph::fromJson(graph)); mgHash = h; return mgc;
}
}
