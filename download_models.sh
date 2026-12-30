#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PACK="${1:-en-ru}"
SOURCE_PACK="$PACK"
if [[ "$PACK" == "en-ru" ]]; then
    SOURCE_PACK="en-ru-uk"
fi

if [[ -z "$PACK" || "$PACK" == *[!A-Za-z0-9_-]* ]]; then
    echo "Использование: $0 [языковой-пакет], например: $0 en-ru" >&2
    exit 2
fi
if [[ ! -x "$ROOT/.venv/bin/hf" ]]; then
    echo "Не найден $ROOT/.venv/bin/hf. Сначала установите requirements.txt в .venv." >&2
    exit 1
fi

# Не используем глобальный HF_HOME: все загрузки и кэш остаются внутри проекта.
export HF_HOME="$ROOT/.cache/huggingface"
export HF_HUB_DISABLE_XET=1

cd "$ROOT"
.venv/bin/hf download TelegramMessenger/TinyASR \
    "models/$SOURCE_PACK.tzf.gz" \
    models/silero_vad.onnx.gz \
    models/tinypar.tpar.gz \
    models/tinylid.bin.gz \
    --local-dir "$ROOT"

gzip -dkf \
    "models/$SOURCE_PACK.tzf.gz" \
    models/silero_vad.onnx.gz \
    models/tinypar.tpar.gz \
    models/tinylid.bin.gz

if [[ "$PACK" == "en-ru" ]]; then
    .venv/bin/python tools/subset_tzf.py \
        models/en-ru-uk.tzf models/en-ru.tzf --languages en,ru
    echo "7657cf4b48aa80ba47ce45480e642fb2022fa064e531ca7b6a85635b10df9648  models/en-ru.tzf" \
        | sha256sum --check --status
    rm -f models/en-ru-uk.tzf models/en-ru-uk.tzf.gz
fi

echo "Готово: $ROOT/models/$PACK.tzf"
