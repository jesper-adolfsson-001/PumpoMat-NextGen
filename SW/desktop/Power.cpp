#include "Window.h"
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLayout>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>

namespace {
QDoubleSpinBox* volts(const QString& name, int mv) {
  auto box = new QDoubleSpinBox;
  box->setObjectName(name);
  box->setDecimals(3);
  box->setRange(0,30);
  box->setSingleStep(0.1);
  box->setKeyboardTracking(false);
  box->setSuffix(" V");
  box->setValue(mv/1000.);
  return box;
}

QPushButton* action(QString name, QString caption) {
  auto b = new QPushButton(caption);
  b->setObjectName(name);
  b->setCursor(Qt::PointingHandCursor);
  return b;
}
}

void Window::buildPower(QVBoxLayout* page) {
  auto top = new QHBoxLayout;
  auto heading = new QLabel("Input voltage");
  heading->setObjectName("title");
  top->addWidget(heading,1);
  top->addWidget(voltage = volts("voltage",24000));
  page->addLayout(top);
  slider = new QSlider(Qt::Horizontal);
  slider->setObjectName("voltageSlider");
  slider->setRange(0,30000);
  slider->setSingleStep(100);
  slider->setPageStep(1000);
  slider->setAccessibleName("Input millivolts");
  page->addWidget(slider);
  auto presets = new QHBoxLayout;
  page->addLayout(presets);
  for (int v : {24,20,12,9,0}) {
    auto b = action(QString("preset%1").arg(v),QString("%1 V").arg(v));
    presets->addWidget(b);
    connect(b,&QPushButton::clicked,this,[this,v]{ sim.setVoltage(v*1000); refresh(); });
  }
  connect(slider,&QSlider::valueChanged,this,[this](int mv){ sim.setVoltage(mv); refresh(); });
  connect(voltage,&QDoubleSpinBox::valueChanged,this,[this](double v){
    sim.setVoltage(qRound(v*1000)); refresh();
  });

  auto switches = new QHBoxLayout;
  switches->addWidget(usb = new QCheckBox("USB power"),1);
  usb->setObjectName("usb");
  connect(usb,&QCheckBox::toggled,this,[this](bool on){ sim.setUsb(on); refresh(); });
  auto edit = action("thresholds","Thresholds...");
  switches->addWidget(edit);
  connect(edit,&QPushButton::clicked,this,&Window::editThresholds);
  page->addLayout(switches);
  page->addStretch();
  auto rails = new QGridLayout;
  const char* names[] = {"Field monitor","DC/DC out","ESP32 supply","Logic rail","Float sensing","Flow meters"};
  for (int i=0;i<6;++i) {
    auto caption = new QLabel(names[i]);
    caption->setObjectName("small");
    caption->setAlignment(Qt::AlignCenter);
    rails->addWidget(caption,2*(i/3),i%3);
    readings[i] = new QLabel;
    readings[i]->setAlignment(Qt::AlignCenter);
    readings[i]->setObjectName(QString("rail%1").arg(i));
    rails->addWidget(readings[i],2*(i/3)+1,i%3);
    rails->setColumnStretch(i%3,1);
  }
  page->addLayout(rails);
  sourceInfo = new QLabel;
  sourceInfo->setObjectName("small");
  sourceInfo->setAlignment(Qt::AlignCenter);
  page->addWidget(sourceInfo);
  page->addStretch();
  auto settings = new QHBoxLayout;
  page->addLayout(settings);
  settings->addWidget(new QLabel("Target"));
  auto target = volts("target",19000);
  settings->addWidget(target,1);
  auto duration = new QSpinBox;
  duration->setObjectName("duration");
  duration->setRange(1,600000);
  duration->setValue(500);
  duration->setSuffix(" ms");
  duration->setAccessibleName("Profile duration");
  settings->addWidget(duration,1);
  auto actions = new QHBoxLayout;
  page->addLayout(actions);
  for (bool ramp : {true,false}) {
    auto b = action(ramp ? "ramp":"dip",ramp ? "Ramp to target":"Temporary dip");
    actions->addWidget(b);
    b->setToolTip(ramp ? "Change voltage over the selected virtual duration." :
                           "Step to target now, then restore the original input after the selected duration.");
    connect(b,&QPushButton::clicked,this,[this,ramp,target,duration] {
      const int mv = qRound(target->value()*1000);
      const auto us = duration->value()*1000ULL;
      if (ramp) sim.rampTo(mv,us);
      else sim.dipTo(mv,us);
      refresh();
    });
  }
}

