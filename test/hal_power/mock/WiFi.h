#pragma once
#define WIFI_MODE_NULL 0
struct WiFiMock {
  int getMode() { return WIFI_MODE_NULL; }
};
inline WiFiMock WiFi;
