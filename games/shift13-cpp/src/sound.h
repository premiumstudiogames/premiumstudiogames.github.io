#pragma once
// The store's sound, all made by the program: the strip lights' hum, the fridges, the radio behind the counter, the door's chime,
// the register, the phone, knocks, whispers, the dark's drone when the power goes.
#include <glm/glm.hpp>
#include <memory>
#include <string>

namespace pge { class Audio; }
namespace tlr {
class Sound {
 public:
  Sound(); ~Sound();
  bool init();
  void volume(float master);
  void tick(float dt, const glm::vec3& ear, const glm::vec3& fwd, bool inGame, bool power);   // power: the store's hum, the radio and the fridges (or the dark's drone)
  void ring(bool on, const glm::vec3* at = nullptr);   // the store's phone
  void step(float speed, bool shop);      // a footstep (speed: m/s; shop: ceramic, not marble)
  void click();                           // the flashlight's switch
  void pickup(int type);
  void tapeStart(); void tapeStop();      // the tape playing (hiss) while its words show
  void sting();                           // a sudden scare (lights stutter)
  void menu(bool on);                     // the menu's low drone
  void uiMove();
  void play(const std::string& name, float vol, const glm::vec3* at = nullptr, float pitch = 1);   // a made sound, in 3D when at is given
  void siren(bool on); void heart(float k); void breath(float k);   // loops: the siren, the heartbeat (k: how strong), heavy breathing
 private:
  std::unique_ptr<pge::Audio> au_;
  int dark_ = 0, ring_ = 0, amb_ = 0, esc_ = 0, muzak_ = 0, tape_ = 0, menu_ = 0, siren_ = 0, heart_ = 0, breath_ = 0; float nextCreak_ = 6, t_ = 0; int stepN_ = 0;
};
}
