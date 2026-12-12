// PS4 Stuffentials - software compositor (antialiased 2D canvas).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gfx/canvas.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO_FALLBACKS
#include "stb_image_write.h"

namespace stf {

Rect Rect::intersect(const Rect& o) const {
  float x0 = std::max(x, o.x), y0 = std::max(y, o.y);
  float x1 = std::min(right(), o.right()), y1 = std::min(bottom(), o.bottom());
  if (x1 <= x0 || y1 <= y0) return Rect(x0, y0, 0, 0);
  return Rect(x0, y0, x1 - x0, y1 - y0);
}

Rect Rect::snap() const {
  float x0 = std::floor(x + 0.5f), y0 = std::floor(y + 0.5f);
  float x1 = std::floor(right() + 0.5f), y1 = std::floor(bottom() + 0.5f);
  return Rect(x0, y0, x1 - x0, y1 - y0);
}

Rect lerp(const Rect& a, const Rect& b, float t) {
  return Rect(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t, a.h + (b.h - a.h) * t);
}

Color mix(const Color& a, const Color& b, float t) {
  if (t <= 0) return a;
  if (t >= 1) return b;
  auto ch = [&](uint8_t x, uint8_t y) { return (uint8_t)(x + (y - x) * t + 0.5f); };
  return Color(ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), ch(a.a, b.a));
}

Color lighten(const Color& c, float amount) { return mix(c, Color(255, 255, 255, c.a), amount); }
Color darken(const Color& c, float amount) { return mix(c, Color(0, 0, 0, c.a), amount); }

float sdRoundRect(float px, float py, float cx, float cy, float hw, float hh, float r) {
  if (r > hw) r = hw;
  if (r > hh) r = hh;
  if (r < 0) r = 0;
  float qx = std::fabs(px - cx) - (hw - r);
  float qy = std::fabs(py - cy) - (hh - r);
  float ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0;
  float outside = std::sqrt(ax * ax + ay * ay);
  float inside = std::min(std::max(qx, qy), 0.0f);
  return outside + inside - r;
}

float sdSegment(float px, float py, float ax, float ay, float bx, float by) {
  float pax = px - ax, pay = py - ay;
  float bax = bx - ax, bay = by - ay;
  float h = (pax * bax + pay * bay) / (bax * bax + bay * bay + 1e-6f);
  h = h < 0 ? 0 : (h > 1 ? 1 : h);
  float dx = pax - bax * h, dy = pay - bay * h;
  return std::sqrt(dx * dx + dy * dy);
}

void Canvas::resize(int w, int h) {
  w_ = w;
  h_ = h;
  px_.assign((size_t)w * (size_t)h, 0xFF000000u);
  clips_.clear();
}

void Canvas::clear(Color c) {
  uint32_t v = ((uint32_t)c.a << 24) | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
  std::fill(px_.begin(), px_.end(), v);
  clips_.clear();
}

void Canvas::pushClip(const Rect& r, float radius) {
  Rect rr = r;
  if (!clips_.empty()) rr = rr.intersect(clips_.back().rect);
  clips_.push_back({rr, radius});
}

void Canvas::popClip() {
  if (!clips_.empty()) clips_.pop_back();
}

float Canvas::clipCoverage(float x, float y) const {
  if (clips_.empty()) return 1.0f;
  const Clip& c = clips_.back();
  if (x < c.rect.x || y < c.rect.y || x >= c.rect.right() || y >= c.rect.bottom()) return 0.0f;
  if (c.radius <= 0.01f) return 1.0f;
  float d = sdRoundRect(x + 0.5f, y + 0.5f, c.rect.cx(), c.rect.cy(), c.rect.w * 0.5f, c.rect.h * 0.5f,
                        c.radius);
  return coverageFromDistance(d);
}

