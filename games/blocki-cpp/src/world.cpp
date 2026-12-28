// BLOCK I (C++): world generation, a line-by-line port of the original's worker (reference/world-worker.js).
// Keep every expression in the original's order: the floating-point results must match bit for bit
// (built with -ffp-contract=off so no fused multiply-add changes a last bit).
#include "world.h"

#include <cmath>
#include <cstring>

#include "mats_data.h"

namespace blocki {

// ---------------------------------------------------------------- tables
static const char* kBioNames[B_COUNT] = {"", "ocean", "deep_ocean", "frozen_ocean", "warm_ocean", "beach", "snowy_beach", "stony_shore", "river",
  "frozen_river", "mushroom", "plains", "snowy_plains", "ice_spikes", "desert", "savanna", "badlands", "forest", "birch_forest", "dark_forest",
  "flower_forest", "cherry_grove", "taiga", "snowy_taiga", "jungle", "sparse_jungle", "swamp", "meadow", "grove", "snowy_slopes", "jagged_peaks",
  "frozen_peaks", "stony_peaks", "windswept_hills", "lush_caves", "dripstone_caves", "deep_dark", "snow"};
static const double kBioTint[B_COUNT][3] = {{1, 1, 1}, {0.95, 1, 0.95}, {0.95, 1, 0.95}, {1.3, 1.35, 1.45}, {1.05, 1.05, 0.85}, {1.05, 1.02, 0.85},
  {1.3, 1.35, 1.45}, {0.85, 0.95, 0.85}, {0.95, 1, 0.9}, {1.3, 1.35, 1.45}, {1.12, 0.78, 1.18}, {1, 1, 1}, {1.4, 1.45, 1.5}, {1.45, 1.5, 1.6},
  {1.3, 1.1, 0.6}, {1.45, 1.12, 0.52}, {1.4, 1, 0.55}, {0.78, 0.92, 0.68}, {0.92, 1.02, 0.78}, {0.6, 0.8, 0.52}, {0.88, 1.02, 0.72},
  {1.02, 1.04, 0.8}, {0.76, 0.94, 0.82}, {0.9, 1, 1}, {0.55, 1.08, 0.5}, {0.7, 1.05, 0.56}, {0.6, 0.7, 0.46}, {0.86, 1.06, 0.8}, {1.2, 1.25, 1.3},
  {1.4, 1.45, 1.5}, {1.4, 1.45, 1.5}, {1.4, 1.45, 1.5}, {0.85, 0.92, 0.8}, {0.78, 0.95, 0.86}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
static const double kBtSnow[3] = {2.3, 2.25, 2.45}, kBtPlains[3] = {1, 1, 1};

const char* bioName(int b) { return b > 0 && b < B_COUNT ? kBioNames[b] : ""; }
const double* bioTint(int b) { if (b <= 0 || b >= B_COUNT || b >= B_lush_caves) return nullptr; return kBioTint[b]; }
// BTINT[b] || BIO[b].tint || BTINT.plains
static const double* btint(int b) { if (b == B_snow) return kBtSnow; const double* t = bioTint(b); return t ? t : kBtPlains; }

int genvFromName(const std::string& s) {
  if (s == "flat") return G_FLAT; if (s == "flat1") return G_FLAT1; if (s == "dge") return G_DGE; if (s == "zc") return G_ZC;
  if (s == "ocean") return G_OCEAN; if (s == "dragon") return G_DRAGON; return std::atoi(s.c_str());
}

// V8's Math.hypot: scaled by the largest value, Kahan-summed squares
double jshypot(double a, double b) {
  a = std::fabs(a); b = std::fabs(b);
  if (std::isinf(a) || std::isinf(b)) return INFINITY;
  if (std::isnan(a) || std::isnan(b)) return NAN;
  double mx = std::max(a, b); if (mx == 0) return 0;
  double sum = 0, comp = 0;
  for (double v : {a, b}) { double n = v / mx, summand = n * n - comp, pre = sum + summand; comp = (pre - sum) - summand; sum = pre; }
  return std::sqrt(sum) * mx;
}
static inline double min4(double a, double b, double c, double d) { return std::min(std::min(a, b), std::min(c, d)); }
static inline bool genvFlatish(int g) { return g == G_FLAT || g == G_ZC || g == G_FLAT1 || g == G_DGE || g == G_DRAGON; }

World::World(const WorldCfg& c) : c_(c) {}

// ---------------------------------------------------------------- terrain
int World::zcCells(double gx, double gz) {
  const double ZCI = 20000, ZCM = 800;
  double d = min4(gx - ZCM, gz - ZCM, ZCM + ZCI - gx, ZCM + ZCI - gz) + (fbm(gx * .004, gz * .004, sd(71)) - .5) * 90, sea = jsround(WATER / C);
  double land = sea + 5, hill = std::max(0.0, fbm(gx / 260, gz / 260, sd(72)) - .56) / .44, rise = jsround(std::pow(hill, 1.6) * 34),
         small = jsround((fbm(gx / 45, gz / 45, sd(73)) - .5) * 2.2);
  double h = land + rise + small;
  if (d < 140) { double k = std::max(0.0, d) / 140; h = jsround((sea - 1) + (h - (sea - 1)) * (k * k * (3 - 2 * k))); if (d < 0) h = std::max(3.0, jsround(sea - 2 + d / 18)); }
  return (int)h;
}

const Clim& World::climate(double mx, double mz) {
  double ixd = std::floor(mx / C), izd = std::floor(mz / C); int64_t ix = (int64_t)ixd, iz = (int64_t)izd;
  int64_t key = (ix << 32) ^ (iz & 0xffffffffLL);
  auto it = clim_.find(key); if (it != clim_.end()) return it->second;
  const double S0 = 1 / c_.bscale, S = (c_.biov >= 3 ? 1.4 : 1) * S0, SB = (c_.biov >= 3 ? 2.8 : 1) * S0, x = (ixd + .5) * C, z = (izd + .5) * C;
  const double wx = x + (fbm(x * .004 * S, z * .004 * S, sd(990)) - .5) * 60 * c_.bscale, wz = z + (fbm(x * .004 * S + 17, z * .004 * S, sd(991)) - .5) * 60 * c_.bscale;
  double T = nz(wx, wz, .0019 * SB, sd(101)), Hm = nz(wx, wz, .0021 * SB, sd(202)),
         Cn = nz(wx, wz, .0013 * S, sd(303)) * .88 + nz(wx, wz, .006 * S, sd(304)) * .14 + .02, E = nz(wx, wz, .0017 * S, sd(404)), W = nz(wx, wz, .0029 * S, sd(505));
  const double d = jshypot(x - c_.spx, z - c_.spz) * (.75 + fbm(x * .006, z * .006, sd(992)) * .5),
               sp = 1 - smooth(c_.biov >= 3 ? 30 : 70, c_.biov >= 3 ? 75 : 170, d);
  if (c_.earthN) {   // the real Earth's land and seas, at their real size; the climate follows the latitude
    const double L = earthGrid(eL_, 8, x, z, false), L2 = earthGrid(eL2_, 512, x, z, true);
    Cn = -.78 + 1.0 * L + .34 * L * L2 + (nz(wx, wz, .0013 * S, sd(303)) * .18 + nz(wx, wz, .006 * S, sd(304)) * .12) * (.4 + .6 * L) + (fbm(x / 2200, z / 2200, 81) - .5) * .2;
    double lon = 0, lat = 0; earthLL(x, z, lon, lat); const double al = std::fabs(lat);
    T = T * .2 + (.5 - al / 90 * 1.6) * .8;   // warm at the equator (jungles, savannas), snow from about 60°
    // the deserts (Sahara and Arabia, Australia, the US south-west, Kalahari, Gobi, Atacama): soft edges bent by noise, not boxes
    const double wl = lat + (fbm(x / 900000, z / 900000, sd(720)) - .5) * 9, wo = lon + (fbm(x / 900000 + 7, z / 900000, sd(721)) - .5) * 12;
    static const double BOX[6][4] = {{14, 33, -17, 62}, {-32, -19, 117, 145}, {26, 37, -117, -104}, {-28, -18, 15, 25}, {38, 46, 90, 112}, {-28, -18, -71, -68}};
    double dry = 0; for (auto& b : BOX) { const double d = std::max(std::max(b[0] - wl, wl - b[1]), std::max(b[2] - wo, wo - b[3])); dry = std::max(dry, 1 - smooth(-2.5, 2.5, d)); }
    const double wet = (1 - dry) * (1 - smooth(8, 16, al));
    Hm += (Hm * .3 - .6 - Hm) * dry + (Hm * .4 + .45 - Hm) * wet; T = T + (std::max(T, .66) - T) * dry;   // deserts
  }
  if (sp > 0 && !c_.natSpawn) { T += (.05 - T) * sp; Hm += (-.12 - Hm) * sp; Cn += (.22 - Cn) * sp; E += (.45 - E) * sp; W += (.35 - W) * sp; }
  const double e = min4(x, z, c_.wsz - x, c_.wsz - z), ed = 1 - smooth(15, std::min(95.0, c_.wsz * .08), e);
  if (ed > 0 && !c_.earthN) Cn += (-.82 - Cn) * ed;
  const double PV = 1 - std::fabs(3 * std::fabs(W) - 2), riv = Cn > -.32 ? (1 - smooth(.025, .075, std::fabs(W))) * smooth(-.32, -.18, Cn) : 0;
  const double mush = Cn < -.55 ? smooth(.8, .9, fbm(x * .004 * S, z * .004 * S, sd(606))) * smooth(-.55, -.7, Cn) : 0;
  Clim c{T, Hm, Cn, E, W, PV, riv, mush, 0, 0};
  c.h = terrainOffset(c, x, z); c.b = (uint8_t)pickBiome(c);
  if (clim_.size() > 400000) clim_.clear();
  return clim_.emplace(key, c).first->second;
}

double World::terrainOffset(const Clim& c, double x, double z) {
  static const std::vector<std::pair<double, double>> P = {{-1, -34}, {-.75, -24}, {-.5, -10}, {-.3, -3.2}, {-.2, -.8}, {-.12, .9}, {0, 2.4}, {.3, 5.5}, {.6, 9}, {1, 14}};
  // the game's seas: a shallow shelf by the coast, then the slope down to deep oceans (like the real sea: tens of metres, the deep ones ~80 m)
  static const std::vector<std::pair<double, double>> P2 = {{-1, -82}, {-.88, -66}, {-.76, -48}, {-.64, -30}, {-.54, -17}, {-.44, -9}, {-.34, -4.2}, {-.25, -1.6}, {-.18, -.3}, {-.12, .9}, {0, 2.4}, {.3, 5.5}, {.6, 9}, {1, 14}};
  double h = spl(c.C, c_.seaV ? P2 : P);
  if (c_.seaV && h < -2) {   // the sea floor is not flat: wide swells, sand ripples, and here and there a deeper trench
    const double k = smooth(-2, -12, h); h += k * ((fbm(x * .006, z * .006, sd(520)) - .5) * 14 + (fbm(x * .03, z * .03, sd(521)) - .5) * 3.2 + (vn(x * .25, z * .25, sd(522)) - .5) * .5);
    const double tr = 1 - std::fabs(2 * fbm(x * .0016, z * .0016, sd(523)) - 1); h -= k * smooth(-30, -55, h) * std::pow(tr, 6) * 30; }
  const double inland = smooth(-.1, .4, c.C), mtn = inland * (1 - smooth(-.62, -.12, c.E)), pv = std::max(0.0, c.PV);
  if (mtn > 0) {
    const double ridge = 1 - std::fabs(2 * fbm(x * .011, z * .011, sd(507)) - 1);
    h += mtn * (std::pow(pv, 1.5) * 125 + pv * 22 + ridge * ridge * 14 * pv + (fbm(x * .035, z * .035, sd(508)) - .5) * 8 * pv);
  }
  const double hill = smooth(-.2, .15, c.C) * (1 - smooth(.15, .7, c.E));
  h += hill * (c.PV * 3.5 + (fbm(x * .02, z * .02, sd(509)) - .5) * 6);
  h += (fbm(x * .045, z * .045, sd(5)) - .5) * 1.6 + (vn(x * .4, z * .4, sd(3)) - .5) * .3;
  const double sw = c.T > -.1 && c.H > .25 ? smooth(.5, .72, c.E) * smooth(-.18, 0, c.C) : 0;
  if (sw > 0) h += (.15 + (fbm(x * .06, z * .06, sd(510)) - .5) * .9 - h) * sw;
  const double val = c.C > -.32 ? (1 - smooth(.06, .22, std::fabs(c.W))) * smooth(-.32, -.15, c.C) : 0;
  if (val > 0 && h > 0) h -= h * .38 * val;
  if (c.riv > 0) h += (std::min(h, -1.9 + (fbm(x * .08, z * .08, sd(511)) - .5) * .6) - h) * c.riv;
  if (c.mush > 0) h += (2.6 + (fbm(x * .03, z * .03, sd(512)) - .5) * 5 - h) * c.mush;
  return h;
}

int World::pickBiome(const Clim& c) {
  const double T = c.T, Hm = c.H, Cn = c.C, E = c.E, PV = c.PV, h = c.h;
  if (c.mush > .5) return B_mushroom;
  if (h < -.6 && c.riv > .4) return T < -.45 ? B_frozen_river : B_river;
  if ((Cn < -.42 || (Cn < -.18 && h < -1)) && h < -.4) return T < -.5 ? B_frozen_ocean : Cn < -.72 ? B_deep_ocean : T > .55 ? B_warm_ocean : B_ocean;
  if (h < 1.7 && Cn < -.18 && Cn > -.5) return E < -.35 ? B_stony_shore : T < -.45 ? B_snowy_beach : B_beach;
  if (h > 62) return PV > .6 ? (T < -.2 ? (c.W > 0 ? B_jagged_peaks : B_frozen_peaks) : T < .15 ? B_jagged_peaks : B_stony_peaks) : (T < 0 ? B_snowy_slopes : B_stony_peaks);
  if (h > 32) return T < -.3 ? B_snowy_slopes : (T < -.05 && Hm > .2) ? B_grove : (T > .1 && Hm > .05) ? B_cherry_grove : B_meadow;
  if (h > 16 && E > -.25 && E < .25 && PV > .45) return T < -.2 ? B_snowy_taiga : B_windswept_hills;
  const int ti = T < -.45 ? 0 : T < -.15 ? 1 : T < .2 ? 2 : T < .55 ? 3 : 4, hi = Hm < -.35 ? 0 : Hm < -.1 ? 1 : Hm < .1 ? 2 : Hm < .3 ? 3 : 4;
  if (ti >= 1 && ti <= 3 && Hm > .25 && E > .5 && h < 3.2) return B_swamp;
  if (ti == 4) return (E < -.1 && Cn > .15) ? B_badlands : B_desert;
  static const int TB[4][5] = {{B_snowy_plains, B_snowy_plains, B_snowy_plains, B_snowy_taiga, B_snowy_taiga},
                               {B_plains, B_plains, B_forest, B_taiga, B_taiga},
                               {B_flower_forest, B_plains, B_forest, B_birch_forest, B_dark_forest},
                               {B_savanna, B_savanna, B_forest, B_sparse_jungle, B_jungle}};
  int b = TB[ti][hi]; if (b == B_snowy_plains && c.W > .62) b = B_ice_spikes;
  return b;
}

int World::caveBiome(double mx, double my, double mz, double surf) {
  const Clim& c = climate(mx, mz); const double dp = surf - my;
  if (dp < 10) return 0;
  if (my < -58 && c.E < -.15 && vn3(mx / 70, my / 40, mz / 70, sd(801)) > .42) return B_deep_dark;
  if (c.H > .32 && vn3(mx / 60, my / 30, mz / 60, sd(802)) > .38) return B_lush_caves;
  if (c.C > .5 && vn3(mx / 60, my / 30, mz / 60, sd(803)) > .38) return B_dripstone_caves;
  return 0;
}

std::unordered_map<int64_t, int> World::oreVeins(int cx, int cz) {
  std::unordered_map<int64_t, int> out; if (!c_.hasOres) return out;
  for (int o = 0; o < (int)c_.ores.size(); o++) {
    const auto& e = c_.ores[o]; const int n = e[2], sz = e[3]; if (!n || !sz || !e[0]) continue;
    Mulberry r((int32_t)(c_.seed ^ imul(cx + 7919, (int32_t)0x9e3779b1u) ^ imul(cz - 7919, (int32_t)0x85ebca6bu) ^ imul(o + 1, (int32_t)0xc2b2ae35u)));
    for (int c = 0; c < n; c++) {
      int X = (int)(r() * 16), Z = (int)(r() * 16); double u; if (e[6]) { double a = r(); double b = r(); u = (a + b) / 2; } else u = r();
      int Y = (int)std::floor(e[4] + (e[5] - e[4]) * u + WATER);
      for (int k = 0; k < sz; k++) {
        out.emplace((int64_t)Y * 65536 + (X << 8) + Z, o);
        int d = (int)(r() * 6); if (d == 0) X++; else if (d == 1) X--; else if (d == 2) Z++; else if (d == 3) Z--; else if (d == 4) Y++; else Y--;
        X = X < 0 ? 0 : X > 15 ? 15 : X; Z = Z < 0 ? 0 : Z > 15 ? 15 : Z;
      }
    }
  }
  return out;
}
static inline int64_t oreKey(int X, int Y, int Z) { return (int64_t)Y * 65536 + (X << 8) + Z; }

int World::terrainCells(int x, int z) {
  const int G = c_.genv;
  if (G == G_FLAT1 || G == G_DGE) return 25;
  if (G == G_ZC) return zcCells((x + .5) * C + c_.gox, (z + .5) * C + c_.goz);
  if (G == G_OCEAN) {
    const double mx = (x + 0.5) * C, mz = (z + 0.5) * C, f = fbm(mx * 0.006, mz * 0.006, sd(91)), far = jshypot(mx - c_.spx, mz - c_.spz);
    double h = 2 + jsround(fbm(mx * 0.03, mz * 0.03, sd(3)) * 1.6);
    if (f > 0.74 && far > 90) { const double k = std::min(1.0, (f - 0.74) / 0.06); h = jsround(h + (15 - h) * k + (vn(mx * .2, mz * .2, sd(8)) - .5) * 2 * k); }
    return (int)std::max(2.0, h);
  }
  if (isEarth()) return earthCells(x, z);
  if (G == G_FLAT) { const double dx = std::fabs((x + 0.5) * C - c_.spx), dz = std::fabs((z + 0.5) * C - c_.spz); return dx < 36 && dz < 36 ? 22 : (dx < 39 && dz < 39 ? 13 : 6); }
  if (G == G_DRAGON) {
    const double mx = (x + 0.5) * C, mz = (z + 0.5) * C, d = jshypot(mx - c_.spx, mz - c_.spz);
    double h = 22 + (fbm(mx * .018, mz * .018, sd(4)) - .5) * 34 + std::max(0.0, vn(mx * .07, mz * .07, sd(9)) - .62) * 120 + std::max(0.0, vn(mx * .25, mz * .25, sd(13)) - .8) * 40;
    h = h + (20 - h) * smooth(85, 55, d); return (int)std::max(6.0, std::min((double)(HC - 30), jsround(h)));
  }
  double h = std::min((double)(deepOn() ? HC : HC - 30), std::max((c_.biov >= 2 && G == 5) ? 0.0 : 3.0, jsround(terrainH(x, z) / C)));
  const Portal& ps = portalSite();
  if (ps.ok && !ps.ret) { const double d = std::max(std::fabs((x + 0.5) * C - ps.x), std::fabs((z + 0.5) * C - ps.z)); if (d < 36) h = jsround(h + (ps.y - h) * smooth(36, 26, d)); }
  return (int)h;
}

double World::terrainH(int x, int z) {
  if (c_.biov >= 2 && c_.genv == 5) return WATER + climate((x + 0.5) * C, (z + 0.5) * C).h;
  const double mx = (x + 0.5) * C, mz = (z + 0.5) * C;
  double h = 4.4 + (fbm(mx * 0.012, mz * 0.012, c_.seed) - 0.5) * 4.6 + (fbm(mx * 0.045, mz * 0.045, sd(5)) - 0.5) * 1.6 + (vn(mx * 0.4, mz * 0.4, sd(3)) - 0.5) * 0.3;
  const double lk = fbm(mx * 0.008, mz * 0.008, sd(77)); if (lk > 0.66) h = h + (1.3 - h) * smooth(0.66, 0.74, lk);
  const double e = min4(mx, mz, c_.wsz - mx, c_.wsz - mz); if (e < 45) h = 1 + (h - 1) * smooth(4, 45, e);
  if (!deepOn()) return h;
  return std::min((CY_MAX - 5) * C, h + mountainM(mx, mz));
}

const World::Portal& World::portalSite() {
  if (portalDone_) return portal_;
  portalDone_ = true; Portal v;
  const int G = c_.genv;
  if (!(G == 5 || G == G_FLAT1 || G == G_DRAGON)) { portal_ = v; return portal_; }
  v.ok = true;
  if (G == G_DRAGON) { v.x = jsround(c_.spx / 16) * 16; v.z = jsround(c_.spz / 16) * 16; v.y = 20; v.ret = true; }
  else {
    Mulberry r((int32_t)((uint32_t)c_.seed ^ 0x7f4a7c15u));
    const double a = r() * 6.283, maxD = std::max(70.0, c_.wsz / 2 - 56); const double d = std::min(260.0, maxD) * (.62 + r() * .38);
    const double x = std::max(48.0, std::min(c_.wsz - 48, jsround((c_.spx + std::cos(a) * d) / 16) * 16)), z = std::max(48.0, std::min(c_.wsz - 48, jsround((c_.spz + std::sin(a) * d) / 16) * 16));
    double y = 25;
    if (G != G_FLAT1) {
      // the portal's height needs terrainH, which may need the portal (no: terrainH never calls portalSite)
      double t = 0; const int O[5][2] = {{0, 0}, {-8, -8}, {8, -8}, {-8, 8}, {8, 8}};
      for (auto& o : O) t += terrainH((int)std::floor((x + o[0]) / C), (int)std::floor((z + o[1]) / C));
      y = jsround(t / 5 / C); y = std::max(std::ceil((WATER + 1.2) / C), std::min(y, 60.0));
    }
    v.x = x; v.z = z; v.y = y;
  }
  portal_ = v; return portal_;
}
bool World::inPortalZone(double xm, double zm) { const Portal& ps = portalSite(); return ps.ok && std::fabs(xm - ps.x) < 32 && std::fabs(zm - ps.z) < 32; }

// ---------------------------------------------------------------- the earth and the city
int World::eBit(int px, int py) const {
  px = ((px % EARTH_W) + EARTH_W) % EARTH_W; if (py < 0 || py >= EARTH_H) return py < 0 ? 0 : 1;
  if (py >= 3968) return 1;   // the mask's data stops at 85°S: all of it further south is Antarctica's ice
  const int64_t k = (int64_t)py * EARTH_W + px; if (c_.ebits.empty()) return 0;
  return (c_.ebits[(size_t)(k >> 3)] >> (k & 7)) & 1;
}
double World::landAt(double gx, double gz) {
  const double wx = gx + (fbm(gx / 9000, gz / 9000, 77) - .5) * 7000 + (vn(gx / 1400, gz / 1400, 78) - .5) * 900,
               wz = gz + (fbm(gx / 9000 + 31, gz / 9000, 79) - .5) * 7000 + (vn(gx / 1400, gz / 1400 + 9, 80) - .5) * 900;
  const double fx = wx / EM_X - .5, fy = wz / EM_Y - .5, ixd = std::floor(fx), iyd = std::floor(fy), tx = fx - ixd, ty = fy - iyd;
  const int ix = toI32(ixd), iy = toI32(iyd);
  const double a = eBit(ix, iy), b = eBit(ix + 1, iy), c = eBit(ix, iy + 1), d = eBit(ix + 1, iy + 1);
  return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty;
}
bool World::earthLL(double X, double Z, double& lon, double& lat) const {
  if (c_.earthN == 2) return eqe::inv(X, Z, lon, lat);
  lon = X / 111319.49 - 180; lat = 90 - Z / 111132.95; return true;
}
double World::earthLand(double X, double Z) {
  if (c_.earthN != 2) return landAt(X, Z);
  double lon, lat; if (!eqe::inv(X, Z, lon, lat)) return 0;   // outside the Earth: open sea
  return landAt((lon + 180) * 111319.49, (90 - lat) * 111132.95);
}
double World::earthLandIn(double X, double Z) {   // the land at a point, held inside the Earth (past the edge: the edge's)
  if (c_.earthN != 2) return landAt(X, Z);
  const double ym = eqe::yMax() * eqe::R; Z = std::clamp(Z, 1.0, 2 * ym - 1); double lon, lat;
  if (!eqe::inv(X, Z, lon, lat)) { const double y = ym - Z, t0 = y / eqe::R; double th = t0 / eqe::A1; for (int k = 0; k < 8; k++) th -= (eqe::yOf(th) - t0) / eqe::dyOf(th);
    lat = std::asin(std::clamp(2 * std::sin(th) / eqe::S3, -1.0, 1.0)) * 180 / eqe::PI; lon = X < eqe::xMax() * eqe::R ? -179.999 : 179.999; }
  return landAt((lon + 180) * 111319.49, (90 - lat) * 111132.95);
}
int World::earthCells(int x, int z) {
  const double gx = (x + .5) * C + c_.gox, gz = (z + .5) * C + c_.goz; double h;
  const double cw = isEvent() ? cityW(gx, gz) : 0; if (cw >= 1) return CITY_Y;
  const double l = landAt(gx, gz) + (fbm(gx / 2200, gz / 2200, 81) - .5) * .22;
  if (l < .5) h = std::max(.6, WATER - .35 - (.5 - l) * 5);
  else {
    const double t = smooth(.5, .6, l), mt = std::pow(std::max(0.0, fbm(gx / 40000, gz / 40000, 90) - .52) * 2.1, 1.6) * 7;
    const double base = 4.4 + (fbm(gx * 0.012, gz * 0.012, c_.seed) - 0.5) * 4.6 + (fbm(gx * 0.045, gz * 0.045, sd(5)) - 0.5) * 1.6 + (vn(gx * 0.4, gz * 0.4, sd(3)) - 0.5) * 0.3 + mt;
    h = WATER + .35 + (base - (WATER + .35)) * t;
  }
  if (cw > 0) h = h * (1 - cw) + CITY_Y * C * cw;
  return (int)std::min((double)(HC - 30), std::max(3.0, jsround(h / C)));
}
static inline double lonOf(double gx) { return gx / 111319.49 - 180; }
static inline double latOf(double gz) { return 90 - gz / 111132.95; }
int World::earthBiome(double gx, double gz) {
  const double lat = latOf(gz), lon = lonOf(gx), al = std::fabs(lat);
  double n = fbm(gx / 60000, gz / 60000, 301), n2 = fbm(gx / 25000, gz / 25000, 302);
  if (c_.biov >= 3) { n = n * .45 + fbm(gx / 300, gz / 300, 303) * .55; n2 = n2 * .35 + fbm(gx / 240, gz / 240, 304) * .65; }
  if (al > 63 || lat < -58) return B_snow;
  if (al > 55) return n > .5 ? B_snow : B_forest;
  const bool sahara = lat > 14 && lat < 33 && lon > -17 && lon < 62, aus = lat < -19 && lat > -32 && lon > 117 && lon < 145, swUS = lat > 26 && lat < 37 && lon > -117 && lon < -104,
             kala = lat < -18 && lat > -28 && lon > 15 && lon < 25, gobi = lat > 38 && lat < 46 && lon > 90 && lon < 112, atac = lat < -18 && lat > -28 && lon > -71 && lon < -68;
  if (sahara || aus || swUS || kala || gobi || atac) return n2 > .78 ? B_savanna : B_desert;
  if (al < 10) return n2 < .3 ? B_savanna : B_jungle;
  if (al < 18) return n2 > .55 ? B_jungle : B_savanna;
  if (al < 35) return n > .62 ? B_desert : n2 > .5 ? B_forest : B_plains;
  return n2 > .45 ? B_forest : B_plains;
}
double World::cityW(double gx, double gz) const { const double d = jshypot(gx - ROX, gz - ROZ); return d <= RIY_R ? 1 : d < RIY_R + 400 ? 1 - (d - RIY_R) / 400 : 0; }
struct RoadHit { bool ok = false; double d = 0, hw = 0; char k = 0; };
static RoadHit roadLine(double u) {
  static const double RD[3][2] = {{2000, 22}, {500, 11}, {100, 5.5}}; static const char RK[3] = {'h', 's', 'l'};
  for (int i = 0; i < 3; i++) { const double P = RD[i][0], hw = RD[i][1]; const double m = std::fmod(std::fmod(u, P) + P, P), d = std::min(m, P - m); if (d <= hw + SIDEW) return {true, d, hw, RK[i]}; }
  return {};
}
int World::cityTop(double gx, double gz) const {
  const double u = gx - ROX, v = gz - ROZ; const RoadHit a = roadLine(u), b = roadLine(v);
  const bool inA = a.ok && a.d <= a.hw, inB = b.ok && b.d <= b.hw;
  if (inA || inB) {
    if (inA && inB) return 23;
    const RoadHit& r = inA ? a : b; const double along = inA ? v : u;
    const RoadHit& o = inA ? b : a;
    if (o.ok && o.d <= o.hw + SIDEW + 4 && o.d > o.hw) return (std::fmod(std::floor(along * 2.5), 2) == 0) ? 10 : 23;
    const double d = r.d; const bool dash = std::fmod(std::fmod(along, 8) + 8, 8) < 4;
    if (r.k == 'h') { if (d < 1) return 19; if (std::fabs(d - 1.3) < .12) return 24; for (double L : {4.9, 8.4, 11.9, 15.4, 18.9}) if (std::fabs(d - L) < .12 && dash) return 10; if (std::fabs(d - (r.hw - .6)) < .12) return 10; return 23; }
    if (r.k == 's') { if (d < .25) return 24; if (std::fabs(d - 5.5) < .12 && dash) return 10; return 23; }
    if (d < .12 && dash) return 10; return 23;
  }
  if ((a.ok && a.d <= a.hw + SIDEW) || (b.ok && b.d <= b.hw + SIDEW)) { const double dd = (a.ok && a.d <= a.hw + SIDEW) ? a.d - a.hw : b.d - b.hw; return dd < .35 ? 10 : 19; }
  return 4;
}

// ---------------------------------------------------------------- biomes
int World::biomeAt(double mx, double mz) {
  const int G = c_.genv;
  if (c_.biov >= 2 && G == 5) return climate(mx, mz).b;
  if (G == G_FLAT || G == G_ZC || G == G_FLAT1 || G == G_DGE) return B_plains;
  if (isEarth()) return earthBiome(mx + c_.gox, mz + c_.goz);
  double t = fbm(mx * 0.0035, mz * 0.0035, sd(101)), h = fbm(mx * 0.0035, mz * 0.0035, sd(202));
  { const double d = jshypot(mx - c_.spx, mz - c_.spz), w = 1 - smooth(40, 90, d); t = t + (0.48 - t) * w; h = h + (0.5 - h) * w; }
  if (t < 0.36) return B_snow; if (t > 0.6 && h < 0.44) return B_desert; if (t > 0.56 && h < 0.56) return B_savanna;
  if (h > 0.62) return t > 0.52 ? B_jungle : B_forest; return B_plains;
}
double World::earthGrid(std::unordered_map<int64_t, double>& m, double step, double x, double z, bool wide) {   // bilinear between grid points (the mask is ~5 km a pixel: plenty)
  const double fx = x / step, fz = z / step; const int64_t X = (int64_t)std::floor(fx), Z = (int64_t)std::floor(fz); const double u = fx - X, v = fz - Z; double c[4];
  for (int i = 0; i < 4; i++) { const int64_t gx = X + (i & 1), gz = Z + (i >> 1), k = (gx << 32) ^ (gz & 0xffffffffLL); auto it = m.find(k);
    if (it != m.end()) { c[i] = it->second; continue; }
    const double px = gx * step, pz = gz * step; const double val = wide ? (earthLandIn(px + 60000, pz) + earthLandIn(px - 60000, pz) + earthLandIn(px, pz + 60000) + earthLandIn(px, pz - 60000)) * .25 : earthLand(px, pz);   // how far inland: points past the edge count as the edge (the poles stay land)
    if (m.size() > 300000) m.clear(); m.emplace(k, val); c[i] = val; }
  return (c[0] * (1 - u) + c[1] * u) * (1 - v) + (c[2] * (1 - u) + c[3] * u) * v;
}
const double* World::metreTint(int X, int Z) {
  const int64_t k = (int64_t)X * 4000003 + Z; auto it = bm_.find(k); if (it != bm_.end()) return it->second.data();
  double a[3] = {0, 0, 0}; int n = 0;   // like Minecraft's biome blend: a 7x7 box of metres
  for (int dz = -3; dz <= 3; dz++) for (int dx = -3; dx <= 3; dx++) { const int b = biomeAt(X + dx + .5, Z + dz + .5); const double* t = btint(b); a[0] += t[0]; a[1] += t[1]; a[2] += t[2]; n++; }
  if (bm_.size() > 200000) bm_.clear();
  return bm_.emplace(k, std::array<double, 3>{a[0] / n, a[1] / n, a[2] / n}).first->second.data();
}
const double* World::biomeTint(int x, int z) {
  if (!refTint && c_.biov >= 2 && c_.genv == 5) {   // smooth: bilinear between the metres' colours, so neighbouring blocks differ softly
    thread_local std::array<double, 3> ring[8]; thread_local int ri = 0; std::array<double, 3>& o = ring[ri = (ri + 1) & 7];
    const double fx = x * C - 0.5, fz = z * C - 0.5; const int X = (int)std::floor(fx), Z = (int)std::floor(fz); const double u = fx - X, v = fz - Z;
    const double *a = metreTint(X, Z), *b = metreTint(X + 1, Z), *c = metreTint(X, Z + 1), *d = metreTint(X + 1, Z + 1);
    for (int i = 0; i < 3; i++) o[i] = (a[i] * (1 - u) + b[i] * u) * (1 - v) + (c[i] * (1 - u) + d[i] * u) * v;
    return o.data();
  }
  // the original caches by (x>>3)*100000+(z>>3): the first column asked in each 8x8 sets the colour (kept as is)
  const int64_t k = (int64_t)(x >> 3) * 100000 + (z >> 3);
  auto it = bt_.find(k); if (it != bt_.end()) return it->second.data();
  const int b = biomeAt((x + 0.5) * C, (z + 0.5) * C); const double* t0 = btint(b); std::array<double, 3> v{t0[0], t0[1], t0[2]};
  if (c_.biov >= 2 && c_.genv == 5) {
    double a[3] = {0, 0, 0}; int n = 0;
    for (int dz = -6; dz <= 6; dz += 4) for (int dx = -6; dx <= 6; dx += 4) { const double* t = bioTint(biomeAt((x + .5) * C + dx, (z + .5) * C + dz)); if (!t) t = kBtPlains; a[0] += t[0]; a[1] += t[1]; a[2] += t[2]; n++; }
    v = {a[0] / n, a[1] / n, a[2] / n};
  }
  if (bt_.size() > 40000) bt_.clear();
  return bt_.emplace(k, v).first->second.data();
}

// ---------------------------------------------------------------- mountains and caves
double World::mountainM(double mx, double mz) {
  if (!deepOn()) return 0;
  const double mask = smooth(.5, .66, fbm(mx * .0017, mz * .0017, sd(500))); if (mask <= 0) return 0;
  const double r = 1 - std::fabs(2 * fbm(mx * .0055, mz * .0055, sd(501)) - 1);
  double h = (std::pow(r, 2.3) * 84 + fbm(mx * .02, mz * .02, sd(502)) * 16 + (vn(mx * .09, mz * .09, sd(503)) - .5) * 3) * mask;
  if (!c_.natSpawn) h *= smooth(140, 260, jshypot(mx - c_.spx, mz - c_.spz)); h *= smooth(40, 120, min4(mx, mz, c_.wsz - mx, c_.wsz - mz));
  return std::max(0.0, h);
}
bool World::caveAir(double mx, double my, double mz, double surf) {
  if (my < CY_MIN * C + 3) return false;
  const bool ent = vn(mx * .012, mz * .012, sd(610)) > .8;
  if (my > surf - (ent ? 0 : 3.5)) return false;
  if (surf < WATER + 1.3 && my > -14) return false;
  if (!c_.natSpawn && jshypot(mx - c_.spx, mz - c_.spz) < 24 && my > -12) return false;
  const double a = vn3(mx / 26, my / 17, mz / 26, sd(611)) - .5, b = vn3(mx / 26, my / 17, mz / 26, sd(612)) - .5;
  if (a * a + b * b < (ent ? .0028 : .0021)) return true;
  if (my < -10) { const double c = vn3(mx / 64, my / 30, mz / 64, sd(613)) * .72 + vn3(mx / 22, my / 12, mz / 22, sd(614)) * .28; if (c > .715) return true; }
  if (my < -40) { const double d = vn3(mx / 40, my / 40, mz / 40, sd(615)) - .5; if (std::fabs(d) < .012 && vn3(mx / 90, my / 90, mz / 90, sd(616)) > .55) return true; }
  return false;
}


// ---------------------------------------------------------------- one chunk
struct World::Ctx {
  int cx = 0, cz = 0, x0 = 0, z0 = 0;
  std::vector<uint16_t> g; std::vector<uint8_t> sol; std::vector<int32_t> rec; int nb = 1;  // nb = ch.b.length (starts as [null])
  std::vector<uint16_t> gc; std::vector<float> ctop; std::vector<uint8_t> cav; bool hasCav = false;
  bool ovDone = false; std::unordered_map<int64_t, int> ov;
  int addBlock(int x, int y, int z, int s, int m, bool p = false, int sy = 0, int r = 0) {
    const int lid = nb; if (lid > 65535) return 0; if (!sy) sy = s;
    if (x < x0 || z < z0 || x + s > x0 + CS || z + s > z0 + CS || y < 0 || y + sy > HC) return 0;
    nb++; const int32_t R8[8] = {x, y, z, s, m, p ? 1 : 0, sy, r}; rec.insert(rec.end(), R8, R8 + 8);
    const bool ex = m >= 0 && m < NMATS && (MATS[m].has & 1);
    const uint8_t sv = (ex && MATS[m].k == 0 && m != 6 && m != 27 && !MATS[m].tr) ? 1 : 0;
    for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + s; zz++) {
      const int base = (zz - z0) * CS + CS * CS * yy - x0;
      std::fill(g.begin() + base + x, g.begin() + base + x + s, (uint16_t)lid); std::fill(sol.begin() + base + x, sol.begin() + base + x + s, sv);
    }
    return lid;
  }
  bool canPlace(int x, int y, int z, int s, int sy = 0) {
    if (!sy) sy = s; if (y < 0 || y + sy > HC || x < x0 || z < z0 || x + s > x0 + CS || z + s > z0 + CS) return false;
    for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + s; zz++) { const int base = (zz - z0) * CS + CS * CS * yy - x0; for (int xx = x; xx < x + s; xx++) if (g[base + xx]) return false; }
    return true;
  }
  bool bandCave(int x, int y, int z) const {
    return hasCav && y < HC && cav[(size_t)(((x - x0) / 5) + CBW * (((z - z0) / 5) + CBW * (y / 5)))] == 1;
  }
};
static inline int cIdx(int X, int Y, int Z) { return X + CBW * (Z + CBW * Y); }

