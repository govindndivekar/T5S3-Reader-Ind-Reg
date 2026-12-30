#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/saved_words"
BINARY="$BUILD_DIR/SavedWordsTest"

mkdir -p "$BUILD_DIR"

c++ -std=c++20 -O1 -Wall -Wextra -pedantic -fsanitize=address,undefined -I"$ROOT_DIR" \
  "$ROOT_DIR/test/saved_words/SavedWordsTest.cpp" "$ROOT_DIR/lib/SavedWords/SavedWords.cpp" -o "$BINARY"

"$BINARY" "$@"
