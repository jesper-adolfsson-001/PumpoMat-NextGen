#include "Runtime.h"
#include "PumpOutRain.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using namespace sil;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

void closeTo(double actual, double expected) {
  if (std::abs(actual-expected)>1e-7) {
    std::fprintf(stderr,"Expected %.10f, got %.10f\n",expected,actual);
    std::exit(1);
  }
}

void balance(const Runtime& r) {
  auto& w = r.water()->state();
  closeTo(r.water()->config().initial+w.collected+w.supplied,
          w.volume+w.pumped+w.leaked+w.overflow);
}

void request(Runtime& r, Input key) {
  // Use the remote entry point to keep the physical rearm and relay timings fixed.
  r.at(4030000,[](Runtime& s){ CHECK(s.network().post("/api/test/enter")==202); });
  r.at(4100000,[](Runtime& s){ s.setInput(Input::RearmKey,false); });
  r.at(4150000,[](Runtime& s){ s.setInput(Input::RearmKey,true); });
  r.at(4200000,[key](Runtime& s){ s.setInput(key,false); });
  r.at(4250000,[key](Runtime& s){ s.setInput(key,true); });
}

void actuatorFaults(bool filling) {
  const auto channel=filling ? Channel::Valve : Channel::Pump;
  const auto output=filling ? Output::Valve : Output::Pump;
  const auto meter=filling ? Meter::Inlet : Meter::Outlet;
  Runtime r;
  WaterConfig tank;
  r.startWater(tank);
  SensorFaults faults;
  auto& fault=faults.actuators[unsigned(channel)];
  fault=filling ? ActuatorFault::StuckClosed : ActuatorFault::StuckOpen;
  r.setFaults(faults);
  request(r,filling ? Input::ValveKey : Input::PumpKey);
  r.advance(5200000);
  const auto& c=r.board().circuit(channel);
  CHECK(c.command && c.coil && !c.engaged && !r.count(meter));
  closeTo(r.water()->state().volume,tank.initial);
  r.setFaults({});
  CHECK(c.engaged);
  r.advance(1500000);
  CHECK(r.count(meter)>0);

  Runtime idle;
  idle.startWater(tank);
  idle.advance(4200000);
  fault=filling ? ActuatorFault::StuckOpen : ActuatorFault::StuckClosed;
  faults.percent[filling ? 0 : 1]=200;
  idle.setFaults(faults);
  idle.advance(12000000);
  const auto& physical=idle.board().circuit(channel);
  const auto& water=idle.water()->state();
  CHECK(!idle.output(output) && !physical.coil && physical.engaged);
  const auto delivered=filling ? water.supplied : water.pumped;
  CHECK(delivered>5 && delivered<=10);
  const auto expected=delivered*(filling ? tank.inletPulses : tank.outletPulses)*2;
  CHECK(std::abs(idle.count(meter)-expected)<2.01);
  CHECK(filling ? idle.network().inletOffFlow : idle.network().outletOffFlow);
  idle.setFaults({});
  CHECK(!physical.engaged);
  idle.advance(1000000);
  closeTo(filling ? water.supplied : water.pumped,delivered);
}

void sensorFaults(bool filling,unsigned percent) {
  Runtime r;
  WaterConfig c;
  c.initial=filling ? 269 : 31;
  MeterRecord rec;
  rec.usableMl=1000;
  rec.timing={3000,2000};
  r.configureMeters(rec);
  r.startWater(c);
  SensorFaults faults;
  faults.floats[filling ? 1 : 0]=FloatFault::StuckClosed;
  faults.percent[filling ? 0 : 1]=percent;
  r.setFaults(faults);
  request(r,filling ? Input::ValveKey : Input::PumpKey);
  r.advance(filling ? 7800000 : 6800000);
  const auto& w=r.water()->state();
  const auto input=filling ? Input::HighOk : Input::LowOk;
  const auto output=filling ? Output::Valve : Output::Pump;
  const auto meter=filling ? Meter::Inlet : Meter::Outlet;
  CHECK(!(filling ? w.highClosed : w.lowClosed) && r.input(input));
  CHECK(r.output(output)==(percent!=100));
  r.advance(2000000);
  CHECK(!r.output(Output::Valve) && !r.output(Output::Pump));
  const auto& n=r.network();
  CHECK((filling ? n.fillVolumeTrip : n.drainVolumeTrip)==(percent==100));
  CHECK((filling ? n.fillTimeout : n.drainTimeout)==(percent!=100));
  const auto actual=filling ? w.supplied : w.pumped;
  CHECK(actual>1.5);
  // The physical meter emits only complete pulses. The fault then drops edges.
  const auto edges=unsigned(std::floor(actual*(filling ? c.inletPulses : c.outletPulses)+1e-8));
  CHECK(unsigned(r.count(meter))==edges*percent/100);
  balance(r);
  r.setFaults({});
  r.advance(2000);
  CHECK(!r.input(input) && !r.output(output));
  CHECK(n.fillTimeout || n.drainTimeout || n.fillVolumeTrip || n.drainVolumeTrip);
}

