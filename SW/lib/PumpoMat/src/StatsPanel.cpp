#include "Dashboard.h"
#include "Network.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint16_t white=0xffff,muted=0xa617,blue=0x251f,green=0x4f48;
constexpr uint16_t violet=0xcaff,cyan=0x07bf;
constexpr uint16_t grid=0x2145,highlight=0x1149,amber=0xfd60;

// Both mL and micrometres are stored in thousandths of the display unit.
void quantity(char* value,size_t size,uint64_t amount,bool estimated,bool depth) {
  snprintf(value,size,"%s%llu.%03u",estimated ? "~" : "",
           (unsigned long long)(amount/1000),unsigned(amount%1000));
  auto end=value+strlen(value);
  while (end[-1]=='0') --end;
  if (end[-1]=='.') --end;
  strcpy(end,depth ? " mm" : " L");
}
}

namespace {
void millimetres(char (&s)[12],uint64_t um) {
  const auto tenth=(um+50)/100;
  if (um && !tenth) strcpy(s,"<0.1");
  else if (tenth>9999) strcpy(s,">999");
  else snprintf(s,sizeof(s),"%u.%u",unsigned(tenth/10),unsigned(tenth%10));
}
}

void Dashboard::forecastPanel(const RainForecast& weather,const ForecastPolicy& policy,
                              const Network* clock,unsigned pressed) {
  using Status=ForecastResult::Status;
  ForecastChart data;
  const auto status=weather.chart(policy,clock ? clock->utc : 0,data);
  if (status!=Status::Ready) {
    const char* reason=status==Status::InvalidClock ? "Clock unavailable" :
                       status==Status::Stale ? "Forecast stale" :
                       status==Status::Missing ? "No forecast yet" :
                       status==Status::Incomplete ? "Incomplete forecast" : "Invalid forecast";
    text(6,46,reason,amber);
    if (provider) text(6,65,provider->state,muted);
    keys("Home","","Lawn",pressed);
    return;
  }
  constexpr uint16_t low=0x0350,yellow=0xffe0;
  constexpr int left=25,width=112,base=94;
  constexpr int seconds=ForecastChart::hours*3600;
  const bool browse=stats.mode==StatsView::Browse;
  const unsigned index=stats.forecastIndex;
  const int top=browse ? 60 : 47,height=base-top;
  auto local=[&](unsigned i){
    const auto instant=clock->utc+i*seconds;
    return weather.hasZone() ? weather.localTime(instant) : clock->localTime(instant);
  };
  char line[48],mm[12];
  if (browse) {
    const auto& block=data.blocks[index];
    const auto a=local(index),b=local(index+1);
    snprintf(line,sizeof(line),"%s %02u:%02u - %s %02u:%02u",Schedule::name(unsigned(a/86400)),
             unsigned(a/3600%24),unsigned(a/60%60),Schedule::name(unsigned(b/86400)),
             unsigned(b/3600%24),unsigned(b/60%60));
    text(16,21,line,white);
    millimetres(mm,block.totalUm);
    snprintf(line,sizeof(line),"Rain %s mm",mm);
    text(4,34,line,white);
    snprintf(line,sizeof(line),"Peak %u%%",block.peakPop);
    text(98,34,line,yellow);
    millimetres(mm,block.eligibleUm);
    snprintf(line,sizeof(line),"Counts %s mm (>= %u%%)",mm,policy.minimumPop);
    text(4,46,line,cyan);
    keys(index ? "Prev" : "","Done",index+1<data.count ? "Next" : "",pressed);
  } else {
    millimetres(mm,data.totalUm);
    snprintf(line,sizeof(line),"%uh  %s mm",policy.hours,mm);
    text(4,21,line,white);
    const bool offline=provider && !strcmp(provider->state,"Offline");
    snprintf(line,sizeof(line),offline ? "Off %um" : "%um ago",data.ageMinutes);
    text(157-int(strlen(line))*6,21,line,offline ? amber : muted);
    d.fillRect(4,34,6,6,cyan);
    text(13,33,"Counts",white);
    d.fillRect(55,34,6,6,low);
    text(64,33,"Low POP",white);
    d.drawFastHLine(111,37,10,yellow);
    d.fillCircle(116,37,2,yellow);
    text(124,33,"Peak%",yellow);
    keys("Home","Browse","Lawn",pressed);
  }

  uint64_t scale=1000;
  for (unsigned i=0;i<data.count;++i)
    if (data.blocks[i].totalUm>scale) scale=(data.blocks[i].totalUm+999)/1000*1000;
  if (scale>999000) strcpy(line,">999");
  else snprintf(line,sizeof(line),"%u",unsigned(scale/1000));
  text(left-2-int(strlen(line))*6,top-3,line,cyan);
  text(10,base-height/2-3,"mm",cyan);
  text(16,base-3,"0",cyan);
  text(140,top-3,"100",yellow);
  text(146,base-height/2-3,"50",yellow);
  text(152,base-3,"0",yellow);
  auto edge=[&](unsigned i){ return left+int(i*width/data.count); };
  if (browse) d.fillRect(edge(index),top,edge(index+1)-edge(index),height,highlight);
  for (int j=0;j<=2;++j) d.drawFastHLine(left,base-height*j/2,width,grid);
  for (unsigned i=0;i<data.count;++i) {
    const auto& block=data.blocks[i];
    const int x=edge(i),w=edge(i+1)-x,mid=x+w/2;
    if (i && local(i)/86400!=local(i-1)/86400) d.drawLine(x,top,x,base,muted);
    const int inset=w>28 ? w/4 : 1;
    int bright=int(block.eligibleUm*height/scale);
    if (block.eligibleUm && !bright) bright=1;
    int total=int(block.totalUm*height/scale);
    if (block.totalUm>block.eligibleUm && total<=bright) total=bright+1;
    if (total>bright) d.fillRect(x+inset,base-total,w-2*inset,total-bright,low);
    if (bright) d.fillRect(x+inset,base-bright,w-2*inset,bright,cyan);
    if (data.count<=8 || i%2==0) {
      snprintf(line,sizeof(line),"%02u",unsigned(local(i)/3600%24));
      text(mid-6,101,line,muted);
    }
    if (browse && index==i) d.drawFastHLine(x,98,w,white);
  }
  int lastX=0,lastY=0;
  for (unsigned i=0;i<data.count;++i) {
    const int x=(edge(i)+edge(i+1))/2,y=base-int(data.blocks[i].peakPop*height+50)/100;
    if (i) d.drawLine(lastX,lastY,x,y,yellow);
    d.fillCircle(x,y,1,yellow);
    lastX=x;
    lastY=y;
  }
}

