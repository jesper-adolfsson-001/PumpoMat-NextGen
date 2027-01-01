#include "OtaApi.h"
#include "Runtime.h"
#include <QFile>
#include <cstring>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QUuid>

using Disk=sil::VirtualOta;
using Phase=Disk::Phase;

bool OtaApi::mount(sil::Runtime& sim,const QString& directory) {
  QFile pub(directory+"/key.bin");
  ota::PublicKey key{};
  if (!pub.open(QIODevice::ReadOnly) || pub.size()!=sizeof(key.point) ||
      pub.read(reinterpret_cast<char*>(key.point),sizeof(key.point))!=sizeof(key.point)) return false;
  const std::filesystem::path root(directory.toStdWString());
  auto storage=std::make_unique<Disk>(root/"flash",key);
  std::error_code ec;
  if (!std::filesystem::exists(root/"flash",ec) && !storage->provision(0,0,root/"original.pmu")) return false;
  sim.mountOta(std::move(storage));
  return true;
}

void OtaApi::expireAfter(const sil::Runtime& sim,qint64 now,unsigned ms) {
  untilMs=now+ms;
  untilUs=sim.now()+uint64_t(ms)*1000;
}

void OtaApi::poll(sil::Runtime& sim,pumpomat::WebAccess& access,bool online,qint64 now) {
  if (token.isEmpty()) return;
  auto disk=sim.virtualOta();
  if (boot!=sim.bootId() || !disk) { *this={}; return; }
  auto app=sim.scheduleController();
  if (!online || !sim.playing() || !access.locked() || !access.valid(owner.constData(),now) ||
      sim.wifiUi.setup() || now>=untilMs || sim.now()>=untilUs) revoked=true;
  if (revoked) {
    if (ticket && !app) return;
    if (ticket) disk->cancel(*app,session,ticket);
    *this={};
    return;
  }
  if (!ticket || !app) return;
  if (!app->firmwareUpdate().pending() && disk->phase()==Phase::Stable) { *this={}; return; }
  if (!receiving && disk->phase()==Phase::Receiving) {
    receiving=true;
    expireAfter(sim,now,30000);
  }
}

int OtaApi::handle(sil::Runtime& sim,const QByteArray& action,const QByteArray& key,
                   const QByteArray& host,const QByteArray& id,const QByteArray& size,
                   const QByteArray& offset,const QByteArray& payload,qint64 now,QByteArray& reply) {
  auto disk=sim.virtualOta();
  auto app=sim.scheduleController();
  if (!disk) return 404;
  if (!app || !sim.playing() || sim.wifiUi.setup() || revoked) return 503;
  auto respond=[&](int code,QJsonObject object) {
    reply=QJsonDocument(object).toJson(QJsonDocument::Compact);
    return code;
  };
  const bool owns=!token.isEmpty() && owner==key && authority==host && token==id;
  if (action=="status") {
    if (!id.isEmpty() && !owns) return 409;
    static const char* phases[]={"idle","receiving","checked","published","intent","restarting","trial","recovery"};
    static const char* results[]={"original","installed","interrupted","cancelled","write-failed","invalid","rolled-back","recovery"};
    const char* state=phases[unsigned(disk->phase())];
    if (disk->phase()==Phase::Stable && !token.isEmpty())
      state=!ticket ? "review" : app->firmwareUpdate().phase()==pumpomat::OtaMaintenance::Phase::Review
            ? "approval" : "requested";
    return respond(200,{{"simulated",true},{"phase",state},{"result",results[unsigned(disk->result())]},
      {"sequence",double(disk->confirmed())},{"version",disk->running().version},
      {"localApproval",app->localApprovalRequired()},{"chunkBytes",int(Disk::chunkBytes)},
      {"offset",owns && ticket ? int(disk->offset()) : 0}});
  }
  if (action=="review") {
    if (!token.isEmpty() || !app->scheduleIdle()) return 409;
    const auto length=size.toUInt();
    if (!id.isEmpty() || !offset.isEmpty() || payload.size()!=header.size() ||
        length<=header.size() || QByteArray::number(length)!=size) return 400;
    std::memcpy(header.data(),payload.constData(),header.size());
    ota::Manifest candidate{};
    if (!disk->review(header,length,candidate)) return 422;
    owner=key;
    authority=host;
    bytes=length;
    boot=sim.bootId();
    token=QUuid::createUuid().toByteArray(QUuid::Id128);
    session=QRandomGenerator::system()->generate64() | 1ULL;
    expireAfter(sim,now,60000);
    return respond(200,{{"id",QString::fromLatin1(token)},{"version",candidate.version},
      {"sequence",double(candidate.sequence)},{"firmwareBytes",int(candidate.firmwareBytes)},
      {"webBytes",int(candidate.webBytes)},{"localApproval",app->localApprovalRequired()}});
  }
  if (!owns) return 409;
  if (action=="cancel") {
    if (ticket && !disk->cancel(*app,session,ticket)) return 409;
    *this={};
    return 200;
  }
  if (action=="install") {
    if (ticket || !app->scheduleIdle()) return 409;
    ticket=disk->request(*app,session,header,bytes);
    if (!ticket) return 409;
    expireAfter(sim,now,60000);
    return 202;
  }
  if (action!="chunk") return 404;
  const auto pos=offset.toUInt();
  if (offset!=QByteArray::number(pos) || payload.isEmpty() || payload.size()>Disk::chunkBytes) return 400;
  if (!ticket || disk->phase()!=Phase::Receiving || pos!=disk->offset())
    return respond(409,{{"offset",int(disk->offset())}});
  if (payload.size()>bytes-header.size()-pos) return 400;
  if (!disk->write(*app,session,ticket,pos,reinterpret_cast<const uint8_t*>(payload.constData()),
                   unsigned(payload.size()))) return 409;
  expireAfter(sim,now,30000);
  return respond(200,{{"offset",int(disk->offset())}});
}
