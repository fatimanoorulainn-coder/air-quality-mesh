#include "sensor_validator.h"

#include <math.h>

namespace aq {

ValidatorConfig defaultPm25Config() {
  ValidatorConfig c = {limits::PM25_MIN, limits::PM25_MAX, 3, 3, 60, 0.5f};
  return c;
}
ValidatorConfig defaultNo2Config() {
  ValidatorConfig c = {limits::NO2_MIN, limits::NO2_MAX, 3, 3, 60, 0.5f};
  return c;
}
ValidatorConfig defaultHumidityConfig() {
  // DHT22 legitimately reports identical humidity for long periods: no stuck check.
  ValidatorConfig c = {limits::HUM_MIN, limits::HUM_MAX, 3, 2, 0, 1.0f};
  return c;
}
ValidatorConfig defaultTemperatureConfig() {
  ValidatorConfig c = {limits::TEMP_MIN, limits::TEMP_MAX, 3, 2, 0, 1.0f};
  return c;
}

SensorValidator::SensorValidator(const ValidatorConfig& cfg) : cfg_(cfg) {
  if (cfg_.faultAfter < 1) cfg_.faultAfter = 1;
  if (cfg_.recoverAfter < 1) cfg_.recoverAfter = 1;
  if (!(cfg_.emaAlpha > 0.0f) || cfg_.emaAlpha > 1.0f) cfg_.emaAlpha = 1.0f;
  reset();
}

void SensorValidator::reset() {
  health_ = SENSOR_FAULT;  // nothing known until first good reads
  value_ = NAN;
  lastRaw_ = NAN;
  hasValue_ = false;
  badStreak_ = 0;
  goodStreak_ = 0;
  sameCount_ = 0;
  totalFailures_ = 0;
}

bool SensorValidator::plausible(const HalSample& s) const {
  if (!s.ok) return false;
  if (isnan(s.value) || isinf(s.value)) return false;
  return s.value >= cfg_.minValue && s.value <= cfg_.maxValue;
}

ChannelReading SensorValidator::update(const HalSample& s) {
  bool good = plausible(s);

  // Stuck-at detection: an optical/EC sensor that returns a bit-identical value
  // for `stuckLimit` consecutive reads has almost certainly frozen.
  if (good && cfg_.stuckLimit > 0) {
    if (hasValue_ && s.value == lastRaw_) {
      if (sameCount_ < 0xFFFF) ++sameCount_;
    } else {
      sameCount_ = 0;
    }
    lastRaw_ = s.value;
    if (sameCount_ >= cfg_.stuckLimit) good = false;
  }

  if (good) {
    badStreak_ = 0;
    if (goodStreak_ < 0xFF) ++goodStreak_;
    value_ = hasValue_ ? cfg_.emaAlpha * s.value + (1.0f - cfg_.emaAlpha) * value_ : s.value;
    hasValue_ = true;

    if (health_ == SENSOR_FAULT) {
      // First-ever reading after boot recovers immediately; a real fault
      // needs `recoverAfter` consecutive good reads (avoids flapping).
      bool firstBoot = (totalFailures_ == 0);
      if (firstBoot || goodStreak_ >= cfg_.recoverAfter) {
        health_ = SENSOR_OK;
        if (!firstBoot) value_ = s.value;  // drop stale pre-fault history
      }
    } else {
      health_ = SENSOR_OK;
    }
  } else {
    goodStreak_ = 0;
    ++totalFailures_;
    if (badStreak_ < 0xFF) ++badStreak_;
    if (badStreak_ >= cfg_.faultAfter || !hasValue_) {
      health_ = SENSOR_FAULT;
    } else if (health_ == SENSOR_OK) {
      health_ = SENSOR_DEGRADED;
    }
  }
  return current();
}

ChannelReading SensorValidator::current() const {
  ChannelReading r;
  r.health = health_;
  r.value = (health_ == SENSOR_FAULT) ? NAN : value_;
  return r;
}

}  // namespace aq
