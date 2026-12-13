# SP-19: Embedded architecture (Member 1)

*Draft for the M1 section of the IEEE report: embedded architecture, HAL, FSM and simulation.*

## 1. Overview

Each zone has **outdoor** and **indoor** ESP32 nodes. Both run the same firmware;
the role is chosen at build time (`pio run -e outdoor` / `-e indoor`).

| | Outdoor node | Indoor node |
|---|---|---|
| Sensors | PM2.5, NO2, humidity, temperature | same |
| Publishes | telemetry | telemetry + purifier state |
| Subscribes | none | outdoor telemetry (own zone), forecast, commands |
| Actuators | status LED | HEPA relay, fan PWM, ventilation damper servo, AQI LEDs, status LED |
| Logic | validation + AQI | validation + AQI + forecaster + purifier FSM |

The code is split into two layers:

* **`lib/aq_core`: portable core.** AQI, sensor validation, the purifier FSM, JSON, the
  ring buffer, the forecaster interface and the PMS5003 parser. It has **no Arduino/ESP-IDF
  dependency**, so all of it is unit-tested on a PC (`pio test -e native`).
* **`src/`: platform layer.** The ESP32 HAL drivers, the FreeRTOS tasks and the MQTT transport.

```mermaid
flowchart LR
  subgraph HAL["HAL (src/hal)"]
    PM[PM2.5 driver<br/>pot mock / PMS5003]
    NO2[NO2 driver<br/>pot mock]
    DHT[DHT22]
    ACT[Actuators<br/>relay, PWM, servo, LEDs]
  end
  subgraph Core1["Core 1"]
    ST[sensorTask<br/>2 s, vTaskDelayUntil]
    CT[controlTask<br/>AQI, forecaster, FSM, JSON]
  end
  subgraph Core0["Core 0"]
    CM[commsTask<br/>Wi-Fi, MQTT, offline buffer]
  end
  PM & NO2 & DHT --> ST
  ST -- snapshotQ --> CT
  CT --> ACT
  CT -- publishQ --> CM
  CM -- cmdQ / inbound (mutex) --> CT
  CM <--> BROKER[(MQTT broker)]
```

## 2. FreeRTOS task model (non-blocking)

| Task | Core | Prio | Period | Owns |
|---|---|---|---|---|
| `sensorTask` | 1 | 3 | 2 s fixed (`vTaskDelayUntil`) | SensorHub: ADC, DHT22, UART |
| `controlTask` | 1 | 3 | event-driven (queue + 50 ms wake-up for the button) | FSM, actuators, forecaster, JSON encoding |
| `commsTask` | 0 | 2 | 20 ms service loop | Wi-Fi, PubSubClient, offline ring buffer, status LED |

Design rules:

* **No `delay()` in application code.** The only blocking calls are FreeRTOS primitives
  with timeouts. The single `delay(200)` runs in `setup()`, before any task starts.
* **Each driver is owned by one task.** Data crosses task boundaries only through
  queues (`snapshotQ`, `publishQ`, `cmdQ`) or the mutex-protected `InboundState`.
  PubSubClient is not thread-safe, so only `commsTask` touches it.
* **Network isolation.** A slow or failing MQTT connect blocks only `commsTask` on core 0.
  Sensing and purifier control on core 1 keep running, so the purifier works
  correctly offline.
* **Back-pressure.** If `controlTask` falls behind, `sensorTask` drops the *oldest*
  snapshot rather than blocking.
* **Watchdog.** `sensorTask` and `controlTask` register with the ESP32 Task Watchdog.
  A hung sensor read or a control deadlock resets the node.
* **Button** uses a debounced `IRAM_ATTR` interrupt that only increments a counter.
  All the work happens in `controlTask`.

## 3. Hardware Abstraction Layer

Application code depends only on the interfaces in `lib/aq_core/src/sensor_hal.h`:
`IParticulateSensor`, `IGasSensor`, `IClimateSensor` and `IPurifierActuators`.

| Interface | Simulation driver (Wokwi) | Real-hardware driver |
|---|---|---|
| `IParticulateSensor` | `AnalogPmMock`: slide pot on GPIO34, square-law 0–500 µg/m³, ±2 % noise, fault switch | `Pms5003Uart`: PMS5003 on UART2, frame parser unit-tested (`-DAQ_USE_PMS5003`) |
| `IGasSensor` | `AnalogNo2Mock`: slide pot on GPIO35, 0–1000 ppb | same class with a calibrated curve for an analog EC/MOS NO2 sensor |
| `IClimateSensor` | `DhtClimate`: DHT22 on GPIO4 | same |
| `IPurifierActuators` | `Esp32Actuators`: relay GPIO26, fan PWM GPIO25, servo GPIO13, LEDs 19/18/21 | same |

