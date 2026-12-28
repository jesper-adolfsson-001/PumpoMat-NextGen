#pragma once
#include "WifiPortal.h"
#include "WifiFiles.h"
#include "WifiUi.h"
#include <QElapsedTimer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QLineEdit;
class QLabel;
class QPushButton;
class QTableWidget;

class WifiPanel final : public QWidget {
 public:
  explicit WifiPanel(const QString& settingsDir={});
  void updateRadio(quint64 boot,bool available);
  void syncDisplay(pumpomat::WifiUi&,bool internet,bool synced);
  bool online() const;
  static QImage phoneCode(const QUrl& address);
 private:
  WifiFiles files;
  bool persistent,routerFault=false;
  sil::VirtualWifi radio;
  bool storeRouters(const std::vector<sil::VirtualRouter>& next,bool on);
  void recoverStorage();
  WifiPortal portal{radio},mobile{radio};
  PhoneNetwork tftAdapter;
  QUrl phoneUrl;
  bool tftEnabled() const { return !tftAdapter.address.isNull(); }
  void disablePhone();
  void openPhoneLink(uint32_t t);
  QElapsedTimer clock;
  quint64 generation=0;
  bool powered=true;
  unsigned session=0;
  QString apName,apPassword;
  QCheckBox* enabled;
  QTableWidget* routers;
  QComboBox* scan;
  QLineEdit* password;
  QLabel *status,*help;
  QPushButton* recover;
  QPushButton *phone,*openPortal,*join,*cancel,*retry,*forget;
  void phoneSetup();
  void edit(int index);
  void refresh(int row);
  void render();
  uint32_t now() const { return uint32_t(clock.elapsed()); }
};
