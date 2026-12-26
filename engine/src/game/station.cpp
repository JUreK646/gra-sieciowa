// Stacja bazowa: kable 3D (fizyka liny), porty, kartony z urządzeniami, montaż w szafie pod wieżą,
// wchodzenie po drabinie na podest. Funkcje klasy Game (patrz game.h).

#include "game/game.h"
#include "core/audio.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
constexpr float LONG_CABLE_M = 90.f;  // kabel z bębna
constexpr float PATCH_M = 3.0f;       // patchcord
constexpr float AC_CABLE_M = 45.f;    // przewód 230 V z bębna
constexpr float TOWER_CABLE_M = 80.f; // światłowód / kabel DC do RRU
constexpr float JUMPER_M = 3.0f;      // jumper RF 1/2" (sięga też do anteny na drugim maszcie)
constexpr float RF_SEAT = 0.026f;   // o tyle złącze 7/16 nachodzi na gniazdo (środek wtyku jest 3 cm przed końcem gniazda)
const char* SECTOR_NAME[9] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};
const vec3 ROPE_COLORS[5] = {vec3(0.05f, 0.25f, 0.8f), vec3(0.85f, 0.7f, 0.05f), vec3(0.75f, 0.06f, 0.05f),
                             vec3(0.08f, 0.55f, 0.12f), vec3(0.03f, 0.03f, 0.035f)};

float rayDist(vec3 o, vec3 d, vec3 p, float& along) {
  along = glm::dot(p - o, d);
  return glm::length(p - (o + d * along));
}

mat4 placeMatrix(vec3 pos, float rot) {
  mat4 m = glm::translate(mat4(1), pos);
  return glm::rotate(m, rot, vec3(0, 1, 0));
}
}  // namespace

// ------------------------------------------------------------------ porty

const DeviceDef* Game::deviceDef(const std::string& id) const {
  for (auto& d : map_.base.station.devices)
    if (d.id == id) return &d;
  return nullptr;
}

bool Game::portWorld(const std::string& key, vec3& pos) const {
  if (const RackPort* p = findPort(key)) {
    pos = p->pos;
    return true;
  }
  for (auto& p : map_.base.station.ddf)
    if (p.id == key) {
      pos = p.pos;
      return true;
    }
  auto dot = key.find('.');
  if (dot == std::string::npos) return false;
  std::string dev = key.substr(0, dot), port = key.substr(dot + 1);
  const auto& S = map_.base.station;
  for (size_t si = 0; si < S.slots.size(); si++) {
    if (slotDevice_.size() <= si || slotDevice_[si] != dev) continue;
    const DeviceDef* dd = deviceDef(dev);
    if (!dd) return false;
    for (size_t k = 0; k < dd->ports.size(); k++)
      if (dd->ports[k].first == port) {
        mat4 m = slotMatrix(int(si));
        pos = vec3(m * vec4(dd->portLocal[k], 1));
        return true;
      }
  }
  return false;
}

std::vector<std::pair<std::string, std::string>> Game::allPorts() const {
  std::vector<std::pair<std::string, std::string>> out;
  for (auto& d : map_.base.rackDevices)
    for (auto& p : d.ports) out.push_back({d.id + "." + p.id, d.name + " – " + p.name});
  for (auto& p : map_.base.station.ddf) out.push_back({p.id, p.name});
  const auto& S = map_.base.station;
  for (size_t si = 0; si < S.slots.size() && si < slotDevice_.size(); si++) {
    if (slotDevice_[si].empty()) continue;
    if (const DeviceDef* dd = deviceDef(slotDevice_[si]))
      for (auto& p : dd->ports) out.push_back({dd->id + "." + p.first, dd->name + " – " + p.second});
  }
  return out;
}

bool Game::portBusy(const std::string& key) const {
  for (auto& r : ropes_)
    if ((r.a.att == 2 && r.a.port == key) || (r.b.att == 2 && r.b.port == key)) return true;
  return false;
}

vec3 Game::handPos() const {
  vec3 f = cam_.forward();
  vec3 r = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
  vec3 u = glm::cross(r, f);
  return cam_.position + f * 0.45f + r * 0.22f - u * 0.22f;
}

// ------------------------------------------------------------------ inicjalizacja

void Game::initStation() {
  const auto& S = map_.base.station;
  if (!S.valid) return;
  slotDevice_.assign(S.slots.size(), "");
  baseDeviceCount_ = S.devices.size();
  map_.base.station.cabRot = map_.base.rotation;
  baseTowerPos_ = S.ladderBottom;
  {
    vec3 f = S.cabFront - S.cabPos;
    float c = std::cos(-map_.base.rotation), sn = std::sin(-map_.base.rotation);
    vec3 fl(f.x * c + f.z * sn, 0, -f.x * sn + f.z * c);   // obrót o −rot wokół Y
    cabFrontAng_ = std::atan2(fl.x, fl.z);
  }
  baseStore_.rails = true;
  // zawias drzwi szafy względem szafy (te same drzwi na stacjach z działek)
  for (auto& g : map_.groups)
    if (g.proto == "tower_cab_door" && g.count > 0) {
      const float* d = &map_.instances[size_t(g.offset) * map_.instStride];
      mat4 inv = glm::inverse(glm::rotate(glm::translate(mat4(1), S.cabPos), map_.base.rotation, vec3(0, 1, 0)));
      cabDoorLocal_ = vec3(inv * vec4(d[0], d[1], d[2], 1));
    }
  floorItems_.clear();
  for (auto& [id, pos] : S.items) floorItems_.push_back({id, pos});
  wq_.setPlatform(S.platform, S.platformN, S.platformH);
  baseComputer_ = map_.base.computer;
  applyOffice();   // ściany i posadzka bazy (blaszak albo siedziba)
  if (map_.base.valid) {
    float r = map_.base.rotation;
    // cokół szafy stacji
    wq_.addFloor(vec2(S.cabPos.x, S.cabPos.z), vec2(0.6f, 0.55f), r, S.cabPos.y + 0.22f);
  }
  initVehicles();
  initPlots();
  initRivals();
}

// ------------------------------------------------------------------ fizyka lin

std::string Game::portType(const std::string& key) const {
  if (const RackPort* p = findPort(key)) return p->type;
  for (auto& p : map_.base.station.ddf)
    if (p.id == key) return p.type;
  auto dot = key.find('.');
  if (dot == std::string::npos) return "rj45";
  if (const DeviceDef* dd = deviceDef(key.substr(0, dot)))
    for (size_t k = 0; k < dd->ports.size(); k++)
      if (dd->ports[k].first == key.substr(dot + 1)) return k < dd->portType.size() ? dd->portType[k] : "rj45";
  return "rj45";
}

vec3 Game::portDir(const std::string& key) const {
  if (const RackPort* p = findPort(key))
    return p->hasDir ? p->dir : rackFront();
  auto dot = key.find('.');
  if (dot != std::string::npos) {
    std::string dev = key.substr(0, dot), port = key.substr(dot + 1);
    int si = slotOf(dev);
    const DeviceDef* dd = si >= 0 ? deviceDef(dev) : nullptr;
    if (dd)
      for (size_t k = 0; k < dd->ports.size(); k++)
        if (dd->ports[k].first == port && k < dd->portDirLocal.size())
          return glm::normalize(glm::mat3(slotMatrix(si)) * dd->portDirLocal[k]);
  }
  return rackFront();
}

mat4 Game::slotMatrix(int i) const {
  const auto& sl = map_.base.station.slots[i];
  return placeMatrix(sl.origin, sl.tower ? sl.rot : sl.garage ? map_.base.rotation : map_.base.station.cabRot);
}

int Game::slotOf(const std::string& dev) const {
  for (size_t i = 0; i < slotDevice_.size(); i++)
    if (slotDevice_[i] == dev) return int(i);
  return -1;
}

bool Game::onPlatform() const {
  const auto& S = map_.base.station;
  return S.valid && !climbing_ && walk_.pos.y > S.platformH - 0.6f;
}

vec3 Game::hookPos() const {
  const auto& S = map_.base.station;
  float g = wq_.groundHeight(S.hoistBottom.x, S.hoistBottom.z, S.hoistBottom.y + 1.f);
  vec3 lo(S.hoistBottom.x, g + 1.0f, S.hoistBottom.z), hi = S.hoistTop - vec3(0, 0.5f, 0);
  return glm::mix(lo, hi, hoistT_);
}

float Game::sectorAzimuth(int sector) const {
  for (auto& sl : map_.base.station.slots)
    if (sl.tower && sl.sector == sector) {
      // przód urządzenia = lokalne +Z; północ = -Z świata
      float az = glm::degrees(std::atan2(std::sin(sl.rot), -std::cos(sl.rot)));
      return az < 0 ? az + 360.f : az;
    }
  return 0;
}

bool Game::towerRope(const Rope& r) const {
  if (r.type != 4 && r.type != 6) return false;
  if (r.a.att != 2 || r.b.att != 2) return false;
  int aa = portArea(r.a.port), ab = portArea(r.b.port);
  return (aa == 3 && ab == 2) || (aa == 2 && ab == 3);
}

bool Game::buildRoute(const Rope& r, std::vector<vec3>& pts) const {
  const auto& S = map_.base.station;
  if (S.cableRoute.size() < 6) return false;
  bool aTower = portArea(r.a.port) == 3;
  const std::string& kc = aTower ? r.b.port : r.a.port;
  const std::string& kt = aTower ? r.a.port : r.b.port;
  vec3 pc, pt;
  if (!portWorld(kc, pc) || !portWorld(kt, pt)) return false;
  vec3 dc = portDir(kc), dt = portDir(kt);
  float off = r.type == 6 ? 0.02f : 0.012f;
  int si = slotOf(kt.substr(0, kt.find('.')));
  int sec = si >= 0 ? S.slots[si].sector : 0;
  if (sec < 0 || sec >= int(S.sectorRoutes.size())) return false;
  std::vector<vec3> key;
  key.push_back(pc + dc * off);
  vec3 q = pc + dc * 0.09f;
  key.push_back(q);
  size_t firstLane = key.size();
  key.push_back(vec3(S.cableRoute[0].x, q.y, S.cableRoute[0].z));   // w bok szafy, do pionowego kanału
  for (auto& v : S.cableRoute) key.push_back(v);
  for (auto& v : S.sectorRoutes[sec]) key.push_back(v);
  size_t lastLane = key.size() - 1;
  key.push_back(pt + dt * 0.12f);
  key.push_back(pt + dt * off);
  // każdy kabel ma swój tor w wiązce: obok siebie na szczeblach mostu i drabinki kablowej
  {
    vec2 tc(0);
    for (int i = 0; i < S.platformN; i++) tc += vec2(S.platform[i].x, S.platform[i].z) / float(S.platformN);
    vec2 rad = glm::normalize(vec2(S.cableRoute[4].x, S.cableRoute[4].z) - tc + vec2(1e-5f, 0));
    vec3 across(-rad.y, 0, rad.x);   // w poprzek drabinki kablowej na wieży
    float lat = (float(r.lane % 6) - 2.5f) * 0.024f;
    float rad0 = r.type == 6 ? 0.006f : 0.0035f;
    std::vector<vec3> shifted = key;
    for (size_t i = firstLane; i <= lastLane; i++) {
      vec3 t = glm::normalize(key[std::min(i + 1, key.size() - 1)] - key[i - 1] + vec3(1e-6f, 0, 0));
      vec3 o = std::abs(t.y) < 0.7f ? glm::normalize(glm::cross(t, vec3(0, 1, 0)) + vec3(1e-6f, 0, 0)) : across;
      float lift = std::abs(t.y) < 0.7f ? rad0 - 0.012f : 0.f;   // leży na szczeblach, nie unosi się
      shifted[i] = key[i] + o * lat + vec3(0, lift, 0);
    }
    key = shifted;
  }
  // gęsto (co ≤ 0.3 m), zachowując wszystkie punkty załamania
  std::vector<vec3> out{key[0]};
  for (size_t i = 1; i < key.size(); i++) {
    float L = glm::length(key[i] - key[i - 1]);
    int n = std::max(1, int(std::ceil(L / 0.3f)));
    for (int k = 1; k <= n; k++) out.push_back(glm::mix(key[i - 1], key[i], k / float(n)));
  }
  if (aTower) std::reverse(out.begin(), out.end());
  pts = out;
  return true;
}

