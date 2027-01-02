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
#endif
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
}
