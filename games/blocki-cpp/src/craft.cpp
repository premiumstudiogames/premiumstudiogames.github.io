// BLOCK I (C++): crafting, stations, chests and throwing, ported from the original (game.js: mccMatch, mccCraft, slotOp,
// mccBagClick, mccBagDrop, mccHotClick, mccInvClick, mccGather, mccDragEnd, mccReturnAll, canMake/make/takeFuel/jobTick,
// chestPut/chestSlotClick, throwHeld, mccKey's Q).
#include <algorithm>
#include <cmath>

#include "craft_data.h"
#include "devinv.h"
#include <SDL.h>
#include "mat_names.h"
#include "mats_data.h"
#include "play.h"

namespace blocki {

static int canon(int m) { return (m > 0 && m < (int)(sizeof(craft::CANON) / sizeof(int))) ? craft::CANON[m] : m; }
constexpr int NSHAPED = (int)(sizeof(craft::SHAPED) / sizeof(craft::SHAPED[0]));
constexpr int NLESS = (int)(sizeof(craft::LESS) / sizeof(craft::LESS[0]));
constexpr int NREC = (int)(sizeof(craft::RECIPES) / sizeof(craft::RECIPES[0]));

// ---------------------------------------------------------------- what the squares make
Play::Match Play::match() {
  const int n = N; int x0 = n, y0 = n, x1 = -1, y1 = -1, cnt = 0;
  for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) if (grid[y * n + x]) { cnt++; x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
  if (!cnt) return {};
  const int w = x1 - x0 + 1, h = y1 - y0 + 1; auto at = [&](int x, int y) { const Slot& s = grid[(y0 + y) * n + (x0 + x)]; return s ? s.m : 0; };
  // shaped first (mirrored too); the last recipe that matched is tried first
  for (int k = -1; k < NSHAPED; k++) { const int ri = k < 0 ? hintS : k; if (ri < 0) continue; const craft::Shaped& r = craft::SHAPED[ri];
    if (r.w != w || r.h != h || r.w > n || r.h > n) continue;
    for (int mir = 0; mir < 2; mir++) { bool ok = true;
      for (int y = 0; y < h && ok; y++) for (int x = 0; x < w && ok; x++) { const int need = r.g[y * 3 + (mir ? w - 1 - x : x)], m = at(x, y);
        if (!need) { if (m) ok = false; }
        else if (!m || (m != need && canon(m) != canon(need))) ok = false;
        else if (need != canon(need) && m != need) ok = false; }
      if (ok) { hintS = ri; return {r.o, r.n}; } } }
  // then shapeless: the same things in any squares
  std::map<int, int> have, raw; for (int i = 0; i < n * n; i++) if (grid[i]) { have[canon(grid[i].m)]++; raw[grid[i].m]++; }
  for (int k = -1; k < NLESS; k++) { const int ri = k < 0 ? hintL : k; if (ri < 0) continue; const craft::Less& r = craft::LESS[ri];
    if (r.tot != cnt) continue; if (n == 2 && !r.hand) continue; const auto& src = r.exact ? raw : have; if ((int)src.size() != r.ni) continue;
    bool ok = true; for (int j = 0; j < r.ni && ok; j++) { auto it = src.find(r.exact ? r.i[j].m : canon(r.i[j].m)); if (it == src.end() || it->second != r.i[j].n) ok = false; }
    if (ok) { hintL = ri; return {r.o, r.n}; } }
  return {};
}

// ---------------------------------------------------------------- the recipe book
std::vector<Play::BookItem> Play::bookList() const {
  std::vector<BookItem> out; const int n = N;
  std::map<int, int> exact, byCanon; if (mode == Mode::Survival) for (int m = 1; m < NMATS; m++) { const int c = inv.count(m); if (c > 0) { exact[m] += c; byCanon[canon(m)] += c; } }
  auto have = [&](int k) { if (mode != Mode::Survival) return 1 << 20; auto& src = k == canon(k) ? byCanon : exact; auto it = src.find(k); return it == src.end() ? 0 : it->second; };
  auto ok = [&](const std::map<int, int>& need) { for (auto& [k, c] : need) if (have(k) < c) return false; return true; };
  for (int i = 0; i < NSHAPED; i++) { const craft::Shaped& r = craft::SHAPED[i]; if (r.w > n || r.h > n) continue; std::map<int, int> need; for (int k = 0; k < 9; k++) if (r.g[k]) need[r.g[k]]++;
    out.push_back({true, i, r.o, r.n, ok(need)}); }
  for (int i = 0; i < NLESS; i++) { const craft::Less& r = craft::LESS[i]; if (n == 2 && !r.hand) continue; std::map<int, int> need; for (int j = 0; j < r.ni; j++) need[r.i[j].m] += r.i[j].n;
    out.push_back({false, i, r.o, r.n, ok(need)}); }
  std::stable_sort(out.begin(), out.end(), [](const BookItem& a, const BookItem& b) { return a.can > b.can; });
  return out;
}
void Play::bookFill(const BookItem& b) {
  returnAll(); const int n = N;
  auto put = [&](int i, int k) { int m = k;
    if (mode == Mode::Survival) { m = 0; if (inv.count(k) > 0) m = k; else if (k == canon(k)) for (int id = 1; id < NMATS; id++) if (canon(id) == k && inv.count(id) > 0) { m = id; break; }
      if (!m || takeSurv(m, 1) < 1) return false; }
    Slot& s = grid[i]; if (s && s.m == m) s.n++; else s = Slot{m, 1}; return true; };
  if (b.shaped) { const craft::Shaped& r = craft::SHAPED[b.ri]; for (int y = 0; y < r.h; y++) for (int x = 0; x < r.w; x++) if (r.g[y * 3 + x]) put(y * n + x, r.g[y * 3 + x]); }
  else { const craft::Less& r = craft::LESS[b.ri]; int i = 0; for (int j = 0; j < r.ni; j++) for (int c = 0; c < r.i[j].n; c++) { if (i >= n * n) break; put(i++, r.i[j].m); } }
}

// ---------------------------------------------------------------- moving items (survival takes them out of the bag while they sit in the grid or on the pointer)
int Play::takeSurv(int m, int n) { if (mode != Mode::Survival) return n; const int t = std::min(n, inv.count(m)); if (t > 0) inv.take(m, t); return t; }
void Play::give(int m, int n) { if (mode != Mode::Survival || n <= 0) return; const int a = inv.add(mode, m, n); if (a < n) { spawnDrop(m, n - a, glm::dvec3(me.x, me.y + 1, me.z)); static Uint32 t0 = 0; const Uint32 now = SDL_GetTicks(); if (now - t0 > 2500) { t0 = now; say(std::string("الحقيبة ممتلئة، ما بقى مربع فاضي لـ ") + MAT_NAME[m]); } } }
void Play::returnAll() { for (int i = 0; i < 9; i++) if (grid[i]) { give(grid[i].m, grid[i].n); grid[i] = Slot(); } if (cur) { give(cur.m, cur.n); cur = Slot(); } }
void Play::slotOp(Slot* g, int i, bool right) {
  Slot& s = g[i]; Slot& c = cur;
  if (!c) { if (!s) return; if (right) { const int h = (s.n + 1) / 2; c = {s.m, h}; s.n -= h; if (!s.n) s = Slot(); } else { c = s; s = Slot(); } }
  else if (!s) { if (right) { s = {c.m, 1}; c.n--; if (!c.n) c = Slot(); } else { s = c; c = Slot(); } }
  else if (s.m == c.m) { const int S = Inventory::stackOf(s.m); if (right) { if (s.n < S) { s.n++; c.n--; if (!c.n) c = Slot(); } } else { const int t = std::min(c.n, S - s.n); s.n += t; c.n -= t; if (!c.n) c = Slot(); } }
  else std::swap(s, c);
}
void Play::gridClick(int i, bool right, bool shift) {
  if (shift && grid[i] && !cur) { const Slot s = grid[i]; grid[i] = Slot(); give(s.m, s.n); return; }
  slotOp(grid, i, right);
}
void Play::bagClick(int m, int n, bool right, bool shift) {
  if (m <= 0 || n <= 0) return; const int S = Inventory::stackOf(m);
  if (shift && !cur && station == 'x' && !chestOpen.empty()) { const int t = chestPut(m, n); if (t > 0) inv.bagSub(m, t); return; }
  if (cur) { bagDrop(right); return; }
  if (shift) { int left = n; for (int i = 0; i < HOTN && left > 0; i++) if (inv.hot[i] == m && inv.hn[i] < S) { const int t = std::min(left, S - inv.hn[i]); inv.hn[i] += t; left -= t; }
    for (int i = 0; i < HOTN && left > 0; i++) if (!inv.hot[i]) { const int t = std::min(left, S); inv.hot[i] = m; inv.hn[i] = t; left -= t; }
    inv.bagSub(m, n - left); return; }
  const int t = right ? (n + 1) / 2 : n; inv.bagSub(m, t); cur = {m, t};
}
void Play::bagDrop(bool right, int at) {
  if (!cur) return; const int t = right ? 1 : cur.n; if (at >= 0) { inv.wantM = cur.m; inv.wantA = at; }
  inv.bagAdd(cur.m, t); cur.n -= t; if (!cur.n) cur = Slot();
}
void Play::hotClick(int i, bool right, bool shift) {
  Inventory& I = inv; const int m = I.hot[i], n = m ? I.hn[i] : 0;
  if (mode != Mode::Survival) {   // creative: the hand row holds kinds, not counts
    if (cur) { I.hot[i] = cur.m; I.hn[i] = 1; cur = Slot(); } else if (m) { cur = {m, Inventory::stackOf(m)}; if (shift) { I.hot[i] = 0; cur = Slot(); } }
    return; }
  if (shift && !cur && station == 'x' && !chestOpen.empty() && m) { const int t = chestPut(m, n); if (t > 0) { I.hn[i] -= t; if (!I.hn[i]) I.hot[i] = 0; } return; }
  const int S = Inventory::stackOf(m ? m : (cur ? cur.m : 0));
  if (shift && m && !cur) { I.hot[i] = 0; I.hn[i] = 0; I.bagAdd(m, n); return; }   // to the bag
  if (!cur) { if (!m) return; const int t = right ? (n + 1) / 2 : n; I.hn[i] -= t; if (!I.hn[i]) I.hot[i] = 0; cur = {m, t}; }
  else if (!m) { const int t = right ? 1 : cur.n; I.hot[i] = cur.m; I.hn[i] = t; cur.n -= t; if (!cur.n) cur = Slot(); }
  else if (m == cur.m) { const int t = std::min(right ? 1 : cur.n, S - n); if (t > 0) { I.hn[i] += t; cur.n -= t; if (!cur.n) cur = Slot(); } }
  else { I.hot[i] = cur.m; I.hn[i] = cur.n; cur = {m, n}; }
}
void Play::listClick(int m, bool right) {
  const int S = Inventory::stackOf(m);
  if (cur) { give(cur.m, cur.n); cur = Slot(); return; }
  const int avail = mode == Mode::Survival ? inv.count(m) : S, want = right ? std::max(1, (std::min(S, avail) + 1) / 2) : std::min(S, avail), t = takeSurv(m, want);
  if (t > 0) cur = {m, t};
}
void Play::gather() {
  if (!cur) return; const int S = Inventory::stackOf(cur.m);
  for (int i = 0; i < 9 && cur.n < S; i++) if (grid[i] && grid[i].m == cur.m) { const int t = std::min(grid[i].n, S - cur.n); grid[i].n -= t; cur.n += t; if (!grid[i].n) grid[i] = Slot(); }
  if (mode == Mode::Survival && cur.n < S) { const int t = std::min(inv.bagCount(cur.m), S - cur.n); if (t > 0) { inv.bagSub(cur.m, t); cur.n += t; } }
}
void Play::spread(const std::vector<int>& cells, bool right) {
  if (!cur || cells.empty()) return; if (cells.size() == 1) { slotOp(grid, cells[0], right); return; }
  const int k = (int)cells.size(), per = right ? 1 : std::max(1, cur.n / k), S = Inventory::stackOf(cur.m); const int m = cur.m;
  for (int gi : cells) { if (!cur || cur.n <= 0) break; Slot& s = grid[gi]; if (s && s.m != m) continue; const int room = s ? S - s.n : S, t = std::min({per, room, cur.n}); if (t <= 0) continue;
    if (s) s.n += t; else s = {m, t}; cur.n -= t; }
  if (cur.n <= 0) cur = Slot();
}
void Play::craftTake(bool all) {
  int made = 0, last = 0;
  for (int k = 0; k < (all ? 64 : 1); k++) { const Match r = match(); if (!r.o) break;
    if (!all && cur && (cur.m != r.o || cur.n + r.n > Inventory::stackOf(r.o))) break;
    for (int i = 0; i < 9; i++) if (grid[i]) { grid[i].n--; if (!grid[i].n) grid[i] = Slot(); }
    if (all) { if (mode == Mode::Survival) give(r.o, r.n); else { int i = -1; for (int j = 0; j < HOTN; j++) if (inv.hot[j] == r.o) { i = j; break; }
        if (i < 0) { for (int j = 0; j < HOTN; j++) if (!inv.hot[j]) { i = j; break; } if (i < 0) i = inv.sel; inv.hot[i] = r.o; inv.hn[i] = 1; } } }
    else { if (cur) cur.n += r.n; else cur = {r.o, r.n}; }
    made++; last = r.o; if (sfx) sfx(3, r.o, glm::dvec3(0)); }
  if (made && all) say(std::string("صنعت ") + MAT_NAME[last] + " ×" + std::to_string(made));
}

// ---------------------------------------------------------------- stations
bool Play::openStation(char k, const std::string& chest, int cn) {
  if (station) closeStation();
  station = k; N = k == 'c' ? 3 : 2; for (auto& g : grid) g = Slot(); cur = Slot(); hintS = hintL = -1;
  if (k == 'x') { chestOpen = chest; chestN = cn; auto& a = chests[chest]; if ((int)a.size() < cn) a.resize(cn); }
  releaseBreak(); return true;
}
void Play::closeStation() {
  if (!station) return; returnAll(); station = 0; chestOpen.clear();
}
int Play::fuelUnits() const { int u = fuel; for (auto& f : craft::FUEL) u += inv.count(f[0]) * f[1]; for (int m : invItems()) if (invFuel(m)) u += inv.count(m) * invFuel(m); return u; }
bool Play::takeFuel() { if (fuel > 0) { fuel--; return true; } for (auto& f : craft::FUEL) if (inv.count(f[0]) >= 1) { inv.take(f[0], 1); fuel += f[1] - 1; return true; }
  for (int m : invItems()) if (invFuel(m) && inv.count(m) >= 1) { inv.take(m, 1); fuel += invFuel(m) - 1; return true; } return false; }
bool Play::canMake(int ri, int times) const {
  if (mode != Mode::Survival) return true; const craft::Recipe& r = craft::RECIPES[ri];
  for (int j = 0; j < r.ni; j++) if (inv.count(r.i[j].m) < r.i[j].n * times) return false;
  if ((r.st == 'f' || r.st == 'o') && fuelUnits() < times) return false; return true;
}
void Play::make(int ri, int times) {
  times = std::max(1, times); if (!canMake(ri, times)) return; const craft::Recipe& r = craft::RECIPES[ri];
  if (mode != Mode::Survival) { int i = -1; for (int j = 0; j < HOTN; j++) if (inv.hot[j] == r.o) { i = j; break; } if (i < 0) { i = inv.sel; inv.hot[i] = r.o; inv.hn[i] = 1; } inv.sel = i; say(std::string(MAT_NAME[r.o]) + " صار في يدك"); return; }
  for (int j = 0; j < r.ni; j++) inv.take(r.i[j].m, r.i[j].n * times);
  if (r.st == 'f' || r.st == 'o') { const int k = r.st == 'f' ? 0 : 1; for (int i = 0; i < times; i++) takeFuel();
    Job& j = jobs[k]; if (j.o && j.o == r.o) j.left += times * r.n; else if (j.o) jobQ[k].push_back({r.o, times * r.n, 0}); else j = {r.o, times * r.n, 0};
    say(std::string(r.st == 'o' ? "بدأ الطبخ: " : "بدأ الصهر: ") + MAT_NAME[r.o] + " ×" + std::to_string(times * r.n)); }
  else { inv.add(mode, r.o, r.n * times); say(std::string("صنعت ") + MAT_NAME[r.o] + " ×" + std::to_string(r.n * times)); }
}
static const char* ST_NAME(int k) { return k == 0 ? "فرن المعادن" : "فرن الطبخ"; }
static void jobTickOne(Play& p, int k, double dt) {
  Play::Job& j = p.jobs[k]; if (!j.o) return; j.t += dt;
  if (j.t >= (k == 1 ? 3 : 4)) { j.t = 0; j.left--; p.inv.add(p.mode, j.o, 1); p.say(std::string("جهز من ") + ST_NAME(k) + ": " + MAT_NAME[j.o]);
    if (j.left <= 0) { if (!p.jobQ[k].empty()) { j = p.jobQ[k].front(); p.jobQ[k].erase(p.jobQ[k].begin()); } else j = Play::Job(); } }
}

// ---------------------------------------------------------------- chests
int Play::chestPut(int m, int n) {
  auto it = chests.find(chestOpen); if (it == chests.end()) return 0; auto& a = it->second; const int S = Inventory::stackOf(m); int left = n;
  for (auto& s : a) { if (left <= 0) break; if (s && s.m == m && s.n < S) { const int t = std::min(left, S - s.n); s.n += t; left -= t; } }
  for (auto& s : a) { if (left <= 0) break; if (!s) { const int t = std::min(left, S); s = {m, t}; left -= t; } }
  return n - left;
}
void Play::chestClick(int i, bool right, bool shift) {
  auto it = chests.find(chestOpen); if (it == chests.end() || i < 0 || i >= (int)it->second.size()) return; Slot& s = it->second[i];
  if (shift && s && !cur) { if (mode == Mode::Survival) { const int got = inv.add(mode, s.m, s.n); s.n -= got; if (s.n <= 0) s = Slot(); }
    else { int k = -1; for (int j = 0; j < HOTN; j++) if (inv.hot[j] == s.m) k = j; if (k < 0) for (int j = 0; j < HOTN; j++) if (!inv.hot[j]) { k = j; inv.hot[j] = s.m; inv.hn[j] = 1; break; } s = Slot(); }
    return; }
  slotOp(it->second.data(), i, right);
}
static std::string chestKey(const Block& b) { return std::to_string(b.x) + "," + std::to_string(b.y) + "," + std::to_string(b.z); }
bool Play::use(const Aim& a) {
  if (!a.ok) return false; const Block* b = mainOf(W.blockAt(a.x, a.y, a.z)); if (!b) return false;
  if (b->m == ids::CRAFT) return openStation('c');
  if (b->m == ids::FURN) return openStation('f');
  if (b->m == ids::OVEN) return openStation('o');
  if (b->m == ids::CHEST || b->m == ids::CHESTB) return openStation('x', chestKey(*b), b->m == ids::CHESTB ? 54 : 27);
  return false;
}

// ---------------------------------------------------------------- throwing
void Play::throwHeld(bool all) {
  if (mode != Mode::Survival) return; const int m = inv.hot[inv.sel]; if (!m) return; const int n = all ? inv.hn[inv.sel] : 1; if (n <= 0) return;
  inv.hn[inv.sel] -= n; if (!inv.hn[inv.sel]) { const int t = std::min(inv.bagCount(m), Inventory::stackOf(m)); if (t > 0) { inv.hn[inv.sel] = t; inv.bagSub(m, t); } else inv.hot[inv.sel] = 0; }
  const double cp = std::cos(mePitch); const glm::vec3 dir((float)(-std::sin(meYaw) * cp), (float)std::sin(mePitch), (float)(-std::cos(meYaw) * cp));
  const float sp = all ? 3.2f : 4.2f; const glm::vec3 p((float)me.x + dir.x * 0.5f, (float)me.y + 1.78f - 0.35f, (float)me.z + dir.z * 0.5f);
  drops_.push_back({m, n, p, glm::vec3(dir.x * sp, dir.y * sp + 2.2f, dir.z * sp), -1.2f, (float)(rng_() % 600) / 100.f}); swing = 0.25f;
}
void Play::throwOut(int m, int n) {
  if (m <= 0 || n <= 0) return; const glm::vec3 fw((float)-std::sin(meYaw), 0, (float)-std::cos(meYaw));
  if (Drop* d = spawnDrop(m, n, glm::dvec3(me.x + fw.x * 1.2, me.y + 1.2, me.z + fw.z * 1.2))) d->t = -1.2f;
}

void jobTickAll(Play& p, double dt) { jobTickOne(p, 0, dt); jobTickOne(p, 1, dt); }
}  // namespace blocki
