#include "ForecastJson.h"
#include <ArduinoJson.h>
#include <math.h>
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

bool parseForecast(const char* bytes,size_t length,int64_t received,RainForecast& result) {
  constexpr unsigned count=RainForecast::capacity;
  // Fixed arena sized for four hourly arrays, metadata, keys and unit strings.
  // Do not spend the arena on unrelated hourly fields such as snowfall.
  StaticJsonDocument<JSON_OBJECT_SIZE(16)> filter;
  filter["latitude"]=true;
  filter["longitude"]=true;
  filter["utc_offset_seconds"]=true;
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
      !root["utc_offset_seconds"].is<int>() || root["utc_offset_seconds"].as<int>()!=0 ||
      units["time"]!="unixtime" || units["rain"]!="mm" || units["showers"]!="mm" ||
      units["precipitation_probability"]!="%") return false;
  const JsonArrayConst times=hourly["time"],rain=hourly["rain"],showers=hourly["showers"];
  const JsonArrayConst pop=hourly["precipitation_probability"];
  if (times.size()!=count || rain.size()!=count || showers.size()!=count || pop.size()!=count)
    return false;
  // Accept an hour boundary during retrieval. append checks the entire grid.
  const int64_t first=times[0].as<int64_t>(),hour=received/3600*3600;
  if (received<=0 || first<hour-3600 || first>hour+3600) return false;
  RainForecast candidate(received);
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
