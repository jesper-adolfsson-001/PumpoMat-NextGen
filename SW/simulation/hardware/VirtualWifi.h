#pragma once
#include "WifiManager.h"
#include <vector>
#include <stddef.h>

namespace sil {
struct VirtualRouter {
  pumpomat::WifiCredentials network;
  int signal=-45;
  bool powered=true,dhcp=true,hidden=false;
  bool reachable() const { return powered && signal>=-95; }
};

// One simulator session. The caller supplies monotonic network time.
class VirtualWifi final : private pumpomat::WifiDriver, private pumpomat::WifiStorage {
 public:
  explicit VirtualWifi(pumpomat::WifiStorage* storage=nullptr);
  VirtualWifi(const VirtualWifi&)=delete;
  VirtualWifi& operator=(const VirtualWifi&)=delete;
  std::vector<VirtualRouter> routers;
  uint32_t associationMs=2000,dhcpMs=500;
  pumpomat::WifiManager manager;
  void boot(uint32_t time);
  void tick(uint32_t time);
  unsigned setupSession() const { return session; }
  bool configured() const { return manager.configured(); }
  bool setupActive() const { return ap; }
  bool connected() const { return manager.state()==pumpomat::WifiState::Online; }
  bool waitingForIp() const { return status==pumpomat::WifiLink::WaitingForIp; }
  const char* target() const { return station.ssid; }
  const VirtualRouter* find(const char* ssid) const;
  std::vector<size_t> scan() const;

 private:
  pumpomat::WifiConfig saved;
  pumpomat::WifiCredentials station;
  pumpomat::WifiLink status=pumpomat::WifiLink::Lost;
  unsigned session=0;
  bool ap=false;
  uint32_t now=0,started=0;
  bool openSetup() override { ++session; ap=true; return true; }
  void closeSetup() override { ap=false; }
  void join(const pumpomat::WifiCredentials& network) override;
  void stopJoin() override;
  pumpomat::WifiLink link() const override { return status; }
  bool load(pumpomat::WifiConfig& out) override { out=saved; return true; }
  bool save(const pumpomat::WifiConfig& in) override { saved=in; return true; }
};
}
