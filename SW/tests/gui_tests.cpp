#include "SetupKeys.h"
#include <QDialog>
#include "Window.h"
#include "PumpoMat.h"
#include "ForecastMetrics.h"
#include "StatsFiles.h"
#include <QApplication>
#include <QMessageBox>
#include <QSettings>
#include <QTemporaryDir>
#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFontDatabase>
#include <QTest>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QTabWidget>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QComboBox>
#include <cstdio>
#include <cstdlib>

using namespace sil;
#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

// Sample a complete cycle, including transitions between normal Home refreshes.
static void checkLamp(Runtime& r,Panel& lcd,Qt::GlobalColor color,int flashes) {
  bool previous=r.output(Output::Led);
  const auto ring=lcd.pixels.pixelColor(138,9);
  int rises=0;
  for (int i=0;i<80;++i) {
    r.advance(25000);
    const bool on=r.output(Output::Led);
    const auto pixel=lcd.pixels.pixelColor(146,9);
    CHECK((pixel==QColor(color))==on);
    CHECK(pixel!=QColor(Qt::black));
    CHECK(lcd.pixels.pixelColor(138,9)==ring);
    if (on && !previous) ++rises;
    previous=on;
  }
  CHECK(rises==flashes);
}

static void approvalProfile() {
  using namespace pumpomat;
  QTemporaryDir dir;
  CHECK(dir.isValid());
  for (int boot=0;boot<3;++boot) {
    Window win(dir.path());
    win.findChild<QPushButton*>("play")->click();
    auto& r=win.runtime();
    auto step=win.findChild<QPushButton*>("loop");
    for (int i=0;i<55;++i) step->click();
    auto app=r.scheduleController();
    CHECK(app && app->localApprovalRequired()==(boot!=1));
    if (boot==2) break;
    auto tap=[&](const char* name) {
      auto button=win.findChild<QPushButton*>(name);
      QTest::mousePress(button,Qt::LeftButton);
      for (int i=0;i<21;++i) step->click();
      QTest::mouseRelease(button,Qt::LeftButton);
      for (int i=0;i<21;++i) step->click();
    };
    paneltest::highlight(SetupRow::Firmware,[&]{tap("key1");},[&]{tap("key2");});
    tap("key2");
    tap("key1");
    tap("key2");
    CHECK(app->localApprovalRequired()==(boot==1));
  }
}

static void otaPanel() {
  Panel lcd;
  Runtime r(&lcd);
  r.advance(4300000);
  auto tap=[&](Input input) {
    r.setInput(input,false);
    r.advance(25000);
    r.setInput(input,true);
    r.advance(25000);
  };
  paneltest::highlight(pumpomat::SetupRow::Firmware,[&]{tap(Input::RearmKey);},[&]{tap(Input::PumpKey);});
  CHECK(lcd.labels[2]=="Open" && lcd.pixels.save("ota-setup.png"));
  tap(Input::PumpKey);
  CHECK(lcd.labels[1]=="Change" && lcd.pixels.save("ota-local-on.png"));
  tap(Input::RearmKey);
  CHECK(lcd.labels[2]=="Save" && lcd.pixels.save("ota-local-off.png"));
  tap(Input::ValveKey);
  CHECK(lcd.labels[1]=="Discard" && lcd.pixels.save("setup-unsaved.png"));
  tap(Input::RearmKey);
  tap(Input::ValveKey);
  CHECK(lcd.pixels.save("setup-categories.png"));
  tap(Input::ValveKey);
  ota::Manifest candidate{1,100,100,0,"2026.12.25-preview",{}, {}, {}};
  CHECK(r.scheduleController()->firmwareUpdate().request(1,candidate));
  r.advance(650000);
  // The Dev.Mode flow counters must never overwrite the restart warning or timer.
  auto checkTimer=[&]{
    int ink=0;
    for (int x=0;x<160;++x) {
      CHECK(lcd.pixels.pixelColor(x,81)==QColor(Qt::black));
      if (x>=74 && lcd.pixels.pixelColor(x,93)!=QColor(Qt::black)) ++ink;
    }
    CHECK(ink>0);
  };
  checkTimer();
  CHECK(lcd.labels[2]=="Approve" && lcd.pixels.save("ota-approval.png"));
  r.setInput(Input::PumpKey,false);
  r.advance(25000);
  r.setInput(Input::PumpKey,true);
  r.advance(25000);
  checkTimer();
  CHECK(lcd.labels[1]=="STOP" && lcd.labels[2].isEmpty() && lcd.pixels.save("ota-approved.png"));
}

static void et0Profile() {
  using namespace pumpomat;
  QTemporaryDir dir;
  CHECK(dir.isValid());
  const auto path=dir.filePath("firmware.ini");
  {
    QSettings profile(path,QSettings::IniFormat);
    profile.setValue("weekly/target",120);
  }
  for (int boot=0;boot<4;++boot) {
    Window win(dir.path());
    win.findChild<QPushButton*>("play")->click();
    auto loop=win.findChild<QPushButton*>("loop");
    for (int i=0;i<55;++i) loop->click();
    auto app=win.runtime().scheduleController();
    CHECK(app);
    auto settings=app->forecastSettings();
    CHECK(settings.weekly.target==120);
    if (boot==0) {
      CHECK(!(settings.et0!=Et0Policy{}));
      settings.weather.enabled=1;
      settings.weather.latitude=settings.weather.longitude=0;
      settings.et0.mode=Et0Policy::Automatic;
      settings.et0.factorPercent=90;
      settings.et0.maximum10=210;
      CHECK(app->saveSchedule(settings));
    } else if (boot==1) {
      CHECK(settings.et0.mode==Et0Policy::Automatic && settings.et0.factorPercent==90);
      CHECK(settings.et0.maximum10==210);
      win.findChild<QPushButton*>("openForecast")->click();
      auto daily=win.findChild<QLineEdit*>("forecastEt0");
      auto apply=win.findChild<QPushButton*>("applyForecast");
      auto summary=win.findChild<QLabel*>("forecastSummary");
      CHECK(daily && apply && summary);
      win.findChild<QComboBox*>("forecastLink")->setCurrentIndex(1);
      for (const auto bad:{"1,2","1,2,3,4,5,6,-1","1,2,3,4,5,6,656"}) {
        daily->setText(bad);
        apply->click();
        CHECK(!win.runtime().forecast.et0.revision);
      }
      daily->setText("2.1,2.7,3.2,4.1,3.8,3.5,2.6");
      apply->click();
      for (int i=0;i<10;++i) loop->click();
      CHECK(app->weeklyTarget(settings).target==198);
      QTest::qWait(300);
      CHECK(summary->text().contains("19.8 mm/week"));
      daily->clear();
      apply->click();
      for (int i=0;i<10;++i) loop->click();
      CHECK(app->weeklyTarget(settings).source==Et0Target::Fallback);
      QSettings(path,QSettings::IniFormat).setValue("et0/factorPercent",346); // Must not wrap to 90.
    } else {
      CHECK(!(settings.et0!=Et0Policy{}));
      if (boot==2) {
        QSettings profile(path,QSettings::IniFormat);
        profile.setValue("et0/factorPercent",90);
        profile.setValue("et0/version",2);
      }
    }
  }
}

static void weatherPersistence() {
  using namespace pumpomat;
  QTemporaryDir dir;
  CHECK(dir.isValid());
  const auto path=dir.filePath("firmware.ini");
  {
    QFile bad(dir.filePath("forecast-source.txt"));
    CHECK(bad.open(QIODevice::WriteOnly) && bad.write("live-v1-online-truncated")>0);
    QSettings legacy(path,QSettings::IniFormat);
    legacy.setValue("rain/version",2);
    legacy.setValue("rain/debtUl",140000000);
  }
  for (int boot=0;boot<3;++boot) {
    Window win(dir.path());
    CHECK(!win.runtime().forecast.live());
    auto button=[&](const char* name){ return win.findChild<QPushButton*>(name); };
    button("play")->click();
    auto step=[&](int n){ while (n--) button("loop")->click(); };
    auto tap=[&](const char* name) {
      QTest::mousePress(button(name),Qt::LeftButton);
      step(21);
      QTest::mouseRelease(button(name),Qt::LeftButton);
      step(21);
    };
    auto next=[&](unsigned n){ while (n--) tap("key1"); };
    auto edit=[&]{ tap("key2"); };
    step(55);
    const auto& saved=win.runtime().savedMeters();
    const auto& w=saved.weather;
    if (boot==2) {
      CHECK(!(w!=WeatherSettings{}) && !saved.debtUl);
      break;
    }
    CHECK(saved.debtUl==140000000);
    if (!boot) {
      CHECK(!(w!=WeatherSettings{}));
      paneltest::highlight(SetupRow::Weather,[&]{next(1);},edit);
      CHECK(win.frame().save("weather-setup.png"));
      edit();
      CHECK(win.frame().save("weather-defaults.png"));
      edit(); // Enable without a location.
      next(WeatherRow::Save);
      edit();
      CHECK(!w.enabled && button("key2")->text().startsWith("Edit"));
      edit();
      CHECK(win.frame().save("weather-coordinate.png")); // Synthetic zeroes only.
      edit(); // Negative latitude
      next(3);
      edit(); // One degree
      next(17);
      next(1); edit(); // 54 h
      next(1); edit(); // 35%
      next(WeatherRow::Save-WeatherRow::Pop); edit();
      CHECK(!w.automatic());
      paneltest::highlight(SetupRow::Zone,[&]{next(1);},edit); edit();
      CHECK(win.frame().save("zone-choice.png"));
      next(1); edit(); // Manual picker.
      CHECK(win.frame().save("zone-region.png"));
      edit();
      CHECK(win.frame().save("zone-initial.png"));
      edit();
      CHECK(win.frame().save("zone-city.png"));
      tap("key0");
      next(2); edit(); // Switch to Location.
      next(1); edit(); // Save.
      CHECK(w.zoneMode==WeatherSettings::Pending);
      CHECK(button("key0")->text().startsWith("Water"));
      CHECK(w.enabled && w.latitude==-1000000 && w.longitude==0);
    } else {
      CHECK(w.zoneMode==WeatherSettings::Pending);
      CHECK(w.enabled && w.hours==54 && w.minimumPop==35 && w.latitude==-1000000 && w.longitude==0);
      paneltest::highlight(SetupRow::Weather,[&]{next(1);},edit);
      edit();
      CHECK(win.frame().save("weather-enabled.png"));
      button("openForecast")->click();
      auto dialog=win.findChild<QDialog*>("forecastDialog");
      CHECK(dialog && dialog->isVisible());
      button("applyForecast")->click();
      step(10);
      CHECK(win.runtime().forecast.successes==1 && win.runtime().forecast.rainUm==5000);
      CHECK(dialog->grab().save("forecast-dialog.png"));
      auto mode=dialog->findChild<QComboBox*>("forecastSource");
      auto link=dialog->findChild<QComboBox*>("forecastLink");
      CHECK(mode && link);
      mode->setCurrentIndex(1);
      CHECK(!win.runtime().forecast.live()); // Selection alone never sends coordinates.
      link->setCurrentIndex(2);
      CHECK(button("applyForecast")->isEnabled() && !button("refreshForecast")->isEnabled());
      auto confirm=[&](bool accept){
        QTimer::singleShot(0,[accept]{
          auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          CHECK(box && box->defaultButton()==box->button(QMessageBox::Cancel));
          auto allow=box->findChild<QPushButton*>("allowForecast");
          CHECK(allow);
          if (accept) allow->click();
          else box->button(QMessageBox::Cancel)->click();
        });
        QTest::mouseClick(button("applyForecast"),Qt::LeftButton);
      };
      confirm(false);
      CHECK(!win.runtime().forecast.live() && !QFile::exists(dir.filePath("forecast-source.txt")));
      confirm(true);
      CHECK(button("refreshForecast")->isEnabled());
      step(10);
      CHECK(win.runtime().forecast.live() && win.runtime().forecast.rainUm==-1);
      CHECK(!win.runtime().forecast.ticket());
      CHECK(dialog->grab().save("forecast-live.png"));
      {
        Window restored(dir.path());
        CHECK(restored.runtime().forecast.live());
        CHECK(restored.runtime().forecast.link==VirtualForecast::Link::Offline);
        CHECK(!restored.findChild<QDialog*>("forecastDialog"));
        restored.findChild<QPushButton*>("openForecast")->click();
        CHECK(restored.findChild<QComboBox*>("forecastSource")->currentIndex()==1);
        CHECK(restored.findChild<QComboBox*>("forecastLink")->currentIndex()==2);
        CHECK(restored.findChild<QPushButton*>("refreshForecast")->isEnabled());
        restored.findChild<QPushButton*>("applyForecast")->click(); // No second prompt.
        CHECK(restored.findChild<QPushButton*>("applyForecast")->isEnabled());
      }
      mode->setCurrentIndex(0);
      link->setCurrentIndex(0);
      button("applyForecast")->click();
      step(10);
      CHECK(!win.runtime().forecast.live() && win.runtime().forecast.rainUm==5000);
      mode->setCurrentIndex(1);
      CHECK(button("applyForecast")->isEnabled() && !button("refreshForecast")->isEnabled());
      confirm(false);
      CHECK(!Window(dir.path()).runtime().forecast.live());
      dialog->close();
      tap("key0");
      tap("key0"); tap("key0");
      paneltest::highlight(SetupRow::ClearStats,[&]{next(1);},edit);
      edit(); next(1);
      CHECK(w.enabled && w.latitude==-1000000 && saved.debtUl==140000000);
      tap("key0");
      next(paneltest::moves(SetupRow::ClearStats,SetupRow::FactoryReset));
      edit(); next(1);
      CHECK(!(w!=WeatherSettings{}));
    }
  }
}

