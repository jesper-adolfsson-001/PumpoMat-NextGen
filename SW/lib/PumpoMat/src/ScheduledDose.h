#pragma once
#include "DatedRainCredit.h"
#include "Hal.h"

namespace pumpomat {
struct WateringBalance {
  DatedRainCredit credit;
  uint64_t debtUl=0;
};

struct ScheduledDose {
  enum class Outcome { Invalid, NotScheduled, Covered, Deferred, Deliver, Limited, NoDemand };
  Outcome outcome=Outcome::Invalid;
  unsigned nominalLitres=0,requestLitres=0;
  uint64_t debtInUl=0,savedUl=0,forecastUl=0; // Forecast deferral is never a saving.
  uint32_t spentNm=0;
  WateringBalance after;
};

// Pure calculation for a local date. The caller checks the scheduled minute,
// interlocks and duplicate guard, and commits 'after' only on an accepted claim.
ScheduledDose planDose(const MeterSettings& cfg,uint32_t day,const WateringBalance& before,
                       unsigned minimum10=20,uint64_t forecastUm=0,
                       uint32_t today=0,const Et0Week& observations=Et0Week{});
}
