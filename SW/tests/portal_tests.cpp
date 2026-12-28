#include "WifiPortal.h"
#include "WifiPanel.h"
#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QFileInfo>
#include <QNetworkReply>
#include <QNetworkProxy>
#include <QProcess>
#include <QTest>
#include <QTimer>
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

// Optional real browser check. Pass the session URL only over the child's stdin.
static int browserCheck(sil::VirtualWifi& radio,WifiPortal& portal,const QUrl& address) {
  radio.associationMs=1300;
  radio.dhcpMs=1100;
  QElapsedTimer time;
  time.start();
  QTimer tick;
  QObject::connect(&tick,&QTimer::timeout,[&]{
    const auto t=uint32_t(time.elapsed());
    radio.tick(t);
    portal.update(t,true);
  });
  tick.start(50);
  QProcess browser;
  browser.setProcessChannelMode(QProcess::ForwardedChannels);
  browser.start("node",{QFileInfo(QString::fromUtf8(__FILE__)).absolutePath()+"/portal_browser.cjs"});
  CHECK(browser.waitForStarted());
  browser.write(address.toEncoded());
  browser.closeWriteChannel();
  CHECK(QTest::qWaitFor([&]{return browser.state()==QProcess::NotRunning;},60000));
  CHECK(browser.exitStatus()==QProcess::NormalExit && browser.exitCode()==0 && radio.connected());
  return 0;
}

int main(int argc,char** argv) {
  QCoreApplication app(argc,argv);
  // Private addresses only, with the peer on the selected adapter's subnet.
  const PhoneNetwork local{"test",QHostAddress("192.168.50.10"),24};
  CHECK(local.accepts(QHostAddress("192.168.50.99")));
  CHECK(!local.accepts(QHostAddress("192.168.51.99")));
  CHECK(!local.accepts(QHostAddress::LocalHost));
  CHECK(!local.accepts(QHostAddress::LocalHostIPv6));
  for (const auto& range:QList<PhoneNetwork>{
      {"wildcard",QHostAddress::AnyIPv4,0},{"loopback",QHostAddress::LocalHost,8},
      {"public",QHostAddress("203.0.113.4"),24},{"broad",QHostAddress("172.16.0.1"),8},
      {"link",QHostAddress("169.254.1.2"),16},{"invalid",QHostAddress("10.1.2.3"),-1}})
    CHECK(!range.accepts(range.address));
  const PhoneNetwork ten{"test",QHostAddress("10.2.3.4"),16};
  const PhoneNetwork private172{"test",QHostAddress("172.30.0.10"),24};
  CHECK(ten.accepts(QHostAddress("10.2.4.5")) && private172.accepts(QHostAddress("172.30.0.20")));
  const auto fixture=WifiPanel::phoneCode(QUrl("http://192.168.100.200:54321/#0123456789abcdef0123456789abcdef"));
  CHECK(!fixture.isNull() && fixture.save("phone-qr.png"));
  sil::VirtualWifi radio;
  WifiPortal portal(radio);
  radio.boot(0);
  radio.routers[1].hidden=true;
  CHECK(portal.open(0).isEmpty());
  CHECK(radio.manager.startSetup(0));
  CHECK(portal.openPhone(0,{"unassigned",QHostAddress("203.0.113.4"),24}).isEmpty());
  CHECK(!portal.listening());
  auto address=portal.open(0);
  CHECK(address.host()=="127.0.0.1" && !address.fragment().isEmpty());
  if (app.arguments().contains("--browser")) return browserCheck(radio,portal,address);

  QNetworkAccessManager http;
  http.setProxy(QNetworkProxy::NoProxy);
  auto key=address.fragment().toLatin1();
  WifiPortal second(radio);
  auto other=second.open(0);
  CHECK(other.port()!=address.port() && other.fragment()!=address.fragment());
  auto request=[&](QString path,int expected,QByteArray body={},bool auth=true) {
    QUrl url=address;
    url.setFragment({});
    url.setPath(path);
    QNetworkRequest req(url);
    if (auth) req.setRawHeader("X-Setup-Key",key);
    req.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    auto result=body.isEmpty() ? http.get(req) : http.post(req,body);
    CHECK(QTest::qWaitFor([&]{return result->isFinished();},2000));
    CHECK(result->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()==expected);
    const auto data=result->readAll();
    CHECK(!data.contains("garden-demo") && !data.contains("plants-demo") && !data.contains(key));
    result->deleteLater();
    return data;
  };
  auto tick=[&](unsigned t){radio.tick(t);portal.update(t,true);};
  CHECK(request("/",200,{},false).contains("Connect to Wi-Fi"));
  request("/scan",403,{},false);
  const auto original=key;
  key=other.fragment().toLatin1();
  request("/scan",403);
  key=original;
  second.close();
  CHECK(!second.listening() && portal.listening());
  request("/api/pump/on",404,"{}");
  request("/api/status",404);
  auto list=request("/scan",200);
  CHECK(list.contains("Sprinkl Home") && !list.contains("Greenhouse"));
  radio.routers[2].powered=false;
  CHECK(!request("/scan",200).contains("Guest"));
  request("/connect",400,R"({"ssid":"Bad","password":"short"})");
  request("/connect",403,R"({"ssid":"Guest","password":""})",false);
  request("/connect",200,R"({"ssid":"Guest","password":""})");
  request("/connect",409,R"({"ssid":"Guest","password":""})");
  tick(2000);
  CHECK(request("/status",200).contains("missing"));
  request("/connect",200,R"({"ssid":"Greenhouse","password":"wrong-key"})");
  tick(4000);
  CHECK(request("/status",200).contains("password"));
  const auto hidden=R"({"ssid":"Greenhouse","password":"plants-demo"})";
  radio.routers[1].dhcp=false;
  request("/connect",200,hidden);
  CHECK(request("/status",200).contains("joining"));
  tick(6000);
  CHECK(request("/status",200).contains("dhcp"));
  tick(6500);
  CHECK(request("/status",200).contains("\"error\":\"dhcp\""));
  radio.routers[1].dhcp=true;
  request("/connect",200,hidden);
  tick(9000);
  CHECK(request("/status",200).contains("connected"));
  request("/connect",410,hidden);
  tick(24000);
  CHECK(!portal.listening());
  CHECK(radio.connected() && !radio.setupActive());
  CHECK(radio.manager.startSetup(24000));
  address=portal.open(24000);
  request("/status",403); // Previous session key.
  key=address.fragment().toLatin1();
  request("/cancel",200,"{}");
  CHECK(!portal.listening());
  tick(26500);
  CHECK(radio.connected() && !radio.setupActive());
  CHECK(radio.manager.startSetup(26500));
  address=portal.open(26500);
  key=address.fragment().toLatin1();
  radio.manager.cancel(26500);
  CHECK(radio.manager.startSetup(26500)); // TFT New replaces the active session.
  address=portal.open(26500);
  CHECK(!address.isEmpty() && address.fragment().toLatin1()!=key);
  request("/status",403);
  key=address.fragment().toLatin1();
  CHECK(request("/status",200).contains("ready"));
  tick(626500);
  CHECK(!radio.setupActive() && !portal.listening() && portal.open(626500).isEmpty());
  tick(629000);
  CHECK(radio.connected());
  return 0;
}
