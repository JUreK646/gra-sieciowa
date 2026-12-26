#include "render/renderer.h"

void CableRenderer::init() {
  shader_.load("cable.vert", "cable.frag");
  glCreateVertexArrays(1, &vao_);
}

void CableRenderer::draw(const std::vector<CableDraw>& cables, vec3 front) {
  if (cables.empty()) return;
  vec4 A[32], B[32];
  int n = 0;
  for (auto& c : cables) {
    if (n >= 32) break;
    A[n] = vec4(c.a, 0);
    B[n] = vec4(c.b, 0);
    n++;
  }
  vec4 C[32];
  for (int i = 0; i < n; i++) C[i] = vec4(cables[i].color, 1);
  shader_.use();
  shader_.setArray("uCableA", A, n);
  shader_.setArray("uCableB", B, n);
  shader_.setArray("uCableC", C, n);
  shader_.set("uFront", front);
  glBindVertexArray(vao_);
  glDisable(GL_CULL_FACE);
  glDrawArraysInstanced(GL_TRIANGLES, 0, 16 * 6 * 6, n);
}
