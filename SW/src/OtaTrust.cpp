#include "OtaPackage.h"

// Keep the provisioned path in the link and size checks even in USB-only builds.
namespace espota {
namespace {
#if !defined(PM_NETWORK_CHECK) && __has_include("OtaOwner.h")
#include "OtaOwner.h"
#else
const ota::PublicKey ownerKey{};
const uint8_t bootDigest[32]={};
#endif
}
const ota::PublicKey& trustedKey() { return ownerKey; }
const uint8_t* trustedBoot() { return bootDigest; }
}
