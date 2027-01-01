#include "SetupKeys.h"
#include "PumpoMat.h"
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

using namespace pumpomat;

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

struct TestBoard : Hal, Display {
  MeterRecord stored;
  bool writable=false;
  MeterRecord meterSettings() override { return stored; }
  bool saveMeterSettings(const MeterRecord& data) override {
    if (!writable) return false;
    stored=data;
    return true;
  }
  struct Edge { Output output; bool high; uint64_t us; };
  std::vector<Edge> edges;
  std::map<Input, bool> levels;
  std::map<Output, bool> outputs;
  std::map<Meter, int16_t> pulses;
  std::string serial, text;
  uint64_t us = 0;
  bool buffer = false;
  int frames = 0;
  void begin() override { CHECK(us == 0); }
  Display& display() override { return *this; }
  uint32_t millis() override { return static_cast<uint32_t>(us / 1000); }
  void delayMs(uint32_t ms) override { us += ms * 1000ULL; }
  void delayUs(uint32_t amount) override { us += amount; }
  bool read(Input pin) override { return !levels.count(pin) || levels.at(pin); }
  void write(Output pin, bool high) override {
    outputs[pin] = high;
    edges.push_back({pin, high, us});
  }
  int16_t count(Meter meter) override { return pulses[meter]; }
  void startBacklight(int percent) override { CHECK(percent == 50); }
  void log(const char* message) override { serial += message; }
  bool buffered() const override { return buffer; }
  void present(int, int, int w, int h) override { if (w == 160 && h == 128) ++frames; }
  void print(const char* message) override { text += message; }
  void fillScreen(uint16_t) override {}
  void drawPixel(int, int, uint16_t) override {}
  void drawFastVLine(int, int, int, uint16_t) override {}
  void drawFastHLine(int, int, int, uint16_t) override {}
  void drawLine(int, int, int, int, uint16_t) override {}
  void fillRect(int, int, int, int, uint16_t) override {}
  void drawRoundRect(int, int, int, int, int, uint16_t) override {}
  void fillRoundRect(int, int, int, int, int, uint16_t) override {}
  void fillTriangle(int, int, int, int, int, int, uint16_t) override {}
  void fillCircle(int, int, int, uint16_t) override {}
  void introFont(bool) override {}
  void setTextColor(uint16_t, uint16_t) override {}
  void setCursor(int, int) override {}
};

struct Fixture {
  TestBoard board;
  Network network;
  Application app{board,&network};
  void timedTestEntry() {
    network.pending=Command::EnterTest;
    loops(42); // Keep the original observation window for interlock and counter tests.
  }
  void loops(int n) { while (n-- > 0) app.loop(); }
  void key(Input pin, bool pressed) {
    board.levels[pin] = !pressed;
    loops(21);
  }
  void click(Input pin) { key(pin, true); key(pin, false); }
};

void alertIds() {
  const Alert codes[]={Alert::Inlet,Alert::StillFull,Alert::LowStop,Alert::TestExpired,
    Alert::InletOff,Alert::OutletOff,Alert::Clock,Alert::Skipped,Alert::Overflow,
    Alert::Supply,Alert::Floats,Alert::Outlet,Alert::Timeout,Alert::Save,Alert::Start,
    Alert::JobTimeout,Alert::Calibration,Alert::StopFlow,Alert::Refill,Alert::FillTimeout,
    Alert::DrainTimeout,Alert::FillVolume,Alert::DrainVolume,Alert::RainLimit};
  Network n;
  for (unsigned i=0;i<24;++i) {
    char id[8];
    snprintf(id,sizeof(id),"%c%02u",i<9 ? 'W':'E',i<9 ? i+1 : i-8);
    const AlertEntry e{codes[i],0,true,0};
    CHECK(std::string(alertId(e.code))==id && *e.text());
    CHECK(e.severity()==(i<9 ? Severity::Warning : Severity::Error));
    n.activeAlerts|=1u<<unsigned(e.code);
  }
  n.latestAlert=unsigned(Alert::RainLimit);
  char json[pumpomat::Network::webBytes];
  n.inlet=n.outlet=n.inletMl=n.outletMl=UINT64_MAX;
  n.requested=n.delivered=n.rainCreditMl=n.runLimit=n.drainMsPerL=UINT32_MAX;
  n.utc=4107542399LL;
  n.manualStatus="Checking valve";
  n.pending=Command::Stop;
  CHECK(n.get("/api/v1/status",json,sizeof(json))==200);
  CHECK(n.pending==Command::Stop);
  const std::string status=json;
  CHECK(status.find("W07 W08 W09 E01")!=std::string::npos);
  CHECK(status.find("E14 E15")!=std::string::npos && status.back()=='}');
  CHECK(n.get("/api/v1/status",json,unsigned(status.size()))==500);
  CHECK(n.get("/api/v1/status",json,unsigned(status.size()+1))==200);
  CHECK(n.get("/api/v1/info",json,8)==500);
  CHECK(n.get("/api/v1/status/extra",json,sizeof(json))==404);
  CHECK(n.get("/api/valve/on",json,sizeof(json))==404 && n.pending==Command::Stop);
}

