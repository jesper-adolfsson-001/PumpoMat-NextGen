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
  auto& et=draft.et0;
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
    } else if (weekRow==WeekRow::Factor) {
      if (left && et.factorPercent>50) et.factorPercent-=5;
      if (right && et.factorPercent<120) et.factorPercent+=5;
    } else if (weekRow==WeekRow::Maximum) {
      auto& v=et.maximum10;
      v=left ? (v>step ? v-step : 1) : (v+step>9999 ? 9999 : v+step);
    } else {
      auto& value=w.target;
      const unsigned max=w.depth ? 9999u : 7*maxRunLitres;
      value=left ? (value>step ? value-step : 1) : (value+step>max ? max : value+step);
    }
    return false;
  }
  if (left) page=Page::Meters;
  else if (middle) {
    weekRow=(weekRow+1)%WeekRow::Count;
    if (weekRow==WeekRow::Factor && et.mode==Et0Policy::Manual) weekRow=WeekRow::Save;
  }
  else if (right) {
    switch (weekRow) {
      case WeekRow::Enable: w.enabled=!w.enabled; break;
      case WeekRow::Units: {
        const unsigned divisor=w.depth ? 100 : area;
        unsigned converted=(w.hundredths(area)+divisor/2)/divisor;
        const unsigned max=w.depth ? 7*maxRunLitres : 9999u;
        w.target=!converted ? 1 : converted>max ? max : converted;
        w.depth=!w.depth;
        draft.checkEt0Mode();
        break;
      }
      case WeekRow::Days: page=Page::Days; day=0; break;
      case WeekRow::Rain: w.rain=!w.rain; break;
      case WeekRow::Mode:
        if (et.available(w,draft.weather))
          et.mode=et.mode==Et0Policy::Manual ? Et0Policy::Automatic : Et0Policy::Manual;
        break;
      case WeekRow::Save: return !draft.weeklyError();
      default: page=Page::WeekValue; break;
    }
  }
  return false;
}

void Dashboard::weeklyPanel(const Navigation& nav,const Schedule& schedule,unsigned pressed) {
  const auto& w=nav.draft.weekly;
  const auto& et=nav.draft.et0;
  const bool automatic=et.mode==Et0Policy::Automatic;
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
    const bool factor=nav.weekRow==WeekRow::Factor,cap=nav.weekRow==WeekRow::Maximum;
    text(6,27,clock ? "Local start time" : factor ? "Lawn factor" : cap ? "ET0 maximum / week" :
         automatic ? "Fallback / week" : "Weekly target",white);
    d.fillRoundRect(4,42,152,19,3,teal);
    if (factor) snprintf(line,sizeof(line),"%u%%",unsigned(et.factorPercent));
    else if (cap) snprintf(line,sizeof(line),"%u.%u mm",et.maximum10/10,et.maximum10%10);
    else snprintf(line,sizeof(line),"%s",clock ? time : target);
    text(9,48,line,cyan,teal);
    if (factor) strcpy(line,"50-120% of 7-day ET0");
    else if (cap && area) {
      const unsigned limit=nav.draft.runLimit*w.count()*100/area;
      snprintf(line,sizeof(line),"Run limit: %u.%u mm/wk",limit/10,limit%10);
    }
    else if (clock) strcpy(line,"Hold for larger steps");
    else {
      const auto mm=(w.hundredths(area)+area/2)/area;
      snprintf(line,sizeof(line),"%u.%u mm over %u.%u m2",mm/10,mm%10,area/10,area%10);
    }
    text(6,76,line,muted);
    keys(clock ? "-1 min" : factor ? "-5%" : !w.depth ? "-1 L" : "-0.1 mm","Done",
         clock ? "+1 min" : factor ? "+5%" : !w.depth ? "+1 L" : "+0.1 mm",pressed);
  } else {
    const char* names[]={"Enabled","Units",automatic ? "Fallback/wk" : "Target/week","Days","Start",
                         "Rain credit","Target mode","Lawn factor","ET0 max/wk","Save watering"};
    const unsigned last=automatic ? WeekRow::Save : WeekRow::Mode+1;
    const unsigned selected=nav.weekRow==WeekRow::Save ? last : nav.weekRow;
    const unsigned first=selected>5 ? selected-5 : 0;
    for (unsigned row=first;row<=last && row<first+6;++row) {
      const unsigned i=row==last ? unsigned(WeekRow::Save) : row;
      const int y=19+11*(row-first);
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
        case WeekRow::Mode: strcpy(line,automatic ? "Auto ET0" : "Manual"); break;
        case WeekRow::Factor: snprintf(line,sizeof(line),"%u%%",unsigned(et.factorPercent)); break;
        case WeekRow::Maximum: snprintf(line,sizeof(line),"%u.%u mm",et.maximum10/10,et.maximum10%10); break;
        default: strcpy(line,invalid ? "Blocked" : nav.saveFailed ? "FAILED" : "");
      }
      text(155-6*int(strlen(line)),y+1,line,(i==WeekRow::Save || (i==WeekRow::Enable && nav.draft.timedWeekly())) ? amber : cyan,bg);
    }
    const bool locked=!et.available(w,nav.draft.weather);
    if (automatic) {
      const auto result=schedule.target(nav.draft);
      if (result.source==Et0Target::Calculated)
        snprintf(line,sizeof(line),"7d ET0 %u.%02u mm%s",result.total100/100,result.total100%100,result.capped ? " CAP" : "");
      else strcpy(line,"Fallback: no full week");
      text(5,89,line,result.source==Et0Target::Calculated ? cyan : amber);
      if (!invalid) {
        auto effective=w;
        effective.target=result.target;
        const auto day=schedule.next(w);
        if (day && w.enabled) snprintf(summary,sizeof(summary),"%u.%u mm/wk  Base %u L",
            result.target/10,result.target%10,effective.dose(Schedule::weekday(day),area));
        else snprintf(summary,sizeof(summary),"%u.%u mm/week",result.target/10,result.target%10);
      }
    } else if (locked) text(5,89,"ET0 needs mm + Open-Meteo",muted);
    else text(5,89,"Manual target",muted);
    const bool toggle=nav.weekRow==WeekRow::Mode || nav.weekRow==WeekRow::Enable || nav.weekRow==WeekRow::Units || nav.weekRow==WeekRow::Rain;
    keys("Back","Next",nav.weekRow==WeekRow::Save ? (invalid ? "" : "Save") : nav.weekRow==WeekRow::Mode && locked ? "" : toggle ? "Change" : "Edit",pressed);
  }
  text(5,102,summary,invalid ? amber : lime);
}
}
