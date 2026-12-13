// Unit tests: PMS5003 UART frame parser (real-hardware HAL driver core).
#include <string.h>
#include <unity.h>

#include "pms5003.h"

using namespace aq;

// Builds a valid 32-byte frame with the given atmospheric PM2.5.
static void makeFrame(uint8_t* f, uint16_t pm25atm) {
  memset(f, 0, 32);
  f[0] = 0x42; f[1] = 0x4D; f[2] = 0; f[3] = 28;
  uint16_t vals[6] = {10, 20, 30, 11, pm25atm, 33};
  for (int i = 0; i < 6; ++i) {
    f[4 + 2 * i] = (uint8_t)(vals[i] >> 8);
    f[5 + 2 * i] = (uint8_t)(vals[i] & 0xFF);
  }
  uint16_t sum = 0;
  for (int i = 0; i < 30; ++i) sum = (uint16_t)(sum + f[i]);
  f[30] = (uint8_t)(sum >> 8);
  f[31] = (uint8_t)(sum & 0xFF);
}

static int feedAll(Pms5003Parser& p, const uint8_t* d, size_t n) {
  int frames = 0;
  for (size_t i = 0; i < n; ++i) if (p.feed(d[i])) ++frames;
  return frames;
}

void setUp() {}
void tearDown() {}

void test_valid_frame_parsed() {
  uint8_t f[32];
  makeFrame(f, 287);  // > 255 to check big-endian handling
  Pms5003Parser p;
  TEST_ASSERT_EQUAL_INT(1, feedAll(p, f, 32));
  TEST_ASSERT_EQUAL_UINT16(287, p.frame().pm25_atm);
  TEST_ASSERT_EQUAL_UINT16(20, p.frame().pm25_cf1);
  TEST_ASSERT_EQUAL_UINT16(33, p.frame().pm10_atm);
}

void test_resyncs_after_leading_garbage() {
  uint8_t stream[40];
  stream[0] = 0x00; stream[1] = 0x42; stream[2] = 0x13;  // false start
  stream[3] = 0xFF; stream[4] = 0x42; stream[5] = 0x42;  // double 0x42
  makeFrame(stream + 6, 55);
  // stream[5]=0x42 then frame begins with 0x42 0x4D
  Pms5003Parser p;
  TEST_ASSERT_EQUAL_INT(1, feedAll(p, stream, 38));
  TEST_ASSERT_EQUAL_UINT16(55, p.frame().pm25_atm);
}

void test_bad_checksum_rejected_and_counted() {
  uint8_t f[32];
  makeFrame(f, 100);
  f[12] ^= 0x01;  // corrupt payload
  Pms5003Parser p;
  TEST_ASSERT_EQUAL_INT(0, feedAll(p, f, 32));
  TEST_ASSERT_EQUAL_UINT32(1, p.checksumErrors());
}

void test_back_to_back_frames() {
  uint8_t s[64];
  makeFrame(s, 12);
  makeFrame(s + 32, 13);
  Pms5003Parser p;
  TEST_ASSERT_EQUAL_INT(2, feedAll(p, s, 64));
  TEST_ASSERT_EQUAL_UINT16(13, p.frame().pm25_atm);
}

void test_wrong_length_field_rejected() {
  uint8_t f[32];
  makeFrame(f, 50);
  f[3] = 20;
  Pms5003Parser p;
  TEST_ASSERT_EQUAL_INT(0, feedAll(p, f, 32));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_valid_frame_parsed);
  RUN_TEST(test_resyncs_after_leading_garbage);
  RUN_TEST(test_bad_checksum_rejected_and_counted);
  RUN_TEST(test_back_to_back_frames);
  RUN_TEST(test_wrong_length_field_rejected);
  return UNITY_END();
}
