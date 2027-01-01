#include "SetupKeys.h"
#include "Runtime.h"
#include "ForecastFixture.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace sil;
using pumpomat::MeterSettings;

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

namespace {
void click(Runtime& r, Input pin) {
  r.setInput(pin,false);
  r.advance(25000);
  r.setInput(pin,true);
  r.advance(25000);
}

void start(Runtime& r,const char* path="/api/water/10") {
  CHECK(r.network().post(path,true)==202);
  r.advance(10000);
  CHECK(r.network().manualBusy && r.output(Output::Pump));
  CHECK(!r.output(Output::Valve) && !r.network().valveRearmed);
}

void result(Runtime& r,const char* reason) {
  r.advance(1100000);
  CHECK(!r.network().manualBusy && !r.output(Output::Pump) && !r.output(Output::Valve));
  CHECK(!std::strcmp(r.network().manualStatus,reason));
}

void physicalDose(int litres, int calibration) {
  Runtime r;
  WaterConfig tank;
  tank.initial=200;
  tank.outletPulses=calibration;
  MeterSettings meters;
  meters.inletPpl=789;
  meters.outletPpl=calibration;
  r.configureMeters(meters.encode());
  r.startWater(tank);
  r.advance(4100000);
  const auto path="/api/water/"+std::to_string(litres);
  start(r,path.c_str());
  CHECK(r.network().post("/api/test/enter")==409);
  CHECK(r.network().post("/api/water/1",true)==409);
  r.advance(Time(litres)*1200000+600000);
  result(r,"Target reached");
  const auto& w=r.water()->state();
  std::printf("%d L requested at %d pulses/L, %.6f L physical, %u mL counted\n",
    litres,calibration,w.pumped,r.network().delivered);
  CHECK(std::abs(w.pumped-litres)<0.02 && w.supplied==0);
  CHECK(r.network().delivered>=unsigned(litres)*1000 && r.network().delivered<unsigned(litres)*1000+20);
  CHECK(r.network().inlet==0 && r.network().outlet>=uint64_t(litres)*calibration);
}

void manualCreditIndependent() {
  Runtime r;
  MeterRecord record;
  record.debtUl=140000000;
  record.rain.creditNm=2000000;
  record.rain.policy.retentionPermille=1000;
  r.configureMeters(record);
  r.advance(4100000);
  r.network().stockholm=false;
  r.network().utc=1736139600;
  forecastAt(r,1736139600,9000);
  r.advance(10000);
  CHECK(r.network().rainCreditMl==280000);
  start(r);
  r.pulse(Meter::Outlet,4500);
  r.advance(10000);
  result(r,"Target reached");
  CHECK(r.network().delivered==10000 && r.network().rainCreditMl==280000);
  CHECK(r.savedMeters().rain.creditNm==2000000 && !r.savedMeters().last.day);
  CHECK(r.savedMeters().debtUl==140000000);
}

void rememberedDose() {
  Runtime r;
  pumpomat::MeterRecord saved;
  unsigned writes=0;
  r.configureMeters(saved,[&](const pumpomat::MeterRecord& next){
    saved=next;
    ++writes;
    return true;
  });
  r.advance(4100000);
  const auto water=Input::ValveKey,review=Input::RearmKey,plus=Input::PumpKey;
  click(r,water);
  click(r,plus);
  click(r,plus);
  CHECK(!writes);
  click(r,review);
  CHECK(writes==1 && saved.manualLitres==12);
  r.resetMcu();
  r.advance(4100000);
  CHECK(!r.network().manualBusy && !r.output(Output::Pump));
  click(r,water);
  click(r,review);
  CHECK(writes==1);
  click(r,plus); // Start only on explicit confirmation.
  CHECK(r.network().requested==12 && r.output(Output::Pump));

  Runtime limited;
  saved.runLimit=5;
  limited.configureMeters(saved);
  limited.advance(4100000);
  click(limited,water);
  click(limited,review);
  click(limited,plus);
  CHECK(limited.network().requested==5 && limited.output(Output::Pump));
}

void localJob() {
  Runtime r;
  r.advance(4100000);
  r.pulse(Meter::Outlet,29998);
  click(r,Input::ValveKey); // Water
  click(r,Input::ValveKey); // 9 L
  click(r,Input::RearmKey); // Review
  CHECK(!r.output(Output::Pump) && !r.network().manualBusy);
  click(r,Input::ValveKey); // Cancel
  CHECK(!r.output(Output::Pump));
  click(r,Input::ValveKey);
  click(r,Input::PumpKey); // Remembered 9 L back to 10 L.
  click(r,Input::RearmKey);
  r.setInput(Input::PumpKey,false); // Hold Start through key repeat.
  r.advance(1200000);
  CHECK(!r.output(Output::Pump) && !r.output(Output::Valve) && !r.network().pumpRearmed);
  r.setInput(Input::PumpKey,true);
  r.advance(25000);
  CHECK(r.output(Output::Pump));
  click(r,Input::ValveKey); // Home
  CHECK(r.output(Output::Pump) && r.network().manualBusy && !r.network().testAllowed);
  CHECK(r.network().post("/api/water/10",true)==409);
  r.pulse(Meter::Inlet,7000);
  r.pulse(Meter::Outlet,4499);
  r.advance(20000);
  CHECK(r.output(Output::Pump) && r.network().delivered==9997);
  click(r,Input::ValveKey); // Water returns to the same job
  CHECK(r.network().delivered==9997 && r.output(Output::Pump));
  r.pulse(Meter::Outlet,1);
  r.advance(2000);
  CHECK(!r.output(Output::Pump));
  r.pulse(Meter::Outlet,3); // relay run-on counts towards final result
  result(r,"Target reached");
  CHECK(r.network().delivered==10006);
  click(r,Input::RearmKey); // Home
  start(r);
  r.pulse(Meter::Outlet,450);
  click(r,Input::ValveKey); // Home
  click(r,Input::RearmKey); // STOP
  CHECK(!r.network().manualAllowed && r.network().manualBusy);
  result(r,"Stopped by user");
  CHECK(r.network().delivered==1000);
}

void refillDose(double initial,int litres,bool timedIn,bool timedOut) {
  Runtime r;
  WaterConfig tank;
  tank.initial=initial;
  MeterSettings meters;
  meters.inlet=!timedIn;
  meters.outlet=!timedOut;
  MeterRecord record{meters.encode(),{}, {2000,1200}};
  record.usableMl=240000;
  r.configureMeters(record);
  r.startWater(tank);
  r.advance(4100000);
  if (litres==10) {
    click(r,Input::ValveKey);
    click(r,Input::RearmKey);
    click(r,Input::PumpKey);
  } else {
    char path[32];
    std::snprintf(path,sizeof(path),"/api/water/%d",litres);
    start(r,path);
  }
  CHECK(r.network().manualBusy);
  bool filled=false;
  unsigned starts=0;
  bool pumping=false;
  for (int i=0;i<38000 && r.network().manualBusy;++i) {
    if (r.output(Output::Pump) && !pumping) ++starts;
    pumping=r.output(Output::Pump);
    if (r.output(Output::Valve)) {
      CHECK(!pumping && !std::strcmp(r.network().manualStatus,"Refilling"));
      filled=true;
    }
    r.advance(100000);
    if (i%100==0) r.clearEvents();
  }
  result(r,timedOut ? "Timer finished" : "Target reached");
  CHECK(!r.output(Output::Valve) && filled);
  const auto& w=r.water()->state();
  std::printf("Refill from %.0f L: %d L requested, %.3f L supplied, %.3f L pumped, %u mL credited, %u pump starts\n",
              initial,litres,w.supplied,w.pumped,r.network().delivered,starts);
  CHECK(starts>=(initial>tank.low ? 2u : 1u));
  CHECK(!w.overflow && w.supplied>0 && w.supplied<litres+40);
  CHECK(r.network().delivered>=unsigned(litres)*1000 && r.network().delivered<unsigned(litres)*1000+20);
  if (!timedOut) CHECK(std::abs(w.pumped-litres)<0.02);
}

void sharedLimit() {
  Runtime r;
  MeterRecord record;
  record.runLimit=6;
  r.configureMeters(record);
  r.advance(4200000);
  CHECK(r.network().runLimit==6 && !r.network().weeklyEnabled);
  CHECK(r.network().post("/api/water/7",true)==400);
  click(r,Input::ValveKey); // The default 10 L is clipped to the saved maximum.
  click(r,Input::PumpKey);
  click(r,Input::RearmKey);
  click(r,Input::PumpKey);
  CHECK(r.network().requested==6 && r.output(Output::Pump));
  r.resetMcu();
  r.advance(4200000);
  CHECK(r.network().runLimit==6 && r.network().post("/api/water/6",true)==202);
}

void timedRefillLimit() {
  Runtime r;
  MeterSettings settings;
  settings.inlet=false;
  r.configureMeters(MeterRecord{settings.encode(),{}, {500,1200}});
  r.setInput(Input::LowOk,false);
  r.advance(4100000);
  CHECK(r.network().post("/api/water/10",true)==202);
  r.advance(24500000);
  CHECK(r.output(Output::Valve) && !r.output(Output::Pump));
  r.advance(600000);
  CHECK(!r.output(Output::Valve));
  result(r,"Refill limit reached");
  CHECK(r.network().delivered==0);
}

void refillInterlocks() {
  Runtime r;
  r.setInput(Input::LowOk,false);
  r.advance(4100000);
  CHECK(r.network().post("/api/water/10",true)==202);
  r.advance(100000);
  CHECK(r.output(Output::Valve) && !r.output(Output::Pump));
  r.setInput(Input::LowOk,true);
  r.advance(100000);
  r.setInput(Input::HighOk,false);
  r.advance(50000);
  CHECK(!r.output(Output::Valve) && !r.output(Output::Pump));
  r.advance(550000);
  r.pulse(Meter::Inlet,1);
  result(r,"Flow after stop");
  CHECK(!r.network().manualAllowed);
  r.reset();
  r.setInput(Input::LowOk,false);
  r.advance(4100000);
  CHECK(r.network().post("/api/water/10",true)==202);
  r.advance(100000);
  CHECK(r.output(Output::Valve));
  r.setInput(Input::FieldOk,false);
  result(r,"24 V low or off");
  CHECK(!r.output(Output::Valve));
}

void protections() {
  Runtime r;
  WaterConfig tank;
  tank.initial=31;
  r.startWater(tank);
  r.advance(4100000);
  start(r);
  r.advance(4000000);
  CHECK(r.output(Output::Valve) && !r.output(Output::Pump));
  CHECK(r.network().manualBusy && r.water()->state().supplied>0);
  CHECK(r.network().post("/api/stop")==202);
  result(r,"Stopped by user");
  CHECK(!r.output(Output::Valve));
  CHECK(r.network().delivered>=1000 && r.network().delivered<1100);
  r.setRain(80);
  r.advance(8000000);
  CHECK(!r.output(Output::Pump)); // no delayed restart on recovery

  r.reset();
  r.advance(4100000);
  start(r);
  r.pulse(Meter::Outlet,900);
  r.advance(10000);
  r.setInput(Input::FieldOk,false);
  result(r,"24 V low or off");
  CHECK(r.network().delivered==2000);

  r.reset();
  r.advance(4100000);
  start(r);
  r.advance(5100000);
  result(r,"No outlet flow");
  CHECK(r.network().outletTrip && r.network().delivered==0);
  CHECK(r.network().post("/api/water/10",true)==409);

  r.reset();
  r.advance(4100000);
  start(r);
  r.resetMcu();
  r.advance(4100000);
  CHECK(!r.output(Output::Pump) && !r.network().manualBusy && !r.network().requested);
  start(r,"/api/water/1");
  r.pulse(Meter::Outlet,450);
  r.advance(550000);
  r.pulse(Meter::Outlet,1);
  result(r,"Flow after stop");
  CHECK(!r.network().manualAllowed);

  MeterSettings meters;
  meters.outlet=false;
  r.configureMeters(meters.encode());
  r.reset();
  r.advance(4100000);
  CHECK(r.network().post("/api/water/5",true)==409);
  click(r,Input::ValveKey);
  click(r,Input::RearmKey);
  CHECK(!r.output(Output::Pump)); // Review warning, still awaiting confirmation.
  click(r,Input::PumpKey);
  CHECK(r.output(Output::Pump) && r.network().manualBusy && r.network().jobTimed);
  r.advance(6000000);
  CHECK(!r.network().outletTrip && r.network().delivered>=5000);
  r.setInput(Input::LowOk,false);
  r.advance(1200000);
  CHECK(!r.output(Output::Pump) && r.output(Output::Valve));
  r.advance(11000000);
  result(r,"Refill limit reached");
  CHECK(!r.output(Output::Valve) && !r.network().manualAllowed);
  click(r,Input::RearmKey); // Home
  CHECK(r.network().post("/api/water/timed/10",true)==409);
  paneltest::highlight(pumpomat::SetupRow::Test,[&]{click(r,Input::RearmKey);},[&]{click(r,Input::PumpKey);});
  click(r,Input::PumpKey); // Test
  click(r,Input::RearmKey); // Acknowledge only
  CHECK(r.network().manualAllowed && !r.output(Output::Valve) && !r.output(Output::Pump));
}

void timedDose() {
  Runtime r(nullptr,(uint64_t(1)<<32)*1000-5000000);
  MeterSettings meters;
  meters.outlet=false;
  MeterRecord record{meters.encode(),{}, {2000,1530}};
  r.configureMeters(record);
  r.advance(4100000);
  CHECK(r.network().post("/api/water/timed/10")==403);
  CHECK(r.network().post("/api/water/10",true)==409);
  start(r,"/api/water/timed/10");
  CHECK(!r.network().outletEnabled && r.network().outletRate10==600000/1530);
  r.pulse(Meter::Outlet,10000);
  r.advance(15280000);
  CHECK(r.network().manualBusy && r.network().jobTimed && r.output(Output::Pump));
  CHECK(r.network().delivered<10000 && r.network().outlet==0);
  r.advance(20000);
  result(r,"Timer finished");
  CHECK(r.network().delivered==10000 && r.network().outletMl==10000);
  r.reset();
  r.advance(4100000);
  start(r,"/api/water/timed/10");
  CHECK(r.network().post("/api/stop")==202);
  result(r,"Stopped by user");
  record.timing.drain=7000;
  r.configureMeters(record);
  r.reset();
  r.advance(4100000);
  CHECK(r.network().post("/api/water/timed/300",true)==409);
  CHECK(!r.output(Output::Pump));
}

void channelLimit(bool fill,bool metered) {
  // Start just before millis() wraps. Keep the floats fixed even if flow is measured.
  Runtime r(nullptr,(uint64_t(1)<<32)*1000-4600000);
  MeterSettings cfg;
  cfg.inlet=cfg.outlet=metered;
  MeterRecord record{cfg.encode(),{}, {1000,1000}};
  record.usableMl=1000;
  record.timeoutFactor=110;
  r.configureMeters(record);
  r.setInput(Input::LowOk,!fill);
  r.advance(4100000);
  const auto path=metered ? "/api/water/10" : "/api/water/timed/10";
  CHECK(r.network().post(path,true)==202);
  r.advance(20000);
  const auto drive=fill ? Output::Valve : Output::Pump;
  for (int i=0;i<10;++i) {
    CHECK(r.output(drive));
    if (metered) r.pulse(fill ? Meter::Inlet : Meter::Outlet,10);
    r.advance(100000);
  }
  CHECK(r.output(drive));
  r.advance(100000);
  CHECK(!r.output(Output::Pump) && !r.output(Output::Valve));
  CHECK(r.network().fillTimeout==fill && r.network().drainTimeout==!fill);
  result(r,fill ? "Fill timeout" : "Drain timeout");
  CHECK(!r.network().manualAllowed && r.network().post(path,true)==409);
  click(r,Input::RearmKey); // Result to Home
  click(r,Input::RearmKey); // Setup
  click(r,Input::PumpKey); // Alerts
  click(r,Input::RearmKey); // Ack
  CHECK(!r.network().fillTimeout && !r.network().drainTimeout);
  CHECK(!r.output(Output::Pump) && !r.output(Output::Valve));
  click(r,Input::ValveKey); click(r,Input::ValveKey);
  CHECK(r.network().manualAllowed);
}

void volumeLimit(bool filling) {
  Runtime r;
  MeterRecord rec;
  rec.usableMl=1001;
  rec.timeoutFactor=110;
  r.configureMeters(rec);
  r.setInput(Input::LowOk,!filling);
  r.advance(4100000);
  const auto meter=filling ? Meter::Inlet : Meter::Outlet;
  const auto output=filling ? Output::Valve : Output::Pump;
  // Existing volume does not count. Cross the 30,000-pulse hardware rollover.
  r.pulse(meter,29900);
  r.advance(20000);
  CHECK(r.network().post("/api/water/10",true)==202);
  r.advance(20000);
  CHECK(r.output(output));
  r.pulse(meter,filling ? 726 : 495); // 1.100 L, just below 1.1011 L
  r.advance(10000);
  CHECK(r.output(output));
  r.pulse(meter,1);
  r.advance(10000);
  CHECK(!r.output(output));
  CHECK(r.network().fillVolumeTrip==filling && r.network().drainVolumeTrip==!filling);
  result(r,filling ? "Fill volume limit" : "Drain volume limit");
  CHECK(r.network().post("/api/water/10",true)==409);
  click(r,Input::RearmKey);
  paneltest::highlight(pumpomat::SetupRow::Test,[&]{click(r,Input::RearmKey);},[&]{click(r,Input::PumpKey);});
  click(r,Input::PumpKey); // Test
  click(r,Input::RearmKey); // Ack
  CHECK(!r.network().fillVolumeTrip && !r.network().drainVolumeTrip);
  CHECK(!r.output(Output::Pump) && !r.output(Output::Valve) && r.network().manualAllowed);
}

void testLimit() {
  Runtime r;
  MeterRecord record;
  record.usableMl=1000;
  record.timing={1000,2000};
  r.configureMeters(record);
  r.advance(4100000);
  paneltest::highlight(pumpomat::SetupRow::Test,[&]{click(r,Input::RearmKey);},[&]{click(r,Input::PumpKey);});
  click(r,Input::PumpKey);
  click(r,Input::RearmKey);
  click(r,Input::ValveKey);
  click(r,Input::PumpKey);
  CHECK(r.output(Output::Valve) && r.output(Output::Pump));
  click(r,Input::RearmKey); // Background Test retains the original start time.
  r.advance(1400000);
  CHECK(!r.output(Output::Valve) && !r.output(Output::Pump));
  CHECK(r.network().fillTimeout && !r.network().drainTimeout);
  paneltest::highlight(pumpomat::SetupRow::Test,[&]{click(r,Input::RearmKey);},[&]{click(r,Input::PumpKey);});
  click(r,Input::PumpKey);
  click(r,Input::RearmKey);
  CHECK(!r.network().fillTimeout && !r.network().pumpRearmed && !r.network().valveRearmed);
}

void runtimeLimit() {
  Runtime r(nullptr,(uint64_t(1)<<32)*1000-7000000);
  r.advance(4100000);
  start(r,"/api/water/300");
  for (int i=0;i<450;++i) {
    r.pulse(Meter::Outlet,1);
    r.advance(4000000);
    r.clearEvents();
  }
  result(r,"Time limit reached");
}
}

int main() {
  physicalDose(1,450);
  physicalDose(10,450);
  physicalDose(80,620);
  manualCreditIndependent();
  rememberedDose();
  localJob();
  refillDose(31,10,false,false);
  refillDose(0,10,false,false);
  refillDose(31,10,true,false);
  refillDose(31,10,true,true);
  refillDose(31,300,false,false);
  refillDose(31,1000,false,false);
  refillInterlocks();
  sharedLimit();
  timedRefillLimit();
  protections();
  timedDose();
  for (bool fill:{false,true}) for (bool metered:{false,true}) channelLimit(fill,metered);
  volumeLimit(false);
  volumeLimit(true);
  testLimit();
  runtimeLimit();
}
