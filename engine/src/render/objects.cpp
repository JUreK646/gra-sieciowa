#include <algorithm>
#include <array>
#include <cmath>
#include <stb_image.h>
#include <stb_image_write.h>
#include <cstdlib>
#include "render/renderer.h"

static constexpr float CELL = 128.f;

// ------------------------------------------------------------------ tekstury liści z zachowaniem pokrycia alfa w mipmapach

static gfx::Texture loadFoliage(const std::string& diff, const std::string& alpha, int maxSize) {
  int w, h, n, aw, ah, an;
  uint8_t* d = stbi_load(diff.c_str(), &w, &h, &n, 3);
  uint8_t* a = stbi_load(alpha.c_str(), &aw, &ah, &an, 1);
  gfx::Texture t;
  if (!d || !a || aw != w || ah != h) {
    LOG("Brak tekstury liści %s", diff.c_str());
    if (d) stbi_image_free(d);
    if (a) stbi_image_free(a);
    return gfx::loadTexture(diff, gfx::TexKind::Color, maxSize);
  }
  std::vector<float> px(size_t(w) * h * 4);
  double avg[3] = {0, 0, 0}, cnt = 0;
  for (size_t i = 0; i < size_t(w) * h; i++) {
    float al = a[i] / 255.f;
    for (int c = 0; c < 3; c++) {
      float v = d[i * 3 + c] / 255.f;
      px[i * 4 + c] = std::pow(v, 2.2f);  // liniowo do filtrowania
      if (al > 0.5f) avg[c] += px[i * 4 + c];
    }
    if (al > 0.5f) cnt++;
    px[i * 4 + 3] = al;
  }
  stbi_image_free(d);
  stbi_image_free(a);
  // kolor w przezroczystych miejscach = średni kolor liści (brak ciemnych obwódek)
  for (size_t i = 0; i < size_t(w) * h; i++)
    if (px[i * 4 + 3] < 0.3f)
      for (int c = 0; c < 3; c++) px[i * 4 + c] = float(avg[c] / std::max(cnt, 1.0));
  // zmniejszenie do maxSize
  auto half = [](std::vector<float>& src, int& W, int& H) {
    int nw = std::max(W / 2, 1), nh = std::max(H / 2, 1);
    std::vector<float> o(size_t(nw) * nh * 4);
    for (int y = 0; y < nh; y++)
      for (int x = 0; x < nw; x++)
        for (int c = 0; c < 4; c++) {
          auto at = [&](int xx, int yy) { return src[(size_t(std::min(yy, H - 1)) * W + std::min(xx, W - 1)) * 4 + c]; };
          o[(size_t(y) * nw + x) * 4 + c] = 0.25f * (at(2 * x, 2 * y) + at(2 * x + 1, 2 * y) + at(2 * x, 2 * y + 1) + at(2 * x + 1, 2 * y + 1));
        }
    src.swap(o);
    W = nw;
    H = nh;
  };
  while (w > maxSize) half(px, w, h);
  const float thr = 0.45f;
  auto coverage = [&](const std::vector<float>& p, int W, int H, float scale) {
    size_t c = 0;
    for (size_t i = 0; i < size_t(W) * H; i++) c += p[i * 4 + 3] * scale > thr;
    return double(c) / (double(W) * H);
  };
  double target = coverage(px, w, h, 1.f);
  int levels = 1 + int(std::floor(std::log2(std::max(w, h))));
  t.w = w;
  t.h = h;
  glCreateTextures(GL_TEXTURE_2D, 1, &t.id);
  glTextureStorage2D(t.id, levels, GL_SRGB8_ALPHA8, w, h);
  std::vector<float> cur = px;
  int W = w, H = h;
  for (int lvl = 0; lvl < levels; lvl++) {
    float scale = 1.f;
    if (lvl > 0) {
      float lo = 0.5f, hi = 4.f;
      for (int k = 0; k < 14; k++) {
        float m = (lo + hi) / 2;
        if (coverage(cur, W, H, m) < target) lo = m;
        else hi = m;
      }
      scale = (lo + hi) / 2;
    }
    std::vector<uint8_t> out(size_t(W) * H * 4);
    for (size_t i = 0; i < size_t(W) * H; i++) {
      for (int c = 0; c < 3; c++) out[i * 4 + c] = uint8_t(std::clamp(std::pow(cur[i * 4 + c], 1 / 2.2f), 0.f, 1.f) * 255);
      out[i * 4 + 3] = uint8_t(std::clamp(cur[i * 4 + 3] * scale, 0.f, 1.f) * 255);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(t.id, lvl, 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, out.data());
    if (lvl + 1 < levels) half(cur, W, H);
  }
  glTextureParameteri(t.id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTextureParameteri(t.id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTextureParameteri(t.id, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTextureParameteri(t.id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTextureParameterf(t.id, GL_TEXTURE_MAX_ANISOTROPY, gfx::anisotropy());
  return t;
}

// ------------------------------------------------------------------ materiały

MatDef ObjectRenderer::matFor(const MaterialInfo& m) {
  MatDef d;
  const std::string& n = m.name;
  if (m.kind >= 0) {   // siedziba: pełny opis materiału z pliku
    static const std::unordered_map<std::string, int> LAYER = {{"plaster", 0}, {"brick", 1}, {"concrete", 2}, {"roof_tiles", 3}, {"roof_metal", 4}, {"planks", 5},
                                                               {"asphalt", 6}, {"pavement", 7}, {"gravel", 10}, {"dab", 11}, {"fornir", 12}, {"wykladzina", 13}, {"gres", 14}};
    d.kind = m.kind;
    d.color = m.kind == 6 ? m.color * m.emis : m.color;
    d.rough = m.kind == 6 ? 1.f : m.rough;
    d.tile = m.kind == 9 ? m.emis : m.tile;
    d.metal = 0.f;
    d.metalConst = m.metal;
    d.bake = m.bake;
    if (auto it = LAYER.find(m.tex); it != LAYER.end()) d.layer = it->second;
    return d;
  }
  auto tex = [&](int layer, vec3 col, float tile, bool tint) {
    d.kind = 0; d.layer = layer; d.color = col; d.tile = tile; d.tint = tint;
  };
  if (n == "Wall_Plaster") tex(0, vec3(1.08f, 1.03f, 0.95f), 2.5f, true);
  else if (n == "Wall_White") tex(0, vec3(1.25f, 1.24f, 1.2f), 2.5f, true);
  else if (n == "Church_Wall") tex(0, vec3(1.2f, 1.12f, 0.95f), 2.5f, false);
  else if (n == "Wall_Brick") tex(1, vec3(1.0f), 2.2f, false);
  else if (n == "Wall_Concrete") tex(2, vec3(1.0f), 3.0f, true);
  else if (n == "Trim") tex(2, vec3(1.05f), 2.0f, false);
  else if (n == "Roof_Flat") tex(2, vec3(0.42f), 3.0f, false);
  else if (n == "Roof_Red") tex(3, vec3(1.0f), 2.2f, false);
  else if (n == "Roof_Brown") tex(3, vec3(0.75f, 0.62f, 0.55f), 2.2f, false);
  else if (n == "Roof_Dark") tex(3, vec3(0.30f, 0.30f, 0.33f), 2.2f, false);
  else if (n == "Church_Roof") tex(4, vec3(0.42f, 0.68f, 0.56f), 2.0f, false);
  else if (n == "Roof_Tin") tex(4, vec3(1.0f), 2.0f, false);
  else if (n == "Wall_Wood") tex(5, vec3(0.9f, 0.8f, 0.7f), 2.5f, false);
  else if (n == "Door") tex(5, vec3(0.55f, 0.42f, 0.33f), 1.5f, false);
  else if (n == "Window") { d.kind = 2; }
  else if (n == "Szyba_Auto") { d.kind = 8; d.rough = 0.04f; }
  else if (n == "Shop_Sign") { d.kind = 4; d.color = vec3(0.05f, 0.2f, 0.5f); d.rough = 0.4f; }
  else if (n == "Bark_Pine") { d.kind = 5; d.layer = 8; d.color = vec3(1.0f); }
  else if (n == "Bark_Broad") { d.kind = 5; d.layer = 9; d.color = vec3(1.0f); }
  else if (n == "Needles") { d.kind = 1; d.foliage = 0; d.color = vec3(0.50f, 0.52f, 0.42f); d.tint = true; }
  else if (n == "Leaves_Broad") { d.kind = 1; d.foliage = 1; d.color = vec3(0.50f, 0.55f, 0.40f); d.tint = true; }
  else if (n == "Road_Asphalt") { d.kind = 3; d.layer = 6; d.color = vec3(0.95f); d.tint = true; }
  else if (n == "Road_Street") { d.kind = 3; d.layer = 6; d.color = vec3(1.1f); d.tint = false; }
  else if (n == "Road_Pobocze") { d.kind = 3; d.layer = 10; d.color = vec3(0.85f, 0.80f, 0.72f); d.tint = false; }
  else if (n == "Blacha_Garaz") tex(4, vec3(0.78f, 0.80f, 0.78f), 1.6f, false);
  else if (n == "Brama") { tex(4, vec3(0.42f, 0.58f, 0.46f), 1.2f, false); d.metal = 0; }
  else if (n == "Kontener") { tex(4, vec3(0.85f, 0.28f, 0.18f), 1.6f, false); d.metal = 0; }
  else if (n == "Beton") tex(2, vec3(1.1f), 2.0f, false);
  else if (n == "Wood_Drum" || n == "Fence_Wood") tex(5, n == "Wood_Drum" ? vec3(1.0f, 0.82f, 0.62f) : vec3(0.85f, 0.72f, 0.58f), 1.5f, false);
  else if (n == "Pole_Wood") tex(5, vec3(0.42f, 0.33f, 0.26f), 1.5f, false);
  else if (n == "Stal_Ocynk") tex(4, vec3(1.05f), 0.6f, false);
  else if (n == "Krata") tex(4, vec3(0.62f), 0.4f, false);
  else if (n == "Lampa") { d.kind = 4; d.color = vec3(0.9f, 0.03f, 0.02f); d.rough = 0.3f; }
  else if (n == "Biurko") tex(5, vec3(0.95f, 0.75f, 0.55f), 1.0f, false);
  else if (n == "Trzonek") tex(5, vec3(1.1f, 0.85f, 0.6f), 0.6f, false);
  else if (n == "Krzeslo") { d.kind = 4; d.color = vec3(0.03f); d.rough = 0.6f; }
  else if (n == "Plastik_Bez") { d.kind = 4; d.color = vec3(0.62f, 0.58f, 0.47f); d.rough = 0.5f; }
  else if (n == "Szafa") { d.kind = 4; d.color = vec3(0.015f); d.rough = 0.45f; }
  else if (n == "Serwer") { d.kind = 4; d.color = vec3(0.05f, 0.055f, 0.06f); d.rough = 0.4f; }
  else if (n == "Logo_Dostawca") { d.kind = 4; d.color = vec3(0.02f, 0.12f, 0.6f); d.rough = 0.35f; }
  else if (n == "Karton") { d.kind = 4; d.color = vec3(0.36f, 0.22f, 0.10f); d.rough = 0.85f; }
  else if (n == "Stal_Lopata") { d.kind = 4; d.color = vec3(0.10f, 0.105f, 0.11f); d.rough = 0.55f; }
  else if (n == "Ekran") { d.kind = 6; d.color = vec3(0.10f, 0.9f, 0.95f) * 1.6f; d.rough = 1.0f; }
  else if (n == "Swietlowka") { d.kind = 6; d.color = vec3(14.f, 13.6f, 12.5f); d.rough = 1.0f; }
  else if (n == "LED_Green") { d.kind = 6; d.color = vec3(0.3f, 6.f, 0.8f); d.rough = 0.5f; }
  else if (n == "LED_Amber") { d.kind = 6; d.color = vec3(6.f, 3.2f, 0.3f); d.rough = 0.5f; }
  else if (n == "Szafa_Zewn") { d.kind = 4; d.color = vec3(0.42f, 0.44f, 0.45f); d.rough = 0.45f; }
  else if (n == "Tasma") { d.kind = 4; d.color = vec3(0.30f, 0.21f, 0.10f); d.rough = 0.4f; }
  else if (n == "Faceplate") { d.kind = 7; d.color = vec3(1.0f); d.rough = 0.42f; }
  else if (n == "Zacisk_Plus") { d.kind = 4; d.color = vec3(0.6f, 0.03f, 0.02f); d.rough = 0.35f; }
  else if (n == "Metal_Pipe") { d.kind = 4; d.color = vec3(0.32f, 0.33f, 0.34f); d.rough = 0.45f; }
  else if (n == "Antena" || n == "Insulator") { d.kind = 4; d.color = vec3(0.75f, 0.77f, 0.78f); d.rough = 0.35f; }
  else if (n == "Kabel") { d.kind = 4; d.color = vec3(0.02f); d.rough = 0.5f; }
  else if (n == "Beczka") { d.kind = 4; d.color = vec3(0.04f, 0.14f, 0.42f); d.rough = 0.45f; }
  else { d.kind = 4; d.color = m.color; d.rough = m.rough; }
  return d;
}

// ------------------------------------------------------------------ inicjalizacja

void ObjectRenderer::init(const MapData& map, int texSize) {
  map_ = &map;
  shader_.load("object.vert", "object.frag");
  shadowShader_.load("object.vert", "object.frag", "#define SHADOW\n");
  bakeShader_.load("object.vert", "object.frag", "#define BAKE\n");
  impShader_.load("impostor.vert", "impostor.frag");
  impShadowShader_.load("impostor.vert", "impostor.frag", "#define SHADOW\n");
  waterShader_.load("object.vert", "water.frag");
  glCreateVertexArrays(1, &emptyVAO_);

  glCreateBuffers(1, &meshSSBO_);
  glNamedBufferStorage(meshSSBO_, GLsizeiptr(map.meshBin.size()), map.meshBin.data(), 0);
  glVertexArrayElementBuffer(emptyVAO_, meshSSBO_);

  // tekstury obiektów (tablica)
  const char* sets[] = {"plaster", "brick", "concrete", "roof_tiles", "roof_metal", "planks", "asphalt", "pavement"};
  std::vector<std::string> a, n, arm;
  for (auto* s : sets) {
    a.push_back(core::asset(std::string("textures/") + s + "/albedo.jpg"));
    n.push_back(core::asset(std::string("textures/") + s + "/normal.jpg"));
    arm.push_back(core::asset(std::string("textures/") + s + "/arm.jpg"));
  }
  a.push_back(core::asset("textures/tree_pine/bark_diff.jpg"));
  n.push_back(core::asset("textures/tree_pine/bark_nor_gl.jpg"));
  arm.push_back(core::asset("textures/tree_pine/bark_arm.jpg"));
  a.push_back(core::asset("textures/tree_leafy/branch_diff.jpg"));
  n.push_back(core::asset("textures/tree_leafy/branch_nor_gl.jpg"));
  arm.push_back(core::asset("textures/tree_leafy/branch_arm.jpg"));
  for (const char* t : {"albedo.jpg", "normal.jpg", "arm.jpg"}) {   // warstwa 10: żwir pobocza dróg
    std::string f = core::asset(std::string("textures/gravel/") + t);
    (t[0] == 'a' && t[1] == 'l' ? a : t[0] == 'n' ? n : arm).push_back(f);
  }
  for (const char* s : {"dab", "fornir", "wykladzina", "gres"}) {   // warstwy 11–14: podłogi i meble siedziby
    a.push_back(core::asset(std::string("textures/") + s + "/albedo.jpg"));
    n.push_back(core::asset(std::string("textures/") + s + "/normal.jpg"));
    arm.push_back(core::asset(std::string("textures/") + s + "/arm.jpg"));
  }
  objAlbedo_ = gfx::loadTextureArray(a, gfx::TexKind::Color, texSize);
  objNormal_ = gfx::loadTextureArray(n, gfx::TexKind::Normal, texSize);
  objARM_ = gfx::loadTextureArray(arm, gfx::TexKind::Linear, texSize);
  foliage_[0] = loadFoliage(core::asset("textures/tree_pine/twig_diff.jpg"), core::asset("textures/tree_pine/twig_alpha.png"), texSize * 2);
  foliage_[1] = loadFoliage(core::asset("textures/tree_leafy/leaves_diff.jpg"), core::asset("textures/tree_leafy/leaves_alpha.png"), texSize * 2);
  foliageNrm_[0] = gfx::loadTexture(core::asset("textures/tree_pine/twig_nor_gl.jpg"), gfx::TexKind::Normal, texSize);
  foliageNrm_[1] = gfx::loadTexture(core::asset("textures/tree_leafy/leaves_nor_gl.jpg"), gfx::TexKind::Normal, texSize);
  faceplates_ = gfx::loadTexture(core::asset("devices/faceplates.png"), gfx::TexKind::Color, 4096, false);
  officeAtlas_ = gfx::loadTexture(core::asset("office/grafiki.png"), gfx::TexKind::Color, 2048, false);

  // prototypy
  std::unordered_map<std::string, int> index;
  for (auto& [name, info] : map.meshes) {
    Proto p;
    p.name = name;
    p.info = info;
    p.tree = name.rfind("tree", 0) == 0;
    for (auto& s : info.subs) p.subs.push_back({s, matFor(s.material), 0, s.material.name == "Trim" && s.count > 200});
    p.radius = std::max({std::abs(info.bmin.x), std::abs(info.bmax.x), std::abs(info.bmin.z), std::abs(info.bmax.z)});
    p.crownY = p.tree ? (info.bmin.y + info.bmax.y) * 0.5f + (info.bmax.y - info.bmin.y) * 0.12f : 0;
    p.maxDist = p.tree ? 3000 : name == "power_pole" ? 1400 : name == "fence_wood" ? 600 : 5500;
    index[name] = int(protos_.size());
    protoIndex_[name] = int(protos_.size());
    protos_.push_back(p);
  }
  for (auto& s : map.statics) {
    auto it = index.find(s.mesh);
    if (it != index.end()) statics_.push_back({it->second, s.kind});
  }

  // instancje: SSBO (2 x vec4), komórki 128 m
  std::vector<float> gpu;
  for (auto& g : map.groups) {
    auto it = index.find(g.proto);
    if (it == index.end()) continue;
    Group grp;
    grp.proto = it->second;
    grp.offset = int(gpu.size() / 8);
    grp.count = g.count;
    std::vector<int> order(g.count);
    for (int i = 0; i < g.count; i++) order[i] = i;
    auto key = [&](int i) {
      const float* d = &map.instances[size_t(g.offset + i) * map.instStride];
      int cx = int(std::floor((d[0] + 8192) / CELL)), cz = int(std::floor((d[2] + 8192) / CELL));
      return cz * 1024 + cx;
    };
    std::vector<int> keys(g.count);
    for (int i = 0; i < g.count; i++) keys[i] = key(i);
    std::sort(order.begin(), order.end(), [&](int a2, int b2) { return keys[a2] < keys[b2]; });
    const Proto& P = protos_[grp.proto];
    int curKey = -1;
    for (int k = 0; k < g.count; k++) {
      int i = order[k];
      const float* d = &map.instances[size_t(g.offset + i) * map.instStride];
      gpu.insert(gpu.end(), {d[0], d[1], d[2], d[3], d[4], d[5], map.instStride > 6 ? d[6] : 0.f, 0});
      pos_.push_back(vec4(d[0], d[1], d[2], d[4]));
      if (keys[i] != curKey) {
        grp.cells.push_back({k, 0, vec3(1e9f), vec3(-1e9f)});
        curKey = keys[i];
      }
      Cell& c = grp.cells.back();
      c.count++;
      float r = P.radius * d[4];
      c.mn = glm::min(c.mn, vec3(d[0] - r, d[1] + P.info.bmin.y * d[4], d[2] - r));
      c.mx = glm::max(c.mx, vec3(d[0] + r, d[1] + P.info.bmax.y * d[4], d[2] + r));
    }
    groups_.push_back(grp);
  }
  glCreateBuffers(1, &instSSBO_);
  glNamedBufferStorage(instSSBO_, GLsizeiptr(gpu.size() * 4), gpu.data(), GL_DYNAMIC_STORAGE_BIT);  // brama, łopata zmieniają się w locie
  glCreateBuffers(1, &visSSBO_);
  LOG("Obiekty: %zu prototypów, %zu grup instancji", protos_.size(), groups_.size());
}

// ------------------------------------------------------------------ impostory

void ObjectRenderer::bakeImpostors(Renderer& r) {
  const int VIEWS = 8, CW = 256;
  for (auto& p : protos_) {
    if (!p.tree) continue;
    float hgt = p.info.bmax.y - p.info.bmin.y;
    int CH = int(CW * hgt / (2 * p.radius));
    CH = std::clamp((CH + 3) & ~3, 64, 1024);
    gfx::Framebuffer fb;
    fb.create(CW * VIEWS, CH, {GL_RGBA8, GL_RGBA8}, GL_DEPTH_COMPONENT32F);
    fb.bind();
    float zero[4] = {0, 0, 0, 0};
    glClearNamedFramebufferfv(fb.fbo, GL_COLOR, 0, zero);
    glClearNamedFramebufferfv(fb.fbo, GL_COLOR, 1, zero);
    float one = 1.f;
    glClearNamedFramebufferfv(fb.fbo, GL_DEPTH, 0, &one);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    bakeShader_.use();
    glBindVertexArray(emptyVAO_);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, meshSSBO_);
    for (int v = 0; v < VIEWS; v++) {
      float ang = v * 2 * 3.14159265f / VIEWS;
      vec3 d(std::sin(ang), 0, std::cos(ang));
      vec3 c(0, (p.info.bmin.y + p.info.bmax.y) * 0.5f, 0);
      mat4 view = glm::lookAt(c + d * 100.f, c, vec3(0, 1, 0));
      mat4 proj = glm::orthoRH_ZO(-p.radius, p.radius, -hgt * 0.5f, hgt * 0.5f, 1.f, 200.f);
      glViewport(v * CW, 0, CW, CH);
      mat4 vp = proj * view;
      bakeShader_.set("uLightViewProj", vp);
      bakeShader_.set("uInstanced", 0);
      bakeShader_.set("uWindAmt", 0.f);
      bakeShader_.set("uCrownY", p.crownY);
      bakeShader_.set("uFade", 0.f);
      for (auto& s : p.subs) {
        if (s.mat.kind == 1) {
          foliage_[s.mat.foliage].bind(3);
          foliageNrm_[s.mat.foliage].bind(4);
        }
        objAlbedo_.bind(0);
        objNormal_.bind(1);
        objARM_.bind(2);
        bakeShader_.set("uKind", s.mat.kind);
        bakeShader_.set("uBroad", 0.f);
        bakeShader_.set("uLayer", s.mat.layer);
        bakeShader_.set("uColor", s.mat.color);
        bakeShader_.set("uTint", 0);
        bakeShader_.set("uTileM", p.info.bmax.y);
        bakeShader_.set("uRough", s.mat.rough);
        bakeShader_.set("uPosOff", GLuint(s.info.position / 4));
        bakeShader_.set("uNrmOff", GLuint(s.info.normal / 4));
        bakeShader_.set("uUvOff", GLuint(s.info.uv / 4));
        bakeShader_.set("uHasUV", s.info.hasUV ? 1 : 0);
        glDrawArrays(GL_TRIANGLES, 0, s.info.count);
      }
    }
    Impostor imp;
    imp.views = VIEWS;
    imp.albedo = fb.color[0];
    imp.normal = fb.color[1];
    fb.color.clear();  // przejmujemy tekstury
    fb.destroy();
    for (auto* t : {&imp.albedo, &imp.normal}) {
      GLuint id = t->id;
      GLuint nt;
      int levels = 1 + int(std::floor(std::log2(std::max(CW * VIEWS, CH))));
      glCreateTextures(GL_TEXTURE_2D, 1, &nt);
      glTextureStorage2D(nt, levels, GL_RGBA8, CW * VIEWS, CH);
      glCopyImageSubData(id, GL_TEXTURE_2D, 0, 0, 0, 0, nt, GL_TEXTURE_2D, 0, 0, 0, 0, CW * VIEWS, CH, 1);
      glDeleteTextures(1, &id);
      glGenerateTextureMipmap(nt);
      glTextureParameteri(nt, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
      glTextureParameteri(nt, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTextureParameteri(nt, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTextureParameteri(nt, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      t->id = nt;
    }
    if (std::getenv("DUMP_IMPOSTORS")) {
      std::vector<uint8_t> px(size_t(CW) * VIEWS * CH * 4);
      glGetTextureImage(imp.albedo.id, 0, GL_RGBA, GL_UNSIGNED_BYTE, GLsizei(px.size()), px.data());
      stbi_write_png(("imp_" + p.name + ".png").c_str(), CW * VIEWS, CH, 4, px.data(), CW * VIEWS * 4);
    }
    p.impostorIndex = int(impostors_.size());
    impostors_.push_back(imp);
    LOG("Impostor %s: %dx%d", p.name.c_str(), CW * VIEWS, CH);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  (void)r;
}

// ------------------------------------------------------------------ widoczność

void ObjectRenderer::cull(const Frustum& fr, vec3 eye, float maxDistMul, bool shadow, float detailDist, float shadowRange) {
  // Gęsty las: pełny model dostaje najwyżej FULL_TREES najbliższych drzew (liczone dookoła kamery, nie w kadrze –
  // dzięki temu obrót kamery nie przełącza modeli). Cienie: pełne modele tylko blisko, dalej wystarczy impostor.
  if (!shadow) {
    const size_t FULL_TREES = size_t(detailDist * 1.0f);
    static std::vector<float> near;
    near.clear();
    for (auto& g : groups_) {
      const Proto& P = protos_[g.proto];
      if (!P.tree || P.impostorIndex < 0) continue;
      for (auto& c : g.cells) {
        vec3 dd = glm::clamp(eye, c.mn, c.mx) - eye;
        if (dd.x * dd.x + dd.z * dd.z > detailDist * detailDist) continue;
        for (int k = c.start; k < c.start + c.count; k++) {
          vec3 d = vec3(pos_[size_t(g.offset + k)]) - eye;
          float d2 = d.x * d.x + d.z * d.z + d.y * d.y * 0.25f;
          if (d2 < detailDist * detailDist) near.push_back(d2);
        }
      }
    }
    denseDist_ = 1e9f;
    if (near.size() > FULL_TREES) {
      std::nth_element(near.begin(), near.begin() + long(FULL_TREES), near.end());
      denseDist_ = std::sqrt(near[FULL_TREES]);
    }
    detailDist = std::min(detailDist, denseDist_);
  } else {
    detailDist = std::min(detailDist, denseDist_) * 0.6f;
  }
  detailDist_ = detailDist;
  float band0 = detailDist;   // bez pasma przejścia z ditheringiem (dawało szum)
  for (auto& g : groups_) {
    g.visFull.clear();
    g.visFadeIn.clear();
    g.visImp.clear();
    g.visImpFade.clear();
    const Proto& P = protos_[g.proto];
    float maxD = shadow ? std::min(P.maxDist, shadowRange) : P.maxDist * maxDistMul;
    float maxD2 = maxD * maxD;
    // komórki od najbliższej: impostory drzew rysują się od przodu, więc dalsze szybko odpadają w teście głębi
    g.order.clear();
    for (size_t ci = 0; ci < g.cells.size(); ci++) {
      const Cell& c = g.cells[ci];
      vec3 cl = glm::clamp(eye, c.mn, c.mx);
      vec3 dd = cl - eye;
      float h2 = dd.x * dd.x + dd.z * dd.z;
      if (h2 > maxD2) continue;
      if (!fr.testAABB(c.mn, c.mx)) continue;
      g.order.push_back({h2, int(ci)});
    }
    std::sort(g.order.begin(), g.order.end());
    for (auto& [h2, ci] : g.order) {
      const Cell& c = g.cells[size_t(ci)];
      for (int k = c.start; k < c.start + c.count; k++) {
        uint32_t id = uint32_t(g.offset + k);
        const vec4& pos = pos_[id];
        float dx = pos.x - eye.x, dz = pos.z - eye.z, dy = pos.y - eye.y;
        float dist2 = dx * dx + dz * dz + dy * dy * 0.25f;
        if (dist2 > maxD2) continue;
        if (!P.tree || P.impostorIndex < 0) {
          g.visFull.push_back(id);
        } else {
          float dist = std::sqrt(dist2);
          if (dist < band0) g.visFull.push_back(id);
          else if (dist < detailDist) { g.visFadeIn.push_back(id); g.visImpFade.push_back(id); }
          else g.visImp.push_back(id);
        }
      }
    }
    // od najbliższych: zasłonięte piksele odpadają w teście głębi, zanim policzy się ich shader
    auto d2 = [&](uint32_t id) { vec3 d = vec3(pos_[id]) - eye; return glm::dot(d, d); };
    if (g.visFull.size() > 1) std::sort(g.visFull.begin(), g.visFull.end(), [&](uint32_t a, uint32_t b) { return d2(a) < d2(b); });
    // ramy okien, parapety itp. to ~80% geometrii domów: w obrazie do 300 m (dalej < pół piksela), w cieniu do 60 m
    const float dd2 = shadow ? 60.f * 60.f : 300.f * 300.f * std::max(maxDistMul, 0.5f);
    g.nDetail = size_t(std::partition_point(g.visFull.begin(), g.visFull.end(), [&](uint32_t id) { return d2(id) < dd2; }) - g.visFull.begin());
  }
}

// ------------------------------------------------------------------ rysowanie

void ObjectRenderer::drawProtoMesh(Proto& p, const std::vector<uint32_t>& list, uint32_t base, bool shadow, const mat4* lightVP, float fade, size_t nDetail) {
  if (list.empty()) return;
  gfx::Shader& s = shadow ? shadowShader_ : shader_;
  s.set("uInstanced", 1);
  s.set("uWindAmt", p.tree ? 1.f : 0.f);
  s.set("uCrownY", p.crownY);
  s.set("uFade", fade);
  for (auto& sub : p.subs) {
    if (shadow && (sub.mat.kind == 2 || sub.mat.kind == 8)) continue;  // szyby nie rzucają osobnych cieni
    if (sub.mat.kind == 1) {
      foliage_[sub.mat.foliage].bind(3);
      foliageNrm_[sub.mat.foliage].bind(4);
    }
    s.set("uKind", sub.mat.kind);
    s.set("uBroad", sub.mat.foliage == 1 ? 1.f : 0.f);
    s.set("uLayer", sub.mat.layer);
    s.set("uColor", sub.mat.color);
    s.set("uTint", sub.mat.tint ? 1 : 0);
    s.set("uTileM", sub.mat.kind == 1 ? p.info.bmax.y : sub.mat.tile);
    s.set("uRough", sub.mat.rough);
    s.set("uMetalMul", sub.mat.metal);
    s.set("uPosOff", GLuint(sub.info.position / 4));
    s.set("uNrmOff", GLuint(sub.info.normal / 4));
    s.set("uUvOff", GLuint(sub.info.uv / 4));
    s.set("uHasUV", sub.info.hasUV ? 1 : 0);
    const size_t n = sub.detail ? std::min(nDetail, list.size()) : list.size();   // lista idzie od najbliższych
    if (n > 0) glDrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, sub.info.count, GLsizei(n), base);
  }
  (void)lightVP;
}

void ObjectRenderer::drawInstances(bool shadow, const mat4* lightVP, vec3 lightDir) {
  // jedna lista widoczności dla całego przebiegu
  upload_.clear();
  struct Range { uint32_t base, count; };
  std::vector<std::array<Range, 4>> ranges(groups_.size());
  for (size_t gi = 0; gi < groups_.size(); gi++) {
    auto& g = groups_[gi];
    const std::vector<uint32_t>* lists[4] = {&g.visFull, &g.visFadeIn, &g.visImp, &g.visImpFade};
    for (int l = 0; l < 4; l++) {
      ranges[gi][l] = {uint32_t(upload_.size()), uint32_t(lists[l]->size())};
      upload_.insert(upload_.end(), lists[l]->begin(), lists[l]->end());
    }
  }
  if (upload_.empty()) return;
  glNamedBufferData(visSSBO_, GLsizeiptr(upload_.size() * 4), upload_.data(), GL_STREAM_DRAW);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, meshSSBO_);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, instSSBO_);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, visSSBO_);
  glBindVertexArray(emptyVAO_);
  glDisable(GL_CULL_FACE);

  gfx::Shader& s = shadow ? shadowShader_ : shader_;
  s.use();
  if (shadow) s.set("uLightViewProj", *lightVP);
  if (!shadow) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
  faceplates_.bind(6);
  objAlbedo_.bind(0);
  objNormal_.bind(1);
  objARM_.bind(2);
  int full = 0, imps = 0;
  for (size_t gi = 0; gi < groups_.size(); gi++) {
    auto& g = groups_[gi];
    Proto& p = protos_[g.proto];
    drawProtoMesh(p, g.visFull, ranges[gi][0].base, shadow, lightVP, 0.f, g.nDetail);
    drawProtoMesh(p, g.visFadeIn, ranges[gi][1].base, shadow, lightVP, 0.5f, 0);
    full += int(g.visFull.size() + g.visFadeIn.size());
  }
  // impostory
  gfx::Shader& is = shadow ? impShadowShader_ : impShader_;
  is.use();
  if (shadow) {
    is.set("uLightViewProj", *lightVP);
    is.set("uLightDir", lightDir);
  }
  for (size_t gi = 0; gi < groups_.size(); gi++) {
    auto& g = groups_[gi];
    Proto& p = protos_[g.proto];
    if (p.impostorIndex < 0) continue;
    Impostor& imp = impostors_[p.impostorIndex];
    imp.albedo.bind(0);
    imp.normal.bind(1);
    is.set("uBMin", p.info.bmin);
    is.set("uBMax", p.info.bmax);
    is.set("uRadius", p.radius);
    is.set("uViews", imp.views);
    {
      bool broad = false;
      for (auto& sb : p.subs) broad |= sb.mat.foliage == 1;
      is.set("uBroad", broad ? 1.f : 0.f);
    }
    if (!g.visImp.empty()) {
      is.set("uFade", 0.f);
      glDrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, GLsizei(g.visImp.size()), ranges[gi][2].base);
    }
    if (!g.visImpFade.empty()) {
      is.set("uFade", -0.5f);
      glDrawArraysInstancedBaseInstance(GL_TRIANGLES, 0, 6, GLsizei(g.visImpFade.size()), ranges[gi][3].base);
    }
    imps += int(g.visImp.size());
  }
  glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
  static const bool vlog = std::getenv("VERT_LOG") != nullptr;
  static int vn = 0;
  if (vlog && ++vn % 150 < 8) {   // test: wierzchołki w przebiegach (cienie ×4, potem kamera)
    std::string o;
    long tot = 0;
    for (auto& g : groups_) {
      Proto& p = protos_[g.proto];
      long n = 0, v = 0;
      for (auto& sb : p.subs) {
        n += sb.info.count;
        v += sb.info.count * long(sb.detail ? g.nDetail : g.visFull.size());
      }
      tot += v;
      if (v > 20000 || g.visImp.size() > 200) o += p.name + " " + std::to_string(g.visFull.size()) + "x" + std::to_string(n) + " imp " + std::to_string(g.visImp.size()) + " | ";
    }
    LOG("wierzch. %s razem %ldk: %s", shadow ? "cien" : "kamera", tot / 1000, o.c_str());
  }
  if (!shadow) {
    drawnInstances = full;
    drawnImpostors = imps;
  }
}

void ObjectRenderer::showRoad(const std::string& mesh, bool work) {
  auto it = protoIndex_.find(mesh);
  if (it == protoIndex_.end()) return;
  const char* kind = work ? "roadwork" : "road";
  for (auto& s : statics_)
    if (s.first == it->second) {
      s.second = kind;
      return;
    }
  statics_.push_back({it->second, kind});
}

void ObjectRenderer::drawRoads(const Frustum& fr, vec3 eye) {
  shader_.use();
  glBindVertexArray(emptyVAO_);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, meshSSBO_);
  objAlbedo_.bind(0);
  objNormal_.bind(1);
  objARM_.bind(2);
  shader_.set("uInstanced", 0);
  shader_.set("uWindAmt", 0.f);
  shader_.set("uFade", 0.f);
  glEnable(GL_POLYGON_OFFSET_FILL);
  shader_.set("uDepthPull", 0.008f);
  // reverse-Z: dodatnie przesunięcie przybliża do kamery
  // przebiegi: 0 pobocza (najniżej – nie przykrywają asfaltu na skrzyżowaniach), 1 drogi, 2 ulice
  struct Vis { const Proto* p; bool work; float dist; };
  static std::vector<Vis> vis;
  vis.clear();
  for (auto& [pi, kind] : statics_) {
    if (kind != "road" && kind != "roadwork") continue;
    const Proto& p = protos_[pi];
    if (!fr.testAABB(p.info.bmin - vec3(0, 1, 0), p.info.bmax + vec3(0, 1, 0))) continue;
    vis.push_back({&p, kind == "roadwork", glm::length(eye - glm::clamp(eye, p.info.bmin, p.info.bmax))});
  }
  for (int pass = 0; pass < 3; pass++) {
    for (auto& v : vis) {
      if (pass == 0 && v.dist > 1500.f) continue;   // pobocza z daleka mają ułamek piksela
      for (auto& sub : v.p->subs) {
        int sp = sub.mat.layer == 10 ? 0 : sub.mat.tint ? 1 : 2;
        if (sp != pass) continue;
        glPolygonOffset(1.f, pass == 0 ? 1.f : pass == 1 ? 2.f : 4.f);
        shader_.set("uKind", sub.mat.kind);
        shader_.set("uLayer", v.work ? 10 : sub.mat.layer);
        shader_.set("uColor", v.work ? vec3(0.95f, 0.86f, 0.72f) : sub.mat.color);
        shader_.set("uTint", sub.mat.tint && !v.work ? 1 : 0);   // pasy malują dopiero na asfalcie
        shader_.set("uTileM", 6.f);
        shader_.set("uRough", 0.8f);
        shader_.set("uPosOff", GLuint(sub.info.position / 4));
        shader_.set("uNrmOff", GLuint(sub.info.normal / 4));
        shader_.set("uUvOff", GLuint(sub.info.uv / 4));
        shader_.set("uHasUV", sub.info.hasUV ? 1 : 0);
        glDrawArrays(GL_TRIANGLES, 0, sub.info.count);
      }
    }
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
  shader_.set("uDepthPull", 0.f);
  // rekwizyty statyczne (przewody energetyczne)
  for (auto& [pi, kind] : statics_) {
    if (kind != "prop") continue;
    Proto& p = protos_[pi];
    for (auto& sub : p.subs) {
      shader_.set("uKind", sub.mat.kind);
      shader_.set("uLayer", sub.mat.layer);
      shader_.set("uColor", sub.mat.color);
      shader_.set("uTint", 0);
      shader_.set("uTileM", 2.f);
      shader_.set("uRough", sub.mat.rough);
      shader_.set("uPosOff", GLuint(sub.info.position / 4));
      shader_.set("uNrmOff", GLuint(sub.info.normal / 4));
      shader_.set("uUvOff", GLuint(sub.info.uv / 4));
      shader_.set("uHasUV", sub.info.hasUV ? 1 : 0);
      glDrawArrays(GL_TRIANGLES, 0, sub.info.count);
    }
  }
}

void ObjectRenderer::setInstancePitch(const std::string& proto, float pitch) {
  for (auto& g : groups_)
    if (protos_[g.proto].name == proto)
      for (int k = 0; k < g.count; k++) {
        GLintptr off = GLintptr((size_t(g.offset + k) * 8 + 6) * 4);
        glNamedBufferSubData(instSSBO_, off, 4, &pitch);
      }
}

void ObjectRenderer::setInstanceScale(const std::string& proto, float scale) {
  for (auto& g : groups_)
    if (protos_[g.proto].name == proto)
      for (int k = 0; k < g.count; k++) {
        GLintptr off = GLintptr((size_t(g.offset + k) * 8 + 4) * 4);
        glNamedBufferSubData(instSSBO_, off, 4, &scale);
      }
}

bool ObjectRenderer::setInstanceScaleAt(const std::string& proto, vec2 xz, float scale) {
  for (auto& g : groups_)
    if (protos_[g.proto].name == proto)
      for (int k = 0; k < g.count; k++) {
        const vec4& p = pos_[size_t(g.offset + k)];
        if (std::abs(p.x - xz.x) < 0.3f && std::abs(p.z - xz.y) < 0.3f) {
          float sc = scale < 0 ? p.w : scale;   // ujemna = skala z mapy
          GLintptr off = GLintptr((size_t(g.offset + k) * 8 + 4) * 4);
          glNamedBufferSubData(instSSBO_, off, 4, &sc);
          return true;
        }
      }
  return false;
}

void ObjectRenderer::setInstanceRot(const std::string& proto, float rot) {
  for (auto& g : groups_)
    if (protos_[g.proto].name == proto)
      for (int k = 0; k < g.count; k++) {
        GLintptr off = GLintptr((size_t(g.offset + k) * 8 + 3) * 4);
        glNamedBufferSubData(instSSBO_, off, 4, &rot);
      }
}

bool ObjectRenderer::protoBounds(const std::string& proto, vec3& mn, vec3& mx) const {
  for (auto& q : protos_)
    if (q.name == proto) {
      mn = q.info.bmin;
      mx = q.info.bmax;
      return true;
    }
  return false;
}

ObjectRenderer::Proto* ObjectRenderer::findProto(const std::string& name) {
  auto it = protoIndex_.find(name);
  return it == protoIndex_.end() ? nullptr : &protos_[size_t(it->second)];
}

bool ObjectRenderer::modelSphere(const std::string& proto, const mat4& m, vec3& c, float& r) {
  Proto* p = findProto(proto);
  if (!p) return false;
  c = vec3(m * vec4((p->info.bmin + p->info.bmax) * 0.5f, 1.f));
  float s = std::max({glm::length(vec3(m[0])), glm::length(vec3(m[1])), glm::length(vec3(m[2]))});
  r = glm::length(p->info.bmax - p->info.bmin) * 0.5f * s;
  return true;
}

// indeksy leżą w tym samym buforze co wierzchołki; shader i tak czyta wierzchołek po gl_VertexID
static void drawSub(const SubMesh& s) {
  if (s.index) glDrawElements(GL_TRIANGLES, s.count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(s.index));
  else glDrawArrays(GL_TRIANGLES, 0, s.count);
}

void ObjectRenderer::drawModel(const std::string& proto, const mat4& model, int pass) {
  Proto* p = findProto(proto);
  if (!p) return;
  shader_.use();
  glBindVertexArray(emptyVAO_);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, meshSSBO_);
  objAlbedo_.bind(0);
  objNormal_.bind(1);
  objARM_.bind(2);
  faceplates_.bind(6);
  shader_.set("uInstanced", 2);
  shader_.set("uModel", model);
  shader_.set("uWindAmt", 0.f);
  shader_.set("uFade", 0.f);
  officeAtlas_.bind(7);
  for (auto& sub : p->subs) {
    if ((sub.mat.kind == 8) != (pass == 1)) continue;
    shader_.set("uKind", sub.mat.kind);
    shader_.set("uBroad", 0.f);
    shader_.set("uLayer", sub.mat.layer);
    shader_.set("uColor", sub.mat.color);
    shader_.set("uTint", 0);
    shader_.set("uTileM", sub.mat.tile);
    shader_.set("uRough", sub.mat.rough);
    shader_.set("uMetalMul", sub.mat.metal);
    shader_.set("uMetalConst", sub.mat.metalConst);
    shader_.set("uBake", sub.mat.bake ? 1 : 0);
    shader_.set("uPosOff", GLuint(sub.info.position / 4));
    shader_.set("uNrmOff", GLuint(sub.info.normal / 4));
    shader_.set("uUvOff", GLuint(sub.info.uv / 4));
    shader_.set("uHasUV", sub.info.hasUV ? 1 : 0);
    drawSub(sub.info);
  }
  shader_.set("uInstanced", 1);
  shader_.set("uMetalConst", 0.f);
  shader_.set("uBake", 0);
}

void ObjectRenderer::drawWater(GLuint sceneDepth) {
  waterShader_.use();
  glBindVertexArray(emptyVAO_);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, meshSSBO_);
  glBindTextureUnit(8, sceneDepth);
  waterShader_.set("uInstanced", 0);
  waterShader_.set("uWindAmt", 0.f);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(1.f, 1.f);
  for (auto& [pi, kind] : statics_) {
    if (kind != "lake" && kind != "river") continue;
    Proto& p = protos_[pi];
    for (auto& sub : p.subs) {
      waterShader_.set("uPosOff", GLuint(sub.info.position / 4));
      waterShader_.set("uNrmOff", GLuint(sub.info.normal / 4));
      waterShader_.set("uUvOff", GLuint(sub.info.uv / 4));
      waterShader_.set("uHasUV", sub.info.hasUV ? 1 : 0);
      glDrawArrays(GL_TRIANGLES, 0, sub.info.count);
    }
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
}

void ObjectRenderer::drawModelShadow(const std::string& proto, const mat4& model, const mat4& lightVP, vec3 lightDir) {
  Proto* p = findProto(proto);
  if (!p) return;
  shadowShader_.use();
  glBindVertexArray(emptyVAO_);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, meshSSBO_);
  shadowShader_.set("uLightViewProj", lightVP);
  shadowShader_.set("uLightDir", lightDir);
  shadowShader_.set("uInstanced", 2);
  shadowShader_.set("uModel", model);
  shadowShader_.set("uWindAmt", 0.f);
  shadowShader_.set("uFade", 0.f);
  for (auto& sub : p->subs) {
    if (sub.mat.kind == 2 || sub.mat.kind == 6 || sub.mat.kind == 7 || sub.mat.kind == 8) continue;
    shadowShader_.set("uKind", sub.mat.kind == 1 ? 1 : 4);
    shadowShader_.set("uPosOff", GLuint(sub.info.position / 4));
    shadowShader_.set("uNrmOff", GLuint(sub.info.normal / 4));
    shadowShader_.set("uUvOff", GLuint(sub.info.uv / 4));
    shadowShader_.set("uHasUV", sub.info.hasUV ? 1 : 0);
    drawSub(sub.info);
  }
}
