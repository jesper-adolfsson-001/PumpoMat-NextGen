#include "Runtime.h"
#include <stdexcept>
#include <cstdio>
#include <cstdlib>
#include <map>

using namespace sil;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

// Drive pins directly to exercise states healthy firmware would never request.
struct Bench {
  Time now = 0;
  std::multimap<Time,std::function<void()>> events;
  Board board{now,{},
    [this](Time dt,auto action){events.emplace(now+dt,action);},
    [](const auto&, const auto&){}};
  void advance(Time dt) {
    const auto end = now+dt;
    while (!events.empty() && events.begin()->first<=end) {
      auto next = events.extract(events.begin());
      now = next.key();
      next.mapped()();
    }
    now = end;
  }
};

void latch(Channel channel) {
  Bench b;
  auto& hw = b.board;
  const bool pump = channel==Channel::Pump;
  const auto cmd = pump ? Output::Pump : Output::Valve;
  const auto arm = pump ? Output::PumpRearm : Output::ValveRearm;
  const auto contact = pump ? Input::LowOk : Input::HighOk;
  const auto& c = hw.circuit(channel);
  CHECK(!c.armed && !c.engaged);
  auto rearm = [&] {
    hw.drive(arm,true);
    b.advance(2000);
    hw.drive(arm,false);
  };
  rearm();
  CHECK(!c.armed);
  b.advance(48000);
  hw.drive(cmd,true);
  rearm();
  CHECK(!c.armed && !c.coil);
  hw.drive(cmd,false);
  rearm();
  CHECK(c.armed && !c.driver && !c.coil);
  hw.drive(cmd,true);
  CHECK(c.driver && c.coil && !c.engaged);
  b.advance(pump ? 10000 : 200000);
  CHECK(c.engaged);
  // Short opening interrupts power but does not reach the conditioned input.
  hw.setInput(contact,false);
  CHECK(!c.coil && c.sensed && c.driver);
  b.advance(100);
  hw.setInput(contact,true);
  b.advance(250000);
  CHECK(c.engaged && c.armed && c.coil);
  hw.setInput(contact,false);
  b.advance(249);
  CHECK(c.armed && !c.coil && c.engaged);
  b.advance(1);
  CHECK(!c.armed && !c.driver && !c.sensed);
  b.advance((pump ? 5000 : 200000)-250);
  CHECK(!c.engaged);
  hw.setInput(contact,true);
  b.advance(100000);
  CHECK(!c.armed && !c.coil); // Stuck high command.
  rearm();
  CHECK(!c.armed);
  hw.drive(cmd,false);
  hw.setInput(contact,false);
  hw.drive(arm,true); // Simultaneous raw opening and edge.
  CHECK(!c.armed);
  b.advance(1000);
  hw.setInput(contact,true);
  b.advance(100000);
  hw.drive(arm,true); // Held high through recovery.
  CHECK(!c.armed);
  hw.drive(arm,false);
  rearm();
  CHECK(c.armed);
  hw.drive(cmd,true);
  hw.drive(arm,true); // U15 D low, clears existing permission.
  CHECK(!c.armed && !c.coil);
  hw.drive(cmd,false);
  hw.drive(arm,false);
  hw.setInput(Input::FieldOk,false);
  rearm();
  hw.setInput(Input::FieldOk,true);
  b.advance(50249);
  CHECK(!c.armed);
  rearm(); // Too early by 1 us, never queued.
  CHECK(!c.armed);
  rearm();
  CHECK(c.armed);
}

void running(Runtime& r) {
  // Use the remote entry point to keep the physical rearm and relay timings fixed.
  r.at(4030000,[](Runtime& s){ CHECK(s.network().post("/api/test/enter")==202); });
  r.at(4100000,[](Runtime& s){ s.setInput(Input::RearmKey,false); });
  r.at(4150000,[](Runtime& s){ s.setInput(Input::RearmKey,true); });
  r.at(4200000,[](Runtime& s){
    s.setInput(Input::PumpKey,false);
    s.setInput(Input::ValveKey,false);
  });
  r.advance(4500000);
  for (auto id : {Channel::Pump,Channel::Valve}) CHECK(r.board().circuit(id).engaged);
}

