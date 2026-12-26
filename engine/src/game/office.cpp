// Siedziba firmy: rozbudowa bazy (blaszak → pawilon biurowy → biuro murowane → siedziba główna).
// Modele z assets/office (Blender: tools/blender/office*.py) stoją w układzie starego garażu, więc szafa, kable, gniazda
// i miejsce na sprzęt zostają tam, gdzie były. Tu: zamówienie i budowa, kolizje, podłogi, drzwi, komputery, szyld i korzyści.

#include "core/audio.h"
#include "core/core.h"
#include "game/game.h"
#include <cmath>
#include <cstring>
#include <map>
#include <stb_truetype.h>

namespace {
std::string fmtMoney(double v) {
  long x = long(std::llround(v));
  bool neg = x < 0;
  std::string s = std::to_string(neg ? -x : x), o;
  int n = 0;
  for (int i = int(s.size()) - 1; i >= 0; i--) {
    o.insert(o.begin(), s[i]);
    if (++n % 3 == 0 && i > 0) o.insert(0, " ");
  }
  return (neg ? "−" : "") + o + " zł";
}
std::string dstr(double minutes) {
  GameDate d = gameDate(minutes);
  char b[32];
  std::snprintf(b, sizeof(b), "%02d.%02d.%d", d.day, d.month, d.year);
  return b;
}

const float DOOR_Y = 2.68f, TRACK_Z = 2.18f, TRACK_R = 0.22f, PANEL = 0.44f, F0 = 0.12f;
// plac budowy i płyta fundamentowa (układ garażu: x, y w głąb)
const float YARD[4] = {-5.3f, -11.65f, -0.75f, -7.85f}, SLAB[4] = {-5.28f, -2.95f, -1.78f, 2.85f};
}  // namespace

const std::vector<Game::OfficeDef>& Game::officeDefs() {
  static const std::vector<OfficeDef> v = {
      {"Blaszak", "Garaż z blachy, od którego wszystko się zaczęło: szafa, biurko i miejsce na sprzęt.", 0, 0, 0, 0.f, 0.f, 12},
      {"Pawilon biurowy", "Ocieplony pawilon z wejściem ze szkła, dwoma biurkami, kanapą dla klientów i kącikiem kawowym. Szafa i skład sprzętu "
                          "zostają w części garażowej za nową bramą segmentową.", 85000, 1500, 12, 0.05f, 0.05f, 16},
      {"Biuro murowane", "Parterowy budynek z cegły pod dachówką: recepcja z poczekalnią, stół do narad, aneks kuchenny i Twoje biurko. Klienci traktują firmę poważniej, "
                         "a brygady mają porządne zaplecze.", 290000, 4000, 30, 0.12f, 0.10f, 22},
      {"Siedziba główna", "Dwie kondygnacje ze szklaną elewacją: na dole hol z recepcją i obsługa klienta, na piętrze centrum "
                          "nadzoru sieci ze ścianą ekranów, sala konferencyjna, strefa wypoczynku i Twoje biurko.", 1400000, 12000, 75, 0.20f, 0.15f, 32},
  };
  return v;
}

float Game::officeGrowth() const { return 1.f + officeDefs()[size_t(office_)].growth; }
float Game::officeTime() const { return 1.f - officeDefs()[size_t(office_)].speed; }
size_t Game::officeCrew() const { return size_t(officeDefs()[size_t(office_)].crew); }
float Game::officeCostMonth() const { return float(officeDefs()[size_t(office_)].upkeep); }

vec2 Game::toYard(vec3 p) const {
  const vec3 g = map_.base.garage;
  const float c = std::cos(map_.base.rotation), s = std::sin(map_.base.rotation), dx = p.x - g.x, dz = p.z - g.z;
  return vec2(dx * c - dz * s, -(dx * s + dz * c));
}

vec3 Game::fromYard(vec3 l) const {   // x, y w głąb, z od posadowienia
  const vec3 g = map_.base.garage;
  const float c = std::cos(map_.base.rotation), s = std::sin(map_.base.rotation), lz = -l.y;
  return vec3(g.x + l.x * c + lz * s, g.y + l.z, g.z - l.x * s + lz * c);
}

