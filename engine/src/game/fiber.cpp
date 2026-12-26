// Światłowód do stacji, układany przez monterów na etacie. W programie Kadry gracz wybiera stację, punkt przyłączenia (baza
// albo inna stacja), przepustowość i sposób: na słupach, w ziemi albo mieszany. Trasa idzie wzdłuż dróg: kabel wisi na
// istniejących słupach energetycznych (a gdzie ich brak, ekipa stawia własne) albo leży w wykopie obok jezdni; na mostach
// idzie w rurze przy krawędzi. Prace widać na mapie: minikoparka z otwartym wykopem, monter na drabinie, bęben z kablem.

#include "core/audio.h"
#include "core/core.h"
#include "game/fiber_util.h"

using namespace fib;

// ------------------------------------------------------------------ przepustowości

const std::vector<LinkDef>& fiberCatalog() {
  static const std::vector<LinkDef> v = [] {
    std::vector<LinkDef> o;
    auto f = [&](const char* model, const char* name, float cap, int price, float from, float to, const char* desc) {
      LinkDef d;
      d.model = model, d.name = name, d.capMbps = cap, d.price = price, d.from = from, d.to = to, d.desc = desc;
      d.ghz = 0, d.feeMonth = 0, d.maxKm = 80;   // ghz 0 = światłowód: bez widoczności i bez opłat za częstotliwość
      o.push_back(d);
    };
    f("fo_155", "155 Mbit/s (STM-1)", 155, 16000, 2000.f, 2012.f, "Krotnica SDH z kartą STM-1 na obu końcach.");
    f("fo_622", "622 Mbit/s (STM-4)", 622, 39000, 2000.f, 2012.f, "Krotnica SDH z kartą STM-4 na obu końcach.");
    f("fo_2g5", "2,5 Gbit/s (STM-16)", 2500, 118000, 2001.f, 2014.f, "Szkieletowa karta STM-16 na obu końcach.");
    f("fo_1g", "1 Gbit/s (Ethernet LX)", 1000, 9000, 2004.f, 2100.f, "Przełącznik i para wkładek SFP 1000BASE-LX.");
    f("fo_10g", "10 Gbit/s (SFP+ LR)", 10000, 27000, 2008.f, 2100.f, "Router stacyjny i para wkładek SFP+ 10GBASE-LR.");
    f("fo_25g", "25 Gbit/s (SFP28 LR)", 25000, 31000, 2017.f, 2100.f, "Router stacyjny i para wkładek SFP28 25GBASE-LR.");
    f("fo_100g", "100 Gbit/s (QSFP28 LR4)", 100000, 74000, 2018.f, 2100.f, "Router agregacyjny i para wkładek QSFP28 100GBASE-LR4.");
    f("fo_400g", "400 Gbit/s (QSFP-DD)", 400000, 190000, 2023.f, 2100.f, "Router agregacyjny i para wkładek QSFP-DD 400G.");
    return o;
  }();
  return v;
}

const LinkDef* fiberFind(const std::string& model) {
  for (auto& d : fiberCatalog())
    if (d.model == model) return &d;
  return nullptr;
}

std::string Game::linkWord(const Site& s, bool acc) {
  const bool f = !s.fib.model.empty(), r = !s.link.empty();
  if (f && r) return "łącza";
  return f ? "światłowód" : acc ? "radiolinię" : "radiolinia";
}

float Game::fiberFee(const Fiber& f) const {   // dzierżawa miejsca na słupach energetycznych i zajęcie pasa drogowego
  float fee = 0;
  for (size_t i = 0; i < f.path.size(); i++) {
    if (f.path[i].k == 2) fee += 4.f;
    if (i && segKind(f.path[i - 1], f.path[i]) == 0) fee += 0.05f * glm::length(xz(f.path[i].p) - xz(f.path[i - 1].p));
  }
  return fee;
}

// ------------------------------------------------------------------ trasa

fib::FibEnd Game::fiberEnd(int si) const {   // −1 = baza
  fib::FibEnd e;
  if (si < 0) {
    const vec3 p = (activeStation_ < 0 ? map_.base.station : baseStore_.st).cabPos;
    e.g = e.c = xz(p);
    e.r = 14.f;
    e.in = {{vec3(p.x, map_.heightAt(p.x, p.z), p.z), 0}};
    return e;
  }
  const Site& s = sites_[size_t(si)];
  const vec3 cab = vec3(cabinetFrame(si)[3]);
  e.c = xz(s.pos);
  e.r = std::max(fenceSize(s.tower), 6.f) * 0.72f + 1.6f;
  if (s.tower == "tower_roof6") {   // blok: rurą po ścianie szczytowej i po dachu do szafy
    const vec3 l = siteCabLocal(s);
    const float sx = l.x < 0 ? -1.f : 1.f, c = std::cos(s.rot), sn = std::sin(s.rot);
    auto W = [&](float x, float y, float z) { return vec3(s.pos.x + x * c + z * sn, y, s.pos.z - x * sn + z * c); };
    const vec3 w = W(sx * 23.5f, 0, 0);
    const float g = map_.heightAt(w.x, w.z);
    e.g = xz(w);
    e.r = 27.f;
    e.in = {{vec3(w.x, g, w.z), 0},
            {W(sx * 23.17f, g - 0.1f, 0), 3},
            {W(sx * 23.17f, s.pos.y + 0.12f, 0), 3},
            {W(sx * 22.4f, s.pos.y + 0.12f, 0), 3},
            {W(l.x, s.pos.y + 0.05f, 0), 3},
            {vec3(cab.x, s.pos.y + 0.05f, cab.z), 3}};
    return e;
  }
  e.g = xz(cab);
  e.in = {{vec3(cab.x, map_.heightAt(cab.x, cab.z), cab.z), 0}};
  return e;
}

