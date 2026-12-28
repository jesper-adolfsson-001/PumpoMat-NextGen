#include "WifiPortal.h"
#include "WifiPortalPage.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>
#include <QNetworkProxy>
#include <QTimer>
#include <QUuid>
#include <cstring>

using namespace pumpomat;
namespace {
void reply(QTcpSocket* socket,int code,const QByteArray& data="{}",bool page=false) {
  socket->setProperty("answered",true);
  socket->write("HTTP/1.1 "+QByteArray::number(code)+(code==200 ? " OK" : " Error")+
    "\r\nConnection: close\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer"
    "\r\nX-Content-Type-Options: nosniff\r\nContent-Security-Policy: default-src 'none'; "
    "script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'"
    "\r\nContent-Type: "+(page ? "text/html; charset=utf-8" : "application/json")+
    "\r\nContent-Length: "+QByteArray::number(data.size())+"\r\n\r\n"+data);
  socket->disconnectFromHost();
}

QString reason(WifiError error) {
  switch (error) {
    case WifiError::None: return {};
    case WifiError::Rejected: return "password";
    case WifiError::Missing: return "missing";
    case WifiError::Dhcp: return "dhcp";
    case WifiError::Timeout: return "timeout";
    case WifiError::Storage: return "storage";
    default: return "failed";
  }
}
}

bool WifiPortal::credentials(const QString& name,const QString& pass,WifiCredentials& out) {
  const auto ssid=name.toUtf8(),key=pass.toUtf8();
  if (ssid.size()>32 || key.size()>63 || ssid.contains('\0') || key.contains('\0')) return false;
  out=WifiCredentials{};
  std::strcpy(out.ssid,ssid.constData());
  std::strcpy(out.password,key.constData());
  return out.valid();
}

bool PhoneNetwork::accepts(const QHostAddress& peer) const {
  if (address.protocol()!=QAbstractSocket::IPv4Protocol ||
      peer.protocol()!=QAbstractSocket::IPv4Protocol || prefix>30) return false;
  const bool privateSubnet=(prefix>=8 && address.isInSubnet(QHostAddress("10.0.0.0"),8)) ||
    (prefix>=12 && address.isInSubnet(QHostAddress("172.16.0.0"),12)) ||
    (prefix>=16 && address.isInSubnet(QHostAddress("192.168.0.0"),16));
  return privateSubnet && peer.isInSubnet(address,prefix);
}

QList<PhoneNetwork> PhoneNetwork::available() {
  QList<PhoneNetwork> result;
  for (const auto& nic:QNetworkInterface::allInterfaces()) {
    const auto flags=nic.flags();
    if (!(flags&QNetworkInterface::IsUp) || !(flags&QNetworkInterface::IsRunning) ||
        flags&QNetworkInterface::IsLoopBack || flags&QNetworkInterface::IsPointToPoint) continue;
    for (const auto& entry:nic.addressEntries()) {
      PhoneNetwork net{nic.humanReadableName(),entry.ip(),entry.prefixLength()};
      if (net.accepts(net.address)) result.append(net);
    }
  }
  return result;
}

bool PhoneNetwork::present() const {
  for (const auto& net:available())
    if (name==net.name && address==net.address && prefix==net.prefix) return true;
  return false;
}

WifiPortal::WifiPortal(sil::VirtualWifi& wifi):radio(wifi) {
  server.setProxy(QNetworkProxy::NoProxy);
  connect(&server,&QTcpServer::newConnection,this,[this]{
    while (server.hasPendingConnections()) accept(server.nextPendingConnection());
  });
}

QUrl WifiPortal::open(uint32_t time) {
  return listen(time,{"",QHostAddress::LocalHost,32});
}

QUrl WifiPortal::openPhone(uint32_t time,const PhoneNetwork& network) {
  if (!network.present()) return {};
  return listen(time,network);
}

QUrl WifiPortal::listen(uint32_t time,const PhoneNetwork& network) {
  update(time,true);
  if (!radio.setupActive()) return {};
  if (server.isListening() && server.serverAddress()!=network.address) return {};
  if (!server.isListening()) {
    if (!server.listen(network.address,0)) return {};
    lan=network;
    checkedAt=time;
    session=radio.setupSession();
    token=QUuid::createUuid().toByteArray(QUuid::Id128);
  }
  // Fragments never travel in the HTTP request. The page immediately removes it.
  QUrl url;
  url.setScheme("http");
  url.setHost(server.serverAddress().toString());
  url.setPort(server.serverPort());
  url.setPath("/");
  url.setFragment(QString::fromLatin1(token));
  return url;
}

