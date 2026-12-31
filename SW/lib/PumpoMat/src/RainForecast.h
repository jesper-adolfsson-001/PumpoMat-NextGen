#pragma once
#include <stdint.h>
#include <string.h>
#include "LocalZone.h"

namespace pumpomat {

struct ForecastUi {
  const char* state="Off";
  int64_t updated=0;
  bool refresh=false;
};

struct ForecastPolicy {
  bool enabled=false;
  unsigned hours=48,minimumPop=30;
  static constexpr unsigned maxHours=96, maxAgeHours=6;
  bool valid() const {
    return hours>=6 && hours<=maxHours && hours%6==0 &&
           minimumPop<=100 && minimumPop%5==0;
  }
};

// Fixed-width settings for the ESP32 record. Zero is a valid coordinate.
struct WeatherSettings {
  static constexpr int32_t unset=INT32_MIN;
  int32_t latitude=unset,longitude=unset; // Signed millionths of a degree.
  uint32_t enabled=0,hours=48,minimumPop=30;
  enum Mode : uint32_t { Legacy, Manual, Automatic, Pending };
  uint32_t zoneMode=Legacy;
  char zone[40]={};
  bool automatic() const { return zoneMode==Automatic || zoneMode==Pending; }
  void manual() {
    if (!zone[0]) strcpy(zone,"Europe/Stockholm");
    zoneMode=Manual;
  }
  void locate() {
    if (enabled && located()) zoneMode=Pending;
    else manual();
  }
  void setEnabled(bool on) {
    enabled=on;
    if (!on && automatic()) manual();
  }
  ForecastPolicy policy() const {
    ForecastPolicy p;
    p.enabled=enabled==1;
    p.hours=hours;
    p.minimumPop=minimumPop;
    return p;
  }
  bool located() const {
    return latitude>=-90000000 && latitude<=90000000 &&
           longitude>=-180000000 && longitude<=180000000;
  }
  bool valid() const {
    return zoneMode<=Pending && !zone[39] && (zone[0] ? LocalZone::find(zone)!=0 : zoneMode!=Manual) &&
           (!automatic() || (enabled && located())) && enabled<=1 && policy().valid() &&
           (located() || (!enabled && latitude==unset && longitude==unset));
  }
  bool operator!=(const WeatherSettings& other) const {
    return zoneMode!=other.zoneMode || strcmp(zone,other.zone) || enabled!=other.enabled || hours!=other.hours || minimumPop!=other.minimumPop ||
           latitude!=other.latitude || longitude!=other.longitude;
  }
};

struct ForecastResult {
  enum class Status { Disabled, InvalidPolicy, InvalidClock, Missing, InvalidData,
                      Stale, Incomplete, Ready };
  Status status;
  uint64_t rainUm; // 1000 micrometres per mm. Only meaningful when ready.
  bool ready() const { return status==Status::Ready; }
};

// Transient chart data, built only when drawing the forecast.
struct ForecastChart {
  static constexpr unsigned hours=6,capacity=ForecastPolicy::maxHours/hours;
  struct Block {
    uint64_t totalUm,eligibleUm;
    unsigned peakPop;
  };
  Block blocks[capacity];
  uint64_t totalUm;
  unsigned count,ageMinutes;
};

// One immutable-at-use snapshot for one location. Build a replacement separately.
// All timestamps are UTC seconds. Open-Meteo labels an hour by its end.
class RainForecast {
 public:
  // Current hour boundary, up to 6 h of cache age, and a final partial hour.
  static constexpr unsigned capacity=ForecastPolicy::maxHours+ForecastPolicy::maxAgeHours+2;
  explicit RainForecast(int64_t fetchedUtc=0) : fetched(fetchedUtc) {}
  unsigned locationZone() const { return zoneId; }
  void setZone(int offsetMinutes,const char* name);
  bool hasZone() const { return offset!=INT16_MIN; }
  int64_t localTime(int64_t instant) const {
    return instant+(hasZone() ? offset*60 : 0)+(transition && instant>=transition ? shift*60 : 0);
  }
  bool append(int64_t endUtc,int32_t rainUm,int32_t showersUm,int popPercent);
  // For Home and dispatch use startUtc=nowUtc. A preview may start later.
  ForecastResult evaluate(const ForecastPolicy&,int64_t nowUtc,int64_t startUtc) const;
  ForecastResult::Status chart(const ForecastPolicy&,int64_t nowUtc,ForecastChart&) const;
 private:
  ForecastResult::Status coverage(const ForecastPolicy&,int64_t nowUtc,int64_t startUtc) const;
  int64_t fetched,firstEnd=0,transition=0;
  int16_t offset=INT16_MIN,shift=0;
  unsigned count=0;
  uint16_t zoneId=0;
  bool invalid=false;
  uint32_t depth[capacity]={};
  uint8_t pop[capacity]={};
};
}
