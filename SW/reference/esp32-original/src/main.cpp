#include <Arduino.h>
#include <Adafruit_ST7735.h>
#include <driver/gpio.h>
#include <driver/pcnt.h>
#include "sprinkl.h"

constexpr int led = 16;
constexpr int backlight = 5;  // P-channel switch, active low
constexpr int lowLevelOk = 34;
constexpr int highLevelOk = 35;
constexpr int fieldOkPin = 36;  // U7 pin 4, HIGH when the field supply is healthy
constexpr int backlightChannel = 0;
constexpr int pwmBits = 12;
constexpr int brightness = 50;
Adafruit_ST7735 display(&SPI, 21, 22, 27);  // CS, DC, RESET

GFXcanvas16 frame(160, 128);
Adafruit_GFX& screen = frame.getBuffer() ? static_cast<Adafruit_GFX&>(frame)
                                         : static_cast<Adafruit_GFX&>(display);

void present(int x, int y, int width, int height) {
  uint16_t* pixels = frame.getBuffer();
  if (!pixels) return;  // Drawing already goes directly to the display.
  display.startWrite();
  display.setAddrWindow(x, y, width, height);
  if (width == frame.width()) {
    display.writePixels(pixels + y * width, width * height);
  } else {
    for (int row = y; row < y + height; ++row) {
      display.writePixels(pixels + row * frame.width() + x, width);
    }
  }
  display.endWrite();
}

void outputAt(int pin, bool high) {
  gpio_set_level(static_cast<gpio_num_t>(pin), high);
  pinMode(pin, OUTPUT);
}

void showLed(bool on) {
  digitalWrite(led, on);
  screen.fillCircle(146, 12, 5, on ? ST77XX_GREEN : 0x4208);
  present(141, 7, 11, 11);
  Serial.println(on ? "GPIO16 LED ON" : "GPIO16 LED OFF");
}

bool ledOn = true;
uint32_t lastChange;

struct FlowMeter {
  int pin;
  pcnt_unit_t unit;
  const char* label;
  int row;
  int16_t previous;
  uint64_t total;
};

FlowMeter meters[] = {
  {26, PCNT_UNIT_0, "FLOW IN", 71, 0, 0},
  {25, PCNT_UNIT_1, "FLOW OUT", 82, 0, 0}
};
constexpr int16_t counterLimit = 30000;