void WifiPortal::close() {
  server.close();
  token.clear();
  completed=false;
}

void WifiPortal::update(uint32_t time,bool available) {
  now=time;
  if (!server.isListening()) return;
  if (!available || session!=radio.setupSession()) return close();
  if (!lan.address.isLoopback() && now-checkedAt>=2000) {
    checkedAt=now;
    if (!lan.present()) return close();
  }
  if (radio.setupActive()) return;
  if (!radio.connected()) return close();
  // Allow only a brief final read of the result. No more submissions.
  if (!completed) { completed=true; finished=now; }
  if (now-finished>=15000) close();
}

void WifiPortal::accept(QTcpSocket* socket) {
  connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
  if (!lan.address.isLoopback() && !lan.accepts(socket->peerAddress())) {
    socket->abort();
    return;
  }
  socket->setReadBufferSize(8193);
  QTimer::singleShot(5000,socket,&QTcpSocket::abort);
  connect(socket,&QTcpSocket::readyRead,this,[this,socket,issued=token]{
    if (socket->property("answered").toBool()) return;
    if (socket->bytesAvailable()>8192) return reply(socket,413);
    const auto data=socket->peek(8192);
    const auto split=data.indexOf("\r\n\r\n");
    if (split<0) return;
    auto lines=data.left(split).split('\n');
    const auto request=lines.takeFirst().trimmed().split(' ');
    if (request.size()!=3 || data.contains('\0')) return reply(socket,400);
    QByteArray host,key,origin,type;
    int length=0;
    for (const auto& line:lines) {
      const auto colon=line.indexOf(':');
      if (colon<=0) return reply(socket,400);
      const auto name=line.left(colon).toLower(),value=line.mid(colon+1).trimmed();
      if (name=="host") host=value;
      if (name=="origin") origin=value;
      if (name=="x-setup-key") key=value;
      if (name=="content-type") type=value;
      if (name=="transfer-encoding") return reply(socket,400);
      if (name=="content-length") {
        bool ok=false;
        length=value.toInt(&ok);
        if (!ok || length<0 || length>1024) return reply(socket,400);
      }
    }
    if (data.size()<split+4+length) return;
    socket->readAll();
    if (!server.isListening() || issued!=token || session!=radio.setupSession()) return reply(socket,410);
    if (host!=server.serverAddress().toString().toLatin1()+":"+QByteArray::number(server.serverPort()) ||
        (!origin.isEmpty() && origin!="http://"+host)) return reply(socket,403);
    const auto method=request[0],path=request[1];
    if (method=="GET" && path=="/" && !completed) return reply(socket,200,wifiPortalPage,true);
    if (key!=token) return reply(socket,403);
    auto& manager=radio.manager;
    const bool active=radio.setupActive() && manager.setupRemaining(now)>0;
    if (method=="GET" && path=="/status" && (active || radio.connected())) {
      const char* state=radio.connected() ? "connected" : manager.state()==WifiState::Setup ? "ready" :
                        radio.waitingForIp() ? "dhcp" : "joining";
      QJsonObject result{{"state",state},{"error",reason(manager.error())},
        {"ssid",QString::fromUtf8(radio.target())},{"seconds",int((manager.setupRemaining(now)+999)/1000)},
        {"simulated",true}};
      if (radio.connected()) result.insert("address","192.168.1.42");
      return reply(socket,200,QJsonDocument(result).toJson(QJsonDocument::Compact));
    }
    if (!active || completed) return reply(socket,410);
    if (method=="GET" && path=="/scan") {
      QJsonArray list;
      for (auto i:radio.scan()) {
        const auto& r=radio.routers[i];
        list.append(QJsonObject{{"ssid",QString::fromUtf8(r.network.ssid)},
          {"signal",r.signal},{"locked",r.network.password[0]!=0}});
      }
      return reply(socket,200,QJsonDocument(list).toJson(QJsonDocument::Compact));
    }
    if (method=="POST" && path=="/cancel") {
      manager.cancel(now);
      reply(socket,200);
      return close();
    }
    if (method=="POST" && path=="/connect") {
      if (type!="application/json") return reply(socket,400);
      const auto obj=QJsonDocument::fromJson(data.mid(split+4,length)).object();
      WifiCredentials candidate;
      if (!obj["ssid"].isString() || !obj["password"].isString() ||
          !credentials(obj["ssid"].toString(),obj["password"].toString(),candidate)) return reply(socket,400);
      return reply(socket,manager.submit(candidate,now) ? 200 : 409);
    }
    reply(socket,404);
  });
}
