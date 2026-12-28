#include "EspWifi.h"
#include <Preferences.h>
#include <esp_event.h>

using namespace pumpomat;

bool EspWifiStorage::load(WifiConfig& out) {
  Preferences nvs;
  if (!nvs.begin("pmwifi",false)) return false;
  out=WifiConfig{};
  if (!nvs.isKey("config")) return true;
  WifiRecord record;
  return nvs.getBytesLength("config")==sizeof(record) &&
         nvs.getBytes("config",&record,sizeof(record))==sizeof(record) && record.decode(out);
}

bool EspWifiStorage::save(const WifiConfig& config) {
  Preferences nvs;
  WifiRecord record;
  record.enabled=config.enabled;
  record.network=config.network;
  return nvs.begin("pmwifi",false) &&
         nvs.putBytes("config",&record,sizeof(record))==sizeof(record);
}

ESP_EVENT_DEFINE_BASE(PM_JOIN);

bool EspWifi::begin() {
  // Use the IDF driver directly so the Arduino STA reconnect handler cannot
  // restart a cancelled trial. Only the manager writes credentials to NVS.
  if (esp_netif_init()!=ESP_OK) return false;
  const auto loop=esp_event_loop_create_default();
  if (loop!=ESP_OK && loop!=ESP_ERR_INVALID_STATE) return false;
  station=esp_netif_create_default_wifi_sta();
  if (!station || !esp_netif_create_default_wifi_ap()) return false;
  wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
  init.nvs_enable=0;
  return esp_wifi_init(&init)==ESP_OK &&
         esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK &&
         esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,event,this)==ESP_OK &&
         esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,event,this)==ESP_OK &&
         esp_event_handler_register(PM_JOIN,ESP_EVENT_ANY_ID,event,this)==ESP_OK;
}

void EspWifi::event(void* arg,esp_event_base_t base,int32_t id,void* data) {
  auto& self=*static_cast<EspWifi*>(arg);
  if (base==PM_JOIN) {
    self.listening=id!=0;
    self.associated=false;
    self.result=WifiLink::Joining;
    self.acknowledged=id;
  } else if (base==WIFI_EVENT && id==WIFI_EVENT_SCAN_DONE) {
    self.scanCount=static_cast<wifi_event_sta_scan_done_t*>(data)->number;
  } else if (self.listening) {
    if (base==IP_EVENT && self.associated) self.result=WifiLink::Online;
    else if (base==WIFI_EVENT && id==WIFI_EVENT_STA_CONNECTED) {
      self.associated=true;
      self.result=WifiLink::WaitingForIp;
    } else if (base==WIFI_EVENT && id==WIFI_EVENT_STA_DISCONNECTED) {
      const auto reason=static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
      self.listening=false;
      if (reason==WIFI_REASON_NO_AP_FOUND) self.result=WifiLink::Missing;
      else if (reason==WIFI_REASON_AUTH_FAIL || reason==WIFI_REASON_HANDSHAKE_TIMEOUT ||
               reason==WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) self.result=WifiLink::Rejected;
      else self.result=WifiLink::Lost;
    }
  }
}

bool EspWifi::start(wifi_mode_t mode) {
  if (esp_wifi_set_mode(mode)!=ESP_OK) return false;
  if (!running) running=esp_wifi_start()==ESP_OK;
  return running;
}

bool EspWifi::openSetup() {
  // Start the radio for entropy, then configure WPA2 before starting the AP.
  if (!start(WIFI_MODE_STA)) return false;
  uint8_t mac[6]={};
  esp_wifi_get_mac(WIFI_IF_STA,mac);
  snprintf(name,sizeof(name),"PumpoMat-%02X%02X",mac[4],mac[5]);
  for (unsigned i=0;i<10;++i) password[i]='0'+esp_random()%10;
  for (unsigned i=0;i<32;++i) key[i]="0123456789abcdef"[esp_random()%16];
  if (esp_wifi_stop()!=ESP_OK) {
    shutdownAP();
    return false;
  }
  running=false;
  wifi_config_t cfg{};
  strcpy(reinterpret_cast<char*>(cfg.ap.ssid),name);
  strcpy(reinterpret_cast<char*>(cfg.ap.password),password);
  cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
  cfg.ap.channel=1;
  cfg.ap.max_connection=2;
  if (esp_wifi_set_mode(WIFI_MODE_APSTA)==ESP_OK &&
      esp_wifi_set_config(WIFI_IF_AP,&cfg)==ESP_OK &&
      start(WIFI_MODE_APSTA) && dns.start(53,"*",IPAddress(192,168,4,1))) return true;
  shutdownAP();
  return false;
}