// obrys budynku na danym poziomie (dla blaszaka sama posadzka garażu)
vec4 Game::officeRect(int level) const {
  if (level <= 0 || level > int(map_.base.offices.size())) return vec4(-1.7f, -2.9f, 1.7f, 2.9f);
  vec4 r(1e9f, 1e9f, -1e9f, -1e9f);
  for (auto& f : map_.base.offices[size_t(level - 1)].floors)
    if (f[4] > 0.1f) r = vec4(std::min(r.x, f[0]), std::min(r.y, f[1]), std::max(r.z, f[2]), std::max(r.w, f[3]));
  return r;
}

bool Game::insideOffice(vec3 p) const {
  if (!map_.base.valid) return false;
  const vec2 l = toYard(p);
  const float z = p.y - map_.base.garage.y;
  if (office_ == 0) return std::abs(l.x) < 1.6f && std::abs(l.y) < 2.8f;
  for (auto& r : map_.base.offices[size_t(office_ - 1)].rooms)
    if (l.x > r[0] && l.x < r[2] && l.y > r[1] && l.y < r[3] && z > r[4] - 0.4f && z < r[5]) return true;
  return false;
}

// kolizje, podłogi i widoczność blaszaka dla bieżącego poziomu i budowy
void Game::applyOffice() {
  if (!map_.base.valid) return;
  const float rot = map_.base.rotation, gy = map_.base.garage.y;
  auto rect = [&](float x0, float y0, float x1, float y1, vec2& c, vec2& h) {
    const vec3 w = fromYard(vec3((x0 + x1) * 0.5f, (y0 + y1) * 0.5f, 0));
    c = vec2(w.x, w.z);
    h = vec2(std::abs(x1 - x0), std::abs(y1 - y0)) * 0.5f;
  };
  vec2 c, h;
  wq_.clearOffice();
  if (office_ == 0) {
    for (size_t i = 0; i < map_.base.colliders.size() && i < 8; i++) {
      auto& b = map_.base.colliders[i];
      wq_.addOfficeBox(vec2(b[0], b[1]), vec2(b[2], b[3]), b[4], -1e9f, 1e9f, b[5] > 0.5f ? 1 : 0);
    }
    rect(-1.85f, -3.195f, 1.85f, 3.045f, c, h);
    wq_.addOfficeFloor(c, h, rot, gy + 0.10f);   // posadzka garażu (wylewka 12 cm nad gruntem) – kable i gracz na betonie, nie pod nim
  } else {
    const OfficeLevel& L = map_.base.offices[size_t(office_ - 1)];
    for (auto& b : L.boxes) {
      rect(b[0], b[1], b[2], b[3], c, h);
      wq_.addOfficeBox(c, h, rot, b[4] < -8.f ? -1e9f : gy + b[4], b[5] > 90.f ? 1e9f : gy + b[5], b[6] > 0.5f ? 1 : 0);
    }
    for (auto& d : L.doors) {
      rect(d[0], d[1] - 0.05f, d[0] + d[3], d[1] + 0.05f, c, h);
      wq_.addOfficeBox(c, h, rot, -1e9f, gy + 2.5f, 2);
    }
    for (auto& f : L.floors) {
      rect(f[0], f[1], f[2], f[3], c, h);
      wq_.addOfficeFloor(c, h, rot, gy + f[4]);
    }
  }
  if (officeNext_ > 0) {   // plac budowy: ogrodzony, bez wstępu
    rect(YARD[0], YARD[1], YARD[2], YARD[3], c, h);
    wq_.addOfficeBox(c, h, rot, -1e9f, gy + 2.f, 0);
    if (office_ == 0) {
      rect(SLAB[0], SLAB[1], SLAB[2], SLAB[3], c, h);
      wq_.addOfficeBox(c, h, rot, -1e9f, gy + 1.1f, 0);
    }
  }
  const float old = office_ == 0 ? 1.f : 0.f;
  for (const char* n : {"base_garage", "base_garage_interior", "base_garage_door"}) renderer_.objects.setInstanceScale(n, old);
  if (office_ == 0) map_.base.computer = baseComputer_;
  buildOfficeSign();
}

