// Pracownicy firmy: monterzy na etacie. Zatrudniasz ich w programie Kadry (kandydaci z ogłoszenia, pensja co miesiąc),
// a potem wysyłasz na stację: przyjeżdżają autem firmowym, zabierają sprzęt z placu stacji (i z bazy), wieszają anteny
// i RRU w wybranych sektorach, montują urządzenia w szafie i podłączają kable (CPRI, −48 V, jumpery RF, szafa).
// Praca na wysokości tylko w co najmniej dwie osoby (BHP), w dni robocze 7–17. Bardziej doświadczeni pracują szybciej.

#include "core/audio.h"
#include "game/game.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include "core/core.h"

namespace {
std::string dateOfS(double minutes) {
  GameDate d = gameDate(minutes);
  char b[40];
  std::snprintf(b, sizeof(b), "%02d.%02d.%d, %02d:%02d", d.day, d.month, d.year, d.hour, d.minute);
  return b;
}
std::string zlS(double v) {
  long x = long(std::llround(v));
  std::string s = std::to_string(std::labs(x)), o;
  int n = 0;
  for (int i = int(s.size()) - 1; i >= 0; i--) {
    o.insert(o.begin(), s[size_t(i)]);
    if (++n % 3 == 0 && i > 0) o.insert(0, " ");
  }
  return (x < 0 ? "−" : "") + o + " zł";
}
uint32_t hashW(const std::string& s, uint32_t h = 2166136261u) {
  for (char c : s) h = (h ^ uint8_t(c)) * 16777619u;
  return h;
}
const char* SECT[9] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};
bool endsWith(const std::string& s, const char* e) {
  size_t n = std::strlen(e);
  return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}
bool workTime(double t) {
  GameDate d = gameDate(t);
  return d.wday != 0 && d.wday != 6 && d.hour >= 7 && d.hour < 17;
}
double nextWork(double t) {
  for (int k = 0; k < 10; k++) {
    GameDate d = gameDate(t);
    double day0 = std::floor(t / 1440.0) * 1440.0;
    if (d.wday == 0 || d.wday == 6 || d.hour >= 17) {
      t = day0 + 1440.0 + 7 * 60;
      continue;
    }
    if (d.hour < 7) t = day0 + 7 * 60;
    return t;
  }
  return t;
}
}  // namespace

double Game::nextWorkTime(double t) { return nextWork(t); }
bool Game::staffAtWork() const { return workTime(clock_.minutes); }

// ------------------------------------------------------------------ kadry

void Game::refreshCandidates() {
  GameDate d = gameDate(clock_.minutes);
  int m = d.year * 12 + d.month;
  if (m == candMonth_) return;
  candMonth_ = m;
  static const char* FIRST[] = {"Marek", "Tomasz", "Krzysztof", "Paweł", "Piotr", "Andrzej", "Michał", "Grzegorz", "Jacek", "Łukasz",
                                "Rafał", "Dariusz", "Kamil", "Sebastian", "Wojciech", "Adam", "Anna", "Katarzyna", "Robert", "Zbigniew"};
  static const char* LAST[] = {"Nowak", "Mazur", "Krawczyk", "Pawlak", "Król", "Wieczorek", "Kaczmarek", "Sikora", "Baran", "Duda",
                               "Wróbel", "Kubiak", "Adamczyk", "Zając", "Sowa", "Pietrzak", "Michalak", "Jasiński", "Walczak", "Górecki"};
  float yr = d.year + d.yday / 365.f;
  candidates_.clear();
  for (int k = 0; k < 3; k++) {
    uint32_t h = hashW(std::to_string(m) + "#" + std::to_string(k));
    Worker w;
    w.name = std::string(FIRST[h % 20]) + " " + LAST[(h / 20) % 20];
    w.level = 1 + int((h / 400) % 3);
    const float BASE[3] = {2100, 2900, 3800};   // pensja brutto (2000 r.)
    w.wage = std::round(BASE[w.level - 1] * std::pow(1.045f, std::max(0.f, yr - 2000.f)) * (0.92f + float((h / 1200) % 17) / 100.f) / 10.f) * 10.f;
    candidates_.push_back(w);
  }
}

bool Game::hireWorker(size_t i, std::string* why) {
  if (i >= candidates_.size()) return false;
  if (staff_.size() >= officeCrew()) {
    if (why) *why = "Za dużo pracowników – firma ma miejsce dla " + std::to_string(officeCrew()) + " monterów. Rozbuduj siedzibę (program Siedziba).";
    return false;
  }
  Worker w = candidates_[i];
  w.hired = clock_.minutes;
  staff_.push_back(w);
  candidates_.erase(candidates_.begin() + long(i));
  const char* LV[3] = {"monter", "monter wysokościowy", "brygadzista"};
  mail("Kadry", "Nowy pracownik: " + w.name,
       w.name + " (" + LV[w.level - 1] + ") zaczyna pracę od jutra. Pensja " + zlS(w.wage) +
           " miesięcznie. Szkolenie BHP do pracy na wysokości i badania lekarskie – zrobione. Wyślesz go na stację w programie Kadry.");
  toast("Zatrudniono: " + w.name);
  return true;
}

void Game::fireWorker(size_t i) {
  if (i >= staff_.size() || workerBusy(int(i))) return;
  Worker w = staff_[i];
  money_ -= w.wage;   // odprawa: miesięczna pensja
  monthCost_ += w.wage;
  staff_.erase(staff_.begin() + long(i));
  for (auto& j : jobs_)
    for (auto& c : j.crew)
      if (c > int(i)) c--;
  toast("Zwolniono: " + w.name + " (odprawa " + zlS(w.wage) + ")");
}

float Game::staffWagesMonth() const {
  float s = 0;
  for (auto& w : staff_) s += w.wage * 1.2f;   // pensja + składki pracodawcy
  return s;
}

bool Game::workerBusy(int w) const {
  for (auto& j : jobs_)
    for (int c : j.crew)
      if (c == w) return true;
  return false;
}

// ------------------------------------------------------------------ sprzęt na placu stacji

std::vector<std::string> Game::yardItems(int idx) const {
  std::vector<std::string> out;
  vec3 c;
  float r;
  if (idx < 0) {
    c = map_.base.garage;
    r = 45.f;
  } else {
    const Site& s = sites_[size_t(idx)];
    c = s.pos;
    float f = fenceSize(s.tower);
    r = f > 0 ? f * 0.75f + 4.f : 26.f;
  }
  for (auto& [id, p] : floorItems_) {
    if (id == carrying_ || id == hoistItem_) continue;
    bool reserved = false;   // już w innym zleceniu monterów
    for (auto& j : jobs_)
      for (auto& st : j.steps) reserved |= st.dev == id;
    if (reserved) continue;
    if (glm::length(vec2(p.x - c.x, p.z - c.z)) > r) continue;
    const DeviceDef* d = deviceDef(id);
    if (!d) continue;
    const std::string& k = d->category;
    if (k == "antenna" || k == "rru" || k == "bbu" || k == "psu" || k == "battery" || k == "tx") out.push_back(id);
  }
  return out;
}

int Game::siteSectors(int idx) const {
  const StationData& S = idx == activeStation_ ? map_.base.station : idx < 0 ? baseStore_.st : sites_[size_t(idx)].store.st;
  int n = 0;
  for (auto& sl : S.slots)
    if (sl.tower && sl.sector >= 0) n = std::max(n, sl.sector + 1);
  return n;
}

