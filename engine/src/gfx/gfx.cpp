#include "gfx/gfx.h"

#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <regex>
#include <set>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include <stb_image.h>

namespace gfx {

static float g_aniso = 8.f;
void setAnisotropy(float a) { g_aniso = a; }
float anisotropy() { return g_aniso; }

// ------------------------------------------------------------------ shadery

static bool preprocess(const std::string& file, std::string& out, std::set<std::string>& seen, int depth = 0) {
  if (depth > 8) return false;
  std::string src;
  if (!core::readFile(core::asset("shaders/" + file), src)) {
    LOG("Brak shadera: %s", file.c_str());
    return false;
  }
  size_t pos = 0;
  while (pos < src.size()) {
    size_t eol = src.find('\n', pos);
    if (eol == std::string::npos) eol = src.size();
    std::string line = src.substr(pos, eol - pos);
    auto inc = line.find("#include");
    if (inc != std::string::npos && line.find("//") > inc) {
      auto a = line.find('"'), b = line.rfind('"');
      std::string name = line.substr(a + 1, b - a - 1);
      if (!seen.count(name)) {
        seen.insert(name);
        if (!preprocess(name, out, seen, depth + 1)) return false;
      }
    } else {
      out += line;
      out += '\n';
    }
    pos = eol + 1;
  }
  return true;
}

static GLuint compile(GLenum type, const std::string& file, const std::string& defines) {
  std::string body;
  std::set<std::string> seen;
  if (!preprocess(file, body, seen)) return 0;
  const char* extra = std::getenv("SHADER_DEFINES");  // np. "DEBUG_ALBEDO" (debugowanie)
  std::string ex = extra ? std::string("#define ") + extra + "\n" : "";
  std::string src = "#version 460 core\n" + defines + ex + "\n#line 1\n" + body;
  GLuint s = glCreateShader(type);
  const char* p = src.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[8192];
    glGetShaderInfoLog(s, sizeof(log), nullptr, log);
    LOG("Błąd kompilacji %s:\n%s", file.c_str(), log);
    glDeleteShader(s);
    return 0;
  }
  return s;
}

static GLuint link(const std::vector<GLuint>& shaders, const std::string& name) {
  GLuint p = glCreateProgram();
  for (auto s : shaders) glAttachShader(p, s);
  glLinkProgram(p);
  for (auto s : shaders) glDeleteShader(s);
  GLint ok = 0;
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[8192];
    glGetProgramInfoLog(p, sizeof(log), nullptr, log);
    LOG("Błąd linkowania %s:\n%s", name.c_str(), log);
    glDeleteProgram(p);
    return 0;
  }
  return p;
}

bool Shader::load(const std::string& vs, const std::string& fs, const std::string& defines) {
  GLuint v = compile(GL_VERTEX_SHADER, vs, defines);
  GLuint f = fs.empty() ? 0 : compile(GL_FRAGMENT_SHADER, fs, defines);
  if (!v || (!fs.empty() && !f)) core::fatal("Nie udało się zbudować shadera %s / %s", vs.c_str(), fs.c_str());
  std::vector<GLuint> list{v};
  if (f) list.push_back(f);
  prog_ = link(list, vs);
  if (!prog_) core::fatal("Shader %s", vs.c_str());
  locs_.clear();
  return true;
}

bool Shader::loadCompute(const std::string& cs, const std::string& defines) {
  GLuint c = compile(GL_COMPUTE_SHADER, cs, defines);
  if (!c) core::fatal("Shader %s", cs.c_str());
  prog_ = link({c}, cs);
  if (!prog_) core::fatal("Shader %s", cs.c_str());
  locs_.clear();
  return true;
}

GLint Shader::loc(const char* name) {
  auto it = locs_.find(name);
  if (it != locs_.end()) return it->second;
  GLint l = glGetUniformLocation(prog_, name);
  locs_[name] = l;
  return l;
}

// ------------------------------------------------------------------ tekstury

void Texture::destroy() {
  if (id) glDeleteTextures(1, &id);
  id = 0;
}

static int mipLevels(int w, int h) { return 1 + int(std::floor(std::log2(std::max(w, h)))); }