The square-law mapping gives the potentiometer fine resolution at the low,
health-relevant end of the scale (0–35 µg/m³) while still reaching smog-season values.
Only ADC1 pins are used, because ADC2 can't be read while Wi-Fi is active.

### Sensor validation and fault handling (`SensorValidator`)

Every raw sample passes through a per-channel validator:

1. **Rejection:** driver failure, NaN/Inf, or values outside the physical range
   (PM2.5 0–1000 µg/m³, NO2 0–2000 ppb, RH 0–100 %, T −40–85 °C).
2. **Stuck-at detection:** 60 bit-identical PM2.5/NO2 readings (2 min) count as a failure.
3. **Debounce:** `OK → DEGRADED` on the first failure (the last good value is held and
   marked degraded), `→ FAULT` after 3 consecutive failures. Leaving FAULT needs
   3 consecutive good readings, so a flapping connector can't make the purifier chatter.
4. **Smoothing:** an EMA (α = 0.5) on PM2.5 and NO2.

A faulted channel is sent as JSON `null` with `health:"fault"`, so it never appears as a fake zero.

## 4. Purifier finite state machine

```mermaid
stateDiagram-v2
  [*] --> IDLE
  IDLE --> LOW: PM2.5 > 12
  LOW --> IDLE: PM2.5 < 9 (after dwell)
  IDLE --> HIGH: PM2.5 ≥ 35.5
  LOW --> HIGH: PM2.5 ≥ 35.5
  HIGH --> LOW: PM2.5 < 25 (after dwell)
  IDLE --> VENTILATE: indoor source* and outdoor clean
  VENTILATE --> LOW: outdoor dirty / stale / spike
  IDLE --> PREEMPTIVE: spike forecast
  PREEMPTIVE --> HIGH: PM2.5 ≥ 35.5
  PREEMPTIVE --> IDLE: forecast cleared (after dwell)
  IDLE --> FAULT: indoor PM2.5 sensor fault
  LOW --> FAULT
  HIGH --> FAULT
  FAULT --> IDLE: sensor recovered (re-evaluated immediately)
  IDLE --> MANUAL: button / dashboard command
  MANUAL --> IDLE: "auto" or 2 h timeout
  MANUAL --> HIGH: safety override (PM2.5 ≥ 125.5 with fan off/low)
```

\*An indoor source means indoor PM2.5 ≥ outdoor + 10 µg/m³, or indoor NO2 ≥ 100 ppb
(for example, a gas stove).

| State | Fan | Damper | Purpose |
|---|---|---|---|
| IDLE | 0 | closed | clean air |
| LOW | 1 | closed | recirculate through HEPA |
| HIGH | 3 | closed | boost filtration |
| VENTILATE | 1 | **open** | flush an indoor source while outdoor air is clean |
| PREEMPTIVE | 1 | closed | smog spike forecast: seal and pre-filter |
| FAULT | 2 | closed | fail-safe: keep filtering when indoor readings are unknown |
| MANUAL | user | user | button or dashboard override |

The thresholds are tied to the EPA 2024 PM2.5 AQI bands (9.0 / 35.4 / 125.4 µg/m³)
and live in `defaultPurifierConfig()`.

Anti-chatter and safety rules:

* **Hysteresis.** Each threshold has separate on and off levels.
* **Asymmetric dwell.** Moving to a higher fan level happens immediately. Moving down
  waits 30 s in the current state. A unit test shows that noise of ±1 µg/m³ around a
  threshold for 5 minutes causes at most one transition.
* **Smog-city default: the damper stays closed.** VENTILATE needs fresh outdoor
  data (less than 60 s old), outdoor PM2.5 < 12 and no spike forecast.
* **Fail-safe.** A sensor fault enters FAULT immediately (no dwell). On recovery, the FSM
  goes straight to the state the fresh data calls for.
* **Manual override** times out after 2 h. A safety override forces HIGH if indoor PM2.5
  reaches "very unhealthy" while the user has the fan off or on low.
* `millis()` wrap-around at 49.7 days is handled with unsigned subtraction (tested).

