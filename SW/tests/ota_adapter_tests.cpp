#include "OtaAdapter.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <vector>
#include <iterator>
using namespace ota;
namespace espota { const PublicKey& trustedKey(); }
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed line %d: %s\n",__LINE__,#x); exit(1); } } while(0)
using Bytes=std::vector<uint8_t>;
Bytes file(const char* path) {
  std::ifstream f(path,std::ios::binary);
  CHECK(f);
  return Bytes(std::istreambuf_iterator<char>(f),{});
}
enum Fault { None, Begin, App, Web, End, Read, Corrupt, Publish, Persist, Select };
struct Fake : Device {
  Fault fault;
  Bytes bytes;
  size_t cursor=0,appSize=0;
  bool selected=false,discarded=false;
  Journal saved{};
  bool begin(const Manifest&) override { return fault!=Begin; }
  bool app(const uint8_t* p,size_t n) override {
    appSize+=n;
    bytes.insert(bytes.end(),p,p+n);
    return fault!=App;
  }
  bool web(const uint8_t* p,size_t n) override {
    bytes.insert(bytes.end(),p,p+n);
    return fault!=Web;
  }
  bool finish() override {
    if (fault==Corrupt) bytes.back()^=1;
    return fault!=End;
  }
  bool read(uint8_t* p,size_t n) override {
    if (cursor+n>bytes.size() || fault==Read) return false;
    memcpy(p,bytes.data()+cursor,n);
    cursor+=n;
    return true;
  }
  bool publish(const uint8_t*) override { CHECK(cursor==bytes.size()); return fault!=Publish; }
  bool persist(const Journal& j) override {
    if (fault==Persist) return false;
    saved=j;
    return true;
  }
  bool select() override {
    CHECK(saved.trial.sequence);
    selected=fault!=Select;
    return selected;
  }
  void discard() override { discarded=true; }
};
int main() {
  Health good{true,true,true,true,true};
  CHECK(good.passed());
  for (auto field:{&Health::rollback,&Health::settings,&Health::outputs,&Health::network,&Health::assets}) {
    auto bad=good;
    bad.*field=false;
    CHECK(!bad.passed());
  }
  PublicKey key{};
  auto k=file("key.bin"),data=file("next.pmu");
  CHECK(k.size()==sizeof(key));
  memcpy(&key,k.data(),k.size());
  Manifest m{};
  CHECK(inspect(data.data(),headerBytes,data.size(),espota::trustedKey(),1,m)!=Result::Ok);
  CHECK(inspect(data.data(),headerBytes,data.size(),key,1,m)==Result::Ok);
  Journal j{};
  j.accepted.sequence=1;
  CHECK(decide(j,0,j.accepted.pin,false,false)==Boot::Normal);
  CHECK(decide(j,0,j.accepted.pin,true,false)==Boot::Block);
  for (Fault f:{None,Begin,App,Web,End,Read,Corrupt,Publish,Persist,Select}) {
    Fake d;
    d.fault=f;
    Transfer t(d);
    if (t.start(m)) {
      CHECK(!t.verify() && !t.activate(j,1));
      CHECK(!t.append(1,data.data(),1) && !t.append(0,data.data(),4097));
      while (!t.complete()) {
        size_t p=headerBytes+t.offset();
        if (!t.append(t.offset(),data.data()+p,std::min<size_t>(4096,data.size()-p))) break;
        CHECK(!t.append(0,data.data(),1));
      }
      if (t.verify()) {
        CHECK(d.appSize==m.firmwareBytes && !t.activate(j,0));
        CHECK(t.activate(j,1)==(f==None));
      }
    }
    CHECK(d.selected==(f==None) && d.discarded==(f!=None));
    if (!d.saved.trial.sequence) continue;
    auto boot=d.saved;
    CHECK(decide(boot,0,j.accepted.pin,false,true)==Boot::Recover);
    CHECK(decide(boot,1,m.webPin,true,false)==Boot::Test);
    CHECK(decide(boot,1,m.webPin,false,false)==Boot::Block);
    CHECK(decide(boot,1,j.accepted.pin,true,false)==Boot::Block);
    CHECK(decide(boot,1,m.webPin,false,true)==Boot::Reconcile);
    reconcile(boot,true);
    CHECK(boot.accepted.sequence==2 && decide(boot,1,m.webPin,false,true)==Boot::Normal);
    reconcile(d.saved,false);
    CHECK(d.saved.accepted.sequence==1 && !d.saved.trial.sequence && d.saved.outcome==Outcome::RolledBack);
  }
  Fake stopped;
  stopped.fault=None;
  Transfer t(stopped);
  CHECK(t.start(m) && t.append(0,data.data()+headerBytes,128));
  t.abort();
  CHECK(stopped.discarded && !t.activate(j,1));
}
