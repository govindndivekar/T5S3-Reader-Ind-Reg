#pragma once
#include <Arduino.h>
struct MockWire {
  uint8_t sent[8] = {}, count = 0;
  void begin(int, int) { sim::busAttached = true; }
  void setClock(int) {}
  void setTimeOut(int) {}
  void beginTransmission(uint8_t address) { count = 0, addressed = address == 0x5D; }
  void write(uint8_t value) { sent[count++ % 8] = value; }
  int endTransmission(bool = true) {
    if (!addressed || !sim::touchAnswers()) return 2;
    const bool sleepCommand = count == 3 && sent[0] == 0x80 && sent[1] == 0x40 && sent[2] == 0x05;
    if (sleepCommand && sim::intMode == OUTPUT && sim::intLevel == LOW) sim::touchAsleep = true;
    return 0;
  }
  uint8_t requestFrom(uint8_t, uint8_t length) { return length; }
  int available() { return 0; }
  int read() { return 0; }

 private:
  bool addressed = false;
};
inline MockWire Wire;
