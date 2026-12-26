#include <cmath>
#include "render/renderer.h"

static constexpr float PI_F = 3.14159265358979f;

void Sky::init(const std::string& hdrPath, vec3 desiredSun) {
  std::vector<float> px;
  tex = gfx::loadHDR(hdrPath, &px);
  int W = tex.w, H = tex.h;

  // 1. słońce = najjaśniejszy obszar HDRI
  int step = std::max(1, W / 1024);
  float best = 0;
  int bx = 0, by = 0;
  for (int y = 0; y < H / 2; y += step)
    for (int x = 0; x < W; x += step) {
      const float* p = &px[(size_t(y) * W + x) * 3];
      float l = p[0] * 0.2126f + p[1] * 0.7152f + p[2] * 0.0722f;
      if (l > best) { best = l; bx = x; by = y; }
    }
  float theta = (float(bx) / W - 0.5f) * 2 * PI_F;
  float phi = float(by) / H * PI_F;
  vec3 rs(std::cos(theta) * std::sin(phi), std::cos(phi), std::sin(theta) * std::sin(phi));
  float elev = std::asin(rs.y);
  // kolor słońca: średnia wokół maksimum
  vec3 sc(0);
  int cnt = 0;
  for (int dy = -6; dy <= 6; dy++)
    for (int dx = -6; dx <= 6; dx++) {
      int x = (bx + dx + W) % W, y = std::clamp(by + dy, 0, H - 1);
      const float* p = &px[(size_t(y) * W + x) * 3];
      sc += vec3(p[0], p[1], p[2]);
      cnt++;
    }
  sc /= float(cnt);
  sunColor = glm::mix(vec3(1.0f, 0.96f, 0.90f), sc / std::max(std::max(sc.r, sc.g), sc.b), 0.35f);
  LOG("HDRI %dx%d, słońce: elewacja %.1f°, jasność %.0f", W, H, glm::degrees(elev), best);

  // 2. obrót HDRI tak, by azymut słońca zgadzał się z mapą
  float azW = std::atan2(desiredSun.z, desiredSun.x);
  rotation = theta - azW;
  float c = std::cos(rotation), s = std::sin(rotation);
  auto toWorld = [&](vec3 r) { return vec3(r.x * c + r.z * s, r.y, -r.x * s + r.z * c); };
  sunDir = glm::normalize(toWorld(rs));
  // zbyt nisko/wysoko -> korygujemy elewację w rozsądny zakres
  if (elev < glm::radians(18.f) || elev > glm::radians(70.f)) {
    float e = glm::clamp(elev, glm::radians(18.f), glm::radians(70.f));
    vec2 h = glm::normalize(vec2(sunDir.x, sunDir.z));
    sunDir = vec3(h.x * std::cos(e), std::sin(e), h.y * std::cos(e));
  }

  // HDRI ma nieprzycięte słońce (dziesiątki tysięcy) – rysujemy je analitycznie, więc w teksturze je przycinamy
  // Słońce wędruje po niebie (cykl dnia), więc z HDRI usuwamy też poświatę wokół jego pierwotnego miejsca:
  // piksele bliżej niż ~14° zastępujemy kolorem nieba z pierścienia 14–18°.
  {
    vec3 ring(0);
    double rw = 0;
    auto dirAt = [&](int x, int y) {
      float th = ((x + 0.5f) / W - 0.5f) * 2 * PI_F, ph = (y + 0.5f) / H * PI_F;
      return vec3(std::cos(th) * std::sin(ph), std::cos(ph), std::sin(th) * std::sin(ph));
    };
    const float c14 = std::cos(glm::radians(14.f)), c18 = std::cos(glm::radians(18.f)), c6 = std::cos(glm::radians(6.f));
    for (int y = 0; y < H; y += 2)
      for (int x = 0; x < W; x += 2) {
        float d = glm::dot(dirAt(x, y), rs);
        if (d < c14 && d > c18) {
          const float* p = &px[(size_t(y) * W + x) * 3];
          ring += vec3(p[0], p[1], p[2]);
          rw += 1;
        }
      }
    if (rw > 0) {
      ring /= float(rw);
      for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
          float d = glm::dot(dirAt(x, y), rs);
          if (d < c14) continue;
          float k = glm::smoothstep(c14, c6, d);
          float* p = &px[(size_t(y) * W + x) * 3];
          for (int ch = 0; ch < 3; ch++) p[ch] = glm::mix(std::min(p[ch], ring[ch] * 1.6f), ring[ch], k);
        }
    }
  }
  {
    std::vector<float> cl = px;
    for (size_t i = 0; i < cl.size() / 3; i++) {
      float l = cl[i * 3] * 0.2126f + cl[i * 3 + 1] * 0.7152f + cl[i * 3 + 2] * 0.0722f;
      if (l > 4.f)
        for (int ch = 0; ch < 3; ch++) cl[i * 3 + ch] *= 4.f / l;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTextureSubImage2D(tex.id, 0, 0, 0, W, H, GL_RGB, GL_FLOAT, cl.data());
    glGenerateTextureMipmap(tex.id);
  }

  // 3. harmoniki sferyczne (irradiancja), z przyciętym słońcem
  double shs[9][3] = {};
  int sstep = std::max(1, W / 256);
  vec3 hz(0);
  double hzw = 0;
  for (int y = 0; y < H; y += sstep) {
    float ph = (y + 0.5f) / H * PI_F;
    float dOmega = (2 * PI_F / W * sstep) * (PI_F / H * sstep) * std::sin(ph);
    for (int x = 0; x < W; x += sstep) {
      float th = ((x + 0.5f) / W - 0.5f) * 2 * PI_F;
      vec3 r(std::cos(th) * std::sin(ph), std::cos(ph), std::sin(th) * std::sin(ph));
      vec3 d = toWorld(r);
      const float* p = &px[(size_t(y) * W + x) * 3];
      vec3 col(p[0], p[1], p[2]);
      float l = glm::dot(col, vec3(0.2126f, 0.7152f, 0.0722f));
      if (l > 8.f) col *= 8.f / l;
      if (d.y < 0) col = glm::mix(col, vec3(0.18f, 0.17f, 0.13f) * 0.6f, 0.7f);  // dół: zastępczo ziemia
      float b[9] = {0.282095f, 0.488603f * d.y, 0.488603f * d.z, 0.488603f * d.x, 1.092548f * d.x * d.y,
                    1.092548f * d.y * d.z, 0.315392f * (3 * d.z * d.z - 1), 1.092548f * d.x * d.z,
                    0.546274f * (d.x * d.x - d.y * d.y)};
      for (int k = 0; k < 9; k++)
        for (int ch = 0; ch < 3; ch++) shs[k][ch] += col[ch] * b[k] * dOmega;
      if (d.y > 0.02f && d.y < 0.15f) {
        hz += col;
        hzw += 1;
      }
    }
  }
  for (int k = 0; k < 9; k++) sh[k] = vec4(float(shs[k][0]), float(shs[k][1]), float(shs[k][2]), 0);
  horizon = hzw > 0 ? hz / float(hzw) : vec3(0.6f, 0.7f, 0.8f);
  LOG("Horyzont: %.2f %.2f %.2f", horizon.r, horizon.g, horizon.b);
}
