// Światłowód do domów (FTTH). Gracz zleca monterom sieć w miejscowości: kabel idzie od bazy albo od stacji ze światłowodem
// na słupach wzdłuż ulic, co kilka domów na słupie wisi mufa, w której monterzy spawają włókna. Mieszkańcy z domów przy gotowych
// mufach zamawiają internet (program Oferta: pakiety i ceny), a monterzy ciągną do nich przyłącza ze słupa.

#include "core/audio.h"
#include "core/core.h"
#include "game/fiber_util.h"
#include <random>
using namespace fib;

namespace {
struct Wall { const char* proto; float hx, hz, y; int units; };   // ściany budynków: połowa szerokości, wysokość przyłącza, lokale
constexpr Wall WALLS[] = {{"house_small", 4.0f, 4.5f, 2.62f, 1}, {"house_tall", 4.5f, 5.0f, 5.35f, 2}, {"house_modern", 5.0f, 5.0f, 5.3f, 1},
                          {"townhouse", 5.0f, 7.0f, 5.9f, 8},   {"shop", 7.0f, 6.0f, 3.9f, 1},        {"block", 23.0f, 6.0f, 6.35f, 40}};
const Wall* wallOf(const std::string& p) {
  for (auto& w : WALLS)
    if (p == w.proto) return &w;
  return nullptr;
}
std::mt19937& rng() {
  static std::mt19937 r(20060301u);
  return r;
}
std::string zlI(double v) {
  std::string s = std::to_string(long(std::llround(v)));
  for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(size_t(i), " ");
  return s + " zł";
}
/** miejsce na ścianie najbliższe słupowi */
void wallPoint(const RoadGraph::Bld& b, const Wall& w, vec2 pole, vec3& p, vec3& out) {
  const float c = std::cos(b.rot), s = std::sin(b.rot), hx = w.hx * b.scale, hz = w.hz * b.scale;
  const vec2 v = pole - xz(b.p), l(v.x * c - v.y * s, v.x * s + v.y * c);
  vec2 q, n;
  if (std::abs(l.x) - hx > std::abs(l.y) - hz) n = vec2(l.x < 0 ? -1 : 1, 0), q = vec2(n.x * hx, std::clamp(l.y, -hz + 0.5f, hz - 0.5f));
  else n = vec2(0, l.y < 0 ? -1 : 1), q = vec2(std::clamp(l.x, -hx + 0.5f, hx - 0.5f), n.y * hz);
  auto W = [&](vec2 a) { return vec2(a.x * c + a.y * s, -a.x * s + a.y * c); };
  const vec2 g = xz(b.p) + W(q + n * 0.06f), o = W(n);
  p = vec3(g.x, b.p.y + w.y * b.scale, g.y);
  out = vec3(o.x, 0, o.y);
}
/** czy punkt przyłącza leży na ścianie tego budynku */
bool onWall(vec2 p, vec2 at, float rot, float scale, const Wall& w) {
  const float c = std::cos(rot), s = std::sin(rot);
  const vec2 v = p - at, l(v.x * c - v.y * s, v.x * s + v.y * c);
  return std::abs(l.x) < w.hx * scale + 0.3f && std::abs(l.y) < w.hz * scale + 0.3f;
}
}  // namespace

// ------------------------------------------------------------------ oferta: prędkości i ceny

std::vector<int> Game::ftthSpeeds(float y) {
  struct T { int mbps; float from, to; };
  static const T v[] = {{10, 2006, 2011}, {20, 2006, 2013}, {50, 2008, 2016}, {100, 2009, 2020}, {300, 2013, 2100}, {600, 2016, 2100}, {1000, 2017, 2100}, {2000, 2020, 2100}, {8000, 2022.5f, 2100}};
  std::vector<int> o;
  for (auto& t : v)
    if (y >= t.from && y < t.to) o.push_back(t.mbps);
  return o;
}

int Game::ftthRef(int mbps, float y) {   // ile za taką prędkość bierze się w tym roku na rynku
  static const int STEP[] = {0, 14, 32, 55, 110, 170};
  const auto v = ftthSpeeds(y);
  size_t k = 0;
  while (k + 1 < v.size() && v[k] < mbps) k++;
  const float old = v.empty() || mbps >= v.front() ? 0.f : 12.f;   // prędkość już przestarzała
  return int(std::lround(49.f + std::max(0.f, y - 2006.f) * 0.9f - old)) + STEP[std::min<size_t>(k, 5)];
}

void Game::ftthDefaults() {
  const GameDate d = gameDate(clock_.minutes);
  const float y = float(d.year) + float(d.yday) / 365.f;
  const auto v = ftthSpeeds(y);
  bool any = false;
  for (auto& p : ftthPacks_) any |= p.mbps > 0;
  if (any || v.empty()) return;
  for (size_t k = 0; k < 3; k++)
    if (k < v.size()) ftthPacks_[k] = {v[k], ftthRef(v[k], y)};
}

float Game::ftthShares(float y, float share[3]) const {
  // popyt: im niższa cena względem rynku, tym więcej umów; prędkości spoza aktualnej oferty rynku mało kto chce
  static const float W[] = {0.50f, 0.36f, 0.20f, 0.12f, 0.08f, 0.05f};
  const auto v = ftthSpeeds(y);
  float U = 0;
  for (int k = 0; k < 3; k++) {
    share[k] = 0;
    const FtthPack& p = ftthPacks_[k];
    bool twice = p.mbps <= 0;
    for (int q = 0; q < k; q++) twice |= ftthPacks_[q].mbps == p.mbps;
    if (twice) continue;
    float w = 0.16f;
    for (size_t i = 0; i < v.size(); i++)
      if (v[i] == p.mbps) w = W[std::min<size_t>(i, 5)];
    share[k] = w * std::min(std::exp(-float(p.price - ftthRef(p.mbps, y)) / 15.f), 4.f);
    U += share[k];
  }
  for (int k = 0; k < 3; k++) share[k] = U > 0 ? share[k] / U : 0.f;
  const float want = std::clamp(0.50f + (y - 2006.f) * 0.055f, 0.5f, 1.f);   // z latami internet chce mieć prawie każdy dom
  return std::min(0.66f * U / (U + 0.45f) * want * (1.f + 0.3f * awareness_), 0.85f);
}

float Game::ftthArpu(float y) const {
  float s[3], v = 0;
  ftthShares(y, s);
  for (int k = 0; k < 3; k++) v += s[k] * float(ftthPacks_[k].price);
  return v;
}

float Game::ftthMbps(const FtthNet& n, bool busy, bool hurt) const {
  const int subs = ftthCount(n, hurt ? 3 : 0);
  if (!subs) return 0;
  const GameDate d = gameDate(clock_.minutes);
  const float y = float(d.year) + float(d.yday) / 365.f;
  static const vec2 K[] = {{2006, 0.05f}, {2010, 0.2f}, {2014, 0.65f}, {2018, 1.5f}, {2022, 2.6f}, {2027, 4.2f}, {2035, 7.f}};   // Mbit/s na dom w szczycie
  float k = K[0].y;
  for (size_t i = 0; i + 1 < std::size(K); i++)
    if (y >= K[i].x) k = glm::mix(K[i].y, K[i + 1].y, std::min((y - K[i].x) / (K[i + 1].x - K[i].x), 1.f));
  return float(subs) * k * (busy ? 1.f : trafficProfile(d.hourF));
}

