#include "SetupKeys.h"
#include "Runtime.h"
#include "PumpoMat.h"
#include "Dashboard.h"
#include "DatedRainCredit.h"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using namespace sil;

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

bool recorded(const Runtime& r, Time t, const char* source, const char* value) {
  for (const auto& e : r.events())
    if (e.us == t && e.source == source && e.value == value) return true;
  return false;
}

void scheduleRun(Runtime& r) {
  r.at(120, [](Runtime& s) { s.pulse(Meter::Inlet, 29999); });
  // Use the remote entry point to keep the physical rearm and relay timings fixed.
  r.at(4030000,[](Runtime& s){ CHECK(s.network().post("/api/test/enter")==202); });
  r.at(4100000, [](Runtime& s) { s.setInput(Input::RearmKey, false); });
  r.at(4150000, [](Runtime& s) { s.setInput(Input::RearmKey, true); });
  r.at(4200000, [](Runtime& s) {
    s.setInput(Input::PumpKey, false);
    s.pulse(Meter::Inlet, 3);
    s.pulse(Meter::Outlet, 5);
  });
  r.at(4300500, [](Runtime& s) { s.setInput(Input::LowOk, false); });
}

void deterministicExecution() {
  Runtime a, b;
  scheduleRun(a);
  scheduleRun(b);
  a.advance(5100000);
  while (b.now() < a.now()) b.advance(a.now() - b.now() > 2317 ? 2317 : a.now() - b.now());
  CHECK(a.events().size() == b.events().size());
  for (size_t i = 0; i < a.events().size(); ++i) {
    const auto& x = a.events()[i];
    const auto& y = b.events()[i];
    CHECK(x.us == y.us && x.source == y.source && x.value == y.value);
  }
  CHECK(recorded(a, 4026000, "serial", "TFT framebuffer ready\r\n"));
  CHECK(recorded(a, 4120000, "pump-rearm", "1"));
  CHECK(recorded(a, 4122000, "pump-rearm", "0"));
  CHECK(recorded(a, 4122000, "valve-rearm", "1"));
  CHECK(recorded(a, 4124000, "valve-rearm", "0"));
  CHECK(recorded(a, 4220000, "pump", "1"));
  CHECK(recorded(a, 4301000, "pump", "0"));
  CHECK(recorded(a, 4226000, "display", "FLOW IN  30002"));
  CHECK(recorded(a, 4226000, "display", "FLOW OUT 5"));
  CHECK(!a.output(Output::Led) && a.count(Meter::Inlet) == 2);
}

void duringDelay() {
  Runtime r;
  scheduleRun(r);
  // Changing the high float inside the pump pulse must prevent valve re-arm.
  r.at(4120123, [](Runtime& s) {
    CHECK(s.output(Output::PumpRearm));
    s.setInput(Input::HighOk, false);
  });
  r.advance(4120123);
  CHECK(r.now() == 4120123 && r.output(Output::PumpRearm));
  r.advance(1876);
  CHECK(r.output(Output::PumpRearm));
  r.advance(1);
  CHECK(!r.output(Output::PumpRearm) && !r.output(Output::ValveRearm));
  r.stepLoop();
  CHECK(r.now() == 4123000);
  r.reset();
  CHECK(r.now() == 0 && r.loops() == 0 && r.events().empty());
  CHECK(r.input(Input::HighOk) && r.count(Meter::Inlet) == 0);
  r.stepLoop();
  CHECK(r.now() == 4027000 && r.loops() == 1);
  r.advance(300000);
  CHECK(r.input(Input::PumpKey) && !r.output(Output::Pump));
}

void pacingAndPwm() {
  Runtime r;
  r.tick(100);
  CHECK(r.now() == 0 && r.events().empty());
  r.play(0.5);
  r.tick(1);
  r.tick(1);
  CHECK(r.now() == 1);
  r.pause();
  r.tick(9000);
  CHECK(r.now() == 1);
  for (int rate : {1, 2, 10, 100}) {
    Time start = r.now();
    r.play(rate);
    r.tick(10);
    CHECK(r.now() == start + 10 * rate);
  }
  auto pwm = r.backlight();
  CHECK(pwm.frequency == 5000 && pwm.highTicks == 2048);
  CHECK(pwm.highAt(0) && pwm.highAt(99) && !pwm.highAt(100));
  CHECK(!pwm.highAt(199) && pwm.highAt(200));
}

