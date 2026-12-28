#include "VirtualWifi.h"
#include <algorithm>
#include <cstring>

namespace sil {
using namespace pumpomat;

VirtualWifi::VirtualWifi(WifiStorage* storage):manager(*this,storage ? *storage : static_cast<WifiStorage&>(*this)) {
  routers.resize(3);
  std::strcpy(routers[0].network.ssid,"Sprinkl Home");
  std::strcpy(routers[0].network.password,"garden-demo");
  std::strcpy(routers[1].network.ssid,"Greenhouse");
  std::strcpy(routers[1].network.password,"plants-demo");
  routers[1].signal=-72;
  std::strcpy(routers[2].network.ssid,"Guest");
  routers[2].signal=-83;
}

const VirtualRouter* VirtualWifi::find(const char* ssid) const {
  for (const auto& r:routers)
    if (!std::strcmp(ssid,r.network.ssid)) return &r;
  return nullptr;
}

std::vector<size_t> VirtualWifi::scan() const {
  std::vector<size_t> result;
  for (size_t i=0;i<routers.size();++i)
    if (routers[i].reachable() && !routers[i].hidden) result.push_back(i);
  std::stable_sort(result.begin(),result.end(),[this](size_t a,size_t b){
    return routers[a].signal>routers[b].signal;
  });
  return result;
}

void VirtualWifi::boot(uint32_t time) {
  now=time;
  manager.boot(now);
}

void VirtualWifi::join(const WifiCredentials& network) {
  station=network;
  started=now;
  status=WifiLink::Joining;
}

void VirtualWifi::stopJoin() {
  station=WifiCredentials{};
  status=WifiLink::Lost;
}

void VirtualWifi::tick(uint32_t time) {
  now=time;
  if (station.ssid[0]) {
    const auto* router=find(station.ssid);
    const auto elapsed=now-started;
    if (status!=WifiLink::Joining || elapsed>=associationMs) {
      if (!router || !router->reachable()) status=WifiLink::Missing;
      else if (std::strcmp(station.password,router->network.password)) status=WifiLink::Rejected;
      else if (status!=WifiLink::Online) {
        if (elapsed>=WifiManager::joinMs && associationMs+dhcpMs>=WifiManager::joinMs)
          status=associationMs>=WifiManager::joinMs ? WifiLink::Joining : WifiLink::WaitingForIp;
        else if (elapsed<associationMs+dhcpMs) status=WifiLink::WaitingForIp;
        else status=router->dhcp ? WifiLink::Online : WifiLink::DhcpFailed;
      }
    }
  }
  manager.tick(now);
}
}
