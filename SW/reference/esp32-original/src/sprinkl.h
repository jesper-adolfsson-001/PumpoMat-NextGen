#pragma once

#include <Adafruit_GFX.h>

namespace sprinkl {
constexpr int durationMs = 4000;
void draw(GFXcanvas16& canvas, int elapsed);
}
