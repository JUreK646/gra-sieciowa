#pragma once
#include <map>
// Dane mapy wyeksportowane z Blendera oraz zapytania o świat (wysokość, drogi, kolizje).

#include <array>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "core/core.h"

struct MaterialInfo {
  std::string name;
  vec3 color{0.8f};
  bool tint = false;
  float rough = 0.8f;
  float emissive = 0;
  // materiały siedziby (assets/office): pełny opis w pliku zamiast tabeli w kodzie
  int kind = -1;
  std::string tex;
  float metal = 0, tile = 1, emis = 0;
  bool bake = false;   // uv = światło wypalone w wierzchołkach (x = lampy, y = niebo)
};

struct SubMesh {
  MaterialInfo material;
  int count = 0;          // wierzchołki (trójkąty * 3)
  size_t position = 0;    // offsety w meshes.bin
  size_t normal = 0;
  size_t uv = 0;
  bool hasUV = false;
  size_t index = 0;       // siatka indeksowana (siedziba): count indeksów uint32 od tego miejsca; 0 = zwykłe trójkąty
};

struct MeshInfo {
  std::string name;
  std::vector<SubMesh> subs;
  vec3 bmin{0}, bmax{0};
};

struct InstanceGroupInfo {
  std::string proto;
  int offset = 0, count = 0;
};

struct Town {
  std::string name, kind;
  int population = 0;
  float radius = 200;
  vec3 position{0};
};

struct Road {
  std::string name, cls;
  float halfWidth = 4;
  std::vector<vec3> points;
  float year = 0;             // przyszła droga: rok otwarcia (0 = była od początku)
  std::string title, town;    // nazwa dla gracza („ul. Akacjowa”, „Obwodnica…”)
};

/** wykopana dziura w terenie (łopata) i kopczyk ziemi obok */
struct Hole {
  vec2 a, b;            // odcinek osi wykopu (a == b -> pojedynczy dołek)
  float radius = 0.45f, depth = 0.3f;
  vec2 mound{0};        // kopczyk wybranej ziemi
  float moundH = 0.1f, moundR = 0.4f;
};
inline float segDist(vec2 p, vec2 a, vec2 b) {
  vec2 e = b - a;
  float l2 = glm::dot(e, e);
  float t = l2 > 1e-8f ? std::clamp(glm::dot(p - a, e) / l2, 0.f, 1.f) : 0.f;
  return glm::length(p - (a + e * t));
}

struct RackPort { std::string id, name; vec3 pos{0}; std::string type = "rj45"; vec3 dir{0}; bool hasDir = false; };
struct RackDevice { std::string id, name; int units = 1; std::vector<RackPort> ports; };

struct StationSlot { std::string id, accepts; int units = 1; vec3 origin{0}; bool garage = false; bool tower = false; float rot = 0; int sector = -1; };
struct DeviceDef { std::string id, name, proto, category; int units = 1; std::vector<std::pair<std::string, std::string>> ports; std::vector<vec3> portLocal; std::vector<std::string> portType; std::vector<vec3> portDirLocal; std::string box = "item_box"; std::string model; };
struct TowerType {
  float height = 30, mount = 28, legR = 1;
  int legs = 3;
  std::vector<vec3> pipes;   // rury pod anteny (lokalnie, na wysokości montażu = 0)
  vec3 ladder{0}, ladderDir{1, 0, 0};
  // wzorzec stacji (lokalnie w układzie silnika, początek w środku podstawy wieży)
  bool station = false;
  std::vector<vec3> platform;
  float platformH = 0;
  std::vector<StationSlot> slots;
  std::vector<std::vector<vec3>> sectorRoutes;
  vec3 hoistTop{0}, hoistBottom{0}, hoistWinch{0}, jumperSource{0}, ladderBottom{0}, ladderTop{0}, trayBottom{0}, trayTop{0};
  // najemcy: promień nogi / trzonu na wysokości z (profil), dolne poziomy zestawów innych operatorów
  std::vector<vec2> prof;
  std::vector<float> tenantZ;
  float tenantRing = 0;    // słup: promień pierścienia ponad trzon (0 = kratownica, wysięgniki od nóg)
  float tenantOff = 0.75f; // kratownica: wysięg rury od nogi
  float radiusAt(float z) const {
    if (prof.empty()) return legR;
    for (size_t i = 1; i < prof.size(); i++)
      if (z <= prof[i].x) return glm::mix(prof[i - 1].y, prof[i].y, glm::clamp((z - prof[i - 1].x) / glm::max(prof[i].x - prof[i - 1].x, 1e-3f), 0.f, 1.f));
    return prof.back().y;
  }
  float yardSize = 0;
  vec3 cab{0}, meter{0}, meterDir{0, 0, 1}, drumFiber{0}, drumDC{0}, drumAC{0};
};