int Game::ftthCount(const FtthNet& n, int what) const {
  int s = 0;
  for (auto& h : n.homes) s += what == 0 ? h.subs : what == 1 ? h.waiting() : what == 3 ? h.ws[0] + h.ws[1] + h.ws[2] + h.ws[3] : what == 4 ? h.wait : n.done >= h.at ? h.units : 0;
  return s;
}
int Game::ftthSubs() const {
  int s = 0;
  for (auto& n : ftth_) s += ftthCount(n, 0);
  return s;
}
Game::FtthNet* Game::ftthNet(const std::string& site) {
  if (site.rfind("ftth:", 0) != 0) return nullptr;
  for (auto& n : ftth_)
    if (site.compare(5, std::string::npos, n.id) == 0) return &n;
  return nullptr;
}
const Game::FtthHome* Game::jobHome(const StaffJob& j, const FtthNet*& n) const {
  if (j.step >= j.steps.size() || j.steps[j.step].kind != 8) return nullptr;
  n = ftthNet(j.site);
  const int k = j.steps[j.step].sector;
  return n && k >= 0 && k < int(n->homes.size()) ? &n->homes[size_t(k)] : nullptr;
}
bool Game::ftthUp(const FtthNet& n) const {
  if (n.from == "base") return stationNet(-1).bbuTransmission;
  const Site* s = findSite(n.from);
  return s && backhaulMbps(*s) > 0;
}

// postęp budowy: godziny całej sieci rozłożone na odnogi po kolei
void Game::ftthSync(FtthNet& n) {
  float h = n.done;
  for (auto& f : n.br) {
    float need = 0;
    for (size_t i = 0; i + 1 < f.path.size(); i++) need += segHours(f.path[i], f.path[i + 1]);
    if (h >= need - 1e-3f && (h > 0 || need <= 0)) {
      if (f.done < 1e8f) f.since = clock_.minutes;
      f.done = 1e9f;
    } else f.done = h > 0 || &f == &n.br.front() ? std::max(h, 0.f) : -1.f;
    h -= need;
  }
}

// ------------------------------------------------------------------ plan sieci

