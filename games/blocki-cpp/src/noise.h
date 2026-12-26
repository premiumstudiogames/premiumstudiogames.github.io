#pragma once
// BLOCK I (C++): the original game's random and noise functions, ported exactly (same numbers for the same seed),
// so the same world comes out as in the original. JavaScript's Math.imul / >>> are 32-bit integer maths: done with uint32_t.
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <vector>
#include <utility>

namespace blocki {

inline int32_t imul(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }

// mulberry32: the original's seeded random (returns a fresh generator, like mulberry(a) in JS)
struct Mulberry {
  int32_t a;
  explicit Mulberry(int32_t s) : a(s) {}
  double operator()() {
    a = (int32_t)((uint32_t)a + 0x6D2B79F5u);
    int32_t t = imul(a ^ (int32_t)((uint32_t)a >> 15), 1 | a);
    t = (int32_t)((uint32_t)(t + imul(t ^ (int32_t)((uint32_t)t >> 7), 61 | t)) ^ (uint32_t)t);
    return (double)((uint32_t)(t ^ (int32_t)((uint32_t)t >> 14))) / 4294967296.0;
  }
};

// JS: |0 of a double (ToInt32)
inline int32_t toI32(double v) {
  if (!std::isfinite(v)) return 0;
  double t = std::trunc(v); double m = std::fmod(t, 4294967296.0); if (m < 0) m += 4294967296.0;
  return (int32_t)(uint32_t)m;
}

inline double h2(int32_t x, int32_t y, int32_t s) {
  int32_t h = (int32_t)((uint32_t)imul(x, 374761393) + (uint32_t)imul(y, 668265263) + (uint32_t)imul(s, 982451653));
  h = imul(h ^ (int32_t)((uint32_t)h >> 13), 1274126177); h ^= (int32_t)((uint32_t)h >> 16);
  return (double)(uint32_t)h / 4294967296.0;
}
inline double vn(double x, double y, int32_t s) {
  double xi = std::floor(x), yi = std::floor(y), xf = x - xi, yf = y - yi, u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf);
  int32_t X = toI32(xi), Y = toI32(yi);
  double a = h2(X, Y, s), b = h2(X + 1, Y, s), c = h2(X, Y + 1, s), d = h2(X + 1, Y + 1, s);
  return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
inline double fbm(double x, double y, int32_t s) { return vn(x, y, s) * 0.6 + vn(x * 2.1, y * 2.1, s + 7) * 0.28 + vn(x * 4.3, y * 4.3, s + 13) * 0.12; }
inline double smooth(double a, double b, double x) { double t = std::min(1.0, std::max(0.0, (x - a) / (b - a))); return t * t * (3 - 2 * t); }
inline double hashf(double x, double y, double z) {
  int32_t h = imul(toI32(x), 73856093) ^ imul(toI32(y), 19349663) ^ imul(toI32(z), 83492791);
  h = imul(h ^ (int32_t)((uint32_t)h >> 13), 1274126177); h ^= (int32_t)((uint32_t)h >> 16);
  return (double)(uint32_t)h / 4294967296.0;
}
inline double h3(int32_t x, int32_t y, int32_t z, int32_t s) {
  int32_t h = (int32_t)((uint32_t)imul(x, 374761393) + (uint32_t)imul(y, 668265263) + (uint32_t)imul(z, 1440662683) + (uint32_t)imul(s, 982451653));
  h = imul(h ^ (int32_t)((uint32_t)h >> 13), 1274126177); h ^= (int32_t)((uint32_t)h >> 16);
  return (double)(uint32_t)h / 4294967296.0;
}
inline double vn3(double x, double y, double z, int32_t s) {
  double xi = std::floor(x), yi = std::floor(y), zi = std::floor(z), xf = x - xi, yf = y - yi, zf = z - zi, u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf), w = zf * zf * (3 - 2 * zf);
  int32_t X = toI32(xi), Y = toI32(yi), Z = toI32(zi); auto L = [](double a, double b, double t) { return a + (b - a) * t; };
  return L(L(L(h3(X, Y, Z, s), h3(X + 1, Y, Z, s), u), L(h3(X, Y + 1, Z, s), h3(X + 1, Y + 1, Z, s), u), v),
           L(L(h3(X, Y, Z + 1, s), h3(X + 1, Y, Z + 1, s), u), L(h3(X, Y + 1, Z + 1, s), h3(X + 1, Y + 1, Z + 1, s), u), v), w);
}
inline double nz(double x, double z, double f, int32_t s) { double v = (fbm(x * f, z * f, s) - .5) * 3.1; return v < -1 ? -1 : v > 1 ? 1 : v; }
inline double spl(double x, const std::vector<std::pair<double, double>>& P) {
  if (x <= P[0].first) return P[0].second;
  for (size_t i = 1; i < P.size(); i++) if (x <= P[i].first) { auto a = P[i - 1], b = P[i]; double t = (x - a.first) / (b.first - a.first), u = t * t * (3 - 2 * t); return a.second + (b.second - a.second) * u; }
  return P.back().second;
}

}  // namespace blocki
