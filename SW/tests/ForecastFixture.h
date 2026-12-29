#pragma once
#include "Runtime.h"
#include <stdexcept>

namespace sil {
// Synthetic liquid rain in the first hour after a whole-hour start.
inline void forecastAt(Runtime& sim,int64_t start,int rainUm,int pop=80,
                       int ageSeconds=300,unsigned samples=48) {
  pumpomat::ForecastPolicy policy;
  policy.enabled=true;
  pumpomat::RainForecast data(start-ageSeconds);
  for (unsigned i=1;i<=samples;++i) {
    if (!data.append(start+i*3600,i==1 ? rainUm : 0,0,pop))
      throw std::logic_error("Invalid forecast fixture");
  }
  sim.setRainForecast(policy,data);
}
}
