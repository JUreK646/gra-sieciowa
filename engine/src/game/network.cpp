// Sieć radiowa i ekonomia:
//  * zasięg: bilans łącza GSM 900 – moc nadajnika, zysk i charakterystyka anteny (poziom 65°, pion z tiltem),
//    tłumienie trasy Okumura-Hata z poprawką na otoczenie (miasto / wieś / las / pola), dyfrakcja na wzgórzach,
//    próg „dobrze w budynkach” (−72 dBm na zewnątrz) i „na zewnątrz” (−90 dBm),
//  * pojemność: TRX na sektor -> kanały rozmowne -> Erlang B (2% blokady) -> ilu abonentów obsłuży,
//  * klienci: rosną stopniowo (nasycenie rynku w Polsce w danym roku, udział nowego operatora, jakość sieci),
//  * finanse: abonamenty (ARPU) minus koszty (łącze E1, prąd, dzierżawy) liczone codziennie, podsumowanie co miesiąc.

#include "game/game.h"
#include <atomic>
#include <chrono>
#include <thread>
#include <cmath>
#include <functional>

namespace {
const char* SN[9] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};

// odsetek ludzi z telefonem komórkowym w Polsce (koniec roku)
float penetration(float year) {
  static const float Y[] = {1999, 2000, 2001, 2002, 2003, 2004, 2005, 2006, 2007, 2008, 2010, 2015, 2020, 2030};
  static const float P[] = {0.10f, 0.175f, 0.26f, 0.36f, 0.46f, 0.60f, 0.76f, 0.96f, 1.09f, 1.15f, 1.22f, 1.45f, 1.5f, 1.5f};
  for (int i = 0; i + 1 < 14; i++)
    if (year < Y[i + 1]) return P[i] + (P[i + 1] - P[i]) * std::clamp((year - Y[i]) / (Y[i + 1] - Y[i]), 0.f, 1.f);
  return 1.5f;
}
// średni miesięczny przychód z abonenta (zł)
float arpu(float year) { return std::max(38.f, 95.f - (year - 2000.f) * 4.5f); }

// Erlang B: prawdopodobieństwo blokady przy ruchu E i m kanałach
double erlangB(double E, int m) {
  double b = 1.0;
  for (int k = 1; k <= m; k++) b = E * b / (k + E * b);
  return b;
}
double erlangCapacity(int channels, double block = 0.02) {
  double lo = 0, hi = channels * 1.5;
  for (int i = 0; i < 40; i++) {
    double mid = (lo + hi) / 2;
    if (erlangB(mid, channels) > block) hi = mid; else lo = mid;
  }
  return lo;
}
float knifeEdge(float v) { return v <= -0.78f ? 0.f : 6.9f + 20.f * std::log10(std::sqrt((v - 0.1f) * (v - 0.1f) + 1.f) + v - 0.1f); }
}  // namespace

void Game::buildClutter() {
  const int N = CLUTTER_N;
  forest_.assign(N * N, 0.f);
  float cs = map_.size / N, half = map_.size * 0.5f;
  for (auto& g : map_.groups) {
    if (g.proto.rfind("tree", 0) != 0) continue;
    for (int k = 0; k < g.count; k++) {
      const float* d = &map_.instances[size_t(g.offset + k) * map_.instStride];
      int i = int((d[0] + half) / cs), j = int((d[2] + half) / cs);
      if (i >= 0 && j >= 0 && i < N && j < N) forest_[j * N + i] += 1.f;
    }
  }
  // gęstość -> 0..1 (las zwarty ≈ 1 drzewo na 40 m²)
  float area = cs * cs;
  for (auto& f : forest_) f = std::clamp(f * 40.f / area, 0.f, 1.f);
}

float Game::signalAt(vec2 p, int* bestSector) const { return signalFrom(radios_, p, bestSector); }

