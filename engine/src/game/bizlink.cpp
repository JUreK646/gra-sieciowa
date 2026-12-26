// Łącza biznesowe po radiolinii. Firmy z okolicy same zamawiają łącze (poczta, program Oferta → Łącza dla firm). Gracz wybiera, z której
// stacji (BTS-a) pójdzie radiolinia, jaki to będzie sprzęt i kto go montuje: monterzy albo gracz osobiście (antena na wieży, antena na
// maszcie firmy, ustawienie na sygnał). Potem firma płaci abonament, a jej ruch idzie przez dosył stacji i łącze główne bazy.

#include "core/audio.h"
#include "core/core.h"
#include "game/fiber_util.h"
#include <GLFW/glfw3.h>
#include <random>
using namespace fib;

namespace {
struct Shell { const char* proto; float hx, hz, eave, top; };   // ściany, wysokość ściany w narożniku i najwyższy punkt dachu (generate_map01.py)
constexpr Shell SHELLS[] = {{"shop", 7.f, 6.f, 4.2f, 5.0f}, {"townhouse", 5.f, 7.f, 10.8f, 13.6f}, {"house_modern", 5.f, 5.f, 6.0f, 6.6f}, {"block", 23.f, 6.f, 15.0f, 15.9f}};
const Shell* shellOf(const std::string& p) {
  for (auto& s : SHELLS)
    if (p == s.proto) return &s;
  return nullptr;
}
const std::vector<std::string>& firmNames(const std::string& proto) {
  static const std::vector<std::string> SHOP{"Hurtownia Dębina", "Delikatesy Malina", "Skład budowlany Murarz", "Market Zakątek", "Salon meblowy Olcha", "Auto-części Tłok",
                                             "Hurtownia spożywcza Kłos", "Centrum ogrodnicze Paproć", "Sklep AGD Iskra", "Hurtownia opon Bieżnik"},
      TOWN{"Kancelaria Wronka i Wspólnicy", "Biuro rachunkowe Bilans-Plus", "Redakcja „Głos Powiatu”", "Bank Wilga – oddział", "Przychodnia Zdrowie", "Hotel Pod Lipą",
           "Towarzystwo Ubezpieczeń Parasol", "Biuro podróży Kompas", "Notariat Stary Rynek", "Laboratorium Analiza"},
      HOUSE{"Studio projektowe Kreska", "Firma transportowa Szlak", "Drukarnia Litera", "Pracownia programów Bit i Spółka", "Pensjonat Zacisze", "Gabinet dentystyczny Perełka",
            "Stolarnia Wiór", "Biuro geodezyjne Reper", "Serwis komputerowy Enter", "Zakład mięsny Wędzonka"},
      BLOCK{"Spółdzielnia mieszkaniowa Nowy Dom", "Centrum szkoleń Kurs", "Zakład opieki Senior", "Administracja osiedla Topola"};
  return proto == "shop" ? SHOP : proto == "townhouse" ? TOWN : proto == "block" ? BLOCK : HOUSE;
}
std::mt19937& rng() {
  static std::mt19937 r(std::random_device{}());
  return r;
}
float U(float a = 0.f, float b = 1.f) { return std::uniform_real_distribution<float>(a, b)(rng()); }
std::string zlB(double v) {
  std::string s = std::to_string(long(std::llround(v)));
  for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), " ");
  return s + " zł";
}
std::string dayB(double m) {
  const GameDate d = gameDate(m);
  char b[32];
  std::snprintf(b, sizeof(b), "%02d.%02d.%d", d.day, d.month, d.year);
  return b;
}
float yearB(double m) {
  const GameDate d = gameDate(m);
  return float(d.year) + float(d.yday) / 365.f;
}

// drzewa i budynki w kratkach 32 m: przeszkody na drodze radiolinii
struct Block { vec2 c; float r, top; int growth; };
struct BlockGrid {
  std::string key;
  std::unordered_map<long, std::vector<Block>> cell;
  static long id(float x, float z) { return long(std::floor(x / 32.f)) * 100003L + long(std::floor(z / 32.f)); }
};
const BlockGrid& blocksOf(const MapData& m, const std::string& id) {
  static BlockGrid G;
  if (G.key == id) return G;
  G = BlockGrid{};
  G.key = id;
  std::unordered_map<long, int> grow;   // domy, które dopiero powstaną: indeks w planie rozwoju
  auto gk = [](float x, float z) { return std::lround(x * 2.f) * 1000003L + std::lround(z * 2.f); };
  const auto& GR = m.base.station.growth;
  for (size_t i = 0; i < GR.size(); i++) grow[gk(GR[i].pos.x, GR[i].pos.z)] = int(i);
  for (auto& g : m.groups) {
    const std::string& p = g.proto;
    const bool tree = p.rfind("tree", 0) == 0, bld = p.rfind("house", 0) == 0 || p == "block" || p == "shop" || p == "townhouse" || p == "church" || p == "barn";
    if (!tree && !bld) continue;
    const auto mi = m.meshes.find(p);
    if (mi == m.meshes.end()) continue;
    const float h = mi->second.bmax.y, half = std::min(mi->second.bmax.x - mi->second.bmin.x, mi->second.bmax.z - mi->second.bmin.z) * 0.5f;
    for (int k = 0; k < g.count; k++) {
      const float* d = &m.instances[size_t(g.offset + k) * size_t(m.instStride)];
      const float s = d[4] > 0.01f ? d[4] : 1.f;
      const auto it = bld ? grow.find(gk(d[0], d[2])) : grow.end();
      G.cell[BlockGrid::id(d[0], d[2])].push_back({vec2(d[0], d[2]), half * s * (tree ? 0.6f : 1.f), d[1] + h * s * (tree ? 0.93f : 1.f), it != grow.end() ? it->second : -1});
    }
  }
  return G;
}
}  // namespace

// ------------------------------------------------------------------ oferta: czego chcą firmy i ile płacą

std::vector<int> Game::bizSpeeds(float y) {
  if (y < 2004) return {2, 2, 4, 8};
  if (y < 2008) return {2, 4, 8, 16};
  if (y < 2012) return {10, 20, 50, 100};
  if (y < 2016) return {50, 100, 200, 300};
  if (y < 2020) return {100, 300, 500, 1000};
  return {300, 600, 1000, 2000};
}

