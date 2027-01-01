#pragma once
#include <PumpoMat.h>
#include <ForecastRefresh.h>
#include <Adafruit_ST7735.h>

class Esp32Hal final : public pumpomat::Hal, private pumpomat::Display {
 public:
  pumpomat::ForecastRefresh forecast;
  pumpomat::ForecastUi* forecastUi() override { return &forecast.ui; }
  pumpomat::WifiUi wifi;
  pumpomat::WifiUi* wifiUi() override { return &wifi; }
  void begin() override;
  bool inhibited=false,settingsReadable=false;
  bool safeOutputs();
  void recovery();
  pumpomat::StatsStorage* statsStorage() override;
  void loadAlerts(pumpomat::AlertSnapshot& data) override;
  bool saveAlerts(const pumpomat::AlertSnapshot& data) override;
  pumpomat::MeterRecord meterSettings() override;
  bool saveMeterSettings(const pumpomat::MeterRecord& record) override;
  pumpomat::Display& display() override { return *this; }
  uint32_t millis() override { return ::millis(); }
  void delayMs(uint32_t ms) override { delay(ms); }
  void delayUs(uint32_t us) override { delayMicroseconds(us); }
  bool read(pumpomat::Input input) override;
  void write(pumpomat::Output output, bool high) override;
  int16_t count(pumpomat::Meter meter) override;
  void startBacklight(int percent) override;
  void setBacklight(int percent) override;
  void log(const char* message) override { Serial.print(message); }

 private:
  Adafruit_ST7735 tft{&SPI, 21, 22, 27};  // CS, DC, RESET
  GFXcanvas16 frame{160, 128};
  Adafruit_GFX& screen = frame.getBuffer() ? static_cast<Adafruit_GFX&>(frame)
                                          : static_cast<Adafruit_GFX&>(tft);
  bool buffered() const override { return frame.getBuffer() != nullptr; }
  void present(int x, int y, int width, int height) override;
  void introFont(bool enabled) override;
  void compactFont(bool enabled) override;
  void fillScreen(uint16_t color) override {
    screen.fillScreen(color);
  }
  void drawPixel(int x, int y, uint16_t color) override {
    screen.drawPixel(x, y, color);
  }
  void drawFastVLine(int x, int y, int height, uint16_t color) override {
    screen.drawFastVLine(x, y, height, color);
  }
  void drawFastHLine(int x, int y, int width, uint16_t color) override {
    screen.drawFastHLine(x, y, width, color);
  }
  void drawLine(int x, int y, int x2, int y2, uint16_t color) override {
    screen.drawLine(x, y, x2, y2, color);
  }
  void fillRect(int x, int y, int w, int h, uint16_t color) override {
    screen.fillRect(x, y, w, h, color);
  }
  void drawRoundRect(int x, int y, int w, int h, int r, uint16_t color) override {
    screen.drawRoundRect(x, y, w, h, r, color);
  }
  void fillRoundRect(int x, int y, int w, int h, int r, uint16_t color) override {
    screen.fillRoundRect(x, y, w, h, r, color);
  }
  void fillTriangle(int x, int y, int x2, int y2, int x3, int y3, uint16_t color) override {
    screen.fillTriangle(x, y, x2, y2, x3, y3, color);
  }
  void fillCircle(int x, int y, int r, uint16_t color) override {
    screen.fillCircle(x, y, r, color);
  }
  void setTextColor(uint16_t foreground, uint16_t background) override {
    screen.setTextColor(foreground, background);
  }
  void setCursor(int x, int y) override {
    screen.setCursor(x, y);
  }
  void print(const char* text) override {
    screen.print(text);
  }
};
