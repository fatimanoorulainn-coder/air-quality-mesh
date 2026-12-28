// SP-19 OTA demo: versioned update over HTTP, integrity check, self-test and rollback.
// Demo limits: plain HTTP and unsigned images. MD5 detects corruption, not tampering.
#include <Arduino.h>
#include <HTTPClient.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_ota_ops.h>

const char* BASE = "http://host.wokwi.internal:8000/";  // NOSONAR: local demo only

// Stop the Arduino core from accepting a new image before our self-test ran.
extern "C" bool verifyRollbackLater() { return true; }

// Switch Wi-Fi off before any software reset, and flush the log.
static void radioOff() {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  Serial.flush();
  delay(500);
}

static bool selfTest() {
#ifdef SELFTEST_FAILS
  return false;  // stands for a broken release
#else
  return WiFi.status() == WL_CONNECTED;
#endif
}

static void checkNewImage() {
  esp_ota_img_states_t state;
  if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK ||
      state != ESP_OTA_IMG_PENDING_VERIFY)
    return;
  if (selfTest()) {
    esp_ota_mark_app_valid_cancel_rollback();
    Serial.println("[ota] self-test PASSED, new version confirmed");
  } else {
    Serial.println("[ota] self-test FAILED, rolling back");
    radioOff();
    esp_err_t err = esp_ota_mark_app_invalid_rollback_and_reboot();
    Serial.printf("[ota] rollback not possible: %s\n", esp_err_to_name(err));
  }
}

static String httpText(const String& url) {
  HTTPClient http;
  http.begin(url);
  String body = http.GET() == 200 ? http.getString() : String();
  http.end();
  body.trim();
  return body;
}

static void update(const String& name) {
  Serial.printf("[ota] downloading %s\n", name.c_str());
  String md5 = httpText(BASE + name + ".md5");
  HTTPClient http;
  http.begin(BASE + name + ".bin");
  int code = http.GET(), size = http.getSize();
  if (md5.length() != 32 || code != 200 || size <= 0 || !Update.begin(size)) {
    Serial.printf("[ota] update FAILED before writing (HTTP %d)\n", code);
    http.end();
    return;
  }
  Update.setMD5(md5.c_str());
  WiFiClient* stream = http.getStreamPtr();
  // writeStream checks the first byte at once, so wait until it has arrived.
  for (int i = 0; i < 100 && !stream->available(); ++i) delay(100);
  Update.writeStream(*stream);
  http.end();
  if (!Update.end()) {
    Serial.printf("[ota] update REJECTED: %s. Still on %s\n", Update.errorString(), FW_VERSION);
    Update.abort();
    return;
  }
  Serial.println("[ota] written, rebooting");
  radioOff();
  // Deep-sleep wake instead of ESP.restart(): in Wokwi the software reset ended
  // in a watchdog reset, which made the bootloader drop the unconfirmed image.
  esp_sleep_enable_timer_wakeup(1000000);
  esp_deep_sleep_start();
}

void setup() {
  Serial.begin(115200);
  Serial.printf("\n[boot] %s started, reset reason %d\n", FW_VERSION, (int)esp_reset_reason());
  Serial.flush();
  WiFi.begin("Wokwi-GUEST", "", 6);
  for (int i = 0; i < 60 && WiFi.status() != WL_CONNECTED; ++i) delay(500);
  Serial.printf("\n=== firmware %s on partition %s ===\n", FW_VERSION,
                esp_ota_get_running_partition()->label);
  checkNewImage();
  Serial.println("Type 1 = good update, 2 = corrupted file, 3 = broken release");
}

void loop() {
  int c = Serial.read();
  if (c == '1') update("v110");
  if (c == '2') update("corrupt");
  if (c == '3') update("v120");
  if (c == '4') {  // diagnosis only: restart without updating
    radioOff();
    ESP.restart();
  }
  delay(50);
}