int Game::bizRef(int mbps, float y) {   // ile za takie łącze płaci się miesięcznie w tym roku
  static const vec3 K[] = {{2000, 6900, 2}, {2005, 5400, 5}, {2010, 4300, 20}, {2015, 3900, 100}, {2020, 3900, 300}, {2026, 4300, 600}, {2036, 5200, 1500}};
  float base = K[0].y, ref = K[0].z;
  for (size_t i = 0; i + 1 < std::size(K); i++)
    if (y >= K[i].x) {
      const float t = std::min((y - K[i].x) / (K[i + 1].x - K[i].x), 1.f);
      base = glm::mix(K[i].y, K[i + 1].y, t), ref = std::exp(glm::mix(std::log(K[i].z), std::log(K[i + 1].z), t));
    }
  return int(std::lround(base * std::pow(float(mbps) / ref, 0.45f) / 50.f)) * 50;
}

std::string Game::bizSpeed(int m) { return m >= 1000 && m % 1000 == 0 ? std::to_string(m / 1000) + " Gbit/s" : std::to_string(m) + " Mbit/s"; }

Game::BizLink* Game::bizFind(const std::string& site) {
  if (site.rfind("biz:", 0) != 0) return nullptr;
  for (auto& b : biz_)
    if (site.compare(4, std::string::npos, b.id) == 0) return &b;
  return nullptr;
}

const LinkDef* Game::bizRadio(int mbps, const std::string& from, const BizLink& L) const {   // najtańsza radiolinia z oferty, która da radę
  const float y = yearB(clock_.minutes);
  const LinkDef* best = nullptr;
  for (auto& l : linkCatalog())
    if (y >= l.from && y < l.to && l.capMbps >= float(mbps) && (!best || l.price < best->price) && bizOption(L, from, &l).ok) best = &l;
  return best;
}

std::vector<std::string> Game::bizStations() const {   // stacje, z których można pociągnąć łącze
  std::vector<std::string> v{"base"};
  for (auto& s : sites_)
    if (s.built && s.station) v.push_back(s.id);
  return v;
}

float Game::bizFeed(const std::string& from) const {   // przepustowość dosyłu stacji (0 = nie działa)
  if (from == "base") return stationNet(-1).bbuTransmission ? corePlan(corePlan_)->mbps : 0.f;
  const Site* s = findSite(from);
  return s && s->built ? backhaulMbps(*s) : 0.f;
}

// ------------------------------------------------------------------ trasa radiowa

bool Game::bizPath(vec3 a, vec3 b, float ghz, std::string* why) const {
  const BlockGrid& G = blocksOf(map_, mapId_);
  const vec2 A = xz(a), B = xz(b), d = B - A;
  const float len = std::max(glm::length(d), 1.f), lam = 0.3f / ghz;
  auto f1 = [&](float t) { return std::sqrt(lam * len * t * (1 - t)); };   // promień I strefy Fresnela
  auto no = [&](const char* what, float t) {
    if (why) {
      char q[120];
      std::snprintf(q, sizeof(q), "zasłania %s %.0f m od firmy", what, len * (1 - t));
      *why = q;
    }
    return false;
  };
  const int n = std::max(8, int(len / 14.f));
  std::set<long> seen;
  for (int i = 1; i < n; i++) {
    const float t = float(i) / float(n);
    const vec2 q = A + d * t;
    if (glm::mix(a.y, b.y, t) - map_.heightAt(q.x, q.y) < 1.5f + 0.6f * f1(t)) return no("wzniesienie", t);
    for (int cx = -1; cx <= 1; cx++)
      for (int cz = -1; cz <= 1; cz++) seen.insert(BlockGrid::id(q.x + 32.f * float(cx), q.y + 32.f * float(cz)));
  }
  for (long c : seen) {
    const auto it = G.cell.find(c);
    if (it == G.cell.end()) continue;
    for (auto& o : it->second) {
      const float t = glm::dot(o.c - A, d) / (len * len);
      if (t <= 0.f || t >= 1.f) continue;
      const float off = glm::length(o.c - (A + d * t));
      if (off > o.r + 0.6f * f1(t)) continue;
      if (glm::mix(a.y, b.y, t) > o.top + 0.4f * f1(t)) continue;
      if (glm::length(o.c - A) < 12.f) continue;   // przy samej wieży: drzewo stoi pod anteną, nie przed nią
      if (o.growth >= 0 && size_t(o.growth) < growth_.size() && !growth_[size_t(o.growth)].shown) continue;
      return no(o.r > 4.f ? "budynek" : "drzewo", t);
    }
  }
  return true;
}

vec3 Game::bizTop(const BizLink& L) const { return vec3(L.p.x, L.roof + 1.0f + L.mast, L.p.z); }

Game::BizOption Game::bizOption(const BizLink& L, const std::string& from, const LinkDef* l) const {
  BizOption R;
  if (from != "base") {
    const Site* s = findSite(from);
    if (!s || !s->built || !s->station) return R.why = "stacja nie jest gotowa", R;
  }
  const vec3 top = siteTop(from);
  R.km = glm::length(xz(top) - xz(L.p)) / 1000.f;
  R.feed = bizFeed(from);
  const Site* s = findSite(from);
  const bool roof = s && s->tower == "tower_roof6";
  int n = 0;
  for (auto& q : biz_) n += q.from == from && q.state > 0 && q.id != L.id;
  R.drop = L.state > 0 && L.from == from ? L.drop : linkDrop(from, "", true);
  if (n >= 8 || (roof && R.drop > 1.5f)) return R.why = "na maszcie nie ma już miejsca", R;
  if (!roof && top.y - R.drop < map_.heightAt(top.x, top.z) + 7.f) return R.why = "na wieży nie ma już miejsca", R;
  if (R.feed <= 0) return R.why = "stacja nie ma łącza do sieci", R;
  if (R.feed < float(L.mbps)) return R.why = std::string(from == "base" ? "łącze główne" : "dosył stacji") + " ma tylko " + mbpsText(R.feed) + " Mbit/s", R;
  if (!l) return R;
  if (l->capMbps < float(L.mbps)) return R.why = "za wolna radiolinia", R;
  if (R.km > l->maxKm) return R.why = "za daleko dla tej radiolinii", R;
  BizLink q = L;
  for (float m : {0.f, 1.5f, 3.f, 4.5f}) {   // wyższy maszt na budynku, gdy coś zasłania
    q.mast = m;
    if (!bizPath(top - vec3(0, R.drop, 0), bizTop(q), l->ghz, &R.why)) continue;
    R.ok = true, R.mast = m, R.why.clear();
    break;
  }
  return R;
}

