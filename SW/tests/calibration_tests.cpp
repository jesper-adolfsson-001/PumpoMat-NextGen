#include "SetupKeys.h"
#include "Runtime.h"
#include <cstdio>
#include <cstdlib>

using namespace sil;
using pumpomat::MeterSettings;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

namespace {
void click(Runtime& r,Input pin) {
  r.setInput(pin,false);
  r.advance(25000);
  r.setInput(pin,true);
  r.advance(25000);
}

void preview(Runtime& r) {
  r.advance(4100000);
  click(r,Input::RearmKey);
  paneltest::highlight(pumpomat::SetupRow::Wizard,[&]{click(r,Input::RearmKey);},[&]{click(r,Input::PumpKey);},false);
  click(r,Input::PumpKey);
  CHECK(!r.network().calibrating && !r.output(Output::Valve) && !r.output(Output::Pump));
}

void open(Runtime& r) {
  preview(r);
  click(r,Input::PumpKey);
}

void heldStart(bool lowTank,bool cancel) {
  Runtime r;
  WaterConfig tank;
  tank.initial=lowTank ? 5 : 150;
  r.startWater(tank);
  preview(r);
  // A 100 ms physical click at 100x holds the pump key for 10 simulated seconds.
  r.setInput(Input::PumpKey,false);
  r.advance(10000000);
  CHECK(r.network().calibrating);
  CHECK(!r.output(Output::Pump) && !r.output(Output::Valve));
  CHECK(!r.network().pumpRearmed && !r.network().valveRearmed);
  if (cancel) click(r,Input::RearmKey);
  r.setInput(Input::PumpKey,true);
  r.advance(600000);
  CHECK(r.network().calibrating==!cancel);
  CHECK(r.output(Output::Pump)==(!cancel && !lowTank));
  CHECK(r.output(Output::Valve)==(!cancel && lowTank));
}

void cycle(double initial,int effective,unsigned reference,bool discard=false) {
  Runtime r;
  WaterConfig tank;
  tank.initial=initial;
  tank.outletPulses=effective;
  tank.inletPulses=reference;
  if (initial!=150) {
    tank.pump=240;
    tank.inlet=180;
  }
  MeterSettings cfg;
  cfg.inletPpl=reference;
  cfg.rainLitres=10;
  MeterRecord saved;
  bool writable=false;
  r.configureMeters(MeterRecord{cfg.encode(),{}},[&](const MeterRecord& record){
    if (writable) saved=record;
    return writable;
  });
  r.startWater(tank);
  open(r);
  CHECK(r.network().calibrating && r.network().post("/api/water/1",true)==409);
  CHECK(r.network().post("/api/test/enter")==409);
  for (int i=0;i<11000 && r.network().calibrating;++i) {
    r.advance(100000);
    CHECK(!r.output(Output::Pump) || !r.output(Output::Valve));
  }
  CHECK(!r.network().calibrating && !r.output(Output::Pump) && !r.output(Output::Valve));
  CHECK(!saved.word && r.water()->state().volume<=tank.low);
  CHECK(r.water()->state().collected==0 && r.water()->state().overflow==0);
  CHECK(r.network().inlet>=240*reference && r.network().outlet>=240*effective);
  if (discard) {
    writable=true;
    click(r,Input::ValveKey);
    CHECK(!saved.word);
    return;
  }
  click(r,Input::PumpKey); // Failed storage write, review remains available.
  CHECK(!saved.word);
  writable=true;
  click(r,Input::PumpKey);
  CHECK(saved.word);
  cfg.decode(saved.word);
  const auto measured=saved.tank;
  CHECK(saved.timing.fill==(uint64_t(measured.fillMs)*1000+measured.usableMl/2)/measured.usableMl);
  CHECK(saved.timing.drain==(uint64_t(measured.drainMs)*1000+measured.usableMl/2)/measured.usableMl);
  CHECK(measured.usableMl>=240000 && measured.usableMl<241000);
  auto lastDuration=[&](const char* channel){
    Time on=0,off=0;
    for (const auto& event:r.events()) if (event.source==channel) {
      if (event.value=="1") on=event.us;
      else off=event.us;
    }
    CHECK(off>on);
    return off/1000-on/1000;
  };
  CHECK(measured.fillMs==lastDuration("valve"));
  CHECK(measured.drainMs==lastDuration("pump"));
  std::printf("Usable %llu mL, fill %u ms, drain %u ms\n",
              (unsigned long long)measured.usableMl,measured.fillMs,measured.drainMs);
  r.reset();
  r.advance(4100000);
  click(r,Input::RearmKey);
  paneltest::highlight(pumpomat::SetupRow::Save,[&]{click(r,Input::RearmKey);},[&]{click(r,Input::PumpKey);},false);
  saved={};
  click(r,Input::PumpKey); // Normal settings save must preserve the last calibration.
  CHECK(saved.tank.usableMl==measured.usableMl && saved.tank.fillMs==measured.fillMs &&
        saved.tank.drainMs==measured.drainMs);
  std::printf("Initial %.1f L, reference %u, actual %d, saved %u pulses/L\n",
              initial,reference,effective,cfg.outletPpl);
  CHECK(cfg.outletPpl==unsigned(effective) && cfg.inletPpl==reference && cfg.rainLitres==10);
}

void adaptive(bool inlet,bool outlet) {
  Runtime r;
  WaterConfig water;
  water.initial=5; // Include the positioning fill below the low float.
  water.inlet=180;
  water.pump=240;
  water.outletPulses=90;
  MeterSettings cfg;
  cfg.inlet=inlet;
  cfg.outlet=outlet;
  cfg.outletPpl=411;
  MeterRecord rec{cfg.encode(),{}};
  rec.usableMl=200000; // Deliberately different from the measured 240 L span.
  unsigned saves=0;
  r.configureMeters(rec,[&](const MeterRecord& value){rec=value; ++saves; return true;});
  r.startWater(water);
  open(r);
  CHECK(r.network().calibrating);
  r.advance(200000000);
  CHECK(!r.network().calibrating && !r.output(Output::Valve) && !r.output(Output::Pump));
  CHECK(!saves && !r.network().outletTrip && !r.network().inletWarning);
  CHECK((r.network().inlet>0)==inlet && (r.network().outlet>0)==outlet);
  click(r,Input::PumpKey);
  CHECK(saves==1 && rec.tank.available());
  CHECK(rec.usableMl==rec.tank.usableMl && rec.lastCalibration.usedPreset==!inlet);
  CHECK(inlet ? rec.usableMl>=240000 && rec.usableMl<241000 : rec.usableMl==200000);
  CHECK(rec.timing.fill==pumpomat::FlowTiming::rate(rec.tank.fillMs,rec.usableMl,0));
  CHECK(rec.timing.drain==pumpomat::FlowTiming::rate(rec.tank.drainMs,rec.usableMl,0));
  cfg.decode(rec.word);
  CHECK(cfg.inlet==inlet && cfg.outlet==outlet && cfg.inletPpl==660);
  CHECK(cfg.outletPpl==(outlet ? (inlet ? 90 : 108) : 411));
  CHECK(rec.lastCalibration.outletPpl==(outlet ? cfg.outletPpl : 0));
  const auto last=rec.tank;
  r.reset();
  r.advance(4100000);
  click(r,Input::RearmKey);
  paneltest::highlight(pumpomat::SetupRow::Usable,[&]{click(r,Input::RearmKey);},[&]{click(r,Input::PumpKey);},false);
  click(r,Input::PumpKey);
  click(r,Input::PumpKey);
  click(r,Input::RearmKey);
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Usable,pumpomat::SetupRow::Save);++i) click(r,Input::RearmKey);
  click(r,Input::PumpKey);
  CHECK(saves==2 && rec.usableMl==((last.usableMl+500)/1000+1)*1000);
  CHECK(rec.tank.usableMl==last.usableMl && rec.tank.fillMs==last.fillMs && rec.tank.drainMs==last.drainMs);
  CHECK(rec.lastCalibration.outletPpl==(outlet ? cfg.outletPpl : 0));
}

