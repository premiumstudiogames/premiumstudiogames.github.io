// The director's editors: the Sequencer (Level Sequences: a timeline of tracks and keys, previewed in the viewport),
// the Behavior Tree Editor (AI: a tree of nodes, the blackboard, live status while playing), the State Machine Editor
// (animation states and transitions) and Data Tables (rows of values, CSV in and out). The data is in director.h.
#include "editor.h"
#include "log.h"
#include "arabic.h"
#include "../director.h"
#include <imgui.h>
#include <imgui_stdlib.h>
#include <imgui_internal.h>
#include <algorithm>
#include <cmath>
#include <cstring>
namespace pge {
using json = nlohmann::json;

// the editor's words: English, or Arabic (shaped for the screen) when the editor speaks Arabic
static const char* tr(const char* en, const char* ar) {
  if (g_edLang != 1) return en; static std::map<const char*, std::string> cache; auto it = cache.find(ar); if (it == cache.end()) it = cache.emplace(ar, visualText(ar)).first; return it->second.c_str();
}
static std::string trs(const std::string& en, const std::string& ar) { return g_edLang == 1 ? visualText(ar) : en; }
static void tip(const char* en, const char* ar) { if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", tr(en, ar)); }

// a new asset of one of the director's kinds, with a name of its own
static std::string uniqueIn(const std::map<std::string, json>& m, const std::string& base) { std::string id = base; for (int k = 2; m.count(id); k++) id = base + "_" + std::to_string(k); return id; }
std::string Editor::newDirectorAsset(const std::string& kind, const std::string& base) {
  if (kind == "sequence") { std::string id = uniqueIn(P.sequences, base.empty() ? "LS_Sequence" : base); Sequence s; P.sequences[id] = s.toJson(); touch(); logMsg("Level Sequence " + id); return id; }
  if (kind == "behavior") { std::string id = uniqueIn(P.behaviors, base.empty() ? "BT_Enemy" : base);
    // a useful start: chase the player when it is seen, else patrol / wander
    json t = json::parse(R"({"blackboard":{"sightRange":18,"sightAngle":120,"hearRange":6},
      "root":{"type":"Selector","children":[
        {"type":"Condition","name":"Sees the player","params":{"if":"seesPlayer || hearsPlayer"},"children":[{"type":"Sequence","children":[
          {"type":"SetValue","params":{"key":"alert","value":"1"}},{"type":"Chase","params":{"speed":4.5,"acceptance":1.4,"giveUp":25}},{"type":"Event","params":{"name":"Attack"}},{"type":"Wait","params":{"seconds":0.8}}]}]},
        {"type":"Sequence","name":"Wander about","children":[{"type":"Wander","params":{"radius":8,"speed":1.6}},{"type":"Wait","params":{"seconds":2,"random":1}}]}]}})");
    P.behaviors[id] = t; touch(); logMsg("Behavior Tree " + id); return id; }
  if (kind == "animGraph") { std::string id = uniqueIn(P.animGraphs, base.empty() ? "SM_Character" : base);
    json g = json::parse(R"({"params":{"speed":0},"entry":"Locomotion","states":[{"name":"Locomotion","space":[["Idle",0],["Walk",1.5],["Run",5]],"spaceParam":"speed","loop":true,"speed":1}],"transitions":[]})");
    P.animGraphs[id] = g; touch(); logMsg("State Machine " + id); return id; }
  if (kind == "dialogue") { std::string id = uniqueIn(P.dialogues, base.empty() ? "DLG_Hello" : base);
    P.dialogues[id] = json::parse(R"({"start":"n1","lockPlayer":true,"speakers":{"Guard":"#ffcc66","Me":"#8fd3ff"},"nodes":[
      {"id":"n1","speaker":"Guard","text":"Stop! Nobody goes past this gate.","choices":[{"text":"I have a pass.","next":"n2","if":"pass"},{"text":"Here, take 10 gold.","next":"n3","if":"gold >= 10","set":{"gold":"gold - 10"}},{"text":"Fine, I'll go.","next":""}]},
      {"id":"n2","speaker":"Guard","text":"Alright, go on.","event":"OpenGate"},
      {"id":"n3","speaker":"Guard","text":"I didn't see anything...","event":"OpenGate","set":{"bribed":1}}]})"); touch(); logMsg("Dialogue " + id); return id; }
  if (kind == "widget") { std::string id = uniqueIn(P.widgets, base.empty() ? "WBP_Menu" : base);
    P.widgets[id] = json::parse(R"({"root":{"type":"panel","name":"Menu","props":{"w":"fill","h":"fill","bg":"#0b0e14d0","layout":"column","align":"center","justify":"center","gap":18,"modal":true},"kids":[
      {"type":"text","name":"Title","props":{"text":"MY GAME","size":72,"bold":true,"color":"#ffcc66ff"},"kids":[]},
      {"type":"text","name":"Subtitle","props":{"text":"A game made with Premium Engine","size":26,"color":"#ffffffa0"},"kids":[]},
      {"type":"panel","name":"Buttons","props":{"layout":"column","gap":12,"pad":10},"kids":[
        {"type":"button","name":"playButton","props":{"text":"Play","w":360,"h":66,"size":28},"kids":[]},
        {"type":"button","name":"settingsButton","props":{"text":"Settings","w":360,"h":66,"size":28},"kids":[]},
        {"type":"button","name":"quitButton","props":{"text":"Quit","w":360,"h":66,"size":28},"kids":[]}]}]}})");
    touch(); logMsg("Widget Blueprint " + id); return id; }
  if (kind == "quest") { std::string id = uniqueIn(P.quests, base.empty() ? "Q_Main" : base);
    P.quests[id] = json::parse(R"({"title":"Through the gate","description":"The guard won't let anyone pass.","autoStart":false,"ordered":true,"objectives":[
      {"id":"talk","text":"Talk to the guard","done":"talked_guard"},{"id":"coins","text":"Collect coins","count":5,"countOf":"coins"},{"id":"gate","text":"Go through the gate","done":"gate_open"}]})");
    touch(); logMsg("Quest " + id); return id; }
  if (kind == "table") { std::string id = uniqueIn(P.tables, base.empty() ? "DT_Items" : base);
    P.tables[id] = json::parse(R"({"columns":["Name","Damage","Price"],"rows":{"Pistol":{"Damage":25,"Price":300},"Shotgun":{"Damage":80,"Price":900}}})"); touch(); logMsg("Data Table " + id); return id; }
  return "";
}

// an asset picker at the top of each window: the list, New, Rename, Duplicate, Delete
static bool assetBar(Editor& E, std::map<std::string, json>& m, std::string& open, const char* kind, const char* newBase, std::string& renameBuf) {
  bool ch = false; if (!open.empty() && !m.count(open)) open.clear(); if (open.empty() && !m.empty()) open = m.begin()->first;
  ImGui::SetNextItemWidth(220); if (ImGui::BeginCombo("##asset", open.empty() ? tr("(none)", "(ولا شيء)") : open.c_str())) {
    for (auto& [id, _] : m) if (ImGui::Selectable(id.c_str(), id == open)) open = id; ImGui::EndCombo(); }
  ImGui::SameLine(); if (ImGui::Button(tr("+ New", "+ جديد"))) { open = E.newDirectorAsset(kind, newBase); ch = true; }
  ImGui::SameLine(); ImGui::BeginDisabled(open.empty());
  if (ImGui::Button(tr("Rename", "إعادة تسمية"))) { renameBuf = open; ImGui::OpenPopup("ren"); }
  ImGui::SameLine(); if (ImGui::Button(tr("Duplicate", "نسخ"))) { std::string id = uniqueIn(m, open); m[id] = m[open]; open = id; E.touch(); ch = true; }
  ImGui::SameLine(); if (ImGui::Button(tr("Delete", "حذف"))) ImGui::OpenPopup("del");
  ImGui::EndDisabled();
  if (ImGui::BeginPopup("ren")) { ImGui::SetNextItemWidth(220); bool go = ImGui::InputText("##rn", &renameBuf, ImGuiInputTextFlags_EnterReturnsTrue); ImGui::SameLine(); go |= ImGui::Button("OK");
    if (go && !renameBuf.empty() && renameBuf != open && !m.count(renameBuf)) { m[renameBuf] = m[open]; m.erase(open);
      for (auto& [ln, lv] : E.P.levels) for (auto& a : lv.actors) { if (a.behavior == open) a.behavior = renameBuf; if (a.animGraph == open) a.animGraph = renameBuf; }
      open = renameBuf; E.touch(); ch = true; ImGui::CloseCurrentPopup(); }
    ImGui::EndPopup(); }
  if (ImGui::BeginPopup("del")) { ImGui::Text("%s %s?", tr("Delete", "حذف"), open.c_str()); if (ImGui::Button(tr("Delete", "حذف"))) { m.erase(open); open.clear(); E.touch(); ch = true; ImGui::CloseCurrentPopup(); }
    ImGui::SameLine(); if (ImGui::Button(tr("Cancel", "إلغاء"))) ImGui::CloseCurrentPopup(); ImGui::EndPopup(); }
  return ch;
}
static std::string actorLabel(Editor& E, const std::string& id) { if (id.empty()) return ""; if (Actor* a = E.actor(id)) return a->name; return id + " (?)"; }

// ================================================================= Sequencer
void Editor::seqPreviewRestore() {
  for (auto& [id, st] : seqSaved) if (Actor* a = actor(id)) { a->p = std::get<0>(st); a->r = std::get<1>(st); a->s = std::get<2>(st); a->visible = std::get<3>(st); }
  seqSaved.clear(); seqAppliedKey_ = 0;
}
void Editor::seqPreviewApply() {
  auto it = P.sequences.find(seqOpen); if (it == P.sequences.end()) { seqPreviewRestore(); return; }
  size_t key = std::hash<std::string>()(it->second.dump()) ^ (std::hash<float>()(seqTime) * 1315423911u);
  if (key == seqAppliedKey_) return; seqAppliedKey_ = key;   // only when the time or the keys change: between, the actors can be moved (then keyed)
  Sequence S = Sequence::fromJson(it->second);
  for (auto& tr : S.tracks) { if (tr.muted || tr.keys.empty()) continue; Actor* a = actor(tr.actor); if (!a) continue;
    if (!seqSaved.count(a->id)) seqSaved[a->id] = {a->p, a->r, a->s, a->visible};
    if (tr.type == "Transform") { glm::vec3 p, r, s; if (seqTransform(tr, seqTime, p, r, s)) { a->p = p; a->r = r; a->s = s; } }
    else if (tr.type == "Visibility") { int k = seqKeyAt(tr, seqTime); a->visible = k >= 0 ? tr.keys[k].on : std::get<3>(seqSaved[a->id]); } }
}
static SeqKey keyFor(Editor& E, const SeqTrack& tr, float t) {
  SeqKey k; k.t = t; int prev = seqKeyAt(tr, t); if (prev >= 0) { k = tr.keys[prev]; k.t = t; }
  if (Actor* a = E.actor(tr.actor)) { k.p = a->p; k.r = a->r; k.s = a->s; k.on = a->visible; }
  if (tr.type == "Fade" && prev < 0) k.v = 1; if (tr.type == "Subtitle" && prev < 0) { k.str = "..."; k.v = 3; } if (tr.type == "Event" && prev < 0) k.str = "Event";
  if (tr.type == "Camera" && prev < 0) for (auto& a : E.L().actors) if (a.type == "CameraActor") { k.str = a.id; break; }
  return k;
}
static int addKey(SeqTrack& tr, const SeqKey& k) {
  for (size_t i = 0; i < tr.keys.size(); i++) if (std::abs(tr.keys[i].t - k.t) < 1e-3f) { tr.keys[i] = k; return (int)i; }   // a key at that time already: replaced
  tr.keys.push_back(k); std::stable_sort(tr.keys.begin(), tr.keys.end(), [](const SeqKey& a, const SeqKey& b) { return a.t < b.t; });
  for (size_t i = 0; i < tr.keys.size(); i++) if (std::abs(tr.keys[i].t - k.t) < 1e-4f) return (int)i; return -1;
}
static ImU32 trackColor(const std::string& t) {
  if (t == "Transform") return IM_COL32(240, 170, 60, 255); if (t == "Visibility") return IM_COL32(120, 200, 120, 255); if (t == "Animation") return IM_COL32(230, 100, 180, 255);
  if (t == "Camera") return IM_COL32(150, 120, 240, 255); if (t == "Event") return IM_COL32(240, 90, 80, 255); if (t == "Fade") return IM_COL32(170, 170, 170, 255);
  if (t == "Subtitle") return IM_COL32(90, 190, 240, 255); return IM_COL32(240, 220, 90, 255);
}
static const char* trackAr(const std::string& t) {
  if (t == "Transform") return "الحركة"; if (t == "Visibility") return "الظهور"; if (t == "Animation") return "أنيميشن"; if (t == "Camera") return "الكاميرا";
  if (t == "Event") return "حدث"; if (t == "Fade") return "تلاشي"; if (t == "Subtitle") return "ترجمة"; return "صوت";
}

