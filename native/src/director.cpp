// The director: Level Sequences (cinematics), Behavior Trees (AI), animation State Machines, Data Tables - see director.h
#include "director.h"
#include "game.h"
#include "log.h"
#include "arabic.h"
#include "ui.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cctype>
#include <sstream>
#include <random>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace pge {
using json = nlohmann::json;

static glm::vec3 v3(const json& a, glm::vec3 d = glm::vec3(0)) {
  if (a.is_array() && a.size() == 3 && a[0].is_number() && a[1].is_number() && a[2].is_number()) return {a[0].get<float>(), a[1].get<float>(), a[2].get<float>()};
  return d;
}
static json j3(const glm::vec3& v) { return json::array({v.x, v.y, v.z}); }
static glm::vec3 hexToVec(const std::string& h) { unsigned v = 0xffffff; if (h.size() == 7 && h[0] == '#') v = (unsigned)std::strtoul(h.c_str() + 1, nullptr, 16); return {((v >> 16) & 255) / 255.f, ((v >> 8) & 255) / 255.f, (v & 255) / 255.f}; }
static std::string vecToHex(const glm::vec3& c) { char b[8]; std::snprintf(b, sizeof b, "#%02x%02x%02x", (int)std::lround(glm::clamp(c.r, 0.f, 1.f) * 255), (int)std::lround(glm::clamp(c.g, 0.f, 1.f) * 255), (int)std::lround(glm::clamp(c.b, 0.f, 1.f) * 255)); return b; }

// ================================================================= Sequencer: data
const char* SEQ_TRACK_TYPES[] = {"Transform", "Visibility", "Animation", "Camera", "Event", "Fade", "Subtitle", "Sound"};
const int SEQ_TRACK_TYPE_COUNT = 8;
bool seqTrackNeedsActor(const std::string& t) { return t == "Transform" || t == "Visibility" || t == "Animation"; }

Sequence Sequence::fromJson(const json& j) {
  Sequence s; if (!j.is_object()) return s;
  s.length = std::max(0.1f, j.value("length", 10.f)); s.autoPlay = j.value("autoPlay", false); s.loop = j.value("loop", false);
  s.letterbox = j.value("letterbox", true); s.lockPlayer = j.value("lockPlayer", true); s.skippable = j.value("skippable", true);
  if (j.contains("tracks") && j["tracks"].is_array()) for (auto& t : j["tracks"]) { if (!t.is_object()) continue;
    SeqTrack tr; tr.type = t.value("type", std::string("Transform")); tr.actor = t.value("actor", std::string()); tr.muted = t.value("muted", false);
    if (t.contains("keys") && t["keys"].is_array()) for (auto& k : t["keys"]) { if (!k.is_object()) continue; SeqKey key;
      key.t = k.value("t", 0.f); key.p = v3(k.value("p", json()), glm::vec3(0)); key.r = v3(k.value("r", json()), glm::vec3(0)); key.s = v3(k.value("s", json()), glm::vec3(1));
      key.v = k.value("v", 0.f); key.on = k.value("on", true); key.str = k.value("str", std::string()); key.ease = std::clamp(k.value("ease", 2), 0, 2);
      key.loop = k.value("loop", false); key.volume = k.value("volume", 1.f); key.blend = k.value("blend", 0.f); tr.keys.push_back(key); }
    s.tracks.push_back(tr); }
  s.sortKeys(); return s;
}
json Sequence::toJson() const {
  json t = json::array();
  for (auto& tr : tracks) { json keys = json::array();
    for (auto& k : tr.keys) { json o = {{"t", k.t}};
      if (tr.type == "Transform") { o["p"] = j3(k.p); o["r"] = j3(k.r); o["s"] = j3(k.s); o["ease"] = k.ease; }
      else if (tr.type == "Visibility") o["on"] = k.on;
      else if (tr.type == "Fade") { o["v"] = k.v; o["ease"] = k.ease; }
      else if (tr.type == "Camera") { o["str"] = k.str; if (k.v > 0) o["v"] = k.v; if (k.blend > 0) o["blend"] = k.blend; }
      else if (tr.type == "Animation") { o["str"] = k.str; o["loop"] = k.loop; if (k.v > 0) o["v"] = k.v; }
      else if (tr.type == "Subtitle") { o["str"] = k.str; o["v"] = k.v; }
      else if (tr.type == "Sound") { o["str"] = k.str; o["volume"] = k.volume; }
      else o["str"] = k.str;
      keys.push_back(o); }
    json o = {{"type", tr.type}, {"keys", keys}}; if (!tr.actor.empty()) o["actor"] = tr.actor; if (tr.muted) o["muted"] = true; t.push_back(o); }
  return {{"length", length}, {"autoPlay", autoPlay}, {"loop", loop}, {"letterbox", letterbox}, {"lockPlayer", lockPlayer}, {"skippable", skippable}, {"tracks", t}};
}
void Sequence::sortKeys() { for (auto& tr : tracks) std::stable_sort(tr.keys.begin(), tr.keys.end(), [](const SeqKey& a, const SeqKey& b) { return a.t < b.t; }); }

int seqKeyAt(const SeqTrack& tr, float t) { int r = -1; for (size_t i = 0; i < tr.keys.size(); i++) if (tr.keys[i].t <= t + 1e-5f) r = (int)i; else break; return r; }
// between keys a and b at u (0..1): step, linear, or smooth (Catmull-Rom through the neighbours: no stops at each key)
template <class F> static auto seqMix(const SeqTrack& tr, float t, F get) -> decltype(get(tr.keys[0])) {
  const auto& K = tr.keys; int i = seqKeyAt(tr, t);
  if (i < 0) return get(K.front()); if (i + 1 >= (int)K.size()) return get(K[i]);
  const SeqKey &a = K[i], &b = K[i + 1]; float span = std::max(1e-5f, b.t - a.t), u = std::clamp((t - a.t) / span, 0.f, 1.f);
  if (a.ease == 0) return get(a);
  if (a.ease == 1) return get(a) + (get(b) - get(a)) * u;
  auto p0 = i > 0 ? get(K[i - 1]) : get(a) * 2.f - get(b), p1 = get(a), p2 = get(b), p3 = i + 2 < (int)K.size() ? get(K[i + 2]) : get(b) * 2.f - get(a);
  if (i == 0) p0 = p1; if (i + 2 >= (int)K.size()) p3 = p2;   // ends ease in / out (no overshoot)
  float u2 = u * u, u3 = u2 * u;
  return (p1 * 2.f + (p2 - p0) * u + (p0 * 2.f - p1 * 5.f + p2 * 4.f - p3) * u2 + (p1 * 3.f - p0 - p2 * 3.f + p3) * u3) * 0.5f;
}
bool seqTransform(const SeqTrack& tr, float t, glm::vec3& p, glm::vec3& r, glm::vec3& s) {
  if (tr.keys.empty()) return false;
  p = seqMix(tr, t, [](const SeqKey& k) { return k.p; }); r = seqMix(tr, t, [](const SeqKey& k) { return k.r; }); s = seqMix(tr, t, [](const SeqKey& k) { return k.s; }); return true;
}
float seqFloat(const SeqTrack& tr, float t) { if (tr.keys.empty()) return 0; return seqMix(tr, t, [](const SeqKey& k) { return k.v; }); }

// ================================================================= Behavior Trees: data
// params: JSON of the settings with their defaults
const BtNodeDef BT_NODES[] = {
  {"Selector", 0, "Selector", "اختيار", "Runs its children from the first until one works (succeeds or is still running). Checks the ones above again every moment: the first that can run wins.", "يجرب أبناءه من الأول لين واحد ينجح. يعيد فحص اللي فوق كل لحظة: أول واحد يقدر يشتغل هو اللي يشتغل.", "{}"},
  {"Sequence", 0, "Sequence", "تسلسل", "Runs its children one after another; stops (fails) when one fails.", "يشغّل أبناءه واحد ورا الثاني، ويوقف (يفشل) لو واحد فشل.", "{}"},
  {"Parallel", 0, "Parallel", "بالتوازي", "Runs all its children at once; done when the first one is done.", "يشغّل كل أبناءه مع بعض، ويخلص لما يخلص أول واحد.", "{}"},
  {"RandomSelector", 0, "Random Selector", "اختيار عشوائي", "Like Selector, in a random order each time it starts.", "مثل الاختيار، بترتيب عشوائي كل مرة.", "{}"},
  {"Condition", 1, "If", "إذا", "Its child runs only while the condition holds (stopped as soon as it doesn't). Without a child: succeeds when it holds.", "ابنه يشتغل بس طول ما الشرط صحيح (يوقف أول ما يصير غلط). بدون ابن: ينجح إذا الشرط صحيح.", R"({"if":"distance < 10"})"},
  {"Inverter", 1, "Inverter", "عكس", "Success becomes failure and failure success.", "النجاح يصير فشل والفشل نجاح.", "{}"},
  {"ForceSuccess", 1, "Force Success", "نجاح دائم", "Always succeeds when its child is done.", "ينجح دائما لما يخلص ابنه.", "{}"},
  {"Repeat", 1, "Loop", "تكرار", "Runs its child again and again (Times 0 = for ever); stops if it fails.", "يشغّل ابنه مرة بعد مرة (Times 0 = للأبد)، ويوقف إذا فشل.", R"({"times":0})"},
  {"Cooldown", 1, "Cooldown", "مهلة", "After its child ran, it can't run again for some seconds (fails meanwhile).", "بعد ما يشتغل ابنه ما يقدر يشتغل مرة ثانية إلا بعد ثواني (يفشل في هالوقت).", R"({"seconds":3})"},
  {"TimeLimit", 1, "Time Limit", "حد الوقت", "Its child fails when it takes longer than this.", "ابنه يفشل لو طوّل أكثر من هالوقت.", R"({"seconds":5})"},
  {"Wait", 2, "Wait", "انتظر", "Waits some seconds (plus or minus Random).", "ينتظر ثواني (زائد أو ناقص Random).", R"({"seconds":1,"random":0})"},
  {"MoveTo", 2, "Move To", "امشِ إلى", "Walks to a target: player, an actor's name, a blackboard key or [x, y, z].", "يمشي لهدف: player اللاعب، اسم ممثل، مفتاح في السبورة، أو [x, y, z].", R"({"target":"player","speed":3.5,"acceptance":1})"},
  {"Chase", 2, "Chase Player", "طارد اللاعب", "Runs after the player; succeeds when it reaches them, fails when they get farther than Give Up.", "يركض ورا اللاعب؛ ينجح لما يوصله، ويفشل إذا بعد أكثر من Give Up.", R"({"speed":5,"acceptance":1.4,"giveUp":25})"},
  {"Patrol", 2, "Patrol", "دورية", "Walks to the next point of a patrol: actors with this tag (or names, comma-separated), in order, round and round.", "يمشي للنقطة الجاية من الدورية: الممثلين اللي لهم هالوسم (أو أسماء بينها فواصل)، بالترتيب ويعيد.", R"({"points":"Waypoint","speed":2,"acceptance":0.6})"},
  {"Wander", 2, "Wander", "تجوّل", "Walks to a random place around where it started.", "يمشي لمكان عشوائي حول المكان اللي بدأ منه.", R"({"radius":8,"speed":1.8})"},
  {"Flee", 2, "Flee", "اهرب", "Runs away from the player until this far.", "يهرب من اللاعب لين يبعد هالمسافة.", R"({"distance":15,"speed":5})"},
  {"LookAt", 2, "Turn To", "التفت إلى", "Turns to face a target (succeeds when facing it).", "يلتفت لهدف (ينجح لما يصير مقابله).", R"({"target":"player","speed":6})"},
  {"PlayAnimation", 2, "Play Animation", "شغّل حركة", "Plays an animation of its model; waits for its end when Wait is on.", "يشغّل حركة من حركات المودل؛ ينتظر نهايتها إذا Wait شغال.", R"({"name":"","loop":false,"wait":true,"speed":1})"},
  {"SetValue", 2, "Set Value", "عيّن قيمة", "Sets a blackboard key to a value (a number, true / false, text, or an expression like alert + 1).", "يحط قيمة في مفتاح بالسبورة (رقم، صح / غلط، نص، أو معادلة مثل alert + 1).", R"({"key":"alert","value":"1"})"},
  {"Event", 2, "Send Event", "أرسل حدث", "Tells the scripts: ai.on(name, fn) runs (attack, shout, open a door ...).", "يبلّغ السكربتات: ai.on(name, fn) يشتغل (هجوم، صراخ، فتح باب ...).", R"({"name":"Attack"})"},
  {"Talk", 2, "Start Dialogue", "ابدأ محادثة", "Starts a Dialogue (the conversation box); waits until it ends when Wait is on.", "يبدأ محادثة (صندوق الكلام)؛ ينتظرها تخلص إذا Wait شغال.", R"({"name":"","wait":true})"},
  {"PlaySequence", 2, "Play Sequence", "شغّل مشهد", "Plays a Level Sequence; waits for it when Wait is on.", "يشغّل مشهد سينمائي؛ ينتظره إذا Wait شغال.", R"({"name":"","wait":true})"},
  {"Log", 2, "Print", "اطبع", "Writes to the console (to see what the AI is doing).", "يكتب في الكونسول (عشان تشوف وش يسوي الذكاء).", R"({"text":"Hello"})"},
  {"Stop", 2, "Stop Moving", "وقف", "Stops walking.", "يوقف المشي.", "{}"},
};
const int BT_NODE_COUNT = (int)(sizeof(BT_NODES) / sizeof(BT_NODES[0]));
const BtNodeDef* btNodeDef(const std::string& t) { for (auto& d : BT_NODES) if (t == d.type) return &d; return nullptr; }

