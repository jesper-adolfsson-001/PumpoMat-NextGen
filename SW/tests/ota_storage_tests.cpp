#include "Runtime.h"
#include "VirtualOta.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

using namespace sil;
using Phase=VirtualOta::Phase;
using Result=VirtualOta::Result;
namespace fs=std::filesystem;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#x); std::exit(1); } } while (false)

namespace {
ota::PublicKey key;
using Bytes=std::vector<uint8_t>;
Bytes file(const fs::path& path) {
  std::ifstream in(path,std::ios::binary);
  CHECK(in);
  return Bytes(std::istreambuf_iterator<char>(in),{});
}
struct Package {
  Bytes data;
  VirtualOta::Header header;
  ota::Manifest manifest{};
  explicit Package(const char* path):data(file(path)) {
    CHECK(data.size()>header.size());
    std::copy_n(data.begin(),header.size(),header.begin());
    CHECK(ota::inspect(header.data(),header.size(),data.size(),key,0,manifest)==ota::Result::Ok);
  }
  const uint8_t* payload() const { return data.data()+header.size(); }
  unsigned length() const { return unsigned(data.size()-header.size()); }
};

struct Rig {
  Runtime r;
  fs::path root;
  VirtualOta* disk;
  unsigned ticket=0;
  explicit Rig(unsigned slot=0,unsigned web=0,fs::path reopen={}) {
    static int count=0;
    root=reopen.empty() ? fs::path("flash"+std::to_string(++count)) : reopen;
    auto storage=std::make_unique<VirtualOta>(root,key);
    disk=storage.get();
    if (reopen.empty()) CHECK(disk->provision(slot,web,"original.pmu"));
    r.mountOta(std::move(storage));
    MeterRecord settings;
    settings.otaPolicy=MeterRecord::approvalOff;
    settings.manualLitres=37;
    settings.debtUl=13700000;
    settings.last.day=19000;
    r.configureMeters(settings);
    r.savedStats().weeks[42]={5,7,10};
    r.sampleEvery(500,[this]{
      CHECK(!r.output(Output::Pump) && !r.output(Output::Valve));
      CHECK(!r.output(Output::PumpRearm) && !r.output(Output::ValveRearm));
    });
    r.advance(4400000);
  }
  pumpomat::Application& app() {
    auto* a=r.scheduleController();
    CHECK(a);
    return *a;
  }
  void intact() {
    CHECK(r.savedMeters().manualLitres==37 && r.savedMeters().debtUl==13700000);
    CHECK(r.savedMeters().last.day==19000 && r.savedMeters().otaPolicy==MeterRecord::approvalOff);
    CHECK(r.savedStats().weeks.size()==1 && r.savedStats().weeks.at(42)==Bytes({5,7,10}));
    CHECK(!r.savedStats().writes);
  }
  void stable(unsigned sequence,Result result) {
    CHECK(disk->phase()==Phase::Stable && disk->result()==result);
    CHECK(disk->confirmed()==sequence && disk->running().sequence==sequence);
    CHECK(app().scheduleIdle());
    intact();
  }
  void until(Phase phase) {
    for (unsigned n=0;n<20 && disk->phase()!=phase;++n) r.advance(1000);
    if (disk->phase()!=phase) std::fprintf(stderr,"phase %u expected %u result %u\n",
      unsigned(disk->phase()),unsigned(phase),unsigned(disk->result()));
    CHECK(disk->phase()==phase);
  }
  void begin(const Package& p) {
    ticket=disk->request(app(),71,p.header,p.data.size());
    CHECK(ticket);
    until(Phase::Receiving);
    CHECK(!disk->offset() && !r.network().manualAllowed);
  }
  void send(const Package& p,unsigned stop=0) {
    const auto end=stop ? stop : p.length();
    while (disk->offset()<end) {
      const auto pos=disk->offset();
      const auto n=std::min(4081u,end-pos); // Also cross the app/web boundary.
      CHECK(disk->write(app(),71,ticket,pos,p.payload()+pos,n));
      CHECK(disk->offset()==pos+n);
    }
  }
  void install(const Package& p) {
    begin(p);
    send(p);
    until(Phase::Trial);
    CHECK(!r.network().ready && !r.scheduleController());
    CHECK(disk->running().sequence==p.manifest.sequence && disk->confirmed()<p.manifest.sequence);
    r.advance(4400000);
    stable(p.manifest.sequence,Result::Installed);
  }
  void cut() {
    r.cyclePower(50000);
    r.advance(4400000);
  }
};
void corrupt(const fs::path& path) {
  std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);
  char c;
  CHECK(f.get(c));
  f.seekp(0);
  CHECK(f.put(char(c^1)));
}
void directions(const Package& p,const Package& third) {
  for (unsigned slot:{0,1}) for (unsigned web:{0,1}) {
    Rig f(slot,web);
    f.stable(1,Result::Original);
    auto bad=p.header;
    bad.back()^=1;
    CHECK(!f.disk->request(f.app(),71,bad,p.data.size()));
    f.install(p);
    CHECK(f.disk->slot()==1-slot && f.disk->web()==1-web);
    CHECK(!f.disk->request(f.app(),71,p.header,p.data.size()));
    Rig reopened(0,0,f.root);
    reopened.stable(2,Result::Installed);
    reopened.install(third);
    CHECK(reopened.disk->slot()==slot && reopened.disk->web()==web);
    reopened.cut();
    reopened.stable(3,Result::Installed);
  }
}
void interruptions(const Package& p) {
  for (auto boundary:{Phase::Receiving,Phase::Checked,Phase::Published,Phase::Intent,
                      Phase::Selected,Phase::Trial}) {
    Rig f(1,0);
    f.begin(p);
    f.send(p,boundary==Phase::Receiving ? p.manifest.firmwareBytes+13 : 0);
    f.until(boundary);
    f.cut();
    if (boundary==Phase::Selected) {
      f.stable(2,Result::Installed);
    } else {
      f.stable(1,boundary==Phase::Trial ? Result::RolledBack : Result::Interrupted);
      CHECK(!fs::exists(f.root/"web.part"));
      f.install(p);
    }
  }
}
void transfers(const Package& p) {
  Rig f;
  auto& d=*f.disk;
  d.faults.otherBytes=530000;
  CHECK(!d.request(f.app(),71,p.header,p.data.size()));
  d.faults.otherBytes=0;
  f.begin(p);
  CHECK(!d.cancel(f.app(),72,f.ticket));
  CHECK(!d.write(f.app(),72,f.ticket,0,p.payload(),1));
  f.send(p,99);
  CHECK(d.cancel(f.app(),71,f.ticket)); // Transport disconnect.
  f.r.advance(10000);
  f.stable(1,Result::Cancelled);
  f.begin(p);
  CHECK(!d.write(f.app(),71,f.ticket,1,p.payload(),2));
  f.r.advance(10000);
  f.stable(1,Result::Invalid);
  for (auto start:{0u,p.manifest.firmwareBytes}) {
    f.begin(p);
    if (start) f.send(p,start);
    d.faults.shortWrite=true;
    CHECK(!d.write(f.app(),71,f.ticket,start,p.payload()+start,128));
    d.faults.shortWrite=false;
    f.cut();
    f.stable(1,Result::WriteFailed);
  }
  f.begin(p);
  f.send(p,77);
  f.r.setInput(Input::HighOk,false);
  f.r.advance(10000);
  f.stable(1,Result::Cancelled);
  f.r.setInput(Input::HighOk,true);
  f.r.advance(100000);
  f.begin(p);
  f.send(p,131);
  CHECK(f.r.network().post("/api/stop",true)==202);
  f.r.advance(10000);
  f.stable(1,Result::Cancelled);
  f.begin(p);
  f.send(p);
  f.until(Phase::Checked);
  d.faults.otherBytes=600000;
  f.r.advance(10000);
  d.faults.otherBytes=0;
  f.stable(1,Result::WriteFailed);
  f.install(p);
}
void damage(const Package& p) {
  for (const char* target:{"app1.bin","web.part","web1.pmw"}) {
    Rig f;
    f.begin(p);
    f.send(p);
    if (!std::strcmp(target,"web1.pmw")) f.until(Phase::Published);
    corrupt(f.root/target);
    f.r.advance(10000);
    f.stable(1,Result::Invalid);
    f.cut();
    f.stable(1,Result::Invalid);
  }
  Rig f;
  f.begin(p);
  f.send(p);
  f.until(Phase::Intent);
  const auto boot=f.r.bootId();
  f.disk->faults.failMetadata=true;
  f.r.advance(10000);
  CHECK(f.r.bootId()==boot);
  f.stable(1,Result::WriteFailed);
  f.disk->faults.failMetadata=false;
  f.cut();
  f.stable(1,Result::Interrupted);
  corrupt(f.root/"boot.dat");
  f.cut();
  CHECK(f.r.frozen() && !f.r.network().ready && f.disk->phase()==Phase::Recovery);
}
void frozenTrial(const Package& p) {
  Rig f;
  f.begin(p);
  f.send(p);
  f.until(Phase::Trial);
  const auto trial=f.r.bootId();
  f.r.freeze(true);
  f.r.advance(14500000);
  CHECK(f.r.bootId()==trial+1);
  f.stable(1,Result::RolledBack);
  f.install(p);
  f.r.advance(11000000); // The disarmed trial watchdog must not reset a confirmed build.
  f.stable(2,Result::Installed);
}
void trials(const Package& p) {
  for (int fault=0;fault<4;++fault) {
    Rig f;
    f.begin(p);
    f.send(p);
    f.until(Phase::Trial);
    if (fault==0) f.disk->faults.settings=false;
    if (fault==1) f.disk->faults.server=false;
    if (fault==2) f.disk->faults.scheduler=false;
    if (fault==3) corrupt(f.root/"web1.pmw");
    f.r.advance(8800000);
    f.stable(1,Result::RolledBack);
    f.cut();
    f.stable(1,Result::RolledBack);
    f.disk->faults={};
    f.install(p);
  }
}
}
int main() {
  auto pk=file("key.bin");
  CHECK(pk.size()==sizeof(key.point));
  std::memcpy(key.point,pk.data(),pk.size());
  Package next("next.pmu"),third("third.pmu");
  directions(next,third);
  interruptions(next);
  transfers(next);
  damage(next);
  trials(next);
  frozenTrial(next);
}
