#pragma once
// Renderer HDR: teren, obiekty (instancje + LOD + impostory), cienie kaskadowe, niebo HDRI, woda, post-process.

#include <memory>
#include <string>
#include <vector>
#include <unordered_map>
#include "gfx/gfx.h"
#include "render/camera.h"
#include "world/map.h"

struct FrameUBO {
  mat4 view, proj, viewProj, invViewProj;
  mat4 shadow[4];
  vec4 cascadeSplits;
  vec4 camPos;
  vec4 sunDir;
  vec4 sunColor;
  vec4 fogColor;
  vec4 fogParams;
  vec4 sh[9];
  vec4 screen;
  vec4 skyParams;
  vec4 wind;
  vec4 interiorA, interiorB[3], interiorY[3], office, lamp, misc;
  vec4 env, env2, skyTint;
};

struct GraphicsSettings {
  int shadowQuality = 2;      // 0 wył, 1 niskie (1024), 2 wysokie (2048), 3 ultra (4096)
  float shadowDistance = 900;
  float viewDistance = 1.0f;  // mnożnik odległości obiektów
  float renderScale = 1.0f;
  bool ssao = true;
  bool bloom = true;
  bool fxaa = true;
  int textureQuality = 1;     // 0 = 512, 1 = 1024, 2 = 2048
  float treeDetailDist = 170; // odległość pełnych modeli drzew
  float grassDistance = 55;   // 0 = trawa wyłączona
  int msaa = 2;               // 1, 2, 4
  bool autoScale = true;      // rozdzielczość świata dobierana do FPS (UI zawsze ostre)
  int preset = 2;             // 0 Fast, 1 Średni, 2 Wysoki, 3 Ultra, 4 Własny
};

/** gotowe profile jakości; Fast = najwięcej FPS przy wciąż dobrym wyglądzie */
inline void applyGraphicsPreset(GraphicsSettings& g, int p) {
  int tex = g.textureQuality;
  bool as = g.autoScale;
  g = GraphicsSettings{};
  g.autoScale = as;
  g.textureQuality = tex;
  g.preset = p;
  switch (p) {
    case 0:  // Fast
      g.shadowQuality = 1; g.shadowDistance = 380; g.viewDistance = 0.85f; g.treeDetailDist = 90;
      g.ssao = false; g.bloom = true; g.fxaa = true; g.msaa = 1; g.grassDistance = 32; break;
    case 1:  // Średni
      g.shadowQuality = 2; g.shadowDistance = 600; g.viewDistance = 1.0f; g.treeDetailDist = 130;
      g.ssao = true; g.fxaa = true; g.msaa = 1; g.grassDistance = 45; break;
    case 2:  // Wysoki
      g.shadowQuality = 2; g.shadowDistance = 900; g.viewDistance = 1.0f; g.treeDetailDist = 170;
      g.ssao = true; g.fxaa = true; g.msaa = 2; g.grassDistance = 55; break;
    case 3:  // Ultra
      g.shadowQuality = 3; g.shadowDistance = 1400; g.viewDistance = 1.3f; g.treeDetailDist = 260;
      g.ssao = true; g.fxaa = false; g.msaa = 4; g.grassDistance = 80; break;
    default: break;
  }
}


// ------------------------------------------------------------------ niebo
class Sky {
public:
  void init(const std::string& hdrPath, vec3 desiredSunDir);
  gfx::Texture tex;
  vec4 sh[9];
  vec3 sunDir{0, 1, 0};     // w świecie
  vec3 sunColor{1};
  float rotation = 0;       // obrót HDRI wokół Y
  vec3 horizon{0.6f};       // średni kolor przy horyzoncie (do mgły)
};

