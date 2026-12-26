in vec2 vUV;
in vec4 vColor;
in vec4 vRect;
in vec4 vParams;
in vec4 vColor2;
in vec2 vScreenUV;

layout(binding = 0) uniform sampler2D uFont;
layout(binding = 1) uniform sampler2D uIcons;
layout(binding = 2) uniform sampler2D uScene;   // obraz sceny z mipmapami (rozmycie tła)
layout(binding = 3) uniform sampler2D uImage;
uniform float uSceneLod;

layout(location = 0) out vec4 outColor;

float sdRoundBox(vec2 p, vec2 b, float r) {
  vec2 q = abs(p) - b + r;
  return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
  float radius = vParams.x, border = vParams.y, soft = vParams.w;
  int type = int(vParams.z + 0.5);
  vec4 c = vColor;
  if (type == 1) {           // tekst
    float a = texture(uFont, vUV).r;
    outColor = vec4(c.rgb, c.a * a);
    return;
  }
  if (type == 2) {           // ikona
    float a = texture(uIcons, vUV).r;
    outColor = vec4(c.rgb, c.a * a);
    return;
  }
  float d = sdRoundBox(vRect.xy, vRect.zw, radius);
  if (type == 5) {           // miękki cień
    float a = 1.0 - smoothstep(-soft, soft, d);
    outColor = vec4(c.rgb, c.a * a * a);
    return;
  }
  float aa = 0.75;
  float cover = clamp(0.5 - d / aa, 0.0, 1.0);
  if (type == 3) {           // szkło: rozmyte tło + przyciemnienie + delikatny gradient
    vec2 o = vec2(0.004, 0.006);
    vec3 bg = textureLod(uScene, vScreenUV, uSceneLod).rgb * 0.4 +
              textureLod(uScene, vScreenUV + o, uSceneLod).rgb * 0.15 + textureLod(uScene, vScreenUV - o, uSceneLod).rgb * 0.15 +
              textureLod(uScene, vScreenUV + vec2(o.x, -o.y), uSceneLod).rgb * 0.15 + textureLod(uScene, vScreenUV + vec2(-o.x, o.y), uSceneLod).rgb * 0.15;
    float g = clamp(vRect.y / max(vRect.w, 1.0) * 0.5 + 0.5, 0.0, 1.0);
    vec3 tint = mix(c.rgb, vColor2.rgb, g);
    vec3 col = mix(bg, tint, c.a);
    // jasna krawędź u góry (odbicie)
    float rim = clamp(1.0 - abs(d + 0.75) / 1.0, 0.0, 1.0) * (0.10 + 0.12 * (1.0 - g));
    col += rim;
    outColor = vec4(col, cover);
    return;
  }
  if (type == 4) {           // obraz (np. minimapa)
    vec4 t = texture(uImage, vUV);
    outColor = vec4(t.rgb * c.rgb, t.a * c.a * cover);
    return;
  }
  // prostokąt z obramowaniem i opcjonalnym gradientem pionowym
  float g = clamp(vRect.y / max(vRect.w, 1.0) * 0.5 + 0.5, 0.0, 1.0);
  vec4 fill = (soft < 0.0) ? mix(c, vColor2, g) : c;
  if (border > 0.0 && soft >= 0.0) {
    float inner = clamp(0.5 - (d + border) / aa, 0.0, 1.0);
    vec4 bc = vColor2;
    vec4 col = mix(bc, fill, inner);
    outColor = vec4(col.rgb, col.a * cover);
    return;
  }
  outColor = vec4(fill.rgb, fill.a * cover);
}
