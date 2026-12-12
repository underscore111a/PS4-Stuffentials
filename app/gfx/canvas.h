// PS4 Stuffentials - software compositor (antialiased 2D canvas).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace stf {

struct Rect {
  float x = 0, y = 0, w = 0, h = 0;

  Rect() = default;
  Rect(float x_, float y_, float w_, float h_) : x(x_), y(y_), w(w_), h(h_) {}

  float right() const { return x + w; }
  float bottom() const { return y + h; }
  float cx() const { return x + w * 0.5f; }
  float cy() const { return y + h * 0.5f; }
  bool contains(float px, float py) const { return px >= x && py >= y && px < right() && py < bottom(); }
  Rect inset(float d) const { return Rect(x + d, y + d, w - 2 * d, h - 2 * d); }
  Rect inset(float dx, float dy) const { return Rect(x + dx, y + dy, w - 2 * dx, h - 2 * dy); }
  Rect offset(float dx, float dy) const { return Rect(x + dx, y + dy, w, h); }
  Rect intersect(const Rect& o) const;
  bool empty() const { return w <= 0 || h <= 0; }
  Rect snap() const;
};

Rect lerp(const Rect& a, const Rect& b, float t);

struct Color {
  uint8_t r = 0, g = 0, b = 0, a = 255;

  Color() = default;
  Color(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255) : r(r_), g(g_), b(b_), a(a_) {}
  // 0xRRGGBB convenience used by the theme palette.
  explicit Color(uint32_t hex) : r((hex >> 16) & 0xFF), g((hex >> 8) & 0xFF), b(hex & 0xFF), a(255) {}
  Color(uint32_t hex, uint8_t a_) : r((hex >> 16) & 0xFF), g((hex >> 8) & 0xFF), b(hex & 0xFF), a(a_) {}
};

inline Color rgb(uint32_t hex, uint8_t a = 255) {
  return Color((uint8_t)((hex >> 16) & 0xFF), (uint8_t)((hex >> 8) & 0xFF), (uint8_t)(hex & 0xFF), a);
}
inline Color rgba(uint32_t hex, float alpha) {
  float a = alpha < 0 ? 0 : (alpha > 1 ? 1 : alpha);
  return rgb(hex, (uint8_t)(a * 255.0f + 0.5f));
}
inline Color withAlpha(Color c, float alpha) {
  float a = (c.a / 255.0f) * alpha;
  if (a < 0) a = 0;
  if (a > 1) a = 1;
  c.a = (uint8_t)(a * 255.0f + 0.5f);
  return c;
}
inline Color withAlpha255(Color c, int alpha) {
  c.a = (uint8_t)(alpha < 0 ? 0 : (alpha > 255 ? 255 : alpha));
  return c;
}
Color mix(const Color& a, const Color& b, float t);
Color lighten(const Color& c, float amount);
Color darken(const Color& c, float amount);

struct Gradient {
  Color top, bottom;
};

class Canvas {
 public:
  Canvas() = default;
  Canvas(int w, int h) { resize(w, h); }

  void resize(int w, int h);
  int width() const { return w_; }
  int height() const { return h_; }
  uint32_t* pixels() { return px_.data(); }
  const uint32_t* pixels() const { return px_.data(); }
  Rect bounds() const { return Rect(0, 0, (float)w_, (float)h_); }

  void clear(Color c);

  // Clip stack: every subsequent draw is clipped to the intersection.
  void pushClip(const Rect& r, float radius = 0);
  void popClip();
  int clipDepth() const { return (int)clips_.size(); }

  void fillRect(const Rect& r, Color c);
  void fillRoundRect(const Rect& r, float radius, Color c);
  void fillRoundRectV(const Rect& r, float radius, const Gradient& g);
  void fillRoundRectH(const Rect& r, float radius, Color left, Color right);
  void fillCircle(float cx, float cy, float radius, Color c);
  void strokeRoundRect(const Rect& r, float radius, Color c, float width = 1.0f);
  void strokeCircle(float cx, float cy, float radius, Color c, float width = 1.0f);
  void line(float x1, float y1, float x2, float y2, float width, Color c);
  void polyline(const std::vector<float>& points, float width, Color c, bool closed = false);
  void arc(float cx, float cy, float radius, float startRad, float endRad, float width, Color c);
  void fillPolygon(const std::vector<float>& points, Color c);
  void circleShadow(float cx, float cy, float radius, float blur, Color c);
  void shadow(const Rect& r, float radius, float blur, Color c, float dy = 6.0f);
  void glow(const Rect& r, float radius, float spread, Color c);

  // Blur a region in place (frosted-glass backdrops).
  void blurRegion(const Rect& r, int radius);

  // Draws an ARGB8888 image.
  void image(const uint32_t* pixels, int iw, int ih, const Rect& dst, float radius = 0, float alpha = 1.0f,
             bool bilinear = true);
  // Fills with a raw ARGB buffer, respecting clip and optional mask radius.
  void blit(const uint32_t* pixels, int iw, int ih, float dx, float dy, float alpha = 1.0f);

  // Vertical linear gradient over a plain rect.
  void fillRectV(const Rect& r, const Gradient& g);
  // Subtle film grain for large surfaces.
  void grain(const Rect& r, float strength, uint32_t seed);

  // Low level: blend a single pixel (respects clip).
  void blend(int x, int y, Color c, float coverage);

  // Snapshot support for static backdrops.
  void copyFrom(const Canvas& other);
  bool writePng(const std::string& path) const;

  // Pixel read (for tests).
  Color getPixel(int x, int y) const;

 private:
  struct Clip {
    Rect rect;
    float radius;
  };
  float clipCoverage(float x, float y) const;
  void putPixelBlend(int x, int y, Color c, float cov);
  int w_ = 0, h_ = 0;
  std::vector<uint32_t> px_;
  std::vector<Clip> clips_;
};

// Signed distance helpers (exposed for tests).
float sdRoundRect(float px, float py, float cx, float cy, float halfW, float halfH, float radius);
float sdSegment(float px, float py, float ax, float ay, float bx, float by);

// Smooth 1px antialias band from a signed distance (negative inside).
inline float coverageFromDistance(float d) {
  float c = 0.5f - d;
  return c < 0 ? 0 : (c > 1 ? 1 : c);
}

}  // namespace stf
