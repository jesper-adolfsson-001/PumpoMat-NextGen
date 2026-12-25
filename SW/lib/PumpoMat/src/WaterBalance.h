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

class RainCredit {
 public:
  void restore(const RainRecord&,uint32_t now);
  void advance(uint32_t now,int64_t utc);
  void add(uint64_t collectedUl);
  uint64_t amount() const { return policy.volumeUl(credit); }
  uint64_t depthNm() const { return credit; }
  const RainPolicy& settings() const { return policy; }
  // A future timer may preview without spending, then consume on dispatch.
  uint64_t deduction(uint64_t requestedUl) const;
  uint64_t consume(uint64_t requestedUl);
  RainRecord snapshot(const RainPolicy&,int64_t utc) const;
  bool due(uint32_t now) const;
  void saved(const RainRecord&,uint32_t now);
  void retryLater(uint32_t now);
 private:
  RainPolicy policy;
  uint64_t credit=0, fractional=0, uptime=0;
  int64_t resumeUtc=0;
  uint32_t previous=0,lastSave=0;
  bool dirty=false,retry=false;
  void decay(uint64_t ms);
};
}
