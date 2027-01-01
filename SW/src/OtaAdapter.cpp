#include "OtaAdapter.h"
#include <string.h>

namespace ota {
Boot decide(const Journal& j,uint32_t slot,const uint8_t* pin,bool pending,bool valid) {
  if (j.trial.sequence && j.trial.slot==slot) {
    if (j.trial.sequence<=j.accepted.sequence || slot==j.accepted.slot ||
        memcmp(pin,j.trial.pin,32)) return Boot::Block;
    return pending ? Boot::Test : valid ? Boot::Reconcile : Boot::Block;
  }
  if (pending || slot!=j.accepted.slot || memcmp(pin,j.accepted.pin,32)) return Boot::Block;
  return j.trial.sequence ? Boot::Recover : Boot::Normal;
}
void reconcile(Journal& j,bool installed) {
  if (installed) j.accepted=j.trial;
  j.trial={};
  j.outcome=installed ? Outcome::Installed : Outcome::RolledBack;
}
void Transfer::abort() {
  if (open) device.discard();
  open=checked=false;
  pos=0;
}
bool Transfer::start(const Manifest& m) {
  if (open) return false;
  image=m;
  pos=0;
  open=true;
  if (device.begin(m)) return true;
  abort();
  return false;
}
bool Transfer::append(uint32_t offset,const uint8_t* p,size_t n) {
  if (!open || checked || offset!=pos || !n || n>4096 ||
      n>image.firmwareBytes+image.webBytes-pos) return false;
  size_t a=pos<image.firmwareBytes ? image.firmwareBytes-pos : 0;
  if (a>n) a=n;
  if ((a && !device.app(p,a)) || (n>a && !device.web(p+a,n-a))) {
    abort();
    return false;
  }
  pos+=n;
  return true;
}
bool Transfer::verify() {
  if (!complete() || checked) return false;
  if (!device.finish() || verifyPayload(device,image)!=Result::Ok || !device.publish(image.webPin)) {
    abort();
    return false;
  }
  return checked=true;
}
bool Transfer::activate(const Journal& current,uint32_t target) {
  if (!checked || current.trial.sequence || current.accepted.slot==target ||
      image.sequence<=current.accepted.sequence) return false;
  Journal intent=current;
  auto& t=intent.trial;
  t.slot=target;
  t.sequence=image.sequence;
  memcpy(t.version,image.version,sizeof(t.version));
  memcpy(t.pin,image.webPin,sizeof(t.pin));
  if (!device.persist(intent) || !device.select()) {
    abort();
    return false;
  }
  open=checked=false;
  return true;
}
}
