// SP-19 / M1 - reference IMqttTransport on Wi-Fi + PubSubClient.
#pragma once

#include <PubSubClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "mqtt_transport.h"

namespace aq {

class PubSubTransport : public IMqttTransport {
 public:
  PubSubTransport();
  bool begin(const TransportConfig& cfg) override;
  void loop() override;
  bool connected() override;
  bool publish(const char* topic, const char* payload, bool retain) override;
  bool subscribe(const char* topic) override;
  void setMessageHandler(MessageHandler h, void* ctx) override;
  uint32_t reconnectCount() const override { return reconnects_; }

 private:
  static void onRaw(char* topic, uint8_t* payload, unsigned int len);
  bool tryConnectMqtt();

  static PubSubTransport* instance_;  // PubSubClient callbacks are plain functions

  TransportConfig cfg_;
  WiFiClient plain_;
  WiFiClientSecure secure_;
  PubSubClient client_;
  MessageHandler handler_;
  void* handlerCtx_;
  static const int kMaxSubs = 4;
  const char* subs_[kMaxSubs];
  int subCount_;
  uint32_t nextAttemptMs_;
  uint32_t backoffMs_;
  uint32_t reconnects_;
  bool wifiStarted_;
};

}  // namespace aq