void calendarBoundaries() {
  char line[40];
  AlertEntry event{Alert::Outlet,0,true,951782400u};
  event.formatTime(line,sizeof(line));
  CHECK(std::string(line)=="2000-02-29 00:00:00");
  event.local=4107542399u;
  event.formatTime(line,sizeof(line));
  CHECK(std::string(line)=="2100-02-28 23:59:59");
  ++event.local;
  event.formatTime(line,sizeof(line));
  CHECK(std::string(line)=="2100-03-01 00:00:00");

  Network clock;
  for (auto march : {1711843200LL,4109875200LL}) { // Last Sunday in March 2024 and 2100.
    clock.utc=march+3599;
    CHECK(clock.offsetMinutes()==60);
    ++clock.utc;
    CHECK(clock.offsetMinutes()==120);
  }
  clock.utc=1729987200LL+3599; // Last Sunday in October 2024.
  CHECK(clock.offsetMinutes()==120);
  ++clock.utc;
  CHECK(clock.offsetMinutes()==60);
}

void alertStorage() {
  struct Store : TestBoard {
    AlertSnapshot stored;
    unsigned writes=0;
    bool writable=true;
    void loadAlerts(AlertSnapshot& data) override { data=stored; }
    bool saveAlerts(const AlertSnapshot& data) override {
      ++writes;
      if (!writable) return false;
      stored=data;
      return true;
    }
  } board;
  AlertLog log;
  log.record(Alert::Inlet,0);
  log.checkpoint(board,4999);
  CHECK(!board.writes);
  log.checkpoint(board,5000);
  CHECK(board.writes==1);
  for (unsigned i=0;i<100;++i) {
    log.setTime(1736139600+i);
    log.record(Alert::Supply,6000+i*1000);
    log.checkpoint(board,6000+i*1000);
  }
  CHECK(board.writes==1);
  log.checkpoint(board,904999);
  CHECK(board.writes==1);
  log.checkpoint(board,905000);
  CHECK(board.writes==2 && board.stored.count==16);
  log.checkpoint(board,1905000);
  CHECK(board.writes==2);
  AlertLog restored;
  restored.restore(board);
  CHECK(restored.size()==16 && restored.at(0).local==1736139699 && restored.at(15).local==1736139684);
  char line[40];
  restored.at(0).formatTime(line,sizeof(line));
  CHECK(std::string(line)=="2025-01-06 05:01:39");
  board.writable=false;
  restored.observe(Alert::Outlet,true,100);
  restored.checkpoint(board,5100);
  CHECK(board.writes==3 && restored.failed());
  restored.checkpoint(board,905099);
  CHECK(board.writes==3);
  board.writable=true;
  restored.checkpoint(board,905100);
  CHECK(!restored.failed() && board.writes==4);
  AlertLog afterReset;
  afterReset.restore(board);
  CHECK(afterReset.at(0).code==Alert::Outlet && !afterReset.at(0).canAck() && !afterReset.activeMask());
  board.stored.count=17;
  AlertLog bad;
  bad.restore(board);
  CHECK(!bad.size());

  Controls c(board);
  c.field=c.low=c.high=true;
  c.flow.inlet.missing=true;
  c.alerts.observe(Alert::Inlet,true,0);
  c.acknowledge(Alert::Inlet);
  c.alerts.observe(Alert::Inlet,true,1);
  CHECK(!c.alerts.active(Alert::Inlet) && c.flow.inlet.missing && c.severity()==Severity::Normal);
  c.alerts.observe(Alert::Inlet,false,2);
  c.alerts.observe(Alert::Inlet,true,3);
  CHECK(c.alerts.size()==2 && c.severity()==Severity::Warning);
  c.storageWarning=true;
  CHECK(c.severity()==Severity::Error);
  c.storageWarning=false;
  c.fillTimeout=c.drainVolumeTrip=true;
  c.alerts.observe(Alert::FillTimeout,true,0);
  c.alerts.observe(Alert::DrainVolume,true,0);
  c.acknowledge(Alert::FillTimeout);
  CHECK(!c.fillTimeout && c.tripped() && c.primaryTrip()==Alert::DrainVolume);
  CHECK(c.alerts.at(0).canAck() && !c.alerts.at(1).canAck());
  c.acknowledge(Alert::DrainVolume);
  CHECK(!c.tripped() && !c.active());
}

