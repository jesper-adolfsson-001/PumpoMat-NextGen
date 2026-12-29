#include "../src/PortalJson.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <cstdlib>

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Portal JSON check failed at line %d\n",__LINE__); std::exit(1); \
} } while (false)

namespace {
struct Ap {
  uint8_t ssid[33]={};
  int rssi=-72,authmode=0;
};
struct Output {
  QByteArray bytes;
  int remaining=100;
  bool concat(const char* s) {
    if (!remaining--) return false;
    bytes.append(s);
    return true;
  }
};
}

int main() {
  pumpomat::WifiCredentials network;
  auto parse=[&](const QByteArray& data) {
    return portal::credentials(data.constData(),data.size(),network);
  };
  CHECK(parse(R"({"password":"pass\"\\word","ssid":"\u00c5 \ud83c\udf27"})"));
  CHECK(QByteArray(network.ssid)=="\xc3\x85 \xf0\x9f\x8c\xa7");
  CHECK(QByteArray(network.password)=="pass\"\\word");
  CHECK(parse(R"({"ssid":"\uD83C\uDF27","password":""})"));
  CHECK(QByteArray(network.ssid)=="\xf0\x9f\x8c\xa7");
  auto body=[](int name,int pass) {
    return QByteArray("{\"ssid\":\"")+QByteArray(name,'s')+"\",\"password\":\""+QByteArray(pass,'p')+"\"}";
  };
  CHECK(parse(body(32,63)));
  CHECK(strlen(network.ssid)==32 && strlen(network.password)==63);
  CHECK(!parse(body(33,63)) && !parse(body(32,64)) && !parse(body(0,8)) && !parse(body(1,7)));
  CHECK(parse(body(1,0).leftJustified(768,' ')));
  CHECK(!parse(body(1,0).leftJustified(769,' ')));
  CHECK(!parse(body(1,0)+QByteArray(1,'\0')));
  for (auto bad:{R"({"ssid":"x"})",R"({"ssid":"x","password":false})",
                 R"({"ssid":"x","ssid":"y","password":""})",R"({"ssid":"x","password":""}x)",
                 R"({"ssid":"x\u0000y","password":""})",R"({"ssid":"\ud800","password":""})",
                 R"({"ssid":"x\udfff","password":""})",R"({"ssid":"x\q","password":""})",
                 R"({ssid:"x","password":""})",R"({'ssid':'x','password':''})",
                 R"({"ssid":"x","password":"")"}) CHECK(!parse(bad));
  CHECK(QByteArray(network.ssid)=="s" && !*network.password);

  Ap aps[16];
  for (unsigned i=0;i<16;++i) {
    memset(aps[i].ssid,i+1,32);
    aps[i].authmode=i%2;
  }
  Output out;
  CHECK(portal::scan(aps,16,0,out));
  auto list=QJsonDocument::fromJson(out.bytes).array();
  CHECK(list.size()==16);
  for (int i=0;i<16;++i) {
    const auto ap=list.at(i).toObject();
    CHECK(ap.size()==3 && ap["ssid"].toString().toUtf8()==QByteArray(32,char(i+1)));
    CHECK(ap["signal"].toInt()==-72 && ap["locked"].isBool() && ap["locked"].toBool()==bool(i%2));
  }
  strcpy(reinterpret_cast<char*>(aps[0].ssid),"A\"\\\n\xc3\x85");
  aps[1]=aps[2]=aps[0];
  aps[2].authmode=1;
  aps[3]={};
  out={};
  CHECK(portal::scan(aps,4,0,out));
  list=QJsonDocument::fromJson(out.bytes).array();
  CHECK(list.size()==2 && list.at(0)["ssid"].toString().toUtf8()=="A\"\\\n\xc3\x85");
  out.remaining=1;
  CHECK(!portal::scan(aps,16,0,out));
  out={};
  CHECK(!portal::scan(aps,17,0,out));
  CHECK(portal::scan(aps,0,0,out) && out.bytes=="[]");

  portal::Response reply;
  CHECK(reply.status("ready","password","villa",120,nullptr));
  auto status=QJsonDocument::fromJson(reply.bytes).object();
  CHECK(status.size()==5 && status["error"]=="password" && status["seconds"].toInt()==120);
  CHECK(!status.contains("password") && !status.contains("address") && !status["simulated"].toBool(true));
  CHECK(reply.status("connected","",reinterpret_cast<const char*>(aps[15].ssid),0,"192.168.100.120"));
  status=QJsonDocument::fromJson(reply.bytes).object();
  CHECK(status.size()==6 && status["address"]=="192.168.100.120");
  CHECK(status["ssid"].toString().toUtf8()==QByteArray(32,16));
}
