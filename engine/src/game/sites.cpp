// Stacje na wydzierżawionych działkach, radiolinie i pomiary PEM.
//  * wieża z katalogu: wykonawca buduje ją na działce (projekt, pozwolenie, fundament, montaż) – kilka tygodni,
//  * sprzęt na nowej stacji montuje ekipa (anteny, moduły radiowe, radiolinia) – kilka dni,
//  * transmisja: radiolinia do bazy (albo przez inną stację) – potrzebna widoczność (I strefa Fresnela), zasięg
//    i przepustowość (GSM ~0,13 Mbit/s na TRX, UMTS ~7 Mbit/s, LTE ~75 Mbit/s na nośną),
//  * PEM: każdą nową konfigurację nadawczą zgłasza się w SI2PEM; laboratorium przyjeżdża po 4–8 dniach i mierzy
//    gęstość mocy w miejscach dostępnych dla ludzi. Wynik negatywny = poprawki (obniżenie mocy, tilt) i ponowny
//    pomiar. Dopiero po pozytywnym wyniku warstwa może nadawać.
//    Limit: do 2019 r. 0,1 W/m² (rozporządzenie z 2003 r.), od 2020 r. f/200 W/m² (900 MHz: 4,5 W/m²; ≥2 GHz: 10 W/m²).

#include "core/audio.h"
#include "game/game.h"
#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <functional>

// ogrodzenie placu stacji (bok w metrach) dla danej wieży; 0 = bez ogrodzenia (dach)
float fenceSize(const std::string& tower) {
  if (tower == "tower_lattice80") return 18.f;
  if (tower == "tower_slim54") return 15.f;
  if (tower == "tower_slim45") return 14.f;
  if (tower == "tower_tube36") return 13.f;
  if (tower == "tower_beton42") return 10.f;
  if (tower == "tower_lattice62") return 16.f;
  if (tower == "tower_lattice40") return 12.f;
  if (tower == "tower_lattice30") return 11.f;
  if (tower == "tower_monopole30") return 9.f;
  return 0.f;
}
namespace {
const char* SN[3] = {"A", "B", "C"};
std::string dateOf(double minutes) {
  GameDate d = gameDate(minutes);
  char b[32];
  std::snprintf(b, sizeof(b), "%02d.%02d.%d", d.day, d.month, d.year);
  return b;
}
std::string zl(double v) {
  long x = long(std::llround(v));
  std::string s = std::to_string(std::labs(x)), o;
  int n = 0;
  for (int i = int(s.size()) - 1; i >= 0; i--) {
    o.insert(o.begin(), s[i]);
    if (++n % 3 == 0 && i > 0) o.insert(0, " ");
  }
  return (x < 0 ? "−" : "") + o + " zł";
}
float yearOf(double minutes) {
  GameDate d = gameDate(minutes);
  return d.year + d.yday / 365.f;
}
bool antFits(const CatalogItem* a, int band) {
  if (!a) return false;
  float f = bandFreq(band);
  return (a->lbLo > 0 && f >= a->lbLo && f <= a->lbHi) || (a->hbLo > 0 && f >= a->hbLo && f <= a->hbHi);
}
uint32_t hashS(const std::string& s, uint32_t h = 2166136261u) {
  for (char c : s) h = (h ^ uint8_t(c)) * 16777619u;
  return h;
}
const int PEM_FEE = 3500;   // laboratorium: pomiar + sprawozdanie
}  // namespace

// ------------------------------------------------------------------ wyszukiwanie

Game::Site* Game::findSite(const std::string& id) {
  for (auto& s : sites_)
    if (s.id == id) return &s;
  return nullptr;
}
const Game::Site* Game::findSite(const std::string& id) const {
  for (auto& s : sites_)
    if (s.id == id) return &s;
  return nullptr;
}
const Game::Plot* Game::findPlot(const std::string& id) const {
  for (auto& p : plots_)
    if (p.id == id) return &p;
  return nullptr;
}
bool Game::plotLeased(const std::string& id) const {
  for (auto& l : leasedPlots_)
    if (l.id == id) return true;
  return false;
}

std::string Game::siteName(const std::string& id) const {
  if (id == "base") return "Baza (wieża 36 m)";
  if (const BizLink* b = bizFind(id)) return b->firm + " – łącze radiowe";
  if (const FtthNet* n = ftthNet(id)) return "Światłowód do domów – " + ftthName(*n);
  if (const Site* s = findSite(id); s && s->rival >= 0 && s->rival < int(rivals_.size())) {
    const RivalTower& r = rivals_[size_t(s->rival)];
    return map_.towns[size_t(r.town)].name + ", wieża " + rivalOps()[size_t(r.op)].name + " (kolokacja)";
  }
  if (const Site* s = findSite(id)) {
    const Plot* p = findPlot(s->plotId);
    return p ? p->place : s->id;
  }
  return id;
}

bool Game::roofSpot(vec3 near, vec3& out, float& rot) const {
  // najbliższy blok mieszkalny: maszt stoi na jego dachu
  float best = 1e9f;
  for (auto& g : map_.groups) {
    if (g.proto != "block") continue;
    auto mi = map_.meshes.find(g.proto);
    if (mi == map_.meshes.end()) continue;
    for (int k = 0; k < g.count; k++) {
      const float* d = &map_.instances[size_t(g.offset + k) * map_.instStride];
      float dd = glm::length(vec2(d[0] - near.x, d[2] - near.z));
      if (dd < best) {
        best = dd;
        out = vec3(d[0], d[1] + mi->second.bmax.y * d[4], d[2]);
        rot = d[3];
      }
    }
  }
  return best < 600.f;
}

// ------------------------------------------------------------------ zamówienia

bool Game::orderTower(const std::string& model, const std::string& plotId, std::string* why) {
  const TowerDef* t = towerFind(model);
  const Plot* p = findPlot(plotId);
  auto fail = [&](const char* w) {
    if (why) *why = w;
    return false;
  };
  if (!t || !p) return fail("brak wieży lub działki");
  if (!plotLeased(plotId)) return fail("najpierw wydzierżaw działkę");
  for (auto& s : sites_)
    if (s.plotId == plotId) return fail("na tej działce już jest (lub powstaje) wieża");
  if (t->roof != (p->kind == "dach")) return fail(t->roof ? "maszt dachowy stawia się tylko na dachu" : "na dachu można postawić tylko maszt dachowy");
  if (money_ < t->price) return fail("za mało pieniędzy na koncie");
  money_ -= t->price;
  Site s;
  for (int n = 1;; n++)
    if (!findSite("site" + std::to_string(n))) {
      s.id = "site" + std::to_string(n);
      break;
    }
  s.plotId = plotId;
  s.tower = model;
  s.pos = p->pos;
  s.rot = p->kind == "dach" ? p->roofRot : float(hashS(plotId) % 360) * 0.01745f;
  if (p->kind != "dach") s.pos.y = yardTop(s.pos, s.rot, model);
  s.buildStart = clock_.minutes;
  // budowa: projekt i pozwolenie (część czasu), fundament, montaż dźwigiem; ±15% losowo
  float k = 0.9f + float(hashS(plotId + model) % 300) / 1000.f;
  s.buildEnd = clock_.minutes + double(t->buildDays) * k * 1440.0;
  sites_.push_back(s);
  mail("Budimex-Telekom Sp. z o.o.", "Zlecenie budowy: " + t->name,
       "Przyjęliśmy zlecenie budowy: " + t->name + " – " + p->place + ". Cena ryczałtowa " + zl(t->price) +
           " (projekt, pozwolenie na budowę, fundament, konstrukcja, uziemienie, oznakowanie). Planowany odbiór: " + dateOf(s.buildEnd) +
           ". Po odbiorze zlecisz montaż anten i radiolinii w programie Stacje.");
  return true;
}

bool Game::linkWork(const Site& s, int k) {
  if (k == 1) return !s.planLink2.empty() && !(s.planLink.empty() && s.link.empty()) && (s.planLink2 != s.link2 || s.planLinkTo2 != s.linkTo2);
  return !s.planLink.empty() && (s.planLink != s.link || s.planLinkTo != s.linkTo);
}

std::vector<Game::LinkRef> Game::linksOf(const Site& s) const {
  std::vector<LinkRef> v;
  const int gone = s.farDone ? s.off : 0;   // ekipa zdjęła już dalszy koniec przęsła
  if (const LinkDef* l = s.link.empty() || gone == 1 ? nullptr : linkFind(s.link)) v.push_back({l, s.linkTo});
  if (const LinkDef* l = s.link2.empty() || gone == 2 ? nullptr : linkFind(s.link2)) v.push_back({l, s.linkTo2});
  if (const LinkDef* l = s.fib.model.empty() ? nullptr : fiberFind(s.fib.model)) v.push_back({l, s.fib.to});
  return v;
}

int Game::installCost(const Site& s) const {
  // radiolinia (para urządzeń, anteny, kable IF) + podłączenie w szafie (DDF → moduł transmisji → BBU);
  // opcjonalnie ekipa dokłada brakujące urządzenia szafy i podłącza zasilanie
  int cost = 0;
  const bool anyLink = linkWork(s, 0) || linkWork(s, 1);
  for (int k = 0; k < 2; k++)
    if (linkWork(s, k))
      if (const LinkDef* l = linkFind(k ? s.planLink2 : s.planLink)) cost += l->price + 4500 + 1800 + 900;
  if (s.crewFit) {
    auto miss = cabinetMissing(s);
    for (auto& m : miss)
      if (const CatalogItem* c = catalogFind(m)) cost += c->price;
    if (!miss.empty() || !anyLink) cost += 2800;   // robocizna: montaż w szafie i kable zasilające
  }
  return cost;
}

std::vector<std::string> Game::cabinetMissing(const Site& s) const {
  std::vector<std::string> out;
  if (!s.station) return out;
  int idx = siteIndex(s.id);
  bool act = idx == activeStation_;
  const auto& SL = act ? map_.base.station.slots : s.store.st.slots;
  const auto& dev = act ? slotDevice_ : s.store.slotDevice;
  for (size_t i = 0; i < SL.size(); i++) {
    if (SL[i].tower || SL[i].garage || extSlot(SL[i].id)) continue;
    if (slotMet(SL, dev, i)) continue;
    const std::string& a = SL[i].accepts;
    std::string m = a == "bbu" ? "tt_bbu" : a == "psu" ? "tt_psu" : a == "battery" ? "tt_bat" : a == "tx" ? "tt_tx" : "";
    if (!m.empty()) out.push_back(m);
  }
  return out;
}

