#include "SetupKeys.h"
#include "Runtime.h"
#include "PumpoMat.h"
#include <cstdio>
#include <cstdlib>

using namespace sil;
using namespace pumpomat;
using Phase=OtaMaintenance::Phase;
using Reason=OtaMaintenance::Reason;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#x); std::exit(1); } } while (false)

namespace {
constexpr int64_t monday=1736139600; // 05:00 UTC
const ota::Manifest candidate{2,100,100,0,"2.0",{}, {}, {}};
struct Fixture {
  Runtime r;
  Application* app;
  OtaMaintenance& ota() { return app->firmwareUpdate(); }
  explicit Fixture(bool weekly=false,bool rain=false) {
    MeterSettings cfg;
    if (rain) cfg.rainLitres=1;
    MeterRecord rec{cfg.encode(),{}};
    rec.weekly.enabled=weekly;
    rec.usableMl=240000;
    r.configureMeters(rec);
    r.advance(4300000);
    r.network().stockholm=false;
    clock(monday-3600);
    app=r.scheduleController();
    CHECK(app);
  }
  void clock(int64_t utc) { r.network().utc=utc; r.advance(10000); }
  void click(Input key) {
    r.setInput(key,false);
    r.advance(25000);
    r.setInput(key,true);
    r.advance(25000);
  }
  void setup(unsigned row) {
    paneltest::highlight(row,[&]{click(Input::RearmKey);},[&]{click(Input::PumpKey);});
    click(Input::PumpKey);
  }
  void toggleApproval() {
    setup(SetupRow::Firmware);
    click(Input::RearmKey);
    click(Input::PumpKey);
    click(Input::ValveKey);
    click(Input::ValveKey);
  }
  uint32_t review() {
    auto id=ota().request(7,candidate);
    CHECK(id && ota().phase()==Phase::Requested);
    r.advance(600000);
    if (ota().phase()!=Phase::Review) std::fprintf(stderr,"Block %d\n",int(ota().reason()));
    CHECK(ota().phase()==Phase::Review);
    return id;
  }
  uint32_t approve() {
    auto id=review();
    click(Input::PumpKey);
    CHECK(ota().approved(7,id,candidate));
    return id;
  }
  void ended(Reason reason) {
    CHECK(!ota().pending() && ota().reason()==reason);
  }
  void reject(Reason reason) {
    CHECK(ota().request(7,candidate));
    r.advance(10000);
    ended(reason);
  }
};
void localApproval() {
  Fixture f(true);
  auto& app=*f.app;
  auto& u=f.ota();
  CHECK(app.localApprovalRequired());
  CHECK(!app.requestMaintenance(Page::Firmware));
  f.setup(SetupRow::Firmware);
  f.click(Input::RearmKey);
  f.click(Input::ValveKey);
  f.click(Input::RearmKey); // discard
  f.click(Input::ValveKey);
  f.click(Input::ValveKey);
  CHECK(app.localApprovalRequired() && !f.r.savedMeters().otaPolicy);
  f.toggleApproval();
  CHECK(!app.localApprovalRequired() && f.r.savedMeters().otaPolicy==MeterRecord::approvalOff);
  CHECK(app.saveSchedule(app.forecastSettings()));
  CHECK(f.r.savedMeters().otaPolicy==MeterRecord::approvalOff);
  f.reject(Reason::Storage); // The web save still has a pending reference write.
  CHECK(!u.request(0,candidate));
  const auto id=u.request(7,candidate);
  CHECK(id && !u.approved(7,id,candidate));
  f.r.advance(10000);
  CHECK(u.approved(7,id,candidate) && !u.approved(8,id,candidate));
  auto other=candidate;
  ++other.sequence;
  CHECK(!u.approved(7,id,other) && !u.request(8,candidate));
  CHECK(!app.saveSchedule(app.forecastSettings()));
  CHECK(f.r.network().post("/api/water/10",true)==409);
  CHECK(f.r.network().post("/api/stop",true)==202);
  f.r.advance(10000);
  f.ended(Reason::Stop);
  f.clock(monday-60);
  f.reject(Reason::Schedule);
  f.clock(monday-3600);
  f.r.setInput(Input::HighOk,false);
  f.reject(Reason::Full);
  f.r.setInput(Input::HighOk,true);
  f.r.advance(100000);
  f.toggleApproval();
  CHECK(app.localApprovalRequired());
  f.review();
  f.click(Input::ValveKey);
  f.toggleApproval();
  CHECK(!app.localApprovalRequired());
  f.setup(SetupRow::FactoryReset);
  f.click(Input::RearmKey);
  CHECK(app.localApprovalRequired() && !f.r.savedMeters().otaPolicy);
}
void failedPolicy() {
  Fixture f;
  f.r.failSettingsWrites=true;
  f.toggleApproval();
  CHECK(f.app->localApprovalRequired() && !f.r.savedMeters().otaPolicy);
  Runtime r;
  MeterRecord bad;
  bad.otaPolicy=UINT32_MAX;
  r.configureMeters(bad);
  r.advance(4300000);
  CHECK(r.scheduleController()->localApprovalRequired());
}
void authorization() {
  Fixture f;
  auto& r=f.r;
  auto& u=f.ota();
  CHECK(!u.request(0,candidate));
  CHECK(u.request(7,candidate));
  r.advance(100000);
  r.setInput(Input::PumpKey,false);
  r.advance(900000);
  CHECK(u.phase()==Phase::Review);
  r.setInput(Input::PumpKey,true);
  r.advance(30000);
  f.click(Input::ValveKey);
  f.ended(Reason::Cancelled);
  auto id=f.approve();
  auto other=candidate;
  ++other.webHash[0];
  CHECK(!u.request(8,other) && !u.cancel(8,id) && !u.approved(8,id,candidate));
  CHECK(!u.approved(7,id,other) && !u.approved(7,id-1,candidate));
  CHECK(!f.app->saveSchedule(f.app->forecastSettings()));
  CHECK(!f.app->requestMaintenance(Page::Wizard));
  CHECK(!r.resetClockAndHistory(monday));
  CHECK(r.network().post("/api/water/10",true)==409);
  CHECK(r.network().post("/api/test/enter",true)==409);
  r.sampleEvery(500,[&]{
    CHECK(!r.output(Output::Pump) && !r.output(Output::Valve));
    CHECK(!r.output(Output::PumpRearm) && !r.output(Output::ValveRearm));
  });
  for (auto cmd:{Command::Water,Command::EnterTest,Command::Rearm,Command::PumpOn,Command::ValveOn}) {
    r.network().pending=cmd;
    r.advance(50000);
    CHECK(u.approved(7,id,candidate));
  }
  CHECK(u.cancel(7,id) && !u.approved(7,id,candidate));
  r.advance(10000);
  f.ended(Reason::Cancelled);
  CHECK(f.approve()!=id && !u.cancel(7,id));
  CHECK(r.network().post("/api/stop",true)==202);
  r.advance(10000);
  f.ended(Reason::Stop);
  f.approve();
  f.click(Input::RearmKey);
  f.ended(Reason::Stop);
  CHECK(f.app->scheduleIdle());
}
void deadlines() {
  Fixture f;
  f.review();
  f.r.advance(60000000);
  f.ended(Reason::Timeout);
  f.approve();
  f.r.advance(300000000);
  f.ended(Reason::Timeout);
  CHECK(f.r.network().manualAllowed);
}
void interlocks() {
  {
    Fixture f;
    CHECK(f.app->requestMaintenance(Page::Wizard));
    f.reject(Reason::Busy);
    f.r.advance(600000);
    f.click(Input::PumpKey);
    CHECK(f.r.network().calibrating);
    f.reject(Reason::Busy);
    CHECK(f.r.network().calibrating);
  }
  {
    Fixture f;
    f.app->setEt0Week({});
    f.reject(Reason::Storage);
    f.review(); // The reference write completed on the idle loop.
  }
  {
    Fixture f;
    CHECK(f.r.network().post("/api/test/enter",true)==202);
    f.r.advance(50000);
    f.reject(Reason::Busy);
  }
  for (bool low:{false,true}) {
    Fixture f;
    f.r.setInput(Input::LowOk,low);
    f.r.advance(100000);
    CHECK(f.r.network().post("/api/water/10",true)==202);
    f.r.advance(100000);
    f.reject(Reason::Busy);
    CHECK(f.r.network().manualBusy && f.r.output(low ? Output::Pump : Output::Valve));
  }
  {
    Fixture f;
    f.approve();
    f.r.setInput(Input::FieldOk,false);
    f.r.advance(10000);
    f.ended(Reason::Fault);
    f.reject(Reason::Fault);
  }
  {
    Fixture f;
    f.r.failSettingsWrites=true;
    auto cfg=f.app->forecastSettings();
    cfg.runLimit=999;
    CHECK(!f.app->saveSchedule(cfg));
    f.reject(Reason::Storage);
  }
  {
    Fixture f(false,true);
    f.approve();
    f.r.setInput(Input::HighOk,false);
    f.r.advance(10000);
    f.ended(Reason::Full);
    f.reject(Reason::Full);
    f.r.advance(600000);
    CHECK(f.r.network().draining && f.r.output(Output::Pump));
    f.reject(Reason::Busy);
  }
}
void calendar() {
  Fixture f(true);
  f.clock(monday-300);
  f.reject(Reason::Schedule);
  f.clock(monday-301);
  f.review();
  f.clock(monday-300);
  f.ended(Reason::Schedule);
  f.clock(monday-600);
  f.approve();
  f.clock(monday);
  f.ended(Reason::Schedule);
  CHECK(f.r.network().weeklyJob && f.r.network().manualBusy);
  CHECK(f.r.network().post("/api/stop",true)==202);
  f.r.advance(100000);
  CHECK(!f.r.output(Output::Pump) && !f.r.output(Output::Valve));
  f.r.advance(1100000); // Account for trailing flow before checking the durable receipt.
  f.clock(monday-60);
  f.clock(monday);
  CHECK(!f.r.network().manualBusy && f.r.savedMeters().last.day==monday/86400);
  Fixture window(true);
  window.clock(monday-301);
  window.approve();
  window.r.advance(1100000);
  window.clock(monday-300);
  CHECK(window.ota().phase()==Phase::Approved);
  window.clock(monday-200);
  window.ended(Reason::Schedule);
  Fixture due(true);
  due.review();
  due.clock(monday);
  due.ended(Reason::Schedule);
  CHECK(due.r.network().weeklyJob && due.r.network().manualBusy);
  Fixture jump(true);
  jump.approve();
  jump.clock(monday+60);
  CHECK(!jump.ota().pending() && !jump.r.network().manualBusy);
  CHECK(jump.app->alertHistory().active(Alert::Skipped));
}
}
int main() {
  localApproval();
  failedPolicy();
  authorization();
  interlocks();
  calendar();
  deadlines();
}
