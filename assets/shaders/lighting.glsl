// Oświetlenie PBR (GGX), kaskadowe cienie, światło nieba (SH + HDRI), mgła atmosferyczna.

#include "frame.glsl"

layout(binding = 10) uniform sampler2DArrayShadow uShadowMap;
layout(binding = 11) uniform sampler2D uSkyTex;   // HDRI equirect z mipmapami

vec3 shIrradiance(vec3 n) {
  // współczynniki dla rekonstrukcji irradiancji (Ramamoorthi & Hanrahan)
  const float c1 = 0.429043, c2 = 0.511664, c3 = 0.743125, c4 = 0.886227, c5 = 0.247708;
  vec3 L00 = uSH[0].rgb, L1m1 = uSH[1].rgb, L10 = uSH[2].rgb, L11 = uSH[3].rgb;
  vec3 L2m2 = uSH[4].rgb, L2m1 = uSH[5].rgb, L20 = uSH[6].rgb, L21 = uSH[7].rgb, L22 = uSH[8].rgb;
  float x = n.x, y = n.y, z = n.z;
  vec3 e = c1 * L22 * (x * x - y * y) + c3 * L20 * z * z + c4 * L00 - c5 * L20 + 2.0 * c1 * (L2m2 * x * y + L21 * x * z + L2m1 * y * z) +
           2.0 * c2 * (L11 * x + L1m1 * y + L10 * z);
  return max(e, vec3(0.0)) / PI;
}

vec3 skyRadiance(vec3 d, float lod) {
  vec3 c = textureLod(uSkyTex, dirToEquirect(d), lod).rgb * uSkyParams.z;
  // zachmurzenie: niebo szarzeje i wyrównuje się
  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = mix(c, vec3(0.62 + 0.25 * clamp(d.y, 0.0, 1.0)) * vec3(0.93, 0.96, 1.0) * 1.6, uEnv2.y * 0.85);
  return c * uSkyTint.rgb;
}

// --- cienie
const vec2 POISSON[12] = vec2[](
  vec2(-0.326, -0.406), vec2(-0.840, -0.074), vec2(-0.696, 0.457), vec2(-0.203, 0.621),
  vec2(0.962, -0.195), vec2(0.473, -0.480), vec2(0.519, 0.767), vec2(0.185, -0.893),
  vec2(0.507, 0.064), vec2(0.896, 0.412), vec2(-0.322, -0.933), vec2(-0.792, -0.598));

float shadowCascade(int c, vec3 wp, float rot) {
  vec4 sp = uShadowMat[c] * vec4(wp, 1.0);
  vec3 p = sp.xyz / sp.w;
  p.xy = p.xy * 0.5 + 0.5;
  if (any(lessThan(p.xy, vec2(0.0))) || any(greaterThan(p.xy, vec2(1.0)))) return -1.0;
  float texel = 1.0 / float(textureSize(uShadowMap, 0).x);
  float radius = 1.6 - float(c) * 0.25;
  float s = 0.0;
  float cr = cos(rot), sr = sin(rot);
  if (uSkyParams.w > 1.5) {
    // tryb Fast: 4 próbki (sprzętowe PCF 2x2 każda)
    for (int i = 0; i < 4; i++) {
      vec2 o = vec2((i & 1) == 0 ? -0.5 : 0.5, (i & 2) == 0 ? -0.5 : 0.5) * texel * radius;
      s += texture(uShadowMap, vec4(p.xy + o, float(c), p.z));
    }
    return s / 4.0;
  }
  for (int i = 0; i < 12; i++) {
    vec2 o = POISSON[i];
    o = vec2(o.x * cr - o.y * sr, o.x * sr + o.y * cr) * texel * radius;
    s += texture(uShadowMap, vec4(p.xy + o, float(c), p.z));
  }
  return s / 12.0;
}

float shadowFactor(vec3 wp, vec3 n) {
  if (uSkyParams.w < 0.5) return 1.0;
  float dist = length(wp - uCamPos.xyz);
  float ndl = clamp(dot(n, uSunDir.xyz), 0.0, 1.0);
  float rot = 0.0;   // stały wzór – bez szumu „sól i pieprz”
  for (int c = 0; c < 4; c++) {
    if (dist < uCascadeSplits[c]) {
      float bias = (0.06 + 0.25 * float(c) * float(c)) * (1.5 - ndl);
      float s = shadowCascade(c, wp + n * bias, rot);
      if (s < 0.0) continue;
      // przejście do kolejnej kaskady
      float fadeStart = uCascadeSplits[c] * 0.85;
      if (c < 3 && dist > fadeStart && uSkyParams.w < 1.5) {
        float s2 = shadowCascade(c + 1, wp + n * bias * 2.0, rot);
        if (s2 >= 0.0) s = mix(s, s2, (dist - fadeStart) / (uCascadeSplits[c] - fadeStart));
      }
      if (c == 3) s = mix(s, 1.0, smoothstep(uCascadeSplits[3] * 0.8, uCascadeSplits[3], dist));
      return s;
    }
  }
  return 1.0;
}

