#include "VirtualForecast.h"
#include <utility>

namespace sil {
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
