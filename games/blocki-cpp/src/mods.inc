// ---- the world's extras: ash drifting in the air (the world after the war; settings), and the marketplace's mods —
// Dynamic Lights (a torch in the hand lights what's around), Cubic Sun & Moon (cubes in the sky, an aurora at night),
// Nature X's falling leaves (its autumn colours are in the blocks' pictures: main.cpp) — and the main menu's pickup
namespace blocki {
bool g_ashOn = true;
void Life::modsTick(double dt) {
  // ash: 900 flakes in a 40 m box round the eye, falling slowly and drifting; they wrap around you
  if (g_ashOn) { if (ash_.empty()) { std::uniform_real_distribution<double> U(-20, 20); for (int i = 0; i < 900; i++) ash_.push_back(io_.eye + glm::dvec3(U(rng_), U(rng_), U(rng_))); }
    const double t = SDL_GetTicks() / 1000.0;
    for (size_t i = 0; i < ash_.size(); i++) { glm::dvec3& p = ash_[i]; p.y -= dt * (.35 + (i % 7) * .05); p.x += std::sin(t * .7 + i) * dt * .25; p.z += std::cos(t * .5 + i * 1.3) * dt * .25;
      for (int a = 0; a < 3; a++) { const double d = p[a] - io_.eye[a]; if (d < -20) p[a] += 40; else if (d > 20) p[a] -= 40; } } }
  else ash_.clear();
  // Nature X: leaves come down from the trees around you
  if (modOn("nat")) { leafT_ -= dt; if (leafT_ <= 0) { leafT_ = .08; std::uniform_real_distribution<double> U(-14, 14);
      for (int k = 0; k < 6; k++) { const double x = io_.pos.x + U(rng_), z = io_.pos.z + U(rng_); const int cx = (int)std::floor(x / C), cz = (int)std::floor(z / C); if (!W.chunkAt(cx, cz)) continue;
        const int top = W.topSolid(cx, cz) - 1; const Block* b = W.blockAt(cx, top, cz); if (!b || !nameHas(b->m, "أوراق")) continue;
        static const uint32_t LC[4] = {0xc8401e, 0xe88a1f, 0xf2c23a, 0xa83218}; parts_.push_back({glm::dvec3(x, top * C - .05, z), glm::dvec3(std::sin(x) * .4, -.2, std::cos(z) * .4), 0, 7.f, LC[rng_() % 4], .07f, 0, .3f, false, .35f}); break; } } }
}
void Life::modsDraw(pge::Frame& f, CpuPart& cp) {
  auto glow = [&](size_t v0) { for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15; };
  if (g_ashOn && !ash_.empty()) { const Sky s = sky(true); const float k = .45f + .55f * std::max(0.f, s.sunDir.y > 0 ? s.daylight : 0.f); const uint32_t col = ((uint32_t)(207 * k) << 16) | ((uint32_t)(200 * k) << 8) | (uint32_t)(188 * k);
    for (const glm::dvec3& p : ash_) cbox(cp, relA(p), glm::vec3(.05f), col, glm::mat4(1)); }
  // Dynamic Lights: a torch (or a lantern) in the hand
  if (modOn("light") && !dead) { const int m = P.inv.hot[P.inv.sel]; if (m == 120 || m == 344 || m == 361 || m == 666 || nameHas(m, "شعلة") || nameHas(m, "فانوس")) {
      const float fl = 1.f + std::sin((float)SDL_GetTicks() / 90.f) * .06f + std::sin((float)SDL_GetTicks() / 37.f) * .04f;
      pge::LightItem L; L.type = 1; L.pos = relA(io_.eye) + glm::vec3(io_.fwd) * .4f + glm::vec3(0, -.25f, 0); L.color = glm::vec3(1.f, .72f, .38f); L.intensity = 9 * fl; L.range = 15; L.radius = .08f; f.lights.push_back(L); } }
  // Cubic Sun & Moon: turning cubes where the sun and the moon are; at night an aurora of coloured ribbons
  auto sky = [&](size_t v0) { for (size_t q = v0; q < cp.v.size(); q++) cp.v[q].flags |= 15 | 128; };   // lit, and never hidden by the near / far fade
  if (modOn("cube") && !stCine) { const double a = 2 * PI * (tod - 0.25); const glm::vec3 sun = glm::normalize(glm::vec3((float)std::cos(a) * .9f, (float)std::sin(a), .35f)); const float t = (float)SDL_GetTicks() / 1000.f;
    auto cube = [&](glm::vec3 dir, float s, uint32_t col, uint32_t face) { if (dir.y < -.1f) return; const glm::vec3 c = relA(io_.eye) + dir * 420.f; const glm::mat4 M = glm::translate(glm::mat4(1), c) * glm::rotate(glm::mat4(1), t * .2f, glm::normalize(glm::vec3(.3f, 1, .2f)));
      const size_t v0 = cp.v.size(); cbox(cp, {0, 0, 0}, glm::vec3(s), col, M); cbox(cp, {0, 0, 0}, glm::vec3(s * .7f, s * 1.02f, s * .7f), face, M); sky(v0); };
    cube(sun, 34, 0xffd23d, 0xfff2a0); cube(-sun, 22, 0xd9dde6, 0xaab0bb);
    if (sun.y < -.05f) { const float k = std::min(1.f, (-sun.y - .05f) * 5); static const uint32_t AC[3] = {0x3cf0a0, 0x8a5cff, 0x2ac8e0};
      for (int r = 0; r < 3; r++) for (int i = 0; i < 90; i++) { const float u = i / 89.f, x = (u - .5f) * 700, wv = std::sin(u * 7 + t * .3f + r * 2) * 60 + std::sin(u * 17 - t * .5f) * 15;
        const glm::vec3 c = relA(io_.eye) + glm::vec3(x, 230 + r * 18 + std::sin(u * 5 + t * .4f) * 10, -260 - r * 40 + wv); const float h = (36 - r * 8) * k * (.6f + .4f * std::sin(u * 11 + t + r));
        if (h < 1) continue; const size_t v0 = cp.v.size(); cbox(cp, c, glm::vec3(9, h, 2), AC[r], glm::mat4(1)); sky(v0); } } }
}
// «شخصيتي» in the menu's world (the developer's spot): you, standing there — your own look, or the character you built block by block
void drawMenuFigure(pge::Frame& f, const glm::dvec3& at, float yaw, float t) {
  static GpuPart gp; CpuPart cp; const glm::mat4 M = glm::translate(glm::mat4(1), glm::vec3(at - g_anchor)) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0));
  if (charVoxOn() && !charVox().empty()) { for (const CharVox& v : charVox()) { const float q = .05f; cbox(cp, glm::vec3((v.x + v.s * .5f) * q, (v.y + v.s * .5f) * q, (v.z + v.s * .5f) * q), glm::vec3(v.s * q), v.c, M); } }
  else { const CharLook& L = charLook(); const float br = std::sin(t * 1.6f) * .012f; auto B = [&](glm::vec3 c, glm::vec3 s, uint32_t col) { cbox(cp, c, s, col, M); };
    for (float x : {-.11f, .11f}) { B({x, .38f, 0}, {.2f, .72f, .22f}, L.pants); B({x, .04f, -.02f}, {.21f, .08f, .26f}, L.shoes); }
    B({0, 1.08f + br, 0}, {.46f, .68f, .26f}, L.shirt); for (float x : {-.31f, .31f}) { B({x, 1.1f + br, 0}, {.15f, .62f, .16f}, L.shirt); B({x, .74f + br, 0}, {.14f, .14f, .15f}, L.skin); }
    B({0, 1.66f + br, 0}, {.42f, .42f, .42f}, L.skin); B({0, 1.88f + br, .02f}, {.44f, .1f, .44f}, L.hair); B({0, 1.76f + br, .19f}, {.44f, .24f, .06f}, L.hair);
    for (float x : {-.1f, .1f}) B({x, 1.68f + br, -.212f}, {.07f, .06f, .01f}, L.eyes); }
  uploadPart(gp, cp, true, g_anchor); drawPart(f, gp, true); }
