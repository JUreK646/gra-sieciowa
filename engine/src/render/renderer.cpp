#include <map>
#include <cstdlib>
#include "core/core.h"
#include "render/renderer.h"

#include <cmath>
#include <cstdlib>

// PROF=1: czas GPU poszczególnych przebiegów (glFinish między nimi – tylko do pomiarów)
namespace {
struct GpuProf {
  bool on = std::getenv("PROF") != nullptr;
  std::map<std::string, double> acc;
  std::string cur;
  double t0 = 0;
  int frames = 0;
  void mark(const char* name) {
    if (!on) return;
    glFinish();
    double t = core::now();
    if (!cur.empty()) acc[cur] += t - t0;
    cur = name ? name : "";
    t0 = t;
  }
  void endFrame() {
    if (!on) return;
    mark(nullptr);
    if (++frames % 300 == 0 && !std::getenv("BENCH")) {
      std::string o;
      for (auto& [k, v] : acc) {
        char b[96];
        std::snprintf(b, sizeof(b), "%s %.2f ms, ", k.c_str(), v / 300.0 * 1000.0);
        o += b;
      }
      LOG("gpu: %s", o.c_str());
      acc.clear();
    }
  }
} gprof;
}  // namespace

bool Renderer::init(const MapData& map, const GraphicsSettings& gs) {
  settings = gs;
  glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
  glCreateBuffers(1, &ubo);
  glNamedBufferStorage(ubo, sizeof(FrameUBO), nullptr, GL_DYNAMIC_STORAGE_BIT);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);

  int texSize = gs.textureQuality == 0 ? 512 : gs.textureQuality == 1 ? 1024 : 2048;
  sky.init(core::asset("hdri/sky.hdr"), map.sunDir);
  terrain.init(map, texSize);
  objects.init(map, texSize);
  grass.init();
  cables.init();
  ropes.init();
  signs.init();
  fibers.init();

  skyShader_.load("fullscreen.vert", "sky.frag");
  weatherShader_.load("weather.vert", "weather.frag");
  glCreateVertexArrays(1, &weatherVAO_);
  ssaoShader_.load("fullscreen.vert", "ssao.frag");
  blurShader_.load("fullscreen.vert", "blur.frag");
  bloomDown_.load("fullscreen.vert", "bloom_down.frag");
  bloomUp_.load("fullscreen.vert", "bloom_up.frag");
  composite_.load("fullscreen.vert", "composite.frag");
  fxaa_.load("fullscreen.vert", "fxaa.frag");
  setupShadowMap();
  // impostory potrzebują UBO (oświetlenie nieużywane przy wypalaniu)
  uploadFrame();
  objects.bakeImpostors(*this);
  return true;
}

void Renderer::applySettings(const GraphicsSettings& gs) {
  bool shadowChanged = gs.shadowQuality != settings.shadowQuality;
  bool scaleChanged = gs.renderScale != settings.renderScale || gs.msaa != settings.msaa;
  settings = gs;
  if (shadowChanged) setupShadowMap();
  if (scaleChanged) w_ = 0;  // wymusza przebudowę buforów
}

