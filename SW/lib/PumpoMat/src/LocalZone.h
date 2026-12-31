#pragma once
#include <stdint.h>
namespace pumpomat {
namespace LocalZone {
// IDs are transient. Persist the name so a table upgrade cannot change the location.
unsigned find(const char* name);
const char* name(unsigned id);
int offset(unsigned id,int64_t utc,bool* daylight=nullptr);
bool covered(int64_t utc);
}
}