GenChunk World::gen(int cx, int cz) {
  Ctx ch; ch.cx = cx; ch.cz = cz; ch.x0 = cx * CS; ch.z0 = cz * CS;
  ch.g.assign(CELLS, 0); ch.sol.assign(CELLS, 0); ch.gc.assign(CCELLS, 0); ch.rec.reserve(8 * 4096);
  genNatural(ch); genDeep(ch);
  GenChunk o; o.cx = cx; o.cz = cz; o.x0 = ch.x0; o.z0 = ch.z0; o.g = std::move(ch.g); o.sol = std::move(ch.sol); o.rec = std::move(ch.rec);
  o.gc = std::move(ch.gc); o.ctop = std::move(ch.ctop); if (ch.hasCav) o.cav = std::move(ch.cav); o.nblocks = ch.nb - 1;
  return o;
}

void World::deepPrep(Ctx& ch) {
  const int x0 = ch.x0, z0 = ch.z0; ch.ctop.assign(CBW * CBW, 0.f);
  for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) { const int xc = x0 + X * 5 + 2, zc = z0 + Z * 5 + 2; ch.ctop[X + CBW * Z] = (float)(deepOn() ? terrainH(xc, zc) : terrainCells(xc, zc) * C); }
  ch.hasCav = false;
  if (deepOn() && !isEvent()) {
    std::vector<uint8_t> cav(CBW * CBW * (HC / 5), 0); bool any = false;
    for (int Yb = 0; Yb < HC / 5; Yb++) for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) {
      const double s = ch.ctop[X + CBW * Z], my = Yb + .5; if (my > s + .5) continue;
      if (caveAir((x0 + X * 5 + 2.5) * C, my, (z0 + Z * 5 + 2.5) * C, s)) { cav[X + CBW * (Z + CBW * Yb)] = 1; any = true; }
    }
    if (any) { ch.cav = std::move(cav); ch.hasCav = true; }
  }
}

