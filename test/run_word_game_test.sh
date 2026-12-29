#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/word_game"
BINARY="$BUILD_DIR/WordGameTest"

mkdir -p "$BUILD_DIR"

c++ -std=c++20 -O1 -Wall -Wextra -pedantic -fsanitize=address,undefined -I"$ROOT_DIR" \
  "$ROOT_DIR/test/word_game/WordGameTest.cpp" "$ROOT_DIR/lib/WordGame/WordGame.cpp" \
  "$ROOT_DIR/lib/WordGame/WordGameWords.cpp" -o "$BINARY"

"$BINARY" "$@"
