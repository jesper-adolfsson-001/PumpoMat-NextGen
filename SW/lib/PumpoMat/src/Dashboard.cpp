#include "Dashboard.h"
#include "Network.h"
#include <stdio.h>
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint16_t white=0xffff,cyan=0x07ff,green=0x07e0,amber=0xfd60,red=0xfa69;
constexpr uint16_t navy=0x1126,teal=0x032e,muted=0xa617;
void waterValue(char* line,size_t size,const char* label,unsigned ml,const RainPolicy& rain) {
  // One litre over one square metre is one millimetre. Keep small doses visible.
  const auto nm=rain.depthNm(uint64_t(ml)*1000);
  const unsigned depth=unsigned((nm+5000)/10000);
  char volume[20];
  if (ml%1000) snprintf(volume,sizeof(volume),"%u.%03u",ml/1000,ml%1000);
  else snprintf(volume,sizeof(volume),"%u",ml/1000);
  if (ml && !depth) snprintf(line,size,"%s %s L / <0.01 mm",label,volume);
  else snprintf(line,size,"%s %s L / %u.%02u mm",label,volume,depth/100,depth%100);
  // The TFT fits 24 characters. Tighten spacing at extreme area settings.
  if (strlen(line)>24)
    snprintf(line,size,"%s %sL/%u.%02umm",label,volume,depth/100,depth%100);
}

void rainValue(char* line,size_t size,unsigned row,const RainPolicy& rain) {
  if (row==SetupRow::Retention) {
    snprintf(line,size,"%u.%u%%",rain.retentionPermille/10,rain.retentionPermille%10);
    return;
  }
  if (row==SetupRow::CollectArea || row==SetupRow::WaterArea) {
    const unsigned area=row==SetupRow::CollectArea ? rain.collectArea10 : rain.waterArea10;
    if (area<5) strcpy(line,"<1 m2");
    else snprintf(line,size,"%u m2",(area+5)/10);
    return;
  }
  if (row==SetupRow::Memory) {
    snprintf(line,size,"%u day%s",rain.memoryDays,rain.memoryDays==1 ? "" : "s");
    return;
  }
  const unsigned value=row==SetupRow::Minimum ? rain.minimum10 : rain.cap10;
  const char* unit="mm";
  snprintf(line,size,"%u.%u %s",value/10,value%10,unit);
}

void maxTime(char* line,size_t size,uint64_t ms) {
  if (!ms) { snprintf(line,size,"Not set"); return; }
  const unsigned seconds=unsigned((ms+999)/1000);
  if (seconds>=3600)
    snprintf(line,size,"%uh %02um %02us",seconds/3600,seconds/60%60,seconds%60);
  else snprintf(line,size,"%um %02us",seconds/60,seconds%60);
}

const char* state(const Channel& c) {
  return !c.ready ? "BLOCKED" : c.command ? "ON" : c.rearmed ? "OFF" : "REARM";
}

}

void Dashboard::text(int x,int y,const char* value,uint16_t color,uint16_t background) {
  d.setCursor(x,y);
  d.setTextColor(color,background);
  d.print(value);
}

void Dashboard::keys(const char* left,const char* middle,const char* right,unsigned pressed) {
  d.keyLabels(left,middle,right);
  const char* labels[]={left,middle,right};
  for (unsigned i=0;i<3;++i) {
    int x=2+53*i;
    bool down=pressed&(1u<<i);
    uint16_t bg=down ? cyan : !strcmp(labels[i],"STOP") ? 0xb104 : teal;
    d.fillRoundRect(x,114,50,13,3,bg);
    text(x+25-3*int(strlen(labels[i])),117,labels[i],down ? 0 : white,bg);
  }
}

void Dashboard::watering(const Navigation& nav,const Controls& c,const Watering& job,unsigned pressed) {
  char line[40];
  const auto reason=Watering::check(c,nav.dose);
  if (nav.page==Page::Dose || nav.page==Page::Review) {
    const bool review=nav.page==Page::Review;
    text(6,25,review ? "Confirm one-off dose" : "One-off dose",white);
    waterValue(line,sizeof(line),"Water",nav.dose*1000,c.flow.settings.rain);
    d.fillRoundRect(4,40,152,19,3,teal);
    text(8,46,line,cyan,teal);
    text(6,62,c.flow.settings.inlet ? "Auto refill: metered" : "Auto refill: timed",
         c.flow.settings.inlet ? white : amber);
    if (c.flow.settings.outlet) {
      text(6,78,"Refills only when low",muted);
    } else {
      const auto ms=nav.dose*c.flow.settings.timing.drain;
      snprintf(line,sizeof(line),"Timed %u.%03u s / est.",ms/1000,ms%1000);
      text(6,74,line,amber);
      text(6,86,"NO BLOCKAGE DETECTION",red);
    }
    const bool ok=reason==Watering::Result::None;
    const char* hint=!review ? (nav.dose==c.flow.settings.runLimit ? "Maximum per run" : "Hold for larger steps") :
                     c.flow.settings.outlet ? "Ready to start" : "Flow unverified";
    text(6,98,ok ? hint : reason==Watering::Result::Timeout ? "Exceeds 30 min limit" :
         Watering::description(reason),ok && c.flow.settings.outlet ? green : amber);
    if (review) keys("Cancel","Edit",ok ? "Start" : "",pressed);
    else keys(nav.dose>1 ? "-1 L" : "","Review",nav.dose<c.flow.settings.runLimit ? "+1 L" : "",pressed);
    return;
  }
  const bool done=!job.active();
  const bool complete=job.result==Watering::Result::Complete;
  text(6,24,job.status(),
       done ? (complete ? green : amber) : cyan);
  waterValue(line,sizeof(line),"Dose",job.target*1000,c.flow.settings.rain);
  text(6,39,line,muted);
  delivery(job,c.flow.settings);
  if (done) keys("","Home","",pressed);
  else keys("Home","STOP","",pressed);
}

