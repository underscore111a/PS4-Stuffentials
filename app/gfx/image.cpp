// PS4 Stuffentials - image loading helpers (stb_image).
// SPDX-License-Identifier: GPL-2.0-or-later
#include "gfx/image.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb_image.h"

#include "core/util.h"

namespace stf {

bool decodeBitmap(const uint8_t* data, size_t len, Bitmap& out, std::string* error) {
  int w = 0, h = 0, channels = 0;
  uint8_t* px = stbi_load_from_memory(data, (int)len, &w, &h, &channels, 4);
  if (!px) {
    if (error) *error = stbi_failure_reason() ? stbi_failure_reason() : "decode failed";
    return false;
  }
  out.width = w;
  out.height = h;
  out.pixels.resize((size_t)w * h);
  for (size_t i = 0; i < out.pixels.size(); i++) {
    uint8_t r = px[i * 4 + 0], g = px[i * 4 + 1], b = px[i * 4 + 2], a = px[i * 4 + 3];
    out.pixels[i] = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  }
  stbi_image_free(px);
  return true;
}

bool loadBitmap(const std::string& path, Bitmap& out, std::string* error) {
  std::string data;
  if (!readFile(path, data)) {
    if (error) *error = "cannot read " + path;
    return false;
  }
  return decodeBitmap((const uint8_t*)data.data(), data.size(), out, error);
}

Bitmap scaleBitmap(const Bitmap& src, int width, int height) {
  Bitmap out;
  if (src.empty() || width <= 0 || height <= 0) return out;
  out.width = width;
  out.height = height;
  out.pixels.resize((size_t)width * height);
  float sx = (float)src.width / width;
  float sy = (float)src.height / height;
  for (int y = 0; y < height; y++) {
    float fy = ((float)y + 0.5f) * sy - 0.5f;
    int y0 = (int)std::floor(fy);
    float ty = fy - y0;
    int y0c = std::max(0, std::min(y0, src.height - 1));
    int y1c = std::max(0, std::min(y0 + 1, src.height - 1));
    for (int x = 0; x < width; x++) {
      float fx = ((float)x + 0.5f) * sx - 0.5f;
      int x0 = (int)std::floor(fx);
      float tx = fx - x0;
      int x0c = std::max(0, std::min(x0, src.width - 1));
      int x1c = std::max(0, std::min(x0 + 1, src.width - 1));
      uint32_t p00 = src.pixels[(size_t)y0c * src.width + x0c];
      uint32_t p10 = src.pixels[(size_t)y0c * src.width + x1c];
      uint32_t p01 = src.pixels[(size_t)y1c * src.width + x0c];
      uint32_t p11 = src.pixels[(size_t)y1c * src.width + x1c];
      auto ch = [&](int shift) {
        float a = (float)((p00 >> shift) & 0xFF), b = (float)((p10 >> shift) & 0xFF);
        float c = (float)((p01 >> shift) & 0xFF), d = (float)((p11 >> shift) & 0xFF);
        float top = a + (b - a) * tx, bot = c + (d - c) * tx;
        return (uint32_t)(top + (bot - top) * ty + 0.5f) & 0xFF;
      };
      out.pixels[(size_t)y * width + x] = (ch(24) << 24) | (ch(16) << 16) | (ch(8) << 8) | ch(0);
    }
  }
  return out;
}

Bitmap coverBitmap(const Bitmap& src, int width, int height) {
  if (src.empty() || width <= 0 || height <= 0) return Bitmap();
  float srcRatio = (float)src.width / (float)src.height;
  float dstRatio = (float)width / (float)height;
  Bitmap cropped;
  if (srcRatio > dstRatio) {
    int cw = (int)(src.height * dstRatio);
    int x0 = (src.width - cw) / 2;
    cropped.width = cw;
    cropped.height = src.height;
    cropped.pixels.resize((size_t)cw * src.height);
    for (int y = 0; y < src.height; y++) {
      std::memcpy(&cropped.pixels[(size_t)y * cw], &src.pixels[(size_t)y * src.width + x0], (size_t)cw * 4);
    }
  } else {
    int ch = (int)(src.width / dstRatio);
    int y0 = (src.height - ch) / 2;
    cropped.width = src.width;
    cropped.height = ch;
    cropped.pixels.assign(src.pixels.begin() + (size_t)y0 * src.width,
                          src.pixels.begin() + (size_t)(y0 + ch) * src.width);
  }
  return scaleBitmap(cropped, width, height);
}

void drawBitmap(Canvas& canvas, const Bitmap& bmp, const Rect& dst, float radius, float alpha) {
  if (bmp.empty()) return;
  canvas.image(bmp.pixels.data(), bmp.width, bmp.height, dst, radius, alpha);
}

}  // namespace stf
