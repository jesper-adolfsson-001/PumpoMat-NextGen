#include "ForecastMetrics.h"
#include "Dashboard.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint16_t navy=0x0864,lime=0xbfc6,aqua=0x35ff,white=0xffff;
constexpr uint16_t muted=0xa617,blue=0x0311,amber=0xfd60;

void homeLogo(Display& d) {
  // Sprinkl at the TFT's native resolution. Only the p descends below the baseline.
  static constexpr const char word[][55]={
    "..#####..  ........  .....  ##  ........  ##......  ##",
    ".#######.  ........  .....  ##  ........  ##......  ##",
    "##.....##  ........  .....  ..  ........  ##......  ##",
    "##.......  ##.####.  ##.##  ##  ##.####.  ##....##  ##",
    ".####....  ########  #####  ##  ########  ##...##.  ##",
    "..#####..  ##....##  ###..  ##  ##....##  ##..##..  ##",
    ".....###.  ##....##  ##...  ##  ##....##  ##.##...  ##",
    ".......##  ##....##  ##...  ##  ##....##  ######..  ##",
    "##.....##  ##....##  ##...  ##  ##....##  ###.##..  ##",
    ".#######.  ########  ##...  ##  ##....##  ##...##.  ##",
    "..#####..  ##.####.  ##...  ##  ##....##  ##....##  ##",
    ".........  ##......  .....  ..  ........  ........  ..",
    ".........  ##......  .....  ..  ........  ........  ..",
    ".........  ##......  .....  ..  ........  ........  .."
  };
  constexpr int baseline=14;
  int y=baseline-10;
  for (const auto& row : word) {
    for (int x=0;row[x];++x)
      if (row[x]=='#') d.drawPixel(5+x,y,lime);
    ++y;
  }
  constexpr int cx=65, radius=4, cy=baseline-radius;
  d.fillTriangle(cx,cy-8,cx-radius,cy,cx+radius,cy,aqua);
  d.fillCircle(cx,cy,radius,aqua);
  d.drawFastVLine(cx-2,cy-1,2,0xdfff);
}

void tapIcon(Display& d,uint16_t color,bool flowing,unsigned frame) {
  // Wall flange, valve body, cross handle and turned-down spout.
  d.fillRect(70,31,2,8,color);
  d.fillRect(72,33,10,4,color);
  d.fillCircle(76,35,3,color);
  d.fillRect(75,29,2,4,color);
  d.fillRect(72,27,8,2,color);
  d.fillRoundRect(79,33,6,6,2,color);
  d.fillRect(79,37,2,2,0);
  d.drawFastHLine(80,39,6,color);
  if (flowing) {
    const int y=40+int(frame%3);
    d.drawFastVLine(82,y,2,white);
    d.drawPixel(83,y+1,aqua);
  }
}

void pumpIcon(Display& d,uint16_t color,bool flowing,unsigned frame) {
  // A centrifugal pump with inlet, tangential discharge and mounting foot.
  d.fillRect(70,49,5,4,color);
  d.drawFastVLine(69,48,6,color);
  d.fillRect(77,45,8,3,color);
  d.drawFastVLine(85,44,5,color);
  d.fillCircle(77,51,6,color);
  d.fillCircle(77,51,4,navy);
  d.fillRect(72,57,11,2,color);
  const uint16_t rotor=flowing ? white : color;
  // Rotate the four blades in 22.5 degree steps.
  static const int dx[]={3,3,2,1},dy[]={0,1,2,3};
  const unsigned phase=flowing ? frame%4 : 0;
  int x=dx[phase],y=dy[phase];
  for (int i=0;i<4;++i) {
    d.drawLine(77,51,77+x,51+y,rotor);
    // A swept tip keeps the stationary impeller distinct from a plus sign.
    d.drawPixel(77+x-y/2,51+y+x/2,rotor);
    const int nextX=-y;
    y=x;
    x=nextX;
  }
}

}

// Keep weekday, time and amount aligned. Compress only the unit spacing.
void Dashboard::scheduleLine(char* line,int y,uint16_t color) {
  if (!strchr(line,'/')) { text(3,y,line,color); return; }
  // Three fixed fields ("Lst Mon 05:00 ") and four spaces within the amount.
  const int glyphs=int(strlen(line))-14-4;
  const int gap=(158-80-glyphs*6)/4;
  int x=2,field=0;
  for (char* part=line;part;) {
    char* end=strchr(part,' ');
    if (end) *end=0;
    text(x,y,part,color);
    x+=6*int(strlen(part))+(field<2 ? 3 : field==2 ? 6 : gap);
    ++field;
    part=end ? end+1 : nullptr;
  }
}