// najbliższe wolne miejsce do stania koło punktu (układ garażu)
vec3 Game::officeSpot(vec2 at, float z) const {
  const float gy = map_.base.garage.y;
  for (float r = 0.f; r < 4.f; r += 0.15f)
    for (int k = 0; k < (r > 0 ? 24 : 1); k++) {
      const float a = float(k) * 0.2618f;
      const vec3 w = fromYard(vec3(at.x + r * std::sin(a), at.y - r * std::cos(a), z));
      const vec2 q(w.x, w.z), m = wq_.collide(q, 0.42f, w.y);
      if (glm::length(m - q) > 0.005f) continue;
      const float g = wq_.groundHeight(w.x, w.z, w.y + 0.5f);
      if (std::abs(g - gy - z) > 0.35f) continue;
      return vec3(w.x, g, w.z);
    }
  return fromYard(vec3(at.x, at.y, z));
}

vec3 Game::computerSpot(size_t i) const {   // gdzie stanąć przy komputerze
  if (office_ == 0) return officeSpot(vec2(0, 1.2f), F0);
  auto& pc = map_.base.offices[size_t(office_ - 1)].computers;
  const vec3 p = pc[std::min(i, pc.size() - 1)];
  return officeSpot(vec2(p.x, p.y), p.z - 1.05f);
}

bool Game::orderOffice(int level, std::string* why) {
  auto no = [&](const std::string& t) { if (why) *why = t; return false; };
  if (level <= office_ || level > int(map_.base.offices.size())) return no("Tę siedzibę już masz");
  if (officeNext_ > 0) return no("Trwa budowa – poczekaj na jej koniec");
  const OfficeDef& d = officeDefs()[size_t(level)];
  if (money_ < d.price) return no("Za mało pieniędzy – potrzeba " + fmtMoney(d.price));
  money_ -= d.price;
  monthCost_ += float(d.price);
  officeNext_ = level;
  officeStart_ = clock_.minutes;
  officeDone_ = clock_.minutes + d.days * 1440.0;
  applyOffice();
  clearOfficeSite(vec4(YARD[0], YARD[1], YARD[2], YARD[3]));
  if (office_ == 0) clearOfficeSite(vec4(SLAB[0], SLAB[1], SLAB[2], SLAB[3]));
  mail("Budimex-Telekom", "Rozbudowa siedziby: " + d.name,
       "Rozpoczynamy budowę. Koszt " + fmtMoney(d.price) + ", odbiór ok. " + dstr(officeDone_) + ". Do tego czasu pracujesz w dotychczasowym budynku, "
       "a szafa, kable i sprzęt zostają na miejscu – sieć działa bez przerwy. Po odbiorze utrzymanie budynku kosztuje " + fmtMoney(d.upkeep) + " miesięcznie.");
  toast("Zamówiono: " + d.name + " – odbiór " + dstr(officeDone_));
  return true;
}

// usuwa z obrysu to, co stałoby w ścianach: gracza, auto, kartony, doły
void Game::clearOfficeSite(vec4 r) {
  auto in = [&](vec3 p, float m) {
    const vec2 l = toYard(p);
    return l.x > r.x - m && l.x < r.z + m && l.y > r.y - m && l.y < r.w + m;
  };
  auto garage = [&](vec3 p) { const vec2 l = toYard(p); return std::abs(l.x) < 1.6f && std::abs(l.y) < 2.8f; };
  if (activeStation_ < 0) {
    int n = 0;
    for (auto& [id, p] : floorItems_)
      if (in(p, 0.3f) && !garage(p) && !vanCargo_.count(id)) {
        p = fromYard(vec3(3.2f + 0.75f * float(n % 6), -3.6f - 0.75f * float(n / 6), 0));
        p.y = map_.heightAt(p.x, p.z);
        n++;
      }
  }
  const size_t before = holes_.size();
  holes_.erase(std::remove_if(holes_.begin(), holes_.end(), [&](const Hole& h) { return in(vec3(h.a.x, 0, h.a.y), 0.2f) || in(vec3(h.b.x, 0, h.b.y), 0.2f); }), holes_.end());
  if (before != holes_.size()) LOG("siedziba: zasypane doły pod budową: %zu", before - holes_.size());
  if (ourVan_.active && in(ourVan_.pos, 1.6f)) {
    const auto& V = map_.base.station.van;
    ourVan_.pos = V.spawn;
    ourVan_.yaw = std::atan2(V.gate.x - V.spawn.x, V.gate.z - V.spawn.z);
    ourVan_.speed = 0;
    updateVehicleMatrix(ourVan_);
  }
}

