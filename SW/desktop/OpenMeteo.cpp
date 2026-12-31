#include "OpenMeteo.h"
#include <QDateTime>
#include "ForecastJson.h"
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QTimer>
#include <QUrlQuery>
#include <cmath>

namespace sil {
namespace {
constexpr int maxBytes=32768;
constexpr int count=pumpomat::RainForecast::capacity;

QUrl endpoint(quint16 port,const pumpomat::WeatherSettings& settings,const pumpomat::Et0Window* week) {
  QUrl url(port ? QString("http://127.0.0.1:%1/v1/forecast").arg(port) :
                  QString("https://api.open-meteo.com/v1/forecast"));
  if (week) {
    char query[224];
    if (!week->query(query,sizeof(query),settings.latitude,settings.longitude)) return {};
    url.setQuery(QString::fromLatin1(query));
    return url;
  }
  QUrlQuery query;
  query.addQueryItem("latitude",QString::number(settings.latitude/1e6,'f',6));
  query.addQueryItem("longitude",QString::number(settings.longitude/1e6,'f',6));
  query.addQueryItem("timezone","auto");
  query.addQueryItem("hourly","rain,showers,precipitation_probability");
  query.addQueryItem("timeformat","unixtime");
  query.addQueryItem("precipitation_unit","mm");
  query.addQueryItem("forecast_hours",QString::number(count));
  url.setQuery(query);
  return url;
}
}

OpenMeteo::OpenMeteo(QObject* parent,quint16 fixturePort,int timeoutMs)
    : QObject(parent),port(fixturePort),timeout(timeoutMs) {
  if (port) client.setProxy(QNetworkProxy::NoProxy);
}

void OpenMeteo::discard() {
  if (reply && reply->isRunning()) reply->abort();
  if (reply) reply->deleteLater();
  reply=nullptr;
  active=0;
}

void OpenMeteo::poll(Runtime& runtime) {
  auto& source=runtime.forecast;
  const auto ticket=source.transportTicket();
  if (active!=ticket) discard();
  if (!ticket) return;
  const auto* week=source.et0Ticket() ? &source.et0Window() : nullptr;
  const auto now=runtime.network().utc;
  const auto& settings=runtime.savedMeters().weather;
  pumpomat::RainForecast candidate(now);
  auto finish=[&](const char* error,const pumpomat::Et0Week* data=nullptr) {
    if (week) source.receiveEt0(ticket,data);
    else source.receive(ticket,candidate,now,error);
    discard();
  };
  if (!settings.enabled || !settings.valid() || !source.connected()) {
    return finish("Offline");
  }
  if (!port && std::abs(now-QDateTime::currentSecsSinceEpoch())>300) {
    return finish("Check clock");
  }
  if (!reply) {
    // Limit real traffic even when the simulator runs at maximum speed.
    auto& limiter=week ? lastEt0Request : lastRequest;
    if (!port && limiter.isValid() && limiter.elapsed()<60000) return finish("Wait 1 min");
    const auto url=endpoint(port,settings,week);
    if (!url.isValid()) return finish("Bad request");
    limiter.start();
    active=ticket;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("Accept","application/json");
    request.setRawHeader("User-Agent","PumpoMat/1.0");
    reply=client.get(request);
    reply->setReadBufferSize((week ? 8192 : maxBytes)+1);
    QTimer::singleShot(timeout,reply,[r=reply]{
      if (r->isRunning()) {
        r->setProperty("expired",true);
        r->abort();
      }
    });
    return;
  }
  const int limit=week ? 8192 : maxBytes;
  const bool large=reply->bytesAvailable()>limit ||
                   reply->header(QNetworkRequest::ContentLengthHeader).toLongLong()>limit;
  if (!large && !reply->isFinished()) return;
  const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  // Never forward errorString or the request URL. Both may contain coordinates.
  const char* error=nullptr;
  if (reply->property("expired").toBool()) error="Timeout";
  else if (large) error="Too large";
  else if (status==429) error="Rate limited";
  else if (status && status!=200) error="HTTP error";
  else if (reply->error()==QNetworkReply::SslHandshakeFailedError) error="TLS error";
  else if (reply->error()!=QNetworkReply::NoError || status!=200) error="Network error";
  else {
    const auto bytes=reply->readAll();
    if (week) {
      pumpomat::Et0Week data;
      if (pumpomat::parseEt0(bytes.constData(),bytes.size(),*week,data)) return finish(nullptr,&data);
      return finish("Invalid data");
    }
    if (!pumpomat::parseForecast(bytes.constData(),bytes.size(),now,candidate)) error="Invalid data";
  }
  finish(error);
}
}
