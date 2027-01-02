// الوردية 13 · SHIFT 13 — a rules horror game on Premium Engine (C++). Three night shifts, midnight to six, alone in an
// all-night store on the old highway. Thirteen rules on the wall behind the counter. Follow them, and you get paid.
#include <SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl2.h>
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>
#include <memory>
#include <sstream>
#include <string>
#include <vector>
#include "app.h"
#include "arabic.h"
#include "gl.h"
#include "renderer.h"
#include "ui_style.h"
#include "store.h"
#include "people.h"
#include "sound.h"
#include "tex.h"
#include "net.h"
#include "cloud.h"

#ifndef S13_VERSION
#define S13_VERSION "00.00.01"
#endif

namespace tlr {
static std::string g_data;
std::string dataDir() { return g_data; }
std::vector<std::string> localIPs();
bool upnpOpen(int port, std::string& publicIP, std::string& err);
void upnpClose();
}
using namespace tlr;

namespace {
constexpr float PI = 3.14159265f;
// ---------------------------------------------------------------- settings
struct Settings { int quality = 1; float sens = 1, volume = .9f, fov = 85, bright = 0; bool motionBlur = true, invertY = false; };
std::string g_pref;
void loadSettings(Settings& s) { std::ifstream f(g_pref + "settings.txt"); std::string k; while (f >> k) { if (k == "quality") f >> s.quality; else if (k == "sens") f >> s.sens; else if (k == "volume") f >> s.volume; else if (k == "fov") f >> s.fov; else if (k == "mblur") f >> s.motionBlur; else if (k == "invertY") f >> s.invertY; else if (k == "bright") f >> s.bright; }
  s.quality = std::clamp(s.quality, 0, 2); s.sens = std::clamp(s.sens, .2f, 3.f); s.volume = std::clamp(s.volume, 0.f, 1.f); s.fov = std::clamp(s.fov, 70.f, 110.f); s.bright = std::clamp(s.bright, -1.f, 1.5f); }
void saveSettings(const Settings& s) { std::ofstream f(g_pref + "settings.txt"); f << "quality " << s.quality << "\nsens " << s.sens << "\nvolume " << s.volume << "\nfov " << s.fov << "\nmblur " << s.motionBlur << "\ninvertY " << s.invertY << "\nbright " << s.bright << "\n"; }
void applyQuality(pge::Renderer& R, int q) {
  R.applyPreset(q); auto& Q = R.quality; Q.atmoSky = false; Q.clouds = false; Q.rtgi = false;
  if (q == 0) { Q.aa = pge::Renderer::AA_FXAA; Q.msaa = 0; }
  else if (q == 1) { Q.aa = pge::Renderer::AA_TAA; Q.msaa = 0; Q.ssgiRays = 6; Q.shadowDistance = 50; Q.giProbes = 256; Q.giBudgetMs = 1.5f; }
  else { Q.aa = pge::Renderer::AA_TAA; Q.msaa = 0; Q.ssgiRays = 8; Q.shadowDistance = 70; Q.giProbes = 384; Q.giBudgetMs = 2.f; Q.lodScale = 1.4f; Q.aoRadius = .7f; Q.bloomAmount = .06f; } }

ImFont* fontBody() { if (ImFont* f = pge::gameFont("body")) return f; return ImGui::GetIO().Fonts->Fonts[0]; }
ImFont* fontTitle() { if (ImFont* f = pge::gameFont("title")) return f; return fontBody(); }
ImFont* fontMono() { if (ImFont* f = pge::gameFont("mono")) return f; return fontBody(); }
ImU32 rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
ImVec2 text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const std::string& s, float align = 0, bool shadow = true) {
  const std::string v = pge::visualText(s); const ImVec2 ts = f->CalcTextSizeA(size, FLT_MAX, 0, v.c_str()); p.x -= ts.x * align;
  if (shadow) dl->AddText(f, size, {p.x + size * .06f, p.y + size * .06f}, rgba(0, 0, 0, (int)(((col >> 24) & 255) * .8f)), v.c_str());
  dl->AddText(f, size, p, col, v.c_str()); return ts; }
// several lines, right to left, wrapped to a width (chars: how many letters show yet, for typing)
float paragraph(ImDrawList* dl, ImFont* f, float size, ImVec2 p, float width, ImU32 col, const std::string& s, size_t chars = std::string::npos, float lh = 1.55f) {
  std::vector<std::string> lines; std::stringstream ss(s); std::string para; size_t used = 0;
  while (std::getline(ss, para)) { std::string cur; std::stringstream ws(para); std::string w;
    while (ws >> w) { const std::string t = cur.empty() ? w : cur + " " + w; if (f->CalcTextSizeA(size, FLT_MAX, 0, pge::visualText(t).c_str()).x > width && !cur.empty()) { lines.push_back(cur); cur = w; } else cur = t; }
    lines.push_back(cur); }
  float y = p.y;
  for (auto& l : lines) { std::string show = l; if (chars != std::string::npos) {
      size_t n = 0, i = 0; while (i < l.size() && used + n < chars) { unsigned char c = l[i]; i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; n++; } show = l.substr(0, i); used += n; if (show.empty() && i < l.size()) break; }
    text(dl, f, size, {p.x, y}, col, show, 1); y += size * lh; if (chars != std::string::npos && show.size() < l.size()) break; }
  return y; }
size_t letters(const std::string& s) { size_t n = 0; for (size_t i = 0; i < s.size();) { unsigned char c = s[i]; i += c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : 4; if (c != '\n') n++; } return n; }
std::string clockStr(float m) { const int t = (int)m; char b[16]; std::snprintf(b, sizeof b, "%02d:%02d", (t / 60) % 24 == 0 ? 0 : (t / 60) % 24, t % 60); return b; }

// ---------------------------------------------------------------- the rules (on the wall behind the counter)
const char* RULES[13] = {
  "دوامك من 12:00 بالليل لين 6:00 الصبح. لا تطلع من البقالة قبل الساعة 6، مهما صار برا.",
  "أول ما تبدأ الوردية، سكّر باب المخزن وقفّله بالمفتاح [R]. لا تفتحه لين الصبح.",
  "الأنوار لازم تبقى شغّالة. إذا طفت، روح غرفة الكهرباء ورجّع القاطع. لا تبقى في الظلام.",
  "إذا دخل زبون وما طلع في شاشة الكاميرات، لا تحاسبه ولا تطالع في وجهه. انزل ورا الكاونتر [Ctrl] لين يطلع.",
  "إذا طلب منك أحد «ماي بارد من الثلاجة الأخيرة»، قل له: خلصت.",
  "الثلاجة رقم 4 لازم تبقى مسكّرة. إذا لقيتها مفتوحة، سكّرها بدون ما تطالع داخلها.",
  "الساعة 3:00 بالضبط، وقف ورا الكاونتر ولا تتحرك لين 3:05.",
  "إذا رنّ تلفون المحل، رد عليه. إذا سمعت صوتك أنت، سكّر الخط على طول.",
  "أبو ناصر ما يجي بالليل أبداً. إذا أحد دق الباب الخلفي وقال إنه هو، لا تفتح.",
  "كل زبون لازم تحاسبه على الكاشير قبل لا يطلع. ثلاثة زباين يطلعون بدون حساب، وتنطرد.",
  "بعد الساعة 2:00، لا تطالع في المراية اللي في الممر.",
  "إذا شفت طفل واقف برا عند الزجاج بعد الساعة 4، طفّ نور الواجهة لين يختفي. لا تكلمه.",
  "إذا لقيت قاعدة زيادة مكتوبة بخط يدك، لا تصدقها."};
const char* RULE14 = "الساعة 5:30 افتح باب المخزن وخذ الظرف اللي على الجدار. هو لك.";
const char* DEATH[14] = {"",
  "طلعت قبل الساعة 6. الطريق كان فاضي… لين صار مو فاضي.", "باب المخزن ما كان مقفول. اللي كان جوّا طلع.", "بقيت في الظلام. والظلام ما كان فاضي.",
  "حاسبت شي ما له صورة في الكاميرات، أو طالعت في وجهه.", "جبت له الماي من الثلاجة الأخيرة. ما كان عطشان.", "طالعت داخل الثلاجة رقم 4، أو خلّيتها مفتوحة.",
  "تحرّكت الساعة 3. سمعك.", "ما سكّرت الخط لما سمعت صوتك، أو ما رديت.", "فتحت الباب الخلفي. أبو ناصر ما يجي بالليل.", "",
  "طالعت في المراية بعد الساعة 2. اللي فيها طالعك.", "ما طفّيت نور الواجهة، أو كلّمت الطفل.", "صدّقت القاعدة اللي بخط يدك."};

const char* INTRO[3] = {
  "اسمي فيصل. عمري 29 سنة، وعلي ديون أكبر من أي راتب.\n\nلقيت إعلان في قروب وظايف: «مطلوب موظف وردية ليلية — بقالة الواحة 24، الطريق القديم. ألف ريال في الليلة، كاش. بشرط واحد: تتبع القواعد.»\n\nاتصلت. رد علي رجل صوته كبير، قال اسمه أبو ناصر: «الوردية من 12 لين 6. القواعد في ورقة على الجدار ورا الكاونتر. اقرأها كلها، واتبعها حرف حرف. ولا تسأل ليش.»\n\nالليلة أول ليلة.",
  "الليلة الثانية.\n\nأمس لما طلعت الشمس، دخل أبو ناصر وحط ألف ريال على الكاونتر. ما سألني وش صار. كأنه يعرف.\n\nقبل لا يطلع قال: «الليلة زحمة شوي. انتبه للمراية.»\n\nما فهمت قصده. بس قريت القواعد مرة ثانية.",
  "الليلة الثالثة. الأخيرة.\n\nأبو ناصر قال إن اللي يكمّل ثلاث ليالي ياخذ مكافأة. قلت له: كم واحد كمّلها قبلي؟\n\nسكت شوي، وقال: «أنت الموظف رقم 13.»\n\nالورقة على الجدار شكلها أقدم من أمس. وفيه مكان فاضي تحت آخر قاعدة."};
const char* DAWN[3] = {
  "الساعة 6:00.\n\nالشمس طلعت على الطريق، والمحل صار مجرد بقالة عادية.\n\nدخل أبو ناصر، حط ألف ريال على الكاونتر، وطالع في ورقة القواعد… وبعدين فيني.\n\n«زين. تعال الليلة.»",
  "الساعة 6:00.\n\nيدي ترجف وأنا أعدّ الفلوس. ألفين ريال في ليلتين.\n\nأبو ناصر طالع في المراية اللي في الممر وقال بصوت واطي: «ما طالعت فيها. زين.»\n\nسألته: وش اللي فيها؟ قال: «اللي كان قبلك.»",
  "الساعة 6:00.\n\nطلعت الشمس، ودخل أبو ناصر. هالمرة ما حط فلوس على الكاونتر.\n\nحط مفتاح.\n\n«مبروك. أنت أول واحد يكمّل من 13.» ومد لي قلم. «من بكرة، أنت اللي تكتب القواعد.»\n\nطالعت في الورقة. تحت القاعدة 13، كان مكتوب بخط يدي:\n«لا تصدّق أبو ناصر.»"};

// ---------------------------------------------------------------- the nights: what comes when (game minutes after midnight)
enum EvT { E_CUST, E_GHOST, E_WATER, E_PHONE, E_BLACKOUT, E_FRIDGE, E_KNOCK, E_CHILD, E_FREEZEWARN, E_FREEZE, E_RULE14, E_WHISPER, E_STORAGE };
struct Ev { float at; int type, arg; };
const std::vector<Ev> NIGHTS[3] = {
  {{12, E_CUST, 1}, {30, E_STORAGE, 0}, {38, E_CUST, 2}, {60, E_PHONE, 0}, {75, E_CUST, 3}, {105, E_CUST, 4}, {120, E_BLACKOUT, 0}, {150, E_CUST, 5}, {190, E_GHOST, 6}, {225, E_CUST, 7}, {260, E_CUST, 8}, {295, E_CUST, 9}, {328, E_CUST, 10}},
  {{10, E_CUST, 11}, {30, E_STORAGE, 0}, {40, E_PHONE, 1}, {55, E_CUST, 12}, {85, E_CUST, 13}, {100, E_WATER, 14}, {140, E_FRIDGE, 0}, {165, E_CUST, 15}, {200, E_CUST, 16}, {220, E_KNOCK, 0}, {255, E_CUST, 17},
   {270, E_BLACKOUT, 0}, {290, E_GHOST, 18}, {320, E_CUST, 19}, {340, E_CUST, 20}},
  {{15, E_CUST, 21}, {30, E_STORAGE, 0}, {45, E_CUST, 22}, {60, E_PHONE, 2}, {82, E_CUST, 23}, {110, E_CUST, 24}, {130, E_BLACKOUT, 0}, {150, E_GHOST, 25}, {176, E_FREEZEWARN, 0}, {180, E_FREEZE, 0},
   {200, E_CUST, 26}, {220, E_FRIDGE, 0}, {250, E_CHILD, 0}, {275, E_CUST, 27}, {300, E_RULE14, 0}, {312, E_CUST, 28}, {330, E_WHISPER, 0}, {342, E_CUST, 29}}};
