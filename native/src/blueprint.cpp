// Blueprints: the node library (English + Arabic), the graph's file format, and the compiler that turns a graph into
// the engine's script code (JavaScript). See blueprint.h.
#include "blueprint.h"
#include <set>
#include <sstream>
#include <functional>
#include <algorithm>
#include <cmath>
#include <cctype>

namespace pge {
using json = nlohmann::json;

const char* pinTypeId(PinType t) {
  switch (t) { case PinType::Exec: return "exec"; case PinType::Bool: return "bool"; case PinType::Number: return "number"; case PinType::String: return "string";
    case PinType::Vector: return "vector"; case PinType::Actor: return "actor"; case PinType::Array: return "array"; default: return "any"; }
}
PinType pinTypeFrom(const std::string& s) {
  if (s == "exec") return PinType::Exec; if (s == "bool") return PinType::Bool; if (s == "number" || s == "float" || s == "int") return PinType::Number;
  if (s == "string") return PinType::String; if (s == "vector") return PinType::Vector; if (s == "actor") return PinType::Actor; if (s == "array") return PinType::Array;
  return PinType::Any;
}
const char* pinTypeEn(PinType t) {
  switch (t) { case PinType::Exec: return "Exec"; case PinType::Bool: return "Boolean"; case PinType::Number: return "Float"; case PinType::String: return "String";
    case PinType::Vector: return "Vector"; case PinType::Actor: return "Actor"; case PinType::Array: return "Array"; default: return "Wildcard"; }
}
const char* pinTypeAr(PinType t) {
  switch (t) { case PinType::Exec: return "تنفيذ"; case PinType::Bool: return "منطقي (صح/خطأ)"; case PinType::Number: return "رقم"; case PinType::String: return "نص";
    case PinType::Vector: return "متجه (X Y Z)"; case PinType::Actor: return "ممثل"; case PinType::Array: return "قائمة"; default: return "أي نوع"; }
}
bool pinCanLink(PinType from, PinType to) {
  if (from == PinType::Exec || to == PinType::Exec) return from == to;
  if (from == to || from == PinType::Any || to == PinType::Any) return true;
  if (to == PinType::String) return true;                       // anything becomes text (like Unreal's automatic To String)
  return false;
}

/* ------------------------------------------------------------------ the node library */
static BpPinDef P(const std::string& spec) {
  BpPinDef p; p.out = spec[0] == '<'; std::string s = spec.substr(1);
  size_t at = s.find('@'); if (at != std::string::npos) { p.code = s.substr(at + 1); s = s.substr(0, at); }
  size_t eq = s.find('='); std::string def; bool hasDef = eq != std::string::npos; if (hasDef) { def = s.substr(eq + 1); s = s.substr(0, eq); }
  size_t c = s.find(':'); p.id = s.substr(0, c); p.type = c == std::string::npos ? PinType::Exec : pinTypeFrom(s.substr(c + 1));
  if (hasDef) { try { p.def = json::parse(def); } catch (...) { p.def = def; } }
  else switch (p.type) {
    case PinType::Bool: p.def = false; break; case PinType::Number: p.def = 0; break; case PinType::String: p.def = ""; break;
    case PinType::Vector: p.def = json::array({0, 0, 0}); break; default: break; }
  return p;
}
static std::vector<BpNodeDef> buildLibrary() {
  std::vector<BpNodeDef> L;
  auto add = [&](const std::string& type, const std::string& cat, BpNodeDef::Kind kind, const std::string& en, const std::string& ar, const std::string& descEn, const std::string& descAr,
                 std::vector<std::string> pins, std::string code = "", std::vector<BpFieldDef> fields = {}) {
    BpNodeDef d; d.type = type; d.cat = cat; d.kind = kind; d.en = en; d.ar = ar; d.descEn = descEn; d.descAr = descAr; d.code = code; d.fields = fields;
    for (auto& p : pins) d.pins.push_back(P(p)); L.push_back(d); };
  const auto E = BpNodeDef::Event, X = BpNodeDef::Exec, U = BpNodeDef::Pure;
  const std::string T = ">Target:actor=\"self\"";   // like Unreal: Target = self when nothing is wired

  // ---- events
  add("Event.BeginPlay", "Events", E, "Event BeginPlay", "حدث بدء اللعب", "Runs once, when the game starts.", "يشتغل مرة وحدة لما تبدأ اللعبة.", {"<then"});
  add("Event.Tick", "Events", E, "Event Tick", "حدث كل إطار", "Runs every frame. Delta Seconds = the time since the last frame (use it so speed doesn't depend on the frame rate).",
      "يشتغل كل إطار (عشرات المرات بالثانية). Delta Seconds = الوقت من الإطار اللي قبله، استخدمه عشان السرعة ما تتغير مع سرعة الجهاز.", {"<then", "<DeltaSeconds:number"});
  add("Event.ActorBeginOverlap", "Events", E, "Event ActorBeginOverlap", "حدث بداية التداخل", "The player walked into this actor (a Trigger Box or a mesh).",
      "اللاعب دخل في هذا الممثل (صندوق تفعيل أو مجسم).", {"<then", "<OtherActor:actor"});
  add("Event.Hit", "Events", E, "Event Hit", "حدث الاصطدام", "A physics body hit this actor (needs collision).", "جسم فيزيائي اصطدم بهذا الممثل (يحتاج التصادم شغال).", {"<then", "<OtherActor:actor"});
  add("Event.KeyPressed", "Events", E, "Key Pressed", "عند ضغط زر", "Runs when this key is pressed. Keys: KeyE, Space, Digit1, MouseLeft, WheelUp, PadA (controller)...",
      "يشتغل لما ينضغط هذا الزر. أمثلة: KeyE حرف E، Space المسافة، Digit1 الرقم 1، MouseLeft زر الماوس اليسار، PadA زر A في يد التحكم.", {"<then"}, "", {{"Key", "KeyE"}});
  add("Event.AnyKey", "Events", E, "Any Key Pressed", "عند ضغط أي زر", "Runs when any key is pressed. Key = which one.", "يشتغل مع أي زر ينضغط. Key = اسم الزر.", {"<then", "<Key:string"});
  add("Event.EndPlay", "Events", E, "Event EndPlay", "حدث نهاية اللعب", "Runs when the game stops or the level restarts (save your things here).", "يشتغل لما تتوقف اللعبة أو تعيد المرحلة (احفظ أشياءك هنا).", {"<then"});
  add("Event.Custom", "Events", E, "Custom Event", "حدث مخصص", "Your own event with a name. Run it with Call Custom Event or a timer.", "حدث تسميه أنت. تشغله بعقدة Call Custom Event أو بمؤقت.", {"<then"}, "", {{"Name", "MyEvent"}});
  add("Event.WidgetClicked", "Events", E, "On Widget Clicked", "عند الضغط على عنصر واجهة", "Runs when a game UI button (made with ui.create) with this id is clicked.",
      "يشتغل لما ينضغط زر في واجهة اللعبة بهذا المعرّف (id).", {"<then"}, "", {{"Widget", "playButton"}});

  // ---- flow control
  add("Flow.Branch", "Flow Control", X, "Branch", "تفرّع (إذا)", "If Condition is true, True runs; else False runs.", "إذا الشرط صحيح يشتغل True، وإذا خطأ يشتغل False.",
      {">exec", ">Condition:bool", "<True", "<False"}, "if ($in(Condition)) {\n$exec(True)\n} else {\n$exec(False)\n}");
  add("Flow.Sequence", "Flow Control", X, "Sequence", "تسلسل", "Runs Then 0, then Then 1, then Then 2, then Then 3, in order.", "يشغّل المخارج بالترتيب: Then 0 ثم Then 1 ثم Then 2 ثم Then 3.",
      {">exec", "<Then0", "<Then1", "<Then2", "<Then3"}, "$exec(Then0)\n$exec(Then1)\n$exec(Then2)\n$exec(Then3)");
  add("Flow.ForLoop", "Flow Control", X, "For Loop", "حلقة For", "Runs Loop Body once for every Index from First Index to Last Index, then Completed.",
      "يشغّل Loop Body مرة لكل رقم من First Index إلى Last Index، وبعدها Completed.",
      {">exec", ">FirstIndex:number=0", ">LastIndex:number=9", "<LoopBody", "<Index:number", "<Completed"},
      "for (let __i$id = Math.round($in(FirstIndex)), __e$id = Math.round($in(LastIndex)); __i$id <= __e$id; __i$id++) {\n$out(Index) = __i$id;\n$exec(LoopBody)\n}\n$exec(Completed)");
  add("Flow.ForEach", "Flow Control", X, "For Each Loop", "حلقة لكل عنصر", "Runs Loop Body for every element of the array, then Completed.", "يشغّل Loop Body لكل عنصر في القائمة، وبعدها Completed.",
      {">exec", ">Array:array", "<LoopBody", "<ArrayElement:any", "<ArrayIndex:number", "<Completed"},
      "{ const __a$id = $in(Array) || [];\nfor (let __i$id = 0; __i$id < __a$id.length; __i$id++) {\n$out(ArrayElement) = __a$id[__i$id]; $out(ArrayIndex) = __i$id;\n$exec(LoopBody)\n} }\n$exec(Completed)");
  add("Flow.While", "Flow Control", X, "While Loop", "حلقة While", "Runs Loop Body again and again while Condition is true, then Completed. (An endless loop is stopped by the engine.)",
      "يكرر Loop Body طول ما الشرط صحيح، وبعدها Completed. (المحرك يوقف الحلقة اللي ما تنتهي).", {">exec", ">Condition:bool", "<LoopBody", "<Completed"},
      "while ($in(Condition)) {\n$exec(LoopBody)\n}\n$exec(Completed)");
  add("Flow.DoOnce", "Flow Control", X, "Do Once", "مرة وحدة", "Lets the flow through only the first time (until Reset).", "يمرّر التنفيذ أول مرة بس (لين تشغّل Reset).",
      {">exec", ">Reset@__bp.once[$id] = 0;", "<Completed"}, "if (!__bp.once[$id]) { __bp.once[$id] = 1;\n$exec(Completed)\n}");
  add("Flow.FlipFlop", "Flow Control", X, "Flip Flop", "تبديل", "Runs A, then B the next time, then A again...", "يشغّل A، والمرة اللي بعدها B، وبعدها A وهكذا.",
      {">exec", "<A", "<B", "<IsA:bool"}, "__bp.flip[$id] = !__bp.flip[$id]; $out(IsA) = __bp.flip[$id];\nif ($out(IsA)) {\n$exec(A)\n} else {\n$exec(B)\n}");
  add("Flow.Gate", "Flow Control", X, "Gate", "بوابة", "Enter goes through to Exit only while the gate is open. Open, Close and Toggle change it (it starts open).",
      "التنفيذ من Enter يطلع من Exit بس إذا البوابة مفتوحة. Open يفتحها، Close يقفلها، Toggle يعكسها (تبدأ مفتوحة).",
      {">Enter@if (__bp.gate[$id] !== false) {\n$exec(Exit)\n}", ">Open@__bp.gate[$id] = true;", ">Close@__bp.gate[$id] = false;", ">Toggle@__bp.gate[$id] = __bp.gate[$id] === false;", "<Exit"});
  add("Flow.Delay", "Flow Control", X, "Delay", "تأخير", "Waits Duration seconds, then runs Completed. While it waits, more calls are ignored.",
      "ينتظر عدد الثواني (Duration) وبعدها يشغّل Completed. وهو ينتظر، أي تشغيل ثاني ينتجاهل.",
      {">exec", ">Duration:number=1", "<Completed"}, "__bp.delay($id, $in(Duration), () => {\n$exec(Completed)\n});");
  add("Flow.SetTimer", "Flow Control", X, "Set Timer by Event", "مؤقت لحدث", "Runs the custom event after Time seconds (again and again if Looping).", "يشغّل الحدث المخصص بعد Time ثانية (ويكرر إذا Looping صحيح).",
      {">exec", ">Time:number=1", ">Looping:bool=false", "<then"}, "__bp.timer($s(Event), $in(Time), $in(Looping), () => __ce_$f(Event)());\n$exec(then)", {{"Event", "MyEvent"}});
  add("Flow.ClearTimer", "Flow Control", X, "Clear Timer", "إلغاء المؤقت", "Stops the timer of this custom event.", "يوقف مؤقت هذا الحدث المخصص.", {">exec", "<then"}, "__bp.clear($s(Event));\n$exec(then)", {{"Event", "MyEvent"}});
  add("Flow.CallEvent", "Flow Control", X, "Call Custom Event", "تشغيل حدث مخصص", "Runs your custom event with this name.", "يشغّل الحدث المخصص اللي بهذا الاسم.", {">exec", "<then"}, "__ce_$f(Event)();\n$exec(then)", {{"Event", "MyEvent"}});

  // ---- utilities
  add("Utilities.PrintString", "Utilities", X, "Print String", "اطبع نص", "Shows the text in the corner of the screen for Duration seconds, and in the Output Log.",
      "يعرض النص في زاوية الشاشة لمدة Duration ثانية، ويكتبه في سجل المخرجات (Output Log).", {">exec", ">InString:string=\"Hello\"", ">Duration:number=2", "<then"},
      "__bp.print($in(InString), $in(Duration));\n$exec(then)");
  add("Utilities.IsValid", "Utilities", U, "Is Valid", "هل موجود؟", "True if the actor exists (not empty, not destroyed).", "صحيح إذا الممثل موجود (مو فاضي ومو محذوف).",
      {">Object:actor=null", "<ReturnValue:bool@__bp.valid($in(Object))"});
  add("Utilities.Self", "Utilities", U, "Get a reference to self", "مرجع لنفسي (Self)", "This actor (the one the Blueprint is on).", "هذا الممثل نفسه (اللي عليه البلوبرنت).", {"<Self:actor@self"});
  add("Utilities.SetGlobal", "Utilities", X, "Set Game Value", "احفظ قيمة للعبة", "Keeps a value under Name that every Blueprint and script can read (world.vars).",
      "يحفظ قيمة باسم Name تقدر كل البلوبرنتات والسكربتات تقراها (world.vars).", {">exec", ">Name:string=\"Score\"", ">Value:any", "<then"}, "world.vars[$in(Name)] = $in(Value);\n$exec(then)");
  add("Utilities.GetGlobal", "Utilities", U, "Get Game Value", "اقرأ قيمة اللعبة", "A value kept with Set Game Value (or Default if there is none).", "قيمة محفوظة بعقدة Set Game Value (أو Default إذا ما فيه).",
      {">Name:string=\"Score\"", ">Default:any=0", "<Value:any@__bp.global($in(Name), $in(Default))"});

  // ---- actors (Target = self)
  add("Actor.GetLocation", "Actor", U, "Get Actor Location", "موقع الممثل", "Where the actor is in the world (metres).", "مكان الممثل في العالم (بالمتر).", {T, "<ReturnValue:vector@__bp.pos($in(Target))"});
  add("Actor.SetLocation", "Actor", X, "Set Actor Location", "حدد موقع الممثل", "Moves the actor to New Location.", "ينقل الممثل للموقع الجديد.", {">exec", T, ">NewLocation:vector", "<then"},
      "{ const __t = $in(Target); if (__t) __bp.setPos(__t, $in(NewLocation)); }\n$exec(then)");
  add("Actor.AddOffset", "Actor", X, "Add Actor World Offset", "حرّك الممثل بمقدار", "Moves the actor by Delta Location (add to where it is).", "يحرك الممثل بمقدار Delta Location من مكانه الحالي.",
      {">exec", T, ">DeltaLocation:vector", "<then"}, "{ const __t = $in(Target); if (__t) __bp.setPos(__t, __bp.vadd(__bp.pos(__t), $in(DeltaLocation))); }\n$exec(then)");
  add("Actor.GetRotation", "Actor", U, "Get Actor Rotation", "دوران الممثل", "The actor's rotation in degrees (X, Y, Z).", "دوران الممثل بالدرجات (X و Y و Z).", {T, "<ReturnValue:vector@__bp.rot($in(Target))"});
  add("Actor.SetRotation", "Actor", X, "Set Actor Rotation", "حدد دوران الممثل", "Turns the actor to New Rotation (degrees).", "يدوّر الممثل للدوران الجديد (بالدرجات).", {">exec", T, ">NewRotation:vector", "<then"},
      "{ const __t = $in(Target); if (__t) __bp.setRot(__t, $in(NewRotation)); }\n$exec(then)");
  add("Actor.AddRotation", "Actor", X, "Add Actor Rotation", "دوّر الممثل بمقدار", "Turns the actor by Delta Rotation (degrees).", "يدوّر الممثل بمقدار Delta Rotation (بالدرجات).",
      {">exec", T, ">DeltaRotation:vector", "<then"}, "{ const __t = $in(Target); if (__t) __bp.setRot(__t, __bp.vadd(__bp.rot(__t), $in(DeltaRotation))); }\n$exec(then)");
  add("Actor.GetScale", "Actor", U, "Get Actor Scale", "حجم الممثل", "The actor's scale (1 = normal size).", "حجم الممثل (1 = الحجم العادي).", {T, "<ReturnValue:vector@__bp.scl($in(Target))"});
  add("Actor.SetScale", "Actor", X, "Set Actor Scale", "حدد حجم الممثل", "Changes the actor's scale.", "يغيّر حجم الممثل.", {">exec", T, ">NewScale:vector=[1,1,1]", "<then"},
      "{ const __t = $in(Target), __v = $in(NewScale); if (__t && __t.scale) __t.scale.set(__v.x, __v.y, __v.z); }\n$exec(then)");
  add("Actor.SetVisibility", "Actor", X, "Set Visibility", "إظهار / إخفاء", "Shows or hides the actor.", "يظهر الممثل أو يخفيه.", {">exec", T, ">NewVisibility:bool=true", "<then"},
      "{ const __t = $in(Target); if (__t) __t.visible = !!$in(NewVisibility); }\n$exec(then)");
  add("Actor.SetColor", "Actor", X, "Set Color", "غيّر اللون", "Changes the actor's colour (#rrggbb, like #ff8800).", "يغيّر لون الممثل (مثل #ff8800).", {">exec", T, ">Color:string=\"#ff8800\"", "<then"},
      "{ const __t = $in(Target); if (__t && __t.setColor) __t.setColor($in(Color)); }\n$exec(then)");
  add("Actor.SetText", "Actor", X, "Set Text", "غيّر النص", "Changes a Text Render actor's text.", "يغيّر نص ممثل النص (Text Render).", {">exec", T, ">Text:string=\"Hello\"", "<then"},
      "{ const __t = $in(Target); if (__t && __t.setText) __t.setText(__bp.str($in(Text))); }\n$exec(then)");
  add("Actor.AddForce", "Actor", X, "Add Force", "ادفع الممثل", "Pushes a physics actor (Simulate Physics on).", "يدفع ممثل فيزيائي (لازم Simulate Physics شغال).", {">exec", T, ">Force:vector=[0,500,0]", "<then"},
      "{ const __t = $in(Target), __v = $in(Force); if (__t && __t.addForce) __t.addForce(__v.x, __v.y, __v.z); }\n$exec(then)");
  add("Actor.SetVelocity", "Actor", X, "Set Velocity", "حدد السرعة", "Sets a physics actor's velocity (m/s).", "يحدد سرعة ممثل فيزيائي (متر بالثانية).", {">exec", T, ">Velocity:vector", "<then"},
      "{ const __t = $in(Target), __v = $in(Velocity); if (__t && __t.setVelocity) __t.setVelocity(__v.x, __v.y, __v.z); }\n$exec(then)");
  add("Actor.GetVelocity", "Actor", U, "Get Velocity", "السرعة", "The actor's velocity (m/s).", "سرعة الممثل (متر بالثانية).", {T, "<ReturnValue:vector@__bp.vel($in(Target))"});
  add("Actor.LookAt", "Actor", X, "Look At", "انظر إلى", "Turns the actor to face a point.", "يدوّر الممثل عشان يواجه نقطة.", {">exec", T, ">Point:vector", "<then"},
      "{ const __t = $in(Target), __v = $in(Point); if (__t && __t.lookAt) __t.lookAt(__v.x, __v.y, __v.z); }\n$exec(then)");
  add("Actor.Destroy", "Actor", X, "Destroy Actor", "احذف الممثل", "Removes the actor from the game.", "يحذف الممثل من اللعبة.", {">exec", T, "<then"}, "{ const __t = $in(Target); if (__bp.valid(__t) && __t.destroy) __t.destroy(); }\n$exec(then)");
  add("Actor.GetName", "Actor", U, "Get Actor Name", "اسم الممثل", "The actor's name.", "اسم الممثل.", {T, "<ReturnValue:string@__bp.name($in(Target))"});
  add("Actor.HasTag", "Actor", U, "Actor Has Tag", "عنده وسم؟", "True if the actor has this tag.", "صحيح إذا الممثل عنده هذا الوسم (Tag).", {T, ">Tag:string=\"Coin\"", "<ReturnValue:bool@__bp.hasTag($in(Target), $in(Tag))"});
  add("Actor.GetDistanceTo", "Actor", U, "Get Distance To", "المسافة إلى", "Metres between the two actors (or the player).", "المسافة بالمتر بين الممثلين (أو اللاعب).",
      {T, ">OtherActor:actor=null", "<ReturnValue:number@__bp.dist(__bp.pos($in(Target)), __bp.pos($in(OtherActor)))"});
  add("Actor.IsPlayer", "Actor", U, "Is Player", "هل هو اللاعب؟", "True if this is the player (for overlap and hit events).", "صحيح إذا هذا هو اللاعب (مفيد مع أحداث التداخل والاصطدام).",
      {">Object:actor=null", "<ReturnValue:bool@!!($in(Object) && $in(Object).isPlayer)"});

  // ---- world
  add("World.SpawnActor", "World", X, "Spawn Actor", "أنشئ ممثل", "Makes a new actor: a mesh (Cube, Sphere, Cylinder, Cone, Plane...), where, its colour, physics, a script or Blueprint.",
      "يسوي ممثل جديد: شكله (Cube مكعب، Sphere كرة، Cylinder أسطوانة...)، مكانه، لونه، فيزياء، وسكربت أو بلوبرنت عليه.",
      {">exec", ">Mesh:string=\"Cube\"", ">Location:vector=[0,2,0]", ">Color:string=\"#ffffff\"", ">Physics:bool=false", ">Script:string=\"\"", ">Name:string=\"\"", "<then", "<ReturnValue:actor"},
      "$out(ReturnValue) = __bp.spawn($in(Mesh), $in(Location), $in(Color), $in(Physics), $in(Script), $in(Name));\n$exec(then)");
  add("World.FindActor", "World", U, "Find Actor By Name", "ابحث عن ممثل بالاسم", "The actor with this name (or nothing).", "الممثل اللي بهذا الاسم (أو لا شيء).", {">Name:string=\"Door\"", "<ReturnValue:actor@world.find($in(Name))"});
  add("World.GetActorsWithTag", "World", U, "Get All Actors With Tag", "كل الممثلين بوسم", "Every actor that has this tag (an array).", "كل الممثلين اللي عندهم هذا الوسم (قائمة).", {">Tag:string=\"Coin\"", "<OutActors:array@world.findAll($in(Tag))"});
  add("World.GetTime", "World", U, "Get Game Time", "وقت اللعبة", "Seconds since the game started.", "عدد الثواني من بداية اللعبة.", {"<Seconds:number@world.time"});
  add("World.Message", "World", X, "Show Message", "اعرض رسالة", "A big message in the middle of the screen.", "رسالة كبيرة في وسط الشاشة.", {">exec", ">Text:string=\"Level complete!\"", ">Duration:number=3", "<then"},
      "world.message(__bp.str($in(Text)), $in(Duration));\n$exec(then)");
  add("World.Hud", "World", X, "Set HUD Line", "سطر في الشاشة", "A line of text in the corner that stays (same Id = replaced; empty text = removed).", "سطر نص في زاوية الشاشة يبقى (نفس الـId يستبدله، والنص الفاضي يشيله).",
      {">exec", ">Id:string=\"score\"", ">Text:string=\"Score: 0\"", "<then"}, "world.hud(__bp.str($in(Id)), __bp.str($in(Text)));\n$exec(then)");
  add("World.Restart", "World", X, "Restart Level", "أعد المرحلة", "Starts the level again.", "يعيد المرحلة من البداية.", {">exec"}, "world.restart();");
  add("World.SetGravity", "World", X, "Set Gravity", "الجاذبية", "The world's gravity (m/s², normal = -9.81).", "جاذبية العالم (العادية -9.81).", {">exec", ">Gravity:number=-9.81", "<then"}, "world.setGravity($in(Gravity));\n$exec(then)");
  add("World.Trophy", "World", X, "Unlock Trophy", "افتح جائزة", "Gives a trophy on the player's Premium Games account (its id from the store's list).", "يعطي اللاعب جائزة في حسابه على Premium Games (المعرّف من قائمة المتجر).",
      {">exec", ">Id:string=\"first_win\"", "<then"}, "premium.trophy($in(Id));\n$exec(then)");

  // ---- player and camera
  add("Player.Get", "Player", U, "Get Player", "اللاعب", "The player (for distances, Is Player, ...).", "اللاعب (للمسافات وغيرها).", {"<Player:actor@world.player"});
  add("Player.GetLocation", "Player", U, "Get Player Location", "موقع اللاعب", "Where the player is.", "مكان اللاعب.", {"<ReturnValue:vector@world.player.position"});
  add("Player.Teleport", "Player", X, "Teleport Player", "انقل اللاعب", "Moves the player to a place at once.", "ينقل اللاعب لمكان على طول.", {">exec", ">Location:vector=[0,2,0]", "<then"},
      "{ const __v = $in(Location); world.player.teleport(__v.x, __v.y, __v.z); }\n$exec(then)");
  add("Player.Launch", "Player", X, "Launch Player", "اقذف اللاعب", "Throws the player with this velocity (a jump pad).", "يقذف اللاعب بهذه السرعة (مثل منصة قفز).", {">exec", ">Velocity:vector=[0,12,0]", "<then"},
      "{ const __v = $in(Velocity); world.player.launch(__v.x, __v.y, __v.z); }\n$exec(then)");
  add("Player.SetFly", "Player", X, "Set Flying", "الطيران", "Lets the player fly (no falling).", "يخلي اللاعب يطير (ما يطيح).", {">exec", ">Fly:bool=true", "<then"}, "world.player.fly = !!$in(Fly);\n$exec(then)");
  add("Player.SetSpeed", "Player", X, "Set Walk Speed", "سرعة المشي", "How fast the player walks and runs (m/s).", "سرعة مشي اللاعب وركضه (متر بالثانية).", {">exec", ">WalkSpeed:number=4.3", ">RunSpeed:number=5.6", "<then"},
      "world.player.set({ walkSpeed: $in(WalkSpeed), runSpeed: $in(RunSpeed) });\n$exec(then)");
  add("Camera.GetForward", "Player", U, "Get Camera Forward", "اتجاه الكاميرا", "The direction the player looks.", "الاتجاه اللي يطالع فيه اللاعب.", {"<ReturnValue:vector@world.camera.forward"});
  add("Camera.GetLocation", "Player", U, "Get Camera Location", "موقع الكاميرا", "Where the camera is.", "مكان الكاميرا.", {"<ReturnValue:vector@world.camera.position"});

  // ---- input
  add("Input.IsKeyDown", "Input", U, "Is Key Down", "الزر مضغوط؟", "True while the key is held (w, space, shift, a..z, 0..9, MouseLeft, PadA...).", "صحيح طول ما الزر مضغوط (w، space، shift، الحروف، الأرقام، MouseLeft، PadA...).",
      {">Key:string=\"w\"", "<ReturnValue:bool@input.key($in(Key))"});
  add("Input.WasPressed", "Input", U, "Was Key Pressed", "انضغط الزر الحين؟", "True only in the frame the key was pressed.", "صحيح بس في الإطار اللي انضغط فيه الزر.", {">Key:string=\"space\"", "<ReturnValue:bool@input.pressed($in(Key))"});
  add("Input.MouseDelta", "Input", U, "Get Mouse Delta", "حركة الماوس", "How far the mouse moved this frame.", "كم تحرك الماوس في هذا الإطار.", {"<X:number@input.mouse.dx", "<Y:number@input.mouse.dy"});
  add("Input.Axis", "Input", U, "Get Controller Axis", "عصا يد التحكم", "A controller stick or trigger: LeftX, LeftY, RightX, RightY (-1..1), LT, RT (0..1).", "عصا أو زناد يد التحكم: LeftX و LeftY و RightX و RightY (من -1 إلى 1)، LT و RT (من 0 إلى 1).",
      {">Axis:string=\"LeftX\"", "<ReturnValue:number@(input.axis ? input.axis($in(Axis)) : 0)"});
  add("Input.Rumble", "Input", X, "Controller Rumble", "اهتزاز يد التحكم", "Vibrates the controller (0..1) for Duration seconds.", "يهز يد التحكم (من 0 إلى 1) لمدة Duration ثانية.", {">exec", ">Strength:number=0.6", ">Duration:number=0.3", "<then"},
      "if (input.rumble) input.rumble($in(Strength), $in(Strength), $in(Duration));\n$exec(then)");

  // ---- sound
  add("World.SetCameraEffect", "World", X, "Set Camera Effect", "تأثير الكاميرا", "Changes one camera effect: Vignette, Film Grain, Chromatic Aberration, VHS, Scanlines (0..1), Saturation, Contrast, Bloom (1 = as is), Temperature (-1 cold .. 1 warm), Auto Exposure (0 / 1), Exposure Compensation (EV), Depth of Field, Focus Distance, Focus Range (m), Motion Blur, Sun Shafts, Lens Flare, Sharpen.",
      "يغيّر تأثير من تأثيرات الكاميرا: Vignette تعتيم الأطراف، Film Grain تشويش الفيلم، Chromatic Aberration انفصال الألوان، VHS شكل شريط الفيديو القديم، Scanlines خطوط الشاشة القديمة (من 0 إلى 1)، Saturation تشبع الألوان، Contrast التباين، Bloom توهج الضوء (1 = عادي)، Temperature حرارة الألوان (‎-1 بارد إلى 1 دافي).",
      {">exec", ">Effect:string=\"Vignette\"", ">Amount:number=0.5", "<then"}, "__bp.fx($in(Effect), $in(Amount));\n$exec(then)");
  add("World.ResetCameraEffects", "World", X, "Reset Camera Effects", "إلغاء تأثيرات الكاميرا", "Turns every camera effect off (as in World Settings: back to none).", "يلغي كل تأثيرات الكاميرا.", {">exec", "<then"}, "world.setPostProcess(null);\n$exec(then)");
  // ---- AI: walking on the level's floors (the navigation is made from the still meshes with collision)
  add("AI.MoveToLocation", "AI", X, "AI Move To", "امشِ إلى مكان", "The actor (Pawn) walks to Destination on the floors, around walls and up ramps and stairs. Then: On Success, or On Fail if there's no way.",
      "الممثل يمشي لين يوصل المكان (Destination) على الأرضيات، يلف حول الجدران ويطلع المنحدرات والدرج. بعدها يشغّل On Success، أو On Fail إذا ما فيه طريق.",
      {">exec", ">Pawn:actor=\"self\"", ">Destination:vector", ">Speed:number=3.5", ">AcceptanceRadius:number=0.5", "<then", "<OnSuccess", "<OnFail"},
      "__bp.moveTo($in(Pawn), $in(Destination), +$in(Speed), +$in(AcceptanceRadius), () => {\n$exec(OnSuccess)\n}, () => {\n$exec(OnFail)\n});\n$exec(then)");
  add("AI.MoveToActor", "AI", X, "AI Move To Actor", "امشِ إلى ممثل", "The actor (Pawn) walks to another actor and follows it while it moves (Goal = the player when nothing is wired). On Success when it gets within Acceptance Radius.",
      "الممثل يمشي لممثل ثاني ويلحقه لو تحرك (Goal = اللاعب إذا ما وصلت شيء). On Success لما يقرب منه بمسافة Acceptance Radius.",
      {">exec", ">Pawn:actor=\"self\"", ">Goal:actor=\"player\"", ">Speed:number=3.5", ">AcceptanceRadius:number=1", "<then", "<OnSuccess", "<OnFail"},
      "__bp.moveTo($in(Pawn), $in(Goal), +$in(Speed), +$in(AcceptanceRadius), () => {\n$exec(OnSuccess)\n}, () => {\n$exec(OnFail)\n});\n$exec(then)");
  add("AI.StopMovement", "AI", X, "Stop Movement", "وقف المشي", "The actor stops walking (On Fail of its Move To runs).", "الممثل يوقف مشي (يشتغل On Fail حق عقدة المشي).",
      {">exec", T, "<then"}, "{ const __t = $in(Target); if (__t && __t.stopMoving) __t.stopMoving(); }\n$exec(then)");
  add("AI.IsMoving", "AI", U, "Is Moving", "هل يمشي؟", "True while the actor walks somewhere (AI Move To).", "صح طول ما الممثل يمشي لمكان.", {T, "<ReturnValue:bool@!!($in(Target) && $in(Target).isMoving)"});
  add("Event.MoveFinished", "Events", E, "On Move Finished", "عند انتهاء المشي", "This actor's walk (AI Move To) ended: Success = it got there.", "مشي هذا الممثل انتهى: Success = وصل.", {"<then", "<Success:bool"});

  // ---- gameplay: traces, damage, attaching, decals, physics joints, carrying bodies, ragdolls, cars
  add("Physics.LineTrace", "Physics", X, "Line Trace", "تتبّع خط", "Finds the first thing on the line from Start to End (shooting, looking at things). Ignores this actor (and the player if Ignore Player).",
      "يلقى أول شيء على الخط من Start إلى End (للإطلاق، أو تعرف وش اللاعب يطالع). يتجاهل هذا الممثل (واللاعب إذا Ignore Player).",
      {">exec", ">Start:vector", ">End:vector=[0,0,-10]", ">IgnorePlayer:bool=true", "<then", "<Hit:bool", "<Location:vector", "<Normal:vector", "<HitActor:actor", "<Distance:number", "<Bone:string"},
      "{ const __h = world.raycast(__bp.vec($in(Start)), __bp.vec($in(End)), { ignore: self ? [self] : [], ignorePlayer: !!$in(IgnorePlayer) }); __bp.lastHit = __h;\n$out(Hit) = !!__h; $out(Location) = __h ? __h.position : __bp.vec($in(End)); $out(Normal) = __h ? __h.normal : __bp.v(0, 1, 0);\n"
      "$out(HitActor) = __h ? (__h.player ? world.player : __h.actor) : null; $out(Distance) = __h ? __h.distance : 0; $out(Bone) = __h ? __h.bone : ''; }\n$exec(then)");
  add("Physics.TraceFromCamera", "Physics", X, "Line Trace From Camera", "تتبّع من الكاميرا", "A line from the camera where the player looks, Length metres long (aiming, interacting).", "خط من الكاميرا للمكان اللي يطالعه اللاعب بطول Length متر (للتصويب والتفاعل).",
      {">exec", ">Length:number=100", "<then", "<Hit:bool", "<Location:vector", "<Normal:vector", "<HitActor:actor", "<Distance:number"},
      "{ const __c = world.camera; const __h = world.raycast(__c.position, __bp.vadd(__c.position, __bp.vmul(__c.forward, +$in(Length))), { ignorePlayer: true }); __bp.lastHit = __h;\n$out(Hit) = !!__h; $out(Location) = __h ? __h.position : __bp.vadd(__c.position, __bp.vmul(__c.forward, +$in(Length)));\n"
      "$out(Normal) = __h ? __h.normal : __bp.v(0, 1, 0); $out(HitActor) = __h ? __h.actor : null; $out(Distance) = __h ? __h.distance : 0; }\n$exec(then)");
  add("Damage.Apply", "Damage", X, "Apply Damage", "طبّق ضرر", "Hurts an actor (its Event Any Damage runs) or the player (loses health). Impulse pushes a physics body or a ragdoll where it was hit.",
      "يضر ممثل (يشتغل عنده حدث Any Damage) أو اللاعب (تنقص صحته). Impulse يدفع الجسم الفيزيائي أو الجثة من مكان الضربة.",
      {">exec", ">DamagedActor:actor", ">BaseDamage:number=20", ">DamageType:string=\"bullet\"", ">HitLocation:vector", ">Impulse:number=0", "<then"},
      "{ const __t = $in(DamagedActor), __p = __bp.pt($in(HitLocation)) || __bp.pos(__t); const __d = __bp.vnorm(__bp.vsub(__p, __bp.pos(self)));\n"
      "if (__t) world.applyDamage(__t, +$in(BaseDamage), { type: __bp.str($in(DamageType)), from: self, point: __p, direction: __d, impulse: +$in(Impulse) }); }\n$exec(then)");
  add("Damage.ApplyRadial", "Damage", X, "Apply Radial Damage", "ضرر دائري (انفجار)", "An explosion: hurts every actor and the player within Radius (less further away, walls shield), pushes bodies away.",
      "انفجار: يضر كل الممثلين واللاعب داخل نصف القطر (أقل كل ما بعدوا، والجدران تحمي)، ويدفع الأجسام بعيد.",
      {">exec", ">Origin:vector", ">Radius:number=6", ">BaseDamage:number=80", ">Impulse:number=1500", ">DamageType:string=\"explosion\"", "<then", "<HitActors:array"},
      "$out(HitActors) = world.applyRadialDamage(__bp.vec($in(Origin)), +$in(Radius), +$in(BaseDamage), { impulse: +$in(Impulse), type: __bp.str($in(DamageType)), from: self });\n$exec(then)");
  add("Event.AnyDamage", "Events", E, "Event Any Damage", "حدث أي ضرر", "This actor was hurt (Apply Damage, an explosion, a script). Damage = how much; Instigator = who did it.",
      "هذا الممثل انضر (Apply Damage أو انفجار أو سكربت). Damage = كم الضرر، Instigator = مين سواه.", {"<then", "<Damage:number", "<DamageType:string", "<Instigator:actor", "<HitLocation:vector"});
  add("Event.PlayerDamage", "Events", E, "Event Player Damaged", "حدث ضرر اللاعب", "The player was hurt (health went down).", "اللاعب انضر (نقصت صحته).", {"<then", "<Damage:number", "<DamageType:string", "<Instigator:actor"});
  add("Event.PlayerDeath", "Events", E, "Event Player Death", "حدث موت اللاعب", "The player's health reached 0. (With nothing here the player starts again at the Player Start.)", "صحة اللاعب وصلت صفر. (إذا ما فيه شيء هنا اللاعب يرجع من نقطة البداية.)", {"<then"});
  add("Player.GetHealth", "Player", U, "Get Player Health", "صحة اللاعب", "The player's health (100 at the start) and the most it can be.", "صحة اللاعب (100 في البداية) وأعلى قيمة لها.", {"<Health:number@world.player.health", "<MaxHealth:number@world.player.maxHealth"});
  add("Player.SetHealth", "Player", X, "Set Player Health", "حدد صحة اللاعب", "Sets the player's health (and its most). Above 0 brings a dead player back.", "يحدد صحة اللاعب (وأعلى قيمة). فوق الصفر يرجّع اللاعب الميت.",
      {">exec", ">Health:number=100", ">MaxHealth:number=100", "<then"}, "world.player.set({ maxHealth: +$in(MaxHealth), health: +$in(Health) });\n$exec(then)");
  add("Player.Heal", "Player", X, "Heal Player", "عالج اللاعب", "Gives the player health (up to the most).", "يزيد صحة اللاعب (لين أعلى قيمة).", {">exec", ">Amount:number=25", "<then"}, "world.player.heal(+$in(Amount));\n$exec(then)");
  add("Attach.ToActor", "Attach", X, "Attach Actor To Actor", "ألصق ممثل بممثل", "Target moves with Parent from now on (a weapon in a hand: Bone = Hand_R). Keep World = it stays where it is; else it goes to the bone / parent.",
      "الممثل Target يتحرك مع Parent من الحين (سلاح في اليد: Bone = Hand_R). Keep World = يبقى مكانه، وإلا يروح للعظمة / الأب.",
      {">exec", T, ">Parent:actor", ">Bone:string=\"\"", ">KeepWorld:bool=false", ">Offset:vector", ">Rotation:vector", "<then"},
      "{ const __t = $in(Target), __p = $in(Parent); if (__t && __t.attachTo && __p) __t.attachTo(__p, { bone: __bp.str($in(Bone)), keepWorld: !!$in(KeepWorld), offset: __bp.vec($in(Offset)), rotation: __bp.vec($in(Rotation)) }); }\n$exec(then)");
  add("Attach.ToCamera", "Attach", X, "Attach To Camera", "ألصق بالكاميرا", "Target moves with the camera (a weapon in first person, a flashlight). Offset: X right, Y up, Z back (-Z in front).",
      "الممثل يتحرك مع الكاميرا (سلاح بمنظور الشخص الأول، كشاف). Offset: X يمين، Y فوق، Z ورا (‎-Z قدّام).",
      {">exec", T, ">Offset:vector=[0.25,-0.25,-0.5]", ">Rotation:vector", "<then"}, "{ const __t = $in(Target); if (__t && __t.attachTo) __t.attachTo('camera', { offset: __bp.vec($in(Offset)), rotation: __bp.vec($in(Rotation)) }); }\n$exec(then)");
  add("Attach.Detach", "Attach", X, "Detach From Actor", "افصل الممثل", "Target stops moving with its parent and stays where it is (a physics actor falls).", "الممثل يتوقف عن الحركة مع أبوه ويبقى مكانه (لو فيزيائي يطيح).",
      {">exec", T, "<then"}, "{ const __t = $in(Target); if (__t && __t.detach) __t.detach({ keepWorld: true }); }\n$exec(then)");
  add("Decal.Spawn", "Decals", X, "Spawn Decal", "ارسم أثر (Decal)", "Lays a picture on a surface: Blood, Bullet (a hole), Scorch, or a picture of the project. Use a Line Trace's Location and Normal. Life Span 0 = stays.",
      "يرسم صورة على سطح: Blood دم، Bullet أثر رصاصة، Scorch أثر حريق، أو صورة من المشروع. استخدم Location و Normal من Line Trace. Life Span صفر = يبقى.",
      {">exec", ">Type:string=\"Blood\"", ">Location:vector", ">Normal:vector=[0,1,0]", ">Size:number=0.8", ">Color:string=\"\"", ">AttachTo:actor", ">LifeSpan:number=0", "<then"},
      "{ const __o = { type: __bp.str($in(Type)), size: +$in(Size), life: +$in(LifeSpan) }; if ($in(Color)) __o.color = __bp.str($in(Color)); const __a = $in(AttachTo); if (__a && __a.id) __o.actor = __a;\n"
      "const __lt = String(__o.type).toLowerCase(); if (!['blood', 'bullet', 'scorch', 'splat', 'hole', 'burn'].includes(__lt)) __o.texture = __o.type; world.spawnDecal(__bp.vec($in(Location)), __bp.vec($in(Normal)), __o); }\n$exec(then)");
  // ---- visual effects (particle systems, like Unreal's Niagara)
  add("VFX.SpawnAtLocation", "VFX", X, "Spawn System at Location", "شغّل مؤثر في مكان", "Plays a particle system (VFX Editor) or a ready made one: Fire, Smoke, Sparks, Explosion, Magic, Rain, Snow, Fireflies, Fountain, Portal, Steam, Dust, MuzzleFlash, Trail, Fireworks, Waterfall. One that doesn't loop goes by itself when it ends.",
      "يشغّل مؤثر جزيئات (من محرر المؤثرات) أو جاهز: Fire نار، Smoke دخان، Sparks شرار، Explosion انفجار، Magic سحر، Rain مطر، Snow ثلج، Fireworks ألعاب نارية... اللي ما يتكرر يختفي لحاله لما يخلص.",
      {">exec", ">System:string=\"Explosion\"", ">Location:vector", ">Rotation:vector", ">Scale:number=1", ">LifeSpan:number=0", "<then", "<ReturnValue:any"},
      "$out(ReturnValue) = vfx.spawn(__bp.str($in(System)), __bp.vec($in(Location)), { rotation: __bp.vec($in(Rotation)), scale: +$in(Scale) || 1, life: +$in(LifeSpan) || 0 });\n$exec(then)");
  add("VFX.SpawnAttached", "VFX", X, "Spawn System Attached", "شغّل مؤثر ملصوق", "Plays a particle system that moves with an actor (or one of its model's bones): a torch's flame, a rocket's trail, a magic aura. Offset is in the actor's space.",
      "يشغّل مؤثر يتحرك مع ممثل (أو عظمة من مجسمه): شعلة، ذيل صاروخ، هالة سحر. Offset بالنسبة للممثل.",
      {">exec", ">System:string=\"Fire\"", ">AttachTo:actor=\"self\"", ">Bone:string=\"\"", ">Offset:vector", ">Rotation:vector", ">Scale:number=1", "<then", "<ReturnValue:any"},
      "{ const __a = $in(AttachTo); $out(ReturnValue) = vfx.spawn(__bp.str($in(System)), [0, 0, 0], { attach: __a && __a.id ? __a.id : 'player', bone: __bp.str($in(Bone)), offset: __bp.vec($in(Offset)), rotation: __bp.vec($in(Rotation)), scale: +$in(Scale) || 1 }); }\n$exec(then)");
  add("VFX.Activate", "VFX", X, "Activate System", "شغّل المؤثر", "A Particle System actor starts spawning (Reset: from the beginning).", "ممثل مؤثر جزيئات يبدأ يطلّع جزيئات (Reset: من البداية).",
      {">exec", T, ">Reset:bool=false", "<then"}, "{ const __t = $in(Target); if (__t) vfx.activate(__t, $in(Reset) ? 'restart' : true); }\n$exec(then)");
  add("VFX.Deactivate", "VFX", X, "Deactivate System", "أوقف المؤثر", "A Particle System actor stops spawning; what is out finishes its life.", "ممثل المؤثر يوقف؛ الجزيئات اللي طلعت تكمل عمرها.",
      {">exec", T, "<then"}, "{ const __t = $in(Target); if (__t) vfx.deactivate(__t); }\n$exec(then)");
  add("VFX.SetParameters", "VFX", X, "Set System Parameters", "غيّر إعدادات المؤثر", "A Particle System actor's User Parameters: Rate (more / fewer particles), Size, Speed, Tint (a colour), Alpha.",
      "إعدادات ممثل المؤثر: Rate الكمية، Size الحجم، Speed السرعة، Tint اللون، Alpha الشفافية.",
      {">exec", T, ">Rate:number=1", ">Size:number=1", ">Speed:number=1", ">Tint:string=\"#ffffff\"", ">Alpha:number=1", "<then"},
      "{ const __t = $in(Target); if (__t) vfx.setParams(__t, { rate: +$in(Rate), size: +$in(Size), speed: +$in(Speed), tint: __bp.str($in(Tint)) || '#ffffff', alpha: +$in(Alpha) }); }\n$exec(then)");
  add("VFX.Stop", "VFX", X, "Stop Spawned System", "أوقف مؤثر شغّلته", "A system from Spawn System: stops spawning (Kill: gone at once with its particles).", "مؤثر من Spawn System: يوقف (Kill: يختفي فوراً مع جزيئاته).",
      {">exec", ">System:any", ">Kill:bool=false", "<then"}, "{ const __h = $in(System); if (__h && __h.stop) { if ($in(Kill)) __h.kill(); else __h.stop(); } }\n$exec(then)");
  add("Material.SetScalarParameter", "Material", X, "Set Scalar Parameter Value", "غيّر رقم في المادة", "Changes a Scalar Parameter of the actor's material graph, on this actor only (a glow's strength, a dissolve amount).",
      "يغيّر معامل رقم (Scalar Parameter) في مادة الممثل، لهذا الممثل بس (قوة التوهج، مقدار الذوبان).", {">exec", T, ">ParameterName:string=\"Param\"", ">Value:number=1", "<then"},
      "{ const __t = $in(Target); if (__t && __t.setMaterialParam) __t.setMaterialParam(__bp.str($in(ParameterName)), +$in(Value)); }\n$exec(then)");
  add("Material.SetVectorParameter", "Material", X, "Set Vector Parameter Value", "غيّر لون في المادة", "Changes a Vector Parameter (a colour, #rrggbb) of the actor's material graph, on this actor only.",
      "يغيّر معامل لون (Vector Parameter) في مادة الممثل، لهذا الممثل بس (#rrggbb).", {">exec", T, ">ParameterName:string=\"Color\"", ">Value:string=\"#ff8800\"", "<then"},
      "{ const __t = $in(Target); if (__t && __t.setMaterialParam) __t.setMaterialParam(__bp.str($in(ParameterName)), __bp.str($in(Value))); }\n$exec(then)");
  add("Physics.Ragdoll", "Physics", X, "Ragdoll", "حوّله جثة (Ragdoll)", "A character model goes limp and falls (each bone a physics body). Impulse pushes it, from Hit Location.",
      "مجسم الشخصية يرتخي ويطيح (كل عظمة تصير جسم فيزيائي). Impulse يدفعه من Hit Location.", {">exec", T, ">Impulse:vector", ">HitLocation:vector", "<then"},
      "{ const __t = $in(Target); if (__t && __t.ragdoll) { const __o = { impulse: __bp.vec($in(Impulse)) }; const __p = __bp.pt($in(HitLocation)); if (__p) __o.point = __p; __t.ragdoll(__o); } }\n$exec(then)");
  add("Physics.IsRagdoll", "Physics", U, "Is Ragdoll", "هل هو جثة؟", "True when the actor is a ragdoll.", "صح لو الممثل صار جثة.", {T, "<ReturnValue:bool@!!($in(Target) && $in(Target).isRagdoll)"});
  add("Physics.AddImpulseAt", "Physics", X, "Add Impulse at Location", "ادفع من نقطة", "Pushes a physics actor (or a ragdoll) at a point: it spins as well as moves.", "يدفع ممثل فيزيائي (أو جثة) من نقطة: يدور ويتحرك.",
      {">exec", T, ">Impulse:vector=[0,0,-500]", ">Location:vector", "<then"}, "{ const __t = $in(Target); if (__t && __t.addImpulse) __t.addImpulse(__bp.vec($in(Impulse)), __bp.pt($in(Location))); }\n$exec(then)");
  add("Physics.AddJoint", "Physics", X, "Add Physics Constraint", "أضف وصلة فيزيائية", "Holds two actors together (Actor 2 empty = the world): Hinge (a door), Fixed, BallSocket (a chain), Slider (a drawer), Distance (a rope). Limits: Min / Max (degrees or m).",
      "يربط ممثلين ببعض (Actor 2 فاضي = العالم): Hinge مفصلة باب، Fixed ثابت، BallSocket كرة (سلسلة)، Slider ينزلق (درج)، Distance مسافة (حبل). الحدود Min و Max (درجات أو متر).",
      {">exec", ">Kind:string=\"Hinge\"", ">Actor1:actor=\"self\"", ">Actor2:actor", ">Pivot:vector", ">Axis:vector=[0,1,0]", ">Min:number=-90", ">Max:number=90", ">BreakForce:number=0", "<then", "<Joint:string"},
      "{ const __a = $in(Actor1); const __o = { kind: __bp.str($in(Kind)), a: __a, b: $in(Actor2) || null, axis: __bp.vec($in(Axis)), min: +$in(Min), max: +$in(Max), breakForce: +$in(BreakForce) };\n"
      "const __pv = __bp.vec($in(Pivot)); if (__pv.x || __pv.y || __pv.z) __o.pivot = __pv; const __j = __a ? world.addJoint(__o) : null; $out(Joint) = __j ? __j.id : ''; }\n$exec(then)");
  add("Physics.JointMotor", "Physics", X, "Set Constraint Motor", "محرّك الوصلة", "Turns a Hinge (degrees/s) or moves a Slider (m/s) by itself, up to Force. Force 0 = off.", "يدوّر المفصلة (درجة/ثانية) أو يحرك المنزلق (متر/ثانية) لحاله بقوة Force. القوة 0 = طافي.",
      {">exec", ">Joint:string", ">Speed:number=90", ">Force:number=5000", "<then"}, "__bp.joint($in(Joint)).setMotor(+$in(Speed), +$in(Force));\n$exec(then)");
  add("Physics.JointTarget", "Physics", X, "Set Constraint Target", "هدف الوصلة", "A Hinge turns to an angle (degrees) or a Slider moves to a position (m), and holds there.", "المفصلة تدور لزاوية (درجات) أو المنزلق يتحرك لمكان (متر) ويثبت.",
      {">exec", ">Joint:string", ">Target:number=90", ">Force:number=5000", "<then"}, "__bp.joint($in(Joint)).setTarget(+$in(Target), +$in(Force));\n$exec(then)");
  add("Physics.BreakJoint", "Physics", X, "Break Constraint", "اكسر الوصلة", "Removes a physics constraint: the actors come apart.", "يشيل الوصلة: الممثلين ينفصلون.", {">exec", ">Joint:string", "<then"}, "__bp.joint($in(Joint)).remove();\n$exec(then)");
  add("Physics.GetJoint", "Physics", U, "Get Constraint", "وصلة الممثل", "The joint of a Physics Constraint actor (its id).", "الوصلة حق ممثل Physics Constraint (معرّفها).", {T, "<Joint:string@(($in(Target) && $in(Target).joint) ? $in(Target).joint.id : '')"});
  add("Event.JointBreak", "Events", E, "On Constraint Broken", "عند انكسار الوصلة", "A physics constraint of this actor broke (pulled harder than its Break Force).", "وصلة فيزيائية حق هذا الممثل انكسرت (انسحبت أقوى من Break Force).", {"<then", "<Joint:string"});
  add("Physics.Grab", "Physics", X, "Grab", "امسك جسم", "Picks up a physics body (a box, a ragdoll's arm) at a point; move it with Move Grabbed every frame, then Release.", "يمسك جسم فيزيائي (صندوق، يد جثة) من نقطة؛ حركه بـ Move Grabbed كل إطار، وبعدين Release.",
      {">exec", T, ">Location:vector", "<then", "<Handle:string"}, "{ const __g = $in(Target) ? world.grab($in(Target), __bp.vec($in(Location))) : null; $out(Handle) = __g ? __g.id : ''; }\n$exec(then)");
  add("Physics.MoveGrabbed", "Physics", X, "Move Grabbed", "حرّك الممسوك", "Pulls what is grabbed toward Location (in front of the camera to carry it).", "يسحب الشيء الممسوك لمكان Location (قدّام الكاميرا عشان تشيله).",
      {">exec", ">Handle:string", ">Location:vector", "<then"}, "__bp.grab($in(Handle)).moveTo(__bp.vec($in(Location)));\n$exec(then)");
  add("Physics.Release", "Physics", X, "Release", "اترك الممسوك", "Lets go of what is grabbed; Velocity throws it.", "يترك الشيء الممسوك؛ Velocity ترميه.", {">exec", ">Handle:string", ">Velocity:vector", "<then"},
      "__bp.grab($in(Handle)).release(__bp.vec($in(Velocity)));\n$exec(then)");
  add("Vehicle.Enter", "Vehicle", X, "Enter Vehicle", "اركب السيارة", "The player gets in this car and drives it (W / S, A / D, Space hand brake, E out).", "اللاعب يركب السيارة ويسوقها (W و S، A و D، Space فرامل اليد، E نزول).",
      {">exec", T, "<then"}, "{ const __t = $in(Target); if (__t && __t.vehicle) __t.vehicle.enter(); }\n$exec(then)");
  add("Vehicle.Exit", "Vehicle", X, "Exit Vehicle", "انزل من السيارة", "The player gets out of the car they drive.", "اللاعب ينزل من السيارة.", {">exec", "<then"}, "world.player.exitVehicle();\n$exec(then)");
  add("Vehicle.SetInput", "Vehicle", X, "Set Vehicle Input", "تحكم السيارة", "Drives a car from the Blueprint (a car of the AI): Throttle -1..1, Steering -1 (left) .. 1 (right), Brake and Handbrake 0..1.",
      "يسوق السيارة من البلوبرنت (سيارة الذكاء الاصطناعي): Throttle البنزين من ‎-1 إلى 1، Steering الدركسون من ‎-1 يسار إلى 1 يمين، Brake و Handbrake من 0 إلى 1.",
      {">exec", T, ">Throttle:number=1", ">Steering:number=0", ">Brake:number=0", ">Handbrake:number=0", "<then"},
      "{ const __t = $in(Target); const __v = __t && __t.vehicle; if (__v) __v.setInput(+$in(Throttle), +$in(Steering), +$in(Brake), +$in(Handbrake)); }\n$exec(then)");
  add("Vehicle.Speed", "Vehicle", U, "Get Vehicle Speed", "سرعة السيارة", "How fast the car goes (km/h; below 0 = backwards), its engine's RPM and gear.", "سرعة السيارة (كم/ساعة؛ تحت الصفر = رجوع)، ودورات المحرك والقير.",
      {T, "<Speed:number@(($in(Target) && $in(Target).vehicle) ? $in(Target).vehicle.speed : 0)", "<RPM:number@(($in(Target) && $in(Target).vehicle) ? $in(Target).vehicle.rpm : 0)", "<Gear:number@(($in(Target) && $in(Target).vehicle) ? $in(Target).vehicle.gear : 0)"});
  add("Vehicle.PlayerVehicle", "Vehicle", U, "Get Player Vehicle", "سيارة اللاعب", "The car the player drives (nothing when walking).", "السيارة اللي يسوقها اللاعب (لا شيء لو يمشي).", {"<Vehicle:actor@world.player.vehicle"});
  add("Event.VehicleEnter", "Events", E, "On Vehicle Enter", "عند ركوب السيارة", "The player got in a car.", "اللاعب ركب سيارة.", {"<then", "<Vehicle:actor"});
  add("Event.VehicleExit", "Events", E, "On Vehicle Exit", "عند النزول من السيارة", "The player got out of a car.", "اللاعب نزل من سيارة.", {"<then", "<Vehicle:actor"});

  // ---- functions (made in My Blueprint > Functions; their pins come from the function)
  add("Function.Entry", "Functions", E, "Function Entry", "بداية الدالة", "Where the function starts. Its outputs are the values it was called with.", "من هنا تبدأ الدالة. مخارجها هي القيم اللي انطلبت فيها.", {"<then"}, "", {{"Function", "NewFunction"}});
  add("Function.Return", "Functions", X, "Return Node", "إرجاع", "Ends the function and gives back its outputs.", "ينهي الدالة ويرجّع مخارجها.", {">exec"}, "", {{"Function", "NewFunction"}});
  add("Function.Call", "Functions", X, "Call Function", "استدعاء دالة", "Runs one of this Blueprint's functions with these inputs; its outputs come out here.", "يشغّل دالة من دوال البلوبرنت بهذي المدخلات، ونتائجها تطلع هنا.", {}, "", {{"Function", "NewFunction"}});

  // ---- animation (models with animations: .glb / .gltf)
  add("Event.AnimationEnd", "Events", E, "On Animation End", "عند انتهاء الحركة", "A model's animation that doesn't loop reached its end. Animation = its name.",
      "حركة المجسم (اللي ما تتكرر) وصلت لنهايتها. Animation = اسم الحركة.", {"<then", "<Animation:string"});
  add("Animation.Play", "Animation", X, "Play Animation", "شغّل حركة", "Plays an animation of the model (its name in the file: Idle, Walk, Run...). Blend Time = seconds to blend from the one before.",
      "يشغّل حركة من حركات المجسم (اسمها في الملف مثل Idle أو Walk أو Run). Blend Time = كم ثانية ينتقل فيها بنعومة من الحركة اللي قبلها.",
      {">exec", T, ">Animation:string=\"Idle\"", ">Loop:bool=true", ">PlayRate:number=1", ">BlendTime:number=0.2", "<then"},
      "{ const __t = $in(Target); if (__t && __t.playAnimation) __t.playAnimation($in(Animation), { loop: !!$in(Loop), speed: +$in(PlayRate), blend: +$in(BlendTime) }); }\n$exec(then)");
  add("Animation.Stop", "Animation", X, "Stop Animation", "أوقف الحركة", "Stops the model's animation (it goes back to how it is in the file).", "يوقف حركة المجسم (يرجع لشكله في الملف).",
      {">exec", T, "<then"}, "{ const __t = $in(Target); if (__t && __t.stopAnimation) __t.stopAnimation(); }\n$exec(then)");
  add("Animation.SetPlayRate", "Animation", X, "Set Play Rate", "سرعة الحركة", "How fast the animation plays (1 = normal, 2 = twice as fast, -1 = backwards).", "سرعة تشغيل الحركة (1 عادي، 2 ضعف السرعة، ‎-1 بالعكس).",
      {">exec", T, ">PlayRate:number=1", "<then"}, "{ const __t = $in(Target); if (__t && __t.playAnimation) __t.animationSpeed = +$in(PlayRate); }\n$exec(then)");
  add("Animation.Current", "Animation", U, "Get Current Animation", "الحركة الحالية", "The name of the animation that plays (\"\" = none).", "اسم الحركة اللي تشتغل الحين (فاضي = ولا حركة).",
      {T, "<ReturnValue:string@(($in(Target) && $in(Target).animation) ? $in(Target).animation.name : \"\")"});
  add("Animation.IsPlaying", "Animation", U, "Is Animation Playing", "هل الحركة شغالة؟", "True while an animation plays (false when one that doesn't loop has ended).", "صح طول ما فيه حركة شغالة (خطأ لما تخلص حركة ما تتكرر).",
      {T, "<ReturnValue:bool@!!(($in(Target) && $in(Target).animation) ? $in(Target).animation.playing : false)"});
  add("Animation.BoneLocation", "Animation", U, "Get Bone Location", "موقع العظمة", "Where a bone (joint) of the model is in the world: hold a sword in Hand_R, shoot from Muzzle...",
      "مكان عظمة (مفصل) من المجسم في العالم: تمسك سيف في Hand_R، تطلق من Muzzle...", {T, ">Bone:string=\"Hand_R\"", "<ReturnValue:vector@__bp.bone($in(Target), $in(Bone))"});

  add("Animation.SetBlendSpace", "Animation", X, "Set Blend Space", "مزج الحركات (Blend Space)", "Mixes animations by a value (speed): Idle at 0, Walk at 1.5, Run at 5 - the two either side of Value play mixed, in step. Then Set Blend Value every frame.",
      "يمزج الحركات حسب قيمة (السرعة): Idle عند 0، Walk عند 1.5، Run عند 5 - الحركتين اللي حول القيمة تشتغل ممزوجة بنفس الخطوة. بعدها Set Blend Value كل إطار.",
      {">exec", T, ">Anim1:string=\"Idle\"", ">At1:number=0", ">Anim2:string=\"Walk\"", ">At2:number=1.5", ">Anim3:string=\"Run\"", ">At3:number=5", ">Value:number=0", "<then"},
      "{ const __t = $in(Target); const __l = [[$in(Anim1), +$in(At1)], [$in(Anim2), +$in(At2)], [$in(Anim3), +$in(At3)]].filter(x => x[0]); if (__t && __t.setBlendSpace) __t.setBlendSpace(__l, +$in(Value)); }\n$exec(then)");
  add("Animation.SetBlendValue", "Animation", X, "Set Blend Value", "قيمة المزج", "The value of the blend space (the speed): which animations play, mixed how much.", "قيمة المزج (السرعة): أي حركات تشتغل وبأي نسبة.",
      {">exec", T, ">Value:number=0", "<then"}, "{ const __t = $in(Target); if (__t) __t.blendValue = +$in(Value); }\n$exec(then)");
  add("Animation.PlayLayer", "Animation", X, "Play Animation On Bone", "حركة على جزء من الجسم", "Plays an animation from a bone down (Spine: the upper body shoots or waves while the legs keep walking). Event Animation End when it ends.",
      "يشغّل حركة من عظمة ونازل (Spine: الجزء العلوي يطلق أو يأشر والرجول تكمل مشي). حدث Animation End لما تخلص.",
      {">exec", T, ">Animation:string", ">Bone:string=\"Spine\"", ">Loop:bool=false", ">Weight:number=1", "<then"},
      "{ const __t = $in(Target); if (__t && __t.playLayer) __t.playLayer($in(Animation), { bone: __bp.str($in(Bone)), loop: !!$in(Loop), weight: +$in(Weight) }); }\n$exec(then)");
  add("Animation.StopLayer", "Animation", X, "Stop Animation On Bone", "أوقف حركة الجزء", "The part of the body goes back to the rest of the animation.", "الجزء يرجع لباقي الحركة.", {">exec", T, "<then"}, "{ const __t = $in(Target); if (__t && __t.stopLayer) __t.stopLayer(); }\n$exec(then)");
  add("Animation.SetIK", "Animation", X, "Set IK Target", "مد العظمة لمكان (IK)", "A hand (or foot) reaches for a place or an actor - the arm bends to get there (a hand on a door, on a gun). Weight 0 = let go.",
      "اليد (أو الرجل) تمتد لمكان أو ممثل - الذراع ينثني عشان يوصل (يد على باب، على سلاح). Weight صفر = يتركه.",
      {">exec", T, ">Bone:string=\"Hand_R\"", ">Location:vector", ">ToActor:actor", ">Weight:number=1", "<then"},
      "{ const __t = $in(Target); if (__t && __t.setIK) { const __a = $in(ToActor); __t.setIK(__bp.str($in(Bone)), +$in(Weight) <= 0 ? null : (__a || __bp.vec($in(Location))), { weight: +$in(Weight) }); } }\n$exec(then)");
  add("Animation.LookAt", "Animation", X, "Look At", "خله يطالع", "The head turns to look at a place or an actor (the player), up to Max Angle. Nothing = looks ahead again.", "الراس يلف ويطالع مكان أو ممثل (اللاعب)، لين Max Angle. لا شيء = يرجع يطالع قدام.",
      {">exec", T, ">ToActor:actor=\"player\"", ">Location:vector", ">MaxAngle:number=70", "<then"},
      "{ const __t = $in(Target); if (__t && __t.lookAt) { const __a = $in(ToActor); const __v = __bp.pt($in(Location)); __t.lookAt(__a || __v || null, { maxAngle: +$in(MaxAngle) }); } }\n$exec(then)");
  add("Animation.AutoAnimate", "Animation", X, "Set Auto Animate", "حركة تلقائية", "On: idle / walk / run by itself from how fast the character moves (Move To). Playing an animation turns it off.",
      "شغّال: يوقف / يمشي / يركض لحاله حسب سرعة الشخصية (Move To). تشغيل حركة يطفيه.", {">exec", T, ">On:bool=true", "<then"}, "{ const __t = $in(Target); if (__t) __t.autoAnimate = !!$in(On); }\n$exec(then)");
  add("Animation.SetBoneScale", "Animation", X, "Set Bone Scale", "حجم العظمة", "Makes a bone (and what hangs on it) bigger or smaller; 0 = gone (a limb or head shot off - add blood with Spawn Decal).",
      "يكبّر أو يصغّر عظمة (واللي معلّق فيها)؛ 0 = تختفي (يد أو راس انقطع - حط دم بـ Spawn Decal).", {">exec", T, ">Bone:string=\"Head\"", ">Scale:number=0", "<then"},
      "{ const __t = $in(Target); if (__t && __t.setBoneScale) __t.setBoneScale($in(Bone), +$in(Scale)); }\n$exec(then)");
  add("Physics.Fracture", "Physics", X, "Break Into Pieces", "كسّره قطع", "Breaks a mesh into pieces that fly from Point and fall (like Unreal's Chaos destruction). Pieces 0 = its Destructible setting.",
      "يكسّر مجسم لقطع تطير من النقطة وتطيح (زي تدمير Chaos في Unreal). القطع 0 = حسب إعداد Destructible.", {">exec", T, ">Point:vector", ">Impulse:number=300", ">Pieces:number=0", "<then", "<Broke:bool"},
      "{ const __t = $in(Target); $out(Broke) = !!(__t && __t.fracture && __t.fracture(__bp.pt($in(Point)), +$in(Impulse), +$in(Pieces) || 0)); }\n$exec(then)");
  add("Physics.ClothWind", "Physics", X, "Set Cloth Wind", "ريح القماش", "How the wind blows a Cloth (a flag, a curtain, a cape).", "كيف الريح تحرك القماش (علم، ستارة، عباية).",
      {">exec", T, ">Direction:vector=[1,0,0.3]", ">Strength:number=1", "<then"}, "{ const __t = $in(Target); if (__t && __t.setClothWind) __t.setClothWind(__bp.vec($in(Direction)), +$in(Strength)); }\n$exec(then)");
  add("Physics.ClothPin", "Physics", X, "Set Cloth Held At", "القماش ماسك من", "Where a Cloth is held: top, corners, left, none (it falls), all.", "وين القماش ماسك: top أو corners أو left أو none (يطيح) أو all.",
      {">exec", T, ">HeldAt:string=\"none\"", "<then"}, "{ const __t = $in(Target); if (__t && __t.setClothPin) __t.setClothPin(__bp.str($in(HeldAt))); }\n$exec(then)");
  add("Audio.PlaySound", "Audio", X, "Play Sound 2D", "شغّل صوت", "Plays a sound file from the project (sounds/coin.ogg ...).", "يشغّل ملف صوت من المشروع (مثل sounds/coin.ogg).", {">exec", ">Sound:string=\"sounds/click.ogg\"", ">Volume:number=1", "<then"},
      "if (typeof sound !== 'undefined') sound.play($in(Sound), { volume: $in(Volume) });\n$exec(then)");
  add("Audio.PlaySoundAt", "Audio", X, "Play Sound at Location", "شغّل صوت في مكان", "Plays a sound at a place (quieter far away).", "يشغّل صوت في مكان معين (يوطى كل ما بعدت).", {">exec", ">Sound:string=\"sounds/click.ogg\"", ">Location:vector", ">Volume:number=1", "<then"},
      "if (typeof sound !== 'undefined') sound.play($in(Sound), { volume: $in(Volume), position: __bp.arr($in(Location)) });\n$exec(then)");

  // ---- saving
  add("Save.SetValue", "Save Game", X, "Save Value", "احفظ قيمة", "Saves a value under Key on the player's computer (kept after closing the game).", "يحفظ قيمة باسم Key في جهاز اللاعب (تبقى بعد ما يقفل اللعبة).",
      {">exec", ">Key:string=\"best\"", ">Value:any", "<then"}, "storage.setJSON(__bp.str($in(Key)), $in(Value));\n$exec(then)");
  add("Save.GetValue", "Save Game", U, "Load Value", "اقرأ قيمة محفوظة", "A saved value (or Default if it was never saved).", "قيمة محفوظة (أو Default إذا ما انحفظت قبل).", {">Key:string=\"best\"", ">Default:any=0", "<Value:any@storage.getJSON(__bp.str($in(Key)), $in(Default))"});

  // ---- math
  auto bin = [&](const char* type, const char* en, const char* ar, const char* dEn, const char* dAr, const char* expr, const char* bDef = "0") {
    add(type, "Math", U, en, ar, dEn, dAr, {">A:number=0", std::string(">B:number=") + bDef, std::string("<ReturnValue:number@") + expr}); };
  bin("Math.Add", "Add (+)", "جمع (+)", "A + B", "A زائد B", "($in(A) + $in(B))");
  bin("Math.Subtract", "Subtract (-)", "طرح (-)", "A - B", "A ناقص B", "($in(A) - $in(B))");
  bin("Math.Multiply", "Multiply (×)", "ضرب (×)", "A × B", "A ضرب B", "($in(A) * $in(B))", "1");
  bin("Math.Divide", "Divide (÷)", "قسمة (÷)", "A ÷ B (0 when B is 0)", "A تقسيم B (يطلع 0 إذا B صفر)", "__bp.div($in(A), $in(B))", "1");
  bin("Math.Modulo", "Modulo (%)", "باقي القسمة (%)", "What is left after A ÷ B", "الباقي بعد قسمة A على B", "__bp.mod($in(A), $in(B))", "2");
  bin("Math.Power", "Power", "أُس", "A to the power of B", "A أس B", "Math.pow($in(A), $in(B))", "2");
  bin("Math.Min", "Min", "الأصغر", "The smaller of A and B", "الأصغر بين A و B", "Math.min($in(A), $in(B))");
  bin("Math.Max", "Max", "الأكبر", "The bigger of A and B", "الأكبر بين A و B", "Math.max($in(A), $in(B))");
  auto un = [&](const char* type, const char* en, const char* ar, const char* dEn, const char* dAr, const char* expr) { add(type, "Math", U, en, ar, dEn, dAr, {">Value:number=0", std::string("<ReturnValue:number@") + expr}); };
  un("Math.Abs", "Absolute", "القيمة المطلقة", "The value without its minus sign", "القيمة بدون إشارة السالب", "Math.abs($in(Value))");
  un("Math.Round", "Round", "تقريب", "The nearest whole number", "أقرب رقم صحيح", "Math.round($in(Value))");
  un("Math.Floor", "Floor", "تقريب لتحت", "The whole number below", "الرقم الصحيح اللي تحته", "Math.floor($in(Value))");
  un("Math.Sqrt", "Square Root", "الجذر التربيعي", "√Value", "الجذر التربيعي", "Math.sqrt(Math.max(0, $in(Value)))");
  un("Math.Sin", "Sin (Degrees)", "جيب (درجات)", "Sine of an angle in degrees (waves, bobbing)", "جيب الزاوية بالدرجات (للحركة الموجية)", "Math.sin($in(Value) * Math.PI / 180)");
  un("Math.Cos", "Cos (Degrees)", "جيب التمام (درجات)", "Cosine of an angle in degrees", "جيب تمام الزاوية بالدرجات", "Math.cos($in(Value) * Math.PI / 180)");
  add("Math.Clamp", "Math", U, "Clamp", "حصر بين حدين", "Value kept between Min and Max.", "يخلي القيمة بين Min و Max.", {">Value:number=0", ">Min:number=0", ">Max:number=1", "<ReturnValue:number@Math.min(Math.max($in(Value), $in(Min)), $in(Max))"});
  add("Math.Lerp", "Math", U, "Lerp", "مزج بين قيمتين", "From A (Alpha 0) to B (Alpha 1).", "قيمة بين A (لما Alpha صفر) و B (لما Alpha واحد).", {">A:number=0", ">B:number=1", ">Alpha:number=0.5", "<ReturnValue:number@($in(A) + ($in(B) - $in(A)) * $in(Alpha))"});
  add("Math.RandomFloat", "Math", U, "Random Float in Range", "رقم عشوائي", "A random number between Min and Max.", "رقم عشوائي بين Min و Max.", {">Min:number=0", ">Max:number=1", "<ReturnValue:number@($in(Min) + Math.random() * ($in(Max) - $in(Min)))"});
  add("Math.RandomInt", "Math", U, "Random Integer in Range", "رقم صحيح عشوائي", "A random whole number from Min to Max.", "رقم صحيح عشوائي من Min إلى Max.", {">Min:number=1", ">Max:number=6", "<ReturnValue:number@__bp.randInt($in(Min), $in(Max))"});
  auto cmp = [&](const char* type, const char* en, const char* ar, const char* expr, PinType t) {
    std::string ti = pinTypeId(t); add(type, "Math", U, en, ar, std::string("True if ") + en, std::string("صحيح إذا ") + ar, {">A:" + ti, ">B:" + ti, std::string("<ReturnValue:bool@") + expr}); };
  cmp("Math.Equal", "Equal (==)", "يساوي (==)", "__bp.eq($in(A), $in(B))", PinType::Any);
  cmp("Math.NotEqual", "Not Equal (!=)", "لا يساوي (!=)", "!__bp.eq($in(A), $in(B))", PinType::Any);
  cmp("Math.Less", "Less (<)", "أصغر من (<)", "($in(A) < $in(B))", PinType::Number);
  cmp("Math.Greater", "Greater (>)", "أكبر من (>)", "($in(A) > $in(B))", PinType::Number);
  cmp("Math.LessEq", "Less or Equal (<=)", "أصغر أو يساوي (<=)", "($in(A) <= $in(B))", PinType::Number);
  cmp("Math.GreaterEq", "Greater or Equal (>=)", "أكبر أو يساوي (>=)", "($in(A) >= $in(B))", PinType::Number);
  add("Math.And", "Math", U, "AND", "و (AND)", "True if both are true.", "صحيح إذا الاثنين صح.", {">A:bool", ">B:bool", "<ReturnValue:bool@(!!$in(A) && !!$in(B))"});
  add("Math.Or", "Math", U, "OR", "أو (OR)", "True if one of them is true.", "صحيح إذا واحد منهم صح.", {">A:bool", ">B:bool", "<ReturnValue:bool@(!!$in(A) || !!$in(B))"});
  add("Math.Not", "Math", U, "NOT", "عكس (NOT)", "True becomes false, false becomes true.", "الصح يصير خطأ، والخطأ يصير صح.", {">A:bool", "<ReturnValue:bool@!$in(A)"});
  add("Math.Select", "Math", U, "Select", "اختيار", "A if Pick A is true, else B.", "يعطيك A إذا الشرط صح، وإلا B.", {">PickA:bool=true", ">A:any", ">B:any", "<ReturnValue:any@($in(PickA) ? $in(A) : $in(B))"});

  // ---- vectors
  add("Vector.Make", "Vector", U, "Make Vector", "سوِّ متجه", "A vector from X, Y and Z (Y is up).", "متجه من X و Y و Z (الـY لفوق).", {">X:number=0", ">Y:number=0", ">Z:number=0", "<ReturnValue:vector@__bp.v($in(X), $in(Y), $in(Z))"});
  add("Vector.Break", "Vector", U, "Break Vector", "فكّك المتجه", "X, Y and Z of a vector.", "يطلع X و Y و Z من المتجه.", {">InVec:vector", "<X:number@$in(InVec).x", "<Y:number@$in(InVec).y", "<Z:number@$in(InVec).z"});
  add("Vector.Add", "Vector", U, "Vector + Vector", "جمع متجهين", "A + B", "A زائد B", {">A:vector", ">B:vector", "<ReturnValue:vector@__bp.vadd($in(A), $in(B))"});
  add("Vector.Subtract", "Vector", U, "Vector - Vector", "طرح متجهين", "A - B (the way from B to A)", "A ناقص B (الاتجاه من B إلى A)", {">A:vector", ">B:vector", "<ReturnValue:vector@__bp.vsub($in(A), $in(B))"});
  add("Vector.Scale", "Vector", U, "Vector * Float", "ضرب متجه برقم", "Every part times Scale.", "كل جزء مضروب في Scale.", {">A:vector", ">Scale:number=1", "<ReturnValue:vector@__bp.vmul($in(A), $in(Scale))"});
  add("Vector.Length", "Vector", U, "Vector Length", "طول المتجه", "How long the vector is.", "طول المتجه.", {">A:vector", "<ReturnValue:number@__bp.vlen($in(A))"});
  add("Vector.Normalize", "Vector", U, "Normalize", "اتجاه بطول 1", "The same direction, length 1.", "نفس الاتجاه بطول 1.", {">A:vector", "<ReturnValue:vector@__bp.vnorm($in(A))"});
  add("Vector.Distance", "Vector", U, "Distance", "المسافة بين نقطتين", "Metres between two points.", "المسافة بالمتر بين نقطتين.", {">V1:vector", ">V2:vector", "<ReturnValue:number@__bp.dist($in(V1), $in(V2))"});

  // ---- text
  add("String.Append", "String", U, "Append", "ألصق نصين", "A then B as one text.", "النص A وبعده B كنص واحد.", {">A:string=\"Score: \"", ">B:string", "<ReturnValue:string@(__bp.str($in(A)) + __bp.str($in(B)))"});
  add("String.ToString", "String", U, "To String", "حوّل لنص", "Any value as text.", "أي قيمة كنص.", {">In:any", "<ReturnValue:string@__bp.str($in(In))"});
  add("String.Length", "String", U, "Length", "طول النص", "How many letters.", "عدد الحروف.", {">In:string", "<ReturnValue:number@__bp.str($in(In)).length"});
  add("String.Contains", "String", U, "Contains", "يحتوي على", "True if Text has Sub in it.", "صحيح إذا النص فيه الجزء Sub.", {">Text:string", ">Sub:string", "<ReturnValue:bool@__bp.str($in(Text)).includes(__bp.str($in(Sub)))"});

  // ---- arrays
  add("Array.Length", "Array", U, "Array Length", "عدد العناصر", "How many things are in the array.", "عدد العناصر في القائمة.", {">Array:array", "<ReturnValue:number@($in(Array) || []).length"});
  add("Array.Get", "Array", U, "Get (Array)", "عنصر من القائمة", "The element at Index (0 = the first).", "العنصر اللي في المكان Index (صفر = الأول).", {">Array:array", ">Index:number=0", "<ReturnValue:any@($in(Array) || [])[Math.round($in(Index))]"});

  // ---- variables (their pins take the variable's type)
  add("Var.Get", "Variables", U, "Get", "اقرأ متغير", "Reads one of this Blueprint's variables.", "يقرأ متغير من متغيرات هذا البلوبرنت.", {"<Value:any@v_$f(Var)"}, "", {{"Var", ""}});
  add("Var.Set", "Variables", X, "Set", "غيّر متغير", "Changes one of this Blueprint's variables.", "يغيّر قيمة متغير من متغيرات هذا البلوبرنت.", {">exec", ">Value:any", "<then", "<Output:any@v_$f(Var)"},
      "v_$f(Var) = $in(Value);\n$exec(then)", {{"Var", ""}});

  // ---- comment box
  add("Comment", "Utilities", BpNodeDef::Comment, "Comment", "تعليق", "A box with a note, to group nodes.", "صندوق فيه ملاحظة، لتجميع العقد.", {}, "", {{"Text", "Comment"}});
  // ---- cinematics (Level Sequences), AI (Behavior Trees, blackboard), State Machines, Data Tables
  add("Sequence.Play", "Cinematics", X, "Play Sequence", "شغّل مشهد", "Plays a Level Sequence (made in Window > Sequencer). On Finished runs when it ends.", "يشغّل مشهد سينمائي (من نافذة المشاهد). On Finished يشتغل لما يخلص.",
      {">exec", ">Sequence:string=\"LS_Intro\"", "<then", "<OnFinished"}, "{ const __s = String($in(Sequence)); const __off = sequence.onEnd(__s, () => { __off();\n$exec(OnFinished)\n}); sequence.play(__s); }\n$exec(then)");
  add("Sequence.Stop", "Cinematics", X, "Stop Sequence", "وقّف مشهد", "Stops a Level Sequence (empty: all of them).", "يوقف مشهد (فاضي: كلها).", {">exec", ">Sequence:string=\"\"", "<then"}, "sequence.stop($in(Sequence) || null);\n$exec(then)");
  add("Sequence.IsPlaying", "Cinematics", U, "Is Sequence Playing", "هل المشهد شغال؟", "True while the Level Sequence plays (empty: any).", "صح طول ما المشهد شغال.", {">Sequence:string=\"\"", "<ReturnValue:bool@sequence.isPlaying($in(Sequence) || null)"});
  add("Event.SequenceEvent", "Events", E, "On Sequence Event", "عند حدث في مشهد", "Runs when a Level Sequence reaches an Event key with this name (an explosion, a door that opens ...).", "يشتغل لما يوصل المشهد لمفتاح حدث بهالاسم (انفجار، باب ينفتح ...).", {"<then", "<Sequence:string"}, "", {{"Name", "Event"}});
  add("Dialogue.Start", "Cinematics", X, "Start Dialogue", "ابدأ محادثة", "Starts a Dialogue (Window > Dialogue Editor): the conversation box with its lines and choices. On Finished runs when it ends.", "يبدأ محادثة (من محرر المحادثات): صندوق الكلام بجمله وخياراته. On Finished يشتغل لما تخلص.",
      {">exec", ">Dialogue:string=\"DLG_Hello\"", "<then", "<OnFinished"}, "{ const __d = String($in(Dialogue)); const __off = dialogue.onEnd(__d, () => { __off();\n$exec(OnFinished)\n}); dialogue.play(__d); }\n$exec(then)");
  add("Dialogue.IsPlaying", "Cinematics", U, "Is Dialogue Playing", "هل المحادثة شغالة؟", "True while a Dialogue is on screen.", "صح طول ما فيه محادثة على الشاشة.", {"<ReturnValue:bool@dialogue.isPlaying()"});
  add("Dialogue.SetValue", "Cinematics", X, "Set Dialogue Value", "عيّن قيمة للمحادثات", "Sets a value the Dialogues read (their conditions: met_guard, gold >= 10 ...).", "يحط قيمة تقراها المحادثات (شروطها).", {">exec", ">Key:string=\"met\"", ">Value:number=1", "<then"}, "dialogue.set($in(Key), +$in(Value));\n$exec(then)");
  add("Dialogue.GetValue", "Cinematics", U, "Get Dialogue Value", "قيمة من المحادثات", "A value the Dialogues set (a choice the player made ...).", "قيمة حطتها المحادثات (خيار اختاره اللاعب ...).", {">Key:string=\"met\"", "<ReturnValue:number@(+dialogue.get($in(Key)) || 0)"});
  add("Event.DialogueEvent", "Events", E, "On Dialogue Event", "عند حدث في محادثة", "Runs when a Dialogue's line or choice sends this event (give an item, open a door ...).", "يشتغل لما جملة أو خيار في محادثة يرسل هالحدث (يعطي غرض، يفتح باب ...).", {"<then", "<Dialogue:string"}, "", {{"Name", "Event"}});
  add("Quest.Start", "Cinematics", X, "Start Quest", "ابدأ مهمة", "Starts a Quest (Window > Quest Editor): its objectives show at the top right.", "يبدأ مهمة (من محرر المهام): أهدافها تطلع فوق يمين.", {">exec", ">Quest:string=\"Q_Main\"", "<then"}, "quest.start($in(Quest));\n$exec(then)");
  add("Quest.Complete", "Cinematics", X, "Complete Objective", "أنجز هدف", "Marks an objective of a quest done (empty Objective: the whole quest).", "يعلّم هدف من مهمة إنه انتهى (فاضي: المهمة كلها).", {">exec", ">Quest:string=\"Q_Main\"", ">Objective:string=\"\"", "<then"}, "quest.complete($in(Quest), $in(Objective) || null);\n$exec(then)");
  add("Quest.IsComplete", "Cinematics", U, "Is Quest Complete", "هل المهمة انتهت؟", "True once every objective of the quest is done.", "صح لما تنتهي كل أهداف المهمة.", {">Quest:string=\"Q_Main\"", "<ReturnValue:bool@quest.isComplete($in(Quest))"});
  add("Quest.AddValue", "Cinematics", X, "Add to Story Value", "زِد قيمة القصة", "Adds to a value the quests and dialogues read (coins picked up, enemies beaten ...).", "يزيد قيمة تقراها المهام والمحادثات (عملات، أعداء ...).", {">exec", ">Key:string=\"coins\"", ">Amount:number=1", "<then", "<NewValue:number"}, "$out(NewValue) = story.add($in(Key), +$in(Amount));\n$exec(then)");
  add("Quest.SaveStory", "Save Game", X, "Save Story", "احفظ القصة", "Saves the story's values and quests (they come back with Load Story, after the game is closed too).", "يحفظ قيم القصة والمهام (ترجع بـ Load Story حتى بعد ما تنقفل اللعبة).", {">exec", ">Slot:string=\"story\"", "<then"}, "story.save($in(Slot));\n$exec(then)");
  add("Quest.LoadStory", "Save Game", X, "Load Story", "حمّل القصة", "Brings back the story's values and quests saved with Save Story. Found = there was a save.", "يرجّع قيم القصة والمهام المحفوظة. Found = كان فيه حفظ.", {">exec", ">Slot:string=\"story\"", "<then", "<Found:bool"}, "$out(Found) = story.load($in(Slot));\n$exec(then)");
  add("Event.QuestComplete", "Events", E, "On Quest Complete", "عند انتهاء مهمة", "Runs when this quest's objectives are all done.", "يشتغل لما تنتهي كل أهداف هالمهمة.", {"<then"}, "", {{"Name", "Q_Main"}});
  add("AI.RunBehaviorTree", "AI", X, "Run Behavior Tree", "شغّل شجرة سلوك", "The actor starts thinking with this Behavior Tree (Window > Behavior Tree Editor).", "الممثل يبدأ يفكر بهالشجرة.", {">exec", T, ">BehaviorTree:string=\"BT_Enemy\"", "<then"}, "ai.run($in(Target), $in(BehaviorTree));\n$exec(then)");
  add("AI.StopBehaviorTree", "AI", X, "Stop Behavior Tree", "وقّف شجرة السلوك", "The actor stops thinking (and walking).", "الممثل يوقف تفكير ومشي.", {">exec", T, "<then"}, "ai.stop($in(Target));\n$exec(then)");
  add("AI.SetBlackboardValue", "AI", X, "Set Blackboard Value", "عيّن قيمة في السبورة", "Sets a value of the actor's blackboard (its Behavior Tree reads it: conditions, Move To targets).", "يحط قيمة في سبورة الممثل (شجرته تقراها).", {">exec", T, ">Key:string=\"alert\"", ">Value:number=1", "<then"}, "ai.set($in(Target), $in(Key), $in(Value));\n$exec(then)");
  add("AI.SetBlackboardText", "AI", X, "Set Blackboard Text", "عيّن نص في السبورة", "Sets a text value (an actor's name as a Move To target ...).", "يحط نص في السبورة (اسم ممثل كهدف للمشي ...).", {">exec", T, ">Key:string=\"target\"", ">Value:string=\"\"", "<then"}, "ai.set($in(Target), $in(Key), String($in(Value)));\n$exec(then)");
  add("AI.GetBlackboardValue", "AI", U, "Get Blackboard Value", "قيمة من السبورة", "A number from the actor's blackboard.", "رقم من سبورة الممثل.", {T, ">Key:string=\"alert\"", "<ReturnValue:number@(+ai.get($in(Target), $in(Key)) || 0)"});
  add("AI.CurrentTask", "AI", U, "Current AI Task", "المهمة الحالية", "What the actor's Behavior Tree is doing now (Chase, Wait ...).", "وش تسوي شجرة الممثل الحين.", {T, "<ReturnValue:string@((ai.status($in(Target)) || {}).task || '')"});
  add("Event.AIEvent", "Events", E, "On AI Event", "عند حدث من الذكاء", "Runs when a Behavior Tree's Send Event task with this name runs (Attack, Shout ...). Actor = who sent it.", "يشتغل لما مهمة Send Event بهالاسم تشتغل في شجرة سلوك. Actor = اللي أرسله.", {"<then", "<Actor:actor"}, "", {{"Name", "Attack"}});
  add("Animation.SetStateParam", "Animation", X, "Set State Machine Value", "عيّن قيمة لآلة الحالات", "Sets a parameter of the actor's animation State Machine (its transitions read it).", "يحط قيمة لمتغير في آلة حالات حركة الممثل.", {">exec", T, ">Parameter:string=\"attack\"", ">Value:number=1", "<then"}, "stateMachine.set($in(Target), $in(Parameter), +$in(Value));\n$exec(then)");
  add("Animation.GetState", "Animation", U, "Get Animation State", "حالة الحركة", "The state its State Machine is in now.", "الحالة اللي فيها آلة الحالات الحين.", {T, "<ReturnValue:string@stateMachine.state($in(Target))"});
  add("World.SplineLocation", "World", U, "Get Location on Spline", "مكان على المسار", "The place a fraction T (0 = its start .. 1 = its end) along a Spline actor.", "المكان على مسار (Spline) عند T (0 بدايته .. 1 نهايته).", {">Spline:actor", ">T:number=0.5", "<ReturnValue:vector@((spline.at($in(Spline), +$in(T)) || {}).position || __bp.v(0, 0, 0))"});
  add("World.SplineLength", "World", U, "Get Spline Length", "طول المسار", "How long a Spline actor is (metres).", "طول المسار بالمتر.", {">Spline:actor", "<ReturnValue:number@spline.length($in(Spline))"});
  add("World.IsInWater", "World", U, "Is In Water", "هل في الماء؟", "True when the place is under a Water Body's surface.", "صح إذا المكان تحت سطح جسم مائي (Water Body).", {">Location:vector", "<ReturnValue:bool@water.isIn(__bp.vec($in(Location)))"});
  add("World.WaterSurface", "World", U, "Get Water Surface Height", "ارتفاع سطح الماء", "How high the water's surface is (with its waves) at a place over a Water Body (0 when there's none).", "ارتفاع سطح الماء (مع الموج) فوق مكان (0 إذا ما فيه ماء).", {">Location:vector", "<ReturnValue:number@(water.surface(__bp.vec($in(Location))) || 0)"});
  add("Player.IsSwimming", "Player", U, "Is Player Swimming", "هل اللاعب يسبح؟", "True while the player swims (in a Water Body or a block world's water).", "صح طول ما اللاعب يسبح.", {"<ReturnValue:bool@water.playerSwimming"});
  add("Data.GetValue", "Data Tables", U, "Get Data Table Value", "قيمة من جدول", "A value from a Data Table (Window > Data Tables): its Row and Column.", "قيمة من جدول بيانات: الصف والعمود.", {">Table:string=\"DT_Items\"", ">Row:string=\"Pistol\"", ">Column:string=\"Damage\"", "<ReturnValue:number@(+dataTable.value($in(Table), $in(Row), $in(Column), 0) || 0)"});
  add("Data.GetText", "Data Tables", U, "Get Data Table Text", "نص من جدول", "A text value from a Data Table.", "نص من جدول بيانات.", {">Table:string=\"DT_Items\"", ">Row:string=\"Pistol\"", ">Column:string=\"Name\"", "<ReturnValue:string@String(dataTable.value($in(Table), $in(Row), $in(Column), ''))"});
  add("Data.Localized", "Data Tables", U, "Get Localized Text", "نص مترجم", "The text of Key in the player's language, from the string table ST_Strings (a Data Table: rows = keys, columns = ar, en ...).", "نص المفتاح بلغة اللاعب من جدول ST_Strings (صفوف = المفاتيح، أعمدة = ar و en ...).", {">Key:string=\"Start\"", "<ReturnValue:string@i18n.t($in(Key))"});
  add("Data.SetLanguage", "Data Tables", X, "Set Language", "غيّر اللغة", "The language the game's texts use (a column of ST_Strings: ar, en ...); kept for the next time.", "اللغة اللي تستخدمها نصوص اللعبة (عمود في ST_Strings مثل ar و en)؛ تنحفظ للمرة الجاية.", {">exec", ">Language:string=\"ar\"", "<then"}, "i18n.set($in(Language));\n$exec(then)");
  add("Data.HasRow", "Data Tables", U, "Data Table Has Row", "هل الصف موجود؟", "True when the table has this row.", "صح إذا الجدول فيه هالصف.", {">Table:string=\"DT_Items\"", ">Row:string=\"Pistol\"", "<ReturnValue:bool@(dataTable.row($in(Table), $in(Row)) != null)"});
  add("UI.CreateWidget", "User Interface", X, "Create Widget", "أنشئ واجهة", "Builds a Widget Blueprint made in the Widget Designer (Window > Widget Designer) on the screen. Its elements keep their names (On Widget Clicked uses them).", "يبني واجهة مصممة في مصمم الواجهات على الشاشة. عناصرها تحتفظ بأسمائها (يستخدمها «عند الضغط على عنصر واجهة»).", {">exec", ">Widget:string=\"WBP_Menu\"", ">Animation:string=\"fade\"", "<then"}, "ui.widget($in(Widget), { show: { anim: $in(Animation) } });\n$exec(then)");
  add("UI.RemoveWidget", "User Interface", X, "Remove Widget", "احذف عنصر واجهة", "Removes a UI element (and what is inside it) by its name.", "يحذف عنصر واجهة (وما بداخله) باسمه.", {">exec", ">Name:string=\"Menu\"", "<then"}, "{ const w = ui.get($in(Name)); if (w) w.remove(); }\n$exec(then)");
  add("UI.Show", "User Interface", X, "Show Widget", "أظهر عنصر واجهة", "Shows a UI element with an animation (fade, slide, pop, none).", "يظهر عنصر واجهة بحركة (fade و slide و pop و none).", {">exec", ">Name:string=\"Menu\"", ">Animation:string=\"fade\"", "<then"}, "{ const w = ui.get($in(Name)); if (w) w.show({ anim: $in(Animation) }); }\n$exec(then)");
  add("UI.Hide", "User Interface", X, "Hide Widget", "أخفِ عنصر واجهة", "Hides a UI element with an animation.", "يخفي عنصر واجهة بحركة.", {">exec", ">Name:string=\"Menu\"", ">Animation:string=\"fade\"", "<then"}, "{ const w = ui.get($in(Name)); if (w) w.hide({ anim: $in(Animation) }); }\n$exec(then)");
  add("UI.SetText", "User Interface", X, "Set Widget Text", "غيّر نص عنصر واجهة", "Changes the text of a text or button element.", "يغيّر نص عنصر نص أو زر.", {">exec", ">Name:string=\"Title\"", ">Text:string=\"\"", "<then"}, "{ const w = ui.get($in(Name)); if (w) w.set({ text: String($in(Text)) }); }\n$exec(then)");
  add("UI.BindText", "User Interface", X, "Bind Widget Text", "اربط نص عنصر واجهة", "Keeps a text element equal to Text while playing; {name} parts are the story's values (Coins: {coins}).", "يخلي نص العنصر مساوي للنص وقت اللعب؛ الأجزاء {name} من قيم القصة (Coins: {coins}).", {">exec", ">Name:string=\"Title\"", ">Text:string=\"Coins: {coins}\"", "<then"}, "ui.bind($in(Name), { text: String($in(Text)) });\n$exec(then)");
  add("UI.GetValue", "User Interface", U, "Get Widget Value", "قيمة عنصر واجهة", "The value of a slider (a number), a text field (its text) or tabs (the chosen one).", "قيمة شريط التمرير (رقم) أو حقل النص (نصه) أو التبويبات (المختار).", {">Name:string=\"Volume\"", "<ReturnValue:string@(() => { const w = ui.get($in(Name)); return w ? String(w.value) : ''; })()"});

  return L;
}
const std::vector<BpNodeDef>& bpLibrary() { static std::vector<BpNodeDef> L = buildLibrary(); return L; }
const BpNodeDef* bpDef(const std::string& type) {
  static std::map<std::string, const BpNodeDef*> m; if (m.empty()) for (auto& d : bpLibrary()) m[d.type] = &d;
  auto it = m.find(type); return it == m.end() ? nullptr : it->second;
}
std::string bpCategoryAr(const std::string& c) {
  static const std::map<std::string, std::string> m = {{"Events", "الأحداث"}, {"Flow Control", "التحكم بالتنفيذ"}, {"Utilities", "أدوات"}, {"Actor", "الممثل"}, {"World", "العالم"},
    {"Player", "اللاعب والكاميرا"}, {"Input", "الإدخال"}, {"Audio", "الصوت"}, {"Animation", "الحركات (الأنيميشن)"}, {"Functions", "الدوال"}, {"AI", "الذكاء الاصطناعي (المشي)"}, {"Save Game", "حفظ اللعبة"}, {"Math", "رياضيات ومنطق"}, {"Vector", "المتجهات"}, {"String", "النصوص"},
    {"Array", "القوائم"}, {"Variables", "المتغيرات"}, {"VFX", "المؤثرات البصرية (الجزيئات)"}, {"Decals", "الآثار على الأسطح"}, {"Material", "المواد"}, {"Cinematics", "المشاهد السينمائية"}, {"Data Tables", "جداول البيانات"}};
  auto it = m.find(c); return it == m.end() ? c : it->second;
}
std::string bpPinEn(const std::string& id) {
  if (id == "exec" || id == "then") return ""; if (id == "ReturnValue") return "Return Value";
  std::string o; for (size_t i = 0; i < id.size(); i++) { char c = id[i]; if (i && ((std::isupper((unsigned char)c) && !std::isupper((unsigned char)id[i - 1])) || (std::isdigit((unsigned char)c) && !std::isdigit((unsigned char)id[i - 1])))) o += ' '; o += c; }
  return o;
}
std::string bpPinAr(const std::string& id) {
  static const std::map<std::string, std::string> m = {
    {"System", "المؤثر"}, {"Rate", "الكمية"}, {"Speed", "السرعة"}, {"Tint", "اللون"}, {"Alpha", "الشفافية"}, {"Kill", "احذفه فوراً"}, {"LifeSpan", "مدة البقاء"}, {"AttachTo", "ألصقه بـ"},
    {"Target", "الهدف"}, {"ReturnValue", "النتيجة"}, {"DeltaSeconds", "زمن الإطار"}, {"OtherActor", "الممثل الثاني"}, {"Key", "الزر"}, {"Condition", "الشرط"},
    {"True", "صح"}, {"False", "خطأ"}, {"Then0", "أولاً"}, {"Then1", "ثانياً"}, {"Then2", "ثالثاً"}, {"Then3", "رابعاً"}, {"FirstIndex", "من"}, {"LastIndex", "إلى"},
    {"LoopBody", "كل مرة"}, {"Index", "الرقم"}, {"Completed", "بعد الانتهاء"}, {"Array", "القائمة"}, {"ArrayElement", "العنصر"}, {"ArrayIndex", "رقمه"}, {"Reset", "إعادة"},
    {"A", "A"}, {"B", "B"}, {"IsA", "هل A؟"}, {"Enter", "دخول"}, {"Open", "افتح"}, {"Close", "اقفل"}, {"Toggle", "اعكس"}, {"Exit", "خروج"}, {"Duration", "المدة (ثواني)"},
    {"Time", "الوقت"}, {"Looping", "يتكرر"}, {"InString", "النص"}, {"Object", "الشيء"}, {"Self", "نفسي"}, {"Name", "الاسم"}, {"Value", "القيمة"}, {"ParameterName", "اسم المعامل"}, {"Default", "الافتراضي"},
    {"NewLocation", "الموقع الجديد"}, {"DeltaLocation", "مقدار الحركة"}, {"NewRotation", "الدوران الجديد"}, {"DeltaRotation", "مقدار الدوران"}, {"NewScale", "الحجم الجديد"},
    {"NewVisibility", "ظاهر"}, {"Color", "اللون"}, {"Text", "النص"}, {"Force", "القوة"}, {"Velocity", "السرعة"}, {"Point", "النقطة"}, {"Tag", "الوسم"}, {"Mesh", "الشكل"},
    {"Location", "الموقع"}, {"Physics", "فيزياء"}, {"Script", "السكربت"}, {"OutActors", "الممثلين"}, {"Seconds", "الثواني"}, {"Id", "المعرّف"}, {"Gravity", "الجاذبية"},
    {"Player", "اللاعب"}, {"Fly", "يطير"}, {"WalkSpeed", "سرعة المشي"}, {"RunSpeed", "سرعة الركض"}, {"X", "X"}, {"Y", "Y"}, {"Z", "Z"}, {"Axis", "المحور"},
    {"Strength", "القوة"}, {"Sound", "الصوت"}, {"Volume", "الارتفاع"}, {"Min", "الأقل"}, {"Max", "الأكثر"}, {"Alpha", "النسبة"}, {"PickA", "اختر A"}, {"InVec", "المتجه"},
    {"Scale", "المضاعف"}, {"V1", "النقطة 1"}, {"V2", "النقطة 2"}, {"In", "المدخل"}, {"Sub", "الجزء"}, {"Output", "القيمة"},
    {"Animation", "الحركة"}, {"Effect", "التأثير"}, {"Pawn", "الممثل"}, {"Destination", "المكان"}, {"Goal", "الهدف"}, {"Speed", "السرعة"}, {"AcceptanceRadius", "مسافة الوصول"},
    {"OnSuccess", "عند النجاح"}, {"OnFail", "عند الفشل"}, {"Success", "نجح"}, {"Amount", "المقدار"}, {"Loop", "تتكرر"}, {"PlayRate", "السرعة"}, {"BlendTime", "زمن الانتقال"}, {"Bone", "العظمة"}};
  if (id == "exec" || id == "then") return ""; auto it = m.find(id); return it == m.end() ? bpPinEn(id) : it->second;
}

/* ------------------------------------------------------------------ graph */
BpNode* Blueprint::node(int id) { for (auto& n : nodes) if (n.id == id) return &n; for (auto& f : funcs) for (auto& n : f.nodes) if (n.id == id) return &n; return nullptr; }
const BpNode* Blueprint::node(int id) const { for (auto& n : nodes) if (n.id == id) return &n; for (auto& f : funcs) for (auto& n : f.nodes) if (n.id == id) return &n; return nullptr; }
const BpFunction* Blueprint::func(const std::string& name) const { for (auto& f : funcs) if (f.name == name) return &f; return nullptr; }
const BpVar* Blueprint::var(const std::string& name) const { for (auto& v : vars) if (v.name == name) return &v; return nullptr; }

std::vector<BpPinDef> bpPins(const Blueprint& bp, const BpNode& n) {
  const BpNodeDef* d = bpDef(n.type); if (!d) return {};
  std::vector<BpPinDef> pins = d->pins;
  if (n.type == "Var.Get" || n.type == "Var.Set") {
    const BpVar* v = bp.var(n.values.value("Var", std::string())); PinType t = v ? v->type : PinType::Any;
    for (auto& p : pins) if (p.type == PinType::Any) { p.type = t; if (v) p.def = v->def; }
  }
  if (n.type == "Function.Entry" || n.type == "Function.Return" || n.type == "Function.Call") {   // the function's own inputs and outputs
    const BpFunction* f = bp.func(n.values.value("Function", std::string())); pins.clear(); if (!f) return pins;
    auto pin = [](const std::string& id, PinType t, bool out) { BpPinDef p; p.id = id; p.type = t; p.out = out;
      p.def = t == PinType::Bool ? json(false) : t == PinType::Number ? json(0) : t == PinType::String ? json("") : t == PinType::Vector ? json::array({0, 0, 0}) : json(); return p; };
    if (n.type == "Function.Entry") { pins.push_back(pin("then", PinType::Exec, true)); for (auto& a : f->inputs) pins.push_back(pin(a.name, a.type, true)); }
    else if (n.type == "Function.Return") { pins.push_back(pin("exec", PinType::Exec, false)); for (auto& a : f->outputs) pins.push_back(pin(a.name, a.type, false)); }
    else {
      if (!f->pure) pins.push_back(pin("exec", PinType::Exec, false));
      for (auto& a : f->inputs) pins.push_back(pin(a.name, a.type, false));
      if (!f->pure) pins.push_back(pin("then", PinType::Exec, true));
      for (size_t k = 0; k < f->outputs.size(); k++) { BpPinDef p = pin(f->outputs[k].name, f->outputs[k].type, true);
        if (f->pure) { std::string args; for (auto& a : f->inputs) args += (args.empty() ? "" : ", ") + std::string("$in(") + a.name + ")"; p.code = "__fn_" + bpSanitize(f->name) + "(" + args + ")[" + std::to_string(k) + "]"; }
        pins.push_back(p); } }
  }
  return pins;
}
const BpPinDef* bpPin(const Blueprint& bp, const BpNode& n, const std::string& pin, std::vector<BpPinDef>* store) {
  *store = bpPins(bp, n); for (auto& p : *store) if (p.id == pin) return &p; return nullptr;
}

json bpToJson(const Blueprint& bp) {
  json nodes = json::array(), links = json::array(), vars = json::array();
  for (auto& n : bp.nodes) { json o = {{"id", n.id}, {"type", n.type}, {"x", std::round(n.x)}, {"y", std::round(n.y)}}; if (!n.values.empty()) o["values"] = n.values; if (n.type == "Comment") { o["w"] = n.w; o["h"] = n.h; } nodes.push_back(o); }
  for (auto& l : bp.links) links.push_back({l.from, l.fromPin, l.to, l.toPin});
  for (auto& v : bp.vars) vars.push_back({{"name", v.name}, {"type", pinTypeId(v.type)}, {"default", v.def}});
  json r = {{"version", 1}, {"nodes", nodes}, {"links", links}, {"vars", vars}, {"nextId", bp.nextId}};
  if (!bp.funcs.empty()) { json fs = json::array();
    for (auto& f : bp.funcs) { Blueprint g; g.nodes = f.nodes; g.links = f.links; json gj = bpToJson(g); json ins = json::array(), outs = json::array();
      for (auto& a : f.inputs) ins.push_back({{"name", a.name}, {"type", pinTypeId(a.type)}}); for (auto& a : f.outputs) outs.push_back({{"name", a.name}, {"type", pinTypeId(a.type)}});
      fs.push_back({{"name", f.name}, {"pure", f.pure}, {"inputs", ins}, {"outputs", outs}, {"nodes", gj["nodes"]}, {"links", gj["links"]}}); }
    r["functions"] = fs; }
  return r;
}
Blueprint bpFromJson(const json& j) {
  Blueprint bp; if (!j.is_object()) return bp;
  if (j.contains("nodes") && j["nodes"].is_array()) for (auto& o : j["nodes"]) {
    if (!o.is_object()) continue; BpNode n; n.id = o.value("id", 0); n.type = o.value("type", std::string()); n.x = o.value("x", 0.f); n.y = o.value("y", 0.f);
    if (o.contains("values") && o["values"].is_object()) n.values = o["values"]; n.w = o.value("w", 360.f); n.h = o.value("h", 200.f);
    if (n.id > 0 && !n.type.empty()) bp.nodes.push_back(n); }
  if (j.contains("links") && j["links"].is_array()) for (auto& o : j["links"]) if (o.is_array() && o.size() == 4) {
    try { BpLink l{o[0].get<int>(), o[1].get<std::string>(), o[2].get<int>(), o[3].get<std::string>()}; bp.links.push_back(l); } catch (...) {} }
  if (j.contains("vars") && j["vars"].is_array()) for (auto& o : j["vars"]) if (o.is_object()) {
    BpVar v; v.name = o.value("name", std::string()); v.type = pinTypeFrom(o.value("type", std::string("number"))); v.def = o.contains("default") ? o["default"] : json(); if (!v.name.empty()) bp.vars.push_back(v); }
  if (j.contains("functions") && j["functions"].is_array()) for (auto& o : j["functions"]) if (o.is_object()) {
    Blueprint g = bpFromJson(json{{"nodes", o.value("nodes", json::array())}, {"links", o.value("links", json::array())}});
    BpFunction f; f.nodes = g.nodes; f.links = g.links; f.name = o.value("name", std::string("NewFunction")); f.pure = o.value("pure", false);
    auto params = [](const json& a, std::vector<BpParam>& out) { if (a.is_array()) for (auto& x : a) if (x.is_object() && x.contains("name")) out.push_back({x.value("name", std::string()), pinTypeFrom(x.value("type", std::string("number")))}); };
    params(o.value("inputs", json()), f.inputs); params(o.value("outputs", json()), f.outputs); bp.funcs.push_back(f); }
  int mx = 0; for (auto& n : bp.nodes) mx = std::max(mx, n.id); for (auto& f : bp.funcs) for (auto& n : f.nodes) mx = std::max(mx, n.id); bp.nextId = std::max(j.value("nextId", 1), mx + 1);
  return bp;
}
Blueprint bpStarter() {
  Blueprint bp; BpNode a; a.id = 1; a.type = "Event.BeginPlay"; a.x = 0; a.y = 0; BpNode b; b.id = 2; b.type = "Event.Tick"; b.x = 0; b.y = 220;
  bp.nodes = {a, b}; bp.nextId = 3; return bp;
}
std::string bpSanitize(const std::string& s) {
  std::string o; for (unsigned char c : s) o += (std::isalnum(c) || c == '_') ? (char)c : '_'; if (o.empty()) o = "_"; return o;
}

/* ------------------------------------------------------------------ the compiler */
// What every compiled Blueprint carries: vectors, timers, Delay / Do Once / Flip Flop state, printing, widget clicks
static const char* BP_RUNTIME = R"JS(const __bp = (() => {
  const D = Math.PI / 180, B = {
  v(x, y, z) { return new Vec3(+x || 0, +y || 0, +z || 0); },
  vec(a) { return a && typeof a === 'object' ? (Array.isArray(a) ? B.v(a[0], a[1], a[2]) : B.v(a.x, a.y, a.z)) : B.v(0, 0, 0); },
  arr(a) { a = B.vec(a); return [a.x, a.y, a.z]; },
  vadd(a, b) { a = B.vec(a); b = B.vec(b); return B.v(a.x + b.x, a.y + b.y, a.z + b.z); },
  vsub(a, b) { a = B.vec(a); b = B.vec(b); return B.v(a.x - b.x, a.y - b.y, a.z - b.z); },
  vmul(a, s) { a = B.vec(a); s = +s || 0; return B.v(a.x * s, a.y * s, a.z * s); },
  vlen(a) { a = B.vec(a); return Math.hypot(a.x, a.y, a.z); },
  vnorm(a) { a = B.vec(a); const l = Math.hypot(a.x, a.y, a.z) || 1; return B.v(a.x / l, a.y / l, a.z / l); },
  dist(a, b) { a = B.vec(a); b = B.vec(b); return Math.hypot(a.x - b.x, a.y - b.y, a.z - b.z); },
  valid(a) { return !!a && (a.isPlayer || a.alive !== false); },
  moves: [],
  moveTo(a, goal, speed, acc, ok, fail) { if (!a || !a.moveTo) { B.timers.push({ t: 0, f: fail }); return; }
    B.moves = B.moves.filter(m => m.a !== a);   // a new walk replaces the one before
    const g = goal && (goal.isPlayer || goal.id) ? goal : B.vec(goal);
    if (!a.moveTo(g, { speed, acceptance: acc })) { B.timers.push({ t: 0, f: fail }); return; }
    B.moves.push({ a, ok, fail }); },
  fx(name, v) { const k = { 'vignette': 'vignette', 'film grain': 'grain', 'grain': 'grain', 'chromatic aberration': 'chromatic', 'chromatic': 'chromatic', 'vhs': 'vhs', 'scanlines': 'scanlines',
      'saturation': 'saturation', 'contrast': 'contrast', 'bloom': 'bloom', 'temperature': 'temperature', 'auto exposure': 'autoExposure', 'exposure compensation': 'exposureCompensation',
      'depth of field': 'depthOfField', 'focus distance': 'focusDistance', 'focus range': 'focusRange', 'motion blur': 'motionBlur', 'sun shafts': 'sunShafts', 'god rays': 'sunShafts',
      'lens flare': 'lensFlare', 'sharpen': 'sharpen', 'lut amount': 'lutAmount' }[String(name).trim().toLowerCase()];
    if (!k) { log('Set Camera Effect: no effect called "' + name + '" (Vignette, Film Grain, Chromatic Aberration, VHS, Scanlines, Saturation, Contrast, Bloom, Temperature, Auto Exposure, Exposure Compensation, Depth of Field, Focus Distance, Focus Range, Motion Blur, Sun Shafts, Lens Flare, Sharpen, LUT Amount)'); return; }
    world.setPostProcess({ [k]: +v }); },
  lastHit: null,
  pt(v) { v = B.vec(v); return (v.x || v.y || v.z) ? v : null; },
  joint(id) { return id ? { setMotor(s, f) { __n.gp('jointSet', String(id), JSON.stringify({ motorSpeed: +s || 0, motorForce: +f || 0 })); },
    setTarget(v, f) { __n.gp('jointSet', String(id), JSON.stringify({ target: +v || 0, motorForce: +f || 0 })); }, remove() { __n.gp('jointSet', String(id), JSON.stringify({ remove: true })); } } : { setMotor() {}, setTarget() {}, remove() {} }; },
  grab(id) { return id ? { moveTo(p) { __n.gp('grabMove', String(id), JSON.stringify({ target: B.arr(p) })); }, release(v) { const a = B.arr(v); __n.gp('release', String(id), JSON.stringify({ velocity: (a[0] || a[1] || a[2]) ? a : null })); } } : { moveTo() {}, release() {} }; },
  bone(a, n) { const b = a && a.bone ? a.bone(String(n)) : null; return b ? B.v(b.position.x, b.position.y, b.position.z) : B.pos(a); },
  pos(a) { if (!a) return B.v(0, 0, 0); if (a.isPlayer) return a.position; return a.worldPosition ? a.worldPosition : B.vec(a); },
  setPos(a, v) { v = B.vec(v); if (a.isPlayer) a.teleport(v.x, v.y, v.z); else if (a.position) a.position.set(v.x, v.y, v.z); },
  rot(a) { if (!a || !a.rotation) return B.v(0, 0, 0); const r = a.rotation; return B.v(r.x / D, r.y / D, r.z / D); },
  setRot(a, v) { v = B.vec(v); if (a.rotation) a.rotation.set(v.x * D, v.y * D, v.z * D); },
  scl(a) { return a && a.scale ? B.vec(a.scale) : B.v(1, 1, 1); },
  vel(a) { return a && a.velocity ? B.vec(a.velocity) : B.v(0, 0, 0); },
  name(a) { return a ? String(a.name || '') : ''; },
  hasTag(a, t) { return !!a && Array.isArray(a.tags) && a.tags.includes(String(t)); },
  div(a, b) { return b ? a / b : 0; }, mod(a, b) { return b ? ((a % b) + b) % b : 0; },
  randInt(a, b) { a = Math.round(a); b = Math.round(b); if (b < a) [a, b] = [b, a]; return a + Math.floor(Math.random() * (b - a + 1)); },
  eq(a, b) { if (a && b && typeof a === 'object' && typeof b === 'object') { if (a.id !== undefined || b.id !== undefined || a.isPlayer || b.isPlayer) return a === b || (a.id !== undefined && a.id === b.id);
      if ('x' in a && 'x' in b) return a.x === b.x && a.y === b.y && a.z === b.z; } return a === b; },
  str(x) { if (x === null || x === undefined) return ''; if (typeof x === 'number') return String(Math.round(x * 1000) / 1000); if (typeof x === 'boolean') return x ? 'true' : 'false';
    if (typeof x === 'object') { if (x.isPlayer) return 'Player'; if (x.name !== undefined && x.id !== undefined) return String(x.name);
      if ('x' in x && 'y' in x && 'z' in x) return 'X=' + B.str(x.x) + ' Y=' + B.str(x.y) + ' Z=' + B.str(x.z);
      if (Array.isArray(x)) return x.map(B.str).join(', '); try { return JSON.stringify(x); } catch (e) { return String(x); } }
    return String(x); },
  global(k, d) { const v = world.vars[k]; return v === undefined ? d : v; },
  spawn(mesh, at, color, physics, script, name) { const o = { position: B.arr(at), color: String(color || '#ffffff'), physics: !!physics }; if (script) o.script = String(script); if (name) o.name = String(name); return world.spawn(String(mesh || 'Cube'), o); },
  once: {}, flip: {}, gate: {}, pend: {}, timers: [], uis: [], pn: 0,
  delay(id, s, f) { if (B.pend[id]) return; B.pend[id] = 1; B.timers.push({ t: Math.max(0, +s || 0), f: () => { delete B.pend[id]; f(); } }); },
  timer(name, s, loop, f) { B.clear(name); s = Math.max(0.001, +s || 0); B.timers.push({ name, t: s, every: loop ? s : 0, f }); },
  clear(name) { B.timers = B.timers.filter(t => t.name !== name); },
  print(t, s) { t = B.str(t); log(t); const id = '__bp' + (B.pn++ % 6); world.hud(id, t); B.timers.push({ t: Math.max(0.1, +s || 2), f: () => world.hud(id, '') }); },
  uiOn(id, ev, f) { B.uis.push({ id, ev, f, done: false }); },
  tick(dt) { if (B.moves.length) { const done = B.moves.filter(m => !m.a.isMoving); B.moves = B.moves.filter(m => m.a.isMoving); for (const m of done) (m.a.moveResult === 'success' ? m.ok : m.fail)(); }
    const due = []; for (const t of B.timers) { t.t -= dt; if (t.t <= 0) due.push(t); }
    for (const t of due) { if (t.every) t.t += t.every; else { const i = B.timers.indexOf(t); if (i >= 0) B.timers.splice(i, 1); } t.f(); }
    if (B.uis.length && typeof ui !== 'undefined') for (const u of B.uis) if (!u.done) { const w = ui.get(u.id); if (w) { w.on(u.ev, u.f); u.done = true; } } } };
  return B; })();
)JS";

