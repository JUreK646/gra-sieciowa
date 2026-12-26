// Mapy do wyboru i drogi, które powstają z biegiem lat: nowe ulice, obwodnice i połączenia między miejscowościami.
// Każda przyszła droga jest w mapie od początku (z rokiem otwarcia); gra najpierw pokazuje plac budowy, potem asfalt.

#include "core/core.h"
#include "game/game.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <json.hpp>

namespace fs = std::filesystem;
using json = nlohmann::json;

// ------------------------------------------------------------------ wybór mapy

const std::vector<Game::MapInfo>& Game::mapList() {
  if (!mapList_.empty()) return mapList_;
  std::error_code ec;
  for (auto& e : fs::directory_iterator(core::asset("maps"), ec)) {
    std::string txt;
    if (!e.is_directory(ec) || !core::readFile(e.path().string() + "/info.json", txt)) continue;
    json j = json::parse(txt, nullptr, false);
    if (j.is_discarded()) continue;
    MapInfo m;
    m.id = e.path().filename().string();
    m.title = j.value("title", m.id);
    m.desc = j.value("desc", std::string());
    m.no = j.value("no", 1);
    m.size = j.value("size", 4096.f);
    m.towns = j.value("towns", 0);
    m.population = j.value("population", 0);
    m.future = j.value("future", 0);
    mapList_.push_back(m);
  }
  std::sort(mapList_.begin(), mapList_.end(), [](const MapInfo& a, const MapInfo& b) { return a.no < b.no; });
  return mapList_;
}

std::string Game::mapTitle(const std::string& id) {
  for (auto& m : mapList())
    if (m.id == id) return m.title;
  return id;
}

std::string Game::saveMap(const std::string& file) {
  std::string txt;
  if (!core::readFile(saveDir() + "/" + file, txt)) return "map01";
  json j = json::parse(txt, nullptr, false);
  return j.is_object() ? j.value("map", std::string("map01")) : "map01";   // starsze zapisy: pierwsza mapa
}

void Game::pickMap() {
  mapId_ = "map01";
  if (!opt_.map.empty()) mapId_ = opt_.map;
  else if (opt_.newEra < 0 && hasSave()) mapId_ = saveMap(saveFile_);
  bool known = false;
  for (auto& m : mapList()) known |= m.id == mapId_;
  if (!known) {
    LOG("Nie ma mapy '%s' – wczytuję map01", mapId_.c_str());
    mapId_ = "map01";
  }
  newMap_ = mapId_;
}

std::string Game::upperPl(const std::string& s) {
  static const char* LO[] = {"ą", "ć", "ę", "ł", "ń", "ó", "ś", "ź", "ż"};
  static const char* UP[] = {"Ą", "Ć", "Ę", "Ł", "Ń", "Ó", "Ś", "Ź", "Ż"};
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    bool done = false;
    for (int k = 0; k < 9 && !done; k++)
      if (s.compare(i, 2, LO[k]) == 0) o += UP[k], i++, done = true;
    if (!done) o += s[i] >= 'a' && s[i] <= 'z' ? char(s[i] - 32) : s[i];
  }
  return o;
}

// ------------------------------------------------------------------ nowe drogi

bool Game::nearFuture(vec2 q, float r) const {
  for (auto& rd : map_.futureRoads)
    for (size_t k = 0; k + 1 < rd.points.size(); k++)
      if (segDist(q, vec2(rd.points[k].x, rd.points[k].z), vec2(rd.points[k + 1].x, rd.points[k + 1].z)) < r + rd.halfWidth) return true;
  for (auto& h : map_.base.station.growth)
    if (glm::length(q - vec2(h.pos.x, h.pos.z)) < r + (h.proto == "block" ? 24.f : 9.f)) return true;
  return false;
}

