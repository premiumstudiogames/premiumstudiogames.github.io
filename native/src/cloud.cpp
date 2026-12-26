// Premium Cloud client (see cloud.h). HTTPS through the system's curl: no TLS library in the engine, the OS keeps it current.
#include "cloud.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
#endif

namespace fs = std::filesystem;
namespace pge::cloud {

const char* API_KEY = "AIzaSyBLZ4t7g5S03MFQS8ZF5jKDjKER-Te_Me0";
const char* PROJECT = "premium-studio-f9bc9";
const char* BUCKET = "premium-studio-f9bc9.firebasestorage.app";
const char* RTDB = "https://premium-studio-f9bc9-default-rtdb.firebaseio.com";

// ---------------------------------------------------------------- running curl
namespace {
std::string tmpFile(const char* tag) {
  static std::atomic<unsigned> n{0}; std::random_device rd;
  fs::path p = fs::temp_directory_path() / ("pge-cloud-" + std::string(tag) + "-" + std::to_string(rd()) + "-" + std::to_string(n++));
  return p.u8string();
}
#ifdef _WIN32
std::wstring W(const std::string& s) { int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0); std::wstring w(n > 0 ? n - 1 : 0, L'\0'); if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n); return w; }
std::wstring quoteArg(const std::wstring& a) {
  std::wstring r = L"\""; int bs = 0;
  for (wchar_t c : a) { if (c == L'\\') { bs++; continue; } if (c == L'"') { r.append(bs * 2 + 1, L'\\'); r += L'"'; bs = 0; continue; } r.append(bs, L'\\'); bs = 0; r += c; }
  r.append(bs * 2, L'\\'); r += L'"'; return r;
}
#endif
// runs curl with these arguments; its output (stdout) goes to onChunk as it comes; returns its exit code (-1: could not start)
int runCurl(const std::vector<std::string>& args, const std::function<bool(const char*, size_t)>& onChunk, std::atomic<bool>* stop = nullptr) {
#ifdef _WIN32
  std::wstring cmd = L"curl.exe"; for (auto& a : args) cmd += L" " + quoteArg(W(a));
  SECURITY_ATTRIBUTES sa{sizeof sa, nullptr, TRUE}; HANDLE rd = nullptr, wr = nullptr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) return -1; SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW si{}; si.cb = sizeof si; si.dwFlags = STARTF_USESTDHANDLES; si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) { CloseHandle(rd); CloseHandle(wr); return -1; }
  CloseHandle(wr); char buf[8192]; DWORD got = 0; bool killed = false;
  for (;;) {
    if (stop && *stop) { TerminateProcess(pi.hProcess, 1); killed = true; break; }
    DWORD avail = 0; if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr)) break;
    if (!avail) { if (WaitForSingleObject(pi.hProcess, 20) == WAIT_OBJECT_0) { if (!PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) || !avail) break; } continue; }
    if (!ReadFile(rd, buf, sizeof buf, &got, nullptr) || !got) break;
    if (!onChunk(buf, got)) { TerminateProcess(pi.hProcess, 1); killed = true; break; }
  }
  WaitForSingleObject(pi.hProcess, INFINITE); DWORD code = 1; GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(rd); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); return killed ? -2 : (int)code;
#else
  int p[2]; if (pipe(p)) return -1;
  posix_spawn_file_actions_t fa; posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_adddup2(&fa, p[1], 1); posix_spawn_file_actions_adddup2(&fa, p[1], 2); posix_spawn_file_actions_addclose(&fa, p[0]);
  std::vector<char*> av; static char cu[] = "curl"; av.push_back(cu); for (auto& a : args) av.push_back(const_cast<char*>(a.c_str())); av.push_back(nullptr);
  pid_t pid; int r = posix_spawnp(&pid, "curl", &fa, nullptr, av.data(), environ); posix_spawn_file_actions_destroy(&fa); close(p[1]);
  if (r) { close(p[0]); return -1; }
  fcntl(p[0], F_SETFL, fcntl(p[0], F_GETFL) | O_NONBLOCK); char buf[8192]; bool killed = false;
  for (;;) {
    if (stop && *stop) { kill(pid, SIGTERM); killed = true; break; }
    ssize_t n = read(p[0], buf, sizeof buf);
    if (n > 0) { if (!onChunk(buf, (size_t)n)) { kill(pid, SIGTERM); killed = true; break; } continue; }
    if (n == 0) break;
    int st; if (waitpid(pid, &st, WNOHANG) == pid) { while ((n = read(p[0], buf, sizeof buf)) > 0) onChunk(buf, (size_t)n); close(p[0]); return WIFEXITED(st) ? WEXITSTATUS(st) : 1; }
    std::this_thread::sleep_for(std::chrono::milliseconds(15));
  }
  close(p[0]); int st = 0; waitpid(pid, &st, 0); return killed ? -2 : (WIFEXITED(st) ? WEXITSTATUS(st) : 1);