// ------------------------------------------------------------------ teren
class TerrainRenderer {
public:
  void init(const MapData& map, int texSize);
  void draw(const Camera& cam, const Frustum& fr, bool shadow, const mat4* lightVP, vec4 cursor, float grid);
  void setHoles(const std::vector<Hole>* holes) { holes_ = holes; }
  /** dziury w pobliżu punktu (do shaderów; max 48) */
  int nearHoles(vec3 eye, float radius, vec4* A, vec4* B, vec4* M, int maxN) const;
  void drawHoles(const Camera& cam);
  /** odkształcona gleba: przebudowa zmienionych kafli i rysowanie */
  void setDeform(DeformField* d) { deform_ = d; }
  void updateDeform();
  const gfx::Texture& deformMask() const { return mask_; }
  /** bez trawy w kole (np. żwirowy plac stacji) */
  void clearGrass(vec2 c, float r);
  void clearGrass(const std::vector<vec3>& circles);   // wiele kół naraz (x, z, promień): jeden odczyt i zapis maski
  int drawnChunks = 0;
  const gfx::Texture& heightTex() const { return height_; }
  const gfx::Texture& macroTex() const { return macro_; }
  const gfx::Texture& splat0Tex() const { return splat0_; }
  const gfx::Texture& splat1Tex() const { return splat1_; }
  const MapData* map() const { return map_; }

private:
  struct Chunk { int cx, cz; float minY, maxY; };
  struct Lod { GLuint vao; int count; int segs; };
  const MapData* map_ = nullptr;
  gfx::Shader shader_, shadowShader_;
  gfx::Texture height_, normal_, macro_, splat0_, splat1_, albedo_, nrm_, arm_;
  std::vector<Lod> lods_;
  std::vector<Chunk> chunks_;
  const std::vector<Hole>* holes_ = nullptr;
  gfx::Shader holeShader_;
  GLuint holeVAO_ = 0;
  void setHoleUniforms(gfx::Shader& s, vec3 eye);
  struct DTile { GLuint vao = 0, vbo = 0; int count = 0; bool active = false; float minY = 0, maxY = 0; float x0 = 0, z0 = 0; };
  std::unordered_map<int64_t, DTile> dtiles_;
  DeformField* deform_ = nullptr;
  gfx::Shader deformShader_, deformShadow_;
  gfx::Texture mask_;   // trawa przygnieciona w koleinach (2 m / piksel)
  std::vector<vec3> grassClear_;   // x, z, promień
  void applyGrassClear(int mx0, int mz0, int mw, std::vector<uint8_t>& m) const;
  void setTerrainUniforms(gfx::Shader& s, bool shadow, vec4 cursor, float grid);
  void drawDeform(const Frustum& fr, bool shadow, const mat4* lightVP, vec4 cursor, float grid, vec3 eye);
  float tile_[8];
  vec4 avg_[8];
};

// ------------------------------------------------------------------ trawa
class GrassRenderer {
public:
  void init();
  void draw(const Camera& cam, const TerrainRenderer& terrain, float radius);
  int blades = 0;

private:
  gfx::Shader shader_;
  GLuint vao_ = 0;
};

// ------------------------------------------------------------------ kable krosowe (rury generowane w shaderze)
struct CableDraw { vec3 a, b; vec3 color; };
class CableRenderer {
public:
  void init();
  void draw(const std::vector<CableDraw>& cables, vec3 front);
private:
  gfx::Shader shader_;
  GLuint vao_ = 0;
};

// ------------------------------------------------------------------ liny / kable 3D (siatka budowana co klatkę na CPU)
class RopeRenderer {
public:
  void init();
  /** still: siatka wysyłana tylko po zmianie rev; live: co klatkę. Wierzchołek: pos(3) normal(3) color(3) */
  void draw(const std::vector<float>& still, uint64_t rev, const std::vector<float>* live, const std::vector<std::pair<size_t, size_t>>* wipe, float glow = 0.f);
private:
  gfx::Shader shader_;
  GLuint vao_[2] = {}, vbo_[2] = {};
  uint64_t rev_ = 0;
  bool uploaded_ = false;
};

// ------------------------------------------------------------------ obiekty
struct MatDef {
  int kind = 4;      // jak w object.frag
  int layer = -1;
  vec3 color{1};
  bool tint = false;
  float tile = 3;
  float rough = 0.8f;
  int foliage = -1;  // 0 igły, 1 liście
  float metal = 1;   // mnożnik metaliczności z tekstury ARM
  float metalConst = 0;   // metal bez tekstury (kind 4)
  bool bake = false;      // światło wypalone w wierzchołkach (uv)
};

