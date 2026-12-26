// Konkurencja, wiadomości i kolokacja.
// - Trzech operatorów (od 2007 r. czwarty) stawia z czasem własne wieże przy miejscowościach – widać je na mapie,
//   a ich obecność zmniejsza nasz udział w nowych umowach (w miejscowości bez konkurencji zdobywamy więcej klientów).
// - Program „Wiadomości”: wydarzenia z branży (oś czasu) i z gry (nowe stacje konkurencji, umowy kolokacji, nasze wyniki).
// - Kolokacja: operatorzy proszą o miejsce na naszych wieżach; po akceptacji przyjeżdża ich ekipa, stawia własną szafę
//   na placu i anteny niżej na wieży, a my dostajemy czynsz co miesiąc (i jednorazową opłatę).

#include "game/game.h"
#include "core/audio.h"
#include <algorithm>
#include <cmath>

namespace {
float yearNow(double minutes) {
  GameDate d = gameDate(minutes);
  return d.year + d.yday / 365.f;
}
mat4 frameOf(vec3 p, float rot) { return glm::rotate(glm::translate(mat4(1), p), rot, vec3(0, 1, 0)); }
vec3 xf(const mat4& m, vec3 p) { return vec3(m * vec4(p, 1)); }
uint32_t hashStr(const std::string& s) {
  uint32_t h = 2166136261u;
  for (char c : s) h = (h ^ uint8_t(c)) * 16777619u;
  return h;
}
std::string zl(double v) {
  char b[48];
  std::snprintf(b, sizeof(b), "%.0f", std::abs(v));
  std::string s = b, o;
  int n = int(s.size());
  for (int i = 0; i < n; i++) {
    o += s[size_t(i)];
    int left = n - i - 1;
    if (left > 0 && left % 3 == 0) o += "\xC2\xA0";
  }
  return o + " zł";
}
}  // namespace

// ------------------------------------------------------------------ operatorzy konkurencji

const std::vector<Game::RivalOp>& Game::rivalOps() const {
  static const std::vector<RivalOp> v = {
      {"Polfon", "ant_k742215", 1996.f, vec4(0.86f, 0.14f, 0.14f, 1)},
      {"Telwira", "ant_k739630", 1997.f, vec4(0.15f, 0.38f, 0.86f, 1)},
      {"Centra GSM", "ant_hw_asi4518", 1999.f, vec4(0.95f, 0.55f, 0.1f, 1)},
      {"Fala Mobile", "ant_k80010665", 2007.f, vec4(0.55f, 0.22f, 0.78f, 1)},
  };
  return v;
}

int Game::townOf(vec2 p) const {
  int best = -1;
  float bd = 1e9f;
  for (size_t i = 0; i < map_.towns.size(); i++) {
    const Town& t = map_.towns[i];
    float d = glm::length(p - vec2(t.position.x, t.position.z));
    if (d < t.radius * 1.6f + 150.f && d < bd) {
      bd = d;
      best = int(i);
    }
  }
  return best;
}

void Game::initRivals() {
  rivals_.clear();
  // kto i kiedy stawia stację w danej miejscowości (rok z ułamkiem)
  struct Plan { std::string town; std::vector<std::pair<int, float>> ops; };
  std::vector<Plan> PLAN = {
      {"Radomierz", {{0, 1997.0f}, {1, 1998.0f}, {2, 1999.5f}, {3, 2007.4f}}},
      {"Dębowa Wola", {{0, 2000.7f}, {1, 2002.0f}, {3, 2009.0f}}},
      {"Lipnica", {{1, 2001.4f}, {0, 2003.0f}, {2, 2006.0f}}},
      {"Kamionka", {{0, 2001.1f}, {2, 2004.0f}}},
      {"Brzezie", {{1, 2002.5f}, {0, 2004.5f}, {3, 2011.0f}}},
      {"Górki", {{0, 2005.0f}, {1, 2006.5f}}},
      {"Sosnówka", {{2, 2003.5f}, {0, 2008.0f}}},
      {"Zalesie", {{1, 2004.0f}, {3, 2012.0f}}},
  };
  const bool first = mapId_ == "map01";   // pierwsza mapa ma ręczny plan (starsze zapisy)
  if (!first) {
    PLAN.clear();
    int v = 0;
    for (auto& t : map_.towns) {
      float k = float(hashStr(t.name) % 100) / 100.f;
      if (&t == map_.mainCity()) PLAN.push_back({t.name, {{0, 1997.0f}, {1, 1998.0f}, {2, 1999.5f}, {3, 2007.4f}}});
      else if (t.kind == "miasto") PLAN.push_back({t.name, {{0, 1998.8f}, {1, 2000.7f + k}, {2, 2002.8f + k}, {3, 2009.2f}}});
      else {
        Plan p{t.name, {{v % 3, 2000.8f + 0.35f * float(v) + k}, {(v + 1) % 3, 2003.2f + 0.3f * float(v) + k}}};
        if (v % 3 == 0) p.ops.push_back({3, 2009.5f + 0.5f * float(v)});
        PLAN.push_back(p);
        v++;
      }
    }
  }
  vec2 base(map_.base.position.x, map_.base.position.z);
  for (const Plan& pl : PLAN) {
    int ti = -1;
    for (size_t i = 0; i < map_.towns.size(); i++)
      if (map_.towns[i].name == pl.town) ti = int(i);
    if (ti < 0) continue;
    const Town& t = map_.towns[size_t(ti)];
    bool city = t.kind == "miasto";
    for (auto [op, year] : pl.ops) {
      RivalTower r;
      r.op = op;
      r.town = ti;
      r.year = year;
      r.tower = city ? (op == 0 ? "tower_beton42" : op == 1 ? "tower_tube36" : op == 2 ? "tower_slim45" : "tower_monopole30")
                     : (op == 0 ? "tower_slim54" : op == 1 ? "tower_slim45" : op == 2 ? "tower_beton42" : "tower_lattice30");
      auto it = map_.base.station.towers.find(r.tower);
      if (it == map_.base.station.towers.end()) continue;
      float h = fenceSize(r.tower) * 0.5f;
      // miejsce: skraj miejscowości, płasko, z dala od dróg, domów, drzew, wody, naszych działek i innych wież
      uint32_t hs = hashStr(pl.town + std::to_string(op));
      float a0 = float(hs % 628) / 100.f;
      for (int k = 0; k < 64 && !r.placed; k++) {
        float a = a0 + k * 0.53f, rr = t.radius * (0.8f + 0.18f * float(k % 5));
        vec2 q = vec2(t.position.x, t.position.z) + vec2(std::cos(a), std::sin(a)) * rr;
        if (!map_.inside(q.x, q.y, 90)) continue;
        if (glm::length(q - base) < 180.f) continue;
        if (!first && nearFuture(q, h + 14.f)) continue;   // tędy pójdzie droga albo stanie dom
        bool bad = false;
        for (auto& o : rivals_)
          if (o.placed && glm::length(q - vec2(o.pos.x, o.pos.z)) < 70.f) bad = true;
        for (auto& p : plots_)
          if (glm::length(q - vec2(p.pos.x, p.pos.z)) < 45.f) bad = true;
        if (bad) continue;
        float hmin = 1e9f, hmax = -1e9f;
        for (int gx = -1; gx <= 1 && !bad; gx++)
          for (int gz = -1; gz <= 1 && !bad; gz++) {
            vec2 c = q + vec2(gx, gz) * (h + 1.f);
            float hh = map_.heightAt(c.x, c.y);
            hmin = std::min(hmin, hh);
            hmax = std::max(hmax, hh);
            for (float lv : map_.waterLevels)
              if (hh < lv + 0.6f) bad = true;
          }
        if (bad || hmax - hmin > 2.2f) continue;
        for (float gx = -h - 3.f; gx <= h + 3.f && !bad; gx += 1.5f)
          for (float gz = -h - 3.f; gz <= h + 3.f && !bad; gz += 1.5f) {
            vec2 c = q + vec2(gx, gz);
            bool onRoad;
            wq_.roadHeight(c.x, c.y, onRoad);
            if (onRoad) bad = true;
            if (std::abs(gx) <= h + 1.f && std::abs(gz) <= h + 1.f) {
              vec2 m = wq_.collide(c, 0.4f, map_.heightAt(c.x, c.y) + 0.1f);
              if (glm::length(m - c) > 0.01f) bad = true;
            }
          }
        if (bad) continue;
        r.pos = vec3(q.x, map_.heightAt(q.x, q.y), q.y);
        vec2 toTown = vec2(t.position.x, t.position.z) - q;
        r.rot = std::atan2(toTown.x, toTown.y);   // brama w stronę miejscowości
        r.pos.y = yardTop(r.pos, r.rot, r.tower);   // plac na zboczu: na nasypie
        r.placed = true;
      }
      if (r.placed) rivals_.push_back(r);
    }
  }
  int n = 0;
  for (auto& r : rivals_) n += r.placed;
  LOG("Konkurencja: %d wież w planie", n);
  if (std::getenv("RIVAL_LOG"))
    for (auto& r : rivals_)
      LOG("  %s: %s %.0f %.0f (%s, od %.1f)", rivalOps()[size_t(r.op)].name.c_str(), map_.towns[size_t(r.town)].name.c_str(), r.pos.x, r.pos.z,
          r.tower.c_str(), r.year);
}

