#pragma once

#include <cstdint>

// Morning Sync: a BookOrbit sync from deep sleep at a set hour every night.
//
// Sync on Sleep sends this reader's progress, but nothing fetches what another device
// (a Kobo, the phone) read later in the evening until this one is woken. With
// Settings > System > Morning Sync on, the device wakes on the RTC timer at the set hour,
// syncs behind the sleep screen exactly as a sleep sync does, and goes back to sleep: in
// the morning the book opens where the other device left it.
//
// Four slots a night: the set hour and the three hours after it, in case a sync does not
// reach the server (the router restarting, say). A sync that gets through ends the night.
// The timer is armed at every deep sleep, next to a pending sleep sync retry (see
// SleepSyncRetry.h), whichever comes first.
//
// This header holds the decisions only, on a plain struct, so they can be tested off the
// device (test/morning_sync). The struct lives in RTC_NOINIT memory in main.cpp: it
// survives deep sleep and ESP.restart(), not power loss, and holds garbage on a cold boot,
// hence the magic and the check word. The settings are copied in at each sleep, as the
// deep sleep entries that run before the SD card is mounted (a wake press that fails
// verification) have no settings to read. S3 boards only, like the retries.
namespace MorningSync {

constexpr uint32_t MAGIC = 0x4D524E47;  // "MRNG"
// The set hour, then each of the three hours after it.
constexpr uint32_t SLOTS_PER_NIGHT = 4;
// Below this charge (and off the charger) the night is skipped: the reader is close to
// shutting itself off, and a sync could leave it with nothing for the morning.
constexpr uint16_t MIN_BATTERY_PERCENT = 5;
constexpr int64_t SECONDS_PER_DAY = 86400;
constexpr int64_t SECONDS_PER_HOUR = 3600;
// A slot this close is left for the next one: the device is only now going to sleep.
constexpr int64_t MIN_LEAD_SECONDS = 60;

// The user's settings, as the device goes to sleep.
struct Config {
  // Morning Sync is on and there is something to sync (see main.cpp).
  bool enabled = false;
  uint8_t hour = 4;
  // CrossPointSettings::clockUtcOffsetQ: quarter hours, biased by 48.
  uint8_t utcOffsetQ = 48;
};

struct State {
  uint32_t magic;
  // Config packed: enabled (bit 0), hour (bits 8-15), utcOffsetQ (bits 16-23).
  uint32_t config;
  // UTC epoch of the slot the RTC timer is armed for; 0 when it is armed for something
  // else (a retry) or not at all. Tells a timer wake which of the two it is.
  uint32_t armedSlot;
  // UTC epoch of the last slot a sync was started for.
  uint32_t lastSlot;
  // The night (see nightOf()) whose sync got through; 0 = none yet.
  uint32_t doneNight;
  uint32_t check;
};

inline uint32_t packConfig(const Config& c) {
  return (c.enabled ? 1u : 0u) | (static_cast<uint32_t>(c.hour % 24) << 8) |
         (static_cast<uint32_t>(c.utcOffsetQ) << 16);
}

inline bool enabled(const State& s) { return (s.config & 1u) != 0; }
inline uint8_t hour(const State& s) { return static_cast<uint8_t>((s.config >> 8) & 0xFF); }
inline uint8_t utcOffsetQ(const State& s) { return static_cast<uint8_t>((s.config >> 16) & 0xFF); }

inline uint32_t checkWord(const State& s) {
  return s.magic ^ (s.config * 0x9E3779B1u) ^ (s.armedSlot * 0x85EBCA77u) ^ (s.lastSlot * 0xC2B2AE3Du) ^
         (s.doneNight * 0x27D4EB2Fu) ^ 0x5A5A5A5Au;
}

inline bool valid(const State& s) {
  return s.magic == MAGIC && s.check == checkWord(s) && hour(s) < 24 && (s.config >> 24) == 0;
}

inline void seal(State& s) {
  s.magic = MAGIC;
  s.check = checkWord(s);
}

// At each sleep, with the settings at hand. Keeps the night's progress (the last slot
// tried, a sync that got through), unless the state did not survive.
inline void configure(State& s, const Config& c) {
  if (!valid(s)) {
    s.armedSlot = 0;
    s.lastSlot = 0;
    s.doneNight = 0;
  }
  s.config = packConfig(c);
  seal(s);
}

inline int64_t offsetSeconds(const State& s) { return (static_cast<int64_t>(utcOffsetQ(s)) - 48) * 15 * 60; }

// The night a slot belongs to: the local day its first slot falls on. The later slots of a
// night set at 23 fall on the next day and still count for the night before.
inline uint32_t nightOf(const State& s, const uint32_t slotEpoch) {
  const int64_t local = static_cast<int64_t>(slotEpoch) + offsetSeconds(s) - hour(s) * SECONDS_PER_HOUR;
  if (local < 0) return 0;
  return static_cast<uint32_t>(local / SECONDS_PER_DAY);
}

// UTC epoch of the next slot to wake for, or 0 for none (off, or no usable state). Skips
// slots already tried, slots too close to arm, and the rest of a night whose sync got
// through. `now` must come from a trusted clock: without one there is no 4 o'clock.
inline uint32_t nextSlot(const State& s, const uint32_t now) {
  if (!valid(s) || !enabled(s)) return 0;
  const int64_t offset = offsetSeconds(s);
  const int64_t nowLocal = static_cast<int64_t>(now) + offset;
  if (nowLocal < SECONDS_PER_DAY) return 0;
  const int64_t today = nowLocal / SECONDS_PER_DAY;
  for (int64_t night = today - 1; night <= today + 1; ++night) {
    if (s.doneNight != 0 && night == static_cast<int64_t>(s.doneNight)) continue;
    for (uint32_t k = 0; k < SLOTS_PER_NIGHT; ++k) {
      const int64_t slot = night * SECONDS_PER_DAY + (hour(s) + static_cast<int64_t>(k)) * SECONDS_PER_HOUR - offset;
      if (slot <= static_cast<int64_t>(now) + MIN_LEAD_SECONDS) continue;
      if (slot <= static_cast<int64_t>(s.lastSlot)) continue;
      if (slot > UINT32_MAX) return 0;
      return static_cast<uint32_t>(slot);
    }
  }
  return 0;
}

// Records what the RTC timer was just armed for: a slot, or 0 for something else.
inline void setArmedSlot(State& s, const uint32_t slot) {
  if (!valid(s)) return;
  s.armedSlot = slot;
  seal(s);
}

// At a timer wake: whether the timer was armed for a slot. If so, that slot counts as
// tried, whatever the sync then does.
inline bool takeAttempt(State& s) {
  if (!valid(s) || s.armedSlot == 0) return false;
  s.lastSlot = s.armedSlot;
  s.armedSlot = 0;
  seal(s);
  return true;
}

// After a morning sync: one that reached the server ends its night's slots.
inline void recordOutcome(State& s, const bool synced) {
  if (!valid(s) || !synced || s.lastSlot == 0) return;
  s.doneNight = nightOf(s, s.lastSlot);
  seal(s);
}

}  // namespace MorningSync
