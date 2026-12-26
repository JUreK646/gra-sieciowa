// Wiele stacji „jak w bazie”: każda wieża z działki ma szafę zewnętrzną (BBU, prostownik, akumulatory, moduł transmisji),
// drabinę, pomost z masztami sektorów, wciągarkę, bębny z kablami i trasę kablową – wszystko obsługiwane ręcznie,
// tak samo jak w bazie. Logika stacji (station.cpp) działa na aktywnej stacji w map_.base.station; tu przełączamy,
// która stacja jest aktywna (ta, przy której stoi gracz), a pozostałe pamiętają swój stan i dalej nadają.
// Różnice względem bazy: prąd z licznika przy bramie (meter.ac), transmisja z radiolinii (DDF – ddf.rl).

#include "game/game.h"
#include <cmath>
#include <cstring>

namespace {
mat4 frameOf(vec3 p, float rot) { return glm::rotate(glm::translate(mat4(1), p), rot, vec3(0, 1, 0)); }
vec3 xf(const mat4& m, vec3 p) { return vec3(m * vec4(p, 1)); }
vec3 xd(const mat4& m, vec3 d) { return glm::normalize(glm::mat3(m) * d); }

void swapGeom(StationData& a, StationData& b) {
  std::swap(a.valid, b.valid);
  std::swap(a.ladderBottom, b.ladderBottom);
  std::swap(a.ladderTop, b.ladderTop);
  for (int i = 0; i < 4; i++) std::swap(a.platform[i], b.platform[i]);
  std::swap(a.platformN, b.platformN);
  std::swap(a.platformH, b.platformH);
  std::swap(a.cabPos, b.cabPos);
  std::swap(a.cabFront, b.cabFront);
  std::swap(a.cabRot, b.cabRot);
  std::swap(a.slots, b.slots);
  std::swap(a.ddf, b.ddf);
  std::swap(a.patchSource, b.patchSource);
  std::swap(a.drum, b.drum);
  std::swap(a.drumAC, b.drumAC);
  std::swap(a.drumFiber, b.drumFiber);
  std::swap(a.drumDC, b.drumDC);
  std::swap(a.jumperSource, b.jumperSource);
  std::swap(a.hoistTop, b.hoistTop);
  std::swap(a.hoistBottom, b.hoistBottom);
  std::swap(a.hoistWinch, b.hoistWinch);
  std::swap(a.hasHoist, b.hasHoist);
  std::swap(a.cableRoute, b.cableRoute);
  std::swap(a.sectorRoutes, b.sectorRoutes);
}
}  // namespace

vec3 Game::siteCabLocal(const Site& s) const {
  auto it = map_.base.station.towers.find(s.tower);
  vec3 cab = it != map_.base.station.towers.end() ? it->second.cab : vec3(0);
  if (s.rival >= 0) cab = vec3(-cab.x, cab.y, -cab.z);   // róg placu naprzeciw szafy operatora wieży
  return cab;
}

int Game::siteIndex(const std::string& id) const {
  for (size_t i = 0; i < sites_.size(); i++)
    if (sites_[i].id == id) return int(i);
  return -1;
}

mat4 Game::cabinetFrame(int idx) const {
  if (idx < 0) {
    const StationData& B = activeStation_ < 0 ? map_.base.station : baseStore_.st;
    return frameOf(B.cabPos, B.cabRot);
  }
  const Site& s = sites_[size_t(idx)];
  return frameOf(xf(frameOf(s.pos, s.rot), siteCabLocal(s)), s.rot - cabFrontAng_);   // front szafy w stronę bramy
}

