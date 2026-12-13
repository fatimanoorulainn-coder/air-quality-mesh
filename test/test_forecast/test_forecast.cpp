// Unit tests: placeholder trend forecaster and the ring buffer it reads from.
#include <math.h>
#include <unity.h>

#include "forecaster.h"
#include "ring_buffer.h"

using namespace aq;

void setUp() {}
void tearDown() {}

void test_not_enough_history_is_invalid() {
  TrendForecaster f(30);
  float h[10] = {0};
  ForecastResult r = f.predict(h, 10, 1.0f);
  TEST_ASSERT_FALSE(r.valid);
  TEST_ASSERT_FALSE(r.spike);
}

void test_flat_clean_air_no_spike() {
  TrendForecaster f(30);
  float h[60];
  for (int i = 0; i < 60; ++i) h[i] = 8.0f;
  ForecastResult r = f.predict(h, 60, 1.0f);
  TEST_ASSERT_TRUE(r.valid);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 8.0f, r.pm25In3h);
  TEST_ASSERT_FALSE(r.spike);
}

void test_rising_trend_predicts_spike() {
  // Evening smog build-up: +0.5 ug/m3 per minute from 20 -> ~50 in an hour.
  TrendForecaster f(30);
  float h[60];
  for (int i = 0; i < 60; ++i) h[i] = 20.0f + 0.5f * i;
  ForecastResult r = f.predict(h, 60, 1.0f);
  TEST_ASSERT_TRUE(r.valid);
  TEST_ASSERT_TRUE(r.pm25In3h > 55.5f);
  TEST_ASSERT_TRUE(r.spike);
}

void test_falling_trend_clamped_at_zero() {
  TrendForecaster f(30);
  float h[60];
  for (int i = 0; i < 60; ++i) h[i] = 60.0f - 1.0f * i;
  ForecastResult r = f.predict(h, 60, 1.0f);
  TEST_ASSERT_EQUAL_FLOAT(0.0f, r.pm25In3h);
  TEST_ASSERT_FALSE(r.spike);
}

void test_nan_samples_skipped() {
  TrendForecaster f(30);
  float h[40];
  for (int i = 0; i < 40; ++i) h[i] = (i % 4 == 0) ? NAN : 10.0f;
  ForecastResult r = f.predict(h, 40, 1.0f);
  TEST_ASSERT_TRUE(r.valid);  // 30 non-NaN samples remain
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 10.0f, r.pm25In3h);
}

void test_ring_buffer_fifo_and_overwrite() {
  RingBuffer<int, 3> rb;
  TEST_ASSERT_TRUE(rb.empty());
  TEST_ASSERT_TRUE(rb.push(1));
  rb.push(2);
  rb.push(3);
  TEST_ASSERT_TRUE(rb.full());
  TEST_ASSERT_FALSE(rb.push(4));  // overwrites 1
  TEST_ASSERT_EQUAL_UINT32(1, rb.dropped());
  TEST_ASSERT_EQUAL_INT(2, rb.at(0));
  TEST_ASSERT_EQUAL_INT(4, rb.newest());
  int v;
  TEST_ASSERT_TRUE(rb.pop(v)); TEST_ASSERT_EQUAL_INT(2, v);
  TEST_ASSERT_TRUE(rb.pop(v)); TEST_ASSERT_EQUAL_INT(3, v);
  TEST_ASSERT_TRUE(rb.pop(v)); TEST_ASSERT_EQUAL_INT(4, v);
  TEST_ASSERT_FALSE(rb.pop(v));
}

void test_ring_buffer_peek_does_not_remove() {
  RingBuffer<int, 4> rb;
  rb.push(7);
  int v = 0;
  TEST_ASSERT_TRUE(rb.peek(v));
  TEST_ASSERT_EQUAL_INT(7, v);
  TEST_ASSERT_EQUAL_UINT(1, rb.size());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_not_enough_history_is_invalid);
  RUN_TEST(test_flat_clean_air_no_spike);
  RUN_TEST(test_rising_trend_predicts_spike);
  RUN_TEST(test_falling_trend_clamped_at_zero);
  RUN_TEST(test_nan_samples_skipped);
  RUN_TEST(test_ring_buffer_fifo_and_overwrite);
  RUN_TEST(test_ring_buffer_peek_does_not_remove);
  return UNITY_END();
}
