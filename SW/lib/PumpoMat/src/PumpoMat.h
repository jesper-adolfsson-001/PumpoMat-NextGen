#pragma once
#include "Dashboard.h"
#include "OtaMaintenance.h"
#include "Stats.h"
#include "Network.h"
#include "RainForecast.h"

namespace pumpomat {
class Application {
 public:
  explicit Application(Hal& target, Network* net=nullptr)
    : hal(target), control(target), dashboard(target.display()), network(net) {}
  void attachNetwork(Network& net) { network=&net; applyZone(); forecastDirty=true; }
  // A request captures the revision before leaving the controller thread.
  bool resolveZone(unsigned id);
  unsigned weatherRevision() const { return weatherGeneration; }
  void setEt0Week(const Et0Week& week) {
    schedule.et0=week;
    referencesDirty=true;
    forecastDirty=true;
    dashboard.invalidate();
  }
  bool acceptRainForecast(unsigned revision,const RainForecast& snapshot) {
    if (revision!=weatherGeneration || !weatherPolicy.enabled) return false;
    replaceForecast(snapshot);
    return true;
  }
  // Refresh and publication run on the controller thread, in that order.
  const ForecastResult& currentRain(int64_t utc);
  const MeterSettings& forecastSettings() const { return control.flow.settings; }
  unsigned lastWateringDay() const { return schedule.last.day; }
  void forecastStatusChanged() { if (nav.page==Page::Weather || nav.page==Page::NextWatering ||
      (nav.page==Page::Stats && dashboard.stats.screen==StatsView::Forecast)) dashboard.invalidate(); }
  bool settingsFault() const { return control.storageError(); }
#ifdef PUMPOMAT_SIL
  uint32_t statisticsDay() const { return eventDay(); }
  bool statisticsPending() const { return pendingCount!=0; }
  bool statisticsWarning() const { return control.statsWarning; }
  const RainForecast& weatherSnapshot() const { return weather; }
  unsigned scheduleVersion() const { return scheduleRevision; }
  uint64_t wateringDebt() const { return control.balance.debtUl; }
  Et0Target weeklyTarget(const MeterSettings& cfg) const { return schedule.target(cfg); }
  DosePreview previewSchedule(const MeterSettings& settings) const;
  bool scheduleIdle() const;
  bool acknowledgeWeb(unsigned age);
  bool requestMaintenance(Page page);
  const char* maintenanceState() const;
  bool saveSchedule(MeterSettings settings);
  // Synthetic tests may supply a policy without configuring a real location.
  void setRainForecast(const ForecastPolicy& policy,const RainForecast& snapshot) {
    weatherPolicy=policy;
    replaceForecast(snapshot);
  }
#endif
  void readStatistics(StatsView& view) const;
  bool localApprovalRequired() const { return localApproval; }
  OtaMaintenance& firmwareUpdate() { return update; }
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
  bool localApproval=true;
  OtaMaintenance update;
  OtaMaintenance::Reason updateBlock(bool shifted,uint32_t now) const;
  bool serviceUpdate(uint32_t now,bool shifted,unsigned& edges,Command& remote);
  Navigation nav;
  unsigned manualLitres=MeterRecord::defaultDose;
  Keys keys;
  StatusLight light;
  bool repeatNext=false;
  uint32_t lastAction=0, repeatAt=0, heldSince=0;
  bool remoteTest=false;
  uint32_t lastKey=0;
  unsigned brightness=0;
  bool asleep=false,waking=false;
  int64_t lastUtc=-1;
  unsigned lastZone=0;
  void applyZone();
  Schedule schedule;
  ForecastPolicy weatherPolicy;
  unsigned weatherGeneration=0;
  RainForecast weather;
  int64_t homeUtc=0;
  void replaceForecast(const RainForecast& snapshot) {
    weather=snapshot;
    homeUtc=0;
    forecastDirty=true;
  }
  ForecastResult rainForStart(unsigned day,unsigned minute) const;
  bool forecastDirty=true;
  StatsClaim claim;
  Occurrence missedWhileRunning;
  uint64_t drainStartUl=0;
  uint32_t savedMl=0, balanceFailedAt=0;
  bool balanceDirty=false, balanceRetry=false;
  DeliveryRecord delivery;
  uint64_t tapUl=0;
  uint32_t deliveryDay=0,manualBoundaryMl=0;
  bool undated=false;
  struct Event {
    uint32_t day,area10,receipt;
    StatsDelta delta;
    uint32_t collectArea10; // Snapshot both areas for queued rain discharges.
  };
  Event pending[8];
  unsigned pendingCount=0;
  uint32_t failedAt=0;
  uint32_t eventDay() const { return schedule.minute<0 ? 0 : schedule.today; }
  void accountDrain(uint32_t day);
  void accountDelivery(uint32_t day,uint32_t area10,uint32_t receipt,uint32_t ml,
                       uint32_t tapMl,bool scheduled,bool timed,bool tapTimed,uint8_t flags);
  void queueEvent(Event event);
  void accountSchedule();
  void flushStats(uint32_t now);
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
#ifdef PUMPOMAT_SIL
  unsigned scheduleRevision=0;
  bool webPrompt=false;
#endif
  WateringBalance balanceFor(const MeterSettings& settings,Reset reset) const;
  bool applySettings(const MeterSettings& settings,const CalibrationResult& calibration);
  bool persist(const MeterSettings& settings,const CalibrationResult& calibration,Reset reset=Reset::None);
  uint32_t referenceDay=0;
  bool referencesDirty=false,referenceRetry=false,referenceActive=false;
  void logReferences(uint32_t now);
  void clearStatistics();
  void factoryReset();
  void save(const MeterSettings& settings,const CalibrationResult& calibration);
  void wifiInput(bool left,bool middle,bool right);
  void navigate(unsigned edges,unsigned step=1);
  void startWatering(unsigned litres);
  void enterTest();
  void dispatch(Command cmd);
  void publish();
  void refresh();
};
}
