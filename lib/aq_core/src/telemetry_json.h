// SP-19 / M1 - JSON serialization / parsing of everything the node sends and
// receives over MQTT. Schema version "v":1 is documented in docs/interfaces.md
// and is the contract with M2 (broker/gateway) and M3 (Node-RED -> InfluxDB).
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "aq_types.h"
#include "aqi.h"
#include "purifier_fsm.h"

namespace aq {

const int kSchemaVersion = 1;

struct NodeIdentity {
  const char* nodeId;   // e.g. "in-z1-01"
  const char* zoneId;   // e.g. "z1"
  NodeRole role;
  const char* fwVersion;
};

struct PurifierStatus {
  PurifierState state;
  PurifierOutputs outputs;
  bool safetyOverride;
  bool forecastSpike;
};

// Returns number of bytes written (excluding NUL), 0 on overflow / error.
// `purifier` may be NULL (outdoor nodes).
size_t serializeTelemetry(const NodeIdentity& id, const SensorSnapshot& s,
                          const AqiResult& aqi, const PurifierStatus* purifier,
                          char* out, size_t outLen);

// Retained purifier state message, published on every FSM transition.
size_t serializePurifierState(const NodeIdentity& id, const PurifierStatus& p,
                              uint32_t epochS, char* out, size_t outLen);

// ---- inbound ---------------------------------------------------------------

struct OutdoorReading {
  bool valid;      // parsed AND pm25 present and healthy
  float pm25;
  float no2;
  uint32_t seq;
  char nodeId[24];
};

// Accepts a telemetry message from an outdoor node. Messages from indoor
// nodes, other schema versions or with a faulted PM2.5 channel are rejected.
bool parseOutdoorTelemetry(const char* json, size_t len, OutdoorReading& out);

// Accepts {"cmd":"high"} (dashboard / Node-RED). Returns CMD_NONE if invalid.
ManualCommand parseCommandMessage(const char* json, size_t len);

struct ForecastMessage {
  bool valid;
  bool spike;
  float pm25In3h;
  int aqiIn3h;
};

// Accepts {"spike":true,"pm25_3h":61.2,"aqi_3h":154} from a gateway-side model.
bool parseForecastMessage(const char* json, size_t len, ForecastMessage& out);

}  // namespace aq
