#pragma once
// Dźwięk (miniaudio): jednorazowe efekty 2D/3D i zapętlone dźwięki (otoczenie, silnik, deszcz).
// Gdy brak urządzenia audio – wszystko działa po cichu.

#include <string>
#include "core/core.h"

namespace audio {
bool init(const std::string& soundDir);
void shutdown();
void setListener(vec3 pos, vec3 forward);
void setMasterVolume(float v);
/** efekt jednorazowy; name bez .wav; pos == nullptr -> bez przestrzeni */
void play(const std::string& name, float volume = 1.f, float pitch = 1.f, const vec3* pos = nullptr);
/** losowy wariant name_0..name_{n-1} */
void playVariant(const std::string& base, int n, float volume = 1.f, float pitch = 1.f, const vec3* pos = nullptr);
/** pętle: tworzone przy pierwszym wywołaniu; volume 0 = cisza */
void loop(const std::string& id, const std::string& file, float volume, float pitch = 1.f, const vec3* pos = nullptr);
}  // namespace audio
