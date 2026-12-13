// Unit tests: JSON telemetry serialization / parsing and MQTT topic builder.
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>
#include <unity.h>

#include "telemetry_json.h"
#include "topics.h"

using namespace aq;

static NodeIdentity indoorId() {
  NodeIdentity id = {"in-z1-01", "z1", ROLE_INDOOR, "1.0.0"};
  return id;
}
static NodeIdentity outdoorId() {
  NodeIdentity id = {"out-z1-01", "z1", ROLE_OUTDOOR, "1.0.0"};
  return id;
}

static SensorSnapshot snap() {
  SensorSnapshot s;
  s.seq = 42;
  s.uptime_ms = 123456;
  s.epoch_s = 1765600000UL;
  s.pm25.value = 35.26f; s.pm25.health = SENSOR_OK;
  s.no2.value = 40.0f; s.no2.health = SENSOR_OK;
  s.humidity.value = 55.0f; s.humidity.health = SENSOR_OK;
  s.temperature.value = 24.1f; s.temperature.health = SENSOR_DEGRADED;
  return s;
}

void setUp() {}
void tearDown() {}

void test_indoor_telemetry_contains_all_fields() {
  char buf[512];
  SensorSnapshot s = snap();
  AqiResult a = computeAqi(s.pm25.value, true, s.no2.value, true);
  PurifierStatus p = {PS_HIGH, {3, false}, false, true};
  size_t n = serializeTelemetry(indoorId(), s, a, &p, buf, sizeof(buf));
  TEST_ASSERT_TRUE(n > 0);

  JsonDocument doc;
  TEST_ASSERT_FALSE((bool)deserializeJson(doc, buf));
  TEST_ASSERT_EQUAL_INT(1, doc["v"].as<int>());
  TEST_ASSERT_EQUAL_STRING("in-z1-01", doc["node"]);
  TEST_ASSERT_EQUAL_STRING("z1", doc["zone"]);
  TEST_ASSERT_EQUAL_STRING("indoor", doc["role"]);
  TEST_ASSERT_EQUAL_UINT32(42, doc["seq"].as<uint32_t>());
  TEST_ASSERT_EQUAL_UINT32(1765600000UL, doc["ts"].as<uint32_t>());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 35.3f, doc["pm25"].as<float>());  // rounded to 0.1
  TEST_ASSERT_EQUAL_INT(a.aqi, doc["aqi"].as<int>());
  TEST_ASSERT_EQUAL_STRING("moderate", doc["aqi_cat"]);
  TEST_ASSERT_EQUAL_STRING("pm25", doc["dominant"]);
  TEST_ASSERT_EQUAL_STRING("degraded", doc["health"]["temp"]);
  TEST_ASSERT_EQUAL_STRING("HIGH", doc["purifier"]["state"]);
  TEST_ASSERT_EQUAL_INT(3, doc["purifier"]["fan"].as<int>());
  TEST_ASSERT_EQUAL_STRING("closed", doc["purifier"]["damper"]);
  TEST_ASSERT_TRUE(doc["purifier"]["forecast_spike"].as<bool>());
}

void test_outdoor_telemetry_has_no_purifier_block() {
  char buf[512];
  SensorSnapshot s = snap();
  AqiResult a = computeAqi(s.pm25.value, true, s.no2.value, true);
  TEST_ASSERT_TRUE(serializeTelemetry(outdoorId(), s, a, 0, buf, sizeof(buf)) > 0);
  JsonDocument doc;
  deserializeJson(doc, buf);
  TEST_ASSERT_TRUE(doc["purifier"].isNull());
  TEST_ASSERT_EQUAL_STRING("outdoor", doc["role"]);
}

void test_faulted_channel_serialized_as_null() {
  char buf[512];
  SensorSnapshot s = snap();
  s.pm25.health = SENSOR_FAULT;
  s.pm25.value = NAN;
  s.epoch_s = 0;
  AqiResult a = computeAqi(NAN, false, s.no2.value, true);
  serializeTelemetry(outdoorId(), s, a, 0, buf, sizeof(buf));
  JsonDocument doc;
  deserializeJson(doc, buf);
  TEST_ASSERT_TRUE(doc["pm25"].isNull());
  TEST_ASSERT_TRUE(doc["ts"].isNull());  // not NTP-synced
  TEST_ASSERT_EQUAL_STRING("fault", doc["health"]["pm25"]);
  TEST_ASSERT_EQUAL_STRING("no2", doc["dominant"]);
}

void test_buffer_too_small_returns_zero() {
  char buf[32];
  SensorSnapshot s = snap();
  AqiResult a = computeAqi(s.pm25.value, true, s.no2.value, true);
  TEST_ASSERT_EQUAL_UINT(0, serializeTelemetry(indoorId(), s, a, 0, buf, sizeof(buf)));
  TEST_ASSERT_EQUAL_CHAR('\0', buf[0]);
}

void test_telemetry_fits_mqtt_packet() {
  char buf[1024];
  SensorSnapshot s = snap();
  AqiResult a = computeAqi(s.pm25.value, true, s.no2.value, true);
  PurifierStatus p = {PS_PREEMPTIVE, {1, false}, true, true};
  size_t n = serializeTelemetry(indoorId(), s, a, &p, buf, sizeof(buf));
  TEST_ASSERT_TRUE(n > 0 && n < 512);  // MQTT_MAX_PACKET_SIZE is 1024 incl. topic
}

