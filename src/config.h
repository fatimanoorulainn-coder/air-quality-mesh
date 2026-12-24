// SP-19 / M1 - board pin map, task timing and node identity.
// Node role / id / zone / network settings come from platformio.ini build_flags.
#pragma once

#include <stdint.h>

#if !defined(AQ_ROLE_INDOOR) && !defined(AQ_ROLE_OUTDOOR)
#error "Define AQ_ROLE_INDOOR or AQ_ROLE_OUTDOOR (see platformio.ini)"
#endif

#ifndef AQ_NODE_ID
#define AQ_NODE_ID "node-unset"
#endif
#ifndef AQ_ZONE_ID
#define AQ_ZONE_ID "z0"
#endif
#ifndef AQ_WIFI_SSID
#define AQ_WIFI_SSID "Wokwi-GUEST"
#endif
#ifndef AQ_WIFI_PASS
#define AQ_WIFI_PASS ""
#endif
#ifndef AQ_MQTT_HOST
#define AQ_MQTT_HOST "broker.hivemq.com"
#endif
#ifndef AQ_MQTT_PORT
#define AQ_MQTT_PORT 1883
#endif

#define AQ_FW_VERSION "1.0.0"

namespace cfg {

// ---- pins (ESP32 DevKit-C) ---------------------------------------------------
// ADC1 only (GPIO32-39): ADC2 cannot be used while Wi-Fi is on.
const uint8_t PIN_PM25_ADC = 34;     // PM2.5 mock (potentiometer)
const uint8_t PIN_NO2_ADC = 35;      // NO2 mock (potentiometer)
const uint8_t PIN_DHT = 4;           // DHT22 data
const uint8_t PIN_FAULT_SW = 27;     // slide switch: LOW = inject PM2.5 sensor fault
const uint8_t PIN_STATUS_LED = 23;   // on = MQTT connected, blink = connecting

// Indoor purifier node only
const uint8_t PIN_BUTTON = 14;       // manual mode button (to GND, internal pull-up)
const uint8_t PIN_HEPA_RELAY = 26;   // HEPA purifier mains relay
const uint8_t PIN_FAN_PWM = 25;      // fan speed (LED brightness in Wokwi)
const uint8_t PIN_DAMPER_SERVO = 13; // ventilation damper servo
const uint8_t PIN_LED_GREEN = 19;    // AQI indicator
const uint8_t PIN_LED_YELLOW = 18;
const uint8_t PIN_LED_RED = 21;

// Optional real PMS5003 on UART2 (build with -DAQ_USE_PMS5003)
const uint8_t PIN_PMS_RX = 16;
const uint8_t PIN_PMS_TX = 17;

// ---- timing ------------------------------------------------------------------
const uint32_t SENSOR_PERIOD_MS = 2000;      // DHT22 needs >= 2 s between reads
const uint8_t PUBLISH_EVERY_N_SAMPLES = 5;   // telemetry every 10 s
const uint32_t HISTORY_PERIOD_MS = 60000;    // forecaster history: 1 sample / min
const uint32_t FORECAST_PERIOD_MS = 60000;   // run forecaster every minute
const uint32_t OUTDOOR_STALE_MS = 60000;     // outdoor data older than this is ignored
const uint32_t REMOTE_FORECAST_STALE_MS = 15UL * 60UL * 1000UL;
const uint32_t BUTTON_DEBOUNCE_MS = 250;

// ---- FreeRTOS ----------------------------------------------------------------
const uint32_t STACK_SENSOR = 4096;
const uint32_t STACK_CONTROL = 8192;
const uint32_t STACK_COMMS = 12288;   // M2: raise to ~12 KB when mTLS is enabled
const uint8_t PRIO_SENSOR = 3;
const uint8_t PRIO_CONTROL = 3;
const uint8_t PRIO_COMMS = 2;
const uint8_t CORE_APP = 1;          // sensing + control
const uint8_t CORE_NET = 0;          // Wi-Fi stack lives on core 0

// ---- queues ------------------------------------------------------------------
const size_t MAX_PAYLOAD = 512;
const uint8_t SNAPSHOT_QUEUE_LEN = 4;
const uint8_t PUBLISH_QUEUE_LEN = 8;
const uint8_t COMMAND_QUEUE_LEN = 4;

}  // namespace cfg
