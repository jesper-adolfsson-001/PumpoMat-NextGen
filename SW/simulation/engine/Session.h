#pragma once
#include "Runtime.h"
#include <QJsonObject>
#include <QMap>
#include "Preconditions.h"
#include "Recorder.h"
#include "GfxPanel.h"
#ifdef SIL_WEATHER_FIXTURE
#include "OpenMeteo.h"
#endif

namespace sil {
// One caller owns the session. Time passes only inside an explicit command.
// No user settings or public weather endpoint. Tests can attach a localhost fixture.
class Session {
 public:
  static constexpr int version=1;
  Session();
  QJsonObject execute(const QJsonObject& request);
  bool finished() const { return done; }
 private:
  struct Frame final : GfxPanel {
    QByteArray pixels=QByteArray(160*128*2,0);
    unsigned char* scanLine(int row) override {
      return reinterpret_cast<unsigned char*>(pixels.data()+row*320);
    }
  };
  Recorder recorder;
  std::unique_ptr<Frame> frame;
  std::unique_ptr<Runtime> runtime;
  QMap<QString,NvmImage> images;
#ifdef SIL_WEATHER_FIXTURE
  std::unique_ptr<OpenMeteo> fixture;
#endif
  bool done=false;
  void reset(const QJsonObject& args);
  QJsonObject snapshot() const;
  QJsonObject dispatch(const QString& cmd,const QJsonObject& args);
};
}
