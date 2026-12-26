#include "world/map.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <json.hpp>

using json = nlohmann::json;

static vec3 v3(const json& j) { return vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>()); }

// siedziby (assets/office): modele dopisane do siatek mapy, kolizje, podłogi, komputery i szyldy każdego poziomu
template <class F>
static void readOffice(const std::string& dir, F&& loadMeshes, std::vector<OfficeLevel>& out) {
  std::string txt;
  if (!core::readFile(dir + "/office.json", txt) || !loadMeshes(dir, false, "office")) {
    LOG("Brak modeli siedziby (%s)", dir.c_str());
    return;
  }
  const json j = json::parse(txt)["poziomy"];
  for (int n = 1; j.contains(std::to_string(n)); n++) {
    const json& q = j[std::to_string(n)];
    OfficeLevel L;
    auto arr = [](const json& a, auto& v) { for (size_t i = 0; i < v.size(); i++) v[i] = a[i]; };
    for (auto& a : q["kolizje"]) arr(a, L.boxes.emplace_back());
    for (auto& a : q["podlogi"]) arr(a, L.floors.emplace_back());
    for (auto& a : q["wnetrza"]) arr(a, L.rooms.emplace_back());
    for (auto& a : q["drzwi"]) arr(a, L.doors.emplace_back());
    for (auto& a : q["komputery"]) L.computers.push_back(v3(a));
    for (auto& a : q["szyldy"]) L.signs.push_back({v3(a["p"]), a["h"], a["w"], a["gl"]});
    out.push_back(L);
  }
}

