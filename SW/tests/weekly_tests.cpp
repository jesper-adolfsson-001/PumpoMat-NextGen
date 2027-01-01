#include "SetupKeys.h"
#include "Runtime.h"
#include "ScheduledDose.h"
#include "ForecastFixture.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>

using namespace sil;
using pumpomat::Weekly;
using pumpomat::Schedule;
using pumpomat::Occurrence;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); } } while (false)

namespace {
constexpr int64_t monday=1736139600; // 2025-01-06 05:00 UTC
constexpr int64_t day=86400;
void clockAt(Runtime& r,int64_t utc) {
  r.network().stockholm=false;
  r.network().utc=utc;
  r.advance(10000);
}
void click(Runtime& r,Input key) {
  r.setInput(key,false);
  r.advance(25000);
  r.setInput(key,true);
  r.advance(25000);
}

void scheduledDecisions() {
  using namespace pumpomat;
  using Reason=ScheduledDose::Outcome;
  constexpr uint32_t mon=monday/day,wed=mon+2,fri=mon+4,mm=1000000;
  constexpr uint64_t litre=1000000;
  MeterSettings cfg;
  cfg.weekly.enabled=1;
  WateringBalance dry;
  unsigned total=0;
  for (auto date:{mon,wed,fri}) {
    const auto dose=planDose(cfg,date,dry);
    CHECK(dose.outcome==Reason::Deliver && dose.nominalLitres==700);
    CHECK(!dose.spentNm && !dose.after.credit.depthNm() && !dose.after.debtUl);
    total+=dose.requestLitres;
    dry=dose.after;
  }
  CHECK(total==2100);
  CHECK(planDose(cfg,mon+1,dry).outcome==Reason::NotScheduled);
  CHECK(planDose(cfg,0,dry).outcome==Reason::Invalid);

  // A. Repeated previews spend nothing. Only apply the accepted result.
  WateringBalance a;
  a.credit.add(mon,2*mm);
  const auto preview=planDose(cfg,mon,a);
  auto dose=planDose(cfg,mon,a);
  CHECK(a.credit.depthNm()==2*mm && !a.debtUl);
  CHECK(preview.requestLitres==dose.requestLitres && dose.requestLitres==420);
  CHECK(dose.savedUl==280*litre && dose.spentNm==2*mm && !dose.after.credit.depthNm());
  CHECK(planDose(cfg,wed,dose.after).requestLitres==700);

  // B. Deferred water is neither delivered nor saved until accounted for.
  WateringBalance b;
  b.credit.add(mon,4*mm);
  dose=planDose(cfg,mon,b);
  CHECK(dose.outcome==Reason::Deferred && !dose.requestLitres);
  CHECK(dose.savedUl==560*litre && dose.after.debtUl==140*litre);
  b=dose.after;
  b.credit.add(wed,2*mm);
  dose=planDose(cfg,wed,b);
  CHECK(dose.requestLitres==560 && !dose.after.debtUl && dose.debtInUl==140*litre);
  CHECK(dose.savedUl==280*litre && !dose.after.credit.depthNm());
  b.credit.add(wed,4*mm);
  dose=planDose(cfg,wed,b);
  CHECK(dose.outcome==Reason::Covered && !dose.requestLitres && !dose.after.debtUl);
  CHECK(dose.savedUl==840*litre && !dose.after.credit.depthNm());
  cfg.weekly.rain=0;
  dose=planDose(cfg,wed,b);
  CHECK(dose.requestLitres==840 && !dose.savedUl && dose.after.credit.depthNm()==6*mm);
  cfg.weekly.rain=1;

  // C. Only unused credit ages between occurrences.
  WateringBalance c;
  c.credit.add(mon,12*mm);
  dose=planDose(cfg,mon,c);
  CHECK(dose.outcome==Reason::Covered && dose.after.credit.depthNm()==7*mm);
  dose=planDose(cfg,wed,dose.after);
  CHECK(dose.outcome==Reason::Covered && dose.after.credit.depthNm()==57500);
  dose=planDose(cfg,fri,dose.after);
  CHECK(dose.spentNm==41544 && dose.requestLitres==694);
  CHECK(!dose.after.debtUl && !dose.after.credit.depthNm());

  cfg.weekly.depth=0;
  cfg.weekly.days=1;
  for (unsigned litres:{279u,280u,281u}) {
    cfg.weekly.target=litres;
    dose=planDose(cfg,mon,dry);
    CHECK(dose.requestLitres==(litres<280 ? 0 : litres));
    CHECK(dose.after.debtUl==(litres<280 ? litres*litre : 0));
    CHECK(planDose(cfg,mon,dry,0).requestLitres==litres);
    CHECK(planDose(cfg,mon,dry,40).outcome==Reason::Deferred);
  }
  cfg.weekly.target=560;
  CHECK(planDose(cfg,mon,dry,40).requestLitres==560);
  CHECK(planDose(cfg,mon,dry,19).outcome==Reason::Invalid);
  CHECK(planDose(cfg,mon,dry,42).outcome==Reason::Invalid);
  WateringBalance excess;
  excess.debtUl=140*litre;
  cfg.weekly.target=1000;
  dose=planDose(cfg,mon,excess);
  CHECK(dose.outcome==Reason::Limited && dose.requestLitres==1000 && dose.after.debtUl==140*litre);
  CHECK(planDose(cfg,mon+7,dose.after).after.debtUl==140*litre);
  cfg.outlet=false;
  cfg.timing.drain=2000;
  cfg.usableMl=240000;
  CHECK(planDose(cfg,mon,excess).outcome==Reason::Invalid); // Nominal exceeds 30 minutes.
  cfg.weekly.target=850;
  dose=planDose(cfg,mon,excess);
  CHECK(dose.outcome==Reason::Limited && dose.requestLitres==900 && dose.after.debtUl==90*litre);
}

void forecastDecisions() {
  using namespace pumpomat;
  using Reason=ScheduledDose::Outcome;
  constexpr uint64_t litre=1000000,mm=140*litre;
  constexpr unsigned mon=monday/day;
  MeterSettings cfg;
  cfg.weekly.enabled=1;
  cfg.runLimit=1500;
  struct Case { unsigned debt,credit,forecast,request,carry,held; };
  const Case examples[]={
    {0,2,3,0,3,3}, {3,3,0,5,0,0}, {3,0,0,8,0,0},
    {0,1,1,3,1,1}, {0,1,3,0,4,3}, {3,0,9,3,5,5}, {1,0,9,2,4,4},
    {4,1,9,3,5,5}, {0,0,3,2,3,3}, {0,4,9,0,1,0}
  };
  for (const auto& c:examples) {
    WateringBalance b;
    b.debtUl=c.debt*mm;
    b.credit.add(mon,c.credit*1000000);
    const auto dose=planDose(cfg,mon,b,20,c.forecast*1000);
    CHECK(dose.requestLitres==c.request*140 && dose.after.debtUl==c.carry*mm);
    CHECK(dose.forecastUl==c.held*mm && dose.savedUl==c.credit*mm);
    CHECK(dose.outcome==(c.request ? Reason::Deliver : Reason::Deferred));
    CHECK(b.debtUl==c.debt*mm && b.credit.depthNm()==c.credit*1000000);
    CHECK(!dose.after.credit.depthNm());
  }
  auto held=planDose(cfg,mon,{},0,UINT64_MAX);
  CHECK(held.outcome==Reason::Deferred && held.after.debtUl==5*mm);
  for (unsigned i=1;i<=6;++i) {
    held=planDose(cfg,mon+7*i,held.after,0,9000);
    CHECK(held.requestLitres==700 && held.after.debtUl==5*mm);
  }
  WateringBalance b;
  b.credit.add(mon,1000000);
  cfg.weekly.rain=0;
  const auto ignore=planDose(cfg,mon,b,20,8000);
  CHECK(ignore.requestLitres==700 && !ignore.forecastUl && !ignore.after.debtUl);
  CHECK(ignore.after.credit.depthNm()==1000000 && !ignore.savedUl);
  cfg.weekly.rain=1;
  const auto fraction=planDose(cfg,mon,{},20,1234);
  CHECK(fraction.requestLitres==527 && fraction.after.debtUl==172760000);
  b={};
  b.debtUl=5*mm;
  cfg.runLimit=1000;
  auto dose=planDose(cfg,mon,b,20,1000);
  CHECK(dose.outcome==Reason::Limited && dose.requestLitres==1000);
  CHECK(dose.after.debtUl==400*litre && dose.forecastUl==mm);
  cfg.outlet=false;
  cfg.timing.drain=2000;
  cfg.usableMl=240000;
  dose=planDose(cfg,mon,b,20,1000);
  CHECK(dose.requestLitres==900 && dose.after.debtUl==500*litre);
}

void forecastDispatch() {
  Runtime sim;
  MeterRecord rec;
  rec.weekly.enabled=1;
  sim.configureMeters(rec);
  sim.advance(4200000);
  clockAt(sim,monday-60);
  const auto& next=sim.network().forecast;
  CHECK(next.requestLitres==700);
  forecastAt(sim,monday,5000,29);
  sim.advance(10000);
  CHECK(next.requestLitres==700 && !next.forecastUl);
  forecastAt(sim,monday,5000,80,300,47); // Final hour absent.
  sim.advance(10000);
  CHECK(next.requestLitres==700);
  forecastAt(sim,monday,5000,80,6*3600+60);
  sim.advance(10000);
  CHECK(!next.requestLitres && next.carryUl==700000000);
  clockAt(sim,monday-59); // Expires mid-minute.
  CHECK(next.requestLitres==700 && !next.carryUl);
  forecastAt(sim,monday,2000,30);
  sim.advance(10000);
  CHECK(next.requestLitres==420 && next.forecastUl==280000000);
  CHECK(next.carryUl==280000000 && !next.savedUl && !sim.savedMeters().debtUl);
  clockAt(sim,monday);
  CHECK(sim.network().weeklyJob && sim.network().requested==420);
  CHECK(sim.savedMeters().debtUl==280000000 && !sim.savedMeters().last.deducted);
  forecastAt(sim,monday,9000);
  sim.advance(10000);
  CHECK(sim.network().requested==420 && sim.savedMeters().debtUl==280000000);
  CHECK(sim.network().post("/api/stop")==202);
  sim.advance(1300000);
  CHECK(!sim.network().manualBusy && sim.savedMeters().debtUl==280000000);

  // A wet preview is not a commitment. If the forecast expires before
  // dispatch, deliver the local dose and do not manufacture weather debt.
  Runtime stale;
  stale.configureMeters(rec);
  stale.advance(4200000);
  forecastAt(stale,monday,5000,80,6*3600+1);
  clockAt(stale,monday-60);
  CHECK(stale.network().forecast.carryUl==700000000);
  clockAt(stale,monday);
  CHECK(stale.network().requested==700 && !stale.savedMeters().debtUl);

  pumpomat::Network clock;
  clock.utc=1743296340; // Stockholm skips 02:30 in March.
  CHECK(clock.localTime(clock.utc+60)-clock.localTime(clock.utc)==3660);
  CHECK(!clock.startUtc(unsigned(clock.utc/day),150));
  clock.utc=1761438599; // First 02:30 in October.
  CHECK(clock.startUtc(unsigned(clock.utc/day),150)==1761438600);
  clock.utc+=3600;
  CHECK(clock.startUtc(unsigned(clock.utc/day),150)==1761442200);
}

void arithmetic() {
  Weekly w;
  unsigned limit=1000;
  CHECK(!w.enabled && w.peak(1400)==700 && w.dose(1,1400)==0 && w.count()==3);
  w.enabled=1;
  CHECK(!w.invalid(1400,limit));
  w.days=5;
  CHECK(w.peak(1400)==1050 && w.invalid(1400,limit));
  limit=1050;
  CHECK(!w.invalid(1400,limit) && w.invalid(1401,limit));
  w.days=0;
  CHECK(w.invalid(1400,limit));
  w.depth=0;
  w.target=100;
  w.days=21;
  CHECK(w.dose(0,1400)==34 && w.dose(2,1400)==33 && w.dose(4,500)==33);
  for (unsigned mask=1;mask<128;++mask) {
    w.days=mask;
    unsigned sum=0;
    for (unsigned i=0;i<7;++i) sum+=w.dose(i,1400);
    CHECK(sum==100);
  }
  w.target=1;
  CHECK(w.invalid(1400,limit));
}

void timedSettings() {
  pumpomat::MeterSettings cfg;
  cfg.weekly.enabled=1;
  cfg.outlet=false;
  CHECK(cfg.weeklyError());
  cfg.usableMl=240000;
  cfg.weekly.depth=0;
  cfg.weekly.target=2700;
  cfg.timing={1000,2000};
  CHECK(!cfg.weeklyError());
  ++cfg.weekly.target; // Monday gets 901 L before any rain deduction.
  CHECK(cfg.weeklyError());
  cfg.timing.fill=0;
  cfg.timing.drain=1000;
  CHECK(cfg.weeklyError());
  cfg.outlet=true;
  CHECK(!cfg.weeklyError());
}

void timedApproval() {
  Runtime r;
  MeterRecord rec;
  rec.usableMl=240000;
  rec.timing={1000,1000};
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.weekly.depth=0;
  rec.weekly.target=30;
  unsigned writes=0;
  r.configureMeters(rec,[&](const MeterRecord& saved){
    if (++writes==1) return false;
    rec=saved;
    return true;
  });
  r.advance(4200000);
  auto next=[&](unsigned n){while(n--) click(r,Input::RearmKey);};
  paneltest::highlight(pumpomat::SetupRow::Outlet,[&]{next(1);},[&]{click(r,Input::PumpKey);});
  click(r,Input::PumpKey);
  next(paneltest::moves(pumpomat::SetupRow::Outlet,pumpomat::SetupRow::Save));
  click(r,Input::PumpKey);
  click(r,Input::PumpKey);
  CHECK(!writes && r.network().outletEnabled);
  click(r,Input::ValveKey);
  click(r,Input::PumpKey);
  next(1);
  CHECK(writes==1 && r.network().outletEnabled && !rec.timedWeeklyApproved);
  next(1);
  CHECK(writes==2 && !r.network().outletEnabled && rec.timedWeeklyApproved);
  r.resetMcu();
  r.advance(4200000);
  clockAt(r,monday);
  CHECK(r.network().weeklyJob && r.network().jobTimed && r.output(Output::Pump));
  r.advance(11500000);
  CHECK(!r.network().manualBusy && !r.output(Output::Pump));
  CHECK(rec.last.outcome==Occurrence::Estimated && rec.last.deliveredMl==10000);
  r.resetMcu();
  r.advance(4200000);
  clockAt(r,monday);
  CHECK(r.network().weeklyEnabled && !r.network().manualBusy);
}

void weeklyProtection() {
  enum Scenario { NoApproval, NoVolume, BadTiming, TimedTimeout, MeterSilent };
  for (auto scenario : {NoApproval,NoVolume,BadTiming,TimedTimeout,MeterSilent}) {
    Runtime r;
    MeterRecord rec;
    pumpomat::MeterSettings cfg;
    cfg.outlet=scenario==MeterSilent;
    rec.word=cfg.encode();
    rec.rain.policy.minimum10=0;
    rec.weekly.enabled=1;
    rec.timedWeeklyApproved=scenario!=NoApproval;
    rec.usableMl=scenario==NoVolume ? 0 : scenario==TimedTimeout ? 1000 : 240000;
    rec.timing={1000,scenario==BadTiming ? 0u : 1000u};
    r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved;return true;});
    r.advance(4200000);
    clockAt(r,monday);
    if (scenario!=TimedTimeout && scenario!=MeterSilent) {
      CHECK(!r.network().weeklyEnabled && !r.output(Output::Pump));
      continue;
    }
    CHECK(r.output(Output::Pump) && r.network().jobTimed==!cfg.outlet);
    r.advance(7000000);
    CHECK(!r.output(Output::Pump) && rec.last.outcome==Occurrence::Interrupted);
    CHECK(r.network().drainTimeout==!cfg.outlet && r.network().outletTrip==cfg.outlet);
    clockAt(r,monday+2*day);
    CHECK(!r.output(Output::Pump) && rec.last.outcome==Occurrence::Missed);
  }
}