bool Game::orderStaffJob(int idx, std::string* why) {
  if (idx >= int(sites_.size()) || (idx >= 0 && !sites_[size_t(idx)].station)) {
    if (why) *why = "Ta stacja nie jest jeszcze gotowa";
    return false;
  }
  std::string site = idx < 0 ? "base" : sites_[size_t(idx)].id;
  for (auto& j : jobs_)
    if (j.site == site) {
      if (why) *why = "Monterzy już mają zlecenie na tej stacji";
      return false;
    }
  std::vector<int> crew;
  for (int i = 0; i < int(staff_.size()); i++)
    if (!workerBusy(i) && crew.size() < 4) crew.push_back(i);
  if (crew.empty()) {
    if (why) *why = staff_.empty() ? "Nie masz monterów – zatrudnij ich w programie Kadry" : "Wszyscy monterzy są zajęci";
    return false;
  }
  StaffJob j;
  j.site = site;
  j.crew = crew;
  auto addItem = [&](const std::string& id) {
    const DeviceDef* d = deviceDef(id);
    if (!d) return;
    JobStep st;
    st.dev = id;
    auto it = jobSector_.find(id);
    st.sector = it != jobSector_.end() ? it->second : -1;
    if (d->category == "antenna") st.kind = 1, st.hours = 3.0f;
    else if (d->category == "rru") st.kind = 2, st.hours = 2.5f;
    else if (idx >= 0) st.kind = 0, st.hours = 1.5f;
    else return;   // w bazie szafa jest w garażu – urządzenia szafy montujesz sam
    j.steps.push_back(st);
  };
  for (auto& id : yardItems(idx)) addItem(id);
  if (idx >= 0)
    for (auto& id : yardItems(-1)) {
      addItem(id);
      if (!j.steps.empty() && j.steps.back().dev == id) j.cargo.push_back(id);
    }
  // najpierw szafa, potem anteny, potem radia (RRU wisi pod anteną, jumpery do niej)
  std::stable_sort(j.steps.begin(), j.steps.end(), [](const JobStep& a, const JobStep& b) { return a.kind < b.kind; });
  bool tower = false;
  int rrus = 0;
  for (auto& s : j.steps) {
    tower |= s.kind == 1 || s.kind == 2;
    rrus += s.kind == 2;
  }
  {
    const StationData& S = idx == activeStation_ ? map_.base.station : idx < 0 ? baseStore_.st : sites_[size_t(idx)].store.st;
    const auto& dev = idx == activeStation_ ? slotDevice_ : idx < 0 ? baseStore_.slotDevice : sites_[size_t(idx)].store.slotDevice;
    for (size_t i = 0; i < S.slots.size() && i < dev.size(); i++)
      if (S.slots[i].tower && S.slots[i].accepts == "rru" && !dev[i].empty()) rrus++;
  }
  if (jobWire_) {
    JobStep w;
    w.kind = 3;
    w.hours = std::min(8.f, 1.0f + 0.9f * float(rrus));
    tower |= rrus > 0;
    j.steps.push_back(w);
  }
  if (j.steps.empty()) {
    if (why) *why = "Na placu stacji (ani w bazie) nie ma sprzętu do montażu – zamów go w Hurtowni";
    return false;
  }
  if (tower && crew.size() < 2) {
    if (why) *why = "Praca na wysokości: potrzeba co najmniej dwóch wolnych monterów (BHP)";
    return false;
  }
  // dojazd z bazy autem firmowym (~45 km/h po drogach lokalnych) + załadunek
  vec3 from = map_.base.garage, to = idx < 0 ? from : sites_[size_t(idx)].pos;
  float km = glm::length(vec2(to.x - from.x, to.z - from.z)) / 1000.f * 1.3f;
  double travel = (25.0 + km / 45.0 * 60.0) * officeTime();
  j.arrive = nextWork(clock_.minutes) + travel;
  for (auto& id : j.cargo)
    for (size_t i = 0; i < floorItems_.size(); i++)
      if (floorItems_[i].first == id) {
        floorItems_.erase(floorItems_.begin() + long(i));
        break;
      }
  float hrs = 0, speed = 0;
  for (auto& s : j.steps) hrs += s.hours;
  for (int c : crew) speed += 0.8f + 0.2f * float(staff_[size_t(c)].level);
  speed *= crew.size() > 1 ? 0.8f : 1.f;
  std::string who;
  for (int c : crew) who += (who.empty() ? "" : ", ") + staff_[size_t(c)].name;
  char b[96];
  std::snprintf(b, sizeof(b), "%.0f", std::ceil(hrs / std::max(speed, 0.5f)));
  mail("Kadry – zlecenie", "Monterzy jadą: " + siteName(site),
       "Na stację " + siteName(site) + " jadą: " + who + ". Do zrobienia: " + std::to_string(j.steps.size() - (jobWire_ ? 1 : 0)) +
           " urządz. do montażu" + (jobWire_ ? " i kable" : "") + (j.cargo.empty() ? "" : " (część sprzętu zabierają z bazy)") +
           ". Na miejscu od " + dateOfS(j.arrive) + ", praca zajmie ok. " + b + " godz. roboczych (dni robocze 7–17).");
  jobs_.push_back(j);
  for (auto& s : jobs_.back().steps) jobSector_.erase(s.dev);
  audio::play("ui_click", 0.6f);
  return true;
}

// ------------------------------------------------------------------ praca na stacji

bool Game::staffCable(const std::string& a, const std::string& b) {
  vec3 pa, pb;
  if (portBusy(a) || portBusy(b) || !portWorld(a, pa) || !portWorld(b, pb)) return false;
  int aa = portArea(a), ab = portArea(b);
  std::string ta = portType(a), tb = portType(b);
  bool towerEnd = aa == 3 || ab == 3;
  if (!towerEnd) return crewCable(a, b);   // w szafie: patchcordy i −48 V, 230 V z licznika
  Rope r;
  r.a = {2, a};
  r.b = {2, b};
  if (ta == "rf" && tb == "rf") {
    // jumper 1/2" RRU ↔ antena (oba końce na maszcie)
    r.type = 5;
    r.color = 4;
    r.seg = 0.1f;
    r.p = {pa + portDir(a) * 0.03f, pb + portDir(b) * 0.03f};
    r.prev = r.p;
    r.maxNodes = 2;
    fitRope(r);
    ropes_.push_back(r);
    return true;
  }
  // światłowód CPRI albo kabel −48 V z szafy do RRU: z bębna, potem ułożony na drabince kablowej (layCables)
  r.type = (ta == "sfp" || tb == "sfp") ? 4 : 6;
  r.longCable = true;
  r.seg = 0.3f;
  r.color = 4;
  int n = std::max(4, int(glm::length(pb - pa) * 1.25f / r.seg) + 3);
  r.maxNodes = n;
  for (int k = 0; k < n; k++) {
    vec3 q = glm::mix(pa, pb, k / float(n - 1));
    r.p.push_back(q);
    r.prev.push_back(q);
  }
  ropes_.push_back(r);
  return true;
}