bool MapData::load(const std::string& d) {
  dir = d;
  std::string txt;
  if (!core::readFile(dir + "/map.json", txt)) return false;
  json m = json::parse(txt);
  name = m.value("name", "Mapa");
  size = m["size"];
  res = m["resolution"];
  cell = m["cell"];
  heightMin = m["heightMin"];
  heightMax = m["heightMax"];

  std::vector<uint8_t> raw;
  if (!core::readBinary(dir + "/" + m["heightmap"].get<std::string>(), raw)) return false;
  heights.resize(raw.size() / 4);
  std::memcpy(heights.data(), raw.data(), raw.size());

  title = m.value("title", title);
  // wspólne modele (domy, drzewa, sprzęt) leżą przy pierwszej mapie; pozostałe mają tylko swoje drogi, wodę i wyjątki
  auto loadMeshes = [&](const std::string& from, bool protoOnly, const char* file = "meshes") {
  std::vector<uint8_t> bin;
  if (!core::readBinary(from + "/" + file + ".bin", bin)) return false;
  const size_t shift = meshBin.size();
  meshBin.insert(meshBin.end(), bin.begin(), bin.end());
  std::string mj;
  core::readFile(from + "/" + file + ".json", mj);
  json meshes_j = json::parse(mj)["meshes"];
  for (auto& [mname, info] : meshes_j.items()) {
    if (protoOnly && !info.value("proto", 0)) continue;
    MeshInfo mi;
    mi.name = mname;
    mi.bmin = v3(info["bounds"][0]);
    mi.bmax = v3(info["bounds"][1]);
    for (auto& s : info["submeshes"]) {
      SubMesh sm;
      auto& mat = s["material"];
      sm.material.name = mat["name"];
      sm.material.color = v3(mat["color"]);
      sm.material.tint = mat.value("tint", 0) != 0;
      sm.material.rough = mat.value("rough", 0.8f);
      sm.material.emissive = mat.value("emissive", 0.f);
      if (mat.contains("kind")) {
        sm.material.kind = mat["kind"];
        sm.material.tex = mat.value("tex", "");
        sm.material.metal = mat.value("metal", 0.f);
        sm.material.tile = mat.value("tile", 1.f);
        sm.material.emis = mat.value("emis", 0.f);
        sm.material.bake = mat.value("bake", 0) != 0;
      }
      sm.count = s["count"];
      sm.position = s["position"].get<size_t>() + shift;
      sm.normal = s["normal"].get<size_t>() + shift;
      if (s.contains("index")) sm.index = s["index"].get<size_t>() + shift;
      if (s.contains("uv")) {
        sm.uv = s["uv"].get<size_t>() + shift;
        sm.hasUV = true;
      }
      mi.subs.push_back(sm);
    }
    meshes[mname] = mi;
  }
  return true;
  };
  if (std::string pf = m.value("protoFrom", std::string()); !pf.empty() && !loadMeshes(dir + "/../" + pf, true)) return false;
  if (!loadMeshes(dir, false)) return false;
  readOffice(dir + "/../../office", loadMeshes, base.offices);
  // dokładne modele radii i anten (Blender: tools/blender/radia.py i anteny.py), wspólne dla map – zastępują modele z mapy
  std::vector<std::string> packs;
  for (const char* n : {"radia", "anteny", "radiolinie"})
    if (loadMeshes(dir + "/../../" + n, false, n)) packs.push_back(dir + "/../../" + n + "/" + n + ".json");

  std::vector<uint8_t> inst;
  if (!core::readBinary(dir + "/" + m["instances"]["file"].get<std::string>(), inst)) return false;
  instances.resize(inst.size() / 4);
  std::memcpy(instances.data(), inst.data(), inst.size());
  instStride = m["instances"].value("stride", 6);
  for (auto& g : m["instances"]["groups"]) groups.push_back({g["proto"], g["offset"], g["count"]});

  for (auto& s : m["static"]) statics.push_back({s["mesh"], s["kind"], 0});
  for (auto& w : m["water"]) {
    if (w.contains("level")) waterLevels.push_back(w["level"]);
    for (auto& s : statics)
      if (s.mesh == w["mesh"].get<std::string>() && w.contains("level")) s.level = w["level"];
  }
  for (auto& t : m["towns"]) towns.push_back({t["name"], t["kind"], t["population"], t["radius"], v3(t["position"])});
  for (auto& r : m["roads"]) {
    Road road{r["name"], r["cls"], r["halfWidth"], {}};
    for (auto& p : r["points"]) road.points.push_back(v3(p));
    roads.push_back(road);
  }
  for (auto& r : m.value("futureRoads", json::array())) {
    Road road{r["name"], r["cls"], r["halfWidth"], {}, r["year"], r["title"], r["town"]};
    for (auto& p : r["points"]) road.points.push_back(v3(p));
    futureRoads.push_back(road);
  }
  spawn = v3(m["spawn"]["position"]);
  if (m.contains("base") && !m["base"].is_null()) {
    auto& b = m["base"];
    base.valid = true;
    base.name = b.value("name", "Baza");
    base.position = v3(b["position"]);
    base.garage = v3(b["garage"]);
    base.rotation = b.value("rotation", 0.f);
    if (b.contains("colliders"))
      for (auto& c : b["colliders"])
        base.colliders.push_back({c[0].get<float>(), c[1].get<float>(), c[2].get<float>(), c[3].get<float>(), c[4].get<float>(),
                                  c.size() > 5 ? c[5].get<float>() : 0.f});
    if (b.contains("door")) base.door = v3(b["door"]);
    if (b.contains("shovel")) base.shovel = v3(b["shovel"]);
    if (b.contains("rack")) base.rack = v3(b["rack"]);
    if (b.contains("computer")) base.computer = v3(b["computer"]);
    if (b.contains("lamp")) base.lamp = v3(b["lamp"]);
    base.provider = b.value("provider", "");
    if (b.contains("station")) {
      auto& st = b["station"];
      StationData& S = base.station;
      S.valid = true;
      S.ladderBottom = v3(st["ladder_bottom"]);
      S.ladderTop = v3(st["ladder_top"]);
      for (int i = 0; i < 3; i++) S.platform[i] = v3(st["platform"][i]);
      S.platformN = 3;
      S.platformH = st["platform_h"];
      S.cabPos = v3(st["cabinet"]["pos"]);
      S.cabFront = v3(st["cabinet"]["front"]);
      for (auto& sl : st["cabinet"]["slots"]) S.slots.push_back({sl["id"], sl["accepts"], sl["units"], v3(sl["origin"])});
      for (auto& p : st["cabinet"]["ddf"]) S.ddf.push_back({p["id"], p["name"], v3(p["pos"]), p.value("type", "rj45")});
      for (auto& d : st["devices"]) {
        DeviceDef dd;
        dd.id = d["id"];
        dd.name = d["name"];
        dd.proto = d["proto"];
        dd.category = d.value("category", dd.id);
        dd.units = d["units"];
        dd.box = d.value("box", "item_box");
        dd.model = d.value("model", "");
        for (auto& p : d["ports"]) {
          dd.ports.push_back({p["id"], p["name"]});
          dd.portLocal.push_back(v3(p["local"]));
          dd.portType.push_back(p.value("type", "rj45"));
          dd.portDirLocal.push_back(p.contains("dir") ? v3(p["dir"]) : vec3(0, 0, 1));
        }
        S.devices.push_back(dd);
      }
      for (auto& it : st["items"]) S.items.push_back({it["id"], v3(it["pos"])});
      S.patchSource = v3(st["patch_source"]);
      S.drum = v3(st["drum"]);
      if (st.contains("drum_ac")) S.drumAC = v3(st["drum_ac"]);
      if (st.contains("garage_slots"))
        for (auto& sl : st["garage_slots"]) S.slots.push_back({sl["id"], sl["accepts"], sl["units"], v3(sl["origin"]), true});
      if (st.contains("tower_slots"))
        for (auto& sl : st["tower_slots"]) {
          StationSlot s{sl["id"], sl["accepts"], sl["units"], v3(sl["origin"])};
          s.tower = true;
          s.rot = sl.value("rot", 0.f);
          s.sector = sl.value("sector", -1);
          S.slots.push_back(s);
        }
      // sprzęt i wieże są wspólne dla wszystkich map (z tej samej co modele 3D)
      json shared;
      if (std::string pf = m.value("protoFrom", std::string()); !pf.empty()) {
        std::string t;
        if (core::readFile(dir + "/../" + pf + "/map.json", t)) shared = json::parse(t)["base"]["station"];
      }
      const json& lib = shared.is_object() ? shared : static_cast<const json&>(st);
      json models = lib.contains("models") ? lib["models"] : json::object();
      for (auto& pack : packs)
        if (std::string t; core::readFile(pack, t)) models.update(json::parse(t)["models"]);
      {
        for (auto& [proto, ports] : models.items()) {
          DeviceDef t;
          t.proto = proto;
          for (auto& p : ports) {
            t.ports.push_back({p["id"], p["name"]});
            t.portLocal.push_back(v3(p["local"]));
            t.portType.push_back(p.value("type", "rj45"));
            t.portDirLocal.push_back(p.contains("dir") ? v3(p["dir"]) : vec3(0, 0, 1));
          }
          S.models[proto] = t;
        }
      }
      if (lib.contains("towers"))
        for (auto& [proto, t] : lib["towers"].items()) {
          TowerType tt;
          tt.height = t.value("height", 30.f);
          tt.mount = t.value("mount", tt.height - 1.f);
          tt.legR = t.value("legR", 1.f);
          tt.legs = t.value("legs", 3);
          for (auto& p : t["pipes"]) tt.pipes.push_back(vec3(float(p[0]), 0.f, -float(p[1])));   // Blender (x, y) -> silnik (x, -z)
          tt.ladder = vec3(float(t["ladder"][0]), 0.f, -float(t["ladder"][1]));
          tt.ladderDir = vec3(float(t["ladderDir"][0]), 0.f, -float(t["ladderDir"][1]));
          auto L = [](const json& p) { return vec3(float(p[0]), float(p[2]), -float(p[1])); };   // Blender -> silnik (lokalnie)
          if (t.contains("platform") && t.contains("yard")) {
            tt.station = true;
            for (auto& p : t["platform"]) tt.platform.push_back(L(p));
            tt.platformH = t["platform_h"];
            for (auto& sl : t["tower_slots"]) {
              StationSlot s{sl["id"], sl["accepts"], 0, L(sl["origin"])};
              s.tower = true;
              s.rot = sl.value("rot", 0.f);
              s.sector = sl.value("sector", -1);
              tt.slots.push_back(s);
            }
            for (auto& r : t["sector_routes"]) {
              std::vector<vec3> rr;
              for (auto& p : r) rr.push_back(L(p));
              tt.sectorRoutes.push_back(rr);
            }
            tt.hoistTop = L(t["hoist"]["top"]);
            tt.hoistBottom = L(t["hoist"]["bottom"]);
            tt.hoistWinch = L(t["hoist"]["winch"]);
            tt.jumperSource = L(t["jumper_source"]);
            tt.ladderBottom = L(t["ladder_bottom"]);
            tt.ladderTop = L(t["ladder_top"]);
            tt.trayBottom = L(t["tray_bottom"]);
            tt.trayTop = L(t["tray_top"]);
            auto& y = t["yard"];
            tt.yardSize = y["size"];
            tt.cab = L(y["cab"]);
            tt.meter = L(y["meter"]);
            tt.meterDir = L(y["meter_dir"]);
            tt.drumFiber = L(y["drum_fiber"]);
            tt.drumDC = L(y["drum_dc"]);
            tt.drumAC = L(y["drum_ac"]);
          }
          for (auto& q : t.value("prof", json::array())) tt.prof.push_back(vec2(float(q[0]), float(q[1])));
          tt.tenantZ = t.value("tenant_z", std::vector<float>{});
          tt.tenantRing = t.value("tenant_ring", 0.f);
          tt.tenantOff = t.value("tenant_off", 0.75f);
          S.towers[proto] = tt;
        }
      if (st.contains("growth"))
        for (auto& g : st["growth"]) {
          GrowthHouse h;
          h.proto = g["proto"];
          h.town = g["town"];
          h.pos = vec3(float(g["x"]), 0.f, -float(g["y"]));
          h.year = g["year"];
          h.pop = g["pop"];
          S.growth.push_back(h);
        }
      if (st.contains("van")) {
        auto& v = st["van"];
        auto& V = S.van;
        V.valid = true;
        for (int i = 0; i < 4; i++) V.wheels[i] = v3(v["wheels"][i]);
        V.doorL = v3(v["door_l"]); V.doorR = v3(v["door_r"]); V.slide = v3(v["slide"]);
        V.rearL = v3(v["rear_l"]); V.rearR = v3(v["rear_r"]); V.steer = v3(v["steer"]);
        V.eye = v3(v["eye"]); V.exit = v3(v["exit"]); V.cargo = v3(v["cargo"]);
        V.wheelbase = v.value("wheelbase", 3.3f);
        V.wheelR = v.value("wheel_r", 0.34f);
        V.spawn = v3(v["spawn"]); V.gate = v3(v["gate"]); V.drop = v3(v["drop"]);
        V.spawnRot = v.value("spawn_rot", 0.f);
      }
      if (st.contains("drum_fiber")) S.drumFiber = v3(st["drum_fiber"]);
      if (st.contains("drum_dc")) S.drumDC = v3(st["drum_dc"]);
      if (st.contains("jumper_source")) S.jumperSource = v3(st["jumper_source"]);
      if (st.contains("hoist")) {
        S.hasHoist = true;
        S.hoistTop = v3(st["hoist"]["top"]);
        S.hoistBottom = v3(st["hoist"]["bottom"]);
        S.hoistWinch = v3(st["hoist"]["winch"]);
      }
      if (st.contains("cable_route")) {
        for (auto& p : st["cable_route"]) S.cableRoute.push_back(v3(p));
        for (auto& r : st["sector_routes"]) {
          std::vector<vec3> rr;
          for (auto& p : r) rr.push_back(v3(p));
          S.sectorRoutes.push_back(rr);
        }
      }
    }
    if (b.contains("rack_devices"))
      for (auto& d : b["rack_devices"]) {
        RackDevice dev{d["id"], d["name"], d.value("units", 1), {}};
        for (auto& p : d["ports"]) {
          RackPort rp{p["id"], p["name"], v3(p["pos"]), p.value("type", "rj45")};
          if (p.contains("dir")) { rp.dir = glm::normalize(v3(p["dir"])); rp.hasDir = true; }
          dev.ports.push_back(rp);
        }
        base.rackDevices.push_back(dev);
      }
  }
  sunDir = glm::normalize(v3(m["sunDirection"]));
  LOG("Mapa '%s': %dx%d, %zu modeli, %zu instancji, %zu miejscowości, %zu dróg", name.c_str(), res, res,
      meshes.size(), instances.size() / instStride, towns.size(), roads.size());
  return true;
}

