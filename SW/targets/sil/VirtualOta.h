#pragma once
#include "OtaPackage.h"
#include <array>
#include <filesystem>

namespace pumpomat { class Application; }
namespace sil {
// Files are inert SIL data. Only the harness provisions a fresh, isolated directory.
// All calls run on the simulator thread. The transport owns session authentication.
class VirtualOta {
 public:
  using Header=std::array<uint8_t,ota::headerBytes>;
  enum class Phase : uint32_t { Stable, Receiving, Checked, Published, Intent, Selected, Trial, Recovery };
  enum class Result : uint32_t { Original, Installed, Interrupted, Cancelled, WriteFailed, Invalid, RolledBack, Recovery };
  static constexpr unsigned chunkBytes=4096;
  struct Faults {
    unsigned otherBytes=0; // Filesystem space already used by history and other data.
    bool shortWrite=false,failMetadata=false,settings=true,server=true,scheduler=true;
  } faults;
  VirtualOta(std::filesystem::path directory,const ota::PublicKey& testKey);
  bool provision(unsigned slot,unsigned web,const std::filesystem::path& signedPackage);
  Phase phase() const { return record.phase; }
  Result result() const { return record.result; }
  unsigned slot() const { return record.slot^(phase()==Phase::Trial); }
  unsigned web() const { return record.web^(phase()==Phase::Trial); }
  uint32_t confirmed() const { return accepted.sequence; }
  const ota::Manifest& running() const { return phase()==Phase::Trial ? candidate : accepted; }
  unsigned offset() const { return received; }
  bool review(const Header&,uint64_t packageBytes,ota::Manifest&);
  uint32_t request(pumpomat::Application&,uint64_t session,const Header&,uint64_t packageBytes);
  bool write(pumpomat::Application&,uint64_t session,uint32_t ticket,unsigned offset,
             const uint8_t* bytes,unsigned length);
  bool cancel(pumpomat::Application&,uint64_t session,uint32_t ticket);
 private:
  friend class Runtime;
  using Path=std::filesystem::path;
  struct Record {
    uint32_t magic=0x33544f50;
    Phase phase=Phase::Stable;
    Result result=Result::Original;
    uint32_t slot=0,web=0;
    Header current{},next{};
  } record;
  Path root;
  ota::PublicKey key;
  ota::Manifest accepted{},candidate{};
  uint64_t owner=0;
  uint32_t ticket=0,received=0;
  Header requested{};
  bool mounted=false;
  Path image(unsigned index) const;
  Path bundle(unsigned index) const;
  bool space(unsigned bytes) const;
  bool pair(const Header&,unsigned,const Path&,ota::Manifest&) const;
  bool commit(Record next);
  void recover();
  void abort(Result reason,pumpomat::Application* app=nullptr);
  void boot();
  void confirm(bool healthy);
  bool step(pumpomat::Application&);
};
}
