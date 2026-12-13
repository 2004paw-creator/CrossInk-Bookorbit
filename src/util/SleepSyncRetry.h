#pragma once

#include <cstdint>

// Retrying a Sync on Sleep that could not reach the server.
//
// Sync on Sleep runs once, when the device goes to sleep. Put to sleep where no saved
// network answers (or the server is down), it gives up, and the progress waits for the
// next sleep. A reader that is not touched again until the next day never gets there.
//
// With Settings > System > Retry Sleep Sync on, a sleep sync that fails while the book
// has moved since its last sync starts a series of retries. Each one arms the RTC timer
// next to the power button when the device goes to deep sleep; the timer wake restarts
// straight into the existing sleep sync boot (the same silent path a sleep takes), which
// syncs behind the sleep screen and goes back to sleep. A sync that reaches the server
// ends the series; so does running out of attempts, a low battery, or the user waking the
// device (their next sleep syncs anyway).
//
// This header holds the decisions only, on a plain struct, so they can be tested off
// the device (test/sleep_sync_retry). The struct lives in RTC_NOINIT memory in
// main.cpp: it survives deep sleep and ESP.restart(), not power loss, and holds
// garbage on a cold boot, hence the magic and the check word. The settings are copied
// in when a series starts, as the deep sleep entries that run before the SD card is
// mounted (a wake press that fails verification) have no settings to read.
//
// Only S3 boards keep the battery latch, and with it the RTC timer, through deep sleep
// (see HalPowerManager::startDeepSleep): the C3 boards drop power, so main.cpp never
// arms the timer there.
namespace SleepSyncRetry {

constexpr uint32_t MAGIC = 0xC1EAB047;
constexpr uint32_t MAX_ATTEMPTS = 24;
constexpr uint16_t MIN_INTERVAL_MINUTES = 15;
constexpr uint16_t MAX_INTERVAL_MINUTES = 240;
// Each failed attempt keeps Wi-Fi up for up to ~17 s (scan + join timeouts). Below
// this, the battery is worth more than an early upload.
constexpr uint16_t MIN_BATTERY_PERCENT = 15;
constexpr uint32_t MINUTES_PER_DAY = 24 * 60;

// The user's settings, as a series starts.
struct Config {
  uint16_t intervalMinutes = 60;
  // Attempts run only from fromHour:00 to untilHour:00 local time (an overnight window
  // such as 22 to 6 wraps). Equal hours mean any time.
  uint8_t fromHour = 15;
  uint8_t untilHour = 20;
  uint8_t maxAttempts = 6;
  // CrossPointSettings::clockUtcOffsetQ: quarter hours, biased by 48.
  uint8_t utcOffsetQ = 48;
};

struct State {
  uint32_t magic;
  uint32_t attemptsLeft;
  // The BOOKORBIT_SLEEP_SYNC payload of the sleep being retried, minus POWER_HELD.
  uint32_t payload;
  // Set while a timer-woken attempt runs, so its failure spends an attempt instead of
  // starting a fresh series.
  uint32_t inRetry;
  // Config packed: interval (bits 0-7, in 15-minute steps), from (8-15), until (16-23),
  // utcOffsetQ (24-31).
  uint32_t config;
  uint32_t check;
};

inline uint32_t packConfig(const Config& c) {
  uint32_t steps = c.intervalMinutes / MIN_INTERVAL_MINUTES;
  if (steps < 1) steps = 1;
  if (steps > MAX_INTERVAL_MINUTES / MIN_INTERVAL_MINUTES) steps = MAX_INTERVAL_MINUTES / MIN_INTERVAL_MINUTES;
  return steps | (static_cast<uint32_t>(c.fromHour % 24) << 8) | (static_cast<uint32_t>(c.untilHour % 24) << 16) |
         (static_cast<uint32_t>(c.utcOffsetQ) << 24);
}

inline uint16_t intervalMinutes(const State& s) {
  return static_cast<uint16_t>((s.config & 0xFF) * MIN_INTERVAL_MINUTES);
}
inline uint8_t fromHour(const State& s) { return static_cast<uint8_t>((s.config >> 8) & 0xFF); }
inline uint8_t untilHour(const State& s) { return static_cast<uint8_t>((s.config >> 16) & 0xFF); }
inline uint8_t utcOffsetQ(const State& s) { return static_cast<uint8_t>(s.config >> 24); }

inline uint32_t checkWord(const State& s) {
  return s.magic ^ (s.attemptsLeft * 0x9E3779B1u) ^ (s.payload * 0x85EBCA77u) ^ (s.inRetry * 0xC2B2AE3Du) ^
         (s.config * 0x27D4EB2Fu) ^ 0xA5A5A5A5u;
}

inline bool valid(const State& s) {
  const uint32_t steps = s.config & 0xFF;
  return s.magic == MAGIC && s.check == checkWord(s) && s.attemptsLeft <= MAX_ATTEMPTS && s.inRetry <= 1 &&
         steps >= 1 && steps <= MAX_INTERVAL_MINUTES / MIN_INTERVAL_MINUTES && fromHour(s) < 24 && untilHour(s) < 24;
}

inline void seal(State& s) {
  s.magic = MAGIC;
  s.check = checkWord(s);
}

inline void clear(State& s) {
  s.attemptsLeft = 0;
  s.payload = 0;
  s.inRetry = 0;
  s.config = packConfig(Config{});
  seal(s);
}

inline bool pending(const State& s) { return valid(s) && s.attemptsLeft > 0; }

struct Outcome {
  // The sync reached the server (Wi-Fi came up and the sync did not fail).
  bool synced = false;
  // The book's position differs from where its last successful sync left it. A book
  // that has not moved has nothing to upload, so a failure there starts no series.
  bool advanced = true;
  // Retry Sleep Sync is on.
  bool enabled = false;
  bool batteryOk = true;
};

// powerHeldBit: BOOKORBIT_SLEEP_SYNC_PAYLOAD_POWER_HELD. A timer wake has no press to
// wait out, so it is dropped from the payload the retries replay.
inline void recordOutcome(State& s, const Outcome& outcome, const uint32_t payload, const Config& config,
                          const uint32_t powerHeldBit) {
  if (outcome.synced || !outcome.batteryOk || !outcome.enabled) {
    clear(s);
    return;
  }
  if (valid(s) && s.inRetry != 0) {
    // A retry that failed: its attempt was already spent when it started.
    s.inRetry = 0;
    if (s.attemptsLeft == 0) {
      clear(s);
      return;
    }
    seal(s);
    return;
  }
  if (!outcome.advanced) {
    clear(s);
    return;
  }
  // A sleep the user started, which could not sync: start a fresh series.
  uint32_t attempts = config.maxAttempts;
  if (attempts < 1) attempts = 1;
  if (attempts > MAX_ATTEMPTS) attempts = MAX_ATTEMPTS;
  s.attemptsLeft = attempts;
  s.payload = payload & ~powerHeldBit;
  s.inRetry = 0;
  s.config = packConfig(config);
  seal(s);
}

// At a timer wake: spends one attempt and hands back the payload to replay.
inline bool takeAttempt(State& s, uint32_t& payload) {
  if (!pending(s)) return false;
  s.attemptsLeft -= 1;
  s.inRetry = 1;
  payload = s.payload;
  seal(s);
  return true;
}

inline bool inWindow(const uint32_t minuteOfDay, const uint8_t from, const uint8_t until) {
  if (from == until) return true;
  const uint32_t start = from * 60u;
  const uint32_t end = until * 60u;
  if (start < end) return minuteOfDay >= start && minuteOfDay <= end;
  return minuteOfDay >= start || minuteOfDay <= end;  // overnight
}

// Minutes from now to the next attempt: one interval on, pushed forward to the window's
// start when that would land outside it. Without a trusted clock the window cannot be
// honoured, and the interval alone decides. localMinuteOfDay: 0-1439.
inline uint32_t minutesUntilNextAttempt(const State& s, const bool haveClock, const uint32_t localMinuteOfDay) {
  const uint32_t interval = intervalMinutes(s);
  if (!haveClock) return interval;
  const uint8_t from = fromHour(s);
  const uint8_t until = untilHour(s);
  const uint32_t now = localMinuteOfDay % MINUTES_PER_DAY;
  if (inWindow((now + interval) % MINUTES_PER_DAY, from, until)) return interval;
  const uint32_t start = from * 60u;
  uint32_t wait = (start + MINUTES_PER_DAY - now) % MINUTES_PER_DAY;
  if (wait == 0) wait = MINUTES_PER_DAY;
  return wait;
}

// Local minute of the day for a UTC epoch and CrossPointSettings::clockUtcOffsetQ.
inline uint32_t localMinuteOfDay(const uint32_t epochSeconds, const uint8_t offsetQ) {
  const int64_t local = static_cast<int64_t>(epochSeconds) + (static_cast<int64_t>(offsetQ) - 48) * 15 * 60;
  const int64_t secondsInDay = 86400;
  int64_t ofDay = local % secondsInDay;
  if (ofDay < 0) ofDay += secondsInDay;
  return static_cast<uint32_t>(ofDay / 60);
}

}  // namespace SleepSyncRetry