float MapData::heightAt(float x, float z) const {
  float fx = std::clamp((x + size / 2) / cell, 0.f, res - 1.001f);
  float fz = std::clamp((z + size / 2) / cell, 0.f, res - 1.001f);
  int i = int(fx), j = int(fz);
  float tx = fx - i, tz = fz - j;
  const float* h = heights.data();
  float a = h[j * res + i], b = h[j * res + i + 1], c = h[(j + 1) * res + i], d = h[(j + 1) * res + i + 1];
  // dokładnie ta sama powierzchnia co siatka terenu w renderze (terrain.cpp: przekątna naprzemiennie w szachownicę),
  // a nie interpolacja dwuliniowa – przy oczku 4 m różnica sięga kilkunastu cm i kable/koła „wchodziły” pod trawę
  if (((i + j) & 1) == 0) {   // przekątna b–c
    if (tx + tz <= 1.f) return a + (b - a) * tx + (c - a) * tz;
    return d + (c - d) * (1.f - tx) + (b - d) * (1.f - tz);
  }
  // przekątna a–d
  if (tx >= tz) return a + (b - a) * tx + (d - b) * tz;
  return a + (c - a) * tz + (d - c) * tx;
}

vec3 MapData::normalAt(float x, float z) const {
  float e = cell;
  float l = heightAt(x - e, z), r = heightAt(x + e, z), u = heightAt(x, z - e), d = heightAt(x, z + e);
  return glm::normalize(vec3(l - r, 2 * e, u - d));
}

