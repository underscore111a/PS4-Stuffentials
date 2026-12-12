// PS4 Stuffentials - image loading helpers (stb_image).
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "gfx/canvas.h"

namespace stf {

struct Bitmap {
  int width = 0;
  int height = 0;
  std::vector<uint32_t> pixels;  // ARGB8888

  bool empty() const { return width <= 0 || height <= 0 || pixels.empty(); }
};

bool loadBitmap(const std::string& path, Bitmap& out, std::string* error = nullptr);
bool decodeBitmap(const uint8_t* data, size_t len, Bitmap& out, std::string* error = nullptr);
// Scales with bilinear filtering into a new bitmap.
Bitmap scaleBitmap(const Bitmap& src, int width, int height);
// Crops (centre-weighted) then scales to fill the exact rect ratio.
Bitmap coverBitmap(const Bitmap& src, int width, int height);

// Draw helper that uses the canvas image blitter.
void drawBitmap(Canvas& canvas, const Bitmap& bmp, const Rect& dst, float radius = 0, float alpha = 1.0f);

}  // namespace stf