bool Game::staffStep(StaffJob& j, const JobStep& st) {
  const auto& S = map_.base.station;
  if (st.kind >= 7) {
    ftthStep(j, st);
    return true;
  }
  if (st.kind >= 4) {
    fiberStep(j, st);
    return true;
  }
  if (st.kind == 3) {
    j.cables += staffWire(j);
    return true;
  }
  const DeviceDef* dd = deviceDef(st.dev);
  if (!dd) return false;
  for (auto& d : slotDevice_)
    if (d == st.dev) return false;   // już wisi (gracz zamontował sam)
  bool onYard = false, inCargo = false;
  for (auto& [id, p] : floorItems_) onYard |= id == st.dev;
  for (auto& id : j.cargo) inCargo |= id == st.dev;
  if ((!onYard && !inCargo) || st.dev == carrying_ || st.dev == hoistItem_) {
    j.notes += " " + dd->name + " – nie było go już na placu.";
    return false;
  }
  const std::string& cat = dd->category;
  int slot = -1;
  if (const CatalogItem* ns = catalogFind(dd->model); ns && cat == "rru" && st.sector >= 0)
    if (const int at = swapSlot(activeStation_, st.sector, *ns); at >= 0) {
      // wymiana: stare radio na plac, nowe na to samo miejsce, kable od razu przepięte
      const std::string old = slotDevice_[size_t(at)];
      const DeviceDef* od = deviceDef(old);
      const std::string oldName = od ? od->name : old;
      auto of = [&](const RopeEnd& e) { return e.att == 2 && e.port.rfind(old + ".", 0) == 0; };
      ropes_.erase(std::remove_if(ropes_.begin(), ropes_.end(), [&](const Rope& r) { return of(r.a) || of(r.b); }), ropes_.end());
      floorItems_.erase(std::remove_if(floorItems_.begin(), floorItems_.end(), [&](const auto& f) { return f.first == st.dev; }), floorItems_.end());
      j.cargo.erase(std::remove(j.cargo.begin(), j.cargo.end(), st.dev), j.cargo.end());
      slotDevice_[size_t(at)] = st.dev;
      vec3 p = (activeStation_ >= 0 ? sites_[size_t(activeStation_)].pos : map_.base.garage) + vec3(2.f + 0.8f * float(j.mounted % 4), 0, 2.f);
      p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
      floorItems_.push_back({old, p});
      j.mounted++;
      const std::string keep = j.notes;
      j.cables += staffWire(j);
      j.notes = keep;   // uwagi o kablach da końcowy krok
      const std::string n = " Zdjęte radia (" + oldName + ") leżą na placu – oddasz je w Hurtowni, zakładka Zwroty.";
      if (j.notes.find(n) == std::string::npos) j.notes += n;
      if (std::getenv("STAFF_TEST")) LOG("staff: wymiana %s (%s) -> %s (%s) w %s", old.c_str(), oldName.c_str(), st.dev.c_str(), dd->model.c_str(), S.slots[size_t(at)].id.c_str());
      return true;
    }
  if (st.kind == 0) {
    for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++)
      if (!S.slots[i].tower && !S.slots[i].garage && S.slots[i].accepts == cat && slotDevice_[i].empty()) {
        slot = int(i);
        break;
      }
  } else {
    const CatalogItem* spec = catalogFind(dd->model);
    float f = spec && cat == "rru" ? bandFreq(spec->band) : 0.f;
    int bestScore = -100000;
    for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++) {
      const auto& sl = S.slots[i];
      if (!sl.tower || sl.accepts != cat || !slotDevice_[i].empty() || sl.sector < 0) continue;
      bool second = endsWith(sl.id, "_ant2") || endsWith(sl.id, "_rru3") || endsWith(sl.id, "_rru4");
      int score = -sl.sector - (second ? 50 : 0);
      if (st.sector >= 0) score += sl.sector == st.sector ? 100000 : -1000;
      if (cat == "antenna") {
        bool hasAnt = false;
        for (size_t k = 0; k < S.slots.size() && k < slotDevice_.size(); k++)
          hasAnt |= S.slots[k].tower && S.slots[k].sector == sl.sector && S.slots[k].accepts == "antenna" && !slotDevice_[k].empty();
        if (!hasAnt) score += 500;   // najpierw sektory bez anteny
      } else {
        // RRU: sektor z anteną, która ma jeszcze wolną parę wejść na pasmo tego radia; potem najmniej radiów
        int rr = 0, cap = 0, used = 0;
        bool ant = false;
        auto rangeOf = [&](const CatalogItem* as, float fq) {
          return !as ? 0 : (as->lbLo > 0 && fq >= as->lbLo && fq <= as->lbHi) ? 1 : (as->hbLo > 0 && fq >= as->hbLo && fq <= as->hbHi) ? 2 : 0;
        };
        std::vector<const CatalogItem*> antsHere;
        for (size_t k = 0; k < S.slots.size() && k < slotDevice_.size(); k++) {
          const auto& o = S.slots[k];
          if (!o.tower || o.sector != sl.sector || slotDevice_[k].empty() || o.accepts != "antenna") continue;
          ant = true;
          const DeviceDef* ad = deviceDef(slotDevice_[k]);
          const CatalogItem* as = ad ? catalogFind(ad->model) : nullptr;
          antsHere.push_back(as);
          int rg = rangeOf(as, f);
          if (ad && rg)
            for (auto& pp : ad->ports) cap += pp.first.rfind(rg == 1 ? "lb" : "hb", 0) == 0;
        }
        cap /= 2;
        for (size_t k = 0; k < S.slots.size() && k < slotDevice_.size(); k++) {
          const auto& o = S.slots[k];
          if (!o.tower || o.sector != sl.sector || slotDevice_[k].empty() || o.accepts != "rru") continue;
          rr++;
          const DeviceDef* od = deviceDef(slotDevice_[k]);
          const CatalogItem* os = od ? catalogFind(od->model) : nullptr;
          float fo = bandFreq(os ? os->band : 900);
          for (auto* as : antsHere)   // radio z tego samego zakresu (niskie / wysokie pasmo) zajmuje parę wejść
            if (rangeOf(as, fo) && rangeOf(as, fo) == rangeOf(as, f)) {
              used++;
              break;
            }
        }
        score += (cap > used ? 600 : 0) + (ant ? 200 : 0) - rr * 120;
      }
      if (score > bestScore) {
        bestScore = score;
        slot = int(i);
      }
    }
    if (slot >= 0 && st.sector >= 0 && S.slots[size_t(slot)].sector != st.sector)
      j.notes += std::string(" Sektor ") + SECT[std::clamp(st.sector, 0, 8)] + " był pełny – " + dd->name + " zawisło w sektorze " +
                 SECT[std::clamp(S.slots[size_t(slot)].sector, 0, 8)] + ".";
  }
  if (slot < 0) {
    j.notes += " Brak wolnego miejsca na: " + dd->name + " (zostało na placu).";
    if (inCargo) {   // sprzęt z bazy zostaje na placu stacji
      j.cargo.erase(std::find(j.cargo.begin(), j.cargo.end(), st.dev));
      vec3 c = activeStation_ >= 0 ? sites_[size_t(activeStation_)].pos : map_.base.garage;
      vec3 p = c + vec3(2.f + 0.8f * float(j.mounted % 4), 0, 2.f);
      p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
      floorItems_.push_back({st.dev, p});
    }
    return false;
  }
  for (size_t i = 0; i < floorItems_.size(); i++)
    if (floorItems_[i].first == st.dev) {
      floorItems_.erase(floorItems_.begin() + long(i));
      break;
    }
  if (inCargo) j.cargo.erase(std::find(j.cargo.begin(), j.cargo.end(), st.dev));
  slotDevice_[size_t(slot)] = st.dev;
  if (std::getenv("STAFF_TEST")) LOG("staff: %s (%s) -> %s", st.dev.c_str(), dd->model.c_str(), S.slots[size_t(slot)].id.c_str());
  if (size_t(slot) < slotTilt_.size() && cat == "antenna") slotTilt_[size_t(slot)] = 4.f;
  j.mounted++;
  return true;
}