Game::FibPlan Game::planFiber(int idx, const std::string& to, int method) const {
  FibPlan R;
  if (idx < 0 || idx >= int(sites_.size())) return R;
  const RoadGraph& G = graphOf(map_, mapId_);
  const int ti = to == "base" ? -1 : siteIndex(to);
  if (to != "base" && ti < 0) return R;
  const FibEnd A = fiberEnd(ti), B = fiberEnd(idx);
  // wejście na drogę: najbliższe punkty dróg, z omijaniem domów
  const float direct = glm::length(A.g - B.g);
  float best = direct < 700.f || G.node.empty() ? direct * 1.6f + 250.f * float(housesHit(G, A.g, B.g)) : 1e9f;
  std::vector<int> nodes;
  {
    std::vector<float> D(G.node.size(), 1e9f);
    std::vector<int> prev(G.node.size(), -1);
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> q;
    for (auto& [c, n] : roadEntries(map_, G, A.g))
      if (c < D[size_t(n)]) D[size_t(n)] = c, q.push({c, n});
    while (!q.empty()) {
      auto [c, n] = q.top();
      q.pop();
      if (c > D[size_t(n)]) continue;
      for (auto& [o, w] : G.adj[size_t(n)])
        if (c + w < D[size_t(o)]) D[size_t(o)] = c + w, prev[size_t(o)] = n, q.push({c + w, o});
    }
    int end = -1;
    for (auto& [c, n] : roadEntries(map_, G, B.g))
      if (D[size_t(n)] + c < best) best = D[size_t(n)] + c, end = n;
    for (int n = end; n >= 0; n = prev[size_t(n)]) nodes.push_back(n);
    std::reverse(nodes.begin(), nodes.end());
  }
  // własne słupy innych światłowodów – wieszamy się na nich, zamiast stawiać następne
  std::vector<vec3> own;
  for (auto& s : sites_)
    for (auto* f : {&s.fib, &s.fibNew})
      for (auto& p : f->path)
        if (p.k == 1) own.push_back(p.p);
  for (auto& n : ftth_)
    for (auto& f : n.br)
      for (auto& p : f.path)
        if (p.k == 1) own.push_back(p.p);
  auto G0 = [&](vec2 p) { return FibPt{vec3(p.x, map_.heightAt(p.x, p.y), p.y), 0}; };
  std::vector<FibPt> mid;
  const float lane = 0.45f * float(idx % 4);   // kable do różnych stacji leżą w osobnych wykopach obok siebie
  for (size_t a = 0; a < nodes.size();) {
    const int r = G.node[size_t(nodes[a])].first;
    size_t b = a;
    while (b + 1 < nodes.size() && G.node[size_t(nodes[b + 1])].first == r) b++;
    const Road& rd = map_.roads[size_t(r)];
    const auto& W = G.ways[size_t(r)];
    const int i0 = G.node[size_t(nodes[a])].second, i1 = G.node[size_t(nodes[b])].second, dir = i1 < i0 ? -1 : 1;
    const bool air = method == 0 || (method == 2 && rd.cls != "ulica");
    if (air) {
      poleRun(map_, G, r, i0, i1, own, mid);
    } else {
      auto over = [&](int i) {   // wysokość jezdni nad terenem
        return i < 0 || i >= int(rd.points.size()) ? 0.f : rd.points[size_t(i)].y - map_.heightAt(rd.points[size_t(i)].x, rd.points[size_t(i)].z);
      };
      bool was = false;
      vec2 last(0);
      for (int i = i0;; i += dir) {
        vec2 n;
        float y;
        const vec2 c = roadAt(rd, W, W.s[size_t(i)], n, y);
        const bool br = over(i) > 1.6f || (over(i) > 0.6f && std::max(over(i - 1), over(i + 1)) > 1.6f);
        const vec2 p = c + n * (rd.halfWidth + (br ? 0.40f : 1.15f + lane));
        if (br) {   // most: rura na boku płyty, na przyczółkach schodzi do ziemi
          if (!was) mid.push_back({vec3(p.x, map_.heightAt(p.x, p.y) - 0.15f, p.y), 3});
          mid.push_back({vec3(p.x, y - 0.42f - 0.2f * lane, p.y), 3});
          last = p;
        } else {
          if (was) mid.push_back({vec3(last.x, map_.heightAt(last.x, last.y) - 0.15f, last.y), 3});
          mid.push_back(G0(p));
        }
        was = br;
        if (i == i1) break;
      }
      if (was) mid.push_back({vec3(last.x, map_.heightAt(last.x, last.y) - 0.15f, last.y), 3});
    }
    a = b + 1;
  }
  // odcinek między placem stacji a drogą: na słupach, gdy jest długi, nie ma po drodze domów ani lasu
  auto spur = [&](const FibEnd& e, FibPt next, bool rev) {
    std::vector<FibPt> o;
    const vec2 v = xz(next.p) - e.c;
    const float L = glm::length(v);
    if (method == 1 || L - e.r < 24.f || !pole(next.k) || housesHit(G, e.g, xz(next.p))) return o;
    const vec2 d = v / L, a = e.c + d * e.r;
    int tr = 0;
    for (auto& t : G.trees) tr += segDist(t, a, xz(next.p)) < 2.6f;
    if (float(tr) * 40.f > L - e.r) return o;
    const float g = L - e.r;
    const int n = std::max(1, int(std::ceil(g / 46.f)));
    for (int k = 0; k < n; k++) {
      const vec2 p = a + d * (g * float(k) / float(n));
      if (onRoad(map_, p, 0.7f)) continue;
      o.push_back(G0(p));
      o.back().k = 1;
    }
    if (rev) std::reverse(o.begin(), o.end());
    return o;
  };
  if (mid.empty()) {   // blisko siebie: prosto w ziemi
    R.path.assign(A.in.rbegin(), A.in.rend());
  } else {
    R.path.assign(A.in.rbegin(), A.in.rend());
    for (auto& p : spur(A, mid.front(), false)) R.path.push_back(p);
    R.path.insert(R.path.end(), mid.begin(), mid.end());
    for (auto& p : spur(B, mid.back(), true)) R.path.push_back(p);
  }
  R.path.insert(R.path.end(), B.in.begin(), B.in.end());
  {   // proste odcinki w ziemi: bez zbędnych punktów (tolerancja 0,3 m)
    std::vector<FibPt> o{R.path.front()};
    for (size_t i = 1; i + 1 < R.path.size(); i++) {
      const FibPt &p = R.path[i], &q = R.path[i + 1];
      if (p.k == 0 && o.back().k == 0 && q.k == 0) {
        size_t j = i;
        bool flat = true;
        while (j > 0 && glm::length(R.path[j].p - o.back().p) > 1e-3f) {
          flat &= segDist(xz(R.path[j].p), xz(o.back().p), xz(q.p)) < 0.3f;
          j--;
        }
        if (flat && glm::length(xz(q.p) - xz(o.back().p)) < 90.f) continue;
      }
      if (glm::length(p.p - o.back().p) > 0.3f || p.k != o.back().k) o.push_back(p);
    }
    o.push_back(R.path.back());
    R.path = o;
  }
  float cost = 4300.f;   // projekt, zgłoszenie, uzgodnienia, mufy
  for (size_t i = 0; i < R.path.size(); i++) {
    const FibPt& p = R.path[i];
    if (p.k == 2) R.oldPoles++, cost += 120.f;
    if (p.k == 1) {
      bool have = false;
      for (auto& o : own) have |= glm::length(xz(o) - xz(p.p)) < 0.5f;
      if (have) R.oldPoles++, cost += 120.f;
      else R.newPoles++, cost += 850.f;
    }
    if (!i) continue;
    const FibPt& a = R.path[i - 1];
    const int k = segKind(a, p);
    const float L = k == 2 ? glm::length(p.p - a.p) : glm::length(xz(p.p) - xz(a.p));
    (k == 1 ? R.air : k == 2 ? R.duct : R.ground) += L;
    cost += L * (9.f + (k == 1 ? 3.f : 16.f));
    R.hours += segHours(a, p);
  }
  R.cost = int(std::ceil(cost / 100.f)) * 100;
  Fiber f;
  f.path = R.path;
  R.fee = fiberFee(f);
  R.ok = true;
  return R;
}

// ------------------------------------------------------------------ zlecenie i praca

bool Game::orderFiber(int idx, const std::string& to, const std::string& cap, int method, std::string* why) {
  auto no = [&](const std::string& t) {
    if (why) *why = t;
    return false;
  };
  if (idx < 0 || idx >= int(sites_.size())) return no("Wybierz stację, do której ma dojść światłowód");
  Site& s = sites_[size_t(idx)];
  const LinkDef* d = fiberFind(cap);
  if (!s.built || !s.station) return no("Ta stacja nie jest jeszcze gotowa");
  if (!d) return no("Wybierz przepustowość");
  if (!s.fibNew.path.empty()) return no("Do tej stacji światłowód jest już układany");
  for (auto& j : jobs_)
    if (j.site == s.id)
      for (auto& st : j.steps)
        if (st.kind >= 4) return no("Monterzy już pracują przy światłowodzie tej stacji");
  const bool swap = !s.fib.model.empty() && s.fib.to == to;
  if (swap && s.fib.model == cap) return no("Ta przepustowość już działa");
  const Site* t = to == "base" ? nullptr : findSite(to);
  if (to != "base" && (!t || !t->built || to == s.id)) return no("Wybierz, skąd poprowadzić światłowód");
  if (t && leadsThrough(*t, s.id)) return no("Stacja " + siteName(to) + " sama dostaje sygnał przez tę stację");
  std::vector<int> crew;
  for (int i = 0; i < int(staff_.size()) && crew.size() < 4; i++)
    if (!workerBusy(i)) crew.push_back(i);
  if (crew.empty()) return no(staff_.empty() ? "Nie masz monterów – zatrudnij ich w programie Kadry" : "Wszyscy monterzy są zajęci");
  FibPlan P;
  if (!swap) {
    P = planFiber(idx, to, method);
    if (!P.ok) return no("Nie da się poprowadzić trasy");
    if (crew.size() < 2) return no("Do wykopów i prac na słupach potrzeba co najmniej dwóch wolnych monterów (BHP)");
  }
  const int cost = P.cost + d->price;
  if (money_ < cost) return no("Za mało pieniędzy: potrzeba " + std::to_string(cost) + " zł");
  money_ -= cost;
  monthCost_ += float(cost);
  StaffJob j;
  j.site = s.id;
  j.crew = crew;
  float speed = 0;
  for (int c : crew) speed += 0.8f + 0.2f * float(staff_[size_t(c)].level);
  speed *= crew.size() > 1 ? 0.8f : 1.f;
  if (swap) {
    JobStep a;
    a.kind = 6, a.hours = 1.5f, a.dev = cap;
    j.steps = {a};
  } else {
    s.fibNew = Fiber{};
    s.fibNew.model = cap, s.fibNew.to = to, s.fibNew.path = P.path, s.fibNew.since = clock_.minutes;
    JobStep a, b;
    a.kind = 4, a.hours = P.hours;
    b.kind = 5, b.hours = 4.f;
    j.steps = {a, b};
  }
  float hrs = 0;
  for (auto& q : j.steps) hrs += q.hours;
  const float km = glm::length(xz(s.pos) - xz(map_.base.garage)) / 1000.f * 1.3f;
  j.arrive = nextWorkTime(clock_.minutes) + (25.0 + km / 45.0 * 60.0) * officeTime();
  char b[700];
  const int days = std::max(1, int(std::ceil(hrs / speed / 10.f)));
  if (swap)
    std::snprintf(b, sizeof(b), "Monterzy jadą na stację %s wymienić wkładki i kartę światłowodu na %s. Kabel zostaje ten sam, przerwa w pracy potrwa kilka minut.",
                  siteName(s.id).c_str(), d->name.c_str());
  else
    std::snprintf(b, sizeof(b), "Trasa: %s → %s, razem %s. Na słupach %s (%d istniejących, %d nowych), w ziemi %s%s. Przepustowość %s. "
                  "Praca zajmie ok. %d dni roboczych (%zu monterów, 7–17). Koszt %d zł, potem ok. %.0f zł miesięcznie za słupy i pas drogowy.",
                  siteName(to).c_str(), siteName(s.id).c_str(), kmS(P.air + P.ground + P.duct).c_str(), kmS(P.air).c_str(), P.oldPoles, P.newPoles,
                  kmS(P.ground).c_str(), P.duct > 1 ? (", w rurze po moście i ścianie " + kmS(P.duct)).c_str() : "", d->name.c_str(), days, crew.size(), cost, P.fee);
  mail("Kadry – zlecenie", (swap ? "Szybszy światłowód: " : "Budowa światłowodu: ") + siteName(s.id), b);
  jobs_.push_back(j);
  audio::play("ui_click", 0.6f);
  return true;
}