bool Game::orderInstall(Site& s, std::string* why) {
  if (!s.built) {
    if (why) *why = "wieża jeszcze w budowie";
    return false;
  }
  int cost = installCost(s);
  if (cost <= 0) {
    if (why) *why = "wybierz radiolinię do zamontowania";
    return false;
  }
  if (money_ < cost) {
    if (why) *why = "za mało pieniędzy";
    return false;
  }
  std::string spans;
  int nl = 0;
  for (int k = 0; k < 2; k++) {
    if (!linkWork(s, k)) continue;
    const LinkDef* l = linkFind(k ? s.planLink2 : s.planLink);
    const std::string& to = k ? s.planLinkTo2 : s.planLinkTo;
    std::string w;
    if (l && !linkPath(siteTop(s.id), siteTop(to), l->ghz, l->maxKm, &w)) {   // taka radiolinia i tak by nie działała
      if (why) *why = "Radiolinia do " + siteName(to) + ": " + w;
      return false;
    }
    spans += (nl++ ? " oraz " : "") + siteName(s.id) + " ↔ " + siteName(to);
  }
  money_ -= cost;
  s.installStart = clock_.minutes;
  std::string fit;
  if (s.crewFit) {
    auto miss = cabinetMissing(s);
    fit = miss.empty() ? " W szafie podłączymy zasilanie (licznik → prostownik → BBU, akumulatory)."
                       : " W szafie zamontujemy brakujące urządzenia (" + std::to_string(miss.size()) +
                             " szt.) i podłączymy zasilanie: licznik → prostownik → BBU, akumulatory.";
  }
  if (nl > 0) {
    // dwa etapy: najpierw drugi koniec przęsła (baza / inna stacja), potem ta stacja – razem 3–6 dni
    s.farDone = false;
    s.installEnd = clock_.minutes + (3.0 + double(hashS(s.id + std::to_string(int(clock_.minutes))) % 300) / 100.0) * 1440.0;
    mail("Ekipa montażowa TelMont", "Zlecenie montażu radiolinii – " + siteName(s.id),
         "Potwierdzamy montaż radiolinii " + spans + " za " + zl(cost) +
             " (każda: para urządzeń, dwie anteny, kable IF do szaf, podłączenie DDF → moduł transmisji → BBU). Najpierw zamontujemy koniec przęsła na stacji " +
             siteName(linkWorkTo(s)) + ", potem na stacji " + siteName(s.id) + "." + fit + " Pracujemy w dni robocze 7–17. Termin zakończenia: " +
             dateOf(s.installEnd) + ".");
  } else {
    // sama szafa: jeden wyjazd na tę stację, 1–2 dni
    s.farDone = true;
    s.installEnd = clock_.minutes + (1.0 + double(hashS(s.id + std::to_string(int(clock_.minutes))) % 100) / 100.0) * 1440.0;
    mail("Ekipa montażowa TelMont", "Zlecenie – szafa stacji " + siteName(s.id),
         "Potwierdzamy prace w szafie stacji " + siteName(s.id) + " za " + zl(cost) + "." + fit +
             " Podepniemy też transmisję: DDF → moduł transmisji → BBU. Termin zakończenia: " + dateOf(s.installEnd) + ".");
  }
  return true;
}

// ------------------------------------------------------------------ demontaż radiolinii

void Game::dropLink(Site& s, int n) {
  if (n == 0) s.link = s.link2, s.linkTo = s.linkTo2;   // zostaje druga – od teraz jest pierwszą
  s.link2.clear(), s.linkTo2.clear();
  s.planLink = s.link, s.planLinkTo = s.linkTo.empty() ? "base" : s.linkTo;
  s.planLink2.clear(), s.planLinkTo2.clear();
}

Game::UnlinkInfo Game::unlinkInfo(Site& s, int n) {
  UnlinkInfo u;
  const LinkDef* l = linkFind(n ? s.link2 : s.link);
  if (!l) return u;
  const GameDate d = gameDate(clock_.minutes);
  const float y = d.year + d.yday / 365.f;
  u.cost = 1800;
  u.back = int(float(l->price) * (y >= l->from && y < l->to ? 0.8f : 0.4f) / 100.f) * 100;   // jak przy zwrotach w Hurtowni
  std::vector<float> was;
  for (auto& o : sites_) was.push_back(o.built ? backhaulMbps(o) : 0.f);
  const std::string keep[4] = {s.link, s.linkTo, s.link2, s.linkTo2}, plan[4] = {s.planLink, s.planLinkTo, s.planLink2, s.planLinkTo2};
  u.before = backhaulMbps(s);
  dropLink(s, n);   // na próbę
  u.after = backhaulMbps(s);
  for (size_t i = 0; i < sites_.size(); i++)
    if (was[i] > 0 && backhaulMbps(sites_[i]) <= 0) u.cut.push_back(sites_[i].id);
  s.link = keep[0], s.linkTo = keep[1], s.link2 = keep[2], s.linkTo2 = keep[3];
  s.planLink = plan[0], s.planLinkTo = plan[1], s.planLink2 = plan[2], s.planLinkTo2 = plan[3];
  return u;
}

bool Game::orderUnlink(Site& s, int n, std::string* why) {
  auto no = [&](const char* t) {
    if (why) *why = t;
    return false;
  };
  const LinkDef* l = linkFind(n ? s.link2 : s.link);
  if (!s.built || !l) return no("Nie ma tu takiej radiolinii");
  if (s.installEnd >= 0) return no("Ekipa TelMont już pracuje na tej stacji");
  const UnlinkInfo u = unlinkInfo(s, n);
  if (money_ < u.cost) return no("Za mało pieniędzy");
  money_ -= u.cost;
  s.planLink = s.link, s.planLinkTo = s.linkTo, s.planLink2 = s.link2, s.planLinkTo2 = s.linkTo2;   // niezlecone zmiany przepadają
  s.off = n + 1;
  s.farDone = false;
  s.installStart = clock_.minutes;
  s.installEnd = clock_.minutes + (1.0 + double(hashS(s.id + std::to_string(int(clock_.minutes))) % 100) / 100.0) * 1440.0;
  mail("Ekipa montażowa TelMont", "Zlecenie demontażu radiolinii – " + siteName(s.id),
       "Potwierdzamy demontaż radiolinii " + l->name + ", przęsło " + siteName(s.id) + " ↔ " + siteName(linkWorkTo(s)) + ", za " + zl(u.cost) +
           ". Zdejmiemy anteny, uchwyty i kable na obu końcach: najpierw na stacji " + siteName(linkWorkTo(s)) + " (wtedy łącze przestanie działać), potem na stacji " +
           siteName(s.id) + ". Sprzęt odkupimy za " + zl(u.back) + ". Termin zakończenia: " + dateOf(s.installEnd) + ".");
  toast("TelMont: demontaż do " + dateOf(s.installEnd));
  return true;
}

// ------------------------------------------------------------------ geometria stacji

float Game::siteAzimuth(const Site& s, int k) const {
  auto it = map_.base.station.towers.find(s.tower);
  vec3 p = it != map_.base.station.towers.end() && !it->second.pipes.empty() ? it->second.pipes[k % it->second.pipes.size()] : vec3(0, 0, -1);
  float c = std::cos(s.rot), sn = std::sin(s.rot);
  vec3 w(p.x * c + p.z * sn, 0, -p.x * sn + p.z * c);
  float az = glm::degrees(std::atan2(w.x, -w.z));
  return az < 0 ? az + 360.f : az;
}

vec3 Game::sitePipe(const Site& s, int k) const {
  auto it = map_.base.station.towers.find(s.tower);
  if (it == map_.base.station.towers.end()) return s.pos + vec3(0, 20, 0);
  const TowerType& T = it->second;
  vec3 p = T.pipes.empty() ? vec3(0) : T.pipes[k % T.pipes.size()];
  float c = std::cos(s.rot), sn = std::sin(s.rot);
  return s.pos + vec3(p.x * c + p.z * sn, T.mount, -p.x * sn + p.z * c);
}

vec3 Game::siteTop(const std::string& id) const {
  if (id == "base") {
    const auto& S = activeStation_ < 0 ? map_.base.station : baseStore_.st;
    for (auto& sl : S.slots)
      if (sl.tower && sl.accepts == "antenna") return vec3(S.ladderTop.x, sl.origin.y - 2.85f, S.ladderTop.z);
    return S.ladderTop;
  }
  if (const Site* s = findSite(id)) {
    auto it = map_.base.station.towers.find(s->tower);
    float h = it != map_.base.station.towers.end() ? it->second.mount - 3.f : 20.f;
    if (s->tower == "tower_roof6") h = 2.6f;   // maszt radiolinii na środku dachu
    return s->pos + vec3(0, h, 0);
  }
  return vec3(0);
}

// kierunek anten radiolinii: azymut i elewacja liczone z punktów montażu (z krzywizną Ziemi, k = 4/3),
// budżet łącza: moc nadajnika + 2 × zysk anteny − tłumienie wolnej przestrzeni = poziom odbioru (RSL)
std::string Game::aimStr(const LinkAim& a, bool farEnd) const {
  char b[96];
  std::snprintf(b, sizeof(b), "azymut %.1f°, elewacja %+.2f°", farEnd ? a.azB : a.azA, farEnd ? a.elB : a.elA);
  std::string s = b;
  for (auto& c : s) if (c == '.') c = ',';
  return s;
}

// plac stacji na zboczu: płyta na wysokości najwyższego punktu terenu pod placem, od niższej strony nasyp (skarpa ~38°)
float Game::yardTop(vec3 pos, float rot, const std::string& tower, float* drop) const {
  float h = fenceSize(tower) * 0.5f;
  float c = std::cos(rot), sn = std::sin(rot);
  float hi = map_.heightAt(pos.x, pos.z), lo = hi;
  if (h > 0) {
    int n = std::max(2, int(h * 2.f / 1.5f));
    for (int i = 0; i <= n; i++)
      for (int k = 0; k <= n; k++) {
        float lx = -h + 2.f * h * float(i) / float(n), lz = -h + 2.f * h * float(k) / float(n);
        float t = map_.heightAt(pos.x + lx * c + lz * sn, pos.z - lx * sn + lz * c);
        hi = std::max(hi, t);
        if (i == 0 || k == 0 || i == n || k == n) lo = std::min(lo, t);
      }
  }
  if (drop) *drop = std::max(0.f, hi - lo);
  return hi;
}