// the main menu's pickup: a double cab with its bed, wheels in their wells, lights; it turns slowly on the showroom's spot
void drawMenuCar(pge::Frame& f, const glm::dvec3& at, float yaw) {
  static GpuPart gp; CpuPart cp; const glm::mat4 M = glm::translate(glm::mat4(1), glm::vec3(at - g_anchor)) * glm::rotate(glm::mat4(1), yaw, glm::vec3(0, 1, 0));
  auto B = [&](glm::vec3 c, glm::vec3 s, uint32_t col) { cbox(cp, c, s, col, M); };
  const uint32_t body = 0xb0262b, dark = 0x1a1a1a, glass = 0x1c2a33, chrome = 0xc8ccd0;
  B({0, .95f, 0}, {2.0f, .62f, 5.3f}, body); B({0, 1.3f, -1.95f}, {1.98f, .14f, 1.4f}, body);   // the body, the bonnet
  B({0, 1.72f, -.25f}, {1.9f, .78f, 2.3f}, body); B({0, 2.12f, -.25f}, {1.8f, .06f, 2.1f}, 0x8a1e22);   // the double cab and its roof
  B({0, 1.75f, -1.42f}, {1.72f, .58f, .06f}, glass); B({0, 1.75f, .92f}, {1.72f, .5f, .06f}, glass); for (float x : {-.96f, .96f}) { B({x, 1.76f, -.78f}, {.04f, .5f, .9f}, glass); B({x, 1.76f, .32f}, {.04f, .5f, .9f}, glass); }
  B({0, 1.32f, 1.85f}, {1.98f, .06f, 1.6f}, 0x3a1214); for (float x : {-.97f, .97f}) B({x, 1.45f, 1.85f}, {.06f, .3f, 1.6f}, body); B({0, 1.45f, 2.64f}, {1.98f, .3f, .06f}, body);   // the bed
  B({0, .7f, -2.67f}, {2.02f, .24f, .1f}, chrome); B({0, 1.05f, -2.66f}, {1.3f, .34f, .04f}, dark); for (float x : {-.75f, .75f}) B({x, 1.08f, -2.67f}, {.32f, .16f, .03f}, 0xfff4c0);   // bumper, grille, headlights
  B({0, .7f, 2.67f}, {2.02f, .22f, .1f}, chrome); for (float x : {-.82f, .82f}) B({x, 1.12f, 2.68f}, {.26f, .22f, .03f}, 0xd01010);
  for (float x : {-1.01f, 1.01f}) { B({x, 1.25f, -.7f}, {.03f, .06f, .2f}, chrome); B({x, 1.25f, .45f}, {.03f, .06f, .2f}, chrome); B({x * 1.05f, 1.72f, -1.25f}, {.12f, .14f, .2f}, dark); }   // handles, mirrors
  for (int i = 0; i < 4; i++) { const float x = i & 1 ? 1.0f : -1.0f, z = i < 2 ? -1.72f : 1.78f;   // the wheels in their wells
    B({x * .99f, .78f, z}, {.06f, .5f, 1.15f}, dark); B({x, .44f, z}, {.34f, .88f, .62f}, 0x151515); B({x, .44f, z}, {.34f, .62f, .88f}, 0x151515); B({x * 1.02f, .44f, z}, {.32f, .42f, .42f}, chrome); }
  uploadPart(gp, cp, true, g_anchor); drawPart(f, gp, true);
}
}  // namespace blocki
