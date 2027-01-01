#pragma once
#include "ScheduledDose.h"
#include "Alerts.h"
#include "WaterBalance.h"

namespace pumpomat {

class Keys {
 public:
  void begin(Hal& hal);
  unsigned poll(Hal& hal, uint32_t now);
  unsigned raw() const { return sample; }
  unsigned pressed = 0;
 private:
  unsigned sample = 0;
  uint32_t changed[3] = {};
};

struct Channel {
  Input level, key;
  Output drive, arm;
  bool command=false, rearmed=false, ready=false, healthy=false;
  uint32_t since=0, commandedAt=0;
  // Count down in small unsigned deltas so even a long limit survives millis() wrap.
  uint64_t remainingMs=0, pulseBase=0, pulseLimit=0;
  bool volumeReached(uint64_t pulses) const {
    return command && pulseLimit && pulses-pulseBase>=pulseLimit;
  }
  uint32_t checkedAt=0;
  bool expired(uint32_t now) {
    if (!command || !remainingMs) return false;
    const uint32_t elapsed=now-checkedAt;
    checkedAt=now;
    if (elapsed>=remainingMs) return true;
    remainingMs-=elapsed;
    return false;
  }
  Channel(Input sensor, Input button, Output output, Output pulse)
      : level(sensor),key(button),drive(output),arm(pulse) {}
};

// Normally require a stable below-full interval. An explicit enable while
// full can qualify once without that interval, never on boot or after Stop.
class RainTrigger {
 public:
  void onEnable(unsigned key) { enabling=true; enableKey=key; }
  bool poll(bool eligible, bool full, unsigned pressed, uint32_t now);
 private:
  unsigned enableKey=0;
  bool armed=false, timing=false, enabling=false;
  uint32_t since=0;
};

// Sole owner of command and rearm GPIO writes. Never infer relay state from a pulse.
class Controls {
 public:
  explicit Controls(Hal& io) : hal(io) {}
  Channel pump{Input::LowOk,Input::PumpKey,Output::Pump,Output::PumpRearm};
  Channel valve{Input::HighOk,Input::ValveKey,Output::Valve,Output::ValveRearm};
  bool field=false,low=false,high=false;
  FlowMonitor flow;
  CalibrationResult calibration;
  TankLevel level;
  WateringBalance balance;
  unsigned rainTenths() const { return unsigned((balance.credit.depthNm()+50000)/100000); }
  unsigned rateTenths(bool outlet) const {
    const auto& cfg=flow.settings;
    if (outlet ? cfg.outlet : cfg.inlet)
      return (outlet ? flow.outlet : flow.inlet).tenthsPerMinute;
    const unsigned timing=outlet ? cfg.timing.drain : cfg.timing.fill;
    return timing && (outlet ? pump.command : valve.command) ? 600000u/timing : 0;
  }
  uint64_t creditUl() const { return flow.settings.rain.volumeUl(balance.credit.depthNm()); }
  bool storageWarning=false,statsWarning=false;
  AlertLog alerts;
  bool fillTimeout=false,drainTimeout=false,fillVolumeTrip=false,drainVolumeTrip=false;
  bool rainLimitTrip=false,rainTimeoutTrip=false,stopFlowTrip=false,refillTrip=false;
  bool startPump() { return start(pump); }
  bool startValve() { return start(valve); }
  bool tripped() const {
    return fillTimeout || drainTimeout || fillVolumeTrip || drainVolumeTrip ||
           flow.blocked || rainLimitTrip || rainTimeoutTrip || stopFlowTrip || refillTrip;
  }
  Alert primaryTrip() const;
  void acknowledge(Alert code);
  bool storageError() const { return storageWarning || statsWarning || alerts.failed(); }
  bool draining() const { return runningRain; }
  bool extended() const { return runningRain && flow.settings.outlet && drainedPulses()>=targetPulses; }
  unsigned remaining(uint32_t now) const {
    const auto elapsed=(now-started)/1000;
    return elapsed<flow.settings.rainTimeout ? flow.settings.rainTimeout-elapsed : 0;
  }
  uint64_t drainedPulses() const { return flow.outlet.pulses-startPulses; }
  void rainEnabled(unsigned key) { trigger.onEnable(key); }
  void checkRain(bool idle, unsigned pressed);
  bool active() const { return pump.command || valve.command; }
  uint64_t update(bool calibrating=false); // Confirmed rain in microlitres.
  void stop();
  void rearm();
  void set(Channel& channel, bool on);
  Severity severity() const;
  const char* message() const;
 private:
  Hal& hal;
  RainTrigger trigger;
  uint64_t startPulses=0, targetPulses=0, previousInlet=0;
  uint32_t started=0, lastFill=0,fullSince=0;
  bool settling=false,runningRain=false;
  bool start(Channel& channel);
  void qualify(Channel& channel);
  void pulse(Channel& channel);
  void off(Channel& channel);
};
}
