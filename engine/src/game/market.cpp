// Rynek: hurtownia sprzętu (nowości i wycofania wg lat), zamówienia z dostawą kurierem,
// aukcje / przetargi częstotliwości (UKE), poczta.

#include "game/game.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace {
float yearOf(double minutes) {
  GameDate d = gameDate(minutes);
  return d.year + d.yday / 365.f;
}
std::string money(double v) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%.0f zł", v);
  std::string s = buf, o;
  int digits = int(s.find(' '));
  for (int i = 0; i < int(s.size()); i++) {
    o += s[i];
    int left = digits - i - 1;
    if (i < digits && left > 0 && left % 3 == 0 && s[0] != '-') o += "\xC2\xA0";
  }
  return o;
}
std::string dateStr(double minutes) {
  GameDate d = gameDate(minutes);
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%02d.%02d.%d", d.day, d.month, d.year);
  return buf;
}
}  // namespace

void Game::mail(const std::string& from, const std::string& title, const std::string& body) {
  inbox_.push_back({clock_.minutes, from, title, body, false});
  toast("Nowa wiadomość: " + title);
}

bool Game::itemAvailable(const CatalogItem& c) const {
  float y = yearOf(clock_.minutes);
  return y >= c.from && y < c.to;
}

int Game::itemPrice(const CatalogItem& c) const {
  // ceny spadają z wiekiem modelu (~6% rocznie), pod koniec produkcji wyprzedaż
  float age = std::max(0.f, yearOf(clock_.minutes) - c.from);
  float p = c.price * std::pow(0.94f, age);
  if (c.to - yearOf(clock_.minutes) < 0.5f) p *= 0.85f;
  return int(p / 100.f + 0.5f) * 100;
}

std::string Game::createDevice(const std::string& model) {
  const CatalogItem* c = catalogFind(model);
  if (!c) return "";
  auto& S = map_.base.station;
  DeviceDef d;
  auto it = S.models.find(c->proto);
  if (it != S.models.end()) {
    d = it->second;
  } else {
    // urządzenia szafy: kopia wzorca z bazy (te same porty i model 3D)
    const DeviceDef* tpl = nullptr;
    for (auto& dd : S.devices)
      if (dd.id == c->category) tpl = &dd;
    if (!tpl) return "";
    d = *tpl;
  }
  d.model = c->model;
  d.name = c->name;
  d.category = c->category;
  d.box = c->box;
  d.proto = c->proto;
  d.units = 0;
  std::string pre = c->category == "antenna" ? "ant" : c->category == "rru" ? "rru" : c->category;
  for (int n = 1;; n++)
    if (!deviceDef(pre + std::to_string(n))) {
      d.id = pre + std::to_string(n);
      break;
    }
  S.devices.push_back(d);
  return d.id;
}

void Game::orderModel(const std::string& model, const std::string& site) {
  const CatalogItem* c = catalogFind(model);
  if (!c || !itemAvailable(*c)) return;
  int price = itemPrice(*c);
  if (money_ < price) {
    toast("Za mało pieniędzy na koncie");
    return;
  }
  money_ -= price;
  // kurier: za 2 dni robocze, między 9 a 15
  GameDate d = gameDate(clock_.minutes);
  double day0 = std::floor(clock_.minutes / 1440.0) * 1440.0;
  int add = 2 + (d.wday == 5 ? 2 : d.wday == 6 ? 1 : 0);
  double t = day0 + add * 1440.0 + 9 * 60 + std::fmod(clock_.minutes * 7.31, 360.0);
  deliveries_.push_back({model, t, site});
  if (site.empty())
    mail("Hurtownia TeleSprzęt", "Potwierdzenie zamówienia: " + c->name,
         "Dziękujemy za zamówienie " + c->name + " za " + money(price) + ". Przesyłkę dostarczy kurier pod Twoją bazę w dniu " + dateStr(t) + ".");
  else
    mail("Hurtownia TeleSprzęt", "Potwierdzenie zamówienia: " + c->name,
         "Dziękujemy za zamówienie " + c->name + " za " + money(price) + ". Dostawa transportem hurtowni na plac stacji " + siteName(site) +
             " w dniu " + dateStr(t) + " – karton zostanie przy szafie (klucze do bramy ma Twoja firma).");
}

