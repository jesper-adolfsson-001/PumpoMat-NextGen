#include "WifiPanel.h"
#include <QCheckBox>
#include "Dropdown.h"
#include <QDialog>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QSignalBlocker>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSpinBox>
#include <QTableWidget>
#include <cstring>

using namespace pumpomat;
namespace {
const char* message(WifiError error) {
  switch (error) {
    case WifiError::Storage: return "Wi-Fi settings could not be saved";
    case WifiError::Missing: return "Router unavailable";
    case WifiError::Rejected: return "Incorrect password";
    case WifiError::Dhcp: return "DHCP failed";
    case WifiError::Lost: return "Connection lost";
    case WifiError::Timeout: return "Connection timed out";
    case WifiError::None: return "";
    default: return "Setup failed";
  }
}
}

WifiPanel::WifiPanel(const QString& settingsDir)
  :files(settingsDir),persistent(!settingsDir.isEmpty()),radio(persistent ? &files : nullptr) {
  bool restore=false;
  if (persistent) routerFault=!files.loadRouters(radio.routers,restore);
  apName=QString("PumpoMat-%1").arg(QRandomGenerator::global()->bounded(10000),4,10,QChar('0'));
  clock.start();
  radio.boot(now());
  auto layout=new QVBoxLayout(this);
  enabled=new QCheckBox("Use virtual routers for controller connections");
  enabled->setObjectName("virtualWifi");
  layout->addWidget(enabled);
  enabled->setChecked(restore);
  help=new QLabel;
  help->setWordWrap(true);
  layout->addWidget(help);
  recover=new QPushButton("Reset saved Wi-Fi");
  recover->setObjectName("wifiRecover");
  layout->addWidget(recover);
  connect(recover,&QPushButton::clicked,this,&WifiPanel::recoverStorage);
  auto body=new QWidget;
  auto box=new QVBoxLayout(body);
  box->setContentsMargins(0,0,0,0);
  layout->addWidget(body);
  routers=new QTableWidget(0,5);
  routers->setObjectName("routers");
  routers->setHorizontalHeaderLabels({"Router","Signal","Security","Power","DHCP"});
  routers->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
  routers->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
  routers->verticalHeader()->hide();
  routers->setSelectionBehavior(QAbstractItemView::SelectRows);
  routers->setSelectionMode(QAbstractItemView::SingleSelection);
  routers->setEditTriggers(QAbstractItemView::NoEditTriggers);
  routers->setMinimumHeight(130);
  routers->setStyleSheet("QTableWidget {background:white;color:#203544;selection-background-color:#d3f4e9;selection-color:#006854;}");
  box->addWidget(routers);
  auto row=[box] {
    auto line=new QHBoxLayout;
    box->addLayout(line);
    return line;
  };
  auto button=[](QHBoxLayout* line,const char* label,const char* id){
    auto b=new QPushButton(label);
    b->setObjectName(id);
    b->setAutoDefault(false);
    line->addWidget(b);
    return b;
  };
  auto actions=row();
  connect(button(actions,"Add","addRouter"),&QPushButton::clicked,this,[this]{ edit(-1); });
  connect(button(actions,"Edit","editRouter"),&QPushButton::clicked,this,[this]{ edit(routers->currentRow()); });
  connect(routers,&QTableWidget::cellDoubleClicked,this,[this](int i,int){ edit(i); });
  connect(button(actions,"Remove","removeRouter"),&QPushButton::clicked,this,[this]{
    int i=routers->currentRow();
    if (i<0) return;
    auto next=radio.routers;
    next.erase(next.begin()+i);
    if (!storeRouters(next,true)) return;
    radio.routers.swap(next);
    refresh(0);
  });
  auto toggle=[this](bool sil::VirtualRouter::*field){
    int i=routers->currentRow();
    if (i<0) return;
    auto& flag=radio.routers[i].*field;
    flag=!flag;
    refresh(i);
  };
  connect(button(actions,"Toggle power","routerPower"),&QPushButton::clicked,this,[toggle]{toggle(&sil::VirtualRouter::powered);});
  connect(button(actions,"Toggle DHCP","routerDhcp"),&QPushButton::clicked,this,[toggle]{toggle(&sil::VirtualRouter::dhcp);});
  auto delays=row();
  auto delay=[this,delays](const char* name,uint32_t& value){
    auto input=new QSpinBox;
    input->setObjectName(name);
    input->setRange(0,60000);
    input->setSuffix(" ms");
    input->setValue(int(value));
    delays->addWidget(new QLabel(name));
    delays->addWidget(input);
    connect(input,&QSpinBox::valueChanged,this,[&value](int ms){value=ms;});
  };
  delay("Association",radio.associationMs);
  delay("DHCP",radio.dhcpMs);
  auto title=new QLabel("Controller connection");
  title->setObjectName("title");
  auto heading=row();
  heading->addWidget(title,1);
  phone=button(heading,"Test on phone","phoneSetup");
  connect(phone,&QPushButton::clicked,this,&WifiPanel::phoneSetup);
  openPortal=button(heading,"Open mobile setup","openPortal");
  connect(openPortal,&QPushButton::clicked,this,[this]{
    const auto t=now();
    radio.tick(t);
    if (!radio.setupActive() && !radio.manager.startSetup(t)) return;
    const auto address=portal.open(t);
    render();
    if (address.isEmpty() || !QDesktopServices::openUrl(address))
      status->setText("Could not open mobile setup. Retry or cancel setup.");
  });
  auto search=row();
  scan=makeDropdown("scanResults");
  scan->setEditable(true);
  scan->setInsertPolicy(QComboBox::NoInsert);
  scan->lineEdit()->setPlaceholderText("Select or type a hidden SSID");
  search->addWidget(scan,1);
  connect(button(search,"Rescan","rescan"),&QPushButton::clicked,this,[this]{refresh(routers->currentRow());});
  auto entry=row();
  password=new QLineEdit;
  password->setObjectName("trialPassword");
  password->setEchoMode(QLineEdit::Password);
  password->setPlaceholderText("Test password (blank for open networks)");
  entry->addWidget(password,1);
  join=button(entry,"Connect","wifiConnect");
  auto validation=new QLabel("SSID must be 1-32 bytes. Use an empty password or 8-63 bytes.");
  validation->setObjectName("wifiValidation");
  validation->setStyleSheet("color:#a13b16;");
  validation->hide();
  box->addWidget(validation);
  connect(password,&QLineEdit::textChanged,validation,&QWidget::hide);
  connect(scan,&QComboBox::currentTextChanged,validation,&QWidget::hide);
  status=new QLabel;
  status->setObjectName("wifiStatus");
  status->setTextFormat(Qt::PlainText);
  status->setWordWrap(true);
  status->setMinimumHeight(46);
  box->addWidget(status);
  auto controls=row();
  cancel=button(controls,"Cancel setup","wifiCancel");
  retry=button(controls,"Reconnect","wifiReconnect");
  forget=button(controls,"Forget network","wifiForget");
  connect(join,&QPushButton::clicked,this,[this,validation]{
    WifiCredentials candidate;
    if (!WifiPortal::credentials(scan->currentText(),password->text(),candidate)) {
      validation->show();
      if (scan->currentText().isEmpty() || scan->currentText().toUtf8().size()>32) scan->setFocus();
      else password->setFocus();
      return;
    }
    validation->hide();
    auto t=now();
    radio.tick(t);
    if (!radio.setupActive()) radio.manager.startSetup(t);
    radio.manager.submit(candidate,t);
    password->clear();
    render();
  });
  connect(cancel,&QPushButton::clicked,this,[this,validation]{
    const auto t=now();
    radio.tick(t);
    radio.manager.cancel(t);
    password->clear();
    validation->hide();
    render();
  });
  connect(retry,&QPushButton::clicked,this,[this]{
    const auto t=now();
    radio.tick(t);
    radio.manager.reconnect(t);
    render();
  });
  connect(forget,&QPushButton::clicked,this,[this]{radio.manager.forget(now()); render();});
  connect(enabled,&QCheckBox::toggled,this,[this,body,validation](bool on){
    if (!storeRouters(radio.routers,on)) {
      const QSignalBlocker block(enabled);
      enabled->setChecked(!on);
      return;
    }
    validation->hide();
    body->setEnabled(on);
    if (!on) disablePhone();
    radio.boot(now());
    password->clear();
    render();
  });
  body->setEnabled(restore);
  refresh(0);
}

