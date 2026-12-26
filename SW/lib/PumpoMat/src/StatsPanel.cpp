#include "Dashboard.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint16_t white=0xffff,muted=0xa617,blue=0x251f,green=0x4f48;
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

void Dashboard::statsPanel(const StatsView& view,unsigned pressed,bool clockValid) {
  const bool year=view.screen==StatsView::Year,pump=view.screen==StatsView::PumpOut;
  const bool rain=view.screen==StatsView::Rain || pump;
  const uint16_t rainColor=pump ? amber : 0x07bf;
  if (view.mode==StatsView::Options) {
    const char* labels[]={"Browse history","Period","Units","Compare","Jump to latest"};
    const char* values[]={"",view.monthly ? "Monthly" : "Weekly",view.depth ? "mm" : "Litres",
      view.compare==StatsView::Both ? "Both" : view.compare==StatsView::Previous ? "Previous" : "Current",""};
    for (unsigned i=0;i<StatsView::OptionCount;++i) {
      const auto y=21+15*i;
      const uint16_t bg=i==view.option ? highlight : 0;
      d.fillRect(2,y,156,14,bg);
      text(6,y+3,labels[i],white,bg);
      text(154-6*int(strlen(values[i])),y+3,values[i],0x07bf,bg);
    }
    text(5,100,view.monthly ? "Same month last year" : "52 weeks earlier",muted);
    keys("Done","Next",view.option==StatsView::Scroll ? "Browse" :
         view.option==StatsView::Latest ? "Go" : "Change",pressed);
    return;
  }
  if (view.mode==StatsView::Browse)
    keys(view.canMove(true) ? "Older" : "","Done",view.canMove(false) ? "Newer" : "",pressed);
  else keys("Home",year ? "Chart" : "Options",
            year ? "Rain" : pump ? "Water" : rain ? "Pump-out" : "YTD",pressed);
  if (!clockValid || view.result!=StatsResult::Ok) {
    text(6,54,clockValid ? "History unavailable" : "Clock unavailable",amber);
    return;
  }
  char line[32];
  auto row=[&](int y,const char* label,uint64_t amount,bool estimated,uint16_t color,bool depth) {
    d.fillRect(5,y+1,6,6,color);
    quantity(line,sizeof(line),amount,estimated,depth);
    // Tighten the unit spacing for unusually large totals.
    if (strlen(label)+strlen(line)>23) strcpy(strchr(line,' '),depth ? "mm" : "L");
    if (strlen(label)+strlen(line)>23) label=!strcmp(label,"Estimated") ? "Est." : "Water";
    text(15,y,label,white);
    text(155-int(strlen(line))*6,y,line,color);
  };
  const auto& t=view.detail;
  const auto& chosen=view.earlier() ? view.prior[view.selected] : view.bars[view.selected];
  if (year) {
    row(25,"Watered",view.depth ? t[Stat::Manual].um+t[Stat::Scheduled].um : t.wateredMl(),
        t[Stat::Manual].estimated || t[Stat::Scheduled].estimated,blue,view.depth);
    row(41,"Saved",view.depth ? t[Stat::Saved].um : t[Stat::Saved].ml,false,green,view.depth);
    const int share=t.savedPermille();
    d.fillRect(5,59,150,10,grid);
    if (share>=0) {
      int width=(150*share+500)/1000;
      if (t[Stat::Saved].ml && !width) width=1;
      if (t.wateredMl() && width==150) width=149;
      if (width<150) d.fillRect(5,59,150-width,10,blue);
      if (width) d.fillRect(155-width,59,width,10,green);
      snprintf(line,sizeof(line),"%d.%d%% saved",share/10,share%10);
    } else strcpy(line,"Saved share  -");
    text(80-3*int(strlen(line)),80,line,share<0 ? muted : green);
    text(5,99,t.activeDays ? "1 Jan through today" : "No recorded activity",muted);
    return;
  }
  static const char* months[]={"---","Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  const bool both=view.compare==StatsView::Both;
  const char* side=view.earlier() ? "Prior" : both ? "Main" : "";
  char period[8];
  if (view.monthly) strcpy(period,months[chosen.month]);
  else snprintf(period,sizeof(period),"W%02u",unsigned(chosen.week));
  if (chosen.outside) text(5,21,"Prior outside history",amber);
  else {
    snprintf(line,sizeof(line),"%s %u  %s%s",period,unsigned(chosen.year),side,chosen.partial ? " Partial" : "");
    text(5,21,line,white);
  }
  if (rain && chosen.available) {
    const auto& value=pump ? chosen.pumped : chosen.collected;
    const bool estimated=pump ? chosen.pumpEstimated : value.ml!=0;
    row(view.depth ? 44 : 33,estimated ? "Estimated" : value.ml ? "Metered" : "Volume",value.ml,estimated,rainColor,false);
    row(view.depth ? 33 : 44,"Depth",value.um,estimated,rainColor,true);
  } else if (chosen.available) {
    row(33,"Watered",view.depth ? chosen.deliveredUm : chosen.delivered,chosen.estimated,blue,view.depth);
    row(44,"Saved",view.depth ? chosen.savedUm : chosen.saved,false,green,view.depth);
  } else text(5,38,chosen.outside ? "Beyond 104 weeks" : "No recorded activity",muted);

  auto rainAmount=[&](const StatsView::RainValue& value) { return view.depth ? value.um : value.ml; };
  uint64_t peak=1;
  for (unsigned i=0;i<view.columns();++i) {
    for (unsigned j=0;j<2;++j) {
      const auto& bar=j ? view.prior[i] : view.bars[i];
      if (rain) {
        if (rainAmount(bar.collected)>peak) peak=rainAmount(bar.collected);
        if (rainAmount(bar.pumped)>peak) peak=rainAmount(bar.pumped);
      } else if (bar.demand(view.depth)>peak) peak=bar.demand(view.depth);
    }
  }
  constexpr int base=97,height=39;
  const int pitch=view.monthly ? 25 : 19;
  const int width=both ? (pitch-5)/2 : pitch-7;
  d.fillRoundRect(4+pitch*view.selected,55,pitch-1,57,3,highlight);
  for (int y=base;y>=base-height;y-=13) d.drawFastHLine(4,y,151,grid);
  auto drawBar=[&](const StatsView::Bar& bar,int x,bool outline) {
    if (bar.outside) {
      d.drawLine(x,base-6,x+4,base-2,amber);
      d.drawLine(x,base-2,x+4,base-6,amber);
      return;
    }
    if (bar.partial) d.drawFastHLine(x,55,width,amber);
    const auto delivered=view.depth ? bar.deliveredUm : bar.delivered;
    const auto saved=view.depth ? bar.savedUm : bar.saved;
    const auto total=rain ? rainAmount(pump ? bar.pumped : bar.collected) : bar.demand(view.depth);
    if (!total) {
      if (!bar.available) d.drawFastHLine(x+width/2-2,base-3,4,muted);
      return;
    }
    auto segment=[&](int y,int h,uint16_t color) {
      if (!h) return;
      if (!outline) d.fillRect(x,y,width,h,color);
      else {
        d.drawFastHLine(x,y,width,color);
        d.drawFastHLine(x,y+h-1,width,color);
        d.drawFastVLine(x,y,h,color);
        d.drawFastVLine(x+width-1,y,h,color);
      }
    };
    int h=int((total*height+peak/2)/peak);
    const int minimum=rain ? 1 : (delivered!=0)+(saved!=0);
    if (h<minimum) h=minimum;
    if (rain) segment(base-h,h,rainColor);
    else {
      int water=int((delivered*h+total/2)/total);
      if (delivered && !water) water=1;
      if (saved && water==h) --water;
      segment(base-water,water,blue);
      segment(base-h,h-water,green);
    }
  };
  for (unsigned i=0;i<view.columns();++i) {
    const int x=4+pitch*i;
    const int priorX=x+(both ? 1 : 3),currentX=x+(both ? pitch-2-width : 3);
    if (view.compare!=StatsView::Current) drawBar(view.prior[i],priorX,true);
    if (view.compare!=StatsView::Previous) drawBar(view.bars[i],currentX,false);
    const auto& label=view.earlier() ? view.prior[i] : view.bars[i];
    if (label.outside) strcpy(line,"--");
    else if (view.monthly) strcpy(line,months[label.month]);
    else snprintf(line,sizeof(line),"%02u",unsigned(label.week));
    const bool selected=i==view.selected;
    text(x+3,101,line,selected ? white : muted,selected ? highlight : 0);
    if (selected) d.drawFastHLine(view.earlier() ? priorX : currentX,110,width,white);
  }
}
}