void Game::buildSiteStation(Site& s) {
  if (s.station || !s.built) return;
  auto it = map_.base.station.towers.find(s.tower);
  if (it == map_.base.station.towers.end() || !it->second.station) return;
  const TowerType& T = it->second;
  const StationData& B = activeStation_ < 0 ? map_.base.station : baseStore_.st;   // wzorzec szafy z bazy
  mat4 site = frameOf(s.pos, s.rot);
  vec3 cabW = xf(site, siteCabLocal(s));
  float cabRot = s.rot - cabFrontAng_;   // szafa obrócona frontem do bramy (lokalne +z placu)
  mat4 rel = frameOf(cabW, cabRot) * glm::inverse(frameOf(B.cabPos, B.cabRot));
  StationData st;
  st.valid = true;
  st.ladderBottom = xf(site, T.ladderBottom);
  st.ladderTop = xf(site, T.ladderTop);
  st.platformN = std::min(4, int(T.platform.size()));
  for (int i = 0; i < st.platformN; i++) st.platform[i] = xf(site, T.platform[size_t(i)]);
  st.platformH = s.pos.y + T.platformH;
  st.cabPos = cabW;
  st.cabFront = xf(rel, B.cabFront);
  st.cabRot = cabRot;
  for (auto& sl : B.slots)
    if (!sl.tower && !sl.garage) {
      StationSlot c = sl;
      c.origin = xf(rel, sl.origin);
      st.slots.push_back(c);
    }
  for (auto& sl : T.slots) {
    // kolokacja: maszty nr 1 zajmuje operator wieży – my wieszamy sprzęt na drugich rurach sektorów
    if (s.rival >= 0) {
      const std::string& id = sl.id;
      auto ends = [&](const char* e) { size_t n = std::strlen(e); return id.size() >= n && id.compare(id.size() - n, n, e) == 0; };
      if (!(ends("_ant2") || ends("_rru3") || ends("_rru4"))) continue;
    }
    StationSlot c = sl;
    c.origin = xf(site, sl.origin);
    c.rot = s.rot + sl.rot;
    st.slots.push_back(c);
  }
  for (auto& p : B.ddf) {
    if (p.id.rfind("ddf.", 0) != 0) continue;
    RackPort q = p;
    q.pos = xf(rel, p.pos);
    if (q.hasDir) q.dir = xd(rel, p.dir);
    if (q.id == "ddf.garage") {
      q.id = "ddf.rl";
      q.name = "DDF – Radiolinia (IF z masztu)";
    }
    st.ddf.push_back(q);
  }
  RackPort meter;
  meter.id = "meter.ac";
  meter.name = "Licznik – gniazdo siłowe 230 V";
  meter.pos = xf(site, T.meter);
  meter.type = "ac";
  meter.dir = xd(site, T.meterDir);
  meter.hasDir = true;
  st.ddf.push_back(meter);
  {   // gniazda dla drugiego i trzeciego prostownika (obok, wyżej)
    vec3 side = xd(frameOf(vec3(0), s.rot), vec3(1, 0, 0));
    for (int k = 2; k <= 3; k++) {
      RackPort m2 = meter;
      m2.id = "meter.ac" + std::to_string(k);
      m2.name = "Licznik – gniazdo siłowe 230 V (" + std::to_string(k) + ")";
      m2.pos = meter.pos + side * (k == 2 ? -0.15f : 0.15f) + vec3(0, 0.23f, 0);
      st.ddf.push_back(m2);
    }
  }
  vec3 side = xd(frameOf(vec3(0), s.rot), vec3(1, 0, 0));
  st.patchSource = vec3(cabW.x, s.pos.y + 0.3f, cabW.z) - side * 1.0f + xd(frameOf(vec3(0), s.rot), vec3(0, 0, 1)) * 0.6f;
  st.drum = vec3(0, -5000, 0);   // kabel ziemny do garażu – tu niepotrzebny
  st.drumFiber = xf(site, T.drumFiber);
  st.drumDC = xf(site, T.drumDC);
  st.drumAC = xf(site, T.drumAC);
  st.jumperSource = xf(site, T.jumperSource);
  st.hoistTop = xf(site, T.hoistTop);
  st.hoistBottom = xf(site, T.hoistBottom);
  st.hoistWinch = xf(site, T.hoistWinch);
  st.hasHoist = true;
  if (B.cableRoute.size() >= 3) {
    for (int i = 0; i < 3; i++) st.cableRoute.push_back(xf(rel, B.cableRoute[size_t(i)]));
    vec3 ex = st.cableRoute.back();
    ex.y = s.pos.y + (s.tower == "tower_roof6" ? 0.35f : 2.43f);   // dach: koryto tuż nad stropem, plac: most kablowy
    st.cableRoute.push_back(ex);
  }
  st.cableRoute.push_back(xf(site, T.trayBottom));
  st.cableRoute.push_back(xf(site, T.trayTop));
  for (auto& r : T.sectorRoutes) {
    std::vector<vec3> rr;
    for (auto& p : r) rr.push_back(xf(site, p));
    st.sectorRoutes.push_back(rr);
  }
  s.store = StationStore{};
  s.store.st = st;
  s.store.slotDevice.assign(st.slots.size(), "");
  s.store.slotTilt.assign(st.slots.size(), 2.f);
  s.station = true;
  wq_.addFloor(vec2(cabW.x, cabW.z), vec2(0.6f, 0.55f), cabRot, cabW.y + 0.22f);   // cokół szafy
}

