// BLOCK I (C++): the network (net.h). Plain sockets, non-blocking, on Windows (Winsock) and Linux.
#include "net.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
using sock_t = SOCKET;
static int lastErr() { return WSAGetLastError(); }
static bool wouldBlock(int e) { return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS || e == WSAEALREADY; }
static void closeS(intptr_t s) { if (s != -1) closesocket((SOCKET)s); }
static void nonBlock(intptr_t s) { u_long on = 1; ioctlsocket((SOCKET)s, FIONBIO, &on); }
struct WsaInit { WsaInit() { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); } } g_wsa;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
using sock_t = int;
static int lastErr() { return errno; }
static bool wouldBlock(int e) { return e == EWOULDBLOCK || e == EAGAIN || e == EINPROGRESS; }
static void closeS(intptr_t s) { if (s != -1) close((int)s); }
static void nonBlock(intptr_t s) { fcntl((int)s, F_SETFL, fcntl((int)s, F_GETFL, 0) | O_NONBLOCK); }
#endif

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

namespace blocki {
namespace {
#ifdef _WIN32
constexpr int NOSIG = 0;
#else
constexpr int NOSIG = MSG_NOSIGNAL;
#endif
void noDelay(intptr_t s) { int on = 1; setsockopt((sock_t)s, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof on); }
}

Net::~Net() { stop(); }

void Net::stop() {
  for (auto& p : peers_) closeS(p.s); peers_.clear(); closeS(ls_); ls_ = -1; closeS(srv_.s); srv_ = Peer(); closeS(ub_); ub_ = -1; role = NONE; hostAddr.clear();
}

bool Net::host(int port, std::string& err) {
  stop(); const intptr_t s = (intptr_t)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == -1) { err = "ما قدرت أفتح الاتصال"; return false; }
  int on = 1; setsockopt((sock_t)s, SOL_SOCKET, SO_REUSEADDR, (const char*)&on, sizeof on);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind((sock_t)s, (sockaddr*)&a, sizeof a) != 0 || listen((sock_t)s, 16) != 0) { closeS(s); err = "المنفذ " + std::to_string(port) + " مشغول"; return false; }
  nonBlock(s); ls_ = s; role = HOST;
  ub_ = (intptr_t)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (ub_ != -1) { int b = 1; setsockopt((sock_t)ub_, SOL_SOCKET, SO_BROADCAST, (const char*)&b, sizeof b); nonBlock(ub_); }
  return true;
}

bool Net::join(const std::string& addr0, std::string& err) {
  stop(); std::string addr = addr0, port = std::to_string(NET_PORT); while (!addr.empty() && addr.back() == ' ') addr.pop_back(); while (!addr.empty() && addr[0] == ' ') addr.erase(0, 1);
  const size_t c = addr.rfind(':'); if (c != std::string::npos) { port = addr.substr(c + 1); addr = addr.substr(0, c); }
  if (addr.empty()) { err = "اكتب عنوان اللعبة"; return false; }
  addrinfo hints{}, *res = nullptr; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
  if (getaddrinfo(addr.c_str(), port.c_str(), &hints, &res) != 0 || !res) { err = "العنوان غلط"; return false; }
  const intptr_t s = (intptr_t)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == -1) { freeaddrinfo(res); err = "ما قدرت أفتح الاتصال"; return false; }
  nonBlock(s); const int r = connect((sock_t)s, res->ai_addr, (int)res->ai_addrlen); freeaddrinfo(res);
  if (r != 0 && !wouldBlock(lastErr())) { closeS(s); err = "ما قدرنا نوصل للعبة"; return false; }
  fd_set w; FD_ZERO(&w); FD_SET((sock_t)s, &w); timeval tv{5, 0};
  if (select((int)s + 1, nullptr, &w, nullptr, &tv) <= 0) { closeS(s); err = "ما رد صاحب اللعبة. تأكد من العنوان وإنه فاتح اللعبة للشبكة"; return false; }
  int e = 0; socklen_t el = sizeof e; getsockopt((sock_t)s, SOL_SOCKET, SO_ERROR, (char*)&e, &el); if (e) { closeS(s); err = "رفض جهاز صاحب اللعبة الاتصال"; return false; }
  noDelay(s); srv_ = Peer(); srv_.s = s; role = CLIENT; hostAddr = addr + ":" + port; return true;
}

