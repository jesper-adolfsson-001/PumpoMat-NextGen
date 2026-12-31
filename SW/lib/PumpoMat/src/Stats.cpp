#include "Stats.h"
#include "Calendar.h"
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
constexpr uint8_t reference=64;
struct Day {
  uint32_t manualUm=0,site=0;
  uint16_t raw100=0;
  uint8_t factor=0,mode=0; // Mode bits 1/2/4, bit 3 means a measured ET0 (including zero).

  uint32_t ml[statCount]={}, um[statCount]={};
  uint32_t debtUm=0;
  uint8_t present=0, estimated=0, flags=0;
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
  bool extended=false;
  for (const auto& day:data.days) if (day.flags&reference) extended=true;
  if (data.receipt || extended) {
    b[3]=extended ? 3 : 2;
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
      if (d.flags&reference) {
        put(b+n,d.manualUm);
        put(b+n+4,d.site);
        put(b+n+8,uint32_t(d.raw100)|(uint32_t(d.factor)<<16)|(uint32_t(d.mode)<<24));
        n+=12;
      }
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
  if (size<13 || size>sizeof(b) || memcmp(b,"PMS",3) || (b[3]<1 || b[3]>3) ||
      checksum(b,size-4)!=get(b+size-4) || !b[8] || b[8]>127) return StatsResult::Corrupt;
  const uint32_t stored=get(b+4);
  const auto slots=previous ? store.previousSlots : store.slotCount;
  if (stored%slots!=week%slots || stored>weekOf(lastDay)) return StatsResult::Corrupt;
  if (stored>week) return StatsResult::NewerWeek;
  if (stored<week) return StatsResult::Ok;
  unsigned n=9;
  if (b[3]>=2) {
    if (size<17 || (b[3]==2 && !get(b+n))) return StatsResult::Corrupt;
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
      if (n>=size-4 || !b[n] || b[n]>(b[3]==3 ? 127 : 63)) return StatsResult::Corrupt;
      d.flags=b[n++];
      if (d.flags&DebtChanged) {
        if (n+4>size-4) return StatsResult::Corrupt;
        d.debtUm=get(b+n);
        n+=4;
      }
      if (d.flags&reference) {
        if (n+12>size-4) return StatsResult::Corrupt;
        d.manualUm=get(b+n);
        d.site=get(b+n+4);
        d.raw100=uint16_t(get(b+n+8));
        d.factor=b[n+10];
        d.mode=b[n+11];
        const auto mode=d.mode&7;
        if ((mode!=1 && mode!=2 && mode!=4) || d.mode>15 || d.factor<50 ||
            d.factor>120 || d.factor%5 || (!(d.mode&8) && d.raw100)) return StatsResult::Corrupt;
        n+=12;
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

// Store the policy on the date it applies. Late observations can only fill
// a missing reading for a monitored date at the same site and clock zone.
StatsResult StatsHistory::references(uint32_t today,const MeterSettings& cfg,unsigned zone,const Et0Week& samples) {
  if (today<=7 || !oldest(today) || !cfg.rain.waterArea10 || !cfg.et0.valid()) return StatsResult::Invalid;
  const auto& w=cfg.weekly;
  const uint32_t location[]={uint32_t(cfg.weather.latitude),uint32_t(cfg.weather.longitude),zone};
  const auto site=cfg.weather.enabled ? (checksum(reinterpret_cast<const uint8_t*>(location),sizeof(location))|1u) : 0;
  const auto area=cfg.rain.waterArea10;
  const uint64_t weekly=(uint64_t(w.hundredths(area))*100+area/2)/area;
  // Distribute the rounding remainder across Monday through Sunday.
  const uint32_t manual=uint32_t(weekly/7+((today-epoch)%7<weekly%7));
  const uint8_t mode=!w.enabled ? 4 : cfg.et0.mode==Et0Policy::Automatic ? 2 : 1;
  const auto current=weekOf(today);
  for (unsigned age=0;age<=1 && age<=current;++age) {
    const auto week=current-age;
    if (age) {
      bool any=false;
      for (const auto& sample:samples.days) if (sample.day) any=true;
      if (!site || !any) break;
    }
    Week data;
    const auto result=load(storage,week,data);
    if (result!=StatsResult::Ok) return result;
    bool changed=false;
    if (!age) {
      Day& d=data.days[(today-epoch)%7];
      if (!(d.mode&8) && (d.manualUm!=manual || d.site!=site || d.factor!=cfg.et0.factorPercent || d.mode!=mode)) {
        d.manualUm=manual;
        d.site=site;
        d.factor=cfg.et0.factorPercent;
        d.mode=mode;
        d.flags|=reference;
        changed=true;
      }
    }
    if (site) for (const auto& sample:samples.days) {
      if (sample.day<today-7 || sample.day>=today || sample.day<epoch || weekOf(sample.day)!=week) continue;
      Day& d=data.days[(sample.day-epoch)%7];
      if (d.site!=site || (d.mode&8)) continue;
      d.raw100=sample.depth100;
      d.mode|=8;
      changed=true;
    }
    if (changed && !save(storage,week,data)) return StatsResult::StorageError;
  }
  return StatsResult::Ok;
}

StatsResult StatsHistory::totals(uint32_t today,uint32_t first,uint32_t last,StatsTotals& out) const {
  const auto start=oldest(today);
  if (!start || first<start || first>last || last>today) return StatsResult::Invalid;
  StatsTotals sum;
  sum.periodDays=uint16_t(last-first+1);
  for (auto week=weekOf(first);week<=weekOf(last);++week) {
    Week data;
    const auto result=load(storage,week,data);
    if (result!=StatsResult::Ok) return result;
    for (unsigned i=0;i<7;++i) {
      const auto date=epoch+week*7+i;
      const Day& d=data.days[i];
      if (date<first || date>last || (!d.present && !d.flags)) continue;
      if (d.present || (d.flags&~(MissingCoverage|reference))) ++sum.activeDays;
      sum.flags|=d.flags&~reference;
      if (d.flags&reference) {
        sum.manualTargetUm+=d.manualUm;
        ++sum.referenceDays;
        sum.modes|=d.mode&7;
        if ((d.mode&8) && date<today) {
          sum.et0Um+=(uint32_t(d.raw100)*d.factor+5)/10;
          ++sum.et0Days;
        }
      }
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

bool StatsView::input(bool left,bool middle,bool right,bool forecastReady) {
  if (screen==Forecast) {
    if (mode==Browse) {
      if (middle) mode=Chart;
      else if (left && forecastIndex) --forecastIndex;
      else if (right && forecastIndex+1<forecastCount) ++forecastIndex;
    } else if (left) return true;
    else if (middle && forecastReady) mode=Browse;
    else if (right) { screen=Lawn; dirty=true; }
    return false;
  }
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
    if (middle || right) { screen=middle ? returnScreen : (forecastCount ? Forecast : Lawn); forecastIndex=0; dirty=true; }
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
