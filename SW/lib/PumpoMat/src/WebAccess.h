#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace pumpomat {
struct WebConfig {
  uint8_t version=1,enabled=0,locked=1;
  char password[33]={};
  static bool validPassword(const char* s) {
    const size_t n=strlen(s);
    if (n<16 || n>32) return false;
    for (;*s;++s) if (*s<33 || *s>126) return false;
    return true;
  }
  bool valid() const {
    return version==1 && enabled<2 && locked<2 && !password[32] && validPassword(password);
  }
};

struct WebView {
  bool ready=false,enabled=false,locked=true,failed=false;
  unsigned clients=0,seconds=0;
  char url[80]={},password[33]={};
};

struct WebStorage {
  virtual bool saveWeb(const WebConfig&)=0;
  virtual void randomWeb(uint8_t*,size_t)=0;
};

class WebAccess {
  struct Session { char id[33]={}; uint64_t expires=0; };
  Session sessions[8];
  WebConfig config;
  WebStorage& storage;
  char ticket[33]={};
  uint64_t until=0,blocked=0;
  unsigned failures=0;
  bool loaded=false;
  static bool equal(const char* a,const char* b) {
    if (!a[0] || strlen(a)!=strlen(b)) return false;
    unsigned diff=0;
    while (*a) diff|=unsigned(*a++ ^ *b++);
    return !diff;
  }
  void generate(char* out,unsigned n) {
    static const char letters[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    uint8_t bytes[32];
    storage.randomWeb(bytes,n);
    for (unsigned i=0;i<n;i++) out[i]=letters[bytes[i]&31];
    out[n]=0;
  }
  bool commit(const WebConfig& next) {
    failed=!next.valid() || !storage.saveWeb(next);
    if (failed) return false;
    config=next;
    loaded=true;
    revoke();
    return true;
  }
  Session* find(const char* id,uint64_t now) {
    for (auto& s:sessions) if (now<s.expires && equal(s.id,id)) return &s;
    return nullptr;
  }
 public:
  explicit WebAccess(WebStorage& store):storage(store) {}
  bool failed=false;
  unsigned revision=0;
  bool init(WebConfig record,bool defaultOn) {
    if (record.valid()) { loaded=true; config=record; revoke(); return true; }
    if (record.password[0] || record.version!=1) return false;
    return reset(defaultOn);
  }
  bool reset(bool on) {
    WebConfig next;
    next.enabled=on;
    generate(next.password,16);
    return commit(next);
  }
  bool ready() const { return loaded; }
  bool enabled() const { return loaded && config.enabled; }
  bool locked() const { return config.locked; }
  const char* password() const { return config.password; }
  void revoke() {
    for (auto& s:sessions) s=Session{};
    cancelPair();
    ++revision;
  }
  bool toggle(bool server) {
    if (!loaded) return false;
    WebConfig next=config;
    if (server) next.enabled=!next.enabled;
    else next.locked=!next.locked;
    return commit(next);
  }
  bool regenerate() {
    WebConfig next=config;
    generate(next.password,16);
    next.locked=1;
    return commit(next);
  }
  void cancelPair() { ticket[0]=0; until=0; }
  void pair(uint64_t now) {
    if (!enabled()) return;
    generate(ticket,32);
    until=now+120000;
  }
  WebView view(uint64_t now,const char* address) const;
  bool valid(const char* token,uint64_t now) { return enabled() && find(token,now); }
  int verify(const char* input,uint64_t now) {
    if (!enabled()) return 403;
    if (now<blocked) return 429;
    if (!equal(config.password,input)) {
      if (++failures>=5) { blocked=now+30000; failures=0; }
      return 403;
    }
    failures=0;
    return 200;
  }
  // The adapters supply a monotonic 64-bit millisecond clock.
  int request(const char* action,const char* token,const char* proof,const char* replacement,
              bool remember,uint64_t now,const char*& issued) {
    issued=nullptr;
    if (!enabled()) return 403;
    if (!strcmp(action,"logout") || !strcmp(action,"change")) {
      auto* s=find(token,now);
      if (!s) return 403;
      if (!strcmp(action,"logout")) { *s=Session{}; return 200; }
      const int status=verify(proof,now);
      if (status!=200) return status;
      if (!WebConfig::validPassword(replacement) || equal(config.password,replacement)) return 422;
      auto next=config;
      strcpy(next.password,replacement);
      next.locked=1;
      return commit(next) ? 200 : 500;
    }
    if (!strcmp(action,"pair")) {
      if (now>=until || !equal(ticket,proof)) return 403;
      cancelPair();
    } else if (!strcmp(action,"login")) {
      const int status=verify(proof,now);
      if (status!=200) return status;
    } else return 404;
    Session* slot=&sessions[0];
    for (auto& s:sessions) if (s.expires<slot->expires) slot=&s;
    generate(slot->id,32);
    slot->expires=now+(remember ? 2592000000ULL : 1800000ULL);
    issued=slot->id;
    return 200;
  }
};
}
