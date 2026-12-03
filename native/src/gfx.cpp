// gfx: meshes, textures (canvases) and draws from game scripts, for games that build their own 3D (a three.js scene
// brought over runs through it: see the game's three bridge). A script makes meshes once (positions, normals, uvs, vertex
// colours, indices; or line segments), then each frame hands the list of what to draw: mesh, texture, material, matrix.
// Point lights too. The list stays until the next one (the game draws every frame).
#include "gfx.h"
#include "canvas2d.h"
#include "gl.h"
#include "log.h"
#include <unordered_map>
#include <cstring>
#include <cmath>

namespace pge {
struct GMesh { GpuMesh g; std::vector<float> pos; };
struct GfxStore {
  std::unordered_map<int, GMesh> meshes; int next = 1;
  std::vector<float> list; std::vector<float> lights;
  std::vector<std::shared_ptr<std::vector<glm::mat4>>> inst;   // instanced draws: their matrices this frame
};
static GfxStore& G() { static GfxStore s; return s; }

static void freeMesh(GMesh& m) { if (m.g.vao && glDeleteVertexArrays) { glDeleteBuffers(1, &m.g.vbo); if (m.g.ebo) glDeleteBuffers(1, &m.g.ebo); glDeleteVertexArrays(1, &m.g.vao); } m.g = GpuMesh(); }
void gfxClear() { for (auto& [id, m] : G().meshes) freeMesh(m); G().meshes.clear(); G().list.clear(); G().lights.clear(); G().inst.clear(); }

// 36 bytes a vertex: position, normal, uv, colour (bytes) — the lit shader's attributes 0-3
struct GV { float p[3], n[3], uv[2]; uint8_t c[4]; };
static bool build(GMesh& m, const float* pos, size_t nv, const float* nor, const float* uv, const float* col, int colN, const uint32_t* idx, size_t ni, bool lines) {
  if (!glGenBuffers || nv == 0) return false;
  std::vector<GV> v(nv); glm::vec3 mn(1e30f), mx(-1e30f);
  for (size_t i = 0; i < nv; i++) { GV& q = v[i]; for (int k = 0; k < 3; k++) { q.p[k] = pos[i * 3 + k]; q.n[k] = nor ? nor[i * 3 + k] : (k == 1 ? 1.f : 0.f); }
    q.uv[0] = uv ? uv[i * 2] : 0; q.uv[1] = uv ? 1.f - uv[i * 2 + 1] : 0;   // three.js: v up; the lit shader: v down
    for (int k = 0; k < 4; k++) { float x = col && k < colN ? col[i * colN + k] : 1.f; q.c[k] = (uint8_t)std::lround(std::fmin(1.f, std::fmax(0.f, x)) * 255); }
    glm::vec3 P(q.p[0], q.p[1], q.p[2]); mn = glm::min(mn, P); mx = glm::max(mx, P); }
  std::vector<uint32_t> I; if (idx) I.assign(idx, idx + ni); else { I.resize(nv); for (size_t i = 0; i < nv; i++) I[i] = (uint32_t)i; }
  if (!m.g.vao) { glGenVertexArrays(1, &m.g.vao); glGenBuffers(1, &m.g.vbo); glGenBuffers(1, &m.g.ebo); }
  glBindVertexArray(m.g.vao); glBindBuffer(GL_ARRAY_BUFFER, m.g.vbo); glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(GV), v.data(), GL_DYNAMIC_DRAW);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GV), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GV), (void*)12);
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(GV), (void*)24);
  glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GV), (void*)32);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.g.ebo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, I.size() * 4, I.data(), GL_DYNAMIC_DRAW); glBindVertexArray(0);
  m.g.count = (int)I.size(); m.g.lines = lines; m.g.bmin = mn; m.g.bmax = mx; m.g.lodCount[0] = m.g.lodCount[1] = 0; return true;
}

static float Fv(JSContext* c, JSValueConst v) { double r = 0; JS_ToFloat64(c, &r, v); return (float)r; }
static int Iv(JSContext* c, JSValueConst v) { int32_t r = 0; JS_ToInt32(c, &r, v); return r; }
// a typed array's numbers: Float32Array as floats; Uint16/Uint32/Int arrays as indices
static const uint8_t* typed(JSContext* c, JSValueConst v, size_t* count, size_t* bpe) {
  if (JS_IsUndefined(v) || JS_IsNull(v)) { *count = 0; return nullptr; }
  size_t off = 0, len = 0, b = 0; JSValue buf = JS_GetTypedArrayBuffer(c, v, &off, &len, &b); if (JS_IsException(buf)) { JS_FreeValue(c, JS_GetException(c)); *count = 0; return nullptr; }
  size_t sz = 0; uint8_t* p = JS_GetArrayBuffer(c, &sz, buf); JS_FreeValue(c, buf); if (!p || !b) { *count = 0; return nullptr; } *count = len / b; *bpe = b; return p + off;
}
#define DEF(name, argc, ...) JS_SetPropertyStr(c, n, name, JS_NewCFunction(c, +[](JSContext* c, JSValueConst, int argn, JSValueConst* a) -> JSValue { (void)a; (void)argn; __VA_ARGS__ }, name, argc))