void Game::updateMarket() {
  if (!map_.base.valid) return;
  // --- podział pasma 900 MHz: zgoda na LTE i nocne przestrojenie
  if (licences_.count(900) && yearOf(clock_.minutes) >= LTE900_FROM && !announcedModels_.empty() && !announcedModels_.count("lte900")) {
    announcedModels_.insert("lte900");
    mail("UKE", "LTE w paśmie 900 MHz",
           "Rezerwacje 900 MHz są neutralne technologicznie: na swojej rezerwacji możesz uruchomić także LTE. Zdecyduj, ile megaherców dostanie LTE, a ile zostanie dla "
           "GSM i UMTS (program UKE → Podział 900 MHz). Radia LTE 900 są w Hurtowni i w zakupach monterów (Kadry).");
  }
  if (split900At_ >= 0 && clock_.minutes >= split900At_) {
    split900At_ = -1;
    split900_ = split900New_;
    split900Edit_ = false;
    coverageKey_ = -1;
    std::string t;
    for (int b : {900, 9021, 9004}) t += (t.empty() ? "" : ", ") + bandName(b) + " " + (bandOff(b) ? std::string("wyłączone") : mhzText(b, alloc900(b)));
    mail("Dział radiowy", "Pasmo 900 MHz przestrojone", "W nocy przestroiliśmy wszystkie stacje. Teraz: " + t + ". Nowe warstwy zaczną nadawać po pozytywnym pomiarze PEM.");
    toast("Pasmo 900 MHz przestrojone");
  }
  // --- hurtownia: nowe modele i wycofania
  bool first = announcedModels_.empty();
  for (auto& c : catalog()) {
    bool avail = itemAvailable(c);
    if (avail && !announcedModels_.count(c.model)) {
      announcedModels_.insert(c.model);
      if (!first) mail("Hurtownia TeleSprzęt", "Nowość w ofercie: " + c.name, c.desc + " Cena: " + money(itemPrice(c)) + ".");
    }
    if (!avail && announcedModels_.count(c.model) && !announcedModels_.count("x:" + c.model) && yearOf(clock_.minutes) >= c.to) {
      announcedModels_.insert("x:" + c.model);
      mail("Hurtownia TeleSprzęt", "Wycofany ze sprzedaży: " + c.name, "Producent zakończył produkcję modelu " + c.name + ". Zapasy zostały wyprzedane.");
    }
  }
  // --- przetargi / aukcje częstotliwości
  const auto& defs = auctionDefs();
  if (auctions_.size() != defs.size()) {
    std::vector<Auction> a(defs.size());
    for (size_t i = 0; i < defs.size(); i++) {
      a[i].id = defs[i].id;
      for (auto& o : auctions_)
        if (o.id == defs[i].id) a[i] = o;
    }
    auctions_ = a;
  }
  for (size_t i = 0; i < defs.size(); i++) {
    const AuctionDef& d = defs[i];
    Auction& a = auctions_[i];
    double t0 = minutesOf(d.ay, d.am, d.ad, 9), t1 = minutesOf(d.dy, d.dm, d.dd, 12);
    if (a.state == 0 && clock_.minutes >= t0 && !d.extra && licences_.count(d.band)) a.state = 5;   // pasmo już mamy – przetarg nas nie dotyczy
    if (noRivals_ && a.state == 1 && !d.extra && a.bid <= 0 && licences_.count(d.band)) a.state = 5;
    if (a.state == 0 && clock_.minutes >= t0 && (clock_.minutes < t1 || noRivals_)) {
      a.state = 1;
      mail(d.band >= 3000 || d.ay >= 2006 ? "UKE" : "URT (Urząd Regulacji Telekomunikacji)", d.title,
           d.desc + " Bloki: od " + mhzText(d.band, d.blocks.front().mhz) + " za min. " + money(d.minPrice * d.blocks.front().mul) + " do " +
               mhzText(d.band, d.blocks.back().mhz) + " za min. " + money(d.minPrice * d.blocks.back().mul) + (noRivals_ ? std::string(". Nie masz konkurentów, więc wystarczy cena wywoławcza, a przetarg poczeka na Twoją ofertę") : ". Im wyższa oferta, tym lepszy blok. Oferty do " + dateStr(t1)) + " – złóż ofertę w programie „UKE” na komputerze.");
    }
    const char* office = d.band >= 3000 || d.ay >= 2006 ? "UKE" : "URT (Urząd Regulacji Telekomunikacji)";
    auto grant = [&]() {
      a.state = 2;
      const bool had = licences_.count(d.band) > 0;
      int std = 0;
      for (int k = 0; k < int(d.blocks.size()); k++)
        if (d.blocks[size_t(k)].mul == 1.f) std = k;
      const BlockDef& B = d.blocks[size_t(a.block >= 0 && a.block < int(d.blocks.size()) ? a.block : std)];
      addSpectrum(d.band, B);
      licences_.insert(d.band);
      mail(office, "Wygrana: " + bandName(d.band),
           "Gratulacje! Twoja oferta " + money(a.bid) + " wygrała i została opłacona. Otrzymujesz w paśmie " + bandName(d.band) + " blok " + mhzText(d.band, B.mhz) +
               " (" + B.range + " MHz, " + blockQuality(float(B.quality)) + ") na 15 lat." +
               (had ? " Razem masz tu " + mhzText(d.band, spectrumOf(d.band).mhz) + "." : std::string()) + " Możesz uruchamiać nadajniki w tym paśmie.");
    };
    if (a.state == 1 && (noRivals_ ? a.bid > 0 : clock_.minutes >= t1)) {   // bez konkurencji: decyzja od razu po złożeniu oferty
      float rival = auctionRival(d.id, int(d.minPrice * d.blocks.front().mul));
      a.block = auctionBlock(d, a.bid);
      if (a.block >= 0) {
        if (!a.paid && money_ >= a.bid) {
          money_ -= a.bid;
          a.paid = true;
        }
        if (a.paid) grant();
        else {
          // wygrana, ale brak pokrycia (stara oferta bez wadium) – 30 dni na wpłatę
          a.state = 4;
          a.payBy = clock_.minutes + 30 * 1440.0;
          mail(office, "Wygrana – wpłać " + money(a.bid),
               "Twoja oferta " + money(a.bid) + " była najwyższa (konkurencja: " + money(rival) + "), ale brakuje środków na koncie. Wpłać kwotę do " +
                   dateStr(a.payBy) + " (program „UKE” → „Zapłać”), inaczej rezerwacja przepadnie.");
        }
      } else {
        a.state = 3;
        if (a.paid) {
          money_ += a.bid;   // zwrot wadium
          a.paid = false;
        }
        mail(office, "Wynik: " + d.title,
             a.bid > 0 ? "Niestety, najwyższa oferta konkurencji wyniosła " + money(rival) + " – więcej niż Twoje " + money(a.bid) +
                             ". Rezerwację otrzymał inny operator. Zablokowana kwota wróciła na konto."
                       : "Nie złożyłeś oferty. Rezerwację otrzymał inny operator.");
      }
    }
    // stary zapis: oferta była najwyższa, a przetarg przegrany tylko przez brak środków w dniu rozstrzygnięcia
    if (a.state == 3 && !a.reviewed && a.bid > 0 && !a.paid && a.bid >= auctionRival(d.id, d.minPrice)) {
      a.reviewed = true;
      a.state = 4;
      a.payBy = clock_.minutes + 30 * 1440.0;
      mail(office, "Korekta wyniku: " + d.title,
           "Ponownie rozpatrzyliśmy przetarg: Twoja oferta " + money(a.bid) + " była najwyższa (konkurencja: " + money(auctionRival(d.id, d.minPrice)) +
               "). Rezerwacja czeka na wpłatę do " + dateStr(a.payBy) + " (program „UKE” → „Zapłać”).");
    }
    if (a.state == 4) {
      a.reviewed = true;
      if (a.paid) grant();
      else if (clock_.minutes > a.payBy) {
        a.state = 3;
        mail(office, "Rezerwacja przepadła: " + bandName(d.band), "Nie wpłaciłeś " + money(a.bid) + " w terminie. Rezerwację otrzymał inny operator.");
      }
    }
  }
}

