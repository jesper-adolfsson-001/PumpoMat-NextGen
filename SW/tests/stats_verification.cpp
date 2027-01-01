#include "SetupKeys.h"
#include "Runtime.h"
#include "ForecastFixture.h"
#include "StatsFiles.h"
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

using namespace pumpomat;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); } } while (false)

namespace {
constexpr uint32_t monday=19723;
constexpr int64_t due=int64_t(monday)*86400+5*3600;

// Keep the real Windows file adapter. Fail either side of its atomic commit,
// then remove simulator power before the firmware can retry.
struct Probe final : StatsStorage {
  sil::Runtime& sim;
  StatsFiles files;
  unsigned attempts=0,writes=0,bytes=0,failAt=0;
  bool after=false;
  Probe(sil::Runtime& r,const QString& dir):sim(r),files(dir) {}
  bool readWeek(unsigned slot,uint8_t* data,unsigned& size) override {
    return files.readWeek(slot,data,size);
  }
  bool replaceWeek(unsigned slot,const uint8_t* data,unsigned size) override {
    CHECK(!sim.output(Output::Pump) && !sim.output(Output::Valve));
    const bool fault=++attempts==failAt;
    if (fault && !after) return false;
    CHECK(files.replaceWeek(slot,data,size));
    ++writes;
    bytes+=size;
    return !fault;
  }
};

struct Fixture {
  QTemporaryDir dir;
  sil::Runtime sim;
  Probe* io;
  explicit Fixture(bool weekly=true,unsigned credit=500000) {
    CHECK(dir.isValid());
    io=new Probe(sim,dir.path());
    sim.useStatsFiles(std::unique_ptr<StatsStorage>(io));
    MeterRecord rec;
    rec.rain.policy.minimum10=0;
    rec.weekly.enabled=weekly;
    rec.weekly.target=30; // 140 L per occurrence
    rec.rain.creditNm=credit;
    rec.rain.policy.retentionPermille=1000;
    sim.configureMeters(rec);
    sim.network().stockholm=false;
    sim.advance(4200000);
  }
  void clock(int64_t utc) {
    sim.setClock(utc,true);
    sim.advance(50000);
  }
  void cut() {
    sim.cyclePower(200000);
    sim.advance(4300000);
    CHECK(!sim.network().manualBusy && !sim.output(Output::Pump) && !sim.output(Output::Valve));
  }
  StatsTotals day(uint32_t date=monday) {
    StatsFiles reopened(dir.path());
    StatsTotals t;
    CHECK(StatsHistory(reopened).totals(date,date,date,t)==StatsResult::Ok);
    return t;
  }
  void partial() {
    CHECK(sim.network().weeklyJob && sim.output(Output::Pump));
    sim.pulse(Meter::Outlet,900);
    sim.advance(20000);
    CHECK(sim.network().post("/api/stop")==202);
    sim.advance(1300000);
    CHECK(!sim.network().manualBusy);
  }
};

void referenceRetry() {
  Fixture f;
  f.io->failAt=1;
  f.clock(due+120);
  CHECK(f.io->attempts==1 && !f.day().referenceDays && f.sim.alerts().active(Alert::Save));
  f.sim.advance(29000000);
  CHECK(f.io->attempts==1);
  f.sim.advance(2000000);
  CHECK(f.io->writes==1 && f.day().referenceDays==1 && !f.day().activeDays);
  CHECK(!f.sim.alerts().active(Alert::Save));
  f.cut();
  CHECK(f.io->attempts==2);
}

void powerCuts() {
  for (unsigned write:{1u,2u}) for (bool after:{false,true}) {
    Fixture f;
    f.io->failAt=write;
    f.io->after=after;
    f.clock(due);
    f.partial();
    CHECK(f.io->attempts==write && f.sim.alerts().active(Alert::Save));
    CHECK(f.io->writes==write-1+unsigned(after));
    CHECK(f.sim.savedMeters().last.deliveredMl==2000);
    f.cut();
    f.cut();
    const auto t=f.day();
    CHECK(t[Stat::Saved].ml==70000 && t[Stat::Scheduled].ml==2000);
    CHECK(f.io->writes==3 && f.io->bytes==135);
  }
  Fixture active;
  active.clock(due);
  active.sim.pulse(Meter::Outlet,450);
  active.sim.advance(20000);
  CHECK(!active.io->attempts);
  active.cut();
  active.cut();
  CHECK(active.day()[Stat::Saved].ml==70000 && !active.day().wateredMl());
  CHECK(active.io->writes==2 && active.day().referenceDays==1);
  std::puts("Power cuts: four commit boundaries and active-job loss passed");
}

void writeBudget() {
  Fixture f(false);
  f.clock(due);
  f.sim.advance(30000000);
  CHECK(!f.io->attempts);
  CHECK(f.sim.network().post("/api/water/10",true)==202);
  f.sim.advance(50000);
  for (int i=0;i<100;++i) {
    f.sim.pulse(Meter::Outlet,45);
    f.sim.advance(10000);
    CHECK(!f.io->attempts);
  }
  f.sim.advance(1400000);
  CHECK(f.day()[Stat::Manual].ml==10000);
  CHECK(f.io->writes==1 && f.io->bytes==24);
  f.cut();
  for (int week:{0,1,26,52,103,104,150}) {
    f.clock(due+int64_t(week)*7*86400);
    StatsView v;
    for (bool monthly:{false,true}) {
      v.period=monthly ? StatsPeriod::Month : StatsPeriod::Week;
      v.latest();
      v.refresh(monday+7*week,f.io);
      CHECK(v.result==StatsResult::Ok);
    }
  }
  CHECK(f.io->attempts==1);
  std::puts("4500 pulses: 1 replacement, 24 bytes. Idle, boot, seasonal jumps and chart reads: 0 additional writes");
}

void clearPreservesBalances() {
  sil::Runtime r;
  MeterRecord rec;
  rec.weekly.enabled=1;
  rec.weekly.target=30;
  rec.rain.policy.retentionPermille=1000;
  rec.rain.creditNm=500000;
  rec.debtUl=250000000;
  rec.last.day=monday-2;
  rec.last.outcome=Occurrence::Deferred;
  rec.stats.sequence=3;
  rec.last.nominal=140;
  rec.last.area10=1400;
  r.configureMeters(rec);
  r.network().stockholm=false;
  r.setClock(due-60,true);
  r.advance(4300000);
  CHECK(!r.savedStats().weeks.empty());
  auto tap=[&](Input key) {
    r.setInput(key,false); r.advance(25000);
    r.setInput(key,true); r.advance(25000);
  };
  paneltest::highlight(SetupRow::ClearStats,[&]{tap(Input::RearmKey);},[&]{tap(Input::PumpKey);});
  tap(Input::PumpKey);
  tap(Input::RearmKey);
  CHECK(r.savedStats().weeks.empty());
  r.cyclePower(200000);
  r.advance(4300000);
  StatsTotals fresh;
  CHECK(StatsHistory(r.savedStats()).totals(monday,monday,monday,fresh)==StatsResult::Ok);
  CHECK(!fresh.activeDays && fresh.referenceDays==1 && !fresh.et0Days && r.savedMeters().debtUl==250000000);
  CHECK(r.network().rainCreditMl==70000);
  r.setClock(due,true);
  r.advance(50000);
  CHECK(r.output(Output::Pump) && r.network().requested==320);
  CHECK(!r.savedMeters().debtUl && !r.savedMeters().rain.creditNm);
}

void newYearSplit() {
  Fixture f;
  constexpr uint32_t dec31=20088; // Tuesday, 2024
  auto rec=f.sim.savedMeters();
  rec.weekly.days=127;
  rec.weekly.minute=1439;
  rec.weekly.target=70;
  f.sim.configureMeters(rec);
  f.cut();
  const auto midnight=int64_t(dec31+1)*86400;
  f.clock(midnight-5);
  CHECK(f.sim.output(Output::Pump));
  f.sim.pulse(Meter::Outlet,1350);
  f.sim.advance(50000);
  f.clock(midnight);
  f.io->failAt=3; // Simulate losing the second date after the first was committed.
  f.partial();
  f.cut();
  f.cut();
  const auto first=f.day(dec31),second=f.day(dec31+1);
  CHECK(first[Stat::Demand].ml==140000 && first[Stat::Saved].ml==70000);
  CHECK(first[Stat::Scheduled].ml==3000 && second[Stat::Scheduled].ml==2000);
  CHECK(!second[Stat::Demand].ml && !second[Stat::Saved].ml && (second.flags&Interrupted));
  StatsFiles disk(f.dir.path());
  StatsHistory h(disk);
  StatsTotals t;
  CHECK(h.period(dec31+1,dec31+1,StatsPeriod::Year,t)==StatsResult::Ok && t.wateredMl()==2000);
  CHECK(h.period(dec31+1,dec31,StatsPeriod::Month,t)==StatsResult::Ok && t.wateredMl()==3000);
  CHECK(h.period(dec31+1,dec31,StatsPeriod::Week,t)==StatsResult::Ok && t.wateredMl()==5000);
}

void deferredRecovery() {
  Fixture f;
  auto rec=f.sim.savedMeters();
  rec.rain.policy.minimum10=20;
  f.sim.configureMeters(rec);
  f.cut();
  f.clock(due);
  CHECK(f.sim.savedMeters().last.outcome==Occurrence::Deferred);
  CHECK(f.sim.savedMeters().debtUl==70000000 && !f.sim.savedMeters().rain.creditNm);
  CHECK(f.day()[Stat::Saved].ml==70000 && !f.day()[Stat::Scheduled].ml);
  f.cut();
  f.clock(due);
  CHECK(f.sim.savedMeters().debtUl==70000000 && f.io->writes==2);
  f.clock(due+2*86400);
  CHECK(f.sim.savedMeters().debtUl==210000000 && !f.sim.output(Output::Pump));
  f.clock(due+4*86400);
  CHECK(!f.sim.savedMeters().debtUl && f.sim.network().requested==350);
  f.cut();
  f.clock(due+4*86400);
  CHECK(!f.sim.output(Output::Pump) && !f.sim.savedMeters().debtUl);
}

void forecastRecovery() {
  Fixture f;
  sil::forecastAt(f.sim,due,2000);
  f.clock(due);
  CHECK(f.sim.savedMeters().last.outcome==Occurrence::Deferred);
  CHECK(!f.sim.output(Output::Pump) && f.sim.savedMeters().debtUl==70000000);
  auto totals=f.day();
  CHECK(totals[Stat::Demand].ml==140000 && totals[Stat::Saved].ml==70000);
  CHECK(!totals.lawnUm() && !totals[Stat::Collected].ml && totals.debtUm==500);
  CHECK((totals.flags&Deferred) && !(totals.flags&Covered));
  f.cut();
  f.clock(due);
  CHECK(f.io->writes==2 && f.sim.savedMeters().debtUl==70000000);
  f.clock(due+2*86400); // No forecast after reboot. Recover the unpaid 70 L.
  CHECK(f.sim.network().requested==210 && !f.sim.savedMeters().debtUl);

  Fixture partial(true,0);
  sil::forecastAt(partial.sim,due,250);
  partial.clock(due);
  CHECK(partial.sim.network().requested==105);
  partial.partial();
  partial.cut();
  partial.clock(due);
  totals=partial.day();
  CHECK(totals[Stat::Scheduled].ml==2000 && totals.lawnUm()==14);
  CHECK(!totals[Stat::Saved].ml && !totals[Stat::Collected].ml);
  CHECK(partial.sim.savedMeters().debtUl==35000000 && !partial.sim.network().manualBusy);
}

void repeatedClaim() {
  Fixture f(true,3000000);
  f.clock(due);
  CHECK(f.day()[Stat::Saved].ml==140000 && f.io->writes==2);
  f.cut();
  f.clock(due-120);
  f.clock(due);
  CHECK(f.io->attempts==2 && f.sim.network().rainCreditMl==280000);
  CHECK(f.sim.resetClockAndHistory(due-120));
  f.clock(due);
  f.cut();
  CHECK(f.day()[Stat::Saved].ml==280000 && f.sim.network().rainCreditMl==140000);
  CHECK(f.io->attempts==3 && f.io->bytes==132);
}

void jumpDuringJob() {
  Fixture f;
  f.clock(due);
  f.clock(due+2*86400); // Wednesday's scheduled minute while Monday is pumping
  CHECK(f.sim.alerts().active(Alert::Skipped));
  f.partial();
  CHECK(f.day()[Stat::Saved].ml==70000);
  CHECK(f.day(monday+2)[Stat::Scheduled].ml==2000);
  CHECK(!f.day(monday+2)[Stat::Saved].ml);
  f.cut();
  CHECK(f.sim.savedMeters().last.outcome==Occurrence::Missed);
  CHECK(f.io->writes==3);
}
}

int main() {
  forecastRecovery();
  referenceRetry();
  powerCuts();
  writeBudget();
  clearPreservesBalances();
  newYearSplit();
  deferredRecovery();
  repeatedClaim();
  jumpDuringJob();
}
