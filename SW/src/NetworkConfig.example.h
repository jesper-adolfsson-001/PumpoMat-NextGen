#pragma once
// Copy to NetworkConfig.h (ignored by Git). Use only on a trusted local network.
// Set router credentials on the TFT under Setup > Wi-Fi.
#define PM_DEVICE_KEY ""
#define PM_NTP "pool.ntp.org"
// Leave empty until you have a service. PEM must contain its trusted CA.
#define PM_CLOUD_URL ""
#define PM_CLOUD_TOKEN ""
#define PM_CLOUD_CA ""
