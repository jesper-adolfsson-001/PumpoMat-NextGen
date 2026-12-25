#include "Dashboard.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint16_t white=0xffff,cyan=0x07ff,teal=0x032e,amber=0xfd60,lime=0xbfc6,muted=0xa617;

void preview(char* line,size_t size,const MeterSettings& cfg) {
  const auto& w=cfg.weekly;
  const auto limit=cfg.runLimit;
  const auto area=cfg.rain.waterArea10;
  const char* error=cfg.weeklyError();
  const auto peak=w.peak(area);
  if (!w.days || !limit) snprintf(line,size,"%s",error);
  else if (peak>limit) snprintf(line,size,"%u L > %u L max",peak,limit);
  else if (error) snprintf(line,size,"%s",error);
  else {
    const unsigned total=(w.hundredths(area)+50)/100;
    const unsigned n=w.count();
    if (total%n) snprintf(line,size,"%u L/wk  %u-%u L/run",total,total/n,total/n+1);
    else snprintf(line,size,"%u L/wk  %u L/run",total,total/n);
  }
}
}

bool Navigation::editWeek(unsigned edges,unsigned step) {
  const bool left=edges&1,middle=edges&2,right=edges&4;
  auto& w=draft.weekly;
  const auto area=draft.rain.waterArea10;
  saveFailed=false;
  if (page==Page::Days) {
    if (left) page=Page::Weekly;
    else if (middle) day=(day+1)%7;
    else if (right) w.days^=1u<<day;
    return false;
  }
  if (page==Page::WeekValue) {
    if (middle) page=Page::Weekly;
    else if (weekRow==WeekRow::Time) {
      const unsigned delta=step==1 ? 1 : step==10 ? 10 : 60;
      w.minute=(w.minute+(left ? 1440-delta : delta))%1440;
    } else {
      auto& value=w.target;
      const unsigned max=w.depth ? 9999u : 7*maxRunLitres;
      value=left ? (value>step ? value-step : 1) : (value+step>max ? max : value+step);
    }
    return false;
  }
  if (left) page=Page::Meters;
  else if (middle) weekRow=(weekRow+1)%WeekRow::Count;
  else if (right) {
    switch (weekRow) {
      case WeekRow::Enable: w.enabled=!w.enabled; break;
      case WeekRow::Units: {
        const unsigned divisor=w.depth ? 100 : area;
        unsigned converted=(w.hundredths(area)+divisor/2)/divisor;
        const unsigned max=w.depth ? 7*maxRunLitres : 9999u;
        w.target=!converted ? 1 : converted>max ? max : converted;
        w.depth=!w.depth;
        break;
      }
      case WeekRow::Days: page=Page::Days; day=0; break;
      case WeekRow::Rain: w.rain=!w.rain; break;
      case WeekRow::Save: return !draft.weeklyError();
      default: page=Page::WeekValue; break;
    }
  }
  return false;
}