float Game::signalFrom(const std::vector<SectorRadio>& radios, vec2 p, int* bestSector) const {
  float best = -200.f;
  if (bestSector) *bestSector = -1;
  float half = map_.size * 0.5f;
  float rxG = map_.heightAt(p.x, p.y), rxH = rxG + 1.5f;
  // otoczenie odbiornika: 0 centrum miasta, 1 zabudowa podmiejska / wieś, 2 teren otwarty; las osobno
  int env = 2;
  for (auto& t : map_.towns) {
    float d = glm::length(p - vec2(t.position.x, t.position.z));
    if (d < t.radius) env = std::min(env, (t.kind == "miasto" && d < t.radius * 0.5f) ? 0 : 1);
  }
  float forest = 0;
  if (!forest_.empty()) {
    int i = std::clamp(int((p.x + half) / map_.size * CLUTTER_N), 0, CLUTTER_N - 1), j = std::clamp(int((p.y + half) / map_.size * CLUTTER_N), 0, CLUTTER_N - 1);
    forest = forest_[j * CLUTTER_N + i];
  }
  for (auto& s : radios) {
    vec2 d2 = p - vec2(s.pos.x, s.pos.z);
    float d = std::max(glm::length(d2), 20.f);
    // charakterystyka anteny: poziomo (szerokość wiązki) i pionowo (7°, pochylenie = tilt)
    float az = glm::radians(s.azimuth);
    vec2 dir(std::sin(az), -std::cos(az));
    float phi = glm::degrees(std::acos(std::clamp(glm::dot(d2 / d, dir), -1.f, 1.f)));
    float Ah = -std::min(12.f * (phi / s.hbw) * (phi / s.hbw), 25.f);
    float theta = glm::degrees(std::atan2(s.pos.y - rxH, d));
    float Av = -std::min(12.f * ((theta - s.tilt) / 7.f) * ((theta - s.tilt) / 7.f), 18.f);
    float A = std::max(Ah + Av, -28.f);
    // profil terenu: efektywna wysokość anteny i najgorsza przeszkoda (dyfrakcja na krawędzi)
    float lambda = 299.792458f / s.freq;
    float avgG = 0, vmax = -10.f;
    const int NS = 18;
    for (int i = 1; i < NS; i++) {
      float t = i / float(NS);
      vec2 q = vec2(s.pos.x, s.pos.z) + d2 * t;
      float g = map_.heightAt(q.x, q.y);
      avgG += g;
      float line = glm::mix(s.pos.y, rxH, t);
      float h = g + (t > 0.05f && t < 0.95f ? 4.f : 0.f) - line;
      float d1 = d * t, dd2 = d * (1 - t);
      vmax = std::max(vmax, h * std::sqrt(2.f * (d1 + dd2) / (lambda * d1 * dd2)));
    }
    avgG /= float(NS - 1);
    float hb = std::clamp(s.pos.y - avgG, 15.f, 200.f);
    float dkm = d / 1000.f, lf = std::log10(s.freq);
    // Okumura-Hata (do 1500 MHz) / COST-231 Hata (powyżej), odbiornik 1.5 m
    float L = (s.freq <= 1500.f ? 69.55f + 26.16f * lf : 46.3f + 33.9f * lf) - 13.82f * std::log10(hb) +
              (44.9f - 6.55f * std::log10(hb)) * std::log10(dkm);
    float sub = -2.f * std::pow(std::log10(s.freq / 28.f), 2.f) - 5.4f;               // podmiejskie
    float open = -4.78f * lf * lf + 18.33f * lf - 40.94f + 5.f;                       // pola (quasi-otwarty)
    float adj = env == 0 ? -1.f : env == 1 ? sub : open;
    adj = glm::mix(adj, std::max(adj, sub + 3.f), forest);                           // las tłumi jak zabudowa
    L += adj + knifeEdge(vmax);
    float pr = s.eirp + A - L;
    if (pr > best) {
      best = pr;
      if (bestSector) *bestSector = s.sector;
    }
  }
  return best;
}

void Game::finishCoverage(bool wait) {
  if (!sigJob_.valid()) return;
  if (!wait && sigJob_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
  sig_ = sigJob_.get();
  int in = 0, out = 0;
  for (float v : sig_) {
    in += v >= -72.f;
    out += v >= -90.f;
  }
  coverage_ = 100.f * in / float(SIG_N * SIG_N);
  coverageOut_ = 100.f * out / float(SIG_N * SIG_N);
}

void Game::updateCoverage() {
  const auto& S = map_.base.station;
  if (!S.valid) return;
  if (forest_.empty()) buildClutter();
  finishCoverage(false);   // mapa sygnału policzona w tle – podmieniamy, gdy gotowa
  if (coverageKey_ != -1 && frameNo_ % 6 != 0) return;   // stan sieci sprawdzamy co 6 klatek (zmiany wymuszają od razu)
  // aktywna stacja: toasty o włączonych sektorach (baza i stacje z działek)
  NetState ns = computeNetwork();
  std::string actId = activeStation_ < 0 ? std::string("base") : sites_[size_t(activeStation_)].id;
  {
    const std::set<int>& okA = pemOk_[actId];
    int mask = 0;
    for (auto& L : ns.layers)
      if (okA.count(L.sector * 10000 + L.band)) mask |= 1 << L.sector;
    for (int k = 0; k < ns.nSect; k++)
      if ((mask & (1 << k)) && !(towerWasOnAir_ & (1 << k))) {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "%s: sektor %s nadaje! %s, azymut %.0f°", siteName(actId).c_str(), SN[k], ns.sec[k].bands.c_str(), sectorAzimuth(k));
        toast(buf);
        if (firstOnAir_ < 0) firstOnAir_ = clock_.minutes;
      }
    towerWasOnAir_ = mask;
  }
  // warstwy radiowe bazy (sektor × pasmo) – tylko zatwierdzone pomiarem PEM (SI2PEM)
  radios_.clear();
  const std::set<int>& ok = pemOk_["base"];
  float cut = pemCut_.count("base") ? pemCut_["base"] : 0.f;
  int key = 7;
  for (auto r : (activeStation_ < 0 ? activeRadios() : baseStore_.radios)) {
    if (!ok.count(r.sector * 10000 + r.band) || bandOff(r.band)) continue;
    r.eirp -= cut;
    radios_.push_back(r);
    key = key * 31 + r.band / 100 + int(r.tilt) * 7 + int(r.eirp) + int(cut) * 3;
  }
  appendSiteRadios(key);
  if (!radios_.empty() && firstOnAir_ < 0) firstOnAir_ = clock_.minutes;
  if (key == coverageKey_) return;
  coverageKey_ = key;
  // Mapa sygnału (96 × 96 punktów × wszystkie nadajniki) trwa setki ms – liczy się w osobnym wątku i tylko wtedy,
  // gdy zmieniły się nadajniki. Przybyło mieszkańców? Wystarczy policzyć od nowa miejscowości (niżej).
  uint64_t rk = 1469598103934665603ull;
  auto mix = [&](float v) { rk = (rk ^ uint64_t(int64_t(std::lround(v * 20.f)))) * 1099511628211ull; };
  for (auto& r : radios_)
    for (float v : {r.pos.x, r.pos.y, r.pos.z, r.azimuth, r.tilt, r.hbw, r.eirp, r.freq}) mix(v);
  if (rk != sigKey_ || sig_.empty()) {
    finishCoverage(true);
    sigKey_ = rk;
    bool now = sig_.empty();   // pierwszy raz (start, wczytanie) – od razu
    sigJob_ = std::async(std::launch::async, [this, radios = radios_]() {
      const int N = SIG_N;
      std::vector<float> g(size_t(N) * N, -200.f);
      if (radios.empty()) return g;
      const float half = map_.size * 0.5f;
      const int T = std::clamp(int(std::thread::hardware_concurrency()) / 2, 1, 6);   // połowa rdzeni – gra ma działać płynnie
      std::atomic<int> row{0};
      auto work = [&]() {
        for (int j; (j = row++) < N;)
          for (int i = 0; i < N; i++)
            g[size_t(j) * N + i] = signalFrom(radios, vec2(-half + (i + 0.5f) * map_.size / N, -half + (j + 0.5f) * map_.size / N));
      };
      std::vector<std::thread> pool;
      for (int t = 1; t < T; t++) pool.emplace_back(work);
      work();
      for (auto& t : pool) t.join();
      return g;
    });
    if (now) finishCoverage(true);
  }
  coveredPop_ = 0;
  totalPop_ = 0;
  townServe_.assign(map_.towns.size(), {});
  townCov_.assign(map_.towns.size(), 0.f);
  for (size_t ti = 0; ti < map_.towns.size(); ti++) {
    const Town& t = map_.towns[ti];
    totalPop_ += t.population;
    if (radios_.empty()) continue;
    int ok = 0, n = 0;
    std::map<int, int> serve;   // sektor obsługujący (najsilniejszy sygnał) -> liczba punktów
    for (int a = 0; a < 7; a++) {
      vec2 q = vec2(t.position.x, t.position.z) + (a == 0 ? vec2(0) : vec2(std::cos(a * 1.047f), std::sin(a * 1.047f)) * t.radius * 0.6f);
      int bs = -1;
      if (signalAt(q, &bs) >= -72.f) {
        ok++;
        serve[bs]++;
      }
      n++;
    }
    float cov = t.population * float(ok) / float(n);
    coveredPop_ += cov;
    townCov_[ti] = cov;
    for (auto& [k, c] : serve) townServe_[ti].push_back({k, cov * float(c) / float(ok)});
  }
  LOG("Zasięg: w budynkach %.1f%%, na zewnątrz %.1f%%, ludność w zasięgu %.0f / %.0f, pojemność %d abonentów", coverage_, coverageOut_, coveredPop_,
      totalPop_, capacitySubs());
}

