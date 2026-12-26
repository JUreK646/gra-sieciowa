// Błoto po deszczu: mięknąca gleba, koleiny wyżłobione kołami, zapadanie się i zakopywanie auta,
// bujanie (W/S na zmianę) i pomoc drogowa (P). Koleiny wypełniają się wodą i powoli wygładzają.

#include "core/audio.h"
#include "game/game.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>

namespace {
float smoothstepf(float a, float b, float x) {
  float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
  return t * t * (3 - 2 * t);
}
}  // namespace

float Game::mudAt(vec2 p) const { return std::max(0.f, -deform_.sample(p.x, p.y)); }

// odcisk koła: rowek o przekroju opony + wypchnięte na boki wały ziemi
void Game::stampRut(vec2 c, float depth, float hw) {
  const float C = DeformField::CELL, R = hw + 0.18f;
  int i0 = int(std::floor((c.x - R) / C)), i1 = int(std::ceil((c.x + R) / C));
  int j0 = int(std::floor((c.y - R) / C)), j1 = int(std::ceil((c.y + R) / C));
  for (int j = j0; j <= j1; j++)
    for (int i = i0; i <= i1; i++) {
      float r = glm::length(vec2(i * C, j * C) - c);
      float cur = deform_.at(i, j);
      if (r < hw) {
        float t = -depth * (1.f - 0.45f * (r / hw) * (r / hw));
        if (t < cur) deform_.set(i, j, t);
      } else if (r < R) {
        float rim = depth * 0.32f * std::sin(3.14159f * (r - hw) / (R - hw));
        if (cur >= -0.003f && rim > cur) deform_.set(i, j, rim);
      }
    }
}

void Game::stampFoot(vec2 c, float yaw, float depth) {
  const float C = DeformField::CELL;
  vec2 f(-std::sin(yaw), -std::cos(yaw)), sd(f.y, -f.x);
  for (int j = int(std::floor((c.y - 0.2f) / C)); j <= int(std::ceil((c.y + 0.2f) / C)); j++)
    for (int i = int(std::floor((c.x - 0.2f) / C)); i <= int(std::ceil((c.x + 0.2f) / C)); i++) {
      vec2 d = vec2(i * C, j * C) - c;
      float a = glm::dot(d, f) / 0.16f, b = glm::dot(d, sd) / 0.09f;
      float e = a * a + b * b;
      if (e >= 1.f) continue;
      float t = -depth * (1.f - e);
      if (t < deform_.at(i, j)) deform_.set(i, j, t);
    }
}

void Game::easeRut(vec2 c, float k) {
  const float C = DeformField::CELL;
  for (int j = int(std::floor((c.y - 0.3f) / C)); j <= int(std::ceil((c.y + 0.3f) / C)); j++)
    for (int i = int(std::floor((c.x - 0.3f) / C)); i <= int(std::ceil((c.x + 0.3f) / C)); i++) {
      float v = deform_.at(i, j);
      if (v < 0) deform_.set(i, j, v * k);
    }
}

float Game::softness(vec2 p) const {
  // podłoże: asfalt nie mięknie, żwir placu słabo, pole/łąka/las mocno; wilgoć i odwilż decydują
  bool onRoad = false;
  float ry = wq_.roadHeight(p.x, p.y, onRoad);
  (void)ry;
  if (onRoad) return 0.f;
  float base = 1.f;
  const auto& B = map_.base;
  if (B.valid) {
    vec2 d(p.x - B.position.x, p.y - B.position.z);
    float c = std::cos(B.rotation), s = std::sin(B.rotation);
    vec2 l(d.x * c - d.y * s, d.x * s + d.y * c);
    if (std::abs(l.x) < 13.f && std::abs(l.y) < 10.f) base = 0.3f;   // utwardzony żwir
  }
  float wet = env_.wet;
  if (env_.snowCover > 0.05f && env_.temp > 0.5f) wet = std::max(wet, 0.7f);   // roztopy
  if (env_.temp < -2.f) wet *= 0.2f;                                              // zmarznięta ziemia
  return std::clamp(base * smoothstepf(0.35f, 0.95f, wet), 0.f, 1.f);   // grząsko dopiero po porządnym deszczu
}