std::string Game::fiberWire(int idx) {
  // szafa stacji: przełącznica → moduł transmisji → BBU (stacja aktywna)
  const auto& S = map_.base.station;
  std::string tx, bbu;
  for (int pass = 0; pass < 2; pass++)
    for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++) {
      if (S.slots[i].tower || S.slots[i].garage || slotDevice_[i].empty()) continue;
      if (S.slots[i].accepts == "tx" && tx.empty()) tx = slotDevice_[i];
      if (S.slots[i].accepts == "bbu" && bbu.empty()) bbu = slotDevice_[i];
    }
  int n = 0;
  if (!tx.empty()) n += crewCable("ddf.out1", tx + ".line");
  if (!tx.empty() && !bbu.empty()) n += crewCable(tx + ".e1", bbu + ".e1");
  for (int k = 0; n && k < 240; k++) updateRopes(1.f / 60.f);
  if (tx.empty() || bbu.empty())
    return std::string(" W szafie brakuje ") + (bbu.empty() ? "BBU" : "modułu transmisji") + " – bez niego stacja nie skorzysta ze światłowodu.";
  return n ? " W szafie podłączyliśmy przełącznicę, moduł transmisji i BBU." : " Kable w szafie były już podłączone.";
}

void Game::fiberStep(StaffJob& j, const JobStep& st) {
  const int idx = siteIndex(j.site);
  if (idx < 0) return;
  Site& s = sites_[size_t(idx)];
  if (st.kind == 4) {
    s.fibNew.done = st.hours + 1.f;
    j.notes += " Kabel leży na całej trasie.";
    return;
  }
  if (st.kind == 6) {
    s.fib.model = st.dev;
    j.notes += " Wymieniliśmy wkładki po obu stronach.";
  } else {
    s.fib = s.fibNew;
    s.fibNew = Fiber{};
    s.fib.since = clock_.minutes;
    s.fib.done = 1e9f;
    j.notes += " Włókna pospawane, pomiar reflektometrem w normie." + fiberWire(idx);
  }
  linkWarned_.erase(s.id);
  std::string why;
  const float bh = backhaulMbps(s, &why);
  if (bh > 0) j.notes += " Stacja ma teraz " + mbpsText(bh) + " Mbit/s dosyłu.";
  else j.notes += " Uwaga: łącze jeszcze nie działa (" + why + ").";
}

// miejsce, do którego doszła ekipa: numer odcinka i ułamek jego długości
bool Game::fiberHead(const Fiber& f, float h, size_t& seg, float& t) {
  for (size_t i = 0; i + 1 < f.path.size(); i++) {
    const float q = segHours(f.path[i], f.path[i + 1]);
    if (h < q) {
      seg = i, t = q > 0 ? std::max(h, 0.f) / q : 0.f;
      return true;
    }
    h -= q;
  }
  return false;
}

/** mufa, z której idą przyłącza ze słupa i */
static size_t muffOf(const std::vector<FibPt>& P, size_t i) {
  while (i + 1 < P.size() && !P[i].m) i++;
  return i;
}
/** strona słupa, po której wisi kabel (ta sama co w updateFiber) */
static vec2 fibSide(const std::vector<FibPt>& P, size_t i) {
  vec2 d(0);
  if (i && pole(P[i - 1].k)) d += glm::normalize(xz(P[i].p) - xz(P[i - 1].p) + vec2(1e-5f, 0));
  if (i + 1 < P.size() && pole(P[i + 1].k)) d += glm::normalize(xz(P[i + 1].p) - xz(P[i].p) + vec2(1e-5f, 0));
  if (glm::length(d) < 0.05f) d = xz(P[std::min(i + 1, P.size() - 1)].p) - xz(P[i ? i - 1 : 0].p);
  d = glm::normalize(d + vec2(1e-5f, 0));
  return vec2(-d.y, d.x);
}
/** hak kabli abonenckich: 28 cm pod głównym kablem */
static vec3 dropHook(const std::vector<FibPt>& P, size_t i, float hangY) {
  const vec2 s = fibSide(P, i);
  return vec3(P[i].p.x + s.x * 0.17f, hangY - 0.28f, P[i].p.z + s.y * 0.17f);
}
/** q-ty kabel abonencki w przęśle i → i + 1 */
static std::vector<vec3> dropSpan(const std::vector<FibPt>& P, size_t i, float y0, float y1, int q, int n) {
  const vec3 a = dropHook(P, i, y0), b = dropHook(P, i + 1, y1);
  const vec2 v = xz(b) - xz(a);
  const float L = std::max(glm::length(v), 0.1f), sag = std::min(0.0125f * L * L / 45.f, 2.2f) + 0.06f + 0.07f * float(q);
  const vec3 w = vec3(-v.y, 0, v.x) / L * (0.03f * float(q % 2 ? 1 : -1) * float((q + 1) / 2));
  std::vector<vec3> c;
  for (int m = 0; m <= n; m++) {
    const float t = float(m) / float(n), u = 4.f * t * (1 - t);
    c.push_back(glm::mix(a, b, t) + w * u - vec3(0, sag * u, 0));
  }
  return c;
}

std::vector<Game::FibRef> Game::fibers() const {
  std::vector<FibRef> v;
  for (auto& s : sites_) {
    if (!s.fib.path.empty()) v.push_back({&s.fib, false, s.id});
    if (!s.fibNew.path.empty()) v.push_back({&s.fibNew, true, s.id});
  }
  for (auto& n : ftth_)
    for (auto& f : n.br)
      if (f.done >= 0) v.push_back({&f, f.done < 1e8f, "ftth:" + n.id});
  return v;
}

// kabel, przy którym pracuje zlecenie, i przepracowane na nim godziny
bool Game::jobFiber(const StaffJob& j, const Fiber*& f, float& h) const {
  if (j.state != 1 || j.step >= j.steps.size()) return false;
  if (j.steps[j.step].kind == 4) {
    const Site* s = findSite(j.site);
    if (!s || s->fibNew.path.empty()) return false;
    f = &s->fibNew, h = j.work;
    return true;
  }
  const FtthNet* n = j.steps[j.step].kind == 7 ? ftthNet(j.site) : nullptr;
  if (!n) return false;
  for (auto& b : n->br)
    if (b.done >= 0 && b.done < 1e8f) {
      f = &b, h = b.done;
      return true;
    }
  return false;
}