Game::FtthPlan Game::planFtth(int town, int limit) const {
  FtthPlan R;
  if (town < 0 || town >= int(map_.towns.size())) return R;
  const Town& T = map_.towns[size_t(town)];
  const RoadGraph& G = graphOf(map_, mapId_);
  FtthNet& N = R.net;
  N.town = T.name;
  if (G.node.empty()) return R;
  auto nodeP = [&](int n) { return xz(map_.roads[size_t(G.node[size_t(n)].first)].points[size_t(G.node[size_t(n)].second)]); };
  // skąd: istniejąca sieć w tej miejscowości, a jak jej nie ma – najbliższe miejsce ze światłowodem
  std::vector<vec3> own;
  std::vector<FibPt> old;   // słupy naszej sieci w tej miejscowości
  std::vector<vec2> served;
  for (auto& n : ftth_) {
    for (auto& f : n.br)
      for (auto& p : f.path) {
        if (p.k == 1) own.push_back(p.p);
        if (n.town == T.name && pole(p.k)) old.push_back(p);
      }
    for (auto& h : n.homes) served.push_back(xz(h.p));
    if (n.town == T.name) N.from = n.from;
  }
  for (auto& s : sites_)
    for (auto* f : {&s.fib, &s.fibNew})
      for (auto& p : f->path)
        if (p.k == 1) own.push_back(p.p);
  if (old.empty()) {
    N.from = "base";
    float best = glm::length(xz(map_.base.garage) - xz(T.position));
    for (auto& s : sites_)
      if (const float d = glm::length(xz(s.pos) - xz(T.position)); s.built && !s.fib.model.empty() && d < best) best = d, N.from = s.id;
  }
  // domy
  struct Cand { const RoadGraph::Bld* b; const Wall* w; int node; float d; };
  std::vector<Cand> C;
  const auto& GR = map_.base.station.growth;
  for (auto& b : G.blds) {
    const Wall* w = wallOf(b.proto);
    if (!w || b.scale <= 0.01f || glm::length(xz(b.p) - xz(T.position)) > T.radius * 1.45f) continue;
    bool skip = false;
    for (auto& q : served) skip |= onWall(q, xz(b.p), b.rot, b.scale, *w);
    for (size_t g = 0; g < GR.size() && g < growth_.size() && !skip; g++)   // dom, którego jeszcze nie zbudowano
      skip = !growth_[g].shown && std::abs(GR[g].pos.x - b.p.x) < 0.3f && std::abs(GR[g].pos.z - b.p.z) < 0.3f;
    if (skip) continue;
    int bn = -1;
    float bd = 75.f;
    for (size_t n = 0; n < G.node.size(); n++)
      if (const float d = glm::length(nodeP(int(n)) - xz(b.p)); d < bd) bd = d, bn = int(n);
    if (bn >= 0) C.push_back({&b, w, bn, 0.f});
  }
  if (C.empty()) {
    R.why = old.empty() ? "Nie ma tu domów przy drogach" : "Wszystkie domy są już w zasięgu sieci";
    return R;
  }
  // najkrótsze drogi od źródła
  std::vector<float> D;
  std::vector<int> prev;
  auto dijkstra = [&](const std::vector<std::pair<float, int>>& seeds) {
    D.assign(G.node.size(), 1e9f);
    prev.assign(G.node.size(), -1);
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> q;
    for (auto& [c, n] : seeds)
      if (c < D[size_t(n)]) D[size_t(n)] = c, q.push({c, n});
    while (!q.empty()) {
      auto [c, n] = q.top();
      q.pop();
      if (c > D[size_t(n)]) continue;
      for (auto& [o, w] : G.adj[size_t(n)])
        if (c + w < D[size_t(o)]) D[size_t(o)] = c + w, prev[size_t(o)] = n, q.push({c + w, o});
    }
  };
  FibEnd src;
  if (old.empty()) {
    src = fiberEnd(N.from == "base" ? -1 : siteIndex(N.from));
    dijkstra(roadEntries(map_, G, src.g));
    int near = C[0].node;
    for (auto& c : C)
      if (D[size_t(c.node)] < D[size_t(near)]) near = c.node;
    while (prev[size_t(near)] >= 0) near = prev[size_t(near)];
    dijkstra({{0.f, near}});   // jedno wyjście z szafy na drogę
  } else {
    std::vector<std::pair<float, int>> seeds;
    for (size_t n = 0; n < G.node.size(); n++)
      for (auto& p : old)
        if (glm::length(nodeP(int(n)) - xz(p.p)) < 18.f) { seeds.push_back({0.f, int(n)}); break; }
    dijkstra(seeds);
  }
  for (auto& c : C) c.d = D[size_t(c.node)];
  C.erase(std::remove_if(C.begin(), C.end(), [](auto& c) { return c.d > 1e8f; }), C.end());
  std::sort(C.begin(), C.end(), [](auto& a, auto& b) { return a.d < b.d; });
  if (int(C.size()) > limit) R.left = int(C.size()) - limit, C.resize(size_t(limit));
  if (C.empty()) {
    R.why = "Do domów nie prowadzi żadna droga";
    return R;
  }
  // drzewo ulic: każda odnoga to najdłuższa ścieżka, z której odchodzą następne
  std::vector<char> need(G.node.size(), 0);
  for (auto& c : C)
    for (int n = c.node; n >= 0 && !need[size_t(n)]; n = prev[size_t(n)]) need[size_t(n)] = 1;
  std::vector<int> order;
  for (size_t n = 0; n < G.node.size(); n++)
    if (need[n]) order.push_back(int(n));
  std::sort(order.begin(), order.end(), [&](int a, int b) { return D[size_t(a)] < D[size_t(b)]; });
  std::map<int, std::vector<int>> ch;
  std::map<int, float> deep;
  std::vector<int> roots;
  for (size_t i = order.size(); i-- > 0;) {
    const int n = order[i], p = prev[size_t(n)];
    deep[n] = std::max(deep[n], D[size_t(n)]);
    if (p >= 0) ch[p].push_back(n), deep[p] = std::max(deep[p], deep[n]);
  }
  for (int n : order)
    if (prev[size_t(n)] < 0) roots.push_back(n);
  struct Todo { int node, br, pt; FibPt from; };
  std::vector<std::pair<int, int>> parent;   // odnoga → (odnoga, punkt), z której wychodzi
  std::queue<Todo> q;
  for (int n : roots) {
    Todo t{n, -1, 0, {}};
    float best = 1e9f;
    for (auto& p : old)
      if (const float d = glm::length(xz(p.p) - nodeP(n)); d < best) best = d, t.from = p;
    q.push(t);
  }
  while (!q.empty()) {
    const Todo t = q.front();
    q.pop();
    std::vector<int> seq{t.node}, side;
    for (int n = t.node; ch.count(n);) {
      auto& c = ch[n];
      int m = c[0];
      for (int o : c)
        if (deep[o] > deep[m]) m = o;
      for (int o : c)
        if (o != m) side.push_back(o);
      seq.push_back(m);
      n = m;
    }
    Fiber f;
    std::vector<FibPt> mid;
    for (size_t a = 0; a < seq.size();) {
      const int r = G.node[size_t(seq[a])].first;
      size_t b = a;
      while (b + 1 < seq.size() && G.node[size_t(seq[b + 1])].first == r) b++;
      poleRun(map_, G, r, G.node[size_t(seq[a])].second, G.node[size_t(seq[b])].second, own, mid);
      a = b + 1;
    }
    if (t.br < 0 && old.empty()) {   // od szafy do pierwszego słupa w ziemi
      f.path.assign(src.in.rbegin(), src.in.rend());
      if (!mid.empty() && glm::length(xz(mid.front().p) - src.g) > src.r + 24.f && !housesHit(G, src.g, xz(mid.front().p))) {
        const vec2 v = glm::normalize(xz(mid.front().p) - src.c), s0 = src.c + v * src.r;
        const float L = glm::length(xz(mid.front().p) - s0);
        const int k = std::max(1, int(std::ceil(L / 46.f)));
        for (int i = 0; i < k; i++)
          if (const vec2 p = s0 + v * (L * float(i) / float(k)); !onRoad(map_, p, 0.7f)) f.path.push_back({vec3(p.x, map_.heightAt(p.x, p.y), p.y), 1});
      }
    } else f.path.push_back(t.from);
    f.path.back().m = 0;
    for (auto& p : mid)
      if (!pole(f.path.back().k) || glm::length(xz(p.p) - xz(f.path.back().p)) > 1.f) f.path.push_back(p);
    for (auto& p : f.path)
      if (p.k == 1) own.push_back(p.p);
    const int me = int(N.br.size());
    for (int s : side) {
      const vec2 at = nodeP(prev[size_t(s)]);
      Todo u{s, me, 0, f.path[0]};
      float best = 1e9f;
      for (size_t i = 0; i < f.path.size(); i++)
        if (const float d = glm::length(xz(f.path[i].p) - at); pole(f.path[i].k) && d < best) best = d, u.pt = int(i), u.from = f.path[i];
      q.push(u);
    }
    N.br.push_back(f);
    parent.push_back({t.br, t.pt});
  }
  // każdy dom do najbliższego słupa (z omijaniem innych domów)
  struct Pl { int br, pt; vec2 p; };
  std::vector<Pl> PL;
  for (size_t b = 0; b < N.br.size(); b++)
    for (size_t i = 0; i < N.br[b].path.size(); i++)
      if (pole(N.br[b].path[i].k) && (i || (parent[b].first < 0 && old.empty()))) PL.push_back({int(b), int(i), xz(N.br[b].path[i].p)});
  for (auto& c : C) {
    std::vector<std::pair<float, size_t>> d;
    const float reach = 58.f + (c.w->units > 10 ? 16.f : 0.f);
    for (size_t i = 0; i < PL.size(); i++)
      if (const float l = glm::length(PL[i].p - xz(c.b->p)); l < reach) d.push_back({l, i});
    if (d.empty()) { R.left++; continue; }
    std::sort(d.begin(), d.end());
    FtthHome best;
    float bc = 1e9f;
    for (size_t k = 0; k < d.size() && k < 3; k++) {
      FtthHome h;
      wallPoint(*c.b, *c.w, PL[d[k].second].p, h.p, h.out);
      const float cost = glm::length(xz(h.p) - PL[d[k].second].p) + 30.f * float(housesHit(G, PL[d[k].second].p, xz(h.p)));
      if (cost >= bc) continue;
      bc = cost;
      h.br = PL[d[k].second].br, h.pt = PL[d[k].second].pt, h.units = c.w->units;
      best = h;
    }
    N.homes.push_back(best);
  }
  // przycinanie: końce odnóg bez domów, puste odnogi
  std::vector<int> last(N.br.size(), 0), map(N.br.size(), -1);
  for (auto& h : N.homes) last[size_t(h.br)] = std::max(last[size_t(h.br)], h.pt);
  for (size_t b = N.br.size(); b-- > 0;)
    if (last[b] > 0 && parent[b].first >= 0) last[size_t(parent[b].first)] = std::max(last[size_t(parent[b].first)], parent[b].second);
  std::vector<Fiber> keep;
  std::vector<std::pair<int, int>> par;
  for (size_t b = 0; b < N.br.size(); b++) {
    if (last[b] <= 0) continue;
    map[b] = int(keep.size());
    N.br[b].path.resize(size_t(last[b]) + 1);
    keep.push_back(N.br[b]);
    par.push_back({parent[b].first < 0 ? -1 : map[size_t(parent[b].first)], parent[b].second});
  }
  N.br = keep;
  for (auto& h : N.homes) h.br = map[size_t(h.br)];
  if (N.homes.empty()) {
    R.why = "Przy tych domach nie da się postawić słupów";
    return R;
  }
  // mufy: na odgałęzieniach, na końcu i co ok. 8 lokali
  std::vector<std::vector<int>> load(N.br.size());
  std::vector<std::vector<char>> must(N.br.size());
  for (size_t b = 0; b < N.br.size(); b++) load[b].assign(N.br[b].path.size(), 0), must[b].assign(N.br[b].path.size(), 0);
  for (auto& h : N.homes) load[size_t(h.br)][size_t(h.pt)] += std::min(h.units, 8), R.units += h.units;
  for (auto& [b, i] : par)
    if (b >= 0) must[size_t(b)][size_t(i)] = 1;
  float t0 = 0, cost = 4300.f;
  std::vector<std::vector<float>> at(N.br.size());
  for (size_t b = 0; b < N.br.size(); b++) {
    auto& P = N.br[b].path;
    int acc = 0;
    float since = 0;
    for (size_t i = 0; i < P.size(); i++) {
      if (i) since += glm::length(xz(P[i].p) - xz(P[i - 1].p));
      if (!pole(P[i].k) || (i == 0 && b)) continue;
      acc += load[b][i];
      P[i].m = i + 1 == P.size() || must[b][i] || acc >= 8 || (acc && since > 170.f);
      if (P[i].m && ftthBox_) P[i].m = 2;
      if (P[i].m) acc = 0, since = 0, N.muffs++;
    }
    at[b].assign(P.size(), 0.f);
    for (size_t i = 0; i < P.size(); i++) {
      if (i) t0 += segHours(P[i - 1], P[i]);
      at[b][i] = t0;
      const bool mine = i || (par[b].first < 0 && old.empty());
      bool have = false;
      if (P[i].k == 1)
        for (auto& s : sites_)
          for (auto* f : {&s.fib, &s.fibNew})
            for (auto& o : f->path) have |= o.k == 1 && glm::length(xz(o.p) - xz(P[i].p)) < 0.5f;
      if (mine && (P[i].k == 2 || have)) R.oldPoles++, cost += 120.f, N.fee += P[i].k == 2 ? 4.f : 0.f;
      else if (mine && P[i].k == 1) R.newPoles++, cost += 620.f;
      if (!i) continue;
      const float L = glm::length(xz(P[i].p) - xz(P[i - 1].p));
      const bool air = segKind(P[i - 1], P[i]) == 1;
      (air ? R.air : R.ground) += L;
      cost += L * (air ? 12.f : 25.f);
    }
    N.br[b].to = std::to_string(b);
    N.br[b].done = -1;
  }
  R.trunk = 1e9f;
  for (auto& h : N.homes) {
    const auto& P = N.br[size_t(h.br)].path;
    size_t i = size_t(h.pt);
    while (i + 1 < P.size() && !P[i].m) i++;
    h.at = at[size_t(h.br)][i];
    R.trunk = std::min(R.trunk, old.empty() ? glm::length(xz(P[size_t(h.pt)].p) - src.g) : 0.f);
  }
  N.hours = t0;
  cost += float(N.muffs) * (ftthBox_ ? 450.f : 390.f) + float(R.units) * 24.f;
  bool olt = false;
  for (auto& n : ftth_) olt |= n.from == N.from;
  if (!olt) cost += 22000.f;   // centralka OLT
  R.cost = int(std::ceil(cost / 100.f)) * 100;
  R.ok = true;
  return R;
}

