#include "Runtime.h"
#include "VirtualOta.h"
#include "HeadlessDisplay.h"
#include <algorithm>
#include <cmath>
#include <exception>
#include <map>
#include <stdexcept>
#include <system_error>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace sil {
using namespace pumpomat;

bool StatsMemory::readWeek(unsigned slot,uint8_t* bytes,unsigned& size) {
  const auto it=weeks.find(slot);
  if (it==weeks.end()) { size=0; return true; }
  if (it->second.empty() || it->second.size()>maxBytes) return false;
  size=unsigned(it->second.size());
  std::copy(it->second.begin(),it->second.end(),bytes);
  return true;
}

bool StatsMemory::replaceWeek(unsigned slot,const uint8_t* bytes,unsigned size) {
  weeks[slot].assign(bytes,bytes+size);
  ++writes;
  bytesWritten+=size;
  return true;
}
namespace {
constexpr const char* outputs[] = {"led", "pump", "valve", "pump-rearm", "valve-rearm"};
constexpr const char* meters[] = {"flow-in", "flow-out"};

Time plus(Time a, Time b) {
  if (UINT64_MAX - a < b) throw std::overflow_error("Virtual time overflow");
  return a + b;
}

// Maintain one cooperative firmware stack per runtime. No polling or host
// sleeps in the HAL. Leave a caller that already uses fibers unchanged.
struct HostFiber {
  bool converted = !IsThreadAFiber();
  void* handle = converted ? ConvertThreadToFiberEx(nullptr, FIBER_FLAG_FLOAT_SWITCH)
                           : GetCurrentFiber();
  HostFiber() {
    if (!handle) throw std::system_error(GetLastError(), std::system_category());
  }
  ~HostFiber() { if (converted) ConvertFiberToThread(); }
};

struct Stop {};
}  // namespace

bool Backlight::highAt(Time now) const {
  constexpr Time period = 1000000 / frequency;
  return now < start || (now - start) % period * resolution < highTicks * period;
}

struct Runtime::State final : Hal, HeadlessDisplay {
  Runtime& owner;
  Network network;
  Time time = 0, wake = 0;
  Time clockBase=0;
  int64_t clockUtc=0;
  void syncClock() {
    if (clockUtc) network.utc=clockUtc+int64_t((time-clockBase)/1000000);
  }
  uint64_t completed = 0;
  double speed = 0, fractional = 0;
  bool running = false, stopping = false, started = false;
  void* host = nullptr;
  void* firmware = nullptr;
  std::unique_ptr<Application> app;
  std::exception_ptr failure;
  std::multimap<Time, std::function<void(Runtime&)>> pending;
  std::vector<Event> trace;
  Time bootTime = 0;
  uint64_t profile = 0;
  Time rampStart = 0, rampEnd = 0;
  int fromMv = 0, toMv = 0;
  bool frozen = false, restart = false;
  bool pins[5] = {};
  Backlight pwm;
  Board hardware;
  std::unique_ptr<Water> tank;
  Time nextTick = 0;
  Time nextSample = 0, period = 0;
  std::function<void()> sample;

  explicit State(Runtime& runtime)
      : owner(runtime), hardware(time, runtime.timing,
          [this](Time delay, std::function<void()> action) {
            owner.at(plus(time,delay),[action](Runtime&){ action(); });
          },
          [this](std::string signal, std::string value) {
            record(signal.c_str(),std::move(value));
          }) {
    createFirmware();
  }
  void createFirmware() {
    stopping = started = frozen = false;
    failure = nullptr;
    wake = time;
    firmware = CreateFiberEx(0, 0, FIBER_FLAG_FLOAT_SWITCH, execute, this);
    if (!firmware) throw std::system_error(GetLastError(), std::system_category());
  }
  ~State() { destroyFirmware(); }
  void destroyFirmware() {
    if (!firmware) return;
    if (started && !failure) {
      HostFiber caller;
      host = caller.handle;
      stopping = true;
      SwitchToFiber(firmware);  // Unwind suspended C++ frames before deletion.
    }
    DeleteFiber(firmware);
    app.reset();
    firmware = nullptr;
  }

