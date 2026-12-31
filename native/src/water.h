#pragma once
// Water Body actors (water.cpp): the surface's waves (a sum of Gerstner waves), its mesh, how high the water is at a place
#include <string>
#include <glm/glm.hpp>
#include "project.h"
#include "mesh.h"
namespace pge {
double& waterClock();   // the time the waves are at (the game's time while playing, the editor's otherwise)
// a Water Body's surface at a place in its own space (x, z from its centre, metres): the height above its top, and how much a crest it is (foam 0..1)
float waterWaveHeight(const WaterProps& w, glm::vec2 local, double t, float* crest = nullptr);
// the surface's mesh for an actor (a grid over its top, waves on it), made again each frame it is drawn
const GpuMesh& waterGpu(const Actor& a, double t);
void releaseWater();
}
