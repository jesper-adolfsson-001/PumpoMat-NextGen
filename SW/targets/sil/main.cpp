#include "Runtime.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace sil;

namespace {
Time number(const std::string& text) {
  Time n = 0;
  auto last = text.data() + text.size();
  auto result = std::from_chars(text.data(), last, n);
  if (result.ec != std::errc{} || result.ptr != last) throw std::invalid_argument("Expected unsigned integer");
  return n;
}

double quantity(const std::string& value) {
  double n = 0;
  auto last = value.data()+value.size();
  auto result = std::from_chars(value.data(),last,n);
  if (result.ec!=std::errc{} || result.ptr!=last || !std::isfinite(n) || n<0 || n>100000)
    throw std::invalid_argument("Expected a nonnegative rate or volume up to 100000");
  return n;
}

int voltage(Time mv) {
  if (mv > 30000) throw std::invalid_argument("Expected 0..30000 mV");
  return static_cast<int>(mv);
}

void schedule(Runtime& sim, Time time, const std::string& name, Time value) {
  const bool actuator=name=="pump-fault" || name=="valve-fault";
  if (actuator || name=="low-fault" || name=="high-fault" || name=="in-percent" || name=="out-percent") {
    const bool contact=name=="low-fault" || name=="high-fault";
    if (value>(contact || actuator ? 2u : SensorFaults::maxPercent)) throw std::invalid_argument("Invalid fault value");
    sim.at(time,[=](Runtime& r){
      auto faults=r.board().faults();
      if (contact) faults.floats[name=="high-fault"]=static_cast<FloatFault>(value);
      else if (actuator) faults.actuators[name=="valve-fault"]=static_cast<ActuatorFault>(value);
      else faults.percent[name=="out-percent"]=unsigned(value);
      r.setFaults(faults);
    });
    return;
  }
  if (name == "mv") {
    sim.at(time,[mv=voltage(value)](Runtime& r){ r.setVoltage(mv); });
    return;
  }
  if (name == "flow-in" || name == "flow-out") {
    if (value > UINT32_MAX) throw std::invalid_argument("Too many pulses");
    Meter meter = name == "flow-in" ? Meter::Inlet : Meter::Outlet;
    sim.at(time, [=](Runtime& r) { r.pulse(meter, static_cast<uint32_t>(value)); });
    return;
  }
  if (value > 1) throw std::invalid_argument("GPIO level must be 0 or 1");
  if (name == "logic-ok" || name == "freeze" || name == "usb") {
    sim.at(time, [=](Runtime& r) {
      if (name == "logic-ok") r.setLogic(value != 0);
      else if (name == "usb") r.setUsb(value != 0);
      else r.freeze(value != 0);
    });
    return;
  }
  const std::pair<const char*, Input> pins[] = {
    {"low-ok", Input::LowOk}, {"high-ok", Input::HighOk}, {"field-ok", Input::FieldOk},
    {"pump-key", Input::PumpKey}, {"valve-key", Input::ValveKey}, {"rearm-key", Input::RearmKey}
  };
  for (auto pin : pins) {
    if (pin.first == name) {
      sim.at(time, [=](Runtime& r) { r.setInput(pin.second, value != 0); });
      return;
    }
  }
  throw std::invalid_argument("Unknown signal " + name);
}

void dump(Runtime& sim) {
  for (const auto& event : sim.events()) {
    auto end = event.value.find_last_not_of("\r\n");
    std::cout << event.us << '\t' << event.source << '\t' << event.value.substr(0, end + 1) << '\n';
  }
  sim.clearEvents();
}
}  // namespace

