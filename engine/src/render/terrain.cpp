#include <cmath>
#include "render/renderer.h"

static constexpr int CHUNK = 64;
static constexpr int LODS = 5;

void TerrainRenderer::init(const MapData& map, int texSize) {
  map_ = &map;
  shader_.load("terrain.vert", "terrain.frag");
  shadowShader_.load("terrain.vert", "terrain.frag", "#define SHADOW\n");
  holeShader_.load("hole.vert", "hole.frag");
  deformShader_.load("deform.vert", "terrain.frag", "#define DEFORM\n");
  deformShadow_.load("deform.vert", "terrain.frag", "#define DEFORM\n#define SHADOW\n");
  {
    mask_ = gfx::createTexture(GL_R8, 2048, 2048, 1, GL_LINEAR);
    std::vector<uint8_t> z(2048 * 2048, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(mask_.id, 0, 0, 0, 2048, 2048, GL_RED, GL_UNSIGNED_BYTE, z.data());
  }
  glCreateVertexArrays(1, &holeVAO_);
  const int n = map.res;

  height_ = gfx::createTexture(GL_R32F, n, n, 1, GL_NEAREST);
  glTextureSubImage2D(height_.id, 0, 0, 0, n, n, GL_RED, GL_FLOAT, map.heights.data());

  std::vector<uint8_t> nrm(size_t(n) * n * 4);
  const float* h = map.heights.data();
  float c2 = map.cell * 2;
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float l = h[j * n + std::max(i - 1, 0)], r = h[j * n + std::min(i + 1, n - 1)];
      float u = h[std::max(j - 1, 0) * n + i], d = h[std::min(j + 1, n - 1) * n + i];
      vec3 v = glm::normalize(vec3((l - r) / c2, 1, (u - d) / c2));
      uint8_t* o = &nrm[(size_t(j) * n + i) * 4];
      o[0] = uint8_t((v.x * 0.5f + 0.5f) * 255);
      o[1] = uint8_t((v.y * 0.5f + 0.5f) * 255);
      o[2] = uint8_t((v.z * 0.5f + 0.5f) * 255);
      o[3] = 255;
    }
  normal_ = gfx::createTexture(GL_RGBA8, n, n, 1, GL_LINEAR);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(normal_.id, 0, 0, 0, n, n, GL_RGBA, GL_UNSIGNED_BYTE, nrm.data());

  macro_ = gfx::loadTexture(map.dir + "/albedo.png", gfx::TexKind::Color, 4096, false);
  splat0_ = gfx::loadTexture(map.dir + "/splat0.png", gfx::TexKind::Linear, 4096, false);
  splat1_ = gfx::loadTexture(map.dir + "/splat1.png", gfx::TexKind::Linear, 4096, false);

  // warstwy materiałów: 0 trawa, 1 gleba, 2 ściółka, 3 skała, 4 błoto, 5 łąka/zboże, 6 żwir
  const char* layers[] = {"grass", "soil", "forest_floor", "rock", "mud", "meadow", "gravel"};
  const float tiles[] = {3.2f, 4.0f, 4.0f, 6.0f, 4.0f, 3.5f, 3.0f};
  std::vector<std::string> a, nn, arm;
  for (auto* l : layers) {
    a.push_back(core::asset(std::string("textures/") + l + "/albedo.jpg"));
    nn.push_back(core::asset(std::string("textures/") + l + "/normal.jpg"));
    arm.push_back(core::asset(std::string("textures/") + l + "/arm.jpg"));
  }
  albedo_ = gfx::loadTextureArray(a, gfx::TexKind::Color, texSize);
  nrm_ = gfx::loadTextureArray(nn, gfx::TexKind::Normal, texSize);
  arm_ = gfx::loadTextureArray(arm, gfx::TexKind::Linear, texSize);
  // średni kolor każdej warstwy z najmniejszego poziomu mipmap
  int top = 1 + int(std::floor(std::log2(texSize))) - 1;
  for (int i = 0; i < 8; i++) {
    tile_[i] = i < 7 ? tiles[i] : 4.f;
    avg_[i] = vec4(0.2f);
  }
  std::vector<float> px(4 * 7);
  glGetTextureImage(albedo_.id, top, GL_RGBA, GL_FLOAT, GLsizei(px.size() * 4), px.data());
  for (int i = 0; i < 7; i++) {
    auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    avg_[i] = vec4(lin(px[i * 4]), lin(px[i * 4 + 1]), lin(px[i * 4 + 2]), 1);
    LOG("Warstwa terenu %s: średni kolor %.3f %.3f %.3f", layers[i], avg_[i].r, avg_[i].g, avg_[i].b);
  }

  // siatki LOD z fartuchem
  for (int lod = 0; lod < LODS; lod++) {
    int segs = CHUNK >> lod;
    int side = segs + 3;
    std::vector<float> verts;
    for (int z = -1; z <= segs + 1; z++)
      for (int x = -1; x <= segs + 1; x++) {
        verts.push_back(float(x));
        verts.push_back(float(z));
      }
    std::vector<uint16_t> idx;
    for (int z = 0; z < side - 1; z++)
      for (int x = 0; x < side - 1; x++) {
        uint16_t a0 = uint16_t(z * side + x), b0 = uint16_t(a0 + 1), c0 = uint16_t(a0 + side), d0 = uint16_t(c0 + 1);
        if ((x + z) % 2 == 0) idx.insert(idx.end(), {a0, c0, b0, b0, c0, d0});
        else idx.insert(idx.end(), {a0, c0, d0, a0, d0, b0});
      }
    GLuint vao, vb, ib;
    glCreateVertexArrays(1, &vao);
    glCreateBuffers(1, &vb);
    glCreateBuffers(1, &ib);
    glNamedBufferStorage(vb, GLsizeiptr(verts.size() * 4), verts.data(), 0);
    glNamedBufferStorage(ib, GLsizeiptr(idx.size() * 2), idx.data(), 0);
    glVertexArrayVertexBuffer(vao, 0, vb, 0, 8);
    glVertexArrayElementBuffer(vao, ib);
    glEnableVertexArrayAttrib(vao, 0);
    glVertexArrayAttribFormat(vao, 0, 2, GL_FLOAT, GL_FALSE, 0);
    glVertexArrayAttribBinding(vao, 0, 0);
    lods_.push_back({vao, int(idx.size()), segs});
  }
  int nc = (n - 1) / CHUNK;
  for (int cz = 0; cz < nc; cz++)
    for (int cx = 0; cx < nc; cx++) {
      float mn = 1e9f, mx = -1e9f;
      for (int j = cz * CHUNK; j <= (cz + 1) * CHUNK; j++)
        for (int i = cx * CHUNK; i <= (cx + 1) * CHUNK; i++) {
          mn = std::min(mn, h[j * n + i]);
          mx = std::max(mx, h[j * n + i]);
        }
      chunks_.push_back({cx, cz, mn - 15, mx + 1});
    }
}

