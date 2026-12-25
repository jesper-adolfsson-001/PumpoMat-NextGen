#pragma once
#include <QImage>
#include "GfxPanel.h"

struct Panel final : GfxPanel {
  QImage pixels{160, 128, QImage::Format_RGB16};
  Panel() {
    if (pixels.isNull()) throw std::bad_alloc();
    pixels.fill(0);
  }
  unsigned char* scanLine(int row) override { return pixels.scanLine(row); }
};