void Dashboard::statsPanel(const StatsView& view,unsigned pressed,bool clockValid) {
  using V=StatsView;
  const bool year=view.screen==V::Year,water=view.screen==V::Water,lawn=view.screen==V::Lawn;
  const bool weekly=lawn && view.period==StatsPeriod::Week;
  const bool daily=view.period==StatsPeriod::Day,monthly=view.period==StatsPeriod::Month;
  const char* period=daily ? "Daily" : monthly ? "Monthly" : "Weekly";
  if (view.mode==V::Options) {
    const char* labels[]={"Browse history","Period","Jump to latest","Year to date","Water units"};
    const char* values[]={"",period,"","",view.depth ? "mm" : "Litres"};
    for (unsigned i=0;i<(water ? V::OptionCount : V::Units);++i) {
      const int y=21+15*i;
      const uint16_t bg=i==view.option ? highlight : 0;
      d.fillRect(2,y,156,14,bg);
      text(6,y+3,labels[i],white,bg);
      text(154-6*int(strlen(values[i])),y+3,values[i],cyan,bg);
    }
    text(5,100,daily ? "Last 7 days" : monthly ? "Last 12 months" : "Last 52 weeks",muted);
    keys("Done","Next",view.option==V::Scroll ? "Browse" :
         view.option==V::Latest || view.option==V::Summary ? "Go" : "Change",pressed);
    return;
  }
  if (view.mode==V::Browse)
    keys(view.canMove(true) ? "Older" : "","Done",view.canMove(false) ? "Newer" : "",pressed);
  else {
    const char* next[]={"Rain","Water","Tap fill","Pump-out","YTD",view.forecastCount ? "Forecast" : "Lawn"};
    keys("Home",year ? "Chart" : "Options",next[view.screen],pressed);
  }
  if (!clockValid || view.result!=StatsResult::Ok) {
    text(6,54,clockValid ? "History unavailable" : "Clock unavailable",amber);
    return;
  }
  char line[32];
  auto row=[&](int y,const char* label,const StatsAmount& amount,uint16_t color,bool depth) {
    d.fillRect(5,y+1,6,6,color);
    quantity(line,sizeof(line),depth ? amount.um : amount.ml,amount.estimated,depth);
    if (strlen(label)+strlen(line)>23) strcpy(strchr(line,' '),depth ? "mm" : "L");
    if (strlen(label)+strlen(line)>23) label="Total";
    text(15,y,label,white);
    text(155-int(strlen(line))*6,y,line,color);
  };
  if (year) {
    const auto& t=view.detail;
    row(18,"Tap fill",t[Stat::TapFill],blue,false);
    row(26,"Pump-out",t[Stat::PumpOut],amber,false);
    row(34,"Est. rain",t[Stat::Collected],cyan,true);
    row(42,"Scheduled",t[Stat::Scheduled],blue,view.depth);
    row(50,"Manual",t[Stat::Manual],violet,view.depth);
    row(58,"Saved",t[Stat::Saved],green,view.depth);
    StatsAmount received;
    received.um=t.lawnUm();
    received.estimated=true;
    row(66,"Lawn",received,cyan,true);
    auto referenceRow=[&](int y,const char* label,uint64_t um,unsigned days,uint16_t ink) {
      if (days) snprintf(line,sizeof(line),"%s %ud",label,days);
      else snprintf(line,sizeof(line),"%s",label);
      text(5,y,line,ink);
      if (!days) strcpy(line,"--");
      else snprintf(line,sizeof(line),"%llu.%u mm",(unsigned long long)((um+50)/1000),unsigned((um+50)/100%10));
      text(155-int(strlen(line))*6,y,line,ink);
    };
    referenceRow(74,"Fixed",t.manualTargetUm,t.referenceDays,amber);
    referenceRow(82,"ET0",t.et0Um,t.et0Days,green);
    const int share=t.savedPermille();
    d.fillRect(5,90,150,6,grid);
    if (share>=0) {
      int width=(150*share+500)/1000;
      if (t[Stat::Saved].ml && !width) width=1;
      if (t[Stat::Scheduled].ml && width==150) width=149;
      if (width<150) d.fillRect(5,90,150-width,6,blue);
      if (width) d.fillRect(155-width,90,width,6,green);
      snprintf(line,sizeof(line),"%d.%d%% saved",share/10,share%10);
    } else strcpy(line,"Saved share  -");
    text(5,101,line,share<0 ? muted : green);
    if (t.flags&MissingCoverage) text(112,101,"Gaps",amber);
    else if (t.referenceDays) text(112,101,t.modeName(),cyan);
    else if (!t.activeDays) text(112,101,"No data",muted);
    return;
  }
  static const char* months[]={"---","Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  static const char* days[]={"Mon","Tue","Wed","Thu","Fri","Sat","Sun"};
  const auto& chosen=view.bars[view.selected];
  if (daily) snprintf(line,sizeof(line),"%s %u %s %u",days[chosen.weekday],unsigned(chosen.day),
                      months[chosen.month],unsigned(chosen.year));
  else if (monthly) snprintf(line,sizeof(line),"%s %u",months[chosen.month],unsigned(chosen.year));
  else snprintf(line,sizeof(line),"Week %02u  %u",unsigned(chosen.week),unsigned(chosen.year));
  const bool browse=view.mode==V::Browse;
  if (lawn && daily) snprintf(line,sizeof(line),"%u %s %u",unsigned(chosen.day),months[chosen.month],unsigned(chosen.year));
  text(5,19,chosen.outside ? "Outside history" : line,white);
  const auto& t=chosen.totals;
  const char* badge=(t.flags&MissingCoverage) ? "Gaps" : chosen.partial ? "Partial" : (water || lawn) ? period : "";
  if (!lawn) text(155-6*int(strlen(badge)),19,badge,chosen.partial ? amber : muted);
  bool compare=false;
  uint64_t peak=0;
  for (unsigned i=0;i<view.columns();++i) {
    const auto value=view.bars[i].value(view.screen,view.depth);
    if (value>peak) peak=value;
    const auto& entry=view.bars[i].totals;
    if (lawn && entry.referenceDays) {
      compare=true;
      if (entry.manualTargetUm>peak) peak=entry.manualTargetUm;
      if (entry.et0Um>peak) peak=entry.et0Um;
    }
  }
  const bool rain=view.screen==V::Rain,pump=view.screen==V::PumpOut;
  const uint16_t color=rain ? cyan : pump ? amber : blue;
  // One line of colour keys. Browse adds the selected source values below it.
  auto key=[&](int x,const char* label,uint16_t ink) {
    d.fillRect(x,30,5,6,ink);
    text(x+7,29,label,white);
  };
  int height=47;
  if (lawn) {
    if (chosen.available()) {
      quantity(line,sizeof(line),t.lawnUm(),true,true);
      if (strlen(line)>12) snprintf(line,sizeof(line),"~%llu mm",(unsigned long long)((t.lawnUm()+500)/1000));
      text(155-6*int(strlen(line)),19,line,cyan);
    } else if (!chosen.outside) text(89,19,"No activity",muted);
    const Stat kinds[]={Stat::Collected,Stat::PumpOut,Stat::Scheduled,Stat::Manual};
    const char* names[]={"Rain","Pump","Auto","Hand"};
    const uint16_t inks[]={blue,green,amber,violet};
    for (unsigned i=0;i<4;++i) {
      const int x=5+39*i;
      key(x,names[i],inks[i]);
      if (browse && chosen.available()) {
        const auto um=t[kinds[i]].um;
        if (um && um<5) strcpy(line,"<0.01");
        else if (um<999995) snprintf(line,sizeof(line),"%u.%02u",unsigned((um+5)/1000),unsigned((um+5)/10%100));
        else snprintf(line,sizeof(line),"%llu",(unsigned long long)((um+500)/1000));
        text(x,39,strlen(line)>6 ? ">999k" : line,inks[i]);
      }
    }
    int y=browse ? 49 : 39;
    if (compare) {
      auto target=[&](bool right,uint64_t um,unsigned days,uint16_t ink) {
        char amount[12]="--";
        if (days) millimetres(amount,um);
        const bool partial=days && days<t.periodDays;
        const char* name=right ? "ET0" : strlen(amount)+partial<=3 ? "Fixed" : "Fix";
        snprintf(line,sizeof(line),"%s%s%s%s",name,
                 strlen(amount)+partial>5 ? "" : " ",amount,partial ? "*" : "");
        text(right ? 155-6*int(strlen(line)) : 5,y,line,ink);
      };
      target(false,t.manualTargetUm,t.referenceDays,amber);
      target(true,t.et0Um,t.et0Days,green);
      const char* mode=(t.flags&MissingCoverage) ? "Gaps" : t.modeName();
      text(80-3*int(strlen(mode)),y,mode,muted);
      y+=10;
    } else if (t.flags&MissingCoverage) {
      text(5,y,"Incomplete coverage",amber);
      y+=10;
    }
    if (weekly && (browse || !compare)) {
      text(5,y,"4w avg",muted);
      if (view.averageAvailable) quantity(line,sizeof(line),view.averageUm,true,true);
      else strcpy(line,"--");
      text(155-6*int(strlen(line)),y,line,muted);
      y+=10;
    }
    height=96-y;
  } else if (!chosen.available()) {
    text(5,31,(t.flags&MissingCoverage) ? "Incomplete coverage" : "No recorded activity",muted);
  } else if (water) {
    const Stat kinds[]={Stat::Scheduled,Stat::Manual,Stat::Saved};
    const char* labels[]={"Sched","Manual","Saved"};
    const uint16_t inks[]={blue,violet,green};
    for (unsigned i=0;i<3;++i) {
      const auto& a=t[kinds[i]];
      const int x=5+51*i;
      key(x,labels[i],inks[i]);
      const auto value=view.depth ? a.um : a.ml;
      quantity(line,sizeof(line),value,a.estimated,view.depth);
      if (strlen(line)>8) strcpy(strchr(line,' '),view.depth ? "mm" : "L");
      if (strlen(line)>8 && value && value<100) strcpy(line,view.depth ? "~<0.1mm" : "~<0.1L");
      if (strlen(line)>8) snprintf(line,sizeof(line),"%s%llu.%u%s",a.estimated ? "~" : "",
          (unsigned long long)((value+50)/1000),unsigned((value+50)/100%10),view.depth ? "mm" : "L");
      if (strlen(line)>8) snprintf(line,sizeof(line),"%s%llu%s",a.estimated ? "~" : "",
          (unsigned long long)((value+500)/1000),view.depth ? "mm" : "L");
      text(x,39,strlen(line)>8 ? ">999k" : line,inks[i]);
    }
  } else {
    const auto& amount=t[rain ? Stat::Collected : pump ? Stat::PumpOut : Stat::TapFill];
    row(29,amount.estimated ? "Estimated" : rain ? "Rain" : "Volume",amount,color,rain);
    text(5,39,period,muted);
    if (peak) {
      char value[24];
      quantity(value,sizeof(value),peak,false,rain);
      snprintf(line,sizeof(line),"Max %s",value);
      text(155-6*int(strlen(line)),39,line,muted);
    }
  }
  const int base=97;
  const int pitch=daily ? 22 : monthly ? 25 : 19,width=pitch-7;
  const int start=(160-pitch*int(view.columns()))/2;
  d.fillRoundRect(start+pitch*view.selected,base-height-2,pitch-1,height+17,3,highlight);
  for (int i=0;i<=3;++i) d.drawFastHLine(start,base-height*i/3,160-2*start,grid);
  for (unsigned i=0;i<view.columns();++i) {
    const auto& bar=view.bars[i];
    const int x=start+pitch*i+3;
    if (bar.partial) d.drawFastHLine(x,base-height-2,width,amber);
    const auto total=bar.value(view.screen,view.depth);
    if (!bar.available()) d.drawFastHLine(x+width/2-2,base-3,4,muted);
    else if (total) {
      int h=int((total*height+peak/2)/peak);
      if (!water && !lawn) d.fillRect(x,base-(h ? h : 1),width,h ? h : 1,color);
      else {
        // Keep every nonzero component visible even when a much larger
        // week sets the scale. Round against the remaining pixel budget.
        const Stat waterKinds[]={Stat::Scheduled,Stat::Manual,Stat::Saved};
        const Stat lawnKinds[]={Stat::Collected,Stat::PumpOut,Stat::Scheduled,Stat::Manual};
        const uint16_t waterColors[]={blue,violet,green},lawnColors[]={blue,green,amber,violet};
        const auto kinds=lawn ? lawnKinds : waterKinds;
        const auto colors=lawn ? lawnColors : waterColors;
        const unsigned count=lawn ? 4 : 3;
        auto component=[&](unsigned k) {
          const auto& a=bar.totals[kinds[k]];
          return lawn || view.depth ? a.um : a.ml;
        };
        int remaining=0;
        for (unsigned k=0;k<count;++k) if (component(k)) ++remaining;
        if (h<remaining) h=remaining;
        auto rest=total;
        int y=base;
        for (unsigned k=0;k<count;++k) {
          const auto value=component(k);
          if (!value) continue;
          --remaining;
          int part=int((value*h+rest/2)/rest);
          if (!part) part=1;
          if (part>h-remaining) part=h-remaining;
          y-=part;
          d.fillRect(x,y,width,part,colors[k]);
          h-=part;
          rest-=value;
        }
      }
    }
    if (compare && bar.totals.referenceDays) {
      auto mark=[&](int x0,uint64_t um,uint16_t ink) {
        const int y=base-(peak ? int((um*height+peak/2)/peak) : 0);
        d.fillRect(x0-1,y-1,width/2+1,3,0);
        d.drawFastHLine(x0,y,width/2-1,ink);
      };
      mark(x,bar.totals.manualTargetUm,amber);
      if (bar.totals.et0Days) mark(x+width/2+1,bar.totals.et0Um,green);
    }
    if (bar.outside) strcpy(line,"--");
    else if (daily) snprintf(line,sizeof(line),"%02u",unsigned(bar.day));
    else if (monthly) strcpy(line,months[bar.month]);
    else snprintf(line,sizeof(line),"%02u",unsigned(bar.week));
    const bool selected=i==view.selected;
    text(x+(width-int(strlen(line))*6)/2,101,line,selected ? white : muted,selected ? highlight : 0);
    if (selected) d.drawFastHLine(x,110,width,white);
  }

}
}
