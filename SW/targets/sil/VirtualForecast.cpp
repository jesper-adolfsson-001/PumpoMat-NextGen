#include "VirtualForecast.h"
#include "PumpoMat.h"
#include <algorithm>
#include <utility>

namespace sil {
void VirtualEt0::invalidate() {
  if (received) changed=true;
  busy=received=false;
  accepted=pending=pumpomat::Et0Week{};
}

void VirtualEt0::reboot() {
  invalidate();
  day=weatherRevision=requests=0;
  lastUtc=0;
}

void VirtualEt0::configure(std::vector<Sample> days,const std::string& zone,
                           const pumpomat::WeatherSettings& weather,unsigned latencyMs) {
  timeline=std::move(days);
  sourceZone=zone;
  latitude=weather.latitude;
  longitude=weather.longitude;
  delayMs=latencyMs;
  ++revision;
  invalidate();
}

void VirtualEt0::tick(pumpomat::Application& app,const pumpomat::Network& clock,
                      uint64_t us,bool replay,bool online) {
  update(app,clock,us,replay,online);
  if (changed) {
    app.setEt0Week(accepted);
    changed=false;
  }
}

void VirtualEt0::update(const pumpomat::Application& app,const pumpomat::Network& clock,
                      uint64_t us,bool replay,bool online) {
  if (!revision) return;
  const auto& cfg=app.forecastSettings();
  const auto& w=cfg.weather;
  const bool matches=replay &&
    w.enabled && w.latitude==latitude && w.longitude==longitude && sourceZone==clock.zoneName();
  const auto local=clock.localTime(clock.utc);
  const auto today=clock.utc>0 && local>0 ? uint32_t(local/86400) : 0;
  if (today!=day || weatherRevision!=app.weatherRevision() || clock.utc<lastUtc ||
      (!matches && (busy || received))) invalidate();
  day=today;
  lastUtc=clock.utc;
  weatherRevision=app.weatherRevision();
  if (!matches || today<=7 || received) return;
  if (!online) {
    if (busy) invalidate();
    return;
  }
  if (!busy) {
    ++requests;
    busy=true;
    dueUs=us+uint64_t(delayMs)*1000;
    auto row=std::lower_bound(timeline.begin(),timeline.end(),today-7,
      [](const Sample& sample,uint32_t first){return sample.day<first;});
    for (;row!=timeline.end() && row->day<today;++row)
      pending.days[row->day-(today-7)]=*row;
  }
  if (us>=dueUs) {
    accepted=pending;
    received=changed=true;
    busy=false;
  }
}

void VirtualForecast::configure(std::vector<ForecastHour> hours) {
  timeline=std::move(hours);
  useReplay();
}

void VirtualForecast::replay(int64_t now,uint64_t us) {
  completeUs=us+uint64_t(latencyMs)*1000;
  failedRequest=fail;
  std::size_t row=0;
  for (unsigned i=0;i<pumpomat::RainForecast::capacity;++i) {
    const auto end=(now/3600+i)*3600;
    while (row<timeline.size() && timeline[row].startUtc<end-3600) ++row;
    const bool wet=row<timeline.size() && timeline[row].startUtc==end-3600;
    if (!pending.append(end,wet ? timeline[row].rainUm : 0,wet ? timeline[row].showersUm : 0,
                        wet ? timeline[row].pop : 0)) failedRequest=true;
  }
}
}
