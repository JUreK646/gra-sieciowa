#include "game/game.h"
#include "core/audio.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <json.hpp>
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

// pomiar czasu części klatki (PROF=1): średnie ms co 300 klatek w logu
namespace prof {
bool on() {
  static bool v = std::getenv("PROF") != nullptr;
  return v;
}
std::map<std::string, double>& acc() {
  static std::map<std::string, double> m;
  return m;
}
struct Scope {
  const char* n;
  double t0;
  explicit Scope(const char* name) : n(name), t0(on() ? core::now() : 0.0) {}
  ~Scope() {
    if (on()) acc()[n] += core::now() - t0;
  }
};
}  // namespace prof
#define PROF_CAT2(a, b) a##b
#define PROF_CAT(a, b) PROF_CAT2(a, b)
#define PROF(name) prof::Scope PROF_CAT(prof_scope_, __LINE__)(name)


using json = nlohmann::json;
static const char* VERSION = "0.2";

// ------------------------------------------------------------------ ustawienia

static std::string settingsPath() {
  return core::userDir() + "/settings.json";
}

void UserSettings::load() {
  std::string txt;
  if (!core::readFile(settingsPath(), txt)) return;
  try {
    json j = json::parse(txt);
    gfx.shadowQuality = j.value("shadowQuality", gfx.shadowQuality);
    gfx.shadowDistance = j.value("shadowDistance", gfx.shadowDistance);
    gfx.viewDistance = j.value("viewDistance", gfx.viewDistance);
    gfx.renderScale = j.value("renderScale", gfx.renderScale);
    gfx.ssao = j.value("ssao", gfx.ssao);
    gfx.bloom = j.value("bloom", gfx.bloom);
    gfx.fxaa = j.value("fxaa", gfx.fxaa);
    gfx.textureQuality = j.value("textureQuality", gfx.textureQuality);
    gfx.treeDetailDist = j.value("treeDetailDist", gfx.treeDetailDist);
    gfx.msaa = j.value("msaa", gfx.msaa);
    gfx.preset = j.value("preset", gfx.preset);
    gfx.autoScale = j.value("autoScale", gfx.autoScale);
    gfx.grassDistance = j.value("grassDistance", gfx.grassDistance);
    controls.mouseSensitivity = j.value("mouseSensitivity", controls.mouseSensitivity);
    controls.invertY = j.value("invertY", controls.invertY);
    controls.fov = j.value("fov", controls.fov);
    vsync = j.value("vsync", vsync);
    fullscreen = j.value("fullscreen", fullscreen);
  } catch (...) {
    LOG("Uszkodzony plik ustawień – używam domyślnych");
  }
}

void UserSettings::save() const {
  json j = {{"shadowQuality", gfx.shadowQuality}, {"shadowDistance", gfx.shadowDistance},
            {"viewDistance", gfx.viewDistance}, {"renderScale", gfx.renderScale}, {"ssao", gfx.ssao},
            {"bloom", gfx.bloom}, {"fxaa", gfx.fxaa}, {"textureQuality", gfx.textureQuality},
            {"treeDetailDist", gfx.treeDetailDist}, {"mouseSensitivity", controls.mouseSensitivity},
            {"msaa", gfx.msaa}, {"grassDistance", gfx.grassDistance}, {"preset", gfx.preset}, {"autoScale", gfx.autoScale},
            {"invertY", controls.invertY}, {"fov", controls.fov}, {"vsync", vsync}, {"fullscreen", fullscreen}};
  std::ofstream(settingsPath()) << j.dump(2);
}

static std::tm clockTm(double minutes) {
  std::tm t{};
  t.tm_year = 2000 - 1900;
  t.tm_mon = 2;
  t.tm_mday = 1;
  t.tm_min = int(minutes);
  std::time_t tt = timegm(&t);
  return *gmtime(&tt);
}

std::string GameClock::timeLabel() const {
  std::tm g = clockTm(minutes);
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%02d:%02d", g.tm_hour, g.tm_min);
  return buf;
}

std::string GameClock::dateLabel() const {
  static const char* D[] = {"niedziela", "poniedziałek", "wtorek", "środa", "czwartek", "piątek", "sobota"};
  static const char* M[] = {"stycznia", "lutego", "marca", "kwietnia", "maja", "czerwca", "lipca", "sierpnia", "września", "października", "listopada", "grudnia"};
  std::tm g = clockTm(minutes);
  char buf[96];
  std::snprintf(buf, sizeof(buf), "%s, %d %s %d", D[g.tm_wday], g.tm_mday, M[g.tm_mon], g.tm_year + 1900);
  return buf;
}

std::string GameClock::label() const {
  static const char* M[] = {"sty", "lut", "mar", "kwi", "maj", "cze", "lip", "sie", "wrz", "paź", "lis", "gru"};
  std::tm t{};
  t.tm_year = 2000 - 1900;
  t.tm_mon = 2;
  t.tm_mday = 1;
  t.tm_min = int(minutes);
  std::time_t tt = timegm(&t);
  std::tm* g = gmtime(&tt);
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%d %s %d  ·  %02d:%02d", g->tm_mday, M[g->tm_mon], g->tm_year + 1900, g->tm_hour, g->tm_min);
  return buf;
}

static std::string fmtInt(long v) {
  std::string s = std::to_string(v), o;
  int n = 0;
  for (int i = int(s.size()) - 1; i >= 0; i--) {
    o.insert(o.begin(), s[i]);
    if (++n % 3 == 0 && i > 0) o.insert(0, "\xC2\xA0");
  }
  return o;
}

// ------------------------------------------------------------------ start

bool Game::init(const AppOptions& opt) {
  opt_ = opt;
  us_.load();
  if (auto f = saveFiles(); !opt.slot.empty() && std::find(f.begin(), f.end(), opt.slot) != f.end()) saveFile_ = opt.slot;
  else if (!f.empty()) saveFile_ = f.front();   // ostatnio grana sieć
  bool fs = opt.fullscreen || (us_.fullscreen && opt.shotPath.empty());
  if (!win_.create("Operator", opt.width, opt.height, fs, us_.vsync && opt.shotPath.empty())) {
    LOG("Nie udało się utworzyć okna OpenGL 4.6");
    return false;
  }
  ui_.init();
  drawLoading("Wczytywanie mapy…", 0.1f);
  pickMap();
  if (!map_.load(core::asset("maps/" + mapId_))) core::fatal(("Nie można wczytać mapy assets/maps/" + mapId_).c_str());
  // przyszłe domy (rozwój miejscowości): bez kolizji, dopóki nie powstaną; renderer dostaje pełną skalę (granice komórek)
  struct Saved { size_t idx; float s; };
  std::vector<Saved> zeroed;
  for (auto& h : map_.base.station.growth) {
    GrowthState gs;
    for (auto& g : map_.groups) {
      if (g.proto != h.proto) continue;
      for (int k = 0; k < g.count; k++) {
        float* d = &map_.instances[size_t(g.offset + k) * map_.instStride];
        if (std::abs(d[0] - h.pos.x) < 0.3f && std::abs(d[2] - h.pos.z) < 0.3f) {
          gs.y = d[1];
          gs.rot = d[3];
          gs.scale = d[4];
          zeroed.push_back({size_t(g.offset + k) * map_.instStride + 4, d[4]});
          d[4] = 0.f;
        }
      }
    }
    growth_.push_back(gs);
  }
  for (auto& t : map_.towns) townBasePop_.push_back(t.population);
  wq_.build(map_);
  for (auto& z : zeroed) map_.instances[z.idx] = z.s;
  wq_.holes = &holes_;
  wq_.deform = &deform_;
  initStation();
  drawLoading("Wczytywanie tekstur i przygotowanie świata…", 0.35f);
  renderer_.init(map_, us_.gfx);
  renderer_.terrain.setDeform(&deform_);
  if (opt.shotPath.empty()) audio::init(core::asset("sounds"));
  drawLoading("Prawie gotowe…", 0.95f);
  buildMinimap();
  fly_.center = map_.spawn;
  vec3 c = map_.spawn;
  op_.set(c, 0.5f, 0.62f, 900, true);
  if (const char* er = std::getenv("ERA")) newEra_ = std::atoi(er);   // test: era startu (0 GSM, 1 UMTS, 2 LTE)
  if (const char* on = std::getenv("OP_NAME")) opName_ = on;
  if (!opt.shotPath.empty()) noRivals_ = newSolo_ = opt.noRivals;
  if (std::getenv("NEWGAME_SHOT")) overlay_ = Overlay::NewGame;      // test: ekran nowej gry
  if (opt.shotState == "intro") startGame();
  if (opt.shotState == "operator" || opt.shotState == "walk") {
    startGame();
    if (opt.hasShotPos) {
      vec3 t(opt.shotPos.x, map_.heightAt(opt.shotPos.x, opt.shotPos.y) + (std::getenv("SHOT_Y") ? float(std::atof(std::getenv("SHOT_Y"))) : 0.f), opt.shotPos.y);   // SHOT_Y: cel kamery nad gruntem
      op_.set(t, opt.shotYaw, opt.shotPitch, opt.shotDist, true);
    }
    op_.apply(cam_, map_, us_.controls);
    if (opt.shotState == "walk") {
      setMode(Mode::Walk);
      walk_.pitch = opt.walkPitch;
    }
    if (opt.tutorial >= 0) {
      tutOn_ = true;
      tutStep_ = opt.tutorial;
      if (opt.tutorial == 99) { tutOn_ = false; tutWelcome_ = true; }
      if (opt.tutorial == 98) { wiringOpen_ = true; tutStep_ = 0; }
    }
    if (opt.debugRack == 3) {
      // test: patchcord w ręce przy otwartej szafie + kabel leżący na posadzce garażu
      rackOpen_ = true;
      rackT_ = 1;
      doorOpen_ = true;
      doorT_ = 1;
      for (int k = 0; k < 2; k++) {
        Rope r;
        r.seg = 0.1f;
        r.maxNodes = 31;
        r.color = k == 0 ? 0 : 1;
        vec3 start = k == 0 ? cam_.position : map_.base.garage + vec3(0.3f, 1.2f, -0.5f);
        for (int i = 0; i < r.maxNodes; i++) {
          vec3 q = start + vec3(0.03f * i, -0.02f * i, 0.05f * i);
          r.p.push_back(q);
          r.prev.push_back(q);
        }
        r.a.att = k == 0 ? 1 : 0;
        ropes_.push_back(r);
      }
      holdRope_ = 0;
      holdEnd_ = 0;
      tool_ = 0;
    } else if (opt.debugRack) {
      rackOpen_ = true;
      rackT_ = 1;
      doorOpen_ = true;
      doorT_ = 1;
      cabOpen_ = true;
      cabT_ = 1;
      int sw = 2;
      for (size_t i = 0; i < slotDevice_.size(); i++) {
        const auto& sl = map_.base.station.slots[i];
        slotDevice_[i] = sl.garage ? (sw <= 3 ? "sw" + std::to_string(sw++) : "") : extSlot(sl.id) ? "" : sl.accepts;
        bool primary = sl.id.size() > 4 && (sl.id.compare(sl.id.size() - 4, 4, "_rru") == 0 || sl.id.compare(sl.id.size() - 4, 4, "_ant") == 0);
        if (sl.tower) slotDevice_[i] = !primary ? "" : (sl.accepts == "antenna" ? "ant" : "rru") + std::to_string(sl.sector + 1);
        if (opt.debugRack == 5 && sl.garage) slotDevice_[i].clear();   // przełączniki zostają w kartonach
      }
      floorItems_.clear();
      if (opt.debugRack == 5)
        for (auto& [id, pos] : map_.base.station.items)
          if (id == "sw2" || id == "sw3") floorItems_.push_back({id, pos});
      auto mk = [&](const std::string& a, const std::string& b, int color, bool lng) {
        vec3 pa, pb;
        if (!portWorld(a, pa) || !portWorld(b, pb)) return;
        Rope r;
        r.color = color;
        r.longCable = lng;
        std::string pt = portType(a);
        r.type = pt == "ac" ? 3 : pt == "sfp" ? 4 : pt == "rf" ? 5 : pt == "dc" ? 6 : lng ? 1 : (pt == "power" ? 2 : 0);
        if (r.type == 3 || r.type == 4 || r.type == 6) lng = true;
        r.seg = lng ? 0.3f : 0.1f;
        r.color = r.type == 4 ? 4 : r.color;
        int n = std::max(4, int(glm::length(pb - pa) * 1.25f / r.seg) + 3);
        r.maxNodes = n;
        for (int k = 0; k < n; k++) {
          vec3 q = glm::mix(pa, pb, k / float(n - 1));
          r.p.push_back(q);
          r.prev.push_back(q);
        }
        r.a = {2, a};
        r.b = {2, b};
        fitRope(r);
        ropes_.push_back(r);
      };
      mk("cpe.lan", "router.wan", 1, false);
      if (opt.debugRack == 5) {
        // stan jak po krokach poradnika 1–13 (droga z poradnika: router LAN 0 → biuro, LAN 1 → wieża)
        mk("router.lan0", "patch.office", 0, false);
        mk("router.lan1", "ddf.garage", 4, true);
      } else {
        mk("router.lan0", "switch.p1", 0, false);
        mk("switch.p2", "patch.office", 3, false);
        mk("switch.p3", "ddf.garage", 4, true);
      }
      mk("ddf.out1", "tx.line", 0, false);
      mk("tx.e1", "bbu.e1", 1, false);
      mk("psu.dc1", "bbu.pwr", 2, false);
      mk("psu.bat", "battery.dc", 2, false);
      mk("panel.ac1", "psu.ac", 4, true);
      if (opt.debugRack != 5) mk("router.lan1", "sw2.p1", 3, false);
      for (int k = 0; k < 3 && opt.debugRack != 5; k++) {
        std::string rru = "rru" + std::to_string(k + 1), ant = "ant" + std::to_string(k + 1);
        mk(rru + ".cpri", "bbu.cpri" + std::to_string(k), 4, true);
        mk(rru + ".dc", "psu.rru" + std::to_string(k + 1), 4, true);
        mk(rru + ".ant1", ant + (era_ == 0 ? ".lb1" : ".hb1"), 4, false);   // UMTS 2100 / LTE 1800: wejścia pasma wysokiego
        mk(rru + ".ant2", ant + (era_ == 0 ? ".lb2" : ".hb2"), 4, false);
      }
      for (int k = 0; k < 400; k++) updateRopes(1.f / 60.f);
      if (opt.debugRack == 2) layCables();
      if (opt.debugRack == 4) {
        hoistItem_ = "rru1";
        hoistT_ = hoistTarget_ = 0.08f;
        for (size_t i = 0; i < slotDevice_.size(); i++)
          if (map_.base.station.slots[i].tower && map_.base.station.slots[i].sector == 0) slotDevice_[i].clear();
        ropes_.erase(std::remove_if(ropes_.begin(), ropes_.end(), [&](const Rope& r) { return r.a.port.rfind("rru1", 0) == 0 || r.b.port.rfind("rru1", 0) == 0 || r.a.port.rfind("ant1", 0) == 0 || r.b.port.rfind("ant1", 0) == 0; }), ropes_.end());
      }
    }
    if (opt.walkTest) { doorOpen_ = true; doorT_ = 1; }
    if (opt.clockMinutes >= 0) clock_.minutes = opt.clockMinutes;
    if (const char* y = std::getenv("YEAR")) clock_.minutes = minutesOf(std::atoi(y), 6, 2, 9);   // test: rok gry
    if (std::getenv("LIC_ALL")) licences_ = {700, 800, 900, 1800, 2100, 2595, 2600, 3600, 9021};      // test: wszystkie rezerwacje
    if (std::getenv("CATALOG_LOG"))   // test: ile sprzętu w hurtowni w kolejnych latach
      for (int yy = 2000; yy <= 2030; yy += 2) {
        int a = 0, r = 0, x = 0;
        std::string nw;
        for (auto& c : catalog()) {
          bool av = yy + 0.5f >= c.from && yy + 0.5f < c.to;
          if (!av) continue;
          (c.category == "antenna" ? a : c.category == "rru" ? r : x)++;
          if (c.from >= yy - 1.5f && c.from < yy + 0.5f && (c.category == "antenna" || c.category == "rru")) nw += c.model + " ";
        }
        LOG("katalog %d: anten %d, radiów %d (nowe: %s)", yy, a, r, nw.c_str());
      }
    if (opt.pcApp >= 0) {
      updateMarket();
      panel_ = Interact::Computer;
      pcApp_ = opt.pcApp;
      pcSel_ = opt.pcApp == 1 ? 1 : opt.pcApp == 2 ? 0 : -1;
      if (opt.pcApp == 5 && !inbox_.empty()) pcSel_ = 0;
      if (const char* t = std::getenv("PC_TAB")) { pcTab_ = std::atoi(t); pcSel_ = -1; }
      if (const char* t = std::getenv("PC_SEL")) pcSel_ = std::atoi(t);
    }
    if (opt.inVanTest && ourVan_.active) {
      if (std::getenv("VAN_ON_ROAD")) {   // test: auto na drodze, wzdłuż niej
        const Road& r = map_.roads[std::atoi(std::getenv("VAN_ON_ROAD"))];
        size_t i = r.points.size() / 3;
        ourVan_.pos = r.points[i];
        vec3 d = r.points[i + 1] - r.points[i];
        ourVan_.yaw = std::atan2(d.x, d.z);
        float y0 = 0;
        for (int k = 0; k < 240; k++) {
          ourVan_.speed = 15.f;
          float cs = std::cos(ourVan_.yaw), sn = std::sin(ourVan_.yaw);
          ourVan_.pos += vec3(sn, 0, cs) * ourVan_.speed / 60.f;
          // trzymaj kurs wzdłuż drogi
          float best = 1e9f; size_t bi = 0;
          for (size_t q = 0; q + 1 < r.points.size(); q++) {
            float dd = glm::length(vec2(r.points[q].x - ourVan_.pos.x, r.points[q].z - ourVan_.pos.z));
            if (dd < best) { best = dd; bi = q; }
          }
          vec3 dir = r.points[std::min(bi + 2, r.points.size() - 1)] - ourVan_.pos;
          ourVan_.yaw = std::atan2(dir.x, dir.z);
          updateVehicleMatrix(ourVan_);
          if (k % 6 == 0) LOG("road-test %d: y %.2f dy %.2f M[1] %.3f %.3f %.3f", k, ourVan_.pos.y, ourVan_.pos.y - y0, ourVan_.M[0][1], ourVan_.M[1][1], ourVan_.M[2][1]);
          y0 = ourVan_.pos.y;
        }
      }
      inVan_ = true;
      if (const char* lk = std::getenv("VAN_LOOK")) std::sscanf(lk, "%f,%f", &vanLookYaw_, &vanLookPitch_);   // test: rozglądanie w kabinie
      ourVan_.engineOn = true;
      ourVan_.speed = 6.f;
      ourVan_.steer = 0.15f;
      if (const char* at = std::getenv("VAN_AT")) {   // test: x,z,yaw
        float x, z, y;
        if (std::sscanf(at, "%f,%f,%f", &x, &z, &y) == 3) {
          ourVan_.pos = vec3(x, map_.heightAt(x, z), z);
          ourVan_.yaw = y;
          ourVan_.steer = 0;
          ourVan_.speed = 3;
          updateVehicleMatrix(ourVan_);
        }
      }
      if (std::getenv("VAN_CAM3")) vanCam3_ = true;
    }
    if (opt.courierTest > 0) {
      courierCargo_.push_back(createDevice("k80010665"));
      courierCargo_.push_back(createDevice("hw3908_900"));
      startCourier();
      // test kolizji: narożniki auta względem płotu placu (26 × 20 m, brama 6 m) i wieży
      const auto& V = map_.base.station.van;
      vec3 inn = glm::normalize(vec3(map_.base.position.x - V.gate.x, 0, map_.base.position.z - V.gate.z));
      vec3 side(inn.z, 0, -inn.x);
      int hits = 0, lastPhase = -1;
      for (int k = 0; k < opt.courierTest; k++) {
        updateVehicles(1.f / 30.f);
        if (!courier_.active) break;
        const Vehicle& c = courier_;
        float cs = std::cos(c.yaw), sn = std::sin(c.yaw);
        for (float fx : {-1.f, 1.f})
          for (float fz : {-2.9f, 0.f, 2.6f}) {
            vec3 w = c.pos + vec3(cs, 0, -sn) * fx + vec3(sn, 0, cs) * fz;
            float u = glm::dot(w - V.gate, side), v = glm::dot(w - V.gate, inn);
            bool fence = (std::abs(v) < 0.15f && std::abs(u) > 2.7f && std::abs(u) < 13.f) || (std::abs(std::abs(u) - 13.f) < 0.15f && v > 0 && v < 20) ||
                         (std::abs(v - 20.f) < 0.15f && std::abs(u) < 13.f);
            bool tower = glm::length(vec2(w.x - map_.base.station.ladderBottom.x, w.z - map_.base.station.ladderBottom.z)) < 2.2f;
            if ((fence || tower) && hits++ < 12) LOG("kurier: KOLIZJA %s faza %d u %.1f v %.1f", fence ? "płot" : "wieża", c.phase, u, v);
          }
        if (c.phase != lastPhase || k % 150 == 0) {
          float u = glm::dot(c.pos - V.gate, side), v = glm::dot(c.pos - V.gate, inn);
          LOG("kurier: krok %d faza %d u %.1f v %.1f prędkość %.1f", k, c.phase, u, v, c.speed);
          lastPhase = c.phase;
        }
      }
      LOG("kurier: kolizji %d", hits);
    }
    if (opt.loadSave) {
      loadGame();
      if (opt.hasShotPos && !opt.shotPath.empty()) {   // test: zrzut z zapisu, ale z kamery podanej w poleceniu
        vec3 t(opt.shotPos.x, map_.heightAt(opt.shotPos.x, opt.shotPos.y), opt.shotPos.y);
        op_.set(t, opt.shotYaw, opt.shotPitch, opt.shotDist, true);
        op_.apply(cam_, map_, us_.controls);
        mode_ = Mode::Operator;
        if (opt.shotState == "walk") {
          setMode(Mode::Walk);
          walk_.pitch = opt.walkPitch;
        }
      }
      if (opt.pcApp >= 0 && !opt.shotPath.empty()) {
        panel_ = Interact::Computer;
        pcApp_ = opt.pcApp;
        pcSel_ = std::getenv("PC_SEL") ? std::atoi(std::getenv("PC_SEL")) : -1;
        if (const char* t = std::getenv("PC_TAB")) pcTab_ = std::atoi(t);
      }
    }
    if (std::getenv("CARGO_TEST") && ourVan_.active) {
      // test: gracz na pace (drzwi otwarte – VAN_OPEN=1), dwa kartony na podłodze
      updateCargo();
      for (const char* m : {"k742215", "hw3908_900"}) {
        std::string id = createDevice(m);
        vec3 l(m[0] == 'k' ? 0.4f : -0.3f, 0.5f, m[0] == 'k' ? -1.9f : -0.6f);
        vanCargo_[id] = l;
        floorItems_.push_back({id, vec3(0)});
      }
      float c = std::cos(ourVan_.yaw), sn = std::sin(ourVan_.yaw);
      float lz = std::getenv("CARGO_Z") ? float(std::atof(std::getenv("CARGO_Z"))) : -1.4f;
      vec3 l(0.1f, 0, lz);
      setMode(Mode::Walk);
      walk_.pos = vec3(ourVan_.pos.x + l.x * c + l.z * sn, ourVan_.pos.y + 0.5f, ourVan_.pos.z - l.x * sn + l.z * c);
      walk_.yaw = ourVan_.yaw + (std::getenv("CARGO_BACK") ? 0.f : 3.14159f);
      walk_.pitch = -0.25f;
      walk_.vel = vec3(0);
      inCargo_ = true;
      updateCargo();
    }
    if (const char* gt = std::getenv("GATE_TEST")) {   // test: brama stacji otwarta (1) / zamknięta (0)
      for (auto& st : sites_) {
        st.gateOpen = std::atoi(gt) != 0;
        st.gateT = st.gateOpen ? 1.f : 0.f;
      }
    }
    if (const char* pt = std::getenv("PEM_TEST")) {
      // test: zgłoszenie bazy do PEM i przyjazd ekipy (kroki jazdy jak w --courier)
      pemOk_["base"].clear();
      pemSubmit("base");
      if (!pem_.empty()) pem_.back().visit = clock_.minutes;
      for (int k = 0; k < std::atoi(pt); k++) updateSites(1.f / 30.f);
      LOG("pem test: auto %d faza %d, pozycja %.1f %.1f, statyw %d, ekspozycja %.4f W/m2", int(pemVan_.active), pemVan_.phase, pemVan_.pos.x, pemVan_.pos.z,
          int(pemTripod_), pemExposure("base"));
      if (std::getenv("PEM_FINISH")) {
        for (int round = 0; round < 3; round++) {
          clock_.minutes += 200;
          for (int k = 0; k < 600; k++) updateSites(1.f / 30.f);
          for (auto& c : pem_) c.visit = std::min(c.visit, clock_.minutes);
          for (int k = 0; k < 2000; k++) updateSites(1.f / 30.f);
        }
        LOG("pem test: zatwierdzone %d warstw, otwarte sprawy %d, obniżenie %.1f dB", int(pemOk_["base"].size()), int(pem_.size()), pemCut_["base"]);
        for (auto& m : inbox_)
          if (m.from.find("EkoPomiar") != std::string::npos) LOG("  mail: %s | %s", m.title.c_str(), m.body.substr(0, 160).c_str());
      }
    }
    if (std::getenv("COLO_TEST")) {   // test: kolokacja na pierwszej wieży konkurencji (od razu zgoda)
      for (size_t i = 0; i < rivals_.size(); i++)
        if (rivalBuilt(rivals_[i])) {
          requestColo(int(i));
          if (!coloReqs_.empty()) coloReqs_.back().answerAt = clock_.minutes;
          updateTenants();
          int si = coloSiteOf(int(i));
          if (si >= 0) {
            const Site& st = sites_[size_t(si)];
            LOG("colo test: %s, stacja %d, miejsc na sprzęt %zu, czynsz %.0f", siteName(st.id).c_str(), int(st.station), st.store.st.slots.size(), st.coloRent);
            if (std::getenv("COLO_GATE")) sites_[size_t(si)].gateOpen = true, sites_[size_t(si)].gateT = 1;
          }
          break;
        }
    }
    if (const char* ot = std::getenv("ORDER_TEST")) {   // test: dzierżawa i zlecenie budowy jak z komputera (bez odbioru)
      bool roof = std::string(ot) == "tower_roof6";
      for (auto& p : plots_)
        if ((p.kind == "dach") == roof) {
          leasedPlots_.push_back({p.id, p.rent, clock_.minutes});
          std::string why;
          bool ok = orderTower(ot, p.id, &why);
          LOG("order test: %s na %s – %s", ot, p.place.c_str(), ok ? "zlecono" : why.c_str());
          panel_ = Interact::Computer;
          pcApp_ = 7;
          pcSel_ = int(sites_.size()) - 1;
          break;
        }
    }
    if (const char* st = std::getenv("SITE_TEST")) {
      // test: wieża na działce; SITE_TEST=3 – szafa i wieża wyposażone i okablowane jak baza, radiolinia, PEM zatwierdzony
      int mode = std::atoi(st);
      for (auto& p : plots_) {
        bool wantRoof = std::getenv("SITE_TOWER") && std::string(std::getenv("SITE_TOWER")) == "tower_roof6";
        if ((p.kind == "dach") != wantRoof || !sites_.empty()) continue;
        leasedPlots_.push_back({p.id, p.rent, clock_.minutes});
        std::string why;
        if (!orderTower(std::getenv("SITE_TOWER") ? std::getenv("SITE_TOWER") : "tower_lattice40", p.id, &why)) { LOG("site test: %s", why.c_str()); continue; }
        Site& s = sites_.back();
        s.built = true;
        s.buildEnd = clock_.minutes;
        s.link = s.planLink = "ml_e23";
        s.linkTo = s.planLinkTo = "base";
        s.gateOpen = true;
        s.gateT = 1;
        buildSiteStation(s);
        if (mode >= 3 && s.station) {
          int idx = int(sites_.size()) - 1;
          activateStation(idx, true);
          cabOpen_ = true;
          cabT_ = 1;
          std::map<std::string, std::string> role;
          const auto& SL = map_.base.station.slots;
          for (size_t i = 0; i < SL.size(); i++) {
            const auto& sl = SL[i];
            if (extSlot(sl.id)) continue;
            std::string model = sl.accepts == "bbu" ? "tt_bbu" : sl.accepts == "psu" ? "tt_psu" : sl.accepts == "battery" ? "tt_bat" : sl.accepts == "tx" ? "tt_tx"
                              : (sl.accepts == "antenna" && sl.id.find("_ant2") == std::string::npos) ? "k742215"
                              : (sl.accepts == "rru" && sl.id.size() > 4 && sl.id.compare(sl.id.size() - 4, 4, "_rru") == 0) ? "metrosite900" : "";
            if (model.empty()) continue;
            std::string id = createDevice(model);
            slotDevice_[i] = id;
            if (!sl.tower) role[sl.accepts] = id;
            else role[sl.accepts + std::to_string(sl.sector)] = id;
          }
          auto mk = [&](const std::string& a2, const std::string& b2) {
            vec3 pa, pb;
            if (!portWorld(a2, pa) || !portWorld(b2, pb)) { LOG("site test: brak portu %s / %s", a2.c_str(), b2.c_str()); return; }
            Rope r;
            std::string pt = portType(a2);
            r.type = pt == "ac" ? 3 : pt == "sfp" ? 4 : pt == "rf" ? 5 : pt == "dc" ? 6 : (pt == "power" ? 2 : 0);
            bool lng = r.type == 3 || r.type == 4 || r.type == 6;
            r.longCable = lng;
            r.seg = lng ? 0.3f : 0.1f;
            r.color = r.type == 4 ? 4 : 1;
            int n = std::max(4, int(glm::length(pb - pa) * 1.25f / r.seg) + 3);
            r.maxNodes = n;
            for (int k = 0; k < n; k++) {
              vec3 q = glm::mix(pa, pb, k / float(n - 1));
              r.p.push_back(q);
              r.prev.push_back(q);
            }
            r.a = {2, a2};
            r.b = {2, b2};
            fitRope(r);
            ropes_.push_back(r);
          };
          mk("ddf.out1", role["tx"] + ".line");
          mk(role["tx"] + ".e1", role["bbu"] + ".e1");
          mk(role["psu"] + ".dc1", role["bbu"] + ".pwr");
          mk(role["psu"] + ".bat", role["battery"] + ".dc");
          if (std::getenv("AC_TEST")) {
            // test: przewód 230 V wpięty w licznik, odcięty przy bębnie (koniec w ręce) – gracz niesie go do szafy
            const auto& G = map_.base.station;
            vec3 pm;
            portWorld("meter.ac", pm);
            Rope r;
            r.type = 3;
            r.longCable = true;
            r.seg = 0.3f;
            r.color = 4;
            vec3 d0 = G.drumAC;
            int n = std::max(4, int(glm::length(d0 - pm) / r.seg) + 1);
            for (int k = 0; k < n; k++) {
              vec3 q = glm::mix(pm, d0, k / float(n - 1));
              q.y = wq_.groundHeight(q.x, q.z, q.y + 1.f) + 0.02f;
              r.p.push_back(q);
              r.prev.push_back(q);
            }
            r.maxNodes = n;
            r.a = {2, "meter.ac"};
            r.b = {1, ""};
            ropes_.push_back(r);
            acTestRope_ = int(ropes_.size()) - 1;
            acTestPort_ = role["psu"] + ".ac";
            LOG("ac test: licznik->bęben %.1f m, kabel %d węzłów", glm::length(d0 - pm), n);
          } else
            mk("meter.ac", role["psu"] + ".ac");
          for (int k = 0; k < 3; k++) {
            std::string rru = role["rru" + std::to_string(k)], ant = role["antenna" + std::to_string(k)];
            mk(rru + ".cpri", role["bbu"] + ".cpri" + std::to_string(k));
            mk(rru + ".dc", role["psu"] + ".rru" + std::to_string(k + 1));
            mk(rru + ".ant1", ant + ".lb1");
            mk(rru + ".ant2", ant + ".lb2");
          }
          if (std::getenv("FIBER_TEST")) {   // test: RRU na drugim maszcie bez kabli – światłowód z bębna wpina „gracz”
            for (size_t i = 0; i < SL.size(); i++)
              if (SL[i].id == "sec0_rru3") slotDevice_[i] = fiberRru_ = createDevice("metrosite900");
              else if (SL[i].id == "sec0_ant2" && std::getenv("JUMPER_TEST")) slotDevice_[i] = createDevice("k742215");
            fiberBbu_ = role["bbu"];
          }
          if (std::getenv("MULTI_TEST")) {   // test: druga antena i drugie RRU w sektorze A (drugi maszt)
            std::string a2, r3;
            for (size_t i = 0; i < SL.size(); i++) {
              if (SL[i].id == "sec0_ant2") slotDevice_[i] = a2 = createDevice("k742215");
              if (SL[i].id == "sec0_rru3") slotDevice_[i] = r3 = createDevice("metrosite900");
            }
            mk(r3 + ".cpri", role["bbu"] + ".cpri3");
            mk(r3 + ".dc", role["psu"] + ".rru4");
            mk(r3 + ".ant1", a2 + ".lb1");
            mk(r3 + ".ant2", a2 + ".lb2");
          }
          for (int k = 0; k < 300; k++) updateRopes(1.f / 60.f);
          LOG("site test: ułożono kabli %d", layCables());
          NetState ns = computeNetwork();
          LOG("site test: prąd %d BBU %d transmisja %d, nadaje %d sektorów", int(ns.psuAC), int(ns.bbuPower), int(ns.bbuTransmission), ns.onAir);
          for (auto& L : ns.layers) LOG("site test: warstwa sektor %d, pasmo %d, antena %s, zysk %.1f", L.sector, L.band, L.antId.c_str(), L.gain);
          const auto& G = map_.base.station;
          LOG("site test: szafa %.1f %.1f %.1f front %.1f %.1f %.1f, drabina %.1f %.1f %.1f -> %.1f %.1f %.1f, pomost %.1f", G.cabPos.x, G.cabPos.y, G.cabPos.z,
              G.cabFront.x, G.cabFront.y, G.cabFront.z, G.ladderBottom.x, G.ladderBottom.y, G.ladderBottom.z, G.ladderTop.x, G.ladderTop.y, G.ladderTop.z, G.platformH);
          if (std::getenv("SITE_STAY")) {   // test: zostań przy tej stacji (gracz przy szafie albo na pomoście)
            pemOk_[s.id] = std::set<int>{0 * 10000 + 900, 1 * 10000 + 900, 2 * 10000 + 900};
            setMode(Mode::Walk);
            vec3 f = G.cabFront + glm::normalize(G.cabFront - G.cabPos) * 0.3f;
            if (std::string(std::getenv("SITE_STAY")) == "top") {
              vec3 c(0);
              for (int i = 0; i < G.platformN; i++) c += G.platform[i] / float(G.platformN);
              f = vec3(c.x, G.platformH, c.z);
            }
            if (std::string(std::getenv("SITE_STAY")) == "ladder") {   // test: przy dolnym końcu drabiny, twarzą do niej
              vec3 c(0);
              for (int i = 0; i < G.platformN; i++) c += G.platform[i] / float(G.platformN);
              vec3 out = glm::normalize(vec3(G.ladderBottom.x - c.x, 0, G.ladderBottom.z - c.z));
              f = G.ladderBottom + out * 0.7f;
            }
            walk_.pos = vec3(f.x, wq_.groundHeight(f.x, f.z, f.y + 1.f), f.z);
            vec3 look = std::string(std::getenv("SITE_STAY")) == "top" ? G.slots.back().origin
                        : std::string(std::getenv("SITE_STAY")) == "ladder" ? G.ladderBottom + vec3(0, 1.2f, 0) : G.cabPos;
            walk_.yaw = std::atan2(-(look.x - f.x), -(look.z - f.z));
            walk_.pitch = std::getenv("SITE_PITCH") ? float(std::atof(std::getenv("SITE_PITCH"))) : -0.2f;
            walk_.vel = vec3(0);
          } else {
            activateStation(-1, true);
            pemOk_[s.id] = readyLayers(s.id);
          }
        }
        if (const char* ct = std::getenv("CREW_TEST")) {   // test: montaż radiolinii w toku (1 = drugi koniec, 2 = ta stacja)
          s.link.clear();
          s.planLink = "ml_e23";
          s.planLinkTo = "base";
          money_ += 200000;
          std::string w;
          if (!orderInstall(s, &w)) LOG("crew test: %s", w.c_str());
          if (std::atoi(ct) == 3) {   // test: ekipa wyposaża szafę i podłącza – od razu do końca prac
            s.crewFit = true;
            LOG("crew test: brakuje %zu urządzeń, koszt %d", cabinetMissing(s).size(), installCost(s));
            s.link.clear();
            s.planLink = "ml_e23";
            if (!orderInstall(s, &w)) LOG("crew test: %s", w.c_str());
            s.installEnd = clock_.minutes;
            s.farDone = true;
            updateSites(0.01f);
            updateSites(0.01f);
            int idx = int(sites_.size()) - 1;
            const NetState ns = stationNet(idx);
            LOG("crew test: po pracach ekipy – prąd %d, BBU %d, transmisja %d, kabli w szafie %zu, aktywna %d", int(ns.psuAC), int(ns.bbuPower),
                int(ns.bbuTransmission), (idx == activeStation_ ? ropes_ : s.store.ropes).size(), activeStation_);
            if (std::getenv("CREW_LOOK")) {   // test: gracz przed otwartą szafą (widać kable ekipy)
              activateStation(idx, true);
              cabOpen_ = true;
              cabT_ = 1;
              const auto& G = map_.base.station;
              vec3 fr = glm::normalize(G.cabFront - G.cabPos), sd(-fr.z, 0, fr.x);
              vec3 f = G.cabFront + fr * 1.1f + sd * 0.9f;
              setMode(Mode::Walk);
              walk_.pos = vec3(f.x, wq_.groundHeight(f.x, f.z, f.y + 1.f), f.z);
              walk_.yaw = std::atan2(-(G.cabPos.x - f.x), -(G.cabPos.z - f.z));
              walk_.pitch = -0.4f;
              walk_.vel = vec3(0);
            }
          }
          if (std::atoi(ct) == 2) s.installStart -= (s.installEnd - s.installStart) * 1.5;
          updateSites(0.01f);
          LOG("crew test: auto %d na %.1f %.1f, stacja %.1f %.1f, farDone %d", int(crewVan_.active), crewVan_.pos.x, crewVan_.pos.z, s.pos.x, s.pos.z, int(s.farDone));
        }
        if (const char* tt = std::getenv("TENANT_TEST")) {   // test: oferta kolokacji, akceptacja, ekipa (1) / działa (2)
          nextOffer_ = clock_.minutes;
          updateTenants();
          LOG("tenant test: ofert %zu", tenants_.size());
          if (!tenants_.empty()) {
            if (std::atoi(tt) == 0) goto tenantDone;   // sama oferta
            acceptTenant(0);
            Tenant& t = tenants_[0];
            t.arrive = clock_.minutes - 300;
            t.done = std::atoi(tt) == 2 ? clock_.minutes - 1 : clock_.minutes + 3000;
            double m0 = money_;
            updateTenants();
            LOG("tenant test: %s na %s, stan %d, czynsz %.0f, opłata %.0f (saldo %+.0f), auto %d", rivalOps()[size_t(t.op)].name.c_str(), t.site.c_str(), t.state,
                t.rent, t.fee, money_ - m0, int(tenantVan_.active));
          }
        tenantDone:;
        }
        std::string bw;
        float bh = backhaulMbps(s, &bw);
        LOG("site test: %s na %s (%.0f %.0f %.0f), transmisja %.1f Mbit/s %s, PEM %.4f W/m2", s.tower.c_str(), p.place.c_str(), s.pos.x, s.pos.y, s.pos.z,
            bh, bw.c_str(), pemExposure(s.id));
        coverageKey_ = -1;
      }
    }
    if (opt.debugBase && map_.base.valid) {
      doorOpen_ = true;
      doorT_ = 1;
      hasShovel_ = true;
      tool_ = 1;
      renderer_.objects.setInstanceScale("tool_shovel", 0.f);
      vec3 g = map_.base.door;
      float r = map_.base.rotation;
      vec2 front(std::sin(r), std::cos(r)), side(std::cos(r), -std::sin(r));
      vec2 p0 = vec2(g.x, g.z) + front * 9.f + side * 3.f;
      for (int k = 0; k < 4; k++) {
        Hole h;
        h.a = p0 + side * (k * 1.2f);
        h.b = p0 + side * ((k + 1) * 1.2f);
        h.radius = 0.42f;
        h.depth = 0.5f + 0.15f * k;
        h.mound = (h.a + h.b) * 0.5f + front * 1.0f;
        h.moundH = 0.18f;
        h.moundR = 0.7f;
        holes_.push_back(h);
      }
      Hole pit;
      pit.a = pit.b = p0 - front * 2.5f;
      pit.depth = 1.0f;
      pit.mound = pit.a + side * 1.0f;
      pit.moundH = 0.25f;
      pit.moundR = 0.6f;
      holes_.push_back(pit);
    }
  }
  if (opt.newEra >= 0 && opt.shotPath.empty()) playNew(std::clamp(opt.newEra, 0, 2), opt.newName, mapId_, opt.noRivals);
  else if (opt.loadSave && opt.shotState == "menu" && hasSave()) loadGame();   // ./operator --load: ostatnio grana sieć
  if (std::getenv("SAVES_SHOT")) openSaves();   // test: okno zapisów
  return true;
}