int Game::auctionBlock(const AuctionDef& d, float bid) const {
  const float f = auctionRival(d.id, 1000) / 1000.f;   // o ile konkurencja przebija cenę wywoławczą
  int best = -1;
  for (int k = 0; k < int(d.blocks.size()); k++)
    if (bid > 0 && bid >= float(d.minPrice) * d.blocks[size_t(k)].mul * f - 1.f) best = k;
  return best;
}

Game::Spectrum Game::spectrumOf(int lic) const {
  if (!licences_.count(lic)) return {};
  auto it = spectrum_.find(lic);
  return it != spectrum_.end() ? it->second : Spectrum{bandRefMhz(lic), 1.f, ""};
}

void Game::addSpectrum(int lic, const BlockDef& b) {
  Spectrum s = spectrumOf(lic);
  s.quality = (s.quality * s.mhz + float(b.quality) * b.mhz) / (s.mhz + b.mhz);
  s.mhz += b.mhz;
  s.range += (s.range.empty() ? "" : " + ") + b.range;
  spectrum_[lic] = s;
}

double Game::freeNetUntil() const {
  const auto& defs = auctionDefs();
  for (size_t i = 0; i < defs.size() && i < auctions_.size(); i++)
    if (defs[i].band == 2595 && auctions_[i].state == 2) return minutesOf(defs[i].dy + 3, defs[i].dm, defs[i].dd, 12);
  return -1;
}

