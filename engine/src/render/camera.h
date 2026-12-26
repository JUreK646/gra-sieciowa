#pragma once
// Kamera z odwróconym buforem głębi (reverse-Z, nieskończona płaszczyzna dalsza) i frustum.

#include "core/core.h"
#include <cmath>

struct Frustum {
  vec4 planes[5];  // lewa, prawa, dół, góra, bliska (dalekiej brak – nieskończoność)
  int count = 5;

  void fromMatrix(const mat4& m, bool hasFar = false) {
    auto row = [&](int r) { return vec4(m[0][r], m[1][r], m[2][r], m[3][r]); };
    vec4 r0 = row(0), r1 = row(1), r2 = row(2), r3 = row(3);
    vec4 p[6] = {r3 + r0, r3 - r0, r3 + r1, r3 - r1, r3 - r2, r2};
    count = hasFar ? 6 : 5;
    for (int i = 0; i < 5; i++) planes[i] = p[i] / glm::length(vec3(p[i]));
    (void)hasFar;
  }
  bool testAABB(vec3 mn, vec3 mx) const {
    for (int i = 0; i < 5; i++) {
      const vec4& p = planes[i];
      vec3 v(p.x > 0 ? mx.x : mn.x, p.y > 0 ? mx.y : mn.y, p.z > 0 ? mx.z : mn.z);
      if (glm::dot(vec3(p), v) + p.w < 0) return false;
    }
    return true;
  }
  bool testSphere(vec3 c, float r) const {
    for (int i = 0; i < 5; i++)
      if (glm::dot(vec3(planes[i]), c) + planes[i].w < -r) return false;
    return true;
  }
};

struct Camera {
  vec3 position{0, 100, 0};
  float yaw = 0;    // 0 = patrzy na -Z (północ)
  float pitch = 0;  // dodatni = w górę
  float fov = glm::radians(60.f);
  float aspect = 16.f / 9.f;
  float nearZ = 0.3f;

  mat4 view{1}, proj{1}, viewProj{1}, invViewProj{1};
  Frustum frustum;

  vec3 forward() const {
    float cp = std::cos(pitch);
    return {-std::sin(yaw) * cp, std::sin(pitch), -std::cos(yaw) * cp};
  }

  static mat4 reverseZ(float fov, float aspect, float n) {
    float f = 1.f / std::tan(fov / 2);
    mat4 m(0.f);
    m[0][0] = f / aspect;
    m[1][1] = f;
    m[2][3] = -1.f;
    m[3][2] = n;
    return m;
  }

  void update() {
    view = glm::lookAt(position, position + forward(), vec3(0, 1, 0));
    proj = reverseZ(fov, aspect, nearZ);
    viewProj = proj * view;
    invViewProj = glm::inverse(viewProj);
    frustum.fromMatrix(viewProj);
  }

  /** promień przez punkt ekranu (piksele) */
  void ray(vec2 px, vec2 size, vec3& o, vec3& d) const {
    vec2 ndc = vec2(px.x / size.x * 2 - 1, 1 - px.y / size.y * 2);
    vec4 a = invViewProj * vec4(ndc, 1.f, 1.f);   // bliska (reverse-Z: 1)
    vec4 b = invViewProj * vec4(ndc, 0.001f, 1.f);
    o = vec3(a) / a.w;
    d = glm::normalize(vec3(b) / b.w - o);
  }

  /** rzut na ekran: false gdy za kamerą */
  bool project(vec3 p, vec2 size, vec2& out, float& depth) const {
    vec4 c = viewProj * vec4(p, 1);
    if (c.w < 0.1f) return false;
    out = vec2((c.x / c.w * 0.5f + 0.5f) * size.x, (1 - (c.y / c.w * 0.5f + 0.5f)) * size.y);
    depth = c.w;
    return true;
  }
};
