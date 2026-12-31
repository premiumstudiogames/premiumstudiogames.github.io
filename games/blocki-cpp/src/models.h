#pragma once
// BLOCK I (C++): blocks drawn with their own model like the original (crafting table, furnace, oven, chests). See models.cpp.
#include "chunks.h"

namespace blocki {
bool hasModel(int m);
int modelSize(int m, int* sy = nullptr);   // its size when placed, in 20 cm cells (and its height)
void buildModel(CpuPart& out, const Block& b, float lidA = 0);   // lidA: a chest's lid, 0 shut .. 1 open
void buildModelAt(CpuPart& out, int m, const glm::mat4& M, float size, float lidA = 0);   // at M (its bottom centre), size metres a block (a built vehicle's parts)
}
