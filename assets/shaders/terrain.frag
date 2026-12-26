#include "lighting.glsl"

in vec3 vWorld;
#ifdef DEFORM
in vec3 vNormal;
in float vDepth;
#else
uniform vec4 uDeform[64];   // kafle odkształconej gleby (x0, z0, x1, z1) – tu rysuje je osobna siatka
uniform int uDeformCount;
#endif
#ifndef SHADOW
layout(location = 0) out vec4 outColor;
#endif

layout(binding = 1) uniform sampler2D uNormalMap;   // normalne terenu (RGBA8)
layout(binding = 2) uniform sampler2D uMacro;       // kolor makro (sRGB)
layout(binding = 3) uniform sampler2D uSplat0;      // gleba, ściółka, skała, błoto
layout(binding = 4) uniform sampler2D uSplat1;      // łąka/zboże, żwir
layout(binding = 5) uniform sampler2DArray uLayerAlbedo;
layout(binding = 6) uniform sampler2DArray uLayerNormal;
layout(binding = 7) uniform sampler2DArray uLayerARM;

uniform float uSize;
uniform float uRes;
uniform float uTile[8];        // rozmiar kafla tekstury w metrach
uniform vec4 uLayerAvg[8];     // średni kolor warstwy (liniowy)
uniform vec4 uCursor;          // xz, promień, widoczność
uniform float uGrid;
uniform vec4 uHoleA[48];       // wykopy: odcinek osi (ax, az, bx, bz)
uniform vec4 uHoleB[48];       // promień, głębokość, wys. terenu w środku
uniform int uHoleCount;

float segDist(vec2 p, vec2 a, vec2 b) {
  vec2 e = b - a;
  float l2 = dot(e, e);
  float t = l2 > 1e-8 ? clamp(dot(p - a, e) / l2, 0.0, 1.0) : 0.0;
  return length(p - (a + e * t));
}

const int NL = 7;  // 0 trawa, 1 gleba, 2 ściółka, 3 skała, 4 błoto, 5 łąka/zboże, 6 żwir

