#include "WifiDevice.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace pumpomat;

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

namespace {
WifiCredentials network(const char* name) {
  WifiCredentials c;
  std::strcpy(c.ssid,name);
  std::strcpy(c.password,"test-only");
  return c;
}

struct Store : WifiStorage {
  WifiConfig data;
  unsigned writes=0;
  bool readable=true,writable=true;
  bool load(WifiConfig& out) override { out=data; return readable; }
  bool save(const WifiConfig& next) override {
    if (!writable) return false;
    ++writes;
    data=next;
    return true;
  }
};

struct Radio : WifiDriver {
  bool ap=false,available=true;
  WifiLink status=WifiLink::Lost;
  WifiCredentials current;
  bool openSetup() override { ap=available; return ap; }
  void closeSetup() override { CHECK(ap); ap=false; }
  void join(const WifiCredentials& c) override { current=c; status=WifiLink::Joining; }
  void stopJoin() override { current=WifiCredentials{}; status=WifiLink::Lost; }
  WifiLink link() const override { return status; }
  bool joining(const char* name) const { return !std::strcmp(name,current.ssid); }
};

void deviceRecord() {
  WifiRecord record;
  WifiConfig config;
  CHECK(record.decode(config) && config.enabled && !config.network.ssid[0]);
  record.network=network("Garden");
  record.enabled=0;
  CHECK(record.decode(config) && !config.enabled && !std::strcmp(config.network.ssid,"Garden"));
  record.version=2;
  CHECK(!record.decode(config));
  record.version=1;
  record.enabled=2;
  CHECK(!record.decode(config));
  record.enabled=1;
  std::memset(record.network.password,'x',sizeof(record.network.password));
  CHECK(!record.decode(config));
  CHECK(!std::strcmp(config.network.password,"test-only"));
}

void workerHandoff() {
  WifiMailbox box;
  WifiUi ui,next;
  next.available=true;
  next.state=WifiState::Unconfigured;
  ui.pending=WifiAction::Setup;
  box.poll(ui);
  box.publish(WifiAction::None,next); // worker began before the button press
  box.poll(ui);
  CHECK(ui.pending==WifiAction::Setup && box.action()==WifiAction::Setup);
  next.state=WifiState::Setup;
  box.publish(WifiAction::Setup,next);
  box.poll(ui);
  CHECK(ui.setup() && ui.pending==WifiAction::None);
  const auto revision=ui.revision;
  box.publish(WifiAction::None,next);
  box.poll(ui);
  CHECK(box.action()==WifiAction::None && ui.revision==revision);
  ui.pending=WifiAction::Renew;
  box.poll(ui);
  ui.pending=WifiAction::Reset;
  box.poll(ui);
  box.publish(WifiAction::Renew,next);
  box.poll(ui);
  CHECK(box.action()==WifiAction::Reset);
  next.state=WifiState::Unconfigured;
  box.publish(WifiAction::Reset,next);
  box.poll(ui);
  CHECK(!ui.setup() && ui.pending==WifiAction::None && ui.revision!=revision);
}

void firstBoot() {
  Store store;
  Radio radio;
  WifiManager wifi(radio,store);
  wifi.boot(0);
  CHECK(wifi.state()==WifiState::Unconfigured && !radio.ap && !wifi.reconnect(1));
  CHECK(wifi.startSetup(2) && radio.ap && !wifi.startSetup(3));
  CHECK(!wifi.submit(network(""),4) && wifi.error()==WifiError::Invalid);
  auto candidate=network("Garden");
  candidate.password[4]=0;
  CHECK(!wifi.submit(candidate,5));
  std::memset(candidate.password,'x',sizeof(candidate.password));
  CHECK(!candidate.valid());
  candidate.password[0]=0;
  CHECK(candidate.valid());
  std::memset(candidate.ssid,'a',sizeof(candidate.ssid));
  CHECK(!candidate.valid());
  CHECK(wifi.submit(network("Garden"),6));
  CHECK(!wifi.submit(network("Other"),7) && radio.joining("Garden"));
  radio.status=WifiLink::WaitingForIp;
  wifi.tick(800);
  CHECK(wifi.state()==WifiState::Testing && !store.writes && radio.ap);
  radio.status=WifiLink::Online;
  wifi.tick(900);
  wifi.tick(901);
  CHECK(wifi.state()==WifiState::Online && !radio.ap && store.writes==1);
  wifi.boot(1000);
  CHECK(wifi.state()==WifiState::Joining && radio.joining("Garden"));
  CHECK(!std::strcmp(radio.current.password,"test-only"));
  CHECK(wifi.setEnabled(false,1001) && !wifi.startSetup(1002));
  wifi.boot(1003);
  CHECK(wifi.state()==WifiState::Off && radio.joining(""));
  CHECK(wifi.setEnabled(true,1004) && radio.joining("Garden"));
  CHECK(wifi.forget(1005) && !store.data.network.password[0]);
  wifi.boot(1006);
  CHECK(wifi.state()==WifiState::Unconfigured);
}

void replacement() {
  Store store;
  store.data.network=network("Original");
  Radio radio;
  WifiManager wifi(radio,store);
  wifi.boot(0);
  radio.available=false;
  CHECK(!wifi.startSetup(1) && radio.joining("Original") && !radio.ap);
  radio.available=true;
  CHECK(wifi.startSetup(2));
  const auto next=network("Replacement");
  CHECK(wifi.submit(next,3));
  radio.status=WifiLink::Rejected;
  wifi.tick(4);
  CHECK(wifi.error()==WifiError::Rejected && radio.ap && !store.writes);
  CHECK(wifi.submit(next,5));
  radio.status=WifiLink::WaitingForIp;
  wifi.tick(30005);
  CHECK(wifi.error()==WifiError::Dhcp && wifi.setupRemaining(30005)==569997);
  CHECK(wifi.submit(next,30006));
  store.writable=false;
  radio.status=WifiLink::Online;
  wifi.tick(30007);
  CHECK(wifi.error()==WifiError::Storage && radio.ap && radio.joining(""));
  wifi.cancel(30008);
  CHECK(!radio.ap && radio.joining("Original") && !store.writes);
  CHECK(!wifi.forget(30009) && radio.joining("Original"));
  store.writable=true;
  CHECK(wifi.startSetup(31000) && wifi.submit(next,31001));
  wifi.boot(0); // Power loss before the trial completes.
  CHECK(radio.joining("Original") && !radio.ap && !store.writes);
  const uint32_t start=UINT32_MAX-200;
  CHECK(wifi.startSetup(start));
  CHECK(wifi.submit(next,start+599999));
  radio.status=WifiLink::Online;
  wifi.tick(start+600000);
  CHECK(radio.joining("Original") && !radio.ap && !store.writes);
  CHECK(wifi.startSetup(700000));
  CHECK(!wifi.submit(next,1300000) && !radio.ap);
  CHECK(wifi.startSetup(1300001) && wifi.submit(next,1300002));
  radio.status=WifiLink::Online;
  wifi.tick(1300003);
  CHECK(!radio.ap && store.writes==1);
  wifi.boot(0);
  CHECK(radio.joining("Replacement"));
  CHECK(wifi.startSetup(1) && wifi.submit(network("Pending"),2));
  CHECK(wifi.setEnabled(false,3) && !radio.ap && radio.joining(""));
  CHECK(wifi.setEnabled(true,4) && radio.joining("Replacement"));
  const auto writes=store.writes;
  store.readable=false;
  wifi.boot(0);
  CHECK(wifi.state()==WifiState::StorageFault && !wifi.startSetup(1));
  CHECK(!wifi.setEnabled(false,2) && store.writes==writes);
  CHECK(wifi.factoryReset(3) && !store.data.network.ssid[0] && store.data.enabled);
  store.readable=true;
  store.data.network=network(""); // Incomplete record must not be treated as first boot.
  wifi.boot(0);
  CHECK(wifi.state()==WifiState::StorageFault && !radio.ap && radio.joining(""));
}

void retry() {
  Store store;
  store.data.network=network("Home");
  Radio radio;
  WifiManager wifi(radio,store);
  uint32_t now=UINT32_MAX-500;
  wifi.boot(now);
  const unsigned delays[]={1000,2000,4000,8000,16000,32000,60000,60000};
  for (auto delay:delays) {
    radio.status=WifiLink::Missing;
    wifi.tick(now);
    now+=delay;
    wifi.tick(now-1);
    CHECK(wifi.state()==WifiState::Retry && !radio.ap);
    wifi.tick(now);
    CHECK(wifi.state()==WifiState::Joining && radio.joining("Home"));
  }
  radio.status=WifiLink::Online;
  wifi.tick(now);
  radio.status=WifiLink::Lost;
  wifi.tick(++now);
  CHECK(wifi.error()==WifiError::Lost && !radio.ap);
  now+=1000;
  wifi.tick(now);
  CHECK(wifi.state()==WifiState::Joining);
  wifi.tick(now+30000);
  CHECK(wifi.error()==WifiError::Timeout && wifi.reconnect(now+30001));
  CHECK(radio.joining("Home") && !store.writes);
}
}

int main() {
  deviceRecord();
  workerHandoff();
  firstBoot();
  replacement();
  retry();
}
