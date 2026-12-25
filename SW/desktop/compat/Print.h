#pragma once
#include "Arduino.h"

class Print {
 public:
  virtual size_t write(uint8_t byte) = 0;
  void print(const char* text) {
    while (*text) write(static_cast<uint8_t>(*text++));
  }
};