void Renderer::setupShadowMap() {
  for (auto& k : casc_) k.valid = false;
  int want = settings.shadowQuality == 0 ? 0 : settings.shadowQuality == 1 ? 1024 : settings.shadowQuality == 2 ? 2048 : 4096;
  if (want == shadowSize_ && shadowTex_) return;
  if (shadowTex_) {
    glDeleteTextures(1, &shadowTex_);
    glDeleteFramebuffers(4, shadowFbo_);
    shadowTex_ = 0;
  }
  shadowSize_ = want;
  if (!want) {
    // tekstura zastępcza (sampler musi mieć coś podpiętego)
    glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &shadowTex_);
    glTextureStorage3D(shadowTex_, 1, GL_DEPTH_COMPONENT32F, 1, 1, 4);
    glTextureParameteri(shadowTex_, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTextureParameteri(shadowTex_, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    return;
  }
  glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &shadowTex_);
  glTextureStorage3D(shadowTex_, 1, GL_DEPTH_COMPONENT32F, want, want, 4);
  glTextureParameteri(shadowTex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTextureParameteri(shadowTex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTextureParameteri(shadowTex_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTextureParameteri(shadowTex_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTextureParameteri(shadowTex_, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTextureParameteri(shadowTex_, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  glCreateFramebuffers(4, shadowFbo_);
  for (int i = 0; i < 4; i++) {
    glNamedFramebufferTextureLayer(shadowFbo_[i], GL_DEPTH_ATTACHMENT, shadowTex_, 0, i);
    glNamedFramebufferDrawBuffer(shadowFbo_[i], GL_NONE);
  }
}

void Renderer::resize(int ww, int wh) {
  const float sc = settings.renderScale * (settings.autoScale ? dynScale : 1.f);
  int w = std::max(16, int(ww * sc));
  int h = std::max(16, int(wh * sc));
  int ms = std::max(1, settings.msaa);
  if (w == w_ && h == h_ && ms == msaa_) return;
  w_ = w;
  h_ = h;
  msaa_ = ms;
  hdr_.create(w, h, {GL_RGBA16F}, GL_DEPTH_COMPONENT32F);
  sceneMS_.destroy();
  if (ms > 1) sceneMS_.create(w, h, {GL_RGBA16F}, GL_DEPTH_COMPONENT32F, false, ms);
  depthCopy_.destroy();
  depthCopy_ = gfx::createTexture(GL_DEPTH_COMPONENT32F, w, h, 1, GL_NEAREST);
  depthFb_.destroy();
  glCreateFramebuffers(1, &depthFb_.fbo);
  depthFb_.w = w;
  depthFb_.h = h;
  glNamedFramebufferTexture(depthFb_.fbo, GL_DEPTH_ATTACHMENT, depthCopy_.id, 0);
  glNamedFramebufferDrawBuffer(depthFb_.fbo, GL_NONE);
  aoFb_.create(w / 2, h / 2, {GL_R8});
  aoBlurFb_.create(w / 2, h / 2, {GL_R8});
  for (auto& b : bloom_) b.destroy();
  bloom_.clear();
  int bw = w / 2, bh = h / 2;
  for (int i = 0; i < 6 && bw >= 8 && bh >= 8; i++) {
    gfx::Framebuffer f;
    f.create(bw, bh, {GL_R11F_G11F_B10F});
    bloom_.push_back(f);
    bw /= 2;
    bh /= 2;
  }
  // LDR z mipmapami (rozmycie tła paneli UI)
  ldr_.destroy();
  glCreateFramebuffers(1, &ldr_.fbo);
  ldr_.w = w;
  ldr_.h = h;
  int levels = 1 + int(std::floor(std::log2(std::max(w, h))));
  gfx::Texture t = gfx::createTexture(GL_RGBA8, w, h, levels, GL_LINEAR);
  glTextureParameteri(t.id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  ldr_.color.push_back(t);
  glNamedFramebufferTexture(ldr_.fbo, GL_COLOR_ATTACHMENT0, t.id, 0);
  LOG("Bufory renderowania: %dx%d", w, h);
}

GLuint Renderer::blurredScene() const { return ldr_.color.empty() ? 0 : ldr_.color[0].id; }

void Renderer::uploadFrame() { glNamedBufferSubData(ubo, 0, sizeof(FrameUBO), &frame); }

// ------------------------------------------------------------------ cienie

std::string Renderer::gpuProfile(int frames) {   // zestawienie z ostatnich klatek (0 = wyzeruj)
  std::string o;
  if (frames > 0)
    for (auto& [k, v] : gprof.acc) {
      char b[96];
      std::snprintf(b, sizeof(b), "%s %.1f | ", k.c_str(), v / frames * 1000.0);
      o += b;
    }
  gprof.acc.clear();
  return o;
}

void Renderer::renderShadows(Camera& cam, const RenderParams& p) {
  if (!shadowSize_) {
    frame.skyParams.w = 0;
    return;
  }
  frame.skyParams.w = settings.preset == 0 ? 2.f : 1.f;
  float nearZ = 0.5f, farZ = settings.shadowDistance;
  float splits[4];
  for (int i = 0; i < 4; i++) {
    float f = float(i + 1) / 4;
    float lg = nearZ * std::pow(farZ / nearZ, f), lin = nearZ + (farZ - nearZ) * f;
    splits[i] = glm::mix(lin, lg, 0.82f);
  }
  frame.cascadeSplits = vec4(splits[0], splits[1], splits[2], splits[3]);
  vec3 L = sky.sunDir;
  float tanH = std::tan(cam.fov / 2), tanW = tanH * cam.aspect;
  vec3 f = cam.forward();
  vec3 r = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
  vec3 u = glm::cross(r, f);
  float prev = nearZ;
  mat4 lightVP[4];
  bool redraw[4] = {true, true, true, true};
  for (int c = 0; c < 4; c++) {
    float n = prev, fz = splits[c];
    prev = fz;
    // sfera otaczająca wycinek frustum
    float mid = (n + fz) * 0.5f;
    vec3 center = cam.position + f * mid;
    float rad = 0;
    for (float d : {n, fz})
      for (int sx = -1; sx <= 1; sx += 2)
        for (int sy = -1; sy <= 1; sy += 2) {
          vec3 corner = cam.position + f * d + r * (sx * tanW * d) + u * (sy * tanH * d);
          rad = std::max(rad, glm::length(corner - center));
        }
    rad = std::ceil(rad);
    float texel = 2 * rad / shadowSize_;
    vec3 up = std::abs(L.y) > 0.99f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    mat4 lview0 = glm::lookAt(vec3(0), -L, up);
    vec4 lc = lview0 * vec4(center, 1);
    lc.x = std::floor(lc.x / texel) * texel;
    lc.y = std::floor(lc.y / texel) * texel;
    center = vec3(glm::inverse(lview0) * lc);
    float back = 1800;
    mat4 view = glm::lookAt(center + L * back, center, up);
    mat4 proj = glm::orthoRH_ZO(-rad, rad, -rad, rad, 1.f, back + rad + 300);
    lightVP[c] = proj * view;
    // dalekie kaskady (2, 3) zostają z poprzedniej klatki, jeśli kamera i słońce prawie się nie ruszyły
    CascadeState& K = casc_[c];
    bool still = K.valid && c >= 2 && K.age < (c == 2 ? 2 : 4) && glm::length(K.pos - cam.position) < rad * 0.01f && glm::dot(K.fwd, f) > 0.99995f &&
                 glm::dot(K.sun, L) > 0.999995f && K.fov == cam.fov && K.far == farZ;
    redraw[c] = !still;
    if (still) {
      K.age++;
      lightVP[c] = K.vp;
    } else K = {true, lightVP[c], cam.position, f, L, cam.fov, farZ, 1};
    frame.shadow[c] = lightVP[c];
  }
  uploadFrame();
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glDepthMask(GL_TRUE);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(1.5f, 2.f);
  glDisable(GL_CULL_FACE);
  for (int c = 0; c < 4; c++) {
    if (!redraw[c]) continue;
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_[c]);
    glViewport(0, 0, shadowSize_, shadowSize_);
    float one = 1.f;
    glClearNamedFramebufferfv(shadowFbo_[c], GL_DEPTH, 0, &one);
    Frustum lf;
    lf.fromMatrix(lightVP[c]);
    if (c < 2) terrain.draw(cam, lf, true, &lightVP[c], vec4(0), 0);   // teren rzuca cień tylko w bliższych kaskadach
    float range = splits[c] * 1.2f;
    objects.cull(lf, cam.position, settings.viewDistance, true, settings.treeDetailDist, range);
    objects.drawInstances(true, &lightVP[c], L);
    // obiekty dynamiczne (auta, urządzenia, kartony) – tylko w bliższych kaskadach
    if (c < 2)
      for (auto& [proto, m] : p.models) {
        vec3 mc;
        float mr;
        if (!objects.modelSphere(proto, m, mc, mr)) continue;
        if (proto.size() > 2 && proto.compare(proto.size() - 2, 2, "_w") == 0 && (c > 0 || glm::length(mc - cam.position) > 16.f)) continue;   // meble siedziby: cienie tylko z bliska
        if (glm::length(mc - cam.position) - mr > range || !lf.testSphere(mc, mr)) continue;   // poza kaskadą
        objects.drawModelShadow(proto, m, lightVP[c], L);
      }
  }
  glDisable(GL_POLYGON_OFFSET_FILL);
  if (std::getenv("DUMP_SHADOW")) {
    static bool done = false;
    if (!done) {
      done = true;
      std::vector<float> d(size_t(shadowSize_) * shadowSize_ * 4);
      glGetTextureImage(shadowTex_, 0, GL_DEPTH_COMPONENT, GL_FLOAT, GLsizei(d.size() * 4), d.data());
      for (int c = 0; c < 4; c++) {
        float mn = 1, mx = 0;
        for (size_t i = 0; i < size_t(shadowSize_) * shadowSize_; i++) {
          float v = d[size_t(c) * shadowSize_ * shadowSize_ + i];
          mn = std::min(mn, v);
          mx = std::max(mx, v);
        }
        LOG("Kaskada %d: głębia %.4f .. %.4f, podział %.0f m", c, mn, mx, splits[c]);
      }
    }
  }
  (void)p;
}

// ------------------------------------------------------------------ klatka

void Renderer::render(Camera& cam, const RenderParams& p) {
  cam.aspect = float(w_) / float(h_);
  cam.update();
  frame.view = cam.view;
  frame.proj = cam.proj;
  frame.viewProj = cam.viewProj;
  frame.invViewProj = cam.invViewProj;
  frame.camPos = vec4(cam.position, p.time);
  const EnvParams& E = p.env;
  sky.sunDir = glm::normalize(E.sunDir);
  frame.sunDir = vec4(sky.sunDir, E.sunIntensity);
  frame.sunColor = vec4(E.sunColor, 0.00002f);
  vec3 overcastFog = vec3(0.62f, 0.65f, 0.68f);
  vec3 fogC = glm::mix(sky.horizon * 0.95f, overcastFog, E.overcast * 0.85f) * E.skyTint;
  frame.fogColor = vec4(fogC, E.fogMul / (9000.f * settings.viewDistance));
  frame.fogParams = vec4(0.0016f, 30.f, glm::mix(0.85f, 0.97f, E.overcast * E.precip), 0.75f);
  for (int i = 0; i < 9; i++) {
    // pochmurno: światło nieba bardziej rozproszone (słabsza kierunkowość)
    vec3 c = vec3(sky.sh[i]) * (i == 0 ? 1.f + 0.35f * E.overcast : 1.f - 0.6f * E.overcast);
    frame.sh[i] = vec4(c * E.skyTint, 0);
  }
  frame.env = vec4(E.snow, E.wet, E.autumn, E.night);
  frame.env2 = vec4(E.bare, E.overcast, E.flashlight, E.precip);
  frame.skyTint = vec4(E.skyTint, E.stars);
  exposure = E.exposure;
  frame.screen = vec4(float(w_), float(h_), 1.f / w_, 1.f / h_);
  frame.skyParams = vec4(std::cos(sky.rotation), std::sin(sky.rotation), 1.0f, shadowSize_ ? 1.f : 0.f);
  frame.wind = vec4(glm::normalize(E.windDir + vec2(1e-5f, 0)), E.wind, p.time);
  frame.interiorA = p.interiorA;
  for (int i = 0; i < 3; i++) frame.interiorB[i] = p.interiorB[i], frame.interiorY[i] = p.interiorY[i];
  frame.lamp = p.lamp;
  frame.office = p.officeRect;
  frame.misc = vec4(p.doorOpen, p.officeLamps, 0, 0);
  terrain.setHoles(p.holes);
  uploadFrame();

  glBindTextureUnit(10, shadowTex_);
  sky.tex.bind(11);
  terrain.updateDeform();
  gprof.mark("cienie");
  renderShadows(cam, p);

  // --- główny przebieg HDR
  gfx::Framebuffer& target = msaa_ > 1 ? sceneMS_ : hdr_;
  target.bind();
  float zero[4] = {0, 0, 0, 0};
  glClearNamedFramebufferfv(target.fbo, GL_COLOR, 0, zero);
  float dz = 0.f;
  glClearNamedFramebufferfv(target.fbo, GL_DEPTH, 0, &dz);
  if (msaa_ > 1) glEnable(GL_MULTISAMPLE);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_GREATER);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);

  // najpierw obiekty (domy, drzewa, garaż), potem teren: zasłonięte piksele terenu odpadają w teście głębi
  // zanim policzy się ich drogi shader (np. z wnętrza garażu nie liczymy całej doliny za ścianą)
  // urządzenia, kartony, auta: tylko w kadrze i w zasięgu wzroku (drobiazgi z daleka i tak są niewidoczne)
  std::vector<char> modelVis(p.models.size());
  const float pxPerRad = float(h_) / (2.f * std::tan(cam.fov / 2));
  for (size_t i = 0; i < p.models.size(); i++) {
    vec3 mc;
    float mr;
    if (!objects.modelSphere(p.models[i].first, p.models[i].second, mc, mr)) continue;
    float d = std::max(glm::length(mc - cam.position), 0.01f);
    modelVis[i] = mr / d * pxPerRad > 1.2f && cam.frustum.testSphere(mc, mr);   // poza kadrem albo mniejszy niż ~2 piksele
  }
  // siedziba zasłania z bliska pół ekranu – rysowana pierwsza, dzięki czemu za jej ścianami nie liczy się teren ani miasto
  auto office = [&](const std::string& n) { return n.rfind("siedziba_", 0) == 0; };
  gprof.mark("siedziba");
  {   // najpierw sama głębia: meble zasłonięte ścianami i sobą nawzajem nie kosztują cieniowania
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1.f, -2.f);
    for (size_t i = 0; i < p.models.size(); i++)
      if (modelVis[i] && office(p.models[i].first)) objects.drawModelShadow(p.models[i].first, p.models[i].second, frame.viewProj, sky.sunDir);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  }
  for (size_t i = 0; i < p.models.size(); i++)
    if (modelVis[i] && office(p.models[i].first)) objects.drawModel(p.models[i].first, p.models[i].second);
  gprof.mark("obiekty (cull)");
  objects.cull(cam.frustum, cam.position, settings.viewDistance, false, settings.treeDetailDist, 0);
  gprof.mark("obiekty (rysowanie)");
  objects.drawInstances(false, nullptr, sky.sunDir);
  gprof.mark("teren");
  terrain.draw(cam, cam.frustum, false, nullptr, p.cursor, p.grid);
  gprof.mark("drogi");
  objects.drawRoads(cam.frustum, cam.position);
  gprof.mark("kable i modele");
  terrain.drawHoles(cam);
  cables.draw(p.cables, p.rackFront);
  if (p.fibMesh && !p.fibMesh->empty()) fibers.draw(*p.fibMesh, p.fibRev, nullptr, nullptr);
  if (p.signMesh) signs.draw(*p.signMesh, p.signRev, nullptr, nullptr, p.signGlow);
  if (p.ropeMesh) ropes.draw(*p.ropeMesh, p.ropeRev, p.ropeLive, p.ropeWipe);
  // opady (deszcz / śnieg) – półprzezroczyste, po obiektach nieprzezroczystych
  if (E.precip > 0.01f) {
    weatherShader_.use();
    bool snow = E.precipSnow;
    weatherShader_.set("uBox", snow ? 18.f : 22.f);
    weatherShader_.set("uHeight", 24.f);
    weatherShader_.set("uSnow", snow ? 1 : 0);
    weatherShader_.set("uSpeed", snow ? 1.1f : 8.5f);
    weatherShader_.set("uLen", 0.45f);
    glBindVertexArray(weatherVAO_);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    int count = int(E.precip * (snow ? 14000.f : 20000.f));
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, count);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
  }
  for (size_t i = 0; i < p.models.size(); i++)
    if (modelVis[i] && !office(p.models[i].first)) objects.drawModel(p.models[i].first, p.models[i].second);
  // szyby pojazdów: przezroczyste (mieszanie alfa), po obiektach nieprzezroczystych
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  for (size_t i = 0; i < p.models.size(); i++)
    if (modelVis[i]) objects.drawModel(p.models[i].first, p.models[i].second, 1);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  gprof.mark("trawa");
  if (E.snow < 0.75f) grass.draw(cam, terrain, settings.grassDistance);
  gprof.mark("niebo, woda, msaa");

  // niebo tylko tam, gdzie nic nie narysowano (głębia == 0)
  glDepthFunc(GL_GEQUAL);
  glDepthMask(GL_FALSE);
  skyShader_.use();
  gfx::drawFullscreen();
  glDepthMask(GL_TRUE);
  glDepthFunc(GL_GREATER);

  // kopia głębi dla wody i SSAO
  glBlitNamedFramebuffer(target.fbo, depthFb_.fbo, 0, 0, w_, h_, 0, 0, w_, h_, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
  target.bind();
  objects.drawWater(depthCopy_.id);
  if (p.viewModel) {
    // narzędzie w ręce: własny bufor głębi, by nie wchodziło w ściany
    float dz0 = 0.f;
    glClearNamedFramebufferfv(target.fbo, GL_DEPTH, 0, &dz0);
    objects.drawModel(p.viewModelProto, p.viewModelMatrix);
  }
  if (msaa_ > 1) glBlitNamedFramebuffer(sceneMS_.fbo, hdr_.fbo, 0, 0, w_, h_, 0, 0, w_, h_, GL_COLOR_BUFFER_BIT, GL_NEAREST);

  stats.chunks = terrain.drawnChunks;
  stats.instances = objects.drawnInstances;
  stats.impostors = objects.drawnImpostors;
  gprof.mark("post (ssao, bloom)");
  postProcess();
  gprof.endFrame();
}

void Renderer::postProcess() {
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_BLEND);
  // SSAO
  if (settings.ssao) {
    aoFb_.bind();
    ssaoShader_.use();
    ssaoShader_.set("uInvProj", glm::inverse(frame.proj));
    ssaoShader_.set("uTexel", vec2(1.f / w_, 1.f / h_));
    depthCopy_.bind(0);
    gfx::drawFullscreen();
    aoBlurFb_.bind();
    blurShader_.use();
    blurShader_.set("uTexel", vec2(1.f / aoFb_.w, 1.f / aoFb_.h));
    aoFb_.color[0].bind(0);
    gfx::drawFullscreen();
  } else {
    float one[4] = {1, 1, 1, 1};
    glClearNamedFramebufferfv(aoBlurFb_.fbo, GL_COLOR, 0, one);
  }
  // bloom
  if (settings.bloom && !bloom_.empty()) {
    bloomDown_.use();
    for (size_t i = 0; i < bloom_.size(); i++) {
      bloom_[i].bind();
      const gfx::Texture& src = i == 0 ? hdr_.color[0] : bloom_[i - 1].color[0];
      bloomDown_.set("uTexel", vec2(1.f / src.w, 1.f / src.h));
      bloomDown_.set("uFirst", i == 0 ? 1 : 0);
      src.bind(0);
      gfx::drawFullscreen();
    }
    bloomUp_.use();
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = int(bloom_.size()) - 1; i > 0; i--) {
      bloom_[i - 1].bind();
      bloomUp_.set("uTexel", vec2(1.f / bloom_[i].w, 1.f / bloom_[i].h));
      bloomUp_.set("uRadius", 1.0f);
      bloom_[i].color[0].bind(0);
      gfx::drawFullscreen();
    }
    glDisable(GL_BLEND);
  }
  // złożenie
  ldr_.bind();
  composite_.use();
  composite_.set("uExposure", exposure);
  composite_.set("uBloomStrength", settings.bloom ? 0.05f : 0.f);
  composite_.set("uAOStrength", settings.ssao ? 0.75f : 0.f);
  composite_.set("uSaturation", 1.28f);
  composite_.set("uContrast", 1.18f);
  composite_.set("uVignette", 0.35f);
  hdr_.color[0].bind(0);
  aoBlurFb_.color[0].bind(1);
  if (!bloom_.empty()) bloom_[0].color[0].bind(2);
  depthCopy_.bind(3);
  gfx::drawFullscreen();
  glGenerateTextureMipmap(ldr_.color[0].id);
}

void Renderer::renderPreview(const std::string& proto, float yaw, float pitch) {
  vec3 mn, mx;
  if (!objects.protoBounds(proto, mn, mx)) return;
  const int N = 768;
  if (!previewHdr_.fbo) {
    previewHdr_.create(N, N, {GL_RGBA16F}, GL_DEPTH_COMPONENT32F);
    // LDR z mipmapami: podgląd jest pomniejszany w oknie programu (wygładzanie cienkich prętów kratownicy)
    glCreateFramebuffers(1, &previewLdr_.fbo);
    previewLdr_.w = previewLdr_.h = N;
    gfx::Texture t = gfx::createTexture(GL_RGBA8, N, N, 1 + int(std::log2(float(N))), GL_LINEAR);
    glTextureParameteri(t.id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    previewLdr_.color.push_back(t);
    glNamedFramebufferTexture(previewLdr_.fbo, GL_COLOR_ATTACHMENT0, t.id, 0);
  }
  FrameUBO saved = frame;
  vec3 c = (mn + mx) * 0.5f;
  float r = std::max(glm::length(mx - mn) * 0.5f, 0.05f);
  const vec3 origin(0, 3000, 0);   // z dala od świata (bez lamp garażu)
  mat4 model = glm::translate(mat4(1), origin) * glm::rotate(mat4(1), yaw, vec3(0, 1, 0)) * glm::translate(mat4(1), -c);
  const float fov = glm::radians(28.f);
  float dist = r / std::sin(fov * 0.5f) * 1.02f;
  vec3 eye = origin + vec3(0, std::sin(pitch), std::cos(pitch)) * dist;
  mat4 view = glm::lookAt(eye, origin, vec3(0, 1, 0));
  // obraz odwrócony w pionie: UI czyta tekstury od górnego wiersza
  mat4 proj = glm::scale(mat4(1), vec3(1, -1, 1)) * Camera::reverseZ(fov, 1.f, std::max(0.02f, dist - r * 1.3f));
  frame.view = view;
  frame.proj = proj;
  frame.viewProj = proj * view;
  frame.invViewProj = glm::inverse(frame.viewProj);
  frame.camPos = vec4(eye, saved.camPos.w);
  frame.sunDir = vec4(glm::normalize(vec3(-0.45f, 0.75f, 0.6f)), 6.5f);
  frame.sunColor = vec4(1.0f, 0.97f, 0.93f, saved.sunColor.w);
  frame.skyParams.w = 0;   // bez cieni
  frame.env = vec4(0);
  frame.env2 = vec4(0);
  frame.skyTint = vec4(1, 1, 1, 0);
  frame.interiorA = frame.lamp = vec4(0);
  for (int i = 0; i < 3; i++) frame.interiorB[i] = vec4(0);
  frame.fogColor.w = 0;
  frame.screen = vec4(float(N), float(N), 1.f / N, 1.f / N);
  uploadFrame();
  previewHdr_.bind();
  glViewport(0, 0, N, N);
  float bg[4] = {0.42f, 0.45f, 0.5f, 1};
  glClearNamedFramebufferfv(previewHdr_.fbo, GL_COLOR, 0, bg);
  float dz = 0.f;
  glClearNamedFramebufferfv(previewHdr_.fbo, GL_DEPTH, 0, &dz);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_GREATER);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glFrontFace(GL_CW);   // odbicie w pionie odwraca kierunek ścian – bez tego światło padałoby od środka
  objects.drawModel(proto, model, 0);
  if (objects.protoBounds(proto + "_w", mn, mx)) objects.drawModel(proto + "_w", model, 0);   // siedziba: także wnętrze za szybami
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glDepthMask(GL_FALSE);
  objects.drawModel(proto, model, 1);
  glFrontFace(GL_CCW);
  glDepthMask(GL_TRUE);
  glDisable(GL_BLEND);
  glDisable(GL_DEPTH_TEST);
  previewLdr_.bind();
  glViewport(0, 0, N, N);
  composite_.use();
  composite_.set("uExposure", 0.8f);
  composite_.set("uBloomStrength", 0.f);
  composite_.set("uAOStrength", 0.f);
  composite_.set("uSaturation", 1.15f);
  composite_.set("uContrast", 1.15f);
  composite_.set("uVignette", 0.5f);
  composite_.set("uOpaque", 1);
  previewHdr_.color[0].bind(0);
  aoBlurFb_.color[0].bind(1);
  if (!bloom_.empty()) bloom_[0].color[0].bind(2);
  previewHdr_.depth.bind(3);
  gfx::drawFullscreen();
  composite_.set("uOpaque", 0);
  glGenerateTextureMipmap(previewLdr_.color[0].id);
  frame = saved;
  uploadFrame();
}

void Renderer::finalize(int winW, int winH) {
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, winW, winH);
  glDisable(GL_DEPTH_TEST);
  fxaa_.use();
  fxaa_.set("uTexel", vec2(1.f / w_, 1.f / h_));
  fxaa_.set("uEnabled", settings.fxaa ? 1 : 0);
  ldr_.color[0].bind(0);
  gfx::drawFullscreen();
}