static void rainEditorPersistence() {
  using namespace pumpomat;
  Panel lcd;
  Runtime r(&lcd);
  MeterSettings cfg;
  cfg.rainLitres=3;
  MeterRecord rec;
  rec.word=cfg.encode();
  rec.rain.creditNm=2000000;
  rec.weekly.enabled=1;
  rec.usableMl=240000;
  r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved; return true;});
  constexpr int64_t monday=1736139600;
  r.network().stockholm=false;
  r.setClock(monday-60,true);
  r.advance(4300000);
  const auto next=Input::RearmKey,edit=Input::PumpKey;
  auto tap=[&](Input key) {
    r.setInput(key,false); r.advance(25000);
    r.setInput(key,true); r.advance(25000);
  };
  auto scroll=[&](unsigned n){ while (n--) tap(next); };
  paneltest::highlight(SetupRow::ClearRain,[&]{tap(next);},[&]{tap(edit);});
  CHECK(lcd.pixels.save("setup-rain-credit.png"));
  tap(edit);
  CHECK(lcd.labels[1]=="Clear" && lcd.pixels.save("clear-rain-credit.png"));
  tap(Input::ValveKey);
  CHECK(r.network().rainCreditMl==280000);
  scroll(paneltest::moves(SetupRow::ClearRain,SetupRow::Memory));
  tap(edit);
  for (int i=0;i<8;++i) tap(edit);
  tap(next);
  scroll(paneltest::moves(SetupRow::Memory,SetupRow::CollectArea));
  tap(edit);
  tap(edit);
  tap(next);
  scroll(paneltest::moves(SetupRow::CollectArea,SetupRow::Save));
  tap(edit);
  CHECK(rec.rain.policy.memoryDays==14 && rec.rain.policy.minimum10==20);
  paneltest::highlight(SetupRow::Minimum,[&]{tap(next);},[&]{tap(edit);});
  tap(edit);
  for (int i=0;i<11;++i) tap(edit);
  CHECK(lcd.pixels.save("minimum-dose.png"));
  tap(next);
  scroll(paneltest::moves(SetupRow::Minimum,SetupRow::Save));
  tap(edit);
  CHECK(rec.rain.policy.memoryDays==14 && rec.rain.policy.minimum10==40);
  CHECK(rec.rain.policy.collectArea10==310 && rec.rain.creditNm==2000000);
  r.resetMcu();
  r.network().stockholm=false;
  r.setClock(monday-60,true);
  r.advance(5100000); // Qualify the below-full float after the four-second boot.
  CHECK(r.network().rainCreditMl==280000);
  CHECK(r.network().forecast.outcome==ScheduledDose::Outcome::Deferred);
  CHECK(r.network().forecast.carryUl==420000000);
  r.setInput(Input::HighOk,false);
  r.advance(800000);
  CHECK(r.network().draining);
  r.pulse(Meter::Outlet,1350);
  r.setInput(Input::HighOk,true);
  r.advance(1500000);
  CHECK(!r.network().draining);
  CHECK(rec.rain.creditNm==2000000+96774+21429); // 3 L over 31 and 140 m2
  CHECK(rec.rain.policy.memoryDays==14 && rec.rain.policy.minimum10==40);
}

static void nextWateringPanel() {
  constexpr int64_t monday=1736139600;
  struct Case { const char* name; unsigned rainMm,debtL,litres,carryL; };
  for (auto scenario : {Case{"deliver",2,140,560,0},Case{"deferred",4,0,0,140},
                        Case{"covered",6,0,0,0},Case{"limited",0,500,1000,200}}) {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    rec.weekly.enabled=1;
    rec.rain.creditNm=scenario.rainMm*1000000ULL;
    rec.creditDay=monday/86400;
    rec.credits[0]=uint32_t(rec.rain.creditNm);
    rec.debtUl=scenario.debtL*1000000ULL;
    unsigned writes=0;
    r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved; ++writes; return true;});
    r.network().stockholm=false;
    r.setClock(monday-60,true);
    r.advance(4300000);
    auto tap=[&](Input key) {
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    const auto name=QString::fromLatin1(scenario.name);
    CHECK(lcd.pixels.save("home-"+name+".png"));
    paneltest::highlight(pumpomat::SetupRow::NextWatering,[&]{tap(Input::RearmKey);},[&]{tap(Input::PumpKey);});
    for (unsigned i=0;i<3;++i) {
      tap(Input::PumpKey);
      CHECK(lcd.labels[0]=="Back" && lcd.labels[2]=="Home");
      const auto& preview=r.network().forecast;
      CHECK(name==preview.status() && preview.requestLitres==scenario.litres);
      CHECK(preview.carryUl==scenario.carryL*1000000ULL);
      CHECK(preview.debtUl==rec.debtUl && preview.nominalLitres==700);
      CHECK(!writes && r.network().rainCreditMl==scenario.rainMm*140000);
      if (i!=2) tap(Input::ValveKey);
    }
    CHECK(lcd.pixels.save("next-"+name+".png"));
    r.setClock(monday,true); // Leaving the preview open must not block a scheduled job.
    r.advance(50000);
    CHECK(writes==1 && rec.debtUl==scenario.carryL*1000000ULL);
    CHECK(r.network().requested==scenario.litres && r.output(Output::Pump)==bool(scenario.litres));
    CHECK(rec.last.outcome==(scenario.litres ? pumpomat::Occurrence::Claimed :
          scenario.carryL ? pumpomat::Occurrence::Deferred : pumpomat::Occurrence::Rain));
  }
}

static void forecastLocalTime() {
  Panel lcd;
  Runtime r(&lcd);
  MeterRecord rec;
  rec.weather.enabled=1;
  rec.weather.latitude=rec.weather.longitude=0;
  r.configureMeters(rec);
  constexpr int64_t now=1736139600;
  r.network().stockholm=false;
  r.setClock(now,true);
  r.advance(4300000);
  pumpomat::RainForecast snapshot(now);
  for (int i=1;i<=49;++i) CHECK(snapshot.append(now+3600*i,100,0,80));
  auto show=[&](int offset) {
    snapshot.setZone(offset,offset ? "Asia/Kathmandu" : "Etc/UTC");
    r.setRainForecast(rec.weather.policy(),snapshot);
    r.advance(50000);
  };
  show(0);
  const auto tap=[&](Input key){
    r.setInput(key,false); r.advance(25000);
    r.setInput(key,true); r.advance(25000);
  };
  tap(Input::PumpKey);
  CHECK(lcd.labels[1]=="Browse");
  const auto before=lcd.pixels.copy();
  show(345);
  CHECK(before.copy(102,5,30,8)!=lcd.pixels.copy(102,5,30,8));
  CHECK(before.copy(0,100,160,10)!=lcd.pixels.copy(0,100,160,10));
  tap(Input::RearmKey);
  CHECK(lcd.pixels.save("forecast-kathmandu.png"));
  const auto range=lcd.pixels.copy(0,20,160,10);
  show(0);
  CHECK(range!=lcd.pixels.copy(0,20,160,10));
  CHECK(r.network().offsetMinutes()==0);
}

static void forecastChart() {
  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    rec.weekly.enabled=rec.weather.enabled=1;
    rec.weather.latitude=rec.weather.longitude=0;
    r.configureMeters(rec);
    constexpr int64_t due=1736139600;
    r.network().stockholm=false;
    r.setClock(due-60,true);
    r.forecast.link=VirtualForecast::Link::Offline;
    r.forecast.configure({{due,2000,0,80}});
    r.advance(4300000);
    r.setInput(Input::PumpKey,false); r.advance(25000);
    r.setInput(Input::PumpKey,true); r.advance(25000);
    CHECK(lcd.labels[1].isEmpty() && lcd.labels[2]=="Lawn");
    r.forecast.link=VirtualForecast::Link::Online;
    r.advance(1100000);
    CHECK(lcd.labels[1]=="Browse" && r.network().forecast.requestLitres==420);
    r.setClock(due,true);
    r.advance(50000);
    CHECK(r.network().weeklyJob && r.network().requested==420 && lcd.labels[1]=="STOP");
  }
  constexpr int64_t monday=1736139600;
  for (unsigned hours:{6u,48u,96u}) {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    rec.weather.enabled=1;
    rec.weather.hours=hours;
    rec.weather.latitude=rec.weather.longitude=0;
    unsigned writes=0;
    r.configureMeters(rec,[&](const MeterRecord&){++writes;return true;});
    r.network().stockholm=false;
    r.setClock(monday-60,true);
    std::vector<ForecastHour> samples;
    for (int i=0;i<16;++i) {
      const int peak[]={45,80,95,20,0,50,65,15};
      const int rain[]={800,3100,1800,1100,0,400,2300,250};
      samples.push_back({monday+i*21600,rain[i%8],0,peak[i%8]});
      if (!(i%3)) samples.push_back({monday+i*21600+3600,0,650,25});
    }
    r.forecast.configure(samples);
    r.advance(4300000);
    const auto left=Input::ValveKey,mid=Input::RearmKey,right=Input::PumpKey;
    auto tap=[&](Input key) {
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    tap(right);
    CHECK(lcd.labels[1]=="Browse" && lcd.labels[2]=="Lawn");
    const auto requests=r.forecast.requests;
    CHECK(lcd.pixels.save(QString("forecast-%1.png").arg(hours)));
    tap(mid);
    CHECK(lcd.labels[0].isEmpty() && lcd.labels[1]=="Done");
    if (hours==48) CHECK(lcd.pixels.save("forecast-browse.png"));
    tap(left);
    for (unsigned i=1;i<hours/6;++i) {
      CHECK(lcd.labels[2]=="Next");
      tap(right);
    }
    CHECK(lcd.labels[2].isEmpty());
    tap(right);
    if (hours>6) { tap(left); CHECK(lcd.labels[2]=="Next"); }
    tap(mid);
    tap(right);
    CHECK(lcd.labels[2]=="Rain");
    for (int i=0;i<5;++i) tap(right);
    CHECK(lcd.labels[2]=="Forecast");
    tap(right);
    CHECK(lcd.labels[1]=="Browse");
    tap(mid);
    CHECK(requests==r.forecast.requests);
    r.forecast.link=VirtualForecast::Link::Offline;
    r.advance(100000);
    CHECK(lcd.labels[1]=="Done");
    r.setClock(monday+7*3600,true);
    r.advance(1100000);
    tap(mid);
    CHECK(lcd.labels[1].isEmpty() && lcd.labels[2]=="Lawn");
    tap(left);
    CHECK(lcd.labels[0]=="Water" && !writes && r.savedStats().writes==1);
  }
}

static QJsonObject homeSnapshot(Runtime& r) {
  char body[pumpomat::Network::webBytes];
  CHECK(r.network().get("/api/v1/status",body,sizeof(body))==200);
  auto json=QJsonDocument::fromJson(body).object();
  CHECK(json["home"].isObject());
  return json;
}