float Game::mimoGain(const std::string& tech, int mimo) {
  if (tech != "LTE" && tech != "NR") return 1.f;   // GSM / UMTS: drugi tor to tylko odbiór zbiorczy
  if (mimo >= 64) return 3.8f;
  if (mimo >= 32) return 3.2f;
  if (mimo >= 8) return 2.0f;
  if (mimo >= 4) return 1.6f;
  if (mimo >= 2) return 1.0f;
  return 0.6f;   // SISO (podłączony jeden jumper)
}

int Game::capacitySubs() const {
  double total = 0;
  for (auto& r : radios_) {
    double subs = 0;
    if (r.tech == "GSM") {
      int tch = r.trx * 8 - 2;               // 8 szczelin na TRX, 2 na sygnalizację
      subs += erlangCapacity(tch) / 0.025;   // 25 mErl na abonenta w godzinie szczytu
    } else if (r.tech == "UMTS") {
      subs += 700.0 * r.trx;                 // ~60 Erl mowy + dane na nośną
    } else if (r.tech == "NR") {
      subs += 4200.0 * r.trx * mimoGain(r.tech, r.mimo);   // 5G NR: 100 MHz w paśmie C (700 MHz: węższy kanał)
      if (r.band == 700) subs *= 0.35;
    } else {
      subs += 1800.0 * r.trx * mimoGain(r.tech, r.mimo);   // LTE: głównie dane, VoLTE; MIMO 4×4 / 8×8 – więcej
    }
    total += subs * r.capMul * specMul(r.band, r.trx);                // za wąska radiolinia ogranicza ruch stacji
  }
  return int(total);
}

// ------------------------------------------------------------------ łącze główne (NordaNet)

const std::vector<Game::CorePlan>& Game::corePlans() const {
  static const std::vector<CorePlan> v = {
      {"e1", "E1 – 2 Mbit/s", 2.f, 9800, 2000.f, 2013.f},
      {"e1x2", "2 × E1 – 4 Mbit/s", 4.f, 17500, 2000.f, 2013.f},
      {"e1x4", "4 × E1 – 8 Mbit/s", 8.f, 31000, 2000.f, 2013.f},
      {"e1x8", "8 × E1 – 16 Mbit/s", 16.f, 54000, 2000.f, 2013.f},
      {"e3", "E3 – 34 Mbit/s", 34.f, 82000, 2001.f, 2013.f},
      {"stm1", "STM-1 – 155 Mbit/s (światłowód)", 155.f, 98000, 2002.f, 2016.f},
      {"eth100", "Ethernet – 100 Mbit/s", 100.f, 22000, 2007.f, 2040.f},
      {"eth1g", "Ethernet – 1 Gbit/s", 1000.f, 26000, 2011.f, 2050.f},
      {"eth2g", "2 × Ethernet – 2 Gbit/s", 2000.f, 33000, 2012.f, 2024.f},
      {"eth4g", "4 × Ethernet – 4 Gbit/s", 4000.f, 42000, 2012.5f, 2026.f},
      {"eth10g", "Światłowód – 10 Gbit/s", 10000.f, 56000, 2013.f, 2050.f},
      {"eth20g", "2 × światłowód – 20 Gbit/s", 20000.f, 74000, 2014.f, 2050.f},
      {"eth40g", "Światłowód – 40 Gbit/s", 40000.f, 98000, 2016.f, 2050.f},
      {"eth100g", "Światłowód – 100 Gbit/s", 100000.f, 145000, 2019.f, 2050.f},
      {"eth400g", "Światłowód – 400 Gbit/s", 400000.f, 230000, 2024.f, 2050.f},
  };
  return v;
}

