// Unit tests: sensor validation, fault detection and SensorHub (with fake HAL).
#include <math.h>
#include <unity.h>

#include "fakes.h"
#include "sensor_hub.h"
#include "sensor_validator.h"

using namespace aq;

static HalSample good(float v) { HalSample s = {true, v}; return s; }
static HalSample bad() { HalSample s = {false, NAN}; return s; }

static ValidatorConfig noSmoothing() {
  ValidatorConfig c = defaultPm25Config();
  c.emaAlpha = 1.0f;
  c.stuckLimit = 0;
  return c;
}

void setUp() {}
void tearDown() {}

void test_starts_in_fault_and_first_good_read_is_ok() {
  SensorValidator v(noSmoothing());
  TEST_ASSERT_EQUAL(SENSOR_FAULT, v.health());
  ChannelReading r = v.update(good(12.0f));
  TEST_ASSERT_EQUAL(SENSOR_OK, r.health);
  TEST_ASSERT_EQUAL_FLOAT(12.0f, r.value);
}

void test_single_failure_degrades_and_holds_last_value() {
  SensorValidator v(noSmoothing());
  v.update(good(20.0f));
  ChannelReading r = v.update(bad());
  TEST_ASSERT_EQUAL(SENSOR_DEGRADED, r.health);
  TEST_ASSERT_EQUAL_FLOAT(20.0f, r.value);
}

void test_three_consecutive_failures_fault() {
  SensorValidator v(noSmoothing());
  v.update(good(20.0f));
  v.update(bad());
  v.update(bad());
  ChannelReading r = v.update(bad());
  TEST_ASSERT_EQUAL(SENSOR_FAULT, r.health);
  TEST_ASSERT_TRUE(isnan(r.value));
  TEST_ASSERT_EQUAL_UINT32(3, v.totalFailures());
}

void test_intermittent_failure_does_not_fault() {
  SensorValidator v(noSmoothing());
  v.update(good(20.0f));
  for (int i = 0; i < 10; ++i) {
    v.update(bad());
    v.update(good(20.0f));
  }
  TEST_ASSERT_EQUAL(SENSOR_OK, v.health());
}

void test_fault_recovery_needs_consecutive_good_reads() {
  SensorValidator v(noSmoothing());
  v.update(good(20.0f));
  v.update(bad()); v.update(bad()); v.update(bad());
  TEST_ASSERT_EQUAL(SENSOR_FAULT, v.health());
  v.update(good(30.0f));
  TEST_ASSERT_EQUAL(SENSOR_FAULT, v.health());
  v.update(good(30.0f));
  TEST_ASSERT_EQUAL(SENSOR_FAULT, v.health());
  ChannelReading r = v.update(good(30.0f));
  TEST_ASSERT_EQUAL(SENSOR_OK, r.health);
  TEST_ASSERT_EQUAL_FLOAT(30.0f, r.value);  // stale pre-fault value discarded
}

void test_out_of_range_and_nan_rejected() {
  SensorValidator v(noSmoothing());
  v.update(good(20.0f));
  HalSample neg = {true, -5.0f};
  HalSample huge = {true, 5000.0f};
  HalSample nanOk = {true, NAN};
  v.update(neg);
  v.update(huge);
  ChannelReading r = v.update(nanOk);
  TEST_ASSERT_EQUAL(SENSOR_FAULT, r.health);
}

void test_stuck_sensor_detected() {
  ValidatorConfig c = noSmoothing();
  c.stuckLimit = 5;
  SensorValidator v(c);
  for (int i = 0; i < 5; ++i) v.update(good(42.0f));
  TEST_ASSERT_EQUAL(SENSOR_OK, v.health());
  v.update(good(42.0f));  // 6th identical -> sameCount reaches limit
  TEST_ASSERT_NOT_EQUAL(SENSOR_OK, v.health());
  for (int i = 0; i < 3; ++i) v.update(good(42.0f));
  TEST_ASSERT_EQUAL(SENSOR_FAULT, v.health());
  // value starts moving again -> recovers
  v.update(good(43.0f)); v.update(good(44.0f)); v.update(good(45.0f));
  TEST_ASSERT_EQUAL(SENSOR_OK, v.health());
}

void test_ema_smoothing() {
  ValidatorConfig c = noSmoothing();
  c.emaAlpha = 0.5f;
  SensorValidator v(c);
  v.update(good(10.0f));
  ChannelReading r = v.update(good(20.0f));
  TEST_ASSERT_EQUAL_FLOAT(15.0f, r.value);
}

void test_hub_produces_snapshot_with_sequence() {
  aq_test::FakePm pm; aq_test::FakeGas gas; aq_test::FakeClimate cl;
  pm.value = 33.0f; gas.value = 40.0f; cl.hum = 61.0f; cl.temp = 18.5f;
  SensorHub hub(pm, gas, cl);
  TEST_ASSERT_TRUE(hub.begin());
  TEST_ASSERT_TRUE(pm.begun);
  SensorSnapshot s1 = hub.sample(1000, 0);
  SensorSnapshot s2 = hub.sample(3000, 1700000000UL);
  TEST_ASSERT_EQUAL_UINT32(1, s1.seq);
  TEST_ASSERT_EQUAL_UINT32(2, s2.seq);
  TEST_ASSERT_EQUAL_FLOAT(33.0f, s2.pm25.value);
  TEST_ASSERT_EQUAL_FLOAT(40.0f, s2.no2.value);
  TEST_ASSERT_EQUAL_FLOAT(61.0f, s2.humidity.value);
  TEST_ASSERT_EQUAL_FLOAT(18.5f, s2.temperature.value);
  TEST_ASSERT_EQUAL_UINT32(1700000000UL, s2.epoch_s);
}

void test_hub_isolates_failing_channel() {
  aq_test::FakePm pm; aq_test::FakeGas gas; aq_test::FakeClimate cl;
  SensorHub hub(pm, gas, cl);
  hub.begin();
  hub.sample(0, 0);
  cl.fail = true;  // DHT unplugged
  SensorSnapshot s;
  for (int i = 0; i < 3; ++i) s = hub.sample(0, 0);
  TEST_ASSERT_EQUAL(SENSOR_FAULT, s.humidity.health);
  TEST_ASSERT_EQUAL(SENSOR_FAULT, s.temperature.health);
  TEST_ASSERT_EQUAL(SENSOR_OK, s.pm25.health);  // others unaffected
  TEST_ASSERT_EQUAL(SENSOR_OK, s.no2.health);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_starts_in_fault_and_first_good_read_is_ok);
  RUN_TEST(test_single_failure_degrades_and_holds_last_value);
  RUN_TEST(test_three_consecutive_failures_fault);
  RUN_TEST(test_intermittent_failure_does_not_fault);
  RUN_TEST(test_fault_recovery_needs_consecutive_good_reads);
  RUN_TEST(test_out_of_range_and_nan_rejected);
  RUN_TEST(test_stuck_sensor_detected);
  RUN_TEST(test_ema_smoothing);
  RUN_TEST(test_hub_produces_snapshot_with_sequence);
  RUN_TEST(test_hub_isolates_failing_channel);
  return UNITY_END();
}
