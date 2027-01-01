#include "OtaPackage.h"
#include "WebAssets.h"
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <mbedtls/ecdsa.h>
#include <mbedtls/sha256.h>
#endif

namespace ota {
namespace {
uint32_t word(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}

#ifdef _WIN32
struct Hash {
  BCRYPT_ALG_HANDLE provider=nullptr;
  BCRYPT_HASH_HANDLE state=nullptr;
  Hash() {
    if (BCryptOpenAlgorithmProvider(&provider,BCRYPT_SHA256_ALGORITHM,nullptr,0)>=0)
      BCryptCreateHash(provider,&state,nullptr,0,nullptr,0,0);
  }
  ~Hash() {
    if (state) BCryptDestroyHash(state);
    if (provider) BCryptCloseAlgorithmProvider(provider,0);
  }
  bool add(const uint8_t* data,size_t size) {
    return state && BCryptHashData(state,const_cast<PUCHAR>(data),ULONG(size),0)>=0;
  }
  bool finish(uint8_t* digest) { return state && BCryptFinishHash(state,digest,32,0)>=0; }
};

bool verifySignature(const PublicKey& key,uint8_t* digest,const uint8_t* sig) {
  BCRYPT_ALG_HANDLE provider=nullptr;
  if (BCryptOpenAlgorithmProvider(&provider,BCRYPT_ECDSA_P256_ALGORITHM,nullptr,0)<0) return false;
  struct { BCRYPT_ECCKEY_BLOB header; uint8_t xy[64]; } blob={{BCRYPT_ECDSA_PUBLIC_P256_MAGIC,32},{}};
  memcpy(blob.xy,key.point+1,64);
  BCRYPT_KEY_HANDLE handle=nullptr;
  const bool ok=BCryptImportKeyPair(provider,nullptr,BCRYPT_ECCPUBLIC_BLOB,&handle,
      reinterpret_cast<PUCHAR>(&blob),sizeof(blob),0)>=0 &&
      BCryptVerifySignature(handle,nullptr,digest,32,const_cast<PUCHAR>(sig),64,0)>=0;
  if (handle) BCryptDestroyKey(handle);
  BCryptCloseAlgorithmProvider(provider,0);
  return ok;
}
#else
struct Hash {
  mbedtls_sha256_context state;
  bool ready;
  Hash() {
    mbedtls_sha256_init(&state);
    ready=mbedtls_sha256_starts_ret(&state,0)==0;
  }
  ~Hash() { mbedtls_sha256_free(&state); }
  bool add(const uint8_t* data,size_t size) {
    return ready && mbedtls_sha256_update_ret(&state,data,size)==0;
  }
  bool finish(uint8_t* digest) { return ready && mbedtls_sha256_finish_ret(&state,digest)==0; }
};

bool verifySignature(const PublicKey& key,uint8_t* digest,const uint8_t* sig) {
  mbedtls_ecdsa_context ctx;
  mbedtls_ecdsa_init(&ctx);
  mbedtls_mpi r,s;
  mbedtls_mpi_init(&r);
  mbedtls_mpi_init(&s);
  const bool ok=!mbedtls_ecp_group_load(&ctx.grp,MBEDTLS_ECP_DP_SECP256R1) &&
    !mbedtls_ecp_point_read_binary(&ctx.grp,&ctx.Q,key.point,sizeof(key.point)) &&
    !mbedtls_ecp_check_pubkey(&ctx.grp,&ctx.Q) &&
    !mbedtls_mpi_read_binary(&r,sig,32) && !mbedtls_mpi_read_binary(&s,sig+32,32) &&
    !mbedtls_ecdsa_verify(&ctx.grp,digest,32,&ctx.Q,&r,&s);
  mbedtls_mpi_free(&r);
  mbedtls_mpi_free(&s);
  mbedtls_ecdsa_free(&ctx);
  return ok;
}
#endif

bool validVersion(const uint8_t* p) {
  if (!p[0] || p[19]) return false;
  for (unsigned i=0;i<20;++i) {
    const auto c=p[i];
    if (!c) {
      for (;i<20;++i) if (p[i]) return false;
      return true;
    }
    if (!(c>='0' && c<='9') && !(c>='a' && c<='z') && !(c>='A' && c<='Z') &&
        !(i && strchr("._+-",c))) return false;
  }
  return false;
}

bool fits(const Manifest& m) {
  return m.firmwareBytes>=288 && m.firmwareBytes<=slotBytes && m.firmwareBytes%16==0 &&
         m.identityOffset>=36 && m.identityOffset<=m.firmwareBytes-32-48 &&
         m.webBytes>=24+4*18+32 && m.webBytes<=webassets::maximum;
}

Result payload(Reader& source,const Manifest& m,bool web) {
  const auto size=web ? m.webBytes : m.firmwareBytes;
  const auto error=web ? Result::Web : Result::Firmware;
  Hash content,whole;
  uint8_t buf[512],identity[48],digest[32];
  for (uint32_t pos=0;pos<size-32;) {
    const uint32_t remaining=size-32-pos;
    const uint32_t count=remaining<sizeof(buf) ? remaining : sizeof(buf);
    if (!source.read(buf,count)) return Result::Read;
    if (!pos && web) {
      if (memcmp(buf,"PMWEB\1\1\0",8)) return error;
      uint64_t expected=24+32;
      for (unsigned i=0;i<webassets::count;++i) {
        const auto bytes=word(buf+8+4*i);
        if (bytes<18) return error;
        expected+=bytes;
      }
      if (expected!=size) return error;
    }
    if (!web) {
      if (!pos && (buf[0]!=0xe9 || buf[12] || buf[13] || buf[23]!=1 || word(buf+32)!=0xabcd5432))
        return error;
      const auto start=m.identityOffset;
      if (pos<start+48 && pos+count>start) {
        const auto left=pos>start ? pos : start;
        const auto right=pos+count<start+48 ? pos+count : start+48;
        memcpy(identity+(left-start),buf+(left-pos),right-left);
      }
    }
    if (!content.add(buf,count) || !whole.add(buf,count)) return Result::Crypto;
    pos+=count;
  }
  if (!web && (memcmp(identity,"PMBUILD1",8) || word(identity+8)!=0x16010101 ||
               word(identity+12)!=m.webBytes || memcmp(identity+16,m.webPin,32))) return error;
  if (!source.read(buf,32)) return Result::Read;
  if (!content.finish(digest) || !whole.add(buf,32)) return Result::Crypto;
  if (memcmp(buf,digest,32) || (web && memcmp(buf,m.webPin,32))) return error;
  if (!whole.finish(digest)) return Result::Crypto;
  return memcmp(digest,web ? m.webHash : m.firmwareHash,32) ? error : Result::Ok;
}
}

Result inspect(const uint8_t* h,size_t size,uint64_t packageBytes,const PublicKey& key,
               uint32_t confirmed,Manifest& out) {
  if (!h || size!=headerBytes || memcmp(h,"PMOTA\1\0\0",8)) return Result::Format;
  Hash hash;
  uint8_t digest[32];
  if (!hash.add(h,manifestBytes) || !hash.finish(digest)) return Result::Crypto;
  if (key.point[0]!=4 || !verifySignature(key,digest,h+manifestBytes)) return Result::Signature;
  if (word(h+8)!=1 || word(h+12)!=1 || word(h+16)!=1 || word(h+20)!=1 || word(h+24)!=22)
    return Result::Compatibility;
  if (!validVersion(h+44)) return Result::Format;
  Manifest m{};
  m.sequence=word(h+28);
  m.firmwareBytes=word(h+32);
  m.webBytes=word(h+36);
  m.identityOffset=word(h+40);
  if (m.sequence<=confirmed) return Result::Sequence;
  if (!fits(m) || uint64_t(headerBytes)+m.firmwareBytes+m.webBytes!=packageBytes) return Result::Length;
  memcpy(m.version,h+44,20);
  memcpy(m.firmwareHash,h+64,32);
  memcpy(m.webHash,h+96,32);
  memcpy(m.webPin,h+128,32);
  out=m;
  return Result::Ok;
}

Result verifyPayload(Reader& source,const Manifest& m) {
  if (!fits(m)) return Result::Length;
  const auto result=payload(source,m,false);
  return result==Result::Ok ? payload(source,m,true) : result;
}
}