// ------------------------------------------------------------------ zlecenia

bool Game::orderFtth(int town, int limit, std::string* why) {
  auto no = [&](const std::string& t) {
    if (why) *why = t;
    return false;
  };
  const GameDate gd = gameDate(clock_.minutes);
  if (float(gd.year) < FTTH_FROM) return no("Światłowód do domów wejdzie na rynek w 2006 r.");
  std::vector<int> crew;
  for (int i = 0; i < int(staff_.size()) && crew.size() < 4; i++)
    if (!workerBusy(i)) crew.push_back(i);
  if (crew.size() < 2) return no("Do prac na słupach potrzeba co najmniej dwóch wolnych monterów (BHP)");
  for (auto& n : ftth_)
    if (town >= 0 && town < int(map_.towns.size()) && n.town == map_.towns[size_t(town)].name && n.done < n.hours) return no("Monterzy jeszcze budują sieć w tej miejscowości");
  FtthPlan P = planFtth(town, limit);
  if (!P.ok) return no(P.why.empty() ? "Nie da się poprowadzić sieci" : P.why);
  if (money_ < P.cost) return no("Za mało pieniędzy: potrzeba " + zlI(P.cost));
  money_ -= P.cost;
  monthCost_ += float(P.cost);
  int id = 1;
  for (auto& n : ftth_) id = std::max(id, std::atoi(n.id.c_str() + 1) + 1);
  P.net.id = "f" + std::to_string(id);
  P.net.since = clock_.minutes;
  P.net.grown = grownCount_;
  for (auto& f : P.net.br) f.to = P.net.id + "/" + f.to;
  ftthSync(P.net);
  ftth_.push_back(P.net);
  ftthRev_++;
  ftthDefaults();
  StaffJob j;
  j.site = "ftth:" + P.net.id;
  j.crew = crew;
  JobStep a;
  a.kind = 7, a.hours = P.net.hours;
  j.steps = {a};
  const float km = glm::length(xz(P.net.br[0].path[0].p) - xz(map_.base.garage)) / 1000.f * 1.3f;
  j.arrive = nextWorkTime(clock_.minutes) + (25.0 + km / 45.0 * 60.0) * officeTime();
  jobs_.push_back(j);
  float speed = 0;
  for (int c : crew) speed += 0.8f + 0.2f * float(staff_[size_t(c)].level);
  char b[700];
  std::snprintf(b, sizeof(b), "Miejscowość: %s, sieć wychodzi z: %s. %s kabla na słupach (%d istniejących, %d nowych), %d %s, w zasięgu %zu budynków (%d lokali). "
                "Praca zajmie ok. %d dni roboczych (%zu monterów, 7–17). Koszt %s. Domy przy każdej gotowej mufie mogą od razu zamawiać internet – pakiety i ceny ustawisz w programie Oferta.",
                P.net.town.c_str(), siteName(P.net.from).c_str(), kmS(P.air).c_str(), P.oldPoles, P.newPoles, P.net.muffs, ftthBox_ ? "skrzynek" : "muf", P.net.homes.size(), P.units,
                std::max(1, int(std::ceil(P.net.hours / (speed * 0.8f) / 10.f))), crew.size(), zlI(P.cost).c_str());
  mail("Kadry – zlecenie", "Budowa sieci światłowodowej do domów: " + P.net.town, b);
  audio::play("ui_click", 0.6f);
  return true;
}

template <class N, class H> static bool boxAt(const N& n, const H& h) {   // dom obsługuje najbliższa dalsza mufa albo skrzynka na odnodze
  const auto& P = n.br[size_t(h.br)].path;
  size_t i = size_t(h.pt);
  while (i + 1 < P.size() && !P[i].m) i++;
  return P[i].m == 2;
}

int Game::ftthSwitchBoxes(FtthNet& n, bool pay) {
  int c = 0;
  float h = n.done;
  for (auto& f : n.br)
    for (size_t i = 0; i + 1 < f.path.size(); i++) {
      h -= segHours(f.path[i], f.path[i + 1]);
      if (h < -SPLICE_H && f.path[i + 1].m == 1) c++, f.path[i + 1].m = pay ? 2 : 1;   // spawanie jeszcze się nie zaczęło
    }
  if (pay && c) {
    money_ -= c * 60.0, monthCost_ += float(c) * 60.f;
    ftthRev_++;
  }
  return c;
}

bool Game::orderDrops(size_t k, std::string* why) {
  auto no = [&](const std::string& t) {
    if (why) *why = t;
    return false;
  };
  if (k >= ftth_.size()) return no("Brak sieci");
  FtthNet& n = ftth_[k];
  const std::string site = "ftth:" + n.id;
  for (auto& j : jobs_)
    if (j.site == site && !j.steps.empty() && j.steps[0].kind == 8) return no("Monterzy już robią tam przyłącza");
  std::vector<int> crew;
  for (int i = 0; i < int(staff_.size()) && crew.size() < 2; i++)
    if (!workerBusy(i)) crew.push_back(i);
  if (crew.empty()) return no(staff_.empty() ? "Nie masz monterów – zatrudnij ich w programie Kadry" : "Wszyscy monterzy są zajęci");
  std::vector<int> order;
  for (size_t i = 0; i < n.homes.size(); i++)
    if (n.homes[i].waiting() > 0) order.push_back(int(i));
  if (order.empty()) return no("Nikt nie czeka na przyłącze");
  std::sort(order.begin(), order.end(), [&](int a, int b) { return n.homes[size_t(a)].asked < n.homes[size_t(b)].asked; });
  if (order.size() > 10) order.resize(10);
  std::sort(order.begin(), order.end(), [&](int a, int b) { return n.homes[size_t(a)].at < n.homes[size_t(b)].at; });   // po kolei wzdłuż ulicy
  StaffJob j;
  j.site = site;
  j.crew = crew;
  for (int i : order) {
    const FtthHome& h = n.homes[size_t(i)];
    JobStep s;
    s.kind = 8, s.sector = i, s.hours = (h.drop ? 0.2f : boxAt(n, h) ? 0.75f : 1.1f) + 0.35f * float(h.waiting());   // w skrzynce wystarczy wpiąć wtyczkę
    j.steps.push_back(s);
  }
  const float km = glm::length(xz(n.homes[size_t(order[0])].p) - xz(map_.base.garage)) / 1000.f * 1.3f;
  j.arrive = nextWorkTime(clock_.minutes) + (20.0 + km / 45.0 * 60.0) * officeTime();
  jobs_.push_back(j);
  return true;
}