namespace {
struct Gen {
  const Blueprint& bp; std::vector<BpMessage>& msgs;
  std::map<int, const BpNode*> byId;
  std::map<std::pair<int, std::string>, std::pair<int, std::string>> inLink;              // an input ← its wire
  std::map<std::pair<int, std::string>, std::vector<std::pair<int, std::string>>> outLinks; // an output → its wires
  std::map<std::pair<int, std::string>, int> execIns;                                     // how many wires come into an exec input
  std::set<std::string> fnNeeded, fnDone; std::map<std::string, std::string> fnBody;       // exec entries made into functions
  std::set<std::string> topVars; std::set<int> reached; std::vector<std::pair<int, std::string>> stack; std::set<int> pureStack;
  std::set<std::string> customEvents;
  bool failed = false, quiet = false;
  std::map<int, std::vector<std::pair<std::string, std::string>>>* pinsOut = nullptr;   // the debugger: each node's pins as expressions
  Gen(const Blueprint& b, std::vector<BpMessage>& m) : bp(b), msgs(m) {}

  void err(int node, const std::string& en, const std::string& ar, bool error = true) { if (quiet) return; msgs.push_back({node, en, ar, error}); if (error) failed = true; }
  const BpNode* N(int id) { auto it = byId.find(id); return it == byId.end() ? nullptr : it->second; }
  std::vector<BpPinDef> pinsOf(const BpNode& n) { return bpPins(bp, n); }
  const BpPinDef* pinOf(const BpNode& n, const std::string& id, std::vector<BpPinDef>& store) { store = pinsOf(n); for (auto& p : store) if (p.id == id) return &p; return nullptr; }
  std::string outVar(int id, const std::string& pin) { std::string v = "__n" + std::to_string(id) + "_" + bpSanitize(pin); topVars.insert(v); return v; }