## 5. AQI

`aqi.cpp` follows the US EPA piecewise-linear formula. It uses the **2024 PM2.5 breakpoints**
(Good 0–9.0, Moderate 9.1–35.4, USG 35.5–55.4, Unhealthy 55.5–125.4, Very Unhealthy
125.5–225.4, Hazardous 225.5+) and the NO2 1-hour ppb breakpoints. The overall AQI is the
maximum of the two sub-indices, and the dominant pollutant is reported with it.
The node reports an instantaneous AQI from the smoothed reading. The regulatory 24-hour
average can be computed from InfluxDB history.

## 6. Forecaster integration point

The FSM consumes a single boolean, "spike expected within 3 h", which comes from:

1. a **fresh** (under 15 min) message on `aq/{zone}/forecast`, if the model runs off-device, or
2. the on-device `IForecaster`, which runs once a minute on a 60-sample, 1-per-minute
   PM2.5 history window.

`TrendForecaster` (a least-squares linear trend extrapolated 3 h) is a **placeholder** so
the PREEMPTIVE path can be demonstrated now. The trained Edge Impulse model replaces it
by implementing the same interface (see `forecaster.h`).

## 7. Simulation

| Node | Wokwi project | Parts |
|---|---|---|
| Outdoor | `wokwi/outdoor` | ESP32 DevKit-C, DHT22, 2 slide pots (PM2.5, NO2), fault switch, status LED |
| Indoor | `wokwi/indoor` | the outdoor parts, plus MODE button, HEPA relay, fan LED (PWM), damper servo, AQI LEDs (G/Y/R) |

The nodes talk to each other only through the MQTT broker, as they would in the field.
`scripts/mqtt_demo.py` can stand in for the outdoor node, the forecaster or the
dashboard during demos.

## 8. Verification

| Suite | Tests | What it covers |
|---|---|---|
| `test_aqi` | 8 | every PM2.5/NO2 breakpoint edge, truncation, invalid input, dominant pollutant |
| `test_validator` | 10 | degrade/fault/recovery debounce, range/NaN rejection, stuck sensor, EMA, SensorHub with fake HAL, channel isolation |
| `test_fsm` | 29 | every state and transition, hysteresis, dwell, no-chatter, ventilation guards, fault fail-safe, manual/timeout/safety override, `millis()` rollover |
| `test_json` | 11 | telemetry schema, null on fault, buffer overflow, round-trip outdoor→indoor parse, command/forecast parsing, topics |
| `test_pms5003` | 5 | frame parse, resync after garbage, checksum, back-to-back frames, bad length |
| `test_forecast` | 7 | placeholder forecaster, ring buffer FIFO/overwrite |
| **Total** | **70** | all passing, also under AddressSanitizer and UndefinedBehaviorSanitizer |

Simulation test scenarios for the demo and viva:

1. Move the indoor PM2.5 slider up step by step: IDLE → LOW → HIGH. The fan LED gets brighter and the AQI LED goes green → yellow → red.
2. Move the slider down: the node stays in HIGH for 30 s (dwell), then steps down.
3. Flip the fault switch: after 3 failed reads (about 6 s) it enters FAULT, with the fan at medium and the damper closed.
   The telemetry shows `"pm25": null` and `health.pm25: "fault"`. Flip it back to recover after about 6 s.
4. `mqtt_demo.py outdoor 4 --repeat 10` and then raise indoor PM2.5 to about 25: VENTILATE, and the servo opens to 90°.
   Switch to `mqtt_demo.py outdoor 180 --repeat 10`: after the 30 s dwell, the damper closes and the node goes to LOW.
   (Stopping the outdoor feed has the same effect after 60 s, because the data goes stale.)
5. `mqtt_demo.py forecast on` with clean indoor air: PREEMPTIVE.
6. Press MODE: MANUAL LOW → HIGH → VENTILATE → OFF → AUTO.
   `mqtt_demo.py cmd high` does the same from the dashboard.
7. With the team's Docker Mosquitto, run `docker stop` on the broker: purifier control keeps working and
   telemetry is buffered. Start it again: the backlog is flushed (watch `seq` in `mqtt_demo.py watch`).
8. LWT: stop the indoor simulation without a clean disconnect. About 20 s later (1.5 × the 15 s keep-alive)
   the broker publishes the retained `offline` on the node's `status` topic. Restart it and `status` returns to `online`.