bool Game::activateStation(int to, bool force) {
  if (to == activeStation_) return true;
  if (to >= int(sites_.size()) || (to >= 0 && !sites_[size_t(to)].station)) return false;
  if (!force && (holdRope_ >= 0 || climbing_ || hoistT_ != hoistTarget_ || panel_ != Interact::None)) return false;
  StationStore& cur = storeOf(activeStation_);
  cur.net = computeNetwork();
  cur.radios = activeRadios();
  cur.ropes = std::move(ropes_);
  ropes_.clear();
  cur.slotDevice = std::move(slotDevice_);
  cur.slotTilt = std::move(slotTilt_);
  cur.cabOpen = cabOpen_;
  cur.cabT = cabT_;
  cur.hoistT = hoistTarget_;
  cur.hoistItem = hoistItem_;
  cur.wasOnAir = towerWasOnAir_;
  swapGeom(map_.base.station, cur.st);
  StationStore& nx = storeOf(to);
  swapGeom(map_.base.station, nx.st);
  ropes_ = std::move(nx.ropes);
  nx.ropes.clear();
  slotDevice_ = std::move(nx.slotDevice);
  slotTilt_ = std::move(nx.slotTilt);
  cabOpen_ = nx.cabOpen;
  cabT_ = nx.cabT;
  hoistT_ = hoistTarget_ = nx.hoistT;
  hoistItem_ = nx.hoistItem;
  towerWasOnAir_ = nx.wasOnAir;
  holdRope_ = -1;
  activeStation_ = to;
  const auto& S = map_.base.station;
  if (slotDevice_.size() != S.slots.size()) slotDevice_.resize(S.slots.size());
  if (slotTilt_.size() != S.slots.size()) slotTilt_.resize(S.slots.size(), 2.f);
  wq_.setPlatform(S.platform, S.platformN, S.platformH, !nx.rails);
  nx.rails = true;
  lastCabRot_ = 1e9f;
  // mapa zasięgu liczy się od nowa tylko, gdy zmienią się nadajniki (klucz z listy radiów) – nie przy samym przełączeniu
  return true;
}

void Game::autoSelectStation() {
  if (mode_ != Mode::Walk || inVan_) return;
  int want = -2;
  float best = 1e9f;
  for (size_t i = 0; i < sites_.size(); i++) {
    const Site& s = sites_[i];
    if (!s.station) continue;
    auto it = map_.base.station.towers.find(s.tower);
    float r = (it != map_.base.station.towers.end() ? it->second.yardSize * 0.5f : 8.f) + 25.f;
    float d = glm::length(vec2(walk_.pos.x - s.pos.x, walk_.pos.z - s.pos.z));
    if (d < r && d < best) {
      best = d;
      want = int(i);
    }
  }
  if (want == -2 && glm::length(vec2(walk_.pos.x - baseTowerPos_.x, walk_.pos.z - baseTowerPos_.z)) < 70.f) want = -1;
  if (want != -2 && want != activeStation_) activateStation(want);
}

Game::NetState Game::stationNet(int idx) const {
  if (idx == activeStation_) return computeNetwork();
  return idx < 0 ? baseStore_.net : sites_[size_t(idx)].store.net;
}