float Game::alloc900(int band, const Split900& s) const {
  const float all = spectrumOf(900).mhz;
  const float umts = std::min({s.umts < 0 ? 5.f : s.umts, spectrumOf(9021).mhz, all}), lte = std::min(s.lte, all - umts);
  return band == 9021 ? umts : band == 9004 ? lte : all - umts - lte;
}

std::string Game::bandsText(std::string t) const {
  for (int b : {900, 9021, 9004})
    if (const size_t p = t.find(bandName(b)); p != std::string::npos && bandOff(b)) t.insert(p + bandName(b).size(), " (bez pasma)");
  return t;
}

float Game::specMul(int band, int trx) const {
  if (band == 900 || band == 9021 || band == 9004) {   // wspólna rezerwacja 900 MHz podzielona między systemy
    const float mhz = alloc900(band), q = 1.f + 0.08f * (spectrumOf(band == 9021 ? 9021 : 900).quality - 1.f);
    if (band == 900) return trx > 0 ? std::min(1.f, mhz * 0.8f / float(trx)) * q : q;   // za mało kanałów: część TRX stoi wyłączona
    return mhz / (band == 9021 ? 5.f : 10.f) * q;
  }
  const int lic = band == 1804 ? 1800 : band;   // GSM i LTE 1800 mają wspólną rezerwację
  Spectrum s = spectrumOf(lic);
  if (s.mhz <= 0) return 1.f;
  // bezpłatny internet: 20% pojemności TDD przez 3 lata od przetargu
  const float open = lic == 2595 && clock_.minutes < freeNetUntil() ? 0.8f : 1.f;
  return open * s.mhz / bandRefMhz(lic) * (1.f + 0.08f * (s.quality - 1.f));   // zakłócenia na skraju pasma −8%, czysty blok +8%
}

float Game::auctionRival(const std::string& id, int minPrice) const {
  // konkurencja (trzech dużych operatorów) – oferta zależna od przetargu
  if (noRivals_) return float(minPrice);
  uint32_t h = 2166136261u;
  for (char ch : id) h = (h ^ uint8_t(ch)) * 16777619u;
  return float(minPrice) * (1.05f + 0.6f * float(h % 1000) / 1000.f);
}

