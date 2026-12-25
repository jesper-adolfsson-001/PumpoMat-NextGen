#include "sprinkl.h"
#include <cmath>
#include <cstdlib>
#include <initializer_list>

namespace sprinkl {
namespace {
constexpr uint16_t navy = 0x0864;
constexpr uint16_t lime = 0xbfc6;
constexpr uint16_t aqua = 0x35ff;
constexpr uint16_t foam = 0xdfff;

float ease(int time, int start, int duration) {
  float t = float(time - start) / duration;
  if (t < 0) t = 0;
  if (t > 1) t = 1;
  return t * t * (3 - 2 * t);
}

void lawn(pumpomat::Display& g, int y) {
  // Each scanline cuts through a diamond. The two soil faces meet at x=80.
  for (int i = 0; i < 62; ++i) {
    int top = y + i * 22 / 61;
    int bottom = y + 44 - i * 22 / 61;
    for (int side : {-1, 1}) {
      int x = 80 + side * i;
      g.drawFastVLine(x, bottom, 11, side < 0 ? 0x92e6 : 0x59e5);
      g.drawFastVLine(x, bottom, 5, side < 0 ? 0x3547 : 0x13c7);
      if (i % 7 == 3) g.drawPixel(x, bottom + 7, 0xc48b);
      for (int row = top; row <= bottom; ++row) {
        bool stripe = ((row - top + (side < 0 ? 2 * (top - y) : 0)) / 6) % 2;
        g.drawPixel(x, row, stripe ? 0x66c6 : 0x56a6);
      }
      g.drawPixel(x, top, lime);
    }
  }
}

void grass(pumpomat::Display& g, int y, int time, bool foreground) {
  for (int i = 0; i < 84; ++i) {
    int dx = (i * 43 % 109) - 54;
    int depth = 19 - std::abs(dx) * 22 / 61;
    int dy = (i * 73 + 9) % (2 * depth + 1) - depth;
    if ((dy > 4) != foreground || (std::abs(dx) < 14 && abs(dy) < 6)) continue;
    int x = 80 + dx;
    int base = y + 22 + dy;
    int height = 2 + i % 3;
    if (i % 4 == 0) {
      height += int((5 + i % 6) * ease(time, 1600 + i * 11, 650));
    }
    int sway = int(1.6f * sinf(time * 0.005f + i));
    g.drawLine(x, base, x - 2 + sway, base - height, 0x1c05);
    g.drawLine(x, base, x + 2 + sway, base - height + 1, lime);
    if (height > 5) g.drawLine(x, base, x + sway, base - height - 2, 0x8fe6);
  }
}

void sprinkler(pumpomat::Display& g, int base, int rise) {
  g.fillRoundRect(69, base - 3, 25, 7, 3, 0x2426);
  g.fillRoundRect(70, base - 4, 21, 7, 3, 0x1083);
  int top = base - rise;
  g.fillRect(74, top, 13, rise, 0x1926);
  g.fillRect(76, top, 3, rise, 0x6370);
  g.fillRoundRect(71, top - 5, 19, 8, 3, 0x0863);
  g.drawFastHLine(73, top - 5, 15, 0x94d3);
  g.drawFastHLine(72, top, 17, aqua);
  g.drawFastHLine(74, top, 4, foam);
}

void spray(pumpomat::Display& g, int time, int nozzle) {
  for (int side : {-1, 1}) {
    for (int jet = 0; jet < 3; ++jet) {
      int age = time - 1050 - jet * 95;
      if (age < 0) continue;
      int flight = 650 - jet * 65;
      float reach = 51 - jet * 10 + 5 * sinf(age * 0.004f + side);
      for (int i = 0; i < 40; ++i) {
        float t = i / 39.0f;
        if (t * flight > age) break;
        int phase = (age / 16 + 40 - i) % 10;
        if (i > 8 && phase > (i < 25 ? 6 : 3)) continue;
        int x = 80 + side * (8 + int(reach * t));
        int y = nozzle + int((13 + jet * 7) * t - (98 - jet * 21) * t * (1 - t));
        g.drawFastVLine(x, y, 2, phase < 2 ? foam : aqua);
        if (i == 39) {
          g.drawPixel(x - 2, y - 2, foam);
          g.drawPixel(x + 2, y - 1, foam);
        }
      }
    }
  }
}
}  // namespace

void drawDrop(pumpomat::Display& g, int x, int y) {
  g.fillTriangle(x, y - 10, x - 5, y, x + 5, y, aqua);
  g.fillCircle(x, y, 5, aqua);
  g.drawFastVLine(x - 2, y - 2, 3, foam);
}

void draw(pumpomat::Display& g, int elapsed) {
  g.fillScreen(navy);
  int y = 33 + int(96 * (1 - ease(elapsed, 0, 480)));
  lawn(g, y);
  grass(g, y, elapsed, false);
  int rise = int(18 * ease(elapsed, 480, 540));
  sprinkler(g, y + 22, rise);
  grass(g, y, elapsed, true);
  spray(g, elapsed, y + 22 - rise);
  if (elapsed >= 2600) {
    int baseline = 112 + int(36 * (1 - ease(elapsed, 2600, 440)));
    g.introFont(true);
    g.setTextColor(lime, lime);
    g.setCursor(31, baseline);
    g.print("Sprinkl");
    g.introFont(false);
    int drop = baseline - 5 - int(19 * (1 - ease(elapsed, 3040, 240))
                                  + 5 * sinf(3.14159265358979323846 * ease(elapsed, 3280, 320)));
    drawDrop(g, 122, drop);
  }
}
}  // namespace sprinkl
