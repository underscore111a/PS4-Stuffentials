// PS4 Stuffentials - text rendering (stb_truetype with glyph atlas).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gfx/font.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

#include "core/util.h"

namespace stf {
namespace {

const char* fontFile(FontFace f) {
  switch (f) {
    case FontFace::Regular: return "Inter-Regular.ttf";
    case FontFace::Medium: return "Inter-Medium.ttf";
    case FontFace::SemiBold: return "Inter-SemiBold.ttf";
    case FontFace::Bold: return "Inter-Bold.ttf";
    case FontFace::DisplaySemiBold: return "InterDisplay-SemiBold.ttf";
    case FontFace::DisplayBold: return "InterDisplay-Bold.ttf";
    default: return "Inter-Regular.ttf";
  }
}

}  // namespace

std::vector<uint32_t> TextEngine::decodeUtf8(const std::string& text) {
  std::vector<uint32_t> out;
  size_t i = 0;
  while (i < text.size()) {
    unsigned char c = (unsigned char)text[i];
    uint32_t cp = c;
    size_t extra = 0;
    if (c >= 0xF0) { cp = c & 0x07; extra = 3; }
    else if (c >= 0xE0) { cp = c & 0x0F; extra = 2; }
    else if (c >= 0xC0) { cp = c & 0x1F; extra = 1; }
    if (i + extra >= text.size()) extra = 0;
    for (size_t k = 0; k < extra; k++) cp = (cp << 6) | ((unsigned char)text[i + 1 + k] & 0x3F);
    out.push_back(cp);
    i += 1 + extra;
  }
  return out;
}

bool TextEngine::load(const std::string& assetsDir, std::string* error) {
  bool any = false;
  for (int i = 0; i < (int)FontFace::Count; i++) {
    FontData& fd = fonts_[i];
    std::string path = path::join(path::join(assetsDir, "fonts"), fontFile((FontFace)i));
    std::string bytes;
    if (!readFile(path, bytes)) continue;
    fd.bytes.assign(bytes.begin(), bytes.end());
    stbtt_fontinfo* info = new stbtt_fontinfo();
    int off = stbtt_GetFontOffsetForIndex(fd.bytes.data(), 0);
    if (off < 0 || !stbtt_InitFont(info, fd.bytes.data(), off)) {
      delete info;
      continue;
    }
    fd.info = info;
    fd.ok = true;
    any = true;
  }
  ready_ = any;
  if (!any && error) *error = "no fonts found in " + assetsDir;
  return any;
}

const TextEngine::FontData* TextEngine::fontFor(FontFace face) const {
  int idx = (int)face;
  if (idx < 0 || idx >= (int)FontFace::Count) idx = 0;
  if (fonts_[idx].ok) return &fonts_[idx];
  if (fonts_[0].ok) return &fonts_[0];
  return nullptr;
}

TextEngine::Atlas* TextEngine::atlasFor(FontFace face, float size) const {
  int isize = (int)std::lround(size * 2.0f);  // half-pixel buckets
  uint64_t key = ((uint64_t)(int)face << 32) | (uint32_t)isize;
  auto it = atlases_.find(key);
  if (it != atlases_.end()) return it->second;

  const FontData* fd = fontFor(face);
  Atlas* a = new Atlas();
  atlases_[key] = a;
  if (!fd) return a;
  float px = (float)isize * 0.5f;
  auto* info = (stbtt_fontinfo*)fd->info;
  a->scale = stbtt_ScaleForPixelHeight(info, px);
  int asc = 0, desc = 0, gap = 0;
  stbtt_GetFontVMetrics(info, &asc, &desc, &gap);
  a->ascent = asc * a->scale;
  a->descent = desc * a->scale;
  a->lineGap = gap * a->scale;
  a->pixels.assign((size_t)a->w * a->h, 0);
  a->ok = true;
  return a;
}

float TextEngine::measure(FontFace face, float size, const std::string& text, float tracking) const {
  Atlas* a = atlasFor(face, size);
  if (!a || !a->ok || text.empty()) return 0;
  const FontData* fd = fontFor(face);
  auto* info = (stbtt_fontinfo*)fd->info;
  float width = 0;
  std::vector<uint32_t> cps = decodeUtf8(text);
  for (size_t i = 0; i < cps.size(); i++) {
    int adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(info, (int)cps[i], &adv, &lsb);
    width += adv * a->scale + tracking;
    if (i + 1 < cps.size()) width += stbtt_GetCodepointKernAdvance(info, (int)cps[i], (int)cps[i + 1]) * a->scale;
  }
  return width;
}

float TextEngine::ascent(FontFace face, float size) const {
  Atlas* a = atlasFor(face, size);
  return a ? a->ascent : size * 0.75f;
}

float TextEngine::descent(FontFace face, float size) const {
  Atlas* a = atlasFor(face, size);
  return a ? a->descent : -size * 0.25f;
}

float TextEngine::lineHeight(FontFace face, float size) const {
  Atlas* a = atlasFor(face, size);
  if (!a) return size * 1.2f;
  return a->ascent - a->descent + a->lineGap;
}

void TextEngine::draw(Canvas& canvas, FontFace face, float size, float x, float baselineY,
                      const std::string& text, Color color, float tracking) const {
  if (text.empty() || color.a == 0) return;
  Atlas* a = atlasFor(face, size);
  if (!a || !a->ok) return;
  const FontData* fd = fontFor(face);
  auto* info = (stbtt_fontinfo*)fd->info;
  std::vector<uint32_t> cps = decodeUtf8(text);
  float pen = x;
  for (size_t i = 0; i < cps.size(); i++) {
    uint32_t cp = cps[i];
    auto git = a->glyphs.find(cp);
    if (git == a->glyphs.end()) {
      Glyph g;
      int adv = 0, lsb = 0;
      stbtt_GetCodepointHMetrics(info, (int)cp, &adv, &lsb);
      g.advance = adv * a->scale;
      int gw = 0, gh = 0, gx = 0, gy = 0;
      unsigned char* bmp = stbtt_GetCodepointBitmap(info, a->scale, a->scale, (int)cp, &gw, &gh, &gx, &gy);
      if (bmp && gw > 0 && gh > 0) {
        if (a->penX + gw + 1 >= a->w) {
          a->penX = 1;
          a->penY += a->rowH + 1;
          a->rowH = 0;
        }
        if (a->penY + gh + 1 >= a->h) {
          g.valid = false;  // atlas full: skip glyph
        } else {
          g.ax = a->penX;
          g.ay = a->penY;
          g.w = gw;
          g.h = gh;
          g.xoff = gx;
          g.yoff = gy;
          g.valid = true;
          for (int row = 0; row < gh; row++) {
            std::memcpy(&a->pixels[(size_t)(a->penY + row) * a->w + a->penX], bmp + (size_t)row * gw, (size_t)gw);
          }
          a->penX += gw + 1;
          a->rowH = std::max(a->rowH, gh);
        }
      }
      if (bmp) stbtt_FreeBitmap(bmp, nullptr);
      git = a->glyphs.insert({cp, g}).first;
    }
    const Glyph& g = git->second;
    if (g.valid) {
      // Blend the 8-bit coverage bitmap.
      int dx = (int)std::lround(pen + g.xoff);
      int dy = (int)std::lround(baselineY + g.yoff);
      for (int row = 0; row < g.h; row++) {
        int yy = dy + row;
        if (yy < 0 || yy >= canvas.height()) continue;
        const uint8_t* src = &a->pixels[(size_t)(g.ay + row) * a->w + g.ax];
        for (int col = 0; col < g.w; col++) {
          uint8_t cov = src[col];
          if (!cov) continue;
          int xx = dx + col;
          if (xx < 0 || xx >= canvas.width()) continue;
          canvas.blend(xx, yy, color, (cov / 255.0f) * (color.a / 255.0f));
        }
      }
    }
    pen += g.advance + tracking;
    if (i + 1 < cps.size()) pen += stbtt_GetCodepointKernAdvance(info, (int)cp, (int)cps[i + 1]) * a->scale;
  }
}

void TextEngine::drawAligned(Canvas& canvas, FontFace face, float size, const Rect& box, float baselineY,
                             const std::string& text, Color color, TextAlign align, float tracking) const {
  float w = measure(face, size, text, tracking);
  float x = box.x;
  if (align == TextAlign::Center) x = box.x + (box.w - w) * 0.5f;
  else if (align == TextAlign::Right) x = box.right() - w;
  draw(canvas, face, size, x, baselineY, text, color, tracking);
}

void TextEngine::drawEllipsized(Canvas& canvas, FontFace face, float size, float x, float baselineY,
                                float maxWidth, const std::string& text, Color color) const {
  if (measure(face, size, text) <= maxWidth) {
    draw(canvas, face, size, x, baselineY, text, color);
    return;
  }
  const std::string ell = "\xE2\x80\xA6";
  float ew = measure(face, size, ell);
  std::string out;
  float w = 0;
  std::vector<uint32_t> cps = decodeUtf8(text);
  for (uint32_t cp : cps) {
    std::string ch;
    if (cp < 0x80) ch.push_back((char)cp);
    else if (cp < 0x800) {
      ch.push_back((char)(0xC0 | (cp >> 6)));
      ch.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
      ch.push_back((char)(0xE0 | (cp >> 12)));
      ch.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
      ch.push_back((char)(0x80 | (cp & 0x3F)));
    }
    float cw = measure(face, size, ch);
    if (w + cw + ew > maxWidth) break;
    out += ch;
    w += cw;
  }
  draw(canvas, face, size, x, baselineY, out + ell, color);
}

std::vector<std::string> TextEngine::wrap(FontFace face, float size, const std::string& text,
                                          float maxWidth) const {
  std::vector<std::string> lines;
  for (const std::string& paragraph : split(text, '\n')) {
    if (paragraph.empty()) {
      lines.push_back("");
      continue;
    }
    std::vector<std::string> words = split(paragraph, ' ');
    std::string cur;
    for (const std::string& w : words) {
      std::string candidate = cur.empty() ? w : cur + " " + w;
      if (measure(face, size, candidate) <= maxWidth || cur.empty()) {
        cur = candidate;
      } else {
        lines.push_back(cur);
        cur = w;
      }
    }
    if (!cur.empty()) lines.push_back(cur);
  }
  return lines;
}

}  // namespace stf
