#pragma once
// BLOCK I (C++): blocks drawn with their own model like the original (crafting table, furnace, oven, chests). See models.cpp.
#include "chunks.h"

namespace blocki {
bool hasModel(int m);
int modelSize(int m, int* sy = nullptr);
bool hasRotor(int m);   // a part that turns (wind turbine, water wheel, propeller)
void buildModelAtPose(CpuPart& out, int m, const glm::mat4& M, float e, float pose);
void buildLiftAt(CpuPart& out, const glm::mat4& M, float height, float u);   // the lift at its corner-centred M (1 m wide): its deck at height metres, unfolded u (0 .. 1)   // a model in a pose: the suspension spring compressed by pose metres, the steering hinge turned by pose radians
void buildModelPart(CpuPart& out, const Block& b, int part, float angle);   // part 1: without the turning part · 2: only it, turned by angle   // its size when placed, in 20 cm cells (and its height)
void buildModel(CpuPart& out, const Block& b, float lidA = 0);   // lidA: a chest's lid, 0 shut .. 1 open
void buildModelAt(CpuPart& out, int m, const glm::mat4& M, float size, float lidA = 0);   // at M (its bottom centre), size metres a block (a built vehicle's parts)
}