/** proste zmniejszenie obrazu o połowę (box) aż do maxSize */
static void downscale(std::vector<uint8_t>& px, int& w, int& h, int ch, int maxSize) {
  while (w > maxSize || h > maxSize) {
    int nw = std::max(w / 2, 1), nh = std::max(h / 2, 1);
    std::vector<uint8_t> out(size_t(nw) * nh * ch);
    for (int y = 0; y < nh; y++)
      for (int x = 0; x < nw; x++)
        for (int c = 0; c < ch; c++) {
          int s = px[(size_t(2 * y) * w + 2 * x) * ch + c] + px[(size_t(2 * y) * w + 2 * x + 1) * ch + c] +
                  px[(size_t(2 * y + 1) * w + 2 * x) * ch + c] + px[(size_t(2 * y + 1) * w + 2 * x + 1) * ch + c];
          out[(size_t(y) * nw + x) * ch + c] = uint8_t(s / 4);
        }
    px.swap(out);
    w = nw;
    h = nh;
  }
}

static void params(GLuint id, bool repeat, bool mips) {
  glTextureParameteri(id, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glTextureParameteri(id, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glTextureParameteri(id, GL_TEXTURE_MIN_FILTER, mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
  glTextureParameteri(id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  if (mips) glTextureParameterf(id, GL_TEXTURE_MAX_ANISOTROPY, g_aniso);
}

static bool loadPixels(const std::string& path, TexKind kind, int maxSize, std::vector<uint8_t>& px, int& w, int& h, int& ch) {
  int n;
  ch = kind == TexKind::Normal ? 2 : 4;
  uint8_t* data = stbi_load(path.c_str(), &w, &h, &n, 4);
  if (!data) {
    LOG("Nie można wczytać obrazu %s", path.c_str());
    return false;
  }
  px.resize(size_t(w) * h * ch);
  for (size_t i = 0; i < size_t(w) * h; i++)
    for (int c = 0; c < ch; c++) px[i * ch + c] = data[i * 4 + c];
  stbi_image_free(data);
  downscale(px, w, h, ch, maxSize);
  return true;
}

Texture loadTexture(const std::string& path, TexKind kind, int maxSize, bool repeat) {
  Texture t;
  std::vector<uint8_t> px;
  int ch;
  if (!loadPixels(path, kind, maxSize, px, t.w, t.h, ch)) {
    // tekstura zastępcza 1x1
    uint8_t white[4] = {255, 255, 255, 255};
    glCreateTextures(GL_TEXTURE_2D, 1, &t.id);
    glTextureStorage2D(t.id, 1, GL_RGBA8, 1, 1);
    glTextureSubImage2D(t.id, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, white);
    t.w = t.h = 1;
    return t;
  }
  GLenum internal = kind == TexKind::Color ? GL_SRGB8_ALPHA8 : kind == TexKind::Normal ? GL_RG8 : GL_RGBA8;
  glCreateTextures(GL_TEXTURE_2D, 1, &t.id);
  glTextureStorage2D(t.id, mipLevels(t.w, t.h), internal, t.w, t.h);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(t.id, 0, 0, 0, t.w, t.h, ch == 2 ? GL_RG : GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  glGenerateTextureMipmap(t.id);
  params(t.id, repeat, true);
  return t;
}

Texture loadTextureArray(const std::vector<std::string>& paths, TexKind kind, int size) {
  Texture t;
  t.target = GL_TEXTURE_2D_ARRAY;
  t.w = t.h = size;
  t.layers = int(paths.size());
  GLenum internal = kind == TexKind::Color ? GL_SRGB8_ALPHA8 : kind == TexKind::Normal ? GL_RG8 : GL_RGBA8;
  glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &t.id);
  glTextureStorage3D(t.id, mipLevels(size, size), internal, size, size, t.layers);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  for (int i = 0; i < t.layers; i++) {
    std::vector<uint8_t> px;
    int w, h, ch;
    bool ok = loadPixels(paths[i], kind, size, px, w, h, ch);
    while (ok && w == h && w < size) {   // mniejszy plik niż wybrana jakość: powiększamy dwukrotnie
      std::vector<uint8_t> big(size_t(w) * h * 4 * ch);
      for (int y = 0; y < h * 2; y++)
        for (int x = 0; x < w * 2; x++)
          for (int c = 0; c < ch; c++) {
            const int x1 = (x / 2 + (x & 1)) % w, y1 = (y / 2 + (y & 1)) % h;
            big[(size_t(y) * w * 2 + x) * ch + c] = uint8_t((px[(size_t(y / 2) * w + x / 2) * ch + c] + px[(size_t(y1) * w + x1) * ch + c]) / 2);
          }
      px.swap(big);
      w *= 2, h *= 2;
    }
    if (!ok || w != size || h != size) {
      LOG("Warstwa %s ma zły rozmiar (%dx%d), oczekiwano %d", paths[i].c_str(), w, h, size);
      std::vector<uint8_t> grey(size_t(size) * size * (kind == TexKind::Normal ? 2 : 4), 128);
      glTextureSubImage3D(t.id, 0, 0, 0, i, size, size, 1, kind == TexKind::Normal ? GL_RG : GL_RGBA, GL_UNSIGNED_BYTE, grey.data());
      continue;
    }
    glTextureSubImage3D(t.id, 0, 0, 0, i, size, size, 1, ch == 2 ? GL_RG : GL_RGBA, GL_UNSIGNED_BYTE, px.data());
  }
  glGenerateTextureMipmap(t.id);
  params(t.id, true, true);
  return t;
}

Texture loadHDR(const std::string& path, std::vector<float>* outPixels) {
  Texture t;
  int n;
  float* data = stbi_loadf(path.c_str(), &t.w, &t.h, &n, 3);
  if (!data) core::fatal("Nie można wczytać HDR %s", path.c_str());
  glCreateTextures(GL_TEXTURE_2D, 1, &t.id);
  glTextureStorage2D(t.id, mipLevels(t.w, t.h), GL_RGB16F, t.w, t.h);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(t.id, 0, 0, 0, t.w, t.h, GL_RGB, GL_FLOAT, data);
  glGenerateTextureMipmap(t.id);
  glTextureParameteri(t.id, GL_TEXTURE_WRAP_S, GL_REPEAT);
  glTextureParameteri(t.id, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTextureParameteri(t.id, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTextureParameteri(t.id, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  if (outPixels) outPixels->assign(data, data + size_t(t.w) * t.h * 3);
  stbi_image_free(data);
  return t;
}

Texture createTexture(GLenum internal, int w, int h, int levels, GLenum filter, GLenum wrap) {
  Texture t;
  t.w = w;
  t.h = h;
  glCreateTextures(GL_TEXTURE_2D, 1, &t.id);
  glTextureStorage2D(t.id, levels, internal, w, h);
  glTextureParameteri(t.id, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : filter);
  glTextureParameteri(t.id, GL_TEXTURE_MAG_FILTER, filter);
  glTextureParameteri(t.id, GL_TEXTURE_WRAP_S, wrap);
  glTextureParameteri(t.id, GL_TEXTURE_WRAP_T, wrap);
  return t;
}

// ------------------------------------------------------------------ bufory ramki

static Texture createMS(GLenum internal, int w, int h, int samples) {
  Texture t;
  t.w = w;
  t.h = h;
  t.target = GL_TEXTURE_2D_MULTISAMPLE;
  glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &t.id);
  glTextureStorage2DMultisample(t.id, samples, internal, w, h, GL_TRUE);
  return t;
}

void Framebuffer::create(int w_, int h_, const std::vector<GLenum>& colorFormats, GLenum depthFormat, bool depthCompare, int samples_) {
  destroy();
  w = w_;
  h = h_;
  samples = samples_;
  glCreateFramebuffers(1, &fbo);
  std::vector<GLenum> bufs;
  for (size_t i = 0; i < colorFormats.size(); i++) {
    Texture t = samples > 1 ? createMS(colorFormats[i], w, h, samples) : createTexture(colorFormats[i], w, h);
    glNamedFramebufferTexture(fbo, GLenum(GL_COLOR_ATTACHMENT0 + i), t.id, 0);
    bufs.push_back(GLenum(GL_COLOR_ATTACHMENT0 + i));
    color.push_back(t);
  }
  if (depthFormat && samples > 1) {
    depth = createMS(depthFormat, w, h, samples);
    glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, depth.id, 0);
  } else if (depthFormat) {
    depth = createTexture(depthFormat, w, h, 1, depthCompare ? GL_LINEAR : GL_NEAREST);
    if (depthCompare) {
      glTextureParameteri(depth.id, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
      glTextureParameteri(depth.id, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    }
    glNamedFramebufferTexture(fbo, GL_DEPTH_ATTACHMENT, depth.id, 0);
  }
  if (bufs.empty()) glNamedFramebufferDrawBuffer(fbo, GL_NONE);
  else glNamedFramebufferDrawBuffers(fbo, GLsizei(bufs.size()), bufs.data());
  GLenum st = glCheckNamedFramebufferStatus(fbo, GL_FRAMEBUFFER);
  if (st != GL_FRAMEBUFFER_COMPLETE) LOG("Framebuffer niekompletny: 0x%x", st);
}

void Framebuffer::destroy() {
  for (auto& c : color) c.destroy();
  color.clear();
  depth.destroy();
  if (fbo) glDeleteFramebuffers(1, &fbo);
  fbo = 0;
}

void Framebuffer::bind() const {
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, w, h);
}

void drawFullscreen() {
  static GLuint vao = 0;
  if (!vao) glCreateVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}

}  // namespace gfx
