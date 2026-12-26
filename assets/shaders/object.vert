// Obiekty (budynki, drzewa, drogi, woda) – pobieranie wierzchołków z SSBO (vertex pulling).
#include "frame.glsl"

layout(std430, binding = 0) readonly buffer MeshData { float meshData[]; };
layout(std430, binding = 1) readonly buffer Instances { vec4 inst[]; };    // 2 x vec4 na instancję
layout(std430, binding = 2) readonly buffer Visible { uint visible[]; };

uniform uint uPosOff;
uniform uint uNrmOff;
uniform uint uUvOff;
uniform int uHasUV;
uniform int uInstanced;   // 0 statyczny, 1 instancje, 2 macierz uModel
uniform mat4 uModel;
uniform float uWindAmt;     // 0 = budynki, 1 = drzewa
uniform float uCrownY;      // wysokość środka korony (lokalnie)
uniform float uDepthPull;   // drogi: przysunięcie wzdłuż promienia do kamery (tylko głębia, obraz bez zmian)
#if defined(SHADOW) || defined(BAKE)
uniform mat4 uLightViewProj;
#endif

out vec3 vWorld;
out vec3 vNormal;
out vec3 vObjPos;
out vec3 vObjNormal;
out vec2 vUV;
out float vTint;
out vec3 vCrownDir;

void main() {
  uint v = uint(gl_VertexID);
  vec3 p = vec3(meshData[uPosOff + v * 3u], meshData[uPosOff + v * 3u + 1u], meshData[uPosOff + v * 3u + 2u]);
  vec3 n = vec3(meshData[uNrmOff + v * 3u], meshData[uNrmOff + v * 3u + 1u], meshData[uNrmOff + v * 3u + 2u]);
  vec2 uv = uHasUV != 0 ? vec2(meshData[uUvOff + v * 2u], meshData[uUvOff + v * 2u + 1u]) : vec2(0.0);
  vObjPos = p;
  vObjNormal = n;
  vCrownDir = normalize(p - vec3(0.0, uCrownY, 0.0) + vec3(0.0, 0.001, 0.0));
  vTint = 0.5;
  vec3 wp = p;
  if (uInstanced == 2) {
    wp = (uModel * vec4(p, 1.0)).xyz;
    n = mat3(uModel) * n;
    vCrownDir = n;
  } else if (uInstanced != 0) {
    uint id = visible[gl_BaseInstance + gl_InstanceID];
    vec4 a = inst[id * 2u];
    vec4 b = inst[id * 2u + 1u];
    float c = cos(a.w), s = sin(a.w);
    float sc = b.x;
    vTint = b.y;
    if (uWindAmt > 0.0) {
      float t = uWind.w;
      float k = max(p.y - 1.5, 0.0) / 14.0;
      float ph = t * 1.1 + a.x * 0.043 + a.z * 0.057;
      vec2 sway = uWind.xy * (sin(ph) * 0.6 + sin(ph * 2.3) * 0.25) * uWind.z;
      p.xz += sway * k * k * 0.45 * uWindAmt;
      // drżenie liści
      float fl = sin(t * 7.0 + dot(p, vec3(3.1, 2.3, 1.7))) * 0.035 * uWindAmt * uWind.z * step(0.5, float(uHasUV));
      p += n * fl * k;
    }
    // pochylenie wokół lokalnej osi X (brama, łopata), potem obrót wokół Y
    if (b.z != 0.0) {
      float cp = cos(b.z), sp = sin(b.z);
      p = vec3(p.x, p.y * cp - p.z * sp, p.y * sp + p.z * cp);
      n = vec3(n.x, n.y * cp - n.z * sp, n.y * sp + n.z * cp);
    }
    wp = vec3(p.x * c + p.z * s, p.y, -p.x * s + p.z * c) * sc + a.xyz;
    n = vec3(n.x * c + n.z * s, n.y, -n.x * s + n.z * c);
    vCrownDir = vec3(vCrownDir.x * c + vCrownDir.z * s, vCrownDir.y, -vCrownDir.x * s + vCrownDir.z * c);
  }
  vWorld = wp;
  vNormal = n;
  vUV = vec2(uv.x, 1.0 - uv.y);
#if defined(SHADOW) || defined(BAKE)
  gl_Position = uLightViewProj * vec4(wp, 1.0);
#else
  vec3 dp = wp;
  if (uDepthPull > 0.0) {
    // dalekie płaty terenu mają rzadszą siatkę i potrafią przebić asfalt – przesunięcie po promieniu
    // widzenia nie zmienia położenia na ekranie, a tylko wygrywa test głębokości z terenem
    vec3 toCam = uCamPos.xyz - wp;
    float d = length(toCam);
    dp += toCam / max(d, 1e-3) * min(max(d - 60.0, 0.0) * uDepthPull, 8.0);
  }
  gl_Position = uViewProj * vec4(dp, 1.0);
#endif
}
