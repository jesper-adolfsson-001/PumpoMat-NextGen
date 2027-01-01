#include "Network.h"
#include "Calendar.h"
#include "Alerts.h"
#include "Watering.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
static int stockholmOffset(int64_t utc) {
  // EU daylight saving starts and ends at 01:00 UTC on the last
  // Sunday of March and October. No dependence on the host timezone.
  const CalendarYear year{uint32_t(utc/86400)};
  auto sunday = [](int64_t day){ return (day-(day+4)%7)*86400 + 3600; };
  const auto march = int64_t(year.first) + 89 + (year.length==366);
  return utc>=sunday(march) && utc<sunday(march+214) ? 120 : 60;
}

const char* Network::zoneName() const {
  return zoneId ? LocalZone::name(zoneId) : stockholm ? "Europe/Stockholm" : "UTC";
}

int Network::offsetAt(int64_t instant) const {
  if (instant<=0) return 0;
  if (zoneId) return LocalZone::offset(zoneId,instant);
  return stockholm ? stockholmOffset(instant) : 0;
}

int Network::offsetMinutes() const {
  return offsetAt(utc);
}

int64_t Network::localTime(int64_t instant) const {
  return instant+offsetAt(instant)*60;
}

int64_t Network::startUtc(unsigned localDay,unsigned minute) const {
  if (utc<=0 || !localDay || minute>=1440) return 0;
  const int64_t local=int64_t(localDay)*86400+minute*60;
  // Try both sides of a transition, earlier UTC first. Round-trip validation
  // rejects a missing spring minute and handles fractional-hour changes.
  const int before=offsetAt(local-86400),after=offsetAt(local+86400);
  for (int i=0;i<(before==after ? 1 : 2);++i) {
    const int offset=(before>after) != (i!=0) ? before : after;
    const auto candidate=local-offset*60;
    if (candidate+60<=utc || offsetAt(candidate)!=offset) continue;
    return candidate<utc ? utc : candidate;
  }
  return 0;
}

unsigned Network::manualMax() const {
  if (outletEnabled) return runLimit;
  const unsigned limit=drainMsPerL ? Watering::maxDuration/drainMsPerL : 0;
  return limit<runLimit ? limit : runLimit;
}

int Network::post(const char* path,bool local) {
  if (!ready) return 503;
  if (zoneId && !strncmp(path,"/api/zone/",10)) return 409;
  if (!strcmp(path,"/api/zone/utc")) { stockholm=false; return 200; }
  if (!strcmp(path,"/api/zone/stockholm")) { stockholm=true; return 200; }
  // New dose requests must be confirmed locally. Never replay cloud headers as jobs.
  if (!strncmp(path,"/api/water/",11)) {
    if (!local) return 403;
    unsigned litres=0;
    const bool timed=!strncmp(path+11,"timed/",6);
    for (auto p=path+(timed ? 17 : 11); *p; ++p) {
      if (*p<'0' || *p>'9') return 400;
      litres=litres*10+unsigned(*p-'0');
      if (litres>runLimit) return 400;
    }
    if (!litres) return 400;
    if (!manualAllowed || pending!=Command::None) return 409;
    // A metered request must never silently become an unmonitored dose.
    if (timed==outletEnabled || litres>manualMax()) return 409;
    pendingLitres=litres;
    pending=timed ? Command::TimedWater : Command::Water;
    return 202;
  }
  static const struct { const char* path; Command cmd; } actions[] = {
    {"/api/stop",Command::Stop},
#ifdef PUMPOMAT_SIL
    // Internal SIL scenarios inject these commands. NetworkHost denies HTTP access.
    {"/api/test/enter",Command::EnterTest},
    {"/api/rearm",Command::Rearm},{"/api/pump/on",Command::PumpOn},
    {"/api/pump/off",Command::PumpOff},{"/api/valve/on",Command::ValveOn},
    {"/api/valve/off",Command::ValveOff}
#endif
  };
  for (const auto& action : actions) {
    if (strcmp(action.path,path)) continue;
    if (action.cmd==Command::EnterTest && !testAllowed) return 409;
    if (action.cmd!=Command::Stop && (manualBusy || draining || pending!=Command::None ||
        (!testing && action.cmd!=Command::EnterTest))) return 409;
    pending=action.cmd;
    return 202;
  }
  return 404;
}

