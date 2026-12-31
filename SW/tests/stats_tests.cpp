#include "StatsFiles.h"
#include "Runtime.h"
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

using namespace pumpomat;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); } } while (false)

namespace {
constexpr auto ok=StatsResult::Ok;
constexpr uint32_t monday=19723; // 2024-01-01
StatsDelta manual(uint32_t ml) {
  StatsDelta d;
  d.set(Stat::Manual,ml);
  return d;
}

void quantities() {
  sil::StatsMemory store;
  StatsHistory history(store);
  StatsTotals t;
  RainPolicy area;
  CHECK(history.record(monday,{},area)==ok && store.weeks.empty());
  CHECK(history.record(0,manual(1),area)==StatsResult::Invalid);
  CHECK(history.totals(monday,monday,monday,t)==ok && t.activeDays==0 && t.savedPermille()==-1);
  CHECK(store.weeks.empty());
  StatsDelta d;
  d.set(Stat::Scheduled,840000);
  d.set(Stat::Saved,560000);
  d.set(Stat::PumpOut,60000,true);
  d.set(Stat::Collected,90000);
  CHECK(history.record(monday,d,area)==ok);
  CHECK(history.totals(monday,monday,monday,t)==ok);
  CHECK(t.wateredMl()==840000 && t.savedPermille()==400);
  CHECK(t[Stat::Scheduled].um==6000 && t[Stat::Saved].um==4000);
  CHECK(t[Stat::PumpOut].um==429 && t[Stat::PumpOut].estimated);
  CHECK(t[Stat::Collected].um==3000 && t[Stat::Collected].estimated);
  area.waterArea10=800;
  area.collectArea10=600;
  d=manual(160000);
  d.set(Stat::Collected,60000);
  CHECK(history.record(monday,d,area)==ok);
  CHECK(history.totals(monday,monday,monday,t)==ok);
  CHECK(t.activeDays==1 && t.wateredMl()==1000000 && t.savedPermille()==400);
  CHECK(t[Stat::Manual].um==2000 && t[Stat::Scheduled].um==6000);
  CHECK(t[Stat::Collected].um==4000 && !t[Stat::Manual].estimated);
  CHECK(store.weeks.begin()->second.size()==55);
  d={};
  d.set(Stat::Saved,10000);
  CHECK(history.record(monday+1,d,area)==ok);
  CHECK(history.totals(monday+1,monday+1,monday+1,t)==ok);
  CHECK(t.savedPermille()==1000 && !t.wateredMl());
}

void calendar() {
  sil::StatsMemory store;
  StatsHistory h(store);
  StatsTotals t;
  const uint32_t leap=19782, jan=20089; // 2024-02-29 and 2025-01-01
  for (auto day:{leap,leap+1,jan-1,jan,jan+4}) CHECK(h.record(day,manual(1000),{})==ok);
  CHECK(store.weeks.size()==2);
  CHECK(h.totals(jan+4,leap-28,leap,t)==ok && t.wateredMl()==1000);
  CHECK(h.totals(jan+4,leap+2,jan-2,t)==ok && !t.activeDays);
  CHECK(h.totals(jan+4,jan-2,jan+4,t)==ok && t.wateredMl()==3000);
  CHECK(h.totals(jan+4,jan,jan+4,t)==ok && t.wateredMl()==2000);
  CHECK(h.period(jan+4,leap-28,StatsPeriod::Month,t)==ok && t.wateredMl()==1000);
  CHECK(h.period(jan+4,leap,StatsPeriod::Year,t)==StatsResult::Invalid);
  CHECK(h.period(jan+4,jan,StatsPeriod::Week,t)==ok && t.wateredMl()==3000);
  CHECK(h.period(jan+4,jan,StatsPeriod::Year,t)==ok && t.wateredMl()==2000);
  CHECK(h.period(jan,jan,StatsPeriod::Year,t)==ok && t.wateredMl()==1000);
  CHECK(h.period(jan,jan+1,StatsPeriod::Month,t)==StatsResult::Invalid);
  CHECK(h.totals(jan,jan,jan+1,t)==StatsResult::Invalid);
  CHECK(h.totals(jan,jan,jan-1,t)==StatsResult::Invalid);
  CHECK(h.totals(0,0,0,t)==StatsResult::Invalid);
  CHECK(store.weeks.size()==2);
  // More than two years offline. Expiration takes no writes and stale slots read as empty.
  CHECK(h.totals(jan+756,jan+756,jan+756,t)==ok && !t.activeDays);
  CHECK(store.weeks.size()==2);
  CHECK(h.record(jan+756,manual(7),{})==ok);
  CHECK(h.totals(jan+756,jan+756,jan+756,t)==ok && t.wateredMl()==7);
  CHECK(h.record(jan,manual(8),{})==StatsResult::NewerWeek);
}

void wateringChart() {
  sil::StatsMemory store;
  StatsHistory history(store);
  StatsView view;
  view.period=StatsPeriod::Week;
  view.screen=StatsView::Water;
  view.latest();
  constexpr uint32_t jan1=18628; // Friday 2021-01-01, ISO week 53 of 2020.
  view.refresh(jan1,&store);
  CHECK(view.result==ok && !view.bars[7].available());
  CHECK(view.bars[7].week==53 && view.bars[7].year==2020);
  view.input(false,false,true);
  CHECK(view.screen==StatsView::Tap);
  view.input(false,false,true);
  CHECK(view.screen==StatsView::PumpOut);
  view.input(false,false,true);
  view.refresh(jan1,&store);
  CHECK(view.screen==StatsView::Year && view.detail.savedPermille()==-1);
  CHECK(history.record(jan1-1,manual(40000),{})==ok);
  StatsDelta d;
  d.set(Stat::Saved,560000);
  CHECK(history.record(jan1,d,{})==ok);
  d=manual(160000);
  d.set(Stat::Scheduled,840000,true);
  CHECK(history.record(jan1+3,d,{})==ok);
  view.refresh(jan1,&store);
  CHECK(view.detail.savedPermille()==1000 && !view.detail.wateredMl());
  view.refresh(jan1+3,&store);
  CHECK(view.detail.savedPermille()==400 && view.detail.wateredMl()==1000000);
  view.input(false,true,false);
  view.refresh(jan1+3,&store);
  CHECK(view.screen==StatsView::PumpOut && view.selected==7);
  CHECK(view.bars[7].week==1 && view.bars[7].year==2021);
  CHECK(view.bars[7].totals[Stat::Scheduled].estimated && view.bars[7].totals.wateredMl()==1000000 && !view.bars[7].totals[Stat::Saved].ml);
  view.move(true);
  CHECK(view.selected==6 && view.bars[6].totals.wateredMl()==40000 && view.bars[6].totals[Stat::Saved].ml==560000);
  CHECK(!view.bars[5].available() && !view.dirty);
  view.refresh(0,&store);
  CHECK(view.result==StatsResult::Invalid);
  view.refresh(jan1,nullptr);
  CHECK(view.result==StatsResult::StorageError);
}

void rainChart() {
  sil::StatsMemory store;
  StatsHistory history(store);
  RainPolicy area;
  StatsDelta d;
  d.set(Stat::Collected,60000);
  d.set(Stat::PumpOut,30000);
  CHECK(history.record(monday,d,area)==ok); // 30 m2
  area.collectArea10=150;
  d.set(Stat::Collected,15000);
  d.set(Stat::PumpOut,30000,true);
  CHECK(history.record(monday+1,d,area)==ok); // 15 m2
  d.set(Stat::Collected,0);
  d.set(Stat::PumpOut,45000);
  CHECK(history.record(monday+14,d,area)==ok);
  StatsView v;
  v.period=StatsPeriod::Week;
  v.latest();
  v.screen=StatsView::Tap;
  v.refresh(monday+14,&store);
  v.input(false,false,true);
  CHECK(v.screen==StatsView::PumpOut && v.bars[7].value(v.screen,false)==45000);
  CHECK(!v.bars[7].totals[Stat::PumpOut].estimated);
  v.move(true);
  CHECK(!v.bars[v.selected].available());
  v.move(true);
  CHECK(v.selected==5 && !v.dirty);
  CHECK(v.bars[5].value(v.screen,false)==60000 && v.bars[5].totals[Stat::PumpOut].estimated);
  v.input(false,false,true);
  CHECK(v.screen==StatsView::Year);
  v.input(false,false,true);
  CHECK(v.screen==StatsView::Lawn);
  v.refresh(monday+14,&store);
  v.input(false,false,true);
  CHECK(v.screen==StatsView::Rain && v.selected==5 && !v.dirty);
  CHECK(v.bars[5].value(v.screen,false)==3000 && v.bars[5].totals[Stat::Collected].ml==75000);
  v.input(false,false,true);
  CHECK(v.screen==StatsView::Water && v.selected==5 && !v.bars[5].value(v.screen,false));
}

void oldDischarge() {
  // Watering 8 page for 2024-01-01: 300 L, 10 mm over the collector.
  sil::StatsMemory store;
  store.weeks[9]={80,77,83,1,1,11,0,0,1,8,0,224,147,4,0,16,39,0,0,71,228,97,245};
  StatsHistory h(store,1000);
  StatsTotals t;
  CHECK(h.totals(monday,monday,monday,t)==ok && t.lawnUm()==3000 && !store.writes);
  RainPolicy area;
  area.waterArea10=1000;
  StatsDelta d;
  d.set(Stat::PumpOut,100000);
  CHECK(h.record(monday,d,area)==ok);
  StatsHistory afterEdit(store,500);
  CHECK(afterEdit.totals(monday,monday,monday,t)==ok && t.lawnUm()==4000);
}

void lawnChart() {
  sil::StatsMemory store;
  StatsHistory history(store);
  RainPolicy area;
  area.waterArea10=1000;
  area.collectArea10=300;
  StatsDelta d=manual(100000);
  d.set(Stat::Collected,180000); // 6 mm
  d.set(Stat::PumpOut,180000);   // 1.8 mm
  d.set(Stat::Scheduled,720000); // 7.2 mm
  d.set(Stat::TapFill,900000);
  d.set(Stat::Saved,500000);
  d.set(Stat::Demand,1220000);
  const auto today=monday+70;
  CHECK(history.record(today,d,area)==ok);
  for (unsigned i=1;i<=10;++i) CHECK(history.record(today-7*i,manual(100000*i),area)==ok);
  StatsView v;
  v.screen=StatsView::Lawn;
  for (auto period:{StatsPeriod::Day,StatsPeriod::Month,StatsPeriod::Week}) {
    v.period=period;
    v.latest();
    v.refresh(today,&store,500); // Area edits must not rescale past discharge.
    auto& bar=v.bars[v.selected];
    CHECK(v.result==ok && bar.totals[Stat::PumpOut].um==1800);
    CHECK(bar.value(v.screen,false)==(period==StatsPeriod::Month ? 17000 : 16000));
    CHECK(bar.value(v.screen,true)==bar.value(v.screen,false));
  }
  CHECK(v.averageAvailable && v.averageUm==2500);
  for (unsigned i=1;i<=7;++i) {
    v.move(true);
    CHECK(v.dirty);
    v.refresh(today,&store);
    CHECK(v.averageAvailable && v.averageUm==1000*i+1500);
  }
  v.move(true);
  v.refresh(today,&store);
  CHECK(!v.averageAvailable); // No event eleven weeks ago.
  d={};
  d.flags=MissingCoverage;
  CHECK(history.record(today-14,d,area)==ok);
  v.latest();
  v.refresh(today,&store);
  CHECK(!v.averageAvailable);
}

void dailyAndYear() {
  sil::StatsMemory store;
  StatsHistory history(store);
  StatsView v;
  v.refresh(monday,&store);
  CHECK(v.screen==StatsView::Lawn && v.columns()==7 && v.selected==6);
  CHECK(v.bars[6].year==2024 && v.bars[6].day==1 && v.bars[6].partial);
  CHECK(v.bars[5].year==2023 && v.bars[5].day==31 && !v.bars[5].partial);
  StatsDelta d=manual(100000);
  d.set(Stat::Scheduled,300000);
  d.set(Stat::Saved,200000);
  d.set(Stat::TapFill,100000,true);
  d.set(Stat::PumpOut,300000);
  d.set(Stat::Collected,300000);
  CHECK(history.record(monday,d,{})==ok);
  for (auto period:{StatsPeriod::Day,StatsPeriod::Week,StatsPeriod::Month}) {
    v.period=period;
    v.latest();
    v.refresh(monday,&store);
    const auto& bar=v.bars[v.selected];
    CHECK(bar.value(StatsView::Tap,false)==100000 && bar.totals[Stat::TapFill].estimated);
    CHECK(bar.value(StatsView::PumpOut,true)==300000 && bar.value(StatsView::Rain,false)==10000);
    CHECK(bar.totals.savedPermille()==400 && bar.totals.wateredMl()==400000);
  }
  v.screen=StatsView::Year;
  v.refresh(monday,&store);
  CHECK(v.detail.savedPermille()==400 && v.detail[Stat::Manual].ml==100000);
  v.refresh(monday+366,&store);
  CHECK(v.detail.savedPermille()==-1 && !v.detail.activeDays);
}

void memoryIndependence() {
  for (unsigned memory:{1u,14u}) {
    sil::Runtime sim;
    MeterSettings cfg;
    cfg.rainLitres=3;
    MeterRecord rec;
    rec.word=cfg.encode();
    rec.rain.policy.memoryDays=memory;
    rec.usableMl=240000;
    sim.configureMeters(rec);
    sim.network().stockholm=false;
    const int64_t start=int64_t(monday)*86400+3600;
    sim.setClock(start,true);
    sim.advance(5100000);
    sim.setInput(Input::HighOk,false);
    sim.advance(800000);
    CHECK(sim.network().draining);
    sim.pulse(Meter::Outlet,1350);
    sim.setInput(Input::HighOk,true);
    sim.advance(1500000);
    CHECK(sim.network().rainCreditMl>0);
    const unsigned elapsed=memory==1 ? 1 : 8;
    sim.setClock(start+elapsed*86400,true);
    sim.advance(100000);
    StatsView v;
    v.refresh(monday+elapsed,&sim.statsStorage());
    CHECK(v.result==ok && v.columns()==7);
    if (memory==1) {
      CHECK(!sim.network().rainCreditMl);
      CHECK(v.bars[5].value(StatsView::Rain,false)==100);
    } else {
      CHECK(sim.network().rainCreditMl>0);
      for (unsigned i=0;i<7;++i) CHECK(!v.bars[i].available());
      v.period=StatsPeriod::Week;
      v.latest();
      v.refresh(monday+elapsed,&sim.statsStorage());
      CHECK(v.bars[6].value(StatsView::Rain,false)==100);
    }
  }
}

void historyNavigation() {
  sil::StatsMemory store;
  StatsHistory h(store);
  const uint32_t today=monday+366+31+14; // 15 Feb 2025
  StatsDelta d;
  d.set(Stat::TapFill,100000);
  d.set(Stat::PumpOut,300000);
  d.set(Stat::Collected,300000,true);
  d.flags=DebtChanged;
  d.debtUm=1200;
  CHECK(h.record(today-6,d,{})==ok);
  StatsTotals t;
  CHECK(h.period(today,today-6,StatsPeriod::Day,t)==ok);
  CHECK(t[Stat::TapFill].ml==100000 && !t[Stat::TapFill].um && !t.wateredMl());
  CHECK(t[Stat::Collected].um==10000 && t[Stat::PumpOut].ml==300000 && t.debtUm==1200);
  CHECK(h.period(today,today-7,StatsPeriod::Day,t)==StatsResult::Invalid);
  CHECK(h.period(today,today-51*7,StatsPeriod::Week,t)==ok);
  CHECK(h.period(today,today-52*7,StatsPeriod::Week,t)==StatsResult::Invalid);
  CHECK(h.period(today,monday+60,StatsPeriod::Month,t)==ok);
  CHECK(h.period(today,monday+59,StatsPeriod::Month,t)==StatsResult::Invalid);
  d.debtUm=200;
  CHECK(h.record(today,d,{})==ok);
  CHECK(h.period(today,today,StatsPeriod::Year,t)==ok && t.partial);
  CHECK(t.debtUm==200 && t[Stat::TapFill].ml==200000 && t[Stat::Collected].um==20000);
  CHECK(h.period(today+8,today,StatsPeriod::Month,t)==ok && t[Stat::PumpOut].ml==600000);
  const auto original=store.weeks;
  for (bool monthly:{false,true}) {
    StatsView v;
    v.period=monthly ? StatsPeriod::Month : StatsPeriod::Week;
    v.latest();
    v.refresh(today,&store);
    CHECK(v.limit()==(monthly ? 11u : 51u) && v.bars[v.selected].partial);
    for (unsigned n=1;n<=v.limit();++n) {
      v.move(true);
      if (v.dirty) v.refresh(today,&store);
      CHECK(v.age()==n && v.result==ok);
    }
    CHECK(!v.canMove(true));
    while (v.canMove(false)) {
      v.move(false);
      if (v.dirty) v.refresh(today,&store);
    }
    CHECK(!v.age() && store.weeks==original);
  }
  StatsView iso;
  iso.period=StatsPeriod::Week;
  iso.latest();
  sil::StatsMemory isoStore;
  iso.refresh(18631,&isoStore);
  CHECK(iso.bars[7].week==1 && iso.bars[7].year==2021 && iso.bars[6].week==53);
}

void referenceHistory() {
  sil::StatsMemory store;
  StatsHistory h(store);
  MeterSettings cfg;
  cfg.weekly.enabled=cfg.weather.enabled=1;
  cfg.weather.latitude=cfg.weather.longitude=0;
  cfg.et0.maximum10=200;
  Et0Week samples;
  for (unsigned i=0;i<7;++i) {
    if (i==3) {
      cfg.et0.factorPercent=100;
      cfg.et0.mode=Et0Policy::Automatic;
    }
    CHECK(h.references(monday+i,cfg,1,{})==ok);
    samples.days[i]={monday+i,uint16_t(i ? 400 : 0)};
  }
  StatsTotals t;
  CHECK(h.references(monday+7,cfg,2,samples)==ok); // different zone
  CHECK(h.period(monday+7,monday,StatsPeriod::Week,t)==ok && !t.et0Days);
  CHECK(h.references(monday+7,cfg,1,samples)==ok);
  CHECK(h.period(monday+7,monday,StatsPeriod::Week,t)==ok);
  CHECK(t.referenceDays==7 && t.manualTargetUm==15000 && t.et0Days==7 && t.et0Um==22400);
  CHECK(t.modes==3 && !t.activeDays && !t.lawnUm() && t.savedPermille()==-1);
  const auto writes=store.writes;
  samples.days[1].depth100=1500;
  CHECK(h.references(monday+7,cfg,1,samples)==ok && store.writes==writes);
  for (auto period:{StatsPeriod::Year,StatsPeriod::Month}) {
    CHECK(h.period(monday+7,monday,period,t)==ok && t.referenceDays==8 && t.et0Days==7);
    CHECK(t.et0Um==22400 && t.manualTargetUm==17143 && !t.wateredMl());
  }
  CHECK(h.totals(monday+7,monday,monday,t)==ok && t.et0Days==1 && !t.et0Um);
  CHECK(h.period(monday+7,monday+7,StatsPeriod::Day,t)==ok && !t.et0Days && t.modes==2);
  CHECK(store.clearHistory());
  CHECK(h.references(monday+7,cfg,1,samples)==ok);
  CHECK(h.period(monday+7,monday,StatsPeriod::Week,t)==ok && !t.referenceDays && !t.et0Days);
}

void fullRing() {
  sil::StatsMemory store;
  StatsHistory h(store);
  StatsDelta d;
  for (unsigned i=0;i<statCount;++i) d.set(Stat(i),10000000);
  d.flags=DebtChanged;
  for (unsigned i=0;i<378;++i) {
    CHECK(h.record(monday+i,d,{},i+1)==ok);
    CHECK(h.references(monday+i,{},0,{})==ok);
  }
  CHECK(store.weeks.size()==54);
  for (const auto& w:store.weeks) CHECK(w.second.size()==StatsStorage::maxBytes);
  StatsTotals t;
  CHECK(h.oldest(monday+377)==monday);
  CHECK(h.totals(monday+377,monday,monday+377,t)==ok);
  CHECK(t.activeDays==378 && t[Stat::Manual].ml==3780000000ULL);
  CHECK(h.oldest(monday+378)==monday+7);
  CHECK(h.totals(monday+378,monday+6,monday+7,t)==StatsResult::Invalid);
  CHECK(h.record(monday+378,manual(500),{})==ok);
  CHECK(store.weeks.size()==54);
  CHECK(h.totals(monday+378,monday+7,monday+378,t)==ok && t.activeDays==372);
  CHECK(t[Stat::Manual].ml==3710000500ULL);
}

struct Failure : StatsStorage {
  bool readable=true;
  unsigned attempts=0;
  bool readWeek(unsigned,uint8_t*,unsigned& n) override { n=0; return readable; }
  bool replaceWeek(unsigned,const uint8_t*,unsigned) override { ++attempts; return false; }
};

void errors() {
  Failure io;
  StatsHistory bad(io);
  CHECK(bad.record(monday,{}, {})==ok && io.attempts==0);
  CHECK(bad.record(monday,manual(1),{})==StatsResult::StorageError && io.attempts==1);
  io.readable=false;
  CHECK(bad.record(monday,manual(1),{})==StatsResult::StorageError && io.attempts==1);
  sil::StatsMemory store;
  StatsHistory h(store);
  RainPolicy p;
  p.waterArea10=0;
  CHECK(h.record(monday,manual(1),p)==StatsResult::Invalid && store.weeks.empty());
  CHECK(h.record(monday,manual(UINT32_MAX),{})==ok);
  auto& bytes=store.weeks.begin()->second;
  const auto original=bytes;
  CHECK(bytes.size()==23);
  CHECK(h.record(monday,manual(1),{})==StatsResult::Overflow && bytes==original);
  for (unsigned i=0;i<bytes.size();++i) {
    bytes[i]^=1;
    CHECK(h.record(monday,manual(2),{})==StatsResult::Corrupt);
    bytes[i]^=1;
    CHECK(bytes==original);
  }
  bytes.pop_back();
  StatsTotals t;
  CHECK(h.totals(monday,monday,monday,t)==StatsResult::Corrupt);
}

constexpr int64_t due=int64_t(monday)*86400+5*3600;

StatsTotals daily(sil::Runtime& sim,uint32_t day=monday) {
  StatsTotals t;
  CHECK(StatsHistory(sim.statsStorage()).totals(day,day,day,t)==ok);
  return t;
}

void scheduled() {
  enum Case { Covered, Stopped, Blackout, Failed, Timed };
  for (auto scenario:{Covered,Stopped,Blackout,Failed,Timed}) {
    sil::Runtime sim;
    MeterRecord rec;
    rec.rain.policy.minimum10=0;
    rec.weekly.enabled=1;
    rec.weekly.target=30; // 140 L on Monday
    rec.rain.policy.retentionPermille=1000;
    rec.rain.creditNm=scenario==Covered ? 1500000 : 500000;
    if (scenario==Timed) {
      MeterSettings cfg;
      cfg.outlet=false;
      rec.word=cfg.encode();
      rec.timedWeeklyApproved=1;
      rec.timing={1000,1000};
      rec.usableMl=240000;
    }
    sim.configureMeters(rec,[scenario](const MeterRecord&){return scenario!=Failed;});
    sim.advance(4200000);
    sim.network().stockholm=false;
    sim.setClock(due,true);
    sim.advance(50000);
    if (scenario==Failed) {
      CHECK(!daily(sim).activeDays && daily(sim).referenceDays==1 && sim.network().rainCreditMl==70000);
      continue;
    }
    if (scenario==Covered) {
      CHECK(!sim.network().manualBusy && daily(sim).savedPermille()==1000);
    } else {
      CHECK(sim.network().weeklyJob && sim.savedStats().weeks.empty());
      if (scenario==Stopped) {
        sim.pulse(Meter::Outlet,900);
        sim.advance(20000);
        sim.setClock(due+86400,true); // Delivery ends the following day.
        CHECK(sim.network().post("/api/stop")==202);
        sim.advance(1300000);
        CHECK(!sim.network().manualBusy && daily(sim).wateredMl()==2000 && !daily(sim,monday+1).wateredMl());
        StatsView interrupted;
        interrupted.period=StatsPeriod::Week;
        interrupted.latest();
        interrupted.refresh(monday+1,&sim.statsStorage());
        CHECK(interrupted.bars[7].totals.wateredMl()==2000 && interrupted.bars[7].totals[Stat::Saved].ml==70000);
      } else if (scenario==Timed) {
        sim.advance(72000000);
        CHECK(!sim.network().manualBusy && daily(sim).savedPermille()==500);
      }
    }
    for (unsigned boot=0;boot<2;++boot) {
      sim.resetMcu();
      sim.advance(4300000);
      const auto t=daily(sim);
      CHECK(t[Stat::Saved].ml==(scenario==Covered ? 140000 : 70000));
      CHECK(t[Stat::Scheduled].ml==(scenario==Timed ? 70000 : scenario==Stopped ? 2000 : 0));
      CHECK(t[Stat::Scheduled].estimated==(scenario==Timed));
      CHECK(t[Stat::Demand].ml==140000);
      if (scenario==Stopped) CHECK(daily(sim,monday+1).flags&Interrupted);
      if (scenario==Blackout) CHECK(t.flags&MissingCoverage);
      if (scenario==Covered) CHECK(t.flags&StatFlag::Covered);
    }
  }
}

void retryAndRecovery() {
  sil::Runtime sim;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.weekly.target=30;
  rec.rain.creditNm=1500000;
  rec.rain.policy.retentionPermille=1000;
  sim.configureMeters(rec);
  auto broken=std::make_unique<Failure>();
  auto* io=broken.get();
  sim.useStatsFiles(std::move(broken));
  sim.advance(4200000);
  sim.network().stockholm=false;
  sim.setClock(due,true);
  sim.advance(5000000);
  CHECK(io->attempts==1 && sim.alerts().active(Alert::Save));
  sim.useStatsFiles(nullptr);
  sim.advance(30000000);
  CHECK(daily(sim)[Stat::Saved].ml==140000 && !sim.alerts().active(Alert::Save));
  const auto original=sim.savedStats().weeks;
  sim.resetMcu();
  sim.advance(4300000);
  CHECK(sim.savedStats().weeks==original);
}

void undatedManual() {
  sil::Runtime sim;
  sim.advance(4200000);
  CHECK(sim.network().post("/api/water/1",true)==202);
  sim.advance(50000);
  sim.pulse(Meter::Outlet,450);
  sim.advance(1300000);
  CHECK(!sim.network().manualBusy && sim.network().delivered==1000);
  sim.setClock(due,true);
  sim.advance(1000000);
  const auto gap=daily(sim);
  CHECK(!gap.activeDays && !gap.wateredMl() && (gap.flags&MissingCoverage));
}

void rainAndManual() {
  sil::Runtime sim;
  MeterRecord rec;
  MeterSettings cfg;
  cfg.rainLitres=2;
  rec.word=cfg.encode();
  rec.usableMl=10000;
  rec.rain.policy.cap10=0;
  sim.configureMeters(rec);
  sil::WaterConfig tank;
  tank.capacity=15;
  tank.initial=tank.high=12;
  tank.low=2;
  tank.hysteresis=0.5;
  tank.pump=60;
  sim.startWater(tank);
  sim.setClock(due,true);
  sim.advance(5100000);
  CHECK(sim.savedStats().weeks.empty());
  CHECK(sim.network().post("/api/water/4",true)==202);
  sim.advance(22000000);
  const auto delivered=daily(sim)[Stat::Manual].ml;
  CHECK(delivered>=4000 && delivered<4050);
  sim.setInput(Input::PumpKey,false); // Leave Stats open as the tank fills.
  sim.advance(25000);
  sim.setInput(Input::PumpKey,true);
  sim.advance(25000);
  CHECK(!sim.network().testing && !sim.network().manualAllowed);
  sim.setRain(120);
  sim.advance(8000000);
  CHECK(sim.network().draining);
  sim.setRain(0);
  sim.advance(5000000);
  CHECK(!sim.network().draining && !sim.network().rainCreditMl);
  const auto t=daily(sim);
  CHECK(t.wateredMl()==delivered && !t[Stat::Saved].ml);
  CHECK(t[Stat::Collected].estimated && t[Stat::Collected].ml==t[Stat::PumpOut].ml);
  CHECK(!t[Stat::PumpOut].estimated && t[Stat::PumpOut].ml>5000);
}

void persistence() {
  sil::Runtime sim, other;
  StatsHistory h(sim.statsStorage());
  CHECK(h.record(monday,manual(100),{})==ok);
  auto snapshot=sim.savedStats();
  CHECK(h.record(monday,manual(200),{})==ok);
  sim.resetMcu();
  sim.cyclePower(100000);
  StatsTotals t;
  CHECK(h.totals(monday,monday,monday,t)==ok && t.wateredMl()==300);
  CHECK(other.savedStats().weeks.empty());
  other.savedStats()=snapshot;
  CHECK(StatsHistory(other.statsStorage()).totals(monday,monday,monday,t)==ok && t.wateredMl()==100);

  QTemporaryDir dir;
  CHECK(dir.isValid());
  {
    StatsFiles files(dir.path());
    StatsHistory disk(files);
    CHECK(disk.totals(monday,monday,monday,t)==ok && !t.activeDays);
    CHECK(!QDir(dir.path()).exists("stats"));
    CHECK(disk.record(monday,manual(100),{})==ok);
    CHECK(disk.record(monday,manual(200),{})==ok);
  }
  // Existing Watering 4 files are read in place, then replaced on activity.
  const auto week=(monday-4)/7;
  QDir folder(dir.filePath("stats"));
  CHECK(folder.rename(QString("v3-week-%1.bin").arg(week%StatsStorage::slotCount),
                      QString("v2-week-%1.bin").arg(week%StatsStorage::previousSlots)));
  StatsFiles restored(dir.path());
  CHECK(StatsHistory(restored).totals(monday,monday,monday,t)==ok && t.wateredMl()==300);
  CHECK(StatsHistory(restored).record(monday,manual(50),{})==ok);
  CHECK(StatsHistory(restored).totals(monday,monday,monday,t)==ok && t.wateredMl()==350);
  CHECK(restored.clearHistory());
  CHECK(StatsHistory(restored).totals(monday,monday,monday,t)==ok && !t.wateredMl());
}
}  // namespace

int main() {
  quantities();
  calendar();
  wateringChart();
  rainChart();
  dailyAndYear();
  oldDischarge();
  lawnChart();
  memoryIndependence();
  historyNavigation();
  referenceHistory();
  fullRing();
  errors();
  persistence();
  scheduled();
  rainAndManual();
  retryAndRecovery();
  undatedManual();
}
