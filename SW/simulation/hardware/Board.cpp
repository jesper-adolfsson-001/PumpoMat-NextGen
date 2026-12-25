#include "Board.h"
#include <utility>
#include <stdexcept>

namespace sil {
namespace {
constexpr const char* names[] = {"pump", "valve"};
constexpr const char* inputs[] = {"low-ok","high-ok","field-ok","valve-key","rearm-key","pump-key"};
}

Board::Board(const Time& clock, Timing config, Schedule schedule, Trace log)
    : now(clock), timing(config), after(std::move(schedule)), trace(std::move(log)) {}

void Board::change(unsigned i, const char* signal, bool& state, bool value) {
  if (value == state) return;
  state = value;
  trace(std::string(names[i]) + "-" + signal, value ? "1" : "0");
}

void Board::update(unsigned i, bool rising) {
  auto& c = circuits[i];
  const bool healthy = logic && field && c.sensed;
  if (!healthy) change(i,"armed",c.armed,false);
  if (rising) {
    // U15 samples inverted CMD on a fresh rising edge. Clear dominates.
    const bool accept = healthy && c.contact && !c.command && now-safeSince[i] >= timing.settle;
    change(i,"armed",c.armed,accept);
    trace(std::string(names[i])+"-edge",accept ? "accepted" : "rejected");
  }
  change(i,"driver",c.driver,logic && c.armed && c.command);
  // Series float removes coil power independently of the filtered clear path.
  const auto& band = i == 0 ? limits.relay : limits.valve;
  const bool powered = field && c.contact && c.driver && band.active(power.inputMv,c.coil);
  if (powered == c.coil) return;
  change(i,"coil",c.coil,powered);
  const auto id = ++motionId[i];
  if (powered == normalEngaged[i]) return;
  const auto delay = i == 0 ? (powered ? timing.relayPickup : timing.relayRelease)
                            : (powered ? timing.valveOpen : timing.valveClose);
  auto finish = [this,i,id,powered] {
    if (motionId[i]!=id) return;
    normalEngaged[i]=powered;
    applyPosition(i);
  };
  if (delay) after(delay,finish);
  else finish();
}

void Board::filter(unsigned i, bool target, Time delay) {
  const auto id = ++filterId[i];
  if (levels[i] == target) return;
  auto finish = [this,i,id,target] {
    if (id != filterId[i]) return;
    levels[i] = target;
    trace(inputs[i],target ? "1" : "0");
    if (i < 2) {
      circuits[i].sensed = target;
      if (target) safeSince[i] = now;
      update(i);
    }
  };
  if (delay) after(delay,finish);
  else finish();
}

// Keep normal pickup/release timing running behind a jam. A welded relay
// conducts when closed, while the hydraulic valve passes water when open.
void Board::applyPosition(unsigned i) {
  const auto fault=faults_.actuators[i];
  const bool pump=i==unsigned(Channel::Pump);
  const bool engaged=fault==ActuatorFault::Normal ? normalEngaged[i] :
                     fault==(pump ? ActuatorFault::StuckClosed : ActuatorFault::StuckOpen);
  change(i,pump ? "relay" : "open",circuits[i].engaged,engaged);
}

void Board::setFaults(const SensorFaults& faults) {
  for (unsigned i=0;i<2;++i) {
    if (unsigned(faults.floats[i])>unsigned(FloatFault::StuckClosed) ||
        unsigned(faults.actuators[i])>unsigned(ActuatorFault::StuckClosed) ||
        faults.percent[i]>SensorFaults::maxPercent)
      throw std::invalid_argument("Invalid contact, actuator or meter fault");
  }
  for (unsigned i=0;i<2;++i) {
    if (faults.floats[i]!=faults_.floats[i]) {
      faults_.floats[i]=faults.floats[i];
      trace(i ? "high-fault" : "low-fault",std::to_string(unsigned(faults.floats[i])));
      setInput(i ? Input::HighOk : Input::LowOk,actualClosed[i]);
    }
    if (faults.actuators[i]!=faults_.actuators[i]) {
      faults_.actuators[i]=faults.actuators[i];
      trace(i ? "valve-fault" : "pump-fault",std::to_string(unsigned(faults.actuators[i])));
      applyPosition(i);
    }
    if (faults.percent[i]!=faults_.percent[i]) {
      faults_.percent[i]=faults.percent[i];
      trace(i ? "out-percent" : "in-percent",std::to_string(faults.percent[i]));
    }
  }
}

void Board::setInput(Input pin, bool high) {
  const auto i = static_cast<unsigned>(pin);
  // Override the physical contact ahead of both the coil and GPIO filter.
  // Continue tracking real transitions so clearing a fault restores it immediately.
  if (i<2) {
    actualClosed[i]=high;
    if (faults_.floats[i]!=FloatFault::Normal) high=faults_.floats[i]==FloatFault::StuckClosed;
  }
  if (raw[i] == high) return;
  raw[i] = high;
  if (pin == Input::FieldOk) {
    power.fieldConnected = high;
    trace("field-link",high ? "1" : "0");
    evaluatePower();
  } else if (i < 2) {
    change(i,"contact",circuits[i].contact,high);
    if (high) safeSince[i] = now;
    update(i);
    filter(i,logic && power.floats && high,timing.floatFilter);
  } else {
    trace(std::string(inputs[i])+"-raw",high ? "1" : "0");
    filter(i,logic && high,timing.buttonFilter);
  }
}

void Thresholds::validate() const {
  for (const auto& b : {converter,monitor,floats,meters,relay,valve}) {
    if (b.minimum <= 0 || b.minimum > b.restart || b.restart > 30000)
      throw std::invalid_argument("Require 0 < minimum <= restart <= 30000 mV");
  }
}

void Board::configure(const Thresholds& values) {
  values.validate();
  limits = values;
  evaluatePower();
}

void Board::setVoltage(int mv) {
  if (mv < 0 || mv > 30000) throw std::invalid_argument("Input must be 0..30000 mV");
  if (mv == power.inputMv) return;
  power.inputMv = mv;
  trace("input-mV",std::to_string(mv));
  evaluatePower();
}

void Board::setUsb(bool connected) {
  if (power.usb == connected) return;
  power.usb = connected;
  trace("usb",connected ? "1" : "0");
  evaluatePower();
}

void Board::setLogic(bool healthy) {
  power.logicEnabled = healthy;
  evaluatePower();
}

void Board::evaluatePower() {
  // The manual field link is downstream of the converter tap.
  const int mv = power.fieldConnected ? power.inputMv : 0;
  auto transition = [this](const char* name, bool& state, bool next) {
    if (state == next) return false;
    state = next;
    trace(name,next ? "1" : "0");
    return true;
  };
  transition("converter-5v",power.converter,limits.converter.active(power.inputMv,power.converter));
  const bool logicChange = transition("logic-3v3",logic,power.logicOk());
  const bool fieldChange = transition("field-24v",field,limits.monitor.active(mv,field));
  const bool floatChange = transition("float-supply",power.floats,limits.floats.active(mv,power.floats));
  if (transition("meter-supply",power.meters,limits.meters.active(mv,power.meters)))
    ++powerId;

  // Repeated voltage samples must not postpone a pending filter or movement.
  if (logicChange || fieldChange) filter(2,logic && field,0);
  for (unsigned i=0;i<2;++i) {
    if (logicChange || fieldChange) safeSince[i] = now;
    update(i);
    if (logicChange || floatChange)
      filter(i,logic && power.floats && raw[i],logic ? timing.floatFilter : 0);
  }
  if (logicChange) {
    for (unsigned i=3;i<6;++i) filter(i,logic && raw[i],0);
    if (!logic) resetMcu();
  }
}

void Board::resetMcu() {
  for (auto pin : {Output::Pump,Output::Valve,Output::PumpRearm,Output::ValveRearm})
    drive(pin,false);
  counts[0] = counts[1] = 0;
  ++powerId;
}

void Board::drive(Output pin, bool high) {
  if (pin == Output::Led) return;
  const unsigned i = (pin == Output::Pump || pin == Output::PumpRearm) ? 0 : 1;
  auto& c = circuits[i];
  high = high && logic;
  const bool arm = pin == Output::PumpRearm || pin == Output::ValveRearm;
  const bool rising = arm && high && !c.rearm;
  if (arm) change(i,"arm-pin",c.rearm,high);
  else change(i,"cmd-pin",c.command,high);
  update(i,rising);
}

void Board::pulse(Meter meter, uint32_t edges) {
  if (!logic || !power.meters || !edges) return;
  const auto i=static_cast<unsigned>(meter);
  // Fractional edges survive single-pulse batches, stops and percentage changes.
  const auto scaled=uint64_t(edges)*faults_.percent[i]+pulseFraction[i];
  const auto reported=scaled/100;
  pulseFraction[i]=unsigned(scaled%100);
  if (!reported) return;
  auto deliver = [this,meter,reported,id=powerId] {
    if (id != powerId) return;
    auto& count = counts[static_cast<unsigned>(meter)];
    count = static_cast<int16_t>((count + reported % pumpomat::counterLimit) % pumpomat::counterLimit);
    trace(meter == Meter::Inlet ? "pcnt-in" : "pcnt-out",std::to_string(count));
  };
  if (timing.flowDelay) after(timing.flowDelay,deliver);
  else deliver();
}
} // namespace sil
