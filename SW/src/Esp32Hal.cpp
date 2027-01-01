#include "Esp32Hal.h"
#include <soc/gpio_struct.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <driver/gpio.h>
#include <driver/pcnt.h>
#include <Preferences.h>
#include <nvs.h>
#include "Alerts.h"

void Esp32Hal::loadAlerts(pumpomat::AlertSnapshot& data) {
  Preferences store;
  if (!store.begin("pumpomat",true) || !store.isKey("alerts1")) return;
  if (store.getBytes("alerts1",&data,sizeof(data))!=sizeof(data)) data={};
}

bool Esp32Hal::saveAlerts(const pumpomat::AlertSnapshot& data) {
  Preferences store;
  return store.begin("pumpomat",false) && store.putBytes("alerts1",&data,sizeof(data))==sizeof(data);
}

pumpomat::MeterRecord Esp32Hal::meterSettings() {
  Preferences store;
  pumpomat::MeterRecord record;
  if (!store.begin("pumpomat",true)) {
    nvs_handle_t handle;
    const auto rc=nvs_open("pumpomat",NVS_READONLY,&handle);
    if (rc==ESP_OK) nvs_close(handle);
    settingsReadable=rc==ESP_ERR_NVS_NOT_FOUND;
    return record;
  }
  settingsReadable=true;
  if (store.isKey("meters22")) {
    if (store.getBytes("meters22",&record,sizeof(record))!=sizeof(record)) { settingsReadable=false; return {}; }
    return record;
  }
  if (store.isKey("meters21")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,otaPolicy);
    if (store.getBytes("meters21",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
    return record;
  }
  if (store.isKey("meters20")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,et0);
    if (store.getBytes("meters20",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
    return record;
  }
  if (store.isKey("meters19")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,weather)+offsetof(pumpomat::WeatherSettings,zoneMode);
    static_assert(oldSize==300,"Unexpected meters19 layout");
    unsigned char previous[304];
    if (store.getBytes("meters19",previous,sizeof(previous))!=sizeof(previous)) { settingsReadable=false; return {}; }
    memcpy(&record,previous,oldSize);
    return record;
  }
  if (store.isKey("meters18")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,weather);
    static_assert(oldSize==280,"Unexpected meters18 layout");
    if (store.getBytes("meters18",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
    return record;
  }
  if (store.isKey("meters17")) {
    if (store.getBytes("meters17",&record,256)!=256) { settingsReadable=false; return {}; }
    record.delivery={}; // Ignore trailing padding in meters17.
    return record;
  }
  if (store.isKey("meters16")) {
    static_assert(offsetof(pumpomat::MeterRecord,debtUl)==184,"Unexpected meters16 layout");
    if (store.getBytes("meters16",&record,184)!=184) { settingsReadable=false; return {}; }
  } else if (store.isKey("meters15")) {
    static_assert(offsetof(pumpomat::MeterRecord,manualLitres)==176,"Unexpected meters15 layout");
    if (store.getBytes("meters15",&record,176)!=176) { settingsReadable=false; return {}; }
  } else if (store.isKey("meters14")) {
    static_assert(offsetof(pumpomat::MeterRecord,stats)==164,"Unexpected meters14 layout");
    if (store.getBytes("meters14",&record,168)!=168) { settingsReadable=false; return {}; }
    record.stats={}; // Ignore the old record's trailing padding.
  } else if (store.isKey("meters13")) {
    // Ignore four bytes of trailing padding from the previous layout.
    static_assert(offsetof(pumpomat::MeterRecord,protection)==156,"Unexpected meters13 layout");
    if (store.getBytes("meters13",&record,160)!=160) { settingsReadable=false; return {}; }
    record.protection={};
  } else if (store.isKey("meters12") || store.isKey("meters11")) {
    const bool old=!store.isKey("meters12");
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,timedWeeklyApproved);
    static_assert(oldSize==152,"Unexpected meters12 layout");
    if (store.getBytes(old ? "meters11" : "meters12",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
    // The timeout factor occupies trailing padding in meters11.
    if (old) record.timeoutFactor=pumpomat::TimeoutFactor::initial;
  } else if (store.isKey("meters10")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,usableMl);
    static_assert(oldSize==136,"Unexpected meters10 layout");
    if (store.getBytes("meters10",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
  } else if (store.isKey("meters9")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,screen);
    static_assert(oldSize==128,"Unexpected meters9 layout");
    if (store.getBytes("meters9",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
    record.last.area10=record.rain.policy.waterArea10; // Former trailing padding.
  } else if (store.isKey("meters8")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,weekly);
    static_assert(oldSize==72,"Unexpected meters8 layout");
    if (store.getBytes("meters8",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
  } else if (store.isKey("meters7")) {
    struct Legacy {
      uint64_t word;
      pumpomat::TankCalibration tank;
      pumpomat::FlowTiming timing;
      uint64_t creditUl;
      int64_t utc;
      uint32_t oldSettings[4];
    } old;
    static_assert(sizeof(Legacy)==64,"Unexpected meters7 layout");
    if (store.getBytes("meters7",&old,sizeof(old))!=sizeof(old)) { settingsReadable=false; return {}; }
    record.word=old.word;
    record.tank=old.tank;
    record.timing=old.timing;
  } else if (store.isKey("meters6")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,rain);
    static_assert(oldSize==32,"Unexpected meters6 layout");
    if (store.getBytes("meters6",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
  } else if (store.isKey("meters5")) {
    constexpr size_t oldSize=offsetof(pumpomat::MeterRecord,timing);
    static_assert(oldSize==24,"Unexpected meters5 layout");
    if (store.getBytes("meters5",&record,oldSize)!=oldSize) { settingsReadable=false; return {}; }
  } else {
    record.word=store.isKey("meters4") ? store.getULong64("meters4",0) : store.getUInt("meters",0);
  }
  record.restartWatering();
  return record;
}
bool Esp32Hal::saveMeterSettings(const pumpomat::MeterRecord& record) {
  Preferences store;
  return store.begin("pumpomat",false) && store.putBytes("meters22",&record,sizeof(record))==sizeof(record);
}

using namespace pumpomat;

namespace {
constexpr int led = 16;
constexpr int backlight = 5;  // P-channel switch, active low
constexpr int lowLevelOk = 34;
constexpr int highLevelOk = 35;
constexpr int fieldOkPin = 36;  // U7 pin 4, HIGH when the field supply is healthy
constexpr int backlightChannel = 0;
constexpr int pwmBits = 12;

// Indexed by the logical signals in Hal.h.
constexpr int inputs[] = {lowLevelOk, highLevelOk, fieldOkPin, 32, 33, 39};
constexpr int outputs[] = {led, 17, 19, 13, 14};
struct Counter {
  int pin;
  pcnt_unit_t unit;
};
constexpr Counter counters[] = {{26, PCNT_UNIT_0}, {25, PCNT_UNIT_1}};

void outputAt(int pin, bool high) {
  gpio_set_level(static_cast<gpio_num_t>(pin), high);
  pinMode(pin, OUTPUT);
}

void startFlowMeter(const Counter& meter) {
  pcnt_config_t config = {};
  config.pulse_gpio_num = meter.pin;
  config.ctrl_gpio_num = PCNT_PIN_NOT_USED;
  config.unit = meter.unit;
  config.channel = PCNT_CHANNEL_0;
  config.pos_mode = PCNT_COUNT_INC;
  config.neg_mode = PCNT_COUNT_DIS;
  config.lctrl_mode = config.hctrl_mode = PCNT_MODE_KEEP;
  config.counter_h_lim = counterLimit;
  config.counter_l_lim = -1;
  ESP_ERROR_CHECK(pcnt_unit_config(&config));
  ESP_ERROR_CHECK(pcnt_counter_clear(meter.unit));
  ESP_ERROR_CHECK(pcnt_counter_resume(meter.unit));
}

}  // namespace

bool Esp32Hal::read(Input input) {
  return digitalRead(inputs[static_cast<unsigned>(input)]) == HIGH;
}

void Esp32Hal::write(Output output, bool high) {
  if (inhibited && output!=Output::Led) high=false;
  digitalWrite(outputs[static_cast<unsigned>(output)], high);
}

int16_t Esp32Hal::count(Meter meter) {
  int16_t value;
  ESP_ERROR_CHECK(pcnt_get_counter_value(counters[static_cast<unsigned>(meter)].unit, &value));
  return value;
}

void Esp32Hal::compactFont(bool enabled) {
  screen.setFont(enabled ? &FreeSansBold9pt7b : nullptr);
}

void Esp32Hal::introFont(bool enabled) {
  screen.setFont(enabled ? &FreeSansBold12pt7b : nullptr);
}

void Esp32Hal::present(int x, int y, int width, int height) {
  uint16_t* pixels = frame.getBuffer();
  if (!pixels) return;  // Drawing already goes directly to the tft.
  tft.startWrite();
  tft.setAddrWindow(x, y, width, height);
  if (width == frame.width()) {
    tft.writePixels(pixels + y * width, width * height);
  } else {
    for (int row = y; row < y + height; ++row) {
      tft.writePixels(pixels + row * frame.width() + x, width);
    }
  }
  tft.endWrite();
}

void Esp32Hal::startBacklight(int brightness) {
  double pwmHz = ledcSetup(backlightChannel, 5000, pwmBits);
  setBacklight(brightness);
  ledcAttachPin(backlight, backlightChannel);
  Serial.printf("GPIO5 hardware PWM %.0f Hz\n", pwmHz);
}

void Esp32Hal::setBacklight(int brightness) {
  // Q9 conducts during the low portion of the hardware PWM period.
  ledcWrite(backlightChannel, ((100-brightness)*(1<<pwmBits)+50)/100);
}

bool Esp32Hal::safeOutputs() {
  for (auto signal : {Output::Pump,Output::Valve,Output::PumpRearm,Output::ValveRearm}) {
    uint32_t bit=1u<<outputs[static_cast<unsigned>(signal)];
    if (!(GPIO.enable&bit) || (GPIO.out&bit)) return false;
  }
  return true;
}

void Esp32Hal::recovery() {
  inhibited=true;
  for (auto signal : {Output::Pump,Output::Valve,Output::PumpRearm,Output::ValveRearm})
    outputAt(outputs[static_cast<unsigned>(signal)],false);
  tft.fillScreen(ST77XX_BLACK);
  tft.setCursor(4,20);
  tft.setTextColor(ST77XX_WHITE);
  tft.println("Update failed");
  tft.println(" Outputs disabled");
  tft.println(" Restore via USB");
}

void Esp32Hal::begin() {
  for (Output signal : {Output::Pump, Output::Valve, Output::PumpRearm, Output::ValveRearm}) {
    outputAt(outputs[static_cast<unsigned>(signal)], false);
  }
  outputAt(led, false);
  outputAt(backlight, true);
  for (int pin : inputs) pinMode(pin, INPUT);
  Serial.begin(115200);
  Serial.println("PMWEB boot");
  for (const auto& meter : counters) startFlowMeter(meter);
  SPI.begin(18, -1, 23, -1);
  // Arduino-ESP32 2.x assigns VSPI MISO to GPIO19 even with miso=-1.
  // The TFT is write-only, so reclaim the valve pin before display startup.
  outputAt(outputs[static_cast<unsigned>(Output::Valve)], false);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(3);
  tft.setSPISpeed(16000000);
  tft.fillScreen(ST77XX_BLACK);
}
