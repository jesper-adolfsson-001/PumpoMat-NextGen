#include "NetworkHost.h"
#include "WifiPanel.h"
#include "Calendar.h"
#include <QTabWidget>
#include <QCheckBox>
#include <QClipboard>
#include <QApplication>
#include <QDateTimeEdit>
#include <QDesktopServices>
#include <QFormLayout>
#include <QFile>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QLineEdit>
#include <QNetworkDatagram>
#include <QNetworkReply>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSpinBox>
#include <QSignalBlocker>
#include <QTcpSocket>
#include <QTimer>
#include <QTimeZone>
#include <QUuid>
#include <QtEndian>

NetworkHost::NetworkHost(sil::Runtime& runtime, QWidget* parent, quint16 requested,const QString& settingsDir)
    : QDialog(parent), sim(runtime),files(settingsDir),access(files) {
  setWindowTitle("PumpoMat  /  Network and time");
  setProperty("settings",true);
  setStyleSheet("QLineEdit,QDateTimeEdit {background:white;color:#203544;padding:4px;}"
                "QCheckBox {color:#203544;}");
  auto layout=new QVBoxLayout(this);
  auto tabs=new QTabWidget;
  layout->addWidget(tabs);
  auto services=new QWidget;
  tabs->addTab(services,"Network and time");
  auto form = new QFormLayout(services);
  auto row = [&]{
    auto layout = new QHBoxLayout;
    form->addRow(layout);
    return layout;
  };
  auto toggle = [](QHBoxLayout* line,const char* name,bool on=true){
    auto box = new QCheckBox(name);
    box->setObjectName(name);
    box->setChecked(on);
    line->addWidget(box);
    return box;
  };
  auto title = [&](const char* name){
    auto label = new QLabel(name);
    label->setObjectName("title");
    form->addRow(label);
  };
  title("Local controller");
  sessionClock.start();
  if (!server.listen(QHostAddress::LocalHost,requested) && requested)
    server.listen(QHostAddress::LocalHost,0);
  auto browser = new QPushButton(server.isListening() ?
      QString("Open http://127.0.0.1:%1/").arg(port()) : server.errorString());
  browser->setEnabled(server.isListening());
  auto web = new QPushButton("Open Sprinkl web app");
  web->setEnabled(server.isListening());
  auto dashboards=row();
  dashboards->addWidget(web);
  dashboards->addWidget(browser);
  connect(web,&QPushButton::clicked,this,[this]{
    QDesktopServices::openUrl(QUrl(QString("http://127.0.0.1:%1/app/").arg(port())));
  });
  connect(browser,&QPushButton::clicked,this,[this]{
    QDesktopServices::openUrl(QUrl(QString("http://127.0.0.1:%1/").arg(port())));
  });
  pumpomat::WebConfig config;
  if (files.loadWeb(config)) access.init(config,true);
  passwordBox=new QLineEdit(password());
  passwordBox->setObjectName("webPassword");
  passwordBox->setReadOnly(true);
  passwordBox->setEchoMode(QLineEdit::Password);
  auto credentials=new QHBoxLayout;
  credentials->addWidget(passwordBox,1);
  auto copy=new QPushButton("Copy");
  credentials->addWidget(copy);
  connect(copy,&QPushButton::clicked,this,[this]{ QApplication::clipboard()->setText(password()); });
  form->addRow("Web password",credentials);
  auto controls=row();
  accessTime=new QLabel;
  controls->addWidget(accessTime,1);
  pairing=new QPushButton("Pair this PC");
  controls->addWidget(pairing);
  connect(pairing,&QPushButton::clicked,this,[this]{
    access.pair(sessionClock.elapsed());
    syncAccess();
    QDesktopServices::openUrl(QUrl(QString::fromLatin1(sim.wifiUi.web.url)));
  });
  auto revoke=new QPushButton("Disconnect all");
  revoke->setObjectName("disconnectAll");
  controls->addWidget(revoke);
  connect(revoke,&QPushButton::clicked,this,[this]{ access.revoke(); syncAccess(); });
  auto links = row();
  wifi = toggle(links,"Wi-Fi");
  internet = toggle(links,"Internet");
  ntpUp = toggle(links,"NTP");
  railway = toggle(links,"Railway");
  auto faults = row();
  fail = toggle(faults,"Fail requests",false);
  faults->addWidget(new QLabel("Added latency"));
  latency = new QSpinBox;
  latency->setObjectName("latency");
  latency->setRange(0,5000);
  latency->setSuffix(" ms");
  faults->addWidget(latency);
  title("Controller clock");
  form->addRow(timeText = new QLabel);
  auto clockLine = row();
  accelerate = toggle(clockLine,"Follow simulation speed",true);
  auto manual = new QDateTimeEdit;
  manual->setTimeZone(QTimeZone::UTC);
  manual->setMinimumDate(QDate(1970,1,1));
  manual->setDateTime(QDateTime::currentDateTimeUtc());
  manual->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
  clockLine->addWidget(manual);
  auto apply = new QPushButton("Set UTC");
  clockLine->addWidget(apply);
  connect(apply,&QPushButton::clicked,this,[this,manual]{
    setClock(manual->dateTime().toSecsSinceEpoch(),accelerate->isChecked());
    syncText->setText("Manual UTC");
  });
  connect(accelerate,&QCheckBox::toggled,this,[this](bool on){
    updateClock();
    setClock(sim.network().utc,on);
  });
  auto source = row();
  source->addWidget(host = new QLineEdit("pool.ntp.org"));
  auto sync = new QPushButton("Sync NTP");
  source->addWidget(sync);
  connect(sync,&QPushButton::clicked,this,[this]{ syncTime(host->text().trimmed()); });
  form->addRow(syncText = new QLabel("Windows time until manual set or NTP sync"));
  title("Outbound REST");
  form->addRow("Endpoint",url = new QLineEdit);
  url->setObjectName("endpoint");
  url->setPlaceholderText("https://your-service.example/api/exchange");
  form->addRow("Bearer token",token = new QLineEdit);
  token->setEchoMode(QLineEdit::Password);
  token->setObjectName("token");
  auto cloud = row();
  periodic = toggle(cloud,"Every 30 seconds",false);
  auto send = new QPushButton("Exchange now");
  cloud->addWidget(send);
  connect(send,&QPushButton::clicked,this,&NetworkHost::exchange);
  form->addRow(cloudText = new QLabel("Inactive. Endpoint and token stay in memory."));
  cloudText->setObjectName("cloudResult");
  cloudText->setWordWrap(true);
  virtualWifi=new WifiPanel(settingsDir);
  tabs->addTab(virtualWifi,"Virtual Wi-Fi");
  setMinimumWidth(570);
  connect(&server,&QTcpServer::newConnection,this,[this]{
    while (server.hasPendingConnections()) acceptClient(server.nextPendingConnection());
  });
  connect(&ntp,&QUdpSocket::connected,this,[this]{
    QByteArray packet(48,0);
    packet[0]=0x23;
    packet.replace(40,8,nonce);
    ntp.write(packet);
  });
  connect(&ntp,&QUdpSocket::readyRead,this,[this]{
    updateClock();
    while (ntp.hasPendingDatagrams()) {
      const auto data = ntp.receiveDatagram(512).data();
      if (nonce.isEmpty() || data.size()<48 || (data[0]&7)!=4 || (data[0]&0xc0)==0xc0 ||
          (data[0]&0x38)<0x18 || uchar(data[1])<1 || uchar(data[1])>15 ||
          data.mid(24,8)!=nonce) continue;
      qint64 seconds = qFromBigEndian<quint32>(data.constData()+40);
      if (!seconds) continue;
      seconds -= 2208988800LL;
      if (seconds<0) seconds+=4294967296LL; // NTP era rollover in 2036.
      if (!wan() || !ntpUp->isChecked()) continue;
      setClock(seconds,accelerate->isChecked());
      ntpSynced=true;
      syncText->setText("Synchronized from NTP");
      nonce.clear();
      ntp.abort();
      return;
    }
  });
  auto tick = new QTimer(this);
  connect(tick,&QTimer::timeout,this,&NetworkHost::updateClock);
  tick->start(200);
  auto upload = new QTimer(this);
  connect(upload,&QTimer::timeout,this,[this]{ if (periodic->isChecked()) exchange(); });
  upload->start(30000);
  setClock(QDateTime::currentSecsSinceEpoch(),true);
}

