#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="$ROOT_DIR/build/drive_folder"
BINARY="$BUILD_DIR/DriveFolderTest"

mkdir -p "$BUILD_DIR"

c++ -std=c++20 -O2 -Wall -Wextra -pedantic -I"$ROOT_DIR" \
  "$ROOT_DIR/test/drive_folder/DriveFolderTest.cpp" "$ROOT_DIR/lib/DriveFolder/DriveFolder.cpp" -o "$BINARY"

"$BINARY" "$@"
