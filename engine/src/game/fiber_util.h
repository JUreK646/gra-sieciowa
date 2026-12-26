// Wspólne części światłowodów (fiber.cpp – do stacji, ftth.cpp – do domów): graf dróg, trasa na słupach, siatka kabli.
#pragma once
#include "game/game.h"
#include <algorithm>
#include <cmath>
#include <queue>

namespace fib {
inline constexpr float H_NEW = 6.9f, H_POWER = 6.75f;   // wysokość zawieszenia: własny słup, słup energetyczny (pod przewodami)
inline constexpr float TRENCH = 12.f;                   // długość otwartego wykopu za koparką
inline constexpr float SPLICE_H = 0.9f;                // spawanie jednej mufy (godziny pracy)
inline constexpr double SOIL_DAYS = 400;                // po tylu dniach nad wykopem znowu rośnie trawa

inline vec2 xz(vec3 p) { return vec2(p.x, p.z); }
inline bool pole(int k) { return k == 1 || k == 2; }
/** 0 ziemia, 1 na słupach, 2 rura na wierzchu */
template <class P> int segKind(const P& a, const P& b) { return pole(a.k) && pole(b.k) ? 1 : a.k == 3 && b.k == 3 ? 2 : 0; }
template <class P> float segHours(const P& a, const P& b) {
  const int k = segKind(a, b);
  const float L = k == 2 ? glm::length(b.p - a.p) : glm::length(xz(b.p) - xz(a.p));
  return L / (k == 1 ? 130.f : k == 2 ? 35.f : 42.f) + (b.k == 1 ? 0.55f : b.k == 2 ? 0.2f : 0.f) + (k == 1 && b.m ? SPLICE_H : 0.f);
}
/** jaka część czasu odcinka to wieszanie kabla (reszta: spawanie włókien w mufie na słupie b) */
template <class P> float layPart(const P& a, const P& b) { return segKind(a, b) == 1 && b.m ? 1.f - SPLICE_H / segHours(a, b) : 1.f; }
inline std::string kmS(float m) {
  char b[32];
  if (m < 1000) std::snprintf(b, sizeof(b), "%.0f m", m);
  else std::snprintf(b, sizeof(b), "%.2f km", m / 1000.f);
  for (char* c = b; *c; c++) if (*c == '.') *c = ',';
  return b;
}

// sieć dróg jako graf (punkty dróg + połączenia na skrzyżowaniach), domy i słupy przy drogach – liczone raz na mapę
struct RoadGraph {
  std::string key;
  struct Pole { float s; vec3 p; float side; };
  struct Way { int first = 0; std::vector<float> s; std::vector<Pole> poles; float side = 1; };
  std::vector<Way> ways;
  std::vector<std::vector<std::pair<int, float>>> adj;
  std::vector<std::pair<int, int>> node;
  std::vector<vec3> houses;   // x, z, promień
  struct Bld { std::string proto; vec3 p; float rot, scale; };
  std::vector<Bld> blds;      // budynki, do których można doprowadzić światłowód
  std::vector<vec2> trees;
};

inline const RoadGraph& graphOf(const MapData& m, const std::string& id) {
  static RoadGraph G;
  const std::string key = id + ":" + std::to_string(m.roads.size());
  if (G.key == key) return G;
  G = RoadGraph{};
  G.key = key;
  std::unordered_map<long, std::vector<int>> grid;
  auto cell = [](float x, float z) { return long(std::floor(x / 16.f)) * 100003L + long(std::floor(z / 16.f)); };
  for (size_t r = 0; r < m.roads.size(); r++) {
    const auto& P = m.roads[r].points;
    RoadGraph::Way w;
    w.first = int(G.node.size());
    float s = 0;
    for (size_t i = 0; i < P.size(); i++) {
      if (i) s += glm::length(xz(P[i]) - xz(P[i - 1]));
      w.s.push_back(s);
      const int n = int(G.node.size());
      G.node.push_back({int(r), int(i)});
      G.adj.emplace_back();
      if (i) {
        const float d = s - w.s[i - 1];
        G.adj[size_t(n)].push_back({n - 1, d});
        G.adj[size_t(n - 1)].push_back({n, d});
      }
      for (int a = -1; a <= 1; a++)
        for (int b = -1; b <= 1; b++)
          if (auto it = grid.find(cell(P[i].x + 16.f * a, P[i].z + 16.f * b)); it != grid.end())
            for (int o : it->second) {
              const auto [r2, i2] = G.node[size_t(o)];
              if (r2 == int(r)) continue;
              const float d = glm::length(xz(P[i]) - xz(m.roads[size_t(r2)].points[size_t(i2)]));
              if (d > 14.f) continue;
              G.adj[size_t(n)].push_back({o, d + 2.f});
              G.adj[size_t(o)].push_back({n, d + 2.f});
            }
    }
    for (size_t i = 0; i < P.size(); i++) grid[cell(P[i].x, P[i].z)].push_back(w.first + int(i));
    G.ways.push_back(w);
  }
  for (auto& g : m.groups) {
    const std::string& p = g.proto;
    const float hr = p == "block" ? 15.f : p == "church" ? 13.f : p == "barn" ? 9.f : p == "townhouse" || p == "shop" ? 8.f : p.rfind("house", 0) == 0 ? 6.5f : 0.f;
    const bool tree = p.rfind("tree", 0) == 0, pw = p == "power_pole";
    if (hr <= 0 && !tree && !pw) continue;
    for (int k = 0; k < g.count; k++) {
      const float* d = &m.instances[size_t(g.offset + k) * size_t(m.instStride)];
      if (tree) G.trees.push_back({d[0], d[2]});
      else if (hr > 0) {
        G.houses.push_back({d[0], d[2], hr});
        if (p != "church" && p != "barn") G.blds.push_back({p, vec3(d[0], d[1], d[2]), d[3], d[4]});
      }
      else {   // słup energetyczny: przy której drodze stoi i w którym jej miejscu
        float best = 7.5f;
        int br = -1;
        RoadGraph::Pole q;
        for (size_t r = 0; r < m.roads.size(); r++) {
          if (m.roads[r].cls == "ulica") continue;
          const auto& P = m.roads[r].points;
          for (size_t i = 0; i + 1 < P.size(); i++) {
            const vec2 a = xz(P[i]), e = xz(P[i + 1]) - a, v = vec2(d[0], d[2]) - a;
            if (std::abs(v.x) > 40.f || std::abs(v.y) > 40.f) continue;
            const float L2 = std::max(glm::dot(e, e), 1e-4f), t = std::clamp(glm::dot(v, e) / L2, 0.f, 1.f), off = glm::length(v - e * t);
            if (off < best) best = off, br = int(r), q = {G.ways[r].s[i] + std::sqrt(L2) * t, vec3(d[0], d[1] + 0.3f, d[2]), e.x * v.y - e.y * v.x > 0 ? 1.f : -1.f};
          }
        }
        if (br >= 0) G.ways[size_t(br)].poles.push_back(q);
      }
    }
  }
  for (auto& w : G.ways) {
    float sum = 0;
    for (auto& p : w.poles) sum += p.side;
    w.side = sum < 0 ? -1.f : 1.f;
    std::sort(w.poles.begin(), w.poles.end(), [](auto& a, auto& b) { return a.s < b.s; });
  }
  return G;
}

inline int housesHit(const RoadGraph& G, vec2 a, vec2 b) {
  int n = 0;
  for (auto& h : G.houses) n += segDist(vec2(h.x, h.y), a, b) < h.z;
  return n;
}
inline bool onRoad(const MapData& m, vec2 q, float margin, int skip = -1) {
  for (size_t r = 0; r < m.roads.size(); r++) {
    if (int(r) == skip) continue;
    const auto& P = m.roads[r].points;
    for (size_t i = 0; i + 1 < P.size(); i++)
      if (std::abs(P[i].x - q.x) < 40.f && std::abs(P[i].z - q.y) < 40.f && segDist(q, xz(P[i]), xz(P[i + 1])) < m.roads[r].halfWidth + margin) return true;
  }
  return false;
}
struct Tri {   // siatka w formacie kabli: pozycja, normalna, kolor
  std::vector<float>& v;
  void tri(vec3 a, vec3 b, vec3 c, vec3 na, vec3 nb, vec3 nc, vec3 col) {
    const vec3 p[3] = {a, b, c}, n[3] = {na, nb, nc};
    for (int k = 0; k < 3; k++) v.insert(v.end(), {p[k].x, p[k].y, p[k].z, n[k].x, n[k].y, n[k].z, col.x, col.y, col.z});
  }
  void tube(const std::vector<vec3>& P, float r, vec3 col, int sides) {
    if (P.size() < 2) return;
    std::vector<vec3> R(P.size() * size_t(sides)), N(R.size());
    vec3 n1(0);
    for (size_t i = 0; i < P.size(); i++) {
      const vec3 t = glm::normalize(P[std::min(i + 1, P.size() - 1)] - P[i ? i - 1 : 0] + vec3(1e-6f, 0, 0));
      if (i == 0 || glm::length(n1 - t * glm::dot(n1, t)) < 0.05f) n1 = glm::cross(t, std::abs(t.y) < 0.9f ? vec3(0, 1, 0) : vec3(1, 0, 0));
      n1 = glm::normalize(n1 - t * glm::dot(n1, t));
      const vec3 n2 = glm::cross(t, n1);
      for (int k = 0; k < sides; k++) {
        const float a = 6.2831853f * float(k) / float(sides);
        const vec3 n = n1 * std::cos(a) + n2 * std::sin(a);
        N[i * size_t(sides) + size_t(k)] = n;
        R[i * size_t(sides) + size_t(k)] = P[i] + n * r;
      }
    }
    for (size_t i = 0; i + 1 < P.size(); i++)
      for (int k = 0; k < sides; k++) {
        const size_t a = i * size_t(sides) + size_t(k), b = i * size_t(sides) + size_t((k + 1) % sides), c = a + size_t(sides), d = b + size_t(sides);
        tri(R[a], R[c], R[d], N[a], N[c], N[d], col);
        tri(R[a], R[d], R[b], N[a], N[d], N[b], col);
      }
  }
};

/** wiszące przyłącze: zwis rośnie z długością */
inline std::vector<vec3> dropLine(vec3 a, vec3 b, float slack) {
  std::vector<vec3> c;
  const float sag = 0.018f * glm::length(b - a) * slack;
  for (int m = 0; m <= 8; m++) {
    const float t = float(m) / 8.f;
    c.push_back(glm::mix(a, b, t) - vec3(0, 4.f * sag * t * (1 - t), 0));
  }
  return c;
}

// ------------------------------------------------------------------ trasa wzdłuż drogi
struct FibEnd { vec2 g{0}, c{0}; float r = 3; std::vector<FibPt> in; };   // g: wyjście w ziemi, in: od wyjścia do szafy

/** wejścia na drogi w pobliżu punktu (koszt, węzeł), z omijaniem domów */
inline std::vector<std::pair<float, int>> roadEntries(const MapData& m, const RoadGraph& G, vec2 g) {
  std::vector<std::pair<float, int>> d;
  for (size_t n = 0; n < G.node.size(); n++) {
    const vec3& p = m.roads[size_t(G.node[n].first)].points[size_t(G.node[n].second)];
    d.push_back({glm::length(xz(p) - g), int(n)});
  }
  const size_t keep = std::min<size_t>(d.size(), 90);
  std::partial_sort(d.begin(), d.begin() + long(keep), d.end());
  d.resize(keep);
  for (auto& [c, n] : d) c = c * 1.5f + 250.f * float(housesHit(G, g, xz(m.roads[size_t(G.node[size_t(n)].first)].points[size_t(G.node[size_t(n)].second)])));
  return d;
}

inline void addPole(std::vector<FibPt>& mid, FibPt p, const std::vector<vec3>& own) {
  if (p.k == 1)
    for (auto& o : own)
      if (glm::length(xz(o) - xz(p.p)) < 14.f) { p.p = o; break; }
  if (!mid.empty() && pole(mid.back().k) && glm::length(xz(mid.back().p) - xz(p.p)) < 14.f) {
    if (p.k == 1) return;
    if (mid.back().k == 1) mid.pop_back();   // istniejący słup zamiast stawianego obok
  }
  mid.push_back(p);
}

/** punkt osi drogi na długości s i normalna w stronę słupów */
inline vec2 roadAt(const Road& rd, const RoadGraph::Way& W, float s, vec2& n, float& y) {
  s = std::clamp(s, 0.f, W.s.back());
  size_t i = size_t(std::upper_bound(W.s.begin(), W.s.end(), s) - W.s.begin());
  i = std::clamp<size_t>(i, 1, W.s.size() - 1);
  const float t = (s - W.s[i - 1]) / std::max(W.s[i] - W.s[i - 1], 1e-3f);
  const vec3 p = glm::mix(rd.points[i - 1], rd.points[i], t);
  const vec2 d = glm::normalize(xz(rd.points[i]) - xz(rd.points[i - 1]) + vec2(1e-6f, 0));
  n = vec2(-d.y, d.x) * W.side;
  y = p.y;
  return xz(p);
}

/** słupy wzdłuż drogi r między jej punktami i0 i i1: istniejące energetyczne, a w lukach własne co ok. 47 m */
inline void poleRun(const MapData& map_, const RoadGraph& G, int r, int i0, int i1, const std::vector<vec3>& own, std::vector<FibPt>& mid) {
  const Road& rd = map_.roads[size_t(r)];
  const auto& W = G.ways[size_t(r)];
  const int dir = i1 < i0 ? -1 : 1;
  const float s0 = W.s[size_t(i0)], len = std::abs(W.s[size_t(i1)] - s0);
  std::vector<std::pair<float, vec3>> ex;
  for (auto& p : W.poles) {
    const float u = (p.s - s0) * float(dir);
    if (p.side == W.side && u > -4.f && u < len + 4.f) ex.push_back({u, p.p});
  }
  std::sort(ex.begin(), ex.end(), [](auto& x, auto& y) { return x.first < y.first; });
  auto fresh = [&](float u) {   // nowy słup: nie na moście, nie na innej drodze i nie pod domem
    for (float du : {0.f, 5.f, -5.f, 10.f, -10.f, 15.f, -15.f}) {
      const float s = s0 + (u + du) * float(dir);
      if (s < 0 || s > W.s.back()) continue;
      vec2 n;
      float y;
      const vec2 c = roadAt(rd, W, s, n, y), p = c + n * (rd.halfWidth + 1.7f);
      const float g = map_.heightAt(p.x, p.y);
      if (y - map_.heightAt(c.x, c.y) > 0.6f || y - g > 2.5f) return;
      bool wet = false;
      for (float lv : map_.waterLevels) wet |= g < lv + 0.3f;
      if (wet) return;
      if (onRoad(map_, p, 0.7f, r)) continue;
      bool house = false;
      for (auto& h : G.houses) house |= glm::length(vec2(h.x, h.y) - p) < h.z * 0.8f;
      if (house) continue;
      addPole(mid, {vec3(p.x, g, p.y), 1}, own);
      return;
    }
  };
  float u = 0;
  auto gap = [&](float to_, bool open) {   // własne słupy w luce (u, to_); open: luka bez słupa na początku
    if (open && to_ - u > 26.f) fresh(u + 2.f), u += 2.f;
    const float g = to_ - u;
    const int n = g > 60.f ? int(std::ceil(g / 47.f)) - 1 : 0;
    for (int k = 1; k <= n; k++) fresh(u + g * float(k) / float(n + 1));
  };
  bool first = true;
  for (auto& [eu, p] : ex) {
    gap(eu, first);
    addPole(mid, {p, 2}, own);
    u = eu, first = false;
  }
  gap(len, first);
  if (len - u > 26.f || first) fresh(len - 2.f);
}
}  // namespace fib
