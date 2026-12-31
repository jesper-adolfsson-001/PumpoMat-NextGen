#pragma once
#include <RainForecast.h>
#include <Et0.h>

struct WeatherRequest {
  uint64_t ticket;
  int64_t deadlineUs;
  int32_t latitude,longitude;
  pumpomat::Et0Window window;
};
struct WeatherReply {
  uint64_t ticket;
  int64_t received;
  pumpomat::RainForecast forecast;
  pumpomat::Et0Week et0;
  const char* error;
};

bool currentRequest(const WeatherRequest& request);
void fetchWeather(const WeatherRequest& request,WeatherReply& reply);
