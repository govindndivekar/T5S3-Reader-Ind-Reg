#pragma once
struct MockSpi {
  void begin(int, int, int, int) {}
};
inline MockSpi SPI;
