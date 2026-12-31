#pragma once
#include <cstddef>
#include <cstdint>

// The registers of a PCF8563 clock chip, the one on the LilyGo T5 4.7 S3.
struct FakeWire {
  uint8_t regs[16] = {};
  uint8_t pos = 0;
  bool addressSent = false;

  void beginTransmission(uint8_t) { addressSent = false; }
  void write(const uint8_t value) {
    if (!addressSent) {
      pos = value;
      addressSent = true;
    } else {
      regs[pos++ & 15] = value;
    }
  }
  void write(const uint8_t* data, const size_t len) {
    for (size_t i = 0; i < len; ++i) write(data[i]);
  }
  uint8_t endTransmission(bool = true) { return 0; }
  uint8_t requestFrom(uint8_t, const uint8_t len) { return len; }
  int available() { return 0; }
  uint8_t read() { return regs[pos++ & 15]; }
};
extern FakeWire Wire;