bool MapData::inside(float x, float z, float margin) const {
  float h = size / 2 - margin;
  return x >= -h && x <= h && z >= -h && z <= h;
}

bool MapData::raycast(vec3 o, vec3 d, vec3& hit, float maxDist) const {
  if (o.y < heightAt(o.x, o.z)) return false;
  float t = 0, prev = 0, step = 2;
  while (t < maxDist) {
    prev = t;
    t += step;
    vec3 p = o + d * t;
    if (!inside(p.x, p.z, -3000)) return false;
    if (p.y < heightAt(p.x, p.z)) {
      float a = prev, b = t;
      for (int k = 0; k < 24; k++) {
        float m = (a + b) / 2;
        vec3 q = o + d * m;
        if (q.y < heightAt(q.x, q.z)) b = m;
        else a = m;
      }
      vec3 q = o + d * ((a + b) / 2);
      if (!inside(q.x, q.z)) return false;
      hit = vec3(q.x, heightAt(q.x, q.z), q.z);
      return true;
    }
    step = std::min(step * 1.03f, 25.f);
  }
  return false;
}

// ------------------------------------------------------------------ WorldQuery

static constexpr float GRID = 32.f;

template <class T>
void WorldQuery::insert(std::unordered_map<int64_t, std::vector<T>>& g, float x0, float z0, float x1, float z1, const T& v) {
  for (int j = int(std::floor(z0 / GRID)); j <= int(std::floor(z1 / GRID)); j++)
    for (int i = int(std::floor(x0 / GRID)); i <= int(std::floor(x1 / GRID)); i++) g[key(i, j)].push_back(v);
}