const Game::CorePlan* Game::corePlan(const std::string& id) const {
  for (auto& p : corePlans())
    if (p.id == id) return &p;
  return &corePlans().front();
}

float Game::coreTraffic(bool busyHour) const {   // komórki + domy na światłowodzie
  float v = mobileTraffic(busyHour);
  for (auto& n : ftth_) v += ftthMbps(n, busyHour);
  for (auto& b : biz_) v += bizMbps(b, busyHour);   // łącza dla firm
  return v;
}

float Game::mobileTraffic(bool busyHour) const {
  // rozmowy: 16 kbit/s na zajęty kanał (+25% sygnalizacja), dane: średnio na abonenta w godzinie szczytu – rosną z latami
  GameDate d = gameDate(clock_.minutes);
  float y = d.year + d.yday / 365.f;
  float prof = busyHour ? 1.f : trafficProfile(d.hourF);
  float erl = 0;
  for (auto& L : radioLoads()) erl += L.busyErl;
  bool umts = false, lte = false;
  for (auto& r : radios_) {
    umts |= r.tech == "UMTS";
    lte |= r.tech == "LTE" || r.tech == "NR";
  }
  // dane na abonenta w godzinie szczytu; z 3G / 4G korzysta tylko część klientów (telefony 3G na początku są rzadkie)
  float gprs = y < 2001.5f ? 0.05f : std::min(1.5f, 0.4f + (y - 2001.5f) * 0.3f);   // CSD, potem GPRS/EDGE
  float kbps = gprs;
  if (umts) {
    float share3g = std::clamp(0.04f + (y - 2002.f) * 0.07f, 0.04f, 0.75f);
    float k3 = std::min(60.f, 3.f + std::max(0.f, y - 2003.f) * 5.f);
    kbps = gprs * (1.f - share3g) + k3 * share3g;
  }
  if (lte) {
    float share4g = std::clamp(0.05f + (y - 2011.f) * 0.09f, 0.05f, 0.85f);
    float k4 = std::min(1200.f, 120.f + std::max(0.f, y - 2012.f) * 90.f);
    kbps = kbps * (1.f - share4g) + k4 * share4g;
  }
  bool nr = false;
  for (auto& r : radios_) nr |= r.tech == "NR";
  if (nr) {   // 5G: telefony 5G od ok. 2020, wideo w wysokiej rozdzielczości
    float share5g = std::clamp(0.05f + (y - 2021.f) * 0.1f, 0.05f, 0.8f);
    float k5 = std::min(6000.f, 2500.f + std::max(0.f, y - 2022.f) * 400.f);
    kbps = kbps * (1.f - share5g) + k5 * share5g;
  }
  return (erl * 0.016f * 1.25f + float(clients_) * kbps / 1000.f) * prof;
}

std::map<std::string, float> Game::siteTraffic(bool busyHour) const {
  // całkowity ruch rozdzielony na stacje według abonentów w ich sektorach; sektory LTE / 5G biorą większą część danych
  std::map<int, float> weight;
  for (auto& r : radios_) {
    float w = r.tech == "NR" ? 40.f : r.tech == "LTE" ? 12.f : r.tech == "UMTS" ? 3.f : 0.2f;
    weight[r.sector] = std::max(weight[r.sector], w);
  }
  std::map<std::string, float> out;
  float sum = 0;
  for (auto& L : radioLoads()) {
    float v = L.subs * weight[L.key];
    out[L.site] += v;
    sum += v;
  }
  const float total = mobileTraffic(busyHour);
  for (auto& [id, v] : out) v = sum > 0 ? v / sum * total : 0.f;
  for (auto& n : ftth_) out[n.from] += ftthMbps(n, busyHour) + ftthMbps(n, busyHour, true);   // domy: przez światłowód stacji, z której wychodzi sieć
  for (auto& b : biz_)
    if (b.state == 3) out[b.from] += bizMbps(b, busyHour);   // firmy: przez stację, z której idzie radiolinia
  return out;
}

void Game::orderCorePlan(const std::string& id) {
  const CorePlan* p = corePlan(id);
  if (!p || id == corePlan_) return;
  coreNext_ = id;
  coreSwitchAt_ = clock_.minutes + 3 * 1440.0;
  money_ -= 5000;
  monthCost_ += 5000;
  char b[320];
  std::snprintf(b, sizeof(b), "Przyjęliśmy zamówienie zmiany pakietu na „%s” (%s zł miesięcznie). Technik przełączy łącze w ciągu 3 dni. "
                "Opłata aktywacyjna 5 000 zł.", p->name.c_str(), std::to_string(p->price).c_str());
  mail("NordaNet – obsługa klienta biznesowego", "Zmiana pakietu łącza: " + p->name, b);
}

float Game::arpuNow() const {
  GameDate d = gameDate(clock_.minutes);
  float year = d.year + d.yday / 365.f;
  bool umts = false, lte = false;
  for (auto& r : radios_) {
    umts |= r.tech == "UMTS";
    lte |= r.tech == "LTE" || r.tech == "NR";
  }
  return arpu(year) + (umts ? std::clamp((year - 2003.f) * 3.f, 0.f, 12.f) : 0.f) + (lte ? std::clamp((year - 2012.f) * 4.f, 0.f, 22.f) : 0.f);
}

