// Pojazdy: nasze niebieskie Iveco Daily (wsiadanie, jazda) i biały bus kuriera (dowozi zamówienia).
// Model: lokalnie przód = +Z, lewa burta (kierowca) = +X; drzwi z animacją zawiasów.

#include "core/audio.h"
#include "game/game.h"
#include <GLFW/glfw3.h>
#include <cmath>

namespace {
float approach(float v, float t, float rate) { return v + std::clamp(t - v, -rate, rate); }
float wrapPi(float a) {
  while (a > 3.14159265f) a -= 6.2831853f;
  while (a < -3.14159265f) a += 6.2831853f;
  return a;
}
float rayDistV(vec3 o, vec3 d, vec3 p, float& along) {
  along = glm::dot(p - o, d);
  return glm::length(p - (o + d * along));
}
}  // namespace

void Game::initVehicles() {
  const auto& V = map_.base.station.van;
  if (!V.valid) return;
  ourVan_ = Vehicle{};
  ourVan_.active = true;
  ourVan_.pos = V.spawn;
  vec3 g = V.gate - V.spawn;
  ourVan_.yaw = std::atan2(g.x, g.z);   // przodem do bramy
  updateVehicleMatrix(ourVan_);
  if (std::getenv("VAN_OPEN")) {   // test: wszystkie drzwi otwarte
    ourVan_.doorL = ourVan_.tDoorL = 1;
    ourVan_.doorR = ourVan_.tDoorR = 1;
    ourVan_.slide = ourVan_.tSlide = 1;
    ourVan_.rearL = ourVan_.rearR = ourVan_.tRear = 1;
  }
}

void Game::updateVehicleMatrix(Vehicle& v) {
  const auto& V = map_.base.station.van;
  float c = std::cos(v.yaw), s = std::sin(v.yaw);
  auto world = [&](vec3 l) { return vec3(v.pos.x + l.x * c + l.z * s, 0, v.pos.z - l.x * s + l.z * c); };
  float h[4];
  for (int i = 0; i < 4; i++) {
    vec3 w = world(V.wheels[i]);
    h[i] = wq_.groundHeight(w.x, w.z, v.pos.y + 1.5f);   // z odkształconą glebą: koło stoi w koleinie
  }
  // koła: 0 LP, 1 PP, 2 LT, 3 PT (L = +X)
  float front = (h[0] + h[1]) * 0.5f, rear = (h[2] + h[3]) * 0.5f, left = (h[0] + h[2]) * 0.5f, right = (h[1] + h[3]) * 0.5f;
  float wb = std::abs(V.wheels[0].z - V.wheels[2].z), track = std::abs(V.wheels[0].x - V.wheels[1].x);
  v.pos.y = (front + rear) * 0.5f;
  float pitch = std::atan2(rear - front, std::max(wb, 0.5f));
  float roll = std::atan2(left - right, std::max(track, 0.5f));
  mat4 m = glm::translate(mat4(1), v.pos);
  m = glm::rotate(m, v.yaw, vec3(0, 1, 0));
  m = glm::rotate(m, pitch, vec3(1, 0, 0));
  m = glm::rotate(m, roll, vec3(0, 0, 1));
  v.M = m;
}

void Game::startCourier() {
  const auto& V = map_.base.station.van;
  if (!V.valid) {
    // brak modelu – kartony od razu pod wieżą
    for (auto& id : courierCargo_) {
      vec3 p = map_.base.station.hoistBottom + vec3(2.f, 0, 1.f);
      p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
      floorItems_.push_back({id, p});
    }
    courierCargo_.clear();
    return;
  }
  BaseRoute route = baseRoute();
  courier_ = Vehicle{};
  courier_.active = true;
  courier_.courier = true;
  courier_.path = route.in;
  courier_.rev = route.rev;
  courier_.out = route.out;
  courier_.pos = courier_.path.front();
  vec3 d0 = courier_.path.size() > 1 ? courier_.path[1] - courier_.path[0] : vec3(0, 0, 1);
  courier_.yaw = std::atan2(d0.x, d0.z);
  courier_.speed = 11.f;
  courier_.phase = 0;
  updateVehicleMatrix(courier_);
}