Game::LinkAim Game::bizAim(const BizLink& L) const {
  LinkAim r;
  const vec3 a = siteTop(L.from) - vec3(0, L.drop, 0), b = bizTop(L);
  const vec2 h = xz(b) - xz(a);
  const float d = std::max(glm::length(h), 1.f);
  const vec3 n(h.x / d, 0, h.y / d);
  r.ma = linkMount(L.from, n, a.y);
  r.pa = r.ma.pipe, r.pb = b;
  r.mb.pipe = r.mb.lo = r.mb.hi = b;
  r.km = d / 1000.f;
  const vec2 e = xz(r.pb) - xz(r.pa);
  const float dd = std::max(glm::length(e), 1.f), bulge = dd * dd / (2.f * 4.f / 3.f * 6371000.f), dh = r.pb.y - r.pa.y;
  r.elA = glm::degrees(std::atan((dh - bulge) / dd)), r.elB = glm::degrees(std::atan((-dh - bulge) / dd));
  r.azA = std::fmod(glm::degrees(std::atan2(e.x, -e.y)) + 360.f, 360.f);
  r.azB = std::fmod(r.azA + 180.f, 360.f);
  if (const LinkDef* l = linkFind(L.model)) {
    const float D = l->proto == "rl_flexihopper" || l->proto == "rl_wavence" ? 0.3f : l->proto == "rl_ml6352" ? 0.32f : l->proto == "rl_tn7" || l->proto == "rl_rtn13" ? 1.2f : 0.6f;
    const float lam = 0.3f / l->ghz;
    r.gainDbi = 10.f * std::log10(0.55f * std::pow(3.14159265f * D / lam, 2.f));
    r.rslDbm = (l->ghz > 60 ? 10.f : 18.f) + 2.f * r.gainDbi - 92.45f - 20.f * std::log10(l->ghz) - 20.f * std::log10(std::max(r.km, 0.01f)) - 1.f;
    r.thrDbm = -90.f + 10.f * std::log10(std::max(l->capMbps, 2.f) / 2.f);
    r.marginDb = r.rslDbm - r.thrDbm;
  }
  return r;
}

float Game::bizBeam(const BizLink& L) const {   // szerokość wiązki anteny (°); szeroka na tyle, żeby dało się trafić kółkiem myszy
  const LinkDef* l = linkFind(L.model);
  if (!l) return 2.f;
  const float D = l->proto == "rl_flexihopper" || l->proto == "rl_wavence" || l->proto == "rl_ml6352" ? 0.3f : l->proto == "rl_tn7" || l->proto == "rl_rtn13" ? 1.2f : 0.6f;
  return std::clamp(70.f * 0.3f / l->ghz / D, 1.2f, 4.f);
}

float Game::bizRsl(const BizLink& L) const {
  const float e = L.off / bizBeam(L);
  return std::max(bizAim(L).rslDbm - std::min(12.f * e * e, 24.f + 2.5f * std::abs(e)), -99.f);
}

// ------------------------------------------------------------------ nowe zamówienia

bool Game::bizNewOrder() {
  const float y = yearB(clock_.minutes);
  const RoadGraph& G = graphOf(map_, mapId_);
  const auto& GR = map_.base.station.growth;
  std::vector<std::string> st;
  for (auto& s : bizStations())
    if (bizFeed(s) > 0) st.push_back(s);
  if (st.empty()) return false;
  const float w = U();
  const std::string want = w < 0.35f ? "shop" : w < 0.65f ? "townhouse" : w < 0.92f ? "house_modern" : "block";
  std::vector<RoadGraph::Bld> C;
  auto near = [&](vec3 p) {
    for (auto& s : st)
      if (glm::length(xz(siteTop(s)) - xz(p)) < 5000.f) return true;
    return false;
  };
  for (auto& b : G.blds) {
    if (b.proto != want || b.scale < 0.05f || !near(b.p)) continue;
    bool grow = false;
    for (auto& g : GR) grow |= std::abs(g.pos.x - b.p.x) < 0.3f && std::abs(g.pos.z - b.p.z) < 0.3f;
    if (!grow) C.push_back(b);
  }
  for (size_t g = 0; g < GR.size() && g < growth_.size(); g++)
    if (GR[g].proto == want && growth_[g].shown) {
      const RoadGraph::Bld b{want, vec3(GR[g].pos.x, growth_[g].y, GR[g].pos.z), growth_[g].rot, growth_[g].scale};
      if (near(b.p)) C.push_back(b);
    }
  const Shell* S = shellOf(want);
  if (C.empty() || !S) return false;
  std::vector<std::string> names;
  for (auto& n : firmNames(want)) {
    bool used = false;
    for (auto& q : biz_) used |= q.firm == n;
    if (!used) names.push_back(n);
  }
  if (names.empty()) return false;
  const std::vector<int> sp = bizSpeeds(y);
  for (int tryN = 0; tryN < 24; tryN++) {
    const RoadGraph::Bld& b = C[size_t(U() * float(C.size())) % C.size()];
    BizLink L;
    bool busy = false;
    for (auto& q : biz_) busy |= glm::length(xz(q.p) - xz(b.p)) < 30.f;
    if (busy) continue;
    // maszt na ścianie szczytowej, przy narożniku, do którego da się podejść
    const float c = std::cos(b.rot), s = std::sin(b.rot);
    auto W = [&](float x, float z) { return vec2(x * c + z * s, -x * s + z * c); };
    bool spot = false;
    for (int k = 0; k < 4 && !spot; k++) {
      const float sx = k & 1 ? 1.f : -1.f, sz = k & 2 ? -1.f : 1.f;
      const vec2 at = xz(b.p) + W(sx * (S->hx * b.scale + 0.45f), sz * (S->hz * b.scale - 0.75f)), o = W(sx, 0), stand = at + o * 0.9f;
      const float g = map_.heightAt(stand.x, stand.y);
      bool bad = std::abs(g - b.p.y) > 1.6f || onRoad(map_, stand, 0.3f);
      for (float lv : map_.waterLevels) bad |= g < lv + 0.3f;
      bad |= glm::length(wq_.collide(stand, 0.4f, g + 0.1f) - stand) > 0.02f;
      if (bad) continue;
      L.p = vec3(at.x, map_.heightAt(at.x, at.y), at.y), L.out = vec3(o.x, 0, o.y);
      L.wall = b.p.y + S->eave * b.scale, L.roof = b.p.y + S->top * b.scale;
      spot = true;
    }
    if (!spot) continue;
    int m = sp[std::min(size_t(U() * U() * float(sp.size())), sp.size() - 1)];
    const float core = corePlan(corePlan_)->mbps;
    if (float(m) > core && U() < 0.75f) m = sp[0];
    L.mbps = m;
    bool any = false;
    for (auto& f : st) any = any || bizRadio(float(m) > bizFeed(f) ? 0 : m, f, L) != nullptr;   // choć z jednej stacji jest widoczność
    if (!any) {
      BizLink q = L;
      q.mbps = 1;
      for (auto& f : st) any = any || (bizFeed(f) < float(m) && bizRadio(1, f, q) != nullptr);
      if (!any) continue;
    }
    L.id = std::to_string(++bizSeq_);
    L.firm = names[size_t(U() * float(names.size())) % names.size()];
    const int t = townOf(xz(b.p));
    L.town = t >= 0 ? map_.towns[size_t(t)].name : "okolica";
    L.price = int(std::lround(float(bizRef(m, y)) * U(0.88f, 1.12f) / 50.f)) * 50;
    L.fee = int(std::lround(float(L.price) * U(1.8f, 2.6f) / 500.f)) * 500;
    L.months = U() < 0.5f ? 24 : 36;
    L.until = clock_.minutes + 45 * 1440.0;
    biz_.push_back(L);
    mail(L.firm, "Zamówienie: łącze " + bizSpeed(m) + " dla firmy",
         "Potrzebujemy stałego łącza " + bizSpeed(m) + " w miejscowości " + L.town + ". Światłowodu tu nie ma, więc prosimy o radiolinię z Państwa stacji. Płacimy " + zlB(L.fee) +
             " za instalację i " + zlB(L.price) + " miesięcznie, umowa na " + std::to_string(L.months) + (L.months == 36 ? " miesięcy" : " miesiące") + ". Czekamy na odpowiedź do " + dayB(L.until) +
             " (program Oferta → Łącza dla firm).");
    toast("Poczta: " + L.firm + " zamawia łącze " + bizSpeed(m));
    audio::play("notify", 0.5f);
    return true;
  }
  return false;
}