void Dashboard::delivery(const Watering& job,const MeterSettings& settings) {
  const auto& rain=settings.rain;
  char line[40];
  const auto ml=job.deliveredMl;
  const unsigned target=job.target*1000;
  const unsigned left=ml>=target ? 0 : target-ml;
  waterValue(line,sizeof(line),job.timed ? "Est." : "Sent",ml,rain);
  text(6,52,line,white);
  d.fillRect(6,66,148,6,navy);
  if (target) d.fillRect(6,66,int(uint64_t(target-left)*148/target),6,cyan);
  waterValue(line,sizeof(line),"Left",left,rain);
  text(6,80,line,white);
  if (job.state==Watering::State::Refilling)
    strcpy(line,settings.inlet ? "Metered refill" : "Timed refill");
  else if (job.timed) strcpy(line,"Flow unverified");
  else if (job.active()) snprintf(line,sizeof(line),"Flow    %u.%u L/min",job.rateTenths/10,job.rateTenths%10);
  else snprintf(line,sizeof(line),"%s",job.result==Watering::Result::Complete ?
                "Complete" : ml ? "Partial delivery" : "No delivery measured");
  text(6,98,line,muted);
}

static void tankVolume(char* line,size_t size,unsigned ml,bool precise=false) {
  if (!ml) snprintf(line,size,"Not set");
  else if (precise && ml%1000) snprintf(line,size,"%u.%03u L",ml/1000,ml%1000);
  else if (ml<500) snprintf(line,size,"<1 L");
  else snprintf(line,size,"%u L",(ml+500)/1000);
}

void Dashboard::wizard(const Navigation& nav,const Controls& c,unsigned pressed) {
  using Stage=CalibrationRun::Stage;
  const auto& run=nav.run;
  char line[48];
  if (run.stage==Stage::Preview) {
    const auto reason=CalibrationRun::blocked(c,nav.draft);
    const auto& cfg=nav.draft;
    if (cfg.inlet) snprintf(line,sizeof(line),"Inlet   %u pulses/L",cfg.inletPpl);
    else {
      char volume[20];
      tankVolume(volume,sizeof(volume),cfg.usableMl,true);
      snprintf(line,sizeof(line),"Use tank: %s",volume);
    }
    text(6,23,line,cyan);
    text(6,36,cfg.outlet ? "Outlet P/L + timing" : cfg.inlet ? "Tank volume + timing" : "Timing only",white);
    text(6,49,"Drains, fills, drains",white);
    text(6,62,"No rain or leaks",muted);
    text(6,76,cfg.outlet ? "Keep bypass fixed" : "No blocked pump check",amber);
    text(6,94,reason ? reason : "Check discharge route",amber);
    keys("Back",c.calibration.tank.available() ? "Last" : "",reason ? "" : "Start",pressed);
  } else if (run.stage==Stage::Failed) {
    text(6,32,run.error ? "Calibration failed" : "Stopped by user",amber);
    if (run.error) text(6,51,run.error,white);
    text(6,86,"Settings unchanged",muted);
    keys("Back","","",pressed);
  } else {
    const bool review=run.stage==Stage::Review;
    if (review || run.stage==Stage::History) {
      const auto& result=review ? run.result : c.calibration;
      const auto& tank=result.tank;
      text(6,23,review ? "Review calibration" : "Last saved calibration",white);
      snprintf(line,sizeof(line),result.info.usedPreset ? "Preset  %llu.%03u L" : "Usable  %llu.%03u L",(unsigned long long)(tank.usableMl/1000),
               unsigned(tank.usableMl%1000));
      text(6,35,line,cyan);
      text(6,48,"      min:sec.ms     s/L",muted);
      auto duration=[&](int y,const char* label,uint32_t ms) {
        const auto rate=FlowTiming::rate(ms,tank.usableMl,0);
        char value[12];
        if (rate) snprintf(value,sizeof(value),"%u.%03u",rate/1000,rate%1000);
        else strcpy(value,"--");
        snprintf(line,sizeof(line),"%-5s %02u:%02u.%03u %8s",label,unsigned(ms/60000),
                 unsigned(ms/1000%60),unsigned(ms%1000),value);
        text(6,y,line,cyan);
      };
      duration(59,"Fill",tank.fillMs);
      duration(70,"Drain",tank.drainMs);
      if (review) {
        if (result.info.outletPpl)
          snprintf(line,sizeof(line),"%u -> %u pulses/L",nav.draft.outletPpl,result.info.outletPpl);
        else strcpy(line,"Outlet P/L unchanged");
        text(6,84,line,green);
        if (result.info.outletPpl) snprintf(line,sizeof(line),"Out %llu pulses",(unsigned long long)run.outlet);
        else strcpy(line,"Save fill + drain timing");
        text(6,96,nav.saveFailed ? "SAVE FAILED" : line,nav.saveFailed ? red : muted);
        keys("Discard","","Save",pressed);
      } else {
        if (result.info.outletPpl) {
          snprintf(line,sizeof(line),"Out %u pulses/L",result.info.outletPpl);
          text(6,82,line,green);
        }
        keys("Back","","",pressed);
      }
      return;
    }
    const char* stages[]={"","Preparing","Raise above low","1  Drain to low","2  Fill to full",
                          "3  Pump to low"};
    text(6,24,stages[unsigned(run.stage)],white);
    const auto ml=nav.draft.inlet ? run.inlet*1000/nav.draft.inletPpl : nav.draft.usableMl;
    snprintf(line,sizeof(line),nav.draft.inlet ? "Fill   %llu.%03u L" : "Preset %llu.%03u L",
             (unsigned long long)(ml/1000),unsigned(ml%1000));
    text(6,42,line,cyan);
    if (nav.draft.outlet) snprintf(line,sizeof(line),"Out    %llu pulses",(unsigned long long)run.outlet);
    else strcpy(line,"No blocked pump check");
    text(6,57,line,nav.draft.outlet ? cyan : amber);
    text(6,82,run.settling ? "Checking stop" : c.pump.command ? "Pump on" :
         c.valve.command ? "Valve open" : (pressed ? "Release buttons" : "Checking interlocks"),amber);
    keys("","STOP","",pressed);
  }
}

