// Unit tests: purifier FSM - every state, every transition, hysteresis,
// dwell time, fail-safe behaviour and manual override.
#include <unity.h>

#include "purifier_fsm.h"

using namespace aq;

static PurifierFsm* fsm;
static PurifierConfig cfg;
static uint32_t now;

static PurifierInputs in(float pm, float outPm = 5.0f, bool outValid = true) {
  PurifierInputs i;
  i.nowMs = now;
  i.indoorPm25Valid = true;
  i.indoorPm25 = pm;
  i.indoorNo2Valid = true;
  i.indoorNo2 = 20.0f;
  i.outdoorValid = outValid;
  i.outdoorPm25 = outPm;
  i.forecastSpike = false;
  i.command = CMD_NONE;
  return i;
}

// Outdoor dirtier than indoor -> no ventilation, pure filtering scenarios.
static PurifierInputs smoggy(float pm) { return in(pm, 200.0f, true); }

static void advance(uint32_t ms) { now += ms; }

void setUp() {
  cfg = defaultPurifierConfig();
  now = 1000;
  static PurifierFsm f;
  f = PurifierFsm(cfg);
  f.reset(now);
  fsm = &f;
}
void tearDown() {}

void test_starts_idle_fan_off_damper_closed() {
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
  TEST_ASSERT_EQUAL_UINT8(0, fsm->outputs().fanLevel);
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);
}

void test_clean_air_stays_idle() {
  for (int i = 0; i < 10; ++i) { fsm->step(smoggy(5.0f)); advance(2000); }
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
  TEST_ASSERT_EQUAL_UINT32(0, fsm->transitionCount());
}

void test_idle_to_low_is_immediate() {
  TEST_ASSERT_TRUE(fsm->step(smoggy(20.0f)));
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
  TEST_ASSERT_EQUAL_UINT8(1, fsm->outputs().fanLevel);
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);
}

void test_low_to_high_escalates_immediately() {
  fsm->step(smoggy(20.0f));
  advance(100);
  fsm->step(smoggy(60.0f));
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
  TEST_ASSERT_EQUAL_UINT8(3, fsm->outputs().fanLevel);
}

void test_idle_straight_to_high() {
  fsm->step(smoggy(150.0f));
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
}

void test_high_deescalation_waits_for_dwell() {
  fsm->step(smoggy(60.0f));
  advance(5000);
  fsm->step(smoggy(15.0f));  // below highOff but dwell not done
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
  advance(cfg.minDwellMs);
  fsm->step(smoggy(15.0f));
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
}

void test_high_hysteresis_band() {
  fsm->step(smoggy(40.0f));  // > highOn 35.5
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
  advance(cfg.minDwellMs + 1);
  fsm->step(smoggy(30.0f));  // between highOff 25 and highOn 35.5 -> stay
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
}

void test_low_hysteresis_band() {
  fsm->step(smoggy(10.0f));  // 10 <= lowOn 12 -> stays idle
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
  fsm->step(smoggy(13.0f));
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
  advance(cfg.minDwellMs + 1);
  fsm->step(smoggy(10.0f));  // between lowOff 9 and lowOn 12 -> stay LOW
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
  fsm->step(smoggy(8.0f));
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
}

void test_no_chattering_on_noisy_signal_at_threshold() {
  // Oscillating +-1 around lowOn for 5 minutes must cause at most 1 transition.
  for (int i = 0; i < 150; ++i) {
    fsm->step(smoggy((i % 2) ? 13.0f : 11.0f));
    advance(2000);
  }
  TEST_ASSERT_TRUE(fsm->transitionCount() <= 1);
}

void test_ventilate_on_indoor_pm_source_with_clean_outdoor() {
  fsm->step(in(25.0f, 4.0f));  // indoor 25 >= outdoor 4 + 10, outdoor clean
  TEST_ASSERT_EQUAL(PS_VENTILATE, fsm->state());
  TEST_ASSERT_TRUE(fsm->outputs().damperOpen);
  TEST_ASSERT_EQUAL_UINT8(1, fsm->outputs().fanLevel);
}

void test_ventilate_on_indoor_no2_source() {
  PurifierInputs i = in(6.0f, 4.0f);
  i.indoorNo2 = 150.0f;  // gas stove
  fsm->step(i);
  TEST_ASSERT_EQUAL(PS_VENTILATE, fsm->state());
}

