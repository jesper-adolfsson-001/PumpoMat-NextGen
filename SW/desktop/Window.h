#pragma once
#include "Panel.h"
#include "Runtime.h"
#include <QWidget>
#include <QElapsedTimer>
#include <QTimer>

class NetworkHost;
class TestRunner;
class QLabel;
class QPushButton;
class QComboBox;
class QPlainTextEdit;
class Lcd;
class TankGauge;
class QVBoxLayout;
class QHBoxLayout;
class QTabWidget;
class QDoubleSpinBox;
class QCheckBox;
class QSlider;

class Window final : public QWidget {
 public:
  explicit Window(const QString& settingsDir, bool enableNetwork = false,const QString& otaDir = {});
  ~Window() override;
  const sil::Runtime& runtime() const { return sim; }
  const QImage& frame() const { return panel.pixels; }
 private:
  QDialog* forecastDialog=nullptr;
  void openForecast();
  QString forecastPath;
  QTimer forecastTimer;
  void restoreForecast(const QString& settingsDir);
  void startForecastClient();
  bool saveForecastSource(bool live,int connection);
  QHBoxLayout* workspace;
  QTabWidget* tabs;
  QWidget* panes[4];
  int columns = 0;
  void resizeEvent(QResizeEvent* event) override;
  void arrangePanels();
  Panel panel;
  sil::Runtime sim{&panel};
  QTimer timer;
  QElapsedTimer wall;
  Lcd* lcd;
  QLabel *clock, *led, *pwm, *status, *counts[2];
  QPushButton *power, *play, *keys[3], *contacts[3], *step, *loop, *reset;
  QLabel* states[2][8];
  QLabel* supplies;
  QPushButton *freeze, *logic;
  QComboBox* speed;
  NetworkHost* host=nullptr;
  TestRunner* runner=nullptr;
  QPushButton* advanceButton;
  sil::Time remaining=0;
  void advanceBy(sil::Time duration);
  void jumpToWatering();
  void resetClockAndHistory();
  QDoubleSpinBox* voltage;
  QSlider* slider;
  QCheckBox* usb;
  QLabel *readings[6], *sourceInfo;
  sil::WaterConfig waterConfig;
  QString defaultTankPath, tankError;
  void restoreTank(const QString& settingsDir);
  void saveTankDefaults();
  QPushButton* clearFaults;
  void buildFaults(QVBoxLayout* controls);
  void applyFaults(const sil::SensorFaults& faults);
  QPushButton *waterMode, *sendPulses[2];
  TankGauge* gauge;
  QDoubleSpinBox* rain;
  QLabel *waterStatus, *waterValues[6];
  QWidget* weather;
  void buildWater(QVBoxLayout* page);
  void editWater();
  void refreshWater();
  void buildPower(QVBoxLayout* page);
  void editThresholds();
  void refreshPower();
  QPlainTextEdit* trace;
  bool keyboard[3]{}, mouse[3]{};
  uint64_t displayed = 0;
  bool indicatorsInitialized = false;
  bool previousLed = false;
  void refresh();
  void clearDisplay();
  void restart(bool mcuOnly = false);
  void setRunning(bool run);
  void setKey(int index);
  void advance();
  bool eventFilter(QObject* watched, QEvent* event) override;
};
