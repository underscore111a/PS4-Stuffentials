// PS4 Stuffentials - text rendering (stb_truetype with glyph atlas).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "gfx/canvas.h"

namespace stf {

enum class FontFace {
  Regular = 0,
  Medium,
  SemiBold,
  Bold,
  DisplaySemiBold,
  DisplayBold,
  Count
};

enum class TextAlign { Left, Center, Right };

class TextEngine {
 public:
  bool load(const std::string& assetsDir, std::string* error = nullptr);
  bool ready() const { return ready_; }

  float measure(FontFace face, float size, const std::string& text, float tracking = 0) const;
  float ascent(FontFace face, float size) const;
  float descent(FontFace face, float size) const;
  float lineHeight(FontFace face, float size) const;

  // Draws with the baseline at `baselineY`.
  void draw(Canvas& canvas, FontFace face, float size, float x, float baselineY, const std::string& text,
            Color color, float tracking = 0) const;
  void drawAligned(Canvas& canvas, FontFace face, float size, const Rect& box, float baselineY,
                   const std::string& text, Color color, TextAlign align, float tracking = 0) const;
  // Truncates with an ellipsis when wider than maxWidth.
  void drawEllipsized(Canvas& canvas, FontFace face, float size, float x, float baselineY, float maxWidth,
                      const std::string& text, Color color) const;

  std::vector<std::string> wrap(FontFace face, float size, const std::string& text, float maxWidth) const;

  // Splits a string into display-safe glyph runs (UTF-8 aware, no shaping).
  static std::vector<uint32_t> decodeUtf8(const std::string& text);

 private:
  struct Glyph {
    int ax = 0, ay = 0, w = 0, h = 0, xoff = 0, yoff = 0;
    float advance = 0;
    bool valid = false;
  };
  struct Atlas {
    int w = 1024, h = 1024;
    std::vector<uint8_t> pixels;
    int penX = 1, penY = 1, rowH = 0;
    std::map<uint32_t, Glyph> glyphs;
    float scale = 0, ascent = 0, descent = 0, lineGap = 0;
    bool ok = false;
  };
  struct FontData {
    std::vector<uint8_t> bytes;
    void* info = nullptr;  // stbtt_fontinfo*
    bool ok = false;
  };

  Atlas* atlasFor(FontFace face, float size) const;
  const FontData* fontFor(FontFace face) const;

  FontData fonts_[(int)FontFace::Count];
  mutable std::map<uint64_t, Atlas*> atlases_;
  bool ready_ = false;
};

}  // namespace stf
