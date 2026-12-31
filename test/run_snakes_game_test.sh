#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/snakes_game"
BINARY="$BUILD_DIR/SnakesGameTest"

mkdir -p "$BUILD_DIR"

c++ -std=c++20 -O1 -Wall -Wextra -pedantic -fsanitize=address,undefined -I"$ROOT_DIR" \
  "$ROOT_DIR/test/snakes_game/SnakesGameTest.cpp" "$ROOT_DIR/lib/SnakesGame/SnakesGame.cpp" -o "$BINARY"

"$BINARY" "$@"