bool Game::rivalBuilt(const RivalTower& r) const { return !noRivals_ && r.placed && yearNow(clock_.minutes) >= r.year; }

void Game::addYardColliders(vec3 pos, float rot, const std::string& tower, bool gateClosed) {
  auto it = map_.base.station.towers.find(tower);
  if (it == map_.base.station.towers.end()) return;
  const TowerType& T = it->second;
  float c = std::cos(rot), sn = std::sin(rot);
  auto W = [&](float lx, float lz) { return vec2(pos.x + lx * c + lz * sn, pos.z - lx * sn + lz * c); };
  float h = fenceSize(tower) * 0.5f;
  if (h > 0) {
    float drop = 0;
    yardTop(pos, rot, tower, &drop);
    renderer_.terrain.clearGrass(vec2(pos.x, pos.z), h * 1.05f + drop * 1.25f);
    wq_.addFloor(vec2(pos.x, pos.z), vec2(h, h), rot, pos.y + 0.06f, std::max(2.5f, drop * 1.25f + 0.3f));
    float top = pos.y + 2.4f;
    if (gateClosed) wq_.addWall(W(-h, h), W(h, h), 0.06f, top);
    else {
      wq_.addWall(W(-h, h), W(-2.1f, h), 0.06f, top);
      wq_.addWall(W(2.1f, h), W(h, h), 0.06f, top);
    }
    wq_.addWall(W(h, h), W(h, -h), 0.06f, top);
    wq_.addWall(W(h, -h), W(-h, -h), 0.06f, top);
    wq_.addWall(W(-h, -h), W(-h, h), 0.06f, top);
  }
  if (T.legs <= 1) {
    wq_.addPost(pos.x, pos.z, T.legs == 1 ? T.radiusAt(0.5f) + 0.1f : 0.3f);
    return;
  }
  for (int i = 0; i < T.legs; i++) {
    float a = 6.2831853f * i / T.legs + (T.legs == 4 ? 0.7853982f : 1.5707963f);
    vec3 l(T.legR * std::cos(a), 0, -T.legR * std::sin(a));
    vec2 w = W(l.x, l.z);
    wq_.addPost(w.x, w.y, 0.75f);
  }
}

void Game::updateRivals() {
  for (size_t i = 0; i < rivals_.size(); i++) {
    const RivalTower& r = rivals_[i];
    if (!rivalBuilt(r)) continue;
    if (!rivalColl_.count(int(i))) {
      rivalColl_.insert(int(i));
      addYardColliders(r.pos, r.rot, r.tower, false);   // brama: otwór w płocie, zamknięta dynamicznie (pushOutOfGates)
      auto it = map_.base.station.towers.find(r.tower);
      if (it != map_.base.station.towers.end()) {
        vec3 cw = xf(frameOf(r.pos, r.rot), it->second.cab);
        wq_.addPost(cw.x, cw.z, 0.75f);
      }
    }
    std::string nid = "rival" + std::to_string(i);
    if (!newsSeen_.count(nid)) {
      newsSeen_.insert(nid);
      // stacje sprzed startu gry po prostu stoją; nowe – wiadomość
      if (r.year > 2000.16f) {
        const RivalOp& o = rivalOps()[size_t(r.op)];
        const Town& t = map_.towns[size_t(r.town)];
        double tb = minutesOf(int(r.year), 1, 1, 8) + double(r.year - std::floor(r.year)) * 365.0 * 1440.0;
        news_.push_back({std::min(tb, clock_.minutes), o.name + " uruchamia stację w miejscowości " + t.name,
                         "Operator " + o.name + " postawił nową wieżę na skraju miejscowości " + t.name + " (" + std::to_string(t.population) +
                             " mieszkańców). Mieszkańcy mają teraz wybór kolejnej sieci – walka o klientów w tej okolicy się zaostrza.",
                         clock_.minutes - tb > 30 * 1440.0});
        std::stable_sort(news_.begin(), news_.end(), [](const News& a, const News& b) { return a.t < b.t; });
      }
    }
  }
}

