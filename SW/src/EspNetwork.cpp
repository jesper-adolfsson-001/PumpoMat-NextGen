#include <Arduino.h>
#include "EspWifi.h"
#include "EspOta.h"
#include "EspForecast.h"
#include <ForecastRefresh.h>
#include <PumpoMat.h>
#include <esp_timer.h>
#include <esp_sntp.h>
#include <WebServer.h>
#include <Preferences.h>
#include <esp_system.h>
#include <WebPin.h>
#include "WebAssets.h"
#include <esp_littlefs.h>
#include <sys/stat.h>
#include <unistd.h>
#include <errno.h>

bool mountWebVolume(bool installing);
#include "CloudPost.h"
#include <memory>
#include <new>
#include <Network.h>
#ifdef PM_NETWORK_CHECK
// Link the network-enabled image without reading any private settings.
#define PM_DEVICE_KEY "compile-only-not-a-secret"
#define PM_NTP "time.invalid"
#define PM_CLOUD_URL "https://cloud.invalid/"
#define PM_CLOUD_TOKEN "compile-only"
#define PM_CLOUD_CA "compile-only"
#elif __has_include("NetworkConfig.h")
#include "NetworkConfig.h"
#else
#include "NetworkConfig.example.h"
#endif

namespace {
using namespace pumpomat;
const bool cloudEnabled=strlen(PM_DEVICE_KEY)>=16 && !strncmp(PM_CLOUD_URL,"https://",8) &&
                        strlen(PM_CLOUD_TOKEN) && strlen(PM_CLOUD_CA);
WifiMailbox mailbox;
std::atomic<bool> synced{false};
cloud::Link connected;
EspWifi radio;
EspWifiStorage storage;
WifiManager manager(radio,storage);
// Only the firmware loop touches the live application. No network I/O
// runs under the lock or on the controller task.
portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
Network snapshot;

Network latest() {
  portENTER_CRITICAL(&guard);
  Network copy = snapshot;
  portEXIT_CRITICAL(&guard);
  return copy;
}

int submit(const char* path,bool local=false) {
  portENTER_CRITICAL(&guard);
  int result = connected ? snapshot.post(path,local) : 503;
  portEXIT_CRITICAL(&guard);
  return result;
}

webassets::Store webStore;

// USB only, once after the intro, before the controller loop and Wi-Fi.
// A normal boot never waits for a serial client or modifies the filesystem.
void prepareWeb() {
  uint8_t request[7+32];
  const bool install=!espota::trial() && Serial.available()>=int(sizeof(request)) &&
    Serial.readBytes(request,sizeof(request))==sizeof(request) && !memcmp(request,"PMWEB1\n",7);
  const bool matching=install && !memcmp(request+7,webPin,32);
  const bool mounted=mountWebVolume(matching);
  const bool current=mounted && webStore.select(webPin);
  if (!install) return;
  if (!matching) { Serial.println("PMWEB failed: firmware mismatch"); return; }
  if (current) { Serial.println("PMWEB current"); return; }
  if (!mounted || (mkdir("/stats/web",0755) && errno!=EEXIST)) {
    Serial.println("PMWEB failed: volume unavailable");
    return;
  }
  // Reclaim only an interrupted web upload. Never remove week records.
  unlink("/stats/web/stage.tmp");
  size_t total=0,used=0;
  if (esp_littlefs_info("spiffs",&total,&used)!=ESP_OK || used>total) {
    Serial.println("PMWEB failed: capacity unavailable");
    return;
  }
  struct SerialReader final : webassets::Reader {
    uint32_t start=millis();
    bool receive(uint8_t* data,unsigned length) override {
      Serial.printf("PMWEB read %u\n",length);
      unsigned got=0;
      const uint32_t blockStart=millis();
      while (got<length) {
        if (millis()-blockStart>2000 || millis()-start>20000) return false;
        const int n=Serial.available();
        if (n<=0) { delay(1); continue; }
        got+=Serial.readBytes(data+got,unsigned(n)<length-got ? unsigned(n) : length-got);
      }
      return true;
    }
  } source;
  Serial.println(webStore.install(source,webBytesOnDisk,webPin,total-used) ?
                 "PMWEB installed" : "PMWEB failed: transfer, integrity or free space");
}

void sendAsset(WebServer& server,int index) {
  const unsigned length=webStore.size(index);
  if (!length) {
    server.send(503,"text/html; charset=utf-8","Sprinkl assets unavailable. <a href='/'>Open recovery dashboard</a>");
    return;
  }
  server.sendHeader("Content-Encoding",webassets::encoding);
  server.sendHeader("X-Content-Type-Options","nosniff");
  server.sendHeader("Content-Security-Policy",
    "default-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'");
  server.setContentLength(length);
  server.send(200,webassets::assets[index].type,"");
  struct ClientWriter final : webassets::Writer {
    WiFiClient client;
    uint32_t start=millis();
    explicit ClientWriter(WiFiClient socket):client(socket) {}
    bool send(const uint8_t* bytes,unsigned n) override {
      return millis()-start<5000 && client.connected() && client.write(bytes,n)==n;
    }
  } writer(server.client());
  if (!webStore.stream(index,writer)) writer.client.stop();
}

class DeviceAccess final : public WebStorage {
 public:
  bool load(WebConfig& cfg) {
    Preferences n;
    if (!n.begin("pmweb",false)) return false;
    if (!n.isKey("access")) return true;
    return n.getBytesLength("access")==sizeof(cfg) &&
           n.getBytes("access",&cfg,sizeof(cfg))==sizeof(cfg) && cfg.valid();
  }
  bool saveWeb(const WebConfig& cfg) override {
    Preferences n;
    return n.begin("pmweb",false) && n.putBytes("access",&cfg,sizeof(cfg))==sizeof(cfg);
  }
  void randomWeb(uint8_t* bytes,size_t size) override { esp_fill_random(bytes,size); }
};
DeviceAccess webStorage;
WebAccess auth(webStorage);
uint64_t accessTime() { return uint64_t(esp_timer_get_time())/1000; }

void serve(void*) {
  if (!radio.begin()) { vTaskDelete(nullptr); return; }
  WebConfig initial;
  if (webStorage.load(initial) && (!espota::trial() || initial.valid()))
    auth.init(initial,strlen(PM_DEVICE_KEY)>=16);
  sntp_set_time_sync_notification_cb([](struct timeval*){ synced=true; });
  espota::Server server;
  if (espota::available() || espota::trial()) espota::attach(server);
  const char* keys[] = {"X-PumpoMat-Key","X-Setup-Key","Origin","Content-Type",
                        "X-PumpoMat-Proof","X-PumpoMat-New","X-PumpoMat-Remember",
                        "X-PumpoMat-Request","X-PumpoMat-Size","X-PumpoMat-Offset","Transfer-Encoding"};
  server.collectHeaders(keys,sizeof(keys)/sizeof(*keys));
  server.onNotFound([&]{
    server.sendHeader("Cache-Control",webassets::cache);
    server.sendHeader("X-Frame-Options","DENY");
    server.sendHeader("Referrer-Policy","no-referrer");
    if (radio.hotspot()) return radio.portal(server,manager);
    if (!connected || !auth.enabled() || server.client().localIP()!=radio.address() ||
        (server.hostHeader()!=radio.address().toString() && server.hostHeader()!=radio.address().toString()+":80"))
      return server.send(403,"application/json","{}");
    if (server.method()==HTTP_GET && server.uri()=="/") {
      server.send(200,"text/html",Network::page());
      return;
    }
    if (server.method()==HTTP_GET && server.uri().startsWith("/app/")) {
      const int index=webassets::route(server.uri().c_str());
      if (index<0) return server.send(404,"application/json","{}");
      return sendAsset(server,index);
    }
    const String origin=server.header("Origin");
    if ((server.method()==HTTP_POST || origin.length()) && origin!="http://"+radio.address().toString())
      return server.send(403,"application/json","{}");
    const auto now=accessTime();
    const String token=server.header("X-PumpoMat-Key");
    if (server.method()==HTTP_POST && server.uri().startsWith("/api/v1/access/")) {
      if (espota::maintenance() && server.uri()=="/api/v1/access/change")
        return server.send(409,"application/json","{}");
      const char* issued=nullptr;
      const int status=auth.request(server.uri().c_str()+sizeof("/api/v1/access/")-1,token.c_str(),
        server.header("X-PumpoMat-Proof").c_str(),server.header("X-PumpoMat-New").c_str(),
        server.header("X-PumpoMat-Remember")=="1",now,issued);
      if (issued) server.sendHeader("X-PumpoMat-Session",issued);
      return server.send(status,"application/json","{}");
    }
    const bool anonymous=!auth.locked() && !token.length() && server.method()==HTTP_GET &&
      (server.uri()=="/api/v1/info" || server.uri()=="/api/v1/status");
    const bool legacy=!server.uri().startsWith("/api/v1/");
    if (!anonymous && !auth.valid(token.c_str(),now) && (!legacy || auth.verify(token.c_str(),now)!=200))
      return server.send(403,"application/json","{}");
    const bool operatorAccess=espota::available() && auth.locked() && !anonymous && !legacy;
    if (operatorAccess && espota::maintenance() && server.method()==HTTP_POST &&
        server.uri()=="/api/v1/watering/stop")
      return server.send(submit("/api/stop",true),"application/json","{}");
    if (server.uri().startsWith("/api/v1/ota/")) {
      if (!operatorAccess) return server.send(403,"application/json","{}");
      return espota::handle(server,token);
    }
    if (operatorAccess && server.method()==HTTP_GET && server.uri()=="/api/v1/info") {
      char info[128];
      snprintf(info,sizeof(info),"{\"apiVersion\":1,\"role\":\"operator\",\"features\":[\"status\",\"home\",\"ota\"],\"statusMaxBytes\":%u}",Network::webBytes-1);
      return server.send(200,"application/json",info);
    }
    if (server.method()==HTTP_POST && (!legacy || strlen(PM_DEVICE_KEY)<16))
      return server.send(403,"application/json","{}");
    if (server.method()==HTTP_GET) {
      char body[pumpomat::Network::webBytes];
      const int code=latest().get(server.uri().c_str(),body,sizeof(body));
      server.send(code,"application/json",code==200 ? body : "{}");
      return;
    }
    int code = server.method()==HTTP_POST ? submit(server.uri().c_str(),true) : 404;
    server.send(code,"application/json","{}");
  });
  if (espota::trial()) {
    server.begin();
    const bool ok=server.listening() && auth.ready() && auth.locked() && auth.enabled();
    server.stop();
    espota::serverReady(ok);
    while (espota::trial()) delay(5);
  }
  manager.boot(millis());
  bool serving=false;
  uint32_t lastDisplay=0;
  WifiState displayed=WifiState::Off;
  for (;;) {
    portENTER_CRITICAL(&guard);
    const auto action=mailbox.action();
    portEXIT_CRITICAL(&guard);
    const auto now=millis();
    const bool radioAction=action!=WifiAction::None && action<=WifiAction::Reset;
    webAction(auth,action,accessTime(),false);
    if (radioAction) connected.set(false,cloudEnabled);
    switch (action) {
      case WifiAction::Renew: manager.cancel(now); manager.startSetup(now); break;
      case WifiAction::Setup: manager.startSetup(now); break;
      case WifiAction::Cancel: manager.cancel(now); break;
      case WifiAction::Reconnect: manager.reconnect(now); break;
      case WifiAction::Forget: manager.forget(now); break;
      case WifiAction::Enable: manager.setEnabled(true,now); break;
      case WifiAction::Disable: manager.setEnabled(false,now); break;
      case WifiAction::Reset: manager.factoryReset(now); break;
      default: break;
    }
    manager.tick(millis());
    radio.service();
    const bool online=manager.state()==WifiState::Online && !radio.hotspot();
    if (online && !connected) {
      synced=false;
      configTime(0,0,PM_NTP);
    } else if (!online && sntp_enabled()) {
      sntp_stop();
      synced=false;
    }
    connected.set(online,cloudEnabled);
    if (action!=WifiAction::None || displayed!=manager.state() || now-lastDisplay>=250 || !lastDisplay) {
      auto ui=radio.display(manager,synced);
      ui.web=auth.view(accessTime(),online ? ui.address : "");
      displayed=ui.state;
      lastDisplay=now;
      portENTER_CRITICAL(&guard);
      mailbox.publish(action,ui);
      portEXIT_CRITICAL(&guard);
    }

    const bool needed=radio.hotspot() || (online && auth.enabled());
    if (serving && (!needed || radioAction)) {
      server.stop();
      serving=false;
    }
    if (needed && !serving) {
      server.begin();
      serving=true;
    }
    espota::tick(online && !radioAction,auth);
    if (serving) server.handleClient();
    delay(20);
  }
}

void exchange() {
  cloud::Stream stream(connected);
  Network data=latest();
  if (!data.ready || !data.utc || !stream.remaining()) return;
  std::unique_ptr<cloud::Buffer> buffer(new(std::nothrow) cloud::Buffer);
  if (!buffer) return;
  char body[Network::statusBytes];
  if (!data.status(body,sizeof(body))) return;
  const auto action=cloud::post(stream,*buffer,PM_CLOUD_URL,PM_CLOUD_CA,PM_CLOUD_TOKEN,body);
  if (action && stream.remaining()) submit(action);
}

// Share one outbound task so cloud and weather never allocate TLS sessions
// concurrently. The HTTP server, Wi-Fi manager and controller stay independent.
QueueHandle_t requests=nullptr,replies=nullptr;
TaskHandle_t worker=nullptr;
uint64_t wanted=0;

void outbound(void*) {
  uint32_t lastCloud=millis();
  for (;;) {
    WeatherRequest request;
    if (xQueueReceive(requests,&request,cloudEnabled ? pdMS_TO_TICKS(250) : portMAX_DELAY)==pdTRUE &&
        currentRequest(request)) {
      WeatherReply result;
      fetchWeather(request,result);
      if (currentRequest(request)) xQueueOverwrite(replies,&result);
    }
    if (cloudEnabled && millis()-lastCloud>=30000) {
      exchange();
      lastCloud=millis();
    }
  }
}

bool ensureWorker() {
  if (worker) return true;
  if (!requests) requests=xQueueCreate(1,sizeof(WeatherRequest));
  if (!replies) replies=xQueueCreate(1,sizeof(WeatherReply));
  return requests && replies && xTaskCreate(outbound,"outbound",12288,nullptr,1,&worker)==pdPASS;
}
}

