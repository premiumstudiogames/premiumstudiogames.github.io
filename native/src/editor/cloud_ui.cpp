// Premium Cloud in the editor: the account, Publish to Premium Games (like Unreal's publishing to a store: the store page,
// pictures, editions and prices, requirements, the team, the build, Premium Games' review, done), the team project (members
// and roles, Sync / Submit, file locks, history; the project kept one file per actor) and live editing together.
// Network work runs on a thread; the UI only reads its state. All words the player / developer sees come in English and Arabic.
#include <imgui.h>
#include <glm/gtc/matrix_transform.hpp>
#include <cstring>

#include <atomic>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>

#include "../arabic.h"
#include "../cloud.h"
#include "../log.h"
#include "../zipwrite.h"
#include "editor.h"
#include "platform.h"

namespace fs = std::filesystem;
using nlohmann::json;
namespace pge {

// ---------------------------------------------------------------- words
static const char* T(const char* en, const char* ar) {
  if (!g_edLang) return en;
  static std::map<const char*, std::string> cache; auto it = cache.find(ar); if (it != cache.end()) return it->second.c_str();
  return (cache[ar] = visualText(ar)).c_str();
}
static bool hasArabic(const std::string& s);
static std::string Ts(const std::string& s) { return hasArabic(s) ? visualText(s) : s; }   // a message (Arabic from the service) shaped for the screen
static bool hasArabic(const std::string& s) { for (size_t i = 0; i + 1 < s.size(); i++) { unsigned char c = (unsigned char)s[i]; if (c == 0xD8 || c == 0xD9 || c == 0xDA || c == 0xDB) return true; } return false; }
static void arPreview(const std::string& s) { if (hasArabic(s)) { ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(170, 190, 205, 255)); ImGui::TextWrapped("%s", visualText(s).c_str()); ImGui::PopStyleColor(); } }
static std::string slurp(const fs::path& f) { std::ifstream i(f, std::ios::binary); std::stringstream ss; ss << i.rdbuf(); return ss.str(); }
static bool inputStr(const char* label, std::string& v, bool multi = false, float h = 0) {
  char buf[8192]; std::snprintf(buf, sizeof buf, "%s", v.c_str()); bool ch = multi ? ImGui::InputTextMultiline(label, buf, sizeof buf, {-1, h}) : ImGui::InputText(label, buf, sizeof buf);
  if (ch) v = buf; return ch; }

static const char* ROLES[] = {"owner", "admin", "developer", "artist", "tester"};
static const char* roleName(const std::string& r) {
  if (r == "owner") return T("Owner", "المالك"); if (r == "admin") return T("Admin", "مدير"); if (r == "developer") return T("Developer", "مطوّر");
  if (r == "artist") return T("Artist", "رسّام"); return T("Tester", "مختبِر"); }
static bool canSubmit(const std::string& r) { return r == "owner" || r == "admin" || r == "developer" || r == "artist"; }
static bool canManage(const std::string& r) { return r == "owner" || r == "admin"; }

// ---------------------------------------------------------------- state
struct CloudJob {
  std::string what; std::atomic<double> progress{-1}; std::atomic<bool> done{false}; bool ok = false; std::string msg; std::thread th;
  std::mutex m; std::string step; void say(const std::string& s) { std::lock_guard<std::mutex> l(m); step = s; } std::string now() { std::lock_guard<std::mutex> l(m); return step; }
};
struct CloudUi {
  cloud::Session s; std::mutex sm;                          // the session (the thread refreshes its token)
  char email[160] = {0}, pass[160] = {0}; std::string accMsg;
  std::shared_ptr<CloudJob> job; std::function<void(CloudJob&)> after;   // after: on the main thread when the job ends
  // publish
  json store; int step = 0; std::string pubMsg; json review; std::string storeUrl;
  // team project
  json link;                                                // .premium/cloud.json of the open project
  json proj; std::vector<std::pair<std::string, json>> locks, history, mine; std::string teamMsg; char submitMsg[300] = {0}; char addName[64] = {0}; int addRole = 2;
  std::vector<std::pair<std::string, int>> changes;         // (path, 0 changed / 1 new / 2 deleted)
  double locksAt = -100;
  // live editing
  std::atomic<bool> liveStop{true}; std::thread liveTh; bool live = false; std::mutex lm; std::vector<std::pair<std::string, json>> liveIn; json liveUsers = json::object();
  std::map<std::string, std::string> sent; double camAt = 0; std::string liveLevel;
  std::set<std::string> lockAsked;
  ~CloudUi() { liveStop = true; if (liveTh.joinable()) liveTh.join(); if (job && job->th.joinable()) job->th.join(); }
};
static std::string sessFile() { return (fs::u8path(documentsDir()) / "cloud-session.json").u8string(); }
static void saveSession(const cloud::Session& s) {
  std::error_code ec; fs::create_directories(fs::u8path(documentsDir()), ec);
  std::ofstream o(fs::u8path(sessFile())); o << json{{"uid", s.uid}, {"email", s.email}, {"username", s.username}, {"refreshToken", s.refreshToken}}.dump();
}
static void startJob(CloudUi& c, const std::string& what, std::function<void(CloudJob&)> fn, std::function<void(CloudJob&)> after = nullptr) {
  if (c.job && !c.job->done) return; if (c.job && c.job->th.joinable()) c.job->th.join();
  auto j = std::make_shared<CloudJob>(); j->what = what; c.job = j; c.after = std::move(after);
  j->th = std::thread([j, fn] { try { fn(*j); } catch (std::exception& e) { j->ok = false; j->msg = "حدثت مشكلة غير معروفة، يرجى المحاولة مرة أخرى."; logMsg(std::string("cloud: ") + e.what(), LogKind::Error); } j->done = true; });
}
static bool busy(CloudUi& c) { return c.job && !c.job->done; }
static void jobBar(CloudUi& c) {
  if (!c.job) return;
  if (!c.job->done) { const double p = c.job->progress; std::string st = c.job->now(); ImGui::TextUnformatted(Ts(st.empty() ? c.job->what : st).c_str());
    if (p >= 0) ImGui::ProgressBar((float)p, {-1, 0}); else { float t = (float)ImGui::GetTime(); ImGui::ProgressBar(-1.f * t, {-1, 0}, ""); } }
  else if (!c.job->msg.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, c.job->ok ? IM_COL32(110, 220, 140, 255) : IM_COL32(255, 120, 110, 255)); ImGui::TextWrapped("%s", Ts(c.job->msg).c_str()); ImGui::PopStyleColor(); }
}

void Editor::cloudInit() {
  if (cloud_) return; cloud_ = std::make_shared<CloudUi>(); CloudUi& c = *cloud_;
  try { auto j = json::parse(slurp(fs::u8path(sessFile()))); c.s.uid = j.value("uid", ""); c.s.email = j.value("email", ""); c.s.username = j.value("username", ""); c.s.refreshToken = j.value("refreshToken", "");
    std::snprintf(c.email, sizeof c.email, "%s", c.s.email.c_str()); } catch (...) {}
}
void Editor::cloudShutdown() { if (!cloud_) return; cloud_->liveStop = true; if (cloud_->liveTh.joinable()) cloud_->liveTh.join(); }

// ---------------------------------------------------------------- the project's link to its team project
static fs::path projDir(const Project& P) { return P.path.empty() ? fs::path() : fs::u8path(P.path).parent_path(); }
static fs::path linkFile(const Project& P) { return projDir(P) / ".premium" / "cloud.json"; }
static json loadLink(const Project& P) { try { if (!P.path.empty()) return json::parse(slurp(linkFile(P))); } catch (...) {} return json(); }
static void saveLink(const Project& P, const json& l) { std::error_code ec; fs::create_directories(linkFile(P).parent_path(), ec); std::ofstream o(linkFile(P)); o << l.dump(1); }
bool Editor::cloudLinked() const { return !P.path.empty() && fs::exists(linkFile(P)); }

// files a team project shares (everything in its folder but builds, saved games and our own bookkeeping)
static std::map<std::string, std::string> trackedFiles(const fs::path& root) {
  std::map<std::string, std::string> out; std::error_code ec;
  static const std::set<std::string> skip = {"Builds", "Saved", ".premium", "Intermediate", "node_modules", "dist"};
  for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
    if (ec) break; const std::string nm = it->path().filename().u8string();
    if (it->is_directory(ec)) { if (skip.count(nm) || (!nm.empty() && nm[0] == '.')) it.disable_recursion_pending(); continue; }
    if (nm.size() > 4 && (nm.substr(nm.size() - 4) == ".tmp" || nm.substr(nm.size() - 5) == ".mine")) continue;
    std::string rel = fs::relative(it->path(), root, ec).generic_u8string(); if (ec || rel.empty()) continue; out[rel] = it->path().u8string();
  }
  return out;
}
static std::string fileId(const std::string& rel) { return cloud::sha256(rel).substr(0, 40); }
// the file of an actor in the split project (to lock it while someone changes it)
static std::string actorFileRel(const std::string& level, const std::string& id) {
  auto key = [](const std::string& s) { std::string o; char t[4]; for (unsigned char ch : s) { if (std::isalnum(ch) || ch == '-' || ch == '_' || ch == '.') o += (char)ch; else { std::snprintf(t, sizeof t, "%%%02X", ch); o += t; } } return o; };
  return "Content/Levels/" + key(level) + "/Actors/" + key(id) + ".json"; }