void EspWifi::shutdownAP() {
  dns.stop();
  memset(key,0,sizeof(key));
  memset(password,0,sizeof(password));
  finishing=false;
  if (scanning) {
    esp_wifi_scan_stop();
    esp_wifi_clear_ap_list();
    scanning=false;
  }
  if (target[0] && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK) return;
  if (running) {
    esp_wifi_stop();
    running=false;
  }
}

void EspWifi::closeSetup() {
  if (!target[0]) return shutdownAP();
  // Only success leaves a station running. Permit a final read-only status poll.
  dns.stop();
  finishing=true;
  finishedAt=millis();
}

void EspWifi::service() {
  if (finishing) {
    if (millis()-finishedAt>=3000) shutdownAP();
  } else if (hotspot()) dns.processNextRequest();
}

void EspWifi::join(const WifiCredentials& network) {
  if (scanning) {
    esp_wifi_scan_stop();
    esp_wifi_clear_ap_list();
    scanning=false;
  }
  strcpy(target,network.ssid);
  wifi_config_t cfg{};
  memcpy(cfg.sta.ssid,network.ssid,strlen(network.ssid));
  memcpy(cfg.sta.password,network.password,strlen(network.password));
  cfg.sta.threshold.authmode=network.password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
  cfg.sta.pmf_cfg.capable=true;
  attempt=attempt==INT32_MAX ? 1 : attempt+1;
  // Queue the attempt boundary behind events from the previous disconnect.
  if (!start(hotspot()?WIFI_MODE_APSTA:WIFI_MODE_STA) ||
      esp_wifi_set_config(WIFI_IF_STA,&cfg)!=ESP_OK ||
      esp_event_post(PM_JOIN,attempt,nullptr,0,portMAX_DELAY)!=ESP_OK ||
      esp_wifi_connect()!=ESP_OK) {
    target[0]=0;
    result=WifiLink::Lost;
  }
}

void EspWifi::stopJoin() {
  target[0]=0;
  if (!running) return;
  esp_wifi_disconnect();
  esp_event_post(PM_JOIN,0,nullptr,0,portMAX_DELAY);
  if (finishing || !hotspot()) shutdownAP();
}

IPAddress EspWifi::address() const {
  esp_netif_ip_info_t info{};
  if (station) esp_netif_get_ip_info(station,&info);
  return IPAddress(info.ip.addr);
}

WifiLink EspWifi::link() const {
  if (!running || !target[0]) return WifiLink::Lost;
  if (acknowledged!=attempt) return WifiLink::Joining;
  auto state=result.load();
  if (state!=WifiLink::Online) return state;
  wifi_ap_record_t ap{};
  if (esp_wifi_sta_get_ap_info(&ap)!=ESP_OK || strcmp(target,(char*)ap.ssid)) return WifiLink::Lost;
  return uint32_t(address()) ? WifiLink::Online : WifiLink::WaitingForIp;
}

WifiUi EspWifi::display(const WifiManager& manager,bool synced) const {
  WifiUi ui;
  ui.available=true;
  ui.state=manager.state();
  ui.error=manager.error();
  ui.saved=manager.configured();
  strcpy(ui.ssid,target);
  if (ui.setup()) {
    strcpy(ui.hotspot,name);
    strcpy(ui.password,password);
    ui.seconds=(manager.setupRemaining(millis())+999)/1000;
  }
  if (ui.online()) {
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap)==ESP_OK) ui.signal=ap.rssi;
    address().toString().toCharArray(ui.address,sizeof(ui.address));
    ui.synced=synced;
  }
  return ui;
}