int Game::layCables(bool quiet) {
  int laid = 0;
  float spare = 0;
  std::string err;
  int lanes = 0;
  for (auto& r : ropes_)
    if (r.routed) lanes = std::max(lanes, r.lane + 1);
  for (auto& r : ropes_) {
    if (!towerRope(r) || r.routed) continue;
    std::vector<vec3> pts;
    r.lane = lanes;
    if (!buildRoute(r, pts)) continue;
    lanes++;
    float need = 0;
    for (size_t i = 1; i < pts.size(); i++) need += glm::length(pts[i] - pts[i - 1]);
    float have = r.seg * float(r.p.size() - 1);
    // kabel z bębna sam się wydłuża do długości trasy (do pełnej długości z bębna), nadmiar idzie w pętlę serwisową
    if (need > TOWER_CABLE_M) {
      char buf[128];
      std::snprintf(buf, sizeof(buf), "Trasa ma %.0f m – dłuższa niż cały kabel z bębna (%.0f m)", need, TOWER_CABLE_M);
      err = buf;
      continue;
    }
    spare += std::max(0.f, std::min(have, TOWER_CABLE_M) - need);
    r.p = pts;
    r.prev = pts;
    r.maxNodes = int(pts.size());
    r.routed = true;
    laid++;
  }
  if (laid > 0) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "Ułożono %d kabl%s na drabince kablowej i przymocowano obejmami (zapas %.0f m zwinięty w pętle serwisowe)", laid,
                  laid == 1 ? "" : (laid < 5 ? "e" : "i"), spare);
    toast(buf);
  } else if (quiet) {
  } else if (!err.empty()) {
    toast(err);
  } else {
    toast("Brak kabli do ułożenia – najpierw wepnij oba końce (szafa stacji ↔ RRU)");
  }
  return laid;
}

int Game::portArea(const std::string& key) const {
  if (key.rfind("panel.", 0) == 0) return 0;   // rozdzielnica na ścianie garażu
  if (key.rfind("meter.", 0) == 0) return 0;   // licznik przy bramie stacji na działce
  if (findPort(key)) return 1;
  auto dot = key.find('.');
  std::string dev = dot == std::string::npos ? key : key.substr(0, dot);
  const auto& S = map_.base.station;
  for (size_t si = 0; si < S.slots.size() && si < slotDevice_.size(); si++)
    if (slotDevice_[si] == dev) return S.slots[si].tower ? 3 : S.slots[si].garage ? 1 : 2;
  return 2;   // DDF i reszta szafy stacji
}

bool Game::portReachable(const std::string& key) const {
  int a = portArea(key);
  return a == 0 || (a == 1 && rackOpen_) || (a == 2 && cabOpen_) || (a == 3 && onPlatform());
}

// Gładka krzywa przez punkty (Catmull–Rom, parametryzacja dośrodkowa – bez pętelek przy nierównych odstępach),
// potem węzły co stały odcinek (seg – jego długość).
std::vector<vec3> Game::smoothCable(const std::vector<vec3>& key, float step, float& seg) {
  std::vector<vec3> d;
  const int K = int(key.size());
  for (int i = 0; i + 1 < K; i++) {
    const vec3 p0 = key[size_t(std::max(i - 1, 0))], p1 = key[size_t(i)], p2 = key[size_t(i + 1)], p3 = key[size_t(std::min(i + 2, K - 1))];
    auto kn = [](vec3 a, vec3 b) { return std::max(std::sqrt(glm::length(b - a)), 1e-3f); };
    const float t1 = kn(p0, p1), t2 = t1 + kn(p1, p2), t3 = t2 + kn(p2, p3);
    for (int q = 0; q < 12; q++) {
      const float t = t1 + (t2 - t1) * float(q) / 12.f;
      const vec3 a1 = p0 + (p1 - p0) * (t / t1), a2 = p1 + (p2 - p1) * ((t - t1) / (t2 - t1)), a3 = p2 + (p3 - p2) * ((t - t2) / (t3 - t2));
      const vec3 b1 = a1 + (a2 - a1) * (t / t2), b2 = a2 + (a3 - a2) * ((t - t1) / (t3 - t1));
      d.push_back(b1 + (b2 - b1) * ((t - t1) / (t2 - t1)));
    }
  }
  d.push_back(key.back());
  float len = 0;
  for (size_t i = 1; i < d.size(); i++) len += glm::length(d[i] - d[i - 1]);
  const int n = std::max(8, int(std::round(len / step)) + 1);
  seg = len / float(n - 1);
  std::vector<vec3> out;
  size_t k = 0;
  float acc = 0;
  for (int i = 0; i < n; i++) {
    const float want = len * float(i) / float(n - 1);
    while (k + 2 < d.size() && acc + glm::length(d[k + 1] - d[k]) < want) acc += glm::length(d[k + 1] - d[k]), k++;
    const float l = std::max(glm::length(d[k + 1] - d[k]), 1e-6f);
    out.push_back(glm::mix(d[k], d[k + 1], std::clamp((want - acc) / l, 0.f, 1.f)));
  }
  return out;
}

bool Game::routeJumper(Rope& r) {
  const auto& S = map_.base.station;
  auto devOf = [&](const std::string& port) { return port.substr(0, port.find('.')); };
  int si = -1;
  bool rev = false;   // RRU na końcu b
  for (int e = 0; e < 2 && si < 0; e++) {
    const std::string dev = devOf(e ? r.b.port : r.a.port);
    const DeviceDef* dd = deviceDef(dev);
    int k = slotOf(dev);
    if (dd && dd->category == "rru" && k >= 0 && S.slots[size_t(k)].tower) si = k, rev = e == 1;
  }
  if (si < 0) return false;
  const std::string& rp = rev ? r.b.port : r.a.port;
  const std::string& ap = rev ? r.a.port : r.b.port;
  const int ai = slotOf(devOf(ap));
  const DeviceDef* dd = deviceDef(devOf(rp));
  vec3 pr, pa;
  if (ai < 0 || !S.slots[size_t(ai)].tower || S.slots[size_t(ai)].accepts != "antenna" || !portWorld(rp, pr) || !portWorld(ap, pa)) return false;
  auto mi = map_.meshes.find(dd->proto);
  if (mi == map_.meshes.end()) return false;
  const vec3 lo = mi->second.bmin, hi = mi->second.bmax;   // obudowa RRU w jej układzie (x – szerokość, z – przód)
  const mat4 M = slotMatrix(si), Mi = glm::inverse(M);
  const vec3 P = vec3(Mi * vec4(pr, 1)), A = vec3(Mi * vec4(pa, 1));
  const vec3 da = glm::normalize(glm::mat3(Mi) * portDir(ap));
  // bok, którym kabel idzie w górę: od strony złączy RF, a do anteny na sąsiednim maszcie – od jej strony
  const float side = A.x > 0.4f ? 1.f : -1.f;
  int rank = 0;   // złącze bliżej boku – kabel bliżej obudowy; dalsze idą głębszą pętlą i dalej od niej
  for (size_t k = 0; k < dd->ports.size() && k < dd->portLocal.size(); k++)
    if (dd->ports[k].first.rfind("ant", 0) == 0 && dd->portLocal[k].x * side > P.x * side + 0.004f) rank++;
  const float lane = float(rank % 4), row = float(rank / 4);
  const float sx = side > 0 ? hi.x + 0.035f + 0.026f * lane : lo.x - 0.035f - 0.026f * lane;
  const float z = P.z + 0.045f * row, drop = 0.09f + 0.024f * lane;
  const float gap = std::max(A.y - hi.y, 0.02f);
  const float turn = A.y - std::min(0.13f, gap * 0.6f);
  std::vector<vec3> key{P + vec3(0, -0.03f, 0),
                        vec3(P.x, P.y - 0.03f - drop * 0.6f, z),
                        vec3(glm::mix(P.x, sx, 0.5f), P.y - 0.04f - drop, z),
                        vec3(sx, P.y - 0.02f - drop * 0.4f, z),
                        vec3(sx, glm::mix(P.y, hi.y, 0.35f), z),
                        vec3(sx, hi.y - 0.05f, z),
                        vec3(glm::mix(sx, A.x, 0.45f), turn, glm::mix(z, A.z, 0.6f)),
                        A + da * std::min(0.09f, gap * 0.45f + 0.02f),
                        A + da * 0.03f};
  r.p = smoothCable(key, 0.035f, r.seg);
  for (auto& q : r.p) q = vec3(M * vec4(q, 1));
  if (rev) std::reverse(r.p.begin(), r.p.end());
  const int n = int(r.p.size());
  r.prev = r.p;
  r.maxNodes = n;
  r.fitted = r.held = true;
  return true;
}

void Game::fitRope(Rope& r) {
  // patchcord „sam” dobiera długość: łuk między gniazdami z lekkim zapasem
  if (r.type != 0 && r.type != 2 && r.type != 5) return;
  if (r.a.att != 2 || r.b.att != 2) return;
  const float maxL = r.type == 5 ? JUMPER_M : PATCH_M;
  const float off = r.type == 5 ? 0.03f : 0.012f;
  vec3 pa, pb;
  if (!portWorld(r.a.port, pa) || !portWorld(r.b.port, pb)) return;
  if (r.type == 5 && routeJumper(r)) return;
  vec3 da = portDir(r.a.port), db = portDir(r.b.port);
  pa += da * off;
  pb += db * off;
  float d = glm::length(pb - pa);
  float L = std::clamp(d * 1.12f + (r.type == 5 ? 0.3f : 0.18f), 0.35f, maxL);
  int n = std::max(5, int(std::round(L / r.seg)) + 1);
  // krzywa Béziera: wychodzi prosto z obu gniazd, potem zwisa
  float ext = std::clamp(d * 0.35f, 0.06f, 0.4f);
  vec3 c1 = pa + da * ext - vec3(0, d * 0.15f, 0), c2 = pb + db * ext - vec3(0, d * 0.15f, 0);
  r.p.resize(n);
  r.prev.resize(n);
  for (int i = 0; i < n; i++) {
    float t = i / float(n - 1), u = 1 - t;
    vec3 q = u * u * u * pa + 3 * u * u * t * c1 + 3 * u * t * t * c2 + t * t * t * pb;
    r.p[i] = r.prev[i] = q;
  }
  r.maxNodes = n;
  r.fitted = true;
}

void Game::restoreRope(Rope& r, int handEnd) {
  r.held = false;
  if (!r.fitted) return;
  int full = int((r.type == 5 ? JUMPER_M : PATCH_M) / r.seg) + 1;
  int add = full - int(r.p.size());
  r.fitted = false;
  r.maxNodes = full;
  if (add <= 0) return;
  vec3 hp = handPos();
  for (int k = 0; k < add; k++) {
    vec3 q = hp - vec3(0, 0.02f * k, 0);
    r.insertNode(handEnd == 0 ? 1 : int(r.p.size()) - 1, q);
  }
}

// kabel z bębna wpięty obu końcami: zostawiamy ok. 15% zapasu ponad drogę, którą leży (nadmiar „wraca na bęben”,
// brak dowija się z bębna).
// Punkty rozkładamy równo wzdłuż dotychczasowego przebiegu, więc kabel dalej omija szafę, płot i wieżę jak leżał.
void Game::trimLongRope(Rope& r) {
  int n = int(r.p.size());
  if (n < 4 || !r.buried.empty()) return;   // częściowo zakopanego nie skracamy
  std::vector<float> acc(size_t(n), 0.f);
  for (int i = 1; i < n; i++) acc[size_t(i)] = acc[size_t(i - 1)] + glm::length(r.p[size_t(i)] - r.p[size_t(i - 1)]);
  // droga bez pętli: wygładzona – suma odcinków co ~1 m
  float path = 0;
  vec3 last = r.p[0];
  for (int i = 1; i < n; i++)
    if (glm::length(r.p[size_t(i)] - last) > 1.0f || i == n - 1) {
      path += glm::length(r.p[size_t(i)] - last);
      last = r.p[size_t(i)];
    }
  // nadmiar wraca na bęben, a gdy kabel jest napięty – dowija się z bębna (do pełnej długości przewodu)
  vec3 pa = r.p.front(), pb = r.p.back();
  float cap = r.type == 3 ? AC_CABLE_M : r.type == 1 ? LONG_CABLE_M : TOWER_CABLE_M;
  float L = std::min(std::max(path, glm::length(pb - pa)) * 1.15f + 0.6f, cap);
  int m = std::max(4, int(std::round(L / r.seg)) + 1);
  if (m == n) return;
  std::vector<vec3> np(static_cast<size_t>(m));
  size_t k = 0;
  for (int j = 0; j < m; j++) {
    float t = acc.back() * float(j) / float(m - 1);
    while (k + 2 < size_t(n) && acc[k + 1] < t) k++;
    float u = (t - acc[k]) / std::max(acc[k + 1] - acc[k], 1e-5f);
    np[size_t(j)] = glm::mix(r.p[k], r.p[k + 1], std::clamp(u, 0.f, 1.f));
  }
  r.p = np;
  r.prev = np;
  r.maxNodes = m;
}

