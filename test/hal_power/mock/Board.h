#pragma once
#include <cstdint>
namespace Board {
inline void beginI2C() {}
inline bool beginBatteryManagement() { return true; }
inline bool readBatteryStateOfCharge(uint16_t*) { return false; }
}  // namespace Board