// stacje i radiolinie do wyboru w programie Oferta (liczone od nowa, gdy coś się zmieni – trasa radiowa to kilkaset próbek)
void Game::bizRefresh(const BizLink& L) {
  auto key = [&] {
    std::string k = L.id + ":" + std::to_string(L.state) + bizFrom_ + ":" + std::to_string(long(clock_.minutes / 360.0)) + ":" + std::to_string(sites_.size()) + ":" + corePlan_;
    for (auto& b : biz_) k += b.from + std::to_string(b.state);
    return k;
  };
  if (key() == bizKey_) return;
  const float y = yearB(clock_.minutes);
  auto radios = [&](const std::string& from) {
    std::vector<std::pair<const LinkDef*, BizOption>> v;
    for (auto& l : linkCatalog())
      if (y >= l.from && y < l.to) v.push_back({&l, bizOption(L, from, &l)});
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.second.ok != b.second.ok ? a.second.ok : a.first->price < b.first->price; });
    return v;
  };
  bizRows_.clear();
  for (auto& s : bizStations()) {
    BizRow r;
    r.from = s;
    const auto v = radios(s);
    for (auto& [l, o] : v)
      if (o.ok || l->capMbps >= float(L.mbps) || !r.l) {   // powód odmowy: od radiolinii, która ma dość przepustowości
        const bool better = !r.l || (r.l->capMbps < float(L.mbps) && l->capMbps >= float(L.mbps)) || l->maxKm > r.l->maxKm;
        if (o.ok || better) r.o = o, r.l = l;
        if (o.ok) break;
      }
    bizRows_.push_back(r);
  }
  std::stable_sort(bizRows_.begin(), bizRows_.end(), [](const BizRow& a, const BizRow& b) { return a.o.ok != b.o.ok ? a.o.ok : a.o.km < b.o.km; });
  bool have = false;
  for (auto& r : bizRows_) have |= r.from == bizFrom_ && r.o.ok;
  if (!have) bizFrom_ = !bizRows_.empty() && bizRows_[0].o.ok ? bizRows_[0].from : "";
  bizRadios_ = bizFrom_.empty() ? std::vector<std::pair<const LinkDef*, BizOption>>{} : radios(bizFrom_);
  have = false;
  for (auto& [l, o] : bizRadios_) have |= l->model == bizModel_ && o.ok;
  if (!have) bizModel_ = !bizRadios_.empty() && bizRadios_[0].second.ok ? bizRadios_[0].first->model : "";
  bizKey_ = key();   // wybór mógł się zmienić
}

// ------------------------------------------------------------------ przyjęcie zamówienia

bool Game::bizAccept(size_t i, const std::string& from, const std::string& model, bool self, std::string* why) {
  auto no = [&](const std::string& t) {
    if (why) *why = t;
    return false;
  };
  if (i >= biz_.size() || biz_[i].state != 0) return no("To zamówienie jest już nieaktualne");
  const LinkDef* l = linkFind(model);
  if (!l) return no("Wybierz radiolinię");
  BizLink& L = biz_[i];
  const BizOption O = bizOption(L, from, l);
  if (!O.ok) return no(O.why.empty() ? "Z tej stacji nie da się poprowadzić łącza" : siteName(from) + ": " + O.why);
  const double cost = l->price + BIZ_KIT;
  if (money_ < cost) return no("Za mało na koncie: potrzeba " + zlB(cost));
  BizLink bak = L;
  L.from = from, L.model = model, L.mast = O.mast, L.drop = O.drop;
  L.state = 1, L.self = self, L.near = L.far = false, L.off = 0;
  L.ns = L.np = L.fs = L.fp = 0;
  L.ready = nextWorkTime(clock_.minutes + 2 * 1440.0);
  L.due = clock_.minutes + 45 * 1440.0;
  L.late = false;
  if (!self && !bizCrew(i, why)) {
    L = bak;
    return false;
  }
  money_ -= cost, monthCost_ += float(cost);
  ledger_.push_back({clock_.minutes, "Radiolinia dla firmy: " + L.firm, -cost});
  mail("Hurtownia TeleSprzęt", "Zestaw dla firmy " + L.firm,
       l->name + " z masztem ściennym (razem " + zlB(cost) + ") przyjedzie " + dayB(L.ready) + ": jedna antena pod wieżę " + siteName(from) + ", druga pod budynek firmy. " +
           (self ? "Montaż robisz osobiście. Wieża: wysięgnik, antena, kable do szafy. Firma: drabina, maszt, antena, skrzynka z zasilaniem i ustawienie na sygnał. Kolejne kroki zobaczysz na miejscu."
                 : "Montaż robią Twoi monterzy.") + " Termin uruchomienia: " + dayB(L.due) + ".");
  toast(self ? "Zestaw zamówiony, dostawa " + dayB(L.ready) : "Monterzy pojadą do firmy " + L.firm);
  audio::play("ui_click", 0.6f);
  return true;
}

