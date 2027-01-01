#include "WifiPanel.h"
#include "qr/qrcodegen.h"
#include <QCheckBox>
#include "Dropdown.h"
#include <QDialog>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

QImage WifiPanel::phoneCode(const QUrl& address) {
  uint8_t scratch[qrcodegen_BUFFER_LEN_FOR_VERSION(6)],code[sizeof(scratch)];
  if (address.isEmpty() || !qrcodegen_encodeText(address.toEncoded().constData(),scratch,code,
      qrcodegen_Ecc_MEDIUM,1,6,qrcodegen_Mask_AUTO,true)) return {};
  const int n=qrcodegen_getSize(code);
  constexpr int scale=6;
  const int size=(n+8)*scale;
  QImage image(size,size,QImage::Format_RGB32);
  image.fill(Qt::white);
  QPainter p(&image);
  for (int y=0;y<n;++y)
    for (int x=0;x<n;++x)
      if (qrcodegen_getModule(code,x,y)) p.fillRect((x+4)*scale,(y+4)*scale,scale,scale,Qt::black);
  return image;
}

void WifiPanel::disablePhone() {
  mobile.close();
  phoneUrl.clear();
  tftAdapter=PhoneNetwork{};
}

void WifiPanel::openPhoneLink(uint32_t t) {
  if (tftEnabled() && radio.setupActive())
    phoneUrl=mobile.openPhone(t,tftAdapter);
}