bool WifiPanel::storeRouters(const std::vector<sil::VirtualRouter>& next,bool on) {
  if (!persistent || (!routerFault && files.saveRouters(next,on))) return true;
  QMessageBox::warning(this,"Virtual Wi-Fi","Could not save virtual routers. The previous settings are unchanged.");
  return false;
}

void WifiPanel::recoverStorage() {
  const auto prompt=routerFault ? "Replace the unreadable router list with the default virtual routers?" :
    "Clear the saved controller network and turn Wi-Fi on? Virtual routers will be kept.";
  if (QMessageBox::question(this,"Virtual Wi-Fi",prompt,QMessageBox::Yes|QMessageBox::Cancel,
                             QMessageBox::Cancel)!=QMessageBox::Yes) return;
  if (routerFault) {
    routerFault=!files.saveRouters(radio.routers,enabled->isChecked());
    if (routerFault) QMessageBox::warning(this,"Virtual Wi-Fi","Could not restore the router list.");
  } else {
    disablePhone();
    if (!radio.manager.factoryReset(now()))
      QMessageBox::warning(this,"Virtual Wi-Fi","Could not reset Wi-Fi. Check the settings folder.");
  }
  render();
}

void WifiPanel::edit(int index) {
  QDialog dialog(this);
  dialog.setWindowTitle(index<0 ? "Add virtual router" : "Edit virtual router");
  auto form=new QFormLayout(&dialog);
  sil::VirtualRouter value;
  if (index>=0) value=radio.routers[index];
  auto name=new QLineEdit(QString::fromUtf8(value.network.ssid));
  auto key=new QLineEdit(QString::fromUtf8(value.network.password));
  key->setPlaceholderText("Blank for an open network");
  auto signal=new QSpinBox;
  signal->setRange(-110,-20);
  signal->setValue(value.signal);
  signal->setSuffix(" dBm");
  auto hidden=new QCheckBox("Hide from scans");
  hidden->setChecked(value.hidden);
  form->addRow("SSID",name);
  form->addRow("Fictional password",key);
  form->addRow("Signal",signal);
  form->addRow(hidden);
  auto hint=new QLabel("Below -95 dBm the router is out of range.");
  form->addRow(hint);
  auto buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  form->addRow(buttons);
  connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
    if (!WifiPortal::credentials(name->text(),key->text(),value.network)) {
      hint->setText("SSID 1-32 bytes. Password empty or 8-63 bytes.");
      return;
    }
    auto existing=radio.find(value.network.ssid);
    if (existing && (index<0 || existing!=&radio.routers[index])) {
      hint->setText("Choose a unique SSID.");
      return;
    }
    value.signal=signal->value();
    value.hidden=hidden->isChecked();
    dialog.accept();
  });
  if (!dialog.exec()) return;
  auto next=radio.routers;
  if (index<0) {
    index=int(next.size());
    next.push_back(value);
  } else next[index]=value;
  if (!storeRouters(next,true)) return;
  radio.routers.swap(next);
  refresh(index);
}