#endif
}
std::string readAll(const std::string& f) { std::ifstream in(fs::u8path(f), std::ios::binary); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
}  // namespace

Http request(const std::string& method, const std::string& url, const std::vector<std::string>& headers, const std::string& body,
             const std::string& uploadFile, const std::string& downloadFile, std::atomic<double>* progress) {
  Http h; std::vector<std::string> a = {"-sS", "-L", "--connect-timeout", "15", "-X", method, url, "-w", "\n@@%{http_code}"};
  for (auto& x : headers) { a.push_back("-H"); a.push_back(x); }
  std::string bodyFile;
  if (!uploadFile.empty()) { a.push_back("--data-binary"); a.push_back("@" + uploadFile); }
  else if (!body.empty() || method == "POST" || method == "PATCH" || method == "PUT") { bodyFile = tmpFile("body"); { std::ofstream o(fs::u8path(bodyFile), std::ios::binary); o << body; } a.push_back("--data-binary"); a.push_back("@" + bodyFile); }
  const std::string outFile = downloadFile.empty() ? tmpFile("out") : downloadFile; a.push_back("-o"); a.push_back(outFile);
  if (progress) { a[0] = "-S"; a.push_back("-#"); }   // progress bar on stderr (merged): "##### 42.0%"
  std::string so;
  int code = runCurl(a, [&](const char* d, size_t n) {
    so.append(d, n);
    if (progress) { size_t p = so.rfind('%'); if (p != std::string::npos && p >= 5) { size_t b = so.find_last_of(" #\r", p - 1); try { *progress = std::stod(so.substr(b + 1, p - b - 1)) / 100.0; } catch (...) {} } if (so.size() > 4096) so.erase(0, so.size() - 256); }
    return true; });
  if (!bodyFile.empty()) { std::error_code ec; fs::remove(fs::u8path(bodyFile), ec); }
  size_t at = so.rfind("@@");
  if (code == -1) { h.err = "curl"; return h; }
  if (at != std::string::npos) h.status = std::atoi(so.c_str() + at + 2);
  if (downloadFile.empty()) { h.body = readAll(outFile); std::error_code ec; fs::remove(fs::u8path(outFile), ec); }
  if (!h.ok() && h.err.empty()) h.err = h.status ? ("HTTP " + std::to_string(h.status)) : (at == std::string::npos ? so.substr(0, 300) : so.substr(0, at));
  return h;
}

bool stream(const std::string& url, const std::vector<std::string>& headers, const std::function<void(const std::string&)>& onLine, std::atomic<bool>& stop) {
  std::vector<std::string> a = {"-sS", "-N", "-L", "--connect-timeout", "15", url}; for (auto& x : headers) { a.push_back("-H"); a.push_back(x); }
  std::string buf;
  int code = runCurl(a, [&](const char* d, size_t n) {
    buf.append(d, n); size_t p;
    while ((p = buf.find('\n')) != std::string::npos) { std::string l = buf.substr(0, p); if (!l.empty() && l.back() == '\r') l.pop_back(); buf.erase(0, p + 1); onLine(l); }
    return !stop.load(); }, &stop);
  return code == 0 || code == -2;
}