int Game::staffWire(StaffJob& j) {
  const auto& S = map_.base.station;
  bool remote = activeStation_ >= 0;
  std::map<std::string, std::string> role;
  std::vector<std::string> bbus, psus;   // główne + z miejsc rozszerzeń
  for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++) {
    const auto& sl = S.slots[i];
    if (sl.tower || sl.garage || slotDevice_[i].empty()) continue;
    if (sl.accepts == "bbu") bbus.push_back(slotDevice_[i]);
    if (sl.accepts == "psu") psus.push_back(slotDevice_[i]);
    if (!role.count(sl.accepts)) role[sl.accepts] = slotDevice_[i];
  }
  int n = 0;
  auto has = [&](const char* k) { return role.count(k) > 0; };
  if (remote) {
    if (has("tx")) n += staffCable("ddf.out1", role["tx"] + ".line");
    if (has("psu") && has("battery")) n += staffCable(role["psu"] + ".bat", role["battery"] + ".dc");
  }
  if (remote || bbus.size() > 1) {
    // każda BBU: E1 z modułu transmisji (wyjścia E1 1–3), zasilanie z „swojego” prostownika (albo z pierwszego)
    for (size_t b = 0; b < bbus.size(); b++) {
      if (has("tx") && b < 3) n += staffCable(role["tx"] + (b == 0 ? ".e1" : b == 1 ? ".e2" : ".e3"), bbus[b] + ".e1");
      if (!psus.empty() && !portBusy(bbus[b] + ".pwr")) {
        const std::string& p = psus[std::min(b, psus.size() - 1)];
        n += staffCable(p + (portBusy(p + ".dc1") ? ".dc2" : ".dc1"), bbus[b] + ".pwr");
      }
    }
  }
  for (size_t p = 0; p < psus.size(); p++) {   // 230 V: licznik (gniazda 1–3) / rozdzielnica w garażu (dodatkowe prostowniki)
    if (!remote && p == 0) continue;
    std::string src = std::string(remote ? "meter.ac" : "panel.ac") + (p == 0 ? "" : std::to_string(p + 1));
    n += staffCable(src, psus[p] + ".ac");
  }
  if (bbus.empty() && !remote) bbus.push_back("bbu");
  if (psus.empty() && !remote) psus.push_back("psu");
  bool noBbu = false, noPsu = false, fullBbu = false, fullPsu = false;
  for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++) {
    const auto& sl = S.slots[i];
    if (!sl.tower || sl.accepts != "rru" || slotDevice_[i].empty()) continue;
    const std::string rid = slotDevice_[i];
    const DeviceDef* rd = deviceDef(rid);
    const CatalogItem* rs = rd ? catalogFind(rd->model) : nullptr;
    vec3 tmp;
    if (!portBusy(rid + ".cpri")) {
      if (bbus.empty()) noBbu = true;
      bool done = false;
      for (auto& B : bbus)
        for (int k = 0; k < 12 && !done; k++) {
          std::string p = B + ".cpri" + std::to_string(k);
          if (portWorld(p, tmp) && !portBusy(p)) {
            n += staffCable(rid + ".cpri", p);
            done = true;
          }
        }
      if (!done && !bbus.empty()) fullBbu = true;
    }
    if (!portBusy(rid + ".dc")) {
      if (psus.empty()) noPsu = true;
      bool done = false;
      for (auto& P : psus)
        for (int k = 1; k <= 12 && !done; k++) {
          std::string p = P + ".rru" + std::to_string(k);
          if (portWorld(p, tmp) && !portBusy(p)) {
            n += staffCable(rid + ".dc", p);
            done = true;
          }
        }
      if (!done && !psus.empty()) fullPsu = true;
    }
    // jumpery RF: tyle torów, ile ma radio (2T2R / 4T4R / 8T8R); antena aktywna (AAU) nie ma jumperów
    if (rs && rs->aau) continue;
    std::vector<std::string> rfp;
    if (rd)
      for (size_t q = 0; q < rd->ports.size(); q++)
        if (q < rd->portType.size() && rd->portType[q] == "rf") rfp.push_back(rid + "." + rd->ports[q].first);
    if (rfp.size() > size_t(rs ? std::max(rs->mimo, 2) : 2)) rfp.resize(size_t(rs ? std::max(rs->mimo, 2) : 2));
    std::vector<std::string> todo;
    for (auto& pr : rfp)
      if (!portBusy(pr)) todo.push_back(pr);
    if (todo.empty()) continue;
    // antena w tym samym sektorze z wejściami na pasmo radia: najpierw ta na tym samym maszcie, potem z największą liczbą wolnych wejść
    float f = bandFreq(rs ? rs->band : 900);
    bool second = endsWith(sl.id, "_rru3") || endsWith(sl.id, "_rru4");
    struct Cand { int pri; size_t freeN; std::string aid; std::vector<std::string> freePorts; };
    std::vector<Cand> cands;
    for (size_t k = 0; k < S.slots.size() && k < slotDevice_.size(); k++) {
      const auto& o = S.slots[k];
      if (!o.tower || o.accepts != "antenna" || o.sector != sl.sector || slotDevice_[k].empty()) continue;
      const DeviceDef* ad = deviceDef(slotDevice_[k]);
      const CatalogItem* as = ad ? catalogFind(ad->model) : nullptr;
      if (!ad || !as) continue;
      std::string pre = (as->lbLo > 0 && f >= as->lbLo && f <= as->lbHi) ? "lb" : (as->hbLo > 0 && f >= as->hbLo && f <= as->hbHi) ? "hb" : "";
      if (pre.empty()) continue;
      Cand c{endsWith(o.id, "_ant2") == second ? 0 : 1, 0, slotDevice_[k], {}};
      for (auto& pp : ad->ports)
        if (pp.first.rfind(pre, 0) == 0 && !portBusy(c.aid + "." + pp.first)) c.freePorts.push_back(c.aid + "." + pp.first);
      c.freeN = c.freePorts.size();
      if (c.freeN > 0) cands.push_back(c);
    }
    std::stable_sort(cands.begin(), cands.end(), [&](const Cand& x, const Cand& y) {
      bool fx = x.freeN >= todo.size(), fy = y.freeN >= todo.size();
      if (fx != fy) return fx;   // najpierw antena, która zmieści wszystkie tory
      return x.pri != y.pri ? x.pri < y.pri : x.freeN > y.freeN;
    });
    if (cands.empty()) {
      if (rs)
        j.notes += std::string(" Sektor ") + SECT[std::clamp(sl.sector, 0, 8)] + ": brak anteny z wolnym wejściem na " + bandName(rs->band) + " dla " +
                   rd->name + " – jumperów nie podłączyliśmy.";
      continue;
    }
    const Cand& c = cands.front();
    size_t q = 0;
    for (auto& pr : todo)
      if (q < c.freePorts.size()) n += staffCable(pr, c.freePorts[q++]);
    if (q < todo.size() && rs)
      j.notes += std::string(" Sektor ") + SECT[std::clamp(sl.sector, 0, 8)] + ": " + rd->name + " ma " + std::to_string(rfp.size()) +
                 " torów, a antena tylko " + std::to_string(q + rfp.size() - todo.size()) + " wolnych wejść na to pasmo – działa jako " +
                 std::to_string(q + rfp.size() - todo.size()) + "T" + std::to_string(q + rfp.size() - todo.size()) + "R.";
  }
  if (noBbu) j.notes += " W szafie nie ma BBU – światłowodów CPRI nie było do czego podłączyć.";
  if (noPsu) j.notes += " W szafie nie ma prostownika – kabli −48 V do RRU nie było do czego podłączyć.";
  if (fullBbu) j.notes += " Zabrakło portów CPRI – dołóż kolejną BBU w szafie (miejsce rozszerzeń).";
  if (fullPsu) j.notes += " Zabrakło wyjść −48 V – dołóż kolejny prostownik w szafie (miejsce rozszerzeń).";
  for (int k = 0; k < 240; k++) updateRopes(1.f / 60.f);
  layCables(true);
  return n;
}

