// BLOCK I (C++): chunk streaming. Same jobs as the original's workers: 'gen' (world.cpp), 'mesh' and 'cmesh' (mesher.cpp),
// with the same inputs (the chunk's cells plus a border from its neighbours), then the engine draws the result.
#include "chunks.h"
#include <chrono>
#include "vkr.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "gl.h"
#include "mats_data.h"
#include "renderer.h"

namespace blocki {

static const int WL = (int)jsround(WATER / C);
static constexpr int MW = CS + 6, MW2 = CBW + 2;   // the mesh jobs' padded grids   // water cells live below this layer (sea level)

bool g_vulkan = false;
glm::dvec3 g_anchor(0);
void drawPart(pge::Frame& f, const GpuPart& gp, bool visible, bool water) {
  if (!gp.vao || !gp.count) return; pge::VoxelDraw v; v.vao = gp.vao; v.count = gp.count; v.offset = glm::vec3(gp.at - g_anchor); v.mn = gp.mn + v.offset; v.mx = gp.mx + v.offset; v.visible = visible;
  (water ? f.voxelWater : f.voxels).push_back(v); }
void GpuPart::free() { if (g_vulkan) { if (vao) pge::vkr::meshFree(vao); vao = vbo = ibo = 0; count = 0; return; } if (vao) glDeleteVertexArrays(1, &vao); if (vbo) glDeleteBuffers(1, &vbo); if (ibo) glDeleteBuffers(1, &ibo); vao = vbo = ibo = 0; count = 0; }

void uploadPart(GpuPart& gp, const CpuPart& cp0, bool dynamic, glm::dvec3 at) {
  gp.at = at;
  if (cp0.i.empty()) { gp.free(); return; }
  // corners on a 1/1024 m grid: neighbouring faces (and chunks) meet exactly, so no hairline cracks show the faces below
  CpuPart cp = cp0; for (VVert& v : cp.v) { v.x = std::round(v.x * 1024.f) / 1024.f; v.y = std::round(v.y * 1024.f) / 1024.f; v.z = std::round(v.z * 1024.f) / 1024.f; }
  if (g_vulkan) { gp.vao = pge::vkr::meshUpload(gp.vao, cp.v.data(), cp.v.size(), cp.i.data(), cp.i.size(), dynamic); gp.count = (int)cp.i.size(); gp.mn = cp.mn; gp.mx = cp.mx; return; }
  if (!gp.vao) { glGenVertexArrays(1, &gp.vao); glGenBuffers(1, &gp.vbo); glGenBuffers(1, &gp.ibo); }
  glBindVertexArray(gp.vao);
  glBindBuffer(GL_ARRAY_BUFFER, gp.vbo); glBufferData(GL_ARRAY_BUFFER, cp.v.size() * sizeof(VVert), cp.v.data(), GL_STATIC_DRAW);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gp.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, cp.i.size() * 4, cp.i.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VVert), (void*)0);
  glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(VVert), (void*)12);
  glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(VVert), (void*)20);
  glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_BYTE, GL_TRUE, sizeof(VVert), (void*)24);
  glEnableVertexAttribArray(4); glVertexAttribIPointer(4, 2, GL_UNSIGNED_SHORT, sizeof(VVert), (void*)28);
  glBindVertexArray(0);
  gp.count = (int)cp.i.size(); gp.mn = cp.mn; gp.mx = cp.mx;
}

// the original's arrays → the engine's vertices, with the original shader's texture rules done here:
// textures lie on the world a metre a tile (grass sides keep their fringe on top), own pictures (logs, plants) use the block's own UV
static void toVerts(const GeoArrays& A, const std::vector<uint8_t>& cutout, CpuPart& out, glm::dvec3 org) {   // org: the chunk's corner (vertices local to it; it is a whole number of 16 m, so the textures stay put)
  out.v.resize(A.vc); out.i = A.ind;
  for (int k = 0; k < A.vc; k++) {
    VVert& v = out.v[k]; const float px = (float)(A.pos[k * 3] - org.x), py = (float)(A.pos[k * 3 + 1] - org.y), pz = (float)(A.pos[k * 3 + 2] - org.z);
    const float nx = A.nor[k * 3], ny = A.nor[k * 3 + 1], nz = A.nor[k * 3 + 2]; const float bx = A.bu[k * 3], by = A.bu[k * 3 + 1], bz = A.bu[k * 3 + 2];
    const int tile = (int)A.tl[k]; const float dk = A.dk.empty() ? 0.f : A.dk[k];
    v.x = px; v.y = py; v.z = pz; out.mn = glm::min(out.mn, glm::vec3(px, py, pz)); out.mx = glm::max(out.mx, glm::vec3(px, py, pz));
    if (bz < 0 || tile == 6) { v.u = std::min(std::max(bx, 0.f), 0.9999f); v.v = std::min(std::max(by, 0.f), 0.9999f); }
    else {
      const float ax = std::fabs(nx), ay = std::fabs(ny);
      if (ax > 0.5f) { v.u = pz; v.v = py; } else if (ay > 0.5f) { v.u = px; v.v = pz; } else { v.u = px; v.v = py; }
      if (tile == 1 || tile == 14) v.v = 1.f - std::min((1.f - by) * bz * (float)C, 0.9999f);
    }
    const bool grass = tile == 0 || tile == 1 || tile == 13 || tile == 14;
    auto u8 = [](float f) { return (uint8_t)std::lround(std::min(std::max(f, 0.f), 1.f) * 255.f); };
    if (grass) { v.r = u8(A.col[k * 3] / 2.5f); v.g = u8(A.col[k * 3 + 1] / 2.5f); v.b = u8(A.col[k * 3 + 2] / 2.5f); }
    else { const float c = 0.5f * (1.f - dk); v.r = v.g = v.b = u8(c); }
    const float ao = 0.5f + 0.5f * std::pow(A.ao[k] / 3.f, 0.85f); v.ao = u8((ao - 0.42f) / 0.58f);
    v.nx = (int8_t)std::lround(nx * 127); v.ny = (int8_t)std::lround(ny * 127); v.nz = (int8_t)std::lround(nz * 127); v.pad = 0;
    v.tile = (uint16_t)tile; v.flags = (uint8_t)((grass ? 32 : 0) | (tile == 7 || tile == 28 ? 128 : 0) |   // 128: sways in the wind (the original moves tiles 7 and 28)
                                                ((tile >= 0 && tile < (int)cutout.size() && cutout[tile]) ? 16 : 0)); v.pad2 = 0;
  }
}

