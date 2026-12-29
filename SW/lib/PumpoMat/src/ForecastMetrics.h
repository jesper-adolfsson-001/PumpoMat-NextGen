#pragma once
#ifdef PUMPOMAT_SIL
#include <chrono>

namespace pumpomat {
// One host thread drives the controller and its display on SIL fibers.
struct ForecastMetrics {
  unsigned evaluations=0,previews=0,frames=0;
  long long renderNs=0;
  static ForecastMetrics*& active() {
    static thread_local ForecastMetrics* current=nullptr;
    return current;
  }
};

struct ForecastFrameTimer {
  using Clock=std::chrono::steady_clock;
  ForecastMetrics* metrics=ForecastMetrics::active();
  Clock::time_point start=metrics ? Clock::now() : Clock::time_point{};
  ~ForecastFrameTimer() {
    if (!metrics) return;
    ++metrics->frames;
    metrics->renderNs+=std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-start).count();
  }
};
}
#endif
