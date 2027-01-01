#pragma once
#include <stdint.h>

namespace ota {
struct Manifest {
  uint32_t sequence,firmwareBytes,webBytes,identityOffset;
  char version[20];
  uint8_t firmwareHash[32],webHash[32],webPin[32];
};
}
