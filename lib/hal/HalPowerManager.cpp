#include "HalPowerManager.h"

#include <WiFi.h>

#include <cassert>

#include "HalGPIO.h"

#if defined(BOARD_LILYGO_EPD47_S3)
#include <esp_sleep.h>
#include <soc/usb_serial_jtag_struct.h>

namespace {
// True as soon as a computer talks to the USB port. Board::isUsbConnected() is true only while a program on the computer
// has the port open.
bool isPluggedIntoComputer() { return HWCDC::isPlugged(); }

// USB stops while the chip sleeps. Taking the port off the bus meanwhile looks like an unplugged cable to a computer, which
// otherwise tries to talk to it, fails and may ignore the port until the cable is plugged in again.
void setUsbAttached(const bool attached) {
  USB_SERIAL_JTAG.conf0.dp_pullup = attached;
  USB_SERIAL_JTAG.conf0.pad_pull_override = !attached;
}
}  // namespace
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
  setUsbAttached(true);  // A crash during idle() does not reset the port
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
#if defined(BOARD_LILYGO_EPD47_S3)
  // The computer supplies the power, and the port must keep working.
  if (isPluggedIntoComputer()) {
    enabled = false;
  }
#endif

  const LockMode mode = currentLockMode;

  if (mode == None && enabled && !isLowPower) {
    LOG_DBG("PWR", "Going to low-power mode");
    if (!setCpuFrequencyMhz(LOW_POWER_FREQ)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", LOW_POWER_FREQ);
      return;
    }
    isLowPower = true;
#if defined(BOARD_LILYGO_EPD47_S3)
    lookingForUsb = false;
    usbLookChangedMs = millis();
#endif
  } else if ((!enabled || mode != None) && isLowPower) {
    LOG_DBG("PWR", "Restoring normal CPU frequency");
    if (!setCpuFrequencyMhz(normalFreq)) {
      LOG_DBG("PWR", "Failed to set CPU frequency = %d MHz", normalFreq);
      return;
    }
    isLowPower = false;
#if defined(BOARD_LILYGO_EPD47_S3)
    setUsbAttached(true);
#endif
  }
}

void HalPowerManager::idle(const uint32_t ms) {
#if defined(BOARD_LILYGO_EPD47_S3)
  // Sleep stops USB, so stay awake for a computer.
  if (isLowPower && !isPluggedIntoComputer()) {
    // Nothing reports that a cable is plugged in, so stay awake now and then for long enough that a computer can connect.
    const unsigned long now = millis();
    if (now - usbLookChangedMs >= (lookingForUsb ? USB_LOOK_MS : USB_LOOK_INTERVAL_MS)) {
      lookingForUsb = !lookingForUsb;
      usbLookChangedMs = now;
      setCpuFrequencyMhz(lookingForUsb ? USB_LOOK_FREQ : LOW_POWER_FREQ);
    }
    setUsbAttached(lookingForUsb);
    if (lookingForUsb) {
      delay(ms);
      return;
    }

    // Only the timer may end this sleep. After a light sleep with esp_sleep_enable_gpio_wakeup(), ESP-IDF keeps the
    // RTC_PERIPH domain on in every later sleep. Deep sleep then leaves the pull-down of the power button's pin on, which
    // looks like a press and switches the reader on again at once.
    esp_sleep_enable_timer_wakeup(static_cast<uint64_t>(ms) * 1000);
    const bool slept = esp_light_sleep_start() == ESP_OK;
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_TIMER);  // Deep sleep would use it too

    if (slept) {
      delay(1);  // Lets the other tasks run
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
