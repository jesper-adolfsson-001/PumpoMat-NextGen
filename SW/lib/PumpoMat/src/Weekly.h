#pragma once
#include "Hal.h"

namespace pumpomat {
struct Schedule {
  Occurrence last;
  unsigned today=0;
  int minute=-1;
  bool dirty=false;
  static unsigned weekday(unsigned day) { return (day+3)%7; } // Monday first
  static const char* name(unsigned day);
  static unsigned discount(const Weekly&,unsigned dose,uint64_t creditUl);
  bool due(const Weekly&) const;
  unsigned next(const Weekly&) const;
  void describe(char* line,unsigned size,bool upcoming,const MeterSettings&,uint64_t creditUl) const;
};
}
