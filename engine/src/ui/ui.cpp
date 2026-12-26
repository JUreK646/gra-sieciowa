#include "ui/ui.h"
#include "core/audio.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include "core/window.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb_truetype.h>
#define NANOSVG_IMPLEMENTATION
#include <nanosvg.h>
#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvgrast.h>

static const char* FONT_FILES[] = {"Inter-Regular.ttf", "Inter-Medium.ttf", "Inter-SemiBold.ttf", "Inter-Bold.ttf", "InterDisplay-Bold.ttf"};
static const std::vector<float> FONT_SIZES[] = {
    {12, 13, 14, 16}, {12, 13, 14, 16, 18}, {11, 12, 13, 14, 16, 18, 22}, {13, 14, 16, 20, 24, 28, 34}, {40, 64}};

static const char* ICON_FILES[] = {
    "play", "pause", "fast-forward", "chevrons-right", "user", "footprints", "map", "settings", "log-out", "save",
    "folder-open", "info", "radio-tower", "antenna", "wifi", "signal", "building", "trees", "house", "route", "mountain",
    "layers", "chart-column", "wallet", "calendar", "clock", "menu", "x", "volume-2", "monitor", "mouse-pointer-2",
    "move-3d", "rotate-3d", "zoom-in", "compass", "users", "coins", "gauge", "landmark", "tree-pine",
    "shovel", "hand", "server", "door-open"};
static_assert(sizeof(ICON_FILES) / sizeof(ICON_FILES[0]) == size_t(Icon::Count), "liczba ikon");

static uint32_t nextCodepoint(const std::string& s, size_t& i) {
  uint8_t c = uint8_t(s[i++]);
  if (c < 0x80) return c;
  int n = (c >= 0xF0) ? 3 : (c >= 0xE0) ? 2 : 1;
  uint32_t cp = c & (0x3F >> n);
  for (int k = 0; k < n && i < s.size(); k++) cp = (cp << 6) | (uint8_t(s[i++]) & 0x3F);
  return cp;
}

// ------------------------------------------------------------------ inicjalizacja

bool UI::init() {
  shader_.load("ui.vert", "ui.frag");
  glCreateVertexArrays(1, &vao_);
  glCreateBuffers(1, &vbo_);
  glVertexArrayVertexBuffer(vao_, 0, vbo_, 0, sizeof(Vtx));
  const int comps[] = {2, 2, 4, 4, 4, 4};
  size_t off = 0;
  for (int i = 0; i < 6; i++) {
    glEnableVertexArrayAttrib(vao_, i);
    glVertexArrayAttribFormat(vao_, i, comps[i], GL_FLOAT, GL_FALSE, GLuint(off));
    glVertexArrayAttribBinding(vao_, i, 0);
    off += comps[i] * 4;
  }
  for (int f = 0; f < int(Font::Count); f++) {
    if (!core::readBinary(core::asset(std::string("fonts/") + FONT_FILES[f]), fonts_[f].ttf))
      core::fatal("Brak czcionki %s", FONT_FILES[f]);
  }
  return loadIcons();
}