float Game::prepaidArpu() const {
  static const float M[3] = {0.85f, 1.f, 1.2f};   // tania / standardowa / droga
  return arpuNow() * 0.42f * M[std::clamp(prepaidPrice_, 0, 2)];
}

void Game::launchPrepaid() {
  if (prepaidState_ != 0 || money_ < 180000) return;
  money_ -= 180000;
  monthCost_ += 180000;
  prepaidState_ = 1;
  prepaidAt_ = clock_.minutes + 14 * 1440.0;
  mail("Teletronik – systemy billingowe", "Zamówienie: platforma na kartę",
       "Przyjęliśmy zamówienie platformy IN do naliczania kont na kartę (180 000 zł: system, karty SIM, startery, dystrybucja do kiosków). "
       "Wdrożenie potrwa 14 dni – potem Twoi klienci będą mogli kupować startery i doładowania.");
}

float Game::trafficProfile(float h) const {
  // ruch w ciągu doby względem godziny szczytu (rozmowy: szczyt 17–20, noc prawie pusto)
  static const float P[24] = {0.12f, 0.07f, 0.05f, 0.04f, 0.04f, 0.06f, 0.15f, 0.35f, 0.55f, 0.65f, 0.7f, 0.72f,
                              0.74f, 0.72f, 0.7f, 0.72f, 0.8f, 0.92f, 1.0f, 0.97f, 0.85f, 0.65f, 0.42f, 0.22f};
  int a = int(std::floor(h)) % 24, b = (a + 1) % 24;
  float t = h - std::floor(h);
  return P[a] + (P[b] - P[a]) * t;
}

std::map<std::string, Game::LinkJam> Game::linkJams() const {
  // ruch każdej stacji obciąża wszystkie radiolinie na jej drodze do bazy; stację dławi najgorsza z nich. Stacja z dwiema radioliniami
  // dzieli ruch proporcjonalnie do przepustowości, więc obie są zajęte tak samo – liczy się suma.
  std::map<std::string, float> sum;
  std::function<void(const Site&, float, int)> push = [&](const Site& t, float v, int hop) {
    sum[t.id] += v;
    if (hop >= 5) return;
    const auto ls = linksOf(t);
    float cap = 0;
    for (auto& r : ls) cap += r.l->capMbps;
    for (auto& r : ls)
      if (const Site* n = findSite(r.to); n && n->hasLink()) push(*n, v * r.l->capMbps / cap, hop + 1);
  };
  const auto traffic = siteTraffic(true);
  for (auto& s : sites_) {
    auto it = traffic.find(s.id);
    if (it != traffic.end() && s.hasLink()) push(s, it->second, 0);
  }
  std::function<LinkJam(const Site&, int)> worst = [&](const Site& t, int hop) {
    LinkJam J;
    const auto ls = linksOf(t);
    float cap = 0;
    for (auto& r : ls) cap += r.l->capMbps;
    if (cap <= 0) return J;
    float far = 0, top = 0;   // dalsza droga: średnia ważona obu kierunków
    std::string at;
    if (hop < 5)
      for (auto& r : ls)
        if (const Site* n = findSite(r.to)) {
          const LinkJam q = worst(*n, hop + 1);
          far += q.busy * r.l->capMbps / cap;
          if (q.busy > top) top = q.busy, at = q.at;
        }
    J.busy = sum[t.id] / cap, J.at = t.id;
    if (far > J.busy) J.busy = far, J.at = at;
    return J;
  };
  std::map<std::string, LinkJam> out;
  for (auto& s : sites_)
    if (s.built && s.hasLink()) out[s.id] = worst(s, 0);
  return out;
}

std::vector<Game::SectorLoad> Game::sectorLoads() const {
  auto out = radioLoads();
  const auto jams = linkJams();
  const float prof = trafficProfile(gameDate(clock_.minutes).hourF);
  for (auto& L : out) {
    auto it = jams.find(L.site);
    if (it == jams.end() || it->second.busy <= 1.f) continue;
    const float u = it->second.busy, now = u * prof;
    if (u > L.loadBusy) L.loadBusy = u, L.jam = it->second.at;
    if (now > 1.f) {   // część ruchu nie przechodzi przez radiolinię
      L.loadNow = std::max(L.loadNow, now);
      L.block = std::max(L.block, 1.f - 1.f / now);
    }
  }
  return out;
}

std::vector<Game::SectorLoad> Game::radioLoads() const {
  // abonenci rozłożeni po sektorach jak mieszkańcy w zasięgu (najsilniejszy sygnał), ruch 25 mErl w godzinie szczytu
  std::map<int, SectorLoad> m;
  for (auto& r : radios_) {
    SectorLoad& L = m[r.sector];
    L.key = r.sector;
    int idx = r.sector / 10 - 1;
    L.site = idx < 0 ? std::string("base") : idx < int(sites_.size()) ? sites_[size_t(idx)].id : "?";
    L.sector = r.sector % 10;
    if (r.tech == "GSM") L.ch += int(float(r.trx * 8 - 2) * r.capMul * specMul(r.band, r.trx));
    else L.capErl += (r.tech == "UMTS" ? 28.f : r.tech == "NR" ? (r.band == 700 ? 60.f : 165.f) : 70.f) * r.trx * r.capMul * mimoGain(r.tech, r.mimo) * specMul(r.band);
  }
  for (auto& [k, L] : m) L.capErl += float(erlangCapacity(L.ch));
  float share = coveredPop_ > 1.f ? float(clients_) / coveredPop_ : 0.f;
  for (auto& ts : townServe_)
    for (auto& [k, pop] : ts)
      if (m.count(k)) m[k].subs += pop * share;
  GameDate d = gameDate(clock_.minutes);
  float prof = trafficProfile(d.hourF);
  std::vector<SectorLoad> out;
  for (auto& [k, L] : m) {
    L.busyErl = L.subs * 0.025f;
    L.loadBusy = L.capErl > 0 ? L.busyErl / L.capErl : (L.busyErl > 0 ? 9.f : 0.f);
    L.loadNow = L.loadBusy * prof;
    L.block = L.ch > 0 ? float(erlangB(L.busyErl * prof, L.ch)) : (L.loadNow > 1.f ? 1.f - 1.f / L.loadNow : 0.f);
    out.push_back(L);
  }
  return out;
}

