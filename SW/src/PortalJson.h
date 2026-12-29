#pragma once
#include <ArduinoJson.h>
#include <WifiManager.h>
#include <string.h>

namespace portal {
constexpr unsigned maxNetworks=16;

// ArduinoJson also accepts bare keys, single quotes and trailing data.
// The setup page sends exactly two quoted fields in a single flat object.
inline bool credentialShape(const char* p,const char* end) {
  bool high=false;
  // Each quote stands for one string. The final zero checks end of input.
  constexpr char shape[]={'{','"',':','"',',','"',':','"','}',0};
  for (char token : shape) {
    while (p<end && (*p==' ' || *p=='\t' || *p=='\r' || *p=='\n')) ++p;
    if (!token) return p==end;
    if (p==end || *p++!=token) return false;
    if (token!='"') continue;
    while (p<end && *p!='"') {
      if (static_cast<unsigned char>(*p)<32) return false;
      if (*p++!='\\') {
        if (high) return false;
        continue;
      }
      if (p==end) return false;
      if (*p++!='u') {
        if (high) return false;
        continue;
      }
      if (end-p<4 || !memcmp(p,"0000",4)) return false;
      // Reject unpaired UTF-16 surrogates before decoding.
      const bool surrogate=(p[0]=='d' || p[0]=='D') && p[1]>='8';
      const bool low=surrogate && (p[1]>='c' || (p[1]>='C' && p[1]<='F'));
      if (high!=low) return false;
      high=surrogate && !low;
      p+=4;
    }
    if (high || p==end) return false;
    ++p;
  }
  return false;
}

inline bool credentials(const char* bytes,size_t size,pumpomat::WifiCredentials& network) {
  if (!bytes || size>768 || !credentialShape(bytes,bytes+size)) return false;
  StaticJsonDocument<JSON_OBJECT_SIZE(2)+128> doc;
  if (deserializeJson(doc,bytes,size,DeserializationOption::NestingLimit(1))) return false;
  const char* ssid=doc["ssid"];
  const char* password=doc["password"];
  if (!ssid || !password || strlen(ssid)>=sizeof(network.ssid) ||
      strlen(password)>=sizeof(network.password)) return false;
  pumpomat::WifiCredentials candidate;
  strcpy(candidate.ssid,ssid);
  strcpy(candidate.password,password);
  if (!candidate.valid()) return false;
  network=candidate;
  return true;
}

// One object at a time, even for a full scan. ArduinoJson escapes common
// controls. Encode the remaining C0 bytes in SSIDs as JSON Unicode escapes.
struct Response {
  char bytes[336];
  unsigned used=0;
  size_t write(uint8_t c) {
    if (used+(c<32 ? 6 : 1)>=sizeof(bytes)) { used=sizeof(bytes); return 0; }
    if (c<32) {
      memcpy(bytes+used,"\\u00",4);
      used+=4;
      bytes[used++]='0'+(c>>4);
      bytes[used++]="0123456789abcdef"[c&15];
    } else bytes[used++]=char(c);
    return 1;
  }
  size_t write(const uint8_t* p,size_t n) {
    for (size_t i=0;i<n;++i) if (!write(p[i])) return i;
    return n;
  }
  bool encode(const JsonDocument& doc) {
    used=0;
    serializeJson(doc,*this);
    if (doc.overflowed() || used>=sizeof(bytes)) return false;
    bytes[used]=0;
    return true;
  }
  bool status(const char* state,const char* error,const char* ssid,unsigned seconds,const char* ip) {
    StaticJsonDocument<JSON_OBJECT_SIZE(6)> doc;
    doc["state"]=state;
    doc["error"]=error;
    doc["ssid"]=ssid;
    doc["seconds"]=seconds;
    doc["simulated"]=false;
    if (ip) doc["address"]=ip;
    return encode(doc);
  }
};

template<class Record,class Output>
bool scan(const Record* records,unsigned count,int open,Output& out) {
  if (count>maxNetworks || !out.concat("[")) return false;
  bool first=true;
  Response item;
  for (unsigned i=0;i<count;++i) {
    const auto& ap=records[i];
    const char* ssid=reinterpret_cast<const char*>(ap.ssid);
    if (!*ssid) continue;
    bool duplicate=false;
    for (unsigned j=0;j<i;++j)
      if (records[j].authmode==ap.authmode && !strcmp(reinterpret_cast<const char*>(records[j].ssid),ssid))
        duplicate=true;
    if (duplicate) continue;
    StaticJsonDocument<JSON_OBJECT_SIZE(3)> doc;
    doc["ssid"]=ssid;
    doc["signal"]=int(ap.rssi);
    doc["locked"]=ap.authmode!=open;
    if (!item.encode(doc) || (!first && !out.concat(",")) || !out.concat(item.bytes)) return false;
    first=false;
  }
  return out.concat("]");
}
}
