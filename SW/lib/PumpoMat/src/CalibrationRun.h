#pragma once
#include "Controls.h"

namespace pumpomat {
class CalibrationRun {
 public:
  enum class Stage { Preview, Prepare, Prime, Drain, Fill, Measure, Review, Failed, History };
  Stage stage=Stage::Preview;
  bool settling=false;
  uint64_t inlet=0,outlet=0;
  CalibrationResult result;
  const char* error="";
  bool active() const { return stage>=Stage::Prepare && stage<=Stage::Measure; }
  static const char* blocked(const Controls&,const MeterSettings& draft);
  void begin(uint32_t now);
  void update(Controls&,uint32_t now,bool cancel,bool keysReleased);
 private:
  uint32_t since=0;
  uint64_t inBase=0,outBase=0,previous=0;
  void start(Controls&,Stage next,uint32_t now);
  void fail(Controls&,uint32_t now,const char* reason);
};
}