void WorldQuery::addRoad(const Road& r) {
  for (size_t k = 0; k + 1 < r.points.size(); k++) {
    Seg s{r.points[k], r.points[k + 1], r.halfWidth};
    float mg = r.halfWidth + 2.5f;
    insert(roads_, std::min(s.a.x, s.b.x) - mg, std::min(s.a.z, s.b.z) - mg, std::max(s.a.x, s.b.x) + mg, std::max(s.a.z, s.b.z) + mg, s);
  }
}

const Town* MapData::mainCity() const {
  const Town* best = nullptr;
  for (auto& t : towns)
    if (!best || (t.kind == "miasto" && (best->kind != "miasto" || t.population > best->population))) best = &t;
  return best;
}

void WorldQuery::build(const MapData& m) {
  map = &m;
  for (auto& r : m.roads) addRoad(r);
  addBaseColliders(m);
  for (auto& g : m.groups) {
    auto it = m.meshes.find(g.proto);
    if (it == m.meshes.end()) continue;
    const MeshInfo& mi = it->second;
    bool tree = g.proto.rfind("tree", 0) == 0;
    // obiekty bazy mają dokładne kolidery z mapy (plac musi być dostępny)
    if (g.proto.rfind("base_", 0) == 0 || g.proto.rfind("wieza_", 0) == 0) continue;
    if (g.proto == "fence_wood" || g.proto == "power_pole") {
      for (int k = 0; k < g.count; k++) {
        const float* d = &m.instances[size_t(g.offset + k) * m.instStride];
        if (g.proto == "power_pole") {
          Circle c{d[0], d[2], 0.3f};
          insert(trees_, d[0] - 1, d[2] - 1, d[0] + 1, d[2] + 1, c);
        } else {
          Box b{d[0], d[2], 6.0f, 0.12f, std::cos(d[3]), std::sin(d[3]), d[1] + 1.3f};
          insert(boxes_, d[0] - 6.2f, d[2] - 6.2f, d[0] + 6.2f, d[2] + 6.2f, b);
        }
      }
      continue;
    }
    for (int k = 0; k < g.count; k++) {
      const float* d = &m.instances[size_t(g.offset + k) * m.instStride];
      float x = d[0], y = d[1], z = d[2], rot = d[3], s = d[4];
      if (tree) {
        Circle c{x, z, 0.35f * s + 0.1f};
        insert(trees_, x - 1, z - 1, x + 1, z + 1, c);
      } else if (s > 0.f) {
        addBuilding(mi, x, y, z, rot, s);
      }
    }
  }
}

