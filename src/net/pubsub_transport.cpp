#include "pubsub_transport.h"

namespace aq {

PubSubTransport* PubSubTransport::instance_ = 0;

PubSubTransport::PubSubTransport()
    : handler_(0),
      handlerCtx_(0),
      subCount_(0),
      nextAttemptMs_(0),
      backoffMs_(1000),
      reconnects_(0),
      wifiStarted_(false) {
  instance_ = this;
}

bool PubSubTransport::begin(const TransportConfig& cfg) {
  cfg_ = cfg;
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  // Channel 6 skips the scan in Wokwi and makes the connection much faster.
  WiFi.begin(cfg_.wifiSsid, cfg_.wifiPass, 6);
  wifiStarted_ = true;

  if (cfg_.caCert != 0) {
    secure_.setCACert(cfg_.caCert);
    if (cfg_.clientCert && cfg_.clientKey) {
      secure_.setCertificate(cfg_.clientCert);  // mutual TLS (M2)
      secure_.setPrivateKey(cfg_.clientKey);
    }
    client_.setClient(secure_);
  } else {
    client_.setClient(plain_);
  }
  client_.setServer(cfg_.host, cfg_.port);
  client_.setKeepAlive(cfg_.keepAliveS);
  client_.setSocketTimeout(5);  // bound the blocking connect()
  client_.setBufferSize(MQTT_MAX_PACKET_SIZE);
  client_.setCallback(&PubSubTransport::onRaw);
  return true;
}

bool PubSubTransport::tryConnectMqtt() {
  bool ok;
  if (cfg_.lwtTopic) {
    // LWT: broker publishes retained "offline" if we vanish without DISCONNECT.
    ok = client_.connect(cfg_.clientId, cfg_.username, cfg_.password, cfg_.lwtTopic,
                         1 /*qos*/, true /*retain*/, "offline", true /*clean*/);
  } else {
    ok = client_.connect(cfg_.clientId, cfg_.username, cfg_.password);
  }
  if (!ok) return false;
  if (cfg_.lwtTopic) client_.publish(cfg_.lwtTopic, "online", true);
  for (int i = 0; i < subCount_; ++i) client_.subscribe(subs_[i], 1);
  return true;
}

void PubSubTransport::loop() {
  if (WiFi.status() != WL_CONNECTED) return;  // auto-reconnect handles Wi-Fi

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
    backoffMs_ = backoffMs_ * 2 > 30000 ? 30000 : backoffMs_ * 2;  // exp. back-off
    nextAttemptMs_ = now + backoffMs_;
  }
}

bool PubSubTransport::connected() { return client_.connected(); }

bool PubSubTransport::publish(const char* topic, const char* payload, bool retain) {
  if (!client_.connected()) return false;
  return client_.publish(topic, payload, retain);
}

bool PubSubTransport::subscribe(const char* topic) {
  if (subCount_ >= kMaxSubs) return false;
  subs_[subCount_++] = topic;  // caller keeps the string alive (static buffers)
  if (client_.connected()) client_.subscribe(topic, 1);
  return true;
}

void PubSubTransport::setMessageHandler(MessageHandler h, void* ctx) {
  handler_ = h;
  handlerCtx_ = ctx;
}

void PubSubTransport::onRaw(char* topic, uint8_t* payload, unsigned int len) {
  if (instance_ && instance_->handler_)
    instance_->handler_(topic, payload, len, instance_->handlerCtx_);
}

}  // namespace aq