// kilka radiolinii na jednej wieży: każda kolejna wisi niżej (żeby talerze i uchwyty się nie nakładały)
float Game::linkDrop(const std::string& tower, const std::string& owner, bool second) const {
  // najpierw pierwsze radiolinie wszystkich stacji, pod nimi drugie (dołożenie drugiej nie przesuwa wiszących anten);
  // nowe (planowane) przęsło: następne wolne miejsce pod wszystkimi
  int k = 0;
  for (int n = 0; n <= int(second); n++)
    for (auto& s : sites_) {
      const bool partial = s.installEnd >= 0 && linkWork(s, n);
      if (!s.built || ((n ? s.link2 : s.link).empty() && !partial)) continue;
      const std::string& to = partial ? (n ? s.planLinkTo2 : s.planLinkTo) : (n ? s.linkTo2 : s.linkTo);
      if (s.id == owner && n == int(second)) break;
      k += (s.id == tower) + (to == tower);
    }
  auto firm = [&](float d) {   // tu wisi już antena łącza dla firmy (jej wysokość jest stała)
    for (auto& b : biz_)
      if (b.state > 0 && b.from == tower && std::abs(b.drop - d) < 0.5f) return true;
    return false;
  };
  if (k == 0 && !firm(0.f)) return 0.f;
  const Site* t = findSite(tower);
  if (t && t->tower == "tower_roof6") {   // maszt na dachu jest niski
    for (int j = 0, n = 0; j < 3; j++)
      if (const float d = std::min(0.85f * float(j), 1.6f); !firm(d) && n++ == k) return d;
    return 1.6f;
  }
  // zajęte przez zestawy najemców odcinki wieży omijamy (na kratownicy ich rury stoją przy tych samych nogach, na słupie – dookoła trzonu)
  auto it = t ? map_.base.station.towers.find(t->tower) : map_.base.station.towers.end();
  float drop = 0;
  for (int j = 0, n = 0; j < 24; j++) {
    drop = 1.4f * float(j);
    bool busy = false;
    if (it != map_.base.station.towers.end() && !it->second.tenantZ.empty())
      for (auto& q : tenants_) {
        if (q.site != tower || q.state < 2) continue;
        const float z = it->second.mount - 3.f - drop, tz = it->second.tenantZ[std::min(size_t(q.slot), it->second.tenantZ.size() - 1)];
        busy |= z > tz - 1.3f && z < tz + 3.3f;
      }
    if (!busy && !firm(drop) && n++ == k) break;
  }
  return drop;
}

// uchwyt radiolinii: na kratownicy rura stoi tuż przy nodze najbliższej kierunku przęsła i trzyma się jej dwoma krótkimi
// ramionami; na słupie i maszcie dachowym ramiona idą do trzonu
Game::LinkMount Game::linkMount(const std::string& id, vec3 n, float y, float sgn) const {
  LinkMount r;
  const vec3 ax = siteTop(id);
  vec3 side = vec3(-n.z, 0, n.x) * sgn;
  r.pipe = vec3(ax.x, y, ax.z) + n * 0.5f + side * 0.6f;
  r.hi = r.lo = vec3(ax.x, y, ax.z);
  std::vector<vec3> dirs;   // kierunki nóg od osi wieży
  vec3 c = ax;
  std::function<float(float)> R;
  if (id == "base") {
    const auto& S = activeStation_ < 0 ? map_.base.station : baseStore_.st;
    if (S.platformN != 3) return r;
    c = (S.platform[0] + S.platform[1] + S.platform[2]) / 3.f;
    for (int i = 0; i < 3; i++) dirs.push_back(glm::normalize(vec3(S.platform[i].x - c.x, 0, S.platform[i].z - c.z)));
    const float foot = S.platformH - 35.1f;   // generate_map01.py: wieża 36 m, noga 2,45 m od osi na dole, 0,78 m u góry
    R = [foot](float yy) { return 2.45f - 1.67f * std::clamp((yy - foot) / 36.f, 0.f, 1.f); };
  } else {
    const Site* s = findSite(id);
    auto it = s ? map_.base.station.towers.find(s->tower) : map_.base.station.towers.end();
    if (it == map_.base.station.towers.end()) return r;
    if (it->second.legs < 3) {   // słup: rura i antena po tej stronie trzonu, po której nie ma drabiny ani kabli
      if (s->tower == "tower_roof6") return r;
      const TowerType& T = it->second;
      const float co = std::cos(s->rot), sn = std::sin(s->rot);
      auto near = [&](float k) {   // jak blisko (cosinus kąta) drabiny albo drabinki kablowej wypada antena
        const vec3 a = glm::normalize(n * 0.5f + side * k);
        float m = -1;
        for (const vec3& l : {T.ladder, T.trayTop}) {
          const vec3 w(l.x * co + l.z * sn, 0, -l.x * sn + l.z * co);
          if (glm::length(w) > 0.05f) m = std::max(m, glm::dot(a, glm::normalize(w)));
        }
        return m;
      };
      if (near(-1.f) < near(1.f)) side = -side;
      r.pipe = vec3(ax.x, y, ax.z) + n * 0.5f + side * 0.6f;
      return r;
    }
    const TowerType& T = it->second;
    const float co = std::cos(s->rot), sn = std::sin(s->rot);
    for (int i = 0; i < T.legs; i++) {
      const float a = 6.2831853f * float(i) / float(T.legs) + (T.legs == 4 ? 0.7853982f : 1.5707963f);
      const vec3 l(std::cos(a), 0, -std::sin(a));
      dirs.push_back(vec3(l.x * co + l.z * sn, 0, -l.x * sn + l.z * co));
    }
    const float y0 = s->pos.y;
    R = [&T, y0](float yy) { return T.radiusAt(yy - y0); };
  }
  vec3 best = dirs[0];
  for (auto& d : dirs)
    if (glm::dot(d, n) > glm::dot(best, n)) best = d;
  auto leg = [&](float yy) { return vec3(c.x, yy, c.z) + best * R(yy); };
  r.leg = true;
  r.lo = leg(y - 0.45f);
  r.hi = leg(y + 0.45f);
  r.pipe = vec3(r.lo.x, y, r.lo.z) + best * 0.36f;   // noga rozchyla się ku dołowi – liczy się dolne ramię
  return r;
}

std::vector<Game::LinkEnd> Game::linkEnds() const {
  std::vector<LinkEnd> out;
  for (int n = 0; n < 2; n++)
  for (auto& s : sites_) {
    const std::string &lk = n ? s.link2 : s.link, &pl = n ? s.planLink2 : s.planLink;
    const bool partial = s.installEnd >= 0 && s.farDone && linkWork(s, n);
    if (!s.built || (lk.empty() && !partial)) continue;
    const LinkDef* l = linkFind(partial ? pl : lk);
    if (!l) continue;
    const std::string& to = partial ? (n ? s.planLinkTo2 : s.planLinkTo) : (n ? s.linkTo2 : s.linkTo);
    LinkAim A = linkAim(s.id, to, l, n == 1);
    for (int e = partial ? 1 : 0; e < (s.off == n + 1 && s.farDone ? 1 : 2); e++) {   // demontaż: dalszy koniec znika pierwszy
      LinkEnd L;
      L.station = (e ? to : s.id) == "base" ? -1 : siteIndex(e ? to : s.id);
      L.proto = l->proto;
      L.p = e ? A.pb : A.pa;
      const LinkMount& M = e ? A.mb : A.ma;
      L.top = M.lo;
      L.hi = M.hi;
      L.leg = M.leg;
      // obrót wokół rury uchwytu (początek modelu): azymut, potem elewacja (przód anteny = lokalne +Z)
      L.m = glm::translate(mat4(1), L.p);
      L.m = glm::rotate(L.m, 3.14159265f - glm::radians(e ? A.azB : A.azA), vec3(0, 1, 0));
      L.m = glm::rotate(L.m, -glm::radians(e ? A.elB : A.elA), vec3(1, 0, 0));
      // antena wisi obok rury (zwykły model po stronie +X, „_lewa” po stronie −X) – zawsze dalej od konstrukcji wieży
      const vec3 to0 = (L.top + L.hi) * 0.5f - L.p;
      if (glm::dot(vec3(to0.x, 0, to0.z), vec3(L.m[0])) > 0 && map_.meshes.count(L.proto + "_lewa")) L.proto += "_lewa";
      out.push_back(L);
    }
  }
  bizEnds(out);
  return out;
}

