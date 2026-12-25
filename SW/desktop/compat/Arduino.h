#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>

#define PROGMEM
using String = std::string;
class __FlashStringHelper;
inline double radians(double degrees) { return degrees * 0.017453292519943295; }
#ifdef _MSC_VER
#define __builtin_bswap16 _byteswap_ushort
#endif