bool NetworkHost::online() const {
  return wifi->isChecked() && virtualWifi->online() && sim.board().logicOk() && !sim.frozen() && !fail->isChecked();
}
bool NetworkHost::wan() const { return online() && internet->isChecked(); }

void NetworkHost::setClock(qint64 seconds, bool simulated) {
  ntpSynced=false;
  anchor=seconds;
  virtualTime=simulated;
  elapsed.start();
  const QSignalBlocker guard(accelerate);
  accelerate->setChecked(simulated);
  sim.setClock(seconds,simulated);
  if (generation!=sim.bootId()) access.revoke();
  generation=sim.bootId();
  updateClock();
}

void NetworkHost::resetClock(qint64 seconds) {
  nonce.clear();
  ntp.abort();
  setClock(seconds,true);
  syncText->setText("Clock reset to Windows time");
}

void NetworkHost::followSimulation() {
  // Let the checkbox handler preserve the current time when switching modes.
  if (!virtualTime) accelerate->setChecked(true);
}

void NetworkHost::syncAccess() {
  updates.poll(sim,access,online(),sessionClock.elapsed());
  if (accessRevision!=access.revision) {
    review.clear();
    settingsTicket.clear();
    passwordBox->setText(password());
    accessRevision=access.revision;
  }
  const auto address="127.0.0.1:"+QByteArray::number(port());
  const auto view=access.view(sessionClock.elapsed(),online() ? address.constData() : "");
  if (pumpomat::webChanged(view,sim.wifiUi.web)) ++sim.wifiUi.revision;
  sim.wifiUi.web=view;
  pairing->setEnabled(view.enabled && online());
  accessTime->setText(!view.ready ? "Access storage error" : !view.enabled ? "Web server off" :
    QString("%1 session(s) / %2").arg(view.clients).arg(view.locked ? "Password" : "Public view"));
}

void NetworkHost::updateClock() {
  pumpomat::webAction(access,sim.wifiUi.pending,sessionClock.elapsed(),true);
  virtualWifi->updateRadio(sim.bootId(),sim.board().logicOk() && !sim.frozen() && wifi->isChecked());
  auto& n = sim.network();
  if (!online() || !sim.playing()) { review.clear(); settingsTicket.clear(); }
  if (generation!=sim.bootId()) {
    // A power cycle can reset virtual time to zero. Never subtract across boots.
    generation=sim.bootId();
    access.revoke();
    ntpSynced=false;
    nonce.clear();
    ntp.abort();
    anchor=QDateTime::currentSecsSinceEpoch();
    sim.setClock(anchor,virtualTime);
    elapsed.start();
    syncText->setText("Clock reset to Windows time");
  }
  // A new station session must earn its own sync indication. The controller
  // clock continues running through an outage, independently of that badge.
  if (!virtualWifi->online() || !wifi->isChecked()) ntpSynced=false;
  if (!nonce.isEmpty() && (!wan() || !ntpUp->isChecked())) {
    nonce.clear();
    ntp.abort();
    syncText->setText("Time server unavailable. Previous clock retained.");
  }
  const auto before=sim.wifiUi.web;
  virtualWifi->syncDisplay(sim.wifiUi,internet->isChecked(),ntpSynced);
  sim.wifiUi.web=before;
  syncAccess();
  sim.forecast.routerOnline=wan();
  if (!virtualTime) n.utc=anchor+elapsed.elapsed()/1000;
  timeText->setText(QDateTime::fromSecsSinceEpoch(n.utc+60*n.offsetMinutes(),Qt::UTC)
    .toString("ddd yyyy-MM-dd  HH:mm:ss")+"   "+QString::fromLatin1(n.zoneName()));
}