std::vector<int> Game::rivalsInTowns() const {
  std::vector<std::set<int>> ops(map_.towns.size());
  for (auto& r : rivals_)
    if (rivalBuilt(r)) ops[size_t(r.town)].insert(r.op);
  for (auto& tn : tenants_) {
    if (tn.state != 3) continue;
    if (const Site* s = findSite(tn.site)) {
      int ti = townOf(vec2(s->pos.x, s->pos.z));
      if (ti >= 0) ops[size_t(ti)].insert(tn.op);
    }
  }
  std::vector<int> out;
  for (auto& o : ops) out.push_back(int(o.size()));
  return out;
}

void Game::rivalModels(std::vector<std::pair<std::string, mat4>>& out) const {
  const auto& towers = map_.base.station.towers;
  for (size_t ri = 0; ri < rivals_.size(); ri++) {
    const RivalTower& r = rivals_[ri];
    if (!rivalBuilt(r)) continue;
    auto it = towers.find(r.tower);
    if (it == towers.end()) continue;
    const TowerType& T = it->second;
    mat4 base = frameOf(r.pos, r.rot);
    float fs = fenceSize(r.tower), h = fs * 0.5f;
    bool colo = coloSiteOf(int(ri)) >= 0;   // nasza stacja na tej wieży rysuje płot, bramę i wieżę
    if (fs > 0 && !colo) {
      out.push_back({"site_fence_" + std::to_string(int(fs)), base});
      out.push_back({"site_gate_leaf", glm::translate(base, vec3(-2.03f, 0, h))});
      out.push_back({"site_gate_leaf", glm::rotate(glm::translate(base, vec3(2.03f, 0, h)), 3.14159265f, vec3(0, 1, 0))});
    }
    if (!colo) out.push_back({r.tower, base});
    out.push_back({"site_cabinet", glm::translate(base, T.cab)});
    // trzy sektory anten operatora: na rurach na podeście, tak jak montujemy swoje (sloty anten wieży z katalogu)
    const RivalOp& o = rivalOps()[size_t(r.op)];
    int done = 0;
    for (auto& sl : T.slots) {
      if (!sl.tower || sl.accepts != "antenna" || sl.sector < 0 || sl.sector > 2 || (done & (1 << sl.sector))) continue;
      done |= 1 << sl.sector;
      out.push_back({o.ant, glm::rotate(glm::translate(mat4(1), xf(base, sl.origin)), r.rot + sl.rot, vec3(0, 1, 0))});
      out.push_back({r.op % 2 ? "rru_ericsson_2111" : "rru_nokia_metrosite",
                     glm::rotate(glm::translate(mat4(1), xf(base, sl.origin - vec3(0, 0.95f, 0))), r.rot + sl.rot, vec3(0, 1, 0))});
    }
  }
}

// ------------------------------------------------------------------ wiadomości

void Game::addNews(const std::string& title, const std::string& body) {
  news_.push_back({clock_.minutes, title, body, false});
  if (news_.size() > 300) news_.erase(news_.begin());
}

