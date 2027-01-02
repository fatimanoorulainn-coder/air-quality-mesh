#include "forecaster.h"

#include <math.h>

#include "aqi.h"

namespace aq {

TrendForecaster::TrendForecaster(size_t minSamples, int spikeAqi)
    : minSamples_(minSamples < 2 ? 2 : minSamples), spikeAqi_(spikeAqi) {}

ForecastResult TrendForecaster::predict(const float* h, size_t n, float stepMinutes) {
  // Return an invalid result instead of extrapolating from an insufficient sample window.
  ForecastResult r = {false, NAN, -1, false};
  if (h == 0 || n < minSamples_ || !(stepMinutes > 0.0f)) return r;

  // Ordinary least squares y = a + b*x over the window, x in minutes.
  double sx = 0, sy = 0, sxx = 0, sxy = 0;
  size_t m = 0;
  for (size_t i = 0; i < n; ++i) {
    if (isnan(h[i])) continue;
    double x = (double)i * stepMinutes;
    sx += x; sy += h[i]; sxx += x * x; sxy += x * h[i];
    ++m;
  }
  if (m < minSamples_) return r;
  double den = (double)m * sxx - sx * sx;
  double slope = (den != 0.0) ? ((double)m * sxy - sx * sy) / den : 0.0;
  double intercept = (sy - slope * sx) / (double)m;

  double xLast = (double)(n - 1) * stepMinutes;
  double pred = intercept + slope * (xLast + 180.0);  // +3 h
  if (pred < 0.0) pred = 0.0;
  if (pred > 1000.0) pred = 1000.0;

  r.valid = true;
  r.pm25In3h = (float)pred;
  r.aqiIn3h = aqiFromPm25(r.pm25In3h);
  r.spike = r.aqiIn3h >= spikeAqi_;
  return r;
}

}  // namespace aq
