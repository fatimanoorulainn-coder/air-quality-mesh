// SP-19 / M1 - sensor task: fixed-rate, non-blocking sampling.
// vTaskDelayUntil gives a jitter-free 2 s period regardless of how long the
// DHT/ADC reads take; the task never calls delay() and never touches the network.
#include <esp_task_wdt.h>

#include "../app.h"
#include "../hal/esp32_hal.h"
#include "sensor_hub.h"

namespace aq {

namespace {

#ifdef AQ_USE_PMS5003
Pms5003Uart pmSensor(Serial2, cfg::PIN_PMS_RX, cfg::PIN_PMS_TX);
#else
AnalogPmMock pmSensor(cfg::PIN_PM25_ADC, cfg::PIN_FAULT_SW);
#endif
AnalogNo2Mock no2Sensor(cfg::PIN_NO2_ADC);
DhtClimate climateSensor(cfg::PIN_DHT);
SensorHub hub(pmSensor, no2Sensor, climateSensor);

void sensorTask(void*) {
  // Register the sampling task with the watchdog and initialize the sensor HAL.
  esp_task_wdt_add(NULL);
  hub.begin();
  Serial.printf("[sensor] HAL up: %s, %s, %s\n", pmSensor.model(), no2Sensor.model(),
                climateSensor.model());

  TickType_t last = xTaskGetTickCount();
  for (;;) {
    SensorSnapshot s = hub.sample(millis(), epochNow());
    // Never block the sampler: if control is behind, drop the oldest snapshot.
    if (xQueueSend(gApp.snapshotQ, &s, 0) != pdTRUE) {
      SensorSnapshot dropped;
      xQueueReceive(gApp.snapshotQ, &dropped, 0);
      xQueueSend(gApp.snapshotQ, &s, 0);
    }
    esp_task_wdt_reset();
    vTaskDelayUntil(&last, pdMS_TO_TICKS(cfg::SENSOR_PERIOD_MS));
  }
}

}  // namespace

void startSensorTask() {
  xTaskCreatePinnedToCore(sensorTask, "sensor", cfg::STACK_SENSOR, NULL, cfg::PRIO_SENSOR,
                          &gApp.sensorTask, cfg::CORE_APP);
}

}  // namespace aq
