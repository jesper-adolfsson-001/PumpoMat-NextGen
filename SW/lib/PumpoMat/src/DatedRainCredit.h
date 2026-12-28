#pragma once
#include <stdint.h>

namespace pumpomat {
struct RainCreditSettings {
  unsigned memoryDays=7;
  unsigned retentionPermille=850;
  unsigned cap10=300; // Tenths of a millimetre.
};

// Unused depth by local calendar date. Independent of display history and UTC.
// Copy before simulating a preview. Day zero denotes an unavailable clock.
class DatedRainCredit {
 public:
  static constexpr unsigned maxDays=14;
  const RainCreditSettings& settings() const { return policy; }
  // Advance to the date of the edit before applying new settings.
  bool configure(const RainCreditSettings& next);
  void advance(uint32_t today);
  uint32_t depthNm() const;
  // Return the amount actually accepted or spent, in nanometres.
  uint32_t add(uint32_t today,uint64_t effectiveNm);
  uint32_t consume(uint32_t today,uint64_t requestedNm);
  void clear();
  uint32_t date() const { return latestDay; }
  void store(uint32_t (&values)[maxDays]) const;
  bool restore(uint32_t day,const uint32_t (&values)[maxDays],uint64_t total);

 private:
  RainCreditSettings policy;
  uint32_t latestDay=0;
  uint32_t balance[maxDays]={}; // Index zero is latestDay, index one is yesterday.
  uint32_t capNm() const { return policy.cap10*100000u; }
  uint64_t retain(uint64_t nm) const;
  uint32_t removeOldest(uint64_t requestedNm);
};
}
