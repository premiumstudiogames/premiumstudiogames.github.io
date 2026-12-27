#pragma once
// BLOCK I (C++): turning blocks into triangles, ported from the original (buildGeoArrays, shapeTris, buildCoarseArrays).
// The arrays come out the same as the original's (tests/mesh_test.cpp), then go to the engine's renderer.
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace blocki {
class World;

struct MeshBlock { int x, y, z, s, sy, m, k, sh, r; };

struct GeoArrays {
  std::vector<double> pos;   // world metres (double: worlds millions of km wide keep every block exact)
  std::vector<float> nor, col, bu, tl, ao, dk;
  std::vector<uint32_t> ind;
  std::array<std::array<int, 2>, 7> ranges{};  // index start / count per face direction (+X -X +Y -Y +Z -Z, shapes)
  int vc = 0;
};

// get(x,y,z): -1 = solid cell, 0 = open (the worker's mesh job)
GeoArrays buildGeoArrays(const std::vector<MeshBlock>& list, const std::function<int(int, int, int)>& get, World& w);
// the coarse 1 m cells above/below the band; S(X,Y,Z) = solid 0/1, gc = cells, top = ground heights. U = above the band, L = underground
struct CoarseOut { bool hasU = false, hasL = false; GeoArrays U, L; };
CoarseOut buildCoarseArrays(const std::function<int(int, int, int)>& S, World& w, int x0, int z0, const std::vector<uint16_t>& gc, const std::vector<float>& top);
const std::vector<std::array<std::array<double, 3>, 3>>& shapeTris(int sh);
double jshypot3(double a, double b, double c);
}  // namespace blocki
