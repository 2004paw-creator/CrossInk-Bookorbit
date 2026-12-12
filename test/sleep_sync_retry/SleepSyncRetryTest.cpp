// Covers when a Sync on Sleep that did not reach the server is retried from deep sleep,
// when the retries stop, and when the next attempt is scheduled (util/SleepSyncRetry.h).

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>

#include "SleepSyncRetry.h"

namespace {

using SleepSyncRetry::Config;
using SleepSyncRetry::Outcome;
using SleepSyncRetry::State;

constexpr uint32_t kPowerHeld = 1u << 0;
constexpr uint32_t kQuickResume = 1u << 1;
constexpr uint32_t kLibraryCurrent = 1u << 2;

// RTC_NOINIT memory after a cold boot: whatever the RAM held.
State garbage(const uint8_t fill) {
  State s;
  std::memset(&s, fill, sizeof(s));
  return s;
}

Outcome failed() {
  Outcome o;
  o.synced = false;
  o.advanced = true;
  o.enabled = true;
  o.batteryOk = true;
  return o;
}

void record(State& s, const Outcome& o, const uint32_t payload = 0, const Config& c = Config{}) {
  SleepSyncRetry::recordOutcome(s, o, payload, c, kPowerHeld);
}

State startedSeries(const Config& c = Config{}) {
  State s = garbage(0);
  record(s, failed(), 0, c);
  return s;
}

constexpr uint32_t at(const uint32_t hour, const uint32_t minute) { return hour * 60 + minute; }

}  // namespace

TEST(SleepSyncRetry, ColdBootMemoryIsNeverAPendingRetry) {
  for (const uint8_t fill : {0x00, 0xFF, 0xA5, 0x37}) {
    State s = garbage(fill);
    EXPECT_FALSE(SleepSyncRetry::pending(s)) << static_cast<int>(fill);
    uint32_t payload = 0xDEAD;
    EXPECT_FALSE(SleepSyncRetry::takeAttempt(s, payload));
    EXPECT_EQ(payload, 0xDEADu);
  }
}

TEST(SleepSyncRetry, AFailedSleepStartsASeriesWithoutThePowerPress) {
  State s = garbage(0);
  record(s, failed(), kPowerHeld | kQuickResume | kLibraryCurrent);
  ASSERT_TRUE(SleepSyncRetry::pending(s));
  EXPECT_EQ(s.attemptsLeft, Config{}.maxAttempts);
  uint32_t payload = 0;
  ASSERT_TRUE(SleepSyncRetry::takeAttempt(s, payload));
  EXPECT_EQ(payload, kQuickResume | kLibraryCurrent);
}

TEST(SleepSyncRetry, NothingStartsWhenOffOrWhenTheBookHasNotMoved) {
  Outcome off = failed();
  off.enabled = false;
  State s = garbage(0);
  record(s, off);
  EXPECT_FALSE(SleepSyncRetry::pending(s));

  Outcome unmoved = failed();
  unmoved.advanced = false;
  record(s, unmoved);
  EXPECT_FALSE(SleepSyncRetry::pending(s));
}

TEST(SleepSyncRetry, ASuccessfulSyncEndsTheSeries) {
  State s = startedSeries();
  uint32_t payload = 0;
  ASSERT_TRUE(SleepSyncRetry::takeAttempt(s, payload));
  Outcome ok = failed();
  ok.synced = true;
  record(s, ok, payload);
  EXPECT_FALSE(SleepSyncRetry::pending(s));
}

TEST(SleepSyncRetry, LowBatteryEndsTheSeries) {
  Outcome low = failed();
  low.batteryOk = false;
  State s = garbage(0);
  record(s, low);
  EXPECT_FALSE(SleepSyncRetry::pending(s));
  s = startedSeries();
  uint32_t payload = 0;
  ASSERT_TRUE(SleepSyncRetry::takeAttempt(s, payload));
  record(s, low, payload);
  EXPECT_FALSE(SleepSyncRetry::pending(s));
}

