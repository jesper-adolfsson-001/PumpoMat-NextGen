#pragma once
#include <stdint.h>
#include <stddef.h>

namespace pumpomat {
struct Weekly;
struct WeatherSettings;
struct Network;

// Eight local midnights delimit the seven completed days. Open-Meteo
// timestamps each hourly depth at the END of its accumulation interval.
struct Et0Window {
  uint32_t today=0;
  int64_t boundary[8]={};
  static constexpr unsigned maxHours=176;
  bool prepare(const Network&);
  int64_t first() const { return (boundary[0]/3600+1)*3600; }
  int64_t last() const { return (boundary[7]+3599)/3600*3600; }
  unsigned hours() const { return unsigned((last()-first())/3600+1); }
  bool query(char* out,size_t size,int32_t latitude,int32_t longitude) const;
};

struct Et0Policy {
  enum Mode : uint8_t { Manual, Automatic };
  Mode mode=Manual;
  uint8_t factorPercent=80;
  uint16_t maximum10=350; // Tenths of a millimetre, like Weekly::target in depth mode.
  bool valid() const;
  bool available(const Weekly&,const WeatherSettings&) const;
  bool operator!=(const Et0Policy& other) const {
    return mode!=other.mode || factorPercent!=other.factorPercent || maximum10!=other.maximum10;
  }
};

// Oldest first. A zero depth is a valid observation. Day zero means missing.
struct Et0Week {
  struct Sample {
    uint32_t day=0; // Controller-local calendar day, as used by Schedule.
    uint16_t depth100=0;
  };
  Sample days[7];
  bool complete(uint32_t today) const;
};

struct Et0Target {
  enum Source { Manual, Fallback, Calculated };
  Source source;
  unsigned target; // Same units as the input Weekly. Only depth targets can change.
  uint32_t total100;
  bool capped;
};

Et0Target weeklyEt0(const Weekly&,const WeatherSettings&,const Et0Policy&,
                    uint32_t today,const Et0Week&);
}
