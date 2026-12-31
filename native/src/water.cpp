// Water Body actors: the surface (Gerstner waves on a grid, shallow to deep colour, foam on the crests); the game floats bodies on it,
// lets the player swim in it and tints the view under it (game.cpp / gameplay.cpp)
#include "water.h"
#include "gl.h"
#include <map>
#include <cmath>
#include <cstring>
#include <vector>
namespace pge {
double& waterClock() { static double t = 0; return t; }

struct Wave { glm::vec2 d; float k, a, w, q; };
// four waves around the main direction: longer and higher first, shorter and smaller across it
static int waves(const WaterProps& p, Wave* out) {
  const float base = glm::radians(p.direction), L0 = std::max(0.5f, p.waveLength), A0 = std::max(0.f, p.waveHeight) * 0.5f;
  const float angle[4] = {0, 0.55f, -0.75f, 1.6f}, len[4] = {1, 0.62f, 0.41f, 0.27f}, amp[4] = {1, 0.55f, 0.32f, 0.18f};
  for (int i = 0; i < 4; i++) { Wave& w = out[i]; float a = base + angle[i]; w.d = {std::cos(a), std::sin(a)}; float L = L0 * len[i]; w.k = 6.2831853f / L; w.a = A0 * amp[i];
    w.w = std::sqrt(9.81f * w.k) * std::max(0.f, p.waveSpeed); w.q = w.a > 0 ? glm::clamp(p.choppy, 0.f, 1.f) / (w.k * w.a * 4) : 0; }
  return 4;
}
float waterWaveHeight(const WaterProps& p, glm::vec2 x, double t, float* crest) {
  Wave W[4]; int n = waves(p, W); float h = 0, c = 0;
  for (int i = 0; i < n; i++) { float ph = W[i].k * glm::dot(W[i].d, x) - W[i].w * (float)t; h += W[i].a * std::sin(ph); c += W[i].a * W[i].k * W[i].q * std::sin(ph); }
  if (crest) *crest = glm::clamp(c * 2.2f, 0.f, 1.f);
  return h;
}

struct WV { float p[3], n[3], uv[2]; uint8_t col[4]; uint16_t j[4]; float w[4]; };   // the models' vertex layout
static_assert(sizeof(WV) == 60, "same layout as models");
struct WGpu { GpuMesh g; int nx = 0, nz = 0; size_t verts = 0; };
static std::map<std::string, WGpu> g_water;
static float toLin(float c) { return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); }