void controls() {
  Fixture f;
  auto& b = f.board;
  f.app.setup();
  CHECK(b.millis() == 0 && b.frames == 1 && b.outputs[Output::Led]);
  f.timedTestEntry(); // Test
  f.loops(8);
  CHECK(b.text.find("Pump BLOCKED")!=std::string::npos);
  CHECK(b.text.find("Pump REARM") == std::string::npos);
  f.loops(1);
  CHECK(b.text.find("Pump REARM") != std::string::npos);
  f.click(Input::ValveKey); // Back home
  paneltest::highlight(SetupRow::Test,[&]{f.click(Input::RearmKey);},[&]{f.click(Input::PumpKey);});
  f.click(Input::PumpKey); // Enter Test
  f.click(Input::PumpKey);
  CHECK(!b.outputs[Output::Pump]);
  b.edges.clear();
  b.levels[Input::RearmKey] = false;
  f.loops(20);
  CHECK(b.edges.empty());
  f.loops(1);
  CHECK(b.edges.size() == 4);
  for (int i : {0, 2}) {
    auto& rise = b.edges[i];
    auto& fall = b.edges[i+1];
    CHECK(rise.output == (i == 0 ? Output::PumpRearm : Output::ValveRearm));
    CHECK(fall.output == rise.output && rise.high && !fall.high);
    CHECK(fall.us - rise.us == 2000);
  }
  f.key(Input::RearmKey, false);
  f.click(Input::PumpKey);
  f.click(Input::ValveKey);
  CHECK(b.outputs[Output::Pump] && b.outputs[Output::Valve]);
  b.levels[Input::LowOk] = false;
  f.loops(1);
  CHECK(!b.outputs[Output::Pump] && b.outputs[Output::Valve]);
  b.levels[Input::LowOk] = true;
  f.loops(51);
  f.click(Input::PumpKey);
  CHECK(!b.outputs[Output::Pump]);
  b.levels[Input::HighOk] = false;
  f.loops(1);
  CHECK(!b.outputs[Output::Valve]);
  b.levels[Input::HighOk] = true;
  f.loops(51);
  f.click(Input::RearmKey);
  f.click(Input::PumpKey);
  f.click(Input::ValveKey);
  CHECK(b.outputs[Output::Pump] && b.outputs[Output::Valve]);
  b.levels[Input::FieldOk] = false;
  f.loops(1);
  CHECK(!b.outputs[Output::Pump] && !b.outputs[Output::Valve]);
  CHECK(b.serial.find("24 V LOW/OFF, tank level unknown") != std::string::npos);
}