void UI::bakeFonts() {
  bakedScale_ = scale;
  int A = fontAtlas_ = scale > 0.85f ? 4096 : 2048;
  std::vector<uint8_t> atlas(size_t(A) * A, 0);
  stbtt_pack_context pc;
  stbtt_PackBegin(&pc, atlas.data(), A, A, 0, 1, nullptr);
  struct R { int first, count; };
  const R ranges[] = {{32, 95}, {160, 224}, {8211, 20}, {8364, 1}, {8594, 1}, {8722, 1}, {8805, 1}, {9650, 1}, {9660, 1}, {9888, 1}};
  for (int f = 0; f < int(Font::Count); f++) {
    auto& fd = fonts_[f];
    fd.sizes.clear();
    stbtt_fontinfo info;
    stbtt_InitFont(&info, fd.ttf.data(), 0);
    for (float base : FONT_SIZES[f]) {
      float px = std::round(base * scale);
      FontSize fs;
      fs.px = base;
      int over = px < 22 ? 2 : 1;
      stbtt_PackSetOversampling(&pc, over, over);
      for (auto& r : ranges) {
        std::vector<stbtt_packedchar> pcs(r.count);
        stbtt_pack_range pr{};
        pr.font_size = px;
        pr.first_unicode_codepoint_in_range = r.first;
        pr.num_chars = r.count;
        pr.chardata_for_range = pcs.data();
        if (!stbtt_PackFontRanges(&pc, fd.ttf.data(), 0, &pr, 1)) LOG("Atlas czcionek pełny (%s %.0f)", FONT_FILES[f], px);
        for (int k = 0; k < r.count; k++) {
          float x = 0, y = 0;
          stbtt_aligned_quad q;
          stbtt_GetPackedQuad(pcs.data(), A, A, k, &x, &y, &q, 0);
          fs.glyphs[uint32_t(r.first + k)] = {q.x0, q.y0, q.x1, q.y1, q.s0, q.t0, q.s1, q.t1, pcs[k].xadvance};
        }
      }
      int asc, desc, gap;
      stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
      float sc = stbtt_ScaleForPixelHeight(&info, px);
      fs.ascent = asc * sc;
      fs.descent = desc * sc;
      fs.lineGap = gap * sc;
      fd.sizes.push_back(std::move(fs));
    }
  }
  stbtt_PackEnd(&pc);
  if (fontTex_) glDeleteTextures(1, &fontTex_);
  glCreateTextures(GL_TEXTURE_2D, 1, &fontTex_);
  glTextureStorage2D(fontTex_, 1, GL_R8, A, A);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(fontTex_, 0, 0, 0, A, A, GL_RED, GL_UNSIGNED_BYTE, atlas.data());
  glTextureParameteri(fontTex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTextureParameteri(fontTex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  LOG("Czcionki: atlas %dx%d, skala UI %.2f", A, A, scale);
}

bool UI::loadIcons() {
  const int S = 96, COLS = 8;
  int n = int(Icon::Count);
  int rows = (n + COLS - 1) / COLS;
  std::vector<uint8_t> atlas(size_t(S) * COLS * S * rows, 0);
  NSVGrasterizer* rast = nsvgCreateRasterizer();
  std::vector<uint8_t> rgba(size_t(S) * S * 4);
  for (int i = 0; i < n; i++) {
    std::string svg;
    if (!core::readFile(core::asset(std::string("icons/") + ICON_FILES[i] + ".svg"), svg)) {
      LOG("Brak ikony %s", ICON_FILES[i]);
      continue;
    }
    for (size_t p; (p = svg.find("currentColor")) != std::string::npos;) svg.replace(p, 12, "#ffffff");
    NSVGimage* img = nsvgParse(svg.data(), "px", 96);
    if (!img) continue;
    std::fill(rgba.begin(), rgba.end(), 0);
    float sc = float(S - 8) / 24.f;
    nsvgRasterize(rast, img, 4, 4, sc, rgba.data(), S, S, S * 4);
    nsvgDelete(img);
    int cx = (i % COLS) * S, cy = (i / COLS) * S;
    for (int y = 0; y < S; y++)
      for (int x = 0; x < S; x++) atlas[size_t(cy + y) * S * COLS + cx + x] = rgba[(size_t(y) * S + x) * 4 + 3];
    iconUV_[i] = vec4(float(cx) / (S * COLS), float(cy) / (S * rows), float(cx + S) / (S * COLS), float(cy + S) / (S * rows));
  }
  nsvgDeleteRasterizer(rast);
  glCreateTextures(GL_TEXTURE_2D, 1, &iconTex_);
  int W = S * COLS, H = S * rows;
  int levels = 1 + int(std::floor(std::log2(std::max(W, H))));
  glTextureStorage2D(iconTex_, levels, GL_R8, W, H);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(iconTex_, 0, 0, 0, W, H, GL_RED, GL_UNSIGNED_BYTE, atlas.data());
  glGenerateTextureMipmap(iconTex_);
  glTextureParameteri(iconTex_, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
  glTextureParameteri(iconTex_, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  return true;
}

// ------------------------------------------------------------------ klatka

void UI::begin(Window& win, GLuint sceneTex, float dt) {
  size = vec2(float(win.width()), float(win.height()));
  float newScale = std::clamp(size.y / 1080.f, 0.75f, 2.5f);
  if (std::abs(newScale - bakedScale_) > 0.05f) {
    scale = newScale;
    bakeFonts();
  }
  mouse = win.cursorCaptured() ? vec2(-1e5f) : win.mouse();
  mouseDown = win.mouseDown(0);
  clicked = win.mousePressed(0);
  released = win.mouseReleased(0);
  sceneTex_ = sceneTex;
  dt_ = dt;
  time += dt;
  verts_.clear();
  batches_.clear();
  wantMouse = false;
  tooltipSet_ = false;
}

void UI::pushBatch(GLuint tex) {
  int n = int(verts_.size());
  if (batches_.empty() || batches_.back().tex != tex) batches_.push_back({tex, n, 0});
}

void UI::quad(Rect r, vec4 uv, vec4 color, vec4 params, vec4 color2, vec4 localRect) {
  // localRect: (szerokość/2, wysokość/2) lub dla tekstu nieużywane
  float hw = r.w / 2, hh = r.h / 2;
  // margines na antyaliasing/miękki cień
  float m = params.z == 5 ? params.w * 2 : 1.0f;
  if (params.z == 1 || params.z == 2) m = 0;
  Rect e{r.x - m, r.y - m, r.w + 2 * m, r.h + 2 * m};
  auto v = [&](float px, float py, float u, float vv) {
    Vtx x;
    x.pos = vec2(px, py);
    x.uv = vec2(u, vv);
    x.color = color;
    x.rect = vec4(px - (r.x + hw), py - (r.y + hh), hw, hh);
    x.params = params;
    x.color2 = color2;
    verts_.push_back(x);
  };
  float u0 = uv.x, v0 = uv.y, u1 = uv.z, v1 = uv.w;
  if (m > 0) {
    // rozszerzone UV nieużywane dla kształtów
    u0 = v0 = 0;
    u1 = v1 = 1;
  }
  v(e.x, e.y, u0, v0);
  v(e.x + e.w, e.y, u1, v0);
  v(e.x + e.w, e.y + e.h, u1, v1);
  v(e.x, e.y, u0, v0);
  v(e.x + e.w, e.y + e.h, u1, v1);
  v(e.x, e.y + e.h, u0, v1);
  batches_.back().count += 6;
  (void)localRect;
}

void UI::rect(Rect r, vec4 color, float radius, float border, vec4 borderColor) {
  pushBatch(0);
  quad(r, vec4(0, 0, 1, 1), color, vec4(radius, border, 0, 0), borderColor, vec4(0));
}

void UI::gradient(Rect r, vec4 top, vec4 bottom, float radius) {
  pushBatch(0);
  quad(r, vec4(0, 0, 1, 1), top, vec4(radius, 0, 0, -1), bottom, vec4(0));
}

void UI::shadow(Rect r, float radius, float soft, vec4 color) {
  pushBatch(0);
  quad(r, vec4(0, 0, 1, 1), color, vec4(radius, 0, 5, soft), vec4(0), vec4(0));
}

void UI::glass(Rect r, float radius, vec4 tintTop, vec4 tintBottom) {
  shadow(Rect{r.x, r.y + s(6), r.w, r.h}, radius, s(18), vec4(0, 0, 0, 0.35f));
  pushBatch(0);
  quad(r, vec4(0, 0, 1, 1), tintTop, vec4(radius, 0, 3, 0), tintBottom, vec4(0));
  rect(r, vec4(0), radius, 1.0f, theme::line);
}

void UI::icon(Rect r, Icon ic, vec4 color) {
  pushBatch(0);
  quad(r, iconUV_[int(ic)], color, vec4(0, 0, 2, 0), vec4(0), vec4(0));
}

void UI::image(Rect r, GLuint tex, vec4 color, vec4 uv, float radius) {
  pushBatch(tex);
  // obraz z zaokrągleniem: UV muszą obejmować prostokąt bez marginesu -> margines 1px pomijalny
  float hw = r.w / 2, hh = r.h / 2;
  auto v = [&](float px, float py, float u, float vv) {
    Vtx x;
    x.pos = vec2(px, py);
    x.uv = vec2(u, vv);
    x.color = color;
    x.rect = vec4(px - (r.x + hw), py - (r.y + hh), hw, hh);
    x.params = vec4(radius, 0, 4, 0);
    x.color2 = vec4(0);
    verts_.push_back(x);
  };
  v(r.x, r.y, uv.x, uv.y);
  v(r.x + r.w, r.y, uv.z, uv.y);
  v(r.x + r.w, r.y + r.h, uv.z, uv.w);
  v(r.x, r.y, uv.x, uv.y);
  v(r.x + r.w, r.y + r.h, uv.z, uv.w);
  v(r.x, r.y + r.h, uv.x, uv.w);
  batches_.back().count += 6;
}

const UI::FontSize& UI::fontSize(Font f, float px) {
  auto& sizes = fonts_[int(f)].sizes;
  const FontSize* best = &sizes[0];
  for (auto& fs : sizes)
    if (std::abs(fs.px - px) < std::abs(best->px - px)) best = &fs;
  return *best;
}

float UI::lineHeight(Font f, float px) {
  const FontSize& fs = fontSize(f, px);
  return (fs.ascent - fs.descent) * (px / fs.px);
}

vec2 UI::measure(const std::string& str, Font f, float px) {
  const FontSize& fs = fontSize(f, px);
  float k = px / fs.px, w = 0;
  for (size_t i = 0; i < str.size();) {
    uint32_t cp = nextCodepoint(str, i);
    auto it = fs.glyphs.find(cp);
    if (it != fs.glyphs.end()) w += it->second.adv * k;
  }
  return vec2(w, (fs.ascent - fs.descent) * k);
}

vec2 UI::text(vec2 pos, const std::string& str, Font f, float px, vec4 color, Align a) {
  const FontSize& fs = fontSize(f, px);
  float k = px / fs.px;
  vec2 m = measure(str, f, px);
  float x = pos.x;
  if (a == Align::Center) x -= m.x / 2;
  else if (a == Align::Right) x -= m.x;
  x = std::round(x);
  float base = std::round(pos.y + fs.ascent * k);
  pushBatch(0);
  for (size_t i = 0; i < str.size();) {
    uint32_t cp = nextCodepoint(str, i);
    auto it = fs.glyphs.find(cp);
    if (it == fs.glyphs.end()) continue;
    const Glyph& g = it->second;
    if (g.x1 > g.x0) {
      Rect r{x + g.x0 * k, base + g.y0 * k, (g.x1 - g.x0) * k, (g.y1 - g.y0) * k};
      quad(r, vec4(g.u0, g.v0, g.u1, g.v1), color, vec4(0, 0, 1, 0), vec4(0), vec4(0));
    }
    x += g.adv * k;
  }
  return m;
}

void UI::textShadowed(vec2 pos, const std::string& s_, Font f, float px, vec4 color, Align a) {
  text(pos + vec2(0, s(1.5f)), s_, f, px, vec4(0, 0, 0, 0.55f * color.a), a);
  text(pos, s_, f, px, color, a);
}

void UI::separator(float x, float y, float w) { rect(Rect{x, y, w, 1}, theme::line); }

// ------------------------------------------------------------------ widżety

float UI::anim(const std::string& id, float target, float speed) {
  auto it = anims_.find(id);
  if (it == anims_.end()) it = anims_.emplace(id, target).first;
  it->second += (target - it->second) * (1 - std::exp(-speed * dt_));
  return it->second;
}

bool UI::button(const std::string& id, Rect r, const std::string& label, Icon ic, bool primary, bool enabled) {
  bool hov = enabled && hovered(r);
  if (hov) wantMouse = true;
  float h = anim(id + "#h", hov ? 1.f : 0.f);
  float p = anim(id + "#p", hov && mouseDown ? 1.f : 0.f, 25);
  Rect rr = r.inset(p * s(1));
  float rad = s(8);
  if (primary) {
    vec4 top = glm::mix(vec4(1.0f, 0.76f, 0.30f, 1), vec4(1.0f, 0.82f, 0.42f, 1), h);
    vec4 bot = glm::mix(vec4(0.95f, 0.58f, 0.16f, 1), vec4(1.0f, 0.66f, 0.24f, 1), h);
    shadow(Rect{rr.x, rr.y + s(4), rr.w, rr.h}, rad, s(10), vec4(0.95f, 0.55f, 0.1f, 0.25f + 0.2f * h));
    gradient(rr, top, bot, rad);
  } else {
    rect(rr, vec4(1, 1, 1, 0.05f + 0.07f * h), rad, 1, vec4(1, 1, 1, 0.10f + 0.12f * h));
  }
  vec4 tc = primary ? vec4(0.10f, 0.07f, 0.02f, 1) : (enabled ? theme::text : theme::textFaint);
  float isz = s(18);
  vec2 ts = measure(label, Font::SemiBold, 15);
  float total = isz + s(10) + ts.x;
  float x = rr.x + (rr.w - total) / 2;
  icon(Rect{x, rr.y + (rr.h - isz) / 2, isz, isz}, ic, tc);
  text(vec2(x + isz + s(10), rr.y + (rr.h - ts.y) / 2), label, Font::SemiBold, 15, tc);
  if (hov && clicked) audio::play("ui_click", 0.5f);
  return hov && clicked;
}

bool UI::menuButton(const std::string& id, Rect r, const std::string& label, Icon ic, bool primary, bool enabled, const std::string& hint) {
  bool hov = enabled && hovered(r);
  if (hov) wantMouse = true;
  float h = anim(id + "#h", hov ? 1.f : 0.f, 12);
  float rad = s(10);
  Rect rr{r.x + h * s(6), r.y, r.w - h * s(6), r.h};
  if (primary) {
    shadow(Rect{rr.x, rr.y + s(6), rr.w, rr.h}, rad, s(14), vec4(0.95f, 0.55f, 0.1f, 0.22f + 0.2f * h));
    gradient(rr, glm::mix(vec4(1.0f, 0.75f, 0.30f, 1), vec4(1.0f, 0.82f, 0.45f, 1), h),
             glm::mix(vec4(0.93f, 0.55f, 0.15f, 1), vec4(1.0f, 0.64f, 0.24f, 1), h), rad);
  } else {
    rect(rr, vec4(1, 1, 1, 0.04f + 0.08f * h), rad, 1, vec4(1, 1, 1, 0.08f + 0.14f * h));
    // akcent po lewej przy najechaniu
    rect(Rect{rr.x, rr.y + s(12), s(3), rr.h - s(24)}, vec4(theme::accent.r, theme::accent.g, theme::accent.b, h), s(2));
  }
  vec4 tc = primary ? vec4(0.12f, 0.08f, 0.02f, 1) : (enabled ? theme::text : theme::textFaint);
  vec4 ic_c = primary ? tc : (enabled ? glm::mix(theme::textDim, theme::accent, h) : theme::textFaint);
  float isz = s(22);
  icon(Rect{rr.x + s(20), rr.y + (rr.h - isz) / 2, isz, isz}, ic, ic_c);
  float ty = rr.y + (rr.h - lineHeight(Font::SemiBold, 18)) / 2;
  if (!hint.empty()) ty -= s(8);
  text(vec2(rr.x + s(58), ty), label, Font::SemiBold, 18, tc);
  if (!hint.empty())
    text(vec2(rr.x + s(58), ty + s(23)), hint, Font::Regular, 13, primary ? vec4(0.2f, 0.13f, 0.04f, 0.8f) : theme::textDim);
  // strzałka
  icon(Rect{rr.x + rr.w - s(36), rr.y + (rr.h - s(16)) / 2, s(16), s(16)}, Icon::ChevronsRight,
       vec4(tc.r, tc.g, tc.b, primary ? 0.7f : 0.25f + 0.5f * h));
  if (hov && clicked) audio::play("ui_click", 0.5f);
  return hov && clicked;
}

bool UI::iconButton(const std::string& id, Rect r, Icon ic, bool active, const std::string& tip) {
  bool hov = hovered(r);
  if (hov) wantMouse = true;
  float h = anim(id + "#h", hov ? 1.f : 0.f);
  float a = anim(id + "#a", active ? 1.f : 0.f);
  vec4 bg = glm::mix(vec4(1, 1, 1, 0.0f + 0.08f * h), vec4(theme::accent.r, theme::accent.g, theme::accent.b, 0.95f), a);
  rect(r, bg, s(8));
  float isz = std::min(r.w, r.h) * 0.52f;
  vec4 c = glm::mix(glm::mix(theme::textDim, theme::text, h), vec4(0.1f, 0.07f, 0.02f, 1), a);
  icon(Rect{r.x + (r.w - isz) / 2, r.y + (r.h - isz) / 2, isz, isz}, ic, c);
  if (hov && !tip.empty()) tooltip(tip);
  if (hov && clicked) audio::play("ui_click", 0.5f);
  return hov && clicked;
}

bool UI::slider(const std::string& id, Rect r, float& value, float mn, float mx, const char* fmt) {
  bool hov = hovered(r);
  if (hov) wantMouse = true;
  std::string key = id + "#drag";
  auto it = anims_.find(key);
  bool drag = it != anims_.end() && it->second > 0.5f;
  if (hov && clicked) drag = true;
  if (!mouseDown) drag = false;
  anims_[key] = drag ? 1.f : 0.f;
  float trackX = r.x, trackW = r.w - s(64);
  bool changed = false;
  if (drag) {
    float t = std::clamp((mouse.x - trackX) / trackW, 0.f, 1.f);
    float nv = mn + t * (mx - mn);
    changed = nv != value;
    value = nv;
  }
  float t = (value - mn) / (mx - mn);
  float cy = r.y + r.h / 2;
  rect(Rect{trackX, cy - s(2), trackW, s(4)}, vec4(1, 1, 1, 0.12f), s(2));
  rect(Rect{trackX, cy - s(2), trackW * t, s(4)}, theme::accent, s(2));
  float h = anim(id + "#h", hov || drag ? 1.f : 0.f);
  float kr = s(7) + h * s(2);
  shadow(Rect{trackX + trackW * t - kr, cy - kr + s(2), kr * 2, kr * 2}, kr, s(4), vec4(0, 0, 0, 0.5f));
  rect(Rect{trackX + trackW * t - kr, cy - kr, kr * 2, kr * 2}, vec4(1), kr);
  char buf[64];
  std::snprintf(buf, sizeof(buf), fmt, value);
  text(vec2(r.x + r.w, cy - lineHeight(Font::Medium, 14) / 2), buf, Font::Medium, 14, theme::textDim, Align::Right);
  return changed;
}

bool UI::toggle(const std::string& id, Rect r, bool& value) {
  bool hov = hovered(r);
  if (hov) wantMouse = true;
  bool changed = false;
  if (hov && clicked) {
    value = !value;
    changed = true;
  }
  float a = anim(id, value ? 1.f : 0.f, 16);
  Rect tr{r.x + r.w - s(44), r.y + (r.h - s(24)) / 2, s(44), s(24)};
  rect(tr, glm::mix(vec4(1, 1, 1, 0.14f), theme::accent, a), s(12));
  float kx = tr.x + s(3) + a * s(20);
  rect(Rect{kx, tr.y + s(3), s(18), s(18)}, vec4(1), s(9));
  return changed;
}

bool UI::segmented(const std::string& id, Rect r, const std::vector<std::string>& opts, int& cur) {
  rect(r, vec4(1, 1, 1, 0.06f), s(8), 1, theme::line);
  float w = r.w / opts.size();
  float sel = anim(id, float(cur), 18);
  rect(Rect{r.x + s(3) + sel * w, r.y + s(3), w - s(6), r.h - s(6)}, vec4(1, 1, 1, 0.16f), s(6));
  bool changed = false;
  for (size_t i = 0; i < opts.size(); i++) {
    Rect c{r.x + i * w, r.y, w, r.h};
    bool hov = hovered(c);
    if (hov) wantMouse = true;
    if (hov && clicked && int(i) != cur) {
      cur = int(i);
      changed = true;
    }
    vec4 tc = int(i) == cur ? theme::text : (hov ? theme::text : theme::textDim);
    text(vec2(c.x + c.w / 2, c.y + (c.h - lineHeight(Font::Medium, 14)) / 2), opts[i], Font::Medium, 14, tc, Align::Center);
  }
  return changed;
}

void UI::tooltip(const std::string& t) {
  tooltip_ = t;
  tooltipSet_ = true;
}

// ------------------------------------------------------------------ rysowanie

void UI::end() {
  if (tooltipSet_) {
    vec2 m = measure(tooltip_, Font::Medium, 13);
    Rect r{mouse.x + s(14), mouse.y + s(18), m.x + s(20), m.y + s(12)};
    if (r.x + r.w > size.x) r.x = size.x - r.w - s(4);
    shadow(r, s(6), s(8), vec4(0, 0, 0, 0.4f));
    rect(r, vec4(0.08f, 0.1f, 0.13f, 0.96f), s(6), 1, theme::line);
    text(vec2(r.x + s(10), r.y + s(6)), tooltip_, Font::Medium, 13, theme::text);
  }
  if (verts_.empty()) return;
  glNamedBufferData(vbo_, GLsizeiptr(verts_.size() * sizeof(Vtx)), verts_.data(), GL_STREAM_DRAW);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, int(size.x), int(size.y));
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  shader_.use();
  shader_.set("uScreen", size);
  shader_.set("uSceneLod", 4.5f);
  glBindVertexArray(vao_);
  glBindTextureUnit(0, fontTex_);
  glBindTextureUnit(1, iconTex_);
  glBindTextureUnit(2, sceneTex_);
  for (auto& b : batches_) {
    if (!b.count) continue;
    if (b.tex) glBindTextureUnit(3, b.tex);
    glDrawArrays(GL_TRIANGLES, b.first, b.count);
  }
  glDisable(GL_BLEND);
}
