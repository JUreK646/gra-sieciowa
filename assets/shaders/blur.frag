in vec2 vUV;
layout(binding = 0) uniform sampler2D uSrc;
uniform vec2 uTexel;
layout(location = 0) out float outV;
void main() {
  float s = 0.0;
  for (int y = -2; y <= 1; y++)
    for (int x = -2; x <= 1; x++) s += texture(uSrc, vUV + (vec2(x, y) + 0.5) * uTexel).r;
  outV = s / 16.0;
}
