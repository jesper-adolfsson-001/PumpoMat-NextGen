#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Network.h>
#ifdef PM_NETWORK_CHECK
// Link the network-enabled image without reading any private settings.
#define PM_SSID "compile-only"
#define PM_PASSWORD ""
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
using pumpomat::Network;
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
  int result = snapshot.post(path,local);
  portEXIT_CRITICAL(&guard);
  return result;
}

void serve(void*) {
  WebServer server(80);
  const char* keys[] = {"X-PumpoMat-Key"};
  server.collectHeaders(keys,1);
  server.onNotFound([&]{
    server.sendHeader("Cache-Control","no-store");
    server.sendHeader("X-Frame-Options","DENY");
    if (server.method()==HTTP_GET && server.uri()=="/") {
      server.send(200,"text/html",Network::page());
      return;
    }
    if (server.header("X-PumpoMat-Key")!=PM_DEVICE_KEY) {
      server.send(403,"application/json","{}");
      return;
    }
    if (server.method()==HTTP_GET && server.uri()=="/api/status") {
      char body[1280];
      latest().status(body,sizeof(body));
      server.send(200,"application/json",body);
      return;
    }
    int code = server.method()==HTTP_POST ? submit(server.uri().c_str(),true) : 404;
    server.send(code,"application/json","{}");
  });
  bool online = false;
  for (;;) {
    if (WiFi.status()==WL_CONNECTED) {
      if (!online) {
        configTime(0,0,PM_NTP);
        server.begin();
        Serial.print("PumpoMat HTTP address ");
        Serial.println(WiFi.localIP());
        online = true;
      }
      server.handleClient();
    } else if (online) {
      server.stop();
      online = false;
    }
    delay(5);
  }
}

void exchange(void*) {
  for (;;) {
    delay(30000);
    Network data = latest();
    if (!data.ready || !data.utc || WiFi.status()!=WL_CONNECTED) continue;
    WiFiClientSecure socket;
    socket.setCACert(PM_CLOUD_CA);
    HTTPClient client;
    if (!client.begin(socket,PM_CLOUD_URL)) continue;
    client.setTimeout(5000);
    client.addHeader("Content-Type","application/json");
    client.addHeader("Authorization",String("Bearer ")+PM_CLOUD_TOKEN);
    const char* headers[] = {"X-PumpoMat-Command"};
    client.collectHeaders(headers,1);
    char body[1280];
    data.status(body,sizeof(body));
    int code = client.POST(String(body));
    if (code==200 && client.hasHeader(headers[0]) && WiFi.status()==WL_CONNECTED)
      submit(client.header(headers[0]).c_str());
    client.end();
  }
}
}

bool beginNetwork() {
  if (!strlen(PM_SSID) || strlen(PM_DEVICE_KEY)<16) return false;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(PM_SSID,PM_PASSWORD);
  active = xTaskCreate(serve,"web",8192,nullptr,1,nullptr)==pdPASS;
  if (active && !strncmp(PM_CLOUD_URL,"https://",8) && strlen(PM_CLOUD_TOKEN) && strlen(PM_CLOUD_CA))
    xTaskCreate(exchange,"cloud",12288,nullptr,1,nullptr);
  return active;
}

void pollNetwork(pumpomat::Network& live) {
  const auto now = time(nullptr);
  live.utc = now>=1577836800 ? now : 0;
  portENTER_CRITICAL(&guard);
  live.pending = snapshot.pending;
  live.pendingLitres = snapshot.pendingLitres;
  live.stockholm = snapshot.stockholm;
  snapshot = live;
  snapshot.pending = pumpomat::Command::None;
  portEXIT_CRITICAL(&guard);
}