void Game::shutdown() {
  finishCoverage(true);   // wątek mapy zasięgu korzysta z mapy – musi skończyć przed zamknięciem
  if (started_ && state_ != State::Menu) saveGame(true);
  us_.save();
  audio::shutdown();
  win_.destroy();
}

// BENCH=1 (z --load --shot): stałe ujęcia na wczytanym zapisie; czas klatki z oczekiwaniem na GPU: średnia, p95, maksimum
bool Game::bench() {
  struct Scene { const char* name; bool walk; float x, z, yaw, pitch, dist; };
  static const Scene SC[] = {
      {"spacer: miasto", true, -150, 60, 0.6f, 0.02f, 0},      {"spacer: baza", true, -120, 640, 2.2f, 0.12f, 0},
      {"spacer: wieza 80 m", true, 893, -1505, 0.6f, 0.15f, 0}, {"spacer: las/pole", true, 600, -900, 2.0f, 0.0f, 0},
      {"mapa: miasto", false, 0, 100, 0.5f, 0.6f, 350},        {"mapa: daleko", false, 0, 100, 0.5f, 0.7f, 1600}};
  constexpr int N = int(sizeof(SC) / sizeof(SC[0]));
  static const int LEN = std::getenv("BENCH_LEN") ? std::atoi(std::getenv("BENCH_LEN")) : 90, WARM = LEN > 120 ? LEN - 65 : 25;
  static std::vector<float> ms;
  static double last = 0;
  glFinish();
  double t = core::now();
  static const int only = std::getenv("BENCH_ONLY") ? std::atoi(std::getenv("BENCH_ONLY")) : -1;   // tylko jedna scena
  int f = frameNo_ - 5, sc = f / LEN, k = f % LEN;
  if (only >= 0 && f >= 0) {
    if (sc > 0 && k == 0) sc = N;
    else if (sc == 0) sc = only;
  }
  if (f < 0) return false;
  if (k > WARM) ms.push_back(float((t - last) * 1000.0));
  if (k == WARM) {
    prof::acc().clear();
    renderer_.gpuProfile(0);
  }
  if (k == 0) {
    if (!ms.empty()) {
      double sum = 0;
      for (float v : ms) sum += v;
      std::sort(ms.begin(), ms.end());
      LOG("bench %-20s najl.10%% %5.1f  srednia %6.1f ms (%3.0f FPS)  p95 %6.1f  max %6.1f", SC[only >= 0 ? only : sc - 1].name, ms[ms.size() / 10], sum / ms.size(), 1000.0 * ms.size() / sum, ms[ms.size() * 95 / 100], ms.back());
      if (prof::on()) {
        std::string o;
        for (auto& [n, v] : prof::acc())
          if (v / double(ms.size()) > 0.0003) o += n + " " + std::to_string(v / double(ms.size()) * 1000.0).substr(0, 4) + " | ";
        LOG("   cpu: %s", o.c_str());
        LOG("   gpu: %s", renderer_.gpuProfile(int(ms.size())).c_str());
      }
      ms.clear();
    }
    if (sc >= N) return true;
    const Scene& c = SC[sc];
    // ta sama pora dnia i pogoda w każdym przebiegu – inaczej wyniki są nieporównywalne
    static const double day = std::floor(clock_.minutes / 1440.0) * 1440.0;
    clock_.minutes = day + 11 * 60;
    clock_.speed = std::getenv("BENCH_SPEED") ? std::atoi(std::getenv("BENCH_SPEED")) : 1;
    const float W[5] = {0.25f, 0, 18, 0, 0};
    std::copy(W, W + 5, opt_.weather);
    if (c.walk) {
      if (mode_ != Mode::Walk) setMode(Mode::Walk);
      walk_.pos = vec3(c.x, wq_.groundHeight(c.x, c.z, 1000.f), c.z);
      walk_.vel = vec3(0);
      walk_.yaw = c.yaw;
      walk_.pitch = c.pitch;
    } else {
      if (mode_ == Mode::Walk) setMode(Mode::Operator);
      op_.set(vec3(c.x, map_.heightAt(c.x, c.z), c.z), c.yaw, c.pitch, c.dist, true);
    }
  }
  if (const char* d = std::getenv("BENCH_SHOTS"); d && k == LEN - 2) {
    int w = win_.width(), h = win_.height();
    std::vector<uint8_t> px(size_t(w) * h * 3);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_FRONT);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    glReadBuffer(GL_BACK);
    stbi_flip_vertically_on_write(1);
    stbi_write_png((std::string(d) + "/bench" + std::to_string(sc) + ".png").c_str(), w, h, 3, px.data(), w * 3);
  }
  const Scene& cs = SC[std::min(sc, N - 1)];   // mysz gracza nie może obracać kamery w trakcie pomiaru
  if (cs.walk) {
    walk_.yaw = cs.yaw;
    walk_.pitch = cs.pitch;
  }
  win_.setCursorCaptured(false);
  state_ = State::Playing;   // test nie zależy od klawiszy (pauza, okna)
  overlay_ = Overlay::None;
  panel_ = Interact::None;
  tutOn_ = tutWelcome_ = false;
  last = core::now();
  return false;
}

