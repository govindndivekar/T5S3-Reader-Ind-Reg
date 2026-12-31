// Shuts the reader down with the real HalGPIO, board code and HalDisplay::deepSleep(), and starts it again.
#include <HalGPIO.h>
#include <epd_driver.h>

#include <cstdio>

struct HalDisplay {
  void deepSleep();
};
#include "HalDisplayDeepSleep.inc"  // Cut out of HalDisplayEPD47.cpp by the script

#define CHECK(condition)                                    \
  do {                                                      \
    if (!(condition)) {                                     \
      printf("FAILED line %d: %s\n", __LINE__, #condition); \
      exit(1);                                              \
    }                                                       \
  } while (0)

// The end of enterPowerOffKeepingScreen() and enterDeepSleepKeepingScreen() in main.cpp
static void shutDown(HalGPIO& reader) {
  HalDisplay display;
  display.deepSleep();
  display.deepSleep();
  bool asleep = false;
  try {
    reader.startDeepSleep(false);
  } catch (sim::SleepStarted&) {
    asleep = true;
  }
  CHECK(asleep);
}

int main() {
  for (const unsigned long wakeMs : {0UL, 300UL, 1000UL}) {
    sim::touchWakeMs = wakeMs;
    HalGPIO reader;
    reader.begin();
    CHECK(reader.isTouchAvailable());

    // The button goes down while the last screen is drawn, which nobody notices until the reader is about to sleep.
    sim::buttonDownFrom = sim::nowMs;
    sim::buttonDownUntil = sim::nowMs + 700;
    shutDown(reader);
    CHECK(sim::touchAsleep);
    CHECK(!sim::buttonDown());
    CHECK(sim::wakeMask == 1ULL << PIN_BUTTON);  // the button and nothing else
    CHECK(!sim::rtcPullDown);
  }

  sim::touchPresent = false;
  HalGPIO withoutTouch;
  const unsigned long start = millis();
  withoutTouch.begin();
  CHECK(!withoutTouch.isTouchAvailable() && millis() - start < 2500);
  puts("Shutdown tests passed");
}