Game::BaseRoute Game::baseRoute() const {
  const auto& V = map_.base.station.van;
  BaseRoute R;
  // droga najbliższa bramy
  const Road* best = nullptr;
  int bi = 0;
  float bd = 1e9f;
  for (auto& r : map_.roads)
    for (int i = 0; i < int(r.points.size()); i++) {
      float d = glm::length(vec2(r.points[i].x - V.gate.x, r.points[i].z - V.gate.z));
      if (d < bd) { bd = d; best = &r; bi = i; }
    }
  vec3 inn = map_.base.position - V.gate;   // prostopadle do frontu placu, do środka
  inn.y = 0;
  inn = glm::normalize(inn + vec3(1e-5f, 0, 0));
  vec3 G = V.gate;
  if (!best) {
    R.in = {G - inn * 30.f, G - inn * 2.f, V.drop};
    R.rev = {G - inn * 6.f};
    R.out = {G - inn * 40.f};
    R.roadside = R.in;
    return R;
  }
  const auto& P = best->points;
  int n = int(P.size());
  // przyjazd z dłuższej strony drogi (kierunek „dir” od bramy w stronę skąd przyjeżdża)
  int dir = bi > n / 2 ? -1 : 1;
  auto along = [&](int from, int step, float len) {
    std::vector<vec3> pts{P[from]};
    float acc = 0;
    int j = from;
    while (acc < len && j + step >= 0 && j + step < n) {
      acc += glm::length(P[j + step] - P[j]);
      j += step;
      pts.push_back(P[j]);
    }
    return pts;
  };
  std::vector<vec3> back = along(bi, dir, 420.f);     // od bramy w stronę przyjazdu
  std::vector<vec3> ahead = along(bi, -dir, 320.f);   // dalej w kierunku jazdy
  vec3 Rc = P[bi];
  vec3 t = glm::normalize(vec3(P[std::clamp(bi - dir, 0, n - 1)] - P[std::clamp(bi + dir, 0, n - 1)]) * vec3(1, 0, 1) + vec3(1e-5f, 0, 0));
  float hw = best->halfWidth;
  // dojazd: droga aż ~18 m przed bramą, potem łuk po prawej stronie jezdni w bramę
  for (int k = int(back.size()) - 1; k >= 1; k--)
    if (glm::dot(back[k] - Rc, t) < -18.f) R.in.push_back(back[k]);
  auto at = [&](vec3 p) {
    p.y = 0;
    return p;
  };
  R.in.push_back(at(Rc - t * 14.f - inn * 1.2f));
  R.in.push_back(at(Rc - t * 7.f + inn * 0.6f));
  R.in.push_back(at(G - inn * 4.5f - t * 1.2f));
  R.in.push_back(at(G - inn * 1.0f));
  R.in.push_back(at(G + inn * 2.0f));
  R.in.push_back(V.drop);
  // wyjazd: tyłem przez bramę na jezdnię (tył skręca w stronę dalszej jazdy), potem przodem drogą z powrotem
  R.rev = {at(G + inn * 0.5f), at(G - inn * 3.5f), at(Rc - inn * 0.2f + t * 4.5f), at(Rc - inn * 0.8f + t * 8.5f)};
  for (size_t k = 1; k < back.size(); k++)
    if (glm::dot(back[k] - Rc, t) < -2.f) R.out.push_back(back[k]);
  // ekipa PEM: postój na poboczu przed bazą (nie wjeżdża na plac), potem dalej drogą
  for (int k = int(back.size()) - 1; k >= 1; k--)
    if (glm::dot(back[k] - Rc, t) < -30.f) R.roadside.push_back(back[k]);
  R.roadside.push_back(at(Rc - t * 24.f + inn * (hw * 0.4f)));
  R.roadside.push_back(at(Rc - t * 11.f + inn * (hw + 1.4f)));
  R.roadsideOut.push_back(at(Rc + t * 6.f + inn * (hw * 0.4f)));
  for (size_t k = 1; k < ahead.size(); k++)
    if (glm::dot(ahead[k] - Rc, t) > 12.f) R.roadsideOut.push_back(ahead[k]);
  return R;
}

std::vector<vec3> Game::basePath(float side) const {
  (void)side;
  return baseRoute().in;
}