// kable radiolinii: z jednostki przy antenie po ramieniu uchwytu na drabinkę kablową, w dół wieży, mostkiem do szafy i na
// panel DDF (nieruchome, liczone z listy łączy – jak kable najemców)
void Game::updateLinkRopes() {
  const size_t N = sites_.size() + 1;
  if (linkRopes_.size() == N && frameNo_ % 15 != 0) {
    if (bizCable_) bizRopes_.clear(), bizRopes(bizRopes_);   // kabel w ręku idzie za graczem
    return;
  }
  bizRopes_.clear();
  bizRopes(bizRopes_);
  linkRopes_.resize(N);
  linkRopeKey_.resize(N, 0);
  const std::vector<LinkEnd> ends = linkEnds();
  for (size_t k = 0; k < N; k++) {
    const int st = int(k) - 1;
    const bool act = st == activeStation_;
    const bool ready = st < 0 || sites_[size_t(st)].station;
    const auto& S = act ? map_.base.station : st < 0 ? baseStore_.st : sites_[size_t(st)].store.st;
    uint64_t key = 7;
    auto mix = [&](float v) { key = key * 1099511628211ull ^ uint64_t(int64_t(std::lround(v * 50.f)) + 1000003); };
    if (ready && S.cableRoute.size() >= 6)
      for (auto& L : ends)
        if (L.station == st) mix(L.p.x), mix(L.p.y), mix(L.p.z), mix(L.m[2].x), mix(L.m[2].z), mix(float(std::hash<std::string>{}(L.proto) % 100003)), mix(float(L.wires)), mix(S.cabPos.x);
    if (ready && S.cableRoute.size() >= 6)
      for (auto& q : sites_)
        if (!q.fib.model.empty() && (siteIndex(q.id) == st || (q.fib.to == "base" ? -1 : siteIndex(q.fib.to)) == st)) mix(float(siteIndex(q.id) + 3)), mix(S.cabPos.x);
    if (key == linkRopeKey_[k]) continue;
    linkRopeKey_[k] = key;
    auto& out = linkRopes_[k];
    out.clear();
    if (key == 7) continue;
    const TowerType* T = nullptr;
    vec3 axis = S.ladderTop;
    if (st >= 0) {
      auto it = map_.base.station.towers.find(sites_[size_t(st)].tower);
      if (it != map_.base.station.towers.end()) T = &it->second;
      axis = sites_[size_t(st)].pos;
    }
    const bool roof = T && T->legs == 0, shaft = T && (T->legs == 1 || T->tenantRing > 0);
    const vec3 lo = S.cableRoute[4], hi = S.cableRoute[5];
    // układ drabinki: w poprzek i od wieży (druga warstwa – na kablach naszych RRU)
    vec3 c(0);
    for (int i = 0; i < S.platformN; i++) c += S.platform[i] / float(std::max(S.platformN, 1));
    const vec3 rad = glm::normalize(vec3(lo.x - c.x, 0, lo.z - c.z) + vec3(1e-5f, 0, 0)), across(-rad.z, 0, rad.x);
    // wolna część panelu DDF: za ostatnim gniazdem
    vec3 pan(0), side(0), front = glm::normalize(vec3(S.cabFront.x - S.cabPos.x, 0, S.cabFront.z - S.cabPos.z) + vec3(1e-6f, 0, 0));
    {
      vec3 o1(0), o2(0);
      for (auto& d : S.ddf) {
        if (d.id == "ddf.out1") o1 = d.pos;
        if (d.id == "ddf.out2") o2 = d.pos;
      }
      side = glm::normalize(o2 - o1 + vec3(1e-6f, 0, 0));
      pan = o2;
    }
    int lane = 0;
    auto finish = [&](std::vector<vec3> key, int type) {
      Rope r;
      r.type = type;
      r.color = 4;
      r.routed = r.longCable = true;
      {   // zaokrąglone załamania: kabel ma najmniejszy promień gięcia, nie łamie się w punktach trasy
        std::vector<vec3> rk{key.front()};
        for (size_t i = 1; i + 1 < key.size(); i++) {
          const vec3 u = key[i - 1] - key[i], v = key[i + 1] - key[i];
          const float lu = glm::length(u), lv = glm::length(v), cut = std::min({0.16f, lu * 0.48f, lv * 0.48f});
          if (cut < 0.006f || glm::dot(u, v) < -0.985f * lu * lv) {
            rk.push_back(key[i]);
            continue;
          }
          const vec3 a = key[i] + u / lu * cut, b = key[i] + v / lv * cut;
          for (int q = 0; q <= 5; q++) {
            const float t = float(q) / 5.f;
            rk.push_back(glm::mix(glm::mix(a, key[i], t), glm::mix(key[i], b, t), t));
          }
        }
        rk.push_back(key.back());
        key = rk;
      }
      for (size_t i = 0; i + 1 < key.size(); i++) {
        const int n = std::max(1, int(glm::length(key[i + 1] - key[i]) / 1.6f));
        for (int q = 0; q < n; q++) r.p.push_back(glm::mix(key[i], key[i + 1], float(q) / float(n)));
      }
      r.p.push_back(key.back());
      r.prev = r.p;
      out.push_back(r);
      lane++;
    };
    auto cable = [&](const LinkEnd& L, vec3 from, vec3 dn, int type) {
      const float lat = (float(lane % 6) - 2.5f) * 0.024f, lay = 0.022f * float(1 + lane / 6);
      const vec3 off = across * lat + rad * lay;
      std::vector<vec3> key{from + dn * 0.03f, from + dn * 0.16f};
      const vec3 a0 = L.p + vec3(0, -0.485f - 0.012f * float(type == 6), 0);   // pod dolnym ramieniem uchwytu
      vec3 d(L.top.x - L.p.x, 0, L.top.z - L.p.z);
      const float len = std::max(glm::length(d), 1e-3f);
      d /= len;
      key.push_back(a0 + d * 0.07f);
      if (roof) {
        key.push_back(a0 + d * (len - 0.09f));
        key.push_back(vec3(L.top.x, hi.y + 0.05f, L.top.z) - d * 0.09f + across * lat);
        key.push_back(hi + off * 0.5f + vec3(0, 0.03f, 0));
      } else if (shaft) {   // słup: ramieniem do trzonu i po obwodzie do drabinki
        const float R = T->radiusAt(a0.y - axis.y) + 0.05f;
        key.push_back(a0 + d * std::max(len - R, 0.1f));
        const float y = a0.y - 0.12f, u = std::clamp((y - lo.y) / std::max(hi.y - lo.y, 0.1f), 0.f, 1.f);
        const vec3 t = glm::mix(lo, hi, u);
        float a1 = std::atan2(-d.z, -d.x), a2 = std::atan2(t.z - axis.z, t.x - axis.x), da = std::remainder(a2 - a1, 6.2831853f);
        const int n = std::max(1, int(std::abs(da) / 0.35f));
        for (int i = 1; i < n; i++) {
          const float a = a1 + da * float(i) / float(n);
          key.push_back(vec3(axis.x + std::cos(a) * R, a0.y - 0.12f * float(i) / float(n), axis.z + std::sin(a) * R));
        }
        key.push_back(t + off);
      } else {   // kratownica: ramieniem do nogi, obok niej i w poprzek wieży do drabinki
        vec3 w(-d.z, 0, d.x);
        if (glm::dot(w, glm::mix(lo, hi, 0.9f) - L.top) < 0) w = -w;
        key.push_back(a0 + d * (len - 0.13f) + w * 0.1f);
        key.push_back(a0 + d * (len + 0.1f) + w * 0.12f);
        const float y = a0.y - 0.35f, u = std::clamp((y - lo.y) / std::max(hi.y - lo.y, 0.1f), 0.f, 1.f);
        key.push_back(glm::mix(lo, hi, u) + off);
      }
      key.push_back(lo + (roof ? off * 0.5f + vec3(0, 0.03f, 0) : off));
      const vec3 cr = glm::normalize(glm::cross(S.cableRoute[3] - lo, vec3(0, 1, 0)) + vec3(1e-6f, 0, 0)) * lat;
      key.push_back(S.cableRoute[3] + cr + vec3(0, lay, 0));
      for (int i = 2; i >= 0; i--) key.push_back(S.cableRoute[size_t(i)] + front * lat * 0.6f - side * (lay - 0.022f));
      const vec3 sock = pan + side * (0.06f + 0.036f * float(lane % 4)) + vec3(0, lane / 4 % 2 ? -0.0155f : 0.0155f, 0);
      const float yb = pan.y + 0.045f + 0.012f * float(lane % 4);
      const vec3 ch = S.cableRoute[0];
      key.push_back(vec3(ch.x, yb, ch.z) + front * lat * 0.6f);
      key.push_back(vec3(sock.x, yb - 0.01f, sock.z) + front * 0.075f + side * 0.02f);
      key.push_back(sock + front * 0.07f);
      key.push_back(sock + front * 0.03f);
      finish(key, type);
    };
    for (auto& q : sites_) {   // światłowód wchodzi do szafy od dołu i idzie na przełącznicę
      if (q.fib.model.empty() || (siteIndex(q.id) != st && (q.fib.to == "base" ? -1 : siteIndex(q.fib.to)) != st)) continue;
      const vec3 ch = S.cableRoute[0], sock = pan + side * (0.06f + 0.036f * float(lane % 4)) + vec3(0, lane / 4 % 2 ? -0.0155f : 0.0155f, 0);
      const float yb = pan.y + 0.045f + 0.012f * float(lane % 4), lat = 0.02f * float(lane % 4);
      finish({vec3(ch.x, S.cabPos.y + 0.02f, ch.z) + front * lat, vec3(ch.x, S.cabPos.y + 0.3f, ch.z) + front * lat, vec3(ch.x, yb, ch.z) + front * lat,
              vec3(sock.x, yb - 0.01f, sock.z) + front * 0.075f + side * 0.02f, sock + front * 0.07f, sock + front * 0.03f}, 4);
    }
    for (auto& L : ends) {
      if (L.station != st) continue;
      // gniazda z modelu: „if” = kabel IF (koncentryk), „opt” = światłowód, „dc” = zasilanie −48 V, „gnd” = uziemienie do rury
      auto mi = map_.base.station.models.find(L.proto);
      if (mi == map_.base.station.models.end()) continue;
      const DeviceDef& D = mi->second;
      const vec3 dn = -glm::normalize(vec3(L.m[1]));
      for (size_t i = 0; i < D.ports.size() && i < D.portLocal.size(); i++) {
        const std::string& id = D.ports[i].first;
        if (!(L.wires >> i & 1)) continue;   // montaż w toku: ten kabel nie jest jeszcze wpięty
        const vec3 at = vec3(L.m * vec4(D.portLocal[i], 1));
        if (id != "gnd") {
          cable(L, at - dn * 0.03f, dn, id == "opt" ? 4 : id == "dc" ? 6 : 5);
          continue;
        }
        Rope g;
        g.type = 7;
        g.routed = true;
        const vec3 e = L.p + vec3(0, -0.45f, 0);
        g.p = {at, at + dn * 0.05f, glm::mix(at, e, 0.6f) + vec3(0, -0.05f, 0), e};
        g.prev = g.p;
        out.push_back(g);
      }
    }
  }
}

Game::LinkAim Game::linkAim(const std::string& ida, const std::string& idb, const LinkDef* l, bool second) const {
  LinkAim r;
  vec3 a = siteTop(ida) - vec3(0, linkDrop(ida, ida, second), 0), b = siteTop(idb) - vec3(0, linkDrop(idb, ida, second), 0);
  vec2 h(b.x - a.x, b.z - a.z);
  float d = std::max(glm::length(h), 1.f);
  vec3 n(h.x / d, 0, h.y / d);
  // druga radiolinia na niskim maszcie dachowym: rura po przeciwnej stronie, bo w pionie talerze 1,2 m by się stykały
  auto roof = [&](const std::string& id) { const Site* t = findSite(id); return second && t && t->tower == "tower_roof6" ? -1.f : 1.f; };
  r.ma = linkMount(ida, n, a.y, roof(ida));
  r.mb = linkMount(idb, -n, b.y, roof(idb));
  r.pa = r.ma.pipe;
  r.pb = r.mb.pipe;
  r.km = d / 1000.f;
  const float kR = 4.f / 3.f * 6371000.f;
  float dh = r.pb.y - r.pa.y, bulge = d * d / (2.f * kR);
  r.elA = glm::degrees(std::atan((dh - bulge) / d));
  r.elB = glm::degrees(std::atan((-dh - bulge) / d));
  r.azA = glm::degrees(std::atan2(n.x, -n.z));
  if (r.azA < 0) r.azA += 360.f;
  r.azB = std::fmod(r.azA + 180.f, 360.f);
  if (l) {
    float D = 0.6f;   // średnica anteny modelu
    if (l->proto == "rl_flexihopper" || l->proto == "rl_wavence") D = 0.3f;
    if (l->proto == "rl_ml6352") D = 0.32f;
    if (l->proto == "rl_tn7" || l->proto == "rl_rtn13") D = 1.2f;
    float lam = 0.3f / l->ghz;   // m
    r.gainDbi = 10.f * std::log10(0.55f * std::pow(3.14159265f * D / lam, 2.f));
    float ptx = l->ghz > 60 ? 10.f : 18.f;
    float fspl = 92.45f + 20.f * std::log10(l->ghz) + 20.f * std::log10(std::max(r.km, 0.01f));
    r.rslDbm = ptx + 2.f * r.gainDbi - fspl - 1.f;   // 1 dB – złącza i falowód
    r.thrDbm = -90.f + 10.f * std::log10(std::max(l->capMbps, 2.f) / 2.f);   // próg BER 1e-6 rośnie z przepływnością
    r.marginDb = r.rslDbm - r.thrDbm;
  }
  return r;
}

