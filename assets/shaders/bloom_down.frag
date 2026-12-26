// 13-próbkowe zmniejszanie (jak w CoD: Advanced Warfare) z progiem na pierwszym poziomie
in vec2 vUV;
layout(binding = 0) uniform sampler2D uSrc;
uniform vec2 uTexel;   // 1/rozmiar źródła
uniform int uFirst;
layout(location = 0) out vec4 outC;
vec3 s(vec2 o) { return texture(uSrc, vUV + o * uTexel).rgb; }
void main() {
  vec3 a = s(vec2(-2, 2)), b = s(vec2(0, 2)), c = s(vec2(2, 2));
  vec3 d = s(vec2(-2, 0)), e = s(vec2(0, 0)), f = s(vec2(2, 0));
  vec3 g = s(vec2(-2, -2)), h = s(vec2(0, -2)), i = s(vec2(2, -2));
  vec3 j = s(vec2(-1, 1)), k = s(vec2(1, 1)), l = s(vec2(-1, -1)), m = s(vec2(1, -1));
  vec3 r = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
  if (uFirst != 0) {
    float lum = dot(r, vec3(0.2126, 0.7152, 0.0722));
    r *= max(lum - 1.2, 0.0) / max(lum, 1e-4);
    r = min(r, vec3(60.0));
  }
  outC = vec4(r, 1.0);
}