void Game::updateNews() {
  struct Item { const char* id; int y, m, d; const char* title; const char* body; };
  static const Item T[] = {
      {"n2000a", 2000, 3, 2, "Komórka przestaje być luksusem",
       "Sieci komórkowe w Polsce mają już kilka milionów abonentów, a liczba ta rośnie z miesiąca na miesiąc. Coraz więcej osób wybiera karty "
       "na doładowania zamiast abonamentu – nie trzeba podpisywać umowy ani pokazywać zaświadczenia o zarobkach."},
      {"n2000b", 2000, 3, 20, "Telefony z WAP trafiają do sklepów",
       "W salonach pojawiły się pierwsze telefony z przeglądarką WAP. Operatorzy obiecują wiadomości, pogodę i rozkłady jazdy na ekranie "
       "telefonu, ale połączenie jest wolne, a minuta kosztuje sporo."},
      {"n2000c", 2000, 5, 5, "Rekordowa aukcja UMTS na Wyspach",
       "Brytyjski rząd sprzedał licencje na telefonię trzeciej generacji za ponad 22 mld funtów. Analitycy ostrzegają, że operatorzy mogą "
       "się tymi kwotami mocno zadłużyć."},
      {"n2000d", 2000, 8, 18, "Niemcy: ponad 50 mld euro za UMTS",
       "Aukcja częstotliwości UMTS w Niemczech zakończyła się wynikiem przekraczającym 50 mld euro. W Polsce przetarg na licencje 3G "
       "zapowiadany jest na koniec roku."},
      {"n2000e", 2000, 12, 27, "Święta rekordowe dla SMS-ów",
       "W okresie świątecznym sieci przesłały rekordową liczbę krótkich wiadomości tekstowych. W Sylwestra o północy centrale SMS "
       "u niektórych operatorów nie nadążały z doręczaniem życzeń."},
      {"n2001a", 2001, 6, 10, "GPRS: internet w komórce bez dzwonienia",
       "Operatorzy uruchamiają GPRS – transmisję pakietową, za którą płaci się za przesłane dane, a nie za czas połączenia. Na razie "
       "w praktyce to kilkadziesiąt kilobitów na sekundę."},
      {"n2002a", 2002, 5, 15, "MMS – zdjęcie zamiast SMS-a",
       "Na rynek wchodzą telefony z kolorowym wyświetlaczem i obsługą wiadomości multimedialnych. Wysłanie zdjęcia kosztuje kilka razy "
       "więcej niż SMS."},
      {"n2003a", 2003, 4, 1, "Aparat w każdym telefonie?",
       "Telefony z wbudowanym aparatem fotograficznym sprzedają się coraz lepiej. Producenci zapowiadają, że za kilka lat aparat "
       "będzie w prawie każdym modelu."},
      {"n2004a", 2004, 5, 1, "Polska w Unii Europejskiej",
       "Od dziś Polska jest członkiem Unii Europejskiej. Dla operatorów oznacza to nowe przepisy, m.in. o przenoszeniu numerów "
       "i niższych stawkach za roaming w przyszłości."},
      {"n2004b", 2004, 9, 1, "Trzecia generacja w Polsce",
       "Pierwsze sieci UMTS ruszyły w największych polskich miastach. Wideorozmowy i szybszy internet na razie dostępne są tylko "
       "w centrach aglomeracji."},
      {"n2006a", 2006, 3, 1, "Numer zostaje, sieć się zmienia",
       "Klienci mogą przenosić numer telefonu do innej sieci. Operatorzy szykują promocje dla przechodzących od konkurencji."},
      {"n2007a", 2007, 1, 15, "Telefon bez klawiatury",
       "Amerykański producent komputerów pokazał telefon z dużym ekranem dotykowym zamiast klawiatury. Branża zastanawia się, czy "
       "klienci zechcą płacić za takie urządzenia – i czy sieci udźwigną ruch danych."},
      {"n2007b", 2007, 5, 1, "Czwarty operator na rynku",
       "Fala Mobile rozpoczyna działalność. Nowy operator kusi niskimi cenami rozmów i zapowiada szybką budowę własnych stacji, "
       "a do tego czasu chce korzystać z wież innych sieci."},
      {"n2008a", 2008, 6, 1, "HSPA: mobilny internet przyspiesza",
       "Modernizacja sieci 3G do HSPA daje nawet kilka megabitów na sekundę. Modemy USB stają się hitem sprzedaży."},
      {"n2009a", 2009, 12, 15, "Pierwsza komercyjna sieć LTE w Skandynawii",
       "Szwedzki operator uruchomił w Sztokholmie i Oslo pierwszą na świecie komercyjną sieć LTE. Na razie działa tylko z modemami."},
      {"n2010a", 2010, 9, 1, "LTE dociera do Polski",
       "W Polsce ruszyła pierwsza sieć LTE. Eksperci przewidują, że za kilka lat szybki internet w telefonie stanie się standardem."},
      {"n2014a", 2014, 6, 1, "Ruch danych przerasta rozmowy",
       "Operatorzy raportują, że transmisja danych odpowiada już za większość ruchu w sieciach komórkowych. Rośnie znaczenie radiolinii "
       "o dużej przepływności i światłowodów do stacji."},
      {"n2016a", 2016, 7, 25, "Obowiązkowa rejestracja kart na doładowania",
       "Od dziś każda karta prepaid musi być zarejestrowana na dane właściciela. Niezarejestrowane numery zostaną wkrótce wyłączone."},
      {"n2019a", 2019, 6, 1, "Pierwsze sieci 5G w Europie",
       "Kilku europejskich operatorów uruchomiło sieci piątej generacji. W Polsce trwają przygotowania do aukcji pasma 3,6 GHz."},
      {"n2020a", 2020, 3, 20, "Pandemia: ruch w sieciach rośnie",
       "Praca i nauka zdalna zwiększyły ruch w sieciach komórkowych o kilkadziesiąt procent. Operatorzy rozbudowują pojemność stacji "
       "w osiedlach mieszkaniowych."},
  };
  for (const Item& it : T) {
    if (newsSeen_.count(it.id)) continue;
    double t = minutesOf(it.y, it.m, it.d, 8);
    if (clock_.minutes < t || (noRivals_ && it.id == std::string("n2007b"))) continue;
    newsSeen_.insert(it.id);
    news_.push_back({t, it.title, it.body, clock_.minutes - t > 30 * 1440.0});   // stare – od razu przeczytane
    std::stable_sort(news_.begin(), news_.end(), [](const News& a, const News& b) { return a.t < b.t; });
  }
  // nasze wyniki
  const int MS[] = {500, 1000, 2500, 5000, 10000};
  for (int m : MS) {
    std::string id = "subs" + std::to_string(m);
    if (clients_ >= m && !newsSeen_.count(id)) {
      newsSeen_.insert(id);
      addNews((opName_ == "Twój operator" ? std::string("Nowy operator") : "Sieć " + opName_) + " ma już " + std::to_string(m) + " klientów",
              "Sieć, która wystartowała z garażu na obrzeżach miasta " + (map_.mainCity() ? map_.mainCity()->name : std::string("Radomierz")) + ", przekroczyła " + std::to_string(m) +
                  " abonentów. " + (noRivals_ ? "To jedyna sieć w okolicy, a chętnych na telefon wciąż przybywa."
                                                                   : "Konkurencja przyznaje, że w okolicznych wsiach nowy gracz zdobywa rynek szybciej, niż się spodziewano."));
    }
  }
}

// ------------------------------------------------------------------ kolokacja

int Game::tenantSlots(const Site& s) const {
  if (!s.built || !s.station || s.rival >= 0) return 0;
  auto it = map_.base.station.towers.find(s.tower);
  if (it == map_.base.station.towers.end()) return 0;
  const int cabs = fenceSize(s.tower) >= 13.f ? 4 : fenceSize(s.tower) > 0 ? 2 : 0;   // miejsca na szafy na placu
  return std::min(int(it->second.tenantZ.size()), cabs);
}

float Game::tenantRentMonth() const {
  float r = 0;
  for (auto& t : tenants_)
    if (t.state == 3) r += t.rent;
  return r;
}

void Game::acceptTenant(size_t i) {
  if (i >= tenants_.size() || tenants_[i].state != 0) return;
  Tenant& t = tenants_[i];
  const Site* s = findSite(t.site);
  if (!s) return;
  int used = 0;
  for (auto& o : tenants_)
    if (&o != &t && o.site == t.site && o.state >= 1) used |= 1 << o.slot;
  int slot = 0;
  while (used & (1 << slot)) slot++;
  if (slot >= tenantSlots(*s)) {
    toast("Na tej wieży nie ma już miejsca dla kolejnego operatora");
    return;
  }
  t.slot = slot;
  t.state = 1;
  // ekipa przyjeżdża za 4–10 dni, w dzień roboczy o 7:00, montuje dwa dni
  double a = clock_.minutes + (4.0 + double(hashStr(t.site + std::to_string(t.op)) % 600) / 100.0) * 1440.0;
  a = std::floor(a / 1440.0) * 1440.0 + 7 * 60;
  for (int k = 0; k < 7; k++) {
    GameDate d = gameDate(a);
    if (d.wday != 0 && d.wday != 6) break;
    a += 1440.0;
  }
  t.arrive = a;
  double dn = a + 1440.0;
  for (int k = 0; k < 7; k++) {
    GameDate d = gameDate(dn);
    if (d.wday != 0 && d.wday != 6) break;
    dn += 1440.0;
  }
  t.done = dn + 10 * 60;   // drugi dzień pracy, 17:00
  const RivalOp& o = rivalOps()[size_t(t.op)];
  GameDate ad = gameDate(t.arrive);
  char b[64];
  std::snprintf(b, sizeof(b), "%02d.%02d.%d", ad.day, ad.month, ad.year);
  mail(o.name + " – dział rozwoju sieci", "Kolokacja: przyjazd ekipy – " + siteName(t.site),
       "Dziękujemy za zgodę. Nasza ekipa przyjedzie na stację " + siteName(t.site) + " " + b +
           " o 7:00. Postawimy na placu własną szafę z mostkiem kablowym, poprowadzimy wiązkę kabli po drabince i kilka metrów pod "
           "Państwa antenami zawiesimy na wysięgnikach trzy sektory: anteny, moduły radiowe (RRU) i jumpery. "
           "Prace potrwają dwa dni robocze, po odbiorze zaczynamy płacić czynsz " + zl(t.rent) + " miesięcznie.");
}