void Canvas::putPixelBlend(int x, int y, Color c, float cov) {
  if (cov <= 0.0f) return;
  uint32_t dst = px_[(size_t)y * (size_t)w_ + (size_t)x];
  float sa = (c.a / 255.0f) * cov;
  if (sa <= 0.0f) return;
  if (sa >= 1.0f) {
    px_[(size_t)y * (size_t)w_ + (size_t)x] = ((uint32_t)255 << 24) | ((uint32_t)c.r << 16) |
                                             ((uint32_t)c.g << 8) | c.b;
    return;
  }
  float dr = (float)((dst >> 16) & 0xFF), dg = (float)((dst >> 8) & 0xFF), db = (float)(dst & 0xFF);
  float r = c.r * sa + dr * (1 - sa);
  float g = c.g * sa + dg * (1 - sa);
  float b = c.b * sa + db * (1 - sa);
  px_[(size_t)y * (size_t)w_ + (size_t)x] =
      0xFF000000u | ((uint32_t)(r + 0.5f) << 16) | ((uint32_t)(g + 0.5f) << 8) | (uint32_t)(b + 0.5f);
}

void Canvas::blend(int x, int y, Color c, float coverage) {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
  putPixelBlend(x, y, c, coverage * clipCoverage((float)x, (float)y));
}