Chunks::Chunks(const WorldCfg& cfg, int threads) : cfg_(cfg), main_(cfg) {
  if (threads <= 0) threads = std::max(1, std::min(6, (int)std::thread::hardware_concurrency() - 1));
  for (int i = 0; i < threads; i++) th_.emplace_back([this] {
    World w(cfg_);
    for (;;) {
      std::function<void(World&)> j;
      { std::unique_lock<std::mutex> l(qm_); qc_.wait(l, [&] { return stop_ || !q_.empty(); }); if (stop_) return; j = std::move(q_.front()); q_.pop_front(); }
      j(w);
    }
  });
}
Chunks::~Chunks() {
  { std::lock_guard<std::mutex> l(qm_); stop_ = true; } qc_.notify_all(); for (auto& t : th_) t.join();
  for (auto& [k, c] : map_) { c->solid.free(); c->water.free(); c->cU.free(); c->cL.free(); }
}
void Chunks::post(std::function<void(World&)> job) { pending_++; { std::lock_guard<std::mutex> l(qm_); q_.push_back(std::move(job)); } qc_.notify_one(); }

Chunk* Chunks::chunkAt(int x, int z) { return get((int)std::floor(x / (double)CS), (int)std::floor(z / (double)CS)); }
const Chunk* Chunks::chunkAt(int x, int z) const { return get((int)std::floor(x / (double)CS), (int)std::floor(z / (double)CS)); }
void Chunk::lzFill(const Block& b, uint32_t id) {
  if (lz.empty()) { if (!id) return; lz.assign((size_t)CS * CS, {}); }
  const int fx = footX(b), fz = footZ(b);
  for (int z = b.z; z < b.z + fz; z++) for (int x = b.x; x < b.x + fx; x++) { if (x < x0 || z < z0 || x >= x0 + CS || z >= z0 + CS) continue; auto& col = lz[(x - x0) + CS * (z - z0)];
    if (id) col.push_back({(int16_t)b.y, (int16_t)(b.y + b.sy), id});
    else col.erase(std::remove_if(col.begin(), col.end(), [&](const LzRun& r) { return r.y0 == b.y && r.y1 == b.y + b.sy; }), col.end()); }
}
int Chunks::getId(int x, int y, int z) const {
  if (y < 0 || y >= HC) { const Chunk* c = chunkAt(x, z); if (!c || !c->gen) return -1; return (int)c->lzAt(x, y, z); }
  const Chunk* c = chunkAt(x, z); if (!c || !c->gen) return -1;
  return c->g[(x - c->x0) + CS * ((z - c->z0) + CS * y)];
}
const Block* Chunks::blockAt(int x, int y, int z) const {
  if (y < 0 || y >= HC) { const Chunk* c = chunkAt(x, z); if (!c || !c->gen) return nullptr; const uint32_t id = c->lzAt(x, y, z); return id && c->b[id].m ? &c->b[id] : nullptr; }
  const Chunk* c = chunkAt(x, z); if (!c || !c->gen) return nullptr;
  const int id = c->g[(x - c->x0) + CS * ((z - c->z0) + CS * y)]; return id ? &c->b[id] : nullptr;
}
int Chunks::cGet(int x, int y, int z) const {
  if (y < CY_MIN) return BEDROCK; if (y >= CY_MAX) return 0; const Chunk* c = chunkAt(x, z); if (!c || !c->gen) return -1;
  return c->gc[((x - c->x0) / 5) + CBW * (((z - c->z0) / 5) + CBW * ((y - CY_MIN) / 5))];
}
bool Chunks::solidCell(int x, int y, int z) const {
  if (y < 0 || y >= HC) { if (const Block* b = blockAt(x, y, z)) return b->k != 1; return cGet(x, y, z) != 0; }
  const Chunk* c = chunkAt(x, z); if (!c || !c->gen) return true;
  const int v = c->g[(x - c->x0) + CS * ((z - c->z0) + CS * y)]; if (!v) return false;
  const Block& b = c->b[v]; if (b.k == 1) return false;
  return true;
}
int Chunks::topSolid(int x, int z) const {
  for (int y = HC - 1; y >= 0; y--) { const Block* b = blockAt(x, y, z); if (b && b->k != 1) return y + 1; }
  return const_cast<World&>(main_).terrainCells(x, z);
}
bool Chunks::waterAt(int x, int y, int z) const {
  if (y < 0 && y > CY_MIN && main_.cfg().seaV) {   // under the band: the sea goes on down to its floor (open water straight above, up to the sea)
    if (solidCell(x, y, z)) return false; const Chunk* c = chunkAt(x, z); if (!c || c->w.empty() || !c->w[(x - c->x0) + CS * (z - c->z0)]) return false;
    for (int yy = y + 1; yy < 0; yy++) if (solidCell(x, yy, z)) return false; return true; }
  if (y < 0 || y >= WL) return false; const Chunk* c = chunkAt(x, z); if (!c || c->w.empty()) return false;
  return c->w[(x - c->x0) + CS * ((z - c->z0) + CS * y)] != 0;
}

