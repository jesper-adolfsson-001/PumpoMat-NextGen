#include "Runtime.h"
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
    rec.weekly.enabled=weekly;
    rec.weekly.target=30; // 140 L per occurrence
    rec.rain.creditNm=credit;
    rec.rain.policy.decay10=0;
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
    CHECK(f.io->writes==2 && f.io->bytes==62);
  }
  Fixture active;
  active.clock(due);
  active.sim.pulse(Meter::Outlet,450);
  active.sim.advance(20000);
  CHECK(!active.io->attempts);
  active.cut();
  active.cut();
  CHECK(active.day()[Stat::Saved].ml==70000 && !active.day().wateredMl());
  CHECK(active.io->writes==1);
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
  CHECK(f.io->writes==1 && f.io->bytes==23);
  f.cut();
  for (int week:{0,1,26,52,103,104,150}) {
    f.clock(due+int64_t(week)*7*86400);
    StatsView v;
    v.compare=StatsView::Both;
    for (bool monthly:{false,true}) {
      v.monthly=monthly;
      v.latest();
      v.refresh(monday+7*week,f.io);
      CHECK(v.result==StatsResult::Ok);
    }
  }
  CHECK(f.io->attempts==1);
  std::puts("4500 pulses: 1 replacement, 23 bytes. Idle, boot, seasonal jumps and chart reads: 0 additional writes");
}

void repeatedClaim() {
  Fixture f(true,3000000);
  f.clock(due);
  CHECK(f.day()[Stat::Saved].ml==140000 && f.io->writes==1);
  f.cut();
  f.clock(due-120);
  f.clock(due);
  CHECK(f.io->attempts==1 && f.sim.network().rainCreditMl==280000);
  CHECK(f.sim.resetClockAndHistory(due-120));
  f.clock(due);
  f.cut();
  CHECK(f.day()[Stat::Saved].ml==280000 && f.sim.network().rainCreditMl==140000);
  CHECK(f.io->attempts==2 && f.io->bytes==54);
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
  CHECK(f.io->writes==2);
}
}

int main() {
  powerCuts();
  writeBudget();
  repeatedClaim();
  jumpDuringJob();
}
