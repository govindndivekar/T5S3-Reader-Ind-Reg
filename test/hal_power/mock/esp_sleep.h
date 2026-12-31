#pragma once
#include <Arduino.h>
#include <cstdint>
#define ESP_OK 0
enum { ESP_SLEEP_WAKEUP_TIMER = 1, ESP_SLEEP_WAKEUP_GPIO = 2 };
enum { ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_DOMAIN_VDDSDIO };
enum { ESP_PD_OPTION_OFF, ESP_PD_OPTION_ON, ESP_PD_OPTION_AUTO };
// Like ESP-IDF 4.4: a sleep with a GPIO wake-up source switches RTC_PERIPH from AUTO to ON for good.
inline int wakeSources = 0, rtcPeriph = ESP_PD_OPTION_AUTO;
inline uint64_t sleepUs = 0;
inline void esp_sleep_pd_config(int domain, int option) {
  if (domain == ESP_PD_DOMAIN_RTC_PERIPH) rtcPeriph = option;
}
inline void esp_sleep_enable_timer_wakeup(uint64_t us) { wakeSources |= ESP_SLEEP_WAKEUP_TIMER, sleepUs = us; }
inline void esp_sleep_enable_gpio_wakeup() { wakeSources |= ESP_SLEEP_WAKEUP_GPIO; }
inline void esp_sleep_disable_wakeup_source(int source) { wakeSources &= ~source; }
inline int esp_light_sleep_start() {
  if ((wakeSources & ESP_SLEEP_WAKEUP_GPIO) != 0 && rtcPeriph == ESP_PD_OPTION_AUTO) rtcPeriph = ESP_PD_OPTION_ON;
  sim::run(sleepUs / 1000, true);
  return ESP_OK;
}