// a chunk's blocks, its loose pieces and its water, made from what the generator gave (on a worker: it touches only this chunk)
static void prepGen(Chunk& c, GenChunk& g) {
  c.g = std::move(g.g); c.sol = std::move(g.sol); c.gc = std::move(g.gc); c.ctop = std::move(g.ctop); c.cav = std::move(g.cav);
  c.b.assign(1, Block{}); c.lz.clear();
  for (size_t i = 0; i + 8 <= g.rec.size(); i += 8) {
    const int m = g.rec[i + 4]; const int k = (m >= 0 && m < NMATS && (MATS[m].has & 1)) ? MATS[m].k : 0;
    c.b.push_back(Block{g.rec[i], g.rec[i + 1], g.rec[i + 2], g.rec[i + 3], g.rec[i + 6], m, k, g.rec[i + 7], g.rec[i + 5] == 1});
  }
  for (size_t i = 0; i + 5 <= g.skin.size(); i += 5) {   // the skin (mountains' outsides, caves' walls): loose 20 cm .. 1 m pieces
    const int m = g.skin[i + 4]; const int k = (m >= 0 && m < NMATS && (MATS[m].has & 1)) ? MATS[m].k : 0;
    const Block nb{g.skin[i], g.skin[i + 1], g.skin[i + 2], g.skin[i + 3], g.skin[i + 3], m, k, 0, false}; c.b.push_back(nb); c.lzFill(nb, (uint32_t)(c.b.size() - 1)); }
  // water: every empty (or plant) cell under sea level, except caves inside the band (wInitChunk)
  c.w.assign((size_t)CS * CS * WL, 0);
  for (int i = 0; i < CS * CS * WL; i++) {
    const int v = c.g[i]; if (v && c.b[v].k != 1) continue;
    if (!c.cav.empty() && !v) { const int lx = i % CS, lz = (i / CS) % CS, y = i / (CS * CS); if (c.cav[(size_t)(lx / 5 + CBW * (lz / 5 + CBW * (y / 5)))] == 1) continue; }
    c.w[i] = 1;
  }
}
// the prepared chunk comes in (the main thread: its edits come back, its neighbours mesh again)
void Chunks::applyGen(Chunk& c, Chunk&& p) {
  c.g = std::move(p.g); c.sol = std::move(p.sol); c.gc = std::move(p.gc); c.ctop = std::move(p.ctop); c.cav = std::move(p.cav); c.b = std::move(p.b); c.lz = std::move(p.lz); c.w = std::move(p.w);
  c.gen = true; c.meshV++; c.cmeshV++; modelsV_++;
  // what the player changed here comes back (the chunk may have been unloaded, or the game saved and opened again)
  { auto it = edits_.find(key(c.cx, c.cz)); if (it != edits_.end()) { replaying_ = true; for (const Edit& e : it->second) { if (e.op == 0) breakAt(e.x, e.y, e.z); else place(e.x, e.y, e.z, e.s, e.m, e.sy, e.r); } replaying_ = false; } }
  // the neighbours' borders changed: they mesh again
  for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (dx || dz) if (Chunk* n = get(c.cx + dx, c.cz + dz)) if (n->gen) { n->meshV++; n->cmeshV++; }
}

