// SP-19 / M2 - IMqttTransport with QoS 1 publishing (256dpi/MQTT).
#pragma once

#include <MQTTClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

#include "mqtt_transport.h"

namespace aq {

class Qos1Transport : public IMqttTransport {
 public:
  Qos1Transport();
  bool begin(const TransportConfig& cfg) override;
  void loop() override;
  bool connected() override;
  // true only after the broker has acknowledged the message (PUBACK).
  bool publish(const char* topic, const char* payload, bool retain) override;
  bool subscribe(const char* topic) override;
  void setMessageHandler(MessageHandler h, void* ctx) override;
  uint32_t reconnectCount() const override { return reconnects_; }

 private:
  bool tryConnectMqtt();

  TransportConfig cfg_;
  WiFiClient plain_;
  WiFiClientSecure secure_;
  MQTTClient client_;
  MessageHandler handler_;
  void* handlerCtx_;
  static const int kMaxSubs = 4;
  const char* subs_[kMaxSubs];
  int subCount_;
  uint32_t nextAttemptMs_;
  uint32_t backoffMs_;
  uint32_t reconnects_;
};

}  // namespace aq
