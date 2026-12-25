#include "Alerts.h"
#include <stdio.h>

namespace pumpomat {
const char* alertId(Alert code) {
  static const char* const ids[]={
    "", "W01","W02","W03","W04","W05","W06","W07","W08","W09",
    "","","","","","","",
    "E01","E02","E03","E04","E05","E06","E07","E08","E09",
    "E10","E11","E12","E13","E14","E15"
  };
  return unsigned(code)<32 ? ids[unsigned(code)] : "";
}

void AlertEntry::formatTime(char* line,unsigned size) const {
  if (!local) {
    snprintf(line,size,"Boot + %uh %02um %02us",unsigned(uptime/3600),
             unsigned(uptime/60%60),unsigned(uptime%60));
    return;
  }
  // Avoid host timezone and time_t width differences on the two targets.
  unsigned days=local/86400,year=1970,month=0;
  auto leap=[](unsigned y){return y%4==0 && (y%100!=0 || y%400==0);};
  while (days>=365u+leap(year)) {
    days-=365u+leap(year);
    ++year;
  }
  const unsigned lengths[]={31,28u+leap(year),31,30,31,30,31,31,30,31,30,31};
  while (days>=lengths[month]) days-=lengths[month++];
  snprintf(line,size,"%04u-%02u-%02u %02u:%02u:%02u",year,month+1,days+1,
           unsigned(local/3600%24),unsigned(local/60%60),unsigned(local%60));
}

void AlertLog::restore(Hal& hal) {
  AlertSnapshot saved;
  hal.loadAlerts(saved);
  if (saved.version!=1 || saved.count>capacity) return;
  for (unsigned i=0;i<saved.count;++i) {
    const auto& e=saved.events[i];
    if (!*alertId(e.code)) continue;
    entries[count++]={e.code,e.uptime,false,e.local};
  }
  next=count%capacity;
  changes=count;
}

void AlertLog::checkpoint(Hal& hal,uint32_t now,bool force) {
  // One snapshot for a burst, then at most one attempt per 15 minutes.
  // Clearing a condition or viewing history never dirties flash.
  if (limited && now-lastAttempt>=900000u) limited=false;
  if (!dirty || (!force && (limited || now-firstPending<5000u))) return;
  AlertSnapshot saved;
  saved.count=count;
  for (unsigned i=0;i<count;++i) {
    const auto& e=at(count-1-i);
    saved.events[i]={e.code,e.uptime,e.local};
  }
  lastAttempt=now;
  limited=true;
  writeFailed=!hal.saveAlerts(saved);
  dirty=writeFailed;
}
}