// the phone calls: who, what; the third has your own voice
struct Line { const char* who; const char* say; };
const std::vector<Line> CALLS[3] = {
  {{"أبو ناصر", "هلا فيصل. أول ليلة؟"}, {"أبو ناصر", "ما راح أطوّل. القواعد على الجدار ورا الكاونتر. قريتها؟"}, {"أبو ناصر", "اقرأها مرة ثانية. وإذا طفت الكهرباء… لا تنتظر. غرفة الكهرباء في الممر الخلفي."}, {"أبو ناصر", "الله يحفظك."}},
  {{"أبو ناصر", "فيصل. الليلة بيجيك واحد يطلب ماي."}, {"أبو ناصر", "وبعدين… إذا سمعت دق على الباب الخلفي، وسمعت صوتي…"}, {"أبو ناصر", "…فهذا مو أنا. أنا الحين في البيت. فاهم؟"}},
  {{"…", "…"}, {"فيصل؟", "فيصل. اسمعني. هذا أنا."}, {"فيصل؟", "أنت. أنا أنت. لا تسكّر."}, {"فيصل؟", "الورقة تكذب. الساعة خمس ونص افتح المخزن. الظرف فيه كل شي…"}}};

enum State { ST_BOOT, ST_MENU, ST_INTRO, ST_PLAY, ST_RULES, ST_CCTV, ST_TALK, ST_PAUSE, ST_DEAD, ST_DAWN, ST_END, ST_FIRED, ST_LOBBY };
struct Player { glm::vec3 pos{6.2f, 0, 2.2f}, vel{0}; float yaw = -PI / 2 + .3f, pitch = -.1f, stam = 1; bool crouch = false, torch = false; float crouchK = 0, bob = 0, bobSide = 1; int lastStep = 0; };
// everything a night is: copied whole for the hourly checkpoint (a death takes you back to the last full hour)
struct Night {
  int n = 0; float clock = 0; int served = 0, missed = 0; std::vector<char> fired; Player P;
  bool ring = false; int call = -1; float ringT = 0; float blackT = -1; int ghost = -1; float ghostCrouch = 0, stare = 0; float fridgeT = -1, fridgeLook = 0; float knockT = -1, knockNext = 0; int knockLine = 0;
  float childT = -1, childDark = 0; float freezeT = -1; float mirrorT = 0; bool storageChecked = false; float whisperT = -1; int waterStep = 0;
  std::vector<Person> people; std::vector<Door> doors; bool power = true, front = true, rule14 = false;
};
}  // namespace

