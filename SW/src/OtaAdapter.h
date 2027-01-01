#pragma once
#include "OtaPackage.h"

namespace ota {
struct Release {
  uint32_t slot,sequence;
  char version[20];
  uint8_t pin[32];
};
enum class Outcome : uint32_t { Original, Installed, RolledBack, Interrupted, Cancelled, WriteFailed, Invalid };
struct Journal {
  Release accepted,trial;
  Outcome outcome;
};
struct Health {
  bool rollback,settings,outputs,network,assets;
  bool passed() const { return rollback && settings && outputs && network && assets; }
};
enum class Boot { Normal, Test, Recover, Reconcile, Block };
Boot decide(const Journal&,uint32_t running,const uint8_t* pin,bool pending,bool valid);
void reconcile(Journal&,bool installed);

// Only the web task writes staging. Boot selection is a separate, interlocked step.
struct Device : Reader {
  virtual bool begin(const Manifest&)=0;
  virtual bool app(const uint8_t*,size_t)=0;
  virtual bool web(const uint8_t*,size_t)=0;
  virtual bool finish()=0;
  virtual bool publish(const uint8_t* pin)=0;
  virtual bool persist(const Journal&)=0;
  virtual bool select()=0;
  virtual void discard()=0;
};
class Transfer {
 public:
  explicit Transfer(Device& d): device(d) {}
  bool start(const Manifest&);
  bool append(uint32_t offset,const uint8_t*,size_t);
  bool verify();
  bool activate(const Journal&,uint32_t target);
  void abort();
  uint32_t offset() const { return pos; }
  bool complete() const { return open && pos==image.firmwareBytes+image.webBytes; }
 private:
  Device& device;
  Manifest image{};
  uint32_t pos=0;
  bool open=false,checked=false;
};
}