// Use the physical LED phase on every page. Dim the same colour between flashes.
void Dashboard::statusLamp(Severity severity,bool led,bool full) {
  if (!full && lit==led) return;
  lit=led;
  const uint16_t color=severity==Severity::Error ? (led ? 0xf800 : 0x5000) :
                       severity==Severity::Warning ? (led ? 0xffe0 : 0x5280) :
                       (led ? green : 0x0280);
  d.fillCircle(146,9,5,color);
  if (full) wifiRing(9);
  else d.present(141,4,11,11);
}

void Dashboard::formatRain(char* line,unsigned size,const Controls& c) {
  const auto depth=c.rainTenths();
  snprintf(line,size,"%u.%u mm",depth/10,depth%10);
}

void Dashboard::render(const Navigation& nav,const Controls& c,const Watering& job,unsigned pressed,bool led,
                       uint32_t now,const Schedule& schedule,const RainForecast& weather,const Network* network) {
  static const DosePreview noClock{};
  const auto& dose=network ? network->forecast : noClock;
  const int minute=schedule.minute;
  const auto& f=c.flow;
  const bool calibrating=nav.page==Page::Wizard;
  const bool setup=nav.page==Page::Zone || nav.page==Page::Web || nav.page==Page::Weather || nav.page==Page::Wifi || nav.weeklyPage() || calibrating || nav.page==Page::ClearStats || nav.page==Page::StatsCleared || nav.page==Page::FactoryReset || nav.page==Page::ClearRain || nav.page==Page::RainEdit || nav.page==Page::Meters || nav.page==Page::Volume || nav.page==Page::Calibration;
  const bool manual=nav.page==Page::Dose || nav.page==Page::Review || nav.page==Page::Job;
  const bool log=nav.page==Page::Alerts || nav.page==Page::Stats || nav.page==Page::NextWatering;
  const auto& cfg=setup ? nav.draft : f.settings;
  const auto& w=cfg.weekly;
  const View view={{int(nav.page),int(nav.group),nav.approvalDraft,int(pressed),int(nav.row),nav.saveFailed,minute,
    c.pump.ready,c.pump.command,c.pump.rearmed,c.valve.ready,c.valve.command,c.valve.rearmed,
    c.field,c.low,c.high,f.blocked,f.inlet.missing,cfg.inlet,cfg.outlet,int(cfg.seconds),int(cfg.rainSetting()),c.draining(),
    int(c.alerts.revision()),c.rainTimeoutTrip,c.extended(),
    c.draining() && !cfg.outlet ? int(c.remaining(now)) : 0,
    int(cfg.inletPpl),int(cfg.outletPpl),int(nav.dose),int(job.state),int(job.result),c.stopFlowTrip,
    int(nav.run.stage),nav.run.settling,int(cfg.usableMl),int(cfg.timeoutFactor),int(cfg.protection.rainMinutes),int(cfg.protection.offLitres),int(cfg.timing.fill),int(cfg.timing.drain),
    int(cfg.rain.collectArea10),int(cfg.rain.waterArea10),int(cfg.rain.retentionPermille),
    int(cfg.rain.memoryDays),int(cfg.rain.minimum10),int(cfg.rain.cap10),int(c.severity()),
    (nav.page==Page::ClearRain || nav.page==Page::Meters) ? int(c.rainTenths()) : 0,
    int(cfg.et0.mode),int(cfg.et0.factorPercent),int(cfg.et0.maximum10),int(nav.weekRow),int(nav.day),int(w.enabled),int(w.depth),int(w.target),int(w.days),int(w.minute),
    int(cfg.screen.brightness),int(cfg.screen.minutes),int(w.rain),int(cfg.runLimit),int(schedule.today),int(schedule.last.outcome),
    int(nav.wifiScreen),int(nav.wifiRow),wifiStrength(),wifi && (nav.page==Page::Web || nav.page==Page::Wifi || nav.page==Page::Home || nav.page==Page::Meters) ? int(wifi->revision) : 0}};
  if (nav.page==Page::Home || nav.page==Page::TestHome) {
    const bool redraw=!initialized || previous!=view;
    if (redraw || now-lastHome>=150) {
      if (!initialized) lastRefresh=now;
      previous=view;
      lastHome=now;
      initialized=true;
      home(c,job,nav.testing(),pressed,schedule,dose,now,redraw);
    }
    statusLamp(c.severity(),led,redraw);
    if (redraw) d.present(0,0,160,128);
    return;
  }
  const bool progress=nav.page==Page::Job && job.active() && now-lastRefresh>=200;
  const bool full=(calibrating && nav.run.active() && now-lastRefresh>=250) || !initialized || previous!=view;
  const bool counters=nav.page==Page::Test && now-lastRefresh>=200 &&
                      (in!=f.inlet.pulses || out!=f.outlet.pulses ||
                       inMl!=f.inlet.microlitres/1000 || outMl!=f.outlet.microlitres/1000);
  if (!full && !progress && !counters && lit==led) return;
  if (progress && !full) {
    // Redraw just the changing rows while pumping, leaving Stop available.
    lastRefresh=now;
    d.fillRect(0,50,160,58,0);
    delivery(job,c.flow.settings);
    d.present(0,50,160,58);
  }
  char line[48];
  if (full) {
    if (manual || calibrating) lastRefresh=now;
    previous=view;
    d.fillScreen(0);
    d.fillRect(0,0,160,18,nav.page==Page::Test ? teal : navy);
    const char* titles[]={"Sprinkl","DEV.MODE","SETUP","RAIN PUMP-OUT","ALERT HISTORY",
      "CALIBRATION","WATER NOW","REVIEW","MANUAL JOB","FLOW / TIMING","RAIN CREDIT","CLEAR RAIN","WEEKLY WATER","WATERING DAYS","WEEKLY WATER","TIMED WEEKLY","FACTORY RESET","STATS.","","WI-FI","CLEAR STATS","CLEAR STATS","NEXT WATERING","OPEN-METEO","WEB ACCESS","TIME ZONE","FIRMWARE","FIRMWARE UPDATE","UNSAVED CHANGES"};
    const uint16_t bg=nav.page==Page::Test ? teal : navy;
    const char* title=nav.page==Page::Meters ? SetupRow::menu(nav.group).title :
                      nav.page==Page::Stats ? (stats.screen==StatsView::Forecast ? "RAIN FORECAST" : stats.mode==StatsView::Options ? "CHART OPTIONS" : stats.screen==StatsView::Year ? "YEAR TO DATE" :
                      stats.screen==StatsView::Tap ? "TAP FILL" : stats.screen==StatsView::Rain ? "ESTIMATED RAIN" :
                      stats.screen==StatsView::PumpOut ? "RAIN PUMP-OUT" : stats.screen==StatsView::Lawn ? "LAWN WATER" : "WATERING") :
                      nav.page==Page::RainEdit && nav.row==SetupRow::Minimum ? "WEEKLY WATER" :
                      nav.page==Page::Job && job.scheduled ? "WEEKLY JOB" :
                      nav.page==Page::Calibration && nav.row==SetupRow::Limit ? "WATERING LIMIT" :
                      nav.page==Page::Calibration && nav.row==SetupRow::RainLimit ? "RAIN PUMP LIMIT" :
                      nav.page==Page::Calibration && nav.row==SetupRow::OffFlow ? "OFF FLOW ALERT" :
                      nav.page==Page::Calibration && nav.row==SetupRow::Factor ? "TIMEOUT FACTOR" :
                      nav.page==Page::Calibration && nav.row==SetupRow::Usable ? "USABLE TANK" :
                      nav.page==Page::Calibration && nav.row==SetupRow::Brightness ? "BACKLIGHT" :
                      titles[unsigned(nav.page)];
    text(5,5,title,white,bg);
    const bool forecast=nav.page==Page::Stats && stats.screen==StatsView::Forecast;
    const int displayMinute=forecast && minute>=0 && network && weather.hasZone()
        ? int(weather.localTime(network->utc)/60%1440) : minute;
    if (displayMinute>=0) snprintf(line,sizeof(line),"%02d:%02d",displayMinute/60,displayMinute%60);
    else strcpy(line,"--:--");
    text(102,5,line,muted,bg);
    if (nav.page==Page::Unsaved) {
      text(6,30,nav.promptFrom==Page::Firmware ? "Firmware approval" : SetupRow::menu(nav.group).title,cyan);
      text(6,51,"Save your changes?",white);
      text(6,73,"Discard restores the",muted);
      text(6,86,"saved settings.",muted);
      keys("Stay","Discard","Save",pressed);
    } else if (nav.page==Page::Firmware) {
      text(5,26,"Local approval",white);
      text(132,26,nav.approvalDraft ? "ON" : "OFF",nav.approvalDraft ? cyan : amber);
      text(5,46,nav.approvalDraft ? "Confirm each update" : "Signed-in users can",white);
      text(5,59,nav.approvalDraft ? "here within 60 seconds." : "install without a",white);
      if (!nav.approvalDraft) text(5,72,"button press here.",white);
      text(5,93,nav.saveFailed ? "Save failed. Retry." : "Signed firmware only",nav.saveFailed ? red : muted);
      keys("Back","Change","Save",pressed);
    } else if (nav.page==Page::Update) {
      text(5,24,nav.updating ? "Approved" : "Install this version?",white);
      text(5,39,nav.updateVersion,white);
      text(5,57,nav.updating ? "Watering paused" : "Pauses watering",muted);
      text(5,70,"Restarts after install",muted);
      snprintf(line,sizeof(line),nav.updating ? "Time left %u s" : "Auto-cancel in %u s",nav.row);
      text(5,90,line,white);
      keys("Cancel","STOP",nav.updating ? "" : "Approve",pressed);
    } else if (nav.page==Page::Weather || nav.page==Page::Zone) {
      weatherPanel(nav,pressed);
    } else if (nav.page==Page::Wifi) {
      wifiPanel(nav,pressed);
    } else if (nav.page==Page::Web) {
      webPanel(nav,pressed);
    } else if (nav.page==Page::Stats) {
      if (stats.screen==StatsView::Forecast)
        forecastPanel(weather,f.settings.weather.policy(),minute>=0 ? network : nullptr,pressed);
      else statsPanel(stats,pressed,minute>=0);
    } else if (nav.page==Page::NextWatering) {
      nextWatering(c,schedule,dose,nav.draft!=f.settings,pressed);
    } else if (nav.weeklyPage()) weeklyPanel(nav,schedule,pressed);
    else if (calibrating) wizard(nav,c,pressed);
    else if (manual) watering(nav,c,job,pressed);
    else if (nav.page==Page::Calibration && nav.row==SetupRow::RainLimit) {
      const auto minutes=cfg.protection.rainMinutes;
      text(6,27,"Max rain pump run",white);
      d.fillRoundRect(4,40,152,19,3,teal);
      if (minutes==ProtectionSettings::unlimitedMinutes) strcpy(line,"Forever");
      else snprintf(line,sizeof(line),"%u min",minutes);
      text(6,47,line,cyan,teal);
      text(6,69,"1-120 min or Forever",muted);
      text(6,82,minutes==ProtectionSettings::unlimitedMinutes ? "Time limit disabled" : "Stops and logs error",amber);
      text(6,96,"Done, then save",green);
      keys("-1 min","Done",minutes==120 ? "Forever" : minutes==ProtectionSettings::unlimitedMinutes ? "" : "+1 min",pressed);
    } else if (nav.page==Page::Calibration && nav.row==SetupRow::OffFlow) {
      text(6,27,"Flow while output off",white);
      d.fillRoundRect(4,40,152,19,3,teal);
      snprintf(line,sizeof(line),"%u L per meter",cfg.protection.offLitres);
      text(6,47,line,cyan,teal);
      text(6,69,"Enabled meters only",muted);
      text(6,82,"Warning only",amber);
      text(6,96,"Done, then save",green);
      keys("-1 L","Done","+1 L",pressed);
    } else if (nav.page==Page::Calibration && nav.row==SetupRow::Brightness) {
      snprintf(line,sizeof(line),"Brightness   %u%%",cfg.screen.brightness);
      text(8,32,line,white);
      d.fillRoundRect(8,50,144,10,3,teal);
      d.fillRoundRect(8,50,int((144*cfg.screen.brightness+50)/100),10,1,cyan);
      text(8,75,"Hold to adjust",muted);
      text(8,94,"Done, then save",green);
      keys("-1%","Done","+1%",pressed);
    } else if (nav.page==Page::Calibration && nav.row==SetupRow::Limit) {
      text(6,25,"Maximum per run",white);
      waterValue(line,sizeof(line),"Max",cfg.runLimit*1000,cfg.rain);
      d.fillRoundRect(4,40,152,19,3,teal);
      text(8,46,line,cyan,teal);
      text(6,67,"Water Now + weekly",white);
      const auto peak=w.peak(cfg.rain.waterArea10);
      snprintf(line,sizeof(line),"Weekly peak: %u L",peak);
      text(6,80,line,w.enabled && peak>cfg.runLimit ? amber : muted);
      text(6,97,w.enabled && peak>cfg.runLimit ? "Weekly exceeds limit" : "Done, then save",
           w.enabled && peak>cfg.runLimit ? amber : green);
      keys("-1 L","Done","+1 L",pressed);
    } else if (nav.page==Page::Calibration && nav.row==SetupRow::Usable) {
      text(6,25,"Low to high float",white);
      tankVolume(line,sizeof(line),cfg.usableMl);
      d.fillRect(2,42,156,18,teal);
      text(6,47,line,cyan,teal);
      text(6,68,"Hold for larger steps",muted);
      text(6,81,cfg.timedWeekly() ? "Needed for timed weekly" : cfg.inlet ? "Or calibrate to measure" : "Required with inlet off",amber);
      text(6,96,"Done, then save",green);
      keys("-1 L","Done","+1 L",pressed);
    } else if (nav.page==Page::Calibration && nav.row==SetupRow::Factor) {
      snprintf(line,sizeof(line),"%u%%",cfg.timeoutFactor);
      d.fillRect(2,23,156,18,teal);
      text(66,28,line,cyan,teal);
      text(6,48,"Max fill",white);
      maxTime(line,sizeof(line),cfg.maxOnMs(cfg.timing.fill));
      text(155-6*int(strlen(line)),48,line,cyan);
      text(6,62,"Max drain",white);
      maxTime(line,sizeof(line),cfg.maxOnMs(cfg.timing.drain));
      text(155-6*int(strlen(line)),62,line,cyan);
      if (cfg.usableMl && (cfg.inlet || cfg.outlet)) {
        text(6,77,cfg.inlet && cfg.outlet ? "Max in/out" : cfg.inlet ? "Max inlet" : "Max outlet",white);
        tankVolume(line,sizeof(line),unsigned(cfg.cycleLimit(1000)),true);
        text(155-6*int(strlen(line)),77,line,cyan);
      } else text(6,77,cfg.usableMl ? "Time limits only" : "Set usable tank first",amber);
      text(6,96,"Done, then save",green);
      keys("-5%","Done","+5%",pressed);
    } else if (nav.page==Page::Calibration && SetupRow::timing(nav.row)) {
      const auto ms=nav.row==SetupRow::Fill ? cfg.timing.fill : cfg.timing.drain;
      text(6,26,nav.row==SetupRow::Fill ? "Fill time per litre" : "Drain time per litre",white);
      snprintf(line,sizeof(line),"%u.%03u s/L",ms/1000,ms%1000);
      d.fillRect(2,42,156,18,teal);
      text(6,47,line,cyan,teal);
      text(6,68,"Hold for larger steps",muted);
      text(6,81,"Used when meter off",amber);
      text(6,96,"Done, then save",green);
      keys("-1 ms","Done","+1 ms",pressed);
    } else if (nav.page==Page::Calibration) {
      const bool inlet=nav.row==SetupRow::InletPpl;
      text(6,26,inlet ? "Inlet meter" : "Outlet meter",white);
      snprintf(line,sizeof(line),"%u pulses / L",inlet ? cfg.inletPpl : cfg.outletPpl);
      d.fillRect(2,42,156,18,teal);
      text(6,47,line,cyan,teal);
      text(6,68,"Hold for larger steps",muted);
      text(6,81,"Range 1 - 9999",muted);
      text(6,96,"Done, then save",green);
      keys("-1","Done","+1",pressed);
    } else if (log) {
      const auto count=c.alerts.size();
      const bool ack=count && c.alerts.at(nav.row).canAck();
      const bool clear=count && c.alerts.at(nav.row).canClear();
      if (!count) text(6,48,"No alerts recorded",green);
      else {
        const auto& item=c.alerts.at(nav.row);
        const bool error=item.severity()==Severity::Error;
        snprintf(line,sizeof(line),"%s  %s  %u / %u",alertId(item.code),error ? "ERROR" : "WARNING",nav.row+1,count);
        text(6,26,line,error ? red : amber);
        text(6,44,item.text(),white);
        text(6,61,item.active ? "ACTIVE" : "HISTORY",item.active ? amber : muted);
        item.formatTime(line,sizeof(line));
        text(6,78,line,muted);
        if (ack) text(6,96,"Ack this trip only",amber);
        if (clear) text(6,96,"Clear this warning",amber);
      }
      keys("Back",ack ? "Ack" : clear ? "Clear" : count>1 ? "Previous" : "",count>1 ? "Next" : "",pressed);
    } else if (nav.page==Page::ClearStats) {
      text(6,24,"Erase all statistics?",white);
      text(6,40,"Watering, savings and",amber);
      text(6,52,"rain history will be",amber);
      text(6,64,"deleted permanently.",amber);
      text(6,81,"Rain credit stays.",muted);
      text(6,96,nav.saveFailed ? "Clear failed. Try again." : "Cannot be undone",red);
      keys("Cancel",nav.saveFailed ? "Retry" : "Clear","",pressed);
    } else if (nav.page==Page::StatsCleared) {
      text(6,34,"Statistics cleared",cyan);
      text(6,56,"Settings and rain",white);
      text(6,69,"credit are unchanged.",white);
      keys("Back","","",pressed);
    } else if (nav.page==Page::FactoryReset) {
      text(6,23,"Restore defaults?",white);
      text(6,37,"Clears schedule, rain,",amber);
      text(6,49,"calibration, Wi-Fi and",amber);
      text(6,61,"last watering record.",amber);
      text(6,77,"Keeps Stats and alerts",muted);
      text(6,95,nav.saveFailed ? "Save failed. Try again." : "Cannot be undone",red);
      keys("Cancel","Reset","",pressed);
    } else if (nav.page==Page::ClearRain) {
      text(6,26,"Clear rain credit?",white);
      formatRain(line,sizeof(line),c);
      d.fillRoundRect(4,41,152,19,3,teal);
      text(8,47,line,cyan,teal);
      text(6,70,"Reset to 0.0 mm?",white);
      text(6,90,nav.saveFailed ? "Save failed. Try again." : "Cannot be undone",amber);
      keys("Cancel","Clear","",pressed);
    } else if (nav.page==Page::RainEdit) {
      const char* names[]={"Rain retention","Rain memory","Maximum rain credit",
                           "Roof collection area","Lawn watering area","Minimum dose"};
      const char* hints[]={"Kept each midnight","Includes today","0 clears credit",
                           "Roof feeding the tank","Area being irrigated","Defer smaller doses"};
      const unsigned index=nav.row-SetupRow::Retention;
      text(6,26,names[index],white);
      rainValue(line,sizeof(line),nav.row,cfg.rain);
      d.fillRect(2,42,156,18,teal);
      text(6,47,line,cyan,teal);
      text(6,68,hints[index],muted);
      if (nav.row==SetupRow::Minimum) {
        const auto& rain=cfg.rain;
        const auto ml=rain.volumeUl(rain.minimum10*100000u)/1000;
        if (ml%100) snprintf(line,sizeof(line),"Below %u.%02u L: defer",unsigned(ml/1000),unsigned(ml/10%100));
        else if (rain.minimum10) snprintf(line,sizeof(line),"Below %u.%u L: defer",unsigned(ml/1000),unsigned(ml/100%10));
        else strcpy(line,"No minimum");
        text(6,81,line,white);
      } else text(6,81,nav.row==SetupRow::Memory ? "Range: 1 to 14 days" : "Hold for larger steps",muted);
      text(6,96,"Done, then save",green);
      const bool percent=nav.row==SetupRow::Retention;
      const bool area=nav.row==SetupRow::CollectArea || nav.row==SetupRow::WaterArea;
      if (nav.row==SetupRow::Memory) keys("-1 day","Done","+1 day",pressed);
      else if (nav.row==SetupRow::Minimum) keys("-0.2","Done","+0.2",pressed);
      else keys(percent ? "-1%" : area ? "-1 m2" : "-0.1","Done",percent ? "+1%" : area ? "+1 m2" : "+0.1",pressed);
    } else if (nav.page==Page::Volume) {
      text(6,26,"When rain fills tank",white);
      if (cfg.rainSetting()) snprintf(line,sizeof(line),cfg.outlet ? "Pump out   %u L" : "Time limit  %u s",cfg.rainSetting());
      else strcpy(line,"Pump out   OFF");
      d.fillRect(2,42,156,18,teal);
      text(6,47,line,cyan,teal);
      text(6,68,"Hold +/- to repeat",muted);
      text(6,80,"0 disables pump-out",muted);
      text(6,96,cfg.outlet ? "Done, then save" : "No flow monitoring",cfg.outlet ? green : amber);
      keys(cfg.outlet ? "-1 L":"-1 s","Done",cfg.outlet ? "+1 L":"+1 s",pressed);
    } else if (nav.page==Page::Meters) {
      const char* options[]={
        "Alerts","Weekly watering","Next watering","Clear rain meter","Calib. FlowMet./Timing","Wi-Fi","Open-Meteo","Dev.Mode","Web access","Time zone","Firmware update",
        "Backlight","Screen timeout",
        "Rain retention","Rain memory","Rain cap",
        "Collect area","Water area","Minimum dose",
        "Usable tank","Max/run","No flow delay",cfg.outlet ? "Rain pump-out":"Rain timeout","Rain pump limit",
        "Inlet meter","Outlet meter","Inlet pulses/L","Outlet pulses/L","Fill s/L","Drain s/L",
        "Timeout factor","Max fill time","Max drain time",
        "Off flow alert",
        "Save settings","Clear Statistics","Factory Reset",
        "Watering","Rain management","Tank & flow meters","Connectivity","Display & time","System","Protection"};
      static_assert(sizeof(options)/sizeof(options[0])==SetupRow::Count,"Missing setup label");
      constexpr unsigned visibleRows=7;
      const auto& menu=SetupRow::menu(nav.group);
      const unsigned pos=menu.index(nav.row);
      const unsigned last=pos+1<menu.count ? pos+1 : pos;
      const unsigned first=last<visibleRows ? 0 : last+1-visibleRows;
      for (unsigned n=first;n<menu.count && n<first+visibleRows;++n) {
        const auto i=menu.rows[n];
        uint16_t shade=i==nav.row ? teal : 0;
        int y=20+13*(n-first);
        d.fillRect(2,y,156,13,shade);
        if (n>first && (i==SetupRow::Save || i==SetupRow::ClearStats || i==SetupRow::ClearRain))
          d.drawFastHLine(4,y,152,0x29c8);
        text(6,y+3,options[i],(i==SetupRow::ClearStats || i==SetupRow::FactoryReset || i==SetupRow::ClearRain) ? amber : i==SetupRow::Save ? cyan : white,shade);
        const auto value=[&](const char* str,uint16_t color) {
          text(155-6*int(strlen(str)),y+3,str,color,shade);
        };
        if (nav.group==SetupRow::Root || i==SetupRow::ProtectionMenu) value(">",cyan);
        if (i==SetupRow::Web && wifi && wifi->web.ready) value(wifi->web.enabled ? "ON" : "OFF",cyan);
        if (i==SetupRow::Wifi && wifi && wifi->available)
          value(wifi->online() ? "ONLINE" : wifi->setup() ? "SETUP" : wifi->state==WifiState::Off ? "OFF" : "OFFLINE",wifi->online() ? cyan : amber);
        if (i==SetupRow::Weekly) value(cfg.timedWeekly() ? "TIMED" : w.enabled ? "ON" : "OFF",cfg.timedWeekly() ? amber : cyan);
        if (i==SetupRow::Zone) value(cfg.weather.automatic() ? "Location" : "Manual",cyan);
        if (i==SetupRow::Weather) value(!cfg.weather.valid() ? "SET LOC" : cfg.weather.enabled ? "ON" : "OFF",cfg.weather.valid() ? cyan : amber);
        if (i==SetupRow::ClearRain) {
          formatRain(line,sizeof(line),c);
          value(line,cyan);
        }
        if (i==SetupRow::Save && nav.saveFailed) value("FAILED",amber);
        if (i==SetupRow::Inlet || i==SetupRow::Outlet)
          value((i==SetupRow::Outlet ? cfg.outlet : cfg.inlet)?"ON":"OFF/TIME",cyan);
        if (i==SetupRow::RainLimit || i==SetupRow::OffFlow) {
          if (i==SetupRow::OffFlow) snprintf(line,sizeof(line),"%u L",cfg.protection.offLitres);
          else if (cfg.protection.rainMinutes==ProtectionSettings::unlimitedMinutes) strcpy(line,"Forever");
          else snprintf(line,sizeof(line),"%u min",cfg.protection.rainMinutes);
          value(line,cyan);
        }
        if (i==SetupRow::Rain) {
          if (cfg.rainSetting()) snprintf(line,sizeof(line),cfg.outlet ? "%u L":"%u s",cfg.rainSetting());
          else strcpy(line,"OFF");
          value(line,cyan);
        }
        if (i==SetupRow::InletPpl || i==SetupRow::OutletPpl) {
          snprintf(line,sizeof(line),"%u",i==SetupRow::InletPpl ? cfg.inletPpl : cfg.outletPpl);
          value(line,cyan);
        }
        if (i==SetupRow::Brightness || i==SetupRow::Timeout) {
          if (i==SetupRow::Brightness) snprintf(line,sizeof(line),"%u%%",cfg.screen.brightness);
          else if (cfg.screen.minutes) snprintf(line,sizeof(line),"%u min",cfg.screen.minutes);
          else strcpy(line,"Never");
          value(line,cyan);
        }
        if (i==SetupRow::Limit) {
          snprintf(line,sizeof(line),"%u L",cfg.runLimit);
          value(line,cyan);
        }
        if (i==SetupRow::Usable) {
          tankVolume(line,sizeof(line),cfg.usableMl);
          value(line,cfg.usableMl ? cyan : amber);
        }
        if (i==SetupRow::Factor) {
          snprintf(line,sizeof(line),"%u%%",cfg.timeoutFactor);
          value(line,cyan);
        }
        if (i==SetupRow::MaxFill || i==SetupRow::MaxDrain) {
          maxTime(line,sizeof(line),cfg.maxOnMs(i==SetupRow::MaxFill ? cfg.timing.fill : cfg.timing.drain));
          value(line,muted);
        }
        if (i==SetupRow::Fill || i==SetupRow::Drain) {
          const auto ms=i==SetupRow::Fill ? cfg.timing.fill : cfg.timing.drain;
          snprintf(line,sizeof(line),"%u.%03u",ms/1000,ms%1000);
          value(line,cyan);
        }
        if (i>=SetupRow::Retention && i<=SetupRow::Minimum) {
          rainValue(line,sizeof(line),i,cfg.rain);
          value(line,cyan);
        }
        if (i==SetupRow::Delay) {
          snprintf(line,sizeof(line),"%u s",cfg.seconds);
          value(line,cyan);
        }
      }
      keys(nav.group==SetupRow::Root ? "Home" : "Back","Next",nav.row==SetupRow::Save ? "Save" : (nav.row>=SetupRow::WateringMenu || nav.row<=SetupRow::Firmware || nav.row==SetupRow::ClearStats || nav.row==SetupRow::FactoryReset) ? "Open" :
           (nav.row==SetupRow::MaxFill || nav.row==SetupRow::MaxDrain) ? "" :
           nav.row==SetupRow::Timeout ? (cfg.screen.minutes==10 ? "Never" : "+1 min") :
           nav.row==SetupRow::Delay ? "+1 s" : (nav.row==SetupRow::Inlet || nav.row==SetupRow::Outlet) ? "Change" : "Edit",pressed);
    } else {
      const auto severity=c.severity();
      const auto color=severity==Severity::Error ? red : severity==Severity::Warning ? amber : green;
      d.drawRoundRect(5,23,44,49,5,muted);
      const int height=c.low ? (c.high ? 22 : 41) : 3;
      if (c.field && (c.low || c.high)) d.fillRect(9,68-height,36,height,cyan);
      text(56,24,!c.field?"UNKNOWN":!c.low?(c.high?"LOW":"INVALID"):c.high?"BETWEEN":"FULL",cyan);
      text(56,36,c.field?"24 V OK":"24 V LOW",c.field?green:red);
      snprintf(line,sizeof(line),"Pump %s",state(c.pump));
      text(56,50,line,c.pump.command?green:white);
      snprintf(line,sizeof(line),"Valve %s",state(c.valve));
      text(56,62,line,c.valve.command?green:white);
      if (c.tripped()) keys("Back","Ack","",pressed);
      else if (c.active()) keys("Valve","Home","Pump",pressed);
      else if (c.pump.rearmed || c.valve.rearmed) keys("Valve","Exit","Pump",pressed);
      else keys("Back","Rearm","",pressed);
      if (c.tripped()) {
        const AlertEntry trip{c.primaryTrip(),0,true,0};
        snprintf(line,sizeof(line),"%s %s",alertId(trip.code),trip.text());
        text(6,102,line,red);
      } else text(6,102,c.message(),color);
    }
  }
  if ((full || counters) && nav.page==Page::Test) {
    if (counters || !initialized) {
      lastRefresh=now;
      in=f.inlet.pulses;
      out=f.outlet.pulses;
      inMl=f.inlet.microlitres/1000;
      outMl=f.outlet.microlitres/1000;
    }
    d.fillRect(0,76,160,24,0);
    for (int i=0;i<2;++i) {
      bool enabled=i ? cfg.outlet : cfg.inlet;
      const auto pulses=i ? out : in;
      const auto volume=i ? f.outlet.microlitres : f.inlet.microlitres;
      const char* label=i ? "OUT" : "IN ";
      if (!enabled)
        snprintf(line,sizeof(line),"%-3s %-5s %llu.%02u L",label,"TIMED",
          (unsigned long long)(volume/1000000),
          unsigned(volume%1000000)/10000);
      else snprintf(line,sizeof(line),"FLOW %s %llu",label,(unsigned long long)pulses);
      text(6,78+i*12,line,enabled ? white : amber);
    }
    if (!full) d.present(0,76,160,24);
  }
  statusLamp(c.severity(),led,full);
  if (full) d.present(0,0,160,128);
  initialized=true;
}
}
