#include "lighting.glsl"

in vec3 vWorld;
in vec3 vNormal;
in float vT;
in vec3 vColor;
layout(location = 0) out vec4 outColor;

void main() {
  vec3 n = normalize(vNormal);
  if (!gl_FrontFacing) n = -n;
  n = normalize(mix(n, vec3(0.0, 1.0, 0.0), 0.35));
  Surface s;
  vec3 tip = vColor * vec3(1.25, 1.2, 0.85) + vec3(0.02, 0.02, 0.0);
  s.albedo = mix(vColor * 0.45, tip, smoothstep(0.0, 1.0, vT));
  s.normal = n;
  s.rough = 0.6;
  s.metal = 0.0;
  s.ao = mix(0.35, 1.0, vT);
  s.translucency = 0.7;
  // jesień i lato: trawa żółknie; zima: pod śniegiem
  s.albedo = mix(s.albedo, s.albedo.ggg * vec3(1.15, 0.95, 0.55), uEnv.z * 0.6);
  applyEnv(s, vWorld, vec3(0.0, mix(0.2, 1.0, vT), 0.0));
  float sh = shadowFactor(vWorld, vec3(0.0, 1.0, 0.0));
  vec3 c = shade(s, vWorld, sh);
  c = applyFog(c, vWorld);
  outColor = vec4(c, 1.0);
}
