#include "../simulation/hardware/VirtualWifi.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

using namespace pumpomat;
int main() {
  sil::VirtualWifi radio;
  auto& wifi=radio.manager;
  auto& home=radio.routers[0];
  auto& garden=radio.routers[1];
  auto& guest=radio.routers[2];
  radio.boot(0);
  CHECK(!radio.connected() && radio.scan().size()==3);
  garden.signal=-30;
  CHECK(radio.scan().front()==1);
  garden.hidden=true;
  guest.powered=false;
  CHECK(radio.scan().size()==1 && radio.scan().front()==0);
  CHECK(wifi.startSetup(0));
  auto wrong=home.network;
  wrong.password[0]='X';
  CHECK(wifi.submit(wrong,0));
  radio.tick(1999);
  CHECK(wifi.state()==WifiState::Testing);
  radio.tick(2000);
  CHECK(wifi.error()==WifiError::Rejected && radio.setupActive());
  home.dhcp=false;
  CHECK(wifi.submit(home.network,2000));
  radio.tick(4000);
  CHECK(radio.waitingForIp() && !radio.connected());
  radio.tick(4500);
  CHECK(wifi.error()==WifiError::Dhcp && radio.setupActive());
  home.dhcp=true;
  CHECK(wifi.submit(home.network,4500));
  radio.tick(7000);
  CHECK(radio.connected() && !radio.setupActive());
  home.dhcp=false;
  radio.tick(7100);
  CHECK(radio.connected()); // Current lease remains usable.
  home.powered=false;
  radio.tick(7200);
  CHECK(!radio.connected() && !radio.setupActive());
  radio.tick(8200);
  radio.tick(10200);
  CHECK(wifi.error()==WifiError::Missing);
  home.powered=home.dhcp=true;
  radio.tick(12200);
  radio.tick(14700);
  CHECK(radio.connected());
  home.signal=-96;
  radio.tick(14701);
  CHECK(!radio.connected() && radio.scan().empty());
  CHECK(wifi.startSetup(14701) && wifi.submit(garden.network,14701));
  radio.tick(17201);
  CHECK(radio.connected()); // Hidden SSID by name.
  guest.powered=true;
  radio.associationMs=0;
  radio.dhcpMs=0;
  CHECK(wifi.startSetup(17201) && wifi.submit(guest.network,17201));
  radio.tick(17201);
  CHECK(radio.connected());
  radio.boot(0);
  radio.tick(0);
  CHECK(radio.connected() && !std::strcmp(radio.target(),"Guest"));
  radio.dhcpMs=40000;
  CHECK(wifi.reconnect(0));
  radio.tick(41000);
  CHECK(wifi.error()==WifiError::Dhcp && !radio.connected());
  radio.dhcpMs=0;
  CHECK(wifi.reconnect(41000));
  radio.tick(41000);
  CHECK(radio.connected());
  radio.routers.clear();
  radio.tick(41001);
  CHECK(!radio.connected() && radio.scan().empty());
}