void Dashboard::nextWatering(const Controls& c,const Schedule& schedule,const DosePreview& dose,bool draft,unsigned pressed) {
#ifdef PUMPOMAT_SIL
  ForecastFrameTimer timer;
#endif
  const auto& cfg=c.flow.settings;
  using Reason=ScheduledDose::Outcome;
  keys("Back","",draft ? "" : "Home",pressed);
  if (!dose.day || dose.outcome==Reason::Invalid) {
    text(6,34,!cfg.weekly.enabled ? "Weekly watering is off" :
         schedule.minute<0 ? "Waiting for local time" : "Check weekly settings",white);
    text(6,55,draft ? "Save edits to update" : !cfg.weekly.enabled ?
         "Setup > Weekly watering" : "No forecast available",muted);
    return;
  }
  char line[32];
  snprintf(line,sizeof(line),"%s %02u:%02u",Schedule::name(dose.day),dose.minute/60,dose.minute%60);
  text(5,22,line,aqua);
  const bool weather=cfg.weather.enabled;
  if (weather) text(62,22,draft ? "Saved" : cfg.timedWeekly() ? "Timed" : "Meter",muted);
  else text(70,22,draft ? "Saved plan" : cfg.timedWeekly() ? "Timed" : "Metered",muted);
  // Show both units from the same unrounded quantity. Small positive values
  // must remain distinguishable from a zero deduction or zero delivery.
  auto amount=[&](int end,int y,uint64_t value,uint16_t color,uint16_t bg) {
    const auto hundredths=(value+5000)/10000;
    if (value && !hundredths) strcpy(line,"<0.01");
    else if (hundredths%100) snprintf(line,sizeof(line),"%u.%02u",unsigned(hundredths/100),unsigned(hundredths%100));
    else snprintf(line,sizeof(line),"%u",unsigned(hundredths/100));
    text(end-6*int(strlen(line)),y,line,color,bg);
  };
  auto row=[&](int y,const char* label,uint64_t ul,uint16_t color,uint16_t bg=0) {
    if (bg) d.fillRect(2,y-2,156,weather ? 10 : 13,bg);
    text(5,y,label,color,bg);
    amount(102,y,ul,color,bg);
    amount(155,y,cfg.rain.depthNm(ul),color,bg);
  };
  if (weather) {
    // Seven rows fit above the status line. Keep forecast deferral separate
    // from the extra carry caused by minimum delivery or the run limit.
    text(96,22,"L",muted);
    text(143,22,"mm",muted);
    const auto reason=dose.outcome;
    const auto extra=dose.carryUl-dose.forecastUl;
    const bool limited=reason==Reason::Limited;
    const bool deferred=reason==Reason::Deferred;
    const char* label=limited ? "Limited" : reason==Reason::Covered ? "Covered" :
                      deferred ? "Deferred" : "Deliver";
    row(32,"Target",uint64_t(dose.nominalLitres)*1000000,white);
    row(42,"+ Debt",dose.debtUl,amber);
    row(52,cfg.weekly.rain ? "- Credit" : "Rain off",dose.savedUl,lime);
    if (schedule.nextRain.ready() && cfg.weekly.rain) row(62,"- Fcst",dose.forecastUl,aqua);
    else {
      text(5,62,"- Fcst",muted);
      text(90,62,"--",muted);
      text(143,62,"--",muted);
    }
    row(72,label,uint64_t(dose.requestLitres)*1000000,limited || deferred ? amber : white,navy);
    row(82,"Carry",dose.carryUl,dose.carryUl ? amber : muted);
    if (extra) row(92,limited ? "  Limit" : "  Min",extra,amber);
    else if (dose.forecastUl && dose.debtUl>dose.savedUl) text(5,92,"Old debt protected",amber);
    const auto status=schedule.nextRain.status;
    const char* state=!cfg.weekly.rain ? "Rain off" :
        status==ForecastResult::Status::Incomplete ? "No coverage" :
        status==ForecastResult::Status::Stale ? "Stale" :
        status==ForecastResult::Status::InvalidClock ? "No start" :
        provider ? provider->state : "Unavailable";
    if (provider && provider->updated) {
      const auto m=unsigned(provider->updated/60%1440);
      snprintf(line,sizeof(line),"%s %02u:%02u UTC",state,m/60,m%60);
    } else snprintf(line,sizeof(line),"%s",state);
    text(5,102,line,schedule.nextRain.ready() ? muted : amber);
    return;
  }
  text(96,35,"L",muted);
  text(143,35,"mm",muted);
  d.drawFastHLine(4,44,152,0x29c8);
  row(48,"Target",uint64_t(dose.nominalLitres)*1000000,white);
  row(60,"+ Debt",dose.debtUl,amber);
  row(72,cfg.weekly.rain ? "- Rain" : "Rain off",dose.savedUl,lime);
  const auto reason=dose.outcome;
  const char* label=reason==Reason::Deferred ? "Deferred" : reason==Reason::Covered ? "Covered" :
                    reason==Reason::Limited ? "Limited" : "Deliver";
  row(86,label,uint64_t(dose.requestLitres)*1000000,
      reason==Reason::Deferred || reason==Reason::Limited ? amber : aqua,navy);
  row(101,"Carry",dose.carryUl,dose.carryUl ? amber : muted);
}