// ---------------------------------------------------------------- small helpers
namespace {
struct Sha256 {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}; uint64_t len = 0; uint8_t blk[64]; size_t bl = 0;
  static uint32_t R(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
  void tr(const uint8_t* p) {
    static const uint32_t K[64] = {0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
      0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64]; for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (int i = 16; i < 64; i++) { uint32_t s0 = R(w[i - 15], 7) ^ R(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = R(w[i - 2], 17) ^ R(w[i - 2], 19) ^ (w[i - 2] >> 10); w[i] = w[i - 16] + s0 + w[i - 7] + s1; }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) { uint32_t S1 = R(e, 6) ^ R(e, 11) ^ R(e, 25), ch = (e & f) ^ (~e & g), t1 = hh + S1 + ch + K[i] + w[i], S0 = R(a, 2) ^ R(a, 13) ^ R(a, 22), mj = (a & b) ^ (a & c) ^ (b & c), t2 = S0 + mj;
      hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2; }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
  }
  void add(const uint8_t* p, size_t n) { len += n; while (n) { size_t k = std::min(n, 64 - bl); std::memcpy(blk + bl, p, k); bl += k; p += k; n -= k; if (bl == 64) { tr(blk); bl = 0; } } }
  std::string hex() { uint64_t bits = len * 8; uint8_t pad = 0x80; add(&pad, 1); uint8_t z = 0; while (bl != 56) add(&z, 1); uint8_t L[8]; for (int i = 0; i < 8; i++) L[i] = (uint8_t)(bits >> (56 - 8 * i)); add(L, 8);
    char o[65]; for (int i = 0; i < 8; i++) std::snprintf(o + i * 8, 9, "%08x", h[i]); return std::string(o, 64); }
};
}  // namespace
std::string sha256(const std::string& d) { Sha256 s; s.add((const uint8_t*)d.data(), d.size()); return s.hex(); }
std::string sha256File(const std::string& f) {
  std::ifstream in(fs::u8path(f), std::ios::binary); if (!in) return ""; Sha256 s; std::vector<char> b(1 << 20);
  while (in) { in.read(b.data(), b.size()); std::streamsize n = in.gcount(); if (n > 0) s.add((const uint8_t*)b.data(), (size_t)n); }
  return s.hex();
}
std::string urlEncode(const std::string& s) {
  std::string o; char t[4];
  for (unsigned char c : s) { if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c; else { std::snprintf(t, sizeof t, "%%%02X", c); o += t; } }
  return o;
}
std::string userError(const Http& h) {
  std::string code; try { auto j = json::parse(h.body); if (j.contains("error")) { auto& e = j["error"]; code = e.is_object() ? e.value("message", e.value("status", "")) : e.get<std::string>(); } } catch (...) {}
  if (h.err == "curl") return "ما لقينا برنامج curl في الجهاز (يجي مع ويندوز 10 وما بعده).";
  if (code.find("EMAIL_NOT_FOUND") != std::string::npos || code.find("INVALID_PASSWORD") != std::string::npos || code.find("INVALID_LOGIN_CREDENTIALS") != std::string::npos) return "الإيميل أو كلمة المرور غلط.";
  if (code.find("USER_DISABLED") != std::string::npos) return "هذا الحساب موقوف.";
  if (code.find("TOO_MANY_ATTEMPTS") != std::string::npos) return "محاولات كثيرة. جرّب بعد شوي.";
  if (h.status == 0) return "لم نتمكن من الاتصال. تأكد من اتصال الإنترنت.";
  if (h.status == 401 || h.status == 403 || code.find("PERMISSION_DENIED") != std::string::npos) return "ما عندك صلاحية لهذا.";
  if (h.status == 404) return "ما لقيناه.";
  if (h.status == 409 || code.find("ALREADY_EXISTS") != std::string::npos) return "موجود من قبل.";
  if (h.status == 429 || code.find("RESOURCE_EXHAUSTED") != std::string::npos) return "الخدمة مشغولة الحين. جرّب بعد شوي.";
  return "حدثت مشكلة غير معروفة، يرجى المحاولة مرة أخرى.";
}

