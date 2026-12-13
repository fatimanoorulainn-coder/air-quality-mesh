// SP-19 / M1 - Plantower PMS5003 UART frame parser (real-hardware driver core).
//
// The Wokwi simulation uses a potentiometer as a PM2.5 mock, but the HAL is
// written so the real sensor can be dropped in: Pms5003Sensor (src/hal) feeds
// UART bytes into this byte-wise parser. Being pure logic, the parser - frame
// sync, length and checksum handling - is fully unit-tested on the host.
//
// Frame: 0x42 0x4D | len(2)=28 | 13 x uint16 data | checksum(2)   = 32 bytes
// data[0..2] = PM1.0/2.5/10 "CF=1", data[3..5] = PM1.0/2.5/10 "atmospheric".
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace aq {

struct Pms5003Frame {
  uint16_t pm1_cf1, pm25_cf1, pm10_cf1;
  uint16_t pm1_atm, pm25_atm, pm10_atm;
};

class Pms5003Parser {
 public:
  Pms5003Parser() { reset(); }
  void reset();
  // Feed one byte; returns true when a complete, checksum-valid frame is ready.
  bool feed(uint8_t b);
  const Pms5003Frame& frame() const { return frame_; }
  uint32_t checksumErrors() const { return csErrors_; }

 private:
  uint8_t buf_[32];
  size_t idx_;
  Pms5003Frame frame_;
  uint32_t csErrors_;
};

}  // namespace aq
