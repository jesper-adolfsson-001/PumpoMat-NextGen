#pragma once
#include <stdint.h>

namespace pumpomat {
struct WifiCredentials {
  char ssid[33]={};
  char password[64]={}; // Empty for open networks, otherwise 8..63 bytes.
  bool valid() const;
};

struct WifiConfig {
  bool enabled=true;
  WifiCredentials network; // Empty SSID means unconfigured.
};

struct WifiStorage {
  // Missing record returns true with defaults. Failed writes leave the old record intact.
  virtual bool load(WifiConfig& config)=0;
  virtual bool save(const WifiConfig& config)=0;
  virtual ~WifiStorage()=default;
};

enum class WifiLink { Joining, WaitingForIp, Online, Missing, Rejected, DhcpFailed, Lost };

struct WifiDriver {
  // Nonblocking. Own the temporary AP password locally and clean up on failure.
  virtual bool openSetup()=0;
  virtual void closeSetup()=0;
  // Copy credentials before returning. Never persist trials or auto-reconnect.
  // Leave the AP alone. stopJoin also disconnects and invalidates stale events.
  virtual void join(const WifiCredentials& network)=0;
  virtual void stopJoin()=0;
  virtual WifiLink link() const=0; // Online only after receiving an address.
  virtual ~WifiDriver()=default;
};

enum class WifiState { Off, Unconfigured, Joining, Online, Retry, Setup, Testing, StorageFault };
enum class WifiError { None, Storage, AccessPoint, Invalid, Missing, Rejected, Dhcp, Timeout, Lost };

// Single owner on the network worker. Never publish this object to HTTP clients.
class WifiManager {
 public:
  static constexpr uint32_t joinMs=30000;
  WifiManager(WifiDriver& radio,WifiStorage& storage):radio(radio),storage(storage) {}
  void boot(uint32_t now);
  void tick(uint32_t now);
  bool startSetup(uint32_t now);
  bool submit(const WifiCredentials& network,uint32_t now);
  void cancel(uint32_t now);
  bool reconnect(uint32_t now);
  bool setEnabled(bool enabled,uint32_t now);
  bool forget(uint32_t now);
  bool factoryReset(uint32_t now);

  bool configured() const { return saved.network.ssid[0]!=0; }
  WifiState state() const { return phase; }
  WifiError error() const { return failure; }
  uint32_t setupRemaining(uint32_t now) const;

 private:
  WifiDriver& radio;
  WifiStorage& storage;
  WifiConfig saved;
  WifiCredentials trial;
  WifiState phase=WifiState::Off;
  WifiError failure=WifiError::None;
  uint32_t setupAt=0,started=0,retryDelay=0;
  bool inSetup() const { return phase==WifiState::Setup || phase==WifiState::Testing; }
  void stop();
  void resume(uint32_t now);
  bool replace(const WifiConfig& config,uint32_t now);
  void failed(WifiError reason,uint32_t now);
};
}
