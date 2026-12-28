#pragma once
#include "WifiManager.h"

namespace pumpomat {
// Private TFT channel. Never include the setup secret in HTTP status or logs.
enum class WifiAction { None, Setup, Cancel, Renew, Reconnect, Forget, Enable, Disable, Reset };
enum class WifiScreen { Status, Menu, Code, Help, Confirm };
struct WifiUi {
  WifiAction pending=WifiAction::None;
  WifiState state=WifiState::Off;
  WifiError error=WifiError::None;
  bool available=false,simulated=false,saved=false,internet=false,synced=false;
  int signal=0;
  char ssid[33]={},address[16]={};
  // Generated ASCII letters, digits and hyphens only. Never the router password.
  char hotspot[15]={},password[11]={};
  // Simulator only. A short-lived URL is as private as the setup password.
  bool phoneMode=false;
  char setupUrl[80]={};
  unsigned seconds=0,revision=0;
  bool setup() const { return state==WifiState::Setup || state==WifiState::Testing; }
  bool online() const { return state==WifiState::Online; }
};
}