const GpuMesh& waterGpu(const Actor& a, double t) {
  WGpu& e = g_water[a.id]; const WaterProps& p = a.water;
  const float sx = std::max(0.2f, std::abs(a.s.x)), sz = std::max(0.2f, std::abs(a.s.z));
  // about 0.4 m a cell near, never more than 160 x 160 (big oceans get bigger cells)
  int nx = glm::clamp((int)std::ceil(sx / 0.4f), 8, 160), nz = glm::clamp((int)std::ceil(sz / 0.4f), 8, 160);
  Wave W[4]; int nw = waves(p, W);
  std::vector<WV> v((size_t)(nx + 1) * (nz + 1));
  const glm::vec3 sh(toLin(p.shallow.r), toLin(p.shallow.g), toLin(p.shallow.b)), dp(toLin(p.deep.r), toLin(p.deep.g), toLin(p.deep.b));
  for (int z = 0; z <= nz; z++) for (int x = 0; x <= nx; x++) {
    glm::vec2 q((x / (float)nx - 0.5f) * sx, (z / (float)nz - 0.5f) * sz); glm::vec3 pos(q.x, 0, q.y), T(1, 0, 0), B(0, 0, 1); float crest = 0;
    // the edges stay where the box is (no gaps at the shore)
    float edge = glm::clamp(std::min(std::min(x, nx - x) / 2.f, std::min(z, nz - z) / 2.f), 0.f, 1.f);
    for (int i = 0; i < nw; i++) { const Wave& w = W[i]; float ph = w.k * glm::dot(w.d, q) - w.w * (float)t, s = std::sin(ph), c = std::cos(ph), qa = w.q * w.a * edge;
      pos.x += qa * w.d.x * c; pos.z += qa * w.d.y * c; pos.y += w.a * s * edge;
      float wa = w.k * w.a * edge; T += glm::vec3(-w.q * w.d.x * w.d.x * wa * s, w.d.x * wa * c, -w.q * w.d.x * w.d.y * wa * s);
      B += glm::vec3(-w.q * w.d.x * w.d.y * wa * s, w.d.y * wa * c, -w.q * w.d.y * w.d.y * wa * s); crest += w.a * w.k * w.q * s; }
    glm::vec3 n = glm::normalize(glm::cross(B, T)); if (n.y < 0) n = -n;
    WV& o = v[(size_t)z * (nx + 1) + x]; std::memset(&o, 0, sizeof o);
    o.p[0] = pos.x; o.p[1] = pos.y; o.p[2] = pos.z; o.n[0] = n.x; o.n[1] = n.y; o.n[2] = n.z; o.uv[0] = q.x / 4; o.uv[1] = q.y / 4; o.w[0] = 1;
    // deeper colour in the troughs, shallow on the slopes, foam on the crests
    float hk = glm::clamp(pos.y / std::max(0.05f, p.waveHeight) + 0.5f, 0.f, 1.f), foam = glm::clamp((crest * 2.2f - 0.55f) * 2.f, 0.f, 1.f) * p.foam;
    glm::vec3 col = glm::mix(dp, sh, 0.35f + 0.65f * hk); col = glm::mix(col, glm::vec3(0.9f), foam);
    float al = glm::clamp(p.opacity + foam * 0.4f, 0.f, 1.f);
    o.col[0] = (uint8_t)std::lround(glm::clamp(col.r, 0.f, 1.f) * 255); o.col[1] = (uint8_t)std::lround(glm::clamp(col.g, 0.f, 1.f) * 255); o.col[2] = (uint8_t)std::lround(glm::clamp(col.b, 0.f, 1.f) * 255); o.col[3] = (uint8_t)std::lround(al * 255); }
  e.g.bmin = glm::vec3(-sx * 0.5f - 1, -p.waveHeight - 0.5f, -sz * 0.5f - 1); e.g.bmax = glm::vec3(sx * 0.5f + 1, p.waveHeight + 0.5f, sz * 0.5f + 1);
  if (!glGenBuffers) return e.g;
  bool remake = e.nx != nx || e.nz != nz;
  if (!e.g.vao) { glGenVertexArrays(1, &e.g.vao); glGenBuffers(1, &e.g.vbo); glGenBuffers(1, &e.g.ebo); glBindVertexArray(e.g.vao); glBindBuffer(GL_ARRAY_BUFFER, e.g.vbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(WV), (void*)0); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(WV), (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(WV), (void*)24); glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(WV), (void*)32);
    glEnableVertexAttribArray(4); glVertexAttribIPointer(4, 4, GL_UNSIGNED_SHORT, sizeof(WV), (void*)36); glEnableVertexAttribArray(5); glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(WV), (void*)44);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e.g.ebo); glBindVertexArray(0); remake = true; }
  glBindVertexArray(e.g.vao); glBindBuffer(GL_ARRAY_BUFFER, e.g.vbo);
  if (remake || e.verts != v.size()) { glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(WV), v.data(), GL_STREAM_DRAW); e.verts = v.size(); } else glBufferSubData(GL_ARRAY_BUFFER, 0, v.size() * sizeof(WV), v.data());
  if (remake) { std::vector<uint32_t> idx; idx.reserve((size_t)nx * nz * 6);
    for (int z = 0; z < nz; z++) for (int x = 0; x < nx; x++) { uint32_t a0 = z * (nx + 1) + x, b = a0 + 1, d = a0 + nx + 1, f = d + 1; idx.insert(idx.end(), {a0, d, b, b, d, f}); }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, e.g.ebo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW); e.g.count = (int)idx.size(); e.nx = nx; e.nz = nz; }
  glBindVertexArray(0);
  return e.g;
}
void releaseWater() { for (auto& [k, e] : g_water) destroy(e.g); g_water.clear(); }
}

