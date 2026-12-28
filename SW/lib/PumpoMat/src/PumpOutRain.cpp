#include "PumpOutRain.h"

namespace pumpomat {
bool calculatePumpOutRain(uint64_t volumeUl,unsigned collectArea10,unsigned waterArea10,
                          bool timed,PumpOutRain& result) {
  result=PumpOutRain{};
  // At the smallest representable areas each depth can be 10 times the
  // volume in microlitres. Bound the sum as well as the intermediates.
  if (!collectArea10 || collectArea10>RainPolicy::maxArea10 ||
      !waterArea10 || waterArea10>RainPolicy::maxArea10 || volumeUl>UINT64_MAX/20)
    return false;

  // 1 microlitre / 1 m² = 1 nm. Round each component once, ties upward.
  const uint64_t scaled=volumeUl*10;
  result.volumeUl=volumeUl;
  result.naturalNm=(scaled+collectArea10/2)/collectArea10;
  result.appliedNm=(scaled+waterArea10/2)/waterArea10;
  result.timed=timed;
  return true;
}
}
