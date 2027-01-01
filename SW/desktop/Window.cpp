#include "NetworkHost.h"
#include <algorithm>
#include <cstring>
#include "Window.h"
#include "StatsFiles.h"
#include "TestRunner.h"
#include <QApplication>
#include "Dropdown.h"
#include <QDateTime>
#include <QMenu>
#include <QMessageBox>
#include <QCheckBox>
#include <QSettings>
#include <QDir>
#include <QFrame>
#include <QDoubleSpinBox>
#include <QTabWidget>
#include <QSignalBlocker>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>

using namespace sil;

// Prefer integer scaling, fitting the full TFT on narrow laptops. The previous
// pixmap size must never determine the minimum size of the window.
class Lcd final : public QWidget {
 public:
  QImage pixels;
  int brightness = 0;
  Lcd() {
    setObjectName("lcd");
    setMinimumSize(258,210);
  }
  QRect displayRect() const {
    int scale = qMin((width()-18)/160,(height()-18)/128);
    QRect area(0,0,160*scale,128*scale);
    if (scale<2) area.setSize(QSize(160,128).scaled(width()-18,height()-18,Qt::KeepAspectRatio));
    area.moveCenter(rect().center());
    return area;
  }
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    auto area = displayRect();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor("#0c171e"));
    painter.setPen(QColor("#4a616b"));
    painter.drawRoundedRect(area.adjusted(-8,-8,8,8),10,10);
    painter.setRenderHint(QPainter::Antialiasing,false);
    painter.drawImage(area,pixels);
    painter.fillRect(area,QColor(0,0,0,255*(100-brightness)/100));
  }
};
namespace {
constexpr Input buttons[] = {Input::ValveKey, Input::RearmKey, Input::PumpKey};
constexpr int shortcuts[] = {Qt::Key_V, Qt::Key_R, Qt::Key_P};
constexpr Input sensors[] = {Input::LowOk, Input::HighOk, Input::FieldOk};

constexpr Meter channels[] = {Meter::Inlet, Meter::Outlet};

QString timestamp(Time us) {
  return QString("%1:%2:%3.%4").arg(us/3600000000ULL, 2, 10, QChar('0'))
    .arg(us/60000000%60, 2, 10, QChar('0')).arg(us/1000000%60, 2, 10, QChar('0'))
    .arg(us%1000000, 6, 10, QChar('0'));
}
QPushButton* button(QString caption, QString id) {
  auto b = new QPushButton(caption);
  b->setObjectName(id);
  b->setCursor(Qt::PointingHandCursor);
  return b;
}
QLabel* label(QString caption, QString id = {}) {
  auto l = new QLabel(caption);
  l->setObjectName(id);
  return l;
}
QVBoxLayout* section(QBoxLayout* parent, QString name, int margin) {
  auto frame = new QFrame;
  frame->setObjectName(name);
  parent->addWidget(frame);
  auto layout = new QVBoxLayout(frame);
  layout->setContentsMargins(margin, margin, margin, margin);
  layout->setSpacing(10);
  return layout;
}
QHBoxLayout* row(QBoxLayout* parent) {
  auto r = new QHBoxLayout;
  r->setSpacing(8);
  parent->addLayout(r);
  return r;
}
}