// ------------------------------------------------------------------ warstwy radiowe i transmisja

std::vector<Game::SiteLayer> Game::siteLayers(const Site& s, bool plan) const {
  (void)plan;
  std::vector<SiteLayer> out;
  int idx = siteIndex(s.id);
  if (idx < 0 || !s.station) return out;
  NetState ns = stationNet(idx);
  for (auto& L : ns.layers) {
    SiteLayer l;
    l.sector = L.sector;
    l.band = L.band;
    l.tech = L.tech;
    l.powerW = L.powerW;
    l.gain = L.gain;
    l.trx = L.trx;
    l.mimo = L.mimo;
    l.tilt = 2;
    out.push_back(l);
  }
  return out;
}

std::vector<Game::SiteLayer> Game::baseLayers() const {
  std::vector<SiteLayer> out;
  NetState ns = stationNet(-1);
  for (auto& L : ns.layers) {
    SiteLayer s;
    s.sector = L.sector;
    s.band = L.band;
    s.tech = L.tech;
    s.powerW = L.powerW;
    s.gain = L.gain;
    s.trx = L.trx;
    s.mimo = L.mimo;
    s.tilt = 2;
    out.push_back(s);
  }
  return out;
}

float Game::siteNeedMbps(const Site& s) const {
  float need = 0;
  for (auto& L : siteLayers(s))
    need += specMul(L.band, L.tech == "GSM" ? L.trx : 0) * (L.tech == "GSM" ? 0.13f * L.trx : L.tech == "UMTS" ? 7.f * L.trx : L.tech == "NR" ? (L.band == 700 ? 150.f : 900.f) * L.trx : 75.f * L.trx * mimoGain(L.tech, L.mimo));
  for (auto& b : biz_)
    if (b.from == s.id) need += bizMbps(b, true);   // łącza dla firm
  return need;
}

// ruch na radiolinii stacji: własny (nadajniki stacji) i tranzyt, czyli wszystkie stacje, których droga do bazy prowadzi przez nią
float Game::linkFrac(const Site& from, const std::string& id, int hop) const {
  if (hop >= 6) return 0.f;
  float sum = 0, f = 0;
  const auto ls = linksOf(from);
  for (auto& r : ls) sum += r.l->capMbps;
  for (auto& r : ls) {
    if (r.to == id) f += r.l->capMbps / sum;
    else if (const Site* t = findSite(r.to)) f += r.l->capMbps / sum * linkFrac(*t, id, hop + 1);
  }
  return f;
}

bool Game::leadsThrough(const Site& from, const std::string& id, int hop) const {
  if (hop >= 8) return true;
  for (auto& r : linksOf(from)) {
    if (r.to == id) return true;
    if (const Site* t = findSite(r.to); t && leadsThrough(*t, id, hop + 1)) return true;
  }
  return false;
}

Game::LinkUse Game::linkUse(const Site& s) const {
  LinkUse u;
  for (auto& r : linksOf(s)) u.cap += r.l->capMbps;
  auto now = siteTraffic(false), busy = siteTraffic(true);
  auto val = [](const std::map<std::string, float>& m, const std::string& id) {
    auto it = m.find(id);
    return it == m.end() ? 0.f : it->second;
  };
  u.own = val(now, s.id);
  u.busy = val(busy, s.id);
  u.need = siteNeedMbps(s);
  for (auto& o : sites_) {
    if (o.id == s.id || !o.built || !o.hasLink()) continue;
    const float f = linkFrac(o, s.id);   // przy dwóch radioliniach do różnych stacji idzie tędy tylko część ruchu
    if (f <= 0.f) continue;
    u.via++;
    u.transit += f * val(now, o.id);
    u.busy += f * val(busy, o.id);
    u.need += f * siteNeedMbps(o);
  }
  return u;
}

std::string Game::mbpsText(float v) {
  char b[32];
  std::snprintf(b, sizeof(b), v >= 99.95f ? "%.0f" : v >= 0.095f || v <= 0.f ? "%.1f" : "%.2f", v);
  for (char* c = b; *c; c++) if (*c == '.') *c = ',';
  return b;
}

bool Game::linkPath(vec3 a, vec3 b, float ghz, float maxKm, std::string* why) const {
  float d = glm::length(vec2(b.x - a.x, b.z - a.z));
  if (d / 1000.f > maxKm) {
    if (why) {
      char buf[96];
      std::snprintf(buf, sizeof(buf), "za daleko: %.1f km (maks. %.0f km)", d / 1000.f, maxKm);
      *why = buf;
    }
    return false;
  }
  // I strefa Fresnela: wymagane 60% prześwitu nad terenem (+ ~12 m na drzewa i budynki)
  float lambda = 0.3f / ghz;
  for (int i = 1; i < 40; i++) {
    float t = i / 40.f;
    vec3 q = glm::mix(a, b, t);
    float g = map_.heightAt(q.x, q.z) + 12.f;
    float d1 = d * t, d2 = d * (1 - t);
    float f1 = std::sqrt(lambda * d1 * d2 / std::max(d, 1.f));
    if (q.y - g < 0.6f * f1) {
      if (why) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "brak widoczności: przeszkoda %.1f km od nadajnika", d1 / 1000.f);
        *why = buf;
      }
      return false;
    }
  }
  return true;
}

float Game::backhaulMbps(const Site& s, std::string* why, int depth) const {
  if (!s.hasLink()) {
    if (why) *why = "brak radiolinii i światłowodu";
    return 0;
  }
  if (depth > 4) {
    if (why) *why = "za długi łańcuch stacji";
    return 0;
  }
  // sprawne radiolinie wg stacji docelowej: do tej samej – suma, do różnych – każda ogranicza się swoją dalszą drogą
  std::map<std::string, float> to;
  std::string err = s.off ? "radiolinia w demontażu" : "";
  for (auto& r : linksOf(s)) {
    std::string w;
    if (r.l->ghz <= 0 || linkPath(siteTop(s.id), siteTop(r.to), r.l->ghz, r.l->maxKm, &w)) to[r.to] += r.l->capMbps;
    else err = w;
  }
  float total = 0;
  for (auto& [id, cap] : to) {
    if (id == "base") {
      if (stationNet(-1).bbuTransmission) total += cap;
      else err = "baza bez transmisji (łącze NordaNet w szafie)";
      continue;
    }
    const Site* t = findSite(id);
    if (t && t->built) total += std::min(cap, backhaulMbps(*t, &err, depth + 1));
    else err = "stacja docelowa nie istnieje";
  }
  if (total <= 0 && why) *why = err;
  return total;
}

std::set<int> Game::readyLayers(const std::string& site) const {
  std::set<int> r;
  if (site == "base") {
    for (auto& L : baseLayers()) r.insert(L.sector * 10000 + L.band);
  } else if (const Site* s = findSite(site)) {
    if (!s->station || backhaulMbps(*s) <= 0) return r;
    for (auto& L : siteLayers(*s)) r.insert(L.sector * 10000 + L.band);
  }
  return r;
}

std::set<int> Game::pendingPem(const std::string& site) const {
  std::set<int> r = readyLayers(site), out;
  auto it = pemOk_.find(site);
  for (int k : r)
    if (it == pemOk_.end() || !it->second.count(k)) out.insert(k);
  return out;
}

bool Game::pemOpen(const std::string& site) const {
  for (auto& c : pem_)
    if (c.site == site) return true;
  return false;
}

// radia nowych stacji (tylko zatwierdzone przez PEM, z transmisją)
void Game::appendSiteRadios(int& key) {
  for (size_t i = 0; i < sites_.size(); i++) {
    Site& s = sites_[i];
    if (!s.station) continue;
    float cap = backhaulMbps(s);
    if (cap <= 0) continue;
    float need = std::max(siteNeedMbps(s), 0.01f);
    float mul = std::min(1.f, cap / need);
    auto ok = pemOk_.find(s.id);
    float cut = pemCut_.count(s.id) ? pemCut_.at(s.id) : 0.f;
    std::vector<SectorRadio> rs = int(i) == activeStation_ ? activeRadios() : s.store.radios;
    for (auto r : rs) {
      if (ok == pemOk_.end() || !ok->second.count(r.sector * 10000 + r.band) || bandOff(r.band)) continue;
      r.sector += 10 * int(i + 1);
      r.eirp -= cut;
      r.capMul = mul;
      radios_.push_back(r);
      key = key * 31 + r.band / 100 + int(r.tilt * 3) + int(cut) * 5 + int(hashS(s.id) % 97);
    }
  }
}

// ------------------------------------------------------------------ PEM