void Game::run() {
  double last = core::now();
  while (!win_.shouldClose() && !quit_) {
    double now = core::now();
    float dt = float(std::min(now - last, 0.1));
    if (!opt_.shotPath.empty()) dt = 1.f / 60.f;
    last = now;
    win_.beginFrame();
    if (acTestRope_ >= 0 && acTestRope_ < int(ropes_.size())) testAcCable();
    static const bool benchOn = std::getenv("BENCH") != nullptr;
    if (benchOn && bench()) quit_ = true;
    if (const char* st = std::getenv("SLOT_TEST")) {   // test: nowa gra -> zapis -> zapis jako nowy -> powrót do pliku st przez ponowne uruchomienie
      if (frameNo_ == 5) LOG("slot test: plik %s, sieć %s, era %d, stan %d, kasa %.0f, stacji %zu", saveFile_.c_str(), opName_.c_str(), era_, int(state_), money_, sites_.size());
      if (opt_.newEra >= 0 && frameNo_ == 20 && state_ == State::Intro) finishIntro();
      if (opt_.newEra >= 0 && frameNo_ == 40) playSave(st);
      if (opt_.newEra < 0 && frameNo_ == 40) {
        refreshSaves();
        for (auto& i : saves_) LOG("slot test: lista %s | %s | era %d | %.0f zł | %d klientów | ok %d", i.file.c_str(), i.name.c_str(), i.era, i.money, i.clients, int(i.ok));
        quit_ = true;
      }
    }
    if (std::getenv("BURY_TEST")) testBury();
    if (const char* rt = std::getenv("RETURN_TEST"); rt && frameNo_ == 20) {   // test: lista zwrotów i oddanie sztuk modelu RETURN_TEST=<model>
      const double m0 = money_;
      const size_t n0 = map_.base.station.devices.size();
      for (auto& r : returnItems()) {
        const DeviceDef* d = deviceDef(r.id);
        const std::string model = d ? d->model : "";
        LOG("zwrot: %s %s (%s) %d zł %s", r.id.c_str(), model.c_str(), r.where.c_str(), r.price, r.why.c_str());
        if (model == rt) LOG("zwrot: %s oddano za %d", r.id.c_str(), returnDevice(r.id));
      }
      LOG("zwrot: konto %+.0f, urządzeń %zu -> %zu", money_ - m0, n0, map_.base.station.devices.size());
      if (std::getenv("RETURN_SAVE")) saveGame(true);
    }
    if (const char* lt = std::getenv("LINK2_TEST"); lt && !sites_.empty()) {   // test: druga radiolinia LINK2_TEST=<stacja>[:<cel>] – zlecenie, montaż, wynik
      const std::string t = lt;
      Site& q = sites_[size_t(std::atoi(lt)) % sites_.size()];
      auto say = [&](const char* when) {
        std::string why;
        const float bh = backhaulMbps(q, &why);
        const LinkUse u = linkUse(q);
        int ends = 0;
        for (auto& L : linkEnds()) ends += L.station == siteIndex(q.id);
        LOG("druga radiolinia %s: %s, dosył %.0f, zajęte %.1f / %.0f (szczyt %.1f), anten na wieży %d, konto %.0f %s", when, q.id.c_str(), bh, u.own + u.transit, u.cap, u.busy, ends, money_, why.c_str());
        for (auto& [id, J] : linkJams()) LOG("  %s: najgorsza droga %.0f%% na %s", id.c_str(), J.busy * 100.f, J.at.c_str());
      };
      if (frameNo_ == 20) {
        say("przed");
        q.planLink = q.link, q.planLinkTo = q.linkTo, q.planLink2 = q.link;
        q.planLinkTo2 = t.find(':') == std::string::npos ? q.linkTo : t.substr(t.find(':') + 1);
        std::string why;
        const int cost = installCost(q);
        const bool ok = orderInstall(q, &why);
        LOG("druga radiolinia: koszt %d, zlecenie %s %s", cost, ok ? "przyjęte" : "ODRZUCONE", why.c_str());
      }
      if (frameNo_ == 22 && q.installEnd > 0) clock_.minutes = q.installStart + (q.installEnd - q.installStart) * 0.5;
      if (frameNo_ == 24) say("w połowie");
      if (frameNo_ == 26 && q.installEnd > 0) clock_.minutes = q.installEnd + 1;
      if (frameNo_ == 32) {
        say("po montażu");
        if (std::getenv("LINK2_SAVE")) saveGame(true);
      }
    }
    if (std::getenv("BANDS_LOG") && frameNo_ == 20)   // test: podział pasm teraz i w kolejnych latach
      for (int y : {0, 2001, 2005, 2010, 2014, 2016, 2018, 2024, 2026}) {
        const double t = clock_.minutes;
        if (y) clock_.minutes = minutesOf(y, 1, 15, 12);
        for (int l : {700, 800, 900, 1800, 2100, 2595, 2600, 3600}) {
          float lo, hi, sum = 0, last = 0;
          std::string o;
          bool ok = true;
          for (auto& b : bandMap(l, lo, hi)) {
            char tx[64];
            std::snprintf(tx, sizeof(tx), " %d:%.0f-%.0f", b.op, b.lo, b.hi);
            o += tx;
            ok &= std::abs(b.lo - (last > 0 ? last : lo)) < 0.01f;
            last = b.hi, sum += b.hi - b.lo;
          }
          LOG("pasmo %d %d %s%s", y, l, ok && std::abs(sum - (hi - lo)) < 0.01f ? "ok" : "BŁĄD", o.c_str());
        }
        clock_.minutes = t;
      }
    if (const char* at = std::getenv("AUCTION_TEST"); at && frameNo_ == 20) {   // test: przetarg AUCTION_TEST=id:kwota[:kwota2…] – wynik dla każdej kwoty
      std::string t = at;
      const std::string id = t.substr(0, t.find(':'));
      updateMarket();
      for (size_t i = 0; i < auctionDefs().size(); i++) {
        const AuctionDef& d = auctionDefs()[i];
        if (d.id != id) continue;
        const auto lic0 = licences_;
        const auto sp0 = spectrum_;
        const double m0 = money_, t0 = clock_.minutes;
        for (size_t p = t.find(':'); p != std::string::npos; p = t.find(':', p + 1)) {
          Auction& a = auctions_[i];
          a = Auction{};
          a.id = id;
          a.state = 1;
          a.bid = float(std::atof(t.c_str() + p + 1));
          a.paid = true;
          money_ = m0 - a.bid;
          const int cap0 = capacitySubs();
          clock_.minutes = minutesOf(d.dy, d.dm, d.dd, 12) + 1;
          updateMarket();
          LOG("auction test: %s oferta %.0f (konkurencja x%.2f): stan %d, blok %d, mamy %s, mnoznik %.2f, pojemnosc %d -> %d, konto %+.0f", id.c_str(), a.bid,
              auctionRival(id, 1000) / 1000.f, a.state, a.block, licences_.count(d.band) ? mhzText(d.band, spectrumOf(d.band).mhz).c_str() : "brak", specMul(d.band), cap0,
              capacitySubs(), money_ - m0);
          LOG("auction test: poczta: %s", inbox_.back().body.c_str());
          if (std::getenv("AUCTION_WON")) continue;   // zostaw wynik (do zrzutu i zapisu)
          licences_ = lic0;
          spectrum_ = sp0;
          money_ = m0;
          clock_.minutes = t0;
        }
        if (std::getenv("AUCTION_OPEN")) {   // zostaw otwarty przetarg w oknie UKE
          clock_.minutes = minutesOf(d.ay, d.am, d.ad, 10);
          money_ = 9e6;
          auctions_[i] = Auction{};
          auctions_[i].id = id;
          auctions_[i].draft = float(std::atof(std::getenv("AUCTION_OPEN")));
        }
        if (std::getenv("AUCTION_WON")) saveGame(true);
      }
    }
    if (std::getenv("AUCTION_TEST") && frameNo_ >= 40 && state_ == State::Playing) {   // okno UKE na zrzucie
      if (mode_ != Mode::Walk) setMode(Mode::Walk);
      walk_.pos = computerSpot(0);
      if (office_ > 0) map_.base.computer = walk_.pos + vec3(0, 1, 0);
      panel_ = Interact::Computer;
      pcApp_ = 3;
    }
    if (const char* st = std::getenv("SPLIT900")) {   // test: podział 900 MHz SPLIT900=<umts>,<lte>; pojemność i warstwy przed i po; SPLIT900_SAVE – zapis
      auto say = [&](const char* when) {
        std::string r;
        std::map<int, int> n;
        for (auto& q : radios_) n[q.band]++;
        for (auto& [b, c] : n) r += " " + bandName(b) + "×" + std::to_string(c);
        LOG("podział 900 %s: GSM %.1f UMTS %.1f LTE %.1f MHz, pojemność %d, nadajniki%s, x%.2f x%.2f x%.2f", when, alloc900(900), alloc900(9021), alloc900(9004), capacitySubs(), r.c_str(),
            specMul(900, 6), specMul(9021), specMul(9004));
        for (auto& L : sectorLoads()) LOG("  sektor %d: szczyt %.0f%% (%d kan., %.0f Erl)", L.key, L.loadBusy * 100.f, L.ch, L.capErl);
      };
      if (frameNo_ == 20) {
        say("przed");
        std::sscanf(st, "%f,%f", &split900New_.umts, &split900New_.lte);
        split900At_ = clock_.minutes + 1;
      }
      if (frameNo_ == 24 && split900At_ >= 0) clock_.minutes = split900At_;
      if (frameNo_ == 40) say("po");
      if (frameNo_ == 41 && std::getenv("SPLIT900_SAVE")) saveGame(true);
    }
    if (const char* lt = std::getenv("UNLINK_TEST"); lt && !sites_.empty()) {   // test: demontaż radiolinii UNLINK_TEST=<stacja>:<0|1>; UNLINK_SAVE=<klatka> – zapis (25 w połowie, 32 po)
      Site& q = sites_[size_t(std::atoi(lt)) % sites_.size()];
      const int n = std::strchr(lt, ':') ? std::atoi(std::strchr(lt, ':') + 1) : 0;
      auto say = [&](const char* when) {
        int near = 0, far = 0;
        const std::string to = linkWorkTo(q);
        for (auto& L : linkEnds()) near += L.station == siteIndex(q.id), far += L.station == (to == "base" ? -1 : siteIndex(to));
        LOG("demontaż %s: %s [%s→%s | %s→%s] off %d, anten tu %d, na %s %d, konto %.0f, zasięg klientów %d", when, q.id.c_str(), q.link.c_str(), q.linkTo.c_str(), q.link2.c_str(), q.linkTo2.c_str(), q.off, near, to.c_str(), far, money_, clients_);
        for (auto& o : sites_) {
          std::string why;
          const float b = backhaulMbps(o, &why);
          LOG("  %s: dosył %.0f %s, kabli radiolinii %zu", o.id.c_str(), b, b > 0 ? "" : why.c_str(), size_t(siteIndex(o.id)) + 1 < linkRopes_.size() ? linkRopes_[size_t(siteIndex(o.id)) + 1].size() : 0);
        }
      };
      if (frameNo_ == 20) {
        say("przed");
        const UnlinkInfo u = unlinkInfo(q, n);
        std::string why, c;
        for (auto& id : u.cut) c += " " + id;
        const bool ok = orderUnlink(q, n, &why);
        LOG("demontaż: praca %d, zwrot %d, dosył %.0f -> %.0f, bez łącza:%s, zlecenie %s %s", u.cost, u.back, u.before, u.after, c.c_str(), ok ? "przyjęte" : "ODRZUCONE", why.c_str());
      }
      if (frameNo_ == 22 && q.off) clock_.minutes = q.installStart + (q.installEnd - q.installStart) * 0.5;
      if (frameNo_ == 24) say("w połowie");
      if (frameNo_ == 26 && q.off && !std::getenv("UNLINK_HALF")) clock_.minutes = q.installEnd + 1;
      if (frameNo_ == 45) say("po");
      if (const char* f = std::getenv("UNLINK_SAVE"); f && frameNo_ == std::atoi(f)) saveGame(true);
    }
    if (const char* t = std::getenv("LINKUSE_TEST"); t && frameNo_ >= 40 && state_ == State::Playing) {   // test: zużycie radiolinii, program Stacje
      if (frameNo_ == 40) {
        for (auto& q : sites_) {
          const LinkUse u = linkUse(q);
          { auto J = linkJams()[q.id]; LOG("zapchanie %s: %.0f%% na %s", q.id.c_str(), J.busy * 100.f, J.at.c_str()); }
          LOG("radiolinia %s: teraz %.2f (tranzyt %.2f z %d st.), szczyt %.2f, potrzeba %.1f, pojemność %.0f Mbit/s", q.id.c_str(), u.own + u.transit, u.transit, u.via,
              u.busy, u.need, u.cap);
        }
        float sum = 0;
        for (auto& [id, v] : siteTraffic(false)) sum += v, LOG("ruch %s: %.2f Mbit/s", id.c_str(), v);
        for (auto& L : sectorLoads()) LOG("sektor %d: teraz %.0f%%, szczyt %.0f%%, blokady %.0f%% %s", L.key, L.loadNow * 100.f, L.loadBusy * 100.f, L.block * 100.f, L.jam.c_str());
        LOG("ruch razem %.2f, łącze główne %.2f Mbit/s", sum, coreTraffic(false));
      }
      if (frameNo_ % 60 == 0) {
        std::string w;
        for (auto& id : linkWarned_) w += " " + id;
        LOG("klatka %d: doba %ld, klientów %d, odpływ %d, ostrzeżenia radiolinii:%s", frameNo_, long(clock_.minutes / 1440.0), clients_, int(blocked_), w.c_str());
      }
      if (mode_ != Mode::Walk) setMode(Mode::Walk);
      walk_.pos = computerSpot(0);
      if (office_ > 0) map_.base.computer = walk_.pos + vec3(0, 1, 0);
      panel_ = Interact::Computer;
      pcApp_ = std::getenv("PC_APP") ? std::atoi(std::getenv("PC_APP")) : 7;
      if (const char* t = std::getenv("PC_TAB")) pcTab_ = std::atoi(t);
      if (const char* t = std::getenv("PC_FILTER")) pcFilter_ = std::atoi(t);
      if (const char* t = std::getenv("PC_SCROLL")) pcScroll_ = float(std::atof(t));
      pcSel_ = std::atoi(t);
    }
    if (std::getenv("AUCTION_LOG") && frameNo_ == 25)
      for (int l : licences_) LOG("pasmo %s: %s, x%.2f, %s", bandName(l).c_str(), mhzText(l, spectrumOf(l).mhz).c_str(), specMul(l), spectrumOf(l).range.c_str());
    if (const char* ot = std::getenv("ORDER_LOAD")) {   // test (z --load): dzierżawa + budowa wieży/dachu do odbioru
      static int si = -1;
      if (frameNo_ == 5) {
        bool roof = std::string(ot) == "tower_roof6";
        for (auto& p : plots_) {
          bool leased = false;
          for (auto& l : leasedPlots_) leased |= l.id == p.id;
          bool used = false;
          for (auto& st : sites_) used |= st.plotId == p.id;
          if ((p.kind == "dach") != roof || used) continue;
          if (!leased) leasedPlots_.push_back({p.id, p.rent, clock_.minutes});
          std::string why;
          money_ += 300000;
          bool ok = orderTower(ot, p.id, &why);
          LOG("order load: %s na %s – %s", ot, p.place.c_str(), ok ? "zlecono" : why.c_str());
          si = int(sites_.size()) - 1;
          if (std::getenv("ORDER_PC")) {   // jak po kliknięciu: program Stacje z nową stacją
            panel_ = Interact::Computer;
            pcApp_ = 7;
            pcSel_ = si;
          }
          break;
        }
      }
      if (si >= 0 && frameNo_ == 20) {
        Site& s = sites_[size_t(si)];
        s.buildStart = clock_.minutes - (s.buildEnd - s.buildStart) * 0.6;
        LOG("order load: budowa 60%%");
      }
      if (si >= 0 && frameNo_ == 40) {
        sites_[size_t(si)].buildEnd = clock_.minutes - 1;
        LOG("order load: odbiór");
      }
      if (si >= 0 && frameNo_ == 70) LOG("order load: stacja %d, aktywna %d", int(sites_[size_t(si)].station), activeStation_);
    }
    if (std::getenv("FIBER_TEST") && !fiberRru_.empty()) testFiber();
    if (const char* wi = std::getenv("WALK_IN")) {   // test (z --load): wejście przez bramę na plac stacji, do wieży
      size_t si = size_t(std::atoi(wi));
      if (si < sites_.size()) {
        const Site& st = sites_[si];
        float h = fenceSize(st.tower) * 0.5f, c = std::cos(st.rot), sn = std::sin(st.rot);
        auto W = [&](float lx, float lz) { return vec3(st.pos.x + lx * c + lz * sn, 0, st.pos.z - lx * sn + lz * c); };
        if (frameNo_ == 5) {
          setMode(Mode::Walk);
          vec3 p = W(0, h + 4.f);
          walk_.pos = vec3(p.x, wq_.groundHeight(p.x, p.z, st.pos.y + 3.f), p.z);
          walk_.vel = vec3(0);
          vec3 t = W(0, 0);
          walk_.yaw = std::atan2(-(t.x - p.x), -(t.z - p.z));
          walk_.pitch = -0.1f;
          walk_.forceForward = true;
        }
        if (frameNo_ > 5 && frameNo_ % 25 == 0) {
          vec3 d = walk_.pos - st.pos;
          float lx = d.x * c - d.z * sn, lz = d.x * sn + d.z * c;
          LOG("walk in: klatka %d, lokalnie (%.2f, %.2f), wys. %.2f (plac %.2f), aktywna stacja %d, kamera %.2f", frameNo_, lx, lz, walk_.pos.y, st.pos.y,
              activeStation_, cam_.position.y);
        }
      }
    }
    if (const char* et = std::getenv("ECON_TEST"); et && frameNo_ == 5) {   // test (z --load): kredyt + reklama, symulacja roku
      int mode = std::atoi(et);
      std::string why;
      if (const char* pp = std::getenv("PREPAID")) {   // test: oferta na kartę od razu działa (poziom cen 0/1/2)
        prepaidState_ = 2;
        prepaidPrice_ = std::atoi(pp);
      }
      double m0 = money_;
      if (mode >= 1 && !takeLoan(300000, 12, &why)) LOG("econ test: %s", why.c_str());
      LOG("econ test: limit kredytu %.0f, saldo %.0f -> %.0f, rata %.0f", loanLimit(), m0, money_, loans_.empty() ? 0.0 : loans_[0].payment);
      for (int day = 0; day < 365; day++) {
        if (mode >= 1 && day % 60 == 0) startCampaign("tv", &why);
        if (mode >= 1 && day % 30 == 0) startCampaign("plakaty", &why);
        clock_.minutes += 1440.0;
        dailyEconomy();
        if (day % 60 == 59)
          LOG("econ test: dzień %d – klienci %d (na kartę %.0f), rozpoznawalność %.0f%%, saldo %.0f, kredytów %zu (zostało %.0f)", day + 1, clients_, prepaidF_,
              awareness_ * 100.f, money_, loans_.size(), loans_.empty() ? 0.0 : loans_[0].left);
      }
    }
    if (const char* rw = std::getenv("ROOF_WALK"); rw && frameNo_ == 10) {   // test (z --load): idź przed siebie z miejsca z zapisu
      walk_.yaw = float(std::atof(rw));
      walk_.forceForward = true;
    }
    if (std::getenv("ROOF_WALK") && frameNo_ % 20 == 0) LOG("roof walk: klatka %d, xyz %.2f %.2f %.2f, aktywna %d", frameNo_, walk_.pos.x, walk_.pos.y, walk_.pos.z, activeStation_);
    if (std::getenv("CLIMB_REAL")) {   // test (z --load): prawdziwe wspinanie (W) od dołu drabiny n-tej stacji, potem chodzenie
      int want = std::atoi(std::getenv("CLIMB_REAL")) - 1;
      if (frameNo_ == 5) {
        const Site& st = sites_[size_t(want)];
        setMode(Mode::Walk);
        walk_.pos = st.pos;   // blisko – autoSelectStation przełączy
      }
      if (frameNo_ == 12) {
        const auto& S = map_.base.station;
        LOG("climb real: aktywna %d, drabina %.1f -> %.1f", activeStation_, S.ladderBottom.y, S.ladderTop.y);
        walk_.pos = S.ladderBottom;
        climbing_ = true;
        climbS_ = std::getenv("CLIMB_FROM") ? float(std::atof(std::getenv("CLIMB_FROM"))) : 0.f;
        testClimbUp_ = true;
      }
      if (frameNo_ > 12 && frameNo_ % 15 == 0)
        LOG("climb real: klatka %d, wspina %d, y %.2f (podest %.2f), xz %.1f %.1f, aktywna %d, platforma %d", frameNo_, int(climbing_), walk_.pos.y,
            map_.base.station.platformH, walk_.pos.x, walk_.pos.z,
            activeStation_, int(wq_.groundHeight(walk_.pos.x, walk_.pos.z, walk_.pos.y) > map_.base.station.platformH - 0.5f));
      if (testClimbUp_ && !climbing_ && frameNo_ > 13) testClimbUp_ = false;
      if (std::getenv("ROOF_SHOVE") && !climbing_ && frameNo_ == 800) {   // test: wypchnięcie za krawędź dachu (jak ciągnięcie kablem)
        const Site& st = sites_[size_t(want)];
        float c = std::cos(st.rot), sn = std::sin(st.rot);
        vec3 l(5.f, 0, 6.4f);
        walk_.pos = st.pos + vec3(l.x * c + l.z * sn, 0, -l.x * sn + l.z * c);
        LOG("climb real: wypchnięty za krawędź, y %.2f", walk_.pos.y);
      }
      if (const char* wy = std::getenv("CLIMB_WALK"); wy && !climbing_ && frameNo_ > 760 && frameNo_ < 762) {   // potem idzie przed siebie
        walk_.yaw = float(std::atof(wy));
        walk_.forceForward = true;
      }
    }
    if (std::getenv("ERA_LOG") && frameNo_ == 10) {   // test: sprzęt startowy ery – warstwy gotowe technicznie, licencje, łącze
      NetState n = computeNetwork();
      std::string lic;
      for (int l : licences_) lic += std::to_string(l) + " ";
      LOG("era %d: %s, licencje %s, łącze %s, nadaje %d z %d sektorów", era_, eraTech().c_str(), lic.c_str(), corePlan_.c_str(), n.onAir, n.nSect);
      for (auto& L : n.layers) LOG("era: sektor %d warstwa %s (%s) antena %s", L.sector, bandName(L.band).c_str(), L.tech.c_str(), L.antId.c_str());
      for (int k = 0; k < n.nSect; k++)
        LOG("era: sektor %d ant %d rru %d prąd %d cpri %d rf %d licencja %d pasmo-źle %d | BBU prąd %d transmisja %d AC %d", k, int(n.sec[k].ant), int(n.sec[k].rru),
            int(n.sec[k].power), int(n.sec[k].cpri), int(n.sec[k].rf), int(n.sec[k].licence), int(n.sec[k].wrongBand), int(n.bbuPower), int(n.bbuTransmission), int(n.psuAC));
      for (auto& a : auctions_) LOG("era: przetarg %s stan %d", a.id.c_str(), a.state);
      LOG("era: operator „%s”", opName_.c_str());
      if (std::getenv("ERA_SAVE")) saveGame(true);
    }
    if (const char* stt = std::getenv("STAFF_TEST")) {   // test (z --load): monterzy montują antenę i RRU na stacji n (0 = baza)
      int want = std::atoi(stt) - 1;
      if (frameNo_ == 5) {
        refreshCandidates();
        while (staff_.size() < 2 && !candidates_.empty()) hireWorker(0, nullptr);
        vec3 c = want < 0 ? map_.base.garage : sites_[size_t(want)].pos;
        const char* mods[] = {"k742215", "metrosite1800", "rbs3418_900"};
        if (const char* bl = std::getenv("STAFF_BUY")) {   // test: monterzy kupują sprzęt na zaznaczone warstwy (np. "UMTS:900,GSM:1800")
          std::string keys = bl;
          if (std::getenv("STAFF_MONEY")) money_ = std::atof(std::getenv("STAFF_MONEY"));
          for (size_t a = 0; a <= keys.size();) {
            size_t e = keys.find(',', a);
            if (e == std::string::npos) e = keys.size();
            for (int k = 0; k < siteSectors(want); k++) buyLayers_.insert({k, keys.substr(a, e - a)});
            a = e + 1;
          }
          for (auto& o : layerOptions()) LOG("staff buy: warstwa %s (%s, %d zł, licencja %d)", o.key.c_str(), o.model.c_str(), o.price, int(licences_.count(o.licence)));
          BuyPlan P = planPurchase(want);
          for (auto& [m, sc] : P.buy) LOG("staff buy: kup %s do sektora %d", m.c_str(), sc);
          for (auto& n : P.notes) LOG("staff buy: uwaga: %s", n.c_str());
          LOG("staff buy: koszt %d", P.cost);
          buySite_ = want;
          if (std::getenv("PC_SHOT")) {
            kadryMode_ = 1;
            goto staffDone;
          }
          std::string why;
          if (!orderStaffBuy(want, &why)) LOG("staff test: %s", why.c_str());
          else {
            jobs_.back().arrive = clock_.minutes;
            jobs_.back().work = 1000;
          }
          goto staffDone;
        }
        for (int k = 0; k < 3; k++) {
          std::string id = createDevice(mods[k]);
          vec3 p = c + vec3(1.5f + k * 0.9f, 0, -3.f);
          p.y = wq_.groundHeight(p.x, p.z, p.y + 2.f);
          floorItems_.push_back({id, p});
          if (std::getenv("STAFF_SECTOR")) jobSector_[id] = std::atoi(std::getenv("STAFF_SECTOR"));
        }
        if (want != activeStation_) activateStation(want, true);
        for (size_t i = 0; i < map_.base.station.slots.size(); i++)
          if (map_.base.station.slots[i].tower && !slotDevice_[i].empty()) {
            const DeviceDef* dd = deviceDef(slotDevice_[i]);
            LOG("staff test: przed: %s = %s", map_.base.station.slots[i].id.c_str(), dd ? dd->model.c_str() : "?");
          }
        NetState n0 = stationNet(want);
        LOG("staff test: monterzy %zu, sprzęt na placu %zu, przed: nadaje %d z %d sektorów", staff_.size(), yardItems(want).size(), n0.onAir, n0.nSect);
        std::string why;
        if (!orderStaffJob(want, &why)) LOG("staff test: %s", why.c_str());
        else {
          LOG("staff test: zlecenie, kroków %zu, ładunek z bazy %zu, dojazd o %.0f:00", jobs_.back().steps.size(), jobs_.back().cargo.size(), gameDate(jobs_.back().arrive).hour * 1.0);
          jobs_.back().arrive = clock_.minutes;
          if (!std::getenv("STAFF_SHOT")) jobs_.back().work = 1000;
          else {   // zrzut: dzień roboczy 10:00, gracz przy stacji
            double day0 = std::floor(clock_.minutes / 1440.0) * 1440.0;
            while (true) {
              GameDate d = gameDate(day0 + 600);
              if (d.wday != 0 && d.wday != 6) break;
              day0 += 1440;
            }
            clock_.minutes = day0 + 600;
            staffClock_ = clock_.minutes;
            jobs_.back().arrive = clock_.minutes;
          }
        }
      }
      staffDone:
      if (frameNo_ == 30 && std::getenv("STAFF_SAVE")) saveGame(true);
      if (frameNo_ == 9 || frameNo_ == 60) {
        NetState n1 = stationNet(want);
        LOG("staff test: klatka %d, zleceń %zu, nadaje %d z %d sektorów", frameNo_, jobs_.size(), n1.onAir, n1.nSect);
        for (int k = 0; k < n1.nSect; k++)
          LOG("staff test: sektor %d: ant %d rru %d prąd %d cpri %d rf %d licencja %d pasma %s", k, int(n1.sec[k].ant), int(n1.sec[k].rru), int(n1.sec[k].power),
              int(n1.sec[k].cpri), int(n1.sec[k].rf), int(n1.sec[k].licence), n1.sec[k].bands.c_str());
        if (!inbox_.empty()) LOG("staff test: poczta: %s – %s", inbox_.back().title.c_str(), inbox_.back().body.c_str());
      }
    }
    if (std::getenv("CLIMB_TEST")) {   // test (z --load): wejście po drabinie na wieżę stacji z działki i stanie na podeście
      if (frameNo_ == 5) {
        int want = std::atoi(std::getenv("CLIMB_TEST")) - 1;   // CLIMB_TEST=n – n-ta stacja z działki
        for (size_t i = 0; i < sites_.size(); i++)
          if (sites_[i].station && int(i) >= want) {
            activateStation(int(i), true);
            break;
          }
        const auto& S = map_.base.station;
        mode_ = Mode::Walk;
        walk_.pos = S.ladderBottom;
        climbing_ = true;
        climbS_ = 0.995f;
        LOG("climb test: stacja %d, drabina do %.1f, podest %.1f", activeStation_, S.ladderTop.y, S.platformH);
      }
      if (frameNo_ == 8) {   // jak w updateStation po dojściu do końca drabiny
        const auto& S = map_.base.station;
        vec3 c(0), lt = S.ladderTop;
        for (int i = 0; i < S.platformN; i++) c += S.platform[i] / float(S.platformN);
        walk_.pos = glm::mix(vec3(lt.x, S.platformH, lt.z), vec3(c.x, S.platformH, c.z), 0.55f);
        climbing_ = false;
      }
      if (frameNo_ == 30 || frameNo_ == 200) LOG("climb test: klatka %d, gracz y %.2f (podest %.2f), aktywna %d", frameNo_, walk_.pos.y, map_.base.station.platformH, activeStation_);
    }
    frame(dt);
    updateAudio(dt);
    frameNo_++;
    if (const char* sq = std::getenv("SHOT_SEQ"); sq && !opt_.shotPath.empty() && frameNo_ >= opt_.shotFrames - std::atoi(sq) && frameNo_ < opt_.shotFrames) {
      // test: seria kolejnych klatek (migotanie widać dopiero w ruchu)
      int w = win_.width(), h = win_.height();
      std::vector<uint8_t> px(size_t(w) * h * 3);
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
      stbi_flip_vertically_on_write(1);
      std::string fn = opt_.shotPath.substr(0, opt_.shotPath.size() - 4) + "_" + std::to_string(frameNo_) + ".png";
      stbi_write_png(fn.c_str(), w, h, 3, px.data(), w * 3);
    }
    if (!opt_.shotPath.empty() && frameNo_ >= opt_.shotFrames) {
      if (std::getenv("JUMPER_LOG")) {   // test: jumpery aktywnej stacji – długość vs odległość gniazd
        for (auto& r : ropes_) {
          if (r.type != 5 || r.a.att != 2 || r.b.att != 2) continue;
          vec3 qa, qb;
          portWorld(r.a.port, qa);
          portWorld(r.b.port, qb);
          float span = 0;
          for (size_t i = 1; i < r.p.size(); i++) span += glm::length(r.p[i] - r.p[i - 1]);
          LOG("jumper %s – %s: kabel %.2f m (węzły %.2f m), gniazda %.2f m od siebie", r.a.port.c_str(), r.b.port.c_str(), r.seg * (r.p.size() - 1), span,
              glm::length(qb - qa));
          // próbki co 1 cm względem obudów RRU i anten na wieży (bez 5 cm przy wtykach)
          const auto& S = map_.base.station;
          int hit = 0, tot = 0;
          float run = 0;
          std::string what;
          for (size_t i = 1; i < r.p.size(); i++)
            for (float t = 0; t < 1.f; t += 0.01f / std::max(r.seg, 0.02f)) {
              vec3 q = glm::mix(r.p[i - 1], r.p[i], t);
              run = r.seg * (float(i) - 1.f + t);
              if (run < 0.05f || run > span - 0.05f) continue;
              tot++;
              for (size_t k = 0; k < S.slots.size(); k++) {
                if (!S.slots[k].tower || slotDevice_[k].empty()) continue;
                const DeviceDef* dd = deviceDef(slotDevice_[k]);
                auto mi = dd ? map_.meshes.find(dd->proto) : map_.meshes.end();
                if (mi == map_.meshes.end()) continue;
                vec3 l = vec3(glm::inverse(slotMatrix(int(k))) * vec4(q, 1));
                const vec3 a = mi->second.bmin, b = mi->second.bmax;
                if (l.x > a.x && l.x < b.x && l.y > 0.f && l.y < b.y && l.z > a.z && l.z < b.z) hit++, what = slotDevice_[k];
                static const json ret = [] {   // napędy tiltu pod antenami: [x, z, promień, długość]
                  std::string t;
                  return core::readFile(core::asset("anteny/anteny.json"), t) ? json::parse(t).value("ret", json::object()) : json::object();
                }();
                if (auto rt = ret.find(dd->proto); rt != ret.end())
                  for (auto& c : *rt)   // 7 mm: połowa grubości kabla
                    if (l.y < 0.f && l.y > -c[3].get<float>() && glm::length(vec2(l.x - c[0].get<float>(), l.z - c[1].get<float>())) < c[2].get<float>() + 0.007f) hit++, what = slotDevice_[k] + " (RET)";
              }
            }
          LOG("jumper kolizja: %s – %s: %d z %d próbek %s", r.a.port.c_str(), r.b.port.c_str(), hit, tot, what.c_str());
        }
      }
      if (std::getenv("ROOF_MAP")) {   // test: kolizje na dachu bloku (# = coś wypycha gracza, ^/v = inna wysokość gruntu)
        for (auto& st : sites_) {
          if (st.tower != "tower_roof6") continue;
          float c = std::cos(st.rot), sn = std::sin(st.rot);
          float fy = st.pos.y + 0.03f;
          LOG("roof map %s", st.id.c_str());
          for (float lz = -6.5f; lz <= 6.51f; lz += 0.5f) {
            std::string line;
            for (float lx = -24.f; lx <= 24.01f; lx += 0.5f) {
              vec2 p(st.pos.x + lx * c + lz * sn, st.pos.z - lx * sn + lz * c);
              vec2 q = wq_.collide(p, 0.4f, fy);
              float g = wq_.groundHeight(p.x, p.y, fy);
              line += glm::length(q - p) > 0.01f ? '#' : g > fy + 0.1f ? '^' : g < fy - 0.1f ? 'v' : '.';
            }
            LOG("  %s", line.c_str());
          }
        }
      }
      if (std::getenv("YARD_TEST")) {   // test: mapa kolizji placów stacji (# = gracz nie wejdzie, . = wolne)
        for (auto& st : sites_) {
          float h = fenceSize(st.tower) * 0.5f + 2.f;
          float c = std::cos(st.rot), sn = std::sin(st.rot);
          LOG("yard %s %s h=%.1f gate=%d", st.id.c_str(), st.tower.c_str(), h - 2.f, int(st.gateOpen));
          for (float lz = -h; lz <= h + 0.01f; lz += 0.5f) {
            std::string line;
            for (float lx = -h; lx <= h + 0.01f; lx += 0.5f) {
              vec2 p(st.pos.x + lx * c + lz * sn, st.pos.z - lx * sn + lz * c);
              float fy = wq_.groundHeight(p.x, p.y, st.pos.y + 1.f);
              vec2 q = wq_.collide(p, 0.3f, fy);
              line += glm::length(q - p) > 0.01f ? '#' : (fy > st.pos.y + 0.5f ? '^' : '.');
            }
            LOG("  %s", line.c_str());
          }
        }
      }
      if (std::getenv("LOAD_LOG")) {   // test: obciążenie sektorów
        for (auto& L : sectorLoads())
          LOG("load: %s sektor %d – abonentów %.0f, %.1f Erl w szczycie, pojemność %.1f Erl (%d kan.), teraz %.0f%%, szczyt %.0f%%, blokada %.1f%%",
              L.site.c_str(), L.sector, L.subs, L.busyErl, L.capErl, L.ch, L.loadNow * 100.f, L.loadBusy * 100.f, L.block * 100.f);
        {
          int routed = 0, bad = 0;
          for (auto& r : ropes_) {
            if (!r.routed) continue;
            routed++;
            vec3 pa, pb;
            if ((r.a.att == 2 && portWorld(r.a.port, pa) && glm::length(r.p.front() - pa) > 0.06f) ||
                (r.b.att == 2 && portWorld(r.b.port, pb) && glm::length(r.p.back() - pb) > 0.06f))
              bad++;
          }
          NetState ns = computeNetwork();
          LOG("load: aktywna stacja %d – kabli na trasie %d, oderwanych od gniazda %d, nadaje sektorów %d", activeStation_, routed, bad, ns.onAir);
          std::vector<std::string> ids{"base"};
          for (auto& st : sites_) ids.push_back(st.id);
          for (auto& id : ids) {
            std::string w;
            for (int key : readyLayers(id)) {
              bool ok = pemOk_.count(id) && pemOk_[id].count(key);
              w += " " + std::string("ABCDEFGHI").substr(size_t(key / 10000), 1) + ":" + bandName(key % 10000) + (ok ? "(PEM ok)" : "(do zgłoszenia)");
            }
            LOG("load: %s –%s", id.c_str(), w.c_str());
          }
        }
        LOG("load: klientów %d, konkurencja ×%.2f, łącze główne %s: teraz %.2f, szczyt %.2f Mbit/s", clients_, compFactor_, corePlan(corePlan_)->name.c_str(),
            coreTraffic(false), coreTraffic(true));
      }
      if (std::getenv("ROPE_CHECK")) {   // test: najniższy punkt kabli względem widocznej powierzchni terenu
        auto chk = [&](const std::vector<Rope>& rs, const char* tag) {
          float worst = 1e9f;
          int below = 0, nodes = 0;
          for (auto& r : rs) {
            int rb = 0;
            for (size_t qi = 0; qi < r.p.size(); qi++) {
              const vec3& q = r.p[qi];
              if (r.isBuried(int(qi))) continue;
              float d = q.y - wq_.groundHeight(q.x, q.z, q.y + 0.3f);
              rb += d < 0.f;
              worst = std::min(worst, d);
              below += d < 0.f;
              nodes++;
            }
            if (rb) LOG("rope check %s: kabel typ %d %s -> %s: %d węzłów pod ziemią (routed %d)", tag, r.type, r.a.port.c_str(), r.b.port.c_str(), rb, int(r.routed));
          }
          LOG("rope check %s: kabli %d, węzłów %d, pod ziemią %d, najniżej %.3f m", tag, int(rs.size()), nodes, below, worst);
        };
        chk(ropes_, "aktywna");
        {   // przejścia kabli przez ścianki szafy stacji
          const auto& G = map_.base.station;
          mat4 Fi = glm::inverse(glm::rotate(glm::translate(mat4(1), G.cabPos), G.cabRot, vec3(0, 1, 0)));
          for (size_t ri = 0; ri < ropes_.size(); ri++) {
            const Rope& r = ropes_[ri];
            int cross = 0;
            for (size_t i = 0; i + 1 < r.p.size(); i++)
              for (int k = 0; k <= 8; k++) {
                vec3 q = vec3(Fi * vec4(glm::mix(r.p[i], r.p[i + 1], k / 8.f), 1));
                bool inH = q.y > 0.25f && q.y < 1.93f, inZ = q.z > -0.37f && q.z < 0.37f;
                bool side = inH && inZ && std::abs(q.x) > 0.425f && std::abs(q.x) < 0.445f;
                bool back = inH && std::abs(q.x) < 0.44f && q.z > -0.37f && q.z < -0.35f;
                if (side || back) { cross++; break; }
              }
            if (cross) LOG("rope check: kabel %zu (typ %d, %s -> %s) przechodzi przez ściankę szafy na %d odcinkach", ri, r.type, r.a.port.c_str(), r.b.port.c_str(), cross);
          }
        }
        for (auto& st : sites_) chk(st.store.ropes, st.id.c_str());
      }
      if (std::getenv("SITE_STAY") && map_.base.station.valid) {
        const auto& G = map_.base.station;
        LOG("site stay: gracz %.2f %.2f %.2f, do frontu szafy %.2f m, cel %d, grunt %.2f / teren %.2f, front y %.2f", walk_.pos.x, walk_.pos.y, walk_.pos.z,
            glm::length(vec2(walk_.pos.x - G.cabFront.x, walk_.pos.z - G.cabFront.z)), int(saim_), wq_.groundHeight(walk_.pos.x, walk_.pos.z, walk_.pos.y + 1.f),
            map_.heightAt(walk_.pos.x, walk_.pos.z), G.cabFront.y);
      }
      int w = win_.width(), h = win_.height();
      std::vector<uint8_t> px(size_t(w) * h * 3);
      glBindFramebuffer(GL_FRAMEBUFFER, 0);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
      stbi_flip_vertically_on_write(1);
      stbi_write_png(opt_.shotPath.c_str(), w, h, 3, px.data(), w * 3);
      LOG("Zapisano zrzut %s", opt_.shotPath.c_str());
      break;
    }
    win_.endFrame();
    fpsAcc_ += dt;
    fpsFrames_++;
    if (fpsAcc_ > 0.5) {
      fps_ = float(fpsFrames_ / fpsAcc_);
      fpsAcc_ = 0;
      fpsFrames_ = 0;
    }
  }
}