void World::genDeep(Ctx& ch) {
  const auto OV = oreVeins((int)std::floor(ch.x0 / (double)CS), (int)std::floor(ch.z0 / (double)CS));
  auto& g = ch.gc; const int x0 = ch.x0, z0 = ch.z0; const auto& top = ch.ctop;
  Mulberry R(imul(ch.cx + 3, 73517) ^ imul(ch.cz + 11, 31337) ^ c_.seed);
  const int G = c_.genv; const bool flat = G == G_FLAT || G == G_FLAT1 || G == G_DGE || G == G_ZC, city = isEvent(); const double bandTop = HC * C;
  const bool B5 = c_.biov >= 2 && G == 5;
  for (int Z = 0; Z < CBW; Z++) for (int X = 0; X < CBW; X++) {
    const double s = top[X + CBW * Z], mx = (x0 + X * 5 + 2.5) * C, mz = (z0 + Z * 5 + 2.5) * C;
    double steep = 0;
    if (s > bandTop) {
      const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
      for (auto& dd : D) { const int X2 = X + dd[0], Z2 = Z + dd[1]; const double t2 = (X2 >= 0 && Z2 >= 0 && X2 < CBW && Z2 < CBW) ? (double)top[X2 + CBW * Z2] : terrainH(x0 + X2 * 5 + 2, z0 + Z2 * 5 + 2); steep = std::max(steep, std::fabs(t2 - s)); }
    }
    for (int Y = 0; Y < NCY; Y++) {
      const int yc = CY_MIN + Y * 5; if (yc >= 0 && yc < HC) continue; const double my = yc * C + .5;
      int m = 0;
      if (yc < 0) {
        if (B5 && my > s) m = 0;
        else if (Y < 3 && (Y == 0 || R() < (Y == 1 ? .6 : .25))) m = BEDROCK;
        else if (!flat && !city && caveAir(mx, my, mz, s)) m = 0;
        else {
          m = 3; const double q = h3(X + x0, Y, Z + z0, sd(77));
          if (!flat) {
            const double bl = vn3(mx / 9, my / 7, mz / 9, sd(620)); if (bl > .8) m = my > -30 ? 2 : GRAVEL; else if (bl < .12 && my > -50) m = CLAYB;
            const bool deep = my < -50; if (deep && m == 3) m = DSLATE; else if (q > .975 && my < -35 && my > -62 && m == 3) m = TUFFB;
            int o = -1; if (m == 3 || m == DSLATE || m == TUFFB) { auto it = OV.find(oreKey(X, (int)std::floor(my), Z)); if (it != OV.end()) o = it->second; }
            if (o >= 0 && !c_.ores[o][7]) m = (m == DSLATE && c_.ores[o][1]) ? c_.ores[o][1] : c_.ores[o][0];
            else if (my < -84 && q < .5 && vn3(mx / 2.1, my / 2.1, mz / 2.1, sd(700)) < .06) m = OBSID;
          }
          if (m && B5 && s < 0 && my > s - 2.2) {
            const int b = biomeAt(mx, mz); const double q2 = h3(X + x0, Y + 7, Z + z0, sd(78));
            m = b == B_deep_ocean ? (q2 < .7 ? BM::gravel : BM::clay) : b == B_frozen_ocean ? (q2 < .5 ? BM::gravel : 4) : (b == B_river || b == B_frozen_river) ? (q2 < .55 ? 4 : q2 < .85 ? BM::gravel : BM::clay) : (q2 < .88 ? 4 : BM::gravel);
          }
        }
      } else if (my < s) {
        if (caveAir(mx, my, mz, s)) m = 0;
        else {
          const double d = s - my;
          if (B5) {
            const int b = biomeAt(mx, mz); const double q2 = h3(X + x0, Y, Z + z0, sd(79));
            if (b == B_jagged_peaks || b == B_frozen_peaks || b == B_snowy_slopes || b == B_grove)
              m = d < 1 ? ((b == B_frozen_peaks && q2 < .35) ? BM::pice : (steep > 3.2 && b != B_grove) ? 3 : BM::snow) : d < 3 ? (b == B_frozen_peaks ? BM::pice : steep > 2.2 ? 3 : BM::snow) : 3;
            else if (b == B_stony_peaks || b == B_stony_shore) m = (d < 1 && q2 < .25) ? BM::gravel : 3;
            else if (b == B_badlands) m = d < 1 ? BM::rsand : BM::tcs[toI32(std::floor(my * 1.3 + fbm(mx * .02, mz * .02, sd(81)) * 4)) & 7];
            else m = d < 1 ? 1 : d < 4 ? 2 : 3;
          } else m = steep > 2.2 ? 3 : d < 1 ? (my > bandTop + 50 ? SNOWB : 1) : d < 4 ? 2 : 3;
          if (m == 3) { auto it = OV.find(oreKey(X, (int)std::floor(my), Z)); if (it != OV.end()) m = c_.ores[it->second][0]; }
        }
      }
      g[cIdx(X, Y, Z)] = (uint16_t)m;
    }
    if (B5 && !flat && !city) for (int Y = 1; Y < NCY - 1; Y++) {
      const int yc = CY_MIN + Y * 5; if (yc >= -5) break; const int i = cIdx(X, Y, Z), m = g[i]; if (!m || m == BEDROCK) continue;
      const bool up = !g[cIdx(X, Y + 1, Z)], dn = !g[cIdx(X, Y - 1, Z)]; if (!up && !dn) continue;
      const double my = yc * C + .5; const int cb = caveBiome(mx, my, mz, s); if (!cb) continue; const double q2 = h3(X + x0, Y, Z + z0, sd(82));
      if (cb == B_lush_caves) g[i] = (uint16_t)(up ? (q2 < .8 ? BM::moss : BM::clay) : (q2 < .6 ? BM::moss : m));
      else if (cb == B_dripstone_caves) g[i] = (uint16_t)(q2 < .75 ? BM::tcs[3] : BM::sandst);
      else if (cb == B_deep_dark) g[i] = (uint16_t)(q2 < .04 ? BM::lantern : q2 < .6 ? BM::deepT : BM::blackC);
    }
  }
}