void startupAndCounters() {
  Fixture f;
  auto& b = f.board;
  b.buffer = true;
  b.levels[Input::RearmKey] = false;
  b.pulses[Meter::Inlet] = 29999;
  f.app.setup();
  CHECK(b.millis() == 4026 && b.frames == 123);
  CHECK(b.text.find("Sprinkl") != std::string::npos);
  CHECK(b.text.find("Nxt: --")!=std::string::npos);
  CHECK(b.text.find("REARM")==std::string::npos && b.text.find("24 V")==std::string::npos);
  f.loops(51);
  f.timedTestEntry(); // Test shows accumulated pulses.
  b.text.clear();
  b.pulses[Meter::Inlet] = 2;
  b.pulses[Meter::Outlet] = 7;
  f.loops(107);
  CHECK(b.text.find("FLOW") == std::string::npos);
  f.loops(1);
  CHECK(b.text.find("FLOW IN  30002") != std::string::npos);
  CHECK(b.text.find("FLOW OUT 7") != std::string::npos);
  // The initial 29,999 pulses exceed the off-flow threshold. Only the warning
  // LED may toggle. The held rearm key must never cause an output pulse.
  CHECK(b.edges.size()==2 && b.edges.front().high && !b.edges.back().high);
  for (const auto& edge:b.edges) CHECK(edge.output==Output::Led);
  const auto warning=b.serial.find("Warning: inlet flow with valve off");
  CHECK(warning!=std::string::npos && warning==b.serial.rfind("Warning: inlet flow with valve off"));
  f.loops(800);
  CHECK(!b.outputs[Output::Led]);
}

void timeoutSettings() {
  MeterSettings cfg;
  CHECK(cfg.maxOnMs(cfg.timing.fill)==0);
  cfg.usableMl=240000;
  CHECK(cfg.maxOnMs(cfg.timing.fill)==720000 && cfg.maxOnMs(cfg.timing.drain)==432000);
  cfg.usableMl=240001;
  CHECK(cfg.maxOnMs(cfg.timing.drain)==432002);
  cfg.usableMl=MeterSettings::maxUsableMl;
  cfg.timeoutFactor=200;
  CHECK(cfg.maxOnMs(FlowTiming::maximum)==199999800000ULL);
  CHECK(TimeoutFactor::validated(109)==150 && TimeoutFactor::validated(151)==150 &&
        TimeoutFactor::validated(205)==150);
  Fixture f;
  f.app.setup();
  f.click(Input::RearmKey);
  paneltest::highlight(SetupRow::Factor,[&]{f.click(Input::RearmKey);},[&]{f.click(Input::PumpKey);},false);
  f.click(Input::PumpKey);
  CHECK(f.board.text.find("Max fillNot set")!=std::string::npos);
  for (int i=0;i<12;++i) f.click(Input::ValveKey);
  CHECK(f.board.text.find("110%")!=std::string::npos && f.board.text.find("105%")==std::string::npos);
  for (int i=0;i<21;++i) f.click(Input::PumpKey);
  CHECK(f.board.text.find("200%")!=std::string::npos && f.board.text.find("205%")==std::string::npos);
}