int Network::get(const char* path,char* buffer,unsigned size,bool localWater) const {
  if (!strcmp(path,"/api/status")) return status(buffer,size) ? 200 : 500;
  if (!strcmp(path,"/api/v1/status")) return status(buffer,size,true) ? 200 : 500;
  if (!strcmp(path,"/api/v1/info")) {
    const int n=snprintf(buffer,size,
        "{\"apiVersion\":1,\"features\":[\"status\",\"home\"%s],\"statusMaxBytes\":%u}",
        localWater ? ",\"watering\",\"schedule\",\"weather\",\"stats\",\"setup\",\"alerts\"" : "",webBytes-1);
    return n>=0 && unsigned(n)<size ? 200 : 500;
  }
  return 404;
}

const char* Network::forecastState(ForecastResult::Status state) {
  using S=ForecastResult::Status;
  switch (state) {
    case S::Disabled: return "off";
    case S::InvalidClock: return "clock";
    case S::Missing: return "missing";
    case S::Stale: return "stale";
    case S::Incomplete: return "incomplete";
    case S::Ready: return "ready";
    default: return "invalid";
  }
}

bool Network::status(char* buffer,unsigned size,bool includeHome) const {
  char ids[128]={};
  unsigned used=0;
  for (unsigned i=1;i<32;++i) {
    if (!(activeAlerts & (1u<<i)) || !*alertId(Alert(i))) continue;
    if (used) ids[used++]=' ';
    memcpy(ids+used,alertId(Alert(i)),3);
    used+=3;
  }
  const int n=snprintf(buffer,size,
    "{\"ready\":%d,\"utc\":%lld,\"offsetMinutes\":%d,\"zone\":\"%s\","
    "\"activeAlerts\":\"%s\",\"latestAlert\":\"%s\","
    "\"field\":%d,\"lowClosed\":%d,\"highClosed\":%d,"
    "\"supplyAlarm\":%d,\"floatConflict\":%d,"
    "\"inletEnabled\":%d,\"outletEnabled\":%d,"
    "\"fillVolumeTrip\":%d,\"drainVolumeTrip\":%d,"
    "\"fillTimeout\":%d,\"drainTimeout\":%d,"
    "\"rainLimitTrip\":%d,\"inletOffFlow\":%d,\"outletOffFlow\":%d,"
    "\"rainTimeout\":%d,\"stillFull\":%d,"
    "\"draining\":%d,\"testing\":%d,\"inletWarning\":%d,\"outletTrip\":%d,"
    "\"calibrating\":%d,\"manualAllowed\":%d,\"manualBusy\":%d,\"manualStatus\":\"%s\","
    "\"weeklyEnabled\":%d,\"weeklyJob\":%d,"
    "\"requestedLitres\":%u,\"deliveredMl\":%u,\"runLimit\":%u,"
    "\"pump\":%d,\"valve\":%d,\"pumpRearmed\":%d,\"valveRearmed\":%d,"
    "\"tankPercent\":%d,\"rainCreditMl\":%u,"
    "\"nextDay\":%u,\"nextMinute\":%u,\"nextOutcome\":\"%s\",\"nextNominalLitres\":%u,"
    "\"nextDebtMl\":%llu,\"nextRainMl\":%llu,\"nextLitres\":%u,\"nextCarryMl\":%llu,"
    "\"jobTimed\":%d,\"drainMsPerL\":%u,\"inletMl\":%llu,\"outletMl\":%llu,"
    "\"inletPulses\":%llu,\"outletPulses\":%llu}",
    ready,(long long)utc,offsetMinutes(),zoneName(),
    ids,alertId(Alert(latestAlert)),
    field,low,high,!field,field && !low && !high,inletEnabled,outletEnabled,fillVolumeTrip,drainVolumeTrip,fillTimeout,drainTimeout,rainLimitTrip,inletOffFlow,outletOffFlow,rainTimeout,stillFull,draining,testing,inletWarning,outletTrip,
    calibrating,manualAllowed,manualBusy,manualStatus,weeklyEnabled,weeklyJob,requested,delivered,runLimit,pump,valve,pumpRearmed,valveRearmed,
    tankPercent,rainCreditMl,forecast.day,forecast.minute,forecast.status(),forecast.nominalLitres,
    (unsigned long long)((forecast.debtUl+500)/1000),(unsigned long long)((forecast.savedUl+500)/1000),
    forecast.requestLitres,(unsigned long long)((forecast.carryUl+500)/1000),
    jobTimed,drainMsPerL,(unsigned long long)inletMl,(unsigned long long)outletMl,
    (unsigned long long)inlet,(unsigned long long)outlet);
  if (n<=0 || unsigned(n)>=size) return false;
  if (!includeHome) return true;
  // Replace the final brace, keeping the original dashboard and cloud payload intact.
  const unsigned remaining=size-unsigned(n)+1;
  const int written=snprintf(buffer+n-1,remaining,
    ",\"home\":{\"manualMax\":%u,\"manualDefault\":%u,\"waterPending\":%d,"
    "\"usableMl\":%u,\"inletRate10\":%u,\"outletRate10\":%u,"
    "\"credit10\":%u,\"nextDepth100\":%u,\"localMinute\":%d,"
    "\"lastDay\":%u,\"lastMinute\":%u,\"lastMl\":%u,\"lastDepth100\":%u,\"lastOutcome\":\"%s\","
    "\"forecastHours\":%u,\"forecastState\":\"%s\",\"forecastUm\":%lld}}",
    manualMax(),manualDefault,pending==Command::Water || pending==Command::TimedWater,
    usableMl,inletRate10,outletRate10,credit10,nextDepth100,localMinute,
    lastDay,lastMinute,lastMl,lastDepth100,lastOutcome,
    forecastHours,forecastState(homeRain.status),homeRain.ready() ? (long long)homeRain.rainUm : -1LL);
  return written>=0 && unsigned(written)<remaining;
}