void Game::finishOffice() {
  const OfficeDef& d = officeDefs()[size_t(officeNext_)];
  const bool atPc = panel_ == Interact::Computer;
  office_ = officeNext_;
  officeNext_ = 0;
  applyOffice();
  if (!map_.base.offices[size_t(office_ - 1)].computers.empty()) map_.base.computer = fromYard(map_.base.offices[size_t(office_ - 1)].computers[0]);
  const vec4 r = officeRect(office_);
  clearOfficeSite(r);
  if (mode_ == Mode::Walk && !inVan_ && !climbing_) {
    const vec2 l = toYard(walk_.pos);
    if (atPc) walk_.pos = computerSpot(0);
    else if (l.x > r.x - 0.5f && l.x < r.z + 0.5f && l.y > r.y - 0.5f && l.y < r.w + 0.5f)
      walk_.pos = std::abs(l.x) < 1.6f && std::abs(l.y) < 2.7f ? officeSpot(l, F0) : officeSpot(vec2(-2.6f, r.y - 1.4f), 0.05f);
    walk_.vel = vec3(0);
  }
  std::string b = "Odbiór techniczny zakończony, klucze są Twoje. Klientów przybywa o " + std::to_string(int(std::lround(d.growth * 100.f))) +
                  "% szybciej, brygady kończą zlecenia o " + std::to_string(int(std::lround(d.speed * 100.f))) + "% wcześniej, a zatrudnić możesz do " +
                  std::to_string(d.crew) + " monterów. Utrzymanie: " + fmtMoney(d.upkeep) + " miesięcznie.";
  LOG("siedziba: poziom %d gotowy, gracz %.2f %.2f (układ bazy), komputer %.2f m", office_, toYard(walk_.pos).x, toYard(walk_.pos).y,
      glm::length(map_.base.computer - walk_.pos));
  mail("Budimex-Telekom", "Nowa siedziba gotowa: " + d.name, b);
  toast("Nowa siedziba gotowa: " + d.name + "!");
}

void Game::updateOffice(float dt) {
  if (!map_.base.valid) return;
  if (const char* wt = std::getenv("OFFICE_WALK"); wt && frameNo_ == 30) {   // test: przejście punktami „x,y;x,y…” (układ garażu) z kolizjami jak u gracza
    wq_.setSlideOpen(true);
    float x, y, px = 0, py = 0;
    int n = 0;
    vec3 f(0);
    for (const char* s = wt; s && std::sscanf(s, "%f,%f", &x, &y) == 2; s = std::strchr(s, ';') ? std::strchr(s, ';') + 1 : nullptr, n++) {
      if (n == 0) {
        f = officeSpot(vec2(x, y), 0.05f);
        px = x, py = y;
        LOG("spacer: start %.2f %.2f, wysokość %.2f", toYard(f).x, toYard(f).y, f.y - map_.base.garage.y);
        continue;
      }
      int k = 0;
      float maxUp = 0;
      for (; k < 900; k++) {
        const vec2 l = toYard(f), d = vec2(x, y) - l;
        if (glm::length(d) < 0.08f) break;
        const vec3 q = fromYard(vec3(l + glm::normalize(d) * 0.05f, 0));
        const vec2 c = wq_.collide(vec2(q.x, q.z), 0.4f, f.y);
        const float g = wq_.groundHeight(c.x, c.y, f.y);
        maxUp = std::max(maxUp, std::abs(g - f.y));
        f = vec3(c.x, g, c.y);
      }
      LOG("spacer: %.1f,%.1f → %.1f,%.1f: %s, stoi %.2f %.2f wysokość %.2f, największy stopień %.2f", px, py, x, y, k < 900 ? "przeszedł" : "ZABLOKOWANY", toYard(f).x,
          toYard(f).y, f.y - map_.base.garage.y, maxUp);
      px = x, py = y;
    }
  }
  if (officeNext_ > 0 && clock_.minutes >= officeDone_ && !climbing_) finishOffice();
  // drzwi wejściowe rozsuwają się przed graczem
  float want = 0;
  if (office_ > 0) {
    const OfficeLevel& L = map_.base.offices[size_t(office_ - 1)];
    if (mode_ == Mode::Walk && !L.doors.empty()) {
      auto& d = L.doors[0];
      const vec2 l = toYard(walk_.pos);
      if (glm::length(l - vec2(d[0] + d[3] * 0.5f, d[1])) < 2.2f && walk_.pos.y < map_.base.garage.y + 1.5f) want = 1;
    }
    // komputer: ten, przy którym stoi gracz
    float best = 1e9f;
    if (panel_ != Interact::Computer)
      for (auto& p : L.computers) {
        const vec3 w = fromYard(p);
        if (const float q = glm::length(w - cam_.position); q < best) best = q, map_.base.computer = w;
      }
  }
  const float was = officeDoorT_;
  officeDoorT_ += std::clamp(want - officeDoorT_, -dt * 1.3f, dt * 1.8f);
  if (was <= 0.f && officeDoorT_ > 0.f) {
    const vec3 p = cam_.position;
    audio::play("rack_door", 0.35f, 0.7f, &p);
  }
  wq_.setSlideOpen(officeDoorT_ > 0.35f);
}