json btNodeToJson(const BtNode& n) {
  json o = {{"type", n.type}}; if (!n.name.empty()) o["name"] = n.name; if (!n.params.empty()) o["params"] = n.params;
  if (!n.kids.empty()) { json k = json::array(); for (auto& c : n.kids) k.push_back(btNodeToJson(c)); o["children"] = k; }
  return o;
}
BtNode btNodeFromJson(const json& j, int& counter) {
  BtNode n; n.id = counter++; if (!j.is_object()) { n.type = "Selector"; return n; }
  n.type = j.value("type", std::string("Selector")); n.name = j.value("name", std::string());
  if (const BtNodeDef* d = btNodeDef(n.type)) { n.params = json::parse(d->params); if (j.contains("params") && j["params"].is_object()) for (auto& [k, v] : j["params"].items()) n.params[k] = v; }
  else if (j.contains("params") && j["params"].is_object()) n.params = j["params"];
  if (j.contains("children") && j["children"].is_array()) for (auto& c : j["children"]) n.kids.push_back(btNodeFromJson(c, counter));
  return n;
}
BehaviorTree BehaviorTree::fromJson(const json& j) {
  BehaviorTree t; int c = 0;
  t.root = btNodeFromJson(j.is_object() && j.contains("root") ? j["root"] : json{{"type", "Selector"}}, c); t.count = c;
  if (j.is_object() && j.contains("blackboard") && j["blackboard"].is_object()) t.blackboard = j["blackboard"];
  return t;
}
json BehaviorTree::toJson() const { return {{"root", btNodeToJson(root)}, {"blackboard", blackboard}}; }

// ================================================================= State machines: data
AnimGraph AnimGraph::fromJson(const json& j) {
  AnimGraph g; if (!j.is_object()) return g;
  if (j.contains("params") && j["params"].is_object()) for (auto& [k, v] : j["params"].items()) g.params[k] = v.is_number() ? v.get<float>() : v.is_boolean() ? (v.get<bool>() ? 1.f : 0.f) : 0.f;
  if (j.contains("states") && j["states"].is_array()) for (auto& s : j["states"]) { if (!s.is_object()) continue; AgState st;
    st.name = s.value("name", std::string("State")); st.anim = s.value("anim", std::string()); st.loop = s.value("loop", true); st.speed = s.value("speed", 1.f);
    st.spaceParam = s.value("spaceParam", std::string());
    if (s.contains("space") && s["space"].is_array()) for (auto& e : s["space"]) if (e.is_array() && e.size() == 2 && e[0].is_string() && e[1].is_number()) st.space.push_back({e[0].get<std::string>(), e[1].get<float>()});
    g.states.push_back(st); }
  if (j.contains("transitions") && j["transitions"].is_array()) for (auto& t : j["transitions"]) { if (!t.is_object()) continue; AgTrans tr;
    tr.from = t.value("from", std::string()); tr.to = t.value("to", std::string()); tr.cond = t.value("if", std::string()); tr.blend = t.value("blend", 0.2f); tr.atEnd = t.value("atEnd", false);
    g.trans.push_back(tr); }
  g.entry = j.value("entry", g.states.empty() ? std::string() : g.states[0].name);
  return g;
}
json AnimGraph::toJson() const {
  json p = json::object(); for (auto& [k, v] : params) p[k] = v;
  json s = json::array(); for (auto& st : states) { json o = {{"name", st.name}, {"anim", st.anim}, {"loop", st.loop}, {"speed", st.speed}};
    if (!st.space.empty()) { json sp = json::array(); for (auto& [a, v] : st.space) sp.push_back(json::array({a, v})); o["space"] = sp; o["spaceParam"] = st.spaceParam; } s.push_back(o); }
  json t = json::array(); for (auto& tr : trans) { json o = {{"from", tr.from}, {"to", tr.to}, {"if", tr.cond}, {"blend", tr.blend}}; if (tr.atEnd) o["atEnd"] = true; t.push_back(o); }
  return {{"params", p}, {"entry", entry}, {"states", s}, {"transitions", t}};
}

// ================================================================= Dialogues: data
Dialogue Dialogue::fromJson(const json& j) {
  Dialogue d; if (!j.is_object()) return d; d.start = j.value("start", std::string()); d.lockPlayer = j.value("lockPlayer", true);
  if (j.contains("speakers") && j["speakers"].is_object()) for (auto& [k, v] : j["speakers"].items()) d.speakers[k] = v.is_string() ? hexToVec(v.get<std::string>()) : glm::vec3(1);
  auto set = [](const json& o) { return o.contains("set") && o["set"].is_object() ? o["set"] : json::object(); };
  if (j.contains("nodes") && j["nodes"].is_array()) for (auto& n : j["nodes"]) { if (!n.is_object()) continue; DlgNode q;
    q.id = n.value("id", std::string()); q.speaker = n.value("speaker", std::string()); q.text = n.value("text", std::string()); q.next = n.value("next", std::string());
    q.event = n.value("event", std::string()); q.cond = n.value("if", std::string()); q.set = set(n); q.wait = n.value("wait", 0.f);
    if (n.contains("choices") && n["choices"].is_array()) for (auto& c : n["choices"]) { if (!c.is_object()) continue; DlgChoice ch;
      ch.text = c.value("text", std::string()); ch.next = c.value("next", std::string()); ch.cond = c.value("if", std::string()); ch.event = c.value("event", std::string()); ch.set = set(c); q.choices.push_back(ch); }
    d.nodes.push_back(q); }
  if (d.start.empty() && !d.nodes.empty()) d.start = d.nodes[0].id;
  return d;
}
json Dialogue::toJson() const {
  json sp = json::object(); for (auto& [k, v] : speakers) sp[k] = vecToHex(v);
  json ns = json::array();
  for (auto& n : nodes) { json o = {{"id", n.id}, {"speaker", n.speaker}, {"text", n.text}};
    if (!n.next.empty()) o["next"] = n.next; if (!n.event.empty()) o["event"] = n.event; if (!n.cond.empty()) o["if"] = n.cond; if (!n.set.empty()) o["set"] = n.set; if (n.wait > 0) o["wait"] = n.wait;
    if (!n.choices.empty()) { json cs = json::array(); for (auto& c : n.choices) { json co = {{"text", c.text}, {"next", c.next}}; if (!c.cond.empty()) co["if"] = c.cond; if (!c.event.empty()) co["event"] = c.event; if (!c.set.empty()) co["set"] = c.set; cs.push_back(co); } o["choices"] = cs; }
    ns.push_back(o); }
  return {{"start", start}, {"lockPlayer", lockPlayer}, {"speakers", sp}, {"nodes", ns}};
}

// ================================================================= Quests: data
Quest Quest::fromJson(const json& j) {
  Quest q; if (!j.is_object()) return q; q.title = j.value("title", std::string()); q.description = j.value("description", std::string()); q.nextQuest = j.value("next", std::string());
  q.autoStart = j.value("autoStart", false); q.ordered = j.value("ordered", true);
  if (j.contains("objectives") && j["objectives"].is_array()) for (auto& o : j["objectives"]) { if (!o.is_object()) continue; QuestObj b;
    b.id = o.value("id", std::string()); b.text = o.value("text", std::string()); b.done = o.value("done", std::string()); b.count = o.value("count", 0); b.countOf = o.value("countOf", std::string()); b.optional = o.value("optional", false);
    q.objectives.push_back(b); }
  return q;
}
json Quest::toJson() const {
  json os = json::array(); for (auto& o : objectives) { json b = {{"id", o.id}, {"text", o.text}, {"done", o.done}}; if (o.count > 0) { b["count"] = o.count; b["countOf"] = o.countOf; } if (o.optional) b["optional"] = true; os.push_back(b); }
  json j = {{"title", title}, {"description", description}, {"autoStart", autoStart}, {"ordered", ordered}, {"objectives", os}}; if (!nextQuest.empty()) j["next"] = nextQuest; return j;
}