float Game::pemExposure(const std::string& site, float* limitOut) const {
  // maksymalna gęstość mocy w miejscach dostępnych dla ludzi (ogrodzenie ~10 m od wieży; dach: balkony i taras
  // sąsiedniego bloku na wysokości anten)
  std::vector<SiteLayer> layers;
  vec3 pos;
  float cut = pemCut_.count(site) ? pemCut_.at(site) : 0.f;
  bool roof = false;
  if (site == "base") {
    layers = baseLayers();
    const auto& S = activeStation_ < 0 ? map_.base.station : baseStore_.st;
    pos = S.ladderBottom;
    for (auto& sl : S.slots)
      if (sl.tower && sl.accepts == "antenna") pos.y = sl.origin.y + 0.8f;
    pos.y -= map_.heightAt(pos.x, pos.z);
  } else if (const Site* s = findSite(site)) {
    layers = siteLayers(*s);
    auto it = map_.base.station.towers.find(s->tower);
    pos.y = it != map_.base.station.towers.end() ? it->second.mount + 0.5f : 20.f;
    roof = s->tower == "tower_roof6";
  }
  float year = yearOf(clock_.minutes);
  float worst = 0, worstLimit = 0.1f;
  for (int k = 0; k < 9; k++) {
    // najgorszy punkt w odległości 10…400 m
    // dach: dach jest zamknięty dla ludzi; najbliżej są balkony i dachy sąsiednich bloków (~30 m, ostatnie piętro ~4 m pod antenami)
    for (float d = roof ? 30.f : 10.f; d < 400.f; d *= 1.08f) {
      float dh = roof ? 4.f : std::max(pos.y - 2.f, 0.5f);
      float R = std::sqrt(d * d + dh * dh);
      float S = 0, lim = 0.1f;
      for (auto& L : layers) {
        if (L.sector != k) continue;
        float th = glm::degrees(std::atan2(dh, d)) - L.tilt;
        float Av = std::min(12.f * (th / 7.f) * (th / 7.f), 20.f);
        float eirp = 10.f * std::log10(std::max(L.powerW, 1.f) * L.trx * 1000.f) + L.gain - 1.f - cut;   // wszystkie TRX / nośne
        float W = std::pow(10.f, (eirp - 30.f - Av) / 10.f);
        S += W / (4.f * 3.14159f * R * R);
        if (year >= 2020.f) lim = std::min(10.f, std::max(2.f, bandFreq(L.band) / 200.f));
      }
      if (S / lim > worst / worstLimit) {
        worst = S;
        worstLimit = lim;
      }
    }
  }
  if (limitOut) *limitOut = worstLimit;
  return worst;
}

void Game::pemSubmit(const std::string& site) {
  if (pemOpen(site) || pendingPem(site).empty()) return;
  if (money_ < PEM_FEE) {
    toast("Za mało pieniędzy na pomiary PEM");
    return;
  }
  money_ -= PEM_FEE;
  PemCase c;
  c.site = site;
  double day0 = std::floor(clock_.minutes / 1440.0) * 1440.0;
  int days = 4 + int(hashS(site + std::to_string(int(clock_.minutes))) % 5);   // 4–8 dni
  c.visit = day0 + days * 1440.0 + 9 * 60;
  char no[32];
  std::snprintf(no, sizeof(no), "SI2PEM/%d/%04d", gameDate(clock_.minutes).year, pemSeq_++);
  c.no = no;
  pem_.push_back(c);
  mail("SI2PEM – system informacyjny o PEM", "Zgłoszenie " + c.no + " przyjęte",
       "Instalacja radiokomunikacyjna " + siteName(site) + " została zgłoszona w systemie SI2PEM. Akredytowane laboratorium "
       "EkoPomiar wykona pomiary pól elektromagnetycznych w dniu " + dateOf(c.visit) + " (koszt " + zl(PEM_FEE) +
       "). Do czasu pozytywnego wyniku nowe nadajniki nie mogą pracować.");
}

void Game::pemFinish(PemCase& c) {
  float lim = 0.1f;
  float S = pemExposure(c.site, &lim);
  float ratio = S / lim;
  c.visits++;
  uint32_t h = hashS(c.no + std::to_string(c.visits));
  // ponad limit albo blisko granicy przy pierwszej wizycie (np. taras sąsiedniego budynku) – poprawki i ponowny pomiar
  bool fail = ratio > 1.f || (c.visits == 1 && ratio > 0.45f && h % 100 < 35);
  char val[64];
  std::snprintf(val, sizeof(val), "%.3f W/m² (limit %.1f W/m²)", S, lim);
  if (fail) {
    float cutDb = ratio > 1.f ? 10.f * std::log10(ratio) + 1.5f : 2.f;
    pemCut_[c.site] += cutDb;
    char b[512];
    std::snprintf(b, sizeof(b),
                  "Pomiar %s: w miejscu dostępnym dla ludności zmierzono %s. Wynik NEGATYWNY. Ekipa obniżyła moc nadajników o %.1f dB "
                  "i zmieniła pochylenie anten. Wymagany ponowny pomiar – laboratorium przyjedzie ponownie.",
                  c.no.c_str(), val, cutDb);
    mail("Laboratorium EkoPomiar", "Negatywny wynik pomiaru PEM – " + siteName(c.site), b);
    double day0 = std::floor(clock_.minutes / 1440.0) * 1440.0;
    c.visit = day0 + (4 + h % 5) * 1440.0 + 9 * 60;
    c.state = 0;
    money_ -= PEM_FEE;
    return;
  }
  pemOk_[c.site] = readyLayers(c.site);
  char b[512];
  std::snprintf(b, sizeof(b),
                "Pomiar %s: najwyższa zmierzona gęstość mocy %s. Wynik POZYTYWNY – instalacja spełnia wymagania ochrony "
                "środowiska. Sprawozdanie przekazano do SI2PEM i starostwa. Stacja może nadawać.",
                c.no.c_str(), val);
  mail("Laboratorium EkoPomiar", "Pozytywny wynik pomiaru PEM – " + siteName(c.site), b);
  toast("PEM zatwierdzone: " + siteName(c.site) + " – nadaje!");
  c.state = 99;
}

// ------------------------------------------------------------------ przebieg w czasie

