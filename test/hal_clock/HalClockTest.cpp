// Runs the real HalClock against a fake clock chip. settimeofday() and time() are replaced, so the
// computer's own clock is neither read nor changed.
#include <HalClock.h>
#include <Wire.h>
#include <sys/time.h>
#include <time.h>

#include <cstdio>
#include <cstring>
#include <initializer_list>

FakeWire Wire;
static time_t systemNow = 0;

extern "C" int settimeofday(const timeval* tv, const struct timezone*) noexcept {
  systemNow = tv->tv_sec;
  return 0;
}
extern "C" time_t time(time_t* out) noexcept {
  if (out != nullptr) *out = systemNow;
  return systemNow;
}

static int failures = 0;

static uint8_t bcd(const int v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }

// What the chip holds once it has kept running until this moment.
static void setChip(const time_t epoch) {
  tm t = {};
  gmtime_r(&epoch, &t);
  const uint8_t regs[7] = {bcd(t.tm_sec), bcd(t.tm_min), bcd(t.tm_hour), bcd(t.tm_mday),
                           static_cast<uint8_t>(t.tm_wday), bcd(t.tm_mon + 1), bcd(t.tm_year - 100)};
  memcpy(Wire.regs + 2, regs, sizeof(regs));
}

static void expectWake(const char* name, const char* zone, const bool storedUtcFlag, const time_t reference,
                       const time_t chip, const char* expected, const bool expectedUtcFlag = true) {
  setChip(chip);
  systemNow = 0;  // A wake from deep sleep: the time must come from the chip.
  HalClock clock;
  clock.begin();
  clock.configure(zone, storedUtcFlag, 2, static_cast<uint32_t>(reference));
  char text[8] = "none";
  const bool ok = clock.syncSystemTimeFromRtc() && clock.formatTime(text, sizeof(text));
  if (!ok || strcmp(text, expected) != 0 || clock.getRtcStoresUtc() != expectedUtcFlag) {
    printf("FAIL %s: got %s (utc flag %d), expected %s\n", name, text, clock.getRtcStoresUtc(), expected);
    ++failures;
  }
}

int main() {
  constexpr time_t kHour = 3600;
  constexpr time_t kPhoto = 1798723429;  // 2026-12-31 13:23:49 UTC, 18:53:49 in Kolkata

  for (const time_t hours : {0, 1, 2, 3, 4, 6, 12, 24, 24 * 30, 24 * 365}) {
    char name[48];
    snprintf(name, sizeof(name), "Kolkata, %ld h after the sync", static_cast<long>(hours));
    expectWake(name, "Asia/Kolkata", true, kPhoto - hours * kHour, kPhoto, "18:53");
  }
  // Settings saved by firmware that had already guessed wrong are put right without a new sync.
  expectWake("wrong flag already saved", "Asia/Kolkata", false, kPhoto - 24 * kHour, kPhoto, "18:53");
  expectWake("west of UTC", "America/New_York", true, kPhoto - 24 * kHour, kPhoto, "08:23");
  expectWake("UTC", "UTC", true, kPhoto - 24 * kHour, kPhoto, "13:23");
  // Never synced by this firmware: the saved flag still decides.
  expectWake("never synced, local time in chip", "Asia/Kolkata", false, 0, kPhoto, "13:23", false);
  expectWake("never synced, UTC in chip", "Asia/Kolkata", true, 0, kPhoto, "18:53");

  if (failures == 0) printf("HalClock tests passed\n");
  return failures == 0 ? 0 : 1;
}
