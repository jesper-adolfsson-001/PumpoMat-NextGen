#pragma once
#include <stdint.h>

namespace pumpomat {
class Controls;

// One metered or explicitly timed job. The caller owns scheduling and decides when to start.
// Only Controls may drive GPIOs. No storage, network or display dependencies.
class Watering {
 public:
  enum class State { Idle, Preparing, Pumping, Refilling, Stopping, Finished };
  enum class Result { None, Complete, Cancelled, RefillLimit, Supply, NoFlow, Timeout, FillTimeout, DrainTimeout, FillVolume, DrainVolume,
                      Interlock, Trip, StillFlowing, Busy };
  static constexpr uint32_t maxDuration=30u*60*1000;
  static const char* description(Result result);
  static Result check(const Controls& c,unsigned litres=0);
  void start(Controls& c, unsigned litres, uint32_t now,bool automatic=false,bool waitForRelease=false);
  void update(Controls& c, uint32_t now, bool cancel, bool keysReleased);
  const char* status() const;
  bool active() const { return state!=State::Idle && state!=State::Finished; }
  State state=State::Idle;
  Result result=Result::None;
  bool timed=false,scheduled=false;
  unsigned target=0, deliveredMl=0, rateTenths=0;
  uint32_t finishedAt=0;
 private:
  static constexpr unsigned maxRefills=16;
  static constexpr uint64_t reserveUl=50000000; // Includes water below the low float.
  unsigned calibration=0, refills=0;
  uint32_t timeout=maxDuration;
  uint64_t inletStart=0, fillStart=0, fillGoal=0, lastIn=0;
  uint32_t pumpMs=0, missingSince=0;
  bool closingValve=false;
  void beginPump(Controls& c,uint32_t now);
  void beginFill(Controls& c,uint32_t now);
  void stopStage(Controls& c,uint32_t now,Result reason);
  uint64_t baseline=0, previous=0, rateBase=0;
  uint32_t started=0, stopped=0, sampled=0;
  void finish(uint32_t now, Result reason);
};
}