// --- PBR
float D_GGX(float NdH, float a) {
  float a2 = a * a;
  float d = NdH * NdH * (a2 - 1.0) + 1.0;
  return a2 / (PI * d * d);
}
float V_SmithGGX(float NdV, float NdL, float a) {
  float k = a * 0.5;
  return 0.25 / ((NdV * (1.0 - k) + k) * (NdL * (1.0 - k) + k));
}
vec3 F_Schlick(float VdH, vec3 f0) { return f0 + (1.0 - f0) * pow(1.0 - VdH, 5.0); }

struct Surface {
  vec3 albedo;
  vec3 normal;
  float rough;
  float metal;
  float ao;
  float translucency;  // liście / trawa
};

// światło wypalone w modelach siedziby (ustawia object.frag): lampy i część nieba widoczna z punktu
float gBake = 0.0, gBakeLamp = 0.0, gBakeSky = 1.0;

// 1 wewnątrz pomieszczenia (garaż, siedziba), 0 na zewnątrz – miękka krawędź
float interiorFactor(vec3 wp) {
  if (gBake > 0.5) return 1.0 - smoothstep(0.35, 0.85, gBakeSky);
  if (uInteriorB[0].z <= 0.0) return 0.0;
  vec2 d = wp.xz - uInteriorA.xy;
  if (dot(d, d) > 144.0) return 0.0;
  vec2 l = vec2(d.x * uInteriorA.z - d.y * uInteriorA.w, d.x * uInteriorA.w + d.y * uInteriorA.z);
  float e = 1e9;
  for (int i = 0; i < 3; i++) {
    if (uInteriorB[i].z <= 0.0) break;
    vec2 q = abs(l - uInteriorB[i].xy) - uInteriorB[i].zw;
    e = min(e, max(max(q.x, q.y), max(uInteriorY[i].x - wp.y, wp.y - uInteriorY[i].y)));
  }
  return 1.0 - smoothstep(-0.25, 0.05, e);
}

// śnieg na powierzchniach zwróconych w górę i mokre nawierzchnie po deszczu
void applyEnv(inout Surface s, vec3 wp, vec3 geomN) {
  float outside = 1.0 - interiorFactor(wp);
  if (uEnv.x > 0.001) {
    float up = smoothstep(0.45, 0.85, geomN.y);
    float n = vnoise(wp.xz * 0.9) * 0.6 + vnoise(wp.xz * 4.0) * 0.4;
    float sn = up * outside * smoothstep(0.0, 0.25, uEnv.x * 1.25 - n * 0.35);
    s.albedo = mix(s.albedo, vec3(0.86, 0.88, 0.92), sn);
    s.rough = mix(s.rough, 0.6, sn);
    s.metal *= 1.0 - sn;
    s.translucency *= 1.0 - sn;
  }
  float w = uEnv.y * outside;
  if (w > 0.001) {
    s.albedo *= mix(1.0, 0.62, w);
    s.rough = mix(s.rough, s.rough * 0.3, w * smoothstep(0.3, 0.9, geomN.y));
  }
}

