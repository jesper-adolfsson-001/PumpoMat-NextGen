#include "Runtime.h"
#include "CloudPost.h"
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <string>

#define CHECK(expr) do { if (!(expr)) { \
  std::fprintf(stderr,"Line %d failed: %s\n",__LINE__,#expr); std::exit(1); \
} } while (false)

struct FakeTls {
  std::string ca,request,response;
  int64_t now=0;
  int fragment=4096,port=443;
  bool handshake=true,closed=false,destroyed=false,failWrite=false;
  std::function<void()> duringRead;
} tls;

int64_t esp_timer_get_time() { return tls.now; }
FakeTls* esp_transport_ssl_init() { return &tls; }
void esp_transport_ssl_set_cert_data(FakeTls*,const char* pem,int count) {
  tls.ca.assign(pem,count);
}
int esp_transport_connect(FakeTls*,const char* host,int port,int timeout) {
  CHECK(tls.ca=="test CA" && std::string(host)=="test.invalid" && port==tls.port);
  CHECK(timeout==5000);
  return tls.handshake ? 0 : -1;
}
int esp_transport_write(FakeTls*,const char* bytes,int size,int timeout) {
  CHECK(timeout>0 && timeout<=5000);
  if (tls.failWrite) return -1;
  int n=std::min(size,7);
  tls.request.append(bytes,n);
  return n;
}
int esp_transport_read(FakeTls*,char* bytes,int size,int timeout) {
  CHECK(timeout>0 && timeout<=5000);
  if (tls.duringRead) tls.duringRead();
  int n=std::min({size,tls.fragment,int(tls.response.size())});
  tls.response.copy(bytes,n);
  tls.response.erase(0,n);
  return n;
}
int esp_transport_close(FakeTls*) { tls.closed=true; return 0; }
int esp_transport_destroy(FakeTls*) { CHECK(tls.closed); tls.destroyed=true; return 0; }

cloud::Link linkState;
std::string sendStatus(const char* url="https://test.invalid/exchange",const char* token="secret") {
  cloud::Stream stream(linkState);
  cloud::Buffer buffer;
  auto path=cloud::post(stream,buffer,url,"test CA",token,"{}");
  return path ? path : "";
}

const std::string ok="HTTP/1.1 200 OK\r\n";
const std::string stop="X-PumpoMat-Command: /api/stop\r\n";
void protocol() {
  cloud::Link offline;
  offline.set(true,false);
  CHECK(offline);
  offline.set(false,false);
  CHECK(!offline);
  linkState.set(true,true);
  tls.fragment=1;
  tls.port=8443;
  tls.response=ok+"Content-Length: 4\r\nx-pumpomat-command:\t/api/stop \r\n\r\nbody";
  CHECK(sendStatus("https://test.invalid:8443/v1/post?id=2")=="/api/stop");
  CHECK(tls.destroyed && tls.response=="body");
  CHECK(tls.request=="POST /v1/post?id=2 HTTP/1.1\r\nHost: test.invalid:8443\r\n"
        "Content-Type: application/json\r\nAuthorization: Bearer secret\r\n"
        "Content-Length: 2\r\nConnection: close\r\n\r\n{}");
  for (const auto& response:{
       ok+"\r\n", "HTTP/1.1 204 No Content\r\n"+stop+"\r\n",
       "HTTP/1.1 307 Redirect\r\nLocation: https://other.invalid/\r\n"+stop+"\r\n",
       ok+stop,ok+stop+stop+"\r\n",ok+stop+" broken\r\n\r\n",
       ok+"X-PumpoMat-Command: /api/stop extra\r\n\r\n",
       ok+"X-PumpoMat-Command: /api/stop"+std::string(1,'\0')+"x\r\n\r\n",
       ok+"X-PumpoMat-Command: /api/"+std::string(64,'x')+"\r\n\r\n",
       ok+"X-Long: "+std::string(cloud::capacity,'x')+"\r\n"+stop+"\r\n"}) {
    tls={};
    tls.response=response;
    CHECK(sendStatus().empty() && tls.destroyed);
    CHECK(tls.request.find("POST ",1)==std::string::npos);
  }
  tls={};
  CHECK(sendStatus("http://test.invalid").empty());
  CHECK(sendStatus("https://user@test.invalid").empty());
  CHECK(sendStatus("https://test.invalid","token\r\nInjected: header").empty());
  CHECK(tls.ca.empty() && tls.request.empty());
  tls.handshake=false;
  CHECK(sendStatus().empty() && tls.request.empty() && tls.destroyed);
  tls={};
  tls.failWrite=true;
  CHECK(sendStatus().empty() && tls.destroyed);

  pumpomat::Network net;
  net.ready=net.manualAllowed=true;
  net.runLimit=100;
  for (auto invalid:{"/api/unknown","/api/water/10","/api/stopMore"}) {
    tls={};
    tls.fragment=1;
    tls.response=ok+"X-PumpoMat-Command: "+invalid+"\r\n\r\n";
    const auto path=sendStatus();
    CHECK(path==invalid && net.post(path.c_str())>=400);
    CHECK(net.pending==pumpomat::Command::None);
  }
}

void pumping() {
  using namespace sil;
  for (bool stopKey:{true,false}) {
    Runtime r;
    r.advance(4200000);
    CHECK(r.network().post("/api/water/10",true)==202);
    r.advance(50000);
    CHECK(r.output(Output::Pump));
    tls={};
    tls.response=ok+stop+"\r\n";
    tls.duringRead=[&] {
      if (stopKey) {
        linkState.set(false,true);
        r.pulse(Meter::Outlet,450);
        r.advance(10000);
        CHECK(r.network().delivered==1000);
        r.setInput(Input::RearmKey,false);
        r.advance(50000);
        linkState.set(true,true);
      } else {
        r.advance(5100000);
        tls.now+=5100000;
        CHECK(r.network().outletTrip);
      }
      CHECK(!r.output(Output::Pump));
    };
    CHECK(sendStatus().empty() && tls.destroyed);
  }
}

int main() {
  protocol();
  pumping();
}