// ścianki szafy stacji (boki, tył, dach, dno) są dla kabli szczelne – kabel wchodzi do środka tylko przez otwór drzwi
void Game::cabinetConstrain(Rope& r, bool fa, bool fb) {
  const auto& S = map_.base.station;
  if (!S.valid || r.routed) return;
  mat4 F = glm::rotate(glm::translate(mat4(1), S.cabPos), S.cabRot, vec3(0, 1, 0));
  mat4 Fi = glm::inverse(F);
  // wymiary jak w generate_map01.py: szer. 0,90, gł. 0,75 (front = +z lokalnie), dno 0,30, dach 1,95; ścianki 3 cm
  const float HX = 0.45f, ZB = -0.375f, ZF = 0.375f, Y0 = 0.22f, Y1 = 1.95f, W = 0.03f, m = 0.012f;
  int n = int(r.p.size());
  for (int i = 0; i < n; i++) {
    if ((i == 0 && fa) || (i == n - 1 && fb) || r.isBuried(i)) continue;
    vec3 q = vec3(Fi * vec4(r.p[size_t(i)], 1));
    if (std::abs(q.x) > HX + 0.1f || q.z < ZB - 0.1f || q.z > ZF + 0.3f || q.y > Y1 + 0.15f || q.y < Y0 - 0.3f) continue;
    vec3 qp = vec3(Fi * vec4(r.prev[size_t(i)], 1));
    bool wasIn = std::abs(qp.x) < HX - W * 0.5f && qp.z > ZB + W * 0.5f && qp.z < ZF + 0.02f && qp.y > Y0 + 0.04f && qp.y < Y1 - 0.01f;
    vec3 o = q;
    if (wasIn) {
      // w środku: trzymaj się wewnątrz (przód otwarty – drzwiami można wyjść)
      o.x = std::clamp(o.x, -HX + W + m, HX - W - m);
      o.z = std::max(o.z, ZB + W + m);
      o.y = std::clamp(o.y, 0.30f + m, Y1 - m);
    } else {
      bool inBox = std::abs(q.x) < HX + m && q.z > ZB - m && q.z < ZF && q.y > Y0 && q.y < Y1 + 0.06f + m;
      bool viaFront = qp.z >= ZF - 0.01f && std::abs(qp.x) < HX - W && qp.y > 0.30f && qp.y < Y1;
      if (inBox && !viaFront) {
        // wypchnij najkrótszą drogą przez bok, tył albo dach
        float dxp = HX + m - q.x, dxn = q.x + HX + m, dzb = q.z - (ZB - m), dy = Y1 + 0.06f + m - q.y;
        float best = std::min({dxp, dxn, dzb, dy});
        if (best == dxp) o.x = HX + m;
        else if (best == dxn) o.x = -HX - m;
        else if (best == dzb) o.z = ZB - m;
        else o.y = Y1 + 0.06f + m;
      }
    }
    if (o != q) r.p[size_t(i)] = vec3(F * vec4(o, 1));
  }
}

// zasypanie rowu: kable leżące poniżej nowego dna zostają zakopane; kopanie odsłania zakopane kable w wykopie
int Game::buryRopes(const Hole& h, bool bury) {
  vec2 c = (h.a + h.b) * 0.5f;
  float bottom = map_.heightAt(c.x, c.y) - std::max(h.depth, 0.f);
  int count = 0;
  for (auto& r : ropes_) {
    if (r.routed) continue;
    int n = int(r.p.size());
    for (int i = 0; i < n; i++) {
      vec3 q = r.p[size_t(i)];
      if (segDist(vec2(q.x, q.z), h.a, h.b) > h.radius - 0.03f) continue;
      if (bury) {
        if (r.isBuried(i)) { count++; continue; }
        bool below = h.depth <= 0.05f ? q.y < map_.heightAt(q.x, q.z) + 0.05f : q.y < bottom + 0.02f;
        if (!below) continue;
        if (r.buried.size() < size_t(n)) r.buried.resize(size_t(n), 0);
        r.buried[size_t(i)] = 1;
        if (h.depth <= 0.05f) r.p[size_t(i)].y = std::min(q.y, map_.heightAt(q.x, q.z) - 0.25f);   // rów zasypany do końca – kabel ~25 cm pod ziemią
        r.prev[size_t(i)] = r.p[size_t(i)];
        count++;
      } else if (r.isBuried(i)) {
        r.buried[size_t(i)] = 0;
        count++;
      }
    }
    bool any = false;
    for (auto b : r.buried) any |= b != 0;
    if (!any) r.buried.clear();
  }
  return count;
}

// kable leżące poniżej gruntu/posadzki (stary zapis, nowa posadzka placu) wyciąga na powierzchnię
void Game::settleRopes(std::vector<Rope>& rs) const {
  for (auto& r : rs) {
    if (r.routed) continue;
    for (size_t k = 0; k < r.p.size(); k++) {
      if (r.isBuried(int(k))) continue;
      vec3& q = r.p[k];
      float gy = wq_.groundHeight(q.x, q.z, q.y + 1.0f) + 0.012f;
      if (q.y < gy) {
        q.y = gy;
        if (k < r.prev.size()) r.prev[k] = q;
      }
    }
  }
}

// trasa kabla od gniazda na wieży: pod podestem do drabinki kablowej i w dół (punkty co „seg”); tylko odcinek powyżej
// montera (schodzi z kablem i mocuje go po drodze), a gdy jest na dole – cała trasa do mostu kablowego
void Game::towerFixPath(const std::string& port, float seg, std::vector<vec3>& out) const {
  out.clear();
  const auto& S = map_.base.station;
  if (S.cableRoute.size() < 2) return;
  int si = slotOf(port.substr(0, port.find('.')));
  if (si < 0) return;
  int sec = S.slots[size_t(si)].sector;
  if (sec < 0 || sec >= int(S.sectorRoutes.size())) return;
  vec3 pp;
  if (!portWorld(port, pp)) return;
  vec3 dir = portDir(port);
  std::vector<vec3> key{pp + dir * 0.02f, pp + dir * 0.14f};
  for (auto it = S.sectorRoutes[size_t(sec)].rbegin(); it != S.sectorRoutes[size_t(sec)].rend(); ++it) key.push_back(*it);
  key.push_back(S.cableRoute.back());
  key.push_back(S.cableRoute[S.cableRoute.size() - 2]);
  // tylko gdy monter zszedł z podestu – na podeście kabel jest jeszcze luźny (podłączasz, poprawiasz)
  bool onTop = walk_.pos.y > S.platformH - 1.5f;
  if (onTop) return;
  float limitY = climbing_ ? walk_.pos.y + 1.3f : -1e9f;
  std::vector<vec3> dense{key[0]};
  float carry = 0;
  for (size_t i = 1; i < key.size(); i++) {
    vec3 a = key[i - 1], b = key[i];
    float L = glm::length(b - a);
    float t = seg - carry;
    while (t <= L) {
      vec3 q = glm::mix(a, b, t / std::max(L, 1e-6f));
      if (q.y < limitY) {
        out = dense;
        return;
      }
      dense.push_back(q);
      t += seg;
    }
    carry = L - (t - seg);
  }
  out = dense;
}

// kable ułożone na trasie, których gniazdo jest gdzie indziej (np. nowy układ panelu urządzenia) – do ponownego ułożenia
void Game::revalidateRoutes() {
  for (auto& r : ropes_) {
    if (!r.routed || r.p.size() < 2) continue;
    vec3 pa, pb;
    bool okA = r.a.att == 2 && portWorld(r.a.port, pa), okB = r.b.att == 2 && portWorld(r.b.port, pb);
    if ((okA && glm::length(r.p.front() - pa) > 0.06f) || (okB && glm::length(r.p.back() - pb) > 0.06f)) r.routed = false;   // ułoży się sam
  }
}