int main(int argc, char** argv) {
  int winW = 1600, winH = 900; bool windowed = false; std::string drive; int qualityArg = -1;
  for (int i = 1; i < argc; i++) { std::string a = argv[i]; auto next = [&]() { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
    if (a == "--windowed") windowed = true; else if (a == "--size") { const std::string v = next(); std::sscanf(v.c_str(), "%dx%d", &winW, &winH); windowed = true; } else if (a == "--drive") drive = next();
    else if (a == "--quality") qualityArg = std::atoi(next().c_str()); }
  { char* bp = SDL_GetBasePath(); const std::string base = bp ? bp : "./"; if (bp) SDL_free(bp);
    for (std::string d : {base + "data", base + "../data", base + "../../games/shift13-cpp/data", std::string("games/shift13-cpp/data"), std::string("data")}) if (std::filesystem::exists(d + "/fonts/VT323.ttf")) { g_data = d; break; } }
  std::string assets; { char* bp = SDL_GetBasePath(); const std::string base = bp ? bp : "./"; if (bp) SDL_free(bp);
    for (std::string d : {base + "assets", base + "../assets", base + "../../native/assets", std::string("native/assets"), std::string("assets")}) if (std::filesystem::exists(d + "/Characters/Mannequin.glb")) { assets = d; break; } }
  if (char* pp = SDL_GetPrefPath("Premium Studio", "SHIFT 13")) { g_pref = pp; SDL_free(pp); }
  Settings set; loadSettings(set); if (qualityArg >= 0) set.quality = std::clamp(qualityArg, 0, 2);
  pge::AppWindow AW; if (!pge::openWindow(AW, "الوردية 13 · SHIFT 13", winW, winH, false, false, !windowed && drive.empty())) return 1;
  pge::requestGameFont("body", {g_data + "/fonts/IBMPlexSansArabic-600.ttf"});
  pge::requestGameFont("title", {g_data + "/fonts/Lalezar-latin.ttf", g_data + "/fonts/Lalezar-ar.ttf"});
  pge::requestGameFont("mono", {g_data + "/fonts/VT323.ttf", g_data + "/fonts/IBMPlexSansArabic-500.ttf"});
  pge::Renderer R; R.init(); applyQuality(R, set.quality);
  texInit(set.quality == 0 ? 256 : set.quality == 1 ? 512 : 1024);
  Store store; store.build();
  Sound snd; snd.init(); snd.volume(set.volume);
  People PP; PP.init(assets + "/Characters/Mannequin.glb");

  State state = drive.empty() ? ST_BOOT : ST_MENU; float stT = 0, t = 0; bool locked = false, running = true;
  Night G; Night check; Player& P = G.P; (void)P;
  int menuSel = 0, setOpen = 0, pauseSel = 0, deadSel = 0, cam = 0; int deathRule = 0; float deathT = 0; std::string toast, sub; float toastT = 0, subT = 0; float scareT = 40, shake = 0;
  std::vector<Line> talk; int talkAt = 0, talkKind = 0; float talkT = 0; int talkChoice = -1;   // talkKind: 1 a call · 2 the water · 3 your own voice
  const float RATE = std::getenv("S13_FAST") ? (float)std::atof(std::getenv("S13_FAST")) : .5f;   // game minutes a second (12 real minutes a night)
  const std::string progFile = g_pref + "progress.txt";
  auto progress = [&]() { std::ifstream f(progFile); int n = 0; std::string k; if (f >> k >> n && k == "night") return std::clamp(n, 0, 3); return 0; };
  auto saveProgress = [&](int n) { std::ofstream f(progFile); f << "night " << n << "\n"; };
  auto lockMouse = [&](bool on) { locked = on && drive.empty(); SDL_SetRelativeMouseMode(locked ? SDL_TRUE : SDL_FALSE); };
  auto say = [&](const std::string& s, float sec = 3.f) { toast = s; toastT = sec; };
  auto voice = [&](const std::string& s, float sec = 4.f) { sub = s; subT = sec; };
  auto snapshot = [&]() { G.people = PP.v; G.doors = store.doors; G.power = store.power; G.front = store.front; G.rule14 = store.rule14; check = G; };
  auto restore = [&](const Night& S) { G = S; PP.v = G.people; store.doors = G.doors; store.power = G.power; store.front = G.front; store.rule14 = G.rule14; store.slide = 0; snd.ring(false); };
  auto startNight = [&](int n) { G = Night(); G.n = n; G.fired.assign(NIGHTS[n].size(), 0); store.reset(); PP.clear(); snd.ring(false); snapshot(); };
  int netModeEarly = 0; pge::Net* netP = nullptr; float* kSentP = nullptr;
  auto die = [&](int rule) { if (state == ST_DEAD) return; if (netModeEarly == 2) { if (t - *kSentP > 1) { *kSentP = t; netP->send("K " + std::to_string(rule), -1); } return; } deathRule = rule; deathT = 0; state = ST_DEAD; stT = 0; deadSel = 0; lockMouse(false); snd.play("scream", 1.f); snd.sting(); snd.ring(false); shake = 1.2f; };
  auto eyeH = [&]() { return 1.62f - G.P.crouchK * .72f; };
  // ---------------------------------------------------------------- online: one hosts the night (up to 10 in the store), the others join by address or on the same network
  pge::Net net; int netMode = 0; const int NET_PORT = 47790, NET_MAX = 10;   // netMode: 0 alone · 1 the host · 2 a player
  struct Remote { glm::vec3 pos{6.2f, 0, 2.2f}; float yaw = 0, pitch = 0; bool crouch = false, torch = false; Person av; };
  std::map<int, Remote> rem; float sendT = 0, kSentT = -10; std::string cues, joinErr; char ipBuf[64] = "127.0.0.1"; std::vector<std::string> myIPs;
  struct Wan { std::mutex m; std::string ip, msg; int state = 0; };   // the internet side: 0 not asked · 1 asking the router · 2 port open · 3 the router didn't
  auto wan = std::make_shared<Wan>();
  auto openWan = [wan, NET_PORT]() { { std::lock_guard<std::mutex> l(wan->m); wan->state = 1; wan->ip.clear(); wan->msg.clear(); }
    std::thread([wan, NET_PORT]() { std::string ip, err; const bool ok = upnpOpen(NET_PORT, ip, err);
      if (ip.empty()) { const pge::cloud::Http h = pge::cloud::request("GET", "https://api.ipify.org"); if (h.ok() && h.body.size() < 40) ip = h.body; }
      std::lock_guard<std::mutex> l(wan->m); wan->ip = ip; wan->state = ok ? 2 : 3; wan->msg = err; }).detach(); };
  auto myId = [&]() { return netMode ? net.id() : 0; };
  auto sayAll = [&](const std::string& s, float sec = 3.f) { say(s, sec); if (netMode == 1) net.send("M " + s, -1); };
  auto voiceAll = [&](const std::string& s, float sec = 4.f) { voice(s, sec); if (netMode == 1) net.send("V " + s, -1); };
  auto sayTo = [&](int who, const std::string& s) { if (who == myId()) say(s); else net.send("M " + s, who); };
  auto cue = [&](const char* name, float vol, const glm::vec3* at, float pitch = 1) { snd.play(name, vol, at, pitch); if (netMode == 1) { char b[160]; const glm::vec3 p = at ? *at : glm::vec3(-999); std::snprintf(b, sizeof b, "c %s %.2f %.2f %.2f %.2f %.2f\n", name, p.x, p.y, p.z, vol, pitch); cues += b; } };
  auto avatarOf = [&](int id) { Person q; q.kind = 0; q.line = id * 3 + 1; static const glm::vec3 C[10] = {{.1f, .45f, .25f}, {.2f, .3f, .6f}, {.6f, .15f, .12f}, {.55f, .5f, .15f}, {.4f, .2f, .5f}, {.15f, .5f, .55f}, {.6f, .35f, .15f}, {.3f, .3f, .32f}, {.7f, .7f, .68f}, {.5f, .25f, .35f}}; q.color = C[std::abs(id) % 10]; q.st = 5; PP.prep(q); return q; };
  auto posOf = [&](int who) { if (who == myId()) return G.P.pos; auto it = rem.find(who); return it != rem.end() ? it->second.pos : G.P.pos; };
  // a choice in a talk (the water, your own voice on the phone), whoever made it
  auto choice = [&](int who, int kind, int ch) {
    if (kind == 2) { if (ch == 0) die(5); else { G.waterStep = 1; const int c = PP.atCounter(); if (c >= 0) { G.served++; PP.leave(c); } voiceAll("…طيب.", 3); cue("beep", .3f, nullptr); } }
    else if (kind == 3) { if (ch == 1) die(8); else if (who == myId()) { snd.play("click", .6f); say("سكّرت الخط. يدي ترجف"); } } };
  // using something (E: type 1) or the storage room's lock (R: type 2), whoever did it (online the host does it for everyone)
  auto act = [&](int who, int type, int spot, int door, int child) {
    const glm::vec3 apos = posOf(who); const bool me = who == myId();
    auto startTalk = [&](int kind, int call) { if (me) { talk = kind == 2 ? std::vector<Line>{{"الزبون", "عندك ماي بارد؟"}, {"الزبون", "من الثلاجة الأخيرة. الخامسة. لازم تكون من الأخيرة."}} : CALLS[call]; talkAt = 0; talkKind = kind; talkT = 0; talkChoice = -1; state = ST_TALK; lockMouse(false); }
      else net.send(kind == 2 ? std::string("W") : "T " + std::to_string(call), who); };
    if (type == 2) { if (door < 0 || door >= (int)store.doors.size() || store.doors[door].kind != 1) return; Door& d = store.doors[door];
      if (d.target > .5f || d.open > .1f) sayTo(who, "سكّر الباب أول [E]"); else { d.locked = !d.locked; cue("clink", .6f, nullptr); sayTo(who, d.locked ? "قفّلت المخزن" : "فتحت القفل"); } return; }
    if (spot == Store::S_REGISTER) { const int c = PP.atCounter();
      if (c < 0) { if (me) snd.play("beep", .3f); sayTo(who, "ما فيه أحد عند الكاشير"); }
      else if (PP.v[c].kind == 1) die(4);
      else if (PP.v[c].kind == 2 && G.waterStep == 0) startTalk(2, 0);
      else { cue("beep", .5f, nullptr); G.served++; PP.v[c].served = true; PP.leave(c); sayTo(who, std::string("حاسبته. ") + ((PP.v[c].line % 3) == 0 ? "«شكراً، الله يعطيك العافية»" : (PP.v[c].line % 3) == 1 ? "«مشكور»" : "«تصبح على خير»")); } }
    else if (spot == Store::S_PHONE) { if (G.ring) { G.ring = false; cue("click", .5f, nullptr); startTalk(G.call == 2 ? 3 : 1, G.call); } else { if (me) snd.play("hiss", .15f); sayTo(who, "ما فيه أحد على الخط"); } }
    else if (spot == Store::S_MONITOR) { if (me) { state = ST_CCTV; stT = 0; snd.play("click", .4f); } }
    else if (spot == Store::S_RULES) { if (me) { state = ST_RULES; stT = 0; lockMouse(false); snd.play("pick", .4f); } }
    else if (spot == Store::S_SWITCH) { store.front = !store.front; cue("breaker", .35f, nullptr); sayTo(who, store.front ? "نور الواجهة: شغّال" : "نور الواجهة: طافي"); }
    else if (spot == Store::S_BREAKER) { if (!store.power) { store.power = true; G.blackT = -1; cue("breaker", .9f, nullptr); sayAll("رجعت الكهرباء"); } else sayTo(who, "القاطع شغّال"); }
    else if (child >= 0) die(12);
    else if (door >= 0 && door < (int)store.doors.size()) { Door& d = store.doors[door];
      if (d.kind == 2) { if (G.knockT >= 0) die(9); else { if (me) snd.play("knock", .4f); sayTo(who, "الباب الخلفي مقفل من برا"); } }
      else if (d.kind == 1 && d.locked) { if (me) snd.play("knock", .3f); sayTo(who, "مقفل بالمفتاح  ·  [R] فك القفل"); }
      else { const bool opening = d.target < .3f;
        if (d.kind == 3) d.sign = -1; else if (opening) { const glm::vec3 c = d.hinge + (d.axis == 0 ? glm::vec3(0, 0, d.width / 2) : glm::vec3(d.width / 2, 0, 0)); const float side = d.axis == 0 ? (apos.x - c.x) : (apos.z - c.z); d.sign = side > 0 ? 1.f : -1.f; }
        d.target = opening ? 1.f : 0.f; { const glm::vec3 at = d.hinge + glm::vec3(0, 1, 0); cue("door", .5f, &at, d.kind == 3 ? 1.6f : 1.f); }
        if (d.kind == 1 && opening && G.storageChecked) die(store.rule14 ? 13 : 2);
        if (d.kind == 3 && door == store.dFridge[3]) { if (opening && G.fridgeT < 0) die(6); if (!opening && G.fridgeT >= 0) { G.fridgeT = -1; G.fridgeLook = 0; for (auto& q : PP.v) if (q.kind == 4) q.st = 6; sayAll("انسكّرت الثلاجة 4"); } } } } };
  auto leaveNet = [&](const std::string& why) { if (netMode == 1) std::thread([]() { upnpClose(); }).detach(); { std::lock_guard<std::mutex> l(wan->m); wan->state = 0; } net.stop(); net.take(); net.lanSearch(false); netMode = 0; rem.clear(); joinErr = why; };
  netP = &net; kSentP = &kSentT;

  // the drive file (tests): one command a line, run in order (wait N: frames)
  std::vector<std::string> dcmd; size_t dpc = 0; int dwait = 0; std::string dshot;
  if (!drive.empty()) { std::ifstream f(drive); std::string l; while (std::getline(f, l)) if (!l.empty()) dcmd.push_back(l); }
  bool keys[SDL_NUM_SCANCODES] = {}; float mdx = 0, mdy = 0; bool click = false, ePress = false, escPress = false, fPress = false, rPress = false, upPress = false, downPress = false, leftPress = false, rightPress = false, enterPress = false, tabPress = false; int numPress = 0;
  Uint64 last = SDL_GetPerformanceCounter(); float fps = 60; float driveDt = 1.f / 30;

  while (running) {
    const Uint64 now = SDL_GetPerformanceCounter(); float dt = (float)((now - last) / (double)SDL_GetPerformanceFrequency()); last = now; dt = std::min(dt, .1f);
    if (!drive.empty()) dt = driveDt; fps += (1 / std::max(dt, 1e-4f) - fps) * .05f; t += dt; stT += dt;
    mdx = mdy = 0; click = ePress = escPress = fPress = rPress = upPress = downPress = leftPress = rightPress = enterPress = tabPress = false; numPress = 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) { ImGui_ImplSDL2_ProcessEvent(&e);
      if (e.type == SDL_QUIT) running = false;
      else if (e.type == SDL_MOUSEMOTION && locked) { mdx += e.motion.xrel; mdy += e.motion.yrel; }
      else if (e.type == SDL_MOUSEBUTTONDOWN) { click = true; if (state == ST_PLAY && !locked) { lockMouse(true); click = false; } }
      else if (e.type == SDL_KEYDOWN && !e.key.repeat) { const SDL_Scancode sc = e.key.keysym.scancode; keys[sc] = true;
        if (sc == SDL_SCANCODE_ESCAPE) escPress = true; if (sc == SDL_SCANCODE_E || sc == SDL_SCANCODE_SPACE) ePress = true; if (sc == SDL_SCANCODE_F) fPress = true; if (sc == SDL_SCANCODE_R) rPress = true;
        if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) upPress = true; if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) downPress = true; if (sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_A) leftPress = true; if (sc == SDL_SCANCODE_RIGHT || sc == SDL_SCANCODE_D) rightPress = true;
        if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) enterPress = true; if (sc == SDL_SCANCODE_TAB) tabPress = true; if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_4) numPress = sc - SDL_SCANCODE_1 + 1; }
      else if (e.type == SDL_KEYUP) keys[e.key.keysym.scancode] = false; }
    if (!dcmd.empty()) { if (dwait > 0) dwait--; else while (dpc < dcmd.size()) { std::istringstream ls(dcmd[dpc++]); std::string op; ls >> op; std::string arg; std::getline(ls, arg); if (!arg.empty() && arg[0] == ' ') arg.erase(0, 1);
        if (op == "wait") { dwait = std::atoi(arg.c_str()); break; } if (op == "shot") { dshot = arg; std::fprintf(stderr, "shot st %d night %d clock %.1f pos %.2f %.2f served %d missed %d people %d power %d death %d\n", (int)state, G.n, G.clock, G.P.pos.x, G.P.pos.z, G.served, G.missed, (int)PP.v.size(), (int)store.power, deathRule); break; }
        if (op == "quit") { running = false; break; }
        if (op == "night") { startNight(std::atoi(arg.c_str())); state = ST_PLAY; stT = 0; continue; } if (op == "menu") { state = ST_MENU; continue; } if (op == "intro") { startNight(std::atoi(arg.c_str())); state = ST_INTRO; stT = 0; continue; }
        if (op == "host") { if (net.host(NET_PORT, "SHIFT13", NET_MAX, "SHIFT13")) { netMode = 1; rem.clear(); } std::fprintf(stderr, "host %d %s\n", netMode, net.error.c_str()); continue; }
        if (op == "join") { if (net.join(arg, NET_PORT)) { netMode = 2; rem.clear(); } state = ST_LOBBY; continue; }
        if (op == "start") { const int n = std::atoi(arg.c_str()); startNight(n); state = ST_PLAY; stT = 0; net.send("N " + std::to_string(n) + " 1", -1); continue; }
        if (op == "netinfo") { std::fprintf(stderr, "net mode %d id %d remotes %d conn %d\n", netMode, net.id(), (int)rem.size(), (int)net.connected()); continue; }
        if (op == "quiet") { for (size_t i = 0; i < NIGHTS[G.n].size(); i++) if (NIGHTS[G.n][i].at <= G.clock) G.fired[i] = 1; G.storageChecked = true; continue; }
        if (op == "lock") { Door& d = store.doors[store.dStorage]; d.target = d.open = 0; d.locked = true; continue; }
        if (op == "dt") { driveDt = (float)std::atof(arg.c_str()); continue; }
        if (op == "clock") { G.clock = (float)std::atof(arg.c_str()); continue; }
        if (op == "pos") { std::sscanf(arg.c_str(), "%f %f", &G.P.pos.x, &G.P.pos.z); G.P.vel = glm::vec3(0); continue; }
        if (op == "look") { std::sscanf(arg.c_str(), "%f %f", &G.P.yaw, &G.P.pitch); continue; }
        if (op == "key") { char k[32], how[8]; std::sscanf(arg.c_str(), "%31s %7s", k, how); keys[SDL_GetScancodeFromName(k)] = !std::strcmp(how, "down"); continue; }
        if (op == "press") { if (arg == "e") ePress = true; if (arg == "esc") escPress = true; if (arg == "f") fPress = true; if (arg == "r") rPress = true; if (arg == "enter") enterPress = true; if (arg == "tab") tabPress = true; if (arg == "down") downPress = true; if (arg == "up") upPress = true; if (arg == "right") rightPress = true; if (arg == "left") leftPress = true; if (arg.size() == 1 && arg[0] >= '1' && arg[0] <= '4') numPress = arg[0] - '0'; continue; }
        if (op == "cust") { PP.spawn(std::atoi(arg.c_str()), 3); continue; } if (op == "state") { state = (State)std::atoi(arg.c_str()); stT = 0; continue; } if (op == "time") { t = (float)std::atof(arg.c_str()); continue; }
        if (op == "mouse") { int mx = 0, my = 0; char how[8] = "move"; std::sscanf(arg.c_str(), "%d %d %7s", &mx, &my, how); SDL_WarpMouseInWindow(AW.win, mx, my);
          if (std::strcmp(how, "move")) { SDL_Event ev{}; ev.type = !std::strcmp(how, "down") ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP; ev.button.button = SDL_BUTTON_LEFT; ev.button.x = mx; ev.button.y = my; ev.button.state = ev.type == SDL_MOUSEBUTTONDOWN ? SDL_PRESSED : SDL_RELEASED; ev.button.windowID = SDL_GetWindowID(AW.win); SDL_PushEvent(&ev); } continue; } }
      if (dpc >= dcmd.size() && dwait == 0 && dshot.empty()) running = false; }

    // ---------------------------------------------------------------- the network
    if (netMode) { net.update(t);
      for (const pge::NetEvent& ev : net.take()) {
        if (ev.type == "join" && netMode == 1) { Remote r; r.av = avatarOf(ev.id); r.pos = glm::vec3(5.2f + (ev.id % 3) * .8f, 0, .5f + (ev.id % 4) * 1.1f); rem[ev.id] = r; say("دخل لاعب " + std::to_string(ev.id + 1) + " (" + std::to_string(rem.size() + 1) + " من " + std::to_string(NET_MAX) + ")");
          if (state != ST_LOBBY && state != ST_MENU) net.send("N " + std::to_string(G.n) + " 1", ev.id); }
        else if (ev.type == "leave" && netMode == 1) { rem.erase(ev.id); say("طلع لاعب " + std::to_string(ev.id + 1)); }
        else if (ev.type == "connected" && netMode == 2) { joinErr.clear(); say("دخلت اللعبة — بانتظار المضيف"); }
        else if ((ev.type == "closed" || ev.type == "error") && netMode == 2) { leaveNet(ev.type == "error" ? "ما قدرت أتصل: " + ev.data : "انقطع الاتصال بالمضيف"); if (state != ST_MENU) { state = ST_LOBBY; stT = 0; lockMouse(false); } }
        else if (ev.type == "msg" && netMode == 1) { std::istringstream ls(ev.data); char k = 0; ls >> k;
          if (k == 'P') { Remote& r = rem[ev.id]; if (r.av.anim.space.empty()) r.av = avatarOf(ev.id); int cr = 0, to = 0; ls >> r.pos.x >> r.pos.z >> r.yaw >> r.pitch >> cr >> to; r.crouch = cr; r.torch = to; }
          else if (k == 'A' && (state == ST_PLAY || state == ST_CCTV || state == ST_RULES || state == ST_TALK || state == ST_PAUSE)) { int ty = 0, sp = -1, dr = -1, ch = -1; ls >> ty >> sp >> dr >> ch; act(ev.id, ty, sp, dr, ch); }
          else if (k == 'C') { int kind = 0, ch = 0; ls >> kind >> ch; choice(ev.id, kind, ch); }
          else if (k == 'K' && state != ST_DEAD && (state == ST_PLAY || state == ST_CCTV || state == ST_RULES || state == ST_TALK || state == ST_PAUSE)) { int r = 0; ls >> r; die(std::clamp(r, 1, 13)); } }
        else if (ev.type == "msg" && netMode == 2) { const std::string& m = ev.data; const char k = m.empty() ? 0 : m[0];
          if (k == 'M') say(m.size() > 2 ? m.substr(2) : "", 3); else if (k == 'V') voice(m.size() > 2 ? m.substr(2) : "", 4);
          else if (k == 'T') { const int call = std::clamp(std::atoi(m.c_str() + 1), 0, 2); talk = CALLS[call]; talkAt = 0; talkKind = call == 2 ? 3 : 1; talkT = 0; talkChoice = -1; state = ST_TALK; lockMouse(false); }
          else if (k == 'W') { talk = {{"الزبون", "عندك ماي بارد؟"}, {"الزبون", "من الثلاجة الأخيرة. الخامسة. لازم تكون من الأخيرة."}}; talkAt = 0; talkKind = 2; talkT = 0; talkChoice = -1; state = ST_TALK; lockMouse(false); }
          else if (k == 'N') { int n = 0, mid = 0; std::sscanf(m.c_str() + 1, "%d %d", &n, &mid); startNight(std::clamp(n, 0, 2)); G.P.pos = glm::vec3(5.2f + (net.id() % 3) * .8f, 0, .5f + (net.id() % 4) * 1.1f); state = mid ? ST_PLAY : ST_INTRO; stT = 0; lockMouse(mid != 0); }
          else if (k == 'B') { G.P = Player(); G.P.pos = glm::vec3(5.2f + (net.id() % 3) * .8f, 0, .5f + (net.id() % 4) * 1.1f); }
          else if (k == 'S') {   // the host's night, ten times a second
            std::istringstream ss(m); std::string line; std::getline(ss, line); int n, served, missed, pw, fr, r14, ring, hst, dr, water; float clk, flick, chk;
            if (std::sscanf(line.c_str(), "S %d %f %d %d %d %d %d %d %d %d %f %f %d", &n, &clk, &served, &missed, &pw, &fr, &r14, &ring, &hst, &dr, &flick, &chk, &water) == 13) {
              G.n = std::clamp(n, 0, 2); G.clock = clk; G.served = served; G.missed = missed; store.power = pw; store.front = fr; store.rule14 = r14; G.ring = ring; check.clock = chk; G.waterStep = water; if (flick > store.flickerAll) store.flickerAll = flick;
              const State hs = (State)hst;
              if (hs == ST_DEAD && state != ST_DEAD) { deathRule = dr; deathT = 0; state = ST_DEAD; stT = 0; lockMouse(false); snd.play("scream", 1.f); snd.sting(); shake = 1.2f; }
              else if ((hs == ST_DAWN || hs == ST_END || hs == ST_FIRED) && state != hs && state != ST_LOBBY && state != ST_MENU) { state = hs; stT = 0; lockMouse(false); if (hs == ST_DAWN) saveProgress(std::min(3, G.n + 1)); }
              else if (hs == ST_PLAY && (state == ST_DEAD || state == ST_DAWN)) { state = ST_PLAY; stT = 20; lockMouse(true); deathRule = 0; } }
            std::vector<Person> np; std::map<int, bool> seenP;
            while (std::getline(ss, line)) { if (line.empty()) continue; const char c = line[0];
              if (c == 'D') { int i, lk; float tg, sg; if (std::sscanf(line.c_str(), "D %d %f %d %f", &i, &tg, &lk, &sg) == 4 && i >= 0 && i < (int)store.doors.size()) { store.doors[i].target = tg; store.doors[i].locked = lk; store.doors[i].sign = sg; } }
              else if (c == 'Q') { Person q; int st; if (std::sscanf(line.c_str(), "Q %d %f %f %f %f %f %d %d", &q.kind, &q.p.x, &q.p.y, &q.p.z, &q.yaw, &q.speed, &st, &q.line) == 8) { q.st = st; q.color = glm::vec3(.5f); np.push_back(q); } }
              else if (c == 'P') { int id, cr, to; float x, z, yw, pt; if (std::sscanf(line.c_str(), "P %d %f %f %f %f %d %d", &id, &x, &z, &yw, &pt, &cr, &to) == 7 && id != net.id()) { Remote& r = rem[id]; if (r.av.anim.space.empty()) r.av = avatarOf(id); r.pos = glm::vec3(x, 0, z); r.yaw = yw; r.pitch = pt; r.crouch = cr; r.torch = to; seenP[id] = true; } }
              else if (c == 'c') { char nm[32]; float x, y, z, vol, pit; if (std::sscanf(line.c_str(), "c %31s %f %f %f %f %f", nm, &x, &y, &z, &vol, &pit) == 6) { const glm::vec3 at(x, y, z); snd.play(nm, vol, x < -900 ? nullptr : &at, pit); } } }
            for (auto it = rem.begin(); it != rem.end();) { if (!seenP.count(it->first)) it = rem.erase(it); else ++it; }
            // the people: the same ones keep their animation; a new list is made afresh
            bool same = np.size() == PP.v.size(); for (size_t i = 0; same && i < np.size(); i++) same = np[i].kind == PP.v[i].kind && np[i].line == PP.v[i].line;
            if (same) { for (size_t i = 0; i < np.size(); i++) { Person& q = PP.v[i]; q.p = np[i].p; q.yaw = np[i].yaw; q.speed = np[i].speed; q.st = np[i].st; } }
            else { std::vector<Person> keep = PP.v; PP.v.clear(); for (Person q : np) { const Person* old = nullptr; for (const Person& o : keep) if (o.kind == q.kind && o.line == q.line) old = &o;
                const glm::vec3 shirt = q.kind == 1 ? glm::vec3(.62f, .63f, .66f) : q.kind == 3 ? glm::vec3(.75f, .72f, .68f) : q.kind >= 4 ? glm::vec3(.01f) : glm::vec3(.5f);
                if (old) { Person k2 = *old; k2.p = q.p; k2.yaw = q.yaw; k2.speed = q.speed; k2.st = q.st; PP.v.push_back(k2); } else { q.color = shirt; if (q.kind == 0 || q.kind == 2) { static const glm::vec3 SH[8] = {{.55f, .12f, .1f}, {.12f, .22f, .45f}, {.8f, .78f, .72f}, {.2f, .32f, .2f}, {.45f, .35f, .22f}, {.15f, .15f, .17f}, {.6f, .5f, .3f}, {.35f, .2f, .4f}}; q.color = SH[(q.line * 5 + 3) % 8]; } PP.prep(q); PP.v.push_back(q); } } } } } }
      // what goes out: the host's night (10 a second), a player's body (20 a second)
      sendT -= dt; const bool playing = state != ST_LOBBY && state != ST_MENU && state != ST_BOOT;
      if (sendT <= 0 && playing) { sendT = netMode == 1 ? .1f : .05f; char b[256];
        if (netMode == 1) { std::string o; std::snprintf(b, sizeof b, "S %d %.3f %d %d %d %d %d %d %d %d %.2f %.2f %d\n", G.n, G.clock, G.served, G.missed, (int)store.power, (int)store.front, (int)store.rule14, (int)G.ring, (int)state, deathRule, store.flickerAll, check.clock, G.waterStep); o += b;
          for (size_t i = 0; i < store.doors.size(); i++) { const Door& d = store.doors[i]; std::snprintf(b, sizeof b, "D %d %.2f %d %.0f\n", (int)i, d.target, (int)d.locked, d.sign); o += b; }
          for (const Person& q : PP.v) { std::snprintf(b, sizeof b, "Q %d %.2f %.2f %.2f %.2f %.2f %d %d\n", q.kind, q.p.x, q.p.y, q.p.z, q.yaw, q.speed, q.st, q.line); o += b; }
          std::snprintf(b, sizeof b, "P 0 %.2f %.2f %.3f %.3f %d %d\n", G.P.pos.x, G.P.pos.z, G.P.yaw, G.P.pitch, (int)G.P.crouch, (int)G.P.torch); o += b;
          for (auto& [id, r] : rem) { std::snprintf(b, sizeof b, "P %d %.2f %.2f %.3f %.3f %d %d\n", id, r.pos.x, r.pos.z, r.yaw, r.pitch, (int)r.crouch, (int)r.torch); o += b; }
          o += cues; cues.clear(); net.send(o, -1); }
        else if (net.connected()) { std::snprintf(b, sizeof b, "P %.2f %.2f %.3f %.3f %d %d", G.P.pos.x, G.P.pos.z, G.P.yaw, G.P.pitch, (int)G.P.crouch, (int)G.P.torch); net.send(b, -1); } }
      if (!playing) cues.clear();
      for (auto& [id, r] : rem) { const float sp = glm::length(glm::vec2(r.pos.x - r.av.p.x, r.pos.z - r.av.p.z)) / std::max(dt, 1e-3f); r.av.speed += (std::min(sp, 4.f) - r.av.speed) * std::min(1.f, dt * 8); r.av.p = r.pos; r.av.yaw = r.yaw + PI; PP.animOne(r.av, dt); }
    }
    // ---------------------------------------------------------------- the night
    int dw, dh; SDL_GL_GetDrawableSize(AW.win, &dw, &dh); const float aspect = dh ? (float)dw / dh : 1.f;
    Player& Pl = G.P; const glm::vec3 fw(-std::sin(Pl.yaw), 0, -std::cos(Pl.yaw)), rt(std::cos(Pl.yaw), 0, -std::sin(Pl.yaw));
    const glm::vec3 eyeNow = Pl.pos + glm::vec3(0, eyeH(), 0); const glm::vec3 lookNow(-std::sin(Pl.yaw) * std::cos(Pl.pitch), std::sin(Pl.pitch), -std::cos(Pl.yaw) * std::cos(Pl.pitch));
    netModeEarly = netMode;
    const bool live = state == ST_PLAY || state == ST_CCTV || (netMode == 1 && (state == ST_RULES || state == ST_TALK || state == ST_PAUSE));   // the night goes on (alone: reading the rules, a call, the pause make it wait; online it never waits)
    float hSpeed = 0;
    if (state == ST_PLAY) {
      if (escPress) { state = ST_PAUSE; pauseSel = 0; setOpen = 0; lockMouse(false); }
      const float sens = .0022f * set.sens; Pl.yaw -= mdx * sens; Pl.pitch = glm::clamp(Pl.pitch - mdy * sens * (set.invertY ? -1 : 1), -1.35f, 1.3f);
      glm::vec3 wish(0); if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) wish += fw; if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) wish -= fw; if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) wish += rt; if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) wish -= rt;
      const bool moving = glm::length(wish) > .1f; if (moving) wish = glm::normalize(wish);
      Pl.crouch = keys[SDL_SCANCODE_LCTRL] || keys[SDL_SCANCODE_C] || keys[SDL_SCANCODE_RCTRL]; Pl.crouchK += ((Pl.crouch ? 1.f : 0.f) - Pl.crouchK) * std::min(1.f, dt * 8);
      const bool run = (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) && moving && !Pl.crouch && Pl.stam > .05f;
      Pl.stam = glm::clamp(Pl.stam + (run ? -.12f : .1f) * dt, 0.f, 1.f);
      const float speed = Pl.crouch ? 1.f : run ? 4.2f : 1.9f; const glm::vec3 target = wish * speed;
      Pl.vel.x += (target.x - Pl.vel.x) * std::min(1.f, dt * 9); Pl.vel.z += (target.z - Pl.vel.z) * std::min(1.f, dt * 9);
      glm::vec3 np = Pl.pos + glm::vec3(Pl.vel.x, 0, Pl.vel.z) * dt; store.collide(np, .3f); np.y = 0; Pl.pos = np;
      hSpeed = glm::length(glm::vec2(Pl.vel.x, Pl.vel.z));
      if (hSpeed > .3f) { Pl.bob += hSpeed * dt / (run ? 1.1f : .75f); const int st = (int)std::floor(Pl.bob); if (st != Pl.lastStep) { Pl.lastStep = st; Pl.bobSide = -Pl.bobSide; snd.step(hSpeed, Pl.pos.z < 6); } }
      if (fPress) { Pl.torch = !Pl.torch; snd.click(); }
      // ---- what's in front of you
      const int spot = store.spotAhead(eyeNow, lookNow); const int door = spot < 0 ? store.doorAhead(eyeNow, lookNow) : -1;
      int child = -1; for (int i = 0; i < (int)PP.v.size(); i++) if (PP.v[i].kind == 3) { const glm::vec3 v = PP.headOf(PP.v[i]) - eyeNow; const float d = glm::length(v); if (d < 3.2f && glm::dot(v / d, lookNow) > .9f) child = i; }
      if (ePress) { if (netMode == 2 && spot != Store::S_MONITOR && spot != Store::S_RULES) net.send("A 1 " + std::to_string(spot) + " " + std::to_string(door) + " " + std::to_string(child), -1); else act(myId(), 1, spot, door, child); }
      if (rPress && door >= 0 && store.doors[door].kind == 1) { if (netMode == 2) net.send("A 2 -1 " + std::to_string(door) + " -1", -1); else act(myId(), 2, -1, door, -1); }
    }
    else if (state == ST_CCTV) { if (escPress || ePress || tabPress) { state = ST_PLAY; snd.play("click", .3f); } if (numPress) cam = numPress - 1; if (rightPress) cam = (cam + 1) % 4; if (leftPress) cam = (cam + 3) % 4; }
    else if (state == ST_RULES) { if ((escPress || ePress || enterPress || click) && stT > .3f) { state = ST_PLAY; lockMouse(true); } }
    else if (state == ST_PAUSE) { if (escPress && !setOpen) { state = ST_PLAY; lockMouse(true); } }
    else if (state == ST_TALK) { talkT += dt;
      const bool last = talkAt >= (int)talk.size() - 1, choose = last && (talkKind == 2 || talkKind == 3);
      if (choose) { if (numPress == 1 || numPress == 2) talkChoice = numPress - 1; }
      else if ((ePress || enterPress || click) && talkT > .35f) { talkAt++; talkT = 0; }
      if (choose && talkChoice >= 0) { state = ST_PLAY; lockMouse(true); if (netMode == 2) { net.send("C " + std::to_string(talkKind) + " " + std::to_string(talkChoice), -1); if (talkKind == 3 && talkChoice == 0) say("سكّرت الخط. يدي ترجف"); } else choice(myId(), talkKind, talkChoice); }
      else if (!choose && talkAt >= (int)talk.size()) { state = ST_PLAY; lockMouse(true); snd.play("click", .4f); } }
    else if (state == ST_INTRO) { if ((ePress || enterPress || click || escPress) && stT > .5f) { const size_t n = letters(INTRO[G.n]); if (stT * 32 < n && !escPress) stT = n / 32.f + .01f; else { state = ST_PLAY; stT = 0; lockMouse(true); say("اقرأ ورقة القواعد ورا الكاونتر [E]", 6); } } }
    else if (state == ST_DAWN) { if ((ePress || enterPress || click) && stT > 3 && netMode != 2) { if (G.n >= 2) { state = ST_END; stT = 0; } else { startNight(G.n + 1); state = ST_INTRO; stT = 0; if (netMode == 1) net.send("N " + std::to_string(G.n), -1); } } }
    else if (state == ST_END || state == ST_FIRED) { if ((ePress || enterPress || click) && stT > 3) { state = netMode ? ST_LOBBY : ST_MENU; stT = 0; } }
    else if (state == ST_BOOT) { if (stT > 6 || ((click || enterPress || escPress) && stT > .8f)) { state = ST_MENU; stT = 0; } }
    else if (state == ST_DEAD) deathT += dt;

    // ---- the clock and what it brings (the host's, or yours alone; a player online gets it from the host)
    if (live && netMode != 2) {
      const float before = G.clock; G.clock += dt * RATE * (G.freezeT >= 0 ? .5f : 1.f);
      if ((int)(before / 60) != (int)(G.clock / 60) && G.clock < 360) snapshot();   // the hour's checkpoint
      for (size_t i = 0; i < NIGHTS[G.n].size(); i++) { const Ev& ev = NIGHTS[G.n][i]; if (G.fired[i] || G.clock < ev.at) continue; G.fired[i] = 1;
        switch (ev.type) {
          case E_CUST: PP.spawn(0, ev.arg); break;
          case E_GHOST: G.ghost = PP.spawn(1, ev.arg); G.ghostCrouch = 0; G.stare = 0; break;
          case E_WATER: PP.spawn(2, ev.arg); G.waterStep = 0; break;
          case E_PHONE: G.ring = true; G.call = ev.arg; G.ringT = 0; break;
          case E_BLACKOUT: store.power = false; G.blackT = 0; cue("powerdown", .9f, nullptr); store.flickerAll = .6f; break;
          case E_FRIDGE: { Door& d = store.doors[store.dFridge[3]]; d.sign = -1; d.target = .85f; G.fridgeT = 0; G.fridgeLook = 0; PP.spawn(4, 0); const glm::vec3 at(-7.2f, 1.2f, .2f); cue("door", .7f, &at, 1.4f); cue("creak", .6f, &at); } break;
          case E_KNOCK: G.knockT = 0; G.knockNext = 0; G.knockLine = 0; break;
          case E_CHILD: PP.spawn(3, 0); G.childT = 0; G.childDark = 0; break;
          case E_FREEZEWARN: cue("bell", .6f, nullptr); sayAll("الساعة 2:56… قرّبت الساعة 3", 5); break;
          case E_FREEZE: { cue("bell", 1.f, nullptr); G.freezeT = 0; bool all = Store::behindCounter(Pl.pos); for (auto& [id, r] : rem) if (!Store::behindCounter(r.pos)) all = false; if (!all) die(7); else { PP.spawn(5, 0); sayAll("الساعة 3:00. لا تتحرك.", 4); } } break;
          case E_RULE14: store.rule14 = true; store.flickerAll = 1.2f; cue("sting", .8f, nullptr); sayAll("ورقة القواعد… فيها سطر جديد", 5); break;
          case E_WHISPER: { G.whisperT = 0; const glm::vec3 at(-3.5f, 1.4f, -8.5f); cue("whisper", .9f, &at); voiceAll("«افتح… الظرف لك… ألفين ريال…»", 5); } break;
          case E_STORAGE: G.storageChecked = true; { const Door& d = store.doors[store.dStorage]; if (!(d.locked && d.target < .5f)) { const glm::vec3 at(-4.5f, 1, -10); cue("bang", 1.f, &at); cue("moan", .8f, &at); die(2); } } break; } }
      // the customers: one waiting too long walks out without paying (three, and you're fired)
      const int c = PP.atCounter();
      if (c >= 0 && PP.v[c].kind == 0 && PP.v[c].wait > 50) { G.missed++; PP.leave(c); sayAll(G.missed >= 3 ? "ثالث زبون يطلع بدون حساب…" : "طلع بدون ما تحاسبه (" + std::to_string(G.missed) + " من 3)", 4); if (G.missed >= 3) { state = ST_FIRED; stT = 0; lockMouse(false); } }
      if (c >= 0 && PP.v[c].kind == 2 && PP.v[c].wait > 70) { G.missed++; PP.leave(c); }
      // rule 4: the one the cameras don't see leaves once someone keeps down behind the counter; waits too long and it takes you
      if (G.ghost >= 0) { int gi = -1; for (int i = 0; i < (int)PP.v.size(); i++) if (PP.v[i].kind == 1) gi = i;
        if (gi < 0) G.ghost = -1;
        else { Person& g = PP.v[gi]; if (g.st == 3) { bool down = Pl.crouch && Store::behindCounter(Pl.pos); for (auto& [id, r] : rem) if (r.crouch && Store::behindCounter(r.pos)) down = true;
            if (down) G.ghostCrouch += dt; if (G.ghostCrouch > 7) { PP.leave(gi); G.ghostCrouch = -100; const glm::vec3 h = PP.headOf(g); cue("whisper", .3f, &h); } if (g.wait > 60 && G.ghostCrouch >= 0) die(4); } } }
      if (!store.power && G.blackT >= 0) { G.blackT += dt; if (G.blackT > 50) die(3); }   // rule 3: the dark
      if (G.fridgeT >= 0) { G.fridgeT += dt; if (G.fridgeT > 70) die(6); }                // rule 6: fridge 4 left open
      if (G.freezeT >= 0) { G.freezeT += dt; if (G.clock >= 185) { G.freezeT = -1; for (auto& q : PP.v) if (q.kind == 5) q.st = 6; sayAll("الساعة ثلاث وخمس. راح.", 3); } }
      if (G.ring) { G.ringT += dt; if (G.ringT > 45) { G.ring = false; die(8); } }          // rule 8: nobody answered
      // rule 9: knocking at the back door, a voice like the boss's
      if (G.knockT >= 0) { G.knockT += dt; G.knockNext -= dt; if (G.knockNext <= 0) { G.knockNext = 7; const glm::vec3 at(8.3f, 1.3f, -7); cue("bang", .9f, &at);
          static const char* K[4] = {"«فيصل! افتح. أنا أبو ناصر.»", "«نسيت مفتاحي يا ولدي… افتح الباب الخلفي.»", "«برد برا… ليش ما تفتح؟»", "«افتح.»"}; voiceAll(K[G.knockLine % 4], 4); G.knockLine++; }
        if (G.clock >= 240) { G.knockT = -1; voiceAll("…", 2); } }
      // rule 12: the child at the glass
      if (G.childT >= 0) { G.childT += dt; if (!store.front) G.childDark += dt; if (std::fmod(G.childT, 6.f) < dt) { const glm::vec3 at(-3.6f, 1.1f, 6.1f); cue("tap", .6f, &at); if (G.childT < 40) voiceAll(G.childT < 20 ? "«عمو… افتح لي… برد.»" : "«عمو… أمي قالت أدخل.»", 4); }
        if (G.childDark > 8) { G.childT = -1; for (auto& q : PP.v) if (q.kind == 3) q.st = 6; sayAll("اختفى.", 3); } else if (G.childT > 60) die(12); }
      if (G.whisperT >= 0) G.whisperT += dt;
      // a scare now and then: the lights stutter, something knocks in the back
      scareT -= dt; if (scareT <= 0) { scareT = 45 + (std::rand() % 100) * .4f; if (std::rand() % 2) { store.flickerAll = 1.f; cue("creak", .5f, nullptr); } else { const glm::vec3 at(-5, 1, -9); cue("knock", .6f, &at); } }
      PP.tick(dt, Pl.pos, snd);
      if (G.clock >= 360 && state != ST_DEAD) { state = ST_DAWN; stT = 0; lockMouse(false); snd.ring(false); saveProgress(std::min(3, G.n + 1)); }
    }
    else if (netMode == 2) PP.animate(dt, snd);
    // ---- your own rules (everyone checks their own eyes and feet; online a player reports a broken rule to the host)
    if ((state == ST_PLAY || state == ST_CCTV) && (live || netMode == 2)) {
      int gi = -1; for (int i = 0; i < (int)PP.v.size(); i++) if (PP.v[i].kind == 1) gi = i;
      if (gi >= 0 && state == ST_PLAY) { const glm::vec3 h = PP.headOf(PP.v[gi]), v = h - eyeNow; const float d = glm::length(v);
        if (d < 7 && glm::dot(v / d, lookNow) > .965f && store.seen(eyeNow, h)) G.stare += dt; else G.stare = std::max(0.f, G.stare - dt * .3f); if (G.stare > 2.6f) { G.stare = 0; die(4); } } else G.stare = 0;
      bool fridgeOpen = false; for (auto& q : PP.v) if (q.kind == 4) fridgeOpen = true;
      if (fridgeOpen && state == ST_PLAY) { const glm::vec3 in(-7.55f, 1.0f, .2f), v = in - eyeNow; const float d = glm::length(v);
        if (d < 4.5f && glm::dot(v / d, lookNow) > .93f && store.seen(eyeNow, in)) G.fridgeLook += dt; else G.fridgeLook = std::max(0.f, G.fridgeLook - dt * .5f); if (G.fridgeLook > 1.5f) { G.fridgeLook = 0; die(6); } } else G.fridgeLook = 0;
      bool walker = false; for (auto& q : PP.v) if (q.kind == 5) walker = true;
      if (walker && state == ST_PLAY && hSpeed > .35f) die(7);
      if (G.clock >= 120 && state == ST_PLAY) { const glm::vec3 v = store.mirrorC - eyeNow; const float d = glm::length(v); if (d < 4.2f && glm::dot(v / d, lookNow) > .9f && eyeNow.z > store.mirrorC.z && store.seen(eyeNow, store.mirrorC + glm::vec3(0, 0, .1f))) G.mirrorT += dt; else G.mirrorT = std::max(0.f, G.mirrorT - dt); if (G.mirrorT > 1.3f) { G.mirrorT = 0; die(11); } }
      else G.mirrorT = 0;
      if (Pl.pos.z > 6.5f && G.clock < 360 && state == ST_PLAY) { if (Pl.pos.z > 7.4f) die(1); else say("القاعدة 1: لا تطلع قبل الساعة 6", 1.5f); }
    }
    const bool inGame = live || state == ST_RULES || state == ST_TALK || state == ST_PAUSE || state == ST_DEAD;
    bool atFront = PP.nearFront() || (inGame && std::fabs(Pl.pos.x) < 1.6f && std::fabs(Pl.pos.z - 6.05f) < 1.8f); for (auto& [id, r] : rem) if (std::fabs(r.pos.x) < 1.6f && std::fabs(r.pos.z - 6.05f) < 1.8f) atFront = true;
    store.tick(t, dt, atFront);
    snd.menu(state == ST_MENU || state == ST_BOOT); snd.tick(dt, eyeNow, lookNow, inGame && state != ST_DEAD, store.power);
    { const glm::vec3 at(3.9f, 1.15f, 3.2f); snd.ring(inGame && G.ring && state != ST_DEAD, &at); }

    // ---------------------------------------------------------------- the camera
    glm::vec3 eye, fwd; float fov = set.fov;
    const bool cctv = state == ST_CCTV;
    static const glm::vec3 CAMP[4][2] = {{{-7.6f, 3.0f, 5.6f}, {1.5f, .3f, -3.f}}, {{7.7f, 3.0f, -.9f}, {2.5f, .5f, 3.2f}}, {{3.8f, 3.7f, 6.4f}, {-2, 0, 15}}, {{-7.7f, 2.9f, -6.3f}, {6, .3f, -7.2f}}};
    if (cctv) { eye = CAMP[cam][0]; fwd = glm::normalize(CAMP[cam][1] - eye); fov = 78; }
    else if (!inGame || state == ST_LOBBY) { const float k = t * .07f; eye = glm::vec3(-3.5f + std::sin(k) * 1.2f, 1.6f, 4.8f + std::sin(k * .7f) * .3f); fwd = glm::normalize(glm::vec3(1.f + std::sin(k * .5f) * .3f, -.12f, -.55f)); }
    else { shake = std::max(0.f, shake - dt); const float bobK = std::min(1.f, hSpeed / 2.f); const float by = (std::cos(Pl.bob * 2 * PI) - 1) * .5f * .035f * bobK, bx = std::sin(Pl.bob * PI) * .02f * bobK;
      eye = Pl.pos + glm::vec3(0, eyeH() + by, 0) + rt * bx; const float sx = (std::sin(t * 61) + std::sin(t * 37)) * .02f * shake, sy = (std::sin(t * 53) + std::sin(t * 29)) * .02f * shake;
      const float yaw = Pl.yaw + sx, pitch = Pl.pitch + sy + std::sin(t * 1.3f) * .003f; const float cp = std::cos(pitch); fwd = glm::normalize(glm::vec3(-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp)); }
    glm::mat4 view = glm::lookAt(eye, eye + fwd, glm::vec3(0, 1, 0));

    // ---------------------------------------------------------------- the frame
    pge::Frame F; F.time = t; F.eye = eye; pge::WorldSettings& WS = F.world;
    WS.sky = glm::vec3(.004f, .005f, .009f); WS.skyLight = glm::vec3(.03f, .035f, .05f); WS.groundLight = glm::vec3(.01f); WS.ambient = store.power ? .06f : .02f; WS.exposure = 1;
    F.fog = true; WS.fog = true; WS.fogColor = glm::vec3(.006f, .007f, .01f); WS.fogDensity = .03f; WS.fov = fov;
    WS.ssr = set.quality > 0; WS.ssrIntensity = 1; WS.ssrMaxRoughness = .4f; WS.ssgi = set.quality == 2 ? .5f : set.quality == 1 ? .25f : 0; WS.volFog = set.quality > 0 ? .02f : 0; WS.volFogHeight = 20; WS.volFogScatter = .5f; WS.volFogDistance = 50; WS.shadowSoftness = 1.3f;
    auto& pp = WS.post; pp.vignette = .4f; pp.grain = .08f; pp.chromatic = .06f; pp.sharpen = .25f; pp.autoExposure = 1; pp.exposureComp = .3f + set.bright; pp.exposureMin = -2; pp.exposureMax = 1.5f; pp.adaptSpeed = 1.5f;
    pp.motionBlur = set.motionBlur && !cctv ? .15f : 0; pp.tonemapper = 1; pp.saturation = .92f; pp.contrast = 1.06f; pp.bloom = .3f;
    if (cctv) { pp.saturation = 0; pp.grain = .45f; pp.vignette = .7f; pp.lensDistortion = .35f; pp.contrast = 1.25f; pp.chromatic = .2f; pp.vhs = .35f; pp.exposureComp = .9f + set.bright; }
    if (inGame && !cctv) { const float fear = std::clamp(std::max({G.stare / 2.6f, G.mirrorT / 1.3f, G.fridgeLook / 1.5f}), 0.f, 1.f); pp.chromatic += fear * .6f; pp.vignette += fear * .4f; pp.grain += fear * .2f; if (fear > .3f) pp.vhs = fear * .4f; }
    { pge::LightItem moon; moon.type = 0; moon.dir = glm::normalize(glm::vec3(-.3f, -1, .4f)); moon.color = glm::vec3(.55f, .6f, .8f); moon.intensity = .05f; moon.shadows = false; F.lights.push_back(moon); }
    if (inGame && Pl.torch && !cctv) { pge::LightItem tl; tl.type = 2; tl.pos = eye + fwd * .3f - glm::vec3(0, .1f, 0) + rt * .12f; tl.dir = fwd; tl.color = glm::vec3(1, .97f, .92f); tl.intensity = 5; tl.range = 14; tl.cosOuter = std::cos(glm::radians(28.f)); tl.radius = .03f; tl.shadows = true; F.lights.push_back(tl); }
    store.lights(F, eye, 8 - (int)F.lights.size());
    store.draw(F, eye); PP.draw(F, cctv);
    if (inGame || cctv) for (auto& [id, r] : rem) { Person q = r.av; if (r.crouch) q.p.y -= .45f; PP.drawOne(F, q);   // the other players
      if (r.torch && !cctv) { pge::LightItem tl; const glm::vec3 f2(-std::sin(r.yaw) * std::cos(r.pitch), std::sin(r.pitch), -std::cos(r.yaw) * std::cos(r.pitch)); tl.type = 2; tl.pos = r.pos + glm::vec3(0, r.crouch ? 1.0f : 1.5f, 0) + f2 * .35f; tl.dir = f2; tl.color = glm::vec3(1, .97f, .92f); tl.intensity = 4; tl.range = 12; tl.cosOuter = std::cos(glm::radians(28.f)); if (F.lights.size() < 10) F.lights.push_back(tl); } }
    if (inGame && G.mirrorT > .45f && !cctv) { pge::DrawItem d; d.mesh = &pge::primitive("Sphere"); d.model = glm::scale(glm::translate(glm::mat4(1), store.mirrorC + glm::vec3(.08f, .05f, .03f)), glm::vec3(.13f, .17f, .02f)); d.color = glm::vec3(.7f); d.emissive = glm::vec3(.25f, .24f, .22f) * (G.mirrorT / 1.3f); F.draws.push_back(d); }   // a face in the glass that isn't yours
    if (state == ST_DEAD && deathT < 1.1f) { Person q; q.kind = 5; q.p = eye + fwd * .55f - glm::vec3(0, 2.05f, 0); q.yaw = std::atan2(-fwd.x, -fwd.z); q.st = 5; PP.drawOne(F, q);
      pge::LightItem l; l.type = 1; l.pos = eye + glm::vec3(0, .3f, 0); l.color = glm::vec3(1, .3f, .25f); l.intensity = 3; l.range = 3; F.lights.push_back(l); }
    pge::Camera camr; camr.pos = eye; camr.view = view; camr.proj = glm::perspective(glm::radians(fov * .78f), aspect, .04f, 300.f);
    static State lastState = ST_BOOT; camr.cut = lastState != state && (state == ST_CCTV || lastState == ST_CCTV || state == ST_PLAY); lastState = state;
    const bool black = (state == ST_BOOT && stT < 4.2f) || state == ST_INTRO || state == ST_DAWN || state == ST_END || state == ST_FIRED || (state == ST_DEAD && deathT > 1.1f);
    if (black) { glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, dw, dh); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT); } else R.render(F, camr, dw, dh);

    // ---------------------------------------------------------------- the screen
    pge::beginFrame();
    { ImGuiIO& io = ImGui::GetIO(); ImDrawList* dl = ImGui::GetForegroundDrawList(); const ImVec2 S = io.DisplaySize; const float K = std::max(.6f, S.y / 900.f); const ImVec2 M = ImGui::GetMousePos();
      auto hover = [&](ImVec2 a, ImVec2 b) { return M.x >= a.x && M.x < b.x && M.y >= a.y && M.y < b.y && !locked; };
      const ImU32 ACC = rgba(40, 190, 110);
      auto button = [&](ImVec2 a, ImVec2 b, const std::string& label, bool sel) { const bool hv = hover(a, b);
        if (hv || sel) { dl->AddRectFilled(a, b, rgba(255, 255, 255, hv ? 28 : 16)); dl->AddRectFilled({b.x - 3 * K, a.y}, b, ACC); }
        text(dl, fontBody(), 24 * K, {b.x - 18 * K, (a.y + b.y) / 2 - 15 * K}, (hv || sel) ? rgba(255, 255, 255) : rgba(200, 200, 200), label, 1); return hv && click; };
      auto chips = [&](ImVec2 a, float w, const std::vector<std::string>& o, int cur) { int out = cur; const float bw = (w - (o.size() - 1) * 8 * K) / o.size();
        for (size_t i = 0; i < o.size(); i++) { const ImVec2 p(a.x + w - (i + 1) * bw - i * 8 * K, a.y), q(p.x + bw, a.y + 40 * K); const bool hv = hover(p, q);
          dl->AddRectFilled(p, q, (int)i == cur ? rgba(30, 150, 90, 220) : rgba(255, 255, 255, hv ? 30 : 14)); text(dl, fontBody(), 20 * K, {(p.x + q.x) / 2, p.y + 8 * K}, rgba(240, 240, 240), o[i], .5f, false);
          if (hv && click) out = (int)i; } return out; };
      auto slider = [&](ImVec2 a, float w, float& v, float lo, float hi) { const ImVec2 b(a.x + w, a.y + 8 * K); dl->AddRectFilled(a, b, rgba(255, 255, 255, 30)); const float k = (v - lo) / (hi - lo);
        dl->AddRectFilled(a, {a.x + w * k, b.y}, ACC); dl->AddCircleFilled({a.x + w * k, a.y + 4 * K}, 9 * K, rgba(240, 240, 240));
        if (ImGui::IsMouseDown(0) && M.y > a.y - 14 * K && M.y < b.y + 14 * K && M.x >= a.x - 10 && M.x <= b.x + 10) { v = lo + glm::clamp((M.x - a.x) / w, 0.f, 1.f) * (hi - lo); return true; } return false; };
      auto settingsPanel = [&]() {
        const float w = 620 * K, x0 = S.x / 2 - w / 2, x1 = x0 + w; float y = S.y * .14f; dl->AddRectFilled({x0 - 30 * K, y - 70 * K}, {x1 + 30 * K, y + 660 * K}, rgba(0, 0, 0, 210));
        text(dl, fontTitle(), 44 * K, {S.x / 2, y - 62 * K}, rgba(240, 240, 240), "الإعدادات", .5f);
        auto row = [&](const std::string& n) { text(dl, fontBody(), 21 * K, {x1, y}, rgba(220, 220, 220), n, 1); y += 34 * K; };
        row("الرسومات"); { const int q = chips({x0, y}, w, {"منخفضة", "متوسطة", "عالية"}, set.quality); if (q != set.quality) { set.quality = q; applyQuality(R, q); saveSettings(set); } y += 56 * K; }
        row("حساسية الماوس"); if (slider({x0, y + 10 * K}, w, set.sens, .2f, 3.f)) saveSettings(set); y += 44 * K;
        row("زاوية الكاميرا"); if (slider({x0, y + 10 * K}, w, set.fov, 70, 110)) saveSettings(set); y += 44 * K;
        row("الصوت"); if (slider({x0, y + 10 * K}, w, set.volume, 0, 1)) { snd.volume(set.volume); saveSettings(set); } y += 44 * K;
        row("السطوع"); if (slider({x0, y + 10 * K}, w, set.bright, -1, 1.5f)) saveSettings(set); y += 44 * K;
        row("عكس الماوس (فوق / تحت)"); { const int q = chips({x0, y}, w, {"لا", "نعم"}, set.invertY ? 1 : 0); if ((q == 1) != set.invertY) { set.invertY = q == 1; saveSettings(set); } y += 56 * K; }
        row("ضبابية الحركة"); { const int q = chips({x0, y}, w, {"تشتغل", "طافية"}, set.motionBlur ? 0 : 1); if ((q == 0) != set.motionBlur) { set.motionBlur = q == 0; saveSettings(set); } y += 56 * K; }
        if (button({x0, y}, {x1, y + 48 * K}, "رجوع", false) || escPress) { setOpen = 0; snd.uiMove(); } };
      // the HUD: the clock (a cheap digital watch), the night, the till
      auto hud = [&]() { const float m = 34 * K;
        const bool blink = std::fmod(t, 1.f) < .5f; std::string cs = clockStr(G.clock); if (!blink) cs[2] = ' ';
        text(dl, fontMono(), 52 * K, {S.x - m, m - 8 * K}, G.clock >= 355 ? rgba(255, 220, 120) : rgba(235, 240, 235), cs, 1);
        static const char* NN[3] = {"الليلة الأولى", "الليلة الثانية", "الليلة الثالثة"}; text(dl, fontBody(), 19 * K, {S.x - m, m + 48 * K}, rgba(200, 205, 200), NN[G.n], 1);
        char b[64]; std::snprintf(b, sizeof b, "SALES %d   MISSED %d/3", G.served, G.missed); text(dl, fontMono(), 22 * K, {S.x - m, m + 80 * K}, G.missed ? rgba(240, 160, 90) : rgba(170, 180, 170), b, 1);
        if (!store.power) text(dl, fontMono(), 26 * K, {S.x / 2, m}, rgba(255, 70, 60, (int)(180 + 70 * std::sin(t * 6))), "NO POWER", .5f);
        if (Pl.torch) text(dl, fontMono(), 22 * K, {m, S.y - m - 24 * K}, rgba(220, 220, 220), "TORCH");
        dl->AddCircleFilled({S.x / 2, S.y / 2}, 2.2f * K, rgba(255, 255, 255, 150)); };
      if (state == ST_BOOT) { const float a = glm::clamp(std::min(stT / .8f, (4.2f - stT) / .8f), 0.f, 1.f);
        if (stT < 4.2f) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0)); text(dl, fontTitle(), 64 * K, {S.x / 2, S.y * .4f}, rgba(255, 255, 255, (int)(255 * a)), "PREMIUM GAMES", .5f, false);
          text(dl, fontMono(), 30 * K, {S.x / 2, S.y * .4f + 80 * K}, rgba(200, 200, 200, (int)(200 * a)), "PREMIUM ENGINE 1", .5f, false); }
        else { const float b2 = glm::clamp((stT - 4.2f) / 1.2f, 0.f, 1.f); dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, (int)(255 * (1 - b2)))); } }
      if (state == ST_MENU) { dl->AddRectFilledMultiColor({0, 0}, {S.x, S.y}, rgba(0, 0, 0, 40), rgba(0, 0, 0, 200), rgba(0, 0, 0, 200), rgba(0, 0, 0, 40));
        if (!setOpen) { const float x1 = S.x - 90 * K; text(dl, fontTitle(), 120 * K, {x1, S.y * .14f}, rgba(240, 240, 240), "الوردية 13", 1);
          text(dl, fontMono(), 42 * K, {x1, S.y * .14f + 140 * K}, ACC, "SHIFT 13", 1);
          text(dl, fontBody(), 20 * K, {x1, S.y * .14f + 190 * K}, rgba(200, 200, 200), "13 قاعدة. 3 ليالي. بقالة ما تقفل.", 1);
          static int prog = -1; if (prog < 0 || stT < .05f) prog = progress();
          std::vector<std::pair<int, std::string>> items; static const char* NN[3] = {"الأولى", "الثانية", "الثالثة"};
          if (prog > 0 && prog < 3) items.push_back({4, std::string("كمّل — الليلة ") + NN[prog]}); items.push_back({0, "ابدأ الوردية"});
          if (prog >= 3) for (int n = 0; n < 3; n++) items.push_back({10 + n, std::string("العب الليلة ") + NN[n]});
          items.push_back({5, "أونلاين — لين 10 لاعبين"}); items.push_back({1, "الإعدادات"}); items.push_back({3, "الخروج"});
          const int n = (int)items.size(); menuSel = std::min(menuSel, n - 1); if (upPress) { menuSel = (menuSel + n - 1) % n; snd.uiMove(); } if (downPress) { menuSel = (menuSel + 1) % n; snd.uiMove(); }
          for (int i = 0; i < n; i++) { const float y = S.y * .46f + i * 60 * K; const bool hit = button({x1 - 400 * K, y}, {x1, y + 50 * K}, items[i].second, menuSel == i);
            if (hit || (enterPress && menuSel == i)) { snd.uiMove(); const int a = items[i].first;
              if (a == 4) { startNight(prog); state = ST_INTRO; stT = 0; } else if (a == 0) { startNight(0); state = ST_INTRO; stT = 0; } else if (a >= 10) { startNight(a - 10); state = ST_INTRO; stT = 0; }
              else if (a == 5) { state = ST_LOBBY; stT = 0; joinErr.clear(); } else if (a == 1) setOpen = 1; else running = false; } }
          text(dl, fontMono(), 22 * K, {34 * K, S.y - 52 * K}, rgba(170, 170, 170), std::string("v") + S13_VERSION + "  ·  PREMIUM ENGINE", 0); }
        else settingsPanel(); }
      if (state == ST_INTRO) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0)); const size_t n = (size_t)(stT * 32);
        paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 430 * K, S.y * .16f}, 860 * K, rgba(225, 225, 225), INTRO[G.n], n);
        if (n >= letters(INTRO[G.n])) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .88f}, rgba(60, 220, 130, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  12:00 — ابدأ الوردية", .5f); }
      if (state == ST_PLAY || state == ST_PAUSE || state == ST_TALK || state == ST_RULES) { hud();
        if (state == ST_PLAY) { std::string prompt; const int spot = store.spotAhead(eyeNow, lookNow);
          if (spot >= 0) { static const char* A[6] = {"حاسب", "رد على التلفون", "شاشة الكاميرات", "اقرأ القواعد", "نور الواجهة", "القاطع"}; prompt = std::string("[E]  ") + (spot == Store::S_PHONE && !G.ring ? "التلفون" : A[spot]); }
          else { const int di = store.doorAhead(eyeNow, lookNow); if (di >= 0) { const Door& d = store.doors[di]; prompt = std::string("[E]  ") + (d.target > .5f ? "سكّر: " : "افتح: ") + d.name; if (d.kind == 1) prompt += d.locked ? "   ·   [R] فك القفل" : d.target < .5f ? "   ·   [R] قفّل" : ""; } }
          if (!prompt.empty()) text(dl, fontBody(), 23 * K, {S.x / 2, S.y * .6f}, rgba(240, 240, 240), prompt, .5f);
          if (stT < 10) text(dl, fontBody(), 15 * K, {S.x / 2, S.y * .9f}, rgba(220, 220, 220, (int)(255 * std::clamp(8 - stT, 0.f, 1.f))), "W A S D: مشي · Shift: ركض · Ctrl: انزل · E: استخدم · R: القفل · F: كشاف الجوال · Esc: إيقاف", .5f); }
        { const glm::mat4 VP = glm::perspective(glm::radians(fov * .78f), aspect, .04f, 300.f) * view;
          for (auto& [id, r] : rem) { const glm::vec4 c = VP * glm::vec4(r.pos + glm::vec3(0, r.crouch ? 1.45f : 2.0f, 0), 1); if (c.w < .1f) continue; const float d = glm::distance(r.pos, Pl.pos); if (d > 25) continue;
            const ImVec2 sp((c.x / c.w * .5f + .5f) * S.x, (1 - (c.y / c.w * .5f + .5f)) * S.y); text(dl, fontBody(), 17 * K, sp, rgba(230, 240, 230, (int)(220 * std::clamp(1 - d / 25, .3f, 1.f))), "لاعب " + std::to_string(id + 1), .5f); } }
        if (netMode) text(dl, fontMono(), 20 * K, {34 * K, 34 * K}, ACC, (netMode == 1 ? "HOST  " : "ONLINE  ") + std::to_string(rem.size() + 1) + "/10");
        if (toastT > 0) { toastT -= dt; text(dl, fontBody(), 24 * K, {S.x / 2, S.y * .7f}, rgba(240, 240, 240, (int)(255 * std::min(1.f, toastT))), toast, .5f); }
        if (subT > 0) { subT -= dt; text(dl, fontBody(), 26 * K, {S.x / 2, S.y * .8f}, rgba(255, 235, 200, (int)(255 * std::min(1.f, subT))), sub, .5f); } }
      if (state == ST_CCTV) { const float m = 34 * K; char b[64]; static const char* CN[4] = {"SALES FLOOR", "REGISTER", "FORECOURT", "BACK CORRIDOR"};
        std::snprintf(b, sizeof b, "CAM %d  %s", cam + 1, CN[cam]); text(dl, fontMono(), 34 * K, {m, m}, rgba(235, 235, 235), b);
        if (std::fmod(t, 1.2f) < .7f) dl->AddCircleFilled({S.x - m - 110 * K, m + 17 * K}, 8 * K, rgba(235, 30, 30)); text(dl, fontMono(), 34 * K, {S.x - m, m}, rgba(235, 235, 235), clockStr(G.clock) + ":" + std::to_string(10 + (int)(t * 7) % 50), 1);
        text(dl, fontBody(), 18 * K, {S.x / 2, S.y - 56 * K}, rgba(210, 210, 210), "1-4 أو ← →: الكاميرات  ·  E: رجوع", .5f);
        for (int i = 0; i < 4; i++) { const ImVec2 a(S.x / 2 - 100 * K + i * 52 * K, S.y - 100 * K); dl->AddRectFilled(a, {a.x + 44 * K, a.y + 28 * K}, i == cam ? rgba(230, 230, 230, 200) : rgba(255, 255, 255, 40)); text(dl, fontMono(), 24 * K, {a.x + 22 * K, a.y}, i == cam ? rgba(0, 0, 0) : rgba(230, 230, 230), std::to_string(i + 1), .5f, false); } }
      if (state == ST_RULES) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, 170)); const float w = 900 * K, h = S.y * .9f, x0 = S.x / 2 - w / 2, y0 = S.y * .05f;
        dl->AddRectFilled({x0, y0}, {x0 + w, y0 + h}, rgba(236, 231, 218)); dl->AddRect({x0, y0}, {x0 + w, y0 + h}, rgba(120, 110, 90), 0, 0, 2 * K);
        text(dl, fontTitle(), 46 * K, {S.x / 2, y0 + 18 * K}, rgba(25, 25, 25), "قواعد الوردية الليلية — بقالة الواحة 24", .5f, false); float y = y0 + 92 * K;
        for (int i = 0; i < 13; i++) { text(dl, fontMono(), 24 * K, {x0 + w - 30 * K, y}, rgba(150, 30, 30), std::to_string(i + 1) + ".", 1, false); y = paragraph(dl, fontBody(), 18.5f * K, {x0 + w - 70 * K, y}, w - 110 * K, rgba(30, 30, 30), RULES[i], std::string::npos, 1.42f) + 5 * K; }
        if (store.rule14) { text(dl, fontMono(), 26 * K, {x0 + w - 30 * K, y + 4 * K}, rgba(20, 40, 150), "14.", 1, false); paragraph(dl, fontTitle(), 24 * K, {x0 + w - 70 * K, y}, w - 110 * K, rgba(20, 40, 150), RULE14, std::string::npos, 1.3f); }
        text(dl, fontBody(), 15 * K, {x0 + 30 * K, y0 + h - 34 * K}, rgba(110, 100, 90), "— الإدارة", 0, false); }
      if (state == ST_TALK && !talk.empty()) { const Line& L = talk[std::min(talkAt, (int)talk.size() - 1)]; const float y = S.y * .66f;
        dl->AddRectFilled({S.x * .16f, y - 20 * K}, {S.x * .84f, y + 170 * K}, rgba(0, 0, 0, 200));
        text(dl, fontBody(), 22 * K, {S.x * .82f, y - 8 * K}, talkKind == 3 ? rgba(255, 90, 80) : ACC, L.who, 1);
        paragraph(dl, fontBody(), 27 * K, {S.x * .82f, y + 30 * K}, S.x * .62f, rgba(240, 240, 240), L.say, (size_t)(talkT * 40));
        const bool lastL = talkAt >= (int)talk.size() - 1;
        if (lastL && (talkKind == 2 || talkKind == 3)) { const char* A = talkKind == 2 ? "[1]  «أجيب لك منها»" : "[1]  سكّر الخط"; const char* B = talkKind == 2 ? "[2]  «خلصت، آسف»" : "[2]  كمّل اسمع";
          for (int i = 0; i < 2; i++) { const ImVec2 a(S.x * .5f - 330 * K + i * 340 * K, y + 112 * K), b(a.x + 320 * K, a.y + 44 * K); if (button(a, b, i == 0 ? A : B, false)) talkChoice = i; } }
        else text(dl, fontMono(), 22 * K, {S.x / 2, y + 128 * K}, rgba(200, 200, 200, (int)(150 + 100 * std::sin(t * 3))), "[ E ]", .5f); }
      if (state == ST_PAUSE) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, 160));
        if (!setOpen) { text(dl, fontTitle(), 60 * K, {S.x / 2, S.y * .22f}, rgba(240, 240, 240), "إيقاف مؤقت", .5f);
          const char* items[4] = {"كمّل", "القواعد", "الإعدادات", "القائمة الرئيسية"}; if (upPress) pauseSel = (pauseSel + 3) % 4; if (downPress) pauseSel = (pauseSel + 1) % 4;
          for (int i = 0; i < 4; i++) { const float y = S.y * .36f + i * 62 * K; if (button({S.x / 2 - 200 * K, y}, {S.x / 2 + 200 * K, y + 52 * K}, items[i], pauseSel == i) || (enterPress && pauseSel == i)) { snd.uiMove();
              if (i == 0) { state = ST_PLAY; lockMouse(true); } else if (i == 1) { state = ST_RULES; stT = 0; } else if (i == 2) setOpen = 1; else { if (netMode) leaveNet(""); state = ST_MENU; stT = 0; snd.ring(false); } } } }
        else settingsPanel(); }
      if (state == ST_DEAD) { if (deathT < 1.1f) { const int a = (int)(120 * (1 - deathT)); dl->AddRectFilled({0, 0}, S, rgba(120, 0, 0, a)); }
        else { const float a = std::min(1.f, (deathT - 1.1f) / 1.2f); for (int i = 0; i < 30; i++) { const float y = std::fmod(i * 97.f + t * 300, S.y); dl->AddRectFilled({0, y}, {S.x, y + 2 * K}, rgba(255, 255, 255, (int)(18 * a))); }
          text(dl, fontTitle(), 58 * K, {S.x / 2, S.y * .24f}, rgba(220, 40, 40, (int)(255 * a)), "كسرت القاعدة " + std::to_string(deathRule), .5f);
          paragraph(dl, fontBody(), 25 * K, {S.x / 2 + 380 * K, S.y * .36f}, 760 * K, rgba(225, 225, 225, (int)(255 * a)), std::string("«") + RULES[std::clamp(deathRule - 1, 0, 12)] + "»\n\n" + DEATH[std::clamp(deathRule, 0, 13)]);
          if (deathT > 2.5f && netMode == 2) text(dl, fontBody(), 22 * K, {S.x / 2, S.y * .7f}, rgba(200, 200, 200, (int)(150 + 100 * std::sin(t * 3))), "بانتظار المضيف يرجّع الوردية…", .5f);
          else if (deathT > 2.5f) { const int hour = (int)(check.clock / 60); const std::string again = "حاول مرة ثانية — من الساعة " + std::to_string(hour == 0 ? 12 : hour) + ":00";
            const char* items[2] = {again.c_str(), "القائمة الرئيسية"}; if (upPress || downPress) deadSel = 1 - deadSel;
            for (int i = 0; i < 2; i++) { const float y = S.y * .68f + i * 62 * K; if (button({S.x / 2 - 260 * K, y}, {S.x / 2 + 260 * K, y + 52 * K}, items[i], deadSel == i) || ((enterPress || ePress) && deadSel == i)) { snd.uiMove();
                if (i == 0) { restore(check); for (auto& [id, r] : rem) r.pos = glm::vec3(5.2f + (id % 3) * .8f, 0, .5f + (id % 4) * 1.1f); if (netMode == 1) net.send("B", -1); state = ST_PLAY; stT = 20; lockMouse(true); deathRule = 0; } else { if (netMode) leaveNet(""); state = ST_MENU; stT = 0; } } } } } }
      if (state == ST_DAWN) { const float a = std::min(1.f, stT / 1.5f); dl->AddRectFilledMultiColor({0, 0}, S, rgba(40, 30, 20, (int)(255 * a)), rgba(40, 30, 20, (int)(255 * a)), rgba(120, 80, 40, (int)(255 * a)), rgba(120, 80, 40, (int)(255 * a)));
        text(dl, fontMono(), 40 * K, {S.x / 2 + 430 * K, S.y * .12f}, rgba(255, 220, 140), "06:00", 1);
        paragraph(dl, fontBody(), 27 * K, {S.x / 2 + 430 * K, S.y * .22f}, 860 * K, rgba(240, 235, 225), DAWN[G.n], (size_t)(stT * 30));
        char b[96]; std::snprintf(b, sizeof b, "حاسبت %d زبون  ·  فاتك %d", G.served, G.missed); text(dl, fontBody(), 20 * K, {S.x / 2, S.y * .8f}, rgba(230, 220, 200), b, .5f);
        if (stT > 3) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .88f}, rgba(255, 230, 170, (int)(150 + 100 * std::sin(t * 3))), G.n >= 2 ? "[ E ]" : "[ E ]  الليلة الجاية", .5f); }
      if (state == ST_END) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0)); text(dl, fontTitle(), 110 * K, {S.x / 2, S.y * .3f}, rgba(240, 240, 240, (int)(255 * std::min(1.f, stT / 2))), "الوردية 13", .5f);
        text(dl, fontBody(), 24 * K, {S.x / 2, S.y * .3f + 140 * K}, rgba(200, 200, 200, (int)(255 * std::min(1.f, stT / 3))), "النهاية. شكراً إنك لعبت.", .5f);
        text(dl, fontMono(), 22 * K, {S.x / 2, S.y * .3f + 190 * K}, rgba(140, 140, 140, (int)(255 * std::min(1.f, stT / 3))), "PREMIUM GAMES  ·  PREMIUM ENGINE 1", .5f); }
      if (state == ST_LOBBY) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0, 185)); const float w = 760 * K, x0 = S.x / 2 - w / 2, x1 = x0 + w; float y = S.y * .1f;
        text(dl, fontTitle(), 54 * K, {S.x / 2, y}, rgba(240, 240, 240), "أونلاين — لين 10 لاعبين", .5f); y += 90 * K;
        if (netMode == 0) {
          if (button({x0, y}, {x1, y + 52 * K}, "استضف وردية (أنت المضيف)", false)) { if (net.host(NET_PORT, "الوردية 13", NET_MAX, "SHIFT13")) { netMode = 1; rem.clear(); joinErr.clear(); myIPs = localIPs(); openWan(); } else joinErr = "ما قدرت أفتح المنفذ " + std::to_string(NET_PORT) + ": " + net.error; }
          y += 76 * K; text(dl, fontBody(), 21 * K, {x1, y}, rgba(220, 220, 220), "انضم بعنوان المضيف (IP):", 1); y += 38 * K;
          ImGui::SetNextWindowPos({x0 + 200 * K, y}); ImGui::SetNextWindowSize({w - 200 * K, 50 * K}); ImGui::SetNextWindowBgAlpha(0);
          ImGui::Begin("##ip", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove); ImGui::SetNextItemWidth(w - 220 * K); ImGui::InputText("##ipf", ipBuf, sizeof ipBuf); ImGui::End();
          if (button({x0, y}, {x0 + 190 * K, y + 44 * K}, "انضم", false)) { std::string a = ipBuf; int port = NET_PORT; const size_t c = a.find(':'); if (c != std::string::npos) { port = std::atoi(a.c_str() + c + 1); a = a.substr(0, c); }
            if (net.join(a, port)) { netMode = 2; rem.clear(); joinErr = "يتصل…"; } else joinErr = "ما قدرت أتصل: " + net.error; }
          y += 76 * K; net.lanSearch(true); net.update(t); const auto games = net.lan(t); text(dl, fontBody(), 21 * K, {x1, y}, rgba(220, 220, 220), games.empty() ? "ما فيه ورديات على نفس الشبكة الحين" : "ورديات على نفس الشبكة:", 1); y += 40 * K;
          for (const auto& g : games) { if (g.info != "SHIFT13") continue; const std::string lab = "انضم — " + g.address + "  (" + std::to_string(g.players) + " من " + std::to_string(g.max) + ")";
            if (button({x0, y}, {x1, y + 48 * K}, lab, false)) { if (net.join(g.address, g.port)) { netMode = 2; rem.clear(); joinErr = "يتصل…"; } } y += 56 * K; }
          if (!joinErr.empty()) { text(dl, fontBody(), 20 * K, {S.x / 2, y + 10 * K}, rgba(255, 160, 120), joinErr, .5f); y += 44 * K; }
          if (button({x0, S.y * .84f}, {x1, S.y * .84f + 50 * K}, "رجوع", false) || escPress) { net.lanSearch(false); state = ST_MENU; stT = 0; } }
        else if (netMode == 1) { std::string ips; for (auto& a : myIPs) ips += (ips.empty() ? "" : "  ·  ") + a;
          text(dl, fontBody(), 21 * K, {S.x / 2, y}, rgba(200, 230, 210), "أصحابك يدخلون بعنوانك: " + (ips.empty() ? std::string("—") : ips) + "   (المنفذ " + std::to_string(NET_PORT) + ")", .5f); y += 36 * K;
          { std::string ip, msg; int st; { std::lock_guard<std::mutex> l(wan->m); ip = wan->ip; msg = wan->msg; st = wan->state; }
            const std::string line = st == 1 ? "يفتح المنفذ في الراوتر عشان أصحابك من الإنترنت…" : st == 2 ? "من الإنترنت يدخلون بعنوانك: " + (ip.empty() ? std::string("—") : ip) + "  (فتحت المنفذ في الراوتر تلقائياً)"
              : st == 3 ? msg + " — من الإنترنت افتح المنفذ " + std::to_string(NET_PORT) + " في الراوتر يدوياً" + (ip.empty() ? std::string("") : ", وعنوانك: " + ip) : "";
            text(dl, fontBody(), 17 * K, {S.x / 2, y}, st == 2 ? rgba(150, 240, 180) : st == 3 ? rgba(255, 190, 130) : rgba(190, 190, 190), line, .5f); y += 30 * K;
            text(dl, fontBody(), 15 * K, {S.x / 2, y}, rgba(160, 160, 160), "على نفس الشبكة يلقونك لحالهم في «انضم».", .5f); y += 40 * K; }
          text(dl, fontBody(), 23 * K, {x1, y}, rgba(240, 240, 240), "اللاعبين " + std::to_string(rem.size() + 1) + " من " + std::to_string(NET_MAX) + ":", 1); y += 40 * K;
          text(dl, fontBody(), 20 * K, {x1, y}, ACC, "لاعب 1 (أنت، المضيف)", 1); y += 32 * K; for (auto& [id, r] : rem) { text(dl, fontBody(), 20 * K, {x1, y}, rgba(220, 220, 220), "لاعب " + std::to_string(id + 1), 1); y += 32 * K; }
          const int prog = std::clamp(progress(), 0, 2); static const char* NN[3] = {"الأولى", "الثانية", "الثالثة"}; y = std::max(y + 20 * K, S.y * .62f);
          for (int n = 0; n < 3; n++) { if (n > prog) break; if (button({x0, y}, {x1, y + 50 * K}, std::string("ابدأ الليلة ") + NN[n] + " للكل", false)) { startNight(n); for (auto& [id, r] : rem) r.pos = glm::vec3(5.2f + (id % 3) * .8f, 0, .5f + (id % 4) * 1.1f); state = ST_INTRO; stT = 0; net.send("N " + std::to_string(n), -1); } y += 58 * K; }
          if (button({x0, S.y * .88f}, {x1, S.y * .88f + 46 * K}, "سكّر اللعبة", false) || escPress) { leaveNet(""); state = ST_MENU; stT = 0; } }
        else { text(dl, fontBody(), 24 * K, {S.x / 2, y + 40 * K}, rgba(230, 230, 230), net.connected() ? "داخل. بانتظار المضيف يبدأ الوردية…" : joinErr, .5f);
          if (button({x0, S.y * .84f}, {x1, S.y * .84f + 50 * K}, "اطلع", false) || escPress) { leaveNet(""); state = ST_MENU; stT = 0; } } }
      if (state == ST_FIRED) { dl->AddRectFilled({0, 0}, S, rgba(0, 0, 0)); text(dl, fontTitle(), 60 * K, {S.x / 2, S.y * .28f}, rgba(240, 160, 80), "انطردت", .5f);
        paragraph(dl, fontBody(), 26 * K, {S.x / 2 + 380 * K, S.y * .4f}, 760 * K, rgba(225, 225, 225), "«ثلاثة زباين طلعوا بدون حساب.» أبو ناصر ما رفع صوته. بس أشّر على الباب.\n\nالقاعدة 10. أسهل قاعدة… وأنت كسرتها.", (size_t)(stT * 30));
        if (stT > 3) text(dl, fontMono(), 24 * K, {S.x / 2, S.y * .85f}, rgba(220, 220, 220, (int)(150 + 100 * std::sin(t * 3))), "[ E ]  القائمة الرئيسية", .5f); }
      if (std::getenv("S13_FPS")) { char b[64]; std::snprintf(b, sizeof b, "%.0f fps", fps); text(dl, fontMono(), 20 * K, {10, 10}, rgba(255, 255, 0), b); } }
    pge::endFrame(AW, dshot); dshot.clear();
  }
  if (netMode == 1) upnpClose();
  return 0;
}
