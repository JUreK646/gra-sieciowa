// SSAO w połowie rozdzielczości (z bufora głębi reverse-Z)
#include "frame.glsl"
in vec2 vUV;
layout(binding = 0) uniform sampler2D uDepth;
uniform mat4 uInvProj;
uniform vec2 uTexel;   // 1/rozmiar bufora głębi
layout(location = 0) out float outAO;

vec3 viewPos(vec2 uv) {
  float d = texture(uDepth, uv).r;
  vec4 p = uInvProj * vec4(uv * 2.0 - 1.0, max(d, 1e-7), 1.0);
  return p.xyz / p.w;
}

void main() {
  float d = texture(uDepth, vUV).r;
  if (d <= 0.0) { outAO = 1.0; return; }
  vec3 P = viewPos(vUV);
  vec3 px = viewPos(vUV + vec2(uTexel.x, 0)), nx = viewPos(vUV - vec2(uTexel.x, 0));
  vec3 py = viewPos(vUV + vec2(0, uTexel.y)), ny = viewPos(vUV - vec2(0, uTexel.y));
  vec3 dx = abs(px.z - P.z) < abs(nx.z - P.z) ? px - P : P - nx;
  vec3 dy = abs(py.z - P.z) < abs(ny.z - P.z) ? py - P : P - ny;
  vec3 N = normalize(cross(dx, dy));
  float dist = -P.z;
  float radius = mix(0.9, 6.0, smoothstep(20.0, 600.0, dist));
  ivec2 ip = ivec2(gl_FragCoord.xy) & 3;
  const float bayer[16] = float[](0., 8., 2., 10., 12., 4., 14., 6., 3., 11., 1., 9., 15., 7., 13., 5.);
  float ang = (bayer[ip.y * 4 + ip.x] + 0.5) / 16.0 * 6.2831;
  vec3 rnd = vec3(cos(ang), sin(ang), 0.0);
  vec3 T = normalize(rnd - N * dot(rnd, N));
  vec3 B = cross(N, T);
  float occ = 0.0;
  const int S = 12;
  for (int i = 0; i < S; i++) {
    float fi = float(i) + 0.5;
    float r = sqrt(fi / float(S));
    float th = fi * 2.399963;
    vec3 h = vec3(cos(th) * r, sin(th) * r, sqrt(max(1.0 - r * r, 0.0)));
    float scale = mix(0.15, 1.0, fi / float(S));
    vec3 sp = P + (T * h.x + B * h.y + N * h.z) * radius * scale;
    vec4 c = uProj * vec4(sp, 1.0);
    vec2 suv = c.xy / c.w * 0.5 + 0.5;
    if (any(lessThan(suv, vec2(0.0))) || any(greaterThan(suv, vec2(1.0)))) continue;
    float sz = viewPos(suv).z;
    float range = smoothstep(0.0, 1.0, radius / max(abs(P.z - sz), 1e-3));
    occ += (sz >= sp.z + 0.03 * radius ? 1.0 : 0.0) * range;
  }
  float ao = 1.0 - occ / float(S);
  outAO = clamp(pow(ao, 1.6), 0.0, 1.0);
}
