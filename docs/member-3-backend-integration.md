# Member 3 – Backend, Data Storage, Visualization and Integration

## 1. Overview

Member 3 is responsible for the backend infrastructure, telemetry processing,
time-series data storage, monitoring dashboards, live data delivery and
integration testing of the SP-19 Smart Ambient Air-Quality Monitoring System.

The backend receives sensor telemetry through an MQTT broker, processes and
validates messages using Node-RED, stores readings in InfluxDB, and presents
monitoring information through Grafana and a public web dashboard.

## 2. System Architecture

The backend data flow is:

ESP32 Sensor Nodes
        |
        | MQTT over TLS
        v
Mosquitto MQTT Broker
        |
        v
Node-RED
        |
        +------> InfluxDB
        |           |
        |           +------> Grafana
        |
        +------> WebSocket
                    |
                    v
             Public AQI Dashboard

The gateway also forwards sensor messages to the MQTT broker.

## 3. Docker Compose Infrastructure

Docker Compose is used to run the backend services together.

The following services are configured:

| Service | Container | Purpose |
|---|---|---|
| Gateway | aq-gateway | Receives sensor packets and forwards telemetry |
| Mosquitto | aq-mosquitto | MQTT message broker |
| Node-RED | aq-nodered | Telemetry processing and routing |
| InfluxDB | aq-influxdb | Time-series data storage |
| Grafana | aq-grafana | Data visualization |

Service access addresses:

- Node-RED: http://localhost:1880
- InfluxDB: http://localhost:8086
- Grafana: http://localhost:3000
- Public dashboard: http://localhost:5500

The gateway exposes UDP port 5683, and the MQTT broker uses port 8883.

To start the infrastructure:

    cd D:\air-quality-mesh
    docker compose up -d

To check service status:

    docker compose ps

To stop the services:

    docker compose down

## 4. MQTT Broker and TLS Security

Eclipse Mosquitto is used as the MQTT broker.

The broker listens on port 8883 and uses TLS client-certificate
authentication.

The broker configuration enables:

- Certificate authority verification.
- Server certificate and private key.
- Mandatory client certificates.
- Certificate identity as MQTT username.
- Anonymous access disabled.
- Access control through an ACL file.

The ACL defines which clients can publish or subscribe to specific topics.

Example telemetry topic:

    aq/z1/outdoor/out-z1-02/telemetry

Example status topic:

    aq/z1/outdoor/out-z1-02/status

Client certificates and private keys are stored locally under
broker/certs/. Private keys and environment credentials must not be
committed to the public repository.

## 5. Node-RED Telemetry Processing

Node-RED subscribes to MQTT telemetry topics using an MQTT input node.

The telemetry processing flow performs the following operations:

1. Receives MQTT messages.
2. Ignores non-telemetry messages.
3. Checks the telemetry version.
4. Validates PM2.5 and NO2 numeric values.
5. Validates temperature and humidity values.
6. Rejects invalid or negative pollutant readings.
7. Rejects humidity values outside the 0–100 range.
8. Prepares valid readings for database storage and live delivery.

The telemetry fields include:

| Field | Description |
|---|---|
| node | Sensor node identifier |
| zone | Deployment zone |
| role | Sensor role |
| pm25 | PM2.5 concentration |
| no2 | NO2 concentration |
| temp | Temperature |
| hum | Relative humidity |
| seq | Sequence number |
| ts | Sensor timestamp |

A separate MQTT flow subscribes to sensor status topics to monitor
online and offline messages.

## 6. InfluxDB Time-Series Storage

InfluxDB 2.7 is used to store sensor readings over time.

Database configuration:

- Organization: sp19
- Bucket: air_quality
- Measurement: air_quality
- Data format: numeric fields and identifying tags

The stored numeric fields include:

- pm25
- no2
- temp
- hum
- seq

The identifying tags include:

- node
- zone
- role

Node-RED forwards validated telemetry to InfluxDB.

This allows sensor readings to be queried over selected time ranges
and used for monitoring and historical analysis.

## 7. Grafana Monitoring Dashboard

Grafana is connected to InfluxDB using Flux query language.

The dashboard is named:

SP-19 Smart Air Quality Monitoring

It contains four time-series monitoring panels:

1. PM2.5 Live Monitoring
2. NO2 Monitoring
3. Temperature Monitoring
4. Humidity Monitoring

