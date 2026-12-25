#pragma once
#include "Hal.h"

namespace pumpomat {

// All elapsed-time calculations intentionally use unsigned millisecond deltas.
// Count measured pulses separately for each uninterrupted OFF period.
struct OffFlow {
  static constexpr uint32_t quietMs=60000;
  uint64_t baseline=0,previous=0;
  uint32_t stopped=0,lastFlow=0;
  void clear(uint64_t pulses) {
    baseline=previous=pulses;
    warning=false;
  }
  unsigned calibration=0;
  bool settling=false, warning=false;
  void observe(uint64_t pulses,uint32_t now,bool enabled,bool commanded,bool wasOn,
               unsigned ppl,unsigned limit);
};

struct FlowChannel {
  OffFlow off;
  uint64_t pulses = 0;
  // Preserve accumulated volume across calibration changes. Carry fractional
  // microlitres between pulse batches under the same calibration.
  uint64_t microlitres=0;
  unsigned remainder=0, calibration=0;
  uint32_t timedAt=0;
  unsigned timedRemainder=0, msPerL=0;
  void estimate(uint32_t now,unsigned timing);
  void sampleRate(uint32_t now);
  bool flowing=false;
  unsigned tenthsPerMinute=0;
  uint32_t rateSince=0;
  uint64_t rateBase=0;
  int16_t previous = 0;
  uint32_t lastPulse = 0;
  bool watching = false;
  bool missing = false;
  void update(int16_t count, uint32_t now, bool enabled, bool commanded, uint32_t timeout, unsigned ppl);
};

// At equal full levels, net unmetered inflow is outlet minus inlet.
// Only compare qualified transitions, never an arbitrary full level at boot.
class RainBalance {
 public:
  void observe(bool valid, bool full, uint32_t now, uint64_t in, uint64_t out);
  bool available() const { return measured; }
  uint64_t microlitres() const { return estimate; }
 private:
  bool initialized=false;
  bool below=false, candidate=false, reference=false, measured=false;
  uint32_t since=0;
  uint64_t startIn=0,startOut=0,edgeIn=0,edgeOut=0,estimate=0;
};

struct FlowMonitor {
  RainBalance rain;
  MeterSettings settings;
  FlowChannel inlet, outlet;
  bool blocked = false;
  void sample(Hal& hal, uint32_t now, bool valve, bool pump);
};

enum class Severity { Normal, Warning, Error };

class StatusLight {
 public:
  bool update(uint32_t now, Severity severity);
  bool on = false;
 private:
  bool initialized = false;
  uint32_t start = 0;
  Severity previous = Severity::Normal;
};
}