struct GrowthHouse { std::string proto, town; vec3 pos{0}; float year = 2005, pop = 3; };

struct StationData {
  bool valid = false;
  std::vector<GrowthHouse> growth;           // domy, które powstaną w kolejnych latach (rozwój miejscowości)
  std::map<std::string, TowerType> towers;   // wieże z katalogu (budowane na działkach)
  vec3 ladderBottom{0}, ladderTop{0};
  vec3 platform[4];
  int platformN = 3;
  float platformH = 0;
  vec3 cabPos{0}, cabFront{0};
  float cabRot = 0;                                // obrót szafy stacji (baza: obrót placu)
  std::vector<StationSlot> slots;
  std::vector<RackPort> ddf;
  std::vector<DeviceDef> devices;
  std::vector<std::pair<std::string, vec3>> items;
  vec3 patchSource{0}, drum{0}, drumAC{0}, drumFiber{0}, drumDC{0}, jumperSource{0};
  vec3 hoistTop{0}, hoistBottom{0}, hoistWinch{0};
  bool hasHoist = false;
  std::vector<vec3> cableRoute;                    // szafa -> most -> drabinka kablowa -> pod podest
  std::vector<std::vector<vec3>> sectorRoutes;     // pod podestem -> maszt sektora
  std::unordered_map<std::string, DeviceDef> models;   // wzorce portów modeli 3D (proto -> porty)
  struct Van {
    bool valid = false;
    vec3 wheels[4];                 // lokalnie: LP, PP, LT, PT
    vec3 doorL{0}, doorR{0}, slide{0}, rearL{0}, rearR{0}, steer{0}, eye{0}, exit{0}, cargo{0};
    float wheelbase = 3.3f, wheelR = 0.34f;
    vec3 spawn{0}, gate{0}, drop{0};
    float spawnRot = 0;
  } van;
};

/** siedziba firmy: jeden poziom rozbudowy bazy (układ garażu: x w prawo, y w głąb, z do góry od posadowienia) */
struct OfficeLevel {
  std::vector<std::array<float, 7>> boxes;    // x0, y0, x1, y1, z0, z1, brama
  std::vector<std::array<float, 5>> floors;   // x0, y0, x1, y1, z
  std::vector<std::array<float, 6>> rooms;    // wnętrza (bez deszczu): x0, y0, x1, y1, z0, z1
  std::vector<vec3> computers;
  struct Sign { vec3 p; float h, w, depth; };
  std::vector<Sign> signs;
  std::vector<std::array<float, 5>> doors;    // drzwi przesuwne: x, y, z, szerokość, kierunek
};

struct PlayerBase {
  bool valid = false;
  std::string name;
  vec3 position{0}, garage{0};
  float rotation = 0;
  std::vector<std::array<float, 6>> colliders;  // x, z, pół-szer., pół-głęb., obrót, typ (1 = brama)
  vec3 door{0}, shovel{0}, rack{0}, computer{0}, lamp{0};
  std::string provider;
  std::vector<RackDevice> rackDevices;   // od dołu szafy
  StationData station;
  std::vector<OfficeLevel> offices;   // poziomy 1, 2, 3 (0 = blaszak z mapy)
};

struct StaticObject {
  std::string mesh, kind;
  float level = 0;
};

class MapData {
public:
  bool load(const std::string& dir);

  std::string name, dir;
  float size = 4096, cell = 4;
  int res = 1025;
  float heightMin = 0, heightMax = 100;
  std::vector<float> heights;      // wiersz 0 = północ (z = -size/2)
  std::vector<uint8_t> meshBin;
  std::unordered_map<std::string, MeshInfo> meshes;
  std::vector<float> instances;    // [x y z rot scale tint pitch] * n
  int instStride = 7;
  std::vector<InstanceGroupInfo> groups;
  std::vector<StaticObject> statics;
  std::vector<Town> towns;
  std::vector<Road> roads;
  std::vector<Road> futureRoads;   // powstaną w kolejnych latach (rosnąco według roku)
  std::string title = "Dolina Wilgi";
  const Town* mainCity() const;    // największe miasto (siedziba gracza)
  std::vector<float> waterLevels;
  vec3 spawn{0};
  PlayerBase base;
  vec3 sunDir{0.4f, 0.8f, 0.3f};