void Game::processDeliveries() {
  for (size_t i = 0; i < deliveries_.size();) {
    if (clock_.minutes < deliveries_[i].t) {
      i++;
      continue;
    }
    std::string model = deliveries_[i].model, site = deliveries_[i].site;
    deliveries_.erase(deliveries_.begin() + i);
    std::string id = createDevice(model);
    if (id.empty()) continue;
    int si = siteIndex(site);
    if (si >= 0 && sites_[size_t(si)].station) {
      // dostawa na plac stacji: karton przy szafie
      int n = 0;
      for (auto& [fid, fp] : floorItems_) n += glm::length(vec2(fp.x, fp.z) - vec2(sites_[size_t(si)].pos.x, sites_[size_t(si)].pos.z)) < 10.f;
      const Site& st = sites_[size_t(si)];
      auto tt = map_.base.station.towers.find(st.tower);
      float h = tt != map_.base.station.towers.end() ? tt->second.yardSize * 0.5f : 6.f;
      mat4 sf = glm::rotate(glm::translate(mat4(1), st.pos), st.rot, vec3(0, 1, 0));
      vec3 p = vec3(sf * vec4(-1.6f + 0.9f * float(n % 5), 0, h - 3.0f - 0.9f * float(n / 5), 1));   // między bramą a wieżą
      p.y = wq_.groundHeight(p.x, p.z, p.y + 1.f);
      floorItems_.push_back({id, p});
      const DeviceDef* dd = deviceDef(id);
      toast("Dostawa na stację " + siteName(site) + ": " + (dd ? dd->name : model));
      continue;
    }
    courierCargo_.push_back(id);
  }
  if (!courierCargo_.empty() && !courier_.active) startCourier();
}

// ------------------------------------------------------------------ zwroty

std::vector<Game::ReturnItem> Game::returnItems() const {
  std::vector<ReturnItem> ok, no;
  const auto& S = map_.base.station;
  auto plugged = [&](const std::string& id) {
    const std::string pre = id + ".";
    auto in = [&](const std::vector<Rope>& rs) {
      for (auto& r : rs)
        if (r.a.port.rfind(pre, 0) == 0 || r.b.port.rfind(pre, 0) == 0) return true;
      return false;
    };
    if (in(ropes_) || in(baseStore_.ropes)) return true;
    for (auto& s : sites_)
      if (in(s.store.ropes)) return true;
    return false;
  };
  auto mounted = [&](const std::string& id) -> std::string {
    auto in = [&](const std::vector<std::string>& v) { return std::find(v.begin(), v.end(), id) != v.end(); };
    if (in(slotDevice_)) return activeStation_ < 0 ? "base" : sites_[size_t(activeStation_)].id;
    if (activeStation_ >= 0 && in(baseStore_.slotDevice)) return "base";
    for (size_t i = 0; i < sites_.size(); i++)
      if (int(i) != activeStation_ && in(sites_[i].store.slotDevice)) return sites_[i].id;
    return "";
  };
  auto hooked = [&](const std::string& id) {
    if (id == hoistItem_ || (activeStation_ >= 0 && id == baseStore_.hoistItem)) return true;
    for (size_t i = 0; i < sites_.size(); i++)
      if (int(i) != activeStation_ && id == sites_[i].store.hoistItem) return true;
    return false;
  };
  for (size_t i = baseDeviceCount_; i < S.devices.size(); i++) {
    const DeviceDef& d = S.devices[i];
    const CatalogItem* c = catalogFind(d.model);
    if (!c) continue;
    ReturnItem r;
    r.id = d.id;
    // 80% ceny z cennika, a gdy modelu nie ma już w sprzedaży – 40%
    r.price = int(float(itemPrice(*c)) * (itemAvailable(*c) ? 0.8f : 0.4f) / 100.f) * 100;
    const vec3* at = nullptr;
    for (auto& [id, p] : floorItems_)
      if (id == d.id) at = &p;
    if (std::string m = mounted(d.id); !m.empty()) {
      r.where = siteName(m);
      r.why = "zamontowane – najpierw zdejmij";
    } else if (d.id == carrying_) {
      r.where = "w rękach";
      r.why = "odłóż na ziemię";
    } else if (hooked(d.id)) {
      r.where = "na haku wciągarki";
      r.why = "zdejmij z haka";
    } else if (at) {
      float best = glm::length(vec2(at->x - map_.base.garage.x, at->z - map_.base.garage.z));
      r.where = siteName("base");
      for (auto& s : sites_)
        if (float l = glm::length(vec2(at->x - s.pos.x, at->z - s.pos.z)); s.station && l < best) best = l, r.where = siteName(s.id);
      if (vanCargo_.count(d.id)) r.where = "w Twoim aucie";
      bool reserved = false;
      for (auto& j : jobs_)
        for (auto& st : j.steps) reserved |= st.dev == d.id;
      if (reserved) r.why = "czeka na monterów";
      else if (plugged(d.id)) r.why = "odłącz kable";
    } else {
      r.where = "w transporcie";
      r.why = "poczekaj na dostawę";
    }
    (r.why.empty() ? ok : no).push_back(r);
  }
  ok.insert(ok.end(), no.begin(), no.end());
  return ok;
}

