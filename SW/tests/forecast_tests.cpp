#include "RainForecast.h"
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace pumpomat;
using Status=ForecastResult::Status;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); } } while (false)

namespace {
constexpr int64_t h=3600, start=1736139600; // 2025-01-06 05:00 UTC
static_assert(start%h==0,"Use a UTC hour boundary");
static_assert(sizeof(RainForecast)<=576,"Keep the ESP32 snapshot bounded");

void locationTime() {
  constexpr int64_t spring=1743296400; // 2025-03-30 01:00 UTC
  RainForecast sweden(spring-h);
  sweden.setZone(60,"Europe/Stockholm");
  CHECK(sweden.localTime(spring-1)==spring-1+h);
  CHECK(sweden.localTime(spring)==spring+2*h);
  constexpr int64_t fall=1762063200; // 2025-11-02 06:00 UTC
  RainForecast ny(fall-2*h);
  ny.setZone(-240,"America/New_York");
  CHECK(ny.localTime(fall-1)==fall-1-4*h);
  CHECK(ny.localTime(fall)==fall-5*h);
  RainForecast after(fall);
  after.setZone(-300,"America/New_York");
  CHECK(after.localTime(fall)==fall-5*h);
  RainForecast fixed(start);
  CHECK(!fixed.hasZone());
  fixed.setZone(345,"Asia/Kathmandu");
  CHECK(fixed.localTime(start)==start+20700);
  fixed.setZone(-210,"Unknown/Location");
  CHECK(fixed.localTime(start)==start-12600);
  fixed.setZone(0,"Etc/UTC");
  CHECK(fixed.hasZone() && fixed.localTime(start)==start);
}

void chart() {
  RainForecast f(start);
  ForecastPolicy p;
  ForecastChart c;
  const auto now=start+h/2;
  CHECK(f.chart(p,now,c)==Status::Disabled);
  p.enabled=true;
  CHECK(f.chart(p,now,c)==Status::Missing);
  CHECK(f.append(start+h,2000,0,29));
  CHECK(f.chart(p,now,c)==Status::Incomplete);
  CHECK(f.append(start+2*h,1000,500,30));
  for (int i=3;i<=97;++i) CHECK(f.append(start+i*h,i==7 ? 2000 : 0,0,i==7 ? 90 : 0));
  for (unsigned hours:{6u,12u,48u,96u}) {
    p.hours=hours;
    CHECK(f.chart(p,now,c)==Status::Ready && c.count==hours/6 && c.ageMinutes==30);
    CHECK(c.blocks[0].totalUm==3500 && c.blocks[0].eligibleUm==2500 && c.blocks[0].peakPop==90);
    if (hours>6) {
      CHECK(c.blocks[1].totalUm==1000 && c.blocks[1].eligibleUm==1000 && c.blocks[1].peakPop==90);
      CHECK(c.totalUm==4500);
    }
    uint64_t counted=0;
    for (unsigned i=0;i<c.count;++i) counted+=c.blocks[i].eligibleUm;
    CHECK(counted==f.evaluate(p,now,now).rainUm);
  }
  p.minimumPop=100;
  CHECK(f.chart(p,now,c)==Status::Ready && c.blocks[0].eligibleUm==0 && c.totalUm==4500);
  p.minimumPop=0;
  CHECK(f.chart(p,now,c)==Status::Ready && c.blocks[0].eligibleUm==3500);
  CHECK(f.chart(p,start+7*h,c)==Status::Stale);
  CHECK(f.chart(p,0,c)==Status::InvalidClock);
}

void filter() {
  RainForecast f(start);
  ForecastPolicy p;
  CHECK(!p.enabled && p.hours==48 && p.minimumPop==30 && p.valid());
  CHECK(f.evaluate(p,start,start).status==Status::Disabled);
  p.enabled=true;
  CHECK(f.evaluate(p,start,start).status==Status::Missing);
  CHECK(f.append(start,9000,0,100)); // Already ended.
  CHECK(f.append(start+h,200,0,10));
  CHECK(f.append(start+2*h,500,0,25));
  CHECK(f.append(start+3*h,700,300,40));
  CHECK(f.append(start+4*h,2000,0,70));
  CHECK(f.append(start+5*h,0,1500,90));
  CHECK(f.append(start+6*h,0,0,0));
  for (int i=7;i<=48;++i) CHECK(f.append(start+i*h,0,0,0));
  CHECK(f.append(start+49*h,4000,0,100));
  auto result=f.evaluate(p,start,start);
  CHECK(result.ready() && result.rainUm==4500);
  p.minimumPop=40;
  CHECK(f.evaluate(p,start,start).rainUm==4500);
  p.minimumPop=0;
  CHECK(f.evaluate(p,start,start).rainUm==5200);
  p.minimumPop=100;
  CHECK(f.evaluate(p,start,start).ready() && f.evaluate(p,start,start).rainUm==0);
  CHECK(f.evaluate(p,start,start+h).rainUm==4000);
  for (unsigned hours:{0u,5u,7u,97u}) {
    p.hours=hours;
    CHECK(f.evaluate(p,start,start).status==Status::InvalidPolicy);
  }
  p.hours=6;
  for (unsigned threshold:{31u,101u}) {
    p.minimumPop=threshold;
    CHECK(f.evaluate(p,start,start).status==Status::InvalidPolicy);
  }
}

void edges() {
  ForecastPolicy p;
  p.enabled=true;
  p.hours=6;
  RainForecast f(start);
  CHECK(f.append(start+h,1001,0,30));
  for (int i=2;i<=6;++i) CHECK(f.append(start+i*h,1000,0,29));
  CHECK(f.evaluate(p,start,start).rainUm==1001);
  const auto half=start+h/2;
  CHECK(f.evaluate(p,half,half).status==Status::Incomplete);
  CHECK(f.append(start+7*h,3001,0,30));
  CHECK(f.evaluate(p,half,half).rainUm==2001);
  CHECK(f.evaluate(p,start,start+h).rainUm==3001);
  CHECK(f.evaluate(p,start,start).rainUm==1001); // Preview did not consume rain.
  CHECK(f.evaluate(p,0,start).status==Status::InvalidClock);
  CHECK(f.evaluate(p,start-1,start).status==Status::InvalidClock);
  CHECK(f.evaluate(p,start+1,start).status==Status::InvalidClock);
  CHECK(f.evaluate(p,start,INT64_MAX).status==Status::InvalidClock);
  RainForecast late(start);
  for (int i=2;i<=8;++i) CHECK(late.append(start+i*h,100,0,90));
  CHECK(late.evaluate(p,start,start).status==Status::Incomplete);
}

void maxWindow() {
  ForecastPolicy p;
  p.enabled=true;
  p.hours=96;
  const auto fetched=start+3599;
  RainForecast f(fetched);
  for (unsigned i=0;i<RainForecast::capacity;++i)
    CHECK(f.append(start+i*h,250,750,100));
  const auto now=fetched+6*h;
  const auto result=f.evaluate(p,now,now);
  CHECK(result.ready() && result.rainUm==96000);
  CHECK(f.evaluate(p,now+1,now+1).status==Status::Stale);
  CHECK(!f.append(start+RainForecast::capacity*h,0,0,0));
  CHECK(f.evaluate(p,now,now).status==Status::InvalidData);
}

void malformed() {
  ForecastPolicy p;
  p.enabled=true;
  p.hours=6;
  struct Row { int64_t end; int rain,showers,pop; };
  const Row bad[]={{start+6*h,0,0,0},{start+5*h,0,0,0},{start+8*h,0,0,0},
                   {start+7*h+1,0,0,0},{start+7*h,-1,0,50},{start+7*h,0,-1,50},
                   {start+7*h,0,0,-1},{start+7*h,0,0,101}};
  for (auto row:bad) {
    RainForecast f(start);
    for (int i=1;i<=6;++i) CHECK(f.append(start+i*h,1000,0,100));
    CHECK(!f.append(row.end,row.rain,row.showers,row.pop));
    CHECK(!f.append(start+7*h,1000,0,100));
    const auto result=f.evaluate(p,start,start);
    CHECK(result.status==Status::InvalidData && !result.rainUm);
  }
}
}

int main() {
  locationTime();
  chart();
  filter();
  edges();
  maxWindow();
  malformed();
}