void Game::officeModels(std::vector<std::pair<std::string, mat4>>& out) {
  if (!map_.base.valid) return;
  const mat4 M = glm::rotate(glm::translate(mat4(1), map_.base.garage), map_.base.rotation, vec3(0, 1, 0));
  if (officeNext_ > 0) {
    out.push_back({"siedziba_budowa", M});
    if (office_ == 0) out.push_back({"siedziba_fundament", M});
  }
  if (office_ == 0) return;
  const std::string n = "siedziba_" + std::to_string(office_);
  const float dist = glm::length(cam_.position - map_.base.garage);
  out.push_back({n, M});
  if (dist < 70.f) out.push_back({n + "_w", M});
  if (dist < 160.f) {
    out.push_back({"siedziba_szafa", M});
    // brama segmentowa: panele jadą w górę, przez łuk i pod sufit
    const float e = doorT_ * doorT_ * (3 - 2 * doorT_), arc = TRACK_R * 1.5708f;
    for (int k = 0; k < 5; k++) {
      const float s = F0 + PANEL * (float(k) + 0.5f) + 2.2f * e;
      float z = s, in = 0, a = 0;
      if (s > TRACK_Z + arc) z = TRACK_Z + TRACK_R, in = TRACK_R + s - TRACK_Z - arc, a = 1.5708f;
      else if (s > TRACK_Z) a = (s - TRACK_Z) / TRACK_R, z = TRACK_Z + TRACK_R * std::sin(a), in = TRACK_R * (1.f - std::cos(a));
      out.push_back({k == 0 ? "siedziba_brama_dol" : "siedziba_brama", glm::rotate(glm::translate(M, vec3(0, z, DOOR_Y - in)), -a, vec3(1, 0, 0))});
    }
    for (auto& d : map_.base.offices[size_t(office_ - 1)].doors) {
      const float e2 = officeDoorT_ * officeDoorT_ * (3 - 2 * officeDoorT_);
      out.push_back({"siedziba_drzwi", glm::translate(M, vec3(d[0] + d[4] * e2 * (d[3] - 0.08f), d[2], -d[1]))});
    }
  }
  if (dist < 40.f) {
    // przepusty w ścianie tam, gdzie przechodzą przez nią kable do szafy
    if (activeStation_ < 0 && (glandRev_ != ropeRev_ || glandLevel_ != office_)) {
      glandRev_ = ropeRev_;
      glandLevel_ = office_;
      glands_.clear();
      for (auto& r : ropes_)
        for (size_t i = 1; i < r.p.size(); i++) {
          const vec2 a = toYard(r.p[i - 1]), b = toYard(r.p[i]);
          if ((a.x - 1.67f) * (b.x - 1.67f) > 0 || std::abs(a.x - b.x) < 1e-4f) continue;
          const float t = (1.67f - a.x) / (b.x - a.x), y = glm::mix(a.y, b.y, t), z = glm::mix(r.p[i - 1].y, r.p[i].y, t) - map_.base.garage.y;
          if (std::abs(y) > 2.8f || z > 2.7f || z < -0.05f) continue;
          bool near = false;
          for (auto& g : glands_) near |= glm::length(vec2(g.y - y, g.z - z)) < 0.07f;
          if (!near) glands_.push_back(vec3(1.56f, y, z));
        }
    }
    for (auto& g : glands_) {
      out.push_back({"siedziba_przepust", glm::translate(M, vec3(1.78f, g.z, -g.y))});
      out.push_back({"siedziba_przepust", glm::rotate(glm::translate(M, vec3(1.6f, g.z, -g.y)), 3.14159f, vec3(0, 1, 0))});
    }
  }
}

