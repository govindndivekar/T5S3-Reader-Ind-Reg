#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/hal_sleep_test"
SRC="$ROOT/build/hal_sleep_src"
mkdir -p "$SRC"

grep -A4 '^void HalDisplay::deepSleep()' "$ROOT/lib/hal/HalDisplayEPD47.cpp" | sed '/}$/q' > "$SRC/HalDisplayDeepSleep.inc"
"${CXX:-g++}" -std=gnu++2a -Wall -Wextra -DBOARD_LILYGO_EPD47_S3 -I"$ROOT/test/hal_sleep/mock" -I"$SRC" \
  -I"$ROOT/lib/hal" -I"$ROOT/lib/Board" -I"$ROOT/lib/Board_EPD47" "$ROOT/test/hal_sleep/HalSleepTest.cpp" \
  "$ROOT/lib/hal/HalGPIO.cpp" "$ROOT/lib/Board_EPD47/BoardEPD47.cpp" -o "$OUT"
"$OUT"
