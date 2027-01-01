#pragma once
#include "OtaManifest.h"
#include <stddef.h>

namespace ota {
constexpr size_t manifestBytes=160, signatureBytes=64, headerBytes=manifestBytes+signatureBytes;
constexpr uint32_t slotBytes=0x1a0000;
struct PublicKey { uint8_t point[65]; }; // Uncompressed SEC1 P-256, supplied out of band.
enum class Result { Ok, Format, Signature, Compatibility, Sequence, Length, Read, Firmware, Web, Crypto };

// The caller supplies the trusted key and last confirmed sequence. Only Ok publishes a manifest.
Result inspect(const uint8_t* header,size_t size,uint64_t packageBytes,const PublicKey& trusted,
               uint32_t confirmed,Manifest& out);
struct Reader {
  virtual bool read(uint8_t* dst,size_t count)=0; // Exact reads after the header.
};
// Verify the two payloads against a previously authenticated manifest. No writes or activation.
Result verifyPayload(Reader& source,const Manifest& manifest);
}