  std::string literal(const BpPinDef& p, const json& v) {
    switch (p.type) {
      case PinType::Bool: return (v.is_boolean() ? v.get<bool>() : v.is_number() ? v.get<double>() != 0 : v.is_string() ? (v.get<std::string>() == "true") : false) ? "true" : "false";
      case PinType::Number: { double d = 0; if (v.is_number()) d = v.get<double>(); else if (v.is_string()) { try { d = std::stod(v.get<std::string>()); } catch (...) {} } else if (v.is_boolean()) d = v.get<bool>();
        if (!std::isfinite(d)) d = 0; std::ostringstream o; o.precision(10); o << d; return o.str(); }
      case PinType::String: return json(v.is_string() ? v.get<std::string>() : v.is_null() ? std::string() : v.dump()).dump();
      case PinType::Vector: { double a[3] = {0, 0, 0}; if (v.is_array()) for (size_t i = 0; i < 3 && i < v.size(); i++) if (v[i].is_number()) a[i] = v[i].get<double>();
        std::ostringstream o; o.precision(10); o << "__bp.v(" << a[0] << ", " << a[1] << ", " << a[2] << ")"; return o.str(); }
      case PinType::Actor: return v.is_string() && v.get<std::string>() == "self" ? "self" : v.is_string() && v.get<std::string>() == "player" ? "world.player" : "null";
      case PinType::Array: return "[]";
      default: if (v.is_null()) return "null"; if (v.is_number() || v.is_boolean()) return v.dump(); if (v.is_string()) return json(v.get<std::string>()).dump(); return v.dump();
    }
  }
  // the value an input gets: its wire (a pure node's expression, or another node's output variable) or the value typed on the node
  std::string in(const BpNode& n, const std::string& pin) {
    std::vector<BpPinDef> st; const BpPinDef* p = pinOf(n, pin, st); if (!p) { err(n.id, "Unknown pin " + pin, "منفذ غير معروف " + pin); return "null"; }
    auto it = inLink.find({n.id, pin});
    if (it == inLink.end()) return literal(*p, n.values.contains(pin) ? n.values[pin] : p->def);
    const BpNode* src = N(it->second.first); if (!src) return literal(*p, p->def);
    std::vector<BpPinDef> st2; const BpPinDef* sp = pinOf(*src, it->second.second, st2); if (!sp) { err(n.id, "A wire comes from a pin that is gone", "فيه سلك جاي من منفذ مو موجود"); return "null"; }
    std::string e = out(*src, *sp);
    if (p->type == PinType::String && sp->type != PinType::String) e = "__bp.str(" + e + ")";
    else if (p->type == PinType::Vector && sp->type != PinType::Vector) e = "__bp.vec(" + e + ")";
    else if (p->type == PinType::Number && sp->type == PinType::Any) e = "(+(" + e + ") || 0)";
    return e;
  }
  // an output's value: an expression (pure outputs) or the variable the node wrote when it ran
  std::string out(const BpNode& n, const BpPinDef& p) {
    if (!p.code.empty()) {
      if (pureStack.count(n.id)) { err(n.id, "These nodes feed each other in a circle", "هذي العقد توصل لبعض في دائرة"); return "null"; }
      pureStack.insert(n.id); std::string e = expand(n, p.code, 0); pureStack.erase(n.id); reached.insert(n.id); return "(" + e + ")";
    }
    return outVar(n.id, p.id);
  }
  std::string field(const BpNode& n, const std::string& f) { const BpNodeDef* d = bpDef(n.type); std::string def; if (d) for (auto& x : d->fields) if (x.id == f) def = x.def;
    auto it = n.values.find(f); return it != n.values.end() && it->is_string() ? it->get<std::string>() : def; }
  std::string indent(const std::string& s, int lv) { if (s.empty()) return s; std::string pad(lv * 2, ' '), o; std::istringstream is(s); std::string ln; bool first = true;
    while (std::getline(is, ln)) { if (ln.empty()) continue; if (!first) o += "\n"; o += pad + ln; first = false; } return o; }

