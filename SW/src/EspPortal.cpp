#include "EspWifi.h"
#include <WifiPortalPage.h>
#include "PortalJson.h"

using namespace pumpomat;

namespace {
const char* problem(WifiError error) {
  switch (error) {
    case WifiError::Rejected: return "password";
    case WifiError::Missing: return "missing";
    case WifiError::Dhcp: return "dhcp";
    case WifiError::Timeout: return "timeout";
    case WifiError::Storage: return "storage";
    case WifiError::None: return "";
    default: return "failed";
  }
}
}

void EspWifi::scan(WebServer& server) {
  if (!scanning) {
    scanCount=-1;
    scanning=esp_wifi_scan_start(nullptr,false)==ESP_OK;
  }
  if (scanning && scanCount<0)
    return server.send(200,"application/json","{\"scanning\":true}");
  wifi_ap_record_t records[portal::maxNetworks];
  uint16_t count=portal::maxNetworks;
  if (!scanning || esp_wifi_scan_get_ap_records(&count,records)!=ESP_OK) count=0;
  scanning=false;
  String list;
  if (!portal::scan(records,count,WIFI_AUTH_OPEN,list))
    return server.send(503,"application/json","{}");
  server.send(200,"application/json",list);
}

void EspWifi::portal(WebServer& server,WifiManager& manager) {
  auto deny=[&]{server.send(403,"application/json","{}");};
  auto client=server.client();
  auto peer=client.remoteIP();
  if (client.localIP()!=IPAddress(192,168,4,1) || peer[0]!=192 || peer[1]!=168 ||
      peer[2]!=4 || server.uri().startsWith("/api/")) return deny();
  const auto path=server.uri();
  bool get=server.method()==HTTP_GET;
  bool local=server.hostHeader()=="192.168.4.1" || server.hostHeader()=="192.168.4.1:80";
  if (!finishing && get && path!="/status" && path!="/scan") {
    if (local && path=="/setup")
      return server.send_P(200,"text/html; charset=utf-8",wifiPortalPage);
    // Redirect captive probes to the fixed AP host before issuing a key.
    server.sendHeader("Location",local ? String("http://192.168.4.1/setup#")+key :
                                         String("http://192.168.4.1/"));
    return server.send(302,"text/plain","");
  }
  if (!local || server.header("X-Setup-Key")!=key) return deny();
  if (get && path=="/status") {
    const bool testing=manager.state()==WifiState::Testing;
    const char* state=finishing?"connected":!testing?"ready":
                      link()==WifiLink::WaitingForIp?"dhcp":"joining";
    portal::Response reply;
    const String ip=finishing ? address().toString() : String();
    if (!reply.status(state,problem(manager.error()),target,(manager.setupRemaining(millis())+999)/1000,
                      finishing ? ip.c_str() : nullptr))
      return server.send(503,"application/json","{}");
    return server.send(200,"application/json",reply.bytes);
  }
  if (finishing || !manager.setupRemaining(millis())) return deny();
  if (get && path=="/scan") {
    if (manager.state()==WifiState::Testing) return server.send(200,"application/json","[]");
    return scan(server);
  }
  if (server.method()!=HTTP_POST || server.header("Origin")!="http://192.168.4.1" ||
      server.header("Content-Type")!="application/json") return deny();
  if (path=="/cancel") {
    server.send(200,"application/json","{}");
    manager.cancel(millis());
    return;
  }
  if (path=="/connect") {
    WifiCredentials network;
    const auto& body=server.arg("plain");
    if (!portal::credentials(body.c_str(),body.length(),network))
      return server.send(400,"application/json","{}");
    return server.send(manager.submit(network,millis())?202:409,"application/json","{}");
  }
  deny();
}