bool Game::bizCrew(size_t i, std::string* why) {   // wysłanie monterów (cały montaż albo to, czego gracz nie dokończył)
  auto no = [&](const std::string& t) {
    if (why) *why = t;
    return false;
  };
  if (i >= biz_.size() || biz_[i].state != 1) return no("Nie ma czego montować");
  BizLink& L = biz_[i];
  std::vector<int> crew;
  for (int k = 0; k < int(staff_.size()) && crew.size() < 2; k++)
    if (!workerBusy(k)) crew.push_back(k);
  if (crew.size() < 2) return no(staff_.empty() ? "Nie masz monterów – zatrudnij ich w programie Kadry" : staff_.size() < 2 ? "Praca na wysokości: potrzeba dwóch monterów" : "Monterzy są zajęci – potrzeba dwóch wolnych");
  StaffJob j;
  j.site = "biz:" + L.id;
  j.crew = crew;
  auto step = [&](int kind, float h) {
    JobStep s;
    s.kind = kind, s.hours = h;
    j.steps.push_back(s);
  };
  if (!L.near) step(9, 5.f);
  if (!L.far) step(10, 4.f);
  step(11, 1.5f);
  const float km = glm::length(xz(L.near ? L.p : siteTop(L.from)) - xz(map_.base.garage)) / 1000.f * 1.3f;
  j.arrive = nextWorkTime(std::max(clock_.minutes, L.ready)) + (25.0 + km / 45.0 * 60.0) * officeTime();
  jobs_.push_back(j);
  L.self = false;
  return true;
}

bool Game::bizUndo(size_t i, std::string* why) {   // wycofanie wyboru, dopóki nic nie wisi: zestaw wraca do hurtowni
  if (i >= biz_.size()) return false;
  BizLink& L = biz_[i];
  bool work = L.near || L.far || L.ns > NS_ARM || L.fs > FS_LADDER;
  for (auto& j : jobs_) work |= j.site == "biz:" + L.id && j.state == 1;
  if (L.state != 1 || work) {
    if (why) *why = "Montaż już trwa";
    return false;
  }
  jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [&](const StaffJob& j) { return j.site == "biz:" + L.id; }), jobs_.end());
  if (const LinkDef* l = linkFind(L.model)) {
    money_ += l->price + BIZ_KIT, monthCost_ -= float(l->price + BIZ_KIT);
    ledger_.push_back({clock_.minutes, "Zwrot zestawu: " + L.firm, double(l->price + BIZ_KIT)});
  }
  L.state = 0, L.from.clear(), L.model.clear();
  L.until = std::max(L.until, clock_.minutes + 14 * 1440.0);
  return true;
}

void Game::bizEnd(size_t i, bool sell) {   // koniec: anteny zdjęte, sprzęt częściowo odkupiony
  if (i >= biz_.size()) return;
  const BizLink L = biz_[i];
  jobs_.erase(std::remove_if(jobs_.begin(), jobs_.end(), [&](const StaffJob& j) { return j.site == "biz:" + L.id; }), jobs_.end());
  if (const LinkDef* l = linkFind(L.model); l && sell && L.state > 0) {
    const double back = std::round(l->price * (L.state == 3 ? 0.3 : 0.6) / 100.0) * 100.0;
    money_ += back, monthIncome_ += float(back);
    ledger_.push_back({clock_.minutes, "Odkup radiolinii: " + L.firm, back});
  }
  biz_.erase(biz_.begin() + long(i));
  bizLadder_ = bizLadder_ == int(i) ? -1 : bizLadder_ > int(i) ? bizLadder_ - 1 : bizLadder_;
  bizDo_ = 0, bizIdx_ = -1;
  bizPick_ = -1;
}

void Game::bizOn(BizLink& L) {
  L.state = 3, L.near = L.far = true, L.off = 0, L.down = 0;
  L.since = clock_.minutes;
  L.until = clock_.minutes + L.months * 30.4 * 1440.0;
  const double fee = L.late ? 0 : L.fee;
  money_ += fee, monthIncome_ += float(fee);
  if (fee > 0) ledger_.push_back({clock_.minutes, "Instalacja łącza: " + L.firm, fee});
  mail(L.firm, "Łącze działa – dziękujemy",
       "Radiolinia ze stacji " + siteName(L.from) + " działa, mamy pełne " + bizSpeed(L.mbps) + ". " + (fee > 0 ? "Opłata za instalację " + zlB(fee) + " jest już na koncie. " : "Za opóźnienie nie płacimy za instalację. ") +
           "Abonament " + zlB(L.price) + " miesięcznie, umowa do " + dayB(L.until) + ".");
  toast("Łącze działa: " + L.firm + ", +" + zlB(L.price) + "/mies.");
  audio::play("notify", 0.6f);
  int n = 0;
  for (auto& q : biz_) n += q.state == 3;
  if (n == 1 || n == 5 || n == 10)
    addNews((opName_ == "Twój operator" ? std::string("Lokalny operator") : opName_) + " podłącza firmy radioliniami",
            (n == 1 ? "Pierwsza firma w okolicy (" + L.town + ") dostała" : "Już " + std::to_string(n) + " firm z okolicy ma") + std::string(" stałe łącze przez antenę na dachu. Radiolinia dociera tam, gdzie nikt nie "
            "ułożył światłowodu, a montaż trwa jeden dzień."));
}

// ------------------------------------------------------------------ ruch, przychód, upływ czasu

float Game::bizMbps(const BizLink& L, bool busy) const {
  if (L.state != 3) return 0;
  if (busy) return 0.3f * float(L.mbps);
  const GameDate d = gameDate(clock_.minutes);
  const bool work = d.wday != 0 && d.wday != 6 && d.hourF >= 8 && d.hourF < 17;
  return float(L.mbps) * (work ? 0.3f : 0.05f);
}

