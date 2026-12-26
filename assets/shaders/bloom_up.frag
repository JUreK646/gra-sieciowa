in vec2 vUV;
layout(binding = 0) uniform sampler2D uSrc;
uniform vec2 uTexel;
uniform float uRadius;
layout(location = 0) out vec4 outC;
void main() {
  vec2 o = uTexel * uRadius;
  vec3 r = texture(uSrc, vUV + vec2(-o.x, o.y)).rgb + texture(uSrc, vUV + vec2(0, o.y)).rgb * 2.0 + texture(uSrc, vUV + vec2(o.x, o.y)).rgb +
           texture(uSrc, vUV + vec2(-o.x, 0)).rgb * 2.0 + texture(uSrc, vUV).rgb * 4.0 + texture(uSrc, vUV + vec2(o.x, 0)).rgb * 2.0 +
           texture(uSrc, vUV + vec2(-o.x, -o.y)).rgb + texture(uSrc, vUV + vec2(0, -o.y)).rgb * 2.0 + texture(uSrc, vUV + vec2(o.x, -o.y)).rgb;
  outC = vec4(r / 16.0, 1.0);
}