void WifiPanel::refresh(int selected) {
  routers->setRowCount(int(radio.routers.size()));
  for (int i=0;i<routers->rowCount();++i) {
    const auto& r=radio.routers[i];
    QStringList cells={QString::fromUtf8(r.network.ssid)+(r.hidden ? " (hidden)" : ""),
      QString::number(r.signal)+" dBm",r.network.password[0] ? "WPA2" : "Open",
      r.powered ? "On" : "Off",r.dhcp ? "On" : "Off"};
    for (int j=0;j<cells.size();++j) routers->setItem(i,j,new QTableWidgetItem(cells[j]));
  }
  if (routers->rowCount()) routers->setCurrentCell(selected<0 ? 0 : selected,0);
  const auto previous=scan->currentText();
  scan->clear();
  for (auto i:radio.scan()) scan->addItem(QString::fromUtf8(radio.routers[i].network.ssid));
  if (scan->findText(previous)>=0) scan->setCurrentText(previous);
  if (enabled->isChecked() && powered) radio.tick(now());
  render();
}

bool WifiPanel::online() const {
  return !enabled->isChecked() || (powered && radio.connected());
}

void WifiPanel::updateRadio(quint64 boot,bool available) {
  if (!enabled->isChecked()) {
    generation=boot;
    powered=available;
    return;
  }
  if (available && (!powered || boot!=generation)) radio.boot(now());
  powered=available;
  generation=boot;
  if (powered) radio.tick(now());
  render();
}