void NetworkHost::syncTime(QString name, quint16 port) {
  ntp.abort();
  nonce.clear();
  if (!wan() || !ntpUp->isChecked() || name.isEmpty()) {
    syncText->setText("Time server unavailable");
    return;
  }
  syncText->setText("Waiting for NTP...");
  const auto random=QRandomGenerator::system()->generate64();
  nonce=QByteArray(reinterpret_cast<const char*>(&random),8);
  QTimer::singleShot(latency->value(),this,[this,name,port,id=nonce]{
    if (nonce!=id || !wan() || !ntpUp->isChecked()) return;
    ntp.connectToHost(name,port);
  });
  QTimer::singleShot(latency->value()+5000,this,[this,id=nonce]{
    if (nonce!=id) return;
    nonce.clear();
    ntp.abort();
    syncText->setText("NTP timed out. Previous clock retained.");
  });
}

void NetworkHost::acceptClient(QTcpSocket* socket) {
  if (clients>=16) { socket->abort(); socket->deleteLater(); return; }
  ++clients;
  connect(socket,&QTcpSocket::disconnected,this,[this]{--clients;});
  socket->setReadBufferSize(8193);
  connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
  QTimer::singleShot(10000,socket,&QTcpSocket::abort);
  connect(socket,&QTcpSocket::readyRead,this,[this,socket,boot=sim.bootId()]{
    if (socket->property("answered").toBool()) return;
    if (socket->bytesAvailable()>8192) { socket->abort(); return; }
    const auto data = socket->peek(8192);
    const auto end=data.indexOf("\r\n\r\n");
    if (end<0) return;
    // Do not dispatch a partial binary POST. One bounded request per socket.
    const auto head=data.left(end);
    const bool firmware=head.startsWith("POST /api/v1/ota/");
    auto reject=[&](int code) {
      socket->setProperty("answered",true);
      socket->write("HTTP/1.1 "+QByteArray::number(code)+" Error\r\nConnection: close\r\nContent-Length: 0\r\n\r\n");
      socket->disconnectFromHost();
    };
    unsigned length=0;
    bool seen=false;
    for (const auto& line:head.split('\n')) {
      const auto colon=line.indexOf(':');
      if (colon<0) continue;
      const auto name=line.left(colon).trimmed().toLower();
      if (name=="transfer-encoding") return reject(400);
      if (name!="content-length") continue;
      const auto value=line.mid(colon+1).trimmed();
      length=value.toUInt();
      if (seen || value!=QByteArray::number(length)) return reject(400);
      seen=true;
    }
    if (length>sil::VirtualOta::chunkBytes || end+4+length>8192) return reject(413);
    if (length && !firmware) return reject(400);
    if (data.size()<end+4+length) return;
    if (data.size()!=end+4+length) return reject(400);
    socket->setProperty("answered",true);
    socket->readAll();
    QTimer::singleShot(latency->value(),socket,[this,socket,data,boot]{
      if (socket->state()!=QAbstractSocket::ConnectedState) return;
      if (boot!=sim.bootId()) { socket->abort(); return; }
      answer(socket,data);
    });
  });
}

int WaterReview::post(pumpomat::Network& net,const QByteArray& action,const QByteArray& id,
                      quint64 boot,qint64 now,QByteArray& body) {
  if (action=="stop") {
    clear();
    if (!net.manualBusy && !net.draining && net.pending!=pumpomat::Command::Water &&
        net.pending!=pumpomat::Command::TimedWater) return 409;
    return net.post("/api/stop",true);
  }
  if (action=="start" || action=="cancel") {
    if (ticket.isEmpty() || ticket!=id) return 409;
    clear(); // Consume before dispatch, including failed attempts.
    if (action=="cancel") return 200;
    if (boot!=generation || now>=expires || epoch!=net.manualEpoch ||
        limit!=net.runLimit || timing!=net.drainMsPerL) return 409;
    return net.post(path.constData(),true);
  }
  if (!action.startsWith("review/")) return 404;
  const auto parts=action.split('/');
  if (parts.size()!=3 || (parts[1]!="metered" && parts[1]!="timed") ||
      parts[2].size()>4 || parts[2].startsWith('0') || action.contains('\0')) return 400;
  const bool timed=parts[1]=="timed";
  const QByteArray candidate=(timed ? "/api/water/timed/" : "/api/water/")+parts[2];
  // Validate on a disposable copy. Only the confirmed request touches the queue.
  auto check=net;
  const int code=check.post(candidate.constData(),true);
  if (code!=202) return code;
  ticket=QUuid::createUuid().toByteArray(QUuid::Id128);
  path=candidate;
  generation=boot;
  epoch=net.manualEpoch;
  limit=net.runLimit;
  timing=net.drainMsPerL;
  expires=now+30000;
  body="{\"id\":\""+ticket+"\",\"litres\":"+QByteArray::number(check.pendingLitres)+
       ",\"timed\":"+(timed ? "true" : "false")+",\"expiresMs\":30000}";
  return 200;
}

// Only the active pump-out mode is editable. Keep calibration, protection,
// weather and the inactive pump-out value from the controller snapshot.
static QJsonObject targetInfo(const pumpomat::Application& app,const pumpomat::MeterSettings& s) {
  const auto t=app.weeklyTarget(s);
  using Target=pumpomat::Et0Target;
  return {{"source",t.source==Target::Calculated ? "automatic" : t.source==Target::Fallback ? "fallback" : "manual"},
          {"total100",int(t.total100)},{"target",int(t.target)},{"capped",t.capped},
          {"weather",bool(s.weather.enabled && s.weather.valid())}};
}