void settingsRows() {
  using namespace SetupRow;
  Fixture f;
  auto& text=f.board.text;
  f.app.setup();
  auto next=[&]{f.click(Input::RearmKey);};
  auto open=[&]{f.click(Input::PumpKey);};
  auto back=[&]{f.click(Input::ValveKey);};
  auto sees=[&](const char* s){return text.find(s)!=std::string::npos;};
  // Check every setting is reachable once, except category-local Save.
  unsigned seen[Count]={};
  for (unsigned g=WateringMenu;g<=Root;++g) {
    const auto& m=menu(g);
    auto row=m.rows[0];
    for (unsigned i=0;i<m.count;++i) {
      CHECK(row==m.rows[i] && row<Count);
      ++seen[row];
      row=m.next(row);
    }
    CHECK(row==m.rows[0]);
  }
  for (unsigned i=0;i<Count;++i) CHECK(seen[i]==(i==Save ? 5u : 1u));
  text.clear();
  next();
  CHECK(sees("Alerts>Watering>Rain management>Tank & flow meters>Connectivity>Display & time>System>"));
  CHECK(!sees("Weekly watering") && !sees("Dev.Mode"));
  for (int i=0;i<7;++i) next();
  open();
  CHECK(sees("ALERT HISTORY"));
  back();
  next(); next(); open();
  CHECK(sees("Rain retention85.0%Rain memory7 days") && sees("Rain cap30.0 mmCollect area30 m2"));
  CHECK(sees("Rain pump-outOFFRain pump limit30 minClear rain meter0.0 mm"));
  for (int i=0;i<6;++i) next();
  text.clear();
  open();
  CHECK(sees("Reset to 0.0 mm?") && !sees(" L"));
  back(); back();
  next(); open(); // Back selected Rain management, so Next enters Tank.
  CHECK(sees("Inlet meterONOutlet meterONInlet pulses/L660Outlet pulses/L450"));
  for (int i=0;i<8;++i) next();
  CHECK(sees("Fill s/L2.000Drain s/L1.200"));
  open();
  CHECK(sees("No flow delay5 sTimeout factor150%Max fill timeNot setMax drain timeNot setOff flow alert5 L"));
  open(); back();
  CHECK(sees("UNSAVED CHANGES"));
  next(); // Discard protection only.
  text.clear();
  open();
  CHECK(sees("No flow delay5 s"));
  back(); back();
  next(); next(); open();
  CHECK(sees("Backlight50%Screen timeout5 min"));
  next(); open(); back();
  CHECK(sees("UNSAVED CHANGES"));
  back(); // Stay on Screen timeout.
  text.clear();
  open();
  CHECK(sees("Screen timeout7 min"));
  back(); open(); // Failed write retains the draft for retry.
  CHECK(sees("Save settingsFAILED") && f.board.stored.screen.minutes==5);
  f.board.writable=true;
  open();
  CHECK(f.board.stored.screen.minutes==7);
  // Holding Setup must not scroll the root. Only a fresh Next may repeat.
  f.key(Input::RearmKey,true); f.loops(800); f.key(Input::RearmKey,false);
  text.clear(); open(); CHECK(sees("ALERT HISTORY")); back();
  f.key(Input::RearmKey,true); f.loops(560); f.key(Input::RearmKey,false);
  text.clear(); open(); CHECK(sees("RAIN MANAGEMENT"));
  back(); back();
  paneltest::highlight(SetupRow::Weekly,next,open);
  CHECK(sees("Max/run1000 L") && sees("Water area140 m2"));
  back(); back();
  paneltest::highlight(Test,next,open);
  CHECK(sees("Dev.ModeClear StatisticsFactory Reset"));
  open();
  CHECK(f.network.testing);
  text.clear(); back();
  CHECK(!f.network.testing && sees("SYSTEM") && sees("Dev.Mode"));
  open();
  CHECK(f.network.testing && !f.board.outputs[Output::Pump] && !f.board.outputs[Output::Valve]);
}