void editor() {
  pumpomat::Navigation nav;
  nav.page=pumpomat::Page::Weekly;
  auto& w=nav.draft.weekly;
  nav.weekRow=pumpomat::WeekRow::Units;
  nav.editWeek(4,1);
  CHECK(!w.depth && w.target==2100);
  nav.draft.runLimit=1100;
  nav.weekRow=pumpomat::WeekRow::Time;
  nav.editWeek(4,1);
  nav.editWeek(1,1);
  nav.editWeek(2,1);
  CHECK(w.minute==299);
  nav.weekRow=pumpomat::WeekRow::Save;
  w.days=5;
  CHECK(nav.editWeek(4,1));
  w.days=1;
  CHECK(!nav.editWeek(4,1));
  w.days=0;
  CHECK(!nav.editWeek(4,1));
}

void configuration() {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.weekly.days=1; // Invalid on disk, even with enough credit to reduce it.
  rec.rain.creditNm=10000000;
  r.configureMeters(rec);
  r.advance(4200000);
  clockAt(r,monday);
  CHECK(!r.network().weeklyEnabled && !r.network().manualBusy);
  rec.weekly.depth=0;
  rec.weekly.target=600;
  rec.runLimit=600;
  rec.weekly.rain=0;
  r.configureMeters(rec);
  r.resetMcu();
  r.advance(4200000);
  clockAt(r,monday);
  CHECK(r.network().weeklyEnabled && r.network().requested==600);
  CHECK(r.network().post("/api/stop")==202);
  r.advance(1100000);
  CHECK(!r.output(Output::Pump) && !r.network().manualBusy);
}