float Game::bizMonth() const {
  float v = 0;
  for (auto& L : biz_)
    if (L.state == 3 && L.down <= 0) v += float(L.price);
  return v;
}

float Game::bizFees() const {   // opłaty za częstotliwości i prąd
  float v = 0;
  for (auto& L : biz_)
    if (const LinkDef* l = L.state == 3 ? linkFind(L.model) : nullptr) v += float(l->feeMonth) + 40.f;
  return v;
}

void Game::bizHours(float hours) {
  const double now = clock_.minutes;
  const float y = yearB(now);
  int open = 0;
  for (auto& L : biz_) open += L.state == 0;
  if (open < 3 && firstOnAir_ >= 0) {
    const float n = float(bizStations().size());
    const float days = bizSeq_ == 0 ? 6.f : 56.f / (std::clamp(0.7f + 0.15f * n, 0.8f, 1.8f) * (1.f + 0.7f * awareness_));
    if (U() < 1.f - std::exp(-hours / (24.f * days))) bizNewOrder();
  }
  for (size_t i = 0; i < biz_.size();) {
    BizLink& L = biz_[i];
    if (L.state == 0 && now > L.until) {
      mail(L.firm, "Rezygnujemy z łącza", "Nie dostaliśmy odpowiedzi na nasze zamówienie. Poszukamy innego rozwiązania.");
      bizEnd(i, false);
      continue;
    }
    if (L.state > 0 && L.from != "base" && !findSite(L.from)) {   // stacja zniknęła z sieci
      mail(L.firm, "Koniec umowy", "Stacja, z której szło nasze łącze, już nie istnieje. Rozwiązujemy umowę.");
      bizEnd(i, true);
      continue;
    }
    if (L.state == 1) {
      bool job = false;
      for (auto& j : jobs_) job |= j.site == "biz:" + L.id;
      if (!job) L.self = true;   // nikt nie jedzie: montaż czeka na gracza
      if (now > L.due && !L.late) {
        L.late = true;
        mail(L.firm, "Łącze jest spóźnione", "Termin minął " + dayB(L.due) + ". Opłaty za instalację (" + zlB(L.fee) + ") już nie zapłacimy, a jeśli łącze nie ruszy w ciągu 30 dni, rezygnujemy.");
      }
      if (now > L.due + 30 * 1440.0) {
        mail(L.firm, "Rezygnujemy z łącza", "Czekaliśmy zbyt długo. Sprzęt odkupi hurtownia.");
        bizEnd(i, true);
        continue;
      }
    }
    if (L.state == 3) {
      const float feed = bizFeed(L.from);
      const bool up = feed > 0;
      if (!up) {
        const float was = L.down;
        L.down += hours;
        if (was < 24.f && L.down >= 24.f)
          mail(L.firm, "Awaria łącza", "Od doby nie mamy internetu – stacja " + siteName(L.from) + " nie ma połączenia z siecią. Za czas awarii nie płacimy, a po trzech tygodniach rozwiążemy umowę.");
        if (L.down > 504.f) {
          mail(L.firm, "Rozwiązujemy umowę", "Łącze nie działa od trzech tygodni. Przechodzimy do innego dostawcy.");
          toast(L.firm + " rozwiązuje umowę");
          bizEnd(i, true);
          continue;
        }
      } else if (L.down > 0) {
        if (L.down >= 24.f) mail(L.firm, "Łącze znowu działa", "Dziękujemy, wszystko wróciło do normy.");
        L.down = 0;
      }
      if (now > L.until) {   // nowa umowa po cenach z tego roku; szybciej, jeśli radiolinia i dosył dadzą radę
        const LinkDef* l = linkFind(L.model);
        const int old = L.mbps;
        for (int m : bizSpeeds(y))
          if (l && m > L.mbps && float(m) <= l->capMbps && float(m) <= feed && L.mbps == old) L.mbps = m;
        L.price = bizRef(L.mbps, y), L.months = 24, L.until = now + 24 * 30.4 * 1440.0;
        mail(L.firm, "Przedłużamy umowę", "Zostajemy na kolejne 24 miesiące: " + bizSpeed(L.mbps) + " za " + zlB(L.price) + " miesięcznie" + (L.mbps > old ? " (dotąd " + bizSpeed(old) + ")." : "."));
      }
    }
    i++;
  }
}

// ------------------------------------------------------------------ montaż przez monterów

void Game::bizStep(const std::string& site, int kind) {
  BizLink* L = bizFind(site);
  if (!L) return;
  if (kind == 9) L->near = true;
  if (kind == 10) L->far = true, L->off = 0;
  if (kind == 11 && L->state == 1) bizOn(*L);
}

// ------------------------------------------------------------------ rysowanie (montaż własny, anteny i kable: bizwork.cpp)

std::vector<vec3> Game::smoothBiz(const std::vector<vec3>& key) {   // zaokrąglone załamania
  std::vector<vec3> o{key.front()};
  for (size_t i = 1; i + 1 < key.size(); i++) {
    const vec3 u = key[i - 1] - key[i], v = key[i + 1] - key[i];
    const float lu = glm::length(u), lv = glm::length(v), cut = std::min({0.12f, lu * 0.45f, lv * 0.45f});
    if (cut < 0.006f || glm::dot(u, v) < -0.985f * lu * lv) {
      o.push_back(key[i]);
      continue;
    }
    const vec3 a = key[i] + u / lu * cut, b = key[i] + v / lv * cut;
    for (int q = 0; q <= 4; q++) {
      const float t = float(q) / 4.f;
      o.push_back(glm::mix(glm::mix(a, key[i], t), glm::mix(key[i], b, t), t));
    }
  }
  o.push_back(key.back());
  return o;
}

bool Game::bizVan(const BizLink& L, vec3& pos, float& yaw) const {   // auto przy najbliższej drodze
  float best = 1e9f;
  const vec2 q = xz(L.p);
  for (auto& r : map_.roads)
    for (size_t k = 0; k + 1 < r.points.size(); k++) {
      const vec2 a = xz(r.points[k]), b = xz(r.points[k + 1]);
      const float d = segDist(q, a, b);
      if (d >= best) continue;
      best = d;
      const vec2 e = b - a, dir = glm::normalize(e + vec2(1e-5f, 0)), c = a + e * std::clamp(glm::dot(q - a, e) / std::max(glm::dot(e, e), 1e-4f), 0.f, 1.f), n(-dir.y, dir.x);
      const vec2 p = c + n * (glm::dot(q - c, n) < 0 ? -1.f : 1.f) * std::max(r.halfWidth - 1.2f, 0.f);
      pos = vec3(p.x, r.points[k].y, p.y), yaw = std::atan2(dir.x, dir.y);
    }
  return best < 400.f;
}