void weeklyCalibrationLimit() {
  Runtime r;
  WaterConfig water;
  water.initial=30;
  water.inlet=180;
  water.pump=20; // 3 s/L would put the 700 L weekly dose over 30 minutes.
  MeterSettings cfg;
  cfg.inlet=cfg.outlet=false;
  MeterRecord rec{cfg.encode(),{}};
  rec.usableMl=240000;
  rec.timing={2000,1200};
  rec.weekly.enabled=rec.timedWeeklyApproved=1;
  unsigned saves=0;
  r.configureMeters(rec,[&](const MeterRecord&){++saves;return true;});
  r.startWater(water);
  open(r);
  CHECK(r.network().weeklyEnabled && r.network().calibrating);
  r.advance(900000000);
  CHECK(!r.network().calibrating && !r.output(Output::Pump));
  click(r,Input::PumpKey);
  click(r,Input::PumpKey);
  CHECK(!saves && r.network().weeklyEnabled);
}

void unmeteredLimits() {
  for (bool filling : {false,true}) {
    Runtime r;
    MeterSettings cfg;
    cfg.inlet=cfg.outlet=false;
    MeterRecord record{cfg.encode(),{}};
    record.usableMl=240000;
    r.configureMeters(record,[](const MeterRecord&){CHECK(false); return false;});
    r.setInput(Input::LowOk,!filling);
    open(r);
    r.advance(1799000000); // No float transition, no meter feedback.
    CHECK(r.network().calibrating && r.output(filling ? Output::Valve : Output::Pump));
    r.advance(2000000);
    CHECK(!r.network().calibrating && !r.output(Output::Valve) && !r.output(Output::Pump));
  }
}

