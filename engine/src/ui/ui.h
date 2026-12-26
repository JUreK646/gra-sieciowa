#pragma once
// Własne UI: czcionki (stb_truetype), ikony SVG (nanosvg), panele ze szkłem, przyciski, suwaki.

#include <string>
#include <unordered_map>
#include <vector>
#include "core/core.h"
#include "gfx/gfx.h"

class Window;

enum class Font { Regular, Medium, SemiBold, Bold, Display, Count };

enum class Icon {
  Play, Pause, FastForward, ChevronsRight, User, Footprints, Map, Settings, LogOut, Save, FolderOpen, Info,
  RadioTower, Antenna, Wifi, Signal, Building, Trees, House, Route, Mountain, Layers, Chart, Wallet, Calendar,
  Clock, Menu, X, Volume, Monitor, Pointer, Move, Rotate, ZoomIn, Compass, Users, Coins, Gauge, Landmark, TreePine,
  Shovel, Hand, Server, DoorOpen,
  Count
};

enum class Align { Left, Center, Right };

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;
  Rect() = default;
  Rect(float x_, float y_, float w_, float h_) : x(x_), y(y_), w(w_), h(h_) {}
  bool contains(vec2 p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
  Rect inset(float d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
  vec2 center() const { return {x + w / 2, y + h / 2}; }
};

namespace theme {
inline const vec4 text{0.95f, 0.96f, 0.98f, 1};
inline const vec4 textDim{0.68f, 0.72f, 0.78f, 1};
inline const vec4 textFaint{0.50f, 0.54f, 0.60f, 1};
inline const vec4 accent{0.98f, 0.70f, 0.24f, 1};      // bursztyn
inline const vec4 accent2{0.33f, 0.72f, 0.95f, 1};     // błękit
inline const vec4 panel{0.06f, 0.08f, 0.11f, 0.62f};
inline const vec4 panel2{0.03f, 0.04f, 0.06f, 0.72f};
inline const vec4 line{1, 1, 1, 0.09f};
inline const vec4 hover{1, 1, 1, 0.08f};
}  // namespace theme

class UI {
public:
  bool init();
  void begin(Window& win, GLuint sceneTex, float dt);
  void end();
  float s(float v) const { return v * scale; }  // skalowanie do rozdzielczości
  float scale = 1;
  vec2 size{0};
  vec2 mouse{0};
  bool mouseDown = false, clicked = false, released = false;
  bool wantMouse = false;  // kursor nad elementem UI
  float time = 0;

  // prymitywy
  void rect(Rect r, vec4 color, float radius = 0, float border = 0, vec4 borderColor = vec4(0));
  void gradient(Rect r, vec4 top, vec4 bottom, float radius = 0);
  void shadow(Rect r, float radius, float soft, vec4 color);
  void glass(Rect r, float radius, vec4 tintTop = theme::panel, vec4 tintBottom = theme::panel2);
  void icon(Rect r, Icon ic, vec4 color);
  void image(Rect r, GLuint tex, vec4 color = vec4(1), vec4 uv = vec4(0, 0, 1, 1), float radius = 0);
  vec2 text(vec2 pos, const std::string& s, Font f, float px, vec4 color, Align a = Align::Left);
  void textShadowed(vec2 pos, const std::string& s, Font f, float px, vec4 color, Align a = Align::Left);
  vec2 measure(const std::string& s, Font f, float px);
  float lineHeight(Font f, float px);

  // widżety
  bool hovered(Rect r) const { return r.contains(mouse); }
  float anim(const std::string& id, float target, float speed = 14);
  bool button(const std::string& id, Rect r, const std::string& label, Icon ic, bool primary = false, bool enabled = true);
  bool menuButton(const std::string& id, Rect r, const std::string& label, Icon ic, bool primary = false, bool enabled = true, const std::string& hint = "");
  bool iconButton(const std::string& id, Rect r, Icon ic, bool active = false, const std::string& tooltip = "");
  bool slider(const std::string& id, Rect r, float& value, float mn, float mx, const char* fmt);
  bool toggle(const std::string& id, Rect r, bool& value);
  bool segmented(const std::string& id, Rect r, const std::vector<std::string>& opts, int& current);
  void tooltip(const std::string& text);
  void separator(float x, float y, float w);

private:
  struct Vtx { vec2 pos, uv; vec4 color, rect, params, color2; };
  struct Batch { GLuint tex; int first, count; };
  struct Glyph { float x0, y0, x1, y1, u0, v0, u1, v1, adv; };
  struct FontSize { float px; std::unordered_map<uint32_t, Glyph> glyphs; float ascent, descent, lineGap; };
  struct FontData { std::vector<uint8_t> ttf; std::vector<FontSize> sizes; };

  void quad(Rect r, vec4 uv, vec4 color, vec4 params, vec4 color2, vec4 localRect);
  void pushBatch(GLuint tex);
  const FontSize& fontSize(Font f, float px);
  void bakeFonts();
  bool loadIcons();

  gfx::Shader shader_;
  GLuint vao_ = 0, vbo_ = 0;
  std::vector<Vtx> verts_;
  std::vector<Batch> batches_;
  GLuint fontTex_ = 0, iconTex_ = 0, sceneTex_ = 0;
  int fontAtlas_ = 2048;
  FontData fonts_[int(Font::Count)];
  float bakedScale_ = 0;
  vec4 iconUV_[int(Icon::Count)];
  std::unordered_map<std::string, float> anims_;
  float dt_ = 0;
  std::string tooltip_;
  bool tooltipSet_ = false;
};