void Dashboard::home(const Controls& c,const Watering& job,bool testing,unsigned pressed,const Schedule& schedule,const DosePreview& dose,uint32_t now,bool full) {
#ifdef PUMPOMAT_SIL
  ForecastFrameTimer timer;
#endif
  const int minute=schedule.minute;
  char line[40];
  if (full) {
    d.fillScreen(0);
    d.fillRect(0,0,160,20,navy);
    homeLogo(d);
    if (minute>=0) snprintf(line,sizeof(line),"%s %02d:%02d",Schedule::name(schedule.today),minute/60,minute%60);
    else snprintf(line,sizeof(line),"--- --:--");
    text(81,6,line,white,navy);
    if (c.draining()) keys("","STOP","",pressed);
    else if (testing) keys("","STOP","Dev.Mode",pressed);
    else if (job.active()) keys("Water","STOP","",pressed);
    else keys("Water","Setup","Stats.",pressed);
  }

  d.fillRect(0,26,160,51,0);
  const int pct=c.level.percent();
  const bool floatsValid=c.field && (c.low || c.high);
  const unsigned frame=now/150;
  d.drawRoundRect(12,27,55,49,6,muted);
  constexpr int highY=34,lowY=68,span=lowY-highY;
  const int depth=pct<0 ? 0 : (pct*span+50)/100;
  if (pct<0 && c.field && c.low && c.high) {
    // Both floats bracket the water. A slope avoids implying a measured level.
    d.fillTriangle(15,highY,15,lowY,63,lowY,blue);
    d.drawLine(15,highY,63,lowY,aqua);
  } else if (depth) {
    // A single moving ripple stays inside the vessel and disappears at full.
    static const int wave[]={0,1,1,1,0,-1,-1,-1};
    for (int x=15;x<=63;++x) {
      const int h=depth+(depth>1 && depth<span ? wave[((x-15)/4+frame)%8] : 0);
      d.drawFastVLine(x,lowY-h,h+1,blue);
      d.drawPixel(x,lowY-h,aqua);
    }
  }
  for (int i=0;i<2;++i) {
    const int y=i ? lowY : highY;
    // HighOk opens at full, LowOk closes when the lower float is wet.
    const bool wet=i ? c.low : !c.high;
    d.drawFastHLine(9,y,4,muted);
    d.fillCircle(5,y,4,!floatsValid ? amber : wet ? 0x07e0 : muted);
    if (!wet || !floatsValid) d.fillCircle(5,y,2,0);
  }
  if (pct<0) snprintf(line,sizeof(line),"--%%");
  else snprintf(line,sizeof(line),"%d%%",pct);
  const bool compact=pct==100;
  const int x=compact ? 15 : pct<0 ? 21 : pct>=10 ? 16 : 22;
  const int baseline=compact ? 57 : 59;
  if (compact) d.compactFont(true);
  else d.introFont(true);
  // Keep a dark outline between the numerals and the moving waterline.
  text(x-1,baseline,line,navy);
  text(x+1,baseline,line,navy);
  text(x,baseline-1,line,navy);
  text(x,baseline+1,line,navy);
  text(x,baseline,line,white);
  if (compact) d.compactFont(false);
  else d.introFont(false);

  for (int i=0;i<2;++i) {
    const auto& channel=i ? c.flow.outlet : c.flow.inlet;
    const bool meter=i ? c.flow.settings.outlet : c.flow.settings.inlet;
    const bool commanded=i ? c.pump.command : c.valve.command;
    const auto rate=meter ? channel.tenthsPerMinute : commanded ?
        600000u/(i ? c.flow.settings.timing.drain : c.flow.settings.timing.fill) : 0;
    const bool moving=meter ? channel.flowing : commanded;
    const int y=i ? 48 : 32;
    const uint16_t color=meter ? aqua : amber;
    if (i) pumpIcon(d,color,moving,frame);
    else tapIcon(d,color,moving,frame);
    if (!meter) text(87,y,"~",amber);
    // Allow ten 6-pixel cells for the rate and unit.
    if (rate<1000) snprintf(line,sizeof(line),"%u.%u L/min",rate/10,rate%10);
    else if (rate<10000) snprintf(line,sizeof(line),"%u.%uL/min",rate/10,rate%10);
    else snprintf(line,sizeof(line),"%u L/m",rate/10);
    text(94,y,line,moving ? white : muted);
  }

  // Small cloud and raindrops aligned with the flow icons.
  d.fillCircle(73,66,2,white);
  d.fillCircle(77,64,3,white);
  d.fillCircle(81,66,2,white);
  d.fillRect(73,65,9,4,white);
  for (int drop=73;drop<=81;drop+=4) d.drawLine(drop,70,drop-1,72,aqua);

  if (!c.flow.settings.weather.enabled) {
    formatRain(line,sizeof(line),c);
    text(94,64,line,lime);
  } else {
    const auto credit=rainTenths(c);
    const auto& rain=schedule.homeRain;
    const auto tenths=(rain.rainUm+50)/100;
    char predicted[8];
    if (!rain.ready()) strcpy(predicted,"--");
    else if (tenths>9999) strcpy(predicted,">999");
    else if (rain.rainUm && !tenths) strcpy(predicted,"<0.1");
    else snprintf(predicted,sizeof(predicted),"%u.%u",unsigned(tenths/10),unsigned(tenths%10));
    snprintf(line,sizeof(line),"%u.%u",credit/10,credit%10);
    const int left=int(strlen(line)),right=int(strlen(predicted));
    // Center between the cloud and the screen edge. For wider readings,
    // keep the unit on screen by expanding left into the cloud's space.
    const int width=6*(left+right+4);
    const int x=width>72 ? 158-width : 86+(72-width)/2;
    if (x<85) d.fillRect(68,60,92,15,0);
    text(x,64,line,lime);
    text(x+6*left,64,"/",muted);
    text(x+6*(left+1),64,predicted,rain.ready() ? aqua : amber);
    text(x+6*(left+right+2),64,"mm",white);
  }
  const bool rows=full || c.draining() || job.active() || c.flow.settings.weekly.enabled;
  if (rows) {
    d.fillRect(0,78,160,34,0);
    if (c.draining()) {
      const auto& cfg=c.flow.settings;
      if (cfg.outlet) snprintf(line,sizeof(line),"Pump-out %u.%u / %u L",
        unsigned(c.drainedPulses()/cfg.outletPpl),
        unsigned(c.drainedPulses()%cfg.outletPpl)*10/cfg.outletPpl,cfg.rainLitres);
      else snprintf(line,sizeof(line),"Pump-out  %u s left",c.remaining(now));
      text(5,83,line,aqua);
    } else if (testing) {
      snprintf(line,sizeof(line),"Dev.Mode V:%s P:%s",c.valve.command ? "ON" : "off",
               c.pump.command ? "ON" : "off");
      text(5,83,line,amber);
    } else if (job.active()) {
      snprintf(line,sizeof(line),"%s %u.%u / %u L",job.state==Watering::State::Refilling ? "Refill" :
               job.state==Watering::State::Preparing ? "Prepare" :
               job.state==Watering::State::Stopping ? "Checking" :
               job.timed ? "Timed" : job.scheduled ? "Weekly" : "Water",job.deliveredMl/1000,job.deliveredMl/100%10,job.target);
      text(5,83,line,aqua);
    } else if (wifi && wifi->available && wifi->state==WifiState::Unconfigured &&
               !schedule.last.day && !c.flow.settings.weekly.enabled) {
      text(5,83,"Offline  Setup > Wi-Fi",aqua);
    } else {
      schedule.describe(line,sizeof(line),c.flow.settings,nullptr);
      scheduleLine(line,83,muted);
    }
    schedule.describe(line,sizeof(line),c.flow.settings,&dose);
    scheduleLine(line,99,white);
  }
  if (!full) d.present(0,26,160,rows ? 86 : 51);
}
}