// ---------------------------------------------------------------- the account window
static void accountUi(Editor& E, CloudUi& c) {
  float s = E.win.dpi;
  if (c.s.signedIn()) {
    ImGui::Text("%s  %s", T("Signed in as", "مسجّل باسم"), c.s.username.empty() ? c.s.email.c_str() : ("@" + c.s.username).c_str());
    if (ImGui::Button(T("Sign out", "تسجيل الخروج"), {140 * s, 0})) { std::lock_guard<std::mutex> l(c.sm); c.s = cloud::Session(); std::error_code ec; fs::remove(fs::u8path(sessFile()), ec); }
    return;
  }
  ImGui::TextWrapped("%s", T("Sign in with your Premium Games account to publish games and work with your team.", "سجّل دخولك بحساب بريميوم جيمز عشان تنشر ألعابك وتشتغل مع فريقك."));
  ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##em", T("Email", "الإيميل"), c.email, sizeof c.email);
  ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##pw", T("Password", "كلمة المرور"), c.pass, sizeof c.pass, ImGuiInputTextFlags_Password);
  ImGui::BeginDisabled(busy(c) || !c.email[0] || !c.pass[0]);
  if (ImGui::Button(T("Sign in", "تسجيل الدخول"), {-1, 32 * s})) {
    std::string em = c.email, pw = c.pass; std::memset(c.pass, 0, sizeof c.pass); auto* cp = &c;
    startJob(c, "يسجّل الدخول…", [cp, em, pw](CloudJob& j) { cloud::Session ns; std::string err; j.ok = cloud::signIn(em, pw, ns, &err); if (j.ok) { std::lock_guard<std::mutex> l(cp->sm); cp->s = ns; saveSession(ns); j.msg = "تم تسجيل الدخول."; } else j.msg = err; });
  }
  ImGui::EndDisabled(); jobBar(c);
}

// ---------------------------------------------------------------- Publish to Premium Games
static fs::path storeFile(const Project& P) { return projDir(P) / "Publish" / "store.json"; }
static json defaultStore(const Project& P) {
  return {{"gameId", ""}, {"title", P.name}, {"titleEn", P.name}, {"sub", ""}, {"about", P.description}, {"features", ""}, {"tags", ""}, {"genre", "Action"}, {"lang", "ar"},
          {"cover", ""}, {"shots", json::array()}, {"editions", json::array({{{"id", "std"}, {"name", P.name}, {"price", 0.0}, {"d", ""}}})},
          {"req", {{"min", {{"os", "Windows 10 64-bit"}, {"cpu", "Intel Core i3 / AMD Ryzen 3"}, {"ram", "4 GB"}, {"gpu", "OpenGL 3.3"}, {"disk", "1 GB"}}},
                   {"rec", {{"os", "Windows 11 64-bit"}, {"cpu", "Intel Core i5 / AMD Ryzen 5"}, {"ram", "8 GB"}, {"gpu", "NVIDIA GTX 1060 / AMD RX 580"}, {"disk", "2 GB"}}}}},
          {"team", json::array()}, {"version", "00.00.01"}, {"notes", ""}, {"published", json::array()}};
}
static void loadStore(Editor& E, CloudUi& c) { json d = defaultStore(E.P); try { json f = json::parse(slurp(storeFile(E.P))); for (auto& [k, v] : f.items()) d[k] = v; } catch (...) {} c.store = d; }
static void saveStore(Editor& E, CloudUi& c) { std::error_code ec; fs::create_directories(storeFile(E.P).parent_path(), ec); std::ofstream o(storeFile(E.P)); o << c.store.dump(1); }
static std::string slug(const std::string& s) { std::string o; for (unsigned char ch : s) { if (std::isalnum(ch)) o += (char)std::tolower(ch); else if (!o.empty() && o.back() != '-') o += '-'; } while (!o.empty() && o.back() == '-') o.pop_back(); return o.substr(0, 40); }
static std::string nextVersion(const std::string& v) { int a = 0, b = 0, d = 0; if (std::sscanf(v.c_str(), "%d.%d.%d", &a, &b, &d) != 3) return "00.00.01"; d++; if (d > 99) { d = 0; b++; } char t[16]; std::snprintf(t, sizeof t, "%02d.%02d.%02d", a, b, d); return t; }
static bool validVersion(const std::string& v) { int a, b, d; char x; return std::sscanf(v.c_str(), "%2d.%2d.%2d%c", &a, &b, &d, &x) == 3 && v.size() == 8; }

static const char* STEPS_EN[] = {"Store page", "Pictures", "Editions & prices", "Requirements", "Team", "Build & upload", "Review", "Done"};
static const char* STEPS_AR[] = {"صفحة المتجر", "الصور", "النسخ والأسعار", "المتطلبات", "الفريق", "البناء والرفع", "المراجعة", "تم"};
// what is still missing on a step ("" = fine)
static std::string stepProblem(CloudUi& c, int st) {
  json& S = c.store;
  if (st == 0) { if (S.value("title", "").empty() || S.value("titleEn", "").empty()) return "اكتب اسم اللعبة بالعربي والإنجليزي.";
    if (slug(S.value("titleEn", "")).size() < 3) return "الاسم الإنجليزي لازم يكون فيه 3 حروف إنجليزية أو أرقام على الأقل.";
    if (S.value("about", "").size() < 20) return "اكتب وصف للعبة (20 حرف على الأقل)."; }
  if (st == 1) { if (S.value("cover", "").empty() || !fs::exists(fs::u8path(S.value("cover", "")))) return "اختر صورة الغلاف.";
    for (auto& p : S["shots"]) if (!fs::exists(fs::u8path(p.get<std::string>()))) return "صورة من الصور ما لقيناها: " + p.get<std::string>(); }
  if (st == 2) { if (S["editions"].empty()) return "لازم نسخة وحدة على الأقل."; std::set<std::string> ids;
    for (auto& e : S["editions"]) { std::string id = e.value("id", ""); if (id.empty() || !ids.insert(id).second) return "كل نسخة لها رمز مختلف (مثل std, gold).";
      double p = e.value("price", 0.0); if (p < 0 || p > 999.99) return "السعر من 0 إلى 999.99 دولار."; if (e.value("name", "").empty()) return "اكتب اسم كل نسخة."; } }
  if (st == 5) { if (!validVersion(S.value("version", ""))) return "رقم الإصدار بهذا الشكل: 00.00.01"; for (auto& v : S["published"]) if (v == S["version"]) return "هذا الإصدار نُشر قبل. غيّر الرقم."; }
  return "";
}