void gfxBind(JSContext* c, JSValue n) {
  // gxMesh(id or 0, positions, normals, uvs, colors, colorItemSize, indices, lines) -> id (0: not made)
  DEF("gxMesh", 8, { int id = Iv(c, a[0]); size_t np, bp, nn, bn, nu, bu, nc, bc, ni, bi;
    const float* pos = (const float*)typed(c, a[1], &np, &bp); if (!pos || bp != 4 || np < 3) return JS_NewInt32(c, 0);
    const float* nor = (const float*)typed(c, a[2], &nn, &bn); const float* uv = (const float*)typed(c, a[3], &nu, &bu); const float* col = (const float*)typed(c, a[4], &nc, &bc);
    int colN = std::max(3, Iv(c, a[5])); const uint8_t* ip = typed(c, a[6], &ni, &bi); size_t nv = np / 3;
    if (nor && (bn != 4 || nn < nv * 3)) nor = nullptr; if (uv && (bu != 4 || nu < nv * 2)) uv = nullptr; if (col && (bc != 4 || nc < nv * colN)) col = nullptr;
    std::vector<uint32_t> idx; if (ip) { idx.resize(ni); for (size_t i = 0; i < ni; i++) { uint32_t x = bi == 2 ? ((const uint16_t*)ip)[i] : bi == 4 ? ((const uint32_t*)ip)[i] : ip[i]; if (x >= nv) x = 0; idx[i] = x; } }
    GfxStore& S = G(); if (!id || !S.meshes.count(id)) id = S.next++;
    GMesh& m = S.meshes[id]; if (!build(m, pos, nv, nor, uv, col, colN, ip ? idx.data() : nullptr, idx.size(), JS_ToBool(c, a[7]))) { S.meshes.erase(id); return JS_NewInt32(c, 0); }
    return JS_NewInt32(c, id); });
  DEF("gxFree", 1, { auto it = G().meshes.find(Iv(c, a[0])); if (it != G().meshes.end()) { freeMesh(it->second); G().meshes.erase(it); } return JS_UNDEFINED; });
  // the draws of this frame: GFX_STRIDE floats each (see gfx.h)
  DEF("gxDraw", 1, { size_t nf, b; const float* p = (const float*)typed(c, a[0], &nf, &b); GfxStore& S = G(); S.list.clear(); if (p && b == 4) S.list.assign(p, p + nf); return JS_UNDEFINED; });
  // instanced draws: their matrices (16 floats each), as a draw's instance list; returns its index for the draw record
  DEF("gxInst", 1, { size_t nf, b; const float* p = (const float*)typed(c, a[0], &nf, &b); auto v = std::make_shared<std::vector<glm::mat4>>();
    if (p && b == 4) { v->resize(nf / 16); std::memcpy(v->data(), p, v->size() * 64); } G().inst.push_back(v); return JS_NewInt32(c, (int)G().inst.size() - 1); });
  DEF("gxInstClear", 0, G().inst.clear(); return JS_UNDEFINED;);
  // point lights: x y z  r g b  intensity range (8 floats each)
  DEF("gxLights", 1, { size_t nf, b; const float* p = (const float*)typed(c, a[0], &nf, &b); G().lights.clear(); if (p && b == 4) G().lights.assign(p, p + nf); return JS_UNDEFINED; });
  DEF("gxCount", 0, return JS_NewInt32(c, (int)G().meshes.size()););
}

void gfxAppend(Frame& f) {
  GfxStore& S = G(); const float* r = S.list.data(); size_t n = S.list.size() / GFX_STRIDE;
  for (size_t i = 0; i < n; i++, r += GFX_STRIDE) {
    auto it = S.meshes.find((int)r[0]); if (it == S.meshes.end()) continue; const GpuMesh* gm = &it->second.g; int flags = (int)r[2];
    glm::mat4 M; std::memcpy(&M[0][0], r + 16, 64);
    if (gm->lines) { LineItem l; l.mesh = gm; l.model = M; l.color = glm::vec4(r[3], r[4], r[5], r[6]); l.onTop = (flags & GFX_ONTOP) != 0; f.lines.push_back(l); continue; }
    DrawItem d; d.mesh = gm; d.model = M; d.color = glm::vec3(r[3], r[4], r[5]); d.opacity = r[6]; d.emissive = glm::vec3(r[7], r[8], r[9]); d.rough = r[10]; d.metal = r[11]; d.cutoff = r[12];
    int tex = (int)r[1]; if (tex > 0) { canvasTextureMode(tex, (flags & GFX_NEAREST) != 0, (flags & GFX_REPEAT) != 0); d.tex[0] = canvasTexture(tex); d.tiling = glm::vec2(r[13] > 0 ? r[13] : 1, r[14] > 0 ? r[14] : 1); }
    d.unlit = (flags & GFX_UNLIT) != 0; d.vcolor = (flags & GFX_VCOLOR) != 0; d.blend = (flags & (GFX_BLEND | GFX_ADDITIVE)) != 0; d.additive = (flags & GFX_ADDITIVE) != 0;
    d.castShadow = !(flags & GFX_NOSHADOW); d.noDepthTest = (flags & GFX_NODEPTH) != 0; d.id = 0;
    int inst = (int)r[15]; if (inst > 0 && inst - 1 < (int)S.inst.size()) { auto& v = S.inst[inst - 1]; if (v->empty()) continue; d.inst = v.get(); f.keepInst.push_back(v);
      glm::vec3 mn(1e30f), mx(-1e30f); float rad = glm::length(gm->bmax - gm->bmin) * 0.5f; for (auto& m : *v) { glm::vec3 p = glm::vec3(M * m[3]); float s = rad * std::max(glm::length(glm::vec3(m[0])), glm::length(glm::vec3(m[1])));
        mn = glm::min(mn, p - glm::vec3(s)); mx = glm::max(mx, p + glm::vec3(s)); } d.instMin = mn; d.instMax = mx; }
    f.draws.push_back(d); }
  const float* l = S.lights.data(); for (size_t i = 0; i + 8 <= S.lights.size(); i += 8) { LightItem L; L.type = 1; L.pos = {l[i], l[i + 1], l[i + 2]}; L.color = {l[i + 3], l[i + 4], l[i + 5]}; L.intensity = l[i + 6]; L.range = l[i + 7]; f.lights.push_back(L); }
}
}
