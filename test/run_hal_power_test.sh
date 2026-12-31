#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/hal_power_test"
SRC="$ROOT/build/hal_power_src"
mkdir -p "$SRC"

# Copied, so that the mock HalGPIO.h is found instead of the real one beside them
cp "$ROOT"/lib/hal/HalPowerManager.{h,cpp} "$SRC"
"${CXX:-g++}" -std=gnu++2a -Wall -Wextra -DBOARD_LILYGO_EPD47_S3 -I"$ROOT/test/hal_power/mock" -I"$SRC" \
  "$ROOT/test/hal_power/HalPowerManagerTest.cpp" "$SRC/HalPowerManager.cpp" -o "$OUT"
"$OUT"