static QJsonObject scheduleFields(const pumpomat::MeterSettings& s) {
  const auto& w=s.weekly;
  const auto& r=s.rain;
  return {{"enabled",int(w.enabled)},{"depth",int(w.depth)},{"target",int(w.target)},
          {"et0Mode",int(s.et0.mode)},{"et0Factor",int(s.et0.factorPercent)},{"et0Maximum10",int(s.et0.maximum10)},
          {"days",int(w.days)},{"minute",int(w.minute)},{"rain",int(w.rain)},
          {"runLimit",int(s.runLimit)},{"pumpOut",int(s.rainSetting())},
          {"collectArea10",int(r.collectArea10)},{"waterArea10",int(r.waterArea10)},
          {"retentionPermille",int(r.retentionPermille)},{"memoryDays",int(r.memoryDays)},
          {"cap10",int(r.cap10)},{"minimum10",int(r.minimum10)}};
}

static const char* parseSchedule(QJsonObject fields,pumpomat::MeterSettings& s) {
  for (auto v:fields)
    if (v.toInt(-1)<0) return "Expected whole numbers";
  auto& w=s.weekly;
  auto& r=s.rain;
  w.enabled=fields.take("enabled").toInt();
  w.depth=fields.take("depth").toInt();
  const int mode=fields.take("et0Mode").toInt(-1);
  const int factor=fields.take("et0Factor").toInt(-1);
  const int maximum=fields.take("et0Maximum10").toInt(-1);
  if (mode<0 || mode>1 || factor<50 || factor>120 || maximum<1 || maximum>9999)
    return "Invalid ET0 settings";
  s.et0.mode=static_cast<pumpomat::Et0Policy::Mode>(mode);
  s.et0.factorPercent=factor;
  s.et0.maximum10=maximum;
  w.target=fields.take("target").toInt();
  w.days=fields.take("days").toInt();
  w.minute=fields.take("minute").toInt();
  w.rain=fields.take("rain").toInt();
  s.runLimit=fields.take("runLimit").toInt();
  (s.outlet ? s.rainLitres : s.rainTimeout)=fields.take("pumpOut").toInt();
  r.collectArea10=fields.take("collectArea10").toInt();
  r.waterArea10=fields.take("waterArea10").toInt();
  r.retentionPermille=fields.take("retentionPermille").toInt();
  r.memoryDays=fields.take("memoryDays").toInt();
  r.cap10=fields.take("cap10").toInt();
  r.minimum10=fields.take("minimum10").toInt();
  if (!fields.isEmpty() || !r.valid() || s.rainSetting()>(s.outlet ? s.maxRain : s.maxTimeout))
    return "Check rain and pump-out settings";
  if (!s.inlet && !s.usableMl) return "Set usable tank";
  return s.weeklyError();
}

static QJsonObject statisticsTotals(const pumpomat::StatsTotals& totals) {
  using namespace pumpomat;
  QJsonObject result{{"activeDays",int(totals.activeDays)},{"partial",totals.partial},
                     {"gaps",bool(totals.flags&MissingCoverage)},{"lawnUm",double(totals.lawnUm())},
                     {"manualTargetUm",double(totals.manualTargetUm)},{"et0Um",double(totals.et0Um)},
                     {"referenceDays",int(totals.referenceDays)},{"et0Days",int(totals.et0Days)},
                     {"periodDays",int(totals.periodDays)},{"mode",totals.modeName()},
                     {"savedPermille",totals.savedPermille()}};
  static const char* const names[]={"manual","scheduled","saved","pumpOut","rain","tap","demand"};
  static_assert(sizeof(names)/sizeof(*names)==statCount);
  for (unsigned i=0;i<statCount;++i) {
    const auto& a=totals.amounts[i];
    result[names[i]]=QJsonObject{{"ml",double(a.ml)},{"um",double(a.um)},{"estimated",a.estimated}};
  }
  return result;
}

// Use a private TFT view for each GET. Reading history never moves the panel's
// selection, flushes events or changes the controller's logging schedule.
static int statisticsPage(sil::Runtime& sim,const QByteArray& path,QByteArray& body) {
  using namespace pumpomat;
  const auto parts=path.split('/');
  if (parts.size()!=6 || parts[5].size()!=1 || parts[5][0]<'0' || parts[5][0]>'9') return 400;
  const int page=parts[5][0]-'0';
  StatsView view;
  if (parts[4]=="day") view.period=StatsPeriod::Day;
  else if (parts[4]=="week") view.period=StatsPeriod::Week;
  else if (parts[4]=="month") view.period=StatsPeriod::Month;
  else if (parts[4]=="year") view.screen=StatsView::Year;
  else return 400;
  const bool year=view.screen==StatsView::Year;
  const unsigned count=year ? 1 : view.limit()+1;
  const unsigned width=year ? 1 : view.columns();
  const unsigned offset=page*width;
  if (offset>=count) return 400;
  const unsigned size=qMin(width,count-offset);
  view.latest();
  // A final short page uses a complete TFT window and drops the overlap.
  view.offset=offset+size-width;
  auto* app=sim.scheduleController();
  if (!app) return 503;
  const auto today=app->statisticsDay(); // Controller-local date, including the saved zone.
  app->readStatistics(view);
  QJsonObject data{{"page",page},{"pages",int((count+width-1)/width)},{"today",int(today)},
                   {"pending",app->statisticsPending()},{"warning",app->statisticsWarning()}};
  QJsonArray bars;
  if (view.result!=StatsResult::Ok) {
    data["state"]=!today ? "clock" : view.result==StatsResult::Corrupt ? "corrupt" : "unavailable";
  } else {
    data["state"]="ready";
    if (year) {
      auto item=statisticsTotals(view.detail);
      item["year"]=int(CalendarYear(today).year);
      bars.append(item);
    } else {
      for (unsigned i=0;i<size;++i) {
        const auto& bar=view.bars[i];
        auto item=statisticsTotals(bar.totals);
        item["year"]=int(bar.year);
        item["month"]=int(bar.month);
        item["day"]=int(bar.day);
        item["week"]=int(bar.week);
        item["outside"]=bar.outside;
        bars.append(item);
      }
      if (view.period==StatsPeriod::Week) {
        if (!page && view.averageAvailable) data["averageUm"]=double(view.averageUm);
      }
    }
  }
  data["bars"]=bars;
  body=QJsonDocument(data).toJson(QJsonDocument::Compact);
  return 200;
}

