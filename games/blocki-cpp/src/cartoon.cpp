#include "cartoon.h"
#include "audio.h"
#include <cstdio>
#include <cstring>
#include <fstream>
#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h"
namespace blocki {
struct Cartoon::Dec { std::vector<uint8_t> vid, aud; plm_buffer_t* vb = nullptr; plm_video_t* v = nullptr; double fps = 24;
  ~Dec() { if (v) plm_video_destroy(v); } };
Cartoon::Cartoon() = default;
Cartoon::~Cartoon() { if (th_.joinable()) th_.join(); stopSound(); }
// MPEG-TS → the video stream and the sound stream (each PES payload, in order)
static bool demux(const std::vector<uint8_t>& f, std::vector<uint8_t>& vid, std::vector<uint8_t>& aud) {
  int vpid = -1, apid = -1; std::vector<uint8_t>* cur[8192] = {nullptr};
  for (size_t o = 0; o + 188 <= f.size(); o += 188) {
    const uint8_t* p = &f[o]; if (p[0] != 0x47) { size_t k = o + 1; while (k < f.size() && f[k] != 0x47) k++; o = k - 188; continue; }
    const int pid = ((p[1] & 0x1f) << 8) | p[2]; const bool start = p[1] & 0x40; const int afc = (p[3] >> 4) & 3; size_t i = 4;
    if (afc == 2 || afc == 0) continue; if (afc == 3) i += 1 + p[4]; if (i >= 188) continue;
    if (start && i + 9 <= 188 && p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1) { const int sid = p[i + 3]; const int hl = p[i + 8];
      if (sid >= 0xe0 && sid <= 0xef) { if (vpid < 0) vpid = pid; cur[pid] = pid == vpid ? &vid : nullptr; }
      else if (sid >= 0xc0 && sid <= 0xdf) { if (apid < 0) apid = pid; cur[pid] = pid == apid ? &aud : nullptr; }
      else cur[pid] = nullptr;
      i += 9 + hl; if (i > 188) continue; }
    if (cur[pid]) cur[pid]->insert(cur[pid]->end(), p + i, p + 188); }
  return !vid.empty();
}
void Cartoon::load(const std::string& file) {
  if (state_ != 0) return; state_ = 1;
  th_ = std::thread([this, file]() {
    std::ifstream in(file, std::ios::binary); std::vector<uint8_t> f((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto D = std::make_unique<Dec>(); if (f.size() < 188 * 10 || !demux(f, D->vid, D->aud)) { state_ = 3; return; } f.clear(); f.shrink_to_fit();
    // the sound, all of it (interleaved stereo)
    if (!D->aud.empty()) { plm_buffer_t* ab = plm_buffer_create_with_memory(D->aud.data(), D->aud.size(), 0); plm_audio_t* a = plm_audio_create_with_buffer(ab, 1);
      if (plm_audio_has_header(a)) { rate_ = plm_audio_get_samplerate(a); pcm_.reserve((size_t)rate_ * 2 * 300); while (plm_samples_t* s = plm_audio_decode(a)) pcm_.insert(pcm_.end(), s->interleaved, s->interleaved + s->count * 2); }
      plm_audio_destroy(a); D->aud.clear(); D->aud.shrink_to_fit(); }
    D->vb = plm_buffer_create_with_memory(D->vid.data(), D->vid.size(), 0); D->v = plm_video_create_with_buffer(D->vb, 1);
    if (!plm_video_has_header(D->v)) { state_ = 3; return; }
    w = plm_video_get_width(D->v); h = plm_video_get_height(D->v); D->fps = plm_video_get_framerate(D->v); if (!(D->fps > 1)) D->fps = 24;
    len_ = pcm_.empty() ? 0 : (double)pcm_.size() / 2 / rate_; rgba.assign((size_t)w * h * 4, 255);   // pl_mpeg writes only r, g, b: the alpha stays opaque
    d_ = std::move(D); state_ = 2; });
}
bool Cartoon::tick(double dt) {
  if (state_ != 2) return false; if (th_.joinable()) th_.join();
  if (playing_) t_ += dt;
  if (len_ > 0 && t_ >= len_) { if (sound_) { pause(); t_ = 0; restart(); return false; } t_ = 0; vt_ = -1; plm_video_rewind(d_->v); }   // the quiet preview loops; the big one stops at the end
  bool got = false; plm_frame_t* fr = nullptr;
  while (vt_ < t_) { fr = plm_video_decode(d_->v); if (!fr) { if (len_ <= 0) { plm_video_rewind(d_->v); vt_ = -1; t_ = 0; } break; } vt_ = fr->time; got = true; if (t_ - vt_ > 1.0) continue; }
  if (fr && got) plm_frame_to_rgba(fr, rgba.data(), w * 4);
  return got && fr;
}
void Cartoon::stopSound() { if (au_ && ah_) au_->stop(ah_, .15f); ah_ = 0; }
void Cartoon::play(pge::Audio* au, bool sound) {
  if (state_ != 2) return; stopSound(); playing_ = true; sound_ = sound; au_ = au;
  if (sound && au && !pcm_.empty()) { const size_t at = std::min(pcm_.size(), (size_t)(t_ * rate_) * 2); std::vector<float> s(pcm_.begin() + at, pcm_.end());
    if (!s.empty()) ah_ = au->playSamples(std::move(s), 2, rate_, nlohmann::json{{"bus", "cartoon"}, {"volume", 1}}); }
}
void Cartoon::pause() { playing_ = false; stopSound(); }
void Cartoon::restart() { if (state_ != 2) return; t_ = 0; vt_ = -1; plm_video_rewind(d_->v); }
}  // namespace blocki
