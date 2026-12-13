// SP-19 / M1 - forecaster interface (integration point for the TinyML model).
//
// The purifier FSM only needs one bit: "is an unhealthy spike expected within
// the next 3 hours?". The trained Edge Impulse model (owned by M4 in our team
// split) should implement IForecaster; until then TrendForecaster - a least-
// squares linear trend over the recent PM2.5 history - lets the PREEMPTIVE
// path of the FSM be demonstrated and tested end to end.
//
// Drop-in for the real model:
//   class EdgeImpulseForecaster : public IForecaster {
//     ForecastResult predict(const float* hist, size_t n, float stepMin) override {
//       signal_t sig; numpy::signal_from_buffer(hist, n, &sig);
//       ei_impulse_result_t r; run_classifier(&sig, &r, false);
//       ...
//     }
//   };
#pragma once

#include <stddef.h>

namespace aq {

struct ForecastResult {
  bool valid;          // false if not enough history
  float pm25In3h;      // predicted PM2.5 (ug/m3) at +3 h
  int aqiIn3h;         // predicted AQI at +3 h
  bool spike;          // predicted AQI >= spike threshold
};

class IForecaster {
 public:
  virtual ~IForecaster() {}
  // history: oldest first, one sample every `stepMinutes`.
  virtual ForecastResult predict(const float* history, size_t n, float stepMinutes) = 0;
  virtual const char* name() const = 0;
};

class TrendForecaster : public IForecaster {
 public:
  // spikeAqi: AQI at/above which we raise a spike (151 = "unhealthy").
  explicit TrendForecaster(size_t minSamples = 30, int spikeAqi = 151);
  ForecastResult predict(const float* history, size_t n, float stepMinutes);
  const char* name() const { return "trend-linear-v0"; }

 private:
  size_t minSamples_;
  int spikeAqi_;
};

}  // namespace aq
