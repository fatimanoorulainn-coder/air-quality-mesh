// SP-19 / M1 - control task.
//   * computes AQI for every validated snapshot
//   * (indoor) maintains the PM2.5 history, runs the forecaster, steps the
//     purifier FSM, drives the actuators and handles the manual button
//   * encodes JSON telemetry / state messages and hands them to commsTask
#include <esp_task_wdt.h>
#include <math.h>

#include "../app.h"
#include "aqi.h"
#include "model_forecaster.h"
#include "purifier_fsm.h"
#include "ring_buffer.h"

#ifdef AQ_ROLE_INDOOR
#include "../hal/esp32_hal.h"
#endif

namespace aq {

namespace {

void queueMessage(OutKind kind, const char* payload, size_t len) {
  if (len == 0 || len >= cfg::MAX_PAYLOAD) return;
  OutMsg m;
  m.kind = kind;
  m.len = (uint16_t)len;
  memcpy(m.payload, payload, len + 1);
  if (xQueueSend(gApp.publishQ, &m, 0) != pdTRUE) {
    Serial.println("[control] publish queue full - message dropped");
  }
}

#ifdef AQ_ROLE_INDOOR
Esp32Actuators actuators;
PurifierFsm fsm;
ModelForecaster forecaster(151);
RingBuffer<float, model::LAGS> outdoorHistory;  // one value per model step
#ifdef AQ_FORECAST_DEMO
const uint32_t MODEL_STEP_MS = 60000;    // demo: 1 minute stands in for 1 hour
#else
const uint32_t MODEL_STEP_MS = 3600000;  // the model was trained on hourly data
#endif
const uint32_t PKT_OFFSET_S = 5 * 3600;  // model hour-of-day is Pakistan time
ForecastResult localForecast = {false, NAN, -1, false};

volatile uint32_t buttonPresses = 0;
volatile uint32_t lastPressMs = 0;

void IRAM_ATTR onButton() {
  uint32_t now = millis();
  if (now - lastPressMs > cfg::BUTTON_DEBOUNCE_MS) {
    lastPressMs = now;
    buttonPresses = buttonPresses + 1;
  }
}

// Button cycles: AUTO -> LOW -> HIGH -> VENTILATE -> OFF -> AUTO
ManualCommand nextButtonCommand(PurifierState st, ManualCommand last) {
  if (st != PS_MANUAL) return CMD_LOW;
  switch (last) {
    case CMD_LOW: return CMD_HIGH;
    case CMD_HIGH: return CMD_VENTILATE;
    case CMD_VENTILATE: return CMD_OFF;
    default: return CMD_AUTO;
  }
}

void applyOutputs(const AqiResult& aqi) {
  PurifierOutputs o = fsm.outputs();
  actuators.setFanLevel(o.fanLevel);
  actuators.setDamperOpen(o.damperOpen);
  actuators.setAqiIndicator(aqi.category);
}
#endif  // AQ_ROLE_INDOOR

void controlTask(void*) {
  // Register the control loop with the watchdog before entering the periodic control cycle.
  esp_task_wdt_add(NULL);
#ifdef AQ_ROLE_INDOOR
  actuators.begin();
  fsm.reset(millis());
  pinMode(cfg::PIN_BUTTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(cfg::PIN_BUTTON), onButton, FALLING);
  uint32_t seenPresses = 0;
  ManualCommand lastManual = CMD_NONE;
  uint32_t lastHistoryMs = 0;
  bool historyStarted = false;
#endif

  SensorSnapshot snap;
  bool haveSnap = false;
  uint8_t sinceLastPublish = 0;
  char json[cfg::MAX_PAYLOAD];

  for (;;) {
    esp_task_wdt_reset();
    ManualCommand cmd = CMD_NONE;

#ifdef AQ_ROLE_INDOOR
    uint32_t presses = buttonPresses;
    if (presses != seenPresses) {
      seenPresses = presses;
      cmd = nextButtonCommand(fsm.state(), lastManual);
    }
#endif
    uint8_t remote;
    if (xQueueReceive(gApp.cmdQ, &remote, 0) == pdTRUE) cmd = (ManualCommand)remote;

    // Wait (briefly) for the next sample; wake up early for button presses.
    bool fresh = xQueueReceive(gApp.snapshotQ, &snap, pdMS_TO_TICKS(50)) == pdTRUE;
    if (fresh) haveSnap = true;
    if (!haveSnap || (!fresh && cmd == CMD_NONE)) continue;

    const bool pmOk = snap.pm25.health != SENSOR_FAULT;
    const bool no2Ok = snap.no2.health != SENSOR_FAULT;
    AqiResult aqi = computeAqi(snap.pm25.value, pmOk, snap.no2.value, no2Ok);

#ifdef AQ_ROLE_INDOOR
    const uint32_t now = millis();
    // ---- network inputs ---------------------------------------------------
    InboundState inbound;
    xSemaphoreTake(gApp.inboundMutex, portMAX_DELAY);
    inbound = gApp.inbound;
    xSemaphoreGive(gApp.inboundMutex);

    // ---- forecaster: outdoor history, one inference per model step --------
    const bool outdoorFresh =
        inbound.haveOutdoor && now - inbound.outdoorAtMs < cfg::OUTDOOR_STALE_MS;
    const uint32_t epoch = epochNow();
    const bool due = historyStarted ? now - lastHistoryMs >= MODEL_STEP_MS
                                    : outdoorFresh && epoch > 0;
    if (due) {
      historyStarted = true;
      lastHistoryMs = now;
      outdoorHistory.push(outdoorFresh ? inbound.outdoor.pm25 : NAN);
      float window[model::LAGS];
      for (size_t i = 0; i < outdoorHistory.size(); ++i) window[i] = outdoorHistory.at(i);
      forecaster.setHour((int)(((epoch + PKT_OFFSET_S) / 3600) % 24));
      localForecast = forecaster.predict(window, outdoorHistory.size(), 60.0f);
      if (localForecast.valid)
        Serial.printf("[forecast] %s: outdoor PM2.5 +3h = %.1f (AQI %d) spike=%d\n",
                      forecaster.name(), localForecast.pm25In3h, localForecast.aqiIn3h,
                      localForecast.spike);
      else
        Serial.printf("[forecast] waiting for history (%u/%d)\n",
                      (unsigned)outdoorHistory.size(), model::LAGS);
    }

    bool remoteForecastFresh =
        inbound.haveForecast && inbound.forecast.valid &&
        now - inbound.forecastAtMs < cfg::REMOTE_FORECAST_STALE_MS;
    bool spike = remoteForecastFresh ? inbound.forecast.spike
                                     : (localForecast.valid && localForecast.spike);

    // ---- FSM ----------------------------------------------------------------
    PurifierInputs in;
    in.nowMs = now;
    in.indoorPm25Valid = pmOk;
    in.indoorPm25 = snap.pm25.value;
    in.indoorNo2Valid = no2Ok;
    in.indoorNo2 = snap.no2.value;
    in.outdoorValid = inbound.haveOutdoor && now - inbound.outdoorAtMs < cfg::OUTDOOR_STALE_MS;
    in.outdoorPm25 = inbound.outdoor.pm25;
    in.forecastSpike = spike;
    in.command = cmd;
    if (cmd != CMD_NONE && cmd != CMD_AUTO) lastManual = cmd;

    PurifierState before = fsm.state();
    bool changed = fsm.step(in);
    applyOutputs(aqi);

    PurifierStatus status;
    status.state = fsm.state();
    status.outputs = fsm.outputs();
    status.safetyOverride = fsm.safetyOverrideActive();
    status.forecastSpike = spike;

    if (changed) {
      Serial.printf("[fsm] %s -> %s  fan=%u damper=%s pm25=%.1f out=%.1f%s%s\n",
                    purifierStateName(before), purifierStateName(status.state),
                    status.outputs.fanLevel, status.outputs.damperOpen ? "open" : "closed",
                    snap.pm25.value, in.outdoorValid ? in.outdoorPm25 : NAN,
                    spike ? " [spike forecast]" : "",
                    status.safetyOverride ? " [SAFETY OVERRIDE]" : "");
      size_t n = serializePurifierState(gApp.id, status, epochNow(), json, sizeof(json));
      queueMessage(OUT_STATE, json, n);
    }
    const PurifierStatus* purifier = &status;
#else
    const PurifierStatus* purifier = 0;
#endif

    // ---- telemetry ---------------------------------------------------------
    if (fresh && ++sinceLastPublish >= cfg::PUBLISH_EVERY_N_SAMPLES) {
      sinceLastPublish = 0;
      size_t n = serializeTelemetry(gApp.id, snap, aqi, purifier, json, sizeof(json));
      if (n > 0) {
        queueMessage(OUT_TELEMETRY, json, n);
        Serial.printf("[telemetry] %s\n", json);
      }
    }
  }
}

}  // namespace

void startControlTask() {
  xTaskCreatePinnedToCore(controlTask, "control", cfg::STACK_CONTROL, NULL,
                          cfg::PRIO_CONTROL, &gApp.controlTask, cfg::CORE_APP);
}

}  // namespace aq