void WifiPanel::syncDisplay(WifiUi& ui,bool internet,bool synced) {
  const auto action=ui.pending;
  WifiUi next;
  next.simulated=true;
  next.available=powered && enabled->isChecked();
  auto& manager=radio.manager;
  const auto t=now();
  if (action==WifiAction::Reset) {
    disablePhone();
    manager.factoryReset(t);
  }
  if (next.available) {
    switch (action) {
      case WifiAction::Renew:
        manager.cancel(t);
        manager.startSetup(t);
        break;
      case WifiAction::Setup: if (!radio.setupActive()) manager.startSetup(t); break;
      case WifiAction::Cancel: manager.cancel(t); break;
      case WifiAction::Reconnect: manager.reconnect(t); break;
      case WifiAction::Forget: manager.forget(t); break;
      case WifiAction::Enable: manager.setEnabled(true,t); break;
      case WifiAction::Disable: manager.setEnabled(false,t); break;
      default: break;
    }
    if (action==WifiAction::Setup || action==WifiAction::Renew) openPhoneLink(t);
    mobile.update(t,true);
    if (!mobile.listening() || !radio.setupActive()) phoneUrl.clear();
    next.phoneMode=tftEnabled() || !phoneUrl.isEmpty();
    next.state=manager.state();
    next.error=manager.error();
    next.saved=radio.configured();
    std::strcpy(next.ssid,radio.target());
    if (next.online()) {
      next.internet=internet;
      next.synced=synced;
      std::strcpy(next.address,"192.168.1.42");
      if (auto r=radio.find(next.ssid)) next.signal=r->signal;
    }
    if (next.setup()) {
      if (next.phoneMode) {
        const auto encoded=phoneUrl.toEncoded();
        if (encoded.size()<int(sizeof(next.setupUrl))) std::strcpy(next.setupUrl,encoded.constData());
      } else if (session!=radio.setupSession() || apPassword.isEmpty()) {
        session=radio.setupSession();
        apPassword=QString::number(QRandomGenerator::global()->bounded(10000000,100000000));
      }
      if (!next.phoneMode) {
        qstrncpy(next.hotspot,apName.toLatin1().constData(),sizeof(next.hotspot));
        qstrncpy(next.password,apPassword.toLatin1().constData(),sizeof(next.password));
      }
      next.seconds=(manager.setupRemaining(t)+999)/1000;
    }
  }
  if (!next.setup() || next.phoneMode) apPassword.clear();
  if (action!=WifiAction::None) render();
  const bool changed=action!=WifiAction::None || next.available!=ui.available || next.state!=ui.state ||
    next.saved!=ui.saved || next.error!=ui.error || next.seconds!=ui.seconds || next.signal!=ui.signal ||
    next.internet!=ui.internet || next.synced!=ui.synced || std::strcmp(next.ssid,ui.ssid) ||
    next.phoneMode!=ui.phoneMode || std::strcmp(next.setupUrl,ui.setupUrl) || std::strcmp(next.password,ui.password);
  next.revision=ui.revision+changed;
  ui=next;
}

