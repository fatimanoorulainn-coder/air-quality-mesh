#include "esp32_hal.h"

#include <esp_arduino_version.h>

#include "../config.h"
#include "aqi.h"

namespace aq {

namespace {

float noise(float magnitude) {
  // uniform in [-magnitude, +magnitude]
  return ((float)random(0, 2001) / 1000.0f - 1.0f) * magnitude;  // Arduino random() = hardware RNG on ESP32
}

float squareLaw(int raw, float fullScale) {
  float x = (float)raw / 4095.0f;
  return x * x * fullScale;
}

// LEDC API changed in arduino-esp32 3.x - support both.
const uint8_t CH_FAN = 0;    // timer 0
const uint8_t CH_SERVO = 2;  // timer 1 (different frequency)

void pwmAttach(uint8_t pin, uint8_t ch, uint32_t freq, uint8_t bits) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)ch;
  ledcAttach(pin, freq, bits);
#else
  ledcSetup(ch, freq, bits);
  ledcAttachPin(pin, ch);
#endif
}

void pwmWrite(uint8_t pin, uint8_t ch, uint32_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)ch;
  ledcWrite(pin, duty);
#else
  (void)pin;
  ledcWrite(ch, duty);
#endif
}

uint32_t servoDuty(float angleDeg) {
  // 50 Hz, 16-bit: 20 000 us period. 544-2400 us = 0-180 deg (Arduino Servo defaults).
  float us = 544.0f + angleDeg / 180.0f * (2400.0f - 544.0f);
  return (uint32_t)(us / 20000.0f * 65535.0f);
}

}  // namespace

// ---------------------------------------------------------------- PM2.5 mock
AnalogPmMock::AnalogPmMock(uint8_t adcPin, uint8_t faultPin, float fullScale)
    : pin_(adcPin), faultPin_(faultPin), fullScale_(fullScale) {}

bool AnalogPmMock::begin() {
  analogReadResolution(12);  // default attenuation (11 dB) gives the full 0-3.3 V range
  pinMode(faultPin_, INPUT_PULLUP);
  return true;
}

HalSample AnalogPmMock::readPm25() {
  HalSample s = {false, NAN};
  if (digitalRead(faultPin_) == LOW) return s;  // injected fault: "no frame"
  float v = squareLaw(analogRead(pin_), fullScale_);
  v += noise(0.02f * v + 0.2f);
  s.ok = true;
  s.value = v < 0.0f ? 0.0f : v;
  return s;
}

// ---------------------------------------------------------------- NO2 mock
AnalogNo2Mock::AnalogNo2Mock(uint8_t adcPin, float fullScalePpb)
    : pin_(adcPin), fullScale_(fullScalePpb) {}

bool AnalogNo2Mock::begin() { return true; }

HalSample AnalogNo2Mock::readNo2() {
  float v = squareLaw(analogRead(pin_), fullScale_);
  v += noise(0.02f * v + 0.5f);
  HalSample s = {true, v < 0.0f ? 0.0f : v};
  return s;
}

// ---------------------------------------------------------------- DHT22
DhtClimate::DhtClimate(uint8_t pin) : dht_(pin, DHT22) {}

bool DhtClimate::begin() {
  dht_.begin();
  return true;
}

void DhtClimate::read(HalSample& h, HalSample& t) {
  h.value = dht_.readHumidity();
  t.value = dht_.readTemperature();  // uses the cached transaction from above
  h.ok = !isnan(h.value);
  t.ok = !isnan(t.value);
}

// ---------------------------------------------------------------- PMS5003
Pms5003Uart::Pms5003Uart(HardwareSerial& port, uint8_t rxPin, uint8_t txPin)
    : port_(port), rx_(rxPin), tx_(txPin), lastFrameMs_(0), haveFrame_(false) {}

bool Pms5003Uart::begin() {
  port_.begin(9600, SERIAL_8N1, rx_, tx_);
  return true;
}

HalSample Pms5003Uart::readPm25() {
  while (port_.available() > 0) {
    if (parser_.feed((uint8_t)port_.read())) {
      lastFrameMs_ = millis();
      haveFrame_ = true;
    }
  }
  // Sensor streams a frame every ~1 s in active mode; >5 s silence = fault.
  HalSample s = {false, NAN};
  if (haveFrame_ && millis() - lastFrameMs_ < 5000) {
    s.ok = true;
    s.value = (float)parser_.frame().pm25_atm;
  }
  return s;
}

// ---------------------------------------------------------------- actuators
bool Esp32Actuators::begin() {
  pinMode(cfg::PIN_HEPA_RELAY, OUTPUT);
  pinMode(cfg::PIN_LED_GREEN, OUTPUT);
  pinMode(cfg::PIN_LED_YELLOW, OUTPUT);
  pinMode(cfg::PIN_LED_RED, OUTPUT);
  digitalWrite(cfg::PIN_HEPA_RELAY, LOW);
  pwmAttach(cfg::PIN_FAN_PWM, CH_FAN, 5000, 8);
  pwmAttach(cfg::PIN_DAMPER_SERVO, CH_SERVO, 50, 16);
  setFanLevel(0);
  setDamperOpen(false);
  setAqiIndicator(AQI_INVALID);
  return true;
}

void Esp32Actuators::setFanLevel(uint8_t level) {
  static const uint8_t kDuty[4] = {0, 70, 160, 255};
  if (level > 3) level = 3;
  digitalWrite(cfg::PIN_HEPA_RELAY, level > 0 ? HIGH : LOW);
  pwmWrite(cfg::PIN_FAN_PWM, CH_FAN, kDuty[level]);
}

void Esp32Actuators::setDamperOpen(bool open) {
  pwmWrite(cfg::PIN_DAMPER_SERVO, CH_SERVO, servoDuty(open ? 90.0f : 0.0f));
}

void Esp32Actuators::setAqiIndicator(uint8_t category) {
  bool g = false, y = false, r = false;
  switch (category) {
    case AQI_GOOD: g = true; break;
    case AQI_MODERATE: y = true; break;
    case AQI_USG: y = true; r = true; break;
    case AQI_UNHEALTHY:
    case AQI_VERY_UNHEALTHY:
    case AQI_HAZARDOUS: r = true; break;
    default: break;  // invalid: all off
  }
  digitalWrite(cfg::PIN_LED_GREEN, g ? HIGH : LOW);
  digitalWrite(cfg::PIN_LED_YELLOW, y ? HIGH : LOW);
  digitalWrite(cfg::PIN_LED_RED, r ? HIGH : LOW);
}

}  // namespace aq
