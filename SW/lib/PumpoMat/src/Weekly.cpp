#include "Weekly.h"
#include "Watering.h"
#include <stdio.h>

namespace pumpomat {
unsigned Weekly::count() const {
  unsigned n=0;
  for (unsigned i=0;i<7;++i) n+=(days>>i)&1;
  return n;
}

unsigned Weekly::hundredths(unsigned area10) const {
  return target*(depth ? area10 : 100u);
}

unsigned Weekly::peak(unsigned area10) const {
  const unsigned divisor=count()*100;
  return divisor ? (hundredths(area10)+divisor-1)/divisor : 0;
}

unsigned Weekly::dose(unsigned weekday,unsigned area10) const {
  if (weekday>=7 || !(days&(1u<<weekday))) return 0;
  const unsigned litres=(hundredths(area10)+50)/100;
  unsigned rank=0;
  for (unsigned i=0;i<weekday;++i) rank+=(days>>i)&1;
  const unsigned n=count();
  return litres/n+(rank<litres%n ? 1u : 0u);
}

const char* Weekly::invalid(unsigned area10,unsigned limit) const {
  if (enabled>1 || rain>1 || depth>1 || minute>=1440 || days>127 ||
      !limit || limit>maxRunLitres || !target || target>(depth ? 9999u : 7*maxRunLitres))
    return "Invalid weekly settings";
  if (!days) return "Select watering days";
  if (hundredths(area10)<count()*100) return "Minimum 1 L per run";
  if (peak(area10)>limit) return "Over run limit";
  return nullptr;
}

const char* MeterSettings::weeklyError() const {
  if (const auto error=weekly.invalid(rain.waterArea10,runLimit)) return error;
  if (timedWeekly()) {
    if (!usableMl || usableMl>maxUsableMl) return "Set usable tank";
    if (!timing.valid()) return "Set fill/drain timing";
    // The full dose must fit even with zero rain credit.
    if (uint64_t(weekly.peak(rain.waterArea10))*timing.drain>Watering::maxDuration)
      return "Over 30 min pump limit";
  }
  return nullptr;
}

bool Weekly::operator!=(const Weekly& w) const {
  return enabled!=w.enabled || depth!=w.depth || target!=w.target || days!=w.days ||
         minute!=w.minute || rain!=w.rain;
}

const char* Schedule::name(unsigned day) {
  static const char* names[]={"Mon","Tue","Wed","Thu","Fri","Sat","Sun"};
  return names[weekday(day)];
}

unsigned Schedule::discount(const Weekly& w,unsigned dose,uint64_t creditUl) {
  const unsigned available=w.rain ? unsigned((creditUl+500000)/1000000) : 0;
  return available<dose ? available : dose;
}

bool Schedule::due(const Weekly& w) const {
  return w.enabled && today>last.day && minute==int(w.minute) && (w.days&(1u<<weekday(today)));
}

unsigned Schedule::next(const Weekly& w) const {
  if (!w.enabled || minute<0) return 0;
  // A corrected clock may be weeks behind the most recent watering.
  uint64_t first=uint64_t(today)+(minute>=int(w.minute));
  if (first<=last.day) first=uint64_t(last.day)+1;
  for (uint64_t day=first;day<first+7 && day<=UINT32_MAX;++day) {
    if (w.days&(1u<<weekday(unsigned(day)))) return unsigned(day);
  }
  return 0;
}

void Schedule::describe(char* line,unsigned size,bool upcoming,const MeterSettings& cfg,uint64_t creditUl) const {
  const auto& w=cfg.weekly;
  const unsigned day=upcoming ? next(w) : last.day;
  if (!day) {
    if (!upcoming) snprintf(line,size,"Lst: --");
    else snprintf(line,size,"Nxt: %s",!w.enabled ? "--" : minute<0 ? "Waiting for time" : "Check clock");
    return;
  }
  const auto time=upcoming ? w.minute : last.minute;
  const bool estimated=!upcoming && last.outcome==Occurrence::Estimated;
  if (!upcoming && last.outcome!=Occurrence::Done && !estimated) {
    const char* result=last.outcome==Occurrence::Rain ? "Rain" :
        last.outcome==Occurrence::Missed ? "Skipped" : last.outcome==Occurrence::Failed ? "Blocked" : "Stopped";
    snprintf(line,size,"Lst: %s %02u:%02u %s",name(day),time/60,time%60,result);
    return;
  }
  unsigned ml=last.deliveredMl;
  if (upcoming) {
    const unsigned dose=w.dose(weekday(day),cfg.rain.waterArea10);
    ml=(dose-discount(w,dose,creditUl))*1000;
  }
  const unsigned area=!upcoming && last.area10 ? last.area10 : cfg.rain.waterArea10;
  const unsigned depth=unsigned((uint64_t(ml)+area/2)/area); // hundredths of a mm
  char mm[16];
  if (ml && !depth) snprintf(mm,sizeof(mm),"<0.01");
  else if (depth>=9995 || !(depth%100)) snprintf(mm,sizeof(mm),"%u",(depth+50)/100);
  else if (depth>=1000) snprintf(mm,sizeof(mm),"%u.%u",(depth+5)/100,(depth+5)/10%10);
  else snprintf(mm,sizeof(mm),"%u.%02u",depth/100,depth%100);
  snprintf(line,size,"%s %s %02u:%02u %u L / %s mm",upcoming ? "Nxt" : estimated ? "Est" : "Lst",
           name(day),time/60,time%60,(ml+500)/1000,mm);
}
}