void Game::updateGrowth() {
  // nowe domy pojawiają się z datą; mieszkańców przybywa (zasięg i klienci liczone od nowa)
  const auto& G = map_.base.station.growth;
  if (G.size() != growth_.size()) return;
  GameDate d = gameDate(clock_.minutes);
  float year = d.year + d.yday / 365.f;
  int count = 0;
  // miejscowości rosną: mieszkańców przybywa ~2% rocznie (do +60%), nowe domy powstają 3× szybciej niż w planie mapy
  float grow = std::clamp(1.f + 0.02f * (year - 2000.f), 1.f, 1.6f);
  std::vector<int> pop;
  for (int b : townBasePop_) pop.push_back(int(float(b) * grow));
  std::map<std::string, int> fresh;
  for (size_t i = 0; i < G.size(); i++) {
    bool want = 2000.f + (G[i].year - 2000.f) / 3.f <= year;
    GrowthState& s = growth_[i];
    if (want && s.blocked < 0) {   // dom nie wyrośnie na placu stacji ani pod wieżą konkurencji
      const vec2 q(G[i].pos.x, G[i].pos.z);
      const float r = G[i].proto == "block" ? 30.f : 16.f;
      s.blocked = 0;
      for (auto& p : plots_) s.blocked |= p.kind != "dach" && glm::length(q - vec2(p.pos.x, p.pos.z)) < r;
      for (auto& t : rivals_) s.blocked |= !noRivals_ && t.placed && glm::length(q - vec2(t.pos.x, t.pos.z)) < r;
    }
    if (s.blocked == 1) want = false;
    if (want != s.shown) {
      renderer_.objects.setInstanceScaleAt(G[i].proto, vec2(G[i].pos.x, G[i].pos.z), want ? s.scale : 0.f);
      s.shown = want;
      if (want && grownCount_ >= 0) fresh[G[i].town]++;
    }
    if (want && !s.collider) {
      auto mi = map_.meshes.find(G[i].proto);
      if (mi != map_.meshes.end()) wq_.addBuilding(mi->second, G[i].pos.x, s.y, G[i].pos.z, s.rot, s.scale);
      s.collider = true;
    }
    if (want) {
      count++;
      for (size_t t = 0; t < map_.towns.size(); t++)
        if (map_.towns[t].name == G[i].town) pop[t] += int(G[i].pop);
    }
  }
  int month = int(year * 12.f);
  if (count != grownCount_ || month != growthMonth_) {
    growthMonth_ = month;
    for (size_t t = 0; t < map_.towns.size() && t < pop.size(); t++) map_.towns[t].population = pop[t];
    if (grownCount_ >= 0)
      for (auto& [town, n] : fresh)
        toast(town + ": " + std::to_string(n) + (n == 1 ? " nowy dom" : n < 5 ? " nowe domy" : " nowych domów") + " – przybywa mieszkańców");
    grownCount_ = count;
    coverageKey_ = -1;   // ludność w zasięgu liczona od nowa
  }
}