// auto monterów stoi na poboczu najbliższej drogi i co ok. 40 m podjeżdża za ekipą
bool Game::fiberVan(const StaffJob& j, vec3& pos, float& yaw) const {
  size_t i;
  float t, h;
  const Fiber* f;
  const FtthNet* net;
  vec2 q;
  if (const FtthHome* hm = jobHome(j, net)) q = xz(net->br[size_t(hm->br)].path[size_t(hm->pt)].p);
  else if (jobFiber(j, f, h) && fiberHead(*f, std::floor(h / 0.8f) * 0.8f, i, t)) q = glm::mix(xz(f->path[i].p), xz(f->path[i + 1].p), t);
  else return false;
  float best = 1e9f;
  for (auto& r : map_.roads)
    for (size_t k = 0; k + 1 < r.points.size(); k++) {
      const vec2 a = xz(r.points[k]), b = xz(r.points[k + 1]);
      const float d = segDist(q, a, b);
      if (d >= best) continue;
      best = d;
      const vec2 e = b - a, dir = glm::normalize(e + vec2(1e-5f, 0));
      const vec2 c = a + e * std::clamp(glm::dot(q - a, e) / std::max(glm::dot(e, e), 1e-4f), 0.f, 1.f), n(-dir.y, dir.x);
      const float sd = glm::dot(q - c, n) < 0 ? -1.f : 1.f;
      const vec2 p = c + n * sd * std::max(r.halfWidth - 1.2f, 0.f) - dir * 9.f;
      pos = vec3(p.x, r.points[k].y, p.y);
      yaw = std::atan2(dir.x, dir.y);
    }
  return best < 400.f;
}

// ------------------------------------------------------------------ rysowanie