void Game::declineTenant(size_t i) {
  if (i >= tenants_.size() || tenants_[i].state != 0) return;
  tenants_.erase(tenants_.begin() + long(i));
}

void Game::updateTenants() {
  updateTenantRopes();
  updateLinkRopes();
  double now = clock_.minutes;
  // nasze wnioski o miejsce na wieżach konkurencji: zgoda → stacja „jak nasza” na ich placu (druga rura sektorów, szafa w rogu)
  for (size_t i = 0; i < coloReqs_.size();) {
    ColoReq q = coloReqs_[i];
    if (now < q.answerAt) {
      i++;
      continue;
    }
    coloReqs_.erase(coloReqs_.begin() + long(i));
    if (q.rival < 0 || q.rival >= int(rivals_.size()) || coloSiteOf(q.rival) >= 0) continue;
    const RivalTower& r = rivals_[size_t(q.rival)];
    Site s;
    for (int n = 1;; n++)
      if (!findSite("site" + std::to_string(n))) {
        s.id = "site" + std::to_string(n);
        break;
      }
    s.plotId = "rival:" + std::to_string(q.rival);
    s.tower = r.tower;
    s.pos = r.pos;
    s.rot = r.rot;
    s.buildStart = s.buildEnd = now;
    s.built = true;
    s.rival = q.rival;
    s.coloRent = q.rent;
    sites_.push_back(s);
    buildSiteStation(sites_.back());
    const RivalOp& o = rivalOps()[size_t(r.op)];
    mail(o.name + " – dział rozwoju sieci", "Kolokacja: umowa podpisana – " + map_.towns[size_t(r.town)].name,
         "Zgoda. Możecie postawić własną szafę w wolnym rogu placu i zawiesić sprzęt na drugich rurach masztów sektorowych "
         "(pierwsze zajmują nasze anteny). Czynsz " + zl(q.rent) + " miesięcznie. Klucz do bramy czeka w skrzynce przy furtce. "
         "Sprzęt montujecie sami – jak na własnej stacji (Hurtownia: dostawa na tę stację).");
  }
  float yr = yearNow(now);
  if (nextOffer_ < 0) nextOffer_ = now + 20 * 1440.0;
  // nowa oferta co ~1–2,5 miesiąca, jeśli mamy wolne miejsce na wieży
  if (now >= nextOffer_ && !noRivals_) {
    nextOffer_ = now + (35.0 + double(hashStr(std::to_string(long(now))) % 40)) * 1440.0;
    std::vector<std::pair<size_t, int>> cand, cand2;   // (stacja, operator): najpierw tam, gdzie operator nie ma wieży
    for (size_t i = 0; i < sites_.size(); i++) {
      const Site& s = sites_[i];
      int slots = tenantSlots(s), used = 0;
      for (auto& t : tenants_) used += t.site == s.id;
      if (used >= slots) continue;
      int ti = townOf(vec2(s.pos.x, s.pos.z));
      for (int op = 0; op < int(rivalOps().size()); op++) {
        if (yr < rivalOps()[size_t(op)].from) continue;
        bool there = false;
        for (auto& t : tenants_) there |= t.site == s.id && t.op == op;
        if (there) continue;
        // najchętniej tam, gdzie operator nie ma własnej wieży
        bool own = false;
        for (auto& r : rivals_) own |= rivalBuilt(r) && r.op == op && r.town == ti;
        (own && op != 3 ? cand2 : cand).push_back({i, op});
      }
    }
    if (cand.empty()) cand = cand2;   // w mieście z własną wieżą też chętnie dołożą stację (pojemność)
    if (!cand.empty()) {
      auto [si, op] = cand[hashStr(std::to_string(long(now / 1440))) % cand.size()];
      const Site& s = sites_[si];
      Tenant t;
      t.site = s.id;
      t.op = op;
      t.state = 0;
      t.until = now + 30 * 1440.0;
      float rent = 2800.f * std::pow(1.025f, std::max(0.f, yr - 2000.f));
      if (s.tower == "tower_lattice62") rent *= 1.4f;
      if (s.tower == "tower_monopole30") rent *= 0.85f;
      t.rent = std::round(rent / 50.f) * 50.f;
      t.fee = std::round(rent * 1.5f / 100.f) * 100.f;
      tenants_.push_back(t);
      const RivalOp& o = rivalOps()[size_t(op)];
      mail(o.name + " – dział rozwoju sieci", "Zapytanie o kolokację na wieży – " + siteName(s.id),
           "Szukamy miejsca na antenę w okolicy, a Państwa wieża na stacji " + siteName(s.id) +
               " ma dobrą wysokość. Chcemy zawiesić trzy anteny sektorowe kilka metrów pod Państwa antenami i postawić na placu "
               "własną szafę (zasilanie z naszego licznika, transmisja własną radiolinią). Proponujemy czynsz " + zl(t.rent) +
               " miesięcznie oraz jednorazowo " + zl(t.fee) + " za przyłączenie. Oferta ważna 30 dni – odpowiedź w programie Stacje "
               "(sekcja „Kolokacja”).");
    }
  }
  for (size_t i = 0; i < tenants_.size();) {
    Tenant& t = tenants_[i];
    const RivalOp& o = rivalOps()[size_t(t.op)];
    if (t.state == 0 && now > t.until) {
      mail(o.name + " – dział rozwoju sieci", "Oferta kolokacji wygasła", "Nie otrzymaliśmy odpowiedzi w sprawie wieży " + siteName(t.site) +
                                                                                  ". Szukamy innej lokalizacji.");
      tenants_.erase(tenants_.begin() + long(i));
      continue;
    }
    if (t.state == 1 && now >= t.arrive) {
      t.state = 2;
      toast("Ekipa " + o.name + " przyjechała na stację " + siteName(t.site));
    }
    if (t.state == 2 && now >= t.done) {
      t.state = 3;
      money_ += t.fee;
      monthIncome_ += t.fee;
      mail(o.name + " – dział rozwoju sieci", "Kolokacja uruchomiona – " + siteName(t.site),
           "Nasze anteny na wieży " + siteName(t.site) + " nadają. Przelaliśmy opłatę przyłączeniową " + zl(t.fee) +
               ", czynsz " + zl(t.rent) + " będzie wpływał co miesiąc.");
      const Site* s = findSite(t.site);
      int ti = s ? townOf(vec2(s->pos.x, s->pos.z)) : -1;
      addNews(o.name + " wchodzi na cudzą wieżę",
              "Operator " + o.name + " zawiesił anteny na wieży nowego operatora" + (ti >= 0 ? " w okolicy miejscowości " + map_.towns[size_t(ti)].name : std::string()) +
                  ". Współdzielenie wież obniża koszty budowy sieci – a właściciel wieży zarabia na czynszu.");
    }
    i++;
  }
  // szafa najemcy na placu blokuje przejście
  for (auto& t : tenants_) {
    std::string key = t.site + "#" + std::to_string(t.slot);
    if (t.state < 2 || tenantColl_.count(key)) continue;
    const Site* s = findSite(t.site);
    if (!s) continue;
    auto it = map_.base.station.towers.find(s->tower);
    if (it == map_.base.station.towers.end()) continue;
    tenantColl_.insert(key);
    const TowerType& T = it->second;
    vec3 w = xf(frameOf(s->pos, s->rot), tenantCab(T, t.slot));
    wq_.addPost(w.x, w.z, 0.8f);
  }
  // auto ekipy operatora: stoi przed bramą stacji w dni robocze 7–17, gdy trwa montaż
  tenantVan_.active = false;
  GameDate gd = gameDate(now);
  bool work = gd.hour >= 7 && gd.hour < 17 && gd.wday != 0 && gd.wday != 6;
  if (work)
    for (auto& t : tenants_) {
      if (t.state != 2) continue;
      const Site* s = findSite(t.site);
      if (!s) continue;
      float h = std::max(fenceSize(s->tower) * 0.5f, 3.f);
      float c = std::cos(s->rot), sn = std::sin(s->rot);
      vec3 l(-4.5f, 0, h + 3.5f);   // po drugiej stronie bramy niż auto TelMont
      if (s->tower == "tower_roof6") l = vec3(6.f, 0, -11.f);
      vec3 p = s->pos + vec3(l.x * c + l.z * sn, 0, -l.x * sn + l.z * c);
      p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
      if (!tenantVan_.tenant || glm::length(vec2(tenantVan_.pos.x - p.x, tenantVan_.pos.z - p.z)) > 0.5f) {
        tenantVan_ = Vehicle{};
        tenantVan_.tenant = tenantVan_.courier = true;
        tenantVan_.pos = p;
        tenantVan_.yaw = s->rot - 1.5708f;
        tenantVan_.rearL = tenantVan_.rearR = tenantVan_.tRear = 1;
        updateVehicleMatrix(tenantVan_);
      }
      tenantVan_.active = true;
      tenantVanOp_ = t.op;
      break;
    }
}

