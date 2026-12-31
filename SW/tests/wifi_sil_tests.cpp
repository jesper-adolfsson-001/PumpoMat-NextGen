#include "NetworkHost.h"
#include "Recorder.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLineEdit>
#include <QNetworkDatagram>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPushButton>
#include <QSpinBox>
#include <QTest>
#include <QtEndian>
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

using namespace sil;
using pumpomat::WifiError;
using pumpomat::WifiState;

int main(int argc,char** argv) {
  QApplication app(argc,argv);
  Recorder recorder;
  Runtime sim;
  MeterRecord record;
  record.rain.policy.minimum10=0;
  record.weather.enabled=1;
  record.weather.latitude=record.weather.longitude=0;
  sim.forecast.useLive(); // Test supplies transport completions explicitly.
  record.weekly.enabled=1;
  record.weekly.depth=0;
  record.weekly.target=30; // Monday, Wednesday and Friday, 10 L each.
  sim.configureMeters(record);
  NetworkHost host(sim,nullptr,0);
  CHECK(host.port() && !host.password().isEmpty());
  auto& net=sim.network();
  auto& ui=sim.wifiUi;
  auto click=[&](const char* id) {
    auto button=host.findChild<QPushButton*>(id);
    CHECK(button && button->isEnabled());
    button->click();
    host.updateClock();
  };
  auto toggle=[&](const char* id,bool value) {
    auto box=host.findChild<QCheckBox*>(id);
    CHECK(box);
    box->setChecked(value);
    host.updateClock();
  };
  auto join=[&](const char* ssid,const char* pass) {
    host.findChild<QComboBox*>("scanResults")->setCurrentText(ssid);
    auto input=host.findChild<QLineEdit*>("trialPassword");
    input->setText(pass);
    click("wifiConnect");
    CHECK(input->text().isEmpty());
  };
  QNetworkAccessManager client;
  client.setProxy(QNetworkProxy::NoProxy);
  QList<QByteArray> secrets={"garden-demo","plants-demo","bad-trial",host.password().toLatin1()};
  auto clean=[&](const QByteArray& data) {
    for (const auto& secret:secrets) CHECK(!secret.isEmpty() && !data.contains(secret));
  };
  auto request=[&](const char* path,int expected,bool post=false,QByteArray key={}) {
    QNetworkRequest req(QUrl(QString("http://127.0.0.1:%1").arg(host.port())+path));
    req.setRawHeader("X-PumpoMat-Key",key.isEmpty()?host.password().toLatin1():key);
    if (post) req.setRawHeader("Origin","http://127.0.0.1:"+QByteArray::number(host.port()));
    auto reply=post?client.post(req,QByteArray()):client.get(req);
    CHECK(QTest::qWaitFor([&]{return reply->isFinished();},2000));
    CHECK(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==expected);
    const auto body=reply->readAll();
    clean(body);
    if (!post && expected==200) CHECK(QJsonDocument::fromJson(body).object().contains("pump"));
    reply->deleteLater();
  };

  sim.play();
  host.setClock(0,true);
  toggle("virtualWifi",true);
  host.findChild<QSpinBox*>("Association")->setValue(0);
  host.findChild<QSpinBox*>("DHCP")->setValue(0);
  recorder.begin(sim,{{"capacity",65536}},[]{return QJsonObject{};});
  sim.advance(4200000);
  CHECK(net.weeklyEnabled && !net.utc && !sim.nextWateringUtc() && !net.manualBusy);
  join("Absent","bad-trial");
  CHECK(ui.setup() && ui.error==WifiError::Missing && ui.password[0]);
  secrets.append(ui.password);
  request("/api/water/10",503,true);
  join("Sprinkl Home","bad-trial");
  CHECK(ui.error==WifiError::Rejected);
  click("routerDhcp");
  join("Sprinkl Home","garden-demo");
  CHECK(ui.error==WifiError::Dhcp && !ui.saved);
  click("routerDhcp");
  join("Sprinkl Home","garden-demo");
  CHECK(ui.online() && ui.saved && !ui.password[0]);
  request("/api/water/10",403,true,secrets.last());
  CHECK(net.pending==pumpomat::Command::None && !sim.output(Output::Pump));

  // A failed replacement and cancel must recover the working LAN.
  join("Greenhouse","bad-trial");
  CHECK(ui.setup() && ui.saved && ui.error==WifiError::Rejected);
  secrets.append(ui.password);
  click("wifiCancel");
  CHECK(ui.online() && QByteArray(ui.ssid)=="Sprinkl Home");
  QUdpSocket clock;
  CHECK(clock.bind(QHostAddress::LocalHost,0));
  for (auto fault:{"Internet","NTP"}) {
    toggle(fault,false);
    host.syncTime("127.0.0.1",clock.localPort());
    request("/api/status",200);
    sim.advance(1000000);
    CHECK(!clock.hasPendingDatagrams() && !ui.synced && !net.utc && !net.manualBusy);
    toggle(fault,true);
  }

  CHECK(sim.forecast.requests==0); // Even an online station still needs valid time.
  constexpr qint64 monday=1736136000; // 05:00 Stockholm
  auto query=[&](QUdpSocket& server){
    host.syncTime("127.0.0.1",server.localPort());
    CHECK(QTest::qWaitFor([&]{return server.hasPendingDatagrams();},2000));
    return server.receiveDatagram();
  };
  auto answer=[&](QUdpSocket& server,const QNetworkDatagram& q,qint64 seconds) {
    CHECK(q.data().size()==48);
    QByteArray packet(48,0);
    packet[0]=0x24;
    packet[1]=2;
    packet.replace(24,8,q.data().mid(40,8));
    qToBigEndian<quint32>(quint32(seconds+2208988800LL),packet.data()+40);
    CHECK(server.writeDatagram(packet,q.senderAddress(),q.senderPort())==48);
  };
  // Keep the intentionally late reply on its own socket. Windows can
  // report an ICMP port-unreachable error on that socket's next read.
  QUdpSocket previous;
  CHECK(previous.bind(QHostAddress::LocalHost,0));
  const auto stale=query(previous);
  toggle("Internet",false);
  toggle("Internet",true);
  answer(previous,stale,monday);
  QTest::qWait(50);
  CHECK(!net.utc && !ui.synced);
  answer(clock,query(clock),monday-2);
  CHECK(QTest::qWaitFor([&]{return net.utc==monday-2;},2000));
  host.updateClock();
  sim.advance(100000);
  CHECK(ui.synced && sim.nextWateringUtc()==monday);
  const auto lost=sim.forecast.ticket();
  CHECK(lost && sim.forecast.requests==1);
  toggle("Internet",false);
  sim.advance(2000000);
  CHECK(!ui.internet && net.weeklyJob && net.requested==10 && sim.output(Output::Pump));
  CHECK(!sim.forecast.ticket() && sim.forecast.failures==1);
  sim.pulse(Meter::Outlet,900);
  sim.advance(10000);
  CHECK(net.delivered==2000);
  click("routerPower");
  CHECK(ui.state==WifiState::Retry && !ui.setup());
  request("/api/stop",503,true);
  sim.advance(1000000);
  CHECK(sim.output(Output::Pump) && net.delivered==2000 && net.utc==monday+1);
  sim.pulse(Meter::Outlet,3600);
  sim.advance(1200000);
  CHECK(!sim.output(Output::Pump) && !sim.output(Output::Valve) && !net.manualBusy);
  CHECK(sim.savedMeters().last.outcome==pumpomat::Occurrence::Done);
  CHECK(sim.savedMeters().last.deliveredMl==10000);
  // Local accounting must finish while disconnected and survive reconnection.
  auto checkMonday=[&] {
    pumpomat::StatsTotals totals;
    pumpomat::StatsHistory history(sim.statsStorage());
    const auto day=unsigned(monday/86400);
    CHECK(history.period(day,day,pumpomat::StatsPeriod::Day,totals)==pumpomat::StatsResult::Ok);
    CHECK(totals[pumpomat::Stat::Demand].ml==10000 && totals[pumpomat::Stat::Scheduled].ml==10000);
    CHECK(!totals[pumpomat::Stat::Saved].ml && !totals[pumpomat::Stat::Manual].ml);
    CHECK(!sim.savedMeters().debtUl && (totals.flags&pumpomat::Completed));
  };
  checkMonday();
  const auto writes=sim.savedStats().writes;
  click("routerPower");
  toggle("Internet",true);
  CHECK(QTest::qWaitFor([&]{return ui.online();},4000));
  CHECK(!ui.synced && net.utc==monday+2);
  request("/api/status",200);
  sim.advance(10000);
  const auto recovered=sim.forecast.ticket();
  CHECK(recovered && recovered!=lost);
  sim.forecast.receive(lost,pumpomat::RainForecast{},net.utc,"Late");
  CHECK(sim.forecast.ticket()==recovered);
  sim.forecast.receive(recovered,pumpomat::RainForecast{},net.utc,"TLS error");
  sim.advance(16000000);
  CHECK(sim.forecast.failures==2 && !sim.forecast.busy && sim.forecast.rainUm<0);
  CHECK(!net.manualBusy && sim.nextWateringUtc()==monday+2*86400);
  checkMonday();
  CHECK(sim.savedStats().writes==writes);

  // The flow interlock must still shut down a manually started pump offline.
  request("/api/water/10",202,true);
  sim.advance(10000);
  CHECK(sim.output(Output::Pump));
  click("routerPower");
  sim.advance(5100000);
  CHECK(net.outletTrip && !sim.output(Output::Pump) && !sim.output(Output::Valve));
  click("routerPower");
  click("wifiReconnect");
  CHECK(ui.online());
  request("/api/water/10",409,true);
  CHECK(!sim.output(Output::Pump));
  sim.advance(1100000);
  const auto trace=recorder.trace(sim,true);
  CHECK(!trace["points"].toArray().isEmpty());
  CHECK(trace["dropped"].toInteger()==0);
  const auto bytes=QJsonDocument(trace).toJson(QJsonDocument::Compact);
  CHECK(bytes.contains("Weekly") && bytes.contains("No outlet flow"));
  clean(bytes);
}
