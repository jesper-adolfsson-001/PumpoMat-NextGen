#pragma once
#include "Runtime.h"
#include <QJsonObject>

namespace sil {
WaterConfig tankConfig(const QJsonObject& args);
Thresholds powerConfig(const QJsonObject& args);
void changeLab(Runtime& runtime,QJsonObject args,bool clear);
QJsonObject hardwareState(const Runtime& runtime);
}
