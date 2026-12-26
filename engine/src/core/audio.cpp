#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include <miniaudio.h>
#include <list>
#include <memory>
#include <random>
#include <unordered_map>
#include "core/audio.h"

namespace audio {
namespace {
ma_engine g_engine;
bool g_ok = false;
std::string g_dir;
struct Shot {
  ma_sound snd;
  bool used = false;
};
std::list<std::unique_ptr<Shot>> g_shots;
struct Loop {
  ma_sound snd;
  float vol = 0, target = 0;
};
std::unordered_map<std::string, std::unique_ptr<Loop>> g_loops;
std::mt19937 g_rng(7);

std::string path(const std::string& name) { return g_dir + "/" + name + ".wav"; }

void reap() {
  for (auto it = g_shots.begin(); it != g_shots.end();) {
    if ((*it)->used && !ma_sound_is_playing(&(*it)->snd)) {
      ma_sound_uninit(&(*it)->snd);
      it = g_shots.erase(it);
    } else {
      ++it;
    }
  }
}
}  // namespace

bool init(const std::string& soundDir) {
  g_dir = soundDir;
  ma_engine_config cfg = ma_engine_config_init();
  if (ma_engine_init(&cfg, &g_engine) != MA_SUCCESS) {
    LOG("Brak urządzenia audio – gra bez dźwięku");
    return false;
  }
  g_ok = true;
  ma_engine_listener_set_world_up(&g_engine, 0, 0, 1, 0);
  LOG("Dźwięk: %u Hz", ma_engine_get_sample_rate(&g_engine));
  return true;
}

void shutdown() {
  if (!g_ok) return;
  for (auto& s : g_shots) ma_sound_uninit(&s->snd);
  g_shots.clear();
  for (auto& [k, l] : g_loops) ma_sound_uninit(&l->snd);
  g_loops.clear();
  ma_engine_uninit(&g_engine);
  g_ok = false;
}

void setListener(vec3 pos, vec3 f) {
  if (!g_ok) return;
  ma_engine_listener_set_position(&g_engine, 0, pos.x, pos.y, pos.z);
  ma_engine_listener_set_direction(&g_engine, 0, f.x, f.y, f.z);
  reap();
}

void setMasterVolume(float v) {
  if (g_ok) ma_engine_set_volume(&g_engine, v);
}

void play(const std::string& name, float volume, float pitch, const vec3* pos) {
  if (!g_ok) return;
  auto s = std::make_unique<Shot>();
  ma_uint32 flags = MA_SOUND_FLAG_DECODE | (pos ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION);
  if (ma_sound_init_from_file(&g_engine, path(name).c_str(), flags, nullptr, nullptr, &s->snd) != MA_SUCCESS) return;
  ma_sound_set_volume(&s->snd, volume);
  ma_sound_set_pitch(&s->snd, pitch);
  if (pos) {
    ma_sound_set_position(&s->snd, pos->x, pos->y, pos->z);
    ma_sound_set_min_distance(&s->snd, 1.5f);
    ma_sound_set_max_distance(&s->snd, 80.f);
    ma_sound_set_rolloff(&s->snd, 1.2f);
  }
  ma_sound_start(&s->snd);
  s->used = true;
  g_shots.push_back(std::move(s));
}

void playVariant(const std::string& base, int n, float volume, float pitch, const vec3* pos) {
  int k = int(g_rng() % std::max(n, 1));
  float p = pitch * (0.94f + 0.12f * (g_rng() % 1000) / 1000.f);
  play(base + "_" + std::to_string(k), volume, p, pos);
}

void loop(const std::string& id, const std::string& file, float volume, float pitch, const vec3* pos) {
  if (!g_ok) return;
  auto it = g_loops.find(id);
  if (it == g_loops.end()) {
    if (volume <= 0.001f) return;
    auto l = std::make_unique<Loop>();
    ma_uint32 flags = MA_SOUND_FLAG_DECODE | (pos ? 0 : MA_SOUND_FLAG_NO_SPATIALIZATION);
    if (ma_sound_init_from_file(&g_engine, path(file).c_str(), flags, nullptr, nullptr, &l->snd) != MA_SUCCESS) return;
    ma_sound_set_looping(&l->snd, MA_TRUE);
    if (pos) {
      ma_sound_set_min_distance(&l->snd, 2.f);
      ma_sound_set_max_distance(&l->snd, 120.f);
    }
    ma_sound_set_volume(&l->snd, 0);
    ma_sound_start(&l->snd);
    it = g_loops.emplace(id, std::move(l)).first;
  }
  Loop& l = *it->second;
  // łagodne zmiany głośności (bez trzasków)
  l.vol += (volume - l.vol) * 0.08f;
  ma_sound_set_volume(&l.snd, l.vol);
  ma_sound_set_pitch(&l.snd, std::max(pitch, 0.05f));
  if (pos) ma_sound_set_position(&l.snd, pos->x, pos->y, pos->z);
}
}  // namespace audio
