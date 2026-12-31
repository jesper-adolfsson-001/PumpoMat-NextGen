#include "WifiFiles.h"
#include <QDir>
#include <QRandomGenerator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <cstring>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dpapi.h>

namespace {
using namespace pumpomat;
constexpr auto station="wifi-station.dat";
constexpr auto environment="wifi-routers.dat";
constexpr int maxBytes=1024*1024;

// User-scoped Windows DPAPI. Never fall back to a plaintext file.
QByteArray protect(QByteArray data,bool encrypt) {
  DATA_BLOB input{DWORD(data.size()),reinterpret_cast<BYTE*>(data.data())},out{};
  const bool ok=encrypt ?
    CryptProtectData(&input,L"PumpoMat virtual Wi-Fi",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out) :
    CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out);
  if (!ok) return {};
  QByteArray bytes(reinterpret_cast<const char*>(out.pbData),out.cbData);
  SecureZeroMemory(out.pbData,out.cbData);
  LocalFree(out.pbData);
  return bytes;
}

bool writeRecord(const QString& dir,const char* file,QJsonObject record) {
  if (dir.isEmpty() || !QDir().mkpath(dir)) return false;
  record.insert("version",1);
  record.insert("type",file);
  const auto bytes=protect(QJsonDocument(record).toJson(QJsonDocument::Compact),true);
  if (bytes.isEmpty() || bytes.size()>maxBytes) return false;
  QSaveFile next(QDir(dir).filePath(file));
  next.setDirectWriteFallback(false);
  return next.open(QIODevice::WriteOnly) && next.write(bytes)==bytes.size() && next.commit();
}

bool readRecord(const QString& dir,const char* file,QJsonObject& record) {
  QFile source(QDir(dir).filePath(file));
  if (!source.exists()) return true;
  if (!source.open(QIODevice::ReadOnly) || source.size()<=0 || source.size()>maxBytes) return false;
  const auto bytes=source.read(maxBytes+1);
  if (bytes.size()!=source.size()) return false;
  record=QJsonDocument::fromJson(protect(bytes,false)).object();
  return record["version"].toInt()==1 && record["type"].toString()==file && record["enabled"].isBool();
}

QJsonObject encode(const WifiCredentials& c) {
  return {{"ssid",QString::fromUtf8(c.ssid)},{"password",QString::fromUtf8(c.password)}};
}

bool decode(const QJsonObject& data,WifiCredentials& out) {
  if (!data["ssid"].isString() || !data["password"].isString()) return false;
  const auto name=data["ssid"].toString().toUtf8(),pass=data["password"].toString().toUtf8();
  if (name.size()>32 || pass.size()>63 || name.contains('\0') || pass.contains('\0')) return false;
  std::strcpy(out.ssid,name.constData());
  std::strcpy(out.password,pass.constData());
  return (name.isEmpty() && pass.isEmpty()) || out.valid();
}
}

bool WifiFiles::loadWeb(WebConfig& config) {
  if (directory.isEmpty()) return true;
  QJsonObject record;
  if (!readRecord(directory,"web-access.dat",record)) return false;
  if (record.isEmpty()) return true;
  const auto secret=record["password"].toString().toLatin1();
  if (!record["locked"].isBool() || secret.contains(char(0)) || !WebConfig::validPassword(secret.constData())) return false;
  config.enabled=record["enabled"].toBool();
  config.locked=record["locked"].toBool();
  strcpy(config.password,secret.constData());
  return true;
}

bool WifiFiles::saveWeb(const WebConfig& config) {
  if (directory.isEmpty()) return true;
  return writeRecord(directory,"web-access.dat",{{"enabled",bool(config.enabled)},{"locked",bool(config.locked)},
    {"password",QString::fromLatin1(config.password)}});
}

void WifiFiles::randomWeb(uint8_t* dest,size_t n) {
  while (n--) *dest++=uint8_t(QRandomGenerator::system()->generate());
}

bool WifiFiles::load(WifiConfig& config) {
  QJsonObject record;
  if (!readRecord(directory,station,record)) return false;
  WifiConfig candidate;
  if (!record.isEmpty()) {
    if (!decode(record,candidate.network)) return false;
    candidate.enabled=record["enabled"].toBool();
  }
  config=candidate;
  return true;
}

bool WifiFiles::save(const WifiConfig& config) {
  const auto& c=config.network;
  if ((c.ssid[0] || c.password[0]) && !c.valid()) return false;
  auto record=encode(c);
  record.insert("enabled",config.enabled);
  return writeRecord(directory,station,record);
}

bool WifiFiles::loadRouters(std::vector<sil::VirtualRouter>& routers,bool& enabled) {
  QJsonObject record;
  if (!readRecord(directory,environment,record)) return false;
  if (record.isEmpty()) return true;
  if (!record["routers"].isArray()) return false;
  std::vector<sil::VirtualRouter> candidate;
  QSet<QString> names;
  for (const auto value:record["routers"].toArray()) {
    const auto item=value.toObject();
    sil::VirtualRouter r;
    r.signal=item["signal"].toInt();
    if (!decode(item,r.network) || !r.network.valid() || !item["hidden"].isBool() ||
        r.signal < -110 || r.signal > -20 || names.contains(item["ssid"].toString())) return false;
    names.insert(item["ssid"].toString());
    r.hidden=item["hidden"].toBool();
    candidate.push_back(r);
  }
  routers.swap(candidate);
  enabled=record["enabled"].toBool();
  return true;
}

bool WifiFiles::saveRouters(const std::vector<sil::VirtualRouter>& routers,bool enabled) {
  QJsonArray list;
  for (const auto& router:routers) {
    if (!router.network.valid()) return false;
    auto item=encode(router.network);
    item.insert("signal",router.signal);
    item.insert("hidden",router.hidden);
    list.append(item);
  }
  return writeRecord(directory,environment,{{"enabled",enabled},{"routers",list}});
}
