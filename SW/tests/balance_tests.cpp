#include "Runtime.h"
#include <cstdio>
#include <cstdlib>

using namespace sil;
using pumpomat::TankLevel;
using pumpomat::RainCredit;
using pumpomat::RainRecord;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

namespace {
constexpr uint64_t litre=1000000;
constexpr uint32_t day=86400000;

void creditMath() {
  RainCredit rain;
  RainRecord stored;
  const uint32_t start=UINT32_MAX-100;
  rain.restore(stored,start);
  rain.add(60*litre);
  CHECK(rain.depthNm()==2000000 && rain.amount()==280*litre && rain.due(start));
  rain.advance(start+day/2,0);
  CHECK(rain.amount()==245*litre);
  CHECK(rain.deduction(35*litre)==35*litre && rain.amount()==245*litre);
  CHECK(rain.consume(35*litre)==35*litre && rain.depthNm()==1500000);
  CHECK(rain.consume(300*litre)==210*litre && rain.amount()==0);
  rain.add(700*litre);
  CHECK(rain.amount()==1400*litre);
  stored=rain.snapshot(rain.settings(),100);
  rain.restore(stored,0);
  rain.advance(3000,0);
  rain.advance(5000,100+86400);
  CHECK(rain.amount()==1330*litre);
  rain.advance(5000,2000000); // Clock adjustment, no elapsed controller time.
  CHECK(rain.amount()==1330*litre);
  rain.advance(21*day,0);
  CHECK(rain.amount()==0);

  stored.policy.decay10=0;
  stored.policy.efficiency=150;
  stored.policy.collectArea10=125;
  stored.policy.waterArea10=205;
  stored.policy.cap10=30;
  stored.creditNm=0;
  rain.restore(stored,0);
  rain.add(12500000);
  rain.advance(day,0);
  CHECK(rain.amount()==30750000 && rain.depthNm()==1500000);
  auto next=rain.settings();
  next.waterArea10=410;
  next.collectArea10=250;
  rain.saved(rain.snapshot(next,0),0);
  CHECK(rain.depthNm()==1500000 && rain.amount()==61500000);
  rain.add(25*litre);
  CHECK(rain.amount()==123*litre);
  next.cap10=0;
  rain.saved(rain.snapshot(next,0),0);
  rain.add(25*litre);
  CHECK(!rain.amount());
  stored.policy.collectArea10=0;
  rain.restore(stored,0);
  CHECK(rain.settings().collectArea10==300);
  rain.restore(RainRecord::fromLitres(70*litre,0),0);
  CHECK(rain.amount()==70*litre && rain.depthNm()==500000);
}

void references() {
  TankLevel t;
  CHECK(!t.observe(0,240000,true,false,false,false,0,0) && t.percent()==-1);
  t.observe(1000,240000,true,false,false,false,0,0);
  t.observe(2000,240000,true,false,true,false,0,0);
  CHECK(!t.observe(3000,240000,true,false,true,false,0,0) && t.percent()==100);
  t.observe(4000,240000,true,false,false,false,0,60*litre);
  CHECK(t.percent()==75);
  t.observe(5000,240000,true,false,false,false,0,60*litre);
  CHECK(!t.observe(5100,240000,true,false,true,false,0,60*litre));
  t.observe(5200,240000,true,false,false,false,0,60*litre);
  CHECK(t.percent()==75);
  t.observe(6000,240000,true,false,true,false,0,60*litre);
  CHECK(t.observe(6500,240000,true,false,true,false,0,60*litre)==60*litre);
  CHECK(!t.observe(8000,240000,true,false,true,false,0,60*litre));
  t.observe(9000,240000,false,false,false,false,0,60*litre);
  CHECK(t.percent()==-1);
  t.observe(10000,240000,true,true,false,false,0,60*litre);
  CHECK(t.percent()==0);
  t.observe(10500,240000,true,true,false,false,0,60*litre);
  t.observe(11000,240000,true,false,false,true,20*litre,60*litre);
  t.observe(12000,240000,true,false,false,true,20*litre,60*litre);
  t.observe(12500,240000,true,false,true,false,20*litre,60*litre);
  CHECK(!t.observe(13000,240000,true,false,true,false,20*litre,60*litre));
  t.observe(14000,0,true,true,false,false,0,0);
  t.observe(16000,0,true,false,false,false,0,0);
  CHECK(t.percent()==-1);
}

void integration() {
  Runtime r;
  MeterRecord record;
  record.tank.usableMl=240000;
  unsigned saves=0;
  r.configureMeters(record,[&](const MeterRecord& data){ record=data; ++saves; return true; });
  r.setInput(Input::HighOk,false);
  r.advance(5000000);
  CHECK(r.network().tankPercent==100 && !saves);
  r.setInput(Input::HighOk,true);
  r.pulse(Meter::Outlet,27000);
  r.advance(700000);
  CHECK(r.network().tankPercent==75);
  r.setInput(Input::HighOk,false);
  r.advance(300000);
  CHECK(!saves);
  r.advance(300000);
  CHECK(saves==1 && record.rain.creditNm==2000000);
  r.advance(3000000);
  CHECK(saves==1 && r.network().tankPercent==100);
  r.resetMcu();
  r.advance(5000000);
  CHECK(saves==1 && r.network().rainCreditMl>=279994);
  CHECK(r.network().post("/api/water/1",true)==202);
  r.advance(10000);
  r.pulse(Meter::Outlet,450);
  r.advance(1300000);
  CHECK(r.network().rainCreditMl>=279994 && !r.network().manualBusy);
}

void clearRain() {
  Runtime r;
  MeterRecord record;
  record.word=pumpomat::MeterSettings{}.encode();
  record.rain.policy.decay10=0;
  record.rain.creditNm=2000000;
  record.tank.usableMl=240000;
  unsigned saves=0;
  r.configureMeters(record,[&](const MeterRecord& next) {
    if (++saves==1) return false;
    record=next;
    return true;
  });
  r.advance(5000000);
  auto click=[&](Input key) {
    r.setInput(key,false);
    r.advance(25000);
    r.setInput(key,true);
    r.advance(25000);
  };
  click(Input::RearmKey);
  for (unsigned i=0;i<pumpomat::SetupRow::Inlet;++i) click(Input::RearmKey);
  click(Input::PumpKey); // Unsaved inlet toggle
  for (unsigned i=pumpomat::SetupRow::Inlet;i<pumpomat::SetupRow::Count+pumpomat::SetupRow::ClearRain;++i) click(Input::RearmKey);
  click(Input::PumpKey);
  click(Input::PumpKey); // Repeating Open cannot confirm
  click(Input::ValveKey); // Cancel
  CHECK(!saves && r.network().rainCreditMl==280000);
  click(Input::PumpKey);
  click(Input::RearmKey);
  CHECK(saves==1 && r.network().rainCreditMl==280000);
  click(Input::RearmKey); // Retry
  CHECK(saves==2 && !record.rain.creditNm && !r.network().rainCreditMl);
  CHECK(record.rain.policy.cap10==100 && !record.rain.policy.decay10);
  CHECK(record.tank.usableMl==240000 && record.word==pumpomat::MeterSettings{}.encode());
  r.resetMcu();
  r.advance(5000000);
  CHECK(!r.network().rainCreditMl && r.network().inletEnabled);
}

void physicalStorm() {
  Runtime r;
  MeterRecord record;
  pumpomat::MeterSettings settings;
  settings.rainLitres=2;
  record.word=settings.encode();
  record.tank.usableMl=10000;
  unsigned saves=0;
  r.configureMeters(record,[&](const MeterRecord& data){ record=data; ++saves; return true; });
  WaterConfig tank;
  tank.capacity=15;
  tank.initial=tank.high=12;
  tank.low=2;
  tank.hysteresis=0.5;
  tank.pump=60;
  r.startWater(tank);
  r.advance(5100000);
  CHECK(!saves && !r.network().draining);
  CHECK(r.network().post("/api/water/4",true)==202);
  r.advance(6000000);
  CHECK(r.network().tankPercent==60 && !saves);
  r.advance(16000000); // Return from the manual result screen and arm rain pump-out.
  r.setRain(120); // More than the pump can remove.
  r.advance(3000000);
  CHECK(saves==1 && r.network().draining && r.network().rainCreditMl>=18660);
  CHECK(record.rain.creditNm>=133300 && record.rain.creditNm<135000);
  r.advance(5000000);
  CHECK(saves==1 && r.network().stillFull && r.water()->state().overflow>0);
  r.setRain(0);
  r.advance(5000000);
  CHECK(saves==1 && !r.network().draining);
}

void timing() {
  Runtime r;
  MeterRecord record;
  pumpomat::MeterSettings cfg;
  cfg.outlet=false;
  record.word=cfg.encode();
  record.tank.usableMl=240000; // Old calibration must not override the manual span.
  record.usableMl=10000;
  record.timing.drain=1000;
  r.configureMeters(record);
  r.setInput(Input::HighOk,false);
  r.advance(5000000);
  CHECK(r.network().post("/api/water/timed/5",true)==202);
  r.advance(500000);
  r.setInput(Input::HighOk,true);
  r.advance(4600000);
  CHECK(r.network().tankPercent==50);
  r.setInput(Input::HighOk,false);
  r.advance(600000);
  CHECK(r.network().rainCreditMl>=23332 && r.network().rainCreditMl<=23334);
}
}
int main() {
  creditMath();
  references();
  integration();
  clearRain();
  physicalStorm();
  timing();
}
