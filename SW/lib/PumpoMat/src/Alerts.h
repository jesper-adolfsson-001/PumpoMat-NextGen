#pragma once
#include "Flow.h"

namespace pumpomat {
// Permanent wire/storage numbers. Bits 1..15 are warnings, 17..31 errors.
// Never renumber an existing ID when rearranging the display.
enum class Alert : uint32_t {
  Inlet=1, StillFull=2, LowStop=3, TestExpired=4, InletOff=5, OutletOff=6,
  Clock=7, Skipped=8, Overflow=9,
  Supply=17, Floats=18, Outlet=19, Timeout=20, Save=21, Start=22,
  JobTimeout=23, Calibration=24, StopFlow=25, Refill=26, FillTimeout=27,
  DrainTimeout=28, FillVolume=29, DrainVolume=30, RainLimit=31
};
const char* alertId(Alert code);

// Store only the event, never live interlock state. Seconds are local wall
// time at occurrence, or uptime when the controller clock was unavailable.
struct AlertSnapshot {
  static constexpr unsigned capacity=16;
  uint32_t version=1, count=0;
  struct Event { Alert code; uint32_t uptime, local; } events[capacity]{};
};
static_assert(sizeof(AlertSnapshot)==200,"Unexpected alert storage layout");

struct AlertEntry {
  Alert code;
  uint32_t uptime;
  bool active;
  uint32_t local;
  void formatTime(char* line,unsigned size) const;
  bool canClear() const { return active && severity()==Severity::Warning; }
  bool canAck() const {
    return active && (code==Alert::RainLimit || code==Alert::Timeout || code==Alert::Outlet || code==Alert::StopFlow ||
                      code==Alert::Refill || code==Alert::FillTimeout || code==Alert::DrainTimeout ||
                      code==Alert::FillVolume || code==Alert::DrainVolume);
  }
  Severity severity() const {
    return unsigned(code)<16 ? Severity::Warning : Severity::Error;
  }
  const char* text() const {
    switch (code) {
      case Alert::Clock: return "Clock unavailable";
      case Alert::Skipped: return "Weekly watering skipped";
      case Alert::Overflow: return "Possible overflow";
      case Alert::RainLimit: return "Rain pump time limit";
      case Alert::InletOff: return "Flow with valve off";
      case Alert::OutletOff: return "Flow with pump off";
      case Alert::Calibration: return "Calibration failed";
      case Alert::Refill: return "Refill limit reached";
      case Alert::FillVolume: return "Fill volume limit";
      case Alert::DrainVolume: return "Drain volume limit";
      case Alert::FillTimeout: return "Fill timeout";
      case Alert::DrainTimeout: return "Drain timeout";
      case Alert::JobTimeout: return "Watering time limit";
      case Alert::StopFlow: return "Flow after stop";
      case Alert::Supply: return "24 V low or off";
      case Alert::Floats: return "Float conflict";
      case Alert::Inlet: return "No inlet flow";
      case Alert::Outlet: return "No outlet flow";
      case Alert::StillFull: return "Full past target";
      case Alert::Timeout: return "Full float timeout";
      case Alert::LowStop: return "Low float stopped pump";
      case Alert::TestExpired: return "Test timed out";
      case Alert::Save: return "Settings save failed";
      case Alert::Start: return "Rain start failed";
    }
    return "";
  }
};

// Fixed RAM budget. Record each condition once per occurrence, newest first.
class AlertLog {
 public:
  static constexpr unsigned capacity=AlertSnapshot::capacity;
  void restore(Hal& hal);
  void checkpoint(Hal& hal,uint32_t now,bool force=false);
  void setTime(uint32_t local) { wall=local; }
  bool pending() const { return dirty; }
  bool failed() const { return writeFailed; }
  bool active(Alert code) const { return (mask & (1u<<unsigned(code)))!=0; }
  uint32_t activeMask() const { return mask; }
  unsigned size() const { return count; }
  unsigned revision() const { return changes; }
  const AlertEntry& at(unsigned age) const { return entries[(next+capacity-1-age)%capacity]; }
  void record(Alert code,uint32_t now,bool active=false) {
    entries[next]={code,now/1000,active,wall};
    if (!dirty) firstPending=now;
    dirty=true;
    next=(next+1)%capacity;
    if (count<capacity) ++count;
    ++changes;
  }
  void dismiss(Alert code) {
    if (!active(code) || unsigned(code)>=16) return;
    observe(code,false,0);
    // A continuing condition stays dismissed until it resolves.
    dismissed|=1u<<unsigned(code);
  }
  void observe(Alert code,bool active,uint32_t now) {
    const unsigned bit=1u<<unsigned(code);
    if (!active) dismissed&=~bit;
    if (dismissed&bit || bool(mask&bit)==active) return;
    mask^=bit;
    if (active) record(code,now,true);
    else {
      for (auto& entry : entries)
        if (entry.code==code) entry.active=false;
      ++changes;
    }
  }
 private:
  uint32_t wall=0,firstPending=0,lastAttempt=0;
  bool dirty=false,limited=false,writeFailed=false;
  AlertEntry entries[capacity]={};
  unsigned count=0,next=0,mask=0,dismissed=0,changes=0;
};
}