void WifiPanel::phoneSetup() {
  QDialog dialog(this);
  dialog.setWindowTitle("PumpoMat  /  Test on phone");
  dialog.setObjectName("phoneDialog");
  dialog.setProperty("settings",true);
  dialog.setFixedWidth(500);
  auto layout=new QVBoxLayout(&dialog);
  layout->setContentsMargins(20,18,20,18);
  layout->setSpacing(12);
  auto title=new QLabel("Phone setup on your local network");
  title->setObjectName("title");
  layout->addWidget(title);
  auto note=[layout](const QString& copy) {
    auto text=new QLabel(copy);
    text->setTextFormat(Qt::PlainText);
    text->setWordWrap(true);
    layout->addWidget(text);
    return text;
  };
  note("Connect your phone to the same trusted network as this PC. Choose the PC adapter below.");
  auto interfaces=makeDropdown("phoneInterfaces");
  layout->addWidget(interfaces);
  auto warning=note("Setup only. Use fictional passwords. The connection uses local HTTP without encryption. Keep the QR code private.");
  warning->setStyleSheet("background:#fff3da;color:#76410d;border-radius:6px;padding:9px;");
  auto qr=new QLabel;
  qr->setObjectName("phoneQr");
  qr->setAlignment(Qt::AlignCenter);
  qr->hide();
  layout->addWidget(qr);
  auto status=note("");
  status->setObjectName("phoneState");
  auto actions=new QHBoxLayout;
  layout->addLayout(actions);
  auto stop=new QPushButton("Close");
  auto refresh=new QPushButton("Refresh");
  auto start=new QPushButton("Show QR now");
  auto arm=new QPushButton("Enable TFT QR");
  arm->setAutoDefault(false);
  arm->setObjectName("enableTftQr");
  start->setAutoDefault(false);
  start->setObjectName("allowPhone");
  stop->setDefault(true);
  arm->setStyleSheet("QPushButton:enabled {background:#00796c;color:white;}");
  actions->addWidget(stop);
  actions->addWidget(refresh);
  actions->addWidget(start);
  actions->addWidget(arm);
  QList<PhoneNetwork> networks;
  auto scan=[&]{
    networks=PhoneNetwork::available();
    interfaces->clear();
    for (const auto& net:networks)
      interfaces->addItem(net.name+"   /   "+net.address.toString());
    start->setEnabled(!networks.isEmpty());
    arm->setEnabled(!networks.isEmpty());
    status->setText(networks.isEmpty() ?
      "No active private IPv4 adapter found. Connect to your home network and refresh." :
      "Enable TFT QR for this simulator run. Connect on Sprinkl opens a 10-minute phone link. Show QR now starts a one-time session here instead.");
  };
  scan();
  connect(refresh,&QPushButton::clicked,&dialog,scan);
  connect(stop,&QPushButton::clicked,&dialog,&QDialog::reject);
  if (tftEnabled()) {
    title->setText("TFT phone setup enabled");
    interfaces->hide();
    refresh->hide();
    start->hide();
    arm->setText("Disable TFT QR");
    arm->setEnabled(true);
    status->setText("Adapter: "+tftAdapter.name+" / "+tftAdapter.address.toString()+
      "\nClose this window and select Setup > Connectivity > Wi-Fi > Connect or Change on Sprinkl.");
    connect(arm,&QPushButton::clicked,&dialog,[&]{
      disablePhone();
      dialog.accept();
    });
    QTimer watch;
    auto updatePreview=[&]{
      if (phoneUrl.isEmpty()) {
        qr->clear();
        qr->hide();
      } else if (qr->isHidden()) {
        qr->setPixmap(QPixmap::fromImage(phoneCode(phoneUrl)));
        qr->show();
      }
    };
    updatePreview();
    connect(&watch,&QTimer::timeout,&dialog,updatePreview);
    watch.start(200);
    dialog.exec();
    render();
    return;
  }
  connect(arm,&QPushButton::clicked,&dialog,[&]{
    const int i=interfaces->currentIndex();
    if (i<0 || !networks[i].present()) {
      status->setText("Adapter unavailable. Refresh and select your home network.");
      return;
    }
    tftAdapter=networks[i];
    openPhoneLink(now());
    dialog.accept();
  });
  unsigned sharedSession=0;
  bool startedHere=false;
  auto stopSharing=[&]{
    if (!sharedSession) return;
    mobile.close();
    phoneUrl.clear();
    if (startedHere && radio.setupSession()==sharedSession && radio.setupActive())
      radio.manager.cancel(now());
    startedHere=false;
    sharedSession=0;
    qr->clear();
    qr->hide();
  };
  connect(start,&QPushButton::clicked,&dialog,[&]{
    const int i=interfaces->currentIndex();
    if (i<0) return;
    const auto t=now();
    radio.tick(t);
    startedHere=!radio.setupActive();
    if (startedHere && !radio.manager.startSetup(t)) {
      status->setText("Wi-Fi setup unavailable. Check controller power and Wi-Fi.");
      startedHere=false;
      return;
    }
    sharedSession=radio.setupSession();
    const auto address=mobile.openPhone(t,networks[i]);
    phoneUrl=address;
    const auto image=phoneCode(address);
    if (image.isNull()) {
      stopSharing();
      status->setText("Could not open this adapter. Refresh the list and try again.");
      return;
    }
    qr->setPixmap(QPixmap::fromImage(image));
    qr->show();
    title->setText("Scan with your phone camera");
    interfaces->setEnabled(false);
    refresh->hide();
    start->hide();
    arm->hide();
    stop->setText("Stop phone access");
    status->setText("Phone access enabled.");
    dialog.adjustSize();
    render();
  });
  QTimer monitor;
  connect(&monitor,&QTimer::timeout,&dialog,[&]{
    if (!sharedSession) return;
    const auto t=now();
    mobile.update(t,powered && enabled->isChecked());
    if (!mobile.listening()) {
      const bool success=radio.connected() && radio.setupSession()==sharedSession;
      stopSharing();
      title->setText(success ? "Controller connected" : "Phone access ended");
      status->setText("The setup link is closed.");
      stop->setText("Close");
      dialog.adjustSize();
    } else if (radio.connected()) {
      qr->clear();
      qr->hide();
      title->setText("Controller connected");
      status->setText("Waiting briefly for your phone to read the result. No further changes are allowed.");
      stop->setText("Close");
      dialog.adjustSize();
    } else {
      const unsigned remaining=(radio.manager.setupRemaining(t)+999)/1000;
      status->setText(QString("Access on  /  %1:%2 left. Keep this window open.").arg(remaining/60)
                      .arg(remaining%60,2,10,QChar('0')));
    }
  });
  monitor.start(200);
  dialog.exec();
  stopSharing();
  render();
}