void Game::updateSites(float dt) {
  double now = clock_.minutes;
  updateRivals();
  updateTenants();
  updateNews();
  updateStaff();
  for (auto& s : sites_) {
    if (!s.built && now >= s.buildEnd) {
      s.built = true;
      const TowerDef* t = towerFind(s.tower);
      mail("Budimex-Telekom Sp. z o.o.", "Odbiór wieży – " + siteName(s.id),
           (t ? t->name : s.tower) + " na działce " + siteName(s.id) +
               " jest gotowa i odebrana przez nadzór budowlany. Na placu stoi pusta szafa zewnętrzna, bębny z kablami i licznik "
               "prądu. Kup w Hurtowni BBU, prostownik, akumulatory, moduł transmisji, anteny i radia z dostawą na tę stację i "
               "zamontuj je sam – tak jak w bazie. Radiolinię do bazy zamawiasz w programie Stacje (montuje ekipa).");
      toast("Wieża gotowa: " + siteName(s.id));
    }
    if (s.built && !s.station) buildSiteStation(s);
    if (s.installEnd >= 0 && !s.farDone && now >= s.installStart + (s.installEnd - s.installStart) * 0.45) {
      s.farDone = true;
      if (s.off) coverageKey_ = -1;   // zdjęta antena na dalszym końcu: przęsło już nie działa
      else mail("Ekipa montażowa TelMont", "Radiolinia: gotowy koniec na stacji " + siteName(linkWorkTo(s)),
           "Na stacji " + siteName(linkWorkTo(s)) + " zamontowaliśmy antenę radiolinii z jednostką radiową, skierowaliśmy ją na " + siteName(s.id) +
               " (" + aimStr(linkAim(s.id, linkWorkTo(s), linkFind(linkWork(s, 0) ? s.planLink : s.planLink2), !linkWork(s, 0)), true) + "), położyliśmy kabel po drabince kablowej do szafy i podłączyliśmy do sieci tej stacji. Jedziemy montować drugi koniec.");
    }
    if (s.off && s.installEnd >= 0 && now >= s.installEnd) {
      const LinkDef* l = linkFind(s.off == 2 ? s.link2 : s.link);
      const std::string to = linkWorkTo(s), name = l ? l->name : "";
      const int back = unlinkInfo(s, s.off - 1).back;
      const int n = s.off - 1;
      s.off = 0, s.farDone = false, s.installEnd = -1;
      dropLink(s, n);
      money_ += back;
      linkWarned_.erase(s.id);
      coverageKey_ = -1;
      std::string why;
      const float bh = backhaulMbps(s, &why);
      mail("Ekipa montażowa TelMont", "Radiolinia zdemontowana – " + siteName(s.id),
           "Zdjęliśmy radiolinię " + name + " między stacjami " + siteName(s.id) + " i " + siteName(to) + ". Za sprzęt przelaliśmy " + zl(back) + ". " +
               (bh > 0 ? "Stacja ma teraz łącze " + mbpsText(bh) + " Mbit/s." : "Uwaga: stacja nie ma łącza (" + why + "), więc nie nadaje. Zleć inną radiolinię w programie Stacje albo światłowód w Kadrach."));
      toast("Radiolinia zdemontowana: " + siteName(s.id));
    }
    if (s.installEnd >= 0 && now >= s.installEnd) {
      if (!s.planLink.empty()) {
        s.link = s.planLink;
        s.linkTo = s.planLinkTo;
      }
      if (!s.planLink2.empty() && !s.link.empty()) {
        s.link2 = s.planLink2;
        s.linkTo2 = s.planLinkTo2;
      }
      s.installEnd = -1;
      s.crewWire = true;   // podłączenie szafy (i ewentualny montaż urządzeń) – niżej, gdy można przełączyć stację
      coverageKey_ = -1;
    }
  }
  // ekipa kończy pracę w szafie: montaż urządzeń i kable (czekamy, aż gracz nie trzyma kabla i nie jest na drabinie)
  if (holdRope_ < 0 && !climbing_ && hoistT_ == hoistTarget_ && panel_ == Interact::None)
    for (size_t i = 0; i < sites_.size(); i++)
      if (sites_[i].crewWire && sites_[i].station) {
        crewWireSite(int(i));
        break;
      }
  // nogi gotowych wież blokują przejście w trybie spaceru
  for (auto& s : sites_) {
    if (!s.built || siteColliders_.count(s.id)) continue;
    siteColliders_.insert(s.id);
    auto it = map_.base.station.towers.find(s.tower);
    if (it == map_.base.station.towers.end()) continue;
    const TowerType& T = it->second;
    {
      float c = std::cos(s.rot), sn = std::sin(s.rot);
      auto W = [&](float lx, float lz) { return vec2(s.pos.x + lx * c + lz * sn, s.pos.z - lx * sn + lz * c); };
      float h = fenceSize(s.tower) * 0.5f;
      float drop = 0;
      if (h > 0) yardTop(s.pos, s.rot, s.tower, &drop);
      if (h > 0) renderer_.terrain.clearGrass(vec2(s.pos.x, s.pos.z), h * 1.05f + drop * 1.25f);   // żwirowy plac (i nasyp) bez trawy
      if (h > 0) {
        // żwirowy plac to płaska płyta na wysokości stacji, na zboczu z nasypem (skarpa 0,8 m na 1 m) – gracz wchodzi po nasypie
        wq_.addFloor(vec2(s.pos.x, s.pos.z), vec2(h, h), s.rot, s.pos.y + 0.06f, std::max(2.5f, drop * 1.25f + 0.3f));
        settleRopes(int(&s - &sites_[0]) == activeStation_ ? ropes_ : s.store.ropes);
        float top = s.pos.y + 2.4f;
        wq_.addWall(W(-h, h), W(-2.1f, h), 0.06f, top);
        wq_.addWall(W(2.1f, h), W(h, h), 0.06f, top);
        wq_.addWall(W(h, h), W(h, -h), 0.06f, top);
        wq_.addWall(W(h, -h), W(-h, -h), 0.06f, top);
        // front (od strony bramy, +z lokalnie): dwa odcinki płotu, brama 4 m – kolizja dynamiczna (pushOutOfGates)
        wq_.addWall(W(-h, -h), W(-h, h), 0.06f, top);
        // szafa: prostokąt jak w bazie (obrys modelu), nie okrąg – przed frontem musi dać się stanąć i wpinać kable
        mat4 cf = cabinetFrame(int(&s - &sites_[0]));
        auto mi = map_.meshes.find("tower_cabinet");
        if (mi != map_.meshes.end()) {
          float cr = s.rot - cabFrontAng_;
          wq_.addBuilding(mi->second, cf[3][0], cf[3][1], cf[3][2], cr, 1.f);
        }
      } else if (s.tower == "tower_roof6") {
        // dach bloku: podłoga na poziomie dachu, balustrada przy krawędziach, szafa
        float hx = 22.65f, hz = 5.65f, top = s.pos.y + 1.15f;
        wq_.addFloor(vec2(s.pos.x, s.pos.z), vec2(22.8f, 5.8f), s.rot, s.pos.y + 0.03f);
        wq_.addWall(W(-hx, -hz), W(hx, -hz), 0.05f, top);
        wq_.addWall(W(hx, -hz), W(hx, hz), 0.05f, top);
        wq_.addWall(W(hx, hz), W(-hx, hz), 0.05f, top);
        wq_.addWall(W(-hx, hz), W(-hx, -hz), 0.05f, top);
        mat4 cf = cabinetFrame(int(&s - &sites_[0]));
        auto mi = map_.meshes.find("tower_cabinet");
        if (mi != map_.meshes.end()) wq_.addBuilding(mi->second, cf[3][0], cf[3][1], cf[3][2], s.rot - cabFrontAng_, 1.f);
      }
    }
    if (T.legs <= 1) {
      wq_.addPost(s.pos.x, s.pos.z, T.legs == 1 ? T.radiusAt(0.5f) + 0.1f : 0.3f);
      continue;
    }
    for (int i = 0; i < T.legs; i++) {
      float a = 6.2831853f * i / T.legs + (T.legs == 4 ? 0.7853982f : 1.5707963f);
      vec3 l(T.legR * std::cos(a), 0, -T.legR * std::sin(a));   // Blender (x, y) -> silnik (x, -z)
      float c = std::cos(s.rot), sn = std::sin(s.rot);
      wq_.addPost(s.pos.x + l.x * c + l.z * sn, s.pos.z - l.x * sn + l.z * c, 0.75f);   // fundament ~1,1 m
    }
  }
  // brama placu: animacja, celowanie i E
  gateAim_ = -1;
  bool walking = state_ == State::Playing && mode_ == Mode::Walk && overlay_ == Overlay::None && !inVan_ && panel_ == Interact::None;
  float bestG = 1e9f;
  for (size_t i = 0; i < sites_.size(); i++) {
    Site& s = sites_[i];
    s.gateT = std::clamp(s.gateT + (s.gateOpen ? 1.f : -1.f) * dt * 0.9f, 0.f, 1.f);
    float h = fenceSize(s.tower) * 0.5f;
    if (!walking || h <= 0 || clock_.minutes < s.buildStart + (s.buildEnd - s.buildStart) * 0.5) continue;
    float c = std::cos(s.rot), sn = std::sin(s.rot);
    vec3 g = s.pos + vec3(0 * c + h * sn, 1.1f, -0 * sn + h * c);
    vec3 o = cam_.position, d = cam_.forward();
    float along = glm::dot(g - o, d);
    float rd = glm::length(g - (o + d * along));
    if (along > 0.2f && along < 4.0f && rd < 1.6f && rd < bestG) {
      bestG = rd;
      gateAim_ = int(i);
    }
  }
  if (gateAim_ >= 0 && win_.pressed(GLFW_KEY_E) && !stationUsedE_ && saim_ == SAim::None && vanAim_ == 0) {
    stationUsedE_ = true;
    Site& s = sites_[gateAim_];
    s.gateOpen = !s.gateOpen;
    vec3 gp = s.pos + vec3(0, 1, 0);
    audio::play("cab_door", 0.9f, 0.8f, &gp);
  }
  // --- ekipa montażowa radiolinii: auto stoi przy stacji, na której akurat pracuje (dni robocze 7–17)
  {
    crewVan_.active = false;
    GameDate gd = gameDate(now);
    bool work = gd.hour >= 7 && gd.hour < 17 && gd.wday != 0 && gd.wday != 6;
    for (auto& s : sites_) {
      if (s.installEnd < 0 || !work) continue;
      bool far = !s.farDone;
      std::string at = far ? linkWorkTo(s) : s.id;
      vec3 p;
      float yaw;
      if (at == "base") {
        BaseRoute route = baseRoute();
        if (route.roadside.size() < 2) continue;
        p = route.roadside.back();
        vec3 d = route.roadside.back() - route.roadside[route.roadside.size() - 2];
        yaw = std::atan2(d.x, d.z);
      } else if (const Site* t = findSite(at)) {
        float h = std::max(fenceSize(t->tower) * 0.5f, 3.f);
        float c = std::cos(t->rot), sn = std::sin(t->rot);
        vec3 l(4.5f, 0, h + 3.5f);   // przed ogrodzeniem, obok bramy
        if (t->tower == "tower_roof6") l = vec3(14.f, 0, -11.f);   // dach bloku: przy tylnej ścianie, obok drabiny
        p = t->pos + vec3(l.x * c + l.z * sn, 0, -l.x * sn + l.z * c);
        yaw = t->rot + 1.5708f;
      } else {
        continue;
      }
      p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
      if (!crewVan_.crew || glm::length(vec2(crewVan_.pos.x - p.x, crewVan_.pos.z - p.z)) > 0.5f) {
        crewVan_ = Vehicle{};
        crewVan_.crew = crewVan_.courier = true;
        crewVan_.pos = p;
        crewVan_.yaw = yaw;
        crewVan_.rearL = crewVan_.rearR = crewVan_.tRear = 1;   // otwarte tylne drzwi – wyjęte narzędzia
        updateVehicleMatrix(crewVan_);
      }
      crewVan_.active = true;
      break;
    }
  }
  // --- PEM: przyjazd ekipy, pomiar, wynik
  const auto& V = map_.base.station.van;
  for (auto& c : pem_) {
    if (c.state == 0 && now >= c.visit && !pemVan_.active) {
      c.state = 1;
      c.arrived = -1;
      c.realT = 0;
      pemVan_ = Vehicle{};
      pemVan_.active = true;
      pemVan_.courier = true;
      pemVan_.pem = true;
      pemTripod_ = false;
      if (c.site == "base" && V.valid) {
        BaseRoute route = baseRoute();
        pemVan_.path = route.roadside;
        pemVan_.out = route.roadsideOut;
        pemVan_.pos = pemVan_.path.front();
        vec3 d0 = pemVan_.path.size() > 1 ? pemVan_.path[1] - pemVan_.path[0] : vec3(0, 0, 1);
        pemVan_.yaw = std::atan2(d0.x, d0.z);
        pemVan_.speed = 10.f;
      } else if (const Site* s = findSite(c.site)) {
        // przy stacji: auto zaparkowane obok ogrodzenia
        float pd = fenceSize(s->tower) * 0.5f + 4.f;   // za ogrodzeniem
        vec3 off(std::cos(s->rot) * pd, 0, -std::sin(s->rot) * pd);
        pemVan_.pos = s->pos + off;
        pemVan_.pos.y = map_.heightAt(pemVan_.pos.x, pemVan_.pos.z);
        if (s->tower == "tower_roof6") {   // dach bloku: przy tylnej ścianie
          float c = std::cos(s->rot), sn = std::sin(s->rot);
          vec3 l(-8.f, 0, -11.f);
          pemVan_.pos = s->pos + vec3(l.x * c + l.z * sn, 0, -l.x * sn + l.z * c);
          pemVan_.pos.y = map_.heightAt(pemVan_.pos.x, pemVan_.pos.z);
        }
        pemVan_.yaw = s->rot + 1.57f;
        pemVan_.path.clear();
        pemVan_.phase = 1;
        c.arrived = now;
      }
      updateVehicleMatrix(pemVan_);
      toast("Ekipa pomiarowa PEM jedzie: " + siteName(c.site));
    }
    if (c.state == 1) {
      if (c.arrived < 0 && pemVan_.phase == 1) c.arrived = now;
      if (c.arrived >= 0) {
        c.realT += dt;
        if (!pemTripod_) {
          pemTripod_ = true;
          float cs = std::cos(pemVan_.yaw), sn = std::sin(pemVan_.yaw);
          vec3 l(c.site == "base" ? -2.6f : 2.6f, 0, -1.0f);
          pemTripodPos_ = vec3(pemVan_.pos.x + l.x * cs + l.z * sn, 0, pemVan_.pos.z - l.x * sn + l.z * cs);
          pemTripodPos_.y = wq_.groundHeight(pemTripodPos_.x, pemTripodPos_.z, pemVan_.pos.y + 1.f);
          pemVan_.tSlide = 1;
        }
        // pomiar: ~2 godziny gry, ale co najmniej 15 s (żeby dało się zobaczyć ekipę)
        if (now - c.arrived > 120.0 && c.realT > 15.f) {
          pemTripod_ = false;
          pemVan_.tSlide = 0;
          pemFinish(c);
          if (c.site == "base" && !pemVan_.out.empty()) {
            pemVan_.phase = 2;   // dalej drogą (bez zawracania)
            pemVan_.path = pemVan_.out;
            pemVan_.pathIdx = 0;
          } else {
            pemVan_.active = false;
          }
          coverageKey_ = -1;
        }
      }
    }
  }
  pem_.erase(std::remove_if(pem_.begin(), pem_.end(), [](const PemCase& c) { return c.state == 99; }), pem_.end());
  // --- auto ekipy (jazda jak kurier)
  if (pemVan_.active && V.valid) {
    Vehicle& v = pemVan_;
    if (v.phase == 0) {
      driveAlong(v, dt, 12.f);
      if (v.pathIdx >= int(v.path.size()) && v.speed < 0.05f) v.phase = 1;
    } else if (v.phase == 2) {
      driveAlong(v, dt, 13.f, false);
      if (v.pathIdx >= int(v.path.size())) v.active = false;
    }
    float cs = std::cos(v.yaw), sn = std::sin(v.yaw);
    v.pos += vec3(sn, 0, cs) * v.speed * dt;
    v.spin += v.speed * dt / V.wheelR;
    v.slide = std::clamp(v.slide + (v.tSlide > v.slide ? 1.f : -1.f) * dt * 1.1f, 0.f, 1.f);
    updateVehicleMatrix(v);
    vec3 ep = v.pos;
    audio::loop("pem_engine", "engine_idle", v.phase != 1 ? 0.6f : 0.f, 0.6f + v.speed * 0.025f, &ep);
  } else {
    audio::loop("pem_engine", "engine_idle", 0.f);
  }
  // podpowiedź: gotowa konfiguracja czeka na zgłoszenie
  static double lastHint = -1e9;
  if (now - lastHint > 720.0) {
    std::vector<std::string> ids{"base"};
    for (auto& s : sites_) ids.push_back(s.id);
    for (auto& id : ids)
      if (!pendingPem(id).empty() && !pemOpen(id)) {
        toast(siteName(id) + ": nowe nadajniki czekają na pomiar PEM – zgłoś w SI2PEM (komputer)");
        lastHint = now;
        break;
      }
  }
}

