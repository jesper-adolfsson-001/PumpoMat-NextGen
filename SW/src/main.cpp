#include <Arduino.h>
#include "Esp32Hal.h"
#include "EspOta.h"

bool beginNetwork();
void pollForecast(pumpomat::Application&,const pumpomat::Network&,pumpomat::ForecastRefresh&);
void pollNetwork(pumpomat::Network& live,pumpomat::WifiUi& ui);

namespace {
pumpomat::Network network;
bool enabled = false;
Esp32Hal board;
pumpomat::Application application(board);
}

void setup() {
  espota::startup();
  board.inhibited=espota::trial();
  application.setup();
  board.forecast.useLive();
  enabled = beginNetwork();
  if (enabled) application.attachNetwork(network);
  if (board.inhibited) {
    if (!espota::confirm(enabled,board.settingsReadable && !application.settingsFault(),
                         board.safeOutputs())) {
      board.recovery();
      for (;;) delay(1000);
    }
    board.inhibited=false;
  }
}
void loop() {
  if (enabled) {
    pollNetwork(network,board.wifi);
    if (!application.firmwareUpdate().pending()) pollForecast(application,network,board.forecast);
  }
  application.loop();
  espota::controller(application);
}
