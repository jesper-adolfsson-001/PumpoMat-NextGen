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

}
