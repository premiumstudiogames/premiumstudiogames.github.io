#include "sound.h"
#include "audio.h"
#include <nlohmann/json.hpp>
#include <cmath>
#include <random>
#include <vector>
#include <algorithm>
#include <functional>

namespace tlr {
namespace {
constexpr int SR = 44100; constexpr float PI2 = 6.2831853f;
std::mt19937 rng(1999);
float frand() { return std::uniform_real_distribution<float>(-1, 1)(rng); }
// a big hall's echo: a few delays feeding back, darker each time (the mall is mostly stone and glass)
void hall(std::vector<float>& s, float wet, float size) {
  const int taps[6] = {(int)(SR * .031f * size), (int)(SR * .047f * size), (int)(SR * .071f * size), (int)(SR * .113f * size), (int)(SR * .167f * size), (int)(SR * .241f * size)};
  std::vector<float> o(s.size() + SR * 3 * size, 0.f); for (size_t i = 0; i < s.size(); i++) o[i] = s[i];
  for (int k = 0; k < 6; k++) { float lp = 0; const float g = .52f - k * .04f; for (size_t i = taps[k]; i < o.size(); i++) { lp += (o[i - taps[k]] - lp) * .35f; o[i] += lp * g * wet * .55f; } }
  float peak = 1e-6f; for (float v : o) peak = std::max(peak, std::fabs(v)); if (peak > 1) for (float& v : o) v /= peak;
  size_t n = o.size(); while (n > s.size() && std::fabs(o[n - 1]) < 1e-4f) n--; o.resize(n); s.swap(o); }
std::vector<float> render(float sec, const std::function<float(float, int)>& f) { std::vector<float> s((size_t)(sec * SR)); for (size_t i = 0; i < s.size(); i++) s[i] = f(i / (float)SR, (int)i); return s; }
struct Lp { float y = 0; float operator()(float x, float k) { y += (x - y) * k; return y; } };
}  // namespace

Sound::Sound() = default;
Sound::~Sound() = default;
bool Sound::init() {
  au_ = std::make_unique<pge::Audio>(false); if (!au_->ok()) { au_.reset(); return false; }
  // the building at night: mains hum with its harmonics, slowly swelling air in the ducts, a deep rumble (a 24 s loop)
  { Lp a, b, c; std::vector<float> s = render(24, [&](float t, int) { const float hum = std::sin(PI2 * 50 * t) * .05f + std::sin(PI2 * 100 * t) * .03f + std::sin(PI2 * 150 * t) * .012f;
        const float air = b(a(frand(), .02f), .05f) * (1.2f + .6f * std::sin(PI2 * t / 24 * 3)); const float rum = c(frand(), .003f) * 3.f;
        return (hum * (.7f + .3f * std::sin(PI2 * t / 8)) + air * .9f + rum) * .55f; });
    const int fade = SR / 2; for (int i = 0; i < fade; i++) { const float k = i / (float)fade; s[i] = s[i] * k + s[s.size() - fade + i] * (1 - k); } s.resize(s.size() - fade);
    au_->makeSamples("amb", s, 1, SR); }
  // the fridges' compressors: a low hum with a rattle now and then (a 4 s loop)
  { Lp a; std::vector<float> s = render(4, [&](float t, int) { return (std::sin(PI2 * 60 * t) * .22f + std::sin(PI2 * 120 * t) * .12f + a(frand(), .05f) * .35f + (std::fmod(t * 2.5f, 1.f) < .03f ? frand() * .15f : 0)) * .5f; });
    au_->makeSamples("fridge", s, 1, SR); }
  // the dark: when the power goes, a deep empty drone (the building holding its breath)
  { Lp a; std::vector<float> s = render(12, [&](float t, int) { return (std::sin(PI2 * 33 * t) * .25f + a(frand(), .006f) * 2.5f) * (.7f + .3f * std::sin(PI2 * t / 12)); }); au_->makeSamples("dark", s, 1, SR); }
  // the door's chime (ding-dong), the register's beep, the phone's ring (two bursts), the breaker, the power dying, a clock bell
  { std::vector<float> s = render(1.6f, [&](float t, int) { auto tone = [&](float f, float a) { const float u = t - a; return u > 0 ? (std::sin(PI2 * f * u) + .3f * std::sin(PI2 * f * 2.76f * u)) * std::exp(-u * 3) : 0.f; }; return (tone(659.3f, 0) + tone(523.3f, .42f)) * .3f; });
    hall(s, .3f, .5f); au_->makeSamples("chime", s, 1, SR); }
  { std::vector<float> s = render(.16f, [&](float t, int) { return std::sin(PI2 * 1800 * t) * (t < .12f ? 1.f : std::exp(-(t - .12f) * 80)) * .28f; }); au_->makeSamples("beep", s, 1, SR); }
  { std::vector<float> s = render(3, [&](float t, int) { const float on = (t < .4f || (t > .6f && t < 1.f)) ? 1.f : 0.f; return on * (std::sin(PI2 * 440 * t) + std::sin(PI2 * 480 * t)) * (std::fmod(t * 20, 1.f) < .5f ? 1.f : .6f) * .18f; }); au_->makeSamples("ring", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(.5f, [&](float t, int) { return (lp(frand(), .3f) * std::exp(-t * 30) * 1.4f + std::sin(PI2 * 80 * t) * std::exp(-t * 12) * .8f + (t > .08f && t < .1f ? frand() : 0)) * .7f; }); hall(s, .3f, .6f); au_->makeSamples("breaker", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(2.2f, [&](float t, int) { const float f0 = 120 * std::exp(-t * 1.2f) + 20; return (std::sin(PI2 * f0 * t) * .5f + lp(frand(), .1f) * .6f * std::exp(-t * 2)) * std::exp(-t * .9f) * .8f; }); hall(s, .5f, .8f); au_->makeSamples("powerdown", s, 1, SR); }
  { std::vector<float> s = render(4, [&](float t, int) { float v = 0; for (int h = 1; h < 7; h++) v += std::sin(PI2 * 196 * h * (1 + h * .002f) * t) * std::exp(-t * (.6f + h * .4f)) / h; return v * .35f; }); hall(s, .6f, 1.2f); au_->makeSamples("bell", s, 1, SR); }
  // knocking on a metal door (three heavy knocks), small knuckles on glass, a whisper, the sliding doors
  { std::vector<float> s = render(1.4f, [&](float t, int) { float v = 0; for (float a : {0.f, .32f, .64f}) { const float u = t - a; if (u > 0) v += (std::sin(PI2 * 110 * u) * .8f + std::sin(PI2 * 237 * u) * .3f + frand() * .4f) * std::exp(-u * 22); } return v * .8f; }); hall(s, .5f, .8f); au_->makeSamples("bang", s, 1, SR); }
  { std::vector<float> s = render(1.f, [&](float t, int) { float v = 0; for (float a : {0.f, .25f, .5f}) { const float u = t - a; if (u > 0) v += (std::sin(PI2 * 2100 * u) * .4f + frand() * .6f) * std::exp(-u * 90); } return v * .45f; }); au_->makeSamples("tap", s, 1, SR); }
  { Lp lp, hp; std::vector<float> s = render(2.6f, [&](float t, int) { const float n = frand(); const float b = n - hp(n, .5f); const float syl = std::max(0.f, std::sin(PI2 * 3.1f * t)) * std::max(0.f, std::sin(3.14159f * t / 2.6f)); return lp(b, .6f) * syl * .5f; }); hall(s, .6f, .9f); au_->makeSamples("whisper", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(.9f, [&](float t, int) { return lp(frand(), .08f) * std::sin(3.14159f * t / .9f) * .6f + std::sin(PI2 * 70 * t) * std::sin(3.14159f * t / .9f) * .08f; }); au_->makeSamples("swoosh", s, 1, SR); }
  // the lift music (the call in the intro): a music box tune, slow, a little out of tune, warped like an old cassette (16 s)
  { const int notes[16] = {0, 4, 7, 11, 9, 7, 4, 2, 0, 2, 4, 7, 5, 4, 2, -1}; Lp lp;
    std::vector<float> s = render(16, [&](float t, int) { const int n = (int)(t / 1.f) % 16; const float lt = std::fmod(t, 1.f); if (notes[n] < 0) return lp(0, .2f) * .3f;
        const float wow = 1 + .006f * std::sin(PI2 * .7f * t) + .003f * std::sin(PI2 * 5.3f * t); const float fq = 523.25f * std::pow(2.f, notes[n] / 12.f) * wow * .995f;
        const float env = std::exp(-lt * 3.2f); const float v = (std::sin(PI2 * fq * t) + .35f * std::sin(PI2 * fq * 2.01f * t) + .12f * std::sin(PI2 * fq * 3.98f * t)) * env;
        return lp(v, .25f) * .32f; });
    hall(s, .9f, 1.4f); s.resize(16 * SR); au_->makeSamples("muzak", s, 1, SR); }
  // footsteps: a hard heel on polished stone (and on ceramic in the shops), each with the hall's echo
  for (int v = 0; v < 4; v++) for (int shop = 0; shop < 2; shop++) { Lp hp, lp2; const float pitch = 1 + v * .07f + shop * .25f;
    std::vector<float> s = render(.14f, [&](float t, int) { const float e = std::exp(-t * 60 * pitch), thump = std::sin(PI2 * 95 * pitch * t) * std::exp(-t * 35);
        const float n = frand(); const float hi = n - hp(n, .3f); return (hi * e * .9f + lp2(n, .2f) * e * .5f + thump * .5f) * .8f; });
    hall(s, shop ? .2f : .3f, shop ? .4f : .5f); au_->makeSamples("step" + std::to_string(v) + (shop ? "s" : ""), s, 1, SR); }
  { std::vector<float> s = render(.06f, [&](float t, int) { return (frand() * std::exp(-t * 200) + std::sin(PI2 * 2400 * t) * std::exp(-t * 120) * .5f) * .5f; }); au_->makeSamples("click", s, 1, SR); }
  { std::vector<float> s = render(.35f, [&](float t, int) { const float a = t < .05f ? 1 : 0, b = (t > .18f && t < .22f) ? 1 : 0; return (frand() * (a + b) * .5f + std::sin(PI2 * 180 * t) * std::exp(-t * 18) * .3f) * std::exp(-t * 5); });
    hall(s, .4f, .8f); au_->makeSamples("pickTape", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(.4f, [&](float t, int) { return lp(frand(), .25f) * (std::sin(PI2 * t / .4f * .5f)) * .6f; }); au_->makeSamples("pick", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(3, [&](float t, int) { return (frand() * .25f + lp(frand(), .05f) * .6f) * (.8f + .2f * std::sin(PI2 * 60 * t)); }); au_->makeSamples("hiss", s, 1, SR); }
  // a scare: a low hit and a screech of static
  { Lp lp; std::vector<float> s = render(1.6f, [&](float t, int) { const float hit = std::sin(PI2 * (55 - t * 20) * t) * std::exp(-t * 2.5f), st = frand() * std::exp(-t * 3) * (std::fmod(t * 30, 1.f) < .6f ? 1 : .2f);
        return (hit * .9f + lp(st, .5f) * .5f) * .8f; });
    hall(s, .7f, 1.3f); au_->makeSamples("sting", s, 1, SR); }
  // far-off things: a metal creak, a knock, a door, a voice-like moan in the ducts
  { Lp lp; std::vector<float> s = render(2.4f, [&](float t, int) { const float f0 = 240 + 120 * std::sin(PI2 * .6f * t) + 40 * std::sin(PI2 * 7 * t); return lp(std::sin(PI2 * f0 * t) * (frand() * .3f + .7f), .15f) * std::sin(3.14159f * t / 2.4f) * .45f; });
    hall(s, .9f, 1.6f); au_->makeSamples("creak", s, 1, SR); }
  { std::vector<float> s = render(.5f, [&](float t, int) { return (std::sin(PI2 * 70 * t) * std::exp(-t * 14) + frand() * std::exp(-t * 40) * .4f) * .9f; }); hall(s, 1, 1.8f); au_->makeSamples("knock", s, 1, SR); }
  { Lp lp, lp2; std::vector<float> s = render(4, [&](float t, int) { const float f0 = 140 + 30 * std::sin(PI2 * .3f * t); return lp2(lp(frand(), .02f) * 6 * (.5f + .5f * std::sin(PI2 * f0 * t)), .3f) * std::sin(3.14159f * t / 4) * .35f; });
    hall(s, 1, 1.8f); au_->makeSamples("moan", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(20, [&](float t, int) { return (std::sin(PI2 * 41.2f * t) * .3f + std::sin(PI2 * 61.7f * t + std::sin(PI2 * .05f * t) * 2) * .2f + lp(frand(), .004f) * 2) * (.6f + .4f * std::sin(PI2 * t / 20)); });
    au_->makeSamples("menu", s, 1, SR); }
  { std::vector<float> s = render(.05f, [&](float t, int) { return std::sin(PI2 * 900 * t) * std::exp(-t * 90) * .25f; }); au_->makeSamples("ui", s, 1, SR); }
  // guns: a sharp crack with a thump and the hall's long echo (the pistol), a deeper boom (the shotgun); the mechanisms
  for (int g = 0; g < 2; g++) { Lp lp, lp2, hp; const float k = g ? .6f : 1;
    std::vector<float> s = render(g ? .5f : .35f, [&](float t, int) { const float crack = frand() * std::exp(-t * (g ? 45 : 90)), boom = std::sin(PI2 * (g ? 52 : 78) * t * (1 - t * .8f)) * std::exp(-t * (g ? 9 : 16));
        const float n = frand(); const float hi = n - hp(n, .4f); return std::clamp((hi * std::exp(-t * 140) * 1.3f + lp(crack, .35f * k) * 1.6f + boom * 1.1f) * 1.2f, -1.f, 1.f); });
    hall(s, 1.f, g ? 2.f : 1.7f); au_->makeSamples(g ? "shotgun" : "pistol", s, 1, SR); }
  { std::vector<float> s = render(.06f, [&](float t, int) { return (frand() * std::exp(-t * 300) + std::sin(PI2 * 3200 * t) * std::exp(-t * 200) * .4f) * .6f; }); hall(s, .2f, .5f); au_->makeSamples("dry", s, 1, SR); }
  auto mech = [&](const char* n, std::vector<std::pair<float, float>> hits) { std::vector<float> s = render(hits.back().first + .15f, [&](float t, int) { float v = 0; for (auto& [at, f0] : hits) if (t > at) { const float u = t - at; v += (frand() * .7f + std::sin(PI2 * f0 * u) * .5f) * std::exp(-u * 70); } return v * .5f; }); hall(s, .25f, .5f); au_->makeSamples(n, s, 1, SR); };
  mech("magout", {{0, 900}, {.05f, 600}}); mech("magin", {{0, 700}, {.07f, 1400}}); mech("slide", {{0, 1100}, {.12f, 1500}}); mech("pump", {{0, 500}, {.18f, 800}}); mech("shellin", {{0, 1200}});
  { std::vector<float> s = render(.25f, [&](float t, int) { return (std::sin(PI2 * 4200 * t) * .5f + std::sin(PI2 * 6100 * t) * .3f) * std::exp(-t * 30) * .35f; }); hall(s, .3f, .6f); au_->makeSamples("clink", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(.18f, [&](float t, int) { return lp(frand(), .15f) * std::exp(-t * 25) * 1.2f + std::sin(PI2 * 90 * t) * std::exp(-t * 30) * .5f; }); au_->makeSamples("flesh", s, 1, SR); }
  // the shadows: a wet groan, a scream when they find you, a hit, falling
  { Lp lp, lp2; std::vector<float> s = render(1.6f, [&](float t, int) { const float f0 = 95 + 25 * std::sin(PI2 * 1.3f * t); const float v = std::sin(PI2 * f0 * t) * (.6f + .4f * std::sin(PI2 * 7 * t)) + lp(frand(), .08f) * 1.5f;
        return lp2(v, .2f) * std::sin(3.14159f * t / 1.6f) * .6f; }); hall(s, .7f, 1.2f); au_->makeSamples("groan", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(1.1f, [&](float t, int) { const float f0 = 420 + 300 * std::sin(PI2 * .9f * t) + 60 * frand(); return lp(std::sin(PI2 * f0 * t) * .7f + frand() * .5f, .3f) * std::min(1.f, t * 8) * std::exp(-t * 1.6f) * .7f; });
    hall(s, .9f, 1.5f); au_->makeSamples("scream", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(.35f, [&](float t, int) { return (lp(frand(), .2f) * 1.4f + std::sin(PI2 * 70 * t)) * std::exp(-t * 14) * .8f; }); hall(s, .4f, .8f); au_->makeSamples("swing", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(.7f, [&](float t, int) { return (lp(frand(), .1f) * 1.5f + std::sin(PI2 * 55 * t) * .8f) * std::exp(-t * 6) * .8f; }); hall(s, .8f, 1.2f); au_->makeSamples("fall", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(.45f, [&](float t, int) { const float f0 = 180 - 60 * t; return lp(std::sin(PI2 * f0 * t) + frand() * .4f, .3f) * std::exp(-t * 6) * .6f; }); au_->makeSamples("hurt", s, 1, SR); }
  for (int v = 0; v < 2; v++) { Lp lp; std::vector<float> s = render(.2f, [&](float t, int) { return (lp(frand(), .25f) * 1.2f + std::sin(PI2 * 60 * t) * .6f) * std::exp(-t * 30); }); hall(s, .7f, 1.2f); au_->makeSamples(v ? "estep1" : "estep0", s, 1, SR); }
  // the siren (the mall changes), the heartbeat, breathing, the bandage, doors
  { std::vector<float> s = render(6, [&](float t, int) { const float f0 = 480 + 260 * (.5f - .5f * std::cos(PI2 * t / 6 * 2)); return (std::sin(PI2 * f0 * t) * .6f + std::sin(PI2 * f0 * 2.01f * t) * .2f) * .5f; });
    hall(s, .8f, 2.f); s.resize(6 * SR); au_->makeSamples("siren", s, 1, SR); }
  { std::vector<float> s = render(1, [&](float t, int) { auto beat = [&](float a) { const float u = t - a; return u > 0 ? std::sin(PI2 * 48 * u) * std::exp(-u * 18) : 0.f; }; return (beat(0) + beat(.28f) * .7f) * .9f; }); au_->makeSamples("heart", s, 1, SR); }
  { Lp lp, lp2; std::vector<float> s = render(2.4f, [&](float t, int) { const float ph = std::fmod(t, 1.2f) / 1.2f; const float env = ph < .45f ? std::sin(3.14159f * ph / .45f) : std::sin(3.14159f * (ph - .45f) / .55f) * .7f; return lp2(lp(frand(), .12f), .3f) * env * .5f; });
    au_->makeSamples("breath", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(1.8f, [&](float t, int) { return lp(frand(), .4f) * (std::fmod(t * 6, 1.f) < .4f ? 1 : .2f) * .3f * std::sin(3.14159f * t / 1.8f); }); au_->makeSamples("bandage", s, 1, SR); }
  { Lp lp; std::vector<float> s = render(1.2f, [&](float t, int) { const float f0 = 160 + 90 * std::sin(PI2 * .8f * t); return (lp(std::sin(PI2 * f0 * t), .2f) * .5f + (t < .08f ? frand() * .6f : 0)) * std::exp(-t * 2.2f); }); hall(s, .5f, 1); au_->makeSamples("door", s, 1, SR); }
  return true; }

void Sound::play(const std::string& n, float vol, const glm::vec3* at, float pitch) { if (!au_) return; nlohmann::json o = {{"volume", vol}, {"bus", "sfx"}, {"pitch", pitch}};
  if (at) { o["position"] = {at->x, at->y, at->z}; o["minDistance"] = 2; o["maxDistance"] = 70; } au_->play(n, o); }
void Sound::siren(bool on) { if (!au_) return; if (on && !siren_) siren_ = au_->play("siren", {{"loop", true}, {"volume", .55f}, {"bus", "amb"}, {"fadeIn", 1.5f}}); if (!on && siren_) { au_->stop(siren_, 3); siren_ = 0; } }
void Sound::heart(float k) { if (!au_) return; if (k > .02f && !heart_) heart_ = au_->play("heart", {{"loop", true}, {"volume", 0}, {"bus", "sfx"}}); if (heart_) { au_->set(heart_, {{"volume", std::clamp(k, 0.f, 1.f) * .8f}, {"pitch", 1 + k * .5f}}); if (k <= .02f) { au_->stop(heart_, .5f); heart_ = 0; } } }
void Sound::breath(float k) { if (!au_) return; if (k > .02f && !breath_) breath_ = au_->play("breath", {{"loop", true}, {"volume", 0}, {"bus", "sfx"}}); if (breath_) { au_->set(breath_, {{"volume", std::clamp(k, 0.f, 1.f) * .5f}}); if (k <= .02f) { au_->stop(breath_, .5f); breath_ = 0; } } }

void Sound::volume(float m) { if (au_) au_->setVolume("master", m); }
void Sound::tick(float dt, const glm::vec3& ear, const glm::vec3& fwd, bool inGame, bool power) {
  if (!au_) return; t_ += dt;
  if (inGame) {
    if (power) { if (!amb_) amb_ = au_->play("amb", {{"loop", true}, {"volume", .4f}, {"bus", "amb"}, {"fadeIn", 1}});
      if (!muzak_) muzak_ = au_->play("muzak", {{"loop", true}, {"volume", .35f}, {"bus", "amb"}, {"position", {7.4f, 2.f, 4.f}}, {"minDistance", 2}, {"maxDistance", 30}, {"rolloff", 1.4f}});
      if (!esc_) esc_ = au_->play("fridge", {{"loop", true}, {"volume", .5f}, {"bus", "amb"}, {"position", {-7.4f, 1.f, -1.4f}}, {"minDistance", 2}, {"maxDistance", 22}});
      if (dark_) { au_->stop(dark_, 1); dark_ = 0; } }
    else { if (amb_) { au_->stop(amb_, .2f); amb_ = 0; } if (muzak_) { au_->stop(muzak_, .3f); muzak_ = 0; } if (esc_) { au_->stop(esc_, .3f); esc_ = 0; }
      if (!dark_) dark_ = au_->play("dark", {{"loop", true}, {"volume", .6f}, {"bus", "amb"}, {"fadeIn", 1.5f}}); }
    nextCreak_ -= dt; if (nextCreak_ <= 0) { nextCreak_ = 14 + (frand() + 1) * 12; static const char* W[3] = {"creak", "knock", "moan"}; const int w = (int)((frand() + 1) * 1.5f) % 3;
      const float a = frand() * 3.14159f, d = 10 + (frand() + 1) * 8; au_->play(W[w], {{"volume", .45f}, {"bus", "amb"}, {"position", {ear.x + std::cos(a) * d, ear.y + 1, ear.z + std::sin(a) * d}}, {"minDistance", 4}, {"maxDistance", 60}}); } }
  else { if (amb_) { au_->stop(amb_, 1); amb_ = 0; } if (muzak_) { au_->stop(muzak_, 1); muzak_ = 0; } if (esc_) { au_->stop(esc_, .3f); esc_ = 0; } if (dark_) { au_->stop(dark_, .5f); dark_ = 0; } ring(false); }
  au_->update(ear, fwd, nullptr); }
void Sound::ring(bool on, const glm::vec3* at) { if (!au_) return; if (on && !ring_) { nlohmann::json o = {{"loop", true}, {"volume", .7f}, {"bus", "sfx"}}; if (at) { o["position"] = {at->x, at->y, at->z}; o["minDistance"] = 2; o["maxDistance"] = 40; } ring_ = au_->play("ring", o); } if (!on && ring_) { au_->stop(ring_, .05f); ring_ = 0; } }
void Sound::step(float speed, bool shop) { if (!au_) return; const std::string n = "step" + std::to_string(stepN_++ % 4) + (shop ? "s" : ""); au_->play(n, {{"volume", std::clamp(.25f + speed * .09f, .2f, .85f)}, {"pitch", 1 + frand() * .05f}, {"bus", "sfx"}}); }
void Sound::click() { if (au_) au_->play("click", {{"volume", .5f}, {"bus", "sfx"}}); }
void Sound::pickup(int type) { if (au_) au_->play(type == 0 ? "pickTape" : "pick", {{"volume", .7f}, {"bus", "sfx"}}); }
void Sound::tapeStart() { if (au_ && !tape_) tape_ = au_->play("hiss", {{"loop", true}, {"volume", .22f}, {"bus", "sfx"}, {"fadeIn", .3f}}); }
void Sound::tapeStop() { if (au_ && tape_) { au_->stop(tape_, .3f); tape_ = 0; } }
void Sound::sting() { if (au_) au_->play("sting", {{"volume", .8f}, {"bus", "sfx"}}); }
void Sound::menu(bool on) { if (!au_) return; if (on && !menu_) menu_ = au_->play("menu", {{"loop", true}, {"volume", .5f}, {"bus", "amb"}, {"fadeIn", 2}}); if (!on && menu_) { au_->stop(menu_, 1.5f); menu_ = 0; } }
void Sound::uiMove() { if (au_) au_->play("ui", {{"volume", .4f}, {"bus", "sfx"}}); }
}  // namespace tlr
