# SP-19: firmware interface contract (M1 ↔ M2 / M3 / M4)

This file is the single place that defines what the ESP32 nodes send and accept.
If you change anything here, change the matching code in `lib/aq_core/src/topics.h`
or `telemetry_json.cpp`, and the unit tests in `test/test_json`.

## 1. MQTT topics (proposed by M1, **M2 owns the final version**)

| Topic | Direction | QoS | Retain | Payload |
|---|---|---|---|---|
| `aq/{zone}/{role}/{node}/telemetry` | node → broker | 1 | no | Telemetry v1 (§2), every 10 s |
| `aq/{zone}/indoor/{node}/state` | indoor node → broker | 1 | **yes** | Purifier state (§3), on every FSM transition |
| `aq/{zone}/{role}/{node}/status` | node → broker | 1 | **yes** | `"online"` on connect; `"offline"` via **LWT** |
| `aq/{zone}/indoor/{node}/cmd` | dashboard → indoor node | 1 | no | `{"cmd":"auto\|off\|low\|high\|ventilate"}` |
| `aq/{zone}/forecast` | forecaster → nodes | 1 | yes | Forecast (§4) |
| `aq/{zone}/outdoor/+/telemetry` | indoor node subscribes | 1 | n/a | read to decide whether ventilating is safe |

`{role}` is `outdoor` or `indoor`. Node IDs in the build: `out-z1-01` and `in-z1-01`, zone `z1`.

> **Public broker note:** while you are developing on `broker.hivemq.com`, set a unique
> `AQ_ZONE_ID` (for example `sp19t7-z1`) so you don't get messages from other students.

## 2. Telemetry v1 (for M3: Node-RED → InfluxDB)

```json
{
  "v": 1,
  "node": "in-z1-01",
  "zone": "z1",
  "role": "indoor",
  "seq": 42,
  "ts": 1765600000,
  "up_ms": 123456,
  "pm25": 35.3,
  "no2": 40.0,
  "hum": 55.0,
  "temp": 24.1,
  "aqi": 101,
  "aqi_cat": "usg",
  "dominant": "pm25",
  "health": { "pm25": "ok", "no2": "ok", "hum": "ok", "temp": "degraded" },
  "purifier": { "state": "HIGH", "fan": 3, "damper": "closed",
                "override": false, "forecast_spike": true },
  "fw": "1.0.0"
}
```

| Field | Type | Notes |
|---|---|---|
| `v` | int | schema version, currently `1` |
| `seq` | uint32 | sample counter (+1 every 2 s). Telemetry carries every 5th sample, so consecutive messages normally differ by 5. A bigger jump means lost messages |
| `ts` | uint32 \| null | UTC epoch seconds from NTP. **`null` until NTP syncs, so use the receive time then** |
| `up_ms` | uint32 | node uptime. A reset back to 0 means the node rebooted |
| `pm25` | float \| null | µg/m³, 0.1 resolution, EMA-smoothed. **`null` = sensor fault** |
| `no2` | float \| null | ppb |
| `hum` / `temp` | float \| null | %RH / °C |
| `aqi` | int \| null | US EPA AQI (2024 PM2.5 breakpoints) = max(PM2.5, NO2 sub-index) |
| `aqi_cat` | string | `good, moderate, usg, unhealthy, very_unhealthy, hazardous, invalid` |
| `dominant` | string | `pm25, no2, none` |
| `health.*` | string | `ok` / `degraded` (holding the last good value) / `fault` |
| `purifier` | object | **indoor nodes only**, absent on outdoor nodes |

Suggested InfluxDB mapping (M3 decides): measurement `air_quality`, tags `zone, node, role`,
fields `pm25, no2, hum, temp, aqi, fan`, plus `state` as a string field.

## 3. Purifier state (retained)

```json
{"v":1,"node":"in-z1-01","zone":"z1","ts":1765600000,
 "state":"VENTILATE","fan":1,"damper":"open","override":false,"forecast_spike":false}
```

States: `IDLE, LOW, HIGH, VENTILATE, PREEMPTIVE, FAULT, MANUAL`
(see `docs/embedded-architecture.md` §4).

## 4. Forecast input (for M4)

If the TinyML model runs on the gateway or backend instead of the ESP32, publish:

```json
{"spike": true, "pm25_3h": 61.2, "aqi_3h": 154}
```

`spike` is required. A forecast message overrides the on-device placeholder for 15 minutes.
If the model runs **on the ESP32**, implement `aq::IForecaster`
(`lib/aq_core/src/forecaster.h`) and replace `TrendForecaster` in
`src/tasks/control_task.cpp`. The node already keeps a 60-sample, 1-per-minute
PM2.5 history window that it passes to `predict()`.

## 5. Transport hook (for M2)

`src/net/mqtt_transport.h` defines `IMqttTransport`. The included `PubSubTransport`:

* connects over Wi-Fi with exponential back-off (1 s → 30 s)
* sets the **LWT** (`status` topic, retained `"offline"`, QoS 1) and publishes `"online"` once connected
* switches to **mutual TLS** automatically when you fill `caCert`, `clientCert` and
  `clientKey` in `TransportConfig` (see `src/tasks/comms_task.cpp`, look for `M2:`).
  When you enable TLS, also raise `STACK_COMMS` to about 12 KB in `src/config.h`.
* re-subscribes after every reconnect

**Offline buffering is already handled on the node.** While the broker is unreachable,
telemetry goes into a 20-message RAM ring buffer (about 200 s of data). When the
connection comes back, it's flushed oldest-first at a paced rate. If the buffer
overflows, the oldest messages are dropped. Watch `seq` for gaps.
