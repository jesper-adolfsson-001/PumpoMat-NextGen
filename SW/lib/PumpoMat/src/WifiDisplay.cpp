#include "PumpoMat.h"
#include "qr/qrcodegen.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint16_t white=0xffff,aqua=0x35ff,amber=0xfd60,muted=0xa617,teal=0x032e;

const char* label(const WifiUi& w) {
  if (!w.available) return "Unavailable";
  switch (w.state) {
    case WifiState::Off: return "Wi-Fi off";
    case WifiState::Online: return "Connected";
    case WifiState::Joining: return "Connecting...";
    case WifiState::Retry: return "Retrying...";
    case WifiState::Testing: return "Testing...";
    case WifiState::Setup: return "Setup active";
    case WifiState::StorageFault: return "Storage fault";
    default: return "No saved network";
  }
}

const char* reason(WifiError error) {
  switch (error) {
    case WifiError::Rejected: return "Wrong key";
    case WifiError::Missing: return "No router";
    case WifiError::Dhcp: return "DHCP error";
    case WifiError::Timeout: return "Timed out";
    case WifiError::Storage: return "Save failed";
    case WifiError::Lost: return "Link lost";
    case WifiError::None: return "";
    default: return "Try again";
  }
}

void drawCode(Display& d,const WifiUi& w,const char* url=nullptr) {
  // A version 4 URL fits the 160 x 128 display at two pixels per module.
  uint8_t scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(4)],code[sizeof(scratch)];
  char payload[56];
  snprintf(payload,sizeof(payload),"WIFI:T:WPA;S:%s;P:%s;;",w.hotspot,w.password);
  const bool link=url || w.phoneMode;
  const int version=link ? 4 : 3;
  if (!qrcodegen_encodeText(url ? url : w.phoneMode ? w.setupUrl : payload,scratch,code,
                            qrcodegen_Ecc_LOW,version,version,qrcodegen_Mask_AUTO,true)) return;
  const int n=qrcodegen_getSize(code),left=link ? 1 : 3,top=link ? 19 : 26;
  d.fillRect(left,top,2*(n+8),2*(n+8),white);
  for (int y=0;y<n;++y)
    for (int x=0;x<n;++x)
      if (qrcodegen_getModule(code,x,y)) d.fillRect(left+8+2*x,top+8+2*y,2,2,0);
}
}

void Dashboard::webPanel(const Navigation& nav,unsigned pressed) {
  if (!wifi || !wifi->web.ready) {
    text(5,40,"Access unavailable",amber);
    keys("Back","","",pressed);
    return;
  }
  const auto& v=wifi->web;
  char line[40];
  if (wifi->pending!=WifiAction::None) {
    text(5,40,"Updating...",muted);
    keys("","","",pressed);
  } else if (nav.wifiScreen==WifiScreen::Help) {
    text(6,27,"Web password",aqua);
    snprintf(line,sizeof(line),"%.16s",v.password);
    text(6,48,line,white);
    if (strlen(v.password)>16) text(6,62,v.password+16,white);
    text(6,86,"Hidden after 20 s",muted);
    keys("Back","","",pressed);
  } else if (nav.wifiScreen==WifiScreen::Code) {
    if (v.url[0]) {
      drawCode(d,*wifi,v.url);
      text(87,30,wifi->simulated ? "PC only" : "Scan once",aqua);
      snprintf(line,sizeof(line),"%u s",v.seconds);
      text(87,50,line,white);
      text(87,70,"Private",amber);
    } else text(5,42,"Used, offline or expired",muted);
    keys("Back","","",pressed);
  } else if (nav.wifiScreen==WifiScreen::Confirm) {
    const char* choices[]={v.locked ? "Allow public viewing?" : "Require password?",
      "Generate new password?", "Disconnect all clients?",v.enabled ? "Turn web server off?" : "Turn web server on?"};
    text(5,34,choices[nav.wifiRow-2],white);
    text(5,58,"Ends all sessions",amber);
    if (nav.wifiRow==2 && v.locked) text(5,76,"Read only without login",aqua);
    keys("Back","Yes","",pressed);
  } else {
    const char* rows[]={"Pair with QR","Show password",v.locked ? "Password required: ON" : "Password required: OFF",
                       "New password","Disconnect all",v.enabled ? "Web server: ON" : "Web server: OFF"};
    for (unsigned i=0;i<6;i++) {
      const unsigned bg=i==nav.wifiRow ? teal : 0;
      d.fillRect(2,20+12*i,156,12,bg);
      text(5,22+12*i,rows[i],white,bg);
    }
    snprintf(line,sizeof(line),"Sessions: %u",v.clients);
    text(5,96,v.failed ? "Save failed" : line,v.failed ? amber : aqua);
    keys("Back","Next",!nav.wifiRow && !v.enabled ? "" : "Open",pressed);
  }
}

