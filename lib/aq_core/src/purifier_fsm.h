// SP-19 / M1 - Indoor HEPA / ventilation purifier Finite State Machine.
//
//  States (fan level 0..3, damper O=open / C=closed):
//    IDLE        fan 0, C   indoor air clean
//    LOW         fan 1, C   moderate indoor PM2.5, recirculate through HEPA
//    HIGH        fan 3, C   high indoor PM2.5, boost filtration
//    VENTILATE   fan 1, O   indoor source (cooking NO2 / PM) and outdoor is clean
//    PREEMPTIVE  fan 1, C   TinyML forecasts a smog spike: seal + pre-filter
//    FAULT       fan 2, C   indoor PM2.5 sensor failed: fail-safe filtering
//    MANUAL      user/dashboard override (times out back to auto)
//
//  Design rules
//    * Hysteresis on every threshold (separate on/off levels) - no chattering.
//    * Escalation (higher fan level) is immediate; de-escalation must wait
//      `minDwellMs` in the current state.
//    * FAULT is entered immediately and left immediately when the sensor
//      recovers (the SensorValidator already debounces recovery).
//    * Ventilation is never chosen when a spike is forecast or outdoor data is
//      stale - in a smog city the default is to keep the damper closed.
//    * MANUAL times out; a safety override boosts to HIGH if indoor PM2.5 goes
//      very unhealthy while the user has switched the fan off/low.
//
// The FSM is pure logic: inputs in, outputs out, time is passed explicitly, so
// every transition is covered by host unit tests (test/test_fsm).
#pragma once

#include <stdint.h>

namespace aq {

enum PurifierState : uint8_t {
  PS_IDLE = 0,
  PS_LOW,
  PS_HIGH,
  PS_VENTILATE,
  PS_PREEMPTIVE,
  PS_FAULT,
  PS_MANUAL,
};

const char* purifierStateName(PurifierState s);

enum ManualCommand : uint8_t {
  CMD_NONE = 0,  // no new command this tick
  CMD_AUTO,      // release manual override
  CMD_OFF,
  CMD_LOW,
  CMD_HIGH,
  CMD_VENTILATE,
};

// Parses "auto" | "off" | "low" | "high" | "ventilate" (case-sensitive).
ManualCommand parseManualCommand(const char* s);

struct PurifierInputs {
  uint32_t nowMs;
  bool indoorPm25Valid;
  float indoorPm25;      // ug/m3
  bool indoorNo2Valid;
  float indoorNo2;       // ppb
  bool outdoorValid;     // fresh outdoor reading available (not stale)
  float outdoorPm25;     // ug/m3
  bool forecastSpike;    // forecaster predicts unhealthy AQI within 3 h
  ManualCommand command; // one-shot command event
};

struct PurifierOutputs {
  uint8_t fanLevel;   // 0..3
  bool damperOpen;
};

struct PurifierConfig {
  float lowOnPm25, lowOffPm25;    // IDLE <-> LOW
  float highOnPm25, highOffPm25;  // LOW  <-> HIGH
  float ventOutdoorMaxPm25;       // outdoor must be below this to ventilate
  float ventDeltaOn, ventDeltaOff;  // indoor - outdoor PM2.5 margin
  float no2VentOn, no2VentOff;    // indoor NO2 (ppb) that triggers ventilation
  float safetyOverridePm25;       // manual off/low is overridden above this
  uint32_t minDwellMs;            // minimum time before de-escalating
  uint32_t manualTimeoutMs;       // MANUAL reverts to auto after this
};

PurifierConfig defaultPurifierConfig();

class PurifierFsm {
 public:
  explicit PurifierFsm(const PurifierConfig& cfg = defaultPurifierConfig());

  void reset(uint32_t nowMs);
  // Run one evaluation step. Returns true if the state changed.
  bool step(const PurifierInputs& in);

  PurifierState state() const { return state_; }
  PurifierOutputs outputs() const { return out_; }
  uint32_t enteredAtMs() const { return enteredAt_; }
  uint32_t transitionCount() const { return transitions_; }
  bool safetyOverrideActive() const { return safetyOverride_; }

  static PurifierOutputs outputsFor(PurifierState s);

 private:
  PurifierState desiredAuto(const PurifierInputs& in) const;
  void enter(PurifierState s, uint32_t nowMs);

  PurifierConfig cfg_;
  PurifierState state_;
  ManualCommand manualCmd_;  // which manual setting is active in PS_MANUAL
  PurifierOutputs out_;
  uint32_t enteredAt_;
  uint32_t transitions_;
  bool safetyOverride_;
};

}  // namespace aq
