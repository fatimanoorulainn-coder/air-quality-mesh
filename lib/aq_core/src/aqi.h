// SP-19 / M1 - US EPA Air Quality Index calculation.
// PM2.5 uses the breakpoints revised by EPA in Feb 2024 (effective 6 May 2024).
// NO2 uses the 1-hour ppb breakpoints from 40 CFR Part 58 Appendix G.
// Note: a true AQI uses 24-h (PM2.5) / 1-h (NO2) averages; the firmware
// reports a "NowCast-style" instantaneous AQI from the smoothed reading and
// the backend (M3) can compute the regulatory average from InfluxDB history.
#pragma once

#include <stdint.h>

namespace aq {

enum AqiCategory : uint8_t {
  AQI_GOOD = 0,
  AQI_MODERATE,
  AQI_USG,            // Unhealthy for Sensitive Groups
  AQI_UNHEALTHY,
  AQI_VERY_UNHEALTHY,
  AQI_HAZARDOUS,
  AQI_INVALID,
};

enum AqiPollutant : uint8_t { POLLUTANT_NONE = 0, POLLUTANT_PM25, POLLUTANT_NO2 };

// Returns -1 when the concentration is negative / NaN.
int aqiFromPm25(float ugm3);
int aqiFromNo2(float ppb);

AqiCategory aqiCategory(int aqi);
const char* aqiCategoryName(AqiCategory c);     // "good", "moderate", "usg", ...
const char* pollutantName(AqiPollutant p);      // "pm25", "no2", "none"

struct AqiResult {
  int aqi;                 // overall (max of sub-indices), -1 if none valid
  AqiCategory category;
  AqiPollutant dominant;
};

// Overall AQI = max of the valid sub-indices (EPA convention).
AqiResult computeAqi(float pm25, bool pm25Valid, float no2, bool no2Valid);

}  // namespace aq
