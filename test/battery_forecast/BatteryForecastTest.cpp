#include <gtest/gtest.h>

#include "util/BatteryForecast.h"

using namespace BatteryForecast;

namespace {
constexpr uint32_t T0 = 1765000000;
constexpr uint32_t HOUR = 3600;
}  // namespace

TEST(BatteryForecast, NeedsADayAndAFewPercent) {
  History h;
  addSample(h, T0, 90, false);
  addSample(h, T0 + 6 * HOUR, 88, false);
  EXPECT_EQ(daysLeft(h, 88), -1);  // too short to trust
  addSample(h, T0 + 2 * DAY, 80, false);
  // 10% over 2 days = 5%/day; 80% lasts 16 days.
  EXPECT_EQ(daysLeft(h, 80), 16);
}

TEST(BatteryForecast, ChargeStartsANewSegmentButKeepsTheOldRate) {
  History h;
  addSample(h, T0, 100, false);
  addSample(h, T0 + 4 * DAY, 60, false);              // 10%/day
  addSample(h, T0 + 4 * DAY + HOUR, 70, true);        // plugged in
  addSample(h, T0 + 4 * DAY + 3 * HOUR, 100, false);  // off the charger
  addSample(h, T0 + 4 * DAY + 9 * HOUR, 99, false);
  // The new segment is too short, so the old rate answers.
  EXPECT_EQ(daysLeft(h, 99), 9);
}

TEST(BatteryForecast, AJumpUpIsACharge) {
  History h;
  addSample(h, T0, 50, false);
  addSample(h, T0 + 2 * DAY, 40, false);  // 5%/day
  addSample(h, T0 + 3 * DAY, 95, false);  // charged while asleep
  EXPECT_EQ(h.segmentStartPercent, 95);
  EXPECT_EQ(daysLeft(h, 95), 19);
}

TEST(BatteryForecast, HighReadingOffTheChargerIsReplaced) {
  History h;
  addSample(h, T0, 100, false);
  addSample(h, T0 + HOUR, 96, false);  // voltage sag, not use
  EXPECT_EQ(h.segmentStartPercent, 96);
  addSample(h, T0 + HOUR + 4 * DAY, 76, false);  // 20% in 4 days
  EXPECT_EQ(daysLeft(h, 76), 15);
}