void Chunks::buildWater(Chunk& c, CpuPart& out) const {
  const int x0 = c.x0, z0 = c.z0;
  auto W_ = [&](int x, int y, int z) -> bool { if (x >= x0 && x < x0 + CS && z >= z0 && z < z0 + CS && y >= 0 && y < WL) return c.w[(x - x0) + CS * ((z - z0) + CS * y)] != 0; return waterAt(x, y, z); };
  auto solidC = [&](int x, int y, int z) { const Block* b = blockAt(x, y, z); return b && b->k != 1; };
  auto air = [&](int x, int y, int z) { if (y >= WL) return !solidC(x, y, z); if (!chunkAt(x, z) || !chunkAt(x, z)->gen) return false; return !W_(x, y, z) && !solidC(x, y, z); };
  auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 cc, glm::vec3 d, glm::vec3 n) {
    const uint32_t base = (uint32_t)out.v.size();
    for (const glm::vec3& p : {a, b, cc, d}) { VVert v{}; v.x = p.x; v.y = p.y; v.z = p.z; v.r = 30; v.g = 92; v.b = 128; v.ao = 178; v.nx = (int8_t)(n.x * 127); v.ny = (int8_t)(n.y * 127); v.nz = (int8_t)(n.z * 127); v.tile = 65535; out.v.push_back(v);
      out.mn = glm::min(out.mn, p); out.mx = glm::max(out.mx, p); }
    for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) out.i.push_back(base + k);
  };
  const float Cf = (float)C; const int X0 = x0, Z0 = z0;   // local to the chunk's corner
  for (int y = 0; y < WL; y++) {
    const float top = (y + 1) * Cf - (y == WL - 1 ? 0.03f : 0.01f), bot = y * Cf;
    for (int z = z0; z < z0 + CS; z++) {
      int run = -1;
      for (int x = x0; x <= x0 + CS; x++) { const bool t = x < x0 + CS && W_(x, y, z) && air(x, y + 1, z);
        if (t && run < 0) run = x; if (!t && run >= 0) { quad({(run - X0) * Cf, top, (z - Z0) * Cf}, {(run - X0) * Cf, top, (z + 1 - Z0) * Cf}, {(x - X0) * Cf, top, (z + 1 - Z0) * Cf}, {(x - X0) * Cf, top, (z - Z0) * Cf}, {0, 1, 0}); run = -1; } }
      for (int x = x0; x < x0 + CS; x++) {
        if (!W_(x, y, z)) continue; const float h = top;
        if (air(x + 1, y, z)) quad({(x + 1 - X0) * Cf, bot, (z - Z0) * Cf}, {(x + 1 - X0) * Cf, h, (z - Z0) * Cf}, {(x + 1 - X0) * Cf, h, (z + 1 - Z0) * Cf}, {(x + 1 - X0) * Cf, bot, (z + 1 - Z0) * Cf}, {1, 0, 0});
        if (air(x - 1, y, z)) quad({(x - X0) * Cf, bot, (z - Z0) * Cf}, {(x - X0) * Cf, bot, (z + 1 - Z0) * Cf}, {(x - X0) * Cf, h, (z + 1 - Z0) * Cf}, {(x - X0) * Cf, h, (z - Z0) * Cf}, {-1, 0, 0});
        if (air(x, y, z + 1)) quad({(x - X0) * Cf, bot, (z + 1 - Z0) * Cf}, {(x + 1 - X0) * Cf, bot, (z + 1 - Z0) * Cf}, {(x + 1 - X0) * Cf, h, (z + 1 - Z0) * Cf}, {(x - X0) * Cf, h, (z + 1 - Z0) * Cf}, {0, 0, 1});
        if (air(x, y, z - 1)) quad({(x - X0) * Cf, bot, (z - Z0) * Cf}, {(x - X0) * Cf, h, (z - Z0) * Cf}, {(x + 1 - X0) * Cf, h, (z - Z0) * Cf}, {(x + 1 - X0) * Cf, bot, (z - Z0) * Cf}, {0, 0, -1});
      }
    }
  }
}

// the mesh job: the chunk's blocks + its solid cells with a border from the neighbours (meshBorder), like the original
void Chunks::requestMesh(Chunk& c) {
  c.meshBusy = true; c.meshAsked = c.meshV;
  auto list = std::make_shared<std::vector<MeshBlock>>(); list->reserve(c.b.size());
  for (size_t i = 1; i < c.b.size(); i++) { const Block& b = c.b[i]; if (!b.m || b.hid) continue; list->push_back({b.x, b.y, b.z, b.s, b.sy, b.m, b.k, b.m < NMATS ? (b.r >> 4 ? b.r >> 4 : MATS[b.m].shp) : 0, b.r & 15}); }   // the shaped pieces (ramps, halves, prisms…) with their shape; a cube on a ramp's slope keeps its own (20 / 21) in r's high bits
  auto P = std::make_shared<std::vector<uint8_t>>((size_t)MW * MW * (HC + 2), 0);
  auto& Pv = *P;
  for (int pz = 0; pz < MW; pz++) for (int px = 0; px < MW; px++) {
    const int x = c.x0 - 1 + px, z = c.z0 - 1 + pz;
    const Chunk* n = (px >= 1 && px <= CS && pz >= 1 && pz <= CS) ? &c : chunkAt(x, z);
    for (int y = 0; y < HC; y++) { uint8_t v = 1; if (n && n->gen) { const size_t ci = (x - n->x0) + CS * (z - n->z0) + CS * CS * y; v = n->sol[ci];
        if (v) { const uint16_t id = n->g[(x - n->x0) + CS * ((z - n->z0) + CS * y)]; if (id && id < n->b.size() && (n->b[id].hid || (n->b[id].m < NMATS && (MATS[n->b[id].m].shp || (n->b[id].r >> 4))))) v = 0; } }   // a block being broken, or a shaped one: its neighbours show their faces
      Pv[px + MW * (pz + MW * (y + 1))] = v; }
    Pv[px + MW * pz] = solidCell(x, -1, z) ? 1 : 0; Pv[px + MW * (pz + MW * (HC + 1))] = solidCell(x, HC, z) ? 1 : 0;   // just under and over the band (1 m cells or loose pieces)
  }
  // outside the band (the chunk has loose pieces): what is solid around them — the loose pieces' runs and the 1 m cells, with a border from the neighbours
  struct OutSnap { std::vector<std::vector<Chunk::LzRun>> cols; std::vector<uint8_t> coarse; };
  std::shared_ptr<OutSnap> out;
  if (!c.lz.empty()) { out = std::make_shared<OutSnap>(); out->cols.resize((size_t)MW * MW); const int CW2 = CBW + 2; out->coarse.assign((size_t)CW2 * CW2 * NCY, 1);
    for (int pz = 0; pz < MW; pz++) for (int px = 0; px < MW; px++) { const int x = c.x0 - 1 + px, z = c.z0 - 1 + pz; const Chunk* n = chunkAt(x, z); if (!n || !n->gen || n->lz.empty()) continue;
      for (const Chunk::LzRun& r : n->lz[(x - n->x0) + CS * (z - n->z0)]) if (r.id < n->b.size() && n->b[r.id].m && n->b[r.id].k != 1 && !n->b[r.id].hid) out->cols[px + MW * pz].push_back(r); }
    for (int CZ = -1; CZ <= CBW; CZ++) for (int CX = -1; CX <= CBW; CX++) { const int x = c.x0 + CX * 5, z = c.z0 + CZ * 5; const Chunk* n = chunkAt(x, z); if (!n || !n->gen) continue;
      const int LX = (x - n->x0) / 5, LZ = (z - n->z0) / 5; for (int Y = 0; Y < NCY; Y++) out->coarse[(CX + 1) + CW2 * ((CZ + 1) + CW2 * Y)] = n->gc[LX + CBW * (LZ + CBW * Y)] ? 1 : 0; } }
  // water (needs the neighbours' water and blocks): on this thread, it is quick
  auto water = std::make_shared<CpuPart>(); buildWater(c, *water);
  const int cx = c.cx, cz = c.cz, x0 = c.x0, z0 = c.z0, asked = c.meshAsked;
  post([this, list, P, out, water, cx, cz, x0, z0, asked](World& w) {
    auto getc = [&](int x, int y, int z) { const int px = x - x0 + 1, pz = z - z0 + 1; if (px < 0 || pz < 0 || px >= MW || pz >= MW) return -1;
      if (y >= -1 && y <= HC) return (*P)[px + MW * (pz + MW * (y + 1))] ? -1 : 0;
      if (!out) return -1;   // outside the band: loose pieces, then 1 m cells
      for (const Chunk::LzRun& r : out->cols[px + MW * pz]) if (y >= r.y0 && y < r.y1) return -1;
      if (y < CY_MIN) return 0; if (y >= CY_MAX) return 0; const int CX = (int)std::floor((x - x0) / 5.0) + 1, CZ = (int)std::floor((z - z0) / 5.0) + 1, CW2 = CBW + 2;
      return out->coarse[CX + CW2 * (CZ + CW2 * ((y - CY_MIN) / 5))] ? -1 : 0; };
    GeoArrays A = buildGeoArrays(*list, getc, w); auto cp = std::make_shared<CpuPart>(); toVerts(A, cutout_, *cp, glm::dvec3(x0 * C, 0, z0 * C));
    std::lock_guard<std::mutex> l(dm_);
    done_.push_back([this, cp, water, cx, cz, asked] { pending_--; Chunk* c = get(cx, cz); if (!c) return; c->meshBusy = false; uploadPart(c->solid, *cp, false, glm::dvec3(c->x0 * C, 0, c->z0 * C)); uploadPart(c->water, *water, false, glm::dvec3(c->x0 * C, 0, c->z0 * C)); (void)asked; });
  });
}

