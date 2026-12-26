#pragma once
#include "Stats.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>

class StatsFiles final : public pumpomat::StatsStorage {
 public:
  explicit StatsFiles(const QString& settingsDir) : dir(QDir(settingsDir).filePath("stats")) {}
  bool readWeek(unsigned slot,uint8_t* bytes,unsigned& size) override {
    QFile file(path(slot));
    if (!file.exists()) { size=0; return true; }
    if (!file.open(QIODevice::ReadOnly)) return false;
    const auto length=file.size();
    if (length<=0 || length>maxBytes || file.read(reinterpret_cast<char*>(bytes),length)!=length)
      return false;
    size=unsigned(length);
    return true;
  }
  bool replaceWeek(unsigned slot,const uint8_t* bytes,unsigned size) override {
    if (!dir.mkpath(".")) return false;
    QSaveFile file(path(slot));
    return file.open(QIODevice::WriteOnly) &&
      file.write(reinterpret_cast<const char*>(bytes),size)==size && file.commit();
  }
 private:
  QDir dir;
  QString path(unsigned slot) const { return dir.filePath(QString("week-%1.bin").arg(slot)); }
};