void Game::bizModels(std::vector<std::pair<std::string, mat4>>& out) const {
  auto man = [&](vec2 p, float y, vec2 f) { out.push_back({"worker", glm::rotate(glm::translate(mat4(1), vec3(p.x, y, p.y)), std::atan2(f.x, f.y), vec3(0, 1, 0))}); };
  for (size_t i = 0; i < biz_.size(); i++) {
    const BizLink& L = biz_[i];
    if (L.state < 1) continue;
    const float g = map_.heightAt(L.p.x, L.p.z);
    const vec2 o = xz(L.out), foot = xz(L.p);
    if (glm::length(vec2(cam_.position.x, cam_.position.z) - foot) < 700.f) {
      const vec3 top = bizTop(L);
      const int fs = fsOf(L);
      const float lo = L.wall - 1.9f, h = top.y + 0.5f - lo;
      if (fs > FS_LOW) out.push_back({"rl_firma_uchwyt", bizWall(L, L.wall - 1.55f)});
      if (fs > FS_HIGH) out.push_back({"rl_firma_uchwyt", bizWall(L, L.wall - 0.35f)});
      if (fs > FS_MAST) {
        out.push_back({"rl_firma_rura", glm::scale(bizWall(L, lo), vec3(1, h, 1))});
        const LinkAim A = bizAim(L);
        out.push_back({"rl_firma_czub", glm::rotate(glm::translate(mat4(1), top + vec3(0, 0.5f, 0)), 3.14159265f - glm::radians(A.azB + L.off), vec3(0, 1, 0))});
      }
      if (fs > FS_PLUG)
        for (float y = lo + 0.9f; y < top.y - 0.95f; y += 0.8f) out.push_back({"rl_firma_opaska", bizWall(L, y)});
      if (fs > FS_BOX) {   // skrzynka i drzwi na zawiasie po lewej
        const mat4 w = bizWall(L, g + 1.55f, BIZ_BOX);
        const float e = L.door * L.door * (3 - 2 * L.door);
        out.push_back({"rl_firma_skrzynka", w});
        out.push_back({"rl_firma_drzwi", glm::rotate(glm::translate(w, vec3(-0.207f, 0, -0.27f)), -1.95f * e, vec3(0, 1, 0))});
      }
      if (fs < FS_WIRE && L.state == 1 && clock_.minutes >= L.ready) out.push_back({"item_box_ant", glm::rotate(glm::translate(mat4(1), bizKitFirm(L)), std::atan2(o.x, o.y), vec3(0, 1, 0))});
      int kind = 0;
      for (auto& j : jobs_)
        if (j.site == "biz:" + L.id && j.state == 1 && j.step < j.steps.size()) kind = j.steps[j.step].kind;
      if ((L.state == 1 && L.fs > FS_LADDER) || bizLadder_ == int(i)) {   // drabina: odcinki po metrze, stopy i dystanse do ściany
        const float base = bizLadderFoot(L).y, H = bizLadderTop(L);
        out.push_back({"rl_firma_stopy", bizWall(L, base, -0.54f)});
        for (float y = 0.03f; y < H - 0.05f; y += 1.f) out.push_back({"rl_firma_drabina", glm::scale(bizWall(L, base + y, -0.54f), vec3(1, std::min(H - y, 1.f), 1))});
        for (float y = L.wall - 0.5f; y > base + 1.2f; y -= 2.4f) out.push_back({"rl_firma_lacznik", bizWall(L, y, -0.54f)});
      } else if (kind >= 10) out.push_back({"fib_drabina", glm::rotate(glm::translate(mat4(1), vec3(foot.x, g, foot.y)), std::atan2(o.x, o.y), vec3(0, 1, 0))});
      if (kind >= 10 && staffAtWork()) {
        man(foot + o * 0.52f, g + 4.75f, -o);
        const vec2 q = foot + o * 1.5f + vec2(o.y, -o.x) * 1.3f;
        man(q, map_.heightAt(q.x, q.y), -o);
      }
    }
    if (!L.near && L.state == 1) {
      const int st = L.from == "base" ? -1 : siteIndex(L.from);
      const StationData& S = st == activeStation_ ? map_.base.station : st < 0 ? baseStore_.st : sites_[size_t(st)].store.st;
      if (!S.valid) continue;
      vec3 c(0);
      for (int k = 0; k < S.platformN; k++) c += S.platform[k] / float(std::max(S.platformN, 1));
      const vec3 kit = bizKitTower(L);
      const vec2 away = glm::normalize(xz(S.ladderBottom) - xz(c) + vec2(1e-4f, 0)), at = xz(kit);
      if (clock_.minutes >= L.ready && L.ns == NS_KIT) out.push_back({"item_box_ant", glm::translate(mat4(1), kit)});
      for (auto& j : jobs_)   // monterzy na wieży: jedna osoba na pomoście, druga na dole
        if (j.site == "biz:" + L.id && j.state == 1 && j.step < j.steps.size() && j.steps[j.step].kind == 9 && staffAtWork()) {
          const vec2 f = glm::normalize(foot - xz(c) + vec2(1e-4f, 0)), up = xz(c) + f * 0.45f, w = at + away * 1.3f;
          man(up, S.platformH, f);
          man(w, wq_.groundHeight(w.x, w.y, S.ladderBottom.y + 1.f), -away);
        }
    }
  }
}

// ------------------------------------------------------------------ test

