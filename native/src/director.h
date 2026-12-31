#pragma once
// The director (director.cpp): what tells the level what to do over time.
//  - Level Sequences (Unreal's Sequencer): tracks of keys on a timeline - actors moving, showing / hiding, playing animations,
//    camera cuts, events for scripts, fades, subtitles, sounds. Played from a script, a Blueprint, or by themselves when the level starts.
//  - Behavior Trees (Unreal's AI): a tree of choices an actor runs every moment - selectors, sequences, conditions, tasks
//    (move to, chase, patrol, wait, look at, play an animation, set a value ...) over its blackboard (its own values).
//  - Animation State Machines (Unreal's Animation Blueprint state machine): states playing an animation or a blend space,
//    transitions when a condition on the actor's parameters holds, blended.
//  - Data Tables: rows of values (weapons, items, enemies) read by name from scripts.
// The project keeps them as JSON (Project::sequences, behaviors, animGraphs, tables); these structs read and write them.
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <glm/glm.hpp>
#include <nlohmann/json.hpp>

namespace pge {

// ---------------------------------------------------------------- Sequencer
struct SeqKey {
  float t = 0;
  glm::vec3 p{0}, r{0}, s{1};   // Transform: location, rotation (degrees), scale
  float v = 0;                  // Fade (0 clear .. 1 black), Camera FOV
  bool on = true;               // Visibility
  std::string str;              // Camera: the camera actor · Event: its name · Animation: the clip · Subtitle: the text · Sound: the file
  int ease = 2;                 // 0 step (hold), 1 linear, 2 smooth (cubic through the keys)
  bool loop = false; float volume = 1;   // Animation loops · Sound volume
  float blend = 0;              // Camera: seconds to glide from the camera before (0 = a cut)
};
struct SeqTrack { std::string type, actor; std::vector<SeqKey> keys; bool muted = false; };
struct Sequence {
  float length = 10; bool autoPlay = false, loop = false, letterbox = true, lockPlayer = true, skippable = true;
  std::vector<SeqTrack> tracks;
  static Sequence fromJson(const nlohmann::json& j);
  nlohmann::json toJson() const;
  void sortKeys();
};
extern const char* SEQ_TRACK_TYPES[];   // Transform, Visibility, Animation, Camera, Event, Fade, Subtitle, Sound
extern const int SEQ_TRACK_TYPE_COUNT;
bool seqTrackNeedsActor(const std::string& type);
// values of a track at a time (keys sorted by time)
bool seqTransform(const SeqTrack& tr, float t, glm::vec3& p, glm::vec3& r, glm::vec3& s);
float seqFloat(const SeqTrack& tr, float t);
int seqKeyAt(const SeqTrack& tr, float t);   // the last key at or before t (-1: none)

// ---------------------------------------------------------------- Behavior Trees
struct BtNode { std::string type, name; nlohmann::json params = nlohmann::json::object(); std::vector<BtNode> kids; int id = 0; };
struct BehaviorTree { BtNode root; int count = 0; nlohmann::json blackboard = nlohmann::json::object();   // the blackboard's starting values
  static BehaviorTree fromJson(const nlohmann::json& j); nlohmann::json toJson() const; };
nlohmann::json btNodeToJson(const BtNode& n);
BtNode btNodeFromJson(const nlohmann::json& j, int& counter);
// the node library: kind 0 composite (many children), 1 decorator (one child), 2 task (none); its settings and their defaults
struct BtNodeDef { const char* type; int kind; const char* en; const char* ar; const char* help; const char* helpAr; const char* params; };
extern const BtNodeDef BT_NODES[];
extern const int BT_NODE_COUNT;
const BtNodeDef* btNodeDef(const std::string& type);

// ---------------------------------------------------------------- Animation State Machines
struct AgState { std::string name, anim; bool loop = true; float speed = 1; std::string spaceParam; std::vector<std::pair<std::string, float>> space; };
struct AgTrans { std::string from, to, cond; float blend = 0.2f; bool atEnd = false; };   // from "*": from any state; atEnd: when the clip has played to its end
struct AnimGraph { std::map<std::string, float> params; std::string entry; std::vector<AgState> states; std::vector<AgTrans> trans;
  static AnimGraph fromJson(const nlohmann::json& j); nlohmann::json toJson() const;
  const AgState* state(const std::string& n) const { for (auto& s : states) if (s.name == n) return &s; return nullptr; } };

// ---------------------------------------------------------------- Dialogues (conversations: lines, choices, conditions, values, events)
struct DlgChoice { std::string text, next, cond, event; nlohmann::json set = nlohmann::json::object(); };
struct DlgNode { std::string id, speaker, text, next, event, cond; nlohmann::json set = nlohmann::json::object(); std::vector<DlgChoice> choices; float wait = 0; };
// a node with choices waits for one; without: Next goes on ("" = the end). cond on a node: skipped (to next) when it doesn't hold; on a choice: hidden.
struct Dialogue { std::string start; bool lockPlayer = true; std::map<std::string, glm::vec3> speakers; std::vector<DlgNode> nodes;
  static Dialogue fromJson(const nlohmann::json& j); nlohmann::json toJson() const;
  const DlgNode* node(const std::string& id) const { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; } };

// ---------------------------------------------------------------- Quests: objectives done when a condition on the story's values holds (or a script says so)
struct QuestObj { std::string id, text, done; int count = 0; std::string countOf; bool optional = false; };   // count: "Collect 5 coins" (countOf: the value counted)
struct Quest { std::string title, description, nextQuest; bool autoStart = false, ordered = true; std::vector<QuestObj> objectives;
  static Quest fromJson(const nlohmann::json& j); nlohmann::json toJson() const; };

// ---------------------------------------------------------------- Splines: a smooth path (Catmull-Rom) through points, measured along its length
struct SplinePath { std::vector<glm::vec3> s; std::vector<float> d; float len = 0; bool closed = false;
  glm::vec3 at(float dist, glm::vec3* tangent = nullptr) const;   // the place this far along it (wraps when closed)
  float nearest(const glm::vec3& p) const; };                      // how far along it the nearest place to p is
SplinePath splinePath(const std::vector<glm::vec3>& pts, bool closed, int perSegment = 16);
// a road laid along a path: a strip Width wide (flat across), its picture repeating along it every Width metres
void splineStrip(const SplinePath& p, float width, std::vector<glm::vec3>& pos, std::vector<glm::vec3>& nrm, std::vector<glm::vec2>& uv, std::vector<unsigned>& idx);

// ---------------------------------------------------------------- conditions
// a small expression over named values: speed > 0.5 && !crouch, distance < 8 || seesPlayer, health <= 30, mode == 2
// names are looked up with get (unknown = 0); true / false; + - * / ( ) ! && || == != < <= > >=
float evalExpr(const std::string& expr, const std::function<float(const std::string&)>& get, std::string* err = nullptr);
inline bool evalCond(const std::string& expr, const std::function<float(const std::string&)>& get, std::string* err = nullptr) { return expr.empty() || evalExpr(expr, get, err) != 0; }

// ---------------------------------------------------------------- Data Tables
// { "columns": ["Name", "Damage", ...], "rows": { "Pistol": { "Damage": 25, ... }, ... } }
nlohmann::json tableFromCsv(const std::string& csv);   // the first line names the columns, the first column names the row
std::string tableToCsv(const nlohmann::json& t);
}