  float heightAt(float x, float z) const;
  vec3 normalAt(float x, float z) const;
  bool inside(float x, float z, float margin = 0) const;
  bool raycast(vec3 o, vec3 d, vec3& hit, float maxDist = 9000) const;
};

/** Odkształcalna gleba: rzadka siatka co 25 cm z przesunięciem w pionie (koleiny, ślady stóp, wały ziemi).
 *  Kafle 8 x 8 m z niezerowymi punktami są rysowane osobno, ze szczegółową siatką. */
struct DeformField {
  static constexpr float CELL = 0.125f;   // 12,5 cm – opona ma ~21 cm szerokości
  static constexpr int TILE = 64;         // kafel 8 x 8 m
  std::unordered_map<int64_t, float> pts;
  std::unordered_set<int64_t> dirty;   // kafle do przebudowy siatki
  static int64_t key(int i, int j) { return (int64_t(i) << 32) ^ int64_t(uint32_t(j)); }
  static int tileOf(int i) { return i >= 0 ? i / TILE : -((-i + TILE - 1) / TILE); }
  float at(int i, int j) const {
    auto it = pts.find(key(i, j));
    return it == pts.end() ? 0.f : it->second;
  }
  void set(int i, int j, float v);
  float sample(float x, float z) const;
  void relax(float k);
};

/** Kolizje i powierzchnie do chodzenia (teren + drogi/mosty + budynki + pnie). */
class WorldQuery {
public:
  void build(const MapData& map);
  float roadHeight(float x, float z, bool& found) const;
  void addBaseColliders(const MapData& m);
  /** siedziba: kolizje i podłogi można zdjąć (przy rozbudowie) i dodać na nowo */
  void clearOffice();
  void addOfficeBox(vec2 c, vec2 half, float rot, float y0, float y1, int door);
  void addOfficeFloor(vec2 c, vec2 half, float rot, float h);
  void addRoad(const Road& r);
  float groundHeight(float x, float z, float feetY) const;
  vec2 collide(vec2 p, float radius, float feetY) const;
  void setDoorOpen(bool open) { doorOpen_ = open; }
  void setSlideOpen(bool open) { slideOpen_ = open; }
  /** podest na szczycie wieży (trójkąt) – powierzchnia do chodzenia + barierki */
  void setPlatform(const vec3* pts, int n, float h, bool rails = true);
  /** płaska podłoga (np. posadzka garażu, cokół szafy) – prostokąt obrócony o rot */
  int addFloor(vec2 center, vec2 half, float rot, float h, float ramp = 0.f);   // ramp: łagodny podjazd z terenu wokół posadzki (m)
  /** przesunięcie podłogi (np. paka jadącego Iveco) */
  void moveFloor(int idx, vec2 center, vec2 half, float rot, float h);
  /** słup / noga wieży (okrąg jak pień drzewa) */
  void addPost(float x, float z, float r);
  /** ściana / płot między punktami a i b (grubość 2*half, wysokość top) */
  void addWall(vec2 a, vec2 b, float half, float top);
  /** kolizja budynku z instancji (prostopadłościan z granic siatki) */
  void addBuilding(const MeshInfo& mi, float x, float y, float z, float rot, float s);
  const std::vector<Hole>* holes = nullptr;
  const DeformField* deform = nullptr;
  const MapData* map = nullptr;

private:
  struct Seg { vec3 a, b; float hw; };
  struct Box { float x, z, hx, hz, c, s, top; int door = 0;   /* 1 = brama garażu, 2 = drzwi przesuwne */ float minY = -1e9f; bool office = false; };
  vec2 plat_[4]{};
  int platN_ = 3;
  float platH_ = -1e9f;
  bool hasPlat_ = false;
  struct Floor { vec2 c, half; float co, si, h; float ramp = 0; bool office = false; };
  std::vector<Floor> floors_;
  bool doorOpen_ = false, slideOpen_ = false;
  struct Circle { float x, z, r; };
  static int64_t key(int i, int j) { return (int64_t(j) + 100000) * 200000 + (i + 100000); }
  template <class T>
  void insert(std::unordered_map<int64_t, std::vector<T>>& g, float x0, float z0, float x1, float z1, const T& v);
  std::unordered_map<int64_t, std::vector<Seg>> roads_;
  std::unordered_map<int64_t, std::vector<Box>> boxes_;
  std::unordered_map<int64_t, std::vector<Circle>> trees_;
};
