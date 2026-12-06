#pragma once
// Material graphs: a material made of nodes and wires, like Unreal Engine's Material Editor. The graph is turned into
// shader code (GLSL) that the renderer runs for every pixel (and every vertex: World Position Offset). Every node has an
// English name (the main one), an Arabic name, and an explanation in both.
//
// The code of a graph only depends on its nodes and wires, not on the numbers typed in them: every number (constants,
// parameters, values typed on pins) is read from a list of uniforms (uMgK), so changing a number never rebuilds the shader.
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

namespace pge {

// a pin's type: how many numbers it carries (1 float .. 4 float4); 0 = any (takes the widest of its inputs)
struct MgPinDef { std::string id; int n = 1; bool out = false; nlohmann::json def; std::string ar; };
struct MgFieldDef { std::string id; std::string kind; nlohmann::json def; std::string ar; };   // kind: number, color, text, texture, check, choice:a|b|c
struct MgNodeDef {
  std::string type, cat, en, ar, descEn, descAr;
  std::vector<MgPinDef> pins; std::vector<MgFieldDef> fields;
};
const std::vector<MgNodeDef>& mgLibrary();
const MgNodeDef* mgDef(const std::string& type);
std::string mgCategoryAr(const std::string& cat);
std::string mgPinEn(const std::string& id);   // "BaseColor" → "Base Color"

struct MgNode { int id = 0; std::string type; float x = 0, y = 0; nlohmann::json values = nlohmann::json::object(); };
struct MgLink { int from = 0; std::string fromPin; int to = 0; std::string toPin; };
struct MatGraph {
  std::vector<MgNode> nodes; std::vector<MgLink> links; int nextId = 1;
  MgNode* node(int id); const MgNode* node(int id) const;
  const MgNode* output() const;   // the Material Output node
  nlohmann::json toJson() const; static MatGraph fromJson(const nlohmann::json& j);
  static MatGraph basic(const glm::vec3& color, float metal, float rough);   // a new graph: the output and a colour
};

// ready made graphs to start from (Lava, Water, Hologram, ...): the graph and how the material is drawn
struct MgTemplate { std::string id, en, ar, descEn, descAr; MatGraph graph; std::string blend = "Opaque"; bool unlit = false; float cutoff = 0.5f; float opacity = 1; };
const std::vector<MgTemplate>& mgTemplates();
const MgTemplate* mgTemplate(const std::string& id);

// what a graph compiles to
struct MgParam { std::string name; int n = 1; int slot = 0; };   // a named parameter (scripts can change it on one actor)
struct MgTex { std::string file; bool srgb = true; };            // the pictures it samples (sampler uMgT0.. in this order)
struct MgMessage { int node = 0; bool error = true; std::string en, ar; };
struct MgCompiled {
  std::string decl, fs, vs;   // uniforms and helpers; void mgSurface(MgIn I, inout MgOut O); vec3 mgOffset(MgIn I)
  size_t key = 0;             // hash of the code: the renderer keeps one program per key
  bool wpo = false;           // moves vertices
  std::vector<glm::vec4> k;   // the numbers (uMgK)
  std::vector<MgParam> params; std::vector<MgTex> tex;
  std::vector<MgMessage> msgs; bool ok = false;
  int slotOf(const std::string& param) const { for (auto& p : params) if (p.name == param) return p.slot; return -1; }
};
std::shared_ptr<MgCompiled> mgCompile(const MatGraph& g);
constexpr int MG_MAX_TEX = 10;              // pictures a material can sample
extern const int MG_TEX_UNITS[MG_MAX_TEX];  // the texture units they are bound to
}