  static VOID WINAPI execute(void* context) {
    auto& s = *static_cast<State*>(context);
    try {
      auto* ota=s.owner.otaStorage.get();
      if (ota) {
        ota->boot();
        if (ota->phase()==VirtualOta::Phase::Trial) {
          // The simulated board clock continues even if the MCU hangs.
          s.owner.at(plus(s.time,10000000),[boot=s.owner.bootId()](Runtime& runtime) {
            if (runtime.bootId()==boot && runtime.otaStorage->phase()==VirtualOta::Phase::Trial)
              runtime.resetMcu();
          });
        }
        if (ota->phase()==VirtualOta::Phase::Recovery) {
          s.record("system","OTA recovery required");
          auto& d=s.display();
          s.startBacklight(100);
          d.fillScreen(0);
          d.introFont(false);
          d.setTextColor(0xffff,0);
          d.setCursor(5,40);
          d.print("USB recovery required");
          d.keyLabels("","","");
          d.present(0,0,160,128);
          for (;;) { s.frozen=true; s.wait(0); }
        }
      }
      s.app=std::make_unique<Application>(s,&s.network);
      s.app->setup();
      // SIL readiness barrier. Never dispatch the controller during a trial.
      if (ota && ota->phase()==VirtualOta::Phase::Trial) {
        s.wait(100000);
        const bool safe=!s.pins[unsigned(Output::Pump)] && !s.pins[unsigned(Output::Valve)] &&
                        !s.pins[unsigned(Output::PumpRearm)] && !s.pins[unsigned(Output::ValveRearm)];
        ota->confirm(safe && !s.app->settingsFault());
        if (ota->result()!=VirtualOta::Result::Installed) {
          s.restart=true;
          s.wait(0);
        }
      }
      for (;;) {
        s.syncClock();
        auto& source=s.owner.forecast;
        const auto prior=source.ui;
        source.tick(*s.app,s.network,source.connected(),s.time);
        source.et0.tick(*s.app,s.network,s.time,!source.live(),source.connected() && !source.fail);
        if (prior.state!=source.ui.state || prior.updated!=source.ui.updated)
          s.app->forecastStatusChanged();
        s.app->loop();
        if (ota) {
          // An input can change during the final loop delay. Let STOP and
          // changed interlocks run through the controller before committing.
          if (!s.app->firmwareUpdate().pending() ||
              (s.network.pending==Command::None && s.read(Input::RearmKey) &&
               s.read(Input::ValveKey) && s.read(Input::HighOk) && s.read(Input::FieldOk))) {
            if (ota->step(*s.app)) {
              s.wait(1000); // Boot selection is durable before the reset.
              s.restart=true;
            }
          }
        }
        ++s.completed;
        s.wait(0);
      }
    } catch (const Stop&) {
    } catch (...) {
      s.failure = std::current_exception();
    }
    SwitchToFiber(s.host); // Returning from a fiber would end the host thread.
  }

  void wait(Time duration) {
    wake = plus(time, duration);
    SwitchToFiber(host);
    if (stopping) throw Stop{};
  }

  void record(const char* source, std::string value) {
    if (owner.eventSink) owner.eventSink({time,source,std::move(value)});
    else trace.push_back({time, source, std::move(value)});
  }
  void loadAlerts(AlertSnapshot& data) override { data=owner.storedAlerts; }
  bool saveAlerts(const AlertSnapshot& data) override {
    if (owner.saveAlerts && !owner.saveAlerts(data)) return false;
    owner.storedAlerts=data;
    return true;
  }
  MeterRecord meterSettings() override { return owner.storedMeters; }
  WifiUi* wifiUi() override { return &owner.wifiUi; }
  ForecastUi* forecastUi() override { return &owner.forecast.ui; }
  StatsStorage* statsStorage() override { return &owner.statsStorage(); }
  bool saveMeterSettings(const MeterRecord& record) override {
    if (owner.failSettingsWrites || (owner.saveMeters && !owner.saveMeters(record))) return false;
    owner.storedMeters=record;
    owner.forecast.settingsChanged();
    return true;
  }
  void begin() override { record("system", "boot"); }
  Display& display() override { return owner.display ? *owner.display : *this; }
  uint32_t millis() override { return owner.millis(); }
  void delayMs(uint32_t ms) override { wait(ms * 1000ULL); }
  void delayUs(uint32_t us) override { wait(us); }
  bool read(Input pin) override { return owner.input(pin); }
  void write(Output pin, bool high) override {
    auto i = static_cast<unsigned>(pin);
    if (pins[i] != high) {
      pins[i] = high;
      if (pin!=Output::Led || owner.recordLed) record(outputs[i], high ? "1" : "0");
      hardware.drive(pin,high);
    }
  }
  int16_t count(Meter meter) override { return owner.count(meter); }
  void startBacklight(int percent) override {
    pwm.start = time;
    pwm.highTicks = ((100 - percent) * Backlight::resolution + 50) / 100;
    record("backlight", std::to_string(percent) + "%");
    log("GPIO5 hardware PWM 5000 Hz\n");
  }
  void log(const char* message) override { record("serial", message); }
  void print(const char* message) override { record("display", message); }
};

