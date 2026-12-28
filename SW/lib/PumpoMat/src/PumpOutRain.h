#pragma once
#include "Hal.h"

namespace pumpomat {
// One automatic discharge, before credit limits, ageing or spending.
// Both depths are derived from the same physical volume. 1 mm = 1,000,000 nm.
struct PumpOutRain {
  uint64_t volumeUl=0;
  uint64_t naturalNm=0;
  uint64_t appliedNm=0;
  bool timed=false; // Volume estimated from pump time instead of outlet pulses.
  uint64_t effectiveNm() const { return naturalNm+appliedNm; }
};

// Supply the volume delta for the event and areas in tenths of a square metre.
// Invalid inputs return false and clear the result. Zero discharge is valid.
bool calculatePumpOutRain(uint64_t volumeUl,unsigned collectArea10,unsigned waterArea10,
                          bool timed,PumpOutRain& result);
}
