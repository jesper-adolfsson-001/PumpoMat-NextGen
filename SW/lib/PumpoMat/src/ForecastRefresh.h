#pragma once
#include "RainForecast.h"
#include "Et0.h"

namespace pumpomat {
class Application;
struct Network;

// Controller-thread owner. Workers receive copies, never a reference to this state.
class ForecastRefresh {
 public:
  // A ticket is valid only for one source, boot and settings revision.
  void useLive();
  bool live() const { return external; }
  uint64_t ticket() const { return external && busy && waiting && !switching ? sequence : 0; }
  void receive(uint64_t id,const RainForecast& response,int64_t received,const char* error);
  uint64_t et0Ticket() const { return external && !switching && !etAnswered ? etId : 0; }
  uint64_t transportTicket() const { return ticket() ? ticket() : et0Ticket(); }
  const Et0Window& et0Window() const { return window; }
  const Et0Week& liveWeek() const { return etWeek; }
  void receiveEt0(uint64_t id,const Et0Week* result);
  unsigned et0Requests=0;
  void request() { ui.refresh=true; }
  void settingsChanged() { changed=true; }
  void reboot();
  void tick(Application&,const Network&,bool online,uint64_t us);

  ForecastUi ui;
  bool configured=false,busy=false;
  unsigned requests=0,successes=0,failures=0;
  int64_t updated=0,nextRefresh=0;
  const char* reason="none";
  int64_t rainUm=-1;
 protected:
  void useReplay();
  virtual void replay(int64_t,uint64_t) {}
  RainForecast pending;
  uint64_t completeUs=0;
  bool failedRequest=false;
 private:
  unsigned revision=0,retries=0,detectedZone=0;
  int64_t lastUtc=0,prefetched=0,started=0;
  uint64_t launched=0;
  bool external=false,waiting=false,switching=false;
  uint64_t sequence=0;
  const char* problem=nullptr;
  bool changed=false,wasOnline=false;
  Et0Window window;
  Et0Week etWeek;
  uint64_t etId=0,etStarted=0;
  int64_t etRetry=0;
  unsigned etZone=0;
  bool etAnswered=false,etReady=false;
  void tickRain(Application&,const Network&,bool online,uint64_t us);
  void clearCache();
};
}