void lowerLimit() {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.runLimit=700;
  unsigned writes=0;
  r.configureMeters(rec,[&](const MeterRecord&){ ++writes; return true; });
  r.advance(4200000);
  const auto next=Input::RearmKey,edit=Input::PumpKey;
  click(r,next);
  paneltest::highlight(pumpomat::SetupRow::Limit,[&]{click(r,next);},[&]{click(r,Input::PumpKey);},false);
  click(r,edit);
  click(r,Input::ValveKey); // 699 L would invalidate the enabled 700 L plan.
  click(r,next);
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Limit,pumpomat::SetupRow::Save);++i) click(r,next);
  click(r,edit);
  CHECK(!writes && r.network().runLimit==700 && r.network().weeklyEnabled);
}

void restartAndEdit() {
  for (unsigned legacy:{0u,200u}) {
    MeterRecord rec;
    rec.rain.policy.retentionPermille=legacy; // Same slot as the retired percentage.
    rec.rain.policy.waterArea10=1000;
    rec.rain.creditNm=5000000;
    rec.weekly.enabled=1;
    rec.weekly.target=30;
    rec.last.day=monday/day;
    rec.last.outcome=Occurrence::Done;
    rec.stats.sequence=2;
    rec.tank.usableMl=240000;
    rec.restartWatering();
    CHECK(!rec.rain.creditNm && !rec.stats.sequence && !rec.debtUl);
    CHECK(rec.rain.policy.retentionPermille==850 && rec.rain.policy.waterArea10==1000);
    CHECK(rec.tank.usableMl==240000 && rec.weekly.enabled);
    Runtime r;
    bool allow=true;
    r.configureMeters(rec,[&](const MeterRecord& data){ if (!allow) return false; rec=data; return true; });
    r.advance(4200000);
    clockAt(r,monday);
    CHECK(!r.network().manualBusy && !rec.debtUl);
    clockAt(r,monday+2*day);
    CHECK(rec.last.outcome==Occurrence::Deferred && rec.debtUl==100000000);
    r.resetMcu();
    r.advance(4200000);
    clockAt(r,monday+2*day+120);
    const auto next=Input::RearmKey,edit=Input::PumpKey,back=Input::ValveKey;
    paneltest::highlight(pumpomat::SetupRow::Weekly,[&]{click(r,next);},[&]{click(r,edit);});
    click(r,edit);
    click(r,edit); // Disable in the draft, then cancel both editors.
    click(r,back);
    click(r,back);
    click(r,next); click(r,back); // Discard and return home.
    CHECK(rec.weekly.enabled && rec.debtUl==100000000);
    click(r,next);
    paneltest::highlight(pumpomat::SetupRow::Inlet,[&]{click(r,next);},[&]{click(r,Input::PumpKey);},false);
    click(r,edit);
    for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Inlet,pumpomat::SetupRow::Save);++i) click(r,next);
    click(r,edit);
    CHECK(!r.network().inletEnabled && rec.debtUl==100000000);
    paneltest::highlight(pumpomat::SetupRow::Weekly,[&]{click(r,next);},[&]{click(r,edit);});
    click(r,edit);
    const unsigned row=legacy ? pumpomat::WeekRow::Rain : pumpomat::WeekRow::Enable;
    for (unsigned i=0;i<row;++i) click(r,next);
    click(r,edit);
    for (unsigned i=row;i<=pumpomat::WeekRow::Mode;++i) click(r,next);
    allow=false;
    click(r,edit);
    CHECK(rec.weekly.enabled && rec.weekly.rain && rec.debtUl==100000000);
    allow=true;
    click(r,edit);
    CHECK(!rec.debtUl && (legacy ? !rec.weekly.rain : !rec.weekly.enabled));
  }
}