static void forecastWorkload() {
  constexpr int64_t monday=1736139600;
  for (bool enabled:{false,true}) {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    rec.weekly.enabled=1;
    rec.weather.enabled=enabled;
    rec.weather.latitude=rec.weather.longitude=0;
    unsigned writes=0;
    r.configureMeters(rec,[&](const MeterRecord&){++writes; return true;});
    r.network().stockholm=false;
    r.setClock(monday-60,true);
    r.forecast.configure({{monday,2000,0,80}});
    r.advance(4300000);
    pumpomat::ForecastMetrics metrics;
    pumpomat::ForecastMetrics::active()=&metrics;
    r.advance(20000000);
    pumpomat::ForecastMetrics::active()=nullptr;
    CHECK(r.network().forecast.requestLitres==(enabled ? 420u : 700u));
    const auto home=homeSnapshot(r)["home"].toObject();
    CHECK(home["nextDepth100"].toInt()==(enabled ? 300 : 500));
    CHECK(home["forecastHours"].toInt()==(enabled ? 48 : 0));
    CHECK(home["forecastUm"].toInt()==(enabled ? 2000 : -1));
    r.setClock(0,false);
    r.advance(100000);
    const auto lost=homeSnapshot(r)["home"].toObject();
    CHECK(lost["localMinute"].toInt()==-1 && lost["forecastUm"].toInt()==-1);
    CHECK(lost["forecastState"]==(enabled ? "clock" : "off"));
    CHECK(!writes && r.savedStats().writes==1 && metrics.frames>100);
    // Only the controller publishes previews. Display redraws never plan a dose.
    CHECK(metrics.previews==0 && metrics.evaluations==(enabled ? 20u : 0u));
    std::printf("Forecast workload enabled=%d evaluations=%u previews=%u frames=%u render_ns=%lld\n",
                int(enabled),metrics.evaluations,metrics.previews,metrics.frames,metrics.renderNs);
  }
}

static void forecastPanels() {
  constexpr int64_t monday=1736139600;
  struct Case {
    const char* name;
    unsigned rainMm,creditL,debtL,reductionL,deliveryL,carryL;
  };
  QImage dry,wet,missing;
  for (auto scenario : {Case{"dry",0,0,0,0,700,0},
                        Case{"wet",2,0,0,280,420,280},
                        Case{"wide",125,0,0,700,0,700},
                        Case{"protected",8,140,420,700,280,700},
                        Case{"minimum",4,0,0,560,0,700},
                        Case{"offline",2,0,0,280,420,280},
                        Case{"stale",2,0,0,0,700,0},
                        Case{"partial",2,0,0,0,700,0}}) {
    const auto name=QString::fromLatin1(scenario.name);
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    rec.weekly.enabled=rec.weather.enabled=1;
    rec.weather.latitude=rec.weather.longitude=0;
    rec.debtUl=scenario.debtL*1000000ULL;
    if (scenario.creditL) {
      rec.creditDay=monday/86400;
      rec.rain.creditNm=rec.credits[0]=1000000;
    }
    if (name=="partial") rec.weather.hours=96;
    unsigned writes=0;
    r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved; ++writes; return true;});
    r.network().stockholm=false;
    const int lead=name=="partial" ? 10*3600 : name=="stale" ? 7*3600 : 60;
    r.setClock(monday-lead,true);
    r.forecast.configure({{monday,int(scenario.rainMm*1000),0,80}});
    r.advance(4300000);
    if (name=="offline" || name=="stale") {
      r.forecast.routerOnline=false;
      r.setClock(monday-40,true);
      r.advance(300000);
    }
    CHECK(r.forecast.rainUm==(name=="stale" ? -1 : int(scenario.rainMm*1000)));
    const auto web=homeSnapshot(r)["home"].toObject();
    CHECK(web["forecastState"]==(name=="stale" ? "stale" : "ready"));
    CHECK(web["forecastUm"].toInt()==r.forecast.rainUm);
    CHECK(web["credit10"].toInt()==int(scenario.creditL/14));
    CHECK(lcd.pixels.save("weather-home-"+name+".png"));
    // The cloud ends at x=83. The combined reading should have equal
    // margins to within the font's one-pixel trailing space.
    int first=160,last=0;
    for (int y=64;y<72;++y) for (int x=84;x<160;++x) {
      if (lcd.pixels.pixel(x,y)==qRgb(0,0,0)) continue;
      if (x<first) first=x;
      if (x>last) last=x;
    }
    CHECK(first<=last && std::abs((first-84)-(159-last))<=1);
    const auto depth=lcd.pixels.copy(86,63,74,10);
    if (name=="dry") dry=depth;
    if (name=="wet") wet=depth;
    if (name=="stale") missing=depth;
    if (name=="partial" || name=="offline") CHECK(depth==wet);
    const auto before=writes;
    auto tap=[&](Input key) {
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    paneltest::highlight(pumpomat::SetupRow::NextWatering,[&]{tap(Input::RearmKey);},[&]{tap(Input::PumpKey);});
    tap(Input::PumpKey);
    CHECK(lcd.pixels.save("weather-next-"+name+".png"));
    const auto preview=r.network().forecast;
    CHECK(preview.forecastUl==scenario.reductionL*1000000ULL);
    CHECK(preview.savedUl==scenario.creditL*1000000ULL);
    CHECK(preview.requestLitres==scenario.deliveryL && preview.carryUl==scenario.carryL*1000000ULL);
    CHECK(writes==before && rec.debtUl==scenario.debtL*1000000ULL);
    // Keep the same hourly snapshot when jumping beyond its coverage.
    if (name=="partial") r.forecast.routerOnline=false;
    r.setClock(monday,true);
    r.advance(50000);
    CHECK(rec.last.day==monday/86400 && rec.debtUl==preview.carryUl);
    CHECK(r.network().requested==preview.requestLitres && rec.savedMl==scenario.creditL*1000);
  }
  CHECK(!dry.isNull() && !wet.isNull() && !missing.isNull());
  CHECK(dry!=wet && dry!=missing && wet!=missing);
}