void Game::drawLoading(const std::string& what, float progress) {
  win_.beginFrame();
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, win_.width(), win_.height());
  glClearColor(0.02f, 0.03f, 0.045f, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  ui_.begin(win_, 0, 0.016f);
  vec2 S = ui_.size;
  ui_.shadow(Rect{S.x * 0.2f, S.y * 0.2f, S.x * 0.6f, S.y * 0.6f}, ui_.s(200), ui_.s(260), vec4(0.10f, 0.16f, 0.24f, 0.6f));
  title(vec2(S.x / 2, S.y * 0.40f), 64);
  ui_.text(vec2(S.x / 2, S.y * 0.40f + ui_.s(86)), "SYMULATOR WŁASNEJ SIECI", Font::SemiBold, 13, theme::textDim, Align::Center);
  float bw = ui_.s(420);
  Rect bar{S.x / 2 - bw / 2, S.y * 0.62f, bw, ui_.s(4)};
  ui_.rect(bar, vec4(1, 1, 1, 0.1f), ui_.s(2));
  ui_.gradient(Rect{bar.x, bar.y, bar.w * progress, bar.h}, theme::accent, vec4(1.0f, 0.55f, 0.2f, 1), ui_.s(2));
  ui_.text(vec2(S.x / 2, bar.y + ui_.s(16)), what, Font::Medium, 14, theme::textDim, Align::Center);
  ui_.end();
  win_.endFrame();
}

void Game::title(vec2 pos, float px) {
  // tytuł z rozstrzelonymi literami, wyśrodkowany w pos.x gdy pos.x > 0 i flaga centrowania
  const std::string t = "OPERATOR";
  float spacing = ui_.s(px * 0.16f);
  float w = 0;
  for (char ch : t) w += ui_.measure(std::string(1, ch), Font::Display, px).x + spacing;
  w -= spacing;
  float x = pos.x - w / 2;
  for (char ch : t) {
    std::string c(1, ch);
    ui_.text(vec2(x, pos.y + ui_.s(3)), c, Font::Display, px, vec4(0, 0, 0, 0.35f));
    ui_.text(vec2(x, pos.y), c, Font::Display, px, vec4(1, 0.97f, 0.92f, 1));
    x += ui_.measure(c, Font::Display, px).x + spacing;
  }
}

// ------------------------------------------------------------------ minimapa

