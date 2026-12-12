// Covers the arithmetic behind the finish date and the device pace a new book starts
// from (util/ReadingForecast.h). Reading the daily minutes and the clock is device side.

#include <gtest/gtest.h>

#include <cstdint>

#include "ReadingForecast.h"

using ReadingForecast::daysToFinish;
using ReadingForecast::devicePaceMillis;
using ReadingForecast::FinishWhen;
using ReadingForecast::finishWhen;
using ReadingForecast::minutesPerDay;

TEST(ReadingForecast, DailyPaceIsTheTwoWeekAverageWithAFloor) {
  EXPECT_EQ(minutesPerDay(14 * 30), 30u);
  EXPECT_EQ(minutesPerDay(14 * 30 + 13), 30u);
  // A quiet fortnight still forecasts at five minutes a day, never "never".
  EXPECT_EQ(minutesPerDay(0), ReadingForecast::MIN_MINUTES_PER_DAY);
  EXPECT_EQ(minutesPerDay(20), ReadingForecast::MIN_MINUTES_PER_DAY);
}

TEST(ReadingForecast, DaysToFinishCountsTodayAsDayZero) {
  // Four hours left at an hour a day: today, tomorrow, and two more days.
  EXPECT_EQ(daysToFinish(4 * 3600, 60), 3);
  EXPECT_EQ(daysToFinish(3600, 60), 0);
  EXPECT_EQ(daysToFinish(3601, 60), 0);   // rounds to the minute first
  EXPECT_EQ(daysToFinish(3660, 60), 1);
  EXPECT_EQ(daysToFinish(20, 60), 0);     // under a minute left: today
  EXPECT_EQ(daysToFinish(0, 60), -1);     // nothing left: no forecast
  EXPECT_EQ(daysToFinish(3600, 0), -1);
}

TEST(ReadingForecast, FinishIsNamedByDistance) {
  EXPECT_EQ(finishWhen(0), FinishWhen::Today);
  EXPECT_EQ(finishWhen(1), FinishWhen::Tomorrow);
  EXPECT_EQ(finishWhen(2), FinishWhen::Weekday);
  EXPECT_EQ(finishWhen(6), FinishWhen::Weekday);
  EXPECT_EQ(finishWhen(7), FinishWhen::Date);
}

TEST(ReadingForecast, DevicePaceNeedsHistoryAndAPlausibleSpeed) {
  uint32_t millis = 1;
  EXPECT_TRUE(devicePaceMillis(3000, 100, millis));
  EXPECT_EQ(millis, 30000u);
  EXPECT_FALSE(devicePaceMillis(600, 20, millis));  // too few pages to stand for a pace
  EXPECT_EQ(millis, 0u);
  EXPECT_FALSE(devicePaceMillis(50, 100, millis));      // 0.5 s a page: skimming
  EXPECT_FALSE(devicePaceMillis(100000, 100, millis));  // 16 min a page: left open
  EXPECT_FALSE(devicePaceMillis(0, 100, millis));
}
