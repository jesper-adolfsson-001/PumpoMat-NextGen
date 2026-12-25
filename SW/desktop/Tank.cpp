#include "Window.h"
#include <QDir>
#include <QPlainTextEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <cmath>

using namespace sil;
namespace {
QString litres(double n) { return QString::number(n,'f',2)+" L"; }

QPushButton* control(QString name, QString caption) {
  auto b = new QPushButton(caption);
  b->setObjectName(name);
  b->setCursor(Qt::PointingHandCursor);
  return b;
}

// Names are also the keys in saved tank configurations.
struct Parameter {
  const char* key;
  const char* label;
  double WaterConfig::*value;
  int WaterConfig::*integer = nullptr;
  double read(const WaterConfig& c) const { return integer ? c.*integer : c.*value; }
  void write(WaterConfig& c,double v) const {
    if (integer) c.*integer = qRound(v);
    else c.*value = v;
  }
};
const Parameter parameters[] = {
  {"capacity","Capacity (L)",&WaterConfig::capacity},
  {"initial","Initial volume (L)",&WaterConfig::initial},
  {"low","Low float (L)",&WaterConfig::low},
  {"high","High float (L)",&WaterConfig::high},
  {"hysteresis","Hysteresis (L)",&WaterConfig::hysteresis},
  {"floatDelayMs","Float delay (ms)",nullptr,&WaterConfig::floatDelayMs},
  {"startupMs","Pump startup (ms)",nullptr,&WaterConfig::startupMs},
  {"inlet","Valve (L/min)",&WaterConfig::inlet},
  {"pump","Pump (L/min)",&WaterConfig::pump},
  {"leak","Leak (L/min)",&WaterConfig::leak},
  {"lightRain","Light rain (L/min)",&WaterConfig::lightRain},
  {"heavyRain","Heavy rain (L/min)",&WaterConfig::heavyRain},
  {"inletPulses","Inlet pulses/L",nullptr,&WaterConfig::inletPulses},
  {"outletPulses","Outlet pulses/L",nullptr,&WaterConfig::outletPulses}
};

// Both named scenarios and the per-user default use the same format.
QString readTank(const QString& path, WaterConfig& config, double& rainRate) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return file.errorString();
  const auto doc = QJsonDocument::fromJson(file.readAll());
  if (!doc.isObject()) return "Expected a JSON object.";
  const auto json = doc.object();
  WaterConfig candidate;
  for (const auto& param : parameters) {
    const double value = json.value(param.key).toDouble(-1);
    if (value<0 || value>(param.integer ? 1000000 : 100000) ||
        (param.integer && value!=std::floor(value)))
      return QString("Missing or invalid parameter: %1").arg(param.key);
    param.write(candidate,value);
  }
  // Older parameter files have no current rain rate.
  const double rate = json.contains("rainRate") ? json.value("rainRate").toDouble(-1) : 0;
  if (rate<0 || rate>100000) return "Invalid rainRate";
  try { candidate.validate(); }
  catch (const std::exception& e) { return e.what(); }
  config = candidate;
  rainRate = rate;
  return {};
}

QString writeTank(const QString& path, const WaterConfig& config, double rainRate) {
  QJsonObject json;
  for (const auto& param : parameters) json.insert(param.key,param.read(config));
  json.insert("rainRate",rainRate);
  const auto data = QJsonDocument(json).toJson();
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(data)!=data.size() || !file.commit())
    return file.errorString();
  return {};
}
}

void Window::restoreTank(const QString& settingsDir) {
  defaultTankPath = QDir(settingsDir).filePath("default.json");
  if (QFile::exists(defaultTankPath)) {
    double rate = 0;
    tankError = readTank(defaultTankPath,waterConfig,rate);
    if (!tankError.isEmpty()) {
      trace->appendPlainText("Using factory tank settings. Could not load "+defaultTankPath+": "+tankError);
      return;
    }
    QSignalBlocker block(rain);
    rain->setValue(rate);
    refreshWater();
  } else saveTankDefaults();
}

void Window::saveTankDefaults() {
  const auto directory = QFileInfo(defaultTankPath).absoluteDir();
  tankError = directory.mkpath(".") ? writeTank(defaultTankPath,waterConfig,rain->value())
                                    : QString("Cannot create settings folder.");
  if (!tankError.isEmpty())
    trace->appendPlainText("Could not save "+defaultTankPath+": "+tankError);
}

