#pragma once

#include <Arduino.h>

// ---------------------------------------------------------------------------
// TimeUtils — minimal RTC sync helpers.
// ---------------------------------------------------------------------------
namespace TimeUtils {

    /** Set the ESP32 POSIX clock from a Unix epoch value (called once on first GPS fix). */
    void setTime(uint32_t epoch);

    /** True if setTime has been called at least once since boot. */
    bool isSynced();

} // namespace TimeUtils
