#pragma once
#include "ForecastRefresh.h"
#include <vector>

namespace sil {
// A replay is a fixed timeline, never shifted forward by a refresh.
struct ForecastHour {
  int64_t startUtc;
  int rainUm,showersUm,pop;
};

class VirtualForecast : public pumpomat::ForecastRefresh {
 public:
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