void wrapAndOrdering() {
  Runtime r(nullptr, (1ULL << 32) * 1000 - 2000000);
  r.at(50, [](Runtime& s) { s.setInput(Input::FieldOk, false); });
  r.at(50, [](Runtime& s) {
    CHECK(!s.input(Input::FieldOk));
    s.setInput(Input::FieldOk, true);
  });
  r.advance(1999999);
  CHECK(r.millis() == UINT32_MAX && r.micros() == UINT32_MAX);
  r.advance(1);
  CHECK(r.millis() == 0 && r.micros() == 0);
  r.stepLoop();
  CHECK(r.now() == 4027000 && r.input(Input::FieldOk));
  bool rejected = false;
  try { r.at(0, [](Runtime&) {}); }
  catch (const std::invalid_argument&) { rejected = true; }
  CHECK(rejected);
}

void frontPanelAndProtection() {
  Runtime r;
  auto click=[&](Input pin) {
    r.setInput(pin,false);
    r.advance(25000);
    r.setInput(pin,true);
    r.advance(25000);
  };
  const auto left=Input::ValveKey, middle=Input::RearmKey, right=Input::PumpKey;
  auto enterTest=[&] {
    paneltest::highlight(pumpomat::SetupRow::Test,[&]{click(middle);},[&]{click(right);});
    click(right);
    CHECK(r.network().testing);
  };
  r.advance(4100000);
  CHECK(!r.network().testing);
  enterTest();
  click(middle);
  click(left);
  r.advance(5100000);
  CHECK(r.network().inletWarning && r.output(Output::Valve));
  r.pulse(Meter::Inlet,1);
  r.advance(2000);
  CHECK(!r.network().inletWarning && r.output(Output::Valve));
  click(right);
  r.advance(4000000);
  r.pulse(Meter::Outlet,10);
  r.advance(4000000);
  CHECK(r.output(Output::Pump));
  r.advance(1100000);
  CHECK(!r.output(Output::Pump) && !r.output(Output::Valve) && r.network().outletTrip);
  click(right);
  CHECK(!r.output(Output::Pump));
  click(middle); // Ack never re-arms.
  CHECK(!r.network().testing && !r.network().outletTrip && !r.network().pumpRearmed);
  for (const auto& e:r.events()) CHECK(e.source!="led" && e.value.find("GPIO16 LED")==std::string::npos);
  r.logLed(true);
  r.advance(2100000);
  bool sawLed=false;
  for (const auto& e:r.events()) if (e.source=="led") sawLed=true;
  CHECK(sawLed);

  click(middle); // Setup
  paneltest::highlight(pumpomat::SetupRow::Inlet,[&]{click(middle);},[&]{click(right);},false);
  click(right); // Disable inlet
  click(middle);
  click(right); // Disable outlet
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Outlet,pumpomat::SetupRow::ProtectionMenu);++i) click(middle);
  click(right); // Protection
  click(right); // Six seconds
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Delay,pumpomat::SetupRow::Save);++i) click(middle);
  click(right); // Save protection independently of the two meter edits.
  CHECK(r.network().inletEnabled && r.network().outletEnabled);
  pumpomat::MeterSettings protection;
  protection.decode(r.savedMeters().word);
  CHECK(protection.seconds==6 && protection.inlet && protection.outlet);
  click(middle); // Tank & flow meters > Save
  click(right); // No inlet reference: Save must direct us to the usable tank editor.
  CHECK(r.network().inletEnabled && r.network().outletEnabled);
  for (int i=0;i<10;++i) click(right); // Enter 10 L
  click(middle);
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Usable,pumpomat::SetupRow::Save);++i) click(middle);
  click(right); // Save
  r.reset();
  r.advance(4100000);
  enterTest();
  click(middle);
  click(right);
  click(left);
  r.pulse(Meter::Inlet,100);
  r.pulse(Meter::Outlet,100);
  r.advance(7000000);
  CHECK(!r.network().inletWarning && !r.network().outletTrip);
  CHECK(r.output(Output::Pump) && r.output(Output::Valve));
  CHECK(!r.network().inlet && !r.network().outlet);
  click(middle); // Home, both outputs still under Test supervision.
  CHECK(r.network().testing && r.output(Output::Pump) && r.output(Output::Valve));
  CHECK(r.network().post("/api/water/10",true)==409);
  click(right); // Test
  click(right);
  CHECK(!r.output(Output::Pump) && r.output(Output::Valve));
  click(right);
  click(middle);
  r.setInput(middle,false);
  r.advance(19500);
  r.network().pending=pumpomat::Command::PumpOn;
  r.advance(2500);
  CHECK(!r.network().testing && !r.output(Output::Pump) && !r.output(Output::Valve));
}

