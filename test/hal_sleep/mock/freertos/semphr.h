#pragma once
using SemaphoreHandle_t = int*;
constexpr int portMAX_DELAY = 0;
inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutex() {
  static int mutex;
  return &mutex;
}
inline void xSemaphoreTakeRecursive(SemaphoreHandle_t, int) {}
inline void xSemaphoreGiveRecursive(SemaphoreHandle_t) {}