void Net::frame(Peer& p, const std::string& d) { const uint32_t n = (uint32_t)d.size(); const char h[4] = {(char)(n >> 24), (char)(n >> 16), (char)(n >> 8), (char)n}; p.out.append(h, 4); p.out += d; }
bool Net::flush(Peer& p) {
  while (!p.out.empty()) { const int n = (int)::send((sock_t)p.s, p.out.data(), (int)std::min<size_t>(p.out.size(), 1 << 16), NOSIG);
    if (n > 0) { p.out.erase(0, (size_t)n); continue; } if (n < 0 && wouldBlock(lastErr())) return true; return false; }
  return p.out.size() < (64u << 20); }   // a player who can't keep up (64 MB waiting) is let go
bool Net::readFrames(Peer& p, std::vector<NetMsg>& msgs, int from) {
  char buf[65536];
  for (;;) { const int n = (int)recv((sock_t)p.s, buf, sizeof buf, 0); if (n > 0) { p.in.append(buf, (size_t)n); continue; } if (n == 0) return false; if (wouldBlock(lastErr())) break; return false; }
  size_t at = 0;
  while (p.in.size() - at >= 4) { const unsigned char* h = (const unsigned char*)p.in.data() + at; const uint32_t len = ((uint32_t)h[0] << 24) | ((uint32_t)h[1] << 16) | ((uint32_t)h[2] << 8) | h[3];
    if (len > (256u << 20)) return false; if (p.in.size() - at - 4 < len) break; msgs.push_back({from, p.in.substr(at + 4, len)}); at += 4 + len; }
  if (at) p.in.erase(0, at); return true; }

void Net::send(int to, const std::string& d) {
  if (role == CLIENT) { frame(srv_, d); return; }
  for (auto& p : peers_) if (p.id == to) frame(p, d); }
void Net::sendAll(const std::string& d, int except) { if (role == CLIENT) { frame(srv_, d); return; } for (auto& p : peers_) if (p.id != except) frame(p, d); }
void Net::kick(int id) { for (auto& p : peers_) if (p.id == id) { flush(p); closeS(p.s); p.s = -1; } }

void Net::poll(std::vector<NetMsg>& msgs, std::vector<NetEvent>& evs) {
  if (role == HOST) {
    for (;;) { sockaddr_in a{}; socklen_t al = sizeof a; const intptr_t s = (intptr_t)accept((sock_t)ls_, (sockaddr*)&a, &al); if (s == -1 || (sock_t)s == (sock_t)~0) break;
      nonBlock(s); noDelay(s); Peer p; p.s = s; p.id = next_++; { char ipb[64] = {0}; inet_ntop(AF_INET, &a.sin_addr, ipb, sizeof ipb); p.ip = ipb; } peers_.push_back(p); evs.push_back({1, p.id, ""}); }
    for (size_t i = 0; i < peers_.size();) { Peer& p = peers_[i]; const bool ok = p.s != -1 && readFrames(p, msgs, p.id) && flush(p);
      if (!ok) { closeS(p.s); evs.push_back({2, p.id, ""}); peers_.erase(peers_.begin() + i); } else i++; }
  } else if (role == CLIENT) {
    if (!readFrames(srv_, msgs, 0) || !flush(srv_)) { closeS(srv_.s); srv_ = Peer(); role = NONE; evs.push_back({3, 0, "انقطع الاتصال باللعبة"}); }
  }
}

std::vector<std::string> Net::localIPs() {   // the address others on the network reach this computer at (no packet is sent)
  std::vector<std::string> out; const intptr_t s = (intptr_t)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (s == -1) return out;
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(53); inet_pton(AF_INET, "8.8.8.8", &a.sin_addr);
  if (connect((sock_t)s, (sockaddr*)&a, sizeof a) == 0) { sockaddr_in me{}; socklen_t ml = sizeof me; if (getsockname((sock_t)s, (sockaddr*)&me, &ml) == 0) { char b[64]; inet_ntop(AF_INET, &me.sin_addr, b, sizeof b); out.push_back(b); } }
  closeS(s); return out; }