static QJsonObject weatherData(const sil::Runtime& sim,const pumpomat::Application& app) {
  const auto& cfg=app.forecastSettings().weather;
  const auto& snapshot=app.weatherSnapshot();
  const auto& net=sim.network();
  const auto& source=sim.forecast;
  pumpomat::ForecastChart chart{};
  const auto state=snapshot.chart(cfg.policy(),net.utc,chart);
  const auto eligible=snapshot.evaluate(cfg.policy(),net.utc,net.utc);
  QJsonArray blocks;
  auto local=[&](unsigned i){
    const auto utc=net.utc+i*pumpomat::ForecastChart::hours*3600;
    return snapshot.hasZone() ? snapshot.localTime(utc) : net.localTime(utc);
  };
  for (unsigned i=0;i<chart.count;++i) {
    const auto& b=chart.blocks[i];
    blocks.append(QJsonObject{{"start",double(local(i))},{"end",double(local(i+1))},
        {"totalUm",double(b.totalUm)},{"eligibleUm",double(b.eligibleUm)},{"peakPop",int(b.peakPop)}});
  }
  bool dst=false;
  pumpomat::LocalZone::offset(pumpomat::LocalZone::find(net.zoneName()),net.utc,&dst);
  return {{"zoneChoice",cfg.automatic() ?
                         QStringLiteral("location") : QString::fromLatin1(net.zoneName())},
          {"zonePending",cfg.zoneMode==cfg.Pending},{"daylight",dst},
          {"rulesCovered",pumpomat::LocalZone::covered(net.utc)},
          {"enabled",bool(cfg.enabled)},{"hours",int(cfg.hours)},{"minimumPop",int(cfg.minimumPop)},
          {"latitudeE6",cfg.located() ? QJsonValue(int(cfg.latitude)) : QJsonValue::Null},
          {"longitudeE6",cfg.located() ? QJsonValue(int(cfg.longitude)) : QJsonValue::Null},
          {"live",source.live()},{"provider",QString::fromLatin1(source.ui.state)},
          {"canRefresh",bool(cfg.enabled && net.utc>0 && source.configured && source.connected() &&
                             !source.busy && !source.ui.refresh && sim.playing())},
          {"state",QString::fromLatin1(pumpomat::Network::forecastState(state))},
          {"locationTime",snapshot.hasZone()},{"ageMinutes",int(chart.ageMinutes)},
          {"eligibleUm",eligible.ready() ? double(eligible.rainUm) : -1.0},
          {"totalUm",double(chart.totalUm)},{"blocks",blocks}};
}

static const char* parseWeather(const QJsonObject& fields,pumpomat::WeatherSettings& w) {
  if (fields.contains("zoneChoice")) {
    const auto choice=fields["zoneChoice"].toString().toUtf8();
    if (choice=="location") {
      if (!w.enabled || !w.located()) return "Enable Open-Meteo to use Location";
      if (!w.automatic()) w.locate();
    } else {
      if (choice.contains(char(0)) || !pumpomat::LocalZone::find(choice.constData())) return "Unknown time zone";
      w.zoneMode=w.Manual;
      qstrncpy(w.zone,choice.constData(),sizeof(w.zone));
    }
    return nullptr;
  }
  const auto lat=fields["latitudeE6"],lon=fields["longitudeE6"];
  const bool blank=lat.isNull() && lon.isNull();
  if (!fields["enabled"].isBool() || (!blank && (!lat.isDouble() || !lon.isDouble())))
    return "Check location";
  const auto old=w;
  w.setEnabled(fields["enabled"].toBool());
  w.hours=fields["hours"].toInt(-1);
  w.minimumPop=fields["minimumPop"].toInt(-1);
  w.latitude=lat.isNull() ? w.unset : lat.toInt(90000001);
  w.longitude=lon.isNull() ? w.unset : lon.toInt(180000001);
  const bool moved=w.latitude!=old.latitude || w.longitude!=old.longitude;
  if (moved && w.automatic()) w.locate();
  if ((!lat.isNull() && !w.located()) || !w.valid()) return "Check location, hours and probability";
  return nullptr;
}

static QJsonObject setupFields(const pumpomat::MeterSettings& s) {
  return {{"brightness",int(s.screen.brightness)},{"sleep",int(s.screen.minutes)},
          {"inlet",s.inlet},{"outlet",s.outlet},{"inletPpl",int(s.inletPpl)},{"outletPpl",int(s.outletPpl)},
          {"fill",int(s.timing.fill)},{"drain",int(s.timing.drain)},{"usableMl",int(s.usableMl)},
          {"seconds",int(s.seconds)},{"timeoutFactor",int(s.timeoutFactor)},
          {"rainMinutes",int(s.protection.rainMinutes)},{"offLitres",int(s.protection.offLitres)}};
}

