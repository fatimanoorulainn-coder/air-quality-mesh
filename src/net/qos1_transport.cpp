#include "qos1_transport.h"

namespace aq {

Qos1Transport::Qos1Transport()
    : client_(MQTT_MAX_PACKET_SIZE),
      handler_(0),
      handlerCtx_(0),
      subCount_(0),
      nextAttemptMs_(0),
      backoffMs_(1000),
      reconnects_(0) {}

bool Qos1Transport::begin(const TransportConfig& cfg) {
  cfg_ = cfg;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(cfg_.wifiSsid, cfg_.wifiPass, 6);

  if (cfg_.caCert != 0) {
    secure_.setCACert(cfg_.caCert);
    if (cfg_.clientCert && cfg_.clientKey) {
      secure_.setCertificate(cfg_.clientCert);  // mutual TLS
      secure_.setPrivateKey(cfg_.clientKey);
    }
    client_.begin(cfg_.host, cfg_.port, secure_);
  } else {
    client_.begin(cfg_.host, cfg_.port, plain_);
  }
  // keep-alive (s), clean session, max wait for a broker reply (ms)
  client_.setOptions(cfg_.keepAliveS, true, 3000);
  client_.onMessageAdvanced(
      [this](MQTTClient*, char topic[], char bytes[], int length) {
        if (handler_) handler_(topic, (const uint8_t*)bytes, (size_t)length, handlerCtx_);
      });
  return true;
}

bool Qos1Transport::tryConnectMqtt() {
  // Last Will: broker publishes retained "offline" if we vanish.
  if (cfg_.lwtTopic) client_.setWill(cfg_.lwtTopic, "offline", true, 1);
  disableCore0WDT();
  bool ok = client_.connect(cfg_.clientId, cfg_.username, cfg_.password);
  enableCore0WDT();
  if (!ok) return false;
  if (cfg_.lwtTopic) client_.publish(cfg_.lwtTopic, "online", true, 1);
  for (int i = 0; i < subCount_; ++i) client_.subscribe(subs_[i], 1);
  return client_.connected();
}

void Qos1Transport::loop() {
  if (WiFi.status() != WL_CONNECTED) return;

  if (client_.connected()) {
    client_.loop();
    return;
  }
  uint32_t now = millis();
  if ((int32_t)(now - nextAttemptMs_) < 0) return;
  if (tryConnectMqtt()) {
    ++reconnects_;
    backoffMs_ = 1000;
  } else {
    backoffMs_ = backoffMs_ * 2 > 30000 ? 30000 : backoffMs_ * 2;
    nextAttemptMs_ = now + backoffMs_;
  }
}

bool Qos1Transport::connected() { return client_.connected(); }

bool Qos1Transport::publish(const char* topic, const char* payload, bool retain) {
  if (!client_.connected()) return false;
  return client_.publish(topic, payload, retain, 1 /*QoS*/);
}

bool Qos1Transport::subscribe(const char* topic) {
  if (subCount_ >= kMaxSubs) return false;
  subs_[subCount_++] = topic;
  if (client_.connected()) client_.subscribe(topic, 1);
  return true;
}

void Qos1Transport::setMessageHandler(MessageHandler h, void* ctx) {
  handler_ = h;
  handlerCtx_ = ctx;
}

}  // namespace aq
