// Opady: krople deszczu / płatki śniegu generowane w okresowym pudełku wokół kamery (bez buforów).
#include "frame.glsl"
uniform float uBox;      // połowa szerokości pudełka
uniform float uHeight;   // wysokość pudełka
uniform int uSnow;
uniform float uSpeed;
uniform float uLen;
out vec2 vQ;
out vec3 vWorld;
out float vFade;

void main() {
  const vec2 C[6] = vec2[](vec2(-1, 0), vec2(1, 0), vec2(1, 1), vec2(-1, 0), vec2(1, 1), vec2(-1, 1));
  vec2 c = C[gl_VertexID];
  float fid = float(gl_InstanceID);
  float h1 = hash12(vec2(fid, 1.7)), h2 = hash12(vec2(fid * 1.3, 9.1)), h3 = hash12(vec2(fid * 0.7, 4.3));
  vec3 cam = uCamPos.xyz;
  float t = uCamPos.w;
  vec3 size = vec3(2.0 * uBox, uHeight, 2.0 * uBox);
  vec3 p = vec3(h1, h2, h3) * size;
  p.y -= t * uSpeed * (0.8 + 0.4 * h1);
  vec2 drift = uWind.xy * uWind.z * (uSnow == 1 ? 0.7 : 1.6);
  p.xz += drift * t;
  if (uSnow == 1) p.xz += vec2(sin(t * 1.3 + h1 * 20.0), cos(t * 1.1 + h2 * 20.0)) * 0.35;
  vec3 base = cam - vec3(uBox, uHeight * 0.5, uBox);
  p = base + mod(p - base, size);
  vec3 toCam = normalize(cam - p);
  vec3 fall = normalize(vec3(drift.x * 0.12, -uSpeed, drift.y * 0.12));
  vec3 axis = uSnow == 1 ? vec3(0, 1, 0) : -fall;
  vec3 side = normalize(cross(axis, toCam) + vec3(1e-5, 0, 0));
  vec3 up = uSnow == 1 ? normalize(cross(toCam, side)) : axis;
  float w = uSnow == 1 ? 0.011 : 0.0028;
  float len = uSnow == 1 ? w * 2.0 : uLen;
  vec3 wp = p + side * c.x * w + up * (c.y - 0.5) * len;
  vFade = 1.0 - smoothstep(uBox * 0.55, uBox, length(p.xz - cam.xz));
  vQ = c;
  vWorld = wp;
  gl_Position = uViewProj * vec4(wp, 1.0);
}