static const char* parseSetup(const QJsonObject& d,pumpomat::MeterSettings& s) {
  using namespace pumpomat;
  auto number=[&](const char* key,unsigned& target,unsigned lo,unsigned hi) {
    const int n=d[key].toInt(-1);
    if (n<0 || unsigned(n)<lo || unsigned(n)>hi) return false;
    target=unsigned(n);
    return true;
  };
  if (!number("brightness",s.screen.brightness,1,100) || !number("sleep",s.screen.minutes,0,10))
    return "Check brightness and sleep time.";
  if (!d["inlet"].isBool() || !d["outlet"].isBool() ||
      !number("inletPpl",s.inletPpl,1,MeterSettings::maxPpl) ||
      !number("outletPpl",s.outletPpl,1,MeterSettings::maxPpl) ||
      !number("fill",s.timing.fill,1,FlowTiming::maximum) ||
      !number("drain",s.timing.drain,1,FlowTiming::maximum) ||
      !number("usableMl",s.usableMl,0,MeterSettings::maxUsableMl))
    return "Check meter and tank calibration.";
  if (!number("seconds",s.seconds,1,MeterSettings::maxDelay) ||
      !number("timeoutFactor",s.timeoutFactor,TimeoutFactor::minimum,TimeoutFactor::maximum) ||
      TimeoutFactor::validated(s.timeoutFactor)!=s.timeoutFactor ||
      !number("rainMinutes",s.protection.rainMinutes,1,ProtectionSettings::unlimitedMinutes) ||
      !number("offLitres",s.protection.offLitres,1,ProtectionSettings::maxLitres))
    return "Check protection limits.";
  s.inlet=d["inlet"].toBool();
  s.outlet=d["outlet"].toBool();
  if ((!s.inlet || s.timedWeekly()) && !s.usableMl) return "Calibrate the tank first.";
  return s.weekly.enabled || s.et0.mode==pumpomat::Et0Policy::Automatic ? s.weeklyError() : nullptr;
}

int NetworkHost::settingsRequest(const QByteArray& resource,const QByteArray& action,const QByteArray& fields,
                                 const QByteArray& id,QByteArray& body) {
  auto respond=[&](int code,const QJsonObject& result) {
    body=QJsonDocument(result).toJson(QJsonDocument::Compact);
    return code;
  };
  auto* app=sim.scheduleController();
  if (!app) return 503;
  const auto revision=QByteArray::number(sim.bootId())+"-"+QByteArray::number(app->scheduleVersion())+
                      "-"+QByteArray::number(app->lastWateringDay());
  const bool weather=resource=="weather", setup=resource=="setup";
  const auto& saved=app->forecastSettings();
  if (setup && action=="read")
    return respond(200,{{"revision",QString::fromLatin1(revision)},{"settings",setupFields(saved)},
                        {"panel",QString::fromLatin1(app->maintenanceState())},
                        {"fillLimitMs",double(saved.maxOnMs(saved.timing.fill))},
                        {"drainLimitMs",double(saved.maxOnMs(saved.timing.drain))}});
  if (resource=="alerts") {
    const auto& log=app->alertHistory();
    const auto version=revision+"-"+QByteArray::number(log.revision())+"-";
    QJsonArray events;
    for (unsigned age=0;age<log.size();++age) {
      const auto& e=log.at(age);
      const auto token=version+QByteArray::number(age);
      if (action=="ack") {
        if (id==token) return !sim.playing() ? 503 : app->acknowledgeWeb(age) ? 200 : 409;
        continue;
      }
      char when[64]={};
      e.formatTime(when,sizeof(when));
      events.append(QJsonObject{{"code",QString::fromLatin1(pumpomat::alertId(e.code))},
        {"text",QString::fromLatin1(e.text())},{"when",QString::fromLatin1(when)},{"active",e.active},
        {"action",e.canAck() ? "Acknowledge" : e.canClear() ? "Dismiss" : ""},
        {"id",QString::fromLatin1(token)}});
    }
    return action=="ack" ? 409 : respond(200,{{"events",events}});
  }
  if (weather && action=="read") {
    auto data=weatherData(sim,*app);
    data["revision"]=QString::fromLatin1(revision);
    return respond(200,data);
  }
  if (action=="read")
    return respond(200,{{"revision",QString::fromLatin1(revision)},{"settings",scheduleFields(saved)},
                        {"et0",targetInfo(*app,saved)},
                        {"metered",bool(saved.outlet)},{"debtMl",double(app->wateringDebt())/1000}});
  const auto now=sessionClock.elapsed();
  if (!sim.playing()) return 503;
  if (setup && action!="save" && action!="review") {
    using pumpomat::Page;
    const auto page=action=="calibrate" ? Page::Wizard : action=="clear-stats" ? Page::ClearStats :
                    action=="clear-rain" ? Page::ClearRain : action=="factory" ? Page::FactoryReset : Page::Home;
    if (id!=revision || !app->requestMaintenance(page)) return 409;
    settingsTicket.clear();
    review.clear();
    return 202;
  }
  if (weather && action=="refresh") {
    auto& source=sim.forecast;
    if (id!=revision || !source.configured || !saved.weather.enabled || !source.connected() ||
        sim.network().utc<=0 || source.busy || source.ui.refresh) return 409;
    source.request();
    return 202;
  }
  if (action=="save") {
    if (resource!=reviewedResource || settingsTicket.isEmpty() || settingsTicket!=id) return 409;
    settingsTicket.clear();
    if (revision!=settingsRevision || now>=settingsExpires) return 409;
    if (!app->scheduleIdle()) return 409;
    if (weather && candidateLive!=sim.forecast.live()) return 409;
    if (!app->saveSchedule(candidate)) return 500;
    review.clear();
    return 200;
  }
  if (action!="review") return 404;
  if (fields.size()>1024) return 400;
  auto draft=QJsonDocument::fromJson(fields).object();
  if (draft.size()!=(weather ? (draft.contains("zoneChoice") ? 2 : 6) : setup ? setupFields(saved).size()+1 : scheduleFields(saved).size()+1)) return 400;
  if (draft.take("revision").toString().toLatin1()!=revision) return 409;
  auto proposed=saved;
  if (const auto error=weather ? parseWeather(draft,proposed.weather) :
                       setup ? parseSetup(draft,proposed) : parseSchedule(draft,proposed))
    return respond(422,{{"error",QString::fromLatin1(error)}});
  if (!app->scheduleIdle()) return 409;
  reviewedResource=resource;
  candidateLive=sim.forecast.live();
  candidate=proposed;
  settingsRevision=revision;
  settingsTicket=QUuid::createUuid().toByteArray(QUuid::Id128);
  settingsExpires=now+30000;
  if (setup) return respond(200,{{"id",QString::fromLatin1(settingsTicket)},
      {"timed",proposed.timedWeekly()},{"pump",int(proposed.rainSetting())}});
  if (weather) return respond(200,{{"manualTarget",saved.et0.mode==pumpomat::Et0Policy::Automatic && !proposed.weather.enabled},
      {"manualFallback",saved.weather.automatic() && !proposed.weather.enabled},
      {"id",QString::fromLatin1(settingsTicket)},{"live",candidateLive}});
  const auto dose=app->previewSchedule(proposed);
  return respond(200,{{"id",QString::fromLatin1(settingsTicket)},{"day",int(dose.day)},{"et0",targetInfo(*app,proposed)},
      {"minute",int(dose.minute)},{"outcome",QString::fromLatin1(dose.status())},
      {"litres",int(dose.requestLitres)},{"nominal",int(dose.nominalLitres)},
      {"rainMl",double(dose.savedUl)/1000},{"forecastMl",double(dose.forecastUl)/1000},
      {"carryMl",double(dose.carryUl)/1000},{"timed",proposed.timedWeekly()},
      {"clearDebt",proposed.changesDemand(saved) && app->wateringDebt()!=0},
      {"enablePump",!saved.rainSetting() && proposed.rainSetting()!=0}});
}

