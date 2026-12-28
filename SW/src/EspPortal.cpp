#include "EspWifi.h"
#include <WifiPortalPage.h>
#include <cJSON.h>

using namespace pumpomat;

namespace {
void reply(WebServer& server,cJSON* value) {
  char* json=cJSON_PrintUnformatted(value);
  server.send(json?200:503,"application/json",json?json:"{}");
  cJSON_free(json);
  cJSON_Delete(value);
}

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

bool credentials(const String& body,WifiCredentials& network) {
  if (body.length()>768 || body.indexOf("\\u0000")>=0) return false;
  auto obj=cJSON_ParseWithOpts(body.c_str(),nullptr,true);
  auto name=cJSON_GetObjectItemCaseSensitive(obj,"ssid");
  auto pass=cJSON_GetObjectItemCaseSensitive(obj,"password");
  if (cJSON_IsString(name) && cJSON_IsString(pass) &&
      strlen(name->valuestring)<sizeof(network.ssid) &&
      strlen(pass->valuestring)<sizeof(network.password)) {
    strcpy(network.ssid,name->valuestring);
    strcpy(network.password,pass->valuestring);
  }
  cJSON_Delete(obj);
  return network.valid();
}
}

void EspWifi::scan(WebServer& server) {
  if (!scanning) {
    scanCount=-1;
    scanning=esp_wifi_scan_start(nullptr,false)==ESP_OK;
  }
  if (scanning && scanCount<0)
    return server.send(200,"application/json","{\"scanning\":true}");
  auto list=cJSON_CreateArray();
  wifi_ap_record_t records[16];
  uint16_t count=16;
  if (scanning && esp_wifi_scan_get_ap_records(&count,records)==ESP_OK) {
    for (unsigned i=0;i<count;++i) {
      auto& ap=records[i];
      if (!ap.ssid[0]) continue;
      bool duplicate=false;
      for (unsigned j=0;j<i;++j)
        if (!strcmp((char*)records[j].ssid,(char*)ap.ssid) && records[j].authmode==ap.authmode)
          duplicate=true;
      if (duplicate) continue;
      auto item=cJSON_CreateObject();
      cJSON_AddStringToObject(item,"ssid",(char*)ap.ssid);
      cJSON_AddNumberToObject(item,"signal",ap.rssi);
      cJSON_AddBoolToObject(item,"locked",ap.authmode!=WIFI_AUTH_OPEN);
      cJSON_AddItemToArray(list,item);
    }
  }
  scanning=false;
  reply(server,list);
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
    auto obj=cJSON_CreateObject();
    const bool testing=manager.state()==WifiState::Testing;
    const char* state=finishing?"connected":!testing?"ready":
                      link()==WifiLink::WaitingForIp?"dhcp":"joining";
    cJSON_AddStringToObject(obj,"state",state);
    cJSON_AddStringToObject(obj,"error",problem(manager.error()));
    cJSON_AddStringToObject(obj,"ssid",target);
    cJSON_AddNumberToObject(obj,"seconds",(manager.setupRemaining(millis())+999)/1000);
    cJSON_AddBoolToObject(obj,"simulated",false);
    if (finishing) cJSON_AddStringToObject(obj,"address",address().toString().c_str());
    return reply(server,obj);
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
    if (!credentials(server.arg("plain"),network)) return server.send(400,"application/json","{}");
    return server.send(manager.submit(network,millis())?202:409,"application/json","{}");
  }
  deny();
}
