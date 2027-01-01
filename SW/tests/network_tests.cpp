#include "SetupKeys.h"
#include "NetworkHost.h"
#include "PumpoMat.h"
#include "OpenMeteo.h"
#include <QJsonArray>
#include <QTcpSocket>
#include "Window.h"
#include <QTemporaryDir>
#include <QSettings>
#include <QAction>
#include <QMenu>
#include <QMessageBox>
#include <QComboBox>
#include <QAbstractItemView>
#include <QFontDatabase>
#include <QPushButton>
#include <QSslSocket>
#include <QApplication>
#include <QCheckBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QLabel>
#include <QTabWidget>
#include <QNetworkDatagram>
#include <QNetworkReply>
#include <QSpinBox>
#include <QTest>
#include <QTimer>
#include <QtEndian>
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #expr); \
  std::exit(1); \
} } while (false)

static void checkDropdown(QWidget* parent,const char* id) {
  auto box=parent->findChild<QComboBox*>(id);
  CHECK(box && box->isEnabled() && box->count()>=2);
  auto name=QString::fromLatin1(id);
  CHECK(box->grab().save(name+"-field.png"));
  box->showPopup();
  QApplication::processEvents();
  auto view=box->view();
  const auto palette=view->palette();
  CHECK(palette.base().color().lightness()>220 && palette.text().color().lightness()<100);
  CHECK(palette.highlight().color().lightness()<115 && palette.highlightedText().color().lightness()>230);
  CHECK(view->grab().save(name+"-list.png"));
  box->hidePopup();
}

static void weatherLoopback() {
  using namespace sil;
  constexpr int64_t hour=1736139600;
  QTcpServer server;
  CHECK(server.listen(QHostAddress::LocalHost,0));
  OpenMeteo client(nullptr,server.serverPort(),3000);
  Runtime r;
  MeterRecord rec;
  rec.weather.enabled=1;
  rec.weather.latitude=rec.weather.longitude=0;
  rec.weather.locate();
  r.configureMeters(rec);
  r.setClock(hour-60,true);
  r.forecast.useLive();
  r.advance(4200000);
  auto request=[&](const char* location) {
    client.poll(r);
    CHECK(QTest::qWaitFor([&]{return server.hasPendingConnections();},2000));
    auto socket=server.nextPendingConnection();
    QByteArray data;
    CHECK(QTest::qWaitFor([&]{data+=socket->readAll(); return data.contains("\r\n\r\n");},2000));
    CHECK(data.startsWith("GET /v1/forecast?") && data.contains(location));
    CHECK(data.contains("forecast_hours=104") && data.contains("timeformat=unixtime") && data.contains("timezone=auto"));
    return socket;
  };
  auto respond=[&](QTcpSocket* socket,int depth) {
    QJsonArray times,rain,zeros,pop;
    for (int i=0;i<104;++i) {
      times.append(qint64(hour+(i-1)*3600));
      rain.append(i==2 ? depth : 0);
      zeros.append(0);
      pop.append(80);
    }
    const QJsonObject units{{"time","unixtime"},{"rain","mm"},{"showers","mm"},{"precipitation_probability","%"}};
    const QJsonObject data{{"time",times},{"rain",rain},{"showers",zeros},{"precipitation_probability",pop}};
    const auto body=QJsonDocument(QJsonObject{{"latitude",depth==7 ? 0 : 1},{"longitude",0},
      {"utc_offset_seconds",20700},{"timezone","Asia/Kathmandu"},{"hourly_units",units},{"hourly",data}}).toJson(QJsonDocument::Compact);
    socket->write("HTTP/1.1 200 OK\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
    socket->disconnectFromHost();
  };
  auto first=request("latitude=0.000000");
  const auto old=r.forecast.ticket();
  // Save a new location while the first connection is still open.
  auto tap=[&](Input key,unsigned count=1) {
    while (count--) {
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); r.advance(25000);
    }
  };
  const auto next=Input::RearmKey,edit=Input::PumpKey;
  paneltest::highlight(pumpomat::SetupRow::Weather,[&]{tap(next);},[&]{tap(edit);}); tap(edit);
  tap(next); tap(edit); tap(next,3); tap(edit); tap(next,17);
  tap(next,pumpomat::WeatherRow::Save-pumpomat::WeatherRow::Location); tap(edit);
  CHECK(r.savedMeters().weather.latitude==1000000 && r.forecast.ticket()!=old);
  respond(first,7);
  QTest::qWait(30);
  auto second=request("latitude=1.000000");
  CHECK(!r.forecast.successes && r.forecast.rainUm==-1);
  respond(second,2);
  CHECK(QTest::qWaitFor([&]{
    client.poll(r); r.advance(10000);
    return r.forecast.successes==1;
  },2000));
  CHECK(r.forecast.rainUm==2000 && r.network().offsetMinutes()==345);
  r.forecast.configure({});
  r.advance(10000);
  CHECK(!r.forecast.live() && r.forecast.rainUm==0);
  // Upgrade a disabled Web 10.2 record with a pending lookup.
  Runtime zone;
  rec.weather.enabled=0;
  strcpy(rec.weather.zone,"Asia/Kathmandu");
  zone.configureMeters(rec);
  zone.setClock(hour,true);
  zone.forecast.useLive();
  zone.advance(4200000);
  zone.forecast.request();
  zone.advance(50000);
  client.poll(zone);
  CHECK(!zone.forecast.ticket() && !zone.forecast.requests && !server.hasPendingConnections());
  CHECK(zone.network().offsetMinutes()==345);
  CHECK(!zone.scheduleController()->forecastSettings().weather.automatic());
}

// Explicit operator smoke test only. CI uses the loopback service above.
// A temporary profile prevents reading or sending any saved user location.
static int liveWeatherSmoke() {
  QTemporaryDir dir;
  CHECK(dir.isValid());
  QSettings settings(dir.filePath("firmware.ini"),QSettings::IniFormat);
  settings.setValue("weather/enabled",1);
  settings.setValue("weather/hours",48);
  settings.setValue("weather/minimumPop",30);
  settings.setValue("weather/latitudeE6",52520000); // Berlin example
  settings.setValue("weather/longitudeE6",13410000);
  settings.setValue("et0/version",1);
  settings.setValue("et0/mode",1);
  settings.setValue("et0/factorPercent",80);
  settings.setValue("et0/maximum10",200);
  settings.sync();
  {
    Window first(dir.path());
    first.findChild<QPushButton*>("openForecast")->click();
    first.findChild<QComboBox*>("forecastSource")->setCurrentIndex(1);
    first.findChild<QComboBox*>("forecastLink")->setCurrentIndex(1);
    QTimer::singleShot(0,[]{
      auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      CHECK(box);
      auto allow=box->findChild<QPushButton*>("allowForecast");
      CHECK(allow);
      allow->click();
    });
    first.findChild<QPushButton*>("applyForecast")->click();
    CHECK(first.runtime().forecast.live());
  }
  // No dialog or Apply on the second launch. Use only the public example.
  Window window(dir.path());
  CHECK(!window.findChild<QDialog*>("forecastDialog"));
  const auto& source=window.runtime().forecast;
  CHECK(QTest::qWaitFor([&]{return source.successes || source.failures;},18000));
  std::printf("Open-Meteo smoke test: %s\n",source.ui.state);
  CHECK(source.successes==1 && source.rainUm>=0 && source.updated>0);
  CHECK(QTest::qWaitFor([&]{return source.liveWeek().days[6].day!=0;},18000));
  CHECK(source.et0Requests==1);
  std::printf("Open-Meteo ET0 smoke test: seven completed local days\n");
  return 0;
}

