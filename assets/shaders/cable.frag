#include "lighting.glsl"
in vec3 vWorld;
in vec3 vNormal;
flat in vec3 vColor;
layout(location = 0) out vec4 outColor;
void main() {
  Surface s;
  s.albedo = vColor;
  s.normal = normalize(vNormal);
  s.rough = 0.45;
  s.metal = 0.0;
  s.ao = 1.0;
  s.translucency = 0.0;
  float sh = shadowFactor(vWorld, s.normal);
  vec3 c = shade(s, vWorld, sh);
  outColor = vec4(applyFog(c, vWorld), 1.0);
}