void Game::ftthStep(StaffJob& j, const JobStep& st) {
  FtthNet* n = ftthNet(j.site);
  if (!n) return;
  ftthRev_++;
  if (st.kind == 7) {
    n->done = n->hours + 1.f;
    ftthSync(*n);
    return;
  }
  if (st.sector < 0 || st.sector >= int(n->homes.size())) return;
  FtthHome& h = n->homes[size_t(st.sector)];
  const int hw = h.waiting() - h.wait;
  if (h.waiting() <= 0) return;
  const double cost = (h.drop ? 0 : 130) + 170.0 * h.wait + 40.0 * hw;   // kabel, puszka, terminal ONT z routerem (dla hurtu daje go operator)
  money_ += 150.0 * hw, monthIncome_ += 150.f * float(hw);   // opłata za uruchomienie linii
  money_ -= cost;
  monthCost_ += float(cost);
  h.drop = true;
  h.subs = std::min(h.units, h.subs + h.wait);
  j.mounted += h.wait + hw;
  h.wait = 0;
  for (int o = 0; o < 4; o++) h.ws[o] += h.ww[o], h.ww[o] = 0;
}

void Game::ftthDone(const StaffJob& j) {   // zlecenie skończone
  const FtthNet* n = ftthNet(j.site);
  if (!n) return;
  if (!j.steps.empty() && j.steps[0].kind == 8) {
    if (j.mounted > 0) toast("Nowe przyłącza światłowodowe: " + std::to_string(j.mounted) + " (" + ftthName(*n) + ")");
    return;
  }
  char b[500];
  std::snprintf(b, sizeof(b), "Skończyliśmy. Kabel wisi na wszystkich ulicach, włókna w %d mufach pospawane i pomierzone reflektometrem. W zasięgu jest %zu budynków (%d lokali), "
                "%d klientów już korzysta, %d czeka na przyłącze.",
                n->muffs, n->homes.size(), ftthCount(*n, 2), ftthCount(*n, 0), ftthCount(*n, 1));
  mail("Monterzy – raport", "Sieć światłowodowa gotowa: " + n->town, b);
  toast("Sieć światłowodowa gotowa: " + n->town);
  addNews((opName_ == "Twój operator" ? std::string("Lokalny operator") : opName_) + " podłącza domy do światłowodu – " + n->town,
          "Na słupach pojawiły się nowe kable i mufy, a mieszkańcy mogą zamawiać szybki internet w domu. Przyłącza robią monterzy operatora.");
}

// ------------------------------------------------------------------ klienci

// starsze zapisy: ten sam budynek bywał dopisany do sieci wiele razy – zostaje pierwszy wpis z klientami pozostałych (najwyżej tylu, ile jest lokali)
void Game::ftthMergeHomes() {
  const RoadGraph& G = graphOf(map_, mapId_);
  std::vector<FtthHome*> first(G.blds.size(), nullptr);
  std::vector<std::vector<FtthHome>> old(ftth_.size());
  std::vector<std::vector<int>> to(ftth_.size());
  int cut = 0;
  for (size_t k = 0; k < ftth_.size(); k++) {
    old[k].swap(ftth_[k].homes);
    ftth_[k].homes.reserve(old[k].size());   // wskaźniki w first muszą zostać ważne
    for (auto& h : old[k]) {
      size_t b = 0;
      for (; b < G.blds.size(); b++)
        if (const Wall* w = wallOf(G.blds[b].proto); w && onWall(xz(h.p), xz(G.blds[b].p), G.blds[b].rot, G.blds[b].scale, *w)) break;
      if (b == G.blds.size() || !first[b]) {
        to[k].push_back(int(ftth_[k].homes.size()));
        ftth_[k].homes.push_back(h);
        if (b < G.blds.size()) first[b] = &ftth_[k].homes.back();
        continue;
      }
      FtthHome& f = *first[b];
      if (h.waiting()) f.asked = f.waiting() ? std::min(f.asked, h.asked) : h.asked;
      auto add = [&](int& a, int v) { a += std::clamp(f.units - f.subs - f.wait - f.others(), 0, v); };
      add(f.subs, h.subs), add(f.wait, h.wait);
      for (int o = 0; o < 4; o++) add(f.ws[o], h.ws[o]), add(f.ww[o], h.ww[o]);
      f.drop |= h.drop;
      to[k].push_back(-1);
      cut++;
    }
  }
  if (!cut) return;
  for (auto& j : jobs_)   // zlecenia przyłączy wskazują domy numerami
    for (size_t k = 0; k < ftth_.size(); k++)
      if (j.site == "ftth:" + ftth_[k].id)
        for (auto& s : j.steps)
          if (s.kind == 8) s.sector = s.sector >= 0 && s.sector < int(to[k].size()) ? to[k][size_t(s.sector)] : -1;
  LOG("światłowód: usunięto %d powtórzonych budynków", cut);
}

std::string Game::ftthName(const FtthNet& n) const {   // kilka sieci w jednej miejscowości: „Sarnowiec, część 2”
  int all = 0, me = 0;
  for (auto& o : ftth_)
    if (o.town == n.town) {
      all++;
      if (o.id == n.id) me = all;
    }
  return all > 1 ? n.town + ", część " + std::to_string(me) : n.town;
}

void Game::ftthNewHomes(FtthNet& n) {   // domy zbudowane przy gotowych słupach same wchodzą w zasięg sieci
  if (n.grown == grownCount_) return;
  n.grown = grownCount_;
  const auto& GR = map_.base.station.growth;
  const RoadGraph& G = graphOf(map_, mapId_);
  for (size_t g = 0; g < GR.size() && g < growth_.size(); g++) {
    const Wall* w = wallOf(GR[g].proto);
    if (!w || !growth_[g].shown || GR[g].town != n.town) continue;
    const vec2 c = xz(GR[g].pos);
    bool have = false;
    for (auto& o : ftth_)
      for (auto& h : o.homes) have |= onWall(xz(h.p), c, growth_[g].rot, growth_[g].scale, *w);
    if (have) continue;
    FtthHome h;
    float best = 58.f;
    for (size_t b = 0; b < n.br.size(); b++)
      for (size_t i = b ? 1 : 0; i < n.br[b].path.size(); i++)
        if (const float d = glm::length(xz(n.br[b].path[i].p) - c); pole(n.br[b].path[i].k) && d < best) best = d, h.br = int(b), h.pt = int(i);
    if (best >= 58.f) continue;
    const RoadGraph::Bld bl{GR[g].proto, vec3(c.x, growth_[g].y, c.y), growth_[g].rot, growth_[g].scale};
    const vec2 p = xz(n.br[size_t(h.br)].path[size_t(h.pt)].p);
    wallPoint(bl, *w, p, h.p, h.out);
    if (housesHit(G, p, xz(h.p)) > 2) continue;
    h.units = w->units;
    h.at = n.hours;
    n.homes.push_back(h);
  }
}

// ------------------------------------------------------------------ hurt: inni operatorzy na naszym światłowodzie

