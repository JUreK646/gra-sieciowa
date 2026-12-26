// Dźwięki: otoczenie zależne od pory dnia i pogody, kroki zależne od podłoża, drabina, wciągarka, komunikaty.

#include "core/audio.h"
#include "game/game.h"
#include <cmath>

void Game::updateAudio(float dt) {
  vec3 eye = cam_.position;
  audio::setListener(eye, cam_.forward());
  EnvParams e = env_.params(clock_.minutes);
  const auto& B = map_.base;
  const auto& S = B.station;
  float ground = map_.heightAt(eye.x, eye.z);
  float high = std::clamp((eye.y - ground) / 35.f, 0.f, 1.f);
  float far = mode_ == Mode::Walk ? 1.f : std::clamp(1.f - (eye.y - ground - 40.f) / 600.f, 0.15f, 1.f);
  // wnętrze garażu albo siedziby
  bool inGarage = false;
  if (B.valid && mode_ == Mode::Walk) {
    inGarage = insideOffice(walk_.pos + vec3(0, 0.3f, 0));
  }
  float muffle = inGarage ? (doorOpen_ || officeDoorT_ > 0.5f ? 0.6f : 0.25f) : 1.f;
  bool menu = state_ == State::Menu || state_ == State::Intro;
  float dry = 1.f - std::min(1.f, e.precip * 1.5f);
  audio::loop("amb_day", "amb_day", (1.f - e.night) * 0.55f * dry * muffle * far * (menu ? 0.7f : 1.f) * (1.f - 0.6f * e.snow));
  audio::loop("amb_night", "amb_night", e.night * 0.45f * dry * muffle * far * (e.snow > 0.3f ? 0.2f : 1.f));
  audio::loop("rain", "rain", e.precip * (e.precipSnow ? 0.12f : 0.85f) * (inGarage ? 0.9f : 1.f) * far);
  audio::loop("wind", "amb_wind", std::clamp(0.05f + e.wind * 0.2f + high * 0.5f, 0.f, 0.9f) * muffle * far);

  if (state_ != State::Playing) return;
  // komunikaty
  if (toastT_ > 3.4f && toast_ != lastToast_) {
    audio::play("notify", 0.45f);
    lastToast_ = toast_;
  }
  if (toastT_ <= 0) lastToast_.clear();
  // kroki
  if (mode_ == Mode::Walk && !climbing_ && bizLadder_ < 0) {
    float speed = glm::length(vec2(walk_.vel.x, walk_.vel.z));
    int step = int(walk_.bob * 2.f / 3.14159f);
    if (step != lastStep_ && walk_.onGround && speed > 0.6f) {
      std::string surf = "step_grass";
      vec2 d(walk_.pos.x - B.position.x, walk_.pos.z - B.position.z);
      float c = std::cos(B.rotation), s = std::sin(B.rotation);
      vec2 l(d.x * c - d.y * s, d.x * s + d.y * c);
      if (S.valid && walk_.pos.y > S.platformH - 1.f) surf = "step_metal";
      else if (inGarage) surf = "step_concrete";
      else if (e.snow > 0.3f) surf = "step_snow";
      else if (B.valid && std::abs(l.x) < 13.f && std::abs(l.y) < 10.f) surf = "step_gravel";
      float vol = (walk_.crouching ? 0.35f : speed > 5.f ? 0.9f : 0.6f);
      vec3 fp = walk_.pos;
      audio::playVariant(surf, 4, vol, 1.f, &fp);
      // ślady stóp w błocie i w śniegu
      vec2 fc(walk_.pos.x, walk_.pos.z);
      float soft = softness(fc);
      float depth = std::max(soft > 0.35f ? 0.025f * soft : 0.f, e.snow > 0.25f ? 0.06f * e.snow : 0.f);
      if (depth > 0.004f && surf != "step_metal" && surf != "step_concrete") {
        footSide_ ^= 1;
        vec2 side(std::cos(walk_.yaw), -std::sin(walk_.yaw));
        stampFoot(fc + side * (footSide_ ? 0.11f : -0.11f), walk_.yaw, depth);
      }
    }
    lastStep_ = step;
  }
  // drabina
  if (climbing_ && S.valid) {
    int rung = int(climbS_ * glm::length(S.ladderTop - S.ladderBottom) / 0.33f);
    if (rung != lastRung_) {
      vec3 p = walk_.pos + vec3(0, 1.2f, 0);
      audio::playVariant("ladder", 4, 0.5f, 1.f, &p);
    }
    lastRung_ = rung;
  }
  // wciągarka
  if (S.hasHoist) {
    bool moving = hoistT_ != hoistTarget_;
    vec3 wp = S.hoistWinch;
    audio::loop("winch", "winch", moving ? 0.8f : 0.f, 1.f, &wp);
  }
  (void)dt;
}