const char* Network::page() {
  return R"HTML(<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>PumpoMat</title>
<style>
body{margin:5vh auto;max-width:42rem;padding:1rem;background:#eef4f5;color:#173445;font:16px system-ui}
h1{letter-spacing:-1px;margin:0}header,section{display:flex;gap:.6rem;align-items:center;flex-wrap:wrap}
header{justify-content:space-between}section{background:white;border-radius:14px;margin:12px 0;padding:1rem}
b,input{flex:1}button,input{padding:12px;border-radius:8px;font:inherit;border:1px solid #aac3cb}
button{cursor:pointer;background:#006f65;color:white}button:hover{background:#00564c}
small{color:#426074}#result{color:#92451c}#time{font-variant-numeric:tabular-nums}
</style><header><h1>PumpoMat</h1><strong id="link">Connecting</strong></header>
<section><input id="key" type="password" placeholder="Web password" aria-label="Web password">
<button onclick="poll()">Connect</button></section>
<small>If Sprinkl is unavailable, restore matching firmware and web files via USB.</small>
<div id="time"></div><section><b>Time zone</b><button data-path="zone/utc">UTC</button>
<button data-path="zone/stockholm">Stockholm</button></section>
<section><b>Water now</b><input type="number" id="dose" aria-label="Litres" min="1" step="1" value="10" required> L <small id="cap"></small>
<button id="water" disabled>Review</button></section><p id="job"></p>
<section id="alerts"></section>
<section><b id="mode">Controller</b><button data-path="stop">STOP</button></section>
<section id="field"></section><section id="pump"></section><section id="valve"></section>
<p id="flow"></p><small>Outputs show firmware commands. Rearm history does not confirm relay operation.</small>
<p role="status" id="result"></p>
<script>
const el=id=>document.getElementById(id);
async function request(path,method){
 const r=await fetch('/api/'+path,{method,headers:{'X-PumpoMat-Key':el('key').value},cache:'no-store'});
 if(!r.ok)throw Error(r.status===403?'Check web password':'HTTP '+r.status);
 return r;
}
let busy=false,timed=false,drainMs=0,refill="";
async function poll(){
 if(busy)return; busy=true;
 try{
 const s=await (await request('status','GET')).json();
 el('link').textContent=s.ready?'Online':'Starting';
 el('time').textContent=s.utc?new Date((s.utc+60*s.offsetMinutes)*1000).toISOString().slice(0,19).replace('T',' ')+' '+s.zone:'Clock not synchronized';
 timed=!s.outletEnabled;
 refill=s.inletEnabled?'Metered refill when low.':'Timed refill when low. Inlet flow unverified.';
 drainMs=s.drainMsPerL;
 const dose=el('dose');
 if(!dose.max && dose.valueAsNumber>s.runLimit)dose.value=s.runLimit;
 dose.max=s.runLimit;
 el('cap').textContent='Max '+s.runLimit+' L';
 el('water').disabled=!s.manualAllowed;
 el('water').textContent=timed?'Review timed dose':'Review';
 el('job').textContent=s.requestedLitres?s.manualStatus+(s.jobTimed?' / Estimated ':' / ')+(s.deliveredMl/1000).toFixed(3)+' of '+s.requestedLitres+' L':refill;
 el('alerts').textContent='Active alerts: '+(s.activeAlerts||'None')+' / Latest: '+(s.latestAlert||'None');
 el('mode').textContent=s.fillVolumeTrip?'Fill volume limit / acknowledge locally':s.drainVolumeTrip?'Drain volume limit / acknowledge locally':s.fillTimeout?'Fill timeout / acknowledge locally':s.drainTimeout?'Drain timeout / acknowledge locally':s.calibrating?'Calibrating outlet':s.manualBusy?(s.weeklyJob?(s.jobTimed?'Timed weekly watering':'Weekly watering'):'Manual watering'):s.rainLimitTrip?'Rain pump time limit / acknowledge locally':s.rainTimeout?'Rain timeout / acknowledge locally':s.stillFull?'Still full / pumping':s.outletTrip?'No outlet flow / acknowledge locally':s.inletOffFlow&&s.outletOffFlow?'Flow with both outputs off':s.inletOffFlow?'Flow with valve off':s.outletOffFlow?'Flow with pump off':s.inletWarning?'No inlet flow':s.draining?'Rain pump-out':s.testing?'Test active':'Idle';
 el('field').textContent=s.floatConflict?'Float conflict':s.field?'24 V OK  /  Low '+(s.lowClosed?'closed':'open')+'  /  High '+(s.highClosed?'closed':'open'):'24 V low or off';
 for(const n of ['pump','valve'])el(n).textContent=(n==='pump'?'Pump':'Valve')+' command '+(s[n]?'ON':'OFF')+(s[n+'Rearmed']?'':' / rearm needed');
 const volume=(ml,meter,pulses)=> (meter?'meter ':'timed estimate ')+(ml/1000).toFixed(2)+' L'+(meter?' ('+pulses+' pulses)':'');
 el('flow').textContent='Inlet '+volume(s.inletMl,s.inletEnabled,s.inletPulses)+' / Outlet '+volume(s.outletMl,s.outletEnabled,s.outletPulses);
 }catch(e){el('water').disabled=true;el('link').textContent=e.message;for(const id of ['job','alerts','mode','field','time','pump','valve','flow'])el(id).textContent='—'}
 finally{busy=false}
}
el('water').onclick=async()=>{
 const input=el('dose');
 if(!input.reportValidity())return;
 const litres=input.valueAsNumber;
 if(timed && litres*drainMs>1800000){el('result').textContent='Timed dose exceeds 30 minutes.';return}
 const message=timed?'Timed dose of approximately '+litres+' L ('+(litres*drainMs/1000).toFixed(3)+' seconds). No blockage detection or flow verification. Start watering?':'Deliver '+litres+' L from the tank?';
 if(!confirm(message+' '+refill))return;
 el('water').disabled=true;
 try{await request((timed?'water/timed/':'water/')+litres,'POST');el('result').textContent='Requested '+litres+' L. Check delivery status.'}
 catch(e){el('result').textContent=e.message}poll()
};
document.querySelectorAll('[data-path]').forEach(b=>b.onclick=async()=>{
 try{const r=await request(b.dataset.path,'POST');el('result').textContent=r.status===202?'Queued for interlock checks. Verify command above.':'Time zone updated.'}
 catch(e){el('result').textContent=e.message}poll()
});
poll();setInterval(poll,1500)
</script></html>)HTML";
}
}
