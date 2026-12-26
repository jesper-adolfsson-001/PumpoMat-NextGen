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
struct Day {
  uint32_t ml[statCount]={}, um[statCount]={};
  uint8_t present=0, estimated=0;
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
    if (!d.present) continue;
    b[8]|=1u<<i;
    b[n++]=d.present;
    b[n++]=d.estimated;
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
  if (!size) return StatsResult::Ok;
  if (size<13 || size>sizeof(b) || memcmp(b,"PMS",3) || (b[3]!=1 && b[3]!=2) ||
      checksum(b,size-4)!=get(b+size-4) || !b[8] || b[8]>127) return StatsResult::Corrupt;
  const uint32_t stored=get(b+4);
  if (stored%store.slotCount!=week%store.slotCount || stored>weekOf(lastDay)) return StatsResult::Corrupt;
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
    if (!d.present || (d.present&~all) || (d.estimated&~d.present)) return StatsResult::Corrupt;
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
  const auto demand=wateredMl()+saved;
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
  if (!mask) return StatsResult::Ok;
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
    const auto area10=k<unsigned(Stat::PumpOut) ? policy.waterArea10 : policy.collectArea10;
    // One mL per square metre is one micrometre of depth.
    const auto um=(uint64_t(delta.ml[k])*10+area10/2)/area10;
    if (um>UINT32_MAX-d.um[k] || delta.ml[k]>UINT32_MAX-d.ml[k]) return StatsResult::Overflow;
    d.ml[k]+=delta.ml[k];
    d.um[k]+=uint32_t(um);
  }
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
      if (date<first || date>last || !d.present) continue;
      ++sum.activeDays;
      for (unsigned k=0;k<statCount;++k) {
        sum.amounts[k].ml+=d.ml[k];
        sum.amounts[k].um+=d.um[k];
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
  if (kind==StatsPeriod::Month) {
    const CalendarMonth month(day);
    first=month.first;
    length=month.length;
  } else if (kind==StatsPeriod::Year) {
    const CalendarYear year(day);
    first=year.first;
    length=year.length;
  } else if (kind!=StatsPeriod::Week) return StatsResult::Invalid;
  const auto last=first+length-1;
  return totals(today,first,last<today ? last : today,out);
}

void StatsView::latest() {
  offset=0;
  selected=columns()-1;
  focusPrior=false;
  dirty=true;
}

bool StatsView::canMove(bool older) const {
  if (compare==Both && older!=focusPrior) return true;
  return older ? age()<limit : age()>0;
}

void StatsView::move(bool older) {
  if (!canMove(older)) return;
  if (compare==Both) {
    focusPrior=!focusPrior;
    if (older==focusPrior) return;
  }
  if (older && selected) --selected;
  else if (!older && selected+1<columns()) ++selected;
  else {
    // At a window edge, advance one page, keeping the adjacent period selected.
    const unsigned target=older ? age()+1 : age()-1;
    const unsigned maxOffset=limit+1>columns() ? limit+1-columns() : 0;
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
    else if (middle) option=(option+1)%OptionCount;
    else if (right) {
      switch (option) {
        case Scroll: mode=Browse; break;
        case Period: monthly=!monthly; latest(); break;
        case Units: depth=!depth; break;
        case Comparison:
          compare=compare==Current ? Previous : compare==Previous ? Both : Current;
          focusPrior=false;
          dirty=true;
          break;
        case Latest: latest(); mode=Chart; break;
      }
    }
  } else if (left) return true;
  else if (middle && screen!=Year) { mode=Options; option=Scroll; }
  else select(middle,right);
  return false;
}

void StatsView::select(bool middle,bool right) {
  if (middle && screen!=Year) { move(true); return; }
  if (!middle && !right) return;
  const auto previous=screen;
  switch (screen) {
    case Water: screen=Year; break;
    case Year: screen=middle ? Water : Rain; break;
    case Rain: screen=PumpOut; break;
    case PumpOut: screen=Water; break;
  }
  if (previous==Year || screen==Year || result!=StatsResult::Ok) dirty=true;
}

void StatsView::refresh(uint32_t today,StatsStorage* store) {
  dirty=false;
  result=StatsResult::Invalid;
  const auto oldest=StatsHistory::oldest(today);
  if (!oldest) return;
  if (!store) { result=StatsResult::StorageError; return; }
  StatsHistory history(*store);
  if (screen==Year) {
    result=history.period(today,today,StatsPeriod::Year,detail);
    return;
  }
  const CalendarMonth current(today),boundary(oldest);
  const unsigned span=monthly ? (current.year-boundary.year)*12+current.month-boundary.month :
                              weekOf(today)-weekOf(oldest);
  const unsigned shift=monthly ? 12 : 52;
  limit=compare==Previous ? (span>=shift ? span-shift : 0) : span;
  const unsigned target=age()>limit ? limit : age();
  if (offset+columns()>limit+1) offset=limit+1>columns() ? limit+1-columns() : 0;
  selected=offset+columns()-1-target;
  for (unsigned i=0;i<columns();++i) {
    for (unsigned side=0;side<2;++side) {
      auto& bar=side ? prior[i] : bars[i];
      bar=Bar{};
      const unsigned ago=offset+columns()-1-i+side*shift;
      if (ago>span) { bar.outside=true; continue; }
      uint32_t first,last;
      if (monthly) {
        auto month=current;
        month.back(ago);
        first=month.first;
        last=first+month.length-1;
        bar.year=uint16_t(month.year);
        bar.month=uint8_t(month.month);
      } else {
        first=epoch+(weekOf(today)-ago)*7;
        last=first+6;
        // ISO week years follow Thursday, even across a 53-week year.
        const CalendarYear iso(first+3);
        bar.year=uint16_t(iso.year);
        bar.week=uint8_t(1+(first+3-iso.first)/7);
      }
      bar.partial=first<oldest || last>today;
      if ((side && compare==Current) || (!side && compare==Previous)) continue;
      result=history.totals(today,first<oldest ? oldest : first,last>today ? today : last,detail);
      if (result!=StatsResult::Ok) return;
      bar.available=detail.activeDays!=0;
      bar.delivered=detail.wateredMl();
      bar.saved=detail[Stat::Saved].ml;
      bar.deliveredUm=detail[Stat::Manual].um+detail[Stat::Scheduled].um;
      bar.savedUm=detail[Stat::Saved].um;
      bar.collected.ml=detail[Stat::Collected].ml;
      bar.collected.um=detail[Stat::Collected].um;
      bar.pumped.ml=detail[Stat::PumpOut].ml;
      bar.pumped.um=detail[Stat::PumpOut].um;
      bar.pumpEstimated=detail[Stat::PumpOut].estimated;
      bar.estimated=detail[Stat::Manual].estimated || detail[Stat::Scheduled].estimated;
    }
  }
}
}  // namespace pumpomat