void openFault(bool filling) {
  Runtime r;
  r.startWater();
  request(r,filling ? Input::ValveKey : Input::PumpKey);
  r.advance(5000000);
  const auto channel=filling ? Channel::Valve : Channel::Pump;
  const auto input=filling ? Input::HighOk : Input::LowOk;
  const auto& circuit=r.board().circuit(channel);
  CHECK(circuit.engaged);
  SensorFaults faults;
  faults.floats[filling ? 1 : 0]=FloatFault::StuckOpen;
  r.setFaults(faults);
  CHECK(!circuit.contact && !circuit.coil && r.input(input));
  r.advance(300000);
  CHECK(!r.input(input) && !circuit.engaged && !circuit.armed);
  r.setFaults({});
  r.advance(100000);
  CHECK(r.input(input) && !circuit.armed && !circuit.engaged);
}

void fill() {
  Runtime r;
  WaterConfig c;
  c.initial=269;
  r.startWater(c);
  request(r,Input::ValveKey);
  const auto& w = r.water()->state();
  r.advance(4420000);
  CHECK(r.board().circuit(Channel::Valve).engaged && w.volume==269);
  r.advance(2000000);
  CHECK(w.volume==270 && w.highClosed);
  CHECK(r.count(Meter::Inlet)==660);
  r.advance(20000);
  CHECK(!w.highClosed && !r.board().circuit(Channel::Valve).coil);
  r.advance(201000);
  CHECK(!r.board().circuit(Channel::Valve).engaged && !r.output(Output::Valve));
  closeTo(w.volume,270.11); // Water during mechanical float and valve delays.
  CHECK(r.count(Meter::Inlet)==732 && w.inlet==0);
  balance(r);
}

void drain() {
  Runtime r;
  WaterConfig c;
  c.initial=31;
  r.startWater(c);
  request(r,Input::PumpKey);
  const auto& w = r.water()->state();
  r.advance(4729000);
  CHECK(w.starting && w.pumped==0);
  r.advance(1201000);
  CHECK(w.pumped==1 && r.count(Meter::Outlet)==450);
  r.advance(26000);
  CHECK(!w.lowClosed && !r.output(Output::Pump) && w.outlet==0);
  r.setRain(60);
  r.advance(5000000);
  CHECK(!w.lowClosed); // Contact stays open until 35 L plus mechanical delay.
  r.advance(100000);
  CHECK(w.lowClosed && !r.board().circuit(Channel::Pump).armed && w.outlet==0);
  CHECK(r.count(Meter::Inlet)==0);
  balance(r);
}

void rain(bool heavy) {
  Runtime r;
  WaterConfig c;
  c.initial=heavy ? 290 : 150;
  r.startWater(c);
  request(r,Input::PumpKey);
  r.at(4730000,[&](Runtime& s){ s.setRain(heavy ? c.heavyRain : c.lightRain); });
  r.advance(64730000);
  const auto& w=r.water()->state();
  CHECK(w.pumped==50 && w.outlet==50 && w.supplied==0);
  CHECK(r.count(Meter::Inlet)==0 && r.count(Meter::Outlet)==22500);
  CHECK(w.volume==(heavy ? 300 : 105));
  CHECK(w.collected==(heavy ? 80 : 5));
  CHECK(w.overflow==(heavy ? 20 : 0));
  CHECK(w.spill==(heavy ? 30 : 0));
  balance(r);
  r.setRain(0);
  r.advance(7000000);
  CHECK(w.volume<300 && w.spill==0);
  if (heavy) {
    CHECK(!w.highClosed);
    r.advance(35000000); // 42 seconds to drain from 300 to 265 L.
    CHECK(w.volume==265 && !w.highClosed);
    r.advance(20000);
    CHECK(w.highClosed);
  }
  CHECK(w.overflow==(heavy ? 20 : 0));
  balance(r);
}