void stoppedFirmware() {
  Runtime r;
  running(r);
  const auto& p = r.board().circuit(Channel::Pump);
  const auto& v = r.board().circuit(Channel::Valve);
  r.freeze(true);
  const auto loops = r.loops();
  r.setInput(Input::LowOk,false);
  r.advance(5000);
  CHECK(!p.engaged && !p.armed && p.command && v.engaged && v.armed);
  r.setInput(Input::LowOk,true);
  r.advance(100000);
  CHECK(!p.coil && p.command && r.loops()==loops);
  r.setInput(Input::FieldOk,false);
  CHECK(!v.coil && !v.armed && v.command);
  r.advance(200000);
  CHECK(!v.engaged);
  r.setInput(Input::FieldOk,true);
  r.advance(100000);
  CHECK(!v.armed && !p.armed && !v.coil && !p.coil);
  r.freeze(false);
  r.advance(2000);
  CHECK(r.loops()>loops && r.output(Output::Valve) && !v.coil);
}

void supplies() {
  Runtime r;
  running(r);
  r.resetMcu();
  CHECK(r.board().circuit(Channel::Pump).armed && !r.output(Output::Pump));
  r.advance(10000);
  CHECK(!r.board().circuit(Channel::Pump).engaged);
  r.at(r.now()+500,[](Runtime& s){ s.setLogic(false); });
  r.at(r.now()+50000,[](Runtime& s){ s.setLogic(true); });
  r.advance(1000);
  CHECK(!r.board().logicOk() && !r.board().circuit(Channel::Valve).armed);
  CHECK(!r.output(Output::Led) && r.backlight().highTicks==4096);
  r.advance(49000);
  CHECK(r.board().logicOk() && r.millis()==0);
  r.advance(4100000);
  CHECK(r.loops()>0 && !r.board().circuit(Channel::Valve).armed);
  r.reset();
  running(r);
  r.setLogic(false);
  CHECK(!r.board().circuit(Channel::Pump).coil && !r.board().circuit(Channel::Valve).coil);
  r.advance(300000);
  CHECK(!r.board().circuit(Channel::Valve).engaged);
}

void conditioning() {
  Timing timing;
  timing.buttonFilter=500;
  timing.flowDelay=100;
  Runtime r(nullptr,0,timing);
  r.setInput(Input::PumpKey,false);
  r.advance(100);
  r.setInput(Input::PumpKey,true);
  r.advance(1000);
  CHECK(r.input(Input::PumpKey));
  r.setInput(Input::PumpKey,false);
  r.advance(500);
  CHECK(!r.input(Input::PumpKey));
  r.pulse(Meter::Outlet,30007);
  r.advance(99);
  CHECK(r.count(Meter::Outlet)==0);
  r.advance(1);
  CHECK(r.count(Meter::Outlet)==7);
  r.pulse(Meter::Outlet,1);
  r.setInput(Input::FieldOk,false);
  r.pulse(Meter::Outlet,3);
  r.advance(200);
  CHECK(r.count(Meter::Outlet)==7);
}

void meterFaults() {
  Runtime r;
  SensorFaults faults;
  faults.percent[0]=37;
  faults.percent[1]=0;
  r.setFaults(faults);
  for (int i=0;i<100;++i) r.pulse(Meter::Inlet,1);
  r.pulse(Meter::Outlet,900);
  CHECK(r.count(Meter::Inlet)==37 && !r.count(Meter::Outlet));
  r.resetMcu();
  CHECK(r.board().faults().percent[0]==37);
  r.pulse(Meter::Inlet,100);
  r.setFaults({});
  r.pulse(Meter::Inlet,100);
  r.pulse(Meter::Outlet,250);
  CHECK(r.count(Meter::Inlet)==137 && r.count(Meter::Outlet)==250);
  faults.percent[1]=150;
  r.setFaults(faults);
  for (int i=0;i<10;++i) r.pulse(Meter::Outlet,1);
  CHECK(r.count(Meter::Outlet)==265);
  faults.percent[1]=201;
  bool rejected=false;
  try { r.setFaults(faults); } catch (const std::invalid_argument&) { rejected=true; }
  CHECK(rejected && r.board().faults().percent[1]==150);
}

int main() {
  meterFaults();
  static_assert(Board::gpio(Output::Pump)==17 && Board::gpio(Output::Valve)==19);
  static_assert(Board::gpio(Output::PumpRearm)==13 && Board::gpio(Output::ValveRearm)==14);
  static_assert(Board::gpio(Input::LowOk)==34 && Board::gpio(Input::HighOk)==35);
  static_assert(Board::gpio(Input::FieldOk)==36 && Board::gpio(Output::Led)==16);
  static_assert(Board::gpio(Meter::Inlet)==26 && Board::gpio(Meter::Outlet)==25);
  static_assert(Board::gpio(Input::ValveKey)==32 && Board::gpio(Input::RearmKey)==33 &&
                Board::gpio(Input::PumpKey)==39);
  latch(Channel::Pump);
  latch(Channel::Valve);
  stoppedFirmware();
  supplies();
  conditioning();
}
