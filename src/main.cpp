// SP-19 Smart Ambient Air-Quality, Smog-Forecasting & Automated Purifier Mesh
// Member 1 - Embedded Systems & Firmware
//
// One code base, two node roles (selected at build time in platformio.ini):
//   outdoor : PM2.5 / NO2 / humidity / temperature -> MQTT
//   indoor  : same sensors + HEPA / ventilation purifier FSM + forecaster
#include <Arduino.h>

#include "app.h"

namespace aq {
App gApp;
}

using namespace aq;

void setup() {
  // Initialize RTOS queues and synchronization primitives before starting tasks.
  Serial.begin(115200);
  delay(200);  // let the USB-serial settle (only blocking call, before RTOS tasks)

  gApp.id.nodeId = AQ_NODE_ID;
  gApp.id.zoneId = AQ_ZONE_ID;
#ifdef AQ_ROLE_INDOOR
  gApp.id.role = ROLE_INDOOR;
#else
  gApp.id.role = ROLE_OUTDOOR;
#endif
  gApp.id.fwVersion = AQ_FW_VERSION;

  Serial.printf("\n=== SP-19 AQ node %s (%s, zone %s) fw %s ===\n", gApp.id.nodeId,
                nodeRoleName(gApp.id.role), gApp.id.zoneId, gApp.id.fwVersion);

  gApp.snapshotQ = xQueueCreate(cfg::SNAPSHOT_QUEUE_LEN, sizeof(SensorSnapshot));
  gApp.publishQ = xQueueCreate(cfg::PUBLISH_QUEUE_LEN, sizeof(OutMsg));
  gApp.cmdQ = xQueueCreate(cfg::COMMAND_QUEUE_LEN, sizeof(uint8_t));
  gApp.inboundMutex = xSemaphoreCreateMutex();
  memset(&gApp.inbound, 0, sizeof(gApp.inbound));
  gApp.mqttConnected = false;

  if (!gApp.snapshotQ || !gApp.publishQ || !gApp.cmdQ || !gApp.inboundMutex) {
    Serial.println("FATAL: could not allocate RTOS objects");
    for (;;) delay(1000);
  }

  startCommsTask();
  startSensorTask();
  startControlTask();
}

void loop() {
  // All work happens in FreeRTOS tasks; free the Arduino loop task's stack.
  vTaskDelete(NULL);
}
