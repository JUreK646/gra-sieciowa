#include "lighting.glsl"

in vec3 vWorld;
in vec3 vNormal;
in vec3 vObjPos;
in vec3 vObjNormal;
in vec2 vUV;
in float vTint;
in vec3 vCrownDir;

layout(binding = 0) uniform sampler2DArray uObjAlbedo;
layout(binding = 1) uniform sampler2DArray uObjNormal;
layout(binding = 2) uniform sampler2DArray uObjARM;
layout(binding = 3) uniform sampler2D uFoliage;      // RGBA (alfa = maska)
layout(binding = 4) uniform sampler2D uFoliageNrm;
layout(binding = 7) uniform sampler2D uGrafika;     // siedziba: ekrany, plakaty, tablice
layout(binding = 6) uniform sampler2D uFaceplate;   // panele czołowe urządzeń (nadruki)

uniform int uKind;        // 0 tekstura (triplanar), 1 liście, 2 szyby, 3 droga, 4 kolor, 5 kora (UV)
uniform int uLayer;       // warstwa tablicy tekstur (-1 brak)
uniform vec3 uColor;
uniform int uTint;
uniform float uTileM;
uniform float uRough;
uniform float uMetalMul;
uniform float uMetalConst;   // metal bez tekstury
uniform int uBake;           // 1 = uv to światło wypalone w wierzchołkach (siedziba)
uniform float uFade;      // dither przy zmianie LOD (0 = brak)
uniform float uBroad;     // 1 = liście drzew liściastych (jesień, zima)

#if defined(BAKE)
layout(location = 0) out vec4 outAlbedo;
layout(location = 1) out vec4 outNormal;
#elif !defined(SHADOW)
layout(location = 0) out vec4 outColor;
#endif

vec3 tintColor(vec3 c) {
  if (uTint == 0) return c;
  if (uKind == 1) return c * mix(vec3(0.82, 0.92, 0.80), vec3(1.12, 1.05, 0.85), vTint);
  vec3 t = vTint < 0.25 ? vec3(1.0, 0.94, 0.84) : vTint < 0.5 ? vec3(0.96, 0.97, 1.0) : vTint < 0.75 ? vec3(1.0, 0.90, 0.80) : vec3(0.93, 0.95, 0.90);
  return c * t;
}

void ditherFade() {
  if (uFade == 0.0) return;
  float h = hash12(gl_FragCoord.xy);
  if (uFade > 0.0 ? h > uFade : h < 1.0 + uFade) discard;
}