int TerrainRenderer::nearHoles(vec3 eye, float radius, vec4* A, vec4* B, vec4* M, int maxN) const {
  int n = 0;
  if (!holes_) return 0;
  for (auto& h : *holes_) {
    if (n >= maxN) break;
    if (segDist(vec2(eye.x, eye.z), h.a, h.b) > radius) continue;
    // środek osi wykopu, by dno było płaskie na wysokości terenu w środku
    vec2 c = (h.a + h.b) * 0.5f;
    A[n] = vec4(h.a.x, h.a.y, h.b.x, h.b.y);
    B[n] = vec4(h.radius, h.depth, map_->heightAt(c.x, c.y), 0);
    if (M) M[n] = vec4(h.mound.x, h.mound.y, h.moundH, h.moundR);
    n++;
  }
  return n;
}

void TerrainRenderer::setHoleUniforms(gfx::Shader& s, vec3 eye) {
  vec4 A[48], B[48];
  int n = nearHoles(eye, 400.f, A, B, nullptr, 48);
  if (n) {
    s.setArray("uHoleA", A, n);
    s.setArray("uHoleB", B, n);
  }
  s.set("uHoleCount", n);
}

void TerrainRenderer::drawHoles(const Camera& cam) {
  if (!holes_ || holes_->empty()) return;
  vec4 A[48], B[48], M[48];
  int n = nearHoles(cam.position, 400.f, A, B, M, 48);
  if (!n) return;
  holeShader_.use();
  holeShader_.setArray("uHoleA", A, n);
  holeShader_.setArray("uHoleB", B, n);
  holeShader_.setArray("uMounds", M, n);
  holeShader_.set("uHoleCount", n);
  holeShader_.set("uSize", map_->size);
  holeShader_.set("uCell", map_->cell);
  holeShader_.set("uRes", float(map_->res));
  height_.bind(0);
  albedo_.bind(5);
  nrm_.bind(6);
  glBindVertexArray(holeVAO_);
  glDisable(GL_CULL_FACE);
  glDrawArraysInstanced(GL_TRIANGLES, 0, 24 * 9 + 20 * 3, n);
}