void settingsRange() {
  pumpomat::MeterSettings cfg;
  cfg.decode(0x01001e02); // Old 30 s timeout
  CHECK(cfg.seconds==10 && cfg.outlet && !cfg.inlet && !cfg.rainLitres);
  Runtime r;
  uint64_t saved=0;
  MeterRecord preset{cfg.encode(),{}};
  preset.usableMl=240000;
  r.configureMeters(preset,[&](const MeterRecord& value){saved=value.word; return true;});
  r.advance(4100000);
  auto key=[&](Input pin) {
    r.setInput(pin,false);
    r.advance(25000);
    r.setInput(pin,true);
    r.advance(25000);
  };
  const auto next=Input::RearmKey, change=Input::PumpKey;
  key(next);
  paneltest::highlight(pumpomat::SetupRow::Delay,[&]{key(next);},[&]{key(Input::PumpKey);},false);
  key(change); // 10 wraps to 1
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Delay,pumpomat::SetupRow::Save);++i) key(next);
  key(change);
  paneltest::highlight(pumpomat::SetupRow::Rain,[&]{key(next);},[&]{key(change);});
  key(change); // Volume editor
  key(change); key(change);
  for (unsigned i=0;i<=paneltest::moves(pumpomat::SetupRow::Rain,pumpomat::SetupRow::Save);++i) key(next);
  key(change); // Done, skip calibration and timing, save
  cfg.decode(saved);
  CHECK(cfg.seconds==1 && cfg.rainLitres==2 && !cfg.inlet && cfg.outlet);
  key(next);
  paneltest::highlight(pumpomat::SetupRow::InletPpl,[&]{key(next);},[&]{key(Input::PumpKey);},false);
  key(change); key(Input::ValveKey); key(next);
  key(next); key(change); key(change); key(next);
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::OutletPpl,pumpomat::SetupRow::Save);++i) key(next);
  key(change);
  cfg.decode(saved);
  CHECK(cfg.inletPpl==659 && cfg.outletPpl==451);
  r.reset();
  r.advance(4100000);
  CHECK(r.network().post("/api/water/1",true)==202);
  r.advance(10000);
  r.pulse(Meter::Outlet,450);
  r.advance(2000);
  CHECK(r.output(Output::Pump));
  r.pulse(Meter::Outlet,1);
  r.advance(2000);
  CHECK(!r.output(Output::Pump));
}

