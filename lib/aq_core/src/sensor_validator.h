// SP-19 / M1 - per-channel sensor validation and fault detection.
//
// Every raw HAL sample goes through a SensorValidator which:
//   * rejects driver failures (ok=false), NaN and physically impossible values
//   * detects a "stuck" sensor (identical value for N reads) - optional
//   * debounces: OK -> DEGRADED on first failure (holds last good value),
//                DEGRADED -> FAULT after `faultAfter` consecutive failures,
//                FAULT -> OK only after `recoverAfter` consecutive good reads
//   * applies an exponential moving average to smooth noisy optical/EC sensors
#pragma once

#include "aq_types.h"

namespace aq {

struct ValidatorConfig {
  float minValue;
  float maxValue;
  uint8_t faultAfter;    // consecutive bad reads before FAULT (>=1)
  uint8_t recoverAfter;  // consecutive good reads to leave FAULT (>=1)
  uint16_t stuckLimit;   // identical reads before FAULT, 0 = disabled
  float emaAlpha;        // 0 < alpha <= 1 ; 1 = no smoothing
};

ValidatorConfig defaultPm25Config();
ValidatorConfig defaultNo2Config();
ValidatorConfig defaultHumidityConfig();
ValidatorConfig defaultTemperatureConfig();

class SensorValidator {
 public:
  explicit SensorValidator(const ValidatorConfig& cfg);

  // Feed one raw sample, get the validated channel state back.
  ChannelReading update(const HalSample& s);

  ChannelReading current() const;
  SensorHealth health() const { return health_; }
  uint32_t totalFailures() const { return totalFailures_; }
  void reset();

 private:
  bool plausible(const HalSample& s) const;

  ValidatorConfig cfg_;
  SensorHealth health_;
  float value_;       // smoothed last good value
  float lastRaw_;     // for stuck detection
  bool hasValue_;
  uint8_t badStreak_;
  uint8_t goodStreak_;
  uint16_t sameCount_;
  uint32_t totalFailures_;
};

}  // namespace aq