void main() {
  for (int i = 0; i < uHoleCount; i++)
    if (segDist(vWorld.xz, uHoleA[i].xy, uHoleA[i].zw) < uHoleB[i].x) discard;
#ifndef DEFORM
  for (int i = 0; i < uDeformCount; i++) {
    vec4 r = uDeform[i];
    if (vWorld.x > r.x && vWorld.x < r.z && vWorld.z > r.y && vWorld.z < r.w) discard;
  }
#endif
#ifdef SHADOW
  return;
#else
  vec2 uv = (vWorld.xz + uSize * 0.5) / uSize;
  vec2 uvn = uv * (uRes - 1.0) / uRes + 0.5 / uRes;
#ifdef DEFORM
  vec3 N = normalize(vNormal);
#else
  vec3 N = normalize(texture(uNormalMap, uvn).xyz * 2.0 - 1.0);
#endif
  vec4 s0 = texture(uSplat0, uv);
  vec4 s1 = texture(uSplat1, uv);
  float w[NL];
  w[1] = s0.r; w[2] = s0.g; w[3] = s0.b; w[4] = s0.a; w[5] = s1.r; w[6] = s1.g;
  // skała zawsze na bardzo stromych zboczach
  float steep = smoothstep(0.80, 0.62, N.y);
  w[3] = max(w[3], steep);
  float sum = w[1] + w[2] + w[3] + w[4] + w[5] + w[6];
  w[0] = max(1.0 - sum, 0.0);
  float total = sum + w[0];
  for (int i = 0; i < NL; i++) w[i] /= total;

  float dist = length(vWorld - uCamPos.xyz);
  float detail = 1.0 - smoothstep(250.0, 1400.0, dist);
  // zmienność przeciwdziałająca powtarzalności kafli
  float var = vnoise(vWorld.xz * 0.013) * 0.6 + vnoise(vWorld.xz * 0.061) * 0.4;

  vec3 alb = vec3(0.0), tn = vec3(0.0), avg = vec3(0.0);
  float rough = 0.0, ao = 0.0;
  float wsum = 0.0;
  // ostrzejsze przejścia między warstwami dzięki „wysokości” z AO tekstury
  for (int i = 0; i < NL; i++) {
    if (w[i] < 0.015) continue;
    vec2 tuv = vWorld.xz / uTile[i];
    vec3 a1 = texture(uLayerAlbedo, vec3(tuv, i)).rgb;
    vec3 a = a1;
    if (uSkyParams.w < 1.5 && dist < 260.0) {   // druga skala tekstury: z daleka i tak decyduje kolor makro
      vec3 a2 = texture(uLayerAlbedo, vec3(tuv * 0.31 + vec2(0.37, 0.71), i)).rgb;
      a = mix(a1, a2, smoothstep(0.35, 0.75, var) * 0.6 * (1.0 - smoothstep(180.0, 260.0, dist)));
    }
    if (dist > 900.0) {   // daleko: sam kolor warstwy – normalne i połysk giną w mipmapach
      alb += a * w[i];
      avg += uLayerAvg[i].rgb * w[i];
      tn += vec3(0.0, 0.0, 1.0) * w[i];
      rough += 0.85 * w[i];
      ao += 0.9 * w[i];
      wsum += w[i];
      continue;
    }
    vec3 arm = texture(uLayerARM, vec3(tuv, i)).rgb;
    float hb = w[i] * (0.6 + arm.r * 0.8);
    alb += a * hb;
    avg += uLayerAvg[i].rgb * hb;
    vec2 nrg = texture(uLayerNormal, vec3(tuv, i)).rg * 2.0 - 1.0;
    tn += vec3(nrg, sqrt(max(1.0 - dot(nrg, nrg), 0.0))) * hb;
    rough += arm.g * hb;
    ao += arm.r * hb;
    wsum += hb;
  }
  alb /= wsum; avg /= wsum; tn /= wsum; rough /= wsum; ao /= wsum;

  // kolor makro z mapy (pola, uprawy, różnice łąk) – zachowuje szczegóły tekstury
  vec3 macro = texture(uMacro, uv).rgb;
  vec3 ratio = clamp(macro / max(avg, vec3(0.02)), vec3(0.35), vec3(2.6));
  float macroAmt = mix(0.75, 1.0, 1.0 - detail);
  alb = alb * mix(vec3(1.0), ratio, macroAmt);
  alb *= 0.92 + 0.16 * var;

  // normalne: przestrzeń styczna terenu (u = +x, v = +z, zielony = -z)
  vec3 T = normalize(vec3(1, 0, 0) - N * N.x);
  vec3 B = cross(N, T);
  tn.xy *= detail * 1.2;
  vec3 n = normalize(T * tn.x + B * tn.y + N * max(tn.z, 0.2));

  // wilgoć przy wodzie
  float wet = w[4];
  alb *= 1.0 - wet * 0.35;
  rough = mix(rough, 0.25, wet * 0.7);

  Surface s;
  s.albedo = alb;
  s.normal = n;
  s.rough = clamp(rough, 0.05, 1.0);
  s.metal = 0.0;
  s.ao = mix(1.0, ao, 0.7);
  s.translucency = 0.0;
#ifdef DEFORM
  // wyżłobiona ziemia: ciemniejsza, mokra; w głębszych koleinach stoi woda
  float dug = smoothstep(0.008, 0.05, vDepth);
  s.albedo = mix(s.albedo, vec3(0.085, 0.062, 0.042), dug * 0.85);
  s.rough = mix(s.rough, 0.45, dug);
#endif
  applyEnv(s, vWorld, N);
#ifdef DEFORM
  if (vDepth > 0.035 && (uEnv.y > 0.3 || uEnv2.w > 0.05)) {
    float wm = smoothstep(0.035, 0.07, vDepth) * smoothstep(0.3, 0.6, max(uEnv.y, uEnv2.w * 2.0));
    s.albedo = mix(s.albedo, vec3(0.035, 0.03, 0.022), wm);
    s.rough = mix(s.rough, 0.06, wm);
    s.normal = normalize(mix(s.normal, vec3(0.0, 1.0, 0.0), wm));
  }
#endif
  // kałuże: po deszczu w płaskich zagłębieniach zbiera się woda (gładka, odbija niebo)
  if (uEnv.y > 0.45 && uEnv.x < 0.5) {
    float pn = vnoise(vWorld.xz * 0.11) * 0.65 + vnoise(vWorld.xz * 0.47) * 0.35;
    float flatN = smoothstep(0.965, 0.995, N.y);
    float pm = smoothstep(0.7, 0.73, pn + (uEnv.y - 0.45) * 0.15) * flatN * (1.0 - interiorFactor(vWorld));
    s.albedo = mix(s.albedo, vec3(0.03, 0.028, 0.022), pm);   // mętna woda
    s.rough = mix(s.rough, 0.08, pm);
    s.normal = normalize(mix(s.normal, vec3(0.0, 1.0, 0.0), pm));
    if (uEnv2.w > 0.05) {   // krople na kałużach
      vec2 cell = floor(vWorld.xz * 3.0);
      float ph = fract(uCamPos.w * 1.3 + hash12(cell));
      vec2 c0 = (cell + 0.5) / 3.0;
      float ring = smoothstep(0.03, 0.0, abs(length(vWorld.xz - c0) - ph * 0.16)) * (1.0 - ph);
      s.normal = normalize(s.normal + vec3(ring * 0.4, 0.0, ring * 0.3) * pm * uEnv2.w);
    }
  }
  float sh = shadowFactor(vWorld, N);
  vec3 c = shade(s, vWorld, sh);

  if (uGrid > 0.0) {
    vec2 gp = abs(fract(vWorld.xz / 64.0) - 0.5);
    float fw = fwidth(vWorld.x) / 64.0 * 1.5;
    float line = smoothstep(0.5 - fw, 0.5, max(gp.x, gp.y));
    c = mix(c, c * 1.3 + 0.012, line * 0.5 * uGrid * (1.0 - smoothstep(800.0, 2500.0, dist)));
  }
  if (uCursor.w > 0.0) {
    float d = length(vWorld.xz - uCursor.xy);
    float ring = smoothstep(uCursor.z * 0.12, 0.0, abs(d - uCursor.z));
    vec3 cc = vec3(1.6, 1.15, 0.35);
    c = mix(c, cc, ring * 0.9 * uCursor.w);
    c = mix(c, cc * 0.6, 0.10 * step(d, uCursor.z) * uCursor.w);
  }
  c = applyFog(c, vWorld);
#ifdef DEBUG_SHADOW
  c = vec3(sh);
#endif
  outColor = vec4(c, 1.0);
#endif
}
