#include "WifiManager.h"
#include <string.h>

namespace pumpomat {
namespace {
constexpr uint32_t setupMs=600000;
}

bool WifiCredentials::valid() const {
  return ssid[0] && memchr(ssid,0,sizeof(ssid)) &&
         memchr(password,0,sizeof(password)) && (!password[0] || strlen(password)>=8);
}

uint32_t WifiManager::setupRemaining(uint32_t now) const {
  const uint32_t elapsed=now-setupAt;
  return inSetup() && elapsed<setupMs ? setupMs-elapsed : 0;
}

void WifiManager::stop() {
  radio.stopJoin();
  if (inSetup()) radio.closeSetup();
  trial=WifiCredentials{};
  phase=WifiState::Off;
  failure=WifiError::None;
  retryDelay=0;
}

void WifiManager::boot(uint32_t now) {
  stop();
  saved=WifiConfig{};
  if (!storage.load(saved) || ((saved.network.ssid[0] || saved.network.password[0]) &&
                               !saved.network.valid())) {
    saved=WifiConfig{};
    phase=WifiState::StorageFault;
    failure=WifiError::Storage;
    return;
  }
  resume(now);
}

void WifiManager::resume(uint32_t now) {
  if (!saved.enabled) phase=WifiState::Off;
  else if (!saved.network.ssid[0]) phase=WifiState::Unconfigured;
  else {
    started=now;
    phase=WifiState::Joining;
    radio.join(saved.network);
  }
}

bool WifiManager::startSetup(uint32_t now) {
  if (inSetup() || phase==WifiState::Off || phase==WifiState::StorageFault) return false;
  stop();
  if (!radio.openSetup()) {
    failure=WifiError::AccessPoint;
    resume(now);
    return false;
  }
  setupAt=now;
  phase=WifiState::Setup;
  return true;
}

bool WifiManager::submit(const WifiCredentials& network,uint32_t now) {
  if (phase!=WifiState::Setup) return false;
  if (!setupRemaining(now)) {
    cancel(now);
    return false;
  }
  if (!network.valid()) {
    failure=WifiError::Invalid;
    return false;
  }
  trial=network;
  started=now;
  failure=WifiError::None;
  phase=WifiState::Testing;
  radio.join(trial);
  return true;
}

void WifiManager::cancel(uint32_t now) {
  if (!inSetup()) return;
  stop();
  resume(now);
}

bool WifiManager::reconnect(uint32_t now) {
  if (inSetup() || !saved.enabled || !saved.network.ssid[0]) return false;
  stop();
  resume(now);
  return true;
}

bool WifiManager::replace(const WifiConfig& config,uint32_t now) {
  if (!storage.save(config)) {
    failure=WifiError::Storage;
    return false;
  }
  saved=config;
  stop();
  resume(now);
  return true;
}

bool WifiManager::setEnabled(bool enabled,uint32_t now) {
  if (phase==WifiState::StorageFault) return false;
  if (enabled==saved.enabled) return true;
  WifiConfig next=saved;
  next.enabled=enabled;
  return replace(next,now);
}

bool WifiManager::forget(uint32_t now) {
  if (phase==WifiState::StorageFault) return false;
  WifiConfig next;
  next.enabled=saved.enabled;
  return replace(next,now);
}

bool WifiManager::factoryReset(uint32_t now) {
  return replace(WifiConfig{},now);
}

void WifiManager::failed(WifiError reason,uint32_t now) {
  radio.stopJoin();
  failure=reason;
  if (inSetup()) {
    trial=WifiCredentials{};
    phase=WifiState::Setup;
    return;
  }
  phase=WifiState::Retry;
  started=now;
  retryDelay=retryDelay ? retryDelay*2 : 1000;
  if (retryDelay>60000) retryDelay=60000;
}

void WifiManager::tick(uint32_t now) {
  // Expiry takes priority even if a trial obtains an address on the same tick.
  if (inSetup() && !setupRemaining(now)) {
    cancel(now);
    return;
  }
  if (phase==WifiState::Retry) {
    if (now-started>=retryDelay) resume(now);
    return;
  }
  if (phase!=WifiState::Joining && phase!=WifiState::Testing && phase!=WifiState::Online) return;
  const auto link=radio.link();
  if (phase==WifiState::Online) {
    if (link!=WifiLink::Online) failed(WifiError::Lost,now);
    return;
  }
  switch (link) {
    case WifiLink::Missing: return failed(WifiError::Missing,now);
    case WifiLink::Rejected: return failed(WifiError::Rejected,now);
    case WifiLink::DhcpFailed: return failed(WifiError::Dhcp,now);
    case WifiLink::Lost: return failed(WifiError::Lost,now);
    case WifiLink::Joining:
    case WifiLink::WaitingForIp:
      if (now-started>=joinMs)
        failed(link==WifiLink::WaitingForIp ? WifiError::Dhcp : WifiError::Timeout,now);
      return;
    case WifiLink::Online:
      if (phase==WifiState::Testing) {
        WifiConfig next;
        next.network=trial;
        if (!storage.save(next)) return failed(WifiError::Storage,now);
        saved=next;
        trial=WifiCredentials{};
        radio.closeSetup();
      }
      phase=WifiState::Online;
      retryDelay=0;
      failure=WifiError::None;
      return;
  }
}
}