TEST(SleepSyncRetry, FailedRetriesSpendAttemptsAndStopAtTheCap) {
  Config c;
  c.maxAttempts = 4;
  State s = garbage(0);
  record(s, failed(), kQuickResume, c);
  uint32_t attempts = 0;
  uint32_t payload = 0;
  while (SleepSyncRetry::takeAttempt(s, payload)) {
    ++attempts;
    EXPECT_EQ(payload, kQuickResume);
    // The retry's own failure must not restart the series, even if the settings changed.
    record(s, failed(), payload, Config{});
    ASSERT_LE(attempts, 4u);
  }
  EXPECT_EQ(attempts, 4u);
  EXPECT_FALSE(SleepSyncRetry::pending(s));
}

TEST(SleepSyncRetry, AWakeClearsTheSeriesAndTheNextSleepStartsAFreshOne) {
  State s = startedSeries();
  uint32_t payload = 0;
  ASSERT_TRUE(SleepSyncRetry::takeAttempt(s, payload));
  record(s, failed(), payload);
  ASSERT_EQ(s.attemptsLeft, Config{}.maxAttempts - 1u);
  SleepSyncRetry::clear(s);
  EXPECT_FALSE(SleepSyncRetry::pending(s));
  EXPECT_TRUE(SleepSyncRetry::valid(s));
  record(s, failed());
  EXPECT_EQ(s.attemptsLeft, Config{}.maxAttempts);
}

TEST(SleepSyncRetry, ACorruptedWordIsNotTrusted) {
  State s = startedSeries();
  s.attemptsLeft = 200;
  EXPECT_FALSE(SleepSyncRetry::pending(s));
  State t = startedSeries();
  t.payload ^= 0x10;
  EXPECT_FALSE(SleepSyncRetry::pending(t));
  State u = startedSeries();
  u.config ^= 0x100;
  EXPECT_FALSE(SleepSyncRetry::pending(u));
}

TEST(SleepSyncRetry, SettingsAreCopiedAndClamped) {
  Config c;
  c.intervalMinutes = 5;  // below the 15-minute step
  c.fromHour = 7;
  c.untilHour = 9;
  c.maxAttempts = 200;
  c.utcOffsetQ = 52;
  const State s = startedSeries(c);
  EXPECT_EQ(SleepSyncRetry::intervalMinutes(s), 15);
  EXPECT_EQ(SleepSyncRetry::fromHour(s), 7);
  EXPECT_EQ(SleepSyncRetry::untilHour(s), 9);
  EXPECT_EQ(SleepSyncRetry::utcOffsetQ(s), 52);
  EXPECT_EQ(s.attemptsLeft, SleepSyncRetry::MAX_ATTEMPTS);
}

TEST(SleepSyncRetry, AttemptsWaitForTheWindow) {
  const State s = startedSeries();  // 60 min, 15:00 to 20:00
  // Put to sleep at uni at 12:37: the first attempt is at 15:00.
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(s, true, at(12, 37)), at(15, 0) - at(12, 37));
  // Inside the window: every interval.
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(s, true, at(15, 0)), 60u);
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(s, true, at(19, 0)), 60u);
  // 20:00 is the last one; after it, tomorrow's 15:00.
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(s, true, at(20, 0)), at(24, 0) - at(20, 0) + at(15, 0));
  // Without a clock the window cannot be honoured.
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(s, false, 0), 60u);
}

TEST(SleepSyncRetry, OvernightAndAnyTimeWindows) {
  Config night;
  night.fromHour = 22;
  night.untilHour = 6;
  const State n = startedSeries(night);
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(n, true, at(23, 30)), 60u);
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(n, true, at(4, 0)), 60u);
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(n, true, at(6, 0)), at(22, 0) - at(6, 0));

  Config any;
  any.fromHour = 0;
  any.untilHour = 0;
  any.intervalMinutes = 30;
  const State a = startedSeries(any);
  EXPECT_EQ(SleepSyncRetry::minutesUntilNextAttempt(a, true, at(3, 10)), 30u);
}

TEST(SleepSyncRetry, LocalTimeFollowsTheClockOffset) {
  // 2026-12-12 13:00:00 UTC.
  constexpr uint32_t epoch = 1797080400u;
  EXPECT_EQ(SleepSyncRetry::localMinuteOfDay(epoch, 48), at(13, 0));
  EXPECT_EQ(SleepSyncRetry::localMinuteOfDay(epoch, 52), at(14, 0));  // UTC+1, Denmark in winter
  EXPECT_EQ(SleepSyncRetry::localMinuteOfDay(epoch, 0), at(1, 0));    // UTC-12
}
