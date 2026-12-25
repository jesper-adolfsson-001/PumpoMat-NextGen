#pragma once
#include "Hal.h"
#include <functional>
#include <string>

namespace sil {
using pumpomat::Input;
using pumpomat::Output;
using pumpomat::Meter;
using Time = uint64_t;

enum class Channel { Pump, Valve };
enum class FloatFault { Normal, StuckOpen, StuckClosed };
enum class ActuatorFault { Normal, StuckOpen, StuckClosed };
struct SensorFaults {
  static constexpr unsigned maxPercent=200;
  FloatFault floats[2]{}; // Low, high
  unsigned percent[2]{100,100}; // Inlet, outlet
  ActuatorFault actuators[2]{}; // Pump relay contacts, valve passage (Channel order)
};

// Functional timing assumptions in microseconds. Replace with bench measurements.
struct Timing {
  Time floatFilter = 250;
  Time buttonFilter = 0;
  Time flowDelay = 0;
  Time settle = 50000;
  Time relayPickup = 10000, relayRelease = 5000;
  Time valveOpen = 200000, valveClose = 200000;
};

// Integer millivolts. A powered device stays on at its minimum voltage.
struct Band {
  int minimum, restart;
  bool active(int mv, bool wasOn) const {
    return mv >= (wasOn ? minimum : restart);
  }
};

struct Thresholds {
  Band converter{9000,9500}, monitor{21200,21500};
  Band floats{12000,12000}, meters{9000,9000};
  Band relay{12000,18000}, valve{12000,18000};
  void validate() const;
};

struct Supply {
  int inputMv = 24000;
  bool usb = false, converter = true, floats = true, meters = true;
  bool fieldConnected = true, logicEnabled = true;
  int converterMv() const { return converter ? 5000 : 0; }
  int railMv() const { return (usb || converter) ? 5000 : 0; }
  bool logicOk() const { return logicEnabled && railMv() != 0; }
};

struct Circuit {
  bool contact = true, sensed = true;
  bool command = false, rearm = false;
  bool armed = false, driver = false, coil = false;
  bool engaged = false;  // Pump relay contacts closed or valve open.
};

class Board {
 public:
  using Schedule = std::function<void(Time, std::function<void()>)>;
  using Trace = std::function<void(std::string, std::string)>;
  Board(const Time& clock, Timing timing, Schedule after, Trace trace);
  Board(const Board&) = delete;
  Board& operator=(const Board&) = delete;

  static constexpr int gpio(Input pin) {
    constexpr int pins[] = {34,35,36,32,33,39};
    return pins[static_cast<unsigned>(pin)];
  }
  static constexpr int gpio(Output pin) {
    constexpr int pins[] = {16,17,19,13,14};
    return pins[static_cast<unsigned>(pin)];
  }
  static constexpr int gpio(Meter meter) { return meter == Meter::Inlet ? 26 : 25; }

  const Circuit& circuit(Channel channel) const { return circuits[static_cast<unsigned>(channel)]; }
  bool logicOk() const { return logic; }
  bool fieldOk() const { return field; }
  bool input(Input pin) const { return levels[static_cast<unsigned>(pin)]; }
  int16_t count(Meter meter) const { return counts[static_cast<unsigned>(meter)]; }
  const Supply& supply() const { return power; }
  const Thresholds& thresholds() const { return limits; }
  void configure(const Thresholds& values);
  void setVoltage(int mv);
  void setUsb(bool connected);
  void setLogic(bool healthy);
  void setInput(Input pin, bool high);
  const SensorFaults& faults() const { return faults_; }
  void setFaults(const SensorFaults& faults);
  void drive(Output pin, bool high);
  void pulse(Meter meter, uint32_t edges);
  void resetMcu();

 private:
  SensorFaults faults_;
  bool normalEngaged[2]{};
  void applyPosition(unsigned i);
  bool actualClosed[2]{true,true};
  unsigned pulseFraction[2]{};
  Supply power;
  Thresholds limits;
  void evaluatePower();
  const Time& now;
  const Timing timing;
  Schedule after;
  Trace trace;
  bool logic = true, field = true;
  bool raw[6] = {true,true,true,true,true,true};
  bool levels[6] = {true,true,true,true,true,true};
  uint64_t filterId[6]{}, motionId[2]{}, powerId = 0;
  Time safeSince[2]{};
  int16_t counts[2]{};
  Circuit circuits[2];
  void filter(unsigned index, bool target, Time delay);
  void update(unsigned index, bool rising = false);
  void change(unsigned index, const char* signal, bool& state, bool value);
};
} // namespace sil
