#pragma once
#include <stdint.h>
#include <stddef.h>
#include "Et0.h"
#include "DatedRainCredit.h"
#include "RainForecast.h"

namespace pumpomat {
struct AlertSnapshot;
struct StatsStorage;

// Logical signals, independent of the ESP32 pin numbers. Levels are electrical.
enum class Input { LowOk, HighOk, FieldOk, ValveKey, RearmKey, PumpKey };
enum class Output { Led, Pump, Valve, PumpRearm, ValveRearm };
enum class Meter { Inlet, Outlet };
constexpr int16_t counterLimit = 30000;

struct TankCalibration {
  uint64_t usableMl=0;
  uint32_t fillMs=0, drainMs=0;
  bool available() const { return usableMl && fillMs && drainMs; }
};

// Keep the original TankCalibration layout for older NVS records.
struct CalibrationInfo {
  unsigned outletPpl=0; // Zero when not measured or unavailable in legacy records.
  unsigned usedPreset=0;
};
struct CalibrationResult {
  TankCalibration tank;
  CalibrationInfo info;
};

// Integer milliseconds per litre keep display, storage and dose arithmetic aligned.
struct FlowTiming {
  unsigned fill=0, drain=0;
  static constexpr unsigned maximum=999999;
  bool valid() const { return fill && fill<=maximum && drain && drain<=maximum; }
  static unsigned rate(uint32_t ms,uint64_t ml,unsigned fallback) {
    if (!ml || !ms) return fallback;
    const auto value=(uint64_t(ms)*1000+ml/2)/ml;
    return value && value<=maximum ? unsigned(value) : fallback;
  }
  void resolve(const TankCalibration& tank) {
    // Migrate earlier calibrations. Factory values match 30 and 50 L/min.
    if (!fill || fill>maximum) fill=rate(tank.fillMs,tank.usableMl,2000);
    if (!drain || drain>maximum) drain=rate(tank.drainMs,tank.usableMl,1200);
  }
  bool operator!=(const FlowTiming& other) const {
    return fill!=other.fill || drain!=other.drain;
  }
};

// Areas in tenths of a square metre, depth settings in tenths of a mm.
// One mm over one square metre is one litre.
struct RainPolicy {
  unsigned collectArea10=300, waterArea10=1400;
  unsigned retentionPermille=850, memoryDays=7, cap10=300, minimum10=20;
  static constexpr unsigned maxArea10=10000, maxDepth10=9999;
  RainCreditSettings creditSettings() const {
    RainCreditSettings settings;
    settings.memoryDays=memoryDays;
    settings.retentionPermille=retentionPermille;
    settings.cap10=cap10;
    return settings;
  }
  bool valid() const {
    return collectArea10 && collectArea10<=maxArea10 && waterArea10 && waterArea10<=maxArea10 &&
           retentionPermille<=1000 && memoryDays && memoryDays<=14 &&
           minimum10<=40 && !(minimum10%2) && cap10<=maxDepth10;
  }
  bool operator!=(const RainPolicy& other) const {
    return collectArea10!=other.collectArea10 || waterArea10!=other.waterArea10 ||
           retentionPermille!=other.retentionPermille || memoryDays!=other.memoryDays ||
           minimum10!=other.minimum10 || cap10!=other.cap10;
  }
  uint64_t volumeUl(uint64_t depthNm) const { return (depthNm*waterArea10+5)/10; }
  uint64_t depthNm(uint64_t volumeUl) const { return (volumeUl*10+waterArea10/2)/waterArea10; }
};

struct RainRecord {
  uint64_t creditNm=0; // one million nanometres per mm
  int64_t utc=0;
  RainPolicy policy;
};

// One local start per selected day. Depth targets use tenths of a millimetre.
constexpr unsigned maxRunLitres=3000;
struct Weekly {
  unsigned enabled=0,depth=1,target=150,days=21,minute=300,rain=1;
  unsigned count() const;
  unsigned hundredths(unsigned area10) const;
  unsigned peak(unsigned area10) const;
  unsigned dose(unsigned weekday,unsigned area10) const;
  const char* invalid(unsigned area10,unsigned limit) const;
  bool operator!=(const Weekly& other) const;
};

struct Occurrence {
  enum Outcome : unsigned { None, Claimed, Done, Rain, Missed, Interrupted, Failed, Estimated, Deferred, NoDemand };
  unsigned day=0,minute=0,nominal=0,deducted=0,deliveredMl=0,outcome=None;
  unsigned area10=0; // Keep the historical depth when the lawn area changes.
};

struct ScreenSettings {
  unsigned brightness=50,minutes=5; // Zero is the persisted Never option.
  bool operator!=(const ScreenSettings& other) const {
    return brightness!=other.brightness || minutes!=other.minutes;
  }
};

struct TimeoutFactor {
  static constexpr unsigned minimum=110, maximum=200, step=5, initial=150;
  static unsigned validated(unsigned value) {
    return value>=minimum && value<=maximum && value%step==0 ? value : initial;
  }
};

// One versioned NVS blob keeps the meter settings and measured tank in sync.
struct ProtectionSettings {
  static constexpr unsigned unlimitedMinutes=121, maxLitres=20;
  unsigned rainMinutes=30, offLitres=5;
  void validate() {
    if (!rainMinutes || rainMinutes>unlimitedMinutes) rainMinutes=ProtectionSettings{}.rainMinutes;
    if (!offLitres || offLitres>maxLitres) offLitres=ProtectionSettings{}.offLitres;
  }
  bool operator!=(const ProtectionSettings& other) const {
    return rainMinutes!=other.rainMinutes || offLitres!=other.offLitres;
  }
};

// Persist with the schedule claim. Zero identifies pre-statistics records.
struct StatsClaim {
  // Preserve the schedule's duplicate-start guard without replaying cleared totals.
  static constexpr uint32_t clearedDay=UINT32_MAX;
  uint32_t sequence=0, finishedDay=0, timed=0;
};

// Durable split for replay of a scheduled job after an interrupted file write.
// Normal jobs span at most one midnight. Keep the first date separate.
struct DeliveryRecord {
  uint32_t firstDay=0, firstMl=0, firstTapMl=0, tapMl=0;
  uint32_t debtUm=0, flags=0, tapTimed=0;
};

struct MeterRecord {
  uint64_t word=0;
  TankCalibration tank;
  FlowTiming timing;
  RainRecord rain;
  Weekly weekly;
  unsigned runLimit=1000; // Same slot as the original meters9 weekly limit.
  Occurrence last;
  ScreenSettings screen;
  unsigned usableMl=UINT32_MAX; // Legacy records inherit the last measured volume.
  CalibrationInfo lastCalibration;
  unsigned timeoutFactor=TimeoutFactor::initial;
  unsigned timedWeeklyApproved=0;
  ProtectionSettings protection;
  StatsClaim stats;
  static constexpr unsigned defaultDose=10;
  unsigned manualLitres=defaultDose;
  uint32_t savedMl=0;
  uint64_t debtUl=0;
  uint32_t creditDay=0, credits[DatedRainCredit::maxDays]={};