void WifiPanel::render() {
  const auto state=radio.manager.state();
  const bool setup=radio.setupActive();
  const bool unreadable=state==WifiState::StorageFault;
  const bool saveFailed=radio.manager.error()==WifiError::Storage;
  enabled->setEnabled(!routerFault);
  recover->setVisible(routerFault || unreadable || (saveFailed && !setup));
  recover->setText(routerFault ? "Restore default routers" : "Reset saved Wi-Fi");
  help->setText(routerFault ? "Cannot load the virtual router list. Restore defaults or repair the file." :
                unreadable ? "Saved Wi-Fi is unreadable. Reset it here or restore the original file." :
                saveFailed ? "Wi-Fi save failed. The previous settings are unchanged." :
                persistent ? "Saved on this PC. Use fictional passwords. Phone access resets on exit." :
                             "Session only. Use fictional passwords. Windows Wi-Fi stays unchanged.");
  portal.update(now(),powered && enabled->isChecked());
  mobile.update(now(),powered && enabled->isChecked());
  if (!mobile.listening() || !setup) phoneUrl.clear();
  phone->setText(tftEnabled() ? "TFT QR on" : "Test on phone");
  openPortal->setEnabled(powered && !unreadable && state!=WifiState::Off);
  phone->setEnabled(tftEnabled() || (powered && !unreadable && state!=WifiState::Off));
  join->setEnabled(powered && !unreadable && state!=WifiState::Off && state!=WifiState::Testing);
  cancel->setEnabled(powered && setup);
  retry->setEnabled(powered && !setup && state!=WifiState::Off && radio.configured());
  forget->setEnabled(powered && !unreadable && radio.configured());
  QString text;
  if (!enabled->isChecked()) text="Virtual Wi-Fi is off. The Network and time controls apply.";
  else if (!powered) text="Controller unavailable. Check Wi-Fi, MCU and power.";
  else if (unreadable) text="Wi-Fi storage error. No connection attempted.";
  else if (state==WifiState::Off) text="Wi-Fi is off. Turn it on in Setup > Connectivity > Wi-Fi on the controller.";
  else if (state==WifiState::Unconfigured) text="Choose a network and press Connect. Edit a router to see its test password.";
  else if (state==WifiState::Online) {
    const auto* r=radio.find(radio.target());
    text=QString("Connected to %1   /   %2 dBm   /   192.168.1.42 (simulated)")
      .arg(QString::fromUtf8(radio.target())).arg(r ? r->signal : 0);
  } else if (state==WifiState::Retry) text=QString(message(radio.manager.error()))+". Retrying automatically.";
  else if (state==WifiState::Setup) text=radio.manager.error()==WifiError::None ? "Select a router and connect." : QString(message(radio.manager.error()))+". Try again or cancel.";
  else text=(radio.waitingForIp() ? "Requesting address from " : "Joining ")+QString::fromUtf8(radio.target());
  if (powered && setup) text+=QString("   /   Setup AP: %1 s left").arg((radio.manager.setupRemaining(now())+999)/1000);
  if (tftEnabled() && !setup && state==WifiState::Unconfigured)
    text="Phone testing enabled. Close Network and choose Setup > Connectivity > Wi-Fi > Connect on Sprinkl.";
  status->setText(text);
}
