#pragma once
#include <stdint.h>
#include <stddef.h>

namespace webassets {
constexpr unsigned count=4, block=512, maximum=96*1024, reserve=128*1024;
struct Asset {
  const char* url;
  const char* type;
};
extern const Asset assets[count];
constexpr const char* encoding="gzip";
constexpr const char* cache="no-store";
int route(const char* url);

struct Reader {
  virtual bool receive(uint8_t* data,unsigned length)=0;
};
struct Writer {
  virtual bool send(const uint8_t* data,unsigned length)=0;
};

class Store {
 public:
  // Only used at startup, before the controller and HTTP loops run.
  bool select(const uint8_t pin[32]);
  bool intact(const uint8_t* pin) const;
  bool publish(const uint8_t* pin);
  static bool fits(unsigned bytes,size_t freeBytes);
  bool install(Reader& source,unsigned bytes,const uint8_t pin[32],size_t freeBytes);
  unsigned size(unsigned index) const { return selected && index<count ? sizes[index] : 0; }
  bool stream(unsigned index,Writer& target) const;
 private:
  const char* selected=nullptr;
  unsigned sizes[count]={};
};
}