int Game::returnDevice(const std::string& id) {
  int price = 0;
  for (auto& r : returnItems())
    if (r.id == id && r.why.empty()) price = r.price;
  if (price <= 0) return 0;
  floorItems_.erase(std::remove_if(floorItems_.begin(), floorItems_.end(), [&](auto& f) { return f.first == id; }), floorItems_.end());
  vanCargo_.erase(id);
  auto& D = map_.base.station.devices;
  D.erase(std::remove_if(D.begin() + long(baseDeviceCount_), D.end(), [&](const DeviceDef& d) { return d.id == id; }), D.end());
  money_ += price;
  return price;
}

// ------------------------------------------------------------------ podział częstotliwości między operatorów

std::vector<Game::BandSeg> Game::bandMap(int lic, float& lo, float& hi) const {
  switch (lic) {
    case 700: lo = 758, hi = 788; break;
    case 800: lo = 791, hi = 821; break;
    case 900: lo = 925, hi = 960; break;
    case 1800: lo = 1805, hi = 1880; break;
    case 2100: lo = 2110, hi = 2170; break;
    case 2595: lo = 2570, hi = 2620; break;
    case 2600: lo = 2620, hi = 2690; break;
    default: lo = 3400, hi = 3800; break;
  }
  using Iv = std::pair<float, float>;
  std::vector<BandSeg> seg;
  auto parse = [](const std::string& s) {   // „1865–1875 + 1830–1845”
    std::vector<Iv> v;
    std::vector<float> n;
    for (size_t i = 0; i < s.size();)
      if (std::isdigit(uint8_t(s[i]))) {
        size_t e = i;
        while (e < s.size() && std::isdigit(uint8_t(s[e]))) e++;
        n.push_back(float(std::atoi(s.substr(i, e - i).c_str())));
        i = e;
      } else i++;
    for (size_t i = 0; i + 1 < n.size(); i += 2) v.push_back({n[i], n[i + 1]});
    return v;
  };
  auto minus = [](std::vector<Iv> v, float a, float b) {
    std::vector<Iv> o;
    for (auto& [x, y] : v) {
      if (b <= x || a >= y) { o.push_back({x, y}); continue; }
      if (a > x) o.push_back({x, a});
      if (b < y) o.push_back({b, y});
    }
    return o;
  };
  auto freeOf = [&](std::vector<Iv> v) {
    for (auto& s : seg) v = minus(v, s.lo, s.hi);
    return v;
  };
  // pula dzielona po kolei między operatorów wg wag, kanałami po q MHz; blok może wypaść w dwóch kawałkach
  auto share = [&](const std::vector<Iv>& pool, const std::array<float, 4>& w, float q) {
    float total = 0, sum = 0, cum = 0, done = 0;
    for (auto& [a, b] : pool) total += b - a;
    for (float x : w) sum += x;
    if (total <= 0 || sum <= 0) return;
    size_t k = 0;
    float at = pool[0].first;
    for (int op = 0; op < 4; op++) {
      cum += w[size_t(op)];
      if (w[size_t(op)] <= 0) continue;
      float want = (cum >= sum - 1e-4f ? total : std::min(total, std::round(total * cum / sum / q) * q)) - done;
      done += want;
      while (want > 0.01f && k < pool.size()) {
        float t = std::min(want, pool[k].second - at);
        if (t > 0) seg.push_back({at, at + t, op});
        at += t, want -= t;
        if (at >= pool[k].second - 0.01f && ++k < pool.size()) at = pool[k].first;
      }
    }
  };
  auto range = [&](const AuctionDef& d) {
    std::vector<Iv> u;
    for (auto& b : d.blocks)
      for (auto& iv : parse(b.range)) {
        for (auto& x : u) for (auto& r : minus({iv}, x.first, x.second)) iv = r;   // bloki w opisie są rozłączne albo zagnieżdżone
        bool inside = false;
        for (auto& x : u) inside |= iv.first >= x.first && iv.second <= x.second;
        if (!inside) u.push_back(iv);
      }
    std::sort(u.begin(), u.end());
    return u;
  };
  const auto& defs = auctionDefs();
  auto decided = [&](const AuctionDef& d) { return clock_.minutes >= minutesOf(d.dy, d.dm, d.dd, 12); };
  auto stdBlock = [&](const AuctionDef& d) {
    for (auto& b : d.blocks)
      if (b.mul == 1.f) return parse(b.range).front();
    return parse(d.blocks.back().range).front();
  };
  // --- nasze bloki: najpierw z zapisanych zakresów, reszta (rezerwacja bez zakresu) w standardowym miejscu
  if (Spectrum q = spectrumOf(lic); q.mhz > 0) {
    float left = q.mhz;
    for (auto& [a, b] : parse(q.range)) seg.push_back({a, b, -2}), left -= b - a;
    std::vector<Iv> places;
    if (lic == 900) places.push_back({935, 945});
    for (auto& d : defs)
      if (d.band == lic && !d.extra) places.push_back(stdBlock(d));
    places.push_back({lo, hi});
    for (auto& p : places)
      for (auto& [a, b] : freeOf({p}))
        if (left > 0.5f) {
          float t = std::min(left, b - a);
          seg.push_back({a, a + t, -2});
          left -= t;
        }
  }
  // --- konkurencja: 900 od początku, reszta po rozstrzygnięciu kolejnych przetargów
  if (lic == 900 && !noRivals_) share(freeOf({{lo, hi}}), {1, 1, 0.8f, 0}, 5);
  bool seen = false;
  for (size_t i = 0; i < defs.size() && !noRivals_; i++) {
    const AuctionDef& d = defs[i];
    if (d.band != lic) continue;
    bool repeat = seen && !d.extra;   // powtórzony przetarg: resztę bierze jeden operator
    seen = true;
    if (!decided(d)) continue;
    auto pool = freeOf(range(d));
    if (d.id == "tdd2600") {   // zwycięzca oddał pasmo przed drugim przetargiem
      const AuctionDef& n = defs[i + 1];
      if (licences_.count(lic) || clock_.minutes < minutesOf(n.ay, n.am, n.ad, 9)) share(pool, {0, 0, 0, 1}, 5);
      continue;
    }
    if (!licences_.count(lic))
      for (size_t k = i + 1; k < defs.size(); k++)
        if (defs[k].band == lic && !defs[k].extra && !decided(defs[k])) {   // blok zostawiony na następny przetarg
          Iv r = stdBlock(defs[k]);
          pool = minus(pool, r.first, r.second);
        }
    std::array<float, 4> w{1, 1, 1, 1};
    if (d.id == "dcs1800") w = {1.2f, 1, 1, 0};
    else if (d.id == "tdd2600b") w = {0, 1, 0, 0};
    else if (repeat) w = {0, 0, 0, 1};
    else if (d.id == "umts2100" || d.id == "lte800" || d.id == "b700") w = {1, 1, 1, 0};
    else if (d.id == "ext1800") w = {0, 0.5f, 0, 1};
    else if (d.extra) w = {1, 0, 1, 0};
    share(pool, w, lic == 3600 ? 10.f : 5.f);
  }
  for (auto& [a, b] : freeOf({{lo, hi}})) seg.push_back({a, b, -1});
  std::sort(seg.begin(), seg.end(), [](const BandSeg& a, const BandSeg& b) { return a.lo < b.lo; });
  std::vector<BandSeg> out;   // sąsiednie bloki tego samego operatora razem
  for (auto& s : seg)
    if (!out.empty() && out.back().op == s.op && std::abs(out.back().hi - s.lo) < 0.01f) out.back().hi = s.hi;
    else if (s.hi - s.lo > 0.01f) out.push_back(s);
  return out;
}
