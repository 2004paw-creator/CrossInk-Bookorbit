#include "util/ReadingForecast.h"

#include <I18n.h>

#include <cstdio>

#include "activities/reader/ReadingDailyMinutes.h"
#include "activities/reader/ReadingStatsUtils.h"

namespace ReadingForecast {
namespace {

// The last PACE_DAYS days' minutes, for the day they were read on. Static rather than
// per caller: the status bar asks on every page, and the file read is a handful of SD
// seeks that only change when a session is committed.
uint32_t cachedDay = 0;
uint32_t cachedMinutes = 0;
bool cacheValid = false;

// The index-th entry of a comma-separated translated list ("Mon,Tue,...").
void copyToken(const char* list, int index, char* out, const unsigned outSize) {
  if (outSize == 0) return;
  while (index > 0 && *list != '\0') {
    if (*list++ == ',') index--;
  }
  unsigned length = 0;
  while (list[length] != '\0' && list[length] != ',' && length + 1 < outSize) {
    out[length] = list[length];
    length++;
  }
  out[length] = '\0';
}

uint32_t readRecentMinutes(const uint32_t todayIndex) {
  ReadingDailyMinutes::Reader daily;
  uint32_t total = 0;
  for (uint32_t back = 0; back < PACE_DAYS && back <= todayIndex; back++) {
    total += daily.minutes(todayIndex - back);
  }
  return total;
}

}  // namespace

void invalidate() { cacheValid = false; }

uint32_t recentMinutesCached() {
  ReadingStatsDateTime now;
  if (!getCurrentLocalReadingStatsDateTimeAnyClock(now)) return 0;
  const uint32_t today = readingStatsDayIndex(now.date);
  if (!cacheValid || cachedDay != today) {
    cachedMinutes = readRecentMinutes(today);
    cachedDay = today;
    cacheValid = true;
  }
  return cachedMinutes;
}

bool formatFinish(const uint32_t secondsLeft, char* out, const unsigned outSize) {
  if (out == nullptr || outSize == 0) return false;
  out[0] = '\0';
  if (secondsLeft == 0) return false;
  ReadingStatsDateTime now;
  if (!getCurrentLocalReadingStatsDateTimeAnyClock(now)) return false;
  const int32_t days = daysToFinish(secondsLeft, minutesPerDay(recentMinutesCached()));
  if (days < 0) return false;

  ReadingStatsDate finish = now.date;
  addDaysToReadingStatsDate(finish, static_cast<int>(days));
  if (!finish.isValid()) return false;

  switch (finishWhen(days)) {
    case FinishWhen::Today:
      snprintf(out, outSize, "%s", tr(STR_FINISH_TODAY));
      break;
    case FinishWhen::Tomorrow:
      snprintf(out, outSize, "%s", tr(STR_FINISH_TOMORROW));
      break;
    case FinishWhen::Weekday:
      copyToken(tr(STR_WEEKDAYS_SHORT), readingStatsDayOfWeekIndex(finish), out, outSize);
      break;
    case FinishWhen::Date: {
      char month[16];
      copyToken(tr(STR_HOME_MONTHS_SHORT), finish.month - 1, month, sizeof(month));
      snprintf(out, outSize, "%u %s", static_cast<unsigned>(finish.day), month);
      break;
    }
  }
  return out[0] != '\0';
}

}  // namespace ReadingForecast
