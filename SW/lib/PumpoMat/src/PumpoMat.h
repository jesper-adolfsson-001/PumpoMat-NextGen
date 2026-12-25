#pragma once
#include "Dashboard.h"
#include "Network.h"

namespace pumpomat {
class Application {
 public:
  explicit Application(Hal& target, Network* net=nullptr)
    : hal(target), control(target), dashboard(target.display()), network(net) {}
  void attachNetwork(Network& net) { network=&net; }
  void setup();
  void loop();
#ifdef PUMPOMAT_SIL
  bool resetSimulationHistory(int64_t utc);
  void flushSimulationAlerts() { control.alerts.checkpoint(hal,hal.millis(),true); }
  const AlertLog& alertHistory() const { return control.alerts; }
#endif
 private:
  Hal& hal;
  Controls control;
  Watering job;
  Dashboard dashboard;
  Network* network;
  Navigation nav;
  Keys keys;
  StatusLight light;
  uint32_t lastAction=0, repeatAt=0, heldSince=0;
  bool remoteTest=false;
  uint32_t lastKey=0;
  unsigned brightness=0;
  bool asleep=false,waking=false;
  int64_t lastUtc=-1;
  bool lastZone=false;
  Schedule schedule;
  uint32_t clockChanged=0;
  int zoneMinutes=0;
  uint32_t skippedAt=0;
  void updateCalendar();
  void updateAlertClock();
  void skipped();
  void tickSchedule(bool idle);
  void finishSchedule();
  void playIntro();
  enum class Reset { None, Rain, Factory };
  bool persist(const MeterSettings& settings,const CalibrationResult& calibration,Reset reset=Reset::None);
  void factoryReset();
  void save(const MeterSettings& settings,const CalibrationResult& calibration);
  void navigate(unsigned edges,unsigned step=1);
  void startWatering(unsigned litres);
  void dispatch(Command cmd);
  void publish();
  void refresh();
};
}