void scheduleDepth() {
  Schedule s;
  s.today=20094;
  s.minute=240;
  pumpomat::MeterSettings cfg;
  cfg.weekly.enabled=1;
  char line[48];
  pumpomat::WateringBalance forecast;
  forecast.credit.add(s.today,cfg.rain.depthNm(6000000));
  cfg.rain.minimum10=0;
  const auto nextDose=s.preview(cfg,forecast);
  s.describe(line,sizeof(line),cfg,&nextDose);
  CHECK(std::strstr(line,"Nxt Mon 05:00 694 L / 4.96 mm"));
  s.last.day=s.today;
  s.last.minute=300;
  s.last.outcome=Occurrence::Done;
  s.last.deliveredMl=694004;
  s.last.area10=1400;
  cfg.rain.waterArea10=700;
  s.describe(line,sizeof(line),cfg,nullptr);
  CHECK(std::strstr(line,"Lst Mon 05:00 694 L / 4.96 mm"));
}

void calendar() {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.weekly.target=30; // 420 L weekly, 140 per day
  rec.rain.policy.retentionPermille=1000;
  rec.rain.creditNm=1500000;
  r.configureMeters(rec,[&](const MeterRecord& data){rec=data;return true;});
  r.advance(4200000);
  CHECK(!r.output(Output::Pump));
  clockAt(r,monday-1);
  CHECK(!rec.last.day);
  clockAt(r,monday);
  CHECK(!r.alerts().active(pumpomat::Alert::Skipped));
  CHECK(rec.last.outcome==Occurrence::Rain && rec.last.deducted==140);
  CHECK(r.network().rainCreditMl==70000 && !r.output(Output::Pump));
  clockAt(r,monday+day);
  CHECK(!r.network().manualBusy);
  clockAt(r,monday+2*day);
  CHECK(rec.last.outcome==Occurrence::Claimed && rec.last.nominal==140);
  CHECK(r.network().requested==70 && r.output(Output::Pump) && !r.network().rainCreditMl);
  r.resetMcu();
  r.advance(4200000);
  clockAt(r,monday+2*day+20);
  CHECK(!r.network().manualBusy);
  clockAt(r,monday+4*day+60); // Missed Friday never runs late
  CHECK(!r.network().manualBusy);
  clockAt(r,monday+7*day);
  CHECK(r.network().requested==140 && r.output(Output::Pump));
  click(r,Input::RearmKey);
  r.advance(1100000);
  CHECK(!r.network().manualBusy && rec.last.outcome==Occurrence::Interrupted);
  clockAt(r,monday+7*day-30);
  clockAt(r,monday+7*day);
  CHECK(!r.output(Output::Pump));
}

