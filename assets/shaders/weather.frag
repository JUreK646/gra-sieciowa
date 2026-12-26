#include "lighting.glsl"
uniform int uSnow;
in vec2 vQ;
in vec3 vWorld;
in float vFade;
layout(location = 0) out vec4 outColor;
void main() {
  if (interiorFactor(vWorld) > 0.5) discard;   // pod dachem garażu nie pada
  vec3 amb = shIrradiance(vec3(0.0, 1.0, 0.0)) * uFogParams.w;
  vec3 sun = uSunColor.rgb * uSunDir.w * max(uSunDir.y, 0.0) * 0.05;
  float a;
  vec3 col;
  if (uSnow == 1) {
    vec2 q = vec2(vQ.x, vQ.y * 2.0 - 1.0);
    a = smoothstep(1.0, 0.3, length(q)) * 0.9;
    col = (amb * 1.4 + sun) * 0.95;
  } else {
    a = (1.0 - abs(vQ.x)) * smoothstep(0.0, 0.3, vQ.y) * smoothstep(1.0, 0.7, vQ.y) * 0.28;
    col = amb * 1.2 + sun;
  }
  a *= vFade;
  if (a < 0.003) discard;
  outColor = vec4(col, a);
}
