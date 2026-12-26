#pragma once
// Okno (GLFW) i wejście: klawiatura, mysz, kółko, przechwycenie kursora.

#include "core/core.h"
#include <array>

struct GLFWwindow;

class Window {
public:
  bool create(const char* title, int w, int h, bool fullscreen, bool vsync);
  void destroy();
  bool shouldClose() const;
  void requestClose();
  void beginFrame();  // zbiera zdarzenia
  void endFrame();    // zamiana buforów
  void setVsync(bool on);
  void setFullscreen(bool on);
  bool fullscreen() const { return fullscreen_; }
  void setCursorCaptured(bool on);
  void setCursorHidden(bool h);   // ukrycie systemowego kursora (gra rysuje własny)
  bool cursorCaptured() const { return captured_; }

  int width() const { return fbW_; }
  int height() const { return fbH_; }
  float contentScale() const { return scale_; }

  // klawiatura (kody GLFW_KEY_*)
  bool down(int key) const { return key >= 0 && key < 512 && keys_[key]; }
  bool pressed(int key) const { return key >= 0 && key < 512 && pressed_[key]; }
  // mysz: 0 lewy, 1 prawy, 2 środkowy
  bool mouseDown(int b) const { return mouse_[b]; }
  bool mousePressed(int b) const { return mousePressed_[b]; }
  bool mouseReleased(int b) const { return mouseReleased_[b]; }
  vec2 mouse() const { return mousePos_; }
  vec2 mouseDelta() const { return mouseDelta_; }
  float scroll() const { return scroll_; }
  const std::u32string& text() const { return text_; }

  GLFWwindow* handle() const { return win_; }

private:
  static void onKey(GLFWwindow*, int, int, int, int);
  static void onButton(GLFWwindow*, int, int, int);
  static void onScroll(GLFWwindow*, double, double);
  static void onChar(GLFWwindow*, unsigned);

  GLFWwindow* win_ = nullptr;
  int fbW_ = 0, fbH_ = 0;
  float scale_ = 1.f;
  bool fullscreen_ = false;
  bool captured_ = false, hidden_ = false;
  int windowedX_ = 100, windowedY_ = 100, windowedW_ = 1600, windowedH_ = 900;
  std::array<bool, 512> keys_{}, pressed_{};
  std::array<bool, 3> mouse_{}, mousePressed_{}, mouseReleased_{};
  vec2 mousePos_{0}, lastMouse_{0}, mouseDelta_{0};
  bool firstMouse_ = true;
  float scroll_ = 0;
  std::u32string text_;
};
