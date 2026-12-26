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

void Dashboard::home(const Controls& c,const Watering& job,bool testing,unsigned pressed,const Schedule& schedule,uint32_t now,bool full) {
  const int minute=schedule.minute;
  char line[40];
  if (full) {
    d.fillScreen(0);
    d.fillRect(0,0,160,20,navy);
    homeLogo(d);
    if (minute>=0) snprintf(line,sizeof(line),"%s %02d:%02d",Schedule::name(schedule.today),minute/60,minute%60);
    else snprintf(line,sizeof(line),"--- --:--");
    text(81,6,line,white,navy);
    const auto severity=c.severity();
    if (severity==Severity::Normal) d.fillCircle(146,10,5,0x07e0);
    else {
      d.fillTriangle(146,1,137,18,155,18,severity==Severity::Error ? 0xf800 : 0xffe0);
      d.fillRect(145,7,3,6,0);
      d.fillRect(145,14,3,2,0);
    }
    if (c.draining()) keys("","STOP","",pressed);
    else if (testing) keys("","STOP","Test",pressed);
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

  const unsigned litres=unsigned((c.credit.amount()+500000)/1000000);
  const unsigned mm=unsigned((c.credit.depthNm()+500000)/1000000);
  char volume[12],depthText[12];
  const int digits=snprintf(volume,sizeof(volume),"%u",litres)
                  +snprintf(depthText,sizeof(depthText),"%u",mm);
  // Small cloud and raindrops aligned with the flow icons.
  d.fillCircle(73,66,2,white);
  d.fillCircle(77,64,3,white);
  d.fillCircle(81,66,2,white);
  d.fillRect(73,65,9,4,white);
  for (int drop=73;drop<=81;drop+=4) d.drawLine(drop,70,drop-1,72,aqua);

  // Compact the spaces for larger balances. Even the default cap of
  // 1400 L / 10 mm fits on one line at the normal text size.
  if (digits<=7) {
    const int gap=digits<=4 ? 6 : (72-6*(4+digits))/4;
    int cursor=87;
    const char* parts[]={volume,"L","/",depthText,"mm"};
    for (const char* part : parts) {
      text(cursor,64,part,lime);
      cursor+=6*int(strlen(part))+gap;
    }
  } else {
    snprintf(line,sizeof(line),"%u L /",litres);
    text(87,59,line,lime);
    snprintf(line,sizeof(line),"%u mm",mm);
    text(87,69,line,lime);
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
      snprintf(line,sizeof(line),"Test: Valve %s  Pump %s",c.valve.command ? "ON" : "off",
               c.pump.command ? "ON" : "off");
      text(5,83,line,amber);
    } else if (job.active()) {
      snprintf(line,sizeof(line),"%s %u.%u / %u L",job.state==Watering::State::Refilling ? "Refill" :
               job.state==Watering::State::Preparing ? "Prepare" :
               job.state==Watering::State::Stopping ? "Checking" :
               job.timed ? "Timed" : job.scheduled ? "Weekly" : "Water",job.deliveredMl/1000,job.deliveredMl/100%10,job.target);
      text(5,83,line,aqua);
    } else {
      schedule.describe(line,sizeof(line),false,c.flow.settings,c.credit.amount());
      scheduleLine(line,83,muted);
    }
    schedule.describe(line,sizeof(line),true,c.flow.settings,c.credit.amount());
    scheduleLine(line,99,white);
  }
  if (full) d.present(0,0,160,128);
  else d.present(0,26,160,rows ? 86 : 51);
}
}
