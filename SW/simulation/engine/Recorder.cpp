#include "Recorder.h"
#include "Preconditions.h"
#include <QJsonArray>

namespace sil {
namespace {
QStringList names(const QJsonValue& value) {
  if (value.isUndefined()) return {};
  if (!value.isArray() || value.toArray().size()>64)
    throw RequestError{"invalid_argument","Expected a list of up to 64 signal names"};
  QStringList result;
  for (const auto& v:value.toArray()) {
    auto key=v.toString();
    if (key.isEmpty() || key.size()>100 || result.contains(key))
      throw RequestError{"invalid_argument","Signal names must be unique, nonempty strings"};
    result.append(key);
  }
  return result;
}

QJsonValue lookup(const QJsonObject& state,const QString& path) {
  QJsonValue value(state);
  for (const auto& key:path.split('.')) value=value.toObject().value(key);
  if (!value.isBool() && !value.isDouble() && !value.isString())
    throw RequestError{"invalid_argument","Unknown scalar signal: "+path};
  return value;
}
}

void Recorder::begin(Runtime& r,const QJsonObject& args,std::function<QJsonObject()> read) {
  const auto selected=names(args.value("events"));
  const auto sampled=names(args.value("samples"));
  const auto limit=args.contains("capacity") ? args.value("capacity").toInt() : 4096;
  const auto period=args.contains("periodUs") ? args.value("periodUs").toInteger() : 100000;
  if (limit<1 || limit>65536 || period<1000 || period>3600000000)
    throw RequestError{"invalid_argument","capacity must be 1..65536 and periodUs 1000..3600000000"};
  const bool every=!args.contains("events");
  if (!every && selected.isEmpty() && sampled.isEmpty())
    throw RequestError{"invalid_argument","Select at least one signal"};
  if (!sampled.isEmpty()) {
    const auto initial=read();
    for (const auto& path:sampled) lookup(initial,path);
  }
  active=true;
  start=r.now();
  points.clear();
  dropped=0;
  capacity=size_t(limit);
  all=every;
  sources=QSet<QString>(selected.begin(),selected.end());
  paths=sampled;
  snapshot=std::move(read);
  r.logLed(sources.contains("led"));
  r.onEvent([this](const Event& e){ event(e); });
  r.sampleEvery(paths.isEmpty() ? 0 : Time(period),[this,&r]{ sample(r); });
  if (!paths.isEmpty()) sample(r);
}

void Recorder::add(Time time,const QString& name,const QJsonValue& value) {
  if (points.size()==capacity) { points.pop_front(); ++dropped; }
  points.push_back({time,name,value});
}

void Recorder::event(const Event& e) {
  if (!active) return;
  const auto name=QString::fromStdString(e.source);
  if (!all && !sources.contains(name)) return;
  const auto text=QString::fromStdString(e.value);
  bool numeric=false;
  const auto n=text.toDouble(&numeric);
  if (numeric && name!="serial") add(e.us,name,n);
  else add(e.us,name,text);
}

void Recorder::sample(Runtime& r) {
  const auto state=snapshot();
  for (const auto& path:paths) add(r.now(),path,lookup(state,path));
}

QJsonObject Recorder::trace(Runtime& r,bool stop) {
  const auto now=r.now();
  if (active && stop) {
    active=false;
    end=now;
    r.sampleEvery(0);
    r.logLed(false);
  }
  QJsonArray rows;
  for (const auto& p:points) rows.append(QJsonArray{qint64(p.time),p.name,p.value});
  return {{"startUs",qint64(start)},{"endUs",qint64(active ? now : end)},
          {"active",active},{"dropped",qint64(dropped)},{"points",rows}};
}
}
