// SP-19 / M1 - comms task: owns Wi-Fi + MQTT (through IMqttTransport).
//   * publishes telemetry, buffering it in RAM while the broker is unreachable
//     and flushing it (oldest first, paced) on reconnect
//   * keeps only the latest purifier state (retained message)
//   * routes inbound messages: outdoor telemetry, forecasts, manual commands
//   * drives the status LED (solid = connected, blinking = connecting)
// Running on core 0 next to the Wi-Fi stack, a slow/blocked connect here can
// never delay sensing or purifier control on core 1.
#include <string.h>
#include <time.h>

#include "../app.h"
#if __has_include("../certs.h")
#include "../certs.h"  // generated, never committed
#endif
#include "../net/qos1_transport.h"
#include "ring_buffer.h"
#include "topics.h"

namespace aq {

namespace {

Qos1Transport transport;
RingBuffer<OutMsg, 20> offlineBuffer;  // ~10 KB: 200 s of telemetry at 10 s/msg

char topicTelemetry[96], topicState[96], topicStatus[96], topicCmd[96];
char topicForecast[64], topicOutdoorWildcard[64];

bool endsWith(const char* s, const char* suffix) {
  size_t a = strlen(s), b = strlen(suffix);
  return a >= b && strcmp(s + a - b, suffix) == 0;
}

// Runs inside transport.loop() on the comms task.
void onMessage(const char* topic, const uint8_t* payload, size_t len, void*) {
  const char* json = (const char*)payload;
  if (strcmp(topic, topicCmd) == 0) {
    ManualCommand c = parseCommandMessage(json, len);
    if (c != CMD_NONE) {
      uint8_t v = (uint8_t)c;
      xQueueSend(gApp.cmdQ, &v, 0);
      Serial.printf("[comms] command received: %.*s\n", (int)len, json);
    }
    return;
  }
  if (strcmp(topic, topicForecast) == 0) {
    ForecastMessage f;
    if (parseForecastMessage(json, len, f)) {
      xSemaphoreTake(gApp.inboundMutex, portMAX_DELAY);
      gApp.inbound.forecast = f;
      gApp.inbound.forecastAtMs = millis();
      gApp.inbound.haveForecast = true;
      xSemaphoreGive(gApp.inboundMutex);
    }
    return;
  }
  if (endsWith(topic, "/telemetry")) {
    OutdoorReading r;
    if (parseOutdoorTelemetry(json, len, r)) {
      xSemaphoreTake(gApp.inboundMutex, portMAX_DELAY);
      gApp.inbound.outdoor = r;
      gApp.inbound.outdoorAtMs = millis();
      gApp.inbound.haveOutdoor = true;
      xSemaphoreGive(gApp.inboundMutex);
    }
  }
}

bool publish(const OutMsg& m) {
  const char* topic = (m.kind == OUT_STATE) ? topicState : topicTelemetry;
  return transport.publish(topic, m.payload, m.kind == OUT_STATE);
}

void updateStatusLed(bool connected) {
  static uint32_t lastToggle = 0;
  static bool on = false;
  if (connected) {
    on = true;
  } else if (millis() - lastToggle > 250) {
    lastToggle = millis();
    on = !on;
  }
  digitalWrite(cfg::PIN_STATUS_LED, on ? HIGH : LOW);
}

void commsTask(void*) {
  // Build role-specific topics once so all publish and subscription operations stay consistent.
  const NodeIdentity& id = gApp.id;
  buildNodeTopic(topicTelemetry, sizeof(topicTelemetry), id.zoneId, id.role, id.nodeId,
                 TOPIC_TELEMETRY);
  buildNodeTopic(topicState, sizeof(topicState), id.zoneId, id.role, id.nodeId, TOPIC_STATE);
  buildNodeTopic(topicStatus, sizeof(topicStatus), id.zoneId, id.role, id.nodeId,
                 TOPIC_STATUS);
  buildNodeTopic(topicCmd, sizeof(topicCmd), id.zoneId, id.role, id.nodeId, TOPIC_CMD);
  buildForecastTopic(topicForecast, sizeof(topicForecast), id.zoneId);
  buildOutdoorWildcard(topicOutdoorWildcard, sizeof(topicOutdoorWildcard), id.zoneId);

  pinMode(cfg::PIN_STATUS_LED, OUTPUT);

  TransportConfig tc;
  memset(&tc, 0, sizeof(tc));
  tc.wifiSsid = AQ_WIFI_SSID;
  tc.wifiPass = AQ_WIFI_PASS;
  tc.host = AQ_MQTT_HOST;
  tc.port = AQ_MQTT_PORT;
  tc.clientId = id.nodeId;
  tc.lwtTopic = topicStatus;
  tc.keepAliveS = 15;
  // M2: set tc.caCert / tc.clientCert / tc.clientKey here for mTLS.
#ifdef AQ_HAVE_CERTS
  tc.caCert = AQ_CA_CERT;
  tc.clientCert = AQ_CLIENT_CERT;
  tc.clientKey = AQ_CLIENT_KEY;
#endif
  transport.begin(tc);
  transport.setMessageHandler(onMessage, 0);
  if (id.role == ROLE_INDOOR) {
    transport.subscribe(topicCmd);
    transport.subscribe(topicForecast);
    transport.subscribe(topicOutdoorWildcard);
  }
  Serial.printf("[comms] node %s -> %s:%d, telemetry on %s\n", id.nodeId, AQ_MQTT_HOST,
                AQ_MQTT_PORT, topicTelemetry);

  bool ntpStarted = false;
  bool wasConnected = false;
  bool haveState = false;
  OutMsg pendingState;
  OutMsg m;

  for (;;) {
    if (!ntpStarted && WiFi.status() == WL_CONNECTED) {
      configTime(0, 0, "pool.ntp.org", "time.google.com");  // UTC epoch for "ts"
      ntpStarted = true;
      Serial.printf("[comms] Wi-Fi up, IP %s\n", WiFi.localIP().toString().c_str());
    }

    transport.loop();
    bool up = transport.connected();
    gApp.mqttConnected = up;
    if (up != wasConnected) {
      Serial.printf("[comms] MQTT %s (reconnects=%u, buffered=%u)\n",
                    up ? "connected" : "DISCONNECTED", (unsigned)transport.reconnectCount(),
                    (unsigned)offlineBuffer.size());
      wasConnected = up;
    }
    updateStatusLed(up);

    // Drain everything the control task produced.
    while (xQueueReceive(gApp.publishQ, &m, 0) == pdTRUE) {
      if (m.kind == OUT_STATE) {
        pendingState = m;  // only the latest state matters (retained)
        haveState = true;
      } else if (!(up && offlineBuffer.empty() && publish(m))) {
        if (!offlineBuffer.push(m))
          Serial.println("[comms] offline buffer full - oldest telemetry overwritten");
      }
    }

    if (up) {
      if (haveState && publish(pendingState)) haveState = false;
      // Flush the backlog gently: max 5 messages per 20 ms cycle.
      for (int i = 0; i < 5 && !offlineBuffer.empty(); ++i) {
        OutMsg& oldest = m;
        offlineBuffer.peek(oldest);
        if (!publish(oldest)) break;
        offlineBuffer.pop(oldest);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

}  // namespace

uint32_t epochNow() {
  time_t t = time(nullptr);
  return t > 1700000000 ? (uint32_t)t : 0;  // before NTP sync time() is ~0
}

void startCommsTask() {
  xTaskCreatePinnedToCore(commsTask, "comms", cfg::STACK_COMMS, NULL, cfg::PRIO_COMMS,
                          &gApp.commsTask, cfg::CORE_NET);
}

}  // namespace aq
