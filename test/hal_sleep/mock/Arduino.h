#pragma once
// The pins, the touch controller and the sleep functions that shutting down uses, on a clock that only delay() moves.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
using std::max;
using std::min;

constexpr int LOW = 0, HIGH = 1;
constexpr int INPUT = 0x01, OUTPUT = 0x03, INPUT_PULLUP = 0x05, OPEN_DRAIN = 0x10, ADC_11db = 3;
constexpr int PIN_INT = 47, PIN_SDA = 18, PIN_SCL = 17, PIN_BUTTON = 21;

namespace sim {
struct SleepStarted {};
inline unsigned long nowMs = 0, buttonDownFrom = 0, buttonDownUntil = 0;
inline bool busAttached = false, serialOpen = false;
inline int intMode = INPUT, intLevel = HIGH;
inline bool touchAsleep = false, touchPresent = true;
inline unsigned long touchAnswersAt = 0, touchWakeMs = 0;
inline bool rtcPullDown = true;
inline uint64_t wakeMask = 0;
inline bool buttonDown() { return nowMs >= buttonDownFrom && nowMs < buttonDownUntil; }
inline bool touchAnswers() { return busAttached && touchPresent && !touchAsleep && nowMs >= touchAnswersAt; }
}  // namespace sim

inline unsigned long millis() { return sim::nowMs; }
inline void delay(unsigned long ms) { sim::nowMs += ms; }
inline void pinMode(int pin, int mode) {
  if (pin == PIN_SDA || pin == PIN_SCL) sim::busAttached = false;  // Takes the pin away from Wire, like the real one
  if (pin == PIN_INT) sim::intMode = mode;
}
inline void digitalWrite(int pin, int level) {
  if (pin != PIN_INT) return;
  sim::intLevel = level;
  if (sim::intMode == OUTPUT && level == HIGH && sim::touchAsleep) {
    sim::touchAsleep = false;
    sim::touchAnswersAt = sim::nowMs + sim::touchWakeMs;
  }
}
inline int digitalRead(int pin) { return pin == PIN_BUTTON && sim::buttonDown() ? LOW : HIGH; }
inline void analogSetPinAttenuation(int, int) {}
inline uint32_t analogReadMilliVolts(int) { return 2000; }
struct SerialPort {
  explicit operator bool() const { return sim::serialOpen; }
};
inline SerialPort Serial;