void Game::updateStaff() {
  double now = clock_.minutes;
  if (staffClock_ < 0 || now < staffClock_) staffClock_ = now;
  double dm = std::min(now - staffClock_, 24.0 * 60.0);
  staffClock_ = now;
  refreshCandidates();
  staffVan_.active = false;
  for (size_t ji = 0; ji < jobs_.size(); ji++) {
    StaffJob& j = jobs_[ji];
    int idx = j.site == "base" ? -1 : siteIndex(j.site);
    FtthNet* net = ftthNet(j.site);   // prace przy sieci do domów – nie na stacji
    const bool firm = bizFind(j.site) != nullptr;   // radiolinia dla firmy
    if (idx >= int(sites_.size()) || (idx >= 0 && !sites_[size_t(idx)].station) || (idx < 0 && j.site != "base" && !net && !firm)) {
      jobs_.erase(jobs_.begin() + long(ji));
      break;
    }
    if (j.state == 0) {
      if (now < j.arrive) continue;
      j.state = 1;
      toast("Monterzy dojechali: " + siteName(j.site));
    }
    float speed = 0;
    for (int c : j.crew)
      if (c >= 0 && c < int(staff_.size())) speed += 0.8f + 0.2f * float(staff_[size_t(c)].level);
    speed *= j.crew.size() > 1 ? 0.8f : 1.f;
    speed /= officeTime();   // lepsze zaplecze = krótsza robota
    if (workTime(now)) j.work += float(dm / 60.0) * speed;
    if (idx >= 0 && j.step < j.steps.size() && j.steps[j.step].kind == 4) sites_[size_t(idx)].fibNew.done = std::min(j.work, j.steps[j.step].hours);
    if (net && j.step < j.steps.size() && j.steps[j.step].kind == 7) net->done = std::min(j.work, net->hours), ftthSync(*net);
    // krok gotowy: wykonujemy go na stacji (przełączamy ją na chwilę, gdy gracz nic nie trzyma i nie wspina się)
    bool can = holdRope_ < 0 && !climbing_ && hoistT_ == hoistTarget_ && panel_ != Interact::Rack;
    while (can && j.step < j.steps.size() && j.work >= j.steps[j.step].hours) {
      if (firm) {
        j.work -= j.steps[j.step].hours;
        bizStep(j.site, j.steps[j.step].kind);
        j.step++;
        continue;
      }
      if (net) {
        j.work -= j.steps[j.step].hours;
        ftthStep(j, j.steps[j.step]);
        j.step++;
        continue;
      }
      int prev = activeStation_;
      if (prev != idx) activateStation(idx, true);
      j.work -= j.steps[j.step].hours;
      staffStep(j, j.steps[j.step]);
      j.step++;
      coverageKey_ = -1;
      if (prev != idx) activateStation(prev, true);
    }
    if (j.step >= j.steps.size()) {
      // koniec: raport i powrót do bazy
      if (firm) {   // raport przyszedł razem z podziękowaniem firmy
        jobs_.erase(jobs_.begin() + long(ji));
        break;
      }
      if (net) {
        const StaffJob q = j;
        jobs_.erase(jobs_.begin() + long(ji));
        ftthDone(q);
        break;
      }
      if (!j.steps.empty() && j.steps.back().kind >= 4) {
        mail("Monterzy – raport", "Światłowód gotowy: " + siteName(j.site), "Skończyliśmy." + j.notes);
        toast("Światłowód działa: " + siteName(j.site));
        jobs_.erase(jobs_.begin() + long(ji));
        break;
      }
      NetState ns = stationNet(idx);
      std::string body = "Prace na stacji " + siteName(j.site) + " zakończone. Zamontowaliśmy " + std::to_string(j.mounted) + " urządz.";
      if (j.cables > 0) body += ", podłączyliśmy " + std::to_string(j.cables) + " kabli (CPRI, −48 V, jumpery, szafa) i ułożyliśmy je na drabince kablowej";
      body += ".";
      body += j.notes;
      char b[120];
      std::snprintf(b, sizeof(b), " Stacja nadaje w %d z %d sektorów.", ns.onAir, std::max(ns.nSect, 1));
      body += b;
      if (ns.onAir > 0) body += " Pamiętaj o zgłoszeniu nowych warstw w SI2PEM – bez pozytywnego pomiaru nie wolno nadawać.";
      for (auto& id : j.cargo) {   // niezamontowany sprzęt z bazy zostaje na placu stacji
        vec3 c = idx >= 0 ? sites_[size_t(idx)].pos : map_.base.garage;
        vec3 p = c + vec3(2.5f, 0, 2.5f);
        p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
        floorItems_.push_back({id, p});
      }
      mail("Monterzy – raport", "Zrobione: " + siteName(j.site), body);
      toast("Monterzy skończyli: " + siteName(j.site));
      jobs_.erase(jobs_.begin() + long(ji));
      break;
    }
  }
  // auto monterów stoi przy stacji, na której akurat pracują (w godzinach pracy)
  if (!workTime(now)) return;
  for (auto& j : jobs_) {
    if (j.state != 1) continue;
    vec3 p;
    float yaw;
    const BizLink* bz = bizFind(j.site);
    const std::string at = bz && j.step < j.steps.size() && j.steps[j.step].kind == 9 ? bz->from : j.site;   // łącze dla firmy: najpierw wieża, potem firma
    if (bz && at == j.site) {
      if (!bizVan(*bz, p, yaw)) continue;
    } else if (!bz && j.step < j.steps.size() && (j.steps[j.step].kind == 4 || j.steps[j.step].kind >= 7)) {   // światłowód: auto jedzie za ekipą wzdłuż trasy
      if (!fiberVan(j, p, yaw)) continue;
    } else if (at == "base") {
      BaseRoute route = baseRoute();
      if (route.roadside.size() < 2) continue;
      vec3 d = glm::normalize(route.roadside.back() - route.roadside[route.roadside.size() - 2]);
      p = route.roadside.back() - d * 7.5f;   // za autem ekipy TelMont, jeśli też tu stoi
      yaw = std::atan2(d.x, d.z);
    } else if (const Site* t = findSite(at)) {
      float h = std::max(fenceSize(t->tower) * 0.5f, 3.f);
      float c = std::cos(t->rot), sn = std::sin(t->rot);
      vec3 l(-4.5f, 0, h + 3.5f);   // przed ogrodzeniem, po drugiej stronie bramy niż ekipa TelMont
      if (t->tower == "tower_roof6") l = vec3(6.f, 0, -11.f);
      p = t->pos + vec3(l.x * c + l.z * sn, 0, -l.x * sn + l.z * c);
      yaw = t->rot + 1.5708f;
    } else {
      continue;
    }
    p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
    if (!staffVan_.staff || glm::length(vec2(staffVan_.pos.x - p.x, staffVan_.pos.z - p.z)) > 0.5f) {
      staffVan_ = Vehicle{};
      staffVan_.staff = true;
      staffVan_.pos = p;
      staffVan_.yaw = yaw;
      staffVan_.slide = staffVan_.tSlide = 1;   // otwarte boczne drzwi
      updateVehicleMatrix(staffVan_);
    }
    staffVan_.active = true;
    break;
  }
}