void WorldQuery::clearOffice() {
  for (auto& [k, v] : boxes_) v.erase(std::remove_if(v.begin(), v.end(), [](const Box& b) { return b.office; }), v.end());
  for (auto& f : floors_)
    if (f.office) f.half = vec2(-1);   // miejsce zostaje: inne podłogi mają stałe numery (paka auta)
}

void WorldQuery::addOfficeBox(vec2 c, vec2 half, float rot, float y0, float y1, int door) {
  const float r = std::hypot(half.x, half.y);
  insert(boxes_, c.x - r, c.y - r, c.x + r, c.y + r, Box{c.x, c.y, half.x, half.y, std::cos(rot), std::sin(rot), y1, door, y0, true});
}

void WorldQuery::addOfficeFloor(vec2 c, vec2 half, float rot, float h) {
  const Floor n{c, half, std::cos(rot), std::sin(rot), h, 0.f, true};
  for (auto& f : floors_)
    if (f.office && f.half.x < 0) { f = n; return; }
  floors_.push_back(n);
}

void WorldQuery::addBaseColliders(const MapData& m) {
  size_t i = 0;
  for (auto& c : m.base.colliders) {
    if (i++ < 8) continue;   // ściany, brama, biurko i szafa blaszaka – dokłada je siedziba (office.cpp), bo znikają po rozbudowie
    Box b{c[0], c[1], c[2], c[3], std::cos(c[4]), std::sin(c[4]), 1e9f, c[5] > 0.5f ? 1 : 0};
    float r = std::hypot(c[2], c[3]);
    insert(boxes_, c[0] - r, c[1] - r, c[0] + r, c[1] + r, b);
  }
}

float WorldQuery::roadHeight(float x, float z, bool& found) const {
  found = false;
  auto it = roads_.find(key(int(std::floor(x / GRID)), int(std::floor(z / GRID))));
  if (it == roads_.end()) return 0;
  float best = -1e9f;
  for (auto& s : it->second) {
    vec2 a(s.a.x, s.a.z), b(s.b.x, s.b.z), p(x, z);
    vec2 e = b - a;
    float t = std::clamp(glm::dot(p - a, e) / std::max(glm::dot(e, e), 1e-6f), 0.f, 1.f);
    float dist = glm::length(p - (a + e * t));
    float ry = s.a.y + (s.b.y - s.a.y) * t + 0.25f;
    if (dist <= s.hw + 0.3f) {
      best = std::max(best, ry);
      found = true;
    } else if (dist < s.hw + 1.8f) {
      // pobocze: łagodne zejście z asfaltu na teren (bez progu pod kołami)
      float k = (dist - s.hw - 0.3f) / 1.5f;
      float g = map->heightAt(x, z);
      if (ry > g - 0.5f && ry < g + 1.0f) {
        best = std::max(best, glm::mix(ry, g, k * k * (3 - 2 * k)));
        found = true;
      }
    }
  }
  return best;
}

