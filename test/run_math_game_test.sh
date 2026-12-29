#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/math_game"
BINARY="$BUILD_DIR/MathGameTest"

mkdir -p "$BUILD_DIR"

c++ -std=c++20 -O1 -Wall -Wextra -pedantic -fsanitize=address,undefined -I"$ROOT_DIR" \
  "$ROOT_DIR/test/math_game/MathGameTest.cpp" "$ROOT_DIR/lib/MathGame/MathGame.cpp" -o "$BINARY"

"$BINARY" "$@"
