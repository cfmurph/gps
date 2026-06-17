#include "time_utils.h"
#include <sys/time.h>

static bool s_synced = false;

void TimeUtils::setTime(uint32_t epoch) {
    struct timeval tv{ static_cast<time_t>(epoch), 0 };
    settimeofday(&tv, nullptr);
    s_synced = true;
    Serial.printf("[TIME] RTC synchronised to epoch %lu\n",
                  static_cast<unsigned long>(epoch));
}

bool TimeUtils::isSynced() {
    return s_synced;
}
