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

QUrl endpoint(quint16 port,const pumpomat::WeatherSettings& settings) {
  QUrl url(port ? QString("http://127.0.0.1:%1/v1/forecast").arg(port) :
                  QString("https://api.open-meteo.com/v1/forecast"));
  QUrlQuery query;
  query.addQueryItem("latitude",QString::number(settings.latitude/1e6,'f',6));
  query.addQueryItem("longitude",QString::number(settings.longitude/1e6,'f',6));
  query.addQueryItem("timezone","auto");
  if (!settings.enabled) {
    query.addQueryItem("forecast_days","1");
    url.setQuery(query);
    return url;
  }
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
  const auto ticket=source.ticket();
  if (active!=ticket) discard();
  if (!ticket) return;
  const auto now=runtime.network().utc;
  const auto& settings=runtime.savedMeters().weather;
  pumpomat::RainForecast candidate(now);
  if ((!settings.enabled && settings.zoneMode!=settings.Pending) || !settings.valid() || !source.connected()) {
    discard();
    source.receive(ticket,candidate,now,"Offline");
    return;
  }
  if (!port && std::abs(now-QDateTime::currentSecsSinceEpoch())>300) {
    discard();
    source.receive(ticket,candidate,now,"Check clock");
    return;
  }
  if (!reply) {
    // Limit real traffic even when the simulator runs at maximum speed.
    if (!port && lastRequest.isValid() && lastRequest.elapsed()<60000) {
      source.receive(ticket,candidate,now,"Wait 1 min");
      return;
    }
    lastRequest.start();
    active=ticket;
    QNetworkRequest request(endpoint(port,settings));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("Accept","application/json");
    request.setRawHeader("User-Agent","PumpoMat/1.0");
    reply=client.get(request);
    reply->setReadBufferSize(maxBytes+1);
    QTimer::singleShot(timeout,reply,[r=reply]{
      if (r->isRunning()) {
        r->setProperty("expired",true);
        r->abort();
      }
    });
    return;
  }
  const bool large=reply->bytesAvailable()>maxBytes ||
                   reply->header(QNetworkRequest::ContentLengthHeader).toLongLong()>maxBytes;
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
    if (!pumpomat::parseForecast(bytes.constData(),bytes.size(),now,candidate,!settings.enabled)) error="Invalid data";
  }
  source.receive(ticket,candidate,now,error);
  discard();
}
}
