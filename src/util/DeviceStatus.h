#pragma once

// What the sleep screen's status line says: when the reader last reached the
// BookOrbit server, and how many days the battery has left. Kept in one small
// file, /.crosspoint/device_status.bin, read once per boot.

#include <cstddef>
#include <cstdint>

namespace DeviceStatus {

// A sync attempt ended: `reachedServer` when it got through. Needs the clock;
// without it nothing is recorded.
void noteSync(bool reachedServer);

// Seconds since the last sync attempt, successful or not; -1 when none is on record
// or the clock is unknown.
long secondsSinceLastSyncAttempt();

// A battery reading, taken as the reader goes to sleep.
void noteBattery(uint16_t percent, bool charging);

// Days the battery has left at `percent`, or -1 while there isn't enough history.
int batteryDaysLeft(uint16_t percent);

// "Synced 17:42", "Synced yesterday 21:05", "Not synced since Tue 08:10".
// False when the reader has never synced (or the clock is unknown).
bool formatSyncStatus(char* out, size_t size);

}  // namespace DeviceStatus
