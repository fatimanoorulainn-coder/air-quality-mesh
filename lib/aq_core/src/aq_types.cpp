#include "aq_types.h"

namespace aq {

const char* sensorHealthName(SensorHealth h) {
  switch (h) {
    case SENSOR_OK: return "ok";
    case SENSOR_DEGRADED: return "degraded";
    case SENSOR_FAULT: return "fault";
  }
  return "unknown";
}

const char* nodeRoleName(NodeRole r) {
  return r == ROLE_INDOOR ? "indoor" : "outdoor";
}

}  // namespace aq
