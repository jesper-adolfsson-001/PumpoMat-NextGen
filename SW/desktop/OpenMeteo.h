#pragma once
#include "Runtime.h"
#include <QNetworkAccessManager>
#include <QElapsedTimer>

namespace sil {
// Drive from the Qt event loop, never from the firmware fiber. The only
// alternative to the fixed HTTPS service is an IPv4 loopback test fixture.
class OpenMeteo final : public QObject {
 public:
  explicit OpenMeteo(QObject* parent=nullptr,quint16 fixturePort=0,int timeoutMs=10000);
  void poll(Runtime&);
 private:
  void discard();
  QNetworkAccessManager client;
  QNetworkReply* reply=nullptr;
  uint64_t active=0;
  quint16 port;
  int timeout;
  QElapsedTimer lastRequest,lastEt0Request;
};
}