void Application::wifiInput(bool left,bool middle,bool right) {
  auto* w=dashboard.wifi;
  if (!w || !w->available || w->state==WifiState::StorageFault) {
    if (left) nav.page=Page::Meters;
    return;
  }
  if (w->pending!=WifiAction::None) return;
  auto& screen=nav.wifiScreen;
  switch (screen) {
    case WifiScreen::Status:
      if (left) nav.page=Page::Meters;
      else if (middle) { screen=WifiScreen::Menu; nav.wifiRow=0; }
      else if (right) {
        if (w->state==WifiState::Off) w->pending=WifiAction::Enable;
        else {
          if (!w->setup() || (w->phoneMode && !w->setupUrl[0])) w->pending=WifiAction::Setup;
          screen=WifiScreen::Code;
        }
      }
      break;
    case WifiScreen::Menu:
      if (left) screen=WifiScreen::Status;
      else if (middle) nav.wifiRow=(nav.wifiRow+1)%3;
      else if (right) {
        if (nav.wifiRow==0 && w->saved && w->state!=WifiState::Off) w->pending=WifiAction::Reconnect;
        else if (nav.wifiRow==1 && w->saved) { screen=WifiScreen::Confirm; return; }
        else if (nav.wifiRow==2) w->pending=w->state==WifiState::Off ? WifiAction::Enable : WifiAction::Disable;
        else return;
        screen=WifiScreen::Status;
      }
      break;
    case WifiScreen::Confirm:
      if (left) screen=WifiScreen::Menu;
      else if (middle) { w->pending=WifiAction::Forget; screen=WifiScreen::Status; }
      break;
    case WifiScreen::Code:
    case WifiScreen::Help:
      if (left) { w->pending=WifiAction::Cancel; screen=WifiScreen::Status; }
      else if (middle && (!w->phoneMode || w->setupUrl[0])) screen=screen==WifiScreen::Help ? WifiScreen::Code : WifiScreen::Help;
      else if (right && w->state==WifiState::Setup) {
        screen=WifiScreen::Code;
        w->pending=WifiAction::Renew;
      }
      break;
  }
}

int Dashboard::wifiStrength() const {
  if (!wifi || !wifi->available || wifi->state==WifiState::Off) return -1;
  if (!wifi->online()) return 0;
  return wifi->signal>=-55 ? 3 : wifi->signal>=-75 ? 2 : 1;
}

void Dashboard::wifiRing(int y) {
  const int strength=wifiStrength();
  if (strength<0) return;
  // Three clockwise arcs with a clear gap around the five-pixel-radius LED.
  static constexpr char ring[][18]={
    "......22222......",
    "....222222222....",
    "...222.....222...",
    "..22.........22..",
    ".................",
    ".11...........33.",
    "11.............33",
    "11.............33",
    "11.............33",
    "11.............33",
    "11.............33",
    ".11...........33.",
    ".11...........33.",
    "..11.........33..",
    "...111.....333...",
    "....1111.3333....",
    "......11.33......"
  };
  for (int row=0;row<17;++row)
    for (int x=0;x<17;++x) {
      const char arc=ring[row][x];
      if (arc!='.') d.drawPixel(138+x,y-8+row,!strength ? amber : arc-'0'<=strength ? aqua : 0x3a49);
    }
}