class TankGauge final : public QWidget {
 public:
  WaterConfig config;
  double volume = 0;
  TankGauge() { setMinimumHeight(90); }
  void paintEvent(QPaintEvent*) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF tank(2,9,width()-78,height()-18);
    auto y = [&](double level){return tank.bottom()-tank.height()*level/config.capacity;};
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#e3edf2"));
    p.drawRoundedRect(tank,7,7);
    p.save();
    p.setClipRect(QRectF(tank.left(),y(volume),tank.width(),tank.bottom()-y(volume)));
    p.setBrush(QColor("#66cddd"));
    p.drawRoundedRect(tank,7,7);
    p.restore();
    for (auto level : {config.low,config.high}) {
      p.setPen(QPen(QColor("#517989"),1,Qt::DashLine));
      p.drawLine(QPointF(tank.left(),y(level)),QPointF(tank.right()+6,y(level)));
      p.setPen(QColor("#355364"));
      p.drawText(QRectF(tank.right()+10,y(level)-10,64,20),Qt::AlignVCenter,
                 level==config.low ? "LOW" : "HIGH");
    }
    p.setPen(QColor("#123846"));
    auto f = font();
    f.setBold(true);
    p.setFont(f);
    p.drawText(tank,Qt::AlignCenter,litres(volume)+"  /  "+QString::number(config.capacity)+" L");
  }
};

void Window::buildWater(QVBoxLayout* page) {
  auto header = new QHBoxLayout;
  page->addLayout(header);
  header->addWidget(waterMode = control("waterMode","Enable tank"),1);
  waterMode->setCheckable(true);
  auto settings = control("waterConfig","Parameters...");
  header->addWidget(settings);
  connect(settings,&QPushButton::clicked,this,&Window::editWater);
  page->addWidget(gauge = new TankGauge,1);
  page->addWidget(waterStatus = new QLabel);
  waterStatus->setAlignment(Qt::AlignCenter);
  waterStatus->setObjectName("waterStatus");
  auto grid = new QGridLayout;
  const char* captions[] = {"Valve (L/min)","Pump (L/min)","Net (L/min)","Rain total","Pumped","Overflow"};
  for (int i=0;i<6;++i) {
    auto title = new QLabel(captions[i]);
    title->setObjectName("small");
    grid->addWidget(title,2*(i/3),i%3,Qt::AlignCenter);
    auto value = waterValues[i] = new QLabel;
    value->setObjectName("count");
    grid->addWidget(value,2*(i/3)+1,i%3,Qt::AlignCenter);
    grid->setColumnStretch(i%3,1);
  }
  page->addLayout(grid);
  weather = new QWidget;
  auto layout = new QVBoxLayout(weather);
  layout->setContentsMargins(0,0,0,0);
  auto line = new QHBoxLayout;
  layout->addLayout(line);
  line->addWidget(new QLabel("Collected rain"),1);
  line->addWidget(rain = new QDoubleSpinBox);
  rain->setObjectName("rainRate");
  rain->setDecimals(3);
  rain->setRange(0,100000);
  rain->setSuffix(" L/min");
  rain->setKeyboardTracking(false);
  connect(rain,&QDoubleSpinBox::valueChanged,this,[this](double rate){
    if (sim.water()) sim.setRain(rate);
    // Never overwrite an unreadable default until the user explicitly applies settings.
    if (tankError.isEmpty()) saveTankDefaults();
    refresh();
  });
  auto buttons = new QHBoxLayout;
  layout->addLayout(buttons);
  const char* modes[] = {"Dry","Light rain","Heavy rain"};
  for (int i=0;i<3;++i) {
    auto preset = control(QString("rain%1").arg(i),modes[i]);
    buttons->addWidget(preset,1);
    connect(preset,&QPushButton::clicked,this,[this,i]{
      rain->setValue(i==0 ? 0 : i==1 ? waterConfig.lightRain : waterConfig.heavyRain);
    });
  }
  page->addWidget(weather);
  connect(waterMode,&QPushButton::toggled,this,[this](bool active){
    if (active) {
      sim.startWater(waterConfig);
      sim.setRain(rain->value());
    } else {
      const auto state = sim.water()->state();
      sim.stopWater();
      contacts[0]->setChecked(state.lowClosed);
      contacts[1]->setChecked(state.highClosed);
    }
    refresh();
  });
}

