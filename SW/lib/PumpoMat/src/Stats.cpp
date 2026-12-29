#include "Stats.h"
#include "Hal.h"
#include <string.h>

namespace pumpomat {
namespace {
// First full local Monday in the epoch. Same Monday boundary as Schedule::weekday.
constexpr uint32_t epoch=4, lastDay=2932896; // 9999-12-31
uint32_t weekOf(uint32_t day) { return (day-epoch)/7; }
constexpr uint8_t all=(1u<<statCount)-1;
constexpr uint8_t collected=1u<<unsigned(Stat::Collected);
// Bit 7 of the seven-channel estimate mask distinguishes lawn depth from
// older PumpOut records that repeated the collector depth.
constexpr uint8_t lawnDepth=128;
uint64_t depthUm(uint32_t ml,unsigned area10) {
  return (uint64_t(ml)*10+area10/2)/area10;
}
struct Day {
  uint32_t ml[statCount]={}, um[statCount]={};
  uint32_t debtUm=0;
  uint8_t present=0, estimated=0, flags=0;
};
struct CalendarYear {
  unsigned year=1970;
  uint32_t first=0,length=0;
  explicit CalendarYear(uint32_t day) {
    for (;;) {
      length=(year%4==0 && (year%100!=0 || year%400==0)) ? 366 : 365;
      if (day<first+length) break;
      first+=length;
      ++year;
    }
  }
};
struct CalendarMonth {
  unsigned year,month=1;
  uint32_t first,length;
  unsigned days() const {
    static const uint8_t sizes[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return sizes[month-1]+(month==2 && year%4==0 && (year%100!=0 || year%400==0));
  }
  explicit CalendarMonth(uint32_t day) {
    const CalendarYear y(day);
    year=y.year;
    first=y.first;
    while (day>=first+days()) { first+=days(); ++month; }
    length=days();
  }
  void back(unsigned n) {
    while (n--) {
      if (--month==0) { month=12; --year; }
      length=days();
      first-=length;
    }
  }
};
struct Week { Day days[7]; uint32_t receipt=0; };

// The storage format is independent of host alignment and struct padding.
uint32_t checksum(const uint8_t* data,unsigned size) {
  uint32_t crc=0xffffffffu;
  for (unsigned i=0;i<size;++i) {
    crc^=data[i];
    for (unsigned bit=0;bit<8;++bit) crc=(crc>>1)^((crc&1) ? 0xedb88320u : 0u);
  }
  return ~crc;
}
void put(uint8_t* p,uint32_t n) {
  for (unsigned i=0;i<4;++i) p[i]=uint8_t(n>>(8*i));
}
uint32_t get(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}

bool save(StatsStorage& store,uint32_t week,const Week& data) {
  uint8_t b[StatsStorage::maxBytes]={'P','M','S',1};
  put(b+4,week);
  unsigned n=9;
  if (data.receipt) {
    b[3]=2;
    put(b+n,data.receipt);
    n+=4;
  }
  for (unsigned i=0;i<7;++i) {
    const Day& d=data.days[i];
    if (!d.present && !d.flags) continue;
    b[8]|=1u<<i;
    b[n++]=d.present|(d.flags ? 128 : 0);
    b[n++]=d.estimated;
    if (d.flags) {
      b[n++]=d.flags;
      if (d.flags&DebtChanged) { put(b+n,d.debtUm); n+=4; }
    }
    for (unsigned k=0;k<statCount;++k) if (d.present&(1u<<k)) {
      put(b+n,d.ml[k]);
      put(b+n+4,d.um[k]);
      n+=8;
    }
  }
  put(b+n,checksum(b,n));
  return store.replaceWeek(week%store.slotCount,b,n+4);
}

StatsResult load(StatsStorage& store,uint32_t week,Week& data) {
  uint8_t b[StatsStorage::maxBytes];
  unsigned size=0;
  if (!store.readWeek(week%store.slotCount,b,size)) return StatsResult::StorageError;
  // Read Watering 4 pages in place until the corresponding week is rewritten.
  const bool previous=!size;
  if (previous && !store.readPrevious(week%store.previousSlots,b,size)) return StatsResult::StorageError;
  if (!size) return StatsResult::Ok;
  if (size<13 || size>sizeof(b) || memcmp(b,"PMS",3) || (b[3]!=1 && b[3]!=2) ||
      checksum(b,size-4)!=get(b+size-4) || !b[8] || b[8]>127) return StatsResult::Corrupt;
  const uint32_t stored=get(b+4);
  const auto slots=previous ? store.previousSlots : store.slotCount;
  if (stored%slots!=week%slots || stored>weekOf(lastDay)) return StatsResult::Corrupt;
  if (stored>week) return StatsResult::NewerWeek;
  if (stored<week) return StatsResult::Ok;
  unsigned n=9;
  if (b[3]==2) {
    if (size<17 || !get(b+n)) return StatsResult::Corrupt;
    data.receipt=get(b+n);
    n+=4;
  }
  for (unsigned i=0;i<7;++i) if (b[8]&(1u<<i)) {
    if (n+2>size-4) return StatsResult::Corrupt;
    Day& d=data.days[i];
    d.present=b[n++];
    d.estimated=b[n++];
    if (d.present&128) {
      d.present&=127;
      if (n>=size-4 || !b[n] || b[n]>63) return StatsResult::Corrupt;
      d.flags=b[n++];
      if (d.flags&DebtChanged) {
        if (n+4>size-4) return StatsResult::Corrupt;
        d.debtUm=get(b+n);
        n+=4;
      }
    }
    if (d.estimated&lawnDepth) {
      if (!(d.present&(1u<<unsigned(Stat::PumpOut)))) return StatsResult::Corrupt;
    }
    if ((!d.present && !d.flags) || (d.present&~all) || (d.estimated&~(d.present|lawnDepth))) return StatsResult::Corrupt;
    for (unsigned k=0;k<statCount;++k) if (d.present&(1u<<k)) {
      if (n+8>size-4) return StatsResult::Corrupt;
      d.ml[k]=get(b+n);
      d.um[k]=get(b+n+4);
      if (!d.ml[k]) return StatsResult::Corrupt;
      n+=8;
    }
  }
  return n==size-4 ? StatsResult::Ok : StatsResult::Corrupt;
}
}  // namespace

void StatsDelta::set(Stat kind,uint32_t amount,bool timed) {
  const unsigned k=unsigned(kind);
  if (k>=statCount) return;
  ml[k]=amount;
  if (timed && amount) estimated|=1u<<k;
  else estimated&=~(1u<<k);
}

int StatsTotals::savedPermille() const {
  const auto saved=(*this)[Stat::Saved].ml;
  const auto demand=(*this)[Stat::Scheduled].ml+saved;
  return demand ? int((saved*1000+demand/2)/demand) : -1;
}

uint32_t StatsHistory::oldest(uint32_t today) {
  if (today<epoch || today>lastDay) return 0;
  const auto week=weekOf(today);
  return week<StatsStorage::slotCount ? epoch : epoch+7*(week-StatsStorage::slotCount+1);
}

StatsResult StatsHistory::record(uint32_t day,const StatsDelta& delta,const RainPolicy& policy,uint32_t receipt) {
  uint8_t mask=0;
  for (unsigned k=0;k<statCount;++k) if (delta.ml[k]) mask|=1u<<k;
  if (!mask && !delta.flags) return StatsResult::Ok;
  if (delta.flags>63) return StatsResult::Invalid;
  if (!oldest(day) || !policy.valid() || (delta.estimated&~mask)) return StatsResult::Invalid;
  const auto week=weekOf(day);
  Week data;
  const auto result=load(storage,week,data);
  if (result!=StatsResult::Ok) return result;
  // Receipts are submitted in order, even when a job crosses midnight.
  if (receipt && receipt<=data.receipt) return StatsResult::Ok;
  if (receipt) data.receipt=receipt;
  Day& d=data.days[(day-epoch)%7];
  for (unsigned k=0;k<statCount;++k) if (delta.ml[k]) {
    if (k==unsigned(Stat::PumpOut) && !(d.estimated&lawnDepth)) {
      const auto prior=depthUm(d.ml[k],policy.waterArea10);
      if (prior>UINT32_MAX) return StatsResult::Overflow;
      d.um[k]=uint32_t(prior);
      d.estimated|=lawnDepth;
    }
    const auto area10=k==unsigned(Stat::Collected) ?
                       policy.collectArea10 : policy.waterArea10;
    // One mL per square metre is one micrometre of depth.
    const auto um=k==unsigned(Stat::TapFill) ? 0 : depthUm(delta.ml[k],area10);
    if (um>UINT32_MAX-d.um[k] || delta.ml[k]>UINT32_MAX-d.ml[k]) return StatsResult::Overflow;
    d.ml[k]+=delta.ml[k];
    d.um[k]+=uint32_t(um);
  }
  d.flags|=delta.flags;
  if (delta.flags&DebtChanged) d.debtUm=delta.debtUm;
  d.present|=mask;
  d.estimated|=delta.estimated|(mask&collected);
  return save(storage,week,data) ? StatsResult::Ok : StatsResult::StorageError;
}

StatsResult StatsHistory::totals(uint32_t today,uint32_t first,uint32_t last,StatsTotals& out) const {
  const auto start=oldest(today);
  if (!start || first<start || first>last || last>today) return StatsResult::Invalid;
  StatsTotals sum;
  for (auto week=weekOf(first);week<=weekOf(last);++week) {
    Week data;
    const auto result=load(storage,week,data);
    if (result!=StatsResult::Ok) return result;
    for (unsigned i=0;i<7;++i) {
      const auto date=epoch+week*7+i;
      const Day& d=data.days[i];
      if (date<first || date>last || (!d.present && !d.flags)) continue;
      if (d.present || (d.flags&~MissingCoverage)) ++sum.activeDays;
      sum.flags|=d.flags;
      if (d.flags&DebtChanged) sum.debtUm=d.debtUm;
      for (unsigned k=0;k<statCount;++k) {
        sum.amounts[k].ml+=d.ml[k];
        sum.amounts[k].um+=k==unsigned(Stat::PumpOut) && !(d.estimated&lawnDepth) && legacyArea10 ?
            depthUm(d.ml[k],legacyArea10) : d.um[k];
        if (d.estimated&(1u<<k)) sum.amounts[k].estimated=true;
      }
    }
  }
  out=sum;
  return StatsResult::Ok;
}

StatsResult StatsHistory::period(uint32_t today,uint32_t day,StatsPeriod kind,StatsTotals& out) const {
  if (!oldest(today) || day<oldest(today) || day>today) return StatsResult::Invalid;
  uint32_t first=epoch+weekOf(day)*7, length=7;
  if (kind==StatsPeriod::Day) {
    if (today-day>=7) return StatsResult::Invalid;
    first=day;
    length=1;
  } else if (kind==StatsPeriod::Month) {
    const CalendarMonth month(day),current(today);
    if ((current.year-month.year)*12+current.month-month.month>=12) return StatsResult::Invalid;
    first=month.first;
    length=month.length;
  } else if (kind==StatsPeriod::Year) {
    const CalendarYear year(today);
    if (day<year.first) return StatsResult::Invalid;
    first=year.first;
    length=year.length;
  } else if (kind!=StatsPeriod::Week || weekOf(today)-weekOf(day)>=52) return StatsResult::Invalid;
  const auto last=first+length-1;
  const auto result=totals(today,first,last<today ? last : today,out);
  if (result==StatsResult::Ok) out.partial=last>=today || (out.flags&MissingCoverage);
  return result;
}

uint64_t StatsView::Bar::value(Screen screen,bool depth) const {
  if (screen==Lawn) return totals.lawnUm();
  if (screen==Tap) return totals[Stat::TapFill].ml;
  if (screen==PumpOut) return totals[Stat::PumpOut].ml;
  if (screen==Rain) return totals[Stat::Collected].um;
  return depth ? totals[Stat::Scheduled].um+totals[Stat::Manual].um+totals[Stat::Saved].um :
                 totals.wateredMl()+totals[Stat::Saved].ml;
}

void StatsView::latest() {
  offset=0;
  selected=columns()-1;
  dirty=true;
}

bool StatsView::canMove(bool older) const {
  return older ? age()<limit() : age()>0;
}

void StatsView::move(bool older) {
  if (!canMove(older)) return;
  if (screen==Lawn && period==StatsPeriod::Week) dirty=true;
  if (older && selected) --selected;
  else if (!older && selected+1<columns()) ++selected;
  else {
    // At a window edge, advance one page, keeping the adjacent period selected.
    const unsigned target=older ? age()+1 : age()-1;
    const unsigned maxOffset=limit()+1>columns() ? limit()+1-columns() : 0;
    offset=older ? (target<maxOffset ? target : maxOffset) :
                   (offset>columns() ? offset-columns() : 0);
    selected=offset+columns()-1-target;
    dirty=true;
  }
}

bool StatsView::input(bool left,bool middle,bool right) {
  if (mode==Browse) {
    if (middle) mode=Chart;
    else if (left || right) move(left);
  } else if (mode==Options) {
    if (left) mode=Chart;
    else if (middle) option=(option+1)%(screen==Water ? OptionCount : Units);
    else if (right) {
      switch (option) {
        case Scroll: mode=Browse; break;
        case Period:
          period=period==StatsPeriod::Day ? StatsPeriod::Week :
                 period==StatsPeriod::Week ? StatsPeriod::Month : StatsPeriod::Day;
          latest();
          break;
        case Latest: latest(); mode=Chart; break;
        case Summary: returnScreen=screen; screen=Year; mode=Chart; dirty=true; break;
        case Units: depth=!depth; break;
      }
    }
  } else if (left) return true;
  else if (screen==Year) {
    if (middle || right) { screen=middle ? returnScreen : Lawn; dirty=true; }
  } else if (middle) {
    mode=Options;
    option=Scroll;
  } else if (right) {
    const auto previous=screen;
    screen=Screen(unsigned(screen)+1);
    if (screen==Year) { returnScreen=previous; dirty=true; }
  }
  return false;
}

unsigned StatsView::targetPercent() const {
  return targetUm ? unsigned((bars[selected].totals.lawnUm()*100+targetUm/2)/targetUm) : 0;
}

void StatsView::refresh(uint32_t today,StatsStorage* store,unsigned area10) {
  averageAvailable=false;
  dirty=false;
  result=StatsResult::Invalid;
  const auto oldest=StatsHistory::oldest(today);
  if (!oldest) return;
  if (!store) { result=StatsResult::StorageError; return; }
  StatsHistory history(*store,area10);
  if (screen==Year) {
    result=history.period(today,today,StatsPeriod::Year,detail);
    return;
  }
  const CalendarMonth current(today);
  if (offset+columns()>limit()+1 || selected>=columns()) {
    offset=0;
    selected=columns()-1;
  }
  for (unsigned i=0;i<columns();++i) {
    auto& bar=bars[i];
    bar=Bar{};
    const unsigned ago=offset+columns()-1-i;
    uint32_t first;
    if (period==StatsPeriod::Day) {
      if (today-oldest<ago) { bar.outside=true; continue; }
      first=today-ago;
      const CalendarMonth date(first);
      bar.day=uint8_t(first-date.first+1);
      bar.month=uint8_t(date.month);
      bar.year=uint16_t(date.year);
      bar.weekday=uint8_t((first-epoch)%7);
    } else if (period==StatsPeriod::Month) {
      auto month=current;
      month.back(ago);
      first=month.first;
      bar.year=uint16_t(month.year);
      bar.month=uint8_t(month.month);
    } else {
      if (ago>weekOf(today)) { bar.outside=true; continue; }
      first=epoch+(weekOf(today)-ago)*7;
      // ISO week years follow Thursday, even across a 53-week year.
      const CalendarYear iso(first+3);
      bar.year=uint16_t(iso.year);
      bar.week=uint8_t(1+(first+3-iso.first)/7);
    }
    if (first<oldest || first>today) { bar.outside=true; continue; }
    result=history.period(today,first,period,bar.totals);
    if (result!=StatsResult::Ok) return;
    bar.partial=bar.totals.partial;
  }
  if (screen!=Lawn || period!=StatsPeriod::Week || bars[selected].outside) return;
  // Exclude the unfinished current week. Never fill winter gaps with zeros.
  const unsigned start=age() ? age() : 1;
  if (start+3>=52 || start+3>weekOf(today)) return;
  uint64_t sum=0;
  for (unsigned ago=start;ago<start+4;++ago) {
    StatsTotals prior;
    const StatsTotals* t=&prior;
    if (ago>=offset && ago-offset<columns()) t=&bars[columns()-1-(ago-offset)].totals;
    else if (history.period(today,today-7*ago,period,prior)!=StatsResult::Ok) return;
    if (!t->activeDays || t->partial) return;
    sum+=t->lawnUm();
  }
  averageUm=(sum+2)/4;
  averageAvailable=true;
}
}  // namespace pumpomat
