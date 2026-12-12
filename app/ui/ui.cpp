// PS4 Stuffentials - drawing helpers on top of the canvas and text engine.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui/ui.h"

#include <algorithm>
#include <cmath>

namespace stf {

namespace theme {
Color sectionAccent(int sectionIndex) {
  switch (sectionIndex) {
    case 0: return kAccent;      // home
    case 1: return Color(0x53C8FF);  // browser
    case 2: return Color(0xB07CFF);  // media
    case 3: return Color(0x4FD6B0);  // files
    case 4: return Color(0x62A6FF);  // downloads
    case 5: return Color(0xFFB84D);  // system
    case 6: return Color(0x6FE3C0);  // network
    case 7: return Color(0xFF8FB2);  // updates
    case 8: return Color(0x9AA5BA);  // settings
    default: return kAccent;
  }
}
}  // namespace theme

const char* buttonName(Button b) {
  switch (b) {
    case Button::Cross: return "Cross";
    case Button::Circle: return "Circle";
    case Button::Square: return "Square";
    case Button::Triangle: return "Triangle";
    case Button::L1: return "L1";
    case Button::R1: return "R1";
    case Button::L2: return "L2";
    case Button::R2: return "R2";
    case Button::Options: return "Options";
    case Button::Share: return "Share";
    case Button::Touchpad: return "Touchpad";
    case Button::Ps: return "PS";
    default: return "";
  }
}

const char* buttonGlyphText(Button b) {
  switch (b) {
    case Button::L1: return "L1";
    case Button::R1: return "R1";
    case Button::L2: return "L2";
    case Button::R2: return "R2";
    case Button::L3: return "L3";
    case Button::R3: return "R3";
    case Button::Options: return "OPT";
    case Button::Share: return "SHR";
    case Button::Touchpad: return "PAD";
    case Button::Ps: return "PS";
    case Button::Up: return "\xE2\x86\x91";
    case Button::Down: return "\xE2\x86\x93";
    case Button::Left: return "\xE2\x86\x90";
    case Button::Right: return "\xE2\x86\x92";
    default: return "";
  }
}

void drawButtonGlyph(Canvas& c, Button b, const Rect& box) {
  float r = std::min(box.w, box.h) * 0.5f;
  float cx = box.cx(), cy = box.cy();
  float stroke = std::max(1.6f, r * 0.14f);
  if (b == Button::Cross) {
    c.strokeCircle(cx, cy, r - stroke * 0.5f, theme::kBtnCross, stroke);
    float d = r * 0.38f;
    c.line(cx - d, cy - d, cx + d, cy + d, stroke, theme::kBtnCross);
    c.line(cx + d, cy - d, cx - d, cy + d, stroke, theme::kBtnCross);
  } else if (b == Button::Circle) {
    c.strokeCircle(cx, cy, r - stroke * 0.5f, theme::kBtnCircle, stroke);
  } else if (b == Button::Square) {
    float s = (r - stroke * 0.5f) * 1.42f;
    c.strokeRoundRect(Rect(cx - s * 0.5f, cy - s * 0.5f, s, s), s * 0.12f, theme::kBtnSquare, stroke);
  } else if (b == Button::Triangle) {
    float rr = r * 0.98f;
    std::vector<float> pts;
    for (int i = 0; i < 3; i++) {
      float a = -3.14159265f * 0.5f + (float)i * 2.0943951f;
      pts.push_back(cx + std::cos(a) * rr);
      pts.push_back(cy + std::sin(a) * rr);
    }
    c.polyline(pts, stroke, theme::kBtnTriangle, true);
  } else {
    // Shoulder / face buttons without a symbol: draw a rounded capsule.
    std::string label = buttonName(b);
    float w = std::max(r * 2.0f, 34.0f);
    Rect pill(cx - w * 0.5f, cy - r * 0.62f, w, r * 1.24f);
    c.strokeRoundRect(pill, pill.h * 0.45f, theme::kTextDim, stroke);
  }
}

void Painter::text(const Rect& box, FontFace face, float size, const std::string& s, Color color,
                   TextAlign h, VAlign v) {
  if (s.empty()) return;
  float w = t_.measure(face, size, s);
  float x = box.x;
  if (h == TextAlign::Center) x = box.x + (box.w - w) * 0.5f;
  else if (h == TextAlign::Right) x = box.right() - w;
  float asc = t_.ascent(face, size);
  float desc = t_.descent(face, size);
  float textH = asc - desc;
  float baseline = box.cy() + asc - textH * 0.5f;
  if (v == VAlign::Top) baseline = box.y + asc;
  else if (v == VAlign::Bottom) baseline = box.bottom() + desc;
  t_.draw(c_, face, size, x, baseline, s, color);
}

void Painter::textEllipsized(const Rect& box, FontFace face, float size, const std::string& s, Color color,
                             TextAlign h, VAlign v) {
  float asc = t_.ascent(face, size);
  float desc = t_.descent(face, size);
  float textH = asc - desc;
  float baseline = box.cy() + asc - textH * 0.5f;
  if (v == VAlign::Top) baseline = box.y + asc;
  else if (v == VAlign::Bottom) baseline = box.bottom() + desc;
  float w = t_.measure(face, size, s);
  float x = box.x;
  if (h == TextAlign::Center) x = box.x + (box.w - w) * 0.5f;
  else if (h == TextAlign::Right) x = box.right() - w;
  if (h != TextAlign::Left) {
    t_.drawEllipsized(c_, face, size, std::max(box.x, x), baseline, box.w, s, color);
  } else {
    t_.drawEllipsized(c_, face, size, box.x, baseline, box.w, s, color);
  }
}

void Painter::panel(const Rect& r, Color fill, Color border, float radius) {
  c_.fillRoundRect(r, radius, fill);
  if (border.a > 0) c_.strokeRoundRect(r, radius, border, 1.0f);
}

void Painter::accentGlow(const Rect& r, Color accent, float alpha) {
  c_.glow(r, theme::kRadius, 26.f, withAlpha(accent, alpha));
}

void Painter::card(const Rect& r, bool hovered, bool focused, Color accent, float radius) {
  Color fill = hovered ? theme::kPanelHi : theme::kPanel;
  if (focused) fill = mix(fill, accent, 0.10f);
  if (focused) {
    c_.glow(r, radius, 22.f, withAlpha(accent, 0.18f));
  }
  c_.fillRoundRect(r, radius, fill);
  c_.strokeRoundRect(r, radius, focused ? withAlpha(accent, 0.75f) : theme::kBorder,
                     focused ? 1.6f : 1.0f);
}

void Painter::progress(const Rect& r, float value, Color track, Color fill, float radius, bool showGlow) {
  if (r.empty()) return;
  value = std::max(0.0f, std::min(1.0f, value));
  c_.fillRoundRect(r, radius, track);
  if (value > 0.0001f) {
    Rect fr(r.x, r.y, std::max(radius * 2, r.w * value), r.h);
    if (showGlow) c_.glow(fr, radius, 10.f, withAlpha(fill, 0.28f));
    c_.fillRoundRect(fr, radius, fill);
  }
}

void Painter::spinner(const Rect& box, float phase, Color color) {
  float r = std::min(box.w, box.h) * 0.5f - 2;
  float start = phase * 6.2831853f;
  c_.arc(box.cx(), box.cy(), r, start, start + 4.2f, 2.6f, color);
  c_.arc(box.cx(), box.cy(), r, start + 3.14159f, start + 4.2f + 3.14159f, 2.6f, withAlpha(color, 0.25f));
}

void Painter::toggle(const Rect& box, bool on, Color accent) {
  float h = std::min(box.h, 30.f);
  Rect track(box.right() - 54.f, box.cy() - h * 0.5f, 54.f, h);
  c_.fillRoundRect(track, h * 0.5f, on ? withAlpha(accent, 0.9f) : Color(0x2A3242));
  float knobR = h * 0.5f - 4.f;
  float kx = on ? track.right() - knobR - 4.f : track.x + knobR + 4.f;
  c_.fillCircle(kx, track.cy(), knobR, on ? Color(255, 255, 255) : Color(0x8A93A6));
}

void Painter::slider(const Rect& box, float value, Color fill, bool focused) {
  value = std::max(0.0f, std::min(1.0f, value));
  float y = box.cy();
  Rect track(box.x, y - 3.f, box.w, 6.f);
  c_.fillRoundRect(track, 3.f, Color(0x262F40));
  Rect filled(track.x, track.y, std::max(6.f, track.w * value), track.h);
  c_.fillRoundRect(filled, 3.f, fill);
  float kx = track.x + track.w * value;
  if (focused) c_.circleShadow(kx, y, 9.f, 10.f, withAlpha(fill, 0.55f));
  c_.fillCircle(kx, y, 9.f, Color(255, 255, 255));
  c_.fillCircle(kx, y, 5.5f, fill);
}

void Painter::scrollbar(const Rect& track, float offset, float visibleFraction, Color color) {
  if (track.h <= 0) return;
  visibleFraction = std::max(0.06f, std::min(1.0f, visibleFraction));
  float h = std::max(28.f, track.h * visibleFraction);
  float maxOffset = std::max(0.001f, 1.0f - visibleFraction);
  float t = std::max(0.0f, std::min(1.0f, offset / maxOffset));
  float y = track.y + (track.h - h) * t;
  Rect thumb(track.x, y, track.w, h);
  c_.fillRoundRect(thumb, track.w * 0.5f, color);
}

void Painter::divider(float x0, float x1, float y, Color color) {
  c_.fillRect(Rect(x0, y, x1 - x0, 1.f), color);
}

void Painter::chevron(float cx, float cy, float size, bool down, Color color) {
  if (down) {
    c_.line(cx - size, cy - size * 0.5f, cx, cy + size * 0.5f, 2.f, color);
    c_.line(cx, cy + size * 0.5f, cx + size, cy - size * 0.5f, 2.f, color);
  } else {
    c_.line(cx - size, cy + size * 0.5f, cx, cy - size * 0.5f, 2.f, color);
    c_.line(cx, cy - size * 0.5f, cx + size, cy + size * 0.5f, 2.f, color);
  }
}

float Painter::hintWidth(Button b, const std::string& label) const {
  bool capsule = (b != Button::Cross && b != Button::Circle && b != Button::Square && b != Button::Triangle);
  float gw = capsule ? 42.f : 26.f;
  return gw + 8.f + t_.measure(FontFace::Medium, 15.f, label);
}

void Painter::hint(float x, float baselineY, Button b, const std::string& label, Color labelColor) {
  bool capsule = (b != Button::Cross && b != Button::Circle && b != Button::Square && b != Button::Triangle);
  float gw = capsule ? 42.f : 26.f;
  Rect box(x, baselineY - 13.f, gw, 26.f);
  drawButtonGlyph(c_, b, box);
  if (capsule) {
    const char* txt = buttonGlyphText(b);
    if (txt && txt[0]) {
      text(box, FontFace::SemiBold, 11.f, txt, theme::kTextDim, TextAlign::Center);
    }
  }
  t_.draw(c_, FontFace::Medium, 15.f, x + gw + 8.f, baselineY + 5.f, label, labelColor);
}

}  // namespace stf
