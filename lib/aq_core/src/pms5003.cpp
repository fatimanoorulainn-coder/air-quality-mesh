#include "pms5003.h"

namespace aq {

void Pms5003Parser::reset() {
  idx_ = 0;
  csErrors_ = 0;
  Pms5003Frame z = {0, 0, 0, 0, 0, 0};
  frame_ = z;
}

static uint16_t be16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }

bool Pms5003Parser::feed(uint8_t b) {
  // Re-synchronise on the two start bytes.
  if (idx_ == 0 && b != 0x42) return false;
  if (idx_ == 1 && b != 0x4D) {
    idx_ = (b == 0x42) ? 1 : 0;
    if (idx_ == 1) buf_[0] = b;
    return false;
  }
  buf_[idx_++] = b;

  if (idx_ == 4 && be16(&buf_[2]) != 28) {  // only the 32-byte frame is supported
    idx_ = 0;
    return false;
  }
  if (idx_ < sizeof(buf_)) return false;

  idx_ = 0;
  uint16_t sum = 0;
  for (size_t i = 0; i < 30; ++i) sum = (uint16_t)(sum + buf_[i]);
  if (sum != be16(&buf_[30])) {
    ++csErrors_;
    return false;
  }
  frame_.pm1_cf1 = be16(&buf_[4]);
  frame_.pm25_cf1 = be16(&buf_[6]);
  frame_.pm10_cf1 = be16(&buf_[8]);
  frame_.pm1_atm = be16(&buf_[10]);
  frame_.pm25_atm = be16(&buf_[12]);
  frame_.pm10_atm = be16(&buf_[14]);
  return true;
}

}  // namespace aq
