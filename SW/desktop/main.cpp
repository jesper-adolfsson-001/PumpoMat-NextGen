#include "Window.h"
#include <QApplication>
#include <QStandardPaths>

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  app.setApplicationName("PumpoMat");
  Window window(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation),true,
                QCoreApplication::applicationDirPath()+"/ota-sil");
  window.show();
  return app.exec();
}
