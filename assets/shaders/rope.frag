#include "lighting.glsl"
in vec3 vWorld;
in vec3 vNormal;
flat in vec3 vColor;
uniform float uGlow;   // szyld siedziby świeci po zmroku
layout(location = 0) out vec4 outColor;
void main() {
  Surface s;
  bool soil = vColor.r > 1.5;   // świeża ziemia nad wykopem (kolor + 2 w czerwieni): matowa i grudkowata
  s.albedo = soil ? vColor - vec3(2.0, 0.0, 0.0) : vColor;
  s.normal = normalize(vNormal);
  s.rough = soil ? 1.0 : 0.45;
  s.metal = 0.0;
  if (soil) {
    float n = 0.0, a = 0.5, f = 3.1;
    for (int k = 0; k < 4; k++, a *= 0.55, f *= 2.3) {
      vec2 p = vWorld.xz * f + vWorld.y * f * 0.7, i = floor(p), t = fract(p);
      t = t * t * (3.0 - 2.0 * t);
      vec4 h = fract(sin(vec4(dot(i, vec2(127.1, 311.7)), dot(i + vec2(1, 0), vec2(127.1, 311.7)), dot(i + vec2(0, 1), vec2(127.1, 311.7)), dot(i + vec2(1, 1), vec2(127.1, 311.7)))) * 43758.5453);
      n += a * mix(mix(h.x, h.y, t.x), mix(h.z, h.w, t.x), t.y);
    }
    s.albedo *= 0.45 + 1.05 * n;
    s.normal = normalize(s.normal + vec3(dFdx(n), 0.0, dFdy(n)) * 1.5);
  }
  s.ao = 1.0;
  s.translucency = 0.0;
  float sh = shadowFactor(vWorld, s.normal);
  vec3 c = shade(s, vWorld, sh);
  c += s.albedo * uGlow;
  outColor = vec4(applyFog(c, vWorld), 1.0);
}
