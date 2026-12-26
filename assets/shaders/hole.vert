// Wykopy (kapsuły: dołek lub odcinek rowu): ściany, dno i kopczyk ziemi – geometria proceduralna.
#include "frame.glsl"

layout(binding = 0) uniform sampler2D uHeight;
uniform vec4 uHoleA[48];     // ax, az, bx, bz
uniform vec4 uHoleB[48];     // promień, głębokość, wys. terenu w środku
uniform vec4 uMounds[48];    // x, z, wysokość, promień
uniform float uSize;
uniform float uCell;
uniform float uRes;

out vec3 vWorld;
out vec3 vNormal;
out float vDepth01;
flat out int vHole;
flat out int vPart;   // 0 ściana, 1 dno, 2 kopczyk

const int K = 12;     // punktów na półokrąg (obwód = 2K)
const int M = 20;

float heightAt(vec2 xz) {
  vec2 f = clamp((xz + uSize * 0.5) / uCell, vec2(0.0), vec2(uRes - 1.001));
  ivec2 i = ivec2(floor(f));
  vec2 t = f - vec2(i);
  float a = texelFetch(uHeight, i, 0).r, b = texelFetch(uHeight, i + ivec2(1, 0), 0).r;
  float c = texelFetch(uHeight, i + ivec2(0, 1), 0).r, d = texelFetch(uHeight, i + ivec2(1, 1), 0).r;
  return mix(mix(a, b, t.x), mix(c, d, t.x), t.y);
}

// punkt obrysu kapsuły (k = 0..2K-1) i normalna na zewnątrz
void outline(int k, vec2 a, vec2 b, float r, out vec2 p, out vec2 outN) {
  vec2 e = b - a;
  float l = length(e);
  vec2 d = l > 1e-4 ? e / l : vec2(1.0, 0.0);
  vec2 n = vec2(-d.y, d.x);
  k = k % (2 * K);
  float phi = 3.14159265 * float(k % K) / float(K - 1);
  if (k < K) { outN = n * cos(phi) - d * sin(phi); p = a + outN * r; }
  else       { outN = -n * cos(phi) + d * sin(phi); p = b + outN * r; }
}

void main() {
  int hi = gl_InstanceID;
  vec4 A = uHoleA[hi], B = uHoleB[hi], Mo = uMounds[hi];
  vec2 a = A.xy, b = A.zw;
  float r = B.x;
  float floorY = B.z - B.y;
  int v = gl_VertexID;
  vec3 pos, nrm;
  float d01 = 0.0;
  int part;
  if (v < 2 * K * 6) {                       // ściany (normalne do środka)
    part = 0;
    int seg = v / 6, q = v % 6;
    int corner = (q == 0 || q == 3) ? 0 : (q == 1) ? 1 : (q == 2 || q == 4) ? 2 : 3;
    int k = seg + ((corner == 2 || corner == 3) ? 1 : 0);
    vec2 p, on;
    outline(k, a, b, r, p, on);
    bool top = corner == 0 || corner == 3;
    pos = vec3(p.x, top ? heightAt(p) + 0.06 : floorY, p.y);
    nrm = vec3(-on.x, 0.0, -on.y);
    d01 = top ? 0.0 : 1.0;
  } else if (v < 2 * K * 9) {                // dno: wachlarz ze środka osi
    part = 1;
    int t = v - 2 * K * 6;
    int seg = t / 3, q = t % 3;
    vec2 c = (a + b) * 0.5;
    if (q == 0) pos = vec3(c.x, floorY, c.y);
    else {
      vec2 p, on;
      outline(seg + (q == 1 ? 1 : 0), a, b, r, p, on);
      pos = vec3(p.x, floorY, p.y);
    }
    nrm = vec3(0.0, 1.0, 0.0);
    d01 = 1.0;
  } else {                                   // kopczyk
    part = 2;
    int t = v - 2 * K * 9;
    int seg = t / 3, q = t % 3;
    vec2 mc = Mo.xy;
    if (q == 0) {
      pos = vec3(mc.x, heightAt(mc) - 0.03 + Mo.z, mc.y);
      nrm = vec3(0.0, 1.0, 0.0);
    } else {
      float ang = float(seg + (q == 1 ? 1 : 0)) / float(M) * 6.2831853;
      vec2 dir = vec2(cos(ang), sin(ang));
      float wob = 1.0 + 0.2 * sin(ang * 3.0 + mc.x * 1.7) + 0.1 * sin(ang * 5.0 + mc.y);
      vec2 xz = mc + dir * Mo.w * wob;
      pos = vec3(xz.x, heightAt(xz) - 0.03, xz.y);
      nrm = normalize(vec3(dir.x, Mo.w / max(Mo.z, 0.01) * 0.6, dir.y));
    }
    if (Mo.z <= 0.0) pos = vec3(0.0, -1e5, 0.0);
  }
  vWorld = pos;
  vNormal = nrm;
  vDepth01 = d01;
  vHole = hi;
  vPart = part;
  gl_Position = uViewProj * vec4(pos, 1.0);
}