void Game::updateFiber() {
  // siatka kabli i świeżej ziemi w promieniu ~500 m; budowana od nowa, gdy kamera odejdzie, ekipa posunie się o metr albo coś się zmieni
  const vec2 eye(cam_.position.x, cam_.position.z);
  uint64_t key = 1469598103934665603ull;
  auto mix = [&](uint64_t v) { key = (key ^ v) * 1099511628211ull; };
  bool any = false;
  const std::vector<FibRef> all = fibers();
  mix(ftthRev_);
  for (auto& [f, work, id] : all) {
    any = true;
    mix(f->path.size() * 31 + std::hash<std::string>{}(f->to));
    mix(uint64_t(std::lround(f->path[f->path.size() / 2].p.x * 10.f) + 1000000));
    if (work) mix(uint64_t(f->done * 40.f) + 7);
    else mix(uint64_t((clock_.minutes - f->since) / 1440.0 / 40.0) + 11);
  }
  if (!any) {
    if (!fibMesh_.empty()) fibMesh_.clear(), fibProps_.clear(), fibRev_++;
    fibKey_ = key;
    return;
  }
  const bool moved = glm::length(eye - fibEye_) > 70.f;
  if (key == fibKey_ && !moved) return;
  if (!moved && core::now() - fibBuilt_ < 0.25) return;   // przyspieszony czas: najwyżej 4 przebudowy na sekundę
  fibKey_ = key;
  fibEye_ = eye;
  fibBuilt_ = core::now();
  fibRev_++;
  fibMesh_.clear();
  fibProps_.clear();
  Tri T{fibMesh_};
  std::vector<vec3> clear;
  std::map<std::pair<int, int>, int> used;   // ile kabli wisi już na słupie
  std::map<std::pair<int, int>, float> low;   // najniższa mufa na słupie – następna wisi pod nią
  fibMuffY_.clear();
  std::vector<const Road*> near;
  for (auto& r : map_.roads)
    for (auto& p : r.points)
      if (glm::length(xz(p) - eye) < 330.f) { near.push_back(&r); break; }
  auto asphalt = [&](vec2 q) {
    for (auto* r : near)
      for (size_t i = 0; i + 1 < r->points.size(); i++)
        if (std::abs(r->points[i].x - q.x) < 30.f && std::abs(r->points[i].z - q.y) < 30.f && segDist(q, xz(r->points[i]), xz(r->points[i + 1])) < r->halfWidth + 0.3f) return true;
    return false;
  };
  auto place = [&](const char* proto, vec3 p, vec2 front) {
    fibProps_.push_back({proto, glm::rotate(glm::translate(mat4(1), p), std::atan2(front.x, front.y), vec3(0, 1, 0))});
  };
  const vec3 black(0.02f), pipe(0.10f, 0.10f, 0.105f);
  std::map<const Fiber*, std::vector<vec3>> hangs;   // zaczepy kabli sieci domowych – od nich idą przyłącza
  {
    for (auto& [f, work, id] : all) {
      const auto& P = f->path;
      if (P.size() < 2) continue;
      size_t hi = P.size();
      float ht = 0;
      const bool head = work && fiberHead(*f, f->done, hi, ht);
      const float age = float((clock_.minutes - f->since) / 1440.0);
      const bool soil = work || age < SOIL_DAYS;
      const float green = work ? 0.f : std::clamp((age - 60.f) / float(SOIL_DAYS - 60), 0.f, 1.f);
      // zaczepy na słupach: przód uchwytu zawsze po prawej stronie trasy
      std::vector<vec3> hang(P.size());
      std::vector<vec2> side(P.size());
      for (size_t i = 0; i < P.size(); i++) {
        if (!pole(P[i].k)) continue;
        vec2 d(0);
        if (i && pole(P[i - 1].k)) d += glm::normalize(xz(P[i].p) - xz(P[i - 1].p) + vec2(1e-5f, 0));
        if (i + 1 < P.size() && pole(P[i + 1].k)) d += glm::normalize(xz(P[i + 1].p) - xz(P[i].p) + vec2(1e-5f, 0));
        if (glm::length(d) < 0.05f) d = xz(P[std::min(i + 1, P.size() - 1)].p) - xz(P[i ? i - 1 : 0].p);
        d = glm::normalize(d + vec2(1e-5f, 0));
        side[i] = vec2(-d.y, d.x);
        int& n = used[{int(std::lround(P[i].p.x)), int(std::lround(P[i].p.z))}];
        hang[i] = P[i].p + vec3(side[i].x * 0.22f, (P[i].k == 1 ? H_NEW : H_POWER) - 0.32f * float(n), side[i].y * 0.22f);
        const bool there = !head || i <= hi || (i == hi + 1 && ht > 0.45f * layPart(P[hi], P[hi + 1]));
        const float dist = glm::length(xz(P[i].p) - eye);
        const bool end = (i && !pole(P[i - 1].k)) || (i + 1 < P.size() && !pole(P[i + 1].k));
        float my = hang[i].y - 1.35f;
        if (end || P[i].m) {   // dwie sieci na jednym słupie: mufy jedna pod drugą, nie w tym samym miejscu
          const auto [it, first] = low.insert({{int(std::lround(P[i].p.x)), int(std::lround(P[i].p.z))}, my});
          if (!first) my = it->second = std::min(my, it->second - 0.80f);
          fibMuffY_[{f, i}] = my;
        }
        if (there && P[i].k == 1 && n == 0 && dist < 900.f) {
          if (dist < 170.f) place("fib_slup", P[i].p, side[i]);
          else T.tube({P[i].p, P[i].p + vec3(0, 7.4f, 0)}, 0.10f + 0.00008f * dist, vec3(0.10f, 0.075f, 0.05f), 5);   // z daleka: prosty walec
        }
        if (there && dist < 230.f) {
          place("fib_uchwyt", vec3(P[i].p.x, hang[i].y, P[i].p.z), side[i]);
          if ((end && i != hi) || (P[i].m && i <= hi)) {
            const vec3 c(P[i].p.x, my, P[i].p.z), o(side[i].x, 0, side[i].y), r(side[i].y, 0, -side[i].x);
            const bool box = P[i].m == 2 && i <= hi;
            if (dist < 110.f) place(box ? "fib_skrzynka" : "fib_mufa", c, side[i]);
            else T.tube({c + o * 0.21f - vec3(0, 0.2f, 0), c + o * 0.21f + vec3(0, 0.2f, 0)}, box ? 0.15f : 0.10f, box ? vec3(0.80f) : black, 4);   // z daleka: prosta bryła
            if (dist < 110.f)
              for (float s : {-1.f, 1.f}) {   // kabel schodzi z zawieszenia i wchodzi z boku w kółko z zapasem
                std::vector<vec3> q{hang[i] + r * (0.03f * s)};
                if (hang[i].y - my > 1.4f) {   // wyżej wisi inna mufa: kabel omija ją bokiem słupa
                  q.push_back(vec3(c.x, hang[i].y - 0.30f, c.z) + o * 0.06f + r * (0.150f * s));
                  q.push_back(c + vec3(0, 0.80f, 0) + o * 0.02f + r * (0.158f * s));
                  q.push_back(c + vec3(0, 0.56f, 0) + o * 0.07f + r * (0.180f * s));
                } else {
                  q.push_back(c + vec3(0, 1.05f, 0) + o * 0.15f + r * (0.05f * s));
                  q.push_back(c + vec3(0, 0.72f, 0) + o * 0.15f + r * (0.12f * s));
                }
                for (const vec3& w : {vec3(0.45f, 0.16f, 0.23f), vec3(0.22f, 0.18f, 0.298f), vec3(0.08f, 0.184f, 0.322f), vec3(-0.06f, 0.184f, 0.326f)}) q.push_back(c + vec3(0, w.x, 0) + o * w.y + r * (w.z * s));
                T.tube(q, 0.0075f + 0.00012f * dist, black, 5);
              }
          }
        }
        n++;
      }
      if (id.rfind("ftth:", 0) == 0) hangs[f] = hang;
      // trawa znika nad wykopem; w trakcie prac od razu 36 m naprzód (rzadsze poprawki tekstury) i tylko, gdy gracz jest w pobliżu
      if (soil && (!head || segDist(eye, xz(P[hi].p), xz(P[hi + 1].p)) < 320.f)) {
        size_t& cleared = fibCleared_[id + ":" + f->to + ":" + std::to_string(P.size())];
        size_t need = 0;
        for (int pass = 0; pass < 2; pass++) {
          size_t m = 0;
          for (size_t i = 0; i + 1 < P.size() && (pass || i <= hi); i++) {
            if (segKind(P[i], P[i + 1]) != 0) continue;
            const vec2 a = xz(P[i].p), b = xz(P[i + 1].p);
            const float L = glm::length(b - a), dug = !pass && head && i == hi ? L * ht : L;
            for (float u = 0.75f; u < dug; u += 1.5f)
              if (++m > cleared && pass && m <= need) clear.push_back(vec3(glm::mix(a, b, u / L), 1.7f));
          }
          if (!pass) {
            if (m <= cleared) break;
            need = m + (head ? 24 : 0);
          } else cleared = std::min(m, need);
        }
      }
      float run = 40.f;   // odległość od ostatniego słupka oznaczeniowego
      for (size_t i = 0; i + 1 < P.size() && i <= hi; i++) {
        const int k = segKind(P[i], P[i + 1]);
        const bool cur = head && i == hi;
        const vec2 a = xz(P[i].p), b = xz(P[i + 1].p);
        const float dist = segDist(eye, a, b), L = glm::length(b - a);
        if (k == 1) {
          if ((cur && ht < layPart(P[i], P[i + 1])) || dist > 520.f) continue;
          const vec3 p = hang[i], q = hang[i + 1];
          const float sag = std::min(0.0125f * L * L / 45.f, 2.2f), r = 0.009f + 0.00020f * dist;
          const int n = dist < 160.f ? 12 : 7;
          std::vector<vec3> c;
          for (int m = 0; m <= n; m++) {
            const float t = float(m) / float(n);
            c.push_back(glm::mix(p, q, t) - vec3(0, 4.f * sag * t * (1 - t), 0));
          }
          T.tube(c, r, black, dist < 60.f ? 6 : 4);
          continue;
        }
        if (k == 2) {
          if (dist > 260.f) continue;
          const vec3 q = cur ? glm::mix(P[i].p, P[i + 1].p, ht) : P[i + 1].p;
          T.tube({P[i].p, q}, 0.028f + 0.00008f * dist, pipe, 8);
          continue;
        }
        // zejście kabla ze słupa do ziemi: rura ochronna na dole
        for (int e = 0; e < 2; e++) {
          const size_t m = i + size_t(e);
          if (!pole(P[m].k) || (e && cur) || glm::length(xz(P[m].p) - eye) > 230.f) continue;
          const vec3 o(side[m].x, 0, side[m].y), g = P[m].p;
          T.tube({hang[m], hang[m] + vec3(0, -0.25f, 0) - o * 0.06f, vec3(g.x, g.y + 2.7f, g.z) + o * 0.135f, vec3(g.x, g.y - 0.2f, g.z) + o * 0.155f}, 0.009f, black, 6);
          T.tube({vec3(g.x, g.y + 2.8f, g.z) + o * 0.137f, vec3(g.x, g.y - 0.25f, g.z) + o * 0.157f}, 0.026f, pipe, 8);
        }
        if (L < 0.5f) continue;
        const vec2 d = (b - a) / L, sd(-d.y, d.x);
        const float dug = cur ? L * ht : L;
        // odległość do czoła robót – tuż za koparką wykop jest jeszcze otwarty (rysuje go shader wykopów)
        float after = 1e9f;
        if (head) {
          after = cur ? 0.f : L - 0.f;
          if (!cur) {
            after = 0;
            for (size_t m = i + 1; m <= hi && m + 1 < P.size(); m++) after += glm::length(xz(P[m + 1].p) - xz(P[m].p)) * (m == hi ? ht : 1.f);
          }
        }
        const int n = std::max(1, int(std::ceil(L / 1.5f)));
        const float step = L / float(n);
        auto jit = [&](vec2 p, float q) { return std::fmod(std::abs(std::sin(p.x * 12.9898f + p.y * 78.233f + q) * 43758.5453f), 1.f); };
        for (int m = 0; m < n; m++) {
          const float u0 = step * float(m), u1 = step * float(m + 1);
          if (u0 >= dug) break;
          const vec2 p0 = a + d * u0, p1 = a + d * std::min(u1, dug), pm = (p0 + p1) * 0.5f;
          run += step;
          if (!soil && run < 120.f) continue;
          const float dm = glm::length(pm - eye);
          if (dm > 260.f) continue;
          const float behind = after + dug - u1;
          if (run >= 120.f && behind > TRENCH + 4.f && dm < 230.f && !asphalt(pm)) {
            run = 0;
            place("fib_slupek", vec3(pm.x, map_.heightAt(pm.x, pm.y), pm.y), sd);
          }
          if (!soil || asphalt(pm)) continue;
          const vec3 brown = glm::mix(vec3(0.135f, 0.098f, 0.066f), vec3(0.105f, 0.120f, 0.055f), green) * (0.82f + 0.36f * jit(pm, 1.f)) + vec3(2.f, 0, 0);   // + 2: shader rysuje ziemię
          const float lift = 0.02f + 0.00035f * dm;
          auto V = [&](vec2 c, float w, float h) {
            const vec2 q = c + sd * w;
            return vec3(q.x, map_.heightAt(q.x, q.y) + h + lift, q.y);
          };
          const bool open = behind < TRENCH && head;
          if (!open) {   // zasypany wykop: niski, nierówny wał świeżej ziemi
            const float hh = (0.085f - 0.06f * green), w = 0.36f + 0.05f * jit(pm, 2.f), h0 = hh * (0.7f + 0.6f * jit(p0, 3.f)), h1 = hh * (0.7f + 0.6f * jit(p1, 3.f));
            const vec3 A = V(p0, -w, -0.02f), B = V(p1, -w, -0.02f), C = V(p0, 0, h0), D = V(p1, 0, h1), E = V(p0, w, -0.02f), F = V(p1, w, -0.02f);
            const vec3 up(0, 1, 0), l = glm::normalize(vec3(-sd.x * 0.35f, 1, -sd.y * 0.35f)), r = glm::normalize(vec3(sd.x * 0.35f, 1, sd.y * 0.35f));
            T.tri(A, C, D, l, up, up, brown), T.tri(A, D, B, l, up, l, brown);
            T.tri(C, E, F, up, r, r, brown), T.tri(C, F, D, up, r, up, brown);
          } else {   // urobek obok otwartego wykopu
            // nierówny wał: co 0,5 m przekrój z 5 punktów o losowej wysokości i szerokości
            const float W5[5] = {-0.50f, -0.26f, 0.f, 0.24f, 0.50f}, H5[5] = {-0.04f, 0.20f, 0.34f, 0.19f, -0.04f};
            const int S = 3;
            auto ring = [&](int e, int q) {   // wspólne punkty sąsiednich odcinków: losowość tylko z położenia
              const vec2 c = glm::mix(p0, p1, float(e) / float(S));
              const vec2 g = vec2(std::round(c.x * 20.f), std::round(c.y * 20.f));
              return V(c, 0.92f + W5[q] * (0.85f + 0.35f * jit(g, 2.f + float(q))), H5[q] * (q == 0 || q == 4 ? 1.f : 0.55f + 0.85f * jit(g, 9.f + float(q))));
            };
            for (int e = 0; e < S; e++)
              for (int q = 0; q < 4; q++) {
                const vec3 A = ring(e, q), B = ring(e + 1, q), C = ring(e, q + 1), D = ring(e + 1, q + 1);
                auto nrm = [](vec3 x, vec3 y, vec3 z) { const vec3 n = glm::normalize(glm::cross(y - x, z - x) + vec3(0, 1e-5f, 0)); return n.y < 0 ? -n : n; };
                const vec3 n1 = nrm(A, C, D), n2 = nrm(A, D, B);
                T.tri(A, C, D, n1, n1, n1, brown), T.tri(A, D, B, n2, n2, n2, brown);
              }
          }
        }
      }
      // studnie kablowe tam, gdzie kabel z placu dochodzi do drogi
      if (!head)
        for (size_t i : {size_t(1), P.size() - 2})
          if (P.size() > 3 && P[i].k == 0 && P[i - 1].k != 3 && P[i + 1].k != 3 && glm::length(xz(P[i].p) - eye) < 200.f && !asphalt(xz(P[i].p))) {
            const vec2 d = xz(P[i + 1].p) - xz(P[i].p);
            place("fib_studnia", P[i].p, vec2(-d.y, d.x));
          }
    }
  }
  // przyłącza do domów: z mufy po słupach (pod głównym kablem) do słupa przy domu, stamtąd do ściany; przy ścianie rurka i puszka
  for (auto& n : ftth_) {
    std::map<std::pair<int, int>, int> span, out;   // ile kabli abonenckich idzie przęsłem (odnoga, punkt) i wychodzi z mufy
    for (auto& h : n.homes) {
      if (!h.drop || glm::length(xz(h.p) - eye) > 420.f) continue;
      const auto it = hangs.find(&n.br[size_t(h.br)]);
      if (it == hangs.end()) continue;
      const auto& P = n.br[size_t(h.br)].path;
      const int m = int(muffOf(P, size_t(h.pt)));
      for (int i = h.pt; i < m; i++) span[{h.br, i}]++;
      out[{h.br, m}]++;
      const FibPt& pl = P[size_t(h.pt)];
      const vec3 from = dropHook(P, size_t(h.pt), it->second[size_t(h.pt)].y);
      const float dist = segDist(eye, xz(pl.p), xz(h.p));
      if (dist < 230.f) T.tube(dropLine(from, h.p, 1.f), 0.0055f + 0.00017f * dist, black, 4);
      if (dist < 90.f) {
        T.tube({h.p, h.p - vec3(0, 1.0f, 0)}, 0.012f, pipe, 6);
        T.tube({h.p - vec3(0, 1.0f, 0), h.p - vec3(0, 1.24f, 0)}, 0.075f, vec3(0.62f, 0.62f, 0.60f), 4);
        const vec3 ax(pl.p.x, from.y, pl.p.z);
        T.tube({ax, from + vec3(0, 0.03f, 0), from}, 0.010f, vec3(0.42f, 0.43f, 0.44f), 5);   // hak odciągowy
      }
    }
    for (auto& [k, c] : span) {
      const auto& f = n.br[size_t(k.first)];
      const auto& H = hangs[&f];
      const size_t i = size_t(k.second);
      const float dist = segDist(eye, xz(f.path[i].p), xz(f.path[i + 1].p));
      if (dist > 200.f) continue;
      const int lines = dist < 50.f ? std::min(c, 4) : 1;   // z daleka jedna linia zamiast wiązki
      for (int q = 0; q < lines; q++) T.tube(dropSpan(f.path, i, H[i].y, H[i + 1].y, q, dist < 90.f ? 9 : 5), 0.0050f + 0.00016f * dist, black, 4);
    }
    for (auto& [k, c] : out) {   // z mufy w dół, pętla i po słupie w górę do haka
      const auto& f = n.br[size_t(k.first)];
      const size_t i = size_t(k.second);
      const FibPt& pl = f.path[i];
      if (glm::length(xz(pl.p) - eye) > 70.f) continue;
      const float y = hangs[&f][i].y;
      const vec2 sd = fibSide(f.path, i);
      const vec3 o(sd.x, 0, sd.y), rt(sd.y, 0, -sd.x), m(pl.p.x, muffY(&f, i, y - 1.35f), pl.p.z), hook = dropHook(f.path, i, y);
      for (int q = 0; q < std::min(c, 4); q++) {
        const float x = (q % 2 ? 1.f : -1.f) * (0.045f + 0.02f * float(q / 2)), w = (q % 2 ? 1.f : -1.f) * (0.05f + 0.016f * float(q / 2)), low = -0.40f - 0.03f * float(q);
        T.tube({m + vec3(0, -0.225f, 0) + o * 0.195f + rt * x, m + vec3(0, low + 0.05f, 0) + o * 0.19f + rt * x, m + vec3(0, low, 0) + o * 0.165f + rt * (x + w) * 0.5f, m + vec3(0, low + 0.04f, 0) + o * 0.125f + rt * w,
                m + vec3(0, -0.2f, 0) + o * 0.118f + rt * w, vec3(m.x, y - 0.6f, m.z) + o * 0.112f + rt * w, vec3(hook.x, hook.y - 0.12f, hook.z) - o * 0.03f + rt * w * 0.6f, hook},
               0.0055f, black, 5);
      }
    }
  }
  if (!clear.empty()) renderer_.terrain.clearGrass(clear);
  static const bool lg = std::getenv("FIB_LOG") != nullptr;
  if (lg) LOG("światłowód: siatka %.2f MB, modeli %zu, trawa %zu, %.2f ms", double(fibMesh_.size()) * 4 / 1e6, fibProps_.size(), clear.size(), (core::now() - fibBuilt_) * 1000.0);
}

