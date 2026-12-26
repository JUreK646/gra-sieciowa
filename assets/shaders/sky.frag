#include "lighting.glsl"
in vec2 vUV;
layout(location = 0) out vec4 outColor;
void main() {
  vec4 a = uInvViewProj * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
  vec4 b = uInvViewProj * vec4(vUV * 2.0 - 1.0, 0.0001, 1.0);
  vec3 d = normalize(b.xyz / b.w - a.xyz / a.w);
  vec3 c;
  if (d.y > -0.02) {
    c = skyRadiance(d, 0.0);
  } else {
    // pod horyzontem: kolor mgły (teren zasłania i tak większość)
    c = uFogColor.rgb;
  }
  // tarcza słońca (HDRI ma przycięte słońce – dorysowujemy analitycznie)
  float sd = dot(d, uSunDir.xyz);
  float disk = smoothstep(0.99996 - uSunColor.w, 0.99999 - uSunColor.w * 0.5, sd);
  c += uSunColor.rgb * uSunDir.w * disk * 40.0 * (1.0 - uEnv2.y);
  // gwiazdy (noc, bezchmurnie)
  if (uSkyTint.w > 0.0 && d.y > 0.0) {
    vec2 e = dirToEquirect(d) * vec2(2600.0, 1300.0);
    vec2 cell = floor(e);
    float h = hash12(cell);
    if (h > 0.9965) {
      vec2 f = fract(e) - 0.5;
      float tw = 0.6 + 0.4 * sin(uCamPos.w * (2.0 + h * 9.0) + h * 40.0);
      c += vec3(0.8, 0.85, 1.0) * smoothstep(0.35, 0.0, length(f)) * tw * uSkyTint.w * (h - 0.9965) * 900.0 * smoothstep(0.0, 0.15, d.y);
    }
  }
  // lekkie zamglenie przy horyzoncie, by spiąć niebo z mgłą terenu
  float hz = 1.0 - smoothstep(0.0, 0.12, abs(d.y));
  c = mix(c, uFogColor.rgb, hz * 0.55);
  outColor = vec4(c, 1.0);
}