void Dashboard::wifiPanel(const Navigation& nav,unsigned pressed) {
  if (!wifi || !wifi->available) {
#ifdef PUMPOMAT_SIL
    text(6,28,"Enable Virtual Wi-Fi",aqua);
    text(6,46,"Open Network... on PC",white);
    text(6,61,"Select Virtual Wi-Fi",white);
    text(6,76,"Use virtual routers",white);
    text(6,94,"Check power and Wi-Fi",muted);
#else
    text(6,40,"Setup unavailable",amber);
    text(6,58,"in this build",white);
#endif
    keys("Back","","",pressed);
    return;
  }
  const auto& w=*wifi;
  if (w.state==WifiState::StorageFault) {
    text(6,30,"Wi-Fi storage error",amber);
    text(6,51,w.simulated ? "Check Virtual Wi-Fi" : "Check ESP32 storage",white);
    if (w.simulated) text(6,65,"in Network on the PC",muted);
    keys("Back","","",pressed);
    return;
  }
  char line[48];
  if (w.pending!=WifiAction::None) {
    text(6,47,"Updating Wi-Fi...",aqua);
    keys("","","",pressed);
    return;
  }
  if (nav.wifiScreen==WifiScreen::Menu) {
    const char* items[]={"Reconnect","Forget network",w.state==WifiState::Off ? "Turn Wi-Fi on" : "Turn Wi-Fi off"};
    bool active=true;
    for (unsigned i=0;i<3;++i) {
      const bool allowed=i==2 || (w.saved && (i==1 || w.state!=WifiState::Off));
      const uint16_t bg=i==nav.wifiRow ? teal : 0;
      if (i==nav.wifiRow) active=allowed;
      d.fillRoundRect(4,24+i*23,152,20,3,bg);
      text(10,30+i*23,items[i],allowed ? white : muted,bg);
    }
    text(6,99,active ? label(w) : "Unavailable",muted);
    keys("Back","Next",active ? "Select" : "",pressed);
  } else if (nav.wifiScreen==WifiScreen::Confirm) {
    text(6,29,"Forget saved network?",amber);
    text(6,52,"You will need to set",white);
    text(6,66,"up Wi-Fi again.",white);
    keys("Cancel","Forget","",pressed);
  } else if (w.setup() && nav.wifiScreen!=WifiScreen::Status) {
    const bool help=nav.wifiScreen==WifiScreen::Help;
    if (w.phoneMode && !w.setupUrl[0]) {
      text(5,30,"Phone link unavailable",amber);
      text(5,48,"Check the PC adapter in",white);
      text(5,62,"Network > Virtual Wi-Fi",white);
      text(5,79,"Then press New",aqua);
    } else if (w.phoneMode && help) {
      text(5,24,"PHONE SETUP",aqua);
      text(5,40,"Stay on your home Wi-Fi",white);
      text(5,54,"Scan with phone camera",white);
      text(5,70,"Use a test password",amber);
      text(5,85,"New replaces this link",muted);
    } else if (w.phoneMode) {
      drawCode(d,w);
      text(87,26,"SCAN WITH",aqua);
      text(87,38,"YOUR PHONE",aqua);
      text(87,56,"Stay on",white);
      text(87,68,"home Wi-Fi",white);
      text(87,87,w.state==WifiState::Testing ? "Testing..." : reason(w.error),amber);
    } else if (help) {
      text(5,24,w.simulated ? "SIMULATED HOTSPOT" : "JOIN THIS HOTSPOT",aqua);
      text(5,40,w.hotspot,white);
      snprintf(line,sizeof(line),"Password: %s",w.password);
      text(5,53,line,white);
      text(5,72,w.simulated ? "PC: Network... >" : "If setup does not open",muted);
      text(5,85,w.simulated ? "Virtual Wi-Fi > Connect" : "visit 192.168.4.1",muted);
    } else {
      drawCode(d,w);
      text(81,30,w.simulated ? "SIMULATED" : "SCAN TO JOIN",aqua);
      text(81,47,w.hotspot,white);
      text(81,63,"Password",muted);
      text(81,76,w.password,white);
      text(81,92,w.state==WifiState::Testing ? "Testing..." : reason(w.error),amber);
    }
    snprintf(line,sizeof(line),"Setup ends in %u:%02u",w.seconds/60,w.seconds%60);
    text(7,103,line,aqua);
    keys("Cancel",w.phoneMode && !w.setupUrl[0] ? "" : help ? "QR" : "Info",w.state==WifiState::Setup ? "New" : "",pressed);
  } else {
    if (w.error==WifiError::Storage) text(6,24,"Wi-Fi save failed",amber);
    else text(6,24,label(w),w.online() ? aqua : amber);
    if (w.online()) {
      snprintf(line,sizeof(line),"%.24s",w.ssid);
      text(6,39,line,white);
      snprintf(line,sizeof(line),"IP   %s",w.address);
      text(6,53,line,white);
      snprintf(line,sizeof(line),"Signal        %d dBm",w.signal);
      text(6,67,line,muted);
      text(6,81,!w.simulated ? "Internet      Untested" : w.internet ? "Internet      Online" : "Internet      Offline",white);
      text(6,95,w.synced ? "NTP           Synced" : "NTP           Not synced",white);
    } else {
      snprintf(line,sizeof(line),"%.24s",w.ssid[0] ? w.ssid : "Offline use available");
      text(6,43,line,white);
      text(6,58,reason(w.error),amber);
      text(6,80,w.phoneMode ? "Phone QR enabled" : w.simulated ? "Virtual Wi-Fi" : "Wi-Fi setup",aqua);
      text(6,95,w.state==WifiState::Off ? "Turn on to connect" : "Connect to start setup",muted);
    }
    keys("Back","Menu",w.state==WifiState::Off ? "Turn on" : w.online() ? "Change" : w.setup() ? "QR" : "Connect",pressed);
  }
}
}
