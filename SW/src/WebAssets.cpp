#include "WebAssets.h"
#include <stdio.h>
#include <string.h>
#ifdef PUMPOMAT_SIL
#include <QCryptographicHash>
#ifdef _WIN32
#include <windows.h>
#endif
#define WEB_DIR "web/"
#else
#include <mbedtls/sha256.h>
#include <unistd.h>
#define WEB_DIR "/stats/web/"
#endif

namespace webassets {
const Asset assets[count]={
  {"/app/","text/html; charset=utf-8"},
  {"/app/app.css","text/css; charset=utf-8"},
  {"/app/app.js","application/javascript; charset=utf-8"},
  {"/app/garden.svg","image/svg+xml"}
};

int route(const char* url) {
  for (unsigned i=0;i<count;i++) if (!strcmp(url,assets[i].url)) return int(i);
  return -1;
}

namespace {
constexpr const char* current=WEB_DIR "current.pmw";
constexpr const char* prior=WEB_DIR "prior.pmw";
constexpr const char* stage=WEB_DIR "stage.tmp";
constexpr unsigned header=8+4*count, trailer=32;

bool replace(const char* from,const char* to) {
#ifdef _WIN32
  return MoveFileExA(from,to,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
  return rename(from,to)==0;
#endif
}

struct File {
  FILE* f;
  File(const char* path,const char* mode):f(fopen(path,mode)) {}
  ~File() { if (f) fclose(f); }
  bool commit() {
    if (fflush(f)!=0) return false;
#ifndef PUMPOMAT_SIL
    if (fsync(fileno(f))!=0) return false;
#endif
    const bool ok=fclose(f)==0;
    f=nullptr;
    return ok;
  }
};

// Compare a completed file with both its own footer and the firmware pin.
// A self-consistent file without the pin can be retained, never served.
bool verify(const char* path,unsigned* lengths,const uint8_t* pin) {
  File file(path,"rb");
  FILE* f=file.f;
  uint8_t data[block];
  if (!f || fread(data,1,header,f)!=header || memcmp(data,"PMWEB\1\1\0",8)!=0) return false;
  unsigned bytes=header;
  for (unsigned i=0;i<count;i++) {
    const auto p=data+8+i*4;
    const uint32_t n=uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
    if (n<18 || n>maximum-trailer-bytes) return false;
    lengths[i]=n;
    bytes+=n;
  }
  if (fseek(f,0,SEEK_SET)) return false;
#ifdef PUMPOMAT_SIL
  QCryptographicHash hash(QCryptographicHash::Sha256);
#else
  struct Hash {
    mbedtls_sha256_context ctx;
    Hash() { mbedtls_sha256_init(&ctx); }
    ~Hash() { mbedtls_sha256_free(&ctx); }
  } hash;
  if (mbedtls_sha256_starts_ret(&hash.ctx,0)) return false;
#endif
  while (bytes) {
    const unsigned n=bytes>block ? block : bytes;
    if (fread(data,1,n,f)!=n) return false;
#ifdef PUMPOMAT_SIL
    hash.addData(QByteArrayView(reinterpret_cast<const char*>(data),n));
#else
    if (mbedtls_sha256_update_ret(&hash.ctx,data,n)) return false;
#endif
    bytes-=n;
  }
  if (fread(data,1,trailer,f)!=trailer || fgetc(f)!=EOF || ferror(f)) return false;
#ifdef PUMPOMAT_SIL
  const auto digest=hash.result();
  if (memcmp(data,digest.constData(),trailer)) return false;
#else
  uint8_t digest[trailer];
  if (mbedtls_sha256_finish_ret(&hash.ctx,digest) || memcmp(data,digest,trailer)) return false;
#endif
  return !pin || !memcmp(data,pin,trailer);
}
}

bool Store::select(const uint8_t pin[32]) {
  selected=nullptr;
  if (pin && verify(current,sizes,pin)) selected=current;
  else if (pin && verify(prior,sizes,pin)) selected=prior;
  return selected!=nullptr;
}

bool Store::intact(const uint8_t* pin) const {
  unsigned tmp[count];
  return selected && pin && verify(selected,tmp,pin);
}

bool Store::publish(const uint8_t* pin) {
  unsigned tmp[count];
  return selected && pin && verify(stage,tmp,pin) &&
         replace(stage,selected==current ? prior : current);
}

bool Store::fits(unsigned bytes,size_t freeBytes) {
  return bytes>header+trailer && bytes<=maximum &&
         freeBytes>=reserve+((bytes+4095u)&~4095u)+8192u;
}

bool Store::install(Reader& source,unsigned bytes,const uint8_t pin[32],size_t freeBytes) {
  if (!pin || !fits(bytes,freeBytes)) return false;
  if (select(pin)) return true;
  unsigned tmp[count];
  {
    File out(stage,"wb");
    if (!out.f) return false;
    uint8_t buf[block];
    while (bytes) {
      const unsigned n=bytes>block ? block : bytes;
      if (!source.receive(buf,n) || fwrite(buf,1,n,out.f)!=n) return false;
      bytes-=n;
    }
    if (!out.commit()) return false;
  }
  if (!verify(stage,tmp,pin)) return false;
  // Either rename can be interrupted. Boot also examines prior, never stage.
  if (verify(current,tmp,nullptr) && !replace(current,prior)) return false;
  return replace(stage,current) && select(pin);
}

bool Store::stream(unsigned index,Writer& target) const {
  unsigned remaining=size(index);
  if (!remaining) return false;
  unsigned offset=header;
  for (unsigned i=0;i<index;i++) offset+=sizes[i];
  File input(selected,"rb");
  if (!input.f || fseek(input.f,offset,SEEK_SET)) return false;
  uint8_t buf[block];
  while (remaining) {
    const unsigned n=remaining>block ? block : remaining;
    if (fread(buf,1,n,input.f)!=n || !target.send(buf,n)) return false;
    remaining-=n;
  }
  return true;
}
}
