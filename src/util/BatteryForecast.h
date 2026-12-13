#pragma once

// How many days the battery has left, from how fast it has actually been going
// down. Pure logic (no clock, storage or hardware), so it is unit tested.
//
// A "segment" is the stretch since the last charge. Its drop over its length
// gives the rate; a segment shorter than a day or with less than a 3% drop is
// too noisy (the X4 reads its charge from the voltage), so until the current
// one is long enough the previous segment's rate stands in.

#include <cstdint>

namespace BatteryForecast {

struct History {
  uint32_t segmentStart = 0;  // epoch seconds; 0 = no segment yet
  uint8_t segmentStartPercent = 0;
  uint32_t lastSample = 0;
  uint8_t lastPercent = 0;
  uint16_t savedRateCenti = 0;  // previous segment's rate, % per day x100; 0 = unknown
};

constexpr uint32_t DAY = 24 * 60 * 60;
constexpr uint32_t MIN_SPAN = DAY;
constexpr int MIN_DROP = 3;
// A rise this big between samples is a charge, not noise.
constexpr int CHARGE_RISE = 3;

// % per day x100 of the current segment, or 0 when it can't tell yet.
inline uint16_t segmentRate(const History& h) {
  if (h.segmentStart == 0 || h.lastSample <= h.segmentStart) return 0;
  const uint32_t span = h.lastSample - h.segmentStart;
  const int drop = static_cast<int>(h.segmentStartPercent) - static_cast<int>(h.lastPercent);
  if (span < MIN_SPAN || drop < MIN_DROP) return 0;
  const uint64_t centi = static_cast<uint64_t>(drop) * 100ULL * DAY / span;
  return static_cast<uint16_t>(centi > 60000 ? 60000 : (centi == 0 ? 1 : centi));
}

// Adds a reading. `charging`: on external power right now.
inline void addSample(History& h, const uint32_t epoch, const uint8_t percent, const bool charging) {
  if (epoch == 0) return;
  const bool charged =
      h.segmentStart != 0 && static_cast<int>(percent) >= static_cast<int>(h.lastPercent) + CHARGE_RISE;
  if (h.segmentStart == 0 || charging || charged || epoch < h.lastSample) {
    // Close the segment: keep its rate if it was long enough to trust.
    const uint16_t rate = segmentRate(h);
    if (rate) h.savedRateCenti = rate;
    if (charging) {
      h.segmentStart = 0;  // a new segment starts at the first reading off the charger
      h.lastSample = epoch;
      h.lastPercent = percent;
      return;
    }
    h.segmentStart = epoch;
    h.segmentStartPercent = percent;
  }
  // The reading straight off the charger runs high (the X4 estimates charge
  // from the voltage, which sags in the first hours). A lower reading within
  // two hours of the start becomes the start instead.
  else if (epoch - h.segmentStart < 2 * 60 * 60 && percent < h.segmentStartPercent) {
    h.segmentStart = epoch;
    h.segmentStartPercent = percent;
  }
  h.lastSample = epoch;
  h.lastPercent = percent;
}

// Days left at `percent`, or -1 when there is no rate yet.
inline int daysLeft(const History& h, const uint8_t percent) {
  uint16_t rate = segmentRate(h);
  if (rate == 0) rate = h.savedRateCenti;
  if (rate == 0) return -1;
  const int days = static_cast<int>(static_cast<uint32_t>(percent) * 100U / rate);
  return days > 99 ? 99 : days;
}

}  // namespace BatteryForecast