void Game::updateRopes(float dt) {
  const vec3 g(0, -9.81f, 0);
  float h = std::min(dt, 1.f / 30.f);
  for (auto& r : ropes_) {
    if (r.routed) continue;   // przymocowany obejmami do drabinki – nie wisi
    // jumper między RRU a anteną trzyma ułożony kształt; układa się od nowa, gdy któreś gniazdo zmieni miejsce (też po wczytaniu)
    if (r.type == 5 && r.a.att == 2 && r.b.att == 2) {
      vec3 qa, qb;
      if (r.held && r.p.size() > 2 && portWorld(r.a.port, qa) && portWorld(r.b.port, qb) && glm::length(r.p.front() - qa) < 0.04f && glm::length(r.p.back() - qb) < 0.04f) continue;
      if (routeJumper(r)) continue;
    }
    r.held = false;
    // jumper / patchcord wpięty obu końcami, a za krótki (np. sprzęt przełożony w inne miejsce) – sam dobiera długość
    if ((r.type == 0 || r.type == 2 || r.type == 5) && r.a.att == 2 && r.b.att == 2 && r.p.size() >= 2) {
      vec3 qa, qb;
      float cur = r.seg * float(r.p.size() - 1);
      if (portWorld(r.a.port, qa) && portWorld(r.b.port, qb) && glm::length(qb - qa) > cur * 0.9f) {
        float maxL = r.type == 5 ? JUMPER_M : PATCH_M;
        if (std::min(glm::length(qb - qa) * 1.12f + 0.3f, maxL) > cur + 0.05f) fitRope(r);   // tylko gdy rzeczywiście się wydłuży
      }
    }
    int n = int(r.p.size());
    const float seg = r.seg;
    const vec3 drum = drumOf(r);
    const float plugOff = (r.type == 3 || r.type == 5) ? 0.03f : r.type == 6 ? 0.02f : 0.012f;
    auto anchor = [&](const RopeEnd& e, vec3& out) {
      if (e.att == 1) { out = handPos(); return true; }
      if (e.att == 2) {
        if (!portWorld(e.port, out)) return false;
        out += portDir(e.port) * plugOff;   // środek wtyku tuż przed gniazdem
        return true;
      }
      if (e.att == 3) { out = drum; return true; }
      return false;
    };
    // rozwijanie z bębna
    if (r.b.att == 3 && n >= 2 && n < r.maxNodes) {
      float d = glm::length(r.p[n - 2] - drum);
      if (d > seg * 1.05f) {
        vec3 np = glm::mix(r.p[n - 2], drum, 0.5f);
        r.insertNode(n - 1, np);
        n++;
      }
    }
    for (int i = 0; i < n; i++) {
      if (r.isBuried(i)) { r.prev[i] = r.p[i]; continue; }   // zakopany odcinek trzyma ziemia
      vec3 v = (r.p[i] - r.prev[i]) * 0.98f;
      r.prev[i] = r.p[i];
      r.p[i] += v + g * h * h;
    }
    vec3 pa, pb;
    bool fa = anchor(r.a, pa), fb = anchor(r.b, pb);
    // wtyk w gnieździe: drugi węzeł też unieruchomiony – kabel wychodzi prosto z gniazda
    bool fa2 = fa && r.a.att == 2 && n > 3, fb2 = fb && r.b.att == 2 && n > 3;
    vec3 pa2 = fa2 ? pa + portDir(r.a.port) * seg : pa, pb2 = fb2 ? pb + portDir(r.b.port) * seg : pb;
    // kabel na wieżę wpięty dotąd tylko w RRU: monter mocuje go obejmami na trasie (pod podestem, drabinka kablowa)
    // aż do wysokości, na której jest – kabel nie wisi luzem wzdłuż całej wieży i nie plącze się o podest
    std::vector<vec3> fix;
    int tEnd = -1;
    if ((r.type == 4 || r.type == 6) && r.longCable) {
      bool aT = r.a.att == 2 && portArea(r.a.port) == 3, bT = r.b.att == 2 && portArea(r.b.port) == 3;
      if (aT && r.b.att != 2) tEnd = 0;
      else if (bT && r.a.att != 2) tEnd = 1;
    }
    if (tEnd >= 0) towerFixPath(tEnd == 0 ? r.a.port : r.b.port, seg, fix);
    int nFix = std::min(int(fix.size()), n - 4);
    auto fixedIdx = [&](int i) { return nFix > 0 && (tEnd == 0 ? i < nFix : i > n - 1 - nFix); };
    auto pinned = [&](int i) {
      return (i == 0 && fa) || (i == 1 && fa2) || (i == n - 1 && fb) || (i == n - 2 && fb2) || r.isBuried(i) || fixedIdx(i);
    };
    auto applyFix = [&]() {
      for (int k = 0; k < nFix; k++) {
        int idx = tEnd == 0 ? k : n - 1 - k;
        r.p[size_t(idx)] = fix[size_t(k)];
        r.prev[size_t(idx)] = fix[size_t(k)];
      }
    };
    applyFix();
    float stiff = r.type == 5 ? 0.5f : (r.type == 1 || r.type == 3 || r.type == 6) ? 0.35f : r.type == 4 ? 0.3f : 0.22f;
    for (int it = 0; it < 22; it++) {
      if (fa) r.p[0] = pa;
      if (fa2) r.p[1] = pa2;
      if (fb) r.p[n - 1] = pb;
      if (fb2) r.p[n - 2] = pb2;
      applyFix();
      for (int i = 0; i + 1 < n; i++) {
        vec3 d = r.p[i + 1] - r.p[i];
        float l = glm::length(d);
        if (l < 1e-6f) continue;
        vec3 corr = d * (1.f - seg / l) * 0.5f;
        bool p0 = pinned(i), p1 = pinned(i + 1);
        if (p0 && p1) continue;
        if (p0) r.p[i + 1] -= corr * 2.f;
        else if (p1) r.p[i] += corr * 2.f;
        else { r.p[i] += corr; r.p[i + 1] -= corr; }
      }
      // sztywność na zginanie: węzły co dwa nie zbliżają się za bardzo
      for (int i = 0; i + 2 < n; i++) {
        vec3 d = r.p[i + 2] - r.p[i];
        float l = glm::length(d), rest = 2.f * seg * 0.94f;
        if (l >= rest || l < 1e-6f) continue;
        vec3 corr = d * (1.f - rest / l) * 0.5f * stiff;
        if (!pinned(i)) r.p[i] += corr;
        if (!pinned(i + 2)) r.p[i + 2] -= corr;
      }
      cabinetConstrain(r, fa, fb);
      if (it % 7 == 6 || it == 21) {
        for (int i = 0; i < n; i++) {
          if (pinned(i)) continue;
          vec3& p = r.p[i];
          float rad = r.type == 1 ? 0.01f : (r.type == 3 || r.type == 5 || r.type == 6) ? 0.008f : 0.005f;
          float gy = wq_.groundHeight(p.x, p.z, p.y + 0.3f) + rad + 0.003f;   // mały luz – kabel leży na trawie, nie w niej
          if (p.y < gy) {
            p.y = gy;
            r.prev[i].x = glm::mix(r.prev[i].x, p.x, 0.6f);
            r.prev[i].z = glm::mix(r.prev[i].z, p.z, 0.6f);
          }
          // przy szafie stacji kolizję kabli liczy cabinetConstrain (pudło szafy wypychałoby kable z wnętrza)
          vec3 lc = vec3(glm::inverse(glm::rotate(glm::translate(mat4(1), map_.base.station.cabPos), map_.base.station.cabRot, vec3(0, 1, 0))) * vec4(p, 1));
          if (map_.base.station.valid && std::abs(lc.x) < 0.75f && lc.z > -0.7f && lc.z < 0.75f && lc.y < 2.3f) continue;
          // wysoko nad ziemią (szczyt wieży) nie ma budynków ani płotów – słupki kolizji nóg wieży są „nieskończenie wysokie”
          // i odpychałyby kable przy masztach
          if (p.y > map_.heightAt(p.x, p.z) + 3.f) continue;
          vec2 c = wq_.collide(vec2(p.x, p.z), 0.015f, p.y);
          p.x = c.x;
          p.z = c.y;
        }
      }
    }
    if (fa) r.p[0] = pa;
    if (fa2) r.p[1] = pa2;
    if (fb) r.p[n - 1] = pb;
    if (fb2) r.p[n - 2] = pb2;
  }
  // naprężony kabel nie pozwala odejść dalej niż jego długość
  if (holdRope_ >= 0 && holdRope_ < int(ropes_.size())) {
    Rope& r = ropes_[holdRope_];
    bool fromDrum = r.b.att == 3 || r.a.att == 3;
    bool paying = fromDrum && int(r.p.size()) < r.maxNodes;
    if (climbing_ && fromDrum) paying = true;   // na drabinie nie ograniczamy (kabel idzie w górę razem z monterem)
    const RopeEnd& otherEnd = holdEnd_ == 0 ? r.b : r.a;
    bool anchored = otherEnd.att == 2 || otherEnd.att == 3;   // luźny koniec po prostu się wlecze
    if (!paying && anchored) {
      vec3 other = holdEnd_ == 0 ? r.p.back() : r.p.front();
      float maxLen = r.seg * float(r.p.size() - 1) * 0.97f;
      vec2 d(walk_.pos.x - other.x, walk_.pos.z - other.z);
      float l = glm::length(d);
      // kabel z bębna (po odcięciu) sam „dowija się” z zapasu – do pełnej długości przewodu z bębna
      int cap = r.longCable ? int((r.type == 3 ? AC_CABLE_M : r.type == 1 ? LONG_CABLE_M : TOWER_CABLE_M) / r.seg) : 0;
      float l3 = glm::length(walk_.pos - other);   // na drabinie liczy się też wysokość
      // kabel mocowany na trasie wieży: potrzebna długość = trasa do miejsca, gdzie jesteś, + kawałek do ręki
      if ((r.type == 4 || r.type == 6) && otherEnd.att == 2 && portArea(otherEnd.port) == 3) {
        std::vector<vec3> fx;
        towerFixPath(otherEnd.port, r.seg, fx);
        if (fx.size() > 1) l3 = std::max(l3, (float(fx.size() - 1) * r.seg + glm::length(fx.back() - handPos())) * 1.08f + 0.6f);
      }
      if (std::max(l, l3) > maxLen && maxLen > 0.5f && int(r.p.size()) < cap) {
        int add = std::min(cap - int(r.p.size()), int((std::max(l, l3) - maxLen) / r.seg) + 1);
        vec3 hp = handPos();
        for (int k = 0; k < add; k++) r.insertNode(holdEnd_ == 0 ? 1 : int(r.p.size()) - 1, hp - vec3(0, 0.05f * (k + 1), 0));
        r.maxNodes = int(r.p.size());
      } else if (l > maxLen && maxLen > 0.5f && !climbing_ && walk_.pos.y < map_.heightAt(walk_.pos.x, walk_.pos.z) + 2.5f) {
        // (wysoko – podest, dach – kabel nie ściąga montera: przesuwanie omija balustradę i można było spaść)
        vec2 np = vec2(other.x, other.z) + d / l * maxLen;
        walk_.pos.x = np.x;
        walk_.pos.z = np.y;
        if (toastT_ <= 0) toast(r.longCable ? "Cały przewód z bębna rozwinięty – dalej nie sięgnie" : "Kabel jest za krótki – dalej nie sięgnie");
      }
    }
  }
}

namespace {
struct MeshOut {
  std::vector<float>& v;
  void tri(vec3 a, vec3 b, vec3 c, vec3 n, vec3 col) {
    for (vec3 p : {a, b, c}) v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, col.x, col.y, col.z});
  }
  // prostopadłościan o osiach X (szer.), Y (wys.), Z (długość) wokół środka c
  void box(vec3 c, vec3 X, vec3 Y, vec3 Z, vec3 hs, vec3 col) {
    vec3 ax[3] = {X * hs.x, Y * hs.y, Z * hs.z};
    for (int f = 0; f < 3; f++)
      for (int sgn = -1; sgn <= 1; sgn += 2) {
        vec3 n = glm::normalize(ax[f]) * float(sgn);
        vec3 u = ax[(f + 1) % 3], w = ax[(f + 2) % 3];
        vec3 o = c + ax[f] * float(sgn);
        vec3 p0 = o - u - w, p1 = o + u - w, p2 = o + u + w, p3 = o - u + w;
        tri(p0, p1, p2, n, col);
        tri(p0, p2, p3, n, col);
      }
  }
  void tube(const std::vector<vec3>& pts, const std::vector<float>& rad, const std::vector<vec3>& cols, int sides) {
    int m = int(pts.size());
    if (m < 2) return;
    std::vector<vec3> ring(m * sides), nrm(m * sides);
    // transport równoległy ramki – przekrój nie obraca się wzdłuż kabla
    vec3 t0 = glm::normalize(pts[1] - pts[0] + vec3(1e-7f, 0, 0));
    vec3 n1 = glm::cross(t0, std::abs(t0.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0));
    n1 = glm::normalize(n1);
    for (int i = 0; i < m; i++) {
      vec3 t = glm::normalize(pts[std::min(i + 1, m - 1)] - pts[std::max(i - 1, 0)] + vec3(1e-7f, 0, 0));
      n1 = n1 - t * glm::dot(n1, t);
      if (glm::length(n1) < 1e-4f) n1 = glm::cross(t, std::abs(t.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0));
      n1 = glm::normalize(n1);
      vec3 n2 = glm::cross(t, n1);
      for (int s = 0; s < sides; s++) {
        float a = s * 6.2831853f / sides;
        vec3 nn = n1 * std::cos(a) + n2 * std::sin(a);
        ring[i * sides + s] = pts[i] + nn * rad[i];
        nrm[i * sides + s] = nn;
      }
    }
    for (int i = 0; i + 1 < m; i++)
      for (int s = 0; s < sides; s++) {
        int s2 = (s + 1) % sides;
        auto P = [&](int ii, int ss) { return ring[ii * sides + ss]; };
        auto N = [&](int ii, int ss) { return nrm[ii * sides + ss]; };
        vec3 c = cols[i];
        for (auto [ii, ss] : {std::pair{i, s}, {i + 1, s}, {i + 1, s2}, {i, s}, {i + 1, s2}, {i, s2}}) {
          vec3 p = P(ii, ss), nn = N(ii, ss);
          v.insert(v.end(), {p.x, p.y, p.z, nn.x, nn.y, nn.z, c.x, c.y, c.z});
        }
      }
  }
};
}  // namespace