void Window::refreshWater() {
  auto tank = sim.water();
  for (int i=0;i<2;++i) {
    const auto fault=sim.board().faults().floats[i];
    contacts[i]->setEnabled(!tank && fault==FloatFault::Normal);
    sendPulses[i]->setEnabled(!tank && power->isChecked());
    if (tank) {
      bool closed = i ? tank->state().highClosed : tank->state().lowClosed;
      QSignalBlocker block(contacts[i]);
      contacts[i]->setChecked(closed);
    }
    contacts[i]->setText(fault==FloatFault::StuckOpen ? "Stuck open" :
                         fault==FloatFault::StuckClosed ? "Stuck closed" :
                         contacts[i]->isChecked() ? "Closed" : "Open");
  }
  waterMode->setText(tank ? "Tank enabled" : "Enable tank");
  weather->setEnabled(tank);
  gauge->config = waterConfig;
  gauge->volume = tank ? tank->state().volume : waterConfig.initial;
  gauge->update();
  WaterState w = tank ? tank->state() : WaterState{};
  const double net = w.inlet+w.rain-w.outlet-w.leak-w.spill;
  const double values[] = {w.inlet,w.outlet,net,w.collected,w.pumped,w.overflow};
  for (int i=0;i<6;++i)
    waterValues[i]->setText(!tank ? "-" : i<3 ? QString::number(values[i],'f',2) : litres(values[i]));
  QString status = !tank ? "Enable tank for automatic floats"
    : w.spill>0 ? QString("Overflow   %1 L/min").arg(w.spill,0,'f',2)
    : w.dry ? "Pump running dry" : w.starting ? "Pump starting"
    : w.rain>w.outlet && w.outlet>0 ? "Rain exceeds pump flow"
    : net>0 ? "Filling" : net<0 ? "Draining" : "Level steady";
  if (waterStatus->text()!=status) {
    waterStatus->setText(status);
    waterStatus->setStyleSheet(w.spill>0 || w.dry ? "color:#af3914;font-weight:600;" :
                                                   "color:#086853;font-weight:600;");
  }
}

void Window::editWater() {
  QDialog dialog(this);
  dialog.setProperty("settings",true);
  dialog.setWindowTitle("Tank parameters");
  auto grid = new QGridLayout(&dialog);
  QVector<QDoubleSpinBox*> boxes;
  for (const auto& param : parameters) {
    int i = boxes.size(), row = i%7, col = (i/7)*2;
    auto box = new QDoubleSpinBox;
    box->setObjectName(param.key);
    box->setDecimals(param.integer ? 0 : 3);
    box->setRange(0,param.integer ? 1000000 : 100000);
    box->setValue(param.read(waterConfig));
    grid->addWidget(new QLabel(param.label),row,col);
    grid->addWidget(box,row,col+1);
    boxes.append(box);
  }
  auto rate = new QDoubleSpinBox;
  rate->setObjectName("scenarioRain");
  rate->setDecimals(3);
  rate->setRange(0,100000);
  rate->setValue(rain->value());
  grid->addWidget(new QLabel("Collected rain (L/min)"),7,0);
  grid->addWidget(rate,7,1);
  auto note = new QLabel(tankError.isEmpty()
    ? QString("OK saves these defaults and starts a fresh tank. Firmware and pulse counters keep running.")
    : "Default file error: "+tankError+" OK will replace the default file.");
  note->setToolTip(QDir::toNativeSeparators(defaultTankPath));
  note->setWordWrap(true);
  grid->addWidget(note,8,0,1,4);
  WaterConfig edited;
  auto validate = [&] {
    for (int i=0;i<boxes.size();++i) parameters[i].write(edited,boxes[i]->value());
    try { edited.validate(); }
    catch (const std::exception& e) { note->setText(e.what()); return false; }
    return true;
  };
  auto actions = new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  auto load = actions->addButton("Load JSON",QDialogButtonBox::ActionRole);
  auto save = actions->addButton("Save JSON",QDialogButtonBox::ActionRole);
  grid->addWidget(actions,9,0,1,4);
  connect(load,&QPushButton::clicked,&dialog,[&]{
    const auto path = QFileDialog::getOpenFileName(&dialog,"Load tank",{},"JSON (*.json)");
    if (path.isEmpty()) return;
    double loadedRate = 0;
    const auto error = readTank(path,edited,loadedRate);
    if (!error.isEmpty()) { note->setText(error); return; }
    for (int i=0;i<boxes.size();++i) boxes[i]->setValue(parameters[i].read(edited));
    rate->setValue(loadedRate);
    note->setText("Loaded. OK saves these defaults and starts a fresh tank.");
  });
  connect(save,&QPushButton::clicked,&dialog,[&]{
    if (!validate()) return;
    const auto path = QFileDialog::getSaveFileName(&dialog,"Save tank","tank.json","JSON (*.json)");
    if (path.isEmpty()) return;
    if (QFileInfo(path)==QFileInfo(defaultTankPath)) {
      note->setText("Choose a separate scenario file. OK updates default.json.");
      return;
    }
    const auto error = writeTank(path,edited,rate->value());
    note->setText(error.isEmpty() ? "Scenario saved. OK also updates defaults." : error);
  });
  connect(actions,&QDialogButtonBox::accepted,&dialog,[&]{
    if (validate()) dialog.accept();
  });
  connect(actions,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  const bool running = timer.isActive();
  setRunning(false);
  if (dialog.exec()==QDialog::Accepted) {
    waterConfig = edited;
    {
      QSignalBlocker block(rain);
      rain->setValue(rate->value());
    }
    saveTankDefaults();
    if (sim.water()) {
      sim.startWater(waterConfig);
      sim.setRain(rain->value());
    } else waterMode->setChecked(true);
  }
  setRunning(running);
}
