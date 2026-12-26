#include "frame.glsl"

layout(location = 0) in vec2 aGrid;

layout(binding = 0) uniform sampler2D uHeight;   // R32F
uniform vec2 uChunkOrigin;  // w tekselach
uniform float uStep;
uniform float uSegs;
uniform float uCell;
uniform float uSize;
uniform float uRes;
#ifdef SHADOW
uniform mat4 uLightViewProj;
#endif

out vec3 vWorld;

void main() {
  vec2 g = clamp(aGrid, vec2(0.0), vec2(uSegs));
  float skirt = (g != aGrid) ? 1.0 : 0.0;
  ivec2 tc = ivec2(min(uChunkOrigin + g * uStep, vec2(uRes - 1.0)));
  float h = texelFetch(uHeight, tc, 0).r;
  vec3 wp = vec3(float(tc.x) * uCell - uSize * 0.5, h - skirt * (2.0 + uStep * 1.5), float(tc.y) * uCell - uSize * 0.5);
  vWorld = wp;
#ifdef SHADOW
  gl_Position = uLightViewProj * vec4(wp, 1.0);
#else
  gl_Position = uViewProj * vec4(wp, 1.0);
#endif
}