void Game::driveReverse(Vehicle& v, float dt) {
  // cofanie: tył auta celuje w kolejny punkt, prędkość ujemna
  if (v.pathIdx >= int(v.rev.size())) {
    v.speed = approach(v.speed, 0, 5.f * dt);
    return;
  }
  vec3 tgt = v.rev[v.pathIdx];
  float cs = std::cos(v.yaw), sn = std::sin(v.yaw);
  vec3 rear = v.pos - vec3(sn, 0, cs) * 1.6f;   // tylna oś
  vec2 d(tgt.x - rear.x, tgt.z - rear.z);
  float dist = glm::length(d);
  bool last = v.pathIdx == int(v.rev.size()) - 1;
  if (dist < (last ? 1.0f : 1.8f)) {
    v.pathIdx++;
    return;
  }
  float want = std::atan2(-d.x, -d.y);
  float diff = wrapPi(want - v.yaw);
  float maxRate = std::max(std::abs(v.speed), 0.8f) / 3.3f * std::tan(glm::radians(34.f));
  v.yaw = wrapPi(v.yaw + std::clamp(diff, -maxRate * dt, maxRate * dt));
  v.steer = std::clamp(-diff * 1.5f, -0.6f, 0.6f);
  float target = last ? std::min(1.8f, dist * 0.8f + 0.2f) : 2.2f;
  v.speed = approach(v.speed, -target, 2.f * dt);
}

void Game::driveAlong(Vehicle& v, float dt, float cruise, bool stopAtEnd) {
  if (v.pathIdx >= int(v.path.size())) {
    v.speed = approach(v.speed, 0, 6.f * dt);
    return;
  }
  vec3 tgt = v.path[v.pathIdx];
  vec2 d(tgt.x - v.pos.x, tgt.z - v.pos.z);
  float dist = glm::length(d);
  bool last = v.pathIdx == int(v.path.size()) - 1;
  int remaining0 = int(v.path.size()) - v.pathIdx;
  if (dist < (last ? (stopAtEnd ? 0.8f : 4.5f) : (remaining0 <= 6 && stopAtEnd) ? 2.2f : 4.5f)) {   // przy bramie dokładnie po punktach
    v.pathIdx++;
    return;
  }
  float want = std::atan2(d.x, d.y);
  float diff = wrapPi(want - v.yaw);
  float maxRate = std::max(v.speed, 1.5f) / 3.3f * std::tan(glm::radians(34.f));
  v.yaw = wrapPi(v.yaw + std::clamp(diff, -maxRate * dt, maxRate * dt));
  v.steer = std::clamp(diff * 1.5f, -0.6f, 0.6f);
  int remaining = int(v.path.size()) - v.pathIdx;
  float target = !stopAtEnd ? cruise : remaining <= 6 ? 3.0f : remaining <= 9 ? 6.f : cruise;
  if (last && stopAtEnd) target = std::min(target, dist * 1.2f + 0.3f);
  if (std::abs(diff) > 0.6f) target = std::min(target, 4.f);
  v.speed = approach(v.speed, target, (v.speed < target ? 2.5f : 5.f) * dt);
}

