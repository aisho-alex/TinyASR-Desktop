#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_TYPE="${1:-Release}"
BINARY="$ROOT/build/$BUILD_TYPE/TinyASRDesktop_artefacts/$BUILD_TYPE/TinyASR Desktop"

if [[ ! -x "$BINARY" ]]; then
    echo "Не найден $BINARY. Сначала выполните: $ROOT/build.sh $BUILD_TYPE" >&2
    exit 1
fi

exec "$BINARY"
