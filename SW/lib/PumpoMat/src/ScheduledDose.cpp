#include "ScheduledDose.h"
#include "Weekly.h"
#include "Watering.h"

namespace pumpomat {
ScheduledDose planDose(const MeterSettings& cfg,uint32_t day,const WateringBalance& before,
                       unsigned minimum10,uint64_t forecastUm,uint32_t today,const Et0Week& observations) {
  constexpr uint64_t litre=1000000;
  using Outcome=ScheduledDose::Outcome;
  ScheduledDose dose;
  dose.after=before;
  dose.debtInUl=before.debtUl;
  auto weekly=cfg.weekly;
  if (!day || !cfg.rain.waterArea10 || cfg.rain.waterArea10>RainPolicy::maxArea10 ||
      minimum10>40 || minimum10%2 || cfg.weeklyError()) return dose;
  const auto weekday=Schedule::weekday(day);
  if (!weekly.enabled || !(weekly.days&(1u<<weekday))) {
    dose.outcome=Outcome::NotScheduled;
    return dose;
  }
  // Preview uses the latest completed week available today, even for a future
  // start. Dispatch evaluates again with the week available at that minute.
  weekly.target=weeklyEt0(weekly,cfg.weather,cfg.et0,today,observations).target;
  dose.nominalLitres=weekly.dose(weekday,cfg.rain.waterArea10);
  const auto nominalUl=dose.nominalLitres*litre;
  if (before.debtUl>UINT64_MAX-nominalUl) return dose;
  const auto demand=nominalUl+before.debtUl;
  if (!demand) {
    dose.outcome=Outcome::NoDemand;
    return dose;
  }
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
  const auto minimum=cfg.rain.volumeUl(minimum10*100000u);
  dose.after.debtUl=0;
  if (!remaining) {
    dose.outcome=Outcome::Covered;
    return dose;
  }
  if (remaining<minimum) {
    dose.outcome=Outcome::Deferred;
    dose.after.debtUl=remaining;
    return dose;
  }
  if (weekly.rain && forecastUm) {
    // Real credit settles old debt first. Protect any unpaid debt, increasing
    // the request to the minimum if the forecast would strand a small balance.
    const auto oldDebt=before.debtUl>dose.savedUl ? before.debtUl-dose.savedUl : 0;
    const auto floor=oldDebt && oldDebt<minimum ? minimum : oldDebt;
    const auto eligible=remaining-floor;
    const uint64_t ulPerUm=uint64_t(cfg.rain.waterArea10)*100;
    dose.forecastUl=forecastUm>eligible/ulPerUm ? eligible : forecastUm*ulPerUm;
  }
  const auto proposed=remaining-dose.forecastUl;
  if (!proposed || proposed<minimum) {
    dose.outcome=Outcome::Deferred;
    dose.after.debtUl=remaining; // Includes any additional minimum-dose carry.
    return dose;
  }
  unsigned limit=cfg.runLimit;
  if (cfg.timedWeekly()) {
    const auto timedLimit=Watering::maxDuration/cfg.timing.drain;
    if (timedLimit<limit) limit=timedLimit;
  }
  if (proposed>limit*litre) {
    dose.outcome=Outcome::Limited;
    dose.requestLitres=limit;
    dose.after.debtUl=remaining-limit*litre;
  } else {
    dose.outcome=Outcome::Deliver;
    dose.after.debtUl=dose.forecastUl;
    // Round once at the whole-litre command boundary. A positive dose
    // with deferral disabled still needs the controller's 1 L minimum.
    dose.requestLitres=unsigned((proposed+litre/2)/litre);
    if (!dose.requestLitres) dose.requestLitres=1;
  }
  return dose;
}
}
