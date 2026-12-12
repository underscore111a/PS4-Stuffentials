// PS4 Stuffentials - on-screen keyboard for text entry without a physical one.
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <vector>

#include "platform/platform.h"
#include "ui/ui.h"

namespace stf {

class Keyboard {
 public:
  void open(const std::string& title, const std::string& initial, int maxLength = 220,
            const std::string& hint = "");
  void close();
  bool isOpen() const { return open_; }

  // Consumes navigation / typed characters. Returns true while still open.
  bool update(const InputFrame& in);

  // Draws the modal centred inside `area`.
  void draw(Painter& p, const Rect& area, float phase);

  const std::string& text() const { return text_; }
  const std::string& title() const { return title_; }
  bool confirmed() const { return confirmed_; }
  void clearConfirmed() { confirmed_ = false; }

 private:
  enum class KeyKind { Char, Space, Backspace, Clear, Shift, Done, Cancel };

  struct Key {
    KeyKind kind = KeyKind::Char;
    std::string label;
    std::string value;
    Rect rect;
    int row = 0;
    int index = 0;
  };

  struct RowRange { int first = 0; int last = 0; };

  void buildKeys(const TextEngine& text, const Rect& panel);
  void press(const Key& key);

  std::vector<Key> keys_;
  std::vector<RowRange> rows_;
  bool open_ = false;
  bool confirmed_ = false;
  bool shift_ = false;
  std::string title_;
  std::string hint_;
  std::string text_;
  int maxLength_ = 220;
  int focusRow_ = 0;
  int focusIndex_ = 0;
  int phase_ = 0;
  float caretBlink_ = 0;
};

}  // namespace stf
