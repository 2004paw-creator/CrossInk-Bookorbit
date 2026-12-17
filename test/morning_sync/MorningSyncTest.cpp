// Covers when Morning Sync wakes the device from deep sleep, which slot a timer wake
// counts for, and when a night's slots end (util/MorningSync.h).

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>

#include "MorningSync.h"

namespace {

using MorningSync::Config;
using MorningSync::State;

// Danish winter time: UTC+1, as CrossPointSettings::clockUtcOffsetQ stores it.
constexpr uint8_t kCopenhagenWinter = 48 + 4;

// Days since 1970-01-01 for a civil date (Howard Hinnant's algorithm).
int64_t daysFromCivil(int64_t y, const unsigned m, const unsigned d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const auto yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

// UTC epoch of a local time in Copenhagen winter time.
uint32_t local(const unsigned day, const unsigned h, const unsigned min = 0, const unsigned sec = 0) {
  const int64_t utc = daysFromCivil(2026, 12, day) * 86400 + h * 3600 + min * 60 + sec - 3600;
  return static_cast<uint32_t>(utc);
}

State garbage(const uint8_t fill) {
  State s;
  std::memset(&s, fill, sizeof(s));
  return s;
}

State configured(const bool enabled = true, const uint8_t hour = 4) {
  State s = garbage(0xA5);
  Config c;
  c.enabled = enabled;
  c.hour = hour;
  c.utcOffsetQ = kCopenhagenWinter;
  MorningSync::configure(s, c);
  return s;
}

// What main.cpp does at a sleep and the timer wake that follows it.
uint32_t sleepAndWake(State& s, const uint32_t now) {
  const uint32_t slot = MorningSync::nextSlot(s, now);
  MorningSync::setArmedSlot(s, slot);
  EXPECT_TRUE(MorningSync::takeAttempt(s));
  return slot;
}

TEST(MorningSyncTest, ColdBootGarbageIsNeverASlot) {
  for (const uint8_t fill : {0x00, 0xFF, 0xA5}) {
    State s = garbage(fill);
    EXPECT_FALSE(MorningSync::valid(s));
    EXPECT_EQ(MorningSync::nextSlot(s, local(13, 22)), 0u);
    EXPECT_FALSE(MorningSync::takeAttempt(s));
  }
}

TEST(MorningSyncTest, OffMeansNoSlot) {
  const State s = configured(false);
  EXPECT_EQ(MorningSync::nextSlot(s, local(13, 22)), 0u);
}

TEST(MorningSyncTest, EveningSleepWakesAtFourNextMorning) {
  const State s = configured();
  EXPECT_EQ(MorningSync::nextSlot(s, local(13, 22, 30)), local(14, 4));
}

TEST(MorningSyncTest, SleepAfterMidnightStillWakesAtFour) {
  const State s = configured();
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 1, 15)), local(14, 4));
}

TEST(MorningSyncTest, FailedFourOClockTriesAgainAtFive) {
  State s = configured();
  EXPECT_EQ(sleepAndWake(s, local(13, 22)), local(14, 4));
  MorningSync::recordOutcome(s, false);
  // Back to sleep right after the failed attempt.
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 4, 0, 20)), local(14, 5));
}

TEST(MorningSyncTest, FourFailuresWaitForTheNextNight) {
  State s = configured();
  sleepAndWake(s, local(13, 22));
  MorningSync::recordOutcome(s, false);
  EXPECT_EQ(sleepAndWake(s, local(14, 4, 0, 20)), local(14, 5));
  MorningSync::recordOutcome(s, false);
  EXPECT_EQ(sleepAndWake(s, local(14, 5, 0, 20)), local(14, 6));
  MorningSync::recordOutcome(s, false);
  EXPECT_EQ(sleepAndWake(s, local(14, 6, 0, 20)), local(14, 7));
  MorningSync::recordOutcome(s, false);
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 7, 0, 20)), local(15, 4));
}

