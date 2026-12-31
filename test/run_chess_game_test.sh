#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/chess_game"
BINARY="$BUILD_DIR/ChessGameTest"

mkdir -p "$BUILD_DIR"

c++ -std=c++20 -O2 -Wall -Wextra -pedantic -fsanitize=address,undefined -I"$ROOT_DIR" \
  "$ROOT_DIR/test/chess_game/ChessGameTest.cpp" "$ROOT_DIR"/lib/ChessGame/*.cpp -o "$BINARY"

"$BINARY" "$@"
