#pragma once
#include "PumpoMat.h"
#include "VirtualForecast.h"
#include "Stats.h"
#include "Board.h"
#include "Water.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <utility>

namespace sil {
using pumpomat::Display;
using pumpomat::Input;
using pumpomat::Meter;
using pumpomat::MeterRecord;
using pumpomat::AlertSnapshot;
using pumpomat::Output;

// Each simulation owns its committed weeks independently of the MCU state.
struct StatsMemory final : pumpomat::StatsStorage {
  std::map<unsigned,std::vector<uint8_t>> weeks;
  uint64_t writes=0,bytesWritten=0; // Successful replacements in this virtual NVM image.
  bool clearHistory() override { weeks.clear(); return true; }
  bool readWeek(unsigned slot,uint8_t* bytes,unsigned& size) override;
  bool replaceWeek(unsigned slot,const uint8_t* bytes,unsigned size) override;
};

struct Event {
  Time us;
  std::string source;
  std::string value;
};

struct Backlight {
  static constexpr unsigned frequency = 5000;
  static constexpr unsigned resolution = 4096;
  unsigned highTicks = resolution; // Active low, initially dark.
  Time start = 0;
  bool highAt(Time now) const;
};

// Single caller. The firmware yields at each delay and loop boundary.
// An optional display belongs to the caller and must outlive the runtime.
class VirtualOta;
class Runtime {
 public:
  explicit Runtime(Display* display = nullptr, Time clockOffsetUs = 0, Timing timing = {});
  ~Runtime();
  // Opt in before first boot. The normal simulator has no update trust key.
  VirtualOta* virtualOta() const { return otaStorage.get(); }
  void mountOta(std::unique_ptr<VirtualOta> storage);
  Runtime(const Runtime&) = delete;
  Runtime& operator=(const Runtime&) = delete;

  pumpomat::WifiUi wifiUi;
  VirtualForecast forecast;
  bool failSettingsWrites=false; // SIL fault, independent of chart and alert storage.
  pumpomat::Network& network();
  const pumpomat::Network& network() const;
  pumpomat::Application* scheduleController() const;
  void setRainForecast(const pumpomat::ForecastPolicy&,const pumpomat::RainForecast&);
  // Opt-in controller clock. Headless scenarios can still supply UTC directly.
  void setClock(int64_t utc,bool followSimulation);
  int64_t calendarUs() const;
  void cyclePower(Time offUs);
  const MeterRecord& savedMeters() const { return storedMeters; }
  const AlertSnapshot& savedAlerts() const { return storedAlerts; }
  StatsMemory& savedStats() { return storedStats; }
  pumpomat::StatsStorage& statsStorage() {
    if (files) return *files;
    return storedStats;
  }
  void useStatsFiles(std::unique_ptr<pumpomat::StatsStorage> backend) { files=std::move(backend); }
  int64_t nextWateringUtc() const;
  bool canResetClockAndHistory() const;
  bool resetClockAndHistory(int64_t utc);
  void logLed(bool enabled) { recordLed=enabled; }
  void configureMeters(uint64_t word) { configureMeters(MeterRecord{word,{}}); }
  void configureMeters(const MeterRecord& record, std::function<bool(const MeterRecord&)> save = {}) {
    storedMeters=record;
    saveMeters=save;
  }
  void configureAlerts(const AlertSnapshot& record,std::function<bool(const AlertSnapshot&)> save={}) {
    storedAlerts=record;
    saveAlerts=save;
  }
  const pumpomat::AlertLog& alerts() const;
  void flushAlerts();
  void reset();
  void resetMcu();
  void setLogic(bool powered);
  void configurePower(const Thresholds& limits);
  void setVoltage(int mv);
  void setUsb(bool connected);
  void rampTo(int mv, Time durationUs);
  void dipTo(int mv, Time durationUs);
  void freeze(bool frozen);
  bool frozen() const;
  const Board& board() const;
  void setFaults(const SensorFaults& faults);
  // Manual sensor mode is retained until a tank is attached.
  void startWater(const WaterConfig& config = {});
  void stopWater();
  void setRain(double litresPerMinute);
  void setRates(double inlet,double pump,double leak);
  void injectPulses(Meter meter,uint32_t edges);
  void retainExternalClock(bool enabled) { externalClock=enabled; }
  const Water* water() const;
  Time now() const;
  uint32_t millis() const;
  uint32_t micros() const;
  uint64_t loops() const;
  void advance(Time durationUs);
  void stepLoop();
  // Host drives this with elapsed wall time. No timer drives advance() implicitly.
  void play(double speed = 1);
  void pause();
  bool playing() const;
  uint64_t bootId() const { return boots; }
  void tick(Time elapsedUs);

  // Same-time actions run FIFO before firmware wakes. Actions may change
  // peripherals and enqueue more actions, but cannot re-enter the scheduler.
  void at(Time when, std::function<void(Runtime&)> action);
  void setInput(Input signal, bool high);
  bool input(Input signal) const;
  bool output(Output signal) const;
  void pulse(Meter meter, uint32_t risingEdges = 1);
  int16_t count(Meter meter) const;
  Backlight backlight() const;
  const std::vector<Event>& events() const;
  void clearEvents();
  // Sample after physics and queued inputs at an instant, before the MCU wakes.
  // A zero interval disables sampling. The observer must not mutate the runtime.
  void sampleEvery(Time interval,std::function<void()> observer={});
  // An optional streaming consumer replaces in-memory trace accumulation.
  void onEvent(std::function<void(const Event&)> sink) { eventSink=std::move(sink); }

 private:
  std::function<void(const Event&)> eventSink;
  bool recordLed=false, externalClock=false;
  AlertSnapshot storedAlerts;
  std::function<bool(const AlertSnapshot&)> saveAlerts;
  MeterRecord storedMeters;
  StatsMemory storedStats;
  std::unique_ptr<pumpomat::StatsStorage> files;
  std::function<bool(const MeterRecord&)> saveMeters;
  uint64_t boots = 0;
  std::unique_ptr<VirtualOta> otaStorage;
  struct State;
  std::unique_ptr<State> state;
  Display* display;
  Time offset;
  Timing timing;
  void syncPower();
  void rampStep();
  void run(Time end, bool oneLoop);
};
}  // namespace sil