void Game::updateVehicles(float dt) {
  const auto& V = map_.base.station.van;
  if (!V.valid) return;
  auto doors = [&](Vehicle& v) {
    v.doorL = approach(v.doorL, v.tDoorL, dt * 2.2f);
    v.doorR = approach(v.doorR, v.tDoorR, dt * 2.2f);
    v.slide = approach(v.slide, v.tSlide, dt * 1.1f);
    v.rearL = approach(v.rearL, v.tRear, dt * 1.4f);
    v.rearR = approach(v.rearR, v.tRear, dt * 1.2f);
  };
  // --- kurier
  if (courier_.active) {
    Vehicle& c = courier_;
    if (c.phase == 0) {
      driveAlong(c, dt, 12.f);
      if (c.pathIdx >= int(c.path.size()) && c.speed < 0.05f) {
        c.phase = 1;
        c.timer = 0;
        c.tRear = 1;
        vec3 hp = c.pos;
        audio::play("horn", 0.8f, 1.f, &hp);
      }
    } else if (c.phase == 1) {
      c.timer += dt;
      if (c.timer > 1.6f && !courierCargo_.empty()) {
        float cs = std::cos(c.yaw), sn = std::sin(c.yaw);
        int n = int(courierCargo_.size());
        for (int i = 0; i < n; i++) {
          vec3 l = V.cargo + vec3((i - (n - 1) * 0.5f) * 0.75f, 0, -0.2f * (i % 2));
          vec3 p(c.pos.x + l.x * cs + l.z * sn, 0, c.pos.z - l.x * sn + l.z * cs);
          p.y = wq_.groundHeight(p.x, p.z, c.pos.y + 1.f);
          floorItems_.push_back({courierCargo_[i], p});
          audio::play("box_drop", 0.8f, 1.f, &p);
        }
        std::string what = n == 1 ? (deviceDef(courierCargo_[0]) ? deviceDef(courierCargo_[0])->name : "paczka") : std::to_string(n) + " paczki";
        toast("Kurier dostarczył: " + what + " – kartony leżą na placu");
        courierCargo_.clear();
      }
      if (c.timer > 4.5f) c.tRear = 0;
      if (c.timer > 6.5f) {
        c.phase = 2;   // wyjazd tyłem przez bramę na jezdnię
        c.pathIdx = 0;
      }
    } else if (c.phase == 2) {
      driveReverse(c, dt);
      if (c.pathIdx >= int(c.rev.size()) && std::abs(c.speed) < 0.05f) {
        c.phase = 3;
        c.path = c.out;
        c.pathIdx = 0;
      }
    } else {
      driveAlong(c, dt, 13.f, false);
      if (c.pathIdx >= int(c.path.size())) c.active = false;
    }
    float cs = std::cos(c.yaw), sn = std::sin(c.yaw);
    c.pos += vec3(sn, 0, cs) * c.speed * dt;
    c.spin += c.speed * dt / V.wheelR;
    doors(c);
    updateVehicleMatrix(c);
    vec3 ep = c.pos;
    audio::loop("courier_engine", "engine_idle", c.active ? 0.7f : 0.f, 0.58f + c.speed * 0.025f, &ep);
  } else {
    audio::loop("courier_engine", "engine_idle", 0.f);
  }

  // --- nasze Iveco
  Vehicle& v = ourVan_;
  if (!v.active) return;
  // błoto wysycha z czasem
  {
    double hrs = clock_.minutes / 60.0;
    if (lastMudHour_ < 0) lastMudHour_ = hrs;
    if (hrs - lastMudHour_ >= 1.0) {
      dryMud(float(hrs - lastMudHour_));
      lastMudHour_ = hrs;
    }
  }
  float throttle = 0;
  bool playing = state_ == State::Playing && mode_ == Mode::Walk && overlay_ == Overlay::None;
  vanAim_ = 0;
  // wsiadanie / wysiadanie (animacja drzwi)
  if (vanPhase_ == 1) {
    vanT_ += dt;
    if (vanT_ > 0.55f && !inVan_) {
      inVan_ = true;
      v.tDoorL = 0;
      vanLookYaw_ = vanLookPitch_ = 0;
      v.engineOn = true;
      vec3 ep = v.pos;
      audio::play("engine_start", 0.9f, 1.f, &ep);
    }
    if (vanT_ > 1.0f) vanPhase_ = 0;
  } else if (vanPhase_ == 2) {
    vanT_ += dt;
    if (vanT_ > 0.5f && inVan_) {
      inVan_ = false;
      vec3 e = vec3(v.M * vec4(V.exit, 1));
      walk_.pos = vec3(e.x, wq_.groundHeight(e.x, e.z, v.pos.y + 1.f), e.z);
      walk_.vel = vec3(0);
      walk_.yaw = v.yaw + 3.14159f;
      walk_.pitch = 0;
      v.tDoorL = 0;
      v.engineOn = false;
    }
    if (vanT_ > 1.1f) vanPhase_ = 0;
  }
  if (inVan_ && playing) {
    // sterowanie: W/S gaz/hamulec (wsteczny), A/D skręt, Spacja ręczny, H klakson, E wysiądź
    float thr = (win_.down(GLFW_KEY_W) ? 1.f : 0.f) - (win_.down(GLFW_KEY_S) ? 1.f : 0.f);
    float st = (win_.down(GLFW_KEY_A) ? 1.f : 0.f) - (win_.down(GLFW_KEY_D) ? 1.f : 0.f);
    if (std::getenv("VAN_THROTTLE")) thr = 1.f;   // test
    bool hand = win_.down(GLFW_KEY_SPACE);
    throttle = thr;
    bool onRoad = false;
    wq_.roadHeight(v.pos.x, v.pos.z, onRoad);
    float vmax = onRoad ? 33.f : 14.f * (1.f - 0.55f * mudSoft_);
    float grip = stuck_ ? 0.12f : 1.f - 0.45f * mudSoft_ * std::min(mudDepth_ * 5.f, 1.f);
    vanGrip_ = grip;
    if (thr > 0) v.speed += (v.speed < 0 ? 7.f : 2.4f * grip * (1.f - std::max(v.speed, 0.f) / vmax)) * dt;
    else if (thr < 0) v.speed -= (v.speed > 0 ? 7.f : 1.5f * grip) * dt;
    else v.speed = approach(v.speed, 0, (onRoad ? 0.35f : 1.2f) * dt);
    if (!onRoad) v.speed = approach(v.speed, 0, mudSoft_ * mudDepth_ * 14.f * dt);   // opór błota
    // bujanie: gaz i wsteczny na zmianę
    int dir = thr > 0 ? 1 : thr < 0 ? -1 : 0;
    rockT_ += dt;
    if (stuck_ && dir != 0 && dir != rockDir_) {
      rocks_ = rockT_ < 2.2f ? rocks_ + 1 : 1;
      rockT_ = 0;
      rockDir_ = dir;
    }
    if (stuck_ && rocks_ >= 3) {
      float cs2 = std::cos(v.yaw), sn2 = std::sin(v.yaw);
      for (int i = 0; i < 4; i++) {
        vec3 l = V.wheels[i];
        vec2 w(v.pos.x + l.x * cs2 + l.z * sn2, v.pos.z - l.x * sn2 + l.z * cs2);
        easeRut(w, 0.5f);   // koła wyjechały z dołków
      }
      v.speed = 2.6f * float(dir);
      stuck_ = false;
      rocks_ = 0;
      toast("Udało się wybujać auto z błota!");
    }
    // koła mielą, gdy brakuje przyczepności (napęd na tył)
    if (dir != 0 && grip < 0.95f) {
      float slip = (1.f - grip) * (stuck_ ? 26.f : 14.f);
      v.spin += float(dir) * slip * dt;
      mudSprayT_ += dt * slip * mudSoft_;
    }
    // bieżnik wyrzuca błoto także przy zwykłej jeździe po rozmokłym gruncie
    if (!onRoad && mudSoft_ > 0.4f && mudDepth_ > 0.02f)
      mudSprayT_ += dt * std::min(std::abs(v.speed), 6.f) * 0.5f * mudSoft_;
    if (win_.pressed(GLFW_KEY_P) && (stuck_ || (!onRoad && mudDepth_ > 0.08f))) {
      if (money_ >= 450) towVan();
      else toast("Za mało pieniędzy na pomoc drogową");
    }
    if (win_.pressed(GLFW_KEY_C)) {
      vanCam3_ = !vanCam3_;
      chaseYaw_ = v.yaw;
      vanLookYaw_ = 0;
    }
    if (hand) v.speed = approach(v.speed, 0, 6.f * dt);
    v.speed = std::clamp(v.speed, -4.5f, vmax);
    float maxSteer = glm::radians(34.f) * (1.f - std::min(std::abs(v.speed) / 40.f, 0.6f));
    v.steer = approach(v.steer, st * maxSteer, dt * 1.6f);
    v.yaw = wrapPi(v.yaw + v.speed / V.wheelbase * std::tan(v.steer) * dt);
    if (win_.pressed(GLFW_KEY_H)) {
      vec3 hp = v.pos;
      audio::play("horn", 1.f, 1.f, &hp);
    }
    // rozglądanie się z fotela
    vec2 md = win_.mouseDelta();
    vanLookYaw_ = std::clamp(vanLookYaw_ - md.x * 0.0022f * us_.controls.mouseSensitivity, -1.9f, 1.9f);
    vanLookPitch_ = std::clamp(vanLookPitch_ - md.y * 0.0022f * us_.controls.mouseSensitivity, -0.9f, 0.6f);
    if (win_.pressed(GLFW_KEY_E) && std::abs(v.speed) < 1.f) {
      v.speed = 0;
      vanPhase_ = 2;
      vanT_ = 0;
      v.tDoorL = 1;
      vec3 dp = vec3(v.M * vec4(V.doorL, 1));
      audio::play("van_door_open", 0.8f, 1.f, &dp);
    }
  } else if (!inVan_) {
    v.speed = approach(v.speed, 0, 6.f * dt);
  }
  // ruch i kolizje (trzy okręgi wzdłuż auta)
  if (std::abs(v.speed) > 0.01f) {
    float cs = std::cos(v.yaw), sn = std::sin(v.yaw);
    vec3 np = v.pos + vec3(sn, 0, cs) * v.speed * dt;
    bool hit = false;
    for (float z : {-2.2f, 0.f, 2.2f}) {
      vec2 c(np.x + sn * z, np.z + cs * z);
      vec2 r = wq_.collide(c, 1.05f, np.y + 0.3f);
      if (glm::length(r - c) > 0.02f) hit = true;
    }
    float half = map_.size / 2 - 5;
    if (std::abs(np.x) > half || std::abs(np.z) > half) hit = true;
    if (hit) {
      if (std::abs(v.speed) > 4.f) {
        vec3 hp = v.pos;
        audio::play("box_drop", 1.f, 0.6f, &hp);
      }
      v.speed *= -0.25f;
    } else {
      v.pos = np;
    }
  }
  v.spin += v.speed * dt / V.wheelR;
  if (inVan_ || std::abs(v.speed) > 0.05f) updateMud(v, dt, throttle);
  doors(v);
  updateVehicleMatrix(v);
  updateCargo();
  vec3 ep = v.pos;
  float rpmPitch = 0.58f + std::fmod(std::abs(v.speed), 9.f) * 0.06f + std::abs(v.speed) * 0.008f + (stuck_ && throttle != 0 ? 0.55f : 0.f);
  audio::loop("van_engine", "engine_idle", v.engineOn ? 0.75f : 0.f, rpmPitch, &ep);

  // celowanie w drzwi (pieszo)
  if (!inVan_ && playing && vanPhase_ == 0 && holdRope_ < 0) {
    vec3 o = cam_.position, d = cam_.forward();
    struct T { int id; vec3 p; };
    T ts[3] = {{1, vec3(v.M * vec4(V.doorL + vec3(0, 1.1f, -0.7f), 1))},
               {2, vec3(v.M * vec4(V.slide + vec3(0, 0.4f, -0.6f), 1))},
               {3, vec3(v.M * vec4(vec3(0, 1.4f, V.rearL.z), 1))}};
    float best = 1e9f;
    for (auto& t : ts) {
      float along;
      float rd = rayDistV(o, d, t.p, along);
      if (along < 0.2f || along > 2.6f || rd > 0.45f) continue;
      if (rd < best) {
        best = rd;
        vanAim_ = t.id;
      }
    }
    if (vanAim_ && win_.pressed(GLFW_KEY_E) && saim_ == SAim::None && !stationUsedE_) {
      stationUsedE_ = true;
      vec3 sp = ts[vanAim_ - 1].p;
      if (vanAim_ == 1) {
        if (!carrying_.empty()) toast("Odłóż karton (G), zanim wsiądziesz");
        else {
          vanPhase_ = 1;
          vanT_ = 0;
          v.tDoorL = 1;
          audio::play("van_door_open", 0.8f, 1.f, &sp);
        }
      } else if (vanAim_ == 2) {
        v.tSlide = v.tSlide > 0.5f ? 0.f : 1.f;
        audio::play("van_slide", 0.8f, 1.f, &sp);
      } else {
        v.tRear = v.tRear > 0.5f ? 0.f : 1.f;
        audio::play(v.tRear > 0.5f ? "van_door_open" : "van_door_close", 0.8f, 1.f, &sp);
      }
    }
  }
  // dźwięk zamykanych drzwi
  if (v.tDoorL == 0 && v.doorL > 0.05f && v.doorL - dt * 2.2f <= 0.05f) {
    vec3 dp = vec3(v.M * vec4(V.doorL, 1));
    audio::play("van_door_close", 0.8f, 1.f, &dp);
  }
}

