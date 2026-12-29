#pragma once
// the cartoon «THE LAST LAUGH» (episode 1): MPEG-1 video + MP2 sound in an MPEG-TS file (the original's ep01.ts, played there
// with JSMpeg). Here: the file is split into its two streams, the sound decoded at once (another thread), the picture decoded
// frame by frame as it plays (pl_mpeg). It plays quietly in the main menu's news card; clicked, it plays big with its sound.
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
namespace pge { class Audio; }
namespace blocki {
class Cartoon {
 public:
  Cartoon(); ~Cartoon();
  void load(const std::string& file);      // in the background
  int state() const { return state_; }     // 0 nothing · 1 loading · 2 ready · 3 failed
  bool tick(double dt);                    // the picture moves on while it plays; true: a new frame in rgba
  void play(pge::Audio* au, bool sound);   // from where it is (the sound with it, or quiet)
  void pause();
  void restart();
  bool playing() const { return playing_; }
  bool withSound() const { return sound_; }
  double time() const { return t_; }
  double length() const { return len_; }
  int w = 0, h = 0; std::vector<uint8_t> rgba;
 private:
  struct Dec; std::unique_ptr<Dec> d_; std::thread th_; std::atomic<int> state_{0};
  double t_ = 0, len_ = 0, vt_ = -1; bool playing_ = false, sound_ = false; pge::Audio* au_ = nullptr; int ah_ = 0;
  std::vector<float> pcm_; int rate_ = 44100;
  void stopSound();
};
}  // namespace blocki