void Game::officeLight(RenderParams& p) const {
  const float r = map_.base.rotation;
  const vec3 g = map_.base.garage;
  p.interiorA = vec4(g.x, g.z, std::cos(r), std::sin(r));
  p.lamp = vec4(map_.base.lamp, 5.5f);
  if (office_ > 0 || officeNext_ > 0) {   // pod budynkiem i na chodnikach nie rośnie trawa
    vec4 q = office_ > 0 ? officeRect(office_) - vec4(0.15f, 2.8f, -0.15f, -0.15f) : vec4(SLAB[0], SLAB[1], SLAB[2], SLAB[3]);
    if (officeNext_ > 0) q.x = std::min(q.x, YARD[0]), q.y = YARD[1];
    p.officeRect = vec4(q.x, -q.w, q.z, -q.y);
  }
  if (office_ == 0) {
    p.interiorB[0] = vec4(0, 0, 1.6f, 2.8f);
    p.interiorY[0] = vec4(g.y + 0.05f, g.y + 2.8f, 0, 0);
    p.doorOpen = doorT_;
    return;
  }
  int i = 0;
  for (auto& q : map_.base.offices[size_t(office_ - 1)].rooms) {
    if (i >= 3) break;
    p.interiorB[i] = vec4((q[0] + q[2]) * 0.5f, -(q[1] + q[3]) * 0.5f, (q[2] - q[0]) * 0.5f, (q[3] - q[1]) * 0.5f);
    p.interiorY[i] = vec4(g.y + q[4] - 0.07f, g.y + q[5] + 0.1f, 0, 0);
    i++;
  }
  p.doorOpen = std::max(doorT_, 0.6f);
  static const float lampMul = std::getenv("OFFICE_LAMP") ? float(std::atof(std::getenv("OFFICE_LAMP"))) : 2.6f;
  p.officeLamps = lampMul;
  if (!signMesh_.empty()) {
    p.signMesh = &signMesh_;
    p.signRev = signRev_;
    p.signGlow = (office_ == 3 ? 0.05f : 0.15f) + (office_ == 3 ? 3.5f : 1.6f) * p.env.night;
  }
}

