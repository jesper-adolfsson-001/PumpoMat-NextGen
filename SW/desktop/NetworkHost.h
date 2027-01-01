#pragma once
#include "Runtime.h"
#include "OtaApi.h"
#include "WifiFiles.h"
#include <QDialog>
#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QUdpSocket>

class WifiPanel;
class QCheckBox;
class QLabel;
class QPushButton;
class QLineEdit;
class QSpinBox;
class QTcpSocket;
class QDateTimeEdit;

// One short-lived review per local controller. The browser key is still required.
class WaterReview {
 public:
  int post(pumpomat::Network& net,const QByteArray& action,const QByteArray& id,
           quint64 boot,qint64 now,QByteArray& body);
  void clear() { ticket.clear(); }
 private:
  QByteArray ticket,path;
  quint64 generation=0;
  unsigned epoch=0,limit=0,timing=0;
  qint64 expires=0;
};

class NetworkHost final : public QDialog {
 public:
  explicit NetworkHost(sil::Runtime& sim, QWidget* parent = nullptr, quint16 port = 8080,const QString& settingsDir = {});
  quint16 port() const { return server.serverPort(); }
  QString password() const { return QString::fromLatin1(access.password()); }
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
  WifiFiles files;
  pumpomat::WebAccess access;
  QLineEdit* passwordBox;
  QLabel* accessTime;
  QPushButton* pairing;
  unsigned accessRevision=0;
  void syncAccess();
  WaterReview review;
  OtaApi updates;
  unsigned clients=0;
  QByteArray settingsTicket,settingsRevision;
  pumpomat::MeterSettings candidate;
  qint64 settingsExpires=0;
  QByteArray reviewedResource;
  bool candidateLive=false;
  int settingsRequest(const QByteArray& resource,const QByteArray& action,const QByteArray& fields,const QByteArray& id,QByteArray& body);
  QElapsedTimer sessionClock;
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
