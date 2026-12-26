#include "lighting.glsl"

in vec2 vLocal;
in vec3 vWorld;
flat in float vView;
flat in float vRot;
flat in float vTint;
flat in vec3 vRight;
flat in vec3 vToCam;
in float vHeight01;

layout(binding = 0) uniform sampler2D uImpAlbedo;
layout(binding = 1) uniform sampler2D uImpNormal;
uniform int uViews;
uniform float uFade;
uniform float uBroad;   // drzewo liściaste (jesień / zima)

#ifndef SHADOW
layout(location = 0) out vec4 outColor;
#endif

vec2 cellUV(float view, vec2 local) {
  return vec2((view + local.x) / float(uViews), local.y);
}

void main() {
  if (uFade != 0.0) {
    float h = hash12(gl_FragCoord.xy);
    if (uFade > 0.0 ? h > uFade : h < 1.0 + uFade) discard;
  }
  float v0 = floor(vView);
  float f = vView - v0;
  float v1 = mod(v0 + 1.0, float(uViews));
  vec4 a0 = texture(uImpAlbedo, cellUV(v0, vLocal));
  vec4 a1 = texture(uImpAlbedo, cellUV(v1, vLocal));
  vec4 alb = mix(a0, a1, f);
  if (uBroad > 0.5 && uEnv2.x > 0.0 && vHeight01 > 0.3) {
    float k = vnoise(vLocal * vec2(14.0, 20.0) + vTint * 13.0);
    if (k < uEnv2.x * 0.95) discard;
  }
#ifdef SHADOW
  if (alb.a < 0.5) discard;
#else
  float coverage = clamp((alb.a - 0.5) / max(fwidth(alb.a), 1e-4) + 0.5, 0.0, 1.0);
  if (coverage <= 0.0) discard;
#endif
#ifdef SHADOW
  return;
#else
  vec4 n0 = texture(uImpNormal, cellUV(v0, vLocal));
  vec4 n1 = texture(uImpNormal, cellUV(v1, vLocal));
  vec4 nn = mix(n0, n1, f);
  vec3 nl = normalize(nn.xyz * 2.0 - 1.0);
  float c = cos(vRot), s = sin(vRot);
  vec3 N = normalize(vec3(nl.x * c + nl.z * s, nl.y, -nl.x * s + nl.z * c));
  Surface su;
  su.albedo = alb.rgb / max(alb.a, 0.01);
  if (uBroad > 0.5 && vHeight01 > 0.3) su.albedo = mix(su.albedo, su.albedo.ggg * vec3(2.0, 1.05, 0.3), uEnv.z);
  applyEnv(su, vWorld, vec3(0.0, 0.6, 0.0));
  su.normal = N;
  su.rough = 0.75;
  su.metal = 0.0;
  su.ao = nn.a;
  su.translucency = 0.5;
  float sh = shadowFactor(vWorld, vToCam);
  vec3 col = shade(su, vWorld, sh);
  col = applyFog(col, vWorld);
  outColor = vec4(col, coverage);
#endif
}