void NetworkHost::answer(QTcpSocket* socket,const QByteArray& data) {
  const auto end=data.indexOf("\r\n\r\n");
  const auto head=data.left(end);
  const auto payload=data.mid(end+4);
  auto lines=head.split('\n');
  const auto request = lines.takeFirst().trimmed().split(' ');
  if (generation!=sim.bootId() || sim.wifiUi.pending!=pumpomat::WifiAction::None) updateClock();
  QByteArray authority, key, origin, requestId, fields, proof, replacement, remember, extra;
  QByteArray otaSize,otaOffset,contentType;
  bool ambiguous=false;
  for (const auto& line : lines) {
    auto name = line.left(line.indexOf(':')).toLower();
    auto value = line.mid(line.indexOf(':')+1).trimmed();
    QByteArray* field=name=="host" ? &authority : name=="x-pumpomat-key" ? &key :
                      name=="x-pumpomat-proof" ? &proof : name=="x-pumpomat-new" ? &replacement :
                      name=="x-pumpomat-remember" ? &remember : name=="origin" ? &origin : name=="x-pumpomat-request" ? &requestId :
                      name=="x-pumpomat-size" ? &otaSize : name=="x-pumpomat-offset" ? &otaOffset :
                      name=="content-type" ? &contentType : name=="x-pumpomat-settings" ? &fields : nullptr;
    if (field) {
      if (!field->isNull()) ambiguous=true;
      *field=value;
    }
  }
  QByteArray body="{}", type="application/json";
  const auto suffix = ":"+QByteArray::number(port());
  const auto now=sessionClock.elapsed();
  const bool viewer=key.isEmpty() && !access.locked();
  int code=404;
  if (!online() || !access.enabled()) code=503;
  else if (ambiguous || request.size()!=3 || head.contains('\0')) code=400;
  else if (authority!="127.0.0.1"+suffix && authority!="localhost"+suffix) code=403;
  else if (request[0]=="GET" && request[1]=="/") {
    code=200;
    type="text/html; charset=utf-8";
    body=pumpomat::Network::page();
  } else if (request[0]=="GET" && request[1].startsWith("/app/")) {
    // Only these public assets can be read without a session key.
    static const struct { const char* path; const char* type; } assets[]={
      {"/app/","text/html; charset=utf-8"},{"/app/app.css","text/css; charset=utf-8"},
      {"/app/app.js","text/javascript; charset=utf-8"},{"/app/garden.svg","image/svg+xml"}
    };
    for (const auto& asset:assets) {
      if (request[1]!=asset.path) continue;
      QFile file(request[1]=="/app/" ? QStringLiteral(":/app/index.html") : ":"+QString::fromLatin1(asset.path));
      if (!file.open(QIODevice::ReadOnly)) { code=500; break; }
      type=asset.type;
      body=file.readAll();
      code=200;
      break;
    }
  } else if ((!origin.isEmpty() || request[0]=="POST") && origin!="http://"+authority) code=403;
  // An unconfirmed trial can still roll back and revoke sessions again.
  // Report startup before challenging the uploader to sign in on the final boot.
  else if (request[1]=="/api/v1/ota/status" && sim.virtualOta() && !sim.network().ready) code=503;
  else if (request[0]=="POST" && request[1].startsWith("/api/v1/access/")) {
    const auto action=request[1].mid(sizeof("/api/v1/access/")-1);
    const char* issued=nullptr;
    code=access.request(action.constData(),key.constData(),proof.constData(),replacement.constData(),
                        remember=="1",now,issued);
    if (issued) extra=QByteArray("X-PumpoMat-Session: ")+issued+"\r\n";
    syncAccess();
  } else if (!viewer && !access.valid(key.constData(),now) &&
             (request[1].startsWith("/api/v1/") || access.verify(key.constData(),now)!=200)) code=403;
  else if (viewer && (request[0]!="GET" || !(request[1]=="/api/v1/info" || request[1]=="/api/v1/status" ||
           request[1]=="/api/status" || request[1].startsWith("/api/v1/stats/")))) code=403;
  else if (request[1].startsWith("/api/v1/ota/")) {
    const auto action=request[1].mid(sizeof("/api/v1/ota/")-1);
    const bool binary=action=="review" || action=="chunk";
    updates.poll(sim,access,online(),now);
    if (!access.locked() || viewer || !access.valid(key.constData(),now) || sim.wifiUi.setup()) code=403;
    else if (request[0]!=(action=="status" ? "GET" : "POST")) code=405;
    else if (binary && contentType!="application/octet-stream") code=415;
    else if ((!binary && !payload.isEmpty()) || (action!="review" && !otaSize.isEmpty()) ||
             (action!="chunk" && !otaOffset.isEmpty())) code=400;
    else code=updates.handle(sim,action,key,authority,requestId,otaSize,otaOffset,payload,now,body);
  } else if (request[0]=="GET") {
    updateClock();
    if (request[1].startsWith("/api/v1/stats/")) code=statisticsPage(sim,request[1],body);
    else if (request[1]=="/api/v1/schedule" || request[1]=="/api/v1/weather" ||
             request[1]=="/api/v1/setup" || request[1]=="/api/v1/alerts")
      code=settingsRequest(request[1].split('/').last(),"read",{},{},body);
    else {
      char json[pumpomat::Network::webBytes];
      code=sim.network().get(request[1].constData(),json,sizeof(json),true);
      if (code==200) body=json;
      if (code==200 && request[1]=="/api/v1/info") {
        auto info=QJsonDocument::fromJson(body).object();
        auto features=info["features"].toArray();
        if (viewer) features=QJsonArray{"status","home","stats"};
        if (!viewer && access.locked() && sim.virtualOta() && !sim.wifiUi.setup()) features.append("ota");
        info["features"]=features;
        info["role"]=viewer ? "viewer" : "operator";
        body=QJsonDocument(info).toJson(QJsonDocument::Compact);
      }
    }
  } else if (request[0]=="POST") {
    const QByteArray prefix="/api/v1/watering/";
    const auto parts=request[1].split('/');
    const auto resource=parts.value(3),op=parts.value(4);
    if (parts.size()==5 && request[1].startsWith("/api/v1/") &&
        (((resource=="setup" || resource=="schedule" || resource=="weather") && (op=="review" || op=="save")) ||
         (resource=="weather" && op=="refresh") || (resource=="alerts" && op=="ack") ||
         (resource=="setup" && (op=="calibrate" || op=="clear-stats" || op=="clear-rain" || op=="factory")))) {
      code=origin=="http://"+authority ? settingsRequest(resource,op,fields,requestId,body) : 403;
    } else if (request[1].startsWith(prefix)) {
      const auto action=request[1].mid(prefix.size());
      if (origin!="http://"+authority) code=403;
      else if (!sim.playing() && action!="stop" && action!="cancel") code=503;
      else if (action=="stop" && sim.scheduleController() && sim.scheduleController()->firmwareUpdate().pending())
        code=sim.network().post("/api/stop",true);
      else code=review.post(sim.network(),action,requestId,sim.bootId(),sessionClock.elapsed(),body);
    } else {
      if (request[1]=="/api/stop") review.clear();
      if (request[1]=="/api/test/enter" || request[1]=="/api/rearm" ||
          request[1].startsWith("/api/pump/") || request[1].startsWith("/api/valve/")) code=403;
      else code=sim.playing() ? sim.network().post(request[1].constData(),true) : 503;
    }
  }
  const QByteArray security=type=="text/html; charset=utf-8" && request.value(1)=="/app/" ?
      "Content-Security-Policy: default-src 'self'; object-src 'none'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n"
      "Referrer-Policy: no-referrer\r\n" : "";
  socket->write("HTTP/1.1 "+QByteArray::number(code)+" "+(code<300?"OK":"Error")+
    "\r\n"+security+extra+"X-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\nConnection: close\r\nContent-Type: "+
    type+"\r\nContent-Length: "+QByteArray::number(body.size())+"\r\n\r\n"+body);
  socket->disconnectFromHost();
}

