#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/hal_clock_test"
mkdir -p "$ROOT/build"

"${CXX:-g++}" -std=gnu++2a -Wall -Wextra -I"$ROOT/test/hal_clock/mock" -I"$ROOT/lib/hal" \
  "$ROOT/test/hal_clock/HalClockTest.cpp" "$ROOT/lib/hal/HalClock.cpp" "$ROOT"/lib/hal/TimeZone*.cpp -o "$OUT"
"$OUT"
