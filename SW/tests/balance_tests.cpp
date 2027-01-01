#include "SetupKeys.h"
#include "Runtime.h"
#include "PumpOutRain.h"
#include "DatedRainCredit.h"
#include "ScheduledDose.h"
#include <cstdio>
#include <cstdlib>

using namespace sil;
using pumpomat::TankLevel;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

namespace {
constexpr uint64_t litre=1000000;
constexpr uint32_t day=86400000;

void forecastDebtAndAgeing() {
  using namespace pumpomat;
  MeterSettings cfg;
  cfg.weekly.enabled=1;
  constexpr unsigned mon=19723;
  WateringBalance balance;
  balance.credit.add(mon,2000000);
  auto dose=planDose(cfg,mon,balance,20,3000);
  CHECK(dose.after.debtUl==420*litre && dose.savedUl==280*litre);
  CHECK(!dose.after.credit.depthNm());
  // A real discharge earns 3 mm over the two equal 140 m2 areas.
  PumpOutRain rain;
  CHECK(calculatePumpOutRain(210*litre,1400,1400,false,rain));
  dose.after.credit.add(mon,rain.effectiveNm());
  CHECK(dose.after.debtUl==420*litre);
  const auto wed=planDose(cfg,mon+2,dose.after,20,0);
  CHECK(wed.spentNm==2167500 && wed.savedUl==303450000);
  CHECK(wed.requestLitres==817 && !wed.after.debtUl);
  // Enough credit for the entire demand leaves surplus, never forecast debt.
  balance.credit.add(mon,5000000);
  const auto covered=planDose(cfg,mon,balance,20,5000);
  CHECK(covered.outcome==ScheduledDose::Outcome::Covered && !covered.forecastUl);
  CHECK(!covered.after.debtUl && covered.after.credit.depthNm()==2000000);
}

void pumpOutRainMath() {
  using pumpomat::PumpOutRain;
  PumpOutRain rain;
  CHECK(calculatePumpOutRain(300*litre,300,1400,false,rain));
  CHECK(rain.volumeUl==300*litre && !rain.timed);
  CHECK(rain.naturalNm==10000000 && rain.appliedNm==2142857);
  CHECK(rain.effectiveNm()==12142857);
  const auto first=rain;
  CHECK(calculatePumpOutRain(300*litre,250,1400,false,rain));
  CHECK(rain.naturalNm==12000000 && rain.appliedNm==first.appliedNm);
  CHECK(rain.volumeUl==first.volumeUl && rain.effectiveNm()==14142857);

  CHECK(calculatePumpOutRain(0,300,1400,false,rain));
  CHECK(!rain.volumeUl && !rain.effectiveNm());
  CHECK(calculatePumpOutRain(1250000,125,250,true,rain)); // 1.25 L, 12.5 and 25 m²
  CHECK(rain.timed && rain.naturalNm==100000 && rain.appliedNm==50000);
  CHECK(calculatePumpOutRain(1,20,21,false,rain));
  CHECK(rain.naturalNm==1 && rain.appliedNm==0); // 0.5 nm rounds up.
  CHECK(!calculatePumpOutRain(litre,0,1400,true,rain));
  CHECK(!rain.volumeUl && !rain.effectiveNm() && !rain.timed);
  CHECK(!calculatePumpOutRain(litre,300,0,false,rain));
  CHECK(!calculatePumpOutRain(litre,10001,1400,false,rain));
  CHECK(!calculatePumpOutRain(litre,300,10001,false,rain));
  CHECK(!calculatePumpOutRain(UINT64_MAX,1,1,false,rain));
  CHECK(calculatePumpOutRain(3000*litre,10,10,false,rain));
  CHECK(rain.effectiveNm()==6000000000ULL); // No cap or 32-bit truncation.

  // Three independent 100 L events round to within one nm per component
  // of a single 300 L event. Never sum equivalent lawn litres as throughput.
  uint64_t volume=0,natural=0,applied=0;
  for (unsigned i=0;i<3;++i) {
    CHECK(calculatePumpOutRain(100*litre,300,1400,false,rain));
    volume+=rain.volumeUl;
    natural+=rain.naturalNm;
    applied+=rain.appliedNm;
  }
  CHECK(volume==first.volumeUl);
  CHECK(natural+1==first.naturalNm && applied==first.appliedNm+1);
}

void datedCredit() {
  using pumpomat::DatedRainCredit;
  constexpr uint32_t today=20000,mm=1000000;
  DatedRainCredit rain;
  CHECK(rain.settings().memoryDays==7 && rain.settings().retentionPermille==850);
  CHECK(rain.add(today,10*mm)==10*mm);
  auto partial=rain;
  CHECK(partial.consume(today,5*mm)==5*mm);
  partial.advance(today+1);
  CHECK(partial.depthNm()==4250000);
  rain.advance(today+1);
  CHECK(rain.depthNm()==8500000);
  rain.advance(today+2);
  CHECK(rain.depthNm()==7225000);
  rain.advance(today+6);
  CHECK(rain.depthNm()==3771496);
  rain.advance(today+7);
  CHECK(!rain.depthNm());

  // The original event stays intact when the live cap rejects part of it.
  pumpomat::PumpOutRain event;
  CHECK(calculatePumpOutRain(300*litre,300,1400,false,event));
  CHECK(rain.add(today+7,event.effectiveNm())==12142857);
  CHECK(rain.add(today+7,event.effectiveNm())==12142857);
  CHECK(rain.add(today+7,event.effectiveNm())==5714286);
  CHECK(rain.add(today+7,mm)==0 && event.effectiveNm()==12142857);
  CHECK(rain.depthNm()==30*mm);
  CHECK(rain.consume(today+7,UINT64_MAX)==30*mm && !rain.depthNm());
  rain.advance(today+8);
  CHECK(!rain.depthNm());

  DatedRainCredit buckets;
  auto cfg=buckets.settings();
  cfg.retentionPermille=1000;
  cfg.memoryDays=14;
  CHECK(buckets.configure(cfg));
  CHECK(buckets.add(today,6*mm)==6*mm);
  CHECK(buckets.add(today+1,4*mm)==4*mm);
  CHECK(buckets.consume(today+8,5*mm)==5*mm);
  buckets.advance(today+13);
  CHECK(buckets.depthNm()==5*mm);
  buckets.advance(today+14);
  CHECK(buckets.depthNm()==4*mm); // Only the unspent 1 mm of day zero expired.
  buckets.advance(today+15);
  CHECK(!buckets.depthNm());

  CHECK(buckets.add(today+16,6*mm)==6*mm);
  CHECK(buckets.add(today+18,5*mm)==5*mm);
  cfg.memoryDays=1;
  CHECK(buckets.configure(cfg) && buckets.depthNm()==5*mm);
  cfg.memoryDays=14;
  CHECK(buckets.configure(cfg) && buckets.depthNm()==5*mm);
  cfg.cap10=25;
  CHECK(buckets.configure(cfg) && buckets.depthNm()==2500000);
  cfg.cap10=300;
  cfg.memoryDays=1;
  CHECK(buckets.configure(cfg) && buckets.depthNm()==2500000);
  buckets.advance(today+19);
  CHECK(!buckets.depthNm());

  cfg.memoryDays=7;
  cfg.retentionPermille=0;
  CHECK(buckets.configure(cfg));
  CHECK(buckets.add(today+20,UINT64_MAX)==30*mm);
  buckets.advance(today+21);
  CHECK(!buckets.depthNm());
  cfg.cap10=0;
  CHECK(buckets.configure(cfg) && !buckets.add(today+21,mm));
  cfg.cap10=300;
  cfg.retentionPermille=500;
  CHECK(buckets.configure(cfg));
  CHECK(buckets.add(today+21,3)==3);
  buckets.advance(today+22);
  CHECK(buckets.depthNm()==2); // Half a nanometre rounds up.
  cfg.memoryDays=0;
  CHECK(!buckets.configure(cfg));
  cfg.memoryDays=15;
  CHECK(!buckets.configure(cfg));
  cfg.memoryDays=7;
  cfg.retentionPermille=1001;
  CHECK(!buckets.configure(cfg));
  cfg.retentionPermille=850;
  cfg.cap10=pumpomat::RainPolicy::maxDepth10+1;
  CHECK(!buckets.configure(cfg));
  CHECK(buckets.depthNm()==2 && buckets.settings().retentionPermille==500);
  buckets.clear();
  CHECK(!buckets.depthNm());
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
  CHECK(!saves && !record.rain.creditNm);
  r.advance(3000000);
  CHECK(!saves && r.network().tankPercent==100);
  r.resetMcu();
  r.advance(5000000);
  CHECK(!saves && !r.network().rainCreditMl);
  CHECK(r.network().post("/api/water/1",true)==202);
  r.advance(10000);
  r.pulse(Meter::Outlet,450);
  r.advance(1300000);
  CHECK(!r.network().rainCreditMl && !r.network().manualBusy);
}

void clearRain() {
  Runtime r;
  MeterRecord record;
  record.word=pumpomat::MeterSettings{}.encode();
  record.rain.policy.retentionPermille=1000;
  record.rain.creditNm=2000000;
  record.debtUl=140000000;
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
  paneltest::highlight(pumpomat::SetupRow::Cap,[&]{click(Input::RearmKey);},[&]{click(Input::PumpKey);},false);
  click(Input::PumpKey); click(Input::PumpKey); click(Input::RearmKey); // Unsaved cap.
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Cap,pumpomat::SetupRow::ClearRain);++i) click(Input::RearmKey);
  click(Input::PumpKey);
  click(Input::PumpKey); // Repeating Open cannot confirm
  click(Input::ValveKey); // Cancel
  CHECK(!saves && r.network().rainCreditMl==280000);
  click(Input::PumpKey);
  click(Input::RearmKey);
  CHECK(saves==1 && r.network().rainCreditMl==280000);
  click(Input::RearmKey); // Retry
  CHECK(saves==2 && !record.rain.creditNm && !r.network().rainCreditMl);
  CHECK(record.debtUl==140000000);
  CHECK(record.rain.policy.cap10==300 && record.rain.policy.retentionPermille==1000);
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
  r.setClock(1736139600,true);
  r.startWater(tank);
  r.advance(5100000);
  CHECK(!saves && !r.network().draining);
  CHECK(r.network().post("/api/water/4",true)==202);
  r.advance(6000000);
  CHECK(r.network().tankPercent==60 && !saves);
  r.advance(16000000); // Return from the manual result screen and arm rain pump-out.
  r.setRain(120); // More than the pump can remove.
  r.advance(3000000);
  CHECK(!saves && r.network().draining && !r.network().rainCreditMl);
  r.advance(5000000);
  CHECK(!saves && r.network().stillFull && r.water()->state().overflow>0);
  r.setRain(0);
  r.advance(5000000);
  CHECK(saves==1 && !r.network().draining);
  CHECK(record.rain.creditNm>0 && record.credits[0]==record.rain.creditNm);
  const auto depth=record.rain.creditNm;
  r.resetMcu();
  r.setClock(1736139600+86400,true);
  r.advance(5000000);
  CHECK(record.credits[1]==(depth*850+500)/1000 && !record.credits[0]);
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
  CHECK(!r.network().rainCreditMl);
}
}
int main() {
  forecastDebtAndAgeing();
  pumpOutRainMath();
  datedCredit();
  references();
  integration();
  clearRain();
  physicalStorm();
  timing();
}