void NetworkHost::exchange() {
  if (sending) return;
  const QUrl endpoint(url->text().trimmed(),QUrl::StrictMode);
  const auto secret = token->text().toUtf8();
  const bool local = endpoint.scheme()=="http" && endpoint.host()=="127.0.0.1";
  if (!endpoint.isValid() || endpoint.host().isEmpty() || !endpoint.userInfo().isEmpty() ||
      (!local && endpoint.scheme()!="https") || secret.isEmpty() ||
      secret.contains('\r') || secret.contains('\n')) {
    cloudText->setText("Use HTTPS and a bearer token. HTTP allowed only on 127.0.0.1.");
    return;
  }
  if (!wan() || !railway->isChecked() || !sim.playing() || !sim.network().ready) {
    cloudText->setText("Offline, starting or paused");
    return;
  }
  sending=true;
  cloudText->setText("Sending status...");
  QTimer::singleShot(latency->value(),this,[this,endpoint,secret,boot=sim.bootId()]{
    sendStatus(endpoint,secret,boot);
  });
}

void NetworkHost::sendStatus(const QUrl& endpoint,const QByteArray& secret,quint64 boot) {
  if (!wan() || !railway->isChecked() || !sim.playing() || boot!=sim.bootId()) {
    sending=false;
    cloudText->setText("Exchange cancelled");
    return;
  }
  updateClock();
  QNetworkRequest request(endpoint);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
  request.setTransferTimeout(8000);
  request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
  request.setRawHeader("Authorization","Bearer "+secret);
  char json[pumpomat::Network::statusBytes];
  if (!sim.network().status(json,sizeof(json))) {
    sending=false;
    cloudText->setText("Status too large");
    return;
  }
  auto reply = client.post(request,QByteArray(json));
  reply->setReadBufferSize(4096);
  QTimer::singleShot(10000,reply,[reply]{ if (!reply->isFinished()) reply->abort(); });
  connect(reply,&QNetworkReply::finished,this,[this,reply,boot]{
    reply->deleteLater();
    sending=false;
    if (!wan() || !railway->isChecked() || !sim.playing() || boot!=sim.bootId()) {
      cloudText->setText("Response discarded");
      return;
    }
    const auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->error()!=QNetworkReply::NoError) {
      cloudText->setText(QString("Exchange failed (HTTP %1, network error %2)").arg(code).arg(reply->error()));
      return;
    }
    QString result=QString("HTTP %1").arg(code);
    auto action=reply->rawHeader("X-PumpoMat-Command");
    if (code==200 && !action.isEmpty() && !action.contains('\0'))
      result+=QString(" / command %1").arg(action=="/api/stop" || action=="/api/zone/utc" ||
        action=="/api/zone/stockholm" ? sim.network().post(action.constData()) : 403);
    cloudText->setText(result);
  });
}
