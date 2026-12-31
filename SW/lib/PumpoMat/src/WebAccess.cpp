#include "WebAccess.h"
#include <stdio.h>

namespace pumpomat {
WebView WebAccess::view(uint64_t now,const char* address) const {
  WebView v;
  v.ready=loaded;
  v.enabled=enabled();
  v.locked=config.locked;
  v.failed=failed;
  strcpy(v.password,config.password);
  for (auto& s:sessions) if (now<s.expires) ++v.clients;
  if (now<until && address[0]) {
    v.seconds=unsigned((until-now+999)/1000);
    snprintf(v.url,sizeof(v.url),"http://%s/app/#pair=%s",address,ticket);
  }
  return v;
}
}
