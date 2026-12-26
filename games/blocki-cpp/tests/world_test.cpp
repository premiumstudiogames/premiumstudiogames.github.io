// compares the C++ world generation with the original's (tests/ref-world.js output), chunk by chunk, byte by byte
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../src/world.h"
using namespace blocki;

static std::vector<char> buf; static size_t pos_ = 0;
static uint32_t u32() { uint32_t v; std::memcpy(&v, &buf[pos_], 4); pos_ += 4; return v; }
template <class T> static std::vector<T> arr() { uint32_t n = u32(); std::vector<T> v(n); if (n) { std::memcpy(v.data(), &buf[pos_], n * sizeof(T)); pos_ += n * sizeof(T); } return v; }
// tiny reader for world-cases.json (flat objects with known keys)
struct Case { std::string genv; int biov = 0; double seed = 1, spx = 500, spz = 500, wsz = 1000, bscale = 1, gox = 0, goz = 0; bool ores = true; };
static std::vector<Case> readCases(const char* p) {
  std::ifstream f(p); std::stringstream ss; ss << f.rdbuf(); std::string s = ss.str(); std::vector<Case> out; size_t i = 0;
  while ((i = s.find("{\"genv\"", i)) != std::string::npos) {
    size_t e = s.find('}', i); std::string o = s.substr(i, e - i); Case c;
    auto num = [&](const char* k, double d) { size_t q = o.find(std::string("\"") + k + "\":"); if (q == std::string::npos) return d; return std::atof(o.c_str() + q + strlen(k) + 3); };
    size_t q = o.find("\"genv\": \""); if (q == std::string::npos) q = o.find("\"genv\":\""); size_t a = o.find('"', o.find(':', q) + 1) + 1; c.genv = o.substr(a, o.find('"', a) - a);
    c.biov = (int)num("biov", 0); c.seed = num("seed", 1); c.spx = num("spx", 500); c.spz = num("spz", 500); c.wsz = num("wsz", 1000); c.bscale = num("bscale", 1);
    c.gox = num("gox", 0); c.goz = num("goz", 0); c.ores = o.find("\"ores\": true") != std::string::npos || o.find("\"ores\":true") != std::string::npos;
    out.push_back(c); i = e;
  }
  return out;
}
int main(int argc, char** argv) {
  if (argc < 3) { std::printf("usage: world_test ref.bin cases.json\n"); return 2; }
  { std::ifstream f(argv[1], std::ios::binary); buf.assign(std::istreambuf_iterator<char>(f), {}); }
  auto cases = readCases(argv[2]); uint32_t nc = u32(); if (nc != cases.size()) { std::printf("cases %u vs %zu\n", nc, cases.size()); return 2; }
  int bad = 0, total = 0;
  for (auto& cs : cases) {
    WorldCfg c; c.seed = (int32_t)cs.seed; c.genv = genvFromName(cs.genv); c.biov = cs.biov; c.bscale = cs.bscale; c.spx = cs.spx; c.spz = cs.spz; c.wsz = cs.wsz; c.gox = cs.gox; c.goz = cs.goz;
    c.hasOres = cs.ores; if (cs.ores) c.ores = {{118, 0, 20, 17, -63, 129, 1, 0}, {62, 0, 12, 9, -87, 9, 1, 0}, {193, 194, 16, 10, -79, 49, 1, 0}, {191, 192, 4, 9, -127, -31, 1, 0},
                                                {197, 198, 4, 8, -127, -48, 0, 0}, {195, 196, 2, 7, -95, -31, 1, 0}, {87, 0, 7, 4, -143, -47, 1, 0}, {199, 200, 20, 3, -79, 417, 1, 1}};
    World w(c); uint32_t nch = u32();
    for (uint32_t k = 0; k < nch; k++) {
      int cx = (int)u32(), cz = (int)u32(); auto rec = arr<int32_t>(); auto gc = arr<uint16_t>(); auto ctop = arr<float>(); auto cav = arr<uint8_t>(); auto g = arr<uint16_t>(); auto sol = arr<uint8_t>();
      GenChunk o = w.gen(cx, cz); total++;
      std::string why;
      if (o.rec != rec) { size_t i = 0; while (i < rec.size() && i < o.rec.size() && rec[i] == o.rec[i]) i++; size_t b = i / 8 * 8; char t[300];
        std::snprintf(t, sizeof t, "rec %zu vs %zu blocks, first diff block %zu: js[%d %d %d s%d m%d] c[%d %d %d s%d m%d]; ", rec.size() / 8, o.rec.size() / 8, b / 8,
          b + 4 < rec.size() ? rec[b] : -1, b + 4 < rec.size() ? rec[b + 1] : -1, b + 4 < rec.size() ? rec[b + 2] : -1, b + 4 < rec.size() ? rec[b + 3] : -1, b + 4 < rec.size() ? rec[b + 4] : -1,
          b + 4 < o.rec.size() ? o.rec[b] : -1, b + 4 < o.rec.size() ? o.rec[b + 1] : -1, b + 4 < o.rec.size() ? o.rec[b + 2] : -1, b + 4 < o.rec.size() ? o.rec[b + 3] : -1, b + 4 < o.rec.size() ? o.rec[b + 4] : -1); why += t; }
      if (o.gc != gc) { size_t i = 0; while (i < gc.size() && gc[i] == o.gc[i]) i++; char t[120]; std::snprintf(t, sizeof t, "gc @%zu (X%zu Y%zu Z%zu) js %d c %d; ", i, i % 16, i / 256, (i / 16) % 16, gc[i], o.gc[i]); why += t; }
      if (o.ctop != ctop) why += "ctop; ";
      if (o.cav != cav) why += "cav; ";
      if (o.g != g) why += "g; ";
      if (o.sol != sol) why += "sol; ";
      if (!why.empty()) { bad++; if (bad < 40) std::printf("FAIL genv %s biov %d seed %d chunk %d,%d: %s\n", cs.genv.c_str(), cs.biov, c.seed, cx, cz, why.c_str()); }
    }
  }
  std::printf("%d/%d chunks identical\n", total - bad, total);
  return bad ? 1 : 0;
}