void Chunks::requestCmesh(Chunk& c) {
  c.cmeshBusy = true; c.cmeshAsked = c.cmeshV;
  auto Q = std::make_shared<std::vector<uint8_t>>((size_t)MW2 * MW2 * NCY, 0); auto& Qv = *Q;
  for (int Z = -1; Z <= CBW; Z++) for (int X = -1; X <= CBW; X++) {
    const int x = c.x0 + X * 5, z = c.z0 + Z * 5; const Chunk* n = chunkAt(x, z); const int base = (X + 1) + MW2 * (Z + 1);
    if (!n || !n->gen) { for (int Y = 0; Y < NCY; Y++) Qv[base + MW2 * MW2 * Y] = 1; continue; }
    const int LX = (x - n->x0) / 5, LZ = (z - n->z0) / 5;
    for (int Y = 0; Y < NCY; Y++) {
      const int yc = CY_MIN + Y * 5; uint8_t v;
      if (yc >= 0 && yc < HC) {
        if (yc == 0 || yc == HC - 5) {   // cBandFace: the band's bottom / top layer under this cell is all solid
          const int y = yc == 0 ? 0 : HC - 1; v = 1;
          for (int dz = 0; dz < 5 && v; dz++) for (int dx = 0; dx < 5; dx++) { const Chunk* m = chunkAt(x + dx, z + dz); if (!m || !m->gen) continue;
            if (!m->sol[(x + dx - m->x0) + CS * (z + dz - m->z0) + CS * CS * y]) { v = 0; break; } }
        } else v = 1;
      } else v = n->gc[LX + CBW * (LZ + CBW * Y)] ? 1 : 0;
      Qv[base + MW2 * MW2 * Y] = v;
    }
  }
  auto gc = std::make_shared<std::vector<uint16_t>>(c.gc); auto top = std::make_shared<std::vector<float>>(c.ctop);
  const int cx = c.cx, cz = c.cz, x0 = c.x0, z0 = c.z0;
  post([this, Q, gc, top, cx, cz, x0, z0](World& w) {
    auto S = [&](int X, int Y, int Z) -> int { if (Y < 0) return 0;   /* the world's floor has a face: closed from below */ if (Y >= NCY) return 0; if (X < -1 || Z < -1 || X > CBW || Z > CBW) return 1; return (*Q)[(X + 1) + MW2 * ((Z + 1) + MW2 * Y)]; };
    CoarseOut co = buildCoarseArrays(S, w, x0, z0, *gc, *top);
    auto U = std::make_shared<CpuPart>(), L = std::make_shared<CpuPart>(); const glm::dvec3 org(x0 * C, 0, z0 * C); if (co.hasU) toVerts(co.U, cutout_, *U, org); if (co.hasL) toVerts(co.L, cutout_, *L, org);
    std::lock_guard<std::mutex> l(dm_);
    done_.push_back([this, U, L, cx, cz] { pending_--; Chunk* c = get(cx, cz); if (!c) return; c->cmeshBusy = false; uploadPart(c->cU, *U, false, glm::dvec3(c->x0 * C, 0, c->z0 * C)); uploadPart(c->cL, *L, false, glm::dvec3(c->x0 * C, 0, c->z0 * C)); });
  });
}

