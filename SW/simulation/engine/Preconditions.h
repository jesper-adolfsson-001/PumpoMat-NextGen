#pragma once
#include "Runtime.h"
#include <QJsonObject>

namespace sil {
struct RequestError { QString code, message; };

struct NvmImage {
  MeterRecord meters;
  AlertSnapshot alerts;
  StatsMemory stats;
  void seed(const QJsonObject& settings,double rainMm,qint64 utc);
  QJsonObject describe() const;
};
}
