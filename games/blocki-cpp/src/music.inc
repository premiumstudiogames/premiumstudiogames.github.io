// ---- music: the original's generative pieces, one for every situation (cave, building, night, sea, driving, day) — after a
// while of quiet the game listens to what you are doing, picks the piece and plays a new 70-110 s of it (never the same twice:
// the melody walks the scale at random over the piece's chords), with pads, bass, arpeggios and an echo. Rendered on another
// thread into one sound, played on the music bus (its volume: settings → sound)
#include <future>
namespace blocki {
namespace {
struct Piece { const char* n; double bpm; int root; std::vector<int> scale; std::vector<std::array<int, 3>> prog; int inst; double pad, dens; int oct, bass, arp; };   // inst 0 piano · 1 bell · 2 pluck
const Piece PIECES[] = {
  {"أعماق الكهف", 52, 45, {0, 2, 3, 5, 7, 8, 10}, {{0, 3, 7}, {-4, 0, 3}, {-2, 2, 5}, {-5, -2, 2}}, 1, .55, .22, 2, 1, 0},
  {"لبنة لبنة", 92, 50, {0, 2, 4, 5, 7, 9, 11}, {{0, 4, 7}, {7, 11, 14}, {9, 12, 16}, {5, 9, 12}}, 2, .2, .6, 1, 0, 2},
  {"ليل هادئ", 58, 52, {0, 3, 5, 7, 10}, {{0, 3, 7}, {-4, 0, 3}, {5, 8, 12}, {3, 7, 10}}, 0, .45, .28, 1, 0, 0},
  {"موج الشاطئ", 66, 53, {0, 2, 4, 6, 7, 9, 11}, {{0, 4, 7}, {2, 6, 9}, {-1, 2, 7}, {0, 4, 9}}, 0, .4, .45, 1, 0, 1},
  {"على الطريق", 104, 48, {0, 2, 4, 5, 7, 9, 10}, {{0, 4, 7}, {-2, 2, 5}, {5, 9, 12}, {0, 4, 7}}, 2, .25, .5, 1, 2, 2},
  {"صباح البناء", 70, 52, {0, 2, 4, 7, 9}, {{0, 4, 7}, {-3, 0, 4}, {5, 9, 12}, {7, 11, 14}}, 0, .35, .42, 1, 0, 0},
  {"حقول القمح", 76, 55, {0, 2, 4, 7, 9}, {{0, 4, 7}, {5, 9, 12}, {-3, 0, 4}, {7, 11, 14}}, 0, .3, .55, 1, 0, 1} };
enum { PC_CAVE, PC_BUILD, PC_NIGHT, PC_SEA, PC_DRIVE, PC_DAY };
constexpr int SR = 44100;
double noteHz(double n) { return 440 * std::pow(2.0, (n - 69) / 12); }
struct Lp { double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;   // a 12 dB lowpass (RBJ)
  void set(double f, double q) { f = std::clamp(f, 20.0, SR * .45); const double w = 2 * PI * f / SR, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al; b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0; }
  double run(double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };
void addSine(std::vector<float>& o, double t0, double f, double len, double peak, double att) {   // a partial: a quick rise, then an exponential fall over len
  const size_t i0 = (size_t)(t0 * SR), n = (size_t)((len + .05) * SR); const double w = 2 * PI * f / SR, k = std::log(1e-4) / std::max(.01, len) / SR;
  if (f > SR * .45) return; double env = 1; const size_t na = (size_t)(att * SR) + 1;
  for (size_t j = 0; j < n && i0 + j < o.size(); j++) { const double a = j < na ? (double)j / na : 1; o[i0 + j] += (float)(peak * a * env * std::sin(w * j)); if (j >= na) env *= std::exp(k); }
}
void gNote(std::vector<float>& o, int inst, double f, double t, double dur, double vel) {
  const double v = vel * .16 * 1.6;
  if (inst == 0) { static const double P[4][2] = {{1, 1}, {2, .42}, {3, .18}, {4, .08}}; for (auto& h : P) addSine(o, t, f * h[0], std::min(4.0, dur * 2.2) / h[0], v * h[1], .008); }
  else if (inst == 1) { static const double P[3][2] = {{1, 1}, {2.76, .35}, {5.4, .12}}; for (auto& h : P) addSine(o, t, f * h[0], 4 / h[0], v * .7 * h[1], .01); }
  else {   // pluck: a triangle through a closing lowpass
    const size_t i0 = (size_t)(t * SR), n = (size_t)(.65 * SR); Lp lp; double ph = 0; const double dt = f / SR;
    for (size_t j = 0; j < n && i0 + j < o.size(); j++) { const double u = (double)j / n; if ((j & 31) == 0) lp.set(f * 8 * std::pow(1.5 / 8, u), 1); ph += dt; ph -= std::floor(ph);
      const double s = 1 - 4 * std::fabs(ph - .5); const double a = j < 220 ? j / 220.0 : std::exp(std::log(1e-4) * (j - 220.0) / (.6 * SR)); o[i0 + j] += (float)(lp.run(s) * v * .9 * a); } }
}
void gPad(std::vector<float>& o, const std::vector<double>& fs, double t, double dur, double lvl) {
  const size_t i0 = (size_t)(t * SR), n = (size_t)((dur + .1) * SR); const double peak = .012 * lvl * 1.6;
  for (double f0 : fs) for (double cents : {-4.0, 4.0}) { const double f = f0 * std::pow(2.0, cents / 1200), dt = f / SR; double ph = std::fmod(f0 * 7.31, 1.0); Lp lp; lp.set(900, .7);
    for (size_t j = 0; j < n && i0 + j < o.size(); j++) { const double u = (double)j / SR; const double a = u < dur * .4 ? u / (dur * .4) : u < dur * .8 ? 1 : std::max(0.0, 1 - (u - dur * .8) / (dur * .6));
      ph += dt; ph -= std::floor(ph); o[i0 + j] += (float)(lp.run(2 * ph - 1) * peak * a); } }
}
// a whole piece, from its seed: the same scheduler as the original (eighth notes, a slight swing), then the echo
std::vector<float> renderPiece(int key, uint32_t seed, double len) {
  const Piece& P0 = PIECES[key]; std::mt19937 rng(seed); std::uniform_real_distribution<double> U(0, 1);
  std::vector<float> o((size_t)((len + 6) * SR), 0.f); const double sp = 60 / P0.bpm / 2; double t = .3; int mel = (int)P0.scale.size() * 2;
  for (int s = 0; t < len; s++) {
    const int bar = s / 8; const auto& ch = P0.prog[bar % P0.prog.size()]; const int R = P0.root;
    if (s % 16 == 0) { gPad(o, {noteHz(R + ch[0]), noteHz(R + ch[1]), noteHz(R + ch[2])}, t, sp * 16, P0.pad * 3); if (P0.bass) gNote(o, P0.bass == 2 ? 2 : 0, noteHz(R + ch[0] - 12), t, sp * 8, .9); }
    if (P0.bass == 2 && s % 4 == 2) gNote(o, 2, noteHz(R + ch[0] - 12 + (s % 8 == 6 ? 7 : 0)), t, sp * 2, .55);
    if (P0.arp && (P0.arp == 2 || s % 2 == 0)) { const int k = ch[(s >> (P0.arp == 2 ? 0 : 1)) % 3]; gNote(o, P0.inst, noteHz(R + 12 * P0.oct + k - 12), t, sp * 3, .5); }
    if (U(rng) < P0.dens * (s % 2 == 0 ? 1 : .45)) { static const int step[7] = {-2, -1, -1, 1, 1, 2, 0}; const int nsc = (int)P0.scale.size(); mel = std::clamp(mel + step[(int)(U(rng) * 7) % 7], 0, nsc * 3 - 1);
      const int n = R + 12 * P0.oct + P0.scale[mel % nsc] + 12 * (mel / nsc); gNote(o, P0.inst, noteHz(n), t, sp * (2 + U(rng) * 4), .75 + U(rng) * .25); }
    t += sp * (1 + (s % 2 == 0 ? .04 : -.04)); }
  // the echo (0.3 s, feedback 0.45, mix 0.4), a gentle fade at both ends, and a soft limit
  const size_t D = (size_t)(.3 * SR); std::vector<float> e(o.size(), 0.f);
  for (size_t i = D; i < o.size(); i++) e[i] = o[i - D] + .45f * e[i - D];
  const size_t fi = SR / 2, fo = (size_t)(4 * SR);
  for (size_t i = 0; i < o.size(); i++) { double x = o[i] + .4 * e[i]; if (i < fi) x *= (double)i / fi; if (i + fo > o.size()) x *= (double)(o.size() - i) / fo; o[i] = (float)std::tanh(x * 1.1); }
  return o;
}
}  // namespace
AudioVol g_audioVol;
struct MusicState { std::future<std::vector<float>> job; int key = -1, h = 0; double next = 50, nowT = 0, len = 0; std::string now; std::deque<double> places; float vm = -1, vs = -1, va = -1; };
void Life::musicPlace() { if (!mus_) return; mus_->places.push_back(musClock_); if (mus_->places.size() > 40) mus_->places.pop_front(); }
int Life::musicCtx(const LifeIO& io) {
  if (driving() || (inCar() && std::fabs(cars[drivingCar].sp) > 3)) return PC_DRIVE;
  const int cx = (int)std::floor(io.pos.x / C), cz = (int)std::floor(io.pos.z / C), cy = (int)std::floor((io.pos.y + 1.8) / C); int solid = 0;
  for (int k = 1; k <= 60 && solid < 6; k++) if (W.solidCell(cx, cy + k, cz)) solid++;
  if (solid >= 6 && io.pos.y < WATER - 2) return PC_CAVE;
  int n = 0; for (double t : mus_->places) n += musClock_ - t < 45; if (n >= 8) return PC_BUILD;
  const int wy = (int)std::floor((WATER - .1) / C); for (auto o : {glm::dvec2(6, 0), glm::dvec2(-6, 0), glm::dvec2(0, 6), glm::dvec2(0, -6)}) if (W.waterAt((int)std::floor((io.pos.x + o.x) / C), wy, (int)std::floor((io.pos.z + o.y) / C))) return PC_SEA;
  if (tod < .23 || tod > .77) return PC_NIGHT; return PC_DAY;
}
void Life::musicTick(double dt, const LifeIO& io) {
  if (!au_) return; if (!mus_) mus_ = std::make_shared<MusicState>(); MusicState& M = *mus_; musClock_ += dt;
  if (M.vm != g_audioVol.music || M.vs != g_audioVol.sfx || M.va != g_audioVol.master) { M.vm = g_audioVol.music; M.vs = g_audioVol.sfx; M.va = g_audioVol.master; au_->setVolume("music", M.vm * .75f); au_->setVolume("sfx", M.vs); au_->setVolume("master", M.va); }
  if (M.nowT > 0) M.nowT -= dt;
  if (M.job.valid()) { if (M.job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) { auto s = M.job.get();
      if (const char* dump = std::getenv("BLOCKI_MUSWAV")) if (FILE* fp = std::fopen(dump, "wb")) {   // tests: the piece as a .wav
        const uint32_t n = (uint32_t)s.size(), bytes = n * 2; auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, fp); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, fp); };
        std::fwrite("RIFF", 1, 4, fp); u32(36 + bytes); std::fwrite("WAVEfmt ", 1, 8, fp); u32(16); u16(1); u16(1); u32(SR); u32(SR * 2); u16(2); u16(16); std::fwrite("data", 1, 4, fp); u32(bytes);
        for (float x : s) u16((uint16_t)(int16_t)std::lround(std::clamp(x, -1.f, 1.f) * 32767)); std::fclose(fp); } M.h = au_->playSamples(std::move(s), 1, SR, json{{"bus", "music"}, {"volume", 1}}); M.nowT = 5; } return; }
  if (M.h && au_->playing(M.h)) return; M.h = 0;
  if (g_audioVol.music <= .001f) return;
  M.next -= dt; if (M.next > 0) return; M.next = 150 + (double)(rng_() % 1500) / 10;
  M.key = musicCtx(io); M.now = PIECES[M.key].n; M.len = 70 + (double)(rng_() % 400) / 10; const int key = M.key; const uint32_t seed = (uint32_t)rng_(); const double len = M.len;
  M.job = std::async(std::launch::async, [key, seed, len]() { return renderPiece(key, seed, len); });
}
void Life::musicNow() { if (!mus_) mus_ = std::make_shared<MusicState>(); if (mus_->h) { if (au_) au_->stop(mus_->h, 1); mus_->h = 0; } mus_->next = 0; }
std::string Life::musicInfo() const { if (!mus_) return "none"; char b[200]; std::snprintf(b, sizeof b, "%s · %.0f s · rendering %d · playing %d", mus_->now.c_str(), mus_->len, (int)mus_->job.valid(), mus_->h && au_ && au_->playing(mus_->h) ? 1 : 0); return b; }
// the piece's name, bottom-left for a few seconds as it starts (the original's ♪ label)
void Life::musicHud(ImDrawList* dl, const ImVec2& S, float u) {
  if (!mus_ || mus_->nowT <= 0) return; ImFont* f = bodyFont(); const std::string t = pge::visualText(mus_->now); const float a = (float)std::min(1.0, mus_->nowT); const float fs = 18 * u; const ImVec2 sz = f->CalcTextSizeA(fs, 1e9f, 0, t.c_str());
  const ImVec2 p(16 * u, S.y - 96 * u - sz.y); const float nw = 18 * u; dl->AddRectFilled(p, {p.x + sz.x + 30 * u + nw, p.y + sz.y + 12 * u}, IM_COL32(0, 0, 0, (int)(77 * a)), 8 * u);
  const ImU32 col = IM_COL32(255, 255, 255, (int)(217 * a)); const float hy = p.y + 6 * u + sz.y * .78f, hx = p.x + 14 * u;   // a note (the font has no ♪): its head, stem and flag
  dl->AddCircleFilled({hx, hy}, 4 * u, col); dl->AddLine({hx + 3.6f * u, hy}, {hx + 3.6f * u, hy - sz.y * .7f}, col, 1.6f * u); dl->AddLine({hx + 3.6f * u, hy - sz.y * .7f}, {hx + 9 * u, hy - sz.y * .45f}, col, 1.6f * u);
  dl->AddText(f, fs, {p.x + 12 * u + nw, p.y + 6 * u}, col, t.c_str());
}
// ---- the zombies' voices (the original's zVoice): a groan while they wander, a scream when they see you, a snarl as they
// bite, a yelp when hit, a dying moan, the boomer's hiss — each kind with its own pitch (runners high, brutes deep)
void Life::zVoice(const Mob& m, int kind) {
  if (!au_ || (!isZombie(m.kind) && m.kind != MK_JINN)) return; if (m.kind == MK_JINN) { jinnWhisper(m, kind == 1 || kind == 2); return; }   // the jinn only whispers
  std::uniform_real_distribution<float> U(0, 1); auto r = [&]() { return U(rng_); };
  const float pit = m.kind == MK_RUNNER ? 1.5f : m.kind == MK_BRUTE ? .62f : m.kind == MK_BOOMER ? .85f : m.kind == MK_CRAWLER ? 1.15f : m.kind == MK_ARCHER ? 1.1f : 1.f;
  auto tone = [](float f0, float f1, float dur, float g, const char* w, float lp, float q, float a, float rel, float st = 0) {
    json v = {{"type", w}, {"freq", {f0, f1}}, {"start", st}, {"length", dur}, {"volume", g}, {"gain", {{"attack", a}, {"decay", std::max(.01f, dur - a - rel)}, {"sustain", .6}, {"release", rel}}}}; if (lp > 0) v["filter"] = {{"type", "lowpass"}, {"freq", lp}, {"q", q}}; return v; };
  auto noise = [](float f, float q, float dur, float g, const char* w, float st = 0) { return json{{"type", w}, {"start", st}, {"length", dur}, {"volume", g}, {"filter", {{"type", "bandpass"}, {"freq", f}, {"q", q}}}, {"gain", {{"attack", .02}, {"decay", dur * .8f}, {"sustain", 0}}}}; };
  json V = json::array();
  if (kind == 0) { const float f = (62 + r() * 22) * pit; V.push_back(tone(f, f * (.7f + r() * .2f), 1.1f + r() * .9f, .34f, "sawtooth", 820 * pit, 5, .12f, .5f)); V.push_back(noise(420 * pit, .7f, 1.2f, .07f * 4, "brown")); }
  else if (kind == 1) { const float f = (210 + r() * 80) * pit; V.push_back(tone(f, f * .55f, .75f, .36f, "sawtooth", 2400, 4, .02f, .3f)); V.push_back(noise(2400, .6f, .6f, .12f, "noise")); }
  else if (kind == 2) { const float f = (120 + r() * 40) * pit; V.push_back(tone(f, f * .6f, .32f, .32f, "sawtooth", 1400, 4, .01f, .15f)); V.push_back(noise(900, .5f, .2f, .1f, "noise", .12f)); }
  else if (kind == 3) { const float f = (160 + r() * 60) * pit; V.push_back(tone(f, f * .7f, .28f, .3f, "square", 900, 1, .005f, .12f)); }
  else if (kind == 4) { const float f = 90 * pit; V.push_back(tone(f, f * .4f, 1.1f, .3f, "sawtooth", 700, 1, .02f, .6f)); V.push_back(noise(300, 1.2f, .9f, .12f * 4, "brown")); }
  else { V.push_back(noise(3200, .6f, 1, .18f, "noise")); V.push_back(tone(300, 900, 1, .15f, "sawtooth", 0, 1, .02f, .2f)); }
  const glm::vec3 rp = relA(m.p + glm::dvec3(0, 1.5, 0)); au_->playDef(json{{"voices", V}}, json{{"volume", 1.3}, {"position", {{"x", rp.x}, {"y", rp.y}, {"z", rp.z}}}, {"minDistance", 2}, {"maxDistance", 60}, {"rolloff", 1}});
}
}  // namespace blocki
