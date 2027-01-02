// this computer's addresses on the network (to tell friends where to join)
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/select.h>
#include <sys/time.h>
#endif
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <string>
#include <vector>
namespace tlr {
std::vector<std::string> localIPs() {
  std::vector<std::string> r;
#ifdef _WIN32
  WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); char name[256] = {}; if (gethostname(name, sizeof name) != 0) return r;
  addrinfo hints{}, *res = nullptr; hints.ai_family = AF_INET; if (getaddrinfo(name, nullptr, &hints, &res) != 0) return r;
  for (addrinfo* a = res; a; a = a->ai_next) { char ip[64]; inet_ntop(AF_INET, &((sockaddr_in*)a->ai_addr)->sin_addr, ip, sizeof ip); std::string s = ip; if (s.rfind("127.", 0) && s.rfind("169.254", 0)) r.push_back(s); }
  freeaddrinfo(res);
#else
  ifaddrs* ifs = nullptr; if (getifaddrs(&ifs) != 0) return r;
  for (ifaddrs* i = ifs; i; i = i->ifa_next) if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET) { char ip[64]; inet_ntop(AF_INET, &((sockaddr_in*)i->ifa_addr)->sin_addr, ip, sizeof ip); std::string s = ip; if (s.rfind("127.", 0)) r.push_back(s); }
  freeifaddrs(ifs);
#endif
  return r; }

// ---------------------------------------------------------------- UPnP: ask the home router to open the game's port (so friends on the internet can join without touching the router)
namespace {
#ifdef _WIN32
using sk = SOCKET; const sk BADS = INVALID_SOCKET; void closeSk(sk s) { closesocket(s); }
#else
using sk = int; const sk BADS = -1; void closeSk(sk s) { close(s); }
#endif
bool waitRead(sk s, int ms) { fd_set r; FD_ZERO(&r); FD_SET(s, &r); timeval tv{ms / 1000, (ms % 1000) * 1000}; return select((int)s + 1, &r, nullptr, nullptr, &tv) > 0; }
// a small HTTP/1.1 request (the router's description and its SOAP control), with a time limit
bool http(const std::string& host, int port, const std::string& req, std::string& out) {
  addrinfo hints{}, *res = nullptr; hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM; if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res) != 0 || !res) return false;
  sk s = socket(AF_INET, SOCK_STREAM, 0); if (s == BADS) { freeaddrinfo(res); return false; }
#ifdef _WIN32
  DWORD to = 3000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&to, sizeof to);
#else
  timeval to{3, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&to, sizeof to);
#endif
  const bool ok = connect(s, res->ai_addr, (int)res->ai_addrlen) == 0; freeaddrinfo(res); if (!ok) { closeSk(s); return false; }
  size_t sent = 0; while (sent < req.size()) { int n = (int)send(s, req.data() + sent, (int)(req.size() - sent), 0); if (n <= 0) { closeSk(s); return false; } sent += n; }
  out.clear(); char buf[4096]; for (;;) { int n = (int)recv(s, buf, sizeof buf, 0); if (n <= 0) break; out.append(buf, n); if (out.size() > (1 << 20)) break; }
  closeSk(s); return !out.empty(); }
bool splitUrl(const std::string& url, std::string& host, int& port, std::string& path) {
  size_t p = url.find("://"); if (p == std::string::npos) return false; p += 3; size_t q = url.find('/', p); const std::string hp = url.substr(p, q == std::string::npos ? std::string::npos : q - p); path = q == std::string::npos ? "/" : url.substr(q);
  const size_t c = hp.find(':'); host = hp.substr(0, c); port = c == std::string::npos ? 80 : std::atoi(hp.c_str() + c + 1); return !host.empty(); }