  DeliveryRecord delivery;
  alignas(8) WeatherSettings weather;
  alignas(8) Et0Policy et0;
  // Only an explicit opt-out can bypass the TFT. Old, blank or invalid records require it.
  static constexpr uint32_t approvalOff=0x4f54414fu;
  alignas(8) uint32_t otaPolicy=0;

  void restartWatering() {
    const auto old=rain.policy;
    rain=RainRecord{};
    if (old.collectArea10 && old.collectArea10<=RainPolicy::maxArea10) rain.policy.collectArea10=old.collectArea10;
    if (old.waterArea10 && old.waterArea10<=RainPolicy::maxArea10) rain.policy.waterArea10=old.waterArea10;
    stats={};
    savedMl=0;
    debtUl=creditDay=0;
    for (auto& nm:credits) nm=0;
  }
};
static_assert(offsetof(MeterRecord,et0)==344,"Unexpected meters20 storage layout");
static_assert(sizeof(Et0Policy)==4 && offsetof(MeterRecord,otaPolicy)==352,"Unexpected meters21 storage layout");
static_assert(sizeof(MeterRecord)==360,"Unexpected meters22 storage layout");

struct MeterSettings {
  ProtectionSettings protection;
  static constexpr unsigned maxUsableMl=100000000; // Same upper limit as the tank model.
  unsigned usableMl=0; // Float-to-float span, zero until entered or calibrated.
  unsigned timeoutFactor=TimeoutFactor::initial;
  // Multiply before rounding to retain the actual calibrated float span.
  // The same limit in milliseconds, meter pulses or millilitres. Round up to
  // the first whole unit at or above the threshold, without losing precision.
  uint64_t cycleLimit(unsigned unitsPerL) const {
    return (uint64_t(usableMl)*unitsPerL*timeoutFactor+99999)/100000;
  }
  uint64_t maxOnMs(unsigned msPerL) const { return cycleLimit(msPerL); }
  ScreenSettings screen;
  Weekly weekly;
  unsigned runLimit=1000;
  RainPolicy rain;
  WeatherSettings weather;
  Et0Policy et0;
  FlowTiming timing;
  MeterSettings() { timing.resolve({}); }
  bool inlet=true, outlet=true;
  bool timedWeekly() const { return weekly.enabled && !outlet; }
  const char* weeklyError() const;
  void checkEt0Mode() {
    if (!weekly.depth || !weather.enabled) et0.mode=Et0Policy::Manual;
  }
  bool changesDemand(const MeterSettings& previous) const {
    // Disabling weather keeps unpaid demand, just like losing a forecast.
    return weekly!=previous.weekly || (et0!=previous.et0 &&
      (et0.mode==Et0Policy::Automatic || (previous.et0.mode==Et0Policy::Automatic && weather.enabled)));
  }
  unsigned seconds=5;
  unsigned rainLitres=0; // Off until the discharge volume is explicitly selected.
  unsigned rainTimeout=0; // Independent opt-in when the outlet meter is off.
  static constexpr unsigned maxRain=300;
  static constexpr unsigned maxTimeout=300;
  unsigned rainSetting() const { return outlet ? rainLitres : rainTimeout; }
  static constexpr unsigned maxDelay=10;
  static constexpr unsigned defaultInlet=660;
  unsigned inletPpl=defaultInlet, outletPpl=450;
  static constexpr unsigned maxPpl=9999;
  bool operator!=(const MeterSettings& other) const {
    return et0!=other.et0 || weather!=other.weather || protection!=other.protection || timeoutFactor!=other.timeoutFactor ||
           usableMl!=other.usableMl || screen!=other.screen || encode()!=other.encode() ||
           timing!=other.timing || runLimit!=other.runLimit || weekly!=other.weekly || rain!=other.rain;
  }
  uint64_t encode() const {
    return (uint64_t(inletPpl)<<48) | (uint64_t(outletPpl)<<32) |
           0x04000000u | (rainTimeout<<15) | (rainLitres<<6) | (seconds<<2) |
           (outlet?2:0) | (inlet?1:0);
  }
  void decode(uint64_t settings) {
    uint32_t word=uint32_t(settings);
    const unsigned version=word>>24;
    if (version==3 || version==4) {
      const unsigned in=version==4 ? unsigned(settings>>48) : defaultInlet;
      const unsigned out=version==4 ? unsigned(settings>>32)&65535 : 450;
      if (!in || !out || in>maxPpl || out>maxPpl) return;
      const unsigned timeout=(word>>15)&511, litres=(word>>6)&511, delay=(word>>2)&15;
      if (!delay || delay>maxDelay || litres>maxRain || timeout>maxTimeout) return;
      inletPpl=in;
      outletPpl=out;
      rainTimeout=timeout;
      rainLitres=litres;
      seconds=delay;
      inlet=word&1;
      outlet=word&2;
      return;
    }
    const bool legacy=(word&0xffff00fc)==0x01000000;
    unsigned delay=(word>>8)&(legacy ? 255u : 15u);
    const unsigned volume=legacy ? 0 : (word>>12)&511;
    if (!legacy && ((word&0xffe000fc)!=0x02000000 || volume>maxRain)) return;
    if (!delay || delay>(legacy ? 30u : maxDelay)) return;
    inlet=word&1;
    outlet=word&2;
    seconds=delay>maxDelay ? maxDelay : delay;
    rainLitres=volume;
    rainTimeout=0;
  }
};

// RGB565 drawing commands shared by the splash and the controller screen.
struct Display {
  virtual void keyLabels(const char*,const char*,const char*) {}
  virtual bool buffered() const = 0;
  virtual void present(int x, int y, int width, int height) = 0;
  virtual void fillScreen(uint16_t color) = 0;
  virtual void drawPixel(int x, int y, uint16_t color) = 0;
  virtual void drawFastVLine(int x, int y, int height, uint16_t color) = 0;
  virtual void drawFastHLine(int x, int y, int width, uint16_t color) = 0;
  virtual void drawLine(int x, int y, int x2, int y2, uint16_t color) = 0;
  virtual void fillRect(int x, int y, int w, int h, uint16_t color) = 0;
  virtual void drawRoundRect(int x, int y, int w, int h, int r, uint16_t color) = 0;
  virtual void fillRoundRect(int x, int y, int w, int h, int r, uint16_t color) = 0;
  virtual void fillTriangle(int x, int y, int x2, int y2, int x3, int y3, uint16_t color) = 0;
  virtual void fillCircle(int x, int y, int r, uint16_t color) = 0;
  virtual void introFont(bool enabled) = 0;
  virtual void compactFont(bool enabled) { introFont(enabled); }
  virtual void setTextColor(uint16_t foreground, uint16_t background) = 0;
  virtual void setCursor(int x, int y) = 0;
  virtual void print(const char* text) = 0;
 protected:
  ~Display() = default;
};

struct WifiUi;
struct Hal {
  virtual WifiUi* wifiUi() { return nullptr; }
  virtual ForecastUi* forecastUi() { return nullptr; }
  // Start with command and re-arm outputs low, then initialize inputs,
  // logging, counters and TFT. Backlight stays off until configured.
  virtual void begin() = 0;
  virtual StatsStorage* statsStorage() { return nullptr; }
  virtual void loadAlerts(AlertSnapshot&) {}
  virtual bool saveAlerts(const AlertSnapshot&) { return true; }
  virtual MeterRecord meterSettings() { return {}; }
  virtual bool saveMeterSettings(const MeterRecord&) { return false; }
  virtual Display& display() = 0;
  virtual uint32_t millis() = 0;
  virtual void delayMs(uint32_t ms) = 0;
  virtual void delayUs(uint32_t us) = 0;
  virtual bool read(Input input) = 0;
  virtual void write(Output output, bool high) = 0;
  virtual int16_t count(Meter meter) = 0;
  virtual void startBacklight(int percent) = 0;
  virtual void setBacklight(int percent) { startBacklight(percent); }
  virtual void log(const char* message) = 0;
 protected:
  ~Hal() = default;
};

}  // namespace pumpomat
