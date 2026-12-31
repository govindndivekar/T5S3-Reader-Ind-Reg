// Runs the real HalPowerManager on a simulated clock and USB cable.
#include <Arduino.h>
#include <HalPowerManager.h>
#include <esp_sleep.h>
#include <soc/usb_serial_jtag_struct.h>

#include <cstdio>
#include <cstdlib>

UsbSerialJtag USB_SERIAL_JTAG{};

namespace sim {
unsigned long nowMs = 0, asleepMs = 0, attachedMs = 0;
int cpuMhz = 240;
bool computer = false, enumerated = false;

// A computer recognizes a port that stays on the bus for 450 ms, and forgets one that leaves it.
void run(const unsigned long ms, const bool asleep) {
  for (unsigned long i = 0; i < ms; ++i) {
    ++nowMs;
    asleepMs += asleep;
    const auto& usb = USB_SERIAL_JTAG.conf0;
    const bool attached = computer && !asleep && cpuMhz >= 80 && (!usb.pad_pull_override || usb.dp_pullup);
    attachedMs = attached ? attachedMs + 1 : 0;
    enumerated = attachedMs >= 450;
  }
}
}  // namespace sim

#define CHECK(condition)                                         \
  do {                                                           \
    if (!(condition)) {                                          \
      printf("FAILED line %d: %s\n", __LINE__, #condition);      \
      exit(1);                                                   \
    }                                                            \
  } while (0)

// The end of loop() in main.cpp, when nobody touches the reader
static void idleFor(const unsigned long ms) {
  for (const unsigned long start = millis(); millis() - start < ms;) {
    powerManager.setPowerSaving(true);
    powerManager.idle(50);
  }
}

int main() {
  powerManager.begin();
  idleFor(60000);
  CHECK(sim::asleepMs > 60000 * 0.9);  // no computer: asleep most of the time

  // Nothing that is left behind may switch the reader on again after it is shut down.
  CHECK(wakeSources == 0);
  CHECK(rtcPeriph == ESP_PD_OPTION_AUTO);

  // A cable to a computer is noticed whenever it is plugged in, and then the reader stays awake.
  for (int moment = 0; moment < 110; ++moment) {
    idleFor(97);
    sim::computer = true;
    const unsigned long pluggedIn = millis();
    while (!sim::enumerated && millis() - pluggedIn < 30000) idleFor(1);
    CHECK(millis() - pluggedIn < 12000);
    sim::asleepMs = 0;
    idleFor(20000);
    CHECK(sim::enumerated && sim::asleepMs == 0);

    sim::computer = false;
    idleFor(5000);
    CHECK(sim::asleepMs > 4000);
  }

  // A touch ends power saving and puts the port back on the bus.
  powerManager.setPowerSaving(false);
  CHECK(sim::cpuMhz == 240 && !USB_SERIAL_JTAG.conf0.pad_pull_override);
  puts("HalPowerManager tests passed");
}
