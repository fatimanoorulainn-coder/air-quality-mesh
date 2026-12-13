// Test doubles for the HAL interfaces. Each fake returns a scripted value and
// can be switched into a failure mode to exercise the fault-handling paths.
#pragma once

#include <math.h>

#include "sensor_hal.h"

namespace aq_test {

class FakePm : public aq::IParticulateSensor {
 public:
  FakePm() : value(10.0f), fail(false), begun(false) {}
  bool begin() { begun = true; return true; }
  aq::HalSample readPm25() {
    aq::HalSample s = {!fail, fail ? NAN : value};
    return s;
  }
  const char* model() const { return "fake-pm"; }
  float value;
  bool fail;
  bool begun;
};

class FakeGas : public aq::IGasSensor {
 public:
  FakeGas() : value(20.0f), fail(false) {}
  bool begin() { return true; }
  aq::HalSample readNo2() {
    aq::HalSample s = {!fail, fail ? NAN : value};
    return s;
  }
  const char* model() const { return "fake-no2"; }
  float value;
  bool fail;
};

class FakeClimate : public aq::IClimateSensor {
 public:
  FakeClimate() : hum(50.0f), temp(25.0f), fail(false) {}
  bool begin() { return true; }
  void read(aq::HalSample& h, aq::HalSample& t) {
    h.ok = !fail; h.value = fail ? NAN : hum;
    t.ok = !fail; t.value = fail ? NAN : temp;
  }
  const char* model() const { return "fake-dht"; }
  float hum, temp;
  bool fail;
};

}  // namespace aq_test
