// Material graphs (matgraph.h): the node library (English + Arabic) and the compiler to GLSL.
#include "matgraph.h"
#include <functional>
#include <set>
#include <cmath>
#include <sstream>
#include <algorithm>
#include <cctype>

namespace pge {
using json = nlohmann::json;

const int MG_TEX_UNITS[MG_MAX_TEX] = {1, 2, 3, 4, 5, 6, 9, 10, 11, 12};   // the units plain materials' pictures and landscape layers use (a graph material uses neither)

// ---- the compiler's helpers, given to every node's code
struct MgVal { std::string e; int n = 1; };
struct MgGen {
  const MatGraph& g; const MgNode* node = nullptr; MgCompiled& out;
  std::map<std::pair<int, std::string>, MgVal> vals;   // outputs worked out so far
  std::string body; int tmp = 0; std::set<int> visiting, done;
  std::map<std::string, int> kslots; std::map<std::string, int> texIdx;
  std::function<bool(int)> need;   // works out a node (and what it needs) first
  explicit MgGen(const MatGraph& gr, MgCompiled& o) : g(gr), out(o) {}
  static std::string T(int n) { return n <= 1 ? "float" : "vec" + std::to_string(n); }
  static std::string lit(float v) { std::ostringstream s; s.precision(9); s << v; std::string t = s.str(); if (t.find_first_of(".e") == std::string::npos) t += ".0"; return t; }
  std::string cast(const MgVal& v, int n) const {
    if (v.n == n) return v.e; if (v.n == 1) return T(n) + "(" + v.e + ")";
    static const char* sw[] = {"", ".x", ".xy", ".xyz"}; if (v.n > n) return "(" + v.e + ")" + sw[n];
    std::string s = T(n) + "(" + v.e; for (int i = v.n; i < n; i++) s += i == 3 && n == 4 && v.n == 3 ? ", 1.0" : ", 0.0"; return s + ")"; }
  MgVal tmpv(int n, const std::string& e) { std::string nm = "t" + std::to_string(tmp++); body += "  " + T(n) + " " + nm + " = " + e + ";\n"; return {nm, n}; }
  // a number of the node (a field or a value typed on a pin) as a uniform slot
  std::string k(const std::string& key, const json& v, int n, bool color = false) {
    std::string id = std::to_string(node->id) + ":" + key; int slot;
    auto it = kslots.find(id); if (it != kslots.end()) slot = it->second; else { slot = (int)out.k.size(); kslots[id] = slot; out.k.push_back(glm::vec4(0)); }
    glm::vec4 x(0); if (v.is_number()) x.x = v.get<float>(); else if (v.is_array()) for (int i = 0; i < 4 && i < (int)v.size(); i++) if (v[i].is_number()) x[i] = v[i].get<float>();
    if (n == 1 && v.is_array() && !v.empty() && v[0].is_number()) x.x = v[0].get<float>();
    if (color) for (int i = 0; i < 3; i++) x[i] = x[i] <= 0.04045f ? x[i] / 12.92f : std::pow((x[i] + 0.055f) / 1.055f, 2.4f);   // picked colours are screen colours: the shader works in linear light
    out.k[slot] = x; static const char* sw[] = {".x", ".x", ".xy", ".xyz", ""}; return "uMgK[" + std::to_string(slot) + "]" + sw[std::clamp(n, 1, 4)]; }
  const MgPinDef* pinDef(const std::string& id) const { const MgNodeDef* d = mgDef(node->type); if (d) for (auto& p : d->pins) if (p.id == id) return &p; return nullptr; }
  bool linked(const std::string& pin) const { for (auto& l : g.links) if (l.to == node->id && l.toPin == pin) return true; return false; }
  MgVal in(const std::string& pin) {
    int wires = 0; for (auto& l : g.links) wires += l.to == node->id && l.toPin == pin; if (wires > 1) err("two wires into " + mgPinEn(pin) + ": one input takes one wire", "سلكين داخلين في " + pin + ": المدخل ياخذ سلك واحد بس");
    for (auto& l : g.links) if (l.to == node->id && l.toPin == pin) {
      const MgNode* save = node; std::string sb; bool ok = need(l.from); node = save; if (!ok) return {"0.0", 1};
      auto it = vals.find({l.from, l.fromPin}); if (it != vals.end()) return it->second;
      err("a wire comes from a pin that is not there (" + l.fromPin + ")", "سلك جاي من مخرج مو موجود (" + l.fromPin + ")"); return {"0.0", 1}; }
    const MgPinDef* p = pinDef(pin); if (!p) return {"0.0", 1};
    if (p->def.is_string()) { std::string s = p->def.get<std::string>();   // a built-in input when nothing is wired
      if (s == "uv") return {"I.uv", 2}; if (s == "pos") return {"I.P", 3}; if (s == "normal") return {"I.N", 3}; if (s == "time") return {"uMTime", 1}; return {"0.0", 1}; }
    int n = p->n ? p->n : (p->def.is_array() ? (int)p->def.size() : 1);
    json v = node->values.contains(pin) ? node->values[pin] : p->def; if (v.is_array() && p->n == 0) n = std::clamp((int)v.size(), 1, 4);
    return {k(pin, v, n), n}; }
  json f(const std::string& id) const { if (node->values.contains(id)) return node->values[id]; const MgNodeDef* d = mgDef(node->type); if (d) for (auto& x : d->fields) if (x.id == id) return x.def; return json(); }
  void set(const std::string& pin, const MgVal& v) { vals[{node->id, pin}] = v; }
  void err(const std::string& en, const std::string& ar, bool error = true) { out.msgs.push_back({node ? node->id : 0, error, en, ar}); }
  void param(const std::string& nm, int n, int slot) { for (auto& p : out.params) if (p.name == nm) { if (p.slot != slot) err("two parameters named \"" + nm + "\"", "معاملين بنفس الاسم \"" + nm + "\"", false); return; } out.params.push_back({nm, n, slot}); }
  int wide(std::initializer_list<MgVal> v) { int n = 1; for (auto& x : v) n = std::max(n, x.n); return n; }
  int tex(const std::string& file, bool srgb) {
    if (file.empty()) { err("pick a picture (Texture)", "اختر صورة (Texture)"); return -1; }
    std::string key = file + (srgb ? "|s" : "|l"); auto it = texIdx.find(key); if (it != texIdx.end()) return it->second;
    if ((int)out.tex.size() >= MG_MAX_TEX) { err("more than 10 different pictures in one material", "أكثر من 10 صور مختلفة في مادة وحدة"); return -1; }
    int i = (int)out.tex.size(); out.tex.push_back({file, srgb}); texIdx[key] = i; return i; }
};

// ---- the library
using Gen = std::function<void(MgGen&)>;
struct MgEntry { MgNodeDef d; Gen gen; };
static std::vector<MgEntry>& entries() { static std::vector<MgEntry> v; return v; }
static MgPinDef I(const char* id, int n, json def, const char* ar) { MgPinDef p; p.id = id; p.n = n; p.def = def; p.ar = ar; return p; }
static MgPinDef O(const char* id, int n, const char* ar) { MgPinDef p; p.id = id; p.n = n; p.out = true; p.ar = ar; return p; }
static MgFieldDef F(const char* id, const char* kind, json def, const char* ar) { return {id, kind, def, ar}; }
static void def(const char* type, const char* cat, const char* en, const char* ar, const char* dEn, const char* dAr, std::vector<MgPinDef> pins, std::vector<MgFieldDef> fields, Gen gen) {
  MgEntry e; e.d.type = type; e.d.cat = cat; e.d.en = en; e.d.ar = ar; e.d.descEn = dEn; e.d.descAr = dAr; e.d.pins = std::move(pins); e.d.fields = std::move(fields); e.gen = std::move(gen); entries().push_back(std::move(e)); }
// one operation on any size: the widest input decides
static Gen op1(const char* fn) { return [fn](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, std::string(fn) + "(" + a.e + ")")); }; }
static Gen op2(const char* fn, const char* a = "A", const char* b = "B", bool infix = false) {
  return [=](MgGen& g) { MgVal x = g.in(a), y = g.in(b); int n = g.wide({x, y});
    g.set("Result", g.tmpv(n, infix ? "(" + g.cast(x, n) + ") " + fn + " (" + g.cast(y, n) + ")" : std::string(fn) + "(" + g.cast(x, n) + ", " + g.cast(y, n) + ")")); }; }
static json V2(float a, float b) { return json::array({a, b}); }
static json V3(float a, float b, float c) { return json::array({a, b, c}); }

