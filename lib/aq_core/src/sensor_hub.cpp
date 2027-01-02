#include "sensor_hub.h"

namespace aq {

SensorHub::SensorHub(IParticulateSensor& pm, IGasSensor& gas, IClimateSensor& climate)
    : pm_(pm),
      gas_(gas),
      climate_(climate),
      pm25_(defaultPm25Config()),
      no2_(defaultNo2Config()),
      hum_(defaultHumidityConfig()),
      temp_(defaultTemperatureConfig()),
      seq_(0) {}

bool SensorHub::begin() {
  bool ok = pm_.begin();
  ok = gas_.begin() && ok;
  ok = climate_.begin() && ok;
  return ok;
}

SensorSnapshot SensorHub::sample(uint32_t uptimeMs, uint32_t epochS) {
  // Capture a sequence number and timestamp alongside readings from every sensor channel.
  SensorSnapshot s;
  s.seq = ++seq_;
  s.uptime_ms = uptimeMs;
  s.epoch_s = epochS;
  s.pm25 = pm25_.update(pm_.readPm25());
  s.no2 = no2_.update(gas_.readNo2());
  HalSample h, t;
  climate_.read(h, t);
  s.humidity = hum_.update(h);
  s.temperature = temp_.update(t);
  return s;
}

}  // namespace aq
