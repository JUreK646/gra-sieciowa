// Kafle odkształconej gleby (koleiny, ślady): gęsta siatka budowana na CPU.
#include "frame.glsl"
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in float aDepth;
#ifdef SHADOW
uniform mat4 uLightViewProj;
#endif
out vec3 vWorld;
out vec3 vNormal;
out float vDepth;
void main() {
  vWorld = aPos;
  vNormal = aNormal;
  vDepth = aDepth;
#ifdef SHADOW
  gl_Position = uLightViewProj * vec4(aPos, 1.0);
#else
  gl_Position = uViewProj * vec4(aPos, 1.0);
#endif
}