// otwarty wykop za koparką (kształt wykopu rysuje ten sam shader co dołki gracza)
const std::vector<Hole>* Game::fiberHoles() {
  fibHoles_.clear();
  for (auto& [f, work, id] : fibers()) {
    size_t i;
    float t;
    if (!work || !fiberHead(*f, f->done, i, t)) continue;
    const auto& P = f->path;
    if (segKind(P[i], P[i + 1]) != 0) continue;
    const vec2 a = xz(P[i].p), b = xz(P[i + 1].p), h = glm::mix(a, b, t);
    const float L = glm::length(b - a), back = std::min(L * t, TRENCH);
    if (back < 1.2f || glm::length(h - vec2(cam_.position.x, cam_.position.z)) > 380.f) continue;
    const vec2 d = (b - a) / L;
    // po kawałku, żeby dno szło za terenem; bez jezdni (tam jest przecisk)
    for (float u = 0.f; u < back - 0.8f; u += 4.f) {
      Hole q;
      q.b = h - d * (u + 0.25f);
      q.a = h - d * std::min(u + 3.95f, back - 0.2f);
      q.radius = 0.22f, q.depth = 0.75f, q.moundH = 0, q.moundR = 0;
      if (!onRoad(map_, (q.a + q.b) * 0.5f, 0.6f)) fibHoles_.push_back(q);
    }
  }
  if (fibHoles_.empty()) return &holes_;
  fibHoles_.insert(fibHoles_.end(), holes_.begin(), holes_.end());
  return &fibHoles_;
}