void startFlowMeter(const FlowMeter& meter) {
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

void updateFlowMeters(bool firstDraw = false) {
  static uint32_t lastRead = 0;
  if (!firstDraw && millis() - lastRead < 200) return;
  lastRead = millis();
  for (auto& meter : meters) {
    int16_t count;
    ESP_ERROR_CHECK(pcnt_get_counter_value(meter.unit, &count));
    // PCNT resets at the high limit. At flow-meter speeds, a 200 ms
    // sample interval spans far fewer than 30000 pulses.
    int delta = count - meter.previous;
    if (delta < 0) delta += counterLimit;
    meter.previous = count;
    if (!firstDraw && delta == 0) continue;
    meter.total += delta;
    screen.setCursor(8, meter.row);
    screen.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
    screen.printf("%-8s %llu", meter.label, (unsigned long long)meter.total);
    present(8, meter.row, 152, 8);
  }
}

void updateTankIndicators() {
  // After U7, a closed float reads HIGH.
  const bool lowClosed = digitalRead(lowLevelOk) == HIGH;
  const bool highClosed = digitalRead(highLevelOk) == HIGH;
  const bool fieldOk = digitalRead(fieldOkPin) == HIGH;
  static int previous = -1;
  const int contacts = (lowClosed ? 2 : 0) + (highClosed ? 1 : 0);
  const int state = fieldOk ? contacts : 4;
  if (state == previous) return;
  previous = state;

  const char* labels[] = {"Tank Error", "Tank Empty", "Tank Full", "Tank In Between"};
  screen.fillRect(8, 22, 54, 46, ST77XX_BLACK);
  screen.fillRect(72, 38, 80, 8, ST77XX_BLACK);
  const uint16_t muted = 0x8410;
  screen.drawRoundRect(8, 22, 54, 46, 4, fieldOk ? ST77XX_WHITE : muted);
  screen.setCursor(72, 38);
  screen.setTextColor(fieldOk ? ST77XX_GREEN : ST77XX_YELLOW, ST77XX_BLACK);
  screen.print(fieldOk ? "24 V OK" : "24 V LOW/OFF");
  if (!fieldOk) {
    screen.drawFastHLine(26, 44, 18, muted);
    present(8, 22, 144, 46);
    Serial.println("24 V LOW/OFF, tank level unknown");
    return;
  }
  if (!lowClosed && !highClosed) {
    screen.drawLine(23, 33, 46, 56, ST77XX_RED);
    screen.drawLine(46, 33, 23, 56, ST77XX_RED);
  } else if (lowClosed) {
    int height = highClosed ? 20 : 40;
    screen.fillRect(11, 65 - height, 48, height, ST77XX_CYAN);
  }
  present(8, 22, 144, 46);
  Serial.printf("24 V OK, %s\n", labels[contacts]);
}

struct Button {
  Button(int gpio, const char* name) : pin(gpio), label(name) {}
  int pin;
  const char* label;
  bool sample = false;
  bool pressed = false;
  uint32_t changedAt = 0;
};

Button buttons[] = {{32, "VALVE"}, {33, "REARM"}, {39, "PUMP"}};

struct Control {
  Control(const char* name, int levelOk, int commandOutput, int rearmOutput, int y)
      : label(name), levelPin(levelOk), commandPin(commandOutput), rearmPin(rearmOutput), row(y) {}
  const char* label;
  int levelPin, commandPin, rearmPin, row;
  bool command = false;
  bool rearmSent = false;  // Pulse history only. U15 outputs have no ESP32 readback.
  bool ready = false;
  bool previouslyHealthy = false;
  uint32_t healthySince = 0;
};

Control pump("Pump", lowLevelOk, 17, 13, 49);
Control valve("Valve", highLevelOk, 19, 14, 60);

void showControl(const Control& c) {
  const char* status = c.command ? "CMD ON" : (c.rearmSent ? "CMD OFF" : "REARM");
  if (!c.ready) status = "BLOCKED";
  screen.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  screen.setCursor(72, c.row);
  screen.printf("%s %-7s", c.label, status);
  present(72, c.row, 78, 8);
}

void checkInputs(Control& c, uint32_t now) {
  const bool healthy = digitalRead(fieldOkPin) && digitalRead(c.levelPin);
  if (healthy && !c.previouslyHealthy) c.healthySince = now;
  c.previouslyHealthy = healthy;
  bool ready = healthy && now - c.healthySince >= 50;
  if (ready == c.ready) return;
  c.ready = ready;
  if (!ready) {
    digitalWrite(c.commandPin, LOW);
    c.command = false;
    c.rearmSent = false;
  }
  showControl(c);
}

void requestRearm(Control& c, int commandButtonPin) {
  checkInputs(c, millis());
  if (!c.ready || c.command || digitalRead(commandButtonPin) == LOW) return;
  digitalWrite(c.rearmPin, HIGH);
  delayMicroseconds(2000);
  digitalWrite(c.rearmPin, LOW);
  c.rearmSent = true;
  showControl(c);
}

void toggleCommand(Control& c) {
  checkInputs(c, millis());
  if (!c.command && (!c.ready || !c.rearmSent || digitalRead(buttons[1].pin) == LOW)) return;
  c.command = !c.command;
  digitalWrite(c.commandPin, c.command);
  showControl(c);
}

void startBacklight() {
  double pwmHz = ledcSetup(backlightChannel, 5000, pwmBits);
  // Q9 conducts during the low portion of the hardware PWM period.
  const int highTicks = ((100 - brightness) * (1 << pwmBits) + 50) / 100;
  ledcWrite(backlightChannel, highTicks);
  ledcAttachPin(backlight, backlightChannel);
  Serial.printf("GPIO5 hardware PWM %.0f Hz\n", pwmHz);
}

void showBrightness() {
  screen.setTextColor(ST77XX_WHITE, ST77XX_BLACK);
  screen.setCursor(8, 94);
  screen.printf("Backlight %3d%%", brightness);
  present(8, 94, 84, 8);
  Serial.printf("Backlight %d%%\n", brightness);
}

void drawButton(int index) {
  const Button& button = buttons[index];
  int x = 8 + 48 * index;
  uint16_t background = button.pressed ? ST77XX_GREEN : 0x4208;
  screen.fillRect(x, 106, 46, 18, background);
  screen.setCursor(x + 5, 111);
  screen.setTextColor(button.pressed ? ST77XX_BLACK : ST77XX_WHITE, background);
  screen.print(button.label);
  present(x, 106, 46, 18);
}

void readButtons(uint32_t now) {
  for (int i = 0; i < 3; ++i) {
    Button& button = buttons[i];
    bool down = digitalRead(button.pin) == LOW;
    if (down != button.sample) {
      button.sample = down;
      button.changedAt = now;
    }
    if (down != button.pressed && now - button.changedAt >= 20) {
      button.pressed = down;
      drawButton(i);
      if (down && i == 0) toggleCommand(valve);
      if (down && i == 1) {
        requestRearm(pump, buttons[2].pin);
        requestRearm(valve, buttons[0].pin);
      }
      if (down && i == 2) toggleCommand(pump);
      Serial.printf("%s %s\n", button.label, down ? "pressed" : "released");
    }
  }
}

void playIntro() {
  if (!frame.getBuffer()) return;
  const uint32_t start = millis();
  while (millis() - start < sprinkl::durationMs) {
    uint32_t now = millis();
    sprinkl::draw(frame, now - start);
    present(0, 0, frame.width(), frame.height());
    uint32_t spent = millis() - now;
    delay(spent < 33 ? 33 - spent : 1);
  }
}

void setup() {
  for (int pin : {pump.commandPin, valve.commandPin, pump.rearmPin, valve.rearmPin}) outputAt(pin, false);
  outputAt(led, false);
  outputAt(backlight, true);
  pinMode(lowLevelOk, INPUT);
  pinMode(highLevelOk, INPUT);
  pinMode(fieldOkPin, INPUT);
  for (Button& button : buttons) {
    pinMode(button.pin, INPUT);  // Each button has an external pull-up.
  }
  Serial.begin(115200);
  for (const auto& meter : meters) startFlowMeter(meter);
  SPI.begin(18, -1, 23, -1);
  // Arduino-ESP32 2.x assigns VSPI MISO to GPIO19 even with miso=-1.
  // The TFT is write-only, so reclaim the valve pin before display startup.
  outputAt(valve.commandPin, false);
  display.initR(INITR_BLACKTAB);
  display.setRotation(3);
  display.setSPISpeed(16000000);
  display.fillScreen(ST77XX_BLACK);
  startBacklight();
  playIntro();
  // A button held through startup must be released before it can act.
  for (Button& button : buttons) {
    button.sample = button.pressed = digitalRead(button.pin) == LOW;
  }
  screen.fillScreen(ST77XX_BLACK);
  screen.setCursor(8, 10);
  screen.setTextColor(ST77XX_WHITE);
  screen.print("Sprinkl");
  present(0, 0, display.width(), display.height());
  Serial.println(frame.getBuffer() ? "TFT framebuffer ready" : "TFT direct drawing");
  showLed(ledOn);
  updateTankIndicators();
  showControl(pump);
  showControl(valve);
  updateFlowMeters(true);
  for (int i = 0; i < 3; ++i) drawButton(i);
  showBrightness();
  lastChange = millis();
}

void loop() {
  checkInputs(pump, millis());
  checkInputs(valve, millis());
  readButtons(millis());
  updateTankIndicators();
  updateFlowMeters();
  if (millis() - lastChange >= 1000) {
    lastChange = millis();
    ledOn = !ledOn;
    showLed(ledOn);
  }
  delay(1);
}