void Game::updateMud(Vehicle& v, float dt, float throttle) {
  const auto& V = map_.base.station.van;
  float cs = std::cos(v.yaw), sn = std::sin(v.yaw);
  float avg = 0, soft = 0;
  bool spinning = stuck_ && std::abs(throttle) > 0.1f;
  for (int i = 0; i < 4; i++) {
    vec3 l = V.wheels[i];
    vec2 w(v.pos.x + l.x * cs + l.z * sn, v.pos.z - l.x * sn + l.z * cs);
    float s = softness(w);
    soft += s * 0.25f;
    float cur = mudAt(w);
    float work = std::abs(v.speed) * dt + (spinning ? dt * 1.5f : 0.f);   // buksujące koło kopie głębiej
    if (s > 0.12f && work > 0) {
      // jeden przejazd 3,5 t po rozmokłej ziemi: ~13 cm; buksowanie i kolejne przejazdy pogłębiają
      // jeden przejazd ~7 cm w rozmokłej ziemi; buksowanie w miejscu kopie dołek
      float d = std::min(0.30f, std::max(s * 0.07f, cur + (spinning ? s * 0.12f * dt : 0.f)));
      // płytki ślad nawet na twardszym gruncie, głębokie koleiny w rozmokłej ziemi
      stampRut(w, std::max(d, 0.01f * s), 0.11f);
    }
    avg += mudAt(w) * 0.25f;
  }
  mudSoft_ = soft;
  mudDepth_ = avg;
  // grudki błota wyrzucane spod tylnych kół (napęd na tył)
  uint32_t h = uint32_t(clock_.minutes * 1000.0) ^ uint32_t(mudBits_.size() * 2654435761u);
  auto rnd = [&]() { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return (h & 0xffff) / 65535.f; };
  while (mudSprayT_ > 0.04f) {
    mudSprayT_ -= 0.04f;
    for (int w = 2; w < 4; w++) {
      if (rnd() < 0.35f) continue;   // nieregularnie, nie „sznureczkiem”
      vec3 l = V.wheels[w];
      vec3 c(v.pos.x + l.x * cs + l.z * sn, 0, v.pos.z - l.x * sn + l.z * cs);
      c.y = wq_.groundHeight(c.x, c.z, v.pos.y + 1.f) + 0.05f;
      float back = throttle >= 0 ? -1.f : 1.f;
      vec3 vel = vec3(sn, 0, cs) * back * (2.5f + rnd() * 3.f) + vec3(cs, 0, -sn) * (rnd() - 0.5f) * 1.5f + vec3(0, 1.5f + rnd() * 2.5f, 0);
      vec3 jit = vec3(cs, 0, -sn) * (rnd() - 0.5f) * 0.2f;
      mudBits_.push_back({c + vec3(sn, 0, cs) * back * 0.3f + jit, vel, 0.8f + rnd() * 0.8f, 0.012f + rnd() * 0.022f});
    }
  }
  for (auto& b : mudBits_) {
    b.v.y -= 9.81f * dt;
    b.p += b.v * dt;
    float g = wq_.groundHeight(b.p.x, b.p.z, b.p.y + 0.5f);
    if (b.p.y < g) {   // upadła: rozpłaszcza się i wsiąka w błoto
      b.p.y = g;
      b.v = vec3(0);
      if (!b.landed) { b.landed = true; b.life = std::min(b.life, 0.5f); }
    }
    b.life -= dt;
  }
  mudBits_.erase(std::remove_if(mudBits_.begin(), mudBits_.end(), [](const MudBit& b) { return b.life <= 0; }), mudBits_.end());
  if (mudBits_.size() > 600) mudBits_.erase(mudBits_.begin(), mudBits_.begin() + (mudBits_.size() - 600));
  bool was = stuck_;
  stuck_ = soft > 0.55f && avg > 0.17f && std::abs(v.speed) < 0.8f;
  if (std::getenv("MUD_LOG")) LOG("mud: soft %.2f depth %.3f speed %.2f stuck %d", soft, avg, v.speed, int(stuck_));
  if (stuck_ && !was) toast("Zakopałeś się w błocie! Bujaj autem (W i S na zmianę) albo wezwij pomoc drogową (P – 450 zł)");
}

void Game::dryMud(float hours) {
  // ziemia wysycha, deszcz rozmywa krawędzie – koleiny i ślady powoli się wygładzają
  float k = std::exp(-hours * (env_.wet < 0.3f ? 0.012f : 0.005f));
  deform_.relax(k);
}

void Game::towVan() {
  // pomoc drogowa: holowanie na najbliższą drogę
  Vehicle& v = ourVan_;
  float best = 1e9f;
  vec3 bp = v.pos, bd(0, 0, 1);
  for (auto& r : map_.roads)
    for (size_t i = 0; i + 1 < r.points.size(); i++) {
      float d = glm::length(vec2(r.points[i].x - v.pos.x, r.points[i].z - v.pos.z));
      if (d < best) {
        best = d;
        bp = r.points[i];
        bd = r.points[i + 1] - r.points[i];
      }
    }
  money_ -= 450;
  v.pos = vec3(bp.x, bp.y, bp.z);
  v.yaw = std::atan2(bd.x, bd.z);
  v.speed = 0;
  stuck_ = false;
  clock_.minutes += 90;
  updateVehicleMatrix(v);
  toast("Pomoc drogowa wyciągnęła auto na drogę (450 zł, 1,5 godziny czekania)");
}

void Game::buildRutMesh(std::vector<float>& out) const {
  // koleiny są w siatce gleby (DeformField); tu tylko lecące grudki błota
  const vec3 col(0.09f, 0.065f, 0.045f);
  for (auto& b : mudBits_) {
    float r = b.size * (b.landed ? 1.3f : 1.f);
    float hy = b.landed ? r * 0.25f * std::min(1.f, b.life * 2.f) : r * 0.7f;
    vec3 c = b.p;
    vec3 P[8];
    for (int k = 0; k < 8; k++) P[k] = c + vec3((k & 1) ? r : -r, (k & 2) ? hy : -hy, (k & 4) ? r : -r);
    const int F[6][4] = {{0, 1, 3, 2}, {4, 6, 7, 5}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 5, 7, 3}};
    const vec3 N[6] = {vec3(0, 0, -1), vec3(0, 0, 1), vec3(0, -1, 0), vec3(0, 1, 0), vec3(-1, 0, 0), vec3(1, 0, 0)};
    for (int f = 0; f < 6; f++)
      for (int t : {0, 1, 2, 0, 2, 3}) {
        vec3 p = P[F[f][t]];
        out.insert(out.end(), {p.x, p.y, p.z, N[f].x, N[f].y, N[f].z, col.r, col.g, col.b});
      }
  }
}
