#include "Et0.h"
#include "Hal.h"
#include "Network.h"
#include "Calendar.h"
#include <stdio.h>

namespace pumpomat {
bool Et0Window::prepare(const Network& clock) {
  const auto local=clock.localTime(clock.utc);
  if (clock.utc<=0 || local<8*86400LL || local>=4102444800LL) return false;
  today=uint32_t(local/86400);
  for (unsigned i=0;i<8;++i) {
    const auto midnight=int64_t(today-7+i)*86400;
    // Use the offset on each side of a clock change. Reject nonexistent
    // midnights rather than silently assigning hours to the wrong day.
    const auto before=clock.offsetAt(midnight-86400);
    const auto after=clock.offsetAt(midnight+86400);
    auto utc=midnight-(before>after ? before : after)*60;
    if (clock.localTime(utc)!=midnight) utc=midnight-(before<after ? before : after)*60;
    if (clock.localTime(utc)!=midnight || (i && utc<=boundary[i-1])) return false;
    boundary[i]=utc;
  }
  return hours()<=maxHours;
}

bool Et0Window::query(char* out,size_t size,int32_t latitude,int32_t longitude) const {
  if (today<=7 || hours()>maxHours) return false;
  auto stamp=[](char* text,int64_t utc) {
    const auto day=uint32_t(utc/86400);
    CalendarMonth month(day);
    return snprintf(text,17,"%04u-%02u-%02uT%02u:00",month.year,month.month,
                    day-month.first+1,unsigned(utc/3600%24))==16;
  };
  char start[17],end[17];
  if (!stamp(start,first()) || !stamp(end,last())) return false;
  const int used=snprintf(out,size,"latitude=%.6f&longitude=%.6f&hourly=et0_fao_evapotranspiration"
      "&timeformat=unixtime&timezone=GMT&precipitation_unit=mm&start_hour=%s&end_hour=%s",
      latitude/1e6,longitude/1e6,start,end);
  return used>0 && size_t(used)<size;
}

bool Et0Policy::valid() const {
  return (mode==Manual || mode==Automatic) && factorPercent>=50 && factorPercent<=120 &&
         factorPercent%5==0 && maximum10>0 && maximum10<=9999;
}

bool Et0Policy::available(const Weekly& weekly,const WeatherSettings& weather) const {
  return valid() && weekly.depth==1 && weather.enabled==1 && weather.valid();
}

bool Et0Week::complete(uint32_t today) const {
  if (today<=7) return false;
  uint32_t expected=today-7;
  for (const auto& sample:days) if (sample.day!=expected++) return false;
  return true;
}

Et0Target weeklyEt0(const Weekly& weekly,const WeatherSettings& weather,const Et0Policy& policy,
                    uint32_t today,const Et0Week& week) {
  if (policy.mode==Et0Policy::Manual) return {Et0Target::Manual,weekly.target,0,false};
  const Et0Target fallback={Et0Target::Fallback,weekly.target,0,false};
  if (!policy.available(weekly,weather) || !week.complete(today)) return fallback;

  uint32_t total=0;
  for (const auto& sample:week.days) total+=sample.depth100;
  // Seven uint16_t depths times at most 120 fit in uint32_t. Round once,
  // after scaling the entire week, to the schedule's 0.1 mm resolution.
  const unsigned adjusted=(total*policy.factorPercent+500)/1000;
  const bool capped=adjusted>policy.maximum10;
  return {Et0Target::Calculated,capped ? policy.maximum10 : adjusted,total,capped};
}
}
