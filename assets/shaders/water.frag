#include "lighting.glsl"
in vec3 vWorld;
in vec3 vNormal;
in vec3 vObjPos;
in vec3 vObjNormal;
in vec2 vUV;
in float vTint;
in vec3 vCrownDir;
layout(binding = 8) uniform sampler2D uSceneDepth;   // kopia bufora głębi (reverse-Z)
uniform float uFlowSpeed;
layout(location = 0) out vec4 outColor;

float waveH(vec2 p, float t) {
  float h = 0.0;
  h += vnoise(p * 0.11 + vec2(t * 0.05, t * 0.03)) * 0.6;
  h += vnoise(p * 0.37 - vec2(t * 0.11, -t * 0.07)) * 0.3;
  h += vnoise(p * 1.3 + vec2(t * 0.3, t * 0.21)) * 0.1;
  h += vnoise(p * 3.1 - vec2(t * 0.5, t * 0.4)) * 0.04;
  return h;
}

float linearDepth(float d) { return uProj[3][2] / max(d, 1e-7); }

void main() {
  float t = uWind.w;
  vec2 p = vWorld.xz;
  float e = 0.15;
  float h0 = waveH(p, t), hx = waveH(p + vec2(e, 0), t), hz = waveH(p + vec2(0, e), t);
  float dist = length(uCamPos.xyz - vWorld);
  float amp = mix(1.2, 0.15, smoothstep(20.0, 400.0, dist));
  vec3 n = normalize(vec3((h0 - hx) / e * amp * 0.35, 1.0, (h0 - hz) / e * amp * 0.35));
  vec3 v = normalize(uCamPos.xyz - vWorld);
  float NdV = max(dot(n, v), 0.0);
  float fres = 0.02 + 0.98 * pow(1.0 - NdV, 5.0);

  // głębokość wody pod powierzchnią
  vec2 suv = gl_FragCoord.xy * uScreen.zw;
  float sceneZ = linearDepth(texture(uSceneDepth, suv).r);
  float waterZ = linearDepth(gl_FragCoord.z);
  float depth = max(sceneZ - waterZ, 0.0);
  float absorb = 1.0 - exp(-depth * 0.35);

  vec3 r = reflect(-v, n);
  r.y = abs(r.y);
  vec3 refl = skyRadiance(r, clamp(log2(dist / 40.0), 0.0, 5.0) + 1.0);
  float sh = shadowFactor(vWorld, vec3(0, 1, 0));
  vec3 deep = vec3(0.010, 0.030, 0.028) * (shIrradiance(vec3(0, 1, 0)) * uFogParams.w * 3.0 + uSunColor.rgb * uSunDir.w * 0.15 * sh);
  vec3 col = mix(deep, refl, fres);
  vec3 h = normalize(v + uSunDir.xyz);
  float spec = pow(max(dot(n, h), 0.0), mix(900.0, 120.0, smoothstep(50.0, 800.0, dist))) * mix(30.0, 2.0, smoothstep(50.0, 800.0, dist));
  col += uSunColor.rgb * uSunDir.w * spec * sh * 0.08;
  // piana przy brzegu
  float foam = (1.0 - smoothstep(0.0, 0.5, depth)) * (0.5 + 0.5 * vnoise(p * 2.0 + t * 0.3));
  col = mix(col, vec3(0.6) * (shIrradiance(vec3(0, 1, 0)) * uFogParams.w + uSunColor.rgb * uSunDir.w * 0.2), foam * 0.25);
  col = applyFog(col, vWorld);
  float alpha = clamp(max(absorb, fres) * 1.05, 0.0, 1.0);
  alpha *= smoothstep(0.0, 0.15, depth);
  outColor = vec4(col, alpha);
}
