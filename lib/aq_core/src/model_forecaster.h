// SP-19 / M4 - the trained 3-hour PM2.5 network behind IForecaster.
// Input is OUTDOOR PM2.5, one value per hour (demo builds feed one per minute,
// which only shows that inference runs and says nothing about accuracy).
#pragma once

#include <math.h>

#include "aqi.h"
#include "forecaster.h"
#include "model_weights.h"

namespace aq {

class ModelForecaster : public IForecaster {
 public:
  explicit ModelForecaster(int spikeAqi = 151) : spikeAqi_(spikeAqi), hour_(0) {}

  // Local hour (0-23) of the newest history value.
  void setHour(int hour) { hour_ = hour; }

  // stepMinutes is not used: the caller decides what one step stands for.
  ForecastResult predict(const float* history, size_t n, float /*stepMinutes*/) {
    ForecastResult r = {false, NAN, -1, false};
    if (history == 0 || n < (size_t)model::LAGS) return r;
    const float* recent = history + (n - model::LAGS);
    for (int i = 0; i < model::LAGS; ++i)
      if (isnan(recent[i])) return r;
    r.valid = true;
    r.pm25In3h = model::predictPm25In3h(recent, hour_);
    r.aqiIn3h = aqiFromPm25(r.pm25In3h);
    r.spike = r.aqiIn3h >= spikeAqi_;
    return r;
  }
  const char* name() const { return "mlp-8-16-8-1"; }

 private:
  int spikeAqi_;
  int hour_;
};

}  // namespace aq