// ---------------------------------------------------------------- the band (0..20 m): ground, trees, rocks, flowers
namespace {
enum Kind { K_NONE, K_OAK, K_BIRCH, K_DARK, K_CHERRY, K_SPRUCE, K_JUNGLE, K_ACACIA, K_SWAMP };
const int WOOD[9][2] = {{5, 6}, {5, 6}, {221, 223}, {230, 232}, {236, 238}, {218, 27}, {224, 226}, {227, 229}, {5, 6}};  // swamp uses oak
double densOf(int b) {
  switch (b) {
    case B_plains: return .05; case B_meadow: return .04; case B_forest: return 1.9; case B_birch_forest: return 1.7; case B_dark_forest: return 2.8;
    case B_flower_forest: return .9; case B_cherry_grove: return 1.2; case B_taiga: return 1.8; case B_snowy_taiga: return 1.2; case B_grove: return 1.3;
    case B_snowy_plains: return .05; case B_windswept_hills: return .45; case B_jungle: return 3.2; case B_sparse_jungle: return .8; case B_savanna: return .38;
    case B_swamp: return 1.1; default: return 0;
  }
}
bool flOf(int b, int& n, double& p) {
  switch (b) {
    case B_plains: n = 30; p = .25; return true; case B_meadow: n = 80; p = .55; return true; case B_flower_forest: n = 90; p = .8; return true;
    case B_cherry_grove: n = 50; p = .6; return true; case B_forest: n = 25; p = .2; return true; case B_birch_forest: n = 25; p = .25; return true;
    case B_dark_forest: n = 12; p = .1; return true; case B_taiga: n = 18; p = .05; return true; case B_grove: n = 6; p = 0; return true;
    case B_jungle: n = 70; p = .08; return true; case B_sparse_jungle: n = 45; p = .1; return true; case B_savanna: n = 40; p = .03; return true;
    case B_swamp: n = 22; p = .1; return true; case B_windswept_hills: n = 14; p = .1; return true; case B_river: n = 8; p = .1; return true;
    case B_mushroom: n = 0; p = 0; return true; default: return false;
  }
}
}  // namespace

