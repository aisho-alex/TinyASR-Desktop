#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_TYPE="${1:-Release}"
case "$BUILD_TYPE" in
    Release|Debug) ;;
    *)
        echo "Использование: $0 [Release|Debug] [дополнительные аргументы CTest]" >&2
        exit 2
        ;;
esac
shift || true

ctest --test-dir "$ROOT/build/$BUILD_TYPE" --output-on-failure --parallel 1 "$@"
