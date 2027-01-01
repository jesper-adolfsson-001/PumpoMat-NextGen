#include "PumpoMat.h"
#include "PumpOutRain.h"
#include "sprinkl.h"
#include <stdio.h>

namespace pumpomat {
void Application::playIntro() {
  Display& screen=hal.display();
  if (!screen.buffered()) return;
  const uint32_t start = hal.millis();
  while (hal.millis() - start < sprinkl::durationMs) {
    uint32_t now = hal.millis();
    sprinkl::draw(screen, now - start);
    screen.present(0, 0, 160, 128);
    uint32_t spent = hal.millis() - now;
    hal.delayMs(spent < 33 ? 33 - spent : 1);
  }
}

void Application::setup() {
  hal.begin();
  dashboard.wifi=hal.wifiUi();
  dashboard.provider=hal.forecastUi();
  control.alerts.restore(hal);
  const auto stored=hal.meterSettings();
  auto& screen=control.flow.settings.screen;
  if (stored.screen.brightness>=1 && stored.screen.brightness<=100) screen.brightness=stored.screen.brightness;
  if (stored.screen.minutes<=10) screen.minutes=stored.screen.minutes;
  brightness=screen.brightness;
  hal.startBacklight(brightness);
  playIntro();
  lastKey=hal.millis();
  control.flow.settings.decode(stored.word);
  control.calibration={stored.tank,stored.lastCalibration};
  const auto volume=stored.usableMl==UINT32_MAX ? stored.tank.usableMl : stored.usableMl;
  control.flow.settings.usableMl=volume<=MeterSettings::maxUsableMl ? unsigned(volume) : 0;
  if (stored.rain.policy.valid()) {
    control.flow.settings.rain=stored.rain.policy;
    control.balance.credit.configure(stored.rain.policy.creditSettings());
    if (!control.balance.credit.restore(stored.creditDay,stored.credits,stored.rain.creditNm))
      control.storageWarning=true;
    control.balance.debtUl=stored.debtUl;
  } else control.storageWarning=true;
  savedMl=stored.savedMl;
  delivery=stored.delivery;
  control.flow.settings.timing=stored.timing;
  control.flow.settings.timing.resolve(stored.tank);
  auto& cfg=control.flow.settings;
  auto restoredWeather=stored.weather;
  if (!restoredWeather.enabled && restoredWeather.automatic()) restoredWeather.manual();
  if (restoredWeather.valid()) cfg.weather=restoredWeather;
  else control.storageWarning=true;
  applyZone();
  weatherPolicy=cfg.weather.policy();
  cfg.protection=stored.protection;
  cfg.protection.validate();
  cfg.timeoutFactor=TimeoutFactor::validated(stored.timeoutFactor);
  cfg.runLimit=stored.runLimit && stored.runLimit<=maxRunLitres ? stored.runLimit : 1;
  localApproval=stored.otaPolicy!=MeterRecord::approvalOff;
  manualLitres=stored.manualLitres && stored.manualLitres<=maxRunLitres ?
               stored.manualLitres : MeterRecord::defaultDose;
  if (manualLitres>cfg.runLimit) manualLitres=cfg.runLimit;
  cfg.weekly=stored.weekly;
  // A legacy or incomplete record must never silently enable unattended timing.
  if (cfg.timedWeekly() && (stored.timedWeeklyApproved!=1 || !stored.timing.valid() || cfg.weeklyError())) {
    cfg.weekly.enabled=0;
    control.storageWarning=true;
    hal.log("Timed weekly watering disabled: review setup\n");
  }
  if (cfg.weekly.invalid(cfg.rain.waterArea10,cfg.weekly.enabled ? cfg.runLimit : maxRunLitres)) {
    if (cfg.weekly.enabled) control.storageWarning=true;
    cfg.weekly=Weekly{};
  }
  // Validate the extension only after restoring the legacy schedule and timing.
  cfg.et0=stored.et0;
  if (!cfg.et0.valid() || (cfg.et0.mode==Et0Policy::Automatic && cfg.weeklyError())) {
    cfg.et0=Et0Policy{};
    control.storageWarning=true;
  }
  schedule.last=stored.last;
  claim=stored.stats;
  accountSchedule();
  keys.begin(hal);
  hal.log(hal.display().buffered() ? "TFT framebuffer ready\r\n" : "TFT direct drawing\r\n");
  updateAlertClock();
  control.alerts.observe(Alert::Save,control.storageError(),hal.millis());
  control.update();
  // A simulator can boot with a valid clock before the first publication.
  if (network) network->forecast=schedule.preview(cfg,control.balance);
  refresh();
}

void Application::enterTest() {
  nav.page=Page::Test;
  lastAction=hal.millis();
  hal.log("Hardware test\n");
}

// Both network and front panel pass through this gate. Test permission
// expires even if the caller leaves the browser without sending Stop.
void Application::dispatch(Command cmd) {
  if (cmd==Command::None) return;
  if (cmd==Command::Stop) {
    const bool rain=control.draining();
    control.stop();
    nav=Navigation{};
    hal.log(rain ? "Rain pump-out cancelled\n" : "Test stopped\n");
    return;
  }
  if (cmd==Command::EnterTest) {
    if (nav.page==Page::Home) enterTest();
    return;
  }
  if (!nav.testing() || control.tripped()) return;
  lastAction=hal.millis();
  switch (cmd) {
    case Command::Rearm: control.rearm(); break;
    case Command::PumpOn: case Command::PumpOff:
      control.set(control.pump,cmd==Command::PumpOn); break;
    case Command::ValveOn: case Command::ValveOff:
      control.set(control.valve,cmd==Command::ValveOn); break;
    default: break;
  }
}

void Application::startWatering(unsigned litres) {
  tapUl=0;
  deliveryDay=eventDay();
  manualBoundaryMl=0;
  job.start(control,litres,hal.millis(),false,keys.pressed!=0);
  nav.page=Page::Job;
  hal.log(job.active() ? "Manual watering started\n" : "Manual start blocked\n");
}

WateringBalance Application::balanceFor(const MeterSettings& settings,Reset reset) const {
  auto next=control.balance;
  next.credit.configure(settings.rain.creditSettings());
  if (reset!=Reset::None) next.credit.clear();
  if (reset==Reset::Factory || settings.changesDemand(control.flow.settings)) next.debtUl=0;
  return next;
}

#ifdef PUMPOMAT_SIL
DosePreview Application::previewSchedule(const MeterSettings& settings) const {
  auto future=schedule;
  future.nextRain=rainForStart(future.next(settings.weekly),settings.weekly.minute);
  return future.preview(settings,balanceFor(settings,Reset::None));
}

bool Application::scheduleIdle() const {
  return !update.pending() && network && network->ready && network->pending==Command::None &&
         nav.page==Page::Home && !keys.pressed && !nav.run.active() &&
         !job.active() && !control.active() && !control.draining();
}

bool Application::acknowledgeWeb(unsigned age) {
  if (!scheduleIdle() || age>=control.alerts.size()) return false;
  const auto& entry=control.alerts.at(age);
  if (!entry.canAck() && !entry.canClear()) return false;
  control.acknowledge(entry.code);
  dashboard.invalidate();
  publish();
  return true;
}

const char* Application::maintenanceState() const {
  if (nav.page==Page::Wizard) return nav.run.active() ? "Calibration running" : "Calibration";
  if (nav.page==Page::ClearStats) return "Clear statistics";
  if (nav.page==Page::ClearRain) return "Clear rain credit";
  if (nav.page==Page::FactoryReset) return "Factory reset";
  return scheduleIdle() ? "Ready" : "Busy";
}

bool Application::requestMaintenance(Page page) {
  if (!scheduleIdle() || waking) return false;
  unsigned row;
  switch (page) {
    case Page::Wizard: row=SetupRow::Wizard; break;
    case Page::ClearStats: row=SetupRow::ClearStats; break;
    case Page::ClearRain: row=SetupRow::ClearRain; break;
    case Page::FactoryReset: row=SetupRow::FactoryReset; break;
    default: return false;
  }
  nav=Navigation{};
  nav.draft=control.flow.settings;
  nav.row=row;
  nav.page=page;
  lastKey=hal.millis();
  asleep=false;
  webPrompt=true;
  dashboard.invalidate();
  publish();
  return true;
}

bool Application::saveSchedule(MeterSettings settings) {
  if (control.flow.settings.et0.mode==Et0Policy::Automatic) settings.checkEt0Mode();
  if (!scheduleIdle() || !applySettings(settings,control.calibration)) return false;
  dashboard.invalidate();
  publish();
  return true;
}
#endif

bool Application::persist(const MeterSettings& settings,const CalibrationResult& calibration,Reset reset) {
  MeterRecord record;
  record.stats=claim;
  record.word=settings.encode();
  record.screen=settings.screen;
  record.weekly=settings.weekly;
  record.et0=settings.et0;
  record.weather=settings.weather;
  record.timedWeeklyApproved=settings.timedWeekly();
  record.runLimit=settings.runLimit;
  if (reset!=Reset::Factory) {
    if (!localApproval) record.otaPolicy=MeterRecord::approvalOff;
    record.last=schedule.last;
    record.delivery=delivery;
    record.manualLitres=manualLitres>settings.runLimit ? settings.runLimit : manualLitres;
  }
  record.usableMl=settings.usableMl;
  record.protection=settings.protection;
  record.timeoutFactor=settings.timeoutFactor;
  record.tank=calibration.tank;
  record.lastCalibration=calibration.info;
  record.timing=settings.timing;
  auto next=balanceFor(settings,reset);
  record.rain.policy=settings.rain;
  record.rain.utc=network ? network->utc : 0;
  record.rain.creditNm=next.credit.depthNm();
  record.creditDay=next.credit.date();
  next.credit.store(record.credits);
  record.debtUl=next.debtUl;
  record.savedMl=reset==Reset::Factory ? 0 : savedMl;
  const bool ok=hal.saveMeterSettings(record);
  const auto now=hal.millis();
  control.storageWarning=!ok;
  control.alerts.observe(Alert::Save,control.storageError(),now);
  if (ok) {
#ifdef PUMPOMAT_SIL
    if (reset!=Reset::None || settings!=control.flow.settings) ++scheduleRevision;
#endif
    if (reset==Reset::Factory || settings.weather!=control.flow.settings.weather) {
      ++weatherGeneration;
      setEt0Week(Et0Week{});
      replaceForecast(RainForecast{});
      weatherPolicy=settings.weather.policy();
    }
    localApproval=record.otaPolicy!=MeterRecord::approvalOff;
    manualLitres=record.manualLitres;
    if (reset!=Reset::Factory && control.balance.debtUl && !next.debtUl) {
      StatsDelta closing;
      closing.flags=DebtChanged;
      queueEvent({eventDay(),settings.rain.waterArea10,0,closing,0});
    }
    control.balance=next;
    forecastDirty=true;
    savedMl=record.savedMl;
    balanceDirty=balanceRetry=false;
    schedule.dirty=false;
  }
  return ok;
}

void Application::readStatistics(StatsView& view) const {
  const auto& settings=control.flow.settings;
  const auto area=settings.rain.waterArea10;
  view.refresh(eventDay(),hal.statsStorage(),area);
}

void Application::clearStatistics() {
  auto* storage=hal.statsStorage();
  nav.saveFailed=true;
  if (!storage || control.active() || job.active() || nav.run.active()) return;
  // Commit the replay guard before removing the weeks that contain receipts.
  // Keep the last occurrence and sequence so today's dose cannot start again.
  if (claim.sequence && claim.finishedDay!=StatsClaim::clearedDay) {
    const auto previous=claim.finishedDay;
    claim.finishedDay=StatsClaim::clearedDay;
    if (!persist(control.flow.settings,control.calibration)) {
      claim.finishedDay=previous;
      return;
    }
  }
  if (!storage->clearHistory()) return;
  pendingCount=0;
  referenceDay=eventDay();
  referencesDirty=referenceRetry=referenceActive=false;
  undated=false;
  control.statsWarning=false;
  dashboard.stats.latest();
  dashboard.stats.dirty=true;
  nav.saveFailed=false;
  nav.page=Page::StatsCleared;
}

void Application::factoryReset() {
  // Commit one complete record before changing live settings. Keep the
  // separate diagnostic history, live interlocks and hardware counters.
  const MeterSettings defaults;
  if (!persist(defaults,CalibrationResult{},Reset::Factory)) {
    nav.saveFailed=true;
    return;
  }
  control.stop();
  if (dashboard.wifi) dashboard.wifi->pending=WifiAction::Reset;
  control.flow.settings=defaults;
  referenceActive=false;
  applyZone();
  control.flow.rain=RainBalance{};
  control.level=TankLevel{};
  control.calibration=CalibrationResult{};
  schedule.last=Occurrence{};
  job=Watering{};
  nav=Navigation{};
}

void Application::save(const MeterSettings& settings,const CalibrationResult& calibration) {
  if (nav.group==SetupRow::ProtectionMenu && nav.beforeProtection!=control.flow.settings) {
    // A protection save must not enable an unconfirmed tank or meter change.
    auto updated=control.flow.settings;
    updated.seconds=settings.seconds;
    updated.timeoutFactor=settings.timeoutFactor;
    updated.protection.offLitres=settings.protection.offLitres;
    if (applySettings(updated,control.calibration)) nav.up();
    else nav.saveFailed=true;
    return;
  }
  if (!settings.weather.valid()) {
    nav.page=Page::Weather;
    nav.group=SetupRow::WateringMenu;
    nav.row=SetupRow::Weather;
    nav.weather.row=WeatherRow::Location;
    return;
  }
  if ((!settings.inlet || settings.timedWeekly()) && !settings.usableMl) {
    nav.group=SetupRow::TankMenu;
    nav.row=SetupRow::Usable;
    nav.page=Page::Calibration;
    return;
  }
  const auto error=settings.weeklyError();
  if (error && (settings.weekly.enabled || settings.et0.mode==Et0Policy::Automatic ||
                settings.changesDemand(control.flow.settings))) {
    // A new calibration can push an approved timed dose over the pump limit.
    // The weekly editor would only show the old, still valid draft.
    if (nav.page==Page::Wizard) {
      nav.run.stage=CalibrationRun::Stage::Failed;
      nav.run.error=error;
      return;
    }
    nav.page=Page::Weekly;
    nav.weekRow=WeekRow::Save;
    nav.saveFailed=false;
    return;
  }
  // All settings saves pass here, including disabling the outlet on a live schedule.
  if (settings.timedWeekly() && !control.flow.settings.timedWeekly() && nav.page!=Page::ConfirmTimed) {
    nav.confirmFrom=nav.page;
    nav.page=Page::ConfirmTimed;
    nav.saveFailed=false;
    return;
  }
  if (applySettings(settings,calibration)) nav=Navigation{};
  else nav.saveFailed=true;
}

bool Application::applySettings(const MeterSettings& settings,const CalibrationResult& calibration) {
  if (!settings.et0.valid() || (settings.et0.mode==Et0Policy::Automatic && settings.weeklyError())) return false;
  if (!persist(settings,calibration)) return false;
  control.calibration=calibration;
  auto& flow=control.flow;
  if (flow.settings.inletPpl!=settings.inletPpl || flow.settings.outletPpl!=settings.outletPpl)
    flow.rain=RainBalance{};
  if (!flow.settings.rainSetting() && settings.rainSetting() && !control.high)
    control.rainEnabled(keys.pressed);
  referencesDirty=true;
  flow.settings=settings;
  applyZone();
  return true;
}

void Application::navigate(unsigned edges,unsigned step) {
  const bool left=edges&1, middle=edges&2, right=edges&4;
  if (nav.page==Page::Unsaved) {
    if (keys.pressed!=edges || keys.raw()!=edges) return;
    if (left) nav.page=nav.promptFrom;
    else if (middle) {
      if (nav.promptFrom==Page::Firmware) nav.approvalDraft=localApproval;
      else {
        nav.draft=nav.group==SetupRow::ProtectionMenu ? nav.beforeProtection : control.flow.settings;
        nav.up();
      }
      nav.page=Page::Meters;
      nav.saveFailed=false;
    } else if (right) {
      nav.page=nav.promptFrom;
      if (nav.page!=Page::Firmware) {
        nav.row=SetupRow::Save;
        save(nav.draft,control.calibration);
        return;
      }
      // Continue through the firmware policy's separate save path.
    }
    if (nav.page!=Page::Firmware || !right) return;
  }
  if (nav.page==Page::NextWatering) {
    if (left) nav.page=Page::Meters;
    else if (right && !(nav.draft!=control.flow.settings)) nav=Navigation{};
    return;
  }
  if (nav.page==Page::Firmware) {
    if (left && nav.approvalDraft!=localApproval) {
      nav.promptFrom=nav.page;
      nav.page=Page::Unsaved;
    } else if (left) {
      nav.saveFailed=false;
      nav.page=Page::Meters;
    } else if (middle && keys.pressed==2) {
      nav.approvalDraft=!nav.approvalDraft;
      nav.saveFailed=false;
    } else if (right && keys.pressed==4 && keys.raw()==4) {
      // Save only the panel policy. Unrelated Setup edits remain drafts.
      const bool previous=localApproval;
      localApproval=nav.approvalDraft;
      nav.saveFailed=previous!=localApproval && !persist(control.flow.settings,control.calibration);
      if (nav.saveFailed) localApproval=previous;
      else nav.page=Page::Meters;
    }
    return;
  }
  if (nav.page==Page::Web) {
    auto* ui=dashboard.wifi;
    auto& screen=nav.wifiScreen;
    if (!ui || !ui->web.ready) nav.page=Page::Meters;
    else if (ui->pending==WifiAction::None) {
      if (screen==WifiScreen::Menu) {
        if (left) nav.page=Page::Meters;
        else if (middle) nav.wifiRow=(nav.wifiRow+1)%6;
        else if (right) {
          if (!nav.wifiRow) {
            if (ui->web.enabled) { ui->pending=WifiAction::PairWeb; screen=WifiScreen::Code; }
          } else screen=nav.wifiRow==1 ? WifiScreen::Help : WifiScreen::Confirm;
        }
      } else if (left) {
        if (screen==WifiScreen::Code) ui->pending=WifiAction::CancelWeb;
        screen=WifiScreen::Menu;
      } else if (screen==WifiScreen::Confirm && middle && keys.pressed==2) {
        const WifiAction actions[]={WifiAction::TogglePassword,WifiAction::GenerateWeb,
                                    WifiAction::DisconnectWeb,WifiAction::ToggleWeb};
        ui->pending=actions[nav.wifiRow-2];
        screen=WifiScreen::Menu;
      }
    }
    dashboard.invalidate();
    return;
  }
  if (nav.page==Page::Wifi) {
    wifiInput(left,middle,right);
    dashboard.invalidate();
    return;
  }
  if (nav.page==Page::Zone) {
    auto& editor=nav.weather;
    auto& w=nav.draft.weather;
    if (editor.zonePage) editor.chooseZone(w,left,middle,right);
    else if (left) { nav.page=Page::Meters; nav.saveFailed=false; }
    else if (middle) editor.row=editor.row==0 && w.automatic() ? 2 : (editor.row+1)%3;
    else if (right) {
      if (editor.row==0) {
        if (w.automatic()) w.manual();
        else if (w.enabled && w.located()) w.locate();
      } else if (editor.row==1) {
        editor.openZone(w);
      } else save(nav.draft,control.calibration);
    }
    dashboard.invalidate();
    return;
  }
  if (nav.page==Page::Weather) {
    auto& editor=nav.weather;
    auto& w=nav.draft.weather;
    if (editor.editing) editor.edit(w,left,middle,right);
    else if (left) { nav.page=Page::Meters; nav.saveFailed=false; }
    else if (middle) editor.row=(editor.row+1)%(dashboard.provider ? WeatherRow::Count : WeatherRow::Refresh);
    else if (right) {
      nav.saveFailed=false;
      switch (editor.row) {
        case WeatherRow::Enable:
          w.setEnabled(!w.enabled);
          nav.draft.checkEt0Mode();
          break;
        case WeatherRow::Location: editor.open(w); break;
        case WeatherRow::Hours: w.hours=w.hours==96 ? 6 : w.hours+6; break;
        case WeatherRow::Pop: w.minimumPop=w.minimumPop==100 ? 0 : w.minimumPop+5; break;
        case WeatherRow::Forget:
          w.latitude=w.longitude=WeatherSettings::unset;
          w.setEnabled(false);
          nav.draft.checkEt0Mode();
          break;
        case WeatherRow::Save: save(nav.draft,control.calibration); break;
        case WeatherRow::Refresh:
          if (dashboard.provider) dashboard.provider->refresh=true;
          break;
      }
    }
    dashboard.invalidate();
    return;
  }
  if (nav.page==Page::Stats) {
    if (dashboard.stats.input(left,middle,right,schedule.minute>=0 && schedule.homeRain.ready())) nav=Navigation{};
    dashboard.invalidate();
    return;
  }
  if (nav.page==Page::TestHome) {
    if (middle) dispatch(Command::Stop);
    else if (right) nav.page=Page::Test;
    return;
  }
  if (nav.page==Page::Test) {
    if (middle && control.active() && !control.tripped()) {
      nav.page=Page::TestHome;
      return;
    }
    lastAction=hal.millis();
    bool enabled=control.pump.rearmed || control.valve.rearmed;
    if (left && !middle && (control.tripped() || !enabled)) {
      const bool fromSystem=nav.group==SetupRow::SystemMenu;
      dispatch(Command::Stop);
      if (fromSystem) {
        nav.page=Page::Meters;
        nav.enterGroup(SetupRow::SystemMenu);
        nav.draft=control.flow.settings;
      }
    } else if (control.tripped()) {
      if (middle) {
        control.acknowledge(control.primaryTrip());
        dispatch(Command::Stop);
      }
    } else if (middle) {
      dispatch(enabled ? Command::Stop : Command::Rearm);
    } else if (enabled) {
      if (left) dispatch(control.valve.command ? Command::ValveOff : Command::ValveOn);
      if (right) dispatch(control.pump.command ? Command::PumpOff : Command::PumpOn);
    }
    return;
  }
  if (nav.page==Page::Alerts) {
    const auto count=control.alerts.size();
    if (left) {
      nav.page=Page::Meters;
      nav.row=SetupRow::Alerts;
    }
    else if (middle && count && (control.alerts.at(nav.row).canAck() || control.alerts.at(nav.row).canClear())) {
      if (keys.pressed==2) control.acknowledge(control.alerts.at(nav.row).code);
    }
    // History starts at the newest entry. Next always browses, even on a trip.
    else if (middle && count>1) nav.row=(nav.row+count-1)%count;
    else if (right && count>1) nav.row=(nav.row+1)%count;
    return;
  }
  if (nav.page==Page::Wizard) {
    using Stage=CalibrationRun::Stage;
    if (nav.run.stage==Stage::History) {
      if (left) nav.run.stage=Stage::Preview;
    } else if (middle && nav.run.stage==Stage::Preview && control.calibration.tank.available()) {
      nav.run.stage=Stage::History;
    } else if (left) {
      nav.page=Page::Meters;
      nav.saveFailed=false;
    } else if (right && keys.pressed==4) {
      if (nav.run.stage==Stage::Preview && !CalibrationRun::blocked(control,nav.draft))
        nav.run.begin(hal.millis());
      else if (nav.run.stage==Stage::Review) {
        auto settings=nav.draft;
        const auto& result=nav.run.result;
        if (settings.outlet) settings.outletPpl=result.info.outletPpl;
        settings.usableMl=unsigned(result.tank.usableMl);
        settings.timing=FlowTiming{};
        settings.timing.resolve(result.tank);
        save(settings,result);
      }
    }
    return;
  }
  if (nav.page==Page::Job) {
    if (!job.active()) nav=Navigation{};
    return;
  }
  if (nav.page==Page::Review) {
    if (left) nav=Navigation{};
    else if (middle) nav.page=Page::Dose;
    else if (right && keys.pressed==4 && Watering::check(control,nav.dose)==Watering::Result::None)
      startWatering(nav.dose);
    return;
  }
  if (nav.page==Page::Calibration && nav.row==SetupRow::Usable) {
    auto& ml=nav.draft.usableMl;
    // Keep calibrated millilitres intact until the user explicitly edits.
    const unsigned delta=step*1000;
    if (left || right) ml=((ml+500)/1000)*1000;
    if (middle) nav.page=Page::Meters;
    else if (left) ml=ml>delta ? ml-delta : 0;
    else if (right) ml=ml+delta>MeterSettings::maxUsableMl ? MeterSettings::maxUsableMl : ml+delta;
    return;
  }
  if (nav.page==Page::Calibration && (nav.row==SetupRow::RainLimit || nav.row==SetupRow::OffFlow)) {
    const bool rain=nav.row==SetupRow::RainLimit;
    auto& value=rain ? nav.draft.protection.rainMinutes : nav.draft.protection.offLitres;
    const unsigned maximum=rain ? ProtectionSettings::unlimitedMinutes : ProtectionSettings::maxLitres;
    if (middle) nav.page=Page::Meters;
    else if (left && value>1) --value;
    else if (right && value<maximum) ++value;
    return;
  }
  if (nav.page==Page::Calibration && nav.row==SetupRow::Factor) {
    auto& value=nav.draft.timeoutFactor;
    if (middle) nav.page=Page::Meters;
    else if (left && value>TimeoutFactor::minimum) value-=TimeoutFactor::step;
    else if (right && value<TimeoutFactor::maximum) value+=TimeoutFactor::step;
    return;
  }
  if (nav.page==Page::Dose || nav.page==Page::Calibration) {
    const bool dose=nav.page==Page::Dose;
    auto& value=nav.row==SetupRow::Brightness && !dose ? nav.draft.screen.brightness :
                dose ? nav.dose : nav.row==SetupRow::Limit ? nav.draft.runLimit :
                nav.row==SetupRow::InletPpl ? nav.draft.inletPpl :
                nav.row==SetupRow::OutletPpl ? nav.draft.outletPpl :
                nav.row==SetupRow::Fill ? nav.draft.timing.fill : nav.draft.timing.drain;
    const unsigned limit=dose ? control.flow.settings.runLimit :
                         nav.row==SetupRow::Brightness ? 100u :
                         nav.row==SetupRow::Limit ? maxRunLitres :
                         SetupRow::timing(nav.row) ? FlowTiming::maximum : MeterSettings::maxPpl;
    if (middle) {
      // Save the selection once on Review, never on accelerating key repeats.
      if (dose && nav.dose!=manualLitres) {
        const unsigned previous=manualLitres;
        manualLitres=nav.dose;
        if (!persist(control.flow.settings,control.calibration)) manualLitres=previous;
      }
      nav.page=dose ? Page::Review : Page::Meters;
    } else if (left) value=value>step ? value-step : 1;
    else if (right) value=value+step>limit ? limit : value+step;
    return;
  }
  if (nav.page==Page::ConfirmTimed) {
    // Save is the right key. Require a separate, unchorded centre press.
    if (left) {
      nav.page=nav.confirmFrom;
      nav.saveFailed=false;
    } else if (middle && keys.pressed==2) save(nav.draft,control.calibration);
    return;
  }
  if (nav.weeklyPage()) {
    if (nav.editWeek(edges,step)) save(nav.draft,control.calibration);
    return;
  }
  if (nav.page==Page::StatsCleared) {
    if (left) nav.page=Page::Meters;
    return;
  }
  if (nav.page==Page::ClearStats || nav.page==Page::ClearRain || nav.page==Page::FactoryReset) {
    if (left) {
      nav.saveFailed=false;
      nav.page=Page::Meters;
    } else if (middle && keys.pressed==2) {
      if (nav.page==Page::ClearStats) {
        clearStatistics();
        return;
      }
      if (nav.page==Page::FactoryReset) {
        factoryReset();
        return;
      }
      // Commit only the live settings. Other edits stay in the setup draft.
      nav.saveFailed=!persist(control.flow.settings,control.calibration,Reset::Rain);
      if (!nav.saveFailed) nav.page=Page::Meters;
    }
    return;
  }
  if (nav.page==Page::RainEdit) {
    auto& rain=nav.draft.rain;
    const bool area=nav.row==SetupRow::CollectArea || nav.row==SetupRow::WaterArea;
    auto& value=nav.row==SetupRow::CollectArea ? rain.collectArea10 :
                nav.row==SetupRow::WaterArea ? rain.waterArea10 :
                nav.row==SetupRow::Retention ? rain.retentionPermille :
                nav.row==SetupRow::Memory ? rain.memoryDays :
                nav.row==SetupRow::Minimum ? rain.minimum10 : rain.cap10;
    const unsigned limit=area ? RainPolicy::maxArea10 : nav.row==SetupRow::Retention ? 1000 :
                         nav.row==SetupRow::Memory ? 14 : nav.row==SetupRow::Minimum ? 40 : RainPolicy::maxDepth10;
    if (nav.row==SetupRow::Retention) step*=10;
    if (nav.row==SetupRow::Minimum) step*=2;
    if (middle) nav.page=Page::Meters;
    else {
      if (area) {
        value=((value+5)/10)*10;
        step*=10;
      }
      if (left) value=value>step ? value-step : (area ? 10u : nav.row==SetupRow::Memory ? 1u : 0u);
      else if (right) value=value+step>limit ? limit : value+step;
    }
    return;
  }
  if (nav.page==Page::Volume) {
    auto& value=nav.draft.outlet ? nav.draft.rainLitres : nav.draft.rainTimeout;
    const auto maximum=nav.draft.outlet ? MeterSettings::maxRain : MeterSettings::maxTimeout;
    if (middle) nav.page=Page::Meters;
    else if (right && value<maximum) ++value;
    else if (left && value) --value;
    return;
  }
  if (nav.page==Page::Meters) {
    if (left) {
      if (nav.group==SetupRow::Root) nav=Navigation{};
      else if (nav.draft!=(nav.group==SetupRow::ProtectionMenu ? nav.beforeProtection : control.flow.settings)) {
        nav.promptFrom=nav.page;
        nav.page=Page::Unsaved;
      } else nav.up();
    } else if (middle) nav.row=SetupRow::menu(nav.group).next(nav.row);
    else if (right && nav.row>=SetupRow::WateringMenu) nav.enterGroup(nav.row);
    else if (right) {
      auto& draft=nav.draft;
      switch (nav.row) {
        case SetupRow::Alerts:
          nav.page=Page::Alerts;
          nav.row=0;
          break;
        case SetupRow::Inlet: draft.inlet=!draft.inlet; break;
        case SetupRow::Outlet: draft.outlet=!draft.outlet; break;
        case SetupRow::Delay: draft.seconds=draft.seconds%MeterSettings::maxDelay+1; break;
        case SetupRow::Rain: nav.page=Page::Volume; break;
        case SetupRow::Timeout: draft.screen.minutes=(draft.screen.minutes+1)%11; break;
        case SetupRow::MaxFill: case SetupRow::MaxDrain: break; // Read only
        case SetupRow::RainLimit: case SetupRow::OffFlow:
        case SetupRow::Factor:
        case SetupRow::Brightness:
        case SetupRow::Limit: case SetupRow::InletPpl: case SetupRow::OutletPpl:
        case SetupRow::Usable: case SetupRow::Fill: case SetupRow::Drain: nav.page=Page::Calibration; break;
        case SetupRow::CollectArea: case SetupRow::WaterArea:
        case SetupRow::Retention: case SetupRow::Memory: case SetupRow::Minimum: case SetupRow::Cap:
          nav.page=Page::RainEdit;
          break;
        case SetupRow::Save:
          save(draft,control.calibration);
          break;
        case SetupRow::ClearStats:
          nav.saveFailed=false;
          nav.page=Page::ClearStats;
          break;
        case SetupRow::FactoryReset:
          nav.saveFailed=false;
          nav.page=Page::FactoryReset;
          break;
        case SetupRow::ClearRain:
          nav.saveFailed=false;
          nav.page=Page::ClearRain;
          break;
        case SetupRow::NextWatering:
          nav.page=Page::NextWatering;
          break;
        case SetupRow::Weekly:
          nav.saveFailed=false;
          nav.weekRow=0;
          nav.page=Page::Weekly;
          break;
        case SetupRow::Zone:
        case SetupRow::Weather:
          nav.page=nav.row==SetupRow::Zone ? Page::Zone : Page::Weather;
          nav.weather=WeatherEditor{};
          nav.weather.legacyUtc=network && !network->zoneId && !network->stockholm;
          nav.saveFailed=false;
          break;
        case SetupRow::Wifi:
          nav.page=Page::Wifi;
          nav.wifiScreen=dashboard.wifi && dashboard.wifi->setup() ? WifiScreen::Code : WifiScreen::Status;
          if (nav.wifiScreen==WifiScreen::Code && dashboard.wifi->phoneMode && !dashboard.wifi->setupUrl[0])
            dashboard.wifi->pending=WifiAction::Setup;
          break;
        case SetupRow::Firmware:
          nav.approvalDraft=localApproval;
          nav.saveFailed=false;
          nav.page=Page::Firmware;
          break;
        case SetupRow::Web:
          nav.wifiRow=0;
          nav.wifiScreen=WifiScreen::Menu;
          nav.page=Page::Web;
          break;
        case SetupRow::Test:
          enterTest();
          break;
        case SetupRow::Wizard:
          nav.run=CalibrationRun{};
          nav.saveFailed=false;
          nav.page=Page::Wizard;
          break;
      }
    }
    return;
  }
  if (nav.page!=Page::Home) return;
  if (left) {
    nav.dose=manualLitres;
    nav.page=Page::Dose;
  } else if (middle) {
    nav.page=Page::Meters;
    nav.row=SetupRow::Alerts;
    nav.draft=control.flow.settings;
  } else if (right) {
    nav.page=Page::Stats;
    dashboard.stats.forecastCount=weatherPolicy.enabled ? weatherPolicy.hours/ForecastChart::hours : 0;
    dashboard.stats.forecastIndex=0;
    dashboard.stats.screen=dashboard.stats.forecastCount ? StatsView::Forecast : StatsView::Lawn;
    dashboard.stats.mode=StatsView::Chart;
    dashboard.stats.latest();
  }
}

void Application::accountDrain(uint32_t day) {
  const auto end=control.flow.outlet.microlitres;
  const auto ul=end-drainStartUl;
  drainStartUl=end;
  const auto& cfg=control.flow.settings;
  PumpOutRain rain;
  if (!ul || !calculatePumpOutRain(ul,cfg.rain.collectArea10,cfg.rain.waterArea10,!cfg.outlet,rain)) return;
  if (control.balance.credit.add(day,rain.effectiveNm())) balanceDirty=forecastDirty=true;
  StatsDelta delta;
  const auto ml=uint32_t((ul+500)/1000);
  delta.set(Stat::Collected,ml,true);
  delta.set(Stat::PumpOut,ml,rain.timed);
  queueEvent({day,cfg.rain.waterArea10,0,delta,cfg.rain.collectArea10});
}

void Application::accountDelivery(uint32_t day,uint32_t area10,uint32_t receipt,uint32_t ml,
                                  uint32_t tapMl,bool scheduled,bool timed,bool tapTimed,uint8_t flags) {
  StatsDelta delta;
  delta.set(scheduled ? Stat::Scheduled : Stat::Manual,ml,timed);
  delta.set(Stat::TapFill,tapMl,tapTimed);
  delta.flags=flags;
  if (ml || tapMl || flags) queueEvent({day,area10,receipt,delta,0});
}

void Application::queueEvent(Event event) {
  if (!hal.statsStorage()) return;
  if (!event.day) {
    undated=true;
    hal.log("Stats skipped, clock unavailable\n");
    return;
  }
  if (pendingCount==sizeof(pending)/sizeof(*pending)) {
    hal.log("Stats queue full, event lost\n");
    control.statsWarning=true;
    return;
  }
  pending[pendingCount++]=event;
}

// Demand and savings belong to the claim. Each local delivery date has
// its own receipt, so a restart can replay any prefix of the transaction.
void Application::accountSchedule() {
  const auto& last=schedule.last;
  if (!claim.sequence || claim.finishedDay==StatsClaim::clearedDay || !last.day ||
      last.outcome==Occurrence::Missed || last.outcome==Occurrence::Failed ||
      last.outcome==Occurrence::NoDemand || last.outcome==Occurrence::None) return;
  StatsDelta decision;
  decision.set(Stat::Demand,last.nominal*1000u);
  decision.set(Stat::Saved,savedMl);
  decision.flags=uint8_t(delivery.flags);
  decision.debtUm=delivery.debtUm;
  if (last.outcome==Occurrence::Rain) decision.flags|=Covered;
  if (last.outcome==Occurrence::Deferred) decision.flags|=Deferred;
  if (last.outcome==Occurrence::Claimed) decision.flags|=Interrupted|MissingCoverage;
  queueEvent({last.day,last.area10,claim.sequence,decision,0});
  if (last.outcome==Occurrence::Claimed || last.outcome==Occurrence::Rain || last.outcome==Occurrence::Deferred) return;
  const auto first=delivery.firstMl<=last.deliveredMl ? delivery.firstMl : 0;
  if (delivery.firstDay || first || delivery.firstTapMl)
    accountDelivery(delivery.firstDay,last.area10,claim.sequence+1,first,delivery.firstTapMl,
                    true,claim.timed,delivery.tapTimed,0);
  accountDelivery(claim.finishedDay,last.area10,claim.sequence+(delivery.firstDay ? 2 : 1),
                  last.deliveredMl-first,delivery.tapMl,true,claim.timed,delivery.tapTimed,
                  last.outcome==Occurrence::Interrupted ? Interrupted : Completed);
}

void Application::logReferences(uint32_t now) {
  const auto today=eventDay();
  if (!today || (today==referenceDay && !referencesDirty) || pendingCount ||
      (control.statsWarning && now-failedAt<30000)) return;
  const auto& cfg=control.flow.settings;
  auto* storage=hal.statsStorage();
  const bool monitoring=cfg.weather.enabled || cfg.weekly.enabled;
  if (storage && (monitoring || (referenceDay==today && referenceActive))) {
    const auto result=StatsHistory(*storage).references(today,cfg,network ? network->clockId() : 0,schedule.et0);
    if (result!=StatsResult::Ok) {
      referenceRetry=control.statsWarning=true;
      failedAt=now;
      return;
    }
    dashboard.stats.dirty=true;
  }
  if (referenceRetry) control.statsWarning=false;
  referenceRetry=false;
  referenceActive=monitoring;
  referenceDay=today;
  referencesDirty=false;
}

void Application::flushStats(uint32_t now) {
  if (!pendingCount || (control.statsWarning && now-failedAt<30000)) return;
  StatsHistory history(*hal.statsStorage());
  while (pendingCount) {
    const auto& e=pending[0];
    RainPolicy policy;
    policy.waterArea10=e.area10;
    if (e.collectArea10) policy.collectArea10=e.collectArea10;
    const auto result=history.record(e.day,e.delta,policy,e.receipt);
    if (result==StatsResult::StorageError) {
      failedAt=now;
      control.statsWarning=true;
      hal.log("Stats storage unavailable, retrying later\n");
      return;
    }
    control.statsWarning=result!=StatsResult::Ok;
    if (control.statsWarning) hal.log("Stats rejected, history unchanged\n");
    --pendingCount;
    for (unsigned i=0;i<pendingCount;++i) pending[i]=pending[i+1];
  }
}

void Application::finishSchedule() {
  auto& last=schedule.last;
  claim.finishedDay=eventDay();
  delivery.tapMl=uint32_t((tapUl+500)/1000);
  last.deliveredMl=job.deliveredMl;
  last.outcome=job.result!=Watering::Result::Complete ? Occurrence::Interrupted :
               job.timed ? Occurrence::Estimated : Occurrence::Done;
  schedule.dirty=true;
  accountSchedule();
  if (missedWhileRunning.day) {
    // The skipped date still guards against a second start after a clock reset.
    last=missedWhileRunning;
    forecastDirty=true;
    missedWhileRunning=Occurrence{};
  }
}

#ifdef PUMPOMAT_SIL
// Called only with the simulation paused. Refresh the preview without
// evaluating a due start or advancing the physical model.
bool Application::resetSimulationHistory(int64_t utc) {
  if (update.pending()) return false;
  const auto previous=schedule.last;
  const auto oldUtc=network->utc;
  schedule.last=Occurrence{};
  network->utc=utc;
  if (!persist(control.flow.settings,control.calibration)) {
    schedule.last=previous;
    network->utc=oldUtc;
    return false;
  }
  job=Watering{};
  if (nav.page==Page::Job) nav=Navigation{};
  lastUtc=-1;
  updateCalendar();
  publish();
  refresh();
  return true;
}
#endif

void Application::applyZone() {
  if (!network) return;
  const auto& w=control.flow.settings.weather;
  network->zoneId=w.zoneMode==WeatherSettings::Legacy ? 0 :
                  LocalZone::find(w.zone[0] ? w.zone : "Europe/Stockholm");
  forecastDirty=true;
}

bool Application::resolveZone(unsigned id) {
  auto& w=control.flow.settings.weather;
  if (update.pending() || !w.enabled || w.zoneMode!=WeatherSettings::Pending || !LocalZone::name(id) || !network ||
      nav.page!=Page::Home || job.active() || control.active() || control.draining()) return false;
  // Persist the result without invalidating the forecast that supplied it.
  const auto previous=w;
  strcpy(w.zone,LocalZone::name(id));
  w.zoneMode=WeatherSettings::Automatic;
  if (!persist(control.flow.settings,control.calibration)) { w=previous; return false; }
#ifdef PUMPOMAT_SIL
  ++scheduleRevision;
#endif
  applyZone();
  dashboard.invalidate();
  return true;
}

void Application::updateCalendar() {
  const auto now=hal.millis();
  const auto utc=network->utc;
  if (lastUtc!=utc || lastZone!=network->clockId()) {
    // Only Home slides with every second. A fixed future start changes on
    // clock corrections, minute changes, forecast expiry or new inputs.
    if (weatherPolicy.enabled) {
      if (utc<=0 || utc-1!=lastUtc || lastZone!=network->clockId()) forecastDirty=true;
      currentRain(utc);
    }
    lastUtc=utc;
    lastZone=network->clockId();
    clockChanged=now;
    zoneMinutes=network->offsetMinutes();
    const auto local=utc/60+zoneMinutes;
    schedule.today=utc>0 ? unsigned(local/1440) : 0;
    schedule.minute=utc>0 ? int(local%1440) : -1;
  } else if (now-clockChanged>=120000) schedule.minute=-1;
}

void Application::skipped() {
  skippedAt=hal.millis();
  // Two accelerated schedule events may occur inside the same indication minute.
  control.alerts.observe(Alert::Skipped,false,skippedAt);
  control.alerts.observe(Alert::Skipped,true,skippedAt);
}

void Application::updateAlertClock() {
  const auto now=hal.millis();
  const auto& weekly=control.flow.settings.weekly;
  const bool moving=network && network->utc!=lastUtc;
  const unsigned next=moving && schedule.minute>=0 && network->clockId()==lastZone
                      ? schedule.next(weekly) : 0;
  const auto oldDay=schedule.today;
  const auto oldMinute=schedule.minute;
  if (network) updateCalendar();
  if (oldDay!=schedule.today || oldMinute!=schedule.minute) forecastDirty=true;
  const bool valid=network && schedule.minute>=0;
  const int64_t local=valid ? network->utc+zoneMinutes*60 : 0;
  control.alerts.setTime(local>0 && local<=UINT32_MAX ? uint32_t(local) : 0);
  if (control.alerts.active(Alert::Skipped) && now-skippedAt>=60000)
    control.alerts.observe(Alert::Skipped,false,now);
  // Detect crossing a scheduled minute while running, including a clock jump.
  // Do not reconstruct missed jobs from the first time sample after boot.
  if (valid && next && (schedule.today>next ||
      (schedule.today==next && schedule.minute>int(weekly.minute)))) skipped();
  const bool clockLost=!valid && (control.alerts.active(Alert::Clock) ||
                       now-clockChanged>=120000);
  control.alerts.observe(Alert::Clock,weekly.enabled && clockLost,now);
}

const ForecastResult& Application::currentRain(int64_t utc) {
  // The current window slides every second. A replacement in the same
  // second also invalidates it. Never reuse it for a scheduled start.
  if (!homeUtc || homeUtc!=utc) {
    const auto value=weather.evaluate(weatherPolicy,utc,utc);
    if (value.status!=schedule.homeRain.status) forecastDirty=true;
    schedule.homeRain=value;
    homeUtc=utc;
  }
  return schedule.homeRain;
}

ForecastResult Application::rainForStart(unsigned day,unsigned minute) const {
  if (!weatherPolicy.enabled) return {ForecastResult::Status::Disabled,0};
  if (!network || !day || schedule.minute<0) return {ForecastResult::Status::InvalidClock,0};
  return weather.evaluate(weatherPolicy,network->utc,network->startUtc(day,minute));
}

void Application::tickSchedule(bool idle) {
  if (!network) return;
  const auto& cfg=control.flow.settings;
  const auto& w=cfg.weekly;
  if (!schedule.due(w) || schedule.today<=missedWhileRunning.day) return;
  // An accelerated or corrected clock can reach another due minute before
  // this job finishes. Keep its original claim until delivery is accounted.
  const bool running=job.active() && job.scheduled;
  auto& last=running ? missedWhileRunning : schedule.last;
  last=Occurrence{};
  last.day=schedule.today;
  forecastDirty=true;
  last.minute=w.minute;
  last.area10=cfg.rain.waterArea10;
  const auto rain=rainForStart(last.day,w.minute);
  const auto dose=planDose(cfg,last.day,control.balance,cfg.rain.minimum10,
                           rain.ready() ? rain.rainUm : 0,schedule.today,schedule.et0);
  last.nominal=dose.nominalLitres;
  last.outcome=Occurrence::Missed;
  if (!running) { schedule.dirty=true; savedMl=0; }
  if (!running && dose.outcome==ScheduledDose::Outcome::NoDemand) {
    last.outcome=Occurrence::NoDemand;
    return; // Persist the local-date guard without a delivery or rain saving.
  }
  if (!idle || dose.outcome==ScheduledDose::Outcome::Invalid ||
      Watering::check(control,dose.requestLitres)!=Watering::Result::None) {
    skipped();
    hal.log("Weekly watering skipped: busy or blocked\n");
    return;
  }
  const auto litres=dose.requestLitres;
  const bool deferred=dose.outcome==ScheduledDose::Outcome::Deferred;
  if (!litres && !deferred && dose.outcome!=ScheduledDose::Outcome::Covered) {
    skipped();
    return;
  }
  savedMl=uint32_t((dose.savedUl+500)/1000);
  last.deducted=unsigned((dose.savedUl+500000)/1000000);
  last.outcome=litres ? Occurrence::Claimed : deferred ? Occurrence::Deferred : Occurrence::Rain;
  // Claim the local date and spend rain in a single save before either output.
  const auto previousClaim=claim;
  const auto previousDelivery=delivery;
  delivery={};
  delivery.tapTimed=!cfg.inlet;
  if (dose.after.debtUl!=control.balance.debtUl) {
    delivery.flags=DebtChanged;
    delivery.debtUm=uint32_t((cfg.rain.depthNm(dose.after.debtUl)+500)/1000);
  }
  claim.sequence+=3;
  claim.finishedDay=0;
  claim.timed=!cfg.outlet;
  const auto before=control.balance;
  control.balance=dose.after;
  if (!persist(cfg,control.calibration)) {
    control.balance=before;
    savedMl=0;
    claim=previousClaim;
    delivery=previousDelivery;
    last.outcome=Occurrence::Failed;
    last.deducted=0;
    schedule.dirty=false;
    skipped();
    hal.log("Weekly watering blocked: claim save failed\n");
    return;
  }
  if (!litres) { accountSchedule(); hal.log(deferred ? "Weekly watering deferred\n" : "Weekly watering skipped: rain\n"); return; }
  tapUl=0;
  deliveryDay=eventDay();
  job.start(control,litres,hal.millis(),true);
  if (!job.active()) {
    skipped();
    control.balance=before;
    forecastDirty=true;
    savedMl=0;
    last.deducted=0;
    finishSchedule();
    return;
  }
  nav=Navigation{};
  hal.log("Weekly watering started\n");
}

void Application::publish() {
  auto& n=*network;
  n.ready=true;
  n.activeAlerts=control.alerts.activeMask();
  n.latestAlert=control.alerts.size() ? unsigned(control.alerts.at(0).code) : 0;
  n.draining=control.draining();
  n.fillVolumeTrip=control.fillVolumeTrip;
  n.drainVolumeTrip=control.drainVolumeTrip;
  n.fillTimeout=control.fillTimeout;
  n.drainTimeout=control.drainTimeout;
  n.rainLimitTrip=control.rainLimitTrip;
  n.inletOffFlow=control.flow.inlet.off.warning;
  n.outletOffFlow=control.flow.outlet.off.warning;
  n.rainTimeout=control.rainTimeoutTrip;
  n.stillFull=control.extended();
  n.testing=nav.testing();
  n.calibrating=nav.page==Page::Wizard && nav.run.active();
  n.manualBusy=job.active();
  const bool allowed=!job.active() && nav.page==Page::Home && !keys.pressed &&
                  Watering::check(control)==Watering::Result::None;
  // A review cannot outlive an intervening job, panel edit or lost interlock.
  if (n.manualAllowed!=allowed) ++n.manualEpoch;
  n.manualAllowed=allowed;
  n.manualDefault=manualLitres;
  n.testAllowed=!job.active() && nav.page==Page::Home;
  n.requested=job.target;
  n.delivered=job.deliveredMl;
  n.jobTimed=job.timed;
  n.weeklyEnabled=control.flow.settings.weekly.enabled;
  n.weeklyJob=job.scheduled;
  n.runLimit=control.flow.settings.runLimit;
  n.drainMsPerL=control.flow.settings.timing.drain;
  n.tankPercent=control.level.percent();
  n.usableMl=control.flow.settings.usableMl;
  n.inletRate10=control.rateTenths(false);
  n.outletRate10=control.rateTenths(true);
  n.credit10=control.rainTenths();
  n.localMinute=schedule.minute;
  n.forecastHours=weatherPolicy.enabled ? weatherPolicy.hours : 0;
  n.rainCreditMl=unsigned(control.creditUl()/1000);
  if (forecastDirty) {
    const auto& weekly=control.flow.settings.weekly;
    currentRain(n.utc);
    if (nav.page==Page::Stats && dashboard.stats.screen==StatsView::Forecast) {
      if (!schedule.homeRain.ready()) dashboard.stats.mode=StatsView::Chart;
      dashboard.invalidate();
    }
    const auto next=rainForStart(schedule.next(weekly),weekly.minute);
    if (next.status!=schedule.nextRain.status || next.rainUm!=schedule.nextRain.rainUm)
      dashboard.invalidate();
    schedule.nextRain=next;
    n.forecast=schedule.preview(control.flow.settings,control.balance);
    const auto area=control.flow.settings.rain.waterArea10;
    n.nextDepth100=Schedule::hundredthsMm(n.forecast.requestLitres*1000,area);
    forecastDirty=false;
  }
  // Home slides every second even when the fixed next-dose preview is unchanged.
  const auto& last=schedule.last;
  n.lastDay=last.day;
  n.lastMinute=last.minute;
  n.lastMl=last.deliveredMl;
  n.lastDepth100=Schedule::hundredthsMm(last.deliveredMl,last.area10 ? last.area10 : control.flow.settings.rain.waterArea10);
  n.lastOutcome=job.active() && job.scheduled && last.outcome==Occurrence::Claimed ? "In progress" : schedule.lastStatus();
  n.homeRain=schedule.homeRain;
  if (!weatherPolicy.enabled) n.homeRain={ForecastResult::Status::Disabled,0};
  else if (schedule.minute<0) n.homeRain={ForecastResult::Status::InvalidClock,0};
  n.inletMl=control.flow.inlet.microlitres/1000;
  n.outletMl=control.flow.outlet.microlitres/1000;
  n.manualStatus=job.status();
  n.inletEnabled=control.flow.settings.inlet;
  n.outletEnabled=control.flow.settings.outlet;
  n.inletWarning=control.flow.inlet.missing;
  n.outletTrip=control.flow.blocked;
  n.pump=control.pump.command;
  n.valve=control.valve.command;
  n.pumpRearmed=control.pump.rearmed;
  n.valveRearmed=control.valve.rearmed;
  n.field=control.field;
  n.low=control.low;
  n.high=control.high;
  n.inlet=control.flow.inlet.pulses;
  n.outlet=control.flow.outlet.pulses;

}

void Application::refresh() {
  auto now=hal.millis();
  if (light.update(now,control.severity())) hal.write(Output::Led,light.on);
  const auto& screen=control.flow.settings.screen;
  const bool preview=nav.page==Page::Meters || nav.page==Page::Calibration;
  const unsigned target=asleep ? 0 : preview ? nav.draft.screen.brightness : screen.brightness;
  if (target!=brightness) {
    hal.setBacklight(target);
    brightness=target;
  }
  if (!asleep) {
    dashboard.render(nav,control,job,waking ? 0 : keys.pressed,light.on,now,schedule,
                     weather,network);
  }
}

OtaMaintenance::Reason Application::updateBlock(bool shifted,uint32_t now) const {
  using Reason=OtaMaintenance::Reason;
  const auto* wifi=dashboard.wifi;
  if ((nav.page!=Page::Home && nav.page!=Page::Update) || job.active() ||
      control.active() || control.draining() || nav.run.active() ||
      (wifi && (wifi->setup() || wifi->pending!=WifiAction::None))) return Reason::Busy;
  if (!control.field || (!control.low && !control.high) || control.tripped()) return Reason::Fault;
  if (!control.high) return Reason::Full;
  const auto& w=control.flow.settings.weekly;
  if (w.enabled) {
    if (shifted || !network || schedule.minute<0 || schedule.due(w)) return Reason::Schedule;
    const auto start=network->startUtc(schedule.next(w),w.minute);
    // Reserve a whole installation at approval, then only its remaining time.
    const auto elapsed=nav.updating ? now-update.since : 0u;
    const auto remaining=elapsed<OtaMaintenance::installMs ? OtaMaintenance::installMs-elapsed : 0u;
    if (!start || start-network->utc<=(remaining+999)/1000) return Reason::Schedule;
  }
  if (control.storageError() || control.alerts.pending() || pendingCount ||
      schedule.dirty || balanceDirty || balanceRetry || referenceRetry ||
      (eventDay() && (referencesDirty || referenceDay!=eventDay()))) return Reason::Storage;
  return Reason::None;
}

bool Application::serviceUpdate(uint32_t now,bool shifted,unsigned& edges,Command& remote) {
  using Phase=OtaMaintenance::Phase;
  using Reason=OtaMaintenance::Reason;
  const bool opening=update.state==Phase::Requested;
  auto reason=update.result;
  if (remote==Command::Stop || (!opening && (edges&2))) reason=Reason::Stop;
  else if (reason==Reason::None) reason=updateBlock(shifted,now);
  if (opening) {
    // A queued request never consumes the current job, command or gesture.
    if (reason==Reason::None && (remote!=Command::None || keys.pressed || keys.raw() || edges))
      reason=Reason::Busy;
    if (reason==Reason::None) {
      nav.page=Page::Update;
      nav.updateVersion=update.candidate.version;
      // Only an authenticated installation request reaches this point.
      // The local setting never bypasses the controller's idle checks.
      nav.updating=!localApproval;
      update.state=nav.updating ? Phase::Approved : Phase::Review;
      update.since=now;
      update.armed=false;
      dashboard.invalidate();
    }
  } else {
    // Even a stale command queued against an older snapshot cannot start a drive.
    if (remote!=Command::Stop) remote=Command::None;
    const auto limit=nav.updating ? OtaMaintenance::installMs : OtaMaintenance::reviewMs;
    const auto elapsed=now-update.since;
    if (reason==Reason::None) {
      if (elapsed>=limit) reason=Reason::Timeout;
      else if (edges&1) reason=Reason::Cancelled;
      else if (!nav.updating) {
        if (elapsed>=500 && !keys.pressed && !keys.raw()) update.armed=true;
        if (update.armed && edges==4 && keys.pressed==4 && keys.raw()==4) {
          update.state=Phase::Approved;
          update.since=now;
          nav.updating=true;
          dashboard.invalidate();
        }
      }
    }
    edges=0;
  }
  if (reason!=Reason::None) {
    update.result=reason;
    update.state=Phase::Idle;
    if (!opening) {
      nav=Navigation{};
      waking=keys.pressed || keys.raw();
      dashboard.invalidate();
    }
    return false;
  }
  asleep=false;
  lastKey=now;
  const auto limit=nav.updating ? OtaMaintenance::installMs : OtaMaintenance::reviewMs;
  nav.row=(limit-(now-update.since)+999)/1000;
  // Keep the below-full qualification alive. A full sample always releases
  // maintenance above, before ordinary rain dispatch sees that sample.
  if (control.high) control.checkRain(true,0);
  return true;
}

namespace {
// Repeat only on selection lists. A held Done, Save or confirmation key
// can never advance the list that opens underneath it.
bool setupNextList(const Navigation& nav) {
  return nav.page==Page::Meters || nav.page==Page::Weekly || nav.page==Page::Days ||
         nav.page==Page::Zone || (nav.page==Page::Weather && !nav.weather.editing);
}
}

void Application::loop() {
  // A changed zone can land exactly on the start minute. Claim it as
  // missed through the usual durable path, including across a reboot.
  const bool shifted=network && lastUtc>0 && lastZone!=network->clockId() &&
                     zoneMinutes!=network->offsetMinutes();
  const bool wasBusy=job.active() || control.active() || nav.testing();
  const bool wasDraining=control.draining();
  const bool backgroundTest=nav.page==Page::TestHome;
  const auto revision=control.alerts.revision();
  const auto previousDay=eventDay();
  const bool viewingStats=nav.page==Page::Stats;
  auto* wifi=dashboard.wifi;
  if (nav.page==Page::Wifi && wifi && wifi->pending==WifiAction::None && !wifi->setup() &&
      (nav.wifiScreen==WifiScreen::Code || nav.wifiScreen==WifiScreen::Help))
    nav.wifiScreen=WifiScreen::Status;
  updateAlertClock();
  const bool calibrating=nav.page==Page::Wizard && nav.run.active();
  const auto& cfg=control.flow.settings;
  if (wasDraining && previousDay!=eventDay()) accountDrain(previousDay);
  if (job.active() && eventDay()!=deliveryDay) {
    // Close the previous date before sampling the new one. Never write
    // flash while a pump or valve is operating.
    const auto tap=uint32_t((tapUl+500)/1000);
    if (job.scheduled) {
      delivery.firstDay=deliveryDay;
      delivery.firstMl=job.deliveredMl;
      delivery.firstTapMl=tap;
    } else {
      accountDelivery(deliveryDay,cfg.rain.waterArea10,0,job.deliveredMl-manualBoundaryMl,tap,false,job.timed,!cfg.inlet,0);
      manualBoundaryMl=job.deliveredMl;
    }
    deliveryDay=eventDay();
    tapUl=0;
  }
  if (undated && eventDay()) {
    StatsDelta gap;
    gap.flags=MissingCoverage;
    undated=false;
    queueEvent({eventDay(),cfg.rain.waterArea10,0,gap,0});
  }
  auto& credit=control.balance.credit;
  if (eventDay()>credit.date()) {
    if (credit.depthNm()) balanceDirty=true;
    credit.advance(eventDay());
  }
  const bool filling=job.active() && control.valve.command;
  const auto inlet=control.flow.inlet.microlitres;
  control.update(calibrating);
  if (filling) tapUl+=control.flow.inlet.microlitres-inlet;
  const auto now=hal.millis();
  unsigned edges=keys.poll(hal,now);
  if (nav.page==Page::Web && nav.wifiScreen==WifiScreen::Help && now-lastKey>=20000) {
    nav.wifiScreen=WifiScreen::Menu;
    dashboard.invalidate();
  }
#ifdef PUMPOMAT_SIL
  // Require a fresh local press after rendering a web-requested prompt.
  if (nav.page==Page::Home) webPrompt=false;
  if (webPrompt) {
    if (now-lastKey>=30000u || schedule.due(cfg.weekly)) {
      nav=Navigation{};
      dashboard.invalidate();
      webPrompt=false;
      edges=0;
    } else if (now-lastKey<500u) {
      if (keys.pressed) waking=true;
      edges=0;
    } else if (edges && !waking) webPrompt=false;
  }
#endif
  // Never acknowledge a different trip from the one displayed. Keep Stop
  // and the output keys responsive when an unrelated warning changes.
  if (control.alerts.revision()!=revision &&
      (nav.page==Page::Alerts || (nav.page==Page::Test && control.tripped())))
    edges&=~2u;
  const unsigned minutes=control.flow.settings.screen.minutes;
  if (keys.pressed) {
    lastKey=now;
    if (asleep) {
      asleep=false;
      waking=true;
    }
  } else {
    waking=false;
    if (nav.page==Page::Wifi && wifi && wifi->setup()) lastKey=now;
    if (minutes && now-lastKey>=minutes*60000u) asleep=true;
  }
  // Consume the entire wake gesture, including chords and held-key repeats.
  if (waking) edges=0;
  Command remote=network ? network->pending : Command::None;
  if (network) network->pending=Command::None;
  if (update.pending() && serviceUpdate(now,shifted,edges,remote)) {
    if (network) publish();
    refresh();
    hal.delayMs(1);
    return;
  }
  // Remote tests require renewed operator activity. A disconnected client
  // must not leave outputs on for the longer local test interval.
  const uint32_t timeout=remoteTest ? 45000u : 300000u;
  const bool expired=nav.testing() && now-lastAction>=timeout;
  if (expired) control.alerts.record(Alert::TestExpired,now);
  if (nav.page==Page::Wizard && nav.run.active()) {
    nav.run.update(control,now,(edges&2) || remote==Command::Stop,!keys.pressed);
  }
  else if (job.active()) {
    const bool cancel=(edges&2) || remote==Command::Stop;
    if (!cancel) {
      if (nav.page==Page::Job && (edges&1)) nav.page=Page::Home;
      else if (nav.page==Page::Home && (edges&1)) nav.page=Page::Job;
    }
    job.update(control,now,cancel,!keys.pressed);
    if (!job.active()) {
      if (job.scheduled) finishSchedule();
      else accountDelivery(eventDay(),cfg.rain.waterArea10,0,job.deliveredMl-manualBoundaryMl,
                           uint32_t((tapUl+500)/1000),false,job.timed,!cfg.inlet,
                           job.result==Watering::Result::Complete ? Completed : Interrupted);
      char message[96];
      snprintf(message,sizeof(message),"%s %u L: %s, %u mL %s\n",
               job.scheduled ? "Weekly" : "Manual",job.target,Watering::description(job.result),job.deliveredMl,job.timed ? "estimated" : "delivered");
      hal.log(message);
    }
  }
  else if (remote==Command::Stop || expired || (backgroundTest && !control.active())) dispatch(Command::Stop);
  else if (wasDraining) {
    if (edges&2) dispatch(Command::Stop);
  }
  else if (edges) {
    repeatNext=edges==2 && setupNextList(nav);
    navigate(edges);
    heldSince=now;
    repeatAt=now+500;
    // Viewing the dashboard or returning to Test does not renew a remote lease.
    if (!backgroundTest && nav.page!=Page::TestHome) remoteTest=false;
  } else if (remote==Command::Water || remote==Command::TimedWater) {
    if (nav.page==Page::Home && !keys.pressed &&
        (remote==Command::Water)==control.flow.settings.outlet)
      startWatering(network->pendingLitres);
  } else if (remote!=Command::None) {
    dispatch(remote);
    remoteTest=true;
  }
  if (nav.page==Page::Job && !job.active() && now-job.finishedAt>=15000) nav=Navigation{};
  if (keys.pressed!=2 || keys.raw()!=2 || !setupNextList(nav)) repeatNext=false;
  if (!waking && repeatNext && int32_t(now-repeatAt)>=0) {
    navigate(2);
    repeatAt=now+(now-heldSince>=1500 ? 115 : 220);
  }
  if (!waking && (nav.page==Page::WeekValue || nav.page==Page::RainEdit || nav.page==Page::Volume || nav.page==Page::Dose || nav.page==Page::Calibration) &&
      (keys.pressed==1 || keys.pressed==4) &&
      int32_t(now-repeatAt)>=0) {
    const unsigned step=nav.page==Page::Volume ? 1 :
                        nav.page==Page::Calibration && nav.row==SetupRow::Brightness ? 1 :
                        (nav.page==Page::WeekValue || nav.page==Page::Dose) && now-heldSince>=3000 ? 100 :
                        nav.page==Page::RainEdit && nav.row!=SetupRow::Retention && now-heldSince>=3000 ? 100 :
                        nav.page==Page::Calibration && (nav.row==SetupRow::Usable || SetupRow::timing(nav.row)) && now-heldSince>=4000 ? 1000 :
                        nav.page==Page::Calibration && now-heldSince>=2500 ? 100 :
                        now-heldSince>=1200 ? 10 : 1;
    navigate(keys.pressed,step);
    repeatAt=now+75;
  }
  // The read-only forecast must not block the job it describes.
  const bool dashboardIdle=nav.page==Page::Home || nav.page==Page::Stats ||
                           (nav.page==Page::NextWatering && !(nav.draft!=cfg));
  const bool idleContext=!job.active() && (dashboardIdle || nav.page==Page::Alerts) &&
                         !wasDraining && remote==Command::None;
  const bool idle=idleContext && !keys.pressed;
  if (wasDraining && !control.draining()) accountDrain(eventDay());
  // Keep flash writes outside active actuator commands and calibration.
  tickSchedule(idle && !shifted && !wasBusy && !edges && dashboardIdle);
  if ((schedule.dirty || (balanceDirty && (!balanceRetry || now-balanceFailedAt>=30000))) && !control.active() && !nav.run.active() &&
      !persist(control.flow.settings,control.calibration)) {
    schedule.dirty=false;
    balanceRetry=true;
    balanceFailedAt=now;
  }
  if (!control.active() && !job.active() && !nav.run.active()) {
    const auto queued=pendingCount;
    flushStats(hal.millis());
    logReferences(hal.millis());
    if (nav.page==Page::Stats && dashboard.stats.screen!=StatsView::Forecast) {
      auto& stats=dashboard.stats;
      if (!viewingStats || previousDay!=eventDay() || queued!=pendingCount) stats.dirty=true;
      if (stats.dirty && stats.mode!=StatsView::Options) {
        readStatistics(stats);
        dashboard.invalidate();
      }
    }
    control.alerts.checkpoint(hal,hal.millis());
    control.alerts.observe(Alert::Save,control.storageError(),hal.millis());
  }
  bool rainIdle=idleContext && !job.active();
#ifdef PUMPOMAT_SIL
  // A prompt awaiting the first local gesture must not suppress a full tank.
  if (webPrompt && !job.active() && !wasDraining && remote==Command::None) rainIdle=true;
#endif
  control.checkRain(rainIdle,keys.pressed);
  if (control.draining()) {
    if (!wasDraining) drainStartUl=control.flow.outlet.microlitres;
    nav=Navigation{};
  }
  if (network) publish();
  refresh();
  hal.delayMs(1);
}
}
