#include "WebAccess.h"
#include <cstdio>
#include <random>
#include <string>

using namespace pumpomat;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Failed line %d: %s",__LINE__,#x); return 1; } } while (0)

struct Store final : WebStorage {
  WebConfig saved;
  bool fail=false;
  std::mt19937 rng{42};
  void randomWeb(uint8_t* out,size_t count) override {
    while (count--) *out++=uint8_t(rng());
  }
  bool saveWeb(const WebConfig& value) override {
    if (fail) return false;
    saved=value;
    return true;
  }
};

int main() {
  Store store;
  WebAccess auth(store);
  const char* id=nullptr;
  uint64_t t=4294967000ULL;
  CHECK(auth.init({},false) && auth.locked() && !auth.enabled());
  const std::string pw=auth.password();
  CHECK(pw.size()==16 && auth.verify(pw.c_str(),t)==403);
  CHECK(auth.toggle(true));
  for (int i=0;i<5;++i) CHECK(auth.verify("wrong",t)==403);
  CHECK(auth.verify(pw.c_str(),t+29999)==429);
  t+=30000;
  CHECK(auth.request("login","",pw.c_str(),"",true,t,id)==200);
  const std::string remembered=id;
  auto ticket=[&]() {
    auth.pair(t);
    return std::string(auth.view(t,"localhost").url).substr(strlen("http://localhost/app/#pair="));
  };
  auto redeem=[&](const std::string& code) {
    return auth.request("pair","",code.c_str(),"",false,t,id);
  };
  auto old=ticket();
  auto code=ticket();
  CHECK(code.size()==32 && redeem(old)==403);
  t+=120000;
  CHECK(redeem(code)==403 && !auth.view(t,"localhost").seconds);
  code=ticket();
  CHECK(redeem(code)==200);
  const std::string session=id;
  CHECK(redeem(code)==403);
  CHECK(auth.valid(session.c_str(),t+1799999) && !auth.valid(session.c_str(),t+1800000));
  CHECK(auth.valid(remembered.c_str(),t-120000+2591999999ULL));
  CHECK(!auth.valid(remembered.c_str(),t-120000+2592000000ULL));
  auto change=[&](const char* proof,const char* next) {
    return auth.request("change",session.c_str(),proof,next,false,t,id);
  };
  const char* next="example-password";
  CHECK(change("wrong",next)==403 && change(pw.c_str(),"short")==422);
  store.fail=true;
  CHECK(change(pw.c_str(),next)==500 && auth.valid(session.c_str(),t) && pw==store.saved.password);
  store.fail=false;
  code=ticket();
  CHECK(change(pw.c_str(),next)==200 && redeem(code)==403);
  CHECK(!auth.valid(session.c_str(),t) && !auth.valid(remembered.c_str(),t));
  WebAccess restored(store);
  CHECK(restored.init(store.saved,false) && restored.verify(next,t)==200 && restored.locked());
  std::string first;
  for (int i=0;i<9;++i) {
    CHECK(restored.request("login","",next,"",false,++t,id)==200);
    if (!i) first=id;
  }
  CHECK(!restored.valid(first.c_str(),t) && restored.view(t,"").clients==8);
  CHECK(restored.request("logout",id,"","",false,t,id)==200);
  CHECK(restored.view(t,"").clients==7);
  CHECK(restored.toggle(false) && !restored.locked() && !restored.view(t,"").clients);
  CHECK(restored.regenerate() && restored.locked() && restored.verify(next,t)==403);
  CHECK(restored.reset(false) && !restored.enabled());
}
