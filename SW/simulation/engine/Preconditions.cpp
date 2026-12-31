#include "Preconditions.h"
#include <QJsonArray>
#include <cmath>

namespace sil {
namespace {
using namespace pumpomat;

// Use one field list for partial input and complete NVM readback.
QJsonObject settings(MeterSettings& cfg,QJsonObject patch,bool& approved) {
  QJsonObject out;
  auto flag=[&](QString key,auto& value) {
    if (patch.contains(key)) {
      auto v=patch.take(key);
      if (!v.isBool()) throw RequestError{"invalid_argument",key+" requires a boolean"};
      value=v.toBool();
    }
    out[key]=bool(value);
  };
  auto number=[&](QString key,unsigned& value,unsigned lo,unsigned hi) {
    if (patch.contains(key)) {
      const int v=patch.take(key).toInt(-1);
      if (v<0 || unsigned(v)<lo || unsigned(v)>hi)
        throw RequestError{"invalid_argument",QString("%1 requires an integer in [%2, %3]").arg(key).arg(lo).arg(hi)};
      value=unsigned(v);
    }
    out[key]=int(value);
  };
  flag("inlet",cfg.inlet);
  flag("outlet",cfg.outlet);
  number("inlet_ppl",cfg.inletPpl,1,MeterSettings::maxPpl);
  number("outlet_ppl",cfg.outletPpl,1,MeterSettings::maxPpl);
  number("no_flow_s",cfg.seconds,1,MeterSettings::maxDelay);
  number("rain_pump_l",cfg.rainLitres,0,MeterSettings::maxRain);
  number("rain_timeout_s",cfg.rainTimeout,0,MeterSettings::maxTimeout);
  number("usable_ml",cfg.usableMl,0,MeterSettings::maxUsableMl);
  number("fill_ms_per_l",cfg.timing.fill,1,FlowTiming::maximum);
  number("drain_ms_per_l",cfg.timing.drain,1,FlowTiming::maximum);
  number("timeout_percent",cfg.timeoutFactor,TimeoutFactor::minimum,TimeoutFactor::maximum);
  number("run_limit_l",cfg.runLimit,1,maxRunLitres);
  number("backlight_percent",cfg.screen.brightness,1,100);
  number("screen_minutes",cfg.screen.minutes,0,10);
  number("rain_limit_minutes",cfg.protection.rainMinutes,1,ProtectionSettings::unlimitedMinutes);
  number("off_flow_l",cfg.protection.offLitres,1,ProtectionSettings::maxLitres);
  number("collect_area10",cfg.rain.collectArea10,1,RainPolicy::maxArea10);
  number("water_area10",cfg.rain.waterArea10,1,RainPolicy::maxArea10);
  number("rain_retention_permille",cfg.rain.retentionPermille,0,1000);
  number("rain_memory_days",cfg.rain.memoryDays,1,14);
  number("minimum10",cfg.rain.minimum10,0,40);
  if (cfg.rain.minimum10%2) throw RequestError{"invalid_argument","Minimum dose uses steps of 0.2 mm"};
  number("rain_cap10",cfg.rain.cap10,0,RainPolicy::maxDepth10);
  flag("forecast_enabled",cfg.weather.enabled);
  number("forecast_hours",cfg.weather.hours,6,96);
  number("forecast_pop",cfg.weather.minimumPop,0,100);
  if (cfg.weather.enabled) cfg.weather.latitude=cfg.weather.longitude=0;
  if (!cfg.weather.valid()) throw RequestError{"invalid_argument","Use six-hour and five-percent steps"};
  flag("weekly_enabled",cfg.weekly.enabled);
  flag("weekly_depth",cfg.weekly.depth);
  number("weekly_target",cfg.weekly.target,1,7*maxRunLitres);
  number("weekly_days",cfg.weekly.days,1,127);
  number("weekly_minute",cfg.weekly.minute,0,1439);
  flag("weekly_rain",cfg.weekly.rain);
  bool automatic=cfg.et0.mode==Et0Policy::Automatic;
  unsigned factor=cfg.et0.factorPercent,maximum=cfg.et0.maximum10;
  flag("et0_automatic",automatic);
  number("et0_factor_percent",factor,50,120);
  number("et0_maximum10",maximum,1,9999);
  cfg.et0.mode=automatic ? Et0Policy::Automatic : Et0Policy::Manual;
  cfg.et0.factorPercent=uint8_t(factor);
  cfg.et0.maximum10=uint16_t(maximum);
  if (!cfg.et0.valid()) throw RequestError{"invalid_argument","ET0 factor uses five-percent steps"};
  flag("approve_timed_weekly",approved);
  if (!patch.isEmpty()) throw RequestError{"invalid_argument","Unknown setting: "+patch.begin().key()};
  return out;
}
}

void NvmImage::seed(const QJsonObject& patch,double rainMm,qint64 utc) {
  MeterSettings cfg;
  bool approved=false;
  settings(cfg,patch,approved);
  if (TimeoutFactor::validated(cfg.timeoutFactor)!=cfg.timeoutFactor)
    throw RequestError{"invalid_argument","timeout_percent must be a multiple of 5"};
  const auto error=(cfg.weekly.enabled || cfg.et0.mode==Et0Policy::Automatic) ? cfg.weeklyError() :
    cfg.weekly.invalid(cfg.rain.waterArea10,maxRunLitres);
  if (error) throw RequestError{"invalid_argument",error};
  if (approved!=cfg.timedWeekly())
    throw RequestError{"invalid_argument","approve_timed_weekly must match enabled weekly watering without an outlet meter"};
  if (rainMm>cfg.rain.cap10/10.0)
    throw RequestError{"invalid_argument","Rain credit exceeds configured cap"};
  meters.word=cfg.encode();
  meters.screen=cfg.screen;
  meters.timing=cfg.timing;
  meters.usableMl=cfg.usableMl;
  meters.timeoutFactor=cfg.timeoutFactor;
  meters.protection=cfg.protection;
  meters.runLimit=cfg.runLimit;
  meters.weather=cfg.weather;
  meters.et0=cfg.et0;
  meters.weekly=cfg.weekly;
  meters.timedWeeklyApproved=approved;
  meters.rain.policy=cfg.rain;
  meters.rain.creditNm=uint64_t(std::llround(rainMm*1000000));
  meters.rain.utc=utc;
}

QJsonObject NvmImage::describe() const {
  MeterSettings cfg;
  cfg.decode(meters.word);
  cfg.screen=meters.screen;
  cfg.timing=meters.timing;
  cfg.timing.resolve(meters.tank);
  cfg.usableMl=meters.usableMl==UINT32_MAX ? unsigned(meters.tank.usableMl) : meters.usableMl;
  cfg.timeoutFactor=meters.timeoutFactor;
  cfg.protection=meters.protection;
  cfg.runLimit=meters.runLimit;
  cfg.weather=meters.weather;
  cfg.et0=meters.et0;
  cfg.weekly=meters.weekly;
  cfg.rain=meters.rain.policy;
  bool approved=meters.timedWeeklyApproved==1;
  const auto& last=meters.last;
  static const char* const outcomes[]={"none","claimed","done","rain","missed","interrupted","failed","estimated","deferred","no-demand"};
  static_assert(Occurrence::NoDemand+1==sizeof(outcomes)/sizeof(*outcomes),"Check outcome names");
  const auto outcome=last.outcome<=Occurrence::NoDemand ? outcomes[last.outcome] : "unknown";
  QJsonArray history;
  for (unsigned i=0;i<alerts.count;++i) history.append(alertId(alerts.events[i].code));
  return {{"settings",settings(cfg,{},approved)},{"rain_mm",meters.rain.creditNm/1000000.0},
          {"rain_utc",qint64(meters.rain.utc)},{"debt_ul",qint64(meters.debtUl)},{"alert_ids",history},
          {"last",QJsonObject{{"day",int(last.day)},{"minute",int(last.minute)},
            {"nominal_l",int(last.nominal)},{"deducted_l",int(last.deducted)},
            {"delivered_ml",int(last.deliveredMl)},{"outcome",outcome}}}};
}
}
