#include "util/DeviceStatus.h"

#include <HalClock.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <cstdio>
#include <cstring>
#include <ctime>

#include "CrossPointSettings.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "util/BatteryForecast.h"

namespace DeviceStatus {

namespace {

constexpr const char* PATH = "/.crosspoint/device_status.bin";
constexpr uint32_t MAGIC = 0x31535444;  // "DTS1"

struct Record {
  uint32_t magic = MAGIC;
  uint32_t lastSyncOk = 0;    // epoch seconds of the last sync that reached the server
  uint32_t lastSyncFail = 0;  // ... of the last one that didn't
  BatteryForecast::History battery;
};

Record cached;
bool loaded = false;

Record& load() {
  if (loaded) return cached;
  loaded = true;
  HalFile file;
  if (Storage.exists(PATH) && Storage.openFileForRead("STATUS", PATH, file)) {
    Record r;
    if (file.read(&r, sizeof(r)) == static_cast<int>(sizeof(r)) && r.magic == MAGIC) cached = r;
    file.close();
  }
  return cached;
}

void save() {
  HalFile file;
  if (!Storage.openFileForWrite("STATUS", PATH, file)) {
    LOG_ERR("STATUS", "Cannot write %s", PATH);
    return;
  }
  file.write(&cached, sizeof(cached));
  file.close();
}

uint32_t nowEpoch() {
  if (!halClock.hasCurrentTime()) return 0;
  const time_t now = time(nullptr);
  return now > 1600000000 ? static_cast<uint32_t>(now) : 0;
}

// "17:42" today, "yesterday 17:42", "Tue 17:42" this week, "3 Dec" before that.
void formatWhen(const uint32_t epoch, char* out, const size_t size) {
  out[0] = '\0';
  ReadingStatsDateTime when, now;
  if (!readingStatsDateTimeFromUtc(static_cast<time_t>(epoch), when) ||
      !getCurrentLocalReadingStatsDateTimeAnyClock(now)) {
    return;
  }
  char clock[12];
  if (SETTINGS.clockFormat == 1) {
    const int h12 = when.hour % 12 == 0 ? 12 : when.hour % 12;
    snprintf(clock, sizeof(clock), "%d:%02u %s", h12, when.minute, when.hour < 12 ? "am" : "pm");
  } else {
    snprintf(clock, sizeof(clock), "%02u:%02u", when.hour, when.minute);
  }
  const int daysAgo =
      static_cast<int>(readingStatsDayIndex(now.date)) - static_cast<int>(readingStatsDayIndex(when.date));
  if (daysAgo <= 0) {
    snprintf(out, size, "%s", clock);
  } else if (daysAgo == 1) {
    snprintf(out, size, "%s %s", tr(STR_STATUS_YESTERDAY), clock);
  } else if (daysAgo < 7) {
    char day[16] = {};
    // STR_WEEKDAYS_SHORT is "Mon,Tue,...": take the n-th token.
    const char* list = tr(STR_WEEKDAYS_SHORT);
    int index = readingStatsDayOfWeekIndex(when.date);
    while (index > 0 && *list) {
      if (*list++ == ',') index--;
    }
    size_t n = 0;
    while (list[n] && list[n] != ',' && n + 1 < sizeof(day)) {
      day[n] = list[n];
      n++;
    }
    snprintf(out, size, "%s %s", day, clock);
  } else {
    char month[16] = {};
    const char* list = tr(STR_HOME_MONTHS_SHORT);
    int index = when.date.month - 1;
    while (index > 0 && *list) {
      if (*list++ == ',') index--;
    }
    size_t n = 0;
    while (list[n] && list[n] != ',' && n + 1 < sizeof(month)) {
      month[n] = list[n];
      n++;
    }
    snprintf(out, size, "%u %s", when.date.day, month);
  }
}

}  // namespace

void noteSync(const bool reachedServer) {
  const uint32_t now = nowEpoch();
  if (now == 0) return;
  Record& r = load();
  if (reachedServer) {
    r.lastSyncOk = now;
  } else {
    r.lastSyncFail = now;
  }
  save();
}

long secondsSinceLastSyncAttempt() {
  const uint32_t now = nowEpoch();
  if (now == 0) return -1;
  const Record& r = load();
  const uint32_t last = r.lastSyncOk > r.lastSyncFail ? r.lastSyncOk : r.lastSyncFail;
  if (last == 0 || last > now) return -1;
  return static_cast<long>(now - last);
}

void noteBattery(const uint16_t percent, const bool charging) {
  const uint32_t now = nowEpoch();
  if (now == 0) return;
  Record& r = load();
  BatteryForecast::addSample(r.battery, now, static_cast<uint8_t>(percent > 100 ? 100 : percent), charging);
  save();
}

int batteryDaysLeft(const uint16_t percent) {
  return BatteryForecast::daysLeft(load().battery, static_cast<uint8_t>(percent > 100 ? 100 : percent));
}

bool formatSyncStatus(char* out, const size_t size) {
  out[0] = '\0';
  const Record& r = load();
  if (r.lastSyncOk == 0 && r.lastSyncFail == 0) return false;
  char when[32];
  if (r.lastSyncOk >= r.lastSyncFail) {
    formatWhen(r.lastSyncOk, when, sizeof(when));
    if (!when[0]) return false;
    snprintf(out, size, tr(STR_STATUS_SYNCED_FORMAT), when);
  } else if (r.lastSyncOk == 0) {
    snprintf(out, size, "%s", tr(STR_STATUS_NOT_SYNCED));
  } else {
    formatWhen(r.lastSyncOk, when, sizeof(when));
    if (!when[0]) return false;
    snprintf(out, size, tr(STR_STATUS_NOT_SYNCED_SINCE_FORMAT), when);
  }
  return out[0] != '\0';
}

}  // namespace DeviceStatus