void World::genNatural(Ctx& ch) {
  deepPrep(ch);
  const int x0 = ch.x0, z0 = ch.z0, G = c_.genv; Mulberry R(imul(ch.cx + 1, 92821) ^ imul(ch.cz + 7, 68917) ^ c_.seed);
  std::vector<int16_t> hc(CS * CS);
  for (int z = 0; z < CS; z++) for (int x = 0; x < CS; x++) hc[x + z * CS] = (int16_t)terrainCells(x0 + x, z0 + z);
  auto H = [&](int x, int z) -> int { const int i = (x - x0) + (z - z0) * CS; return (i >= 0 && i < CS * CS) ? hc[i] : 0; };
  const bool inCityC = isEvent() && cityW(x0 * C + c_.gox + CHM / 2.0, z0 * C + c_.goz + CHM / 2.0) > 0;
  const bool B2 = c_.biov >= 2 && G == 5 && !inCityC; std::vector<uint8_t> bc;
  if (B2) { bc.resize(CS * CS); for (int z = 0; z < CS; z++) for (int x = 0; x < CS; x++) bc[x + z * CS] = (uint8_t)biomeAt((x0 + x) * C, (z0 + z) * C); }
  auto BIOc = [&](int x, int z) -> int { const int i = (x - x0) + (z - z0) * CS; return (i >= 0 && i < CS * CS) ? bc[i] : 0; };
  const int32_t sd83 = sd(83);
  auto surf2 = [&](int x, int y, int z, int s, bool top, double hh, int hcol) -> int {
    const int b = BIOc(x, z), dd = hcol - (y + s); const double q = h2(x * 7 + y, z * 13 + y, sd83);
    if (c_.seaV && hh < WATER - .05 && b != B_swamp && b != B_mushroom) {   // under the water: no grass; the sea floor is mostly dirt, then sand, gravel, clay (in patches)
      const double p = fbm(x * C * .05, z * C * .05, sd(524)) * .82 + fbm(x * C * .22, z * C * .22, sd(77)) * .18;
      if (b == B_river || b == B_frozen_river) return p < .45 ? 4 : p < .7 ? 2 : p < .85 ? BM::gravel : BM::clay;
      if (b == B_warm_ocean) return p < .5 ? 4 : p < .85 ? 2 : BM::clay;
      if (b == B_deep_ocean) return p < .5 ? 2 : p < .72 ? BM::gravel : p < .88 ? BM::clay : 4;
      if (b == B_beach || b == B_snowy_beach || b == B_desert) return dd < 4 ? 4 : BM::sandst;
      return p < .56 ? 2 : p < .76 ? 4 : p < .88 ? BM::gravel : BM::clay; }
    if (hh < WATER + .5 && (b == B_ocean || b == B_deep_ocean || b == B_warm_ocean || b == B_frozen_ocean || b == B_river || b == B_frozen_river || b == B_beach ||
                            b == B_snowy_beach || b == B_swamp || b == B_mushroom || b == B_stony_shore)) {
      if (b == B_swamp) return top ? (q < .5 ? BM::mud : 1) : 2; if (b == B_stony_shore) return 3; if (b == B_mushroom) return top ? 1 : 2;
      return b == B_deep_ocean ? (q < .7 ? BM::gravel : BM::clay) : (b == B_river || b == B_frozen_river) ? (q < .6 ? 4 : q < .85 ? BM::gravel : BM::clay) : 4;
    }
    if (b == B_desert) return dd < 14 ? 4 : BM::sandst;
    if (b == B_beach || b == B_snowy_beach) return (top && b == B_snowy_beach) ? BM::snow : dd < 10 ? 4 : BM::sandst;
    if (b == B_badlands) return top ? BM::rsand : dd < 4 ? BM::rsand : BM::tcs[toI32(std::floor((y * C) * 1.3 + fbm(x * C * .02, z * C * .02, sd(81)) * 4)) & 7];
    if (b == B_stony_shore || b == B_stony_peaks) return (top && q < .2) ? BM::gravel : 3;
    const bool snowy = b == B_snowy_plains || b == B_ice_spikes || b == B_snowy_taiga || b == B_snowy_slopes || b == B_grove || b == B_jagged_peaks ||
                       b == B_frozen_peaks || b == B_frozen_river || b == B_frozen_ocean;
    if (top) return snowy ? BM::snow : (b == B_swamp && q < .18) ? BM::mud : (b == B_taiga && q < .22) ? 2 : 1;
    return dd < 10 ? 2 : (q < .3 ? 20 : 2);
  };
  const int32_t sd21 = sd(21);
  auto rocky = [&](double x, double z) { return fbm(x * C * 0.018, z * C * 0.018, sd21); };
  const int NB = CS / 5; std::vector<int16_t> baseY(NB * NB);
  for (int Z = 0; Z < NB; Z++) for (int X = 0; X < NB; X++) {
    int mn = 1000000000; for (int z = Z * 5; z < Z * 5 + 5; z++) for (int x = X * 5; x < X * 5 + 5; x++) mn = std::min(mn, (int)hc[x + z * CS]);
    const int nb = (G == G_FLAT1 || G == G_DGE) ? (int)std::floor(mn / 5.0) : std::max(0, (int)std::floor((mn - 1) / 5.0)); baseY[X + Z * NB] = (int16_t)(nb * 5);
    const bool sandy = mn * C < WATER + 0.6;
    for (int y = 0; y < nb; y++) {
      if (ch.bandCave(x0 + X * 5, y * 5, z0 + Z * 5)) continue;
      int m = G == G_DGE ? GRIDF : G == G_FLAT1 ? (y == nb - 1 ? 1 : y >= nb - 3 ? 2 : 3) : y == nb - 1 ? (sandy ? 4 : 2) : (sandy && y >= nb - 2) ? 4 : (R() < 0.15 ? 19 : 3);
      if (G >= 2 && m == 3) {
        R(); if (!ch.ovDone) { ch.ov = oreVeins((int)std::floor(x0 / (double)CS), (int)std::floor(z0 / (double)CS)); ch.ovDone = true; }
        auto it = ch.ov.find(oreKey(X, y, Z)); if (it != ch.ov.end() && !c_.ores[it->second][7]) m = c_.ores[it->second][0];
      }
      if (B2 && (m == 2 || m == 4 || m == 19)) { const int b = BIOc(x0 + X * 5, z0 + Z * 5); if (b == B_desert || b == B_beach || b == B_snowy_beach) m = y >= nb - 3 ? 4 : BM::sandst; else if (b == B_badlands) m = BM::tcs[(y * 5 + nb) & 7]; }
      ch.addBlock(x0 + X * 5, y * 5, z0 + Z * 5, 5, m);
    }
  }
  int maxH = 0; for (auto v : hc) maxH = std::max(maxH, (int)v);
  auto& g = ch.g;
  auto need = [&](int x, int y, int z) { return y >= baseY[((x - x0) / 5) + ((z - z0) / 5) * NB] && y < H(x, z) && !ch.bandCave(x, y, z); };
  auto occ = [&](int x, int y, int z) { return g[(x - x0) + CS * ((z - z0) + CS * y)] != 0; };
  auto fits = [&](int x, int y, int z, int s) {
    if (x + s > x0 + CS || z + s > z0 + CS) return false;
    for (int yy = y; yy < y + s; yy++) for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) if (!need(xx, yy, zz) || occ(xx, yy, zz)) return false;
    return true;
  };
  for (int y = 0; y < maxH; y++) for (int z = z0; z < z0 + CS; z++) for (int x = x0; x < x0 + CS; x++) {
    if (!need(x, y, z) || occ(x, y, z)) continue;
    int smax = 1; for (int s = 2; s <= 4; s++) { if (fits(x, y, z, s)) smax = s; else break; }
    int s = smax; if (smax > 1) { const double r = R(); s = r < 0.4 ? smax : r < 0.75 ? smax - 1 : 1 + (int)(R() * smax); }
    bool top = false; for (int zz = z; zz < z + s && !top; zz++) for (int xx = x; xx < x + s; xx++) if (H(xx, zz) <= y + s) { top = true; break; }
    int cm = 0;
    if (inCityC && top) {
      const double gxx = (x + .5) * C + c_.gox, gzz = (z + .5) * C + c_.goz;
      if (cityW(gxx, gzz) >= 1) {
        cm = cityTop(gxx, gzz);
        if (s > 1) { bool uni = true; for (int zz = z; zz < z + s && uni; zz++) for (int xx = x; xx < x + s; xx++) if (cityTop((xx + .5) * C + c_.gox, (zz + .5) * C + c_.goz) != cm) { uni = false; break; }
          if (!uni) { s = 1; top = H(x, z) <= y + 1; } }
      }
    }
    const double hh = H(x, z) * C; int m;
    if (B2) { m = surf2(x, y, z, s, top, hh, H(x, z)); ch.addBlock(x, y, z, s, m); continue; }
    const int bio = biomeAt(x * C, z * C);
    if (G == G_DRAGON) { if (top) m = R() < .05 ? DRB3 : R() < .55 ? DRB1 : DRB2; else m = R() < .4 ? DRB2 : 3; }
    else if (cm && top) m = cm;
    else if (inCityC && cityW((x + .5) * C + c_.gox, (z + .5) * C + c_.goz) >= 1) m = y + s >= H(x, z) - 2 ? 4 : 3;
    else if (hh < WATER + 0.5 || (bio == B_desert && y + s >= H(x, z) - 3)) m = 4;
    else if (top) m = 1;
    else m = y + s >= H(x, z) - 2 ? 2 : (R() < 0.3 ? 20 : 2);
    ch.addBlock(x, y, z, s, m);
  }
  auto topAt = [&](int x, int z, int s) { int t = 0; for (int zz = z; zz < z + s; zz++) for (int xx = x; xx < x + s; xx++) t = std::max(t, H(xx, zz)); return t; };
  auto inC = [&](int x, int z, int s) { return x >= x0 && z >= z0 && x + s <= x0 + CS && z + s <= z0 + CS; };
  auto tryAdd = [&](double xd, double yd, double zd, int s, int m) {
    const int x = (int)jsround(xd), y = (int)jsround(yd), z = (int)jsround(zd);
    if (inC(x, z, s) && ch.canPlace(x, y, z, s)) { ch.addBlock(x, y, z, s, m); return true; } return false;
  };
  auto center = [&](double cx, double y, double cz, int s, int m) { return tryAdd(jsround(cx - s / 2.0), y, jsround(cz - s / 2.0), s, m); };
  auto nearSpawn = [&](int x, int z) { return !isEarth() && !c_.natSpawn && jshypot(x * C - c_.spx, z * C - c_.spz) < 2.5; };
  auto okLand = [&](int x, int z) { return H(x, z) * C > WATER + 0.7 && !nearSpawn(x, z) && !inPortalZone(x * C, z * C) && biomeAt(x * C, z * C) != B_desert; };
  // spawn lift
  if (G != G_FLAT && G != G_FLAT1 && G != G_OCEAN && G != G_ZC && !isEarth() && !c_.natSpawn) {
    const int lx = (int)jsround((c_.spx + 2.5) / C), lz = (int)jsround((c_.spz - 0.5) / C);
    if (inC(lx, lz, 5)) ch.addBlock(lx, topAt(lx, lz, 5), lz, 5, LIFT, true);
  }
  if (B2) {
    // ------------------------------------------------ genBiome2 (the biome world's trees and features)
    if (inPortalZone(x0 * C + 8, z0 * C + 8)) return;
    auto land = [&](int x, int z) { return H(x, z) * C > WATER + .7 && !nearSpawn(x, z) && !inPortalZone(x * C, z * C); };
    auto blob = [&](double cx, double cy, double cz, double rad, int bs, int m, double sq) {
      for (double dy = -rad; dy <= rad; dy += bs) for (double dz = -rad; dz <= rad; dz += bs) for (double dx = -rad; dx <= rad; dx += bs) {
        const double d = (dx * dx + dz * dz) / (rad * rad) + (dy * dy) / (rad * rad * sq * sq); if (d > 1 || (d > .6 && R() < .35)) continue;
        const double px = cx + dx + (R() - .5); const double py = cy + dy; const double pz = cz + dz + (R() - .5);
        const int b = std::max(1, bs - ((d > .7 && R() < .5) ? 1 : 0)); center(px, py, pz, b, m);
      }
    };
    struct SZt { int ts, n0, n1; double cr; int bs; };
    const SZt SZ[4] = {{1, 5, 7, 4, 2}, {2, 4, 6, 7, 3}, {3, 5, 7, 10, 4}, {4, 6, 8, 14, 5}};
    auto tree = [&](int x, int z, int kind, int sz) -> bool {
      SZt S = SZ[sz];
      if (kind == K_JUNGLE && sz >= 2) S = {sz + 1, 9, 13, 13.0 + sz * 2, 5};
      if (kind == K_DARK) S = {std::min(4, S.ts + 1), 3, 5, S.cr + 3, S.bs};
      if (kind == K_BIRCH) { S.n0 = S.n0 + 2; S.n1 = S.n1 + 3; }
      const int LOG = WOOD[kind][0], LEAF = WOOD[kind][1], y0 = topAt(x, z, S.ts); if (!ch.canPlace(x, y0, z, S.ts)) return false;
      const int cnt = S.n0 + (int)(R() * (S.n1 - S.n0 + 1)); int h = 0, tx = x, tz = z; int lean0 = 0, lean1 = 0; const bool lean = kind == K_ACACIA;
      if (lean) { lean0 = R() < .5 ? 1 : -1; lean1 = R() < .5 ? 1 : -1; }
      for (int i = 0; i < cnt; i++) {
        if (lean && i == (int)std::floor(cnt * .55)) { tx += lean0 * S.ts; tz += lean1 * S.ts; }
        if (!tryAdd(tx, y0 + i * S.ts, tz, S.ts, (i == 0 && kind == K_OAK) ? STUMP : LOG)) break; h++;
      }
      if (!h) return false; const double cx = tx + S.ts / 2.0, cz = tz + S.ts / 2.0; const int ty = y0 + h * S.ts;
      if (kind == K_SPRUCE) {
        const int L = std::max(3, (int)jsround(S.cr * .95 / S.bs) + 2);
        for (int j = 0; j < L; j++) {
          const double rad = std::max(S.bs * .5, S.cr * (1 - (double)j / L) * (j % 2 ? 0.8 : 1)); const int y = ty - S.bs * 2 + j * S.bs, b = std::max(1, S.bs - (j > L - 3 ? 1 : 0));
          for (double dz = -rad; dz <= rad; dz += b) for (double dx = -rad; dx <= rad; dx += b) if (dx * dx + dz * dz <= rad * rad && R() > .08) center(cx + dx, y, cz + dz, b, LEAF);
        }
        center(cx, ty - S.bs * 2 + L * S.bs, cz, 1, LEAF); return true;
      }
      if (kind == K_ACACIA) { blob(cx, ty + S.bs * .5, cz, S.cr * 1.35, S.bs, LEAF, .3); blob(cx - lean0 * S.cr * .9, ty - S.bs, cz - lean1 * S.cr * .9, S.cr * .7, S.bs, LEAF, .35); return true; }
      if (kind == K_CHERRY) { blob(cx, ty + S.cr * .15, cz, S.cr * 1.3, S.bs, LEAF, .62); for (int q = 0; q < 4; q++) { const double a = R() * 6.28; center(cx + std::cos(a) * S.cr, ty - S.bs * 1.5, cz + std::sin(a) * S.cr, std::max(1, S.bs - 1), LEAF); } return true; }
      if (kind == K_SWAMP) { blob(cx, ty, cz, S.cr * 1.3, S.bs, LEAF, .42); for (int q = 0; q < 5; q++) { const double a = R() * 6.28, r = S.cr * 1.1; for (int k = 1; k <= 3; k++) center(cx + std::cos(a) * r, ty - k * S.bs, cz + std::sin(a) * r, 1, LEAF); } return true; }
      center(cx, ty, cz, std::min(5, S.bs + 1), LEAF);
      blob(cx, ty + S.cr * .25, cz, S.cr * (kind == K_BIRCH ? .8 : 1), S.bs, LEAF, kind == K_BIRCH ? 1.05 : kind == K_DARK ? .62 : .75);
      if (sz >= 2 || kind == K_JUNGLE || kind == K_DARK) for (int q = 0; q < 3; q++) { const double a = R() * 6.28; blob(cx + std::cos(a) * S.cr * .7, ty - S.cr * .1 - (kind == K_JUNGLE ? S.cr * .6 : 0), cz + std::sin(a) * S.cr * .7, S.cr * .5, S.bs, LEAF, .7); }
      return true;
    };
    auto kindOf = [&](int b) -> int {
      switch (b) {
        case B_plains: return R() < .8 ? K_OAK : K_BIRCH; case B_meadow: return R() < .6 ? K_OAK : K_BIRCH; case B_forest: return R() < .78 ? K_OAK : K_BIRCH;
        case B_birch_forest: return K_BIRCH; case B_dark_forest: return R() < .8 ? K_DARK : K_OAK; case B_flower_forest: return R() < .6 ? K_OAK : K_BIRCH;
        case B_cherry_grove: return K_CHERRY; case B_taiga: case B_snowy_taiga: case B_grove: case B_snowy_plains: return K_SPRUCE;
        case B_windswept_hills: return R() < .6 ? K_SPRUCE : K_OAK; case B_jungle: return K_JUNGLE; case B_sparse_jungle: return R() < .7 ? K_JUNGLE : K_OAK;
        case B_savanna: return R() < .85 ? K_ACACIA : K_OAK; case B_swamp: return K_SWAMP; case B_river: return K_OAK; default: return K_NONE;
      }
    };
    const int QD[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
    for (auto& qd : QD) {
      const int QX = x0 + qd[0] * 40, QZ = z0 + qd[1] * 40;
      auto rp = [&](int mg, int& x, int& z) { x = QX + mg + (int)(R() * (40 - 2 * mg)); z = QZ + mg + (int)(R() * (40 - 2 * mg)); };
      const int qb = BIOc(QX + 20, QZ + 20); const double dn = densOf(qb);
      const double rr = R(); const int nt = (int)std::floor(dn * (3 + rr * 4) * (.6 + fbm((QX + 20) * C * .01, (QZ + 20) * C * .01, sd(50)) * .8));
      for (int n = 0; n < nt; n++) {
        const double r = R(); const int sz = r < .25 ? 0 : r < .6 ? 1 : r < .9 ? 2 : 3; int x, z; rp(sz >= 2 ? 14 : 7, x, z); if (!land(x, z)) continue;
        const int b = BIOc(x, z), kind = kindOf(b); if (kind == K_NONE) continue;
        if (kind == K_JUNGLE && R() < .3) { const int y = topAt(x, z, 2); center(x + 1, y + 1, z + 1, 3, WOOD[K_JUNGLE][1]); continue; }
        tree(x, z, kind, kind == K_JUNGLE ? std::min(3, sz + 1) : sz);
      }
      if (qb == B_ice_spikes && R() < .6) {
        int x, z; rp(6, x, z);
        if (land(x, z)) {
          const bool big = R() < .25; const int hh = big ? 60 + (int)(R() * 60) : 12 + (int)(R() * 28); const int b0 = big ? 4 : 2 + (int)(R() * 2); int y = topAt(x, z, b0);
          for (int i = 0; i < hh; i += b0) { const int s = std::max(1, (int)jsround(b0 * (1 - (double)i / hh) + .4)); if (!tryAdd(x + ((b0 - s) >> 1), y, z + ((b0 - s) >> 1), s, BM::pice)) break; y += s; }
        }
      }
      if ((qb == B_mushroom && R() < .8) || (qb == B_dark_forest && R() < .25)) {
        int x, z; rp(8, x, z);
        if (H(x, z) * C > WATER + .5) {
          const int y = topAt(x, z, 2); const int hh = 8 + (int)(R() * 10); const bool red = R() < .5;
          for (int i = 0; i < hh; i += 2) tryAdd(x, y + i, z, 2, BM::stem); const int cy = y + hh;
          if (red) blob(x + 1, cy, z + 1, 6, 2, BM::mushR, .55); else for (int dz = -7; dz <= 7; dz += 2) for (int dx = -7; dx <= 7; dx += 2) if (dx * dx + dz * dz <= 49) center(x + 1 + dx, cy, z + 1 + dz, 2, BM::mushB);
        }
      }
      if (qb == B_desert && R() < .55) {
        for (int k = 0, kn = 1 + (int)(R() * 3); k < kn; k++) { int x, z; rp(3, x, z); if (!land(x, z)) continue; const int y = topAt(x, z, 2); const int hh = 3 + (int)(R() * 4); for (int i = 0; i < hh; i++) tryAdd(x, y + i * 2, z, 2, BM::cactus); }
      }
      if ((qb == B_desert || qb == B_badlands || qb == B_savanna) && R() < .7) { for (int k = 0; k < 4; k++) { int x, z; rp(1, x, z); if (land(x, z)) tryAdd(x, H(x, z), z, 1, BM::dryG); } }
      if ((qb == B_stony_shore || qb == B_stony_peaks) && R() < .5) {
        int x, z; rp(6, x, z);
        if (land(x, z)) { const int c = 2 + (int)(R() * 4);
          for (int i = 0; i < c; i++) { const int s = 1 + (int)(R() * 4); const int px = x + toI32((R() - .5) * 8); const int pz = z + toI32((R() - .5) * 8); if (!inC(px, pz, s)) continue;
            const int ty = topAt(px, pz, s); tryAdd(px, ty, pz, s, R() < .12 ? ORE : R() < .6 ? 3 : BM::gravel); } }
      }
    }
    const int wy = (int)jsround(WATER / C) - 1;
    for (int z = z0; z < z0 + CS; z += 2) for (int x = x0; x < x0 + CS; x += 2) {
      const int b = BIOc(x, z); if (b != B_frozen_river && b != B_frozen_ocean) continue; if (H(x, z) > wy) continue;
      const double f = fbm(x * C * .05, z * C * .05, sd(85)); if (b == B_frozen_ocean && f < .36) continue; tryAdd(x, wy, z, 2, (f > .7 && b == B_frozen_ocean) ? BM::pice : BM::ice);
      if (b == B_frozen_ocean && f > .82 && R() < .08) { const int hh = 2 + (int)(R() * 8); for (int i = 1; i <= hh; i++) tryAdd(x, wy + i * 2, z, 2, BM::pice); }
    }
    const int fl[4] = {15, 16, 29, 30};
    int fn0; double fp0; if (!flOf(BIOc(x0 + 40, z0 + 40), fn0, fp0)) fn0 = 0;
    for (int n = 0; n < fn0 + (int)(R() * 12); n++) {
      const int x = x0 + (int)(R() * CS); const int z = z0 + (int)(R() * CS); if (H(x, z) * C < WATER + .5) continue;
      int fn; double fp; if (!flOf(BIOc(x, z), fn, fp)) continue;
      int m; if (R() < fp) { if (BIOc(x, z) == B_cherry_grove) m = R() < .6 ? 29 : 30; else m = fl[(int)(R() * 4)]; } else m = 18;
      tryAdd(x, H(x, z), z, 1, m);
    }
    return;
  }
  // ------------------------------------------------ the older worlds' trees, rocks, bushes and flowers
  const bool excl = genvFlatish(G) || inCityC || inPortalZone(x0 * C + 8, z0 * C + 8);
  const int QD[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
  for (auto& qd : QD) {
    const int QX = x0 + qd[0] * 40, QZ = z0 + qd[1] * 40;
    auto rp = [&](int mg, int& x, int& z) { x = QX + mg + (int)(R() * (40 - 2 * mg)); z = QZ + mg + (int)(R() * (40 - 2 * mg)); };
    const double forest = fbm((QX + 20) * C * 0.01, (QZ + 20) * C * 0.01, sd(50));
    const int cb = biomeAt((QX + 20) * C, (QZ + 20) * C);
    const double bmul = cb == B_plains ? 0.8 : cb == B_forest ? 1.8 : cb == B_jungle ? 2.4 : cb == B_savanna ? 0.35 : cb == B_snow ? 0.6 : 0;
    int nt = -1;
    if (!excl) { const double rr = R(); nt = std::max(0, (int)std::floor(((forest - 0.42) * 14 + rr * 0.9 + ((cb == B_forest || cb == B_jungle) ? 2 : 0)) * bmul)); }
    if (G >= 2 && nt >= 0) {
      struct SZt { int ts, n0, n1; double cr; int bs; };
      const SZt SZ[5] = {{1, 4, 6, 4, 2}, {1, 7, 10, 6, 3}, {2, 4, 6, 8, 4}, {3, 5, 7, 11, 5}, {4, 6, 8, 14, 5}};
      auto blob = [&](double cx, double cy, double cz, double rad, int bs, int m, double squash) {
        for (double dy = -rad; dy <= rad; dy += bs) for (double dz = -rad; dz <= rad; dz += bs) for (double dx = -rad; dx <= rad; dx += bs) {
          const double d = (dx * dx + dz * dz) / (rad * rad) + (dy * dy) / (rad * rad * squash * squash); if (d > 1 || (d > 0.6 && R() < 0.35)) continue;
          const int b = std::max(1, bs - ((d > 0.7 && R() < 0.5) ? 1 : 0)); const double px = cx + dx + (R() - 0.5); const double pz0 = cz + dz; const double pz = pz0 + (R() - 0.5);
          center(px, cy + dy, pz, b, m);
        }
      };
      const int nn = nt + (R() < 0.3 ? 1 : 0);
      for (int n = 0; n < nn; n++) {
        const double r = R(); const int k = r < 0.14 ? 0 : r < 0.38 ? 1 : r < 0.72 ? 2 : r < 0.93 ? 3 : 4; const SZt& S = SZ[k];
        int x, z; rp(k >= 3 ? (int)S.cr + 2 : std::max(6, (int)S.cr), x, z); if (!okLand(x, z) || rocky(x, z) > 0.72) continue;
        const int y0 = topAt(x, z, S.ts); if (!ch.canPlace(x, y0, z, S.ts)) continue;
        const bool pine = k > 0 && R() < 0.4; const int cnt = S.n0 + (int)(R() * (S.n1 - S.n0 + 1));
        int h = 0; for (int i = 0; i < cnt; i++) { if (!tryAdd(x, y0 + i * S.ts, z, S.ts, i == 0 ? STUMP : 5)) break; h++; }
        if (!h) continue;
        const double cx = x + S.ts / 2.0, cz = z + S.ts / 2.0; const int ty = y0 + h * S.ts;
        if (pine) {
          const int L = std::max(3, (int)jsround(S.cr * 0.9 / S.bs) + 1);
          for (int j = 0; j < L; j++) {
            const double rad = std::max(S.bs * 0.5, S.cr * (1 - (double)j / L)), y = ty - S.bs * 1.5 + j * S.bs; const int b = std::max(1, S.bs - (j > L - 3 ? 1 : 0));
            for (double dz = -rad; dz <= rad; dz += b) for (double dx = -rad; dx <= rad; dx += b) if (dx * dx + dz * dz <= rad * rad) center(cx + dx, y, cz + dz, b, 27);
          }
          center(cx, ty - S.bs * 1.5 + L * S.bs, cz, 1, 27);
        } else {
          center(cx, ty, cz, std::min(5, S.bs + 1), 6); blob(cx, ty + S.cr * 0.25, cz, S.cr, S.bs, 6, 0.75);
          if (k >= 3) for (int q = 0; q < 3; q++) { const double a = R() * 6.28; blob(cx + std::cos(a) * S.cr * 0.7, ty - S.cr * 0.1, cz + std::sin(a) * S.cr * 0.7, S.cr * 0.5, S.bs, 6, 0.7); }
        }
      }
    } else for (int n = 0; n < nt; n++) {
      int x, z; rp(8, x, z); if (!okLand(x, z) || rocky(x, z) > 0.72) continue;
      const int y0 = topAt(x, z, 2); if (!ch.canPlace(x, y0, z, 2)) continue;
      const double cx = x + 1, cz = z + 1;
      if (R() < 0.45) {
        const int k = 4 + (int)(R() * 3); for (int i = 0; i < k; i++) tryAdd(x, y0 + i * 2, z, 2, 5);
        const int ty = y0 + k * 2;
        center(cx, ty, cz, 5, 27); const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; for (auto& d : D) center(cx + d[0] * 4, ty, cz + d[1] * 4, 3, 27);
        center(cx, ty + 5, cz, 4, 27); center(cx, ty + 9, cz, 3, 27); center(cx, ty + 12, cz, 2, 27); center(cx, ty + 14, cz, 1, 27);
      } else {
        const int k = 5 + (int)(R() * 3); for (int i = 0; i < k; i++) tryAdd(x, y0 + i * 2, z, 2, 5);
        const int ty = y0 + k * 2;
        center(cx, ty, cz, 5, 6);
        const int D[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}}; for (auto& d : D) { const int yy = ty - 2 + (int)(R() * 2); center(cx + d[0] * 4.5, yy, cz + d[1] * 4.5, 4, 6); }
        center(cx, ty + 5, cz, 3, 6);
        const int Q[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}}; for (auto& d : Q) if (R() < 0.7) { const int yy = ty + (int)(R() * 3) + 1; center(cx + d[0] * 4, yy, cz + d[1] * 4, 2, 6); }
        for (int i = 0; i < 4; i++) { const double px = cx + (R() - 0.5) * 12; const int yy = ty - 3 + (int)(R() * 8); const double pz = cz + (R() - 0.5) * 12; center(px, yy, pz, 1, 6); }
      }
    }
    if (!excl && rocky(QX + 20, QZ + 20) > 0.66 && R() < 0.8) {
      int x, z; rp(6, x, z);
      if (okLand(x, z)) { const int c = 2 + (int)(R() * 4);
        for (int i = 0; i < c; i++) { const int s = 1 + (int)(R() * 4); const int px = x + toI32((R() - 0.5) * 8); const int pz = z + toI32((R() - 0.5) * 8); if (!inC(px, pz, s)) continue;
          const int y = topAt(px, pz, s); const int m = (G >= 2 && R() < 0.18) ? ORE : R() < 0.6 ? 3 : 19;
          if (tryAdd(px, y, pz, s, m) && R() < 0.35 && s > 1) { const int ax = px + (int)(R() * (s - 1)); const int az = pz + (int)(R() * (s - 1)); tryAdd(ax, y + s, az, std::max(1, s - 2), 3); } } }
    }
    if (!excl && R() < 0.45) {
      int x, z; rp(5, x, z);
      if (okLand(x, z)) { const int c = 2 + (int)(R() * 3); for (int i = 0; i < c; i++) { const int s = 2 + (int)(R() * 2); const int px = x + toI32((R() - 0.5) * 6); const int pz = z + toI32((R() - 0.5) * 6); if (!inC(px, pz, s)) continue; tryAdd(px, topAt(px, pz, s) + (i > 2 ? 2 : 0), pz, s, 6); } }
    }
    const int fl[4] = {15, 16, 29, 30};
    const bool noFl = G == G_FLAT || G == G_FLAT1 || G == G_DGE || G == G_DRAGON || inCityC || inPortalZone(x0 * C + 8, z0 * C + 8);
    const int nf = noFl ? 0 : 12 + (int)(R() * 30);
    for (int n = 0; n < nf; n++) { int x, z; rp(0, x, z); if (H(x, z) * C < WATER + 0.5 || rocky(x, z) > 0.72) continue; tryAdd(x, H(x, z), z, 1, n % 4 == 0 ? fl[(int)(R() * 4)] : 18); }
    if (c_.seaV && B2) {   // sea plants on the floor under the water (in the band): sea grass in meadows, moss, corals in warm seas (their own random, the rest stays the same)
      Mulberry R2((int32_t)((uint32_t)imul(x0 + 31, 7919) ^ (uint32_t)imul(z0 + 17, 6271) ^ (uint32_t)c_.seed ^ 0x5ea5u));
      for (int n = 0; n < 160; n++) { const int x = x0 + (int)(R2() * CS), z = z0 + (int)(R2() * CS); const int hy = H(x, z); if (hy <= 0 || hy * C > WATER - .7) continue;
        const int b = BIOc(x, z); const double meadow = fbm(x * C * .04, z * C * .04, sd(525)); if (meadow < .45 && R2() < .7) continue;
        const int m = b == B_warm_ocean && R2() < .25 ? 347 + (int)(R2() * 5) : R2() < .12 ? BM::moss : 18; tryAdd(x, hy, z, 1, m); } }
  }
}

}  // namespace blocki
