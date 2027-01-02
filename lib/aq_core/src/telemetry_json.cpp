#include "telemetry_json.h"

#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

namespace aq {

namespace {

float round1(float v) { return roundf(v * 10.0f) / 10.0f; }

// Writes the value, or null when the channel is faulted.
void putChannel(JsonObject obj, const char* key, const ChannelReading& c) {
  if (c.health == SENSOR_FAULT || isnan(c.value)) {
    obj[key] = nullptr;
  } else {
    obj[key] = round1(c.value);
  }
}

void putPurifier(JsonObject p, const PurifierStatus& st) {
  p["state"] = purifierStateName(st.state);
  p["fan"] = st.outputs.fanLevel;
  p["damper"] = st.outputs.damperOpen ? "open" : "closed";
  p["override"] = st.safetyOverride;
  p["forecast_spike"] = st.forecastSpike;
}

size_t finish(JsonDocument& doc, char* out, size_t outLen) {
  if (out == 0 || outLen == 0) return 0;
  if (doc.overflowed()) return 0;
  size_t need = measureJson(doc);
  if (need + 1 > outLen) {
    out[0] = '\0';
    return 0;
  }
  return serializeJson(doc, out, outLen);
}

}  // namespace

size_t serializeTelemetry(const NodeIdentity& id, const SensorSnapshot& s,
                          const AqiResult& aqi, const PurifierStatus* purifier,
                          char* out, size_t outLen) {
  // Populate the stable telemetry schema once, then serialize only to the supplied buffer.
  JsonDocument doc;
  doc["v"] = kSchemaVersion;
  doc["node"] = id.nodeId;
  doc["zone"] = id.zoneId;
  doc["role"] = nodeRoleName(id.role);
  doc["seq"] = s.seq;
  if (s.epoch_s > 0) {
    doc["ts"] = s.epoch_s;
  } else {
    doc["ts"] = nullptr;  // not NTP-synced yet; backend uses receive time
  }
  doc["up_ms"] = s.uptime_ms;

  JsonObject root = doc.as<JsonObject>();
  putChannel(root, "pm25", s.pm25);
  putChannel(root, "no2", s.no2);
  putChannel(root, "hum", s.humidity);
  putChannel(root, "temp", s.temperature);

  if (aqi.aqi >= 0) {
    doc["aqi"] = aqi.aqi;
  } else {
    doc["aqi"] = nullptr;
  }
  doc["aqi_cat"] = aqiCategoryName(aqi.category);
  doc["dominant"] = pollutantName(aqi.dominant);

  JsonObject h = doc["health"].to<JsonObject>();
  h["pm25"] = sensorHealthName(s.pm25.health);
  h["no2"] = sensorHealthName(s.no2.health);
  h["hum"] = sensorHealthName(s.humidity.health);
  h["temp"] = sensorHealthName(s.temperature.health);

  if (purifier != 0) putPurifier(doc["purifier"].to<JsonObject>(), *purifier);
  if (id.fwVersion) doc["fw"] = id.fwVersion;
  return finish(doc, out, outLen);
}

size_t serializePurifierState(const NodeIdentity& id, const PurifierStatus& p,
                              uint32_t epochS, char* out, size_t outLen) {
  JsonDocument doc;
  doc["v"] = kSchemaVersion;
  doc["node"] = id.nodeId;
  doc["zone"] = id.zoneId;
  if (epochS > 0) {
    doc["ts"] = epochS;
  } else {
    doc["ts"] = nullptr;
  }
  putPurifier(doc.as<JsonObject>(), p);
  return finish(doc, out, outLen);
}

bool parseOutdoorTelemetry(const char* json, size_t len, OutdoorReading& out) {
  memset(&out, 0, sizeof(out));
  out.valid = false;
  out.pm25 = NAN;
  out.no2 = NAN;
  if (json == 0) return false;

  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
   if (doc["v"].as<int>() != kSchemaVersion) return false;
  const char* role = doc["role"];
  if (role == 0 || strcmp(role, "outdoor") != 0) return false;
  if (!doc["pm25"].is<float>()) return false;  // null => sensor faulted

  out.pm25 = doc["pm25"].as<float>();
  if (isnan(out.pm25) || out.pm25 < limits::PM25_MIN || out.pm25 > limits::PM25_MAX)
    return false;
  out.no2 = doc["no2"].is<float>() ? doc["no2"].as<float>() : NAN;
  out.seq = doc["seq"] | 0u;
  const char* node = doc["node"] | "";
  strncpy(out.nodeId, node, sizeof(out.nodeId) - 1);
  out.valid = true;
  return true;
}

ManualCommand parseCommandMessage(const char* json, size_t len) {
  if (json == 0) return CMD_NONE;
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return CMD_NONE;
  const char* cmd = doc["cmd"];
  return parseManualCommand(cmd);
}

bool parseForecastMessage(const char* json, size_t len, ForecastMessage& out) {
  out.valid = false;
  out.spike = false;
  out.pm25In3h = NAN;
  out.aqiIn3h = -1;
  if (json == 0) return false;
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  if (!doc["spike"].is<bool>()) return false;
  out.spike = doc["spike"].as<bool>();
  out.pm25In3h = doc["pm25_3h"].is<float>() ? doc["pm25_3h"].as<float>() : NAN;
  out.aqiIn3h = doc["aqi_3h"] | -1;
  out.valid = true;
  return true;
}

}  // namespace aq
