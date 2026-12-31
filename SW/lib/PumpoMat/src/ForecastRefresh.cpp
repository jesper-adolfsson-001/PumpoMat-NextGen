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
  detectedZone=0;
}

void ForecastRefresh::reboot() {
  clearCache();
  etId=etRetry=et0Requests=0;
  etReady=etAnswered=false;
  etWeek=Et0Week{};
  window=Et0Window{};
  lastUtc=0;
  revision=0;
  requests=successes=failures=0;
  reason="none";
  ui={};
  changed=true;
}

void ForecastRefresh::receiveEt0(uint64_t id,const Et0Week* result) {
  if (!id || id!=et0Ticket()) return;
  etAnswered=true;
  etWeek=result ? *result : Et0Week{};
}

void ForecastRefresh::tick(Application& app,const Network& n,bool online,uint64_t us) {
  const bool reset=switching || revision!=app.weatherRevision() || n.utc<lastUtc;
  const bool check=reset || changed || lastUtc!=n.utc || wasOnline!=online || ui.refresh ||
                   etAnswered || busy || etZone!=n.clockId() || (etId && us-etStarted>=15000000);
  tickRain(app,n,online,us);
  if (!check) return;
  const auto& cfg=app.forecastSettings();
  const bool enabled=external && cfg.weather.enabled &&
                     cfg.weather.zoneMode!=WeatherSettings::Pending && n.utc>0;
  const auto today=enabled ? uint32_t(n.localTime(n.utc)/86400) : 0;
  if (reset || !enabled || etZone!=n.clockId() || window.today!=today) {
    if (etReady) app.setEt0Week(Et0Week{});
    etReady=etAnswered=false;
    etWeek=Et0Week{};
    etId=etRetry=0;
    etZone=n.clockId();
    window.today=today;
  }
  if (!enabled || etReady) return;
  // A rain refresh always takes priority. The transports run one request at
  // a time and never count ET0 errors as a failed rain forecast.
  if (busy || !online) {
    etId=0;
    etAnswered=false;
    etWeek=Et0Week{};
    return;
  }
  if (etId && (etAnswered || us-etStarted>=15000000)) {
    etId=0;
    etReady=etAnswered && us-etStarted<15000000 &&
      etWeek.complete(today);
    etAnswered=false;
    if (etReady) app.setEt0Week(etWeek);
    else { etWeek=Et0Week{}; etRetry=n.utc+300; }
    return;
  }
  if (!etId && n.utc>=etRetry) {
    if (!window.prepare(n)) { etRetry=n.utc+3600; return; }
    ++et0Requests;
    etId=++sequence;
    etStarted=us;
  }
}

void ForecastRefresh::tickRain(Application& app,const Network& n,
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
  if (!settings.weather.enabled || !configured || now<=0) {
    ui.state=!settings.weather.enabled ? "Off" : !configured ? "No scenario" : "No clock";
    busy=false;
    rainUm=-1;
    return;
  }

  const auto start=imminent(n,settings.weekly,app.lastWateringDay());
  const bool pre=start && start!=prefetched;
  if (online && pre) prefetched=start;
  // Coalesce manual, periodic and pre-start triggers while a fetch is pending.
  if (!busy && online && (pre || manual || now>=nextRefresh)) {
    reason=pre ? "pre-start" : manual ? "manual" : retries ? "retry" : updated ? "periodic" : "initial";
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
    if (online && !failedRequest && pending.evaluate(settings.weather.policy(),now,now).ready() &&
        app.acceptRainForecast(revision,pending)) {
      if (external && settings.weather.zoneMode==WeatherSettings::Pending)
        detectedZone=pending.locationZone();
      problem=nullptr;
      updated=started;
      ++successes;
      retries=0;
      nextRefresh=now+interval;
    } else {
      if (external && online && !failedRequest) problem="Clock mismatch";
      ++failures;
      constexpr int delays[]={60,300,900};
      if (!online) nextRefresh=now;
      else if (retries<3) nextRefresh=now+delays[retries++];
      else { retries=0; nextRefresh=now+interval; }
    }
  }
  // A valid forecast may arrive while the TFT is editing or a job is running.
  // Keep the detection until idle, but never across a cache or revision change.
  const auto& value=app.currentRain(now);
  if (detectedZone && (!value.ready() || app.resolveZone(detectedZone))) detectedZone=0;
  rainUm=value.ready() ? int64_t(value.rainUm) : -1;
  ui.state=!online ? "Offline" : busy ? "Fetching" : problem ? problem : retries ? "Retry pending" :
           updated && !value.ready() ? "Stale" : value.ready() ? (external ? "Open-Meteo" : "Simulated") : "Unavailable";
  ui.updated=updated;
}
}