void Game::buildMinimap() {
  int w, h, n;
  uint8_t* d = stbi_load((map_.dir + "/albedo.png").c_str(), &w, &h, &n, 4);
  if (!d) return;
  const int M = 512;
  int f = w / M;
  std::vector<uint8_t> px(M * M * 4);
  for (int y = 0; y < M; y++)
    for (int x = 0; x < M; x++) {
      int acc[3] = {0, 0, 0};
      for (int j = 0; j < f; j++)
        for (int i = 0; i < f; i++)
          for (int c = 0; c < 3; c++) acc[c] += d[((size_t(y * f + j) * w) + x * f + i) * 4 + c];
      for (int c = 0; c < 3; c++) {
        float v = acc[c] / float(f * f) / 255.f;
        v = std::pow(v, 1.1f) * 0.9f;  // nieco ciemniej i bardziej nasycone
        px[(y * M + x) * 4 + c] = uint8_t(std::clamp(v, 0.f, 1.f) * 255);
      }
      px[(y * M + x) * 4 + 3] = 255;
    }
  stbi_image_free(d);
  miniPx_ = std::move(px);
  for (auto& r : map_.roads) minimapRoad(r);
  glCreateTextures(GL_TEXTURE_2D, 1, &minimapTex_);
  glTextureStorage2D(minimapTex_, 4, GL_RGBA8, M, M);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(minimapTex_, 0, 0, 0, M, M, GL_RGBA, GL_UNSIGNED_BYTE, miniPx_.data());
  glGenerateTextureMipmap(minimapTex_);
  glTextureParameteri(minimapTex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTextureParameteri(minimapTex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}

// ------------------------------------------------------------------ logika

void Game::startGame() {
  if (!started_) {
    clock_ = GameClock();
    applyEra(newEra_);
    office_ = officeNext_ = 0;
    applyOffice();
    started_ = true;
    if (map_.base.valid && (opt_.shotPath.empty() || opt_.shotState == "intro")) {
      state_ = State::Intro;
      introT_ = 0;
      overlay_ = Overlay::None;
      mode_ = Mode::Operator;
      return;
    }
    goToBase(true);
  }
  state_ = State::Playing;
  overlay_ = Overlay::None;
  if (mode_ == Mode::Walk) win_.setCursorCaptured(true);
}

void Game::setMode(Mode m) {
  if (m == Mode::Walk) {
    vec3 f = op_.target;
    float yaw = std::atan2(-(f.x - op_.eye.x), -(f.z - op_.eye.z));
    walk_.spawn(wq_, f.x, f.z, yaw);
    win_.setCursorCaptured(true);
  } else {
    win_.setCursorCaptured(false);
    if (mode_ == Mode::Walk) op_.set(walk_.pos, walk_.yaw, 0.55f, 140, false);
  }
  mode_ = m;
}

void Game::update(float dt) {
  if (state_ == State::Playing && overlay_ == Overlay::None) {
    if (win_.pressed(GLFW_KEY_V) && !inVan_ && vanPhase_ == 0) setMode(mode_ == Mode::Walk ? Mode::Operator : Mode::Walk);
    if (win_.pressed(GLFW_KEY_ESCAPE)) {
      if (wiringOpen_) toggleWiring();
      else if (panel_ != Interact::None) closePanel();
      else {
        state_ = State::Paused;
        win_.setCursorCaptured(false);
      }
    }
    if (win_.pressed(GLFW_KEY_F3)) showFps_ = !showFps_;
    if (win_.pressed(GLFW_KEY_H) && mode_ == Mode::Operator) goToBase(false);
    if (mode_ == Mode::Operator) {
      if (win_.pressed(GLFW_KEY_SPACE)) {
        if (clock_.speed == 0) clock_.speed = int(lastSpeed_ ? lastSpeed_ : 1);
        else { lastSpeed_ = float(clock_.speed); clock_.speed = 0; }
      }
      if (win_.pressed(GLFW_KEY_1)) clock_.speed = 1;
      if (win_.pressed(GLFW_KEY_2)) clock_.speed = 2;
      if (win_.pressed(GLFW_KEY_3)) clock_.speed = 3;
      if (win_.pressed(GLFW_KEY_4)) clock_.speed = 4;
    } else if (panel_ == Interact::Computer) {
      win_.setCursorCaptured(false);   // przy komputerze mysz obsługuje pulpit
      win_.setCursorHidden(true);       // rysujemy kursor Windows 98 na monitorze
    } else if (!win_.cursorCaptured() && win_.mousePressed(0) && panel_ != Interact::Rack && !wiringOpen_) {
      win_.setCursorCaptured(true);
    } else {
      updateTools(dt);
    }
    if (mode_ == Mode::Walk) {
      bool zoomKey = win_.down(GLFW_KEY_Z) || (win_.mouseDown(1) && (tool_ == 0 || holdRope_ >= 0 || !carrying_.empty()));
      walk_.zoom += ((zoomKey ? 1.f : 0.f) - walk_.zoom) * (1.f - std::exp(-dt * 10.f));
    }
    { PROF("u: autoSelect"); autoSelectStation(); }   // aktywna stacja = ta, przy której stoi gracz
    { PROF("u: station"); updateStation(dt); }
    updateBiz(dt);
    { PROF("u: coverage"); updateCoverage(); }
    { PROF("u: economy"); dailyEconomy(); }
    autosaveT_ += dt;
    if (autosaveT_ > 60.f) {   // autozapis co minutę
      autosaveT_ = 0;
      saveGame(true);
    }
    { PROF("u: vehicles"); updateVehicles(dt); }
    { PROF("u: sites"); updateSites(dt); }
    { PROF("u: growth"); updateRoads(); updateGrowth(); }
    processDeliveries();
    { PROF("u: market"); updateMarket(); }
    updateBase(dt);
    { PROF("u: tutorial"); updateTutorial(dt); }
    {
      double before = clock_.minutes;
      clock_.update(dt);
      env_.update(clock_.minutes, clock_.minutes - before);
      if (opt_.weather[0] >= 0) {   // test: wymuszona pogoda
        env_.cloud = env_.targetCloud = opt_.weather[0];
        env_.precip = env_.targetPrecip = opt_.weather[1];
        env_.tempOffset = 0;
        env_.temp = opt_.weather[2];
        env_.snowCover = opt_.weather[3];
        env_.wet = opt_.weather[4];
        env_.nextChange = 1e18;
      }
    }
    if (mode_ == Mode::Walk && state_ == State::Playing && win_.pressed(GLFW_KEY_L)) {
      env_.flashlight = !env_.flashlight;
      toast(env_.flashlight ? "Latarka włączona (L)" : "Latarka wyłączona");
    }
  } else if (state_ == State::Paused && overlay_ == Overlay::None && win_.pressed(GLFW_KEY_ESCAPE)) {
    state_ = State::Playing;
    if (mode_ == Mode::Walk) win_.setCursorCaptured(true);
  } else if (overlay_ != Overlay::None && win_.pressed(GLFW_KEY_ESCAPE)) {
    overlay_ = Overlay::None;
    us_.save();
  }

  cam_.aspect = float(win_.width()) / std::max(win_.height(), 1);
  if (introFade_ > 0) introFade_ = std::max(0.f, introFade_ - dt * 0.8f);
  if (state_ == State::Intro) {
    updateIntro(dt);
  } else if (state_ == State::Menu) {
    fly_.update(dt);
    fly_.apply(cam_, map_);
  } else if (mode_ == Mode::Operator) {
    if (state_ == State::Playing && overlay_ == Overlay::None)
      op_.update(win_, map_, cam_, us_.controls, dt, ui_.wantMouse);
    op_.apply(cam_, map_, us_.controls);
  } else {
    if (opt_.walkTest) {
      walk_.forceForward = true;
      static int fr = 0;
      if (fr++ % 20 == 0) core::log("walk-test %d: %.2f %.2f %.2f  door=%d", fr, walk_.pos.x, walk_.pos.y, walk_.pos.z, int(doorOpen_));
    }
    const bool onLadder = climbing_ || bizLadder_ >= 0;
    if (onLadder && state_ == State::Playing && overlay_ == Overlay::None && panel_ == Interact::None) walk_.look(win_, us_.controls);
    if (state_ == State::Playing && overlay_ == Overlay::None && !onLadder && !inVan_ && panel_ != Interact::Computer) {
      static const bool dbg = std::getenv("ROOF_DEBUG") != nullptr;   // diagnostyka cofania: ROOF_DEBUG=1 ./build/operator --load
      vec3 p0 = walk_.pos;
      static const float slowDt = std::getenv("SLOW_DT") ? float(std::atof(std::getenv("SLOW_DT"))) : 0.f;   // test: niski FPS
      walk_.update(win_, wq_, us_.controls, slowDt > 0 ? slowDt : dt);
      vec3 p1 = walk_.pos;
      pushOutOfVehicles();
      vec3 p2 = walk_.pos;
      pushOutOfGates();
      vec3 p3 = walk_.pos;
      keepOnRoof();
      vec3 p4 = walk_.pos;
      if (dbg) {
        static vec3 last = p0;
        float jump = glm::length(vec2(p0.x - last.x, p0.z - last.z));   // ruch poza tym blokiem (stacja, kable, drabina…)
        auto mv = [](vec3 a, vec3 b) { return glm::length(vec2(b.x - a.x, b.z - a.z)); };
        if (jump > 0.15f || walk_.dbgRevert || glm::length(walk_.dbgCollide) > 0.05f || mv(p1, p2) > 0.01f || mv(p2, p3) > 0.01f || mv(p3, p4) > 0.01f ||
            frameNo_ % 60 == 0)
          LOG("dbg: poz %.2f %.2f %.2f, skok z poprz. klatki %.2f, próg %d, kolizja %.2f, auto %.2f, brama %.2f, dach %.2f, aktywna %d, grunt %.2f, kabel %d, wspina %d",
              p4.x, p4.y, p4.z, jump, walk_.dbgRevert, glm::length(walk_.dbgCollide), mv(p1, p2), mv(p2, p3), mv(p3, p4), activeStation_,
              wq_.groundHeight(p4.x, p4.z, p4.y), holdRope_, int(climbing_));
        last = p4;
      }
    }
    walk_.apply(cam_, us_.controls);
    vanCamera();
  }
  static const char* linkCam = std::getenv("LINK_CAM");   // test (z --slot): kable radiolinii – stacja (−1 baza),ujęcie (0 antena od wieży, 1 drabinka, 2 szafa, 3 antena z boku, ≥10 kąt wokół anteny w °),nr łącza
  if (linkCam && state_ == State::Playing) {
    int st = -1, view = 0, k = 0;
    std::sscanf(linkCam, "%d,%d,%d", &st, &view, &k);
    if (frameNo_ == 10 && st != activeStation_) activateStation(st, true);
    if (frameNo_ >= 10 && st == activeStation_) {   // gracz przy szafie – inaczej gra przełączy na najbliższą stację
      const auto& G = map_.base.station;
      vec3 q = G.cabFront + (G.cabFront - G.cabPos) * 0.8f;
      walk_.pos = vec3(q.x, wq_.groundHeight(q.x, q.z, G.cabPos.y + 1.5f), q.z);
    }
    cabOpen_ = true;
    std::vector<LinkEnd> es;
    for (auto& L : linkEnds())
      if (L.station == st) es.push_back(L);
    if (frameNo_ == 30 && size_t(st + 1) < linkRopes_.size())
      for (auto& r : linkRopes_[size_t(st + 1)]) {
        float len = 0;
        for (size_t i = 1; i < r.p.size(); i++) len += glm::length(r.p[i] - r.p[i - 1]);
        LOG("kabel radiolinii: stacja %d, typ %d, %.1f m, od y %.1f do y %.1f", st, r.type, len, r.p.front().y, r.p.back().y);
      }
    if (frameNo_ == 30) {   // test: czy radiolinie nie wchodzą w anteny, RRU, sprzęt najemców i siebie nawzajem (wszystkie stacje)
      std::vector<std::pair<std::string, mat4>> all;
      stationModels(all), siteModels(all), tenantModels(all);
      struct Obb { vec3 c, a[3], h; };
      auto obb = [&](const std::string& proto, const mat4& m, int part) {   // part: 0 całość, 1 rura uchwytu, 2 antena z ODU
        vec3 lo = map_.meshes.at(proto).bmin, hi = map_.meshes.at(proto).bmax;
        if (part == 1) lo = vec3(-0.06f, lo.y, -0.06f), hi = vec3(0.06f, hi.y, 0.06f);
        if (part == 2) {
          const bool big = hi.y > 0.65f && hi.z > 0.7f;
          const float R = big ? 0.6455f : 0.33f;
          lo.y = -R, hi.y = R;
          (hi.x > -lo.x ? lo.x : hi.x) *= big ? 1.f : 0.2f;
        }
        Obb o;
        o.c = vec3(m * vec4((lo + hi) * 0.5f, 1)), o.h = (hi - lo) * 0.5f;
        for (int i = 0; i < 3; i++) o.h[i] *= glm::length(vec3(m[i])), o.a[i] = glm::normalize(vec3(m[i]));
        return o;
      };
      auto hit = [](const Obb& A, const Obb& B) {   // osie rozdzielające
        auto sep = [&](vec3 n) {
          if (glm::length(n) < 1e-3f) return false;
          n = glm::normalize(n);
          float r = 0;
          for (int i = 0; i < 3; i++) r += A.h[i] * std::abs(glm::dot(A.a[i], n)) + B.h[i] * std::abs(glm::dot(B.a[i], n));
          return std::abs(glm::dot(A.c - B.c, n)) > r - 0.005f;
        };
        for (int i = 0; i < 3; i++) {
          if (sep(A.a[i]) || sep(B.a[i])) return false;
          for (int j = 0; j < 3; j++)
            if (sep(glm::cross(A.a[i], B.a[j]))) return false;
        }
        return true;
      };
      auto is = [](const std::string& s, const char* q) { return s.rfind(q, 0) == 0; };
      int n = 0, bad = 0, par = 0, wzor = 0;   // wzor – próba kontrolna: rura i antena tego samego modelu muszą się stykać
      for (size_t i = 0; i < all.size(); i++) {
        if (!is(all[i].first, "rl_") || is(all[i].first, "rl_arm") || !map_.meshes.count(all[i].first)) continue;
        n++, wzor += hit(obb(all[i].first, all[i].second, 1), obb(all[i].first, all[i].second, 2));
        for (size_t j = 0; j < all.size(); j++) {
          const std::string& q = all[j].first;
          const bool rl = is(q, "rl_") && !is(q, "rl_arm");
          if (j == i || (rl && j < i) || !(rl || is(q, "ant_") || is(q, "rru_") || is(q, "aau_") || is(q, "mount_pipe")) || !map_.meshes.count(q)) continue;
          if (glm::length(vec3(all[i].second[3]) - vec3(all[j].second[3])) > 6.f) continue;
          par++;
          bool h = false;
          for (int a = 1; a <= 2; a++)
            for (int b = rl ? 1 : 0; b <= (rl ? 2 : 0); b++) h |= hit(obb(all[i].first, all[i].second, a), obb(q, all[j].second, b));
          if (h) bad++, LOG("KOLIZJA radiolinii: %s (%.1f %.1f %.1f) z %s (%.1f %.1f %.1f)", all[i].first.c_str(), all[i].second[3].x, all[i].second[3].y, all[i].second[3].z, q.c_str(), all[j].second[3].x, all[j].second[3].y, all[j].second[3].z);
        }
      }
      LOG("radiolinie: sprawdzono %d końców (próba kontrolna %d), %d par w pobliżu, kolizji %d", n, wzor, par, bad);
    }
    if (!es.empty()) {
      const LinkEnd& L = es[size_t(k) % es.size()];
      const auto& S = map_.base.station;
      const vec3 back = -glm::normalize(vec3(L.m[2])), rt = glm::normalize(vec3(L.m[0]));
      vec3 eye = L.p + back * 0.6f + rt * 2.6f + vec3(0, 0.4f, 0), at = L.p + vec3(0, -0.35f, 0);
      if (view == 1) {
        const vec3 lo = S.cableRoute[4], c = S.cabPos;
        const vec3 d = glm::normalize(vec3(c.x - lo.x, 0, c.z - lo.z));
        eye = c + d * 4.f + vec3(-d.z, 0, d.x) * 3.5f + vec3(0, 3.4f, 0);
        at = glm::mix(lo, c, 0.4f) + vec3(0, 1.6f, 0);
      } else if (view == 3) {   // od strony anteny, z boku
        eye = L.p - rt * 2.6f + back * 0.9f + vec3(0, 0.6f, 0);
        at = L.p + vec3(0, -0.6f, 0) + back * 0.3f;
      } else if (view == 2) {
        const vec3 f = glm::normalize(vec3(S.cabFront.x - S.cabPos.x, 0, S.cabFront.z - S.cabPos.z));
        at = S.ddf.front().pos + vec3(0, -0.05f, 0);
        eye = at + f * 0.75f + vec3(0, 0.12f, 0);
      }
      if (view >= 10) {   // dowolny kąt wokół rury (° od tyłu anteny, w stronę +X modelu), ujęcie z 1,9 m
        const float g = glm::radians(float(view));
        eye = L.p + (back * std::cos(g) + rt * std::sin(g)) * 1.9f + vec3(0, 0.45f, 0);
        at = L.p + vec3(0, -0.1f, 0);
      }
      const vec3 f = glm::normalize(at - eye);
      cam_.position = eye;
      cam_.yaw = std::atan2(-f.x, -f.z);
      cam_.pitch = std::asin(f.y);
    }
  }
  static const char* portCam = std::getenv("PORT_CAM");   // test: zbliżenie na gniazdo – stacja (−1 baza),gniazdo,odległość,kąt wokół (°),wysokość kamery
  if (portCam && state_ == State::Playing) {
    int st = -1;
    char key[64] = "ant1.lb1";
    float d = 0.5f, az = 0, hc = -0.12f;
    std::sscanf(portCam, "%d,%63[^,],%f,%f,%f", &st, key, &d, &az, &hc);
    if (frameNo_ == 10 && st != activeStation_) activateStation(st, true);
    if (frameNo_ >= 10) {
      const auto& G = map_.base.station;
      vec3 q = G.cabFront + (G.cabFront - G.cabPos) * 0.8f;
      walk_.pos = vec3(q.x, wq_.groundHeight(q.x, q.z, G.cabPos.y + 1.5f), q.z);
    }
    vec3 pw;
    const std::string dev = std::string(key).substr(0, std::string(key).find('.'));
    mat4 M(1);
    bool ok = false;
    if (int si = slotOf(dev); si >= 0 && portWorld(key, pw)) M = slotMatrix(si), ok = true;
    if (std::string(key).rfind("tenant", 0) == 0) {   // tenant<nr>: pierwszy sektor najemcy
      const Tenant& t = tenants_[size_t(std::atoi(key + 6)) % tenants_.size()];
      if (const Site* ts = findSite(t.site)) M = tenantAnt(tenantRig(t, *ts, map_.base.station.towers.at(ts->tower)), 0), pw = vec3(M * vec4(0, -0.05f, 0.1f, 1)), ok = true;
    }
    if (ok) {
      const float a = glm::radians(az);
      cam_.position = pw + glm::normalize(vec3(M[2])) * (std::cos(a) * d) + glm::normalize(vec3(M[0])) * (std::sin(a) * d) + vec3(0, hc, 0);
      const vec3 f = glm::normalize(pw - cam_.position);
      cam_.yaw = std::atan2(-f.x, -f.z);
      cam_.pitch = std::asin(f.y);
    }
  }
  static const char* lookAt = std::getenv("LOOK_AT");   // test: patrz na punkt x,y,z z odległości d, kąt az (°), wysokość kamery nad punktem h; y < −900 = nad gruntem o y + 1000
  if (lookAt && state_ == State::Playing) {
    vec3 q(0);
    float d = 8, az = 0, h = 2;
    std::sscanf(lookAt, "%f,%f,%f,%f,%f,%f", &q.x, &q.y, &q.z, &d, &az, &h);
    if (q.y < -900.f) q.y = map_.heightAt(q.x, q.z) + q.y + 1000.f;
    const float a = glm::radians(az);
    cam_.position = q + vec3(std::sin(a) * d, h, std::cos(a) * d);
    const vec3 v = glm::normalize(q - cam_.position);
    cam_.yaw = std::atan2(-v.x, -v.z);
    cam_.pitch = std::asin(v.y);
  }
  static const char* towerCam = std::getenv("TOWER_CAM");   // test: ujęcie na pierwszą stację – odległość,azymut,wysokość kamery,wysokość celu
  if (towerCam && !sites_.empty()) {
    float d = 40, az = 0, hc = 2, ht = 20;
    std::sscanf(towerCam, "%f,%f,%f,%f", &d, &az, &hc, &ht);
    az = glm::radians(az) + sites_[0].rot;
    cam_.position = sites_[0].pos + vec3(std::sin(az) * d, hc, std::cos(az) * d);
    vec3 v = glm::normalize(sites_[0].pos + vec3(0, ht, 0) - cam_.position);
    cam_.yaw = std::atan2(-v.x, -v.z);
    cam_.pitch = std::asin(v.y);
  }
  fiberTest();
  ftthTest();
  bizTest();
  cam_.update();
  cursorValid_ = false;
  if (state_ == State::Playing && mode_ == Mode::Operator && !ui_.wantMouse)
    cursorValid_ = op_.pick(cam_, map_, win_.mouse(), vec2(win_.width(), win_.height()), cursorHit_);
}

// Automatyczna rozdzielczość: co ok. sekundę patrzymy na średni czas klatki. Poniżej ~38 FPS schodzimy o stopień
// (do 60%), powyżej ~55 FPS próbujemy wrócić. Stopień, na którym brakło FPS, jest na jakiś czas zablokowany,
// żeby obraz nie skakał tam i z powrotem; a gdy zmniejszenie nic nie dało (hamuje procesor), cofamy je.
void Game::autoResolution() {
  static const bool test = std::getenv("AUTO_RES") != nullptr;
  if (!us_.gfx.autoScale || (!opt_.shotPath.empty() && !test)) return;
  double now = core::now(), d = now - arLast_;
  arLast_ = now;
  if (d <= 0 || d > 0.25 || state_ == State::Menu) return;   // wczytywanie, przestój, menu
  arSum_ += d;
  arN_++;
  if (arWarm_ > 0) {   // tuż po zmianie: bufory dopiero się tworzą
    arWarm_ -= d;
    arSum_ = 0;
    arN_ = 0;
    return;
  }
  if (arSum_ < 1.0 || arN_ < 8) return;
  const float ms = float(arSum_ / arN_ * 1000.0);
  arSum_ = 0;
  arN_ = 0;
  float& s = renderer_.dynScale;
  arHigh_ = ms > 26.f ? arHigh_ + 1 : 0;   // ile sekund z rzędu za wolno / z zapasem
  arLow_ = ms < 18.2f ? arLow_ + 1 : 0;
  auto set = [&](float v) {
    arHigh_ = arLow_ = 0;
    s = v;
    arWarm_ = 0.4;
  };
  if (arBefore_ > 0) {   // ocena ostatniego zmniejszenia
    bool useless = ms > arBefore_ * 0.96f;
    arBefore_ = 0;
    if (useless) {
      set(std::min(1.f, s + 0.1f));
      arNoDown_ = now + 120;
      return;
    }
  }
  if (arHigh_ >= 2 && s > 0.61f && now > arNoDown_) {
    arHold_ = std::abs(arBad_ - s) < 0.05f ? std::min(arHold_ * 2, 600.0) : 60.0;   // ta sama rozdzielczość znów za ciężka: dłuższa przerwa
    arBad_ = s;
    arBadUntil_ = now + arHold_;
    arBefore_ = ms;
    set(s - 0.1f);
  } else if (arLow_ >= 5 && s < 0.99f && (s + 0.1f < arBad_ - 0.05f || now > arBadUntil_)) {
    set(std::min(1.f, s + 0.1f));
  }
}

void Game::frame(float dt) {
  PROF("klatka razem");
  if (prof::on() && !std::getenv("BENCH") && frameNo_ > 0 && frameNo_ % 300 == 0) {
    std::string o;
    for (auto& [k, v] : prof::acc()) {
      char b[96];
      std::snprintf(b, sizeof(b), "%s %.2f ms, ", k.c_str(), v / 300.0 * 1000.0);
      o += b;
    }
    LOG("prof: %s", o.c_str());
    prof::acc().clear();
  }
  {
    PROF("update");
    update(dt);
  }
  autoResolution();
  renderer_.resize(win_.width(), win_.height());
  RenderParams p;
  p.time = float(core::now());
  p.env = env_.params(clock_.minutes);
  if (mode_ != Mode::Walk) p.env.flashlight = 0;
  if (map_.base.valid) {
    if (signName_ != opName_) buildOfficeSign();
    officeLight(p);
  }
  updateFiber();
  p.holes = fiberHoles();
  p.fibMesh = &fibMesh_;
  p.fibRev = fibRev_;
  {
    PROF("kable (siatka)");
    buildRopeMesh();
    p.ropeMesh = &ropeMesh_;
    p.ropeRev = ropeRev_;
    p.ropeLive = &ropeLive_;
    p.ropeWipe = &ropeWipe_;
  }
  {
    PROF("modele stacji");
    stationModels(p.models);
    siteModels(p.models);
    rivalModels(p.models);
    tenantModels(p.models);
    staffModels(p.models);
    fiberModels(p.models);
    officeModels(p.models);
    // dokładne modele radii, anten i radiolinii (assets/radia, anteny, radiolinie) z daleka zastępuje uproszczona wersja „_l”
    const vec3 eye(glm::inverse(cam_.view)[3]);
    static const float lodAt = std::getenv("RADIO_LOD") ? float(std::atof(std::getenv("RADIO_LOD"))) : 12.f;   // test: odległość zmiany modelu
    for (auto& [proto, m] : p.models)
      if ((proto.compare(0, 4, "rru_") == 0 || proto.compare(0, 4, "ant_") == 0 || proto.compare(0, 4, "aau_") == 0 || proto.compare(0, 3, "rl_") == 0) && glm::length(vec3(m[3]) - eye) > lodAt && map_.meshes.count(proto + "_l")) proto += "_l";
  }
  if (mode_ == Mode::Walk && tool_ == 1 && aimValid_ && state_ == State::Playing)
    p.cursor = vec4(aimHit_.x, aimHit_.z, 0.45f, 0.8f);
  if (state_ != State::Menu && state_ != State::Intro && mode_ == Mode::Walk && tool_ == 1 && holdRope_ < 0 && carrying_.empty()) {
    p.viewModel = true;
    p.viewModelProto = "tool_shovel";
    p.viewModelMatrix = viewModelMatrix();
  }
  if (bizToolModel(p.viewModelProto, p.viewModelMatrix)) p.viewModel = true;   // wiertarka / klucz przy montażu radiolinii
  if (cursorValid_) p.cursor = vec4(cursorHit_.x, cursorHit_.z, std::max(op_.distance * 0.012f, 1.5f), 1);
  p.grid = (state_ != State::Menu && mode_ == Mode::Operator && op_.distance < 1500) ? 1.f : 0.f;
  {
    PROF("render (CPU)");
    renderer_.render(cam_, p);
  }
  if (prof::on()) {
    PROF("GPU (glFinish)");
    glFinish();
  }
  if (panel_ == Interact::Computer && !pcPreview_.empty()) {   // podgląd modelu z katalogu (obracany)
    pcPreviewYaw_ += dt * 0.55f;
    renderer_.renderPreview(pcPreview_, pcPreviewYaw_, 0.22f);
  }
  if (const char* pd = std::getenv("PREVIEW_DUMP"); pd && frameNo_ == opt_.shotFrames - 2) {
    // test: same podglądy modeli do plików (PREVIEW_DUMP=proto1,proto2,…; zapis obok zrzutu)
    std::string list = pd;
    size_t a = 0;
    int idx = 0;
    while (a < list.size()) {
      size_t b = list.find(',', a);
      std::string proto = list.substr(a, b == std::string::npos ? std::string::npos : b - a);
      a = b == std::string::npos ? list.size() : b + 1;
      for (int v = 0; v < 2; v++) {
        renderer_.renderPreview(proto, 0.6f + v * 2.2f, v ? 0.05f : 0.3f);
        std::vector<uint8_t> px(768 * 768 * 4);
        glGetTextureImage(renderer_.previewTexture(), 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(px.size()), px.data());
        std::string fn = opt_.shotPath.substr(0, opt_.shotPath.size() - 4) + "_pv" + std::to_string(idx) + char('a' + v) + ".png";
        stbi_flip_vertically_on_write(0);
        stbi_write_png(fn.c_str(), 768, 768, 4, px.data(), 768 * 4);
      }
      idx++;
    }
  }
  {
    PROF("finalize");
    renderer_.finalize(win_.width(), win_.height());
  }
  {
    PROF("UI");
    drawUI(dt);
  }
}

// ------------------------------------------------------------------ UI

void Game::drawUI(float dt) {
  ui_.begin(win_, renderer_.blurredScene(), dt);
  if (state_ == State::Menu && (menuSaves_.empty() || frameNo_ % 60 == 0)) menuSaves_ = saveFiles();
  const vec2 mouseAt = ui_.mouse;
  if (overlay_ != Overlay::None) ui_.mouse = vec2(-1e5f);   // pod otwartym oknem nic się nie klika
  if (state_ == State::Menu) drawMainMenu();
  else if (state_ == State::Intro) drawIntro();
  else {
    drawTownLabels();
    drawHud();
    if (state_ == State::Paused) drawPause();
  }
  ui_.mouse = mouseAt;
  if (overlay_ == Overlay::Settings) drawSettings();
  if (state_ != State::Menu && state_ != State::Intro && overlay_ == Overlay::None) drawTutorial();
  if (wiringOpen_ && state_ == State::Playing && overlay_ == Overlay::None) drawWiring();
  if (panel_ == Interact::Computer && state_ != State::Menu && state_ != State::Intro && overlay_ == Overlay::None) {
    drawComputer();
    drawComputerCursor();
  }
  if (overlay_ == Overlay::About) drawAbout();
  if (overlay_ == Overlay::NewGame) drawNewGame();
  if (overlay_ == Overlay::Saves) drawSaves();
  if (introFade_ > 0) ui_.rect(Rect{0, 0, ui_.size.x, ui_.size.y}, vec4(0, 0, 0, std::min(introFade_, 1.f)));
  ui_.end();
}

// ------------------------------------------------------------------ baza: brama, łopata, komputer, kopanie

void Game::toast(const std::string& t) {
  toast_ = t;
  toastT_ = 3.5f;
}

void Game::updateBase(float dt) {
  if (!map_.base.valid) return;
  // animacja bramy uchylnej
  float tgt = doorOpen_ ? 1.f : 0.f;
  doorT_ += std::clamp(tgt - doorT_, -dt * 0.9f, dt * 0.9f);
  float e = doorT_ * doorT_ * (3 - 2 * doorT_);
  float pitch = -1.42f * e;
  if (std::abs(pitch - lastPitch_) > 1e-4f) {
    renderer_.objects.setInstancePitch("base_garage_door", pitch);
    lastPitch_ = pitch;
  }
  wq_.setDoorOpen(doorT_ > 0.7f);
  updateOffice(dt);
  if (toastT_ > 0) toastT_ -= dt;
  // drzwi szafy (zawias po lewej, otwierają się na zewnątrz)
  rackT_ += std::clamp((rackOpen_ ? 1.f : 0.f) - rackT_, -dt * 1.6f, dt * 1.6f);
  float re = rackT_ * rackT_ * (3 - 2 * rackT_);
  float rrot = map_.base.rotation - 1.75f * re;
  if (std::abs(rrot - lastRackRot_) > 1e-4f) {
    renderer_.objects.setInstanceRot("rack_door", rrot);
    lastRackRot_ = rrot;
  }
  bool online = computeNetwork().office;
  if (online && !officeWasOnline_) toast("Biuro ma internet! Komputer połączony przez " + map_.base.provider);
  officeWasOnline_ = online;
  bool ready = stationState().ready;
  if (ready && !stationWasReady_) toast(computeNetwork().onAir > 0 ? "Stacja bazowa: zasilanie i transmisja działają" : "Stacja bazowa gotowa: zasilanie i transmisja działają. Teraz RRU i anteny na wieżę!");
  stationWasReady_ = ready;

  target_ = Interact::None;
  if (mode_ != Mode::Walk || state_ != State::Playing) {
    panel_ = Interact::None;
    return;
  }
  vec3 eye = cam_.position, f = cam_.forward();
  struct Cand { Interact k; vec3 p; float range; };
  std::vector<Cand> cands = {
      {Interact::Door, map_.base.door - vec3(0, 0.9f, 0), 3.2f},
      {Interact::Computer, map_.base.computer, 2.4f},
      {Interact::Rack, map_.base.rack, 2.6f},
  };
  if (!hasShovel_) cands.push_back({Interact::Shovel, map_.base.shovel, 2.4f});
  float best = 0.9f;
  for (auto& c : cands) {
    vec3 d = c.p - eye;
    float dist = glm::length(d);
    if (dist > c.range) continue;
    float al = glm::dot(d / dist, f);
    if (al > best) {
      best = al;
      target_ = c.k;
    }
  }
  if (panel_ != Interact::None) {
    vec3 pp = panel_ == Interact::Computer ? map_.base.computer : map_.base.rack;
    if (glm::length(pp - (walk_.pos + vec3(0, 1.6f, 0))) > 4.f || win_.pressed(GLFW_KEY_E)) closePanel();
    return;
  }
  if (win_.pressed(GLFW_KEY_E) && !stationUsedE_ && saim_ == SAim::None && !inVan_ && vanPhase_ == 0 && vanAim_ == 0) {
    switch (target_) {
      case Interact::Door:
        doorOpen_ = !doorOpen_;
        audio::play(doorOpen_ ? "garage_open" : "garage_close", 0.9f, 1.f, &map_.base.door);
        break;
      case Interact::Shovel:
        hasShovel_ = true;
        tool_ = 1;
        renderer_.objects.setInstanceScale("tool_shovel", 0.f);
        toast("Masz łopatę. Kliknij LPM, aby kopać  ·  1 – ręce, 2 – łopata");
        break;
      case Interact::Computer:
        panel_ = target_;
        win_.setCursorCaptured(false);   // zamówienia sprzętu – klikanie myszą
        break;
      case Interact::Rack:
        rackOpen_ = !rackOpen_;
        audio::play("rack_door", 0.7f, 1.f, &map_.base.rack);
        break;
      default:
        break;
    }
  }
}

bool Game::aimDig(vec3& hit, std::string& why) const {
  vec3 o = cam_.position, d = cam_.forward();
  // celujemy także w dno istniejącego wykopu
  float best = 1e9f;
  bool found = false;
  for (float t = 0.3f; t < 4.0f; t += 0.05f) {
    vec3 p = o + d * t;
    float g = wq_.groundHeight(p.x, p.z, -1e9f);
    bool inHole = false;
    for (auto& h : holes_)
      if (segDist(vec2(p.x, p.z), h.a, h.b) < h.radius) inHole = true;
    if (!inHole) g = map_.heightAt(p.x, p.z);
    if (p.y <= g) {
      hit = vec3(p.x, g, p.z);
      found = true;
      best = t;
      break;
    }
  }
  (void)best;
  if (!found) { why = "Za daleko – podejdź bliżej"; return false; }
  bool onRoad;
  wq_.roadHeight(hit.x, hit.z, onRoad);
  vec3 g = map_.base.garage;
  vec2 dg(hit.x - g.x, hit.z - g.z);
  float c = std::cos(map_.base.rotation), s = std::sin(map_.base.rotation);
  vec2 l(dg.x * c - dg.y * s, dg.x * s + dg.y * c);
  if (onRoad) { why = "Nie da się kopać w asfalcie"; return false; }
  if (std::abs(l.x) < 1.7f && std::abs(l.y) < 2.9f) { why = "W garażu jest betonowa posadzka"; return false; }
  {
    const vec4 q = officeRect(office_);
    if (office_ > 0 && l.x > q.x - 0.4f && l.x < q.z + 0.4f && -l.y > q.y - 2.8f && -l.y < q.w + 0.2f) { why = "Pod biurem jest beton i kostka"; return false; }
    if (officeNext_ > 0 && l.x > -5.5f && l.x < -0.6f && -l.y > -11.8f && -l.y < 3.f) { why = "Tu trwa budowa"; return false; }
  }
  for (auto& st : sites_) {   // plac stacji: utwardzony żwir na geowłókninie
    float h = fenceSize(st.tower) * 0.5f;
    if (h <= 0 || clock_.minutes < st.buildStart + (st.buildEnd - st.buildStart) * 0.5) continue;
    float cc = std::cos(st.rot), ss = std::sin(st.rot);
    vec2 d(hit.x - st.pos.x, hit.z - st.pos.z);
    if (std::abs(d.x * cc - d.y * ss) < h + 0.2f && std::abs(d.x * ss + d.y * cc) < h + 0.2f) {
      why = "Plac stacji jest utwardzony żwirem – kop poza ogrodzeniem";
      return false;
    }
  }
  for (float lv : map_.waterLevels)
    if (map_.heightAt(hit.x, hit.z) < lv + 0.3f) { why = "Tu jest za mokro, żeby kopać"; return false; }
  return true;
}

void Game::applyDig(vec3 hit, bool fill) {
  vec2 hp(hit.x, hit.z);
  vec3 f = cam_.forward();
  vec2 fwd = glm::normalize(vec2(f.x, f.z) + vec2(1e-5f, 0));
  vec2 right(-fwd.y, fwd.x);
  // wykop pod celownikiem
  int under = -1;
  float bestD = 1e9f;
  for (int i = 0; i < int(holes_.size()); i++) {
    float d = segDist(hp, holes_[i].a, holes_[i].b);
    if (d < holes_[i].radius + 0.15f && d < bestD) { bestD = d; under = i; }
  }
  if (fill) {
    if (under < 0) { toast("Tu nie ma czego zasypywać"); return; }
    Hole& h = holes_[under];
    h.depth -= 0.25f;
    h.moundH = std::max(0.f, h.moundH - 0.06f);
    int nb = buryRopes(h, true);
    if (nb > 0) {
      bool all = h.depth <= 0.05f;
      toast(all ? "Kabel zakopany" : "Kabel przysypany – zasyp do końca, żeby go zakopać");
    }
    if (h.depth <= 0.05f) holes_.erase(holes_.begin() + under);
    return;
  }
  if (under >= 0) {
    Hole& h = holes_[under];
    if (h.depth >= 1.6f) { toast("Wystarczająco głęboko (1,6 m)"); return; }
    h.depth = std::min(h.depth + 0.25f, 1.6f);
    h.moundH += 0.05f;
    if (buryRopes(h, false) > 0) toast("Odkopano kabel");
    h.moundR = 0.3f + h.depth * 0.35f + glm::length(h.b - h.a) * 0.25f;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "Głębokość: %.2f m", h.depth);
    toast(buf);
    return;
  }
  // przedłużenie rowu: nowy odcinek od najbliższego końca istniejącego wykopu
  int from = -1;
  vec2 start{0};
  float bestE = 1.35f;
  for (int i = 0; i < int(holes_.size()); i++)
    for (vec2 e : {holes_[i].a, holes_[i].b}) {
      float d = glm::length(e - hp);
      if (d < bestE) { bestE = d; from = i; start = e; }
    }
  Hole h;
  h.radius = 0.42f;
  h.depth = 0.3f;
  if (from >= 0) {
    h.a = start;
    h.b = hp;
    h.depth = std::max(0.3f, holes_[from].depth * 0.6f);
  } else {
    h.a = h.b = hp;
  }
  vec2 mid = (h.a + h.b) * 0.5f;
  vec2 axis = glm::length(h.b - h.a) > 0.05f ? glm::normalize(h.b - h.a) : fwd;
  vec2 side(-axis.y, axis.x);
  if (glm::dot(side, right) < 0) side = -side;
  h.mound = mid + side * (h.radius + 0.6f);
  h.moundH = 0.1f + h.depth * 0.2f;
  h.moundR = 0.35f + glm::length(h.b - h.a) * 0.3f;
  if (holes_.size() >= 128) holes_.erase(holes_.begin());
  holes_.push_back(h);
  if (buryRopes(h, false) > 0) toast("Odkopano kabel");
}

void Game::updateTools(float dt) {
  if (mode_ != Mode::Walk || state_ != State::Playing) return;
  if (panel_ != Interact::None) return;
  if (win_.pressed(GLFW_KEY_1)) tool_ = 0;
  if (win_.pressed(GLFW_KEY_2)) {
    if (hasShovel_) tool_ = 1;
    else toast("Nie masz jeszcze łopaty – stoi w garażu przy ścianie");
  }
  if (hasShovel_ && win_.scroll() != 0 && saim_ != SAim::Installed && bizDo_ != 3) tool_ = 1 - tool_;
  aimValid_ = false;
  if (tool_ == 1) {
    std::string why;
    aimValid_ = aimDig(aimHit_, why);
    aimWhy_ = why;
  }
  if (swing_ >= 0) {
    swing_ += dt / 0.7f;
    if (!digApplied_ && swing_ > 0.48f) {
      digApplied_ = true;
      applyDig(digPoint_, swingFill_);
      audio::play("dig", 0.8f, 1.f, &digPoint_);
    }
    if (swing_ >= 1.f) swing_ = -1;
  }
  bool dig = win_.mouseDown(0), fill = win_.mouseDown(1) && !win_.down(GLFW_KEY_Z);
  if (tool_ == 1 && holdRope_ < 0 && carrying_.empty() && swing_ < 0 && win_.cursorCaptured() && (dig || fill)) {
    if (!aimValid_) {
      if (win_.mousePressed(0) || win_.mousePressed(1)) toast(aimWhy_);
      return;
    }
    digPoint_ = aimHit_;
    swingFill_ = fill && !dig;
    swing_ = 0;
    digApplied_ = false;
  }
}

mat4 Game::viewModelMatrix() const {
  mat4 inv = glm::inverse(cam_.view);
  float s = swing_ < 0 ? 0.f : swing_;
  // zamach: uniesienie, wbicie, powrót
  float lift = s < 0.3f ? s / 0.3f : 0.f;
  float thrust = s >= 0.3f && s < 0.6f ? (s - 0.3f) / 0.3f : (s >= 0.6f ? 1.f - (s - 0.6f) / 0.4f : 0.f);
  float bob = std::sin(walk_.bob * 2) * 0.012f * std::min(glm::length(vec2(walk_.vel.x, walk_.vel.z)) / 3.6f, 1.5f);
  // ostrze z przodu po prawej, trzonek schodzi w prawy dolny róg (do dłoni)
  vec3 blade(0.16f, -0.32f + 0.14f * lift - 0.34f * thrust + bob, -1.10f + 0.06f * lift - 0.25f * thrust);
  vec3 hand(0.44f, -0.26f + 0.10f * lift - 0.06f * thrust + bob, -0.32f - 0.08f * thrust);
  vec3 Y = glm::normalize(hand - blade);
  vec3 X = glm::normalize(vec3(1, 0, 0) - Y * Y.x);
  vec3 Z = glm::cross(X, Y);
  mat4 basis(vec4(X, 0), vec4(Y, 0), vec4(Z, 0), vec4(blade, 1));
  return inv * basis;
}

void Game::drawToast() {
  vec2 S = ui_.size;
  if (toastT_ > 0 && !toast_.empty()) {
    float a = std::min(1.f, toastT_ / 0.5f);
    vec2 m = ui_.measure(toast_, Font::Medium, 14);
    Rect r{S.x / 2 - (m.x + ui_.s(40)) / 2, ui_.s(88), m.x + ui_.s(40), ui_.s(38)};
    ui_.glass(r, ui_.s(10), vec4(0.06f, 0.08f, 0.11f, 0.75f * a), vec4(0.03f, 0.04f, 0.06f, 0.85f * a));
    ui_.text(vec2(r.x + r.w / 2, r.y + (r.h - m.y) / 2), toast_, Font::Medium, 14, vec4(1, 1, 1, a), Align::Center);
  }
}

void Game::drawWalkHud() {
  vec2 S = ui_.size;
  // podpowiedź interakcji
  std::string label;
  Icon ic = Icon::Hand;
  switch (target_) {
    case Interact::Door: label = doorOpen_ ? "Zamknij bramę" : "Otwórz bramę"; ic = Icon::DoorOpen; break;
    case Interact::Shovel: label = "Podnieś łopatę"; ic = Icon::Shovel; break;
    case Interact::Computer: label = "Komputer"; ic = Icon::Monitor; break;
    case Interact::Rack: label = rackOpen_ ? "Zamknij szafę" : "Otwórz szafę"; ic = Icon::Server; break;
    default: break;
  }
  if (saim_ != SAim::None) {
    label.clear();
    std::string portName;
    for (auto& [k, n] : allPorts())
      if (k == saimKey_) portName = n;
    const DeviceDef* dd = deviceDef(saimKey_);
    switch (saim_) {
      case SAim::Port: label = (holdRope_ >= 0 ? "Wepnij: " : "Wypnij kabel: ") + portName; ic = Icon::Route; break;
      case SAim::FreeEnd: label = "Chwyć koniec kabla"; ic = Icon::Hand; break;
      case SAim::Drum:
        label = saimKey_ == "ac" ? "Przewód 230 V z bębna (45 m)" : saimKey_ == "fiber" ? "Światłowód CPRI z bębna (80 m)"
              : saimKey_ == "dc" ? "Kabel zasilający RRU −48 V z bębna (80 m)" : "Kabel ziemny z bębna (90 m)";
        for (auto& r : ropes_)
          if (r.b.att == 3 && ((saimKey_ == "ac" && r.type == 3) || (saimKey_ == "fiber" && r.type == 4) || (saimKey_ == "dc" && r.type == 6) || (saimKey_ == "data" && r.type == 1)))
            label = "Odetnij kabel od bębna";
        ic = Icon::Route;
        break;
      case SAim::Hoist: label = carrying_.empty() ? std::string("Odczep z haka: ") + (dd ? dd->name : saimKey_) : "Zaczep karton na haku wciągarki"; ic = Icon::Hand; break;
      case SAim::Winch: label = saimKey_ == "down" ? "Pociągnij linę – opuść hak" : hoistT_ > 0.5f ? "Korba wciągarki: opuść hak" : "Korba wciągarki: wciągnij hak"; ic = Icon::RadioTower; break;
      case SAim::JumperBag: label = "Weź jumper RF 1/2\" (sam dobierze długość)"; ic = Icon::Route; break;
      case SAim::Tray: label = "Ułóż kable na drabince kablowej i przymocuj obejmami"; ic = Icon::Route; break;
      case SAim::PatchBox: label = "Weź patchcord (sam dobierze długość)"; ic = Icon::Route; break;
      case SAim::Item: label = std::string("Podnieś karton: ") + (dd ? dd->name : saimKey_); ic = Icon::Server; break;
      case SAim::Slot: label = std::string("Zamontuj w szafie (miejsce na: ") + (dd ? dd->name : saimKey_ == "switch" ? "przełącznik" : saimKey_) + ")"; ic = Icon::Server; break;
      case SAim::Installed:
        label = std::string("Zdemontuj: ") + (dd ? dd->name : saimKey_);
        if (dd && dd->category == "antenna" && saimIdx_ >= 0 && saimIdx_ < int(slotTilt_.size()))
          label += "  ·  kółko: tilt " + std::to_string(int(slotTilt_[saimIdx_])) + "°";
        ic = dd && dd->category == "antenna" ? Icon::Antenna : Icon::Server;
        break;
      case SAim::CabDoor: label = cabOpen_ ? "Zamknij szafę stacji" : "Otwórz szafę stacji"; ic = Icon::DoorOpen; break;
      case SAim::LadderUp: label = "Wejdź po drabinie"; ic = Icon::RadioTower; break;
      case SAim::LadderDown: label = "Zejdź po drabinie"; ic = Icon::RadioTower; break;
      default: break;
    }
  }
  if (gateAim_ >= 0 && gateAim_ < int(sites_.size()) && saim_ == SAim::None && !vanAim_) {
    label = sites_[gateAim_].gateOpen ? "Zamknij bramę stacji" : "Otwórz bramę stacji";
    ic = Icon::DoorOpen;
  }
  if (vanAim_ && saim_ == SAim::None) {
    label = vanAim_ == 1 ? "Wsiądź do Iveco" : vanAim_ == 2 ? (ourVan_.tSlide > 0.5f ? "Zamknij drzwi przesuwne" : "Otwórz drzwi przesuwne")
                                                : (ourVan_.tRear > 0.5f ? "Zamknij tylne drzwi" : "Otwórz tylne drzwi");
    ic = Icon::DoorOpen;
  }
  if (inVan_) {
    label.clear();
    // tablica: prędkość i podpowiedzi
    float kmh = std::abs(ourVan_.speed) * 3.6f;
    Rect r{S.x / 2 - ui_.s(150), S.y - ui_.s(150), ui_.s(300), ui_.s(84)};
    ui_.glass(r, ui_.s(14));
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.0f", kmh);
    ui_.text(vec2(r.x + ui_.s(24), r.y + ui_.s(10)), buf, Font::Bold, 36, theme::text);
    ui_.text(vec2(r.x + ui_.s(24) + ui_.measure(buf, Font::Bold, 36).x + ui_.s(6), r.y + ui_.s(30)), "km/h", Font::Medium, 13, theme::textDim);
    ui_.text(vec2(r.x + r.w - ui_.s(20), r.y + ui_.s(14)), ourVan_.speed < -0.1f ? "WSTECZNY" : "Iveco Daily 35S12", Font::SemiBold, 12, theme::textDim, Align::Right);
    ui_.text(vec2(r.x + r.w / 2, r.y + r.h - ui_.s(22)), "W/S gaz/hamulec · A/D skręt · Spacja ręczny · H klakson · C kamera · E wysiądź", Font::Medium, 11,
             theme::textFaint, Align::Center);
    if (stuck_ || mudDepth_ > 0.08f) {
      std::string m = stuck_ ? "ZAKOPANY! W i S na zmianę – bujaj  ·  P – pomoc drogowa (450 zł)" : "Grząsko – koła zapadają się w błocie";
      vec2 ms = ui_.measure(m, Font::SemiBold, 14);
      Rect w{S.x / 2 - ms.x / 2 - ui_.s(16), r.y - ui_.s(48), ms.x + ui_.s(32), ui_.s(36)};
      ui_.glass(w, ui_.s(10), vec4(0.35f, 0.18f, 0.05f, 0.85f), vec4(0.25f, 0.12f, 0.03f, 0.9f));
      ui_.text(vec2(S.x / 2, w.y + (w.h - ms.y) / 2), m, Font::SemiBold, 14, theme::text, Align::Center);
    }
  }
  if (climbing_) label.clear();
  drawPortHighlights();
  drawStatusCard();
  if (!label.empty() && panel_ == Interact::None) {
    vec2 m = ui_.measure(label, Font::SemiBold, 15);
    float w = m.x + ui_.s(92), h = ui_.s(44);
    Rect r{S.x / 2 - w / 2, S.y * 0.58f, w, h};
    ui_.glass(r, ui_.s(12));
    Rect cap{r.x + ui_.s(10), r.y + ui_.s(9), ui_.s(26), ui_.s(26)};
    ui_.rect(cap, vec4(1, 1, 1, 0.9f), ui_.s(6));
    ui_.text(vec2(cap.x + cap.w / 2, cap.y + ui_.s(4)), "E", Font::Bold, 14, vec4(0.08f, 0.08f, 0.1f, 1), Align::Center);
    ui_.icon(Rect{cap.x + cap.w + ui_.s(10), r.y + ui_.s(12), ui_.s(20), ui_.s(20)}, ic, theme::accent);
    ui_.text(vec2(cap.x + cap.w + ui_.s(38), r.y + (h - m.y) / 2), label, Font::SemiBold, 15, theme::text);
  }
  // pasek narzędzi
  float sz = ui_.s(58), gap = ui_.s(8);
  float tw = 2 * sz + gap + ui_.s(16);
  Rect bar{S.x / 2 - tw / 2, S.y - sz - ui_.s(40), tw, sz + ui_.s(16)};
  ui_.glass(bar, ui_.s(14));
  for (int i = 0; i < 2; i++) {
    Rect sl{bar.x + ui_.s(8) + i * (sz + gap), bar.y + ui_.s(8), sz, sz};
    bool active = tool_ == i;
    bool avail = i == 0 || hasShovel_;
    float a = ui_.anim("tool" + std::to_string(i), active ? 1.f : 0.f);
    ui_.rect(sl, glm::mix(vec4(1, 1, 1, 0.05f), vec4(theme::accent.r, theme::accent.g, theme::accent.b, 0.22f), a), ui_.s(10), 1,
             glm::mix(vec4(1, 1, 1, 0.1f), theme::accent, a));
    ui_.icon(sl.inset(ui_.s(15)), i == 0 ? Icon::Hand : Icon::Shovel, avail ? (active ? theme::text : theme::textDim) : vec4(1, 1, 1, 0.18f));
    ui_.text(vec2(sl.x + ui_.s(6), sl.y + ui_.s(4)), std::to_string(i + 1), Font::Bold, 11, theme::textFaint);
  }
  drawToast();
  // komputer w biurze: pełny ekran rysowany na końcu (drawUI)
  if (panel_ == Interact::Computer) return;
  // panel informacyjny (szafa)
  if (panel_ != Interact::None) {
    float w = ui_.s(440), h = ui_.s(250);
    Rect r{S.x - w - ui_.s(40), S.y * 0.2f, w, h};
    ui_.glass(r, ui_.s(16), vec4(0.06f, 0.08f, 0.11f, 0.85f), vec4(0.03f, 0.04f, 0.06f, 0.92f));
    bool pc = panel_ == Interact::Computer;
    Rect ico{r.x + ui_.s(22), r.y + ui_.s(22), ui_.s(44), ui_.s(44)};
    ui_.rect(ico, vec4(theme::accent2.r, theme::accent2.g, theme::accent2.b, 0.15f), ui_.s(12));
    ui_.icon(ico.inset(ui_.s(11)), pc ? Icon::Monitor : Icon::Server, theme::accent2);
    ui_.text(vec2(r.x + ui_.s(80), r.y + ui_.s(22)), pc ? "Komputer biurowy" : "Szafa dostawcy internetu", Font::Bold, 18, theme::text);
    ui_.text(vec2(r.x + ui_.s(80), r.y + ui_.s(46)), pc ? "Twoje centrum dowodzenia" : map_.base.provider, Font::Medium, 13, theme::textDim);
    std::vector<std::pair<std::string, std::string>> rows = pc
        ? std::vector<std::pair<std::string, std::string>>{{"Procesor", "Pentium III 600 MHz"}, {"System", "Windows 98 SE"},
                                                           {"Monitor", "CRT 17\""}, {"Internet", computeNetwork().office ? "połączony" : "brak – podłącz w szafie"}}
        : std::vector<std::pair<std::string, std::string>>{{"Dostawca", map_.base.provider}, {"Łącze", "E1 · 2 Mbit/s"},
                                                           {"Abonament", "9 800 zł / mies."}, {"Stan", "aktywne"}};
    float y = r.y + ui_.s(92);
    for (auto& [k, v] : rows) {
      ui_.text(vec2(r.x + ui_.s(24), y), k, Font::Medium, 14, theme::textDim);
      ui_.text(vec2(r.x + w - ui_.s(24), y), v, Font::SemiBold, 14, theme::text, Align::Right);
      y += ui_.s(28);
      ui_.separator(r.x + ui_.s(24), y - ui_.s(6), w - ui_.s(48));
    }
    ui_.text(vec2(r.x + ui_.s(24), r.y + h - ui_.s(30)), "E – zamknij", Font::Medium, 12, theme::textFaint);
  }
}

// ------------------------------------------------------------------ szafa: krosowanie i stan sieci

void Game::closePanel() {
  panel_ = Interact::None;
  if (mode_ == Mode::Walk) win_.setCursorCaptured(true);
}

const RackPort* Game::findPort(const std::string& key) const {
  auto dot = key.find('.');
  if (dot == std::string::npos) return nullptr;
  std::string dev = key.substr(0, dot), port = key.substr(dot + 1);
  for (auto& d : map_.base.rackDevices)
    if (d.id == dev)
      for (auto& p : d.ports)
        if (p.id == port) return &p;
  return nullptr;
}

Game::NetState Game::computeNetwork() const {
  // graf: porty, kable 3D wpięte obydwoma końcami, połączenia wewnętrzne urządzeń
  std::vector<std::string> nodes;
  auto idx = [&](const std::string& k) {
    for (size_t i = 0; i < nodes.size(); i++)
      if (nodes[i] == k) return int(i);
    nodes.push_back(k);
    return int(nodes.size() - 1);
  };
  std::vector<std::pair<int, int>> edges;
  for (auto& r : ropes_)
    if (r.a.att == 2 && r.b.att == 2) edges.push_back({idx(r.a.port), idx(r.b.port)});
  auto internal = [&](const std::string& dev, const std::vector<std::string>& ports) {
    for (size_t i = 1; i < ports.size(); i++) edges.push_back({idx(dev + "." + ports[0]), idx(dev + "." + ports[i])});
  };
  for (auto& d : map_.base.rackDevices)
    if (d.id == "switch" || d.id == "router") {
      std::vector<std::string> ps;
      for (auto& p : d.ports) ps.push_back(p.id);
      internal(d.id, ps);
    }
  {
    std::vector<std::string> ddf;
    for (auto& p : map_.base.station.ddf)
      if (p.id.rfind("ddf.", 0) == 0) ddf.push_back(p.id.substr(4));
    if (!ddf.empty()) internal("ddf", ddf);
  }
  // urządzenia w szafie stacji rozpoznajemy po slocie (na nowych stacjach mają inne numery niż w bazie)
  const bool remote = activeStation_ >= 0;
  std::string BBU = "bbu", PSU = "psu", TX = "tx", BAT = "battery";
  bool hasTx = false, hasPsu = false, hasBat = false;
  // w szafie może być kilka BBU i prostowników (miejsca rozszerzeń) – pierwsze to „główne” (karta stacji)
  std::vector<std::string> bbus, psus;
  {
    const auto& SL = map_.base.station.slots;
    for (size_t si = 0; si < SL.size() && si < slotDevice_.size(); si++) {
      const std::string& sd = slotDevice_[si];
      if (sd.empty() || SL[si].tower || SL[si].garage) continue;
      const std::string& a = SL[si].accepts;
      if (a == "bbu") bbus.push_back(sd);
      else if (a == "tx") { TX = sd; hasTx = true; internal(sd, {"line", "e1", "e2", "e3"}); }
      else if (a == "psu") { psus.push_back(sd); hasPsu = true; internal(sd, {"dc1", "dc2", "bat"}); }
      else if (a == "battery") { BAT = sd; hasBat = true; }
    }
    if (!bbus.empty()) BBU = bbus[0];
    else bbus.push_back(BBU);
    if (!psus.empty()) PSU = psus[0];
  }
  for (auto& sd : slotDevice_) {
    // dołożone przełączniki: wszystkie porty w jednej sieci
    if (const DeviceDef* dd = deviceDef(sd))
      if (dd->category == "switch") {
        std::vector<std::string> ps;
        for (auto& p : dd->ports) ps.push_back(p.first);
        internal(sd, ps);
      }
  }
  auto reach = [&](const std::string& from) {
    std::vector<bool> seen(nodes.size() + 1, false);
    int src = idx(from);
    seen.resize(nodes.size(), false);
    std::vector<int> st{src};
    seen[src] = true;
    while (!st.empty()) {
      int n = st.back();
      st.pop_back();
      for (auto& [a, b] : edges) {
        int o = a == n ? b : b == n ? a : -1;
        if (o >= 0 && o < int(seen.size()) && !seen[o]) { seen[o] = true; st.push_back(o); }
      }
    }
    return seen;
  };
  auto has = [&](const std::vector<bool>& seen, const std::string& k) {
    for (size_t i = 0; i < nodes.size() && i < seen.size(); i++)
      if (nodes[i] == k) return bool(seen[i]);
    return false;
  };
  NetState ns;
  auto net = reach("cpe.lan");
  for (auto& d : map_.base.rackDevices)
    if (d.id == "switch" || d.id == "router")
      for (auto& p : d.ports)
        if (has(net, d.id + "." + p.id)) ns.rackInternet = true;
  for (auto& sd : slotDevice_)
    if (const DeviceDef* dd = deviceDef(sd))
      if (dd->category == "switch")
        for (auto& p : dd->ports)
          if (has(net, sd + "." + p.first)) ns.rackInternet = true;
  ns.office = has(net, "patch.office");
  ns.server = has(net, "server.eth0");
  ns.tower = has(net, "ddf.garage");
  ns.bbuTransmission = hasTx && has(net, BBU + ".e1");
  if (remote) {
    // stacja na działce: transmisja z radiolinii (kabel IF z masztu na DDF), prąd z licznika przy bramie
    const Site& site = sites_[size_t(activeStation_)];
    ns.rackInternet = ns.office = ns.server = false;
    ns.tower = site.hasLink();
    ns.bbuTransmission = hasTx && has(reach("ddf.rl"), BBU + ".e1");   // radiolinię i przepustowość sprawdza sieć (backhaulMbps)
  }
  std::map<std::string, bool> psuDc, bbuPow, bbuTx;
  {
    auto txNet = remote ? reach("ddf.rl") : net;
    for (auto& b : bbus) bbuTx[b] = hasTx && has(txNet, b + ".e1");
  }
  if (hasPsu) {
    // prostownik dostaje 230 V z rozdzielnicy w garażu / licznika przy bramie (przewód z wtyczką CEE)
    auto acFed = [&](const std::string& p) {
      for (auto& r : ropes_)
        if (r.a.att == 2 && r.b.att == 2 && (r.a.port == p + ".ac" || r.b.port == p + ".ac")) {
          const std::string& o = r.a.port == p + ".ac" ? r.b.port : r.a.port;
          if (o.rfind(remote ? "meter.ac" : "panel.ac", 0) == 0) return true;
        }
      return false;
    };
    for (auto& p : psus) {
      bool ac = acFed(p);
      auto pw = reach(p + ".dc1");
      bool bat = hasBat && has(pw, BAT + ".dc");
      psuDc[p] = ac || bat;
      for (auto& b : bbus)
        if (ac && has(pw, b + ".pwr")) bbuPow[b] = true;
      if (p == PSU) {
        ns.psuAC = ac;
        ns.battery = bat;
      }
    }
    ns.bbuPower = bbuPow[BBU];
  }
  // sektory na wieży: RRU (zasilanie DC, CPRI do BBU) + jumpery RF do anteny w tym samym sektorze
  const auto& S = map_.base.station;
  auto ropeTo = [&](const std::string& k) -> std::string {
    for (auto& r : ropes_)
      if (r.a.att == 2 && r.b.att == 2) {
        if (r.a.port == k) return r.b.port;
        if (r.b.port == k) return r.a.port;
      }
    return "";
  };
  // w sektorze może wisieć kilka anten (dwa maszty) i kilka RRU – każde RRU nadaje przez antenę, do której ma jumpery
  std::vector<std::string> rrus[9], ants[9];
  for (size_t si = 0; si < S.slots.size() && si < slotDevice_.size(); si++) {
    const auto& sl = S.slots[si];
    if (!sl.tower || sl.sector < 0 || sl.sector > 8) continue;
    ns.nSect = std::max(ns.nSect, sl.sector + 1);
    if (slotDevice_[si].empty()) continue;
    auto& sc = ns.sec[sl.sector];
    if (sl.accepts == "antenna") {
      if (!sc.ant) sc.antId = slotDevice_[si];
      sc.ant = true;
      ants[sl.sector].push_back(slotDevice_[si]);
    } else rrus[sl.sector].push_back(slotDevice_[si]);
  }
  bool dcSource = hasPsu;   // zasilanie sprawdzane dla prostownika, do którego wpięte jest RRU
  auto specOf = [&](const std::string& id) -> const CatalogItem* {
    const DeviceDef* d = deviceDef(id);
    return d ? catalogFind(d->model) : nullptr;
  };
  for (int k = 0; k < ns.nSect; k++) {
    auto& sc = ns.sec[k];
    int best = -1;
    bool any = false;
    std::string bands;
    for (auto& rid : rrus[k]) {
      const CatalogItem* rs = specOf(rid);
      int band = rs ? rs->band : 900;
      float f = bandFreq(band);
      NetState::Sector t;
      t.ant = sc.ant;
      t.antId = sc.antId;
      // tory RF radia (ANT 0…N): 2T2R, 4T4R, 8T8R; antena aktywna (AAU) ma antenę w sobie – bez jumperów
      bool aau = rs && rs->aau;
      std::vector<std::string> rfp;
      if (const DeviceDef* rd = deviceDef(rid))
        for (size_t q = 0; q < rd->ports.size(); q++)
          if (q < rd->portType.size() && rd->portType[q] == "rf") rfp.push_back(rid + "." + rd->ports[q].first);
      if (rfp.empty() && !aau) rfp = {rid + ".ant1", rid + ".ant2"};
      // antena tego RRU: ta, do której prowadzi najwięcej jego jumperów (inaczej pierwsza w sektorze)
      {
        std::map<std::string, int> cnt;
        for (auto& pr : rfp) {
          std::string to = ropeTo(pr);
          for (auto& aid : ants[k])
            if (!to.empty() && to.rfind(aid + ".", 0) == 0) cnt[aid]++;
        }
        int bc = 0;
        for (auto& [aid, c] : cnt)
          if (c > bc) bc = c, t.antId = aid;
      }
      if (aau) {
        t.ant = true;
        t.antId = rid;
      }
      const CatalogItem* as = t.ant ? specOf(t.antId) : nullptr;
      t.rru = true;
      t.rruId = rid;
      std::string pw = ropeTo(rid + ".dc");
      std::string pOwner = pw.substr(0, pw.find('.'));
      t.power = dcSource && psuDc.count(pOwner) && psuDc[pOwner] && pw != pOwner + ".ac";
      std::string cp = ropeTo(rid + ".cpri"), bOwner = cp.substr(0, cp.find('.'));
      t.cpri = bbuTx.count(bOwner) && cp.rfind(bOwner + ".cpri", 0) == 0;
      bool bbOk = bbuPow[bOwner] && bbuTx[bOwner];
      int paths = 0;   // tory RF podłączone do wejść anteny na pasmo radia
      for (size_t a = 0; a < rfp.size(); a++) {
        std::string to = ropeTo(rfp[a]);
        if (to.empty()) continue;
        bool sameAnt = t.ant && to.rfind(t.antId + ".", 0) == 0;
        bool low = to.find(".lb") != std::string::npos;
        float lo = as ? (low ? as->lbLo : as->hbLo) : (low ? 790.f : 1710.f);
        float hi = as ? (low ? as->lbHi : as->hbHi) : (low ? 960.f : 2690.f);
        bool fits = lo > 0 && f >= lo && f <= hi;   // pasmo radia musi mieścić się w zakresie wejścia anteny
        if (sameAnt && fits) {
          paths++;
          if (a == 0) t.rf = true;
        } else if (sameAnt) t.wrongBand = true;
      }
      if (aau) {
        t.rf = true;
        paths = rs->mimo;
      }
      t.diversity = paths >= 2;
      int mimoEff = 1;   // efektywne MIMO: 1, 2, 4, 8 (albo 32 / 64 w antenie aktywnej)
      while (mimoEff * 2 <= std::min(paths, rs ? rs->mimo : 2)) mimoEff *= 2;
      // UMTS w paśmie 900 MHz wymaga osobnego pozwolenia (refarming), GSM 900 – licencji na pasmo
      t.licence = licences_.count(rs && rs->tech == "UMTS" && band == 900 ? 9021 : band) > 0;
      t.onAir = t.ant && t.power && t.cpri && t.rf && t.licence && bbOk;
      if (t.onAir) {
        any = true;
        // UMTS w paśmie 900 MHz to osobna warstwa (kod 9021): własna nazwa, własny pomiar PEM, inna pojemność niż GSM 900
        int layerBand = rs ? layerCode(rs->tech, band) : band;   // LTE 900 i LTE 1800 osobno od GSM
        bands += (bands.empty() ? "" : " + ") + bandName(layerBand) +
                 ((rs && (rs->tech == "LTE" || rs->tech == "NR") && mimoEff != 2) ? " " + std::to_string(mimoEff) + "T" + std::to_string(mimoEff) + "R" : "");
        NetState::Layer L;
        L.sector = k;
        L.band = layerBand;
        L.tech = rs ? rs->tech : "GSM";
        L.powerW = rs ? rs->powerW : 20.f;
        L.trx = rs ? rs->trx : 2;
        L.gain = as ? as->gain : 17.f;
        L.hbw = as ? as->hbw : 65.f;   // antena dookólna: 360°
        L.diversity = t.diversity;
        L.antId = t.antId;
        L.mimo = mimoEff;
        ns.layers.push_back(L);
        if (rs && !rs->tech2.empty()) {   // radio wielosystemowe: druga technologia z tej samej skrzynki, na tych samych torach
          L.tech = rs->tech2;
          L.band = layerCode(rs->tech2, band);
          L.trx = 1;
          ns.layers.push_back(L);
          bands += " + " + bandName(L.band);
        }
      }
      t.mimo = mimoEff;
      t.mimoMax = rs ? rs->mimo : 2;
      int score = t.power + t.cpri + t.rf + t.diversity + t.licence + t.onAir * 10;
      if (score > best) {
        best = score;
        sc = t;
      }
    }
    sc.onAir = any;
    sc.bands = bands;
    if (any) ns.onAir++;
  }
  ns.towerCablesLaid = true;
  for (auto& r : ropes_)
    if (towerRope(r)) {
      ns.towerCables = true;
      if (!r.routed) ns.towerCablesLaid = false;
    }
  if (!ns.towerCables) ns.towerCablesLaid = false;
  return ns;
}

void Game::drawStatusCard() {
  // karta stanu przy szafie w garażu lub przy szafie stacji
  const auto& S = map_.base.station;
  float dg = glm::length(walk_.pos - map_.base.rack), dc = S.valid ? glm::length(walk_.pos - S.cabPos) : 1e9f;
  bool tower = walk_.pos.y > S.platformH - 2.f;
  if (dg > 3.5f && dc > 4.5f && !tower) return;
  vec2 Sz = ui_.size;
  NetState ns = computeNetwork();
  StationState st = stationState();
  struct Row { std::string k; bool ok; std::string v; };
  std::vector<Row> rows;
  if (activeStation_ < 0) {
    rows = {
        {"Internet w szafie", ns.rackInternet, ns.rackInternet ? "jest" : "podłącz CPE"},
        {"Komputer w biurze", ns.office, ns.office ? "online" : "brak"},
        {"Kabel do wieży", ns.tower, ns.tower ? "podłączony" : "brak"},
        {"Urządzenia w szafie", st.installed == st.total && st.total > 0, std::to_string(st.installed) + " / " + std::to_string(st.total)},
        {"Prąd 230 V z bazy", st.ac, st.ac ? "jest" : "podłącz prostownik"},
        {"Zasilanie BBU −48 V", st.power, st.power ? "jest" : "brak"},
        {"Akumulatory", st.battery, st.battery ? "podłączone" : "brak"},
        {"Transmisja do BBU", st.transmission, st.transmission ? "jest" : "brak"},
    };
  } else {
    const Site& site = sites_[size_t(activeStation_)];
    std::string why;
    float bh = backhaulMbps(site, &why);
    rows = {
        {"Urządzenia w szafie", st.installed == st.total && st.total > 0, std::to_string(st.installed) + " / " + std::to_string(st.total)},
        {"Prąd 230 V z licznika", st.ac, st.ac ? "jest" : "kabel z bębna do licznika"},
        {"Zasilanie BBU −48 V", st.power, st.power ? "jest" : "brak"},
        {"Akumulatory", st.battery, st.battery ? "podłączone" : "brak"},
        {!site.fib.model.empty() ? (site.link.empty() ? "Światłowód" : "Światłowód i radiolinia") : "Radiolinia", bh > 0,
         bh > 0 ? (!site.fib.model.empty() ? (site.link.empty() ? "działa" : "działają") : site.link2.empty() ? "zestawiona" : "2 zestawione")
                : (!site.hasLink() ? (site.fibNew.path.empty() ? "zamów w programie Stacje" : "monterzy układają światłowód") : why)},
        {"Transmisja DDF → BBU", st.transmission, st.transmission ? "jest" : "brak"},
    };
    if (bh > 0) {   // ile radiolinia przenosi teraz; na stacji pośredniej także ruch stacji, które idą przez nią
      const LinkUse u = linkUse(site);
      const float now = u.own + u.transit;
      char pc[16];
      std::snprintf(pc, sizeof(pc), " (%.0f%%)", u.cap > 0 ? now / u.cap * 100.f : 0.f);
      std::vector<Row> add = {{"Zużycie łącza", now <= u.cap, mbpsText(now) + " / " + mbpsText(u.cap) + " Mb/s" + (now > u.cap ? std::string(" – zapchane") : std::string(pc))}};
      if (u.via > 0) {
        add.push_back({"  ruch tej stacji", true, mbpsText(u.own) + " Mb/s"});
        add.push_back({"  tranzyt z " + std::to_string(u.via) + " stacji", true, mbpsText(u.transit) + " Mb/s"});
      }
      const auto jams = linkJams();
      auto jm = jams.find(site.id);
      if (jm != jams.end() && jm->second.at != site.id && jm->second.busy * trafficProfile(gameDate(clock_.minutes).hourF) > 1.f)
        add.push_back({"Zapchane łącze dalej", false, siteName(jm->second.at)});
      rows.insert(rows.begin() + 5, add.begin(), add.end());
    }
  }
  const char* SN[9] = {"A", "B", "C", "D", "E", "F", "G", "H", "I"};
  auto loads = sectorLoads();
  for (int k = 0; k < ns.nSect; k++) {
    const auto& sc = ns.sec[k];
    std::string v = sc.onAir ? (bandsText(sc.bands) + (sc.diversity ? "" : " (bez dyw.)"))
                    : (!sc.ant && !sc.rru) ? "brak sprzętu"
                    : !sc.rru              ? "brak RRU"
                    : !sc.ant              ? "brak anteny"
                    : !sc.licence          ? "brak licencji na pasmo"
                    : !sc.power            ? "brak zasilania RRU"
                    : !sc.cpri             ? "brak światłowodu"
                    : (!sc.rf && sc.wrongBand) ? "jumper w złym paśmie"
                    : !sc.rf               ? "brak jumpera ANT 0"
                    : !st.power            ? "BBU bez zasilania"
                                           : "BBU bez transmisji";
    char az[48];
    std::snprintf(az, sizeof(az), "Sektor %s · %.0f°", SN[k], sectorAzimuth(k));
    bool over = false;
    if (sc.onAir)
      for (auto& L : loads)
        if (L.key == k + (activeStation_ < 0 ? 0 : 10 * (activeStation_ + 1))) {
          char lb[32];
          std::snprintf(lb, sizeof(lb), " · ruch %.0f%%", L.loadNow * 100.f);
          v += lb;
          if (!L.jam.empty() && L.loadNow > 1.f) v += " (łącze)";
          over = L.loadBusy > 1.f;
        }
    rows.push_back({az, sc.onAir && !over, v});
  }
  rows.push_back({"Kable na wieży", ns.towerCablesLaid, ns.towerCablesLaid ? "ułożone" : ns.towerCables ? "luźne – ułóż" : "brak"});
  float w = ui_.s(300), rh = ui_.s(26), h = ui_.s(56) + ui_.s(10);
  // długi opis (np. przyczyna braku transmisji) idzie do drugiej linii zamiast nachodzić na nazwę
  auto twoLines = [&](const auto& row) {
    return ui_.measure(row.k, Font::Medium, 13).x + ui_.measure(row.v, Font::SemiBold, 13).x + ui_.s(14) > w - ui_.s(52);
  };
  // opis szerszy niż panel (dużo pasm w sektorze) łamie się na „ + ” i „ · ”
  auto wrap = [&](const std::string& v) {
    std::vector<std::string> out;
    std::string line;
    for (size_t i = 0; i < v.size();) {
      size_t n = std::min(v.find(" + ", i + 1), v.find(" · ", i + 1));
      if (n == std::string::npos) n = v.size();
      const std::string part = v.substr(i, n - i);
      if (!line.empty() && ui_.measure(line + part, Font::SemiBold, 13).x > w - ui_.s(52)) {
        out.push_back(line);
        line = part.substr(part[1] == '+' ? 1 : part.rfind(" · ", 0) == 0 ? 4 : 0);
      } else line += part;
      i = n;
    }
    out.push_back(line);
    return out;
  };
  for (auto& row : rows) h += twoLines(row) ? rh + ui_.s(18) * float(wrap(row.v).size()) : rh;
  Rect r{Sz.x - w - ui_.s(20), ui_.s(96), w, h};
  ui_.glass(r, ui_.s(14));
  ui_.icon(Rect{r.x + ui_.s(16), r.y + ui_.s(16), ui_.s(20), ui_.s(20)}, Icon::RadioTower, st.ready ? vec4(0.35f, 0.9f, 0.5f, 1) : theme::accent);
  bool towerGear = false;
  for (int k = 0; k < ns.nSect; k++) towerGear |= ns.sec[k].ant || ns.sec[k].rru;
  std::string title = ns.onAir > 0 ? "Stacja nadaje: " + std::to_string(ns.onAir) + " / " + std::to_string(ns.nSect) + " sektorów"
                      : st.ready  ? (towerGear ? "Stacja gotowa – podłącz RRU" : "Stacja gotowa (bez anten)")
                                  : "Stan sieci i stacji";
  ui_.text(vec2(r.x + ui_.s(46), r.y + ui_.s(16)), title, Font::Bold, 15, theme::text);
  float y = r.y + ui_.s(52);
  for (auto& row : rows) {
    float dr = ui_.s(4);
    ui_.rect(Rect{r.x + ui_.s(18), y + ui_.s(7), dr * 2, dr * 2}, row.ok ? vec4(0.3f, 0.9f, 0.45f, 1) : vec4(0.9f, 0.3f, 0.25f, 1), dr);
    ui_.text(vec2(r.x + ui_.s(36), y + ui_.s(2)), row.k, Font::Medium, 13, theme::textDim);
    if (twoLines(row))
      for (auto& l : wrap(row.v)) ui_.text(vec2(r.x + w - ui_.s(16), (y += ui_.s(18)) + ui_.s(2)), l, Font::SemiBold, 13, theme::text, Align::Right);
    else ui_.text(vec2(r.x + w - ui_.s(16), y + ui_.s(2)), row.v, Font::SemiBold, 13, theme::text, Align::Right);
    y += rh;
  }
}

// ------------------------------------------------------------------ intro

namespace {
struct Key { float t; vec3 pos, target; };
vec3 catmull(vec3 a, vec3 b, vec3 c, vec3 d, float u) {
  float u2 = u * u, u3 = u2 * u;
  return 0.5f * ((2.f * b) + (-a + c) * u + (2.f * a - 5.f * b + 4.f * c - d) * u2 + (-a + 3.f * b - 3.f * c + d) * u3);
}
struct Caption { float t0, t1; const char* title; const char* sub; };
const Caption CAPTIONS_ERA[3][5] = {
    {{1.0f, 6.5f, "DOLINA WILGI", "marzec 2000"},
     {7.5f, 13.0f, "Radomierz", "18 000 mieszkańców. Komórka to wciąż luksus, a zasięg kończy się za rogatkami."},
     {14.0f, 20.0f, "Era GSM", "SMS kosztuje fortunę, o UMTS na razie tylko się pisze w gazetach."},
     {21.0f, 26.0f, "Twoja baza", "Blaszany garaż na obrzeżach miasta i stalowa wieża, na razie bez anten."},
     {26.5f, 31.0f, "Tu wszystko się zaczyna", "Każdy duży operator kiedyś startował z garażu."}},
    {{1.0f, 6.5f, "DOLINA WILGI", "styczeń 2006"},
     {7.5f, 13.0f, "Radomierz", "Komórkę ma już prawie każdy. Teraz liczy się internet w telefonie i wideorozmowy."},
     {14.0f, 20.0f, "Era UMTS", "Duzi operatorzy uruchamiają 3G w miastach. Ty wchodzisz jako nowy gracz z rezerwacją 2,1 GHz."},
     {21.0f, 26.0f, "Twoja baza", "Blaszany garaż na obrzeżach miasta i stalowa wieża, na razie bez anten."},
     {26.5f, 31.0f, "Tu wszystko się zaczyna", "Konkurencja ma przewagę kilku lat – musisz być szybszy."}},
    {{1.0f, 6.5f, "DOLINA WILGI", "styczeń 2013"},
     {7.5f, 13.0f, "Radomierz", "Smartfony są wszędzie. Ludzie oglądają filmy w autobusie i oczekują internetu na każdej wsi."},
     {14.0f, 20.0f, "Era LTE", "Konkurencja przestawia 1800 MHz na LTE. Ty startujesz od razu w 4G."},
     {21.0f, 26.0f, "Twoja baza", "Blaszany garaż na obrzeżach miasta i stalowa wieża, na razie bez anten."},
     {26.5f, 31.0f, "Tu wszystko się zaczyna", "Na rynku są już trzy duże sieci. Znajdź miejsce dla czwartej."}},
};
constexpr float INTRO_LEN = 32.f;
}  // namespace

void Game::updateIntro(float dt) {
  introT_ += dt;
  if (win_.pressed(GLFW_KEY_ESCAPE) || win_.pressed(GLFW_KEY_SPACE) || win_.pressed(GLFW_KEY_ENTER) || introT_ >= INTRO_LEN) {
    finishIntro();
    return;
  }
  vec3 C = map_.spawn;
  if (const Town* t = map_.mainCity()) C = t->position;
  vec3 B = map_.base.position, G = map_.base.garage;
  float br = map_.base.rotation;
  vec3 F(std::sin(br), 0, std::cos(br)), R(std::cos(br), 0, -std::sin(br));  // przód bramy, prawo
  std::vector<Key> keys = {
      {0.f, C + vec3(1500, 420, -1350), C + vec3(-100, 0, 100)},
      {7.f, C + vec3(650, 230, -560), C},
      {12.f, C + vec3(160, 120, -150), C + vec3(-40, 0, 260)},
      {17.f, (C + B) * 0.5f + vec3(90, 70, 0), B},
      {21.5f, G + F * 48.f + R * 34.f + vec3(0, 22, 0), G},
      {26.f, G + F * 15.f + R * 9.f + vec3(0, 4.5f, 0), G + vec3(0, 1.6f, 0)},
      {32.f, G + F * 11.f - R * 12.f + vec3(0, 5.5f, 0), G + vec3(0, 1.8f, 0)},
  };
  float t = std::min(introT_, keys.back().t - 0.001f);
  size_t i = 0;
  while (i + 2 < keys.size() && t > keys[i + 1].t) i++;
  float u = (t - keys[i].t) / (keys[i + 1].t - keys[i].t);
  auto at = [&](int k) { return keys[std::clamp(k, 0, int(keys.size()) - 1)]; };
  int k = int(i);
  vec3 pos = catmull(at(k - 1).pos, at(k).pos, at(k + 1).pos, at(k + 2).pos, u);
  vec3 tgt = catmull(at(k - 1).target, at(k).target, at(k + 1).target, at(k + 2).target, u);
  float g = map_.heightAt(pos.x, pos.z);
  pos.y = std::max(pos.y, g + 3.f);
  cam_.position = pos;
  vec3 d = tgt - pos;
  cam_.yaw = std::atan2(-d.x, -d.z);
  cam_.pitch = std::atan2(d.y, std::hypot(d.x, d.z));
  cam_.nearZ = 0.3f;
  cam_.fov = glm::radians(48.f);
  (void)dt;
}

void Game::goToBase(bool instant) {
  vec3 G = map_.base.valid ? map_.base.garage : map_.spawn;
  float yaw = map_.base.valid ? map_.base.rotation + 0.6f : 0.5f;
  op_.set(G, yaw, 0.5f, instant ? 120.f : 160.f, instant);
}

void Game::finishIntro() {
  goToBase(true);
  op_.apply(cam_, map_, us_.controls);
  state_ = State::Playing;
  mode_ = Mode::Operator;
  introFade_ = 1.2f;
  tutWelcome_ = true;   // po intro proponujemy poradnik
  saveGame(true);       // nowa sieć od razu ma swój plik zapisu
}

void Game::drawIntro() {
  vec2 S = ui_.size;
  float t = introT_;
  // pasy kinowe
  float bar = S.y * 0.11f * std::min(1.f, t / 1.5f);
  ui_.rect(Rect{0, 0, S.x, bar}, vec4(0, 0, 0, 1));
  ui_.rect(Rect{0, S.y - bar, S.x, bar}, vec4(0, 0, 0, 1));
  // wejście z czerni i wyjście do czerni
  float fadeIn = 1.f - std::clamp(t / 2.0f, 0.f, 1.f);
  float fadeOut = std::clamp((t - (INTRO_LEN - 1.2f)) / 1.2f, 0.f, 1.f);
  for (auto& c : CAPTIONS_ERA[std::clamp(era_, 0, 2)]) {
    if (t < c.t0 || t > c.t1) continue;
    float a = std::min(std::clamp((t - c.t0) / 0.8f, 0.f, 1.f), std::clamp((c.t1 - t) / 0.8f, 0.f, 1.f));
    float y = S.y - bar - ui_.s(150);
    float x = ui_.s(110);
    ui_.rect(Rect{x, y + ui_.s(8), ui_.s(3), ui_.s(66)}, vec4(theme::accent.r, theme::accent.g, theme::accent.b, a));
    // nazwa krainy, miasto i liczba mieszkańców zależą od wybranej mapy
    bool big = std::string(c.title) == "DOLINA WILGI";
    const Town* city = map_.mainCity();
    std::string title = big ? upperPl(map_.title) : std::string(c.title) == "Radomierz" && city ? city->name : std::string(c.title), sub = c.sub;
    if (city && sub.rfind("18 000", 0) == 0) sub = fmtInt(city->population / 1000 * 1000) + sub.substr(6);
    ui_.textShadowed(vec2(x + ui_.s(20), y), title, big ? Font::Display : Font::Bold, big ? 40 : 34, vec4(1, 1, 1, a));
    ui_.textShadowed(vec2(x + ui_.s(22), y + ui_.s(big ? 56 : 48)), sub, Font::Medium, 18, vec4(0.88f, 0.9f, 0.93f, a));
  }
  // pominięcie
  std::string hint = "Pomiń";
  Rect sk{S.x - ui_.s(200), S.y - bar + (bar - ui_.s(40)) / 2, ui_.s(160), ui_.s(40)};
  if (ui_.button("intro_skip", sk, hint, Icon::ChevronsRight)) finishIntro();
  ui_.text(vec2(sk.x - ui_.s(14), sk.y + ui_.s(11)), "Spacja / Esc", Font::Medium, 13, theme::textFaint, Align::Right);
  float black = std::max(fadeIn, fadeOut);
  if (black > 0) ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0, 0, 0, black));
}