void TerrainRenderer::setTerrainUniforms(gfx::Shader& s, bool shadow, vec4 cursor, float grid) {
  s.set("uCell", map_->cell);
  s.set("uSize", map_->size);
  s.set("uRes", float(map_->res));
  height_.bind(0);
  if (!shadow) {
    normal_.bind(1);
    macro_.bind(2);
    splat0_.bind(3);
    splat1_.bind(4);
    albedo_.bind(5);
    nrm_.bind(6);
    arm_.bind(7);
    s.setArray("uTile", tile_, 8);
    s.setArray("uLayerAvg", avg_, 8);
    s.set("uCursor", cursor);
    s.set("uGrid", grid);
  }
}

void TerrainRenderer::draw(const Camera& cam, const Frustum& fr, bool shadow, const mat4* lightVP, vec4 cursor, float grid) {
  gfx::Shader& s = shadow ? shadowShader_ : shader_;
  s.use();
  setTerrainUniforms(s, shadow, cursor, grid);
  setHoleUniforms(s, cam.position);
  if (shadow) s.set("uLightViewProj", *lightVP);
  // kafle odkształconej gleby w pobliżu: zwykły teren jest tam wycinany
  {
    vec4 rects[64];
    int n = 0;
    float T = DeformField::TILE * DeformField::CELL;
    for (auto& [k, t] : dtiles_) {
      if (!t.active || n >= 64) continue;
      vec2 c(t.x0 + T * 0.5f, t.z0 + T * 0.5f);
      if (glm::length(c - vec2(cam.position.x, cam.position.z)) > 450.f) continue;
      rects[n++] = vec4(t.x0, t.z0, t.x0 + T, t.z0 + T);
    }
    if (n) s.setArray("uDeform", rects, n);
    s.set("uDeformCount", n);
  }
  float cw = CHUNK * map_->cell;
  int curLod = -1, drawn = 0;
  vec3 eye = cam.position;
  for (auto& ch : chunks_) {
    float x0 = ch.cx * cw - map_->size / 2, z0 = ch.cz * cw - map_->size / 2;
    if (!fr.testAABB(vec3(x0, ch.minY, z0), vec3(x0 + cw, ch.maxY, z0 + cw))) continue;
    float dx = std::max({x0 - eye.x, 0.f, eye.x - (x0 + cw)});
    float dz = std::max({z0 - eye.z, 0.f, eye.z - (z0 + cw)});
    float dy = std::max({ch.minY - eye.y, 0.f, eye.y - ch.maxY});
    float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    int lod = int(std::floor(std::log2(std::max(dist, 1.f) / 190.f) + 1));
    lod = std::clamp(lod, 0, LODS - 1);
    if (shadow) lod = std::min(lod + 1, LODS - 1);
    const Lod& L = lods_[lod];
    if (lod != curLod) {
      glBindVertexArray(L.vao);
      s.set("uStep", float(1 << lod));
      s.set("uSegs", float(L.segs));
      curLod = lod;
    }
    s.set("uChunkOrigin", vec2(float(ch.cx * CHUNK), float(ch.cz * CHUNK)));
    glDrawElements(GL_TRIANGLES, L.count, GL_UNSIGNED_SHORT, nullptr);
    drawn++;
  }
  if (!shadow) drawnChunks = drawn;
  drawDeform(fr, shadow, lightVP, cursor, grid, cam.position);
}