// ---------------------------------------------------------------- in the game: under the water, floating, swimming
#include "game.h"
namespace pge {
bool Game::waterAt(const glm::vec3& p, bool swimOnly, float* surface, const Obj** which) const {
  for (const Obj* o : waters_) { if (!o->alive || (swimOnly && !o->a.water.swim)) continue;
    glm::mat4 W = world(*o); glm::vec3 l = glm::vec3(glm::inverse(W) * glm::vec4(p, 1)); if (std::abs(l.x) > 0.5f || std::abs(l.z) > 0.5f || l.y < -0.5f) continue;
    glm::vec3 s = glm::abs(o->s); float h = waterWaveHeight(o->a.water, {l.x * s.x, l.z * s.z}, time_);
    float top = glm::vec3(W * glm::vec4(l.x, 0.5f, l.z, 1)).y + h;
    if (p.y > top) continue;
    if (surface) *surface = top; if (which) *which = o; return true; }
  return false;
}
// bodies with Simulate Physics float: pushed up at their corners by how deep each is (they tilt and bob on the waves), slowed by the water, carried by its current
void Game::waterFrame(float dt) {
  if (waters_.empty() || !phys_ || dt <= 0) return;
  for (auto& op : objs_) { Obj& o = *op; if (!o.alive || o.body == NO_BODY || o.motion != Motion::Dynamic) continue;
    glm::mat4 W = world(o); const MeshData& md = meshShape(o.a.mesh); glm::vec3 mn = md.bmin, mx = md.bmax;
    glm::vec3 c = glm::vec3(W * glm::vec4((mn + mx) * 0.5f, 1)); float surf; const Obj* wo = nullptr;
    // only near water: the box's centre within its size of a surface
    float rad = glm::length(glm::vec3(W * glm::vec4(mx - mn, 0))) * 0.5f;
    if (!waterAt(c - glm::vec3(0, rad, 0), false, &surf, &wo) || !wo) continue;
    float mass = std::max(0.01f, phys_->mass(o.body)), g = std::abs(gravity_) > 0.1f ? std::abs(gravity_) : 9.81f, kB = std::max(0.f, wo->a.water.buoyancy);
    glm::vec3 ext = glm::vec3(glm::length(glm::vec3(W[0])), glm::length(glm::vec3(W[1])), glm::length(glm::vec3(W[2]))) * (mx - mn); float vol = std::max(1e-4f, ext.x * ext.y * ext.z);
    if (o.a.mesh == "Sphere") vol *= 0.5236f; else if (o.a.mesh == "Cylinder" || o.a.mesh == "Capsule") vol *= 0.785f; else if (o.a.mesh == "Cone") vol *= 0.26f;
    float sub = 0; const float hgt = std::max(0.05f, glm::length(glm::vec3(W * glm::vec4(0, mx.y - mn.y, 0, 0))));
    for (int i = 0; i < 8; i++) { glm::vec3 lc((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z); lc = glm::mix((mn + mx) * 0.5f, lc, 0.85f);
      glm::vec3 pw = glm::vec3(W * glm::vec4(lc, 1)); float s2; if (!waterAt(pw, false, &s2)) continue;
      float depth = glm::clamp((s2 - pw.y) / hgt, 0.f, 1.f); sub += depth / 8;
      phys_->addImpulseAt(o.body, glm::vec3(0, std::min(1000.f * vol, mass * 25.f) * g * kB * depth / 8 * dt, 0), pw); }   // Archimedes: the water it pushes away (1000 kg a m3); lighter than that floats
    if (sub <= 0) continue;
    glm::vec3 v = phys_->velocity(o.body), w = phys_->angularVelocity(o.body);
    float drag = std::min(1.f, dt * (1.2f + 1.8f * sub)); v -= v * drag * glm::vec3(1, 1.4f, 1); w -= w * std::min(1.f, dt * 1.6f * sub);
    if (wo->a.water.current != 0) { float a = glm::radians(wo->a.water.direction); v += glm::vec3(std::cos(a), 0, std::sin(a)) * wo->a.water.current * sub * dt; }
    phys_->setVelocity(o.body, v); phys_->setAngularVelocity(o.body, w); }
}
}