void Game::buildRopeMesh() {
  // Każdy kabel ma własną zapamiętaną siatkę: przebudowa dopiero, gdy któryś węzeł ruszy się o ponad 3 mm (samo drżenie
  // fizyki jej nie rusza). Spokojne kable leżą we wspólnej siatce w GPU (przy dużej stacji ~30 MB – składamy ją rzadko,
  // paczkami), ruszające się idą osobno co klatkę, a po obudzeniu są ze wspólnej siatki tylko wymazywane.
  const float MOVE2 = 0.003f * 0.003f;
  const int NS = int(sites_.size());
  if (ropeGeo_.size() != size_t(NS) * 3 + 3) ropeGeo_.resize(size_t(NS) * 3 + 3);   // stacje, kable najemców, kable radiolinii (baza i stacje), kable przy firmach
  ropeLive_.clear();
  ropeWipe_.clear();
  auto wake = [&](RopeGeo& g) {
    if (g.still) ropeWipe_.push_back({g.off, g.v.size()});
    g.still = false;
  };
  uint64_t key = 1469598103934665603ull;   // które stacje są blisko – zmiana składa siatkę od nowa
  std::vector<RopeGeo*> all;
  size_t waiting = 0;
  for (int gi = -1; gi <= NS * 3 + 1; gi++) {
    const bool firm = gi == NS * 3 + 1, lnk = !firm && gi >= NS * 2, ten = !firm && !lnk && gi >= NS;
    const int st = firm ? -1 : lnk ? gi - NS * 2 - 1 : ten ? gi - NS : gi;
    if (lnk && size_t(st + 1) >= linkRopes_.size()) continue;
    if (ten && (size_t(st) >= tenantRopes_.size() || (tenantRopes_[size_t(st)].empty() && ropeGeo_[size_t(gi + 1)].empty()))) continue;
    const bool act = st == activeStation_;
    if (st >= 0 && !act && !sites_[size_t(st)].station) continue;
    const StationStore& store = st < 0 ? baseStore_ : sites_[size_t(st)].store;
    const vec3 cab = act ? map_.base.station.cabPos : store.st.cabPos;
    if (firm && bizRopes_.empty() && ropeGeo_[size_t(gi + 1)].empty()) continue;
    if (!firm && glm::length(cab - cam_.position) > 350.f && !(act && holdRope_ >= 0)) continue;   // kilkumilimetrowych kabli z daleka nie widać
    key = (key ^ uint64_t(gi + 2)) * 1099511628211ull;
    const std::vector<Rope>& rs = firm ? bizRopes_ : lnk ? linkRopes_[size_t(st + 1)] : ten ? tenantRopes_[size_t(st)] : act ? ropes_ : store.ropes;
    auto& geo = ropeGeo_[size_t(gi + 1)];
    for (size_t i = rs.size(); i < geo.size(); i++) wake(geo[i]);   // usunięte kable
    geo.resize(rs.size());
    for (size_t i = 0; i < rs.size(); i++) {
      const Rope& r = rs[i];
      RopeGeo& g = geo[i];
      uint64_t sig = r.p.size() * 1000003ull + uint64_t(r.type) * 4099 + uint64_t(r.color) * 257 + uint64_t(r.routed) * 17 + uint64_t(r.a.att) * 5 + uint64_t(r.b.att);
      sig = sig * 1099511628211ull ^ std::hash<std::string>{}(r.a.port);
      sig = sig * 1099511628211ull ^ std::hash<std::string>{}(r.b.port);
      bool moved = sig != g.sig || g.at.size() != r.p.size();
      for (size_t k = 0; !moved && k < r.p.size(); k++) {
        vec3 d = r.p[k] - g.at[k];
        moved = glm::dot(d, d) > MOVE2;
      }
      if (moved) {
        const bool first = g.at.empty();
        wake(g);
        g.sig = sig;
        g.at = r.p;
        g.v.clear();
        buildRopeGeo(r, g.v);
        if (!first && g.calm >= g.need) g.need = std::min(g.need * 3, 2000);   // drgający kabel wraca coraz rzadziej
        g.calm = first ? g.need : 0;
      } else if (g.calm < g.need) g.calm++;
      all.push_back(&g);
      if (!g.still) {
        ropeLive_.insert(ropeLive_.end(), g.v.begin(), g.v.end());
        if (g.calm >= g.need) waiting += g.v.size();
      }
    }
  }
  const int since = frameNo_ - ropeBuilt_;
  if (key != ropeSetKey_ || (waiting > 0 && (since > 240 || (waiting > 200000 && since > 20)))) {
    ropeSetKey_ = key;
    ropeBuilt_ = frameNo_;
    ropeRev_++;
    ropeMesh_.clear();
    ropeLive_.clear();
    ropeWipe_.clear();
    size_t n = 0;
    for (auto* g : all) n += g->v.size();
    ropeMesh_.reserve(n);
    for (auto* g : all) {
      g->still = g->calm >= g->need;
      std::vector<float>& out = g->still ? ropeMesh_ : ropeLive_;
      g->off = out.size();
      out.insert(out.end(), g->v.begin(), g->v.end());
    }
    if (std::getenv("ROPE_LIVE")) LOG("siatka kabli: klatka %d, %zu kabli, %.1f MB, ruszaja sie %.1f MB", frameNo_, all.size(), ropeMesh_.size() * 4 / 1e6, ropeLive_.size() * 4 / 1e6);
  }
  // stacje, które właśnie zniknęły z zasięgu, przy powrocie i tak trafią do siatki złożonej od nowa
  buildRutMesh(ropeLive_);
  buildHoistGeo(ropeLive_);
  fiberLive(ropeLive_);
}

