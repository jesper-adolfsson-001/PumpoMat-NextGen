#pragma once
#include "../simulation/hardware/VirtualWifi.h"
#include <QString>

// Desktop profile only. The controller and the surrounding routers have
// independent lifetimes, including when the controller is factory reset.
class WifiFiles final : public pumpomat::WifiStorage {
 public:
  explicit WifiFiles(const QString& root):directory(root) {}
  bool load(pumpomat::WifiConfig&) override;
  bool save(const pumpomat::WifiConfig&) override;
  bool loadRouters(std::vector<sil::VirtualRouter>& routers,bool& enabled);
  bool saveRouters(const std::vector<sil::VirtualRouter>& routers,bool enabled);
 private:
  QString directory;
};
