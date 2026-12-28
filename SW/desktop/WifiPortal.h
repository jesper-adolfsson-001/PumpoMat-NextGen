#pragma once
#include "../simulation/hardware/VirtualWifi.h"
#include <QTcpServer>
#include <QNetworkInterface>
#include <QUrl>

// A single explicitly selected LAN, never a wildcard bind.
struct PhoneNetwork {
  QString name;
  QHostAddress address;
  int prefix=0;
  bool accepts(const QHostAddress& peer) const;
  bool present() const;
  static QList<PhoneNetwork> available();
};

// Each visitor mode has its own listener and credential, separate from the controller API.
class WifiPortal final : public QObject {
 public:
  explicit WifiPortal(sil::VirtualWifi& radio);
  QUrl open(uint32_t now);
  QUrl openPhone(uint32_t now,const PhoneNetwork& network);
  bool listening() const { return server.isListening(); }
  void update(uint32_t now,bool available);
  void close();
  static bool credentials(const QString&,const QString&,pumpomat::WifiCredentials&);
 private:
  sil::VirtualWifi& radio;
  QTcpServer server;
  unsigned session=0;
  QByteArray token;
  bool completed=false;
  uint32_t finished=0;
  uint32_t now=0;
  PhoneNetwork lan;
  uint32_t checkedAt=0;
  QUrl listen(uint32_t time,const PhoneNetwork& network);
  void accept(QTcpSocket*);
};
