// Unit tests: US EPA AQI (2024 PM2.5 breakpoints, NO2 1-h breakpoints).
#include <math.h>
#include <unity.h>

#include "aqi.h"

using namespace aq;

void setUp() {}
void tearDown() {}

void test_pm25_breakpoint_edges() {
  TEST_ASSERT_EQUAL_INT(0, aqiFromPm25(0.0f));
  TEST_ASSERT_EQUAL_INT(50, aqiFromPm25(9.0f));
  TEST_ASSERT_EQUAL_INT(51, aqiFromPm25(9.1f));
  TEST_ASSERT_EQUAL_INT(100, aqiFromPm25(35.4f));
  TEST_ASSERT_EQUAL_INT(101, aqiFromPm25(35.5f));
  TEST_ASSERT_EQUAL_INT(150, aqiFromPm25(55.4f));
  TEST_ASSERT_EQUAL_INT(151, aqiFromPm25(55.5f));
  TEST_ASSERT_EQUAL_INT(200, aqiFromPm25(125.4f));
  TEST_ASSERT_EQUAL_INT(201, aqiFromPm25(125.5f));
  TEST_ASSERT_EQUAL_INT(300, aqiFromPm25(225.4f));
  TEST_ASSERT_EQUAL_INT(301, aqiFromPm25(225.5f));
  TEST_ASSERT_EQUAL_INT(500, aqiFromPm25(325.4f));
}

void test_pm25_truncates_to_one_decimal() {
  // 9.09 truncates to 9.0 -> still "good"
  TEST_ASSERT_EQUAL_INT(50, aqiFromPm25(9.09f));
}

void test_pm25_above_scale_and_invalid() {
  TEST_ASSERT_EQUAL_INT(500, aqiFromPm25(600.0f));
  TEST_ASSERT_EQUAL_INT(-1, aqiFromPm25(-1.0f));
  TEST_ASSERT_EQUAL_INT(-1, aqiFromPm25(NAN));
}

void test_pm25_typical_lahore_winter_value() {
  // ~180 ug/m3 is a common Lahore smog-season reading -> "very unhealthy"
  int a = aqiFromPm25(180.0f);
  TEST_ASSERT_TRUE(a > 200 && a <= 300);
  TEST_ASSERT_EQUAL(AQI_VERY_UNHEALTHY, aqiCategory(a));
}

void test_no2_breakpoints() {
  TEST_ASSERT_EQUAL_INT(50, aqiFromNo2(53.0f));
  TEST_ASSERT_EQUAL_INT(51, aqiFromNo2(54.0f));
  TEST_ASSERT_EQUAL_INT(100, aqiFromNo2(100.0f));
  TEST_ASSERT_EQUAL_INT(101, aqiFromNo2(101.0f));
  TEST_ASSERT_EQUAL_INT(150, aqiFromNo2(360.0f));
  TEST_ASSERT_EQUAL_INT(200, aqiFromNo2(649.0f));
}

void test_category_names() {
  TEST_ASSERT_EQUAL_STRING("good", aqiCategoryName(aqiCategory(10)));
  TEST_ASSERT_EQUAL_STRING("usg", aqiCategoryName(aqiCategory(120)));
  TEST_ASSERT_EQUAL_STRING("hazardous", aqiCategoryName(aqiCategory(400)));
  TEST_ASSERT_EQUAL_STRING("invalid", aqiCategoryName(aqiCategory(-1)));
}

void test_overall_is_max_and_reports_dominant() {
  AqiResult r = computeAqi(20.0f, true, 300.0f, true);  // NO2 dominates
  TEST_ASSERT_EQUAL(POLLUTANT_NO2, r.dominant);
  TEST_ASSERT_EQUAL_INT(aqiFromNo2(300.0f), r.aqi);

  r = computeAqi(80.0f, true, 30.0f, true);  // PM2.5 dominates
  TEST_ASSERT_EQUAL(POLLUTANT_PM25, r.dominant);
}

void test_overall_ignores_invalid_channels() {
  AqiResult r = computeAqi(80.0f, false, 30.0f, true);
  TEST_ASSERT_EQUAL(POLLUTANT_NO2, r.dominant);
  r = computeAqi(80.0f, false, 30.0f, false);
  TEST_ASSERT_EQUAL_INT(-1, r.aqi);
  TEST_ASSERT_EQUAL(AQI_INVALID, r.category);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_pm25_breakpoint_edges);
  RUN_TEST(test_pm25_truncates_to_one_decimal);
  RUN_TEST(test_pm25_above_scale_and_invalid);
  RUN_TEST(test_pm25_typical_lahore_winter_value);
  RUN_TEST(test_no2_breakpoints);
  RUN_TEST(test_category_names);
  RUN_TEST(test_overall_is_max_and_reports_dominant);
  RUN_TEST(test_overall_ignores_invalid_channels);
  return UNITY_END();
}
