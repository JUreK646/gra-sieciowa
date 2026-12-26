// Dane wspólne dla klatki (UBO binding 0) – musi odpowiadać struct FrameUBO w render/renderer.h

layout(std140, binding = 0) uniform Frame {
  mat4 uView;
  mat4 uProj;
  mat4 uViewProj;
  mat4 uInvViewProj;
  mat4 uShadowMat[4];
  vec4 uCascadeSplits;   // odległości końców kaskad (w metrach)
  vec4 uCamPos;          // xyz, w = czas
  vec4 uSunDir;          // xyz (w stronę słońca), w = natężenie
  vec4 uSunColor;        // rgb, w = wielkość tarczy
  vec4 uFogColor;        // rgb, w = gęstość
  vec4 uFogParams;       // x = spadek z wysokością, y = wys. bazowa, z = max, w = natężenie otoczenia (IBL)
  vec4 uSH[9];           // irradiancja nieba (harmoniki sferyczne)
  vec4 uScreen;          // w, h, 1/w, 1/h
  vec4 uSkyParams;       // x = cos obrotu HDRI, y = sin, z = ekspozycja nieba, w = cienie włączone
  vec4 uWind;            // xy = kierunek, z = siła, w = czas
  vec4 uInteriorA;       // wnętrze (garaż): środek x, z, cos, sin obrotu
  vec4 uInteriorB[3];    // wnętrza: środek x, z i pół-szer., pół-głęb. w układzie garażu (0 = brak)
  vec4 uInteriorY[3];    // y min, y max
  vec4 uOffice;          // obrys siedziby w układzie garażu (x0, z0, x1, z1) – bez trawy
  vec4 uLamp;            // pozycja lampy, w = natężenie
  vec4 uMisc;            // x = otwarcie bramy (0..1), y = lampy siedziby
  vec4 uEnv;             // x = pokrywa śnieżna, y = mokre powierzchnie, z = jesień (kolor liści), w = noc
  vec4 uEnv2;            // x = bezlistne drzewa, y = zachmurzenie, z = latarka, w = opad
  vec4 uSkyTint;         // rgb = barwa nieba (pora dnia), w = gwiazdy
};

#define PI 3.14159265359

float hash12(vec2 p) {
  vec3 p3 = fract(vec3(p.xyx) * 0.1031);
  p3 += dot(p3, p3.yzx + 33.33);
  return fract((p3.x + p3.y) * p3.z);
}

float vnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  vec2 u = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash12(i), hash12(i + vec2(1, 0)), u.x), mix(hash12(i + vec2(0, 1)), hash12(i + vec2(1, 1)), u.x), u.y);
}

// kierunek -> współrzędne equirect HDRI (z obrotem wokół osi Y)
vec2 dirToEquirect(vec3 d) {
  vec3 r = vec3(d.x * uSkyParams.x - d.z * uSkyParams.y, d.y, d.x * uSkyParams.y + d.z * uSkyParams.x);
  float u = atan(r.z, r.x) / (2.0 * PI) + 0.5;
  float v = acos(clamp(r.y, -1.0, 1.0)) / PI;
  return vec2(u, v);
}
