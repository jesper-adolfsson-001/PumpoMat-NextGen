#pragma once
#include <WifiDevice.h>
#include <DNSServer.h>
#include <WebServer.h>
#include <esp_wifi.h>
#include <esp_netif.h>
#include <atomic>

class EspWifiStorage final : public pumpomat::WifiStorage {
 public:
  bool load(pumpomat::WifiConfig&) override;
  bool save(const pumpomat::WifiConfig&) override;
};

class EspWifi final : public pumpomat::WifiDriver {
 public:
  bool begin();
  bool openSetup() override;
  void closeSetup() override;
  void join(const pumpomat::WifiCredentials&) override;
  void stopJoin() override;
  pumpomat::WifiLink link() const override;
  void service();
  void portal(WebServer&,pumpomat::WifiManager&);
  bool hotspot() const { return key[0]; }
  IPAddress address() const;
  pumpomat::WifiUi display(const pumpomat::WifiManager&,bool synced) const;
 private:
  esp_netif_t* station=nullptr;
  DNSServer dns;
  bool running=false,finishing=false,scanning=false;
  uint32_t finishedAt=0;
  char name[15]={},password[11]={},key[33]={},target[33]={};
  std::atomic<int> scanCount{-1};
  int32_t attempt=0;
  std::atomic<int32_t> acknowledged{0};
  std::atomic<pumpomat::WifiLink> result{pumpomat::WifiLink::Lost};
  // Only the default ESP event loop accesses these two fields.
  bool listening=false,associated=false;
  static void event(void*,esp_event_base_t,int32_t,void*);
  bool start(wifi_mode_t mode);
  void shutdownAP();
  void scan(WebServer&);
};
