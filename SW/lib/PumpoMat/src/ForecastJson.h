#pragma once
#include "RainForecast.h"
#include <stddef.h>

namespace pumpomat {
// Parse on the adapter thread. Never publish a partly validated response.
bool parseForecast(const char* bytes,size_t length,int64_t received,RainForecast& result,bool zoneOnly=false);
}
