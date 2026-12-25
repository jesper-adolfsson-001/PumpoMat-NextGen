#include "Flow.h"

namespace pumpomat {
// Integrate command time only. Never manufacture pulse counts or reset
// a meter watchdog based on an estimate.
void FlowChannel::estimate(uint32_t now,unsigned timing) {
  const uint32_t elapsed=now-timedAt;
  timedAt=now;
  if (!timing || !elapsed) return;
  if (msPerL!=timing) {
    timedRemainder=0;
    msPerL=timing;
  }
  const auto units=uint64_t(elapsed)*1000000+timedRemainder;
  microlitres+=units/timing;
  timedRemainder=unsigned(units%timing);
}

void OffFlow::observe(uint64_t pulses,uint32_t now,bool enabled,bool commanded,bool wasOn,
                      unsigned ppl,unsigned limit) {
  if (wasOn && !commanded) {
    settling=true;
    stopped=now;
  }
  if (settling && now-stopped>=500) settling=false;
  if (!enabled || (calibration && calibration!=ppl)) clear(pulses);
  else if (commanded || settling) {
    // Commanded flow is neither leak evidence nor proof that a leak stopped.
    baseline=pulses;
    lastFlow=now;
  } else {
    // Only rearm an existing alarm after a quiet OFF interval. Keep counting
    // intermittent drops below the threshold, even over long pauses.
    if (warning && now-lastFlow>=quietMs) clear(previous);
    if (previous!=pulses) lastFlow=now;
    if (pulses-baseline>=uint64_t(ppl)*limit) warning=true;
  }
  previous=pulses;
  calibration=ppl;
}

void FlowChannel::update(int16_t count, uint32_t now, bool enabled, bool commanded,
                         uint32_t timeout, unsigned ppl) {
  int delta = count-previous;
  previous = count; // Ignore pulses collected while disabled, including across rollover.
  if (delta<0) delta+=counterLimit;
  if (calibration!=ppl) {
    calibration=ppl;
    remainder=0;
  }
  if (enabled && delta) {
    pulses+=delta;
    const auto units=uint64_t(delta)*1000000+remainder;
    microlitres+=units/ppl;
    remainder=unsigned(units%ppl);
  }
  if (!watching || delta) lastPulse=now;
  watching=enabled && commanded;
  missing=watching && now-lastPulse>=timeout;
}

void RainBalance::observe(bool valid, bool full, uint32_t now, uint64_t in, uint64_t out) {
  if (!valid) {
    *this=RainBalance{};
    return;
  }
  if (!initialized || full!=candidate) {
    initialized=true;
    candidate=full;
    since=now;
    edgeIn=in;
    edgeOut=out;
  }
  if (now-since<500) return;
  if (!full) {
    below=true;
    return;
  }
  if (!below) return;
  below=false;
  if (reference) {
    const auto supplied=edgeIn-startIn, delivered=edgeOut-startOut;
    measured=delivered>=supplied;
    estimate=measured ? delivered-supplied : 0;
  }
  startIn=edgeIn;
  startOut=edgeOut;
  reference=true;
}

void FlowChannel::sampleRate(uint32_t now) {
  const auto elapsed=now-rateSince;
  if (elapsed<500) return;
  flowing=microlitres!=rateBase;
  tenthsPerMinute=unsigned((microlitres-rateBase)*600/(uint64_t(elapsed)*1000));
  rateSince=now;
  rateBase=microlitres;
}

void FlowMonitor::sample(Hal& hal, uint32_t now, bool valve, bool pump) {
  const uint32_t timeout=settings.seconds*1000u;
  const bool filling=inlet.watching, pumping=outlet.watching;
  inlet.update(hal.count(Meter::Inlet),now,settings.inlet,valve,timeout,settings.inletPpl);
  outlet.update(hal.count(Meter::Outlet),now,settings.outlet,pump,timeout,settings.outletPpl);
  inlet.off.observe(inlet.pulses,now,settings.inlet,valve,filling,settings.inletPpl,settings.protection.offLitres);
  outlet.off.observe(outlet.pulses,now,settings.outlet,pump,pumping,settings.outletPpl,settings.protection.offLitres);
  inlet.sampleRate(now);
  outlet.sampleRate(now);
  if (outlet.missing) blocked=true; // Only explicit acknowledgement clears the trip.
}

bool StatusLight::update(uint32_t now, Severity severity) {
  if (!initialized || severity!=previous) start=now;
  previous=severity;
  const uint32_t phase=(now-start)%2000;
  const unsigned flashes=severity==Severity::Warning ? 2 : 3;
  const bool next=severity==Severity::Normal ? phase<1000 :
                  phase<flashes*300 && phase%300<150;
  const bool changed=!initialized || next!=on;
  initialized=true;
  on=next;
  return changed;
}
}
