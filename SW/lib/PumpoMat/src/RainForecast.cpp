#include "ForecastMetrics.h"
#include "RainForecast.h"

namespace pumpomat {
namespace {
constexpr int64_t hour=3600;
}

bool RainForecast::append(int64_t endUtc,int32_t rainUm,int32_t showersUm,int popPercent) {
  // A rejected row invalidates this candidate, even if earlier rows covered the window.
  if (invalid || count>=capacity || endUtc<=0 || endUtc%hour ||
      (count && endUtc-firstEnd!=hour*count) ||
      rainUm<0 || showersUm<0 || popPercent<0 || popPercent>100) {
    invalid=true;
    return false;
  }
  if (!count) firstEnd=endUtc;
  depth[count]=uint32_t(rainUm)+uint32_t(showersUm);
  pop[count]=uint8_t(popPercent);
  ++count;
  return true;
}

ForecastResult RainForecast::evaluate(const ForecastPolicy& policy,int64_t nowUtc,int64_t startUtc) const {
#ifdef PUMPOMAT_SIL
  if (auto* metrics=ForecastMetrics::active()) ++metrics->evaluations;
#endif
  using Status=ForecastResult::Status;
  if (!policy.enabled) return {Status::Disabled,0};
  if (!policy.valid()) return {Status::InvalidPolicy,0};
  const auto duration=policy.hours*hour;
  if (nowUtc<=0 || startUtc<nowUtc || startUtc>INT64_MAX-duration || fetched>nowUtc)
    return {Status::InvalidClock,0};
  if (invalid) return {Status::InvalidData,0};
  if (!count || fetched<=0) return {Status::Missing,0};
  if (nowUtc-fetched>ForecastPolicy::maxAgeHours*hour) return {Status::Stale,0};
  const auto stop=startUtc+duration;
  // append guarantees a regular grid. Never use a partial response as a dry forecast.
  if (startUtc<firstEnd-hour || stop-firstEnd>hour*(count-1)) return {Status::Incomplete,0};
  uint64_t weighted=0;
  for (unsigned i=0;i<count;++i) {
    const auto end=firstEnd+hour*i;
    if (end<=startUtc || pop[i]<policy.minimumPop) continue;
    const auto begin=end-hour;
    if (begin>=stop) break;
    const auto seconds=(end<stop ? end : stop)-(begin>startUtc ? begin : startUtc);
    // Uniform rainfall within each hour. Round only after summing both edges.
    weighted+=uint64_t(depth[i])*seconds;
  }
  return {Status::Ready,(weighted+hour/2)/hour};
}
}
