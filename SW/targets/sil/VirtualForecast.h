#pragma once
#include "ForecastRefresh.h"
#include "Et0.h"
#include <string>
#include <vector>

namespace sil {
// A replay is a fixed timeline, never shifted forward by a refresh.
struct ForecastHour {
  int64_t startUtc;
  int rainUm,showersUm,pop;
};

// Daily fixtures are independent of the hourly rain timeline. Only the
// synthetic source survives a simulated power cut, never its response.
class VirtualEt0 {
 public:
  using Sample=pumpomat::Et0Week::Sample;
  void configure(std::vector<Sample> days,const std::string& zone,
                 const pumpomat::WeatherSettings& weather,unsigned latencyMs);
  void reboot();
  void tick(pumpomat::Application&,const pumpomat::Network&,uint64_t us,
            bool replay,bool online);
  const pumpomat::Et0Week& week() const { return accepted; }
  unsigned revision=0,requests=0;
  bool busy=false;
 private:
  std::vector<Sample> timeline;
  std::string sourceZone;
  int32_t latitude=0,longitude=0;
  unsigned delayMs=0,weatherRevision=0;
  uint32_t day=0;
  int64_t lastUtc=0;
  uint64_t dueUs=0;
  pumpomat::Et0Week accepted{},pending{};
  bool received=false,changed=false;
  void update(const pumpomat::Application&,const pumpomat::Network&,uint64_t,bool,bool);
  void invalidate();
};

class VirtualForecast : public pumpomat::ForecastRefresh {
 public:
  VirtualEt0 et0;
  enum class Link { Router, Online, Offline };
  Link link=Link::Router;
  bool routerOnline=true,fail=false;
  unsigned latencyMs=0;
  bool connected() const { return link==Link::Online || (link==Link::Router && routerOnline); }
  void configure(std::vector<ForecastHour> hours);
 private:
  std::vector<ForecastHour> timeline;
  void replay(int64_t now,uint64_t us) override;
};
}