void Game::vanCamera() {
  const auto& V = map_.base.station.van;
  if (!inVan_ || !V.valid) return;
  const Vehicle& v = ourVan_;
  if (vanCam3_) {
    // kamera zza auta: podąża z lekkim opóźnieniem, mysz obraca wokół
    float dt = 1.f / 60.f;
    float diff = wrapPi(v.yaw - chaseYaw_);
    chaseYaw_ = wrapPi(chaseYaw_ + diff * std::min(1.f, dt * 4.f));
    vec3 target = v.pos + vec3(0, 1.7f, 0);
    cam_.yaw = chaseYaw_ + 3.14159265f + vanLookYaw_;
    cam_.pitch = -0.22f + vanLookPitch_ * 0.6f;
    vec3 pos = target - cam_.forward() * chaseDist_;
    float g = map_.heightAt(pos.x, pos.z) + 0.6f;
    if (pos.y < g) pos.y = g;
    cam_.position = pos;
    walk_.pos = v.pos;
    return;
  }
  cam_.position = vec3(v.M * vec4(V.eye + vec3(0, -0.1f, 0.05f), 1));   // oczy kierowcy: ~75 cm nad siedziskiem, głowa przy zagłówku
  cam_.yaw = v.yaw + 3.14159265f + vanLookYaw_;
  cam_.pitch = vanLookPitch_ - 0.22f;   // naturalnie lekko w dół – widać deskę i kierownicę
  walk_.pos = vec3(v.pos.x, v.pos.y, v.pos.z);   // pozycja gracza podąża za autem (zapis, dźwięki)
}

