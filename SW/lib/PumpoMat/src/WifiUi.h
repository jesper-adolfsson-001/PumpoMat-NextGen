#pragma once
#include "WifiManager.h"
#include "WebAccess.h"

namespace pumpomat {
// Private TFT channel. Never include the setup secret in HTTP status or logs.
enum class WifiAction { None, Setup, Cancel, Renew, Reconnect, Forget, Enable, Disable, Reset,
  PairWeb, CancelWeb, GenerateWeb, TogglePassword, DisconnectWeb, ToggleWeb };
inline void webAction(WebAccess& auth,WifiAction action,uint64_t now,bool simulator) {
  switch (action) {
    case WifiAction::PairWeb: auth.pair(now); break;
    case WifiAction::CancelWeb: auth.cancelPair(); break;
    case WifiAction::GenerateWeb: auth.regenerate(); break;
    case WifiAction::TogglePassword: auth.toggle(false); break;
    case WifiAction::DisconnectWeb: auth.revoke(); break;
    case WifiAction::ToggleWeb: auth.toggle(true); break;
    case WifiAction::Reset: auth.revoke(); auth.reset(simulator); break;
    default: break;
  }
}
inline bool webChanged(const WebView& a,const WebView& b) {
  return a.ready!=b.ready || a.enabled!=b.enabled || a.locked!=b.locked || a.failed!=b.failed ||
    a.clients!=b.clients || a.seconds!=b.seconds || strcmp(a.password,b.password) || strcmp(a.url,b.url);
}
enum class WifiScreen { Status, Menu, Code, Help, Confirm };
struct WifiUi {
  WebView web;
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