void TerrainRenderer::updateDeform() {
  if (!deform_ || deform_->dirty.empty()) return;
  const int N = DeformField::TILE;
  const float C = DeformField::CELL;
  int rebuilt = 0;
  for (auto it = deform_->dirty.begin(); it != deform_->dirty.end() && rebuilt < 24;) {
    int64_t k = *it;
    it = deform_->dirty.erase(it);
    rebuilt++;
    int ti = int(k >> 32), tj = int(int32_t(k & 0xffffffff));
    int i0 = ti * N, j0 = tj * N;
    DTile& t = dtiles_[k];
    t.x0 = i0 * C;
    t.z0 = j0 * C;
    bool any = false;
    for (int j = 0; j <= N && !any; j++)
      for (int i = 0; i <= N && !any; i++)
        if (deform_->at(i0 + i, j0 + j) != 0.f) any = true;
    t.active = any;
    // maska trawy (2 m na piksel)
    {
      float px = 2048.f / map_->size;
      int mx0 = int((t.x0 + map_->size * 0.5f) * px), mz0 = int((t.z0 + map_->size * 0.5f) * px);
      int mw = std::max(1, int(N * C * px));
      if (mx0 >= 0 && mz0 >= 0 && mx0 + mw <= 2048 && mz0 + mw <= 2048) {
        std::vector<uint8_t> m(size_t(mw) * mw, 0);
        int per = std::max(1, N / mw);
        for (int j = 0; j <= N; j++)
          for (int i = 0; i <= N; i++)
            if (deform_->at(i0 + i, j0 + j) < -0.015f) m[size_t(std::min(j / per, mw - 1)) * mw + std::min(i / per, mw - 1)] = 255;
        applyGrassClear(mx0, mz0, mw, m);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTextureSubImage2D(mask_.id, 0, mx0, mz0, mw, mw, GL_RED, GL_UNSIGNED_BYTE, m.data());
      }
    }
    if (!any) {
      t.count = 0;
      continue;
    }
    // siatka (N+1)^2 + fartuch wzdłuż krawędzi (zakrywa szczeliny z ogólnym terenem)
    auto P = [&](int i, int j) {
      float x = (i0 + i) * C, z = (j0 + j) * C;
      return vec3(x, map_->heightAt(x, z) + deform_->at(i0 + i, j0 + j), z);
    };
    std::vector<vec3> pos((N + 1) * (N + 1)), nrm((N + 1) * (N + 1));
    std::vector<float> dep((N + 1) * (N + 1));
    for (int j = 0; j <= N; j++)
      for (int i = 0; i <= N; i++) {
        pos[j * (N + 1) + i] = P(i, j);
        dep[j * (N + 1) + i] = std::max(0.f, -deform_->at(i0 + i, j0 + j));
      }
    for (int j = 0; j <= N; j++)
      for (int i = 0; i <= N; i++) {
        vec3 l = P(i - 1, j), r = P(i + 1, j), d = P(i, j - 1), u = P(i, j + 1);
        nrm[j * (N + 1) + i] = glm::normalize(glm::cross(u - d, r - l));
      }
    std::vector<float> v;
    v.reserve(size_t(N) * N * 6 * 7 + size_t(N) * 4 * 6 * 7);
    t.minY = 1e9f;
    t.maxY = -1e9f;
    auto put = [&](vec3 p, vec3 n, float d) {
      v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z, d});
      t.minY = std::min(t.minY, p.y);
      t.maxY = std::max(t.maxY, p.y);
    };
    auto idx = [&](int i, int j) { return j * (N + 1) + i; };
    for (int j = 0; j < N; j++)
      for (int i = 0; i < N; i++) {
        int a = idx(i, j), b = idx(i + 1, j), c = idx(i + 1, j + 1), d = idx(i, j + 1);
        put(pos[a], nrm[a], dep[a]); put(pos[d], nrm[d], dep[d]); put(pos[c], nrm[c], dep[c]);
        put(pos[a], nrm[a], dep[a]); put(pos[c], nrm[c], dep[c]); put(pos[b], nrm[b], dep[b]);
      }
    auto skirt = [&](int a, int b) {
      vec3 pa = pos[a], pb = pos[b], qa = pa - vec3(0, 0.5f, 0), qb = pb - vec3(0, 0.5f, 0);
      put(pa, nrm[a], 0); put(qa, nrm[a], 0); put(qb, nrm[b], 0);
      put(pa, nrm[a], 0); put(qb, nrm[b], 0); put(pb, nrm[b], 0);
    };
    for (int i = 0; i < N; i++) {
      skirt(idx(i, 0), idx(i + 1, 0));
      skirt(idx(i + 1, N), idx(i, N));
      skirt(idx(0, i + 1), idx(0, i));
      skirt(idx(N, i), idx(N, i + 1));
    }
    if (!t.vao) {
      glCreateVertexArrays(1, &t.vao);
      glCreateBuffers(1, &t.vbo);
      glVertexArrayVertexBuffer(t.vao, 0, t.vbo, 0, 7 * sizeof(float));
      int sizes[3] = {3, 3, 1}, offs[3] = {0, 3, 6};
      for (int a = 0; a < 3; a++) {
        glEnableVertexArrayAttrib(t.vao, a);
        glVertexArrayAttribFormat(t.vao, a, sizes[a], GL_FLOAT, GL_FALSE, offs[a] * sizeof(float));
        glVertexArrayAttribBinding(t.vao, a, 0);
      }
    }
    glNamedBufferData(t.vbo, GLsizeiptr(v.size() * sizeof(float)), v.data(), GL_STATIC_DRAW);
    t.count = int(v.size() / 7);
  }
}

