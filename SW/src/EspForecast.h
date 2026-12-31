#pragma once
#include <RainForecast.h>

struct WeatherRequest {
  uint64_t ticket;
  int64_t deadlineUs;
  int32_t latitude,longitude;
  bool zoneOnly;
};
struct WeatherReply {
  uint64_t ticket;
  int64_t received;
  pumpomat::RainForecast forecast;
  const char* error;
};

bool currentRequest(const WeatherRequest& request);
void fetchWeather(const WeatherRequest& request,WeatherReply& reply);