void outageAndLeak() {
  Runtime a,b;
  WaterConfig c;
  c.initial=299;
  c.leak=2;
  for (auto r : {&a,&b}) {
    r->startWater(c);
    r->setVoltage(0);
    r->setRain(32);
    r->at(3000000,[](Runtime& s){s.setRain(0);});
  }
  a.advance(6000000);
  for (int i=0;i<600;++i) { b.advance(1234); b.advance(8766); }
  for (auto r : {&a,&b}) {
    auto& w=r->water()->state();
    closeTo(w.overflow,0.5);
    closeTo(w.volume,299.9);
    closeTo(w.leaked,0.2);
    r->setVoltage(24000);
    r->advance(1000);
    CHECK(!r->input(Input::HighOk));
    balance(*r);
  }
}

void empty() {
  Runtime r;
  WaterConfig c;
  c.low=0;
  c.initial=0.01;
  c.leak=0.01;
  r.startWater(c);
  request(r,Input::PumpKey);
  r.advance(4746000);
  CHECK(r.water()->state().volume==0 && r.water()->state().dry);
  r.advance(100000);
  CHECK(!r.water()->state().dry && !r.water()->state().lowClosed);
  balance(r);
  c.initial=301;
  try { r.startWater(c); CHECK(false); } catch (const std::invalid_argument&) {}
  CHECK(r.water()->state().volume==0);
  r.stopWater();
  r.setInput(Input::LowOk,true);
  CHECK(!r.water());
}

void pumpOutVolumeSources() {
  // Start with nonzero cumulative readings. Only the discharge delta counts.
  for (bool timed:{false,true}) {
    pumpomat::FlowChannel outlet;
    outlet.microlitres=7000000;
    const auto before=outlet.microlitres;
    if (timed) {
      outlet.estimate(601,1200);
      outlet.estimate(1500,1200); // 1.5 s at 1.2 s/L
    } else {
      outlet.update(201,500,true,true,5000,400);
      outlet.update(500,1500,true,true,5000,400); // 500 pulses at 400 pulses/L
    }
    pumpomat::PumpOutRain rain;
    CHECK(calculatePumpOutRain(outlet.microlitres-before,300,1400,timed,rain));
    CHECK(rain.volumeUl==1250000 && rain.timed==timed);
    CHECK(rain.naturalNm==41667 && rain.appliedNm==8929 && rain.effectiveNm()==50596);
  }
}

void rainPumpOut() {
  pumpomat::MeterSettings cfg;
  cfg.rainLitres=8;
  cfg.seconds=1;
  Runtime r;
  MeterRecord record{cfg.encode(),{}};
  record.usableMl=1000; // A normal drain would time out in 1.8 s. Rain has its own limit.
  r.configureMeters(record);
  WaterConfig tank;
  tank.initial=269;
  r.startWater(tank);
  r.advance(5000000);
  r.setRain(60);
  r.advance(1600000);
  CHECK(r.network().draining && r.output(Output::Pump));
  CHECK(r.network().post("/api/test/enter")==409);
  r.setRain(0);
  r.advance(12000000);
  CHECK(!r.network().draining && !r.output(Output::Pump));
  CHECK(r.count(Meter::Outlet)>=3600 && r.count(Meter::Outlet)<3610);
  CHECK(std::abs(r.water()->state().pumped-8)<0.02);
  r.setRain(80);
  r.advance(8000000);
  CHECK(r.network().draining);
  r.setInput(Input::RearmKey,false);
  r.advance(25000);
  CHECK(!r.output(Output::Pump));
  r.setInput(Input::RearmKey,true);
  r.advance(20000000);
  CHECK(!r.output(Output::Pump) && !r.network().testing);

  // A continuously full float, a valve fill or a disabled meter must not start the pump.
  r.reset();
  r.setInput(Input::HighOk,false);
  r.advance(6500000);
  CHECK(!r.network().outletTrip && !r.network().draining);
  r.reset();
  r.advance(5000000);
  r.pulse(Meter::Inlet,5);
  r.setInput(Input::HighOk,false);
  r.advance(4000000);
  CHECK(!r.network().outletTrip && !r.network().draining);
  r.setInput(Input::HighOk,true);
  r.advance(600000);
  r.setInput(Input::HighOk,false);
  r.advance(600000);
  CHECK(r.output(Output::Pump));
  r.advance(1000000);
  CHECK(r.network().outletTrip && !r.network().draining && !r.output(Output::Pump));

  cfg.outlet=false;
  r.configureMeters(cfg.encode());
  r.reset();
  r.advance(5000000);
  r.setInput(Input::HighOk,false);
  r.advance(2500000);
  CHECK(!r.output(Output::Pump) && !r.network().draining);
}