class ObjectRenderer {
public:
  void init(const MapData& map, int texSize);
  void bakeImpostors(class Renderer& r);
  /** budowa list widocznych instancji (kamera lub kaskada cienia) */
  void cull(const Frustum& fr, vec3 eye, float maxDistMul, bool shadow, float detailDist, float shadowRange);
  void drawInstances(bool shadow, const mat4* lightVP, vec3 lightDir);
  void drawRoads(const Frustum& fr, vec3 eye);
  /** nowa droga na mapie: work = plac budowy (sam żwir), potem asfalt */
  void showRoad(const std::string& mesh, bool work);
  void drawWater(GLuint sceneDepth);
  /** zmiana parametrów instancji w locie (np. otwieranie bramy, ukrycie podniesionej łopaty) */
  void setInstancePitch(const std::string& proto, float pitch);
  void setInstanceScale(const std::string& proto, float scale);
  /** skala jednej instancji najbliższej punktu (x, z) – np. dom, który jeszcze nie powstał = 0 */
  bool setInstanceScaleAt(const std::string& proto, vec2 xz, float scale);
  void setInstanceRot(const std::string& proto, float rot);
  /** model w ręce gracza (łopata) – dowolna macierz */
  void drawModel(const std::string& proto, const mat4& model, int pass = 0);   // pass 0: nieprzezroczyste, 1: tylko szyby
  void drawModelShadow(const std::string& proto, const mat4& model, const mat4& lightVP, vec3 lightDir);
  /** kula otaczająca model w świecie (środek, promień); false = nie ma takiego prototypu */
  bool modelSphere(const std::string& proto, const mat4& m, vec3& c, float& r);
  /** granice siatki prototypu (lokalnie) */
  bool protoBounds(const std::string& proto, vec3& mn, vec3& mx) const;
  int drawnInstances = 0, drawnImpostors = 0;

private:
  struct GpuSub { SubMesh info; MatDef mat; uint32_t first; bool detail = false; };   // detail: drobnica (ramy okien, parapety) – tylko z bliska
  struct Proto {
    std::string name;
    MeshInfo info;
    std::vector<GpuSub> subs;
    bool tree = false;
    float radius = 1, crownY = 8;
    float maxDist = 5000;
    int impostorIndex = -1;
  };
  struct Cell { int start, count; vec3 mn, mx; };
  struct Group {
    int proto;
    int offset, count;
    std::vector<Cell> cells;
    // listy widocznych instancji w bieżącym przebiegu
    std::vector<uint32_t> visFull, visFadeIn, visImp, visImpFade;
    size_t nDetail = 0;   // tyle pierwszych (najbliższych) z visFull dostaje też drobne elementy
    std::vector<std::pair<float, int>> order;   // komórki od najbliższej (robocze)
  };
  struct Impostor { gfx::Texture albedo, normal; int views = 8; };

  MatDef matFor(const MaterialInfo& m);
  void drawProtoMesh(Proto& p, const std::vector<uint32_t>& list, uint32_t base, bool shadow, const mat4* lightVP, float fade, size_t nDetail);

  const MapData* map_ = nullptr;
  gfx::Shader shader_, shadowShader_, bakeShader_, impShader_, impShadowShader_, waterShader_;
  GLuint meshSSBO_ = 0, instSSBO_ = 0, visSSBO_ = 0, emptyVAO_ = 0;
  size_t visCapacity_ = 0;
  gfx::Texture objAlbedo_, objNormal_, objARM_;
  gfx::Texture foliage_[2], foliageNrm_[2];
  gfx::Texture faceplates_, officeAtlas_;
  std::vector<Proto> protos_;
  std::unordered_map<std::string, int> protoIndex_;   // nazwa -> indeks (szybkie szukanie przy rysowaniu urządzeń)
  Proto* findProto(const std::string& name);
  std::vector<Group> groups_;
  std::vector<Impostor> impostors_;
  std::vector<std::pair<int, std::string>> statics_;   // indeks prototypu, rodzaj
  std::vector<int> staticProtos_;
  std::vector<uint32_t> upload_;
  std::vector<vec4> pos_;   // pozycje instancji (posortowane jak w SSBO)
  float detailDist_ = 170;
  float denseDist_ = 1e9f;   // w gęstym lesie: promień, w którym stoi FULL_TREES drzew – dalej impostory
};

// ------------------------------------------------------------------ renderer
/** stan otoczenia: pora dnia, pora roku, pogoda (liczone w grze) */
struct EnvParams {
  vec3 sunDir{0.4f, 0.8f, 0.3f};
  vec3 sunColor{1};
  float sunIntensity = 7.5f;
  vec3 skyTint{1};
  float stars = 0;
  float overcast = 0, snow = 0, wet = 0, autumn = 0, bare = 0, night = 0;
  float precip = 0;      // 0..1
  bool precipSnow = false;
  float flashlight = 0;
  float fogMul = 1;
  float exposure = 1;
  vec2 windDir{0.8f, 0.6f};
  float wind = 0.8f;
};