bool currentRequest(const WeatherRequest& request) {
  portENTER_CRITICAL(&guard);
  const bool valid=request.ticket==wanted;
  portEXIT_CRITICAL(&guard);
  return valid && connected && esp_timer_get_time()<request.deadlineUs;
}

bool beginNetwork() {
  prepareWeb();
  espota::prepare(webStore,webPin);
  if (xTaskCreate(serve,"web",14336,nullptr,1,nullptr)!=pdPASS) return false;
  if (cloudEnabled) ensureWorker();
  return true;
}

void pollForecast(pumpomat::Application& app,const pumpomat::Network& net,
                  pumpomat::ForecastRefresh& source) {
  const auto prior=source.ui;
  const auto now=esp_timer_get_time();
  // Deliver before tick so a completed result can be used at the start minute.
  // tick rechecks the settings revision and clock before publishing the result.
  if (source.transportTicket() && replies) {
    static WeatherReply reply;
    if (xQueueReceive(replies,&reply,0)==pdTRUE) {
      if (source.et0Ticket()) source.receiveEt0(reply.ticket,reply.error ? nullptr : &reply.et0);
      else source.receive(reply.ticket,reply.forecast,reply.received,reply.error);
    }
  }
  source.tick(app,net,connected,now);
  const auto ticket=source.transportTicket();
  if (ticket!=wanted) {
    portENTER_CRITICAL(&guard);
    wanted=ticket;
    portEXIT_CRITICAL(&guard);
    if (ticket) {
      const auto& loc=app.forecastSettings().weather;
      WeatherRequest request{ticket,now+12000000,loc.latitude,loc.longitude,{}};
      if (source.et0Ticket()) request.window=source.et0Window();
      if (ensureWorker()) xQueueOverwrite(requests,&request);
      else if (source.et0Ticket()) source.receiveEt0(ticket,nullptr);
      else source.receive(ticket,pumpomat::RainForecast{},net.utc,"No memory");
    }
  }
  if (prior.state!=source.ui.state || prior.updated!=source.ui.updated) app.forecastStatusChanged();
}

void pollNetwork(pumpomat::Network& live,pumpomat::WifiUi& ui) {
  const auto now = time(nullptr);
  live.utc = now>=1577836800 ? now : 0;
  portENTER_CRITICAL(&guard);
  mailbox.poll(ui);
  live.pending = snapshot.pending;
  live.pendingLitres = snapshot.pendingLitres;
  live.stockholm = snapshot.stockholm;
  snapshot = live;
  snapshot.pending = pumpomat::Command::None;
  portEXIT_CRITICAL(&guard);
}