int Game::hurtRef(float y) {
  const auto v = ftthSpeeds(y);
  return v.empty() ? 25 : int(std::lround(float(ftthRef(v.front(), y)) * 0.52f));
}
int Game::hurtLimit(int op, float y) {
  static const float K[4] = {1.12f, 1.0f, 0.93f, 1.06f};
  return int(std::floor(float(hurtRef(y)) * K[op & 3]));
}
int Game::hurtMin(int op) {
  static const int K[4] = {250, 80, 30, 120};
  return K[op & 3];
}
float Game::hurtShare(int op, float y) const {
  if (hurt_[op].state != 2) return 0;
  static const float K[4] = {0.10f, 0.09f, 0.075f, 0.06f};
  const float ref = float(hurtRef(y));   // tańszy hurt = niższa cena dla ich klientów = więcej linii
  return K[op & 3] * std::clamp(0.50f + (y - 2006.f) * 0.055f, 0.5f, 1.f) * std::clamp(1.f + 1.3f * (ref - float(hurt_[op].rate)) / ref, 0.5f, 1.6f);
}
int Game::hurtSubs(int op) const {
  int s = 0;
  for (auto& n : ftth_)
    for (auto& h : n.homes)
      for (int o = 0; o < 4; o++) s += op < 0 || op == o ? h.ws[o] : 0;
  return s;
}
float Game::hurtMonth() const {
  float v = 0;
  for (auto& n : ftth_) {
    if (!ftthUp(n)) continue;   // nie działa – operatorzy nie płacą
    for (auto& h : n.homes)
      for (int o = 0; o < 4; o++) v += float(h.ws[o] * hurt_[o].rate);
  }
  return v;
}

bool Game::offerHurt(int op, std::string* why) {
  auto no = [&](const std::string& t) {
    if (why) *why = t;
    return false;
  };
  const GameDate d = gameDate(clock_.minutes);
  const float y = float(d.year) + float(d.yday) / 365.f;
  if (noRivals_ || op < 0 || op > 3 || y < rivalOps()[size_t(op)].from) return no("Tego operatora jeszcze nie ma na rynku");
  int units = 0;
  for (auto& n : ftth_) units += ftthCount(n, 2);
  if (!units) return no("Najpierw zbuduj sieć światłowodową do domów (Kadry)");
  Hurt& h = hurt_[op];
  if (h.at > 0 && h.state != 3) return no("Operator jeszcze nie odpowiedział");
  if (h.state != 2) h.state = 1;
  h.ask = hurtPrice_;
  h.at = clock_.minutes + (3.0 + op) * 1440.0;
  h.asked = true;
  return true;
}

void Game::signHurt(int op) {   // umowa na 2 lata po stawce „ask”
  Hurt& h = hurt_[op];
  const std::string who = rivalOps()[size_t(op)].name;
  const bool fresh = h.state != 2;
  h.state = 2, h.rate = h.ask, h.ask = 0, h.at = 0, h.ending = false;
  h.until = clock_.minutes + 730 * 1440.0;
  mail(who + " – dział hurtu", fresh ? "Umowa hurtowa podpisana" : "Nowa stawka hurtowa",
       "Stawka: " + zlI(h.rate) + " miesięcznie za każdą linię, umowa na 2 lata. Sprzedajemy internet pod własną marką, a przyłącza robią Twoi monterzy (150 zł za uruchomienie linii). "
       "Nasz ruch odbieramy na styku w Twojej bazie, więc nie obciąża łącza głównego – idzie tylko przez światłowód stacji, z której wychodzi sieć.");
  toast(who + ": umowa hurtowa, " + zlI(h.rate) + " za linię");
  if (fresh) addNews(who + " wchodzi na światłowód konkurencji", who + " będzie sprzedawać internet domowy na sieci, którą zbudował " +
                     (opName_ == "Twój operator" ? std::string("lokalny operator") : opName_) + ". Mieszkańcy zyskają wybór bez stawiania nowych słupów.");
}

void Game::hurtHours(float hours, float y) {
  if (noRivals_) return;
  int units = 0;
  for (auto& n : ftth_) units += ftthCount(n, 2);
  std::uniform_real_distribution<float> U(0.f, 1.f);
  for (int o = 0; o < 4; o++) {
    Hurt& h = hurt_[o];
    const std::string who = rivalOps()[size_t(o)].name, from = who + " – dział hurtu";
    const int lim = hurtLimit(o, y);
    if (y < rivalOps()[size_t(o)].from) continue;
    if (h.state == 2 && clock_.minutes >= h.until) {
      if (!h.ending && h.rate <= lim) {
        h.until += 730 * 1440.0;
        mail(from, "Umowa hurtowa przedłużona", "Przedłużamy umowę o kolejne 2 lata na tych samych warunkach: " + zlI(h.rate) + " za linię.");
      } else {
        const int lines = hurtSubs(o);
        const bool end = h.ending;
        const int was = h.rate;
        h = {}, h.asked = true;
        for (auto& n : ftth_) {
          n.wacc[o] = 0;
          for (auto& m : n.homes) m.ws[o] = m.ww[o] = 0;
        }
        ftthRev_++;
        mail(from, "Koniec umowy hurtowej", std::string(end ? "Zgodnie z wypowiedzeniem umowa wygasła." : "Nie przedłużamy umowy: płacimy " + zlI(was) + " za linię, a na rynku to za drogo. Możemy wrócić przy stawce do " + zlI(lim) + ".") +
             " Odłączone linie: " + std::to_string(lines) + ".");
      }
      continue;
    }
    if (h.at > 0 && clock_.minutes >= h.at) {
      h.at = 0;
      if (h.state == 3) { h.state = 0, h.ask = 0; continue; }   // ich propozycja wygasła
      if (h.state == 1 && units < hurtMin(o)) {
        h.state = 0, h.ask = 0;
        mail(from, "Hurt: Twoja sieć jest za mała", "Wejdziemy dopiero przy " + std::to_string(hurtMin(o)) + " lokalach w zasięgu gotowych muf, a teraz jest ich " + std::to_string(units) + ". Odezwij się po rozbudowie.");
      } else if (h.ask <= lim) signHurt(o);
      else if (h.state == 2) {
        mail(from, "Nie zgadzamy się na podwyżkę", "Zostajemy przy obecnej stawce " + zlI(h.rate) + " za linię. Najwięcej możemy zapłacić " + zlI(lim) + ".");
        h.ask = 0;
      } else {
        mail(from, "Hurt: za drogo", "Stawka " + zlI(h.ask) + " za linię jest dla nas za wysoka. Możemy podpisać umowę po " + zlI(lim) + " – propozycja jest ważna 30 dni (program Oferta → Hurt).");
        h.state = 3, h.ask = lim, h.at = clock_.minutes + 30 * 1440.0;
      }
      continue;
    }
    if (h.state == 0 && !h.asked && units >= hurtMin(o) && U(rng()) < hours / 240.f) {   // sami się zgłaszają, gdy sieć urośnie
      h.asked = true, h.state = 3, h.ask = std::max(1, int(std::lround(float(lim) * 0.92f))), h.at = clock_.minutes + 30 * 1440.0;
      mail(from, "Zapytanie o dostęp hurtowy do światłowodu", "Chcemy sprzedawać internet na Twojej sieci do domów. Proponujemy " + zlI(h.ask) +
           " miesięcznie za każdą linię, umowa na 2 lata. Odpowiedz w programie Oferta → Hurt; propozycja jest ważna 30 dni.");
      toast("Poczta: " + who + " pyta o hurt na światłowodzie");
    }
  }
}

