// SP-19 / M1 - shared data types for the portable firmware core.
// Nothing in lib/aq_core depends on Arduino or ESP-IDF, so all of it can be
// unit-tested on a PC with `pio test -e native`.
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace aq {

// Health of one sensor channel after validation.
enum SensorHealth : uint8_t {
  SENSOR_OK = 0,        // last read valid
  SENSOR_DEGRADED = 1,  // recent read(s) failed, last good value is being held
  SENSOR_FAULT = 2,     // failed N consecutive reads (or stuck) - value unusable
};

const char* sensorHealthName(SensorHealth h);

// Result of a single raw HAL read, before validation.
struct HalSample {
  bool ok;      // driver-level success (CRC, timeout, NaN ...)
  float value;  // engineering units
};

// One validated channel value.
struct ChannelReading {
  float value;          // last good value (NAN if never good)
  SensorHealth health;
};

// Node role.
enum NodeRole : uint8_t { ROLE_OUTDOOR = 0, ROLE_INDOOR = 1 };

const char* nodeRoleName(NodeRole r);

// Full validated snapshot produced by SensorHub every sample period.
struct SensorSnapshot {
  uint32_t seq;          // monotonically increasing sample counter
  uint32_t uptime_ms;    // millis() at sample time
  uint32_t epoch_s;      // wall-clock (0 = NTP not synced yet)
  ChannelReading pm25;   // ug/m3
  ChannelReading no2;    // ppb
  ChannelReading humidity;     // %RH
  ChannelReading temperature;  // degC
};

// Physical plausibility limits used by the validator.
namespace limits {
const float PM25_MIN = 0.0f, PM25_MAX = 1000.0f;   // ug/m3 (PMS5003 range)
const float NO2_MIN = 0.0f, NO2_MAX = 2000.0f;     // ppb
const float HUM_MIN = 0.0f, HUM_MAX = 100.0f;      // %RH
const float TEMP_MIN = -40.0f, TEMP_MAX = 85.0f;   // degC (DHT22 range)
}  // namespace limits

}  // namespace aq
