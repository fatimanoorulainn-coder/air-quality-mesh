// SP-19 / M1 - SensorHub: reads every HAL sensor once and returns a validated
// SensorSnapshot. Pure logic (no RTOS calls) so it is unit-testable; the
// FreeRTOS sensor task just calls sample() on a fixed period.
#pragma once

#include "sensor_hal.h"
#include "sensor_validator.h"

namespace aq {

class SensorHub {
 public:
  SensorHub(IParticulateSensor& pm, IGasSensor& gas, IClimateSensor& climate);

  bool begin();
  SensorSnapshot sample(uint32_t uptimeMs, uint32_t epochS);

  const SensorValidator& pm25Validator() const { return pm25_; }
  const SensorValidator& no2Validator() const { return no2_; }

 private:
  IParticulateSensor& pm_;
  IGasSensor& gas_;
  IClimateSensor& climate_;
  SensorValidator pm25_, no2_, hum_, temp_;
  uint32_t seq_;
};

}  // namespace aq