void rainLimit() {
  using pumpomat::ProtectionSettings;
  ProtectionSettings defaults;
  CHECK(defaults.rainMinutes==30 && defaults.offLitres==5);
  ProtectionSettings invalid{122,0};
  invalid.validate();
  CHECK(!(invalid!=defaults));
  for (unsigned minutes : {1u,ProtectionSettings::unlimitedMinutes}) {
    for (bool timed : {false,true}) {
      Runtime r;
      pumpomat::MeterSettings cfg;
      cfg.outlet=!timed;
      cfg.rainTimeout=120;
      cfg.rainLitres=2;
      MeterRecord record{cfg.encode(),{}};
      record.protection.rainMinutes=minutes;
      r.configureMeters(record);
      WaterConfig tank;
      tank.initial=269;
      r.startWater(tank);
      r.advance(5000000);
      r.setRain(80);
      r.advance(60500000);
      CHECK(r.network().draining && r.output(Output::Pump));
      r.advance(2000000);
      const bool limited=minutes==1;
      CHECK(r.alerts().active(pumpomat::Alert::Overflow)==!limited);
      CHECK(r.network().rainLimitTrip==limited && !r.network().rainTimeout);
      CHECK(r.output(Output::Pump)!=limited && r.network().draining!=limited);
      if (limited) {
        r.advance(1000000);
        CHECK(!r.output(Output::Pump) && r.network().rainLimitTrip);
        auto tap=[&](Input pin){
          r.setInput(pin,false); r.advance(25000);
          r.setInput(pin,true); r.advance(25000);
        };
        tap(Input::RearmKey);
        tap(Input::PumpKey);
        tap(Input::RearmKey);
        CHECK(!r.network().rainLimitTrip && !r.output(Output::Pump));
      } else if (timed) {
        r.advance(61000000);
        CHECK(!r.output(Output::Pump) && r.network().rainTimeout);
        CHECK(!r.alerts().active(pumpomat::Alert::Overflow));
      } else {
        r.advance(1800000000);
        CHECK(r.output(Output::Pump) && !r.network().rainLimitTrip);
      }
    }
  }
}

void unexpectedFlow() {
  Runtime r;
  r.advance(4200000);
  r.pulse(Meter::Inlet,3299);
  r.pulse(Meter::Outlet,2249);
  r.advance(6000000);
  CHECK(!r.network().inletOffFlow && !r.network().outletOffFlow);
  r.pulse(Meter::Inlet,1);
  r.advance(10000);
  CHECK(r.network().inletOffFlow && !r.network().outletOffFlow);
  r.pulse(Meter::Outlet,1);
  r.advance(10000);
  CHECK(r.network().inletOffFlow && r.network().outletOffFlow && !r.network().outletTrip);
  CHECK(r.network().manualAllowed);
  pumpomat::MeterSettings cfg;
  cfg.inlet=cfg.outlet=false;
  r.configureMeters(cfg.encode());
  r.resetMcu();
  r.advance(4200000);
  r.pulse(Meter::Inlet,6600);
  r.pulse(Meter::Outlet,4500);
  r.advance(10000);
  CHECK(!r.network().inletOffFlow && !r.network().outletOffFlow);

  pumpomat::OffFlow monitor;
  monitor.observe(3000,0,true,true,false,450,1);
  monitor.observe(3100,100,true,false,true,450,1);
  monitor.observe(3700,599,true,false,false,450,1);
  monitor.observe(4149,600,true,false,false,450,1);
  CHECK(!monitor.warning);
  monitor.observe(4150,601,true,false,false,450,1);
  CHECK(monitor.warning);
  monitor.observe(5000,602,true,true,false,450,1);
  CHECK(monitor.warning); // Cycling the command cannot rearm a continuing leak.

  Runtime leak;
  leak.advance(4200000);
  for (unsigned i=0;i<5;++i) {
    leak.pulse(Meter::Outlet,2250);
    leak.advance(20000000);
    CHECK(leak.network().outletOffFlow && leak.alerts().size()==1);
  }
  leak.advance(39000000);
  CHECK(leak.network().outletOffFlow);
  leak.advance(1100000);
  CHECK(!leak.network().outletOffFlow && !leak.alerts().at(0).active);
  leak.pulse(Meter::Outlet,2249);
  leak.advance(61000000);
  CHECK(!leak.network().outletOffFlow);
  leak.pulse(Meter::Outlet,1);
  leak.advance(5000);
  CHECK(leak.network().outletOffFlow && leak.alerts().size()==2);
}

