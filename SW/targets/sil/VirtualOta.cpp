#include "VirtualOta.h"
#include "PumpoMat.h"
#include "WebAssets.h"
#include <fstream>
#include <algorithm>
#include <cstring>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

namespace sil {
namespace fs=std::filesystem;
using pumpomat::Application;
namespace {
bool replaceFile(const fs::path& from,const fs::path& to) {
  return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}
bool put(const fs::path& path,const void* data,unsigned length,bool append=false) {
  std::ofstream out(path,std::ios::binary|(append ? std::ios::app : std::ios::trunc));
  out.write(static_cast<const char*>(data),length);
  out.close();
  return bool(out);
}
struct PairReader final : ota::Reader {
  std::ifstream firmware,web;
  unsigned remaining;
  PairReader(const fs::path& a,const fs::path& b,unsigned n)
    : firmware(a,std::ios::binary),web(b,std::ios::binary),remaining(n) {}
  bool read(uint8_t* dst,size_t count) override {
    auto& in=remaining ? firmware : web;
    if (remaining && count>remaining) return false;
    if (remaining) remaining-=unsigned(count);
    return bool(in.read(reinterpret_cast<char*>(dst),count));
  }
};
}
VirtualOta::VirtualOta(Path directory,const ota::PublicKey& testKey)
  : root(std::move(directory)),key(testKey) {}
VirtualOta::Path VirtualOta::image(unsigned i) const { return root/(i ? "app1.bin" : "app0.bin"); }
VirtualOta::Path VirtualOta::bundle(unsigned i) const { return root/(i ? "web1.pmw" : "web0.pmw"); }

bool VirtualOta::pair(const Header& h,unsigned i,const Path& webFile,ota::Manifest& m) const {
  std::error_code ec;
  const auto a=fs::file_size(image(i),ec);
  if (ec || a>ota::slotBytes) return false;
  const auto b=fs::file_size(webFile,ec);
  if (ec || b>webassets::maximum) return false;
  ota::Manifest parsed{};
  if (ota::inspect(h.data(),h.size(),h.size()+a+b,key,0,parsed)!=ota::Result::Ok ||
      a!=parsed.firmwareBytes || b!=parsed.webBytes) return false;
  PairReader source(image(i),webFile,unsigned(a));
  if (ota::verifyPayload(source,parsed)!=ota::Result::Ok) return false;
  m=parsed;
  return true;
}

bool VirtualOta::space(unsigned bytes) const {
  uint64_t used=uint64_t(faults.otherBytes)+webassets::reserve+bytes;
  for (unsigned i=0;i<2;++i) {
    std::error_code ec;
    const auto n=fs::file_size(bundle(i),ec);
    if (!ec) used+=n;
    else if (ec!=std::errc::no_such_file_or_directory) return false;
  }
  return used<=655360;
}

// Model one atomic NVS replacement. A duplicate detects damaged metadata.
// The signed headers bind each boot choice to its exact application and web file.
bool VirtualOta::commit(Record next) {
  const Record copies[]={next,next};
  if (faults.failMetadata || !put(root/"boot.tmp",copies,sizeof(copies)) ||
      !replaceFile(root/"boot.tmp",root/"boot.dat")) return false;
  record=next;
  return true;
}

bool VirtualOta::provision(unsigned slot,unsigned web,const Path& package) {
  std::error_code ec;
  if (mounted || slot>1 || web>1 || !fs::create_directory(root,ec)) return false;
  Record initial;
  initial.slot=slot;
  initial.web=web;
  std::ifstream in(package,std::ios::binary);
  auto& h=initial.current;
  ota::Manifest m{};
  if (!in.read(reinterpret_cast<char*>(h.data()),h.size()) ||
      ota::inspect(h.data(),h.size(),fs::file_size(package,ec),key,0,m)!=ota::Result::Ok) return false;
  auto copy=[&](const Path& dest,unsigned count) {
    std::ofstream out(dest,std::ios::binary);
    char data[chunkBytes];
    while (count) {
      const auto n=std::min(count,chunkBytes);
      if (!in.read(data,n) || !out.write(data,n)) return false;
      count-=n;
    }
    out.close();
    return bool(out);
  };
  return copy(image(slot),m.firmwareBytes) && copy(bundle(web),m.webBytes) &&
         pair(h,slot,bundle(web),accepted) && commit(initial);
}

void VirtualOta::recover() {
  record.phase=Phase::Recovery;
  record.result=Result::Recovery;
  mounted=false;
}
void VirtualOta::abort(Result reason,Application* app) {
  if (app) app->firmwareUpdate().cancel(owner,ticket);
  std::error_code ec;
  if (phase()==Phase::Receiving) fs::remove(image(1-record.slot),ec);
  ticket=received=0;
  fs::remove(root/"web.part",ec);
  Record next=record;
  next.phase=Phase::Stable;
  next.result=reason;
  next.next={};
  if (commit(next)) return;
  if (record.phase>=Phase::Selected) return recover();
  // A failed pre-selection journal write cannot change the boot choice.
  // Continue running the known pair. A reset reconciles the last valid record.
  record=next;
  record.result=Result::WriteFailed;
}

void VirtualOta::boot() {
  mounted=false;
  ticket=received=0;
  Record copies[2];
  std::ifstream in(root/"boot.dat",std::ios::binary);
  if (!in.read(reinterpret_cast<char*>(copies),sizeof(copies)) || in.peek()!=EOF ||
      std::memcmp(copies,copies+1,sizeof(Record)) || copies[0].magic!=Record{}.magic ||
      copies[0].slot>1 || copies[0].web>1 || copies[0].phase>=Phase::Recovery ||
      copies[0].result>=Result::Recovery) return recover();
  in.close();
  record=copies[0];
  if (!pair(record.current,record.slot,bundle(record.web),accepted)) return recover();
  mounted=true;
  if (phase()==Phase::Stable) return;
  // A reset after entering a trial consumes it. Never retry it automatically.
  if (phase()==Phase::Trial) return abort(Result::RolledBack);
  if (phase()!=Phase::Selected) return abort(Result::Interrupted);
  if (!pair(record.next,1-record.slot,bundle(1-record.web),candidate) ||
      candidate.sequence<=accepted.sequence) return abort(Result::RolledBack);
  Record next=record;
  next.phase=Phase::Trial;
  if (!commit(next)) recover();
}

void VirtualOta::confirm(bool healthy) {
  if (phase()!=Phase::Trial) return;
  if (!healthy || !faults.settings || !faults.server || !faults.scheduler ||
      !pair(record.next,slot(),bundle(web()),candidate)) return abort(Result::RolledBack);
  Record next;
  next.slot=slot();
  next.web=web();
  next.current=record.next;
  next.result=Result::Installed;
  if (!commit(next)) return recover();
  accepted=candidate;
}

bool VirtualOta::review(const Header& h,uint64_t bytes,ota::Manifest& out) {
  return mounted && phase()==Phase::Stable && !ticket &&
         ota::inspect(h.data(),h.size(),bytes,key,confirmed(),out)==ota::Result::Ok &&
         space(out.webBytes) && pair(record.current,slot(),bundle(web()),accepted);
}

uint32_t VirtualOta::request(Application& app,uint64_t session,const Header& h,uint64_t bytes) {
  if (!session || !review(h,bytes,candidate)) return 0;
  ticket=app.firmwareUpdate().request(session,candidate);
  requested=h;
  owner=session;
  return ticket;
}
bool VirtualOta::cancel(Application& app,uint64_t session,uint32_t id) {
  if (!ticket || id!=ticket || session!=owner || phase()>=Phase::Selected) return false;
  abort(Result::Cancelled,&app);
  return true;
}
bool VirtualOta::write(Application& app,uint64_t session,uint32_t id,unsigned pos,
                       const uint8_t* data,unsigned length) {
  if (phase()!=Phase::Receiving || id!=ticket || session!=owner ||
      !app.firmwareUpdate().approved(session,id,candidate)) return false;
  const auto fw=candidate.firmwareBytes;
  if (!data || !length || length>chunkBytes || pos!=received ||
      length>fw+candidate.webBytes-received) {
    abort(Result::Invalid,&app);
    return false;
  }
  const auto n=pos<fw ? std::min(length,fw-pos) : 0u;
  const auto part=root/"web.part";
  if (faults.shortWrite) {
    if (n) put(image(1-slot()),data,n-1,pos!=0);
    else put(part,data,length-1,pos!=fw);
    abort(Result::WriteFailed,&app);
    return false;
  }
  if ((n && !put(image(1-slot()),data,n,pos!=0)) ||
      (length>n && (!space(candidate.webBytes) || !put(part,data+n,length-n,pos+n!=fw)))) {
    abort(Result::WriteFailed,&app);
    return false;
  }
  received+=length;
  return true;
}

// Advance at most one commit boundary per controller iteration. Only selection
// requests a restart. Interrupted earlier stages always boot the original pair.
bool VirtualOta::step(Application& app) {
  if (phase()==Phase::Recovery) return true;
  if (!ticket) return false;
  auto& gate=app.firmwareUpdate();
  if (gate.phase()==pumpomat::OtaMaintenance::Phase::Review ||
      gate.phase()==pumpomat::OtaMaintenance::Phase::Requested) return false;
  if (!gate.approved(owner,ticket,candidate)) {
    abort(Result::Cancelled);
    return false;
  }
  Record next=record;
  const auto part=root/"web.part";
  ota::Manifest verified{};
  switch (phase()) {
    case Phase::Stable:
      if (!space(candidate.webBytes)) { abort(Result::WriteFailed,&app); return false; }
      next.next=requested;
      next.phase=Phase::Receiving;
      break;
    case Phase::Receiving:
      if (received!=candidate.firmwareBytes+candidate.webBytes) return false;
      if (!pair(record.next,1-slot(),part,verified)) { abort(Result::Invalid,&app); return false; }
      next.phase=Phase::Checked;
      break;
    case Phase::Checked:
      if (!space(candidate.webBytes) || !replaceFile(part,bundle(1-web()))) {
        abort(Result::WriteFailed,&app);
        return false;
      }
      next.phase=Phase::Published;
      break;
    case Phase::Published:
      next.phase=Phase::Intent;
      break;
    case Phase::Intent:
      if (!pair(record.next,1-slot(),bundle(1-web()),verified) ||
          !pair(record.current,slot(),bundle(web()),accepted)) {
        abort(Result::Invalid,&app);
        return false;
      }
      next.phase=Phase::Selected;
      break;
    default: return false;
  }
  if (!commit(next)) {
    abort(Result::WriteFailed,&app);
    return false;
  }
  return phase()==Phase::Selected;
}
}