void clockAlerts() {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  r.configureMeters(rec);
  r.advance(125000000);
  CHECK(r.alerts().active(pumpomat::Alert::Clock));
  CHECK(!r.alerts().at(0).local);
  clockAt(r,monday-120);
  CHECK(!r.alerts().active(pumpomat::Alert::Clock));
  clockAt(r,monday+65);
  CHECK(r.alerts().active(pumpomat::Alert::Skipped) && !r.output(Output::Pump));
  CHECK(r.alerts().at(0).local==monday+65);
  r.advance(121000000);
  CHECK(r.alerts().active(pumpomat::Alert::Clock) && !r.alerts().active(pumpomat::Alert::Skipped));
  clockAt(r,monday+200);
  CHECK(!r.alerts().active(pumpomat::Alert::Clock));
}

void blocked() {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.rain.creditNm=1000000;
  rec.rain.policy.retentionPermille=1000;
  r.configureMeters(rec,[](const MeterRecord&){return false;});
  r.advance(4200000);
  forecastAt(r,monday,2000);
  clockAt(r,monday);
  CHECK(!r.savedMeters().debtUl && !r.savedMeters().last.day);
  CHECK(!r.network().manualBusy && !r.output(Output::Pump) && r.network().rainCreditMl==140000);
  r.configureMeters(rec,[&](const MeterRecord& data){rec=data;return true;});
  r.resetMcu();
  r.advance(4200000);
  CHECK(r.network().post("/api/water/10",true)==202);
  r.advance(10000);
  clockAt(r,monday);
  CHECK(r.network().requested==10 && r.network().rainCreditMl==140000);
  r.pulse(Meter::Outlet,4500);
  r.advance(1200000);
  CHECK(r.alerts().active(pumpomat::Alert::Skipped));
  CHECK(rec.last.outcome==Occurrence::Missed && !r.network().manualBusy);
  click(r,Input::RearmKey); // Leave the manual result before advancing the calendar.
  clockAt(r,monday+2*day);
  CHECK(r.network().requested==560); // No catch-up
}

