#pragma once
#include "OtaManifest.h"
#include <string.h>

namespace pumpomat {
// Controller-thread only. A transport must authenticate the session and
// inspect the signed manifest before requesting a fresh review.
class OtaMaintenance {
 public:
  enum class Phase { Idle, Requested, Review, Approved };
  enum class Reason { None, Busy, Fault, Storage, Full, Schedule, Cancelled, Stop, Timeout };
  static constexpr uint32_t reviewMs=60000, installMs=300000;
  Phase phase() const { return state; }
  Reason reason() const { return result; }
  bool pending() const { return state!=Phase::Idle; }
  uint32_t request(uint64_t session,const ota::Manifest& verified) {
    if (pending() || !session || serial==UINT32_MAX || !verified.sequence ||
        !verified.version[0] || !memchr(verified.version,0,sizeof(verified.version))) return 0;
    owner=session;
    candidate=verified;
    state=Phase::Requested;
    result=Reason::None;
    return ++serial;
  }
  bool cancel(uint64_t session,uint32_t ticket) {
    if (!pending() || owner!=session || serial!=ticket) return false;
    result=Reason::Cancelled;
    return true;
  }
  bool approved(uint64_t session,uint32_t ticket,const ota::Manifest& m) const {
    return state==Phase::Approved && result==Reason::None && owner==session && serial==ticket &&
      candidate.sequence==m.sequence && candidate.firmwareBytes==m.firmwareBytes &&
      candidate.webBytes==m.webBytes && candidate.identityOffset==m.identityOffset &&
      !memcmp(candidate.version,m.version,sizeof(m.version)) &&
      !memcmp(candidate.firmwareHash,m.firmwareHash,sizeof(m.firmwareHash)) &&
      !memcmp(candidate.webHash,m.webHash,sizeof(m.webHash)) &&
      !memcmp(candidate.webPin,m.webPin,sizeof(m.webPin));
  }
 private:
  friend class Application;
  Phase state=Phase::Idle;
  Reason result=Reason::None;
  ota::Manifest candidate{};
  uint64_t owner=0;
  uint32_t serial=0,since=0;
  bool armed=false;
};
}
