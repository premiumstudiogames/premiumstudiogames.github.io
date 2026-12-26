#include "gl.h"
#include <SDL.h>
#include <cstdio>
#define PGE_GL_DEF(T, n) T pge_##n = nullptr;
PGE_GL_FUNCS(PGE_GL_DEF)
PGE_GL_OPT(PGE_GL_DEF)
static bool g_gl44 = false;
bool pgeHasGL44() { return g_gl44; }
bool pgeLoadGL() {
  bool ok = true;
#define PGE_GL_LOAD(T, n) pge_##n = (T)SDL_GL_GetProcAddress(#n); if (!pge_##n) { std::fprintf(stderr, "missing GL function %s\n", #n); ok = false; }
  PGE_GL_FUNCS(PGE_GL_LOAD)
  // the newer ones: only when the context really is 4.4+ (a pointer alone can be there on an older context)
  { int mj = 0, mn = 0; if (pge_glGetIntegerv) { pge_glGetIntegerv(GL_MAJOR_VERSION, &mj); pge_glGetIntegerv(GL_MINOR_VERSION, &mn); }
    bool ver = mj > 4 || (mj == 4 && mn >= 4); bool all = ver;
#define PGE_GL_LOAD2(T, n) pge_##n = ver ? (T)SDL_GL_GetProcAddress(#n) : nullptr; if (!pge_##n) all = false;
    PGE_GL_OPT(PGE_GL_LOAD2)
#undef PGE_GL_LOAD2
    g_gl44 = all; }
  return ok;
}