void Game::bizTest() {   // BIZ_TEST=<stacja, −1 baza>:<0 zamówienie, 1 przyjęte – ja, 2 monterzy, 3 działa>[:etap 0–3]; BIZ_CAM=<ujęcie 0 firma, 1 antena, 2 wieża, 3 firma z daleka>
  static const char* bt = std::getenv("BIZ_TEST");
  static const char* bc = std::getenv("BIZ_CAM");
  if (state_ != State::Playing) return;
  if (bt && frameNo_ == 12) {
    int st = -1, mode = 3, part = 0;
    std::sscanf(bt, "%d:%d:%d", &st, &mode, &part);
    money_ = std::max(money_, 3e6);
    const float y = yearB(clock_.minutes);
    const double t0 = core::now();
    int made = 0;
    for (int k = 0; k < 12 && made < 3; k++) made += bizNewOrder();
    LOG("biz: rok %.1f, zamówień %d (%.0f ms), stacji %zu", y, made, (core::now() - t0) * 1000.0, bizStations().size());
    for (auto& L : biz_) {
      LOG("  %s %s, %s: %s za %d zł (instalacja %d), dach %.1f, stan %d", L.id.c_str(), L.firm.c_str(), L.town.c_str(), bizSpeed(L.mbps).c_str(), L.price, L.fee, L.roof - L.p.y, L.state);
      for (auto& f : bizStations()) {
        const LinkDef* l = bizRadio(L.mbps, f, L);
        const BizOption O = bizOption(L, f, l ? l : &linkCatalog()[0]);
        LOG("    z %s: %.2f km, dosył %.0f, %s, maszt %.1f, zejście %.1f %s", siteName(f).c_str(), O.km, O.feed, l ? l->model.c_str() : "–", O.mast, O.drop, O.why.c_str());
      }
    }
    if (mode > 0) {
      refreshCandidates();
      while (mode == 2 && staff_.size() < 2 && !candidates_.empty()) hireWorker(0, nullptr);
      for (size_t i = 0; i < biz_.size(); i++) {
        if (biz_[i].state) continue;
        std::vector<std::string> v = bizStations();
        const std::string pref = st < 0 ? "base" : sites_[size_t(st) % sites_.size()].id;
        std::stable_partition(v.begin(), v.end(), [&](const std::string& s) { return s == pref; });
        for (auto& f : v)
          if (const LinkDef* l = bizRadio(biz_[i].mbps, f, biz_[i])) {
            std::string why;
            const double m0 = money_;
            const bool ok = bizAccept(i, f, l->model, mode != 2 || i > 0, &why);
            LOG("biz przyjęcie: %s z %s, %s: %d %s, koszt %.0f", biz_[i].firm.c_str(), siteName(f).c_str(), l->name.c_str(), int(ok), why.c_str(), m0 - money_);
            if (ok) biz_[i].ready = clock_.minutes;
            break;
          }
      }
      if (!biz_.empty() && biz_[0].state == 1) {
        BizLink& L = biz_[0];
        if (mode == 1) L.near = part >= 1, L.far = part >= 2, L.off = part == 2 ? 6.f : 0.f;
        if (const char* s = std::getenv("BIZ_STEP")) std::sscanf(s, "%d:%d:%d:%d", &L.ns, &L.np, &L.fs, &L.fp);
        if (mode == 2 && !jobs_.empty()) {
          StaffJob& j = jobs_.back();
          j.arrive = clock_.minutes;
          if (part >= 1) L.near = true, j.step = 1;
          if (part >= 2) L.far = true, j.step = 2;
          if (part >= 3) j.work = 99;
        }
        if (mode == 3)
          for (auto& q : biz_)
            if (q.state == 1) bizOn(q);
      }
    }
  }
  bizAuto_ = std::getenv("BIZ_AUTO") != nullptr;
  if (bizAuto_ && frameNo_ > 13 && frameNo_ % 40 == 0 && !biz_.empty())
    LOG("biz ręcznie: robię %d %.0f%%, wieża %d/%x, firma %d/%x, odchyłka %.2f, sygnał %.1f, stan %d, drabina %d, „%s” „%s”", bizDo_, bizWork_ * 100.f, biz_[0].ns, unsigned(biz_[0].np), biz_[0].fs, unsigned(biz_[0].fp),
        biz_[0].off, bizRsl(biz_[0]), biz_[0].state, bizLadder_, bizText_.c_str(), bizHint_.c_str());
  if (bt && (frameNo_ == 30 || frameNo_ == 60)) {
    for (auto& L : biz_)
      LOG("biz %s: stan %d, z %s, bliższy %d, dalszy %d, odchyłka %.1f, sygnał %.1f z %.1f dBm (zapas %.0f dB), ruch %.1f / szczyt %.1f", L.firm.c_str(), L.state, L.from.c_str(), int(L.near), int(L.far), L.off,
          L.state ? bizRsl(L) : 0.f, L.state ? bizAim(L).rslDbm : 0.f, L.state ? bizAim(L).marginDb : 0.f, bizMbps(L, false), bizMbps(L, true));
    LOG("biz: %.0f zł/mies., opłaty %.0f, zleceń %zu, łącze główne w szczycie %.1f", bizMonth(), bizFees(), jobs_.size(), coreTraffic(true));
  }
  if (bc && frameNo_ >= 13 && !biz_.empty()) {
    int v = 0, k = 0;
    float ang = 35.f, dist = 0.f;
    std::sscanf(bc, "%d:%d:%f:%f", &v, &k, &ang, &dist);
    const BizLink& L = biz_[size_t(k) % biz_.size()];
    vec3 t = v == 1 ? bizTop(L) : v == 2 ? bizAim(L).pa : v == 3 ? bizTop(L) : L.p + vec3(0, 1.6f, 0);
    if (v == 4 || v == 5) {   // gracz: 4 przy ścianie firmy, 5 na pomoście wieży, twarzą do firmy
      if (frameNo_ == 13) {
        setMode(Mode::Walk);
        if (v == 5) {
          const int st = L.from == "base" ? -1 : siteIndex(L.from);
          if (activeStation_ != st) activateStation(st, true);
          const auto& S = map_.base.station;
          vec3 c(0);
          for (int q = 0; q < S.platformN; q++) c += S.platform[q] / float(std::max(S.platformN, 1));
          walk_.pos = vec3(c.x, S.platformH, c.z) + glm::normalize(vec3(L.p.x - c.x, 0, L.p.z - c.z)) * 0.5f;
        } else walk_.pos = L.p + L.out * 1.6f;
        const vec3 d = v == 5 ? L.p - walk_.pos : -L.out;
        walk_.yaw = std::atan2(-d.x, -d.z), walk_.pitch = v == 5 ? -0.1f : 0.15f;
      }
      return;
    }
    const float a = std::atan2(L.out.x, L.out.z) + glm::radians(ang), r = dist > 0 ? dist : v == 0 ? 5.f : v == 3 ? 28.f : 3.2f;
    cam_.position = t + vec3(std::sin(a) * r, v == 3 ? 6.f : 0.6f, std::cos(a) * r);
    const vec3 d = glm::normalize(t - cam_.position);
    cam_.yaw = std::atan2(-d.x, -d.z), cam_.pitch = std::asin(d.y);
  }
}
