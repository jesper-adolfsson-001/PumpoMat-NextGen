#ifdef PM_STATS_FLASH_CHECK
#include <Arduino.h>
#include <esp_littlefs.h>
#include "Hal.h"
#include "Stats.h"

using namespace pumpomat;
StatsStorage* benchStorage();

namespace {
constexpr uint32_t monday=19723;

// Each successful step adds exactly 1 L to all seven quantities on one day.
// A partial pass across the 54 slots resumes from the first unfinished day.
bool check(bool write,bool expectFull=false) {
  StatsHistory history(*benchStorage());
  unsigned steps=0;
  uint32_t worst=0;
  for (unsigned i=0;i<7*StatsStorage::slotCount;++i) {
    const auto day=monday+i;
    StatsTotals t;
    const auto status=history.totals(monday+377,day,day,t);
    if (status!=StatsResult::Ok) {
      Serial.printf("Read failed day %u result %d\n",i,int(status));
      return false;
    }
    for (unsigned k=0;k<statCount;++k) {
      const auto& amount=t[Stat(k)];
      if (amount.ml!=(t.activeDays ? 1000u : 0u) ||
          amount.um!=(t.activeDays ? (k==unsigned(Stat::TapFill) ? 0u : k==unsigned(Stat::Collected) ? 33u : 7u) : 0u)) {
        Serial.printf("Invalid totals day %u quantity %u\n",i,k);
        return false;
      }
    }
    if (!t.referenceDays && write && history.references(day,MeterSettings{},0,Et0Week{})!=StatsResult::Ok)
      return false;
    if (expectFull && t.referenceDays!=1) return false;
    if (t.activeDays) {
      if (i!=steps) { Serial.printf("Gap before day %u\n",i); return false; }
      ++steps;
      continue;
    }
    if (!write) continue;
    StatsDelta delta;
    delta.flags=DebtChanged;
    for (unsigned k=0;k<statCount;++k) delta.set(Stat(k),1000);
    const auto start=micros();
    const auto result=history.record(day,delta,RainPolicy{},i+1);
    const uint32_t elapsed=micros()-start;
    if (result!=StatsResult::Ok) {
      Serial.printf("Write failed day %u result %d\n",i,int(result));
      return false;
    }
    if (elapsed>worst) worst=elapsed;
    ++steps;
    if (steps%7==0) Serial.printf("Week %u committed\n",steps/7);
    delay(1);
  }
  Serial.printf("Recorded days %u/378, slowest update %u us\n",steps,worst);
  if (expectFull && steps!=378) return false;
  size_t total=0,used=0;
  if (esp_littlefs_info("spiffs",&total,&used)==ESP_OK)
    Serial.printf("LittleFS total %u used %u free %u bytes\n",unsigned(total),unsigned(used),unsigned(total-used));
  return true;
}
}

void setup() {
  Serial.begin(115200);
  Serial.println("Stats bench: r reads, w fills missing bench records then verifies");
}
void loop() {
  const int command=Serial.read();
  if (command=='r' || command=='w') {
    const bool write=command=='w';
    const bool ok=check(write) && (!write || check(false,true));
    Serial.println(ok ? "Check complete" : "FAILED");
  }
  delay(10);
}
#endif
