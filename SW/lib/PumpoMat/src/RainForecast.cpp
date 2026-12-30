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
  const auto status=coverage(policy,nowUtc,startUtc);
  if (status!=ForecastResult::Status::Ready) return {status,0};
  const auto stop=startUtc+policy.hours*hour;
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
  return {status,(weighted+hour/2)/hour};
}

ForecastResult::Status RainForecast::coverage(const ForecastPolicy& policy,int64_t nowUtc,int64_t startUtc) const {
  using Status=ForecastResult::Status;
  if (!policy.enabled) return Status::Disabled;
  if (!policy.valid()) return Status::InvalidPolicy;
  const auto duration=policy.hours*hour;
  if (nowUtc<=0 || startUtc<nowUtc || startUtc>INT64_MAX-duration || fetched>nowUtc)
    return Status::InvalidClock;
  if (invalid) return Status::InvalidData;
  if (!count || fetched<=0) return Status::Missing;
  if (nowUtc-fetched>ForecastPolicy::maxAgeHours*hour) return Status::Stale;
  const auto stop=startUtc+duration;
  // append guarantees a regular grid. Never use a partial response as a dry forecast.
  if (startUtc<firstEnd-hour || stop-firstEnd>hour*(count-1)) return Status::Incomplete;
  return Status::Ready;
}

ForecastResult::Status RainForecast::chart(const ForecastPolicy& policy,int64_t now,ForecastChart& out) const {
  const auto status=coverage(policy,now,now);
  if (status!=ForecastResult::Status::Ready) return status;
  out.ageMinutes=unsigned((now-fetched)/60);
  out.count=policy.hours/ForecastChart::hours;
  uint64_t total=0;
  auto cursor=now;
  unsigned i=unsigned((now-(firstEnd-hour))/hour);
  for (unsigned b=0;b<out.count;++b) {
    const auto stop=cursor+ForecastChart::hours*hour;
    uint64_t all=0,eligible=0;
    unsigned peak=0;
    while (cursor<stop) {
      const auto end=firstEnd+i*hour;
      const auto until=end<stop ? end : stop;
      const auto amount=uint64_t(depth[i])*(until-cursor);
      all+=amount;
      if (pop[i]>=policy.minimumPop) eligible+=amount;
      if (pop[i]>peak) peak=pop[i];
      cursor=until;
      if (cursor==end) ++i; // A split hour contributes to both adjacent blocks.
    }
    total+=all;
    out.blocks[b]={(all+hour/2)/hour,(eligible+hour/2)/hour,peak};
  }
  out.totalUm=(total+hour/2)/hour;
  return status;
}
}