// miejsce szafy najemcy na placu (lokalnie): tylne rogi, potem boki – nasza szafa stoi z przodu po prawej
vec3 Game::tenantCab(const TowerType& T, int slot) {
  switch (slot) {
    case 0: return vec3(T.cab.x, 0, -T.cab.z);
    case 1: return vec3(-T.cab.x, 0, -T.cab.z);
    case 2: return vec3(T.cab.x, 0, -0.4f);
    default: return vec3(-T.cab.x, 0, -0.4f);
  }
}

// ile montażu już zrobiono (0..1) – dwa dni robocze po 10 godzin
float Game::tenantProgress(const Tenant& t) const {
  if (t.state < 2) return 0;
  if (t.state == 3) return 1;
  double now = clock_.minutes, d2 = t.done - 600.0;
  float a = float(std::clamp((now - t.arrive) / 600.0, 0.0, 1.0)), b = float(std::clamp((now - d2) / 600.0, 0.0, 1.0));
  return (a + b) * 0.5f;
}

// Zestaw najemcy na wieży, jak na prawdziwych wieżach współdzielonych: przy każdym sektorze pionowa rura na dwóch poziomych
// wysięgnikach od nogi kratownicy (albo na pierścieniu wokół słupa); antena z przodu rury, RRU z tyłu.
Game::TenantRig Game::tenantRig(const Tenant& t, const Site& s, const TowerType& T) const {
  TenantRig R;
  const mat4 base = frameOf(s.pos, s.rot);
  R.z = T.tenantZ[std::min(size_t(t.slot), T.tenantZ.size() - 1)];
  const bool shaft = T.legs <= 1 || T.tenantRing > 0;
  bool used[8] = {};
  for (int k = 0; k < 3; k++) {
    TenantRig::Sector& q = R.sec[k];
    q.az = std::fmod(siteAzimuth(s, k) + 25.f + 15.f * t.slot + 360.f, 360.f);
    const vec3 want(std::sin(glm::radians(q.az)), 0, -std::cos(glm::radians(q.az)));
    vec3 dir = want;
    if (!shaft) {   // wolna noga najbliżej azymutu
      float best = -9;
      int bi = 0;
      for (int i = 0; i < T.legs; i++) {
        float a = 6.2831853f * i / T.legs + (T.legs == 4 ? 0.7853982f : 1.5707963f);
        vec3 d = glm::normalize(vec3(base * vec4(std::cos(a), 0, -std::sin(a), 0)));
        float c = glm::dot(d, want);
        if (!used[i] && c > best) best = c, bi = i, dir = d;
      }
      used[bi] = true;
    }
    const float off = shaft ? std::max(T.tenantRing, 0.45f) + 0.1f : T.tenantOff;
    auto leg = [&](float z) { return s.pos + dir * T.radiusAt(z) + vec3(0, z, 0); };
    q.pipe = s.pos + dir * (T.radiusAt(R.z + 1.f) + off) + vec3(0, R.z - 0.3f, 0);
    q.lo = leg(R.z + 0.1f);
    q.hi = leg(R.z + 1.6f);
  }
  R.cab = xf(base, tenantCab(T, t.slot));
  R.trayLo = xf(base, T.trayBottom);
  R.trayHi = xf(base, vec3(T.trayTop.x, R.z - 0.4f, T.trayTop.z));
  return R;
}