static void waterReviews() {
  using namespace sil;
  Runtime sim;
  sim.advance(4100000);
  WaterReview review;
  QByteArray body;
  qint64 now=123;
  auto send=[&](const QByteArray& action,const QByteArray& id=QByteArray()){
    body.clear();
    return review.post(sim.network(),action,id,sim.bootId(),now,body);
  };
  auto prepare=[&](const QByteArray& path="review/metered/10"){
    CHECK(send(path)==200);
    const auto id=QJsonDocument::fromJson(body).object()["id"].toString().toLatin1();
    CHECK(!id.isEmpty() && sim.network().pending==pumpomat::Command::None);
    return id;
  };
  for (auto path:{"review/metered/0","review/metered/1001","review/metered/-1",
                  "review/metered/1.2","review/metered/01","review/pump/on"})
    CHECK(send(path)==400);
  CHECK(send("review/timed/10")==409);
  auto id=prepare();
  now+=30000;
  CHECK(send("start",id)==409);
  id=prepare();
  CHECK(send("cancel",id)==200 && send("start",id)==409);
  id=prepare();
  const auto later=prepare();
  CHECK(send("start",id)==409 && send("start",later)==202);
  CHECK(send("start",later)==409 && send("stop")==202);
  sim.advance(20000);
  CHECK(!sim.network().manualBusy && !sim.output(Output::Pump));
  id=prepare();
  // The TFT wins a race with an outstanding review, even after returning Home.
  auto tap=[&](Input pin){
    sim.setInput(pin,false); sim.advance(25000);
    sim.setInput(pin,true); sim.advance(25000);
  };
  tap(Input::ValveKey);
  tap(Input::PumpKey);
  tap(Input::RearmKey);
  tap(Input::PumpKey);
  CHECK(sim.network().manualBusy && send("start",id)==409);
  CHECK(send("stop")==202);
  sim.advance(17000000);
  id=prepare();
  sim.resetMcu();
  sim.advance(4100000);
  CHECK(send("start",id)==409 && !sim.output(Output::Pump));
  sim.setInput(Input::LowOk,false);
  sim.advance(500000);
  id=prepare();
  CHECK(send("start",id)==202);
  sim.advance(150000);
  CHECK(sim.output(Output::Valve) && !sim.output(Output::Pump));
  sim.setInput(Input::FieldOk,false);
  sim.advance(1200000);
  CHECK(!sim.output(Output::Valve) && !sim.network().manualBusy && send("start",id)==409);
  sim.reset();
  pumpomat::MeterSettings meters;
  meters.outlet=false;
  sim.configureMeters(MeterRecord{meters.encode(),{}, {2000,3000}});
  sim.advance(4100000);
  CHECK(sim.network().manualMax()==600);
  CHECK(send("review/metered/10")==409 && send("review/timed/601")==409);
  id=prepare("review/timed/1");
  CHECK(send("start",id)==202);
  sim.advance(4000000);
  CHECK(!sim.network().manualBusy && sim.network().jobTimed && sim.network().delivered>=1000);
  CHECK(send("start",id)==409);
}

