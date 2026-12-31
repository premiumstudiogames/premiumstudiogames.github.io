// BLOCK I (C++): what you carry, the chests and the furnaces, kept between sessions (a plain text block in the save file;
// main.cpp adds the player and the world's changes around it)
#include <sstream>

#include "play.h"

namespace blocki {

void Play::saveTo(std::string& out) const {
  std::ostringstream o;
  o << "mode " << (mode == Mode::Survival ? 's' : 'c') << "\nsel " << inv.sel << "\nsize " << sizeI << "\nbuild " << snap << align << (bgrid ? 1 : 0) << "\nfuel " << fuel << "\narmor " << armorWorn << "\nhot";
  for (int i = 0; i < HOTN; i++) o << ' ' << inv.hot[i] << ' ' << inv.hn[i];
  o << "\nbag"; for (auto& [m, n] : inv.bag) if (n > 0) o << ' ' << m << ' ' << n;
  o << "\nbl"; for (int i = 0; i < BAGN; i++) o << ' ' << inv.bl[i];
  o << '\n';
  for (int k = 0; k < 2; k++) { if (jobs[k].o) o << "job " << k << ' ' << jobs[k].o << ' ' << jobs[k].left << ' ' << jobs[k].t << '\n';
    for (auto& j : jobQ[k]) o << "jobq " << k << ' ' << j.o << ' ' << j.left << '\n'; }
  for (auto& [key, a] : chests) { o << "chest " << key << ' ' << a.size(); for (auto& s : a) o << ' ' << s.m << ' ' << s.n; o << '\n'; }
  out += o.str();
}

bool Play::loadFrom(const std::string& in) {
  std::istringstream is(in); std::string line; inv = Inventory(); chests.clear(); jobs[0] = jobs[1] = Job(); jobQ[0].clear(); jobQ[1].clear(); fuel = 0; armorWorn = 0;
  while (std::getline(is, line)) {
    std::istringstream l(line); std::string w; l >> w;
    if (w == "mode") { char c; l >> c; mode = c == 's' ? Mode::Survival : Mode::Creative; }
    else if (w == "sel") l >> inv.sel;
    else if (w == "size") l >> sizeI;
    else if (w == "build") { std::string v; l >> v; if (v.size() >= 3) { snap = v[0]; align = v[1]; bgrid = v[2] == '1'; } }
    else if (w == "fuel") l >> fuel;
    else if (w == "armor") l >> armorWorn;
    else if (w == "hot") for (int i = 0; i < HOTN; i++) l >> inv.hot[i] >> inv.hn[i];
    else if (w == "bag") { int m, n; while (l >> m >> n) if (m > 0 && n > 0) inv.bag[m] = n; }
    else if (w == "bl") for (int i = 0; i < BAGN; i++) l >> inv.bl[i];
    else if (w == "job") { int k; Job j; l >> k >> j.o >> j.left >> j.t; if (k == 0 || k == 1) jobs[k] = j; }
    else if (w == "jobq") { int k; Job j; l >> k >> j.o >> j.left; if (k == 0 || k == 1) jobQ[k].push_back(j); }
    else if (w == "chest") { std::string key; size_t n; l >> key >> n; auto& a = chests[key]; a.resize(std::min<size_t>(n, 54)); for (auto& s : a) l >> s.m >> s.n; }
  }
  inv.sel = std::max(0, std::min(HOTN - 1, inv.sel)); sizeI = std::max(0, std::min(4, sizeI));
  return true;
}
}  // namespace blocki
