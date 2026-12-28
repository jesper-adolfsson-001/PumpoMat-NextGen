#include "Controls.h"

namespace pumpomat {
namespace {
const Input buttons[] = {Input::ValveKey,Input::RearmKey,Input::PumpKey};
}

void Keys::begin(Hal& hal) {
  for (unsigned i=0;i<3;++i)
    if (!hal.read(buttons[i])) sample|=1u<<i;
  pressed=sample;
}

unsigned Keys::poll(Hal& hal, uint32_t now) {
  unsigned edges=0;
  for (unsigned i=0;i<3;++i) {
    const unsigned bit=1u<<i;
    const bool down=!hal.read(buttons[i]);
    if (down!=bool(sample&bit)) {
      sample^=bit;
      changed[i]=now;
    }
    if (((sample^pressed)&bit) && now-changed[i]>=20) {
      pressed^=bit;
      edges|=pressed&bit;
    }
  }
  return edges;
}

void Controls::off(Channel& c) {
  if (c.command) hal.write(c.drive,false);
  c.command=false;
  c.rearmed=false;
}

void Controls::stop() {
  runningRain=false;
  targetPulses=0;
  trigger=RainTrigger{};
  off(pump);
  off(valve);
}

void Controls::qualify(Channel& c) {
  const bool healthy=hal.read(Input::FieldOk) && hal.read(c.level);
  const auto now=hal.millis();
  if (healthy && !c.healthy) c.since=now;
  c.healthy=healthy;
  c.ready=healthy && now-c.since>=50;
  if (!c.ready) off(c);
}

void Controls::pulse(Channel& c) {
  qualify(c);
  if (!c.ready || c.command || !hal.read(c.key)) return;
  hal.write(c.arm,true);
  hal.delayUs(2000);
  hal.write(c.arm,false);
  c.rearmed=true;
}

void Controls::rearm() {
  if (tripped() || active()) return;
  pulse(pump);
  pulse(valve);
}

bool Controls::start(Channel& channel) {
  if (active() || tripped()) return false;
  pulse(channel);
  set(channel,true);
  if (!channel.command) stop();
  return channel.command;
}

void Controls::set(Channel& c, bool on) {
  qualify(c);
  if (on && (!c.ready || !c.rearmed || tripped() || !hal.read(Input::RearmKey))) return;
  if (c.command==on) return;
  c.command=on;
  hal.write(c.drive,on);
  if (on) {
    c.commandedAt=c.checkedAt=hal.millis();
    const auto& cfg=flow.settings;
    const bool pumping=c.drive==Output::Pump;
    auto& meter=pumping ? flow.outlet : flow.inlet;
    c.remainingMs=cfg.maxOnMs(pumping ? cfg.timing.drain : cfg.timing.fill);
    c.pulseBase=meter.pulses;
    c.pulseLimit=(pumping ? cfg.outlet : cfg.inlet) ? cfg.cycleLimit(pumping ? cfg.outletPpl : cfg.inletPpl) : 0;
    meter.timedAt=c.commandedAt;
  }
}

bool RainTrigger::poll(bool eligible, bool full, unsigned pressed, uint32_t now) {
  // Wait for the original Save key to be released before timing the full
  // signal. Any interruption consumes this opportunity without a later retry.
  if (enableKey && !timing && eligible && full && pressed==enableKey) return false;
  if (!eligible || pressed || (enableKey && !full)) {
    *this=RainTrigger{};
    return false;
  }
  if (enableKey) armed=true;
  // First qualify below-full, then full. A held float cannot retrigger.
  if (full!=armed) {
    timing=false;
    return false;
  }
  if (!timing) {
    since=now;
    timing=true;
  }
  if (now-since<500) return false;
  timing=false;
  enableKey=0;
  armed=!armed;
  return full;
}

void Controls::checkRain(bool idle, unsigned pressed) {
  const auto now=hal.millis();
  const auto& cfg=flow.settings;
  if (valve.command || previousInlet!=flow.inlet.pulses) {
    previousInlet=flow.inlet.pulses;
    lastFill=now;
    settling=true;
  }
  if (settling && now-lastFill>=2000) settling=false;
  const bool eligible=idle && !active() && !settling && field && low &&
                      cfg.rainSetting() && !tripped();
  if (!trigger.poll(eligible,!high,pressed,now)) return;
  pulse(pump);
  if (!pump.rearmed || hal.read(Input::HighOk)) {
    stop();
    return;
  }
  set(pump,true);
  if (!pump.command) {
    alerts.record(Alert::Start,now);
    stop();
    return;
  }
  runningRain=true;
  startPulses=flow.outlet.pulses;
  targetPulses=uint64_t(cfg.rainLitres)*cfg.outletPpl;
  fullSince=started=hal.millis();
  hal.log("Rain pump-out started\n");
}

uint64_t Controls::update(bool calibrating) {
  // Include the final interval before float or supply qualification drops a drive.
  const bool wasFilling=valve.command;
  const auto sampleTime=hal.millis();
  if (pump.command && !flow.settings.outlet) flow.outlet.estimate(sampleTime,flow.settings.timing.drain);
  if (valve.command && !flow.settings.inlet) flow.inlet.estimate(sampleTime,flow.settings.timing.fill);
  qualify(pump);
  qualify(valve);
  const bool ok=hal.read(Input::FieldOk);
  if (field && !ok) hal.log("24 V LOW/OFF, tank level unknown\r\n");
  field=ok;
  low=hal.read(Input::LowOk);
  high=hal.read(Input::HighOk);
  const bool warning=flow.inlet.missing, trip=flow.blocked;
  const bool inletOff=flow.inlet.off.warning, outletOff=flow.outlet.off.warning;
  flow.sample(hal,hal.millis(),valve.command,pump.command);
  if (!inletOff && flow.inlet.off.warning) hal.log("Warning: inlet flow with valve off\n");
  if (!outletOff && flow.outlet.off.warning) hal.log("Warning: outlet flow with pump off\n");
  const bool reliable=field && (low || high) && !flow.inlet.missing && !flow.blocked && !stopFlowTrip;
  const auto rain=level.observe(hal.millis(),flow.settings.usableMl,reliable,!low,!high,wasFilling,
                                flow.inlet.microlitres,flow.outlet.microlitres);
  if (rain) credit.add(rain);
  const bool valid=reliable && flow.settings.inlet && flow.settings.outlet;
  flow.rain.observe(valid,!high,hal.millis(),flow.inlet.microlitres,flow.outlet.microlitres);
  if (!warning && flow.inlet.missing) hal.log("Warning: no inlet flow\n");
  if (!trip && flow.blocked) {
    stop();
    hal.log("Error: no outlet flow, outputs stopped\n");
  } else if (draining()) {
    // The high contact closes when the level falls below full. The low
    // contact, supply and no-flow protection always take precedence.
    if (!pump.command) {
      if (field && !low) alerts.record(Alert::LowStop,hal.millis());
      stop();
      hal.log("Rain pump-out interrupted\n");
    } else if (flow.settings.protection.rainMinutes!=ProtectionSettings::unlimitedMinutes &&
               sampleTime-pump.commandedAt>=flow.settings.protection.rainMinutes*60000u) {
      rainLimitTrip=true;
      stop();
      hal.log("Error: rain pump time limit\n");
    } else if (high && (!flow.settings.outlet || extended())) {
      stop();
      hal.log("Rain pump-out complete\n");
    } else if (!flow.settings.outlet && !remaining(hal.millis())) {
      rainTimeoutTrip=true;
      stop();
      hal.log("Error: tank still full at rain timeout\n");
    }
  } else if (!calibrating && active()) {
    // Test may command both channels. Stop both on either deadline.
    fillTimeout=valve.expired(sampleTime);
    drainTimeout=pump.expired(sampleTime);
    // A deadline wins a same-sample tie. Never use timed estimates as flow evidence.
    fillVolumeTrip=!fillTimeout && valve.volumeReached(flow.inlet.pulses);
    drainVolumeTrip=!drainTimeout && pump.volumeReached(flow.outlet.pulses);
    if (fillTimeout || drainTimeout || fillVolumeTrip || drainVolumeTrip) {
      stop();
      if (fillVolumeTrip) hal.log("Error: fill volume limit\n");
      if (drainVolumeTrip) hal.log("Error: drain volume limit\n");
      if (fillTimeout) hal.log("Error: fill timeout\n");
      if (drainTimeout) hal.log("Error: drain timeout\n");
    }
  }
  const auto now=hal.millis();
  // A sustained high float while pumping is evidence of possible overflow,
  // not a direct measurement of rain, spill or a defective float.
  if (!draining() || high) fullSince=now;
  alerts.observe(Alert::Overflow,draining() && !high &&
                 (alerts.active(Alert::Overflow) || now-fullSince>=60000),now);
  alerts.observe(Alert::InletOff,flow.inlet.off.warning,now);
  alerts.observe(Alert::OutletOff,flow.outlet.off.warning,now);
  alerts.observe(Alert::RainLimit,rainLimitTrip,now);
  alerts.observe(Alert::FillVolume,fillVolumeTrip,now);
  alerts.observe(Alert::DrainVolume,drainVolumeTrip,now);
  alerts.observe(Alert::FillTimeout,fillTimeout,now);
  alerts.observe(Alert::DrainTimeout,drainTimeout,now);
  alerts.observe(Alert::StopFlow,stopFlowTrip,now);
  alerts.observe(Alert::Refill,refillTrip,now);
  alerts.observe(Alert::Supply,!field,now);
  alerts.observe(Alert::Floats,field && !low && !high,now);
  alerts.observe(Alert::Inlet,flow.inlet.missing,now);
  alerts.observe(Alert::Outlet,flow.blocked,now);
  alerts.observe(Alert::Timeout,rainTimeoutTrip,now);
  alerts.observe(Alert::StillFull,extended(),now);
  return rain;
}

Alert Controls::primaryTrip() const {
  if (fillVolumeTrip) return Alert::FillVolume;
  if (drainVolumeTrip) return Alert::DrainVolume;
  if (fillTimeout) return Alert::FillTimeout;
  if (drainTimeout) return Alert::DrainTimeout;
  if (stopFlowTrip) return Alert::StopFlow;
  if (refillTrip) return Alert::Refill;
  if (flow.blocked) return Alert::Outlet;
  if (rainLimitTrip) return Alert::RainLimit;
  return Alert::Timeout; // Called only when tripped().
}

void Controls::acknowledge(Alert code) {
  switch (code) {
    case Alert::InletOff: flow.inlet.off.clear(flow.inlet.pulses); break;
    case Alert::OutletOff: flow.outlet.off.clear(flow.outlet.pulses); break;
    case Alert::FillVolume: fillVolumeTrip=false; break;
    case Alert::DrainVolume: drainVolumeTrip=false; break;
    case Alert::FillTimeout: fillTimeout=false; break;
    case Alert::DrainTimeout: drainTimeout=false; break;
    case Alert::StopFlow: stopFlowTrip=false; break;
    case Alert::Refill: refillTrip=false; break;
    case Alert::Outlet: flow.blocked=false; break;
    case Alert::RainLimit: rainLimitTrip=false; break;
    case Alert::Timeout: rainTimeoutTrip=false; break;
    default: alerts.dismiss(code); return;
  }
  alerts.observe(code,false,hal.millis());
}

Severity Controls::severity() const {
  if (!field || (!low && !high) || tripped() || storageError()) return Severity::Error;
  if (alerts.active(Alert::Clock) || alerts.active(Alert::Overflow) ||
      alerts.active(Alert::Skipped) || alerts.active(Alert::Inlet) || alerts.active(Alert::StillFull) ||
      flow.inlet.off.warning || flow.outlet.off.warning) return Severity::Warning;
  return Severity::Normal;
}

const char* Controls::message() const {
  if (!field) return "24 V LOW / OFF";
  if (!low && !high) return "FLOAT CONFLICT";
  if (tripped()) return AlertEntry{primaryTrip(),0,true,0}.text();
  if (storageError()) return "SAVE FAILED";
  if (alerts.active(Alert::Overflow)) return "POSSIBLE OVERFLOW";
  if (alerts.active(Alert::Clock)) return "CLOCK UNAVAILABLE";
  if (alerts.active(Alert::Skipped)) return "WEEKLY SKIPPED";
  if (alerts.active(Alert::StillFull)) return "STILL FULL - PUMPING";
  if (alerts.active(Alert::Inlet)) return "NO INLET FLOW";
  if (flow.inlet.off.warning) return "FLOW WITH VALVE OFF";
  if (flow.outlet.off.warning) return "FLOW WITH PUMP OFF";
  if (draining()) return "RAIN PUMP-OUT";
  if (!flow.settings.outlet) return "OUTLET CHECK OFF";
  return active() ? "TEST RUNNING" : "SYSTEM READY";
}
}