The panels use the following units:

- PM2.5: µg/m³
- NO2: µg/m³
- Temperature: °C
- Humidity: %

The dashboard supports time-range selection and automatic refresh.

## 8. WebSocket Live Data Interface

Node-RED provides a WebSocket endpoint:

    ws://localhost:1880/aqi/live

The telemetry flow prepares a clean JSON message containing the sensor
identifier, zone, role, pollutant readings, environmental readings,
sequence number and timestamp.

The public dashboard connects to this endpoint to receive live readings.

This avoids requiring the browser to repeatedly poll the MQTT broker.

The WebSocket currently broadcasts new messages to connected clients.
It does not automatically replay previously received telemetry when
a new browser client connects.

## 9. Public AQI Dashboard

The public dashboard is implemented using:

- HTML
- CSS
- JavaScript
- WebSocket
- Canvas API for historical chart rendering

Project files:

- dashboard/index.html
- dashboard/style.css
- dashboard/app.js

The dashboard provides:

- Backend connection status.
- Individual sensor display cards.
- PM2.5 readings.
- NO2 readings.
- Temperature readings.
- Humidity readings.
- Sensor online/offline status messages.
- PM2.5-based AQI estimate.
- Historical PM2.5 chart.

The AQI displayed by the dashboard is an instant PM2.5-based estimate.
It must not be interpreted as an official 24-hour air-quality index.

The historical chart retrieves data through the Node-RED HTTP history
endpoint:

    http://localhost:1880/aqi/history

The dashboard reconnects to the WebSocket server if its connection closes.

### Known limitation

The WebSocket endpoint broadcasts live messages but does not replay
historical sensor state to newly connected browsers. Therefore, a sensor
card may appear only after that sensor sends a new telemetry message
while the dashboard is connected.

A future improvement is to load the latest reading for every sensor
from InfluxDB when the dashboard opens, then continue updating through
WebSocket messages.

## 10. Integration Testing and Results

The following integration checks were performed.

### Test 1 – Docker Services

Command:

    docker compose ps

Result:

All five backend containers were running. Node-RED reported healthy.

### Test 2 – MQTT Telemetry

The gateway simulator was executed using:

    python .\gateway\sim_node.py

Result:

The simulator sent 12 telemetry readings successfully.

### Test 3 – Node-RED Processing

MQTT telemetry was received by Node-RED and processed by the telemetry
function.

Result:

Valid sensor messages were received and forwarded to the database
and WebSocket flow.

### Test 4 – InfluxDB Storage

The InfluxDB query returned 12 recent PM2.5 records for the simulator
node.

Observed PM2.5 value:

    80 µg/m³

Result:

Telemetry was successfully stored in InfluxDB.

### Test 5 – Grafana Visualization

The Grafana dashboard was opened with a Last 15 minutes time range.

Result:

All four monitoring panels displayed data.

### Test 6 – WebSocket Connection

The browser connected to:

    ws://localhost:1880/aqi/live

Result:

The browser received JSON telemetry messages from the backend.

### Test 7 – Public Dashboard

The public dashboard was opened at:

    http://localhost:5500

The simulator was executed while the dashboard was open.

Result:

The dashboard connected successfully and updated sensor readings
as new telemetry messages arrived.

### Test 8 – Additional Sensor Ingestion

A separate test telemetry message was published for:

    out-z1-01

The message was received by Node-RED and stored in InfluxDB.

Result:

Additional sensor ingestion was verified. Automatic historical
replay and complete multi-sensor status handling on the public
dashboard remain future improvements.

## 11. Security and Configuration Notes

- Do not commit .env files.
- Do not commit private certificate keys.
- Keep certificate files and credentials protected.
- Use MQTT ACL rules to restrict topic access.
- Keep authentication enabled on backend services.
- Do not include actual tokens, passwords or private keys in
  documentation or screenshots.

## 12. Conclusion

The Member 3 backend integrates MQTT communication, TLS security,
Node-RED telemetry processing, InfluxDB time-series storage,
Grafana visualization and a WebSocket-based public dashboard.

Integration tests confirmed that sensor telemetry can travel through
the backend pipeline, be stored in the database, appear in Grafana
and update the public dashboard in real time.

The backend infrastructure and primary data pipeline are operational.