  // a template → code
  std::string expand(const BpNode& n, const std::string& t, int lv) {
    std::string o; size_t i = 0;
    while (i < t.size()) {
      if (t[i] == '$') {
        auto arg = [&](size_t s) -> std::pair<std::string, size_t> { size_t e = t.find(')', s); return {t.substr(s, e - s), e + 1}; };
        if (t.compare(i, 4, "$in(") == 0) { auto a = arg(i + 4); o += in(n, a.first); i = a.second; continue; }
        if (t.compare(i, 5, "$out(") == 0) { auto a = arg(i + 5); o += outVar(n.id, a.first); i = a.second; continue; }
        if (t.compare(i, 6, "$exec(") == 0) { auto a = arg(i + 6); o += execOut(n, a.first, lv); i = a.second; continue; }
        if (t.compare(i, 3, "$f(") == 0) { auto a = arg(i + 3); o += bpSanitize(field(n, a.first)); i = a.second; continue; }
        if (t.compare(i, 3, "$s(") == 0) { auto a = arg(i + 3); o += json(field(n, a.first)).dump(); i = a.second; continue; }
        if (t.compare(i, 3, "$id") == 0) { o += std::to_string(n.id); i += 3; continue; }
      }
      o += t[i++];
    }
    return o;
  }
  // what runs after an exec output: the next node's code, inline, or a call when it is reached from several places or in a loop
  std::string execOut(const BpNode& n, const std::string& pin, int lv) {
    auto it = outLinks.find({n.id, pin}); if (it == outLinks.end() || it->second.empty()) return "";
    std::string o;
    for (auto& [to, toPin] : it->second) {
      const BpNode* t = N(to); if (!t) continue;
      std::string fn = "__x" + std::to_string(to) + "_" + bpSanitize(toPin);
      bool onStack = std::find(stack.begin(), stack.end(), std::make_pair(to, toPin)) != stack.end();
      if (onStack || execIns[{to, toPin}] > 1) { fnNeeded.insert(fn); o += (o.empty() ? "" : "\n") + fn + "();"; }
      else o += (o.empty() ? "" : "\n") + execIn(*t, toPin, lv);
    }
    return o;
  }
  std::string execIn(const BpNode& n, const std::string& pin, int lv) {
    const BpNodeDef* d = bpDef(n.type); if (!d) return "";
    std::vector<BpPinDef> st; const BpPinDef* p = pinOf(n, pin, st); if (!p || p->type != PinType::Exec || p->out) { err(n.id, "A wire goes into a pin that is gone", "فيه سلك داخل لمنفذ مو موجود"); return ""; }
    std::string t = p->code.empty() ? d->code : p->code;
    if (n.type == "Function.Call" || n.type == "Function.Return") {   // made from the function's inputs and outputs
      const BpFunction* f = bp.func(n.values.value("Function", std::string())); if (!f) return "";
      std::string args; for (auto& a : f->inputs) args += (args.empty() ? "" : ", ") + std::string("$in(") + a.name + ")";
      if (n.type == "Function.Return") { std::string outs; for (auto& a : f->outputs) outs += (outs.empty() ? "" : ", ") + std::string("$in(") + a.name + ")"; t = "return [" + outs + "];"; }
      else { t = "{ const __r = __fn_" + bpSanitize(f->name) + "(" + args + ");"; for (size_t k = 0; k < f->outputs.size(); k++) t += " $out(" + f->outputs[k].name + ") = __r[" + std::to_string(k) + "];"; t += " }\n$exec(then)"; } }
    reached.insert(n.id); stack.push_back({n.id, pin});
    if (pinsOut && !pinsOut->count(n.id)) { auto& v = (*pinsOut)[n.id]; quiet = true;   // what the debugger shows when it stops on this node
      for (auto& q : pinsOf(n)) { if (q.type == PinType::Exec) continue; if (!q.out) v.push_back({bpPinEn(q.id), in(n, q.id)}); else if (q.code.empty()) v.push_back({bpPinEn(q.id) + " (last)", outVar(n.id, q.id)}); }
      quiet = false; }
    std::string body = "/*@bp:" + std::to_string(n.id) + "*/ " + expand(n, t, lv);   // where the debugger can stop (a comment in shipped games)
    stack.pop_back();
    return body;
  }
};

// reformat: a brace opens a level, a closing one ends it (the templates are written flat)
std::string pretty(const std::string& code, int base) {
  std::istringstream is(code); std::string ln, o; int lv = base;
  while (std::getline(is, ln)) {
    size_t a = ln.find_first_not_of(" \t"); if (a == std::string::npos) continue; ln = ln.substr(a);
    int open = 0, close = 0; bool str = false; char q = 0;
    for (char c : ln) { if (str) { if (c == q) str = false; continue; } if (c == '\'' || c == '"' || c == '`') { str = true; q = c; } else if (c == '{' || c == '(' || c == '[') open++; else if (c == '}' || c == ')' || c == ']') close++; }
    int lead = 0; for (char c : ln) { if (c == '}' || c == ')' || c == ']') lead++; else break; }
    int net = std::max(-1, std::min(1, open - close));   // "fn(() => {" is one level, "});" closes it
    int here = std::max(0, lv - std::min(lead, 1)); o += std::string(here * 2, ' ') + ln + "\n"; lv = std::max(base, lv + net);
  }
  return o;
}
}