int main(int argc, char** argv) try {
  Runtime sim;
  Thresholds limits;
  WaterConfig water;
  bool physical=false, manual=false;
  Time duration = 6000000;
  double speed = 0;
  for (int i = 1; i < argc; ++i) {
    std::string option = argv[i];
    if (option == "--help") {
      std::cout << "pumpomat_sil [--log-led] [--us duration] [--speed 0.5|1|2|10|100|max] [--at us signal value]...\n"
                   "--water [--initial litres] [--rain start_us off|light|heavy|L/min]...\n"
                   "--threshold converter|monitor|floats|meters|relay|valve minimum_mV restart_mV\n"
                   "--ramp start_us target_mV duration_us | --dip start_us target_mV duration_us\n"
                   "Faults: low-fault high-fault pump-fault (relay) valve-fault (0 normal, 1 open, 2 closed), in-percent out-percent (0..200)\n"
                   "Signals: mv (0..30000), usb logic-ok freeze low-ok high-ok field-ok valve-key rearm-key pump-key (0/1), flow-in flow-out (pulses)\n";
      return 0;
    } else if (option=="--log-led") {
      sim.logLed(true);
    } else if (option=="--water") {
      physical=true;
    } else if (option=="--initial" && i+1<argc) {
      physical=true;
      water.initial=quantity(argv[++i]);
    } else if (option=="--rain" && i+2<argc) {
      physical=true;
      const auto start = number(argv[++i]);
      const std::string mode = argv[++i];
      double rate = mode=="off" ? 0 : mode=="light" ? water.lightRain :
                    mode=="heavy" ? water.heavyRain : quantity(mode);
      sim.at(start,[rate](Runtime& r){r.setRain(rate);});
    } else if (option == "--us" && i + 1 < argc) {
      duration = number(argv[++i]);
    } else if (option == "--speed" && i + 1 < argc) {
      std::string rate = argv[++i];
      if (rate == "max") speed = 0;
      else if (rate == "0.5" || rate == "1" || rate == "2" || rate == "10" || rate == "100")
        speed = std::stod(rate);
      else throw std::invalid_argument("Unsupported speed");
    } else if (option == "--threshold" && i + 3 < argc) {
      const std::string name = argv[i+1];
      Band band{voltage(number(argv[i+2])),voltage(number(argv[i+3]))};
      if (name=="converter") limits.converter=band;
      else if (name=="monitor") limits.monitor=band;
      else if (name=="floats") limits.floats=band;
      else if (name=="meters") limits.meters=band;
      else if (name=="relay") limits.relay=band;
      else if (name=="valve") limits.valve=band;
      else throw std::invalid_argument("Unknown threshold " + name);
      i += 3;
    } else if ((option=="--ramp" || option=="--dip") && i+3 < argc) {
      const Time start = number(argv[i+1]), length = number(argv[i+3]);
      const int mv = voltage(number(argv[i+2]));
      if (!length) throw std::invalid_argument("Duration must be positive");
      sim.at(start,[=](Runtime& r){
        if (option=="--dip") r.dipTo(mv,length);
        else r.rampTo(mv,length);
      });
      i += 3;
    } else if (option == "--at" && i + 3 < argc) {
      const std::string signal=argv[i+2];
      if (signal=="low-ok" || signal=="high-ok" || signal=="flow-in" || signal=="flow-out") manual=true;
      schedule(sim, number(argv[i+1]), argv[i+2], number(argv[i+3]));
      i += 3;
    } else throw std::invalid_argument("Unknown or incomplete option " + option);
  }

  if (physical && manual) throw std::invalid_argument("Manual floats and pulses conflict with water mode");
  if (physical) sim.startWater(water);
  sim.configurePower(limits);
  using namespace std::chrono;
  auto start = steady_clock::now();
  do {
    sim.advance(std::min<Time>(speed ? 10000 : 1000000, duration - sim.now()));
    if (speed) std::this_thread::sleep_until(start + microseconds(static_cast<int64_t>(sim.now() / speed)));
    dump(sim);
  } while (sim.now() < duration);
  if (sim.water()) {
    const auto& w = sim.water()->state();
    std::cout << std::fixed << std::setprecision(6);
    auto report = [&](const char* name,double litres) {
      std::cout << sim.now() << '\t' << name << '\t' << litres << '\n';
    };
    report("tank-L",w.volume);
    report("rain-L",w.collected);
    report("inlet-L",w.supplied);
    report("outlet-L",w.pumped);
    report("leak-L",w.leaked);
    report("overflow-L",w.overflow);
  }
  std::cout << sim.now() << "\tloops\t" << sim.loops() << '\n';
  return 0;
} catch (const std::exception& e) {
  std::cerr << e.what() << '\n';
  return 1;
}