static mat4 faceAz(vec3 p, float azDeg) { return glm::rotate(glm::translate(mat4(1), p), 3.14159265f - glm::radians(azDeg), vec3(0, 1, 0)); }
mat4 Game::tenantAnt(const TenantRig& R, int k) { return faceAz(R.sec[k].pipe + vec3(0, 0.75f, 0), R.sec[k].az); }
mat4 Game::tenantRru(const TenantRig& R, int k) { return faceAz(R.sec[k].pipe + vec3(0, 0.95f, 0), R.sec[k].az + 180.f); }

Game::TenantGear Game::tenantGear(const Tenant& t) const {
  const float y = yearNow(t.arrive > 0 ? t.arrive : clock_.minutes);
  static const char* RR[3][2] = {{"rru_nokia_metrosite", "rru_ericsson_2111"}, {"rru_hw_3908", "rru_nokia_flexi"}, {"rru_ericsson_4415", "rru_hw_5258"}};
  return {y >= 2016.f ? (t.op % 2 ? "ant_hw_asi4518" : "ant_nnhh") : y >= 2010.f ? "ant_k80010665" : rivalOps()[size_t(t.op)].ant,
          RR[y >= 2014.f ? 2 : y >= 2006.f ? 1 : 0][t.op % 2]};
}

void Game::tenantModels(std::vector<std::pair<std::string, mat4>>& out) const {
  auto face = faceAz;
  // belka jednostkowa wzdłuż +Z rozciągnięta między dwoma punktami
  auto beam = [&](const char* proto, vec3 a, vec3 b) {
    vec3 d = b - a;
    float L = std::max(glm::length(d), 1e-3f), yaw = std::atan2(d.x, d.z), pit = -std::asin(std::clamp(d.y / L, -1.f, 1.f));
    mat4 m = glm::rotate(glm::rotate(glm::translate(mat4(1), a), yaw, vec3(0, 1, 0)), pit, vec3(1, 0, 0));
    out.push_back({proto, glm::scale(m, vec3(1, 1, L))});
  };
  GameDate gd = gameDate(clock_.minutes);
  const bool work = gd.hour >= 7 && gd.hour < 17 && gd.wday != 0 && gd.wday != 6;
  for (auto& t : tenants_) {
    if (t.state < 2) continue;
    const Site* s = findSite(t.site);
    if (!s) continue;
    auto it = map_.base.station.towers.find(s->tower);
    if (it == map_.base.station.towers.end() || it->second.tenantZ.empty()) continue;
    const TowerType& T = it->second;
    const RivalOp& o = rivalOps()[size_t(t.op)];
    const float f = tenantProgress(t);
    const TenantRig R = tenantRig(t, *s, T);
    const float startYr = yearNow(t.arrive > 0 ? t.arrive : clock_.minutes);
    // 1. szafa na własnym fundamencie obok naszej stacji (od ok. 2008 r. – dwie szafki na ramie)
    if (f > 0.05f) out.push_back({startYr >= 2008.f ? "site_cabinet_b" : "site_cabinet", frameOf(R.cab, s->rot)});
    // 2. mostek kablowy szafa → drabinka wieży
    if (f > 0.15f) {
      vec3 a = R.cab + vec3(0, 2.4f, 0), b = R.trayLo;
      beam("cable_tray1", a, vec3(b.x, a.y, b.z));
      out.push_back({"tray_post", glm::translate(mat4(1), glm::mix(R.cab, vec3(b.x, R.cab.y, b.z), 0.45f))});
    }
    // 3. wysięgniki z rurami, 4. anteny i RRU – sektor po sektorze
    const TenantGear G = tenantGear(t);
    for (int k = 0; k < 3; k++) {
      const auto& q = R.sec[k];
      if (f < 0.35f + 0.05f * k) continue;
      out.push_back({"mount_pipe", glm::translate(mat4(1), q.pipe)});
      beam("rl_arm", vec3(q.pipe.x, q.lo.y, q.pipe.z), q.lo);
      beam("rl_arm", vec3(q.pipe.x, q.hi.y, q.pipe.z), q.hi);
      if (f > 0.55f + 0.1f * k) out.push_back({G.ant, tenantAnt(R, k)});
      if (f > 0.60f + 0.1f * k) out.push_back({G.rru, tenantRru(R, k)});
    }
    // ekipa przy pracy: najpierw przy szafie, potem przy swoim poziomie na wieży i jeden na dole
    if (t.state == 2 && work) {
      vec3 fr(std::sin(s->rot), 0, std::cos(s->rot));
      vec3 w = R.cab + fr * 1.15f;
      w.y = wq_.groundHeight(w.x, w.z, w.y + 1.f);
      out.push_back({"worker", face(w, glm::degrees(std::atan2(-fr.x, fr.z)))});
      if (f > 0.3f) {
        const auto& q = R.sec[std::min(2, int(std::max(0.f, f - 0.5f) * 8.f))];
        vec3 p = glm::mix(q.lo, vec3(q.pipe.x, q.lo.y, q.pipe.z), 0.45f);
        out.push_back({"worker", face(p, q.az)});
      }
    }
  }
}

