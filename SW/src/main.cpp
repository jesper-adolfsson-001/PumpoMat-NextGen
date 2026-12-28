#include <Arduino.h>
#include "Esp32Hal.h"

bool beginNetwork();
void pollNetwork(pumpomat::Network& live,pumpomat::WifiUi& ui);

namespace {
pumpomat::Network network;
bool enabled = false;
Esp32Hal board;
pumpomat::Application application(board);
}

void setup() {
  application.setup();
  enabled = beginNetwork();
  if (enabled) application.attachNetwork(network);
}
void loop() {
  if (enabled) pollNetwork(network,board.wifi);
  application.loop();
}
