#include <cmath>
#include "render/renderer.h"

void GrassRenderer::init() {
  shader_.load("grass.vert", "grass.frag");
  glCreateVertexArrays(1, &vao_);
}

void GrassRenderer::draw(const Camera& cam, const TerrainRenderer& terrain, float radius) {
  blades = 0;
  if (radius <= 1.f) return;
  const MapData* map = terrain.map();
  vec3 e = cam.position;
  float ground = map->heightAt(e.x, e.z);
  if (e.y - ground > radius * 2.2f) return;  // z wysoka trawy i tak nie widać
  const float T = 8.f;
  shader_.use();
  shader_.set("uTileSize", T);
  shader_.set("uRadius", radius);
  shader_.set("uSize", map->size);
  shader_.set("uCell", map->cell);
  shader_.set("uRes", float(map->res));
  {
    vec4 A[32], B[32], M[32];
    int n = terrain.nearHoles(e, radius + 10.f, A, B, M, 32);
    if (n) {
      shader_.setArray("uHoleA", A, n);
      shader_.setArray("uHoleB", B, n);
      shader_.setArray("uMounds", M, n);
    }
    shader_.set("uHoleCount", n);
  }
  terrain.heightTex().bind(0);
  terrain.deformMask().bind(6);
  terrain.macroTex().bind(2);
  terrain.splat0Tex().bind(3);
  terrain.splat1Tex().bind(4);
  glBindVertexArray(vao_);
  glDisable(GL_CULL_FACE);
  int r = int(std::ceil(radius / T));
  int ci = int(std::floor(e.x / T)), cj = int(std::floor(e.z / T));
  for (int j = cj - r; j <= cj + r; j++)
    for (int i = ci - r; i <= ci + r; i++) {
      vec2 o(i * T, j * T);
      vec2 c = o + vec2(T * 0.5f);
      float d = glm::length(c - vec2(e.x, e.z));
      if (d > radius + T) continue;
      if (!map->inside(c.x, c.y, 4)) continue;
      float h = map->heightAt(c.x, c.y);
      if (!cam.frustum.testAABB(vec3(o.x, h - 4, o.y), vec3(o.x + T, h + 4, o.y + T))) continue;
      int count;
      float widthMul;
      if (d < 14) { count = 1600; widthMul = 1.0f; }
      else if (d < 28) { count = 700; widthMul = 1.5f; }
      else { count = 260; widthMul = 2.4f; }
      shader_.set("uTileOrigin", o);
      shader_.set("uWidthMul", widthMul);
      glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 7, count);
      blades += count;
    }
}