void test_no_ventilation_when_outdoor_dirty() {
  PurifierInputs i = in(25.0f, 80.0f);
  i.indoorNo2 = 150.0f;
  fsm->step(i);
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);
}

void test_no_ventilation_when_outdoor_data_stale() {
  fsm->step(in(25.0f, 4.0f, false));
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);
}

void test_no_ventilation_when_spike_forecast() {
  PurifierInputs i = in(25.0f, 4.0f);
  i.forecastSpike = true;
  fsm->step(i);
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);
}

void test_ventilate_closes_when_outdoor_turns_dirty() {
  fsm->step(in(25.0f, 4.0f));
  TEST_ASSERT_EQUAL(PS_VENTILATE, fsm->state());
  advance(cfg.minDwellMs + 1);
  fsm->step(in(25.0f, 90.0f));
  TEST_ASSERT_EQUAL(PS_LOW, fsm->state());
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);
}

void test_preemptive_on_forecast_spike() {
  PurifierInputs i = smoggy(5.0f);
  i.forecastSpike = true;
  fsm->step(i);
  TEST_ASSERT_EQUAL(PS_PREEMPTIVE, fsm->state());
  TEST_ASSERT_EQUAL_UINT8(1, fsm->outputs().fanLevel);
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);
}

void test_preemptive_escalates_to_high() {
  PurifierInputs i = smoggy(5.0f);
  i.forecastSpike = true;
  fsm->step(i);
  advance(100);
  i = smoggy(70.0f);
  i.nowMs = now;
  i.forecastSpike = true;
  fsm->step(i);
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
}

void test_preemptive_released_after_dwell_when_forecast_clears() {
  PurifierInputs i = smoggy(5.0f);
  i.forecastSpike = true;
  fsm->step(i);
  advance(1000);
  fsm->step(smoggy(5.0f));
  TEST_ASSERT_EQUAL(PS_PREEMPTIVE, fsm->state());
  advance(cfg.minDwellMs);
  fsm->step(smoggy(5.0f));
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
}

void test_sensor_fault_enters_failsafe_immediately() {
  fsm->step(smoggy(5.0f));
  PurifierInputs i = smoggy(0.0f);
  i.indoorPm25Valid = false;
  TEST_ASSERT_TRUE(fsm->step(i));
  TEST_ASSERT_EQUAL(PS_FAULT, fsm->state());
  TEST_ASSERT_EQUAL_UINT8(2, fsm->outputs().fanLevel);  // keep filtering
  TEST_ASSERT_FALSE(fsm->outputs().damperOpen);         // keep sealed
}

void test_fault_from_high_is_immediate_despite_dwell() {
  fsm->step(smoggy(100.0f));
  advance(10);
  PurifierInputs i = smoggy(0.0f);
  i.indoorPm25Valid = false;
  fsm->step(i);
  TEST_ASSERT_EQUAL(PS_FAULT, fsm->state());
}

void test_fault_recovery_goes_straight_to_correct_state() {
  PurifierInputs i = smoggy(0.0f);
  i.indoorPm25Valid = false;
  fsm->step(i);
  advance(10);  // well inside dwell
  fsm->step(smoggy(5.0f));
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
  i.nowMs = now;
  fsm->step(i);
  advance(10);
  fsm->step(smoggy(80.0f));
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
}

void test_manual_command_overrides_auto() {
  fsm->step(smoggy(60.0f));
  PurifierInputs i = smoggy(60.0f);
  i.command = CMD_LOW;
  TEST_ASSERT_TRUE(fsm->step(i));
  TEST_ASSERT_EQUAL(PS_MANUAL, fsm->state());
  TEST_ASSERT_EQUAL_UINT8(1, fsm->outputs().fanLevel);
  advance(60000);
  fsm->step(smoggy(60.0f));  // auto would want HIGH, manual holds
  TEST_ASSERT_EQUAL(PS_MANUAL, fsm->state());
}

void test_manual_ventilate_opens_damper() {
  PurifierInputs i = smoggy(5.0f);
  i.command = CMD_VENTILATE;
  fsm->step(i);
  TEST_ASSERT_TRUE(fsm->outputs().damperOpen);
}