// kabel zjeżdżający z bębna na słup albo do wykopu (zmienia się co klatkę)
void Game::fiberLive(std::vector<float>& out) const {
  Tri T{out};
  for (auto& j : jobs_) {   // przyłącze: kabel ze słupa do montera przy domu, pod koniec napięty na ścianie
    const FtthNet* net;
    const FtthHome* h = j.state == 1 ? jobHome(j, net) : nullptr;
    if (!h || h->drop || glm::length(xz(h->p) - vec2(cam_.position.x, cam_.position.z)) > 200.f) continue;
    const float u = std::clamp(j.work / std::max(j.steps[j.step].hours, 0.01f), 0.f, 1.f);
    const vec2 g = xz(h->p) + xz(h->out) * 0.6f;
    const vec3 low(g.x, map_.heightAt(g.x, g.y) + 1.15f, g.y);
    const auto& P = net->br[size_t(h->br)].path;
    auto top = [&](size_t i) { return P[i].p.y + (P[i].k == 1 ? H_NEW : H_POWER); };
    const size_t at = size_t(h->pt), m = muffOf(P, at);
    for (size_t i = at; i < m; i++) T.tube(dropSpan(P, i, top(i), top(i + 1), 2, 8), 0.007f, vec3(0.02f), 5);   // od mufy po słupach
    T.tube(dropLine(dropHook(P, at, top(at)), u > 0.55f ? h->p : low, u > 0.55f ? 1.f : 2.2f), 0.007f, vec3(0.02f), 5);
  }
  for (auto& [f, work, id] : fibers()) {
    size_t i;
    float t;
    if (!work || !fiberHead(*f, f->done, i, t)) continue;
    const auto& P = f->path;
    const vec2 a = xz(P[i].p), b = xz(P[i + 1].p), h = glm::mix(a, b, t);
    if (glm::length(h - vec2(cam_.position.x, cam_.position.z)) > 300.f) continue;
    const float L = std::max(glm::length(b - a), 0.1f);
    const vec2 d = (b - a) / L, sd(-d.y, d.x);
    const int k = segKind(P[i], P[i + 1]);
    if (k == 2) continue;
    if (k == 1 && t >= layPart(P[i], P[i + 1])) {   // spawanie: dwa końce kabla zwisają ze słupa na stolik ze spawarką
      const vec2 tq = b - d * 2.1f;
      const vec3 top = P[i + 1].p + vec3(sd.x * 0.16f, (P[i + 1].k == 1 ? H_NEW : H_POWER) - 1.0f, sd.y * 0.16f), tab(tq.x, map_.heightAt(tq.x, tq.y) + 0.80f, tq.y);
      for (float o : {-0.05f, 0.05f}) {
        const vec3 e = tab + vec3(d.x * (0.42f + o), 0, d.y * (0.42f + o)), w(d.x * o, 0, d.y * o);
        T.tube({top + w, top + w - vec3(0, 2.2f, 0), glm::mix(top, e, 0.62f) + w - vec3(0, 0.9f, 0), e + vec3(d.x * 0.35f, -0.12f, d.y * 0.35f), e}, 0.009f, vec3(0.02f), 6);
      }
      continue;
    }
    const vec2 dq = k == 1 ? b + d * 5.f + sd * 0.6f : h - d * std::min(L * t, TRENCH) - d * 3.5f + sd * -1.9f;
    const vec3 drum(dq.x, map_.heightAt(dq.x, dq.y) + 1.65f, dq.y);
    if (k == 1) {
      const vec3 p = P[i].p + vec3(sd.x * 0.22f, P[i].k == 1 ? H_NEW : H_POWER, sd.y * 0.22f);
      std::vector<vec3> c;
      const float sag = std::min(0.03f * L, 1.6f);
      for (int m = 0; m <= 14; m++) {
        const float u = float(m) / 14.f;
        c.push_back(glm::mix(p, drum, u) - vec3(0, 4.f * sag * u * (1 - u), 0));
      }
      T.tube(c, 0.009f, vec3(0.02f), 6);
    } else {
      const float back = std::min(L * t, TRENCH);
      if (back < 1.5f) continue;
      std::vector<vec3> c{drum};
      const vec2 e = h - d * (back - 0.5f);
      c.push_back(vec3(glm::mix(dq, e, 0.5f).x, map_.heightAt(e.x, e.y) + 0.75f, glm::mix(dq, e, 0.5f).y));
      c.push_back(vec3(e.x, map_.heightAt(e.x, e.y) + 0.05f, e.y));
      for (float u = back - 1.4f; u > 0.6f; u -= 1.2f) {
        const vec2 q = h - d * u + sd * (0.05f * std::sin(u * 2.f));
        c.push_back(vec3(q.x, map_.heightAt(q.x, q.y) - 0.69f, q.y));
      }
      T.tube(c, 0.022f, vec3(0.75f, 0.22f, 0.03f), 8);   // pomarańczowa rura HDPE z kablem
    }
  }
}

void Game::fiberModels(std::vector<std::pair<std::string, mat4>>& out) const {
  for (auto& p : fibProps_) out.push_back(p);
  for (auto& jb : jobs_) {
    const StaffJob* j = &jb;
    if (jb.state != 1) continue;
    size_t i;
    float t, hw;
    const Fiber* f;
    const FtthNet* net;
    if (const FtthHome* hm = jobHome(jb, net)) {   // przyłącze: jedna osoba na drabinie przy słupie, druga przy ścianie domu
      const auto& B = net->br[size_t(hm->br)].path;
      const size_t q = size_t(hm->pt);
      const vec3 p = B[q].p;
      if (glm::length(xz(p) - vec2(cam_.position.x, cam_.position.z)) > 500.f) continue;
      const vec2 d = glm::normalize(xz(B[std::min(q + 1, B.size() - 1)].p) - xz(B[q ? q - 1 : 0].p) + vec2(1e-5f, 0)), w = xz(hm->p) + xz(hm->out) * 0.55f;
      auto at = [&](const char* proto, vec2 c, float y, vec2 fr) { out.push_back({proto, glm::rotate(glm::translate(mat4(1), vec3(c.x, y, c.y)), std::atan2(fr.x, fr.y), vec3(0, 1, 0))}); };
      const float u = jb.work / std::max(jb.steps[jb.step].hours, 0.01f);
      const bool two = jb.crew.size() > 1;
      at("fib_drabina", xz(p), p.y, -d);
      if (!staffAtWork()) continue;
      if (two || u < 0.4f) at("worker", xz(p) - d * 0.52f, p.y + 4.75f, d);
      if (two || u >= 0.4f) at("worker", w, map_.heightAt(w.x, w.y), -xz(hm->out));
      continue;
    }
    if (!jobFiber(jb, f, hw) || !fiberHead(*f, f->done, i, t)) continue;
    const auto& P = f->path;
    const vec2 a = xz(P[i].p), b = xz(P[i + 1].p), h = glm::mix(a, b, t);
    const float L = std::max(glm::length(b - a), 0.1f);
    const vec2 d = (b - a) / L, sd(-d.y, d.x);
    if (glm::length(h - vec2(cam_.position.x, cam_.position.z)) > 700.f) continue;
    const int k = segKind(P[i], P[i + 1]), n = int(j->crew.size());
    const bool men = staffAtWork();   // sprzęt zostaje na noc, ludzie wracają do bazy
    auto put = [&](const char* proto, vec2 p, vec2 front, float up = 0.f) {
      out.push_back({proto, glm::rotate(glm::translate(mat4(1), vec3(p.x, map_.heightAt(p.x, p.y) + up, p.y)), std::atan2(front.x, front.y), vec3(0, 1, 0))});
    };
    const float lp = layPart(P[i], P[i + 1]);
    if (k == 1 && t >= lp) {   // spawanie włókien: stolik ze spawarką pod słupem, potem mufa idzie na słup
      const float u = (t - lp) / std::max(1.f - lp, 1e-3f);
      const vec2 q = b - d * 2.1f;
      put("fib_drabina", b, -d);
      if (u < 0.8f) put("fib_spaw", q, sd);
      if (u > 0.55f) put(P[i + 1].m == 2 ? "fib_skrzynka" : "fib_mufa", b, sd, muffY(f, i + 1, P[i + 1].p.y + (P[i + 1].k == 1 ? H_NEW : H_POWER) - 1.35f) - map_.heightAt(b.x, b.y));
      if (!men) continue;
      if (u < 0.8f) put("worker", q + sd * 0.72f, -sd);
      if (n > 1 || u >= 0.8f) {
        const float up = 4.1f, off = 1.55f - 0.2206f * up;   // na szczeblu pochylonej drabiny
        const vec2 w = b - d * off;
        put("worker", w, d, P[i + 1].p.y - map_.heightAt(w.x, w.y) + up);
      }
      if (n > 2) put("worker", q + sd * 0.95f - d * 1.25f, d);
    } else if (k == 1) {
      const vec2 dq = b + d * 5.f + sd * 0.6f;
      put("fib_beben", dq, -d);
      if (P[i + 1].k == 2 || t > 0.45f * lp) {
        put("fib_drabina", b, -d);
        if (men) put("worker", b - d * 0.52f, d, P[i + 1].p.y - map_.heightAt(b.x - d.x * 0.52f, b.y - d.y * 0.52f) + 4.75f);   // na drabinie przy uchwycie
      } else if (men) put("worker", b - d * 1.0f, d);
      if (men && n > 1) put("worker", dq - sd * 1.5f, sd);
      if (men && n > 2) put("worker", glm::mix(a, b, 0.6f) + sd * 0.8f, d);
    } else if (k == 0) {
      const float back = std::min(L * t, TRENCH);
      put("fib_koparka", h + d * 2.15f, -d);
      if (men) put("worker", h + d * 2.05f, -d, 0.20f);
      put("fib_beben", h - d * (back + 3.5f) - sd * 1.9f, -d);
      if (men && n > 1) put("worker", h - d * std::min(back * 0.55f, 6.f) - sd * 0.85f, sd);
      if (men && n > 2) put("worker", h - d * (back + 1.4f) - sd * 1.3f, d);
      if (men && n > 3) put("worker", h - d * (back + 5.5f) - sd * 0.6f, d);
    } else if (men) {
      const vec3 q = glm::mix(P[i].p, P[i + 1].p, t);
      for (int m = 0; m < std::min(n, 2); m++) put("worker", xz(q) + sd * 1.1f + d * float(m) * 1.3f, -sd);
    }
  }
}