static void build() {
  if (!entries().empty()) return;
  auto splitOuts = [](MgGen& g, const MgVal& v4) { g.set("R", {v4.e + ".x", 1}); g.set("G", {v4.e + ".y", 1}); g.set("B", {v4.e + ".z", 1}); g.set("A", {v4.e + ".w", 1}); };
  // ---------- output
  def("MaterialOutput", "Output", "Material Output", "مخرج المادة", "What the surface looks like: its colour, metal, roughness, glow, see-through, bumps, and how its vertices move. A pin with no wire keeps the material's own value.",
      "شكل السطح: لونه، معدنيته، خشونته، توهجه، شفافيته، نتوءاته، وحركة نقاطه. المدخل اللي ما له سلك ياخذ قيمة المادة نفسها.",
      {I("BaseColor", 3, nullptr, "اللون الأساسي"), I("Metallic", 1, nullptr, "معدني"), I("Roughness", 1, nullptr, "الخشونة"), I("EmissiveColor", 3, nullptr, "لون التوهج"),
       I("Opacity", 1, nullptr, "العتامة"), I("OpacityMask", 1, nullptr, "قناع القص"), I("Normal", 3, nullptr, "الاتجاه (نورمال)"), I("AmbientOcclusion", 1, nullptr, "الظل المحيطي"),
       I("WorldPositionOffset", 3, nullptr, "إزاحة المكان")}, {}, nullptr);
  // ---------- constants and parameters
  def("Constant", "Constants", "Constant", "ثابت", "A number.", "رقم ثابت.", {O("Result", 1, "")}, {F("Value", "number", 0, "القيمة")},
      [](MgGen& g) { g.set("Result", {g.k("Value", g.f("Value"), 1), 1}); });
  def("Constant2Vector", "Constants", "Constant 2 Vector", "متجه ثابت 2", "Two numbers (a UV offset, a speed).", "رقمين (إزاحة UV، سرعة).", {O("Result", 2, "")}, {F("Value", "vec2", V2(0, 0), "القيمة")},
      [](MgGen& g) { g.set("Result", {g.k("Value", g.f("Value"), 2), 2}); });
  def("Constant3Vector", "Constants", "Constant 3 Vector", "لون ثابت", "A colour (three numbers: red, green, blue).", "لون (ثلاث أرقام: أحمر، أخضر، أزرق).",
      {O("RGB", 3, "RGB"), O("R", 1, "R"), O("G", 1, "G"), O("B", 1, "B")}, {F("Value", "color", V3(1, 1, 1), "اللون")},
      [](MgGen& g) { MgVal v{g.k("Value", g.f("Value"), 3, true), 3}; g.set("RGB", v); g.set("R", {v.e + ".x", 1}); g.set("G", {v.e + ".y", 1}); g.set("B", {v.e + ".z", 1}); });
  def("Constant4Vector", "Constants", "Constant 4 Vector", "متجه ثابت 4", "Four numbers (a colour and its alpha).", "أربع أرقام (لون وشفافيته).",
      {O("RGBA", 4, "RGBA"), O("RGB", 3, "RGB"), O("A", 1, "A")}, {F("Value", "vec4", json::array({1, 1, 1, 1}), "القيمة")},
      [](MgGen& g) { MgVal v{g.k("Value", g.f("Value"), 4), 4}; g.set("RGBA", v); g.set("RGB", {v.e + ".xyz", 3}); g.set("A", {v.e + ".w", 1}); });
  def("ScalarParameter", "Parameters", "Scalar Parameter", "معامل رقم", "A named number: scripts and Blueprints can change it on one actor (Set Material Parameter) without changing the material.",
      "رقم له اسم: السكربتات والبلوبرنت تقدر تغيّره لممثل واحد (Set Material Parameter) بدون ما تتغير المادة.", {O("Result", 1, "")}, {F("Name", "text", "Param", "الاسم"), F("Value", "number", 1, "القيمة")},
      [](MgGen& g) { std::string e = g.k("Value", g.f("Value"), 1); std::string nm = g.f("Name").is_string() ? g.f("Name").get<std::string>() : "Param";
        int slot = std::stoi(e.substr(5, e.find(']') - 5)); g.param(nm, 1, slot);
        g.set("Result", {e, 1}); });
  def("VectorParameter", "Parameters", "Vector Parameter", "معامل لون", "A named colour: scripts and Blueprints can change it on one actor (Set Material Parameter).",
      "لون له اسم: السكربتات والبلوبرنت تقدر تغيّره لممثل واحد (Set Material Parameter).", {O("RGB", 3, "RGB"), O("R", 1, "R"), O("G", 1, "G"), O("B", 1, "B")},
      {F("Name", "text", "Color", "الاسم"), F("Value", "color", V3(1, 1, 1), "اللون")},
      [](MgGen& g) { std::string e = g.k("Value", g.f("Value"), 3, true); std::string nm = g.f("Name").is_string() ? g.f("Name").get<std::string>() : "Color";
        int slot = std::stoi(e.substr(5, e.find(']') - 5)); g.param(nm, 3, slot);
        MgVal v{e, 3}; g.set("RGB", v); g.set("R", {e + ".x", 1}); g.set("G", {e + ".y", 1}); g.set("B", {e + ".z", 1}); });
  // ---------- inputs: where the pixel is
  def("TexCoord", "Inputs", "Texture Coordinate", "إحداثيات الصورة (UV)", "Where on the mesh's picture layout the pixel is (UV), times the tiling.", "مكان البكسل في توزيع الصورة على المجسم (UV)، مضروب في التكرار.",
      {O("Result", 2, "")}, {F("UTiling", "number", 1, "تكرار U"), F("VTiling", "number", 1, "تكرار V")},
      [](MgGen& g) { std::string u = g.k("UTiling", g.f("UTiling"), 1), v = g.k("VTiling", g.f("VTiling"), 1); g.set("Result", g.tmpv(2, "I.uv * vec2(" + u + ", " + v + ")")); });
  def("WorldPosition", "Inputs", "Absolute World Position", "المكان في العالم", "Where the pixel is in the world (metres).", "مكان البكسل في العالم (بالمتر).", {O("Result", 3, "")}, {}, [](MgGen& g) { g.set("Result", {"I.P", 3}); });
  def("VertexNormalWS", "Inputs", "Vertex Normal WS", "اتجاه السطح", "Which way the surface faces, in the world (before bumps).", "اتجاه وجه السطح في العالم (قبل النتوءات).", {O("Result", 3, "")}, {}, [](MgGen& g) { g.set("Result", {"I.N", 3}); });
  def("CameraVector", "Inputs", "Camera Vector", "اتجاه الكاميرا", "The direction from the pixel to the camera.", "الاتجاه من البكسل إلى الكاميرا.", {O("Result", 3, "")}, {}, [](MgGen& g) { g.set("Result", g.tmpv(3, "normalize(uCam - I.P)")); });
  def("CameraPosition", "Inputs", "Camera Position", "مكان الكاميرا", "Where the camera is in the world.", "مكان الكاميرا في العالم.", {O("Result", 3, "")}, {}, [](MgGen& g) { g.set("Result", {"uCam", 3}); });
  def("ObjectPosition", "Inputs", "Object Position", "مكان الممثل", "Where the actor is (its pivot) in the world.", "مكان الممثل (نقطة ارتكازه) في العالم.", {O("Result", 3, "")}, {}, [](MgGen& g) { g.set("Result", {"uModel[3].xyz", 3}); });
  def("Time", "Inputs", "Time", "الوقت", "Seconds since the game started (animates panners, glows, waves).", "الثواني من بداية اللعب (يحرك الصور والتوهج والأمواج).", {O("Result", 1, "")}, {F("Speed", "number", 1, "السرعة")},
      [](MgGen& g) { g.set("Result", g.tmpv(1, "uMTime * " + g.k("Speed", g.f("Speed"), 1))); });
  def("VertexColor", "Inputs", "Vertex Color", "لون النقاط", "The colour painted on the mesh's vertices (models).", "اللون المرسوم على نقاط المجسم (الموديلات).",
      {O("RGB", 3, "RGB"), O("R", 1, "R"), O("G", 1, "G"), O("B", 1, "B"), O("A", 1, "A")}, {}, [=](MgGen& g) { g.set("RGB", {"I.col.xyz", 3}); splitOuts(g, {"I.col", 4}); });
  def("ScreenPosition", "Inputs", "Screen Position", "المكان على الشاشة", "Where the pixel is on the screen (0 to 1).", "مكان البكسل على الشاشة (من 0 إلى 1).", {O("Result", 2, "")}, {}, [](MgGen& g) { g.set("Result", {"I.scr", 2}); });
  def("PixelDepth", "Inputs", "Pixel Depth", "بعد البكسل", "How far the pixel is from the camera (metres).", "بعد البكسل عن الكاميرا (بالمتر).", {O("Result", 1, "")}, {}, [](MgGen& g) { g.set("Result", g.tmpv(1, "length(uCam - I.P)")); });
  // ---------- math
  def("Add", "Math", "Add", "جمع", "A + B.", "أ + ب.", {I("A", 0, 0, "أ"), I("B", 0, 1, "ب"), O("Result", 0, "")}, {}, op2("+", "A", "B", true));
  def("Subtract", "Math", "Subtract", "طرح", "A - B.", "أ - ب.", {I("A", 0, 1, "أ"), I("B", 0, 1, "ب"), O("Result", 0, "")}, {}, op2("-", "A", "B", true));
  def("Multiply", "Math", "Multiply", "ضرب", "A × B (a colour times a number darkens or brightens it).", "أ × ب (لون × رقم يغمّقه أو يفتّحه).", {I("A", 0, 1, "أ"), I("B", 0, 1, "ب"), O("Result", 0, "")}, {}, op2("*", "A", "B", true));
  def("Divide", "Math", "Divide", "قسمة", "A ÷ B.", "أ ÷ ب.", {I("A", 0, 1, "أ"), I("B", 0, 1, "ب"), O("Result", 0, "")}, {}, op2("/", "A", "B", true));
  def("Power", "Math", "Power", "أس", "Base to the power Exp (sharpens a gradient).", "الأساس مرفوع للأس (يحدّد التدرج).", {I("Base", 0, 1, "الأساس"), I("Exp", 1, 2, "الأس"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal b = g.in("Base"), e = g.in("Exp"); g.set("Result", g.tmpv(b.n, "pow(max(" + b.e + ", " + MgGen::T(b.n) + "(0.0)), " + g.cast(e, b.n) + ")")); });
  def("Min", "Math", "Min", "الأصغر", "The smaller of A and B.", "الأصغر بين أ و ب.", {I("A", 0, 0, "أ"), I("B", 0, 1, "ب"), O("Result", 0, "")}, {}, op2("min"));
  def("Max", "Math", "Max", "الأكبر", "The bigger of A and B.", "الأكبر بين أ و ب.", {I("A", 0, 0, "أ"), I("B", 0, 1, "ب"), O("Result", 0, "")}, {}, op2("max"));
  def("Lerp", "Math", "Linear Interpolate", "مزج (Lerp)", "Mixes A and B: Alpha 0 = A, 1 = B (blend two colours by a mask).", "يمزج أ و ب: ألفا 0 = أ، و 1 = ب (امزج لونين بقناع).",
      {I("A", 0, 0, "أ"), I("B", 0, 1, "ب"), I("Alpha", 0, 0.5, "ألفا"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal a = g.in("A"), b = g.in("B"), t = g.in("Alpha"); int n = g.wide({a, b}); g.set("Result", g.tmpv(n, "mix(" + g.cast(a, n) + ", " + g.cast(b, n) + ", " + (t.n == 1 ? t.e : g.cast(t, n)) + ")")); });
  def("Clamp", "Math", "Clamp", "حصر", "Keeps the value between Min and Max.", "يخلي القيمة بين الأدنى والأعلى.", {I("Value", 0, 0, "القيمة"), I("Min", 0, 0, "الأدنى"), I("Max", 0, 1, "الأعلى"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal v = g.in("Value"), a = g.in("Min"), b = g.in("Max"); int n = g.wide({v, a, b}); g.set("Result", g.tmpv(n, "clamp(" + g.cast(v, n) + ", " + g.cast(a, n) + ", " + g.cast(b, n) + ")")); });
  def("Saturate", "Math", "Saturate", "حصر 0..1", "Keeps the value between 0 and 1.", "يخلي القيمة بين 0 و 1.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, "clamp(" + a.e + ", 0.0, 1.0)")); });
  def("OneMinus", "Math", "1-x", "واحد ناقص", "1 - X: turns a mask around (white ↔ black).", "1 - س: يعكس القناع (الأبيض ↔ الأسود).", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, "1.0 - " + a.e)); });
  def("Abs", "Math", "Abs", "القيمة المطلقة", "The value without its minus sign.", "القيمة بدون إشارة السالب.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, op1("abs"));
  def("Floor", "Math", "Floor", "تقريب للأسفل", "Rounds down.", "يقرّب للأسفل.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, op1("floor"));
  def("Ceil", "Math", "Ceil", "تقريب للأعلى", "Rounds up.", "يقرّب للأعلى.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, op1("ceil"));
  def("Frac", "Math", "Frac", "الكسر", "What is after the point (repeats 0..1: stripes, tiles).", "اللي بعد الفاصلة (يتكرر 0..1: خطوط، بلاط).", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, op1("fract"));
  def("Round", "Math", "Round", "تقريب", "Rounds to the nearest whole number.", "يقرّب لأقرب عدد صحيح.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, "floor(" + a.e + " + 0.5)")); });
  def("Sign", "Math", "Sign", "الإشارة", "-1, 0 or 1.", "-1 أو 0 أو 1.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, op1("sign"));
  def("Sine", "Math", "Sine", "جيب (Sin)", "A wave: sin(X × 2π / Period). With Time: pulses.", "موجة: sin(س × 2π ÷ الدورة). مع الوقت: نبض.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {F("Period", "number", 1, "الدورة")},
      [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, "sin(" + a.e + " * 6.2831853 / max(" + g.k("Period", g.f("Period"), 1) + ", 1e-4))")); });
  def("Cosine", "Math", "Cosine", "جيب تمام (Cos)", "A wave: cos(X × 2π / Period).", "موجة: cos(س × 2π ÷ الدورة).", {I("X", 0, 0, "س"), O("Result", 0, "")}, {F("Period", "number", 1, "الدورة")},
      [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, "cos(" + a.e + " * 6.2831853 / max(" + g.k("Period", g.f("Period"), 1) + ", 1e-4))")); });
  def("SquareRoot", "Math", "Square Root", "الجذر", "√X.", "جذر س.", {I("X", 0, 0, "س"), O("Result", 0, "")}, {}, [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, "sqrt(max(" + a.e + ", " + MgGen::T(a.n) + "(0.0)))")); });
  def("Modulo", "Math", "Modulo", "باقي القسمة", "What is left of A after dividing by B (repeats).", "باقي أ بعد القسمة على ب (يتكرر).", {I("A", 0, 0, "أ"), I("B", 0, 1, "ب"), O("Result", 0, "")}, {}, op2("mod"));
  def("Step", "Math", "Step", "عتبة", "0 below Edge, 1 from it (a hard mask).", "0 تحت الحد، و 1 من عنده (قناع حاد).", {I("Edge", 0, 0.5, "الحد"), I("X", 0, 0, "س"), O("Result", 0, "")}, {}, op2("step", "Edge", "X"));
  def("SmoothStep", "Math", "Smooth Step", "عتبة ناعمة", "0 below Min, 1 above Max, smooth between (a soft mask).", "0 تحت الأدنى، و 1 فوق الأعلى، ونعومة بينهم (قناع ناعم).",
      {I("Min", 0, 0, "الأدنى"), I("Max", 0, 1, "الأعلى"), I("X", 0, 0.5, "س"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal a = g.in("Min"), b = g.in("Max"), x = g.in("X"); int n = g.wide({a, b, x}); g.set("Result", g.tmpv(n, "smoothstep(" + g.cast(a, n) + ", " + g.cast(b, n) + ", " + g.cast(x, n) + ")")); });
  def("RemapValueRange", "Math", "Remap Value Range", "تحويل المدى", "Moves a value from one range to another (0..1 to -1..1, ...).", "ينقل القيمة من مدى لمدى ثاني (0..1 إلى -1..1، ...).",
      {I("Value", 0, 0.5, "القيمة"), I("InMin", 1, 0, "من الأدنى"), I("InMax", 1, 1, "من الأعلى"), I("OutMin", 1, 0, "إلى الأدنى"), I("OutMax", 1, 1, "إلى الأعلى"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal v = g.in("Value"), a = g.in("InMin"), b = g.in("InMax"), c = g.in("OutMin"), d = g.in("OutMax");
        g.set("Result", g.tmpv(v.n, "mix(" + g.cast(c, v.n) + ", " + g.cast(d, v.n) + ", (" + v.e + " - " + g.cast(a, v.n) + ") / max(" + b.e + " - " + a.e + ", 1e-6))")); });
  def("If", "Math", "If", "إذا", "A ≥ B: the first value, else the second.", "إذا أ ≥ ب: القيمة الأولى، وإلا الثانية.",
      {I("A", 1, 0, "أ"), I("B", 1, 0.5, "ب"), I("AGreaterOrEqualB", 0, 1, "أ ≥ ب"), I("ALessThanB", 0, 0, "أ < ب"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal a = g.in("A"), b = g.in("B"), x = g.in("AGreaterOrEqualB"), y = g.in("ALessThanB"); int n = g.wide({x, y});
        g.set("Result", g.tmpv(n, "(" + a.e + " >= " + b.e + ") ? " + g.cast(x, n) + " : " + g.cast(y, n))); });
  def("Posterize", "Math", "Posterize", "تدرج بخطوات", "Cuts a smooth value into Steps flat bands (cartoon looks).", "يقسم القيمة الناعمة لدرجات مسطحة (شكل كرتوني).", {I("X", 0, 0.5, "س"), I("Steps", 1, 4, "الدرجات"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal a = g.in("X"), s = g.in("Steps"); g.set("Result", g.tmpv(a.n, "floor(" + a.e + " * max(" + s.e + ", 1.0)) / max(" + s.e + ", 1.0)")); });
  // ---------- vectors and colours
  def("DotProduct", "Vector", "Dot Product", "الضرب النقطي", "How much A and B point the same way (1 same, 0 across, -1 opposite).", "قد إيش أ و ب في نفس الاتجاه (1 نفسه، 0 متعامد، -1 عكسه).",
      {I("A", 0, V3(0, 1, 0), "أ"), I("B", 0, V3(0, 1, 0), "ب"), O("Result", 1, "")}, {}, [](MgGen& g) { MgVal a = g.in("A"), b = g.in("B"); int n = g.wide({a, b}); g.set("Result", g.tmpv(1, "dot(" + g.cast(a, n) + ", " + g.cast(b, n) + ")")); });
  def("CrossProduct", "Vector", "Cross Product", "الضرب الاتجاهي", "A direction across both A and B.", "اتجاه متعامد على أ و ب.", {I("A", 3, V3(1, 0, 0), "أ"), I("B", 3, V3(0, 1, 0), "ب"), O("Result", 3, "")}, {},
      [](MgGen& g) { MgVal a = g.in("A"), b = g.in("B"); g.set("Result", g.tmpv(3, "cross(" + g.cast(a, 3) + ", " + g.cast(b, 3) + ")")); });
  def("Normalize", "Vector", "Normalize", "توحيد الطول", "The same direction, 1 long.", "نفس الاتجاه بطول 1.", {I("X", 0, V3(0, 0, 1), "س"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(a.n, a.n == 1 ? "sign(" + a.e + ")" : "normalize(" + a.e + " + " + MgGen::T(a.n) + "(1e-8))")); });
  def("Length", "Vector", "Length", "الطول", "How long a vector is.", "طول المتجه.", {I("X", 0, V3(0, 0, 1), "س"), O("Result", 1, "")}, {}, [](MgGen& g) { MgVal a = g.in("X"); g.set("Result", g.tmpv(1, "length(" + a.e + ")")); });
  def("Distance", "Vector", "Distance", "المسافة", "How far A is from B.", "المسافة بين أ و ب.", {I("A", 0, V3(0, 0, 0), "أ"), I("B", 0, V3(0, 0, 0), "ب"), O("Result", 1, "")}, {},
      [](MgGen& g) { MgVal a = g.in("A"), b = g.in("B"); int n = g.wide({a, b}); g.set("Result", g.tmpv(1, "distance(" + g.cast(a, n) + ", " + g.cast(b, n) + ")")); });
  def("AppendVector", "Vector", "Append", "ضم", "Joins A and B into one longer vector (a float 2 and a float: a float 3).", "يضم أ و ب في متجه أطول (رقمين + رقم = ثلاثة).",
      {I("A", 0, 0, "أ"), I("B", 0, 0, "ب"), O("Result", 0, "")}, {},
      [](MgGen& g) { MgVal a = g.in("A"), b = g.in("B"); int n = a.n + b.n; if (n > 4) { g.err("Append: more than 4 numbers", "الضم: أكثر من 4 أرقام"); n = 4; g.set("Result", {"vec4(0.0)", 4}); return; }
        g.set("Result", g.tmpv(n, MgGen::T(n) + "(" + a.e + ", " + b.e + ")")); });
  def("ComponentMask", "Vector", "Component Mask", "اختيار القنوات", "Keeps only the ticked channels (R, G, B, A).", "يخلي القنوات المختارة بس (R, G, B, A).", {I("Input", 0, json::array({0, 0, 0, 0}), "المدخل"), O("Result", 0, "")},
      {F("R", "check", true, "R"), F("G", "check", true, "G"), F("B", "check", false, "B"), F("A", "check", false, "A")},
      [](MgGen& g) { MgVal a = g.in("Input"); std::string sw; const char* c = "xyzw"; const char* nm[] = {"R", "G", "B", "A"};
        for (int i = 0; i < 4; i++) if (g.f(nm[i]).is_boolean() && g.f(nm[i]).get<bool>()) { if (i >= a.n) { g.err(std::string("Component Mask: the input has no ") + nm[i], std::string("اختيار القنوات: المدخل ما فيه ") + nm[i]); continue; } sw += c[i]; }
        if (sw.empty()) { g.err("Component Mask: tick at least one channel", "اختيار القنوات: اختر قناة وحدة على الأقل"); g.set("Result", {"0.0", 1}); return; }
        g.set("Result", g.tmpv((int)sw.size(), a.n == 1 ? MgGen::T((int)sw.size()) + "(" + a.e + ")" : "(" + a.e + ")." + sw)); });
  def("BreakOutFloat4", "Vector", "Break Out Components", "فصل القنوات", "Splits a vector or colour into its numbers.", "يفصل المتجه أو اللون لأرقامه.", {I("Input", 0, json::array({0, 0, 0, 0}), "المدخل"), O("R", 1, "R"), O("G", 1, "G"), O("B", 1, "B"), O("A", 1, "A")}, {},
      [=](MgGen& g) { MgVal a = g.in("Input"); MgVal v = g.tmpv(4, g.cast(a, 4)); if (a.n == 3) v = g.tmpv(4, "vec4(" + a.e + ", 0.0)"); splitOuts(g, v); });
  def("MakeFloat3", "Vector", "Make Float 3", "تكوين لون", "Three numbers into a colour or a direction.", "ثلاث أرقام في لون أو اتجاه.", {I("R", 1, 0, "R"), I("G", 1, 0, "G"), I("B", 1, 0, "B"), O("Result", 3, "")}, {},
      [](MgGen& g) { MgVal r = g.in("R"), gg = g.in("G"), b = g.in("B"); g.set("Result", g.tmpv(3, "vec3(" + r.e + ", " + gg.e + ", " + b.e + ")")); });
  def("MakeFloat4", "Vector", "Make Float 4", "تكوين 4 أرقام", "Four numbers into a vector.", "أربع أرقام في متجه.", {I("R", 1, 0, "R"), I("G", 1, 0, "G"), I("B", 1, 0, "B"), I("A", 1, 1, "A"), O("Result", 4, "")}, {},
      [](MgGen& g) { MgVal r = g.in("R"), gg = g.in("G"), b = g.in("B"), a = g.in("A"); g.set("Result", g.tmpv(4, "vec4(" + r.e + ", " + gg.e + ", " + b.e + ", " + a.e + ")")); });
  def("Desaturation", "Color", "Desaturation", "إزالة التشبع", "Towards grey: Fraction 1 = no colour at all.", "نحو الرمادي: النسبة 1 = بدون ألوان.", {I("Color", 3, V3(1, 0.5, 0.2), "اللون"), I("Fraction", 1, 1, "النسبة"), O("Result", 3, "")}, {},
      [](MgGen& g) { MgVal c = g.in("Color"), f = g.in("Fraction"); std::string cc = g.cast(c, 3); g.set("Result", g.tmpv(3, "mix(" + cc + ", vec3(dot(" + cc + ", vec3(0.2126, 0.7152, 0.0722))), " + f.e + ")")); });
  def("HueShift", "Color", "Hue Shift", "تدوير اللون", "Turns the colour around the colour wheel (0..1 = a full turn).", "يدوّر اللون على دائرة الألوان (0..1 = دورة كاملة).", {I("Color", 3, V3(1, 0.2, 0.2), "اللون"), I("Shift", 1, 0.25, "الإزاحة"), O("Result", 3, "")}, {},
      [](MgGen& g) { MgVal c = g.in("Color"), s = g.in("Shift"); g.set("Result", g.tmpv(3, "mgHueShift(" + g.cast(c, 3) + ", " + s.e + ")")); });
  def("RGBToHSV", "Color", "RGB to HSV", "من RGB إلى HSV", "A colour as hue, saturation, brightness.", "اللون كدرجة وتشبع وسطوع.", {I("Color", 3, V3(1, 0, 0), "اللون"), O("Result", 3, "")}, {}, [](MgGen& g) { MgVal c = g.in("Color"); g.set("Result", g.tmpv(3, "mgRgb2Hsv(" + g.cast(c, 3) + ")")); });
  def("HSVToRGB", "Color", "HSV to RGB", "من HSV إلى RGB", "Hue, saturation, brightness to a colour.", "درجة وتشبع وسطوع إلى لون.", {I("HSV", 3, V3(0, 1, 1), "HSV"), O("Result", 3, "")}, {}, [](MgGen& g) { MgVal c = g.in("HSV"); g.set("Result", g.tmpv(3, "mgHsv2Rgb(" + g.cast(c, 3) + ")")); });
  // ---------- pictures and UV
  auto sampleOuts = [=](MgGen& g, const std::string& expr, const std::string& type) {
    MgVal t = g.tmpv(4, expr); if (type == "Normal") t = g.tmpv(4, "vec4(normalize(" + t.e + ".xyz * 2.0 - 1.0), " + t.e + ".w)");
    g.set("RGB", {t.e + ".xyz", 3}); g.set("RGBA", t); splitOuts(g, t); };
  def("TextureSample", "Texture", "Texture Sample", "عينة صورة", "A picture of the project, read at the UVs. Sampler Type: Color (photos), Linear (masks, roughness), Normal (normal maps: wire RGB to Normal).",
      "صورة من المشروع تنقرأ عند الـ UV. النوع: لون (صور)، خطي (أقنعة وخشونة)، نورمال (خرائط النتوءات: وصّل RGB إلى Normal).",
      {I("UVs", 2, "uv", "UV"), O("RGB", 3, "RGB"), O("R", 1, "R"), O("G", 1, "G"), O("B", 1, "B"), O("A", 1, "A"), O("RGBA", 4, "RGBA")},
      {F("Texture", "texture", "", "الصورة"), F("SamplerType", "choice:Color|Linear|Normal", "Color", "النوع")},
      [=](MgGen& g) { std::string type = g.f("SamplerType").is_string() ? g.f("SamplerType").get<std::string>() : "Color"; int t = g.tex(g.f("Texture").is_string() ? g.f("Texture").get<std::string>() : "", type == "Color");
        if (t < 0) { sampleOuts(g, type == "Normal" ? "vec4(0.5, 0.5, 1.0, 1.0)" : "vec4(1.0, 0.0, 1.0, 1.0)", type); return; }
        MgVal uv = g.in("UVs"); sampleOuts(g, "texture(uMgT" + std::to_string(t) + ", " + g.cast(uv, 2) + ")", type); });
  def("WorldAlignedTexture", "Texture", "World Aligned Texture", "صورة على العالم", "A picture laid on the world from three sides (no stretching, no UVs needed): rocks, cliffs, level blocks. Tiling: metres a picture covers.",
      "صورة منسوخة على العالم من ثلاث جهات (بدون تمطيط وبدون UV): صخور، جبال، مكعبات المرحلة. الحجم: كم متر تغطي الصورة.",
      {I("TextureSize", 1, 2, "الحجم (م)"), O("RGB", 3, "RGB"), O("R", 1, "R"), O("G", 1, "G"), O("B", 1, "B"), O("A", 1, "A"), O("RGBA", 4, "RGBA")},
      {F("Texture", "texture", "", "الصورة"), F("SamplerType", "choice:Color|Linear|Normal", "Color", "النوع")},
      [=](MgGen& g) { std::string type = g.f("SamplerType").is_string() ? g.f("SamplerType").get<std::string>() : "Color"; int t = g.tex(g.f("Texture").is_string() ? g.f("Texture").get<std::string>() : "", type == "Color");
        if (t < 0) { sampleOuts(g, "vec4(1.0, 0.0, 1.0, 1.0)", type); return; }
        MgVal s = g.in("TextureSize"); sampleOuts(g, "mgTriplanar(uMgT" + std::to_string(t) + ", I.P, I.N, " + s.e + ")", type); });
  def("Panner", "Texture", "Panner", "تحريك الصورة", "Slides UVs over time (flowing water, lava, clouds, scrolling signs).", "يحرك الـ UV مع الوقت (ماء يجري، حمم، غيوم، لوحات متحركة).",
      {I("Coordinate", 2, "uv", "الإحداثيات"), I("Speed", 2, V2(0.1f, 0), "السرعة"), I("Time", 1, "time", "الوقت"), O("Result", 2, "")}, {},
      [](MgGen& g) { MgVal c = g.in("Coordinate"), s = g.in("Speed"), t = g.in("Time"); g.set("Result", g.tmpv(2, g.cast(c, 2) + " + " + g.cast(s, 2) + " * " + t.e)); });
  def("Rotator", "Texture", "Rotator", "تدوير الصورة", "Turns UVs around Center over time (fans, portals, radar).", "يدوّر الـ UV حول المركز مع الوقت (مراوح، بوابات، رادار).",
      {I("Coordinate", 2, "uv", "الإحداثيات"), I("Center", 2, V2(0.5f, 0.5f), "المركز"), I("Speed", 1, 0.25, "السرعة"), I("Time", 1, "time", "الوقت"), O("Result", 2, "")}, {},
      [](MgGen& g) { MgVal c = g.in("Coordinate"), m = g.in("Center"), s = g.in("Speed"), t = g.in("Time"); g.set("Result", g.tmpv(2, "mgRotate(" + g.cast(c, 2) + ", " + g.cast(m, 2) + ", " + s.e + " * " + t.e + " * 6.2831853)")); });
  // ---------- patterns and utility
  def("Fresnel", "Utility", "Fresnel", "فرينل (حواف)", "Bright where the surface turns away from the camera: rim glow, shields, holograms, wet edges.", "يضوي عند الحواف اللي تلف بعيد عن الكاميرا: توهج الأطراف، دروع، هولوجرام.",
      {I("Exponent", 1, 5, "الأس"), I("BaseReflectFraction", 1, 0.04, "البداية"), I("Normal", 3, "normal", "الاتجاه"), O("Result", 1, "")}, {},
      [](MgGen& g) { MgVal e = g.in("Exponent"), b = g.in("BaseReflectFraction"), n = g.in("Normal");
        g.set("Result", g.tmpv(1, b.e + " + (1.0 - " + b.e + ") * pow(1.0 - clamp(abs(dot(normalize(" + g.cast(n, 3) + "), normalize(uCam - I.P))), 0.0, 1.0), max(" + e.e + ", 0.0))")); });
  def("Noise", "Utility", "Noise", "تشويش (نويز)", "Smooth random clouds (0..1) in the world: dirt, variation, moving lava. Octaves: how much fine detail.",
      "سحب عشوائية ناعمة (0..1) في العالم: وساخة، تنويع، حمم متحركة. الطبقات: كمية التفاصيل الدقيقة.",
      {I("Position", 3, "pos", "المكان"), I("Scale", 1, 1, "الحجم"), O("Result", 1, "")}, {F("Octaves", "number", 4, "الطبقات")},
      [](MgGen& g) { MgVal p = g.in("Position"), s = g.in("Scale"); g.set("Result", g.tmpv(1, "mgFbm(" + g.cast(p, 3) + " * " + s.e + ", " + g.k("Octaves", g.f("Octaves"), 1) + ")")); });
  def("Voronoi", "Utility", "Voronoi", "خلايا (فورونوي)", "Cells: the distance to the nearest random point (cracked ground, scales, caustics).", "خلايا: المسافة لأقرب نقطة عشوائية (أرض متشققة، حراشف، انعكاسات الماء).",
      {I("Position", 3, "pos", "المكان"), I("Scale", 1, 2, "الحجم"), O("Result", 1, "")}, {}, [](MgGen& g) { MgVal p = g.in("Position"), s = g.in("Scale"); g.set("Result", g.tmpv(1, "mgVoronoi(" + g.cast(p, 3) + " * " + s.e + ")")); });
  def("Checker", "Utility", "Checker", "مربعات", "A chess board of two colours.", "رقعة شطرنج بلونين.", {I("UV", 2, "uv", "UV"), I("Scale", 1, 8, "العدد"), I("ColorA", 3, V3(0.9f, 0.9f, 0.9f), "اللون أ"), I("ColorB", 3, V3(0.1f, 0.1f, 0.1f), "اللون ب"), O("Result", 3, "")}, {},
      [](MgGen& g) { MgVal u = g.in("UV"), s = g.in("Scale"), a = g.in("ColorA"), b = g.in("ColorB");
        g.set("Result", g.tmpv(3, "mix(" + g.cast(a, 3) + ", " + g.cast(b, 3) + ", mod(floor(" + g.cast(u, 2) + ".x * " + s.e + ") + floor(" + g.cast(u, 2) + ".y * " + s.e + "), 2.0))")); });
  def("SphereMask", "Utility", "Sphere Mask", "قناع كروي", "1 near the centre, 0 beyond Radius (a soft ball): reveal around a point, glow around the player.", "1 قرب المركز و 0 بعد نصف القطر (كرة ناعمة): إظهار حول نقطة، توهج حول اللاعب.",
      {I("A", 3, "pos", "المكان"), I("B", 3, V3(0, 0, 0), "المركز"), I("Radius", 1, 1, "نصف القطر"), I("Hardness", 1, 0.5, "الحدة"), O("Result", 1, "")}, {},
      [](MgGen& g) { MgVal a = g.in("A"), b = g.in("B"), r = g.in("Radius"), h = g.in("Hardness");
        g.set("Result", g.tmpv(1, "1.0 - smoothstep(" + r.e + " * clamp(" + h.e + ", 0.0, 0.999), " + r.e + ", distance(" + g.cast(a, 3) + ", " + g.cast(b, 3) + "))")); });
  def("FlattenNormal", "Utility", "Flatten Normal", "تخفيف النتوءات", "Makes a normal map's bumps weaker (Flatness 1 = flat).", "يخفف نتوءات خريطة النورمال (1 = مسطح).", {I("Normal", 3, V3(0, 0, 1), "النورمال"), I("Flatness", 1, 0.5, "التسطيح"), O("Result", 3, "")}, {},
      [](MgGen& g) { MgVal n = g.in("Normal"), f = g.in("Flatness"); g.set("Result", g.tmpv(3, "normalize(mix(" + g.cast(n, 3) + ", vec3(0.0, 0.0, 1.0), clamp(" + f.e + ", 0.0, 1.0)))")); });
  def("BlendNormals", "Utility", "Blend Normals", "دمج النتوءات", "Puts the bumps of two normal maps together (detail on a base).", "يجمع نتوءات خريطتين نورمال (تفاصيل فوق الأساس).", {I("Base", 3, V3(0, 0, 1), "الأساس"), I("Detail", 3, V3(0, 0, 1), "التفاصيل"), O("Result", 3, "")}, {},
      [](MgGen& g) { MgVal a = g.in("Base"), b = g.in("Detail"); std::string x = g.cast(a, 3), y = g.cast(b, 3); g.set("Result", g.tmpv(3, "normalize(vec3(" + x + ".xy + " + y + ".xy, " + x + ".z * " + y + ".z))")); });
}
const std::vector<MgNodeDef>& mgLibrary() { static std::vector<MgNodeDef> v; if (v.empty()) { build(); for (auto& e : entries()) v.push_back(e.d); } return v; }
static const MgEntry* entry(const std::string& t) { build(); for (auto& e : entries()) if (e.d.type == t) return &e; return nullptr; }
const MgNodeDef* mgDef(const std::string& type) { const MgEntry* e = entry(type); return e ? &e->d : nullptr; }
std::string mgCategoryAr(const std::string& c) {
  static const std::map<std::string, std::string> m = {{"Output", "المخرج"}, {"Constants", "الثوابت"}, {"Parameters", "المعاملات"}, {"Inputs", "المدخلات"}, {"Math", "الرياضيات"}, {"Vector", "المتجهات"},
    {"Color", "الألوان"}, {"Texture", "الصور"}, {"Utility", "أدوات وأنماط"}};
  auto it = m.find(c); return it == m.end() ? c : it->second; }
std::string mgPinEn(const std::string& id) { if (id.size() <= 4) return id; std::string s; for (size_t i = 0; i < id.size(); i++) { if (i && isupper((unsigned char)id[i]) && !isupper((unsigned char)id[i - 1])) s += ' '; s += id[i]; } return s; }

// ---- the graph
MgNode* MatGraph::node(int id) { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
const MgNode* MatGraph::node(int id) const { for (auto& n : nodes) if (n.id == id) return &n; return nullptr; }
const MgNode* MatGraph::output() const { for (auto& n : nodes) if (n.type == "MaterialOutput") return &n; return nullptr; }
json MatGraph::toJson() const {
  json j; j["nextId"] = nextId; j["nodes"] = json::array(); j["links"] = json::array();
  for (auto& n : nodes) j["nodes"].push_back({{"id", n.id}, {"type", n.type}, {"x", n.x}, {"y", n.y}, {"values", n.values}});
  for (auto& l : links) j["links"].push_back({l.from, l.fromPin, l.to, l.toPin});
  return j; }
MatGraph MatGraph::fromJson(const json& j) {
  MatGraph g; if (!j.is_object()) return g;
  if (j.contains("nodes") && j["nodes"].is_array()) for (auto& n : j["nodes"]) { if (!n.is_object()) continue; MgNode x; x.id = n.value("id", 0); x.type = n.value("type", std::string()); x.x = n.value("x", 0.f); x.y = n.value("y", 0.f);
    if (n.contains("values") && n["values"].is_object()) x.values = n["values"]; if (x.id > 0 && !x.type.empty()) g.nodes.push_back(x); }
  if (j.contains("links") && j["links"].is_array()) for (auto& l : j["links"]) if (l.is_array() && l.size() == 4 && l[0].is_number() && l[1].is_string() && l[2].is_number() && l[3].is_string())
    g.links.push_back({l[0].get<int>(), l[1].get<std::string>(), l[2].get<int>(), l[3].get<std::string>()});
  int mx = 0; for (auto& n : g.nodes) mx = std::max(mx, n.id); g.nextId = std::max(j.value("nextId", 1), mx + 1);
  return g; }
MatGraph MatGraph::basic(const glm::vec3& color, float metal, float rough) {
  MatGraph g; MgNode o; o.id = g.nextId++; o.type = "MaterialOutput"; o.x = 420; o.y = 40; g.nodes.push_back(o);
  MgNode c; c.id = g.nextId++; c.type = "Constant3Vector"; c.x = 60; c.y = 40; c.values["Value"] = json::array({color.x, color.y, color.z}); g.nodes.push_back(c);
  MgNode r; r.id = g.nextId++; r.type = "Constant"; r.x = 60; r.y = 200; r.values["Value"] = rough; g.nodes.push_back(r);
  MgNode m; m.id = g.nextId++; m.type = "Constant"; m.x = 60; m.y = 290; m.values["Value"] = metal; g.nodes.push_back(m);
  g.links.push_back({c.id, "RGB", o.id, "BaseColor"}); g.links.push_back({r.id, "Result", o.id, "Roughness"}); g.links.push_back({m.id, "Result", o.id, "Metallic"});
  return g; }

// ---- ready made graphs
namespace {
struct Bld { MatGraph g; int out = 0;
  Bld() { out = add("MaterialOutput", 900, 60); }
  int add(const char* t, float x, float y, json v = json::object()) { MgNode n; n.id = g.nextId++; n.type = t; n.x = x; n.y = y; n.values = v.is_object() ? v : json::object(); g.nodes.push_back(n); return n.id; }
  void link(int a, const char* pa, int b, const char* pb) { g.links.push_back({a, pa, b, pb}); }
  void o(int a, const char* pa, const char* pin) { link(a, pa, out, pin); } };
}
const std::vector<MgTemplate>& mgTemplates() {
  static std::vector<MgTemplate> T; if (!T.empty()) return T;
  auto put = [&](const char* id, const char* en, const char* ar, const char* dEn, const char* dAr, Bld& b, const char* blend = "Opaque", bool unlit = false, float opacity = 1, float cutoff = 0.5f) {
    MgTemplate t; t.id = id; t.en = en; t.ar = ar; t.descEn = dEn; t.descAr = dAr; t.graph = b.g; t.blend = blend; t.unlit = unlit; t.opacity = opacity; t.cutoff = cutoff; T.push_back(t); };
  { Bld b; int c = b.add("VectorParameter", 300, 40, {{"Name", "Color"}, {"Value", {0.8, 0.8, 0.82}}}), r = b.add("ScalarParameter", 300, 200, {{"Name", "Roughness"}, {"Value", 0.5}}), m = b.add("ScalarParameter", 300, 300, {{"Name", "Metallic"}, {"Value", 0.0}});
    b.o(c, "RGB", "BaseColor"); b.o(r, "Result", "Roughness"); b.o(m, "Result", "Metallic");
    put("Basic", "Basic (colour, roughness, metal)", "أساسية (لون، خشونة، معدن)", "A colour, a roughness and a metal value as parameters: change them per actor from scripts.", "لون وخشونة ومعدن كمعاملات: غيّرها لكل ممثل من السكربت.", b); }
  { Bld b; int wp = b.add("WorldPosition", 0, 40), tm = b.add("Time", 0, 140, {{"Speed", 0.12}}), dir = b.add("Constant3Vector", 0, 230, {{"Value", {0.0, 1.0, 0.4}}});
    int mv = b.add("Multiply", 200, 160), ad = b.add("Add", 360, 60), nz = b.add("Noise", 500, 60, {{"Scale", 1.6}, {"Octaves", 5}}), sb = b.add("Subtract", 660, 60, {{"B", 0.5}}), ab = b.add("Abs", 800, 60);
    int ss = b.add("SmoothStep", 940, 60, {{"Min", 0.0}, {"Max", 0.045}}), om = b.add("OneMinus", 1080, 60);   // cracks: where the noise crosses its middle
    int n2 = b.add("Noise", 500, 260, {{"Scale", 0.5}, {"Octaves", 3}}), heat = b.add("RemapValueRange", 660, 260, {{"OutMin", 0.3}, {"OutMax", 1.6}}), mk = b.add("Multiply", 1220, 160);
    int rock = b.add("Constant3Vector", 1080, 300, {{"Value", {0.11, 0.08, 0.07}}}), hot = b.add("Constant3Vector", 1080, 420, {{"Value", {1.0, 0.33, 0.04}}}), glow = b.add("Multiply", 1220, 420, {{"B", 7.0}});
    int lc = b.add("Lerp", 1380, 200), le = b.add("Lerp", 1380, 380, {{"A", json::array({0, 0, 0})}}), lr = b.add("Lerp", 1380, 560, {{"A", 0.85}, {"B", 0.5}});
    b.g.node(b.out)->x = 1580;
    b.link(tm, "Result", mv, "A"); b.link(dir, "RGB", mv, "B"); b.link(wp, "Result", ad, "A"); b.link(mv, "Result", ad, "B"); b.link(ad, "Result", nz, "Position"); b.link(nz, "Result", sb, "A"); b.link(sb, "Result", ab, "X");
    b.link(ab, "Result", ss, "X"); b.link(ss, "Result", om, "X"); b.link(ad, "Result", n2, "Position"); b.link(n2, "Result", heat, "Value"); b.link(om, "Result", mk, "A"); b.link(heat, "Result", mk, "B");
    b.link(rock, "RGB", lc, "A"); b.link(hot, "RGB", lc, "B"); b.link(om, "Result", lc, "Alpha"); b.link(hot, "RGB", glow, "A"); b.link(glow, "Result", le, "B"); b.link(mk, "Result", le, "Alpha"); b.link(om, "Result", lr, "Alpha");
    b.o(lc, "Result", "BaseColor"); b.o(le, "Result", "EmissiveColor"); b.o(lr, "Result", "Roughness");
    put("Lava", "Lava", "حمم بركانية", "Glowing cracks that flow slowly over dark rock (noise moving through the world).", "شقوق متوهجة تتحرك ببطء فوق صخر غامق (تشويش يتحرك في العالم).", b); }
  { Bld b; int wp = b.add("WorldPosition", 0, 40), tm = b.add("Time", 0, 160), s1 = b.add("Constant3Vector", 0, 250, {{"Value", {0.35, 0.0, 0.25}}}), s2 = b.add("Constant3Vector", 0, 350, {{"Value", {-0.25, 0.0, 0.3}}});
    int m1 = b.add("Multiply", 180, 200), m2 = b.add("Multiply", 180, 320), p1 = b.add("Add", 330, 60), p2 = b.add("Subtract", 330, 200);
    int n1 = b.add("Noise", 480, 60, {{"Scale", 1.3}, {"Octaves", 3}}), n2 = b.add("Noise", 480, 200, {{"Scale", 1.7}, {"Octaves", 3}});
    int r1 = b.add("RemapValueRange", 640, 60, {{"OutMin", -0.45}, {"OutMax", 0.45}}), r2 = b.add("RemapValueRange", 640, 220, {{"OutMin", -0.45}, {"OutMax", 0.45}}), nm = b.add("MakeFloat3", 820, 120, {{"B", 1.0}}), nn = b.add("Normalize", 960, 120);
    int fr = b.add("Fresnel", 640, 420, {{"Exponent", 4.0}}), deep = b.add("Constant3Vector", 640, 520, {{"Value", {0.02, 0.09, 0.13}}}), sh = b.add("Constant3Vector", 640, 620, {{"Value", {0.2, 0.42, 0.48}}}), lc = b.add("Lerp", 860, 520);
    int rg = b.add("Constant", 860, 680, {{"Value", 0.04}}), op = b.add("Lerp", 860, 760, {{"A", 0.75}, {"B", 1.0}});
    b.link(tm, "Result", m1, "A"); b.link(s1, "RGB", m1, "B"); b.link(tm, "Result", m2, "A"); b.link(s2, "RGB", m2, "B"); b.link(wp, "Result", p1, "A"); b.link(m1, "Result", p1, "B"); b.link(wp, "Result", p2, "A"); b.link(m2, "Result", p2, "B");
    b.link(p1, "Result", n1, "Position"); b.link(p2, "Result", n2, "Position"); b.link(n1, "Result", r1, "Value"); b.link(n2, "Result", r2, "Value"); b.link(r1, "Result", nm, "R"); b.link(r2, "Result", nm, "G"); b.link(nm, "Result", nn, "X");
    b.link(deep, "RGB", lc, "A"); b.link(sh, "RGB", lc, "B"); b.link(fr, "Result", lc, "Alpha"); b.link(fr, "Result", op, "Alpha");
    b.g.node(b.out)->x = 1140; b.o(lc, "Result", "BaseColor"); b.o(nn, "Result", "Normal"); b.o(rg, "Result", "Roughness"); b.o(op, "Result", "Opacity");
    put("Water", "Water", "ماء", "See-through water with moving ripples (two noises make the bumps) and brighter edges (Fresnel).", "ماء شفاف بتموجات تتحرك (تشويشين يسوون النتوءات) وأطراف أفتح (فرينل).", b, "Translucent", false, 0.85f); }
  { Bld b; int c = b.add("VectorParameter", 0, 40, {{"Name", "Color"}, {"Value", {0.1, 0.7, 1.0}}}), fr = b.add("Fresnel", 0, 180, {{"Exponent", 2.5}, {"BaseReflectFraction", 0.05}});
    int wp = b.add("WorldPosition", 0, 320), bk = b.add("BreakOutFloat4", 160, 320), tm = b.add("Time", 160, 450, {{"Speed", 0.6}}), ln = b.add("Multiply", 320, 320, {{"B", 18.0}}), sb = b.add("Subtract", 460, 360);
    int fc = b.add("Frac", 600, 360), st = b.add("Step", 740, 360, {{"Edge", 0.55}}), sm = b.add("Multiply", 880, 360, {{"B", 0.35}}), ad = b.add("Add", 880, 200), gl = b.add("Multiply", 1040, 120), k = b.add("ScalarParameter", 880, 40, {{"Name", "Glow"}, {"Value", 1.2}}), g2 = b.add("Multiply", 1180, 120);
    b.link(wp, "Result", bk, "Input"); b.link(bk, "G", ln, "A"); b.link(ln, "Result", sb, "A"); b.link(tm, "Result", sb, "B"); b.link(sb, "Result", fc, "X"); b.link(fc, "Result", st, "X"); b.link(st, "Result", sm, "A");
    b.link(fr, "Result", ad, "A"); b.link(sm, "Result", ad, "B"); b.link(c, "RGB", gl, "A"); b.link(ad, "Result", gl, "B"); b.link(gl, "Result", g2, "A"); b.link(k, "Result", g2, "B");
    b.g.node(b.out)->x = 1360; b.o(g2, "Result", "EmissiveColor");
    put("Hologram", "Hologram", "هولوجرام", "A see-through glowing shell: bright edges and lines that run up it. Glow and Color are parameters.", "غلاف متوهج شفاف: أطراف مضيئة وخطوط تمشي لفوق. Glow و Color معاملات.", b, "Additive", true); }
  { Bld b; int c = b.add("VectorParameter", 0, 40, {{"Name", "Color"}, {"Value", {1.0, 0.45, 0.1}}}), k = b.add("ScalarParameter", 0, 180, {{"Name", "Glow"}, {"Value", 3.0}}), tm = b.add("Time", 0, 280);
    int sn = b.add("Sine", 160, 280, {{"Period", 1.5}}), rm = b.add("RemapValueRange", 320, 280, {{"InMin", -1.0}, {"InMax", 1.0}, {"OutMin", 0.25}, {"OutMax", 1.0}}), m1 = b.add("Multiply", 320, 100), m2 = b.add("Multiply", 500, 160);
    b.link(tm, "Result", sn, "X"); b.link(sn, "Result", rm, "Value"); b.link(c, "RGB", m1, "A"); b.link(k, "Result", m1, "B"); b.link(m1, "Result", m2, "A"); b.link(rm, "Result", m2, "B");
    b.g.node(b.out)->x = 720; b.o(c, "RGB", "BaseColor"); b.o(m2, "Result", "EmissiveColor");
    put("Pulse", "Pulsing Glow", "توهج نابض", "Glows brighter and dimmer like a heartbeat (Sine of Time). Glow, Color: parameters.", "يضوي ويخفت مثل نبض القلب (Sine للوقت). Glow و Color معاملات.", b); }
  { Bld b; int wp = b.add("WorldPosition", 0, 40), op = b.add("ObjectPosition", 0, 160), tm = b.add("Time", 0, 280, {{"Speed", 1.6}});
    int dh = b.add("Subtract", 180, 100), bk = b.add("BreakOutFloat4", 320, 100), bw = b.add("BreakOutFloat4", 180, 0), ph = b.add("Add", 460, 240), sn = b.add("Sine", 600, 240, {{"Period", 6.2831853}}), cs = b.add("Cosine", 600, 340, {{"Period", 4.7}});
    int h = b.add("Saturate", 460, 100), k = b.add("ScalarParameter", 460, 0, {{"Name", "Sway"}, {"Value", 0.15}}), hk = b.add("Multiply", 600, 60), mx = b.add("Multiply", 760, 200), mz = b.add("Multiply", 760, 320, {{"B", 0.5}}), mz2 = b.add("Multiply", 900, 320);
    int mk = b.add("MakeFloat3", 1040, 220), col = b.add("Constant3Vector", 1040, 40, {{"Value", {0.3, 0.55, 0.18}}});
    b.link(wp, "Result", dh, "A"); b.link(op, "Result", dh, "B"); b.link(dh, "Result", bk, "Input"); b.link(bk, "G", h, "X"); b.link(h, "Result", hk, "A"); b.link(k, "Result", hk, "B");
    b.link(wp, "Result", bw, "Input"); b.link(bw, "R", ph, "A"); b.link(tm, "Result", ph, "B"); b.link(ph, "Result", sn, "X"); b.link(ph, "Result", cs, "X");
    b.link(sn, "Result", mx, "A"); b.link(hk, "Result", mx, "B"); b.link(cs, "Result", mz, "A"); b.link(mz, "Result", mz2, "A"); b.link(hk, "Result", mz2, "B"); b.link(mx, "Result", mk, "R"); b.link(mz2, "Result", mk, "B");
    b.g.node(b.out)->x = 1240; b.o(mk, "Result", "WorldPositionOffset"); b.o(col, "RGB", "BaseColor");
    put("Wind", "Wind Sway", "تمايل مع الريح", "Sways in the wind, more the higher above the actor's pivot (plants, flags, trees). The vertices move (World Position Offset), the shadow too.",
        "يتمايل مع الريح، أكثر كل ما ارتفع عن نقطة ارتكاز الممثل (نباتات، أعلام، أشجار). النقاط نفسها تتحرك والظل معها.", b); }
  { Bld b; int wp = b.add("WorldPosition", 0, 40), nz = b.add("Noise", 160, 40, {{"Scale", 2.5}, {"Octaves", 4}}), d = b.add("ScalarParameter", 160, 180, {{"Name", "Dissolve"}, {"Value", 0.35}});
    int sb = b.add("Subtract", 340, 80), ad = b.add("Add", 480, 80, {{"B", 0.5}}), ed = b.add("SmoothStep", 480, 220, {{"Min", 0.0}, {"Max", 0.06}}), om = b.add("OneMinus", 620, 220);
    int hot = b.add("Constant3Vector", 620, 340, {{"Value", {1.0, 0.5, 0.1}}}), gl = b.add("Multiply", 780, 260, {{"B", 1.0}}), g2 = b.add("Multiply", 920, 260, {{"B", 12.0}}), col = b.add("Constant3Vector", 780, 40, {{"Value", {0.55, 0.55, 0.6}}});
    b.link(wp, "Result", nz, "Position"); b.link(nz, "Result", sb, "A"); b.link(d, "Result", sb, "B"); b.link(sb, "Result", ad, "A"); b.link(sb, "Result", ed, "X"); b.link(ed, "Result", om, "X");
    b.link(hot, "RGB", gl, "A"); b.link(om, "Result", gl, "B"); b.link(gl, "Result", g2, "A");
    b.g.node(b.out)->x = 1120; b.o(ad, "Result", "OpacityMask"); b.o(g2, "Result", "EmissiveColor"); b.o(col, "RGB", "BaseColor");
    put("Dissolve", "Dissolve", "ذوبان (تلاشي)", "Burns away in holes with a glowing edge: raise the Dissolve parameter from 0 to 1 (Set Scalar Parameter) to make an actor vanish.",
        "يتلاشى بثقوب لها حافة متوهجة: ارفع معامل Dissolve من 0 إلى 1 (Set Scalar Parameter) عشان يختفي الممثل.", b, "Masked"); }
  { Bld b; int ck = b.add("Checker", 300, 40, {{"Scale", 4.0}}), tc = b.add("TexCoord", 60, 40, {{"UTiling", 2.0}, {"VTiling", 2.0}});
    b.link(tc, "Result", ck, "UV"); b.o(ck, "Result", "BaseColor");
    put("Checker", "Checker (grid)", "مربعات (شبكة)", "A chess board: for measuring, prototypes, testing UVs.", "رقعة شطرنج: للقياس والنماذج الأولية واختبار الـ UV.", b); }
  { Bld b; int tc = b.add("TexCoord", 0, 120), bc = b.add("TextureSample", 220, 0), nm = b.add("TextureSample", 220, 260, {{"SamplerType", "Normal"}}), rg = b.add("TextureSample", 220, 520, {{"SamplerType", "Linear"}});
    int tint = b.add("VectorParameter", 460, 0, {{"Name", "Tint"}, {"Value", {1.0, 1.0, 1.0}}}), mul = b.add("Multiply", 640, 40);
    b.link(tc, "Result", bc, "UVs"); b.link(tc, "Result", nm, "UVs"); b.link(tc, "Result", rg, "UVs"); b.link(bc, "RGB", mul, "A"); b.link(tint, "RGB", mul, "B");
    b.o(mul, "Result", "BaseColor"); b.o(nm, "RGB", "Normal"); b.o(rg, "G", "Roughness");
    put("Textured", "Textured (colour, normal, roughness pictures)", "بصور (لون، نورمال، خشونة)", "Pick your pictures in the three Texture Sample nodes (drop them from the Content Browser). Tint: a parameter.",
        "اختر صورك في عقد Texture Sample الثلاث (اسحبها من متصفح المحتوى). Tint معامل.", b); }
  return T; }
const MgTemplate* mgTemplate(const std::string& id) { for (auto& t : mgTemplates()) if (t.id == id) return &t; return nullptr; }

// ---- the compiler
static const char* MG_LIB = R"(struct MgIn { vec3 P; vec3 N; vec2 uv; vec4 col; vec2 scr; };
struct MgOut { vec3 base; float opacity; float metal; float rough; vec3 emis; vec3 nrm; bool hasN; float ao; float mask; };
float mgH3(vec3 p){ p = fract(p * 0.3183099 + vec3(0.1, 0.2, 0.3)); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float mgNoise(vec3 x){ vec3 i = floor(x), f = fract(x); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(mgH3(i), mgH3(i + vec3(1,0,0)), f.x), mix(mgH3(i + vec3(0,1,0)), mgH3(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(mgH3(i + vec3(0,0,1)), mgH3(i + vec3(1,0,1)), f.x), mix(mgH3(i + vec3(0,1,1)), mgH3(i + vec3(1,1,1)), f.x), f.y), f.z); }
float mgFbm(vec3 p, float oct){ float a = 0.5, s = 0.0, n = 0.0; for(int i = 0; i < 8; i++){ if(float(i) >= oct) break; s += a * mgNoise(p); n += a; p = p * 2.03 + vec3(17.1, 3.7, 9.2); a *= 0.5; } return n > 0.0 ? s / n : 0.0; }
float mgVoronoi(vec3 p){ vec3 i = floor(p), f = fract(p); float d = 8.0;
  for(int z = -1; z <= 1; z++) for(int y = -1; y <= 1; y++) for(int x = -1; x <= 1; x++){ vec3 g = vec3(float(x), float(y), float(z)); vec3 o = vec3(mgH3(i + g), mgH3(i + g + 19.1), mgH3(i + g + 47.7)); d = min(d, length(g + o - f)); }
  return d; }
vec3 mgRgb2Hsv(vec3 c){ vec4 K = vec4(0.0, -1.0 / 3.0, 2.0 / 3.0, -1.0); vec4 p = mix(vec4(c.bg, K.wz), vec4(c.gb, K.xy), step(c.b, c.g)); vec4 q = mix(vec4(p.xyw, c.r), vec4(c.r, p.yzx), step(p.x, c.r));
  float d = q.x - min(q.w, q.y); float e = 1.0e-10; return vec3(abs(q.z + (q.w - q.y) / (6.0 * d + e)), d / (q.x + e), q.x); }
vec3 mgHsv2Rgb(vec3 c){ vec3 p = abs(fract(c.xxx + vec3(1.0, 2.0 / 3.0, 1.0 / 3.0)) * 6.0 - 3.0); return c.z * mix(vec3(1.0), clamp(p - 1.0, 0.0, 1.0), c.y); }
vec3 mgHueShift(vec3 c, float s){ vec3 h = mgRgb2Hsv(max(c, vec3(0.0))); h.x = fract(h.x + s); return mgHsv2Rgb(h); }
vec2 mgRotate(vec2 uv, vec2 c, float a){ float s = sin(a), k = cos(a); uv -= c; return vec2(k * uv.x - s * uv.y, s * uv.x + k * uv.y) + c; }
vec4 mgTriplanar(sampler2D t, vec3 P, vec3 N, float size){ vec3 w = pow(abs(N), vec3(4.0)); w /= max(w.x + w.y + w.z, 1e-5); vec3 q = P / max(size, 1e-3);
  return texture(t, vec2(q.z, -q.y)) * w.x + texture(t, q.xz) * w.y + texture(t, vec2(q.x, -q.y)) * w.z; }
)";
std::shared_ptr<MgCompiled> mgCompile(const MatGraph& g) {
  auto C = std::make_shared<MgCompiled>(); MgGen G(g, *C);
  const MgNode* outN = g.output();
  if (!outN) { C->msgs.push_back({0, true, "no Material Output node", "ما فيه عقدة مخرج المادة"}); return C; }
  G.need = [&](int id) -> bool {
    if (G.done.count(id)) return true;
    const MgNode* n = g.node(id); if (!n) return false;
    if (G.visiting.count(id)) { G.node = n; G.err("a loop: this node's wires come back to it", "حلقة: أسلاك هذي العقدة ترجع لها"); return false; }
    const MgEntry* e = entry(n->type); if (!e || !e->gen) { G.node = n; G.err("unknown node " + n->type, "عقدة غير معروفة " + n->type); return false; }
    G.visiting.insert(id); const MgNode* save = G.node; G.node = n; e->gen(G); G.node = save; G.visiting.erase(id); G.done.insert(id); return true; };
  // the surface (pixel shader), then the vertices' movement (vertex shader): each with only the nodes it uses
  struct Root { const char* pin; const char* dst; int n; };
  static const Root RS[] = {{"BaseColor", "O.base", 3}, {"Metallic", "O.metal", 1}, {"Roughness", "O.rough", 1}, {"EmissiveColor", "O.emis", 3}, {"Opacity", "O.opacity", 1},
    {"OpacityMask", "O.mask", 1}, {"Normal", "O.nrm", 3}, {"AmbientOcclusion", "O.ao", 1}};
  std::string fs;
  for (auto& r : RS) { G.node = outN; if (!G.linked(r.pin)) continue; MgVal v = G.in(r.pin); G.node = outN; fs += G.body; G.body.clear(); fs += "  " + std::string(r.dst) + " = " + G.cast(v, r.n) + ";\n"; if (std::string(r.pin) == "Normal") fs += "  O.hasN = true;\n"; }
  G.done.clear(); G.vals.clear(); G.tmp = 1000;   // the vertex shader works the nodes out again (its own copies)
  std::string vs; G.node = outN;
  if (G.linked("WorldPositionOffset")) { MgVal v = G.in("WorldPositionOffset"); G.node = outN; vs = G.body + "  return " + G.cast(v, 3) + ";\n"; C->wpo = true; } else vs = "  return vec3(0.0);\n";
  G.body.clear();
  std::string decl = MG_LIB; decl += "uniform vec4 uMgK[" + std::to_string(std::max<size_t>(1, C->k.size())) + "];\n";
  for (size_t i = 0; i < C->tex.size(); i++) decl += "uniform sampler2D uMgT" + std::to_string(i) + ";\n";
  C->decl = decl; C->fs = "void mgSurface(MgIn I, inout MgOut O){\n" + fs + "}\n"; C->vs = "vec3 mgOffset(MgIn I){\n" + vs + "}\n";
  C->key = std::hash<std::string>()(C->decl + C->fs + C->vs);
  { std::vector<MgMessage> u; for (auto& m : C->msgs) { bool dup = false; for (auto& x : u) dup |= x.node == m.node && x.en == m.en; if (!dup) u.push_back(m); } C->msgs = u; }
  C->ok = true; for (auto& m : C->msgs) if (m.error) C->ok = false;
  return C; }
}