// kable najemców (nieruchome): z szafy mostkiem na drabinkę, wiązką po wieży do ich poziomu i do każdego RRU; jumpery do anten
void Game::updateTenantRopes() {
  tenantRopes_.resize(sites_.size());
  std::vector<uint64_t> key(sites_.size(), 7);
  auto stage = [&](const Tenant& t) { float f = tenantProgress(t); return f > 0.92f ? 3 : f > 0.8f ? 2 : f > 0.25f ? 1 : 0; };
  for (auto& t : tenants_)
    if (int i = siteIndex(t.site); i >= 0) key[size_t(i)] = key[size_t(i)] * 1099511628211ull + uint64_t(t.op * 100 + t.slot * 10 + stage(t) + 1);
  tenantRopeKey_.resize(sites_.size(), 0);
  for (size_t i = 0; i < sites_.size(); i++) {
    if (key[i] == tenantRopeKey_[i]) continue;
    tenantRopeKey_[i] = key[i];
    auto& out = tenantRopes_[i];
    out.clear();
    const Site& s = sites_[i];
    auto it = map_.base.station.towers.find(s.tower);
    if (it == map_.base.station.towers.end() || it->second.tenantZ.empty()) continue;
    const TowerType& T = it->second;
    auto line = [&](const std::vector<vec3>& pts, int type, float step) {   // łamana zagęszczona do kroku step
      Rope r;
      r.type = type;
      r.color = 4;
      r.routed = type != 5;
      r.longCable = true;
      for (size_t k = 0; k + 1 < pts.size(); k++) {
        int n = std::max(1, int(glm::length(pts[k + 1] - pts[k]) / step));
        for (int q = 0; q < n; q++) r.p.push_back(glm::mix(pts[k], pts[k + 1], float(q) / float(n)));
      }
      r.p.push_back(pts.back());
      r.prev = r.p;
      out.push_back(r);
    };
    // gniazda modelu w świecie (nazwa zaczyna się od pre)
    auto ports = [&](const std::string& proto, const char* pre, const mat4& m) {
      std::vector<vec3> v;
      if (auto mi = map_.base.station.models.find(proto); mi != map_.base.station.models.end())
        for (size_t k = 0; k < mi->second.ports.size() && k < mi->second.portLocal.size(); k++)
          if (mi->second.ports[k].first.rfind(pre, 0) == 0) v.push_back(vec3(m * vec4(mi->second.portLocal[k], 1)));
      return v;
    };
    for (auto& t : tenants_) {
      if (t.site != s.id || t.state < 2) continue;
      const int st = stage(t);
      if (st < 1) continue;
      const TenantRig R = tenantRig(t, s, T);
      vec3 side = glm::normalize(glm::cross(vec3(0, 1, 0), vec3(R.trayLo.x - R.cab.x, 0, R.trayLo.z - R.cab.z) + vec3(1e-4f, 0, 0)));
      for (int k = 0; k < 3; k++)
        for (int c = 0; c < 2; c++) {   // na sektor: światłowód i kabel −48 V
          vec3 o = side * (-0.09f + 0.036f * float(k * 2 + c)) + vec3(0, 0.02f, 0);
          vec3 tr = side * (0.05f + 0.016f * float(k * 2 + c) + 0.1f * float(t.slot));
          std::vector<vec3> pts{R.cab + vec3(0, 1.9f, 0) + o, R.cab + vec3(0, 2.42f, 0) + o, vec3(R.trayLo.x, R.cab.y + 2.42f, R.trayLo.z) + o + tr * 0.5f, R.trayHi + tr};
          if (st >= 2) {
            const auto& q = R.sec[k];
            vec3 in = glm::normalize(vec3(q.lo.x - q.pipe.x, 0, q.lo.z - q.pipe.z) + vec3(1e-5f, 0, 0));
            pts.push_back(q.lo + vec3(0, -0.1f, 0));
            pts.push_back(vec3(q.pipe.x, q.lo.y - 0.1f, q.pipe.z) + in * 0.14f);
            const auto e = ports(tenantGear(t).rru, c == 0 ? "cpri" : "dc", tenantRru(R, k));
            const vec3 end = e.empty() ? vec3(q.pipe.x, q.pipe.y + 0.93f, q.pipe.z) + in * 0.16f : e[0];
            pts.push_back(end + vec3(0, -0.14f, 0));
            pts.push_back(end + vec3(0, -0.018f, 0));
          }
          line(pts, c == 0 ? 4 : 6, 1.6f);
        }
      if (st >= 3)
        for (int k = 0; k < 3; k++) {   // jumpery: z każdego złącza RF radia pętlą obok rury do portu anteny
          const TenantGear G = tenantGear(t);
          const mat4 MA = tenantAnt(R, k), MR = tenantRru(R, k), IA = glm::inverse(MA);
          std::vector<vec3> pa = ports(G.ant, "", MA), pr = ports(G.rru, "ant", MR);
          const size_t n = std::min(pa.size(), pr.size());
          pa.resize(n);
          pr.resize(n);
          auto lx = [&](vec3 w) { return vec3(IA * vec4(w, 1)).x; };
          auto byX = [&](vec3 a, vec3 b) { return lx(a) < lx(b); };
          std::sort(pa.begin(), pa.end(), byX);   // kolejność w poprzek ta sama – kable się nie krzyżują
          std::sort(pr.begin(), pr.end(), byX);
          for (size_t c = 0; c < n; c++) {
            const vec3 A = vec3(IA * vec4(pa[c], 1)), B = vec3(IA * vec4(pr[c], 1)), dn(0, -1, 0);
            const float sx = std::copysign(std::max(std::abs(B.x), 0.075f), B.x), low = A.y - 0.15f - 0.02f * float(n - 1 - c);
            std::vector<vec3> key{B + dn * 0.004f, B + dn * 0.1f, vec3(glm::mix(B.x, sx, 0.7f), glm::mix(B.y, low, 0.6f), B.z * 0.8f), vec3(sx, low, 0),
                                  vec3(glm::mix(sx, A.x, 0.6f), low, A.z * 0.65f), A + dn * 0.09f, A + dn * 0.004f};
            Rope r;
            r.type = 5;
            r.color = 4;
            r.longCable = true;
            r.p = smoothCable(key, 0.035f, r.seg);
            for (auto& w : r.p) w = vec3(MA * vec4(w, 1));
            r.prev = r.p;
            out.push_back(r);
          }
        }
    }
  }
}

// ------------------------------------------------------------------ kolokacja u konkurencji (my na cudzej wieży)

float Game::coloRentFor(int rival) const {
  if (rival < 0 || rival >= int(rivals_.size())) return 0;
  const RivalTower& r = rivals_[size_t(rival)];
  float rent = 3400.f * std::pow(1.025f, std::max(0.f, yearNow(clock_.minutes) - 2000.f));
  if (r.tower == "tower_lattice30") rent *= 0.9f;
  if (r.tower == "tower_monopole30") rent *= 0.8f;
  return std::round(rent / 50.f) * 50.f;
}

int Game::coloSiteOf(int rival) const {
  for (size_t i = 0; i < sites_.size(); i++)
    if (sites_[i].rival == rival) return int(i);
  return -1;
}

void Game::requestColo(int rival) {
  if (rival < 0 || rival >= int(rivals_.size()) || coloSiteOf(rival) >= 0) return;
  for (auto& q : coloReqs_)
    if (q.rival == rival) return;
  const RivalTower& r = rivals_[size_t(rival)];
  ColoReq q;
  q.rival = rival;
  q.rent = coloRentFor(rival);
  q.answerAt = clock_.minutes + (5.0 + double(hashStr(std::to_string(rival) + std::to_string(long(clock_.minutes))) % 500) / 100.0) * 1440.0;
  coloReqs_.push_back(q);
  const RivalOp& o = rivalOps()[size_t(r.op)];
  mail(o.name + " – dział rozwoju sieci", "Wniosek o kolokację przyjęty",
       "Otrzymaliśmy wniosek o miejsce na naszej wieży w miejscowości " + map_.towns[size_t(r.town)].name +
           ". Sprawdzimy nośność konstrukcji i wolne miejsca na masztach. Odpowiedź wyślemy w ciągu kilku dni.");
}
