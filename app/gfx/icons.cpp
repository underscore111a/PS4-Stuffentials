// PS4 Stuffentials - vector icon set (drawn from a 24 unit grid).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gfx/icons.h"

#include <cmath>
#include <string>
#include <vector>

#include "core/util.h"

namespace stf {
namespace {

struct Pen {
  Canvas& c;
  Rect box;
  Color color;
  float stroke;
  float sx, sy;

  void pt(float x, float y, float& ox, float& oy) const {
    ox = box.x + x * sx;
    oy = box.y + y * sy;
  }
  void line(float x1, float y1, float x2, float y2) const {
    float ax, ay, bx, by;
    pt(x1, y1, ax, ay);
    pt(x2, y2, bx, by);
    c.line(ax, ay, bx, by, stroke, color);
  }
  void poly(std::vector<float> pts, bool closed = false) const {
    std::vector<float> out;
    out.reserve(pts.size());
    for (size_t i = 0; i + 1 < pts.size(); i += 2) {
      float x, y;
      pt(pts[i], pts[i + 1], x, y);
      out.push_back(x);
      out.push_back(y);
    }
    c.polyline(out, stroke, color, closed);
  }
  void fillPoly(std::vector<float> pts) const {
    std::vector<float> out;
    out.reserve(pts.size());
    for (size_t i = 0; i + 1 < pts.size(); i += 2) {
      float x, y;
      pt(pts[i], pts[i + 1], x, y);
      out.push_back(x);
      out.push_back(y);
    }
    c.fillPolygon(out, color);
  }
  void circle(float cx, float cy, float r, bool fill = false) const {
    float ox, oy;
    pt(cx, cy, ox, oy);
    if (fill) c.fillCircle(ox, oy, r * sx, color);
    else c.strokeCircle(ox, oy, r * sx, color, stroke);
  }
  void arc(float cx, float cy, float r, float a0, float a1) const {
    float ox, oy;
    pt(cx, cy, ox, oy);
    c.arc(ox, oy, r * sx, a0, a1, stroke, color);
  }
  void rect(float x, float y, float w, float h, float radius) const {
    float ox, oy;
    pt(x, y, ox, oy);
    c.strokeRoundRect(Rect(ox, oy, w * sx, h * sy), radius * sx, color, stroke);
  }
  void fillRect(float x, float y, float w, float h, float radius) const {
    float ox, oy;
    pt(x, y, ox, oy);
    c.fillRoundRect(Rect(ox, oy, w * sx, h * sy), radius * sx, color);
  }
  void dot(float x, float y, float r) const { circle(x, y, r, true); }
};

}  // namespace

void drawIcon(Canvas& canvas, Icon icon, const Rect& box, Color color, float stroke) {
  if (icon == Icon::None || color.a == 0) return;
  Pen p{canvas, box, color, stroke, box.w / 24.0f, box.h / 24.0f};
  const float PI = 3.14159265f;

  switch (icon) {
    case Icon::Home:
      p.poly({3.5f, 11.0f, 12.0f, 3.5f, 20.5f, 11.0f});
      p.poly({5.8f, 9.6f, 5.8f, 20.2f, 18.2f, 20.2f, 18.2f, 9.6f});
      p.rect(9.8f, 14.2f, 4.4f, 6.0f, 1.2f);
      break;
    case Icon::Globe:
      p.circle(12, 12, 8.6f);
      p.line(3.4f, 12, 20.6f, 12);
      p.poly({12, 3.4f, 15.2f, 7.6f, 15.2f, 16.4f, 12, 20.6f, 8.8f, 16.4f, 8.8f, 7.6f}, true);
      break;
    case Icon::Play:
      p.fillPoly({8.0f, 4.6f, 20.0f, 12.0f, 8.0f, 19.4f});
      break;
    case Icon::Pause:
      p.fillRect(7.2f, 4.8f, 3.4f, 14.4f, 1.6f);
      p.fillRect(13.4f, 4.8f, 3.4f, 14.4f, 1.6f);
      break;
    case Icon::Stop:
      p.fillRect(5.2f, 5.2f, 13.6f, 13.6f, 2.4f);
      break;
    case Icon::Folder:
      p.poly({3.4f, 7.2f, 9.2f, 7.2f, 11.2f, 9.6f, 20.6f, 9.6f});
      p.rect(3.4f, 7.2f, 17.2f, 12.6f, 2.6f);
      break;
    case Icon::Download:
      p.line(12, 3.6f, 12, 14.6f);
      p.poly({7.8f, 10.6f, 12, 14.8f, 16.2f, 10.6f});
      p.poly({4.2f, 16.4f, 4.2f, 19.4f, 19.8f, 19.4f, 19.8f, 16.4f});
      break;
    case Icon::Upload:
      p.line(12, 14.8f, 12, 3.8f);
      p.poly({7.8f, 8.0f, 12, 3.8f, 16.2f, 8.0f});
      p.poly({4.2f, 16.4f, 4.2f, 19.4f, 19.8f, 19.4f, 19.8f, 16.4f});
      break;
    case Icon::CloudDownload:
      p.arc(9.4f, 9.4f, 4.4f, PI, PI * 1.9f);
      p.arc(14.6f, 9.6f, 3.4f, PI * 1.15f, PI * 1.95f);
      p.line(5.4f, 13.4f, 18.2f, 13.4f);
      p.line(12, 12.4f, 12, 19.4f);
      p.poly({9.2f, 16.6f, 12, 19.4f, 14.8f, 16.6f});
      break;
    case Icon::Cpu:
      p.rect(5.0f, 5.0f, 14.0f, 14.0f, 2.6f);
      p.rect(9.0f, 9.0f, 6.0f, 6.0f, 1.2f);
      for (int i = 0; i < 3; i++) {
        float o = 7.6f + i * 4.4f;
        p.line(o, 2.2f, o, 5.0f);
        p.line(o, 19.0f, o, 21.8f);
        p.line(2.2f, o, 5.0f, o);
        p.line(19.0f, o, 21.8f, o);
      }
      break;
    case Icon::Wifi:
      p.arc(12, 15.6f, 10.2f, PI * 1.22f, PI * 1.78f);
      p.arc(12, 15.4f, 6.6f, PI * 1.23f, PI * 1.77f);
      p.arc(12, 15.2f, 3.0f, PI * 1.2f, PI * 1.8f);
      p.dot(12, 19.2f, 1.5f);
      break;
    case Icon::Signal:
      p.fillRect(4.0f, 14.4f, 3.2f, 6.0f, 1.2f);
      p.fillRect(9.2f, 10.6f, 3.2f, 9.8f, 1.2f);
      p.fillRect(14.4f, 6.8f, 3.2f, 13.6f, 1.2f);
      p.fillRect(19.6f, 3.4f, 3.2f, 17.0f, 1.2f);
      break;
    case Icon::Refresh:
      p.arc(12, 12, 7.6f, PI * 0.35f, PI * 1.95f);
      p.poly({19.0f, 8.0f, 19.2f, 12.2f, 15.2f, 11.4f});
      break;
    case Icon::Settings:
      p.line(3.6f, 7.4f, 20.4f, 7.4f);
      p.line(3.6f, 16.6f, 20.4f, 16.6f);
      p.circle(8.6f, 7.4f, 2.4f);
      p.circle(15.4f, 16.6f, 2.4f);
      break;
    case Icon::Search:
      p.circle(10.6f, 10.6f, 6.4f);
      p.line(15.4f, 15.4f, 20.4f, 20.4f);
      break;
    case Icon::ChevronLeft:
      p.poly({15.0f, 4.6f, 8.4f, 12.0f, 15.0f, 19.4f});
      break;
    case Icon::ChevronRight:
      p.poly({9.0f, 4.6f, 15.6f, 12.0f, 9.0f, 19.4f});
      break;
    case Icon::ChevronUp:
      p.poly({4.6f, 15.0f, 12.0f, 8.4f, 19.4f, 15.0f});
      break;
    case Icon::ChevronDown:
      p.poly({4.6f, 9.0f, 12.0f, 15.6f, 19.4f, 9.0f});
      break;
    case Icon::ArrowRight:
      p.line(3.8f, 12, 19.6f, 12);
      p.poly({15.2f, 7.6f, 19.8f, 12, 15.2f, 16.4f});
      break;
    case Icon::ArrowUp:
      p.line(12, 19.6f, 12, 4.2f);
      p.poly({7.6f, 8.6f, 12, 4.0f, 16.4f, 8.6f});
      break;
    case Icon::ArrowDown:
      p.line(12, 4.4f, 12, 19.8f);
      p.poly({7.6f, 15.4f, 12, 20.0f, 16.4f, 15.4f});
      break;
    case Icon::Close:
      p.line(6.0f, 6.0f, 18.0f, 18.0f);
      p.line(18.0f, 6.0f, 6.0f, 18.0f);
      break;
    case Icon::Plus:
      p.line(12, 5.0f, 12, 19.0f);
      p.line(5.0f, 12, 19.0f, 12);
      break;
    case Icon::Check:
      p.poly({4.6f, 12.6f, 9.6f, 17.6f, 19.6f, 6.6f});
      break;
    case Icon::Trash:
      p.line(4.4f, 7.4f, 19.6f, 7.4f);
      p.poly({9.0f, 7.2f, 9.4f, 4.4f, 14.6f, 4.4f, 15.0f, 7.2f});
      p.poly({6.6f, 7.6f, 7.6f, 20.0f, 16.4f, 20.0f, 17.4f, 7.6f});
      p.line(10.4f, 11.0f, 10.8f, 17.0f);
      p.line(13.6f, 11.0f, 13.2f, 17.0f);
      break;
    case Icon::Copy:
      p.rect(8.4f, 8.4f, 11.4f, 11.4f, 2.2f);
      p.poly({5.6f, 15.8f, 4.2f, 15.8f, 4.2f, 4.2f, 15.8f, 4.2f, 15.8f, 5.6f});
      break;
    case Icon::Edit:
      p.poly({4.2f, 19.8f, 4.6f, 15.4f, 15.6f, 4.4f, 19.6f, 8.4f, 8.6f, 19.4f}, true);
      p.line(14.0f, 6.0f, 18.0f, 10.0f);
      break;
    case Icon::SkipBack:
      p.fillPoly({18.4f, 5.2f, 18.4f, 18.8f, 8.6f, 12.0f});
      p.line(5.2f, 5.2f, 5.2f, 18.8f);
      break;
    case Icon::SkipNext:
      p.fillPoly({5.6f, 5.2f, 5.6f, 18.8f, 15.4f, 12.0f});
      p.line(18.8f, 5.2f, 18.8f, 18.8f);
      break;
    case Icon::Shuffle:
      p.poly({3.6f, 6.6f, 8.0f, 6.6f, 16.2f, 17.4f, 20.4f, 17.4f});
      p.poly({3.6f, 17.4f, 8.0f, 17.4f, 16.2f, 6.6f, 20.4f, 6.6f});
      p.poly({17.0f, 3.8f, 20.6f, 6.6f, 17.0f, 9.4f});
      p.poly({17.0f, 14.6f, 20.6f, 17.4f, 17.0f, 20.2f});
      break;
    case Icon::Repeat:
      p.arc(12, 12, 7.4f, PI * 1.12f, PI * 1.88f);
      p.arc(12, 12, 7.4f, PI * 0.12f, PI * 0.88f);
      p.poly({17.6f, 2.6f, 20.2f, 5.4f, 16.8f, 7.0f});
      p.poly({6.4f, 17.0f, 3.8f, 18.6f, 3.4f, 15.0f});
      p.line(7.2f, 12, 7.2f, 12);
      break;
    case Icon::Volume:
      p.fillPoly({4.0f, 9.4f, 8.0f, 9.4f, 12.2f, 5.4f, 12.2f, 18.6f, 8.0f, 14.6f, 4.0f, 14.6f});
      p.arc(13.4f, 12, 3.6f, -PI * 0.32f, PI * 0.32f);
      p.arc(13.4f, 12, 6.4f, -PI * 0.34f, PI * 0.34f);
      break;
    case Icon::VolumeMute:
      p.fillPoly({3.4f, 9.4f, 7.4f, 9.4f, 11.6f, 5.4f, 11.6f, 18.6f, 7.4f, 14.6f, 3.4f, 14.6f});
      p.line(15.0f, 9.0f, 20.6f, 15.0f);
      p.line(20.6f, 9.0f, 15.0f, 15.0f);
      break;
    case Icon::Music:
      p.line(9.6f, 17.4f, 9.6f, 5.6f);
      p.line(9.6f, 5.6f, 19.0f, 3.8f);
      p.line(19.0f, 3.8f, 19.0f, 15.2f);
      p.circle(7.2f, 17.6f, 2.6f, true);
      p.circle(16.6f, 15.6f, 2.6f, true);
      break;
    case Icon::Disc:
      p.circle(12, 12, 8.6f);
      p.circle(12, 12, 2.2f);
      p.arc(12, 12, 5.6f, PI * 1.1f, PI * 1.6f);
      break;
    case Icon::External:
      p.poly({13.4f, 3.8f, 20.2f, 3.8f, 20.2f, 10.6f});
      p.line(20.0f, 4.0f, 11.4f, 12.6f);
      p.poly({9.0f, 5.8f, 4.2f, 5.8f, 4.2f, 19.8f, 18.2f, 19.8f, 18.2f, 15.0f});
      break;
    case Icon::Star: {
      std::vector<float> pts;
      for (int i = 0; i < 10; i++) {
        float a = -PI * 0.5f + (float)i * PI / 5.0f;
        float r = (i % 2 == 0) ? 8.6f : 3.9f;
        pts.push_back(12 + std::cos(a) * r);
        pts.push_back(12 + std::sin(a) * r);
      }
      p.fillPoly(pts);
      break;
    }
    case Icon::Clock:
      p.circle(12, 12, 8.6f);
      p.line(12, 6.6f, 12, 12.2f);
      p.line(12, 12.2f, 16.0f, 14.4f);
      break;
    case Icon::Info:
      p.circle(12, 12, 8.6f);
      p.line(12, 10.8f, 12, 16.8f);
      p.dot(12, 7.6f, 1.15f);
      break;
    case Icon::Alert:
      p.poly({12.0f, 3.8f, 21.2f, 20.4f, 2.8f, 20.4f}, true);
      p.line(12, 9.4f, 12, 14.6f);
      p.dot(12, 17.4f, 1.1f);
      break;
    case Icon::CheckCircle:
      p.circle(12, 12, 8.6f);
      p.poly({7.8f, 12.2f, 11.0f, 15.4f, 16.4f, 8.8f});
      break;
    case Icon::XCircle:
      p.circle(12, 12, 8.6f);
      p.line(9.0f, 9.0f, 15.0f, 15.0f);
      p.line(15.0f, 9.0f, 9.0f, 15.0f);
      break;
    case Icon::Lock:
      p.rect(5.0f, 10.4f, 14.0f, 9.6f, 2.4f);
      p.arc(12, 10.2f, 4.2f, PI, PI * 2.0f);
      p.line(5.0f + (12 - 5.0f) - 4.2f, 10.2f, 5.0f + (12 - 5.0f) - 4.2f, 10.2f);
      p.dot(12, 15.2f, 1.2f);
      break;
    case Icon::Grid:
      p.fillRect(4.0f, 4.0f, 6.6f, 6.6f, 1.8f);
      p.fillRect(13.4f, 4.0f, 6.6f, 6.6f, 1.8f);
      p.fillRect(4.0f, 13.4f, 6.6f, 6.6f, 1.8f);
      p.fillRect(13.4f, 13.4f, 6.6f, 6.6f, 1.8f);
      break;
    case Icon::List:
      p.dot(5.2f, 7.0f, 1.3f);
      p.dot(5.2f, 12.0f, 1.3f);
      p.dot(5.2f, 17.0f, 1.3f);
      p.line(9.2f, 7.0f, 20.0f, 7.0f);
      p.line(9.2f, 12.0f, 20.0f, 12.0f);
      p.line(9.2f, 17.0f, 20.0f, 17.0f);
      break;
    case Icon::Wrench:
      p.arc(15.4f, 8.6f, 4.8f, PI * 0.15f, PI * 1.55f);
      p.line(12.0f, 12.0f, 4.4f, 19.6f);
      p.arc(4.6f, 19.4f, 1.9f, 0, PI * 2.0f);
      break;
    case Icon::Shield:
      p.poly({12.0f, 3.4f, 20.0f, 6.4f, 20.0f, 12.4f, 12.0f, 20.6f, 4.0f, 12.4f, 4.0f, 6.4f}, true);
      p.poly({8.6f, 12.0f, 11.2f, 14.6f, 15.6f, 9.4f});
      break;
    case Icon::Terminal:
      p.rect(3.4f, 4.6f, 17.2f, 14.8f, 2.6f);
      p.poly({7.2f, 9.2f, 10.2f, 12.0f, 7.2f, 14.8f});
      p.line(12.4f, 15.0f, 16.6f, 15.0f);
      break;
    case Icon::Activity:
      p.poly({3.0f, 13.4f, 7.4f, 13.4f, 10.2f, 6.2f, 13.6f, 18.0f, 16.6f, 10.4f, 21.0f, 10.4f});
      break;
    case Icon::Disk:
      p.circle(12, 12, 8.6f);
      p.circle(12, 12, 2.6f);
      p.arc(12, 12, 5.6f, PI * 0.35f, PI * 0.72f);
      p.arc(12, 12, 5.6f, PI * 1.35f, PI * 1.72f);
      break;
    case Icon::Eye:
      p.poly({2.6f, 12.0f, 7.0f, 6.4f, 17.0f, 6.4f, 21.4f, 12.0f, 17.0f, 17.6f, 7.0f, 17.6f}, true);
      p.circle(12, 12, 3.0f);
      break;
    case Icon::Hash:
      p.line(9.4f, 3.8f, 7.6f, 20.2f);
      p.line(16.4f, 3.8f, 14.6f, 20.2f);
      p.line(4.0f, 9.2f, 20.4f, 9.2f);
      p.line(3.6f, 14.8f, 20.0f, 14.8f);
      break;
    case Icon::Gamepad:
      p.rect(2.8f, 7.0f, 18.4f, 10.0f, 4.2f);
      p.line(8.0f, 12.0f, 11.2f, 12.0f);
      p.line(9.6f, 10.4f, 9.6f, 13.6f);
      p.dot(16.0f, 10.6f, 1.2f);
      p.dot(18.4f, 13.4f, 1.2f);
      break;
    case Icon::Keyboard:
      p.rect(2.6f, 6.2f, 18.8f, 11.6f, 2.4f);
      p.line(5.8f, 10.0f, 18.2f, 10.0f);
      p.line(5.8f, 13.8f, 12.6f, 13.8f);
      break;
    case Icon::Mouse:
      p.rect(7.0f, 3.4f, 10.0f, 17.2f, 5.0f);
      p.line(12, 3.8f, 12, 8.6f);
      break;
    case Icon::Link:
      p.arc(9.4f, 9.4f, 4.2f, PI * 0.9f, PI * 1.9f);
      p.arc(14.6f, 14.6f, 4.2f, PI * 1.9f, PI * 0.9f);
      p.line(9.2f, 14.8f, 14.8f, 9.2f);
      break;
    case Icon::Bookmark:
      p.poly({6.0f, 3.6f, 18.0f, 3.6f, 18.0f, 20.4f, 12.0f, 15.6f, 6.0f, 20.4f}, true);
      break;
    case Icon::History:
      p.arc(12, 12, 7.6f, PI * 0.55f, PI * 1.95f);
      p.poly({3.6f, 8.6f, 4.4f, 13.0f, 8.2f, 11.0f});
      p.line(12, 7.6f, 12, 12.4f);
      p.line(12, 12.4f, 15.6f, 14.4f);
      break;
    case Icon::SortAsc:
      p.line(4.2f, 7.0f, 13.0f, 7.0f);
      p.line(4.2f, 12.0f, 10.4f, 12.0f);
      p.line(4.2f, 17.0f, 7.8f, 17.0f);
      p.line(17.0f, 5.4f, 17.0f, 18.0f);
      p.poly({14.2f, 15.0f, 17.0f, 18.2f, 19.8f, 15.0f});
      break;
    case Icon::Fullscreen:
      p.poly({4.0f, 9.0f, 4.0f, 4.0f, 9.0f, 4.0f});
      p.poly({15.0f, 4.0f, 20.0f, 4.0f, 20.0f, 9.0f});
      p.poly({20.0f, 15.0f, 20.0f, 20.0f, 15.0f, 20.0f});
      p.poly({9.0f, 20.0f, 4.0f, 20.0f, 4.0f, 15.0f});
      break;
    case Icon::Power:
      p.arc(12, 12.6f, 7.4f, PI * 1.22f, PI * 1.78f);
      p.line(12, 3.4f, 12, 11.6f);
      break;
    case Icon::Sparkle: {
      p.fillPoly({12.0f, 3.2f, 13.8f, 10.2f, 20.8f, 12.0f, 13.8f, 13.8f, 12.0f, 20.8f, 10.2f, 13.8f,
                  3.2f, 12.0f, 10.2f, 10.2f});
      break;
    }
    case Icon::File:
      p.poly({6.0f, 3.4f, 14.4f, 3.4f, 18.4f, 7.4f, 18.4f, 20.6f, 6.0f, 20.6f}, true);
      p.poly({14.2f, 3.6f, 14.2f, 7.6f, 18.2f, 7.6f});
      break;
    case Icon::FileAudio:
      p.poly({6.0f, 3.4f, 14.4f, 3.4f, 18.4f, 7.4f, 18.4f, 20.6f, 6.0f, 20.6f}, true);
      p.poly({14.2f, 3.6f, 14.2f, 7.6f, 18.2f, 7.6f});
      p.line(9.2f, 17.0f, 9.2f, 11.8f);
      p.line(9.2f, 11.8f, 14.4f, 10.8f);
      p.circle(8.0f, 17.4f, 1.4f, true);
      p.circle(13.2f, 16.4f, 1.4f, true);
      break;
    case Icon::FileVideo:
      p.poly({6.0f, 3.4f, 14.4f, 3.4f, 18.4f, 7.4f, 18.4f, 20.6f, 6.0f, 20.6f}, true);
      p.poly({14.2f, 3.6f, 14.2f, 7.6f, 18.2f, 7.6f});
      p.fillPoly({9.4f, 11.4f, 15.0f, 14.6f, 9.4f, 17.8f});
      break;
    case Icon::FileImage:
      p.poly({6.0f, 3.4f, 14.4f, 3.4f, 18.4f, 7.4f, 18.4f, 20.6f, 6.0f, 20.6f}, true);
      p.poly({14.2f, 3.6f, 14.2f, 7.6f, 18.2f, 7.6f});
      p.circle(9.6f, 12.0f, 1.2f, true);
      p.poly({7.0f, 18.4f, 11.0f, 14.0f, 13.6f, 16.8f, 15.2f, 15.2f, 17.6f, 18.4f});
      break;
    case Icon::FileArchive:
      p.poly({6.0f, 3.4f, 14.4f, 3.4f, 18.4f, 7.4f, 18.4f, 20.6f, 6.0f, 20.6f}, true);
      p.poly({14.2f, 3.6f, 14.2f, 7.6f, 18.2f, 7.6f});
      p.line(10.4f, 3.6f, 10.4f, 9.0f);
      p.line(13.0f, 3.6f, 13.0f, 9.0f);
      p.rect(10.2f, 9.4f, 2.8f, 3.4f, 0.6f);
      p.line(11.6f, 14.4f, 11.6f, 18.4f);
      break;
    default:
      p.rect(4.0f, 4.0f, 16.0f, 16.0f, 3.0f);
      break;
  }
}

Icon fileIconFor(const std::string& extension) {
  std::string e = toLower(extension);
  if (e == "mp3" || e == "ogg" || e == "wav" || e == "flac" || e == "m4a" || e == "aac" || e == "opus")
    return Icon::FileAudio;
  if (e == "mp4" || e == "mkv" || e == "mov" || e == "webm" || e == "avi" || e == "m4v" || e == "mjpeg")
    return Icon::FileVideo;
  if (e == "png" || e == "jpg" || e == "jpeg" || e == "gif" || e == "bmp" || e == "webp")
    return Icon::FileImage;
  if (e == "zip" || e == "rar" || e == "7z" || e == "tar" || e == "gz") return Icon::FileArchive;
  return Icon::File;
}

Icon iconForOption(const std::string& name) {
  if (name == "home") return Icon::Home;
  if (name == "globe") return Icon::Globe;
  if (name == "play") return Icon::Play;
  if (name == "folder") return Icon::Folder;
  if (name == "download") return Icon::Download;
  if (name == "cpu") return Icon::Cpu;
  if (name == "wifi") return Icon::Wifi;
  if (name == "refresh") return Icon::Refresh;
  if (name == "settings") return Icon::Settings;
  if (name == "search") return Icon::Search;
  if (name == "music") return Icon::Music;
  if (name == "star") return Icon::Star;
  if (name == "clock") return Icon::Clock;
  if (name == "info") return Icon::Info;
  if (name == "shield") return Icon::Shield;
  if (name == "terminal") return Icon::Terminal;
  if (name == "activity") return Icon::Activity;
  if (name == "bookmark") return Icon::Bookmark;
  if (name == "history") return Icon::History;
  if (name == "disc") return Icon::Disc;
  if (name == "gamepad") return Icon::Gamepad;
  return Icon::Sparkle;
}

}  // namespace stf
