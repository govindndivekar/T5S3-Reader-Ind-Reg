#pragma once
#include <cstdint>
// A reader and what is at the other end of its USB cable, on a clock that only delay() and light sleep move.
namespace sim {
extern unsigned long nowMs, asleepMs;
extern int cpuMhz;
extern bool computer;     // the cable leads to a computer that is switched on
extern bool enumerated;   // the computer has recognized the port
void run(unsigned long ms, bool asleep);
}  // namespace sim
inline unsigned long millis() { return sim::nowMs; }
inline void delay(unsigned long ms) { sim::run(ms, false); }
inline int getCpuFrequencyMhz() { return sim::cpuMhz; }
inline bool setCpuFrequencyMhz(int mhz) {
  sim::cpuMhz = mhz;
  return true;
}
struct HWCDC {
  static bool isPlugged() { return sim::enumerated; }
};