void Editor::drawSequencer() {
  ImGui::SetNextWindowSize({980, 460}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Sequencer", &wSeq)) { ImGui::End(); if (!wSeq) seqPreviewRestore(); return; }
  std::string was = seqOpen; assetBar(*this, P.sequences, seqOpen, "sequence", "LS_Sequence", renameBuf_);
  if (was != seqOpen) { seqPreviewRestore(); seqTrack = seqKey = -1; seqTime = 0; seqPlaying = false; }
  auto it = P.sequences.find(seqOpen);
  if (it == P.sequences.end()) { ImGui::TextDisabled("%s", tr("A Level Sequence is a cinematic: actors moving on a timeline, camera cuts, fades, subtitles, sounds and events. Press + New.", "المشهد السينمائي: ممثلين يتحركون على خط زمني، قطع الكاميرا، تلاشي، ترجمة، أصوات وأحداث. اضغط + جديد."));
    ImGui::End(); return; }
  Sequence S = Sequence::fromJson(it->second); bool ch = false, commit = false;
  // settings
  ImGui::SameLine(); ImGui::SetNextItemWidth(80); if (ImGui::DragFloat("##len", &S.length, 0.05f, 0.1f, 3600, "%.2f s")) ch = true; tip("Length", "طول المشهد");
  ImGui::SameLine(); ch |= ImGui::Checkbox(tr("Auto Play", "يشتغل تلقائي"), &S.autoPlay); tip("Plays by itself when the level starts.", "يشتغل لحاله لما يبدأ المستوى.");
  ImGui::SameLine(); ch |= ImGui::Checkbox(tr("Loop", "تكرار"), &S.loop);
  ImGui::SameLine(); ch |= ImGui::Checkbox(tr("Cinematic", "سينمائي"), &S.lockPlayer); tip("The player can't move meanwhile (Space skips it).", "اللاعب ما يتحرك طول المشهد (Space يتخطاه).");
  ImGui::SameLine(); ImGui::BeginDisabled(!S.lockPlayer); ch |= ImGui::Checkbox(tr("Black Bars", "أشرطة سوداء"), &S.letterbox); ImGui::SameLine(); ch |= ImGui::Checkbox(tr("Skippable", "يتخطى"), &S.skippable); ImGui::EndDisabled();
  // transport
  if (ImGui::Button(seqPlaying ? "||" : ">")) { seqPlaying = !seqPlaying; if (seqPlaying && seqTime >= S.length - 1e-3f) seqTime = 0; } tip("Play / pause the preview", "تشغيل / إيقاف المعاينة");
  ImGui::SameLine(); if (ImGui::Button("|<")) { seqTime = 0; seqPlaying = false; } ImGui::SameLine(); if (ImGui::Button(">|")) { seqTime = S.length; seqPlaying = false; }
  ImGui::SameLine(); ImGui::SetNextItemWidth(90); ImGui::DragFloat("##t", &seqTime, 0.01f, 0, S.length, "%.2f s"); seqTime = std::clamp(seqTime, 0.f, S.length);
  ImGui::SameLine(); ImGui::Checkbox(tr("Preview", "معاينة"), &seqPreview); tip("Shows the actors in the viewport as they are at this time (they go back when it's off).", "يوري الممثلين في العارض مثل ما هم في هالوقت (يرجعون لما تطفيها).");
  ImGui::SameLine(); if (ImGui::Button(tr("+ Track", "+ مسار"))) ImGui::OpenPopup("addTrack");
  if (ImGui::BeginPopup("addTrack")) {
    Actor* s = actor(sel); ImGui::TextDisabled("%s %s", tr("For the selected actor:", "للممثل المحدد:"), s ? s->name.c_str() : tr("(none: select one)", "(ولا شيء: حدد واحد)"));
    for (int i = 0; i < SEQ_TRACK_TYPE_COUNT; i++) { std::string t = SEQ_TRACK_TYPES[i]; bool need = seqTrackNeedsActor(t); if (i == 3) ImGui::Separator();
      std::string lb = trs(t, trackAr(t)) + "##" + t; if (ImGui::MenuItem(lb.c_str(), nullptr, false, !need || s)) { SeqTrack tr; tr.type = t; if (need) tr.actor = s->id; if (t == "Transform" && s) tr.keys.push_back(keyFor(*this, tr, seqTime));
        S.tracks.push_back(tr); seqTrack = (int)S.tracks.size() - 1; seqKey = tr.keys.empty() ? -1 : 0; ch = commit = true; } }
    ImGui::EndPopup(); }
  ImGui::SameLine(); ImGui::BeginDisabled(seqTrack < 0 || seqTrack >= (int)S.tracks.size());
  if (ImGui::Button(tr("Add Key", "أضف مفتاح"))) { SeqTrack& tr = S.tracks[seqTrack]; seqKey = addKey(tr, keyFor(*this, tr, seqTime)); ch = commit = true; } tip("A key at this time from how the actor is now (move it, then key it). Double-click on a track adds one there too.", "مفتاح في هالوقت من وضع الممثل الحين (حرّكه ثم أضف مفتاح). الضغط مرتين على المسار يضيف مفتاح بعد.");
  ImGui::EndDisabled();
  ImGui::SameLine(); ImGui::SetNextItemWidth(110); ImGui::SliderFloat("##zoom", &seqZoom, 10, 400, tr("zoom %.0f", "تكبير %.0f"), ImGuiSliderFlags_Logarithmic);

  // the timeline: track names on the left, keys on the right
  const float rowH = 24, rulerH = 22, nameW = 230; ImVec2 avail = ImGui::GetContentRegionAvail(); float keyPanelH = 120; float tlH = std::max(80.f, avail.y - keyPanelH);
  ImGui::BeginChild("tl", {0, tlH}, true, ImGuiWindowFlags_NoScrollWithMouse);
  ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetCursorScreenPos(); float W = ImGui::GetContentRegionAvail().x, tx0 = o.x + nameW + 14;
  float viewLen = std::max(0.5f, (W - nameW - 10) / seqZoom); seqScroll = std::clamp(seqScroll, 0.f, std::max(0.f, S.length - viewLen * 0.5f));
  auto X = [&](float t) { return tx0 + (t - seqScroll) * seqZoom; }; auto Tm = [&](float x) { return std::clamp(seqScroll + (x - tx0) / seqZoom, 0.f, S.length); };
  float h = rulerH + rowH * std::max<size_t>(1, S.tracks.size()) + 6;
  ImGui::InvisibleButton("tlbg", {W, std::max(h, ImGui::GetContentRegionAvail().y)}); bool bgHover = ImGui::IsItemHovered(); ImVec2 mp = ImGui::GetIO().MousePos;
  dl->PushClipRect(o, {o.x + W, o.y + std::max(h, tlH)}, true);
  // ruler
  dl->AddRectFilled({tx0, o.y}, {o.x + W, o.y + rulerH}, IM_COL32(28, 32, 38, 255));
  float step = seqZoom > 150 ? 0.1f : seqZoom > 60 ? 0.5f : seqZoom > 25 ? 1.f : 5.f;
  for (float t = std::floor(seqScroll / step) * step; t <= std::min(S.length, seqScroll + viewLen) + 1e-4f; t += step) { float x = X(t); if (x < tx0) continue;
    bool major = std::abs(std::fmod(t + 1e-4f, step * 5)) < 1e-3f || step >= 1; dl->AddLine({x, o.y + (major ? 8 : 14)}, {x, o.y + rulerH}, IM_COL32(120, 130, 140, 255));
    if (major) { char b[16]; std::snprintf(b, sizeof b, step < 1 ? "%.1f" : "%.0f", t); dl->AddText({x + 3, o.y + 2}, IM_COL32(170, 180, 190, 255), b); } }
  dl->AddRectFilled({X(S.length), o.y}, {o.x + W, o.y + h}, IM_COL32(0, 0, 0, 90));   // after the end
  // rows
  int delTrack = -1;
  for (size_t i = 0; i < S.tracks.size(); i++) { SeqTrack& trk = S.tracks[i]; float y = o.y + rulerH + rowH * i;
    bool selRow = (int)i == seqTrack; dl->AddRectFilled({o.x, y}, {o.x + W, y + rowH - 1}, selRow ? IM_COL32(45, 60, 80, 255) : (i % 2 ? IM_COL32(30, 33, 37, 255) : IM_COL32(34, 37, 42, 255)));
    dl->AddRectFilled({o.x, y}, {o.x + 4, y + rowH - 1}, trackColor(trk.type));
    std::string label = trs(trk.type, trackAr(trk.type)); if (!trk.actor.empty()) label += "  " + actorLabel(*this, trk.actor);
    dl->AddText({o.x + 10, y + 4}, trk.muted ? IM_COL32(110, 110, 110, 255) : IM_COL32(220, 225, 230, 255), label.c_str());
    // mute / delete
    ImGui::SetCursorScreenPos({o.x + nameW - 50, y + 2}); ImGui::PushID((int)i);
    if (ImGui::SmallButton(trk.muted ? "M" : "m")) { trk.muted = !trk.muted; ch = commit = true; } tip("Mute the track", "كتم المسار");
    ImGui::SameLine(); if (ImGui::SmallButton("x")) delTrack = (int)i; tip("Delete the track", "حذف المسار");
    ImGui::PopID();
    if (mp.x >= o.x && mp.x < o.x + nameW - 54 && mp.y >= y && mp.y < y + rowH && ImGui::IsMouseClicked(0) && ImGui::IsWindowHovered()) { seqTrack = (int)i; seqKey = -1; if (!trk.actor.empty()) sel = trk.actor; }
    // keys: diamonds (and the span of subtitles / animations)
    for (size_t k = 0; k < trk.keys.size(); k++) { SeqKey& key = trk.keys[k]; float x = X(key.t), cy = y + rowH * 0.5f; if (x < tx0 - 8 || x > o.x + W + 8) continue;
      if (trk.type == "Subtitle" && key.v > 0) dl->AddRectFilled({x, y + 5}, {std::max(x, X(key.t + key.v)), y + rowH - 6}, IM_COL32(60, 120, 160, 160), 3);
      if (trk.type == "Camera") { float x2 = k + 1 < trk.keys.size() ? X(trk.keys[k + 1].t) : X(S.length); dl->AddRectFilled({x, y + 5}, {x2, y + rowH - 6}, IM_COL32(90, 70, 160, 120), 3); dl->AddText({x + 8, y + 4}, IM_COL32(230, 230, 255, 255), actorLabel(*this, key.str).c_str()); }
      if (trk.type == "Event" || trk.type == "Subtitle" || trk.type == "Animation" || trk.type == "Sound") { std::string s = key.str.size() > 18 ? key.str.substr(0, 18) + "..." : key.str; dl->AddText({x + 8, y + 4}, IM_COL32(230, 230, 230, 200), (trk.type == "Subtitle" ? visualText(s) : s).c_str()); }
      bool selK = selRow && (int)k == seqKey; float r = selK ? 7.f : 6.f; ImU32 c = selK ? IM_COL32(255, 255, 255, 255) : trackColor(trk.type);
      dl->AddQuadFilled({x, cy - r}, {x + r, cy}, {x, cy + r}, {x - r, cy}, c); dl->AddQuad({x, cy - r}, {x + r, cy}, {x, cy + r}, {x - r, cy}, IM_COL32(0, 0, 0, 200));
      if (std::abs(mp.x - x) <= r + 2 && std::abs(mp.y - cy) <= r + 2 && ImGui::IsWindowHovered()) {
        ImGui::SetTooltip("%.2f s", key.t);
        if (ImGui::IsMouseClicked(0)) { seqTrack = (int)i; seqKey = (int)k; seqDrag = 1; seqDragFrom = key.t; seqTime = key.t; } } } }
  if (delTrack >= 0) { S.tracks.erase(S.tracks.begin() + delTrack); seqTrack = seqKey = -1; ch = commit = true; }
  // dragging a key in time (snapped to 1/30 s; Shift: free)
  if (seqDrag == 1 && seqTrack >= 0 && seqTrack < (int)S.tracks.size() && seqKey >= 0 && seqKey < (int)S.tracks[seqTrack].keys.size()) {
    if (ImGui::IsMouseDown(0)) { float t = Tm(mp.x); if (!ImGui::GetIO().KeyShift) t = std::round(t * 30.f) / 30.f; if (std::abs(t - S.tracks[seqTrack].keys[seqKey].t) > 1e-5f) { S.tracks[seqTrack].keys[seqKey].t = t; seqTime = t; ch = true; } }
    else { seqDrag = 0; SeqTrack& trk = S.tracks[seqTrack]; float t = trk.keys[seqKey].t; std::stable_sort(trk.keys.begin(), trk.keys.end(), [](const SeqKey& a, const SeqKey& b) { return a.t < b.t; });
      for (size_t k = 0; k < trk.keys.size(); k++) if (trk.keys[k].t == t) seqKey = (int)k; if (std::abs(t - seqDragFrom) > 1e-5f) commit = true; } }
  else if (seqDrag == 1) seqDrag = 0;
  // the ruler / an empty place: the time; double-click on a track: a key there
  if (bgHover && seqDrag == 0 && mp.x >= tx0) {
    int row = (int)std::floor((mp.y - o.y - rulerH) / rowH);
    if (ImGui::IsMouseDoubleClicked(0) && row >= 0 && row < (int)S.tracks.size()) { float t = std::round(Tm(mp.x) * 30.f) / 30.f; seqTrack = row; seqKey = addKey(S.tracks[row], keyFor(*this, S.tracks[row], t)); seqTime = t; ch = commit = true; }
    else if (ImGui::IsMouseClicked(0)) { seqDrag = 2; if (row >= 0 && row < (int)S.tracks.size()) { seqTrack = row; seqKey = -1; } } }
  if (seqDrag == 2) { if (ImGui::IsMouseDown(0)) seqTime = Tm(mp.x); else seqDrag = 0; }
  if (ImGui::IsWindowHovered() && ImGui::GetIO().MouseWheel != 0) { if (ImGui::GetIO().KeyCtrl) seqZoom = std::clamp(seqZoom * (ImGui::GetIO().MouseWheel > 0 ? 1.15f : 1 / 1.15f), 10.f, 400.f); else seqScroll -= ImGui::GetIO().MouseWheel * viewLen * 0.1f; }
  // the playhead
  { float x = X(seqTime); dl->AddLine({x, o.y}, {x, o.y + h}, IM_COL32(255, 70, 60, 255), 2); dl->AddTriangleFilled({x - 6, o.y}, {x + 6, o.y}, {x, o.y + 9}, IM_COL32(255, 70, 60, 255)); }
  if (S.tracks.empty()) dl->AddText({tx0 + 10, o.y + rulerH + 4}, IM_COL32(150, 150, 150, 255), tr("Select an actor and press + Track (Transform moves it), or add a Camera track for camera cuts.", "حدد ممثل واضغط + مسار (الحركة تحركه)، أو أضف مسار كاميرا لقطع الكاميرا."));
  dl->PopClipRect(); ImGui::EndChild();

  // the selected key
  ImGui::BeginChild("key", {0, 0}, true);
  if (seqTrack >= 0 && seqTrack < (int)S.tracks.size() && seqKey >= 0 && seqKey < (int)S.tracks[seqTrack].keys.size()) {
    SeqTrack& trk = S.tracks[seqTrack]; SeqKey& k = trk.keys[seqKey]; bool kc = false;
    ImGui::TextColored(ImColor(trackColor(trk.type)), "%s", trs(trk.type, trackAr(trk.type)).c_str()); ImGui::SameLine(); ImGui::SetNextItemWidth(90);
    if (ImGui::DragFloat("##kt", &k.t, 0.01f, 0, S.length, "%.2f s")) { kc = true; seqTime = k.t; } ImGui::SameLine();
    auto ease = [&] { ImGui::SameLine(); ImGui::SetNextItemWidth(110); const char* E[] = {"Step", "Linear", "Smooth"}; kc |= ImGui::Combo("##ease", &k.ease, E, 3); tip("How it goes to the next key", "كيف ينتقل للمفتاح اللي بعده"); };
    if (trk.type == "Transform") { ImGui::SetNextItemWidth(220); kc |= ImGui::DragFloat3(tr("Location", "المكان"), &k.p.x, 0.02f); ImGui::SameLine(); ImGui::SetNextItemWidth(200); kc |= ImGui::DragFloat3(tr("Rotation", "الدوران"), &k.r.x, 0.5f);
      ImGui::SameLine(); ImGui::SetNextItemWidth(160); kc |= ImGui::DragFloat3(tr("Scale", "الحجم"), &k.s.x, 0.01f); ease(); }
    else if (trk.type == "Visibility") kc |= ImGui::Checkbox(tr("Visible", "ظاهر"), &k.on);
    else if (trk.type == "Fade") { ImGui::SetNextItemWidth(160); kc |= ImGui::SliderFloat(tr("Black", "السواد"), &k.v, 0, 1); ease(); }
    else if (trk.type == "Camera") { ImGui::SetNextItemWidth(200);
      if (ImGui::BeginCombo("##cam", actorLabel(*this, k.str).c_str())) { for (auto& a : L().actors) if (a.type == "CameraActor" && ImGui::Selectable(a.name.c_str(), a.id == k.str)) { k.str = a.id; kc = true; }
        if (ImGui::Selectable(tr("(the player's camera)", "(كاميرا اللاعب)"), k.str.empty())) { k.str.clear(); kc = true; } ImGui::EndCombo(); }
      ImGui::SameLine(); ImGui::SetNextItemWidth(100); kc |= ImGui::DragFloat(tr("FOV", "زاوية الرؤية"), &k.v, 0.2f, 0, 150, k.v > 0 ? "%.0f" : "as World");
      ImGui::SameLine(); ImGui::SetNextItemWidth(90); kc |= ImGui::DragFloat(tr("Blend", "انتقال"), &k.blend, 0.01f, 0, 10, k.blend > 0 ? "%.2f s" : "cut"); tip("Seconds to glide here from the camera before (0: a cut)", "ثواني الانتقال بنعومة من الكاميرا اللي قبل (0: قطع)");
      ImGui::SameLine(); if (ImGui::Button(tr("Look Through", "شوف منها"))) if (Actor* c = actor(k.str)) { glm::mat4 Wm = worldOf(*c); camPos = glm::vec3(Wm[3]); glm::vec3 f = -glm::normalize(glm::vec3(Wm[2])); camYaw = std::atan2(-f.x, -f.z); camPitch = std::asin(std::clamp(f.y, -1.f, 1.f)); }
      tip("The viewport looks through this camera", "العارض يشوف من هالكاميرا"); }
    else if (trk.type == "Animation") { ImGui::SetNextItemWidth(200); kc |= ImGui::InputTextWithHint("##an", tr("animation name", "اسم الحركة"), &k.str); ImGui::SameLine(); kc |= ImGui::Checkbox(tr("Loop", "تكرار"), &k.loop);
      ImGui::SameLine(); ImGui::SetNextItemWidth(90); kc |= ImGui::DragFloat(tr("Speed", "السرعة"), &k.v, 0.01f, 0, 10, k.v > 0 ? "%.2f" : "1"); }
    else if (trk.type == "Subtitle") { ImGui::SetNextItemWidth(360); kc |= ImGui::InputText("##sub", &k.str); ImGui::SameLine(); ImGui::SetNextItemWidth(100); kc |= ImGui::DragFloat(tr("Seconds", "ثواني"), &k.v, 0.05f, 0, 60, k.v > 0 ? "%.2f s" : "to next"); }
    else if (trk.type == "Sound") { ImGui::SetNextItemWidth(300); kc |= ImGui::InputTextWithHint("##snd", "Sounds/door.wav", &k.str); ImGui::SameLine(); ImGui::SetNextItemWidth(120); kc |= ImGui::SliderFloat(tr("Volume", "الصوت"), &k.volume, 0, 2); }
    else if (trk.type == "Event") { ImGui::SetNextItemWidth(220); kc |= ImGui::InputText("##ev", &k.str); ImGui::SameLine();
      std::string code = "sequence.on('" + k.str + "', () => { ... })"; ImGui::TextDisabled("%s", code.c_str()); }
    if (ImGui::Button(tr("Delete Key", "حذف المفتاح"))) { trk.keys.erase(trk.keys.begin() + seqKey); seqKey = -1; ch = commit = true; }
    if (kc) { ch = true; if (ImGui::IsItemDeactivatedAfterEdit() || !ImGui::IsAnyItemActive()) commit = true; } }
  else ImGui::TextDisabled("%s", tr("Click a key to change it. Scripts: sequence.play('Name'), sequence.on('Event', fn), sequence.onEnd('Name', fn). Blueprints: Play Sequence.",
                                     "اضغط على مفتاح عشان تعدله. السكربت: sequence.play('Name')، sequence.on('Event', fn)، sequence.onEnd('Name', fn). البلوبرنت: Play Sequence."));
  ImGui::EndChild();
  if (seqPlaying) { seqTime += ImGui::GetIO().DeltaTime; if (seqTime >= S.length) { if (S.loop) seqTime = std::fmod(seqTime, S.length); else { seqTime = S.length; seqPlaying = false; } } }
  if (ch) { it->second = S.toJson(); if (commit || !ImGui::IsAnyItemActive()) touch(); }
  if (seqPreview && !playing) seqPreviewApply(); else if (!seqSaved.empty()) seqPreviewRestore();
  ImGui::End();
}

// ================================================================= Behavior Tree Editor
static BtNode* btFind(BtNode& n, int id, BtNode** parent = nullptr, BtNode* p = nullptr) {
  if (n.id == id) { if (parent) *parent = p; return &n; }
  for (auto& k : n.kids) if (BtNode* f = btFind(k, id, parent, &n)) return f; return nullptr;
}
static void btRenumber(BtNode& n, int& c) { n.id = c++; for (auto& k : n.kids) btRenumber(k, c); }
static ImU32 btKindColor(int kind) { return kind == 0 ? IM_COL32(110, 110, 120, 255) : kind == 1 ? IM_COL32(60, 120, 210, 255) : IM_COL32(120, 70, 190, 255); }
static bool paramsUi(json& P) {
  bool ch = false;
  for (auto& [k, v] : P.items()) { ImGui::PushID(k.c_str()); ImGui::SetNextItemWidth(220);
    if (v.is_boolean()) { bool b = v; if (ImGui::Checkbox(k.c_str(), &b)) { v = b; ch = true; } }
    else if (v.is_number()) { float f = v; if (ImGui::DragFloat(k.c_str(), &f, 0.05f)) { v = f; ch = true; } }
    else if (v.is_string()) { std::string s = v; if (ImGui::InputText(k.c_str(), &s)) { v = s; ch = true; } }
    else if (v.is_array() && v.size() == 3) { glm::vec3 x(v[0].get<float>(), v[1].get<float>(), v[2].get<float>()); if (ImGui::DragFloat3(k.c_str(), &x.x, 0.05f)) { v = json::array({x.x, x.y, x.z}); ch = true; } }
    else ImGui::TextDisabled("%s: %s", k.c_str(), v.dump().c_str());
    ImGui::PopID(); }
  return ch;
}
void Editor::drawBehaviorTree() {
  ImGui::SetNextWindowSize({820, 520}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Behavior Tree", &wBt)) { ImGui::End(); return; }
  std::string was = btOpen; assetBar(*this, P.behaviors, btOpen, "behavior", "BT_Enemy", renameBuf_); if (was != btOpen) btSel = 0;
  auto it = P.behaviors.find(btOpen);
  if (it == P.behaviors.end()) { ImGui::TextDisabled("%s", tr("A Behavior Tree is how an actor thinks (AI): chase the player when it sees them, else patrol... Press + New, then set it in the actor's Details > AI.", "شجرة السلوك هي طريقة تفكير الممثل (الذكاء): يطارد اللاعب لما يشوفه، وإلا يسوي دورية... اضغط + جديد، وبعدين حطها في تفاصيل الممثل > الذكاء."));
    ImGui::End(); return; }
  BehaviorTree T = BehaviorTree::fromJson(it->second); bool ch = false;
  // live: the actor running it in the game (the selected one if it does)
  json live; std::string liveName;
  if (playing && game) { std::string id = sel; std::string st = game->btStatus(id);
    if (st.empty() || json::parse(st).value("tree", "") != btOpen) for (auto& a : L().actors) if (a.behavior == btOpen) { st = game->btStatus(a.id); if (!st.empty()) { id = a.id; break; } }
    if (!st.empty()) { live = json::parse(st, nullptr, false); liveName = actorLabel(*this, id); } }
  ImGui::Columns(2, "btc", true); static bool w0 = false; if (!w0) { ImGui::SetColumnWidth(0, 430); w0 = true; }
  ImGui::BeginChild("tree", {0, 0}, false);
  if (!liveName.empty()) { ImGui::TextColored({0.4f, 1, 0.5f, 1}, "%s %s  -  %s", tr("Live:", "مباشر:"), liveName.c_str(), live.value("task", std::string()).c_str()); }
  int moveUp = -1, moveDown = -1, del = -1;
  std::function<void(BtNode&, int, BtNode*)> rowFn = [&](BtNode& n, int depth, BtNode* parent) {
    const BtNodeDef* d = btNodeDef(n.type); int kind = d ? d->kind : 2; ImGui::PushID(n.id);
    ImVec2 p = ImGui::GetCursorScreenPos(); ImDrawList* dl = ImGui::GetWindowDrawList(); float x = p.x + depth * 22.f, w = ImGui::GetContentRegionAvail().x - depth * 22.f;
    std::string title = d ? trs(d->en, d->ar) : n.type; if (!n.name.empty()) title = n.name + "  (" + title + ")";
    auto val = [](const json& v) { if (v.is_string()) return v.get<std::string>(); if (v.is_number()) { char b[32]; std::snprintf(b, sizeof b, "%g", v.get<double>()); return std::string(b); } if (v.is_boolean()) return std::string(v.get<bool>() ? "yes" : "no"); return v.dump(); };
    std::string sub; if (n.type == "Condition") sub = n.params.value("if", std::string()); else if (n.type == "SetValue") sub = val(n.params.value("key", json(""))) + " = " + val(n.params.value("value", json("")));
    else if (n.type == "Wait") { sub = val(n.params.value("seconds", json(1))) + " s"; if (n.params.value("random", 0.0) > 0) sub += " +- " + val(n.params["random"]); }
    else for (auto& [k, v] : n.params.items()) { if (!sub.empty()) sub += "  ·  "; sub += k + " " + val(v); }
    if (sub.size() > 60) sub = sub.substr(0, 57) + "...";
    float hh = sub.empty() ? 26 : 40; ImGui::SetCursorScreenPos({x, p.y}); bool clicked = ImGui::InvisibleButton("n", {std::max(60.f, w), hh}); bool hov = ImGui::IsItemHovered();
    int st = live.is_object() && live.contains("status") && n.id < (int)live["status"].size() ? live["status"][n.id].get<int>() : -1;
    ImU32 bg = btSel == n.id ? IM_COL32(60, 80, 110, 255) : hov ? IM_COL32(48, 52, 60, 255) : IM_COL32(38, 41, 47, 255);
    dl->AddRectFilled({x, p.y}, {x + w, p.y + hh - 3}, bg, 4); dl->AddRectFilled({x, p.y}, {x + 5, p.y + hh - 3}, btKindColor(kind), 4);
    if (st >= 0) dl->AddRect({x, p.y}, {x + w, p.y + hh - 3}, st == 0 ? IM_COL32(255, 200, 60, 255) : st == 1 ? IM_COL32(80, 220, 110, 255) : IM_COL32(230, 80, 70, 255), 4, 0, 2);
    dl->AddText({x + 12, p.y + 4}, IM_COL32(235, 235, 240, 255), title.c_str()); if (!sub.empty()) dl->AddText({x + 12, p.y + 21}, IM_COL32(160, 170, 180, 255), sub.c_str());
    if (clicked) btSel = n.id;
    if (parent && ImGui::BeginPopupContextItem("ctx")) { if (ImGui::MenuItem(tr("Move Up", "فوق"))) moveUp = n.id; if (ImGui::MenuItem(tr("Move Down", "تحت"))) moveDown = n.id; if (ImGui::MenuItem(tr("Delete", "حذف"))) del = n.id; ImGui::EndPopup(); }
    ImGui::SetCursorScreenPos({p.x, p.y + hh}); ImGui::PopID();
    for (auto& k : n.kids) rowFn(k, depth + 1, &n);
  };
  rowFn(T.root, 0, nullptr);
  ImGui::EndChild(); ImGui::NextColumn();
  ImGui::BeginChild("props", {0, 0}, false);
  BtNode* parent = nullptr; BtNode* N = btFind(T.root, btSel, &parent);
  if (N) { const BtNodeDef* d = btNodeDef(N->type); int kind = d ? d->kind : 2;
    ImGui::TextColored(ImColor(btKindColor(kind)), "%s", d ? trs(d->en, d->ar).c_str() : N->type.c_str()); if (d) { ImGui::PushTextWrapPos(); ImGui::TextDisabled("%s", trs(d->help, d->helpAr).c_str()); ImGui::PopTextWrapPos(); }
    ImGui::SetNextItemWidth(220); ch |= ImGui::InputTextWithHint(tr("Name", "الاسم"), tr("(optional)", "(اختياري)"), &N->name);
    ch |= paramsUi(N->params);
    if (N->type == "Condition") { std::string err; evalExpr(N->params.value("if", std::string()), [](const std::string&) { return 0.f; }, &err); if (!err.empty()) ImGui::TextColored({1, 0.45f, 0.4f, 1}, "%s", err.c_str());
      ImGui::TextDisabled("%s", tr("Values: distance, seesPlayer, hearsPlayer, home, moving, random, time, and the blackboard's keys. && || ! < > == ...", "القيم: distance المسافة للاعب، seesPlayer يشوف اللاعب، hearsPlayer يسمعه، home البعد عن البداية، moving، random، time، ومفاتيح السبورة.")); }
    bool canKids = kind == 0 || (kind == 1 && N->kids.empty());
    ImGui::BeginDisabled(!canKids); if (ImGui::Button(tr("+ Add Child", "+ أضف ابن"))) ImGui::OpenPopup("addKid"); ImGui::EndDisabled();
    if (ImGui::BeginPopup("addKid")) { const char* heads[] = {"Composites", "Decorators", "Tasks"}; const char* headsAr[] = {"تحكم", "شروط وتعديل", "مهام"};
      for (int kd = 0; kd < 3; kd++) { ImGui::TextDisabled("%s", tr(heads[kd], headsAr[kd]));
        for (int i = 0; i < BT_NODE_COUNT; i++) if (BT_NODES[i].kind == kd) { std::string lb = trs(BT_NODES[i].en, BT_NODES[i].ar) + "##" + BT_NODES[i].type;
          if (ImGui::MenuItem(lb.c_str())) { int c = 0; json nj = {{"type", BT_NODES[i].type}}; BtNode nn = btNodeFromJson(nj, c); nn.id = 1 << 20; N->kids.push_back(nn);   // marked, to select it once numbered
            int cc = 0; std::function<int(BtNode&)> findNew = [&](BtNode& x) -> int { if (x.id == (1 << 20)) return 1; for (auto& k : x.kids) if (findNew(k)) return 1; return 0; }; (void)findNew;
            std::function<void(BtNode&)> num = [&](BtNode& x) { bool mark = x.id == (1 << 20); x.id = cc++; if (mark) btSel = x.id; for (auto& k : x.kids) num(k); }; num(T.root); ch = true; } } }
      ImGui::EndPopup(); }
    if (parent) { ImGui::SameLine(); if (ImGui::Button(tr("Delete", "حذف"))) del = N->id; ImGui::SameLine(); if (ImGui::ArrowButton("up", ImGuiDir_Up)) moveUp = N->id; ImGui::SameLine(); if (ImGui::ArrowButton("dn", ImGuiDir_Down)) moveDown = N->id; }
    else { ImGui::SameLine(); ImGui::BeginDisabled(kind == 2); if (ImGui::Button(tr("Change Root", "غيّر الجذر"))) ImGui::OpenPopup("root"); ImGui::EndDisabled();
      if (ImGui::BeginPopup("root")) { for (int i = 0; i < BT_NODE_COUNT; i++) if (BT_NODES[i].kind == 0 && ImGui::MenuItem(trs(BT_NODES[i].en, BT_NODES[i].ar).c_str())) { N->type = BT_NODES[i].type; ch = true; } ImGui::EndPopup(); } } }
  else ImGui::TextDisabled("%s", tr("Click a node to change it.", "اضغط على عقدة عشان تعدلها."));
  ImGui::Separator(); ImGui::TextUnformatted(tr("Blackboard (the AI's values)", "السبورة (قيم الذكاء)"));
  { std::string delKey;
    for (auto& [k, v] : T.blackboard.items()) { ImGui::PushID(k.c_str()); ImGui::SetNextItemWidth(180);
      if (v.is_number()) { float f = v; if (ImGui::DragFloat(k.c_str(), &f, 0.1f)) { v = f; ch = true; } } else if (v.is_boolean()) { bool b = v; if (ImGui::Checkbox(k.c_str(), &b)) { v = b; ch = true; } }
      else { std::string s = v.is_string() ? v.get<std::string>() : v.dump(); if (ImGui::InputText(k.c_str(), &s)) { v = s; ch = true; } }
      ImGui::SameLine(); if (ImGui::SmallButton("x")) delKey = k;
      if (live.is_object() && live.contains("blackboard") && live["blackboard"].contains(k)) { ImGui::SameLine(); ImGui::TextColored({0.4f, 1, 0.5f, 1}, "%s", live["blackboard"][k].dump().c_str()); }
      ImGui::PopID(); }
    if (!delKey.empty()) { T.blackboard.erase(delKey); ch = true; }
    ImGui::SetNextItemWidth(140); ImGui::InputTextWithHint("##nk", tr("new key", "مفتاح جديد"), &btNewKey); ImGui::SameLine();
    if (ImGui::Button(tr("+ Number", "+ رقم")) && !btNewKey.empty()) { T.blackboard[btNewKey] = 0; btNewKey.clear(); ch = true; } ImGui::SameLine();
    if (ImGui::Button(tr("+ Text", "+ نص")) && !btNewKey.empty()) { T.blackboard[btNewKey] = ""; btNewKey.clear(); ch = true; } ImGui::SameLine();
    if (ImGui::Button(tr("+ Bool", "+ صح/غلط")) && !btNewKey.empty()) { T.blackboard[btNewKey] = false; btNewKey.clear(); ch = true; }
    ImGui::TextDisabled("sightRange, sightAngle, hearRange: %s", tr("how far / wide it sees and hears", "قد إيش يشوف ويسمع")); }
  ImGui::EndChild(); ImGui::Columns(1);
  // moving / deleting nodes
  auto withParent = [&](int id, auto fn) { BtNode* par = nullptr; if (btFind(T.root, id, &par) && par) { for (size_t i = 0; i < par->kids.size(); i++) if (par->kids[i].id == id) { fn(*par, i); break; } } };
  if (del >= 0) { withParent(del, [&](BtNode& par, size_t i) { par.kids.erase(par.kids.begin() + i); }); btSel = 0; ch = true; }
  if (moveUp >= 0) withParent(moveUp, [&](BtNode& par, size_t i) { if (i > 0) { std::swap(par.kids[i], par.kids[i - 1]); ch = true; } });
  if (moveDown >= 0) withParent(moveDown, [&](BtNode& par, size_t i) { if (i + 1 < par.kids.size()) { std::swap(par.kids[i], par.kids[i + 1]); ch = true; } });
  if (ch) { int c = 0; int selBefore = btSel; btRenumber(T.root, c); (void)selBefore; it->second = T.toJson(); if (!ImGui::IsAnyItemActive()) touch(); else dirty = true; }
  ImGui::End();
}

// ================================================================= State Machine Editor
void Editor::drawStateMachine() {
  ImGui::SetNextWindowSize({820, 520}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("State Machine", &wSm)) { ImGui::End(); return; }
  assetBar(*this, P.animGraphs, smOpen, "animGraph", "SM_Character", renameBuf_);
  auto it = P.animGraphs.find(smOpen);
  if (it == P.animGraphs.end()) { ImGui::TextDisabled("%s", tr("A State Machine picks a model's animation by itself: states (Idle, Walk, Jump, Attack...) and when to go from one to another. Press + New, then set it in the actor's Details > AI.", "آلة الحالات تختار حركة المودل لحالها: حالات (وقوف، مشي، قفز، هجوم...) ومتى ينتقل من وحدة لثانية. اضغط + جديد، وبعدين حطها في تفاصيل الممثل."));
    ImGui::End(); return; }
  AnimGraph G = AnimGraph::fromJson(it->second); bool ch = false;
  std::string liveState; if (playing && game) for (auto& a : L().actors) if (a.animGraph == smOpen) { liveState = game->agState(a.id); if (!liveState.empty()) break; }
  // the graph: states round a circle, arrows for the transitions
  float gh = 220; ImGui::BeginChild("graph", {0, gh}, true); ImDrawList* dl = ImGui::GetWindowDrawList(); ImVec2 o = ImGui::GetCursorScreenPos(), sz = ImGui::GetContentRegionAvail();
  ImVec2 c(o.x + sz.x * 0.5f, o.y + sz.y * 0.5f); float rx = sz.x * 0.36f, ry = sz.y * 0.32f; std::map<std::string, ImVec2> at; int n = (int)G.states.size();
  for (int i = 0; i < n; i++) { float a = -1.5708f + 6.2831853f * i / std::max(1, n); at[G.states[i].name] = n == 1 ? c : ImVec2(c.x + std::cos(a) * rx, c.y + std::sin(a) * ry); }
  for (auto& t : G.trans) { if (!at.count(t.to)) continue; ImVec2 b = at[t.to]; std::vector<ImVec2> froms; if (t.from == "*") froms.push_back({o.x + 30, o.y + 20}); else if (at.count(t.from)) froms.push_back(at[t.from]);
    for (ImVec2 a : froms) { ImVec2 d(b.x - a.x, b.y - a.y); float L = std::sqrt(d.x * d.x + d.y * d.y); if (L < 1) continue; d.x /= L; d.y /= L; ImVec2 nrm(-d.y * 6, d.x * 6);
      ImVec2 a2(a.x + nrm.x + d.x * 50, a.y + nrm.y + d.y * 16), b2(b.x + nrm.x - d.x * 50, b.y + nrm.y - d.y * 16);
      dl->AddLine(a2, b2, IM_COL32(170, 180, 200, 220), 2); dl->AddTriangleFilled(b2, {b2.x - d.x * 10 + nrm.x, b2.y - d.y * 10 + nrm.y}, {b2.x - d.x * 10 - nrm.x, b2.y - d.y * 10 - nrm.y}, IM_COL32(170, 180, 200, 220)); } }
  if (std::any_of(G.trans.begin(), G.trans.end(), [](const AgTrans& t) { return t.from == "*"; })) dl->AddText({o.x + 8, o.y + 6}, IM_COL32(170, 180, 200, 255), tr("Any State", "أي حالة"));
  for (auto& s : G.states) { ImVec2 p = at[s.name]; ImVec2 ts = ImGui::CalcTextSize(s.name.c_str()); float w = std::max(90.f, ts.x + 24);
    bool cur = s.name == liveState, entry = s.name == G.entry;
    dl->AddRectFilled({p.x - w / 2, p.y - 16}, {p.x + w / 2, p.y + 16}, cur ? IM_COL32(200, 140, 40, 255) : s.name == smSel ? IM_COL32(60, 90, 130, 255) : IM_COL32(45, 50, 58, 255), 6);
    dl->AddRect({p.x - w / 2, p.y - 16}, {p.x + w / 2, p.y + 16}, entry ? IM_COL32(90, 220, 120, 255) : IM_COL32(90, 100, 110, 255), 6, 0, entry ? 2.f : 1.f);
    dl->AddText({p.x - ts.x / 2, p.y - ts.y / 2}, IM_COL32_WHITE, s.name.c_str());
    ImGui::SetCursorScreenPos({p.x - w / 2, p.y - 16}); ImGui::PushID(s.name.c_str()); if (ImGui::InvisibleButton("st", {w, 32})) smSel = s.name; ImGui::PopID(); }
  ImGui::EndChild();
  if (ImGui::BeginTabBar("smt")) {
    if (ImGui::BeginTabItem(tr("States", "الحالات"))) {
      ImGui::SetNextItemWidth(200); if (ImGui::BeginCombo(tr("Entry", "البداية"), G.entry.c_str())) { for (auto& s : G.states) if (ImGui::Selectable(s.name.c_str(), s.name == G.entry)) { G.entry = s.name; ch = true; } ImGui::EndCombo(); }
      ImGui::SameLine(); if (ImGui::Button(tr("+ State", "+ حالة"))) { AgState s; s.name = "State" + std::to_string(G.states.size() + 1); s.anim = "Idle"; G.states.push_back(s); smSel = s.name; ch = true; }
      int delS = -1;
      for (size_t i = 0; i < G.states.size(); i++) { AgState& s = G.states[i]; ImGui::PushID((int)i); bool open = ImGui::CollapsingHeader((s.name + "###h").c_str(), s.name == smSel ? ImGuiTreeNodeFlags_DefaultOpen : 0);
        if (open) { std::string old = s.name; ImGui::SetNextItemWidth(180); if (ImGui::InputText(tr("Name", "الاسم"), &s.name, ImGuiInputTextFlags_EnterReturnsTrue) && !s.name.empty()) { for (auto& t : G.trans) { if (t.from == old) t.from = s.name; if (t.to == old) t.to = s.name; } if (G.entry == old) G.entry = s.name; smSel = s.name; ch = true; }
          bool space = !s.space.empty(); if (ImGui::Checkbox(tr("Blend Space (mix animations by a value)", "Blend Space (يخلط الحركات حسب قيمة)"), &space)) { if (space) { s.space = {{"Idle", 0.f}, {"Walk", 1.5f}, {"Run", 5.f}}; s.spaceParam = "speed"; } else s.space.clear(); ch = true; }
          if (s.space.empty()) { ImGui::SetNextItemWidth(180); ch |= ImGui::InputText(tr("Animation", "الحركة"), &s.anim); ImGui::SameLine(); ch |= ImGui::Checkbox(tr("Loop", "تكرار"), &s.loop); }
          else { ImGui::SetNextItemWidth(120); ch |= ImGui::InputText(tr("by", "حسب"), &s.spaceParam); int dz = -1;
            for (size_t k = 0; k < s.space.size(); k++) { ImGui::PushID((int)k); ImGui::SetNextItemWidth(140); ch |= ImGui::InputText("##a", &s.space[k].first); ImGui::SameLine(); ImGui::SetNextItemWidth(80); ch |= ImGui::DragFloat("##v", &s.space[k].second, 0.05f); ImGui::SameLine(); if (ImGui::SmallButton("x")) dz = (int)k; ImGui::PopID(); }
            if (dz >= 0) { s.space.erase(s.space.begin() + dz); ch = true; } if (ImGui::SmallButton("+")) { s.space.push_back({"Run", s.space.empty() ? 0.f : s.space.back().second + 1}); ch = true; } }
          ImGui::SetNextItemWidth(100); ch |= ImGui::DragFloat(tr("Speed", "السرعة"), &s.speed, 0.01f, 0, 10); ImGui::SameLine(); if (ImGui::Button(tr("Delete State", "حذف الحالة"))) delS = (int)i; }
        ImGui::PopID(); }
      if (delS >= 0) { std::string nm = G.states[delS].name; G.states.erase(G.states.begin() + delS); G.trans.erase(std::remove_if(G.trans.begin(), G.trans.end(), [&](const AgTrans& t) { return t.from == nm || t.to == nm; }), G.trans.end()); ch = true; }
      ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem(tr("Transitions", "الانتقالات"))) {
      if (ImGui::Button(tr("+ Transition", "+ انتقال")) && !G.states.empty()) { AgTrans t; t.from = G.states[0].name; t.to = G.states.size() > 1 ? G.states[1].name : G.states[0].name; t.cond = "speed > 0.5"; G.trans.push_back(t); ch = true; }
      ImGui::SameLine(); ImGui::TextDisabled("%s", tr("Values: the parameters, speed, moving, stateTime, animEnd. Scripts: stateMachine.set(actor, 'attack', 1)", "القيم: المتغيرات، speed السرعة، moving، stateTime الوقت بالحالة، animEnd انتهت الحركة. السكربت: stateMachine.set(actor, 'attack', 1)"));
      int delT = -1; auto stateCombo = [&](const char* id, std::string& v, bool any) { ImGui::SetNextItemWidth(130); if (ImGui::BeginCombo(id, v == "*" ? tr("Any State", "أي حالة") : v.c_str())) { if (any && ImGui::Selectable(tr("Any State", "أي حالة"), v == "*")) { v = "*"; ch = true; } for (auto& s : G.states) if (ImGui::Selectable(s.name.c_str(), s.name == v)) { v = s.name; ch = true; } ImGui::EndCombo(); } };
      if (ImGui::BeginTable("tt", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn(tr("From", "من")); ImGui::TableSetupColumn(tr("To", "إلى")); ImGui::TableSetupColumn(tr("When", "متى"), ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn(tr("Blend", "مزج")); ImGui::TableSetupColumn(tr("At End", "بالنهاية")); ImGui::TableSetupColumn(""); ImGui::TableHeadersRow();
        for (size_t i = 0; i < G.trans.size(); i++) { AgTrans& t = G.trans[i]; ImGui::PushID((int)i); ImGui::TableNextRow();
          ImGui::TableNextColumn(); stateCombo("##f", t.from, true); ImGui::TableNextColumn(); stateCombo("##t", t.to, false);
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ch |= ImGui::InputText("##c", &t.cond); { std::string err; evalExpr(t.cond, [](const std::string&) { return 0.f; }, &err); if (!err.empty()) { ImGui::SameLine(); ImGui::TextColored({1, 0.45f, 0.4f, 1}, "!"); if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", err.c_str()); } }
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(60); ch |= ImGui::DragFloat("##b", &t.blend, 0.01f, 0, 2, "%.2f");
          ImGui::TableNextColumn(); ch |= ImGui::Checkbox("##e", &t.atEnd); ImGui::TableNextColumn(); if (ImGui::SmallButton("x")) delT = (int)i; ImGui::PopID(); }
        ImGui::EndTable(); }
      if (delT >= 0) { G.trans.erase(G.trans.begin() + delT); ch = true; }
      ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem(tr("Parameters", "المتغيرات"))) { std::string delP;
      for (auto& [k, v] : G.params) { ImGui::PushID(k.c_str()); ImGui::SetNextItemWidth(120); ch |= ImGui::DragFloat(k.c_str(), &v, 0.05f); ImGui::SameLine(); if (ImGui::SmallButton("x")) delP = k; ImGui::PopID(); }
      if (!delP.empty()) { G.params.erase(delP); ch = true; }
      ImGui::SetNextItemWidth(140); ImGui::InputTextWithHint("##np", tr("new parameter", "متغير جديد"), &btNewKey); ImGui::SameLine(); if (ImGui::Button("+") && !btNewKey.empty()) { G.params[btNewKey] = 0; btNewKey.clear(); ch = true; }
      ImGui::EndTabItem(); }
    ImGui::EndTabBar(); }
  if (ch) { it->second = G.toJson(); if (!ImGui::IsAnyItemActive()) touch(); else dirty = true; }
  ImGui::End();
}

// ================================================================= Data Tables
void Editor::drawDataTables() {
  ImGui::SetNextWindowSize({760, 420}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Data Tables", &wTables)) { ImGui::End(); return; }
  assetBar(*this, P.tables, tableOpen, "table", "DT_Items", renameBuf_);
  auto it = P.tables.find(tableOpen);
  if (it == P.tables.end()) { ImGui::TextDisabled("%s", tr("A Data Table keeps rows of values (weapons, items, enemies, levels) that scripts read: dataTable.value('DT_Items', 'Pistol', 'Damage').", "جدول البيانات يحفظ صفوف قيم (أسلحة، أغراض، أعداء) تقراها السكربتات: dataTable.value('DT_Items', 'Pistol', 'Damage')."));
    ImGui::End(); return; }
  json& T = it->second; if (!T.contains("columns") || !T["columns"].is_array()) T["columns"] = json::array({"Name"}); if (!T.contains("rows") || !T["rows"].is_object()) T["rows"] = json::object();
  bool ch = false; json& cols = T["columns"]; json& rows = T["rows"];
  if (ImGui::Button(tr("+ Row", "+ صف"))) { std::string n = "Row"; for (int k = 1; rows.contains(n); k++) n = "Row" + std::to_string(k); rows[n] = json::object(); ch = true; }
  ImGui::SameLine(); if (ImGui::Button(tr("+ Column", "+ عمود"))) { std::string n = "Value"; for (int k = 1; std::find(cols.begin(), cols.end(), json(n)) != cols.end(); k++) n = "Value" + std::to_string(k); cols.push_back(n); ch = true; }
  ImGui::SameLine(); if (ImGui::Button(tr("Copy as CSV", "انسخ CSV"))) { ImGui::SetClipboardText(tableToCsv(T).c_str()); notify("Copied the table as CSV"); }
  ImGui::SameLine(); if (ImGui::Button(tr("Paste CSV", "الصق CSV"))) { const char* c = ImGui::GetClipboardText(); if (c && *c) { json t = tableFromCsv(c); if (!t["columns"].empty()) { T = t; ch = true; notify("Table from the clipboard's CSV"); } } }
  tip("From a spreadsheet: copy its cells (the first row names the columns, the first column the rows) and paste here.", "من جدول إكسل: انسخ الخلايا (الصف الأول أسماء الأعمدة، والعمود الأول أسماء الصفوف) والصقها هنا.");
  int nc = (int)cols.size(); std::string delRow, renRowFrom, renRowTo; int delCol = -1;
  if (nc > 0 && ImGui::BeginTable("dt", nc + 1, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable)) {
    ImGui::TableSetupScrollFreeze(1, 1);
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    for (int c = 0; c < nc; c++) { ImGui::TableNextColumn(); ImGui::PushID(c); std::string s = cols[c].is_string() ? cols[c].get<std::string>() : ""; ImGui::SetNextItemWidth(c ? -24 : -1);
      if (ImGui::InputText("##h", &s, ImGuiInputTextFlags_EnterReturnsTrue) && !s.empty()) { std::string old = cols[c]; for (auto& [_, r] : rows.items()) if (r.contains(old)) { r[s] = r[old]; r.erase(old); } cols[c] = s; ch = true; }
      if (c) { ImGui::SameLine(); if (ImGui::SmallButton("x")) delCol = c; } ImGui::PopID(); }
    ImGui::TableNextColumn();
    int ri = 0;
    for (auto& [name, row] : rows.items()) { ImGui::TableNextRow(); ImGui::PushID(ri++);
      ImGui::TableNextColumn(); std::string nm = name; ImGui::SetNextItemWidth(-1); if (ImGui::InputText("##rn", &nm, ImGuiInputTextFlags_EnterReturnsTrue) && !nm.empty() && !rows.contains(nm)) { renRowFrom = name; renRowTo = nm; }
      for (int c = 1; c < nc; c++) { ImGui::TableNextColumn(); ImGui::PushID(c); std::string col = cols[c]; json& v = row[col]; ImGui::SetNextItemWidth(-1);
        if (v.is_number()) { double d = v; if (ImGui::InputDouble("##v", &d, 0, 0, "%g")) { v = d; ch = true; } }
        else if (v.is_boolean()) { bool b = v; if (ImGui::Checkbox("##v", &b)) { v = b; ch = true; } }
        else { std::string s = v.is_string() ? v.get<std::string>() : ""; if (ImGui::InputText("##v", &s)) { char* e = nullptr; double d = std::strtod(s.c_str(), &e); if (!s.empty() && e && *e == 0) v = d; else v = s; ch = true; } }
        ImGui::PopID(); }
      ImGui::TableNextColumn(); if (ImGui::SmallButton("x")) delRow = name; ImGui::PopID(); }
    ImGui::EndTable(); }
  if (!renRowTo.empty()) { rows[renRowTo] = rows[renRowFrom]; rows.erase(renRowFrom); ch = true; }
  if (!delRow.empty()) { rows.erase(delRow); ch = true; }
  if (delCol > 0) { std::string col = cols[delCol]; cols.erase(cols.begin() + delCol); for (auto& [_, r] : rows.items()) r.erase(col); ch = true; }
  if (ch) { if (!ImGui::IsAnyItemActive()) touch(); else dirty = true; }
  ImGui::End();
}

// ================================================================= Dialogue Editor
static std::string setToText(const json& set) { std::string t; for (auto& [k, v] : set.items()) { if (!t.empty()) t += "; "; t += k + " = " + (v.is_string() ? v.get<std::string>() : v.dump()); } return t; }
static json textToSet(const std::string& t) { json o = json::object(); size_t i = 0;
  while (i < t.size()) { size_t e = t.find(';', i); if (e == std::string::npos) e = t.size(); std::string part = t.substr(i, e - i); size_t q = part.find('=');
    if (q != std::string::npos) { auto trim = [](std::string s) { while (!s.empty() && s.front() == ' ') s.erase(0, 1); while (!s.empty() && s.back() == ' ') s.pop_back(); return s; };
      std::string k = trim(part.substr(0, q)), v = trim(part.substr(q + 1)); if (!k.empty()) o[k] = v; }
    i = e + 1; }
  return o; }
void Editor::drawDialogueEditor() {
  ImGui::SetNextWindowSize({940, 560}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Dialogue Editor", &wDlg)) { ImGui::End(); return; }
  std::string was = dlgOpen; assetBar(*this, P.dialogues, dlgOpen, "dialogue", "DLG_Hello", renameBuf_); if (was != dlgOpen) { dlgSel = 0; dlgPrevNode.clear(); }
  auto it = P.dialogues.find(dlgOpen);
  if (it == P.dialogues.end()) { ImGui::TextDisabled("%s", tr("A Dialogue is a conversation: lines said by speakers, choices for the player, conditions and values (a pass, the gold), events for scripts. Press + New.", "المحادثة: جمل يقولها المتكلمين، خيارات للاعب، شروط وقيم (تصريح، الذهب)، وأحداث للسكربتات. اضغط + جديد."));
    ImGui::End(); return; }
  Dialogue D = Dialogue::fromJson(it->second); bool ch = false;
  std::vector<std::string> ids; for (auto& n : D.nodes) ids.push_back(n.id);
  auto nodeCombo = [&](const char* id, std::string& v, bool allowEnd) { ImGui::SetNextItemWidth(160);
    if (ImGui::BeginCombo(id, v.empty() ? tr("(the end)", "(النهاية)") : v.c_str())) { if (allowEnd && ImGui::Selectable(tr("(the end)", "(النهاية)"), v.empty())) { v.clear(); ch = true; }
      for (auto& n : D.nodes) { std::string lb = n.id + "  " + (n.text.size() > 30 ? n.text.substr(0, 30) + "..." : n.text); if (ImGui::Selectable(lb.c_str(), v == n.id)) { v = n.id; ch = true; } } ImGui::EndCombo(); } };
  ImGui::SameLine(); ImGui::TextUnformatted(tr("Start", "البداية")); ImGui::SameLine(); nodeCombo("##start", D.start, false);
  ImGui::SameLine(); ch |= ImGui::Checkbox(tr("Hold the player", "يوقف اللاعب"), &D.lockPlayer);
  ImGui::SameLine(); if (ImGui::Button(tr("Speakers", "المتكلمين"))) ImGui::OpenPopup("spk");
  if (ImGui::BeginPopup("spk")) { std::string del;
    for (auto& [nm, c] : D.speakers) { ImGui::PushID(nm.c_str()); ch |= ImGui::ColorEdit3("##c", &c.x, ImGuiColorEditFlags_NoInputs); ImGui::SameLine(); ImGui::TextUnformatted(nm.c_str()); ImGui::SameLine(); if (ImGui::SmallButton("x")) del = nm; ImGui::PopID(); }
    if (!del.empty()) { D.speakers.erase(del); ch = true; }
    ImGui::SetNextItemWidth(140); ImGui::InputTextWithHint("##ns", tr("name", "الاسم"), &btNewKey); ImGui::SameLine(); if (ImGui::Button("+") && !btNewKey.empty()) { D.speakers[btNewKey] = glm::vec3(1, 0.85f, 0.45f); btNewKey.clear(); ch = true; }
    ImGui::EndPopup(); }
  ImGui::Columns(3, "dlgc", true); static bool w0 = false; if (!w0) { ImGui::SetColumnWidth(0, 250); ImGui::SetColumnWidth(1, 420); w0 = true; }
  // the lines
  ImGui::BeginChild("lines", {0, 0}, false);
  if (ImGui::Button(tr("+ Line", "+ جملة"))) { DlgNode n; int k = (int)D.nodes.size() + 1; do { n.id = "n" + std::to_string(k++); } while (D.node(n.id)); n.speaker = D.speakers.empty() ? "" : D.speakers.begin()->first; n.text = "...";
    if (dlgSel >= 0 && dlgSel < (int)D.nodes.size() && D.nodes[dlgSel].next.empty() && D.nodes[dlgSel].choices.empty()) D.nodes[dlgSel].next = n.id;   // after the selected line
    D.nodes.push_back(n); dlgSel = (int)D.nodes.size() - 1; ch = true; }
  for (size_t i = 0; i < D.nodes.size(); i++) { const DlgNode& n = D.nodes[i]; ImGui::PushID((int)i);
    glm::vec3 c(0.8f); auto sp = D.speakers.find(n.speaker); if (sp != D.speakers.end()) c = sp->second;
    std::string head = n.id + (n.id == D.start ? "  (start)" : ""); bool selN = (int)i == dlgSel;
    if (ImGui::Selectable(("##" + n.id).c_str(), selN, 0, {0, ImGui::GetTextLineHeight() * 2.4f})) dlgSel = (int)i;
    ImVec2 p = ImGui::GetItemRectMin(); ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddText({p.x + 4, p.y + 2}, IM_COL32(170, 170, 180, 255), head.c_str()); dl->AddText({p.x + 80, p.y + 2}, ImColor(c.r, c.g, c.b), visualText(n.speaker).c_str());
    std::string pv = n.text.size() > 40 ? n.text.substr(0, 40) + "..." : n.text; if (!n.choices.empty()) pv = "[" + std::to_string(n.choices.size()) + "] " + pv;
    dl->AddText({p.x + 4, p.y + ImGui::GetTextLineHeight() * 1.15f}, IM_COL32(225, 225, 230, 255), visualText(pv).c_str());
    ImGui::PopID(); }
  ImGui::EndChild(); ImGui::NextColumn();
  // the selected line
  ImGui::BeginChild("line", {0, 0}, false);
  if (dlgSel >= 0 && dlgSel < (int)D.nodes.size()) { DlgNode& n = D.nodes[dlgSel]; std::string oldId = n.id;
    ImGui::SetNextItemWidth(120); if (ImGui::InputText(tr("ID", "المعرّف"), &n.id, ImGuiInputTextFlags_EnterReturnsTrue) && !n.id.empty()) {   // renamed: everything that went to it follows
      for (auto& q : D.nodes) { if (q.next == oldId) q.next = n.id; for (auto& c : q.choices) if (c.next == oldId) c.next = n.id; } if (D.start == oldId) D.start = n.id; ch = true; }
    ImGui::SameLine(); ImGui::SetNextItemWidth(150);
    if (ImGui::BeginCombo(tr("Speaker", "المتكلم"), n.speaker.c_str())) { if (ImGui::Selectable(tr("(nobody: a narrator)", "(بدون: راوي)"), n.speaker.empty())) { n.speaker.clear(); ch = true; }
      for (auto& [nm, _] : D.speakers) if (ImGui::Selectable(nm.c_str(), n.speaker == nm)) { n.speaker = nm; ch = true; } ImGui::EndCombo(); }
    ch |= ImGui::InputTextMultiline("##txt", &n.text, {-1, ImGui::GetTextLineHeight() * 4});
    if (hasRtl(n.text)) { ImGui::TextDisabled("%s", visualText(n.text).c_str()); }
    ImGui::TextUnformatted(tr("Next", "بعدها")); ImGui::SameLine(); nodeCombo("##next", n.next, true);
    ImGui::SameLine(); ImGui::SetNextItemWidth(70); ch |= ImGui::DragFloat(tr("auto (s)", "تلقائي (ث)"), &n.wait, 0.05f, 0, 30, n.wait > 0 ? "%.1f" : "off");
    ImGui::SetNextItemWidth(-1); ch |= ImGui::InputTextWithHint("##if", tr("only if (a condition: met && gold > 5)", "بس إذا (شرط: met && gold > 5)"), &n.cond);
    { std::string st = setToText(n.set); ImGui::SetNextItemWidth(-1); if (ImGui::InputTextWithHint("##set", tr("set values: met = 1; gold = gold - 5", "يعيّن قيم: met = 1; gold = gold - 5"), &st)) { n.set = textToSet(st); ch = true; } }
    ImGui::SetNextItemWidth(-1); ch |= ImGui::InputTextWithHint("##ev", tr("event for scripts: dialogue.on('Name', fn)", "حدث للسكربتات: dialogue.on('Name', fn)"), &n.event);
    ImGui::Separator(); ImGui::TextUnformatted(tr("Choices (the player picks one)", "الخيارات (اللاعب يختار واحد)")); ImGui::SameLine(); if (ImGui::SmallButton("+")) { DlgChoice c; c.text = "..."; n.choices.push_back(c); ch = true; }
    int delC = -1;
    for (size_t k = 0; k < n.choices.size(); k++) { DlgChoice& c = n.choices[k]; ImGui::PushID((int)k + 1000);
      ImGui::SetNextItemWidth(-90); ch |= ImGui::InputText("##ct", &c.text); ImGui::SameLine(); if (ImGui::SmallButton(tr("Delete", "حذف"))) delC = (int)k;
      ImGui::Indent(14); ImGui::TextUnformatted(tr("goes to", "يروح")); ImGui::SameLine(); nodeCombo("##cn", c.next, true);
      ImGui::SameLine(); ImGui::SetNextItemWidth(-1); ch |= ImGui::InputTextWithHint("##ci", tr("only if", "بس إذا"), &c.cond);
      { std::string st = setToText(c.set); ImGui::SetNextItemWidth(180); if (ImGui::InputTextWithHint("##cs", tr("set values", "يعيّن قيم"), &st)) { c.set = textToSet(st); ch = true; } }
      ImGui::SameLine(); ImGui::SetNextItemWidth(-1); ch |= ImGui::InputTextWithHint("##ce", tr("event", "حدث"), &c.event); ImGui::Unindent(14); ImGui::Spacing(); ImGui::PopID(); }
    if (delC >= 0) { n.choices.erase(n.choices.begin() + delC); ch = true; }
    ImGui::Separator(); if (ImGui::Button(tr("Delete Line", "حذف الجملة"))) { std::string gone = n.id; D.nodes.erase(D.nodes.begin() + dlgSel);
      for (auto& q : D.nodes) { if (q.next == gone) q.next.clear(); for (auto& c : q.choices) if (c.next == gone) c.next.clear(); } dlgSel = std::max(0, dlgSel - 1); ch = true; } }
  ImGui::EndChild(); ImGui::NextColumn();
  // try it here: the conversation as the player will see it, with its values
  ImGui::BeginChild("try", {0, 0}, false);
  ImGui::TextUnformatted(tr("Try it", "جرّبها")); ImGui::SameLine(); if (ImGui::SmallButton(tr("From the start", "من البداية"))) { dlgPrevNode = D.start; dlgPrevVars = json::object(); }
  auto val = [&](const std::string& q) -> float { if (!dlgPrevVars.contains(q)) return 0; const json& v = dlgPrevVars[q]; return v.is_number() ? v.get<float>() : v.is_boolean() ? (v.get<bool>() ? 1.f : 0.f) : 0.f; };
  auto apply = [&](const json& set) { for (auto& [k, v] : set.items()) { if (v.is_string()) { std::string err; float x = evalExpr(v.get<std::string>(), val, &err); dlgPrevVars[k] = err.empty() ? json(x) : v; } else dlgPrevVars[k] = v; } };
  auto enter = [&](std::string id) { for (int g = 0; g < 32; g++) { const DlgNode* q = id.empty() ? nullptr : D.node(id); if (!q) { dlgPrevNode = "#end"; return; }
      if (!evalCond(q->cond, val)) { id = q->next; continue; } apply(q->set); dlgPrevNode = id; if (q->text.empty() && q->choices.empty()) { id = q->next; continue; } return; } dlgPrevNode = "#end"; };
  if (dlgPrevNode.empty()) ImGui::TextDisabled("%s", tr("Press From the start.", "اضغط من البداية."));
  else if (dlgPrevNode == "#end") ImGui::TextDisabled("%s", tr("(the end)", "(النهاية)"));
  else if (const DlgNode* q = D.node(dlgPrevNode)) {
    glm::vec3 c(1, 0.85f, 0.45f); auto sp = D.speakers.find(q->speaker); if (sp != D.speakers.end()) c = sp->second;
    ImGui::TextColored(ImColor(c.r, c.g, c.b), "%s", visualText(q->speaker).c_str()); ImGui::PushTextWrapPos(); ImGui::TextUnformatted(visualText(q->text).c_str()); ImGui::PopTextWrapPos();
    if (!q->event.empty()) ImGui::TextColored({0.5f, 0.9f, 1, 1}, "event: %s", q->event.c_str());
    int shown = 0; for (size_t k = 0; k < q->choices.size(); k++) { const DlgChoice& cc = q->choices[k]; if (!evalCond(cc.cond, val)) continue; shown++;
      if (ImGui::Button((std::to_string(shown) + ". " + visualText(cc.text) + "##pc" + std::to_string(k)).c_str())) { apply(cc.set); enter(cc.next); break; } }
    if (q->choices.empty() && ImGui::Button(tr("Next >", "التالي <"))) enter(q->next); }
  ImGui::Separator(); ImGui::TextUnformatted(tr("Values", "القيم")); for (auto& [k, v] : dlgPrevVars.items()) ImGui::Text("%s = %s", k.c_str(), v.dump().c_str());
  { static std::string nk; ImGui::SetNextItemWidth(90); ImGui::InputTextWithHint("##pk", "gold", &nk); ImGui::SameLine(); static float nv = 10; ImGui::SetNextItemWidth(60); ImGui::DragFloat("##pv", &nv); ImGui::SameLine(); if (ImGui::SmallButton(tr("Set", "عيّن")) && !nk.empty()) dlgPrevVars[nk] = nv; }
  ImGui::EndChild(); ImGui::Columns(1);
  if (ch) { it->second = D.toJson(); if (!ImGui::IsAnyItemActive()) touch(); else dirty = true; }
  ImGui::End();
}

// ================================================================= Quest Editor
void Editor::drawQuestEditor() {
  ImGui::SetNextWindowSize({720, 460}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Quest Editor", &wQuest)) { ImGui::End(); return; }
  assetBar(*this, P.quests, questOpen, "quest", "Q_Main", renameBuf_);
  auto it = P.quests.find(questOpen);
  if (it == P.quests.end()) { ImGui::TextDisabled("%s", tr("A Quest is a list of objectives shown to the player; each is done when a condition on the story's values holds (story.set / dialogue values), or a script completes it. Press + New.", "المهمة قائمة أهداف تطلع للاعب؛ كل هدف ينتهي لما يتحقق شرط على قيم القصة، أو سكربت ينهيه. اضغط + جديد."));
    ImGui::End(); return; }
  Quest Q = Quest::fromJson(it->second); bool ch = false;
  ImGui::SetNextItemWidth(320); ch |= ImGui::InputText(tr("Title", "العنوان"), &Q.title);
  ImGui::SetNextItemWidth(-1); ch |= ImGui::InputTextWithHint("##desc", tr("description", "الوصف"), &Q.description);
  ch |= ImGui::Checkbox(tr("Starts with the game", "تبدأ مع اللعبة"), &Q.autoStart); ImGui::SameLine(); ch |= ImGui::Checkbox(tr("In order", "بالترتيب"), &Q.ordered);
  ImGui::SameLine(); ImGui::SetNextItemWidth(160);
  if (ImGui::BeginCombo(tr("Then", "بعدها"), Q.nextQuest.empty() ? tr("(nothing)", "(ولا شيء)") : Q.nextQuest.c_str())) { if (ImGui::Selectable(tr("(nothing)", "(ولا شيء)"), Q.nextQuest.empty())) { Q.nextQuest.clear(); ch = true; }
    for (auto& [n, _] : P.quests) if (n != questOpen && ImGui::Selectable(n.c_str(), Q.nextQuest == n)) { Q.nextQuest = n; ch = true; } ImGui::EndCombo(); }
  ImGui::Separator(); ImGui::TextUnformatted(tr("Objectives", "الأهداف")); ImGui::SameLine(); if (ImGui::SmallButton("+")) { QuestObj o; o.id = "o" + std::to_string(Q.objectives.size() + 1); o.text = "..."; Q.objectives.push_back(o); ch = true; }
  int del = -1, up = -1;
  if (ImGui::BeginTable("qo", 6, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
    ImGui::TableSetupColumn("ID"); ImGui::TableSetupColumn(tr("Text", "النص"), ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn(tr("Done when", "ينتهي إذا"), ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn(tr("Count", "العدد")); ImGui::TableSetupColumn(tr("Optional", "اختياري")); ImGui::TableSetupColumn(""); ImGui::TableHeadersRow();
    for (size_t i = 0; i < Q.objectives.size(); i++) { QuestObj& o = Q.objectives[i]; ImGui::PushID((int)i); ImGui::TableNextRow();
      ImGui::TableNextColumn(); ImGui::SetNextItemWidth(80); ch |= ImGui::InputText("##id", &o.id);
      ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); ch |= ImGui::InputText("##t", &o.text);
      ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1);
      if (o.count > 0) ch |= ImGui::InputTextWithHint("##c", tr("the value counted: coins", "القيمة المعدودة: coins"), &o.countOf); else ch |= ImGui::InputTextWithHint("##d", "talked_guard && gate_open", &o.done);
      ImGui::TableNextColumn(); ImGui::SetNextItemWidth(60); ch |= ImGui::DragInt("##n", &o.count, 0.1f, 0, 9999, o.count > 0 ? "%d" : "-");
      ImGui::TableNextColumn(); ch |= ImGui::Checkbox("##o", &o.optional);
      ImGui::TableNextColumn(); if (i > 0 && ImGui::ArrowButton("u", ImGuiDir_Up)) up = (int)i; ImGui::SameLine(); if (ImGui::SmallButton("x")) del = (int)i;
      ImGui::PopID(); }
    ImGui::EndTable(); }
  if (del >= 0) { Q.objectives.erase(Q.objectives.begin() + del); ch = true; }
  if (up > 0) { std::swap(Q.objectives[up], Q.objectives[up - 1]); ch = true; }
  ImGui::TextDisabled("%s", tr("Scripts: quest.start('Name'), story.set('talked_guard', 1), story.add('coins'). A dialogue line's event quest:Name starts a quest.", "السكربت: quest.start('Name')، story.set('talked_guard', 1)، story.add('coins'). حدث quest:Name في جملة محادثة يبدأ المهمة."));
  if (ch) { it->second = Q.toJson(); if (!ImGui::IsAnyItemActive()) touch(); else dirty = true; }
  ImGui::End();
}

// Details > AI: the actor's Behavior Tree and State Machine
bool Editor::directorDetails(Actor& a) {
  bool ch = false;
  auto pick = [&](const char* id, std::string& v, std::map<std::string, json>& m, const char* kind, const char* base, bool& win, std::string& open) {
    ImGui::SetNextItemWidth(-60); if (ImGui::BeginCombo(id, v.empty() ? tr("None", "ولا شيء") : v.c_str())) {
      if (ImGui::Selectable(tr("None", "ولا شيء"), v.empty())) { v.clear(); ch = true; }
      for (auto& [n, _] : m) if (ImGui::Selectable(n.c_str(), v == n)) { v = n; ch = true; }
      ImGui::Separator(); if (ImGui::Selectable(tr("+ New...", "+ جديد..."))) { v = newDirectorAsset(kind, std::string(base) + sanitizeName(a.name)); open = v; win = true; ch = true; }
      ImGui::EndCombo(); }
    ImGui::SameLine(); ImGui::PushID(id); ImGui::BeginDisabled(v.empty()); if (ImGui::Button(tr("Edit", "تعديل"))) { open = v; win = true; } ImGui::EndDisabled(); ImGui::PopID(); };
  ImGui::TextUnformatted(tr("Behavior Tree", "شجرة السلوك")); pick("##bt", a.behavior, P.behaviors, "behavior", "BT_", wBt, btOpen);
  if (a.type == "StaticMesh") { ImGui::TextUnformatted(tr("Animation State Machine", "آلة حالات الحركة")); pick("##sm", a.animGraph, P.animGraphs, "animGraph", "SM_", wSm, smOpen); }
  return ch;
}
}

// ================================================================= Widget Designer (like Unreal's UMG)
// A Widget Blueprint is a tree of the game's UI elements: {root: {type, name, props, kids}}. The preview is the game's own UI
// drawn into the window (the same code as in the game), so what is seen here is what the player sees; ui.widget(name) builds it.
#include "../ui.h"
namespace pge {
static const char* WG_TYPES[] = {"panel", "text", "button", "image", "input", "slider", "list", "grid", "tabs", "window"};
static bool wgContainer(const std::string& t) { return t == "panel" || t == "list" || t == "grid" || t == "window" || t == "tabs"; }
struct WgProp { const char* key; char kind; const char* opts; const char* en; const char* ar; };   // kind: c colour, n number, s text, b on/off, e one of opts, l length
static const WgProp WG_PROPS[] = {
  {"x", 'l', nullptr, "Left (px or %)", "يسار (بكسل أو %)"}, {"y", 'l', nullptr, "Top (px or %)", "أعلى (بكسل أو %)"},
  {"w", 'l', nullptr, "Width (px, %, fill)", "العرض (بكسل، %، fill)"}, {"h", 'l', nullptr, "Height (px, %, fill)", "الارتفاع (بكسل، %، fill)"},
  {"anchor", 'e', "top-left|top|top-right|left|center|right|bottom-left|bottom|bottom-right", "Anchor", "الإرساء"},
  {"layout", 'e', "free|row|column|grid", "Layout of the children", "ترتيب العناصر بداخله"}, {"gap", 'n', nullptr, "Gap", "المسافة بينها"},
  {"pad", 'n', nullptr, "Padding", "الحشوة"}, {"align", 'e', "start|center|end|stretch", "Align", "المحاذاة"}, {"justify", 'e', "start|center|end|between", "Justify", "التوزيع"},
  {"valign", 'e', "top|center|bottom", "Vertical align", "المحاذاة العمودية"}, {"cols", 'n', nullptr, "Columns (grid)", "الأعمدة (شبكة)"},
  {"dir", 'e', "auto|ltr|rtl", "Direction", "الاتجاه"},
  {"bg", 'c', nullptr, "Background", "الخلفية"}, {"color", 'c', nullptr, "Colour", "اللون"}, {"borderColor", 'c', nullptr, "Border colour", "لون الإطار"},
  {"radius", 'n', nullptr, "Corner radius", "تدوير الزوايا"}, {"opacity", 'n', nullptr, "Opacity (0-1)", "الشفافية (0-1)"}, {"shadow", 'n', nullptr, "Shadow", "الظل"},
  {"text", 's', nullptr, "Text", "النص"}, {"size", 'n', nullptr, "Text size", "حجم النص"}, {"bold", 'b', nullptr, "Bold", "عريض"}, {"wrap", 'b', nullptr, "Wrap lines", "التفاف الأسطر"},
  {"font", 's', nullptr, "Font (ui.loadFont)", "الخط (ui.loadFont)"}, {"image", 's', nullptr, "Image (a texture)", "الصورة (تكستشر)"},
  {"title", 's', nullptr, "Title (window)", "العنوان (نافذة)"}, {"placeholder", 's', nullptr, "Placeholder (input)", "النص الباهت (حقل)"},
  {"min", 'n', nullptr, "Min (slider)", "أقل قيمة (شريط)"}, {"max", 'n', nullptr, "Max (slider)", "أعلى قيمة (شريط)"}, {"step", 'n', nullptr, "Step (slider)", "الخطوة (شريط)"},
  {"value", 's', nullptr, "Value", "القيمة"}, {"visible", 'b', nullptr, "Visible", "ظاهر"}, {"disabled", 'b', nullptr, "Disabled", "معطّل"},
  {"modal", 'b', nullptr, "Frees the mouse (menu)", "يحرر الماوس (قائمة)"}, {"pause", 'b', nullptr, "Pauses the game", "يوقف اللعبة"},
  {"scroll", 'b', nullptr, "Scrolls", "يتمرر"}, {"clip", 'b', nullptr, "Clips its children", "يقص ما بداخله"},
  {"closable", 'b', nullptr, "Closable (window)", "يتقفل (نافذة)"}, {"movable", 'b', nullptr, "Movable (window)", "يتحرك (نافذة)"}, {"z", 'n', nullptr, "Draw order", "ترتيب الرسم"},
};
static json* wgAt(json& root, const std::vector<int>& path) { json* n = &root; for (int i : path) { if (!n->contains("kids") || i < 0 || i >= (int)(*n)["kids"].size()) return nullptr; n = &(*n)["kids"][i]; } return n; }
static std::string wgUnique(const json& root, const std::string& base) {
  std::set<std::string> used; std::function<void(const json&)> walk = [&](const json& n) { used.insert(n.value("name", "")); if (n.contains("kids")) for (auto& k : n["kids"]) walk(k); }; walk(root);
  std::string id = base; for (int k = 2; used.count(id); k++) id = base + std::to_string(k); return id; }
static json wgNew(const std::string& type, const json& root) {
  static const std::map<std::string, std::string> base = {{"panel", "Panel"}, {"text", "Text"}, {"button", "Button"}, {"image", "Image"}, {"input", "TextField"}, {"slider", "Slider"}, {"list", "List"}, {"grid", "Grid"}, {"tabs", "Tabs"}, {"window", "Window"}};
  json n = {{"type", type}, {"name", wgUnique(root, base.at(type))}, {"props", json::object()}, {"kids", json::array()}};
  json& p = n["props"];
  if (type == "text") { p["text"] = "Text"; p["size"] = 28; }
  else if (type == "button") { p["text"] = "Button"; p["w"] = 320; p["h"] = 64; p["size"] = 26; }
  else if (type == "panel") { p["layout"] = "column"; p["gap"] = 12; p["pad"] = 16; p["bg"] = "#00000080"; p["radius"] = 10; }
  else if (type == "list") { p["h"] = 300; p["w"] = 400; }
  else if (type == "grid") { p["cols"] = 4; }
  else if (type == "image") { p["w"] = 128; p["h"] = 128; p["bg"] = "#ffffff30"; }
  else if (type == "input") { p["placeholder"] = "Type here"; p["w"] = 360; }
  else if (type == "slider") { p["min"] = 0; p["max"] = 100; p["value"] = 50; }
  else if (type == "tabs") { p["labels"] = json::array({"One", "Two"}); p["w"] = 500; p["h"] = 300; }
  else if (type == "window") { p["title"] = "Window"; p["w"] = 520; p["h"] = 360; p["closable"] = true; p["movable"] = true; p["layout"] = "column"; p["gap"] = 10; p["pad"] = 16; }
  return n; }
// the value typed in a field: a number, true / false, a list or object in JSON, else the text as it is
static json wgParse(const std::string& s) {
  if (s.empty()) return s; if (s == "true") return true; if (s == "false") return false;
  char* e = nullptr; double d = std::strtod(s.c_str(), &e); if (e && *e == 0 && e != s.c_str()) return d;
  if (s[0] == '[' || s[0] == '{') { try { return json::parse(s); } catch (...) {} } return s; }
static std::string wgShow(const json& v) { return v.is_string() ? v.get<std::string>() : v.dump(); }
static bool wgColor(const json& v, float c[4]) {
  c[0] = c[1] = c[2] = 1; c[3] = 1; if (!v.is_string()) return false; std::string s = v; if (s.empty() || s[0] != '#') return false; s = s.substr(1);
  if (s.size() == 3 || s.size() == 4) { std::string t; for (char ch : s) { t += ch; t += ch; } s = t; }
  if (s.size() != 6 && s.size() != 8) return false; for (int i = 0; i < (int)s.size() / 2; i++) c[i] = std::strtol(s.substr(i * 2, 2).c_str(), nullptr, 16) / 255.f; return true; }
static std::string wgHex(const float c[4]) { char b[16]; std::snprintf(b, sizeof b, "#%02x%02x%02x%02x", (int)std::lround(c[0] * 255), (int)std::lround(c[1] * 255), (int)std::lround(c[2] * 255), (int)std::lround(c[3] * 255)); return b; }
// builds the tree in a UI of its own (the preview); the names are the ids, as ui.widget gives them
static void wgBuild(Ui& U, const json& n, const std::string& parent, std::map<std::string, std::vector<int>>& where, std::vector<int> path) {
  json p = n.value("props", json::object()); if (!p.is_object()) p = json::object(); p.erase("visible"); p.erase("pause"); p.erase("modal"); if (n.contains("bind") && n["bind"].is_object() && n["bind"].contains("text") && n["bind"]["text"].is_string()) p["text"] = n["bind"]["text"];   /* a bound text shows its template */
  if (!parent.empty()) p["parent"] = parent; std::string id = n.value("name", ""); if (id.empty() || U.exists(id)) id = "";
  if (!U.create(n.value("type", "panel"), id, p).empty()) return; id = U.lastId(); where[id] = path;
  if (n.contains("kids")) for (size_t i = 0; i < n["kids"].size(); i++) { auto q = path; q.push_back((int)i); wgBuild(U, n["kids"][i], id, where, q); }
}
void Editor::drawWidgetDesigner() {
  ImGui::SetNextWindowSize({1180, 640}, ImGuiCond_FirstUseEver);
  if (!ImGui::Begin("Widget Designer", &wWidget)) { ImGui::End(); return; }
  std::string was = widgetOpen; assetBar(*this, P.widgets, widgetOpen, "widget", "WBP_Menu", renameBuf_); if (was != widgetOpen) widgetSel.clear();
  auto it = P.widgets.find(widgetOpen);
  if (it == P.widgets.end()) { ImGui::TextDisabled("%s", tr("A Widget Blueprint is a screen of the game's UI (a menu, the HUD, a shop) laid out here and built in the game with ui.widget('WBP_Menu') or the Create Widget node.", "الواجهة (Widget Blueprint) شاشة من واجهات اللعبة (قائمة، شاشة اللعب، متجر) تصممها هنا وتنبني باللعبة بـ ui.widget('WBP_Menu') أو عقدة «أنشئ واجهة»."));
    ImGui::End(); return; }
  json& W = it->second; if (!W.contains("root") || !W["root"].is_object()) W["root"] = wgNew("panel", json::object());
  json& root = W["root"]; bool ch = false, commit = false;
  if (!wgAt(root, widgetSel)) widgetSel.clear();
  const float side = 250, props = 330, H = ImGui::GetContentRegionAvail().y;
  // ---- the palette and the tree
  ImGui::BeginChild("wgl", {side, H}, ImGuiChildFlags_Borders);
  ImGui::TextDisabled("%s", tr("PALETTE  (adds inside the selected)", "العناصر  (تنضاف داخل المحدد)"));
  for (int i = 0; i < 10; i++) { if (i % 2) ImGui::SameLine(side * 0.5f);
    if (ImGui::Button(WG_TYPES[i], {side * 0.5f - 14, 0})) { json* s = wgAt(root, widgetSel); std::vector<int> par = widgetSel;
      if (s && !wgContainer(s->value("type", "")) && !par.empty()) { par.pop_back(); s = wgAt(root, par); }
      if (s) { if (!s->contains("kids")) (*s)["kids"] = json::array(); (*s)["kids"].push_back(wgNew(WG_TYPES[i], root)); par.push_back((int)(*s)["kids"].size() - 1); widgetSel = par; commit = true; } } }
  ImGui::Separator(); ImGui::TextDisabled("%s", tr("HIERARCHY", "الشجرة"));
  std::function<void(json&, std::vector<int>)> tree = [&](json& n, std::vector<int> path) {
    const bool kids = n.contains("kids") && !n["kids"].empty();
    ImGuiTreeNodeFlags f = ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth | (kids ? 0 : ImGuiTreeNodeFlags_Leaf) | (path == widgetSel ? ImGuiTreeNodeFlags_Selected : 0);
    std::string label = n.value("name", "?") + "  [" + n.value("type", "") + "]##" + std::to_string(path.size()) + "_" + (path.empty() ? std::string("r") : std::to_string(path.back()));
    for (int q : path) label += "." + std::to_string(q);
    bool open = ImGui::TreeNodeEx(label.c_str(), f); if (ImGui::IsItemClicked() && !ImGui::IsItemToggledOpen()) widgetSel = path;
    // drag an element onto another: into it (a panel, list, grid, window, tabs) or after it
    if (!path.empty() && ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("PGE_WGT", path.data(), path.size() * sizeof(int)); ImGui::Text("%s", n.value("name", "").c_str()); ImGui::EndDragDropSource(); }
    if (ImGui::BeginDragDropTarget()) { if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("PGE_WGT")) { std::vector<int> from((const int*)pl->Data, (const int*)pl->Data + pl->DataSize / sizeof(int));
        const bool inside = path.size() >= from.size() && std::equal(from.begin(), from.end(), path.begin());
        if (!inside) widgetMove_ = {from, path}; }
      ImGui::EndDragDropTarget(); }
    if (open) { if (n.contains("kids")) for (size_t i = 0; i < n["kids"].size(); i++) { auto q = path; q.push_back((int)i); tree(n["kids"][i], q); } ImGui::TreePop(); } };
  tree(root, {});
  if (!widgetMove_.first.empty()) {   // the drop, after the tree is drawn: mark the one that moves, put a copy in its place, take the old one out
    auto [from, to] = widgetMove_; widgetMove_ = {}; json* src = wgAt(root, from); json* dst = wgAt(root, to);
    if (src && dst) { json moving = *src; moving["__moved"] = true; (*src)["__old"] = true;
      if (wgContainer(dst->value("type", ""))) { if (!dst->contains("kids")) (*dst)["kids"] = json::array(); (*dst)["kids"].push_back(moving); }
      else { std::vector<int> par = to; int at = par.back(); par.pop_back(); json* pn = wgAt(root, par); if (pn) (*pn)["kids"].insert((*pn)["kids"].begin() + at + 1, moving); }
      std::function<void(json&)> drop = [&](json& n) { if (!n.contains("kids")) return; auto& K = n["kids"]; for (size_t i = 0; i < K.size();) { if (K[i].value("__old", false)) K.erase(K.begin() + i); else { drop(K[i]); i++; } } }; drop(root);
      std::function<bool(json&, std::vector<int>&)> findSel = [&](json& n, std::vector<int>& pth) { if (n.value("__moved", false)) { n.erase("__moved"); return true; }
        if (n.contains("kids")) for (size_t i = 0; i < n["kids"].size(); i++) { pth.push_back((int)i); if (findSel(n["kids"][i], pth)) return true; pth.pop_back(); } return false; };
      std::vector<int> pth; if (findSel(root, pth)) widgetSel = pth; commit = true; } }
  ImGui::Separator();
  { const bool canMove = !widgetSel.empty(); ImGui::BeginDisabled(!canMove);
    std::vector<int> par = widgetSel; int idx = canMove ? par.back() : 0; if (canMove) par.pop_back(); json* pn = canMove ? wgAt(root, par) : nullptr;
    const int cnt = pn ? (int)(*pn)["kids"].size() : 0;
    if (ImGui::Button(tr("Up", "فوق")) && pn && idx > 0) { std::swap((*pn)["kids"][idx], (*pn)["kids"][idx - 1]); widgetSel.back()--; commit = true; } ImGui::SameLine();
    if (ImGui::Button(tr("Down", "تحت")) && pn && idx + 1 < cnt) { std::swap((*pn)["kids"][idx], (*pn)["kids"][idx + 1]); widgetSel.back()++; commit = true; } ImGui::SameLine();
    if (ImGui::Button(tr("Duplicate", "نسخ")) && pn) { json c = (*pn)["kids"][idx]; std::function<void(json&)> rn = [&](json& k) { k["name"] = wgUnique(root, k.value("name", "Copy")); if (k.contains("kids")) for (auto& q : k["kids"]) rn(q); }; rn(c);
      (*pn)["kids"].insert((*pn)["kids"].begin() + idx + 1, c); widgetSel.back()++; commit = true; } ImGui::SameLine();
    if (ImGui::Button(tr("Delete", "حذف")) && pn) { (*pn)["kids"].erase((*pn)["kids"].begin() + idx); widgetSel = par; commit = true; }
    if (ImGui::Button(tr("Out of its parent", "اطلع من أبوه")) && pn && par.size() >= 1) { std::vector<int> gp = par; int pi = gp.back(); gp.pop_back(); json* g = wgAt(root, gp);
      if (g) { json c = (*pn)["kids"][idx]; (*pn)["kids"].erase((*pn)["kids"].begin() + idx); (*g)["kids"].insert((*g)["kids"].begin() + pi + 1, c); gp.push_back(pi + 1); widgetSel = gp; commit = true; } }
    ImGui::EndDisabled(); }
  ImGui::EndChild(); ImGui::SameLine();
  // ---- the preview: the game's UI, drawn at the game's 16:9
  const float pw = std::max(200.f, ImGui::GetContentRegionAvail().x - props - 8);
  ImGui::BeginChild("wgc", {pw, H}, ImGuiChildFlags_Borders);
  static const char* SCR[] = {"1920 x 1080", "1280 x 720", "2560 x 1080", "1080 x 1920"}; static const float SR[] = {16 / 9.f, 16 / 9.f, 21 / 9.f, 9 / 16.f};
  ImGui::SetNextItemWidth(140); ImGui::Combo("##scr", &widgetScreen, SCR, 4); ImGui::SameLine(); ImGui::Checkbox(tr("Arabic (right to left)", "عربي (من اليمين)"), &widgetRtl);
  ImGui::SameLine(); ImGui::Checkbox(tr("Try it", "جرّبها"), &widgetTry); tip("Use the widget as the player will: hover, press the buttons, drag the sliders, type, switch tabs.", "استخدم الواجهة مثل اللاعب: مرّ على الأزرار واضغطها، اسحب الأشرطة، اكتب، بدّل التبويبات.");
  ImGui::SameLine(); if (widgetTry) ImGui::TextColored({1, 0.75f, 0.3f, 1}, "%s", widgetLastEv_.empty() ? tr("(press something)", "(اضغط شي)") : widgetLastEv_.c_str());
  else ImGui::TextDisabled("%s", tr("click an element to select it", "اضغط عنصر عشان تحدده"));
  ImVec2 av = ImGui::GetContentRegionAvail(); float r = SR[std::clamp(widgetScreen, 0, 3)], vw = av.x, vh = vw / r; if (vh > av.y) { vh = av.y; vw = vh * r; }
  ImVec2 o = ImGui::GetCursorScreenPos(); o.x += (av.x - vw) * 0.5f; ImDrawList* dl = ImGui::GetWindowDrawList();
  dl->AddRectFilled(o, {o.x + vw, o.y + vh}, IM_COL32(34, 40, 52, 255));
  for (float gx = 0; gx < vw; gx += vw / 16) dl->AddLine({o.x + gx, o.y}, {o.x + gx, o.y + vh}, IM_COL32(255, 255, 255, 10));
  for (float gy = 0; gy < vh; gy += vh / 9) dl->AddLine({o.x, o.y + gy}, {o.x + vw, o.y + gy}, IM_COL32(255, 255, 255, 10));
  const std::string key = root.dump() + (widgetRtl ? "r" : "l");
  if (!widgetUi_ || key != widgetKey_) { if (!widgetUi_) widgetUi_ = std::make_shared<Ui>(); widgetUi_->reset(); widgetUi_->setDir(widgetRtl); widgetWhere_.clear(); wgBuild(*widgetUi_, root, "", widgetWhere_, {}); widgetKey_ = key; }
  widgetUi_->update(ImGui::GetIO().DeltaTime);
  dl->PushClipRect(o, {o.x + vw, o.y + vh}, true); widgetUi_->draw(dl, o.x, o.y, vw, vh);
  // the selected element: a frame round it
  std::string selId; for (auto& [id, pth] : widgetWhere_) if (pth == widgetSel) selId = id;
  const float sc = vh / 1080.f;
  auto rectOf = [&](const std::string& id, ImVec2& a, ImVec2& b) { json g = widgetUi_->get(id); if (!g.is_object() || !g.contains("rect")) return false; auto& R = g["rect"];
    a = {o.x + R["x"].get<float>() * sc, o.y + R["y"].get<float>() * sc}; b = {a.x + R["w"].get<float>() * sc, a.y + R["h"].get<float>() * sc}; return true; };
  ImGui::InvisibleButton("##wgp", {vw, vh}); const bool hov = ImGui::IsItemHovered();
  if (widgetTry) {   // the preview gets the mouse and the keyboard, as the game's screen would
    const ImVec2 m = ImGui::GetMousePos(); SDL_Event e{}; e.type = SDL_MOUSEMOTION; e.motion.x = hov || ImGui::IsItemActive() ? (int)m.x : -100000; e.motion.y = (int)m.y; widgetUi_->event(e);
    for (int b = 0; b < 2; b++) { const bool dn = hov && ImGui::IsMouseClicked(b), up = ImGui::IsMouseReleased(b) && (hov || ImGui::IsItemDeactivated());
      if (dn || up) { SDL_Event c{}; c.type = dn ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; c.button.button = b ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT; c.button.x = (int)m.x; c.button.y = (int)m.y; c.button.clicks = (Uint8)(ImGui::IsMouseDoubleClicked(b) ? 2 : 1); widgetUi_->event(c); } }
    if (hov && ImGui::GetIO().MouseWheel != 0) { SDL_Event w{}; w.type = SDL_MOUSEWHEEL; w.wheel.y = (Sint32)ImGui::GetIO().MouseWheel; w.wheel.preciseY = ImGui::GetIO().MouseWheel; widgetUi_->event(w); }
    if (widgetUi_->typing()) { ImGuiIO& io = ImGui::GetIO(); for (int i = 0; i < io.InputQueueCharacters.Size; i++) { ImWchar c = io.InputQueueCharacters[i]; char u[8] = {0}; ImTextCharToUtf8(u, c);
        SDL_Event t{}; t.type = SDL_TEXTINPUT; std::strncpy(t.text.text, u, sizeof t.text.text - 1); widgetUi_->event(t); }
      if (ImGui::IsKeyPressed(ImGuiKey_Backspace)) { SDL_Event k{}; k.type = SDL_KEYDOWN; k.key.keysym.sym = SDLK_BACKSPACE; k.key.keysym.scancode = SDL_SCANCODE_BACKSPACE; widgetUi_->event(k); } }
    for (auto& ev : widgetUi_->takeEvents()) if (ev.type == "click" || ev.type == "change") { json g = widgetUi_->get(ev.id); widgetLastEv_ = ev.type + ": " + ev.id;
        if (ev.type == "change" && g.is_object() && g.contains("value")) widgetLastEv_ += " = " + wgShow(g["value"]); } }
  else widgetUi_->takeEvents();
  if (hov && !widgetTry) { ImVec2 m = ImGui::GetMousePos(); std::string best; size_t depth = 0; bool any = false;
    for (auto& [id, pth] : widgetWhere_) { ImVec2 a, b; if (rectOf(id, a, b) && m.x >= a.x && m.x <= b.x && m.y >= a.y && m.y <= b.y && (!any || pth.size() >= depth)) { best = id; depth = pth.size(); any = true; } }
    ImVec2 a, b; if (any && rectOf(best, a, b)) dl->AddRect(a, b, IM_COL32(255, 255, 255, 90), 0, 0, 1);
    if (any && ImGui::IsItemClicked()) widgetSel = widgetWhere_[best]; }
  { ImVec2 a, b; if (!selId.empty() && rectOf(selId, a, b)) { dl->AddRect(a, b, IM_COL32(255, 170, 40, 255), 0, 0, 2);
      const ImVec2 ts = ImGui::CalcTextSize(selId.c_str()); ImVec2 lp(a.x, a.y - ts.y - 4 < o.y ? b.y + 2 : a.y - ts.y - 4);   /* the name in a tag above it (below at the top edge) */
      dl->AddRectFilled({lp.x, lp.y}, {lp.x + ts.x + 8, lp.y + ts.y + 2}, IM_COL32(255, 170, 40, 255), 3); dl->AddText({lp.x + 4, lp.y + 1}, IM_COL32(20, 20, 20, 255), selId.c_str()); } }
  dl->PopClipRect();
  ImGui::EndChild(); ImGui::SameLine();
  // ---- the selected element's properties
  ImGui::BeginChild("wgr", {props, H}, ImGuiChildFlags_Borders);
  json* s = wgAt(root, widgetSel);
  if (s) { json& n = *s; if (!n.contains("props") || !n["props"].is_object()) n["props"] = json::object(); json& p = n["props"];
    ImGui::TextDisabled("%s", n.value("type", "").c_str());
    std::string nm = n.value("name", ""); ImGui::SetNextItemWidth(-1);
    if (ImGui::InputText("##wgname", &nm, ImGuiInputTextFlags_EnterReturnsTrue) && !nm.empty() && nm != n.value("name", "")) { n["name"] = wgUnique(root, nm); commit = true; }
    tip("The element's name: its id in the game (ui.get(name), On Widget Clicked).", "اسم العنصر: معرّفه في اللعبة (ui.get والضغط على العنصر).");
    ImGui::Separator(); std::string del;
    if (ImGui::BeginTable("wgp", 3, ImGuiTableFlags_SizingStretchProp)) {
      ImGui::TableSetupColumn("k", ImGuiTableColumnFlags_WidthFixed, 118); ImGui::TableSetupColumn("v"); ImGui::TableSetupColumn("x", ImGuiTableColumnFlags_WidthFixed, 22);
      for (auto& [k, v] : p.items()) { ImGui::PushID(k.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn();
        const WgProp* d = nullptr; for (auto& q : WG_PROPS) if (k == q.key) d = &q;
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(k.c_str()); if (d) tip(d->en, d->ar);
        ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1);
        float c[4];
        if (d && d->kind == 'c') { wgColor(v, c); if (ImGui::ColorEdit4("##c", c, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf)) { v = wgHex(c); ch = true; } if (ImGui::IsItemDeactivatedAfterEdit()) commit = true; }
        else if (d && d->kind == 'b') { bool b = v.is_boolean() ? v.get<bool>() : false; if (ImGui::Checkbox("##b", &b)) { v = b; commit = true; } }
        else if (d && d->kind == 'n' && v.is_number()) { float f = v.get<float>(); if (ImGui::DragFloat("##n", &f, k == "opacity" ? 0.01f : 1.f, 0, 0, "%g")) { v = f; ch = true; } if (ImGui::IsItemDeactivatedAfterEdit()) commit = true; }
        else if (d && d->kind == 'e') { std::string cur = wgShow(v); if (ImGui::BeginCombo("##e", cur.c_str())) { std::string all = d->opts; size_t a = 0;
            while (a <= all.size()) { size_t b = all.find('|', a); if (b == std::string::npos) b = all.size(); std::string o1 = all.substr(a, b - a); if (ImGui::Selectable(o1.c_str(), o1 == cur)) { v = o1; commit = true; } a = b + 1; }
            ImGui::EndCombo(); } }
        else { std::string t = wgShow(v); if (ImGui::InputText("##s", &t)) { v = (d && d->kind == 's' && k != "value") ? json(t) : wgParse(t); ch = true; } if (ImGui::IsItemDeactivatedAfterEdit()) commit = true; }
        ImGui::TableNextColumn(); if (ImGui::SmallButton("x")) del = k; tip("Remove (the default comes back)", "احذف (يرجع الافتراضي)");
        ImGui::PopID(); }
      ImGui::EndTable(); }
    if (!del.empty()) { p.erase(del); commit = true; }
    ImGui::Spacing(); ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##add", tr("+ Add a property", "+ أضف خاصية"))) {
      for (auto& q : WG_PROPS) if (!p.contains(q.key)) { std::string l = std::string(q.key) + "  -  " + tr(q.en, q.ar); if (ImGui::Selectable(l.c_str())) {
        p[q.key] = q.kind == 'c' ? json("#ffffffff") : q.kind == 'b' ? json(true) : q.kind == 'n' ? json(q.key == std::string("opacity") ? 1 : 10) : q.kind == 'e' ? json(std::string(q.opts).substr(0, std::string(q.opts).find('|'))) : q.kind == 'l' ? json(100) : json("");
        commit = true; } }
      ImGui::EndCombo(); }
    // bindings: a property that follows the story's values while playing (text with {value} parts, numbers and on / off from expressions)
    ImGui::Spacing(); ImGui::SeparatorText(tr("Bindings (follow the story's values)", "الربط (يتبع قيم القصة)"));
    tip("While playing, the property is kept equal to this: text with {coins} parts, or an expression such as health * 100 or coins >= 5. The values are the story's (story.set, dialogues, quests).",
        "وقت اللعب تبقى الخاصية مساوية لهذا: نص فيه {coins}، أو معادلة مثل health * 100 أو coins >= 5. القيم من القصة (story.set والحوارات والمهام).");
    if (!n.contains("bind") || !n["bind"].is_object()) n["bind"] = json::object(); json& bd = n["bind"]; std::string delB;
    for (auto& [k, v] : bd.items()) { ImGui::PushID(("b" + k).c_str()); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(k.c_str()); ImGui::SameLine(118);
      std::string t = v.is_string() ? v.get<std::string>() : ""; ImGui::SetNextItemWidth(-30); if (ImGui::InputText("##bv", &t)) { v = t; ch = true; } if (ImGui::IsItemDeactivatedAfterEdit()) commit = true;
      ImGui::SameLine(); if (ImGui::SmallButton("x")) delB = k; ImGui::PopID(); }
    if (!delB.empty()) { bd.erase(delB); commit = true; }
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##addb", tr("+ Bind a property", "+ اربط خاصية"))) {
      for (const char* k : {"text", "value", "visible", "disabled", "opacity", "w", "h"}) if (!bd.contains(k) && ImGui::Selectable(k)) {
        bd[k] = std::string(k) == "text" ? "Coins: {coins}" : std::string(k) == "value" ? "health" : std::string(k) == "visible" || std::string(k) == "disabled" ? "coins > 0" : std::string(k) == "opacity" ? "1" : "100"; commit = true; }
      ImGui::EndCombo(); }
    if (bd.empty()) n.erase("bind");
    ImGui::Spacing(); ImGui::TextDisabled("%s", tr("In the game:", "في اللعبة:"));
    std::string use = "ui.widget('" + widgetOpen + "', { show: 'fade' });\nui.get('" + n.value("name", "") + "')" + (n.value("type", "") == "button" ? ".on('click', () => { ... });" : ".set({ text: '...' });");
    ImGui::PushTextWrapPos(0); ImGui::TextColored({0.6f, 0.8f, 1, 1}, "%s", use.c_str()); ImGui::PopTextWrapPos();
    if (ImGui::SmallButton(tr("Copy", "انسخ"))) ImGui::SetClipboardText(use.c_str()); }
  ImGui::EndChild();
  if (commit) touch(); else if (ch) dirty = true;
  ImGui::End();
}
}
