// SP-19 / M1 - Hardware Abstraction Layer (HAL) interfaces.
//
// Application code only ever talks to these interfaces. Concrete drivers live
// in src/hal/ (ESP32) or test/support/ (fakes for unit tests), so swapping a
// Wokwi potentiometer mock for a real PMS5003 / MiCS-6814 / SHT31 is a
// one-line change in src/main.cpp and touches no control logic.
#pragma once

#include "aq_types.h"

namespace aq {

class IParticulateSensor {
 public:
  virtual ~IParticulateSensor() {}
  virtual bool begin() = 0;
  virtual HalSample readPm25() = 0;  // ug/m3
  virtual const char* model() const = 0;
};

class IGasSensor {
 public:
  virtual ~IGasSensor() {}
  virtual bool begin() = 0;
  virtual HalSample readNo2() = 0;  // ppb
  virtual const char* model() const = 0;
};

class IClimateSensor {
 public:
  virtual ~IClimateSensor() {}
  virtual bool begin() = 0;
  // Reads both values in one transaction (DHT/SHT sensors work this way).
  virtual void read(HalSample& humidity, HalSample& temperature) = 0;
  virtual const char* model() const = 0;
};

// Purifier actuators (indoor node only).
class IPurifierActuators {
 public:
  virtual ~IPurifierActuators() {}
  virtual bool begin() = 0;
  virtual void setFanLevel(uint8_t level) = 0;  // 0=off .. 3=high
  virtual void setDamperOpen(bool open) = 0;    // ventilation damper
  virtual void setAqiIndicator(uint8_t category) = 0;  // AqiCategory value
};

}  // namespace aq