// ================================================================= Splines
static glm::vec3 catmull(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float t) {
  float t2 = t * t, t3 = t2 * t; return 0.5f * ((2.f * p1) + (-p0 + p2) * t + (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 + (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3);
}
SplinePath splinePath(const std::vector<glm::vec3>& P, bool closed, int per) {
  SplinePath r; r.closed = closed && P.size() > 2; const int n = (int)P.size(); if (n == 0) return r; if (n == 1) { r.s = {P[0]}; r.d = {0}; return r; }
  auto at = [&](int i) { if (r.closed) return P[((i % n) + n) % n]; if (i < 0) return P[0] * 2.f - P[1]; if (i >= n) return P[n - 1] * 2.f - P[n - 2]; return P[i]; };
  const int segs = r.closed ? n : n - 1;
  for (int i = 0; i < segs; i++) for (int k = 0; k < per; k++) r.s.push_back(catmull(at(i - 1), at(i), at(i + 1), at(i + 2), k / (float)per));
  r.s.push_back(r.closed ? P[0] : P[n - 1]);
  r.d.resize(r.s.size()); r.d[0] = 0; for (size_t i = 1; i < r.s.size(); i++) r.d[i] = r.d[i - 1] + glm::length(r.s[i] - r.s[i - 1]); r.len = r.d.back();
  return r;
}
glm::vec3 SplinePath::at(float dist, glm::vec3* tangent) const {
  if (s.empty()) return glm::vec3(0); if (s.size() == 1 || len <= 1e-6f) { if (tangent) *tangent = glm::vec3(0, 0, 1); return s[0]; }
  if (closed) { dist = std::fmod(dist, len); if (dist < 0) dist += len; } else dist = std::clamp(dist, 0.f, len);
  size_t i = std::upper_bound(d.begin(), d.end(), dist) - d.begin(); if (i == 0) i = 1; if (i >= s.size()) i = s.size() - 1;
  float seg = std::max(1e-6f, d[i] - d[i - 1]), u = std::clamp((dist - d[i - 1]) / seg, 0.f, 1.f);
  if (tangent) { glm::vec3 t = s[i] - s[i - 1]; *tangent = glm::length(t) > 1e-6f ? glm::normalize(t) : glm::vec3(0, 0, 1); }
  return glm::mix(s[i - 1], s[i], u);
}
void splineStrip(const SplinePath& P, float w, std::vector<glm::vec3>& pos, std::vector<glm::vec3>& nrm, std::vector<glm::vec2>& uv, std::vector<unsigned>& idx) {
  pos.clear(); nrm.clear(); uv.clear(); idx.clear(); if (P.s.size() < 2 || w <= 0) return;
  for (size_t i = 0; i < P.s.size(); i++) { glm::vec3 t = i + 1 < P.s.size() ? P.s[i + 1] - P.s[i] : P.s[i] - P.s[i - 1]; if (i > 0 && i + 1 < P.s.size()) t = P.s[i + 1] - P.s[i - 1];
    glm::vec3 side = glm::cross(glm::vec3(0, 1, 0), t); side = glm::length(side) > 1e-6f ? glm::normalize(side) : glm::vec3(1, 0, 0);
    glm::vec3 n = glm::normalize(glm::cross(t, side)); if (n.y < 0) n = -n; glm::vec3 lift = n * 0.02f;   // a little over the ground: no flicker
    pos.push_back(P.s[i] - side * (w * 0.5f) + lift); pos.push_back(P.s[i] + side * (w * 0.5f) + lift); nrm.push_back(n); nrm.push_back(n);
    uv.push_back({0, P.d[i] / w}); uv.push_back({1, P.d[i] / w});
    if (i > 0) { unsigned a = (unsigned)(i - 1) * 2, b = a + 1, c = a + 2, d = a + 3; idx.insert(idx.end(), {a, c, b, b, c, d}); } }
}
float SplinePath::nearest(const glm::vec3& p) const {
  float best = 1e30f, bd = 0; for (size_t i = 1; i < s.size(); i++) { glm::vec3 a = s[i - 1], b = s[i], ab = b - a; float L2 = glm::dot(ab, ab), u = L2 > 0 ? std::clamp(glm::dot(p - a, ab) / L2, 0.f, 1.f) : 0;
    float dd = glm::length(a + ab * u - p); if (dd < best) { best = dd; bd = d[i - 1] + u * std::sqrt(L2); } }
  return bd;
}

// ================================================================= expressions
namespace {
struct Expr {
  const std::string& s; size_t i = 0; const std::function<float(const std::string&)>& get; std::string err;
  Expr(const std::string& src, const std::function<float(const std::string&)>& g) : s(src), get(g) {}
  void ws() { while (i < s.size() && std::isspace((unsigned char)s[i])) i++; }
  bool eat(const char* t) { ws(); size_t n = std::strlen(t); if (s.compare(i, n, t) == 0) { i += n; return true; } return false; }
  float primary() {
    ws(); if (i >= s.size()) { if (err.empty()) err = "the expression ends too soon"; return 0; }
    if (eat("(")) { float v = orx(); if (!eat(")") && err.empty()) err = "a ) is missing"; return v; }
    if (eat("!")) return primary() == 0 ? 1.f : 0.f;
    if (eat("-")) return -primary();
    char c = s[i];
    if (std::isdigit((unsigned char)c) || c == '.') { size_t st = i; while (i < s.size() && (std::isdigit((unsigned char)s[i]) || s[i] == '.')) i++; return (float)std::atof(s.substr(st, i - st).c_str()); }
    if (std::isalpha((unsigned char)c) || c == '_' || (unsigned char)c >= 0x80) { size_t st = i; while (i < s.size() && (std::isalnum((unsigned char)s[i]) || s[i] == '_' || s[i] == '.' || (unsigned char)s[i] >= 0x80)) i++;
      std::string n = s.substr(st, i - st); if (n == "true") return 1; if (n == "false") return 0; return get(n); }
    if (err.empty()) err = std::string("unexpected '") + c + "'"; i++; return 0;
  }
  float mul() { float v = primary(); for (;;) { if (eat("*")) v *= primary(); else if (eat("/")) { float d = primary(); v = d != 0 ? v / d : 0; } else if (eat("%")) { float d = primary(); v = d != 0 ? std::fmod(v, d) : 0; } else return v; } }
  float add() { float v = mul(); for (;;) { if (eat("+")) v += mul(); else if (eat("-")) v -= mul(); else return v; } }
  float cmp() { float v = add(); for (;;) {
      if (eat("<=")) v = v <= add(); else if (eat(">=")) v = v >= add(); else if (eat("==")) v = std::abs(v - add()) < 1e-5f; else if (eat("!=")) v = std::abs(v - add()) >= 1e-5f;
      else if (eat("<")) v = v < add(); else if (eat(">")) v = v > add(); else return v; } }
  float andx() { float v = cmp(); while (eat("&&") || eat("and")) { float b = cmp(); v = (v != 0 && b != 0) ? 1.f : 0.f; } return v; }
  float orx() { float v = andx(); while (eat("||") || eat("or")) { float b = andx(); v = (v != 0 || b != 0) ? 1.f : 0.f; } return v; }
};
}
float evalExpr(const std::string& expr, const std::function<float(const std::string&)>& get, std::string* err) {
  Expr e(expr, get); float v = e.orx(); e.ws(); if (e.i < expr.size() && e.err.empty()) e.err = "unexpected '" + expr.substr(e.i, 12) + "'";
  if (err) *err = e.err; return e.err.empty() ? v : 0;
}

// ================================================================= Data Tables
static std::vector<std::vector<std::string>> csvRows(const std::string& s) {
  std::vector<std::vector<std::string>> rows; std::vector<std::string> row; std::string cell; bool q = false;
  for (size_t i = 0; i <= s.size(); i++) { char c = i < s.size() ? s[i] : '\n';
    if (q) { if (c == '"') { if (i + 1 < s.size() && s[i + 1] == '"') { cell += '"'; i++; } else q = false; } else cell += c; continue; }
    if (c == '"') q = true; else if (c == ',' || c == ';' || c == '\t') { row.push_back(cell); cell.clear(); }
    else if (c == '\n' || c == '\r') { if (c == '\r' && i + 1 < s.size() && s[i + 1] == '\n') i++; row.push_back(cell); cell.clear(); bool empty = true; for (auto& x : row) if (!x.empty()) empty = false; if (!empty) rows.push_back(row); row.clear(); }
    else cell += c; }
  return rows;
}
json tableFromCsv(const std::string& csv) {
  auto rows = csvRows(csv); json t = {{"columns", json::array()}, {"rows", json::object()}}; if (rows.empty()) return t;
  for (auto& c : rows[0]) t["columns"].push_back(c);
  for (size_t r = 1; r < rows.size(); r++) { if (rows[r].empty() || rows[r][0].empty()) continue; json o = json::object();
    for (size_t c = 1; c < rows[0].size(); c++) { std::string v = c < rows[r].size() ? rows[r][c] : ""; char* end = nullptr; double d = std::strtod(v.c_str(), &end);
      if (!v.empty() && end && *end == 0) o[rows[0][c]] = d; else if (v == "true" || v == "false") o[rows[0][c]] = v == "true"; else o[rows[0][c]] = v; }
    t["rows"][rows[r][0]] = o; }
  return t;
}
std::string tableToCsv(const json& t) {
  auto esc = [](std::string s) { if (s.find_first_of(",\"\n;") == std::string::npos) return s; std::string o = "\""; for (char c : s) { if (c == '"') o += '"'; o += c; } return o + "\""; };
  std::vector<std::string> cols; if (t.contains("columns") && t["columns"].is_array()) for (auto& c : t["columns"]) if (c.is_string()) cols.push_back(c);
  std::string out; for (size_t i = 0; i < cols.size(); i++) out += (i ? "," : "") + esc(cols[i]); out += "\n";
  if (t.contains("rows") && t["rows"].is_object()) for (auto& [name, row] : t["rows"].items()) { out += esc(name);
    for (size_t c = 1; c < cols.size(); c++) { out += ","; if (!row.contains(cols[c])) continue; const json& v = row[cols[c]];
      out += esc(v.is_string() ? v.get<std::string>() : v.is_number_integer() ? std::to_string(v.get<long long>()) : v.is_number() ? json(v).dump() : v.is_boolean() ? (v.get<bool>() ? "true" : "false") : v.dump()); }
    out += "\n"; }
  return out;
}

// ================================================================= the game: running them
static std::mt19937& rng() { static std::mt19937 r(12345); return r; }
static float frand() { return std::uniform_real_distribution<float>(0.f, 1.f)(rng()); }

void Game::directorStart() {
  wbinds_.clear();
  seqRuns_.clear(); seqCam_.clear(); seqSub_.clear(); seqFade_ = 0; seqFov_ = 0; seqLetterbox_ = seqLock_ = false; btRuns_.clear(); agRuns_.clear(); dlg_.reset(); dlgVars_ = json::object(); follows_.clear(); quests_.clear(); questToast_.clear();
  for (auto& [name, j] : project_.sequences) if (j.value("autoPlay", false)) seqPlay(name, json::object());
  for (auto& [name, j] : project_.quests) if (j.value("autoStart", false)) questStart(name);
  waters_.clear(); for (auto& op : objs_) if (op->a.type == "WaterBody") waters_.push_back(op.get());
  for (auto& op : objs_) { Obj& o = *op;
    if (!o.a.behavior.empty()) btRun(o, o.a.behavior);
    if (!o.a.animGraph.empty()) agRun(o, o.a.animGraph); }
}
// an actor named by a script / a track: its id, or its name
static std::string resolveId(Game& g, const std::string& s) { if (s.empty() || s == "@player") return s; if (g.exists(s)) return s; return g.find(s); }

// ---------------------------------------------------------------- Sequencer
bool Game::seqPlay(const std::string& name, const json& opts) {
  auto it = project_.sequences.find(name); if (it == project_.sequences.end()) { logMsg("warning: no Level Sequence \"" + name + "\"", LogKind::Warn); return false; }
  seqRuns_.erase(std::remove_if(seqRuns_.begin(), seqRuns_.end(), [&](const SeqRun& r) { return r.name == name; }), seqRuns_.end());
  SeqRun r; r.name = name; r.seq = Sequence::fromJson(it->second); r.startCam = camSet_ ? camW_ : glm::mat4(1); r.rate = opts.value("rate", 1.f); r.loop = opts.value("loop", r.seq.loop);
  r.t = std::clamp(opts.value("from", 0.0), 0.0, (double)r.seq.length);
  for (auto& tr : r.seq.tracks) if (!tr.actor.empty()) tr.actor = resolveId(*this, tr.actor);
  if (opts.contains("lockPlayer")) r.seq.lockPlayer = opts.value("lockPlayer", true);
  seqApply(r, r.t - 1e-4, r.t); seqRuns_.push_back(std::move(r)); return true;
}
static void fire(ScriptHost* s, const std::string& kind, const std::string& name, const std::string& extra) {
  if (!s) return; std::string r = s->eval("__dirFire(" + json(kind).dump() + "," + json(name).dump() + "," + json(extra).dump() + ")");
  if (!r.empty() && r[0] == '!') logMsg("error: " + kind + " \"" + name + "\": " + r.substr(1), LogKind::Error);
}
// the tracks at time `to`; what happens once (events, sounds, animations starting) when its key is in (from, to]
void Game::seqApply(SeqRun& r, double from, double to) {
  float t = (float)to;
  for (auto& tr : r.seq.tracks) { if (tr.muted || tr.keys.empty()) continue;
    Obj* o = tr.actor.empty() ? nullptr : get(tr.actor);
    if (tr.type == "Transform" && o) { glm::vec3 p, rr, s; if (seqTransform(tr, t, p, rr, s)) { o->p = p; o->r = glm::radians(rr); o->s = s; } continue; }
    if (tr.type == "Visibility" && o) { int k = seqKeyAt(tr, t); if (k >= 0) o->visible = tr.keys[k].on; continue; }
    for (auto& k : tr.keys) { if (!(k.t > from && k.t <= to)) continue;
      if (tr.type == "Animation" && o) { json a = {{"name", k.str}, {"loop", k.loop}, {"blend", 0.2}}; if (k.v > 0) a["speed"] = k.v; animation(o->a.id, "play", a.dump()); }
      else if (tr.type == "Event") fire(scripts_.get(), "seq", k.str, r.name);
      else if (tr.type == "Sound" && !k.str.empty()) { if (Audio* au = audio()) { std::string why; if (au->play(k.str, json{{"volume", k.volume}}, &why) < 0 && !why.empty()) logMsg("warning: sequence " + r.name + ": " + why, LogKind::Warn); } } }
  }
}
// bindings (a Widget Blueprint's "bind": {text: "Coins: {coins}", value: "health * 100", visible: "hasKey"}): each frame, from the story's values
void Game::widgetBinds() {
  if (!ui_ || wbinds_.empty()) return;
  auto num = [&](const std::string& e) { std::string err; float v = evalExpr(e, [&](const std::string& q) { return dlgValue(q); }, &err); return err.empty() ? v : 0.f; };
  auto fmt = [](float v) { char b[32]; if (std::fabs(v - std::round(v)) < 1e-4f) std::snprintf(b, sizeof b, "%lld", (long long)std::llround(v)); else std::snprintf(b, sizeof b, "%.2f", v); return std::string(b); };
  for (size_t i = 0; i < wbinds_.size();) { WBind& b = wbinds_[i]; if (!ui_->exists(b.id)) { wbinds_.erase(wbinds_.begin() + i); continue; }
    json v;
    if (b.prop == "text" || b.prop == "label" || b.prop == "title" || b.prop == "placeholder") {   // text: {expression} parts filled in
      std::string out; size_t a = 0; while (a < b.expr.size()) { size_t o = b.expr.find('{', a); if (o == std::string::npos) { out += b.expr.substr(a); break; }
        size_t c = b.expr.find('}', o); if (c == std::string::npos) { out += b.expr.substr(a); break; } out += b.expr.substr(a, o - a); out += fmt(num(b.expr.substr(o + 1, c - o - 1))); a = c + 1; }
      v = out; }
    else if (b.prop == "visible" || b.prop == "disabled") v = num(b.expr) != 0;
    else v = num(b.expr);
    if (v != b.last) { b.last = v; ui_->set(b.id, json{{b.prop, v}}); }
    i++; }
}
void Game::directorFrame(float dt) {
  widgetBinds();
  // sequences: on, the camera cuts, the screen
  bool skip = pressed("Space") || pressed("Enter") || pressed("PadA");
  seqCam_.clear(); seqSub_.clear(); seqFade_ = 0; seqFov_ = 0; seqLetterbox_ = seqLock_ = false;
  for (size_t i = 0; i < seqRuns_.size(); i++) { SeqRun& r = seqRuns_[i]; if (r.done) continue;
    double from = r.t; if (!r.paused) r.t += dt * r.rate;
    if (r.seq.skippable && r.seq.lockPlayer && skip && !r.loop && time_ > 0.3) r.t = r.seq.length;   // skipping: to the end (what happens on the way still happens)
    if (r.t >= r.seq.length) { if (r.loop) { seqApply(r, from, r.seq.length); from = -1e-4; r.t = std::fmod(r.t, (double)r.seq.length); } else { r.t = r.seq.length; r.done = true; } }
    if (r.t < 0) { if (r.loop) r.t += r.seq.length; else { r.t = 0; r.done = true; } }
    if (r.rate >= 0) seqApply(r, from, r.t); else seqApply(r, r.t, r.t);
    if (r.done) { fire(scripts_.get(), "end", r.name, ""); continue; }
    float t = (float)r.t;
    for (auto& tr : r.seq.tracks) { if (tr.muted || tr.keys.empty()) continue; int k = seqKeyAt(tr, t);
      if (tr.type == "Camera" && k >= 0 && !tr.keys[k].str.empty()) { std::string id = resolveId(*this, tr.keys[k].str); if (Obj* co = get(id)) { seqCam_ = id; seqFov_ = tr.keys[k].v;
          auto pose = [&](Obj* c) { glm::mat4 W = world(*c); for (int i = 0; i < 3; i++) { float l = glm::length(glm::vec3(W[i])); if (l > 1e-6f) W[i] /= l; } return W; };
          glm::mat4 to = pose(co); const SeqKey& key = tr.keys[k]; float u = key.blend > 0 ? std::clamp((t - key.t) / key.blend, 0.f, 1.f) : 1.f;
          if (u < 1) { glm::mat4 from = r.startCam; if (k > 0) { if (Obj* pc = get(resolveId(*this, tr.keys[k - 1].str))) from = pose(pc); }   // glide from the camera before (or the player's)
            u = u * u * (3 - 2 * u); glm::quat qa = glm::quat_cast(glm::mat3(from)), qb = glm::quat_cast(glm::mat3(to)); glm::mat4 m = glm::mat4_cast(glm::slerp(qa, qb, u));
            m[3] = glm::vec4(glm::mix(glm::vec3(from[3]), glm::vec3(to[3]), u), 1); to = m; }
          seqCamW_ = to; } }
      else if (tr.type == "Fade") seqFade_ = std::max(seqFade_, std::clamp(seqFloat(tr, t), 0.f, 1.f));
      else if (tr.type == "Subtitle" && k >= 0) { const SeqKey& key = tr.keys[k]; bool on = key.v > 0 ? t < key.t + key.v : (k + 1 >= (int)tr.keys.size() || t < tr.keys[k + 1].t); if (on) seqSub_ = key.str; } }
    if (r.seq.letterbox && r.seq.lockPlayer) seqLetterbox_ = true;
    if (r.seq.lockPlayer) seqLock_ = true; }
  seqRuns_.erase(std::remove_if(seqRuns_.begin(), seqRuns_.end(), [](const SeqRun& r) { return r.done; }), seqRuns_.end());

  // behavior trees: a few times a second is enough to think; tasks that move go on in between
  for (auto& [id, r] : btRuns_) { Obj* o = get(id); if (!o || !r.on || !r.bt) continue;
    if (time_ < r.next) continue; float step = (float)std::max(dt, (float)(time_ - (r.next - 0.05))); r.next = time_ + 0.05;
    r.task.clear(); int s = btTick(*o, r, r.bt->root, step); if (s != 0) btReset(*o, r, r.bt->root); }
  agFrame(dt);
  followFrame(dt);
  dlgFrame(dt);
  questFrame();
  if (dlg_ && dlg_->d->lockPlayer) seqLock_ = true;   // talking: the player stands (the camera stays theirs)
}
bool Game::seqCamera(glm::vec3& pos, glm::mat4& view) const {
  if (seqCam_.empty() || !get(seqCam_)) return false;
  pos = glm::vec3(seqCamW_[3]); view = glm::inverse(seqCamW_); return true;
}
void Game::drawDirectorHud(ImDrawList* dl, float x, float y, float w, float h) const {
  if (seqLetterbox_) { float bar = h * 0.11f; dl->AddRectFilled({x, y}, {x + w, y + bar}, IM_COL32(0, 0, 0, 255)); dl->AddRectFilled({x, y + h - bar}, {x + w, y + h}, IM_COL32(0, 0, 0, 255)); }
  if (!seqSub_.empty()) { ImGuiIO& io = ImGui::GetIO(); ImFont* f = io.Fonts->Fonts.Size > 1 ? io.Fonts->Fonts[1] : io.Fonts->Fonts[0];
    std::string t = visualText(seqSub_); float sz = std::clamp(h * 0.035f, 18.f, 34.f); ImVec2 s = f->CalcTextSizeA(sz, w * 0.85f, w * 0.85f, t.c_str());
    ImVec2 p(x + (w - s.x) / 2, y + h * (seqLetterbox_ ? 0.89f : 0.86f) - s.y - 8);
    dl->AddText(f, sz, {p.x + 2, p.y + 2}, IM_COL32(0, 0, 0, 200), t.c_str(), nullptr, w * 0.85f); dl->AddText(f, sz, p, IM_COL32(255, 255, 255, 255), t.c_str(), nullptr, w * 0.85f); }
  if (seqFade_ > 0.001f) dl->AddRectFilled({x, y}, {x + w, y + h}, IM_COL32(0, 0, 0, (int)(255 * seqFade_)));
  drawQuests(dl, x, y, w, h);
  drawDialogue(dl, x, y, w, h);
  bool canSkip = false; for (auto& r : seqRuns_) if (r.seq.skippable && r.seq.lockPlayer && !r.loop) canSkip = true;
  if (canSkip) { const char* t = "Space: skip"; ImFont* f = ImGui::GetIO().Fonts->Fonts[0]; ImVec2 s = f->CalcTextSizeA(16, 1e9f, 0, t); dl->AddText(f, 16, {x + w - s.x - 18, y + h - s.y - 14}, IM_COL32(255, 255, 255, 120), t); }
}
bool Game::sequencePlaying(const std::string& name) const { for (auto& r : seqRuns_) if (!r.done && (name.empty() || r.name == name)) return true; return false; }
double Game::sequenceTime(const std::string& name) const { for (auto& r : seqRuns_) if (r.name == name) return r.t; return -1; }

// ---------------------------------------------------------------- Behavior Trees
// status: 0 running, 1 success, 2 failure
bool Game::btRun(Obj& o, const std::string& tree) {
  auto it = project_.behaviors.find(tree); if (it == project_.behaviors.end()) { logMsg("warning: " + o.a.name + ": no Behavior Tree \"" + tree + "\"", LogKind::Warn); return false; }
  if (btRuns_.count(o.a.id)) { BtRun& old = btRuns_[o.a.id]; if (old.bt) btReset(o, old, old.bt->root); }
  BtRun r; r.tree = tree; r.bt = std::make_shared<BehaviorTree>(BehaviorTree::fromJson(it->second)); r.bb = r.bt->blackboard; r.mem.assign(r.bt->count, BtMem()); r.status.assign(r.bt->count, -1); r.home = o.p;
  btRuns_[o.a.id] = std::move(r); return true;
}
float Game::btValue(Obj& o, BtRun& r, const std::string& n) {
  if (r.bb.contains(n)) { const json& v = r.bb[n]; if (v.is_number()) return v.get<float>(); if (v.is_boolean()) return v.get<bool>() ? 1.f : 0.f; if (v.is_string()) return v.get<std::string>().empty() ? 0.f : 1.f; return v.is_null() ? 0.f : 1.f; }
  glm::vec3 pp = playerPos(), me = o.p;
  if (n == "distance") return glm::length(pp - me);
  if (n == "home") return glm::length(glm::vec2(o.p.x - r.home.x, o.p.z - r.home.z));
  if (n == "moving") return o.walk.active ? 1.f : 0.f;
  if (n == "time") return (float)time_;
  if (n == "random") return frand();
  if (n == "playerHeight") return pp.y - me.y;
  if (n == "seesPlayer" || n == "hearsPlayer") {
    float range = r.bb.value("sightRange", 18.f), d = glm::length(pp - me);
    if (n == "hearsPlayer") { float hr = r.bb.value("hearRange", 6.f); return d < hr * (running_ ? 1.6f : sneaking_ ? 0.4f : 1.f) ? 1.f : 0.f; }
    if (d > range || player_ == NO_BODY) return 0;
    glm::vec3 fwd(std::sin(o.r.y), 0, std::cos(o.r.y)), to = pp - me; to.y = 0; float half = glm::radians(r.bb.value("sightAngle", 120.f) * 0.5f);
    if (glm::length(to) > 0.3f && glm::dot(glm::normalize(to), fwd) < std::cos(half)) return 0;
    glm::vec3 eye = me + glm::vec3(0, std::max(0.6f, o.walk.foot + 0.6f), 0); Physics::Hit h;
    std::vector<uint32_t> ign = {player_}; if (o.body != NO_BODY) ign.push_back(o.body);
    return phys_->rayCastIgnoring(eye, pp + glm::vec3(0, 0.5f, 0), h, ign) ? 0.f : 1.f; }
  return dlgValue(n);   // the story's values (dialogues, quests, story.set)
}
bool Game::btTarget(Obj& o, BtRun& r, const json& t, glm::vec3& out, std::string* actor) {
  if (t.is_array()) { out = v3(t, o.p); return true; }
  if (!t.is_string()) return false; std::string s = t;
  if (s == "player" || s == "@player") { out = playerPos() - glm::vec3(0, 0.9f, 0); if (actor) *actor = "@player"; return true; }
  if (r.bb.contains(s)) return btTarget(o, r, r.bb[s], out, actor);
  if (s == "home") { out = r.home; return true; }
  std::string id = resolveId(*this, s); if (id.empty() || !get(id)) return false; out = worldPos(id); if (actor) *actor = id; return true;
}
void Game::btReset(Obj& o, BtRun& r, const BtNode& n) {
  if (n.id < 0 || n.id >= (int)r.mem.size()) return;
  BtMem& m = r.mem[n.id]; double cool = m.cool; bool wasRunning = m.started;
  if (wasRunning && (n.type == "MoveTo" || n.type == "Chase" || n.type == "Patrol" || n.type == "Wander" || n.type == "Flee") && o.walk.active) nav(o.a.id, "stop", "");
  int child = m.child; m = BtMem(); m.cool = cool; if (n.type == "Patrol") m.child = child;   // a patrol goes on from where it was
  r.status[n.id] = -1; for (auto& k : n.kids) btReset(o, r, k);
}
int Game::btTick(Obj& o, BtRun& r, const BtNode& n, float dt) {
  BtMem& m = r.mem[n.id]; const json& P = n.params; int s = 2;
  auto num = [&](const char* k, float d) { if (!P.contains(k)) return d; const json& v = P[k]; if (v.is_number()) return v.get<float>(); if (v.is_string()) return evalExpr(v.get<std::string>(), [&](const std::string& x) { return btValue(o, r, x); }); return d; };
  auto str = [&](const char* k) { return P.contains(k) && P[k].is_string() ? P[k].get<std::string>() : std::string(); };
  bool first = !m.started; m.started = true;
  // walking somewhere: started once, then watched
  auto walk = [&](const json& mv) -> int {
    if (first) { m.t0 = time_; if (nav(o.a.id, "move", mv.dump()) != "1") return 2; return 0; }
    if (o.walk.active) return 0; return o.walk.result == "success" ? 1 : 2; };
  const std::string& T = n.type;
  if (T == "Selector" || T == "RandomSelector") {
    if (first && T == "RandomSelector") { m.order.resize(n.kids.size()); for (size_t i = 0; i < n.kids.size(); i++) m.order[i] = (int)i; std::shuffle(m.order.begin(), m.order.end(), rng()); }
    auto at = [&](size_t i) { return T == "RandomSelector" && i < m.order.size() ? (size_t)m.order[i] : i; };
    s = 2; size_t start = T == "Selector" ? 0 : (size_t)m.child;   // a Selector checks the branches above the running one again (they take over)
    for (size_t i = start; i < n.kids.size(); i++) { const BtNode& k = n.kids[at(i)];
      int ks = btTick(o, r, k, dt);
      if (ks == 2) { btReset(o, r, k); continue; }
      if ((int)i != m.child && m.child < (int)n.kids.size()) btReset(o, r, n.kids[at(m.child)]);   // the one that was running stops
      m.child = (int)i; s = ks; break; }
    if (s != 0) m.child = 0;
  }
  else if (T == "Sequence") { s = 1;
    while (m.child < (int)n.kids.size()) { int ks = btTick(o, r, n.kids[m.child], dt); if (ks == 0) { s = 0; break; } if (ks == 2) { s = 2; break; } m.child++; }
    if (s != 0) m.child = 0; }
  else if (T == "Parallel") { s = 1; if (!n.kids.empty()) { s = btTick(o, r, n.kids[0], dt); for (size_t i = 1; i < n.kids.size(); i++) { int ks = btTick(o, r, n.kids[i], dt); if (ks != 0) btReset(o, r, n.kids[i]); }
      if (s != 0) for (size_t i = 1; i < n.kids.size(); i++) btReset(o, r, n.kids[i]); } }
  else if (T == "Condition") { std::string e = str("if"), err; bool ok = evalCond(e, [&](const std::string& x) { return btValue(o, r, x); }, &err);
    if (!err.empty() && first) logMsg("warning: " + o.a.name + ": Behavior Tree condition \"" + e + "\": " + err, LogKind::Warn);
    if (!ok) { for (auto& k : n.kids) btReset(o, r, k); s = 2; } else s = n.kids.empty() ? 1 : btTick(o, r, n.kids[0], dt); }
  else if (T == "Inverter") { s = n.kids.empty() ? 2 : btTick(o, r, n.kids[0], dt); if (s) s = s == 1 ? 2 : 1; }
  else if (T == "ForceSuccess") { s = n.kids.empty() ? 1 : btTick(o, r, n.kids[0], dt); if (s) s = 1; }
  else if (T == "Repeat") { int times = (int)num("times", 0); s = 0;
    if (!n.kids.empty()) { int ks = btTick(o, r, n.kids[0], dt); if (ks == 2) s = 2; else if (ks == 1) { btReset(o, r, n.kids[0]); m.count++; if (times > 0 && m.count >= times) s = 1; } } else s = 1; }
  else if (T == "Cooldown") { if (time_ < m.cool) s = 2; else { s = n.kids.empty() ? 1 : btTick(o, r, n.kids[0], dt); if (s != 0) { double c = time_ + num("seconds", 3); m.cool = c; } } }
  else if (T == "TimeLimit") { if (first) m.t0 = time_; if (time_ - m.t0 > num("seconds", 5)) { for (auto& k : n.kids) btReset(o, r, k); s = 2; } else s = n.kids.empty() ? 1 : btTick(o, r, n.kids[0], dt); }
  else if (T == "Wait") { if (first) { float rnd = num("random", 0); m.wait = std::max(0.f, num("seconds", 1) + (rnd > 0 ? (frand() * 2 - 1) * rnd : 0)); m.t0 = time_; } s = time_ - m.t0 >= m.wait ? 1 : 0; }
  else if (T == "MoveTo") { glm::vec3 g; std::string act; json tgt = P.value("target", json("player"));
    if (first && !btTarget(o, r, tgt, g, &act)) s = 2;
    else { json mv = {{"speed", num("speed", 3.5f)}, {"acceptance", num("acceptance", 1)}}; if (act == "@player") mv["player"] = true; else if (!act.empty()) mv["actor"] = act; else { mv["x"] = g.x; mv["y"] = g.y; mv["z"] = g.z; } s = walk(mv); } }
  else if (T == "Chase") { float d = glm::length(playerPos() - o.p);
    if (d > num("giveUp", 25)) s = 2; else s = walk(json{{"player", true}, {"speed", num("speed", 5)}, {"acceptance", num("acceptance", 1.4f)}}); }
  else if (T == "Patrol") { std::vector<std::string> pts; std::string spec = str("points");
    for (auto& id : findAll(spec)) pts.push_back(id);
    if (pts.empty()) { std::stringstream ss(spec); std::string part; while (std::getline(ss, part, ',')) { while (!part.empty() && part.front() == ' ') part.erase(0, 1); while (!part.empty() && part.back() == ' ') part.pop_back(); std::string id = resolveId(*this, part); if (!id.empty() && get(id)) pts.push_back(id); } }
    else std::sort(pts.begin(), pts.end(), [&](const std::string& a, const std::string& b) { Obj* A = get(a); Obj* B = get(b); return (A ? A->a.name : a) < (B ? B->a.name : b); });
    std::vector<glm::vec3> splinePts;   // one Spline actor named: walk its points
    if (pts.size() == 1) if (Obj* sp = get(pts[0])) if (sp->a.type == "Spline") { glm::mat4 W = world(*sp); for (auto& p : sp->a.spline.points) splinePts.push_back(glm::vec3(W * glm::vec4(p, 1))); }
    if (!splinePts.empty()) { int idx = m.child % (int)splinePts.size(); glm::vec3 g = splinePts[idx];
      s = walk(json{{"x", g.x}, {"y", g.y}, {"z", g.z}, {"speed", num("speed", 2)}, {"acceptance", num("acceptance", 0.6f)}}); if (s == 1) m.child = (idx + 1) % (int)splinePts.size(); }
    else if (pts.empty()) { if (first) logMsg("warning: " + o.a.name + ": Patrol: no actors with the tag or name \"" + spec + "\"", LogKind::Warn); s = 2; }
    else { int idx = m.child % (int)pts.size(); glm::vec3 g = worldPos(pts[idx]);
      s = walk(json{{"x", g.x}, {"y", g.y}, {"z", g.z}, {"speed", num("speed", 2)}, {"acceptance", num("acceptance", 0.6f)}});
      if (s == 1) m.child = (idx + 1) % (int)pts.size(); } }
  else if (T == "Wander") { if (first) { float rad = num("radius", 8), a = frand() * 6.2831853f, d = rad * std::sqrt(frand()); m.goal = r.home + glm::vec3(std::cos(a) * d, 0, std::sin(a) * d); }
    s = walk(json{{"x", m.goal.x}, {"y", m.goal.y}, {"z", m.goal.z}, {"speed", num("speed", 1.8f)}, {"acceptance", 0.8}}); }
  else if (T == "Flee") { glm::vec3 pp = playerPos(), away = o.p - pp; away.y = 0; float far = num("distance", 15);
    if (glm::length(away) >= far) s = 1;
    else { if (first) { glm::vec3 dir = glm::length(away) > 0.1f ? glm::normalize(away) : glm::vec3(1, 0, 0); m.goal = o.p + dir * (far - glm::length(away) + 2.f); }
      s = walk(json{{"x", m.goal.x}, {"y", m.goal.y}, {"z", m.goal.z}, {"speed", num("speed", 5)}, {"acceptance", 1.0}}); if (s == 2 && glm::length(away) > far * 0.6f) s = 1; } }
  else if (T == "LookAt") { glm::vec3 g; if (!btTarget(o, r, P.value("target", json("player")), g)) s = 2;
    else { glm::vec3 d = g - o.p; if (glm::length(glm::vec2(d.x, d.z)) < 0.05f) s = 1; else { float want = std::atan2(d.x, d.z), diff = std::remainder(want - o.r.y, 6.2831853f), mx = num("speed", 6) * dt;
        o.r.y += std::clamp(diff, -mx, mx); s = std::abs(diff) < 0.08f ? 1 : 0; } } }
  else if (T == "PlayAnimation") { std::string nm = str("name");
    if (first) { json a = {{"name", nm}, {"loop", P.value("loop", false)}, {"speed", num("speed", 1)}, {"blend", 0.2}}; if (animation(o.a.id, "play", a.dump()) != "1") s = 2; else s = P.value("wait", true) && !P.value("loop", false) ? 0 : 1; }
    else { s = o.anim.playing ? 0 : 1; } }
  else if (T == "SetValue") { std::string key = str("key"); const json v = P.value("value", json(1));
    if (key.empty()) s = 2; else { if (v.is_string()) { std::string e = v, err; float x = evalExpr(e, [&](const std::string& q) { return btValue(o, r, q); }, &err); if (err.empty()) r.bb[key] = x; else r.bb[key] = e; } else r.bb[key] = v; s = 1; } }
  else if (T == "Event") { fire(scripts_.get(), "ai", str("name"), o.a.id); s = 1; }
  else if (T == "Talk") { std::string nm = str("name"); if (first) { s = dlgPlay(nm, "") ? (P.value("wait", true) ? 0 : 1) : 2; } else s = dlg_ && dlg_->name == nm ? 0 : 1; }
  else if (T == "PlaySequence") { std::string nm = str("name"); if (first) { s = seqPlay(nm, json::object()) ? (P.value("wait", true) ? 0 : 1) : 2; } else s = sequencePlaying(nm) ? 0 : 1; }
  else if (T == "Log") { logMsg("[AI " + o.a.name + "] " + str("text")); s = 1; }
  else if (T == "Stop") { if (o.walk.active) nav(o.a.id, "stop", ""); s = 1; }
  else { if (first) logMsg("warning: " + o.a.name + ": unknown Behavior Tree node \"" + T + "\"", LogKind::Warn); s = 2; }
  r.status[n.id] = s; if (s == 0 && n.kids.empty()) r.task = n.name.empty() ? T : n.name;
  return s;
}
std::string Game::btStatus(const std::string& actor) const {
  auto it = btRuns_.find(actor); if (it == btRuns_.end()) return "";
  json st = json::array(); for (int s : it->second.status) st.push_back(s);
  return json{{"tree", it->second.tree}, {"task", it->second.task}, {"blackboard", it->second.bb}, {"on", it->second.on}, {"status", st}}.dump();
}

// ---------------------------------------------------------------- animation State Machines
bool Game::agRun(Obj& o, const std::string& graph) {
  auto it = project_.animGraphs.find(graph); if (it == project_.animGraphs.end()) { logMsg("warning: " + o.a.name + ": no State Machine \"" + graph + "\"", LogKind::Warn); return false; }
  AgRun r; r.g = std::make_shared<AnimGraph>(AnimGraph::fromJson(it->second)); r.params = r.g->params;
  const AgState* s = r.g->state(r.g->entry); if (!s && !r.g->states.empty()) s = &r.g->states[0];
  if (!s) { logMsg("warning: " + o.a.name + ": State Machine \"" + graph + "\" has no states", LogKind::Warn); return false; }
  agEnter(o, r, *s, 0); agRuns_[o.a.id] = std::move(r); return true;
}
void Game::agEnter(Obj& o, AgRun& r, const AgState& s, float blend) {
  r.state = s.name; r.since = time_;
  if (!s.space.empty()) { json sp = json::array(); for (auto& [a, v] : s.space) sp.push_back(json::array({a, v}));
    float val = r.params.count(s.spaceParam) ? r.params[s.spaceParam] : 0; animation(o.a.id, "space", json{{"anims", sp}, {"value", val}, {"blend", blend}, {"speed", s.speed}}.dump()); }
  else if (!s.anim.empty()) animation(o.a.id, "play", json{{"name", s.anim}, {"loop", s.loop}, {"speed", s.speed}, {"blend", blend}}.dump());
}
void Game::agFrame(float dt) {
  for (auto& [id, r] : agRuns_) { Obj* o = get(id); if (!o || !r.g) continue;
    // what the machine knows by itself: how fast it moves, if it walks, how long in this state, if the clip ended
    r.params["speed"] = o->moveSpeed;   // smoothed by the animation's own step (animation.cpp)
    r.params["moving"] = o->walk.active ? 1.f : 0.f; float inState = (float)(time_ - r.since);
    const AgState* cur = r.g->state(r.state);
    if (cur && !cur->space.empty()) { float v = r.params.count(cur->spaceParam) ? r.params[cur->spaceParam] : 0; animation(id, "spaceValue", std::to_string(v)); }
    bool ended = !o->anim.playing && o->anim.space.empty();
    auto get = [&](const std::string& n) -> float { if (n == "stateTime") return inState; if (n == "animEnd") return ended ? 1.f : 0.f; auto it = r.params.find(n); return it != r.params.end() ? it->second : 0.f; };
    for (auto& t : r.g->trans) { if (t.from != r.state && t.from != "*") continue; if (t.to == r.state) continue;
      if (t.atEnd && !ended) continue; if (!evalCond(t.cond, get)) continue;
      const AgState* to = r.g->state(t.to); if (!to) continue; agEnter(*o, r, *to, t.blend); break; } }
}
std::string Game::agState(const std::string& actor) const { auto it = agRuns_.find(actor); return it == agRuns_.end() ? "" : it->second.state; }

// ---------------------------------------------------------------- Splines in the game: actors riding them
SplinePath Game::splineOf(const Obj& o) const {
  glm::mat4 W = world(o); std::vector<glm::vec3> pts; for (auto& p : o.a.spline.points) pts.push_back(glm::vec3(W * glm::vec4(p, 1)));
  return splinePath(pts, o.a.spline.closed);
}
void Game::followFrame(float dt) {
  for (auto& op : objs_) { Obj& o = *op; if (!o.alive || o.a.follow.spline.empty() || !o.a.parent.empty() || o.motion == Motion::Dynamic) continue;
    std::string sid = resolveId(*this, o.a.follow.spline); Obj* sp = sid.empty() ? nullptr : get(sid); if (!sp || sp->a.type != "Spline") continue;
    SplinePath path = splineOf(*sp); if (path.len <= 0) continue; const FollowProps& f = o.a.follow;
    auto it = follows_.find(o.a.id); if (it == follows_.end()) { FollowRun r; r.d = std::clamp(f.start, 0.f, 1.f) * path.len; it = follows_.emplace(o.a.id, r).first; }
    FollowRun& r = it->second; if (!r.on) continue;
    r.d += f.speed * dt * r.dir;
    if (path.closed) r.d = std::fmod(r.d + path.len, path.len);
    else if (r.d > path.len || r.d < 0) { if (f.pingPong) { r.dir = -r.dir; r.d = std::clamp(r.d, 0.f, path.len); } else if (f.loop) r.d = r.d > path.len ? r.d - path.len : r.d + path.len; else { r.d = std::clamp(r.d, 0.f, path.len); r.on = false; } }
    glm::vec3 t; o.p = path.at(r.d, &t); if (f.orient && glm::length(glm::vec2(t.x, t.z)) > 1e-4f) { glm::vec3 tt = t * (float)r.dir; o.r.y = std::atan2(tt.x, tt.z); o.r.x = -std::asin(std::clamp(tt.y, -1.f, 1.f)); } }
}

// ---------------------------------------------------------------- Quests
bool Game::questStart(const std::string& name) {
  auto it = project_.quests.find(name); if (it == project_.quests.end()) { logMsg("warning: no Quest \"" + name + "\"", LogKind::Warn); return false; }
  for (auto& r : quests_) if (r.name == name) return true;
  QuestRun r; r.name = name; r.q = std::make_shared<Quest>(Quest::fromJson(it->second)); r.done.assign(r.q->objectives.size(), false); r.since = time_;
  quests_.push_back(r); questToast_ = "New quest: " + r.q->title; questToastAt_ = time_; fire(scripts_.get(), "qstart", name, ""); return true;
}
void Game::questMark(QuestRun& r, int i) {
  if (i < 0 || i >= (int)r.done.size() || r.done[i]) return; r.done[i] = true; fire(scripts_.get(), "qobj", r.name, r.q->objectives[i].id);
  bool all = true; for (size_t k = 0; k < r.done.size(); k++) if (!r.done[k] && !r.q->objectives[k].optional) all = false;
  if (all && !r.complete) { r.complete = true; r.doneAt = time_; questToast_ = "Quest complete: " + r.q->title; questToastAt_ = time_; fire(scripts_.get(), "qdone", r.name, "");
    if (!r.q->nextQuest.empty()) { std::string nx = r.q->nextQuest; questStart(nx); } }
}
void Game::questFrame() {
  auto val = [&](const std::string& q) { return dlgValue(q); };
  for (size_t qi = 0; qi < quests_.size(); qi++) { if (quests_[qi].complete) continue; std::shared_ptr<Quest> q = quests_[qi].q;   // (a quest that ends can start the next: the list grows)
    for (size_t i = 0; i < q->objectives.size(); i++) { if (quests_[qi].done[i]) continue; const QuestObj& o = q->objectives[i];
      bool ok = o.count > 0 && !o.countOf.empty() ? dlgValue(o.countOf) >= o.count : (!o.done.empty() && evalCond(o.done, val));
      if (ok) questMark(quests_[qi], (int)i);
      if (q->ordered && !quests_[qi].done[i] && !o.optional) break; } }   // in order: the next one waits for this one
}
std::string Game::questState() const {
  json a = json::array(); for (auto& r : quests_) { json os = json::array(); for (size_t i = 0; i < r.done.size(); i++) os.push_back({{"id", r.q->objectives[i].id}, {"done", (bool)r.done[i]}});
    a.push_back({{"name", r.name}, {"title", r.q->title}, {"complete", r.complete}, {"objectives", os}}); }
  return a.dump();
}
// the tracker (top right): the quests going on, their objectives (done ones ticked), a line when one starts or ends
void Game::drawQuests(ImDrawList* dl, float x, float y, float w, float h) const {
  ImGuiIO& io = ImGui::GetIO(); ImFont* f = io.Fonts->Fonts.Size > 1 ? io.Fonts->Fonts[1] : io.Fonts->Fonts[0]; ImFont* ui = io.Fonts->Fonts[0];
  float yy = y + h * 0.18f; const float sz = std::clamp(h * 0.03f, 16.f, 26.f), right = x + w - 22;
  for (auto& r : quests_) { if (r.complete && time_ - r.doneAt > 4) continue; const Quest& q = *r.q;
    auto line = [&](const std::string& t0, float s, ImU32 c, ImFont* fo) { std::string t = visualText(t0); ImVec2 ts = fo->CalcTextSizeA(s, 1e9f, 0, t.c_str());
      dl->AddText(fo, s, {right - ts.x + 1, yy + 1}, IM_COL32(0, 0, 0, 160), t.c_str()); dl->AddText(fo, s, {right - ts.x, yy}, c, t.c_str()); yy += ts.y + 3; };
    line(q.title, sz * 1.15f, r.complete ? IM_COL32(140, 230, 140, 255) : IM_COL32(255, 214, 110, 255), f);
    bool waiting = false;
    for (size_t i = 0; i < q.objectives.size(); i++) { const QuestObj& o = q.objectives[i]; if (q.ordered && waiting && !r.done[i]) continue;
      std::string t = o.text; if (o.count > 0 && !o.countOf.empty()) { int have = (int)std::min((float)o.count, dlgValue(o.countOf)); t += "  " + std::to_string(have) + " / " + std::to_string(o.count); }
      t = (r.done[i] ? "[x] " : o.optional ? "( ) " : "[ ] ") + t; line(t, sz, r.done[i] ? IM_COL32(150, 150, 150, 220) : IM_COL32(240, 240, 240, 255), f);
      if (!r.done[i] && !o.optional) waiting = true; }
    yy += sz * 0.6f; }
  if (!questToast_.empty() && time_ - questToastAt_ < 3) { float a = (float)std::min(1.0, (3 - (time_ - questToastAt_)) / 0.5); std::string t = visualText(questToast_); ImVec2 ts = f->CalcTextSizeA(sz * 1.5f, 1e9f, 0, t.c_str());
    ImVec2 p(x + (w - ts.x) / 2, y + h * 0.08f); dl->AddRectFilled({p.x - 18, p.y - 8}, {p.x + ts.x + 18, p.y + ts.y + 8}, IM_COL32(0, 0, 0, (int)(150 * a)), 8);
    dl->AddText(f, sz * 1.5f, p, IM_COL32(255, 214, 110, (int)(255 * a)), t.c_str()); }
}

// ---------------------------------------------------------------- Dialogues
float Game::dlgValue(const std::string& n) const {
  if (dlgVars_.contains(n)) { const json& v = dlgVars_[n]; if (v.is_number()) return v.get<float>(); if (v.is_boolean()) return v.get<bool>() ? 1.f : 0.f; if (v.is_string()) return v.get<std::string>().empty() ? 0.f : 1.f; }
  return 0;
}
void Game::dlgApply(const json& set) {
  for (auto& [k, v] : set.items()) { if (v.is_string()) { std::string e = v, err; float x = evalExpr(e, [&](const std::string& q) { return dlgValue(q); }, &err); if (err.empty()) dlgVars_[k] = x; else dlgVars_[k] = e; } else dlgVars_[k] = v; }
}
bool Game::dlgPlay(const std::string& name, const std::string& from) {
  auto it = project_.dialogues.find(name); if (it == project_.dialogues.end()) { logMsg("warning: no Dialogue \"" + name + "\"", LogKind::Warn); return false; }
  if (dlg_) dlgEnd();
  dlg_.reset(new DlgRun()); dlg_->name = name; dlg_->d = std::make_shared<Dialogue>(Dialogue::fromJson(it->second));
  dlgEnter(from.empty() ? dlg_->d->start : from); return dlg_ != nullptr;
}
void Game::dlgEnd() { if (!dlg_) return; std::string n = dlg_->name; dlg_.reset(); fire(scripts_.get(), "dend", n, ""); }
// into a node: its values, its event; skipped while its condition doesn't hold; the choices that can be picked
void Game::dlgEnter(const std::string& id0) {
  std::string id = id0;
  for (int guard = 0; dlg_ && guard < 64; guard++) {
    const DlgNode* n = id.empty() ? nullptr : dlg_->d->node(id); if (!n) { dlgEnd(); return; }
    if (!evalCond(n->cond, [&](const std::string& q) { return dlgValue(q); })) { id = n->next; continue; }
    dlg_->node = id; dlg_->since = time_; dlg_->shown = 0; dlg_->sel = 0; dlg_->vis.clear();
    dlgApply(n->set); if (n->event.rfind("quest:", 0) == 0) questStart(n->event.substr(6)); else if (!n->event.empty()) fire(scripts_.get(), "dlg", n->event, dlg_ ? dlg_->name : "");
    if (!dlg_) return;
    for (size_t i = 0; i < n->choices.size(); i++) if (evalCond(n->choices[i].cond, [&](const std::string& q) { return dlgValue(q); })) dlg_->vis.push_back((int)i);
    if (n->text.empty() && dlg_->vis.empty() && n->wait <= 0) { id = n->next; continue; }   // a node that only sets values / sends an event
    return; }
  dlgEnd();
}
void Game::dialogueInput(const std::string& k) {
  if (!dlg_ || time_ - dlg_->since < 0.1) return;   // the key that started it (E on a character) doesn't skip its first line
  const DlgNode* n = dlg_->d->node(dlg_->node); if (!n) { dlgEnd(); return; }
  const float full = (float)visualText(n->text).size();
  bool go = k == "Space" || k == "Enter" || k == "MouseLeft" || k == "PadA" || k == "KeyE";
  int pick = -1; if (k.size() == 6 && k.compare(0, 5, "Digit") == 0 && k[5] >= '1' && k[5] <= '9') pick = k[5] - '1';
  if (!dlg_->vis.empty()) {
    if (k == "ArrowUp" || k == "KeyW" || k == "PadUp") dlg_->sel = (dlg_->sel + (int)dlg_->vis.size() - 1) % (int)dlg_->vis.size();
    if (k == "ArrowDown" || k == "KeyS" || k == "PadDown") dlg_->sel = (dlg_->sel + 1) % (int)dlg_->vis.size(); }
  if (go && dlg_->shown < full) { dlg_->shown = full; return; }   // the first press shows the whole line
  if (dlg_->vis.empty()) { if (go && time_ - dlg_->since > 0.15) dlgEnter(n->next); return; }
  if (go) pick = dlg_->sel; if (pick < 0 || pick >= (int)dlg_->vis.size() || time_ - dlg_->since < 0.15) return;
  const DlgChoice& c = n->choices[dlg_->vis[pick]]; std::string next = c.next, name = dlg_->name;
  dlgApply(c.set); fire(scripts_.get(), "dchoice", c.text, name); if (c.event.rfind("quest:", 0) == 0) questStart(c.event.substr(6)); else if (!c.event.empty()) fire(scripts_.get(), "dlg", c.event, name);
  if (dlg_ && dlg_->name == name) dlgEnter(next);
}
void Game::dlgFrame(float dt) {
  if (!dlg_) return; const DlgNode* n = dlg_->d->node(dlg_->node); if (!n) { dlgEnd(); return; }
  dlg_->shown += dt * 45;   // letters a second (the typewriter)
  if (n->wait > 0 && n->choices.empty() && time_ - dlg_->since >= n->wait) { dlgEnter(n->next); return; }   // a line that goes on by itself
  for (const char* k : {"Space", "Enter", "MouseLeft", "PadA", "KeyE", "ArrowUp", "ArrowDown", "KeyW", "KeyS", "PadUp", "PadDown", "Digit1", "Digit2", "Digit3", "Digit4", "Digit5", "Digit6", "Digit7", "Digit8", "Digit9"})
    if (pressed(k)) { dialogueInput(k); if (!dlg_) return; }
}
std::string Game::dialogueState() const {
  if (!dlg_) return ""; const DlgNode* n = dlg_->d->node(dlg_->node); if (!n) return "";
  json cs = json::array(); for (int i : dlg_->vis) cs.push_back(n->choices[i].text);
  return json{{"name", dlg_->name}, {"node", n->id}, {"speaker", n->speaker}, {"text", n->text}, {"choices", cs}, {"sel", dlg_->sel}}.dump();
}
// the conversation box at the bottom: who speaks (in their colour), the line typed out, the choices (the picked one lit), what to press
void Game::drawDialogue(ImDrawList* dl, float x, float y, float w, float h) const {
  if (!dlg_) return; const DlgNode* n = dlg_->d->node(dlg_->node); if (!n) return;
  ImGuiIO& io = ImGui::GetIO(); ImFont* f = io.Fonts->Fonts.Size > 1 ? io.Fonts->Fonts[1] : io.Fonts->Fonts[0]; ImFont* ui = io.Fonts->Fonts[0];
  const float bw = std::min(w * 0.86f, 1100.f), sz = std::clamp(h * 0.03f, 17.f, 28.f), pad = sz * 0.9f, bx = x + (w - bw) / 2;
  const bool rtl = hasRtl(n->text) || hasRtl(n->speaker);
  std::string vis = visualText(n->text); size_t shownN = std::min(vis.size(), (size_t)std::max(0.f, dlg_->shown));
  // the visual (drawn) text is reversed for Arabic: reveal from its right end
  std::string part = rtl ? vis.substr(vis.size() - shownN) : vis.substr(0, shownN);
  while (!part.empty() && rtl && ((unsigned char)part[0] & 0xC0) == 0x80) part.erase(0, 1);
  while (!part.empty() && !rtl && ((unsigned char)part.back() & 0xC0) == 0xC0) part.pop_back();
  float lineH = sz * 1.35f; int choicesN = (int)dlg_->vis.size();
  ImVec2 ts = f->CalcTextSizeA(sz, 1e9f, bw - pad * 2, vis.c_str()); float textH = std::max(lineH, ts.y);
  float bh = pad * 2 + sz * 1.3f + textH + (choicesN ? pad * 0.6f + choicesN * lineH * 1.1f : 0);
  float by = y + h - bh - h * 0.05f;
  dl->AddRectFilled({bx, by}, {bx + bw, by + bh}, IM_COL32(8, 10, 14, 215), 10); dl->AddRect({bx, by}, {bx + bw, by + bh}, IM_COL32(255, 255, 255, 40), 10, 0, 1.5f);
  if (!n->speaker.empty()) { glm::vec3 c(1, 0.85f, 0.45f); auto it = dlg_->d->speakers.find(n->speaker); if (it != dlg_->d->speakers.end()) c = it->second;
    std::string sp = visualText(n->speaker); ImVec2 s2 = f->CalcTextSizeA(sz * 1.05f, 1e9f, 0, sp.c_str());
    dl->AddText(f, sz * 1.05f, {rtl ? bx + bw - pad - s2.x : bx + pad, by + pad * 0.7f}, IM_COL32((int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255), 255), sp.c_str()); }
  float ty = by + pad * 0.7f + sz * 1.35f;
  { ImVec2 ps = f->CalcTextSizeA(sz, 1e9f, bw - pad * 2, part.c_str()); float tx = rtl ? bx + bw - pad - std::min(ps.x, bw - pad * 2) : bx + pad;
    dl->AddText(f, sz, {tx, ty}, IM_COL32(240, 240, 240, 255), part.c_str(), nullptr, bw - pad * 2); }
  ty += textH + pad * 0.6f;
  const bool all = dlg_->shown >= (float)vis.size();
  for (int i = 0; i < choicesN && all; i++) { const DlgChoice& c = n->choices[dlg_->vis[i]]; bool on = i == dlg_->sel;
    std::string t = std::to_string(i + 1) + ". " + c.text; bool r2 = hasRtl(c.text); if (r2) t = visualText(c.text) + " ." + std::to_string(i + 1);
    ImVec2 cs = f->CalcTextSizeA(sz * 0.95f, 1e9f, 0, t.c_str()); float cx = r2 ? bx + bw - pad - cs.x : bx + pad;
    if (on) dl->AddRectFilled({bx + pad * 0.5f, ty - 3}, {bx + bw - pad * 0.5f, ty + lineH}, IM_COL32(255, 200, 80, 45), 6);
    dl->AddText(f, sz * 0.95f, {cx, ty}, on ? IM_COL32(255, 214, 110, 255) : IM_COL32(200, 205, 215, 255), t.c_str()); ty += lineH * 1.1f; }
  if (all) { const char* hint = choicesN ? "W / S, Space   1-9" : "Space"; ImVec2 hs = ui->CalcTextSizeA(14, 1e9f, 0, hint);
    float blink = 0.55f + 0.45f * std::sin((float)time_ * 5); dl->AddText(ui, 14, {bx + bw - hs.x - 12, by + bh - hs.y - 8}, IM_COL32(255, 255, 255, (int)(120 * blink)), hint); }
}

// ---------------------------------------------------------------- scripts: sequence.*, ai.*, stateMachine.*, dataTable.*
std::string Game::director(const std::string& op, const std::string& a, const std::string& b) {
  json j = json::parse(b.empty() ? "null" : b, nullptr, false);
  if (op == "seqPlay") return seqPlay(a, j.is_object() ? j : json::object()) ? "1" : "0";
  if (op == "seqStop") { for (auto& r : seqRuns_) if (a.empty() || r.name == a) { r.done = true; } seqRuns_.erase(std::remove_if(seqRuns_.begin(), seqRuns_.end(), [](const SeqRun& r) { return r.done; }), seqRuns_.end()); return "1"; }
  if (op == "seqPause" || op == "seqResume") { for (auto& r : seqRuns_) if (a.empty() || r.name == a) r.paused = op == "seqPause"; return "1"; }
  if (op == "seqPlaying") return sequencePlaying(a) ? "1" : "0";
  if (op == "seqTime") return std::to_string(sequenceTime(a));
  if (op == "seqSetTime") { for (auto& r : seqRuns_) if (r.name == a) { double t = std::clamp(j.is_number() ? j.get<double>() : 0.0, 0.0, (double)r.seq.length); seqApply(r, t, t); r.t = t; } return "1"; }
  if (op == "seqRate") { for (auto& r : seqRuns_) if (r.name == a) r.rate = j.is_number() ? j.get<float>() : 1.f; return "1"; }
  if (op == "seqLength") { auto it = project_.sequences.find(a); return it == project_.sequences.end() ? "-1" : std::to_string(it->second.value("length", 10.f)); }
  if (op == "seqList") { json l = json::array(); for (auto& [n, _] : project_.sequences) l.push_back(n); return l.dump(); }
  std::string id = resolveId(*this, a); Obj* o = id.empty() ? nullptr : get(id);
  if (op == "aiRun") { if (!o) return "0"; return btRun(*o, j.is_string() ? j.get<std::string>() : b) ? "1" : "0"; }
  if (op == "aiStop") { auto it = btRuns_.find(id); if (it != btRuns_.end() && o && it->second.bt) { btReset(*o, it->second, it->second.bt->root); btRuns_.erase(it); } return "1"; }
  if (op == "aiPause") { auto it = btRuns_.find(id); if (it != btRuns_.end()) { it->second.on = !(j.is_boolean() && j.get<bool>()); if (!it->second.on && o && it->second.bt) btReset(*o, it->second, it->second.bt->root); } return "1"; }
  if (op == "aiSet") { auto it = btRuns_.find(id); if (it == btRuns_.end() || !j.is_object()) return "0"; for (auto& [k, v] : j.items()) it->second.bb[k] = v; return "1"; }
  if (op == "aiGet") { auto it = btRuns_.find(id); if (it == btRuns_.end()) return "null"; return it->second.bb.dump(); }
  if (op == "aiStatus") { std::string s = btStatus(id); return s.empty() ? "null" : s; }
  if (op == "smRun") { if (!o) return "0"; return agRun(*o, j.is_string() ? j.get<std::string>() : b) ? "1" : "0"; }
  if (op == "smStop") { agRuns_.erase(id); return "1"; }
  if (op == "smSet") { auto it = agRuns_.find(id); if (it == agRuns_.end() || !j.is_object()) return "0"; for (auto& [k, v] : j.items()) it->second.params[k] = v.is_number() ? v.get<float>() : v.is_boolean() ? (v.get<bool>() ? 1.f : 0.f) : 0.f; return "1"; }
  if (op == "smState") return agState(id);
  if (op == "smGo") { auto it = agRuns_.find(id); if (it == agRuns_.end() || !o) return "0"; std::string st = j.is_string() ? j.get<std::string>() : b; const AgState* s = it->second.g->state(st); if (!s) return "0"; agEnter(*o, it->second, *s, 0.2f); return "1"; }
  if (op == "splineAt" || op == "splineLen" || op == "splineNearest") { Obj* sp = get(resolveId(*this, a)); if (!sp || sp->a.type != "Spline") return "null"; SplinePath P = splineOf(*sp);
    if (op == "splineLen") return std::to_string(P.len);
    if (op == "splineNearest") { json p = json::parse(b, nullptr, false); if (!p.is_array() || p.size() != 3) return "0"; return std::to_string(P.nearest({p[0].get<float>(), p[1].get<float>(), p[2].get<float>()}) / std::max(1e-6f, P.len)); }
    float t = (float)std::atof(b.c_str()); glm::vec3 tan; glm::vec3 q = P.at(t * P.len, &tan); return json{{"p", {q.x, q.y, q.z}}, {"t", {tan.x, tan.y, tan.z}}}.dump(); }
  if (op == "follow") { if (j.is_object()) { auto& fr = follows_[resolveId(*this, a)]; if (j.contains("on")) fr.on = j.value("on", true); if (j.contains("at")) { Obj* o2 = get(resolveId(*this, a)); if (o2) { Obj* sp = get(resolveId(*this, o2->a.follow.spline)); if (sp) fr.d = j.value("at", 0.f) * splineOf(*sp).len; } } } return "1"; }
  if (op == "storyGet") {   // everything the story knows (values, quests and their objectives): for saving
    json qs = json::array(); for (auto& r : quests_) { json d = json::array(); for (bool x : r.done) d.push_back(x); qs.push_back({{"name", r.name}, {"done", d}, {"complete", r.complete}}); }
    return json{{"values", dlgVars_}, {"quests", qs}}.dump(); }
  if (op == "storySet") { if (!j.is_object()) return "0"; if (j.contains("values") && j["values"].is_object()) dlgVars_ = j["values"]; quests_.clear();
    if (j.contains("quests") && j["quests"].is_array()) for (auto& q : j["quests"]) { std::string n = q.value("name", std::string()); auto it = project_.quests.find(n); if (it == project_.quests.end()) continue;
      QuestRun r; r.name = n; r.q = std::make_shared<Quest>(Quest::fromJson(it->second)); r.done.assign(r.q->objectives.size(), false); r.complete = q.value("complete", false); r.doneAt = r.complete ? -100 : -1;
      if (q.contains("done") && q["done"].is_array()) for (size_t i = 0; i < r.done.size() && i < q["done"].size(); i++) r.done[i] = q["done"][i].is_boolean() && q["done"][i].get<bool>();
      quests_.push_back(r); }
    return "1"; }
  if (op == "questStart") return questStart(a) ? "1" : "0";
  if (op == "questState") return questState();
  if (op == "questDone") { for (auto& r : quests_) if (r.name == a) { if (b.empty()) { for (size_t i = 0; i < r.done.size(); i++) questMark(r, (int)i); } else for (size_t i = 0; i < r.q->objectives.size(); i++) if (r.q->objectives[i].id == b) questMark(r, (int)i); return "1"; } return "0"; }
  if (op == "questDrop") { quests_.erase(std::remove_if(quests_.begin(), quests_.end(), [&](const QuestRun& r) { return r.name == a; }), quests_.end()); return "1"; }
  if (op == "dlgPlay") return dlgPlay(a, b) ? "1" : "0";
  if (op == "dlgStop") { dlgEnd(); return "1"; }
  if (op == "dlgPlaying") return dlg_ && (a.empty() || dlg_->name == a) ? "1" : "0";
  if (op == "dlgState") { std::string s = dialogueState(); return s.empty() ? "null" : s; }
  if (op == "dlgSet") { if (j.is_object()) for (auto& [k, v] : j.items()) dlgVars_[k] = v; return "1"; }
  if (op == "dlgGet") return a.empty() ? dlgVars_.dump() : dlgVars_.contains(a) ? dlgVars_[a].dump() : "null";
  if (op == "dlgInput") { dialogueInput(a); return "1"; }
  if (op == "table") { auto it = project_.tables.find(a); if (it == project_.tables.end()) return "null"; return it->second.dump(); }
  if (op == "widget") { auto it = project_.widgets.find(a); if (it == project_.widgets.end()) return "null"; return it->second.dump(); }
  if (op == "bind") { json m; try { m = json::parse(b); } catch (...) { return ""; } if (!m.is_object()) return "";
    for (auto& [k, e] : m.items()) if (e.is_string()) { wbinds_.erase(std::remove_if(wbinds_.begin(), wbinds_.end(), [&](const WBind& w) { return w.id == a && w.prop == k; }), wbinds_.end()); wbinds_.push_back({a, k, e.get<std::string>(), json()}); }
    widgetBinds(); return "1"; }
  if (op == "widgets") { json l = json::array(); for (auto& [n, _] : project_.widgets) l.push_back(n); return l.dump(); }
  if (op == "tables") { json l = json::array(); for (auto& [n, _] : project_.tables) l.push_back(n); return l.dump(); }
  return "";
}
}
