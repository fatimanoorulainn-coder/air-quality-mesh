// SP-19 / M1 - MQTT topic builder.
// PROPOSED structure - M2 owns the final topic design; change it here only.
//
//   aq/{zone}/{role}/{node}/telemetry   node -> broker   QoS1        every sample
//   aq/{zone}/{role}/{node}/state       node -> broker   QoS1 retain purifier FSM state
//   aq/{zone}/{role}/{node}/status      node -> broker   QoS1 retain "online"/"offline" (LWT)
//   aq/{zone}/{role}/{node}/cmd         dashboard -> node QoS1       {"cmd":"high"}
//   aq/{zone}/forecast                  model -> nodes   QoS1 retain {"spike":true,...}
//   aq/{zone}/outdoor/+/telemetry       indoor nodes subscribe to their zone's outdoor nodes
#pragma once

#include <stdio.h>
#include <stddef.h>

#include "aq_types.h"

namespace aq {

enum TopicKind { TOPIC_TELEMETRY, TOPIC_STATE, TOPIC_STATUS, TOPIC_CMD };

inline size_t buildNodeTopic(char* out, size_t len, const char* zone, NodeRole role,
                             const char* node, TopicKind kind) {
  static const char* kSuffix[] = {"telemetry", "state", "status", "cmd"};
  int n = snprintf(out, len, "aq/%s/%s/%s/%s", zone, nodeRoleName(role), node,
                   kSuffix[kind]);
  return (n > 0 && (size_t)n < len) ? (size_t)n : 0;
}

inline size_t buildForecastTopic(char* out, size_t len, const char* zone) {
  int n = snprintf(out, len, "aq/%s/forecast", zone);
  return (n > 0 && (size_t)n < len) ? (size_t)n : 0;
}

inline size_t buildOutdoorWildcard(char* out, size_t len, const char* zone) {
  int n = snprintf(out, len, "aq/%s/outdoor/+/telemetry", zone);
  return (n > 0 && (size_t)n < len) ? (size_t)n : 0;
}

}  // namespace aq