void enableRainWhileFull() {
  // Exercise the real Setup editor, save path and relay commands in both modes.
  using namespace pumpomat::SetupRow;
  const auto next=Input::RearmKey,change=Input::PumpKey;
  enum Scenario { Metered, Timed, FailedSave, InletFlow, LowLost, FieldLost, FullLost, Reopen, Boot };
  for (auto scenario:{Metered,Timed,FailedSave,InletFlow,LowLost,FieldLost,FullLost,Reopen,Boot}) {
    Runtime r;
    pumpomat::MeterSettings cfg;
    cfg.outlet=scenario!=Timed;
    r.setClock(1736139600,true);
    if (scenario==Boot || scenario==Reopen) cfg.rainLitres=1;
    MeterRecord record{cfg.encode(),{}};
    record.usableMl=240000;
    r.configureMeters(record,[&](const MeterRecord&){return scenario!=FailedSave;});
    r.setInput(Input::LowOk,true);
    r.setInput(Input::HighOk,false); // Full before entering Setup.
    r.advance(5000000);
    auto stopped=[&]{
      CHECK(!r.output(Output::Pump) && !r.output(Output::Valve) && !r.network().draining);
      CHECK(!r.network().outletTrip && !r.network().rainTimeout);
    };
    stopped();
    if (scenario==Boot) continue;
    auto tap=[&](Input key){
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    paneltest::highlight(Rain,[&]{tap(next);},[&]{tap(change);});
    tap(change); tap(change); // Open and increase by one litre or second.
    for (unsigned i=0;i<=paneltest::moves(Rain,Save);++i) tap(next);
    if (scenario==InletFlow) r.pulse(Meter::Inlet,1);
    r.setInput(change,false);
    r.advance(800000); // Never start with Save held.
    stopped();
    r.setInput(change,true);
    r.advance(420000);
    stopped();
    cfg.decode(r.savedMeters().word);
    CHECK(cfg.rainSetting()==(scenario==FailedSave ? 0u : scenario==Reopen ? 2u : 1u));
    if (scenario==LowLost) r.setInput(Input::LowOk,false);
    if (scenario==FieldLost) r.setInput(Input::FieldOk,false);
    if (scenario==FullLost) r.setInput(Input::HighOk,true);
    r.advance(200000);
    if (scenario!=Metered && scenario!=Timed) {
      stopped();
      r.setInput(Input::LowOk,true);
      r.setInput(Input::FieldOk,true);
      r.setInput(Input::HighOk,false);
      if (scenario==FailedSave) tap(Input::ValveKey);
      r.advance(3000000);
      stopped();
      continue;
    }
    CHECK(r.network().draining && r.output(Output::Pump) && !r.output(Output::Valve));
    if (scenario==Timed) {
      r.setInput(Input::HighOk,true);
      r.advance(50000);
      stopped();
      CHECK(r.savedMeters().rain.creditNm>0);
    } else {
      r.pulse(Meter::Outlet,225); // Half a litre before STOP.
      r.advance(10000);
      tap(next); // STOP with full still asserted.
      CHECK(r.savedMeters().rain.creditNm==20238);
      r.advance(2000000);
      stopped();
      r.setInput(Input::HighOk,true);
      r.advance(600000);
      r.setInput(Input::HighOk,false);
      r.advance(600000);
      CHECK(r.network().draining && r.output(Output::Pump));
      r.pulse(Meter::Outlet,450);
      r.setInput(Input::HighOk,true);
      r.advance(50000);
      stopped();
    }
  }
}

void rainCreditCalendar() {
  // Drive the same UTC clock and Stockholm offset as the weekly scheduler.
  Runtime r;
  r.network().stockholm=true;
  auto localDay=[&]() -> uint32_t {
    const auto& n=r.network();
    return n.utc>0 ? uint32_t((n.utc/60+n.offsetMinutes())/1440) : 0;
  };
  constexpr unsigned mm=1000000;
  for (bool spring:{true,false}) {
    // Local midnight starting 29 March or 25 October 2026.
    const int64_t midnight=spring ? 1774738800 : 1792879200;
    const unsigned hours=spring ? 23 : 25;
    r.setClock(midnight,true);
    const auto start=localDay();
    pumpomat::DatedRainCredit rain;
    CHECK(rain.add(start,10*mm)==10*mm);
    r.setClock(midnight+hours*3600-1,true);
    CHECK(localDay()==start);
    rain.advance(localDay());
    CHECK(rain.depthNm()==10*mm);
    r.advance(1100000);
    CHECK(localDay()==start+1);
    rain.advance(localDay());
    CHECK(rain.depthNm()==8500000);
    r.setClock(midnight,true);
    rain.advance(localDay());
    CHECK(rain.depthNm()==8500000);
    CHECK(rain.add(localDay(),mm)==850000);
    r.setClock(midnight+hours*3600,true);
    rain.advance(localDay());
    CHECK(rain.depthNm()==9350000);
    r.setClock(0,true);
    CHECK(!rain.consume(localDay(),mm) && !rain.add(localDay(),mm));
    CHECK(rain.depthNm()==9350000);

    // Copy the balances as a restart would. Persistence follows in Watering 4.
    auto resumed=rain;
    for (unsigned i=2;i<=5;++i) rain.advance(start+i);
    resumed.advance(start+5);
    CHECK(resumed.depthNm()==rain.depthNm() && resumed.depthNm()>0);
    r.setClock(midnight+180LL*86400,true);
    resumed.advance(localDay());
    CHECK(!resumed.depthNm());
  }
}

void rainMeasurement() {
  pumpomat::RainBalance rain;
  rain.observe(true,true,1000,0,0);
  rain.observe(true,true,1600,0,0);
  CHECK(!rain.available());
  rain.observe(true,false,2000,0,0);
  rain.observe(true,false,2600,0,0);
  rain.observe(true,true,3000,900,1800);
  rain.observe(true,true,3600,900,1800);
  CHECK(!rain.available());
  rain.observe(true,false,4000,900,1800);
  rain.observe(true,false,4600,900,1800);
  rain.observe(true,true,5000,1350,3150);
  rain.observe(true,true,5600,1350,3150);
  CHECK(rain.available() && rain.microlitres()==900);
  rain.observe(false,true,5700,1350,3150);
  CHECK(!rain.available());
}

void independentTiming() {
  // A legacy saved calibration supplies the timing defaults until edited.
  for (bool fillTimed : {false,true}) {
    Runtime r;
    pumpomat::MeterSettings cfg;
    cfg.inlet=!fillTimed;
    cfg.outlet=fillTimed;
    MeterRecord record{cfg.encode(),{100000,250000,160000}};
    r.configureMeters(record);
    r.advance(4100000);
    CHECK(r.network().drainMsPerL==1600);
    auto command=[&](const char* path) {
      CHECK(r.network().post(path,true)==202);
      r.advance(10000);
    };
    command("/api/test/enter");
    command("/api/rearm");
    command("/api/pump/on");
    command("/api/valve/on");
    const auto in=r.network().inletMl,out=r.network().outletMl;
    r.pulse(Meter::Inlet,660);
    r.pulse(Meter::Outlet,450);
    r.advance(2000000);
    CHECK(r.network().inletMl-in==(fillTimed ? 800 : 1000));
    CHECK(r.network().outletMl-out==(fillTimed ? 1000 : 1250));
    CHECK(r.network().inlet==(fillTimed ? 0 : 660));
    CHECK(r.network().outlet==(fillTimed ? 450 : 0));
    command("/api/stop");
    const auto stoppedIn=r.network().inletMl,stoppedOut=r.network().outletMl;
    r.advance(3000000);
    CHECK(r.network().inletMl==stoppedIn && r.network().outletMl==stoppedOut);
  }
}

void screenTimeout() {
  Runtime r(nullptr,(uint64_t(1)<<32)*1000-30000000);
  const auto left=Input::ValveKey,middle=Input::RearmKey,right=Input::PumpKey;
  auto press=[&](Input key,Time duration=25000) {
    r.setInput(key,false);
    r.advance(duration);
    r.setInput(key,true);
    r.advance(25000);
  };
  const auto off=Backlight::resolution;
  r.advance(303000000);
  CHECK(r.backlight().highTicks==off/2);
  r.advance(1100000);
  CHECK(r.backlight().highTicks==off);
  press(left);
  CHECK(!r.network().testing && r.backlight().highTicks==off/2);
  r.advance(299000000);
  CHECK(r.backlight().highTicks==off/2);
  r.advance(1100000);
  press(middle);
  CHECK(r.network().manualAllowed); // Still Home
  press(left);
  r.advance(301000000);
  CHECK(r.backlight().highTicks==off);
  press(right,3500000); // Long wake cannot change the selected dose.
  press(middle);
  press(right);
  CHECK(r.network().requested==10 && r.output(Output::Pump));

  MeterRecord rec;
  rec.screen.minutes=1;
  rec.screen.brightness=75;
  r.configureMeters(rec);
  r.resetMcu();
  r.advance(65000000);
  CHECK(r.backlight().highTicks==off);
  CHECK(r.network().post("/api/water/10",true)==202);
  r.advance(10000);
  press(middle);
  CHECK(r.output(Output::Pump) && r.backlight().highTicks==off/4);
  press(middle);
  CHECK(!r.output(Output::Pump));
  rec.screen.minutes=0;
  r.configureMeters(rec);
  r.resetMcu();
  r.advance(610000000);
  CHECK(r.backlight().highTicks==off/4);
}

void blinkCodes() {
  using pumpomat::Severity;
  pumpomat::StatusLight led;
  for (auto severity:{Severity::Normal,Severity::Warning,Severity::Error}) {
    unsigned rises=0;
    for (uint32_t ms=0;ms<4000;++ms) {
      if (led.update(UINT32_MAX-500+ms,severity) && led.on) ++rises;
      const unsigned phase=ms%2000;
      bool expected=severity==Severity::Normal ? phase<1000 :
        phase<150 || (phase>=300 && phase<450) ||
        (severity==Severity::Error && phase>=600 && phase<750);
      CHECK(led.on==expected);
    }
    CHECK(rises==(severity==Severity::Normal ? 2 : severity==Severity::Warning ? 4 : 6));
  }
}

static void stalledWeather() {
  for (bool stop:{true,false}) {
    Runtime r;
    MeterRecord rec;
    rec.weather.enabled=1;
    rec.weather.latitude=rec.weather.longitude=0;
    r.configureMeters(rec);
    auto& f=r.forecast;
    f.useLive();
    r.setClock(1736139600,true);
    r.advance(4200000);
    const auto lost=f.ticket();
    CHECK(lost && r.network().post("/api/water/10",true)==202);
    r.advance(50000);
    CHECK(r.output(Output::Pump) && f.busy);
    if (stop) {
      r.pulse(Meter::Outlet,450);
      r.advance(10000);
      CHECK(r.network().delivered==1000);
      r.setInput(Input::RearmKey,false);
      r.advance(50000);
      CHECK(!r.output(Output::Pump) && f.busy);
      r.setInput(Input::RearmKey,true);
    } else {
      r.advance(5100000);
      CHECK(r.network().outletTrip && !r.output(Output::Pump) && f.busy);
    }
    r.advance(16000000);
    CHECK(!f.busy && f.failures==1 && !r.output(Output::Valve));
    f.request();
    r.advance(20000);
    CHECK(f.ticket() && f.ticket()!=lost);
    const auto now=r.network().utc;
    pumpomat::RainForecast wet(now);
    for (unsigned i=0;i<pumpomat::RainForecast::capacity;++i)
      CHECK(wet.append((now/3600+i)*3600,i==2 ? 3000 : 0,0,90));
    f.receive(lost,wet,now,nullptr);
    CHECK(f.busy && f.ticket() && !f.successes);
    f.receive(f.ticket(),wet,now,nullptr);
    r.advance(20000);
    CHECK(f.rainUm==3000 && !r.output(Output::Pump));
    f.request();
    r.advance(20000);
    f.receive(f.ticket(),pumpomat::RainForecast{},now,"TLS error");
    r.advance(20000);
    CHECK(f.failures==2 && f.rainUm==3000 && f.updated==now);
    r.setClock(0,false);
    r.advance(20000);
    CHECK(!f.ticket() && f.rainUm<0 && !f.updated);
  }
}

static void locationTime() {
  using namespace pumpomat;
  constexpr int64_t monday=1736139600;
  MeterRecord rec;
  rec.weather.latitude=rec.weather.longitude=0;
  rec.weather.enabled=1;
  rec.weather.locate();
  Runtime r;
  r.configureMeters(rec);
  r.setClock(monday,false);
  auto& source=r.forecast;
  source.routerOnline=false;
  source.useLive();
  r.advance(4200000);
  CHECK(!source.ticket() && r.network().offsetMinutes()==60);
  source.routerOnline=true;
  r.advance(50000);
  auto ticket=source.ticket();
  CHECK(ticket && rec.weather.enabled);
  RainForecast reply(monday);
  reply.setZone(345,"Asia/Kathmandu");
  for (unsigned i=0;i<60;i++) CHECK(reply.append(monday+i*3600,0,0,0));
  source.receive(ticket+1,reply,monday,nullptr);
  CHECK(source.ticket()==ticket);
  source.receive(ticket,reply,monday,nullptr);
  r.advance(50000);
  CHECK(r.network().offsetMinutes()==345 && source.rainUm==0 && source.updated);
  CHECK(r.savedMeters().weather.zoneMode==WeatherSettings::Automatic);
  auto controller=r.scheduleController();
  CHECK(controller);
  auto disabled=controller->forecastSettings();
  disabled.weather.setEnabled(false);
  CHECK(disabled.weather.zoneMode==WeatherSettings::Manual);
  CHECK(controller->saveSchedule(disabled));
  r.advance(50000);
  source.request();
  CHECK(!r.savedMeters().weather.enabled && !source.ticket());
  r.setClock(monday+4*3600,true);
  r.advance(50000);
  CHECK(source.requests==1);
  source.routerOnline=false;
  r.cyclePower(1000000);
  r.advance(4200000);
  CHECK(r.network().offsetMinutes()==345 && !source.ticket());
  auto app=r.scheduleController();
  CHECK(app);
  auto settings=app->forecastSettings();
  settings.weather.zoneMode=WeatherSettings::Manual;
  strcpy(settings.weather.zone,"America/New_York");
  r.setClock(monday-2*3600,false);
  r.advance(50000);
  const auto original=app->statisticsDay();
  CHECK(app->saveSchedule(settings));
  r.advance(50000);
  CHECK(r.network().offsetMinutes()==-300 && app->statisticsDay()+1==original);
  CHECK(!source.ticket() && r.network().post("/api/zone/utc")==409);
  settings.weather.latitude=settings.weather.longitude=WeatherSettings::unset;
  settings.weather.manual();
  strcpy(settings.weather.zone,"Europe/Stockholm");
  CHECK(app->saveSchedule(settings));
  r.advance(50000);
  CHECK(r.network().offsetMinutes()==60 && app->statisticsDay()==original);
  CHECK(!LocalZone::find("Invalid/Place"));
  auto retained=disabled.weather;
  retained.setEnabled(true);
  CHECK(!retained.automatic() && !strcmp(retained.zone,"Asia/Kathmandu"));
  retained.locate();
  CHECK(retained.zoneMode==WeatherSettings::Pending);
  retained.setEnabled(false);
  CHECK(!retained.automatic() && !strcmp(retained.zone,"Asia/Kathmandu"));
  // Jumping from 06:00 Stockholm to a due 05:00 UTC must not start a job.
  r.setClock(monday,true);
  r.advance(50000);
  settings.weekly.enabled=1;
  settings.weather.zoneMode=WeatherSettings::Manual;
  strcpy(settings.weather.zone,"UTC");
  CHECK(app->saveSchedule(settings));
  r.advance(50000);
  CHECK(!r.network().manualBusy && app->lastWateringDay()==monday/86400);
  r.cyclePower(1000000);
  r.advance(4200000);
  CHECK(!r.network().manualBusy && r.network().offsetMinutes()==0);
  Network clock;
  clock.zoneId=LocalZone::find("America/New_York");
  constexpr int64_t fall=1762063200;
  clock.utc=fall-3600;
  CHECK(clock.startUtc(fall/86400,90)==fall-1800);
  clock.utc=fall;
  CHECK(clock.startUtc(fall/86400,90)==fall+1800);
  clock.utc=1741503600-3600;
  CHECK(clock.startUtc(1741503600/86400,150)==0);
  bool daylight=false;
  CHECK(LocalZone::offset(clock.zoneId,fall-1,&daylight)==-240 && daylight);
  CHECK(LocalZone::offset(clock.zoneId,fall,&daylight)==-300 && !daylight);
}

static void forecastWindows() {
  constexpr int64_t monday=1736139600;
  constexpr auto fetched=monday-6*3600-30;
  MeterRecord rec;
  rec.weekly.enabled=rec.weather.enabled=1;
  rec.weather.latitude=rec.weather.longitude=0;
  Runtime r;
  r.configureMeters(rec);
  r.network().stockholm=false;
  r.setClock(fetched,false);
  auto& source=r.forecast;
  source.useLive();
  r.advance(4200000);
  // Replace the snapshot without advancing UTC. The current and scheduled
  // windows overlap but the first rainy hour precedes the scheduled start.
  for (int rain:{1000,2000}) {
    source.request();
    r.advance(20000);
    CHECK(source.ticket());
    pumpomat::RainForecast data(fetched);
    for (unsigned i=0;i<60;++i) {
      const auto end=monday+(int(i)-6)*3600;
      CHECK(data.append(end,i==1 ? 500 : i==7 ? rain : 0,0,90));
    }
    source.receive(source.ticket(),data,fetched,nullptr);
    r.advance(20000);
    CHECK(source.rainUm==rain+500 && r.network().forecast.forecastUl==uint64_t(rain)*140000);
  }
  source.routerOnline=false;
  r.setClock(monday-30,false);
  r.advance(20000);
  CHECK(source.rainUm==2000 && r.network().forecast.requestLitres==420);
  r.setClock(monday-29,false); // Expires inside the same local minute.
  r.advance(20000);
  CHECK(source.rainUm==-1 && r.network().forecast.requestLitres==700);
}

static void forecastRefresh() {
  MeterRecord rec;
  rec.weather.enabled=rec.weekly.enabled=1;
  rec.weather.latitude=rec.weather.longitude=0;
  Runtime r;
  r.configureMeters(rec);
  r.network().stockholm=false;
  constexpr int64_t monday=1736139600;
  r.setClock(monday-180,true);
  auto& src=r.forecast;
  src.routerOnline=false;
  src.configure({{monday,5000,0,70}});
  r.advance(4200000);
  CHECK(!src.requests);
  src.routerOnline=true;
  r.advance(50000);
  CHECK(src.requests==1 && src.rainUm==5000);
  // Change the saved start from 05:00 to 05:01 inside the lead time.
  auto click=[&](Input key) {
    r.setInput(key,false);
    r.advance(25000);
    r.setInput(key,true);
    r.advance(25000);
  };
  const auto next=Input::RearmKey,edit=Input::PumpKey;
  paneltest::highlight(pumpomat::SetupRow::Weekly,[&]{click(next);},[&]{click(edit);});
  click(edit);
  for (unsigned i=0;i<pumpomat::WeekRow::Time;++i) click(next);
  click(edit); click(edit); click(next);
  for (unsigned i=pumpomat::WeekRow::Time;i<=pumpomat::WeekRow::Mode;++i) click(next);
  click(edit);
  CHECK(r.savedMeters().weekly.minute==301 && src.requests==2);
  r.advance(1100000);
  CHECK(src.requests==2);

  Runtime dst;
  rec.weekly.days=64;
  rec.weekly.target=50;
  rec.weekly.minute=150;
  rec.weather.zoneMode=pumpomat::WeatherSettings::Manual;
  strcpy(rec.weather.zone,"Europe/Stockholm");
  dst.configureMeters(rec);
  dst.network().stockholm=true;
  dst.forecast.configure({});
  dst.setClock(1743296040,true); // Missing 02:30 in Stockholm.
  dst.advance(4200000);
  auto jump=[&](int64_t t){dst.setClock(t,true); dst.advance(50000);};
  jump(1743296340);
  jump(1743296400);
  CHECK(dst.forecast.requests==1 && !dst.network().manualBusy);
  jump(1761438600-300); // First of two 02:30 starts.
  CHECK(dst.forecast.requests==2);
  jump(1761438600);
  CHECK(dst.network().manualBusy);
  CHECK(dst.network().post("/api/stop")==202);
  dst.advance(1100000);
  jump(1761438600+3300);
  jump(1761438600+3600);
  CHECK(!dst.network().manualBusy && dst.forecast.requests==2);
}

static void et0Transport() {
  using namespace pumpomat;
  Runtime r;
  MeterRecord rec;
  rec.weather.enabled=1;
  rec.weather.latitude=rec.weather.longitude=0;
  rec.et0.mode=Et0Policy::Automatic;
  rec.et0.maximum10=200;
  r.configureMeters(rec);
  auto& f=r.forecast;
  f.useLive();
  r.setClock(1736139600,true);
  r.advance(4200000);
  CHECK(f.ticket() && !f.et0Ticket());
  auto failRain=[&]() {
    CHECK(f.ticket());
    f.receive(f.ticket(),RainForecast{},r.network().utc,"Network error");
    r.advance(30000);
    CHECK(!f.ticket() && f.et0Ticket());
  };
  failRain();
  const auto late=f.et0Ticket();
  Et0Week week;
  for (unsigned i=0;i<7;++i) week.days[i].day=f.et0Window().today-7+i;
  f.request(); // Rain preempts a slow ET0 request.
  r.advance(30000);
  failRain();
  CHECK(f.et0Ticket()!=late);
  f.receiveEt0(late,&week);
  CHECK(!f.liveWeek().days[0].day);
  const auto beforeEdit=f.et0Ticket();
  auto app=r.scheduleController();
  CHECK(app);
  auto cfg=app->forecastSettings();
  cfg.weather.latitude=1000000;
  CHECK(app->saveSchedule(cfg));
  f.receiveEt0(beforeEdit,&week);
  r.advance(30000);
  CHECK(!f.liveWeek().days[0].day);
  failRain();
  const auto beforeSwitch=f.et0Ticket();
  f.configure({});
  f.receiveEt0(beforeSwitch,&week);
  r.advance(30000);
  CHECK(!f.et0Ticket() && !f.liveWeek().days[0].day);
}

static void et0Persistence() {
  using namespace pumpomat;
  // A meters20 read fills only the original prefix of a default record.
  MeterRecord old;
  old.weekly.enabled=1;
  old.weekly.target=120;
  old.debtUl=140000000;
  old.weather.enabled=1;
  old.weather.latitude=old.weather.longitude=0;
  MeterRecord migrated;
  memcpy(&migrated,&old,offsetof(MeterRecord,et0));
  Runtime r;
  r.configureMeters(migrated);
  r.advance(4200000);
  auto app=r.scheduleController();
  CHECK(app && app->wateringDebt()==old.debtUl);
  auto settings=app->forecastSettings();
  CHECK(!(settings.et0!=Et0Policy{}) && settings.weekly.target==120);
  const auto version=app->scheduleVersion();
  settings.et0.mode=Et0Policy::Automatic;
  settings.et0.factorPercent=85;
  settings.et0.maximum10=350; // Over 1000 L per run on 140 m².
  CHECK(!app->saveSchedule(settings));
  settings.et0.maximum10=200;
  r.failSettingsWrites=true;
  CHECK(!app->saveSchedule(settings));
  CHECK(app->scheduleVersion()==version && app->wateringDebt()==old.debtUl);
  CHECK(app->forecastSettings().et0.mode==Et0Policy::Manual);
  CHECK(r.savedMeters().et0.mode==Et0Policy::Manual);
  r.failSettingsWrites=false;
  CHECK(app->saveSchedule(settings));
  CHECK(app->scheduleVersion()==version+1 && !app->wateringDebt());
  CHECK(!(r.savedMeters().et0!=settings.et0));
  r.cyclePower(1000000);
  r.advance(4200000);
  app=r.scheduleController();
  CHECK(app && !(app->forecastSettings().et0!=settings.et0));
  CHECK(app->forecastSettings().weekly.enabled && app->forecastSettings().weekly.target==120);

  MeterRecord active=r.savedMeters();
  active.debtUl=old.debtUl;
  Runtime disabled;
  disabled.configureMeters(active);
  disabled.advance(4200000);
  auto owner=disabled.scheduleController();
  settings.weather.setEnabled(false);
  CHECK(owner && owner->saveSchedule(settings));
  CHECK(owner->wateringDebt()==old.debtUl && disabled.savedMeters().et0.mode==Et0Policy::Manual);
  CHECK(disabled.savedMeters().et0.factorPercent==85);
  active.et0.factorPercent=81;
  Runtime invalid;
  invalid.configureMeters(active);
  invalid.advance(4200000);
  auto recovered=invalid.scheduleController();
  CHECK(recovered && !(recovered->forecastSettings().et0!=Et0Policy{}));
  CHECK(recovered->forecastSettings().weekly.enabled && recovered->wateringDebt()==old.debtUl);
}

int main() {
  et0Transport();
  et0Persistence();
  locationTime();
  forecastWindows();
  forecastRefresh();
  stalledWeather();
  frontPanelAndProtection();
  independentTiming();
  screenTimeout();
  blinkCodes();
  settingsRange();
  enableRainWhileFull();
  rainCreditCalendar();
  rainMeasurement();
  deterministicExecution();
  duringDelay();
  pacingAndPwm();
  wrapAndOrdering();
}