// test: FIB_TEST=<stacja>:<skąd>:<przepustowość>:<sposób 0–2>[:<postęp 0–1, 2 = skończone>] – zlecenie, postęp i wynik w logu;
// FIB_CAM=<ułamek trasy, −1 = czoło robót>,<odległość>,<kąt °>,<wysokość> – kamera przy trasie; FIB_SAVE – zapis gry po teście
void Game::fiberTest() {
  static const char* ft = std::getenv("FIB_TEST");
  static const char* fc = std::getenv("FIB_CAM");
  if ((!ft && !fc) || sites_.empty() || state_ != State::Playing) return;
  static int si = 0, method = 2;
  static char from[32] = "base", cap[32] = "fo_1g";
  static float prog = 2.f;
  if (frameNo_ == 5 && ft) {
    std::sscanf(ft, "%d:%31[^:]:%31[^:]:%d:%f", &si, from, cap, &method, &prog);
    si %= int(sites_.size());
    refreshCandidates();
    jobs_.clear();
    while (staff_.size() < 3 && !candidates_.empty()) hireWorker(0, nullptr);
    money_ = std::max(money_, 5e6);
    if (std::getenv("FIB_UI")) return;
    for (int m = 0; m < 3; m++) {
      const double t0 = core::now();
      const FibPlan P = planFiber(si, from, m);
      int k[4] = {0, 0, 0, 0};
      float longest = 0;
      for (size_t i = 0; i < P.path.size(); i++) {
        k[P.path[i].k]++;
        if (i && segKind(P.path[i - 1], P.path[i]) == 1) longest = std::max(longest, glm::length(xz(P.path[i].p) - xz(P.path[i - 1].p)));
      }
      {   // gdzie na trasie jest most albo ściana (do FIB_CAM)
        float sum = 0, h = 0;
        for (size_t i = 0; i + 1 < P.path.size(); i++) sum += segHours(P.path[i], P.path[i + 1]);
        for (size_t i = 0; i + 1 < P.path.size(); i++) {
          if (segKind(P.path[i], P.path[i + 1]) == 2) LOG("  rura na trasie przy %.4f (%.0f, %.0f)", h / sum, P.path[i].p.x, P.path[i].p.z);
          h += segHours(P.path[i], P.path[i + 1]);
        }
      }
      LOG("światłowód plan %d: ok %d, punktów %zu (ziemia %d, nowe słupy %d, stare %d, rura %d), słupy %.0f m, ziemia %.0f m, rura %.0f m, najdłuższe przęsło %.0f m, %.1f h, %d zł, %.0f zł/mies., liczone %.1f ms",
          m, int(P.ok), P.path.size(), k[0], k[1], k[2], k[3], P.air, P.ground, P.duct, longest, P.hours, P.cost, P.fee, (core::now() - t0) * 1000.0);
    }
    std::string why;
    const float b0 = backhaulMbps(sites_[size_t(si)], &why);
    const double m0 = money_;
    const bool ok = orderFiber(si, from, cap, method, &why);
    LOG("światłowód zlecenie: %s %s, koszt %.0f, dosył przed %.0f", ok ? "przyjęte" : "ODRZUCONE", why.c_str(), m0 - money_, b0);
    if (ok) {
      jobs_.back().arrive = clock_.minutes;
      jobs_.back().work = prog >= 2 ? 1e5f : jobs_.back().steps[0].hours * prog;
    }
  }
  if (!ft)   // sama kamera po wczytaniu zapisu: pierwsza stacja ze światłowodem
    for (size_t i = 0; i < sites_.size(); i++)
      if (!sites_[i].fib.path.empty() || !sites_[i].fibNew.path.empty()) { si = int(i); break; }
  if (frameNo_ == 6 && std::getenv("FIB_UI")) {   // program Kadry → Światłowód dla tej stacji
    pcApp_ = 13, kadryMode_ = 2, pcJobSite_ = 0, fibTo_ = from, fibCap_ = cap, fibMethod_ = method;
    for (size_t i = 0, n = 0; i < sites_.size(); i++)
      if (sites_[i].station && ++n && int(i) == si) pcJobSite_ = int(n);
  }
  const Site& s = sites_[size_t(si)];
  if (frameNo_ == 40) {
    std::string why;
    const float b1 = backhaulMbps(s, &why);
    const LinkUse u = linkUse(s);
    LOG("światłowód: dosył po %.0f Mbit/s %s, zajęte %.1f / %.0f, opłata %.0f zł/mies., zleceń %zu, siatka %.2f MB, modeli %zu", b1, why.c_str(), u.own + u.transit, u.cap,
        fiberFee(s.fib), jobs_.size(), double(fibMesh_.size()) * 4 / 1e6, fibProps_.size());
    if (!inbox_.empty()) LOG("światłowód: ostatni list: %s", inbox_.back().body.c_str());
    if (std::getenv("FIB_SAVE")) saveGame(true);
  }
  if (frameNo_ >= 60 && frameNo_ % 60 == 0 && std::getenv("FIB_LOG")) {
    const GameDate d = gameDate(clock_.minutes);
    const StaffJob* j = nullptr;
    for (auto& q : jobs_)
      if (q.site == s.id) j = &q;
    LOG("światłowód %02d.%02d %02d:%02d: krok %zu, praca %.1f h, ułożone %.1f h, auto %d (%.0f, %.0f), stan łącza %s", d.day, d.month, d.hour, d.minute, j ? j->step : 99, j ? j->work : 0.f,
        s.fibNew.done, int(staffVan_.active), staffVan_.pos.x, staffVan_.pos.z, s.fib.model.c_str());
  }
  const Fiber& f = s.fibNew.path.empty() ? s.fib : s.fibNew;
  if (fc && f.path.size() > 1) {
    float u = -1, d = 12, az = 40, hc = 4;
    std::sscanf(fc, "%f,%f,%f,%f", &u, &d, &az, &hc);
    size_t i = 0;
    float t = 0, sum = 0;
    for (size_t k = 0; k + 1 < f.path.size(); k++) sum += segHours(f.path[k], f.path[k + 1]);
    if (!fiberHead(f, u < 0 ? f.done : sum * u, i, t)) i = f.path.size() - 2, t = 1;
    if (u < 0 && pole(f.path[i].k) && pole(f.path[i + 1].k)) t = 1;   // praca na słupach: ujęcie na słup, przy którym stoi ekipa
    const vec3 q = glm::mix(f.path[i].p, f.path[i + 1].p, t), e = f.path[i + 1].p - f.path[i].p;
    const float a = std::atan2(e.x, e.z) + glm::radians(az);
    const vec3 at = q + vec3(0, std::min(hc * 0.6f, 5.f), 0);
    cam_.position = q + vec3(std::sin(a) * d, hc, std::cos(a) * d);
    cam_.position.y = std::max(cam_.position.y, map_.heightAt(cam_.position.x, cam_.position.z) + 1.f);
    const vec3 v = glm::normalize(at - cam_.position);
    cam_.yaw = std::atan2(-v.x, -v.z);
    cam_.pitch = std::asin(v.y);
  }
}
