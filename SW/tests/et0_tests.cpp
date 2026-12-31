#include "Hal.h"
#include <cstdio>
#include <cstdlib>

using namespace pumpomat;

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

static void settingsLimits() {
  MeterSettings cfg;
  cfg.weekly.enabled=1;
  cfg.et0.mode=Et0Policy::Automatic;
  CHECK(cfg.weeklyError()); // No weather.
  cfg.weather.enabled=1;
  cfg.weather.latitude=cfg.weather.longitude=0;
  cfg.rain.waterArea10=1000;
  cfg.weekly.target=150;
  cfg.et0.maximum10=300;
  CHECK(!cfg.weeklyError()); // 3 x 1000 L, exactly Max/run.
  ++cfg.et0.maximum10;
  CHECK(cfg.weeklyError());
  cfg.et0.maximum10=149;
  CHECK(cfg.weeklyError());
  cfg.et0.maximum10=270;
  cfg.outlet=false;
  cfg.usableMl=240000;
  cfg.timing={1000,2000};
  CHECK(!cfg.weeklyError()); // 900 L at 2 s/L.
  ++cfg.et0.maximum10;
  CHECK(cfg.weeklyError());
  cfg.weekly.depth=0;
  CHECK(cfg.weeklyError());
  cfg.checkEt0Mode();
  CHECK(!cfg.weeklyError() && cfg.et0.mode==Et0Policy::Manual);
}

int main() {
  settingsLimits();
  Weekly weekly;
  weekly.target=200;
  WeatherSettings weather;
  weather.latitude=weather.longitude=0;
  weather.enabled=1;
  Et0Policy policy;
  constexpr uint32_t today=20090; // Window crosses New Year.
  Et0Week week;
  const unsigned sample[]={210,270,320,410,380,350,260};
  for (unsigned i=0;i<7;++i) {
    week.days[i].day=today-7+i;
    week.days[i].depth100=sample[i];
  }
  auto calculate=[&](){return weeklyEt0(weekly,weather,policy,today,week);};
  auto fallback=[&](){
    const auto result=calculate();
    CHECK(result.source==Et0Target::Fallback && result.target==weekly.target);
    CHECK(!result.total100 && !result.capped);
  };
  CHECK(policy.valid() && policy.factorPercent==80 && policy.maximum10==350);
  CHECK(calculate().source==Et0Target::Manual && calculate().target==200);
  policy.mode=Et0Policy::Automatic;
  const auto result=calculate();
  CHECK(result.source==Et0Target::Calculated && result.total100==2200);
  CHECK(result.target==176 && !result.capped && weekly.target==200);
  Weekly effective=weekly;
  effective.target=result.target;
  effective.days=0x15; // Monday, Wednesday, Friday on a 100 m² lawn.
  CHECK(effective.dose(0,1000)==587 && effective.dose(2,1000)==587);
  CHECK(effective.dose(4,1000)==586 && effective.dose(1,1000)==0);
  policy.maximum10=176;
  CHECK(!calculate().capped);
  policy.maximum10=350;

  weekly.depth=0;
  fallback();
  weekly.depth=1;
  weather.enabled=0;
  fallback();
  weather.enabled=1;
  weather.latitude=WeatherSettings::unset;
  fallback();
  weather.latitude=0;
  for (auto& day:week.days) ++day.day;
  CHECK(weeklyEt0(weekly,weather,policy,today+1,week).target==176);
  for (auto& day:week.days) --day.day;
  for (unsigned i=0;i<7;++i) {
    auto& day=week.days[i].day;
    const auto saved=day;
    day=0;
    fallback();
    day=saved+1; // Duplicate or today's incomplete reading.
    fallback();
    day=saved;
  }
  CHECK(weeklyEt0(weekly,weather,policy,today+1,week).source==Et0Target::Fallback);
  CHECK(weeklyEt0(weekly,weather,policy,0,week).source==Et0Target::Fallback);

  for (unsigned i=0;i<=255;++i) {
    policy.factorPercent=i;
    CHECK(policy.valid()==(i>=50 && i<=120 && i%5==0));
  }
  fallback();
  policy.factorPercent=50;
  policy.maximum10=0;
  fallback();
  policy.maximum10=10000;
  fallback();
  policy.maximum10=9999;
  policy.mode=static_cast<Et0Policy::Mode>(2);
  fallback();
  policy.mode=Et0Policy::Automatic;
  for (auto& day:week.days) day.depth100=0;
  CHECK(calculate().source==Et0Target::Calculated && calculate().target==0);
  week.days[0].depth100=9;
  CHECK(calculate().target==0);
  week.days[1].depth100=1;
  CHECK(calculate().target==1);
  policy.factorPercent=120;
  for (auto& day:week.days) day.depth100=UINT16_MAX;
  CHECK(calculate().total100==7u*UINT16_MAX && calculate().target==9999 && calculate().capped);
  policy.maximum10=350;
  CHECK(calculate().target==350 && calculate().capped);
  return 0;
}