void Canvas::fillRect(const Rect& r, Color c) {
  if (c.a == 0 || r.empty()) return;
  Rect b = r.intersect(bounds());
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      // Rect edges are exact: coverage from distance to the rect.
      float cov = 1.0f;
      if (r.w < 1.0f || r.h < 1.0f) {
        float dx = std::min((float)x + 0.5f - r.x, r.right() - ((float)x + 0.5f));
        float dy = std::min((float)y + 0.5f - r.y, r.bottom() - ((float)y + 0.5f));
        cov = std::max(0.0f, std::min(1.0f, std::min(dx, dy) + 0.5f));
      }
      putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::fillRectV(const Rect& r, const Gradient& g) {
  Rect b = r.intersect(bounds());
  if (b.empty()) return;
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  float inv = 1.0f / std::max(1.0f, r.h);
  for (int y = y0; y < y1; y++) {
    float t = ((float)y + 0.5f - r.y) * inv;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    Color c = mix(g.top, g.bottom, t);
    for (int x = x0; x < x1; x++) putPixelBlend(x, y, c, clipCoverage((float)x, (float)y));
  }
}

void Canvas::fillRoundRect(const Rect& r, float radius, Color c) {
  if (c.a == 0 || r.empty()) return;
  Rect b = Rect(r.x - 1, r.y - 1, r.w + 2, r.h + 2).intersect(bounds());
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      float d = sdRoundRect((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, radius);
      float cov = coverageFromDistance(d);
      if (cov > 0) putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::fillRoundRectV(const Rect& r, float radius, const Gradient& g) {
  Rect b = Rect(r.x - 1, r.y - 1, r.w + 2, r.h + 2).intersect(bounds());
  if (b.empty()) return;
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
  float inv = 1.0f / std::max(1.0f, r.h);
  for (int y = y0; y < y1; y++) {
    float t = ((float)y - r.y) * inv;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    Color c = mix(g.top, g.bottom, t);
    for (int x = x0; x < x1; x++) {
      float d = sdRoundRect((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, radius);
      float cov = coverageFromDistance(d);
      if (cov > 0) putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::fillRoundRectH(const Rect& r, float radius, Color left, Color right) {
  Rect b = Rect(r.x - 1, r.y - 1, r.w + 2, r.h + 2).intersect(bounds());
  if (b.empty()) return;
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
  float inv = 1.0f / std::max(1.0f, r.w);
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      float t = ((float)x - r.x) * inv;
      t = t < 0 ? 0 : (t > 1 ? 1 : t);
      Color c = mix(left, right, t);
      float d = sdRoundRect((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, radius);
      float cov = coverageFromDistance(d);
      if (cov > 0) putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::fillCircle(float cx, float cy, float radius, Color c) {
  Rect b = Rect(cx - radius - 1, cy - radius - 1, radius * 2 + 2, radius * 2 + 2).intersect(bounds());
  if (b.empty()) return;
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
      float d = std::sqrt(dx * dx + dy * dy) - radius;
      float cov = coverageFromDistance(d);
      if (cov > 0) putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::strokeRoundRect(const Rect& r, float radius, Color c, float width) {
  Rect b = Rect(r.x - width - 1, r.y - width - 1, r.w + 2 * width + 2, r.h + 2 * width + 2).intersect(bounds());
  if (b.empty()) return;
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      float d = sdRoundRect((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, radius);
      float dist = std::fabs(d) - width * 0.5f;
      float cov = coverageFromDistance(dist);
      if (cov > 0) putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::strokeCircle(float cx, float cy, float radius, Color c, float width) {
  float outer = radius + width + 1;
  Rect b = Rect(cx - outer, cy - outer, outer * 2, outer * 2).intersect(bounds());
  if (b.empty()) return;
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
      float d = std::fabs(std::sqrt(dx * dx + dy * dy) - radius) - width * 0.5f;
      float cov = coverageFromDistance(d);
      if (cov > 0) putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::line(float x1, float y1, float x2, float y2, float width, Color c) {
  float hw = width * 0.5f;
  Rect b = Rect(std::min(x1, x2) - hw - 1, std::min(y1, y2) - hw - 1, std::fabs(x2 - x1) + width + 2,
                std::fabs(y2 - y1) + width + 2)
               .intersect(bounds());
  if (b.empty()) return;
  int ix0 = (int)std::floor(b.x), iy0 = (int)std::floor(b.y);
  int ix1 = (int)std::ceil(b.right()), iy1 = (int)std::ceil(b.bottom());
  for (int y = iy0; y < iy1; y++) {
    for (int x = ix0; x < ix1; x++) {
      float d = sdSegment((float)x + 0.5f, (float)y + 0.5f, x1, y1, x2, y2) - hw;
      float cov = coverageFromDistance(d);
      if (cov > 0) putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::polyline(const std::vector<float>& pts, float width, Color c, bool closed) {
  if (pts.size() < 4) return;
  for (size_t i = 0; i + 3 < pts.size(); i += 2) {
    line(pts[i], pts[i + 1], pts[i + 2], pts[i + 3], width, c);
  }
  if (closed && pts.size() >= 4) {
    line(pts[pts.size() - 2], pts[pts.size() - 1], pts[0], pts[1], width, c);
  }
}

void Canvas::arc(float cx, float cy, float radius, float startRad, float endRad, float width, Color c) {
  int steps = (int)std::max(8.0f, std::fabs(endRad - startRad) * radius * 0.5f);
  if (steps > 220) steps = 220;
  std::vector<float> pts;
  pts.reserve((size_t)steps * 2 + 2);
  for (int i = 0; i <= steps; i++) {
    float t = startRad + (endRad - startRad) * ((float)i / (float)steps);
    pts.push_back(cx + std::cos(t) * radius);
    pts.push_back(cy + std::sin(t) * radius);
  }
  polyline(pts, width, c, false);
}

void Canvas::fillPolygon(const std::vector<float>& points, Color c) {
  if (points.size() < 6) return;
  float minx = points[0], maxx = points[0], miny = points[1], maxy = points[1];
  for (size_t i = 0; i + 1 < points.size(); i += 2) {
    minx = std::min(minx, points[i]);
    maxx = std::max(maxx, points[i]);
    miny = std::min(miny, points[i + 1]);
    maxy = std::max(maxy, points[i + 1]);
  }
  Rect b = Rect(minx, miny, maxx - minx, maxy - miny).intersect(bounds());
  if (b.empty()) return;
  // 4x vertical supersampling for smooth curves.
  const int SS = 4;
  for (int y = (int)std::floor(b.y); y < (int)std::ceil(b.bottom()); y++) {
    for (int x = (int)std::floor(b.x); x < (int)std::ceil(b.right()); x++) {
      int inside = 0;
      for (int s = 0; s < SS; s++) {
        float sy = (float)y + ((float)s + 0.5f) / SS;
        int wind = 0;
        for (size_t i = 0; i + 3 < points.size(); i += 2) {
          float y1 = points[i + 1], y2 = points[i + 3];
          float x1 = points[i], x2 = points[i + 2];
          if ((y1 <= sy && y2 > sy) || (y2 <= sy && y1 > sy)) {
            float t = (sy - y1) / (y2 - y1);
            float ix = x1 + t * (x2 - x1);
            if (ix > (float)x + 0.5f) wind++;
          }
        }
        if (wind & 1) inside++;
      }
      if (inside) putPixelBlend(x, y, c, (float)inside / SS * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::circleShadow(float cx, float cy, float radius, float blur, Color c) {
  float ext = radius + blur;
  Rect b = Rect(cx - ext, cy - ext, ext * 2, ext * 2).intersect(bounds());
  if (b.empty()) return;
  for (int y = (int)std::floor(b.y); y < (int)std::ceil(b.bottom()); y++) {
    for (int x = (int)std::floor(b.x); x < (int)std::ceil(b.right()); x++) {
      float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy;
      float d = std::sqrt(dx * dx + dy * dy) - radius;
      float t = 1.0f - d / blur;
      if (t <= 0) continue;
      float cov = t * t * (3 - 2 * t) * (c.a / 255.0f) * 0.6f;
      putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::shadow(const Rect& r, float radius, float blur, Color c, float dy) {
  Rect b = Rect(r.x - blur, r.y - blur + dy, r.w + blur * 2, r.h + blur * 2).intersect(bounds());
  if (b.empty()) return;
  float cx = r.cx(), cy = r.cy() + dy, hw = r.w * 0.5f, hh = r.h * 0.5f;
  for (int y = (int)std::floor(b.y); y < (int)std::ceil(b.bottom()); y++) {
    for (int x = (int)std::floor(b.x); x < (int)std::ceil(b.right()); x++) {
      float d = sdRoundRect((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, radius);
      if (d > blur) continue;
      float t = d <= 0 ? 1.0f : 1.0f - d / blur;
      float cov = t * t * t * (c.a / 255.0f) * 0.55f;
      putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::glow(const Rect& r, float radius, float spread, Color c) {
  Rect b = Rect(r.x - spread, r.y - spread, r.w + spread * 2, r.h + spread * 2).intersect(bounds());
  if (b.empty()) return;
  float cx = r.cx(), cy = r.cy(), hw = r.w * 0.5f, hh = r.h * 0.5f;
  for (int y = (int)std::floor(b.y); y < (int)std::ceil(b.bottom()); y++) {
    for (int x = (int)std::floor(b.x); x < (int)std::ceil(b.right()); x++) {
      float d = sdRoundRect((float)x + 0.5f, (float)y + 0.5f, cx, cy, hw, hh, radius);
      if (d > spread) continue;
      float t = d <= 0 ? 1.0f : 1.0f - d / spread;
      float cov = t * t * (c.a / 255.0f);
      putPixelBlend(x, y, c, cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::blurRegion(const Rect& r, int radius) {
  Rect b = r.intersect(bounds());
  int x0 = (int)b.x, y0 = (int)b.y, x1 = (int)b.right(), y1 = (int)b.bottom();
  if (x1 - x0 < 4 || y1 - y0 < 4 || radius <= 0) return;
  std::vector<uint32_t> tmp((size_t)(x1 - x0) * (size_t)(y1 - y0));
  // Horizontal pass.
  for (int y = y0; y < y1; y++) {
    int sumR = 0, sumG = 0, sumB = 0, count = 0;
    for (int x = x0; x < std::min(x1, x0 + radius); x++) {
      uint32_t p = px_[(size_t)y * w_ + x];
      sumR += (p >> 16) & 0xFF; sumG += (p >> 8) & 0xFF; sumB += p & 0xFF; count++;
    }
    for (int x = x0; x < x1; x++) {
      if (x + radius < x1) {
        uint32_t p = px_[(size_t)y * w_ + x + radius];
        sumR += (p >> 16) & 0xFF; sumG += (p >> 8) & 0xFF; sumB += p & 0xFF; count++;
      }
      if (x - radius - 1 >= x0) {
        uint32_t p = px_[(size_t)y * w_ + x - radius - 1];
        sumR -= (p >> 16) & 0xFF; sumG -= (p >> 8) & 0xFF; sumB -= p & 0xFF; count--;
      }
      uint32_t rr = (uint32_t)(sumR / std::max(1, count));
      uint32_t gg = (uint32_t)(sumG / std::max(1, count));
      uint32_t bb = (uint32_t)(sumB / std::max(1, count));
      tmp[(size_t)(y - y0) * (x1 - x0) + (x - x0)] = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
    }
  }
  // Vertical pass.
  for (int x = x0; x < x1; x++) {
    int sumR = 0, sumG = 0, sumB = 0, count = 0;
    for (int y = y0; y < std::min(y1, y0 + radius); y++) {
      uint32_t p = tmp[(size_t)(y - y0) * (x1 - x0) + (x - x0)];
      sumR += (p >> 16) & 0xFF; sumG += (p >> 8) & 0xFF; sumB += p & 0xFF; count++;
    }
    for (int y = y0; y < y1; y++) {
      if (y + radius < y1) {
        uint32_t p = tmp[(size_t)(y + radius - y0) * (x1 - x0) + (x - x0)];
        sumR += (p >> 16) & 0xFF; sumG += (p >> 8) & 0xFF; sumB += p & 0xFF; count++;
      }
      if (y - radius - 1 >= y0) {
        uint32_t p = tmp[(size_t)(y - radius - 1 - y0) * (x1 - x0) + (x - x0)];
        sumR -= (p >> 16) & 0xFF; sumG -= (p >> 8) & 0xFF; sumB -= p & 0xFF; count--;
      }
      uint32_t rr = (uint32_t)(sumR / std::max(1, count));
      uint32_t gg = (uint32_t)(sumG / std::max(1, count));
      uint32_t bb = (uint32_t)(sumB / std::max(1, count));
      px_[(size_t)y * w_ + x] = 0xFF000000u | (rr << 16) | (gg << 8) | bb;
    }
  }
}

void Canvas::image(const uint32_t* pixels, int iw, int ih, const Rect& dst, float radius, float alpha,
                   bool bilinear) {
  if (!pixels || iw <= 0 || ih <= 0 || dst.empty()) return;
  Rect b = Rect(dst.x - 1, dst.y - 1, dst.w + 2, dst.h + 2).intersect(bounds());
  if (b.empty()) return;
  int x0 = (int)std::floor(b.x), y0 = (int)std::floor(b.y);
  int x1 = (int)std::ceil(b.right()), y1 = (int)std::ceil(b.bottom());
  float sx = (float)iw / dst.w, sy = (float)ih / dst.h;
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      float cov = 1.0f;
      if (radius > 0.01f) {
        float d = sdRoundRect((float)x + 0.5f, (float)y + 0.5f, dst.cx(), dst.cy(), dst.w * 0.5f, dst.h * 0.5f,
                              radius);
        cov = coverageFromDistance(d);
      }
      if (cov <= 0) continue;
      float fx = ((float)x + 0.5f - dst.x) * sx - 0.5f;
      float fy = ((float)y + 0.5f - dst.y) * sy - 0.5f;
      int px, py;
      uint32_t p;
      if (bilinear) {
        int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
        float tx = fx - ix, ty = fy - iy;
        int ix1 = std::min(ix + 1, iw - 1), iy1 = std::min(iy + 1, ih - 1);
        ix = std::max(0, std::min(ix, iw - 1));
        iy = std::max(0, std::min(iy, ih - 1));
        uint32_t p00 = pixels[(size_t)iy * iw + ix], p10 = pixels[(size_t)iy * iw + ix1];
        uint32_t p01 = pixels[(size_t)iy1 * iw + ix], p11 = pixels[(size_t)iy1 * iw + ix1];
        auto ch = [&](uint32_t a, uint32_t b_, uint32_t c_, uint32_t d_, int shift) {
          float v0 = (a >> shift) & 0xFF, v1 = (b_ >> shift) & 0xFF, v2 = (c_ >> shift) & 0xFF,
                v3 = (d_ >> shift) & 0xFF;
          float top = v0 + (v1 - v0) * tx, bot = v2 + (v3 - v2) * tx;
          return (uint32_t)(top + (bot - top) * ty + 0.5f) & 0xFF;
        };
        uint32_t r = ch(p00, p10, p01, p11, 16), g = ch(p00, p10, p01, p11, 8), bl = ch(p00, p10, p01, p11, 0);
        uint32_t a = ch(p00, p10, p01, p11, 24);
        p = (a << 24) | (r << 16) | (g << 8) | bl;
        px = x; py = y;
      } else {
        int ix = (int)(fx + 0.5f), iy = (int)(fy + 0.5f);
        ix = std::max(0, std::min(ix, iw - 1));
        iy = std::max(0, std::min(iy, ih - 1));
        p = pixels[(size_t)iy * iw + ix];
        px = x; py = y;
      }
      (void)px; (void)py;
      Color c((uint8_t)((p >> 16) & 0xFF), (uint8_t)((p >> 8) & 0xFF), (uint8_t)(p & 0xFF),
              (uint8_t)((p >> 24) & 0xFF));
      float a = (c.a / 255.0f) * alpha;
      if (a <= 0) continue;
      putPixelBlend(x, y, Color(c.r, c.g, c.b, (uint8_t)(a * 255.0f)), cov * clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::blit(const uint32_t* pixels, int iw, int ih, float dx, float dy, float alpha) {
  Rect b = Rect(dx, dy, (float)iw, (float)ih).intersect(bounds());
  if (b.empty()) return;
  for (int y = (int)b.y; y < (int)b.bottom(); y++) {
    for (int x = (int)b.x; x < (int)b.right(); x++) {
      uint32_t p = pixels[(size_t)(y - (int)dy) * iw + (x - (int)dx)];
      Color c((uint8_t)((p >> 16) & 0xFF), (uint8_t)((p >> 8) & 0xFF), (uint8_t)(p & 0xFF),
              (uint8_t)(((p >> 24) & 0xFF) * alpha));
      putPixelBlend(x, y, c, clipCoverage((float)x, (float)y));
    }
  }
}

void Canvas::grain(const Rect& r, float strength, uint32_t seed) {
  Rect b = r.intersect(bounds());
  for (int y = (int)b.y; y < (int)b.bottom(); y++) {
    for (int x = (int)b.x; x < (int)b.right(); x++) {
      uint32_t h = (uint32_t)(x * 374761393u + y * 668265263u + seed * 1442695040u);
      h = (h ^ (h >> 13)) * 1274126177u;
      int n = (int)((h >> 20) & 7) - 3;
      if (n == 0) continue;
      float cov = std::fabs((float)n / 3.0f) * strength * clipCoverage((float)x, (float)y);
      Color c = n > 0 ? Color(255, 255, 255, 255) : Color(0, 0, 0, 255);
      putPixelBlend(x, y, c, cov);
    }
  }
}

void Canvas::copyFrom(const Canvas& other) {
  if (other.w_ != w_ || other.h_ != h_) resize(other.w_, other.h_);
  px_ = other.px_;
}

bool Canvas::writePng(const std::string& path) const {
  std::vector<uint8_t> out((size_t)w_ * h_ * 4 + 64);
  // stb writes RGBA; our buffer is ARGB (0xAARRGGBB) in memory.
  std::vector<uint8_t> rgba((size_t)w_ * h_ * 4);
  for (size_t i = 0; i < px_.size(); i++) {
    uint32_t p = px_[i];
    rgba[i * 4 + 0] = (uint8_t)((p >> 16) & 0xFF);
    rgba[i * 4 + 1] = (uint8_t)((p >> 8) & 0xFF);
    rgba[i * 4 + 2] = (uint8_t)(p & 0xFF);
    rgba[i * 4 + 3] = 255;
  }
  return stbi_write_png(path.c_str(), w_, h_, 4, rgba.data(), w_ * 4) != 0;
}

Color Canvas::getPixel(int x, int y) const {
  if (x < 0 || y < 0 || x >= w_ || y >= h_) return Color();
  uint32_t p = px_[(size_t)y * w_ + x];
  return Color((uint8_t)((p >> 16) & 0xFF), (uint8_t)((p >> 8) & 0xFF), (uint8_t)(p & 0xFF),
               (uint8_t)((p >> 24) & 0xFF));
}

}  // namespace stf
