#pragma once
#include <stdint.h>

namespace pumpomat {
struct RainPolicy;
struct MeterSettings;
struct Et0Week;

// Persisted bit positions. Append-only within a format version.
enum class Stat : uint8_t { Manual, Scheduled, Saved, PumpOut, Collected, TapFill, Demand, Count };
constexpr unsigned statCount=unsigned(Stat::Count);

enum StatFlag : uint8_t {
  Covered=1, Deferred=2, Completed=4, Interrupted=8, MissingCoverage=16, DebtChanged=32
};

struct StatsDelta {
  uint32_t debtUm=0;
  uint8_t flags=0;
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
  // References are depths only. Never add them to measured water or savings.
  uint64_t manualTargetUm=0,et0Um=0;
  uint16_t referenceDays=0,et0Days=0,periodDays=0;
  uint8_t modes=0;
  const char* modeName() const {
    return modes==1 ? "Manual" : modes==2 ? "Auto" : modes==4 ? "Off" : modes ? "Mixed" : "--";
  }
  unsigned activeDays=0;
  uint32_t debtUm=0; // Most recent closing balance in this period, never summed.
  uint8_t flags=0;
  bool partial=false;
  uint64_t wateredMl() const { return (*this)[Stat::Manual].ml+(*this)[Stat::Scheduled].ml; }
  uint64_t lawnUm() const {
    return (*this)[Stat::Collected].um+(*this)[Stat::PumpOut].um+
           (*this)[Stat::Scheduled].um+(*this)[Stat::Manual].um;
  }
  // Rounded tenths of a percent. -1 means no irrigation demand.
  int savedPermille() const;
};

enum class StatsResult { Ok, Invalid, Overflow, Corrupt, StorageError, NewerWeek };
enum class StatsPeriod { Day, Week, Month, Year };

struct StatsStorage {
  // A leap year can touch 54 Monday-based weeks. Store each active
  // week once so all overlapping calendar totals share one atomic write.
  static constexpr unsigned slotCount=54, previousSlots=104;
  virtual bool readPrevious(unsigned,uint8_t*,unsigned& size) { size=0; return true; }
  static constexpr unsigned maxBytes=17+7*(7+8*statCount+12);
  // Missing slot: true with size zero. An existing empty file is an error.
  virtual bool readWeek(unsigned slot,uint8_t* bytes,unsigned& size)=0;
  virtual bool replaceWeek(unsigned slot,const uint8_t* bytes,unsigned size)=0;
  // Remove only statistics slots. Retrying after a partial failure is safe.
  virtual bool clearHistory() { return false; }
  virtual ~StatsStorage() = default;
};

class StatsHistory {
 public:
  explicit StatsHistory(StatsStorage& backend,unsigned area10=1400)
      : storage(backend),legacyArea10(area10) {}
  // Local calendar days since 1970-01-01. Zero is the unknown-clock sentinel.
  StatsResult record(uint32_t day,const StatsDelta&,const RainPolicy&,uint32_t receipt=0);
  StatsResult references(uint32_t today,const MeterSettings&,unsigned zone,const Et0Week&);
  // Inclusive. Reject dates outside the retained range instead of reporting false zeroes.
  StatsResult totals(uint32_t today,uint32_t first,uint32_t last,StatsTotals& out) const;
  // The calendar period containing day, through today for the current period.
  StatsResult period(uint32_t today,uint32_t day,StatsPeriod,StatsTotals& out) const;
  static uint32_t oldest(uint32_t today);
 private:
  StatsStorage& storage;
  unsigned legacyArea10;
};
// A compact snapshot keeps file reads out of the display refresh path.
struct StatsView {
  enum Screen { Lawn, Rain, Water, Tap, PumpOut, Year, Forecast };
  uint8_t forecastCount=0,forecastIndex=0;
  enum Mode { Chart, Options, Browse };
  enum Option { Scroll, Period, Latest, Summary, Units, OptionCount };
  struct Bar {
    StatsTotals totals;
    uint16_t year=0;
    uint8_t week=0,month=0,day=0,weekday=0;
    bool partial=false,outside=false;
    bool available() const { return totals.activeDays!=0; }
    uint64_t value(Screen screen,bool depth) const;
  };
  static constexpr unsigned count=8;
  Bar bars[count]; // Oldest to newest
  Mode mode=Chart;
  StatsPeriod period=StatsPeriod::Day;
  unsigned option=Scroll,offset=0;
  bool depth=false;
  unsigned columns() const { return period==StatsPeriod::Day ? 7 : period==StatsPeriod::Week ? count : 6; }
  unsigned limit() const { return period==StatsPeriod::Day ? 6 : period==StatsPeriod::Week ? 51 : 11; }
  unsigned age() const { return offset+columns()-1-selected; }
  bool canMove(bool older) const;
  void move(bool older);
  void latest();
  bool input(bool left,bool middle,bool right,bool forecastReady=true); // true returns Home
  uint64_t averageUm=0;
  bool averageAvailable=false;
  StatsTotals detail;
  StatsResult result=StatsResult::Invalid;
  Screen screen=Lawn,returnScreen=Lawn;
  unsigned selected=6;
  bool dirty=true;
  void refresh(uint32_t today,StatsStorage* store,unsigned area10=1400);
};
}  // namespace pumpomat
