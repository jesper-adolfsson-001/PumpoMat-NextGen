#include "NetworkHost.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QTest>
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#x); std::exit(1); } } while (false)

int main(int argc,char** argv) {
  QApplication qt(argc,argv);
  sil::Runtime sim;
  CHECK(OtaApi::mount(sim,"."));
  NetworkHost host(sim,nullptr,0);
  CHECK(host.port());
  sim.play();
  sim.advance(4400000);
  QFile pmu("next.pmu");
  CHECK(pmu.open(QIODevice::ReadOnly));
  auto package=pmu.readAll();
  auto header=package.left(ota::headerBytes),data=package.mid(ota::headerBytes);
  const QByteArray authority="127.0.0.1:"+QByteArray::number(host.port());
  QByteArray origin="http://"+authority,key,id,extra,session;
  auto send=[&](QByteArray action,int expected,QByteArray payload={},int offset=-1,bool split=false) {
    const bool get=action=="status" || action=="info";
    const auto path=action=="info" ? QByteArray("info") : action.contains('/') ? action : "ota/"+action;
    QByteArray http=(get ? "GET /api/v1/" : "POST /api/v1/")+path+" HTTP/1.1\r\nHost: "+authority+"\r\n";
    if (!origin.isEmpty()) http+="Origin: "+origin+"\r\n";
    if (!key.isEmpty()) http+="X-PumpoMat-Key: "+key+"\r\n";
    if (!id.isEmpty()) http+="X-PumpoMat-Request: "+id+"\r\n";
    if (action=="review") http+="X-PumpoMat-Size: "+QByteArray::number(package.size())+"\r\n";
    if (offset>=0) http+="X-PumpoMat-Offset: "+QByteArray::number(offset)+"\r\n";
    http+=extra+"Content-Type: application/octet-stream\r\nContent-Length: "+QByteArray::number(payload.size())+"\r\n\r\n";
    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost,host.port());
    CHECK(client.waitForConnected(2000));
    if (split) {
      client.write(http+payload.left(15));
      client.flush();
      QTest::qWait(10);
      CHECK(!client.bytesAvailable() && client.state()==QAbstractSocket::ConnectedState);
      client.write(payload.mid(15));
    } else client.write(http+payload);
    QElapsedTimer timer;
    timer.start();
    while (client.state()!=QAbstractSocket::UnconnectedState && timer.elapsed()<2000)
      QCoreApplication::processEvents();
    const auto reply=client.readAll();
    const int code=reply.mid(9,3).toInt();
    if (code!=expected) std::fprintf(stderr,"%s expected %d got %d\n",action.constData(),expected,code);
    CHECK(code==expected);
    const auto name=QByteArray("X-PumpoMat-Session: ");
    if (reply.contains(name)) session=reply.mid(reply.indexOf(name)+name.size(),32);
    return QJsonDocument::fromJson(reply.mid(reply.indexOf("\r\n\r\n")+4)).object();
  };
  auto login=[&] {
    key.clear();
    session.clear();
    extra="X-PumpoMat-Proof: "+host.password().toLatin1()+"\r\n";
    send("access/login",200);
    extra.clear();
    CHECK(session.size()==32);
    key=session;
  };
  auto review=[&] {
    id.clear();
    auto b=send("review",200,header,-1,true);
    id=b["id"].toString().toLatin1();
    CHECK(id.size()==32 && b["localApproval"].toBool() && b["sequence"].toInt()==2);
    CHECK(!sim.scheduleController()->firmwareUpdate().pending());
  };
  auto approve=[&] {
    send("install",202);
    sim.advance(600000);
    CHECK(send("status",200)["phase"]=="approval");
    send("chunk",409,data.left(10),0);
    sim.setInput(sil::Input::PumpKey,false);
    sim.advance(25000);
    sim.setInput(sil::Input::PumpKey,true);
    sim.advance(25000);
    CHECK(send("status",200)["phase"]=="receiving");
  };
  send("status",403);
  key=host.password().toLatin1();
  send("review",403,header);
  sim.wifiUi.pending=pumpomat::WifiAction::TogglePassword;
  host.updateClock();
  key.clear();
  CHECK(!send("info",200)["features"].toArray().contains("ota"));
  send("status",403);
  login();
  send("review",403,header);
  sim.wifiUi.pending=pumpomat::WifiAction::TogglePassword;
  host.updateClock();
  login();
  auto second=key;
  login();
  CHECK(send("info",200)["features"].toArray().contains("ota"));
  origin="http://localhost:1";
  send("review",403,header);
  origin.clear();
  send("review",403,header);
  origin="http://"+authority;
  extra="Content-Length: 224\r\n";
  send("review",400,header);
  extra.clear();
  send("review",413,QByteArray(4097,'x'));
  send("review",400,header.left(100));
  auto bad=header;
  bad[170]^=1;
  send("review",422,bad);
  review();
  const auto stale=id;
  id.clear();
  send("review",409,header); // Another tab sharing this session.
  CHECK(!send("status",200).contains("id"));
  id=stale;
  key.swap(second);
  send("install",409);
  send("cancel",409);
  key.swap(second);
  send("cancel",200);
  send("install",409);
  review();
  sim.advance(61000000);
  send("install",409);
  review();
  approve();
  send("access/logout",200);
  sim.advance(10000);
  send("status",403);
  login();
  send("chunk",409,data.left(128),0);
  review();
  approve();
  send("chunk",200,data.left(99),0);
  sim.advance(31000000);
  send("chunk",409,data.mid(99,99),99);
  sim.advance(10000);
  review();
  approve();
  send("watering/stop",202);
  sim.advance(10000);
  CHECK(!sim.scheduleController()->firmwareUpdate().pending());
  review();
  approve();
  const auto prior=sim.loops();
  send("chunk",409,data.left(10),10);
  send("chunk",200,data.left(4096),0,true); // Ignore ACK, then reconcile by status.
  CHECK(send("chunk",409,data.left(4096),0)["offset"].toInt()==4096);
  CHECK(send("status",200)["offset"].toInt()==4096);
  send("chunk",413,QByteArray(4097,'x'),4096);
  for (int pos=4096;pos<data.size();) {
    auto part=data.mid(pos,4096);
    auto ack=send("chunk",200,part,pos);
    pos+=int(part.size());
    CHECK(ack["offset"].toInt()==pos);
    sim.advance(2000);
    CHECK(!sim.output(sil::Output::Valve) && !sim.output(sil::Output::Pump));
  }
  CHECK(sim.loops()>prior+250);
  const auto boot=sim.bootId();
  sim.advance(4500000);
  CHECK(sim.bootId()==boot+1);
  host.updateClock();
  send("status",403);
  login();
  send("install",409);
  id.clear();
  const auto status=send("status",200);
  CHECK(status["sequence"].toInt()==2 && status["result"]=="installed" && status["phase"]=="idle");
  send("review",422,header);
}