void Net::lanTick(double now, const std::string& name, const std::string& world, int max, bool locked, bool server) {
  if (ul_ == -1) { ul_ = (intptr_t)socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (ul_ != -1) { int on = 1; setsockopt((sock_t)ul_, SOL_SOCKET, SO_REUSEADDR, (const char*)&on, sizeof on);
      sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(NET_LAN_PORT); a.sin_addr.s_addr = htonl(INADDR_ANY); if (bind((sock_t)ul_, (sockaddr*)&a, sizeof a) != 0) { closeS(ul_); ul_ = -2; } else nonBlock(ul_); } }
  if (role == HOST && ub_ != -1 && now - lastBeacon_ > 1) { lastBeacon_ = now;
    const std::string m = "BLOCKI-LAN " + std::to_string(NET_PROTO) + " " + std::to_string(NET_PORT) + " " + std::to_string(players()) + " " + std::to_string(max) + " " + (locked ? "1" : "0") + " " + (server ? "1" : "0") + "\n" + name + "\n" + world;
    sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(NET_LAN_PORT); a.sin_addr.s_addr = htonl(INADDR_BROADCAST); sendto((sock_t)ub_, m.data(), (int)m.size(), 0, (sockaddr*)&a, sizeof a); }
  if (ul_ >= 0) { char b[1024]; for (;;) { sockaddr_in from{}; socklen_t fl = sizeof from; const int n = (int)recvfrom((sock_t)ul_, b, sizeof b - 1, 0, (sockaddr*)&from, &fl); if (n <= 0) break; b[n] = 0;
      int proto = 0, port = 0, pl = 0, mx = 0, lk = 0, sv = 0; if (std::sscanf(b, "BLOCKI-LAN %d %d %d %d %d %d", &proto, &port, &pl, &mx, &lk, &sv) < 3 || proto != NET_PROTO) continue;
      std::string s(b); const size_t l1 = s.find('\n'), l2 = l1 == std::string::npos ? l1 : s.find('\n', l1 + 1); if (l2 == std::string::npos) continue;
      char ip[64]; inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip); LanGame g; g.ip = ip; g.port = port; g.players = pl; g.max = mx; g.locked = lk != 0; g.server = sv != 0; g.name = s.substr(l1 + 1, l2 - l1 - 1); g.world = s.substr(l2 + 1); g.seen = now;
      bool found = false; for (auto& q : lan) if (q.ip == g.ip && q.port == g.port) { q = g; found = true; } if (!found) lan.push_back(g); } }
  for (size_t i = 0; i < lan.size();) if (now - lan[i].seen > 4) lan.erase(lan.begin() + i); else i++;
}

bool bridgeCall(const std::string& base, const std::string& method, const std::string& op, const std::string& body, std::string& out, std::string& err) {
  out.clear(); const size_t sl = base.find('/'), co = base.find(':'); if (sl == std::string::npos || co == std::string::npos || co > sl) { err = "nobridge"; return false; }
  const std::string host = base.substr(0, co), port = base.substr(co + 1, sl - co - 1), secret = base.substr(sl + 1);
  addrinfo hints{}, *res = nullptr; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM; if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) { err = "nobridge"; return false; }
  const intptr_t s = (intptr_t)socket(AF_INET, SOCK_STREAM, IPPROTO_TCP); if (s == -1) { freeaddrinfo(res); err = "nobridge"; return false; }
  const bool ok = connect((sock_t)s, res->ai_addr, (int)res->ai_addrlen) == 0; freeaddrinfo(res); if (!ok) { closeS(s); err = "nobridge"; return false; }
  std::string req = method + " /" + secret + "/" + op + " HTTP/1.0\r\nHost: 127.0.0.1\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
  size_t at = 0; while (at < req.size()) { const int n = (int)::send((sock_t)s, req.data() + at, (int)std::min<size_t>(req.size() - at, 1 << 16), NOSIG); if (n <= 0) { closeS(s); err = "nobridge"; return false; } at += (size_t)n; }
  std::string all; char buf[65536]; for (;;) { const int n = (int)recv((sock_t)s, buf, sizeof buf, 0); if (n <= 0) break; all.append(buf, (size_t)n); if (all.size() > (64u << 20)) break; } closeS(s);
  const size_t he = all.find("\r\n\r\n"); if (he == std::string::npos) { err = "nobridge"; return false; }
  int code = 0; std::sscanf(all.c_str(), "HTTP/%*s %d", &code); out = all.substr(he + 4);
  if (code != 200) { const size_t e = out.find("\"err\":\""); err = e == std::string::npos ? std::to_string(code) : out.substr(e + 7, out.find('"', e + 7) - e - 7); return false; }
  return true; }

}  // namespace blocki
