#pragma once
#include <M5Unified.h>

// Portrait screen helpers (135 x 240).
namespace ui {

// One centred line at height y.
inline void line(const char* text, int y, int size, int color) {
  M5.Display.setTextSize(size);
  M5.Display.setTextColor(color, TFT_BLACK);
  M5.Display.setTextDatum(top_center);
  M5.Display.drawString(text, M5.Display.width() / 2, y);
  M5.Display.setTextDatum(top_left);
}

// Small grey hints at the bottom.
inline void footer(const char* first, const char* second = nullptr) {
  line(first, second ? 212 : 224, 1, TFT_DARKGREY);
  if (second) line(second, 226, 1, TFT_DARKGREY);
}

}  // namespace ui
