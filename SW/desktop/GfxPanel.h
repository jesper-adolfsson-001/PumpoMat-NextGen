#pragma once
#include <QStringList>
#include "Hal.h"
#include <Adafruit_GFX.h>

// Separate drawing and presented buffers reproduce partial SPI transfers.
struct GfxPanel : pumpomat::Display {
  GFXcanvas16 screen{160, 128};
  virtual unsigned char* scanLine(int row) = 0;
  uint64_t revision = 0;
  QStringList labels;
  void keyLabels(const char* a,const char* b,const char* c) override {
    labels=QStringList{a,b,c};
  }

  GfxPanel() {
    if (!screen.getBuffer()) throw std::bad_alloc();
  }
  bool buffered() const override { return true; }
  void present(int x, int y, int width, int height) override;
  void introFont(bool enabled) override;
  void compactFont(bool enabled) override;
  void fillScreen(uint16_t color) override {
    screen.fillScreen(color);
  }
  void drawPixel(int x, int y, uint16_t color) override {
    screen.drawPixel(x, y, color);
  }
  void drawFastVLine(int x, int y, int height, uint16_t color) override {
    screen.drawFastVLine(x, y, height, color);
  }
  void drawFastHLine(int x, int y, int width, uint16_t color) override {
    screen.drawFastHLine(x, y, width, color);
  }
  void drawLine(int x, int y, int x2, int y2, uint16_t color) override {
    screen.drawLine(x, y, x2, y2, color);
  }
  void fillRect(int x, int y, int w, int h, uint16_t color) override {
    screen.fillRect(x, y, w, h, color);
  }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t color) override {
    screen.drawRoundRect(x, y, w, h, r, color);
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t color) override {
    screen.fillRoundRect(x, y, w, h, r, color);
  }
  void fillTriangle(int x, int y, int x2, int y2, int x3, int y3, uint16_t color) override {
    screen.fillTriangle(x, y, x2, y2, x3, y3, color);
  }
  void fillCircle(int x, int y, int r, uint16_t color) override {
    screen.fillCircle(x, y, r, color);
  }
  void setTextColor(uint16_t foreground, uint16_t background) override {
    screen.setTextColor(foreground, background);
  }
  void setCursor(int x, int y) override {
    screen.setCursor(x, y);
  }
  void print(const char* text) override {
    screen.print(text);
  }
};
