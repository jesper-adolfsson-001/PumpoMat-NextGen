// Host check of the shared reader. The public key is a separate, trusted SEC1 point.
#include "OtaPackage.h"
#include <fstream>
#include <cstdio>
#include <cstdlib>
#include <cerrno>

struct File : ota::Reader {
  std::ifstream input;
  bool read(uint8_t* dst,size_t count) override {
    return bool(input.read(reinterpret_cast<char*>(dst),count));
  }
};

int main(int argc,char** argv) {
  if (argc!=4) {
    std::fprintf(stderr,"Usage: ota_verify PACKAGE PUBLIC_KEY.bin CONFIRMED_SEQUENCE\n");
    return 2;
  }
  char* end=nullptr;
  errno=0;
  const auto confirmed=std::strtoull(argv[3],&end,10);
  if (errno || end==argv[3] || *end || confirmed>UINT32_MAX) return 2;
  File keyFile,file;
  ota::PublicKey key{};
  keyFile.input.open(argv[2],std::ios::binary);
  if (!keyFile.read(key.point,sizeof(key.point)) || keyFile.input.peek()!=EOF) return 2;
  file.input.open(argv[1],std::ios::binary|std::ios::ate);
  const auto length=file.input.tellg();
  if (length<0) return 2;
  file.input.seekg(0);
  uint8_t header[ota::headerBytes];
  ota::Manifest manifest{};
  auto result=file.read(header,sizeof(header)) ?
    ota::inspect(header,sizeof(header),uint64_t(length),key,uint32_t(confirmed),manifest) : ota::Result::Read;
  if (result==ota::Result::Ok) {
    result=ota::verifyPayload(file,manifest);
    if (result==ota::Result::Ok && file.input.peek()!=EOF) result=ota::Result::Length;
  }
  if (result!=ota::Result::Ok) {
    const char* reasons[]={"ok","format","signature","compatibility","sequence","length","read","firmware","web","crypto"};
    std::fprintf(stderr,"Rejected: %s\n",reasons[unsigned(result)]);
    return 1;
  }
  std::printf("Verified %s sequence %u, firmware %u B, web %u B\n",manifest.version,
      manifest.sequence,manifest.firmwareBytes,manifest.webBytes);
}