void WorldQuery::setPlatform(const vec3* pts, int n, float h, bool rails) {
  platN_ = std::clamp(n, 3, 4);
  for (int i = 0; i < platN_; i++) plat_[i] = vec2(pts[i].x, pts[i].z);
  platH_ = h;
  hasPlat_ = true;
  if (!rails) return;
  // barierki wzdłuż krawędzi podestu (blokują tylko na wysokości podestu)
  for (int i = 0; i < platN_; i++) {
    vec2 a = plat_[i], b = plat_[(i + 1) % platN_];
    vec2 c = (a + b) * 0.5f, d = b - a;
    float len = glm::length(d);
    float rot = std::atan2(-d.y, d.x);  // lokalne X wzdłuż krawędzi
    Box bx{c.x, c.y, len / 2, 0.06f, std::cos(rot), std::sin(rot), h + 1.1f, false, h - 0.3f};
    float r = len / 2 + 0.2f;
    insert(boxes_, c.x - r, c.y - r, c.x + r, c.y + r, bx);
  }
}

void WorldQuery::addBuilding(const MeshInfo& mi, float x, float y, float z, float rot, float s) {
  Box b{x, z, std::max(std::abs(mi.bmin.x), std::abs(mi.bmax.x)) * s * 0.92f,
        std::max(std::abs(mi.bmin.z), std::abs(mi.bmax.z)) * s * 0.92f, std::cos(rot), std::sin(rot), y + mi.bmax.y * s};
  float r = std::hypot(b.hx, b.hz);
  insert(boxes_, x - r, z - r, x + r, z + r, b);
}

void WorldQuery::addWall(vec2 a, vec2 b, float half, float top) {
  vec2 m = (a + b) * 0.5f, d = b - a;
  float L = glm::length(d);
  if (L < 1e-3f) return;
  d /= L;
  Box bx{m.x, m.y, L * 0.5f, half, d.x, -d.y, top};
  float r = L * 0.5f + half;
  insert(boxes_, m.x - r, m.y - r, m.x + r, m.y + r, bx);
}

void WorldQuery::addPost(float x, float z, float r) {
  Circle c{x, z, r};
  insert(trees_, x - r, z - r, x + r, z + r, c);
}

int WorldQuery::addFloor(vec2 center, vec2 half, float rot, float h, float ramp) {
  floors_.push_back({center, half, std::cos(rot), std::sin(rot), h, ramp});
  return int(floors_.size()) - 1;
}

void WorldQuery::moveFloor(int idx, vec2 center, vec2 half, float rot, float h) {
  if (idx < 0 || idx >= int(floors_.size())) return;
  floors_[size_t(idx)] = {center, half, std::cos(rot), std::sin(rot), h};
}

float WorldQuery::groundHeight(float x, float z, float feetY) const {
  // podest wieży najpierw: stojąc na górze jesteś nad placem/posadzką, ale liczy się podest
  if (hasPlat_ && feetY > platH_ - 0.7f) {
    auto sideOf = [](vec2 p, vec2 a, vec2 b) { return (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x); };
    vec2 p(x, z);
    bool neg = false, pos = false;
    for (int i = 0; i < platN_; i++) {
      float d = sideOf(p, plat_[i], plat_[(i + 1) % platN_]);
      neg |= d < 0;
      pos |= d > 0;
    }
    if (!(neg && pos)) return platH_;
  }
  // posadzki (garaż, plac stacji, cokół szafy) – nakładające się: wygrywa najwyższa
  float fl = -1e9f;
  for (auto& f : floors_) {
    float dx = x - f.c.x, dz = z - f.c.y;
    float lx = dx * f.co - dz * f.si, lz = dx * f.si + dz * f.co;
    // plac stacji (z podjazdem) to pełna płyta do gruntu – stoi się na niej zawsze; inne posadzki tylko z góry
    if (std::abs(lx) <= f.half.x && std::abs(lz) <= f.half.y && (feetY > f.h - 0.6f || f.ramp > 0)) fl = std::max(fl, f.h);
    else if (f.ramp > 0) {
      // podjazd: wokół posadzki teren łagodnie podnosi się do jej poziomu (plac stacji na pochyłym terenie)
      float e = std::max(std::abs(lx) - f.half.x, std::abs(lz) - f.half.y);
      if (e > 0 && e < f.ramp) {
        float t = map->heightAt(x, z);
        float hr = f.h + (t - f.h) * (e / f.ramp);
        if (hr > t) fl = std::max(fl, hr);
      }
    }
  }
  if (fl > -1e8f) return std::max(map->heightAt(x, z), fl);
  float t = map->heightAt(x, z);
  if (deform) t += deform->sample(x, z);
  if (holes)
    for (auto& h : *holes)
      if (segDist(vec2(x, z), h.a, h.b) < h.radius - 0.05f) {
        vec2 c = (h.a + h.b) * 0.5f;
        return map->heightAt(c.x, c.y) - h.depth;
      }
  bool f;
  float r = roadHeight(x, z, f);
  if (f && r > t - 0.5f && feetY > r - 1.2f) return std::max(r, t);
  return t;
}