void sustainedRain() {
  pumpomat::MeterSettings cfg;
  cfg.rainLitres=2;
  cfg.seconds=1;
  Runtime r;
  MeterRecord record{cfg.encode(),{}};
  record.usableMl=1000; // A normal drain would time out in 1.8 s. Rain has its own limit.
  r.configureMeters(record);
  WaterConfig tank;
  tank.initial=269;
  r.startWater(tank);
  r.advance(5000000);
  r.setRain(80);
  r.advance(10000000);
  CHECK(r.water()->state().pumped>2 && r.network().stillFull && r.output(Output::Pump));
  r.setRain(0);
  r.advance(20000000);
  CHECK(!r.output(Output::Pump) && !r.network().stillFull && r.input(Input::HighOk));

  // A full float must never override loss of flow after reaching the volume.
  r.reset();
  r.advance(5000000);
  r.setInput(Input::HighOk,false);
  r.advance(600000);
  r.pulse(Meter::Outlet,900);
  r.advance(10000);
  CHECK(r.network().stillFull && r.output(Output::Pump));
  // Keep pulses arriving beyond the former fifteen-minute cut-off.
  for (int i=0;i<1810;++i) {
    r.pulse(Meter::Outlet,200);
    r.advance(500000);
    r.clearEvents();
  }
  CHECK(r.network().stillFull && r.output(Output::Pump));
  r.advance(1000000);
  CHECK(!r.output(Output::Pump) && r.network().outletTrip);

  cfg.outlet=false;
  cfg.rainTimeout=3;
  r.configureMeters(cfg.encode());
  auto start=[&] {
    r.reset();
    r.advance(5000000);
    r.setInput(Input::HighOk,false);
    r.advance(600000);
    CHECK(r.network().draining && r.output(Output::Pump));
  };
  start();
  r.advance(2500000);
  CHECK(r.output(Output::Pump));
  r.advance(500000);
  CHECK(!r.output(Output::Pump) && r.network().rainTimeout);
  r.advance(2000000);
  CHECK(!r.output(Output::Pump) && r.network().rainTimeout);
  auto middle=[&] {
    r.setInput(Input::RearmKey,false);
    r.advance(25000);
    r.setInput(Input::RearmKey,true);
    r.advance(25000);
  };
  middle(); // Setup
  r.setInput(Input::PumpKey,false);
  r.advance(25000);
  r.setInput(Input::PumpKey,true);
  r.advance(25000);
  middle(); // Ack
  CHECK(!r.network().rainTimeout && !r.output(Output::Pump));
  start();
  r.setInput(Input::HighOk,true);
  r.advance(5000);
  CHECK(!r.output(Output::Pump) && !r.network().rainTimeout);
  start();
  r.setInput(Input::LowOk,false);
  r.advance(5000);
  CHECK(!r.output(Output::Pump) && !r.network().rainTimeout);
}

void alertCheckpoint() {
  Runtime r;
  unsigned attempts=0;
  r.configureAlerts({},[&](const AlertSnapshot& data){
    ++attempts;
    return data.count>0;
  });
  request(r,Input::ValveKey);
  r.advance(4600000);
  CHECK(r.output(Output::Valve));
  r.pulse(Meter::Outlet,2250);
  r.advance(6000000);
  CHECK(r.alerts().active(pumpomat::Alert::OutletOff) && !attempts);
  CHECK(r.network().post("/api/stop")==202);
  r.advance(20000);
  CHECK(attempts==1 && !r.output(Output::Valve));
  r.resetMcu();
  r.advance(4200000);
  CHECK(r.alerts().size()==2 && !r.alerts().activeMask());
  CHECK(r.alerts().at(1).code==pumpomat::Alert::OutletOff && !r.alerts().at(1).active);
}