struct RenderParams {
  EnvParams env;
  vec4 interiorA{0}, interiorB[3]{}, interiorY[3]{}, lamp{0};   // B: środek i połowy boków (układ garażu), Y: od, do
  vec4 officeRect{0};
  float officeLamps = 0;                              // natężenie lamp wypalonych w modelach siedziby
  const std::vector<float>* signMesh = nullptr;       // szyld z nazwą operatora
  uint64_t signRev = 0;
  float signGlow = 0;
  float doorOpen = 0;
  bool viewModel = false;
  std::string viewModelProto;
  mat4 viewModelMatrix{1};
  const std::vector<Hole>* holes = nullptr;
  std::vector<CableDraw> cables;
  const std::vector<float>* ropeMesh = nullptr;   // siatka kabli (należy do gry)
  const std::vector<std::pair<size_t, size_t>>* ropeWipe = nullptr;   // fragmenty (pozycja, długość) do wymazania
  const std::vector<float>* ropeLive = nullptr;   // ruszające się kable, hak, koleiny – wysyłane co klatkę
  const std::vector<float>* fibMesh = nullptr;    // światłowody do stacji: kable na słupach, świeża ziemia nad wykopem
  uint64_t fibRev = 0;
  uint64_t ropeRev = 0;                            // zmienia się tylko po przebudowie siatki – wtedy wysyłamy ją do GPU
  std::vector<std::pair<std::string, mat4>> models;   // obiekty dynamiczne (urządzenia, kartony)
  vec3 rackFront{0, 0, 1};
  vec4 cursor{0};
  float grid = 0;
  float time = 0;
  vec3 shadowFocus{0};
};

class Renderer {
public:
  bool init(const MapData& map, const GraphicsSettings& gs);
  void resize(int w, int h);
  void render(Camera& cam, const RenderParams& p);
  std::string gpuProfile(int frames);
  /** zwraca teksturę LDR gotową do wyświetlenia (po FXAA rysowana w finalize) */
  void finalize(int winW, int winH);
  void applySettings(const GraphicsSettings& gs);

  GraphicsSettings settings;
  float dynScale = 1.f;   // mnożnik rozdzielczości z trybu automatycznego
  Sky sky;
  TerrainRenderer terrain;
  ObjectRenderer objects;
  GrassRenderer grass;
  CableRenderer cables;
  RopeRenderer ropes, fibers, signs;
  FrameUBO frame{};
  GLuint ubo = 0;
  float exposure = 1.0f;
  // rozmyta scena (do szklanych paneli UI)
  GLuint blurredScene() const;
  int width() const { return w_; }
  int height() const { return h_; }

  struct Stats { int chunks = 0, instances = 0, impostors = 0; double gpuMs = 0; } stats;

  void uploadFrame();
  void setupShadowMap();
  /** podgląd modelu z katalogu (komputer w biurze): render do osobnej tekstury, stałe oświetlenie studyjne */
  void renderPreview(const std::string& proto, float yaw, float pitch);
  GLuint previewTexture() const { return previewLdr_.fbo ? previewLdr_.color[0].id : 0; }

private:
  void renderShadows(Camera& cam, const RenderParams& p);
  void postProcess();

  int w_ = 0, h_ = 0;
  gfx::Framebuffer hdr_, ldr_, aoFb_, aoBlurFb_, sceneMS_, depthFb_;
  gfx::Framebuffer previewHdr_, previewLdr_;
  int msaa_ = 1;
  std::vector<gfx::Framebuffer> bloom_;
  gfx::Texture depthCopy_;
  GLuint shadowTex_ = 0, shadowFbo_[4] = {};
  int shadowSize_ = 0;
  struct CascadeState { bool valid = false; mat4 vp{1}; vec3 pos{0}, fwd{0}, sun{0}; float fov = 0, far = 0; int age = 0; } casc_[4];
  gfx::Shader weatherShader_;
  GLuint weatherVAO_ = 0;
  gfx::Shader skyShader_, ssaoShader_, blurShader_, bloomDown_, bloomUp_, composite_, fxaa_;
};