void Game::drawMainMenu() {
  vec2 S = ui_.size;
  // przyciemnienie lewej strony
  ui_.shadow(Rect{-S.x * 0.35f, -S.y * 0.2f, S.x * 0.78f, S.y * 1.4f}, 0, ui_.s(380), vec4(0.01f, 0.02f, 0.035f, 0.82f));
  float x0 = ui_.s(110);
  float y = S.y * 0.17f;
  // tytuł (wyrównany do lewej)
  {
    const std::string t = "OPERATOR";
    float px = 64, spacing = ui_.s(10), x = x0;
    for (char ch : t) {
      std::string c(1, ch);
      ui_.text(vec2(x, y + ui_.s(3)), c, Font::Display, px, vec4(0, 0, 0, 0.35f));
      ui_.text(vec2(x, y), c, Font::Display, px, vec4(1, 0.97f, 0.92f, 1));
      x += ui_.measure(c, Font::Display, px).x + spacing;
    }
  }
  y += ui_.s(84);
  ui_.rect(Rect{x0, y + ui_.s(7), ui_.s(28), ui_.s(2)}, theme::accent, ui_.s(1));
  ui_.text(vec2(x0 + ui_.s(40), y), "SYMULATOR WŁASNEJ SIECI", Font::SemiBold, 13, theme::accent);
  y += ui_.s(70);

  float bw = ui_.s(400), bh = ui_.s(66), gap = ui_.s(12);
  const bool has = !menuSaves_.empty();
  if (started_ || has) {
    if (ui_.menuButton("m_cont", Rect{x0, y, bw, bh}, "Kontynuuj grę", Icon::Play, true, true, started_ ? "Wróć do sieci " + opName_ : "Ostatnio grana sieć")) {
      if (started_) startGame();
      else playSave(menuSaves_.front());
    }
    y += bh + gap;
  }
  if (ui_.menuButton("m_new", Rect{x0, y, bw, bh}, "Nowa gra", Icon::RadioTower, !(started_ || has), true, "Era, nazwa sieci · osobny zapis")) {
    overlay_ = Overlay::NewGame;
    newName_.clear();
    newMap_ = mapId_;
  }
  y += bh + gap;
  if (ui_.menuButton("m_load", Rect{x0, y, bw, bh}, "Wczytaj grę", Icon::FolderOpen, false, has,
                     has ? "Zapisane gry: " + std::to_string(menuSaves_.size()) : "Brak zapisu"))
    openSaves();
  y += bh + gap;
  if (ui_.menuButton("m_settings", Rect{x0, y, bw, bh}, "Ustawienia", Icon::Settings, false, true, "Grafika, sterowanie, ekran"))
    overlay_ = Overlay::Settings;
  y += bh + gap;
  if (ui_.menuButton("m_about", Rect{x0, y, bw, bh}, "O grze", Icon::Info, false, true, "Sterowanie i informacje"))
    overlay_ = Overlay::About;
  y += bh + gap;
  if (ui_.menuButton("m_quit", Rect{x0, y, bw, bh}, "Wyjdź", Icon::LogOut, false, true, "Zamknij grę")) quit_ = true;

  ui_.text(vec2(x0, S.y - ui_.s(44)), std::string("Wersja ") + VERSION + "  ·  silnik własny  ·  C++ / OpenGL 4.6", Font::Medium, 12,
           theme::textFaint);

  // karta mapy (prawy dolny róg)
  float cw = ui_.s(360), ch = ui_.s(132);
  Rect card{S.x - cw - ui_.s(40), S.y - ch - ui_.s(40), cw, ch};
  ui_.glass(card, ui_.s(14));
  Rect img{card.x + ui_.s(14), card.y + ui_.s(14), ch - ui_.s(28), ch - ui_.s(28)};
  ui_.image(img, minimapTex_, vec4(1), vec4(0, 0, 1, 1), ui_.s(10));
  float tx = img.x + img.w + ui_.s(16);
  ui_.text(vec2(tx, card.y + ui_.s(18)), "MAPA", Font::SemiBold, 11, theme::accent);
  ui_.text(vec2(tx, card.y + ui_.s(36)), map_.name, Font::Bold, 16, theme::text);
  float iy = card.y + ui_.s(68);
  ui_.icon(Rect{tx, iy, ui_.s(15), ui_.s(15)}, Icon::Mountain, theme::textDim);
  ui_.text(vec2(tx + ui_.s(22), iy), std::to_string(int(std::lround(map_.size / 1024.f))) + " × " + std::to_string(int(std::lround(map_.size / 1024.f))) + " km", Font::Medium, 12, theme::textDim);
  iy += ui_.s(22);
  ui_.icon(Rect{tx, iy, ui_.s(15), ui_.s(15)}, Icon::House, theme::textDim);
  ui_.text(vec2(tx + ui_.s(22), iy), std::to_string(map_.towns.size()) + " miejscowości", Font::Medium, 12, theme::textDim);
}

