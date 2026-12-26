layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec4 aRect;    // lokalna pozycja względem środka (xy), połowa rozmiaru (zw)
layout(location = 4) in vec4 aParams;  // promień, obramowanie, typ, miękkość
layout(location = 5) in vec4 aColor2;  // kolor obramowania / drugi kolor gradientu

uniform vec2 uScreen;

out vec2 vUV;
out vec4 vColor;
out vec4 vRect;
out vec4 vParams;
out vec4 vColor2;
out vec2 vScreenUV;

void main() {
  vUV = aUV;
  vColor = aColor;
  vRect = aRect;
  vParams = aParams;
  vColor2 = aColor2;
  vScreenUV = vec2(aPos.x / uScreen.x, 1.0 - aPos.y / uScreen.y);
  gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0);
}