void Game::minimapRoad(const Road& r) {
  const int M = 512;
  if (miniPx_.size() != size_t(M) * M * 4) return;
  const bool street = r.cls == "ulica";
  const float rad = street ? 0.5f : 0.9f, alpha = street ? 0.7f : 0.95f;
  const vec3 col = street ? vec3(0.55f) : vec3(0.98f, 0.9f, 0.75f);
  auto toM = [&](vec3 p) { return vec2((p.x + map_.size / 2) / map_.size * M, (p.z + map_.size / 2) / map_.size * M); };
  auto plot = [&](float fx, float fy) {
    for (int y = int(fy - rad - 1); y <= int(fy + rad + 1); y++)
      for (int x = int(fx - rad - 1); x <= int(fx + rad + 1); x++) {
        if (x < 0 || y < 0 || x >= M || y >= M) continue;
        float cov = std::clamp(rad + 0.5f - std::hypot(x + 0.5f - fx, y + 0.5f - fy), 0.f, 1.f) * alpha;
        for (int c = 0; c < 3; c++) {
          uint8_t& p = miniPx_[(size_t(y) * M + x) * 4 + c];
          p = uint8_t(p * (1 - cov) + col[c] * 255 * cov);
        }
      }
  };
  for (size_t k = 0; k + 1 < r.points.size(); k++) {
    vec2 a = toM(r.points[k]), b = toM(r.points[k + 1]);
    int steps = int(glm::length(b - a) * 2) + 1;
    for (int s = 0; s <= steps; s++) {
      vec2 p = glm::mix(a, b, float(s) / steps);
      plot(p.x, p.y);
    }
  }
}

void Game::updateRoads() {
  const auto& F = map_.futureRoads;
  if (F.empty()) return;
  if (roadStage_.size() != F.size()) roadStage_.assign(F.size(), 0);
  constexpr float BUILD = 0.17f;   // plac budowy stoi ok. dwa miesiące
  GameDate d = gameDate(clock_.minutes);
  const float year = d.year + d.yday / 365.f;
  std::vector<vec3> grass;
  bool mini = false;
  for (size_t i = 0; i < F.size(); i++) {
    const Road& r = F[i];
    if (r.year - BUILD > year) break;   // drogi są posortowane według roku
    const int want = r.year <= year ? 2 : 1;
    if (roadStage_[i] >= want) continue;
    const bool main = r.cls != "ulica";
    if (roadStage_[i] == 0) {   // wchodzi ekipa: znika trawa, jest po czym chodzić i jeździć
      for (size_t k = 0; k < r.points.size(); k++) {
        vec3 p = r.points[k];
        grass.push_back(vec3(p.x, p.z, r.halfWidth + 2.2f));
        if (k + 1 < r.points.size()) {
          vec3 q = (p + r.points[k + 1]) * 0.5f;
          grass.push_back(vec3(q.x, q.z, r.halfWidth + 2.2f));
        }
      }
      map_.roads.push_back(r);
      wq_.addRoad(r);
      if (roadsInit_ && want == 1) toast("Budowa: " + r.title + " (" + r.town + ")");
    }
    renderer_.objects.showRoad(r.name, want == 1);
    if (want == 2) {
      minimapRoad(r);
      mini = true;
      if (roadsInit_) toast((main ? "Otwarto drogę: " : "Nowa ulica: ") + r.title + " (" + r.town + ")");
      if (const std::string id = "road_" + r.name; main && !newsSeen_.count(id)) {
        newsSeen_.insert(id);
        double len = 0;
        for (size_t k = 0; k + 1 < r.points.size(); k++) len += glm::length(r.points[k + 1] - r.points[k]);
        double tb = std::min(minutesOf(int(r.year), 1, 1, 8) + double(r.year - std::floor(r.year)) * 365.0 * 1440.0, clock_.minutes);
        char km[16];
        std::snprintf(km, sizeof(km), "%.1f", len / 1000.0);
        std::string kms = km;
        std::replace(kms.begin(), kms.end(), '.', ',');
        news_.push_back({tb, "Otwarto drogę: " + r.title,
                         "Kierowcy mogą już korzystać z nowej drogi. " + r.title + " ma " + kms +
                             " km. W ślad za nią przyjdą nowe domy i nowi mieszkańcy – warto sprawdzić, czy mają tam zasięg.",
                         clock_.minutes - tb > 30 * 1440.0});
        std::stable_sort(news_.begin(), news_.end(), [](const News& a, const News& b) { return a.t < b.t; });
      }
    }
    roadStage_[i] = want;
    if (roadsInit_ && std::getenv("ROAD_LOG")) LOG("droga %s: etap %d, %02d.%02d.%d", r.title.c_str(), want, d.day, d.month, d.year);
  }
  renderer_.terrain.clearGrass(grass);
  if (mini && minimapTex_) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(minimapTex_, 0, 0, 0, 512, 512, GL_RGBA, GL_UNSIGNED_BYTE, miniPx_.data());
    glGenerateTextureMipmap(minimapTex_);
  }
  if (!roadsInit_ && std::getenv("ROAD_LOG")) LOG("drogi: %zu otwartych z %zu (rok %.2f)", size_t(std::count(roadStage_.begin(), roadStage_.end(), 2)), F.size(), year);
  roadsInit_ = true;
}