void Game::drawPause() {
  vec2 S = ui_.size;
  ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.01f, 0.015f, 0.02f, 0.45f));
  float w = ui_.s(420), h = ui_.s(544);
  Rect p{S.x / 2 - w / 2, S.y / 2 - h / 2, w, h};
  ui_.glass(p, ui_.s(18));
  ui_.text(vec2(p.x + w / 2, p.y + ui_.s(28)), "Pauza", Font::Bold, 24, theme::text, Align::Center);
  float y = p.y + ui_.s(84), bx = p.x + ui_.s(28), bw = w - ui_.s(56), bh = ui_.s(52), gap = ui_.s(10);
  if (ui_.button("p_resume", Rect{bx, y, bw, bh}, "Wznów", Icon::Play, true)) {
    state_ = State::Playing;
    if (mode_ == Mode::Walk) win_.setCursorCaptured(true);
  }
  y += bh + gap;
  bool walk = mode_ == Mode::Walk;
  if (ui_.button("p_mode", Rect{bx, y, bw, bh}, walk ? "Widok operatora" : "Spacer po mapie", walk ? Icon::Map : Icon::Footprints)) {
    setMode(walk ? Mode::Operator : Mode::Walk);
    state_ = State::Playing;
  }
  y += bh + gap;
  if (ui_.button("p_save", Rect{bx, y, bw, bh}, "Zapisz grę", Icon::Save)) saveGame(false);
  y += bh + gap;
  if (ui_.button("p_saveas", Rect{bx, y, bw, bh}, "Zapisz jako nowy", Icon::Save)) {
    // bieżący stan do nowego pliku; dotychczasowy zapis zostaje taki, jaki był, a gra toczy się dalej w nowym
    std::string old = saveFile_;
    saveFile_ = freeSaveFile();
    if (saveGame(true)) toast("Nowy zapis utworzony – od teraz grasz w nim, poprzedni został bez zmian");
    else {
      saveFile_ = old;
      toast("Nie udało się utworzyć zapisu");
    }
  }
  y += bh + gap;
  if (ui_.button("p_settings", Rect{bx, y, bw, bh}, "Ustawienia", Icon::Settings)) overlay_ = Overlay::Settings;
  y += bh + gap;
  if (ui_.button("p_menu", Rect{bx, y, bw, bh}, "Menu główne", Icon::Menu)) {
    saveGame(true);
    menuSaves_.clear();
    state_ = State::Menu;
    win_.setCursorCaptured(false);
  }
  y += bh + gap;
  if (ui_.button("p_quit", Rect{bx, y, bw, bh}, "Wyjdź z gry", Icon::LogOut)) quit_ = true;
}

void Game::drawSettings() {
  vec2 S = ui_.size;
  ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.01f, 0.015f, 0.02f, 0.5f));
  float w = ui_.s(800), h = std::min(ui_.s(782), S.y - ui_.s(40));
  Rect p{S.x / 2 - w / 2, S.y / 2 - h / 2, w, h};
  ui_.glass(p, ui_.s(18), vec4(0.06f, 0.08f, 0.11f, 0.82f), vec4(0.03f, 0.04f, 0.06f, 0.9f));
  ui_.icon(Rect{p.x + ui_.s(28), p.y + ui_.s(28), ui_.s(22), ui_.s(22)}, Icon::Settings, theme::accent);
  ui_.text(vec2(p.x + ui_.s(62), p.y + ui_.s(25)), "Ustawienia", Font::Bold, 24, theme::text);
  if (ui_.iconButton("s_close", Rect{p.x + w - ui_.s(56), p.y + ui_.s(20), ui_.s(36), ui_.s(36)}, Icon::X, false, "Zamknij (Esc)")) {
    overlay_ = Overlay::None;
    us_.save();
  }
  ui_.segmented("s_tabs", Rect{p.x + ui_.s(28), p.y + ui_.s(76), w - ui_.s(56), ui_.s(40)}, {"Grafika", "Sterowanie", "Ekran"}, settingsTab_);
  float y = p.y + ui_.s(140);
  float lx = p.x + ui_.s(32), cx = p.x + w * 0.46f, cw = w * 0.54f - ui_.s(32), rh = ui_.s(42);
  auto label = [&](const std::string& l, const std::string& sub = "") {
    float ty = y + (rh - ui_.lineHeight(Font::Medium, 15)) / 2;
    if (!sub.empty()) ty -= ui_.s(8);
    ui_.text(vec2(lx, ty), l, Font::Medium, 15, theme::text);
    if (!sub.empty()) ui_.text(vec2(lx, ty + ui_.s(20)), sub, Font::Regular, 12, theme::textFaint);
  };
  auto next = [&]() {
    y += rh;
    ui_.separator(lx, y - ui_.s(1), w - ui_.s(64));
  };
  GraphicsSettings g = us_.gfx;
  ControlSettings& c = us_.controls;
  if (settingsTab_ == 0) {
    label("Profil grafiki", "Fast – najwięcej klatek na sekundę");
    int pr = g.preset;
    bool presetChanged = ui_.segmented("s_preset", Rect{cx, y + ui_.s(6), cw, rh - ui_.s(12)}, {"Fast", "Średni", "Wysoki", "Ultra", "Własny"}, pr);
    if (presetChanged && pr != 4) applyGraphicsPreset(g, pr);
    next();
    GraphicsSettings before = g;
    label("Jakość cieni");
    ui_.segmented("s_sh", Rect{cx, y + ui_.s(6), cw, rh - ui_.s(12)}, {"Wył.", "Niskie", "Wysokie", "Ultra"}, g.shadowQuality);
    next();
    label("Zasięg cieni");
    ui_.slider("s_shd", Rect{cx, y, cw, rh}, g.shadowDistance, 300, 2000, "%.0f m");
    next();
    label("Zasięg widzenia");
    ui_.slider("s_view", Rect{cx, y, cw, rh}, g.viewDistance, 0.5f, 1.6f, "%.1f×");
    next();
    label("Pełne modele drzew", "dalej używane są impostory");
    ui_.slider("s_tree", Rect{cx, y, cw, rh}, g.treeDetailDist, 60, 400, "%.0f m");
    next();
    label("Automatyczna rozdzielczość", "gdy brakuje FPS, świat liczy się w mniejszej");
    ui_.toggle("s_auto", Rect{cx, y, cw, rh}, g.autoScale);
    next();
    label("Rozdzielczość renderowania");
    ui_.slider("s_scale", Rect{cx, y, cw, rh}, g.renderScale, 0.5f, 1.0f, "%.2f");
    next();
    {
      label("Wygładzanie krawędzi (MSAA)", "mocno obciąża zintegrowane karty");
      int mi = g.msaa >= 4 ? 2 : g.msaa >= 2 ? 1 : 0;
      if (ui_.segmented("s_msaa", Rect{cx, y + ui_.s(6), cw, rh - ui_.s(12)}, {"Wył.", "2×", "4×"}, mi)) g.msaa = mi == 2 ? 4 : mi == 1 ? 2 : 1;
      next();
    }
    label("Zasięg trawy 3D", "0 = wyłączona");
    ui_.slider("s_grass", Rect{cx, y, cw, rh}, g.grassDistance, 0, 100, "%.0f m");
    next();
    label("Okluzja otoczenia (SSAO)");
    ui_.toggle("s_ssao", Rect{cx, y, cw, rh}, g.ssao);
    next();
    label("Poświata (bloom)");
    ui_.toggle("s_bloom", Rect{cx, y, cw, rh}, g.bloom);
    next();
    label("Wygładzanie krawędzi (FXAA)");
    ui_.toggle("s_fxaa", Rect{cx, y, cw, rh}, g.fxaa);
    next();
    label("Jakość tekstur", "wymaga ponownego uruchomienia");
    ui_.segmented("s_tex", Rect{cx, y + ui_.s(6), cw, rh - ui_.s(12)}, {"Niska", "Średnia", "Wysoka"}, g.textureQuality);
    next();
    if (!presetChanged && std::memcmp(&g, &before, sizeof(g)) != 0) g.preset = 4;  // ręczna zmiana -> profil własny
    if (std::memcmp(&g, &us_.gfx, sizeof(g)) != 0) {
      us_.gfx = g;
      renderer_.applySettings(g);
    }
  } else if (settingsTab_ == 1) {
    label("Czułość myszy");
    ui_.slider("s_sens", Rect{cx, y, cw, rh}, c.mouseSensitivity, 0.2f, 3.f, "%.1f");
    next();
    label("Odwróć oś Y");
    ui_.toggle("s_inv", Rect{cx, y, cw, rh}, c.invertY);
    next();
    label("Pole widzenia (FOV)");
    ui_.slider("s_fov", Rect{cx, y, cw, rh}, c.fov, 45, 100, "%.0f°");
    next();
  } else {
    bool fs = us_.fullscreen;
    label("Pełny ekran");
    if (ui_.toggle("s_fs", Rect{cx, y, cw, rh}, fs)) {
      us_.fullscreen = fs;
      win_.setFullscreen(fs);
    }
    next();
    bool vs = us_.vsync;
    label("Synchronizacja pionowa (V-Sync)");
    if (ui_.toggle("s_vs", Rect{cx, y, cw, rh}, vs)) {
      us_.vsync = vs;
      win_.setVsync(vs);
    }
    next();
    label("Licznik FPS");
    ui_.toggle("s_fps", Rect{cx, y, cw, rh}, showFps_);
    next();
  }
}

void Game::drawAbout() {
  vec2 S = ui_.size;
  ui_.rect(Rect{0, 0, S.x, S.y}, vec4(0.01f, 0.015f, 0.02f, 0.5f));
  float w = ui_.s(720), h = ui_.s(520);
  Rect p{S.x / 2 - w / 2, S.y / 2 - h / 2, w, h};
  ui_.glass(p, ui_.s(18), vec4(0.06f, 0.08f, 0.11f, 0.82f), vec4(0.03f, 0.04f, 0.06f, 0.9f));
  ui_.icon(Rect{p.x + ui_.s(28), p.y + ui_.s(28), ui_.s(22), ui_.s(22)}, Icon::Info, theme::accent);
  ui_.text(vec2(p.x + ui_.s(62), p.y + ui_.s(25)), "O grze", Font::Bold, 24, theme::text);
  if (ui_.iconButton("a_close", Rect{p.x + w - ui_.s(56), p.y + ui_.s(20), ui_.s(36), ui_.s(36)}, Icon::X, false, "Zamknij"))
    overlay_ = Overlay::None;
  float x = p.x + ui_.s(32), y = p.y + ui_.s(80);
  ui_.text(vec2(x, y), "Zbuduj własnego operatora na dużej, otwartej mapie – planuj z lotu ptaka,", Font::Regular, 15, theme::textDim);
  y += ui_.s(22);
  ui_.text(vec2(x, y), "a w każdej chwili zejdź na ziemię i przejdź się po okolicy.", Font::Regular, 15, theme::textDim);
  y += ui_.s(44);
  auto section = [&](const std::string& t, Icon ic) {
    ui_.icon(Rect{x, y, ui_.s(18), ui_.s(18)}, ic, theme::accent);
    ui_.text(vec2(x + ui_.s(28), y), t, Font::SemiBold, 15, theme::text);
    y += ui_.s(32);
  };
  section("Widok operatora", Icon::Map);
  drawKeyHints(vec2(x, y), {{"WASD", "przesuwanie"}, {"Q E", "obrót"}, {"R F", "nachylenie"}, {"Kółko", "przybliżenie"}});
  y += ui_.s(36);
  drawKeyHints(vec2(x, y), {{"PPM", "przeciąganie mapy"}, {"ŚPM", "obrót"}, {"Spacja", "pauza czasu"}, {"1 2 3", "prędkość"}});
  y += ui_.s(52);
  section("Spacer", Icon::Footprints);
  drawKeyHints(vec2(x, y), {{"WASD", "ruch"}, {"Shift", "bieg"}, {"Spacja", "skok"}, {"Ctrl", "kucanie"}, {"Mysz", "rozglądanie"}});
  y += ui_.s(52);
  section("Ogólne", Icon::Gauge);
  drawKeyHints(vec2(x, y), {{"V", "zmiana trybu"}, {"Esc", "pauza"}, {"F3", "licznik FPS"}});
}

void Game::drawKeyHints(vec2 pos, const std::vector<std::pair<std::string, std::string>>& keys) {
  float x = pos.x;
  for (auto& [k, d] : keys) {
    vec2 m = ui_.measure(k, Font::SemiBold, 12);
    Rect cap{x, pos.y, m.x + ui_.s(14), ui_.s(24)};
    ui_.rect(Rect{cap.x, cap.y + ui_.s(2), cap.w, cap.h}, vec4(0, 0, 0, 0.35f), ui_.s(5));
    ui_.rect(cap, vec4(1, 1, 1, 0.12f), ui_.s(5), 1, vec4(1, 1, 1, 0.18f));
    ui_.text(vec2(cap.x + ui_.s(7), cap.y + (cap.h - m.y) / 2), k, Font::SemiBold, 12, theme::text);
    x += cap.w + ui_.s(8);
    vec2 dm = ui_.text(vec2(x, cap.y + (cap.h - ui_.lineHeight(Font::Regular, 13)) / 2), d, Font::Regular, 13, theme::textDim);
    x += dm.x + ui_.s(20);
  }
}

void Game::drawTownLabels() {
  if (mode_ == Mode::Walk) return;
  vec2 S = ui_.size;
  if (map_.base.valid) {
    vec2 sp;
    float depth;
    vec3 p = map_.base.garage + vec3(0, 14, 0);
    if (cam_.project(p, S, sp, depth) && sp.y > ui_.s(70)) {
      float dist = glm::length(cam_.position - p);
      float a = std::clamp(1.5f - dist / 3000.f, 0.35f, 1.f);
      vec2 m = ui_.measure("Twoja baza", Font::Bold, 14);
      Rect pill{sp.x - (m.x + ui_.s(44)) / 2, sp.y - ui_.s(30), m.x + ui_.s(44), ui_.s(30)};
      ui_.shadow(pill, ui_.s(15), ui_.s(8), vec4(0, 0, 0, 0.35f * a));
      ui_.gradient(pill, vec4(1.0f, 0.78f, 0.32f, a), vec4(0.95f, 0.56f, 0.16f, a), ui_.s(15));
      ui_.icon(Rect{pill.x + ui_.s(10), pill.y + ui_.s(6), ui_.s(18), ui_.s(18)}, Icon::RadioTower, vec4(0.12f, 0.08f, 0.02f, a));
      ui_.text(vec2(pill.x + ui_.s(34), pill.y + (pill.h - m.y) / 2), "Twoja baza", Font::Bold, 14, vec4(0.12f, 0.08f, 0.02f, a));
      ui_.rect(Rect{sp.x - ui_.s(1), sp.y, ui_.s(2), ui_.s(12)}, vec4(1, 0.7f, 0.3f, 0.8f * a));
    }
  }
  for (auto& t : map_.towns) {
    vec3 p = t.position + vec3(0, 30, 0);
    vec2 sp;
    float depth;
    if (!cam_.project(p, S, sp, depth)) continue;
    float dist = glm::length(cam_.position - p);
    if (dist < t.radius * 0.5f || dist > 6500 || sp.x < -200 || sp.x > S.x + 200 || sp.y < ui_.s(70) || sp.y > S.y) continue;
    float a = std::clamp(1.4f - dist / 5000.f, 0.3f, 1.f);
    bool city = t.kind == "miasto";
    std::string name = t.name;
    if (city) name = upperPl(name);
    float px = city ? 20 : 15;
    ui_.textShadowed(vec2(sp.x, sp.y - ui_.s(36)), name, Font::Bold, px, vec4(1, 1, 1, a), Align::Center);
    std::string pop = fmtInt(t.population) + " mieszk.";
    vec2 m = ui_.measure(pop, Font::Medium, 11);
    Rect pill{sp.x - (m.x + ui_.s(28)) / 2, sp.y - ui_.s(10), m.x + ui_.s(28), ui_.s(20)};
    ui_.rect(pill, vec4(0.05f, 0.07f, 0.1f, 0.65f * a), ui_.s(10), 1, vec4(1, 1, 1, 0.12f * a));
    ui_.icon(Rect{pill.x + ui_.s(7), pill.y + ui_.s(4), ui_.s(12), ui_.s(12)}, Icon::Users, vec4(theme::accent.r, theme::accent.g, theme::accent.b, a));
    ui_.text(vec2(pill.x + ui_.s(22), pill.y + (pill.h - m.y) / 2), pop, Font::Medium, 11, vec4(0.9f, 0.92f, 0.95f, a));
  }
}