std::vector<Game::SectorRadio> Game::activeRadios() const {
  // warstwy aktywnej stacji gotowe technicznie (filtr PEM i obniżenie mocy nakłada sieć)
  std::vector<SectorRadio> out;
  const auto& S = map_.base.station;
  if (!S.valid) return out;
  NetState ns = computeNetwork();
  for (auto& L : ns.layers) {
    SectorRadio r;
    r.sector = L.sector;
    r.band = L.band;
    r.tech = L.tech;
    r.freq = bandFreq(L.band);
    r.trx = L.trx;
    r.mimo = L.mimo;
    r.hbw = L.hbw;
    r.azimuth = sectorAzimuth(L.sector);
    bool found = false;
    for (size_t i = 0; i < S.slots.size() && i < slotTilt_.size() && i < slotDevice_.size(); i++)   // antena tej warstwy (jej tilt i położenie; AAU w miejscu RRU)
      if (S.slots[i].tower && !L.antId.empty() && slotDevice_[i] == L.antId) {
        r.tilt = slotTilt_[i];
        r.pos = S.slots[i].origin + vec3(0, 0.75f, 0);
        found = true;
      }
    if (!found)
      for (size_t i = 0; i < S.slots.size() && i < slotTilt_.size(); i++)
        if (S.slots[i].tower && S.slots[i].sector == L.sector && S.slots[i].accepts == "antenna") {
          r.tilt = slotTilt_[i];
          r.pos = S.slots[i].origin + vec3(0, 0.75f, 0);
          break;
        }
    float pdbm = 10.f * std::log10(std::max(L.powerW, 1.f) * 1000.f);
    r.eirp = pdbm + L.gain - 1.f - (L.diversity ? 0.f : 3.f) + (L.mimo >= 8 && L.mimo < 32 ? 2.5f : L.mimo >= 4 && L.mimo < 32 ? 1.5f : 0.f);   // 4T4R / 8T8R: zysk z wielu torów
    out.push_back(r);
  }
  return out;
}

// ------------------------------------------------------------------ ekipa TelMont: podłączenie szafy

bool Game::crewCable(const std::string& a, const std::string& b) {
  vec3 pa, pb;
  if (portBusy(a) || portBusy(b) || !portWorld(a, pa) || !portWorld(b, pb)) return false;
  const auto& S = map_.base.station;
  Rope r;
  std::string pt = portType(a);
  r.type = pt == "ac" ? 3 : pt == "power" ? 2 : 0;
  r.longCable = r.type == 3;
  r.seg = r.longCable ? 0.3f : 0.1f;
  r.color = r.type == 3 ? 4 : 2;
  r.a = {2, a};
  r.b = {2, b};
  vec3 da = portDir(a) * 0.012f, db = portDir(b) * 0.012f;
  if (r.longCable) {
    // przewód 230 V: z licznika po ziemi do frontu szafy i przez otwór drzwi do gniazda
    vec3 fr = glm::normalize(vec3(S.cabFront.x - S.cabPos.x, 0, S.cabFront.z - S.cabPos.z) + vec3(1e-5f, 0, 0));
    vec3 g1(pa.x, 0, pa.z), g2 = S.cabFront + fr * 0.2f;
    g1.y = wq_.groundHeight(g1.x, g1.z, pa.y) + 0.02f;
    g2.y = wq_.groundHeight(g2.x, g2.z, g2.y + 1.f) + 0.02f;
    vec3 in = S.cabFront - fr * 0.35f;
    in.y = pb.y;
    std::vector<vec3> key{pa + da, g1, g2, in, pb + db};
    if (portArea(a) == 2) std::reverse(key.begin(), key.end());   // „a” w szafie – trasa od drugiej strony
    float L = 0;
    for (size_t i = 1; i < key.size(); i++) L += glm::length(key[i] - key[i - 1]);
    int n = std::max(5, int(L * 1.08f / r.seg) + 1);
    float step = L / float(n - 1), t = 0;
    size_t k = 0;
    float acc = 0;
    for (int i = 0; i < n; i++, t += step) {
      while (k + 2 < key.size() && acc + glm::length(key[k + 1] - key[k]) < t) acc += glm::length(key[k + 1] - key[k]), k++;
      float sl = glm::length(key[k + 1] - key[k]);
      r.p.push_back(glm::mix(key[k], key[k + 1], std::clamp((t - acc) / std::max(sl, 1e-5f), 0.f, 1.f)));
    }
    r.prev = r.p;
    r.maxNodes = n;
    ropes_.push_back(r);
    return true;
  }
  r.p = {pa + da, pb + db};
  r.prev = r.p;
  r.maxNodes = 2;
  fitRope(r);   // patchcord / przewód −48 V: długość dobrana do gniazd
  ropes_.push_back(r);
  return true;
}

