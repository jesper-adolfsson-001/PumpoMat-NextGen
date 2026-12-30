#include "NetworkHost.h"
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
  tap(next,1+pumpomat::SetupRow::Weather); tap(edit);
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
  CHECK(r.forecast.rainUm==2000);
  r.forecast.configure({});
  r.advance(10000);
  CHECK(!r.forecast.live() && r.forecast.rainUm==0);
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
  settings.sync();
  Window window(dir.path());
  window.findChild<QPushButton*>("openForecast")->click();
  window.findChild<QComboBox*>("forecastSource")->setCurrentIndex(1);
  window.findChild<QComboBox*>("forecastLink")->setCurrentIndex(1);
  window.findChild<QPushButton*>("applyForecast")->click();
  const auto& source=window.runtime().forecast;
  CHECK(QTest::qWaitFor([&]{return source.successes || source.failures;},18000));
  std::printf("Open-Meteo smoke test: %s\n",source.ui.state);
  CHECK(source.successes==1 && source.rainUm>=0 && source.updated>0);
  return 0;
}

int main(int argc, char** argv) {
  QApplication app(argc,argv);
  for (auto file : {"segoeui.ttf","segoeuib.ttf","seguisb.ttf","consola.ttf"})
    QFontDatabase::addApplicationFont(qEnvironmentVariable("WINDIR")+"/Fonts/"+file);
  CHECK(QSslSocket::supportsSsl());
  if (app.arguments().contains("--live-weather")) return liveWeatherSmoke();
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
    for (unsigned i=0;i<=pumpomat::SetupRow::Wifi;++i) tap(mid);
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
    tap(left); tap(left);
    CHECK(lcd.labels[1]=="Setup" && lcd.pixels.save("wifi-home.png"));
    for (unsigned i=0;i<=pumpomat::SetupRow::Wifi;++i) tap(mid);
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
    tap(left); tap(left);
    CHECK(lcd.labels[1]=="Setup" && lcd.pixels.save("wifi-offline.png"));
    CHECK(!r.output(sil::Output::Valve) && !r.output(sil::Output::Pump));
  }
  sil::Runtime sim;
  NetworkHost host(sim,nullptr,0);
  CHECK(host.port() && !host.key().isEmpty());
  sim.play();
  QNetworkAccessManager browser;
  auto request = [&](const char* path, int expected, bool post=false, bool auth=true){
    QNetworkRequest req(QUrl(QString("http://127.0.0.1:%1").arg(host.port())+path));
    if (auth) req.setRawHeader("X-PumpoMat-Key",host.key().toLatin1());
    req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto reply = post ? browser.post(req,QByteArray()) : browser.get(req);
    CHECK(QTest::qWaitFor([&]{return reply->isFinished();},2000));
    CHECK(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==expected);
    reply->deleteLater();
    return reply->readAll();
  };
  CHECK(request("/",200,false,false).contains("PumpoMat"));
  request("/api/rearm",403,true,false);
  request("/api/rearm",503,true);
  sim.advance(4100000);
  request("/api/water/10",403,true,false);
  for (auto invalid : {"/api/water/0","/api/water/1001","/api/water/1x","/api/water/"})
    request(invalid,400,true);
  CHECK(sim.network().post("/api/water/10")==403); // cloud cannot start manual jobs
  request("/api/water/timed/10",409,true);
  request("/api/water/10",202,true);
  request("/api/water/10",409,true);
  sim.advance(10000);
  request("/api/test/enter",409,true);
  sim.pulse(sil::Meter::Outlet,900);
  sim.advance(5000);
  auto status=QJsonDocument::fromJson(request("/api/status",200)).object();
  CHECK(status["runLimit"].toInt()==1000);
  CHECK(status["manualBusy"].toInt()==1 && status["deliveredMl"].toInt()==2000);
  request("/api/stop",202,true);
  sim.advance(1100000);
  CHECK(!sim.output(sil::Output::Pump) && !sim.network().manualBusy);
  sim.advance(16000000);
  request("/api/pump/on",409,true);
  request("/api/test/enter",202,true);
  sim.advance(10000);
  request("/api/pump/on",202,true);
  sim.advance(10000);
  CHECK(!sim.output(sil::Output::Pump));
  request("/api/rearm",202,true);
  request("/api/valve/on",409,true);
  sim.advance(10000);
  request("/api/pump/on",202,true);
  sim.advance(10000);
  CHECK(sim.output(sil::Output::Pump));
  auto json = QJsonDocument::fromJson(request("/api/status",200)).object();
  CHECK(json["pump"].toInt()==1 && json["field"].toInt()==1);
  sim.setInput(sil::Input::LowOk,false);
  sim.advance(100000);
  CHECK(!sim.output(sil::Output::Pump));
  request("/api/pump/on",202,true);
  sim.advance(10000);
  CHECK(!sim.output(sil::Output::Pump));
  sim.pause();
  request("/api/rearm",503,true);
  sim.play();
  auto wifi=host.findChild<QCheckBox*>("Wi-Fi");
  wifi->setChecked(false);
  request("/api/status",503);
  wifi->setChecked(true);
  host.findChild<QCheckBox*>("Internet")->setChecked(false);
  request("/api/status",200);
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
  CHECK(QTest::qWaitFor([&]{return net.pending==pumpomat::Command::ValveOn;},2000));
  sim.advance(10000);
  CHECK(sim.output(sil::Output::Valve));
  sim.advance(10000000);
  sim.setInput(sil::Input::RearmKey,false);
  sim.advance(25000);
  sim.setInput(sil::Input::RearmKey,true);
  sim.advance(25000);
  CHECK(net.testing && sim.output(sil::Output::Valve));
  sim.advance(35000000); // Visiting Home must not renew the remote timeout.
  CHECK(!net.testing && !sim.output(sil::Output::Valve));
  request("/api/test/enter",202,true);
  sim.advance(10000);
  request("/api/rearm",202,true);
  request("/api/stop",202,true);
  sim.advance(10000);
  CHECK(!net.testing && !net.valveRearmed);
  sim.resetMcu();
  CHECK(!net.ready && !sim.output(sil::Output::Valve));
  host.updateClock();
  CHECK(net.stockholm && net.utc>0);
  sim.advance(4100000);
  request("/api/unknown",404,true);
  request("/api/test/enter",202,true);
  sim.advance(10000);
  request("/api/rearm",202,true);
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
  host.setClock(due,true);
  sim.advance(50000);
  CHECK(writes==1 && saved.last.deducted==238 && !saved.debtUl && !saved.rain.creditNm);
  CHECK(sim.network().weeklyJob && sim.network().requested==602);
}
