// BLOCK I (C++): playing together over the network (the original's NETX on the PC: a host the friends connect to, LAN
// games found by a small UDP beacon). TCP, messages framed by a 4-byte length; the host relays what each player sends.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace blocki {

constexpr int NET_PORT = 47777, NET_LAN_PORT = 47778, NET_PROTO = 1;

struct NetMsg { int from = 0; std::string d; };          // from: 0 the host · 100001.. a player (at the host)
struct NetEvent { int kind = 0; int id = 0; std::string why; };   // 1 a player connected · 2 a player left · 3 the link to the host closed
struct LanGame { std::string ip, name, world; int port = NET_PORT, players = 1, max = 0; bool locked = false, server = false; double seen = 0; };

class Net {
 public:
  enum Role { NONE, HOST, CLIENT };
  Role role = NONE;
  ~Net();
  bool host(int port, std::string& err);
  bool join(const std::string& addr, std::string& err);   // "192.168.1.5" or "192.168.1.5:47777" (waits up to 5 s)
  void stop();
  void poll(std::vector<NetMsg>& msgs, std::vector<NetEvent>& evs);   // reads what came; flushes what waits to go
  void send(int to, const std::string& d);                 // the client: to the host (to = 0) · the host: to one player
  void sendAll(const std::string& d, int except = -1);     // the host: everyone (but one)
  void kick(int id);
  int players() const { return (int)peers_.size() + 1; }
  std::string peerIP(int id) const { for (auto& p : peers_) if (p.id == id) return p.ip; return std::string(); }
  // LAN: the host shouts every second; everyone listens
  void lanTick(double now, const std::string& name, const std::string& world, int max = 0, bool locked = false, bool server = false);
  std::vector<LanGame> lan;
  static std::vector<std::string> localIPs();
  std::string hostAddr;

 private:
  struct Peer { intptr_t s = -1; int id = 0; std::string in, out, ip; };
  intptr_t ls_ = -1, cs_ = -1, ub_ = -1, ul_ = -1; std::vector<Peer> peers_; Peer srv_; int next_ = 100001; double lastBeacon_ = -10;
  static bool readFrames(Peer& p, std::vector<NetMsg>& msgs, int from);
  static bool flush(Peer& p);
  static void frame(Peer& p, const std::string& d);
};

// Premium Games' bridge (PREMIUM_GAMES_BRIDGE = "127.0.0.1:port/secret"): a plain HTTP request on this computer; blocking (run it off the main thread)
bool bridgeCall(const std::string& base, const std::string& method, const std::string& op, const std::string& body, std::string& out, std::string& err);

}  // namespace blocki
