#pragma once
#include "Hal.h"

namespace sil {
// Run the normal buffered startup path. A GUI supplies its own RGB565
// Display to Runtime. Headless runs only need the text stream.
struct HeadlessDisplay : pumpomat::Display {
  bool buffered() const override { return true; }
  void present(int, int, int, int) override {}
  void fillScreen(uint16_t) override {}
  void drawPixel(int, int, uint16_t) override {}
  void drawFastVLine(int, int, int, uint16_t) override {}
  void drawFastHLine(int, int, int, uint16_t) override {}
  void drawLine(int, int, int, int, uint16_t) override {}
  void fillRect(int, int, int, int, uint16_t) override {}
  void drawRoundRect(int, int, int, int, int, uint16_t) override {}
  void fillRoundRect(int, int, int, int, int, uint16_t) override {}
  void fillTriangle(int, int, int, int, int, int, uint16_t) override {}
  void fillCircle(int, int, int, uint16_t) override {}
  void introFont(bool) override {}
  void setTextColor(uint16_t, uint16_t) override {}
  void setCursor(int, int) override {}
  void print(const char*) override {}
};
}  // namespace sil
