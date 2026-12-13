// SP-19 / M1 - objects shared between the FreeRTOS tasks.
//
//   sensorTask --snapshotQ--> controlTask --publishQ--> commsTask --> MQTT
//                                  ^                        |
//                                  +---- cmdQ / inbound ----+  (outdoor data,
//                                                               forecast, commands)
// Rule: each peripheral / library object is owned by exactly one task.
//   sensorTask  : SensorHub (ADC, DHT, UART)
//   controlTask : PurifierFsm, actuators, forecaster, JSON encoding
//   commsTask   : Wi-Fi, PubSubClient, offline buffer
#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#include "config.h"
#include "telemetry_json.h"

namespace aq {

enum OutKind : uint8_t { OUT_TELEMETRY = 0, OUT_STATE = 1 };

struct OutMsg {
  uint8_t kind;    // OutKind
  uint16_t len;
  char payload[cfg::MAX_PAYLOAD];
};

// Data arriving from the network, written by commsTask, read by controlTask.
struct InboundState {
  bool haveOutdoor;
  OutdoorReading outdoor;
  uint32_t outdoorAtMs;
  bool haveForecast;
  ForecastMessage forecast;
  uint32_t forecastAtMs;
};

struct App {
  NodeIdentity id;
  QueueHandle_t snapshotQ;  // SensorSnapshot
  QueueHandle_t publishQ;   // OutMsg
  QueueHandle_t cmdQ;       // ManualCommand (uint8_t)
  SemaphoreHandle_t inboundMutex;
  InboundState inbound;
  volatile bool mqttConnected;
  TaskHandle_t sensorTask, controlTask, commsTask;
};

extern App gApp;

void startSensorTask();
void startControlTask();
void startCommsTask();

// Wall-clock seconds, 0 until NTP has synced.
uint32_t epochNow();

}  // namespace aq