void Chunks::update(const glm::dvec3& focus, int viewR) {
  focus_ = focus;
  // finished work (a few ms a frame at most, like wkApplyReady)
  // a time budget: moving fast used to finish dozens of chunks in one frame (their data, their meshes going to the GPU) — a
  // hitch every few steps, worse the faster you went. Now a frame takes what fits in ~4 ms and the rest waits for the next.
  using clk = std::chrono::steady_clock; const auto t0 = clk::now(); auto ms = [&] { return std::chrono::duration<double, std::milli>(clk::now() - t0).count(); };
  { std::deque<std::function<void()>> d; { std::lock_guard<std::mutex> l(dm_); d.swap(done_); }
    size_t i = 0; for (; i < d.size(); i++) { if (i > 0 && ms() > 4.0) break; d[i](); }
    if (i < d.size()) { std::lock_guard<std::mutex> l(dm_); done_.insert(done_.begin(), std::make_move_iterator(d.begin() + (long)i), std::make_move_iterator(d.end())); } }
  const int pcx = (int)std::floor(focus.x / (CS * C)), pcz = (int)std::floor(focus.z / (CS * C));
  // unload far chunks
  for (auto it = map_.begin(); it != map_.end();) { Chunk& c = *it->second; const int d = std::max(std::abs(c.cx - pcx), std::abs(c.cz - pcz));
    if (d > viewR + 3 && !c.meshBusy && !c.cmeshBusy && c.gen) { c.solid.free(); c.water.free(); c.cU.free(); c.cL.free(); it = map_.erase(it); } else ++it; }
  // ask for chunks nearest first
  std::vector<std::pair<int, std::pair<int, int>>> want;
  for (int dz = -viewR - 1; dz <= viewR + 1; dz++) for (int dx = -viewR - 1; dx <= viewR + 1; dx++) want.push_back({dx * dx + dz * dz, {pcx + dx, pcz + dz}});
  std::sort(want.begin(), want.end());
  int asked = 0;
  for (auto& [d2, p] : want) {
    if (pending_ > (int)th_.size() * 3) break;
    auto [cx, cz] = p; Chunk* c = get(cx, cz);
    if (!c) {
      auto nc = std::make_unique<Chunk>(); nc->cx = cx; nc->cz = cz; nc->x0 = cx * CS; nc->z0 = cz * CS; map_[key(cx, cz)] = std::move(nc);
      post([this, cx, cz](World& w) { GenChunk g = w.gen(cx, cz); makeSkin(w, g); auto p = std::make_shared<Chunk>(); p->cx = cx; p->cz = cz; p->x0 = cx * CS; p->z0 = cz * CS; prepGen(*p, g);
        std::lock_guard<std::mutex> l(dm_); done_.push_back([this, p, cx, cz] { pending_--; if (Chunk* c = get(cx, cz)) applyGen(*c, std::move(*p)); }); });
      asked++; continue;
    }
  }
  // mesh chunks inside the view whose 8 neighbours are in (their borders are right the first time)
  for (auto& [d2, p] : want) {
    auto [cx, cz] = p; if (std::max(std::abs(cx - pcx), std::abs(cz - pcz)) > viewR) continue;
    Chunk* c = get(cx, cz); if (!c || !c->gen) continue;
    bool all = true; for (int dz = -1; dz <= 1 && all; dz++) for (int dx = -1; dx <= 1; dx++) { Chunk* n = get(cx + dx, cz + dz); if (!n || !n->gen) { all = false; break; } }
    if (!all) continue;
    if (ms() > 7.0 && d2 > 2) break;   // getting meshes ready costs main-thread time too: the nearest first, the rest next frame
    if (!c->meshBusy && c->meshAsked != c->meshV && pending_ < (int)th_.size() * 4) requestMesh(*c);
    if (!c->cmeshBusy && c->cmeshAsked != c->cmeshV && pending_ < (int)th_.size() * 4) requestCmesh(*c);
  }
}

