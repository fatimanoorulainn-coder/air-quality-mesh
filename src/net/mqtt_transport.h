// SP-19 / M1 -> M2 integration point: the MQTT transport.
//
// The firmware only uses IMqttTransport. M1 ships PubSubTransport (Wi-Fi +
// PubSubClient) so the nodes work end to end today; M2 owns:
//   * the broker address / final topic tree (lib/aq_core/src/topics.h)
//   * X.509 certificates -> fill TransportConfig::caCert / clientCert / clientKey
//     and PubSubTransport switches to WiFiClientSecure (mutual TLS) automatically
//   * LWT / QoS policy (lwtTopic is already wired as a retained "offline")
//   * the 6LoWPAN gateway path - implement another IMqttTransport if needed
//
// All methods are called from the comms task only (PubSubClient is not
// thread-safe); other tasks hand messages over through FreeRTOS queues.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace aq {

struct TransportConfig {
  const char* wifiSsid;
  const char* wifiPass;
  const char* host;
  uint16_t port;
  const char* clientId;
  const char* username;    // optional, NULL if unused
  const char* password;    // optional
  const char* lwtTopic;    // status topic: retained "offline" on unexpected drop
  const char* caCert;      // PEM; NULL = plain TCP (dev only)
  const char* clientCert;  // PEM; with clientKey enables mTLS
  const char* clientKey;   // PEM
  uint16_t keepAliveS;
};

typedef void (*MessageHandler)(const char* topic, const uint8_t* payload, size_t len,
                               void* ctx);

class IMqttTransport {
 public:
  virtual ~IMqttTransport() {}
  virtual bool begin(const TransportConfig& cfg) = 0;
  // Maintains Wi-Fi + MQTT with back-off and services the client. Call often.
  virtual void loop() = 0;
  virtual bool connected() = 0;
  virtual bool publish(const char* topic, const char* payload, bool retain) = 0;
  // Subscriptions are remembered and restored after every reconnect.
  virtual bool subscribe(const char* topic) = 0;
  virtual void setMessageHandler(MessageHandler h, void* ctx) = 0;
  virtual uint32_t reconnectCount() const = 0;
};

}  // namespace aq
