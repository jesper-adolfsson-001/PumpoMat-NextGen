#pragma once
#include <atomic>
#include <esp_timer.h>
#include <esp_transport_ssl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace cloud {
// Only the response headers carry commands. Never allocate or wait for a body.
constexpr unsigned capacity=2048;
struct Buffer { char bytes[capacity+1]; };

inline bool printable(const char* text) {
  for (;*text;++text) if (*text<'!' || *text>'~') return false;
  return true;
}

// The IDF 4.4 HTTP header callback can expose a partial value at a read
// boundary. Parse only complete CRLF-delimited headers from the TLS stream.
inline const char* command(char* headers) {
  if (strncmp(headers,"HTTP/1.1 200 ",13) && strncmp(headers,"HTTP/1.0 200 ",13)) return nullptr;
  const char* result=nullptr;
  char* line=strstr(headers,"\r\n")+2;
  while (*line!='\r') {
    char* end=strstr(line,"\r\n");
    char* next=end+2;
    *end=0;
    char* value=strchr(line,':');
    if (!value || value==line) return nullptr;
    *value++=0;
    if (!printable(line)) return nullptr;
    for (char* p=line;*p;++p) if (*p>='A' && *p<='Z') *p+='a'-'A';
    if (!strcmp(line,"x-pumpomat-command")) {
      while (*value==' ' || *value=='\t') ++value;
      while (end>value && (end[-1]==' ' || end[-1]=='\t')) *--end=0;
      if (result || strncmp(value,"/api/",5) || !printable(value) || strlen(value)>63) return nullptr;
      result=value;
    }
    line=next;
  }
  return result;
}

// Only the web task publishes changes. Odd versions are online. At most
// two transitions per 20 ms loop cannot wrap 16 bits in a 5 s exchange.
class Link {
  std::atomic<uint16_t> state{0};
 public:
  uint16_t version() const { return state.load(); }
  operator bool() const { return version()&1; }
  void set(bool online,bool trackSessions) {
    if (!trackSessions) { state.store(online); return; }
    const auto prior=version();
    if (bool(prior&1)!=online) state.store(prior+1);
  }
};

// Same IDF TLS transport as the weather client. Each exchange owns its
// connection and trust anchor. Keep the 5 s budget across partial reads.
struct Stream {
  explicit Stream(const Link& source) : link(source), revision(source.version()) {}
  Stream(const Stream&)=delete;
  Stream& operator=(const Stream&)=delete;
  const Link& link;
  const uint16_t revision;
  const int64_t deadline=esp_timer_get_time()+5000000;
  esp_transport_handle_t tls=nullptr;
  ~Stream() {
    if (tls) {
      esp_transport_close(tls);
      esp_transport_destroy(tls);
    }
  }
  int remaining() const {
    const auto ms=(deadline-esp_timer_get_time())/1000;
    return ms>0 && (revision&1) && revision==link.version() ? int(ms) : 0;
  }
  bool connect(const char* host,int port,const char* ca) {
    tls=esp_transport_ssl_init();
    if (!tls) return false;
    esp_transport_ssl_set_cert_data(tls,ca,strlen(ca));
    const int timeout=remaining();
    return timeout && esp_transport_connect(tls,host,port,timeout)>=0;
  }
  bool write(const char* data,int size) {
    while (size) {
      const int timeout=remaining();
      if (!timeout) return false;
      const int n=esp_transport_write(tls,data,size,timeout);
      if (n<=0) return false;
      data+=n;
      size-=n;
    }
    return true;
  }
  int read(char* data,int size) {
    const int timeout=remaining();
    return timeout ? esp_transport_read(tls,data,size,timeout) : -1;
  }
};

inline const char* post(Stream& stream,Buffer& buffer,const char* url,const char* ca,
                 const char* token,const char* body) {
  if (strncmp(url,"https://",8) || !*ca || !*token || !printable(token) ||
      !printable(url) || strchr(url,'#')) return nullptr;
  const char* authority=url+8;
  const char* path=authority+strcspn(authority,"/?");
  const char* colon=authority+strcspn(authority,":/?");
  char host[254];
  const int length=int(colon-authority);
  if (!length || length>=int(sizeof(host))) return nullptr;
  for (int i=0;i<length;++i) {
    const char c=authority[i];
    if (!(c>='A' && c<='Z') && !(c>='a' && c<='z') && !(c>='0' && c<='9') &&
        c!='.' && c!='-') return nullptr;
    host[i]=c;
  }
  host[length]=0;
  int port=443;
  if (colon<path) {
    port=0;
    for (auto p=colon+1;p<path;++p) {
      if (*p<'0' || *p>'9') return nullptr;
      port=port*10+(*p-'0');
      if (port>65535) return nullptr;
    }
    if (!port) return nullptr;
  }

  auto buf=buffer.bytes;
  const int size=snprintf(buf,sizeof(buffer.bytes),
      "POST %s%s HTTP/1.1\r\nHost: %.*s\r\nContent-Type: application/json\r\n"
      "Authorization: Bearer %s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
      *path=='/' ? "" : "/",path,int(path-authority),authority,token,unsigned(strlen(body)));
  if (size<=0 || size>int(capacity) || !stream.connect(host,port,ca)) return nullptr;
  if (!stream.write(buf,size) || !stream.write(body,strlen(body))) return nullptr;
  unsigned used=0;
  while (used<capacity) {
    const int n=stream.read(buf+used,capacity-used);
    if (n<=0) return nullptr;
    for (unsigned stop=used+n;used<stop;) {
      const char c=buf[used++];
      if (!c || (c=='\n' && (used<2 || buf[used-2]!='\r')) ||
          (used>1 && buf[used-2]=='\r' && c!='\n')) return nullptr;
      if (used>=4 && !memcmp(buf+used-4,"\r\n\r\n",4)) {
        buf[used]=0;
        return stream.remaining() ? command(buf) : nullptr;
      }
    }
  }
  return nullptr;
}
}
