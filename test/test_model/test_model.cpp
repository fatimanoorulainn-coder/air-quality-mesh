#include <math.h>
#include <unity.h>

#include "model_forecaster.h"

using namespace aq;

void setUp() {}
void tearDown() {}

void test_cpp_matches_python() {
  ModelForecaster f;
  f.setHour(model::TEST_HOUR);
  ForecastResult r = f.predict(model::TEST_PM25, model::LAGS, 60.0f);
  TEST_ASSERT_TRUE(r.valid);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, model::TEST_EXPECTED, r.pm25In3h);
}

void test_needs_enough_history() {
  ModelForecaster f;
  TEST_ASSERT_FALSE(f.predict(model::TEST_PM25, model::LAGS - 1, 60.0f).valid);
}

void test_missing_value_gives_no_forecast() {
  float h[model::LAGS];
  for (int i = 0; i < model::LAGS; ++i) h[i] = 50.0f;
  h[2] = NAN;
  ModelForecaster f;
  TEST_ASSERT_FALSE(f.predict(h, model::LAGS, 60.0f).valid);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_cpp_matches_python);
  RUN_TEST(test_needs_enough_history);
  RUN_TEST(test_missing_value_gives_no_forecast);
  return UNITY_END();
}
