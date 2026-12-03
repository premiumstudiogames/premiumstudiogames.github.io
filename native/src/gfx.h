#pragma once
// gfx: 3D from game scripts (see gfx.cpp)
#include "renderer.h"
#include <quickjs.h>
namespace pge {
// a draw record: 32 floats — mesh, texture (canvas id, 0 none), flags, colour r g b, opacity, emissive r g b, roughness, metalness,
// alpha cutoff (-1 none), texture repeat u v, instance list + 1 (0 none), then the 4x4 matrix (column-major)
const int GFX_STRIDE = 32;
enum GfxFlags { GFX_UNLIT = 1, GFX_VCOLOR = 2, GFX_BLEND = 4, GFX_NOSHADOW = 8, GFX_ADDITIVE = 16, GFX_NEAREST = 32, GFX_REPEAT = 64, GFX_ONTOP = 128, GFX_NODEPTH = 256 };
void gfxBind(JSContext* c, JSValue natives);
void gfxAppend(Frame& f);   // this frame's draws and lights from the scripts
void gfxClear();            // a new game
}