Runtime::Runtime(Display* target, Time clockOffsetUs, Timing config)
    : display(target), offset(clockOffsetUs), timing(config) {
  reset();
}
Runtime::~Runtime() = default;

void Runtime::mountOta(std::unique_ptr<VirtualOta> storage) {
  if (state->started || state->running || otaStorage || !storage)
    throw std::logic_error("Mount virtual OTA storage once before boot");
  otaStorage=std::move(storage);
}

Network& Runtime::network() { return state->network; }
const Network& Runtime::network() const { return state->network; }

void Runtime::setClock(int64_t utc,bool followSimulation) {
  state->network.utc=utc;
  state->clockBase=now();
  state->clockUtc=followSimulation ? utc : 0;
}

int64_t Runtime::calendarUs() const {
  const auto& s=*state;
  return s.clockUtc ? s.clockUtc*1000000+int64_t(now()-s.clockBase) : s.network.utc*1000000;
}

void Runtime::cyclePower(Time offUs) {
  // The scenario's external clock keeps its original subsecond phase while
  // the board loses both supplies. Only committed storage survives the cut.
  const auto supply=board().supply();
  const auto base=state->clockBase;
  const auto utc=state->clockUtc;
  const auto zone=network().stockholm;
  setUsb(false);
  setVoltage(0);
  advance(offUs);
  setVoltage(supply.inputMv);
  setUsb(supply.usb);
  state->clockBase=base;
  state->clockUtc=utc;
  network().stockholm=zone;
  state->syncClock();
}

int64_t Runtime::nextWateringUtc() const {
  const auto& w=storedMeters.weekly;
  auto n=network();
  if (!n.weeklyEnabled || !n.utc) return 0;
  // Search real UTC minutes so nonexistent local times are skipped, and
  // repeated local dates follow the same once-per-day guard as firmware.
  // Start just before the earliest eligible local midnight (UTC+2).
  // Allow a second week if the first start falls in the spring DST gap.
  const int64_t earliest=(int64_t(storedMeters.last.day)+1)*86400-7200;
  n.utc=std::max((n.utc/60+1)*60,earliest);
  const auto end=n.utc+15*86400;
  for (;n.utc<=end;n.utc+=60) {
    if (unsigned(n.utc/60%60)!=w.minute%60) continue; // UTC and Stockholm
    const auto local=n.utc/60+n.offsetMinutes();
    const auto day=unsigned(local/1440);
    if (day>storedMeters.last.day && unsigned(local%1440)==w.minute &&
        (w.days&(1u<<Schedule::weekday(day)))) return n.utc;
  }
  return 0;
}

pumpomat::Application* Runtime::scheduleController() const {
  return !state->running && !state->failure && !frozen() && state->network.ready ? state->app.get() : nullptr;
}

void Runtime::setRainForecast(const ForecastPolicy& policy,const RainForecast& snapshot) {
  if (!state->app || state->running) throw std::logic_error("Forecast requires an idle controller loop");
  state->app->setRainForecast(policy,snapshot);
}

bool Runtime::canResetClockAndHistory() const {
  const auto& n=network();
  return !state->running && state->app && !state->failure && !frozen() && n.ready &&
         !n.manualBusy && !n.testing && !n.calibrating && !n.draining &&
         !n.pump && !n.valve && n.pending==Command::None;
}

bool Runtime::resetClockAndHistory(int64_t utc) {
  if (utc<=0 || playing() || !canResetClockAndHistory()) return false;
  if (!state->app->resetSimulationHistory(utc)) return false;
  setClock(utc,true);
  state->record("system","Clock and watering history reset");
  return true;
}

const pumpomat::AlertLog& Runtime::alerts() const {
  if (!state->app) throw std::logic_error("Controller not running");
  return state->app->alertHistory();
}

void Runtime::flushAlerts() {
  if (state->app && !state->running && !state->failure) state->app->flushSimulationAlerts();
}

void Runtime::reset() {
  if (state && state->running) throw std::logic_error("Cannot reset during advance");
  ++boots;
  forecast.reboot();
  forecast.et0.reboot();
  state = std::make_unique<State>(*this);
}

const Board& Runtime::board() const { return state->hardware; }
bool Runtime::frozen() const { return state->frozen; }

void Runtime::freeze(bool frozen) {
  if (frozen == state->frozen || !board().logicOk()) return;
  state->frozen = frozen;
  if (!frozen) state->wake = std::max(now(),state->wake);
  state->record("system",frozen ? "MCU frozen" : "MCU resumed");
}

