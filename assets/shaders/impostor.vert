// Impostory drzew: billboard zwrócony do kamery, tekstura z 8 widoków wypalonych przy starcie.
#include "frame.glsl"

layout(std430, binding = 1) readonly buffer Instances { vec4 inst[]; };
layout(std430, binding = 2) readonly buffer Visible { uint visible[]; };

uniform vec3 uBMin;      // granice modelu
uniform vec3 uBMax;
uniform float uRadius;   // poziomy promień
uniform int uViews;
#ifdef SHADOW
uniform mat4 uLightViewProj;
uniform vec3 uLightDir;
#endif

out vec2 vLocal;      // u (0..1), v (0..1)
out vec3 vWorld;
flat out float vView; // ciągły indeks widoku
flat out float vRot;
flat out float vTint;
flat out vec3 vRight;
flat out vec3 vToCam;
out float vHeight01;

void main() {
  uint id = visible[gl_BaseInstance + gl_InstanceID];
  vec4 a = inst[id * 2u];
  vec4 b = inst[id * 2u + 1u];
  float sc = b.x;
#ifdef SHADOW
  vec3 toCam = normalize(vec3(-uLightDir.x, 0.0, -uLightDir.z) + vec3(1e-4, 0, 0));
  toCam = -toCam;
#else
  vec3 toCam = uCamPos.xyz - a.xyz;
  toCam.y = 0.0;
  toCam = normalize(toCam + vec3(1e-4, 0, 0));
#endif
  vec3 right = vec3(toCam.z, 0.0, -toCam.x);
  int corner = gl_VertexID % 6;
  vec2 q = corner == 0 ? vec2(0, 0) : corner == 1 ? vec2(1, 0) : corner == 2 ? vec2(1, 1) : corner == 3 ? vec2(0, 0) : corner == 4 ? vec2(1, 1) : vec2(0, 1);
  float w = uRadius * sc;
  float y0 = uBMin.y * sc, y1 = uBMax.y * sc;
  vec3 wp = a.xyz + right * ((q.x * 2.0 - 1.0) * w) + vec3(0.0, mix(y0, y1, q.y), 0.0);
  // lekkie przesunięcie w stronę kamery, by nie wchodził w teren na zboczach
  wp += toCam * w * 0.15;
  float phi = atan(toCam.x, toCam.z) - a.w;
  float k = phi / (2.0 * PI) * float(uViews);
  vView = mod(k, float(uViews));
  vRot = a.w;
  vTint = b.y;
  vRight = right;
  vToCam = toCam;
  vLocal = q;
  vHeight01 = q.y;
  vWorld = wp;
#ifdef SHADOW
  gl_Position = uLightViewProj * vec4(wp, 1.0);
#else
  gl_Position = uViewProj * vec4(wp, 1.0);
#endif
}
