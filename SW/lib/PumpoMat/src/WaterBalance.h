#pragma once
#include "Hal.h"

namespace pumpomat {

// One float-to-float span. All volume inputs are cumulative microlitres.
class TankLevel {
 public:
  int percent() const { return shown; } // -1 until referenced
  uint64_t observe(uint32_t now,uint64_t capacityMl,bool valid,bool low,bool full,
                   bool valve,uint64_t supplied,uint64_t pumped);
 private:
  uint64_t volume=0,capacity=0,oldIn=0,oldOut=0,gap=0,edgeIn=0,edgeOut=0;
  uint32_t since=0,lastFill=0;
  int shown=-1;
  enum class Zone { Unknown, Low, Between, Full } zone=Zone::Unknown;
  bool known=false,armed=false,settling=false,confirmed=false;
};

}
