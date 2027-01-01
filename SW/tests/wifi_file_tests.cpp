#include "SetupKeys.h"
#include "WifiFiles.h"
#include "NetworkHost.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

using namespace pumpomat;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

static QByteArray contents(const QString& path) {
  QFile file(path);
  CHECK(file.open(QIODevice::ReadOnly));
  return file.readAll();
}

static void recover() {
  QTemporaryDir dir;
  CHECK(dir.isValid());
  const auto path=dir.filePath("wifi-station.dat");
  WifiFiles files(dir.path());
  WebConfig initial;
  WebAccess auth(files);
  CHECK(files.loadWeb(initial) && auth.init(initial,true));
  CHECK(auth.toggle(false));
  const auto record=contents(dir.filePath("web-access.dat"));
  CHECK(!record.isEmpty() && !record.contains(auth.password()));
  WifiFiles reopened(dir.path());
  WebAccess restored(reopened);
  CHECK(reopened.loadWeb(initial) && restored.init(initial,false));
  CHECK(restored.enabled() && !restored.locked() && !strcmp(restored.password(),auth.password()));
  WifiConfig original;
  CHECK(files.load(original) && original.enabled && !original.network.ssid[0]);
  sil::VirtualWifi radio(&files);
  radio.boot(0);
  CHECK(radio.manager.startSetup(0));
  CHECK(radio.manager.submit(radio.routers[0].network,0));
  radio.tick(2500);
  CHECK(radio.connected());
  const auto first=contents(path);
  CHECK(!first.isEmpty() && !first.contains("garden-demo") && !first.contains("Sprinkl Home"));
  CHECK(radio.manager.startSetup(2500));
  CHECK(radio.manager.submit(radio.routers[1].network,2500));
  radio.tick(4500);
  CHECK(radio.waitingForIp() && contents(path)==first);
  sil::VirtualWifi restarted(&files);
  restarted.boot(0);
  CHECK(!std::strcmp(restarted.target(),"Sprinkl Home") && !restarted.setupActive());
  // Keep the old record readable but deny atomic replacement.
  HANDLE lock=CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()),GENERIC_READ,FILE_SHARE_READ,
                          nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  CHECK(lock!=INVALID_HANDLE_VALUE);
  radio.tick(5000);
  CHECK(radio.manager.error()==WifiError::Storage && radio.setupActive());
  CHECK(!restarted.manager.forget(0) && restarted.configured());
  CHECK(!restarted.manager.factoryReset(0));
  CloseHandle(lock);
  CHECK(contents(path)==first);
  CHECK(radio.manager.submit(radio.routers[1].network,5000));
  radio.tick(7500);
  CHECK(radio.connected());
  restarted.boot(10);
  CHECK(!std::strcmp(restarted.target(),"Greenhouse"));
  CHECK(restarted.manager.setEnabled(false,10));
  restarted.boot(20);
  CHECK(restarted.manager.state()==WifiState::Off && restarted.configured());
  CHECK(restarted.manager.setEnabled(true,20));
  CHECK(restarted.manager.forget(21));
  restarted.boot(22);
  CHECK(!restarted.configured() && restarted.manager.state()==WifiState::Unconfigured);
  QFile broken(path);
  CHECK(broken.open(QIODevice::WriteOnly) && broken.write("broken")==6);
  broken.close();
  restarted.boot(30);
  CHECK(restarted.manager.state()==WifiState::StorageFault && !restarted.manager.startSetup(31));
  CHECK(contents(path)=="broken");
  CHECK(restarted.manager.factoryReset(32));
  restarted.boot(33);
  CHECK(!restarted.configured() && restarted.manager.state()==WifiState::Unconfigured);
}

static void reopen() {
  QTemporaryDir dir;
  CHECK(dir.isValid());
  WifiFiles files(dir.path());
  sil::VirtualRouter custom;
  std::strcpy(custom.network.ssid,"Orchard");
  std::strcpy(custom.network.password,"test-router");
  custom.signal=-68;
  custom.hidden=true;
  custom.powered=custom.dhcp=false;
  CHECK(files.saveRouters({custom},false));
  CHECK(!contents(dir.filePath("wifi-routers.dat")).contains("test-router"));
  {
    sil::Runtime sim;
    NetworkHost host(sim,nullptr,0,dir.path());
    auto enabled=host.findChild<QCheckBox*>("virtualWifi");
    CHECK(!enabled->isChecked());
    enabled->click();
    host.findChild<QSpinBox*>("Association")->setValue(0);
    host.findChild<QSpinBox*>("DHCP")->setValue(0);
    auto scan=host.findChild<QComboBox*>("scanResults");
    CHECK(scan->count()==0);
    scan->setEditText("Orchard");
    host.findChild<QLineEdit*>("trialPassword")->setText("test-router");
    host.findChild<QPushButton*>("wifiConnect")->click();
    host.updateClock();
    CHECK(sim.wifiUi.online() && sim.wifiUi.signal==-68);
    sim.wifiUi.pending=WifiAction::Setup;
    host.updateClock();
    CHECK(sim.wifiUi.setup());
    scan->setEditText("Incomplete");
    host.findChild<QSpinBox*>("Association")->setValue(5000);
    host.findChild<QPushButton*>("wifiConnect")->click();
    host.updateClock();
    CHECK(sim.wifiUi.state==WifiState::Testing);
  }
  {
    sil::Runtime sim;
    NetworkHost host(sim,nullptr,0,dir.path());
    CHECK(host.findChild<QCheckBox*>("virtualWifi")->isChecked());
    CHECK(!sim.wifiUi.phoneMode && !sim.wifiUi.setupUrl[0] && !sim.wifiUi.password[0]);
    CHECK(sim.wifiUi.saved && !std::strcmp(sim.wifiUi.ssid,"Orchard"));
    host.findChild<QSpinBox*>("Association")->setValue(0);
    host.findChild<QSpinBox*>("DHCP")->setValue(0);
    host.updateClock();
    CHECK(sim.wifiUi.online());
    sim.advance(4100000);
    auto tap=[&](Input key) {
      sim.setInput(key,false);
      sim.advance(25000);
      sim.setInput(key,true);
      sim.advance(25000);
    };
    paneltest::highlight(SetupRow::FactoryReset,[&]{tap(Input::RearmKey);},[&]{tap(Input::PumpKey);});
    tap(Input::PumpKey);
    CHECK(sim.wifiUi.saved);
    tap(Input::RearmKey);
    CHECK(sim.wifiUi.pending==WifiAction::Reset);
    host.updateClock();
    CHECK(!sim.wifiUi.saved && !sim.wifiUi.online());
  }
  WifiConfig after;
  CHECK(files.load(after) && !after.network.ssid[0] && after.enabled);
  bool enabled=false;
  std::vector<sil::VirtualRouter> routers;
  CHECK(files.loadRouters(routers,enabled) && enabled && routers.size()==1);
  CHECK(routers.front().hidden && routers.front().powered && routers.front().dhcp);
  CHECK(!std::strcmp(routers.front().network.ssid,"Orchard"));
}

int main(int argc,char** argv) {
  QApplication app(argc,argv);
  recover();
  reopen();
}