std::string bpCompile(const Blueprint& bp, const std::string& name, std::vector<BpMessage>& msgs, std::map<int, std::vector<std::pair<std::string, std::string>>>* pins) {
  msgs.clear(); Gen g(bp, msgs); g.pinsOut = pins;
  std::vector<const BpNode*> all; std::vector<const BpLink*> allLinks;   // the Event Graph and every function's graph
  for (auto& n : bp.nodes) all.push_back(&n); for (auto& l : bp.links) allLinks.push_back(&l);
  for (auto& f : bp.funcs) { for (auto& n : f.nodes) all.push_back(&n); for (auto& l : f.links) allLinks.push_back(&l); }
  for (const BpNode* np : all) { const BpNode& n = *np;
    g.byId[n.id] = &n;
    if (!bpDef(n.type)) g.err(n.id, "Unknown node \"" + n.type + "\" (made by a newer engine?)", "عقدة غير معروفة \"" + n.type + "\" (يمكن من نسخة أحدث من المحرك؟)");
  }
  for (const BpLink* lp : allLinks) { const BpLink& l = *lp;
    const BpNode* a = g.N(l.from); const BpNode* b = g.N(l.to); if (!a || !b) continue;
    std::vector<BpPinDef> s1, s2; const BpPinDef* pa = g.pinOf(*a, l.fromPin, s1); const BpPinDef* pb = g.pinOf(*b, l.toPin, s2);
    if (!pa || !pb || !pa->out || pb->out) { g.err(b->id, "A wire is connected to a pin that is gone", "فيه سلك موصّل بمنفذ مو موجود"); continue; }
    if (!pinCanLink(pa->type, pb->type)) { g.err(b->id, std::string("Wrong wire: ") + pinTypeEn(pa->type) + " can't go into " + pinTypeEn(pb->type), std::string("سلك غلط: ") + pinTypeAr(pa->type) + " ما يدخل في " + pinTypeAr(pb->type)); continue; }
    if (pb->type != PinType::Exec) { if (g.inLink.count({l.to, l.toPin})) { g.err(b->id, "Two wires go into one input", "سلكين داخلين في مدخل واحد"); continue; } g.inLink[{l.to, l.toPin}] = {l.from, l.fromPin}; }
    else g.execIns[{l.to, l.toPin}]++;
    g.outLinks[{l.from, l.fromPin}].push_back({l.to, l.toPin});
  }
  for (auto& [k, v] : g.outLinks) { std::sort(v.begin(), v.end(), [&](auto& a, auto& b) { const BpNode* x = g.N(a.first); const BpNode* y = g.N(b.first); return x && y ? x->y < y->y : a < b; }); }
  for (const BpNode* np : all) { const BpNode& n = *np; if (n.type == "Var.Get" || n.type == "Var.Set") {
    std::string v = n.values.value("Var", std::string()); if (!bp.var(v)) g.err(n.id, "The variable \"" + v + "\" doesn't exist", "المتغير \"" + v + "\" مو موجود"); }
    if ((n.type == "Function.Call" || n.type == "Function.Entry" || n.type == "Function.Return") && !bp.func(n.values.value("Function", std::string())))
      g.err(n.id, "There is no function called " + n.values.value("Function", std::string()), "ما فيه دالة اسمها " + n.values.value("Function", std::string())); }
  { std::set<std::string> fnames; for (auto& f : bp.funcs) { std::string nm = bpSanitize(f.name);
      if (fnames.count(nm)) g.err(0, "Two functions are called " + nm, "فيه دالتين بنفس الاسم " + nm); fnames.insert(nm);
      std::set<std::string> pn; for (auto* list : {&f.inputs, &f.outputs}) for (auto& a : *list) { if (a.name.empty() || pn.count(a.name)) g.err(0, "Function " + nm + ": two of its inputs / outputs have the same name (" + a.name + ")", "الدالة " + nm + ": فيه مدخلين أو مخرجين بنفس الاسم (" + a.name + ")"); pn.insert(a.name); } } }
  for (auto& n : bp.nodes) if (n.type == "Event.Custom") {
    std::string nm = bpSanitize(g.field(n, "Name")); if (g.customEvents.count(nm)) g.err(n.id, "Two custom events are called " + nm, "فيه حدثين مخصصين بنفس الاسم " + nm); g.customEvents.insert(nm); }
  for (const BpNode* np : all) if (const BpNode& n = *np; n.type == "Flow.CallEvent" || n.type == "Flow.SetTimer" || n.type == "Flow.ClearTimer") {
    std::string nm = bpSanitize(g.field(n, "Event")); if (!g.customEvents.count(nm)) g.err(n.id, "There is no custom event called " + nm, "ما فيه حدث مخصص اسمه " + nm); }

  // the events → the engine's functions
  std::map<std::string, std::vector<const BpNode*>> ev;
  for (auto& n : bp.nodes) if (const BpNodeDef* d = bpDef(n.type)) if (d->kind == BpNodeDef::Event) ev[n.type].push_back(&n);
  for (const char* one : {"Event.BeginPlay", "Event.Tick", "Event.ActorBeginOverlap", "Event.Hit", "Event.EndPlay", "Event.AnyKey", "Event.AnimationEnd", "Event.MoveFinished",
                          "Event.AnyDamage", "Event.PlayerDamage", "Event.PlayerDeath", "Event.JointBreak", "Event.VehicleEnter", "Event.VehicleExit"})
    if (ev[one].size() > 1) for (size_t i = 1; i < ev[one].size(); i++) g.err(ev[one][i]->id, std::string("Only one ") + bpDef(one)->en + " can be in a Blueprint", std::string("ما يصير أكثر من ") + bpDef(one)->ar + " في البلوبرنت");
  auto body = [&](const BpNode* n) { return "/*@bp:" + std::to_string(n->id) + "*/ " + g.execOut(*n, "then", 1); };
  auto setOut = [&](const BpNode* n, const std::string& pin, const std::string& value) { return g.outVar(n->id, pin) + " = " + value + ";\n"; };
  std::string fns;
  auto fn = [&](const std::string& head, const std::string& pre, const std::string& b) { fns += head + " {\n" + pre + b + "\n}\n"; };
  { std::string b; for (auto* n : ev["Event.BeginPlay"]) b += body(n); fn("function onStart()", "", b); }
  { std::string b, pre = "__bp.tick(dt);\n"; for (auto* n : ev["Event.Tick"]) { pre += setOut(n, "DeltaSeconds", "dt"); b += body(n); } fn("function onUpdate(dt)", pre, b); }
  if (!ev["Event.ActorBeginOverlap"].empty()) { std::string b, pre; for (auto* n : ev["Event.ActorBeginOverlap"]) { pre += setOut(n, "OtherActor", "other"); b += body(n); } fn("function onOverlap(other)", pre, b); }
  if (!ev["Event.Hit"].empty()) { std::string b, pre; for (auto* n : ev["Event.Hit"]) { pre += setOut(n, "OtherActor", "other"); b += body(n); } fn("function onHit(other)", pre, b); }
  if (!ev["Event.KeyPressed"].empty() || !ev["Event.AnyKey"].empty()) {
    std::string b, pre;
    for (auto* n : ev["Event.AnyKey"]) { pre += setOut(n, "Key", "code"); b += body(n) + "\n"; }
    for (auto* n : ev["Event.KeyPressed"]) b += "if (code === " + json(g.field(*n, "Key")).dump() + ") {\n" + body(n) + "\n}\n";
    fn("function onKey(code)", pre, b);
  }
  if (!ev["Event.EndPlay"].empty()) { std::string b; for (auto* n : ev["Event.EndPlay"]) b += body(n); fn("function onStop()", "", b); }
  if (!ev["Event.MoveFinished"].empty()) { std::string b, pre; for (auto* n : ev["Event.MoveFinished"]) { pre += setOut(n, "Success", "ok"); b += body(n); } fn("function onMoveFinished(ok)", pre, b); }
  if (!ev["Event.AnimationEnd"].empty()) { std::string b, pre; for (auto* n : ev["Event.AnimationEnd"]) { pre += setOut(n, "Animation", "name"); b += body(n); } fn("function onAnimationEnd(name)", pre, b); }
  if (!ev["Event.AnyDamage"].empty()) { std::string b, pre; for (auto* n : ev["Event.AnyDamage"]) { pre += setOut(n, "Damage", "amount") + setOut(n, "DamageType", "String(info.type || '')") + setOut(n, "Instigator", "info.from") + setOut(n, "HitLocation", "info.point || __bp.pos(self)"); b += body(n); } fn("function onDamage(amount, info)", pre, b); }
  if (!ev["Event.PlayerDamage"].empty()) { std::string b, pre; for (auto* n : ev["Event.PlayerDamage"]) { pre += setOut(n, "Damage", "amount") + setOut(n, "DamageType", "String(info.type || '')") + setOut(n, "Instigator", "info.from"); b += body(n); } fn("function onPlayerDamage(amount, info)", pre, b); }
  if (!ev["Event.PlayerDeath"].empty()) { std::string b; for (auto* n : ev["Event.PlayerDeath"]) b += body(n); fn("function onPlayerDeath()", "", b); }
  if (!ev["Event.JointBreak"].empty()) { std::string b, pre; for (auto* n : ev["Event.JointBreak"]) { pre += setOut(n, "Joint", "j"); b += body(n); } fn("function onJointBreak(j)", pre, b); }
  if (!ev["Event.VehicleEnter"].empty()) { std::string b, pre; for (auto* n : ev["Event.VehicleEnter"]) { pre += setOut(n, "Vehicle", "v"); b += body(n); } fn("function onVehicleEnter(v)", pre, b); }
  if (!ev["Event.VehicleExit"].empty()) { std::string b, pre; for (auto* n : ev["Event.VehicleExit"]) { pre += setOut(n, "Vehicle", "v"); b += body(n); } fn("function onVehicleExit(v)", pre, b); }
  for (auto* n : ev["Event.Custom"]) fn("function __ce_" + bpSanitize(g.field(*n, "Name")) + "()", "", body(n));
  // the functions: __fn_Name(inputs) → [outputs]
  for (auto& f : bp.funcs) {
    const BpNode* entry = nullptr; int entries = 0; for (auto& n : f.nodes) if (n.type == "Function.Entry") { entries++; if (!entry) entry = &n; }
    if (!entry) { g.err(0, "Function " + f.name + " has no Function Entry node", "الدالة " + f.name + " ما فيها عقدة بداية"); continue; }
    if (entries > 1) g.err(entry->id, "A function has only one Function Entry", "الدالة لها بداية وحدة بس");
    std::string params, pre, defaults; for (size_t k = 0; k < f.inputs.size(); k++) { params += (k ? ", " : "") + std::string("__a") + std::to_string(k); pre += setOut(entry, f.inputs[k].name, "__a" + std::to_string(k)); }
    for (auto& o : f.outputs) { BpPinDef p; p.type = o.type; p.def = o.type == PinType::Bool ? json(false) : o.type == PinType::Number ? json(0) : o.type == PinType::String ? json("") : o.type == PinType::Vector ? json::array({0, 0, 0}) : json(); defaults += (defaults.empty() ? "" : ", ") + g.literal(p, p.def); }
    g.reached.insert(entry->id); fn("function __fn_" + bpSanitize(f.name) + "(" + params + ")", pre, g.execOut(*entry, "then", 1) + "\nreturn [" + defaults + "];");
  }
  std::string uiBinds;
  for (auto* n : ev["Event.SequenceEvent"]) uiBinds += "sequence.on(" + json(g.field(*n, "Name")).dump() + ", (__seq) => {\n" + setOut(n, "Sequence", "String(__seq)") + body(n) + "\n});\n";
  for (auto* n : ev["Event.DialogueEvent"]) uiBinds += "dialogue.on(" + json(g.field(*n, "Name")).dump() + ", (__dn) => {\n" + setOut(n, "Dialogue", "String(__dn)") + body(n) + "\n});\n";
  for (auto* n : ev["Event.QuestComplete"]) uiBinds += "quest.onComplete(" + json(g.field(*n, "Name")).dump() + ", () => {\n" + body(n) + "\n});\n";
  for (auto* n : ev["Event.AIEvent"]) uiBinds += "ai.on(" + json(g.field(*n, "Name")).dump() + ", (__who) => {\n" + setOut(n, "Actor", "__who") + body(n) + "\n});\n";
  for (auto* n : ev["Event.WidgetClicked"]) uiBinds += "__bp.uiOn(" + json(g.field(*n, "Widget")).dump() + ", 'click', () => {\n" + body(n) + "\n});\n";
  // exec entries reached from several places (or loops), as functions
  while (true) {
    std::string next; for (auto& f : g.fnNeeded) if (!g.fnDone.count(f)) { next = f; break; } if (next.empty()) break;
    g.fnDone.insert(next);
    size_t us = next.find('_', 3); int id = std::stoi(next.substr(3, us - 3)); std::string pin = next.substr(us + 1);
    const BpNode* n = g.N(id); std::string b; if (n) { g.stack.clear(); b = g.execIn(*n, pin, 1); }
    fn("function " + next + "()", "", b);
  }
  // warnings: nodes that never run, events with nothing on them
  for (const BpNode* np : all) { const BpNode& n = *np;
    const BpNodeDef* d = bpDef(n.type); if (!d || d->kind == BpNodeDef::Comment) continue;
    bool pureCall = n.type == "Function.Call" && bp.func(n.values.value("Function", std::string())) && bp.func(n.values.value("Function", std::string()))->pure;
    if (pureCall) { bool used = false; for (const BpLink* l : allLinks) if (l->from == n.id) used = true; if (!used && !g.reached.count(n.id)) g.err(n.id, "This node's result isn't used", "نتيجة هذي العقدة ما تستخدمت", false); continue; }
    if (d->kind == BpNodeDef::Exec && !g.reached.count(n.id)) g.err(n.id, "This node never runs: wire its white input (exec) from an event", "هذي العقدة ما راح تشتغل: وصّل مدخلها الأبيض (التنفيذ) من حدث", false);
    if (d->kind == BpNodeDef::Pure && !g.reached.count(n.id)) {
      bool used = false; for (const BpLink* l : allLinks) if (l->from == n.id) used = true;
      if (!used) g.err(n.id, "This node's result isn't used", "نتيجة هذي العقدة ما تستخدمت", false);
    }
  }
  std::string vars;
  for (auto& v : bp.vars) { BpPinDef p; p.type = v.type; vars += "let v_" + bpSanitize(v.name) + " = " + g.literal(p, v.def) + ";\n"; }
  std::string tops; if (!g.topVars.empty()) { tops = "let "; bool first = true; for (auto& v : g.topVars) { tops += (first ? "" : ", ") + v; first = false; } tops += ";\n"; }
  return "// Blueprint " + name + " - made by the Blueprint editor from its nodes (changes here are replaced when it compiles)\n" + BP_RUNTIME +
         vars + tops + pretty(uiBinds + fns, 0);
}
}
