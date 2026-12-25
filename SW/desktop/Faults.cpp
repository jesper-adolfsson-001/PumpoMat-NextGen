#include "Window.h"
#include <QComboBox>
#include <QLabel>
#include <QLayout>
#include <QListView>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>

using namespace sil;

void Window::applyFaults(const SensorFaults& faults) {
  sim.setFaults(faults);
  unsigned active=0;
  for (int i=0;i<2;++i) {
    const bool stuck=faults.floats[i]!=FloatFault::Normal;
    const bool scaled=faults.percent[i]!=100;
    active+=unsigned(stuck)+unsigned(scaled)+unsigned(faults.actuators[i]!=ActuatorFault::Normal);
    contacts[i]->setStyleSheet(stuck ? "background:#ffedce; color:#873700;" : "");
    counts[i]->setStyleSheet(scaled ? "color:#a44200;" : "");
    counts[i]->setToolTip(QString("Meter reports %1% of pulses").arg(faults.percent[i]));
  }
  clearFaults->setText(active ? QString("Clear all (%1)").arg(active) : "Clear all");
  clearFaults->setEnabled(active!=0);
  refresh();
}

void Window::buildFaults(QVBoxLayout* controls) {
  auto panel=new QWidget;
  panel->setObjectName("faultPanel");
  controls->addWidget(panel);
  panel->setStyleSheet(R"(
    QComboBox, QSpinBox, QSpinBox QLineEdit {color:#203544; background:white; padding:3px 6px;}
    QComboBox {padding-right:19px;}
    QComboBox QAbstractItemView {color:#203544; background:white; selection-color:white;
      selection-background-color:#006854; border:1px solid #8099a8;}
    QComboBox QAbstractItemView::item {padding:5px;}
    QComboBox QAbstractItemView::item:selected {color:white; background:#006854;}
    QSlider::groove:horizontal {background:#c6d3dc; border-radius:3px; height:6px;}
    QSlider::sub-page:horizontal {background:#00796c; border-radius:3px;}
    QSlider::handle:horizontal {background:#006854; width:16px; margin:-5px 0; border-radius:8px;}
  )");
  auto grid=new QGridLayout(panel);
  grid->setContentsMargins(0,0,0,0);
  grid->setSpacing(6);
  grid->setColumnStretch(1,1);
  auto title=new QLabel("Fault injection");
  title->setObjectName("title");
  grid->addWidget(title,0,0,1,2);
  clearFaults=new QPushButton("Clear all");
  clearFaults->setObjectName("clearFaults");
  clearFaults->setEnabled(false);
  grid->addWidget(clearFaults,0,2);
  const char* ids[]={"lowFault","highFault","valveFault","pumpFault"};
  const char* labels[]={"Low float","High float","Valve","Pump relay"};
  for (int i=0;i<4;++i) {
    auto box=new QComboBox;
    box->setObjectName(ids[i]);
    box->setAccessibleName(labels[i]);
    box->setView(new QListView);
    box->addItems({"Normal","Stuck open","Stuck closed"});
    if (i==3) {
      box->setItemText(1,"Stuck open (off)");
      box->setItemText(2,"Stuck closed (on)");
    }
    grid->addWidget(new QLabel(labels[i]),1+i,0);
    grid->addWidget(box,1+i,1,1,2);
    connect(box,&QComboBox::currentIndexChanged,this,[this,i,box](int index){
      auto faults=sim.board().faults();
      if (i<2) faults.floats[i]=static_cast<FloatFault>(index);
      else faults.actuators[unsigned(i==2 ? Channel::Valve : Channel::Pump)]=static_cast<ActuatorFault>(index);
      box->setStyleSheet(index ? "QComboBox {background:#ffedce; color:#873700; border-color:#d08746;}" : "");
      applyFaults(faults);
    });
  }
  for (int i=0;i<2;++i) {
    auto percent=new QSpinBox;
    percent->setObjectName(i ? "outPercent" : "inPercent");
    percent->setAccessibleName(i ? "Outlet meter" : "Inlet meter");
    percent->setRange(0,SensorFaults::maxPercent);
    percent->setButtonSymbols(QAbstractSpinBox::NoButtons);
    percent->setSuffix(" %");
    percent->setKeyboardTracking(false);
    auto slider=new QSlider(Qt::Horizontal);
    slider->setAccessibleName(percent->accessibleName());
    slider->setRange(0,SensorFaults::maxPercent);
    slider->setMinimumWidth(65);
    slider->setToolTip("100% is normal. 200% reports double the actual pulses.");
    slider->setValue(sim.board().faults().percent[i]);
    percent->setValue(slider->value());
    grid->addWidget(new QLabel(percent->accessibleName()),5+i,0);
    grid->addWidget(slider,5+i,1);
    grid->addWidget(percent,5+i,2);
    connect(slider,&QSlider::valueChanged,percent,&QSpinBox::setValue);
    connect(percent,&QSpinBox::valueChanged,slider,&QSlider::setValue);
    connect(percent,&QSpinBox::valueChanged,this,[this,i](int value){
      auto faults=sim.board().faults();
      faults.percent[i]=unsigned(value);
      applyFaults(faults);
    });
  }
  connect(clearFaults,&QPushButton::clicked,this,[this,panel]{
    for (auto box:panel->findChildren<QComboBox*>()) {
      const QSignalBlocker block(box);
      box->setCurrentIndex(0);
      box->setStyleSheet("");
    }
    for (auto spin:panel->findChildren<QSpinBox*>()) {
      const QSignalBlocker block(spin);
      spin->setValue(100);
    }
    for (auto slider:panel->findChildren<QSlider*>()) slider->setValue(100);
    applyFaults({});
  });
}