void Runtime::resetMcu() {
  auto& s = *state;
  s.destroyFirmware();
  if (s.hardware.logicOk()) s.hardware.resetMcu();
  for (auto pin : {Output::Pump,Output::Valve,Output::PumpRearm,Output::ValveRearm,Output::Led})
    s.write(pin,false);
  s.pwm = {};
  s.bootTime = now();
  ++boots;
  const auto zone=s.network.stockholm;
  s.network = Network{};
  forecast.reboot();
  forecast.et0.reboot();
  wifiUi=WifiUi{};
  if (externalClock) {
    s.network.stockholm=zone;
    s.syncClock();
  } else s.clockUtc=0;
  s.completed = 0;
  s.frozen = s.restart = false;
  s.record("system","MCU reset");
  if (board().logicOk()) s.createFirmware();
}

void Runtime::syncPower() {
  if (board().logicOk() != (state->firmware != nullptr)) resetMcu();
}

void Runtime::setLogic(bool powered) {
  state->hardware.setLogic(powered);
  syncPower();
}

void Runtime::setUsb(bool connected) {
  state->hardware.setUsb(connected);
  syncPower();
}

void Runtime::configurePower(const Thresholds& limits) {
  state->hardware.configure(limits);
  syncPower();
}

void Runtime::setVoltage(int mv) {
  state->hardware.setVoltage(mv);
  ++state->profile; // Supersede any pending ramp samples or dip recovery.
  syncPower();
}

void Runtime::dipTo(int mv, Time durationUs) {
  if (!durationUs) throw std::invalid_argument("Dip duration must be positive");
  const auto end = plus(now(),durationUs);
  const int original = board().supply().inputMv;
  setVoltage(mv);
  at(end,[id=state->profile,original](Runtime& r){
    if (id == r.state->profile) r.setVoltage(original);
  });
}

void Runtime::rampTo(int mv, Time durationUs) {
  if (mv<0 || mv>30000 || !durationUs) throw std::invalid_argument("Invalid ramp");
  auto& s = *state;
  s.rampEnd = plus(now(),durationUs);
  s.rampStart = now();
  s.fromMv = board().supply().inputMv;
  s.toMv = mv;
  ++s.profile;
  rampStep();
}

void Runtime::rampStep() {
  auto& s = *state;
  const Time elapsed = now()-s.rampStart;
  const Time duration = s.rampEnd-s.rampStart;
  const auto mv = s.fromMv + std::lround((s.toMv-s.fromMv)*double(elapsed)/duration);
  s.hardware.setVoltage(static_cast<int>(mv));
  syncPower();
  if (now() == s.rampEnd) return;
  // At most 1 ms between samples, with finer steps for short ramps.
  const Time step = std::clamp<Time>(duration/1000,1,1000);
  at(now()+std::min(step,s.rampEnd-now()),[id=s.profile](Runtime& r){
    if (id == r.state->profile) r.rampStep();
  });
}

const Water* Runtime::water() const { return state->tank.get(); }

void Runtime::startWater(const WaterConfig& config) {
  auto tank = std::make_unique<Water>(config);
  state->nextTick = plus(now(),1000);
  tank->connect(state->hardware);
  state->tank = std::move(tank);
  state->record("tank-L",std::to_string(water()->state().volume));
}

void Runtime::stopWater() {
  state->tank.reset();
  state->record("tank","manual sensors");
}

void Runtime::setRates(double inlet,double pump,double leak) {
  if (!water()) throw std::logic_error("Rates require an active water model");
  const auto& tank=*state->tank;
  const auto in=tank.inletRate(),out=tank.pumpRate(),lost=tank.leakRate();
  state->tank->setRates(inlet,pump,leak);
  if (eventSink) {
    if (in!=tank.inletRate()) state->record("inlet-L/min",std::to_string(tank.inletRate()));
    if (out!=tank.pumpRate()) state->record("pump-L/min",std::to_string(tank.pumpRate()));
    if (lost!=tank.leakRate()) state->record("leak-L/min",std::to_string(tank.leakRate()));
  }
}

void Runtime::injectPulses(Meter meter,uint32_t edges) {
  // Electrical noise enters upstream of the board's supply and scaling checks.
  state->hardware.pulse(meter,edges);
}

void Runtime::setRain(double rate) {
  if (!water()) throw std::logic_error("Rain requires an active water model");
  state->tank->setRain(rate);
  state->record("rain-L/min",std::to_string(water()->state().rain));
}