void Game::crewWireSite(int idx) {
  Site& s = sites_[size_t(idx)];
  s.crewWire = false;
  int prev = activeStation_;
  if (prev != idx) activateStation(idx, true);
  const auto& S = map_.base.station;
  std::map<std::string, std::string> role;
  int fitted = 0;
  for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++) {
    const auto& sl = S.slots[i];
    if (sl.tower || sl.garage || extSlot(sl.id)) continue;
    const std::string& a = sl.accepts;
    std::string model = a == "bbu" ? "tt_bbu" : a == "psu" ? "tt_psu" : a == "battery" ? "tt_bat" : a == "tx" ? "tt_tx" : "";
    if (model.empty()) continue;
    if (!slotMet(S.slots, slotDevice_, i) && s.crewFit) {
      slotDevice_[i] = createDevice(model);
      fitted++;
    }
    if (!slotDevice_[i].empty() && !role.count(a)) role[a] = slotDevice_[i];
  }
  for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++)   // urządzenie w miejscu na rozbudowę zamiast w podstawowym
    if (extSlot(S.slots[i].id) && !slotDevice_[i].empty() && !role.count(S.slots[i].accepts)) role[S.slots[i].accepts] = slotDevice_[i];
  int cables = 0;
  auto has = [&](const char* k) { return role.count(k) > 0; };
  if (has("tx")) cables += crewCable("ddf.out1", role["tx"] + ".line");
  if (has("tx") && has("bbu")) cables += crewCable(role["tx"] + ".e1", role["bbu"] + ".e1");
  if (s.crewFit && has("psu")) {
    if (has("bbu")) cables += crewCable(role["psu"] + ".dc1", role["bbu"] + ".pwr");
    if (has("battery")) cables += crewCable(role["psu"] + ".bat", role["battery"] + ".dc");
    cables += crewCable("meter.ac", role["psu"] + ".ac");
  }
  for (int k = 0; k < 240; k++) updateRopes(1.f / 60.f);
  NetState ns = computeNetwork();
  std::string why;
  float bh = backhaulMbps(s, &why);
  std::string body = "Radiolinia zamontowana na maszcie, kabel IF doprowadzony do przełącznicy DDF w szafie (gniazdo „Radiolinia”).";
  if (fitted > 0) body += " Zamontowaliśmy w szafie " + std::to_string(fitted) + " urządz." + (fitted == 1 ? "enie" : "enia") + ".";
  body += cables > 0 ? " Ułożyliśmy " + std::to_string(cables) + " kabl" + (cables == 1 ? "" : cables < 5 ? "e" : "i") + " w szafie (DDF → moduł transmisji → BBU" +
                           (s.crewFit ? ", licznik → prostownik → BBU, akumulatory" : "") + ")."
                     : " Gniazda w szafie były już zajęte – nic nie przepinaliśmy.";
  if (!has("tx") || !has("bbu"))
    body += " Brakuje " + std::string(!has("bbu") ? "BBU" : "modułu transmisji") + " – zamów w Hurtowni albo zleć nam wyposażenie szafy (program Stacje).";
  body += bh > 0 ? std::string(" Przęsło zestawione.") : " Uwaga: przęsło nie działa (" + why + ").";
  body += ns.bbuTransmission ? " BBU ma transmisję." : "";
  body += ns.psuAC && ns.bbuPower ? " Zasilanie BBU działa." : "";
  body += " Anteny i radia (RRU) na wieży montujesz sam.";
  mail("Ekipa montażowa TelMont", "Prace zakończone – " + siteName(s.id), body);
  toast("TelMont: stacja " + siteName(s.id) + " podłączona");
  s.crewFit = false;
  if (prev != idx) activateStation(prev, true);
  coverageKey_ = -1;
}
