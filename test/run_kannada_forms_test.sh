#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/kannada_forms"
BINARY="$BUILD_DIR/KannadaFormsTest"

mkdir -p "$BUILD_DIR"

c++ -std=c++20 -O1 -Wall -Wextra -pedantic -fsanitize=address,undefined -I"$ROOT_DIR" \
  "$ROOT_DIR/test/kannada_forms/KannadaFormsTest.cpp" "$ROOT_DIR/lib/KannadaForms/KannadaForms.cpp" -o "$BINARY"

"$BINARY" "$@"