void test_manual_auto_releases_and_reevaluates() {
  PurifierInputs i = smoggy(60.0f);
  i.command = CMD_OFF;
  fsm->step(i);
  TEST_ASSERT_EQUAL_UINT8(0, fsm->outputs().fanLevel);
  advance(1000);
  i = smoggy(60.0f);
  i.nowMs = now;
  i.command = CMD_AUTO;
  fsm->step(i);
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
}

void test_manual_times_out() {
  PurifierInputs i = smoggy(5.0f);
  i.command = CMD_HIGH;
  fsm->step(i);
  advance(cfg.manualTimeoutMs - 1);
  fsm->step(smoggy(5.0f));
  TEST_ASSERT_EQUAL(PS_MANUAL, fsm->state());
  advance(2);
  fsm->step(smoggy(5.0f));
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
}

void test_safety_override_beats_manual_off() {
  PurifierInputs i = smoggy(20.0f);
  i.command = CMD_OFF;
  fsm->step(i);
  advance(1000);
  fsm->step(smoggy(130.0f));  // very unhealthy indoors
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
  TEST_ASSERT_TRUE(fsm->safetyOverrideActive());
}

void test_manual_high_not_overridden() {
  PurifierInputs i = smoggy(20.0f);
  i.command = CMD_HIGH;
  fsm->step(i);
  advance(1000);
  fsm->step(smoggy(300.0f));
  TEST_ASSERT_EQUAL(PS_MANUAL, fsm->state());
  TEST_ASSERT_FALSE(fsm->safetyOverrideActive());
}

void test_command_parsing() {
  TEST_ASSERT_EQUAL(CMD_HIGH, parseManualCommand("high"));
  TEST_ASSERT_EQUAL(CMD_AUTO, parseManualCommand("auto"));
  TEST_ASSERT_EQUAL(CMD_NONE, parseManualCommand("turbo"));
  TEST_ASSERT_EQUAL(CMD_NONE, parseManualCommand(0));
}

void test_millis_rollover_does_not_break_dwell() {
  now = 0xFFFFFFFFUL - 5000;  // millis() about to wrap
  fsm->reset(now);
  fsm->step(smoggy(60.0f));
  TEST_ASSERT_EQUAL(PS_HIGH, fsm->state());
  advance(cfg.minDwellMs + 1);  // wraps past zero
  fsm->step(smoggy(5.0f));
  TEST_ASSERT_EQUAL(PS_IDLE, fsm->state());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_starts_idle_fan_off_damper_closed);
  RUN_TEST(test_clean_air_stays_idle);
  RUN_TEST(test_idle_to_low_is_immediate);
  RUN_TEST(test_low_to_high_escalates_immediately);
  RUN_TEST(test_idle_straight_to_high);
  RUN_TEST(test_high_deescalation_waits_for_dwell);
  RUN_TEST(test_high_hysteresis_band);
  RUN_TEST(test_low_hysteresis_band);
  RUN_TEST(test_no_chattering_on_noisy_signal_at_threshold);
  RUN_TEST(test_ventilate_on_indoor_pm_source_with_clean_outdoor);
  RUN_TEST(test_ventilate_on_indoor_no2_source);
  RUN_TEST(test_no_ventilation_when_outdoor_dirty);
  RUN_TEST(test_no_ventilation_when_outdoor_data_stale);
  RUN_TEST(test_no_ventilation_when_spike_forecast);
  RUN_TEST(test_ventilate_closes_when_outdoor_turns_dirty);
  RUN_TEST(test_preemptive_on_forecast_spike);
  RUN_TEST(test_preemptive_escalates_to_high);
  RUN_TEST(test_preemptive_released_after_dwell_when_forecast_clears);
  RUN_TEST(test_sensor_fault_enters_failsafe_immediately);
  RUN_TEST(test_fault_from_high_is_immediate_despite_dwell);
  RUN_TEST(test_fault_recovery_goes_straight_to_correct_state);
  RUN_TEST(test_manual_command_overrides_auto);
  RUN_TEST(test_manual_ventilate_opens_damper);
  RUN_TEST(test_manual_auto_releases_and_reevaluates);
  RUN_TEST(test_manual_times_out);
  RUN_TEST(test_safety_override_beats_manual_off);
  RUN_TEST(test_manual_high_not_overridden);
  RUN_TEST(test_command_parsing);
  RUN_TEST(test_millis_rollover_does_not_break_dwell);
  return UNITY_END();
}
