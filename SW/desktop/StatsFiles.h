#pragma once
#include "Stats.h"
#include <QDir>
#include <QFile>
#include <QSaveFile>

class StatsFiles final : public pumpomat::StatsStorage {
 public:
  explicit StatsFiles(const QString& settingsDir) : dir(QDir(settingsDir).filePath("stats")) {}
  bool clearHistory() override {
    const QFileInfo folder(dir.absolutePath());
    if (folder.isSymLink()) return false;
    if (!folder.exists()) return true;
    if (!folder.isDir() || !folder.isReadable()) return false;
    for (unsigned slot=0;slot<slotCount+previousSlots;++slot) {
      QFile file(slot<slotCount ? path(slot) : path(slot-slotCount,true));
      if (file.exists() && !file.remove()) return false;
    }
    return true;
  }
  bool readWeek(unsigned slot,uint8_t* bytes,unsigned& size) override {
    return read(path(slot),bytes,size);
  }
  bool readPrevious(unsigned slot,uint8_t* bytes,unsigned& size) override {
    return read(path(slot,true),bytes,size);
  }
  static bool read(const QString& name,uint8_t* bytes,unsigned& size) {
    QFile file(name);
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
  QString path(unsigned slot,bool previous=false) const {
    return dir.filePath(QString(previous ? "v2-week-%1.bin" : "v3-week-%1.bin").arg(slot));
  }
};