static void publishJob(Editor& E, CloudUi& c) {
  // 1) the build (main thread: the editor's own packaging), then the zip
  E.packageProject(false, "Windows");
  if (!E.packageOk) { c.pubMsg = "ما قدرنا نجهّز اللعبة. شوف سجل المخرجات."; E.wPackage = true; return; }
  E.wPackage = false;
  json S = c.store; const std::string name = fs::u8path(E.packageExe).stem().u8string(), ver = S.value("version", "00.00.01");
  const fs::path zip = fs::u8path(E.packageDir).parent_path() / fs::u8path(name + "-Windows-" + ver + ".zip"); std::string zerr;
  if (!writeZip(zip.u8string(), E.packageDir, name + "/", [](const std::string&) { return false; }, &zerr)) { c.pubMsg = "ما قدرنا نسوي ملف اللعبة المضغوط: " + zerr; return; }
  const std::string projPath = E.P.path; const std::string exe = name + ".exe";
  CloudUi* cp = &c;
  startJob(c, "ينشر…", [cp, S, zip, name, exe, ver, projPath](CloudJob& j) mutable {
    cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err;
    auto fail = [&](const std::string& m) { j.ok = false; j.msg = m; };
    if (!cloud::fresh(s, &err)) return fail(err);
    // 2) the game's id: its English name; a new game takes it (nobody else can), an old one must be ours or our team's
    std::string gid = S.value("gameId", ""); if (gid.empty()) gid = slug(S.value("titleEn", ""));
    json g; bool missing = false; j.say("يتأكد من اسم اللعبة…");
    if (!cloud::docGet(s, "pc_games/" + gid, g, &err, &missing)) {
      if (!missing) return fail(err);
      if (!cloud::docSet(s, "pc_games/" + gid, {{"owner", s.uid}, {"ownerName", s.username}, {"team", {{s.uid, "owner"}}}, {"teamIds", json::array({s.uid})}, {"status", "draft"}, {"createdAt", "$now"}}, &err, {}, true))
        return fail(err.find("موجود") != std::string::npos ? "هذا الاسم مأخوذ. غيّر الاسم الإنجليزي للعبة." : err);
      g = {{"owner", s.uid}, {"team", {{s.uid, "owner"}}}};
    }
    const std::string myRole = g.contains("team") && g["team"].contains(s.uid) ? g["team"][s.uid].get<std::string>() : "";
    if (!canManage(myRole)) return fail("هذا الاسم لعبة لحساب ثاني. غيّر الاسم الإنجليزي للعبة.");
    // 3) the team: names → accounts
    json team = g.value("team", json::object()); json teamIds = json::array(); json credits = json::array();
    team[g.value("owner", s.uid)] = "owner";
    for (auto& m : S["team"]) { std::string uid; if (!cloud::uidOfUsername(s, m.value("username", ""), uid, &err)) return fail(err); if (uid != g.value("owner", "")) team[uid] = m.value("role", "developer"); credits.push_back({{"name", m.value("username", "")}, {"role", m.value("role", "developer")}}); }
    for (auto& [u, r] : team.items()) teamIds.push_back(u);
    // 4) the pictures (anyone may see them once the game is out)
    auto ext = [](const std::string& f) { std::string e = fs::u8path(f).extension().u8string(); for (auto& ch : e) ch = (char)std::tolower((unsigned char)ch); return e == ".jpeg" ? ".jpg" : e; };
    auto ctype = [](const std::string& e) { return e == ".png" ? std::string("image/png") : std::string("image/jpeg"); };
    j.say("يرفع الصور…"); std::string coverUrl; json shots = json::array();
    { std::string e = ext(S.value("cover", "")); std::string o = "media/" + gid + "/cover" + e; if (!cloud::upload(s, o, S.value("cover", ""), ctype(e), &err)) return fail(err); coverUrl = cloud::publicUrl(o); }
    int n = 0; for (auto& p : S["shots"]) { std::string f = p.get<std::string>(), e = ext(f), o = "media/" + gid + "/shot-" + std::to_string(++n) + e; if (!cloud::upload(s, o, f, ctype(e), &err)) return fail(err); shots.push_back(cloud::publicUrl(o)); }
    // 5) the build
    j.say("يرفع اللعبة…"); j.progress = 0; const std::string sha = cloud::sha256File(zip.u8string()); std::error_code ec; const uintmax_t size = fs::file_size(zip, ec);
    const std::string obj = "builds/" + gid + "/" + ver + "/" + zip.filename().u8string();
    if (!cloud::upload(s, obj, zip.u8string(), "application/zip", &err, &j.progress)) return fail(err);
    j.progress = -1;
    // 6) Premium Games' review: the build is checked (it opens, the program is in it, its size); for now every build that
    //    passes is approved at once
    j.say("مراجعة بريميوم جيمز…"); json checks = json::array(); std::vector<ZipEntry> zl; bool zipOk = readZip(zip.u8string(), zl), exeIn = false;
    for (auto& z : zl) if (z.name == name + "/" + exe) exeIn = true;
    checks.push_back({{"what", "zip"}, {"ok", zipOk}}); checks.push_back({{"what", "program"}, {"ok", exeIn}}); checks.push_back({{"what", "size"}, {"ok", size > 0 && size < (40ull << 30)}});
    const bool pass = zipOk && exeIn && size > 0;
    if (!pass) return fail("المراجعة ما وافقت: ملف اللعبة ناقص أو تالف. جهّز اللعبة من جديد.");
    // 7) the store page and the version, together
    json listing = {{"title", S["title"]}, {"titleEn", S["titleEn"]}, {"sub", S["sub"]}, {"about", S["about"]}, {"features", S["features"]}, {"tags", S["tags"]}, {"genre", S["genre"]}, {"lang", S["lang"]},
                    {"cover", coverUrl}, {"shots", shots}, {"editions", S["editions"]}, {"req", S["req"]}, {"team", team}, {"teamIds", teamIds}, {"credits", credits},
                    {"latest", ver}, {"status", "published"}, {"updatedAt", "$now"}, {"engine", PGE_VERSION}};
    json prices = json::object(); for (auto& e : S["editions"]) prices[e.value("id", "std")] = e.value("price", 0.0); listing["prices"] = prices;
    bool free = true; for (auto& e : S["editions"]) if (e.value("price", 0.0) > 0) free = false; listing["free"] = free;
    std::vector<std::string> mask; for (auto& [k, v] : listing.items()) mask.push_back(k);
    json writes = json::array({{{"set", "pc_games/" + gid}, {"fields", listing}, {"mask", mask}},
      {{"set", "pc_games/" + gid + "/versions/" + ver}, {"mustNotExist", true}, {"fields", {{"version", ver}, {"object", obj}, {"file", zip.filename().u8string()}, {"zipRoot", name + "/"}, {"exe", exe}, {"sha256", sha}, {"size", (long long)size},
        {"notes", S["notes"]}, {"by", s.uid}, {"at", "$now"}, {"review", {{"state", "approved"}, {"auto", true}, {"checks", checks}}}}}}});
    if (!cloud::commit(s, writes, &err)) return fail(err);
    { std::lock_guard<std::mutex> l(cp->sm); cp->s.idToken = s.idToken; cp->s.expires = s.expires; cp->s.refreshToken = s.refreshToken; }
    cp->review = {{"checks", checks}, {"state", "approved"}}; cp->storeUrl = "https://premiumstudiogames.github.io/#g=" + gid;
    cp->store["gameId"] = gid; cp->store["published"].push_back(ver);
    j.ok = true; j.msg = "انتشرت " + S.value("title", "") + " " + ver + ". تظهر في المتجر خلال دقائق.";
  }, [&E, cp](CloudJob& j) { if (j.ok) { cp->store["version"] = nextVersion(cp->store.value("version", "00.00.01")); saveStore(E, *cp); cp->step = 7; } else cp->step = 5; });
}

