#include "WaterBalance.h"

namespace pumpomat {
uint64_t TankLevel::observe(uint32_t now,uint64_t capacityMl,bool valid,bool low,bool full,
                            bool valve,uint64_t supplied,uint64_t pumped) {
  const auto in=supplied-oldIn,out=pumped-oldOut;
  oldIn=supplied;
  oldOut=pumped;
  if (valve || in) {
    lastFill=now;
    settling=true;
  } else if (now-lastFill>=2000) settling=false;

  if (!valid || (low && full) || capacityMl*1000!=capacity) {
    zone=Zone::Unknown;
    known=armed=false;
    shown=-1;
    capacity=capacityMl*1000;
    if (!valid || (low && full)) return 0;
  }

  if (known) {
    volume+=in;
    volume=volume>out ? volume-out : 0;
    if (volume>capacity) volume=capacity;
  }
  const Zone next=low ? Zone::Low : full ? Zone::Full : Zone::Between;
  if (next!=zone) {
    since=now;
    confirmed=false;
    zone=next;
    // Snapshot before correction. Contact chatter must not change the
    // underlying estimate, or consume the next genuine full transition.
    edgeIn=supplied;
    edgeOut=pumped;
    gap=full && armed && known && !settling ? capacity-volume : 0;
  }
  if (settling) gap=0;
  shown=low ? 0 : full ? 100 : known ? int((volume*100+capacity/2)/capacity) : -1;
  if (now-since<500 || confirmed) return 0;
  confirmed=true;
  armed=!full;
  if (low || full) {
    // Keep motion away from the float during qualification and hysteresis.
    const auto movement=low ? supplied-edgeIn : pumped-edgeOut;
    const auto bounded=movement<capacity ? movement : capacity;
    volume=low ? bounded : capacity-bounded;
    known=capacity!=0;
  }
  return gap;
}

namespace {
constexpr uint64_t day=86400000;
uint64_t capped(uint64_t value,const RainPolicy& policy) {
  const uint64_t limit=uint64_t(policy.cap10)*100000;
  return value<limit ? value : limit;
}
}

void RainCredit::restore(const RainRecord& record,uint32_t now) {
  *this=RainCredit{};
  if (record.policy.valid()) policy=record.policy;
  credit=capped(record.creditNm,policy);
  previous=lastSave=now;
  if (credit && record.utc>0) resumeUtc=record.utc;
}

void RainCredit::decay(uint64_t ms) {
  if (!credit || !policy.decay10 || !ms) return;
  // Keep sub-nanometre fractions. Split whole days to bound the product.
  const auto rate=uint64_t(policy.decay10)*100000;
  const auto scaled=(ms%day)*rate+fractional;
  const auto loss=(ms/day)*rate+scaled/day;
  fractional=scaled%day;
  if (credit<=loss) {
    credit=fractional=0;
    dirty=true;
  } else credit-=loss;
}

void RainCredit::advance(uint32_t now,int64_t utc) {
  const uint32_t elapsed=now-previous;
  previous=now;
  uptime+=elapsed;
  decay(elapsed);
  // Apply downtime once when UTC becomes available. Clock corrections
  // during a running session must not change elapsed controller time.
  if (resumeUtc && utc>0) {
    if (utc>resumeUtc) {
      const auto seconds=uint64_t(utc-resumeUtc);
      const auto wall=seconds>10000*86400 ? 10000*day : seconds*1000;
      if (wall>uptime) decay(wall-uptime);
    }
    resumeUtc=0;
    dirty=true;
  }
}

void RainCredit::add(uint64_t collectedUl) {
  // Scale collected volume by efficiency and divide by roof area.
  const uint64_t divisor=uint64_t(policy.collectArea10)*10;
  const auto depth=(collectedUl*policy.efficiency+divisor/2)/divisor;
  const auto next=capped(credit+depth,policy);
  if (next!=credit) dirty=true;
  credit=next;
}

uint64_t RainCredit::deduction(uint64_t requestedUl) const {
  const auto available=amount();
  return available<requestedUl ? available : requestedUl;
}

uint64_t RainCredit::consume(uint64_t requestedUl) {
  const auto spent=deduction(requestedUl);
  credit=spent==amount() ? 0 : credit-policy.depthNm(spent);
  if (spent) dirty=true;
  if (!credit) fractional=0;
  return spent;
}

RainRecord RainCredit::snapshot(const RainPolicy& next,int64_t utc) const {
  RainRecord record;
  record.creditNm=capped(credit,next);
  record.policy=next;
  record.utc=utc>0 ? utc : 0;
  return record;
}

bool RainCredit::due(uint32_t now) const {
  if (retry) return now-lastSave>=60000;
  return dirty || (credit && policy.decay10 && now-lastSave>=3600000);
}

void RainCredit::saved(const RainRecord& record,uint32_t now) {
  policy=record.policy;
  credit=record.creditNm;
  if (!credit) {
    fractional=0;
    resumeUtc=0;
  }
  lastSave=now;
  dirty=retry=false;
}

void RainCredit::retryLater(uint32_t now) {
  lastSave=now;
  retry=true;
}
}