// paka: w układzie auta x w bok (−x = prawa burta z drzwiami przesuwnymi), z do przodu; podłoga ze sklejki 0,5 m
namespace {
constexpr float CARGO_X = 0.86f, CARGO_Z0 = -2.70f, CARGO_Z1 = 0.84f, CARGO_FLOOR = 0.50f;
}

bool Game::cargoLocal(vec3 world, vec3& local) const {
  const Vehicle& v = ourVan_;
  if (!v.active) return false;
  float c = std::cos(v.yaw), s = std::sin(v.yaw);
  vec2 d(world.x - v.pos.x, world.z - v.pos.z);
  local = vec3(d.x * c - d.y * s, world.y - v.pos.y, d.x * s + d.y * c);
  return std::abs(local.x) < CARGO_X && local.z > CARGO_Z0 && local.z < CARGO_Z1;
}

void Game::updateCargo() {
  Vehicle& v = ourVan_;
  if (!v.active) return;
  float c = std::cos(v.yaw), s = std::sin(v.yaw);
  auto world = [&](vec3 l) { return vec3(v.pos.x + l.x * c + l.z * s, v.pos.y + l.y, v.pos.z - l.x * s + l.z * c); };
  // podłoga paki do chodzenia (przesuwa się z autem)
  vec3 fc = world(vec3(0, 0, (CARGO_Z0 + CARGO_Z1) * 0.5f));
  vec2 half(CARGO_X, (CARGO_Z1 - CARGO_Z0) * 0.5f);
  float fh = v.pos.y + CARGO_FLOOR;
  if (cargoFloor_ < 0) cargoFloor_ = wq_.addFloor(vec2(fc.x, fc.z), half, v.yaw, fh);
  else wq_.moveFloor(cargoFloor_, vec2(fc.x, fc.z), half, v.yaw, fh);
  // kartony na pace jadą z autem; podniesione znikają z listy
  for (auto it = vanCargo_.begin(); it != vanCargo_.end();) {
    bool found = false;
    for (auto& [id, pos] : floorItems_)
      if (id == it->first) {
        pos = world(it->second);
        found = true;
      }
    it = found ? std::next(it) : vanCargo_.erase(it);
  }
}