static void publishUi(Editor& E, CloudUi& c) {
  float s = E.win.dpi;
  if (!c.s.signedIn()) { accountUi(E, c); return; }
  if (c.store.is_null()) loadStore(E, c);
  json& S = c.store;
  // the steps, like a wizard: done ones green, this one bright
  for (int i = 0; i < 8; i++) { if (i) ImGui::SameLine(); const bool cur = i == c.step; ImGui::PushStyleColor(ImGuiCol_Button, cur ? IM_COL32(52, 120, 200, 255) : i < c.step ? IM_COL32(40, 110, 70, 255) : IM_COL32(45, 50, 58, 255));
    ImGui::BeginDisabled(busy(c) || i > c.step || i >= 6); if (ImGui::SmallButton(T(STEPS_EN[i], STEPS_AR[i]))) c.step = i; ImGui::EndDisabled(); ImGui::PopStyleColor(); }
  ImGui::Separator();
  ImGui::BeginChild("##pub", {0, -46 * s}, false);
  bool ch = false; const float W = ImGui::GetContentRegionAvail().x;
  auto row = [&](const char* label) { ImGui::TextUnformatted(label); ImGui::SetNextItemWidth(W); };
  switch (c.step) {
    case 0: {
      std::string t = S.value("title", ""), te = S.value("titleEn", ""), sub = S.value("sub", ""), ab = S.value("about", ""), fe = S.value("features", ""), tg = S.value("tags", "");
      row(T("Name (Arabic)", "اسم اللعبة (عربي)")); ch |= inputStr("##t", t); arPreview(t);
      row(T("Name (English, also its link)", "اسم اللعبة (إنجليزي، ويصير رابطها)")); ch |= inputStr("##te", te); ImGui::TextDisabled("premiumstudiogames.github.io/#g=%s", slug(te).c_str());
      row(T("One line under the name", "سطر تحت الاسم")); ch |= inputStr("##sub", sub); arPreview(sub);
      row(T("About the game", "عن اللعبة")); ch |= inputStr("##ab", ab, true, 110 * s); arPreview(ab);
      row(T("Features (one per line)", "المميزات (كل وحدة في سطر)")); ch |= inputStr("##fe", fe, true, 80 * s); arPreview(fe);
      row(T("Tags (commas between)", "الوسوم (بينها فواصل)")); ch |= inputStr("##tg", tg); arPreview(tg);
      static const char* G[] = {"Action", "Adventure", "Horror", "Racing", "Sports", "Strategy", "Simulation", "Building", "Shooter", "Puzzle", "RPG", "Platformer"};
      std::string ge = S.value("genre", "Action"); row(T("Genre", "النوع"));
      if (ImGui::BeginCombo("##ge", ge.c_str())) { for (auto* x : G) if (ImGui::Selectable(x, ge == x)) { ge = x; ch = true; } ImGui::EndCombo(); }
      int lang = S.value("lang", "ar") == "en"; row(T("The game's language", "لغة اللعبة")); if (ImGui::Combo("##lg", &lang, "العربية / Arabic\0English\0")) ch = true;
      if (ch) { S["title"] = t; S["titleEn"] = te; S["sub"] = sub; S["about"] = ab; S["features"] = fe; S["tags"] = tg; S["genre"] = ge; S["lang"] = lang ? "en" : "ar"; }
      break; }
    case 1: {
      ImGui::TextWrapped("%s", T("The cover shows on the store's card and the game's page (wide, like 1600 x 540). Screenshots: up to 8 (JPG or PNG).", "الغلاف يطلع في بطاقة المتجر وصفحة اللعبة (عريض، مثل 1600 × 540). لقطات الشاشة: لين 8 صور (JPG أو PNG)."));
      std::string cv = S.value("cover", ""); row(T("Cover", "الغلاف")); ImGui::SetNextItemWidth(W - 110 * s); if (inputStr("##cv", cv)) { S["cover"] = cv; ch = true; }
      ImGui::SameLine(); if (ImGui::Button(T("Choose...", "اختر..."), {100 * s, 0})) { std::string f = openFileDialog("Cover", "Pictures", "*.jpg;*.jpeg;*.png"); if (!f.empty()) { S["cover"] = f; ch = true; } }
      ImGui::Spacing(); ImGui::TextUnformatted(T("Screenshots", "لقطات الشاشة"));
      for (int i = 0; i < (int)S["shots"].size(); i++) { ImGui::PushID(i); std::string f = S["shots"][i]; ImGui::BulletText("%s", fs::u8path(f).filename().u8string().c_str()); ImGui::SameLine();
        if (ImGui::SmallButton(T("Remove", "حذف"))) { S["shots"].erase(i); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
      ImGui::BeginDisabled(S["shots"].size() >= 8);
      if (ImGui::Button(T("Add a screenshot...", "أضف لقطة..."))) { std::string f = openFileDialog("Screenshot", "Pictures", "*.jpg;*.jpeg;*.png"); if (!f.empty()) { S["shots"].push_back(f); ch = true; } }
      ImGui::EndDisabled();
      if (!hasFileDialogs()) { static char p[1024]; ImGui::SetNextItemWidth(W - 110 * s); ImGui::InputTextWithHint("##sp", T("Path of a picture", "مسار صورة"), p, sizeof p); ImGui::SameLine(); if (ImGui::Button(T("Add", "أضف")) && p[0]) { S["shots"].push_back(std::string(p)); p[0] = 0; ch = true; } }
      break; }
    case 2: {
      ImGui::TextWrapped("%s", T("Each edition is a way to buy the game (a free Demo, the full game, a Gold edition...). Price 0 = free.", "كل نسخة طريقة لشراء اللعبة (ديمو مجاني، اللعبة كاملة، نسخة ذهبية...). السعر 0 = مجانية."));
      if (ImGui::BeginTable("##eds", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn(T("Code", "الرمز"), ImGuiTableColumnFlags_WidthFixed, 80 * s); ImGui::TableSetupColumn(T("Name", "الاسم")); ImGui::TableSetupColumn(T("Price ($)", "السعر ($)"), ImGuiTableColumnFlags_WidthFixed, 90 * s);
        ImGui::TableSetupColumn(T("What's in it", "وش فيها")); ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 30 * s); ImGui::TableHeadersRow();
        for (int i = 0; i < (int)S["editions"].size(); i++) { json& e = S["editions"][i]; ImGui::PushID(i); ImGui::TableNextRow();
          std::string id = e.value("id", ""), nm = e.value("name", ""), d = e.value("d", ""); float pr = (float)e.value("price", 0.0);
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); if (inputStr("##id", id)) { e["id"] = slug(id); ch = true; }
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); if (inputStr("##nm", nm)) { e["name"] = nm; ch = true; }
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); if (ImGui::InputFloat("##pr", &pr, 0, 0, "%.2f")) { e["price"] = std::round(std::clamp(pr, 0.f, 999.99f) * 100) / 100.0; ch = true; }
          ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); if (inputStr("##d", d)) { e["d"] = d; ch = true; }
          ImGui::TableNextColumn(); if (ImGui::SmallButton("x")) { S["editions"].erase(i); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
        ImGui::EndTable(); }
      if (ImGui::Button(T("Add an edition", "أضف نسخة"))) { S["editions"].push_back({{"id", "ed" + std::to_string(S["editions"].size() + 1)}, {"name", ""}, {"price", 0.0}, {"d", ""}}); ch = true; }
      break; }
    case 3: {
      static const char* K[] = {"os", "cpu", "ram", "gpu", "disk"}; const char* L[] = {T("System", "النظام"), T("Processor", "المعالج"), T("Memory", "الذاكرة"), T("Graphics", "كرت الشاشة"), T("Storage", "المساحة")};
      for (int col = 0; col < 2; col++) { const char* key = col ? "rec" : "min"; ImGui::TextUnformatted(col ? T("Recommended", "الموصى به") : T("Minimum", "الحد الأدنى")); ImGui::Separator();
        for (int i = 0; i < 5; i++) { ImGui::PushID(col * 10 + i); std::string v = S["req"][key].value(K[i], ""); ImGui::TextUnformatted(L[i]); ImGui::SameLine(140 * s); ImGui::SetNextItemWidth(-1);
          if (inputStr("##v", v)) { S["req"][key][K[i]] = v; ch = true; } ImGui::PopID(); }
        ImGui::Spacing(); }
      break; }
    case 4: {
      ImGui::TextWrapped("%s", T("People who make the game with you: they can update its store page and publish new versions (Owner and Admin), and show in its credits.", "اللي يسوون اللعبة معك: يقدرون يحدّثون صفحتها وينشرون إصداراتها الجديدة (المالك والمدير)، وتطلع أسماؤهم في صفحتها."));
      ImGui::BulletText("@%s  ·  %s", c.s.username.c_str(), roleName("owner"));
      for (int i = 0; i < (int)S["team"].size(); i++) { json& m = S["team"][i]; ImGui::PushID(i); ImGui::BulletText("@%s", m.value("username", "").c_str()); ImGui::SameLine(220 * s);
        int r = 2; for (int k = 1; k < 5; k++) if (m.value("role", "developer") == ROLES[k]) r = k; ImGui::SetNextItemWidth(130 * s);
        if (ImGui::BeginCombo("##r", roleName(ROLES[r]))) { for (int k = 1; k < 5; k++) if (ImGui::Selectable(roleName(ROLES[k]), r == k)) { m["role"] = ROLES[k]; ch = true; } ImGui::EndCombo(); }
        ImGui::SameLine(); if (ImGui::SmallButton(T("Remove", "حذف"))) { S["team"].erase(i); ch = true; ImGui::PopID(); break; } ImGui::PopID(); }
      ImGui::SetNextItemWidth(200 * s); ImGui::InputTextWithHint("##an", T("@username", "@اسم الحساب"), c.addName, sizeof c.addName); ImGui::SameLine();
      ImGui::SetNextItemWidth(130 * s); if (ImGui::BeginCombo("##ar", roleName(ROLES[c.addRole]))) { for (int k = 1; k < 5; k++) if (ImGui::Selectable(roleName(ROLES[k]), c.addRole == k)) c.addRole = k; ImGui::EndCombo(); }
      ImGui::SameLine(); if (ImGui::Button(T("Add", "أضف")) && c.addName[0]) { std::string n = c.addName; if (n[0] == '@') n.erase(0, 1); S["team"].push_back({{"username", n}, {"role", ROLES[c.addRole]}}); c.addName[0] = 0; ch = true; }
      ImGui::TextDisabled("%s", T("Names are checked when you publish.", "الأسماء تتأكد وقت النشر."));
      break; }
    case 5: {
      std::string v = S.value("version", "00.00.01"), no = S.value("notes", "");
      row(T("Version", "الإصدار")); if (inputStr("##ver", v)) { S["version"] = v; ch = true; }
      row(T("What's new in it", "وش الجديد فيه")); if (inputStr("##no", no, true, 90 * s)) { S["notes"] = no; ch = true; } arPreview(no);
      if (!S["published"].empty()) ImGui::TextDisabled("%s %s", T("Published before:", "نُشر قبل:"), S["published"].back().get<std::string>().c_str());
      ImGui::Spacing(); ImGui::TextWrapped("%s", T("Publishing packages the game for Windows, uploads it with its pictures, and sends it to Premium Games' review.", "النشر يجهّز اللعبة لويندوز، ويرفعها مع صورها، ويرسلها لمراجعة بريميوم جيمز."));
      jobBar(c); if (!c.pubMsg.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 120, 110, 255)); ImGui::TextWrapped("%s", Ts(c.pubMsg).c_str()); ImGui::PopStyleColor(); }
      break; }
    case 7: {
      ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(110, 220, 140, 255)); ImGui::TextWrapped("%s", T("Approved by Premium Games' review and published.", "وافقت عليها مراجعة بريميوم جيمز وانتشرت.")); ImGui::PopStyleColor();
      if (c.review.contains("checks")) for (auto& k : c.review["checks"]) { std::string w = k.value("what", ""); ImGui::BulletText("%s  %s", k.value("ok", false) ? "OK" : "X",
        w == "zip" ? T("The game's file opens", "ملف اللعبة يفتح") : w == "program" ? T("The game's program is in it", "برنامج اللعبة موجود فيه") : T("Its size is fine", "حجمه مناسب")); }
      jobBar(c);
      ImGui::Spacing(); ImGui::TextWrapped("%s", T("It shows in Premium Games within a few minutes, and players get each new version by themselves.", "تطلع في بريميوم جيمز خلال دقائق، واللاعبين توصلهم الإصدارات الجديدة تلقائيًا."));
      if (!c.storeUrl.empty() && ImGui::Button(T("Open its store page", "افتح صفحتها في المتجر"))) SDL_OpenURL(c.storeUrl.c_str());
      break; }
    default: break;
  }
  ImGui::EndChild();
  if (ch) saveStore(E, c);
  ImGui::Separator();
  const std::string prob = c.step < 6 ? stepProblem(c, c.step) : "";
  if (!prob.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(240, 190, 90, 255)); ImGui::TextUnformatted(Ts(prob).c_str()); ImGui::PopStyleColor(); ImGui::SameLine(); }
  ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 250 * s);
  ImGui::BeginDisabled(c.step == 0 || c.step >= 6 || busy(c)); if (ImGui::Button(T("Back", "رجوع"), {110 * s, 30 * s})) c.step--; ImGui::EndDisabled(); ImGui::SameLine();
  if (c.step < 5) { ImGui::BeginDisabled(!prob.empty()); if (ImGui::Button(T("Next", "التالي"), {120 * s, 30 * s})) c.step++; ImGui::EndDisabled(); }
  else if (c.step == 5) { ImGui::BeginDisabled(!prob.empty() || busy(c)); bool all = true; for (int i = 0; i < 5; i++) if (!stepProblem(c, i).empty()) all = false;
    if (ImGui::Button(T("Publish", "انشر"), {120 * s, 30 * s})) { if (!all) { for (int i = 0; i < 5; i++) if (!stepProblem(c, i).empty()) { c.step = i; break; } } else { c.pubMsg.clear(); c.step = 6; publishJob(E, c); if (!c.pubMsg.empty()) c.step = 5; } }
    ImGui::EndDisabled(); }
  else if (c.step == 6) { jobBar(c); }
  else if (ImGui::Button(T("New version", "إصدار جديد"), {120 * s, 30 * s})) { c.step = 5; if (c.job) c.job->msg.clear(); }
}

