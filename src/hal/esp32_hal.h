// SP-19 / M1 - ESP32 implementations of the HAL interfaces (lib/aq_core/src/sensor_hal.h).
//
//  Wokwi / mock drivers                Real-hardware drivers
//  ---------------------------------   ----------------------------------
//  AnalogPmMock   (potentiometer)      Pms5003Uart  (Plantower PMS5003)
//  AnalogNo2Mock  (potentiometer)      (MiCS-6814 / SGX-4NO2 are also analog:
//                                       reuse AnalogNo2Mock with a real curve)
//  DhtClimate     (DHT22)              DhtClimate   (same part)
//  Esp32Actuators (relay, PWM LED, servo, LEDs)
#pragma once

#include <Arduino.h>
#include <DHT.h>

#include "pms5003.h"
#include "sensor_hal.h"

namespace aq {

// Maps a 12-bit ADC reading to 0..fullScale with a square-law curve so the low,
// health-relevant end of the potentiometer has fine resolution in Wokwi.
// Adds ~2 % noise so readings look like a real optical/EC sensor and the
// stuck-sensor detector is not tripped by a perfectly still potentiometer.
class AnalogPmMock : public IParticulateSensor {
 public:
  AnalogPmMock(uint8_t adcPin, uint8_t faultPin, float fullScale = 500.0f);
  bool begin() override;
  HalSample readPm25() override;
  const char* model() const override { return "pot-mock-pm25"; }

 private:
  uint8_t pin_, faultPin_;
  float fullScale_;
};

class AnalogNo2Mock : public IGasSensor {
 public:
  AnalogNo2Mock(uint8_t adcPin, float fullScalePpb = 1000.0f);
  bool begin() override;
  HalSample readNo2() override;
  const char* model() const override { return "pot-mock-no2"; }

 private:
  uint8_t pin_;
  float fullScale_;
};

class DhtClimate : public IClimateSensor {
 public:
  explicit DhtClimate(uint8_t pin);
  bool begin() override;
  void read(HalSample& humidity, HalSample& temperature) override;
  const char* model() const override { return "dht22"; }

 private:
  DHT dht_;
};

// Real Plantower PMS5003 on a hardware UART (active mode, 9600 8N1).
class Pms5003Uart : public IParticulateSensor {
 public:
  Pms5003Uart(HardwareSerial& port, uint8_t rxPin, uint8_t txPin);
  bool begin() override;
  HalSample readPm25() override;
  const char* model() const override { return "pms5003"; }

 private:
  HardwareSerial& port_;
  uint8_t rx_, tx_;
  Pms5003Parser parser_;
  uint32_t lastFrameMs_;
  bool haveFrame_;
};

class Esp32Actuators : public IPurifierActuators {
 public:
  bool begin() override;
  void setFanLevel(uint8_t level) override;
  void setDamperOpen(bool open) override;
  void setAqiIndicator(uint8_t category) override;
};

}  // namespace aq