vec3 shade(Surface s, vec3 wp, float shadow) {
  vec3 n = s.normal;
  vec3 v = normalize(uCamPos.xyz - wp);
  vec3 l = uSunDir.xyz;
  vec3 h = normalize(v + l);
  float NdL = max(dot(n, l), 0.0);
  float NdV = max(dot(n, v), 1e-3);
  float NdH = max(dot(n, h), 0.0);
  float VdH = max(dot(v, h), 0.0);
  float a = max(s.rough * s.rough, 0.002);
  vec3 f0 = mix(vec3(0.04), s.albedo, s.metal);
  vec3 F = F_Schlick(VdH, f0);
  vec3 spec = D_GGX(NdH, a) * V_SmithGGX(NdV, NdL, a) * F;
  vec3 diff = (1.0 - F) * (1.0 - s.metal) * s.albedo / PI;
  vec3 sun = uSunColor.rgb * uSunDir.w;
  float specMul = s.translucency > 0.0 ? 0.12 : 1.0;   // liście/trawa: matowe, bez lustrzanych odblasków
  vec3 direct = (diff + spec * specMul) * sun * NdL * shadow;
  // światło przechodzące przez liście
  if (s.translucency > 0.0) {
    float back = pow(clamp(dot(-v, l), 0.0, 1.0), 4.0) * 0.6 + 0.25;
    direct += s.albedo * sun * s.translucency * back * max(dot(-n, l), 0.0) * mix(0.35, 1.0, shadow) / PI;
  }
  // otoczenie: niebo (SH) + odbicia (HDRI)
  vec3 Fa = f0 + (max(vec3(1.0 - s.rough), f0) - f0) * pow(1.0 - NdV, 5.0);
  vec3 irr = shIrradiance(n) * uFogParams.w;
  // podłoże odbija trochę światła od dołu
  irr += vec3(0.20, 0.19, 0.14) * max(-n.y, 0.0) * 0.4 * uFogParams.w;
  float inside = interiorFactor(wp);
  float ambMul = gBake > 0.5 ? gBakeSky : mix(1.0, mix(0.10, 0.35, uMisc.x), inside);
  irr *= ambMul;
  vec3 ambDiff = irr * s.albedo * (1.0 - Fa) * (1.0 - s.metal);
  vec3 r = reflect(-v, n);
  r.y = max(r.y, 0.02);
  vec3 ambSpec = s.translucency > 0.3 ? vec3(0.0)   // liście i trawa są matowe – odbicia nieba i tak niewidoczne
                                      : skyRadiance(r, s.rough * 7.0) * Fa * uFogParams.w * ambMul;
  // lampa (świetlówka) – światło punktowe z zanikiem
  if (gBake > 0.5) {
    direct += s.albedo * (1.0 - s.metal * 0.7) * vec3(1.0, 0.96, 0.88) * gBakeLamp * uMisc.y;
    ambSpec += vec3(1.0, 0.96, 0.9) * Fa * gBakeLamp * uMisc.y * 0.6;   // blask jasnego wnętrza na gładkich meblach
  } else if (uLamp.w > 0.0) {
    vec3 Lv = uLamp.xyz - wp;
    float d2 = dot(Lv, Lv);
    if (d2 < 64.0) {
      vec3 ld = Lv * inversesqrt(d2);
      float att = uLamp.w / (d2 + 0.6) * (1.0 - smoothstep(25.0, 64.0, d2));
      float lnd = max(dot(n, ld), 0.0);
      vec3 lh = normalize(v + ld);
      float lspec = D_GGX(max(dot(n, lh), 0.0), a) * V_SmithGGX(NdV, lnd, a) * 0.04;
      direct += (s.albedo / PI * (1.0 - s.metal) + lspec) * vec3(1.0, 0.97, 0.9) * att * lnd * (0.3 + 0.7 * inside);
    }
  }
  // latarka gracza (stożek światła z kamery)
  if (uEnv2.z > 0.0) {
    vec3 fwd = -vec3(uView[0][2], uView[1][2], uView[2][2]);
    vec3 Lv = uCamPos.xyz - vec3(0.0, 0.15, 0.0) - wp;
    float d2 = dot(Lv, Lv);
    if (d2 < 900.0) {
      vec3 ld = Lv * inversesqrt(d2);
      float cone = smoothstep(0.90, 0.975, dot(-ld, fwd));
      float att = uEnv2.z * cone / (d2 + 0.3) * (1.0 - smoothstep(400.0, 900.0, d2));
      direct += s.albedo / PI * (1.0 - s.metal) * vec3(1.0, 0.95, 0.85) * att * max(dot(n, ld), 0.0);
    }
  }
  float specOcc = mix(0.3, 1.0, shadow);
#ifdef NO_AMBSPEC
  ambSpec = vec3(0.0);
#endif
#ifdef NO_DIRECT
  direct = vec3(0.0);
#endif
  return direct + (ambDiff + ambSpec * specOcc * specMul) * s.ao;
}

// --- mgła atmosferyczna (rozpraszanie zależne od wysokości + poświata słońca)
vec3 applyFog(vec3 col, vec3 wp) {
  vec3 cam = uCamPos.xyz;
  vec3 d = wp - cam;
  float dist = length(d);
  vec3 dir = d / max(dist, 1e-3);
  float fall = uFogParams.x;
  float h0 = cam.y - uFogParams.y;
  // całka gęstości wykładniczej po promieniu
  float k = fall * dir.y;
  float integral = abs(k) > 1e-4 ? exp(-fall * h0) * (1.0 - exp(-k * dist)) / k : exp(-fall * h0) * dist;
  float f = 1.0 - exp(-uFogColor.w * integral);
  f = min(f, uFogParams.z);
  float sunAmt = pow(max(dot(dir, uSunDir.xyz), 0.0), 6.0);
  vec3 fc = mix(uFogColor.rgb, uSunColor.rgb * uSunDir.w * 0.22, sunAmt * 0.6);
  return mix(col, fc, f);
}
