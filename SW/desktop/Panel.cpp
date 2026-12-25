#include "GfxPanel.h"
#include <QRect>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>

void GfxPanel::compactFont(bool enabled) {
  screen.setFont(enabled ? &FreeSansBold9pt7b : nullptr);
}

void GfxPanel::introFont(bool enabled) {
  screen.setFont(enabled ? &FreeSansBold12pt7b : nullptr);
}

void GfxPanel::present(int x, int y, int width, int height) {
  const QRect area = QRect(x, y, width, height).intersected(QRect(0,0,160,128));
  if (area.isEmpty()) return;
  for (int row = area.top(); row <= area.bottom(); ++row) {
    memcpy(scanLine(row) + area.left() * 2,
           screen.getBuffer() + row * 160 + area.left(), area.width() * 2);
  }
  ++revision;
}