std::string tagIn(const std::string& s, const std::string& tag, size_t from = 0) { const size_t a = s.find("<" + tag + ">", from); if (a == std::string::npos) return ""; const size_t b = s.find("</" + tag + ">", a); return b == std::string::npos ? "" : s.substr(a + tag.size() + 2, b - a - tag.size() - 2); }
struct Gateway { std::string host, path, service; int port = 0; std::string localIP; };
bool findGateway(Gateway& g) {
#ifdef _WIN32
  WSADATA w; WSAStartup(MAKEWORD(2, 2), &w);
#endif
  sk u = socket(AF_INET, SOCK_DGRAM, 0); if (u == BADS) return false;
  sockaddr_in m{}; m.sin_family = AF_INET; m.sin_port = htons(1900); inet_pton(AF_INET, "239.255.255.250", &m.sin_addr);
  for (const char* st : {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:service:WANIPConnection:1", "upnp:rootdevice"}) {
    const std::string q = std::string("M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ") + st + "\r\n\r\n"; sendto(u, q.data(), (int)q.size(), 0, (sockaddr*)&m, sizeof m); }
  std::vector<std::string> locs; for (int k = 0; k < 20 && waitRead(u, k == 0 ? 2500 : 400); k++) { char buf[2048]; int n = (int)recv(u, buf, sizeof buf - 1, 0); if (n <= 0) break; buf[n] = 0; std::string r = buf;
    std::string low = r; for (char& c : low) c = (char)tolower((unsigned char)c); const size_t p = low.find("location:"); if (p == std::string::npos) continue; size_t e = r.find("\r\n", p); std::string loc = r.substr(p + 9, e - p - 9); while (!loc.empty() && loc[0] == ' ') loc.erase(0, 1);
    bool have = false; for (auto& l : locs) if (l == loc) have = true; if (!have) locs.push_back(loc); }
  closeSk(u);
  for (const std::string& loc : locs) { std::string host, path, out; int port; if (!splitUrl(loc, host, port, path)) continue;
    if (!http(host, port, "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" + std::to_string(port) + "\r\nConnection: close\r\n\r\n", out)) continue;
    for (const char* svc : {"urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANPPPConnection:1"}) {
      const size_t at = out.find(svc); if (at == std::string::npos) continue; std::string ctl = tagIn(out, "controlURL", at); if (ctl.empty()) continue;
      if (ctl.rfind("http", 0) == 0) { std::string h2, p2; int po2; if (splitUrl(ctl, h2, po2, p2)) ctl = p2; } if (ctl[0] != '/') ctl = "/" + ctl;
      g.host = host; g.port = port; g.path = ctl; g.service = svc;
      // the address this computer uses toward the router
      sk t = socket(AF_INET, SOCK_DGRAM, 0); sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons((unsigned short)port); inet_pton(AF_INET, host.c_str(), &a.sin_addr);
      if (t != BADS && connect(t, (sockaddr*)&a, sizeof a) == 0) { sockaddr_in me{}; socklen_t n = sizeof me; if (getsockname(t, (sockaddr*)&me, &n) == 0) { char ip[64]; inet_ntop(AF_INET, &me.sin_addr, ip, sizeof ip); g.localIP = ip; } }
      if (t != BADS) closeSk(t); return !g.localIP.empty(); } }
  return false; }
bool soap(const Gateway& g, const std::string& action, const std::string& args, std::string& out) {
  const std::string body = "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:" + action + " xmlns:u=\"" + g.service + "\">" + args + "</u:" + action + "></s:Body></s:Envelope>\r\n";
  const std::string req = "POST " + g.path + " HTTP/1.1\r\nHost: " + g.host + ":" + std::to_string(g.port) + "\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"" + g.service + "#" + action + "\"\r\nContent-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" + body;
  return http(g.host, g.port, req, out) && out.find(" 200 ") != std::string::npos; }
Gateway g_gw; bool g_mapped = false; int g_port = 0;
}  // namespace
// opens the port on the router; publicIP: the address friends type (empty if the router didn't say). Blocking (a few seconds): run it off the main thread
bool upnpOpen(int port, std::string& publicIP, std::string& err) {
  Gateway g; if (!findGateway(g)) { err = "ما لقيت راوتر يدعم UPnP"; return false; }
  const std::string p = std::to_string(port); std::string out;
  const std::string args = "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + p + "</NewExternalPort><NewProtocol>TCP</NewProtocol><NewInternalPort>" + p + "</NewInternalPort><NewInternalClient>" + g.localIP +
    "</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>SHIFT 13</NewPortMappingDescription><NewLeaseDuration>0</NewLeaseDuration>";
  if (!soap(g, "AddPortMapping", args, out)) { std::string a2 = args; const std::string z = "<NewLeaseDuration>0</NewLeaseDuration>"; a2.replace(a2.find(z), z.size(), "<NewLeaseDuration>14400</NewLeaseDuration>");
    if (!soap(g, "AddPortMapping", a2, out)) { err = "الراوتر رفض يفتح المنفذ"; return false; } }
  g_gw = g; g_mapped = true; g_port = port;
  if (soap(g, "GetExternalIPAddress", "", out)) publicIP = tagIn(out, "NewExternalIPAddress");
  return true; }
void upnpClose() { if (!g_mapped) return; std::string out; soap(g_gw, "DeletePortMapping", "<NewRemoteHost></NewRemoteHost><NewExternalPort>" + std::to_string(g_port) + "</NewExternalPort><NewProtocol>TCP</NewProtocol>", out); g_mapped = false; }
}