void Game::ftthHours(float hours, float year) {
  if (ftth_.empty()) return;
  const float ct = coreTraffic(true), cc = corePlan(corePlan_)->mbps;
  float share[3];
  const float want = ftthShares(year, share) * (ct > cc ? std::max(0.25f, cc / ct) : 1.f);   // zapchane łącze główne: internet zwalnia, ludzie rezygnują
  const auto jams = linkJams();
  hurtHours(hours, year);
  float rivals = 0;
  for (int o = 0; o < 4; o++) rivals += hurtShare(o, year);
  std::uniform_real_distribution<float> U(0.f, 1.f);
  for (size_t k = 0; k < ftth_.size(); k++) {
    FtthNet& n = ftth_[k];
    if (n.done >= n.hours) ftthNewHomes(n);
    float q = ftthUp(n) ? 1.f : 0.f;
    if (auto it = jams.find(n.from); it != jams.end() && it->second.busy > 1.f) q /= it->second.busy;
    const float w = want * q * (1.f - 0.45f * rivals);   // część klientów woli znanego operatora z naszego kabla
    const int units = ftthCount(n, 2), have = ftthCount(n, 0) + ftthCount(n, 4);
    for (int o = 0; o < 4; o++) {   // linie sprzedane przez innych operatorów
      int mine = 0;
      for (auto& h : n.homes) mine += h.ws[o] + h.ww[o];
      const float t = hurtShare(o, year) * q * float(units), dw = t - float(mine);
      if (t <= 0 && !mine) { n.wacc[o] = 0; continue; }
      n.wacc[o] = std::clamp(n.wacc[o] + dw * (1.f - std::exp(-hours / 24.f / (dw > 0 ? 60.f : 80.f))), -float(mine), float(units));
      int guard = 0;
      while (std::abs(n.wacc[o]) >= 1.f && guard++ < 4000) {
        const bool add = n.wacc[o] > 0;
        std::vector<size_t> c;
        for (size_t i = 0; i < n.homes.size(); i++) {
          const FtthHome& h = n.homes[i];
          if (add ? n.done >= h.at && h.subs + h.wait + h.others() < h.units : h.ws[o] > 0) c.push_back(i);
        }
        if (c.empty()) { n.wacc[o] = 0; break; }
        FtthHome& h = n.homes[c[size_t(U(rng()) * float(c.size())) % c.size()]];
        if (add) {
          if (!h.waiting()) h.asked = clock_.minutes;
          h.ww[o]++, n.wacc[o] -= 1.f;
        } else h.ws[o]--, n.wacc[o] += 1.f;
      }
    }
    const float diff = w * float(units) - float(have);
    n.acc += diff * (1.f - std::exp(-hours / 24.f / (diff > 0 ? 55.f / (1.f + awareness_) : 80.f)));
    n.acc = std::clamp(n.acc, -float(have), float(units - have) + 0.5f);
    int guard = 0;
    while (std::abs(n.acc) >= 1.f && guard++ < 4000) {   // kolejna umowa albo rezygnacja w losowym domu
      const bool add = n.acc > 0;
      std::vector<size_t> c;
      for (size_t i = 0; i < n.homes.size(); i++) {
        const FtthHome& h = n.homes[i];
        if (add ? n.done >= h.at && h.subs + h.wait + h.others() < h.units : h.subs > 0) c.push_back(i);
      }
      if (c.empty()) { n.acc = 0; break; }
      FtthHome& h = n.homes[c[size_t(U(rng()) * float(c.size())) % c.size()]];
      if (add) {
        if (!h.waiting()) h.asked = clock_.minutes;
        h.wait++, n.acc -= 1.f;
      } else h.subs--, n.acc += 1.f;
    }
    // przyłącza: wolni monterzy jadą sami, gdy uzbiera się kilka zamówień albo ktoś czeka od trzech dni
    int waiting = 0;
    double oldest = clock_.minutes;
    for (auto& h : n.homes) {
      if (!h.waiting()) continue;
      if (clock_.minutes - h.asked > 45 * 1440.0) {   // nikt nie przyjechał
        bool now = false;
        for (auto& j : jobs_)
          if (j.site == "ftth:" + n.id)
            for (auto& s : j.steps) now |= s.kind == 8 && &n.homes[size_t(std::clamp(s.sector, 0, int(n.homes.size()) - 1))] == &h;
        if (now) continue;
        ftthLost_ += h.waiting();
        h.wait = h.ww[0] = h.ww[1] = h.ww[2] = h.ww[3] = 0;
        if (ftthLost_ >= 5) {
          mail("Biuro obsługi klienta", "Klienci nie doczekali się przyłącza", std::to_string(ftthLost_) + " osób odwołało zamówienie internetu światłowodowego (" + n.town +
               "), bo przez 45 dni nikt nie przyjechał. Zatrudnij więcej monterów (Kadry) albo wyślij ich na przyłącza w programie Oferta.");
          ftthLost_ = 0;
        }
        continue;
      }
      waiting += h.waiting();
      oldest = std::min(oldest, h.asked);
    }
    if (ftthAuto_ && (waiting >= 4 || (waiting && clock_.minutes - oldest > 3 * 1440.0))) orderDrops(k, nullptr);
  }
}