void largeDose(unsigned litres,bool timed=false) {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.weekly.rain=0;
  rec.usableMl=240000;
  if (timed) {
    pumpomat::MeterSettings cfg;
    cfg.inlet=cfg.outlet=false;
    rec.word=cfg.encode();
    rec.timing={2000,1200};
    rec.timedWeeklyApproved=1;
  }
  if (litres==pumpomat::maxRunLitres) {
    rec.weekly.depth=0;
    rec.runLimit=litres;
    rec.weekly.target=litres*3;
  }
  rec.rain.creditNm=1000000;
  rec.rain.policy.retentionPermille=1000;
  r.configureMeters(rec,[&](const MeterRecord& data){rec=data;return true;});
  WaterConfig tank;
  tank.initial=31;
  r.startWater(tank);
  r.advance(4200000);
  clockAt(r,monday);
  CHECK(r.network().requested==litres && r.network().manualBusy);
  CHECK(r.network().weeklyEnabled && r.network().weeklyJob);
  int starts=0;
  bool open=false;
  for (int i=0;i<14400 && r.network().manualBusy;++i) {
    if (!open && r.output(Output::Valve)) ++starts;
    open=r.output(Output::Valve);
    CHECK(!open || !r.output(Output::Pump));
    clockAt(r,monday+i);
    r.advance(990000);
    r.clearEvents();
  }
  CHECK(starts==int((litres+239)/240) && !r.network().manualBusy);
  CHECK(rec.last.outcome==(timed ? Occurrence::Estimated : Occurrence::Done));
  // Each timed start includes half a second of simulated pump spin-up.
  CHECK(std::abs(r.water()->state().pumped-litres)<(timed ? (starts+1)*0.5 : 0.02));
  CHECK(rec.last.deliveredMl>=litres*1000 && r.network().rainCreditMl==140000);
  std::printf("%u L requested, %.3f L pumped, %d refills\n",litres,r.water()->state().pumped,starts);
}

