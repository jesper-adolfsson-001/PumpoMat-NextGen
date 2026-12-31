#pragma once
#include "ScheduledDose.h"

namespace pumpomat {
struct DosePreview {
  uint32_t day=0,minute=0,nominalLitres=0,requestLitres=0;
  uint64_t debtUl=0,savedUl=0,carryUl=0,forecastUl=0;
  ScheduledDose::Outcome outcome=ScheduledDose::Outcome::NotScheduled;
  const char* status() const;
};

struct Schedule {
  Occurrence last;
  unsigned today=0;
  int minute=-1;
  bool dirty=false;
  Et0Week et0;
  Et0Target target(const MeterSettings& cfg) const {
    return weeklyEt0(cfg.weekly,cfg.weather,cfg.et0,today,et0);
  }
  // Volatile views of the same snapshot, evaluated at two different instants.
  ForecastResult homeRain{ForecastResult::Status::Disabled,0};
  ForecastResult nextRain{ForecastResult::Status::Disabled,0};
  static unsigned hundredthsMm(unsigned ml,unsigned area10) {
    return area10 ? unsigned((uint64_t(ml)+area10/2)/area10) : 0;
  }
  static unsigned weekday(unsigned day) { return (day+3)%7; } // Monday first
  static const char* name(unsigned day);
  bool due(const Weekly&) const;
  unsigned next(const Weekly&) const;
  DosePreview preview(const MeterSettings&,const WateringBalance&) const;
  const char* lastStatus() const;
  void describe(char* line,unsigned size,const MeterSettings&,const DosePreview* upcoming) const;
};
}