Window::Window(const QString& settingsDir, bool enableNetwork,const QString& otaDir) {
  if (!otaDir.isEmpty()) OtaApi::mount(sim,otaDir);
  setObjectName("window");
  setWindowTitle("PumpoMat  |  Virtual controller");
  setStyleSheet(R"(
    QWidget {font: 14px "Segoe UI"; color:#203544;}
    #window, QDialog[settings="true"] {background:#ebf0f3;}
    QDialog[settings="true"] QLabel {color:#203544; background:transparent;}
    QFrame[panel="true"] {background:white; border:1px solid #d2dde4; border-radius:14px;}
    QFrame#unit {background:qlineargradient(x1:0,y1:0,x2:0.9,y2:1,stop:0 #304755,stop:1 #182b35);
      border:2px solid #152631; border-radius:22px;}
    QTabWidget::pane {border:none; background:transparent;}
    QTabBar::tab {padding:6px 16px; color:#577181; background:#edf2f5; font-weight:600;}
    QTabBar::tab:selected {background:#d3f4e9; color:#006854; border-bottom:2px solid #00796c;}
    QLabel#brand {font:700 23px "Segoe UI"; color:#102f3d;}
    QLabel#title {font:600 17px "Segoe UI";}
    QLabel#small {font:600 12px "Segoe UI"; color:#577181;}
    QLabel#face {color:#e3eef2; font:700 18px "Segoe UI";}
    QLabel#pwm {color:#b4cbd7; font:13px "Segoe UI";}
    QLabel#clock {font:600 17px "Consolas"; color:#104855;}
    QPushButton, QSpinBox, QComboBox {background:white; border:1px solid #c6d3dc;
      border-radius:6px; padding:6px 11px; font-weight:600;}
    QComboBox {color:#102f3d; background:white; padding-right:19px;}
    QComboBox:focus {border-color:#00796c;}
    QComboBox QLineEdit {color:#102f3d; background:white; selection-color:white;
      selection-background-color:#006b60; placeholder-text-color:#526977;}
    QComboBox QAbstractItemView, QMenu {color:#102f3d; background:white;
      border:1px solid #9aafba; selection-background-color:#006b60; selection-color:white;}
    QComboBox QAbstractItemView::item, QMenu::item {color:#102f3d; background:white; padding:5px 9px;}
    QComboBox QAbstractItemView::item:hover, QMenu::item:enabled:hover {color:#102f3d; background:#d3f4e9;}
    QComboBox QAbstractItemView::item:selected, QMenu::item:enabled:selected {color:white; background:#006b60;}
    QMenu::item:disabled, QComboBox QAbstractItemView::item:disabled {color:#526977; background:white;}
    QComboBox:disabled, QComboBox QLineEdit:disabled {color:#475e6c; background:#e1e7eb;}
    QDoubleSpinBox {background:white; border:1px solid #c6d3dc; border-radius:5px; padding:3px;}
    QDoubleSpinBox, QDoubleSpinBox QLineEdit {color:#203544; background-color:white;
      selection-color:white; selection-background-color:#00796c;}
    QDoubleSpinBox:focus {border-color:#00796c;}
    QPushButton:hover {background:#e2f4f3; border-color:#73b6b2;}
    QPushButton:pressed {background:#bfdedc;}
    QPushButton:disabled {color:#8fa4ae; background:#e1e7eb;}
    QPushButton:checked {background:#dcf5ee; border-color:#a2d9cc; color:#086853;}
    QPushButton#play {background:#00796c; color:white; border-color:#00796c;}
    QPushButton#play:hover {background:#00695f;}
    QPushButton#play:disabled {background:#91acaa; border-color:#91acaa;}
    QFrame#unit QPushButton {color:#f3f8fa; border:1px solid #607988;
      border-bottom:4px solid #0b1820; background:#405968; padding:5px; border-radius:8px;}
    QFrame#unit QPushButton:pressed {background:#69e6bf; color:#0d3735; border-color:#64dbb7;}
    QLabel#count {font:600 16px "Consolas";}
    QPlainTextEdit {background:#132631; border:0; border-radius:9px; color:#c2e9e3;
      padding:6px 12px; font:13px "Consolas";}
  )");
  // Allow a single resize to cross from the widest layout to compact tabs.
  setMinimumWidth(850);
  auto root = new QVBoxLayout(this);
  root->setContentsMargins(12,12,12,12);
  root->setSpacing(12);
  auto header = row(root);
  header->addWidget(label("PumpoMat", "brand"));
  header->addWidget(label("  /  VIRTUAL CONTROLLER", "small"));
  header->addStretch();
  auto weather=button("Forecast...","openForecast");
  header->addWidget(weather);
  connect(weather,&QPushButton::clicked,this,&Window::openForecast);
  auto tests=button("Test Runner...","openTestRunner");
  header->addWidget(tests);
  connect(tests,&QPushButton::clicked,this,[this]{
    if (!runner) runner=new TestRunner(this);
    runner->show();
    runner->raise();
    runner->activateWindow();
  });
  header->addWidget(status = label("", "small"));
  header->addSpacing(8);
  header->addWidget(clock = label("", "clock"));

  auto tools = row(root);
  tools->addWidget(play = button("Pause","play"));
  play->setMinimumWidth(86);
  tools->addWidget(loop = button("Step loop","loop"));
  tools->addWidget(step = button("+ 1 ms","step"));
  tools->addWidget(speed = makeDropdown("speed"));
  speed->setMinimumWidth(85);
  for (double rate : {0.5,1.,2.,10.,100.}) speed->addItem(QString::number(rate)+"x",rate);
  speed->addItem("Max", 0.);
  speed->setCurrentIndex(1);
  speed->setAccessibleName("Simulation speed");
  tools->addWidget(advanceButton=button("Advance","advance"));
  auto menu=new QMenu(advanceButton);
  advanceButton->setMenu(menu);
  for (int minutes : {1,10,60}) {
    auto action=menu->addAction(minutes==60 ? "Simulate 1 hour" :
                                QString("Simulate %1 min").arg(minutes));
    action->setObjectName(QString("advance%1").arg(minutes));
    connect(action,&QAction::triggered,this,[this,minutes]{ advanceBy(Time(minutes)*60000000); });
  }
  menu->addSeparator();
  auto jump=menu->addAction("Clock only: 30 s before next watering");
  jump->setObjectName("nextWatering");
  menu->addSeparator();
  auto resetHistory=menu->addAction("Reset clock and watering history...");
  resetHistory->setObjectName("resetClockHistory");
  connect(resetHistory,&QAction::triggered,this,&Window::resetClockAndHistory);
  connect(menu,&QMenu::aboutToShow,this,[this,jump,resetHistory]{
    resetHistory->setEnabled(sim.canResetClockAndHistory());
    const auto& n=sim.network();
    const bool busy=n.manualBusy || n.testing || n.draining || n.calibrating;
    jump->setEnabled(!busy && sim.nextWateringUtc()>0);
    jump->setText(!n.weeklyEnabled ? "Enable weekly watering to jump" :
                  busy ? "Clock jump unavailable during operation" :
                  "Clock only: 30 s before next watering");
  });
  connect(jump,&QAction::triggered,this,[this]{jumpToWatering();});
  tools->addStretch();
  if (enableNetwork) {
    auto open = button("Network...","network");
    tools->addWidget(open);
    host = new NetworkHost(sim,this,8080,settingsDir);
    connect(open,&QPushButton::clicked,host,[this]{
      host->show();
      host->raise();
      host->activateWindow();
    });
  }
  tools->addWidget(reset = button("Reset ESP32","reset"));
  tools->addWidget(power = button("Power on","power"));
  power->setCheckable(true);
  power->setChecked(true);

  workspace = row(root);
  workspace->setSpacing(10);
  auto unit = section(workspace,"unit",12);
  auto top = row(unit);
  top->addWidget(label("PumpoMat","face"));
  top->addStretch();
  top->addWidget(pwm = label("", "pwm"));
  top->addWidget(led = label("", "led"));
  led->setFixedSize(16,16);
  unit->addWidget(lcd = new Lcd,1);
  auto pad = row(unit);
  const char* captions[] = {"[V]","[R]","[P]"};
  for (int i=0;i<3;++i) {
    pad->addWidget(keys[i] = button(captions[i],QString("key%1").arg(i)),1);
    connect(keys[i],&QPushButton::pressed,this,[this,i]{ mouse[i]=true; setKey(i); });
    connect(keys[i],&QPushButton::released,this,[this,i]{ mouse[i]=false; setKey(i); });
  }

  tabs = new QTabWidget;
  tabs->setObjectName("views");
  workspace->addWidget(tabs);
  auto page = [this](int index, const char* name) {
    auto frame = new QFrame(this);
    frame->setProperty("panel",true);
    frame->setObjectName(name);
    panes[index]=frame;
    auto layout = new QVBoxLayout(frame);
    layout->setContentsMargins(6,12,6,12);
    layout->setSpacing(7);
    return layout;
  };
  auto controls = page(0,"inputsPanel");
  auto hw = page(1,"hardwarePanel");
  hw->addWidget(label("Hardware","title"));
  auto powerTab = page(2,"powerPanel");
  buildPower(powerTab);
  auto tankPage = page(3,"waterPanel");
  tankPage->addWidget(label("Water simulation","title"));
  buildWater(tankPage);
  connect(power,&QPushButton::toggled,tankPage->parentWidget(),&QWidget::setEnabled);
  connect(power,&QPushButton::toggled,powerTab->parentWidget(),&QWidget::setEnabled);
  hw->addWidget(supplies = label("", "small"));
  auto grid = new QGridLayout;
  grid->setVerticalSpacing(4);
  hw->addLayout(grid,1);
  grid->addWidget(label("Signal","small"),0,0);
  const char* rows[] = {"Float contact","Filtered input","Command GPIO","Rearm GPIO",
                        "U15 permission","Output driver","Coil power","Relay / valve"};
  for (int j=0;j<8;++j) grid->addWidget(label(rows[j]),j+1,0);
  for (int i=0;i<2;++i) {
    grid->addWidget(label(i ? "Valve":"Pump","title"),0,i+1,Qt::AlignCenter);
    grid->setColumnStretch(i+1,1);
    for (int j=0;j<8;++j) {
      auto cell = states[i][j] = label("",QString("state%1_%2").arg(i).arg(j));
      cell->setAlignment(Qt::AlignCenter);
      grid->addWidget(cell,j+1,i+1);
    }
  }
  freeze = button("Freeze MCU","freeze");
  freeze->setCheckable(true);
  freeze->setToolTip("Hold firmware outputs while hardware and virtual time continue.");
  auto actions = row(hw);
  actions->addWidget(freeze,1);
  actions->addWidget(logic = button("Drop 3.3 V","logic"),1);
  connect(logic,&QPushButton::clicked,this,[this]{
    const bool powered = !sim.board().supply().logicEnabled;
    sim.setLogic(powered);
    clearDisplay();
    freeze->setChecked(false);
    for (auto b : {freeze,reset,loop}) b->setEnabled(powered);
    if (powered) sim.advance(0);
    refresh();
  });
  connect(freeze,&QPushButton::toggled,this,[this](bool frozen){
    sim.freeze(frozen);
    loop->setEnabled(!frozen);
    refresh();
  });
  auto inputsHeader=row(controls);
  inputsHeader->addWidget(label("Inputs","title"),1);
  const char* names[] = {"Low float","High float","Field link"};
  const char* pins[] = {"GPIO 34","GPIO 35","GPIO 36"};
  for (int i=0;i<3;++i) {
    auto line = row(controls);
    line->addWidget(label(names[i]),1);
    line->addWidget(label(pins[i],"small"));
    auto b = contacts[i] = button(i==2 ? "Connected" : "Closed",QString("contact%1").arg(i));
    b->setAccessibleName(names[i]);
    b->setMinimumWidth(96);
    b->setCheckable(true);
    b->setChecked(true);
    line->addWidget(b);
    connect(b,&QPushButton::toggled,this,[this,i,b](bool high){
      b->setText(i==2 ? (high ? "Connected":"Off") : (high ? "Closed":"Open"));
      sim.setInput(sensors[i],high);
      refresh();
    });
  }
  controls->addStretch();
  auto flow = row(controls);
  flow->addWidget(label("Flow meters","title"));
  flow->addStretch();
  auto rollover = label("PCNT  /  30,000","small");
  rollover->setToolTip("Raw pulse counters reset to zero at 30,000. The TFT shows accumulated pulses.");
  flow->addWidget(rollover);
  for (int i=0;i<2;++i) {
    auto line = row(controls);
    line->addWidget(label(i ? "Outlet":"Inlet"),1);
    line->addWidget(counts[i] = label("0","count"));
    counts[i]->setMinimumWidth(54);
    auto amount = new QSpinBox;
    amount->setObjectName(QString("pulses%1").arg(i));
    amount->setRange(1,30000);
    amount->setToolTip("Number of pulses to inject");
    amount->setButtonSymbols(QAbstractSpinBox::NoButtons);
    amount->setValue(10);
    amount->setAccessibleName(i ? "Outlet pulse count":"Inlet pulse count");
    line->addWidget(amount);
    auto send = sendPulses[i] = button("Send",QString("send%1").arg(i));
    line->addWidget(send);

    connect(send,&QPushButton::clicked,this,[this,i,amount]{
      sim.pulse(channels[i],amount->value());
      refresh();
    });
  }
  controls->addStretch();
  buildFaults(controls);

  auto logHeader = row(root);
  logHeader->addWidget(label("Event log","title"));
  logHeader->addWidget(label("  SERIAL  /  GPIO  /  PULSES","small"));
  logHeader->addStretch();
  auto logLed = new QCheckBox("Log LED");
  logLed->setObjectName("logLed");
  logHeader->addWidget(logLed);
  connect(logLed,&QCheckBox::toggled,this,[this](bool enabled){ sim.logLed(enabled); });
  auto clear = button("Clear","clear");
  logHeader->addWidget(clear);
  trace = new QPlainTextEdit;
  trace->setObjectName("trace");
  trace->setReadOnly(true);
  trace->setMaximumBlockCount(2000);
  trace->setMinimumHeight(72);
  trace->setLineWrapMode(QPlainTextEdit::NoWrap);
  trace->setMaximumHeight(142);
  root->setStretch(2,4);
  root->addWidget(trace,1);
  connect(clear,&QPushButton::clicked,trace,&QPlainTextEdit::clear);
  connect(power,&QPushButton::toggled,this,[this]{ restart(); });
  connect(reset,&QPushButton::clicked,this,[this]{ restart(true); });
  connect(play,&QPushButton::clicked,this,[this]{ setRunning(!timer.isActive()); });
  connect(step,&QPushButton::clicked,this,[this]{ setRunning(false); sim.advance(1000); refresh(); });
  connect(loop,&QPushButton::clicked,this,[this]{ setRunning(false); sim.stepLoop(); refresh(); });
  connect(speed,&QComboBox::currentIndexChanged,this,[this]{ setRunning(timer.isActive()); });
  timer.setTimerType(Qt::PreciseTimer);
  connect(&timer,&QTimer::timeout,this,[this]{ advance(); refresh(); });
  qApp->installEventFilter(this);
  const auto available = screen()->availableGeometry();
  resize(qMin(1920,available.width()-24),qMin(980,available.height()-60));
  arrangePanels();
  const auto path=QDir(settingsDir).filePath("firmware.ini");
  sim.useStatsFiles(std::make_unique<StatsFiles>(settingsDir));
  QSettings stored(path,QSettings::IniFormat);
  AlertSnapshot history;
  const auto bytes=stored.value("alerts/history1").toByteArray();
  if (bytes.size()==sizeof(history)) std::memcpy(&history,bytes.constData(),sizeof(history));
  sim.configureAlerts(history,[path](const AlertSnapshot& snapshot){
    QSettings settings(path,QSettings::IniFormat);
    settings.setValue("alerts/history1",QByteArray(reinterpret_cast<const char*>(&snapshot),sizeof(snapshot)));
    settings.sync();
    return settings.status()==QSettings::NoError;
  });
  MeterRecord initial;
  if (stored.value("et0/version").toString()=="1") {
    // Check the full values before narrowing to the ESP32 field widths.
    bool modeOk=false, factorOk=false, maximumOk=false;
    const auto mode=stored.value("et0/mode").toString().toUInt(&modeOk);
    const auto factor=stored.value("et0/factorPercent").toString().toUInt(&factorOk);
    const auto maximum=stored.value("et0/maximum10").toString().toUInt(&maximumOk);
    if (modeOk && factorOk && maximumOk && mode<=1 && factor<=UINT8_MAX && maximum<=UINT16_MAX) {
      auto& policy=initial.et0;
      policy.mode=static_cast<pumpomat::Et0Policy::Mode>(mode);
      policy.factorPercent=uint8_t(factor);
      policy.maximum10=uint16_t(maximum);
      if (!policy.valid()) policy=pumpomat::Et0Policy{};
    }
  }
  if (stored.contains("weather/enabled")) {
    auto& w=initial.weather;
    bool ok=true;
    auto read=[&](const char* key) {
      bool parsed=false;
      const auto value=stored.value(key).toInt(&parsed);
      ok=ok && parsed;
      return value;
    };
    w.enabled=read("weather/enabled");
    w.hours=read("weather/hours");
    w.minimumPop=read("weather/minimumPop");
    w.latitude=read("weather/latitudeE6");
    w.longitude=read("weather/longitudeE6");
    w.zoneMode=stored.value("weather/zoneMode",0).toUInt();
    const auto zone=stored.value("weather/zone").toByteArray();
    qstrncpy(w.zone,zone.constData(),sizeof(w.zone));
    if (!w.enabled && w.automatic()) w.manual(); // Web 10.2 compatibility
    if (!ok || !w.valid()) w=pumpomat::WeatherSettings{};
  }
  initial.word=stored.value("meters").toULongLong();
  initial.protection.rainMinutes=stored.value("protection/rainMinutes",initial.protection.rainMinutes).toUInt();
  initial.protection.offLitres=stored.value("protection/offLitres",initial.protection.offLitres).toUInt();
  initial.timeoutFactor=stored.value("tank/timeoutFactor",initial.timeoutFactor).toUInt();
  initial.usableMl=stored.value("tank/activeMl",initial.usableMl).toUInt();
  initial.lastCalibration.outletPpl=stored.value("tank/lastOutletPpl").toUInt();
  initial.lastCalibration.usedPreset=stored.value("tank/lastUsedPreset").toUInt();
  initial.tank.usableMl=stored.value("tank/usableMl").toULongLong();
  initial.tank.fillMs=stored.value("tank/fillMs").toUInt();
  initial.tank.drainMs=stored.value("tank/drainMs").toUInt();
  initial.timing.fill=stored.value("tank/fillMsPerL").toUInt();
  initial.timing.drain=stored.value("tank/drainMsPerL").toUInt();
  const bool dated=stored.value("rain/version").toUInt()==2;
  auto& policy=initial.rain.policy;
  policy.collectArea10=stored.value("rain/collectArea10",policy.collectArea10).toUInt();
  policy.waterArea10=stored.value("rain/waterArea10",policy.waterArea10).toUInt();
  if (dated) {
    policy.retentionPermille=stored.value("rain/retentionPermille",policy.retentionPermille).toUInt();
    policy.memoryDays=stored.value("rain/memoryDays",policy.memoryDays).toUInt();
    policy.minimum10=stored.value("rain/minimum10",policy.minimum10).toUInt();
    policy.cap10=stored.value("rain/cap10",policy.cap10).toUInt();
    initial.rain.creditNm=stored.value("rain/creditNm").toULongLong();
    initial.rain.utc=stored.value("rain/utc").toLongLong();
    initial.creditDay=stored.value("rain/creditDay").toUInt();
    initial.debtUl=stored.value("rain/debtUl").toULongLong();
    initial.savedMl=stored.value("last/savedMl").toUInt();
    for (unsigned i=0;i<pumpomat::DatedRainCredit::maxDays;++i)
      initial.credits[i]=stored.value(QString("rain/bucket%1").arg(i)).toUInt();
  }
  initial.timedWeeklyApproved=stored.value("weekly/timedApproved",0).toUInt();
  initial.weekly.enabled=stored.value("weekly/enabled",initial.weekly.enabled).toUInt();
  initial.weekly.depth=stored.value("weekly/depth",initial.weekly.depth).toUInt();
  initial.weekly.target=stored.value("weekly/target",initial.weekly.target).toUInt();
  initial.weekly.days=stored.value("weekly/days",initial.weekly.days).toUInt();
  initial.weekly.minute=stored.value("weekly/minute",initial.weekly.minute).toUInt();
  initial.weekly.rain=stored.value("weekly/rain",initial.weekly.rain).toUInt();
  initial.otaPolicy=stored.value("firmware/otaPolicy",0).toUInt();
  initial.manualLitres=stored.value("watering/manualLitres",initial.manualLitres).toUInt();
  initial.runLimit=stored.value("watering/runLimit",stored.value("weekly/limit",initial.runLimit)).toUInt();
  initial.screen.brightness=stored.value("screen/brightness",initial.screen.brightness).toUInt();
  initial.screen.minutes=stored.value("screen/timeoutMinutes",initial.screen.minutes).toUInt();
  initial.stats.sequence=stored.value("last/sequence",0).toUInt();
  initial.stats.finishedDay=stored.value("last/finishedDay",0).toUInt();
  initial.stats.timed=stored.value("last/timed",0).toUInt();
  initial.delivery.firstDay=stored.value("last/firstDay").toUInt();
  initial.delivery.firstMl=stored.value("last/firstMl").toUInt();
  initial.delivery.firstTapMl=stored.value("last/firstTapMl").toUInt();
  initial.delivery.tapMl=stored.value("last/tapMl").toUInt();
  initial.delivery.debtUm=stored.value("last/debtUm").toUInt();
  initial.delivery.flags=stored.value("last/flags").toUInt();
  initial.delivery.tapTimed=stored.value("last/tapTimed").toUInt();
  initial.last.area10=stored.value("last/area10",0).toUInt();
  initial.last.day=stored.value("last/day",initial.last.day).toUInt();
  initial.last.minute=stored.value("last/minute",initial.last.minute).toUInt();
  initial.last.nominal=stored.value("last/nominal",initial.last.nominal).toUInt();
  initial.last.deducted=stored.value("last/deducted",initial.last.deducted).toUInt();
  initial.last.deliveredMl=stored.value("last/deliveredMl",initial.last.deliveredMl).toUInt();
  initial.last.outcome=stored.value("last/outcome",initial.last.outcome).toUInt();
  if (!dated) initial.restartWatering();
  sim.configureMeters(initial,[path](const MeterRecord& record){
    QSettings settings(path,QSettings::IniFormat);
    settings.setValue("meters",record.word);
    settings.setValue("et0/version",1);
    settings.setValue("et0/mode",unsigned(record.et0.mode));
    settings.setValue("et0/factorPercent",unsigned(record.et0.factorPercent));
    settings.setValue("et0/maximum10",unsigned(record.et0.maximum10));
    settings.setValue("weather/zoneMode",record.weather.zoneMode);
    settings.setValue("weather/zone",QString::fromLatin1(record.weather.zone));
    settings.setValue("weather/enabled",record.weather.enabled);
    settings.setValue("weather/hours",record.weather.hours);
    settings.setValue("weather/minimumPop",record.weather.minimumPop);
    settings.setValue("weather/latitudeE6",record.weather.latitude);
    settings.setValue("weather/longitudeE6",record.weather.longitude);
    settings.setValue("protection/rainMinutes",record.protection.rainMinutes);
    settings.setValue("protection/offLitres",record.protection.offLitres);
    settings.setValue("tank/timeoutFactor",record.timeoutFactor);
    settings.setValue("tank/activeMl",record.usableMl);
    settings.setValue("tank/lastOutletPpl",record.lastCalibration.outletPpl);
    settings.setValue("tank/lastUsedPreset",record.lastCalibration.usedPreset);
    settings.setValue("tank/usableMl",record.tank.usableMl);
    settings.setValue("tank/fillMs",record.tank.fillMs);
    settings.setValue("tank/drainMs",record.tank.drainMs);
    settings.setValue("tank/fillMsPerL",record.timing.fill);
    settings.setValue("tank/drainMsPerL",record.timing.drain);
    settings.setValue("rain/collectArea10",record.rain.policy.collectArea10);
    settings.setValue("rain/waterArea10",record.rain.policy.waterArea10);
    settings.setValue("rain/version",2);
    settings.setValue("rain/retentionPermille",record.rain.policy.retentionPermille);
    settings.setValue("rain/memoryDays",record.rain.policy.memoryDays);
    settings.setValue("rain/minimum10",record.rain.policy.minimum10);
    settings.setValue("rain/creditDay",record.creditDay);
    settings.setValue("rain/debtUl",record.debtUl);
    settings.setValue("last/savedMl",record.savedMl);
    for (unsigned i=0;i<pumpomat::DatedRainCredit::maxDays;++i)
      settings.setValue(QString("rain/bucket%1").arg(i),record.credits[i]);
    settings.setValue("rain/cap10",record.rain.policy.cap10);
    settings.setValue("rain/creditNm",record.rain.creditNm);
    settings.setValue("rain/utc",record.rain.utc);
    settings.setValue("weekly/timedApproved",record.timedWeeklyApproved);
    settings.setValue("weekly/enabled",record.weekly.enabled);
    settings.setValue("weekly/depth",record.weekly.depth);
    settings.setValue("weekly/target",record.weekly.target);
    settings.setValue("weekly/days",record.weekly.days);
    settings.setValue("weekly/minute",record.weekly.minute);
    settings.setValue("weekly/rain",record.weekly.rain);
    settings.setValue("watering/runLimit",record.runLimit);
    settings.setValue("firmware/otaPolicy",record.otaPolicy);
    settings.setValue("watering/manualLitres",record.manualLitres);
    settings.setValue("screen/brightness",record.screen.brightness);
    settings.setValue("screen/timeoutMinutes",record.screen.minutes);
    settings.setValue("last/sequence",record.stats.sequence);
    settings.setValue("last/finishedDay",record.stats.finishedDay);
    settings.setValue("last/timed",record.stats.timed);
    settings.setValue("last/firstDay",record.delivery.firstDay);
    settings.setValue("last/firstMl",record.delivery.firstMl);
    settings.setValue("last/firstTapMl",record.delivery.firstTapMl);
    settings.setValue("last/tapMl",record.delivery.tapMl);
    settings.setValue("last/debtUm",record.delivery.debtUm);
    settings.setValue("last/flags",record.delivery.flags);
    settings.setValue("last/tapTimed",record.delivery.tapTimed);
    settings.setValue("last/area10",record.last.area10);
    settings.setValue("last/day",record.last.day);
    settings.setValue("last/minute",record.last.minute);
    settings.setValue("last/nominal",record.last.nominal);
    settings.setValue("last/deducted",record.last.deducted);
    settings.setValue("last/deliveredMl",record.last.deliveredMl);
    settings.setValue("last/outcome",record.last.outcome);
    settings.sync();
    return settings.status()==QSettings::NoError;
  });
  restart();
  restoreTank(settingsDir);
  restoreForecast(settingsDir);
}

void Window::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  arrangePanels();
}

void Window::arrangePanels() {
  // Reuse the same widgets so resize never changes hardware or simulation state.
  const int wanted = width() >= 1720 ? 5 : width() >= 1256 ? 4 : 2;
  if (wanted == columns) return;
  columns = wanted;
  auto selected = tabs->currentWidget();
  while (tabs->count()) tabs->removeTab(0);
  for (auto pane : panes) workspace->removeWidget(pane);
  tabs->setVisible(columns < 5);
  auto place = [this](int index, const char* name, bool tab, int stretch) {
    if (tab) tabs->addTab(panes[index],name);
    else {
      workspace->addWidget(panes[index],stretch);
      panes[index]->show();
    }
  };
  place(0,"Inputs",columns<5,29);
  place(1,"Hardware",columns==2,29);
  place(2,"Power",columns<5,34);
  place(3,"Water",columns==2,36);
  if (tabs->indexOf(selected)>=0) tabs->setCurrentWidget(selected);
  workspace->setStretch(0,columns==2 ? 6 : 42);
  workspace->setStretch(1,columns==2 ? 5 : 29);
}

Window::~Window() { qApp->removeEventFilter(this); sim.flushAlerts(); }

void Window::clearDisplay() {
  panel.labels.clear();
  for (int i=0;i<3;++i) keys[i]->setText(QString("[%1]").arg(QChar("VRP"[i])));
  panel.screen.setFont(nullptr);
  panel.screen.setCursor(0,0);
  panel.screen.fillScreen(0);
  panel.pixels.fill(0);
  ++panel.revision;
}

void Window::restart(bool mcuOnly) {
  const bool on = power->isChecked();
  power->setText(on ? "Power on":"Power off");
  for (auto b : {play,step,loop,reset}) b->setEnabled(on);
  speed->setEnabled(on);
  advanceButton->setEnabled(on);
  logic->setEnabled(on);
  freeze->setEnabled(on);
  const QSignalBlocker blocker(freeze);
  freeze->setChecked(false);
  if (mcuOnly) sim.resetMcu();
  else {
    const auto faults = sim.board().faults();
    const auto supply = sim.board().supply();
    const auto limits = sim.board().thresholds();
    sim.reset();
    sim.configurePower(limits);
    sim.setFaults(faults);
    sim.setLogic(on);
    sim.setUsb(supply.usb);
    // A master power cycle starts below the restart thresholds.
    if (on && !supply.logicEnabled) sim.setVoltage(0);
    sim.setVoltage(supply.inputMv);
    trace->clear();
  }
  clearDisplay();
  for (int i=0;i<3;++i) {
    if (!sim.water() || i==2) sim.setInput(sensors[i],contacts[i]->isChecked());
    sim.setInput(buttons[i],!(mouse[i] || keyboard[i]));
  }
  if (!mcuOnly && on && waterMode->isChecked()) {
    sim.startWater(waterConfig);
    sim.setRain(rain->value());
  }
  if (host) host->updateClock();
  else sim.setClock(QDateTime::currentSecsSinceEpoch(),true);
  if (on) sim.advance(0);
  setRunning(on);
}

void Window::setRunning(bool run) {
  remaining=0;
  timer.stop();
  sim.pause();
  if (run) {
    double rate = speed->currentData().toDouble();
    sim.play(rate ? rate : 1);
    wall.start();
    timer.start(rate ? 16 : 0);
  }
  play->setText(run ? "Pause":"Run");
  refresh();
}

void Window::advanceBy(Time duration) {
  // Run the real loop and physics in short chunks. Pause can interrupt a long step.
  setRunning(false);
  if (host) host->followSimulation();
  remaining=duration;
  sim.play();
  play->setText("Pause");
  timer.start(0);
}

void Window::resetClockAndHistory() {
  if (!sim.canResetClockAndHistory()) return;
  const bool running=timer.isActive();
  const auto left=remaining;
  setRunning(false);
  QMessageBox confirm(QMessageBox::Question,"Reset simulation",
    "Reset the simulation clock and clear watering history?",QMessageBox::Yes|QMessageBox::Cancel,this);
  confirm.setProperty("settings",true);
  confirm.setInformativeText("The clock will return to Windows time and the simulator will stay paused. "
    "Previously watered dates can run again. Settings, rain credit and tank contents will stay unchanged.");
  confirm.setDefaultButton(QMessageBox::Cancel);
  if (confirm.exec()!=QMessageBox::Yes) {
    if (left) advanceBy(left);
    else setRunning(running);
    return;
  }
  const auto utc=QDateTime::currentSecsSinceEpoch();
  if (!sim.resetClockAndHistory(utc)) {
    QMessageBox::warning(this,"Reset failed","Check that the controller is idle and firmware.ini is writable.");
    return;
  }
  if (host) host->resetClock(utc);
  refresh();
}

void Window::jumpToWatering() {
  const auto& n=sim.network();
  if (n.manualBusy || n.testing || n.draining || n.calibrating) return;
  const auto next=sim.nextWateringUtc();
  if (!next) return;
  setRunning(false);
  const auto utc=std::max(n.utc,next-30);
  if (host) host->setClock(utc,true);
  else sim.setClock(utc,true);
  // Let firmware repaint the new local date without advancing the skipped hours.
  sim.advance(10000);
  refresh();
}

void Window::advance() {
  if (!timer.isActive()) return;
  if (remaining) {
    const auto chunk=qMin<Time>(remaining,5000000);
    sim.advance(chunk);
    remaining-=chunk;
    if (!remaining) setRunning(false);
  } else if (speed->currentData().toDouble()==0) sim.advance(100000);
  else {
    auto elapsed = wall.nsecsElapsed()/1000;
    wall.restart();
    sim.tick(qMin<qint64>(elapsed,100000));
  }
}

void Window::setKey(int i) {
  bool down = mouse[i] || keyboard[i];
  keys[i]->setDown(down);
  sim.setInput(buttons[i],!down);
  refresh();
}

bool Window::eventFilter(QObject* watched, QEvent* event) {
  if (watched==this && event->type()==QEvent::WindowDeactivate) {
    for (int i=0;i<3;++i) {
      keyboard[i]=mouse[i]=false;
      setKey(i);
    }
  }
  if (event->type()!=QEvent::KeyPress && event->type()!=QEvent::KeyRelease) return false;
  auto key = static_cast<QKeyEvent*>(event);
  if (!isActiveWindow() || (event->type()==QEvent::KeyPress &&
      (key->modifiers() & (Qt::AltModifier|Qt::ControlModifier)))) return false;
  for (int i=0;i<3;++i) {
    if (key->key()!=shortcuts[i]) continue;
    if (!key->isAutoRepeat()) {
      keyboard[i] = event->type()==QEvent::KeyPress;
      setKey(i);
    }
    return true;
  }
  return false;
}

void Window::refresh() {
  // Commit panel actions before a subsequent close or MCU reset can drop the request.
  if (host && sim.wifiUi.pending!=pumpomat::WifiAction::None) host->updateClock();
  bool on = power->isChecked();
  refreshPower();
  refreshWater();
  status->setText(!on ? "OFFLINE" : remaining ? QString("ADVANCING  %1 s left").arg((remaining+999999)/1000000) :
                  timer.isActive() ? "RUNNING" : "PAUSED");
  const auto& n=sim.network();
  const auto local=QDateTime::fromSecsSinceEpoch(n.utc+60*n.offsetMinutes(),Qt::UTC);
  clock->setText((on && n.utc ? local.toString("ddd HH:mm:ss") + "   /   " : QString()) + timestamp(sim.now()));
  const int brightness = 100 - (sim.backlight().highTicks*100+Backlight::resolution/2)/Backlight::resolution;
  pwm->setText(QString("Backlight  %1%  ").arg(brightness));
  bool lit = sim.output(Output::Led);
  if (!indicatorsInitialized || lit!=previousLed) {
    led->setStyleSheet(QString("border-radius:8px; border:2px solid #142732; background:%1;")
                       .arg(lit ? "#65ff99":"#536773"));
    led->setToolTip(lit ? "GPIO16 high":"GPIO16 low");
    previousLed = lit;
  }
  if (displayed != panel.revision || lcd->brightness != brightness) {
    if (panel.labels.size()==3)
      for (int i=0;i<3;++i) keys[i]->setText((brightness ? panel.labels[i] : QString("Wake"))+" ["+QChar("VRP"[i])+"]");
    lcd->pixels = panel.pixels;
    lcd->brightness = brightness;
    lcd->update();
    displayed = panel.revision;
  }
  for (int i=0;i<2;++i) {
    counts[i]->setText(QString::number(sim.count(channels[i])));
  }
  const auto& board = sim.board();
  supplies->setText(QString("3.3 V  %1      /      FIELD  %2      /      MCU  %3")
      .arg(board.logicOk() ? "OK":"OFF",board.fieldOk() ? "OK":"OFF",
           !board.logicOk() ? "OFF" : sim.frozen() ? "FROZEN" : "READY"));
  logic->setText(board.supply().logicEnabled ? "Drop 3.3 V" : "Restore 3.3 V");
  freeze->setText(sim.frozen() ? "Resume MCU" : "Freeze MCU");
  for (int i=0;i<2;++i) {
    const auto& c = board.circuit(i ? Channel::Valve : Channel::Pump);
    const bool values[] = {c.contact,c.sensed,c.command,c.rearm,c.armed,c.driver,c.coil,c.engaged};
    const char* high[] = {"Closed","High","High","High","Armed","On","On",i ? "Open":"Closed"};
    const char* low[] = {"Open","Low","Low","Low","Disarmed","Off","Off",i ? "Closed":"Open"};
    for (int j=0;j<8;++j) {
      auto cell = states[i][j];
      const auto text = values[j] ? high[j] : low[j];
      if (cell->text() == text) continue;
      cell->setText(text);
      cell->setStyleSheet(QString("padding:3px; border-radius:5px; font-weight:600; background:%1; color:%2;")
        .arg(values[j] ? "#c1f5e4":"#edf2f5",values[j] ? "#006854":"#516977"));
    }
  }
  indicatorsInitialized = true;
  QStringList lines;
  for (const auto& e : sim.events()) {
    // The live PCNT values already show individual meter edges.
    if (sim.water() && (e.source=="pcnt-in" || e.source=="pcnt-out")) continue;
    lines << timestamp(e.us)+"    "+QString::fromStdString(e.source).leftJustified(14)
      +QString::fromStdString(e.value).trimmed();
  }
  if (!lines.isEmpty()) trace->appendPlainText(lines.join('\n'));
  sim.clearEvents();
}