void scheduledTimeout(bool volume) {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.usableMl=1000;
  r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved;return true;});
  r.advance(4100000);
  clockAt(r,monday);
  CHECK(r.output(Output::Pump));
  r.pulse(Meter::Outlet,volume ? 675 : 450);
  r.advance(3000000);
  CHECK(r.network().drainTimeout==!volume && r.network().drainVolumeTrip==volume);
  CHECK(!r.network().manualBusy && !r.output(Output::Pump));
  CHECK(rec.last.outcome==Occurrence::Interrupted && rec.last.deliveredMl==(volume ? 1500u : 1000u));
  clockAt(r,monday+2*day);
  CHECK(!r.output(Output::Pump) && rec.last.outcome==Occurrence::Missed);
}

void futureHistory() {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.last.day=20815; // Monday 28 December 2026
  rec.last.outcome=Occurrence::Done;
  rec.rain.creditNm=1000000;
  rec.rain.policy.retentionPermille=1000;
  Schedule s;
  s.today=20809; // Tuesday 22 December
  s.minute=300;
  s.last=rec.last;
  CHECK(s.next(rec.weekly)==20817);
  s.last.day+=35;
  CHECK(s.next(rec.weekly)==20817+35);
  bool writable=false;
  r.configureMeters(rec,[&](const MeterRecord& data){
    if (!writable) return false;
    rec=data;
    return true;
  });
  r.advance(4200000);
  clockAt(r,20809*day+5*3600);
  CHECK(r.nextWateringUtc()==20817*day+5*3600);
  clockAt(r,20815*day+5*3600);
  CHECK(!r.network().manualBusy && r.network().rainCreditMl==140000);
  const auto elapsed=r.now();
  CHECK(!r.resetClockAndHistory(monday-120));
  CHECK(r.network().utc==20815*day+5*3600 && r.nextWateringUtc()==20817*day+5*3600);
  writable=true;
  CHECK(r.resetClockAndHistory(monday-120));
  CHECK(r.now()==elapsed && r.nextWateringUtc()==monday);
  CHECK(!rec.last.day && rec.weekly.enabled && rec.rain.utc==monday-120);
  CHECK(r.network().rainCreditMl==140000 && rec.rain.creditNm==1000000);
}

