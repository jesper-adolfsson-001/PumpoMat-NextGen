#include "NetworkHost.h"
#include "WifiPanel.h"
#include <QTabWidget>
#include <QCheckBox>
#include <QClipboard>
#include <QApplication>
#include <QDateTimeEdit>
#include <QDesktopServices>
#include <QFormLayout>
#include <QLabel>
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
    : QDialog(parent), sim(runtime) {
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
  deviceKey = QUuid::createUuid().toString(QUuid::Id128);
  if (!server.listen(QHostAddress::LocalHost,requested) && requested)
    server.listen(QHostAddress::LocalHost,0);
  auto browser = new QPushButton(server.isListening() ?
      QString("Open http://127.0.0.1:%1/").arg(port()) : server.errorString());
  browser->setEnabled(server.isListening());
  form->addRow(browser);
  connect(browser,&QPushButton::clicked,this,[this]{
    QDesktopServices::openUrl(QUrl(QString("http://127.0.0.1:%1/").arg(port())));
  });
  auto keyBox = new QLineEdit(deviceKey);
  keyBox->setReadOnly(true);
  auto credentials = new QHBoxLayout;
  credentials->addWidget(keyBox,1);
  auto copy = new QPushButton("Copy");
  credentials->addWidget(copy);
  connect(copy,&QPushButton::clicked,this,[this]{ QApplication::clipboard()->setText(deviceKey); });
  form->addRow("Browser key",credentials);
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

void NetworkHost::updateClock() {
  virtualWifi->updateRadio(sim.bootId(),sim.board().logicOk() && !sim.frozen() && wifi->isChecked());
  auto& n = sim.network();
  if (generation!=sim.bootId()) {
    // A power cycle can reset virtual time to zero. Never subtract across boots.
    generation=sim.bootId();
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
  virtualWifi->syncDisplay(sim.wifiUi,internet->isChecked(),ntpSynced);
  sim.forecast.routerOnline=wan();
  if (!virtualTime) n.utc=anchor+elapsed.elapsed()/1000;
  timeText->setText(QDateTime::fromSecsSinceEpoch(n.utc+60*n.offsetMinutes(),Qt::UTC)
    .toString("ddd yyyy-MM-dd  HH:mm:ss")+(n.stockholm ? "   Europe/Stockholm" : "   UTC"));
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
  socket->setReadBufferSize(8193);
  connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
  QTimer::singleShot(10000,socket,&QTcpSocket::abort);
  connect(socket,&QTcpSocket::readyRead,this,[this,socket,boot=sim.bootId()]{
    if (socket->property("answered").toBool()) return;
    if (socket->bytesAvailable()>8192) { socket->abort(); return; }
    const auto data = socket->peek(8192);
    if (!data.contains("\r\n\r\n")) return;
    socket->setProperty("answered",true);
    socket->readAll();
    QTimer::singleShot(latency->value(),socket,[this,socket,data,boot]{
      if (socket->state()!=QAbstractSocket::ConnectedState) return;
      if (boot!=sim.bootId()) { socket->abort(); return; }
      answer(socket,data);
    });
  });
}

void NetworkHost::answer(QTcpSocket* socket,const QByteArray& data) {
  auto lines = data.left(data.indexOf("\r\n\r\n")).split('\n');
  const auto request = lines.takeFirst().trimmed().split(' ');
  QByteArray authority, key;
  for (const auto& line : lines) {
    auto name = line.left(line.indexOf(':')).toLower();
    auto value = line.mid(line.indexOf(':')+1).trimmed();
    if (name=="host") authority=value;
    if (name=="x-pumpomat-key") key=value;
  }
  QByteArray body="{}", type="application/json";
  const auto suffix = ":"+QByteArray::number(port());
  int code=404;
  if (!online()) code=503;
  else if (request.size()!=3 || data.contains('\0')) code=400;
  else if (authority!="127.0.0.1"+suffix && authority!="localhost"+suffix) code=403;
  else if (request[0]=="GET" && request[1]=="/") {
    code=200;
    type="text/html; charset=utf-8";
    body=pumpomat::Network::page();
  } else if (key!=deviceKey.toLatin1()) code=403;
  else if (request[0]=="GET" && request[1]=="/api/status") {
    updateClock();
    char json[pumpomat::Network::statusBytes];
    sim.network().status(json,sizeof(json));
    body=json;
    code=200;
  } else if (request[0]=="POST") {
    code=sim.playing() ? sim.network().post(request[1].constData(),true) : 503;
  }
  socket->write("HTTP/1.1 "+QByteArray::number(code)+" "+(code<300?"OK":"Error")+
    "\r\nCache-Control: no-store\r\nX-Frame-Options: DENY\r\nConnection: close\r\nContent-Type: "+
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
  sim.network().status(json,sizeof(json));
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
      result+=QString(" / command %1").arg(sim.network().post(action.constData()));
    cloudText->setText(result);
  });
}
