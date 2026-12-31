#pragma once
#include <Arduino.h>
enum { ESP_SLEEP_WAKEUP_UNDEFINED, ESP_SLEEP_WAKEUP_EXT1, ESP_SLEEP_WAKEUP_GPIO };
enum { ESP_RST_UNKNOWN, ESP_RST_POWERON };
enum { ESP_EXT1_WAKEUP_ANY_LOW };
inline int esp_sleep_get_wakeup_cause() { return ESP_SLEEP_WAKEUP_UNDEFINED; }
inline uint64_t esp_sleep_get_ext1_wakeup_status() { return 0; }
inline int esp_reset_reason() { return ESP_RST_POWERON; }
inline void esp_sleep_enable_ext1_wakeup(uint64_t mask, int) { sim::wakeMask = mask; }
inline void esp_deep_sleep_start() { throw sim::SleepStarted(); }