void rainEditors() {
  Fixture f;
  f.app.setup();
  auto& text=f.board.text;
  const auto next=Input::RearmKey,plus=Input::PumpKey,minus=Input::ValveKey;
  auto open=[&](unsigned row) {
    paneltest::highlight(row,[&]{f.click(next);},[&]{f.click(plus);});
    text.clear();
    f.click(plus);
  };
  open(SetupRow::NextWatering);
  CHECK(text.find("Weekly watering is off")!=std::string::npos);
  f.click(plus);
  open(SetupRow::Memory);
  CHECK(text.find("7 days")!=std::string::npos);
  for (int i=0;i<8;++i) { text.clear(); f.click(minus); }
  for (int i=1;i<=15;++i) {
    const auto label=i==1 ? std::string("1 day") : std::to_string(i>14 ? 14 : i)+" days";
    CHECK(text.find(label)!=std::string::npos);
    text.clear();
    f.click(plus);
  }
  f.click(next);
  f.click(minus); f.click(next); f.click(minus); // Discard draft and return home.
  open(SetupRow::Memory);
  CHECK(text.find("7 days")!=std::string::npos);
  f.click(next);
  f.click(minus); f.click(minus);
  open(SetupRow::Minimum);
  CHECK(text.find("2.0 mm")!=std::string::npos && text.find("Below 280.0 L")!=std::string::npos);
  for (int i=0;i<12;++i) { text.clear(); f.click(minus); }
  CHECK(text.find("No minimum")!=std::string::npos);
  for (unsigned i=0;i<=21;++i) {
    const unsigned v=i>20 ? 40 : 2*i;
    const auto label=std::to_string(v/10)+"."+std::to_string(v%10)+" mm";
    CHECK(text.find(label)!=std::string::npos);
    text.clear();
    f.click(plus);
  }
  f.click(next);
  f.click(minus); f.click(next); f.click(minus);
  open(SetupRow::Minimum);
  CHECK(text.find("2.0 mm")!=std::string::npos);
}

void weatherSettings() {
  WeatherSettings w;
  CHECK(w.valid() && !w.located() && !w.enabled && w.hours==48 && w.minimumPop==30);
  w.enabled=1;
  CHECK(!w.valid());
  w.latitude=-90000000;
  w.longitude=180000000;
  CHECK(w.valid());
  w.hours=7;
  CHECK(!w.valid());
  w.hours=48;
  w.minimumPop=101;
  CHECK(!w.valid());
  w.minimumPop=30;
  WeatherEditor editor;
  editor.open(w);
  CHECK(std::string(editor.coordinates[0])=="-090.000000");
  CHECK(std::string(editor.coordinates[1])=="+180.000000");
  editor.cursor=21;
  editor.edit(w,false,false,true);
  editor.edit(w,false,true,false);
  CHECK(editor.invalid && editor.editing && w.longitude==180000000);
  editor.edit(w,true,false,false);
  CHECK(!editor.editing);
  w.latitude=90000001;
  CHECK(!w.valid());
  w.latitude=w.longitude=0;
  CHECK(w.valid());

  Fixture f;
  f.board.stored.weather=w;
  f.board.stored.debtUl=10000000;
  f.app.setup();
  const auto initial=f.app.weatherRevision();
  RainForecast weather(1700000000);
  CHECK(f.app.acceptRainForecast(initial,weather));
  auto next=[&](unsigned n=1){ while (n--) f.click(Input::RearmKey); };
  auto change=[&] { f.click(Input::PumpKey); };
  auto open=[&]{ paneltest::highlight(SetupRow::Weather,[&]{next(1);},change); change(); };
  open();
  next(WeatherRow::Location);
  change();
  next(9);
  change(); // Latitude +000.000001
  next(11);
  next();
  for (unsigned i=0;i<9;++i) change(); // 48 through 96 and back to 6.
  next();
  for (unsigned i=0;i<15;++i) change(); // 30 through 100 and back to 0.
  next(2);
  change();
  CHECK(f.board.text.find("Save failed. Try again")!=std::string::npos);
  CHECK(f.app.weatherRevision()==initial && f.board.stored.weather.hours==48);
  f.board.writable=true;
  change();
  const auto& saved=f.board.stored.weather;
  CHECK(saved.enabled && saved.latitude==1 && saved.longitude==0 && saved.hours==6 && !saved.minimumPop);
  CHECK(f.board.stored.debtUl==10000000);
  char status[Network::statusBytes];
  f.network.status(status,sizeof(status));
  CHECK(std::string(status).find("latitude")==std::string::npos);
  CHECK(std::string(status).find("longitude")==std::string::npos);
  CHECK(f.board.serial.find("000.000001")==std::string::npos);
  CHECK(!f.app.acceptRainForecast(initial,weather));
  CHECK(f.app.acceptRainForecast(f.app.weatherRevision(),weather));
  open();
  next(WeatherRow::Forget);
  change();
  f.click(Input::ValveKey);
  f.click(Input::ValveKey); // Leave Watering.
  next(); f.click(Input::ValveKey); // Discard and return home.
  CHECK(saved.enabled && saved.located());
  open();
  next(WeatherRow::Forget);
  change();
  next();
  change();
  CHECK(!saved.enabled && !saved.located() && f.board.stored.debtUl==10000000);
  CHECK(!f.app.acceptRainForecast(f.app.weatherRevision(),weather));
}