void main() {
  ditherFade();
#ifndef BAKE
  // szyby samochodowe: przezroczystość „siatkowa” (ok. 30% pikseli zostaje – lekko przyciemnione szkło)
  if (uKind == 8) {
#ifdef SHADOW
    discard;
#endif
  }
#endif
  // --- liście: test alfa (także w cieniach)
  float coverage = 1.0;
  if (uKind == 1) {
    vec4 f = texture(uFoliage, vUV);
#if defined(SHADOW) || defined(BAKE)
    if (f.a < 0.45) discard;
#else
    // alpha-to-coverage: ostra, ale wygładzona krawędź liścia
    coverage = clamp((f.a - 0.45) / max(fwidth(f.a), 1e-4) + 0.5, 0.0, 1.0);
    if (coverage <= 0.0) discard;
#endif
#ifndef BAKE
    // późna jesień i zima: liście opadają (drzewa liściaste)
    if (uBroad > 0.5 && uEnv2.x > 0.0) {
      float k = vnoise(vObjPos.xz * 1.7 + vObjPos.y * 0.9) * 0.7 + hash12(floor(vUV * 9.0)) * 0.3;
      if (k < uEnv2.x * 1.05) discard;
    }
#endif
  }
#ifdef SHADOW
  return;
#else
  vec3 N = normalize(vNormal);
  if (!gl_FrontFacing) N = -N;
  Surface s;
  s.metal = 0.0;
  s.ao = 1.0;
  s.translucency = 0.0;
  s.rough = uRough;
  s.albedo = uColor;

  if (uKind == 1) {
    vec4 f = texture(uFoliage, vUV);
    s.albedo = tintColor(f.rgb * uColor * 2.2);
    if (uBroad > 0.5) s.albedo = mix(s.albedo, s.albedo.ggg * vec3(2.0, 1.05, 0.3) * (0.8 + 0.4 * hash12(floor(vUV * 6.0))), uEnv.z);
    // normalne kuliste z korony – miękkie, „objętościowe” cieniowanie
    vec3 cn = normalize(vCrownDir);
    vec2 nrg = texture(uFoliageNrm, vUV).rg * 2.0 - 1.0;
    N = normalize(mix(N, cn, 0.65) + vec3(nrg.x, 0.0, nrg.y) * 0.25);
    s.rough = 0.7;
    s.translucency = 0.6;
    s.ao = mix(0.55, 1.0, clamp(vObjPos.y / (uTileM > 0.0 ? uTileM : 15.0), 0.0, 1.0));
  } else if (uKind == 0 || uKind == 5) {
    vec2 tuv;
    vec3 an = abs(vObjNormal);
    if (uKind == 5) tuv = vUV;
    else if (an.y > an.x && an.y > an.z) tuv = vObjPos.xz / uTileM;
    else if (an.x > an.z) tuv = vec2(vObjPos.z, -vObjPos.y) / uTileM;
    else tuv = vec2(vObjPos.x, -vObjPos.y) / uTileM;
    vec3 a = texture(uObjAlbedo, vec3(tuv, uLayer)).rgb;
    vec3 arm = texture(uObjARM, vec3(tuv, uLayer)).rgb;
    vec2 nrg = texture(uObjNormal, vec3(tuv, uLayer)).rg * 2.0 - 1.0;
    s.albedo = tintColor(a * uColor);
    s.rough = arm.g;
    s.metal = arm.b * uMetalMul;
    s.ao = arm.r;
    // przybliżona baza styczna z normalnej
    vec3 up = abs(N.y) < 0.9 ? vec3(0, 1, 0) : vec3(0, 0, 1);
    vec3 T = normalize(cross(up, N));
    vec3 B = cross(N, T);
    N = normalize(T * nrg.x * 0.8 + B * nrg.y * 0.8 + N);
    // zabrudzenia przy ziemi
    float grime = 1.0 - smoothstep(0.0, 1.2, vObjPos.y) * 0.25 - 0.0;
    if (uBake == 0) s.albedo *= mix(0.75, 1.0, smoothstep(-0.3, 1.0, vObjPos.y)) * (grime * 0.25 + 0.75);
  } else if (uKind == 4) {
    s.metal = uMetalConst;
  } else if (uKind == 9) {
    s.albedo = texture(uGrafika, vUV).rgb;
  } else if (uKind == 7) {
    // panel czołowy: nadruki z tekstury, lekko metaliczny połysk szczotkowanej blachy
    s.albedo = texture(uFaceplate, vUV).rgb;
    s.rough = uRough;
    s.metal = 0.25;
    s.ao = 1.0;
  } else if (uKind == 8) {
    s.albedo = vec3(0.03, 0.04, 0.045);
    s.rough = 0.04;
    s.metal = 0.0;
  } else if (uKind == 2) {
    // szyby: odbicia nieba + losowo oświetlone/ciemne wnętrza
    vec2 cellId = floor(vObjPos.xz * 0.7 + vObjPos.y * 0.37);
    float r = hash12(cellId + vTint * 13.0);
    s.albedo = mix(vec3(0.02, 0.025, 0.03), vec3(0.09, 0.08, 0.06), r);
    s.rough = 0.05;
    s.metal = 0.0;
    s.ao = 1.0;
  } else if (uKind == 3) {
    vec2 tuv = vWorld.xz / 6.0;
    vec3 a = texture(uObjAlbedo, vec3(tuv, uLayer)).rgb;
    vec3 arm = texture(uObjARM, vec3(tuv, uLayer)).rgb;
    s.albedo = a * uColor;
    s.rough = arm.g;
    s.ao = arm.r;
    float edge = smoothstep(0.04, 0.0, min(vUV.x, 1.0 - vUV.x));
    s.albedo = mix(s.albedo, s.albedo * 0.7, edge);
    if (uTint != 0) {
      float lane = smoothstep(0.016, 0.009, abs(vUV.x - 0.5)) * step(0.5, fract((1.0 - vUV.y) * 1.0));
      float side = smoothstep(0.013, 0.007, abs(min(vUV.x, 1.0 - vUV.x) - 0.06));
      float m = max(lane, side) * (0.75 + 0.25 * vnoise(vWorld.xz * 3.0));
      s.albedo = mix(s.albedo, vec3(0.75), m);
      s.rough = mix(s.rough, 0.55, m);
    }
  }

  s.normal = N;
#ifndef BAKE
  if (uBake != 0) {
    float ny = normalize(vNormal).y * (gl_FrontFacing ? 1.0 : -1.0);
    gBake = 1.0;
    gBakeLamp = max(vUV.x, 0.0);
    gBakeSky = clamp((1.0 - vUV.y) / (0.56 + 0.44 * ny + 0.02), 0.0, 1.15);   // względem otwartego terenu
    s.ao = mix(s.ao, 1.0, 0.4);
  }
  if (uKind != 6 && uKind != 7) applyEnv(s, vWorld, normalize(vNormal) * (gl_FrontFacing ? 1.0 : -1.0));
#endif
#ifdef BAKE
  outAlbedo = vec4(s.albedo, 1.0);
  outNormal = vec4(N * 0.5 + 0.5, s.ao);
  return;
#else
  vec3 gn = normalize(vNormal) * (gl_FrontFacing ? 1.0 : -1.0);
  // siedziba: ściany odwrócone od słońca i głębia pokoju bez widoku nieba są w cieniu bez sprawdzania mapy cieni
  float sh = uBake != 0 && (dot(gn, uSunDir.xyz) <= 0.0 || gBakeSky < 0.015) ? 0.0 : shadowFactor(vWorld, gn);
  vec3 c = shade(s, vWorld, sh);
#ifdef DEBUG_ALBEDO
  c = s.albedo;
#endif
#ifdef DEBUG_SHADOW
  c = vec3(sh);
#endif
#ifdef DEBUG_NORMAL
  c = s.normal * 0.5 + 0.5;
#endif
  if (uKind == 2) {
    // ciepłe światło w części okien
    vec2 cellId = floor(vObjPos.xz * 0.7 + vObjPos.y * 0.37);
    float lit = step(0.82, hash12(cellId * 1.7 + vTint * 7.0));
    c += vec3(1.0, 0.75, 0.45) * lit * 0.35;
  }
  if (uKind == 9 && uTileM > 0.0) c = s.albedo * uTileM;   // włączony ekran
  if (uKind == 6) {
    // emisja (ekran, diody, świetlówka); diody lekko migają
    float blink = uRough > 0.9 ? 1.0 : mix(0.55, 1.0, step(0.35, fract(uWind.w * (0.7 + vTint) + hash12(floor(vObjPos.xy * 40.0)))));
    c = uColor * blink;
  }
  c = applyFog(c, vWorld);
  // szyba samochodowa: lekko przyciemniona, odbicia nieba silniejsze pod ostrym kątem
  if (uKind == 8) {
    float fres = pow(1.0 - abs(dot(normalize(uCamPos.xyz - vWorld), N)), 3.0);
    coverage = mix(0.22, 0.75, fres);
  }
  outColor = vec4(c, coverage);
#endif
#endif
}