// test: FTTH_TEST=<miejscowość nr>:<budynków>[:<postęp 0–1, 2 = gotowe, −k,x = spawanie k-tej mufy>[:<przyłączone 0–1>]]; FTTH_CAM=<odległość>,<kąt>,<wysokość>[,<dom nr>] – kamera przy
// ekipie (albo przy domu); FTTH_DROPS=1 – zlecenie przyłączy w toku; FTTH_SAVE – zapis po teście; FTTH_PC=13|12|6 – program na komputerze
void Game::ftthTest() {
  static const char* ft = std::getenv("FTTH_TEST");
  static const char* fc = std::getenv("FTTH_CAM");
  if ((!ft && !fc) || state_ != State::Playing) return;
  static int town = 0, lim = 60;
  static float prog = 2.f, conn = 0.f;
  if (frameNo_ == 5 && ft) {
    ftthBox_ = std::getenv("FTTH_BOX") != nullptr;
    std::sscanf(ft, "%d:%d:%f:%f", &town, &lim, &prog, &conn);
    refreshCandidates();
    jobs_.clear();
    while (staff_.size() < 3 && !candidates_.empty()) hireWorker(0, nullptr);
    money_ = std::max(money_, 5e6);
    for (size_t i = 0; i < map_.towns.size(); i++) {
      const double t0 = core::now();
      const FtthPlan P = planFtth(int(i), 100000);
      float far = 0;
      for (auto& h : P.net.homes) far = std::max(far, glm::length(xz(h.p) - xz(P.net.br[size_t(h.br)].path[size_t(h.pt)].p)));
      LOG("ftth plan %zu %s: ok %d %s, z %s, odnóg %zu, budynków %zu (poza %d), lokali %d, muf %d, słupy %.0f m (nowe %d, stare %d), ziemia %.0f m, dojście %.0f m, najdłuższe przyłącze %.0f m, %.0f h, %d zł, %.0f zł/mies., %.1f ms",
          i, map_.towns[i].name.c_str(), int(P.ok), P.why.c_str(), P.net.from.c_str(), P.net.br.size(), P.net.homes.size(), P.left, P.units, P.net.muffs, P.air, P.newPoles, P.oldPoles, P.ground, P.trunk, far,
          P.net.hours, P.cost, P.net.fee, (core::now() - t0) * 1000.0);
    }
    std::string why;
    const double m0 = money_;
    const bool ok = orderFtth(town, lim, &why);
    LOG("ftth zlecenie: %s %s, koszt %.0f, sieci %zu", ok ? "przyjęte" : "ODRZUCONE", why.c_str(), m0 - money_, ftth_.size());
    if (ok) {
      jobs_.back().arrive = clock_.minutes;
      jobs_.back().work = prog >= 2 ? 1e5f : jobs_.back().steps[0].hours * prog;
      if (prog < 0) {   // −k,x: spawanie k-tej mufy, x części roboty
        float sum = 0;
        int left = int(-prog);
        for (auto& f : ftth_.back().br)
          for (size_t i = 0; i + 1 < f.path.size() && left > 0; i++) {
            sum += segHours(f.path[i], f.path[i + 1]);
            if (layPart(f.path[i], f.path[i + 1]) < 1.f && --left == 0) jobs_.back().work = sum - SPLICE_H * (1.f - (-prog - std::floor(-prog)));
          }
      }
      if (prog >= 2) jobs_.back().steps[0].hours = 0;
      FtthNet& n = ftth_.back();
      for (size_t i = 0; i < n.homes.size() && prog >= 2; i++)
        if (float((i * 37) % 100) < conn * 100.f) n.homes[i].drop = true, n.homes[i].subs = std::max(1, n.homes[i].units / 3);
    }
  }
  if (frameNo_ == 12 && ft && std::getenv("FTTH_DROPS")) {
    FtthNet& n = ftth_.back();
    for (size_t i = 0; i < n.homes.size() && i < 60; i += 9) n.homes[i].drop = false, n.homes[i].subs = 0, n.homes[i].wait = 1, n.homes[i].asked = clock_.minutes;
    std::string why;
    const bool ok = orderDrops(ftth_.size() - 1, &why);
    LOG("ftth przyłącza: %d %s, kroków %zu", int(ok), why.c_str(), ok ? jobs_.back().steps.size() : 0);
    if (ok) jobs_.back().arrive = clock_.minutes, jobs_.back().work = jobs_.back().steps[0].hours * float(std::atof(std::getenv("FTTH_DROPS")));
  }
  if (const char* hu = std::getenv("FTTH_HURT"); hu && frameNo_ == 14) {   // stawka: oferta do wszystkich, odpowiedź od razu; ujemna: od razu z klientami
    hurtPrice_ = std::abs(std::atoi(hu));
    for (int o = 0; o < 4; o++) {
      std::string why;
      const bool ok = offerHurt(o, &why);
      LOG("hurt oferta %d: %d %s", o, int(ok), why.c_str());
      if (ok) hurt_[o].at = clock_.minutes;
    }
    hurtHours(0, float(gameDate(clock_.minutes).year) + 0.7f);
    if (std::atoi(hu) < 0)
      for (size_t i = 0; i < ftth_.back().homes.size(); i++) {
        FtthHome& h = ftth_.back().homes[i];
        if (hurt_[i % 4].state == 2 && h.subs + h.others() < h.units) h.ws[i % 4]++, h.drop = true;
      }
    ftthRev_++;
  }
  if (const char* pc = std::getenv("FTTH_PC"); pc && frameNo_ >= 30) {
    if (mode_ != Mode::Walk) setMode(Mode::Walk);
    walk_.pos = map_.base.garage + vec3(0, 0.2f, 0);
    panel_ = Interact::Computer;
    static bool once = false;
    if (!once) pcApp_ = std::atoi(pc), kadryMode_ = 3, ftthTown_ = town, ofertaTab_ = std::getenv("FTTH_TAB") != nullptr;
    once = true;
  }
  if (frameNo_ == 40 && std::getenv("FTTH_SAVE")) saveGame(true);
  if (frameNo_ % 60 == 40 || frameNo_ == 30)
    for (auto& n : ftth_) {
      const GameDate d = gameDate(clock_.minutes);
      LOG("ftth %s %02d.%02d.%d %02d:%02d: budowa %.1f / %.1f h, lokale %d, klienci %d, czekają %d, ruch w szczycie %.1f Mbit/s (łącze główne %.1f), przychód %.0f zł/mies., hurt %d linii %.0f zł/mies. (umowy %d%d%d%d), zleceń %zu, saldo %.0f, siatka %.2f MB, modeli %zu",
          n.town.c_str(), d.day, d.month, d.year, d.hour, d.minute, n.done, n.hours, ftthCount(n, 2), ftthCount(n, 0), ftthCount(n, 1), ftthMbps(n, true), coreTraffic(true),
          float(ftthSubs()) * ftthArpu(float(d.year) + float(d.yday) / 365.f), hurtSubs(), hurtMonth(), hurt_[0].state, hurt_[1].state, hurt_[2].state, hurt_[3].state, jobs_.size(), money_, double(fibMesh_.size()) * 4 / 1e6, fibProps_.size());
    }
  if (!fc || ftth_.empty()) return;
  const FtthNet& n = ftth_.back();
  float d = 12, az = 40, hc = 4;
  int hm = -1;
  std::sscanf(fc, "%f,%f,%f,%d", &d, &az, &hc, &hm);
  vec3 q = n.br[0].path.back().p;
  vec2 e(0, 1);
  if (hm >= 1000) {   // 1000 + k: k-ty dom, przy którego słupie nie ma mufy
    int left = hm - 1000;
    for (size_t i = 0; i < n.homes.size(); i++)
      if (const auto& P = n.br[size_t(n.homes[i].br)].path; !P[size_t(n.homes[i].pt)].m && n.homes[i].drop && left-- == 0) hm = int(i);
  }
  const FtthNet* jn;
  const Fiber* f;
  float h, t;
  size_t i;
  const FtthHome* jh = nullptr;
  bool found = false;
  for (auto& j : jobs_)
    if (!found && hm < 0) {
      if ((jh = jobHome(j, jn))) q = glm::mix(jh->p, jn->br[size_t(jh->br)].path[size_t(jh->pt)].p, 0.5f), q.y = map_.heightAt(q.x, q.z), e = xz(jh->out), found = true;
      else if (jobFiber(j, f, h) && fiberHead(*f, h, i, t)) q = segKind(f->path[i], f->path[i + 1]) == 1 ? f->path[i + 1].p : glm::mix(f->path[i].p, f->path[i + 1].p, t), e = xz(f->path[i + 1].p) - xz(f->path[i].p), found = true;
    }
  if (!found) {
    const FtthHome& o = n.homes[size_t(std::max(hm, 0)) % n.homes.size()];
    q = glm::mix(o.p, n.br[size_t(o.br)].path[size_t(o.pt)].p, 0.5f), q.y = map_.heightAt(q.x, q.z), e = xz(o.out);
  }
  float aim = std::min(hc * 0.7f, 4.5f);
  if (hm <= -2) {   // −2, −3…: przód kolejnej mufy albo skrzynki
    int left = -hm - 2;
    for (auto& f : n.br)
      for (size_t i = 1; i < f.path.size() && left >= 0; i++)
        if (f.path[i].m && f.done > 1e8f && left-- == 0) {
          q = f.path[i].p;
          const vec2 u = xz(f.path[std::min(i + 1, f.path.size() - 1)].p) - xz(f.path[i - 1].p);
          e = vec2(-u.y, u.x), aim = 5.5f;
        }
  }
  const float a = std::atan2(e.x, e.y) + glm::radians(az);
  cam_.position = q + vec3(std::sin(a) * d, hc, std::cos(a) * d);
  cam_.position.y = std::max(cam_.position.y, map_.heightAt(cam_.position.x, cam_.position.z) + 1.f);
  const vec3 v = glm::normalize(q + vec3(0, aim, 0) - cam_.position);
  cam_.yaw = std::atan2(-v.x, -v.z);
  cam_.pitch = std::asin(v.y);
}
