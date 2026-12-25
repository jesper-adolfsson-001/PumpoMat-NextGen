#include "Watering.h"
#include "Controls.h"

namespace pumpomat {
const char* Watering::description(Result reason) {
  switch (reason) {
    case Result::Complete: return "Target reached";
    case Result::Cancelled: return "Stopped by user";
    case Result::RefillLimit: return "Refill limit reached";
    case Result::Supply: return "24 V low or off";
    case Result::NoFlow: return "No outlet flow";
    case Result::FillVolume: return "Fill volume limit";
    case Result::DrainVolume: return "Drain volume limit";
    case Result::FillTimeout: return "Fill timeout";
    case Result::DrainTimeout: return "Drain timeout";
    case Result::Timeout: return "Time limit reached";
    case Result::Trip: return "Check alerts";
    case Result::Interlock: return "Interlock blocked";
    case Result::StillFlowing: return "Flow after stop";
    case Result::Busy: return "Controller busy";
    default: return "Ready";
  }
}

Watering::Result Watering::check(const Controls& c,unsigned litres) {
  if (c.active() || c.draining()) return Result::Busy;
  if (!c.flow.settings.outlet && uint64_t(litres)*c.flow.settings.timing.drain>maxDuration) return Result::Timeout;
  if (!c.field) return Result::Supply;
  if (c.tripped()) return Result::Trip;
  if (!c.low) return c.high && c.valve.ready ? Result::None : Result::Interlock;
  return c.pump.ready ? Result::None : Result::Interlock;
}

void Watering::finish(uint32_t now, Result reason) {
  finishedAt=now;
  state=State::Finished;
  result=reason;
  rateTenths=0;
}

void Watering::start(Controls& c,unsigned litres,uint32_t now,bool automatic,bool waitForRelease) {
  const auto& cfg=c.flow.settings;
  if (active() || !litres || litres>cfg.runLimit) return;
  *this=Watering{};
  scheduled=automatic;
  // Budget for an empty tank, refill transitions and slower measured flow.
  const uint64_t estimate=uint64_t(litres+50)*cfg.timing.fill+uint64_t(litres)*cfg.timing.drain;
  const auto budget=estimate+estimate/2+120000;
  timeout=budget<maxDuration ? maxDuration : budget>14400000 ? 14400000u : uint32_t(budget);
  target=litres;
  timed=!c.flow.settings.outlet;
  const auto reason=check(c,litres);
  if (reason!=Result::None) { finish(now,reason); return; }
  calibration=c.flow.settings.outletPpl;
  baseline=previous=c.flow.outlet.pulses;
  inletStart=lastIn=c.flow.inlet.microlitres;
  started=now;
  // The panel Start key shares the pump interlock. Preparing waits for
  // all keys to be released before selecting and arming either output.
  if (waitForRelease || !c.low) state=State::Preparing;
  else beginPump(c,now);
}

const char* Watering::status() const {
  switch (state) {
    case State::Idle: return "Idle";
    case State::Preparing: return "Preparing";
    case State::Refilling: return "Refilling";
    case State::Pumping: return timed ? "Timed watering" : "Watering";
    case State::Stopping: return closingValve ? "Checking valve" : "Checking stop";
    default: return timed && result==Result::Complete ? "Timer finished" : description(result);
  }
}

void Watering::beginPump(Controls& c,uint32_t now) {
  if (!c.low || !c.startPump()) return stopStage(c,now,Result::Interlock);
  sampled=c.pump.commandedAt;
  rateBase=c.flow.outlet.pulses;
  state=State::Pumping;
}

void Watering::beginFill(Controls& c,uint32_t now) {
  if (++refills>maxRefills) return stopStage(c,now,Result::RefillLimit);
  if (!c.high || !c.startValve()) return stopStage(c,now,Result::Interlock);
  fillStart=c.flow.inlet.microlitres;
  // Use the remaining dose, with a small margin for float and pump run-on.
  fillGoal=uint64_t(target*1000-deliveredMl)*1000+250000;
  missingSince=c.valve.commandedAt;
  state=State::Refilling;
}

void Watering::stopStage(Controls& c,uint32_t now,Result reason) {
  c.stop();
  if (reason==Result::Timeout) c.alerts.record(Alert::JobTimeout,now);
  if (reason==Result::RefillLimit) c.refillTrip=true;
  if (reason==Result::StillFlowing) c.stopFlowTrip=true;
  if (state==State::Stopping && reason!=Result::StillFlowing && now-stopped<1000) {
    result=reason;
    return;
  }
  if (!active() || state==State::Stopping || state==State::Preparing || reason==Result::StillFlowing)
    return finish(now,reason);
  closingValve=state==State::Refilling;
  if (timed && !closingValve && reason!=Result::None) return finish(now,reason);
  result=reason;
  state=State::Stopping;
  stopped=now;
  rateTenths=0;
}

void Watering::update(Controls& c,uint32_t now,bool cancel,bool keysReleased) {
  if (!active()) return;
  const auto& flow=c.flow;
  const auto total=flow.outlet.pulses, in=flow.inlet.microlitres;
  const bool outChanged=total!=previous, inChanged=in!=lastIn;
  previous=total;
  lastIn=in;
  const bool pumping=state==State::Pumping;
  const bool stopping=state==State::Stopping;
  const bool filling=state==State::Refilling;
  const auto pulses=total-baseline;
  if (timed && pumping) {
    // Only commanded pump time counts, including across clock wrap.
    const auto elapsed=pumpMs+(now-c.pump.commandedAt);
    deliveredMl=unsigned(uint64_t(elapsed)*1000/flow.settings.timing.drain);
    rateTenths=600000/flow.settings.timing.drain;
    if (!c.low) pumpMs=elapsed;
  } else if (!timed && outChanged && (pumping || (stopping && !closingValve))) {
    deliveredMl=unsigned(pulses*1000/calibration);
  }
  const bool reached=timed ? deliveredMl>=target*1000 : pulses>=uint64_t(target)*calibration;
  // Allow brief run-on only on the channel just stopped. Never credit outlet
  // pulses during refill, or restart after unexplained flow.
  const bool runOn=stopping && now-stopped<500;
  if ((outChanged && !pumping && !(runOn && !closingValve)) ||
      (refills && inChanged && !filling && !(runOn && closingValve)))
    return stopStage(c,now,Result::StillFlowing);

  if (stopping && result!=Result::None) {
    if (now-stopped>=1000) finish(now,result);
    return;
  }
  if (c.fillVolumeTrip) return stopStage(c,now,Result::FillVolume);
  if (c.drainVolumeTrip) return stopStage(c,now,Result::DrainVolume);
  if (c.fillTimeout) return stopStage(c,now,Result::FillTimeout);
  if (c.drainTimeout) return stopStage(c,now,Result::DrainTimeout);
  if (cancel) return stopStage(c,now,Result::Cancelled);
  if (!c.field) return stopStage(c,now,Result::Supply);
  if (flow.blocked) return stopStage(c,now,Result::NoFlow);
  if (c.tripped() || (!c.low && !c.high)) return stopStage(c,now,Result::Trip);
  if (pumping && reached) return stopStage(c,now,Result::Complete);
  if (now-started>=timeout) return stopStage(c,now,Result::Timeout);

  if (pumping) {
    if (!c.low) return stopStage(c,now,Result::None);
    if (!c.pump.command) return stopStage(c,now,Result::Interlock);
    const uint32_t interval=now-sampled;
    if (!timed && interval>=500) {
      rateTenths=unsigned((total-rateBase)*600000/(uint64_t(calibration)*interval));
      sampled=now;
      rateBase=total;
    }
    return;
  }
  if (filling) {
    if (!flow.inlet.missing) missingSince=now;
    // Keep the inlet warning, but bound unattended valve time without evidence of flow.
    if (now-missingSince>=flow.settings.seconds*1000u ||
        in-inletStart>=uint64_t(target)*1000000+reserveUl ||
        (!c.low && in-fillStart>=reserveUl))
      return stopStage(c,now,Result::RefillLimit);
    if (!c.high || (c.pump.ready && in-fillStart>=fillGoal))
      return stopStage(c,now,Result::None);
    if (!c.valve.command) return stopStage(c,now,Result::Interlock);
    return;
  }
  if (stopping && now-stopped<1000) return;
  if (reached) return finish(now,Result::Complete);
  if (!keysReleased) return;
  if (closingValve && !c.pump.ready) return stopStage(c,now,Result::Interlock);
  if (c.low) beginPump(c,now);
  else beginFill(c,now);
}
}