void Game::drawMinimap(Rect r) {
  ui_.glass(r, ui_.s(14));
  Rect img = r.inset(ui_.s(8));
  ui_.image(img, minimapTex_, vec4(1), vec4(0, 0, 1, 1), ui_.s(9));
  auto toS = [&](vec3 p) {
    return vec2(img.x + (p.x + map_.size / 2) / map_.size * img.w, img.y + (p.z + map_.size / 2) / map_.size * img.h);
  };
  for (auto& t : map_.towns) {
    vec2 q = toS(t.position);
    float rr = t.kind == "miasto" ? ui_.s(4) : ui_.s(2.5f);
    ui_.rect(Rect{q.x - rr, q.y - rr, rr * 2, rr * 2}, t.kind == "miasto" ? theme::accent : vec4(1), rr);
  }
  if (map_.base.valid) {
    vec2 q = toS(map_.base.garage);
    float rb = ui_.s(9);
    ui_.rect(Rect{q.x - rb, q.y - rb, rb * 2, rb * 2}, theme::accent, ui_.s(4), 1, vec4(0, 0, 0, 0.5f));
    ui_.icon(Rect{q.x - rb + ui_.s(2), q.y - rb + ui_.s(2), rb * 2 - ui_.s(4), rb * 2 - ui_.s(4)}, Icon::RadioTower, vec4(0.12f, 0.08f, 0.02f, 1));
  }
  for (auto& L : biz_) {   // firmy z naszym łączem; większy znacznik: montaż czeka na gracza
    if (L.state < 1) continue;
    const bool todo = L.state == 1 && L.self;
    const vec2 q = toS(todo && !L.near ? siteTop(L.from) : L.p);
    const float rb = ui_.s(todo ? 5.f : 2.5f);
    ui_.rect(Rect{q.x - rb, q.y - rb, rb * 2, rb * 2}, todo ? theme::accent2 : vec4(0.f, 0.85f, 0.9f, 1), ui_.s(1.5f), 1, vec4(0, 0, 0, 0.6f));
  }
  vec3 focus = mode_ == Mode::Walk ? walk_.pos : op_.target;
  vec2 f = toS(focus);
  vec3 fw = cam_.forward();
  vec2 dir = glm::normalize(vec2(fw.x, fw.z) + vec2(1e-5f, 0));
  for (int k = 1; k <= 5; k++) {
    vec2 q = f + dir * ui_.s(4.f * k);
    float rr = ui_.s(2.2f - k * 0.25f);
    ui_.rect(Rect{q.x - rr, q.y - rr, rr * 2, rr * 2}, vec4(theme::accent2.r, theme::accent2.g, theme::accent2.b, 1.f - k * 0.15f), rr);
  }
  float rr = ui_.s(5);
  ui_.rect(Rect{f.x - rr, f.y - rr, rr * 2, rr * 2}, vec4(1), rr, ui_.s(2), theme::accent2);
  // północ
  Rect nr{img.x + img.w / 2 - ui_.s(10), img.y + ui_.s(6), ui_.s(20), ui_.s(18)};
  ui_.rect(nr, vec4(0, 0, 0, 0.5f), ui_.s(5));
  ui_.text(vec2(nr.x + nr.w / 2, nr.y + ui_.s(2)), "N", Font::Bold, 11, theme::text, Align::Center);
  // kliknięcie w minimapę przenosi widok
  if (ui_.hovered(img)) {
    ui_.wantMouse = true;
    if (ui_.mouseDown && mode_ == Mode::Operator && state_ == State::Playing) {
      float x = (ui_.mouse.x - img.x) / img.w * map_.size - map_.size / 2;
      float z = (ui_.mouse.y - img.y) / img.h * map_.size - map_.size / 2;
      op_.tTarget = vec3(x, map_.heightAt(x, z), z);
    }
  }
}

void Game::drawHud() {
  vec2 S = ui_.size;
  // --- górny pasek: trzy „wyspy” ze szkła unoszące się nad mapą
  const float m = ui_.s(12), ih = ui_.s(58), rad = ui_.s(16);
  float bh = m + ih;
  bool walk = mode_ == Mode::Walk;
  ui_.shadow(Rect{-S.x * 0.1f, -ui_.s(120), S.x * 1.2f, ui_.s(150)}, 0, ui_.s(70), vec4(0, 0, 0, 0.35f));
  const vec4 gTop(0.07f, 0.09f, 0.12f, 0.70f), gBot(0.04f, 0.05f, 0.07f, 0.80f);
  auto vdiv = [&](float x, float y) { ui_.rect(Rect{x, y + ui_.s(12), 1, ih - ui_.s(24)}, vec4(1, 1, 1, 0.08f)); };

  // lewa wyspa: firma + wskaźniki
  struct Stat { Icon ic; vec4 col; std::string label, value; };
  std::vector<Stat> stats = {
      {Icon::Wallet, theme::accent, "Budżet", fmtInt(long(money_)) + " zł"},
      {Icon::Users, theme::accent2, "Klienci", fmtInt(clients_)},
      {Icon::Signal, vec4(0.38f, 0.86f, 0.52f, 1), "Zasięg (w budynkach)", std::to_string(int(coverage_ + 0.5f)) + "%"},
  };
  float nameW = std::max(ui_.measure(opName_, Font::Bold, 16).x, ui_.measure(map_.name, Font::Medium, 12).x);
  float lw = ui_.s(14) + ui_.s(38) + ui_.s(12) + nameW + ui_.s(20);
  std::vector<float> sw;
  for (auto& st : stats) {
    float w = ui_.s(34) + ui_.s(10) + std::max(ui_.measure(st.value, Font::Bold, 16).x, ui_.measure(st.label, Font::Medium, 11).x) + ui_.s(22);
    sw.push_back(w);
    lw += w;
  }
  Rect L{m, m, lw, ih};
  ui_.glass(L, rad, gTop, gBot);
  float x = L.x + ui_.s(14);
  Rect logo{x, L.y + (ih - ui_.s(38)) / 2, ui_.s(38), ui_.s(38)};
  ui_.gradient(logo, vec4(1.0f, 0.80f, 0.36f, 1), vec4(0.95f, 0.55f, 0.16f, 1), ui_.s(11));
  ui_.icon(logo.inset(ui_.s(9)), Icon::RadioTower, vec4(0.12f, 0.08f, 0.02f, 1));
  x += ui_.s(38) + ui_.s(12);
  ui_.text(vec2(x, L.y + ui_.s(11)), opName_, Font::Bold, 16, theme::text);
  ui_.text(vec2(x, L.y + ui_.s(32)), map_.name, Font::Medium, 12, theme::textDim);
  x += nameW + ui_.s(20);
  for (size_t i = 0; i < stats.size(); i++) {
    auto& st = stats[i];
    vdiv(x, L.y);
    float sx = x + ui_.s(14);
    Rect ic{sx, L.y + (ih - ui_.s(34)) / 2, ui_.s(34), ui_.s(34)};
    ui_.rect(ic, vec4(st.col.r, st.col.g, st.col.b, 0.14f), ui_.s(10));
    ui_.icon(ic.inset(ui_.s(8)), st.ic, st.col);
    float tx = sx + ui_.s(34) + ui_.s(10);
    ui_.text(vec2(tx, L.y + ui_.s(10)), st.value, Font::Bold, 16, theme::text);
    ui_.text(vec2(tx, L.y + ui_.s(32)), st.label, Font::Medium, 11, theme::textDim);
    x += sw[i];
  }

  // prawa wyspa: tryb, baza, ustawienia, menu
  float bsz = ui_.s(40);
  std::string modeLabel = walk ? "Widok operatora" : "Spacer po mapie";
  float mw = ui_.s(44) + ui_.measure(modeLabel, Font::SemiBold, 15).x + ui_.s(28);
  float rw = ui_.s(9) + mw + ui_.s(10) + 5 * bsz + 4 * ui_.s(4) + ui_.s(9);
  Rect R{S.x - m - rw, m, rw, ih};
  ui_.glass(R, rad, gTop, gBot);
  float rx = R.x + ui_.s(9), by = R.y + (ih - bsz) / 2;
  if (ui_.button("hud_mode", Rect{rx, by, mw, bsz}, modeLabel, walk ? Icon::Map : Icon::Footprints, true))
    setMode(walk ? Mode::Operator : Mode::Walk);
  rx += mw + ui_.s(10);
  if (ui_.iconButton("hud_base", Rect{rx, by, bsz, bsz}, Icon::House, false, "Twoja baza (H)") && !walk) goToBase(false);
  rx += bsz + ui_.s(4);
  if (ui_.iconButton("hud_wiring", Rect{rx, by, bsz, bsz}, Icon::Route, wiringOpen_, "Schemat podłączeń (J)")) toggleWiring();
  rx += bsz + ui_.s(4);
  if (ui_.iconButton("hud_tut", Rect{rx, by, bsz, bsz}, Icon::Info, tutOn_, "Poradnik krok po kroku")) {
    tutOn_ = !tutOn_;
    tutHidden_ = false;
    tutWelcome_ = false;
  }
  rx += bsz + ui_.s(4);
  if (ui_.iconButton("hud_set", Rect{rx, by, bsz, bsz}, Icon::Settings, false, "Ustawienia")) {
    overlay_ = Overlay::Settings;
    win_.setCursorCaptured(false);
  }
  rx += bsz + ui_.s(4);
  if (ui_.iconButton("hud_menu", Rect{rx, by, bsz, bsz}, Icon::Menu, false, "Menu (Esc)")) {
    state_ = State::Paused;
    win_.setCursorCaptured(false);
  }

  // środkowa wyspa: czas + prędkość symulacji
  std::string tlabel = clock_.timeLabel(), dlabel = clock_.dateLabel() + "  ·  " + env_.weatherLabel();
  float tw = std::max(ui_.measure(tlabel, Font::Bold, 22).x, ui_.measure(dlabel, Font::Medium, 12).x);
  float segW = 5 * ui_.s(36) + ui_.s(8);
  float cw = ui_.s(16) + ui_.s(22) + ui_.s(12) + tw + ui_.s(18) + segW + ui_.s(10);
  float cxs = S.x / 2 - cw / 2;
  cxs = std::clamp(cxs, L.x + L.w + m, R.x - m - cw);
  Rect C{cxs, m, cw, ih};
  if (C.x + C.w <= R.x - m + 1) {
    ui_.glass(C, rad, gTop, gBot);
    float cx = C.x + ui_.s(16);
    ui_.icon(Rect{cx, C.y + (ih - ui_.s(22)) / 2, ui_.s(22), ui_.s(22)}, Icon::Clock, theme::textDim);
    cx += ui_.s(22) + ui_.s(12);
    ui_.text(vec2(cx, C.y + ui_.s(6)), tlabel, Font::Bold, 22, theme::text);
    ui_.text(vec2(cx, C.y + ui_.s(34)), dlabel, Font::Medium, 12, theme::textDim);
    cx += tw + ui_.s(18);
    Rect seg{cx, C.y + (ih - ui_.s(40)) / 2, segW, ui_.s(40)};
    ui_.rect(seg, vec4(0, 0, 0, 0.25f), ui_.s(11), 1, vec4(1, 1, 1, 0.06f));
    const Icon sp[] = {Icon::Pause, Icon::Play, Icon::FastForward, Icon::ChevronsRight, Icon::Gauge};
    const char* tips[] = {"Pauza (Spacja)", "1× – minuta gry na sekundę (1)", "2× – 10 minut na sekundę (2)", "3× – godzina na sekundę (3)",
                          "4× – 6 godzin na sekundę: czekanie na budowę i pomiary (4)"};
    float bx = seg.x + ui_.s(4);
    for (int i = 0; i < 5; i++) {
      if (ui_.iconButton("speed" + std::to_string(i), Rect{bx, seg.y + ui_.s(4), ui_.s(36), ui_.s(32)}, sp[i], clock_.speed == i, tips[i]))
        clock_.speed = i;
      bx += ui_.s(36);
    }
  }

  // podpowiedzi klawiszy
  if (walk) {
    drawWalkHud();
    drawBizHud();
    drawKeyHints(vec2(ui_.s(20), S.y - ui_.s(44)), {{"WASD", "ruch"}, {"E", "użyj"}, {"1 2", "narzędzia"}, {"G", "upuść"}, {"R", "zwiń kabel"}, {"LPM", hasShovel_ ? "kop" : "—"}, {"PPM", hasShovel_ ? "zasyp" : "—"}, {"V", "operator"}});
    float r = ui_.s(3);
    ui_.rect(Rect{S.x / 2 - r, S.y / 2 - r, r * 2, r * 2}, vec4(1, 1, 1, 0.85f), r, 1, vec4(0, 0, 0, 0.5f));
    if (!win_.cursorCaptured()) {
      vec2 m = ui_.measure("Kliknij, aby sterować widokiem", Font::Medium, 14);
      Rect t{S.x / 2 - m.x / 2 - ui_.s(16), S.y * 0.6f, m.x + ui_.s(32), ui_.s(36)};
      ui_.glass(t, ui_.s(10));
      ui_.text(vec2(S.x / 2, t.y + (t.h - m.y) / 2), "Kliknij, aby sterować widokiem", Font::Medium, 14, theme::text, Align::Center);
    }
  } else {
    drawToast();
    drawKeyHints(vec2(ui_.s(20), S.y - ui_.s(44)), {{"WASD", "przesuwanie"}, {"Q E", "obrót"}, {"Kółko", "zoom"}, {"PPM", "przeciąganie"}, {"V", "spacer"}});
  }

  float ms = ui_.s(250);
  drawMinimap(Rect{S.x - ms - ui_.s(20), S.y - ms - ui_.s(20), ms, ms});

  // informacja o miejscu pod kursorem
  if (cursorValid_ && !walk && !(tutOn_ && !tutHidden_)) {
    const Town* near = nullptr;
    float best = 1e9f;
    for (auto& t : map_.towns) {
      float d = glm::length(vec2(cursorHit_.x - t.position.x, cursorHit_.z - t.position.z));
      if (d < t.radius * 1.2f && d < best) {
        best = d;
        near = &t;
      }
    }
    Rect card{ui_.s(20), bh + ui_.s(16), ui_.s(260), near ? ui_.s(96) : ui_.s(64)};
    ui_.glass(card, ui_.s(12));
    float y = card.y + ui_.s(14);
    if (near) {
      ui_.icon(Rect{card.x + ui_.s(16), y + ui_.s(1), ui_.s(18), ui_.s(18)}, near->kind == "miasto" ? Icon::Building : Icon::House, theme::accent);
      ui_.text(vec2(card.x + ui_.s(44), y), near->name, Font::Bold, 16, theme::text);
      y += ui_.s(28);
      ui_.text(vec2(card.x + ui_.s(16), y), std::string(near->kind == "miasto" ? "Miasto" : "Wieś") + "  ·  " + fmtInt(near->population) + " mieszkańców",
               Font::Medium, 13, theme::textDim);
      y += ui_.s(22);
    } else {
      ui_.icon(Rect{card.x + ui_.s(16), y + ui_.s(1), ui_.s(16), ui_.s(16)}, Icon::Mountain, theme::accent);
      ui_.text(vec2(card.x + ui_.s(42), y), "Teren", Font::SemiBold, 14, theme::text);
      y += ui_.s(24);
    }
    char buf[96];
    std::snprintf(buf, sizeof(buf), "Wysokość %.0f m n.p.m.", cursorHit_.y + 180);
    ui_.text(vec2(card.x + ui_.s(16), y), buf, Font::Regular, 12, theme::textFaint);
  }

  if (showFps_) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%.0f FPS   teren %d   obiekty %d   impostory %d", fps_, renderer_.stats.chunks, renderer_.stats.instances,
                  renderer_.stats.impostors);
    ui_.text(vec2(S.x - ui_.s(20), bh + ui_.s(10)), buf, Font::Medium, 12, theme::textFaint, Align::Right);
  }
}

// test AC_TEST: gracz idzie z odciętym końcem przewodu 230 V od bębna do frontu szafy i wpina go w prostownik
void Game::testAcCable() {
  const auto& G = map_.base.station;
  Rope& r = ropes_[size_t(acTestRope_)];
  int f = frameNo_;
  if (f == 5) {
    mode_ = Mode::Walk;
    walk_.pos = vec3(G.drumAC.x, wq_.groundHeight(G.drumAC.x, G.drumAC.z, G.drumAC.y + 1.f), G.drumAC.z);
    walk_.vel = vec3(0);
    holdRope_ = acTestRope_;
    holdEnd_ = 1;
  }
  if (f > 5 && holdRope_ == acTestRope_) {
    vec3 tgt = G.cabFront + glm::normalize(G.cabFront - G.cabPos) * 0.4f;
    vec2 d(tgt.x - walk_.pos.x, tgt.z - walk_.pos.z);
    float l = glm::length(d);
    walk_.yaw = std::atan2(-(G.cabPos.x - walk_.pos.x), -(G.cabPos.z - walk_.pos.z));
    walk_.pitch = -0.35f;
    if (l > 0.05f) {
      vec2 st = d / l * std::min(l, 0.05f);
      walk_.pos.x += st.x;
      walk_.pos.z += st.y;
    }
    if (l < 0.06f && f > 200) {
      size_t before = r.p.size();
      r.b = {2, acTestPort_};
      holdRope_ = -1;
      for (int k = 0; k < 120; k++) updateRopes(1.f / 60.f);
      size_t mid = r.p.size();
      trimLongRope(r);
      LOG("ac test: dojście do szafy – kabel %zu węzłów (%.1f m), po wpięciu i dopasowaniu %zu (%.1f m)", mid, r.seg * (mid - 1),
          r.p.size(), r.seg * (r.p.size() - 1));
      (void)before;
      NetState ns = computeNetwork();
      LOG("ac test: prąd z licznika %d", int(ns.psuAC));
      {
        vec3 pa, pb;
        portWorld("meter.ac", pa);
        portWorld(acTestPort_, pb);
        LOG("ac test: licznik→prostownik w linii prostej %.1f m", glm::length(pb - pa));
        mat4 Fi = glm::inverse(glm::rotate(glm::translate(mat4(1), G.cabPos), G.cabRot, vec3(0, 1, 0)));
        for (size_t i = 0; i < r.p.size(); i += 2) {
          vec3 q = vec3(Fi * vec4(r.p[i], 1));
          LOG("  węzeł %zu: nad gruntem %.2f, w szafie (%.2f %.2f %.2f)", i, r.p[i].y - wq_.groundHeight(r.p[i].x, r.p[i].z, r.p[i].y + 0.3f), q.x, q.y, q.z);
        }
      }
      acTestRope_ = -1;
      // do zrzutu: krok w tył i w bok, widok na szafę i przewód
      vec3 bk = glm::normalize(G.cabFront - G.cabPos);
      vec3 sd(-bk.z, 0, bk.x);
      walk_.pos += bk * 1.8f + sd * 1.2f;
      walk_.yaw = std::atan2(-(G.cabPos.x - walk_.pos.x), -(G.cabPos.z - walk_.pos.z));
      walk_.pitch = -0.45f;
    }
  }
}

// test BURY_TEST (z --load): rów pod przewodem 230 V w bazie, kabel opada na dno, zasypanie go zakopuje
void Game::testBury() {
  static int rope = -1;
  static vec2 ha, hb;
  int f = frameNo_;
  if (f == 5) {
    activateStation(-1, true);
    for (int i = 0; i < int(ropes_.size()); i++)
      if (ropes_[size_t(i)].type == 3 && !ropes_[size_t(i)].routed) rope = i;
    if (rope < 0) { LOG("bury test: brak przewodu 230 V w bazie"); return; }
    const Rope& r = ropes_[size_t(rope)];
    // najdłuższy odcinek leżący na ziemi poza garażem: środek kabla
    int n = int(r.p.size()), i0 = n / 2 - 8, i1 = n / 2 + 8;
    ha = vec2(r.p[size_t(i0)].x, r.p[size_t(i0)].z);
    hb = vec2(r.p[size_t(i1)].x, r.p[size_t(i1)].z);
    Hole h;
    h.a = ha;
    h.b = hb;
    h.radius = 0.42f;
    h.depth = 0.55f;
    h.mound = (ha + hb) * 0.5f + vec2(1.2f, 0);
    holes_.push_back(h);
    vec2 c = (ha + hb) * 0.5f;
    walk_.pos = vec3(c.x + 6.f, map_.heightAt(c.x + 6.f, c.y), c.y);   // gracz z dala (stacja bazy aktywna)
    setMode(Mode::Operator);
    op_.set(vec3(c.x, map_.heightAt(c.x, c.y), c.y), 0.6f, 0.75f, 4.5f, true);
    LOG("bury test: rów %.1f m pod kablem (%d węzłów)", glm::length(hb - ha), n);
  }
  if (rope < 0) return;
  auto report = [&](const char* tag) {
    const Rope& r = ropes_[size_t(rope)];
    int inTr = 0, bur = 0;
    float low = 1e9f;
    for (size_t i = 0; i < r.p.size(); i++) {
      if (segDist(vec2(r.p[i].x, r.p[i].z), ha, hb) > 0.35f) continue;
      inTr++;
      bur += r.isBuried(int(i));
      low = std::min(low, r.p[i].y - map_.heightAt(r.p[i].x, r.p[i].z));
    }
    LOG("bury test %s: w rowie %d węzłów, zakopanych %d, najniżej %.2f m względem terenu, rowów %zu", tag, inTr, bur, low, holes_.size());
  };
  if (f == 200) report("po opadnięciu");
  if (f == 210 || f == 220 || f == 230) {
    vec2 c = (ha + hb) * 0.5f;
    applyDig(vec3(c.x, map_.heightAt(c.x, c.y), c.y), true);
    report("po zasypaniu");
  }
  if (f == 400) report("po 170 klatkach");
}

// test FIBER_TEST (z SITE_TEST=3 SITE_STAY=top): światłowód z bębna – wpięcie w RRU na podeście, drugi koniec w ręce,
// zejście do szafy, wpięcie w BBU (kabel sam się wydłuża i układa)
void Game::testFiber() {
  const auto& S = map_.base.station;
  static int rope = -1;
  int f = frameNo_;
  auto rpt = [&](const char* tag) {
    if (rope < 0 || rope >= int(ropes_.size())) return;
    const Rope& r = ropes_[size_t(rope)];
    float lo = 1e9f, far = 0;
    for (auto& q : r.p) {
      lo = std::min(lo, q.y - wq_.groundHeight(q.x, q.z, q.y + 0.3f));
      far = std::max(far, glm::length(vec2(q.x - S.cabPos.x, q.z - S.cabPos.z)));
    }
    LOG("fiber test %s: końce %d/%d (%s / %s), w ręce %d (koniec %d), węzłów %zu (%.1f m), ułożony %d, najdalej od szafy %.1f m", tag, r.a.att, r.b.att,
        r.a.port.c_str(), r.b.port.c_str(), int(holdRope_ == rope), holdEnd_, r.p.size(), r.seg * (r.p.size() - 1), int(r.routed), far);
  };
  if (std::getenv("JUMPER_TEST")) {   // jumper RF z torby: oba końce w ręce, RRU ANT1 → antena sektora A
    std::string ant;
    for (size_t i = 0; i < S.slots.size() && i < slotDevice_.size(); i++)
      if (S.slots[i].id == "sec0_ant2") ant = slotDevice_[i];
    auto jr = [&](const char* tag) {
      if (rope < 0 || rope >= int(ropes_.size())) return;
      const Rope& r = ropes_[size_t(rope)];
      float lo = 1e9f;
      for (auto& q : r.p) lo = std::min(lo, q.y - S.platformH);
      LOG("jumper test %s: końce %d/%d (%s / %s), w ręce %d, najniżej %.2f m względem podestu, długość %.1f m", tag, r.a.att, r.b.att, r.a.port.c_str(),
          r.b.port.c_str(), int(holdRope_ == rope), lo, r.seg * (r.p.size() - 1));
    };
    if (f == 8) {
      Rope r;
      r.type = 5;
      r.color = 4;
      r.seg = 0.1f;
      int nn = int(2.0f / r.seg) + 1;
      r.maxNodes = nn;
      vec3 hp = handPos();
      for (int k = 0; k < nn; k++) {
        vec3 q = hp - vec3(0, k * r.seg * 0.6f, 0);
        r.p.push_back(q);
        r.prev.push_back(q);
      }
      r.a.att = 1;
      r.b.att = 1;
      ropes_.push_back(r);
      rope = int(ropes_.size()) - 1;
      holdRope_ = rope;
      holdEnd_ = 0;
    }
    if (f == 20) testPlugKey_ = fiberRru_ + ".ant1";
    if (f == 60) jr("po wpięciu w RRU (40 klatek)");
    if (f == 62) testPlugKey_ = ant + ".lb1";
    if (f == 64) jr("po wpięciu w antenę");
    if (f == 150) {
      jr("po 90 klatkach");
      NetState ns = computeNetwork();
      LOG("jumper test: sektor A %s", ns.sec[0].bands.c_str());
    }
    return;
  }
  if (f == 8) {
    Rope r;
    r.longCable = true;
    r.type = 4;
    r.seg = 0.3f;
    r.color = 4;
    r.maxNodes = int(80.f / r.seg);
    vec3 hp = handPos(), dp = drumOf(r);
    for (int k = 0; k < 4; k++) {
      vec3 q = glm::mix(hp, dp, k / 3.f);
      r.p.push_back(q);
      r.prev.push_back(q);
    }
    r.a.att = 1;
    r.b.att = 3;
    ropes_.push_back(r);
    rope = int(ropes_.size()) - 1;
    holdRope_ = rope;
    holdEnd_ = 0;
  }
  if (f == 20) testPlugKey_ = fiberRru_ + ".cpri";
  if (f == 22) rpt("po wpięciu w RRU");
  if (f > 30 && f < 90) {   // „schodzi” z wieży i idzie do szafy
    vec3 t = S.cabFront + glm::normalize(S.cabFront - S.cabPos) * 0.5f;
    vec3 s0 = vec3(S.ladderTop.x, S.platformH, S.ladderTop.z);
    float u = (f - 30) / 60.f;
    vec3 p = u < 0.5f ? glm::mix(s0, S.ladderBottom, u * 2.f) : glm::mix(S.ladderBottom, t, (u - 0.5f) * 2.f);
    walk_.pos = vec3(p.x, u < 0.5f ? p.y : wq_.groundHeight(p.x, p.z, p.y + 1.f), p.z);
    climbing_ = u < 0.5f;
    if (std::getenv("FIBER_LOOK") && u >= 0.5f) {   // test: spojrzenie z dołu na wieżę (kabel na trasie)
      vec3 lb = S.ladderBottom - walk_.pos;
      walk_.yaw = std::atan2(-lb.x, -lb.z);
      walk_.pitch = 0.55f;
    }
  }
  if (f == 90) {
    climbing_ = false;
    cabOpen_ = true;
    cabT_ = 1;
    rpt("przy szafie");
    testPlugKey_ = fiberBbu_ + ".cpri3";
  }
  if (f == 92) rpt("po wpięciu w BBU");
  if (f == 200) rpt("po 100 klatkach");
}
