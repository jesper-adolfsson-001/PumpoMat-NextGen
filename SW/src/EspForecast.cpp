#include "EspForecast.h"
#include <ForecastJson.h>
#include <esp_http_client.h>
// Arduino's WiFiClientSecure shadows the IDF esp_crt_bundle.h with its
// own API. Link the IDF 4.4 callback backed by the SDK's embedded roots.
extern "C" esp_err_t esp_crt_bundle_attach(void* conf);
#include <esp_timer.h>
#include <stdio.h>
#include <time.h>
#include <memory>
#include <new>

namespace {
constexpr int limit=8192;
const char* readWeather(esp_http_client_handle_t client,const WeatherRequest& request,
                        char* body,int& used) {
  if (esp_http_client_open(client,0)!=ESP_OK) return "HTTPS failed";
  if (!currentRequest(request)) return "Timeout";
  const int length=esp_http_client_fetch_headers(client);
  if (length<0) return "Network error";
  const int status=esp_http_client_get_status_code(client);
  if (status==429) return "Rate limited";
  if (status!=200) return "HTTP error";
  if (length>limit) return "Too large";
  // Read through the final chunk. Reject truncated bodies even if the JSON
  // before the disconnect looked complete.
  for (;;) {
    if (!currentRequest(request)) return "Timeout";
    const int remaining=limit+1-used;
    int n=esp_http_client_read(client,body+used,remaining<512 ? remaining : 512);
    if (n<0) return "Network error";
    if (!n) break;
    used+=n;
    if (used>limit) return "Too large";
    if (length>0 && used==length) break;
  }
  return used && esp_http_client_is_complete_data_received(client) ? nullptr : "Incomplete";
}
}

void fetchWeather(const WeatherRequest& request,WeatherReply& reply) {
  reply.ticket=request.ticket;
  reply.received=0;
  reply.error="No memory";
  std::unique_ptr<char[]> body(new(std::nothrow) char[limit+1]);
  if (!body) return;
  char query[224];
  if (request.window.today) {
    if (!request.window.query(query,sizeof(query),request.latitude,request.longitude)) {
      reply.error="Bad request";
      return;
    }
  } else {
    const int size=
      snprintf(query,sizeof(query),
      "latitude=%.6f&longitude=%.6f&hourly=rain,showers,precipitation_probability"
      "&timeformat=unixtime&timezone=auto&precipitation_unit=mm&forecast_hours=%u",
      request.latitude/1e6,request.longitude/1e6,pumpomat::RainForecast::capacity);
    if (size<=0 || size>=int(sizeof(query))) { reply.error="Bad request"; return; }
  }
  esp_http_client_config_t cfg{};
  cfg.host="api.open-meteo.com";
  cfg.path="/v1/forecast";
  cfg.query=query;
  cfg.transport_type=HTTP_TRANSPORT_OVER_SSL;
  cfg.port=443;
  cfg.crt_bundle_attach=esp_crt_bundle_attach;
  cfg.disable_auto_redirect=true;
  cfg.timeout_ms=4000;
  cfg.user_agent="PumpoMat/1.0";
  const auto client=esp_http_client_init(&cfg);
  if (!client) return;
  int used=0;
  reply.error=readWeather(client,request,body.get(),used);
  esp_http_client_cleanup(client); // Release TLS buffers before allocating the JSON arena.
  if (reply.error) return;
  reply.received=time(nullptr);
  if (request.window.today) {
    if (!pumpomat::parseEt0(body.get(),used,request.window,reply.et0)) reply.error="Invalid data";
  } else if (!pumpomat::parseForecast(body.get(),used,reply.received,reply.forecast))
    reply.error="Invalid data";
}
