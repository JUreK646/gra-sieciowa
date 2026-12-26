#include "render/renderer.h"

void RopeRenderer::init() {
  shader_.load("rope.vert", "rope.frag");
  glCreateVertexArrays(2, vao_);
  glCreateBuffers(2, vbo_);
  for (int k = 0; k < 2; k++) {
    glVertexArrayVertexBuffer(vao_[k], 0, vbo_[k], 0, 9 * sizeof(float));
    for (int i = 0; i < 3; i++) {
      glEnableVertexArrayAttrib(vao_[k], i);
      glVertexArrayAttribFormat(vao_[k], i, 3, GL_FLOAT, GL_FALSE, i * 3 * sizeof(float));
      glVertexArrayAttribBinding(vao_[k], i, 0);
    }
  }
}

void RopeRenderer::draw(const std::vector<float>& still, uint64_t rev, const std::vector<float>* live,
                        const std::vector<std::pair<size_t, size_t>>* wipe, float glow) {
  shader_.use();
  shader_.set("uGlow", glow);
  glDisable(GL_CULL_FACE);
  if (!still.empty()) {
    if (rev != rev_ || !uploaded_) {   // do GPU tylko po zmianie siatki
      glNamedBufferData(vbo_[0], GLsizeiptr(still.size() * sizeof(float)), still.data(), GL_STATIC_DRAW);
      rev_ = rev;
      uploaded_ = true;
    } else if (wipe) {
      const float zero = 0.f;   // zerowe trójkąty nic nie rysują
      for (auto& [off, n] : *wipe)
        if (n > 0 && off + n <= still.size()) glClearNamedBufferSubData(vbo_[0], GL_R32F, GLintptr(off * 4), GLsizeiptr(n * 4), GL_RED, GL_FLOAT, &zero);
    }
    glBindVertexArray(vao_[0]);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(still.size() / 9));
  }
  if (live && !live->empty()) {
    glNamedBufferData(vbo_[1], GLsizeiptr(live->size() * sizeof(float)), live->data(), GL_STREAM_DRAW);
    glBindVertexArray(vao_[1]);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(live->size() / 9));
  }
}