// ---------------------------------------------------------------- the account
static double nowS() { return (double)std::time(nullptr); }
bool signIn(const std::string& email, const std::string& password, Session& s, std::string* err) {
  Http h = request("POST", std::string("https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=") + API_KEY, {"Content-Type: application/json"},
                   json{{"email", email}, {"password", password}, {"returnSecureToken", true}}.dump());
  if (!h.ok()) { if (err) *err = userError(h); return false; }
  try { auto j = json::parse(h.body); s.uid = j.value("localId", ""); s.email = j.value("email", email); s.idToken = j.value("idToken", ""); s.refreshToken = j.value("refreshToken", "");
    s.expires = nowS() + std::atof(j.value("expiresIn", "3600").c_str()); } catch (...) { if (err) *err = "حدثت مشكلة غير معروفة، يرجى المحاولة مرة أخرى."; return false; }
  s.username = lookupUsername(s); return s.signedIn();
}
bool refresh(Session& s, std::string* err) {
  if (s.refreshToken.empty()) { if (err) *err = "سجّل دخولك أولاً."; return false; }
  Http h = request("POST", std::string("https://securetoken.googleapis.com/v1/token?key=") + API_KEY, {"Content-Type: application/x-www-form-urlencoded"}, "grant_type=refresh_token&refresh_token=" + urlEncode(s.refreshToken));
  if (!h.ok()) { if (err) *err = h.status == 400 ? "انتهت جلستك. سجّل دخولك من جديد." : userError(h); if (h.status == 400) s.refreshToken.clear(); return false; }
  try { auto j = json::parse(h.body); s.idToken = j.value("id_token", ""); s.refreshToken = j.value("refresh_token", s.refreshToken); s.uid = j.value("user_id", s.uid); s.expires = nowS() + std::atof(j.value("expires_in", "3600").c_str()); }
  catch (...) { return false; }
  return true;
}
bool fresh(Session& s, std::string* err) { if (!s.idToken.empty() && s.expires - nowS() > 300) return true; return refresh(s, err); }

static const std::string FS = std::string("https://firestore.googleapis.com/v1/projects/") + PROJECT + "/databases/(default)/documents";
static std::vector<std::string> authH(Session& s) { return {"Authorization: Bearer " + s.idToken, "Content-Type: application/json"}; }

std::string lookupUsername(Session& s) { json d; std::string e; if (docGet(s, "profiles/" + s.uid, d, &e)) return d.value("username", std::string()); return ""; }
bool uidOfUsername(Session& s, const std::string& name, std::string& uid, std::string* err) {
  std::string n; for (char c : name) if (c != '@' && c != ' ') n += (char)std::tolower((unsigned char)c);
  json d; bool missing = false; if (!docGet(s, "usernames/" + n, d, err, &missing)) { if (missing && err) *err = "ما فيه حساب بهذا الاسم: @" + n; return false; }
  uid = d.value("uid", std::string()); return !uid.empty();
}

// ---------------------------------------------------------------- Firestore values
json toFs(const json& v) {
  if (v.is_null()) return {{"nullValue", nullptr}};
  if (v.is_boolean()) return {{"booleanValue", v.get<bool>()}};
  if (v.is_number_integer() || v.is_number_unsigned()) return {{"integerValue", std::to_string(v.get<long long>())}};
  if (v.is_number_float()) return {{"doubleValue", v.get<double>()}};
  if (v.is_string()) { const std::string& t = v.get_ref<const std::string&>(); if (t.size() > 3 && t.rfind("$ts:", 0) == 0) return {{"timestampValue", t.substr(4)}}; if (t == "$now") return {{"timestampValue", "REQUEST_TIME"}}; return {{"stringValue", t}}; }
  if (v.is_array()) { json a = json::array(); for (auto& x : v) a.push_back(toFs(x)); return {{"arrayValue", {{"values", a}}}}; }
  json f = json::object(); for (auto it = v.begin(); it != v.end(); ++it) f[it.key()] = toFs(it.value()); return {{"mapValue", {{"fields", f}}}};
}
json fromFs(const json& v) {
  if (v.contains("stringValue")) return v["stringValue"];
  if (v.contains("integerValue")) { const auto& i = v["integerValue"]; return i.is_string() ? json(std::stoll(i.get<std::string>())) : i; }
  if (v.contains("doubleValue")) return v["doubleValue"];
  if (v.contains("booleanValue")) return v["booleanValue"];
  if (v.contains("timestampValue")) return "$ts:" + v["timestampValue"].get<std::string>();
  if (v.contains("arrayValue")) { json a = json::array(); for (auto& x : v["arrayValue"].value("values", json::array())) a.push_back(fromFs(x)); return a; }
  if (v.contains("mapValue")) { json o = json::object(); const json f = v["mapValue"].value("fields", json::object()); for (auto it = f.begin(); it != f.end(); ++it) o[it.key()] = fromFs(it.value()); return o; }
  return nullptr;
}
json docFields(const json& doc) { json o = json::object(); const json f = doc.value("fields", json::object()); for (auto it = f.begin(); it != f.end(); ++it) o[it.key()] = fromFs(it.value()); return o; }
static json fsFields(const json& fields) { json f = json::object(); for (auto it = fields.begin(); it != fields.end(); ++it) f[it.key()] = toFs(it.value()); return f; }

