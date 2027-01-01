#pragma once
#include <WebServer.h>
#include <WebAccess.h>
#include <PumpoMat.h>
#include "WebAssets.h"

namespace espota {
class Server : public WebServer {
 public:
  Server(): WebServer(80) {}
  bool listening() { return bool(_server); }
  void rawTimeout() { _currentClient.Stream::setTimeout(60); }
};
void startup();
bool trial();
void prepare(webassets::Store& store,const uint8_t* pin);
void serverReady(bool ready);
bool confirm(bool network,bool settings,bool outputs);
void controller(pumpomat::Application&);
void attach(Server&);
bool available();
bool maintenance();
void handle(Server&,const String& token);
void tick(bool online,pumpomat::WebAccess&);
}
