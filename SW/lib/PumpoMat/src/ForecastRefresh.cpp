#include "ForecastRefresh.h"
#include "PumpoMat.h"

namespace pumpomat {
namespace {
constexpr int64_t interval=3*3600,lead=300;

// Only look at local dates touched by the next five minutes. startUtc
// resolves the controller zone's time changes using the scheduler's own clock rules.
int64_t imminent(const Network& n,const Weekly& w,unsigned lastDay) {
  if (!w.enabled || !w.rain) return 0;
  const unsigned today=unsigned((n.utc+n.offsetMinutes()*60)/86400);
  for (unsigned day=today;day<=today+1;++day) {
    if (day<=lastDay || !(w.days&(1u<<Schedule::weekday(day)))) continue;
    const auto start=n.startUtc(day,w.minute);
    if (start>n.utc && start-n.utc<=lead) return start;
  }
  return 0;
}
}

void ForecastRefresh::useReplay() {
  if (external) switching=true;
  external=false;
  configured=true;
  changed=true;
}

void ForecastRefresh::useLive() {
  if (!external) switching=true;
  external=configured=changed=true;
}

void ForecastRefresh::receive(uint64_t id,const RainForecast& response,
                              int64_t received,const char* error) {
  if (!id || id!=ticket()) return;
  waiting=false;
  changed=true;
  problem=error;
  failedRequest=error!=nullptr;
  if (!error) {
    pending=response;
    started=received;
  }
}

void ForecastRefresh::clearCache() {
  waiting=false;
  problem=nullptr;
  pending=RainForecast{};
  busy=false;
  ui.updated=updated=nextRefresh=prefetched=0;
  retries=0;
  rainUm=-1;
}

void ForecastRefresh::reboot() {
  clearCache();
  lastUtc=0;
  revision=0;
  requests=successes=failures=0;
  reason="none";
  ui={};
  changed=true;
}

void ForecastRefresh::tick(Application& app,const Network& n,
                           bool online,uint64_t us) {
  const auto now=n.utc;
  const auto& settings=app.forecastSettings();
  // Bound the controller's wait independently of the transport timeout.
  // A stalled worker can finish later, but its ticket will be invalid.
  if (busy && waiting && us-launched>=15000000)
    receive(ticket(),RainForecast{},now,"Timeout");
  const bool reset=switching || revision!=app.weatherRevision() || (now<lastUtc);
  if (!reset && !changed && !ui.refresh && lastUtc==now && online==wasOnline &&
      (!busy || waiting || us<completeUs)) return;
  if (reset) {
    switching=false;
    clearCache();
    revision=app.weatherRevision();
    if (configured) app.acceptRainForecast(revision,pending);
  }
  const bool manual=ui.refresh;
  ui.refresh=changed=false;
  lastUtc=now;
  wasOnline=online;
  const bool locating=external && settings.weather.zoneMode==WeatherSettings::Pending;
  const bool lookup=locating && !settings.weather.enabled;
  if ((!settings.weather.enabled && !lookup) || !configured || now<=0) {
    ui.state=!settings.weather.enabled ? "Off" : !configured ? "No scenario" : "No clock";
    busy=false;
    rainUm=-1;
    return;
  }

  const auto start=lookup ? 0 : imminent(n,settings.weekly,app.lastWateringDay());
  const bool pre=start && start!=prefetched;
  if (online && pre) prefetched=start;
  // Coalesce manual, periodic and pre-start triggers while a fetch is pending.
  if (!busy && online && (pre || manual || now>=nextRefresh)) {
    reason=lookup ? "location" : pre ? "pre-start" : manual ? "manual" : retries ? "retry" : updated ? "periodic" : "initial";
    if (pre || manual) retries=0;
    ++requests;
    ++sequence;
    busy=true;
    started=now;
    waiting=external;
    completeUs=us;
    launched=us;
    failedRequest=false;
    pending=RainForecast(now);
    if (!external) replay(now,us);
  }
  if (busy && (!online || (!waiting && us>=completeUs))) {
    busy=false;
    const bool usable=online && !failedRequest &&
        (lookup || (pending.evaluate(settings.weather.policy(),now,now).ready() &&
                    app.acceptRainForecast(revision,pending)));
    const bool resolved=usable && locating && app.resolveZone(pending.locationZone());
    if (usable && (!lookup || resolved)) {
      if (lookup) {
        ++successes;
        clearCache();
        ui.state="Off";
        return;
      }
      problem=nullptr;
      updated=started;
      ++successes;
      retries=0;
      nextRefresh=now+interval;
    } else {
      if (external && online && !failedRequest) problem=lookup ? "Zone pending" : "Clock mismatch";
      ++failures;
      constexpr int delays[]={60,300,900};
      if (!online) nextRefresh=now;
      else if (retries<3) nextRefresh=now+delays[retries++];
      else { retries=0; nextRefresh=now+interval; }
    }
  }
  const auto& value=app.currentRain(now);
  rainUm=value.ready() ? int64_t(value.rainUm) : -1;
  ui.state=!online ? "Offline" : busy ? "Fetching" : problem ? problem : retries ? "Retry pending" :
           updated && !value.ready() ? "Stale" : value.ready() ? (external ? "Open-Meteo" : "Simulated") : "Unavailable";
  ui.updated=updated;
}
}