void Window::editThresholds() {
  QDialog dialog(this);
  dialog.setProperty("settings",true);
  dialog.setWindowTitle("Supply thresholds");
  auto grid = new QGridLayout(&dialog);
  grid->addWidget(new QLabel("Device"),0,0);
  grid->addWidget(new QLabel("Minimum"),0,1);
  grid->addWidget(new QLabel("Restart"),0,2);
  auto limits = sim.board().thresholds();
  sil::Band* bands[] = {&limits.converter,&limits.monitor,&limits.floats,&limits.meters,
                        &limits.relay,&limits.valve};
  const char* names[] = {"DC/DC converter","Field monitor","Float sensing","Flow meters",
                         "Pump relay","Valve coil"};
  QDoubleSpinBox* boxes[6][2];
  for (int i=0;i<6;++i) {
    grid->addWidget(new QLabel(names[i]),i+1,0);
    for (int j=0;j<2;++j) {
      auto box = volts(QString("band%1_%2").arg(i).arg(j),j ? bands[i]->restart : bands[i]->minimum);
      box->setMinimum(0.001);
      boxes[i][j]=box;
      grid->addWidget(box,i+1,j+1);
    }
  }
  auto hint = new QLabel("Restart must be at least the minimum. Equal values disable hysteresis.");
  hint->setWordWrap(true);
  grid->addWidget(hint,7,0,1,3);
  auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  grid->addWidget(buttons,8,0,1,3);
  connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
    for (int i=0;i<6;++i) {
      *bands[i]={qRound(boxes[i][0]->value()*1000),qRound(boxes[i][1]->value()*1000)};
      if (bands[i]->minimum>bands[i]->restart) {
        hint->setStyleSheet("color:#aa3623");
        boxes[i][1]->setFocus();
        return;
      }
    }
    dialog.accept();
  });
  const bool running = timer.isActive();
  setRunning(false);
  if (dialog.exec()==QDialog::Accepted) sim.configurePower(limits);
  setRunning(running);
}

void Window::refreshPower() {
  const auto& board = sim.board();
  const auto& p = board.supply();
  const QSignalBlocker a(voltage),b(slider),c(usb),d(freeze);
  slider->setValue(p.inputMv);
  if (qRound(voltage->value()*1000)!=p.inputMv)
    voltage->setValue(p.inputMv/1000.);
  const char* source = !p.logicEnabled ? "Logic interrupted" : !board.logicOk() ? "MCU unpowered"
                       : p.usb ? "MCU on USB" : "MCU on DC/DC";
  const char* field = !p.fieldConnected ? "Field link open" :
                      board.fieldOk() ? "Field healthy" : "Field undervoltage";
  sourceInfo->setText(QString("%1    /    %2").arg(source,field));
  usb->setChecked(p.usb);
  freeze->setChecked(sim.frozen());
  freeze->setEnabled(board.logicOk());
  reset->setEnabled(board.logicOk());
  loop->setEnabled(board.logicOk() && !sim.frozen());
  const bool active[] = {board.fieldOk(),p.converter,p.railMv()!=0,board.logicOk(),p.floats,p.meters};
  const char* values[] = {"Healthy","5.00 V","5.00 V","3.30 V","Powered","Powered"};
  for (int i=0;i<6;++i) {
    auto text = active[i] ? values[i] : (i==0 ? "Low" : i<4 ? "0.00 V" : "Off");
    if (readings[i]->text()==text) continue;
    readings[i]->setText(text);
    readings[i]->setStyleSheet(active[i] ?
      "background:#dcf5ee;color:#086853;font-weight:600;padding:5px;border-radius:5px;" :
      "background:#fff0d8;color:#8c4a04;font-weight:600;padding:5px;border-radius:5px;");
  }
}