// ---------------------------------------------------------------- the team project
static std::string myRole(CloudUi& c) { if (!c.proj.contains("members") || !c.proj["members"].contains(c.s.uid)) return ""; return c.proj["members"][c.s.uid].value("role", ""); }
static void refreshTeam(Editor& E, CloudUi& c, bool withHistory) {
  if (busy(c) || c.link.is_null()) return; CloudUi* cp = &c; const std::string pid = c.link.value("pid", "");
  startJob(c, "يجيب حالة الفريق…", [cp, pid, withHistory](CloudJob& j) {
    cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err; json p;
    if (!cloud::docGet(s, "pc_projects/" + pid, p, &err)) { j.msg = err; return; }
    std::vector<std::pair<std::string, json>> locks, hist;
    cloud::query(s, "pc_projects/" + pid, {{"from", json::array({{{"collectionId", "locks"}}})}, {"limit", 500}}, locks, &err);
    if (withHistory) cloud::query(s, "pc_projects/" + pid, {{"from", json::array({{{"collectionId", "changes"}}})}, {"orderBy", json::array({{{"field", {{"fieldPath", "n"}}}, {"direction", "DESCENDING"}}})}, {"limit", 30}}, hist, &err);
    { std::lock_guard<std::mutex> l(cp->sm); cp->proj = p; cp->locks = locks; if (withHistory) cp->history = hist; }
    j.ok = true;
  });
  c.locksAt = ImGui::GetTime();
}
// what changed here since the last sync
static void scanChanges(Editor& E, CloudUi& c) {
  c.changes.clear(); if (c.link.is_null()) return; const json files = c.link.value("files", json::object());
  auto cur = trackedFiles(projDir(E.P));
  for (auto& [rel, full] : cur) { auto it = files.find(rel); std::string sha = cloud::sha256File(full); if (it == files.end()) c.changes.push_back({rel, 1}); else if (it->get<std::string>() != sha) c.changes.push_back({rel, 0}); }
  for (auto it = files.begin(); it != files.end(); ++it) if (!cur.count(it.key())) c.changes.push_back({it.key(), 2});
}
static std::string lockOwner(CloudUi& c, const std::string& rel) { const std::string id = fileId(rel); for (auto& [k, v] : c.locks) if (k == id) return v.value("uid", "") == c.s.uid ? "" : v.value("name", "?"); return ""; }

// make a team project of this one (its files become the team's first change)
static void createTeamProject(Editor& E, CloudUi& c) {
  std::string err; if (!saveProjectSplit(E.P, E.P.path, &err)) { c.teamMsg = "ما قدرنا نحفظ المشروع: " + err; return; }
  const std::string pid = newId("tp"); const std::string name = E.P.name; const fs::path root = projDir(E.P); CloudUi* cp = &c; Editor* ep = &E;
  startJob(c, "يسوي مشروع الفريق…", [cp, pid, name, root](CloudJob& j) {
    cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err;
    if (!cloud::docSet(s, "pc_projects/" + pid, {{"name", name}, {"owner", s.uid}, {"members", {{s.uid, {{"role", "owner"}, {"name", s.username}}}}}, {"memberIds", json::array({s.uid})}, {"head", 0}, {"createdAt", "$now"}}, &err, {}, true)) { j.msg = err; return; }
    cloud::rtPut(s, "live/" + pid + "/owner", s.uid, &err); cloud::rtPut(s, "live/" + pid + "/members/" + s.uid, true, &err);
    j.say("يرفع ملفات المشروع…"); auto files = trackedFiles(root); json list = json::array(), map = json::object(); size_t i = 0;
    for (auto& [rel, full] : files) { j.progress = (double)(i++) / std::max<size_t>(1, files.size()); std::string sha = cloud::sha256File(full);
      if (!cloud::upload(s, "projects/" + pid + "/blobs/" + sha, full, "application/octet-stream", &err)) { j.msg = err; return; }
      std::error_code ec; list.push_back({{"path", rel}, {"sha", sha}, {"size", (long long)fs::file_size(fs::u8path(full), ec)}}); map[rel] = sha; }
    j.progress = -1;
    if (!cloud::commit(s, json::array({{{"set", "pc_projects/" + pid + "/changes/1"}, {"mustNotExist", true}, {"fields", {{"n", 1}, {"by", s.uid}, {"name", s.username}, {"message", "Project created"}, {"files", list}, {"at", "$now"}}}},
                                       {{"set", "pc_projects/" + pid}, {"mask", json::array({"head"})}, {"fields", {{"head", 1}}}}}), &err)) { j.msg = err; return; }
    std::lock_guard<std::mutex> l(cp->sm); cp->link = {{"pid", pid}, {"name", name}, {"head", 1}, {"files", map}}; j.ok = true; j.msg = "صار المشروع مشروع فريق. أضف أعضاءك.";
  }, [ep, cp](CloudJob& j) { if (j.ok) { saveLink(ep->P, cp->link); refreshTeam(*ep, *cp, true); } });
}
// bring the team's changes here
static void syncJob(Editor& E, CloudUi& c, std::function<void(CloudJob&)> then = nullptr) {
  CloudUi* cp = &c; Editor* ep = &E; const json link = c.link; const fs::path root = projDir(E.P);
  if (E.dirty) E.save();
  startJob(c, "يسحب التعديلات…", [cp, link, root](CloudJob& j) {
    cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err; const std::string pid = link.value("pid", ""); const int head = link.value("head", 0);
    std::vector<std::pair<std::string, json>> ch;
    if (!cloud::query(s, "pc_projects/" + pid, {{"from", json::array({{{"collectionId", "changes"}}})}, {"where", {{"fieldFilter", {{"field", {{"fieldPath", "n"}}}, {"op", "GREATER_THAN"}, {"value", {{"integerValue", std::to_string(head)}}}}}}},
                      {"orderBy", json::array({{{"field", {{"fieldPath", "n"}}}, {"direction", "ASCENDING"}}})}}, ch, &err)) { j.msg = err; return; }
    json files = link.value("files", json::object()); int nh = head; std::map<std::string, json> last;
    for (auto& [id, c] : ch) { nh = std::max(nh, (int)c.value("n", 0LL)); for (auto& f : c.value("files", json::array())) last[f.value("path", "")] = f; }
    int conflicts = 0; size_t i = 0;
    for (auto& [rel, f] : last) {
      j.progress = (double)(i++) / std::max<size_t>(1, last.size()); if (rel.empty() || rel.find("..") != std::string::npos) continue;
      const fs::path dst = root / fs::u8path(rel); const std::string base = files.value(rel, ""), here = fs::exists(dst) ? cloud::sha256File(dst.u8string()) : "";
      if (!here.empty() && !base.empty() && here != base && here != f.value("sha", "")) { std::error_code ec; fs::copy_file(dst, fs::path(dst.u8string() + ".mine"), fs::copy_options::overwrite_existing, ec); conflicts++; }   // both changed it: yours is kept next to it
      if (f.value("deleted", false)) { std::error_code ec; fs::remove(dst, ec); files.erase(rel); continue; }
      if (here != f.value("sha", "")) { std::error_code ec; fs::create_directories(dst.parent_path(), ec); const std::string tmp = dst.u8string() + ".tmp";
        if (!cloud::download(s, "projects/" + pid + "/blobs/" + f.value("sha", ""), tmp, &err)) { j.msg = err; return; } fs::rename(fs::u8path(tmp), dst, ec); }
      files[rel] = f.value("sha", "");
    }
    j.progress = -1; std::lock_guard<std::mutex> l(cp->sm); cp->link["files"] = files; cp->link["head"] = nh; j.ok = true;
    j.msg = ch.empty() ? "مشروعك محدّث." : std::to_string(ch.size()) + " تعديل وصلت." + (conflicts ? " " + std::to_string(conflicts) + " ملف تعدّل عندك وعندهم: نسختك محفوظة جنبه باسم .mine" : "");
  }, [ep, cp, then](CloudJob& j) { if (j.ok) { saveLink(ep->P, cp->link); const std::string path = ep->P.path; const std::string lvl = ep->level; ep->openProjectFile(path); if (ep->P.level(lvl)) ep->openLevel(lvl); scanChanges(*ep, *cp); } if (then) then(j); });
}
static void submitJob(Editor& E, CloudUi& c) {
  if (!E.save()) return; scanChanges(E, c);
  std::vector<std::pair<std::string, int>> todo; std::string blocked;
  for (auto& x : c.changes) { std::string who = lockOwner(c, x.first); if (!who.empty()) { blocked = "@" + who; continue; } todo.push_back(x); }
  if (todo.empty()) { c.teamMsg = blocked.empty() ? "ما فيه تعديلات ترفعها." : "الملفات اللي عدّلتها محجوزة عند " + blocked + "."; return; }
  CloudUi* cp = &c; Editor* ep = &E; const json link = c.link; const fs::path root = projDir(E.P); const std::string msg = c.submitMsg[0] ? c.submitMsg : "Changes";
  startJob(c, "يرفع تعديلاتك…", [cp, link, root, todo, msg](CloudJob& j) {
    cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err; const std::string pid = link.value("pid", ""); int head = link.value("head", 0);
    json p; if (!cloud::docGet(s, "pc_projects/" + pid, p, &err)) { j.msg = err; return; }
    if (p.value("head", 0LL) != head) { j.msg = "فيه تعديلات جديدة من الفريق. اسحب التعديلات أول (Sync) وبعدين ارفع."; return; }
    json list = json::array(), files = link.value("files", json::object()); size_t i = 0;
    for (auto& [rel, kind] : todo) {
      j.progress = (double)(i++) / todo.size();
      if (kind == 2) { list.push_back({{"path", rel}, {"deleted", true}}); files.erase(rel); continue; }
      const std::string full = (root / fs::u8path(rel)).u8string(), sha = cloud::sha256File(full);
      if (!cloud::exists(s, "projects/" + pid + "/blobs/" + sha) && !cloud::upload(s, "projects/" + pid + "/blobs/" + sha, full, "application/octet-stream", &err)) { j.msg = err; return; }
      std::error_code ec; list.push_back({{"path", rel}, {"sha", sha}, {"size", (long long)fs::file_size(fs::u8path(full), ec)}}); files[rel] = sha;
    }
    j.progress = -1; const int n = head + 1;
    // the change takes the next number only if nobody took it first (then: sync and submit again)
    if (!cloud::commit(s, json::array({{{"set", "pc_projects/" + pid + "/changes/" + std::to_string(n)}, {"mustNotExist", true}, {"fields", {{"n", n}, {"by", s.uid}, {"name", s.username}, {"message", msg}, {"files", list}, {"at", "$now"}}}},
                                       {{"set", "pc_projects/" + pid}, {"mask", json::array({"head"})}, {"fields", {{"head", n}}}}}), &err)) { j.msg = err.find("موجود") != std::string::npos ? "أحد من الفريق رفع قبلك. اسحب التعديلات وارفع من جديد." : err; return; }
    // the files you had checked out are released
    json rel = json::array(); for (auto& [r, k] : todo) rel.push_back({{"delete", "pc_projects/" + pid + "/locks/" + fileId(r)}}); cloud::commit(s, rel, &err);
    std::lock_guard<std::mutex> l(cp->sm); cp->link["files"] = files; cp->link["head"] = n; j.ok = true; j.msg = "ارتفعت تعديلاتك (" + std::to_string(todo.size()) + " ملف).";
  }, [ep, cp](CloudJob& j) { if (j.ok) { saveLink(ep->P, cp->link); cp->submitMsg[0] = 0; cp->changes.clear(); refreshTeam(*ep, *cp, true); } });
}
static void lockFile(CloudUi& c, const std::string& pid, const std::string& rel, bool on) {
  cloud::Session s; { std::lock_guard<std::mutex> l(c.sm); s = c.s; } CloudUi* cp = &c;
  std::thread([cp, s, pid, rel, on]() mutable { std::string err; const std::string path = "pc_projects/" + pid + "/locks/" + fileId(rel);
    bool ok = on ? cloud::docSet(s, path, {{"path", rel}, {"uid", s.uid}, {"name", s.username}, {"at", "$now"}}, &err, {}, true) : cloud::docDelete(s, path, &err);
    if (ok) { std::lock_guard<std::mutex> l(cp->sm); if (on) cp->locks.push_back({fileId(rel), {{"path", rel}, {"uid", s.uid}, {"name", s.username}}}); else cp->locks.erase(std::remove_if(cp->locks.begin(), cp->locks.end(), [&](auto& x) { return x.first == fileId(rel); }), cp->locks.end()); }
  }).detach();
}