void dst() {
  Runtime r;
  MeterRecord rec;
  rec.rain.policy.minimum10=0;
  rec.weekly.enabled=1;
  rec.weekly.days=64;
  rec.weekly.target=50; // 5 mm on one day fits the 1,000 L limit.
  rec.weekly.minute=150;
  r.configureMeters(rec);
  r.advance(4200000);
  r.network().utc=1743296340; // 2025-03-30 00:59 UTC
  r.advance(10000);
  r.network().utc+=60;
  r.advance(10000);
  CHECK(!r.network().manualBusy); // 02:30 skipped
  r.network().utc=1761438600; // 2025-10-26 00:30 UTC
  r.advance(10000);
  CHECK(r.network().manualBusy);
  CHECK(r.network().post("/api/stop")==202);
  r.advance(1100000);
  r.network().utc+=3600;
  r.advance(10000);
  CHECK(!r.network().manualBusy);
}
}
int main() {
  scheduledDecisions();
  forecastDecisions();
  forecastDispatch();
  arithmetic();
  timedSettings();
  timedApproval();
  weeklyProtection();
  editor();
  configuration();
  lowerLimit();
  restartAndEdit();
  scheduleDepth();
  calendar();
  clockAlerts();
  blocked();
  largeDose(700);
  largeDose(700,true);
  largeDose(pumpomat::maxRunLitres);
  scheduledTimeout(false);
  scheduledTimeout(true);
  futureHistory();
  dst();
}
