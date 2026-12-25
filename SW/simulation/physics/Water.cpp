#include "Water.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace sil {
namespace {
int64_t milli(double value) {
  if (!std::isfinite(value) || value < 0 || value > 100000)
    throw std::invalid_argument("Volume or rate outside 0..100000");
  return std::llround(value * 1000);
}
int64_t volumeUnits(double litres) { return milli(litres) * 60000; }
}

void WaterConfig::validate() const {
  const auto c = milli(capacity), lo = milli(low), hi = milli(high), h = milli(hysteresis);
  if (!c || milli(initial)>c || hi>c || !h || lo+2*h>=hi)
    throw std::invalid_argument("Check capacity, starting volume and float positions. Allow room for both hysteresis bands.");
  for (auto rate : {inlet,pump,leak,lightRain,heavyRain}) milli(rate);
  if (inletPulses<1 || outletPulses<1 || inletPulses>1000000 || outletPulses>1000000 ||
      startupMs<0 || floatDelayMs<0)
    throw std::invalid_argument("Invalid meter calibration or delay");
}

Water::Water(const WaterConfig& config) : cfg(config) {
  cfg.validate();
  capacity = volumeUnits(cfg.capacity);
  stored = volumeUnits(cfg.initial);
  low = volumeUnits(cfg.low);
  high = volumeUnits(cfg.high);
  band = volumeUnits(cfg.hysteresis);
  inlet = milli(cfg.inlet);
  pump = milli(cfg.pump);
  leak = milli(cfg.leak);
  view.volume = double(stored)/units;
  view.lowClosed = stored>low;
  view.highClosed = stored<high;
}

void Water::setRates(double inletLpm,double pumpLpm,double leakLpm) {
  const auto in=milli(inletLpm), out=milli(pumpLpm), lost=milli(leakLpm);
  inlet=in;
  pump=out;
  leak=lost;
}

void Water::setRain(double rate) {
  rain = milli(rate);
  view.rain = rain/1000.;
}

void Water::connect(Board& board) const {
  board.setInput(Input::LowOk,view.lowClosed);
  board.setInput(Input::HighOk,view.highClosed);
}

void Water::updateFloat(Board& board, Input pin, bool target, bool& closed, int& delay) {
  if (closed==target) { delay=0; return; }
  if (delay < cfg.floatDelayMs) { ++delay; return; }
  delay=0;
  closed=target;
  board.setInput(pin,closed);
}

void Water::meter(Board& board, Meter pin, int64_t amount, int calibration, int64_t& phase) {
  phase += amount*calibration;
  const auto edges = phase/units;
  phase %= units;
  if (edges) board.pulse(pin,static_cast<uint32_t>(edges));
}

void Water::tick(Board& board) {
  const auto in = board.circuit(Channel::Valve).engaged ? inlet : 0;
  const bool relay = board.circuit(Channel::Pump).engaged;
  if (!relay) startup = 0;
  view.starting = relay && startup < cfg.startupMs;
  if (view.starting) ++startup;
  const auto requested = relay && !view.starting ? pump : 0;

  // Rain enters directly. Pump takes priority over the leak at the empty boundary.
  stored += in + rain;
  const auto out = std::min(requested,stored);
  stored -= out;
  const auto lost = std::min(leak,stored);
  stored -= lost;
  const auto spill = std::max<int64_t>(0,stored-capacity);
  stored -= spill;
  supplied += in;
  pumped += out;
  leaked += lost;
  collected += rain;
  overflow += spill;
  view.dry = requested>out;
  view.volume = double(stored)/units;
  view.inlet = in/1000.;
  view.outlet = out/1000.;
  view.leak = lost/1000.;
  view.spill = spill/1000.;
  view.supplied = double(supplied)/units;
  view.pumped = double(pumped)/units;
  view.leaked = double(leaked)/units;
  view.collected = double(collected)/units;
  view.overflow = double(overflow)/units;

  meter(board,Meter::Inlet,in,cfg.inletPulses,inletPhase);
  meter(board,Meter::Outlet,out,cfg.outletPulses,outletPhase);
  updateFloat(board,Input::LowOk,view.lowClosed ? stored>low : stored>=low+band,
              view.lowClosed,lowDelay);
  updateFloat(board,Input::HighOk,view.highClosed ? stored<high : stored<=high-band,
              view.highClosed,highDelay);
}
} // namespace sil
