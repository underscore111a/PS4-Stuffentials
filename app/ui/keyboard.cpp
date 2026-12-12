// PS4 Stuffentials - on-screen keyboard for text entry without a physical one.
// SPDX-License-Identifier: GPL-2.0-or-later
#include "ui/keyboard.h"

#include <algorithm>
#include <cmath>

#include "core/util.h"
#include "ui/theme.h"

namespace stf {
namespace {
constexpr float kKeyH = 62.f;
constexpr float kKeyGap = 10.f;
constexpr float kRowGap = 10.f;
}  // namespace

void Keyboard::open(const std::string& title, const std::string& initial, int maxLength,
                    const std::string& hint) {
  open_ = true;
  confirmed_ = false;
  shift_ = false;
  title_ = title;
  hint_ = hint;
  text_ = initial;
  maxLength_ = maxLength;
  focusRow_ = 1;
  focusIndex_ = 0;
  caretBlink_ = 0;
}

void Keyboard::close() {
  open_ = false;
  confirmed_ = false;
}

void Keyboard::buildKeys(const TextEngine& text, const Rect& panel) {
  (void)text;
  keys_.clear();
  rows_.clear();
  const float padX = 34.f;
  float contentW = panel.w - padX * 2;
  // 10 units fit each row; unit = one standard key plus one gap.
  auto unitW = [&]() { return (contentW - kKeyGap * 9.f) / 10.f; };

  struct RowDef {
    std::string chars;
    std::vector<std::pair<KeyKind, std::string>> extra;  // (kind, label)
  };
  std::string letters = shift_ ? "QWERTYUIOPASDFGHJKLZXCVBNM" : "qwertyuiopasdfghjklzxcvbnm";
  std::vector<RowDef> defs;
  defs.push_back({std::string("1234567890"), {}});
  defs.push_back({letters.substr(0, 10), {}});
  defs.push_back({letters.substr(10, 9), {}});
  defs.push_back({letters.substr(19, 7), {{KeyKind::Backspace, "Del"}}});
  defs.push_back({std::string("-_.:/?&=#@"), {}});
  defs.push_back({"", {{KeyKind::Shift, "Shift"},
                       {KeyKind::Space, "Space"},
                       {KeyKind::Clear, "Clear"},
                       {KeyKind::Cancel, "Cancel"},
                       {KeyKind::Done, "Done"}}});

  float y = panel.y + 132.f;
  for (size_t r = 0; r < defs.size(); r++) {
    const RowDef& def = defs[r];
    std::vector<Key> rowKeys;
    float totalUnits = (float)def.chars.size();
    for (const auto& e : def.extra) {
      switch (e.first) {
        case KeyKind::Backspace: totalUnits += 1.5f; break;
        case KeyKind::Shift: totalUnits += 1.4f; break;
        case KeyKind::Space: totalUnits += 4.4f; break;
        case KeyKind::Clear: totalUnits += 1.4f; break;
        case KeyKind::Cancel: totalUnits += 1.5f; break;
        case KeyKind::Done: totalUnits += 1.6f; break;
        default: totalUnits += 1.f; break;
      }
    }
    float gapTotal = kKeyGap * (totalUnits - 1.f);
    float unit = (contentW - gapTotal) / totalUnits;
    float x = panel.x + padX;
    int idx = 0;
    for (char c : def.chars) {
      Key k;
      k.kind = KeyKind::Char;
      k.label.assign(1, c);
      k.value.assign(1, c);
      k.rect = Rect(x, y, unit, kKeyH);
      k.row = (int)r;
      k.index = idx++;
      keys_.push_back(k);
      rowKeys.push_back(k);
      x += unit + kKeyGap;
    }
    for (const auto& e : def.extra) {
      float w = unit;
      switch (e.first) {
        case KeyKind::Backspace: w = unit * 1.5f; break;
        case KeyKind::Shift: w = unit * 1.4f; break;
        case KeyKind::Space: w = unit * 4.4f; break;
        case KeyKind::Clear: w = unit * 1.4f; break;
        case KeyKind::Cancel: w = unit * 1.5f; break;
        case KeyKind::Done: w = unit * 1.6f; break;
        default: break;
      }
      Key k;
      k.kind = e.first;
      k.label = e.second;
      k.rect = Rect(x, y, w, kKeyH);
      k.row = (int)r;
      k.index = idx++;
      if (e.first == KeyKind::Done && !confirmed_) k.label = "Done";
      keys_.push_back(k);
      rowKeys.push_back(k);
      x += w + kKeyGap;
    }
    RowRange range;
    range.first = (int)keys_.size() - (int)rowKeys.size();
    range.last = (int)keys_.size() - 1;
    rows_.push_back(range);
    y += kKeyH + kRowGap;
  }
}

void Keyboard::press(const Key& key) {
  switch (key.kind) {
    case KeyKind::Char:
      if ((int)text_.size() < maxLength_) {
        char c = key.value.empty() ? '?' : key.value[0];
        if (shift_ && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        text_.push_back(c);
      }
      break;
    case KeyKind::Space:
      if ((int)text_.size() < maxLength_) text_.push_back(' ');
      break;
    case KeyKind::Backspace:
      if (!text_.empty()) text_.pop_back();
      break;
    case KeyKind::Clear:
      text_.clear();
      break;
    case KeyKind::Shift:
      shift_ = !shift_;
      break;
    case KeyKind::Cancel:
      open_ = false;
      confirmed_ = false;
      break;
    case KeyKind::Done:
      confirmed_ = true;
      open_ = false;
      break;
  }
  caretBlink_ = 0;
}

bool Keyboard::update(const InputFrame& in) {
  if (!open_) return false;

  if (in.pressedBtn(Button::Circle)) {
    open_ = false;
    confirmed_ = false;
    return false;
  }
  for (char c : in.text) {
    if ((unsigned char)c >= 0x20 && (unsigned char)c != 0x7F && (int)text_.size() < maxLength_)
      text_.push_back(c);
  }
  if (in.backspace && !text_.empty()) text_.pop_back();
  if (in.enter) {
    confirmed_ = true;
    open_ = false;
    return false;
  }

  if (keys_.empty()) return true;
  RowRange& row = rows_[(size_t)focusRow_];
  if (in.pressedBtn(Button::Left)) focusIndex_ = std::max(0, focusIndex_ - 1);
  if (in.pressedBtn(Button::Right))
    focusIndex_ = std::min(row.last - row.first, focusIndex_ + 1);
  if (in.pressedBtn(Button::Up) || in.pressedBtn(Button::Down)) {
    int dir = in.pressedBtn(Button::Up) ? -1 : 1;
    int targetRow = focusRow_ + dir;
    if (targetRow < 0) targetRow = 0;
    if (targetRow >= (int)rows_.size()) targetRow = (int)rows_.size() - 1;
    int targetCount = rows_[(size_t)targetRow].last - rows_[(size_t)targetRow].first;
    focusRow_ = targetRow;
    focusIndex_ = std::min(focusIndex_, targetCount - 1);
  }
  focusIndex_ = std::max(0, focusIndex_);
  RowRange& current = rows_[(size_t)focusRow_];
  focusIndex_ = std::min(focusIndex_, current.last - current.first);

  if (in.pressedBtn(Button::Cross)) {
    int global = current.first + focusIndex_;
    if (global >= 0 && global < (int)keys_.size()) press(keys_[(size_t)global]);
  }
  if (in.pressedBtn(Button::Triangle)) {
    shift_ = !shift_;
    keys_.clear();  // rebuilt on the next draw
  }
  return open_;
}

void Keyboard::draw(Painter& p, const Rect& area, float phase) {
  if (!open_) return;
  Canvas& c = p.canvas();
  Rect panel(area.cx() - 560.f, area.cy() - 330.f, 1120.f, 660.f);
  panel = panel.intersect(area);
  c.shadow(panel, 26.f, 42.f, rgba(0x000000, 0.55f), 18.f);
  p.panel(panel, theme::kPanel, theme::kBorderHi, 24.f);

  Rect titleBox(panel.x + 34.f, panel.y + 26.f, panel.w - 68.f, 40.f);
  p.text(titleBox, FontFace::SemiBold, 26.f, title_.empty() ? "Enter text" : title_, theme::kText);
  p.icon(Icon::Keyboard, Rect(panel.right() - 70.f, panel.y + 22.f, 34.f, 34.f), theme::kTextFaint, 2.f);

  Rect field(panel.x + 34.f, panel.y + 74.f, panel.w - 68.f, 46.f);
  p.panel(field, theme::kPanelSoft, theme::kBorderHi, 10.f);
  std::string shown = text_;
  float avail = field.w - 24.f;
  // Show the tail of the text when it does not fit.
  if (p.width(FontFace::Regular, 22.f, shown) > avail) {
    size_t start = 0;
    while (start < shown.size() && p.width(FontFace::Regular, 22.f, shown.substr(start)) > avail) start++;
    shown = "\xE2\x80\xA6" + shown.substr(start);
  }
  p.text(Rect(field.x + 12.f, field.y, avail, field.h), FontFace::Regular, 22.f, shown,
         text_.empty() ? theme::kTextFaint : theme::kText);
  if (text_.empty()) {
    // Placeholder drawn only when empty.
    p.text(Rect(field.x + 12.f, field.y, avail, field.h), FontFace::Regular, 22.f,
           hint_.empty() ? "Type a value" : hint_, theme::kTextFaint);
  }
  if (!text_.empty() && std::fmod(phase, 1.0f) < 0.55f) {
    float w = p.width(FontFace::Regular, 22.f, shown);
    float x = field.x + 12.f + std::min(avail, w + 3.f);
    c.fillRect(Rect(x, field.y + 11.f, 2.f, field.h - 22.f), theme::kAccent);
  }

  if (keys_.empty()) buildKeys(p.text(), panel);

  int focusRow = std::max(0, std::min(focusRow_, (int)rows_.size() - 1));
  int focusGlobal = rows_[(size_t)focusRow].first + focusIndex_;
  for (const Key& k : keys_) {
    bool focused = (&k - keys_.data()) == focusGlobal;
    Color fill = theme::kPanelHi;
    Color textColor = theme::kText;
    Color border = theme::kBorder;
    if (k.kind == KeyKind::Done) {
      fill = focused ? theme::kAccent : theme::kAccentDeep;
      textColor = theme::kTextOnAccent;
      border = focused ? theme::kAccent : theme::kAccentDeep;
    } else if (k.kind == KeyKind::Cancel) {
      fill = focused ? rgba(0xFF5C7A, 0.20f) : theme::kPanelHi;
      textColor = focused ? theme::kDanger : theme::kTextDim;
    } else if (k.kind == KeyKind::Shift && shift_) {
      fill = rgba(0x5B76FF, 0.28f);
      textColor = theme::kAccent;
    } else if (focused) {
      fill = theme::kAccent;
      textColor = theme::kTextOnAccent;
      border = theme::kAccent;
    }
    c.fillRoundRect(k.rect, 12.f, fill);
    if (focused) {
      c.strokeRoundRect(k.rect, 12.f, withAlpha(theme::kTextOnAccent, 0.55f), 2.f);
    } else {
      c.strokeRoundRect(k.rect, 12.f, border, 1.f);
    }
    float size = k.label.size() > 1 ? 17.f : 22.f;
    p.text(k.rect, k.label.size() > 1 ? FontFace::Medium : FontFace::SemiBold, size, k.label, textColor,
           TextAlign::Center);
  }

  float hintY = panel.bottom() - 46.f;
  p.hint(panel.x + 36.f, hintY, Button::Cross, "Type", theme::kTextDim);
  p.hint(panel.x + 190.f, hintY, Button::Triangle, "Shift", theme::kTextDim);
  p.hint(panel.x + 360.f, hintY, Button::Circle, "Cancel", theme::kTextDim);
  std::string count = std::to_string(text_.size()) + " / " + std::to_string(maxLength_);
  p.text(Rect(panel.right() - 240.f, hintY - 18.f, 204.f, 36.f), FontFace::Regular, 14.f, count,
         theme::kTextFaint, TextAlign::Right);
}

}  // namespace stf