bool docGet(Session& s, const std::string& path, json& out, std::string* err, bool* missing) {
  if (!fresh(s, err)) return false; Http h = request("GET", FS + "/" + path, authH(s));
  if (missing) *missing = h.status == 404;
  if (!h.ok()) { if (err) *err = userError(h); return false; }
  try { out = docFields(json::parse(h.body)); } catch (...) { return false; } return true;
}
// $now in a value becomes the server's time (a field transform)
static void nowFields(const json& v, const std::string& pre, std::vector<std::string>& out) {
  if (v.is_string() && v.get<std::string>() == "$now") out.push_back(pre);
  else if (v.is_object()) for (auto it = v.begin(); it != v.end(); ++it) nowFields(it.value(), pre.empty() ? it.key() : pre + "." + it.key(), out);
}
static json stripNow(const json& v) { if (v.is_object()) { json o = json::object(); for (auto it = v.begin(); it != v.end(); ++it) if (!(it.value().is_string() && it.value() == "$now")) o[it.key()] = stripNow(it.value()); return o; } return v; }
static json writeOf(const std::string& path, const json& fields, const std::vector<std::string>& mask, bool mustNotExist) {
  json w = {{"update", {{"name", std::string("projects/") + PROJECT + "/databases/(default)/documents/" + path}, {"fields", fsFields(stripNow(fields))}}}};
  std::vector<std::string> now; nowFields(fields, "", now);
  if (!mask.empty()) { json m = json::array(); for (auto& x : mask) if (std::find(now.begin(), now.end(), x) == now.end()) m.push_back(x); w["updateMask"] = {{"fieldPaths", m}}; }
  if (!now.empty()) { json t = json::array(); for (auto& p : now) t.push_back({{"fieldPath", p}, {"setToServerValue", "REQUEST_TIME"}}); w["updateTransforms"] = t; }
  if (mustNotExist) w["currentDocument"] = {{"exists", false}};
  return w;
}
bool commit(Session& s, const json& writes, std::string* err) {
  if (!fresh(s, err)) return false; json W = json::array();
  for (auto& x : writes) {
    if (x.contains("delete")) W.push_back({{"delete", std::string("projects/") + PROJECT + "/databases/(default)/documents/" + x["delete"].get<std::string>()}});
    else { std::vector<std::string> mask; if (x.contains("mask")) for (auto& m : x["mask"]) mask.push_back(m); W.push_back(writeOf(x["set"], x.value("fields", json::object()), mask, x.value("mustNotExist", false))); }
  }
  Http h = request("POST", FS + ":commit", authH(s), json{{"writes", W}}.dump());
  if (!h.ok()) { if (err) *err = userError(h); return false; } return true;
}
bool docSet(Session& s, const std::string& path, const json& fields, std::string* err, const std::vector<std::string>& mask, bool mustNotExist) {
  json w = {{"set", path}, {"fields", fields}, {"mustNotExist", mustNotExist}}; if (!mask.empty()) w["mask"] = mask; return commit(s, json::array({w}), err);
}
bool docDelete(Session& s, const std::string& path, std::string* err) { return commit(s, json::array({{{"delete", path}}}), err); }
bool query(Session& s, const std::string& parent, const json& q, std::vector<std::pair<std::string, json>>& out, std::string* err) {
  if (!fresh(s, err)) return false; Http h = request("POST", FS + (parent.empty() ? "" : "/" + parent) + ":runQuery", authH(s), json{{"structuredQuery", q}}.dump());
  if (!h.ok()) { if (err) *err = userError(h); return false; }
  try { for (auto& r : json::parse(h.body)) if (r.contains("document")) { std::string n = r["document"].value("name", ""); out.push_back({n.substr(n.rfind('/') + 1), docFields(r["document"])}); } } catch (...) { return false; }
  return true;
}