// ---------------------------------------------------------------- live editing together
static void liveStart(Editor& E, CloudUi& c) {
  if (c.live || c.link.is_null()) return; c.live = true; c.liveStop = false; c.sent.clear(); c.liveLevel = E.level;
  const std::string pid = c.link.value("pid", ""); CloudUi* cp = &c; const std::string lvl = E.level;
  for (auto& a : E.L().actors) c.sent[a.id] = actorToJson(a);
  c.liveTh = std::thread([cp, pid, lvl] {
    cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; }
    std::string key; for (unsigned char ch : lvl) key += std::isalnum(ch) ? (char)ch : '_';
    cloud::rtListen(s, "live/" + pid + "/levels/" + key, [cp](const std::string& ev, const std::string& path, const json& data) { std::lock_guard<std::mutex> l(cp->lm); cp->liveIn.push_back({path, data}); (void)ev; }, cp->liveStop);
  });
  logMsg("Live editing: on", LogKind::Ok);
}
static void liveStop(CloudUi& c) { if (!c.live) return; c.liveStop = true; if (c.liveTh.joinable()) c.liveTh.detach(); c.live = false; c.liveUsers = json::object();
  cloud::Session s; { std::lock_guard<std::mutex> l(c.sm); s = c.s; } const std::string pid = c.link.value("pid", ""), lvl = c.liveLevel;
  std::thread([s, pid, lvl]() mutable { std::string key; for (unsigned char ch : lvl) key += std::isalnum(ch) ? (char)ch : '_'; std::string e; cloud::rtPut(s, "live/" + pid + "/levels/" + key + "/users/" + s.uid, nullptr, &e); }).detach(); }
static std::string liveKey(const std::string& lvl) { std::string key; for (unsigned char ch : lvl) key += std::isalnum(ch) ? (char)ch : '_'; return key; }
static std::string rtKey(const std::string& id) { std::string o; for (unsigned char ch : id) o += (std::isalnum(ch) || ch == '-' || ch == '_') ? (char)ch : '_'; return o; }

