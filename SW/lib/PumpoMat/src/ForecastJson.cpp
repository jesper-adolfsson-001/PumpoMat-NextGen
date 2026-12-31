#include "ForecastJson.h"
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>
#include <initializer_list>

namespace pumpomat {
namespace {
bool depth(JsonVariantConst value,int32_t& um) {
  if (!value.is<double>()) return false;
  const double mm=value.as<double>();
  if (!(mm>=0 && mm<=INT32_MAX/1000.0)) return false;
  um=int32_t(round(mm*1000));
  return true;
}
}

namespace {
struct Zone { uint16_t first; uint8_t count,initial; };
struct ZoneName { const char* name; uint8_t group; };
#include "ForecastZones.inc"
constexpr unsigned names=sizeof(zoneNames)/sizeof(*zoneNames);
int minutes(unsigned code) { return (int(code & 127)-64)*15; }
int64_t instant(unsigned i) { return (epochMinute+(changes[i]>>8))*60; }
}

unsigned LocalZone::find(const char* name) {
  if (!name) return 0;
  unsigned lo=0,hi=names;
  while (lo<hi) {
    unsigned mid=(lo+hi)/2;
    int order=strcmp(name,zoneNames[mid].name);
    if (!order) return mid+1;
    if (order<0) hi=mid;
    else lo=mid+1;
  }
  return 0;
}
const char* LocalZone::name(unsigned id) {
  return id && id<=names ? zoneNames[id-1].name : nullptr;
}
bool LocalZone::covered(int64_t utc) { return utc>=epochMinute*60 && utc<2240611200LL; }
int LocalZone::offset(unsigned id,int64_t utc,bool* daylight) {
  if (daylight) *daylight=false;
  if (!name(id)) return 0;
  const auto& z=zones[zoneNames[id-1].group];
  unsigned lo=z.first,hi=lo+z.count;
  while (lo<hi) {
    unsigned mid=(lo+hi)/2;
    if (instant(mid)<=utc) lo=mid+1;
    else hi=mid;
  }
  const auto code=lo==z.first ? z.initial : changes[lo-1];
  if (daylight) *daylight=(code&128)!=0;
  return minutes(code);
}

void RainForecast::setZone(int offsetMinutes,const char* name) {
  offset=offsetMinutes;
  transition=0;
  shift=0;
  zoneId=LocalZone::find(name);
  if (!zoneId) return;
  const auto& z=zones[zoneNames[zoneId-1].group];
  // Keep the provider's current offset and apply the next relative change.
  for (unsigned i=z.first;i<z.first+z.count;++i) {
    if (instant(i)<=fetched) continue;
    if (instant(i)-fetched<=capacity*3600) {
      transition=instant(i);
      shift=minutes(changes[i])-minutes(i==z.first ? z.initial : changes[i-1]);
    }
    break;
  }
}

bool parseEt0(const char* bytes,size_t length,const Et0Window& window,Et0Week& result) {
  constexpr auto field="et0_fao_evapotranspiration";
  if (window.today<=7 || window.hours()>Et0Window::maxHours || length>8192) return false;
  StaticJsonDocument<JSON_OBJECT_SIZE(10)> filter;
  filter["latitude"]=true;
  filter["longitude"]=true;
  filter["utc_offset_seconds"]=true;
  for (const char* key:{"time",field}) {
    filter["hourly_units"][key]=true;
    filter["hourly"][key]=true;
  }
  DynamicJsonDocument doc(2*JSON_ARRAY_SIZE(Et0Window::maxHours)+JSON_OBJECT_SIZE(12)+256);
  if (!doc.capacity() || filter.overflowed() ||
      deserializeJson(doc,bytes,length,DeserializationOption::Filter(filter),
                      DeserializationOption::NestingLimit(4))) return false;
  const auto root=doc.as<JsonObjectConst>();
  const JsonArrayConst times=root["hourly"]["time"],values=root["hourly"][field];
  if (!root["latitude"].is<double>() || !root["longitude"].is<double>() ||
      !(fabs(root["latitude"].as<double>())<=90 && fabs(root["longitude"].as<double>())<=180) ||
      !root["utc_offset_seconds"].is<int>() || root["utc_offset_seconds"].as<int>()!=0 ||
      root["hourly_units"]["time"]!="unixtime" || root["hourly_units"][field]!="mm" ||
      times.size()!=window.hours() || values.size()!=times.size()) return false;

  Et0Week candidate;
  auto value=values.begin();
  int64_t expected=window.first();
  unsigned day=0;
  double total=0;
  for (JsonVariantConst time:times) {
    if (!time.is<int64_t>() || time.as<int64_t>()!=expected || !(*value).is<double>()) return false;
    const double mm=(*value).as<double>();
    if (!(mm>=0 && mm<=655.35)) return false;
    ++value;
    // Fractional-hour zones can split one observation across two dates.
    auto cursor=expected-3600;
    if (cursor<window.boundary[0]) cursor=window.boundary[0];
    while (cursor<expected && day<7) {
      const auto end=window.boundary[day+1]<expected ? window.boundary[day+1] : expected;
      total+=mm*(end-cursor)/3600.0;
      cursor=end;
      if (end==window.boundary[day+1]) {
        if (total>655.35) return false;
        candidate.days[day].day=window.today-7+day;
        candidate.days[day].depth100=uint16_t(round(total*100));
        total=0;
        ++day;
      }
    }
    expected+=3600;
  }
  if (day!=7) return false;
  result=candidate;
  return true;
}

bool parseForecast(const char* bytes,size_t length,int64_t received,RainForecast& result) {
  constexpr unsigned count=RainForecast::capacity;
  // Fixed arena sized for four hourly arrays, metadata, keys and unit strings.
  // Do not spend the arena on unrelated hourly fields such as snowfall.
  StaticJsonDocument<JSON_OBJECT_SIZE(16)> filter;
  filter["latitude"]=true;
  filter["longitude"]=true;
  filter["utc_offset_seconds"]=true;
  filter["timezone"]=true;
  for (const char* key:{"time","rain","showers","precipitation_probability"}) {
    filter["hourly_units"][key]=true;
    filter["hourly"][key]=true;
  }
  DynamicJsonDocument doc(4*JSON_ARRAY_SIZE(count)+JSON_OBJECT_SIZE(40)+1024);
  if (!doc.capacity() || filter.overflowed() ||
      deserializeJson(doc,bytes,length,DeserializationOption::Filter(filter),
                      DeserializationOption::NestingLimit(4)))
    return false;
  const JsonObjectConst root=doc.as<JsonObjectConst>();
  const JsonObjectConst units=root["hourly_units"];
  const JsonObjectConst hourly=root["hourly"];
  if (!root["latitude"].is<double>() || !root["longitude"].is<double>() ||
      !(fabs(root["latitude"].as<double>())<=90 && fabs(root["longitude"].as<double>())<=180) ||
      !root["utc_offset_seconds"].is<int>() || received<=0) return false;
  const int offset=root["utc_offset_seconds"];
  if (offset < -12*3600 || offset > 14*3600 || offset%60) return false;
  RainForecast candidate(received);
  candidate.setZone(offset/60,root["timezone"].as<const char*>());
  if (units["time"]!="unixtime" || units["rain"]!="mm" || units["showers"]!="mm" ||
      units["precipitation_probability"]!="%") return false;
  const JsonArrayConst times=hourly["time"],rain=hourly["rain"],showers=hourly["showers"];
  const JsonArrayConst pop=hourly["precipitation_probability"];
  if (times.size()!=count || rain.size()!=count || showers.size()!=count || pop.size()!=count)
    return false;
  // Accept an hour boundary during retrieval. append checks the entire grid.
  const int64_t first=times[0].as<int64_t>(),hour=received/3600*3600;
  if (received<=0 || first<hour-3600 || first>hour+3600) return false;
  auto a=rain.begin(),b=showers.begin(),p=pop.begin();
  for (JsonVariantConst t:times) {
    int32_t r,s;
    if (!t.is<int64_t>() || !depth(*a,r) || !depth(*b,s) || !(*p).is<int>() ||
        !candidate.append(t.as<int64_t>(),r,s,(*p).as<int>())) return false;
    ++a; ++b; ++p;
  }
  result=candidate;
  return true;
}
}
