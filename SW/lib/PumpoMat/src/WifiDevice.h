#pragma once
#include "WifiUi.h"
#include <cstring>

namespace pumpomat {
// Byte-only NVS format, independent of compiler enum and bool layout.
struct WifiRecord {
  uint8_t version=1,enabled=1;
  WifiCredentials network;
  bool decode(WifiConfig& out) const {
    if (version!=1 || enabled>1 ||
        ((network.ssid[0] || network.password[0]) && !network.valid())) return false;
    out.enabled=enabled!=0;
    out.network=network;
    return true;
  }
};
static_assert(sizeof(WifiRecord)==99,"Update NVS format version when changing record layout");

// Access under the firmware snapshot lock. Keep the action visible until the
// worker publishes its result. Reset may supersede a request already in flight.
class WifiMailbox {
  WifiUi published;
  WifiAction request=WifiAction::None,shown=WifiAction::None;
 public:
  void poll(WifiUi& ui) {
    if (ui.pending!=shown) request=ui.pending;
    ui=published;
    ui.pending=shown=request;
  }
  WifiAction action() const { return request; }
  void publish(WifiAction handled,WifiUi next) {
    if (request==handled) request=WifiAction::None;
    next.revision=published.revision;
    if (webChanged(next.web,published.web) || handled!=WifiAction::None || next.state!=published.state || next.error!=published.error ||
        next.available!=published.available || next.saved!=published.saved ||
        next.signal!=published.signal || next.synced!=published.synced ||
        next.seconds!=published.seconds || std::strcmp(next.ssid,published.ssid) ||
        std::strcmp(next.address,published.address)) ++next.revision;
    published=next;
  }
};
}
