// FXAA (wersja „console”, T. Lottes) – luminancja liczona z koloru
in vec2 vUV;
layout(binding = 0) uniform sampler2D uSrc;
uniform vec2 uTexel;
uniform int uEnabled;
layout(location = 0) out vec4 outC;

float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
vec3 tap(vec2 uv) { return textureLod(uSrc, uv, 0.0).rgb; }

void main() {
  vec3 rgbM = tap(vUV);
  if (uEnabled == 0) { outC = vec4(rgbM, 1.0); return; }
  vec3 rgbNW = tap(vUV + vec2(-1.0, -1.0) * uTexel);
  vec3 rgbNE = tap(vUV + vec2(1.0, -1.0) * uTexel);
  vec3 rgbSW = tap(vUV + vec2(-1.0, 1.0) * uTexel);
  vec3 rgbSE = tap(vUV + vec2(1.0, 1.0) * uTexel);
  float lM = luma(rgbM), lNW = luma(rgbNW), lNE = luma(rgbNE), lSW = luma(rgbSW), lSE = luma(rgbSE);
  float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
  float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
  if (lMax - lMin < max(0.04, lMax * 0.15)) { outC = vec4(rgbM, 1.0); return; }
  vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
  float reduce = max((lNW + lNE + lSW + lSE) * 0.25 * (1.0 / 8.0), 1.0 / 128.0);
  float rcpMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
  dir = clamp(dir * rcpMin, vec2(-8.0), vec2(8.0)) * uTexel;
  vec3 a = 0.5 * (tap(vUV + dir * (1.0 / 3.0 - 0.5)) + tap(vUV + dir * (2.0 / 3.0 - 0.5)));
  vec3 b = a * 0.5 + 0.25 * (tap(vUV + dir * -0.5) + tap(vUV + dir * 0.5));
  float lB = luma(b);
  outC = vec4((lB < lMin || lB > lMax) ? a : b, 1.0);
}
