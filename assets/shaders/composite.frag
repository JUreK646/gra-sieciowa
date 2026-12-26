// Złożenie: AO, bloom, ekspozycja, tonemapping (AgX), korekcja koloru, winieta -> LDR (sRGB w przestrzeni wyświetlania)
in vec2 vUV;
layout(binding = 0) uniform sampler2D uHDR;
layout(binding = 1) uniform sampler2D uAO;
layout(binding = 2) uniform sampler2D uBloom;
layout(binding = 3) uniform sampler2D uDepth;
uniform float uExposure;
uniform float uBloomStrength;
uniform float uAOStrength;
uniform float uSaturation;
uniform float uContrast;
uniform float uVignette;
uniform int uOpaque;   // 1 = podgląd do UI (alfa = 1)
layout(location = 0) out vec4 outC;

// AgX (Troy Sobotka) – przybliżenie wielomianowe (Benjamin Wrensch)
vec3 agxContrast(vec3 x) {
  vec3 x2 = x * x, x4 = x2 * x2;
  return +15.5 * x4 * x2 - 40.14 * x4 * x + 31.96 * x4 - 6.868 * x2 * x + 0.4298 * x2 + 0.1191 * x - 0.00232;
}
vec3 agx(vec3 c) {
  const mat3 m = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051,
                      0.0784335999999992, 0.878468636469772, 0.0784336,
                      0.0792237451477643, 0.0791661274605434, 0.879142973793104);
  const float mn = -12.47393, mx = 4.026069;
  c = m * c;
  c = clamp(log2(max(c, 1e-10)), mn, mx);
  c = (c - mn) / (mx - mn);
  return agxContrast(c);
}
vec3 agxEotf(vec3 c) {
  const mat3 mi = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438,
                       -0.0980208811401368, 1.15190312990417, -0.0980434501171241,
                       -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
  c = mi * c;
  return pow(max(c, 0.0), vec3(2.2));
}
vec3 agxLook(vec3 c) {
  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
  vec3 slope = vec3(1.0), power = vec3(uContrast);
  c = pow(max(c * slope, 0.0), power);
  return l + uSaturation * (c - l);
}

void main() {
  vec3 hdr = texture(uHDR, vUV).rgb;
  float ao = texture(uAO, vUV).r;
  hdr *= mix(1.0, ao, uAOStrength);
  hdr += texture(uBloom, vUV).rgb * uBloomStrength;
  hdr *= uExposure;
  vec3 c = agx(hdr);
  c = agxLook(c);
  c = agxEotf(c);
  // winieta
  vec2 q = vUV - 0.5;
  c *= 1.0 - dot(q, q) * uVignette;
  // do sRGB
  c = pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
  outC = vec4(c, uOpaque == 1 ? 1.0 : dot(c, vec3(0.299, 0.587, 0.114)));  // luma w alfie dla FXAA
}
