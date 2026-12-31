#pragma once
#include <Arduino.h>
using gpio_num_t = int;
inline void rtc_gpio_pulldown_dis(gpio_num_t pin) { sim::rtcPullDown = sim::rtcPullDown && pin != PIN_BUTTON; }
inline void rtc_gpio_pullup_en(gpio_num_t) {}