enum class Fault { Disabled, InletSilent, LocalStop, RemoteStop, Supply, CrossFlow, OutletSilent };

void abortRun(Fault scenario) {
  Runtime r;
  MeterSettings cfg;
  cfg.seconds=1;
  cfg.inlet=scenario!=Fault::Disabled;
  r.configureMeters(MeterRecord{cfg.encode(),{}},[](const MeterRecord&){CHECK(false); return false;});
  if (scenario==Fault::InletSilent) r.setInput(Input::LowOk,false);
  open(r);
  r.advance(600000);
  if (scenario==Fault::Disabled) CHECK(!r.network().calibrating);
  else if (scenario==Fault::InletSilent) CHECK(r.output(Output::Valve));
  else CHECK(r.output(Output::Pump));
  if (scenario==Fault::LocalStop) click(r,Input::RearmKey);
  if (scenario==Fault::RemoteStop) CHECK(r.network().post("/api/stop")==202);
  if (scenario==Fault::Supply) r.setInput(Input::FieldOk,false);
  if (scenario==Fault::CrossFlow) r.pulse(Meter::Inlet,1);
  r.advance(10000);
  if (scenario!=Fault::InletSilent && scenario!=Fault::OutletSilent) CHECK(!r.network().calibrating);
  r.advance(2000000);
  CHECK(!r.network().calibrating && !r.output(Output::Pump) && !r.output(Output::Valve));
  CHECK(r.network().outletTrip==(scenario==Fault::OutletSilent));
  click(r,Input::PumpKey);
}
}

int main() {
  CHECK(MeterSettings{}.inletPpl==660 && WaterConfig{}.inletPulses==660);
  for (bool inlet:{false,true}) for (bool outlet:{false,true}) adaptive(inlet,outlet);
  weeklyCalibrationLimit();
  unmeteredLimits();
  heldStart(false,false);
  heldStart(true,false);
  heldStart(false,true);
  cycle(5,90,660);
  cycle(150,57,660);
  cycle(280,165,450);
  cycle(30,200,660,true);
  for (auto fault : {Fault::Disabled,Fault::InletSilent,Fault::LocalStop,Fault::RemoteStop,
                     Fault::Supply,Fault::CrossFlow,Fault::OutletSilent}) abortRun(fault);
}