void Game::buildRopeGeo(const Rope& r, std::vector<float>& out) const {
  MeshOut mo{out};
  auto cyl = [&](vec3 a, vec3 b, float ra, float rb, vec3 col, int sides) {
    vec3 t = glm::normalize(b - a + vec3(1e-7f, 0, 0));
    std::vector<vec3> q = {a - t * 0.0004f, a, b, b + t * 0.0004f};
    std::vector<float> rr = {0.f, ra, rb, 0.f};
    mo.tube(q, rr, std::vector<vec3>(4, col), sides);
  };
  const vec3 silver(0.62f, 0.61f, 0.57f), black(0.025f), red(0.6f, 0.04f, 0.03f);
  {
    int n = int(r.p.size());
    if (n < 2) return;
    // wygładzona linia środkowa (Catmull-Rom)
    std::vector<vec3> pts;
    int sub = (r.type == 0 || r.type == 2 || r.type == 5) ? 2 : 3;
    if (r.routed) sub = 1;   // ułożony na trasie: punkty już gęste, z ostrymi załamaniami korytek
    for (int i = 0; i + 1 < n; i++) {
      vec3 p0 = r.p[std::max(i - 1, 0)], p1 = r.p[i], p2 = r.p[i + 1], p3 = r.p[std::min(i + 2, n - 1)];
      for (int k = 0; k < sub; k++) {
        float t = k / float(sub), t2 = t * t, t3 = t2 * t;
        pts.push_back(0.5f * ((2.f * p1) + (-p0 + p2) * t + (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 + (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3));
      }
    }
    pts.push_back(r.p.back());
    int m = int(pts.size());
    auto endFrame = [&](bool first, vec3& c, vec3& dir) {
      const RopeEnd& e = first ? r.a : r.b;
      c = first ? pts.front() : pts.back();
      if (e.att == 2) {
        dir = -portDir(e.port);
        if (r.type == 5) c += dir * RF_SEAT;   // nakrętka nakręcona na gwint gniazda, a nie „na styk” pod nim
      }
      else dir = glm::normalize((first ? pts[0] - pts[std::min(2, m - 1)] : pts[m - 1] - pts[std::max(m - 3, 0)]) + vec3(1e-6f, 0, 0));
    };
    float plugLen = r.type == 2 ? 0.03f : r.type == 3 ? 0.06f : r.type == 5 ? 0.07f : r.type == 6 ? 0.04f : r.type == 4 ? 0.03f : 0.034f;
    vec3 ca, da, cb, db;
    endFrame(true, ca, da);
    endFrame(false, cb, db);
    pts.front() = ca - da * plugLen * 0.5f;
    pts.back() = cb - db * plugLen * 0.5f;

    float baseR = 0.0029f;
    vec3 col = ROPE_COLORS[r.color % 5];
    switch (r.type) {
      case 1: baseR = 0.0085f; break;
      case 3: baseR = 0.0062f; col = vec3(0.025f, 0.025f, 0.028f); break;
      case 4: baseR = 0.0032f; col = vec3(0.85f, 0.58f, 0.03f); break;
      case 5: baseR = 0.0065f; col = vec3(0.02f); break;
      case 6: baseR = 0.006f; col = vec3(0.03f, 0.03f, 0.033f); break;
      case 7: baseR = 0.007f; col = vec3(0.02f); break;
      default: break;
    }
    if (r.type == 2) {
      // przewód zasilający: dwie żyły (czerwona +, czarna −) obok siebie
      for (int side = 0; side < 2; side++) {
        std::vector<vec3> q(m);
        std::vector<float> rad(m, 0.0035f);
        std::vector<vec3> cols(m, side == 0 ? vec3(0.55f, 0.03f, 0.02f) : vec3(0.02f));
        for (int i = 0; i < m; i++) {
          vec3 t = glm::normalize(pts[std::min(i + 1, m - 1)] - pts[std::max(i - 1, 0)] + vec3(1e-7f, 0, 0));
          vec3 off = glm::normalize(glm::cross(t, vec3(0, 1, 0)) + vec3(1e-6f, 0, 0));
          q[i] = pts[i] + off * (side == 0 ? 0.004f : -0.004f);
        }
        mo.tube(q, rad, cols, 6);
      }
    } else {
      std::vector<float> rad(m, baseR);
      std::vector<vec3> cols(m, col);
      if (r.type == 0) {   // osłonka wtyku (zgrubienie przy końcach)
        float acc = 0;
        for (int i = 1; i < m; i++) {
          acc += glm::length(pts[i] - pts[i - 1]);
          if (acc < 0.02f) rad[i] = 0.0042f;
        }
        acc = 0;
        for (int i = m - 2; i >= 0; i--) {
          acc += glm::length(pts[i + 1] - pts[i]);
          if (acc < 0.02f) rad[i] = 0.0042f;
        }
        rad.front() = rad.back() = 0.0042f;
      }
      mo.tube(pts, rad, cols, r.routed ? 6 : (r.type == 0 || r.type == 4) ? 8 : 10);
    }
    // obejmy co 0.8 m na ułożonym kablu
    if (r.routed) {
      float acc = 0.4f;
      for (int i = 1; i < m; i++) {
        float L = glm::length(pts[i] - pts[i - 1]);
        acc += L;
        if (acc < 0.8f || L < 1e-4f) continue;
        acc = 0;
        vec3 t = (pts[i] - pts[i - 1]) / L;
        vec3 up = std::abs(t.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
        vec3 X = glm::normalize(glm::cross(up, t)), Y = glm::cross(t, X);
        mo.box(pts[i], X, Y, t, vec3(baseR + 0.0025f, baseR + 0.0025f, 0.004f), vec3(0.04f));
      }
    }
    // wtyki
    for (int e = 0; e < 2 && r.type != 7; e++) {
      const RopeEnd& en = e == 0 ? r.a : r.b;
      std::string pt = en.att == 2 ? portType(en.port) : "";
      vec3 c = e == 0 ? ca : cb, dir = e == 0 ? da : db;
      vec3 up = std::abs(dir.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0);
      vec3 X = glm::normalize(glm::cross(up, dir)), Y = glm::cross(dir, X);
      if (r.type == 3) {
        // wtyczka CEE 230 V 16 A: niebieski korpus, uchwyt z żebrami, dławik przewodu
        vec3 blue(0.04f, 0.16f, 0.55f), grip(0.03f, 0.11f, 0.4f);
        vec3 front = c + dir * 0.03f, back = c - dir * 0.03f;
        cyl(front - dir * 0.002f, front - dir * 0.026f, 0.0105f, 0.0105f, blue, 14);
        cyl(front - dir * 0.026f, front - dir * 0.03f, 0.0125f, 0.0125f, blue * 1.2f, 14);
        for (int k = 0; k < 4; k++) cyl(front - dir * (0.032f + k * 0.006f), front - dir * (0.036f + k * 0.006f), 0.0115f, 0.0115f, grip, 14);
        cyl(front - dir * 0.03f, back, 0.0105f, 0.009f, grip, 14);
        cyl(back, back - dir * 0.02f, 0.0085f, 0.0068f, vec3(0.03f), 12);
        mo.box(front - dir * 0.012f + Y * 0.011f, X, Y, dir, vec3(0.004f, 0.0018f, 0.008f), vec3(0.85f, 0.85f, 0.86f));
      } else if (r.type == 2 || (r.type == 6 && pt == "power")) {
        // końcówki oczkowe w izolacji (czerwona i czarna)
        for (int side = 0; side < 2; side++) {
          vec3 o = c + X * (side == 0 ? 0.004f : -0.004f);
          mo.box(o - dir * 0.006f, X, Y, dir, vec3(0.0035f, 0.0035f, 0.009f), side == 0 ? vec3(0.6f, 0.04f, 0.03f) : vec3(0.03f));
          mo.box(o + dir * 0.008f, X, Y, dir, vec3(0.003f, 0.0012f, 0.006f), vec3(0.72f, 0.48f, 0.22f));
        }
        if (r.type == 6) cyl(c - dir * 0.015f, c - dir * 0.035f, 0.0075f, 0.0062f, vec3(0.03f), 10);   // rozdzielenie żył
      } else if (r.type == 6) {
        // okrągłe, uszczelnione złącze zasilania RRU
        vec3 front = c + dir * 0.02f;
        cyl(front, front - dir * 0.012f, 0.0105f, 0.0105f, vec3(0.05f), 14);
        cyl(front - dir * 0.012f, front - dir * 0.026f, 0.0128f, 0.0128f, vec3(0.04f), 8);   // nakrętka z rowkami
        cyl(front - dir * 0.014f, front - dir * 0.018f, 0.0131f, 0.0131f, red, 14);
        cyl(front - dir * 0.026f, front - dir * 0.05f, 0.009f, 0.0068f, vec3(0.03f), 12);
      } else if (r.type == 5) {
        // złącze męskie 7/16 DIN / 4.3-10 z nakrętką sześciokątną i osłoną termokurczliwą
        vec3 front = c + dir * 0.03f;
        cyl(front, front - dir * 0.006f, 0.0085f, 0.0085f, silver, 14);
        cyl(front - dir * 0.004f, front - dir * 0.024f, 0.0158f, 0.0158f, silver * 0.92f, 6);
        cyl(front - dir * 0.024f, front - dir * 0.046f, 0.0105f, 0.0095f, silver, 14);
        cyl(front - dir * 0.046f, front - dir * 0.072f, 0.0088f, 0.0069f, black, 12);
      } else if (r.type == 4) {
        // LC duplex: korpus, dwie ferrule, osłonka
        vec3 beige(0.82f, 0.8f, 0.72f);
        mo.box(c, X, Y, dir, vec3(0.0065f, 0.0045f, 0.011f), beige);
        for (int k = 0; k < 2; k++) mo.box(c + X * (k == 0 ? -0.003f : 0.003f) + dir * 0.012f, X, Y, dir, vec3(0.0012f, 0.0012f, 0.003f), vec3(0.9f));
        mo.box(c + Y * 0.005f - dir * 0.002f, X, Y, dir, vec3(0.004f, 0.0008f, 0.007f), beige * 0.9f);
        cyl(c - dir * 0.011f, c - dir * 0.03f, 0.0045f, 0.0036f, vec3(0.75f, 0.5f, 0.03f), 10);
      } else {
        vec3 body = r.type == 1 ? vec3(0.12f) : vec3(0.82f, 0.84f, 0.86f);
        mo.box(c, X, Y, dir, vec3(0.0058f, 0.0068f, 0.011f), body);                                   // korpus RJ45
        mo.box(c + Y * 0.0074f - dir * 0.002f, X, Y, dir, vec3(0.0022f, 0.0009f, 0.008f), body * 0.9f);  // zatrzask
        for (int k = 0; k < 8; k++)                                                                      // styki
          mo.box(c - Y * 0.0062f + dir * 0.0085f + X * (-0.0042f + k * 0.0012f), X, Y, dir, vec3(0.0003f, 0.0007f, 0.0015f), vec3(0.85f, 0.65f, 0.25f));
        vec3 bootCol = r.type == 1 ? vec3(0.05f) : ROPE_COLORS[r.color % 5] * 1.1f;
        mo.box(c - dir * 0.016f, X, Y, dir, vec3(0.0048f, 0.0052f, 0.006f), bootCol);                   // osłonka
      }
    }
  }
}

void Game::buildHoistGeo(std::vector<float>& out) const {
  MeshOut mo{out};
  auto cyl = [&](vec3 a, vec3 b, float ra, float rb, vec3 col, int sides) {
    vec3 t = glm::normalize(b - a + vec3(1e-7f, 0, 0));
    mo.tube({a - t * 0.0004f, a, b, b + t * 0.0004f}, {0.f, ra, rb, 0.f}, std::vector<vec3>(4, col), sides);
  };
  // wciągarka: lina od bloczka do haka, krętlik i hak
  const auto& S = map_.base.station;
  if (S.hasHoist) {
    vec3 hp = hookPos();
    vec3 rope(0.62f, 0.55f, 0.36f), steel(0.35f, 0.36f, 0.37f), orange(0.85f, 0.35f, 0.04f);
    cyl(S.hoistTop + vec3(0, -0.09f, 0), hp + vec3(0, 0.2f, 0), 0.006f, 0.006f, rope, 6);
    cyl(hp + vec3(0, 0.2f, 0), hp + vec3(0, 0.12f, 0), 0.014f, 0.014f, orange, 10);   // krętlik
    vec3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    mo.box(hp + vec3(0, 0.07f, 0), X, Y, Z, vec3(0.008f, 0.05f, 0.012f), steel);       // trzon haka
    mo.box(hp + vec3(0.03f, 0.015f, 0), X, Y, Z, vec3(0.038f, 0.008f, 0.012f), steel); // łuk
    mo.box(hp + vec3(0.06f, 0.04f, 0), X, Y, Z, vec3(0.008f, 0.025f, 0.012f), steel);  // ostrze
    if (!hoistItem_.empty()) {   // zawiesia do kartonu
      for (int k = -1; k <= 1; k += 2) cyl(hp + vec3(0.0f, 0.02f, 0), hp + vec3(0.18f * k, -0.28f, 0.0f), 0.004f, 0.004f, orange, 6);
    }
  }
}

// ------------------------------------------------------------------ interakcje

void Game::updateStation(float dt) {
  stationUsedE_ = false;
  const auto& S = map_.base.station;
  if (!S.valid) return;
  // luźne kable szafa ↔ RRU (wpięte oba końce) same układają się na trasie kablowej
  if (holdRope_ < 0 && state_ == State::Playing)
    for (auto& r : ropes_)
      if (!r.routed && towerRope(r)) {
        layCables(true);
        break;
      }
  // drzwi szafy zewnętrznej
  cabT_ += std::clamp((cabOpen_ ? 1.f : 0.f) - cabT_, -dt * 1.5f, dt * 1.5f);
  float ce = cabT_ * cabT_ * (3 - 2 * cabT_);
  float crot = map_.base.rotation - 1.9f * ce;
  if (activeStation_ < 0 && std::abs(crot - lastCabRot_) > 1e-4f) {   // drzwi szafy w bazie (na działkach – model ruchomy)
    renderer_.objects.setInstanceRot("tower_cab_door", crot);
    lastCabRot_ = crot;
  }
  updateRopes(dt);
  // wciągarka: hak jedzie ~2.5 m/s
  if (S.hasHoist && hoistT_ != hoistTarget_) {
    float len = std::max(glm::length(S.hoistTop - S.hoistBottom), 1.f);
    float step = dt * 2.5f / len;
    hoistT_ = hoistT_ < hoistTarget_ ? std::min(hoistT_ + step, hoistTarget_) : std::max(hoistT_ - step, hoistTarget_);
    if (hoistT_ == hoistTarget_) toast(hoistT_ > 0.5f ? "Hak jest na górze, przy bloczku" : "Hak jest na dole");
  }
  if (slotTilt_.size() != S.slots.size()) slotTilt_.assign(S.slots.size(), 2.f);

  saim_ = SAim::None;
  saimKey_.clear();
  saimIdx_ = -1;
  if (mode_ != Mode::Walk || state_ != State::Playing || inVan_) return;

  // --- wspinanie po drabinie
  vec3 lb = S.ladderBottom, lt = S.ladderTop;
  if (climbing_) {
    float len = glm::length(lt - lb);
    float dir = (win_.down(GLFW_KEY_W) ? 1.f : 0.f) - (win_.down(GLFW_KEY_S) ? 1.f : 0.f);
    if (testClimbUp_) dir = 1.f;   // test: wciśnięte W
    climbS_ = std::clamp(climbS_ + dir * 1.3f * dt / len, 0.f, 1.f);
    vec3 p = glm::mix(lb, lt, climbS_);
    walk_.pos = p;
    walk_.vel = vec3(0);
    walk_.onGround = true;
    // E / spacja przy górnym końcu drabiny = zejście na podest / dach (nie puszczamy drabiny nad przepaścią)
    const bool eHere = win_.pressed(GLFW_KEY_E) && bizDo_ == 0;   // przy montażu radiolinii E dokręca śruby, a nie puszcza drabinę
    bool leaveTop = (eHere || win_.pressed(GLFW_KEY_SPACE)) && climbS_ > 0.85f;
    if (leaveTop) climbS_ = 1.f;
    if (climbS_ >= 1.f && (dir > 0 || leaveTop)) {
      // zejście na podest
      vec3 c(0);
      for (int i = 0; i < S.platformN; i++) c += S.platform[i] / float(S.platformN);
      walk_.pos = glm::mix(vec3(lt.x, S.platformH, lt.z), vec3(c.x, S.platformH, c.z), 0.55f);
      climbing_ = false;
      {
        char tb[64];
        bool roofTop = activeStation_ >= 0 && sites_[size_t(activeStation_)].tower == "tower_roof6";
        std::snprintf(tb, sizeof(tb), roofTop ? "Jesteś na dachu – %.0f m nad ziemią" : "Jesteś na podeście – %.0f m nad ziemią",
                      S.platformH - map_.heightAt(S.ladderBottom.x, S.ladderBottom.z));
        toast(tb);
      }
    } else if (climbS_ <= 0.f && dir < 0) {
      climbing_ = false;
    }
    if (climbing_ && (eHere || win_.pressed(GLFW_KEY_SPACE))) {
      climbing_ = false;
      stationUsedE_ = true;
      if (climbS_ < 0.15f) walk_.pos = lb;   // przy ziemi – po prostu schodzisz
    }
    if (leaveTop) stationUsedE_ = true;
    return;
  }

  vec3 o = cam_.position, d = cam_.forward();
  float best = 1e9f;
  auto consider = [&](SAim kind, const std::string& key, int idx, vec3 p, float tol, float range) {
    float along;
    float rd = rayDist(o, d, p, along);
    if (along < 0.15f || along > range || rd > tol) return;
    float score = rd / tol + along * 0.02f;
    if (score < best) {
      best = score;
      saim_ = kind;
      saimKey_ = key;
      saimIdx_ = idx;
    }
  };
  bool handFree = holdRope_ < 0 && carrying_.empty();
  // porty
  for (auto& [key, name] : allPorts()) {
    if (!portReachable(key)) continue;
    vec3 pp;
    if (!portWorld(key, pp)) continue;
    bool busy = portBusy(key);
    if (holdRope_ >= 0 && busy) continue;
    if (holdRope_ < 0 && !busy) continue;
    if (!carrying_.empty()) continue;
    bool tw = portArea(key) == 3;   // na wieży sięga się dalej, przez barierkę
    consider(SAim::Port, key, 0, pp, tw ? 0.05f : 0.035f, tw ? 2.4f : 1.6f);
  }
  // wolne końce kabli
  if (handFree)
    for (int i = 0; i < int(ropes_.size()); i++) {
      if (ropes_[i].a.att == 0) consider(SAim::FreeEnd, "", i * 2, ropes_[i].p.front(), 0.12f, 2.4f);
      if (ropes_[i].b.att == 0) consider(SAim::FreeEnd, "", i * 2 + 1, ropes_[i].p.back(), 0.12f, 2.4f);
    }
  bool plat = onPlatform();
  // bębny z kablami, pudełko z patchcordami, torba z jumperami na podeście
  if (handFree) {
    consider(SAim::Drum, "data", 0, S.drum, 0.9f, 3.0f);
    if (glm::length(S.drumAC) > 0) consider(SAim::Drum, "ac", 1, S.drumAC, 0.75f, 3.0f);
    if (glm::length(S.drumFiber) > 0) consider(SAim::Drum, "fiber", 2, S.drumFiber, 0.45f, 3.0f);
    if (glm::length(S.drumDC) > 0) consider(SAim::Drum, "dc", 3, S.drumDC, 0.55f, 3.0f);
    consider(SAim::PatchBox, "", -1, S.patchSource, 0.3f, 2.4f);
    if (plat && glm::length(S.jumperSource) > 0) consider(SAim::JumperBag, "", -1, S.jumperSource, 0.3f, 2.4f);
  }
  // wciągarka: hak (zaczep / odczep karton) i korba
  if (S.hasHoist && hoistT_ == hoistTarget_) {
    vec3 hk = hookPos();
    bool canHang = !carrying_.empty() && hoistItem_.empty();
    bool canTake = carrying_.empty() && holdRope_ < 0 && !hoistItem_.empty();
    if (canHang || canTake) consider(SAim::Hoist, canHang ? carrying_ : hoistItem_, -1, hk - vec3(0, 0.15f, 0), 0.4f, 2.9f);
    if (handFree) {
      if (plat) consider(SAim::Winch, "up", -1, S.hoistWinch, 0.3f, 2.2f);
      else if (hoistT_ > 0.5f) {
        vec3 rb = S.hoistBottom;
        rb.y = wq_.groundHeight(rb.x, rb.z, rb.y + 1.f) + 1.3f;
        consider(SAim::Winch, "down", -1, rb, 0.5f, 2.8f);
      }
    }
  }
  // układanie kabli na drabince kablowej (przy jej dole albo z podestu)
  if (handFree && S.cableRoute.size() >= 6) {
    bool any = false;
    for (auto& r : ropes_)
      if (towerRope(r) && !r.routed) any = true;
    if (any) {
      consider(SAim::Tray, "", -1, S.cableRoute[4], 0.8f, 3.5f);
      if (plat) consider(SAim::Tray, "", -1, S.cableRoute[5], 0.6f, 2.5f);
    }
  }
  // kartony leżące na ziemi
  if (handFree)
    for (int i = 0; i < int(floorItems_.size()); i++) consider(SAim::Item, floorItems_[i].first, i, floorItems_[i].second + vec3(0, 0.16f, 0), 0.32f, 2.6f);
  // miejsca w szafach (gdy otwarte): stacja pod wieżą i wolne miejsca na przełączniki w garażu
  for (int i = 0; i < int(S.slots.size()); i++) {
      const auto& sl = S.slots[i];
      if (!(sl.tower ? plat : sl.garage ? rackOpen_ : cabOpen_)) continue;
      vec3 c = sl.origin + vec3(0, sl.units * 0.0445f * 0.5f, 0);
      float tol = 0.12f, tolI = 0.06f;
      if (sl.tower) {
        vec3 outw(std::sin(sl.rot), 0, std::cos(sl.rot));
        c = sl.origin + (sl.accepts == "antenna" ? vec3(0, 0.5f, 0) + outw * 0.18f : vec3(0, 0.24f, 0) + outw * 0.15f);
        tol = 0.28f;
        tolI = 0.2f;
      }
      bool occupied = !slotDevice_[i].empty();
      if (!carrying_.empty() && !occupied) consider(SAim::Slot, sl.accepts, i, c, tol, sl.tower ? 2.4f : 1.8f);
      if (carrying_.empty() && holdRope_ < 0 && occupied) consider(SAim::Installed, slotDevice_[i], i, c, tolI, sl.tower ? 2.4f : 1.8f);
    }
  // drzwi szafy zewnętrznej
  if (holdRope_ < 0 && carrying_.empty()) consider(SAim::CabDoor, "", -1, S.cabFront + (S.cabPos - S.cabFront) * 0.5f, 0.6f, 2.6f);
  // drabina
  {
    vec2 dh(walk_.pos.x - lb.x, walk_.pos.z - lb.z);
    if (glm::length(dh) < 1.3f && std::abs(walk_.pos.y - lb.y) < 1.5f) consider(SAim::LadderUp, "", -1, lb + vec3(0, 1.2f, 0), 1.2f, 2.5f);
    vec2 dt2(walk_.pos.x - lt.x, walk_.pos.z - lt.z);
    if (glm::length(dt2) < 1.4f && std::abs(walk_.pos.y - S.platformH) < 1.0f) consider(SAim::LadderDown, "", -1, vec3(lt.x, S.platformH, lt.z), 1.5f, 2.5f);
  }

  // pochylenie elektryczne anteny (kółko myszy, celując w zamontowaną antenę)
  if (saim_ == SAim::Installed && saimIdx_ >= 0 && S.slots[saimIdx_].accepts == "antenna" && win_.scroll() != 0) {
    float& t = slotTilt_[saimIdx_];
    t = std::clamp(t + (win_.scroll() > 0 ? 1.f : -1.f), 0.f, 10.f);
    char buf[96];
    std::snprintf(buf, sizeof(buf), "Tilt elektryczny sektora %s: %.0f°", SECTOR_NAME[std::clamp(S.slots[saimIdx_].sector, 0, 8)], t);
    toast(buf);
  }

  if (bizDo_ > 0) saim_ = SAim::None, saimKey_.clear();   // celujemy w element montażu łącza dla firmy

  // --- klawisze
  bool forceE = !testPlugKey_.empty();   // test: wpięcie trzymanego końca w podane gniazdo
  if (forceE) {
    saim_ = SAim::Port;
    saimKey_ = testPlugKey_;
    testPlugKey_.clear();
  }
  if ((win_.pressed(GLFW_KEY_E) || forceE) && saim_ != SAim::None) {
    stationUsedE_ = true;
    switch (saim_) {
      case SAim::Port:
        if (holdRope_ >= 0) {
          Rope& rr = ropes_[holdRope_];
          RopeEnd& e = holdEnd_ == 0 ? rr.a : rr.b;
          std::string why;
          if (!canPlug(saimKey_, &why)) { toast(why); break; }
          if (rr.type == 0 && portType(saimKey_) == "power") rr.type = 2;   // kabel w zaciskach staje się przewodem zasilającym
          e.att = 2;
          e.port = saimKey_;
          int ri = holdRope_, plugged = holdEnd_;
          holdRope_ = -1;
          {
            vec3 pp;
            if (portWorld(saimKey_, pp)) audio::play("plug", 0.8f, rr.type == 5 || rr.type == 3 ? 0.7f : 1.f, &pp);
          }
          // kabel z bębna: po wpięciu pierwszego końca od razu odcinamy go i drugi koniec zostaje w ręce
          // (nie trzeba wracać do bębna ani szukać końcówki – kabel sam się wydłuża, gdy idziesz / wchodzisz po drabinie)
          RopeEnd& other = plugged == 0 ? rr.b : rr.a;
          if (other.att == 1) {   // drugi koniec dalej w ręce (jumper / patchcord trzymany za oba końce)
            holdRope_ = ri;
            holdEnd_ = 1 - plugged;
            toast("Wpięte – drugi koniec masz w ręce, wepnij go w drugie gniazdo");
            break;
          }
          if (rr.longCable && other.att == 3) {
            vec3 pa;
            portWorld(saimKey_, pa);
            pa += portDir(saimKey_) * 0.03f;
            vec3 hp = handPos();
            int n = std::max(4, int(glm::length(hp - pa) * 1.2f / rr.seg) + 3);
            rr.p.clear();
            rr.prev.clear();
            rr.buried.clear();
            for (int k = 0; k < n; k++) {
              float t = k / float(n - 1);
              vec3 q = glm::mix(pa, hp, t) - vec3(0, 0.25f * std::sin(t * 3.14159f), 0);   // lekko zwisa
              rr.p.push_back(q);
              rr.prev.push_back(q);
            }
            if (plugged == 1) {
              std::reverse(rr.p.begin(), rr.p.end());
              std::reverse(rr.prev.begin(), rr.prev.end());
            }
            rr.maxNodes = n;
            other.att = 1;
            other.port.clear();
            holdRope_ = ri;
            holdEnd_ = 1 - plugged;
            toast("Wpięte. Kabel odcięty z bębna – drugi koniec masz w ręce, kabel sam się wydłuża. Zanieś go do drugiego gniazda");
            break;
          }
          if (rr.a.att == 2 && rr.b.att == 2 && (rr.type == 0 || rr.type == 2 || rr.type == 5)) {
            fitRope(rr);
            char buf[64];
            std::snprintf(buf, sizeof(buf), "%s dopasowany: %.1f m", rr.type == 5 ? "Jumper RF" : "Patchcord", rr.seg * float(rr.p.size() - 1));
            toast(buf);
          } else if (towerRope(rr)) {
            layCables();   // kabel sam się wydłuża i układa na moście, drabince kablowej i pod podestem
          } else if (rr.longCable && rr.a.att == 2 && rr.b.att == 2) {
            trimLongRope(rr);
            char buf[80];
            std::snprintf(buf, sizeof(buf), "Kabel podłączony – długość dobrana: %.0f m", rr.seg * float(rr.p.size() - 1));
            toast(buf);
          }
        } else {
          for (int i = 0; i < int(ropes_.size()); i++) {
            if (ropes_[i].a.att == 2 && ropes_[i].a.port == saimKey_) { ropes_[i].a.att = 1; holdRope_ = i; holdEnd_ = 0; }
            else if (ropes_[i].b.att == 2 && ropes_[i].b.port == saimKey_) { ropes_[i].b.att = 1; holdRope_ = i; holdEnd_ = 1; }
          }
          if (holdRope_ >= 0) {
            vec3 pp;
            if (portWorld(saimKey_, pp)) audio::play("unplug", 0.7f, 1.f, &pp);
            ropes_[holdRope_].routed = false;
            restoreRope(ropes_[holdRope_], holdEnd_);
          }
          tool_ = 0;
        }
        break;
      case SAim::FreeEnd: {
        Rope& r = ropes_[saimIdx_ / 2];
        (saimIdx_ % 2 == 0 ? r.a : r.b).att = 1;
        holdRope_ = saimIdx_ / 2;
        holdEnd_ = saimIdx_ % 2;
        tool_ = 0;
        break;
      }
      case SAim::Drum: {
        const int TYPES[4] = {1, 3, 4, 6};
        int dtype = TYPES[std::clamp(saimIdx_, 0, 3)];
        bool ac = dtype == 3;
        int fromDrum = -1;
        for (int i = 0; i < int(ropes_.size()); i++)
          if (ropes_[i].b.att == 3 && ropes_[i].type == dtype) fromDrum = i;
        if (fromDrum >= 0) {
          // odcięcie kabla od bębna – drugi koniec do ręki
          Rope& r = ropes_[fromDrum];
          r.b.att = 1;
          r.maxNodes = int(r.p.size());
          holdRope_ = fromDrum;
          holdEnd_ = 1;
          toast("Odcięto kabel: " + std::to_string(int(r.seg * (r.p.size() - 1))) + " m");
        } else {
          Rope r;
          r.longCable = true;
          r.type = dtype;
          r.seg = 0.3f;
          r.color = 4;
          r.maxNodes = int((ac ? AC_CABLE_M : dtype == 1 ? LONG_CABLE_M : TOWER_CABLE_M) / r.seg);
          vec3 hp = handPos();
          vec3 dpos = drumOf(r);
          for (int k = 0; k < 4; k++) {
            vec3 q = glm::mix(hp, dpos, k / 3.f);
            r.p.push_back(q);
            r.prev.push_back(q);
          }
          r.a.att = 1;
          r.b.att = 3;
          ropes_.push_back(r);
          holdRope_ = int(ropes_.size()) - 1;
          holdEnd_ = 0;
          toast(ac ? "Rozwijasz przewód 230 V (do 45 m) – wtyczka CEE pasuje do niebieskich gniazd. Wróć do bębna i naciśnij E, by go odciąć"
                : dtype == 4 ? "Rozwijasz światłowód CPRI (do 80 m). Możesz z nim wejść po drabinie do RRU. Wróć do bębna (E), by go odciąć"
                : dtype == 6 ? "Rozwijasz kabel zasilający RRU −48 V (do 80 m). Możesz z nim wejść po drabinie. Wróć do bębna (E), by go odciąć"
                             : "Rozwijasz kabel z bębna (do 90 m). Wróć do bębna i naciśnij E, by go odciąć");
        }
        tool_ = 0;
        break;
      }
      case SAim::PatchBox: {
        Rope r;
        r.color = nextPatchColor_++ % 4;
        r.seg = 0.1f;
        int nn = int(PATCH_M / r.seg) + 1;
        r.maxNodes = nn;
        vec3 hp = handPos();
        for (int k = 0; k < nn; k++) {
          vec3 q = hp - vec3(0, k * r.seg * 0.6f, 0) + cam_.forward() * (k * 0.02f);
          r.p.push_back(q);
          r.prev.push_back(q);
        }
        r.a.att = 1;
        r.b.att = 1;   // trzymasz oba końce – po wpięciu jednego drugi zostaje w ręce
        ropes_.push_back(r);
        holdRope_ = int(ropes_.size()) - 1;
        holdEnd_ = 0;
        tool_ = 0;
        toast("Patchcord (oba końce w ręce) – po wpięciu obu sam dobierze długość. RJ45 albo zaciski −48 V");
        break;
      }
      case SAim::JumperBag: {
        Rope r;
        r.type = 5;
        r.color = 4;
        r.seg = 0.1f;
        int nn = int(JUMPER_M / r.seg) + 1;
        r.maxNodes = nn;
        vec3 hp = handPos();
        for (int k = 0; k < nn; k++) {
          vec3 q = hp - vec3(0, k * r.seg * 0.6f, 0) + cam_.forward() * (k * 0.02f);
          r.p.push_back(q);
          r.prev.push_back(q);
        }
        r.a.att = 1;
        r.b.att = 1;   // oba końce w ręce – drugi nie spadnie z podestu
        ropes_.push_back(r);
        holdRope_ = int(ropes_.size()) - 1;
        holdEnd_ = 0;
        tool_ = 0;
        toast("Jumper RF 1/2\" (oba końce w ręce) – RRU 900 → złącza anteny „pasmo niskie” (czerwone), RRU 1800/2100 → „pasmo wysokie” (niebieskie)");
        break;
      }
      case SAim::Hoist:
        if (!carrying_.empty()) {
          hoistItem_ = carrying_;
          carrying_.clear();
          toast(hoistT_ < 0.5f ? "Karton zaczepiony na haku. Wejdź na podest i wciągnij go korbą wciągarki"
                               : "Karton na haku – opuść go korbą wciągarki");
        } else {
          carrying_ = hoistItem_;
          hoistItem_.clear();
          tool_ = 0;
          if (const DeviceDef* dd = deviceDef(carrying_))
            toast("Odczepiono: " + dd->name + (hoistT_ > 0.5f ? " – zamontuj na maszcie sektora" : ""));
        }
        break;
      case SAim::Winch:
        hoistTarget_ = hoistT_ > 0.5f ? 0.f : 1.f;
        toast(hoistTarget_ > 0.5f ? (hoistItem_.empty() ? "Wciągasz pusty hak…" : "Wciągasz karton na wieżę…") : "Opuszczasz hak…");
        break;
      case SAim::Tray:
        layCables();
        break;
      case SAim::Item:
        audio::play("box_pick", 0.7f, 1.f, &floorItems_[saimIdx_].second);
        carrying_ = floorItems_[saimIdx_].first;
        floorItems_.erase(floorItems_.begin() + saimIdx_);
        tool_ = 0;
        if (const DeviceDef* dd = deviceDef(carrying_))
          toast("Niesiesz: " + dd->name +
                (dd->category == "switch" ? " – wolne miejsce jest w szafie w garażu"
                 : (dd->category == "antenna" || dd->category == "rru") ? " – zaczep na haku wciągarki pod wieżą"
                                                                         : " – zanieś do szafy pod wieżą"));
        break;
      case SAim::Slot: {
        const DeviceDef* cd = deviceDef(carrying_);
        if (cd && saimKey_ == cd->category) {
          slotDevice_[saimIdx_] = carrying_;
          const auto& sl = S.slots[saimIdx_];
          if (sl.tower) {
            char buf[160];
            std::snprintf(buf, sizeof(buf), "%s zamontowana na maszcie – sektor %s, azymut %.0f°", cd->category == "antenna" ? "Antena" : "RRU",
                          SECTOR_NAME[std::clamp(sl.sector, 0, 8)], sectorAzimuth(sl.sector));
            toast(buf);
          } else {
            toast("Zamontowano: " + cd->name);
          }
          carrying_.clear();
        } else {
          const DeviceDef* want = deviceDef(saimKey_);
          toast(std::string("To miejsce jest na: ") + (want ? want->name : saimKey_ == "switch" ? "przełącznik" : saimKey_ == "antenna" ? "antenę" : saimKey_ == "rru" ? "RRU" : saimKey_));
        }
        break;
      }
      case SAim::Installed: {
        const DeviceDef* dd = deviceDef(saimKey_);
        bool plugged = false;
        if (dd)
          for (auto& p : dd->ports)
            if (portBusy(dd->id + "." + p.first)) plugged = true;
        if (plugged) toast("Najpierw odłącz kable od tego urządzenia");
        else {
          carrying_ = slotDevice_[saimIdx_];
          slotDevice_[saimIdx_].clear();
        }
        break;
      }
      case SAim::CabDoor:
        cabOpen_ = !cabOpen_;
        audio::play("cab_door", 0.8f, 1.f, &S.cabFront);
        break;
      case SAim::LadderUp:
        if (!carrying_.empty()) { toast("Z kartonem nie wejdziesz po drabinie – zaczep go na haku wciągarki"); break; }
        climbing_ = true;
        climbS_ = 0;
        break;
      case SAim::LadderDown:
        if (!carrying_.empty()) { toast("Z kartonem nie zejdziesz – opuść go wciągarką (zaczep na haku)"); break; }
        climbing_ = true;
        climbS_ = 1;
        walk_.pos = S.ladderTop;
        break;
      default:
        break;
    }
  }
  // upuść / zwiń
  if (win_.pressed(GLFW_KEY_G)) {
    if (holdRope_ >= 0) {
      Rope& hr = ropes_[size_t(holdRope_)];
      if (hr.a.att == 1) hr.a.att = 0;   // upuszczasz wszystko, co trzymasz (także drugi koniec)
      if (hr.b.att == 1) hr.b.att = 0;
      holdRope_ = -1;
    } else if (!carrying_.empty()) {
      vec3 f = cam_.forward();
      vec3 p = walk_.pos + glm::normalize(vec3(f.x, 0, f.z) + vec3(1e-5f, 0, 0)) * 0.9f;
      vec3 l;
      bool rearOpen = ourVan_.rearL > 0.85f && ourVan_.rearR > 0.85f, slideOpen = ourVan_.slide > 0.85f;
      if (cargoLocal(p, l) && (inCargo_ || rearOpen || slideOpen)) {
        // na pakę: karton leży na podłodze ze sklejki i jedzie razem z autem
        l.x = std::clamp(l.x, -0.62f, 0.62f);
        l.z = std::clamp(l.z, -2.45f, 0.55f);
        l.y = 0.5f;
        vanCargo_[carrying_] = l;
        float c = std::cos(ourVan_.yaw), sn = std::sin(ourVan_.yaw);
        p = vec3(ourVan_.pos.x + l.x * c + l.z * sn, ourVan_.pos.y + l.y, ourVan_.pos.z - l.x * sn + l.z * c);
        toast("Karton na pace Iveco – pojedzie z autem");
      } else {
        p.y = wq_.groundHeight(p.x, p.z, walk_.pos.y + 0.3f);
      }
      floorItems_.push_back({carrying_, p});
      audio::play("box_drop", 0.8f, 1.f, &p);
      carrying_.clear();
    }
  }
  if (win_.pressed(GLFW_KEY_R) && holdRope_ >= 0 && !ropes_[size_t(holdRope_)].buried.empty()) {
    toast("Kabel jest zakopany – najpierw go odkop łopatą");
  } else if (win_.pressed(GLFW_KEY_R) && holdRope_ >= 0) {
    ropes_.erase(ropes_.begin() + holdRope_);
    holdRope_ = -1;
    toast("Kabel zwinięty");
  }
}

bool Game::canPlug(const std::string& key, std::string* why) const {
  if (holdRope_ < 0 || holdRope_ >= int(ropes_.size())) return false;
  const Rope& rr = ropes_[holdRope_];
  const RopeEnd& other = holdEnd_ == 0 ? rr.b : rr.a;
  std::string pt = portType(key);
  bool pwrPort = pt == "power", acPort = pt == "ac";
  auto fail = [&](const char* m) {
    if (why) *why = m;
    return false;
  };
  if (portBusy(key)) return fail("To gniazdo jest zajęte");
  if (other.att == 2 && other.port == key) return fail("Drugi koniec jest już w tym gnieździe");
  if (other.att == 2 && other.port.substr(0, other.port.find('.')) == key.substr(0, key.find('.')))
    return fail("Nie łączymy dwóch gniazd tego samego urządzenia");
  bool sfp = pt == "sfp", rf = pt == "rf", dcIn = pt == "dc";
  if (rr.type == 4 && !sfp) return fail("Światłowód pasuje tylko do gniazd optycznych SFP (CPRI)");
  if (rr.type != 4 && sfp) return fail("Gniazdo optyczne CPRI – potrzebny światłowód z żółtego bębna przy szafie");
  if (rr.type == 5 && !rf) return fail("Jumper RF pasuje tylko do złączy antenowych 7/16 DIN / 4.3-10");
  if (rr.type != 5 && rf) return fail("Złącze antenowe RF – potrzebny jumper z torby na podeście");
  if (dcIn && rr.type != 6) return fail("Wejście zasilania RRU – potrzebny kabel DC z bębna przy szafie");
  if (rr.type == 6 && !dcIn && !pwrPort) return fail("Kabel DC pasuje do zacisków −48 V prostownika i do wejścia zasilania RRU");
  if (rr.type == 6 && pwrPort && other.att == 2 && portType(other.port) == "power") return fail("Drugi koniec jest już w zaciskach – ten idzie do RRU");
  if (rr.type == 3 && !acPort) return fail("Wtyczka CEE 230 V pasuje tylko do niebieskiego gniazda siłowego");
  if (rr.type != 3 && acPort) return fail("To gniazdo 230 V – potrzebny przewód z bębna przy garażu (wtyczka CEE)");
  if (rr.type == 1 && pwrPort) return fail("Kabel ziemny nie pasuje do zacisków zasilania");
  if (rr.type == 0 && pwrPort && other.att == 2) return fail("To zaciski zasilania – drugi koniec jest w gnieździe danych");
  if (rr.type == 2 && !pwrPort) return fail("To przewód zasilający – pasuje tylko do zacisków −48 V");
  return true;
}

void Game::drawPortHighlights() {
  if (holdRope_ < 0 || mode_ != Mode::Walk) return;
  vec2 S = ui_.size;
  vec3 eye = cam_.position;
  float pulse = 0.5f + 0.5f * std::sin(ui_.time * 6.f);
  // z poradnikiem świecą tylko gniazda z bieżącego kroku
  std::vector<std::string> only;
  if (tutOn_ && !tutWelcome_) only = tutorialPorts(tutStep_);
  for (auto& [key, name] : allPorts()) {
    if (!portReachable(key)) continue;
    if (portBusy(key)) continue;
    if (!only.empty() && std::find(only.begin(), only.end(), key) == only.end()) continue;
    vec3 p;
    if (!portWorld(key, p)) continue;
    float dist = glm::length(p - eye);
    if (dist > 9.f) continue;
    vec2 sp;
    float depth;
    if (!cam_.project(p, S, sp, depth)) continue;
    bool ok = canPlug(key);
    bool aimed = saim_ == SAim::Port && saimKey_ == key;
    float scale = std::clamp(2.5f / std::max(dist, 0.3f), 0.5f, 2.2f);
    if (ok) {
      float r = ui_.s(7.f * scale) * (aimed ? 1.5f : 1.f) + pulse * ui_.s(2);
      std::string pt = portType(key);
      vec4 c = (pt == "power" || pt == "dc") ? vec4(1.0f, 0.45f, 0.3f, 0.95f)
               : pt == "ac"  ? vec4(0.4f, 0.7f, 1.0f, 0.95f)
               : pt == "sfp" ? vec4(1.0f, 0.85f, 0.2f, 0.95f)
               : pt == "rf"  ? vec4(0.85f, 0.9f, 1.0f, 0.95f)
                             : vec4(0.35f, 1.0f, 0.55f, 0.95f);
      ui_.rect(Rect{sp.x - r, sp.y - r, r * 2, r * 2}, vec4(c.r, c.g, c.b, 0.12f + 0.1f * pulse), r, ui_.s(2.f), c);
      if (aimed) ui_.textShadowed(vec2(sp.x, sp.y - r - ui_.s(20)), name, Font::SemiBold, 13, c, Align::Center);
    } else if (only.empty()) {
      float r = ui_.s(2.5f * scale);
      ui_.rect(Rect{sp.x - r, sp.y - r, r * 2, r * 2}, vec4(0.6f, 0.6f, 0.62f, 0.45f), r);
    }
  }
}

// ------------------------------------------------------------------ obiekty do narysowania

void Game::stationModels(std::vector<std::pair<std::string, mat4>>& out) const {
  const auto& S = map_.base.station;
  if (!S.valid) return;
  float rot = map_.base.rotation;
  auto boxOf = [&](const std::string& id) {
    const DeviceDef* dd = deviceDef(id);
    return dd ? dd->box : std::string("item_box");
  };
  for (auto& [id, pos] : floorItems_) out.push_back({boxOf(id), placeMatrix(pos, vanCargo_.count(id) ? ourVan_.yaw : rot)});
  for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++)
    if (!slotDevice_[i].empty())
      if (const DeviceDef* dd = deviceDef(slotDevice_[i])) out.push_back({dd->proto, slotMatrix(int(i))});
  if (!hoistItem_.empty() && S.hasHoist) {
    std::string bx = boxOf(hoistItem_);
    float h = bx == "item_box_ant" ? 0.24f : bx == "item_box_rru" ? 0.6f : 0.32f;
    out.push_back({bx, placeMatrix(hookPos() - vec3(0, h + 0.3f, 0), rot)});
  }
  vehicleModels(out);
  if (!carrying_.empty() && mode_ == Mode::Walk) {
    mat4 inv = glm::inverse(cam_.view);
    std::string bx = boxOf(carrying_);
    mat4 m;
    if (bx == "item_box_ant") {   // długi karton niesiony pod pachą, wzdłuż kierunku patrzenia
      m = glm::translate(inv, vec3(0.32f, -0.55f, -0.85f));
      m = glm::rotate(m, glm::radians(90.f), vec3(0, 1, 0));
    } else {
      m = glm::translate(inv, vec3(0.0f, bx == "item_box_rru" ? -0.8f : -0.62f, -0.75f));
      m = glm::rotate(m, 0.15f, vec3(1, 0, 0));
    }
    out.push_back({bx, m});
  }
}

Game::StationState Game::stationState() const {
  StationState st;
  const auto& S = map_.base.station;
  for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++) {
    if (S.slots[i].garage || S.slots[i].tower) continue;   // przełączniki w garażu są opcjonalne, wieża liczona osobno
    if (extSlot(S.slots[i].id)) continue;   // miejsca na rozbudowę nie są brakami, ale urządzenie w nich się liczy (slotMet)
    st.total++;
    if (slotMet(S.slots, slotDevice_, i)) st.installed++;
  }
  NetState ns = computeNetwork();
  st.power = ns.bbuPower;
  st.battery = ns.battery;
  st.transmission = ns.bbuTransmission;
  st.ac = ns.psuAC;
  st.ready = st.installed == st.total && st.power && st.transmission;
  return st;
}

// ------------------------------------------------------------------ zasięg i zamówienia