// litery 3D z nazwą operatora: obrysy z czcionki, przód z pasów między wierzchołkami, boki z krawędzi
void Game::buildOfficeSign() {
  signMesh_.clear();
  signRev_++;
  signName_ = opName_;
  if (office_ == 0) return;
  static std::string ttf;
  if (ttf.empty() && !core::readFile(core::asset("fonts/InterDisplay-Bold.ttf"), ttf)) return;
  stbtt_fontinfo f;
  if (!stbtt_InitFont(&f, reinterpret_cast<const unsigned char*>(ttf.data()), 0)) return;
  std::vector<int> cps;
  for (size_t i = 0; i < opName_.size();) {
    const unsigned char c = (unsigned char)opName_[i];
    const int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    int cp = n == 1 ? c : c & (0xFF >> (n + 1));
    for (int k = 1; k < n && i + size_t(k) < opName_.size(); k++) cp = (cp << 6) | (opName_[i + size_t(k)] & 0x3F);
    cps.push_back(cp);
    i += size_t(n);
  }
  float width = 0;
  for (size_t i = 0; i < cps.size(); i++) {
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&f, cps[i], &adv, &lsb);
    width += float(adv) + (i + 1 < cps.size() ? float(stbtt_GetCodepointKernAdvance(&f, cps[i], cps[i + 1])) : 0.f);
  }
  int bx0, by0, bx1, by1;
  stbtt_GetCodepointBox(&f, 'H', &bx0, &by0, &bx1, &by1);
  if (width <= 0) return;
  for (auto& S : map_.base.offices[size_t(office_ - 1)].signs) {
    const float sc = std::min(S.h / float(by1), S.w / width), y0 = -float(by1) * 0.5f;
    const bool jasna = office_ == 3;   // na białej elewacji litery granatowe, na ciemnej i ceglanej białe
    const vec3 col = jasna ? vec3(0.03f, 0.20f, 0.52f) : vec3(0.93f, 0.95f, 0.97f), side = jasna ? vec3(0.02f, 0.08f, 0.2f) : vec3(0.10f, 0.22f, 0.42f);
    const glm::mat3 R = glm::mat3(glm::rotate(mat4(1), map_.base.rotation, vec3(0, 1, 0)));
    auto tri = [&](vec3 a, vec3 b, vec3 c, vec3 n, vec3 k) {
      for (vec3 p : {a, b, c}) {
        const vec3 w = fromYard(p), nn = R * vec3(n.x, n.z, -n.y);
        for (float v : {w.x, w.y, w.z, nn.x, nn.y, nn.z, k.x, k.y, k.z}) signMesh_.push_back(v);
      }
    };
    float pen = -width * 0.5f;
    for (size_t i = 0; i < cps.size(); i++) {
      stbtt_vertex* v = nullptr;
      const int n = stbtt_GetCodepointShape(&f, cps[i], &v);
      std::vector<std::pair<vec2, vec2>> E;
      vec2 cur(0), first(0);
      for (int k = 0; k < n; k++) {
        const vec2 q(v[k].x, v[k].y);
        if (v[k].type == STBTT_vmove) first = cur = q;
        else if (v[k].type == STBTT_vline) E.push_back({cur, q}), cur = q;
        else {
          const vec2 c1(v[k].cx, v[k].cy), c2(v[k].cx1, v[k].cy1), a = cur;
          for (int s = 1; s <= 5; s++) {
            const float t = float(s) / 5.f, u = 1 - t;
            const vec2 w = v[k].type == STBTT_vcurve ? u * u * a + 2 * u * t * c1 + t * t * q : u * u * u * a + 3 * u * u * t * c1 + 3 * u * t * t * c2 + t * t * t * q;
            E.push_back({cur, w});
            cur = w;
          }
        }
      }
      (void)first;
      stbtt_FreeShape(&f, v);
      auto at = [&](vec2 q, float d) { return vec3(S.p.x + (pen + q.x) * sc, S.p.y - d, S.p.z + (q.y + y0) * sc); };
      std::vector<float> ys;
      for (auto& [a, b] : E) ys.push_back(a.y);
      std::sort(ys.begin(), ys.end());
      ys.erase(std::unique(ys.begin(), ys.end(), [](float a, float b) { return b - a < 0.5f; }), ys.end());
      for (size_t k = 1; k < ys.size(); k++) {
        const float lo = ys[k - 1], hi = ys[k], mid = (lo + hi) * 0.5f;
        struct X { float m, l, h; int d; };
        std::vector<X> xs;
        for (auto& [a, b] : E) {
          if ((a.y > mid) == (b.y > mid)) continue;
          auto xAt = [&, a = a, b = b](float y) { return a.x + (b.x - a.x) * std::clamp((y - a.y) / (b.y - a.y), 0.f, 1.f); };
          xs.push_back({xAt(mid), xAt(lo), xAt(hi), b.y > a.y ? 1 : -1});
        }
        std::sort(xs.begin(), xs.end(), [](const X& a, const X& b) { return a.m < b.m; });
        int w = 0;
        for (size_t q = 0; q + 1 < xs.size(); q++) {
          w += xs[q].d;
          if (w == 0) continue;
          const vec3 A = at(vec2(xs[q].l, lo), S.depth), B = at(vec2(xs[q + 1].l, lo), S.depth), C = at(vec2(xs[q + 1].h, hi), S.depth), D = at(vec2(xs[q].h, hi), S.depth);
          tri(A, B, C, vec3(0, -1, 0), col);
          tri(A, C, D, vec3(0, -1, 0), col);
        }
      }
      for (auto& [a, b] : E) {
        const vec2 t = b - a;
        if (glm::length(t) < 0.5f) continue;
        const vec3 nn(glm::normalize(vec2(-t.y, t.x)), 0), N(nn.x, 0, nn.y);   // kontury TrueType: wnętrze po prawej
        tri(at(a, 0), at(b, 0), at(b, S.depth), N, side);
        tri(at(a, 0), at(b, S.depth), at(a, S.depth), N, side);
      }
      int adv, lsb;
      stbtt_GetCodepointHMetrics(&f, cps[i], &adv, &lsb);
      pen += float(adv) + (i + 1 < cps.size() ? float(stbtt_GetCodepointKernAdvance(&f, cps[i], cps[i + 1])) : 0.f);
    }
  }
}
