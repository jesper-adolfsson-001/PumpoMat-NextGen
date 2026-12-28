#include "DatedRainCredit.h"
#include "Hal.h"

namespace pumpomat {
bool DatedRainCredit::configure(const RainCreditSettings& next) {
  if (!next.memoryDays || next.memoryDays>maxDays ||
      next.retentionPermille>1000 || next.cap10>RainPolicy::maxDepth10) return false;
  policy=next;
  for (unsigned age=policy.memoryDays;age<maxDays;++age) balance[age]=0;
  const auto total=depthNm();
  if (total>capNm()) removeOldest(total-capNm());
  return true;
}

void DatedRainCredit::store(uint32_t (&values)[maxDays]) const {
  for (unsigned i=0;i<maxDays;++i) values[i]=balance[i];
}

bool DatedRainCredit::restore(uint32_t day,const uint32_t (&values)[maxDays],uint64_t total) {
  if (total>capNm()) return false;
  uint64_t sum=0;
  for (unsigned i=0;i<policy.memoryDays;++i) sum+=values[i];
  if (day && sum!=total) return false;
  clear();
  latestDay=day;
  if (!day) balance[0]=uint32_t(total); // Undated simulator seed, anchored on first clock sync.
  else for (unsigned i=0;i<policy.memoryDays;++i) balance[i]=values[i];
  return true;
}

void DatedRainCredit::clear() {
  for (auto& nm:balance) nm=0;
}

uint32_t DatedRainCredit::depthNm() const {
  uint32_t total=0;
  for (auto nm:balance) total+=nm; // Sum never exceeds the configured cap.
  return total;
}

uint64_t DatedRainCredit::retain(uint64_t nm) const {
  // Round half up at each midnight. Split the product for large uncapped inputs.
  return nm/1000*policy.retentionPermille +
         (nm%1000*policy.retentionPermille+500)/1000;
}

void DatedRainCredit::advance(uint32_t today) {
  // Never age twice when a clock correction revisits a local date.
  if (today<=latestDay) return;
  const auto elapsed=latestDay ? today-latestDay : 0;
  latestDay=today;
  if (elapsed>=policy.memoryDays) {
    clear();
    return;
  }
  // At most thirteen midnights, with identical rounding to daily operation.
  for (unsigned day=0;day<elapsed;++day) {
    for (unsigned age=policy.memoryDays-1;age>0;--age)
      balance[age]=uint32_t(retain(balance[age-1]));
    balance[0]=0;
  }
}

uint32_t DatedRainCredit::add(uint32_t today,uint64_t effectiveNm) {
  if (!today) return 0;
  advance(today);
  // After a backward correction, keep the actual date of new rain and
  // age it to the same reference date as the other balances.
  const auto age=latestDay-today;
  if (age>=policy.memoryDays) return 0;
  for (unsigned day=0;day<age;++day) effectiveNm=retain(effectiveNm);
  const auto room=capNm()-depthNm();
  const auto accepted=effectiveNm<room ? uint32_t(effectiveNm) : room;
  balance[age]+=accepted;
  return accepted;
}

uint32_t DatedRainCredit::removeOldest(uint64_t requestedNm) {
  uint32_t spent=0;
  for (unsigned i=policy.memoryDays;i && requestedNm;--i) {
    auto& nm=balance[i-1];
    const auto take=requestedNm<nm ? uint32_t(requestedNm) : nm;
    nm-=take;
    requestedNm-=take;
    spent+=take;
  }
  return spent;
}

uint32_t DatedRainCredit::consume(uint32_t today,uint64_t requestedNm) {
  if (!today) return 0;
  advance(today);
  return removeOldest(requestedNm);
}
}
