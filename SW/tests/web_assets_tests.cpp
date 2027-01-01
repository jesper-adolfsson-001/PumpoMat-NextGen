#include "WebAssets.h"
#include "WebPin.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(test) do { if (!(test)) { \
  std::fprintf(stderr,"Web asset check failed at %d: %s\n",__LINE__,#test); std::exit(1); \
} } while(false)

namespace {
using namespace webassets;
QByteArray readFile(const QString& path) {
  QFile f(path);
  CHECK(f.open(QIODevice::ReadOnly));
  return f.readAll();
}
void put(const QString& path,const QByteArray& data) {
  QFile f(path);
  CHECK(f.open(QIODevice::WriteOnly) && f.write(data)==data.size());
}

struct Input final : Reader {
  QByteArray bytes;
  unsigned offset=0;
  explicit Input(const QByteArray& b):bytes(b) {}
  bool receive(uint8_t* data,unsigned n) override {
    CHECK(n<=block);
    if (offset+n>bytes.size()) return false;
    memcpy(data,bytes.constData()+offset,n);
    offset+=n;
    return true;
  }
};

struct Output final : Writer {
  QByteArray bytes;
  bool connected=true;
  bool send(const uint8_t* data,unsigned n) override {
    CHECK(n<=block);
    if (!connected) return false;
    bytes.append(reinterpret_cast<const char*>(data),n);
    return true;
  }
};
QByteArray withDigest(QByteArray bytes) {
  bytes.chop(32);
  return bytes+QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
}
const uint8_t* pin(const QByteArray& bundle) {
  return reinterpret_cast<const uint8_t*>(bundle.constData()+bundle.size()-32);
}
}

int main(int argc,char** argv) {
  CHECK(argc==2);
  auto original=readFile(QString::fromLocal8Bit(argv[1]));
  CHECK(original.size()==webBytesOnDisk && !memcmp(pin(original),webPin,32));
  QTemporaryDir dir;
  const auto previous=QDir::currentPath();
  CHECK(dir.isValid() && QDir::setCurrent(dir.path()) && QDir().mkdir("web"));
  const auto history=QByteArray("retained\0statistics",19);
  put("pm3-week-0.bin",history);
  put("pm2-week-12.bin",history);
  const char* live="web/current.pmw";
  const char* old="web/prior.pmw";
  Store store;
  CHECK(!store.select(webPin) && !store.size(0));
  // Simulate the Web 10.3 data volume after budgeting one block per
  // retained week, one replacement and two maximum-size web bundles.
  constexpr unsigned free=640*1024-55*4096-2*maximum;
  const unsigned required=reserve+((webBytesOnDisk+4095u)&~4095u)+8192u;
  CHECK(required<=free);
  Input init(original);
  CHECK(!store.install(init,webBytesOnDisk,webPin,required-1));
  CHECK(init.offset==0 && !QFile::exists(live));
  CHECK(store.install(init,webBytesOnDisk,webPin,required));
  CHECK(init.offset==webBytesOnDisk && store.select(webPin));
  Input repeat(original);
  CHECK(store.install(repeat,webBytesOnDisk,webPin,free) && repeat.offset==0);
  CHECK(!strcmp(encoding,"gzip") && !strcmp(cache,"no-store"));
  const char* paths[]={"/app/","/app/app.css","/app/app.js","/app/garden.svg"};
  const char* types[]={"text/html","text/css","application/javascript","image/svg+xml"};
  unsigned offset=24;
  for (unsigned i=0;i<count;i++) {
    CHECK(route(paths[i])==int(i) && !strncmp(assets[i].type,types[i],strlen(types[i])));
    Output output;
    const unsigned length=qFromLittleEndian<quint32>(original.constData()+8+i*4);
    CHECK(store.size(i)==length && store.stream(i,output));
    CHECK(output.bytes==original.mid(offset,length));
    offset+=length;
  }
  CHECK(offset+32==webBytesOnDisk);
  CHECK(route("/app/../pm3-week-0.bin")==-1 && route("/app/index.html")==-1);
  Output drop;
  drop.connected=false;
  CHECK(!store.stream(2,drop) && !store.stream(count,drop));

  // Change the gzip timestamp in the first file, producing a distinct release.
  auto next=original;
  next[28]=1;
  next=withDigest(next);
  CHECK(!store.select(pin(next)));
  for (int cutoff:{0,512,2048,int(webBytesOnDisk)-1}) {
    Input interrupted(next.left(cutoff));
    CHECK(!store.install(interrupted,webBytesOnDisk,pin(next),free));
    Store boot;
    CHECK(!boot.select(pin(next)) && boot.select(webPin) && readFile(live)==original);
  }
  for (int pos:{0,5,6,8,400,int(webBytesOnDisk)-1}) {
    auto bad=next;
    bad[pos]=char(bad.at(pos)^0xff);
    Input corrupt(bad);
    CHECK(!store.install(corrupt,webBytesOnDisk,pin(next),free));
    CHECK(readFile(live)==original && store.select(webPin));
  }
  // Even internally consistent manifests must match the ABI and firmware digest.
  auto wrong=next;
  wrong[6]=2;
  wrong=withDigest(wrong);
  Input incompatible(wrong);
  CHECK(!store.install(incompatible,webBytesOnDisk,pin(wrong),free));
  auto invalid=next;
  memset(invalid.data()+8,0xff,4);
  invalid=withDigest(invalid);
  Input oversized(invalid);
  CHECK(!store.install(oversized,webBytesOnDisk,pin(invalid),free));
  Input mismatch(original);
  CHECK(!store.install(mismatch,webBytesOnDisk,pin(next),free));

  // Power loss between the two renames leaves a bootable previous release.
  put("web/stage.tmp",next);
  CHECK(QFile::rename(live,old));
  CHECK(!store.select(pin(next)) && store.select(webPin));
  Input resume(next);
  CHECK(store.install(resume,webBytesOnDisk,pin(next),free));
  CHECK(store.select(pin(next)) && store.select(webPin));
  CHECK(readFile(live)==next && readFile(old)==original);
  put(live,next.left(80));
  CHECK(!store.select(pin(next)) && store.size(1)==0 && store.select(webPin));
  Input recover(next);
  CHECK(store.install(recover,webBytesOnDisk,pin(next),free));
  CHECK(readFile(old)==original && store.select(webPin));
  // Rotate over an existing prior file.
  auto third=next;
  third[28]=2;
  third=withDigest(third);
  Input update(third);
  CHECK(store.install(update,webBytesOnDisk,pin(third),free));
  CHECK(store.select(pin(next)) && !store.select(webPin) && store.select(pin(third)));
  put("web/stage.tmp",original.left(80));
  CHECK(!store.publish(webPin) && store.intact(pin(third)));
  put("web/stage.tmp",original);
  CHECK(store.publish(webPin) && store.intact(pin(third)) && readFile(old)==original);
  CHECK(store.select(webPin));
  put("web/stage.tmp",next);
  CHECK(store.publish(pin(next)) && store.intact(webPin) && readFile(live)==next);
  CHECK(readFile("pm3-week-0.bin")==history && readFile("pm2-week-12.bin")==history);
  CHECK(QDir::setCurrent(previous));
}
