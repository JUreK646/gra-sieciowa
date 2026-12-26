// Trawa: pojedyncze źdźbła generowane w kaflach wokół kamery (bez buforów wierzchołków).
#include "frame.glsl"

layout(binding = 0) uniform sampler2D uHeight;   // R32F
layout(binding = 2) uniform sampler2D uMacro;
layout(binding = 3) uniform sampler2D uSplat0;
layout(binding = 4) uniform sampler2D uSplat1;

uniform vec2 uTileOrigin;
uniform float uTileSize;
uniform float uWidthMul;
uniform float uRadius;
uniform float uSize;
uniform float uCell;
uniform float uRes;
uniform vec4 uHoleA[32];
uniform vec4 uHoleB[32];
uniform vec4 uMounds[32];
uniform int uHoleCount;
layout(binding = 6) uniform sampler2D uDeformMask;   // koleiny: trawa przygnieciona

float segDist(vec2 p, vec2 a, vec2 b) {
  vec2 e = b - a;
  float l2 = dot(e, e);
  float t = l2 > 1e-8 ? clamp(dot(p - a, e) / l2, 0.0, 1.0) : 0.0;
  return length(p - (a + e * t));
}

out vec3 vWorld;
out vec3 vNormal;
out float vT;
out vec3 vColor;

float heightAt(vec2 xz) {
  vec2 f = clamp((xz + uSize * 0.5) / uCell, vec2(0.0), vec2(uRes - 1.001));
  ivec2 i = ivec2(floor(f));
  vec2 t = f - vec2(i);
  float a = texelFetch(uHeight, i, 0).r, b = texelFetch(uHeight, i + ivec2(1, 0), 0).r;
  float c = texelFetch(uHeight, i + ivec2(0, 1), 0).r, d = texelFetch(uHeight, i + ivec2(1, 1), 0).r;
  return mix(mix(a, b, t.x), mix(c, d, t.x), t.y);
}

void main() {
  float id = float(gl_InstanceID);
  vec2 seed = uTileOrigin * 0.0137 + vec2(id * 0.6180339, id * 0.4142135);
  float r0 = hash12(seed), r1 = hash12(seed + 17.3), r2 = hash12(seed + 41.7), r3 = hash12(seed + 73.1), r4 = hash12(seed + 91.9);
  vec2 p = uTileOrigin + vec2(r0, r1) * uTileSize;
  vec2 uv = (p + uSize * 0.5) / uSize;
  vec4 s0 = texture(uSplat0, uv);
  vec4 s1 = texture(uSplat1, uv);
  float grassW = max(1.0 - (s0.r + s0.g + s0.b + s0.a + s1.r + s1.g), 0.0);
  float crop = s1.r;
  float w = grassW + crop * 0.9 + s0.g * 0.3;
  float dist = length(p - uCamPos.xz);
  float fade = 1.0 - smoothstep(uRadius * 0.6, uRadius, dist);
  for (int i = 0; i < uHoleCount; i++)
    if (segDist(p, uHoleA[i].xy, uHoleA[i].zw) < uHoleB[i].x + 0.08 || distance(p, uMounds[i].xy) < uMounds[i].w * 1.1) w = 0.0;
  if (texture(uDeformMask, uv).r > 0.4) w = 0.0;
  if (uOffice.z > uOffice.x) {
    vec2 d = p - uInteriorA.xy, l = vec2(d.x * uInteriorA.z - d.y * uInteriorA.w, d.x * uInteriorA.w + d.y * uInteriorA.z);
    if (l.x > uOffice.x && l.x < uOffice.z && l.y > uOffice.y && l.y < uOffice.w) w = 0.0;
  }
  if (r2 > w || fade <= 0.0) {
    gl_Position = vec4(2.0, 2.0, 2.0, 1.0);  // poza ekranem
    return;
  }
  float H = mix(0.22, 0.6, r3) * (1.0 + crop * 0.7) * mix(0.35, 1.0, fade);
  float W = mix(0.03, 0.055, r4) * uWidthMul;
  int v = gl_VertexID;
  float seg = float(v / 2) / 3.0;
  float side = (v % 2 == 0) ? -1.0 : 1.0;
  if (v == 6) { seg = 1.0; side = 0.0; }
  float ang = r4 * 6.2831 + r0 * 3.0;
  vec2 dir = vec2(cos(ang), sin(ang));
  vec2 facing = vec2(-dir.y, dir.x);
  float t = uWind.w;
  float gust = vnoise(p * 0.07 + uWind.xy * t * 0.6) * 1.4;
  float wave = sin(t * 2.1 + dot(p, vec2(0.37, 0.23)) + r3 * 4.0) * 0.25;
  vec2 bend = facing * (0.12 + 0.3 * r1) * H + uWind.xy * (gust + wave) * 0.45 * H * uWind.z;
  vec3 base = vec3(p.x, heightAt(p) - 0.03, p.y);
  float taper = 1.0 - seg * seg * 0.85;
  vec3 pos = base + vec3(dir.x, 0.0, dir.y) * side * W * taper * 0.5 + vec3(0.0, seg * H, 0.0) +
             vec3(bend.x, -length(bend) * 0.35 * seg, bend.y) * seg * seg;
  vec3 n = normalize(vec3(facing.x, 0.0, facing.y) + vec3(0.0, 0.5, 0.0) + vec3(bend.x, 0.0, bend.y) * 0.5);
  vWorld = pos;
  vNormal = n;
  vT = seg;
  vec3 macro = texture(uMacro, uv).rgb;
  // kolor bazowy z mapy makro, drobna losowość źdźbeł
  vColor = macro * mix(0.75, 1.25, r0) * vec3(mix(0.9, 1.1, r3), 1.0, mix(0.85, 1.0, r1));
  gl_Position = uViewProj * vec4(pos, 1.0);
}
