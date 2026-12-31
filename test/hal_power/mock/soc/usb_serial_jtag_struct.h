#pragma once
struct UsbSerialJtag {
  struct {
    unsigned pad_pull_override : 1, dp_pullup : 1;
  } conf0;
};
extern UsbSerialJtag USB_SERIAL_JTAG;