void Game::pushOutOfVehicles() {
  if (inVan_) return;
  // nasza paka: można wejść przez otwarte drzwi (tylne – cała szerokość, przesuwne – prawa burta)
  {
    const Vehicle& v = ourVan_;
    vec3 l;
    bool inside = cargoLocal(walk_.pos, l);
    bool rearOpen = v.rearL > 0.85f && v.rearR > 0.85f, slideOpen = v.slide > 0.85f;
    if (std::getenv("CARGO_LOG") && frameNo_ % 20 == 0)
      LOG("paka: gracz lokalnie %.2f %.2f %.2f wewnątrz %d inCargo %d tył %d bok %d van %.1f %.1f yaw %.2f", l.x, l.y, l.z, int(inside), int(inCargo_), int(rearOpen),
          int(slideOpen), v.pos.x, v.pos.z, v.yaw);
    bool viaRear = rearOpen && std::abs(l.x) < CARGO_X - 0.1f && l.z < CARGO_Z0 + 0.9f && l.z > CARGO_Z0 - 1.0f;
    bool viaSlide = slideOpen && l.x < -CARGO_X + 0.9f && l.x > -CARGO_X - 1.0f && l.z > -0.35f && l.z < CARGO_Z1 - 0.1f;
    if (v.active && (inCargo_ || viaRear || viaSlide)) {
      if (inside) {
        inCargo_ = true;
        // ściany paki (poza otworami drzwi) trzymają gracza w środku
        float r = 0.28f;
        float c = std::cos(v.yaw), s = std::sin(v.yaw);
        float lx = l.x, lz = l.z;
        bool atRear = rearOpen && std::abs(lx) < CARGO_X - 0.1f && lz < CARGO_Z0 + 0.6f;
        bool atSlide = slideOpen && lz > -0.35f && lz < CARGO_Z1 - 0.1f && lx < -CARGO_X + 0.6f;
        if (!atSlide) lx = std::clamp(lx, -CARGO_X + r, CARGO_X - r);
        else lx = std::min(lx, CARGO_X - r);
        if (!atRear) lz = std::clamp(lz, CARGO_Z0 + r, CARGO_Z1 - r);
        else lz = std::min(lz, CARGO_Z1 - r);
        // bęben z kablem przy lewej ścianie (oś w poprzek auta)
        vec2 dd(lx - -0.25f, lz - -1.6f);
        float dl = glm::length(dd), rr = 0.45f + r;
        if (dl < rr && dl > 1e-4f) {
          lx = -0.25f + dd.x / dl * rr;
          lz = -1.6f + dd.y / dl * rr;
        }
        walk_.pos.x = v.pos.x + lx * c + lz * s;
        walk_.pos.z = v.pos.z - lx * s + lz * c;
        return;
      }
      if (inCargo_ && !(viaRear || viaSlide)) inCargo_ = false;
      if (viaRear || viaSlide) return;   // w otworze drzwi: wchodzi / wychodzi
    }
    inCargo_ = false;
  }
  for (const Vehicle* v : {&ourVan_, &courier_, &pemVan_, &crewVan_, &tenantVan_, &staffVan_}) {
    if (!v->active) continue;
    float c = std::cos(v->yaw), s = std::sin(v->yaw);
    vec2 d(walk_.pos.x - v->pos.x, walk_.pos.z - v->pos.z);
    vec2 l(d.x * c - d.y * s, d.x * s + d.y * c);   // lokalnie: x w bok, y wzdłuż
    float hx = 1.0f + 0.35f, hz = 2.85f + 0.35f;
    if (std::abs(l.x) < hx && std::abs(l.y) < hz && walk_.pos.y < v->pos.y + 2.6f) {
      float px = hx - std::abs(l.x), pz = hz - std::abs(l.y);
      if (px < pz) l.x = (l.x >= 0 ? hx : -hx);
      else l.y = (l.y >= 0 ? hz : -hz);
      walk_.pos.x = v->pos.x + l.x * c + l.y * s;
      walk_.pos.z = v->pos.z - l.x * s + l.y * c;
    }
  }
}