void Chunks::draw(pge::Frame& f, const pge::Camera& cam) const {
  const glm::mat4 vp = cam.proj * cam.view;
  auto outside = [&](glm::vec3 mn, glm::vec3 mx) {
    for (int pl = 0; pl < 6; pl++) { int ax = pl / 2; float sg = pl % 2 ? -1.f : 1.f; bool inside = false;
      for (int i = 0; i < 8 && !inside; i++) { glm::vec4 q = vp * glm::vec4((i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z, 1); if (sg * q[ax] <= q.w) inside = true; }
      if (!inside) return true; }
    return false; };
  for (auto& [k, cp] : map_) {
    const Chunk& c = *cp;
    for (const GpuPart* gp : {&c.solid, &c.cU, &c.cL}) {   // the band, the 1 m ground above it and under it: the world is solid all the way down
      if (!gp->vao || !gp->count) continue; const glm::vec3 o(gp->at - g_anchor), mn = gp->mn + o, mx = gp->mx + o; const bool out = outside(mn, mx);
      if (out && glm::length(glm::vec2(glm::max(mn.x - cam.pos.x, glm::max(0.f, cam.pos.x - mx.x)), glm::max(mn.z - cam.pos.z, glm::max(0.f, cam.pos.z - mx.z)))) > 70.f) continue;
      drawPart(f, *gp, !out); }
    if (c.water.vao && c.water.count) { const glm::vec3 o(c.water.at - g_anchor); if (!outside(c.water.mn + o - glm::vec3(0, 0.1f, 0), c.water.mx + o)) drawPart(f, c.water, true, true); }
  }
  f.voxelAtlas = atlas_; f.voxelTiles = tiles_;
}

bool Chunks::breakAt(int x, int y, int z) {
  Chunk* c = chunkAt(x, z); if (!c || !c->gen) return false;
  auto bump = [&](int bx0, int bz0, int bx1, int bz1, bool coarse) {
    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { Chunk* n = get(c->cx + dx, c->cz + dz); if (!n || !n->gen) continue;
      if (n->x0 > bx1 + 1 || n->x0 + CS < bx0 - 1 || n->z0 > bz1 + 1 || n->z0 + CS < bz0 - 1) continue; if (coarse) n->cmeshV++; else { n->meshV++; n->cmeshV++; } } };
  if ((y < 0 || y >= HC) && c->lzAt(x, y, z)) {   // a loose piece (the skin, or built outside the band)
    const uint32_t id = c->lzAt(x, y, z); Block& b = c->b[id]; if (b.m == BEDROCK) return false; c->lzFill(b, 0);
    const int bx = b.x, bz = b.z, bfx = footX(b), bfz = footZ(b); b.m = 0; bump(bx, bz, bx + bfx - 1, bz + bfz - 1, false); logEdit(*c, {0, x, y, z, 0, 0, 0, 0}); modelsV_++; return true; }
  if (y < 0 || y >= HC) {
    const int ci = ((x - c->x0) / 5) + CBW * (((z - c->z0) / 5) + CBW * ((y - CY_MIN) / 5)); if (y < CY_MIN || y >= CY_MAX || !c->gc[ci] || c->gc[ci] == BEDROCK) return false;
    c->gc[ci] = 0; const int X = x - ((x - c->x0) % 5), Z = z - ((z - c->z0) % 5); bump(X, Z, X + 4, Z + 4, true); logEdit(*c, {0, x, y, z, 0, 0, 0, 0}); modelsV_++; return true;
  }
  const int id = c->g[(x - c->x0) + CS * ((z - c->z0) + CS * y)]; if (!id) return false;
  Block& b = c->b[id]; if (b.m == BEDROCK) return false;
  { const int bfx = footX(b), bfz = footZ(b); for (int yy = b.y; yy < b.y + b.sy; yy++) for (int zz = b.z; zz < b.z + bfz; zz++) for (int xx = b.x; xx < b.x + bfx; xx++) {
    const size_t i = (size_t)(xx - c->x0) + CS * ((zz - c->z0) + CS * yy); c->g[i] = 0; c->sol[i] = 0; } }
  const int bx = b.x, bz = b.z, bfx = footX(b), bfz = footZ(b); b.m = 0;
  // the sea comes in (wSettle): empty cells under sea level next to water fill
  bool flow = true; int guard = 0;
  while (flow && guard++ < 64) { flow = false;
    for (int yy = 0; yy < WL; yy++) for (int zz = 0; zz < CS; zz++) for (int xx = 0; xx < CS; xx++) { const size_t i = (size_t)xx + CS * (zz + CS * yy); if (c->w[i] || c->g[i]) continue;
      const int wx = c->x0 + xx, wz = c->z0 + zz;
      if (waterAt(wx, yy + 1, wz) || waterAt(wx + 1, yy, wz) || waterAt(wx - 1, yy, wz) || waterAt(wx, yy, wz + 1) || waterAt(wx, yy, wz - 1)) { c->w[i] = 1; flow = true; } } }
  bump(bx, bz, bx + bfx - 1, bz + bfz - 1, false); logEdit(*c, {0, x, y, z, 0, 0, 0, 0}); modelsV_++; return true;
}
bool Chunks::place(int x, int y, int z, int s, int m, int sy, int r) {
  if (m == 47) { s = 1; sy = 3; }   // the suspension spring is always 20 x 60 cm, 60 high (one placed before it had this size: the same part)
  if (sy <= 0) sy = s; int fx, fz; footprint(m, s, r, fx, fz);
  Chunk* c = chunkAt(x, z); if (!c || !c->gen) return false;
  if (x < c->x0 || z < c->z0 || x + fx > c->x0 + CS || z + fz > c->z0 + CS) return false;
  if (y + sy <= 0 || y >= HC) {   // outside the band: a loose piece of its real size (where nothing is: no piece, no 1 m cell)
    if (y < CY_MIN || y + sy > CY_MAX) return false;
    for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + fz; zz++) for (int xx = x; xx < x + fx; xx++) { if (c->lzAt(xx, yy, zz)) { const Block& o = c->b[c->lzAt(xx, yy, zz)]; if (o.k != 1) return false; } if (cGet(xx, yy, zz) > 0) return false; }
    const int k = (m >= 0 && m < NMATS && (MATS[m].has & 1)) ? MATS[m].k : 0; const Block nb{x, y, z, s, sy, m, k, r, true};   // p: put by a player (built vehicles take only these)
    uint32_t id = 0; for (size_t i = 65536; i < c->b.size(); i++) if (!c->b[i].m) { id = (uint32_t)i; break; }
    if (!id) { c->b.push_back(nb); id = (uint32_t)(c->b.size() - 1); } else c->b[id] = nb;
    c->lzFill(nb, id);
    for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (Chunk* n = get(c->cx + dx, c->cz + dz)) if (n->gen) { n->meshV++; n->cmeshV++; }
    logEdit(*c, {1, x, y, z, s, m, sy, r}); modelsV_++; return true; }
  if (y < 0 || y + sy > HC) return false;
  for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + fz; zz++) for (int xx = x; xx < x + fx; xx++) { const int v = c->g[(xx - c->x0) + CS * ((zz - c->z0) + CS * yy)]; if (v && c->b[v].k != 1) return false; }
  // grass and flowers in the way give way
  for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + fz; zz++) for (int xx = x; xx < x + fx; xx++) { const int v = c->g[(xx - c->x0) + CS * ((zz - c->z0) + CS * yy)]; if (v && c->b[v].k == 1) { const bool rp = replaying_; replaying_ = true; breakAt(xx, yy, zz); replaying_ = rp; } }
  int lid = (int)c->b.size(); if (lid > 65535) { lid = 0; for (int i = 1; i < 65536; i++) if (!c->b[i].m) { lid = i; break; }
    // the band's grid holds 16-bit ids. A chunk with many loose pieces (mountains' and caves' skin, the sea floor) had used all
    // of them: nothing could be built there until something was broken (one break, one block). A loose piece doesn't need a
    // low id: one moves up past 65535 and its id is free for the new block.
    for (int i = 65535; i >= 1 && !lid; i--) { const Block o = c->b[i]; if (!o.m) continue;
      const bool band = o.y >= 0 && o.y < HC && o.x >= c->x0 && o.z >= c->z0 && o.x < c->x0 + CS && o.z < c->z0 + CS && c->g[(o.x - c->x0) + CS * ((o.z - c->z0) + CS * o.y)] == (uint16_t)i;
      if (band) continue; c->lzFill(o, 0); c->b.push_back(o); c->lzFill(o, (uint32_t)(c->b.size() - 1)); c->b[i] = Block{}; lid = i; }
    if (!lid) return false; }
  const int k = (m >= 0 && m < NMATS && (MATS[m].has & 1)) ? MATS[m].k : 0;
  if (lid == (int)c->b.size()) c->b.push_back(Block{x, y, z, s, sy, m, k, r, true}); else c->b[lid] = Block{x, y, z, s, sy, m, k, r, true};
  const uint8_t sv = (k == 0 && m != 6 && m != 27 && !MATS[m].tr) ? 1 : 0;
  for (int yy = y; yy < y + sy; yy++) for (int zz = z; zz < z + fz; zz++) for (int xx = x; xx < x + fx; xx++) { const size_t i = (size_t)(xx - c->x0) + CS * ((zz - c->z0) + CS * yy); c->g[i] = (uint16_t)lid; c->sol[i] = sv; if (yy < WL) c->w[i] = 0; }
  for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (Chunk* n = get(c->cx + dx, c->cz + dz)) if (n->gen) { n->meshV++; if (!dx && !dz) n->cmeshV++; }
  logEdit(*c, {1, x, y, z, s, m, sy, r}); modelsV_++; return true;
}
std::vector<const Chunk*> Chunks::loaded() const { std::vector<const Chunk*> v; for (auto& [k, c] : map_) if (c->gen) v.push_back(c.get()); return v; }
void Chunks::logEdit(const Chunk& c, const Edit& e) { if (replaying_) return; edits_[key(c.cx, c.cz)].push_back(e); editsV_++; if (e.op == 1 && !netRx_) { lastPlaced = e; placeSeq++; } if (onEdit && !netRx_) onEdit(e); }
void Chunks::applyRemote(const Edit& e) {
  netRx_ = true; Chunk* c = chunkAt(e.x, e.z);
  if (c && c->gen) { if (e.op == 0) breakAt(e.x, e.y, e.z); else place(e.x, e.y, e.z, e.s, e.m, e.sy, e.r); }
  else { edits_[key((int)std::floor((double)e.x / CS), (int)std::floor((double)e.z / CS))].push_back(e); editsV_++; }
  netRx_ = false; }

void Chunks::setHidden(int x, int y, int z, bool on) {
  if (y < 0 || y >= HC) return; Chunk* c = chunkAt(x, z); if (!c || !c->gen) return;
  const int id = c->g[(x - c->x0) + CS * ((z - c->z0) + CS * y)]; if (!id) return; Block& b = c->b[id]; if (b.hid == on) return; b.hid = on;
  for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) if (Chunk* n = get(c->cx + dx, c->cz + dz)) if (n->gen) n->meshV++;
}

bool Chunks::ready(const glm::dvec3& p) const {
  const int cx = (int)std::floor(p.x / (CS * C)), cz = (int)std::floor(p.z / (CS * C));
  for (int dz = -1; dz <= 1; dz++) for (int dx = -1; dx <= 1; dx++) { const Chunk* c = get(cx + dx, cz + dz); if (!c || !c->gen) return false; }
  const Chunk* c = get(cx, cz); return c && c->solid.vao;
}

}  // namespace blocki
