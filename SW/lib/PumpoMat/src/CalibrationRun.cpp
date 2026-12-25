#include "CalibrationRun.h"

namespace pumpomat {
const char* CalibrationRun::blocked(const Controls& c,const MeterSettings& draft) {
  if (draft!=c.flow.settings) return "Save edits first";
  if (!draft.inlet && !draft.usableMl) return "Set usable tank first";
  if (c.active() || c.draining()) return "Controller busy";
  return c.severity()==Severity::Error ? c.message() : nullptr;
}

void CalibrationRun::begin(uint32_t now) {
  *this=CalibrationRun{};
  stage=Stage::Prepare;
  since=now;
}

void CalibrationRun::fail(Controls& c,uint32_t now,const char* reason) {
  c.stop();
  error=reason;
  stage=Stage::Failed;
  if (reason) c.alerts.record(Alert::Calibration,now);
}

void CalibrationRun::start(Controls& c,Stage next,uint32_t now) {
  stage=next;
  settling=false;
  inBase=c.flow.inlet.pulses;
  outBase=c.flow.outlet.pulses;
  const bool filling=stage==Stage::Prime || stage==Stage::Fill;
  if (!(filling ? c.startValve() : c.startPump())) fail(c,now,"Interlock blocked");
  else since=(filling ? c.valve : c.pump).commandedAt;
}

void CalibrationRun::update(Controls& c,uint32_t now,bool cancel,bool keysReleased) {
  if (!active()) return;
  if (cancel) return fail(c,now,nullptr);
  if (c.severity()==Severity::Error || c.flow.inlet.missing) return fail(c,now,c.message());
  const auto elapsed=now-since;
  if (stage==Stage::Prepare) {
    // Establish the same falling low-float edge on both drains, even
    // when starting below the float or inside its hysteresis band.
    // Start shares the pump key. At high SIL speed a click can outlast
    // the preparation delay. Wait for debounced release before either drive.
    if (keysReleased && elapsed>=500) start(c,c.low ? Stage::Drain : Stage::Prime,now);
    return;
  }
  const auto& cfg=c.flow.settings;
  auto& tank=result.tank;
  const bool filling=stage==Stage::Prime || stage==Stage::Fill;
  const auto in=c.flow.inlet.pulses-inBase,out=c.flow.outlet.pulses-outBase;
  if (filling ? out : in) return fail(c,now,"Unexpected flow");
  if (stage==Stage::Fill) inlet=in;
  if (stage==Stage::Measure) outlet=out;
  const auto count=filling ? in : out;
  const bool reached=stage==Stage::Prime ? c.low : filling ? !c.high : !c.low;
  if (!settling) {
    if (elapsed>=1800000u) return fail(c,now,"Float time limit");
    if (!reached) {
      if (!(filling ? c.valve.command : c.pump.command)) fail(c,now,"Output interrupted");
      return;
    }
    if (stage==Stage::Fill) tank.fillMs=elapsed;
    if (stage==Stage::Measure) tank.drainMs=elapsed;
    c.stop();
    settling=true;
    since=now;
    previous=count;
    return;
  }
  if (!reached) return fail(c,now,"Unstable float");
  // Count run-on, then require half a second of quiet before switching.
  if (elapsed>=500 && count!=previous) {
    c.stopFlowTrip=true;
    return fail(c,now,"Flow after stop");
  }
  previous=count;
  if (elapsed<1000) return;
  if (stage==Stage::Prime) return start(c,Stage::Drain,now);
  if (stage==Stage::Drain) return start(c,Stage::Fill,now);
  if ((filling ? cfg.inlet : cfg.outlet) && !count) return fail(c,now,"No meter pulses");
  if (stage==Stage::Fill) {
    // A timed estimate would use the very rate we are trying to calibrate.
    tank.usableMl=cfg.inlet ? (inlet*1000+cfg.inletPpl/2)/cfg.inletPpl : cfg.usableMl;
    result.info.usedPreset=!cfg.inlet;
    if (!tank.usableMl || tank.usableMl>MeterSettings::maxUsableMl)
      return fail(c,now,"Invalid tank volume");
    if (!FlowTiming::rate(tank.fillMs,tank.usableMl,0)) return fail(c,now,"Invalid fill timing");
    return start(c,Stage::Measure,now);
  }
  if (!FlowTiming::rate(tank.drainMs,tank.usableMl,0)) return fail(c,now,"Invalid drain timing");
  if (cfg.outlet) {
    // Use the unrounded inlet measurement when both meters are enabled.
    const auto numerator=outlet*(cfg.inlet ? cfg.inletPpl : 1000u);
    const auto denominator=cfg.inlet ? inlet : tank.usableMl;
    const auto rounded=(numerator+denominator/2)/denominator;
    if (!rounded || rounded>MeterSettings::maxPpl) return fail(c,now,"Outside 1-9999 P/L");
    result.info.outletPpl=unsigned(rounded);
  }
  stage=Stage::Review;
}
}