void Game::vehicleModels(std::vector<std::pair<std::string, mat4>>& out) const {
  const auto& V = map_.base.station.van;
  if (!V.valid) return;
  for (const Vehicle* vp : {&ourVan_, &courier_, &pemVan_, &crewVan_, &tenantVan_, &staffVan_}) {
    const Vehicle& v = *vp;
    if (!v.active) continue;
    std::string c = v.courier ? "white" : "blue";
    const mat4& M = v.M;
    out.push_back({v.pem ? "van_body_pem" : v.crew ? "van_body_crew" : "van_body_" + c, M});
    if (v.pem || v.crew || v.tenant || v.staff) out.push_back({"van_pem_gear", M});   // bagażnik, kogut, skrzynie (PEM: maszt teleskopowy z sondą)
    out.push_back({"van_interior", M});
    auto hinge = [&](vec3 h, float ang) { return glm::rotate(glm::translate(M, h), ang, vec3(0, 1, 0)); };
    auto ease = [](float t) { return t * t * (3 - 2 * t); };
    out.push_back({"van_door_l_" + c, hinge(V.doorL, -1.25f * ease(v.doorL))});
    out.push_back({"van_door_r_" + c, hinge(V.doorR, 1.25f * ease(v.doorR))});
    vec3 so = V.slide + vec3(-0.07f * std::min(v.slide * 4.f, 1.f), 0, -1.3f * ease(v.slide));
    out.push_back({"van_slide_" + c, glm::translate(M, so)});
    out.push_back({"van_rear_rl_" + c, hinge(V.rearL, -1.75f * ease(v.rearL))});
    out.push_back({"van_rear_rr_" + c, hinge(V.rearR, 1.75f * ease(v.rearR))});
    for (int i = 0; i < 4; i++) {
      mat4 w = glm::translate(M, V.wheels[i]);
      if (i < 2) w = glm::rotate(w, v.steer, vec3(0, 1, 0));
      w = glm::rotate(w, v.spin, vec3(1, 0, 0));
      out.push_back({"van_wheel", w});
    }
    mat4 sw = glm::translate(M, V.steer);
    sw = glm::rotate(sw, 0.80f, vec3(1, 0, 0));   // jak w dostawczaku: prawie płasko, prostopadle do kolumny
    sw = glm::rotate(sw, -v.steer * 8.f, vec3(0, 0, 1));
    out.push_back({"van_steer", sw});
  }
}
