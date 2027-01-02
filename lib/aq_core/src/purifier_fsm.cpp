#include "purifier_fsm.h"

#include <string.h>

namespace aq {

const char* purifierStateName(PurifierState s) {
  switch (s) {
    case PS_IDLE: return "IDLE";
    case PS_LOW: return "LOW";
    case PS_HIGH: return "HIGH";
    case PS_VENTILATE: return "VENTILATE";
    case PS_PREEMPTIVE: return "PREEMPTIVE";
    case PS_FAULT: return "FAULT";
    case PS_MANUAL: return "MANUAL";
  }
  return "UNKNOWN";
}

ManualCommand parseManualCommand(const char* s) {
  if (s == 0) return CMD_NONE;
  if (strcmp(s, "auto") == 0) return CMD_AUTO;
  if (strcmp(s, "off") == 0) return CMD_OFF;
  if (strcmp(s, "low") == 0) return CMD_LOW;
  if (strcmp(s, "high") == 0) return CMD_HIGH;
  if (strcmp(s, "ventilate") == 0) return CMD_VENTILATE;
  return CMD_NONE;
}

PurifierConfig defaultPurifierConfig() {
  PurifierConfig c;
  // Thresholds anchored to the EPA 2024 PM2.5 AQI bands:
  //   9.0 = top of "good", 35.4 = top of "moderate", 125.4 = top of "unhealthy".
  c.lowOnPm25 = 12.0f;
  c.lowOffPm25 = 9.0f;
  c.highOnPm25 = 35.5f;
  c.highOffPm25 = 25.0f;
  c.ventOutdoorMaxPm25 = 12.0f;
  c.ventDeltaOn = 10.0f;
  c.ventDeltaOff = 4.0f;
  c.no2VentOn = 100.0f;   // top of NO2 "moderate"
  c.no2VentOff = 60.0f;
  c.safetyOverridePm25 = 125.5f;  // "very unhealthy"
  c.minDwellMs = 30UL * 1000UL;
  c.manualTimeoutMs = 2UL * 60UL * 60UL * 1000UL;  // 2 h
  return c;
}

PurifierOutputs PurifierFsm::outputsFor(PurifierState s) {
  PurifierOutputs o = {0, false};
  switch (s) {
    case PS_IDLE: o.fanLevel = 0; break;
    case PS_LOW: o.fanLevel = 1; break;
    case PS_HIGH: o.fanLevel = 3; break;
    case PS_VENTILATE: o.fanLevel = 1; o.damperOpen = true; break;
    case PS_PREEMPTIVE: o.fanLevel = 1; break;
    case PS_FAULT: o.fanLevel = 2; break;
    case PS_MANUAL: break;  // decided by the manual command
  }
  return o;
}

static PurifierOutputs manualOutputs(ManualCommand c) {
  PurifierOutputs o = {0, false};
  switch (c) {
    case CMD_LOW: o.fanLevel = 1; break;
    case CMD_HIGH: o.fanLevel = 3; break;
    case CMD_VENTILATE: o.fanLevel = 1; o.damperOpen = true; break;
    default: break;  // CMD_OFF
  }
  return o;
}

PurifierFsm::PurifierFsm(const PurifierConfig& cfg) : cfg_(cfg) { reset(0); }

void PurifierFsm::reset(uint32_t nowMs) {
  state_ = PS_IDLE;
  manualCmd_ = CMD_NONE;
  out_ = outputsFor(PS_IDLE);
  enteredAt_ = nowMs;
  transitions_ = 0;
  safetyOverride_ = false;
}

void PurifierFsm::enter(PurifierState s, uint32_t nowMs) {
  state_ = s;
  enteredAt_ = nowMs;
  out_ = (s == PS_MANUAL) ? manualOutputs(manualCmd_) : outputsFor(s);
  safetyOverride_ = false;  // re-set by the caller when the override fires
  ++transitions_;
}

PurifierState PurifierFsm::desiredAuto(const PurifierInputs& in) const {
  const float pm = in.indoorPm25;
  const PurifierState cur = state_;

  // 1. Heavy indoor pollution always wins.
  bool high = (cur == PS_HIGH) ? (pm >= cfg_.highOffPm25) : (pm >= cfg_.highOnPm25);
  if (high) return PS_HIGH;

  // 2. Ventilate if the problem is an indoor source and outside is clean.
  bool outdoorClean = in.outdoorValid && in.outdoorPm25 < cfg_.ventOutdoorMaxPm25 &&
                      !in.forecastSpike;
  if (outdoorClean) {
    bool no2 = in.indoorNo2Valid &&
               in.indoorNo2 >= (cur == PS_VENTILATE ? cfg_.no2VentOff : cfg_.no2VentOn);
    float delta = (cur == PS_VENTILATE) ? cfg_.ventDeltaOff : cfg_.ventDeltaOn;
    bool pmSource = pm >= in.outdoorPm25 + delta;
    if (no2 || pmSource) return PS_VENTILATE;
  }

  // 3. Moderate indoor pollution -> recirculate through HEPA.
  bool filtering = (cur == PS_LOW || cur == PS_HIGH);
  bool low = filtering ? (pm >= cfg_.lowOffPm25) : (pm > cfg_.lowOnPm25);
  if (low) return PS_LOW;

  // 4. Smog spike forecast -> seal and pre-filter.
  if (in.forecastSpike) return PS_PREEMPTIVE;

  return PS_IDLE;
}

bool PurifierFsm::step(const PurifierInputs& in) {
  // Process manual overrides before the automatic pollution-control rules.
  const PurifierState before = state_;
  const uint32_t now = in.nowMs;

  // --- manual command events -------------------------------------------
  if (in.command == CMD_AUTO) {
    if (state_ == PS_MANUAL) {
      manualCmd_ = CMD_NONE;
      enter(PS_IDLE, now);
      enteredAt_ = now - cfg_.minDwellMs;  // allow immediate re-evaluation below
    }
  } else if (in.command != CMD_NONE) {
    manualCmd_ = in.command;
    safetyOverride_ = false;
    enter(PS_MANUAL, now);
    return true;
  }

  // --- manual mode ---------------------------------------------------------
  if (state_ == PS_MANUAL) {
    bool timedOut = (uint32_t)(now - enteredAt_) >= cfg_.manualTimeoutMs;
    bool unsafe = in.indoorPm25Valid && in.indoorPm25 >= cfg_.safetyOverridePm25 &&
                  out_.fanLevel < 3;
    if (unsafe) {
      manualCmd_ = CMD_NONE;
      enter(PS_HIGH, now);
      safetyOverride_ = true;
      return true;
    }
    if (!timedOut) return false;
    // Timed out: hand control back to the automatic logic below.
    manualCmd_ = CMD_NONE;
    enter(PS_IDLE, now);
    enteredAt_ = now - cfg_.minDwellMs;
  }

  // --- sensor fault --------------------------------------------------------
  if (!in.indoorPm25Valid) {
    if (state_ != PS_FAULT) enter(PS_FAULT, now);
    return state_ != before;
  }

  // --- automatic control ---------------------------------------------------
  PurifierState target = desiredAuto(in);
  if (target == state_) return state_ != before;

  if (state_ == PS_FAULT) {  // sensor just recovered: act on fresh data now
    enter(target, now);
    return true;
  }

  PurifierOutputs t = outputsFor(target);
  bool escalation = t.fanLevel > out_.fanLevel;
  bool dwellDone = (uint32_t)(now - enteredAt_) >= cfg_.minDwellMs;
  if (escalation || dwellDone) enter(target, now);
  return state_ != before;
}

}  // namespace aq