int main(int argc, char** argv) {
  QApplication app(argc,argv);
  for (auto file : {"segoeui.ttf","segoeuib.ttf","seguisb.ttf","consola.ttf"})
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/"+file);
  CHECK(QSslSocket::supportsSsl());
  if (app.arguments().contains("--ota-fixture")) {
    sil::Runtime sim;
    CHECK(OtaApi::mount(sim,"."));
    const bool decline=app.arguments().contains("--decline");
    if (app.arguments().contains("--rollback")) sim.virtualOta()->faults.server=false;
    sil::MeterRecord rec;
    if (!decline) rec.otaPolicy=sil::MeterRecord::approvalOff;
    sim.configureMeters(rec);
    NetworkHost host(sim,nullptr,0);
    CHECK(host.port());
    sim.play();
    sim.advance(4400000);
    QTimer tick;
    unsigned waiting=0;
    QObject::connect(&tick,&QTimer::timeout,[&]{
      sim.advance(20000);
      auto* controller=sim.scheduleController();
      if (decline && controller && controller->firmwareUpdate().phase()==pumpomat::OtaMaintenance::Phase::Review &&
          ++waiting==70) {
        sim.setInput(sil::Input::ValveKey,false);
        sim.advance(25000);
        sim.setInput(sil::Input::ValveKey,true);
        sim.advance(25000);
      }
    });
    tick.start(20);
    QTimer::singleShot(120000,&app,&QApplication::quit);
    std::printf("%u %s\n",unsigned(host.port()),host.password().toLatin1().constData());
    std::fflush(stdout);
    return app.exec();
  }
  if (app.arguments().contains("--web-fixture")) {
    // Private subprocess of the browser test. Only the parent reads this pipe.
    sil::Runtime sim;
    constexpr int64_t monday=1736139600;
    sil::MeterRecord rec;
    rec.tank.usableMl=240000;
    rec.last.day=20093;
    rec.last.minute=330;
    rec.last.deliveredMl=120000;
    rec.last.area10=800;
    rec.last.outcome=pumpomat::Occurrence::Done;
    rec.weekly.enabled=rec.weather.enabled=1;
    if (app.arguments().contains("--timed")) {
      pumpomat::MeterSettings meters;
      meters.outlet=false;
      rec.word=meters.encode();
      rec.weekly.enabled=0;
      rec.timing={2000,3000};
    }
    rec.weather.latitude=rec.weather.longitude=0;
    rec.creditDay=monday/86400;
    rec.rain.creditNm=rec.credits[0]=1000000;
    sim.configureMeters(rec);
    NetworkHost host(sim,nullptr,0);
    CHECK(host.port());
    sim.network().stockholm=false;
    host.setClock(monday-600,true);
    sim.forecast.link=sil::VirtualForecast::Link::Online;
    sim.forecast.configure({{monday,2000,0,80}});
    std::vector<sil::VirtualEt0::Sample> week;
    for (unsigned mm:{210,270,320,410,380,350,260})
      week.push_back({uint32_t(monday/86400-7+week.size()),uint16_t(mm)});
    if (rec.weekly.enabled) sim.forecast.et0.configure(week,sim.network().zoneName(),rec.weather,0);
    // Same 65% float reference and calibrated pulses as the TFT test.
    sim.setInput(sil::Input::LowOk,false);
    sim.play();
    sim.advance(5100000);
    sim.setInput(sil::Input::LowOk,true);
    for (int i=0;i<4;++i) {
      sim.pulse(sil::Meter::Inlet,25740);
      sim.advance(100000);
    }
    sim.advance(61000000); // Let the off-flow warning clear before browser checks.
    // Distinct historical sources at both sides of the calendar year.
    pumpomat::StatsHistory history(sim.savedStats());
    const auto& policy=sim.scheduleController()->forecastSettings();
    for (unsigned age=7;age;--age)
      CHECK(history.references(unsigned(monday/86400)-age,policy,sim.network().clockId(),{})==pumpomat::StatsResult::Ok);
    CHECK(history.references(unsigned(monday/86400),policy,sim.network().clockId(),sim.forecast.et0.week())==pumpomat::StatsResult::Ok);
    for (unsigned age:{32u,7u,5u,3u,1u,0u}) {
      using namespace pumpomat;
      StatsDelta log;
      log.set(Stat::Collected,30000*(age%4+1),true);
      log.set(Stat::PumpOut,30000*(age%4+1));
      log.set(Stat::Scheduled,420000);
      log.set(Stat::Saved,140000);
      log.set(Stat::Manual,70000,true);
      log.set(Stat::TapFill,350000);
      CHECK(history.record(unsigned(monday/86400)-age,log,rec.rain.policy)==StatsResult::Ok);
    }
    host.findChild<QCheckBox*>("Internet")->setChecked(false);
    if (app.arguments().contains("--dev")) {
      auto tap=[&](sil::Input key){
        sim.setInput(key,false); sim.advance(25000);
        sim.setInput(key,true); sim.advance(25000);
      };
      paneltest::highlight(pumpomat::SetupRow::Test,[&]{tap(sil::Input::RearmKey);},[&]{tap(sil::Input::PumpKey);});
      tap(sil::Input::PumpKey);
      CHECK(sim.network().testing);
      sim.wifiUi.pending=pumpomat::WifiAction::TogglePassword;
      host.updateClock();
      sim.wifiUi.pending=pumpomat::WifiAction::PairWeb;
      host.updateClock();
      CHECK(sim.wifiUi.web.url[0]);
      std::printf("%s ",sim.wifiUi.web.url);
    }
    QTimer tick;
    QObject::connect(&tick,&QTimer::timeout,[&]{
      if (sim.network().outletEnabled && sim.output(sil::Output::Pump))
        sim.pulse(sil::Meter::Outlet,9);
      sim.advance(20000);
    });
    tick.start(20);
    QTimer::singleShot(120000,&app,&QApplication::quit);
    std::printf("%u %s\n",unsigned(host.port()),host.password().toLatin1().constData());
    std::fflush(stdout);
    return app.exec();
  }
  if (app.arguments().contains("--live-weather")) return liveWeatherSmoke();
  waterReviews();
  weatherLoopback();
  {
    QTemporaryDir settings;
    CHECK(settings.isValid());
    QSettings ini(settings.filePath("firmware.ini"),QSettings::IniFormat);
    ini.setValue("weekly/enabled",1);
    ini.setValue("last/day",20815);
    ini.setValue("last/outcome",2);
    ini.sync();
    Window window(settings.path(),true);
    window.resize(1256,700);
    window.show();
    window.findChild<QPushButton*>("play")->click(); // Pause
    window.findChild<QPushButton*>("loop")->click();
    auto speed=window.findChild<QComboBox*>("speed");
    speed->setCurrentIndex(4);
    for (auto id:{"speed","lowFault","highFault","valveFault","pumpFault"}) checkDropdown(&window,id);
    auto menu=window.findChild<QPushButton*>("advance")->menu();
    menu->popup(window.mapToGlobal(QPoint(20,20)));
    QApplication::processEvents();
    menu->setActiveAction(menu->actions().first());
    CHECK(menu->grab().save("advance-list.png"));
    menu->hide();
    window.findChild<QPushButton*>("network")->click();
    QApplication::processEvents();
    auto dialog=window.findChild<QDialog*>();
    CHECK(dialog && dialog->isVisible());
    CHECK(dialog->grab().save("network.png"));
    auto tabs=dialog->findChild<QTabWidget*>();
    tabs->setCurrentIndex(1);
    dialog->findChild<QCheckBox*>("virtualWifi")->click();
    CHECK(dialog->grab().save("virtual-wifi.png"));
    checkDropdown(dialog,"scanResults");
    QTimer::singleShot(0,[] {
      auto phone=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      CHECK(phone && phone->objectName()=="phoneDialog");
      CHECK(phone->findChild<QLabel*>("phoneQr")->isHidden());
      CHECK(phone->findChild<QPushButton*>("allowPhone")->isVisible());
      CHECK(phone->findChild<QPushButton*>("enableTftQr")->isVisible());
      // Keep local adapter names and addresses out of test images.
      auto interfaces=phone->findChild<QComboBox*>("phoneInterfaces");
      interfaces->clear();
      interfaces->addItems({"Test Ethernet","Test Wi-Fi"});
      checkDropdown(phone,"phoneInterfaces");
      phone->reject();
    });
    dialog->findChild<QPushButton*>("phoneSetup")->click();
    CHECK(!window.runtime().wifiUi.setup());
    dialog->findChild<QCheckBox*>("virtualWifi")->click();
    tabs->setCurrentIndex(0);
    auto clockHost=dynamic_cast<NetworkHost*>(dialog);
    CHECK(clockHost && dialog->findChild<QCheckBox*>("Follow simulation speed")->isChecked());
    dialog->hide();
    window.findChild<QPushButton*>("openForecast")->click();
    auto forecast=window.findChild<QDialog*>("forecastDialog");
    for (auto id:{"forecastSource","forecastAnchor","forecastLink"}) checkDropdown(forecast,id);
    forecast->hide();
    window.findChild<QPushButton*>("waterMode")->click();
    const auto& rt=window.runtime();
    constexpr qint64 monday=1736136000; // 05:00 Stockholm
    auto reset=window.findChild<QAction*>("resetClockHistory");
    CHECK(reset);
    clockHost->setClock(monday-120,true);
    const auto elapsed=rt.now();
    QTimer::singleShot(0,[]{
      auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      CHECK(box && box->defaultButton()==box->button(QMessageBox::Cancel));
      CHECK(box->grab().save("reset-clock.png"));
      box->button(QMessageBox::Cancel)->click();
    });
    reset->trigger();
    CHECK(rt.network().utc==monday-120 && rt.nextWateringUtc()==20817LL*86400+4*3600);
    QTimer::singleShot(0,[]{
      auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      CHECK(box);
      box->button(QMessageBox::Yes)->click();
    });
    reset->trigger();
    ini.sync();
    CHECK(!ini.value("last/day").toUInt() && !ini.value("last/outcome").toUInt());
    CHECK(rt.now()==elapsed && !rt.playing() && rt.network().weeklyEnabled);
    CHECK(qAbs(rt.network().utc-QDateTime::currentSecsSinceEpoch())<=2);
    clockHost->setClock(monday-120,true);
    CHECK(rt.nextWateringUtc()==monday);
    auto jump=window.findChild<QAction*>("nextWatering");
    CHECK(jump);
    jump->trigger();
    CHECK(rt.network().utc==monday-30 && !rt.playing());
    CHECK(window.frame().save("before-watering.png"));
    CHECK(window.grab().save("clock-tools.png"));
    const auto start=rt.now();
    auto advance=window.findChild<QAction*>("advance1");
    CHECK(advance);
    advance->trigger();
    CHECK(QTest::qWaitFor([&]{return !rt.playing();},5000));
    CHECK(rt.now()==start+60000000 && rt.network().utc==monday+30);
    CHECK(rt.network().requested==700 && rt.network().weeklyJob);
    CHECK(rt.network().manualBusy && !rt.network().outletTrip && rt.water()->state().pumped>20);
    CHECK(window.frame().save("clock-watering.png"));
    CHECK(!rt.canResetClockAndHistory());
    CHECK(rt.nextWateringUtc()==monday+2*86400);
  }
  {
    Panel lcd;
    sil::Runtime r(&lcd);
    NetworkHost net(r,nullptr,0);
    r.advance(4100000);
    const auto left=sil::Input::ValveKey,mid=sil::Input::RearmKey,right=sil::Input::PumpKey;
    auto refresh=[&]{ net.updateClock(); r.advance(25000); };
    auto tap=[&](sil::Input key){
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); refresh();
    };
    paneltest::highlight(pumpomat::SetupRow::Web,[&]{tap(mid);},[&]{tap(right);});
    tap(right);
    CHECK(r.wifiUi.web.locked && lcd.labels[2]=="Open");
    tap(right);
    CHECK(QByteArray(r.wifiUi.web.url).contains("/app/#pair="));
    CHECK(lcd.pixels.pixelColor(1,19)==QColor(Qt::white));
    CHECK(lcd.pixels.pixelColor(9,27)==QColor(Qt::black));
    tap(left);
    CHECK(!r.wifiUi.web.url[0]);
    tap(mid); tap(right);
    CHECK(lcd.labels[1].isEmpty());
    r.advance(20100000);
    CHECK(lcd.labels[1]=="Next");
    tap(mid); tap(right);
    CHECK(lcd.labels[1]=="Yes" && r.wifiUi.web.locked);
    tap(mid);
    CHECK(!r.wifiUi.web.locked);
  }
  {
    Panel lcd;
    sil::Runtime r(&lcd);
    NetworkHost net(r,nullptr,0);
    r.advance(4100000);
    const auto left=sil::Input::ValveKey,mid=sil::Input::RearmKey,right=sil::Input::PumpKey;
    auto refresh=[&]{ net.updateClock(); r.advance(25000); };
    auto tap=[&](sil::Input key){
      r.setInput(key,false); r.advance(25000);
      r.setInput(key,true); refresh();
    };
    paneltest::highlight(pumpomat::SetupRow::Wifi,[&]{tap(mid);},[&]{tap(right);});
    CHECK(lcd.labels[2]=="Open" && lcd.pixels.save("wifi-row.png"));
    tap(right);
    CHECK(lcd.labels[0]=="Back" && lcd.labels[2].isEmpty());
    net.findChild<QCheckBox*>("virtualWifi")->click();
    net.findChild<QSpinBox*>("Association")->setValue(0);
    net.findChild<QSpinBox*>("DHCP")->setValue(0);
    refresh();
    CHECK(lcd.labels[2]=="Connect");
    tap(right);
    CHECK(r.wifiUi.setup() && r.wifiUi.seconds>590 && lcd.labels[1]=="Info");
    CHECK(lcd.pixels.save("wifi-code.png"));
    // A fixed test URL exercises the densest phone code without exposing a live key.
    auto& ui=r.wifiUi;
    ui.phoneMode=true;
    qstrncpy(ui.setupUrl,"http://192.168.100.200:54321/#0123456789abcdef0123456789abcdef",sizeof(ui.setupUrl));
    ++ui.revision;
    r.advance(25000);
    CHECK(lcd.pixels.save("wifi-phone-tft.png"));
    CHECK(lcd.pixels.pixelColor(1,19)==QColor(Qt::white));
    CHECK(lcd.pixels.pixelColor(9,27)==QColor(Qt::black));
    ui.setupUrl[0]=0;
    ++ui.revision;
    r.advance(25000);
    CHECK(lcd.labels[1].isEmpty() && lcd.pixels.pixelColor(1,19)==QColor(Qt::black));
    refresh();
    auto secret=QString(r.wifiUi.password);
    CHECK(secret.size()==8);
    tap(mid);
    CHECK(lcd.labels[1]=="QR" && lcd.pixels.save("wifi-help.png"));
    tap(mid); tap(right);
    CHECK(secret!=r.wifiUi.password && lcd.pixels.save("wifi-renewed.png"));
    tap(left);
    CHECK(!r.wifiUi.setup() && !r.wifiUi.password[0] && lcd.labels[2]=="Connect");
    tap(right);
    net.findChild<QLineEdit*>("trialPassword")->setText("garden-demo");
    net.findChild<QPushButton*>("wifiConnect")->click();
    refresh();
    CHECK(r.wifiUi.online() && !r.wifiUi.password[0] && lcd.labels[2]=="Change");
    CHECK(lcd.pixels.save("wifi-online.png"));
    tap(left); tap(left); tap(left);
    CHECK(lcd.labels[1]=="Setup" && lcd.pixels.save("wifi-home.png"));
    paneltest::highlight(pumpomat::SetupRow::Wifi,[&]{tap(mid);},[&]{tap(right);});
    tap(right); tap(mid);
    CHECK(lcd.labels[2]=="Select" && lcd.pixels.save("wifi-menu.png"));
    tap(right); refresh();
    CHECK(r.wifiUi.online());
    tap(mid); tap(mid); tap(mid); tap(right);
    CHECK(lcd.labels[2]=="Turn on" && r.wifiUi.saved);
    tap(right); refresh();
    CHECK(r.wifiUi.online());
    tap(mid); tap(mid); tap(right);
    CHECK(lcd.labels[1]=="Forget" && lcd.pixels.save("wifi-forget.png"));
    tap(left);
    CHECK(r.wifiUi.online());
    tap(right); tap(mid);
    CHECK(!r.wifiUi.saved && lcd.labels[2]=="Connect");
    tap(left); tap(left); tap(left);
    CHECK(lcd.labels[1]=="Setup" && lcd.pixels.save("wifi-offline.png"));
    CHECK(!r.output(sil::Output::Valve) && !r.output(sil::Output::Pump));
  }
  sil::Runtime sim;
  NetworkHost host(sim,nullptr,0);
  CHECK(host.port() && !host.password().isEmpty());
  sim.play();
  QNetworkAccessManager browser;
  QByteArray suppliedKey,sessionKey;
  const QByteArray origin="http://127.0.0.1:"+QByteArray::number(host.port());
  auto authenticate=[&](QByteArray proof,bool pairing=false,int expected=200){
    QNetworkRequest req(QUrl(QString::fromLatin1(origin)+(pairing ? "/api/v1/access/pair" : "/api/v1/access/login")));
    req.setRawHeader("Origin",origin);
    req.setRawHeader("X-PumpoMat-Proof",proof);
    req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto reply=browser.post(req,QByteArray());
    CHECK(QTest::qWaitFor([&]{return reply->isFinished();},2000));
    CHECK(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==expected);
    const auto ticket=reply->rawHeader("X-PumpoMat-Session");
    CHECK(expected==200 ? ticket.size()==32 : ticket.isEmpty());
    CHECK(reply->readAll()=="{}");
    reply->deleteLater();
    return ticket;
  };
  auto signedBoot=sim.bootId();
  auto signedPassword=host.password();
  sessionKey=authenticate(signedPassword.toLatin1());
  auto request = [&](const char* path, int expected, bool post=false, bool auth=true, QByteArray origin={}, QByteArray id={}, QByteArray fields={}){
    QNetworkRequest req(QUrl(QString("http://127.0.0.1:%1").arg(host.port())+path));
    if (sim.wifiUi.pending==pumpomat::WifiAction::Reset) host.updateClock();
    if (auth && (signedBoot!=sim.bootId() || signedPassword!=host.password())) {
      signedBoot=sim.bootId();
      signedPassword=host.password();
      sessionKey=authenticate(signedPassword.toLatin1());
    }
    if (auth) req.setRawHeader("X-PumpoMat-Key",suppliedKey.isNull() ? sessionKey : suppliedKey);
    if (post && origin.isEmpty() && !QByteArray(path).startsWith("/api/v1/"))
      origin="http://127.0.0.1:"+QByteArray::number(host.port());
    if (!origin.isEmpty()) req.setRawHeader("Origin",origin);
    if (!fields.isEmpty()) req.setRawHeader("X-PumpoMat-Settings",fields);
    if (!id.isEmpty()) req.setRawHeader("X-PumpoMat-Request",id);
    req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto reply = post ? browser.post(req,QByteArray()) : browser.get(req);
    CHECK(QTest::qWaitFor([&]{return reply->isFinished();},2000));
    if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=expected)
      std::fprintf(stderr,"Unexpected status for %s, expected %d, got %d\n",path,expected,
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
    CHECK(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==expected);
    reply->deleteLater();
    return reply->readAll();
  };
  CHECK(request("/",200,false,false).contains("PumpoMat"));
  for (auto asset:{"/app/","/app/app.js","/app/app.css","/app/garden.svg"}) {
    const auto bytes=request(asset,200,false,false);
    CHECK(bytes.size()>100 && !bytes.contains(host.password().toLatin1()));
  }
  request("/app/unknown",404,false,false);
  request("/app/app.js",403,true,false);
  request("/api/rearm",403,true,false);
  request("/api/rearm",403,true);
  sim.advance(4100000);
  for (auto path:{"/api/v1/info","/api/v1/status"}) {
    CHECK(request(path,403,false,false)=="{}");
    CHECK(request(path,403,true)=="{}");
  }
  const auto info=QJsonDocument::fromJson(request("/api/v1/info",200)).object();
  CHECK(info["role"]=="operator" && info["apiVersion"].toInt()==1);
  CHECK((info["features"].toArray()==QJsonArray{"status","home","watering","schedule","weather","stats","setup","alerts"}));
  CHECK(info["statusMaxBytes"].toInt()==int(pumpomat::Network::webBytes)-1);
  request("/api/v2/status",404);
  request("/api/v1/water/10",403,true);
  CHECK(sim.network().pending==pumpomat::Command::None);
  request("/api/water/10",403,true,false);
  for (auto invalid : {"/api/water/0","/api/water/1001","/api/water/1x","/api/water/"})
    request(invalid,400,true);
  CHECK(sim.network().post("/api/water/10")==403); // cloud cannot start manual jobs
  request("/api/water/timed/10",409,true);
  authenticate("wrong",false,403);
  suppliedKey=sessionKey;
  sim.wifiUi.pending=pumpomat::WifiAction::TogglePassword;
  host.updateClock();
  request("/api/v1/status",403);
  suppliedKey="";
  CHECK(QJsonDocument::fromJson(request("/api/v1/info",200)).object()["role"]=="viewer");
  request("/api/v1/status",200);
  request("/api/v1/weather",403);
  request("/api/v1/setup",403);
  request("/api/v1/diagnostics",403);
  request("/api/v1/watering/review/metered/10",403,true,true,origin);
  request("/api/water/10",403,true);
  request("/api/stop",403,true);
  CHECK(sim.network().pending==pumpomat::Command::None);
  sim.wifiUi.pending=pumpomat::WifiAction::TogglePassword;
  host.updateClock();
  request("/api/v1/info",403);
  sim.wifiUi.pending=pumpomat::WifiAction::PairWeb;
  host.updateClock();
  const auto qr=QByteArray(sim.wifiUi.web.url).split('=').last();
  CHECK(qr.size()==32);
  sessionKey=authenticate(qr,true);
  suppliedKey.clear();
  request("/api/v1/status",200);
  authenticate(qr,true,403);
  request("/api/zone/utc",403,true,true,"http://wrong.invalid");
  const auto reviewPath="/api/v1/watering/review/metered/10";
  request(reviewPath,403,true,false,origin);
  request(reviewPath,403,true);
  request(reviewPath,403,true,true,"http://wrong.invalid");
  const auto reviewed=QJsonDocument::fromJson(request(reviewPath,200,true,true,origin)).object();
  CHECK(reviewed["litres"]==10 && !reviewed["timed"].toBool(true));
  const auto id=reviewed["id"].toString().toLatin1();
  request("/api/v1/watering/start",403,true,true,"null",id);
  request("/api/v1/watering/start",409,true,true,origin,"wrong");
  request("/api/v1/watering/start",202,true,true,origin,id);
  request("/api/v1/watering/start",409,true,true,origin,id);
  request("/api/water/10",409,true);
  sim.advance(10000);
  request("/api/test/enter",403,true);
  sim.pulse(sil::Meter::Outlet,900);
  sim.advance(5000);
  auto status=QJsonDocument::fromJson(request("/api/status",200)).object();
  const auto current=request("/api/v1/status",200);
  CHECK(current.size()<=info["statusMaxBytes"].toInt() && !current.contains(host.password().toLatin1()));
  auto versioned=QJsonDocument::fromJson(current).object();
  const auto home=versioned.take("home").toObject();
  CHECK(home["lastDay"]==0 && home["lastOutcome"]=="None");
  CHECK(home["forecastState"]=="off" && home["forecastUm"].toInt()==-1);
  CHECK(home["credit10"].toInt(-1)==0 && home["outletRate10"].isDouble());
  CHECK(!status.contains("home") && versioned.keys()==status.keys());
  // Check the public contract independently of the shared legacy formatter.
  for (const auto field:{"zone","activeAlerts","latestAlert","manualStatus","nextOutcome"})
    CHECK(versioned.value(field).isString());
  for (const auto field:{"ready","utc","offsetMinutes","field","lowClosed","highClosed",
       "supplyAlarm","floatConflict","inletEnabled","outletEnabled","fillVolumeTrip",
       "drainVolumeTrip","fillTimeout","drainTimeout","rainLimitTrip","inletOffFlow",
       "outletOffFlow","rainTimeout","stillFull","draining","testing","inletWarning",
       "outletTrip","calibrating","manualAllowed","manualBusy","weeklyEnabled","weeklyJob",
       "requestedLitres","deliveredMl","runLimit","pump","valve","pumpRearmed","valveRearmed",
       "tankPercent","rainCreditMl","nextDay","nextMinute","nextNominalLitres","nextDebtMl",
       "nextRainMl","nextLitres","nextCarryMl","jobTimed","drainMsPerL","inletMl","outletMl",
       "inletPulses","outletPulses"})
    CHECK(versioned.value(field).isDouble());
  CHECK(versioned["manualBusy"].toInt()==1 && versioned["deliveredMl"].toInt()==2000);
  CHECK(status["runLimit"].toInt()==1000);
  CHECK(status["manualBusy"].toInt()==1 && status["deliveredMl"].toInt()==2000);
  request("/api/v1/watering/stop",202,true,true,origin);
  sim.advance(1100000);
  CHECK(!sim.output(sil::Output::Pump) && !sim.network().manualBusy);
  sim.advance(16000000);
  auto pressLocal=[&](sil::Input key){
    sim.setInput(key,false); sim.advance(25000);
    sim.setInput(key,true); sim.advance(25000);
  };
  auto enterLocal=[&]{
    paneltest::highlight(pumpomat::SetupRow::Test,[&]{pressLocal(sil::Input::RearmKey);},[&]{pressLocal(sil::Input::PumpKey);});
    pressLocal(sil::Input::PumpKey);
    CHECK(sim.network().testing);
  };
  request("/api/test/enter",403,true);
  enterLocal();
  request("/api/v1/diagnostics",404);
  for (const char* path:{"/api/rearm","/api/pump/on","/api/valve/on"}) request(path,403,true);
  for (const char* path:{"/api/v1/diagnostics/rearm","/api/v1/diagnostics/pump-on",
                        "/api/v1/diagnostics/valve-on","/api/v1/diagnostics/stop"})
    request(path,404,true,true,origin);
  CHECK(sim.network().pending==pumpomat::Command::None && !sim.network().pumpRearmed);
  pressLocal(sil::Input::RearmKey);
  pressLocal(sil::Input::PumpKey);
  CHECK(sim.output(sil::Output::Pump));
  auto json = QJsonDocument::fromJson(request("/api/status",200)).object();
  CHECK(json["pump"].toInt()==1 && json["testing"]==1 && json["field"].toInt()==1);
  sim.setInput(sil::Input::LowOk,false);
  sim.advance(100000);
  CHECK(!sim.output(sil::Output::Pump));
  request("/api/stop",202,true);
  sim.advance(10000);
  auto wifi=host.findChild<QCheckBox*>("Wi-Fi");
  wifi->setChecked(false);
  request("/api/status",503);
  sim.advance(10000);
  CHECK(!sim.network().testing && !sim.network().valveRearmed);
  request("/api/v1/info",503);
  request("/api/v1/status",503);
  wifi->setChecked(true);
  host.findChild<QCheckBox*>("Internet")->setChecked(false);
  request("/api/status",200);
  request("/api/v1/status",200);
  host.findChild<QCheckBox*>("Internet")->setChecked(true);
  auto fail=host.findChild<QCheckBox*>("Fail requests");
  fail->setChecked(true);
  request("/api/status",503);
  fail->setChecked(false);
  auto virtualWifi=host.findChild<QCheckBox*>("virtualWifi");
  host.findChild<QTabWidget*>()->setCurrentIndex(1);
  host.updateClock();
  virtualWifi->click();
  request("/api/status",503);
  host.findChild<QSpinBox*>("Association")->setValue(0);
  host.findChild<QSpinBox*>("DHCP")->setValue(0);
  auto connectWifi=host.findChild<QPushButton*>("wifiConnect");
  auto password=host.findChild<QLineEdit*>("trialPassword");
  auto state=host.findChild<QLabel*>("wifiStatus");
  password->setText("short");
  connectWifi->click();
  auto validation=host.findChild<QLabel*>("wifiValidation");
  CHECK(!validation->isHidden());
  password->setText("wrong-password");
  CHECK(validation->isHidden());
  connectWifi->click();
  host.updateClock();
  CHECK(state->text().contains("Incorrect password") && password->text().isEmpty());
  password->setText("garden-demo");
  connectWifi->click();
  host.updateClock();
  CHECK(state->text().contains("Connected to Sprinkl Home"));
  request("/api/status",200);
  auto power=host.findChild<QPushButton*>("routerPower");
  power->click();
  request("/api/status",503);
  power->click();
  CHECK(QTest::qWaitFor([&]{return state->text().startsWith("Connected");},2500));
  request("/api/status",200);
  host.findChild<QPushButton*>("wifiForget")->click();
  request("/api/status",503);
  virtualWifi->click();
  host.findChild<QTabWidget*>()->setCurrentIndex(0);
  auto latency=host.findChild<QSpinBox*>("latency");
  latency->setValue(100);
  QElapsedTimer delay;
  delay.start();
  request("/api/status",200);
  CHECK(delay.elapsed()>=90);
  latency->setValue(0);
  auto& net=sim.network();
  auto march = QDateTime(QDate(2026,3,29),QTime(1,0),Qt::UTC).toSecsSinceEpoch();
  const auto original=net.utc;
  sim.play(100);
  sim.tick(300000);
  CHECK(net.utc==original+30);
  sim.pause();
  sim.tick(300000);
  CHECK(net.utc==original+30);
  sim.play();
  host.setClock(march-1,true);
  CHECK(net.offsetMinutes()==60);
  sim.advance(1000000);
  host.updateClock();
  CHECK(net.utc==march && net.offsetMinutes()==120);
  auto october=QDateTime(QDate(2026,10,25),QTime(1,0),Qt::UTC).toSecsSinceEpoch();
  host.setClock(october,true);
  CHECK(net.offsetMinutes()==60);
  request("/api/zone/utc",200,true);
  CHECK(net.offsetMinutes()==0);

  QUdpSocket clock;
  CHECK(clock.bind(QHostAddress::LocalHost,0));
  host.syncTime("127.0.0.1",clock.localPort());
  CHECK(QTest::qWaitFor([&]{return clock.hasPendingDatagrams();},2000));
  const auto query=clock.receiveDatagram();
  CHECK(query.data().size()==48);
  QByteArray packet(48,0);
  packet[0]=0x24;
  packet[1]=2;
  qToBigEndian<quint32>(quint32(march+2208988800LL),packet.data()+40);
  clock.writeDatagram(packet,query.senderAddress(),query.senderPort());
  QTest::qWait(40);
  CHECK(net.utc==october);
  packet.replace(24,8,query.data().mid(40,8));
  clock.writeDatagram(packet,query.senderAddress(),query.senderPort());
  CHECK(QTest::qWaitFor([&]{return net.utc==march;},2000));

  QTcpServer mock;
  CHECK(mock.listen(QHostAddress::LocalHost,0));
  auto url=host.findChild<QLineEdit*>("endpoint");
  url->setText(QString("http://127.0.0.1:%1/exchange").arg(mock.serverPort()));
  host.findChild<QLineEdit*>("token")->setText("test-token");
  auto up = host.findChild<QCheckBox*>("Railway");
  up->setChecked(false);
  host.exchange();
  QTest::qWait(30);
  CHECK(!mock.hasPendingConnections());
  up->setChecked(true);
  host.exchange();
  CHECK(QTest::qWaitFor([&]{return mock.hasPendingConnections();},2000));
  auto socket=mock.nextPendingConnection();
  QByteArray received;
  CHECK(QTest::qWaitFor([&]{received+=socket->readAll(); return received.endsWith('}');},2000));
  CHECK(received.contains("POST /exchange") && received.contains("Bearer test-token"));
  CHECK(received.contains("\"lowClosed\":0"));
  socket->write("HTTP/1.1 200 OK\r\nContent-Length: 0\r\nX-PumpoMat-Command: /api/valve/on\r\n\r\n");
  socket->disconnectFromHost();
  auto result=host.findChild<QLabel*>("cloudResult");
  CHECK(result && QTest::qWaitFor([&]{return result->text().contains("command 403");},2000));
  CHECK(net.pending==pumpomat::Command::None && !sim.output(sil::Output::Valve));
  enterLocal();
  pressLocal(sil::Input::RearmKey);
  pressLocal(sil::Input::ValveKey);
  CHECK(sim.output(sil::Output::Valve));
  host.findChild<QPushButton*>("disconnectAll")->click();
  request("/api/v1/status",403);
  sessionKey=authenticate(host.password().toLatin1());
  sim.advance(10000);
  CHECK(net.testing && sim.output(sil::Output::Valve));
  request("/api/stop",202,true);
  sim.advance(10000);
  CHECK(!net.testing && !sim.output(sil::Output::Valve));
  sim.resetMcu();
  CHECK(!net.ready && !sim.output(sil::Output::Valve));
  host.updateClock();
  CHECK(net.stockholm && net.utc>0);
  sim.advance(4100000);
  request("/api/unknown",404,true);
  enterLocal();
  pressLocal(sil::Input::RearmKey);
  sim.resetMcu();
  sim.advance(4100000);
  CHECK(!net.pumpRearmed && !net.valveRearmed);
  pumpomat::MeterSettings timed;
  timed.outlet=false;
  sim.configureMeters(timed.encode());
  sim.setInput(sil::Input::LowOk,true);
  sim.resetMcu();
  sim.advance(4100000);
  request("/api/water/1",409,true);
  request("/api/water/timed/1",202,true);
  sim.advance(1300000);
  status=QJsonDocument::fromJson(request("/api/status",200)).object();
  CHECK(status["jobTimed"].toInt()==1 && status["deliveredMl"].toInt()==1000);
  CHECK(status["outletMl"].toInt()==1000 && !sim.output(sil::Output::Pump));
  CHECK(status["nextOutcome"]=="off");

  // Sunday credit must age once for Monday, regardless of HTTP polling.
  constexpr int64_t due=1736136000; // Monday 05:00 Stockholm
  sil::MeterRecord saved;
  saved.weekly.enabled=1;
  saved.rain.creditNm=2000000;
  saved.creditDay=20093; // Sunday
  saved.credits[0]=2000000;
  saved.debtUl=140000000;
  unsigned writes=0;
  sim.configureMeters(saved,[&](const sil::MeterRecord& next){saved=next; ++writes; return true;});
  sim.resetMcu();
  host.setClock(due-6*3600,true);
  sim.advance(4300000);
  for (int i=0;i<3;++i) {
    const auto preview=QJsonDocument::fromJson(request("/api/status",200)).object();
    CHECK(preview["nextDay"].toInt()==20094 && preview["nextMinute"].toInt()==300);
    CHECK(preview["nextNominalLitres"].toInt()==700 && preview["nextDebtMl"].toInt()==140000);
    CHECK(preview["nextRainMl"].toInt()==238000 && preview["nextOutcome"]=="deliver");
    CHECK(preview["nextLitres"].toInt()==602 && preview["nextCarryMl"].toInt()==0);
    CHECK(preview["rainCreditMl"].toInt()==280000);
  }
  CHECK(!writes && saved.debtUl==140000000 && saved.rain.creditNm==2000000);
  const char* config="/api/v1/schedule";
  const char* previewPath="/api/v1/schedule/review";
  const char* savePath="/api/v1/schedule/save";
  auto draft=[&]{
    auto data=QJsonDocument::fromJson(request(config,200)).object();
    auto values=data["settings"].toObject();
    values["revision"]=data["revision"];
    return values;
  };
  auto previewDraft=[&](QJsonObject values,int expected=200){
    return QJsonDocument::fromJson(request(previewPath,expected,true,true,origin,{},
        QJsonDocument(values).toJson(QJsonDocument::Compact))).object();
  };
  auto saveDraft=[&](QJsonObject preview,int expected=200){
    request(savePath,expected,true,true,origin,preview["id"].toString().toLatin1());
  };
  request(config,403,false,false);
  request(previewPath,403,true);
  request(savePath,403,true,true,"http://other.invalid");
  auto values=draft();
  auto invalid=values;
  for (int factor:{51,336}) {
    invalid["et0Factor"]=factor;
    previewDraft(invalid,422);
  }
  invalid=values;
  invalid["et0Mode"]=1;
  invalid["et0Maximum10"]=200;
  invalid["depth"]=0;
  previewDraft(invalid,422);
  invalid=values;
  invalid["days"]=0;
  previewDraft(invalid,422);
  invalid=values;
  invalid["minimum10"]=3;
  previewDraft(invalid,422);
  invalid=values;
  invalid["runLimit"]=699;
  previewDraft(invalid,422);
  invalid=values;
  invalid["target"]=12.5;
  previewDraft(invalid,422);
  values["runLimit"]=950;
  auto plan=previewDraft(values);
  CHECK(plan["litres"].toInt()==602 && !plan["clearDebt"].toBool() && !writes);
  sim.failSettingsWrites=true;
  saveDraft(plan,500);
  sim.failSettingsWrites=false;
  CHECK(!writes && draft()["runLimit"]==1000);
  saveDraft(plan,409);
  saveDraft(previewDraft(values));
  CHECK(writes==1 && saved.runLimit==950 && saved.debtUl==140000000);
  previewDraft(values,409);
  plan=previewDraft(draft());
  sim.resetMcu();
  host.setClock(due-6*3600,true);
  sim.advance(4300000);
  saveDraft(plan,409);
  CHECK(draft()["runLimit"]==950);
  // An unanswered maintenance prompt yields to a scheduled run.
  request("/api/v1/setup/clear-rain",202,true,true,origin,
          QJsonDocument::fromJson(request("/api/v1/setup",200)).object()["revision"].toString().toLatin1());
  writes=0;
  host.setClock(due,true);
  sim.advance(50000);
  CHECK(writes==1 && saved.last.deducted==238 && !saved.debtUl && !saved.rain.creditNm);
  CHECK(sim.network().weeklyJob && sim.network().requested==plan["litres"].toInt());
  previewDraft(draft(),409);
  const auto during=sim.savedStats().writes;
  CHECK(QJsonDocument::fromJson(request("/api/v1/stats/day/0",200)).object()["state"]=="ready");
  CHECK(sim.savedStats().writes==during && sim.network().weeklyJob);

  // Spring clock jump skips the missing 02:30 start.
  saved={};
  saved.debtUl=140000000;
  sim.configureMeters(saved,[&](const sil::MeterRecord& next){saved=next; return true;});
  sim.resetMcu();
  sim.network().stockholm=true;
  host.setClock(1743296340,true);
  sim.setInput(sil::Input::LowOk,true);
  sim.setInput(sil::Input::HighOk,false);
  sim.advance(5100000);
  values=draft();
  values["enabled"]=1;
  values["days"]=64;
  values["target"]=30;
  values["minute"]=150;
  plan=previewDraft(values);
  CHECK(plan["clearDebt"].toBool());
  saveDraft(plan);
  CHECK(!saved.debtUl);
  host.setClock(1743296400,true);
  sim.advance(50000);
  CHECK(!sim.network().weeklyJob && !sim.output(sil::Output::Pump));
  values=draft();
  values["pumpOut"]=10;
  plan=previewDraft(values);
  CHECK(plan["enablePump"].toBool() && !sim.output(sil::Output::Pump));
  saveDraft(plan);
  sim.advance(420000);
  CHECK(!sim.output(sil::Output::Pump));
  sim.advance(200000);
  CHECK(sim.network().draining && sim.output(sil::Output::Pump));
  request("/api/v1/watering/stop",202,true,true,origin);
  sim.advance(2000000);
  CHECK(!sim.network().draining && !sim.output(sil::Output::Pump));

  // The weather API shares the panel's six-hour chart and local time conversion.
  constexpr qint64 springStart=1743292800;
  saved={};
  sim.configureMeters(saved,[&](const sil::MeterRecord& next){saved=next; return true;});
  sim.resetMcu();
  host.setClock(springStart-5,true);
  sim.advance(5100000);
  auto weatherRead=[&]{
    return QJsonDocument::fromJson(request("/api/v1/weather",200)).object();
  };
  auto weatherReview=[&](QJsonObject cfg,int expected=200){
    return QJsonDocument::fromJson(request("/api/v1/weather/review",expected,true,true,origin,{},
          QJsonDocument(cfg).toJson(QJsonDocument::Compact))).object()["id"].toString().toLatin1();
  };
  request("/api/v1/weather",403,false,false);
  request("/api/v1/weather/review",403,true);
  request("/api/v1/weather/refresh",403,true,true,"http://wrong.invalid");
  const auto initial=weatherRead();
  CHECK(initial["state"]=="off" && initial["latitudeE6"].isNull());
  QJsonObject cfg{{"revision",initial["revision"]},{"latitudeE6",0},{"longitudeE6",-1234567},
                  {"enabled",true},{"hours",48},{"minimumPop",30}};
  for (const auto& key:{"latitudeE6","longitudeE6","hours","minimumPop"}) {
    auto bad=cfg;
    bad[key]=181000001;
    weatherReview(bad,422);
  }
  CHECK(initial["zoneChoice"]!="location");
  for (auto name:{"Unknown/Place","location"})
    weatherReview(QJsonObject{{"revision",initial["revision"]},{"zoneChoice",name}},422);
  auto token=weatherReview(cfg);
  CHECK(!saved.weather.enabled);
  request(savePath,409,true,true,origin,token);
  sim.failSettingsWrites=true;
  request("/api/v1/weather/save",500,true,true,origin,token);
  sim.failSettingsWrites=false;
  request("/api/v1/weather/save",409,true,true,origin,token);
  request("/api/v1/weather/save",200,true,true,origin,weatherReview(cfg));
  CHECK(saved.weather.enabled && saved.weather.longitude==-1234567);
  weatherReview(cfg,409);
  sim.forecast.link=sil::VirtualForecast::Link::Offline;
  sim.forecast.configure({});
  sim.advance(50000);
  const auto offline=weatherRead();
  CHECK(offline["provider"]=="Offline" && !offline["canRefresh"].toBool());
  const auto rev=offline["revision"].toString().toLatin1();
  request("/api/v1/weather/refresh",409,true,true,origin,rev);
  sim.forecast.link=sil::VirtualForecast::Link::Online;
  request("/api/v1/weather/refresh",202,true,true,origin,rev);
  sim.advance(50000);
  CHECK(sim.forecast.successes && sim.forecast.ui.updated);
  sim.forecast.link=sil::VirtualForecast::Link::Offline;
  sim.advance(50000);
  host.setClock(springStart,true);
  auto inject=[&](int offset,const char* zone,unsigned count,qint64 fetched){
    pumpomat::RainForecast snapshot(fetched);
    snapshot.setZone(offset,zone);
    for (unsigned i=1;i<=count;++i)
      CHECK(snapshot.append(springStart+i*3600,i==1 ? 2000 : i==2 ? 1000 : 0,0,i==1 ? 30 : 25));
    sim.setRainForecast(saved.weather.policy(),snapshot);
    return weatherRead();
  };
  const auto springChart=inject(60,"Europe/Stockholm",49,springStart);
  const auto blocks=springChart["blocks"].toArray();
  CHECK(blocks.size()==8 && springChart["totalUm"]==3000 && springChart["provider"]=="Offline");
  const auto firstBlock=blocks[0].toObject();
  CHECK(springChart["eligibleUm"]==2000);
  CHECK(firstBlock["eligibleUm"]==2000 && firstBlock["peakPop"]==30);
  CHECK(firstBlock["end"].toDouble()-firstBlock["start"].toDouble()==7*3600);
  auto fractional=inject(345,"Asia/Kathmandu",49,springStart);
  CHECK(fractional["blocks"].toArray()[0].toObject()["start"].toDouble()==springStart+20700);
  CHECK(inject(0,"Etc/UTC",3,springStart)["state"]=="incomplete");
  CHECK(inject(0,"Etc/UTC",49,springStart-7*3600)["state"]=="stale");
  cfg["revision"]=offline["revision"];
  cfg["latitudeE6"]=-12000000;
  request("/api/v1/weather/save",200,true,true,origin,weatherReview(cfg));
  CHECK(weatherRead()["blocks"].toArray().isEmpty() && saved.weather.latitude==-12000000);

  {
    using namespace pumpomat;
    const char* daily="/api/v1/stats/day/0";
    request(daily,403,false,false);
    request(daily,404,true,true,origin);
    for (auto invalidPage:{"/api/v1/stats/day/1","/api/v1/stats/week/7","/api/v1/stats/month/2",
                          "/api/v1/stats/year/1","/api/v1/stats/year/-1","/api/v1/stats/week/00",
                          "/api/v1/stats/other/0","/api/v1/stats/day/0/more"})
      request(invalidPage,400);
    auto readStats=[&](const char* path){
      auto bytes=request(path,200);
      CHECK(bytes.size()<8192);
      return QJsonDocument::fromJson(bytes).object();
    };
    sim.configureMeters(sil::MeterRecord{});
    sim.resetMcu();
    host.setClock(1736139600,true);
    sim.advance(5100000);
    auto& storage=sim.savedStats();
    storage.clearHistory();
    constexpr unsigned today=20094; // Monday 6 January 2025
    StatsHistory history(storage);
    RainPolicy area;
    StatsDelta dec,jan,gap;
    dec.set(Stat::TapFill,100000);
    jan.set(Stat::Scheduled,420000);
    jan.set(Stat::Saved,140000);
    jan.set(Stat::Manual,70000,true);
    jan.set(Stat::Collected,30000,true);
    jan.set(Stat::PumpOut,30000);
    gap.flags=MissingCoverage;
    CHECK(history.record(today-6,dec,area)==StatsResult::Ok);
    CHECK(history.record(today-3,gap,area)==StatsResult::Ok);
    CHECK(history.record(today,jan,area)==StatsResult::Ok);
    const auto beforeReads=storage.writes;
    const auto days=readStats(daily)["bars"].toArray();
    CHECK(days.size()==7 && days[0].toObject()["year"]==2024 && days[6].toObject()["partial"].toBool());
    CHECK(days[3].toObject()["gaps"].toBool() && days[2].toObject()["activeDays"]==0);
    CHECK(days[6].toObject()["manual"].toObject()["estimated"].toBool());
    CHECK(days[6].toObject()["lawnUm"]==4714);
    auto annual=readStats("/api/v1/stats/year/0")["bars"].toArray()[0].toObject();
    CHECK(annual["year"]==2025 && annual["savedPermille"]==250 && annual["tap"].toObject()["ml"]==0);
    const auto months=readStats("/api/v1/stats/month/0")["bars"].toArray();
    CHECK(months.size()==6 && months[4].toObject()["tap"].toObject()["ml"]==100000);
    CHECK(readStats("/api/v1/stats/month/1")["bars"].toArray().size()==6);
    int weeks=0,previous=0;
    for (int i=0;i<7;++i) {
      const auto page=readStats(("/api/v1/stats/week/"+QByteArray::number(i)).constData());
      CHECK(page["pages"]==7);
      const auto bars=page["bars"].toArray();
      CHECK(bars.size()==(i==6 ? 4 : 8));
      for (int k=int(bars.size())-1;k>=0;--k) {
        auto b=bars[k].toObject();
        const int key=b["year"].toInt()*100+b["week"].toInt();
        CHECK(!previous || key<previous);
        if (weeks==1) CHECK(key==202501 && b["tap"].toObject()["ml"]==100000);
        previous=key;
        ++weeks;
      }
    }
    CHECK(weeks==52 && storage.writes==beforeReads);
    CHECK(history.record(today,dec,area)==StatsResult::Ok);
    CHECK(readStats(daily)["bars"].toArray()[6].toObject()["tap"].toObject()["ml"]==100000);
    storage.weeks.at(((today-4)/7)%StatsStorage::slotCount).back()^=1;
    const auto broken=readStats(daily);
    CHECK(broken["state"]=="corrupt" && broken["bars"].toArray().isEmpty());
  }
  {
    using namespace pumpomat;
    auto& storage=sim.savedStats();
    storage.clearHistory();
    sim.configureMeters(sil::MeterRecord{});
    sim.setInput(sil::Input::HighOk,true);
    auto reboot=[&]{
      sim.resetMcu();
      host.setClock(1736139600,true);
      sim.advance(5100000);
    };
    reboot();
    auto setup=[&]{return QJsonDocument::fromJson(request("/api/v1/setup",200)).object();};
    auto events=[&]{return QJsonDocument::fromJson(request("/api/v1/alerts",200)).object()["events"].toArray();};
    auto version=[&]{return setup()["revision"].toString().toLatin1();};
    auto editSetup=[&](int level,int status){
      auto data=setup();
      auto values=data["settings"].toObject();
      values["brightness"]=level;
      values["revision"]=data["revision"];
      return QJsonDocument::fromJson(request("/api/v1/setup/review",status,true,true,origin,{},
        QJsonDocument(values).toJson(QJsonDocument::Compact))).object()["id"].toString().toLatin1();
    };
    const char* saveSetup="/api/v1/setup/save";
    request("/api/v1/alerts",403,false,false);
    request("/api/v1/setup/factory",403,true,true,"http://other.invalid",version());
    editSetup(101,422);
    auto token=editSetup(72,200);
    request(savePath,409,true,true,origin,token);
    request(saveSetup,200,true,true,origin,token);
    request(saveSetup,409,true,true,origin,token);
    token=editSetup(80,200);
    sim.failSettingsWrites=true;
    request(saveSetup,500,true,true,origin,token);
    sim.failSettingsWrites=false;
    reboot();
    request(saveSetup,409,true,true,origin,token);
    CHECK(setup()["settings"].toObject()["brightness"]==72);
    sim.pulse(sil::Meter::Inlet,4000);
    sim.advance(250000);
    QByteArray warning;
    for (auto event:events()) {
      auto row=event.toObject();
      if (row["code"]=="W05" && row["action"]=="Dismiss") warning=row["id"].toString().toLatin1();
    }
    CHECK(!warning.isEmpty());
    request("/api/v1/alerts/ack",409,true,true,origin,warning+"0");
    request("/api/v1/alerts/ack",200,true,true,origin,warning);
    request("/api/v1/alerts/ack",409,true,true,origin,warning);
    auto tap=[&](sil::Input key){
      sim.setInput(key,false); sim.advance(25000);
      sim.setInput(key,true); sim.advance(25000);
    };
    auto cancel=[&]{tap(sil::Input::ValveKey); tap(sil::Input::ValveKey); CHECK(setup()["panel"]=="Ready");};
    request("/api/v1/setup/calibrate",202,true,true,origin,version());
    sim.advance(600000);
    CHECK(setup()["panel"]=="Calibration" && !sim.network().calibrating);
    cancel();
    StatsDelta sample;
    sample.set(Stat::TapFill,100000);
    StatsHistory history(storage);
    CHECK(history.record(20094,sample,RainPolicy{})==StatsResult::Ok);
    const char* erase="/api/v1/setup/clear-stats";
    request(erase,202,true,true,origin,version());
    tap(sil::Input::RearmKey);
    sim.advance(600000);
    CHECK(setup()["panel"]=="Clear statistics" && !storage.weeks.empty());
    cancel();
    request("/api/v1/setup/factory",202,true,true,origin,version());
    sim.advance(600000);
    CHECK(setup()["settings"].toObject()["brightness"]==72);
    tap(sil::Input::RearmKey);
    CHECK(setup()["settings"].toObject()["brightness"]==50 && !storage.weeks.empty() && !events().isEmpty());
    request(erase,202,true,true,origin,version());
    sim.advance(600000);
    tap(sil::Input::RearmKey);
    CHECK(storage.weeks.empty() && !events().isEmpty());
    cancel();
    request("/api/v1/setup/factory",202,true,true,origin,version());
    sim.advance(30100000);
    CHECK(setup()["panel"]=="Ready");
    sil::MeterRecord prior;
    prior.last.day=20093;
    prior.last.minute=330;
    prior.last.deliveredMl=120000;
    prior.last.area10=800;
    for (auto outcome:{Occurrence::Done,Occurrence::Estimated,Occurrence::Rain,Occurrence::Deferred}) {
      prior.last.outcome=outcome;
      sim.configureMeters(prior);
      reboot();
      const auto h=QJsonDocument::fromJson(request("/api/v1/status",200)).object()["home"].toObject();
      CHECK(h["lastDay"]==20093 && h["lastMinute"]==330);
      CHECK(h["lastOutcome"]==(outcome==Occurrence::Done ? "Delivered" : outcome==Occurrence::Estimated ?
        "Estimated" : outcome==Occurrence::Rain ? "Rain" : "Deferred"));
      CHECK(h["lastMl"]==120000 && h["lastDepth100"]==150);
    }
  }
}