TEST(MorningSyncTest, SuccessAtSixEndsTheNight) {
  State s = configured();
  sleepAndWake(s, local(13, 22));
  MorningSync::recordOutcome(s, false);
  sleepAndWake(s, local(14, 4, 0, 20));
  MorningSync::recordOutcome(s, false);
  EXPECT_EQ(sleepAndWake(s, local(14, 5, 0, 20)), local(14, 6));
  MorningSync::recordOutcome(s, true);
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 6, 0, 20)), local(15, 4));
}

TEST(MorningSyncTest, SuccessSkipsTheFiveOClockSlot) {
  State s = configured();
  sleepAndWake(s, local(13, 22));
  MorningSync::recordOutcome(s, true);
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 4, 0, 15)), local(15, 4));
}

TEST(MorningSyncTest, EarlyTimerCountsForItsSlot) {
  // The RTC timer runs on the internal RC oscillator and can fire minutes early. The wake
  // at 03:52 is the 04:00 attempt: a failure goes on to 05:00, not back to 04:00.
  State s = configured();
  EXPECT_EQ(sleepAndWake(s, local(13, 22)), local(14, 4));
  MorningSync::recordOutcome(s, false);
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 3, 52, 20)), local(14, 5));
}

TEST(MorningSyncTest, EarlyTimerSuccessEndsItsNight) {
  State s = configured();
  sleepAndWake(s, local(13, 22));
  MorningSync::recordOutcome(s, true);
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 3, 52, 20)), local(15, 4));
}

TEST(MorningSyncTest, ReadingAtFourThirtyStillGetsTheFiveOClockSlot) {
  // Awake through 04:00: that slot was never tried, and the next sleep takes 05:00.
  const State s = configured();
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 4, 30)), local(14, 5));
}

TEST(MorningSyncTest, SlotTooCloseIsLeftForTheNext) {
  const State s = configured();
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 3, 59, 30)), local(14, 5));
}

TEST(MorningSyncTest, WakeForSomethingElseIsNotAMorningAttempt) {
  // The timer was armed for a retry: the wake must go to the retry.
  State s = configured();
  MorningSync::setArmedSlot(s, 0);
  EXPECT_FALSE(MorningSync::takeAttempt(s));
}

TEST(MorningSyncTest, ReconfiguringKeepsTheNightsProgress) {
  State s = configured();
  sleepAndWake(s, local(13, 22));
  MorningSync::recordOutcome(s, true);
  Config c;
  c.enabled = true;
  c.hour = 4;
  c.utcOffsetQ = kCopenhagenWinter;
  MorningSync::configure(s, c);
  EXPECT_EQ(MorningSync::nextSlot(s, local(14, 4, 30)), local(15, 4));
}

TEST(MorningSyncTest, LateHourSecondSlotBelongsToTheSameNight) {
  // Set at 23: the night's slots are 23:00 to 02:00. A success at 23:00 skips the rest.
  State s = configured(true, 23);
  EXPECT_EQ(sleepAndWake(s, local(13, 22)), local(13, 23));
  MorningSync::recordOutcome(s, true);
  EXPECT_EQ(MorningSync::nextSlot(s, local(13, 23, 0, 20)), local(14, 23));
}

TEST(MorningSyncTest, LateHourFailureTriesAtMidnight) {
  State s = configured(true, 23);
  sleepAndWake(s, local(13, 22));
  MorningSync::recordOutcome(s, false);
  EXPECT_EQ(MorningSync::nextSlot(s, local(13, 23, 0, 20)), local(14, 0));
}

TEST(MorningSyncTest, SummerTimeShiftsTheSlot) {
  State s = garbage(0);
  Config c;
  c.enabled = true;
  c.hour = 4;
  c.utcOffsetQ = 48 + 8;  // UTC+2
  MorningSync::configure(s, c);
  // 04:00 at UTC+2 is an hour before 04:00 at UTC+1.
  EXPECT_EQ(MorningSync::nextSlot(s, local(13, 22)), local(14, 3));
}

TEST(MorningSyncTest, TamperedStateIsRejected) {
  State s = configured();
  s.lastSlot += 1;
  EXPECT_FALSE(MorningSync::valid(s));
  EXPECT_EQ(MorningSync::nextSlot(s, local(13, 22)), 0u);
}

}  // namespace