void Game::staffModels(std::vector<std::pair<std::string, mat4>>& out) const {
  if (!workTime(clock_.minutes)) return;
  auto put = [&](const char* proto, vec3 p, vec3 look) {
    vec3 d = look - p;
    float yaw = std::atan2(d.x, d.z);
    out.push_back({proto, glm::rotate(glm::translate(mat4(1), p), yaw, vec3(0, 1, 0))});
  };
  for (auto& j : jobs_) {
    if (j.state != 1 || j.step >= j.steps.size()) continue;
    int idx = j.site == "base" ? -1 : siteIndex(j.site);
    if (idx >= int(sites_.size())) continue;
    if (j.steps[j.step].kind == 4 || j.steps[j.step].kind >= 7) continue;   // rysuje fiberModels
    const StationData& S = idx == activeStation_ ? map_.base.station : idx < 0 ? baseStore_.st : sites_[size_t(idx)].store.st;
    if (!S.valid) continue;
    const JobStep& st = j.steps[j.step];
    vec3 fr = S.cabFront - S.cabPos;
    fr.y = 0;
    fr = glm::length(fr) > 1e-3f ? glm::normalize(fr) : vec3(0, 0, 1);
    vec3 atCab = S.cabFront + fr * 0.35f;
    atCab.y = wq_.groundHeight(atCab.x, atCab.z, S.cabFront.y + 0.5f);
    vec3 c(0);
    for (int i = 0; i < S.platformN; i++) c += S.platform[i] / float(std::max(S.platformN, 1));
    int n = int(j.crew.size());
    if (st.kind == 0 || st.kind >= 5 || (st.kind == 3 && n < 2)) {
      put("worker", atCab, S.cabPos);
    } else {
      // na pomoście przy maszcie sektora, drugi przy wciągarce / na dole przy szafie
      vec3 target = c;
      for (auto& sl : S.slots)
        if (sl.tower && (st.sector < 0 || sl.sector == st.sector) && sl.accepts == (st.kind == 2 ? "rru" : "antenna")) {
          target = sl.origin;
          break;
        }
      vec3 top = c + (vec3(target.x, c.y, target.z) - c) * 0.55f;
      top.y = S.platformH;
      put("worker", top, vec3(target.x, S.platformH + 1.f, target.z));
      if (st.kind == 3) put("worker", atCab, S.cabPos);
      else {
        vec3 lb = S.ladderBottom;
        vec3 o = vec3(lb.x - c.x, 0, lb.z - c.z);
        o = glm::length(o) > 1e-3f ? glm::normalize(o) : vec3(1, 0, 0);
        vec3 w = lb + o * 1.4f + vec3(o.z, 0, -o.x) * 0.6f;
        w.y = wq_.groundHeight(w.x, w.z, lb.y + 1.f);
        put("worker", w, vec3(c.x, w.y + 6.f, c.z));
      }
    }
    if (n >= 3) {
      vec3 v = atCab + fr * 2.2f + vec3(fr.z, 0, -fr.x) * 1.2f;
      v.y = wq_.groundHeight(v.x, v.z, v.y + 1.f);
      put("worker", v, atCab);
    }
  }
}

// ------------------------------------------------------------------ zakupy monterów: warstwy w sektorach

namespace {
std::string layerKey(const std::string& tech, int band) { return tech + ":" + std::to_string(band); }
std::string layerLabel(const std::string& tech, int band) { return band == 2595 ? tech + " 2600 TDD" : band == 2600 ? tech + " 2600 FDD" : tech + " " + std::to_string(band); }
int portPairs(const MapData& m, const CatalogItem* c, const char* pre) {
  if (!c) return 0;
  auto it = m.base.station.models.find(c->proto);
  if (it == m.base.station.models.end()) return pre[0] == 'l' ? (c->lbLo > 0) : (c->hbLo > 0);
  int n = 0;
  for (auto& p : it->second.ports) n += p.first.rfind(pre, 0) == 0;
  return n;   // liczba wejść (portów) w danym paśmie
}
int rangeOf(const CatalogItem* a, float f) {   // 1 = wejście niskiego pasma, 2 = wysokiego, 0 = nie pasuje
  if (!a) return 0;
  if (a->lbLo > 0 && f >= a->lbLo && f <= a->lbHi) return 1;
  if (a->hbLo > 0 && f >= a->hbLo && f <= a->hbHi) return 2;
  return 0;
}
}  // namespace

std::string Game::itemLayers(const CatalogItem& c) { return layerKey(c.tech2.empty() ? c.tech : c.tech + "+" + c.tech2, c.band); }
std::string Game::itemBands(const CatalogItem& c) {
  return bandName(layerCode(c.tech, c.band)) + (c.tech2.empty() ? "" : " + " + bandName(layerCode(c.tech2, c.band)));
}

int Game::swapSlot(int idx, int sector, const CatalogItem& c) const {
  if (c.tech2.empty()) return -1;
  const StationData& S = idx == activeStation_ ? map_.base.station : idx < 0 ? baseStore_.st : sites_[size_t(idx)].store.st;
  const auto& dev = idx == activeStation_ ? slotDevice_ : idx < 0 ? baseStore_.slotDevice : sites_[size_t(idx)].store.slotDevice;
  for (size_t i = 0; i < S.slots.size() && i < dev.size(); i++) {
    const auto& sl = S.slots[i];
    if (!sl.tower || sl.sector != sector || sl.accepts != "rru" || dev[i].empty()) continue;
    const DeviceDef* d = deviceDef(dev[i]);
    const CatalogItem* o = d ? catalogFind(d->model) : nullptr;
    if (o && o->band == c.band && o->tech == c.tech && o->tech2.empty()) return int(i);
  }
  return -1;
}

std::vector<Game::LayerOpt> Game::layerOptions() const {
  std::vector<LayerOpt> out;
  for (auto& c : catalog()) {
    if (c.category != "rru" || !itemAvailable(c)) continue;
    std::string key = itemLayers(c);
    int price = itemPrice(c);
    auto it = std::find_if(out.begin(), out.end(), [&](const LayerOpt& o) { return o.key == key; });
    if (it == out.end()) {
      LayerOpt o;
      o.key = key;
      o.label = layerLabel(c.tech2.empty() ? c.tech : c.tech + "+" + c.tech2, c.band);
      o.model = c.model;
      o.tech = c.tech2.empty() ? c.tech : c.tech2;
      o.band = c.band;
      o.licence = c.tech == "UMTS" && c.band == 900 ? 9021 : c.band;
      o.price = price;
      out.push_back(o);
    } else if (price < it->price) {   // najtańsze radio na tę warstwę
      it->model = c.model;
      it->price = price;
    }
  }
  std::sort(out.begin(), out.end(), [](const LayerOpt& a, const LayerOpt& b) {
    int ta = a.tech == "GSM" ? 0 : a.tech == "UMTS" ? 1 : 2, tb = b.tech == "GSM" ? 0 : b.tech == "UMTS" ? 1 : 2;
    return ta != tb ? ta < tb : a.band < b.band;
  });
  return out;
}

bool Game::sectorHasLayer(int idx, int sector, const std::string& key) const {
  std::set<std::string> have;
  const StationData& S = idx == activeStation_ ? map_.base.station : idx < 0 ? baseStore_.st : sites_[size_t(idx)].store.st;
  const auto& dev = idx == activeStation_ ? slotDevice_ : idx < 0 ? baseStore_.slotDevice : sites_[size_t(idx)].store.slotDevice;
  for (size_t i = 0; i < S.slots.size() && i < dev.size(); i++) {
    const auto& sl = S.slots[i];
    if (!sl.tower || sl.sector != sector || sl.accepts != "rru" || dev[i].empty()) continue;
    const DeviceDef* d = deviceDef(dev[i]);
    const CatalogItem* c = d ? catalogFind(d->model) : nullptr;
    if (!c) continue;
    have.insert(layerKey(c->tech, c->band));
    if (!c->tech2.empty()) have.insert(layerKey(c->tech2, c->band));
  }
  if (const size_t p = key.find('+'); p != std::string::npos)   // radio wielosystemowe: obie technologie już są w sektorze
    return have.count(key.substr(0, p) + key.substr(key.find(':'))) && have.count(key.substr(p + 1));
  return have.count(key) > 0;
}

