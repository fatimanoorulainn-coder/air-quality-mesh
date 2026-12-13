# SP-19: Smart Ambient Air-Quality, Smog-Forecasting & Automated Purifier Mesh
## Member 1: Embedded Systems & Firmware

ESP32 + FreeRTOS firmware for the **outdoor** and **indoor** air-quality nodes, simulated in Wokwi.

| M1 deliverable | Where |
|---|---|
| Multi-node ESP32 Wokwi simulation | `wokwi/outdoor`, `wokwi/indoor` |
| Sensor HAL (PM2.5, NO2, humidity/temperature) | `lib/aq_core/src/sensor_hal.h` (interfaces), `src/hal/` (ESP32 drivers) |
| Non-blocking FreeRTOS firmware | `src/tasks/` (sensor / control / comms tasks), `src/main.cpp` |
| Purifier FSM | `lib/aq_core/src/purifier_fsm.*` |
| JSON serialization | `lib/aq_core/src/telemetry_json.*` |
| Sensor-failure and FSM tests | `test/` (70 Unity tests) |
| MQTT hook-up for M2 | `src/net/mqtt_transport.h` |
| Embedded architecture documentation | `docs/embedded-architecture.md` |
| Interface contract for M2/M3/M4 | `docs/interfaces.md` |

---

## 1. Setup (one time)

1. Install **VS Code** with the **PlatformIO IDE** and **Wokwi Simulator** extensions.
2. In VS Code, run *Wokwi: Request a New License* (it's free).
3. Open this folder in VS Code. PlatformIO downloads the ESP32 toolchain and libraries on the first build.

## 2. Build, test, simulate

```bash
pio test -e native            # 70 unit tests on your PC (no ESP32 needed)
pio run -e indoor             # build indoor-node firmware
pio run -e outdoor            # build outdoor-node firmware
```

**Run the indoor node:** Command Palette → *Wokwi: Select Config File* → `wokwi/indoor/wokwi.toml`
→ *Wokwi: Start Simulator*. Open the serial monitor in the simulator tab.

**Run the outdoor node at the same time** in a terminal, with the Wokwi CLI:
```bash
export WOKWI_CLI_TOKEN=...     # from https://wokwi.com/dashboard/ci
wokwi-cli wokwi/outdoor --timeout 600000   # run for 10 min
```
…or skip it and fake the outdoor node from your laptop:
```bash
pip install paho-mqtt
python scripts/mqtt_demo.py watch                    # see everything the nodes publish
python scripts/mqtt_demo.py outdoor 4 --repeat 10    # clean outdoor air
python scripts/mqtt_demo.py forecast on              # pretend the model predicts a smog spike
python scripts/mqtt_demo.py cmd high                 # dashboard override
```

> Both nodes reach the broker through Wokwi's internet gateway. By default they use the public
> `broker.hivemq.com` on port 1883. **Change `AQ_ZONE_ID` in `platformio.ini` to something
> unique to your team** so you don't get other students' messages. To use the team's Docker
> Mosquitto instead, set `AQ_MQTT_HOST` to `host.wokwi.internal`. That needs the Wokwi
> private IoT gateway running on your PC (see Wokwi's ESP32 Wi-Fi docs).

## 3. Using the simulation

| Control | Indoor & outdoor | Effect |
|---|---|---|
| Slide pot 1 (GPIO34) | PM2.5 | 0–500 µg/m³; square-law, so the left half covers 0–125 |
| Slide pot 2 (GPIO35) | NO2 | 0–1000 ppb |
| DHT22 (click it) | humidity / temperature | adjust in the part's popup |
| Slide switch (GPIO27) | **fault injection** | switch to the GND side to simulate a dead PM2.5 sensor |
| Blue LED (GPIO23) | status | blinking = connecting, solid = MQTT connected |

| Indoor only | GPIO | Meaning |
|---|---|---|
| MODE button | 14 | cycles MANUAL LOW → HIGH → VENTILATE → OFF → back to AUTO |
| Relay | 26 | HEPA purifier power |
| White LED | 25 | fan speed (PWM brightness: off / low / medium / high) |
| Servo | 13 | ventilation damper: 0° closed, 90° open |
| Green / yellow / red LEDs | 19 / 18 / 21 | AQI band (yellow + red = unhealthy for sensitive groups) |

Example serial output:
```
[fsm] IDLE -> LOW  fan=1 damper=closed pm25=18.4 out=nan
[telemetry] {"v":1,"node":"in-z1-01","zone":"z1","role":"indoor","seq":15,...}
[fsm] LOW -> FAULT  fan=2 damper=closed pm25=nan out=nan
```

The full list of demo scenarios is in `docs/embedded-architecture.md` §8.

## 4. Project layout

```
platformio.ini          envs: outdoor, indoor (ESP32), native (host unit tests)
lib/aq_core/src/        portable core, no Arduino dependency, unit-tested
  aq_types.h            shared types
  sensor_hal.h          HAL interfaces
  sensor_validator.*    range / NaN / stuck checks, OK-DEGRADED-FAULT debounce, EMA
  sensor_hub.*          reads all sensors and returns a validated snapshot
  aqi.*                 US EPA AQI (2024 PM2.5 breakpoints) + NO2
  purifier_fsm.*        HEPA / ventilation FSM
  telemetry_json.*      JSON encode / decode (ArduinoJson 7)
  topics.h              MQTT topic builder
  forecaster.*          IForecaster interface + placeholder trend model
  ring_buffer.h         heap-free ring buffer
  pms5003.*             PMS5003 UART frame parser (for real hardware)
src/
  main.cpp              creates queues / mutex, starts the tasks
  config.h              pin map, periods, stack sizes
  app.h                 objects shared between tasks
  hal/esp32_hal.*       ESP32 drivers (pot mocks, DHT22, PMS5003, actuators)
  net/                  IMqttTransport + PubSubClient implementation (LWT, mTLS hook)
  tasks/                sensor_task, control_task, comms_task
test/                   Unity suites + fake HAL (test/support/fakes.h)
wokwi/{outdoor,indoor}  diagram.json + wokwi.toml per node
scripts/                mqtt_demo.py, run_tests_gcc.sh
docs/                   embedded-architecture.md, interfaces.md
.github/workflows/      starter CI (tests + build) for M4 to merge
```

## 5. Hand-offs to teammates

* **M2 (MQTT / security):** finalize topics in `topics.h`. Put certificates into
  `TransportConfig` in `src/tasks/comms_task.cpp` (look for `M2:`) and mTLS switches on
  automatically. The LWT and reconnect back-off are already wired in.
  Need 6LoWPAN? Implement `IMqttTransport`.
* **M3 (backend):** the telemetry schema and the suggested Influx mapping are in `docs/interfaces.md` §2.
* **M4 (TinyML / CI / OTA):** implement `IForecaster` with the Edge Impulse library, or publish
  to `aq/{zone}/forecast`. The default partition table already has two OTA slots.
  Merge `.github/workflows/firmware.yml` into the main pipeline.

## 6. Switching to real hardware

Build with `-DAQ_USE_PMS5003` to read a Plantower PMS5003 on UART2 (RX 16, TX 17)
instead of the PM2.5 potentiometer. Nothing else changes, because control logic only sees the HAL interface.