void doseDisplay() {
  Fixture f;
  f.app.setup();
  f.loops(60);
  for (auto key:{Input::ValveKey,Input::RearmKey,Input::PumpKey}) {
    f.board.text.clear();
    f.click(key);
    CHECK(f.board.text.find("10 L / 0.07 mm")!=std::string::npos);
  }
  CHECK(f.board.text.find("Left 10 L / 0.07 mm")!=std::string::npos);
  f.click(Input::ValveKey);
  f.board.pulses[Meter::Outlet]=4500;
  f.loops(1100);
  CHECK(!f.board.outputs[Output::Pump]);
  f.board.text.clear();
  f.click(Input::ValveKey);
  CHECK(f.board.text.find("WATER NOW")!=std::string::npos);
}

static void zonePicker() {
  WeatherSettings w;
  WeatherEditor editor;
  auto current=[&]() { return std::string(LocalZone::name(editor.zoneCursor)); };
  auto next=[&]() { editor.chooseZone(w,false,true,false); };
  auto select=[&]() { editor.chooseZone(w,false,false,true); };
  auto back=[&]() { editor.chooseZone(w,true,false,false); };

  editor.openZone(w);
  CHECK(current()=="Europe/Stockholm");
  editor.legacyUtc=true;
  editor.openZone(w);
  CHECK(current()=="UTC");
  editor.legacyUtc=false;
  editor.openZone(w);
  for (const char* expected:{"Europe","Indian","Pacific","UTC","Africa","America",
                            "Antarctica","Arctic","Asia","Atlantic","Australia"}) {
    CHECK(editor.zonePage==1 && current().substr(0,current().find('/'))==expected);
    next();
  }
  CHECK(current()=="Europe/Stockholm");
  select();
  CHECK(editor.zonePage==2 && current()=="Europe/Stockholm");
  select();
  CHECK(editor.zonePage==3 && current()=="Europe/Stockholm");
  next();
  CHECK(current()!="Europe/Stockholm" && current().find("Europe/S")==0);
  back();
  CHECK(!editor.zonePage && !w.zone[0]);
  editor.openZone(w);
  next(); next(); next();
  CHECK(current()=="UTC");
  select();
  CHECK(!editor.zonePage && !strcmp(w.zone,"UTC"));
  editor.openZone(w);
  CHECK(current()=="UTC");
  next();
  CHECK(current()=="Africa/Abidjan");
  select(); select(); select();
  CHECK(!strcmp(w.zone,"Africa/Abidjan"));

  for (const char* name:{"Asia/Kathmandu","America/Argentina/Buenos_Aires","Pacific/Auckland"}) {
    strcpy(w.zone,name);
    editor.openZone(w);
    CHECK(current()==name);
    select(); select();
    CHECK(editor.zonePage==3 && current()==name);
    select();
    CHECK(!strcmp(w.zone,name));
  }
  for (const char* name:{"Etc/GMT+2","US/Eastern","CET","Canada/Pacific","Brazil/East"}) {
    strcpy(w.zone,name);
    CHECK(w.valid());
    editor.openZone(w);
    CHECK(current()==name);
    select();
    CHECK(!editor.zonePage && !strcmp(w.zone,name));
    editor.openZone(w);
    next();
    CHECK(current()!=name);
    back();
    CHECK(!strcmp(w.zone,name));
  }
}

int main() {
  zonePicker();
  calendarBoundaries();
  weatherSettings();
  alertIds();
  alertStorage();
  rainEditors();
  doseDisplay();
  timeoutSettings();
  settingsRows();
  controls();
  startupAndCounters();
  return 0;
}
