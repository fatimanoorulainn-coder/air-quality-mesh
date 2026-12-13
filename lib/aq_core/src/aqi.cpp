#include "aqi.h"

#include <math.h>

namespace aq {

namespace {

struct Breakpoint {
  float cLo, cHi;
  int iLo, iHi;
};

// EPA 2024 PM2.5 (24-h, ug/m3). Concentration truncated to 1 decimal.
const Breakpoint kPm25[] = {
    {0.0f, 9.0f, 0, 50},       {9.1f, 35.4f, 51, 100},
    {35.5f, 55.4f, 101, 150},  {55.5f, 125.4f, 151, 200},
    {125.5f, 225.4f, 201, 300}, {225.5f, 325.4f, 301, 500},
};

// NO2 (1-h, ppb). Concentration truncated to integer.
const Breakpoint kNo2[] = {
    {0, 53, 0, 50},        {54, 100, 51, 100},     {101, 360, 101, 150},
    {361, 649, 151, 200},  {650, 1249, 201, 300},  {1250, 2049, 301, 500},
};

int interpolate(const Breakpoint* table, int n, float c) {
  for (int i = 0; i < n; ++i) {
    const Breakpoint& b = table[i];
    // Values falling in the tiny gap between rows (e.g. 9.05) are attributed
    // to the upper row, matching EPA's truncate-then-lookup behaviour.
    if (c <= b.cHi) {
      if (c < b.cLo) c = b.cLo;
      float aqi = (float)(b.iHi - b.iLo) / (b.cHi - b.cLo) * (c - b.cLo) + b.iLo;
      return (int)lroundf(aqi);
    }
  }
  return 500;  // beyond the top of the scale
}

}  // namespace

int aqiFromPm25(float ugm3) {
  if (isnan(ugm3) || ugm3 < 0.0f) return -1;
  float c = floorf(ugm3 * 10.0f) / 10.0f;  // truncate to 0.1
  return interpolate(kPm25, sizeof(kPm25) / sizeof(kPm25[0]), c);
}

int aqiFromNo2(float ppb) {
  if (isnan(ppb) || ppb < 0.0f) return -1;
  float c = floorf(ppb);  // truncate to integer ppb
  return interpolate(kNo2, sizeof(kNo2) / sizeof(kNo2[0]), c);
}

AqiCategory aqiCategory(int aqi) {
  if (aqi < 0) return AQI_INVALID;
  if (aqi <= 50) return AQI_GOOD;
  if (aqi <= 100) return AQI_MODERATE;
  if (aqi <= 150) return AQI_USG;
  if (aqi <= 200) return AQI_UNHEALTHY;
  if (aqi <= 300) return AQI_VERY_UNHEALTHY;
  return AQI_HAZARDOUS;
}

const char* aqiCategoryName(AqiCategory c) {
  switch (c) {
    case AQI_GOOD: return "good";
    case AQI_MODERATE: return "moderate";
    case AQI_USG: return "usg";
    case AQI_UNHEALTHY: return "unhealthy";
    case AQI_VERY_UNHEALTHY: return "very_unhealthy";
    case AQI_HAZARDOUS: return "hazardous";
    case AQI_INVALID: break;
  }
  return "invalid";
}

const char* pollutantName(AqiPollutant p) {
  switch (p) {
    case POLLUTANT_PM25: return "pm25";
    case POLLUTANT_NO2: return "no2";
    case POLLUTANT_NONE: break;
  }
  return "none";
}

AqiResult computeAqi(float pm25, bool pm25Valid, float no2, bool no2Valid) {
  AqiResult r;
  r.aqi = -1;
  r.dominant = POLLUTANT_NONE;
  int a = pm25Valid ? aqiFromPm25(pm25) : -1;
  int b = no2Valid ? aqiFromNo2(no2) : -1;
  if (a >= 0 && a >= b) {
    r.aqi = a;
    r.dominant = POLLUTANT_PM25;
  } else if (b >= 0) {
    r.aqi = b;
    r.dominant = POLLUTANT_NO2;
  }
  r.category = aqiCategory(r.aqi);
  return r;
}

}  // namespace aq
