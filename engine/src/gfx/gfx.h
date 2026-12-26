#pragma once
// Warstwa grafiki: shadery z #include, tekstury (2D, tablice, HDR), bufory ramki.

#include <glad/gl.h>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/core.h"

namespace gfx {

class Shader {
public:
  Shader() = default;
  /** pliki w assets/shaders, np. ("terrain.vert", "terrain.frag"); defines dopisywane po #version */
  bool load(const std::string& vs, const std::string& fs, const std::string& defines = "");
  bool loadCompute(const std::string& cs, const std::string& defines = "");
  void use() const { glUseProgram(prog_); }
  GLuint id() const { return prog_; }
  GLint loc(const char* name);

  void set(const char* n, int v) { glProgramUniform1i(prog_, loc(n), v); }
  void set(const char* n, GLuint v) { glProgramUniform1ui(prog_, loc(n), v); }
  void set(const char* n, float v) { glProgramUniform1f(prog_, loc(n), v); }
  void set(const char* n, vec2 v) { glProgramUniform2fv(prog_, loc(n), 1, &v.x); }
  void set(const char* n, vec3 v) { glProgramUniform3fv(prog_, loc(n), 1, &v.x); }
  void set(const char* n, vec4 v) { glProgramUniform4fv(prog_, loc(n), 1, &v.x); }
  void set(const char* n, const mat4& m) { glProgramUniformMatrix4fv(prog_, loc(n), 1, GL_FALSE, &m[0][0]); }
  void setArray(const char* n, const mat4* m, int count) { glProgramUniformMatrix4fv(prog_, loc(n), count, GL_FALSE, &m[0][0][0]); }
  void setArray(const char* n, const float* v, int count) { glProgramUniform1fv(prog_, loc(n), count, v); }
  void setArray(const char* n, const vec4* v, int count) { glProgramUniform4fv(prog_, loc(n), count, &v[0].x); }

private:
  GLuint prog_ = 0;
  std::unordered_map<std::string, GLint> locs_;
};

struct Texture {
  GLuint id = 0;
  int w = 0, h = 0, layers = 1;
  GLenum target = GL_TEXTURE_2D;
  void bind(int unit) const { glBindTextureUnit(unit, id); }
  void destroy();
};

enum class TexKind { Color /*sRGB*/, Linear, Normal /*RG*/ };

/** wczytuje obraz (jpg/png) jako teksturę z mipmapami; maxSize zmniejsza duże obrazy */
Texture loadTexture(const std::string& path, TexKind kind, int maxSize = 4096, bool repeat = true);
/** tablica tekstur z wielu plików (wszystkie skalowane do size x size) */
Texture loadTextureArray(const std::vector<std::string>& paths, TexKind kind, int size);
/** obraz HDR (equirect) jako tekstura RGB16F */
Texture loadHDR(const std::string& path, std::vector<float>* outPixels = nullptr);
Texture createTexture(GLenum internal, int w, int h, int levels = 1, GLenum filter = GL_LINEAR, GLenum wrap = GL_CLAMP_TO_EDGE);

struct Framebuffer {
  GLuint fbo = 0;
  std::vector<Texture> color;
  Texture depth;
  int w = 0, h = 0;
  void create(int w, int h, const std::vector<GLenum>& colorFormats, GLenum depthFormat = 0, bool depthCompare = false, int samples = 1);
  int samples = 1;
  void destroy();
  void bind() const;
};

/** pełnoekranowy trójkąt (bez buforów – generowany w shaderze) */
void drawFullscreen();
void setAnisotropy(float a);
float anisotropy();

}  // namespace gfx
