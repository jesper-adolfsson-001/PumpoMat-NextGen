#include "EspOta.h"
#include "OtaAdapter.h"
#include <Preferences.h>
#include <esp_ota_ops.h>
#include <esp_flash.h>
#include <esp_littlefs.h>
#include <esp_timer.h>
#include <mbedtls/sha256.h>
#include <unistd.h>
#include <atomic>

// Arduino would otherwise accept a pending image before setup().
extern "C" bool verifyRollbackLater() { return true; }

namespace espota {
const ota::PublicKey& trustedKey();
const uint8_t* trustedBoot();
namespace {
using namespace ota;
const char stage[]="/stats/web/stage.tmp";
// EspNetwork owns the unique PMBUILD1 identity in the binary.
const uint8_t* webPin=nullptr;
webassets::Store* assets=nullptr;
Journal state{};
const esp_partition_t *running=nullptr,*target=nullptr;
bool supported=false,healthyTrial=false,attached=false,stateRead=false;
std::atomic<bool> waiting{false},ready{false};
esp_timer_handle_t deadline=nullptr;
esp_ota_img_states_t imageState=ESP_OTA_IMG_UNDEFINED;

bool layout(esp_partition_type_t type,esp_partition_subtype_t subtype,const char* label,
            uint32_t addr,uint32_t size) {
  auto p=esp_partition_find_first(type,subtype,label);
  return p && p->address==addr && p->size==size;
}
bool provisioned() {
#ifdef CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
  const auto boot=esp_ota_get_boot_partition();
  if (trustedKey().point[0]!=4 || !running || !target || !boot ||
      boot->address!=running->address || target->address==running->address ||
      (running->address!=0x10000 && running->address!=0x1b0000) ||
      target->address!=(running->address==0x10000 ? 0x1b0000 : 0x10000) ||
      !layout(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"app0",0x10000,slotBytes) ||
      !layout(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_1,"app1",0x1b0000,slotBytes) ||
      !layout(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,"otadata",0xe000,8192) ||
      !layout(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"spiffs",0x350000,0xa0000))
    return false;
  // Pin the complete USB-installed boot region, including erased padding.
  mbedtls_sha256_context ctx;
  mbedtls_sha256_init(&ctx);
  uint8_t data[512],hash[32];
  bool ok=!mbedtls_sha256_starts_ret(&ctx,0);
  for (unsigned a=0x1000;ok && a<0x8000;a+=sizeof(data))
    ok=esp_flash_read(nullptr,data,a,sizeof(data))==ESP_OK &&
       !mbedtls_sha256_update_ret(&ctx,data,sizeof(data));
  ok=ok && !mbedtls_sha256_finish_ret(&ctx,hash) && !memcmp(hash,trustedBoot(),32);
  mbedtls_sha256_free(&ctx);
  return ok;
#else
  return false;
#endif
}
bool save(const Journal& j) {
  Preferences prefs;
  return prefs.begin("pmota",false) && prefs.putBytes("boot1",&j,sizeof(j))==sizeof(j);
}
bool load() {
  Preferences prefs;
  if (!prefs.begin("pmota",false)) return false;
  if (!prefs.isKey("boot1")) {
    if (waiting) return false;
    state.accepted.slot=running->address;
    strcpy(state.accepted.version,"USB");
    memcpy(state.accepted.pin,webPin,32);
    return save(state);
  }
  return prefs.getBytesLength("boot1")==sizeof(state) &&
    prefs.getBytes("boot1",&state,sizeof(state))==sizeof(state) &&
    !state.accepted.version[19] && !state.trial.version[19];
}
bool space(unsigned bytes) {
  size_t total,used;
  return esp_littlefs_info("spiffs",&total,&used)==ESP_OK && used<=total &&
    webassets::Store::fits(bytes,total-used);
}

struct Flash : Device {
  esp_ota_handle_t handle=0;
  FILE* file=nullptr;
  size_t pos=0,length=0;
  bool begin(const Manifest& m) override {
    pos=0;
    length=m.firmwareBytes;
    if (!space(m.webBytes) || !assets->intact(webPin)) return false;
    Journal record=state;
    record.outcome=Outcome::Interrupted;
    if (!save(record)) return false;
    state=record;
    file=fopen(stage,"wb");
    return file && esp_ota_begin(target,OTA_WITH_SEQUENTIAL_WRITES,&handle)==ESP_OK;
  }
  bool app(const uint8_t* data,size_t n) override {
    return esp_ota_write(handle,data,n)==ESP_OK;
  }
  bool web(const uint8_t* data,size_t n) override {
    return fwrite(data,1,n,file)==n;
  }
  bool finish() override {
    auto h=handle;
    handle=0;
    if (esp_ota_end(h)!=ESP_OK || fflush(file) || fsync(fileno(file))) return false;
    int error=fclose(file);
    file=error ? nullptr : fopen(stage,"rb");
    return file;
  }
  bool read(uint8_t* data,size_t n) override {
    if (pos>=length) return fread(data,1,n,file)==n;
    if (n>length-pos || esp_partition_read(target,pos,data,n)!=ESP_OK) return false;
    pos+=n;
    return true;
  }
  bool publish(const uint8_t* pin) override {
    int error=fclose(file);
    file=nullptr;
    return !error && assets->intact(webPin) && assets->publish(pin);
  }
  bool persist(const Journal& intent) override { return save(intent); }
  bool select() override { return esp_ota_set_boot_partition(target)==ESP_OK; }
  void discard() override {
    if (handle) esp_ota_abort(handle);
    handle=0;
    if (file) fclose(file);
    file=nullptr;
    unlink(stage);
  }
} flash;
Transfer transfer(flash);
}

void startup() {
  running=esp_ota_get_running_partition();
  target=esp_ota_get_next_update_partition(nullptr);
  stateRead=running && esp_ota_get_state_partition(running,&imageState)==ESP_OK;
  if (stateRead && (imageState==ESP_OTA_IMG_PENDING_VERIFY || imageState==ESP_OTA_IMG_NEW)) {
    waiting=true;
    esp_timer_create_args_t args{};
    args.callback=[](void*){ esp_restart(); };
    args.name="ota-trial";
    if (esp_timer_create(&args,&deadline)!=ESP_OK ||
        esp_timer_start_once(deadline,20000000)!=ESP_OK) esp_restart();
  }
}
bool trial() { return waiting; }
void prepare(webassets::Store& store,const uint8_t* pin) {
  webPin=pin;
  assets=&store;
  if (!stateRead || !provisioned() || !assets->intact(webPin) || !load()) return;
  auto boot=decide(state,running->address,webPin,waiting,imageState==ESP_OTA_IMG_VALID);
  if (boot==Boot::Block) return;
  if (boot==Boot::Test) {
    healthyTrial=imageState==ESP_OTA_IMG_PENDING_VERIFY && esp_ota_check_rollback_is_possible();
    return;
  }
  if (boot!=Boot::Normal) {
    reconcile(state,boot==Boot::Reconcile);
    if (!save(state)) return;
  }
  unlink(stage);
  supported=imageState==ESP_OTA_IMG_VALID || imageState==ESP_OTA_IMG_UNDEFINED;
}
void serverReady(bool ok) { ready=ok; }
bool confirm(bool network,bool settings,bool outputs) {
  if (!waiting) return true;
  while (network && settings && outputs && healthyTrial && !ready) delay(10);
  Health checks{healthyTrial,settings,outputs,network && ready && attached,
                assets && assets->intact(webPin)};
  if (!checks.passed() || esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK) {
    if (esp_ota_check_rollback_is_possible()) esp_ota_mark_app_invalid_rollback_and_reboot();
    esp_timer_stop(deadline);
    return false;
  }
  esp_timer_stop(deadline);
  esp_timer_delete(deadline);
  reconcile(state,true);
  supported=save(state); // A reset between mark-valid and save recovers via Reconcile.
  waiting=false;
  return true;
}
bool available() { return supported; }

namespace {
// The web task owns the body, session and transfer. The controller alone
// touches OtaMaintenance. The manifest stays immutable from Ask to Free.
enum Gate { Free, Ask, Prompt, Granted, Cancel, Refused, Commit, FinalCheck, Failed };
std::atomic<Gate> gate{Free};
std::atomic<bool> local{true};
Manifest candidate{};
uint64_t nonce=0;
uint32_t ticket=0;
String owner,id,authority;
uint32_t touched=0;
bool installing=false,receiving=false,verified=false,policy=true;
const char* result=nullptr;

class Body : public RequestHandler {
 public:
  uint8_t bytes[4096];
  size_t size=0;
  bool done=false;
  bool canHandle(HTTPMethod method,String uri) override {
    size=0;
    done=false;
    return method==HTTP_POST && uri.startsWith("/api/v1/ota/");
  }
  bool canRaw(String) override { return true; }
  void raw(WebServer& s,String,HTTPRaw& r) override {
    if (r.status==RAW_START) {
      static_cast<Server&>(s).rawTimeout();
      if (s.clientContentLength()<0 || size_t(s.clientContentLength())>sizeof(bytes) ||
          s.header("Transfer-Encoding").length()) s.client().stop();
    } else if (r.status==RAW_WRITE) {
      if (r.currentSize>sizeof(bytes)-size || r.totalSize>size_t(s.clientContentLength())) {
        s.client().stop();
        return;
      }
      memcpy(bytes+size,r.buf,r.currentSize);
      size+=r.currentSize;
    } else if (r.status==RAW_END) done=size==size_t(s.clientContentLength());
  }
};
Body* body=nullptr;

void stop(const char* reason) {
  if (installing) gate=Cancel;
  if (receiving) {
    state.outcome=!strcmp(reason,"invalid") ? Outcome::Invalid :
                  !strcmp(reason,"write-failed") ? Outcome::WriteFailed : Outcome::Cancelled;
    if (!save(state)) supported=false;
  }
  transfer.abort();
  owner="";
  authority="";
  id="";
  installing=receiving=verified=false;
  result=reason;
}
uint32_t number(const String& value) {
  if (!value.length() || value.length()>7) return UINT32_MAX;
  uint32_t n=0;
  for (unsigned i=0;i<value.length();++i) {
    if (!isDigit(value[i])) return UINT32_MAX;
    n=n*10+value[i]-'0';
  }
  return n;
}
const char* outcome() {
  if (result) return result;
  if (state.outcome==Outcome::Installed) return "installed";
  if (state.outcome==Outcome::RolledBack) return "rolled-back";
  if (state.outcome==Outcome::Interrupted) return "interrupted";
  if (state.outcome==Outcome::Cancelled) return "cancelled";
  if (state.outcome==Outcome::WriteFailed) return "write-failed";
  if (state.outcome==Outcome::Invalid) return "invalid";
  return "original";
}
const char* phase() {
  if (!id.length()) return "idle";
  if (!installing) return "review";
  if (verified) return "checked";
  if (receiving) return "receiving";
  return gate==Prompt ? "approval" : "requested";
}
bool expired() {
  return policy!=local || millis()-touched>=(receiving ? 30000u : installing ? 65000u : 60000u);
}
}

bool maintenance() { return installing; }
void attach(Server& server) {
  body=new(std::nothrow) Body;
  if (body) { server.addHandler(body); attached=true; }
  else supported=false;
}
void controller(pumpomat::Application& a) {
  auto& update=a.firmwareUpdate();
  local=a.localApprovalRequired();
  auto g=gate.load();
  if (g==Free || g==Refused || g==Failed) return;
  if (g==Cancel) {
    if (ticket) update.cancel(nonce,ticket);
    ticket=0;
    gate=Free;
    return;
  }
  if (g==Ask) {
    ticket=policy==local ? update.request(nonce,candidate) : 0;
    gate.compare_exchange_strong(g,ticket ? Prompt : Refused);
    return;
  }
  bool ok=update.approved(nonce,ticket,candidate);
  // An interlock may have changed in the cycle when the web task requested
  // commit. Wait through one complete input scan before selecting the slot.
  if (g==Commit) {
    gate=ok ? FinalCheck : Failed;
    return;
  }
  if (g==FinalCheck) {
    Serial.printf("OTA controller stack remaining %u\n",unsigned(uxTaskGetStackHighWaterMark(nullptr)));
    if (ok && transfer.activate(state,target->address)) esp_restart();
    gate=Failed;
    return;
  }
  gate.compare_exchange_strong(g,ok ? Granted : update.pending() ? Prompt : Refused);
}

void tick(bool online,pumpomat::WebAccess& auth) {
  if (!id.length()) return;
  if (!online || !auth.locked() || !auth.valid(owner.c_str(),esp_timer_get_time()/1000) ||
      expired() || gate==Refused) return stop("cancelled");
  if (!installing || gate!=Granted) return;
  if (!receiving) {
    if (!transfer.start(candidate)) return stop("write-failed");
    receiving=true;
    touched=millis();
  } else if (verified) {
    Gate g=Granted;
    if (!gate.compare_exchange_strong(g,Commit)) return stop("cancelled");
    while (gate==Commit || gate==FinalCheck) delay(1);
    stop("write-failed");
  } else if (transfer.complete()) {
    if (!transfer.verify()) return stop("invalid");
    Serial.printf("OTA web stack remaining %u, heap %u\n",
                  unsigned(uxTaskGetStackHighWaterMark(nullptr)),ESP.getFreeHeap());
    verified=true;
  }
}

void handle(Server& s,const String& token) {
  auto error=[&](int code){ s.send(code,"application/json","{}"); };
  const String path=s.uri().substring(sizeof("/api/v1/ota/")-1);
  const String request=s.header("X-PumpoMat-Request");
  const bool bound=id.length() && owner==token && authority==s.hostHeader() && request==id;
  char json[320];
  if (s.method()==HTTP_GET && path=="status") {
    if (request.length() && !bound) return error(409);
    snprintf(json,sizeof(json),
      "{\"simulated\":false,\"phase\":\"%s\",\"result\":\"%s\",\"version\":\"%s\","
      "\"sequence\":%u,\"localApproval\":%s,\"chunkBytes\":4096,\"offset\":%u}",
      phase(),outcome(),state.accepted.version,state.accepted.sequence,local ? "true":"false",
      bound ? transfer.offset() : 0);
    return s.send(200,"application/json",json);
  }
  if (s.method()!=HTTP_POST || !body || !body->done ||
      (body->size && s.header("Content-Type")!="application/octet-stream")) return error(400);
  if (path=="review") {
    if (id.length() || gate!=Free || request.length()) return error(409);
    if (uxTaskGetStackHighWaterMark(nullptr)<2048 || ESP.getMaxAllocHeap()<16384)
      return error(503);
    if (inspect(body->bytes,body->size,number(s.header("X-PumpoMat-Size")),trustedKey(),
                state.accepted.sequence,candidate)!=Result::Ok ||
        !space(candidate.webBytes) || !assets->intact(webPin)) return error(422);
    char key[33];
    snprintf(key,sizeof(key),"%08x%08x%08x%08x",esp_random(),esp_random(),esp_random(),esp_random());
    id=key;
    owner=token;
    authority=s.hostHeader();
    if (id.length()!=32 || owner!=token || !authority.length()) { stop("cancelled"); return error(503); }
    esp_fill_random(&nonce,sizeof(nonce));
    policy=local;
    touched=millis();
    snprintf(json,sizeof(json),
      "{\"id\":\"%s\",\"version\":\"%s\",\"sequence\":%u,\"firmwareBytes\":%u,"
      "\"webBytes\":%u,\"localApproval\":%s}",key,candidate.version,candidate.sequence,
      candidate.firmwareBytes,candidate.webBytes,policy ? "true":"false");
    return s.send(200,"application/json",json);
  }
  if (!bound || expired()) return error(409);
  if (path=="cancel" && !body->size) { stop("cancelled"); return error(200); }
  if (path=="install" && !body->size && !installing) {
    installing=true;
    touched=millis();
    gate=Ask;
    return error(202);
  }
  if (path!="chunk" || !receiving || gate!=Granted || verified || !body->size ||
      number(s.header("X-PumpoMat-Offset"))!=transfer.offset() ||
      body->size>candidate.firmwareBytes+candidate.webBytes-transfer.offset()) return error(409);
  if (!transfer.append(transfer.offset(),body->bytes,body->size)) {
    stop("write-failed");
    return error(503);
  }
  touched=millis();
  snprintf(json,sizeof(json),"{\"offset\":%u}",transfer.offset());
  s.send(200,"application/json",json);
}
}