vec2 WorldQuery::collide(vec2 p, float radius, float feetY) const {
  int64_t k = key(int(std::floor(p.x / GRID)), int(std::floor(p.y / GRID)));
  auto bi = boxes_.find(k);
  if (bi != boxes_.end()) {
    for (auto& b : bi->second) {
      if (feetY > b.top) continue;
      if (feetY + 1.8f < b.minY) continue;
      if ((b.door == 1 && doorOpen_) || (b.door == 2 && slideOpen_)) continue;
      float dx = p.x - b.x, dz = p.y - b.z;
      float lx = dx * b.c - dz * b.s, lz = dx * b.s + dz * b.c;
      float cx = std::clamp(lx, -b.hx, b.hx), cz = std::clamp(lz, -b.hz, b.hz);
      float ox = lx - cx, oz = lz - cz;
      float d = std::hypot(ox, oz);
      if (d >= radius) continue;
      float nlx, nlz;
      if (d < 1e-5f) {
        float px = b.hx - std::abs(lx), pz = b.hz - std::abs(lz);
        if (px < pz) { nlx = (lx >= 0 ? 1 : -1) * (b.hx + radius); nlz = lz; }
        else { nlx = lx; nlz = (lz >= 0 ? 1 : -1) * (b.hz + radius); }
      } else {
        nlx = cx + ox / d * radius;
        nlz = cz + oz / d * radius;
      }
      p.x = b.x + nlx * b.c + nlz * b.s;
      p.y = b.z - nlx * b.s + nlz * b.c;
    }
  }
  auto ti = trees_.find(k);
  if (ti != trees_.end()) {
    for (auto& t : ti->second) {
      vec2 d = p - vec2(t.x, t.z);
      float l = glm::length(d), r = radius + t.r;
      if (l < r && l > 1e-5f) p = vec2(t.x, t.z) + d / l * r;
    }
  }
  return p;
}

// ------------------------------------------------------------------ odkształcalna gleba

void DeformField::set(int i, int j, float v) {
  if (std::abs(v) < 0.002f) pts.erase(key(i, j));
  else pts[key(i, j)] = v;
  int ti = tileOf(i), tj = tileOf(j);
  bool ei = (i - ti * TILE) == 0, ej = (j - tj * TILE) == 0;   // punkt na krawędzi należy też do sąsiada
  dirty.insert(key(ti, tj));
  if (ei) dirty.insert(key(ti - 1, tj));
  if (ej) dirty.insert(key(ti, tj - 1));
  if (ei && ej) dirty.insert(key(ti - 1, tj - 1));
}

float DeformField::sample(float x, float z) const {
  if (pts.empty()) return 0.f;
  float fx = x / CELL, fz = z / CELL;
  int i = int(std::floor(fx)), j = int(std::floor(fz));
  float u = fx - i, v = fz - j;
  float a = at(i, j), b = at(i + 1, j), c = at(i, j + 1), d = at(i + 1, j + 1);
  return (a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v;
}

void DeformField::relax(float k) {
  for (auto it = pts.begin(); it != pts.end();) {
    it->second *= k;
    int i = int(it->first >> 32), j = int(int32_t(it->first & 0xffffffff));
    int ti = tileOf(i), tj = tileOf(j);
    dirty.insert(key(ti, tj));
    if (std::abs(it->second) < 0.002f) it = pts.erase(it);
    else ++it;
  }
}