// ---------------------------------------------------------------- Storage
static std::string objUrl(const std::string& o) { return std::string("https://firebasestorage.googleapis.com/v0/b/") + BUCKET + "/o/" + urlEncode(o); }
std::string publicUrl(const std::string& o) { return objUrl(o) + "?alt=media"; }
bool upload(Session& s, const std::string& object, const std::string& file, const std::string& ct, std::string* err, std::atomic<double>* progress) {
  if (!fresh(s, err)) return false;
  Http h = request("POST", std::string("https://firebasestorage.googleapis.com/v0/b/") + BUCKET + "/o?uploadType=media&name=" + urlEncode(object), {"Authorization: Firebase " + s.idToken, "Content-Type: " + ct}, "", file, "", progress);
  if (!h.ok()) { if (err) *err = userError(h); return false; } return true;
}
bool download(Session& s, const std::string& object, const std::string& file, std::string* err, std::atomic<double>* progress) {
  if (!fresh(s, err)) return false;
  Http h = request("GET", objUrl(object) + "?alt=media", {"Authorization: Firebase " + s.idToken}, "", "", file, progress);
  if (!h.ok()) { std::error_code ec; fs::remove(fs::u8path(file), ec); if (err) *err = userError(h); return false; } return true;
}
bool exists(Session& s, const std::string& object) { std::string e; if (!fresh(s, &e)) return false; return request("GET", objUrl(object), {"Authorization: Firebase " + s.idToken}).ok(); }

// ---------------------------------------------------------------- Realtime Database
static std::string rtUrl(Session& s, const std::string& path) { return std::string(RTDB) + "/" + path + ".json?auth=" + urlEncode(s.idToken); }
bool rtPut(Session& s, const std::string& path, const json& v, std::string* err) { if (!fresh(s, err)) return false; Http h = request(v.is_null() ? "DELETE" : "PUT", rtUrl(s, path), {"Content-Type: application/json"}, v.is_null() ? "" : v.dump()); if (!h.ok()) { if (err) *err = userError(h); return false; } return true; }
bool rtPatch(Session& s, const std::string& path, const json& v, std::string* err) { if (!fresh(s, err)) return false; Http h = request("PATCH", rtUrl(s, path), {"Content-Type: application/json"}, v.dump()); if (!h.ok()) { if (err) *err = userError(h); return false; } return true; }
bool rtGet(Session& s, const std::string& path, json& out, std::string* err) { if (!fresh(s, err)) return false; Http h = request("GET", rtUrl(s, path)); if (!h.ok()) { if (err) *err = userError(h); return false; } try { out = json::parse(h.body); } catch (...) { return false; } return true; }
bool rtListen(Session& s, const std::string& path, const std::function<void(const std::string&, const std::string&, const json&)>& onEvent, std::atomic<bool>& stop) {
  while (!stop) {
    std::string e; if (!fresh(s, &e)) { std::this_thread::sleep_for(std::chrono::seconds(3)); continue; }
    std::string ev; std::atomic<bool> again{false};
    // a token lasts an hour: the stream is opened again before it ends ("auth_revoked" / "cancel" also end it)
    const double until = s.expires - 120;
    std::atomic<bool> stopOne{false}; std::thread watch([&] { while (!stop && !stopOne && (double)std::time(nullptr) < until) std::this_thread::sleep_for(std::chrono::milliseconds(200)); stopOne = true; });
    stream(rtUrl(s, path), {"Accept: text/event-stream"}, [&](const std::string& l) {
      if (l.rfind("event:", 0) == 0) { ev = l.substr(6); while (!ev.empty() && ev[0] == ' ') ev.erase(0, 1); if (ev == "auth_revoked" || ev == "cancel") stopOne = true; }
      else if (l.rfind("data:", 0) == 0 && (ev == "put" || ev == "patch")) { try { auto j = json::parse(l.substr(5)); onEvent(ev, j.value("path", "/"), j.contains("data") ? j["data"] : json()); } catch (...) {} }
    }, stopOne);
    stopOne = true; watch.join();
    if (!stop) std::this_thread::sleep_for(std::chrono::milliseconds(500));
  }
  return true;
}

}  // namespace pge::cloud