void TerrainRenderer::drawDeform(const Frustum& fr, bool shadow, const mat4* lightVP, vec4 cursor, float grid, vec3 eye) {
  if (dtiles_.empty()) return;
  gfx::Shader& s = shadow ? deformShadow_ : deformShader_;
  s.use();
  setTerrainUniforms(s, shadow, cursor, grid);
  setHoleUniforms(s, eye);
  if (shadow) s.set("uLightViewProj", *lightVP);
  float T = DeformField::TILE * DeformField::CELL;
  for (auto& [k, t] : dtiles_) {
    if (!t.active || !t.count) continue;
    if (!fr.testAABB(vec3(t.x0, t.minY - 0.6f, t.z0), vec3(t.x0 + T, t.maxY + 0.1f, t.z0 + T))) continue;
    glBindVertexArray(t.vao);
    glDrawArrays(GL_TRIANGLES, 0, t.count);
  }
}

void TerrainRenderer::applyGrassClear(int mx0, int mz0, int mw, std::vector<uint8_t>& m) const {
  if (!map_) return;
  float px = 2048.f / map_->size;
  const float hs = map_->size * 0.5f, ax = mx0 / px - hs, az = mz0 / px - hs, bw = mw / px;
  for (auto& c : grassClear_) {
    if (c.x + c.z < ax || c.x - c.z > ax + bw || c.y + c.z < az || c.y - c.z > az + bw) continue;
    for (int j = 0; j < mw; j++)
      for (int i = 0; i < mw; i++) {
        float x = (mx0 + i + 0.5f) / px - map_->size * 0.5f, z = (mz0 + j + 0.5f) / px - map_->size * 0.5f;
        if (glm::length(vec2(x - c.x, z - c.y)) < c.z) m[size_t(j) * mw + i] = 255;
      }
  }
}

void TerrainRenderer::clearGrass(const std::vector<vec3>& cs) {
  if (!map_ || cs.empty()) return;
  const float px = 2048.f / map_->size, half = map_->size * 0.5f;
  int x0 = 2047, z0 = 2047, x1 = 0, z1 = 0;
  auto lo = [&](float v) { return std::clamp(int((v + half) * px) - 1, 0, 2047); };
  auto hi = [&](float v) { return std::clamp(int((v + half) * px) + 2, 0, 2047); };
  for (auto& c : cs) {
    x0 = std::min(x0, lo(c.x - c.z)), x1 = std::max(x1, hi(c.x + c.z));
    z0 = std::min(z0, lo(c.y - c.z)), z1 = std::max(z1, hi(c.y + c.z));
  }
  const int w = x1 - x0 + 1, h = z1 - z0 + 1;
  std::vector<uint8_t> m(size_t(w) * h, 0);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glGetTextureSubImage(mask_.id, 0, x0, z0, 0, w, h, 1, GL_RED, GL_UNSIGNED_BYTE, GLsizei(m.size()), m.data());
  for (auto& c : cs)
    for (int j = lo(c.y - c.z); j <= hi(c.y + c.z); j++)
      for (int i = lo(c.x - c.z); i <= hi(c.x + c.z); i++)
        if (glm::length(vec2((i + 0.5f) / px - half - c.x, (j + 0.5f) / px - half - c.y)) < c.z) m[size_t(j - z0) * w + (i - x0)] = 255;
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(mask_.id, 0, x0, z0, w, h, GL_RED, GL_UNSIGNED_BYTE, m.data());
  grassClear_.insert(grassClear_.end(), cs.begin(), cs.end());
}

void TerrainRenderer::clearGrass(vec2 c, float r) {
  if (!map_) return;
  grassClear_.push_back(vec3(c.x, c.y, r));
  float px = 2048.f / map_->size;
  int mx0 = std::max(0, int((c.x - r + map_->size * 0.5f) * px) - 1), mz0 = std::max(0, int((c.y - r + map_->size * 0.5f) * px) - 1);
  int mw = std::min(2048 - std::max(mx0, mz0), int(2 * r * px) + 3);
  if (mw <= 0) return;
  std::vector<uint8_t> m(size_t(mw) * mw, 0);
  glGetTextureSubImage(mask_.id, 0, mx0, mz0, 0, mw, mw, 1, GL_RED, GL_UNSIGNED_BYTE, GLsizei(m.size()), m.data());
  applyGrassClear(mx0, mz0, mw, m);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(mask_.id, 0, mx0, mz0, mw, mw, GL_RED, GL_UNSIGNED_BYTE, m.data());
}
