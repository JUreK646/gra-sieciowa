#include "core/window.h"

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

static void APIENTRY glDebug(GLenum, GLenum type, GLuint id, GLenum severity, GLsizei, const GLchar* msg, const void*) {
  if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
  if (type == GL_DEBUG_TYPE_PERFORMANCE || type == GL_DEBUG_TYPE_OTHER) return;
  LOG("GL[%u]: %s", id, msg);
}

bool Window::create(const char* title, int w, int h, bool fullscreen, bool vsync) {
  glfwSetErrorCallback([](int c, const char* d) { LOG("GLFW %d: %s", c, d); });
  if (!glfwInit()) return false;
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#ifdef DEBUG
  glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
  glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_FALSE);
  glfwWindowHint(GLFW_DEPTH_BITS, 0);
  glfwWindowHint(GLFW_SAMPLES, 0);
  windowedW_ = w;
  windowedH_ = h;
  GLFWmonitor* mon = nullptr;
  if (fullscreen) {
    mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* m = glfwGetVideoMode(mon);
    w = m->width;
    h = m->height;
  }
  win_ = glfwCreateWindow(w, h, title, mon, nullptr);
  if (!win_) return false;
  fullscreen_ = fullscreen;
  glfwMakeContextCurrent(win_);
  if (!gladLoadGL(glfwGetProcAddress)) return false;
  LOG("OpenGL: %s | %s", glGetString(GL_VERSION), glGetString(GL_RENDERER));
#ifdef DEBUG
  glEnable(GL_DEBUG_OUTPUT);
  glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
  glDebugMessageCallback(glDebug, nullptr);
#else
  (void)glDebug;
#endif
  setVsync(vsync);
  glfwSetWindowUserPointer(win_, this);
  glfwSetKeyCallback(win_, onKey);
  glfwSetMouseButtonCallback(win_, onButton);
  glfwSetScrollCallback(win_, onScroll);
  glfwSetCharCallback(win_, onChar);
  float sx = 1, sy = 1;
  glfwGetWindowContentScale(win_, &sx, &sy);
  scale_ = sx;
  if (glfwRawMouseMotionSupported()) glfwSetInputMode(win_, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
  glfwGetFramebufferSize(win_, &fbW_, &fbH_);
  return true;
}

void Window::destroy() {
  if (win_) glfwDestroyWindow(win_);
  glfwTerminate();
}

bool Window::shouldClose() const { return glfwWindowShouldClose(win_); }
void Window::requestClose() { glfwSetWindowShouldClose(win_, GLFW_TRUE); }
void Window::setVsync(bool on) { glfwSwapInterval(on ? 1 : 0); }

void Window::setFullscreen(bool on) {
  if (on == fullscreen_) return;
  if (on) {
    glfwGetWindowPos(win_, &windowedX_, &windowedY_);
    glfwGetWindowSize(win_, &windowedW_, &windowedH_);
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* m = glfwGetVideoMode(mon);
    glfwSetWindowMonitor(win_, mon, 0, 0, m->width, m->height, m->refreshRate);
  } else {
    glfwSetWindowMonitor(win_, nullptr, windowedX_, windowedY_, windowedW_, windowedH_, 0);
  }
  fullscreen_ = on;
}

void Window::setCursorHidden(bool h) {
  if (captured_ || h == hidden_) return;
  hidden_ = h;
  glfwSetInputMode(win_, GLFW_CURSOR, h ? GLFW_CURSOR_HIDDEN : GLFW_CURSOR_NORMAL);
}

void Window::setCursorCaptured(bool on) {
  if (on == captured_) return;
  captured_ = on;
  hidden_ = false;
  glfwSetInputMode(win_, GLFW_CURSOR, on ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
  firstMouse_ = true;
}

void Window::beginFrame() {
  pressed_.fill(false);
  mousePressed_.fill(false);
  mouseReleased_.fill(false);
  scroll_ = 0;
  text_.clear();
  glfwPollEvents();
  glfwGetFramebufferSize(win_, &fbW_, &fbH_);
  double x, y;
  glfwGetCursorPos(win_, &x, &y);
  // pozycja kursora w pikselach bufora ramki
  int ww, wh;
  glfwGetWindowSize(win_, &ww, &wh);
  vec2 p = vec2(float(x) * fbW_ / std::max(ww, 1), float(y) * fbH_ / std::max(wh, 1));
  if (firstMouse_) {
    lastMouse_ = p;
    firstMouse_ = false;
  }
  mouseDelta_ = p - lastMouse_;
  lastMouse_ = p;
  mousePos_ = p;
}

void Window::endFrame() { glfwSwapBuffers(win_); }

void Window::onKey(GLFWwindow* w, int key, int, int action, int) {
  auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
  if (key < 0 || key >= 512) return;
  if (action == GLFW_PRESS) {
    self->keys_[key] = true;
    self->pressed_[key] = true;
  } else if (action == GLFW_RELEASE) {
    self->keys_[key] = false;
  }
}

void Window::onButton(GLFWwindow* w, int button, int action, int) {
  auto* self = static_cast<Window*>(glfwGetWindowUserPointer(w));
  int b = button == GLFW_MOUSE_BUTTON_LEFT ? 0 : button == GLFW_MOUSE_BUTTON_RIGHT ? 1 : button == GLFW_MOUSE_BUTTON_MIDDLE ? 2 : -1;
  if (b < 0) return;
  if (action == GLFW_PRESS) {
    self->mouse_[b] = true;
    self->mousePressed_[b] = true;
  } else {
    self->mouse_[b] = false;
    self->mouseReleased_[b] = true;
  }
}

void Window::onScroll(GLFWwindow* w, double, double dy) {
  static_cast<Window*>(glfwGetWindowUserPointer(w))->scroll_ += float(dy);
}

void Window::onChar(GLFWwindow* w, unsigned cp) {
  static_cast<Window*>(glfwGetWindowUserPointer(w))->text_.push_back(char32_t(cp));
}
