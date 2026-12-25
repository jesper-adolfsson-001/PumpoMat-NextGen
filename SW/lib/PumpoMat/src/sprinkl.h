#pragma once

#include "Hal.h"

namespace sprinkl {
constexpr int durationMs = 4000;
void drawDrop(pumpomat::Display& canvas, int x, int y);
void draw(pumpomat::Display& canvas, int elapsed);
}
