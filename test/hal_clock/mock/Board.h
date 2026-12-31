#pragma once
#include <cstdint>
namespace BoardPins {
constexpr uint8_t RtcAddress = 0x51;
}
namespace Board {
struct ScopedI2CLock {
  ScopedI2CLock() {}
};
}  // namespace Board
