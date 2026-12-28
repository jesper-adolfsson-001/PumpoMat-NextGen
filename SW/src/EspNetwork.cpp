#include <Arduino.h>
#include "EspWifi.h"
#include <esp_sntp.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Network.h>
#ifdef PM_NETWORK_CHECK
// Link the network-enabled image without reading any private settings.
#define PM_DEVICE_KEY "compile-only-not-a-secret"
#define PM_NTP "time.invalid"
#define PM_CLOUD_URL "https://cloud.invalid/"
#define PM_CLOUD_TOKEN "compile-only"
#define PM_CLOUD_CA "compile-only"
#elif __has_include("NetworkConfig.h")
#include "NetworkConfig.h"
#else
#include "NetworkConfig.example.h"
#endif

namespace {
using namespace pumpomat;
WifiMailbox mailbox;
std::atomic<bool> synced{false},connected{false};
EspWifi radio;
EspWifiStorage storage;
WifiManager manager(radio,storage);
// Only the firmware loop touches the live application. No network I/O
// runs under the lock or on the controller task.
portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
Network snapshot;
bool active = false;

Network latest() {
  portENTER_CRITICAL(&guard);
  Network copy = snapshot;
  portEXIT_CRITICAL(&guard);
  return copy;
}

int submit(const char* path,bool local=false) {
  portENTER_CRITICAL(&guard);
  int result = connected ? snapshot.post(path,local) : 503;
  portEXIT_CRITICAL(&guard);
  return result;
}

void serve(void*) {
  if (!radio.begin()) { vTaskDelete(nullptr); return; }
  manager.boot(millis());
  sntp_set_time_sync_notification_cb([](struct timeval*){ synced=true; });
  WebServer server(80);
  const char* keys[] = {"X-PumpoMat-Key","X-Setup-Key","Origin","Content-Type"};
  server.collectHeaders(keys,4);
  server.onNotFound([&]{
    server.sendHeader("Cache-Control","no-store");
    server.sendHeader("X-Frame-Options","DENY");
    server.sendHeader("Referrer-Policy","no-referrer");
    if (radio.hotspot()) return radio.portal(server,manager);
    if (!connected || strlen(PM_DEVICE_KEY)<16 || server.client().localIP()!=radio.address())
      return server.send(403,"application/json","{}");
    if (server.method()==HTTP_GET && server.uri()=="/") {
      server.send(200,"text/html",Network::page());
      return;
    }
    if (server.header("X-PumpoMat-Key")!=PM_DEVICE_KEY) {
      server.send(403,"application/json","{}");
      return;
    }
    if (server.method()==HTTP_GET && server.uri()=="/api/status") {
      char body[pumpomat::Network::statusBytes];
      latest().status(body,sizeof(body));
      server.send(200,"application/json",body);
      return;
    }
    int code = server.method()==HTTP_POST ? submit(server.uri().c_str(),true) : 404;
    server.send(code,"application/json","{}");
  });
  bool serving=false;
  uint32_t lastDisplay=0;
  WifiState displayed=WifiState::Off;
  for (;;) {
    portENTER_CRITICAL(&guard);
    const auto action=mailbox.action();
    portEXIT_CRITICAL(&guard);
    const auto now=millis();
    if (action!=WifiAction::None) connected=false;
    switch (action) {
      case WifiAction::Renew: manager.cancel(now); manager.startSetup(now); break;
      case WifiAction::Setup: manager.startSetup(now); break;
      case WifiAction::Cancel: manager.cancel(now); break;
      case WifiAction::Reconnect: manager.reconnect(now); break;
      case WifiAction::Forget: manager.forget(now); break;
      case WifiAction::Enable: manager.setEnabled(true,now); break;
      case WifiAction::Disable: manager.setEnabled(false,now); break;
      case WifiAction::Reset: manager.factoryReset(now); break;
      default: break;
    }
    manager.tick(millis());
    radio.service();
    const bool online=manager.state()==WifiState::Online && !radio.hotspot();
    if (online && !connected) {
      synced=false;
      configTime(0,0,PM_NTP);
    } else if (!online && sntp_enabled()) {
      sntp_stop();
      synced=false;
    }
    connected=online;
    if (action!=WifiAction::None || displayed!=manager.state() || now-lastDisplay>=250 || !lastDisplay) {
      auto ui=radio.display(manager,synced);
      displayed=ui.state;
      lastDisplay=now;
      portENTER_CRITICAL(&guard);
      mailbox.publish(action,ui);
      portEXIT_CRITICAL(&guard);
    }

    const bool needed=radio.hotspot() || (online && strlen(PM_DEVICE_KEY)>=16);
    if (serving && (!needed || action!=WifiAction::None)) {
      server.stop();
      serving=false;
    }
    if (needed && !serving) {
      server.begin();
      serving=true;
    }
    if (serving) server.handleClient();
    delay(20);
  }
}

void exchange(void*) {
  for (;;) {
    delay(30000);
    Network data = latest();
    if (!data.ready || !data.utc || !connected) continue;
    WiFiClientSecure socket;
    socket.setCACert(PM_CLOUD_CA);
    HTTPClient client;
    if (!client.begin(socket,PM_CLOUD_URL)) continue;
    client.setTimeout(5000);
    client.addHeader("Content-Type","application/json");
    client.addHeader("Authorization",String("Bearer ")+PM_CLOUD_TOKEN);
    const char* headers[] = {"X-PumpoMat-Command"};
    client.collectHeaders(headers,1);
    char body[pumpomat::Network::statusBytes];
    data.status(body,sizeof(body));
    int code = client.POST(String(body));
    if (code==200 && client.hasHeader(headers[0]) && connected)
      submit(client.header(headers[0]).c_str());
    client.end();
  }
}
}

bool beginNetwork() {
  active = xTaskCreate(serve,"web",14336,nullptr,1,nullptr)==pdPASS;
  if (active && strlen(PM_DEVICE_KEY)>=16 && !strncmp(PM_CLOUD_URL,"https://",8) && strlen(PM_CLOUD_TOKEN) && strlen(PM_CLOUD_CA))
    xTaskCreate(exchange,"cloud",12288,nullptr,1,nullptr);
  return active;
}

void pollNetwork(pumpomat::Network& live,pumpomat::WifiUi& ui) {
  const auto now = time(nullptr);
  live.utc = now>=1577836800 ? now : 0;
  portENTER_CRITICAL(&guard);
  mailbox.poll(ui);
  live.pending = snapshot.pending;
  live.pendingLitres = snapshot.pendingLitres;
  live.stockholm = snapshot.stockholm;
  snapshot = live;
  snapshot.pending = pumpomat::Command::None;
  portEXIT_CRITICAL(&guard);
}