void Game::dailyEconomy() {
  GameDate d = gameDate(clock_.minutes);
  float yearNow = d.year + d.yday / 365.f;
  // --- klienci: przybywają co godzinę gry (nie skokami raz na dobę)
  long hour = long(clock_.minutes / 60.0);
  if (lastHour_ < 0) lastHour_ = hour;
  int cap = capacitySubs();
  int steps = int(std::min<long>(hour - lastHour_, 24 * 400));
  lastHour_ = hour;
  updateAwareness(float(steps));
  // konkurencja w zasięgu: w miejscowościach bez innych sieci zdobywamy więcej nowych umów
  {
    std::vector<int> rv = rivalsInTowns();
    float num = 0, den = 0;
    for (size_t i = 0; i < townCov_.size() && i < rv.size(); i++) {
      static const float M[] = {1.3f, 1.05f, 0.9f, 0.8f, 0.72f};
      num += townCov_[i] * M[std::min(rv[i], 4)];
      den += townCov_[i];
    }
    compFactor_ = den > 0 ? num / den : 1.f;
  }
  // przeciążone sektory (w godzinie szczytu) – blokady połączeń, część klientów odchodzi
  float overSubs = 0;
  if (steps > 0) {
    for (auto& L : sectorLoads())
      if (L.loadBusy > 1.f) overSubs += L.subs * (1.f - 1.f / L.loadBusy);
    // łącze główne za wąskie: w godzinie szczytu część ruchu nie przechodzi – klienci narzekają i odchodzą
    float ct = coreTraffic(true), cap = corePlan(corePlan_)->mbps;
    if (ct > cap) overSubs += float(clients_) * (1.f - cap / ct);
  }
  // oferta na kartę: wdrożenie, poziom cen
  if (prepaidState_ == 1 && clock_.minutes >= prepaidAt_) {
    prepaidState_ = 2;
    mail("Teletronik – systemy billingowe", "Oferta na kartę uruchomiona",
         "Platforma IN do naliczania doładowań działa, startery z Twoją siecią są już w kioskach i na stacjach paliw. Klienci "
         "bez umowy mogą od dziś korzystać z Twojej sieci.");
    addNews((opName_ == "Twój operator" ? std::string("Nowy operator") : opName_) + " rusza z ofertą na kartę",
            "Startery nowej sieci pojawiły się w kioskach. Bez umowy, bez zaświadczeń o dochodach – doładowania od 25 zł. "
            "Analitycy spodziewają się szybkiego przyrostu klientów, choć przychód z jednej karty jest wyraźnie niższy niż z abonamentu.");
  }
  bool pre = prepaidState_ == 2;
  static const float PRE_MARKET[3] = {1.45f, 1.35f, 1.22f}, PRE_SHARE[3] = {0.55f, 0.44f, 0.3f};   // część nowych umów na kartę: nowi klienci + część „przejętych” z abonamentu
  for (int k = 0; k < steps; k++) {
    float before = clientsF_;
    float share = 0.f;
    if (firstOnAir_ >= 0) {
      // nowy operator zdobywa rynek stale: ~13% po roku, ~28% po 5 latach, ~34% po 10 latach (udział w nowych umowach)
      float months = float((clock_.minutes - firstOnAir_) / 43800.0);
      share = 0.05f + 0.30f * (1.f - std::exp(-months / 40.f));
    }
    // reklama: rozpoznawalność marki zwiększa udział w nowych umowach i przyspiesza przyrost
    share = std::min(share * (1.f + 1.2f * awareness_) * compFactor_ * (pre ? PRE_MARKET[prepaidPrice_] : 1.f), 0.7f);
    float potential = coveredPop_ * penetration(yearNow) * share;
    float growth = (potential - clientsF_) * (0.013f * (1.f + 2.5f * awareness_) / 24.f) * officeGrowth();   // stała czasowa ~2,5 miesiąca (krócej z reklamą)
    if (growth > 0) growth = std::max(growth, potential > clientsF_ + 1.f ? 0.04f : 0.f);   // choć trochę nowych umów co godzinę
    clientsF_ = std::max(0.f, clientsF_ + growth);
    if (cap > 0 && (clientsF_ > cap || overSubs > 1.f)) {
      float ex = std::max(clientsF_ - float(cap), overSubs);
      clientsF_ -= ex * (0.04f / 24.f);   // przeciążona sieć: blokady, odejścia
      blocked_ = true;
    } else {
      blocked_ = false;
    }
    if (cap == 0) clientsF_ *= std::pow(0.97f, 1.f / 24.f);   // sieć nie działa – klienci odchodzą
    // klienci na kartę: część nowych umów, odejścia proporcjonalnie, do tego większa rotacja (~2% miesięcznie)
    if (pre && growth > 0) prepaidF_ += growth * PRE_SHARE[prepaidPrice_];
    if (clientsF_ < before && before > 0) prepaidF_ *= clientsF_ / before;
    if (prepaidF_ > 0) {
      float churn = prepaidF_ * (0.02f / 720.f);
      prepaidF_ -= churn;
      clientsF_ -= churn;
    }
    prepaidF_ = std::clamp(prepaidF_, 0.f, clientsF_);
  }
  if (steps > 0) ftthHours(float(steps), yearNow), bizHours(float(steps));
  clients_ = int(clientsF_);
  long day = long(clock_.minutes / 1440.0);
  if (lastDay_ < 0) lastDay_ = day;
  while (lastDay_ < day) {
    lastDay_++;
    float year = yearNow;
    // --- pieniądze
    bool umts = false, lte = false;
    for (auto& r : radios_) {
      umts |= r.tech == "UMTS";
      lte |= r.tech == "LTE" || r.tech == "NR";
    }
    float bonus = (umts ? std::clamp((year - 2003.f) * 3.f, 0.f, 12.f) : 0.f) + (lte ? std::clamp((year - 2012.f) * 4.f, 0.f, 22.f) : 0.f);
    float post = std::max(0.f, float(clients_) - prepaidF_);
    float income = post * (arpu(year) + bonus) / 30.4f + prepaidF_ * prepaidArpu() / 30.4f + tenantRentMonth() / 30.4f;   // abonament + karta + kolokacja
    income += float(ftthSubs()) * ftthArpu(year) / 30.4f;              // internet światłowodowy do domów
    income += hurtMonth() / 30.4f;                                     // hurt: inni operatorzy na naszym światłowodzie
    income += bizMonth() / 30.4f;                                      // łącza dla firm
    float cost = bizFees() / 30.4f;                                    // ich częstotliwości i prąd
    for (auto& n : ftth_) cost += (n.fee + (n.done > 0 ? 180.f : 0.f)) / 30.4f;   // słupy, prąd centralki OLT
    cost += float(corePlan(corePlan_)->price) / 30.4f;                // łącze główne od NordaNet (pakiet)
    if (computeNetwork().psuAC) cost += 450.f / 30.4f;               // prąd stacji (~1.8 kW)
    for (auto& pl : leasedPlots_) cost += pl.rent / 30.4f;          // dzierżawy działek
    for (auto& st : sites_) {
      if (!st.built) continue;
      bool radio = false;
      for (auto& sc : st.sec) radio |= !sc.rru.empty() || !sc.rru2.empty();
      if (radio || st.hasLink()) cost += 450.f / 30.4f;          // prąd stacji
      for (auto& r : linksOf(st)) cost += r.l->feeMonth / 30.4f;   // opłata UKE za radiolinię
      if (!st.fib.model.empty()) cost += fiberFee(st.fib) / 30.4f;  // słupy i pas drogowy
      if (st.rival >= 0) cost += st.coloRent / 30.4f;                          // czynsz za miejsce na wieży konkurencji
    }
    cost += officeCostMonth() / 30.4f;                                // utrzymanie siedziby
    cost += staffWagesMonth() / 30.4f;                                // pensje monterów (z ZUS pracodawcy)
    money_ += income - cost;
    monthIncome_ += income;
    monthCost_ += cost;
    GameDate nd = gameDate(double(lastDay_) * 1440.0);
    if (coreSwitchAt_ > 0 && clock_.minutes >= coreSwitchAt_) {
      corePlan_ = coreNext_;
      coreSwitchAt_ = -1;
      coreWarned_ = false;
      mail("NordaNet – obsługa klienta biznesowego", "Łącze przełączone: " + corePlan(corePlan_)->name,
           "Nowy pakiet działa. Przepływność łącza głównego: " + corePlan(corePlan_)->name + ".");
    }
    {
      float ct = coreTraffic(true), cap = corePlan(corePlan_)->mbps;
      if (ct > cap * 0.85f && !coreWarned_) {
        coreWarned_ = true;
        char b[420];
        std::snprintf(b, sizeof(b), "Ruch przez łącze główne w godzinie szczytu: %.2f Mbit/s przy przepływności %s (%.0f%%). %s Wykup większy pakiet "
                      "w programie Finanse (sekcja „Łącze główne NordaNet”).",
                      ct, corePlan(corePlan_)->name.c_str(), ct / cap * 100.f,
                      ct > cap ? "Łącze jest przeciążone – połączenia i transmisja danych są tracone, klienci odchodzą." : "Zbliża się granica przepływności.");
        mail("Centrum Zarządzania Siecią", "Łącze główne bazy prawie pełne", b);
      } else if (ct < cap * 0.6f) {
        coreWarned_ = false;
      }
    }
    // radiolinie: ruch własny stacji i tranzyt ze stacji położonych dalej
    for (auto& s : sites_) {
      if (!s.built || !s.hasLink()) continue;
      const LinkUse u = linkUse(s);
      if (u.cap <= 0) continue;
      if (u.busy > u.cap * 0.85f && !linkWarned_.count(s.id)) {
        linkWarned_.insert(s.id);
        char b[720];
        std::snprintf(b, sizeof(b), "Przez %s stacji %s idzie w godzinie szczytu %s Mbit/s przy przepustowości %s Mbit/s (%.0f%%)%s. %s "
                      "%s",
                      linkWord(s, true).c_str(), siteName(s.id).c_str(), mbpsText(u.busy).c_str(), mbpsText(u.cap).c_str(), u.busy / u.cap * 100.f,
                      u.via ? (", w tym tranzyt z " + std::to_string(u.via) + " stacji").c_str() : "",
                      u.busy > u.cap ? "Łącze jest zapchane – zwalniają wszystkie stacje, które idą tędy, i klienci odchodzą."
                                     : "Zbliża się granica przepustowości.",
                      s.fib.model.empty() ? "Wymień radiolinię na szybszą, dołóż drugą w programie Stacje albo zleć monterom światłowód (Kadry → Światłowód)."
                                          : "Zamów szybsze wkładki do światłowodu (Kadry → Światłowód) albo poprowadź część stacji inną drogą.");
        mail("Centrum Zarządzania Siecią", std::string(u.busy > u.cap ? "Zapchane łącze: " : "Łącze prawie pełne: ") + siteName(s.id), b);
      } else if (u.busy < u.cap * 0.6f) {
        linkWarned_.erase(s.id);
      }
    }
    for (auto& L : sectorLoads())
      if (!L.jam.empty()) continue;   // winna jest radiolinia (osobna wiadomość), nie sektor
      else if (L.loadBusy > 0.85f && !overloadWarned_.count(L.key)) {
        overloadWarned_.insert(L.key);
        static const char* SNM[9] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};
        char b[400];
        std::snprintf(b, sizeof(b), "Sektor %s stacji %s w godzinie szczytu jest obciążony w %.0f%% (ok. %.0f abonentów, %.1f Erl przy pojemności %.1f Erl). "
                      "%s Dołóż TRX/RRU w drugim paśmie albo postaw kolejną stację w pobliżu.",
                      SNM[L.sector % 9], siteName(L.site).c_str(), L.loadBusy * 100.f, L.subs, L.busyErl, L.capErl,
                      L.loadBusy > 1.f ? "Część połączeń jest blokowana i klienci zaczynają odchodzić." : "Wkrótce zabraknie kanałów.");
        mail("Centrum Zarządzania Siecią", "Obciążenie sieci: " + siteName(L.site) + ", sektor " + SNM[L.sector % 9], b);
      } else if (L.loadBusy < 0.6f) {
        overloadWarned_.erase(L.key);
      }
    if (nd.day == 1) {
      char buf[160];
      std::snprintf(buf, sizeof(buf), "Rozliczenie miesiąca: przychód %.0f zł, koszty %.0f zł, wynik %+.0f zł", monthIncome_, monthCost_, monthIncome_ - monthCost_);
      ledger_.push_back({clock_.minutes, buf, monthIncome_ - monthCost_});
      toast(buf);
      monthIncome_ = monthCost_ = 0;
      payLoanInstallments();   // raty kredytów 1. dnia miesiąca (wchodzą w koszty nowego miesiąca)
      if (money_ < 0) money_ *= 1.0 + 0.24 / 12.0;   // odsetki od debetu
    }
  }
}
