#pragma once
#include "VirtualOta.h"
#include <QByteArray>
#include <QString>

namespace sil { class Runtime; }
namespace pumpomat { class WebAccess; }

// One transaction per simulator. The opaque browser ticket never enters a URL.
class OtaApi {
 public:
  static bool mount(sil::Runtime&,const QString& directory);
  void poll(sil::Runtime&,pumpomat::WebAccess&,bool online,qint64 now);
  int handle(sil::Runtime&,const QByteArray& action,const QByteArray& key,
             const QByteArray& host,const QByteArray& id,const QByteArray& size,
             const QByteArray& offset,const QByteArray& payload,qint64 now,QByteArray& reply);
 private:
  QByteArray owner,authority,token;
  sil::VirtualOta::Header header{};
  quint64 session=0,boot=0,untilUs=0;
  qint64 untilMs=0;
  unsigned bytes=0,ticket=0;
  bool receiving=false,revoked=false;
  void expireAfter(const sil::Runtime&,qint64 now,unsigned ms);
};