// after each change in the editor: changed actors go to the others; files you change are checked out for you
void Editor::cloudAfterCommit() {
  if (!cloud_) return; CloudUi& c = *cloud_;
  if (c.link.is_null() && cloudLinked()) c.link = loadLink(P);
  if (c.link.is_null() || !c.s.signedIn()) return;
  const std::string pid = c.link.value("pid", "");
  std::map<std::string, std::string> now; for (auto& a : L().actors) now[a.id] = actorToJson(a);
  json patch = json::object(); std::vector<std::string> touched;
  for (auto& [id, j] : now) { auto it = c.sent.find(id); if (it == c.sent.end() || it->second != j) { patch[rtKey(id)] = {{"j", j}, {"by", c.s.uid}}; touched.push_back(id); } }
  for (auto& [id, j] : c.sent) if (!now.count(id)) { patch[rtKey(id)] = nullptr; touched.push_back(id); }
  c.sent = now;
  // auto check-out (like Perforce): the first change to an actor's file locks it for you; someone else's lock is told at once
  if (canSubmit(myRole(c))) for (auto& id : touched) { const std::string rel = actorFileRel(level, id); const std::string who = lockOwner(c, rel);
    if (!who.empty()) { notify(Ts("هذا محجوز عند @" + who + ": تعديلك يبقى عندك وما يرتفع لين يفكّه.")); continue; }
    if (!c.lockAsked.count(rel)) { c.lockAsked.insert(rel); lockFile(c, pid, rel, true); } }
  if (c.live && !patch.empty()) { cloud::Session s; { std::lock_guard<std::mutex> l(c.sm); s = c.s; } const std::string path = "live/" + pid + "/levels/" + liveKey(level) + "/actors";
    std::thread([s, path, patch]() mutable { std::string e; cloud::rtPatch(s, path, patch, &e); }).detach(); }
}
// each frame: what the others changed comes in; your camera goes out; their cameras show in the viewport
void Editor::cloudFrame(Frame& f) {
  if (!cloud_) return; CloudUi& c = *cloud_; if (!c.live) return;
  if (level != c.liveLevel) { liveStop(c); return; }
  std::vector<std::pair<std::string, json>> in; { std::lock_guard<std::mutex> l(c.lm); in.swap(c.liveIn); }
  bool changed = false;
  auto applyActor = [&](const std::string& key, const json& v) {
    Level& lv = L(); auto it = std::find_if(lv.actors.begin(), lv.actors.end(), [&](const Actor& a) { return rtKey(a.id) == key; });
    if (v.is_null()) { if (it != lv.actors.end()) { c.sent.erase(it->id); lv.actors.erase(it); changed = true; } return; }
    if (!v.is_object() || v.value("by", "") == c.s.uid || !v.contains("j")) return;
    Actor a; if (!actorFromJson(v["j"].get<std::string>(), a)) return;
    if (it != lv.actors.end()) *it = a; else lv.actors.push_back(a); c.sent[a.id] = actorToJson(a); changed = true;
  };
  for (auto& [path, data] : in) {
    if (path == "/") { if (data.is_object()) { if (data.contains("users")) c.liveUsers = data["users"]; if (data.contains("actors") && data["actors"].is_object()) for (auto& [k, v] : data["actors"].items()) applyActor(k, v); } continue; }
    if (path.rfind("/users", 0) == 0) { if (path == "/users") c.liveUsers = data.is_object() ? data : json::object(); else { std::string u = path.substr(7); if (data.is_null()) c.liveUsers.erase(u); else c.liveUsers[u] = data; } continue; }
    if (path.rfind("/actors", 0) == 0) { if (path == "/actors") { if (data.is_object()) for (auto& [k, v] : data.items()) applyActor(k, v); } else { std::string rest = path.substr(8); size_t sl = rest.find('/'); std::string k = rest.substr(0, sl);
        if (sl == std::string::npos) applyActor(k, data); } }
  }
  if (changed) { dirty = true; if (!actor(sel)) sel.clear(); }
  const double t = ImGui::GetTime();
  if (t - c.camAt > 0.5) { c.camAt = t; cloud::Session s; { std::lock_guard<std::mutex> l(c.sm); s = c.s; } const std::string path = "live/" + c.link.value("pid", "") + "/levels/" + liveKey(level) + "/users/" + s.uid;
    json me = {{"name", s.username}, {"cam", {camPos.x, camPos.y, camPos.z}}, {"sel", sel}, {"at", (long long)std::time(nullptr)}};
    std::thread([s, path, me]() mutable { std::string e; cloud::rtPut(s, path, me, &e); }).detach(); }
  for (auto& [u, d] : c.liveUsers.items()) { if (u == c.s.uid || !d.is_object() || !d.contains("cam")) continue; if ((long long)std::time(nullptr) - d.value("at", 0LL) > 20) continue;
    glm::vec3 p(d["cam"][0].get<float>(), d["cam"][1].get<float>(), d["cam"][2].get<float>());
    TextItem ti; ti.text = "@" + d.value("name", std::string("?")); ti.model = glm::translate(glm::mat4(1), p + glm::vec3(0, 0.35f, 0)); ti.color = {0.35f, 0.85f, 1.f}; ti.size = 0.3f; f.texts.push_back(ti); }
}

static void teamUi(Editor& E, CloudUi& c) {
  float s = E.win.dpi;
  if (!c.s.signedIn()) { accountUi(E, c); return; }
  if (!E.hasProject || E.P.path.empty()) { ImGui::TextWrapped("%s", T("Save the project first.", "احفظ المشروع أول.")); return; }
  if (c.link.is_null() && E.cloudLinked()) { c.link = loadLink(E.P); refreshTeam(E, c, true); }
  if (c.link.is_null()) {
    ImGui::TextWrapped("%s", T("Make this a team project: it goes to Premium Cloud, you add your team by their account names, and everyone works on it: Sync brings the others' changes, Submit sends yours, and a file someone is changing is locked for them.",
      "خلّ هذا المشروع مشروع فريق: يرتفع على Premium Cloud، وتضيف فريقك بأسماء حساباتهم، والكل يشتغل عليه: «اسحب» يجيب تعديلات الباقين، و«ارفع» يرسل تعديلاتك، والملف اللي أحد يعدّله ينحجز له."));
    ImGui::BeginDisabled(busy(c)); if (ImGui::Button(T("Make it a team project", "خلّه مشروع فريق"), {-1, 34 * s})) createTeamProject(E, c); ImGui::EndDisabled();
    jobBar(c); if (!c.teamMsg.empty()) ImGui::TextWrapped("%s", Ts(c.teamMsg).c_str()); return;
  }
  const std::string pid = c.link.value("pid", ""), role = myRole(c);
  ImGui::Text("%s  ·  %s %d  ·  %s", c.link.value("name", "").c_str(), T("change", "تعديل"), c.link.value("head", 0), role.empty() ? "…" : roleName(role));
  if (ImGui::GetTime() - c.locksAt > 30 && !busy(c)) refreshTeam(E, c, false);
  ImGui::Separator();
  if (ImGui::BeginTabBar("##team")) {
    if (ImGui::BeginTabItem(T("Changes", "التعديلات"))) {
      ImGui::BeginDisabled(busy(c));
      if (ImGui::Button(T("Sync (get the team's changes)", "اسحب (جيب تعديلات الفريق)"), {-1, 30 * s})) syncJob(E, c);
      ImGui::EndDisabled();
      if (ImGui::Button(T("Look for my changes", "شوف تعديلاتي"))) { E.save(); scanChanges(E, c); }
      ImGui::BeginChild("##ch", {0, 150 * s}, true);
      if (c.changes.empty()) ImGui::TextDisabled("%s", T("No changes found yet (press the button above).", "ما فيه تعديلات (اضغط الزر فوق)."));
      for (auto& [rel, k] : c.changes) { std::string who = lockOwner(c, rel); ImGui::TextColored(k == 1 ? ImVec4(.4f, .9f, .5f, 1) : k == 2 ? ImVec4(1, .5f, .45f, 1) : ImVec4(.9f, .85f, .5f, 1), "%s %s%s", k == 1 ? "+" : k == 2 ? "-" : "~", rel.c_str(), who.empty() ? "" : ("   [@" + who + "]").c_str()); }
      ImGui::EndChild();
      ImGui::SetNextItemWidth(-1); ImGui::InputTextWithHint("##sm", T("What did you change?", "وش عدّلت؟"), c.submitMsg, sizeof c.submitMsg); arPreview(c.submitMsg);
      ImGui::BeginDisabled(busy(c) || !canSubmit(role)); if (ImGui::Button(T("Submit my changes", "ارفع تعديلاتي"), {-1, 30 * s})) submitJob(E, c); ImGui::EndDisabled();
      if (!canSubmit(role) && !role.empty()) ImGui::TextDisabled("%s", T("Testers sync and play only.", "المختبِر يسحب ويجرب بس."));
      jobBar(c); if (!c.teamMsg.empty()) ImGui::TextWrapped("%s", Ts(c.teamMsg).c_str());
      ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem(T("Locked files", "الملفات المحجوزة"))) {
      std::vector<std::pair<std::string, json>> L; { std::lock_guard<std::mutex> l(c.sm); L = c.locks; }
      if (L.empty()) ImGui::TextDisabled("%s", T("Nobody has a file checked out.", "ما أحد حاجز ملف."));
      for (auto& [id, v] : L) { ImGui::PushID(id.c_str()); ImGui::BulletText("%s  ·  @%s", v.value("path", "").c_str(), v.value("name", "").c_str());
        if (v.value("uid", "") == c.s.uid || canManage(role)) { ImGui::SameLine(); if (ImGui::SmallButton(T("Release", "فكّ"))) { lockFile(c, pid, v.value("path", ""), false); c.lockAsked.erase(v.value("path", "")); } } ImGui::PopID(); }
      ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem(T("Members", "الأعضاء"))) {
      json members; { std::lock_guard<std::mutex> l(c.sm); members = c.proj.value("members", json::object()); }
      for (auto& [uid, m] : members.items()) { ImGui::PushID(uid.c_str()); ImGui::BulletText("@%s", m.value("name", "").c_str()); ImGui::SameLine(220 * s); ImGui::TextUnformatted(roleName(m.value("role", "")));
        if (canManage(role) && m.value("role", "") != "owner") { ImGui::SameLine(); if (ImGui::SmallButton(T("Remove", "حذف"))) { CloudUi* cp = &c; std::string u = uid; Editor* ep = &E;
            startJob(c, "يحذف العضو…", [cp, pid, u](CloudJob& j) { cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err; json p; if (!cloud::docGet(s, "pc_projects/" + pid, p, &err)) { j.msg = err; return; }
              json mem = p.value("members", json::object()); mem.erase(u); json ids = json::array(); for (auto& [k, v] : mem.items()) ids.push_back(k);
              j.ok = cloud::docSet(s, "pc_projects/" + pid, {{"members", mem}, {"memberIds", ids}}, &err, {"members", "memberIds"}); cloud::rtPut(s, "live/" + pid + "/members/" + u, nullptr, &err); j.msg = j.ok ? "انحذف." : err; },
              [ep, cp](CloudJob& j) { if (j.ok) refreshTeam(*ep, *cp, false); }); } }
        ImGui::PopID(); }
      if (canManage(role)) {
        ImGui::Separator(); ImGui::SetNextItemWidth(200 * s); ImGui::InputTextWithHint("##tn", T("@username", "@اسم الحساب"), c.addName, sizeof c.addName); ImGui::SameLine();
        ImGui::SetNextItemWidth(130 * s); if (ImGui::BeginCombo("##trl", roleName(ROLES[c.addRole]))) { for (int k = 1; k < 5; k++) if (ImGui::Selectable(roleName(ROLES[k]), c.addRole == k)) c.addRole = k; ImGui::EndCombo(); }
        ImGui::SameLine(); ImGui::BeginDisabled(busy(c) || !c.addName[0]);
        if (ImGui::Button(T("Add", "أضف"))) { std::string n = c.addName; c.addName[0] = 0; const std::string r = ROLES[c.addRole]; CloudUi* cp = &c; Editor* ep = &E;
          startJob(c, "يضيف العضو…", [cp, pid, n, r](CloudJob& j) { cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err, uid;
            if (!cloud::uidOfUsername(s, n, uid, &err)) { j.msg = err; return; } json p; if (!cloud::docGet(s, "pc_projects/" + pid, p, &err)) { j.msg = err; return; }
            json mem = p.value("members", json::object()); std::string clean = n; if (!clean.empty() && clean[0] == '@') clean.erase(0, 1); mem[uid] = {{"role", r}, {"name", clean}};
            json ids = json::array(); for (auto& [k, v] : mem.items()) ids.push_back(k);
            j.ok = cloud::docSet(s, "pc_projects/" + pid, {{"members", mem}, {"memberIds", ids}}, &err, {"members", "memberIds"}); if (j.ok) cloud::rtPut(s, "live/" + pid + "/members/" + uid, true, &err);
            j.msg = j.ok ? "انضاف @" + clean + ". يفتح المشروع من: ملف > مشاريع الفريق." : err; }, [ep, cp](CloudJob& j) { if (j.ok) refreshTeam(*ep, *cp, false); }); }
        ImGui::EndDisabled(); }
      jobBar(c);
      ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem(T("History", "السجل"))) {
      std::vector<std::pair<std::string, json>> H; { std::lock_guard<std::mutex> l(c.sm); H = c.history; }
      if (ImGui::SmallButton(T("Refresh", "تحديث"))) refreshTeam(E, c, true);
      for (auto& [id, h] : H) { ImGui::Text("#%lld  @%s", (long long)h.value("n", 0LL), h.value("name", "").c_str()); ImGui::SameLine(); std::string m = h.value("message", ""); ImGui::TextUnformatted(hasArabic(m) ? visualText(m).c_str() : m.c_str());
        ImGui::SameLine(); ImGui::TextDisabled("(%d)", (int)h.value("files", json::array()).size()); }
      ImGui::EndTabItem(); }
    if (ImGui::BeginTabItem(T("Live editing", "التعديل المباشر"))) {
      ImGui::TextWrapped("%s", T("Work on the same level at the same time: everyone's changes show for the others as they make them, and you see where each one is.", "اشتغلوا على نفس المستوى في نفس الوقت: تعديلات كل واحد تطلع للباقين وهو يسويها، وتشوف وين كل واحد."));
      if (!c.live) { ImGui::BeginDisabled(role.empty()); if (ImGui::Button(T("Join the live session", "ادخل الجلسة المباشرة"), {-1, 32 * s})) liveStart(E, c); ImGui::EndDisabled(); }
      else { if (ImGui::Button(T("Leave the live session", "اطلع من الجلسة المباشرة"), {-1, 32 * s})) liveStop(c);
        ImGui::TextUnformatted(T("In the session:", "في الجلسة:")); for (auto& [u, d] : c.liveUsers.items()) if (d.is_object() && (long long)std::time(nullptr) - d.value("at", 0LL) < 20) ImGui::BulletText("@%s", d.value("name", std::string("?")).c_str()); }
      ImGui::EndTabItem(); }
    ImGui::EndTabBar();
  }
}

