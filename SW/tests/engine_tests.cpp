#include "SetupKeys.h"
#include "Dashboard.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d: %s\n%s\n",__LINE__,#expr,last.constData()); \
  std::exit(1); } } while (false)

int main(int argc,char** argv) {
  QCoreApplication app(argc,argv);
  QByteArray last;
  QProcess process;
  CHECK(argc==2);
  process.setProgram(app.arguments().at(1));
  process.start();
  CHECK(process.waitForStarted());
  auto send=[&](QByteArray line) {
    line.append('\n');
    CHECK(process.write(line)==line.size());
    while (!process.canReadLine()) CHECK(process.waitForReadyRead(5000));
    last=process.readLine();
    auto response=QJsonDocument::fromJson(last).object();
    CHECK(response["version"]==1 && response["timeUs"].isDouble() && response["ok"].isBool());
    return response;
  };
  auto error=[](QJsonObject r) { return r["error"].toObject()["code"].toString(); };
  CHECK(error(send("bad"))=="invalid_json");
  CHECK(error(send(QByteArray(65537,' ')))=="too_large");
  CHECK(error(send(R"({"version":2,"cmd":"reset"})"))=="unsupported_version");
  CHECK(error(send(R"({"cmd":"advance","args":[]})"))=="invalid_request");
  int id=0;
  qint64 time=0;
  auto call=[&](QString cmd,QJsonObject args={},QString failure={}) {
    QJsonObject req{{"id",++id},{"cmd",cmd},{"args",args},{"version",1}};
    auto reply=send(QJsonDocument(req).toJson(QJsonDocument::Compact));
    CHECK(reply["id"]==id && reply["ok"]==failure.isEmpty());
    CHECK(error(reply)==failure);
    if (!failure.isEmpty()) CHECK(reply["timeUs"]==time);
    time=reply["timeUs"].toInteger();
    return reply["result"].toObject();
  };
  CHECK(call("hello")["commands"].toArray().contains("advance"));
  CHECK(call("hello")["commands"].toArray().contains("stats"));
  call("stats",{},"not_ready");
  call("bad",{},"unknown_command");
  call("water",{{"litres",2}},"not_ready");
  call("advance",{{"us",0.5}},"invalid_argument");
  call("advance",{{"us",-1}},"invalid_argument");
  call("press",{{"key","other"}},"invalid_argument");
  call("reset",{{"initialL",100},{"rainLpm",60}});
  auto wet=call("advance",{{"us",1000000}});
  CHECK(time==1000000 && qAbs(wet["water"].toObject()["volumeL"].toDouble()-101)<0.001);
  call("reset",{{"initialL",301}},"invalid_argument");
  call("status",{{"unexpected",0}},"invalid_argument");
  CHECK(call("status")==wet);
  call("rain",{{"lpm",0}});
  auto start=[&]() {
    call("reset");
    CHECK(time==0);
    auto boot=call("boot");
    CHECK(boot["firmware"].toObject()["ready"]==1);
    CHECK(boot==call("boot"));
    CHECK(call("step")["loops"].toInteger()==boot["loops"].toInteger()+1);
    call("advance",{{"us",100000}});
  };
  auto job=[&]() {
    start();
    auto result=call("water",{{"litres",2}});
    auto pump=result["hardware"].toObject()["pump"].toObject();
    CHECK(pump["command"]==true && pump["engaged"]==false);
    call("water",{{"litres",2}},"rejected");
    result=call("advance",{{"us",1000000}});
    CHECK(result["hardware"].toObject()["pump"].toObject()["engaged"]==true);
    result=call("advance",{{"us",4000000}});
    auto fw=result["firmware"].toObject();
    CHECK(fw["manualBusy"]==0 && fw["deliveredMl"].toInt()>=2000);
    double pumped=result["water"].toObject()["pumpedL"].toDouble();
    CHECK(pumped>=2 && pumped<2.1);
    return result;
  };
  const auto first=job();
  const auto endTime=time;
  CHECK(first==job() && time==endTime);
  auto press=[&](QString key) { return call("press",{{"key",key}})["firmware"].toObject(); };
  start();
  press("left");
  press("middle");
  CHECK(press("right")["manualBusy"]==1);
  call("stop");
  CHECK(call("advance",{{"us",2000000}})["firmware"].toObject()["manualBusy"]==0);

  start();
  press("middle"); // Setup
  paneltest::highlight(pumpomat::SetupRow::Outlet,[&]{press("middle");},[&]{press("right");},false);
  press("right"); // Outlet meter off
  for (unsigned i=0;i<paneltest::moves(pumpomat::SetupRow::Outlet,pumpomat::SetupRow::Save);++i) press("middle");
  CHECK(press("right")["outletEnabled"]==0); // Save
  start();
  CHECK(call("status")["firmware"].toObject()["outletEnabled"]==1);
  call("nvm",{{"nvm","factory"}});
  call("reset",{{"settings",QJsonObject{{"outlet",false}}},{"utc",1736139600},{"zone","UTC"}});
  CHECK(call("boot")["firmware"].toObject()["outletEnabled"]==0);
  auto cut=call("power_cycle",{{"offUs",1500000}});
  CHECK(cut["utcUs"].toInteger()==1736139600000000LL+time);
  CHECK(cut["firmware"].toObject()["ready"]==0);
  CHECK(call("boot")["firmware"].toObject()["outletEnabled"]==0);
  call("reset",{{"nvm","factory"}});
  CHECK(call("boot")["firmware"].toObject()["outletEnabled"]==1);
  call("clock",{{"utc",0},{"zone","invalid"}},"invalid_argument");
  call("reset",{{"physics",QJsonObject{{"capacity_l",500}}},{"initialL",400}});
  call("inject",{{"atUs",1000},{"low_float","open"},{"inlet_percent",150}});
  CHECK(call("advance",{{"us",999}})["hardware"].toObject()["lowFloat"]=="normal");
  CHECK(call("advance",{{"us",1}})["hardware"].toObject()["lowFloat"]=="open");
  CHECK(call("inject",{{"inlet_pulses",10}})["hardware"].toObject()["inletCounter"]==15);
  call("inject",{{"atUs",999},{"low_float","closed"}},"invalid_argument");
  CHECK(call("clear_faults")["hardware"].toObject()["lowFloat"]=="normal");
  auto shot=call("screenshot");
  CHECK(QByteArray::fromBase64(shot["pixels"].toString().toLatin1()).size()==160*128*2);
  call("record",{{"events",QJsonArray{"low-fault"}},{"capacity",1}});
  call("inject",{{"low_float","open"}});
  call("clear_faults");
  auto trace=call("trace",{{"stop",true}});
  CHECK(trace["dropped"]==1 && trace["points"].toArray().size()==1);
  call("quit");
  CHECK(process.waitForFinished() || process.state()==QProcess::NotRunning);
  CHECK(process.exitCode()==0 && process.readAllStandardOutput().isEmpty());
  process.start();
  CHECK(process.waitForStarted());
  CHECK(send(R"({"cmd":"status","id":"fresh"})")["id"]=="fresh");
  process.closeWriteChannel();
  CHECK(process.waitForFinished() && process.exitCode()==0);
}