int main(int argc, char** argv) {
  QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  QApplication app(argc, argv);
  forecastLocalTime();
  forecastChart();
  nextWateringPanel();
  forecastWorkload();
  forecastPanels();
  weatherPersistence();
  approvalProfile();
  otaPanel();
  et0Profile();
  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    rec.weather.enabled=1;
    rec.weather.latitude=rec.weather.longitude=0;
    rec.runLimit=2000;
    r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved;return true;});
    r.advance(4200000);
    auto tap=[&](Input button){
      r.setInput(button,false); r.advance(25000);
      r.setInput(button,true); r.advance(25000);
    };
    auto next=[&](unsigned n){while(n--) tap(Input::RearmKey);};
    auto edit=[&]{tap(Input::PumpKey);};
    paneltest::highlight(pumpomat::SetupRow::Weekly,[&]{next(1);},edit);
    edit(); edit();
    next(pumpomat::WeekRow::Mode);
    edit();
    next(1); edit(); edit(); next(1);
    next(1); edit(); tap(Input::ValveKey); next(1);
    next(1);
    CHECK(rec.et0.mode==pumpomat::Et0Policy::Manual && lcd.pixels.save("et0-fallback.png"));
    edit();
    CHECK(rec.et0.mode==pumpomat::Et0Policy::Automatic && rec.et0.factorPercent==85);
    CHECK(rec.et0.maximum10==349 && rec.weekly.target==150);
  }
  rainEditorPersistence();
  for (auto file : {"segoeui.ttf","segoeuib.ttf","seguisb.ttf","consola.ttf"}) {
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/"+file);
  }
  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    rec.rain.policy.minimum10=0;
    rec.weekly.enabled=1;
    r.configureMeters(rec);
    constexpr int64_t monday=1736139600;
    using namespace pumpomat;
    StatsHistory history(r.statsStorage());
    constexpr uint32_t today=monday/86400;
    r.network().stockholm=false;
    r.setClock(monday-60,true);
    r.advance(4200000);
    const auto left=Input::ValveKey,mid=Input::RearmKey,right=Input::PumpKey;
    auto tap=[&](Input key) {
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    tap(right);
    CHECK(lcd.labels[2]=="Rain" && lcd.pixels.save("stats-empty.png"));
    for (int i=0;i<5;++i) tap(right);
    CHECK(lcd.labels[1]=="Chart" && lcd.pixels.save("stats-empty-ytd.png"));
    tap(left);
    MeterSettings policy;
    policy.weather.enabled=policy.weekly.enabled=1;
    policy.weather.latitude=policy.weather.longitude=0;
    Et0Week observations;
    for (unsigned i=0;i<7;++i) {
      CHECK(history.references(today-7+i,policy,0,{})==StatsResult::Ok);
      observations.days[i]={today-7+i,uint16_t(120+50*i)};
    }
    CHECK(history.references(today,policy,0,observations)==StatsResult::Ok);
    // Only today's record has scheduled demand this year. Manual delivery
    // must not alter the 200 / (300 + 200) share.
    for (unsigned ago:{160u,127u,95u,65u,40u,34u,24u,14u,8u,6u,5u,3u,2u,0u}) {
      StatsDelta d;
      const unsigned tapMl=ago ? (1+ago%5)*24000 : 100000;
      const unsigned pumpMl=ago ? (1+ago%7)*42000 : 300000;
      d.set(Stat::TapFill,tapMl,ago==2);
      d.set(Stat::PumpOut,pumpMl,ago==3);
      d.set(Stat::Collected,pumpMl,true);
      if (!ago) {
        d.set(Stat::Scheduled,300000);
        d.set(Stat::Manual,100000);
        d.set(Stat::Saved,200000);
      }
      CHECK(history.record(today-ago,d,{})==StatsResult::Ok);
    }
    tap(right);
    const auto writes=r.savedStats().writes;
    for (auto period:{"daily","weekly","monthly"}) {
      const QString prefix=QString("stats-")+period+"-";
      const int pitch=QString(period)=="daily" ? 22 : QString(period)=="weekly" ? 19 : 25;
      const int last=pitch==22 ? 138 : pitch==19 ? 140 : 133;
      CHECK(lcd.labels[1]=="Options" && lcd.labels[2]=="Rain");
      CHECK(lcd.pixels.save(prefix+"lawn.png"));
      for (int x:{6,45,84,123}) {
        bool found=false;
        // The reference markers can cross a one-pixel segment.
        for (int j=50;j<97;++j) for (int dx=1;dx<=6;++dx)
          if (lcd.pixels.pixelColor(last+dx,j)==lcd.pixels.pixelColor(x,31)) found=true;
        CHECK(found);
      }
      // The tallest stack or target reaches the new plot top, above the former legend.
      bool reachesTop=false;
      for (int x=5;x<155;++x) {
        const auto pixel=lcd.pixels.pixelColor(x,50);
        for (int swatch:{6,45,84,123})
          if (pixel==lcd.pixels.pixelColor(swatch,31)) reachesTop=true;
      }
      CHECK(reachesTop);
      tap(mid); tap(right);
      CHECK(lcd.labels[1]=="Done" && lcd.pixels.save(prefix+"lawn-browse.png"));
      tap(mid);
      tap(right);
      for (auto series:{"rain","water","tap","pump"}) {
        CHECK(lcd.labels[0]=="Home" && lcd.labels[1]=="Options");
        CHECK(lcd.pixels.save(prefix+series+".png"));
        CHECK(lcd.pixels.pixelColor(last,110)==QColor(Qt::white));
        if (QString(series)!="water")
          CHECK(lcd.pixels.pixelColor(last+3,96)==lcd.pixels.pixelColor(6,31));
        tap(right);
      }
      CHECK(lcd.labels[1]=="Chart" && lcd.labels[2]=="Lawn");
      CHECK(lcd.pixels.save(prefix+"ytd.png"));
      CHECK(lcd.pixels.pixelColor(94,92)==lcd.pixels.pixelColor(6,43));
      CHECK(lcd.pixels.pixelColor(95,92)==lcd.pixels.pixelColor(6,59));
      tap(right);
      tap(mid); tap(right);
      CHECK(lcd.labels[0]=="Older" && lcd.labels[1]=="Done" && lcd.labels[2].isEmpty());
      r.setInput(left,false); r.advance(1500000);
      r.setInput(left,true); r.advance(25000);
      CHECK(lcd.pixels.pixelColor(last-pitch,110)==QColor(Qt::white));
      CHECK(lcd.labels[2]=="Newer");
      tap(right);
      CHECK(lcd.labels[2].isEmpty());
      const int steps=pitch==22 ? 6 : pitch==19 ? 51 : 11;
      for (int i=0;i<steps;++i) {
        CHECK(lcd.labels[0]=="Older");
        tap(left);
      }
      CHECK(lcd.labels[0].isEmpty() && lcd.labels[2]=="Newer");
      CHECK(lcd.pixels.save(prefix+"boundary.png"));
      tap(right);
      CHECK(lcd.labels[0]=="Older");
      tap(mid); tap(mid); tap(mid); tap(right); // Options > Period
      CHECK(lcd.pixels.save(prefix+"options.png"));
      tap(left);
    }
    CHECK(r.savedStats().writes==writes);
    tap(right); tap(right); // Watering
    tap(mid);
    for (int i=0;i<4;++i) tap(mid);
    tap(right); tap(left);
    CHECK(lcd.pixels.save("stats-watering-mm.png"));
    tap(right); tap(right); tap(right);
    CHECK(lcd.pixels.save("stats-ytd-mm.png"));
    tap(mid);
    CHECK(lcd.labels[2]=="YTD");
    CHECK(!r.network().testing && !r.output(Output::Pump));
    r.setClock(monday,true);
    r.advance(100000);
    CHECK(r.network().weeklyJob && r.output(Output::Pump) && lcd.labels[1]=="STOP");
  }
  {
    // Drive actual jobs through the application, then read the disk-backed
    // history through the panel after a supply cut. No pre-seeded bars.
    QTemporaryDir dir;
    CHECK(dir.isValid());
    Panel lcd;
    Runtime r(&lcd);
    r.useStatsFiles(std::make_unique<StatsFiles>(dir.path()));
    MeterRecord rec;
    rec.rain.policy.minimum10=0;
    rec.weekly.enabled=1;
    rec.weekly.target=30;
    rec.rain.policy.retentionPermille=1000;
    rec.rain.creditNm=2000000;
    bool rejectClear=false;
    r.configureMeters(rec,[&](const MeterRecord&){return !rejectClear;});
    constexpr int64_t due=1736139600;
    r.network().stockholm=false;
    r.setClock(due-60,true);
    r.advance(4200000);
    CHECK(r.network().post("/api/water/10",true)==202);
    r.advance(50000);
    r.pulse(Meter::Outlet,4500);
    r.advance(18000000);
    CHECK(r.network().manualAllowed);
    r.setClock(due,true);
    r.advance(100000);
    CHECK(r.savedMeters().last.outcome==pumpomat::Occurrence::Rain);
    r.cyclePower(200000);
    r.advance(4300000);
    auto statsKey=[&] {
      r.setInput(Input::PumpKey,false); r.advance(25000);
      r.setInput(Input::PumpKey,true); r.advance(25000);
    };
    for (int i=0;i<3;++i) statsKey();
    CHECK(lcd.labels[2]=="Tap fill" && lcd.pixels.save("stats-recovery.png"));
    CHECK(lcd.pixels.pixelColor(144,96)==lcd.pixels.pixelColor(57,31));
    CHECK(lcd.pixels.pixelColor(144,50)==lcd.pixels.pixelColor(108,31));
    statsKey(); statsKey(); statsKey();
    CHECK(lcd.labels[2]=="Lawn" && lcd.pixels.save("stats-recovery-ytd.png"));
    pumpomat::StatsTotals totals;
    StatsFiles reopened(dir.path());
    CHECK(pumpomat::StatsHistory(reopened).period(due/86400,due/86400,
          pumpomat::StatsPeriod::Year,totals)==pumpomat::StatsResult::Ok);
    CHECK(totals.wateredMl()==10000 && totals[pumpomat::Stat::Saved].ml==140000);
    CHECK(totals.savedPermille()==1000 && !r.output(Output::Pump));

    auto tap=[&](Input key) {
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    constexpr auto left=Input::ValveKey,mid=Input::RearmKey,right=Input::PumpKey;
    const auto before=r.savedMeters();
    const auto credit=r.network().rainCreditMl;
    CHECK(credit==140000);
    pumpomat::StatsDelta rain;
    rain.set(pumpomat::Stat::Collected,2000);
    rain.set(pumpomat::Stat::PumpOut,1000);
    pumpomat::StatsHistory history(reopened);
    const unsigned today=due/86400;
    const auto oldest=history.oldest(today);
    CHECK(history.record(oldest,rain,{})==pumpomat::StatsResult::Ok);
    QFile other(dir.filePath("stats/keep.txt"));
    CHECK(other.open(QIODevice::WriteOnly));
    other.close();
    tap(left);
    paneltest::highlight(pumpomat::SetupRow::ClearStats,[&]{tap(mid);},[&]{tap(right);});
    CHECK(lcd.labels[2]=="Open" && lcd.pixels.save("clear-stats-row.png"));
    tap(right);
    CHECK(lcd.labels[1]=="Clear" && lcd.pixels.save("clear-stats.png"));
    tap(right); // A second Open and a chord must not erase anything.
    r.setInput(right,false); r.setInput(mid,false); r.advance(25000);
    r.setInput(right,true); r.setInput(mid,true); r.advance(25000);
    CHECK(lcd.labels[1]=="Clear");
    tap(left);
    CHECK(history.totals(today,oldest,today,totals)==pumpomat::StatsResult::Ok && totals.activeDays==2);
    rejectClear=true;
    tap(right); tap(mid);
    CHECK(lcd.labels[1]=="Retry");
    CHECK(history.totals(today,oldest,today,totals)==pumpomat::StatsResult::Ok && totals.activeDays==2);
    rejectClear=false;
    tap(mid);
    CHECK(lcd.labels[0]=="Back" && lcd.pixels.save("stats-cleared.png"));
    CHECK(other.exists() && r.network().rainCreditMl==credit && r.network().weeklyEnabled);
    CHECK(r.savedMeters().last.day==before.last.day && r.savedMeters().stats.sequence==before.stats.sequence);
    CHECK(history.totals(today,oldest,today,totals)==pumpomat::StatsResult::Ok && !totals.activeDays);
    tap(left); tap(left);
    r.cyclePower(200000);
    r.advance(4300000);
    CHECK(history.totals(today,oldest,today,totals)==pumpomat::StatsResult::Ok && !totals.activeDays);
    CHECK(!r.output(Output::Pump) && r.network().rainCreditMl==credit);
    CHECK(r.network().post("/api/water/10",true)==202);
    r.advance(50000);
    r.pulse(Meter::Outlet,4500);
    r.advance(1200000);
    CHECK(history.totals(today,oldest,today,totals)==pumpomat::StatsResult::Ok);
    CHECK(totals.wateredMl()==10000 && !totals[pumpomat::Stat::Saved].ml);
  }
  Panel display;
  display.fillScreen(0x07e0);
  display.present(2,3,4,5);
  CHECK(display.pixels.pixelColor(2,3) == QColor(Qt::green));
  CHECK(display.pixels.pixelColor(5,7) == QColor(Qt::green));
  CHECK(display.pixels.pixelColor(6,7) == QColor(Qt::black));
  CHECK(display.pixels.pixelColor(2,8) == QColor(Qt::black));

  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord record;
    record.tank.usableMl=240000;
    r.configureMeters(record);
    auto checkFloats=[&](bool bottom,bool top) {
      CHECK((lcd.pixels.pixelColor(5,68)==QColor(Qt::green))==bottom);
      CHECK((lcd.pixels.pixelColor(5,34)==QColor(Qt::green))==top);
    };
    r.setInput(Input::LowOk,false);
    r.advance(5100000);
    checkFloats(false,false);
    const auto header=lcd.pixels.pixelColor(75,14);
    CHECK(lcd.pixels.pixelColor(65,14).blue()==255 && lcd.pixels.pixelColor(65,14).red()<80);
    CHECK(lcd.pixels.pixelColor(58,14).green()>200);
    for (int y=15;y<20;++y)
      for (int x=57;x<=69;++x) CHECK(lcd.pixels.pixelColor(x,y)==header);
    CHECK(r.network().tankPercent==0 && lcd.pixels.save("sprinkl-low.png"));
    CHECK(homeSnapshot(r)["tankPercent"].toInt(-1)==0);
    r.setInput(Input::LowOk,true);
    for (int i=0;i<4;++i) {
      r.pulse(Meter::Inlet,25740);
      r.advance(100000);
    }
    r.advance(2600000);
    CHECK(r.network().tankPercent==65);
    CHECK(homeSnapshot(r)["tankPercent"].toInt()==65);
    CHECK(homeSnapshot(r)["home"].toObject()["usableMl"].toInt()==240000);
    checkFloats(true,false);
    CHECK(lcd.pixels.save("sprinkl-partial.png"));
    auto water=lcd.pixels.copy(15,43,48,6);
    r.advance(150000);
    CHECK(lcd.pixels.copy(15,43,48,6)!=water);
    const auto idleTap=lcd.pixels.copy(69,27,17,17);
    const auto idlePump=lcd.pixels.copy(69,44,17,15);
    r.pulse(Meter::Inlet,165);
    r.pulse(Meter::Outlet,180);
    r.advance(430000);
    CHECK(lcd.pixels.save("sprinkl-flow.png"));
    const auto rates=homeSnapshot(r)["home"].toObject();
    CHECK(rates["inletRate10"].toInt()>0 && rates["outletRate10"].toInt()>0);
    const auto flowingTap=lcd.pixels.copy(69,27,17,17);
    const auto flowingPump=lcd.pixels.copy(69,44,17,15);
    CHECK(flowingTap!=idleTap && flowingPump!=idlePump);
    r.advance(150000);
    CHECK(flowingTap!=lcd.pixels.copy(69,27,17,17));
    CHECK(flowingPump!=lcd.pixels.copy(69,44,17,15));
    r.advance(2500000);
    CHECK(idleTap==lcd.pixels.copy(69,27,17,17));
    CHECK(idlePump==lcd.pixels.copy(69,44,17,15));
    r.setInput(Input::HighOk,false);
    r.advance(800000);
    CHECK(r.network().tankPercent==100 && !r.network().rainCreditMl);
    CHECK(homeSnapshot(r)["tankPercent"].toInt()==100);
    checkFloats(true,true);
    for (int x : {15,63}) {
      CHECK(lcd.pixels.pixelColor(x,33)==QColor(Qt::black));
      CHECK(lcd.pixels.pixelColor(x,34).blue()==255);
      CHECK(lcd.pixels.pixelColor(x,68).blue()>100);
      CHECK(lcd.pixels.pixelColor(x,69)==QColor(Qt::black));
    }
    CHECK(lcd.pixels.save("sprinkl-full.png"));
    r.setInput(Input::RearmKey,false);
    r.advance(25000);
    r.setInput(Input::RearmKey,true);
    r.advance(25000);
    CHECK(lcd.pixels.save("rain-details.png"));
  }

  {
    Panel lcd;
    Runtime r(&lcd);
    pumpomat::MeterSettings config;
    config.rainLitres=1;
    r.configureMeters(config.encode());
    r.advance(5000000);
    r.setInput(Input::HighOk,false);
    r.advance(600000);
    CHECK(r.network().draining && lcd.labels[1]=="STOP");
    r.pulse(Meter::Outlet,450);
    r.advance(200000);
    CHECK(r.network().stillFull);
    for (int i=0;i<80 && !r.output(Output::Led);++i) r.advance(25000);
    CHECK(lcd.pixels.pixelColor(146,9)==QColor(Qt::yellow));
    CHECK(lcd.pixels.save("sprinkl-warning.png"));
    r.wifiUi.available=true;
    r.wifiUi.state=pumpomat::WifiState::Online;
    for (int arcs=1;arcs<=3;++arcs) {
      r.wifiUi.signal=-100+15*arcs;
      ++r.wifiUi.revision;
      r.advance(25000);
      CHECK((lcd.pixels.pixelColor(146,9)==QColor(Qt::yellow))==r.output(Output::Led));
      CHECK(lcd.pixels.pixelColor(138,9).blue()==255);
      CHECK((lcd.pixels.pixelColor(146,2).blue()==255)==(arcs>=2));
      CHECK((lcd.pixels.pixelColor(154,9).blue()==255)==(arcs==3));
      CHECK(lcd.pixels.save(QString("wifi-warning-%1.png").arg(arcs)));
    }
    r.wifiUi.state=pumpomat::WifiState::Off;
    ++r.wifiUi.revision;
    r.advance(25000);
    checkLamp(r,lcd,Qt::yellow,2);
    CHECK(lcd.pixels.pixelColor(138,9).blue()!=255);
  }

  {
    Panel lcd;
    Runtime r(&lcd);
    r.wifiUi.available=true;
    r.wifiUi.state=pumpomat::WifiState::Online;
    r.wifiUi.signal=-50;
    r.advance(4100000);
    auto tap=[&](Input key){
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    checkLamp(r,lcd,Qt::green,1);
    CHECK(lcd.pixels.save("lamp-normal.png"));
    tap(Input::PumpKey); // Stats
    CHECK(lcd.pixels.save("wifi-stats.png"));
    const auto cyan=lcd.pixels.pixelColor(138,9);
    CHECK(cyan.blue()==255 && lcd.pixels.pixelColor(154,9)==cyan);
    const auto center=lcd.pixels.pixelColor(146,9);
    r.advance(1000000);
    CHECK(lcd.pixels.pixelColor(146,9)!=center);
    CHECK(lcd.pixels.pixelColor(154,9)==cyan && lcd.pixels.save("wifi-stats-blink.png"));
    r.wifiUi.signal=-80;
    ++r.wifiUi.revision;
    r.advance(25000);
    CHECK(lcd.pixels.pixelColor(138,9)==cyan && lcd.pixels.pixelColor(154,9)!=cyan);
    tap(Input::RearmKey); // Chart options
    CHECK(lcd.pixels.pixelColor(138,9)==cyan && lcd.pixels.save("wifi-options.png"));
    r.wifiUi.state=pumpomat::WifiState::Off;
    ++r.wifiUi.revision;
    r.advance(25000);
    CHECK(lcd.pixels.pixelColor(138,9)==lcd.pixels.pixelColor(136,9));
    r.setInput(Input::FieldOk,false);
    r.advance(25000);
    CHECK(lcd.pixels.save("lamp-error-menu.png"));
    checkLamp(r,lcd,Qt::red,3);
  }

  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord record;
    record.rain.creditNm=10000000;
    r.configureMeters(record);
    r.advance(4200000);
    CHECK(lcd.pixels.save("sprinkl-rain-cap.png"));
    CHECK(lcd.pixels.pixelColor(20,67).blue()>100);
    r.setInput(Input::FieldOk,false);
    r.advance(200000);
    CHECK(lcd.pixels.pixelColor(20,67)==QColor(Qt::black));
    CHECK(lcd.pixels.pixelColor(77,60)==QColor(Qt::black));
    CHECK(lcd.pixels.pixelColor(77,63)==QColor(Qt::white));
    CHECK(lcd.pixels.pixelColor(77,70)!=QColor(Qt::black));
    // "10.0 mm" starts in the same column as the flow readings.
    CHECK(lcd.pixels.copy(124,64,6,8)==lcd.pixels.copy(130,64,6,8));
    CHECK(lcd.pixels.copy(130,64,6,8)!=lcd.pixels.copy(130,73,6,8));
    for (int y=64;y<72;++y)
      for (int x=136;x<160;++x) CHECK(lcd.pixels.pixelColor(x,y)==QColor(Qt::black));
  }

  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    unsigned saves=0;
    r.configureMeters(rec,[&](const MeterRecord& record){ rec=record; ++saves; return true; });
    r.advance(4200000);
    auto key=[&](Input button){
      r.setInput(button,false);
      r.advance(25000);
      r.setInput(button,true);
      r.advance(25000);
    };
    auto next=[&](unsigned n){while(n--) key(Input::RearmKey);};
    auto edit=[&]{key(Input::PumpKey);};
    auto back=[&]{key(Input::ValveKey);};
    next(1);
    paneltest::highlight(pumpomat::SetupRow::Limit,[&]{next(1);},edit,false);
    CHECK(lcd.pixels.save("setup-limit.png"));
    edit();
    CHECK(lcd.pixels.save("run-limit.png"));
    back(); // Lower the shared cap by one litre.
    next(1);
    next(paneltest::moves(pumpomat::SetupRow::Limit,pumpomat::SetupRow::Weekly));
    edit(); edit(); // Open and enable
    CHECK(lcd.pixels.save("weekly.png"));
    next(3); edit();
    CHECK(lcd.pixels.save("weekly-days.png"));
    edit(); back(); // Remove Monday, 1050 L > 999 L
    next(4);
    CHECK(lcd.labels[2].isEmpty() && lcd.pixels.save("weekly-limit.png"));
    edit();
    CHECK(!saves);
    back();
    next(paneltest::moves(pumpomat::SetupRow::Weekly,pumpomat::SetupRow::Save));
    edit();
    CHECK(!saves && lcd.labels[2].isEmpty());
    next(4); edit(); edit(); back(); // Restore Monday
    next(4); edit();
    CHECK(saves==1 && rec.weekly.enabled && rec.weekly.days==21);
    CHECK(rec.runLimit==999 && r.network().runLimit==999);
    CHECK(r.network().post("/api/water/1000",true)==400);
    r.network().stockholm=false;
    r.network().utc=1736139540;
    r.advance(150000);
    CHECK(lcd.pixels.save("weekly-home.png"));
    r.network().utc+=60;
    r.advance(50000);
    CHECK(r.network().manualBusy && lcd.labels[1]=="STOP");
    key(Input::ValveKey); // Water reopens the running weekly job.
    CHECK(lcd.labels[0]=="Home" && lcd.pixels.save("weekly-job.png"));
    next(1);
    CHECK(!r.output(Output::Pump));
  }

  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord saved;
    saved.weekly.enabled=1;
    saved.last.day=20092;
    saved.last.minute=300;
    saved.last.outcome=pumpomat::Occurrence::Done;
    saved.last.area10=1400;
    saved.last.deliveredMl=694000;
    r.configureMeters(saved,[&](const MeterRecord& record){ saved=record; return true; });
    r.advance(4200000);
    r.network().utc=1736139500;
    r.network().stockholm=false;
    r.advance(200000);
    CHECK(lcd.pixels.save("schedule-depth.png"));
    auto tap=[&](Input key) {
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    auto next=[&](unsigned n){while(n--) tap(Input::RearmKey);};
    auto edit=[&]{tap(Input::PumpKey);};
    next(1);
    paneltest::highlight(pumpomat::SetupRow::Brightness,[&]{next(1);},edit,false);
    edit(); edit();
    CHECK(lcd.pixels.save("backlight.png") && r.backlight().highTicks==2007);
    next(2);
    CHECK(lcd.pixels.save("screen-timeout.png"));
    for (int i=0;i<5;++i) edit();
    CHECK(lcd.labels[2]=="Never");
    edit(); // Never
    edit(); // 1 minute
    next(paneltest::moves(pumpomat::SetupRow::Timeout,pumpomat::SetupRow::Save));
    edit();
    CHECK(saved.screen.brightness==51 && saved.screen.minutes==1);
    r.resetMcu();
    r.advance(4200000);
    CHECK(r.backlight().highTicks==2007);
    r.advance(60100000);
    CHECK(r.backlight().highTicks==4096);
    edit();
    CHECK(r.backlight().highTicks==2007 && lcd.labels[0]=="Water");
  }

  {
    QTemporaryDir config;
    CHECK(config.isValid());
    Window faults(config.path());
    faults.show();
    auto button=[&](const char* name){return faults.findChild<QPushButton*>(name);};
    button("play")->click();
    button("waterMode")->click();
    auto panel=faults.findChild<QWidget*>("faultPanel");
    CHECK(panel && panel->isVisible() && !panel->isWindow());
    panel->findChild<QComboBox*>("highFault")->setCurrentIndex(2);
    panel->findChild<QComboBox*>("lowFault")->setCurrentIndex(1);
    panel->findChild<QComboBox*>("valveFault")->setCurrentIndex(1);
    panel->findChild<QComboBox*>("pumpFault")->setCurrentIndex(2);
    panel->findChild<QSpinBox*>("inPercent")->setValue(70);
    panel->findChild<QSpinBox*>("outPercent")->setValue(200);
    QApplication::processEvents();
    CHECK(faults.findChild<QWidget*>("inputsPanel")->grab().save("sensor-faults.png"));
    const auto& board=faults.runtime().board();
    CHECK(!board.circuit(Channel::Pump).contact && board.circuit(Channel::Valve).contact);
    CHECK(board.faults().percent[0]==70 && board.faults().percent[1]==200);
    CHECK(board.circuit(Channel::Pump).engaged && board.circuit(Channel::Valve).engaged);
    CHECK(button("clearFaults")->text().contains("6"));
    button("clearFaults")->click();
    CHECK(board.circuit(Channel::Pump).contact && board.faults().floats[1]==FloatFault::Normal);
    CHECK(board.faults().percent[0]==100 && board.faults().percent[1]==100);
    CHECK(!board.circuit(Channel::Pump).engaged && !board.circuit(Channel::Valve).engaged);
    CHECK(!button("clearFaults")->isEnabled());
  }

  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    pumpomat::MeterSettings cfg;
    cfg.outlet=false;
    rec.word=cfg.encode();
    rec.usableMl=240000;
    rec.timing={2000,1200};
    r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved;return true;});
    r.advance(4200000);
    auto key=[&](Input button){
      r.setInput(button,false);
      r.advance(25000);
      r.setInput(button,true);
      r.advance(25000);
    };
    auto next=[&](unsigned n){while(n--) key(Input::RearmKey);};
    paneltest::highlight(pumpomat::SetupRow::Weekly,[&]{next(1);},[&]{key(Input::PumpKey);});
    key(Input::PumpKey);
    key(Input::PumpKey);
    next(pumpomat::WeekRow::Mode+1); // Manual skips factor and cap.
    key(Input::PumpKey);
    CHECK(lcd.labels[1]=="Enable" && lcd.pixels.save("timed-weekly.png"));
    key(Input::ValveKey);
    CHECK(!rec.weekly.enabled && !rec.timedWeeklyApproved);
    key(Input::PumpKey);
    next(1);
    CHECK(rec.weekly.enabled && rec.timedWeeklyApproved && r.network().weeklyEnabled);
  }
  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord rec;
    r.configureMeters(rec,[&](const MeterRecord& saved){rec=saved;return true;});
    r.advance(4200000);
    auto key=[&](Input button){
      r.setInput(button,false); r.advance(25000);
      r.setInput(button,true); r.advance(25000);
    };
    const auto next=Input::RearmKey,edit=Input::PumpKey,less=Input::ValveKey;
    paneltest::highlight(pumpomat::SetupRow::RainLimit,[&]{key(next);},[&]{key(Input::PumpKey);});
    key(edit);
    CHECK(lcd.pixels.save("rain-limit.png"));
    for (unsigned i=0;i<92;++i) key(edit);
    key(next);
    for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::RainLimit,pumpomat::SetupRow::Save);++i) key(next);
    key(edit);
    paneltest::highlight(pumpomat::SetupRow::OffFlow,[&]{key(next);},[&]{key(edit);});
    CHECK(lcd.pixels.save("protection-settings.png"));
    key(edit);
    for (unsigned i=0;i<6;++i) key(less);
    CHECK(lcd.pixels.save("off-flow.png"));
    key(next);
    key(next);
    key(edit);
    CHECK(rec.protection.rainMinutes==121 && rec.protection.offLitres==1);
    r.resetMcu();
    r.advance(4200000);
    r.network().utc=1736139600;
    r.pulse(Meter::Inlet,660);
    r.advance(100000);
    CHECK(r.network().inletOffFlow);
    key(next);
    key(edit);
    CHECK(lcd.labels[1]=="Clear" && lcd.labels[2].isEmpty() && lcd.pixels.save("off-flow-alert.png"));
    key(next);
    CHECK(!r.network().inletOffFlow && !r.alerts().at(0).active && r.alerts().size()==1);
    r.pulse(Meter::Inlet,659);
    r.advance(25000);
    CHECK(!r.network().inletOffFlow);
    r.pulse(Meter::Inlet,1);
    r.advance(25000);
    CHECK(r.network().inletOffFlow && r.alerts().size()==2);
    key(less); // Setup
    key(less); // Home
    paneltest::highlight(pumpomat::SetupRow::Test,[&]{key(next);},[&]{key(Input::PumpKey);});
    key(edit); // Test
    key(next); // Rearm
    key(edit); // Pump without outlet pulses
    r.advance(5500000);
    CHECK(r.network().outletTrip && r.alerts().size()==3);
    CHECK(homeSnapshot(r)["outletTrip"].toInt()==1 && homeSnapshot(r)["tankPercent"].toInt()==-1);
    key(less); // Leave Test without acknowledging
    key(less); key(less); // System to Setup to Home
    key(next); // Setup
    key(edit); // Alerts, newest first
    const auto middle=Input::RearmKey, forward=Input::PumpKey;
    CHECK(lcd.labels[1]=="Ack" && lcd.labels[2]=="Next");
    key(forward);
    CHECK(lcd.labels[1]=="Clear" && lcd.labels[2]=="Next");
    key(forward);
    CHECK(lcd.labels[1]=="Previous" && lcd.labels[2]=="Next");
    CHECK(lcd.pixels.save("alert-navigation.png"));
    key(middle);
    CHECK(lcd.labels[1]=="Clear");
    key(forward);
    key(forward); // Wrap from oldest to newest
    CHECK(lcd.labels[1]=="Ack" && r.network().outletTrip && r.network().inletOffFlow);
    key(middle); // Ack just the newest trip
    CHECK(!r.network().outletTrip && r.network().inletOffFlow && lcd.labels[1]=="Previous");
    key(middle); // Wrap from newest to oldest
    CHECK(lcd.labels[1]=="Previous");
    key(middle);
    CHECK(lcd.labels[1]=="Clear" && r.network().inletOffFlow);
  }
  {
    QTemporaryDir history;
    CHECK(history.isValid());
    {
      Window first(history.path());
      first.findChild<QPushButton*>("play")->click();
      auto& sim=first.runtime();
      first.findChild<QPushButton*>("loop")->click();
      first.findChild<QSpinBox*>("pulses1")->setValue(2250);
      first.findChild<QPushButton*>("send1")->click();
      first.findChild<QPushButton*>("loop")->click();
      CHECK(sim.alerts().active(pumpomat::Alert::OutletOff));
    }
    Window reopened(history.path());
    reopened.findChild<QPushButton*>("play")->click();
    auto& sim=reopened.runtime();
    reopened.findChild<QPushButton*>("loop")->click();
    CHECK(sim.alerts().size()==1 && !sim.alerts().at(0).active);
    CHECK(sim.alerts().at(0).code==pumpomat::Alert::OutletOff && sim.alerts().at(0).local);
  }
  {
    Panel lcd;
    Runtime r(&lcd);
    MeterRecord stored;
    pumpomat::MeterSettings custom;
    custom.seconds=1;
    custom.inlet=false;
    stored.word=custom.encode();
    stored.screen.brightness=75;
    stored.runLimit=1500;
    stored.et0.mode=pumpomat::Et0Policy::Automatic;
    stored.et0.maximum10=250;
    stored.weather.enabled=1;
    stored.weather.latitude=stored.weather.longitude=0;
    stored.rain.policy.minimum10=0;
    stored.weekly.enabled=1;
    stored.last.day=20094;
    stored.stats.sequence=12;
    stored.debtUl=50000000;
    pumpomat::StatsDelta past;
    past.set(pumpomat::Stat::Manual,25000);
    CHECK(pumpomat::StatsHistory(r.statsStorage()).record(20094,past,{})==pumpomat::StatsResult::Ok);
    const auto beforeReset=r.savedStats().weeks;
    stored.tank={240000,400000,300000};
    stored.lastCalibration.outletPpl=123;
    stored.protection.offLitres=7;
    stored.manualLitres=42;
    stored.rain.creditNm=1000000;
    stored.rain.policy.retentionPermille=1000;
    unsigned attempts=0;
    r.configureMeters(stored,[&](const MeterRecord& data){
      if (++attempts==1) return false;
      stored=data;
      return true;
    });
    r.advance(4200000);
    auto tap=[&](Input key){
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    };
    const auto left=Input::ValveKey, middle=Input::RearmKey, right=Input::PumpKey;
    paneltest::highlight(pumpomat::SetupRow::Test,[&]{tap(middle);},[&]{tap(right);});
    tap(right); tap(middle); tap(right); // Cause a real no-flow trip
    r.advance(1200000);
    CHECK(r.network().outletTrip);
    tap(left); tap(left); tap(left);
    tap(middle);
    paneltest::highlight(pumpomat::SetupRow::Outlet,[&]{tap(middle);},[&]{tap(right);},false);
    tap(right); tap(left); tap(middle); tap(left); // Discard outlet draft before entering System.
    paneltest::highlight(pumpomat::SetupRow::FactoryReset,[&]{tap(middle);},[&]{tap(right);});
    CHECK(lcd.labels[0]=="Back" && lcd.pixels.save("factory-row.png"));
    tap(right);
    CHECK(lcd.labels[1]=="Reset" && lcd.pixels.save("factory-reset.png"));
    tap(right); // Repeating Open does not confirm
    tap(left);
    CHECK(!attempts && lcd.labels[0]=="Back" && r.network().weeklyEnabled);
    tap(right);
    tap(middle);
    CHECK(attempts==1 && r.network().weeklyEnabled && r.network().runLimit==1500);
    CHECK(stored.et0.mode==pumpomat::Et0Policy::Automatic);
    CHECK(r.network().rainCreditMl==140000 && lcd.labels[1]=="Reset");
    tap(middle);
    const pumpomat::MeterSettings defaults;
    CHECK(stored.manualLitres==10);
    CHECK(!(stored.et0!=defaults.et0));
    CHECK(attempts==2 && stored.word==defaults.encode() && !(stored.screen!=defaults.screen));
    CHECK(!(stored.weekly!=defaults.weekly) && !stored.timedWeeklyApproved && !stored.last.day);
    CHECK(!stored.tank.available() && !stored.usableMl && !stored.lastCalibration.outletPpl);
    CHECK(!(stored.timing!=defaults.timing) && !(stored.protection!=defaults.protection));
    CHECK(!stored.rain.creditNm && !(stored.rain.policy!=defaults.rain));
    CHECK(r.network().outletTrip && r.alerts().active(pumpomat::Alert::Outlet));
    CHECK(!r.output(Output::Valve) && !r.output(Output::Pump));
    CHECK(lcd.labels[0]=="Water" && !r.network().weeklyEnabled && r.network().runLimit==1000);
    r.resetMcu();
    r.advance(4200000);
    CHECK(!r.network().weeklyEnabled && r.network().inletEnabled && !r.network().rainCreditMl);
    CHECK(r.network().runLimit==1000 && r.backlight().highTicks==2048);
    CHECK(!stored.debtUl && stored.stats.sequence==12 && r.savedStats().weeks==beforeReset);
  }
  QTemporaryDir settings;
  CHECK(settings.isValid());
  Window w(settings.path());
  QFile defaults(settings.filePath("default.json"));
  auto readDefaults = [&]{
    CHECK(defaults.open(QIODevice::ReadOnly));
    auto bytes = defaults.readAll();
    defaults.close();
    return bytes;
  };
  auto factory = QJsonDocument::fromJson(readDefaults()).object();
  CHECK(factory.size()==15 && factory["initial"].toDouble()==150);
  auto checkLayout = [&] {
    auto lcd = w.findChild<QWidget*>("lcd");
    auto pad = w.findChild<QPushButton*>("key0");
    CHECK(lcd->mapTo(&w, QPoint(0,lcd->height())).y() <= pad->mapTo(&w,QPoint(0,0)).y());
    CHECK(w.rect().contains(pad->mapTo(&w,pad->rect().bottomRight())));
  };
  w.show();
  w.activateWindow();
  QApplication::processEvents();
  auto& sim = w.runtime();
  auto get = [&](const char* name) {
    auto b = w.findChild<QPushButton*>(name);
    CHECK(b);
    return b;
  };
  auto click = [&](const char* name) { QTest::mouseClick(get(name),Qt::LeftButton); };
  auto loops = [&](int n) { while (n--) get("loop")->click(); };
  click("play");
  const auto time = sim.now();
  QTest::qWait(30);
  CHECK(sim.now()==time);
  click("step");
  CHECK(sim.now()==time+1000);
  CHECK(w.frame().pixelColor(0,0) != QColor(Qt::black));
  click("loop");
  CHECK(sim.loops()==1 && sim.output(Output::Led));
  CHECK(w.frame().pixelColor(146,12)==QColor(Qt::green));
  CHECK(sim.network().tankPercent==-1);
  CHECK(w.frame().save("sprinkl-unknown.png"));
  CHECK(w.frame().pixelColor(20,67).blue()>100);
  CHECK(w.frame().pixelColor(56,35)==QColor(Qt::black));
  loops(51);
  w.resize(1050,905);
  QApplication::processEvents();
  checkLayout();
  CHECK(w.grab().save("controller.png"));
  auto tabs = w.findChild<QTabWidget*>("views");
  tabs->setCurrentIndex(2);
  click("preset20");
  loops(2);
  CHECK(sim.board().logicOk() && !sim.board().fieldOk() && sim.loops()>50);
  CHECK(w.findChild<QLabel*>("rail1")->text()=="5.00 V");
  QApplication::processEvents();
  CHECK(w.frame().pixelColor(146,9)==QColor(Qt::red));
  CHECK(w.frame().save("sprinkl-error.png"));
  CHECK(w.grab().save("power.png"));
  click("preset24");
  loops(52);
  tabs->setCurrentIndex(0);
  auto pressKey = [&](const char* name) {
    QTest::mousePress(get(name),Qt::LeftButton);
    loops(21);
    QTest::mouseRelease(get(name),Qt::LeftButton);
    loops(21);
  };
  CHECK(get("key0")->text().startsWith("Water"));
  CHECK(get("key1")->text().startsWith("Setup"));
  CHECK(get("key2")->text().startsWith("Stats."));
  pressKey("key2");
  CHECK(!sim.network().testing && get("key0")->text().startsWith("Home"));
  CHECK(w.frame().save("stats-day.png"));
  pressKey("key0");
  auto logLed=w.findChild<QCheckBox*>("logLed");
  CHECK(logLed && !logLed->isChecked());
  tabs->setCurrentIndex(3);
  click("waterMode");
  pressKey("key0");
  pressKey("key1");
  CHECK(get("key0")->text().startsWith("Cancel") && get("key1")->text().startsWith("Edit"));
  CHECK(get("key2")->text().startsWith("Start") && !sim.output(Output::Pump));
  CHECK(w.frame().save("review-keys.png"));
  QApplication::processEvents();
  CHECK(w.grab().save("manual-review.png"));
  pressKey("key2");
  CHECK(get("key1")->text().startsWith("STOP") && sim.output(Output::Pump));
  CHECK(get("key0")->text().startsWith("Home"));
  loops(5266);
  pressKey("key0");
  CHECK(get("key0")->text().startsWith("Water") && sim.output(Output::Pump));
  CHECK(w.frame().save("watering-home.png"));
  pressKey("key0");
  CHECK(get("key0")->text().startsWith("Home") && sim.output(Output::Pump));
  CHECK(w.frame().save("watering-job.png"));
  CHECK(sim.water()->state().pumped>4 && sim.water()->state().pumped<4.1);
  CHECK(sim.water()->state().supplied==0);
  QApplication::processEvents();
  CHECK(w.grab().save("manual-progress.png"));
  pressKey("key1");
  CHECK(!sim.output(Output::Pump));
  loops(1010);
  CHECK(get("key1")->text().startsWith("Home"));
  QApplication::processEvents();
  CHECK(w.grab().save("manual-result.png"));
  click("waterMode");
  tabs->setCurrentIndex(0);
  pressKey("key1");
  pressKey("key1");
  CHECK(get("key2")->text().startsWith("Open"));
  pressKey("key2");
  CHECK(get("key0")->text().startsWith("Back"));
  CHECK(w.grab().save("alerts.png"));
  pressKey("key0");
  auto nextSetting=[&]{pressKey("key1");};
  auto openSetting=[&]{pressKey("key2");};
  auto backSetting=[&]{pressKey("key0");};
  auto highlight=[&](unsigned row){paneltest::highlight(row,nextSetting,openSetting);};
  paneltest::highlight(pumpomat::SetupRow::Weekly,nextSetting,openSetting,false);
  CHECK(w.frame().save("setup-weekly.png"));
  openSetting();
  CHECK(get("key0")->text().startsWith("Back") && !sim.network().testing);
  CHECK(get("key2")->text().startsWith("Change"));
  backSetting(); backSetting(); backSetting();
  highlight(pumpomat::SetupRow::Outlet);
  CHECK(get("key0")->text().startsWith("Back"));
  openSetting(); backSetting();
  CHECK(get("key1")->text().startsWith("Discard"));
  backSetting(); openSetting(); backSetting();
  CHECK(get("key0")->text().startsWith("Home"));
  openSetting(); // Tank & flow meters again
  for (int i=0;i<3;++i) nextSetting();
  openSetting(); backSetting(); openSetting(); // Save outlet off.
  highlight(pumpomat::SetupRow::Rain);
  openSetting();
  CHECK(get("key2")->text().startsWith("+1 s"));
  openSetting();
  CHECK(w.grab().save("rain-timeout.png"));
  nextSetting(); backSetting(); nextSetting(); backSetting(); // Discard
  highlight(pumpomat::SetupRow::Outlet);
  openSetting(); backSetting(); openSetting(); // Restore outlet
  highlight(pumpomat::SetupRow::Delay);
  CHECK(get("key2")->text().startsWith("+1 s"));
  CHECK(w.grab().save("meter-settings.png"));
  backSetting(); backSetting(); backSetting();
  highlight(pumpomat::SetupRow::Rain);
  openSetting();
  CHECK(get("key2")->text().startsWith("+1 L"));
  openSetting();
  CHECK(w.grab().save("rain-volume.png"));
  nextSetting(); backSetting(); nextSetting(); backSetting();
  highlight(pumpomat::SetupRow::Wizard);
  CHECK(get("key2")->text().startsWith("Open"));
  CHECK(w.frame().save("calibration-menu.png"));
  openSetting();
  CHECK(get("key2")->text().startsWith("Start"));
  CHECK(w.grab().save("calibration.png"));
  backSetting(); backSetting(); backSetting();
  for (auto row:{pumpomat::SetupRow::Wifi,pumpomat::SetupRow::Weather}) {
    highlight(row);
    CHECK(get("key2")->text().startsWith("Open"));
    backSetting(); backSetting();
  }
  highlight(pumpomat::SetupRow::Test);
  CHECK(get("key2")->text().startsWith("Open"));
  openSetting();
  CHECK(get("key1")->text().startsWith("Rearm"));
  QTest::keyPress(&w,Qt::Key_R);
  CHECK(!sim.input(Input::RearmKey));
  loops(21);
  QTest::keyRelease(&w,Qt::Key_R);
  loops(21);
  QTest::mousePress(get("key2"),Qt::LeftButton);
  CHECK(!sim.input(Input::PumpKey));
  loops(21);
  CHECK(sim.output(Output::Pump));
  QTest::mouseRelease(get("key2"),Qt::LeftButton);
  CHECK(sim.input(Input::PumpKey));
  loops(21);
  CHECK(get("key1")->text().startsWith("Home"));
  pressKey("key1");
  CHECK(get("key2")->text().startsWith("Dev.Mode") && sim.output(Output::Pump));
  CHECK(w.frame().save("test-home.png"));
  pressKey("key2");
  CHECK(get("key2")->text().startsWith("Pump") && sim.output(Output::Pump));
  tabs->setCurrentIndex(1);
  QApplication::processEvents();
  CHECK(w.findChild<QLabel*>("state0_7")->text()=="Closed");
  click("freeze");
  CHECK(sim.frozen() && !get("loop")->isEnabled());
  tabs->setCurrentIndex(0);
  click("contact0");
  CHECK(!sim.board().circuit(Channel::Pump).coil);
  CHECK(sim.board().circuit(Channel::Pump).armed);
  click("step");
  CHECK(!sim.board().circuit(Channel::Pump).armed && sim.output(Output::Pump));
  tabs->setCurrentIndex(1);
  QApplication::processEvents();
  for (int i=0;i<4;++i) click("step");
  CHECK(w.findChild<QLabel*>("state0_7")->text()=="Open");
  CHECK(w.grab().save("hardware.png"));
  click("freeze");
  tabs->setCurrentIndex(0);
  loops(2);
  CHECK(!sim.output(Output::Pump));
  click("contact2");
  loops(1);
  CHECK(!sim.input(Input::FieldOk));
  click("send0");
  CHECK(sim.count(Meter::Inlet)==0); // Unpowered sensor.
  click("contact2");
  click("send0");
  CHECK(sim.count(Meter::Inlet)==10);
  click("contact2");
  QTest::keyPress(&w,Qt::Key_V);
  QTest::keyPress(&w,Qt::Key_P);
  CHECK(!sim.input(Input::ValveKey) && !sim.input(Input::PumpKey));
  QTest::keyRelease(&w,Qt::Key_P);
  QTest::keyRelease(&w,Qt::Key_V);
  w.resize(900,710);
  QApplication::processEvents();
  checkLayout();
  CHECK(w.grab().save("compact.png"));
  tabs->setCurrentIndex(1);
  click("logic");
  CHECK(!sim.board().logicOk() && !get("reset")->isEnabled());
  CHECK(!sim.output(Output::Led));
  click("step");
  CHECK(sim.loops()==0);
  click("logic");
  CHECK(sim.board().logicOk() && get("reset")->isEnabled());
  tabs->setCurrentIndex(2);
  QApplication::processEvents();
  checkLayout();
  CHECK(w.grab().save("power-small.png"));
  QTimer::singleShot(0,[&w]{
    w.findChild<QDoubleSpinBox*>("band0_0")->setValue(8.5);
    w.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
  });
  click("thresholds");
  CHECK(sim.board().thresholds().converter.minimum==8500);
  click("preset0");
  CHECK(!sim.board().logicOk() && !get("reset")->isEnabled());
  auto usb = w.findChild<QCheckBox*>("usb");
  usb->click();
  CHECK(sim.board().logicOk() && !sim.board().supply().converter);
  usb->click();
  click("preset24");
  CHECK(sim.board().logicOk());
  w.findChild<QSpinBox*>("duration")->setValue(1);
  click("dip");
  CHECK(sim.board().supply().inputMv==19000);
  click("step");
  CHECK(sim.board().supply().inputMv==24000);
  click("ramp");
  click("step");
  CHECK(sim.board().supply().inputMv==19000);
  click("preset24");
  click("power");
  CHECK(sim.now()==0 && !sim.output(Output::Led));
  CHECK(!get("step")->isEnabled() && !get("send0")->isEnabled());
  CHECK(w.frame().pixelColor(146,12)==QColor(Qt::black));
  click("power");
  CHECK(!sim.input(Input::FieldOk));
  CHECK(sim.board().thresholds().converter.minimum==8500);
  auto speed = w.findChild<QComboBox*>("speed");
  speed->setCurrentIndex(3);
  QTest::qWait(80);
  CHECK(sim.now()>0);
  click("reset");
  CHECK(sim.millis()==0 && sim.count(Meter::Inlet)==0);
  click("play");
  tabs->setCurrentIndex(3);
  click("waterMode");
  CHECK(sim.water() && !get("contact0")->isEnabled() && !get("send1")->isEnabled());
  click("rain1");
  CHECK(sim.water()->state().rain==5);
  click("rain2");
  CHECK(sim.water()->state().rain==80);
  click("step");
  CHECK(sim.water()->state().volume>150);
  QTimer::singleShot(0,[&w]{
    auto dlg = QApplication::activeModalWidget();
    dlg->findChild<QDoubleSpinBox*>("initial")->setValue(300);
    dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
  });
  click("waterConfig");
  click("step");
  CHECK(sim.water()->state().overflow>0);
  CHECK(w.grab().save("water-small.png"));
  tabs->setCurrentIndex(0);
  click("contact2"); // Restore the field link.
  CHECK(sim.board().fieldOk());
  click("loop"); // Finish startup.
  loops(51);
  paneltest::highlight(pumpomat::SetupRow::Test,[&]{pressKey("key1");},[&]{pressKey("key2");});
  for (auto key : {"key2","key1","key2"}) {
    QTest::mousePress(get(key),Qt::LeftButton);
    loops(21);
    QTest::mouseRelease(get(key),Qt::LeftButton);
    loops(21);
  }
  CHECK(sim.board().circuit(Channel::Pump).armed);
  CHECK(sim.output(Output::Pump));
  tabs->setCurrentIndex(3);
  w.resize(1050,905);
  speed->setCurrentIndex(4);
  click("play");
  for (int i=0;i<100 && sim.water()->state().pumped<=1;++i) QTest::qWait(20);
  CHECK(sim.water()->state().pumped>1);
  click("play");
  CHECK(sim.water()->state().spill==30);
  CHECK(w.grab().save("water.png"));
  const auto paused = sim.now();
  auto verifyOverview = [&](int width, int height, const char* filename) {
    w.resize(width,height);
    QApplication::processEvents();
    checkLayout();
    CHECK(w.width()==width);
    QList<QRect> occupied;
    for (const char* id : {"unit","inputsPanel","hardwarePanel","waterPanel","powerPanel"}) {
      if (QString(id)=="powerPanel" && width<1720) continue;
      auto pane = w.findChild<QWidget*>(id);
      CHECK(pane && pane->isVisible());
      const QRect area(pane->mapTo(&w,QPoint(0,0)),pane->size());
      CHECK(w.rect().contains(area));
      for (auto other : occupied) CHECK(!area.intersects(other));
      occupied.append(area);
    }
    CHECK(sim.now()==paused && sim.water()->state().spill==30);
    CHECK(w.grab().save(filename));
  };
  verifyOverview(1880,945,"overview.png");
  // Emulate both Windows editor palettes without changing the system theme.
  for (auto base : {Qt::white, Qt::black}) {
    auto palette = app.palette();
    palette.setColor(QPalette::Window,base);
    palette.setColor(QPalette::Base,base);
    palette.setColor(QPalette::Text,base==Qt::white ? Qt::black : Qt::white);
    app.setPalette(palette);
    QApplication::processEvents();
    QTimer::singleShot(0,[base]{
      auto dlg = QApplication::activeModalWidget();
      CHECK(dlg && dlg->palette().color(QPalette::Window)==QColor("#ebf0f3"));
      auto labels = dlg->findChildren<QLabel*>();
      CHECK(!labels.isEmpty());
      for (auto label : labels)
        CHECK(label->palette().color(QPalette::WindowText)==QColor("#203544"));
      if (base==Qt::black) CHECK(dlg->grab().save("tank-parameters-dark.png"));
      dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
    });
    click("waterConfig");
    for (auto id : {"target","rainRate","voltage"}) {
      auto box = w.findChild<QDoubleSpinBox*>(id);
      CHECK(box && box->isVisible());
      auto editor = box->findChild<QLineEdit*>();
      CHECK(editor && editor->palette().color(QPalette::Base)==Qt::white);
      CHECK(editor->palette().color(QPalette::Text)==QColor("#203544"));
    }
  }
  CHECK(w.grab().save("overview-dark.png"));
  verifyOverview(1366,710,"overview-laptop.png");
  verifyOverview(1280,720,"overview-1280.png");
  verifyOverview(1256,690,"overview-small.png");
  w.resize(950,730);
  QApplication::processEvents();
  CHECK(tabs->isVisible() && tabs->count()==4);
  tabs->setCurrentIndex(3);
  auto saved = readDefaults();
  // Save a distinct scenario, cancel the edits, then load it as a preview.
  const auto scenario = settings.filePath("storm.json");
  for (bool save : {true,false}) {
    QTimer::singleShot(0,[&,save]{
      auto dlg = QApplication::activeModalWidget();
      auto initial = dlg->findChild<QDoubleSpinBox*>("initial");
      auto rate = dlg->findChild<QDoubleSpinBox*>("scenarioRain");
      CHECK(initial->value()==300 && rate->value()==80);
      if (save) { initial->setValue(290); rate->setValue(95.5); }
      QTimer::singleShot(0,[&]{
        auto picker = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
        CHECK(picker);
        picker->selectFile(scenario);
        static_cast<QDialog*>(picker)->accept();
      });
      auto actions = dlg->findChild<QDialogButtonBox*>();
      for (auto button : actions->buttons())
        if (button->text()==(save ? "Save JSON":"Load JSON")) button->click();
      CHECK(initial->value()==290 && rate->value()==95.5);
      actions->button(QDialogButtonBox::Cancel)->click();
    });
    click("waterConfig");
    CHECK(QFile::exists(scenario) && readDefaults()==saved);
  }
  {
    Window reopened(settings.path());
    CHECK(!reopened.runtime().water());
    reopened.findChild<QPushButton*>("waterMode")->click();
    CHECK(reopened.runtime().water()->state().volume==300);
    CHECK(reopened.runtime().water()->state().rain==80);
    QTimer::singleShot(0,[]{
      auto dlg = QApplication::activeModalWidget();
      dlg->findChild<QDoubleSpinBox*>("initial")->setValue(10);
      dlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel)->click();
    });
    reopened.findChild<QPushButton*>("waterConfig")->click();
    CHECK(readDefaults()==saved);
  }
  click("rain0");
  CHECK(sim.water()->state().rain==0);
  CHECK(QJsonDocument::fromJson(readDefaults()).object()["rainRate"].toDouble(-1)==0);
  click("waterMode");
  CHECK(!sim.water() && get("contact0")->isEnabled());
  click("clear");
  CHECK(w.findChild<QPlainTextEdit*>("trace")->toPlainText().isEmpty());
  auto replaceDefaults = [&](const QByteArray& bytes){
    CHECK(defaults.open(QIODevice::WriteOnly));
    CHECK(defaults.write(bytes)==bytes.size());
    defaults.close();
  };
  factory.remove("rainRate");
  factory.insert("pump",62.5);
  replaceDefaults(QJsonDocument(factory).toJson());
  {
    Window legacy(settings.path());
    legacy.findChild<QPushButton*>("waterMode")->click();
    CHECK(legacy.runtime().water()->config().pump==62.5);
    CHECK(legacy.runtime().water()->state().rain==0);
  }
  factory.insert("initial",400);
  auto invalid = QJsonDocument(factory).toJson();
  replaceDefaults(invalid);
  Window fallback(settings.path());
  fallback.findChild<QPushButton*>("waterMode")->click();
  fallback.findChild<QPushButton*>("rain2")->click();
  CHECK(fallback.runtime().water()->config().pump==50);
  CHECK(readDefaults()==invalid);

  // A timing-only run needs a saved volume and shows the pump warning before Start.
  for (unsigned volume : {0u,5000u}) {
    Panel lcd;
    Runtime r(&lcd);
    pumpomat::MeterSettings cfg;
    cfg.inlet=cfg.outlet=false;
    MeterRecord record{cfg.encode(),{}};
    record.usableMl=volume;
    r.configureMeters(record);
    WaterConfig tank;
    tank.initial=31;
    tank.high=35;
    tank.hysteresis=0.5;
    tank.pump=tank.inlet=120;
    r.startWater(tank);
    r.advance(4100000);
    auto key=[&](Input pin) {
      r.setInput(pin,false); r.advance(25000);
      r.setInput(pin,true); r.advance(25000);
    };
    key(Input::RearmKey);
    paneltest::highlight(pumpomat::SetupRow::Wizard,[&]{key(Input::RearmKey);},[&]{key(Input::PumpKey);},false);
    key(Input::PumpKey);
    CHECK(lcd.labels[2]==(volume ? "Start" : ""));
    CHECK(lcd.pixels.save(volume ? "timed-preview.png" : "missing-tank.png"));
    key(Input::PumpKey);
    CHECK(r.network().calibrating==bool(volume));
    r.advance(13000000);
    CHECK(!r.output(Output::Valve) && !r.output(Output::Pump));
    if (volume) CHECK(lcd.labels[2]=="Save" && lcd.pixels.save("timed-review.png"));
    else CHECK(!r.water()->state().pumped && !r.water()->state().supplied);
  }

  // Calibrate a short float span, close the program and read it back.
  factory.insert("initial",31);
  factory.insert("high",35);
  factory.insert("hysteresis",0.5);
  factory.insert("pump",120);
  factory.insert("inlet",120);
  replaceDefaults(QJsonDocument(factory).toJson());
  for (bool reopen : {false,true}) {
    Window controller(settings.path());
    auto button=[&](const char* name){ return controller.findChild<QPushButton*>(name); };
    button("play")->click();
    auto stepController=[&](int n){ while (n--) button("loop")->click(); };
    auto tap=[&](const char* name){
      QTest::mousePress(button(name),Qt::LeftButton);
      stepController(21);
      QTest::mouseRelease(button(name),Qt::LeftButton);
      stepController(21);
    };
    stepController(55);
    button("waterMode")->click();
    tap("key1");
    paneltest::highlight(pumpomat::SetupRow::ClearRain,[&]{tap("key1");},[&]{tap("key2");},false);
    if (reopen) {
      tap("key2");
      CHECK(button("key1")->text().startsWith("Clear"));
      CHECK(controller.frame().save("clear-rain.png"));
      tap("key0");
      CHECK(!controller.runtime().network().rainCreditMl);
    }
    tap("key0"); tap("key0");
    auto selectSetting=[&](unsigned row){paneltest::highlight(row,[&]{tap("key1");},[&]{tap("key2");});};
    selectSetting(pumpomat::SetupRow::Wizard);
    tap("key2");
    if (reopen) {
      CHECK(button("key1")->text().startsWith("Last"));
      tap("key1");
      CHECK(controller.frame().save("tank-history.png"));
      tap("key0"); // Back to wizard
      tap("key0"); // Setup
      auto scroll=[&](unsigned from,unsigned to) {
        for (unsigned i=0;i<paneltest::moves(from,to);++i) tap("key1");
      };
      scroll(pumpomat::SetupRow::Wizard,pumpomat::SetupRow::Usable);
      CHECK(controller.frame().save("usable-tank.png"));
      tap("key2");
      CHECK(button("key2")->text().startsWith("+1 L"));
      tap("key2");
      CHECK(controller.frame().save("usable-editor.png"));
      tap("key1");
      scroll(pumpomat::SetupRow::Usable,pumpomat::SetupRow::Fill);
      tap("key2");
      CHECK(button("key2")->text().startsWith("+1 ms"));
      tap("key2");
      tap("key1");
      tap("key1");
      tap("key2"); // Drain timing
      tap("key0");
      CHECK(controller.frame().save("timing-editor.png"));
      tap("key1");
      tap("key1");
      tap("key2"); // Protection
      tap("key1");
      tap("key2"); // Timeout factor
      CHECK(button("key2")->text().startsWith("+5%"));
      tap("key2");
      CHECK(controller.frame().save("timeout-factor.png"));
      tap("key1"); tap("key1");
      for (int i=0;i<2;++i) {
        CHECK(!button("key2")->text().contains("Edit"));
        tap("key2"); // Calculated rows cannot be edited
        CHECK(button("key1")->text().startsWith("Next"));
        if (!i) tap("key1");
      }
      CHECK(controller.frame().save("timing-settings.png"));
      auto increment=[&](const char* label) {
        tap("key2");
        CHECK(button("key2")->text().startsWith(label));
        tap("key2"); tap("key1"); tap("key1");
      };
      tap("key1");
      increment("+1 L"); // Off flow
      CHECK(button("key2")->text().startsWith("Save"));
      tap("key2");
      tap("key1"); // Protection saved. Commit the remaining tank draft.
      CHECK(button("key2")->text().startsWith("Save"));
      tap("key2");
      selectSetting(pumpomat::SetupRow::Retention);
      CHECK(!controller.runtime().network().rainCreditMl);
      for (auto label:{"+1%","+1 day","+0.1","+1 m2"}) increment(label);
      CHECK(controller.frame().save("rain-settings.png"));
      tap("key1"); // Rain pump limit
      increment("+1 min");
      tap("key1"); tap("key2"); // Skip Clear and save
      selectSetting(pumpomat::SetupRow::WaterArea);
      increment("+1 m2");
      increment("+0.2");
      scroll(pumpomat::SetupRow::Limit,pumpomat::SetupRow::Save);
      CHECK(button("key2")->text().startsWith("Save"));
      tap("key2");
      QSettings ini(settings.filePath("firmware.ini"),QSettings::IniFormat);
      const auto ml=ini.value("tank/usableMl").toUInt();
      CHECK(ml && ini.value("tank/activeMl").toUInt()==((ml+500)/1000+1)*1000);
      CHECK(ini.value("tank/timeoutFactor").toUInt()==155);
      CHECK(ini.value("protection/rainMinutes").toUInt()==31);
      CHECK(ini.value("protection/offLitres").toUInt()==6);
      CHECK(ini.value("rain/collectArea10").toUInt()==310);
      CHECK(ini.value("rain/waterArea10").toUInt()==1410);
      CHECK(ini.value("rain/retentionPermille").toUInt()==860);
      CHECK(ini.value("rain/memoryDays").toUInt()==8);
      CHECK(ini.value("rain/minimum10").toUInt()==22);
      CHECK(ini.value("rain/cap10").toUInt()==301);
      CHECK(ini.value("tank/fillMsPerL").toUInt()==1+(ini.value("tank/fillMs").toUInt()*1000+ml/2)/ml);
      CHECK(ini.value("tank/drainMsPerL").toUInt()+1==(ini.value("tank/drainMs").toUInt()*1000+ml/2)/ml);
      tap("key1"); // Setup
      paneltest::highlight(pumpomat::SetupRow::Outlet,[&]{tap("key1");},[&]{tap("key2");},false);
      tap("key2"); // Outlet off
      for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Outlet,pumpomat::SetupRow::Save);++i) tap("key1");
      tap("key2");
      CHECK(controller.frame().save("timing-home.png"));
      tap("key0"); tap("key1");
      CHECK(controller.frame().save("timing-warning.png"));
      CHECK(!controller.runtime().output(Output::Pump));
      CHECK(button("key2")->text().startsWith("Start"));
      tap("key1"); tap("key2"); tap("key1"); // Edit, add a litre and review.
      ini.sync();
      CHECK(ini.value("watering/manualLitres").toUInt()==11);
    } else {
      tap("key2");
      stepController(13000);
      CHECK(button("key0")->text().startsWith("Discard"));
      CHECK(controller.frame().save("tank-review.png"));
      tap("key2");
      QSettings ini(settings.filePath("firmware.ini"),QSettings::IniFormat);
      CHECK(ini.value("tank/usableMl").toUInt()>=5000);
      CHECK(ini.value("tank/usableMl").toUInt()==ini.value("tank/activeMl").toUInt());
      CHECK(ini.value("tank/lastOutletPpl").toUInt()>0);
      CHECK(ini.value("tank/fillMs").toUInt()>2000);
      CHECK(ini.value("tank/drainMs").toUInt()>2000);
      // The next window must load this balance and preserve it through edits.
      ini.remove("rain"); // Simulate a pre-upgrade balance in microlitres.
      ini.setValue("rain/creditUl",15000000);
      ini.sync();
    }
  }
  Window timed(settings.path());
  timed.findChild<QPushButton*>("play")->click();
  timed.findChild<QPushButton*>("loop")->click();
  QSettings persisted(settings.filePath("firmware.ini"),QSettings::IniFormat);
  CHECK(timed.runtime().savedMeters().manualLitres==11);
  CHECK(!timed.runtime().network().outletEnabled && timed.runtime().network().inletEnabled);
  const auto savedDepth=persisted.value("rain/creditNm").toULongLong();
  CHECK(!savedDepth);
  CHECK(timed.runtime().network().rainCreditMl==(savedDepth*141)/1000);
  CHECK(timed.runtime().network().drainMsPerL==persisted.value("tank/drainMsPerL").toUInt());
  CHECK(persisted.value("tank/timeoutFactor").toUInt()==155);
}
