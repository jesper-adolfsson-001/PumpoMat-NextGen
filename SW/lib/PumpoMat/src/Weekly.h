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
  // Volatile views of the same snapshot, evaluated at two different instants.
  ForecastResult homeRain{ForecastResult::Status::Disabled,0};
  ForecastResult nextRain{ForecastResult::Status::Disabled,0};
  static unsigned weekday(unsigned day) { return (day+3)%7; } // Monday first
  static const char* name(unsigned day);
  bool due(const Weekly&) const;
  unsigned next(const Weekly&) const;
  DosePreview preview(const MeterSettings&,const WateringBalance&) const;
  void describe(char* line,unsigned size,bool upcoming,const MeterSettings&,const WateringBalance& balance) const;
};
}
