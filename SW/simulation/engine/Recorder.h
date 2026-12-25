#pragma once
#include "Runtime.h"
#include <QJsonObject>
#include <QSet>
#include <QStringList>
#include <deque>

namespace sil {
// One trace covers one simulation timeline. Samples share the event clock.
class Recorder {
 public:
  void begin(Runtime& r,const QJsonObject& args,std::function<QJsonObject()> read);
  QJsonObject trace(Runtime& r,bool stop);

 private:
  struct Point { Time time; QString name; QJsonValue value; };
  std::deque<Point> points;
  QSet<QString> sources;
  QStringList paths;
  std::function<QJsonObject()> snapshot;
  Time start=0, end=0;
  size_t capacity=0;
  uint64_t dropped=0;
  bool active=false, all=false;
  void add(Time time,const QString& name,const QJsonValue& value);
  void event(const Event& e);
  void sample(Runtime& r);
};
}