Game::BuyPlan Game::planPurchase(int idx) const {
  BuyPlan P;
  const StationData& S = idx == activeStation_ ? map_.base.station : idx < 0 ? baseStore_.st : sites_[size_t(idx)].store.st;
  const auto& dev = idx == activeStation_ ? slotDevice_ : idx < 0 ? baseStore_.slotDevice : sites_[size_t(idx)].store.slotDevice;
  auto opts = layerOptions();
  int nsec = siteSectors(idx);
  int totalRru = 0;
  for (size_t i = 0; i < S.slots.size() && i < dev.size(); i++) totalRru += S.slots[i].tower && S.slots[i].accepts == "rru" && !dev[i].empty();
  // dostępne anteny (najtańsza pasująca do pasm, które ma obsłużyć)
  std::vector<const CatalogItem*> antModels;
  for (auto& c : catalog())
    if (c.category == "antenna" && itemAvailable(c)) antModels.push_back(&c);
  for (int k = 0; k < nsec; k++) {
    std::vector<LayerOpt> optsSel = opts;   // z wybranym modelem / marką radia
    for (auto& o : optsSel) {
      auto it = buyModel_.find(o.key);
      if (it == buyModel_.end() || it->second.empty()) continue;
      const CatalogItem* c = catalogFind(it->second);
      if (c && itemAvailable(*c) && itemLayers(*c) == o.key) {
        o.model = c->model;
        o.price = itemPrice(*c);
      }
    }
    std::vector<const LayerOpt*> want;
    for (auto& o : optsSel)
      if (buyLayers_.count({k, o.key}) && !sectorHasLayer(idx, k, o.key)) {
        if (!licences_.count(o.licence)) {
          P.notes.push_back(std::string("Sektor ") + SECT[k] + ": brak licencji na " + o.label + " – pominięte");
          continue;
        }
        want.push_back(&o);
      }
    for (size_t d = 0; d < want.size(); d++)   // radio GSM + LTE obejmuje też osobno zaznaczone GSM i LTE z tego pasma
      if (want[d]->key.find('+') != std::string::npos) {
        const LayerOpt* D = want[d];
        want.erase(std::remove_if(want.begin(), want.end(), [&](const LayerOpt* o) { return o != D && o->band == D->band && (o->tech == "GSM" || o->tech == "LTE"); }), want.end());
        break;
      }
    for (size_t w = 0; w < want.size();) {   // wymiana zwykłego radia na wielosystemowe: to samo miejsce, kable i wejścia anteny
      const CatalogItem* c = catalogFind(want[w]->model);
      const int at = c ? swapSlot(idx, k, *c) : -1;
      if (at < 0) {
        w++;
        continue;
      }
      const DeviceDef* od = deviceDef(dev[size_t(at)]);
      P.notes.push_back(std::string("Sektor ") + SECT[k] + ": zastąpi " + (od ? od->name : "stare radio"));
      P.buy.push_back({c->model, k});
      P.cost += want[w]->price;
      want.erase(want.begin() + long(w));
    }
    if (want.empty()) continue;
    // anteny w sektorze i ich wolne wejścia (niskie / wysokie pasmo) po odjęciu radiów, które już wiszą (2T2R = 2 wejścia, 4T4R = 4 …)
    struct Cap { const CatalogItem* c; int lb, hb; };
    std::vector<Cap> caps;
    int antFree = 0, rruFree = 0;
    std::vector<std::pair<float, int>> rruF;
    for (size_t i = 0; i < S.slots.size() && i < dev.size(); i++) {
      const auto& sl = S.slots[i];
      if (!sl.tower || sl.sector != k) continue;
      if (sl.accepts == "antenna") {
        if (dev[i].empty()) antFree++;
        else {
          const DeviceDef* d = deviceDef(dev[i]);
          const CatalogItem* c = d ? catalogFind(d->model) : nullptr;
          caps.push_back({c, portPairs(map_, c, "lb"), portPairs(map_, c, "hb")});
        }
      } else if (sl.accepts == "rru") {
        if (dev[i].empty()) rruFree++;
        else {
          const DeviceDef* d = deviceDef(dev[i]);
          const CatalogItem* c = d ? catalogFind(d->model) : nullptr;
          if (!(c && c->aau)) rruF.push_back({bandFreq(c ? c->band : 900), c ? std::max(c->mimo, 2) : 2});
        }
      }
    }
    auto take = [&](float f, int need) {
      for (auto& cp : caps) {
        int r = rangeOf(cp.c, f);
        if (r == 1 && cp.lb >= need) { cp.lb -= need; return true; }
        if (r == 2 && cp.hb >= need) { cp.hb -= need; return true; }
      }
      return false;
    };
    auto portsFor = [&](const CatalogItem* a, float f) { int r = rangeOf(a, f); return r == 1 ? portPairs(map_, a, "lb") : r == 2 ? portPairs(map_, a, "hb") : 0; };
    std::vector<std::pair<float, int>> unserved;   // radia, które już wiszą bez wolnych wejść anteny – nowa antena obsłuży je w pierwszej kolejności
    for (auto& rf : rruF)
      if (!take(rf.first, rf.second)) unserved.push_back(rf);
    for (size_t w = 0; w < want.size(); w++) {
      const LayerOpt& o = *want[w];
      float f = bandFreq(o.band);
      const CatalogItem* oc = catalogFind(o.model);
      int need = oc ? std::max(oc->mimo, 2) : 2;
      bool isAau = oc && oc->aau;   // antena aktywna: nie potrzebuje anteny ani jumperów
      const LayerOpt* duo = nullptr;   // podpowiedź: gdy brak miejsca, wystarczy wymienić radio GSM na GSM + LTE
      for (auto& q : optsSel)
        if (o.key == "LTE:900" && q.key == "GSM+LTE:900" && catalogFind(q.model) && swapSlot(idx, k, *catalogFind(q.model)) >= 0) duo = &q;
      const std::string tip = duo ? " – zaznacz " + duo->label + ", zastąpi obecne radio GSM" : "";
      if (rruFree <= 0) {
        P.notes.push_back(std::string("Sektor ") + SECT[k] + ": brak miejsca na kolejne RRU (" + o.label + ")" + tip);
        continue;
      }
      if (!isAau && !take(f, need)) {
        if (antFree <= 0) {
          P.notes.push_back(std::string("Sektor ") + SECT[k] + ": brak miejsca na antenę z wejściem na " + o.label + tip);
          continue;
        }
        // nowa antena: wybrany model (jeśli obsługuje to pasmo), inaczej ta, która obejmie najwięcej zaznaczonych pasm; przy remisie najtańsza
        const CatalogItem* best = nullptr;
        int bestCover = -1, bestPrice = 0;
        if (!buyAnt_.empty()) {
          const CatalogItem* pick = catalogFind(buyAnt_);
          if (pick && itemAvailable(*pick) && portsFor(pick, f) >= need) best = pick, bestCover = 1000, bestPrice = itemPrice(*pick);
          else if (pick) {
            std::string nm = pick->name + (rangeOf(pick, f) ? " ma za mało wejść na " + o.label + " " + std::to_string(need) + "T" + std::to_string(need) + "R"
                                                            : " nie obsługuje " + o.label) + " – dobrana inna antena";
            if (std::find(P.notes.begin(), P.notes.end(), nm) == P.notes.end()) P.notes.push_back(nm);
          }
        }
        for (auto* a : antModels) {
          if (bestCover == 1000) break;
          if (portsFor(a, f) < need) continue;   // antena musi mieć tyle wejść, ile torów ma radio
          int cover = 0;
          for (size_t q = w; q < want.size(); q++) cover += rangeOf(a, bandFreq(want[q]->band)) > 0;
          for (auto& uf : unserved) cover += rangeOf(a, uf.first) > 0;
          int pr = itemPrice(*a);
          if (cover > bestCover || (cover == bestCover && pr < bestPrice)) best = a, bestCover = cover, bestPrice = pr;
        }
        if (!best) {
          P.notes.push_back(std::string("Sektor ") + SECT[k] + ": w hurtowni nie ma anteny na " + o.label);
          continue;
        }
        caps.push_back({best, portPairs(map_, best, "lb"), portPairs(map_, best, "hb")});
        antFree--;
        P.buy.push_back({best->model, k});
        P.cost += bestPrice;
        for (size_t u = 0; u < unserved.size();)
          if (take(unserved[u].first, unserved[u].second)) unserved.erase(unserved.begin() + long(u));
          else u++;
        if (!take(f, need)) {   // wejście zajęło radio, które już wisiało – to pasmo potrzebuje kolejnej anteny
          if (antFree <= 0) {
            P.notes.push_back(std::string("Sektor ") + SECT[k] + ": brak miejsca na antenę z wejściem na " + o.label + tip);
            continue;
          }
          const CatalogItem* b2 = nullptr;
          int p2 = 0;
          if (const CatalogItem* pick = buyAnt_.empty() ? nullptr : catalogFind(buyAnt_); pick && itemAvailable(*pick) && portsFor(pick, f) >= need)
            b2 = pick, p2 = itemPrice(*pick);
          if (!b2)
            for (auto* a : antModels)
              if (portsFor(a, f) >= need && (!b2 || itemPrice(*a) < p2)) b2 = a, p2 = itemPrice(*a);
          if (!b2) {
            P.notes.push_back(std::string("Sektor ") + SECT[k] + ": w hurtowni nie ma anteny na " + o.label);
            continue;
          }
          caps.push_back({b2, portPairs(map_, b2, "lb"), portPairs(map_, b2, "hb")});
          antFree--;
          P.buy.push_back({b2->model, k});
          P.cost += p2;
          take(f, need);
        }
      }
      P.buy.push_back({o.model, k});
      P.cost += o.price;
      rruFree--;
      totalRru++;
    }
  }
  // szafa: brakujące urządzenia + tyle BBU (12 × CPRI) i prostowników (12 wyjść −48 V), ile trzeba na wszystkie RRU
  int haveB = 0, haveP = 0, extB = 0, extP = 0;
  for (size_t i = 0; i < S.slots.size() && i < dev.size(); i++) {
    const auto& sl = S.slots[i];
    if (sl.tower || sl.garage) continue;
    bool filled = !dev[i].empty(), ext = extSlot(sl.id);
    if (sl.accepts == "bbu") {
      haveB += filled;
      extB += !filled && ext;   // wolne miejsce rozszerzeń
    }
    if (sl.accepts == "psu") {
      haveP += filled;
      extP += !filled && ext;
    }
  }
  if (idx >= 0 && buyCab_)
    for (auto& m : cabinetMissing(sites_[size_t(idx)]))
      if (const CatalogItem* c = catalogFind(m)) {
        P.buy.push_back({m, -1});
        P.cost += itemPrice(*c);
        haveB += m == "tt_bbu";
        haveP += m == "tt_psu";
      }
  int needB = (totalRru + 11) / 12, needP = (totalRru + 11) / 12;
  for (auto [need, have, ext, model, what] : {std::tuple{needB, haveB, extB, "tt_bbu", "BBU (12 × CPRI)"}, std::tuple{needP, haveP, extP, "tt_psu", "prostownik (12 wyjść −48 V)"}}) {
    int add = std::max(0, need - have);
    if (add == 0) continue;
    int can = (idx >= 0 && buyCab_) ? std::min(add, ext) : 0;
    for (int q = 0; q < can; q++)
      if (const CatalogItem* c = catalogFind(model)) {
        P.buy.push_back({model, -1});
        P.cost += itemPrice(*c);
      }
    if (can < add) {
      std::string why = idx < 0 ? " – szafę w bazie wyposażasz sam" : !buyCab_ ? " – zaznacz dokupienie wyposażenia szafy" : " – w szafie nie ma już miejsca";
      if (have + can == 0) P.notes.push_back(std::string("W szafie nie ma: ") + what + why);
      else
        P.notes.push_back(std::string("Na ") + std::to_string(totalRru) + " RRU potrzeba " + std::to_string(need) + " × " + what + ", w szafie będzie " +
                          std::to_string(have + can) + why);
    }
  }
  return P;
}

