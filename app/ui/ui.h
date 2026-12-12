// PS4 Stuffentials - drawing helpers on top of the canvas and text engine.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>

#include "gfx/canvas.h"
#include "gfx/font.h"
#include "gfx/icons.h"
#include "platform/platform.h"
#include "ui/theme.h"

namespace stf {

enum class VAlign { Top, Middle, Bottom };

class Painter {
 public:
  Painter(Canvas& canvas, const TextEngine& text) : c_(canvas), t_(text) {}

  Canvas& canvas() { return c_; }
  const TextEngine& text() const { return t_; }

  float width(FontFace face, float size, const std::string& s) const { return t_.measure(face, size, s); }

  void draw(FontFace face, float size, float x, float baseline, const std::string& s, Color color) {
    t_.draw(c_, face, size, x, baseline, s, color);
  }
  // Draws text inside a box with horizontal & vertical alignment.
  void text(const Rect& box, FontFace face, float size, const std::string& s, Color color,
            TextAlign h = TextAlign::Left, VAlign v = VAlign::Middle);
  void textEllipsized(const Rect& box, FontFace face, float size, const std::string& s, Color color,
                      TextAlign h = TextAlign::Left, VAlign v = VAlign::Middle);
  float lineHeight(FontFace face, float size) const { return t_.lineHeight(face, size); }

  void panel(const Rect& r, Color fill, Color border, float radius = theme::kRadius);
  void card(const Rect& r, bool hovered, bool focused, Color accent, float radius = theme::kRadius);
  void icon(Icon ic, const Rect& box, Color color, float stroke = 2.0f) { drawIcon(c_, ic, box, color, stroke); }
  void accentGlow(const Rect& r, Color accent, float alpha = 0.25f);

  void progress(const Rect& r, float value, Color track, Color fill, float radius = 4.f,
                bool showGlow = true);
  void spinner(const Rect& box, float phase, Color color);
  void toggle(const Rect& box, bool on, Color accent);
  void slider(const Rect& box, float value, Color fill, bool focused);
  void scrollbar(const Rect& track, float offset, float visibleFraction, Color color);
  void divider(float x0, float x1, float y, Color c);

  // Draws the PlayStation face-button glyph with its symbol.
  void buttonGlyph(Button b, const Rect& box, bool showLabel = false);
  // A hint line: [glyph] label
  float hintWidth(Button b, const std::string& label) const;
  void hint(float x, float baselineY, Button b, const std::string& label, Color labelColor);

  void chevron(float cx, float cy, float size, bool down, Color color);

 private:
  Canvas& c_;
  const TextEngine& t_;
};

// Draws the round PlayStation symbol inside `box`.
void drawButtonGlyph(Canvas& c, Button b, const Rect& box);
const char* buttonName(Button b);

}  // namespace stf
