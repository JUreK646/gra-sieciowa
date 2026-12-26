// Kabel krosowy: krzywa Béziera z wtyczkami, rura generowana proceduralnie.
#include "frame.glsl"

uniform vec4 uCableA[32];
uniform vec4 uCableB[32];
uniform vec4 uCableC[32];
uniform vec3 uFront;

out vec3 vWorld;
out vec3 vNormal;
flat out vec3 vColor;

const int S = 16, R = 6;

vec3 bez(vec3 p0, vec3 p1, vec3 p2, vec3 p3, float t) {
  float u = 1.0 - t;
  return u * u * u * p0 + 3.0 * u * u * t * p1 + 3.0 * u * t * t * p2 + t * t * t * p3;
}

vec3 curve(int i, float t) {
  vec3 a = uCableA[i].xyz, b = uCableB[i].xyz;
  float span = length(b - a);
  vec3 out1 = uFront * (0.06 + span * 0.25);
  vec3 p = bez(a, a + out1, b + out1, b, t);
  p.y -= sin(t * 3.14159) * (0.02 + span * 0.12);
  return p;
}

void main() {
  int i = gl_InstanceID;
  int v = gl_VertexID;
  int seg = v / (R * 6);
  int q = (v / 6) % R;
  int k = v % 6;
  int dt = (k == 2 || k == 4 || k == 5) ? 1 : 0;
  int dr = (k == 1 || k == 4 || k == 2) ? 1 : 0;
  // kolejność: (0,0) (0,1) (1,1) / (0,0) (1,1) (1,0)
  if (k == 0) { dt = 0; dr = 0; } else if (k == 1) { dt = 0; dr = 1; } else if (k == 2) { dt = 1; dr = 1; }
  else if (k == 3) { dt = 0; dr = 0; } else if (k == 4) { dt = 1; dr = 1; } else { dt = 1; dr = 0; }
  float t = float(seg + dt) / float(S);
  vec3 c = curve(i, t);
  vec3 tan = normalize(curve(i, min(t + 0.01, 1.0)) - curve(i, max(t - 0.01, 0.0)));
  vec3 up = abs(tan.y) < 0.95 ? vec3(0, 1, 0) : vec3(1, 0, 0);
  vec3 n1 = normalize(cross(tan, up));
  vec3 n2 = cross(tan, n1);
  float ang = float(q + dr) / float(R) * 6.2831853;
  vec3 nrm = n1 * cos(ang) + n2 * sin(ang);
  // wtyczka RJ45 na końcach: grubsza i jaśniejsza
  float plug = (t < 0.04 || t > 0.96) ? 1.0 : 0.0;
  float rad = mix(0.0035, 0.007, plug);
  vWorld = c + nrm * rad;
  vNormal = nrm;
  vColor = mix(uCableC[i].rgb, vec3(0.75, 0.78, 0.8), plug * 0.7);
  gl_Position = uViewProj * vec4(vWorld, 1.0);
}
