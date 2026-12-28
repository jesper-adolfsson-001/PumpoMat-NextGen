#pragma once
#include "Runtime.h"
#include <QDialog>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QUdpSocket>

class WifiPanel;
class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTcpSocket;
class QDateTimeEdit;

class NetworkHost final : public QDialog {
 public:
  explicit NetworkHost(sil::Runtime& sim, QWidget* parent = nullptr, quint16 port = 8080,const QString& settingsDir = {});
  quint16 port() const { return server.serverPort(); }
  QString key() const { return deviceKey; }
  void syncTime(QString name, quint16 port = 123);
  void resetClock(qint64 seconds);
  void setClock(qint64 seconds, bool simulated);
  void updateClock();
  void followSimulation();
  void exchange();
 private:
  sil::Runtime& sim;
  WifiPanel* virtualWifi;
  QTcpServer server;
  QUdpSocket ntp;
  QNetworkAccessManager client;
  QString deviceKey;
  QCheckBox *wifi, *internet, *railway, *ntpUp, *accelerate, *periodic, *fail;
  QLineEdit *host, *url, *token;
  QSpinBox *latency;
  QLabel *timeText, *syncText, *cloudText;
  QByteArray nonce;
  QElapsedTimer elapsed;
  qint64 anchor=0;
  bool virtualTime=true, sending=false,ntpSynced=false;
  quint64 generation=0;
  bool online() const;
  bool wan() const;
  void acceptClient(QTcpSocket*);
  void answer(QTcpSocket*, const QByteArray&);
  void sendStatus(const QUrl&, const QByteArray&, quint64);
};
