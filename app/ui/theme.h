// PS4 Stuffentials - visual language: palette, metrics, typography scale.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "gfx/canvas.h"
#include "gfx/font.h"

namespace stf {
namespace theme {

// Surfaces
inline const Color kBg{0x0A0C11};
inline const Color kBgDeep{0x07090D};
inline const Color kPanel{0x121722};
inline const Color kPanelHi{0x171E2B};
inline const Color kPanelSoft{0x0F141D};
inline const Color kBorder{0x232C3D};
inline const Color kBorderHi{0x323E55};
inline const Color kOverlay{0x05070B, 200};

// Text
inline const Color kText{0xE9EDF6};
inline const Color kTextDim{0x9AA5BA};
inline const Color kTextFaint{0x66718A};
inline const Color kTextOnAccent{0xFFFFFF};

// Accents
inline const Color kAccent{0x5B76FF};
inline const Color kAccentDeep{0x3F55E0};
inline const Color kAccent2{0x9A6BFF};
inline const Color kSuccess{0x3FDD9A};
inline const Color kWarning{0xFFB84D};
inline const Color kDanger{0xFF5C7A};
inline const Color kInfo{0x53C8FF};

// PlayStation button colours
inline const Color kBtnCross{0x7FB2FF};
inline const Color kBtnCircle{0xFF7A8E};
inline const Color kBtnSquare{0xF2A0D0};
inline const Color kBtnTriangle{0x6FE3C0};

// Metrics
constexpr float kSidebarW = 296.f;
constexpr float kContentX = kSidebarW + 60.f;
constexpr float kContentW = 1920.f - kContentX - 60.f;
constexpr float kHeaderH = 168.f;
constexpr float kFooterH = 76.f;
constexpr float kRadius = 18.f;
constexpr float kRadiusSm = 12.f;
constexpr float kGap = 24.f;

// Type scale
constexpr float kDisplay = 52.f;
constexpr float kTitle = 40.f;
constexpr float kHeading = 26.f;
constexpr float kBody = 19.f;
constexpr float kSmall = 16.f;
constexpr float kTiny = 13.f;

// Section accent colours (used for per-page identity).
Color sectionAccent(int sectionIndex);

}  // namespace theme
}  // namespace stf
