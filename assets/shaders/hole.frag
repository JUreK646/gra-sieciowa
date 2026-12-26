#include "lighting.glsl"

in vec3 vWorld;
in vec3 vNormal;
in float vDepth01;
flat in int vHole;
flat in int vPart;
uniform vec4 uHoleA[48];
uniform vec4 uHoleB[48];
uniform int uHoleCount;
layout(binding = 5) uniform sampler2DArray uLayerAlbedo;
layout(binding = 6) uniform sampler2DArray uLayerNormal;
layout(location = 0) out vec4 outColor;

float segDist(vec2 p, vec2 a, vec2 b) {
  vec2 e = b - a;
  float l2 = dot(e, e);
  float t = l2 > 1e-8 ? clamp(dot(p - a, e) / l2, 0.0, 1.0) : 0.0;
  return length(p - (a + e * t));
}

void main() {
  // łączenie wykopów w jeden rów: ukryj ściany i płytsze dno wewnątrz sąsiednich kapsuł
  if (vPart != 2) {
    for (int i = 0; i < uHoleCount; i++) {
      if (i == vHole) continue;
      float d = segDist(vWorld.xz, uHoleA[i].xy, uHoleA[i].zw);
      if (d < uHoleB[i].x - 0.01) {
        float otherFloor = uHoleB[i].z - uHoleB[i].y;
        if (vPart == 0 && vWorld.y > otherFloor - 0.01) discard;
        if (vPart == 1 && vWorld.y > otherFloor + 0.001) discard;
      }
    }
  }
  vec3 n = normalize(vNormal);
  vec2 uv = abs(n.y) > 0.5 ? vWorld.xz / 2.0 : vec2(vWorld.x + vWorld.z, vWorld.y) / 2.0;
  vec3 alb = texture(uLayerAlbedo, vec3(uv, 1.0)).rgb;
  vec2 nrg = texture(uLayerNormal, vec3(uv * 1.7, 1.0)).rg * 2.0 - 1.0;
  vec3 up = abs(n.y) < 0.9 ? vec3(0, 1, 0) : vec3(0, 0, 1);
  vec3 T = normalize(cross(up, n));
  vec3 Bv = cross(n, T);
  n = normalize(n + (T * nrg.x + Bv * nrg.y) * 0.6);
  alb *= mix(1.0, 0.5, vDepth01);
  if (vPart == 2) alb *= 0.85;   // świeżo wykopana, wilgotna ziemia
  Surface s;
  s.albedo = alb;
  s.normal = n;
  s.rough = mix(0.95, 0.75, vDepth01);
  s.metal = 0.0;
  s.ao = mix(1.0, 0.4, vDepth01);
  s.translucency = 0.0;
  float sh = shadowFactor(vWorld, n);
  vec3 c = shade(s, vWorld, sh);
  c = applyFog(c, vWorld);
  outColor = vec4(c, 1.0);
}
