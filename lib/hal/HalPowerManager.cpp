#include "HalPowerManager.h"

#include <WiFi.h>

#include <cassert>

#include "HalGPIO.h"

#if defined(BOARD_LILYGO_EPD47_S3)
#include <driver/gpio.h>
#include <esp_sleep.h>
#endif

HalPowerManager powerManager;  // Singleton instance

void HalPowerManager::begin() {
  Board::beginI2C();
  Board::beginBatteryManagement();
  normalFreq = getCpuFrequencyMhz();
  modeMutex = xSemaphoreCreateMutex();
  assert(modeMutex != nullptr);
#if defined(BOARD_LILYGO_EPD47_S3)
  // The flash and the PSRAM, which holds the page, must keep their power during idle().
  esp_sleep_pd_config(ESP_PD_DOMAIN_VDDSDIO, ESP_PD_OPTION_ON);
#endif
}

void HalPowerManager::setPowerSaving(bool enabled) {
  if (normalFreq <= 0) {
    return;
  }

  auto wifiMode = WiFi.getMode();
  if (wifiMode != WIFI_MODE_NULL) {
    enabled = false;
  }

  const LockMode mode = currentLockMode;

  if (mode == None && enabled && !isLowPower) {
    LOG_DBG("PWR", "Going to low-power mode");
    if (!setCpuFrequencyMhz(LOW_POWER_FREQ)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", LOW_POWER_FREQ);
      return;
    }
    isLowPower = true;
  } else if ((!enabled || mode != None) && isLowPower) {
    LOG_DBG("PWR", "Restoring normal CPU frequency");
    if (!setCpuFrequencyMhz(normalFreq)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", normalFreq);
      return;
    }
    isLowPower = false;
  }
}

void HalPowerManager::idle(const uint32_t ms) const {
#if defined(BOARD_LILYGO_EPD47_S3)
  // Sleep stops USB, so stay awake for a computer.
  if (isLowPower && !Board::isUsbConnected()) {
    constexpr auto button = static_cast<gpio_num_t>(BoardPins::PowerButton);
    esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(ms) * 1000);
    gpio_wakeup_enable(button, GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();

    const bool slept = esp_light_sleep_start() == ESP_OK;
    const bool wokenByButton = slept && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO;

    // Deep sleep uses the same settings: a timer left on would switch the reader on again at once.
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    gpio_wakeup_disable(button);

    if (slept) {
      // Lets the other tasks run. A held button ends every sleep at once, so pace the loop as when it is awake.
      delay(wokenByButton ? 10 : 1);
      return;
    }
  }
#endif
  delay(ms);
}

void HalPowerManager::startDeepSleep(HalGPIO& gpio, bool wakeOnTouch) const { gpio.startDeepSleep(wakeOnTouch); }

uint16_t HalPowerManager::getBatteryPercentage() const {
  const unsigned long now = millis();
  if (_batteryLastPollMs != 0 && (now - _batteryLastPollMs) < BATTERY_POLL_MS) {
    return _batteryCachedPercent;
  }

  uint16_t soc = 0;
  if (!Board::readBatteryStateOfCharge(&soc)) {
    _batteryLastPollMs = now;
    return _batteryCachedPercent;
  }

  _batteryCachedPercent = soc > 100 ? 100 : soc;
  _batteryLastPollMs = now;
  return _batteryCachedPercent;
}

HalPowerManager::Lock::Lock() {
  xSemaphoreTake(powerManager.modeMutex, portMAX_DELAY);
  if (powerManager.currentLockMode != None) {
    LOG_ERR("PWR", "Lock already held, ignore");
    valid = false;
  } else {
    powerManager.currentLockMode = NormalSpeed;
    valid = true;
  }
  xSemaphoreGive(powerManager.modeMutex);
  if (valid) {
    powerManager.setPowerSaving(false);
  }
}

HalPowerManager::Lock::~Lock() {
  xSemaphoreTake(powerManager.modeMutex, portMAX_DELAY);
  if (valid) {
    powerManager.currentLockMode = None;
  }
  xSemaphoreGive(powerManager.modeMutex);
}