bool Game::orderStaffBuy(int idx, std::string* why) {
  if (idx >= int(sites_.size()) || (idx >= 0 && !sites_[size_t(idx)].station)) {
    if (why) *why = "Ta stacja nie jest jeszcze gotowa";
    return false;
  }
  std::string site = idx < 0 ? "base" : sites_[size_t(idx)].id;
  for (auto& j : jobs_)
    if (j.site == site) {
      if (why) *why = "Monterzy już mają zlecenie na tej stacji";
      return false;
    }
  BuyPlan P = planPurchase(idx);
  if (P.buy.empty()) {
    if (why) *why = P.notes.empty() ? "Zaznacz pasma do powieszenia w sektorach" : P.notes.front();
    return false;
  }
  if (money_ < P.cost) {
    if (why) *why = "Za mało pieniędzy na sprzęt (" + zlS(P.cost) + ")";
    return false;
  }
  std::vector<int> crew;
  for (int i = 0; i < int(staff_.size()); i++)
    if (!workerBusy(i) && crew.size() < 4) crew.push_back(i);
  bool tower = false;
  for (auto& b : P.buy) tower |= b.second >= 0;
  if (crew.empty() || (tower && crew.size() < 2)) {
    if (why) *why = staff_.empty() ? "Nie masz monterów – zatrudnij ich w programie Kadry"
                                   : "Na wieżę potrzeba co najmniej dwóch wolnych monterów (BHP)";
    return false;
  }
  money_ -= P.cost;
  monthCost_ += float(P.cost);
  StaffJob j;
  j.site = site;
  j.crew = crew;
  std::string list;
  std::map<std::string, int> cnt;
  for (auto& [model, sector] : P.buy) {
    std::string id = createDevice(model);
    if (id.empty()) continue;
    const CatalogItem* c = catalogFind(model);
    JobStep st;
    st.dev = id;
    st.sector = sector;
    if (c && c->category == "antenna") st.kind = 1, st.hours = 3.0f;
    else if (c && c->category == "rru") st.kind = 2, st.hours = 2.5f;
    else st.kind = 0, st.hours = 1.5f;
    j.steps.push_back(st);
    j.cargo.push_back(id);
    if (c) cnt[c->name]++;
  }
  for (auto& [n, c] : cnt) list += (list.empty() ? "" : ", ") + (c > 1 ? std::to_string(c) + " × " : "") + n;
  std::stable_sort(j.steps.begin(), j.steps.end(), [](const JobStep& a, const JobStep& b) { return a.kind < b.kind; });
  JobStep w;
  w.kind = 3;
  int rr = 0;
  for (auto& s : j.steps) rr += s.kind == 2;
  w.hours = std::min(8.f, 1.0f + 0.9f * float(rr));
  j.steps.push_back(w);
  // sprzęt odbierają w hurtowni TeleSprzęt (następny dzień roboczy), potem jadą na stację
  vec3 from = map_.base.garage, to = idx < 0 ? from : sites_[size_t(idx)].pos;
  float km = glm::length(vec2(to.x - from.x, to.z - from.z)) / 1000.f * 1.3f;
  j.arrive = nextWork(nextWork(clock_.minutes) + 18 * 60) + (90.0 + km / 45.0 * 60.0) * officeTime();
  std::string notes;
  for (auto& n : P.notes) notes += " " + n + ".";
  mail("Kadry – zakupy monterów", "Monterzy kupują sprzęt: " + siteName(site),
       "Monterzy zamówili w hurtowni TeleSprzęt za " + zlS(P.cost) + ": " + list + ". Odbiorą sprzęt i przyjadą na stację " + siteName(site) +
           " " + dateOfS(j.arrive) + ". Zamontują go w wybranych sektorach i podłączą kable." + notes);
  jobs_.push_back(j);
  for (auto it = buyLayers_.begin(); it != buyLayers_.end();) it = buyLayers_.erase(it);
  audio::play("ui_click", 0.6f);
  return true;
}