// open a team project you were added to: the latest version comes into Documents/PremiumEngine/Projects/<name>
static void teamProjectsUi(Editor& E, CloudUi& c) {
  static std::vector<std::pair<std::string, json>> list; static bool asked = false;
  if (!asked && !busy(c)) { asked = true; CloudUi* cp = &c;
    startJob(c, "يجيب مشاريع فريقك…", [cp](CloudJob& j) { cloud::Session s; { std::lock_guard<std::mutex> l(cp->sm); s = cp->s; } std::string err; std::vector<std::pair<std::string, json>> out;
      j.ok = cloud::query(s, "", {{"from", json::array({{{"collectionId", "pc_projects"}}})}, {"where", {{"fieldFilter", {{"field", {{"fieldPath", "memberIds"}}}, {"op", "ARRAY_CONTAINS"}, {"value", {{"stringValue", s.uid}}}}}}}, {"limit", 100}}, out, &err);
      if (j.ok) { std::lock_guard<std::mutex> l(cp->sm); list = out; } else j.msg = err; }); }
  std::vector<std::pair<std::string, json>> L; { std::lock_guard<std::mutex> l(c.sm); L = list; }
  for (auto& [pid, p] : L) { ImGui::PushID(pid.c_str()); ImGui::BulletText("%s", p.value("name", "").c_str()); ImGui::SameLine();
    if (ImGui::SmallButton(T("Open", "افتح"))) {
      fs::path dir = fs::u8path(projectsDir()) / fs::u8path(p.value("name", pid)); std::string nm = p.value("name", pid); for (char& ch : nm) if (!std::isalnum((unsigned char)ch) && ch != '-' && ch != '_') ch = '_';
      fs::path file = dir / fs::u8path(nm + ".pge.json"); std::error_code ec; fs::create_directories(dir, ec);
      if (!fs::exists(dir / ".premium" / "cloud.json")) { json lk = {{"pid", pid}, {"name", p.value("name", "")}, {"head", 0}, {"files", json::object()}}; fs::create_directories(dir / ".premium", ec); std::ofstream o(dir / ".premium" / "cloud.json"); o << lk.dump(1); }
      // bring everything, then open the project file the team made
      Editor* ep = &E; CloudUi* cp = &c; json lk = json::parse(slurp(dir / ".premium" / "cloud.json")); cp->link = lk;
      Project tmp; tmp.path = file.u8string(); E.P.path = file.u8string();
      syncJob(E, c, [ep, cp, dir](CloudJob& j) { if (!j.ok) return; for (auto& f : fs::directory_iterator(dir)) if (f.path().u8string().size() > 9 && f.path().u8string().substr(f.path().u8string().size() - 9) == ".pge.json") { ep->openProjectFile(f.path().u8string()); cp->link = loadLink(ep->P); break; } });
      E.wTeam = true; }
    ImGui::PopID(); }
  if (L.empty() && c.job && c.job->done) ImGui::TextDisabled("%s", T("No team projects yet.", "ما فيه مشاريع فريق للحين."));
  if (ImGui::SmallButton(T("Refresh", "تحديث"))) asked = false;
}

void Editor::cloudTestState(int st) {
  cloudInit(); CloudUi& c = *cloud_; c.s.uid = "test"; c.s.username = "tester"; c.s.refreshToken = "x"; c.s.idToken = "x"; c.s.expires = 4e9;
  if (c.store.is_null()) loadStore(*this, c);
  if (st == 1) c.store["cover"] = (fs::u8path(exeDir()) / "assets" / "textures" / "grid.png").u8string();
  if (st == 4) c.store["team"] = json::array({{{"username", "sara"}, {"role", "admin"}}, {{"username", "omar"}, {"role", "artist"}}});
  if (st == 7) c.review = {{"checks", json::array({{{"what", "zip"}, {"ok", true}}, {{"what", "program"}, {"ok", true}}, {{"what", "size"}, {"ok", true}}})}};
  c.step = st; wPublish = true;
}
void Editor::drawCloud() {
  cloudInit(); CloudUi& c = *cloud_;
  if (c.job && c.job->done && c.after) { auto a = c.after; c.after = nullptr; a(*c.job); }
  float s = win.dpi; ImGuiViewport* v = ImGui::GetMainViewport();
  auto begin = [&](const char* title, bool* open, ImVec2 size) { if (!*open) return false; ImGui::SetNextWindowPos({v->Pos.x + v->Size.x / 2, v->Pos.y + v->Size.y / 2}, ImGuiCond_Appearing, {0.5f, 0.5f}); ImGui::SetNextWindowSize(size, ImGuiCond_Appearing);
    if (!ImGui::Begin(title, open, ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse)) { ImGui::End(); return false; } return true; };
  if (begin((std::string(T("Premium Cloud", "Premium Cloud")) + "###pcAcc").c_str(), &wCloud, {460 * s, 0})) {
    accountUi(*this, c);
    if (c.s.signedIn()) { ImGui::Separator(); ImGui::TextUnformatted(T("Team projects you are in", "مشاريع الفريق اللي أنت فيها")); teamProjectsUi(*this, c); jobBar(c); }
    ImGui::End(); }
  if (begin((std::string(T("Publish to Premium Games", "النشر في بريميوم جيمز")) + "###pcPub").c_str(), &wPublish, {760 * s, 600 * s})) { publishUi(*this, c); ImGui::End(); }
  if (begin((std::string(T("Team project", "مشروع الفريق")) + "###pcTeam").c_str(), &wTeam, {620 * s, 520 * s})) { teamUi(*this, c); ImGui::End(); }
  if (c.live && !wTeam && c.liveStop) c.live = false;
}

}  // namespace pge
