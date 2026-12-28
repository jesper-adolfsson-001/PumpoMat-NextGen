#pragma once
#include <stdint.h>

namespace pumpomat {
struct RainPolicy;

// Persisted bit positions. Append-only within a format version.
enum class Stat : uint8_t { Manual, Scheduled, Saved, PumpOut, Collected, Count };
constexpr unsigned statCount=unsigned(Stat::Count);

struct StatsDelta {
  uint32_t ml[statCount]={};
  uint8_t estimated=0;
  void set(Stat kind,uint32_t amount,bool timed=false);
};

struct StatsAmount {
  uint64_t ml=0, um=0;
  bool estimated=false;
};

struct StatsTotals {
  StatsAmount amounts[statCount];
  const StatsAmount& operator[](Stat kind) const { return amounts[unsigned(kind)]; }
  unsigned activeDays=0;
  uint64_t wateredMl() const { return (*this)[Stat::Manual].ml+(*this)[Stat::Scheduled].ml; }
  // Rounded tenths of a percent. -1 means no irrigation demand.
  int savedPermille() const;
};

enum class StatsResult { Ok, Invalid, Overflow, Corrupt, StorageError, NewerWeek };
enum class StatsPeriod { Week, Month, Year };

struct StatsStorage {
  static constexpr unsigned slotCount=104;
  static constexpr unsigned maxBytes=17+7*(2+8*statCount);
  // Missing slot: true with size zero. An existing empty file is an error.
  virtual bool readWeek(unsigned slot,uint8_t* bytes,unsigned& size)=0;
  virtual bool replaceWeek(unsigned slot,const uint8_t* bytes,unsigned size)=0;
  // Remove only statistics slots. Retrying after a partial failure is safe.
  virtual bool clearHistory() { return false; }
  virtual ~StatsStorage() = default;
};

class StatsHistory {
 public:
  explicit StatsHistory(StatsStorage& backend) : storage(backend) {}
  // Local calendar days since 1970-01-01. Zero is the unknown-clock sentinel.
  StatsResult record(uint32_t day,const StatsDelta&,const RainPolicy&,uint32_t receipt=0);
  // Inclusive. Reject dates outside the retained range instead of reporting false zeroes.
  StatsResult totals(uint32_t today,uint32_t first,uint32_t last,StatsTotals& out) const;
  // The calendar period containing day, through today for the current period.
  StatsResult period(uint32_t today,uint32_t day,StatsPeriod,StatsTotals& out) const;
  static uint32_t oldest(uint32_t today);
 private:
  StatsStorage& storage;
};
// A compact snapshot keeps file reads out of the display refresh path.
struct StatsView {
  enum Screen { Water, Year, Rain, PumpOut };
  enum Compare { Current, Previous, Both };
  enum Mode { Chart, Options, Browse };
  enum Option { Scroll, Period, Units, Comparison, Latest, OptionCount };
  struct RainValue { uint64_t ml=0,um=0; };
  struct Bar {
    uint64_t delivered=0,saved=0;
    uint64_t deliveredUm=0,savedUm=0;
    uint16_t year=0;
    uint8_t week=0,month=0;
    bool partial=false,outside=false;
    bool estimated=false,available=false,pumpEstimated=false;
    RainValue collected,pumped;
    uint64_t demand(bool depth=false) const { return depth ? deliveredUm+savedUm : delivered+saved; }
  };
  static constexpr unsigned count=8;
  Bar bars[count],prior[count]; // Oldest to newest
  Compare compare=Current;
  Mode mode=Chart;
  unsigned option=Scroll,offset=0,limit=0;
  bool monthly=false,depth=false,focusPrior=false;
  unsigned columns() const { return monthly ? 6 : count; }
  unsigned age() const { return offset+columns()-1-selected; }
  bool earlier() const { return compare==Previous || (compare==Both && focusPrior); }
  bool canMove(bool older) const;
  void move(bool older);
  void latest();
  bool input(bool left,bool middle,bool right); // true returns Home
  StatsTotals detail;
  StatsResult result=StatsResult::Invalid;
  Screen screen=Water;
  unsigned selected=count-1;
  bool dirty=true;
  void select(bool middle,bool right);
  void refresh(uint32_t today,StatsStorage* store);
};
}  // namespace pumpomat
