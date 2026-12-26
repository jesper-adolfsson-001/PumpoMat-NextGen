#include "Runtime.h"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using namespace sil;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

void startBoth(Runtime& r) {
  // Use the remote entry point to keep the physical rearm and relay timings fixed.
  r.at(4030000,[](Runtime& s){ CHECK(s.network().post("/api/test/enter")==202); });
  r.at(4100000,[](Runtime& s){s.setInput(Input::RearmKey,false);});
  r.at(4150000,[](Runtime& s){s.setInput(Input::RearmKey,true);});
  r.at(4200000,[](Runtime& s){
    s.setInput(Input::PumpKey,false);
    s.setInput(Input::ValveKey,false);
  });
  r.advance(4500000);
}

void fieldTrip() {
  Runtime r;
  auto& b = r.board();
  auto& p = b.supply();
  const auto& pump = b.circuit(Channel::Pump);
  const auto& valve = b.circuit(Channel::Valve);
  startBoth(r);
  CHECK(pump.engaged && valve.engaged);
  auto loops = r.loops();
  r.setVoltage(21200);
  CHECK(b.fieldOk());
  r.setVoltage(19000);
  CHECK(!b.fieldOk() && !r.input(Input::FieldOk));
  CHECK(!pump.coil && !valve.coil && !pump.armed && !valve.armed);
  CHECK(p.converterMv()==5000 && p.railMv()==5000 && b.logicOk() && !p.usb);
  r.pulse(Meter::Inlet,12);
  r.advance(250000);
  CHECK(r.loops()>loops && r.millis()==4750 && r.count(Meter::Inlet)==12);
  CHECK(r.input(Input::LowOk) && r.input(Input::HighOk));
  CHECK(!pump.engaged && !valve.engaged && !pump.command && !valve.command);
  r.setVoltage(21499);
  CHECK(!b.fieldOk());
  r.setVoltage(21500);
  CHECK(b.fieldOk());
  r.advance(100000);
  CHECK(!pump.armed && !valve.armed && !pump.engaged && !valve.engaged);
}

void coilThresholds() {
  Runtime r;
  Thresholds t;
  t.relay={22500,23500};
  t.valve={22000,23000};
  r.configurePower(t);
  startBoth(r);
  auto& pump = r.board().circuit(Channel::Pump);
  auto& valve = r.board().circuit(Channel::Valve);
  CHECK(pump.coil && valve.coil);
  r.setVoltage(22499);
  CHECK(!pump.coil && valve.coil && pump.driver);
  r.setVoltage(21999);
  CHECK(!valve.coil && valve.driver);
  r.setVoltage(23000);
  CHECK(!pump.coil && valve.coil);
  r.setVoltage(23500);
  CHECK(pump.coil && valve.coil);
}

void converterAndUsb() {
  Runtime r;
  auto& b = r.board();
  auto& p = b.supply();
  r.advance(4200000);
  r.setVoltage(9000);
  CHECK(p.converter && b.logicOk());
  r.advance(500);
  CHECK(!r.input(Input::LowOk) && p.meters);
  r.setVoltage(8999);
  CHECK(!p.converter && !b.logicOk() && r.loops()==0 && !p.meters);
  r.setVoltage(9499);
  CHECK(!b.logicOk());
  r.setVoltage(9500);
  r.advance(4200000);
  CHECK(r.loops()>0 && r.millis()==4200);
  r.setUsb(true);
  r.setVoltage(0);
  CHECK(!p.converter && p.railMv()==5000 && b.logicOk());
  r.advance(5000);
  CHECK(r.millis()==4205);
  r.setLogic(false);
  CHECK(!b.logicOk());
  r.setVoltage(24000);
  CHECK(!b.logicOk()); // Injected logic interruption still takes priority.
  r.setLogic(true);
  r.setUsb(false);
  CHECK(b.logicOk());
  r.setVoltage(0);
  r.setUsb(true);
  CHECK(b.logicOk() && !b.fieldOk());
  r.setUsb(false);
  CHECK(!b.logicOk());
}

void profiles() {
  Runtime r;
  r.advance(4100000);
  r.rampTo(0,240000);
  r.advance(120000);
  CHECK(r.board().supply().inputMv==12000 && r.board().logicOk());
  r.advance(120000);
  CHECK(!r.board().logicOk());
  r.rampTo(24000,240000);
  r.advance(240000);
  CHECK(r.board().logicOk() && r.board().fieldOk());
  r.dipTo(8000,2000);
  r.advance(1999);
  CHECK(!r.board().logicOk());
  r.advance(1);
  CHECK(r.board().logicOk() && r.millis()==0);
  r.dipTo(19000,2000);
  r.setVoltage(15000);
  r.advance(2000);
  CHECK(r.board().supply().inputMv==15000);
  r.rampTo(0,500000);
  r.advance(2000);
  r.setVoltage(24000);
  r.advance(550000);
  CHECK(r.board().supply().inputMv==24000 && r.board().logicOk());
}

void thresholds() {
  Runtime r;
  Thresholds t;
  t.converter={12000,13000};
  t.monitor={15000,15000};
  t.meters={20000,20500};
  t.floats={20000,20500};
  t.valve={16000,22000};
  t.relay={17000,21000};
  r.configurePower(t);
  r.setVoltage(15000);
  r.advance(500);
  CHECK(r.board().fieldOk() && !r.input(Input::LowOk));
  r.pulse(Meter::Outlet,2);
  CHECK(r.count(Meter::Outlet)==0);
  r.setVoltage(11999);
  CHECK(!r.board().logicOk());
  r.setVoltage(12500);
  CHECK(!r.board().logicOk());
  r.setVoltage(13000);
  CHECK(r.board().logicOk());
  t.converter={13000,12000};
  try { r.configurePower(t); CHECK(false); } catch (const std::invalid_argument&) {}
  CHECK(r.board().thresholds().converter.minimum==12000);
  try { r.setVoltage(-1); CHECK(false); } catch (const std::invalid_argument&) {}
  CHECK(r.board().supply().inputMv==13000);
}

int main() {
  fieldTrip();
  coilThresholds();
  converterAndUsb();
  profiles();
  thresholds();
}
