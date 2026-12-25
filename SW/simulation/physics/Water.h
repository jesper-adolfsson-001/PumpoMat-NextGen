#pragma once
#include "Board.h"

namespace sil {

// Volumes in litres, rates in litres/minute, delays in milliseconds.
struct WaterConfig {
  double capacity = 300, initial = 150;
  double low = 30, high = 270, hysteresis = 5;
  double inlet = 30, pump = 50, leak = 0;
  double lightRain = 5, heavyRain = 80;
  int inletPulses = 660, outletPulses = 450;
  int startupMs = 500, floatDelayMs = 20;
  void validate() const;
};

struct WaterState {
  double volume = 0, inlet = 0, outlet = 0, rain = 0, leak = 0, spill = 0;
  double supplied = 0, pumped = 0, collected = 0, leaked = 0, overflow = 0;
  bool lowClosed = true, highClosed = true;
  bool starting = false, dry = false;
};

class Water {
 public:
  explicit Water(const WaterConfig& config);
  const WaterConfig& config() const { return cfg; }
  const WaterState& state() const { return view; }
  void setRain(double litresPerMinute);
  // Override rates without rebuilding the tank or losing meter phase.
  void setRates(double inletLpm,double pumpLpm,double leakLpm);
  double inletRate() const { return inlet/1000.; }
  double pumpRate() const { return pump/1000.; }
  double leakRate() const { return leak/1000.; }
  void connect(Board& board) const;
  void tick(Board& board);

 private:
  // One millilitre per minute for one millisecond is 1/60,000,000 litre.
  // Integer integration also preserves partial meter pulses across stops.
  static constexpr int64_t units = 60000000;
  WaterConfig cfg;
  WaterState view;
  int64_t stored, capacity, low, high, band;
  int64_t inlet, pump, leak, rain = 0;
  int64_t supplied = 0, pumped = 0, collected = 0, leaked = 0, overflow = 0;
  int64_t inletPhase = 0, outletPhase = 0;
  int startup = 0, lowDelay = 0, highDelay = 0;
  void updateFloat(Board& board, Input pin, bool target, bool& closed, int& delay);
  void meter(Board& board, Meter pin, int64_t amount, int calibration, int64_t& phase);
};
} // namespace sil