void alertHistory() {
  using namespace pumpomat;
  AlertLog log;
  log.observe(Alert::Inlet,true,2000);
  log.observe(Alert::Inlet,true,3000);
  CHECK(log.size()==1 && log.at(0).active && log.at(0).severity()==Severity::Warning);
  log.observe(Alert::Inlet,false,4000);
  CHECK(!log.at(0).active && log.at(0).uptime==2);
  for (unsigned i=0;i<20;++i) log.record(Alert::Save,i*1000);
  CHECK(log.size()==16 && log.at(0).uptime==19 && log.at(15).uptime==4);
  MeterSettings cfg;
  cfg.decode(0x02000000 | (33<<12) | (7<<8) | 1);
  CHECK(cfg.rainLitres==33 && cfg.seconds==7 && !cfg.outlet && !cfg.rainTimeout);
  cfg.rainTimeout=300;
  MeterSettings restored;
  restored.decode(cfg.encode());
  CHECK(restored.rainTimeout==300 && restored.rainLitres==33 && !restored.outlet);
}

void sourceAccounting() {
  using namespace pumpomat;
  constexpr uint32_t day=20094;
  Runtime r;
  MeterSettings cfg;
  cfg.rainLitres=300;
  MeterRecord rec;
  rec.word=cfg.encode();
  rec.usableMl=400000;
  rec.rain.policy.cap10=10; // Credit cap must not clip historical rainfall.
  r.configureMeters(rec);
  r.network().stockholm=false;
  r.setClock(int64_t(day)*86400+3600,true);
  r.setInput(Input::LowOk,false);
  r.advance(4300000);
  CHECK(r.network().post("/api/water/100",true)==202);
  r.advance(50000);
  CHECK(r.output(Output::Valve));
  // Sample between batches, as on the finite-width hardware counters.
  for (unsigned i=0;i<10;++i) {
    if (i==3) r.setInput(Input::LowOk,true); // Leave the low float before the 50 L reserve limit.
    r.pulse(Meter::Inlet,6600);
    r.advance(20000);
  }
  r.advance(50000);
  CHECK(r.network().post("/api/stop")==202);
  r.advance(18000000);
  StatsHistory history(r.statsStorage());
  StatsTotals t;
  CHECK(history.period(day,day,StatsPeriod::Day,t)==StatsResult::Ok);
  CHECK(t[Stat::TapFill].ml==100000 && !t[Stat::TapFill].estimated && !t.wateredMl());
  r.setInput(Input::HighOk,false);
  r.advance(800000);
  CHECK(r.network().draining);
  for (unsigned i=0;i<30;++i) {
    r.pulse(Meter::Outlet,4500);
    r.advance(20000);
  }
  r.setInput(Input::HighOk,true);
  r.advance(1500000);
  CHECK(!r.network().draining);
  r.pulse(Meter::Inlet,660);
  r.advance(100000);
  CHECK(history.period(day,day,StatsPeriod::Year,t)==StatsResult::Ok);
  CHECK(t[Stat::TapFill].ml==100000 && t[Stat::PumpOut].ml==300000);
  CHECK(t[Stat::Collected].um==10000 && t[Stat::Collected].estimated);
  CHECK(!t.wateredMl() && !t[Stat::Demand].ml && !t[Stat::Saved].ml);
  CHECK(r.network().rainCreditMl==140000);
}

int main() {
  sourceAccounting();
  for (bool filling : {false,true}) {
    openFault(filling);
    for (unsigned percent : {0u,37u,100u}) sensorFaults(filling,percent);
  }
  alertCheckpoint();
  alertHistory();
  actuatorFaults(false);
  actuatorFaults(true);
  rainLimit();
  unexpectedFlow();
  sustainedRain();
  pumpOutVolumeSources();
  rainPumpOut();
  fill();
  drain();
  rain(false);
  rain(true);
  outageAndLeak();
  empty();
}
