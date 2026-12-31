#pragma once
#include <stdint.h>
#include "Weekly.h"

namespace pumpomat {
enum class Command { None, Water, TimedWater, EnterTest, Stop, Rearm, PumpOn, PumpOff, ValveOn, ValveOff };

// Single owner. Adapters deliver requests between controller iterations.
// HTTP 202 confirms queuing only. The controller still checks every interlock.
struct Network {
  uint32_t activeAlerts=0,latestAlert=0;
  Command pending = Command::None;
  bool manualAllowed=false,manualBusy=false,calibrating=false,testAllowed=false;
  unsigned pendingLitres=0,requested=0,delivered=0;
  unsigned manualEpoch=0,manualDefault=0;
  const char* manualStatus="Idle";
  bool jobTimed=false,weeklyEnabled=false,weeklyJob=false;
  unsigned drainMsPerL=0,runLimit=0;
  int tankPercent=-1;
  unsigned rainCreditMl=0;
  DosePreview forecast;
  // Published with the same controller iteration as the legacy status fields.
  unsigned usableMl=0,inletRate10=0,outletRate10=0,credit10=0,nextDepth100=0;
  unsigned lastDay=0,lastMinute=0,lastMl=0,lastDepth100=0;
  const char* lastOutcome="None";
  int localMinute=-1;
  unsigned forecastHours=0;
  ForecastResult homeRain{ForecastResult::Status::Disabled,0};
  static constexpr unsigned statusBytes=1536,webBytes=1984;
  uint64_t inletMl=0,outletMl=0;
  bool inletEnabled=true,outletEnabled=true;
  bool fillVolumeTrip=false,drainVolumeTrip=false;
  bool fillTimeout=false,drainTimeout=false;
  bool rainLimitTrip=false,inletOffFlow=false,outletOffFlow=false;
  bool rainTimeout=false,stillFull=false,draining=false,testing=false, inletWarning=false, outletTrip=false;
  bool ready = false, pump = false, valve = false, pumpRearmed = false, valveRearmed = false;
  bool field = false, low = false, high = false;
  uint64_t inlet = 0, outlet = 0;
  int64_t utc = 0;
  bool stockholm = true; // Legacy clock commands until an explicit choice is saved.
  unsigned zoneId=0;
  unsigned clockId() const { return zoneId ? zoneId+1 : unsigned(stockholm); }
  const char* zoneName() const;
  int offsetAt(int64_t instant) const;
  int offsetMinutes() const;
  int64_t localTime(int64_t instant) const;
  int64_t startUtc(unsigned localDay,unsigned minute) const;
  int post(const char* path, bool local=false);
  // Called on the published snapshot after the transport has authenticated the request.
  int get(const char* path,char* buffer,unsigned size,bool localWater=false) const;
  unsigned manualMax() const;
  static const char* forecastState(ForecastResult::Status state);
  bool status(char* buffer,unsigned size,bool includeHome=false) const;
  static const char* page();
};
}
