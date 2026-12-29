#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_TYPE="${1:-Release}"

case "$BUILD_TYPE" in
    Release|Debug) ;;
    *)
        echo "Использование: $0 [Release|Debug] [дополнительные аргументы CMake]" >&2
        exit 2
        ;;
esac

shift || true
BUILD_DIR="$ROOT/build/$BUILD_TYPE"

cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    "$@"
cmake --build "$BUILD_DIR" --parallel
