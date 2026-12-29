#pragma once
#include <stdint.h>

namespace pumpomat {
// Whole days since 1970-01-01. Callers choose UTC or local time before
// converting to days. Months are one-based and first is an epoch day.
constexpr bool leapYear(unsigned year) {
  return year%4==0 && (year%100!=0 || year%400==0);
}

struct CalendarYear {
  unsigned year=1970;
  uint32_t first=0,length=0;
  explicit CalendarYear(uint32_t day) {
    for (;;) {
      length=365u+leapYear(year);
      if (day-first<length) break;
      first+=length;
      ++year;
    }
  }
};
struct CalendarMonth {
  unsigned year,month=1;
  uint32_t first,length;
  unsigned days() const {
    static const uint8_t sizes[]={31,28,31,30,31,30,31,31,30,31,30,31};
    return sizes[month-1]+(month==2 && leapYear(year));
  }
  explicit CalendarMonth(uint32_t day) {
    const CalendarYear y(day);
    year=y.year;
    first=y.first;
    while (day>=first+days()) { first+=days(); ++month; }
    length=days();
  }
  void back(unsigned n) {
    while (n--) {
      if (--month==0) { month=12; --year; }
      length=days();
      first-=length;
    }
  }
};
}
