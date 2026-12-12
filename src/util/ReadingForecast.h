#pragma once

#include <cstdint>

// When the book being read should be finished, and a first time-left guess for a book
// with no pace of its own yet.
//
// The finish date follows the BookOrbit Home forecast (BookOrbitHomeReadingData): the
// time left, read at the last two weeks' daily average, at least five minutes a day so a
// book read in one sitting does not forecast as finishing today forever. Unlike the Home,
// which can add the server's minutes from other devices, this reads this device's own
// daily minutes, so the reader, the Dashboard and the sleep screen agree without a sync.
//
// The device pace is the average time per forward page over every book read on this
// device (GlobalReadingStats). The reader seeds a new book's pace with it, at a small
// weight, so Time Left shows from the first page instead of after a few page turns, and
// the book's own pace takes over within ten pages (ReadingPace::estimateMillis).
//
// This header is the pure arithmetic, tested off the device (test/reading_forecast);
// ReadingForecast.cpp reads the files and the clock.
namespace ReadingForecast {

constexpr uint32_t PACE_DAYS = 14;
constexpr uint32_t MIN_MINUTES_PER_DAY = 5;

// The weight the device pace gets as a book's prior, in page samples. Below
// ReadingPace::kSessionSamples, so the book's own pages outweigh it quickly.
constexpr uint16_t DEVICE_PACE_WEIGHT = 3;
// A device pace needs this much history to stand for "how fast I read".
constexpr uint32_t MIN_DEVICE_PAGES = 30;
constexpr uint32_t MIN_PAGE_MILLIS = 2000;
constexpr uint32_t MAX_PAGE_MILLIS = 10u * 60u * 1000u;

inline uint32_t minutesPerDay(const uint32_t recentMinutes) {
  const uint32_t average = recentMinutes / PACE_DAYS;
  return average < MIN_MINUTES_PER_DAY ? MIN_MINUTES_PER_DAY : average;
}

// Days from today to the finish: 0 = today, 1 = tomorrow. -1 when nothing is left.
inline int32_t daysToFinish(const uint32_t secondsLeft, const uint32_t perDayMinutes) {
  if (secondsLeft == 0 || perDayMinutes == 0) return -1;
  const uint32_t minutesLeft = (secondsLeft + 30u) / 60u;
  if (minutesLeft == 0) return 0;
  return static_cast<int32_t>((minutesLeft + perDayMinutes - 1u) / perDayMinutes) - 1;
}

// Average milliseconds per forward page across all books, false without enough history
// or with a pace no reader has (a page left open, or pages skipped past).
inline bool devicePaceMillis(const uint32_t totalSeconds, const uint32_t totalPages, uint32_t& millis) {
  millis = 0;
  if (totalPages < MIN_DEVICE_PAGES || totalSeconds == 0) return false;
  const uint64_t average = (static_cast<uint64_t>(totalSeconds) * 1000u + totalPages / 2u) / totalPages;
  if (average < MIN_PAGE_MILLIS || average > MAX_PAGE_MILLIS) return false;
  millis = static_cast<uint32_t>(average);
  return true;
}

enum class FinishWhen : uint8_t { Today, Tomorrow, Weekday, Date };

// How to name a finish `days` ahead: a weekday within the week, a date after that.
inline FinishWhen finishWhen(const int32_t days) {
  if (days <= 0) return FinishWhen::Today;
  if (days == 1) return FinishWhen::Tomorrow;
  if (days < 7) return FinishWhen::Weekday;
  return FinishWhen::Date;
}

// Device side (ReadingForecast.cpp).

// Seconds of reading left -> a short finish label ("today", "tomorrow", "Thu", "19 Dec").
// False without a clock, without time left, or when the date cannot be computed.
bool formatFinish(uint32_t secondsLeft, char* out, unsigned outSize);

// The last PACE_DAYS days' reading on this device, read once and kept: the reader asks
// for it on every status bar draw. invalidate() forgets it (a new reading session).
uint32_t recentMinutesCached();
void invalidate();

}  // namespace ReadingForecast