void test_round_trip_outdoor_to_indoor_parser() {
  char buf[512];
  SensorSnapshot s = snap();
  AqiResult a = computeAqi(s.pm25.value, true, s.no2.value, true);
  size_t n = serializeTelemetry(outdoorId(), s, a, 0, buf, sizeof(buf));
  OutdoorReading r;
  TEST_ASSERT_TRUE(parseOutdoorTelemetry(buf, n, r));
  TEST_ASSERT_TRUE(r.valid);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 35.3f, r.pm25);
  TEST_ASSERT_EQUAL_UINT32(42, r.seq);
  TEST_ASSERT_EQUAL_STRING("out-z1-01", r.nodeId);
}

void test_parser_rejects_indoor_faulted_and_garbage() {
  OutdoorReading r;
  const char* indoor = "{\"v\":1,\"role\":\"indoor\",\"pm25\":10}";
  const char* faulted = "{\"v\":1,\"role\":\"outdoor\",\"pm25\":null}";
  const char* wrongVer = "{\"v\":2,\"role\":\"outdoor\",\"pm25\":10}";
  const char* garbage = "{not json";
  const char* outOfRange = "{\"v\":1,\"role\":\"outdoor\",\"pm25\":-4}";
  TEST_ASSERT_FALSE(parseOutdoorTelemetry(indoor, strlen(indoor), r));
  TEST_ASSERT_FALSE(parseOutdoorTelemetry(faulted, strlen(faulted), r));
  TEST_ASSERT_FALSE(parseOutdoorTelemetry(wrongVer, strlen(wrongVer), r));
  TEST_ASSERT_FALSE(parseOutdoorTelemetry(garbage, strlen(garbage), r));
  TEST_ASSERT_FALSE(parseOutdoorTelemetry(outOfRange, strlen(outOfRange), r));
  TEST_ASSERT_FALSE(r.valid);
}

void test_command_message() {
  const char* a = "{\"cmd\":\"high\"}";
  const char* b = "{\"cmd\":\"explode\"}";
  const char* c = "high";
  TEST_ASSERT_EQUAL(CMD_HIGH, parseCommandMessage(a, strlen(a)));
  TEST_ASSERT_EQUAL(CMD_NONE, parseCommandMessage(b, strlen(b)));
  TEST_ASSERT_EQUAL(CMD_NONE, parseCommandMessage(c, strlen(c)));
}

void test_forecast_message() {
  const char* a = "{\"spike\":true,\"pm25_3h\":61.2,\"aqi_3h\":154}";
  const char* b = "{\"pm25_3h\":61.2}";
  ForecastMessage f;
  TEST_ASSERT_TRUE(parseForecastMessage(a, strlen(a), f));
  TEST_ASSERT_TRUE(f.spike);
  TEST_ASSERT_EQUAL_INT(154, f.aqiIn3h);
  TEST_ASSERT_FALSE(parseForecastMessage(b, strlen(b), f));
}

void test_purifier_state_message() {
  char buf[256];
  PurifierStatus p = {PS_VENTILATE, {1, true}, false, false};
  TEST_ASSERT_TRUE(serializePurifierState(indoorId(), p, 0, buf, sizeof(buf)) > 0);
  JsonDocument doc;
  deserializeJson(doc, buf);
  TEST_ASSERT_EQUAL_STRING("VENTILATE", doc["state"]);
  TEST_ASSERT_EQUAL_STRING("open", doc["damper"]);
}

void test_topics() {
  char t[96];
  buildNodeTopic(t, sizeof(t), "z1", ROLE_INDOOR, "in-z1-01", TOPIC_TELEMETRY);
  TEST_ASSERT_EQUAL_STRING("aq/z1/indoor/in-z1-01/telemetry", t);
  buildNodeTopic(t, sizeof(t), "z1", ROLE_OUTDOOR, "out-z1-01", TOPIC_STATUS);
  TEST_ASSERT_EQUAL_STRING("aq/z1/outdoor/out-z1-01/status", t);
  buildOutdoorWildcard(t, sizeof(t), "z2");
  TEST_ASSERT_EQUAL_STRING("aq/z2/outdoor/+/telemetry", t);
  buildForecastTopic(t, sizeof(t), "z1");
  TEST_ASSERT_EQUAL_STRING("aq/z1/forecast", t);
  char tiny[8];
  TEST_ASSERT_EQUAL_UINT(0, buildForecastTopic(tiny, sizeof(tiny), "z1"));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_indoor_telemetry_contains_all_fields);
  RUN_TEST(test_outdoor_telemetry_has_no_purifier_block);
  RUN_TEST(test_faulted_channel_serialized_as_null);
  RUN_TEST(test_buffer_too_small_returns_zero);
  RUN_TEST(test_telemetry_fits_mqtt_packet);
  RUN_TEST(test_round_trip_outdoor_to_indoor_parser);
  RUN_TEST(test_parser_rejects_indoor_faulted_and_garbage);
  RUN_TEST(test_command_message);
  RUN_TEST(test_forecast_message);
  RUN_TEST(test_purifier_state_message);
  RUN_TEST(test_topics);
  return UNITY_END();
}