// ------------------------------------------------------------------ modele 3D

void Game::siteModels(std::vector<std::pair<std::string, mat4>>& out) const {
  const auto& towers = map_.base.station.towers;
  auto face = [](vec3 p, float azDeg) {
    // przód urządzeń = lokalne +Z; azymut 0 = północ (−Z świata)
    return glm::rotate(glm::translate(mat4(1), p), 3.14159265f - glm::radians(azDeg), vec3(0, 1, 0));
  };
  for (size_t si = 0; si < sites_.size(); si++) {
    const Site& s = sites_[si];
    mat4 base = glm::rotate(glm::translate(mat4(1), s.pos), s.rot, vec3(0, 1, 0));
    float prog = float((clock_.minutes - s.buildStart) / std::max(s.buildEnd - s.buildStart, 1.0));
    float fs = fenceSize(s.tower);
    // plac: ogrodzenie i szafa od połowy budowy (wcześniej projekt i pozwolenie), wieża po odbiorze
    if (s.built || prog > 0.5f) {
      if (fs > 0) {
        out.push_back({"site_fence_" + std::to_string(int(fs)), base});
        float e = s.gateT * s.gateT * (3 - 2 * s.gateT), h = fs * 0.5f;
        out.push_back({"site_gate_leaf", glm::rotate(glm::translate(base, vec3(-2.03f, 0, h)), -1.75f * e, vec3(0, 1, 0))});
        out.push_back({"site_gate_leaf", glm::rotate(glm::translate(base, vec3(2.03f, 0, h)), 3.14159265f + 1.75f * e, vec3(0, 1, 0))});
      }
      if (fs > 0 || s.tower == "tower_roof6") {
        // szafa zewnętrzna jak w bazie (otwierana), drzwi na zawiasie, pudełko z patchcordami obok (plac albo dach bloku)
        mat4 cf = cabinetFrame(int(si));
        out.push_back({"tower_cabinet", cf});
        float ct = int(si) == activeStation_ ? cabT_ : s.store.cabT;
        float ce = ct * ct * (3 - 2 * ct);
        out.push_back({"tower_cab_door", glm::rotate(glm::translate(cf, cabDoorLocal_), -1.9f * ce, vec3(0, 1, 0))});
        out.push_back({"item_box", glm::translate(cf, vec3(-1.0f, 0, 0.6f))});
      } else {
        out.push_back({"site_cabinet", glm::translate(base, vec3(2.6f, 0, 1.2f))});
      }
    }
    if (!s.built) {
      if (prog > 0.5f) out.push_back({"item_box_ant", glm::translate(base, vec3(-2.5f, 0, 2.f))});   // elementy konstrukcji
      continue;
    }
    out.push_back({s.tower, base});
    if (towers.find(s.tower) == towers.end()) continue;
    // urządzenia nieaktywnej stacji (aktywna rysuje się jak baza – stationModels)
    if (s.station && int(si) != activeStation_) {
      const auto& SL = s.store.st.slots;
      for (size_t i = 0; i < SL.size() && i < s.store.slotDevice.size(); i++)
        if (!s.store.slotDevice[i].empty())
          if (const DeviceDef* dd = deviceDef(s.store.slotDevice[i]))
            out.push_back({dd->proto, glm::rotate(glm::translate(mat4(1), SL[i].origin), SL[i].tower ? SL[i].rot : s.store.st.cabRot, vec3(0, 1, 0))});
    }
  }
  // urządzenia bazy, gdy aktywna jest stacja z działki
  if (activeStation_ >= 0) {
    const auto& SL = baseStore_.st.slots;
    for (size_t i = 0; i < SL.size() && i < baseStore_.slotDevice.size(); i++)
      if (!baseStore_.slotDevice[i].empty())
        if (const DeviceDef* dd = deviceDef(baseStore_.slotDevice[i]))
          out.push_back({dd->proto, glm::rotate(glm::translate(mat4(1), SL[i].origin),
                                                SL[i].tower ? SL[i].rot : SL[i].garage ? map_.base.rotation : baseStore_.st.cabRot, vec3(0, 1, 0))});
  }
  // radiolinie: anteny na obu końcach, skierowane na siebie (w trakcie montażu – najpierw koniec po stronie stacji docelowej)
  for (auto& L : linkEnds()) {
    out.push_back({L.proto, L.m});
    // dwa ramiona uchwytu: od rury anteny poziomo do nogi kratownicy (na słupie i maszcie – do trzonu)
    for (int k = 0; k < 2; k++) {
      const vec3 at = k ? L.hi : L.top;
      const vec2 dv(at.x - L.p.x, at.z - L.p.z);
      const float len = glm::length(dv);
      if (len < 0.05f) continue;
      const float aaz = glm::degrees(std::atan2(dv.x, -dv.y));
      out.push_back({"rl_arm", glm::scale(face(L.p + vec3(0, k ? 0.45f : -0.45f, 0), aaz), vec3(1, 1, len))});
    }
  }
  bizModels(out);
  if (pemTripod_) out.push_back({"pem_tripod", glm::translate(mat4(1), pemTripodPos_)});
}

// zamknięta brama placu stacji blokuje przejście (otwarta przepuszcza)
void Game::pushOutOfGates() {
  // wieże konkurencji: brama zawsze zamknięta (chyba że mamy tam kolokację – wtedy brama jest „nasza”, niżej)
  for (size_t i = 0; i < rivals_.size(); i++) {
    const RivalTower& r = rivals_[i];
    if (!rivalBuilt(r) || coloSiteOf(int(i)) >= 0) continue;
    float h = fenceSize(r.tower) * 0.5f;
    if (h <= 0) continue;
    float c = std::cos(r.rot), sn = std::sin(r.rot);
    vec2 d(walk_.pos.x - r.pos.x, walk_.pos.z - r.pos.z);
    float lx = d.x * c - d.y * sn, lz = d.x * sn + d.y * c;
    if (std::abs(lx) < 2.15f && std::abs(lz - h) < 0.35f) {
      lz = lz < h ? h - 0.35f : h + 0.35f;
      walk_.pos.x = r.pos.x + lx * c + lz * sn;
      walk_.pos.z = r.pos.z - lx * sn + lz * c;
    }
  }
  for (auto& s : sites_) {
    float h = fenceSize(s.tower) * 0.5f;
    if (h <= 0 || s.gateT > 0.6f || clock_.minutes < s.buildStart + (s.buildEnd - s.buildStart) * 0.5) continue;
    float c = std::cos(s.rot), sn = std::sin(s.rot);
    vec2 d(walk_.pos.x - s.pos.x, walk_.pos.z - s.pos.z);
    float lx = d.x * c - d.y * sn, lz = d.x * sn + d.y * c;
    if (std::abs(lx) < 2.15f && std::abs(lz - h) < 0.35f) {
      lz = lz < h ? h - 0.35f : h + 0.35f;
      walk_.pos.x = s.pos.x + lx * c + lz * sn;
      walk_.pos.z = s.pos.z - lx * sn + lz * c;
    }
  }
}

// zabezpieczenie dachu bloku: kto stoi na dachu, nie wypadnie za balustradę (np. ciągnięty kablem albo przy krawędzi)
void Game::keepOnRoof() {
  for (auto& s : sites_) {
    if (s.tower != "tower_roof6" || !s.built) continue;
    float c = std::cos(s.rot), sn = std::sin(s.rot);
    vec3 d = walk_.pos - s.pos;
    float lx = d.x * c - d.z * sn, lz = d.x * sn + d.z * c;
    bool nearRoof = std::abs(lx) < 25.f && std::abs(lz) < 8.5f;   // z zapasem: kolizja bloku wypycha ~7,2 m od osi
    // tylko gdy naprawdę spada (już pod poziomem dachu) – chodzenie po dachu i przy balustradzie zostaje nietknięte
    if (!nearRoof || walk_.pos.y > s.pos.y - 0.3f || walk_.pos.y < s.pos.y - 3.f) continue;
    // spada z krawędzi: wróć na dach, za balustradę
    if (std::getenv("ROOF_LOG")) LOG("keepOnRoof: y %.2f (dach %.2f), lokalnie %.2f %.2f", walk_.pos.y, s.pos.y, lx, lz);
    lx = std::clamp(lx, -22.f, 22.f);
    lz = std::clamp(lz, -5.f, 5.f);
    walk_.pos.x = s.pos.x + lx * c + lz * sn;
    walk_.pos.z = s.pos.z - lx * sn + lz * c;
    walk_.pos.y = s.pos.y + 0.03f;
    walk_.vel = vec3(0);
    walk_.onGround = true;
  }
}