void Dashboard::weeklyPanel(const Navigation& nav,unsigned pressed) {
  const auto& w=nav.draft.weekly;
  const unsigned area=nav.draft.rain.waterArea10;
  const bool invalid=nav.draft.weeklyError()!=nullptr;
  char line[48],summary[48],target[20],time[12];
  if (nav.page==Page::ConfirmTimed) {
    const auto& cfg=nav.draft;
    text(5,22,"Unattended watering",white);
    text(5,35,"NO BLOCKAGE DETECTION",amber);
    text(5,47,"Delivery is estimated",amber);
    snprintf(line,sizeof(line),"Tank %u.%03u L",cfg.usableMl/1000,cfg.usableMl%1000);
    text(5,61,line,cyan);
    snprintf(line,sizeof(line),"Fill %u.%03u s/L",cfg.timing.fill/1000,cfg.timing.fill%1000);
    text(5,73,line,cyan);
    snprintf(line,sizeof(line),"Drain %u.%03u s/L",cfg.timing.drain/1000,cfg.timing.drain%1000);
    text(5,85,line,cyan);
    text(5,99,nav.saveFailed ? "Save failed. Try again." : "Enable timed schedule?",white);
    keys("Cancel","Enable","",pressed);
    return;
  }
  preview(summary,sizeof(summary),nav.draft);
  if (w.depth) snprintf(target,sizeof(target),"%u.%u mm",w.target/10,w.target%10);
  else snprintf(target,sizeof(target),"%u L",w.target);
  snprintf(time,sizeof(time),"%02u:%02u",w.minute/60,w.minute%60);
  if (nav.page==Page::Days) {
    static const char* names[]={"Mo","Tu","We","Th","Fr","Sa","Su"};
    for (unsigned i=0;i<7;++i) {
      int x=4+22*i;
      const bool on=w.days&(1u<<i);
      d.fillRoundRect(x,33,19,27,3,on ? teal : 0x1082);
      text(x+4,38,names[i],on ? white : muted,on ? teal : 0x1082);
      if (on) d.fillCircle(x+9,53,3,lime);
      if (i==nav.day) d.drawRoundRect(x-1,32,21,29,3,cyan);
    }
    snprintf(line,sizeof(line),"%u days per week",w.count());
    text(6,74,line,white);
    keys("Done","Next","Toggle",pressed);
  } else if (nav.page==Page::WeekValue) {
    const bool clock=nav.weekRow==WeekRow::Time;
    text(6,27,clock ? "Local start time" : "Weekly target",white);
    d.fillRoundRect(4,42,152,19,3,teal);
    snprintf(line,sizeof(line),"%s",clock ? time : target);
    text(9,48,line,cyan,teal);
    if (clock) strcpy(line,"Hold for larger steps");
    else {
      const auto mm=(w.hundredths(area)+area/2)/area;
      snprintf(line,sizeof(line),"%u.%u mm over %u.%u m2",mm/10,mm%10,area/10,area%10);
    }
    text(6,76,line,muted);
    keys(clock ? "-1 min" : !w.depth ? "-1 L" : "-0.1 mm","Done",
         clock ? "+1 min" : !w.depth ? "+1 L" : "+0.1 mm",pressed);
  } else {
    const char* names[]={"Enabled","Units","Target/week","Days","Start","Rain credit","Save setup"};
    for (unsigned i=0;i<WeekRow::Count;++i) {
      const int y=19+11*i;
      const uint16_t bg=i==nav.weekRow ? teal : 0;
      d.fillRect(2,y,156,11,bg);
      text(5,y+1,names[i],white,bg);
      switch (i) {
        case WeekRow::Enable: strcpy(line,nav.draft.timedWeekly() ? "TIMED" : w.enabled ? "ON" : "OFF"); break;
        case WeekRow::Units: strcpy(line,w.depth ? "mm" : "L"); break;
        case WeekRow::Target: strcpy(line,target); break;
        case WeekRow::Days:
          for (unsigned j=0;j<7;++j) line[j]=(w.days&(1u<<j)) ? "MTWTFSS"[j] : '-';
          line[7]=0; break;
        case WeekRow::Time: strcpy(line,time); break;
        case WeekRow::Rain: strcpy(line,w.rain ? "ON" : "OFF"); break;
        default: strcpy(line,invalid ? "Blocked" : nav.saveFailed ? "FAILED" : "");
      }
      text(155-6*int(strlen(line)),y+1,line,(i==WeekRow::Save || (i==WeekRow::Enable && nav.draft.timedWeekly())) ? amber : cyan,bg);
    }
    const bool toggle=nav.weekRow==WeekRow::Enable || nav.weekRow==WeekRow::Units || nav.weekRow==WeekRow::Rain;
    keys("Back","Next",nav.weekRow==WeekRow::Save ? (invalid ? "" : "Save") : toggle ? "Change" : "Edit",pressed);
  }
  text(5,102,summary,invalid ? amber : lime);
}
}
