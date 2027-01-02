# SP-19: Smart Ambient Air-Quality, Smog-Forecasting & Automated Purifier Mesh

An IoT system that monitors indoor and outdoor air quality with ESP32 nodes, sends telemetry over MQTT (with TLS/mTLS on the team broker), stores and visualizes it in real time, and controls an air purifier automatically. It also provides the foundation for three-hour AQI forecasting with TinyML.

## Contents

- [Features and Status](#features-and-status)
- [System Architecture](#system-architecture)
- [Technology Stack](#technology-stack)
- [Hardware and Firmware](#hardware-and-firmware)
- [Getting Started](#getting-started)
- [Communication and Data](#communication-and-data)
- [Dashboards](#dashboards)
- [Forecasting](#forecasting)
- [Testing and DevOps](#testing-and-devops)
- [Security and Privacy](#security-and-privacy)
- [Repository Structure](#repository-structure)
- [Team](#team)
- [Documentation](#documentation)
- [Final Report and Demo](#final-report-and-demo)

## Features and Status

| Feature | Status |
|---|---|
| Indoor and outdoor ESP32 nodes (Wokwi simulation) | Implemented |
| Automated purifier control (finite-state machine) | Implemented |
| Unity tests for the portable firmware core | Implemented |
| MQTT broker with certificate authentication and ACL | Implemented |
| Node-RED, InfluxDB and Grafana backend | Implemented |
| Live WebSocket dashboard with PM2.5 history | Implemented |
| Three-hour AQI forecasting (TinyML) | In integration |
| Public AQI view, zone comparison and location fuzzing | In integration |
| GitHub Actions CI, OTA update and rollback | In integration |

## System Architecture

```mermaid
flowchart TD
    IN["Indoor ESP32 node<br/>sensors + purifier control"] <--> MQ
    OUT["Outdoor ESP32 node<br/>sensors"] <--> MQ
    MQ["Mosquitto MQTT broker<br/>TLS/mTLS + ACL, via network gateway"] --> NR["Node-RED<br/>validation and processing"]
    NR --> DB[("InfluxDB")]
    DB --> GF["Grafana"]
    NR -->|WebSocket| PD["Public dashboard"]
    DB -.-> ML["TinyML 3-hour AQI forecast"]
    ML -.-> RESP["Intelligent response"]
```

Dotted lines show forecasting components still being integrated.

## Technology Stack

| Layer | Technologies |
|---|---|
| Embedded | ESP32, C++, Arduino framework, FreeRTOS, PlatformIO, Wokwi |
| Sensors | PMS5003, DHT22, simulated inputs |
| Communication | MQTT, PubSubClient, Eclipse Mosquitto |
| Security | TLS, mTLS, X.509 certificates, ACL |
| Backend | Node-RED, Node.js, InfluxDB 2.7 |
| Visualization | Grafana, HTML, CSS, JavaScript, WebSocket |
| Machine learning | Python, Edge Impulse, TinyML |
| DevOps and testing | Docker Compose, Unity, GitHub Actions, Git |

## Hardware and Firmware

### Sensors

| Measurement | Simulation (Wokwi) | Real hardware |
|---|---|---|
| PM2.5 | Potentiometer | PMS5003 (UART2: RX GPIO 16, TX GPIO 17) |
| NO2 | Potentiometer | Not yet specified |
| Temperature and humidity | DHT22 | DHT22 |

To use a physical PMS5003, add `-DAQ_USE_PMS5003` to the build flags in `platformio.ini`. The sensor hardware abstraction layer keeps application logic independent of the physical sensor.

### FreeRTOS tasks

- **Sensor task:** reads and validates measurements.
- **Control task:** evaluates air quality and drives the purifier.
- **Communication task:** serializes and publishes telemetry.

### Purifier states

The finite-state machine adjusts fan speed and ventilation using sensor readings and the operating mode. Its states and modes are `AUTO`, `LOW`, `HIGH`, `VENTILATE`, `OFF` and `FAULT`.

## Getting Started

### Prerequisites

- Visual Studio Code with the PlatformIO IDE and Wokwi Simulator extensions
- Docker Desktop
- Python 3
- Git

### 1. Clone the repository

```bash
git clone https://github.com/fatimanoorulainn-coder/air-quality-mesh.git
cd air-quality-mesh
```

Run all following commands from the project root.

### 2. Test and build the firmware

```bash
pio test -e native    # run unit tests
pio run -e indoor     # build indoor node
pio run -e outdoor    # build outdoor node
```

### 3. Configure credentials

Private keys, certificates and secrets are not stored in the repository. Before starting the secured broker, place your locally generated certificates in `broker/certs/` and check the settings in `broker/config/`.

### 4. Start the backend

```bash
docker compose up -d --build
docker compose ps
```

| Service | Purpose | URL |
|---|---|---|
| Node-RED | Telemetry processing | http://localhost:1880 |
| InfluxDB | Time-series storage | http://localhost:8086 |
| Grafana | Monitoring dashboards | http://localhost:3000 |

### 5. Start the public dashboard

```bash
python -m http.server 5500 --directory dashboard
```

Open http://localhost:5500.

### 6. Run the simulation

In VS Code, open the Command Palette, choose **Wokwi: Select Config File**, select `wokwi/indoor/wokwi.toml` or `wokwi/outdoor/wokwi.toml`, then choose **Wokwi: Start Simulator**.

The outdoor node can also run from the Wokwi CLI (PowerShell):

```powershell
$env:WOKWI_CLI_TOKEN = "YOUR_WOKWI_TOKEN"
wokwi-cli wokwi/outdoor --timeout 600000
```

### 7. Send test telemetry

Configure the broker settings in the script first, then run:

```bash
pip install paho-mqtt
python scripts/mqtt_demo.py watch                 # monitor messages
python scripts/mqtt_demo.py outdoor 4 --repeat 10 # simulate outdoor readings
python scripts/mqtt_demo.py forecast on           # send a forecast message
python scripts/mqtt_demo.py cmd high              # command the purifier
```

Run `watch` in its own terminal.

### 8. Stop the backend

```bash
docker compose down
```

This keeps stored data. Adding `-v` deletes the database volumes.

## Communication and Data

MQTT carries sensor telemetry, node status and purifier commands, with Last Will and Testament, connection monitoring and reconnection handling. Topic names are defined in `lib/aq_core/src/topics.h`, and message contracts in `docs/interfaces.md`.

The secured team broker uses certificate authentication and ACLs. The firmware also has a public HiveMQ configuration for **basic demonstrations only**. Do not send sensitive data through it.

**Pipeline:** sensor nodes → Mosquitto → Node-RED (parse, validate, transform) → InfluxDB and WebSocket → Grafana and public dashboard.

**InfluxDB schema**

| Item | Value |
|---|---|
| Organization | `sp19` |
| Bucket | `air_quality` |
| Measurement | `air_quality` |
| Fields | `pm25`, `no2`, `temp`, `hum`, `seq` |
| Tags | `node`, `zone`, `role` |

## Dashboards

The Grafana dashboard, **SP-19 Smart Air Quality Monitoring**, shows live PM2.5, NO2, temperature, humidity and a PM2.5 comparison by sensor.

The public dashboard shows live telemetry and PM2.5 history. Planned additions are current AQI, indoor/outdoor and zone comparisons, and three-hour forecasts.

## Forecasting

The forecasting workflow is:

1. Collect historical sensor readings.
2. Clean the data and handle missing or invalid values.
3. Prepare input features and train the model.
4. Evaluate with MAE and RMSE.
5. Optimize for edge inference and integrate the output.

## Testing and DevOps

Testing covers sensor validation, purifier state transitions, MQTT communication, broker authentication, telemetry validation, data storage, dashboard updates, forecast accuracy and OTA rollback. The Unity tests run with `pio test -e native`.

Code is managed on GitHub. GitHub Actions is intended to automate testing and build validation, and Docker Compose provides consistent backend deployment.

## Security and Privacy

- Certificate-based MQTT authentication over TLS/mTLS
- Broker access-control lists
- Validation of incoming telemetry
- Separated backend services
- Secrets, keys and certificates kept out of version control
- Location fuzzing for public data (in integration)

## Repository Structure

```text
SP-19/
├── platformio.ini
├── compose.yaml
├── lib/aq_core/src/    # portable logic: AQI, FSM, validation, telemetry
├── src/                # ESP32 application: HAL, networking, tasks
├── test/               # unit tests
├── wokwi/              # indoor and outdoor simulations
├── scripts/            # MQTT demo and test scripts
├── broker/             # Mosquitto configuration and certificates
├── gateway/            # network gateway
├── dashboard/          # public web dashboard
├── docs/               # project documentation
└── .github/workflows/  # CI workflows
```

## Team

| Member | Name | Responsibility | Key deliverables |
|---|---|---|---|
| 1 | Fatima Noorulain (BSSE23003) | Embedded systems and firmware | ESP32 firmware, simulations, FSM, unit tests |
| 2 | Hassan Abid (BSSE23015) | Networking and security | MQTT, gateway, TLS/mTLS, ACL, reliability tests |
| 3 | Fatima Khalid (BSSE23104) | Backend and visualization | Docker stack, Node-RED, InfluxDB, Grafana, WebSocket |
| 4 | Muhammad Sher (BSSE23023) | Final documentation and repository maintenance | Final report, final demo video, documentation updates |

## Final Report and Demo

- [Final SP-19 report](docs/final/SP19_report_final.pdf)
- [Final report source](docs/final/SP19_report_final.docx)
- [Final SP-19 demonstration video](docs/final/final_video_sp19.mp4)

## Documentation

| Document | Description |
|---|---|
| [`docs/embedded-architecture.md`](docs/embedded-architecture.md) | Firmware architecture |
| [`docs/interfaces.md`](docs/interfaces.md) | Interfaces and telemetry contracts |
| [`docs/member-3-backend-integration.md`](docs/member-3-backend-integration.md) | Backend integration |
| [`docs/member-3-nodered-flows.json`](docs/member-3-nodered-flows.json) | Node-RED flows |
| [`docs/grafana-dashboard.json`](docs/grafana-dashboard.json) | Grafana dashboard |
| [`docs/handover.txt`](docs/handover.txt) | Backend handover |
