#include "ScheduledDose.h"
#include "Weekly.h"
#include "Watering.h"

namespace pumpomat {
ScheduledDose planDose(const MeterSettings& cfg,uint32_t day,const WateringBalance& before,
                       unsigned minimum10) {
  constexpr uint64_t litre=1000000;
  using Outcome=ScheduledDose::Outcome;
  ScheduledDose dose;
  dose.after=before;
  dose.debtInUl=before.debtUl;
  const auto& weekly=cfg.weekly;
  if (!day || !cfg.rain.waterArea10 || cfg.rain.waterArea10>RainPolicy::maxArea10 ||
      minimum10>40 || minimum10%2 || cfg.weeklyError()) return dose;
  dose.nominalLitres=weekly.dose(Schedule::weekday(day),cfg.rain.waterArea10);
  if (!weekly.enabled || !dose.nominalLitres) {
    dose.outcome=Outcome::NotScheduled;
    return dose;
  }
  const auto nominalUl=dose.nominalLitres*litre;
  if (before.debtUl>UINT64_MAX-nominalUl) return dose;
  const auto demand=nominalUl+before.debtUl;
  auto& credit=dose.after.credit;
  credit.advance(day);
  if (weekly.rain) {
    const auto available=cfg.rain.volumeUl(credit.depthNm());
    dose.savedUl=available<demand ? available : demand;
    // Only convert the bounded deduction back to depth. Keep unused dates intact.
    if (dose.savedUl) {
      const auto depth=dose.savedUl==available ? credit.depthNm() : cfg.rain.depthNm(dose.savedUl);
      dose.spentNm=credit.consume(day,depth);
    }
  }
  const auto remaining=demand-dose.savedUl;
  dose.after.debtUl=0;
  if (!remaining) {
    dose.outcome=Outcome::Covered;
  } else if (remaining<cfg.rain.volumeUl(minimum10*100000u)) {
    dose.outcome=Outcome::Deferred;
    dose.after.debtUl=remaining;
  } else {
    unsigned limit=cfg.runLimit;
    if (cfg.timedWeekly()) {
      const auto timedLimit=Watering::maxDuration/cfg.timing.drain;
      if (timedLimit<limit) limit=timedLimit;
    }
    if (remaining>limit*litre) {
      dose.outcome=Outcome::Limited;
      dose.requestLitres=limit;
      dose.after.debtUl=remaining-limit*litre;
    } else {
      dose.outcome=Outcome::Deliver;
      // Round once at the whole-litre command boundary. A positive dose
      // with deferral disabled still needs the controller's 1 L minimum.
      dose.requestLitres=unsigned((remaining+litre/2)/litre);
      if (!dose.requestLitres) dose.requestLitres=1;
    }
  }
  return dose;
}
}