Time Runtime::now() const { return state->time; }
uint32_t Runtime::micros() const { return static_cast<uint32_t>(now() - state->bootTime + offset); }
uint32_t Runtime::millis() const { return static_cast<uint32_t>(plus(now() - state->bootTime, offset) / 1000); }
uint64_t Runtime::loops() const { return state->completed; }
const std::vector<Event>& Runtime::events() const { return state->trace; }
void Runtime::clearEvents() { state->trace.clear(); }
Backlight Runtime::backlight() const { return state->pwm; }
bool Runtime::input(Input pin) const { return board().input(pin); }
bool Runtime::output(Output pin) const { return state->pins[static_cast<unsigned>(pin)]; }
int16_t Runtime::count(Meter meter) const { return board().count(meter); }

void Runtime::setFaults(const SensorFaults& faults) {
  state->hardware.setFaults(faults);
}

void Runtime::setInput(Input pin, bool high) {
  if (water() && (pin==Input::LowOk || pin==Input::HighOk))
    throw std::logic_error("Tank controls both float contacts");
  state->hardware.setInput(pin,high);
}

void Runtime::pulse(Meter meter, uint32_t edges) {
  if (water()) throw std::logic_error("Tank controls both meters");
  state->record(meters[static_cast<unsigned>(meter)], std::to_string(edges));
  state->hardware.pulse(meter,edges);
}

void Runtime::at(Time when, std::function<void(Runtime&)> action) {
  if (when < now() || !action) throw std::invalid_argument("Invalid scheduled action");
  state->pending.emplace(when, std::move(action));
}

void Runtime::sampleEvery(Time interval,std::function<void()> observer) {
  if (interval && !observer) throw std::invalid_argument("Missing sample observer");
  state->nextSample=plus(now(),interval);
  state->period=interval;
  state->sample=std::move(observer);
}

void Runtime::advance(Time durationUs) { run(plus(now(), durationUs), false); }
void Runtime::stepLoop() { run(UINT64_MAX, true); }

void Runtime::run(Time end, bool oneLoop) {
  auto& s = *state;
  if (s.running) throw std::logic_error("Nested advance");
  if (s.failure) std::rethrow_exception(s.failure);
  HostFiber caller;
  s.host = caller.handle;
  s.running = true;
  struct Guard { State& s; ~Guard() { s.running = false; } } guard{s};
  auto before = loops();
  for (;;) {
    const bool awake = s.firmware && !s.frozen;
    if (oneLoop && !awake) return;
    const auto boundary = awake ? std::min(end,s.wake) : end;
    const auto limit = s.period ? std::min(boundary,s.nextSample) : boundary;
    // Close each physical interval before applying changes at its end.
    // This clock keeps running through firmware delays, freezes and brownouts.
    if (s.tank && s.nextTick<=limit && (s.pending.empty() || s.nextTick<=s.pending.begin()->first)) {
      s.time = s.nextTick;
      s.nextTick = plus(s.time,1000);
      const auto& w = s.tank->state();
      const bool spilling = w.spill>0, dry = w.dry;
      s.tank->tick(s.hardware);
      if (spilling != (w.spill>0)) s.record("overflow",w.spill>0 ? "start":"stop");
      if (dry != w.dry) s.record("dry-run",w.dry ? "start":"stop");
    } else if (!s.pending.empty() && s.pending.begin()->first <= limit) {
      auto event = s.pending.extract(s.pending.begin());
      s.time = event.key();
      event.mapped()(*this);
      before = loops();
    } else if (s.period && s.nextSample<=boundary) {
      s.time=s.nextSample;
      s.nextSample=plus(s.time,s.period);
      s.sample();
    } else if (awake && s.wake <= end) {
      s.time = s.wake;
      s.started = true;
      SwitchToFiber(s.firmware);
      if (s.failure) std::rethrow_exception(s.failure);
      if (s.restart) {
        resetMcu();
        before=0;
        continue;
      }
      if (oneLoop && loops() != before) { s.syncClock(); return; }
    } else {
      s.time = end;
      s.syncClock();
      return;
    }
  }
}

void Runtime::play(double speed) {
  if (!std::isfinite(speed) || speed <= 0) throw std::invalid_argument("Invalid speed");
  state->speed = speed;
}
bool Runtime::playing() const { return state->speed>0; }
void Runtime::pause() { state->speed = 0; }
void Runtime::tick(Time elapsedUs) {
  if (!state->speed) return;
  double amount = elapsedUs * state->speed + state->fractional;
  if (amount >= static_cast<double>(UINT64_MAX)) throw std::overflow_error("Tick overflow");
  auto whole = static_cast<Time>(amount);
  state->fractional = amount - whole;
  advance(whole);
}
}  // namespace sil
